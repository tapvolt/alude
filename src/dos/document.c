#include "document.h"
#include <string.h>

/* No directory walk. A bounded match against two synthetic leaves also
 * excludes embedded volume qualifiers, device names and trailing data. */
static int document_slot(const GuestMemory *m, uint16_t segment, uint16_t offset)
{
    const uint8_t *name;
    for (unsigned i = 0; i <= 11; i++) {
        if (!guest_borrow(m,segment,offset,i+1,&name))
            return -1;
        if (!name[i]) {
            if (i >= 2 && (name[0]=='C' || name[0]=='c') && name[1]==':')
                name += 2;
            if (*name=='\\')
                ++name;
            const char *path = (const char *)name;
            if (strlen(path) != 8)
                return -1;
            char leaf[9];
            for (unsigned j = 0; j < 8; ++j) {
                unsigned ch = name[j];
                if (ch >= 'a' && ch <= 'z')
                    ch -= 'a' - 'A';
                leaf[j] = (char)ch;
            }
            leaf[8] = 0;
            if (!strcmp(leaf, "EDIT.TXT")) return 0;
            if (!strcmp(leaf, "EDIT.$$$")) return 1;
            return -1;
        }
    }
    return -1;
}

unsigned document_io(Document *root, GuestMemory *m, Cpu *cpu, unsigned handle)
{
    uint16_t *r = cpu->reg;
    unsigned fn = r[AX] >> 8;
    int opening = fn == 0x3d || fn == 0x3c;
    Document *f = document_active(root);
    int slot = 0;
    if (opening || fn == 0x43 || fn == 0x41 || fn == 0x56) {
        if (fn == 0x43 && r[AX] != 0x4300) return 1;
        slot = document_slot(m, cpu->ds, r[DX]);
        if (slot < 0 || (slot && !root->writable)) return 2;
        f = root + slot;
        if (!f->exists && fn != 0x3c) return 2;
    }
    if (fn == 0x43) {
        r[CX] = root->writable ? 0 : 1;
        return 0;
    }
    if (fn == 0x41) {
        if (!root->writable) return 5;
        f->exists = f->dirty = f->saved = 0;
        f->size = f->pos = 0;
        return 0;
    }
    if (fn == 0x56) {
        if (!root->writable || slot != 1 || root->exists || !f->saved ||
            f->dirty || document_slot(m, cpu->es, r[DI]) != 0)
            return 5;
        /* Move only file contents, keeping authority on the root. */
        memcpy(root->data, f->data, f->size);
        root->size = f->size;
        root->saved = root->exists = 1;
        memset(f, 0, sizeof *f);
        return 0;
    }
    if (opening) {
        unsigned access = fn == 0x3c ? 2 : (r[AX] & 7);
        if (access > 2) return 12;
        if (handle == 0xffff || (access && !root->writable)) return 5;
        root->staging = (unsigned)slot;
        f->exists = 1;
        f->access = access;
        f->pos = 0;
        if (fn == 0x3c) {
            f->size = 0;
            f->dirty = 1;
        }
        r[AX] = handle;
        return 0;
    }
    if (fn == 0x42) {
        unsigned origin = r[AX] & 255;
        if (origin > 2) return 1;
        uint32_t delta = (uint32_t)r[CX] << 16 | r[DX];
        uint32_t base = origin == 2 ? f->size : origin == 1 ? f->pos : 0;
        /* Unsigned addition maps a small negative displacement into range.
         * Negative results and all large positive values exceed our limit. */
        uint32_t next = base + delta;
        if (next > DOCUMENT_LIMIT) return 25;
        r[DX] = 0;
        r[AX] = f->pos = (uint16_t)next;
        return 0;
    }
    unsigned n = r[CX];
    if (fn == 0x3f) {
        uint8_t *dst;
        if (f->access == 1) return 5;
        if (n && !guest_borrow_mut(m,cpu->ds,r[DX],n,&dst)) return 5;
        unsigned available = f->pos < f->size ? f->size - f->pos : 0;
        if (n > available) n = available;
        if (n) memcpy(dst,f->data + f->pos,n);
    } else {
        const uint8_t *src;
        if (!root->writable || !f->access) return 5;
        if (n > (unsigned)DOCUMENT_LIMIT - f->pos) return 112;
        if (n && !guest_borrow(m,cpu->ds,r[DX],n,&src)) return 5;
        if (f->pos > f->size)
            memset(f->data+f->size,0,f->pos-f->size);
        if (n) memcpy(f->data+f->pos,src,n);
        if (!n || f->pos+n > f->size)
            f->size = f->pos+n;
        f->dirty = 1;
    }
    f->pos += n;
    r[AX] = n;
    return 0;
}
