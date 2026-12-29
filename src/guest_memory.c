#include "guest_memory.h"
#include "dos_layout.h"
#include "console.h"

#define LINEAR_LIMIT 0x100000ul

int guest_valid(const GuestMemory *memory)
{
    return memory && memory->bytes && memory->length && memory->length <= memory->capacity &&
           memory->base < LINEAR_LIMIT && memory->length <= LINEAR_LIMIT - memory->base;
}

static int checked_range(const GuestMemory *memory, uint16_t segment, uint16_t offset,
                         size_t count, uint8_t **span)
{
    if (!guest_valid(memory))
        return 0;
    if (!count) {
        *span = NULL;
        return 1;
    }
    if (count > 0x10000ul - offset)
        return 0;
    uint32_t linear = (uint32_t)segment * 16ul + offset;
    if (linear >= LINEAR_LIMIT || count > LINEAR_LIMIT - linear || linear < memory->base)
        return 0;
    uint32_t index = linear - memory->base;
    if (index >= memory->length || count > memory->length - index)
        return 0;
    *span = memory->bytes + index;
    return 1;
}

int guest_mapped(const GuestMemory *memory, uint16_t segment, uint16_t offset)
{
    uint8_t *p;
    return checked_range(memory, segment, offset, 1, &p);
}

/* Only a miss outside RAM may request the colour text aperture. Neither
 * execution targets nor loader/stream borrows can reach this mapping. */
static int operand(const GuestMemory *m, uint16_t segment, uint16_t offset,
                   size_t width, uint8_t **span)
{
    if (checked_range(m, segment, offset, width, span))
        return 1;
    if (!m || !m->console || !guest_valid(m) || width > 0x10000ul - offset)
        return 0;
    uint32_t address = (uint32_t)segment * 16ul + offset;
    if (address < 0xb8000ul || address >= 0xc0000ul || width > 0xc0000ul - address ||
        (address < m->base + m->length && address + width > m->base))
        return 0;
    Console *c = m->console;
    if (!c->mapped) {
        c->display = c->acquire(1);
        if (!c->display)
            return 0;
        c->mapped = 1;
    }
    *span = (uint8_t *)c->display->bytes + (address - 0xb8000ul);
    return 1;
}

int guest_operand_mut(GuestMemory *m, uint16_t s, uint16_t off, size_t n, uint8_t **p)
{
    return p && operand(m,s,off,n,p);
}

int guest_read8(const GuestMemory *memory, uint16_t segment, uint16_t offset, uint8_t *value)
{
    uint8_t *p;
    if (!value || !operand(memory, segment, offset, 1, &p))
        return 0;
    *value = p[0];
    return 1;
}

/* A partial RAM overlap must still fail as a single checked access. */
static int unavailable_display(const GuestMemory *memory, GuestDataMode mode,
                               uint16_t segment, uint16_t offset, unsigned width)
{
    if ((mode != GUEST_DISPLAY_UNAVAILABLE && mode != GUEST_DOS_DATA &&
         mode != GUEST_DOS4_DATA) || !guest_valid(memory))
        return 0;
    uint32_t start = (uint32_t)segment * 16ul + offset;
    uint32_t end = start + width;
    return start >= 0x44au && end <= 0x44eu &&
           (end <= memory->base || start >= memory->base + memory->length);
}

int guest_dbcs_available(const GuestMemory *memory)
{
    return guest_valid(memory) && (memory->base >= DBCS_LINEAR + 2 ||
                                  memory->base + memory->length <= DBCS_LINEAR);
}

/* A read-only BIOS data view for a session that has already selected text.
 * No IVT, hardware or writable low-memory mapping. */
static int video_info(const GuestMemory *m, GuestDataMode mode, uint32_t address, uint8_t *out)
{
    if (!m || !m->console || !out ||
        (mode != GUEST_DOS_DATA && mode != GUEST_DOS4_DATA) ||
        !(m->console->mapped || m->console->active || m->console->bios) ||
        !guest_valid(m) || m->base < 0x487)
        return 0;
    const TextDisplay *d = m->console->display;
    /* The installed adapter and switches are independent of page storage.
     * Do not fabricate a word spanning the start of actual guest RAM. */
    if (address == 0x487 || address == 0x488) {
        if (m->base < 0x489)
            return 0;
        *out = address == 0x487 ? 0 : 7;
        return 1;
    }
    if (!d)
        return 0;
    switch (address) {
    case 0x449: *out = 3; break;
    case 0x44a: *out = TEXT_COLS; break;
    case 0x44b: case 0x44c: case 0x44e: *out = 0; break;
    case 0x44d: *out = TEXT_PAGE >> 8; break;
    case 0x44f: *out = d->page * (TEXT_PAGE >> 8); break;
    case 0x460: *out = d->end; break;
    case 0x461: *out = d->start; break;
    case 0x462: *out = d->page; break;
    case 0x463: *out = 0xd4; break;
    case 0x464: *out = 3; break;
    case 0x465: *out = d->blink ? 0x29 : 9; break;
    case 0x484: *out = TEXT_ROWS - 1; break;
    case 0x485: *out = 8; break;
    case 0x486: *out = 0; break;
    default:
        if (address < 0x450 || address >= 0x460)
            return 0;
        TextCursor p = d->cursor[(address - 0x450) / 2];
        *out = (address & 1) ? p.row : p.col;
    }
    return 1;
}

int guest_data8(const GuestMemory *memory, GuestDataMode mode, uint16_t segment,
                uint16_t offset, uint8_t *value)
{
    if (guest_read8(memory, segment, offset, value))
        return 1;
    uint32_t linear = (uint32_t)segment * 16ul + offset;
    if (video_info(memory, mode, linear, value))
        return 1;
    /* XT-class system model, data only. Actual mapped bytes won above. */
    if (linear == 0xffffeul && value && guest_valid(memory) &&
        (mode == GUEST_DOS_DATA || mode == GUEST_DOS4_DATA)) {
        *value = 0xfe;
        return 1;
    }
    int unavailable_date = (mode == GUEST_DOS_DATA || mode == GUEST_DOS4_DATA) &&
                           guest_valid(memory) &&
                           linear >= 0xffff5ul && linear <= 0xffffcul;
    int table = mode == GUEST_DOS4_DATA && linear >= DBCS_LINEAR &&
                linear < DBCS_LINEAR + 2 && guest_dbcs_available(memory);
    if (!value || (!table && !unavailable_date && !unavailable_display(memory, mode, segment, offset, 1)))
        return 0;
    *value = 0;
    return 1;
}

int guest_data16(const GuestMemory *memory, GuestDataMode mode, uint16_t segment,
                 uint16_t offset, uint16_t *value)
{
    if (guest_read16(memory, segment, offset, value))
        return 1;
    uint32_t linear = (uint32_t)segment * 16ul + offset;
    uint8_t lo, hi;
    if (offset != 0xffff && value && video_info(memory, mode, linear, &lo) &&
        video_info(memory, mode, linear+1, &hi)) {
        *value = lo | ((uint16_t)hi << 8);
        return 1;
    }
    int table = mode == GUEST_DOS4_DATA && offset != 0xffff &&
                (uint32_t)segment * 16ul + offset == DBCS_LINEAR && guest_dbcs_available(memory);
    if (!value || (!table && !unavailable_display(memory, mode, segment, offset, 2)))
        return 0;
    *value = 0;
    return 1;
}

int guest_write8(GuestMemory *memory, uint16_t segment, uint16_t offset, uint8_t value)
{
    uint8_t *p;
    if (!operand(memory, segment, offset, 1, &p))
        return 0;
    p[0] = value;
    return 1;
}

int guest_read16(const GuestMemory *memory, uint16_t segment, uint16_t offset, uint16_t *value)
{
    uint8_t *p;
    if (!value || !operand(memory, segment, offset, 2, &p))
        return 0;
    *value = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
    return 1;
}

int guest_write16(GuestMemory *memory, uint16_t segment, uint16_t offset, uint16_t value)
{
    uint8_t *p;
    if (!operand(memory, segment, offset, 2, &p))
        return 0;
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    return 1;
}

int guest_borrow(const GuestMemory *memory, uint16_t segment, uint16_t offset,
                 size_t count, const uint8_t **span)
{
    uint8_t *p;
    if (!span || !checked_range(memory, segment, offset, count, &p))
        return 0;
    *span = p;
    return 1;
}

int guest_borrow_mut(GuestMemory *memory, uint16_t segment, uint16_t offset,
                     size_t count, uint8_t **span)
{
    return span && checked_range(memory, segment, offset, count, span);
}
