#include "guest_memory.h"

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

int guest_read8(const GuestMemory *memory, uint16_t segment, uint16_t offset, uint8_t *value)
{
    uint8_t *p;
    if (!value || !checked_range(memory, segment, offset, 1, &p))
        return 0;
    *value = p[0];
    return 1;
}

int guest_write8(GuestMemory *memory, uint16_t segment, uint16_t offset, uint8_t value)
{
    uint8_t *p;
    if (!checked_range(memory, segment, offset, 1, &p))
        return 0;
    p[0] = value;
    return 1;
}

int guest_read16(const GuestMemory *memory, uint16_t segment, uint16_t offset, uint16_t *value)
{
    uint8_t *p;
    if (!value || !checked_range(memory, segment, offset, 2, &p))
        return 0;
    *value = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
    return 1;
}

int guest_write16(GuestMemory *memory, uint16_t segment, uint16_t offset, uint16_t value)
{
    uint8_t *p;
    if (!checked_range(memory, segment, offset, 2, &p))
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
