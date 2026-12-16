#include "ram.h"
#include <assert.h>
#include <string.h>

/* Opaque pointer tokens: the policy must not touch the backing. */
static uint8_t tokens[38];
static HostAllocation live;
static unsigned attempts;
static RamClass classes[38];
static size_t sizes[38];
static size_t largest_fast, largest_any;
static uint32_t snapshots[76];
static unsigned queries, calls;
static char trace[4 * 38 + 1]; /* Query, Attempt, Query, Release per candidate. */

static void record(char call)
{
    assert(calls < sizeof trace - 1);
    trace[calls++] = call;
    trace[calls] = 0;
}

static void start(size_t fast, size_t any)
{
    assert(!live.bytes);
    attempts = queries = calls = 0;
    trace[0] = 0;
    largest_fast = fast;
    largest_any = any;
    for (size_t i = 0; i < sizeof snapshots / sizeof snapshots[0]; ++i)
        snapshots[i] = 1048576; /* Ample total free, possibly fragmented. */
}

static HostAllocation try_alloc(RamClass memory, size_t size)
{
    assert(!live.bytes && attempts < sizeof tokens);
    record('A');
    classes[attempts] = memory;
    sizes[attempts++] = size;
    if (size > (memory == RAM_FAST ? largest_fast : largest_any))
        return (HostAllocation){0};
    live = (HostAllocation){&tokens[attempts - 1], size};
    return live;
}

static void release(HostAllocation allocation)
{
    assert(live.bytes && allocation.bytes == live.bytes && allocation.size == live.size);
    record('R');
    live = (HostAllocation){0};
}

static uint32_t total_free(void)
{
    record('Q');
    assert(queries < sizeof snapshots / sizeof snapshots[0]);
    return snapshots[queries++];
}

static const RamAdapter amiga_host = {true, total_free, try_alloc, release};
static const RamAdapter unrestricted = {false, NULL, try_alloc, release};

static void default_maximum(void)
{
    start(0, 647184);
    HostAllocation result = ram_acquire(ram_defaults, &unrestricted);
    assert(attempts == 1 && classes[0] == RAM_ANY && sizes[0] == 647184);
    assert(result.bytes == &tokens[0] && result.size == 647184);
    unrestricted.release(result);
}

static void invalid_settings(void)
{
    static const RamSettings invalid[] = {
        {0, 72, false, 0}, {71, 72, false, 0}, {73, 72, false, 0},
        {72, 641, false, 0}, {72, UINT32_MAX, true, 128},
        {72, 640, true, 4194304}, {72, 640, false, UINT32_MAX}
    };
    start(0, 0);
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        HostAllocation result = ram_acquire(invalid[i], &unrestricted);
        assert(!result.bytes && !result.size && !calls);
        result = ram_acquire(invalid[i], &amiga_host);
        assert(!result.bytes && !result.size && !calls);
    }
}

/* Program KiB; each host request must also cover the environment. */
static const unsigned default_kib[] = {
    632, 600, 568, 536, 504, 472, 440, 408, 376, 344,
    312, 280, 248, 216, 184, 152, 120, 88, 64
};

static void check_pass(unsigned first, RamClass memory, const unsigned *kib, unsigned count)
{
    assert(first + count <= attempts);
    for (unsigned i = 0; i < count; ++i) {
        assert(classes[first + i] == memory);
        assert(sizes[first + i] == kib[i] * 1024ul + 16);
    }
}

static void unrestricted_fallback(void)
{
    start(0, 65552);
    HostAllocation result = ram_acquire(ram_defaults, &unrestricted);
    assert(attempts == 19 && result.bytes == &tokens[18] && result.size == 65552);
    check_pass(0, RAM_ANY, default_kib, 19);
    unrestricted.release(result);

    start(0, 65551);
    result = ram_acquire(ram_defaults, &unrestricted);
    assert(!result.bytes && !result.size && attempts == 19);
    check_pass(0, RAM_ANY, default_kib, 19);
}

static void both_passes(uint32_t min, uint32_t max, const unsigned *kib, unsigned count)
{
    RamSettings settings = {min, max, true, 0};
    start(0, 0);
    HostAllocation result = ram_acquire(settings, &amiga_host);
    assert(!result.bytes && !result.size && !live.bytes);
    assert(!queries && attempts == 2 * count);
    check_pass(0, RAM_FAST, kib, count);
    check_pass(count, RAM_ANY, kib, count);
}

static void prefer_smaller_fast(void)
{
    start(253968, 516112); /* 248 vs 504 KiB of program space. */
    HostAllocation result = ram_acquire(ram_defaults, &amiga_host);
    assert(attempts == 13 && result.bytes == &tokens[12] && result.size == 253968);
    check_pass(0, RAM_FAST, default_kib, 13);
    /* No postcheck on the twelve fragmented failures. */
    assert(!strcmp(trace, "QAQAQAQA" "QAQAQAQA" "QAQAQAQA" "QAQ"));
    amiga_host.release(result);
}

static void restart_at_maximum(void)
{
    RamSettings settings = {72, 104, true, 0};
    start(0, 98320);
    HostAllocation result = ram_acquire(settings, &amiga_host);
    assert(!strcmp(trace, "AAA"));
    check_pass(0, RAM_FAST, (unsigned[]){96, 64}, 2);
    check_pass(2, RAM_ANY, (unsigned[]){96}, 1);
    assert(result.bytes == &tokens[2] && result.size == 98320);
    amiga_host.release(result);
}

static void insufficient_free(void)
{
    RamSettings settings = ram_defaults;
    settings.max_kib = 72;
    settings.prefer_fast = false;
    static const uint32_t below[] = {196623, 196608, 131071, 0};
    for (size_t i = 0; i < sizeof below / sizeof below[0]; ++i) {
        start(65552, 65552);
        snapshots[0] = below[i];
        HostAllocation result = ram_acquire(settings, &amiga_host);
        assert(!result.bytes && !result.size && !live.bytes);
        assert(!strcmp(trace, "Q"));
    }
}

static void reserve_race(void)
{
    RamSettings settings = ram_defaults;
    settings.max_kib = 104;
    settings.prefer_fast = false;
    start(98320, 98320);
    snapshots[0] = 229392;
    snapshots[1] = 131071; /* Lost one byte of headroom after allocation. */
    snapshots[2] = 196624;
    snapshots[3] = 131072;
    HostAllocation result = ram_acquire(settings, &amiga_host);
    assert(!strcmp(trace, "QAQRQAQ"));
    check_pass(0, RAM_ANY, (unsigned[]){96, 64}, 2);
    assert(result.bytes == &tokens[1] && result.size == 65552);
    amiga_host.release(result);
    assert(!strcmp(trace, "QAQRQAQR") && !live.bytes);
}

static void reserve_exhaustion(void)
{
    RamSettings settings = {72, 104, false, 1};
    start(98320, 98320);
    snapshots[0] = 66576; /* Skip 96 KiB plus environment. */
    snapshots[1] = 66576;
    snapshots[2] = 1023; /* Reject even the minimum and release it. */
    HostAllocation result = ram_acquire(settings, &amiga_host);
    assert(!result.bytes && !result.size && !live.bytes);
    assert(!strcmp(trace, "QQAQR"));
    check_pass(0, RAM_ANY, (unsigned[]){64}, 1);
}

static void largest_reserve(void)
{
    RamSettings settings = {72, 72, false, 4194303};
    start(0, 65552);
    snapshots[0] = UINT32_MAX; /* Even this leaves only 1023 bytes available. */
    HostAllocation result = ram_acquire(settings, &amiga_host);
    assert(!result.bytes && !result.size && !strcmp(trace, "Q"));
    result = ram_acquire(settings, &unrestricted);
    assert(result.bytes == &tokens[0] && result.size == 65552);
    unrestricted.release(result);
}

int main(void)
{
    default_maximum();
    invalid_settings();
    unrestricted_fallback();
    both_passes(72, 640, default_kib, 19);
    both_passes(72, 72, (unsigned[]){64}, 1);
    both_passes(90, 154, (unsigned[]){146, 114, 82}, 3);
    both_passes(90, 125, (unsigned[]){117, 85, 82}, 3);
    both_passes(90, 91, (unsigned[]){83, 82}, 2);
    prefer_smaller_fast();
    restart_at_maximum();
    insufficient_free();
    reserve_race();
    reserve_exhaustion();
    largest_reserve();
    return 0;
}
