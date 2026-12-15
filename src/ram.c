#include "ram.h"

const RamSettings ram_defaults = {72, 640, true, 128};

static HostAllocation try_size(const RamAdapter *adapter, RamClass memory,
                               size_t size, uint32_t reserve)
{
    if (reserve) {
        uint32_t available = adapter->total_free();
        if (available < reserve || size > available - reserve)
            return (HostAllocation){0};
    }
    HostAllocation block = adapter->try_alloc(memory, size);
    if (block.bytes && reserve && adapter->total_free() < reserve) {
        adapter->release(block);
        return (HostAllocation){0};
    }
    return block;
}

static HostAllocation try_class(RamSettings settings, const RamAdapter *adapter, RamClass memory)
{
    uint32_t reserve = adapter->total_free ? settings.reserve_kib * 1024ul : 0;
    uint32_t total = settings.max_kib;
    for (;;) {
        HostAllocation block = try_size(adapter, memory, (total - 8) * 1024ul, reserve);
        if (block.bytes || total == settings.min_kib)
            return block;
        total = total - settings.min_kib > 32 ? total - 32 : settings.min_kib;
    }
}

RamValidation ram_validate(RamSettings settings)
{
    /* Both host sizes and 32-bit Exec byte counts must fit before scaling. */
    const uint32_t limit_kib = (SIZE_MAX < UINT32_MAX ? SIZE_MAX : UINT32_MAX) / 1024ul;
    if (settings.min_kib < 72 || settings.min_kib > 640)
        return RAM_INVALID_MIN;
    if (settings.max_kib < 72 || settings.max_kib > 640 || settings.max_kib - 8 > limit_kib)
        return RAM_INVALID_MAX;
    if (settings.min_kib > settings.max_kib)
        return RAM_REVERSED_BOUNDS;
    if (settings.reserve_kib > limit_kib)
        return RAM_INVALID_RESERVE;
    return RAM_VALID;
}

HostAllocation ram_acquire(RamSettings settings, const RamAdapter *adapter)
{
    if (ram_validate(settings) != RAM_VALID)
        return (HostAllocation){0};

    if (settings.prefer_fast && adapter->has_fast_class) {
        HostAllocation block = try_class(settings, adapter, RAM_FAST);
        if (block.bytes)
            return block;
    }
    return try_class(settings, adapter, RAM_ANY);
}
