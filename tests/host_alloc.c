#include "ram.h"
#include <assert.h>

/* Record the platform calls, including the size Exec sees on release. */
static uint8_t tokens[2]; /* Distinct pointers; no actual backing needed. */
static size_t sizes[2];
static unsigned attempts, first_success, releases;
static const char *expected; /* F = Fast, A = Any, R = release, Q = query. */

static void expect(char call)
{
    assert(*expected == call);
    ++expected;
}

static void start(unsigned success, const char *calls)
{
    attempts = releases = 0;
    sizes[0] = sizes[1] = 70001;
    first_success = success;
    expected = calls;
}

void *record_alloc(size_t size)
{
#ifndef __KICK13__
    expect('A');
#endif
    assert(attempts < 2 && size == sizes[attempts]);
    ++attempts;
    return first_success && attempts >= first_success ? &tokens[attempts - 1] : NULL;
}

void record_free(void *bytes)
{
    expect('R');
    assert(attempts && bytes == &tokens[attempts - 1]);
    ++releases;
}

#ifdef __KICK13__
#include <exec/memory.h>
#include <proto/exec.h>

static const uint32_t *snapshots;

ULONG record_avail_mem(ULONG flags)
{
    expect('Q');
    assert(flags == MEMF_ANY);
    return *snapshots++;
}

APTR record_alloc_mem(ULONG size, ULONG flags)
{
    assert(flags == MEMF_FAST || flags == MEMF_ANY);
    expect(flags == MEMF_FAST ? 'F' : 'A');
    return record_alloc(size);
}

void record_free_mem(APTR bytes, ULONG size)
{
    assert(attempts && size == sizes[attempts - 1]);
    record_free(bytes);
}
#endif

static void single_attempt(RamClass memory, const char *success, const char *failure)
{
    start(1, success);
    HostAllocation block = host_ram.try_alloc(memory, 70001);
    assert(attempts == 1 && releases == 0);
    assert(block.bytes == &tokens[0] && block.size == 70001);
    host_ram.release(block);
    assert(!*expected);

    start(0, failure);
    block = host_ram.try_alloc(memory, 70001);
    assert(!block.bytes && !block.size && !*expected);
}

static void smaller_backing(void)
{
    RamSettings settings = {72, 104, true, 128};
#ifdef __KICK13__
    snapshots = (uint32_t[]){229392, 196624, 131072};
    start(2, "QFQFQR"); /* Retry smaller Fast, not same-size Any. */
#else
    start(2, "AAR");
#endif
    sizes[0] = 98320;
    sizes[1] = 65552;
    HostAllocation block = ram_acquire(settings, &host_ram);
    assert(block.bytes == &tokens[1] && block.size == 65552 && !releases);
    host_ram.release(block);
    assert(!*expected);
}

#ifdef __KICK13__
static void reserve_shortfall(void)
{
    RamSettings settings = {72, 104, false, 128};
    snapshots = (uint32_t[]){229392, 131071, 196624, 131072};
    start(1, "QAQRQAQR"); /* First postcheck is one byte short. */
    sizes[0] = 98320;
    sizes[1] = 65552;
    HostAllocation block = ram_acquire(settings, &host_ram);
    assert(block.bytes == &tokens[1] && block.size == 65552 && releases == 1);
    host_ram.release(block);
    assert(!*expected);
}
#endif

int main(void)
{
#ifdef __KICK13__
    assert(host_ram.has_fast_class);
    single_attempt(RAM_FAST, "FR", "F");
    snapshots = (uint32_t[]){0x81234567ul};
    start(0, "Q");
    assert(host_ram.total_free && host_ram.total_free() == 0x81234567ul);
    assert(!*expected);
    reserve_shortfall();
#else
    assert(!host_ram.has_fast_class && !host_ram.total_free);
    start(1, "");
    HostAllocation block = host_ram.try_alloc(RAM_FAST, 70001);
    assert(!block.bytes && !block.size && !*expected);
#endif
    single_attempt(RAM_ANY, "AR", "A");
    smaller_backing();
    return 0;
}
