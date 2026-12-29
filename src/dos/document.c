#include "document.h"
#include <string.h>

/* No directory walk. A bounded match against one synthetic leaf also
 * excludes embedded volume qualifiers, device names and trailing data. */
static int matches_name(const Cpu *cpu, const GuestMemory *m)
{
    uint16_t dx = cpu->reg[DX];
    const uint8_t *name;
    for (unsigned i = 0; i <= 11; i++) {
        if (!guest_borrow(m,cpu->ds,dx,i+1,&name))
            return 0;
        if (!name[i]) {
            if (i >= 2 && (name[0]=='C' || name[0]=='c') && name[1]==':')
                name += 2;
            if (*name=='\\')
                ++name;
            const char *leaf = "EDIT.TXT";
            while (*leaf) {
                unsigned ch = *name++;
                if (ch >= 'a' && ch <= 'z')
                    ch -= 32;
                if (ch != (unsigned)*leaf++)
                    return 0;
            }
            return *name == 0;
        }
    }
    return 0;
}

unsigned document_io(Document *f, GuestMemory *m, Cpu *cpu, unsigned handle)
{
    uint16_t *r = cpu->reg;
    unsigned fn = r[AX] >> 8;
    if (fn == 0x43) {
        if (r[AX] != 0x4300) return 1;
        if (!matches_name(cpu,m)) return 2;
        r[CX] = f->writable ? 0 : 1;
        return 0;
    }
    if (fn == 0x3d || fn == 0x3c) {
        unsigned access = fn == 0x3c ? 2 : (r[AX] & 7);
        if (!matches_name(cpu,m)) return 2;
        if (access > 2) return 12;
        if (handle == 0xffff || (access && !f->writable)) return 5;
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
        if (!f->writable || !f->access) return 5;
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
