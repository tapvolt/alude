#ifndef ALUDE_GUEST_MEMORY_H
#define ALUDE_GUEST_MEMORY_H

#include <stddef.h>
#include <stdint.h>

/* Caller-owned storage. bytes[0] maps to base; length is the mapped byte
 * count, not the size of any file loaded into it. */
typedef struct {
    uint8_t *bytes;
    size_t capacity;
    uint32_t base;
    size_t length;
    struct Console *console; /* Optional data-only overlay. Never part of DOS RAM. */
} GuestMemory;

/* Nonzero on success. Failure leaves storage and read results unchanged.
 * guest_valid checks just the map, without looking up an address.
 * guest_mapped checks one target byte without reading it. */
int guest_valid(const GuestMemory *memory);
int guest_mapped(const GuestMemory *memory, uint16_t segment, uint16_t offset);
int guest_read8(const GuestMemory *memory, uint16_t segment, uint16_t offset, uint8_t *value);
int guest_write8(GuestMemory *memory, uint16_t segment, uint16_t offset, uint8_t value);

int guest_read16(const GuestMemory *memory, uint16_t segment, uint16_t offset, uint16_t *value);
int guest_write16(GuestMemory *memory, uint16_t segment, uint16_t offset, uint16_t value);

/* Both DOS modes add byte-only date reads. DOS 4 also exposes the
 * immutable empty lead-byte list to checked data operands only. */
int guest_dbcs_available(const GuestMemory *memory);
typedef enum { GUEST_RAM_ONLY, GUEST_DISPLAY_UNAVAILABLE, GUEST_DOS_DATA, GUEST_DOS4_DATA } GuestDataMode;
int guest_data8(const GuestMemory *memory, GuestDataMode mode, uint16_t segment,
                uint16_t offset, uint8_t *value);
int guest_data16(const GuestMemory *memory, GuestDataMode mode, uint16_t segment,
                 uint16_t offset, uint16_t *value);

/* Setup and I/O borrows end before guest execution. An empty borrow on a
 * valid map succeeds with NULL. Failure leaves the output unchanged. */
int guest_borrow(const GuestMemory *memory, uint16_t segment, uint16_t offset,
                 size_t count, const uint8_t **span);
/* Checked memory operands, including the optional colour display. */
int guest_operand_mut(GuestMemory *m, uint16_t s, uint16_t off, size_t n, uint8_t **p);
int guest_borrow_mut(GuestMemory *memory, uint16_t segment, uint16_t offset,
                     size_t count, uint8_t **span);

#endif
