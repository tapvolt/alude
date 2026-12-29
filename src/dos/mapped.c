#include "mapped.h"
#include "search.h"
#include <string.h>

static char fold(char c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

void mapped_init(MappedDrives *map, const DriveSettings *settings)
{
    memset(map, 0, sizeof *map);
    map->current = settings->current;
    char *p = map->storage;
    for (unsigned i = 0; i < DRIVE_COUNT; ++i) {
        if (!settings->root[i]) continue;
        unsigned n = settings->length[i];
        map->roots[i] = p;
        map->span = i + 1;
        memcpy(p, settings->root[i], n);
        p[n] = 0;
        p += n + 1; /* The corresponding key costs at least three bytes. */
    }
}

/* Keep the original native spelling exclusively for a selected child.
 * A folded collision invalidates the entire batch, even on descent. */
unsigned mapped_add(HostListing *list, const char *wanted, const char *actual,
                    int directory, uint32_t size, unsigned readonly)
{
    char name[13];
    unsigned n = 0;
    while (actual[n]) {
        if (n >= sizeof name - 1)
            return 0;
        name[n] = fold(actual[n]);
        ++n;
    }
    name[n] = 0;
    if (!dos_short_name(name)) return 0;
    if (list->count == MAP_SIBLINGS) return 8;
    unsigned i = list->count;
    while (i && strcmp(list->items[i-1].name, name) > 0)
        --i;
    if (i && !strcmp(list->items[i-1].name, name)) return 5;
    memmove(list->items+i+1, list->items+i, (list->count-i)*sizeof(MappedEntry));
    MappedEntry *item = &list->items[i];
    ++list->count;
    strcpy(item->name, name);
    item->size = directory ? 0 : size;
    item->attr = (directory ? 16 : 32) | (readonly ? 1 : 0);
    if (wanted && directory && !strcmp(name,wanted))
        strcpy(list->match, actual);
    return 0;
}

static unsigned scan(MappedDrives *m, unsigned drive, const char *path)
{
    if (drive >= DRIVE_COUNT || !m->roots[drive]) return 15;
    m->list.count = 0;
    m->list.identity = 0;
    return m->scan(m->roots[drive], path, &m->list);
}

static unsigned resolve(MappedDrives *m, const Cpu *cpu, const GuestMemory *mem,
                        int find, unsigned *drive, char path[MAP_PATH])
{
    uint16_t offset = cpu->reg[DX];
    char raw[MAP_PATH+7];
    unsigned n = 0;
    for (;;) {
        uint8_t b;
        if (n == sizeof raw || n + (unsigned long)offset > 65535u ||
            !guest_read8(mem,cpu->ds,offset+n,&b) || b > 127)
            return 3;
        raw[n++] = fold((char)b);
        if (!b) break;
    }
    char *part = raw;
    *drive = m->current;
    if (n >= 3 && raw[1] == ':') {
        if (raw[0] < 'A' || raw[0] > 'Z') return 15;
        *drive = raw[0] - 'A';
        part += 2;
    }
    if (!m->roots[*drive]) return 15;
    if (*part == '\\') {
        ++part;
        path[0] = 0;
        if (!find && !*part) return 0;
    } else {
        strcpy(path,m->cwd[*drive]);
    }
    for (;;) {
        char *end = strchr(part,'\\');
        if (!end && find) return strcmp(part,"*.*") ? 3 : 0;
        if (end) *end = 0;
        if (!strcmp(part, "..")) {
            if (!*path) return 3;
            unsigned err = scan(m,*drive,path);
            if (err) return err;
            char *at = strrchr(path,'\\');
            if (at) *at = 0;
            else path[0] = 0;
        } else if (strcmp(part,".")) {
            if (!dos_short_name(part)) return 3;
            size_t used = strlen(path);
            if (used + !!used + strlen(part) >= MAP_PATH) return 3;
            if (used) path[used++] = '\\';
            strcpy(path+used,part);
        }
        if (!end) return 0;
        part = end + 1;
    }
}

/* Validate a copied continuation against a fresh, complete directory.
 * This is a change detector, not an access key. Authorization is repeated. */
static uint32_t listing_stamp(const HostListing *list)
{
    uint32_t sum = list->identity;
    for (unsigned i = 0; i < list->count; ++i) {
        const MappedEntry *e = &list->items[i];
        sum = (sum * 33u + e->attr) ^ e->size;
        for (const char *s = e->name; *s; ++s)
            sum = sum * 33u + (unsigned char)*s;
    }
    return sum;
}

static void put32(uint8_t *p, uint32_t n)
{
    for (unsigned i = 0; i < 4; i++)
        p[i] = (uint8_t)(n >> (8*i));
}

static unsigned find_file(MappedDrives *m, Cpu *cpu, GuestMemory *mem, DosDta dta)
{
    uint8_t *out;
    unsigned drive, dirs, next = 0;
    char path[MAP_PATH];
    if (!guest_borrow_mut(mem,dta.segment,dta.offset,43,&out)) return 3;
    MappedSearch *cursor = NULL;
    unsigned index = 0;
    if ((cpu->reg[AX] >> 8) == 0x4e) {
        unsigned err = resolve(m,cpu,mem,1,&drive,path);
        if (err) return err;
        if (cpu->reg[CX] == 8) return 18;
        if (cpu->reg[CX] & ~0x31u) return 3;
        dirs = cpu->reg[CX] & 16;
    } else {
        index = out[1];
        if (index >= MAP_SEARCHES || !out[2] || (out[3] & ~16u)) return 18;
        cursor = &m->searches[index];
        if (!cursor->serial || out[0] != cursor->drive+1) return 18;
        for (unsigned i = 0; i < 4; ++i)
            if (out[4+i] != (uint8_t)(cursor->serial >> (8*i))) return 18;
        drive = cursor->drive;
        next = out[2];
        dirs = out[3];
        strcpy(path,cursor->path);
    }
    unsigned err = scan(m,drive,path);
    if (err) return err;
    if (cursor && listing_stamp(&m->list) != cursor->stamp) return 21;
    while (next < m->list.count) {
        const MappedEntry *e = &m->list.items[next++];
        if ((e->attr & 16) && !dirs) continue;

        /* Some callers save the first DTA, walk to the end to count
         * siblings and then resume that saved DTA. Retain a completed
         * search until another first-search actually reuses its slot. */
        if (cursor)
            cursor->finished = next == m->list.count;
        if (next < m->list.count) {
            if (!cursor) {
                /* Share immutable directory state between copies. During
                 * recursion protect saved ancestor DTAs, even if a separate
                 * counting pass has already reached the last sibling. */
                unsigned slot = MAP_SEARCHES;
                uint32_t stamp = listing_stamp(&m->list);
                for (index = 0; index < MAP_SEARCHES; ++index) {
                    MappedSearch *old = &m->searches[index];
                    if (!old->serial) { slot = index; break; }
                    if (old->drive == drive && !strcmp(old->path,path)) {
                        if (old->stamp == stamp) { cursor = old; break; }
                        slot = index;
                        continue;
                    }
                    if (!old->finished) continue;
                    size_t n = strlen(old->path);
                    if (old->drive == drive && (!n ||
                        (!strncmp(old->path,path,n) && path[n] == '\\'))) continue;
                    if (slot == MAP_SEARCHES) slot = index;
                }
                if (!cursor) {
                    if (slot == MAP_SEARCHES) return 8;
                    index = slot;
                    cursor = &m->searches[index];
                    if (++m->sequence == 0) ++m->sequence;
                    cursor->serial = m->sequence;
                }
                cursor->finished = 0;
                cursor->drive = drive;
                cursor->stamp = stamp;
                strcpy(cursor->path,path);
            }
            memset(out,0,43);
            out[1] = index;
            out[2] = next;
            out[3] = dirs;
            put32(out+4,cursor->serial);
        } else {
            memset(out,0,43);
        }
        out[0] = drive+1;
        out[21] = e->attr;
        put32(out+26,e->size);
        strcpy((char *)out+30,e->name);
        return 0;
    }
    if (cursor) cursor->finished = 1;
    return 18;
}

int mapped_service(MappedDrives *m, Cpu *cpu, GuestMemory *mem, DosDta dta, unsigned fn,
                   const char **fault)
{
    unsigned n = cpu->reg[DX] & 255;
    unsigned err = 0;
    if (fn == 0x19) {
        cpu->reg[AX] = (cpu->reg[AX]&0xff00u) | m->current;
        return 1;
    }
    if (fn == 0x0e) {
        if (!scan(m,n,"")) m->current = n;
        cpu->reg[AX] = (cpu->reg[AX]&0xff00u) | m->span;
        return 1;
    }
    if (fn == 0x36) {
        /* No native free-space information or fabricated capacity. */
        cpu->reg[AX] = 0xffff;
        return 1;
    }
    if (cpu->reg[AX] == 0x6900) {
        n = cpu->reg[BX] & 255;
        err = scan(m, n ? n-1 : m->current, "");
        if (!err) err = 1; /* available but no synthetic serial or label */
    } else if (fn == 0x3b) {
        char path[MAP_PATH];
        err = resolve(m,cpu,mem,0,&n,path);
        if (!err) err = scan(m,n,path);
        if (!err) strcpy(m->cwd[n],path);
    } else if (fn == 0x47) {
        unsigned drive = n ? n-1 : m->current;
        if (drive >= DRIVE_COUNT || !m->roots[drive]) err = 15;
        else {
            const char *cwd = m->cwd[drive];
            err = scan(m,drive,cwd);
            if (!err) {
                uint8_t *dst;
                size_t bytes = strlen(cwd)+1;
                if (!guest_borrow_mut(mem,cpu->ds,cpu->reg[SI],bytes,&dst))
                    *fault = "invalid DOS directory buffer";
                else memcpy(dst,cwd,bytes);
                cpu->reg[AX] = 0x0100;
            }
        }
    } else if (fn == 0x4e || fn == 0x4f) {
        err = find_file(m,cpu,mem,dta);
        if (!err) cpu->reg[AX] = 0;
    } else return 0;
    if (err == 8) *fault = "mapped directory or search limit exceeded";
    if (err == 5) *fault = "unsafe or unreadable mapped directory";
    if (err) {
        cpu->reg[AX] = err;
        cpu->flags |= CPU_FLAG_CF;
    } else cpu->flags &= ~CPU_FLAG_CF;
    return 1;
}
