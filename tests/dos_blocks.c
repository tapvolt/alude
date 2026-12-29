#include "dos_blocks.h"
#include <assert.h>
#include <string.h>

/* Unaligned guards are mapped but not part of the arena. */
static uint8_t bytes[1 + 16 + 65536 + 1];
static GuestMemory memory = {.bytes = bytes, sizeof bytes, 0xffff, sizeof bytes};

static void check_capacity(const DosBlocks *blocks, uint16_t psp, uint16_t expected)
{
    uint16_t count = 0;
    assert(dos_program_capacity(blocks, psp, &count) && count == expected);
}

static void launch_end(void)
{
    DosBlocks blocks = {&memory, 0x1000, 0x1040, 3, {
        {0x1000, 2, DOS_RESERVED, 0},
        {0x1002, 0x21, DOS_PROGRAM, 0x1002},
        {0x1023, 0x1d, DOS_FREE, 0}
    }};
    uint16_t end = 0;
    assert(dos_program_end(&blocks, 0x1002, &end) && end == 0x1023);

    check_capacity(&blocks, 0x1002, 0x3e);
    assert(dos_owned_capacity(&blocks, 0x1002, 0x1000, &end) && !end);
    assert(dos_owned_capacity(&blocks, 0x1002, 0x1003, &end) && !end);
    assert(dos_owned_capacity(&blocks, 0x1002, 0x1023, &end) && !end);
    assert(!dos_owned_capacity(&blocks, 0x1002, 0x1002, NULL));
    end = 0x1023;
    assert(!dos_program_capacity(&blocks, 0x1000, &end) && end == 0x1023);
    assert(!dos_program_capacity(&blocks, 0x1002, NULL));

    /* The last paragraph is mapped, but its exclusive end is not a word. */
    GuestMemory high = {.bytes = bytes, sizeof bytes, 0xffe00, 512};
    DosBlocks top = {&high, 0xffe0, 0x10000, 2, {
        {0xffe0, 31, DOS_PROGRAM, 0xffe0}, {0xffff, 1, DOS_FREE, 0}
    }};
    assert(dos_program_end(&top, 0xffe0, &end) && end == 0xffff);
    check_capacity(&top, 0xffe0, 32);
    assert(dos_resize(&top, 0xffe0, 0xffe0, 32) == DOS_BLOCK_OK);
    assert(top.used == 1 && top.records[0].count == 32);
    assert(!dos_program_end(&top, 0xffe0, &end) && end == 0xffff);
    check_capacity(&top, 0xffe0, 32); /* Count fits even when the end does not. */
}

static DosBlocks before;
static uint8_t saved[sizeof bytes];

static void snapshot(const DosBlocks *blocks)
{
    memcpy(&before, blocks, sizeof before);
    memcpy(saved, bytes, sizeof bytes);
}

static void unchanged(const DosBlocks *blocks)
{
    assert(!memcmp(&before, blocks, sizeof before));
    assert(!memcmp(saved, bytes, sizeof bytes));
}

static void check(const DosBlocks *blocks, const DosBlocks *expected)
{
    assert(blocks->memory == expected->memory);
    assert(blocks->first == expected->first && blocks->limit == expected->limit);
    assert(blocks->used == expected->used);
    for (unsigned i = 0; i < expected->used; ++i) {
        const DosBlock *a = &blocks->records[i], *b = &expected->records[i];
        assert(a->start == b->start && a->count == b->count);
        assert(a->kind == b->kind && a->owner == b->owner);
    }
}

static void reject_allocate(DosBlocks *blocks, uint16_t psp, uint32_t count, DosBlockResult result)
{
    uint16_t start = 0xdead;
    snapshot(blocks);
    assert(dos_allocate(blocks, psp, count, &start) == result);
    assert(start == 0xdead);
    unchanged(blocks);
}

static void first_fit(void)
{
    DosBlocks blocks = {&memory, 0x1000, 0x1020, 6, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 1, DOS_FREE, 0},
        {0x1011, 1, DOS_RESERVED, 0}, {0x1012, 6, DOS_FREE, 0},
        {0x1018, 4, DOS_RESERVED, 0}, {0x101c, 4, DOS_FREE, 0}
    }};
    uint16_t start;
    check_capacity(&blocks, 0x1000, 17); /* Stop at the first reservation. */
    reject_allocate(&blocks, 0, 1, DOS_BLOCK_INVALID);
    reject_allocate(&blocks, 0x1001, 1, DOS_BLOCK_INVALID);
    reject_allocate(&blocks, 0x1000, 0, DOS_BLOCK_INVALID);
    reject_allocate(&blocks, 0x1000, UINT32_MAX, DOS_BLOCK_INVALID);
    reject_allocate(&blocks, 0x1000, 7, DOS_BLOCK_NO_MEMORY);
    assert(dos_allocate(&blocks, 0x1000, 4, &start) == DOS_BLOCK_OK && start == 0x1012);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x1020, 7, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 1, DOS_FREE, 0},
        {0x1011, 1, DOS_RESERVED, 0}, {0x1012, 4, DOS_AUXILIARY, 0x1000},
        {0x1016, 2, DOS_FREE, 0}, {0x1018, 4, DOS_RESERVED, 0}, {0x101c, 4, DOS_FREE, 0}
    }});
    assert(dos_allocate(&blocks, 0x1000, 2, &start) == DOS_BLOCK_OK && start == 0x1016);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x1020, 7, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 1, DOS_FREE, 0},
        {0x1011, 1, DOS_RESERVED, 0}, {0x1012, 4, DOS_AUXILIARY, 0x1000},
        {0x1016, 2, DOS_AUXILIARY, 0x1000}, {0x1018, 4, DOS_RESERVED, 0},
        {0x101c, 4, DOS_FREE, 0}
    }});
}

static void reject_resize(DosBlocks *blocks, uint16_t psp, uint16_t start, uint32_t count,
                          DosBlockResult result)
{
    snapshot(blocks);
    assert(dos_resize(blocks, psp, start, count) == result);
    unchanged(blocks);
}

static void auxiliary_before_program(void)
{
    /* Synthetic minimum layout: one owned paragraph, then a full COM window. */
    GuestMemory map = {.bytes = bytes + 1, sizeof bytes - 2, 0x1ff0, 65552};
    DosBlocks blocks = {&map, 0x01ff, 0x1200, 2, {
        {0x01ff, 1, DOS_AUXILIARY, 0x0200}, {0x0200, 0x1000, DOS_PROGRAM, 0x0200}
    }};
    uint16_t end = 0;
    assert(dos_program_end(&blocks, 0x0200, &end) && end == 0x1200);
    reject_allocate(&blocks, 0x0200, 1, DOS_BLOCK_NO_MEMORY);
    reject_resize(&blocks, 0x0200, 0x0200, 0x1001, DOS_BLOCK_NO_MEMORY);

    end = 0xdead;
    blocks.records[0].owner = 0x01ff; /* The auxiliary start is not the PSP. */
    assert(!dos_program_end(&blocks, 0x0200, &end) && end == 0xdead);
    blocks.records[0].owner = 0x0200;
    --map.length; /* Missing the high byte of the return word. */
    assert(!dos_program_end(&blocks, 0x0200, &end) && end == 0xdead);
    ++map.base; /* Full program mapped, missing only the first auxiliary byte. */
    assert(guest_mapped(&map, 0x0200, 0xffff));
    assert(!dos_program_end(&blocks, 0x0200, &end) && end == 0xdead);
}

static void program_resize(void)
{
    const DosBlocks full = {&memory, 0x1000, 0x2000, 1, {
        {0x1000, 0x1000, DOS_PROGRAM, 0x1000}
    }};
    DosBlocks blocks = full;
    uint16_t end;
    reject_allocate(&blocks, 0x1000, 1, DOS_BLOCK_NO_MEMORY);
    reject_resize(&blocks, 0x1000, 0x1000, 15, DOS_BLOCK_INVALID);
    reject_resize(&blocks, 0x1000, 0x1000, UINT32_MAX, DOS_BLOCK_INVALID);
    reject_resize(&blocks, 0x1000, 0x1000, 0x1001, DOS_BLOCK_NO_MEMORY);

    /* Guest edits cannot shrink the program, grant space or change owner. */
    assert(guest_write16(&memory, 0x1000, 2, 0x1010));
    reject_allocate(&blocks, 0x1000, 1, DOS_BLOCK_NO_MEMORY);
    reject_resize(&blocks, 0x1010, 0x1000, 16, DOS_BLOCK_INVALID);
    snapshot(&blocks);
    assert(dos_resize(&blocks, 0x1000, 0x1000, 0x1000) == DOS_BLOCK_OK);
    unchanged(&blocks);
    assert(dos_program_end(&blocks, 0x1000, &end) && end == 0x2000);

    assert(dos_resize(&blocks, 0x1000, 0x1000, 0x800) == DOS_BLOCK_OK);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x2000, 2, {
        {0x1000, 0x800, DOS_PROGRAM, 0x1000}, {0x1800, 0x800, DOS_FREE, 0}
    }});
    assert(dos_resize(&blocks, 0x1000, 0x1000, 16) == DOS_BLOCK_OK);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x2000, 2, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 0xff0, DOS_FREE, 0}
    }});
    assert(dos_resize(&blocks, 0x1000, 0x1000, 0x1000) == DOS_BLOCK_OK);
    check(&blocks, &full);
    assert(!memcmp(bytes, saved, sizeof bytes));
}

static void auxiliary_resize(void)
{
    DosBlocks blocks = {&memory, 0x1000, 0x1020, 5, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 2, DOS_AUXILIARY, 0x1000},
        {0x1012, 2, DOS_FREE, 0}, {0x1014, 1, DOS_RESERVED, 0}, {0x1015, 11, DOS_FREE, 0}
    }};
    check_capacity(&blocks, 0x1000, 16); /* Owned auxiliary blocks growth too. */
    reject_resize(&blocks, 0x1000, 0x1000, 17, DOS_BLOCK_NO_MEMORY);
    reject_resize(&blocks, 0x1000, 0x1010, 5, DOS_BLOCK_NO_MEMORY);
    reject_resize(&blocks, 0x1000, 0x1010, 0, DOS_BLOCK_INVALID);
    reject_resize(&blocks, 0x1000, 0x1011, 1, DOS_BLOCK_INVALID);
    reject_resize(&blocks, 0x1000, 0x1012, 1, DOS_BLOCK_INVALID);
    reject_resize(&blocks, 0x1000, 0x1014, 1, DOS_BLOCK_INVALID);
    reject_resize(&blocks, 0x1001, 0x1010, 1, DOS_BLOCK_INVALID);
    assert(dos_resize(&blocks, 0x1000, 0x1010, 3) == DOS_BLOCK_OK);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x1020, 5, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 3, DOS_AUXILIARY, 0x1000},
        {0x1013, 1, DOS_FREE, 0}, {0x1014, 1, DOS_RESERVED, 0}, {0x1015, 11, DOS_FREE, 0}
    }});
    assert(dos_resize(&blocks, 0x1000, 0x1010, 4) == DOS_BLOCK_OK);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x1020, 4, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 4, DOS_AUXILIARY, 0x1000},
        {0x1014, 1, DOS_RESERVED, 0}, {0x1015, 11, DOS_FREE, 0}
    }});
}

static void reject_free(DosBlocks *blocks, uint16_t psp, uint16_t start)
{
    snapshot(blocks);
    assert(dos_free(blocks, psp, start) == DOS_BLOCK_INVALID);
    unchanged(blocks);
}

static void free_and_merge(void)
{
    DosBlocks blocks = {&memory, 0x1000, 0x1020, 6, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 2, DOS_FREE, 0},
        {0x1012, 4, DOS_AUXILIARY, 0x1000}, {0x1016, 3, DOS_FREE, 0},
        {0x1019, 1, DOS_RESERVED, 0}, {0x101a, 6, DOS_AUXILIARY, 0x1000}
    }};
    reject_free(&blocks, 0x1000, 0x1000);
    reject_free(&blocks, 0x1000, 0x1013);
    reject_free(&blocks, 0x1000, 0x1019);
    reject_free(&blocks, 0x1012, 0x1012);
    reject_free(&blocks, 0, 0x1010);
    uint16_t value;
    assert(guest_write16(&memory, 0x1012, 1, 0xabcd));
    snapshot(&blocks);
    assert(dos_free(&blocks, 0x1000, 0x1012) == DOS_BLOCK_OK);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x1020, 4, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 9, DOS_FREE, 0},
        {0x1019, 1, DOS_RESERVED, 0}, {0x101a, 6, DOS_AUXILIARY, 0x1000}
    }});
    assert(!memcmp(bytes, saved, sizeof bytes));
    assert(guest_read16(&memory, 0x1012, 1, &value) && value == 0xabcd);
    reject_free(&blocks, 0x1000, 0x1012);
    assert(dos_free(&blocks, 0x1000, 0x101a) == DOS_BLOCK_OK);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x1020, 4, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 9, DOS_FREE, 0},
        {0x1019, 1, DOS_RESERVED, 0}, {0x101a, 6, DOS_FREE, 0}
    }});
    reject_free(&blocks, 0x1000, 0x101a);
    reject_allocate(&blocks, 0x1000, 10, DOS_BLOCK_NO_MEMORY);
}

static void record_limit(void)
{
    DosBlocks blocks = {&memory, 0x1000, 0x1020, 8, {
        {0x1000, 17, DOS_PROGRAM, 0x1000}, {0x1011, 1, DOS_RESERVED, 0},
        {0x1012, 2, DOS_AUXILIARY, 0x1000}, {0x1014, 4, DOS_FREE, 0},
        {0x1018, 1, DOS_RESERVED, 0}, {0x1019, 1, DOS_FREE, 0},
        {0x101a, 2, DOS_RESERVED, 0}, {0x101c, 4, DOS_FREE, 0}
    }};
    uint16_t start;
    assert(blocks.used == DOS_BLOCK_LIMIT);
    check_capacity(&blocks, 0x1000, 17); /* Full table, reserved successor. */
    /* No room to split the first fit. Do not skip ahead to an exact fit. */
    reject_allocate(&blocks, 0x1000, 1, DOS_BLOCK_NO_MEMORY);
    reject_resize(&blocks, 0x1000, 0x1000, 16, DOS_BLOCK_NO_MEMORY);
    /* Shrinking into a free neighbour and exact fits need no new slots. */
    assert(dos_resize(&blocks, 0x1000, 0x1012, 1) == DOS_BLOCK_OK);
    assert(dos_allocate(&blocks, 0x1000, 5, &start) == DOS_BLOCK_OK && start == 0x1013);
    check(&blocks, &(DosBlocks){&memory, 0x1000, 0x1020, 8, {
        {0x1000, 17, DOS_PROGRAM, 0x1000}, {0x1011, 1, DOS_RESERVED, 0},
        {0x1012, 1, DOS_AUXILIARY, 0x1000}, {0x1013, 5, DOS_AUXILIARY, 0x1000},
        {0x1018, 1, DOS_RESERVED, 0}, {0x1019, 1, DOS_FREE, 0},
        {0x101a, 2, DOS_RESERVED, 0}, {0x101c, 4, DOS_FREE, 0}
    }});
}

static void reject_partition(DosBlocks *blocks)
{
    uint16_t end = 0xdead;
    snapshot(blocks);
    assert(!dos_program_end(blocks, 0x1000, &end) && end == 0xdead);
    assert(!dos_program_capacity(blocks, 0x1000, &end) && end == 0xdead);
    assert(!dos_owned_capacity(blocks, 0x1000, 0x1010, &end) && end == 0xdead);
    unchanged(blocks);
    reject_allocate(blocks, 0x1000, 1, DOS_BLOCK_INVALID);
    reject_resize(blocks, 0x1000, 0x1000, 16, DOS_BLOCK_INVALID);
    reject_free(blocks, 0x1000, 0x1010);
}

static void malformed_partitions(void)
{
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10000, 512};
    const DosBlocks valid = {&map, 0x1000, 0x1020, 4, {
        {0x1000, 16, DOS_PROGRAM, 0x1000}, {0x1010, 4, DOS_AUXILIARY, 0x1000},
        {0x1014, 8, DOS_FREE, 0}, {0x101c, 4, DOS_RESERVED, 0}
    }};
    uint16_t end;
    DosBlocks blocks = valid;
    assert(dos_program_end(&blocks, 0x1000, &end) && end == 0x1010);
    --map.length; /* spare capacity does not map the final byte */
    reject_partition(&blocks);
    ++map.length;
    ++map.base;
    reject_partition(&blocks);
    --map.base;
    blocks.used = DOS_BLOCK_LIMIT + 1;
    reject_partition(&blocks);
    blocks.used = 0;
    reject_partition(&blocks);
    blocks = valid;
    blocks.limit = 0x10001;
    reject_partition(&blocks);
    blocks.limit = 0x1021;
    reject_partition(&blocks);
    blocks.limit = 0x101f; /* final record runs past a mapped arena */
    reject_partition(&blocks);
    blocks.limit = blocks.first;
    reject_partition(&blocks);
    blocks = valid;
    blocks.records[0].kind = DOS_AUXILIARY; /* no live PSP */
    reject_partition(&blocks);
    blocks = valid;
    blocks.records[0].count = 15;
    blocks.records[1].start = 0x100f;
    blocks.records[1].count = 5;
    reject_partition(&blocks);
    blocks = valid;
    blocks.records[0].owner = 0;
    reject_partition(&blocks);
    blocks = valid;
    blocks.records[1].owner = 0x1010;
    reject_partition(&blocks);
    blocks = valid;
    blocks.records[2].owner = 0x1000;
    reject_partition(&blocks);
    static const DosBlock bad_last[] = {
        {0x101b, 5, DOS_RESERVED, 0}, {0x101d, 3, DOS_RESERVED, 0},
        {0x101c, 0, DOS_RESERVED, 0}, {0x101c, UINT32_MAX, DOS_RESERVED, 0},
        {0x101c, 4, DOS_RESERVED, 0x1000}, {0x101c, 4, DOS_FREE, 0},
        {0x101c, 4, (DosBlockKind)99, 0}
    };
    blocks = valid;
    for (size_t i = 0; i < sizeof bad_last / sizeof bad_last[0]; ++i) {
        blocks.records[3] = bad_last[i];
        reject_partition(&blocks);
    }
}

int main(void)
{
    memset(bytes, 0xa5, sizeof bytes);
    launch_end();
    first_fit();
    auxiliary_before_program();
    program_resize();
    auxiliary_resize();
    free_and_merge();
    record_limit();
    malformed_partitions();
    return 0;
}
