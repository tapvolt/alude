#include "search.h"
#include <string.h>

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

/* One canonical spelling per component, including reserved device stems. */
static int valid_name(const char *name)
{
    size_t n = 0;
    while (name[n] && name[n] != '.') {
        if (n == 8)
            return 0;
        ++n;
    }
    if (!n || (name[n] && (!name[n + 1] || strlen(name + n + 1) > 3)))
        return 0;
    for (size_t i = 0; name[i]; ++i) {
        char c = name[i];
        if (i != n && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            c != '_' && c != '-')
            return 0;
    }
    if (n == 3 && (!memcmp(name, "CON", 3) || !memcmp(name, "NUL", 3) ||
                   !memcmp(name, "PRN", 3) || !memcmp(name, "AUX", 3)))
        return 0;
    return !(n == 4 && name[3] >= '0' && name[3] <= '9' &&
             (!memcmp(name, "COM", 3) || !memcmp(name, "LPT", 3)));
}

int dos_drive_valid(const DosDrive *drive)
{
    if (drive->count > DOS_ENTRY_LIMIT || (drive->count && !drive->entries))
        return 0;
    for (unsigned i = 0; i < drive->count; ++i) {
        const DosEntry *e = &drive->entries[i];
        if (!memchr(e->name, 0, sizeof e->name) || !valid_name(e->name) ||
            (e->attr & ~0x31u) || ((e->attr & 16) && e->size))
            return 0;
        if (e->parent > i || (e->parent && !(drive->entries[e->parent - 1].attr & 16)))
            return 0;
        for (unsigned j = 0; j < i; ++j)
            if (drive->entries[j].parent == e->parent &&
                !strcmp(drive->entries[j].name, e->name))
                return 0;
    }
    return 1;
}

static int directory(const DosDrive *drive, char *path)
{
    unsigned parent = 0;
    if (path[0] != 'C' || path[1] != ':' || path[2] != '\\')
        return -1;
    path += 3;
    while (strcmp(path, "*.*")) {
        char *end = strchr(path, '\\');
        if (!end)
            return -1;
        *end = 0;
        if (!valid_name(path))
            return -1;
        unsigned i;
        for (i = 0; i < drive->count; ++i) {
            const DosEntry *e = &drive->entries[i];
            if (e->parent == parent && (e->attr & 16) && !strcmp(path, e->name))
                break;
        }
        if (i == drive->count)
            return -1;
        parent = i + 1;
        path = end + 1;
    }
    return (int)parent;
}

void dos_search_validated(Cpu *cpu, GuestMemory *memory, DosDta dta, const DosDrive *drive)
{
    unsigned parent, next, dirs;
    uint8_t *record;
    if (!guest_borrow_mut(memory, dta.segment, dta.offset, 43, &record))
        goto invalid;
    if (cpu->reg[AX] >> 8 == 0x4e) {
        char path[68];
        unsigned start = cpu->reg[DX];
        for (unsigned i = 0; ; ++i) {
            uint8_t b;
            if (i == sizeof path || start + i > 0xffff ||
                !guest_read8(memory, cpu->ds, start + i, &b) || b > 127)
                goto invalid;
            path[i] = upper((char)b);
            if (!b)
                break;
        }
        int index = directory(drive, path);
        if (index < 0 || (cpu->reg[CX] & ~0x31u))
            goto invalid;
        parent = (unsigned)index;
        next = 0;
        dirs = cpu->reg[CX] & 16;
    } else {
        /* Guest-controlled continuation, never a host address. */
        parent = record[1];
        next = record[2];
        dirs = record[3];
        if (record[0] != 3 || parent > drive->count || next > drive->count ||
            (parent && !(drive->entries[parent - 1].attr & 16)) || (dirs & ~16u))
            goto exhausted;
    }
    for (; next < drive->count; ++next) {
        const DosEntry *e = &drive->entries[next];
        if (e->parent != parent || ((e->attr & 16) && !dirs))
            continue;
        memset(record, 0, 43);
        record[0] = 3;
        record[1] = parent;
        record[2] = next + 1;
        record[3] = dirs;
        record[21] = e->attr;
        for (unsigned i = 0; i < 4; ++i)
            record[26 + i] = (uint8_t)(e->size >> (8 * i));
        memcpy(record + 30, e->name, strlen(e->name));
        cpu->flags &= ~CPU_FLAG_CF;
        cpu->reg[AX] = 0;
        return;
    }
exhausted:
    dos_no_more_files(cpu);
    return;
invalid:
    cpu->reg[AX] = 3;
    cpu->flags |= CPU_FLAG_CF;
}
