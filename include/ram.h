#ifndef ALUDE_RAM_H
#define ALUDE_RAM_H

#include "host.h"
#include <stdbool.h>

typedef struct {
    uint32_t min_kib, max_kib; /* Conventional totals, including low addresses. */
    bool prefer_fast;
    uint32_t reserve_kib;
} RamSettings;

extern const RamSettings ram_defaults;

typedef enum {
    RAM_VALID, RAM_INVALID_MIN, RAM_INVALID_MAX, RAM_REVERSED_BOUNDS, RAM_INVALID_RESERVE
} RamValidation;

/* Check conventional totals and byte-count limits without allocating. */
RamValidation ram_validate(RamSettings settings);

typedef enum { RAM_ANY, RAM_FAST } RamClass;

typedef struct {
    bool has_fast_class;
    uint32_t (*total_free)(void); /* All classes, in bytes; NULL if unsupported. */
    /* One exact attempt, no fallback. Return {NULL, 0} on failure. */
    HostAllocation (*try_alloc)(RamClass memory, size_t size);
    void (*release)(HostAllocation allocation);
} RamAdapter;

/* The platform allocator also supplies the CLI workspace, which needs
 * uint16_t alignment. Guest backing itself may start at any byte. */
extern const RamAdapter host_ram;

/* Returns {NULL, 0} on failure. Release a success once via the same adapter. */
HostAllocation ram_acquire(RamSettings settings, const RamAdapter *adapter);

#endif
