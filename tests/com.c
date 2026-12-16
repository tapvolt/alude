#include "com.h"
#include "dos_blocks.h"
#include "host.h"
#include <assert.h>
#include <string.h>

/* Reuse one backing with a guard paragraph on either side of the largest arena. */
static uint8_t bytes[16 + 16 + 647168 + 16];
static GuestMemory memory = {bytes, sizeof bytes, 0x1ff0, 16 + 65536 + 1};
static const Cpu sentinel = {
    {0x09ab, 4, 0x101, 1, 0xfffc, 6, 7, 8},
    0x1000, 0x1100, 0x1200, 0x1300, 0x3456, 0x0ed7
};

static void check_cpu(const Cpu *cpu, const Cpu *expected)
{
    assert(memcmp(cpu->reg, expected->reg, sizeof cpu->reg) == 0);
    assert(cpu->cs == expected->cs && cpu->ds == expected->ds);
    assert(cpu->es == expected->es && cpu->ss == expected->ss);
    assert(cpu->ip == expected->ip && cpu->flags == expected->flags);
}

static struct {
    unsigned calls;
    uint8_t data[8];
    size_t size;
    int fail;
} output;

int host_write(const uint8_t *buffer, size_t size)
{
    ++output.calls;
    assert(buffer && size && size <= sizeof output.data);
    memcpy(output.data, buffer, size);
    output.size = size;
    return !output.fail;
}

static void check_output(const char *data, size_t size)
{
    assert(output.calls == (size ? 1u : 0u) && output.size == size);
    if (size)
        assert(!memcmp(output.data, data, size));
    memset(&output, 0, sizeof output);
}

static void check_environment(const GuestMemory *map)
{
    uint16_t segment, word;
    uint8_t byte;
    assert(guest_read16(map, 0x0200, 0x2c, &segment) && segment == 0x01ff);
    assert(guest_read16(map, segment, 0, &word) && !word);
    assert(guest_read16(map, segment, 2, &word) && word == 1);
    static const char path[] = "C:\\APP.COM";
    for (unsigned i = 0; i < sizeof path; ++i) /* include the terminator */
        assert(guest_read8(map, segment, 4 + i, &byte) && byte == path[i]);
    assert(guest_read8(map, segment, 15, &byte) && !byte);
    assert(guest_read16(map, segment, 16, &word) && word == 0x20cd); /* PSP alias */
}

static void startup(size_t program_bytes, uint32_t paragraphs, uint16_t limit)
{
    const Cpu initial = {
        {0, 0, 0, 0, 0xfffe, 0, 0, 0},
        0x0200, 0x0200, 0x0200, 0x0200, 0x100, 0x0202
    };
    uint8_t psp[256] = {
        0xcd, 0x20, (uint8_t)limit, (uint8_t)(limit >> 8), [0x2c] = 0xff, 0x01, [0x81] = '\r'
    };
    GuestMemory map = {bytes, sizeof bytes, 0x1fe0, 32 + program_bytes + 16};
    uint8_t *window = bytes + 32;
    Cpu cpu = sentinel;
    memset(bytes, 0xa5, map.length);
    window[0x100] = 0xc3;
    DosBlocks blocks;
    assert(!com_start(&cpu, &blocks, &map, program_bytes, 1, NULL, 0));
    assert(blocks.memory == &map && blocks.first == 0x01ff && blocks.limit == limit);
    assert(blocks.used == 2 && blocks.records[0].kind == DOS_AUXILIARY);
    assert(blocks.records[0].start == 0x01ff && blocks.records[0].count == 1);
    assert(blocks.records[0].owner == 0x0200);
    assert(blocks.records[1].kind == DOS_PROGRAM && blocks.records[1].owner == 0x0200);
    assert(blocks.records[1].start == 0x0200 && blocks.records[1].count == paragraphs);
    check_environment(&map);
    check_cpu(&cpu, &initial);
    assert(memcmp(window, psp, sizeof psp) == 0);
    assert(window[0x100] == 0xc3);
    for (size_t i = 0x101; i < 65536; ++i)
        assert(window[i] == 0);
    for (size_t i = 0; i < 16; ++i)
        assert(bytes[i] == 0xa5);
    for (size_t i = 65536; i < program_bytes + 16; ++i)
        assert(window[i] == 0xa5);

    /* Internal shrink leaves the image and stack free, but still executable
     * and readable. No stack move or guest resize service is involved. */
    assert(dos_resize(&blocks, 0x0200, 0x0200, 16) == DOS_BLOCK_OK);
    check_cpu(&cpu, &initial);
    assert(memcmp(window, psp, sizeof psp) == 0);
    size_t budget = 2;
    uint8_t vector;
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_INT);
    assert(vector == 0x20 && cpu.reg[SP] == 0 && !budget);
}

static void expanded_run(void)
{
    GuestMemory map = {bytes, 647184, 0x1ff0, 647184};
    memset(bytes, 0, map.length);
    assert(!guest_mapped(&map, 0x01fe, 15));
    assert(guest_mapped(&map, 0x01ff, 0));
    assert(guest_mapped(&map, 0x0200, 0));
    assert(guest_mapped(&map, 0x9fff, 15));
    assert(!guest_mapped(&map, 0xa000, 0));

    /* Load RET through the alias of CS:0100 and execute it via the PSP. */
    assert(guest_write8(&map, 0x0210, 0, 0xc3));
    ComResult result = com_run(&map, 647168, 1, NULL, 0);
    assert(!result.error && !result.ip && !result.value);
    assert(bytes[18] == 0 && bytes[19] == 0xa0);
    check_environment(&map);

    /* Both bytes are mapped, but only the odd alias can start a word. */
    uint16_t word = 0xdead;
    assert(guest_write8(&map, 0x0200, 0xffff, 0x56));
    assert(guest_write8(&map, 0x1200, 0, 0x34));
    assert(!guest_read16(&map, 0x0200, 0xffff, &word) && word == 0xdead);
    assert(!guest_write16(&map, 0x0200, 0xffff, 0));
    assert(guest_read16(&map, 0x11ff, 15, &word) && word == 0x3456);
}

static void beyond_com_window(void)
{
    /* Load the first paragraph above the COM window from an odd word in
     * the image. The load is valid at either size; the store needs extra RAM. */
    static const uint8_t image[] = {
        0x8e, 0x1e, 0x13, 0x01, /* MOV DS,[0113] */
        0xba, 'O', 'K',        /* MOV DX,'OK' */
        0x89, 0x17,            /* MOV [BX],DX (BX starts at zero) */
        0x31, 0xd2,            /* XOR DX,DX */
        0x43,                  /* INC BX */
        0xb1, 2,               /* MOV CL,2 */
        0xb4, 0x40, 0xcd, 0x21, /* Write DS:0000 to stdout */
        0xc3,                  /* RET via the unchanged SS and CS */
        0x00, 0x12
    };
    GuestMemory map = memory;
    map.length = 16 + 65536;
    memset(bytes, 0, 16 + 66560);
    memcpy(bytes + 16 + COM_ENTRY, image, sizeof image);
    ComResult result = com_run(&map, 65536, sizeof image, NULL, 0);
    assert(result.error && !strcmp(result.error, "invalid guest memory access"));
    assert(result.ip == 0x107 && !bytes[map.length] && !bytes[map.length + 1]);
    check_output(NULL, 0);

    map.length = 16 + 66560;
    result = com_run(&map, 66560, sizeof image, NULL, 0);
    assert(!result.error && !result.ip && !result.value);
    uint16_t word;
    assert(guest_read16(&map, 0x1200, 0, &word) && word == 0x4b4f);
    check_output("OK", 2);
}

static void maximum_image_and_tail(size_t program_bytes, size_t mapped, uint16_t limit)
{
    GuestMemory map = memory;
    map.length = mapped;
    uint8_t tail[126];
    uint8_t *window = bytes + 16;
    Cpu cpu = sentinel;
    memset(bytes, 0xa5, sizeof bytes);
    for (size_t i = 0; i < sizeof tail; ++i)
        tail[i] = (uint8_t)(' ' + i);
    window[0x100] = 0xc3;
    window[0xfffd] = 0x42;
    DosBlocks blocks;
    assert(!com_start(&cpu, &blocks, &map, program_bytes, 65278, tail, sizeof tail));
    check_environment(&map);
    uint16_t word;
    assert(guest_read16(&map, 0x0200, 2, &word) && word == limit);
    assert(window[0x80] == 126 && memcmp(window + 0x81, tail, 126) == 0);
    assert(window[0xff] == '\r' && window[0x100] == 0xc3);
    for (size_t i = 0x101; i < 0xfffd; ++i)
        assert(window[i] == 0xa5);
    assert(window[0xfffd] == 0x42 && window[0xfffe] == 0 && window[0xffff] == 0);
    assert(window[65536] == 0xa5);

    /* Guest edits cannot change ownership or survive another launch. */
    assert(guest_write16(&map, 0x0200, 0x2c, 0xffff));
    for (unsigned i = 0; i < 16; ++i)
        assert(guest_write8(&map, 0x01ff, i, 0x5a));
    assert(dos_program_end(&blocks, 0x0200, &word) && word == limit);
    ComResult result = com_run(&map, program_bytes, 1, NULL, 0);
    assert(!result.error && result.ip == 0 && result.value == 0);
    check_environment(&map);
    assert(guest_read16(&map, 0x0200, 2, &word) && word == limit);
    assert(guest_read16(&map, 0x0200, 0x80, &word) && word == 0x0d00);
    assert(guest_read16(&map, 0x0200, 0xfffc, &word) && !word);
}

static void reject_start(GuestMemory map, size_t program_bytes, size_t size,
                         const uint8_t *tail, size_t length, const char *diagnostic)
{
    /* Only the signature varies; the suffix is a known fill, not a second arena. */
    uint8_t before[16 + 0x102];
    Cpu cpu = sentinel;
    memcpy(before, bytes, sizeof before);
    DosBlocks blocks;
    unsigned char original[sizeof blocks];
    memset(&blocks, 0xa5, sizeof blocks);
    memcpy(original, &blocks, sizeof blocks);
    const char *error = com_start(&cpu, &blocks, &map, program_bytes, size, tail, length);
    assert(error && !strcmp(error, diagnostic));
    assert(!memcmp(&blocks, original, sizeof blocks));
    check_cpu(&cpu, &sentinel);
    assert(!memcmp(bytes, before, sizeof before));
    for (size_t i = sizeof before; i < sizeof bytes; ++i)
        assert(bytes[i] == 0xa5);
}

static void invalid_arenas(void)
{
    const size_t invalid[] = {
        65520, 65537, 647184, SIZE_MAX,
#if SIZE_MAX > UINT32_MAX
        0x1000010000ull, /* would narrow to 4096 paragraphs */
#endif
    };
    GuestMemory map = memory;
    map.length = sizeof bytes; /* even the paragraph above A0000h is mapped */
    memset(bytes, 0xa5, sizeof bytes);
    bytes[16 + 0x100] = 0xc3;
    reject_start(map, 647168, 65279, NULL, 0, "invalid COM size");
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        reject_start(map, invalid[i], 1, NULL, 0, "invalid DOS program block");

    map.length = 16 + 253952 - 1; /* full COM window, final arena byte in spare capacity */
    reject_start(map, 253952, 1, NULL, 0, "invalid DOS program block");
    ComResult result = com_run(&map, 253952, 1, NULL, 0);
    assert(result.error && !strcmp(result.error, "invalid DOS program block"));
    assert(!result.ip && !result.value && bytes[16] == 0xa5);
}

static void invalid_startup(void)
{
    uint8_t tail[127] = {0};
    uint8_t *image = bytes + 16 + 0x100;
    GuestMemory short_map = memory;
    memset(bytes, 0xa5, sizeof bytes);
    reject_start(memory, 65536, 0, NULL, 0, "invalid COM size");
    reject_start(memory, 65536, 65279, NULL, 0, "invalid COM size");
    reject_start(memory, 65536, SIZE_MAX, NULL, 0, "invalid COM size");
    reject_start(memory, 65536, 1, NULL, 1, "invalid command tail");
    reject_start(memory, 65536, 1, tail, sizeof tail, "invalid command tail");
    memcpy(image, "MZ", 2);
    reject_start(memory, 65536, 2, NULL, 0, "MZ executable not supported");
    memcpy(image, "ZM", 2);
    reject_start(memory, 65536, 2, NULL, 0, "MZ executable not supported");
    short_map.length = 16 + 0x101; /* truncated signature */
    reject_start(short_map, 65536, 2, NULL, 0, "invalid guest memory access");
    short_map.length = 16 + 65535; /* missing only the high return byte */
    reject_start(short_map, 65536, 1, NULL, 0, "invalid guest memory access");
    short_map = memory;
    short_map.base = 0x1ff1; /* full window, missing only the first environment byte */
    reject_start(short_map, 65536, 1, NULL, 0, "invalid guest memory access");
    short_map.base = 0x2000; /* previous CLI layout: no environment */
    reject_start(short_map, 65536, 1, NULL, 0, "invalid guest memory access");
    short_map.base = 0x2001; /* full image and stack, missing PSP:0000 */
    reject_start(short_map, 65536, 2, NULL, 0, "invalid guest memory access");

    memcpy(image, "MZ", 2);
    Cpu cpu = sentinel;
    DosBlocks blocks;
    assert(!com_start(&cpu, &blocks, &memory, 65536, 1, NULL, 0)); /* Z is beyond EOF */
    assert(image[0] == 'M' && image[1] == 0);
}

static void missing_cpu(void)
{
    memset(bytes, 0xa5, sizeof bytes);
    DosBlocks blocks;
    Cpu cpu = sentinel;
    assert(com_start(NULL, &blocks, &memory, 65536, 1, NULL, 0));
    assert(com_start(&cpu, NULL, &memory, 65536, 1, NULL, 0));
    check_cpu(&cpu, &sentinel);
    assert(dos_output(NULL, &memory));
    for (size_t i = 0; i < sizeof bytes; ++i)
        assert(bytes[i] == 0xa5);
}

static void check_return(Cpu cpu, const GuestMemory *map, uint16_t ax, uint16_t flags)
{
    Cpu expected = cpu;
    expected.reg[AX] = ax;
    expected.flags = flags;
    assert(!dos_output(&cpu, map));
    check_cpu(&cpu, &expected);
}

static void check_failure(Cpu cpu, const GuestMemory *map, const char *diagnostic)
{
    Cpu before = cpu;
    const char *error = dos_output(&cpu, map);
    assert(error && !strcmp(error, diagnostic));
    check_cpu(&cpu, &before);
}

static void version_query(void)
{
    for (unsigned al = 0; al < 256; ++al) {
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x3000 | al;
        cpu.reg[BX] = 0xabcd;
        cpu.reg[CX] = 0x1234;
        if (al & 1)
            cpu.flags = 0x0202;
        Cpu expected = cpu;
        expected.reg[AX] = (30u << 8) | 3u;
        expected.reg[BX] = expected.reg[CX] = 0;
        dos_version(&cpu);
        check_cpu(&cpu, &expected);
    }
    check_output(NULL, 0);
}

static void vector_query(void)
{
    for (unsigned al = 0; al < 256; ++al) {
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x3500 | al;
        cpu.reg[BX] = 0xabcd;
        if (al & 1)
            cpu.flags = 0x0202;
        Cpu expected = cpu;
        expected.es = 0xf000;
        expected.reg[BX] = al;
        dos_get_vector(&cpu);
        check_cpu(&cpu, &expected);
        assert(!guest_mapped(&memory, cpu.es, cpu.reg[BX]));
    }
    check_output(NULL, 0);
}

static void vector_runs(void)
{
    static const uint8_t numbers[] = {0, 4, 5, 6, 0xff, 0};
    /* Reuse the backing across runs; snapshot the launch state in spare space. */
    assert(memory.length <= sizeof bytes / 2);
    uint8_t *before = bytes + memory.length;
    for (size_t i = 0; i < sizeof numbers; ++i) {
        const uint8_t image[] = {
            0xbc, 1, 0,             /* MOV SP,1: even one stack push would fault */
            0xb8, numbers[i], 0x35, /* MOV AX,35nn */
            0xcd, 0x21,             /* Get vector */
            0xcd, 0x21,             /* Repeat with the same AX */
            0x89, 0xd8,             /* MOV AX,BX */
            0xb4, 0x4c, 0xcd, 0x21  /* Exit with the low byte of the offset */
        };
        Cpu cpu;
        DosBlocks blocks;
        memcpy(bytes + 16 + COM_ENTRY, image, sizeof image);
        assert(!com_start(&cpu, &blocks, &memory, SEGMENT_SIZE, sizeof image, NULL, 0));
        memcpy(before, bytes, memory.length);
        ComResult result = com_run(&memory, SEGMENT_SIZE, sizeof image, NULL, 0);
        assert(!result.error && result.ip == 0x10e && result.value == numbers[i]);
        assert(!memcmp(before, bytes, memory.length));
        check_output(NULL, 0);
    }
}

static void query_budget(uint8_t function)
{
    /* One setup instruction, then 16 rounds of 62,500 units each. The last
     * INT spends unit 1,000,000. Resetting the budget would reach INT 20h. */
    const uint8_t image[] = {
        0xbd, 16, 0,       /* MOV BP,16 */
        0xb9, 0x1f, 0xf4,  /* 0103: MOV CX,62495 */
        0xe2, 0xfe,        /* LOOP $ */
        0x4d,              /* DEC BP */
        0xb4, function,    /* MOV AH,30h or 35h */
        0xcd, 0x21,        /* INT 21h */
        0x75, 0xf4,        /* 010D: JNZ 0103h */
        0xcd, 0x20
    };
    memcpy(bytes + 16 + COM_ENTRY, image, sizeof image);
    ComResult result = com_run(&memory, SEGMENT_SIZE, sizeof image, NULL, 0);
    assert(result.error && !strcmp(result.error, "execution budget exhausted"));
    assert(result.ip == 0x010d && !result.value);
    check_output(NULL, 0);
}

static void dollar_strings(void)
{
    uint8_t text[] = {'!', 'A', 0, 'B', '$', 'X'};
    GuestMemory map = {text, sizeof text, 0x11100, 5};
    Cpu cpu = sentinel; /* DS:DX = 1100:0101, not CS:0101 */
    check_return(cpu, &map, 0x0924, cpu.flags);
    check_output("A\0B", 3);
    cpu.reg[DX] = 0x104;
    check_return(cpu, &map, 0x0924, cpu.flags);
    check_output(NULL, 0);

    map.length = 4; /* dollar just outside the mapping */
    check_failure(cpu, &map, "unterminated DOS string");
    check_output(NULL, 0);
    cpu.reg[DX] = 0x101;
    check_failure(cpu, &map, "unterminated DOS string");
    check_output(NULL, 0);
}

static void counted_writes(void)
{
    uint8_t text[] = {'!', 'A', 0, '$', 'B', 'X'};
    GuestMemory map = {text, sizeof text, 0x11100, 5};
    Cpu cpu = sentinel;
    cpu.reg[AX] = 0x40ab;
    check_return(cpu, &map, 4, 0x0ed6);
    check_output("A\0$B", 4);
    ++cpu.reg[CX];
    check_failure(cpu, &map, "DOS write exceeds COM segment");
    check_output(NULL, 0);

    cpu.ds = 0xffff;
    cpu.reg[BX] = 0x0101;
    cpu.flags = 0x0ed6;
    check_return(cpu, &map, 6, 0x0ed7);
    check_output(NULL, 0);
    cpu.reg[CX] = 0;
    check_return(cpu, &map, 6, 0x0ed7);
    check_output(NULL, 0);
    cpu.reg[BX] = 1;
    cpu.flags = 0x0ed7;
    check_return(cpu, &map, 0, 0x0ed6);
    check_output(NULL, 0);
}

static void offset_limit(void)
{
    GuestMemory map = {bytes, sizeof bytes, 0x11000, 65537};
    Cpu cpu = sentinel;
    cpu.reg[DX] = 0xfffe;
    bytes[0xfffe] = 'Z';
    bytes[0xffff] = '$';
    check_return(cpu, &map, 0x0924, cpu.flags);
    check_output("Z", 1);

    /* Neither an offset wrap nor a linear continuation may find this '$'. */
    bytes[0xffff] = '!';
    bytes[0] = bytes[65536] = '$';
    check_failure(cpu, &map, "unterminated DOS string");
    check_output(NULL, 0);
    cpu.reg[AX] = 0x40ab;
    cpu.reg[CX] = 3;
    check_failure(cpu, &map, "DOS write exceeds COM segment");
    check_output(NULL, 0);
}

static void console_results(void)
{
    uint8_t text[] = {'A', 'B', '$', 'C'};
    GuestMemory map = {text, sizeof text, 0x11101, sizeof text};
    Cpu cpu = sentinel;
    output.fail = 1;
    check_failure(cpu, &map, "console write failed");
    check_output("AB", 2);
    cpu.reg[AX] = 0x40ab;
    output.fail = 1;
    check_failure(cpu, &map, "console write failed");
    check_output("AB$C", 4);

    cpu.reg[AX] = 0x02ab;
    cpu.reg[DX] = 0xff58;
    check_return(cpu, &map, 0x0258, cpu.flags);
    check_output("X", 1);
    output.fail = 1;
    check_failure(cpu, &map, "console write failed");
    check_output("X", 1);
}

int main(void)
{
    startup(65536, 4096, 0x1200);
    startup(65552, 4097, 0x1201); /* one extra paragraph, nonzero low byte */
    startup(66560, 4160, 0x1240);
    startup(253952, 15872, 0x4000);
    startup(647168, 40448, 0xa000);
    expanded_run();
    beyond_com_window();
    maximum_image_and_tail(65536, 16 + 65536, 0x1200); /* no mapped suffix */
    maximum_image_and_tail(253952, sizeof bytes, 0x4000);
    invalid_arenas();
    invalid_startup();
    missing_cpu();
    check_output(NULL, 0);
    version_query();
    vector_query();
    vector_runs();
    query_budget(0x30);
    query_budget(0x35);
    dollar_strings();
    counted_writes();
    offset_limit();
    console_results();
    return 0;
}
