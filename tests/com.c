#include "../src/dos/search.h"
#include "dos_blocks.h"
#include "host.h"
#include "mapped.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* Reuse one backing with a guard paragraph on either side of the largest arena. */
static uint8_t bytes[16 + 16 + 647168 + 16];
static GuestMemory memory = {.bytes = bytes, sizeof bytes, 0x1ff0, 16 + 65536 + 1};
static const DosHandles standard = {{DOS_STDIN, DOS_STDOUT, DOS_OPAQUE}};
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

static struct {
    uint8_t *destination;
    size_t requested, consumed, calls;
    long result;
    int seekable;
} input;

long host_read_stdin(uint8_t *buffer, size_t capacity)
{
    static const uint8_t data[] = {0, '$', 0x1a, 0xff};
    assert(buffer && buffer == input.destination);
    assert(capacity && capacity == input.requested);
    ++input.calls;
    if (input.result > 0 && (size_t)input.result <= capacity) {
        assert(input.consumed + input.result <= sizeof data);
        memcpy(buffer, data + input.consumed, input.result);
        input.consumed += input.result;
    }
    return input.result;
}

static int32_t move_delta;
static long move_reply;
static unsigned moves;

long host_seek_stdin(int32_t delta)
{
    ++moves;
    if (input.seekable) {
        assert(input.consumed == 1 && delta == -1);
        input.consumed = 0;
        return 0;
    }
    assert(delta == move_delta);
    return move_reply;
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
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x1fe0, 32 + program_bytes + 16};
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

static ComResult run_image(GuestMemory *map, size_t program_bytes, size_t size)
{
    DosVector *pairs = malloc(DOS_VECTOR_COUNT * sizeof *pairs);
    assert(pairs);
    ComResult result = com_run(map, program_bytes, size, NULL, 0, pairs, NULL);
    free(pairs);
    return result;
}

static void expanded_run(void)
{
    GuestMemory map = {.bytes = bytes, 647184, 0x1ff0, 647184};
    memset(bytes, 0, map.length);
    assert(!guest_mapped(&map, 0x01fe, 15));
    assert(guest_mapped(&map, 0x01ff, 0));
    assert(guest_mapped(&map, 0x0200, 0));
    assert(guest_mapped(&map, 0x9fff, 15));
    assert(!guest_mapped(&map, 0xa000, 0));

    /* Load RET through the alias of CS:0100 and execute it via the PSP. */
    assert(guest_write8(&map, 0x0210, 0, 0xc3));
    ComResult result = run_image(&map, 647168, 1);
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
    ComResult result = run_image(&map, 65536, sizeof image);
    assert(result.error && !strcmp(result.error, "invalid guest memory access"));
    assert(result.ip == 0x107 && !bytes[map.length] && !bytes[map.length + 1]);
    check_output(NULL, 0);

    map.length = 16 + 66560;
    result = run_image(&map, 66560, sizeof image);
    assert(!result.error && !result.ip && !result.value);
    uint16_t word;
    assert(guest_read16(&map, 0x1200, 0, &word) && word == 0x4b4f);
    check_output("OK", 2);
}

static void switched_stack(void)
{
    /* The DOS query needs no stack. At either size 1200:FFFE is unmapped;
     * only at 73 KiB does the subsequent push to 1200:0000 fit. */
    static const uint8_t image[] = {
        0x8c, 0xd7, 0x89, 0xe6, /* MOV DI,SS; MOV SI,SP */
        0xba, 0, 0x12,          /* MOV DX,1200h */
        0xb4, 0x30, 0xfa,       /* MOV AH,30h; CLI */
        0x8e, 0xd2, 0xcd, 0x21, /* MOV SS,DX; INT 21h */
        0xbc, 2, 0,             /* MOV SP,2 */
        0x50, 0x5b,             /* PUSH AX; POP BX */
        0x8e, 0xd7, 0x89, 0xf4, /* MOV SS,DI; MOV SP,SI */
        0xfb, 0xc3              /* STI; RET to PSP */
    };
    GuestMemory map = memory;
    map.length = 16 + SEGMENT_SIZE;
    uint8_t *extra = bytes + map.length;
    memset(extra, 0xa5, 1024 + 1);
    memcpy(bytes + 16 + COM_ENTRY, image, sizeof image);
    ComResult result = run_image(&map, SEGMENT_SIZE, sizeof image);
    assert(result.error && !strcmp(result.error, "invalid guest memory access"));
    assert(result.ip == 0x111 && !result.value);
    assert(!memcmp(extra - 2, "\0\0\xa5\xa5\xa5", 5));
    check_environment(&map);
    check_output(NULL, 0);

    map.length += 1024;
    result = run_image(&map, SEGMENT_SIZE + 1024, sizeof image);
    assert(!result.error && !result.ip && !result.value);
    assert(!memcmp(extra - 2, "\0\0\x03\x1e\xa5", 5)); /* DOS version between guards */
    assert(extra[1024] == 0xa5);
    check_environment(&map);
    check_output(NULL, 0);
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
    ComResult result = run_image(&map, program_bytes, 1);
    assert(!result.error && result.ip == 0 && result.value == 0);
    check_environment(&map);
    assert(guest_read16(&map, 0x0200, 2, &word) && word == limit);
    assert(guest_read16(&map, 0x0200, 0x80, &word) && word == 0x0d00);
    assert(guest_read16(&map, 0x0200, 0xfffc, &word) && !word);
}

static void reject_start(GuestMemory map, size_t program_bytes, size_t size,
                         const uint8_t *tail, size_t length, const char *diagnostic)
{
    /* Only the first 57 file bytes vary; the suffix is a known fill, not a second arena. */
    uint8_t before[16 + COM_ENTRY + 57];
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
    ComResult result = run_image(&map, 253952, 1);
    assert(result.error && !strcmp(result.error, "invalid DOS program block"));
    assert(!result.ip && !result.value && bytes[16] == 0xa5);
}

static void mz_startup(void)
{
    /* Two fixups, one at an odd offset. MOV AX,4C07h / INT 21h. */
    const uint8_t file[] = {
        'M','Z', 57,0, 1,0, 2,0, 3,0, 1,0, 255,255,
        2,0, 32,0, 0,0, 0,0, 0,0, 29,0, 0,0,
        [29] = 5,0,0,0, 7,0,0,0,
        [48] = 0xb8,7,0x4c,0xcd,0x21, 1,0, 255,255
    };
    uint8_t *image = bytes + 16 + COM_ENTRY;
    memset(bytes, 0xa5, sizeof bytes);
    memcpy(image, file, sizeof file);
    image[33] = 8;
    reject_start(memory, 65536, sizeof file, NULL, 0, "invalid MZ image");
    image[33] = 7;
    reject_start(memory, 65536, sizeof file - 1, NULL, 0, "invalid MZ image");
    Cpu cpu;
    DosBlocks blocks;
    assert(!com_start(&cpu, &blocks, &memory, 65536, sizeof file, NULL, 0));
    assert(cpu.cs == 0x210 && !cpu.ip && cpu.ss == 0x212 && cpu.reg[SP] == 32);
    assert(cpu.ds == PSP_SEGMENT && cpu.es == PSP_SEGMENT);
    assert(!memcmp(bytes + 11, "EXE", 3));
    assert(image[5] == 0x11 && image[6] == 2 && image[7] == 15 && image[8] == 2);
    assert(image[9] == 0 && image[56] == 0);
    memcpy(image, file, sizeof file);
    ComResult result = run_image(&memory, 65536, sizeof file);
    assert(!result.error && result.value == 7);
}

static void bounded_mz_grant(void)
{
    /* 32-byte header, one paragraph on disk, two logical tail bytes.
     * Keep the entry and stack within the actual image and granted block. */
    uint8_t file[48] = {
        'M','Z', 50,0, 1,0, 0,0, 2,0, 1,0, 1,0,
        1,0, 32,0, [32] = 0xcd,0x20, [47] = 0x55
    };
    uint8_t *image = bytes + ENV_BYTES + COM_ENTRY;
    Cpu cpu;
    DosBlocks blocks;
    memcpy(image, file, sizeof file);
    assert(!com_start(&cpu, &blocks, &memory, SEGMENT_SIZE, sizeof file, NULL, 0));
    assert(blocks.used == 3 && blocks.records[1].count == 19);
    assert(blocks.records[2].kind == DOS_FREE && blocks.records[2].start == 0x213);
    assert(blocks.records[2].count == 4096 - 19 && bytes[ENV_BYTES + 2] == 0x13);
    assert(!image[16] && !image[17]);
    for (unsigned n = 0; n < 4; ++n) {
        memset(bytes, 0xa5, sizeof bytes);
        memcpy(image, file, sizeof file);
        if (!n) image[2] = 64;             /* entire paragraph absent */
        if (n == 1) image[20] = 16;        /* entry in absent tail */
        if (n == 2) image[16] = 33;        /* beyond grant */
        if (n == 3) {
            image[6] = 1;
            image[24] = 28;
            image[28] = 15;                /* half a relocation */
        }
        reject_start(memory, SEGMENT_SIZE, sizeof file, NULL, 0, "invalid MZ image");
    }
    static const uint8_t query[] = {
        0xba,0x78,0x56, 0xb8,0,0x37, 0xcd,0x21,
        0x81,0xfa,'/',0x56, 0x74,1,0xf4, 0x3d,0,0x37, 0x74,1,0xf4, 0xcd,0x20
    };
    memcpy(image, query, sizeof query);
    ComResult result = run_image(&memory, SEGMENT_SIZE, sizeof query);
    assert(!result.error && !result.value);
    memcpy(image, query, sizeof query);
    image[4] = 1;
    result = run_image(&memory, SEGMENT_SIZE, sizeof query);
    assert(result.error && result.value == 0x37);
}

static void large_mz_startup(void)
{
    /* Generated MZ with a high entry and two fixups beyond the first 64 KiB. */
    static const uint8_t header[] = {
        'M','Z', 79,0, 176,0, 2,0, 3,0, 0,0, 255,255,
        0,0x10, 0,0x80, 0,0, 1,0, 0,0x10, 28,0, 0,0,
        9,0,0,0x10, 11,0,0,0x10
    };
    GuestMemory map = memory;
    size_t program = 128ul * 1024 - ENV_BYTES;
    map.length = ENV_BYTES + program;
    uint8_t *file;
    assert(com_stage(&map, program, &file) == program - COM_ENTRY);
    assert(file == bytes + ENV_BYTES + COM_ENTRY);
    assert(com_stage(&map, SEGMENT_SIZE, &file) == 65280ul);
    GuestMemory small = map;
    small.length = ENV_BYTES + SEGMENT_SIZE;
    assert(com_stage(&small, program, &file) == 65280ul);
    small.length--;
    assert(!com_stage(&small, program, &file));
    assert(!com_stage(&map, SIZE_MAX, &file));
    assert(!com_stage(&map, 0, &file));
    memset(bytes, 0xa5, sizeof bytes);
    memcpy(file, header, sizeof header);

    file[0] = 'Z';
    file[1] = 'M';
    reject_start(map, program, 89679ul, NULL, 0, "MZ executable not supported");
    file[0] = 'X';
    reject_start(map, program, 89679ul, NULL, 0, "invalid COM size");
    memcpy(file, header, sizeof header);
    reject_start(map, SEGMENT_SIZE, 89679ul, NULL, 0, "invalid MZ image");
    file[32] = 0x1e;
    file[33] = 0x5e; /* 1000:5E1E = 89,630, only the low byte fits */
    reject_start(map, program, 89679ul, NULL, 0, "invalid MZ image");
    memcpy(file, header, sizeof header);
    file[6] = 6; /* six entries exceed the 48-byte header at table offset 28 */
    reject_start(map, program, 89679ul, NULL, 0, "invalid MZ image");
    memcpy(file, header, sizeof header);
    uint8_t *image = file + 48;
    memcpy(image + 65537ul, "\xb8\x07\x4c\xcd\x21", 5);
    memcpy(image + 65545ul, "\x01\x00\xff\xff", 4);
    ComResult result = run_image(&map, program, 89679ul);
    assert(!result.error && result.value == 7);
    assert(!memcmp(file + 65545ul, "\x11\x02\x0f\x02", 4));
    assert(file[89630] == 0xa5 && !file[89631] && !bytes[map.length - 1]);
    assert(bytes[map.length] == 0xa5);
}

static void mz_file_boundary(void)
{
    /* A 48-byte header, two fixups and a stack ending at the rounded image end. */
    static const uint8_t header[] = {
        'M','Z', 106,1, 48,1, 2,0, 3,0, 0,0, 0,0,
        0,0x24, 0x40,0x1f, 0,0, 0,0, 0,0, 28,0, 0,0,
        1,0,0,0, 0x38,0x5f,0,0x20
    };
    GuestMemory map = memory;
    size_t program = 161ul * 1024 - 0x2000ul;
    map.length = ENV_BYTES + program;
    uint8_t *file;
    assert(com_stage(&map, program, &file) == 155499ul);
    memset(bytes, 0xa5, sizeof bytes);
    memcpy(file, header, sizeof header);
    reject_start(map, program, 155499ul, NULL, 0, "invalid COM size");
    GuestMemory limited = map;
    limited.length = ENV_BYTES + COM_ENTRY + 155498ul;
    assert(com_stage(&limited, program, &file) == 155498ul);
    reject_start(limited, program, 155498ul, NULL, 0, "invalid DOS program block");
    reject_start(map, program - 1024, 155498ul, NULL, 0, "invalid MZ image");
    file[32]++; /* Last fixup has only its low byte. */
    reject_start(map, program, 155498ul, NULL, 0, "invalid MZ image");
    file[32]--;
    file[16]++; /* One byte past the maximum grant. */
    reject_start(map, program, 155498ul, NULL, 0, "invalid MZ image");
    file[16]--;
    file[10] = 1;
    reject_start(map, program, 155498ul, NULL, 0, "invalid MZ image");
    file[10] = 0;
    Cpu cpu;
    DosBlocks blocks;
    assert(!com_start(&cpu, &blocks, &map, program, 155498ul, NULL, 0));
    assert(cpu.ss == 0x2610 && cpu.reg[SP] == 0x1f40);
    assert(!memcmp(file + 1, "\xb5\xa7", 2));
    assert(!memcmp(file + 155448ul, "\xb5\xa7", 2));
    assert(!file[155450ul] && !bytes[map.length - 1] && bytes[map.length] == 0xa5);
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
    assert(dos_output(NULL, &memory, &standard));
    assert(dos_input(NULL, &memory, &standard));
    ComResult result = com_run(&memory, SEGMENT_SIZE, 1, NULL, 0, NULL, NULL);
    assert(result.error && !strcmp(result.error, "missing DOS vector storage"));
    for (size_t i = 0; i < sizeof bytes; ++i)
        assert(bytes[i] == 0xa5);
}

static void check_return(Cpu cpu, const GuestMemory *map, uint16_t ax, uint16_t flags)
{
    Cpu expected = cpu;
    expected.reg[AX] = ax;
    expected.flags = flags;
    assert(!dos_output(&cpu, map, &standard));
    check_cpu(&cpu, &expected);
}

static void check_failure(Cpu cpu, const GuestMemory *map, const char *diagnostic)
{
    Cpu before = cpu;
    const char *error = dos_output(&cpu, map, &standard);
    assert(error && !strcmp(error, diagnostic));
    check_cpu(&cpu, &before);
}

static void drive_queries(void)
{
    /* Only DS:FFFF and its preceding guard are mapped. */
    uint8_t data[] = {'[', 'X', ']'};
    GuestMemory map = {.bytes = data, sizeof data, 0x20ffe, 2};
    for (unsigned n = 0; n < 256; ++n) {
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x1900 | n;
        cpu.flags = n & 1 ? 0xffff : 0;
        Cpu expected = cpu;
        expected.reg[AX] = 0x1902;
        dos_current_drive(&cpu);
        check_cpu(&cpu, &expected);

        cpu.reg[AX] = 0x47ab;
        cpu.reg[DX] = 0xa500 | n;
        cpu.reg[SI] = 0xffff;
        expected = cpu;
        int valid = n == 0 || n == 3;
        expected.reg[AX] = valid ? 0x0100 : 15;
        if (valid)
            expected.flags &= ~CPU_FLAG_CF;
        else
            expected.flags |= CPU_FLAG_CF;
        Cpu attempt = cpu;
        assert(!dos_current_directory(&attempt, &map));
        check_cpu(&attempt, &expected);
        assert(!memcmp(data, valid ? "[\0]" : "[X]", 3));
        data[1] = 'X';

        /* Invalid drives take priority over an unmapped destination. */
        GuestMemory short_map = map;
        short_map.length = 1;
        attempt = cpu;
        const char *error = dos_current_directory(&attempt, &short_map);
        if (valid)
            assert(error && !strcmp(error, "invalid DOS directory buffer"));
        else
            assert(!error);
        check_cpu(&attempt, valid ? &cpu : &expected);
        assert(!memcmp(data, "[X]", 3));
    }
    check_output(NULL, 0);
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
        cpu = sentinel;
        cpu.reg[AX] = 0x3000 | al;
        cpu.flags = expected.flags;
        Cpu original = cpu;
        assert(dos_version_for(&cpu, DOS_330));
        check_cpu(&cpu, &expected);
        cpu = original;
        expected.reg[AX] = 4;
        assert(dos_version_for(&cpu, DOS_400));
        check_cpu(&cpu, &expected);
        cpu = original;
        assert(!dos_version_for(&cpu, (DosVersion)99));
        check_cpu(&cpu, &original);
    }
    check_output(NULL, 0);
}

static void tick_query(void)
{
    for (unsigned al = 0; al < 256; ++al) {
        for (unsigned set = 0; set <= 1; ++set) {
            Cpu cpu = sentinel;
            cpu.reg[AX] = al;
            cpu.flags = set ? 0xffff : 0;
            Cpu expected = cpu;
            expected.reg[AX] = 0;
            expected.reg[CX] = 0x000c;
            expected.reg[DX] = 0x0058;
            bios_ticks(&cpu);
            check_cpu(&cpu, &expected);
        }
    }
    check_output(NULL, 0);
}

static void check_resize(DosBlocks *blocks, uint16_t es, uint16_t count, uint16_t error)
{
    DosBlocks before;
    memcpy(&before, blocks, sizeof before);
    Cpu cpu = sentinel;
    cpu.es = es;
    cpu.reg[AX] = 0x4aab;
    cpu.reg[BX] = count;
    if (error)
        cpu.flags &= ~CPU_FLAG_CF;
    Cpu expected = cpu;
    if (error) {
        expected.flags |= CPU_FLAG_CF;
        expected.reg[AX] = error;
        if (error == 8)
            expected.reg[BX] = before.limit - PSP_SEGMENT;
    } else {
        expected.flags &= ~CPU_FLAG_CF;
    }
    assert(!dos_resize_program(&cpu, blocks));
    check_cpu(&cpu, &expected);
    check_output(NULL, 0);
    if (error || es != PSP_SEGMENT || count == before.records[1].count)
        assert(!memcmp(&before, blocks, sizeof before));

    uint16_t end;
    assert(dos_program_end(blocks, PSP_SEGMENT, &end));
    assert(end == PSP_SEGMENT + (error || es != PSP_SEGMENT ? before.records[1].count : count));
    assert(blocks->memory == before.memory && blocks->limit == before.limit);
    assert(blocks->first == ENV_SEGMENT && blocks->records[0].kind == DOS_AUXILIARY);
    assert(blocks->used == (end == before.limit ? 2u : 3u));
    if (blocks->used == 3) {
        const DosBlock *suffix = &blocks->records[2];
        assert(suffix->kind == DOS_FREE && suffix->start == end);
        assert(suffix->count == before.limit - end && !suffix->owner);
    }
    check_environment(blocks->memory);
}

static void resize_service(size_t program_bytes, uint16_t maximum)
{
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x1ff0, 16 + program_bytes};
    Cpu cpu;
    DosBlocks blocks;
    memset(bytes, 0xa5, map.length + 1);
    assert(guest_write8(&map, PSP_SEGMENT, COM_ENTRY, 0xc3));
    assert(!com_start(&cpu, &blocks, &map, program_bytes, 1, NULL, 0));
    uint16_t word;
    assert(guest_read16(&map, PSP_SEGMENT, 2, &word) && word - PSP_SEGMENT == maximum);
    check_resize(&blocks, PSP_SEGMENT, maximum, 0);
    check_resize(&blocks, PSP_SEGMENT, 0x1000, 0);
    check_resize(&blocks, PSP_SEGMENT, 0x0924, 0);
    assert(guest_read16(&map, PSP_SEGMENT, 2, &word) && word == PSP_SEGMENT + maximum);

    /* Neither a forged launch end nor spare backing grants extra paragraphs. */
    assert(guest_write16(&map, PSP_SEGMENT, 2, 0xffff));
    check_resize(&blocks, PSP_SEGMENT, 16, 0);
    check_resize(&blocks, PSP_SEGMENT, 15, 9);
    check_resize(&blocks, PSP_SEGMENT, 0, 9);
    check_resize(&blocks, ENV_SEGMENT, 1, 0);
    check_resize(&blocks, ENV_SEGMENT, 0, 9);
    check_resize(&blocks, PSP_SEGMENT + 1, 16, 9);
    check_resize(&blocks, 0xffff, 0xffff, 9);
    check_resize(&blocks, PSP_SEGMENT, maximum + 1, 8);
    check_resize(&blocks, PSP_SEGMENT, 0xffff, 8);
    check_resize(&blocks, PSP_SEGMENT, 0x0110, 0);
    check_resize(&blocks, PSP_SEGMENT, maximum, 0);
    assert(guest_read16(&map, PSP_SEGMENT, 2, &word) && word == 0xffff);
    assert(guest_read16(&map, PSP_SEGMENT, COM_ENTRY, &word) && word == 0xc3);
    assert(guest_read16(&map, PSP_SEGMENT, 0xfffe, &word) && !word);
    assert(map.length == 16 + program_bytes && map.capacity == sizeof bytes);
    for (size_t i = 16 + SEGMENT_SIZE; i <= map.length; ++i)
        assert(bytes[i] == 0xa5);
}

static void check_allocate(DosBlocks *blocks, uint16_t count, uint16_t segment,
                           uint16_t largest)
{
    DosBlocks before;
    memcpy(&before, blocks, sizeof before);
    Cpu cpu = sentinel;
    cpu.reg[AX] = 0x48ff;
    cpu.reg[BX] = count;
    cpu.flags |= CPU_FLAG_CF;
    Cpu expected = cpu;
    if (segment) {
        expected.reg[AX] = segment;
        expected.flags &= ~CPU_FLAG_CF;
    } else {
        expected.reg[AX] = 8;
        expected.reg[BX] = largest;
        cpu.flags &= ~CPU_FLAG_CF;
    }
    assert(!dos_allocate_memory(&cpu, blocks));
    check_cpu(&cpu, &expected);
    if (!segment)
        assert(!memcmp(&before, blocks, sizeof before));
}

static void check_aux_resize(DosBlocks *blocks, uint16_t es, uint16_t count,
                             uint16_t error, uint16_t maximum)
{
    DosBlocks before;
    memcpy(&before, blocks, sizeof before);
    Cpu cpu = sentinel;
    cpu.es = es;
    cpu.reg[AX] = 0x4aab;
    cpu.reg[BX] = count;
    cpu.flags = error ? 0xfffe : 0xffff;
    Cpu expected = cpu;
    if (error) {
        expected.flags |= CPU_FLAG_CF;
        expected.reg[AX] = error;
        if (error == 8)
            expected.reg[BX] = maximum;
    } else {
        expected.flags &= ~CPU_FLAG_CF;
    }
    assert(!dos_resize_program(&cpu, blocks));
    check_cpu(&cpu, &expected);
    check_output(NULL, 0);
    if (error)
        assert(!memcmp(&before, blocks, sizeof before));
    assert(!memcmp(before.records + 1, blocks->records + 1, sizeof(DosBlock)));
}

static void allocation_service(void)
{
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x1ff0, 16 + 647168};
    Cpu cpu;
    DosBlocks blocks;
    memset(bytes, 0xa5, sizeof bytes);
    assert(guest_write8(&map, PSP_SEGMENT, COM_ENTRY, 0xc3));
    assert(!com_start(&cpu, &blocks, &map, 647168, 1, NULL, 0));
    check_allocate(&blocks, 0xffff, 0, 0);
    check_resize(&blocks, PSP_SEGMENT, 0x23de, 0);
    check_allocate(&blocks, 0, 0, 0x7a22);
    check_allocate(&blocks, 0xffff, 0, 0x7a22);
    check_allocate(&blocks, 2, 0x25de, 0);
    assert(blocks.records[2].kind == DOS_AUXILIARY && blocks.records[2].owner == PSP_SEGMENT);
    assert(blocks.records[2].count == 2);
    uint16_t word;
    assert(guest_read16(&map, PSP_SEGMENT, 2, &word) && word == 0xa000);
    assert(guest_write16(&map, 0x25de, 29, 0xbeef));
    assert(guest_read16(&map, 0x25de, 29, &word) && word == 0xbeef);
    assert(guest_read16(&map, 0x25de, 31, &word) && word == 0xa5a5);
    cpu.es = PSP_SEGMENT;
    cpu.reg[BX] = 0x23df;
    assert(!dos_resize_program(&cpu, &blocks));
    assert((cpu.flags & CPU_FLAG_CF) && cpu.reg[AX] == 8 && cpu.reg[BX] == 0x23de);
    check_aux_resize(&blocks, 0x25de, 0, 9, 0);
    check_aux_resize(&blocks, 0x25df, 1, 9, 0);
    check_aux_resize(&blocks, 0x25e0, 1, 9, 0);
    check_aux_resize(&blocks, ENV_SEGMENT, 2, 8, 1);
    check_aux_resize(&blocks, 0x25de, 0x7a23, 8, 0x7a22);
    check_aux_resize(&blocks, 0x25de, 0x200, 0, 0);
    assert(blocks.records[2].count == 0x200 && blocks.records[3].start == 0x27de);
    check_aux_resize(&blocks, 0x25de, 3, 0, 0);
    assert(blocks.records[2].count == 3 && blocks.records[3].start == 0x25e1);
    check_allocate(&blocks, 0x7a1f, 0x25e1, 0);
    check_aux_resize(&blocks, 0x25de, 4, 8, 3);
    assert(guest_read16(&map, 0x25de, 29, &word) && word == 0xbeef);
    assert(guest_read16(&map, PSP_SEGMENT, 2, &word) && word == 0xa000);
    check_allocate(&blocks, 1, 0, 0);
    check_environment(&map);
    assert(!com_start(&cpu, &blocks, &map, 647168, 1, NULL, 0));
    assert(blocks.used == 2);
    check_aux_resize(&blocks, 0x25de, 3, 9, 0);
}

static void full_partition(void)
{
    DosBlocks blocks = {&memory, 0x0200, 0x021a, 8, {
        {0x0200, 17, DOS_PROGRAM, 0x0200}, {0x0211, 1, DOS_RESERVED, 0},
        {0x0212, 3, DOS_FREE, 0}, {0x0215, 1, DOS_RESERVED, 0},
        {0x0216, 1, DOS_FREE, 0}, {0x0217, 1, DOS_RESERVED, 0},
        {0x0218, 1, DOS_FREE, 0}, {0x0219, 1, DOS_RESERVED, 0}
    }};
    check_allocate(&blocks, 4, 0, 3);
    check_allocate(&blocks, 1, 0, 3); /* First fit requires a split. */
    check_allocate(&blocks, 3, 0x212, 0);
    check_aux_resize(&blocks, 0x212, 2, 8, 3);
    check_aux_resize(&blocks, 0x212, 3, 0, 0);
    check_aux_resize(&blocks, 0x211, 1, 9, 0);
    Cpu cpu = sentinel;
    cpu.es = PSP_SEGMENT;
    cpu.reg[AX] = 0x4aff;
    cpu.reg[BX] = 16;
    Cpu expected = cpu;
    DosBlocks before;
    memcpy(&before, &blocks, sizeof before);
    assert(!dos_resize_program(&cpu, &blocks));
    expected.flags |= CPU_FLAG_CF;
    expected.reg[AX] = 8;
    expected.reg[BX] = 17;
    check_cpu(&cpu, &expected);
    assert(!memcmp(&before, &blocks, sizeof before));

    blocks.records[7].owner = PSP_SEGMENT;
    memcpy(&before, &blocks, sizeof before);
    assert(dos_resize_program(&cpu, &blocks));
    assert(dos_allocate_memory(&cpu, &blocks));
    check_cpu(&cpu, &expected);
    assert(!memcmp(&before, &blocks, sizeof before));
}

static DosVector check_vector(const DosVectors *vectors, uint8_t number,
                              uint16_t segment, uint16_t offset)
{
    Cpu cpu = sentinel;
    cpu.reg[AX] = 0x3500 | number;
    cpu.reg[BX] = 0xabcd;
    if (number & 1)
        cpu.flags = 0x0202;
    Cpu expected = cpu;
    expected.es = segment;
    expected.reg[BX] = offset;
    dos_get_vector(&cpu, vectors);
    check_cpu(&cpu, &expected);
    return (DosVector){cpu.es, cpu.reg[BX]};
}

static void set_vector(DosVectors *vectors, uint8_t number, uint16_t segment, uint16_t offset)
{
    Cpu cpu = sentinel;
    cpu.reg[AX] = 0x2500 | number;
    cpu.ds = segment;
    cpu.reg[DX] = offset;
    if (number & 1)
        cpu.flags = 0x0202;
    Cpu expected = cpu;
    dos_set_vector(vectors, &cpu);
    check_cpu(&cpu, &expected);
}

static void vector_services(DosVector *pairs)
{
    DosVectors vectors = {.pairs = pairs};
    for (unsigned i = 0; i < 256; ++i) {
        DosVector pair = check_vector(&vectors, i, 0xf000, i);
        assert(!guest_mapped(&memory, pair.segment, pair.offset));
    }

    static const uint8_t numbers[] = {0, 4, 5, 6, 0xff};
    DosVector saved[sizeof numbers];
    for (size_t i = 0; i < sizeof numbers; ++i)
        saved[i] = check_vector(&vectors, numbers[i], 0xf000, numbers[i]);
    set_vector(&vectors, 0, 0x0200, 0x0236);
    check_vector(&vectors, 0, 0x0200, 0x0236);
    check_vector(&vectors, 4, 0xf000, 4);
    set_vector(&vectors, 0, 0, 0);
    set_vector(&vectors, 4, 0x0200, 0x101);
    set_vector(&vectors, 5, 0x0210, 1); /* same linear address, different words */
    set_vector(&vectors, 6, 0xa000, 0x1235);
    set_vector(&vectors, 0xff, 0xffff, 0xffff);
    check_vector(&vectors, 0, 0, 0);
    check_vector(&vectors, 4, 0x0200, 0x101);
    check_vector(&vectors, 5, 0x0210, 1);
    check_vector(&vectors, 6, 0xa000, 0x1235);
    check_vector(&vectors, 0xff, 0xffff, 0xffff);
    for (size_t i = 0; i < sizeof numbers; ++i) {
        set_vector(&vectors, numbers[i], saved[i].segment, saved[i].offset);
        check_vector(&vectors, numbers[i], 0xf000, numbers[i]);
    }

    /* Fill every slot before reading any back. */
    for (unsigned i = 0; i < 256; ++i)
        set_vector(&vectors, i, 0x8100 + i, 0xfaff - i);
    for (unsigned i = 0; i < 256; ++i)
        check_vector(&vectors, i, 0x8100 + i, 0xfaff - i);
    check_output(NULL, 0);
}

static ComResult readonly_run(DosVector *pairs, const uint8_t *image, size_t size)
{
    /* Reuse the backing across runs; snapshot the launch state in spare space. */
    assert(memory.length <= sizeof bytes / 2);
    uint8_t *before = bytes + memory.length;
    Cpu cpu;
    DosBlocks blocks;
    memcpy(bytes + 16 + COM_ENTRY, image, size);
    assert(!com_start(&cpu, &blocks, &memory, SEGMENT_SIZE, size, NULL, 0));
    memcpy(before, bytes, memory.length);
    ComResult result = com_run(&memory, SEGMENT_SIZE, size, NULL, 0, pairs, NULL);
    assert(!memcmp(before, bytes, memory.length));
    check_output(NULL, 0);
    return result;
}

static void fresh_vector(DosVector *pairs, uint8_t number)
{
    const uint8_t image[] = {
        0xbc, 1, 0,             /* MOV SP,1: even one stack push would fault */
        0xb8, number, 0x35,     /* MOV AX,35nn */
        0xcd, 0x21, 0xcd, 0x21, /* Get twice with the same AX */
        0x8c, 0xc0, 0x3d, 0, 0xf0, /* MOV AX,ES / CMP AX,F000h */
        0x74, 1, 0xf4,          /* JE past HLT */
        0x81, 0xfb, number, 0,  /* CMP BX,00nn */
        0x74, 1, 0xf4, 0xcd, 0x20
    };
    ComResult result = readonly_run(pairs, image, sizeof image);
    assert(!result.error && !result.value && result.ip == COM_ENTRY + sizeof image - 2);
}

static void vector_runs(DosVector *pairs)
{
    static const uint8_t numbers[] = {0, 4, 5, 6, 0x20, 0x21, 0xff, 0};
    for (size_t i = 0; i < sizeof numbers; ++i) {
        /* Leave the override installed on both normal and fault exits. */
        const uint8_t change[] = {
            0xbc, 1, 0,             /* MOV SP,1 */
            0xba, 0xff, 0xff, 0x8e, 0xda, /* DX=DS=FFFFh */
            0xb8, numbers[i], 0x25, 0xcd, 0x21,
            0x31, 0xd2, 0x8e, 0xda, /* DX=DS=0 */
            0xb4, 0x35, 0xcd, 0x21, /* Query with the original AL */
            0x83, 0xfb, 0xff, 0x74, 1, 0xf4, /* CMP BX,-1 / JE past HLT */
            0x8c, 0xc0, 0x83, 0xf8, 0xff, /* MOV AX,ES / CMP AX,-1 */
            0x74, 1, 0xf4,
            0xcd, numbers[i] == 6 ? 6 : 0x20
        };
        ComResult result = readonly_run(pairs, change, sizeof change);
        assert(result.ip == COM_ENTRY + sizeof change - 2);
        if (numbers[i] == 6)
            assert(result.error && !strcmp(result.error, "unsupported interrupt") && result.value == 6);
        else
            assert(!result.error && !result.value);
        fresh_vector(pairs, numbers[i]);
    }
}

static unsigned polls, break_at;

static int take_break(void)
{
    return ++polls == break_at;
}

static ComResult run_sliced(DosVector *pairs, const uint8_t *image, size_t size, unsigned at)
{
    memcpy(bytes + ENV_BYTES + COM_ENTRY, image, size);
    polls = 0;
    break_at = at;
    return com_run(&memory, SEGMENT_SIZE, size, NULL, 0, pairs, take_break);
}

static void installed_interrupts(DosVector *pairs)
{
    /* All three runtime services still intercept with an unusable stack. */
    const uint8_t priority[] = {
        0xbc, 1, 0, 0xba, 0, 1,
        0xb8, 0x21, 0x25, 0xcd, 0x21,
        0xb8, 0x1a, 0x25, 0xcd, 0x21,
        0xb8, 0x20, 0x25, 0xcd, 0x21,
        0xb4, 0, 0xcd, 0x1a, 0xcd, 0x20
    };
    ComResult intercepted = readonly_run(pairs, priority, sizeof priority);
    assert(!intercepted.error && intercepted.ip == COM_ENTRY + sizeof priority - 2);
    static const uint8_t roundtrip[] = {
        0xba, 0x0b, 1, 0xb8, 0x60, 0x25, 0xcd, 0x21,
        0xcd, 0x60, 0xc3, 0x40, 0xcf
    };
    ComResult result = run_sliced(pairs, roundtrip, sizeof roundtrip, 0);
    assert(!result.error && !result.value);
    uint16_t word;
    assert(guest_read16(&memory, PSP_SEGMENT, 0xfff8, &word) && word == 0x10a);
    assert(guest_read16(&memory, PSP_SEGMENT, 0xfffa, &word) && word == PSP_SEGMENT);
    assert(guest_read16(&memory, PSP_SEGMENT, 0xfffc, &word) && word == 0xf202);
    const uint8_t unset[] = {0xcd, 0x60};
    result = readonly_run(pairs, unset, sizeof unset);
    assert(result.error && !strcmp(result.error, "unsupported interrupt") && result.value == 0x60);

    const uint8_t restore[] = {
        0xba, 0, 1, 0xb8, 0x60, 0x25, 0xcd, 0x21,
        0xba, 0, 0xf0, 0x8e, 0xda, 0xba, 0x60, 0, 0xcd, 0x21, 0xcd, 0x60
    };
    result = readonly_run(pairs, restore, sizeof restore);
    assert(result.error && !strcmp(result.error, "unsupported interrupt") && result.ip == 0x112);

    const uint8_t bad_stack[] = {
        0xba, 0, 1, 0xb8, 0x60, 0x25, 0xcd, 0x21, 0xbc, 5, 0, 0xcd, 0x60
    };
    result = readonly_run(pairs, bad_stack, sizeof bad_stack);
    assert(result.error && !strcmp(result.error, "invalid guest memory access") && result.ip == 0x10b);

    /* Three setup instructions, then INT, IRET and JMP, one unit each. */
    const uint8_t loop[] = {
        0xba, 0x0c, 1, 0xb8, 0x60, 0x25, 0xcd, 0x21,
        0xcd, 0x60, 0xeb, 0xfc, 0xcf
    };
    result = run_sliced(pairs, loop, sizeof loop, 2);
    assert(result.interrupted && polls == 2 && result.ip == 0x10c);
    result = run_sliced(pairs, loop, sizeof loop, 0);
    assert(result.error && !strcmp(result.error, "execution budget exhausted") && result.ip == 0x10c);
}

static void execution_breaks(DosVector *pairs)
{
    static const uint8_t loop[] = {0xeb, 0xfe};
    static const uint8_t interrupts[] = {0xb8, 0, 0x63, 0xcd, 0x21, 0xeb, 0xf9};
    static const uint8_t fill[] = {
        0xbf, 0, 0x20, 0xb9, 0, 0x08, 0xb0, 0x5a, /* DI=2000h CX=2048 AL=5Ah */
        0xf3, 0xaa, 0xcd, 0x20
    };
    ComResult result = run_sliced(pairs, loop, sizeof loop, 1);
    assert(result.interrupted && polls == 1 && result.ip == COM_ENTRY);
    result = run_sliced(pairs, loop, sizeof loop, 2);
    assert(result.interrupted && polls == 2 && result.ip == COM_ENTRY);
    result = run_sliced(pairs, interrupts, sizeof interrupts, 0);
    assert(result.error && !strcmp(result.error, "execution budget exhausted"));
    assert(result.ip == COM_ENTRY + (COM_EXECUTION_BUDGET % 3 == 1 ? 3 : 0));
    assert(polls == (COM_EXECUTION_BUDGET + COM_BREAK_INTERVAL - 1) / COM_BREAK_INTERVAL);

    uint8_t *target = bytes + ENV_BYTES + 0x2000;
    result = run_sliced(pairs, fill, sizeof fill, 2);
    assert(result.interrupted && polls == 2 && result.ip == COM_ENTRY + 8);
    assert(target[-1] == 0);
    for (unsigned i = 0; i < 2 * COM_BREAK_INTERVAL; ++i)
        assert(target[i] == (i < COM_BREAK_INTERVAL - 3 ? 0x5a : 0));

    /* The final slice finishes the last three stores and exits. */
    result = run_sliced(pairs, fill, sizeof fill, 0);
    assert(!result.error && !result.interrupted && !result.value && polls == 3);
    for (unsigned i = 0; i < 2 * COM_BREAK_INTERVAL; ++i)
        assert(target[i] == 0x5a);
    assert(!target[-1] && !target[2 * COM_BREAK_INTERVAL]);

    /* Overwriting the prefix cannot change the decoded operation at refill. */
    static const uint8_t overwrite[] = {
        0xbf, 8, 1, 0xb9, 0, 0x20, 0xb0, 0xf4, 0xf3, 0xaa
    };
    result = run_sliced(pairs, overwrite, sizeof overwrite, 3);
    assert(result.interrupted && result.ip == COM_ENTRY + 8 && polls == 3);
    assert(bytes[ENV_BYTES + COM_ENTRY + 8 + 2 * COM_BREAK_INTERVAL - 4] == 0xf4);
    check_output(NULL, 0);
}

static void dta_query(DosVector *pairs)
{
    DosDta dta = {PSP_SEGMENT, 0x80};
    for (unsigned al = 0; al < 256; ++al) {
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x1a00 | al;
        cpu.ds = al & 1 ? 0xffff : 0x01ff;
        cpu.reg[DX] = al & 1 ? 0xffff : 0x0091;
        cpu.es = 0xdead;
        cpu.reg[BX] = 0xbeef;
        cpu.flags = al & 1 ? 0xffff : 0x0202;
        Cpu expected = cpu;
        dos_set_dta(&dta, &cpu);
        check_cpu(&cpu, &expected);
        assert(dta.segment == cpu.ds && dta.offset == cpu.reg[DX]);

        cpu.reg[AX] = 0x2f00 | al;
        cpu.ds = cpu.reg[DX] = 0;
        expected = cpu;
        expected.es = dta.segment;
        expected.reg[BX] = dta.offset;
        dos_get_dta(&cpu, &dta);
        check_cpu(&cpu, &expected);
    }

    static const uint8_t change[] = {
        0xba, 0xff, 0xff, 0x8e, 0xda, /* DS:DX = FFFF:FFFF */
        0xb4, 0x1a, 0xcd, 0x21,
        0xb9, 0x00, 0x08, 0xe2, 0xfe, /* LOOP across multiple slices */
        0x31, 0xd2, 0x8e, 0xda,       /* clear DX and DS */
        0xb4, 0x2f, 0xcd, 0x21,
        0x83, 0xfb, 0xff, 0x74, 1, 0xf4,
        0x8c, 0xc0, 0x83, 0xf8, 0xff, 0x74, 1, 0xf4, 0xcd, 0x20
    };
    static const uint8_t fresh[] = {
        0xb4, 0x2f, 0xcd, 0x21,
        0x81, 0xfb, 0x80, 0, 0x74, 1, 0xf4,
        0x8c, 0xc0, 0x8c, 0xdb, 0x39, 0xd8, 0x74, 1, 0xf4, 0xcd, 0x20
    };
    ComResult result = run_sliced(pairs, change, sizeof change, 0);
    assert(!result.error && !result.value && polls >= 3);
    result = readonly_run(pairs, fresh, sizeof fresh);
    assert(!result.error && !result.value);

    check_output(NULL, 0);
}

static void empty_search(DosVector *pairs)
{
    for (unsigned ah = 0x4e; ah <= 0x4f; ++ah) {
        for (unsigned al = 0; al < 256; ++al) {
            Cpu cpu = sentinel;
            cpu.reg[AX] = (ah << 8) | al;
            cpu.flags = al & 1 ? 0xffff : 0x0202;
            Cpu expected = cpu;
            expected.reg[AX] = 0x12;
            expected.flags |= CPU_FLAG_CF;
            dos_no_more_files(&cpu);
            check_cpu(&cpu, &expected);
        }

        /* Guard the entire launch image, including the default PSP DTA.
         * Repeat with both the selected DTA and DS:DX outside the arena. */
        const uint8_t search[] = {
            0xba, 0x80, 0, 0xb4, ah, 0xcd, 0x21,
            0x72, 1, 0xf4, 0x3d, 0x12, 0, 0x74, 1, 0xf4,
            0xba, 0xff, 0xff, 0x8e, 0xda, 0xb4, 0x1a, 0xcd, 0x21,
            0xb4, ah, 0xcd, 0x21, 0x72, 1, 0xf4, 0x3d, 0x12, 0, 0x74, 1, 0xf4,
            0xcd, 0x20
        };
        ComResult result = readonly_run(pairs, search, sizeof search);
        assert(!result.error && !result.value);
    }

    static const uint8_t rejected[] = {0x3d, 0x4d, 0x50};
    for (size_t i = 0; i < sizeof rejected; ++i) {
        uint8_t ah = rejected[i];
        const uint8_t search[] = {0xb4, 0x4f, 0xcd, 0x21, 0xb4, ah, 0xcd, 0x21};
        ComResult result = readonly_run(pairs, search, sizeof search);
        assert(result.error && !strcmp(result.error, "unsupported INT 21h function"));
        assert(result.ip == COM_ENTRY + 6 && result.value == ah);
    }
    check_output(NULL, 0);
}

static void dbcs_query(DosVector *pairs)
{
    const ComConfig four = {.drive=NULL, .version=DOS_400};
    uint8_t other[] = {0xb8, 1, 0x63, 0xcd, 0x21};
    for (unsigned al = 1; al <= 0xff; ++al) {
        other[1] = (uint8_t)al;
        ComResult result = readonly_run(pairs, other, sizeof other);
        assert(result.error && !strcmp(result.error, "unsupported INT 21h function"));
        assert(result.ip == COM_ENTRY + 3 && result.value == 0x63);
        memcpy(bytes + ENV_BYTES + COM_ENTRY, other, sizeof other);
        result = com_run_configured(&memory, SEGMENT_SIZE, sizeof other, NULL, 0, pairs, NULL, &four);
        assert(result.error && result.ip == COM_ENTRY + 3 && result.value == 0x63);
    }
    /* MOV AX,6300h / INT 21h / JMP back. Each pass costs three units. */
    static const uint8_t loop[] = {0xb8, 0, 0x63, 0xcd, 0x21, 0xeb, 0xf9};
    ComResult result = readonly_run(pairs, loop, sizeof loop);
    assert(result.error && !strcmp(result.error, "execution budget exhausted"));
    assert(result.ip == COM_ENTRY + (COM_EXECUTION_BUDGET % 3 == 1 ? 3 : 0));
    memcpy(bytes + ENV_BYTES + COM_ENTRY, loop, sizeof loop);
    result = com_run_configured(&memory, SEGMENT_SIZE, sizeof loop, NULL, 0, pairs, NULL, &four);
    assert(result.error && !strcmp(result.error, "execution budget exhausted"));
    assert(result.ip == COM_ENTRY + (COM_EXECUTION_BUDGET % 3 == 1 ? 3 : 0));

    /* A conflicting RAM byte makes the pointer unavailable. */
    GuestMemory overlap = memory;
    --overlap.base;
    ++overlap.length;
    const uint8_t probe[] = {
        0xb8, 0, 0x63, 0xcd, 0x21, 0x72, 1, 0xf4,
        0x3d, 0xff, 0x63, 0x74, 1, 0xf4, 0xcd, 0x20
    };
    bytes[0] = 0x81;
    memcpy(bytes + 1 + ENV_BYTES + COM_ENTRY, probe, sizeof probe);
    result = com_run_configured(&overlap, SEGMENT_SIZE, sizeof probe, NULL, 0, pairs, NULL, &four);
    assert(!result.error && !result.value && bytes[0] == 0x81);
}

static void collation_query(DosVector *pairs)
{
    /* The mapped pointer names the code itself. FFFF:FFFF is unmapped. */
    static const uint8_t image[] = {
        0xbf, 0, 1,                         /* MOV DI,0100h */
        0xbb, 0xff, 0xff, 0xba, 0xff, 0xff, /* BX=DX=FFFFh */
        0xb9, 5, 0,                         /* MOV CX,5 */
        0x39, 0xdb,                         /* CMP BX,BX: CF clear, ZF set */
        0xb8, 6, 0x65, 0xcd, 0x21,
        0x72, 1, 0xf4,                      /* require carry */
        0x74, 1, 0xf4,                      /* ZF preserved */
        0x3d, 1, 0, 0x74, 1, 0xf4,         /* AX=1 */
        0x8e, 0xc3, 0x89, 0xdf,             /* ES=DI=FFFFh */
        0x39, 0xd8,                         /* CMP AX,BX: CF set, ZF clear */
        0xb8, 6, 0x65, 0xcd, 0x21,
        0x72, 1, 0xf4, 0x75, 1, 0xf4,      /* carry and nonzero */
        0x3d, 1, 0, 0x74, 1, 0xf4,
        0x83, 0xf9, 5, 0x74, 1, 0xf4,      /* CX unchanged */
        0x39, 0xda, 0x74, 1, 0xf4,         /* DX=BX */
        0x39, 0xdf, 0x74, 1, 0xf4,         /* DI=BX */
        0x8c, 0xc0, 0x39, 0xd8, 0x74, 1, 0xf4, /* ES=BX */
        0xcd, 0x20
    };
    ComResult result = readonly_run(pairs, image, sizeof image);
    assert(!result.error && !result.value);
    uint8_t other[] = {0xb8, 5, 0x65, 0xcd, 0x21};
    for (unsigned al = 5; al <= 7; al += 2) {
        other[1] = (uint8_t)al;
        result = readonly_run(pairs, other, sizeof other);
        assert(result.error && !strcmp(result.error, "unsupported INT 21h function"));
        assert(result.ip == COM_ENTRY + 3 && result.value == 0x65);
    }
}

static void interrupts_after_cli(DosVector *pairs)
{
    static const uint8_t image[] = {
        0xfa, 0xcd, 0x1a,                 /* CLI; INT 1Ah with AH=0 */
        0x83, 0xfa, 0x58, 0x74, 1, 0xf4, /* CMP DX,58h; JE past HLT */
        0xb4, 0x30, 0xcd, 0x21,           /* DOS version */
        0x3d, 3, 0x1e, 0x74, 1, 0xf4,    /* CMP AX,1E03h; JE past HLT */
        0xc3                              /* PSP INT 20h with IF still clear */
    };
    ComResult result = readonly_run(pairs, image, sizeof image);
    assert(!result.error && !result.ip && !result.value);

    static const uint8_t unknown[] = {0xfa, 0xcd, 0x10};
    result = readonly_run(pairs, unknown, sizeof unknown);
    assert(result.error && !strcmp(result.error, "unsupported interrupt"));
    assert(result.ip == COM_ENTRY + 1 && result.value == 0x10);
}

static void tick_runs(DosVector *pairs)
{
    static const uint8_t image[] = {
        0xbc, 1, 0,                    /* MOV SP,1: no usable stack */
        0xba, 0xff, 0xff, 0x8e, 0xda, 0x8e, 0xc2, /* DS=ES=FFFFh */
        0xbd, 2, 0,                    /* MOV BP,2 */
        0xb9, 0x34, 0x12, 0xba, 0xcd, 0xab, /* 010D: clobber CX and DX */
        0x31, 0xc0, 0x89, 0xe8, 0xf9, /* XOR AX,AX / MOV AX,BP / STC */
        0xcd, 0x1a,
        0x72, 1, 0xf4, 0x74, 1, 0xf4, /* JC and JZ must each skip HLT */
        0x85, 0xc0, 0x74, 1, 0xf4,    /* TEST AX,AX */
        0x83, 0xf9, 0x0c, 0x74, 1, 0xf4, /* CMP CX,0Ch */
        0x83, 0xfa, 0x58, 0x74, 1, 0xf4, /* CMP DX,58h */
        0x4d, 0x75, 0xd9,              /* DEC BP / JNZ 010Dh */
        0xcd, 0x20
    };
    for (unsigned run = 0; run < 2; ++run) {
        ComResult result = readonly_run(pairs, image, sizeof image);
        assert(!result.error && !result.value && result.ip == COM_ENTRY + sizeof image - 2);
    }
}

static void tick_vector(DosVector *pairs)
{
    static const uint8_t image[] = {
        0xba, 0, 0xa0, 0x8e, 0xda,      /* MOV DX,A000h / MOV DS,DX */
        0xba, 0x35, 0x12,               /* unmapped A000:1235 */
        0xb8, 0x1a, 0x25, 0xcd, 0x21,   /* Set vector 1Ah */
        0xb4, 0, 0xcd, 0x1a,            /* Query with AL=1Ah */
        0x83, 0xfa, 0x58, 0x74, 1, 0xf4, /* CMP DX,58h */
        0xb8, 0x1a, 0x35, 0xcd, 0x21,   /* Get vector 1Ah */
        0x81, 0xfb, 0x35, 0x12, 0x74, 1, 0xf4, /* CMP BX,1235h */
        0x8c, 0xc0, 0x3d, 0, 0xa0, 0x74, 1, 0xf4, /* MOV AX,ES / CMP AX,A000h */
        0xb4, 0x4c, 0xcd, 0x1a          /* Not DOS exit, even with a saved vector */
    };
    ComResult result = readonly_run(pairs, image, sizeof image);
    assert(result.error && !strcmp(result.error, "unsupported INT 1Ah function"));
    assert(result.ip == COM_ENTRY + sizeof image - 2 && result.value == 0x4c);
    fresh_vector(pairs, 0x1a);
}

static void tick_faults(DosVector *pairs)
{
    static const struct {
        uint8_t image[6], size, value;
        const char *error;
    } cases[] = {
        {{0xb4, 1, 0xcd, 0x1a}, 4, 1, "unsupported INT 1Ah function"},
        {{0xcd, 0x1a, 0xb4, 0xff, 0xcd, 0x1a}, 6, 0xff, "unsupported INT 1Ah function"},
        {{0xb4, 0x4c, 0xcd, 0x10}, 4, 0x10, "unsupported interrupt"},
        {{0xcd, 0x1a, 0xcd, 0x21}, 4, 0, "unsupported INT 21h function"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        ComResult result = readonly_run(pairs, cases[i].image, cases[i].size);
        assert(result.error && !strcmp(result.error, cases[i].error));
        assert(result.ip == COM_ENTRY + cases[i].size - 2 && result.value == cases[i].value);
    }
}

static void interrupt_budget(DosVector *pairs, uint8_t first, uint8_t last, uint8_t last_vector)
{
    /* One setup instruction, then 16 rounds of 62,500 units each. The last
     * INT spends unit 1,000,000. Resetting the budget would reach INT 20h. */
    const uint8_t image[] = {
        0xbd, 16, 0,       /* MOV BP,16 */
        0xb9, 0x1c, 0xf4,  /* 0103: MOV CX,62492 */
        0xe2, 0xfe,        /* LOOP $ */
        0xbe, 5, 0,        /* SI=5: AH=47h writes NUL over an existing PSP zero */
        0x4d,              /* DEC BP */
        0xb4, first, 0xcd, 0x21, /* MOV AH,first / INT 21h */
        0xb4, last, 0xcd, last_vector, /* MOV AH,last / INT last_vector */
        0x75, 0xed,        /* 0114: JNZ 0103h */
        0xcd, 0x20
    };
    ComResult result = readonly_run(pairs, image, sizeof image);
    assert(result.error && !strcmp(result.error, "execution budget exhausted"));
    assert(result.ip == 0x0114 && !result.value);
}

static void resize_runs(DosVector *pairs)
{
    static const uint8_t shrink[] = {
        0xbc, 1, 0,                    /* SP=1: no interrupt frame */
        0x8e, 0x1e, 0x2c, 0,          /* DS=environment, ES still PSP */
        0xbb, 16, 0, 0xb8, 0xff, 0x4a, 0xf9, 0xcd, 0x21,
        0x73, 1, 0xf4,                /* JNC past HLT, executing in free space */
        0x8e, 0xc0,                   /* MOV ES,AX (4AFFh, not PSP) */
        0xcd, 0x21, 0x72, 1, 0xf4,    /* JC past HLT */
        0x3d, 9, 0, 0x74, 1, 0xf4,    /* CMP AX,9 */
        0xcd, 0x20
    };
    ComResult result = readonly_run(pairs, shrink, sizeof shrink);
    assert(!result.error && !result.value && result.ip == COM_ENTRY + sizeof shrink - 2);

    /* A fresh launch on the same backing. Shrink to the PSP, then use an odd
     * word above the COM window. The map, not the free suffix, bounds it. */
    static const uint8_t image[] = {
        0xbb, 16, 0, 0xb4, 0x4a, 0xcd, 0x21, 0x73, 1, 0xf4,
        0xba, 0, 0x12, 0x8e, 0xda,    /* DS=1200h */
        0x89, 0x16, 1, 0,             /* 010F: MOV [0001],DX */
        0xbb, 0xff, 0xff, 0xcd, 0x21, 0x72, 1, 0xf4,
        0x81, 0xfb, 0x40, 0x10, 0x74, 1, 0xf4, /* CMP BX,1040h */
        0xc3                          /* RET via the released stack word */
    };
    GuestMemory map = memory;
    map.length = 16 + 65536;
    memcpy(bytes + 16 + COM_ENTRY, image, sizeof image);
    memset(bytes + map.length, 0xa5, 1024);
    result = run_image(&map, 65536, sizeof image);
    assert(result.error && !strcmp(result.error, "invalid guest memory access"));
    assert(result.ip == 0x10f && !result.value);
    assert(!memcmp(bytes + map.length, "\xa5\xa5\xa5\xa5", 4));
    check_output(NULL, 0);
    map.length += 1024;
    result = run_image(&map, 66560, sizeof image);
    assert(!result.error && !result.ip && !result.value);
    assert(!memcmp(bytes + 16 + 65536, "\xa5\x00\x12\xa5", 4));
    check_environment(&map);
    check_output(NULL, 0);
}

static void resize_budget(DosVector *pairs)
{
    /* One setup unit, then 16 rounds of 62,500 minus the final JNZ.
     * Both same-size calls preserve AX, BX and the ZF from DEC BP. */
    static const uint8_t image[] = {
        0xbd, 16, 0,       /* MOV BP,16 */
        0xbb, 0, 0x10,     /* 0103: MOV BX,1000h */
        0xb9, 0x1d, 0xf4,  /* MOV CX,62493 */
        0xe2, 0xfe, 0x4d,  /* LOOP $ / DEC BP */
        0xb4, 0x4a, 0xcd, 0x21, 0xcd, 0x21,
        0x75, 0xef,        /* 0112: JNZ 0103h */
        0xcd, 0x20
    };
    ComResult result = readonly_run(pairs, image, sizeof image);
    assert(result.error && !strcmp(result.error, "execution budget exhausted"));
    assert(result.ip == 0x0112 && !result.value);
}

static void dollar_strings(void)
{
    uint8_t text[] = {'!', 'A', 0, 'B', '$', 'X'};
    GuestMemory map = {.bytes = text, sizeof text, 0x11100, 5};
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

static void check_read(Cpu cpu, GuestMemory *map, uint16_t ax, uint16_t flags)
{
    Cpu expected = cpu;
    expected.reg[AX] = ax;
    expected.flags = flags;
    assert(!dos_input(&cpu, map, &standard));
    check_cpu(&cpu, &expected);
}

static void check_read_failure(Cpu cpu, GuestMemory *map, const char *diagnostic)
{
    Cpu before = cpu;
    const char *error = dos_input(&cpu, map, &standard);
    assert(error && !strcmp(error, diagnostic));
    check_cpu(&cpu, &before);
}

static void reread_budget(DosVector *pairs)
{
    /* A successful rewind can cause the same data to be read forever.
     * Ten units per pass, including both interrupts and the final jump. */
    static const uint8_t image[] = {
        0x31, 0xdb,                /* XOR BX,BX */
        0xb9, 1, 0,                /* MOV CX,1 */
        0xba, 0, 2,                /* MOV DX,0200h */
        0xb4, 0x3f, 0xcd, 0x21,    /* Read one byte */
        0xba, 0xff, 0xff,          /* MOV DX,-1 */
        0x89, 0xd1,                /* MOV CX,DX */
        0xb8, 1, 0x42, 0xcd, 0x21, /* Seek back one byte */
        0xeb, 0xe8                 /* JMP 0100h */
    };
    assert(COM_EXECUTION_BUDGET % 10 == 0);
    memcpy(bytes + ENV_BYTES + COM_ENTRY, image, sizeof image);
    input.destination = bytes + ENV_BYTES + 0x200;
    input.requested = input.result = 1;
    input.seekable = 1;
    moves = 0;
    ComResult result = com_run(&memory, SEGMENT_SIZE, sizeof image, NULL, 0, pairs, NULL);
    assert(result.error && !strcmp(result.error, "execution budget exhausted"));
    assert(result.ip == COM_ENTRY && !result.value && !result.interrupted);
    assert(input.calls == COM_EXECUTION_BUDGET / 10 && moves == input.calls);
    assert(!input.consumed);
    memset(&input, 0, sizeof input);
    moves = 0;
}

static void relative_input_positions(void)
{
    static const struct {
        uint16_t high, low;
        int32_t delta;
        long position;
    } cases[] = {
        {0xffff, 0xfffe, -2, 4094}, {0, 0, 0, 0},
        {1, 3, 65539, 0x12345}, {0x7fff, 0xffff, INT32_MAX, INT32_MAX},
        {0x8000, 0, INT32_MIN, -1}, {0xffff, 0xffff, -1, -1}
    };
    DosHandles handles = standard;
    handles.slots[5] = DOS_STDIN;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x4201;
        cpu.reg[BX] = i & 1 ? 0 : 5;
        cpu.reg[CX] = cases[i].high;
        cpu.reg[DX] = cases[i].low;
        Cpu expected = cpu;
        move_delta = cases[i].delta;
        move_reply = cases[i].position;
        if (move_reply < 0) {
            expected.reg[AX] = 25;
            expected.flags |= CPU_FLAG_CF;
        } else {
            expected.reg[AX] = (uint16_t)move_reply;
            expected.reg[DX] = (uint16_t)((uint32_t)move_reply >> 16);
            expected.flags &= ~CPU_FLAG_CF;
        }
        moves = 0;
        dos_seek_input(&cpu, &handles);
        check_cpu(&cpu, &expected);
        assert(moves == 1);
    }
    moves = 0;
    for (unsigned i = 0; i < 256; ++i) {
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x4200 | i;
        cpu.reg[BX] = i == 1 ? 0x100 : 0;
        Cpu expected = cpu;
        expected.reg[AX] = i == 1 ? 6 : 1;
        expected.flags |= CPU_FLAG_CF;
        dos_seek_input(&cpu, &handles);
        check_cpu(&cpu, &expected);
    }
    for (unsigned i = 1; i <= DOS_HANDLE_COUNT; ++i) {
        if (i == 5)
            continue;
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x4201;
        cpu.reg[BX] = i;
        dos_seek_input(&cpu, &handles);
        assert(cpu.reg[AX] == 6 && (cpu.flags & CPU_FLAG_CF));
    }
    assert(!moves);
}

static void counted_reads(void)
{
    uint8_t text[] = "!abcd?";
    GuestMemory map = {.bytes = text, sizeof text, 0x11100, 5};
    Cpu cpu = sentinel; /* DS:DX = 1100:0101, CX=4 */
    cpu.reg[AX] = 0x3fab;
    cpu.flags = 0x0202;
    check_read(cpu, &map, 6, 0x0203); /* stdout is not readable */
    cpu.ds = 0xffff;
    cpu.reg[BX] = 0x0100; /* BL alone looks like stdin */
    check_read(cpu, &map, 6, 0x0203);
    cpu.reg[CX] = 0;
    check_read(cpu, &map, 6, 0x0203);
    cpu.reg[BX] = 0;
    cpu.flags = 0xffff;
    check_read(cpu, &map, 0, 0xfffe); /* no lookup or read */
    assert(!input.calls && !input.consumed && !memcmp(text, "!abcd?", 6));

    cpu.ds = sentinel.ds;
    cpu.reg[CX] = 4;
    input.destination = text + 1;
    input.requested = 4;
    input.result = 3;
    map.length = 4; /* only the short result would fit, despite spare capacity */
    check_read_failure(cpu, &map, "invalid DOS read buffer");
    assert(!input.calls && !input.consumed && !memcmp(text, "!abcd?", 6));
    map.length = 5;
    check_read(cpu, &map, 3, 0xfffe);
    assert(input.calls == 1 && input.consumed == 3);
    assert(!memcmp(text, "!\0$\032d?", 6));
    cpu.flags = 0;
    input.result = 1;
    check_read(cpu, &map, 1, 0);
    assert(input.calls == 2 && input.consumed == 4);
    static const uint8_t expected[] = {'!', 0xff, '$', 0x1a, 'd', '?'};
    assert(!memcmp(text, expected, sizeof expected));
    cpu.flags = sentinel.flags;
    input.result = 0;
    check_read(cpu, &map, 0, 0x0ed6);
    assert(input.calls == 3 && input.consumed == 4);
    assert(!memcmp(text, expected, sizeof expected));

    /* Host error, one byte too many, and a count that would narrow to zero. */
    static const long invalid[] = {-1, 5, 65536};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        input.result = invalid[i];
        check_read_failure(cpu, &map, "standard input read failed");
        assert(input.calls == 4 + i && input.consumed == 4);
        assert(!memcmp(text, expected, sizeof expected));
    }
    memset(&input, 0, sizeof input);
    check_output(NULL, 0);
}

static void read_limit(void)
{
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x11000, 65537};
    Cpu cpu = sentinel;
    cpu.reg[AX] = 0x3f00;
    cpu.reg[BX] = 0;
    cpu.reg[DX] = 0xffff;
    cpu.reg[CX] = 2;
    bytes[0] = bytes[0xfffe] = bytes[0xffff] = bytes[65536] = 0xa5;
    input.destination = bytes + 0xffff;
    input.requested = 2;
    check_read_failure(cpu, &map, "invalid DOS read buffer"); /* even at EOF */
    assert(!input.calls && bytes[0xffff] == 0xa5);
    cpu.reg[CX] = 1;
    input.requested = 1;
    input.result = 1;
    check_read(cpu, &map, 1, 0x0ed6);
    assert(input.calls == 1 && input.consumed == 1 && !bytes[0xffff]);
    assert(bytes[0] == 0xa5 && bytes[0xfffe] == 0xa5 && bytes[65536] == 0xa5);
    memset(&input, 0, sizeof input);
}

static void stream_info(DosVector *pairs)
{
    DosHandles handles = standard;
    handles.slots[3] = DOS_OPAQUE;
    handles.slots[19] = DOS_STDOUT;
    DosHandles before = handles;
    static const uint16_t numbers[] = {0, 1, 2, 3, 19, 4, 20, 0x100, 0xffff};
    for (size_t i = 0; i < sizeof numbers / sizeof numbers[0]; ++i) {
        Cpu cpu = sentinel;
        cpu.reg[AX] = 0x4400;
        cpu.reg[BX] = numbers[i];
        cpu.reg[DX] = 0x5556;
        Cpu expected = cpu;
        if (i < 5) {
            cpu.flags |= CPU_FLAG_CF;
            expected.flags &= ~CPU_FLAG_CF;
            expected.reg[DX] = 0;
        } else {
            cpu.flags &= ~CPU_FLAG_CF;
            expected.flags |= CPU_FLAG_CF;
            expected.reg[AX] = 6;
        }
        dos_change_handle(&cpu, &handles);
        check_cpu(&cpu, &expected);
        assert(!memcmp(&handles, &before, sizeof handles));
    }
    static const uint16_t requests[] = {0, 0x80, 0xff, 0x100, 0x1ff, 0x200, 0x7fff, 0xffff};
    handles.slots[4] = DOS_STDIN;
    before = handles;
    for (unsigned bx = 0; bx <= DOS_HANDLE_COUNT + 1; ++bx) {
        for (size_t i = 0; i < sizeof requests / sizeof requests[0]; ++i) {
            for (unsigned cf = 0; cf < 2; ++cf) {
                Cpu cpu = sentinel;
                cpu.reg[AX] = 0x4401;
                cpu.reg[BX] = bx;
                cpu.reg[DX] = requests[i];
                cpu.flags = cf ? 0xffff : 0x0ed6;
                Cpu expected = cpu;
                if (bx > 4 && bx != 19) {
                    expected.reg[AX] = 6;
                    expected.flags |= CPU_FLAG_CF;
                } else if (requests[i] >= 0x200) {
                    expected.reg[AX] = 13;
                    expected.flags |= CPU_FLAG_CF;
                } else {
                    expected.reg[AX] = 0x4400;
                    expected.flags &= ~CPU_FLAG_CF;
                }
                dos_change_handle(&cpu, &handles);
                check_cpu(&cpu, &expected);
                assert(!memcmp(&handles, &before, sizeof handles));
            }
        }
    }
    uint8_t other[] = {0xb8, 2, 0x44, 0xcd, 0x21};
    for (unsigned al = 2; al <= 0xff; ++al) {
        other[1] = (uint8_t)al;
        ComResult result = readonly_run(pairs, other, sizeof other);
        assert(result.error && !strcmp(result.error, "unsupported INT 21h function"));
        assert(result.ip == COM_ENTRY + 3 && result.value == 0x44);
    }
    /* Each pass through MOV, INT and JMP costs three units. */
    uint8_t loop[] = {0xb8, 0, 0x44, 0xcd, 0x21, 0xeb, 0xf9};
    for (unsigned al = 0; al <= 1; ++al) {
        loop[1] = (uint8_t)al;
        ComResult result = readonly_run(pairs, loop, sizeof loop);
        assert(result.error && !strcmp(result.error, "execution budget exhausted"));
        assert(result.ip == COM_ENTRY + 3);
    }
}

static void handle_changes(void)
{
    DosHandles handles = standard;
    Cpu cpu = sentinel;
    cpu.reg[BX] = 0;
    cpu.reg[AX] = 0x45ab;
    Cpu expected = cpu;
    expected.flags &= ~CPU_FLAG_CF;
    for (unsigned n = 3; n < DOS_HANDLE_COUNT; ++n) {
        cpu.reg[AX] = 0x45ab;
        dos_change_handle(&cpu, &handles);
        expected.reg[AX] = n;
        check_cpu(&cpu, &expected);
        assert(handles.slots[n] == DOS_STDIN);
    }
    static const struct {
        uint16_t function, source, target, error;
    } failures[] = {
        {0x45, 0, 0, 4}, {0x45, 0x100, 0, 6}, {0x3e, 0xffff, 0, 6},
        {0x46, 0, 0x101, 6}, {0x46, 0x100, 1, 6}, {0x46, DOS_HANDLE_COUNT, 1, 6}
    };
    for (size_t i = 0; i < sizeof failures / sizeof failures[0]; ++i) {
        DosHandles before = handles;
        cpu.reg[AX] = failures[i].function << 8;
        cpu.reg[BX] = failures[i].source;
        cpu.reg[CX] = failures[i].target;
        cpu.flags &= ~CPU_FLAG_CF;
        expected = cpu;
        expected.reg[AX] = failures[i].error;
        expected.flags |= CPU_FLAG_CF;
        dos_change_handle(&cpu, &handles);
        check_cpu(&cpu, &expected);
        assert(!memcmp(&handles, &before, sizeof handles));
    }
    cpu.reg[AX] = 0x4607;
    cpu.reg[BX] = cpu.reg[CX] = 2;
    expected = cpu;
    expected.flags &= ~CPU_FLAG_CF;
    dos_change_handle(&cpu, &handles);
    check_cpu(&cpu, &expected);
    assert(handles.slots[2] == DOS_OPAQUE);
    cpu.reg[AX] = 0x3e55;
    cpu.reg[BX] = 5;
    expected = cpu;
    dos_change_handle(&cpu, &handles);
    check_cpu(&cpu, &expected);
    assert(!handles.slots[5]);
    cpu.reg[AX] = 0x4600;
    cpu.reg[CX] = 1;
    dos_change_handle(&cpu, &handles);
    assert(cpu.reg[AX] == 6 && (cpu.flags & CPU_FLAG_CF) && handles.slots[1] == DOS_STDOUT);
    cpu.reg[BX] = 1;
    cpu.reg[AX] = 0x4500;
    dos_change_handle(&cpu, &handles);
    assert(cpu.reg[AX] == 5 && !(cpu.flags & CPU_FLAG_CF) && handles.slots[5] == DOS_STDOUT);
}

static void handle_aliases(void)
{
    DosHandles handles = standard;
    Cpu cpu = sentinel;
    cpu.reg[BX] = 0;
    cpu.reg[AX] = 0x3e00;
    dos_change_handle(&cpu, &handles);
    assert(!handles.slots[0] && !(cpu.flags & CPU_FLAG_CF));
    dos_change_handle(&cpu, &handles);
    assert(cpu.reg[AX] == 6 && (cpu.flags & CPU_FLAG_CF));
    cpu.reg[AX] = 0x4500;
    dos_change_handle(&cpu, &handles);
    assert(cpu.reg[AX] == 6 && (cpu.flags & CPU_FLAG_CF));
    cpu.reg[BX] = 2;
    cpu.reg[AX] = 0x4500;
    dos_change_handle(&cpu, &handles);
    assert(!cpu.reg[AX] && !(cpu.flags & CPU_FLAG_CF) && handles.slots[0] == DOS_OPAQUE);
    cpu.reg[BX] = 0;
    cpu.reg[AX] = 0x3f00;
    assert(!dos_input(&cpu, NULL, &handles));
    assert(cpu.reg[AX] == 6 && (cpu.flags & CPU_FLAG_CF) && !input.calls);
    cpu.reg[AX] = 0x4000;
    assert(!dos_output(&cpu, NULL, &handles));
    assert(cpu.reg[AX] == 6 && (cpu.flags & CPU_FLAG_CF) && !output.calls);

    /* A full table can still replace an open slot without allocating. */
    memset(handles.slots, DOS_STDIN, sizeof handles.slots);
    handles.slots[1] = DOS_STDOUT;
    cpu.reg[BX] = 1;
    cpu.reg[CX] = 0;
    cpu.reg[AX] = 0x46ab;
    Cpu expected = cpu;
    expected.flags &= ~CPU_FLAG_CF;
    dos_change_handle(&cpu, &handles);
    check_cpu(&cpu, &expected);
    assert(handles.slots[0] == DOS_STDOUT && handles.slots[1] == DOS_STDOUT);
    cpu.reg[BX] = 0;
    cpu.reg[AX] = 0x4000;
    cpu.reg[CX] = 0;
    assert(!dos_output(&cpu, NULL, &handles));
    assert(!cpu.reg[AX] && !(cpu.flags & CPU_FLAG_CF) && !output.calls);
    cpu.reg[AX] = 0x3f00;
    assert(!dos_input(&cpu, NULL, &handles));
    assert(cpu.reg[AX] == 6 && (cpu.flags & CPU_FLAG_CF) && !input.calls);
}

static void handle_reset(DosVector *pairs)
{
    static const uint8_t close_input[] = {0xb4, 0x3e, 0xcd, 0x21, 0xcd, 0x20};
    static const uint8_t duplicate[] = {
        0xb4, 0x45, 0xcd, 0x21, 0x3d, 3, 0, 0x74, 1, 0xf4, 0xcd, 0x20
    };
    ComResult result = readonly_run(pairs, close_input, sizeof close_input);
    assert(!result.error && !result.value);
    result = readonly_run(pairs, duplicate, sizeof duplicate);
    assert(!result.error && !result.value);
}

static void read_runs(DosVector *pairs)
{
    static const uint8_t image[] = {
        0xba, 0xff, 0xff, 0xb1, 2, /* DX=FFFFh, CL=2 */
        0xb4, 0x3f, 0xcd, 0x21, 0xc3
    };
    ComResult result = readonly_run(pairs, image, sizeof image);
    assert(result.error && !strcmp(result.error, "invalid DOS read buffer"));
    assert(result.ip == 0x107 && result.value == 0x3f && !input.calls);

    static const uint8_t read_one[] = {0x41, 0xb4, 0x3f, 0xcd, 0x21, 0xc3}; /* INC CX */
    input.destination = bytes + 16; /* PSP:0000 */
    input.requested = 1;
    input.result = -1;
    result = readonly_run(pairs, read_one, sizeof read_one);
    assert(result.error && !strcmp(result.error, "standard input read failed"));
    assert(result.ip == 0x103 && result.value == 0x3f && input.calls == 1);
    memset(&input, 0, sizeof input);
    interrupt_budget(pairs, 0x30, 0x3f, 0x21); /* version clears BX and CX */
    assert(!input.calls);
}

static void counted_writes(void)
{
    uint8_t text[] = {'!', 'A', 0, '$', 'B', 'X'};
    GuestMemory map = {.bytes = text, sizeof text, 0x11100, 5};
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
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x11000, 65537};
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
    GuestMemory map = {.bytes = text, sizeof text, 0x11101, sizeof text};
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

static const uint8_t version_image[] = {
#include "../build/test-version-run.inc"
};

static int nested_default(void)
{
    /* Use a disjoint guest and scratch during the outer 4.00 run. */
    GuestMemory inner = memory;
    inner.bytes = bytes + 2 * SEGMENT_SIZE;
    inner.capacity = inner.length = ENV_BYTES + SEGMENT_SIZE;
    DosVector *scratch = malloc(DOS_VECTOR_COUNT * sizeof *scratch);
    assert(scratch);
    memcpy(inner.bytes + ENV_BYTES + COM_ENTRY, version_image, sizeof version_image);
    const uint8_t tail[] = {3, 30};
    ComResult r = com_run(&inner, SEGMENT_SIZE, sizeof version_image, tail, 2, scratch, NULL);
    free(scratch);
    assert(!r.error && !r.value);
    ++polls;
    return 0;
}

static ComResult multiplex_run(DosVector *pairs, const uint8_t *image, size_t size, DosVersion v)
{
    const ComConfig config = {.drive=NULL, .version=v};
    memcpy(bytes + ENV_BYTES + COM_ENTRY, image, size);
    return com_run_configured(&memory, SEGMENT_SIZE, size, NULL, 0, pairs, NULL, &config);
}

static void error_query(DosVector *pairs)
{
    for (unsigned version = 0; version < 2; ++version) {
        DosVersion profile = version ? DOS_400 : DOS_330;
        for (unsigned bit = 0; bit < 16; ++bit) {
            uint16_t selector = 1u << bit;
            uint8_t rejected[] = {
                0xb4, 0x4f, 0xcd, 0x21, 0xbb, (uint8_t)selector, (uint8_t)(selector >> 8),
                0xb4, 0x59, 0xcd, 0x21
            };
            ComResult r = multiplex_run(pairs, rejected, sizeof rejected, profile);
            assert(r.error && !strcmp(r.error, "unsupported INT 21h function"));
            assert(r.value == 0x59 && r.ip == COM_ENTRY + 9);
        }
        /* A second run using the same storage starts with no saved error. */
        const uint8_t fresh[] = {
            0xbb, 0, 0, 0xb8, 0xff, 0x59, 0xb9, 0, 0, 0xcd, 0x21,
            0x0b, 0xc3, 0x0b, 0xc1, 0x74, 1, 0xf4, 0xcd, 0x20
        };
        ComResult r = multiplex_run(pairs, fresh, sizeof fresh, profile);
        assert(!r.error && !r.value);
    }
}

static void append_query(DosVector *pairs)
{
    /* Unusable SP and unrelated nonzero DX. Only AL=0 is a query. */
    uint8_t query[] = {0xbc, 1, 0, 0xba, 0xff, 0xff, 0xb8, 0, 0xb7, 0xcd, 0x2f, 0xcd, 0x20};
    static const uint8_t unmapped[] = {
        0xb8, 0xff, 0xff, 0x8e, 0xd8, 0xba, 0, 0, 0xb8, 0x2f, 0x25, 0xcd, 0x21,
        0xb8, 0, 0xb7, 0xcd, 0x2f, 0xcd, 0x20
    };
    for (unsigned v = 0; v < 2; ++v) {
        DosVersion version = v ? DOS_400 : DOS_330;
        for (unsigned al = 0; al <= 255; ++al) {
            query[7] = (uint8_t)al;
            ComResult r = multiplex_run(pairs, query, sizeof query, version);
            if (!al || al == 7)
                assert(!r.error && !r.value && r.ip == 0x10b);
            else
                assert(r.error && !strcmp(r.error, "unsupported interrupt") &&
                       r.ip == 0x109 && r.value == 0x2f);
        }
        /* Replace MOV DX,FFFF with MOV BX,mask for each individual bit. */
        query[3] = 0xbb;
        query[7] = 7;
        for (unsigned bit = 0; bit < 16; ++bit) {
            query[4] = (uint8_t)(1u << bit);
            query[5] = (uint8_t)((1u << bit) >> 8);
            ComResult denied = multiplex_run(pairs, query, sizeof query, version);
            assert(denied.error && !strcmp(denied.error, "unsupported interrupt") &&
                   denied.ip == 0x109 && denied.value == 0x2f);
        }
        query[3] = 0xba;
        query[4] = query[5] = 0xff;
        query[7] = 0;
        const uint8_t adjacent[] = {0xb6, 0xb8};
        for (size_t i = 0; i < sizeof adjacent; ++i) {
            query[8] = adjacent[i];
            ComResult r = multiplex_run(pairs, query, sizeof query, version);
            assert(r.error && r.ip == 0x109 && r.value == 0x2f);
        }
        query[8] = 0xb7;
        ComResult r = multiplex_run(pairs, unmapped, sizeof unmapped, version);
        assert(r.error && r.ip == 0x110 && r.value == 0x2f);
    }
}

static void ifs_installation(DosVector *pairs)
{
    /* Even a bad stack and unmapped DS:SI need no frame or pointer check. */
    uint8_t query[] = {
        0xbc, 1, 0, 0xbe, 0xff, 0xff, 0x8e, 0xde, 0xbb, 0xff, 0xff,
        0xb8, 0, 5, 0xcd, 0x2f, 0xcd, 0x20
    };
    for (unsigned v = 0; v < 2; ++v) {
        DosVersion version = v ? DOS_400 : DOS_330;
        for (unsigned al = 0; al < 256; ++al) {
            query[12] = (uint8_t)al;
            ComResult r = multiplex_run(pairs, query, sizeof query, version);
            if (version == DOS_400 && al == 0)
                assert(!r.error && !r.value && r.ip == 0x110);
            else
                assert(r.error && !strcmp(r.error, "unsupported interrupt") &&
                       r.ip == 0x10e && r.value == 0x2f);
        }
    }
    query[12] = 0;
    const uint8_t neighbors[] = {4, 6};
    for (size_t i = 0; i < sizeof neighbors; ++i) {
        query[13] = neighbors[i];
        ComResult r = multiplex_run(pairs, query, sizeof query, DOS_400);
        assert(r.error && r.ip == 0x10e && r.value == 0x2f);
    }
    query[13] = 5;
    query[15] = 0x2e;
    ComResult r = multiplex_run(pairs, query, sizeof query, DOS_400);
    assert(r.error && r.ip == 0x10e && r.value == 0x2e);

    /* Same offset as default, different segment. Guest entry must fault. */
    static const uint8_t invalid[] = {
        0xb8, 0xff, 0xff, 0x8e, 0xd8, 0xba, 0x2f, 0, 0xb8, 0x2f, 0x25, 0xcd, 0x21,
        0xb8, 0, 5, 0xcd, 0x2f, 0xcd, 0x20
    };
    r = multiplex_run(pairs, invalid, sizeof invalid, DOS_400);
    assert(r.error && r.ip == 0x110 && r.value == 0x2f);
}

static void message_queries(DosVector *pairs)
{
    /* No stack frame even at SP=1. Test the complete DL domain with a
     * nonzero DH, including the odd setters, and repeat under 3.30. */
    uint8_t query[] = {0xbc, 1, 0, 0xba, 0, 0xab, 0xb8, 0x2e, 0x12, 0xcd, 0x2f, 0xcd, 0x20};
    for (unsigned i = 0; i < 256; ++i) {
        query[4] = i;
        ComResult r = multiplex_run(pairs, query, sizeof query, DOS_400);
        if (i <= 8 && !(i & 1))
            assert(!r.error && !r.value && r.ip == 0x10b);
        else
            assert(r.error && !strcmp(r.error, "unsupported interrupt") &&
                   r.value == 0x2f && r.ip == 0x109);
        r = multiplex_run(pairs, query, sizeof query, DOS_330);
        assert(r.error && r.value == 0x2f && r.ip == 0x109);
    }
    query[4] = 0;
    const uint16_t others[] = {0x122d, 0x122f, 0x112e, 0x132e, 0xb702};
    for (size_t i = 0; i < sizeof others / sizeof others[0]; ++i) {
        query[7] = (uint8_t)others[i];
        query[8] = others[i] >> 8;
        ComResult r = multiplex_run(pairs, query, sizeof query, DOS_400);
        assert(r.error && r.value == 0x2f && r.ip == 0x109);
    }

    /* An installed unmapped vector cannot fall through to the default. */
    static const uint8_t unmapped[] = {
        0xb8, 0xff, 0xff, 0x8e, 0xd8, 0xba, 0, 0, 0xb8, 0x2f, 0x25, 0xcd, 0x21,
        0xb8, 0x2e, 0x12, 0xcd, 0x2f, 0xcd, 0x20
    };
    ComResult r = multiplex_run(pairs, unmapped, sizeof unmapped, DOS_400);
    assert(r.error && r.ip == 0x110 && r.value == 0x2f);

    /* One setup, 16 rounds of 62494 LOOPs and six other instructions.
     * The final INT uses unit 1000000, leaving the JNZ unexecuted. */
    uint8_t budget[] = {
        0xbd, 16, 0, 0xb9, 0x1e, 0xf4, 0xe2, 0xfe, 0xb8, 0x2e, 0x12,
        0x4d, 0x90, 0xcd, 0x2f, 0x75, 0xf2, 0xcd, 0x20
    };
    r = multiplex_run(pairs, budget, sizeof budget, DOS_400);
    assert(r.error && !strcmp(r.error, "execution budget exhausted") && r.ip == 0x10f);
    budget[9] = 0;
    budget[10] = 5;
    r = multiplex_run(pairs, budget, sizeof budget, DOS_400);
    assert(r.error && !strcmp(r.error, "execution budget exhausted") && r.ip == 0x10f);
    r = multiplex_run(pairs, budget, sizeof budget, DOS_330);
    assert(r.error && !strcmp(r.error, "unsupported interrupt") && r.ip == 0x10d && r.value == 0x2f);
    budget[9] = 7;
    budget[10] = 0xb7;
    r = multiplex_run(pairs, budget, sizeof budget, DOS_400);
    assert(r.error && !strcmp(r.error, "execution budget exhausted") && r.ip == 0x10f);
    budget[9] = 0;
    r = multiplex_run(pairs, budget, sizeof budget, DOS_330);
    assert(r.error && !strcmp(r.error, "execution budget exhausted") && r.ip == 0x10f);
}

static void version_runs(DosVector *pairs)
{
    const DosDrive drive = {NULL, 0};
    const ComConfig defaults = {0}, four = {.drive=NULL, .version=DOS_400}, mapped = {.drive=&drive, .version=DOS_400};
    const ComConfig *cases[] = {&four, NULL, &mapped, &defaults};
    uint8_t startup[ENV_BYTES + COM_ENTRY];
    polls = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const uint8_t tail[] = {i & 1 ? 3 : 4, i & 1 ? 30 : 0};
        memcpy(bytes + ENV_BYTES + COM_ENTRY, version_image, sizeof version_image);
        ComResult r = com_run_configured(&memory, SEGMENT_SIZE, sizeof version_image, tail, 2,
                                         pairs, i == 0 ? nested_default : NULL, cases[i]);
        assert(!r.error && !r.value && polls);
        if (!i)
            memcpy(startup, bytes, sizeof startup);
        /* Exclude just the two distinct bytes supplied in the command tail. */
        assert(!memcmp(bytes, startup, ENV_BYTES + 0x81));
        assert(!memcmp(bytes + ENV_BYTES + 0x83, startup + ENV_BYTES + 0x83, COM_ENTRY - 0x83));
    }
    const ComConfig invalid = {.drive=NULL, .version=(DosVersion)2};
    polls = 0;
    bytes[ENV_BYTES] = 0x55;
    bytes[0] = 0xaa;
    ComResult r = com_run_configured(&memory, SEGMENT_SIZE, sizeof version_image, NULL, 0,
                                     pairs, take_break, &invalid);
    assert(r.error && !strcmp(r.error, "invalid DOS version") && !polls);
    assert(bytes[ENV_BYTES] == 0x55 && bytes[0] == 0xaa);
}

static void mapped_directory(DosVector *pairs)
{
    DosEntry entries[] = {
        {"ABCDEFGH.123", 0, 16, 0}, {"ABCDEFGH.123", 1, 16, 0},
        {"ABCDEFGH.123", 2, 16, 0}, {"ABCDEFGH.123", 3, 16, 0},
        {"ABCDEFGH.12", 4, 16, 0}, {"A", 5, 16, 0}, {"DECOY", 0, 0, 0}
    };
    DosDrive drive = {entries, 7};
    assert(dos_drive_valid(&drive));
    static const char full[] = "ABCDEFGH.123\\ABCDEFGH.123\\ABCDEFGH.123\\ABCDEFGH.123\\ABCDEFGH.12";
    assert(sizeof full == 64);
    uint8_t ram[160] = {0};
    GuestMemory map = {.bytes = ram, sizeof ram, 0, sizeof ram};
    Cpu cpu = {0};
    cpu.flags = 0xffff;
    uint8_t cwd = 0;
    strcpy((char *)ram, full);
    dos_chdir(&cpu, &map, &drive, &cwd);
    assert(cwd == 5 && cpu.flags == 0xfffe);
    cpu.reg[SI] = 96;
    cpu.reg[DX] = 0xff03;
    memset(ram + 96, 0xcc, 64);
    for (unsigned n = 0; n < 64; ++n) {
        map.length = 96 + n;
        Cpu before = cpu;
        assert(dos_getcwd(&cpu, &map, &drive, cwd));
        check_cpu(&cpu, &before);
        for (unsigned j = 96; j < 160; ++j)
            assert(ram[j] == 0xcc);
    }
    cpu.reg[DX] = 4;
    assert(!dos_getcwd(&cpu, &map, &drive, cwd));
    assert(cpu.reg[AX] == 15 && cpu.flags == 0xffff);
    map.length = sizeof ram;
    cpu.reg[DX] = 0;
    assert(!dos_getcwd(&cpu, &map, &drive, cwd));
    assert(!memcmp(ram + 96, full, 64) && cpu.reg[AX] == 0x0100 && cpu.flags == 0xfffe);
    const char *bad[] = {"A", "C:", "", "D:\\", "C:\\..", "C:\\DECOY", "C:\\CON",
                         "C:\\LPT1.X", "C:Z:", "\\\\NET", "C:/", "C:\\.\\..", "*.*"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        strcpy((char *)ram, bad[i]);
        cpu.reg[AX] = 0x3b00;
        dos_chdir(&cpu, &map, &drive, &cwd);
        assert(cwd == 5 && cpu.reg[AX] == 3 && cpu.flags == 0xffff);
    }
    memcpy(ram, full, 63);
    strcpy((char *)ram + 63, "\\*.*");
    cpu.reg[CX] = 16;
    cpu.reg[AX] = 0x4e00;
    dos_search_validated(&cpu, &map, (DosDta){0, 96}, &drive, 0);
    assert(cpu.flags == 0xfffe && ram[126] == 'A');
    memset(ram, 'A', 68);
    ram[68] = 0;
    dos_chdir(&cpu, &map, &drive, &cwd);
    assert(cpu.reg[AX] == 3 && cwd == 5);
    cpu.reg[DX] = 159;
    ram[159] = '.';
    dos_chdir(&cpu, &map, &drive, &cwd);
    assert(cpu.reg[AX] == 3 && cwd == 5);
    cpu.reg[DX] = 0;
    strcpy((char *)ram, "C:..");
    dos_chdir(&cpu, &map, &drive, &cwd);
    assert(cwd == 4 && cpu.flags == 0xfffe);
    strcpy((char *)ram, "\\");
    dos_chdir(&cpu, &map, &drive, &cwd);
    assert(!cwd && cpu.flags == 0xfffe);

    static const uint8_t change[] = {0xba, 9, 1, 0xb4, 0x3b, 0xcd, 0x21, 0xcd, 0x20, '.', 0};
    memcpy(bytes + ENV_BYTES + COM_ENTRY, change, sizeof change);
    ComResult r = com_run_with_drive(&memory, SEGMENT_SIZE, sizeof change, NULL, 0, pairs, NULL, NULL);
    assert(r.error && r.value == 0x3b);
}

static void catalog_media(DosVector *pairs)
{
    const DosDrive empty = {NULL, 0};
    /* BX high byte is a decoy. Test both default and explicit C: with an
     * unmapped buffer, then check every selector against a writable span. */
    uint8_t image[] = {
        0xbb, 0, 0xaa, 0xba, 0x01, 0x03, 0xb8, 0, 0x69, 0xf8, 0xcd, 0x21,
        0x73, 0x05, 0x3d, 0, 0, 0x74, 0x05, 0xb8, 1, 0x4c, 0xcd, 0x21, 0xcd, 0x20
    };
    uint8_t *entry = bytes + ENV_BYTES + COM_ENTRY;
    for (unsigned bl = 0; bl < 256; ++bl) {
        image[1] = bl;
        image[15] = bl == 0 || bl == 3 ? 1 : 15;
        memcpy(entry, image, sizeof image);
        ComResult r = com_run_with_drive(&memory, SEGMENT_SIZE, sizeof image, NULL, 0, pairs, NULL, &empty);
        assert(!r.error && !r.value);
        for (unsigned j = 0; j < 25; ++j)
            assert(entry[0x201 + j] == 0);
    }
    static const uint8_t select[] = {
        0xba, 0, 0x55, 0xb4, 0x0e, 0xcd, 0x21, 0x3d, 3, 0x0e, 0x75, 9,
        0xb4, 0x19, 0xcd, 0x21, 0x3d, 2, 0x19, 0x74, 5,
        0xb8, 1, 0x4c, 0xcd, 0x21, 0xcd, 0x20
    };
    for (unsigned dl = 0; dl < 256; ++dl) {
        memcpy(entry, select, sizeof select);
        entry[1] = dl;
        ComResult r = com_run_with_drive(&memory, SEGMENT_SIZE, sizeof select, NULL, 0, pairs, NULL, &empty);
        assert(!r.error && !r.value);
    }
    for (unsigned i = 0; i < 3; ++i) {
        const uint8_t *program = i ? image : select;
        size_t n = i ? sizeof image : sizeof select;
        memcpy(entry, program, n);
        if (i == 2)
            entry[7] = 1; /* AX=6901h remains unsupported even with a drive. */
        ComResult r = com_run_with_drive(&memory, SEGMENT_SIZE, n, NULL, 0, pairs, NULL,
                                         i == 2 ? &empty : NULL);
        assert(r.error && r.value == (i ? 0x69 : 0x0e));
    }
}

static void drive_search(DosVector *pairs)
{
    static const uint8_t image[] = {
#include "../build/test-drive-search.inc"
    };
    DosEntry entries[] = {
        {"DIR", 0, 16, 0}, {"SUB", 1, 16, 0}, {"HI.TXT", 2, 32, 0xabcd1234ul},
        {"Z", 0, 1, 7}, {"Y", 2, 0, 0}
    };
    DosDrive drive = {entries, 5};
    memcpy(bytes + ENV_BYTES + COM_ENTRY, image, sizeof image);
    ComResult result = com_run_with_drive(&memory, SEGMENT_SIZE, sizeof image, NULL, 0,
                                          pairs, NULL, &drive);
    assert(!result.error && !result.value);
    memcpy(bytes + ENV_BYTES + COM_ENTRY, image, sizeof image);
    result = com_run_with_drive(&memory, SEGMENT_SIZE, sizeof image, NULL, 0, pairs, NULL, &drive);
    assert(!result.error && !result.value);
    /* Validate before even touching the PSP. */
    entries[4].parent = 5;
    assert(com_run_with_drive(&memory, SEGMENT_SIZE, sizeof image, NULL, 0,
                              pairs, NULL, &drive).error);
    entries[4].parent = 3;
    assert(!dos_drive_valid(&drive));
    entries[4].parent = 2;
    strcpy(entries[4].name, "HI.TXT");
    assert(!dos_drive_valid(&drive));
    entries[4].attr = 8;
    assert(!dos_drive_valid(&drive));
    entries[4].attr = 0;
    memset(entries[4].name, 'X', 13);
    assert(!dos_drive_valid(&drive));
    const char *invalid[] = {"CON", "PRN.X", "LPT1.A", "COM9", "a", "ABC.", "A.B.C",
                             ".", "..", "A B", "ABCDEFGHI", "A.BBBB", "A/B", "A:B", "*.*"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        strcpy(entries[4].name, invalid[i]);
        assert(!dos_drive_valid(&drive));
    }
    assert(!dos_drive_valid(&(DosDrive){NULL, 1}));
    assert(!dos_drive_valid(&(DosDrive){entries, DOS_ENTRY_LIMIT + 1}));
    assert(dos_drive_valid(&(DosDrive){NULL, 0}));
    drive.count = 4;
    uint8_t ram[128] = {0};
    GuestMemory map = {.bytes = ram, sizeof ram, 0, sizeof ram};
    DosDta dta = {0, 85};
    Cpu cpu = {0};
    cpu.reg[AX] = 0x4e00;
    strcpy((char *)ram, "C:\\*.*");
    dos_search_validated(&cpu, &map, dta, &drive, 0);
    assert(!(cpu.flags & CPU_FLAG_CF) && ram[85 + 30] == 'Z' && ram[85 + 21] == 1);
    uint8_t saved[43];
    memcpy(saved, ram + 85, 43);
    const char *bad[] = {"D:\\*.*", "C:\\..\\*.*", "C:\\CON.TXT\\*.*", "C:\\Z\\*.*",
                         "C:\\\\*.*", "C:\\DIR/OTHER\\*.*", "C:\\*.TXT", "C:\\A:VOL\\*.*"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        strcpy((char *)ram, bad[i]);
        cpu.reg[AX] = 0x4e00;
        dos_search_validated(&cpu, &map, dta, &drive, 0);
        assert(cpu.reg[AX] == 3 && (cpu.flags & CPU_FLAG_CF) && !memcmp(saved, ram + 85, 43));
    }
    strcpy((char *)ram, "C:\\*.*");
    cpu.reg[AX] = 0x4e00;
    dos_search_validated(&cpu, &map, (DosDta){0, 86}, &drive, 0);
    assert(cpu.reg[AX] == 3 && !memcmp(saved, ram + 85, 43));
    cpu.reg[AX] = 0x4e00;
    cpu.reg[DX] = 127;
    ram[127] = 'C';
    dos_search_validated(&cpu, &map, dta, &drive, 0);
    assert(cpu.reg[AX] == 3 && !memcmp(saved, ram + 85, 42));
    for (unsigned i = 0; i < 43; ++i) {
        map.length = 85 + i;
        cpu.reg[AX] = 0x4f00;
        dos_search_validated(&cpu, &map, dta, &drive, 0);
        assert(cpu.reg[AX] == 3 && !memcmp(saved, ram + 85, 42));
    }
    map.length = sizeof ram;
    cpu.reg[AX] = 0x4e00;
    cpu.reg[DX] = 0;
    cpu.reg[CX] = 8;
    dos_search_validated(&cpu, &map, dta, &drive, 0);
    assert(cpu.reg[AX] == 18 && (cpu.flags & CPU_FLAG_CF) && !memcmp(saved, ram + 85, 42));
    ram[86] = 255;
    cpu.reg[AX] = 0x4f00;
    dos_search_validated(&cpu, &map, dta, &drive, 0);
    assert(cpu.reg[AX] == 18 && (cpu.flags & CPU_FLAG_CF));
}

static unsigned removable, enumerations;
static MappedDrives bindings;

static unsigned fixture_scan(const char *root, const char *path, HostListing *items)
{
    ++enumerations;
    if (!strcmp(root,"DF0:")) return 21;
    if (!strcmp(root,"DH0:")) {
        if (!strcmp(path, "DIR")) return 0;
        if (*path) return 3;
        unsigned rc = mapped_add(items,NULL,"two",1,0,0);
        assert(!rc);
        assert(!mapped_add(items,NULL,"Dir",1,0,0));
        if (removable) ++items->identity;
        return 0;
    }
    assert(!strcmp(root, "DH1:"));
    return 0;
}

static void drive_table(void)
{
    DriveSettings settings = {.current = 2, .count = 3};
    settings.root[0] = (const uint8_t *)"DF0:";
    settings.root[2] = (const uint8_t *)"DH0:";
    settings.root[3] = (const uint8_t *)"DH1:";
    settings.length[0] = settings.length[2] = settings.length[3] = 4;
    mapped_init(&bindings,&settings);
    bindings.scan = fixture_scan;
    GuestMemory ram = {.bytes=bytes, sizeof bytes, 0, sizeof bytes};
    Cpu c = {0};
    DosDta dta = {0,256};
    const char *fault = NULL;
    assert(mapped_service(&bindings,&c,&ram,dta,0x19,&fault));
    assert(c.reg[AX] == 2 && !enumerations);
    c.reg[DX] = 0;
    assert(mapped_service(&bindings,&c,&ram,dta,0x0e,&fault));
    assert(c.reg[AX] == 4 && bindings.current == 2 && enumerations == 1);
    c.reg[AX] = 0x4e00;
    c.reg[CX] = 16;
    c.reg[DX] = 4;
    memcpy(bytes+4,"*.*",4);
    assert(mapped_service(&bindings,&c,&ram,dta,0x4e,&fault));
    assert(!c.reg[AX] && !strcmp((char *)bytes+286, "DIR"));
    memcpy(bytes+4,"dir",4);
    assert(mapped_service(&bindings,&c,&ram,dta,0x3b,&fault));
    assert(!strcmp(bindings.cwd[2],"DIR"));
    c.reg[DX] = 3;
    assert(mapped_service(&bindings,&c,&ram,dta,0x0e,&fault) && bindings.current == 3);
    memcpy(bytes+316,bytes+256,43);
    assert(mapped_service(&bindings,&c,&ram,dta,0x4f,&fault));
    assert(!strcmp((char *)bytes+286,"TWO") && !c.reg[AX]);
    assert(mapped_service(&bindings,&c,&ram,dta,0x4f,&fault) && c.reg[AX] == 18);
    memcpy(bytes+256, bytes+316, 43);
    assert(mapped_service(&bindings,&c,&ram,dta,0x4f,&fault));
    assert(!c.reg[AX] && !strcmp((char *)bytes+286,"TWO"));
    c.reg[DX] = 3;
    c.reg[SI] = 128;
    assert(mapped_service(&bindings,&c,&ram,dta,0x47,&fault));
    assert(!fault && !strcmp((char *)bytes+128,"DIR"));
    c.reg[DX] = 2;
    assert(mapped_service(&bindings,&c,&ram,dta,0x47,&fault) && c.reg[AX] == 15);
    memset(bytes+256,0xff,43);
    assert(mapped_service(&bindings,&c,&ram,dta,0x4f,&fault) && c.reg[AX] == 18);
    memcpy(bytes+4,"C:\\*.*",7);
    c.reg[AX] = 0x4e00;
    c.reg[DX] = 4;
    assert(mapped_service(&bindings,&c,&ram,dta,0x4e,&fault) && !c.reg[AX]);
    removable = 1;
    assert(mapped_service(&bindings,&c,&ram,dta,0x4f,&fault) && c.reg[AX] == 21);
    memcpy(bytes+4,"D:\\..",6);
    assert(mapped_service(&bindings,&c,&ram,dta,0x3b,&fault) && c.reg[AX] == 3);
    assert(!bindings.cwd[3][0]);
}

int main(void)
{
    drive_table();
    startup(65536, 4096, 0x1200);
    startup(65552, 4097, 0x1201); /* one extra paragraph, nonzero low byte */
    startup(66560, 4160, 0x1240);
    startup(253952, 15872, 0x4000);
    startup(647168, 40448, 0xa000);
    expanded_run();
    beyond_com_window();
    switched_stack();
    maximum_image_and_tail(65536, 16 + 65536, 0x1200); /* no mapped suffix */
    maximum_image_and_tail(253952, sizeof bytes, 0x4000);
    invalid_arenas();
    mz_startup();
    bounded_mz_grant();
    large_mz_startup();
    mz_file_boundary();
    invalid_startup();
    missing_cpu();
    check_output(NULL, 0);
    drive_queries();
    version_query();
    tick_query();
    resize_service(65536, 0x1000);
    resize_service(66560, 0x1040);
    resize_service(253952, 0x3e00);
    resize_service(647168, 0x9e00);
    allocation_service();
    full_partition();
    DosVector *pairs = malloc(DOS_VECTOR_COUNT * sizeof *pairs);
    assert(pairs);
    vector_services(pairs);
    vector_runs(pairs);
    installed_interrupts(pairs);
    execution_breaks(pairs);
    dta_query(pairs);
    empty_search(pairs);
    catalog_media(pairs);
    drive_search(pairs);
    error_query(pairs);
    append_query(pairs);
    ifs_installation(pairs);
    message_queries(pairs);
    version_runs(pairs);
    mapped_directory(pairs);
    dbcs_query(pairs);
    collation_query(pairs);
    interrupts_after_cli(pairs);
    tick_runs(pairs);
    tick_vector(pairs);
    tick_faults(pairs);
    /* Each launch starts fully owned and returns the same first allocation. */
    static const uint8_t allocate[] = {
        0xbb, 1, 0, 0xb4, 0x48, 0xcd, 0x21, 0x72, 1, 0xf4,
        0xbb, 0x80, 0, 0xb4, 0x4a, 0xcd, 0x21, 0x73, 1, 0xf4,
        0xbb, 2, 0, 0xb4, 0x48, 0xcd, 0x21, 0x73, 1, 0xf4,
        0x3d, 0x80, 2, 0x74, 1, 0xf4, 0xcd, 0x20
    };
    for (unsigned run = 0; run < 2; ++run) {
        ComResult allocation = readonly_run(pairs, allocate, sizeof allocate);
        assert(!allocation.error && !allocation.value);
    }
    resize_runs(pairs);
    resize_budget(pairs);
    interrupt_budget(pairs, 0x48, 0x48, 0x21);
    stream_info(pairs);
    handle_changes();
    handle_aliases();
    handle_reset(pairs);
    read_runs(pairs);
    reread_budget(pairs);
    interrupt_budget(pairs, 0x4e, 0x4f, 0x21);
    interrupt_budget(pairs, 0x4f, 0x4e, 0x21);
    interrupt_budget(pairs, 0x1a, 0x2f, 0x21);
    interrupt_budget(pairs, 0x19, 0x47, 0x21);
    interrupt_budget(pairs, 0x30, 0x00, 0x1a);
    interrupt_budget(pairs, 0x35, 0x30, 0x21);
    interrupt_budget(pairs, 0x25, 0x35, 0x21);
    interrupt_budget(pairs, 0x35, 0x25, 0x21);
    fresh_vector(pairs, 0);
    free(pairs);
    dollar_strings();
    relative_input_positions();
    counted_reads();
    read_limit();
    counted_writes();
    offset_limit();
    console_results();
    return 0;
}
