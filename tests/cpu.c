#include "com.h"
#include "cpu.h"
#include <assert.h>
#include <string.h>

static uint8_t segment[SEGMENT_SIZE];
static uint8_t wide[SEGMENT_SIZE + 3];

static GuestMemory full = {.bytes = segment, sizeof segment, 0, sizeof segment};
static GuestMemory com_map = {.bytes = segment, sizeof segment, 0x10000, sizeof segment};
static GuestMemory wide_map = {.bytes = wide, sizeof wide, 0x10000, sizeof wide};

/* Short mappings exercise real truncation and unmapped targets, not EOF. */
static GuestMemory limited(GuestMemory memory, size_t length)
{
    memory.length = length;
    return memory;
}

static CpuStop step(Cpu *cpu, GuestMemory memory)
{
    size_t budget = 1;
    uint8_t value;
    return cpu_run(cpu, &memory, &budget, &value);
}

static void hardware_vectors(void)
{
    static const struct Vector {
        uint8_t code[4], length;
        uint16_t reg[8], flags;
        unsigned dest;
        uint16_t result, final_flags, stack_word;
    } vectors[] = {
#include "8088.inc"
    };
    size_t i;
    for (i = 0; i < sizeof vectors / sizeof vectors[0]; ++i) {
        const struct Vector *v = &vectors[i];
        Cpu cpu = {0};
        unsigned r;
        /* TEST leaves AF undefined. All other selected flags are defined or preserved. */
        unsigned ignored = v->code[0] == 0xa9 ? CPU_FLAG_AF : 0;
        memcpy(segment + COM_ENTRY, v->code, v->length);
        memcpy(cpu.reg, v->reg, sizeof cpu.reg);
        cpu.ip = COM_ENTRY;
        cpu.flags = v->flags;
        assert(step(&cpu, full) == CPU_BUDGET);
        assert(cpu.ip == COM_ENTRY + v->length);
        for (r = 0; r < 8; ++r)
            assert(cpu.reg[r] == (r == v->dest ? v->result : v->reg[r]));
        assert(((cpu.flags ^ v->final_flags) & ~ignored) == 0);
        if (v->code[0] == 0x54) {
            uint16_t word;
            assert(guest_read16(&full, cpu.ss, cpu.reg[SP], &word));
            assert(word == v->stack_word);
        }
    }
}

static void arithmetic_edges(void)
{
    /* Each row also exercises INC/DEC with both incoming CF values. */
    static const struct {
        uint8_t opcode;
        uint16_t ax, result, flags;
    } cases[] = {
        {0x04, 0x5aff, 0x5a00, 0x055}, /* carry, AF, zero, even parity */
        {0x04, 0x5a7f, 0x5a80, 0x890}, /* signed overflow */
        {0x04, 0x5a0f, 0x5a10, 0x010},
        {0x05, 0xffff, 0x0000, 0x055},
        {0x05, 0x7fff, 0x8000, 0x894},
        {0x05, 0x00ff, 0x0100, 0x014}, /* parity only sees the low byte */
        {0x2c, 0x5a00, 0x5aff, 0x095}, /* borrow */
        {0x2c, 0x5a80, 0x5a7f, 0x810},
        {0x2c, 0x5a01, 0x5a00, 0x044},
        {0x2d, 0x0000, 0xffff, 0x095},
        {0x2d, 0x8000, 0x7fff, 0x814},
        {0x2d, 0x0001, 0x0000, 0x044},
        {0x2d, 0x0100, 0x00ff, 0x014}
    };
    size_t i;
    uint8_t *code = segment + COM_ENTRY;
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = {0};
        int word = cases[i].opcode & 1;
        int subtract = cases[i].opcode >= 0x2c;
        unsigned cf;
        code[0] = cases[i].opcode;
        code[1] = 1;
        code[2] = 0;
        cpu.reg[AX] = cases[i].ax;
        cpu.flags = 0x0ed7; /* DF, IF, reserved bit 1 and all arithmetic flags */
        cpu.ip = COM_ENTRY;
        assert(step(&cpu, limited(full, COM_ENTRY + 2 + word)) == CPU_BUDGET);
        assert(cpu.reg[AX] == cases[i].result);
        assert(cpu.flags == (0x602 | cases[i].flags));
        if (subtract) {
            code[0] = word ? 0x3d : 0x3c; /* CMP must not store the difference */
            cpu.ip = COM_ENTRY;
            cpu.reg[AX] = cases[i].ax;
            cpu.flags = 0x202;
            assert(step(&cpu, limited(full, COM_ENTRY + 2 + word)) == CPU_BUDGET);
            assert(cpu.reg[AX] == cases[i].ax);
            assert(cpu.flags == (0x202 | cases[i].flags));
        }
        code[0] = word ? (subtract ? 0x48 : 0x40) : 0xfe;
        code[1] = subtract ? 0xc8 : 0xc0;
        for (cf = 0; cf <= 1; ++cf) {
            cpu.ip = COM_ENTRY;
            cpu.reg[AX] = cases[i].ax;
            cpu.flags = 0x202 | cf;
            assert(step(&cpu, limited(full, COM_ENTRY + (word ? 1 : 2))) == CPU_BUDGET);
            assert(cpu.reg[AX] == cases[i].result);
            assert(cpu.flags == (0x202 | (cases[i].flags & ~CPU_FLAG_CF) | cf));
        }
    }
}

static void modrm_cases(void)
{
    /* mod 00 (including direct), disp8 -128, disp16 -3, register. */
    static const uint16_t offsets[4][8] = {
        {0x0001, 0x0014, 0x0311, 0x0324, 0x0011, 0x0024, 0xfffd, 0xfff0},
        {0xff81, 0xff94, 0x0291, 0x02a4, 0xff91, 0xffa4, 0x0280, 0xff70},
        {0xfffe, 0x0011, 0x030e, 0x0321, 0x000e, 0x0021, 0x02fd, 0xffed},
        {0}
    };
    static const unsigned ss_mask[] = {0x0c, 0x4c, 0x4c, 0};
    Cpu cpu = {0};
    unsigned byte;
    cpu.reg[BX] = 0xfff0;
    cpu.reg[BP] = 0x0300;
    cpu.reg[SI] = 0x0011;
    cpu.reg[DI] = 0x0024;
    for (byte = 0; byte < 256; ++byte) {
        unsigned mod = byte >> 6, rm = byte & 7;
        unsigned size = mod == 2 || (mod == 0 && rm == 6) ? 3 : mod == 1 ? 2 : 1;
        GuestMemory memory = limited(full, COM_ENTRY);
        CpuModRm operand;
        uint16_t ip;
        segment[COM_ENTRY] = byte;
        segment[COM_ENTRY + 1] = mod == 1 ? 0x80 : 0xfd;
        segment[COM_ENTRY + 2] = 0xff;
        for (; memory.length < COM_ENTRY + size; ++memory.length) {
            ip = COM_ENTRY;
            assert(cpu_decode_modrm(&cpu, &memory, &ip, &operand) == CPU_FETCH);
        }
        ip = COM_ENTRY;
        assert(cpu_decode_modrm(&cpu, &memory, &ip, &operand) == CPU_OK);
        assert(ip == memory.length);
        assert(operand.reg == ((byte >> 3) & 7) && operand.rm == rm);
        assert(operand.is_memory == (mod != 3));
        assert(operand.uses_ss == ((ss_mask[mod] >> rm) & 1));
        if (operand.is_memory)
            assert(operand.offset == offsets[mod][rm]);
    }
}

static void branch_cases(void)
{
    /* Bits 0..7 say which of JO, JB, JE, JBE, JS, JP, JL, JLE should jump. */
    static const struct { uint16_t flags; uint8_t taken; } cases[] = {
        {0, 0}, {CPU_FLAG_CF, 0x0a}, {CPU_FLAG_ZF, 0x8c},
        {CPU_FLAG_SF, 0xd0}, {CPU_FLAG_OF, 0xc1}, {CPU_FLAG_PF, 0x20},
        {CPU_FLAG_OF | CPU_FLAG_SF, 0x11}, {0x08d5, 0xbf}
    };
    Cpu cpu = {0};
    size_t i;
    unsigned cc;
    for (cc = 0; cc < 16; ++cc) {
        segment[COM_ENTRY + 2] = 0x70 + cc;
        for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            int take = ((cases[i].taken >> (cc / 2)) & 1) ^ (cc & 1);
            segment[COM_ENTRY + 3] = i & 1 ? 1 : 0xfc;
            cpu.ip = COM_ENTRY + 2;
            cpu.flags = cases[i].flags;
            assert(step(&cpu, limited(full, COM_ENTRY + 6)) == CPU_BUDGET);
            assert(cpu.ip == COM_ENTRY + (take ? (i & 1 ? 5 : 0) : 4));
            assert(cpu.flags == cases[i].flags);
        }
    }
    /* Only taken branches need a mapped target. */
    segment[COM_ENTRY] = 0x74;
    segment[COM_ENTRY + 1] = 0x7f;
    cpu.ip = COM_ENTRY;
    cpu.flags = 0;
    assert(step(&cpu, limited(full, COM_ENTRY + 2)) == CPU_BUDGET && cpu.ip == COM_ENTRY + 2);
    cpu.ip = COM_ENTRY;
    cpu.flags = CPU_FLAG_ZF;
    assert(step(&cpu, limited(full, COM_ENTRY + 2)) == CPU_FETCH && cpu.ip == COM_ENTRY);
    assert(step(&cpu, full) == CPU_BUDGET && cpu.ip == 0x181);
    /* Relative IP wraps into both the PSP stub and the rest of the PSP. */
    segment[0xfffc] = 0xeb;
    segment[0xfffd] = 2;
    cpu.ip = 0xfffc;
    assert(step(&cpu, limited(full, 0xfffe)) == CPU_BUDGET && cpu.ip == 0);
    segment[0xfffd] = 4;
    cpu.ip = 0xfffc;
    assert(step(&cpu, full) == CPU_BUDGET && cpu.ip == 2);
    segment[2] = 0x40; /* INC AX */
    assert(step(&cpu, full) == CPU_BUDGET && cpu.ip == 3 && cpu.reg[AX] == 1);
}

static void loop_cases(void)
{
    static const struct { uint8_t op, zf; uint16_t cx, final_cx, ip; } cases[] = {
        {0xe0, 0, 2, 1, COM_ENTRY}, {0xe0, 1, 2, 1, COM_ENTRY + 2},
        {0xe1, 0, 2, 1, COM_ENTRY + 2}, {0xe1, 1, 2, 1, COM_ENTRY},
        {0xe2, 1, 0, 0xffff, COM_ENTRY}, {0xe2, 0, 1, 0, COM_ENTRY + 2},
        {0xe3, 0, 0, 0, COM_ENTRY}, {0xe3, 1, 1, 1, COM_ENTRY + 2}
    };
    size_t i;
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = {0};
        segment[COM_ENTRY] = cases[i].op;
        segment[COM_ENTRY + 1] = 0xfe;
        cpu.ip = COM_ENTRY;
        cpu.flags = cases[i].zf ? CPU_FLAG_ZF : 0;
        cpu.reg[CX] = cases[i].cx;
        assert(step(&cpu, limited(full, COM_ENTRY + 2)) == CPU_BUDGET);
        assert(cpu.ip == cases[i].ip && cpu.reg[CX] == cases[i].final_cx);
        assert(cpu.flags == (cases[i].zf ? CPU_FLAG_ZF : 0));
        if (cases[i].ip == COM_ENTRY) {
            segment[COM_ENTRY + 1] = 0;
            cpu.reg[CX] = cases[i].cx;
            assert(step(&cpu, limited(full, COM_ENTRY + 2)) == CPU_FETCH);
            assert(cpu.ip == COM_ENTRY && cpu.reg[CX] == cases[i].cx);
            assert(step(&cpu, full) == CPU_BUDGET);
            assert(cpu.ip == COM_ENTRY + 2 && cpu.reg[CX] == cases[i].final_cx);
        }
    }
}

static const Cpu copy_cpu = {
    {1, 0, 3, 4, 0xfffe, 6, 0x301, 0x401},
    0x1000, 0x1000, 0x1000, 0x1000, COM_ENTRY, 0x0ad7
};

static void check_cpu(const Cpu *cpu, const Cpu *expected)
{
    assert(memcmp(cpu->reg, expected->reg, sizeof cpu->reg) == 0);
    assert(cpu->cs == expected->cs && cpu->ds == expected->ds);
    assert(cpu->es == expected->es && cpu->ss == expected->ss);
    assert(cpu->ip == expected->ip && cpu->flags == expected->flags);
}

static const Cpu split_cpu = {
    {0x1234, 2, 3, 4, 0x303, 0x301, 0x301, 0x301},
    0x1000, 0x1100, 0x1200, 0x1300, 0x100, 0x0ad7
};

static void code_window(void)
{
    /* Only CS:0100..0107 is mapped. Jump over HLT to MOV and INT. */
    uint8_t code[] = {0xeb, 1, 0xf4, 0xb8, 0x34, 0x56, 0xcd, 0x21, 0xaa};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, 8};
    Cpu cpu = split_cpu, expected = cpu;
    size_t budget = 3;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT);
    assert(!budget && value == 0x21 && code[8] == 0xaa);
    expected.reg[AX] = 0x5634;
    expected.ip = 0x108;
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    budget = 0;
    map.base = 0xfffff;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);

    /* MOV AX,imm16: both immediate bytes are mapped, but the word would
     * cross the CS offset limit. Neither a wrap nor continuation is valid. */
    memcpy(wide + 0xfffe, "\xb8\x12\x34", 3);
    cpu.ip = expected.ip = 0xfffe;
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);

    /* MOV [CS:0301],DX with the displacement starting at FFFFh. */
    memcpy(wide + 0xfffc, "\x2e\x89\x16\x01\x03", 5);
    cpu.ip = expected.ip = 0xfffc;
    assert(step(&cpu, wide_map) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(!wide[0x301] && !wide[0x302]);

    /* NEG word [0301]: reject the straddling disp16 before the memory form. */
    memcpy(wide + 0xfffd, "\xf7\x1e\x01\x03", 4);
    cpu.ip = expected.ip = 0xfffd;
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "\xf7\x1e\x01\x03", 4));

    /* Even with CL=0, SHR word [0301],CL needs a complete disp16. */
    memcpy(wide + 0xfffd, "\xd3\x2e\x01\x03", 4);
    cpu.reg[CX] = expected.reg[CX] = 0x1200;
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "\xd3\x2e\x01\x03", 4));

    /* Both linear bytes exist, but a store at CS:FFFF must not wrap or spill. */
    memcpy(wide + COM_ENTRY, "\x2e\x89\x06\xff\xff", 5);
    cpu.ip = expected.ip = COM_ENTRY;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(wide[0xffff] == 1 && wide[0x10000] == 3 && !wide[0]);

    /* MOV DS,[FFFF]: a mapped linear continuation cannot complete the word. */
    cpu.ds = expected.ds = cpu.cs;
    memcpy(wide + COM_ENTRY, "\x8e\x1e\xff\xff", 4);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);

    /* SS:FFFF cannot start a stack word even with both linear bytes mapped. */
    cpu.ss = expected.ss = cpu.cs;
    for (unsigned op = 0x1e; op <= 0x1f; ++op) {
        wide[COM_ENTRY] = op;
        cpu.reg[SP] = expected.reg[SP] = op == 0x1e ? 1 : 0xffff;
        assert(step(&cpu, wide_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        assert(wide[0xffff] == 1 && wide[0x10000] == 3 && !wide[0]);
    }

    /* Direct AX moves: neither the encoded offset nor the data word may
     * straddle FFFFh, even when the next linear byte is mapped. */
    for (unsigned op = 0xa1; op <= 0xa3; op += 2) {
        cpu.ip = expected.ip = 0xfffe;
        wide[0xfffe] = op;
        wide[0xffff] = 1;
        wide[0x10000] = 3;
        assert(step(&cpu, wide_map) == CPU_FETCH);
        check_cpu(&cpu, &expected);
        assert(!wide[0x301] && !wide[0x302]);

        cpu.ip = expected.ip = COM_ENTRY;
        wide[COM_ENTRY] = op;
        wide[COM_ENTRY + 1] = wide[COM_ENTRY + 2] = 0xff;
        assert(step(&cpu, wide_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        assert(wide[0xffff] == 1 && wide[0x10000] == 3 && !wide[0]);
    }
}

static void expect_pointer(Cpu *expected, uint8_t op, unsigned reg, uint16_t offset, uint16_t seg)
{
    expected->reg[reg] = offset;
    if (op == 0xc4)
        expected->es = seg;
    else
        expected->ds = seg;
}

static void pointer_window(uint8_t op)
{
    /* LES/LDS AX,[0301]: disp16 cannot start at FFFFh, but ModR/M can. */
    Cpu cpu = copy_cpu, expected = cpu;
    uint8_t value;
    size_t budget = 1;
    memcpy(wide + 0x301, "\x78\x56\x34\x12", 4);
    wide[0xfffd] = op;
    memcpy(wide + 0xfffe, "\x06\x01\x03", 3);
    cpu.ip = expected.ip = 0xfffd;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    assert(wide[0xfffd] == op && !memcmp(wide + 0xfffe, "\x06\x01\x03", 3));
    wide[0xfffe] = op;
    wide[0xffff] = 6;
    memcpy(wide, "\x01\x03", 2);
    cpu.ip = 0xfffe;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 2;
    expect_pointer(&expected, op, AX, 0x5678, 0x1234);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x301, "\x78\x56\x34\x12", 4));

    /* LES/LDS BX,[BX]: both the linear continuation and offset zero are mapped. */
    wide[COM_ENTRY] = op;
    wide[COM_ENTRY + 1] = 0x1f;
    memcpy(wide + 0xfffc, "\xff\xff\xff\xffxyz", 7);
    for (unsigned start = 0xfffc; start <= 0xffff; ++start) {
        cpu = copy_cpu;
        cpu.reg[BX] = start;
        expected = cpu;
        budget = 1;
        CpuStop stop = cpu_run(&cpu, &wide_map, &budget, &value);
        assert(!budget);
        if (start == 0xfffc) {
            assert(stop == CPU_BUDGET);
            expected.ip += 2;
            expect_pointer(&expected, op, BX, 0xffff, 0xffff);
        } else {
            assert(stop == CPU_MEMORY);
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + 0xfffc, "\xff\xff\xff\xffxyz", 7));
        assert(!memcmp(wide, "\x01\x03", 2));
    }
}

/* Backing starts at CS:0100, so offset 0301 is at index 0201 in CS,
 * 1201 in DS, 2201 in ES and 3201 in SS. */
static GuestMemory split_map(void)
{
    memcpy(segment + 0x0200, "[Cc]", 4);
    memcpy(segment + 0x1200, "[Dd]", 4);
    memcpy(segment + 0x2200, "[Ee]", 4);
    memcpy(segment + 0x3200, "[Ss]", 4);
    return (GuestMemory){.bytes = segment, sizeof segment, 0x10100, 0x3203};
}

static void check_windows(const char *ds, const char *es, const char *ss)
{
    assert(!memcmp(segment + 0x0200, "[Cc]", 4));
    assert(!memcmp(segment + 0x1200, ds, 4));
    assert(!memcmp(segment + 0x2200, es, 4));
    assert(!memcmp(segment + 0x3200, ss, 4));
}

static void split_operands(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    size_t budget = 4;
    uint8_t value;
    /* MOV ES,[CS:0301] reads the odd CS word, then DS applies again. */
    memcpy(segment, "\x2e\x8e\x06\x01\x03\x8b\x06\x01\x03", 9);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 9;
    expected.es = 0x6343;
    expected.reg[AX] = 0x6444;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    cpu = expected = split_cpu;
    budget = 4;
    /* POP [CS:0301] still takes its source from SS:SP. */
    cpu.reg[SP] = expected.reg[SP] = 0x301;
    memcpy(segment, "\x2e\x8f\x06\x01\x03", 5);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.reg[SP] += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x200, "[Ss]", 4));
    map = split_map();
    cpu = expected = split_cpu;
    budget = 4;
    /* MOV [CS:0301],DS stores the segment value itself. */
    memcpy(segment, "\x2e\x8c\x1e\x01\x03", 5);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x200, "[\x00\x11]", 4));
    map = split_map();
    cpu = expected = split_cpu;
    budget = 4;
    /* MOV DS,[CS:0301] may load an unmapped segment value. */
    memcpy(segment, "\x2e\x8e\x1e\x01\x03", 5);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.ds = 0x6343;
    check_cpu(&cpu, &expected);

    cpu = expected = split_cpu;
    budget = 4;
    /* JMP [CS:0301] uses the CS word as a near target. */
    memcpy(segment, "\x2e\xff\x26\x01\x03", 5);
    segment[0x201] = 0x07;
    segment[0x202] = 0x01;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x107;
    check_cpu(&cpu, &expected);
    map = split_map();
    cpu = expected = split_cpu;
    budget = 4;
    /* Swap odd words via MOV AX,[0301]; MOV DX,[BP]; MOV [0301],DX; MOV [BP],AX. */
    memcpy(segment, "\x8b\x06\x01\x03\x8b\x56\x00\x89\x16\x01\x03\x89\x46\x00", 14);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 14;
    expected.reg[AX] = 0x6444;
    expected.reg[DX] = 0x7353;
    check_cpu(&cpu, &expected);
    check_windows("[Ss]", "[Ee]", "[Dd]");

    /* BP+SI wraps to 0301, BP+DI to 0302. Read BL, then store it. */
    cpu = split_cpu;
    cpu.reg[BP] = 0xfffe;
    cpu.reg[SI] = 0x303;
    cpu.reg[DI] = 0x304;
    expected = cpu;
    memcpy(segment, "\x8a\x1a\x88\x1b", 4);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.reg[BX] = 'D';
    check_cpu(&cpu, &expected);
    check_windows("[Ss]", "[Ee]", "[DD]");

    cpu = expected = split_cpu;
    memcpy(segment, "\x8d\x46\x01", 3); /* LEA AX,[BP+1] with SS unmapped */
    assert(step(&cpu, limited(map, 3)) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0x302;
    check_cpu(&cpu, &expected);
}

static void ss_div_word(void)
{
    static const struct {
        uint16_t high, low, divisor, quotient, remainder;
        CpuStop stop;
    } cases[] = {
        {0, 1, 10, 0, 1, CPU_BUDGET},
        {1, 5, 3, 0x5557, 0, CPU_BUDGET},
        {9, 0xffff, 10, 0xffff, 9, CPU_BUDGET},
        {0xfffe, 0xffff, 0xffff, 0xffff, 0xfffe, CPU_BUDGET},
        {0, 1, 0, 0, 0, CPU_DIVIDE_ERROR},
        {10, 0, 10, 0, 0, CPU_DIVIDE_ERROR},
        {0xffff, 5, 3, 0, 0, CPU_DIVIDE_ERROR}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[AX] = cases[i].low;
        cpu.reg[DX] = cases[i].high;
        cpu.reg[BX] = 0x301;
        cpu.flags = i & 1 ? 0x0202 : 0x0fd7;
        Cpu expected = cpu;
        memcpy(segment, "\x36\xf7\x37", 3);
        assert(guest_write16(&map, cpu.ss, 0x301, cases[i].divisor));
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop && !budget);
        if (cases[i].stop == CPU_BUDGET) {
            expected.ip += 3;
            expected.reg[AX] = cases[i].quotient;
            expected.reg[DX] = cases[i].remainder;
        }
        check_cpu(&cpu, &expected);
        uint16_t word;
        assert(guest_read16(&map, cpu.ss, 0x301, &word) && word == cases[i].divisor);
        assert(segment[0x3200] == '[' && segment[0x3203] == ']');
        assert(!memcmp(segment + 0x1200, "[Dd]", 4));
        assert(!memcmp(segment + 0x2200, "[Ee]", 4));
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[DX] = 0;
    cpu.reg[AX] = 31;
    Cpu expected = cpu;
    memcpy(segment, "\x36\xf7\x76\0", 4);
    assert(guest_write16(&map, cpu.ss, cpu.reg[BP], 10));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[AX] = 3;
    expected.reg[DX] = 1;
    check_cpu(&cpu, &expected);

    cpu = copy_cpu;
    cpu.reg[DX] = 0;
    cpu.reg[AX] = 35;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x36\xf7\x36\xfe\xff\x36\xf7\x36\xff\xff", 10);
    memcpy(wide + 0xfffe, "\x0a\0!", 3);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 5;
    expected.reg[AX] = 3;
    expected.reg[DX] = 5;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x0a\0!", 3));
}

static void div_word(void)
{
    static const struct {
        uint8_t modrm;
        uint16_t dx, ax, bx, quotient, remainder;
        CpuStop stop;
    } cases[] = {
        {0xfb, 0, 42, 2, 21, 0, CPU_BUDGET}, /* IDIV BX */
        {0xfb, 0, 17, 5, 3, 2, CPU_BUDGET},
        {0xfb, 0, 17, 0xfffb, 0xfffd, 2, CPU_BUDGET},
        {0xfb, 0xffff, 0xffef, 5, 0xfffd, 0xfffe, CPU_BUDGET},
        {0xfb, 0xffff, 0xffef, 0xfffb, 3, 0xfffe, CPU_BUDGET},
        {0xfb, 0xffff, 0xffff, 0x8000, 0, 0xffff, CPU_BUDGET},
        {0xfb, 0, 0x7fff, 1, 0x7fff, 0, CPU_BUDGET},
        {0xfb, 0xffff, 0x8000, 1, 0x8000, 0, CPU_BUDGET},
        {0xfb, 0, 0x8000, 0xffff, 0x8000, 0, CPU_BUDGET},
        {0xfb, 0x4000, 0, 0x8000, 0x8000, 0, CPU_BUDGET},
        {0xfb, 0, 0x8000, 1, 0, 0, CPU_DIVIDE_ERROR},
        {0xfb, 0xffff, 0x7fff, 1, 0, 0, CPU_DIVIDE_ERROR},
        {0xfb, 0x8000, 0, 0xffff, 0, 0, CPU_DIVIDE_ERROR},
        {0xfb, 0x8000, 0, 0x8000, 0, 0, CPU_DIVIDE_ERROR},
        {0xfb, 0, 42, 0, 0, 0, CPU_DIVIDE_ERROR},
        {0xf8, 0xffff, 0xffef, 0, 1, 0, CPU_BUDGET}, /* IDIV AX */
        {0xf8, 0, 0, 0, 0, 0, CPU_DIVIDE_ERROR},
        {0xfa, 0xffff, 0xffef, 0, 17, 0, CPU_BUDGET}, /* IDIV DX */
        {0xfa, 0, 42, 0, 0, 0, CPU_DIVIDE_ERROR},
        {0xfa, 1, 42, 0, 0, 0, CPU_DIVIDE_ERROR},
        {0xf3, 0, 2, 10, 0, 2, CPU_BUDGET}, /* DIV BX */
        {0xf3, 0xfffe, 0xffff, 0xffff, 0xffff, 0xfffe, CPU_BUDGET},
        {0xf3, 1, 5, 3, 0x5557, 0, CPU_BUDGET},
        {0xf0, 1, 10, 0, 6554, 6, CPU_BUDGET}, /* DIV AX */
        {0xf2, 1, 0, 0, 0, 0, CPU_DIVIDE_ERROR}, /* DIV DX always overflows or divides by zero */
        {0xf3, 0, 7, 0, 0, 0, CPU_DIVIDE_ERROR},
        {0xf3, 3, 0, 3, 0, 0, CPU_DIVIDE_ERROR},
        {0xf3, 0xffff, 1, 2, 0, 0, CPU_DIVIDE_ERROR}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[DX] = cases[i].dx;
        cpu.reg[AX] = cases[i].ax;
        cpu.reg[BX] = cases[i].bx;
        cpu.flags = i & 1 ? 0x0ad7 : 0x0246;
        Cpu expected = cpu;
        segment[0] = 0xf7;
        segment[1] = cases[i].modrm;
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop && !budget);
        if (cases[i].stop == CPU_BUDGET) {
            expected.ip += 2;
            expected.reg[AX] = cases[i].quotient;
            expected.reg[DX] = cases[i].remainder;
        }
        check_cpu(&cpu, &expected);
        assert(segment[0] == 0xf7 && segment[1] == cases[i].modrm);
    }

    /* Distinct DS and SS sources at the same odd offset. */
    for (unsigned form = 0; form < 4; ++form) {
        unsigned bp = form & 1;
        unsigned signed_division = form >> 1;
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[DX] = 1;
        cpu.reg[AX] = 1;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\xf7\x76\x00" : "\xf7\x36\x01\x03", 4);
        if (signed_division) {
            segment[1] |= 8;
            cpu.reg[DX] = expected.reg[DX] = 0xffff;
            cpu.reg[AX] = expected.reg[AX] = 0xffef; /* -17 */
        }
        memcpy(segment + 0x1201, "\x02\x00", 2);
        memcpy(segment + 0x3201, "\x04\x00", 2);
        size_t length = bp ? 3 : 4;
        uint8_t value;
        for (size_t n = 1; n < length; ++n) {
            map.length = n;
            size_t budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
            check_cpu(&cpu, &expected);
        }
        size_t source = bp ? 0x3201 : 0x1201;
        map.length = source + 1;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        map.length++;
        segment[source] = 0;
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_DIVIDE_ERROR && !budget);
        check_cpu(&cpu, &expected);
        segment[source] = bp ? 4 : 2;
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += length;
        if (signed_division) {
            expected.reg[AX] = bp ? 0xfffc : 0xfff8;
            expected.reg[DX] = 0xffff;
        } else {
            expected.reg[AX] = bp ? 0x4000 : 0x8000;
            expected.reg[DX] = 1;
        }
        check_cpu(&cpu, &expected);
        check_windows("[\x02\x00]", "[Ee]", "[\x04\x00]");
    }
}

static void idiv_word_bounds(void)
{
    Cpu cpu = copy_cpu;
    cpu.reg[DX] = 0;
    cpu.reg[AX] = 42;
    cpu.reg[BX] = 0xfffe;
    memcpy(wide + COM_ENTRY, "\xf7\x3f\xf7\x7f\x01", 5);
    memcpy(wide + 0xfffd, "[\xfe\xff]", 4);
    wide[0] = '!';
    Cpu expected = cpu;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.reg[AX] = 0xffeb;
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xfe\xff]", 4) && wide[0] == '!');

    cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[DX] = 0x8000;
    cpu.reg[AX] = 0;
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    segment[0xffff] = 0xf7;
    segment[0] = 0xfb;
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    assert(step(&cpu, last) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_DIVIDE_ERROR);
    check_cpu(&cpu, &expected);
    cpu.reg[DX] = 0;
    cpu.reg[AX] = 42;
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[AX] = 0xffd6;
    check_cpu(&cpu, &expected);
}

static void imul_word(void)
{
    static const struct {
        uint16_t ax, factor, high, low;
        int overflow;
    } cases[] = {
        {0, 10, 0, 0, 0},
        {10, 0, 0, 0, 0},
        {0x8000, 1, 0xffff, 0x8000, 0},
        {0x8000, 0xffff, 0, 0x8000, 1},
        {0x8000, 0x8000, 0x4000, 0, 1},
        {0x7fff, 1, 0, 0x7fff, 0},
        {0xffff, 0xffff, 0, 1, 0},
        {0xffff, 0x7fff, 0xffff, 0x8001, 0},
        {0x7fff, 2, 0, 0xfffe, 1},
        {0x4001, 0xfffe, 0xffff, 0x7ffe, 1},
        {0x0100, 0xff00, 0xffff, 0, 1},
        {0x7fff, 0x7fff, 0x3fff, 1, 1}
    };
    for (unsigned reg = 0; reg < 8; ++reg) {
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            if (reg == AX && cases[i].factor != cases[i].ax)
                continue;
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[AX] = cases[i].ax;
            cpu.reg[DX] = 0xaaaa;
            cpu.reg[reg] = cases[i].factor;
            cpu.flags = i & 1 ? 0xffff : 0x0246;
            Cpu expected = cpu;
            segment[0] = 0xf7;
            segment[1] = 0xe8 + reg;
            size_t budget = 0;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 2;
            expected.reg[AX] = cases[i].low;
            expected.reg[DX] = cases[i].high;
            expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
            if (cases[i].overflow)
                expected.flags |= CPU_FLAG_CF | CPU_FLAG_OF;
            check_cpu(&cpu, &expected);
            assert(segment[0] == 0xf7 && segment[1] == 0xe8 + reg);
        }
    }

    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[AX] = 7;
        cpu.reg[DX] = 0x55aa;
        cpu.reg[BP] = 0x2ff;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\xf7\x6e\x02" : "\xf7\x2e\x01\x03", 4);
        memcpy(segment + 0x1201, "\xfd\xff", 2);
        memcpy(segment + 0x3201, "\0\x80", 2);
        size_t length = bp ? 3 : 4;
        size_t source = bp ? 0x3201 : 0x1201;
        uint8_t value;
        for (size_t n = 1; n < length; ++n) {
            map.length = n;
            size_t budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
            check_cpu(&cpu, &expected);
        }
        map.length = source + 1;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        map.length++;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += length;
        expected.reg[AX] = bp ? 0x8000 : 0xffeb;
        expected.reg[DX] = bp ? 0xfffc : 0xffff;
        if (!bp)
            expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
        check_cpu(&cpu, &expected);
        check_windows("[\xfd\xff]", "[Ee]", "[\0\x80]");
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.reg[AX] = 0xffff;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\xf7\x2f\xf7\x6f\x01", 5);
    memcpy(wide + 0xfffd, "[\x00\x80]", 4);
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 0x8000;
    expected.reg[DX] = 0;
    expected.flags |= CPU_FLAG_CF | CPU_FLAG_OF;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x00\x80]", 4) && wide[0] == '!');

    cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[AX] = 0;
    cpu.reg[DX] = 10;
    cpu.flags = 0x0297;
    expected = cpu;
    segment[0xffff] = 0xf7;
    segment[0] = 0xea;
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    assert(step(&cpu, last) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[DX] = 0;
    expected.flags = 0x0296;
    check_cpu(&cpu, &expected);
}

static void cs_mul_word(void)
{
    for (unsigned form = 0; form < 24; ++form) {
        unsigned mod = form >> 3, rm = form & 7;
        Cpu cpu = split_cpu;
        cpu.reg[BX] = cpu.reg[BP] = cpu.reg[SI] = cpu.reg[DI] = 0;
        cpu.reg[AX] = form & 1 ? 0xffff : 10;
        cpu.reg[DX] = 0x5555;
        cpu.flags = form & 1 ? 0x0602 : 0xffff;
        GuestMemory map = {.bytes = segment, sizeof segment, 0x10000, sizeof segment};
        uint8_t code[] = {0x2e, 0xf7, (mod << 6) | 0x20 | rm, 0, 0};
        unsigned length = 3;
        unsigned offset = 0;
        if (mod == 1) {
            code[3] = 0xff;
            cpu.reg[SI] = cpu.reg[DI] = 2;
            if (rm == 6 || rm == 7)
                cpu.reg[BP] = cpu.reg[BX] = 2;
            offset = 1;
            length = 4;
        } else if (mod == 2 || rm == 6) {
            code[3] = 0xf9;
            code[4] = 1;
            offset = 0x1f9;
            length = 5;
        }
        memcpy(segment + COM_ENTRY, code, length);
        assert(guest_write16(&map, cpu.cs, offset, 7));
        assert(guest_write16(&map, cpu.ds, offset, 3));
        assert(guest_write16(&map, cpu.ss, offset, 5));
        Cpu expected = cpu;
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += length;
        expected.reg[AX] = form & 1 ? 0xfff9 : 70;
        expected.reg[DX] = form & 1 ? 6 : 0;
        expected.flags = form & 1 ? 0x0e03 : 0xf7fe;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + COM_ENTRY, code, length));
        uint16_t word;
        assert(guest_read16(&map, cpu.cs, offset, &word) && word == 7);
        assert(guest_read16(&map, cpu.ds, offset, &word) && word == 3);
        assert(guest_read16(&map, cpu.ss, offset, &word) && word == 5);
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.reg[AX] = 0xffff;
    memcpy(segment + COM_ENTRY, "\x2e\xf7\x27", 3);
    memcpy(segment + 0xfffe, "\xff\xff", 2);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(cpu.reg[AX] == 1 && cpu.reg[DX] == 0xfffe);
    cpu = copy_cpu;
    cpu.reg[BX] = 0xffff;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\x2e\xf7\x27", 3);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
}

static void mul_word_memory(void)
{
    static const struct {
        uint8_t code[4];
        size_t length;
        size_t source;
        uint16_t ax, factor, low, high;
    } cases[] = {
        {{0xf7, 0x26, 0x5a, 0x27}, 4, 0x365a, 2, 0x7fff, 0xfffe, 0},
        {{0xf7, 0x66, 0}, 3, 0x3201, 0xffff, 0xffff, 1, 0xfffe}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[AX] = cases[i].ax;
        cpu.reg[DX] = 0xabcd;
        if (cases[i].high)
            cpu.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
        Cpu expected = cpu;
        memcpy(segment, cases[i].code, cases[i].length);
        size_t offset = cases[i].source;
        segment[offset] = (uint8_t)cases[i].factor;
        segment[offset + 1] = (uint8_t)(cases[i].factor >> 8);
        uint8_t value;
        for (size_t length = 1; length < cases[i].length; ++length) {
            map.length = length;
            size_t budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
            check_cpu(&cpu, &expected);
        }
        map.length = offset + 1;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        map.length++;
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += cases[i].length;
        expected.reg[AX] = cases[i].low;
        expected.reg[DX] = cases[i].high;
        if (cases[i].high)
            expected.flags |= CPU_FLAG_CF | CPU_FLAG_OF;
        else
            expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
        check_cpu(&cpu, &expected);
        assert(segment[offset] == (uint8_t)cases[i].factor);
        assert(segment[offset + 1] == (uint8_t)(cases[i].factor >> 8));
    }
}

static void cs_word_load(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x121a;
    Cpu expected = cpu;
    memcpy(segment, "\x2e\x8b\x07", 3); /* MOV AX,CS:[BX] */
    memcpy(segment + 0x1119, "[\x34\xab]", 4);
    memcpy(segment + 0x2119, "[Ds]", 4);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.reg[AX] = 0xab34;
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x1119, "[\x34\xab]", 4));
    assert(!memcmp(segment + 0x2119, "[Ds]", 4));

    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\x2e\x8b\x6e\x00", 4); /* MOV BP,CS:[BP+0] */
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.reg[BP] = 0x6343;
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
}

static void cs_byte_immediate(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    memcpy(segment, "\x2e\x80\x3e\x01\x03\x43", 6);
    assert(step(&cpu,map) == CPU_BUDGET && cpu.ip == 0x106);
    assert((cpu.flags & 0x8d5) == 0x44 && segment[0x201] == 'C');
    cpu = split_cpu;
    memcpy(segment, "\x2e\xf6\x46\x00\x10", 5); /* SS has bit four set. */
    assert(step(&cpu,map) == CPU_BUDGET && cpu.ip == 0x105);
    assert(!(cpu.flags & (CPU_FLAG_CF | CPU_FLAG_OF)) && segment[0x201] == 'C');
    assert(cpu.flags & CPU_FLAG_ZF);
    cpu = split_cpu;
    memcpy(segment, "\x2e\x80\x0e\x01\x03\x80", 6);
    assert(step(&cpu,map) == CPU_BUDGET && segment[0x201] == 0xc3);
    assert((cpu.flags & 0x8c5) == 0x84 && segment[0x1201] == 'D');
    segment[0x201] = 'C';
    cpu = split_cpu;
    cpu.ip = 0x1e1;
    memcpy(segment + 0xe1, "\x2e\xc6\x06\xe7\x01\x72\xf4\x02\x90", 9);
    segment[0x10e7] = 0x55; /* DS:01E7 */
    Cpu expected = cpu;
    uint8_t value;
    size_t budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x1e7;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xe6, "\x72\x72\x02", 3));
    assert(segment[0x10e7] == 0x55);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x1eb; /* fetched patched JB +2 with carry set */
    check_cpu(&cpu, &expected);

    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\x2e\xc6\x46\x00\xa5", 5); /* MOV byte CS:[BP+0],A5h */
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x200, "[\xa5" "c]", 4));
    assert(!memcmp(segment + 0x1200, "[Dd]", 4));
    assert(!memcmp(segment + 0x3200, "[Ss]", 4));
}

static void display_arithmetic(void)
{
    GuestMemory map = {.bytes = segment, sizeof segment, 0x1ff0, sizeof segment};
    static const uint8_t writes[][6] = {
        {0x80, 0x16, 0x4a, 0, 0},    /* ADC byte [004A],0 */
        {0x83, 0x16, 0x4b, 0, 0},    /* ADC odd word [004B],0 */
        {0x81, 0x06, 0x4c, 0, 0, 0}, /* ADD word [004C],0 */
        {0xfe, 0x06, 0x4a, 0}, {0xfe, 0x0e, 0x4a, 0},
        {0x00, 0x06, 0x4a, 0}, {0x01, 0x06, 0x4a, 0},
        {0x08, 0x06, 0x4a, 0}, {0x09, 0x06, 0x4a, 0},
        {0x20, 0x06, 0x4a, 0}, {0x21, 0x06, 0x4a, 0},
        {0x28, 0x06, 0x4a, 0}, {0x29, 0x06, 0x4a, 0},
        {0x30, 0x06, 0x4a, 0}, {0x31, 0x06, 0x4a, 0}
    };
    Cpu initial = split_cpu;
    initial.cs = 0x200;
    initial.ip = 0;
    initial.ds = 0x40;
    initial.flags = 0x0202;
    initial.reg[AX] = 0;
    uint8_t value;
    for (unsigned i = 0; i < sizeof writes / sizeof writes[0]; ++i) {
        Cpu cpu = initial;
        memcpy(segment + 16, writes[i], sizeof writes[i]);
        size_t budget = 1;
        assert(cpu_run_with_data(&cpu, &map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
               == CPU_MEMORY && !budget);
        check_cpu(&cpu, &initial);
        assert(!memcmp(segment + 16, writes[i], sizeof writes[i]));
    }

    /* Read-only CMP, TEST and ADD AX,[004A] can still consume zero. */
    static const struct {
        uint8_t code[6], length;
    } reads[] = {
        {{0x80, 0x3e, 0x4a, 0, 0}, 5},
        {{0x81, 0x3e, 0x4a, 0, 0, 0}, 6},
        {{0x83, 0x3e, 0x4a, 0, 0}, 5},
        {{0x38, 0x06, 0x4a, 0}, 4}, {{0x39, 0x06, 0x4a, 0}, 4},
        {{0x84, 0x06, 0x4a, 0}, 4}, {{0x85, 0x06, 0x4a, 0}, 4},
        {{0x03, 0x06, 0x4a, 0}, 4}
    };
    for (unsigned i = 0; i < sizeof reads / sizeof reads[0]; ++i) {
        Cpu cpu = initial, expected = initial;
        memcpy(segment + 16, reads[i].code, reads[i].length);
        size_t budget = 1;
        assert(cpu_run_with_data(&cpu, &map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
               == CPU_BUDGET && !budget);
        expected.ip += reads[i].length;
        expected.flags |= CPU_FLAG_ZF | CPU_FLAG_PF;
        check_cpu(&cpu, &expected);
    }
}

static void display_geometry(void)
{
    GuestMemory map = {.bytes = segment, sizeof segment, 0x1ff0, sizeof segment};
    static const struct {
        uint8_t code[6];
        CpuStop stop;
    } cases[] = {
        {{0x26, 0xa0, 0x4a, 0}, CPU_BUDGET}, /* ES:004A */
        {{0xa1, 0x3b, 0}, CPU_BUDGET},       /* odd DS word */
        {{0x36, 0xa1, 0x4b, 0}, CPU_BUDGET},
        {{0x36, 0xa1, 0x4d, 0}, CPU_MEMORY},
        {{0x26, 0xa1, 0x4b, 0}, CPU_BUDGET}, /* odd ES word */
        {{0xf6, 6, 0x3a, 0, 0xff}, CPU_BUDGET}, /* synthetic DS:003A */
        {{0x26, 0x3a, 6, 0x4a, 0}, CPU_BUDGET}, /* AL versus synthetic zero */
        {{0x26, 0x03, 6, 0x4a, 0}, CPU_BUDGET},
        {{0x26, 0x03, 6, 0x4d, 0}, CPU_MEMORY},
        {{0x36, 0x2b, 6, 0x4a, 0}, CPU_BUDGET},
        {{0x36, 0x2b, 6, 0x4d, 0}, CPU_MEMORY},
        {{0x26, 0x2b, 6, 0x4a, 0}, CPU_BUDGET}, /* checked ES word equals zero */
        {{0x26, 0x2b, 6, 0x4d, 0}, CPU_MEMORY},
        {{0x26, 0x83, 0x3e, 0x4a, 0, 0xff}, CPU_BUDGET},
        {{0x26, 0x83, 0x3e, 0x4d, 0, 0}, CPU_MEMORY},
        {{0x26, 0x39, 6, 0x4a, 0}, CPU_BUDGET},
        {{0x26, 0x39, 6, 0x4d, 0}, CPU_MEMORY},
        {{0x26, 0x3b, 6, 0x4a, 0}, CPU_BUDGET},
        {{0x26, 0x3b, 6, 0x4d, 0}, CPU_MEMORY},
        {{0x11, 6, 0x3a, 0}, CPU_MEMORY}, /* ADC cannot write display geometry */
        {{0x19, 6, 0x3a, 0}, CPU_MEMORY}, /* read-modify-write requires RAM */
        {{0x26, 0xa1, 0x4d, 0}, CPU_MEMORY},
        {{0x26, 0xa0, 0x49, 0}, CPU_MEMORY},
        {{0xa1, 0x3d, 0}, CPU_MEMORY},
        {{0x26, 0xa3, 0x4a, 0}, CPU_MEMORY},
        {{0x26, 0xa2, 0x4a, 0}, CPU_MEMORY}, /* display data is read-only */
        {{0x26, 0xc6, 6, 0x4a, 0, 1}, CPU_MEMORY},
        {{0x26, 0xd1, 0x26, 0x4a, 0}, CPU_MEMORY},
        {{0x26, 0xff, 0x0e, 0x4a, 0}, CPU_MEMORY},
        {{0x26, 0xff, 6, 0x4a, 0}, CPU_MEMORY}, /* read-only display word */
        {{0x26, 0xfe, 0x0e, 0x4a, 0}, CPU_MEMORY},
        {{0x26, 0xfe, 6, 0x4a, 0}, CPU_MEMORY}, /* synthetic display byte */
        {{0x26, 0x80, 0x26, 0x4a, 0, 0xe9}, CPU_MEMORY},
        {{0x26, 0x80, 0x0e, 0x4a, 0, 0x16}, CPU_MEMORY},
        {{0xa2, 0x3a, 0}, CPU_MEMORY},
        {{0xa3, 0x3a, 0}, CPU_MEMORY},
        {{0x58}, CPU_MEMORY},                /* POP AX */
        {{0xff, 0x16, 0x3a, 0}, CPU_MEMORY}  /* indirect CALL pointer */
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.cs = 0x200;
        cpu.es = cpu.ss = 0x40;
        cpu.ds = 0x41; /* DS:003B aliases ES:004B */
        cpu.reg[SP] = 0x4a;
        Cpu expected = cpu;
        memcpy(segment + 0x110, cases[i].code, 6);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run_with_data(&cpu, &map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
               == cases[i].stop && !budget);
        if (cases[i].stop == CPU_BUDGET) {
            if (cases[i].code[0] == 0x26 && cases[i].code[1] == 0x83) {
                expected.flags = 0x0213; /* zero minus FFFFh gives one and a borrow */
                expected.ip += 6;
            } else if (cases[i].code[1] == 0x39 && cases[i].code[0] == 0x26) {
                expected.flags = 0x0297; /* 0000h - 1234h = EDCCh */
                expected.ip += 5;
            } else if ((cases[i].code[0] == 0x26 || cases[i].code[0] == 0x36) &&
                (cases[i].code[1] == 0x03 || cases[i].code[1] == 0x2b ||
                 cases[i].code[1] == 0x3b)) {
                expected.flags = 0x0202; /* AX=1234h plus or minus zero, odd parity */
                expected.ip += 5;
            } else if (cases[i].code[0] == 0xf6 || cases[i].code[1] == 0x3a) {
                expected.flags = (split_cpu.flags & ~0x08d5u) | (cases[i].code[0] == 0xf6 ? 0x044 : 0);
                expected.ip += 5;
            } else {
                expected.reg[AX] = i ? 0 : 0x1200;
                expected.ip += cases[i].code[0] == 0x26 || cases[i].code[0] == 0x36 ? 4 : 3;
            }
        }
        check_cpu(&cpu, &expected);
    }
    Cpu cpu = split_cpu;
    cpu.cs = 0x40;
    cpu.ip = 0x4a;
    Cpu expected = cpu;
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
}

static void ds_load_al(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x1e03;
    Cpu expected = cpu;
    memcpy(segment, "\xa0\x01\x03", 3);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 3;
    expected.reg[AX] = 0x1e44;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    cpu = split_cpu;
    cpu.ds = cpu.cs;
    cpu.flags = 0xffff;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\xa0\xff\xff", 3);
    segment[0xffff] = 0x80;
    for (size_t length = 1; length <= 3; ++length) {
        budget = 2;
        map = limited(com_map, COM_ENTRY + length);
        assert(cpu_run(&cpu, &map, &budget, &value) ==
               (length == 3 ? CPU_MEMORY : CPU_FETCH));
        assert(budget == 1 && !memcmp(segment + COM_ENTRY, "\xa0\xff\xff", 3));
        check_cpu(&cpu, &expected);
    }
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0x1280;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x80);

    static const struct {
        uint16_t ds, offset;
        GuestDataMode mode;
    } cases[] = {
        {0x40, 0x4a, GUEST_DISPLAY_UNAVAILABLE},
        {0xffff, 5, GUEST_DOS_DATA}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        cpu = copy_cpu;
        cpu.ds = cases[i].ds;
        cpu.reg[AX] = 0x5a01;
        expected = cpu;
        segment[COM_ENTRY] = 0xa0;
        segment[COM_ENTRY + 1] = (uint8_t)cases[i].offset;
        segment[COM_ENTRY + 2] = 0;
        assert(step(&cpu, com_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, cases[i].mode)
               == CPU_BUDGET && !budget);
        expected.ip += 3;
        expected.reg[AX] = 0x5a00;
        check_cpu(&cpu, &expected);
    }
}

static void es_direct_byte(void)
{
    static const uint16_t offsets[] = {0x004a, 0x0301, 0xffff};
    for (unsigned i = 0; i < sizeof offsets / sizeof offsets[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.es = cpu.cs;
        cpu.reg[AX] = 0xa55a;
        Cpu expected = cpu;
        segment[0x100] = 0x26;
        segment[0x101] = 0xa0;
        segment[0x102] = (uint8_t)offsets[i];
        segment[0x103] = (uint8_t)(offsets[i] >> 8);
        segment[0x104a] = 0x11; /* DS:004A */
        segment[offsets[i]] = 0x50;
        assert(step(&cpu, com_map) == CPU_BUDGET);
        expected.reg[AX] = 0xa550;
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        assert(segment[offsets[i]] == 0x50 && segment[0x104a] == 0x11);
    }

    /* The normal arena starts at the environment, above the BIOS data area. */
    GuestMemory map = {.bytes = segment, sizeof segment, 0x1ff0, sizeof segment};
    Cpu cpu = split_cpu;
    cpu.cs = cpu.ds = 0x0200;
    cpu.es = 0x0040;
    Cpu expected = cpu;
    memcpy(segment + 0x110, "\x26\xa0\x4a\x00", 4);
    for (size_t length = 1; length <= 4; ++length) {
        assert(step(&cpu, limited(map, 0x110 + length)) ==
               (length == 4 ? CPU_MEMORY : CPU_FETCH));
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x110, "\x26\xa0\x4a\x00", 4));
    }
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
}

static void ds_store_al(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x1e03;
    Cpu expected = cpu;
    memcpy(segment, "\xa2\x01\x03", 3);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    check_windows("[\x03" "d]", "[Ee]", "[Ss]");
    assert(!memcmp(segment, "\xa2\x01\x03", 3));

    cpu = split_cpu;
    cpu.ds = cpu.cs;
    cpu.reg[AX] = 0x1e03;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\xa2\xff\xff", 3);
    memcpy(wide + 0xfffe, "[D]", 3);
    wide[0] = 0x5a;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "[\x03]", 3) && wide[0] == 0x5a);
}

static void cs_store_imm16(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.flags = 0x08d7;
    Cpu expected = cpu;
    uint8_t opcode;
    /* An odd destination, with independent data and stack segment decoys. */
    memcpy(segment, "\x2e\xc7\x06\xf9\x01\x56\x78", 7);
    memcpy(segment + 0xf8, "[..]", 4);
    memcpy(segment + 0x10f8, "[Dd]", 4);
    memcpy(segment + 0x20f8, "[Ee]", 4);
    memcpy(segment + 0x30f8, "[Ss]", 4);
    for (unsigned n = 1; n <= 7; ++n) {
        map.length = n == 7 ? 0xfa : n;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &opcode) == (n == 7 ? CPU_MEMORY : CPU_FETCH));
        assert(!budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0xf8, "[..]", 4));
    }
    map = split_map();
    for (unsigned selector = 1; selector <= 8; ++selector) {
        segment[2] = selector == 8 ? 0xc0 : (6 | selector << 3);
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &opcode) == CPU_UNSUPPORTED);
        check_cpu(&cpu, &expected);
    }
    segment[2] = 6;
    size_t budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &opcode) == CPU_BUDGET && !budget);
    expected.ip += 7;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xf8, "[Vx]", 4));
    assert(!memcmp(segment + 0x10f8, "[Dd]", 4));
    assert(!memcmp(segment + 0x20f8, "[Ee]", 4));
    assert(!memcmp(segment + 0x30f8, "[Ss]", 4));
}

static void mul_byte(void)
{
    GuestMemory map = split_map();
    segment[0] = 0xf6;
    for (unsigned i = 0; i < 256; ++i) {
        Cpu cpu = split_cpu;
        cpu.flags = i & 1 ? 0x8d7 : 0x046;
        cpu.reg[AX] = 0x2300 | i;
        cpu.reg[DX] = 0x1201;
        segment[1] = 0xe6; /* DH */
        Cpu expected = cpu;
        expected.reg[AX] = i * 18;
        expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
        if (i * 18 > 255)
            expected.flags |= CPU_FLAG_CF | CPU_FLAG_OF;
        expected.ip += 2;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu,&map,&budget,&value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
    }
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0xffff;
    segment[1] = 0xe4; /* Both factors must be read before AX changes. */
    assert(step(&cpu,map) == CPU_BUDGET && cpu.reg[AX] == 65025u);
    cpu = split_cpu;
    cpu.reg[BP] = 0x301;
    cpu.reg[AX] = 3;
    memcpy(segment, "\xf6\x66\x00", 3);
    segment[0x3201] = 4;
    segment[0x1201] = 5;
    Cpu expected = cpu;
    map.length = 0x3201;
    assert(step(&cpu,map) == CPU_MEMORY);
    check_cpu(&cpu,&expected);
    map.length++;
    assert(step(&cpu,map) == CPU_BUDGET && cpu.reg[AX] == 12);
}

static void cs_accumulator(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0xcd12;
    cpu.flags = 0xad7;
    Cpu expected = cpu;
    const uint8_t ops[] = {0xa2, 0xa0, 0xa1};
    const uint16_t results[] = {0xcd12, 0x0072, 0x3472};
    memcpy(segment + 0xf8, "[..]", 4);
    memcpy(segment + 0x10f8, "[Dd]", 4);
    for (unsigned i=0; i<3; ++i) {
        segment[0] = 0x2e;
        segment[1] = ops[i];
        segment[2] = 0xf9;
        segment[3] = 1;
        cpu.ip = split_cpu.ip;
        expected.ip = cpu.ip + 4;
        size_t budget = 1;
        uint8_t opcode;
        assert(cpu_run(&cpu, &map, &budget, &opcode) == CPU_BUDGET && !budget);
        expected.reg[AX] = results[i];
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x10f8, "[Dd]", 4));
        if (!i) {
            assert(!memcmp(segment + 0xf8, "[\x12.]", 4));
            memcpy(segment + 0xf8, "[r4]", 4);
            cpu.reg[AX] = 0;
        }
    }
}

static void cs_store_ax(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x1234;
    cpu.flags = 0xffff;
    Cpu expected = cpu;
    memcpy(segment, "\x2e\xa3\xf9\x01", 4);
    memcpy(segment + 0xf8, "[..]", 4);
    memcpy(segment + 0x10f8, "[Dd]", 4);
    memcpy(segment + 0x20f8, "[Ee]", 4);
    memcpy(segment + 0x30f8, "[Ss]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xf8, "[..]", 4));
    for (unsigned n = 1; n <= 4; ++n) {
        map.length = n < 4 ? n : 0xfa;
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == (n < 4 ? CPU_FETCH : CPU_MEMORY));
        assert(!budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0xf8, "[..]", 4));
    }
    map.length = 0x3203;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xf8, "[\x34\x12]", 4));
    assert(!memcmp(segment + 0x10f8, "[Dd]", 4));
    assert(!memcmp(segment + 0x20f8, "[Ee]", 4));
    assert(!memcmp(segment + 0x30f8, "[Ss]", 4));

    cpu = copy_cpu;
    cpu.reg[AX] = 0xbeef;
    memcpy(wide + COM_ENTRY, "\x2e\xa3\xfe\xff\x2e\xa3\xff\xff", 8);
    memcpy(wide + 0xfffd, "[..]", 4);
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    cpu.reg[AX] = 0x5678;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xef\xbe]", 4) && wide[0] == '!');

    /* Display data policy grants no write access outside RAM. */
    cpu = copy_cpu;
    cpu.cs = 0x40;
    expected = cpu;
    memcpy(segment, "\x2e\xa3\x4a\0", 4);
    map = (GuestMemory){.bytes = segment, sizeof segment, 0x500, 4};
    budget = 1;
    assert(cpu_run_with_data(&cpu, &map, &budget, &value, GUEST_DOS_DATA)
           == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, "\x2e\xa3\x4a\0", 4));

    /* The low offset byte is the destination. Decode before overwriting it. */
    cpu = copy_cpu;
    cpu.ds = cpu.cs + 1;
    cpu.reg[AX] = 0x4776;
    memcpy(segment + COM_ENTRY, "\x2e\xa3\x02\x01\xa1\xf2\0", 7);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(!memcmp(segment + COM_ENTRY, "\x2e\xa3\x76\x47\xa1", 5));
    cpu.reg[AX] = 0;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(cpu.reg[AX] == 0x4776 && cpu.ip == COM_ENTRY + 7);
}

static void es_store_ax(void)
{
    GuestMemory map = split_map();
    map.length = 0xc500;
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x9148;
    Cpu expected = cpu;
    memcpy(segment, "\x26\xa3\xe2\x85\x26\xa3\xe3\x85", 8);
    memcpy(segment + 0x94e1, "[DDD]", 5);
    memcpy(segment + 0xa4e1, "[EEE]", 5);
    memcpy(segment + 0xb4e1, "[SSS]", 5);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xa4e1, "[EEE]", 5));
    for (unsigned i = 0; i < 2; ++i) {
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x94e1, "[DDD]", 5));
        assert(!memcmp(segment + 0xb4e1, "[SSS]", 5));
        assert(!memcmp(segment + 0xa4e1, i ? "[HH\x91]" : "[H\x91" "E]", 5));
    }

    cpu = copy_cpu;
    cpu.reg[AX] = 0x9148;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\xa3\xfe\xff\x26\xa3\xff\xff", 8);
    memcpy(wide + 0xfffd, "[..]", 4);
    wide[0] = 0xac;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[H\x91]", 4) && wide[0] == 0xac);

    cpu = copy_cpu;
    cpu.es = 0xffff;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\xa3\x05\0", 4);
    budget = 1;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DOS_DATA)
           == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
}

static void es_store_al(void)
{
    static const uint8_t code[] = {0x26, 0xa2, 0x40, 0x08, 0x26, 0x88, 0x26, 0x41, 0x08};
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x1e03;
    Cpu expected = cpu;
    memcpy(segment, code, sizeof code);
    memcpy(segment + 0x173f, "[Dd]", 4);
    memcpy(segment + 0x273f, "[Ee]", 4);
    for (unsigned i = 0; i < 2; ++i) {
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += i ? 5 : 4;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, code, sizeof code));
        assert(!memcmp(segment + 0x173f, "[Dd]", 4));
        assert(!memcmp(segment + 0x273f, i ? "[\x03\x1e]" : "[\x03" "e]", 4));
    }

    static const uint16_t offsets[] = {0x301, 0xffff};
    for (unsigned i = 0; i < sizeof offsets / sizeof offsets[0]; ++i) {
        uint16_t offset = offsets[i];
        cpu = split_cpu;
        cpu.es = cpu.cs;
        cpu.reg[AX] = 0x1e03;
        expected = cpu;
        memcpy(wide + COM_ENTRY, code, 2);
        wide[COM_ENTRY + 2] = (uint8_t)offset;
        wide[COM_ENTRY + 3] = (uint8_t)(offset >> 8);
        memcpy(wide + offset - 1, "[E]", 3);
        wide[0] = 0x5a;
        assert(step(&cpu, wide_map) == CPU_BUDGET);
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + offset - 1, "[\x03]", 3) && wide[0] == 0x5a);
    }
}

static void ss_load_al(void)
{
    GuestMemory map = split_map();
    map.length = 0xa67e;
    Cpu cpu = split_cpu;
    cpu.ip = 0x4db1;
    cpu.reg[AX] = 0x5aff;
    cpu.flags = 0x0246;
    Cpu expected = cpu;
    memcpy(segment + 0x4cb1, "\x36\xa0\x7c\x77\x3c\x20\x75\x1d", 8);
    memcpy(segment + 0x867b, "[\0]", 3);
    memcpy(segment + 0x967b, "[E]", 3);
    memcpy(segment + 0xa67b, "[ ]", 3);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.reg[AX] = 0x5a20;
    check_cpu(&cpu, &expected);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x867b, "[\0]", 3));
    assert(!memcmp(segment + 0x967b, "[E]", 3));
    assert(!memcmp(segment + 0xa67b, "[ ]", 3));

    map = split_map();
    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\x36\xa0\x01\x03\xa0\x01\x03\x26\xa0\x01\x03", 11);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[AX] = 0x1253;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0x1244;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[AX] = 0x1245;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    /* The immediate may start at 0000h after A0h, but cannot straddle FFFFh. */
    for (unsigned start = 0xfffc; start <= 0xffff; ++start) {
        cpu = copy_cpu;
        cpu.ip = start;
        cpu.reg[AX] = 0x81ee;
        expected = cpu;
        static const uint8_t code[] = {0x36, 0xa0, 1, 3};
        for (unsigned i = 0; i < sizeof code; ++i)
            wide[(uint16_t)(start + i)] = code[i];
        wide[0x301] = 0x20;
        wide[0x10000] = 0x7a;
        if (start == 0xfffd) {
            assert(step(&cpu, wide_map) == CPU_FETCH);
        } else {
            assert(step(&cpu, wide_map) == CPU_BUDGET);
            expected.ip = (uint16_t)(start + 4);
            expected.reg[AX] = 0x8120;
        }
        check_cpu(&cpu, &expected);
        assert(wide[0x301] == 0x20 && wide[0x10000] == 0x7a);
    }

    cpu = copy_cpu;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x36\xa0\xff\xff", 4);
    segment[0xffff] = 0x98;
    assert(step(&cpu, limited(com_map, 0xffff)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.reg[AX] = 0x98;
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x98);

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.ss = i ? 0xffff : 0x40;
        cpu.reg[AX] = 0x7eff;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\x36\xa0\x4a\0", 4);
        segment[COM_ENTRY+2] = i ? 5 : 0x4a;
        assert(step(&cpu, com_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        budget = 1;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.reg[AX] = 0x7e00;
        check_cpu(&cpu, &expected);
    }
}

static void ss_direct_word(void)
{
    GuestMemory map = split_map();
    map.length = 0xb000;
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x36\xa1\x78\x77\x36\xa1\x79\x77\x26\xa1\x78\x77\x36\xa3\x78\x77", 16);
    memcpy(segment + 0x8677, "[Dd.]", 5);
    memcpy(segment + 0x9677, "[Ee.]", 5);
    memcpy(segment + 0xa677, "[\xb1\x4b\xfe]", 5);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    static const uint16_t results[] = {0x4bb1, 0xfe4b, 0x6545, 0x6545};
    for (unsigned i = 0; i < 4; ++i) {
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.reg[AX] = results[i];
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x8677, "[Dd.]", 5));
        assert(!memcmp(segment + 0x9677, "[Ee.]", 5));
        assert(!memcmp(segment + 0xa677, i == 3 ? "[Ee\xfe]" : "[\xb1\x4b\xfe]", 5));
    }

    cpu = copy_cpu;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x36\xa1\xfe\xff\x36\xa1\xff\xff", 8);
    memcpy(wide + 0xfffe, "\x93\x81!", 3);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[AX] = 0x8193;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x93\x81!", 3));

    cpu = copy_cpu;
    cpu.ip = 0xfffd;
    expected = cpu;
    memcpy(wide + 0xfffd, "\x36\xa1\x78\x77", 4);
    assert(step(&cpu, wide_map) == CPU_FETCH);
    check_cpu(&cpu, &expected);
}

static void es_direct_word(void)
{
    static const uint8_t code[] = {0x26, 0x8c, 0x1e, 0x3e, 0x08, 0x26, 0xa1, 0x3e, 0x08};
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.ds = 0x1123;
    Cpu expected = cpu;
    memcpy(segment, code, sizeof code);
    memcpy(segment + 0x196e, "Dd", 2);
    memcpy(segment + 0x273d, "[Ee]", 4);
    memcpy(segment + 0x373e, "Ss", 2);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[AX] = 0x1123;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x273d, "[\x23\x11]", 4));
    assert(!memcmp(segment + 0x196e, "Dd", 2));
    assert(!memcmp(segment + 0x373e, "Ss", 2));

    static const uint16_t offsets[] = {0x301, 0xfffe, 0xffff};
    for (unsigned i = 0; i < sizeof offsets / sizeof offsets[0]; ++i) {
        uint16_t offset = offsets[i];
        cpu = split_cpu;
        cpu.es = cpu.cs;
        expected = cpu;
        wide[COM_ENTRY] = 0x26;
        wide[COM_ENTRY + 1] = 0xa1;
        wide[COM_ENTRY + 2] = (uint8_t)offset;
        wide[COM_ENTRY + 3] = (uint8_t)(offset >> 8);
        memcpy(wide + offset, "\x67\x89", 2);
        if (offset == 0xffff) {
            assert(step(&cpu, wide_map) == CPU_MEMORY);
        } else {
            assert(step(&cpu, wide_map) == CPU_BUDGET);
            expected.ip += 4;
            expected.reg[AX] = 0x8967;
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + offset, "\x67\x89", 2));
    }
}

static void cs_push_word(void)
{
    GuestMemory map = split_map();
    map.length = 0x5000;
    Cpu cpu = split_cpu;
    cpu.ip = 0x4b1c;
    cpu.reg[BX] = 0x52;
    memcpy(segment + 0x4a1c, "\x2e\xff\xb7\x9b\x4d", 5);
    memcpy(segment + 0x4cec, "[\xe3\x51]", 4);
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.reg[SP] -= 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x4cec, "[\xe3\x51]", 4));
    assert(!memcmp(segment + 0x3200, "[\xe3\x51]", 4));

    for (unsigned overlap = 0; overlap <= 2; ++overlap) {
        map = split_map();
        cpu = split_cpu;
        memcpy(segment, "\x2e\xff\x76\0", 4);
        if (overlap) {
            cpu.ss = cpu.cs;
            cpu.reg[BP] = overlap == 1 ? 0x301 : 0x300;
        }
        assert(guest_write16(&map, cpu.cs, cpu.reg[BP], 0xabcd));
        expected = cpu;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += 4;
        expected.reg[SP] -= 2;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x1200, "[Dd]", 4));
        assert(!memcmp(segment + 0x3200, overlap ? "[Ss]" : "[\xcd\xab]", 4));
        assert(!memcmp(segment + 0x200, overlap == 2 ? "\xcd\xcd\xab]" : "[\xcd\xab]", 4));
    }

    cpu = copy_cpu;
    cpu.reg[SP] = 0;
    cpu.reg[BX] = 0xfffe;
    memcpy(segment + COM_ENTRY, "\x2e\xff\x37", 3);
    memcpy(segment + 0xfffe, "\x41\x92", 2);
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xfffe, "\x41\x92", 2));
    cpu.ip = COM_ENTRY;
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
}

static void cs_indirect_call(void)
{
    GuestMemory map = split_map();
    map.length = 0x5000;
    Cpu cpu = split_cpu;
    cpu.ip = 0x4b04;
    cpu.reg[BX] = 12;
    memcpy(segment + 0x4a04, "\x2e\xff\x97\x7c\x4c", 5);
    assert(guest_write16(&map, cpu.cs, 0x4c88, 0x4cd4));
    segment[0x4bd4] = 0xc3;
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x4cd4;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3200, "[\x09\x4b]", 4));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x4b09;
    expected.reg[SP] = 0x303;
    check_cpu(&cpu, &expected);

    for (unsigned alias = 0; alias < 2; ++alias) {
        map = split_map();
        cpu = split_cpu;
        memcpy(segment, "\x2e\xff\x56\0", 4);
        segment[0x20] = 0xc3;
        if (alias)
            cpu.ss = cpu.cs;
        assert(guest_write16(&map, cpu.cs, cpu.reg[BP], 0x120));
        expected = cpu;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip = 0x120;
        expected.reg[SP] -= 2;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x200, alias ? "[\x04\x01]" : "[\x20\x01]", 4));
        assert(!memcmp(segment + 0x3200, alias ? "[Ss]" : "[\x04\x01]", 4));
        assert(!memcmp(segment + 0x1200, "[Dd]", 4));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip = 0x104;
        expected.reg[SP] += 2;
        check_cpu(&cpu, &expected);
    }
    map = split_map();
    map.length = 0x3202;
    memcpy(segment, "\x2e\xff\x56\0", 4);
    assert(guest_write16(&map, split_cpu.cs, 0x301, 0x120));
    cpu = split_cpu;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &split_cpu);
    assert(!memcmp(segment + 0x3200, "[Ss]", 4));
    assert(!memcmp(segment + 0x200, "[\x20\x01]", 4));
}

static void es_indirect_call(void)
{
    /* BX+2 selects ES:0008. BP+0 selects an odd ES offset. */
    static const uint8_t code[] = {0x26, 0xff, 0x57, 2};
    for (unsigned form = 0; form < 3; ++form) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 6;
        memcpy(segment, code, sizeof code);
        segment[0x20] = 0xc3;
        if (form)
            segment[2] = 0x56; /* [BP+disp8] */
        if (form == 2)
            cpu.es = cpu.ss; /* source aliases the return slot */
        uint16_t offset = form ? cpu.reg[BP] : 8;
        if (form)
            segment[3] = 0;
        assert(guest_write16(&map, cpu.es, offset, 0x120));
        Cpu expected = cpu;
        uint8_t value;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip = 0x120;
        expected.reg[SP] -= 2;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", form == 1 ? "[ \x01]" : "[Ee]", "[\x04\x01]");
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip = 0x104;
        expected.reg[SP] += 2;
        check_cpu(&cpu, &expected);
    }

    static const struct {
        uint8_t modrm;
        size_t length;
        CpuStop stop;
    } faults[] = {
        {0x57, 3, CPU_FETCH},           /* missing disp8 */
        {0xd0, 0x3203, CPU_UNSUPPORTED}, /* CALL AX */
        {0x17, 0x2202, CPU_MEMORY},     /* source high byte absent */
        {0x17, 0x3202, CPU_FETCH},      /* CS:00FF before stack check */
        {0x17, 0x3202, CPU_MEMORY}      /* stack high byte absent */
    };
    for (unsigned i = 0; i < sizeof faults / sizeof faults[0]; ++i) {
        GuestMemory map = split_map();
        map.length = faults[i].length;
        memcpy(segment, code, sizeof code);
        segment[2] = faults[i].modrm;
        uint8_t low = faults[i].stop == CPU_FETCH ? 0xff : 0x20;
        segment[0x2201] = low;
        segment[0x2202] = low == 0xff ? 0 : 1;
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        Cpu expected = cpu;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == faults[i].stop && !budget);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", low == 0xff ? "[\xff\0]" : "[ \x01]", "[Ss]");
    }
}

static void push_immediate_byte(void)
{
    static const struct {
        uint8_t byte;
        uint16_t sp;
        uint16_t word;
    } cases[] = {
        {0x00, 0x303, 0x0000}, {0x7f, 0x305, 0x007f},
        {0x80, 0, 0xff80}, {0xff, 0x307, 0xffff}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.ss = 0x1000;
        cpu.reg[SP] = cases[i].sp;
        Cpu expected = cpu;
        expected.ip += 2;
        expected.reg[SP] -= 2;
        size_t offset = expected.reg[SP];
        memset(wide + offset - 1, 0xa5, 4);
        wide[COM_ENTRY] = 0x6a;
        wide[COM_ENTRY + 1] = cases[i].byte;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        assert(wide[offset - 1] == 0xa5 && wide[offset + 2] == 0xa5);
        assert(wide[offset] == (cases[i].word & 0xffu));
        assert(wide[offset + 1] == cases[i].word >> 8);
    }
}

static void es_store_segment(void)
{
    static const struct {
        uint8_t code[5];
        size_t length;
        size_t offset;
        const char *result;
    } cases[] = {
        {{0x26, 0x8c, 0x06, 0x60, 0x08}, 5, 0x860, "[\x00\x12]"},
        {{0x26, 0x8c, 0x46, 0x02}, 4, 0x303, "[\x00\x12]"},
        {{0x26, 0x8c, 0x1e, 0x3e, 0x08}, 5, 0x83e, "[\x23\x11]"},
        {{0x26, 0x8c, 0x5e, 0x02}, 4, 0x303, "[\x23\x11]"}
    };
    GuestMemory map = split_map();
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.ds = 0x1123;
        Cpu expected = cpu;
        size_t length = cases[i].length;
        size_t offset = cases[i].offset;
        memcpy(segment, cases[i].code, length);
        memcpy(segment + 0x1130 + offset - 1, "[Dd]", 4);
        memcpy(segment + 0x1f00 + offset - 1, "[Ee]", 4);
        memcpy(segment + 0x2f00 + offset - 1, "[Ss]", 4);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += length;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, cases[i].code, length));
        assert(!memcmp(segment + 0x1130 + offset - 1, "[Dd]", 4));
        assert(!memcmp(segment + 0x1f00 + offset - 1, cases[i].result, 4));
        assert(!memcmp(segment + 0x2f00 + offset - 1, "[Ss]", 4));
    }
}

static void ss_store_immediate(void)
{
    GuestMemory map = split_map();
    map.length = 0xa379;
    Cpu cpu = split_cpu;
    cpu.ip = 0x2556;
    Cpu expected = cpu;
    memcpy(segment + 0x2456, "\x36\xc7\x06\x76\x74\x01\x00", 7);
    memcpy(segment + 0x8375, "[Dd]", 4);
    memcpy(segment + 0x9375, "[Ee]", 4);
    memcpy(segment + 0xa375, "[\x02\x00]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xa375, "[\x02\x00]", 4));
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 7;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x8375, "[Dd]", 4));
    assert(!memcmp(segment + 0x9375, "[Ee]", 4));
    assert(!memcmp(segment + 0xa375, "[\x01\x00]", 4));

    for (unsigned bp = 0; bp < 2; ++bp) {
        map = split_map();
        map.length++;
        cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        memcpy(segment, bp ? "\x36\xc7\x46\0\x12\x34" : "\x36\xc7\x07\x12\x34", 5 + bp);
        expected = cpu;
        expected.ip += 5 + bp;
        assert(step(&cpu, map) == CPU_BUDGET);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[\x12\x34]");
    }

    /* BX points at the high immediate byte, so a streaming store would smear it. */
    cpu = copy_cpu;
    cpu.reg[BX] = COM_ENTRY + 4;
    memcpy(wide + COM_ENTRY, "\x36\xc7\x07\x12\x34!", 6);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    assert(!memcmp(wide + COM_ENTRY + 3, "\x12\x12\x34", 3));

    cpu.reg[BX] = 0xfffe;
    memcpy(wide + cpu.ip, "\x36\xc7\x07\x56\x78\x36\xc7\x47\x01\x01\x02", 11);
    memcpy(wide + 0xfffd, "[xy]", 4);
    wide[0] = '!';
    expected = cpu;
    expected.ip += 5;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x56\x78]", 4) && wide[0] == '!');
}

static void ss_increment_word(void)
{
    GuestMemory map = split_map();
    map.length = 0xbe43;
    Cpu cpu = split_cpu;
    cpu.ip = 0xbf3e;
    cpu.flags = 0x0206;
    Cpu expected = cpu;
    memcpy(segment + 0xbe3e, "\x36\xff\x06\x12\x7a", 5);
    memcpy(segment + 0x8911, "[Dd]", 4);
    memcpy(segment + 0x9911, "[Ee]", 4);
    memcpy(segment + 0xa911, "[\0\0]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xa911, "[\0\0]", 4));
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.flags = 0x0202;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x8911, "[Dd]", 4));
    assert(!memcmp(segment + 0x9911, "[Ee]", 4));
    assert(!memcmp(segment + 0xa911, "[\x01\0]", 4));

    static const struct {
        uint16_t input, result, status;
    } cases[] = {
        {0, 1, 0},
        {0x7fff, 0x8000, CPU_FLAG_OF | CPU_FLAG_AF | CPU_FLAG_PF | CPU_FLAG_SF},
        {0xffff, 0, CPU_FLAG_AF | CPU_FLAG_ZF | CPU_FLAG_PF},
        {0x8000, 0x8001, CPU_FLAG_SF},
        {0x000f, 0x0010, CPU_FLAG_AF}
    };
    for (unsigned carry = 0; carry < 2; ++carry) {
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            map = split_map();
            cpu = split_cpu;
            cpu.flags = carry ? 0xffff : 0x0602;
            expected = cpu;
            memcpy(segment, "\x36\xff\x46\0", 4);
            assert(guest_write16(&map, cpu.ss, cpu.reg[BP], cases[i].input));
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += 4;
            expected.flags = (expected.flags & ~0x08d4u) | cases[i].status;
            check_cpu(&cpu, &expected);
            char ss[4] = {'[', (char)cases[i].result, (char)(cases[i].result >> 8), ']'};
            check_windows("[Dd]", "[Ee]", ss);
        }
    }

    /* Decode the original disp16 before incrementing it. */
    cpu = copy_cpu;
    memcpy(segment + COM_ENTRY, "\x36\xff\x06\x03\x01!", 6);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(!memcmp(segment + COM_ENTRY, "\x36\xff\x06\x04\x01!", 6));

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    memcpy(wide + COM_ENTRY, "\x36\xff\x07\x36\xff\x47\x01", 7);
    memcpy(wide + 0xfffd, "[\xff\xff]", 4);
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected = cpu;
    assert(cpu.ip == COM_ENTRY + 3 && cpu.flags == 0x0257);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\0\0]", 4) && wide[0] == '!');

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.ss = i ? 0xffff : 0x40;
        cpu.reg[BX] = i ? 5 : 0x4a;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\x36\xff\x07", 3);
        budget = 1;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
    }

    /* No data mapped: only SS INC, DEC and PUSH should reach the operand. */
    for (unsigned byte = 0; byte < 256; ++byte) {
        map = split_map();
        cpu = split_cpu;
        expected = cpu;
        memcpy(segment, "\x36\xff\0\x01\x03", 5);
        segment[2] = byte;
        unsigned mod = byte >> 6, field = (byte >> 3) & 7;
        map.length = 3;
        if (mod == 1)
            map.length++;
        if (mod == 2 || (mod == 0 && (byte & 7) == 6))
            map.length += 2;
        CpuStop want = mod != 3 && (field <= 1 || field == 6) ? CPU_MEMORY : CPU_UNSUPPORTED;
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == want && !budget);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void ss_decrement_word(void)
{
    GuestMemory map = split_map();
    map.length = 0xc7ab;
    Cpu cpu = split_cpu;
    cpu.ip = 0xc8a6;
    cpu.flags = 0x0287;
    Cpu expected = cpu;
    memcpy(segment + 0xc7a6, "\x36\xff\x0e\x8c\x7b", 5);
    memcpy(segment + 0x8a8b, "[Dd]", 4);
    memcpy(segment + 0x9a8b, "[Ee]", 4);
    memcpy(segment + 0xaa8b, "[\x22\x84]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xaa8b, "[\x22\x84]", 4));
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.flags = 0x0287;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x8a8b, "[Dd]", 4));
    assert(!memcmp(segment + 0x9a8b, "[Ee]", 4));
    assert(!memcmp(segment + 0xaa8b, "[\x21\x84]", 4));

    static const struct {
        uint16_t input, result, status;
    } cases[] = {
        {0, 0xffff, CPU_FLAG_AF | CPU_FLAG_PF | CPU_FLAG_SF},
        {0x8000, 0x7fff, CPU_FLAG_OF | CPU_FLAG_AF | CPU_FLAG_PF},
        {1, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {2, 1, 0},
        {0xffff, 0xfffe, CPU_FLAG_SF}
    };
    for (unsigned carry = 0; carry < 2; ++carry) {
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            map = split_map();
            cpu = split_cpu;
            cpu.flags = carry ? 0xffff : 0x0602;
            expected = cpu;
            memcpy(segment, "\x36\xff\x4e\0", 4);
            assert(guest_write16(&map, cpu.ss, cpu.reg[BP], cases[i].input));
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += 4;
            expected.flags = (expected.flags & ~0x08d4u) | cases[i].status;
            check_cpu(&cpu, &expected);
            char ss[4] = {'[', (char)cases[i].result, (char)(cases[i].result >> 8), ']'};
            check_windows("[Dd]", "[Ee]", ss);
        }
    }

    /* The effective address aliases the instruction's own disp16. */
    cpu = copy_cpu;
    memcpy(segment + COM_ENTRY, "\x36\xff\x0e\x03\x01!", 6);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(!memcmp(segment + COM_ENTRY, "\x36\xff\x0e\x02\x01!", 6));

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    memcpy(wide + COM_ENTRY, "\x36\xff\x0f\x36\xff\x4f\x01", 7);
    memcpy(wide + 0xfffd, "[\0\x80]", 4);
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected = cpu;
    assert(cpu.ip == COM_ENTRY + 3 && cpu.flags == 0x0a17);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\x7f]", 4) && wide[0] == '!');

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.ss = i ? 0xffff : 0x40;
        cpu.reg[BX] = i ? 5 : 0x4a;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\x36\xff\x0f", 3);
        budget = 1;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
    }
}

static void ss_push_word(void)
{
    GuestMemory map = split_map();
    map.length = 0xc000;
    Cpu cpu = split_cpu;
    cpu.ip = 0x2dff;
    cpu.reg[SP] = 0x90e2;
    Cpu expected = cpu;
    memcpy(segment + 0x2cff, "\x36\xff\x36\xd2\x83", 5);
    memcpy(segment + 0x92d1, "[Dd]", 4);
    memcpy(segment + 0xa2d1, "[Ee]", 4);
    memcpy(segment + 0xb2d1, "[\xa3\x2e]", 4);
    memcpy(segment + 0xbfdf, "[..]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.reg[SP] -= 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x92d1, "[Dd]", 4));
    assert(!memcmp(segment + 0xa2d1, "[Ee]", 4));
    assert(!memcmp(segment + 0xb2d1, "[\xa3\x2e]", 4));
    assert(!memcmp(segment + 0xbfdf, "[\xa3\x2e]", 4));

    /* At odd SP-2, overlap the source on either side or exactly. */
    for (unsigned i = 0; i < 3; ++i) {
        map = split_map();
        map.length++;
        cpu = split_cpu;
        cpu.reg[BX] = 0x300 + i;
        memcpy(segment, "\x36\xff\x37", 3);
        memcpy(segment + 0x3200, "abcd", 4);
        expected = cpu;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += 3;
        expected.reg[SP] -= 2;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", i == 0 ? "aabd" : i == 1 ? "abcd" : "acdd");
    }

    cpu = copy_cpu;
    cpu.reg[SP] = 0;
    cpu.reg[BP] = 0xfffe;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x36\xff\x76\0\x36\xff\x76\x01", 8);
    memcpy(wide + 0xfffd, "[XY]", 4);
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[XY]", 4) && wide[0] == '!');
}

static void es_push_word(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x301;
    Cpu expected = cpu;
    memcpy(segment, "\x26\xff\x77\x02\x26\xff\x37", 7);
    memcpy(segment + 0x2201, "abcd", 4);
    memcpy(segment + 0x31fe, "[....]", 6);
    uint8_t value;
    for (unsigned step = 0; step < 2; ++step) {
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += step ? 3 : 4;
        expected.reg[SP] -= 2;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x31fe, step ? "[abcd]" : "[..cd]", 6));
        assert(!memcmp(segment + 0x2201, "abcd", 4));
    }

    static const struct {
        uint8_t modrm;
        size_t length;
        CpuStop stop;
    } faults[] = {
        {0x77, 3, CPU_FETCH},       /* missing disp8 */
        {0xf0, 0x3203, CPU_UNSUPPORTED}, /* register PUSH */
        {0x37, 0x2202, CPU_MEMORY}, /* only source low byte */
        {0x37, 0x3202, CPU_MEMORY}  /* only stack low byte */
    };
    for (unsigned i = 0; i < sizeof faults / sizeof faults[0]; ++i) {
        map = split_map();
        map.length = faults[i].length;
        segment[2] = faults[i].modrm;
        cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        expected = cpu;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == faults[i].stop && !budget);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
    for (unsigned ext = 0; ext < 8; ++ext) {
        if (ext <= 3 || ext == 6)
            continue;
        map = split_map();
        segment[2] = (uint8_t)(7 | (ext << 3));
        cpu = split_cpu;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && !budget);
        check_cpu(&cpu, &split_cpu);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void ss_byte_register(void)
{
    static const struct {
        uint8_t code[4], length;
        const char *ss;
    } cases[] = {
        {{0x36, 0x88, 0x05}, 3, "[Zs]"}, /* [DI],AL */
        {{0x36, 0x88, 0x66, 0}, 4, "[As]"}, /* [BP+0],AH */
        {{0x36, 0x88, 0x3d}, 3, "[Bs]"}, /* [DI],BH */
        {{0x36, 0x88, 0x35}, 3, "[Hs]"}  /* [DI],DH */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[AX] = 0x415a;
        cpu.reg[BX] = 0x4281;
        cpu.reg[DX] = 0x4882;
        Cpu expected = cpu;
        memcpy(segment, cases[i].code, cases[i].length);
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += cases[i].length;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", cases[i].ss);
    }

    Cpu cpu = split_cpu;
    cpu.ss = cpu.cs;
    cpu.reg[DI] = 0xffff;
    memcpy(segment + COM_ENTRY, "\x36\x88\x05", 3);
    segment[0xfffe] = 0xaa;
    segment[0xffff] = 0xbb;
    segment[0] = 0xcc;
    Cpu expected = cpu;
    assert(step(&cpu, limited(com_map, 0xffff)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xbb);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(segment[0xfffe] == 0xaa && segment[0xffff] == 0x34 && segment[0] == 0xcc);

    static const struct {
        uint16_t ss, offset;
        GuestDataMode mode;
    } protected_reads[] = {
        {0x40, 0x4a, GUEST_DISPLAY_UNAVAILABLE},
        {0xffff, 5, GUEST_DOS_DATA}
    };
    for (size_t i = 0; i < sizeof protected_reads / sizeof protected_reads[0]; ++i) {
        cpu = split_cpu;
        cpu.ss = protected_reads[i].ss;
        cpu.reg[DI] = protected_reads[i].offset;
        expected = cpu;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, protected_reads[i].mode)
               == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + COM_ENTRY, "\x36\x88\x05", 3));
    }
}

static void es_byte_register(void)
{
    static const struct {
        uint8_t code[4];
        size_t length;
        CpuStop stop;
        const char *es;
    } cases[] = {
        {{0x26, 0x88, 0x07}, 3, CPU_BUDGET, "[Ze]"}, /* [BX],AL */
        {{0x26, 0x88, 0x66, 0}, 4, CPU_BUDGET, "[Ae]"}, /* [BP+0],AH */
        {{0x26, 0x88, 0x3f}, 3, CPU_BUDGET, "[\x03" "e]"}, /* [BX],BH */
        {{0x26, 0x88, 0x86, 1}, 4, CPU_FETCH, "[Ee]"},
        {{0x26, 0x88, 0xc3}, 3, CPU_UNSUPPORTED, "[Ee]"},
        {{0x26, 0x88, 0x07}, 3, CPU_MEMORY, "[Ee]"}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[AX] = 0x415a;
        cpu.reg[BX] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, cases[i].code, cases[i].length);
        if (cases[i].stop == CPU_FETCH)
            map.length = cases[i].length;
        if (cases[i].stop == CPU_MEMORY)
            map.length = 0x2201;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop && !budget);
        if (cases[i].stop == CPU_BUDGET)
            expected.ip += cases[i].length;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", cases[i].es, "[Ss]");
    }
}

static void es_byte_immediate(void)
{
    static const struct {
        uint8_t code[5];
        size_t length;
        CpuStop stop;
    } cases[] = {
        {{0x26, 0xc6, 0x07, 0}, 4, CPU_BUDGET},
        {{0x26, 0xc6, 0x46, 0, 0xa5}, 5, CPU_BUDGET},
        {{0x26, 0xc6, 0x07}, 3, CPU_FETCH},
        {{0x26, 0xc6, 0x0f, 0}, 4, CPU_UNSUPPORTED},
        {{0x26, 0xc6, 0xc0, 0}, 4, CPU_UNSUPPORTED},
        {{0x26, 0xc6, 0x07, 0}, 4, CPU_MEMORY}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu, expected = cpu;
        cpu.reg[BX] = expected.reg[BX] = 0x301;
        memcpy(segment, cases[i].code, cases[i].length);
        if (cases[i].stop == CPU_FETCH)
            map.length = cases[i].length;
        if (cases[i].stop == CPU_MEMORY)
            map.length = 0x2201;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop && !budget);
        if (cases[i].stop == CPU_BUDGET)
            expected.ip += cases[i].length;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", i == 0 ? "[\0e]" : i == 1 ? "[\xa5" "e]" : "[Ee]", "[Ss]");
    }
}

static void es_segment_load(void)
{
    GuestMemory map = {.bytes = segment, sizeof segment, 0x1ff0, sizeof segment};
    Cpu cpu = split_cpu;
    cpu.cs = cpu.es = 0x0200;
    Cpu expected = cpu;
    memcpy(segment + 0x110, "\x26\x8e\x06\x2c\x00\x26\x8b\x06\x00\x00", 10);
    memcpy(segment + 0x3c, "\xff\x01", 2);
    memcpy(segment, "\x34\x12", 2);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    expected.es = 0x01ff;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    expected.reg[AX] = 0x1234;
    check_cpu(&cpu, &expected);

    map = split_map();
    memcpy(segment, "\x26\x8e\x46\x00", 4); /* Odd BP uses ES, even with distinct SS. */
    cpu = split_cpu;
    expected = cpu;
    expected.ip += 4;
    expected.es = 0x6545; /* Unmapped segment is legal until used. */
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    map = (GuestMemory){.bytes = segment, sizeof segment, 0x10100, sizeof segment};
    cpu = split_cpu;
    cpu.es = 0x1010;
    expected = cpu;
    memcpy(segment, "\x26\x8e\x06\xfe\xff", 5);
    segment[0xfffe] = 0xcd;
    segment[0xffff] = 0xab;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    expected.es = 0xabcd;
    check_cpu(&cpu, &expected);
    cpu.es = 0x1010;
    cpu.ip = 0x100;
    expected = cpu;
    segment[3] = 0xff;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xab);
}

static void es_word_adc_source(void)
{
    static const struct {
        uint16_t left, right, carry, result, flags;
    } cases[] = {
        {0, 0x25de, 0, 0x25de, CPU_FLAG_PF},
        {0, 0x25de, 1, 0x25df, 0},
        {0xffff, 0, 1, 0, 0x055},
        {0x7fff, 0, 1, 0x8000, 0x894},
        {0x8000, 0x8000, 0, 0, 0x845},
        {0x8000, 0xffff, 1, 0x8000, 0x095},
        {0x00ff, 0, 1, 0x0100, 0x014}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x05ee;
        cpu.reg[DX] = cases[i].left;
        cpu.flags = 0xfffe | cases[i].carry;
        Cpu expected = cpu;
        memcpy(segment, "\x26\x13\x57\x0e", 4);
        assert(guest_write16(&map, cpu.es, 0x05fc, cases[i].right));
        assert(guest_write16(&map, cpu.ds, 0x05fc, 0x1234));
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.reg[DX] = cases[i].result;
        expected.flags = 0xf72a | cases[i].flags;
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        uint16_t word;
        assert(guest_read16(&map, cpu.es, 0x05fc, &word) && word == cases[i].right);
        assert(guest_read16(&map, cpu.ds, 0x05fc, &word) && word == 0x1234);
    }

    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        unsigned reg = bp ? BP : BX;
        cpu.reg[reg] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x26\x13\x6e\x00" : "\x26\x13\x1f", bp ? 4 : 3);
        memcpy(segment + 0x2201, "\x02\x01", 2);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 4 : 3;
        expected.reg[reg] = 0x404;
        expected.flags = 0x0202;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[\x02\x01]", "[Ss]");
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.reg[DX] = 0;
    cpu.flags = 0x0203;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\x13\x17\x26\x13\x17", 6);
    memcpy(wide + 0xfffe, "\xff\xff", 2);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0257;
    check_cpu(&cpu, &expected);
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\xff\xff", 2));

    static const uint16_t sources[] = {0x40, 0xffff};
    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.es = sources[i];
        cpu.reg[BX] = i ? 5 : 0x4a;
        cpu.reg[DX] = 0xffff;
        cpu.flags = 0x0203;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\x26\x13\x17", 3);
        assert(step(&cpu, com_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DOS_DATA)
               == (i ? CPU_MEMORY : CPU_BUDGET) && !budget);
        if (!i) {
            expected.ip += 3;
            expected.reg[DX] = 0;
            expected.flags = 0x0257;
        }
        check_cpu(&cpu, &expected);
    }
}

static void absent_coprocessor(void)
{
    for (unsigned op = 0xd8; op <= 0xdf; ++op) {
        for (unsigned byte = 0; byte < 256; ++byte) {
            unsigned mod = byte >> 6;
            unsigned length = mod == 2 || (!mod && (byte & 7) == 6) ? 4 : mod == 1 ? 3 : 2;
            Cpu cpu = split_cpu;
            /* A register escape must work even with no mapped data segments. */
            cpu.ds = cpu.ss = mod == 3 ? 0xffff : cpu.cs;
            Cpu expected = cpu;
            memcpy(segment + COM_ENTRY, "\xd8\0\0\0", 4);
            segment[COM_ENTRY] = op;
            segment[COM_ENTRY + 1] = byte;
            expected.ip += length;
            assert(step(&cpu, com_map) == CPU_BUDGET);
            check_cpu(&cpu, &expected);
        }
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment, "\x9b\xdb\xe3\x9b\xd9\x7e\xfe\x9b\x58\x80\xfc\x03\x75\x01", 14);
    cpu.reg[BP] = 0x303;
    cpu.reg[SP] = 0x301;
    memset(segment + 0x3201, 0, 2);
    expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    static const unsigned lengths[] = {1, 2, 1, 3, 1};
    for (size_t i = 0; i < sizeof lengths / sizeof lengths[0]; ++i) {
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += lengths[i];
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[\0\0]");
    }
    assert(step(&cpu, map) == CPU_BUDGET && !cpu.reg[AX]);
    assert(step(&cpu, map) == CPU_BUDGET);
    assert(step(&cpu, map) == CPU_BUDGET && cpu.ip == 0x10f);

    cpu = split_cpu;
    cpu.reg[BX] = 0xffff;
    memcpy(segment, "\xdf\x07", 2);
    expected = cpu;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    cpu.ds = cpu.cs;
    cpu.reg[BX] = 0xfffe;
    memcpy(segment + COM_ENTRY, "\xd8\x07", 2);
    segment[0xfffe] = 0xab;
    segment[0xffff] = 0xcd;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(segment[0xfffe] == 0xab && segment[0xffff] == 0xcd);
}

static void ds_indirect_jump(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.ip = 0x4f8e;
    cpu.reg[BP] = 0x7df6;
    cpu.reg[SP] = 0x90fc;
    cpu.flags = 0x0246;
    Cpu expected = cpu;
    memcpy(segment + 0x4e8e, "\x3e\xff\x66\x68", 4);
    memcpy(segment + 0x7d5d, "[\x11\x11]", 4);
    memcpy(segment + 0x8d5d, "[\x49\x4c]", 4);
    memcpy(segment + 0x9d5d, "[\x22\x22]", 4);
    memcpy(segment + 0xad5d, "[\x33\x33]", 4);
    map.length = 0xbffe;
    memcpy(segment + 0xbffa, "[SP]", 4);
    segment[0x4b49] = 0x40; /* INC AX, left for the next unit. */
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x4c49;
    check_cpu(&cpu, &expected);
    assert(segment[0x4b49] == 0x40);
    assert(!memcmp(segment + 0x7d5d, "[\x11\x11]", 4));
    assert(!memcmp(segment + 0x8d5d, "[\x49\x4c]", 4));
    assert(!memcmp(segment + 0x9d5d, "[\x22\x22]", 4));
    assert(!memcmp(segment + 0xad5d, "[\x33\x33]", 4));
    assert(!memcmp(segment + 0xbffa, "[SP]", 4));

    /* BP+disp8 selects odd offset 0301h. Bare FF uses SS. */
    static const struct {
        uint8_t bytes[5], length;
        uint16_t ip;
    } forms[] = {
        {{0x3e, 0xff, 0x66, 0x68}, 4, 0x6444},
        {{0x3e, 0xff, 0x26, 1, 3}, 5, 0x6444},
        {{0x2e, 0xff, 0x66, 0x68}, 4, 0x6343},
        {{0xff, 0x66, 0x68}, 3, 0x7353}
    };
    for (size_t i = 0; i < sizeof forms / sizeof forms[0]; ++i) {
        map = split_map();
        map.length = 0x7300;
        cpu = split_cpu;
        cpu.reg[BP] = 0x299;
        expected = cpu;
        memcpy(segment, forms[i].bytes, forms[i].length);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip = forms[i].ip;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    /* The pointer aliases the displacement and jumps into its own low byte. */
    cpu = copy_cpu;
    memcpy(segment + COM_ENTRY, "\x3e\xff\x26\x03\x01", 5);
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = COM_ENTRY + 3;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x3e\xff\x26\x03\x01", 5));

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    memcpy(wide + COM_ENTRY, "\x3e\xff\x27", 3);
    memcpy(wide + 0xfffd, "[\xff\xff]", 4);
    wide[0] = '!';
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 0xffff;
    check_cpu(&cpu, &expected);
    cpu.ip = COM_ENTRY;
    cpu.reg[BX]++;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xff]", 4) && wide[0] == '!');
    cpu.reg[BX] = 0xfffd;
    memcpy(wide + COM_ENTRY, "\x3e\xff\x67\x04", 4);
    memcpy(wide + 1, "\x00\x01", 2);
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.ds = i ? 0xffff : 0x40;
        cpu.reg[BX] = i ? 5 : 0x4a;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\x3e\xff\x27", 3);
        budget = 1;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + COM_ENTRY, "\x3e\xff\x27", 3));
    }
}

static void ds_relative_call(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment, "\x3e\xe8\x50\x25", 4);
    segment[0x2554] = 0xc3;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x2654;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x04\x01]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x104;
    expected.reg[SP] = 0x303;
    check_cpu(&cpu, &expected);

    cpu = split_cpu;
    cpu.ss = cpu.cs;
    cpu.ip = 0xfffc;
    cpu.reg[SP] = 0;
    memcpy(segment + 0xfffc, "\x3e\xe8\xff\xff", 4);
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 0xffff;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(!segment[0xfffe] && !segment[0xffff]);
}

static void ds_and_register(void)
{
    static const struct {
        uint16_t word, mask, result, flags;
    } cases[] = {
        {0xffff, 0x3fff, 0x3fff, 0x0706},
        {0xa55a, 0x96c3, 0x8442, 0x0786},
        {0x5555, 0xaaaa, 0, 0x0746},
        {0x0103, 0x8001, 1, 0x0702}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BP] = 0x2fd;
        cpu.reg[BX] = cases[i].mask;
        cpu.flags = 0x0fd7;
        Cpu expected = cpu;
        memcpy(segment, "\x3e\x21\x5e\x04", 4);
        assert(guest_write16(&map, cpu.ds, 0x301, cases[i].word));
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        uint16_t word;
        assert(guest_read16(&map, cpu.ds, 0x301, &word) && word == cases[i].word);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.flags = cases[i].flags;
        check_cpu(&cpu, &expected);
        char ds[4] = {'[', (char)cases[i].result, (char)(cases[i].result >> 8), ']'};
        check_windows(ds, "[Ee]", "[Ss]");
    }

    /* The same BP supplies both the address and the mask. */
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BP] = 0x2fd;
    memcpy(segment, "\x3e\x21\x6e\x04", 4);
    assert(step(&cpu, map) == CPU_BUDGET);
    assert(cpu.reg[BP] == 0x2fd);
    check_windows("[D\x00]", "[Ee]", "[Ss]");
}

static void ds_word_logic(void)
{
    static const uint8_t pair[] = {0x3e, 0x81, 0x66, 2, 0xff, 0xc7, 0x3e, 9, 0x5e, 2};
    for (unsigned i = 0; i < 2; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BP] = 0x2ff;
        cpu.reg[BX] = 0x3800;
        cpu.flags = 0x0fd7;
        Cpu expected = cpu;
        memcpy(segment, pair, sizeof pair);
        memcpy(segment + 0x1200, i ? "[\x81\xba]" : "[\0\x38]", 4);
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        check_windows(i ? "[\x81\xba]" : "[\0\x38]", "[Ee]", "[Ss]");
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 6;
        expected.flags = i ? 0x0786 : 0x0746;
        check_cpu(&cpu, &expected);
        check_windows(i ? "[\x81\x82]" : "[\0\0]", "[Ee]", "[Ss]");
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.flags = i ? 0x0786 : 0x0706;
        check_cpu(&cpu, &expected);
        check_windows(i ? "[\x81\xba]" : "[\0\x38]", "[Ee]", "[Ss]");
    }

    /* BX is both the address and the OR source. */
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x301;
    memcpy(segment, "\x3e\x09\x1f", 3);
    assert(step(&cpu, map) == CPU_BUDGET);
    check_windows("[Eg]", "[Ee]", "[Ss]");

    /* The destination starts at the high byte of the immediate. */
    cpu = copy_cpu;
    cpu.reg[BP] = COM_ENTRY + 3;
    memcpy(segment + COM_ENTRY, pair, sizeof pair);
    segment[COM_ENTRY + 6] = 0xff;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(!memcmp(segment + COM_ENTRY + 4, "\xff\xc7\xc7\x09", 4));

    for (unsigned op = 0; op < 3; ++op) {
        unsigned length = op ? 4 : 6;
        cpu = copy_cpu;
        cpu.reg[BP] = 0xfffc;
        cpu.reg[BX] = 0x3800;
        memcpy(segment + COM_ENTRY, pair + (op ? 6 : 0), length);
        if (op == 2)
            segment[COM_ENTRY + 1] = 0x21;
        memcpy(segment + COM_ENTRY + length, segment + COM_ENTRY, length);
        memcpy(segment + 0xfffd, "[\x81\xba", 3);
        segment[0] = '!';
        assert(step(&cpu, com_map) == CPU_BUDGET);
        cpu.reg[BP]++;
        Cpu expected = cpu;
        assert(step(&cpu, com_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0xfffd, op == 2 ? "[\0\x38" : op ? "[\x81\xba" : "[\x81\x82", 3));
        assert(segment[0] == '!');

        for (unsigned i = 0; i < 2; ++i) {
            cpu = copy_cpu;
            cpu.ds = i ? 0xffff : 0x40;
            cpu.reg[BP] = i ? 3 : 0x48;
            expected = cpu;
            size_t budget = 1;
            uint8_t value;
            GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
            assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_MEMORY && !budget);
            check_cpu(&cpu, &expected);
        }
    }
}

static void ds_load_word(void)
{
    GuestMemory map = split_map();
    map.length = 0xacfb;
    Cpu cpu = split_cpu;
    cpu.ip = 0x4bc0;
    cpu.reg[BP] = 0x7df6;
    cpu.reg[DX] = 0x3fff;
    cpu.flags = 0x0202;
    Cpu expected = cpu;
    memcpy(segment + 0x4ac0, "\x3e\x8b\x56\x02", 4);
    memcpy(segment + 0x8cf7, "[\0\x38]", 4);
    memcpy(segment + 0x9cf7, "[Ee]", 4);
    memcpy(segment + 0xacf7, "[Ss]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.reg[DX] = 0x3800;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x8cf7, "[\0\x38]", 4));
    assert(!memcmp(segment + 0x9cf7, "[Ee]", 4));
    assert(!memcmp(segment + 0xacf7, "[Ss]", 4));

    /* Use the original base when the destination supplies the address. */
    for (unsigned reg = 0; reg < 8; ++reg) {
        map = split_map();
        cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        expected = cpu;
        uint8_t rm = reg == SI ? 4 : reg == DI ? 5 : reg == BP ? 6 : 7;
        memcpy(segment, "\x3e\x8b\x40\0", 4);
        segment[2] |= (reg << 3) | rm;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.reg[reg] = 0x6444;
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\x8b\x56\0\x26\x8b\x56\0\x36\x8b\x56\0\x3e\x8b\x16\x01\x03", 16);
    static const uint16_t words[] = {0x7353, 0x6545, 0x7353, 0x6444};
    static const uint8_t lengths[] = {3, 4, 4, 5};
    for (unsigned i = 0; i < 4; ++i) {
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += lengths[i];
        expected.reg[DX] = words[i];
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    memcpy(wide + COM_ENTRY, "\x3e\x8b\x07\x3e\x8b\x47\x01", 7);
    memcpy(wide + 0xfffd, "[\x81\xab]", 4);
    wide[0] = '!';
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.reg[AX] = 0xab81;
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x81\xab]", 4) && wide[0] == '!');

    cpu = copy_cpu;
    cpu.ds = 0x40;
    cpu.reg[BP] = 0x48;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x3e\x8b\x56\x02", 4);
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.reg[DX] = 0;
    check_cpu(&cpu, &expected);
    cpu = copy_cpu;
    cpu.ds = 0xffff;
    cpu.reg[BP] = 3;
    expected = cpu;
    budget = 1;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DOS_DATA)
           == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
}

static void ds_store_word(void)
{
    for (unsigned byte = 0xc0; byte <= 0xff; ++byte) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        segment[0] = 0x3e;
        segment[1] = 0x89;
        segment[2] = (uint8_t)byte;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && !budget && value == 0x3e);
        check_cpu(&cpu, &split_cpu);
    }

    for (unsigned reg = 0; reg < 8; ++reg) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BP] = 0x299;
        cpu.reg[DX] = 0x4bb1;
        Cpu expected = cpu;
        memcpy(segment, "\x3e\x89\x46\x68", 4);
        segment[2] |= reg << 3;
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        char ds[4] = {'[', (char)cpu.reg[reg], (char)(cpu.reg[reg] >> 8), ']'};
        check_windows(ds, "[Ee]", "[Ss]");
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BP] = 0xfffe;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\x3e\x89\x6e\0\x3e\x89\x6e\x01", 8);
    memcpy(segment + 0xfffd, "[..", 3);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xfffd, "[\xfe\xff", 3));
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xfffd, "[\xfe\xff", 3));

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.ds = i ? 0xffff : 0x40;
        cpu.reg[BX] = i ? 5 : 0x4a;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\x3e\x89\x07", 3);
        size_t budget = 1;
        uint8_t value;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
    }
}

static void ds_immediate_word(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x3e\xc7\x46\x00\x00\x00\x3e\xc7\x46\xfe\xcd\xab", 12);
    for (unsigned i = 1; i <= 2; ++i) {
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += 6;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x3200, "[Ss]", 4));
    }
    assert(!memcmp(segment + 0x11ff, "\xcd\xab\0\0]", 5));
}

static void cs_or_byte(void)
{
    GuestMemory map = split_map();
    map.length = 0x78f7;
    Cpu cpu = split_cpu;
    cpu.ip = 0x4bca;
    cpu.reg[BX] = 1;
    cpu.reg[DX] = 0x3800;
    cpu.flags = 0x0206;
    Cpu expected = cpu;
    memcpy(segment + 0x4aca, "\x2e\x0a\xb7\xf4\x49", 5);
    memcpy(segment + 0x48f4, "[@]", 3);
    memcpy(segment + 0x58f4, "[\0]", 3);
    memcpy(segment + 0x68f4, "[\0]", 3);
    memcpy(segment + 0x78f4, "[\0]", 3);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.reg[DX] = 0x7800;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x48f4, "[@]", 3));
    for (unsigned i = 1; i <= 3; ++i)
        assert(!memcmp(segment + 0x48f4 + i * 0x1000, "[\0]", 3));

    static const struct {
        uint8_t left, right, result;
        uint16_t flags;
    } cases[] = {
        {0, 0, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {1, 0x80, 0x81, CPU_FLAG_SF | CPU_FLAG_PF},
        {0x80, 0, 0x80, CPU_FLAG_SF},
        {0x38, 0x40, 0x78, CPU_FLAG_PF},
        {0x0f, 0xf0, 0xff, CPU_FLAG_SF | CPU_FLAG_PF}
    };
    for (unsigned dest = 0; dest < 8; ++dest) {
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            map = split_map();
            cpu = split_cpu;
            cpu.flags = i & 1 ? 0x0602 : 0xffff;
            unsigned reg = dest & 3, shift = dest >= 4 ? 8 : 0;
            unsigned mask = 0xffu << shift;
            cpu.reg[reg] = (cpu.reg[reg] & ~mask) | ((unsigned)cases[i].left << shift);
            /* BX is also the destination for BL and BH. */
            uint16_t disp = (uint16_t)(0x301 - cpu.reg[BX]);
            memcpy(segment, "\x2e\x0a\x87\0\0", 5);
            segment[2] |= dest << 3;
            assert(guest_write16(&map, cpu.cs, 0x103, disp));
            segment[0x201] = cases[i].right;
            expected = cpu;
            expected.reg[reg] = (cpu.reg[reg] & ~mask) | ((unsigned)cases[i].result << shift);
            expected.flags = (cpu.flags & ~0x08d5u) | cases[i].flags;
            expected.ip += 5;
            assert(step(&cpu, map) == CPU_BUDGET);
            check_cpu(&cpu, &expected);
            char cs[4] = {'[', (char)cases[i].right, 'c', ']'};
            assert(!memcmp(segment + 0x200, cs, 4));
            assert(!memcmp(segment + 0x1200, "[Dd]", 4));
            assert(!memcmp(segment + 0x2200, "[Ee]", 4));
            assert(!memcmp(segment + 0x3200, "[Ss]", 4));
        }
    }

    cpu = split_cpu;
    map = split_map();
    cpu.reg[AX] = 0x1200;
    memcpy(segment, "\x2e\x0a\x46\0\x0a\x46\0", 7);
    assert(step(&cpu, map) == CPU_BUDGET && cpu.reg[AX] == 0x1243);
    assert(step(&cpu, map) == CPU_BUDGET && cpu.reg[AX] == 0x1253);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    cpu = copy_cpu;
    cpu.reg[DI] = 0xffff;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x2e\x0a\x25", 3);
    segment[0xffff] = 0x80;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.reg[AX] = 0x8001;
    expected.flags = 0x0282;
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x80);

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.cs = i ? 0xf000 : 0x40;
        cpu.reg[BX] = i ? 0xfff5 : 0x4a;
        expected = cpu;
        uint8_t code[] = {0x2e, 0x0a, 0x07};
        GuestMemory window = {.bytes = code, sizeof code, cpu.cs * 16ul + COM_ENTRY, sizeof code};
        assert(step(&cpu, window) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        budget = 1;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &window, &budget, &value, mode) == CPU_BUDGET && !budget);
        expected.ip += 3;
        expected.flags = 0x0202;
        check_cpu(&cpu, &expected);
        assert(!memcmp(code, "\x2e\x0a\x07", 3));
    }
}

static void cs_word_compare(void)
{
    static const struct {
        uint16_t left, right, flags;
    } cases[] = {
        {0x73, 0x73, 0x044}, {0, 1, 0x095}, {0x8000, 1, 0x814},
        {0x7fff, 0xffff, 0x885}, {0xffff, 0, 0x084}
    };
    for (unsigned reg = 0; reg < 8; ++reg) {
        for (unsigned carry = 0; carry <= 1; ++carry) {
            for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
                GuestMemory map = split_map();
                Cpu cpu = split_cpu;
                cpu.reg[reg] = cases[i].left;
                cpu.flags = 0x0ad6 | carry;
                Cpu expected = cpu;
                memcpy(segment, "\x2e\x3b\x06\x01\x03", 5);
                segment[2] |= reg << 3;
                assert(guest_write16(&map, cpu.cs, 0x301, cases[i].right));
                assert(step(&cpu, map) == CPU_BUDGET);
                expected.ip += 5;
                expected.flags = 0x202 | cases[i].flags;
                check_cpu(&cpu, &expected);
                uint16_t word;
                assert(guest_read16(&map, cpu.cs, 0x301, &word) && word == cases[i].right);
                assert(!memcmp(segment + 0x1200, "[Dd]", 4));
                assert(!memcmp(segment + 0x3200, "[Ss]", 4));
            }
        }
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x73;
    cpu.reg[BX] = 0x301;
    memcpy(segment, "\x2e\x3b\x07\x74\x01\x90\x2e\x3b\x46\0\x74\x01", 12);
    assert(guest_write16(&map, cpu.cs, 0x301, 0x73));
    Cpu expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x246;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET && cpu.ip == 0x106);
    assert(guest_write16(&map, cpu.cs, 0x301, 0x74));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x10a;
    expected.flags = 0x297;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET && cpu.ip == 0x10c);
    assert(!memcmp(segment + 0x1200, "[Dd]", 4));
    assert(!memcmp(segment + 0x3200, "[Ss]", 4));

    cpu = split_cpu;
    cpu.reg[BX] = 0xfffe;
    memcpy(segment + 0x100, "\x2e\x3b\x07\x2e\x3b\x07", 6);
    assert(guest_write16(&com_map, cpu.cs, 0xfffe, cpu.reg[AX]));
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x246;
    check_cpu(&cpu, &expected);
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
}

static void cs_memory_arithmetic(void)
{
    static const struct {
        uint8_t code[6], length;
        uint16_t before, after, ax, result, flags;
    } cases[] = {
        {{0x2e, 0x88, 0x16, 1, 3}, 5, 0x1256, 0x1203, 0, 0, 0x8d5},
        {{0x2e, 0x38, 0x07}, 3, 0xab80, 0xab80, 0x01, 0x01, 0x810},
        {{0x2e, 0x38, 0x07}, 3, 0xab00, 0xab00, 0x01, 0x01, 0x095},
        {{0x2e, 0x3a, 6, 1, 3}, 5, 0xab01, 0xab01, 0x80, 0x80, 0x810},
        {{0x2e, 0x83, 6, 1, 3, 2}, 6, 0x7ffe, 0x8000, 0, 0, 0x894},
        {{0x2e, 0x83, 0x3e, 1, 3, 0xff}, 6, 0, 0, 0, 0, 0x011},
        {{0x2e, 0xff, 0x06, 1, 3}, 5, 0xffff, 0, 0, 0, 0x055},
        {{0x2e, 0xff, 0x0e, 1, 3}, 5, 0, 0xffff, 0, 0, 0x095},
        {{0x2e, 0x03, 0x46, 0}, 4, 1, 1, 0xffff, 0, 0x055},
        {{0x2e, 0x2b, 7}, 3, 1, 1, 0x8000, 0x7fff, 0x814}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[AX] = cases[i].ax;
        cpu.reg[BX] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, cases[i].code, cases[i].length);
        assert(guest_write16(&map, cpu.cs, 0x301, cases[i].before));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += cases[i].length;
        expected.flags = 0x202 | cases[i].flags;
        expected.reg[AX] = cases[i].result;
        check_cpu(&cpu, &expected);
        uint16_t word;
        assert(guest_read16(&map, cpu.cs, 0x301, &word) && word == cases[i].after);
        assert(!memcmp(segment + 0x1200, "[Dd]", 4));
        assert(!memcmp(segment + 0x3200, "[Ss]", 4));
    }
}

static void es_byte_add_source(void)
{
    static const struct {
        uint8_t left, right, result;
        uint16_t flags;
    } cases[] = {
        {0, 0, 0, 0x044}, {0, 1, 1, 0},
        {0x0f, 1, 0x10, 0x010}, {0x7f, 1, 0x80, 0x890},
        {0x80, 0x80, 0, 0x845}, {0xff, 1, 0, 0x055},
        {0x7f, 0xff, 0x7e, 0x015}, {0x80, 2, 0x82, 0x084}
    };
    for (unsigned dest = 0; dest < 8; ++dest) {
        unsigned reg = dest & 3u;
        unsigned shift = dest >= 4 ? 8 : 0;
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.flags = i & 1 ? 0x0202 : 0xffff;
            cpu.reg[reg] = (cpu.reg[reg] & ~(0xffu << shift)) | (cases[i].left << shift);
            Cpu expected = cpu;
            segment[0] = 0x26;
            segment[1] = 0x02;
            segment[2] = (dest << 3) | 4; /* [SI], including 26 02 04 */
            segment[0x2201] = cases[i].right;
            size_t budget = 0;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 3;
            expected.reg[reg] = (expected.reg[reg] & ~(0xffu << shift)) | (cases[i].result << shift);
            expected.flags = (expected.flags & ~0x08d5u) | cases[i].flags;
            check_cpu(&cpu, &expected);
            assert(segment[0x2201] == cases[i].right);
            segment[0x2201] = 'E';
            check_windows("[Dd]", "[Ee]", "[Ss]");
        }
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment, "\x26\x02\x7e\x00", 4); /* BH,[BP] ignores SS and incoming CF */
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.reg[BX] = 0x4504;
    expected.flags = expected.flags & ~0x08d5u;
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    cpu = split_cpu;
    cpu.es = cpu.cs;
    cpu.reg[SI] = 0xffff;
    cpu.reg[AX] = 0x5a01;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\x02\x04\x26\x02\x44\x01", 7);
    segment[0xffff] = 0xff;
    segment[0] = 3;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0x5a00;
    expected.flags = (expected.flags & ~0x08d5u) | 0x055;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[AX] = 0x5a03;
    expected.flags = (expected.flags & ~0x08d5u) | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xff && segment[0] == 3);

    cpu = split_cpu;
    cpu.es = 0x40;
    cpu.reg[SI] = 0x4a;
    cpu.reg[AX] = 0xc300;
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 3;
    expected.flags = (expected.flags & ~0x08d5u) | CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
}

static void es_word_add_source(void)
{
    static const struct {
        uint16_t left, right, result, flags;
    } cases[] = {
        {0, 0x00f8, 0x00f8, 0},     /* F8h has odd parity */
        {0x7fff, 1, 0x8000, 0x894}, /* overflow without carry */
        {0x8000, 0x8000, 0, 0x845}, /* carry and overflow */
        {0xffff, 1, 0, 0x055},      /* carry without overflow */
        {0x00ff, 1, 0x0100, 0x014}, /* PF reflects only the low byte */
        {0x8001, 1, 0x8002, 0x080}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned carry = 0; carry < 2; ++carry) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[AX] = cases[i].left;
            cpu.reg[SI] = 0x2e3;
            cpu.flags = carry ? 0xffff : 0x0202;
            Cpu expected = cpu;
            memcpy(segment, "\x26\x03\x44\x1e", 4);
            assert(guest_write16(&map, cpu.es, 0x301, cases[i].right));
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 4;
            expected.reg[AX] = cases[i].result;
            expected.flags = (carry ? 0xf72a : 0x0202) | cases[i].flags;
            check_cpu(&cpu, &expected);
            uint16_t word;
            assert(guest_read16(&map, cpu.es, 0x301, &word) && word == cases[i].right);
            assert(segment[0x2200] == '[' && segment[0x2203] == ']');
            assert(!memcmp(segment + 0x1200, "[Dd]", 4));
            assert(!memcmp(segment + 0x3200, "[Ss]", 4));
        }
    }

    /* The original destination register also selects the source address. */
    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        unsigned reg = bp ? BP : BX;
        cpu.reg[reg] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x26\x03\x6e\x00" : "\x26\x03\x1f", bp ? 4 : 3);
        memcpy(segment + 0x2201, "\x02\x01", 2);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 4 : 3;
        expected.reg[reg] = 0x403;
        expected.flags = 0x0206;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[\x02\x01]", "[Ss]");
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.reg[AX] = 1;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\x03\x07\x26\x03\x07", 6);
    memcpy(wide + 0xfffe, "\xff\xff", 2);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0;
    expected.flags = 0x0257;
    check_cpu(&cpu, &expected);
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\xff\xff", 2));
}

static void es_word_subtract(void)
{
    static const struct {
        uint16_t left, right, result, flags;
    } cases[] = {
        {0x0016, 0x0016, 0, 0x044}, /* 26 2B 07 */
        {0, 1, 0xffff, 0x095},
        {0x8000, 1, 0x7fff, 0x814},
        {0x7fff, 0xffff, 0x8000, 0x885},
        {0x0100, 0x00ff, 1, 0x010}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[AX] = cases[i].left;
        cpu.flags = 0xffff; /* SUB ignores carry. */
        Cpu expected = cpu;
        memcpy(segment, "\x26\x2b\x07", 3);
        assert(guest_write16(&map, cpu.es, cpu.reg[BX], cases[i].right));
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 3;
        expected.reg[AX] = cases[i].result;
        expected.flags = 0xf72a | cases[i].flags;
        check_cpu(&cpu, &expected);
        uint16_t source;
        assert(guest_read16(&map, cpu.es, cpu.reg[BX], &source) && source == cases[i].right);
    }

    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        unsigned reg = bp ? BP : BX;
        cpu.reg[reg] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x26\x2b\x6e\x00" : "\x26\x2b\x1f", bp ? 4 : 3);
        memcpy(segment + 0x2201, "\x02\x03", 2);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 4 : 3;
        expected.reg[reg] = 0xffff;
        expected.flags = 0x0297;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[\x02\x03]", "[Ss]");
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.reg[AX] = 0x8016;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\x2b\x07", 3);
    memcpy(wide + 0xfffe, "\x16\x80", 2);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    memcpy(wide + cpu.ip, "\x26\x2b\x07", 3);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x16\x80", 2));
}

static void ss_subtract_word(void)
{
    static const struct {
        uint16_t ax, word, result, flags;
    } cases[] = {
        {0x45c8, 0x45c8, 0, 0x044},
        {0x8000, 1, 0x7fff, 0x814},
        {0x7fff, 0xffff, 0x8000, 0x885},
        {0, 1, 0xffff, 0x095}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        map.length = sizeof segment;
        Cpu cpu = split_cpu;
        cpu.reg[AX] = cases[i].ax;
        cpu.flags = i ? 0x0ed7 : 0x0202;
        Cpu expected = cpu;
        memcpy(segment, "\x36\x2b\x06\x84\x7b", 5);
        assert(guest_write16(&map, cpu.ss, 0x7b84, cases[i].word));
        assert(guest_write16(&map, cpu.ds, 0x7b84, 2));
        assert(guest_write16(&map, cpu.es, 0x7b84, 3));
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 5;
        expected.flags = (expected.flags & ~0x8d5) | cases[i].flags;
        expected.reg[AX] = cases[i].result;
        check_cpu(&cpu, &expected);
        uint16_t word;
        assert(guest_read16(&map, cpu.ss, 0x7b84, &word) && word == cases[i].word);
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x36\x2b\x6e\0", 4);
    assert(guest_write16(&map, cpu.ss, cpu.reg[BP], 1));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[BP] = 0x300;
    expected.flags = 0x206;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x01\x00]");

    /* Bare SUB selects DS, ES SUB selects ES and SS CMP preserves AX. */
    cpu = split_cpu;
    cpu.reg[BX] = 0x301;
    expected = cpu;
    memcpy(segment, "\x2b\x07\x26\x2b\x07\x36\x3b\x07", 8);
    assert(guest_write16(&map, cpu.ds, 0x301, 0x1233));
    assert(guest_write16(&map, cpu.es, 0x301, 1));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 1;
    expected.flags = 0x202;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0;
    expected.flags = 0x246;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x297;
    check_cpu(&cpu, &expected);

    cpu = copy_cpu;
    cpu.reg[AX] = 2;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x36\x2b\x06\xfe\xff\x36\x2b\x06\xff\xff", 10);
    memcpy(wide + 0xfffe, "\x01\x00!", 3);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 5;
    expected.reg[AX] = 1;
    expected.flags = 0x202;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x01\x00!", 3));
}

static void ss_compare_register_word(void)
{
    static const struct {
        uint16_t dx, word, flags;
    } cases[] = {
        {0, 10, 0x095}, {10, 0, 0x004}, {10, 10, 0x044},
        {0x8000, 1, 0x814}, {0x7fff, 0xffff, 0x885}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        cpu.reg[DX] = cases[i].dx;
        cpu.flags = i & 1 ? 0x0ed7 : 0x0602;
        Cpu expected = cpu;
        memcpy(segment, "\x36\x3b\x17\x72\x07", 5);
        assert(guest_write16(&map, cpu.ss, 0x301, cases[i].word));
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 3;
        expected.flags = 0x602 | cases[i].flags;
        check_cpu(&cpu, &expected);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += (cases[i].flags & CPU_FLAG_CF) ? 9 : 2;
        check_cpu(&cpu, &expected);
        uint16_t word;
        assert(guest_read16(&map, cpu.ss, 0x301, &word) && word == cases[i].word);
        assert(!memcmp(segment + 0x1200, "[Dd]", 4));
        assert(!memcmp(segment + 0x2200, "[Ee]", 4));
        assert(segment[0x3200] == '[' && segment[0x3203] == ']');
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment, "\x36\x3b\x6e\0", 4); /* CMP BP,SS:[BP+0] */
    assert(guest_write16(&map, cpu.ss, cpu.reg[BP], cpu.reg[BP]));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x246;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x01\x03]");

    cpu = copy_cpu;
    cpu.reg[DX] = 0x8135;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x36\x3b\x16\xfe\xff\x36\x3b\x16\xff\xff", 10);
    memcpy(wide + 0xfffe, "\x35\x81!", 3);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x246;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x35\x81!", 3));
}

static void ss_compare_immediate_word(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.ip = 0xc7d3;
    Cpu expected = cpu;
    memcpy(segment + 0xc6d3, "\x36\x81\x3e\x90\x7b\x4a\x85\x76\x10", 9);
    map.length = 0xc6dc;
    memcpy(segment + 0x8a8f, "[Dd]", 4);
    memcpy(segment + 0x9a8f, "[Ee]", 4);
    memcpy(segment + 0xaa8f, "[\x4a\x85]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 7;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    map.length += 0x11;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0xc7ec;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x8a8f, "[Dd]", 4));
    assert(!memcmp(segment + 0x9a8f, "[Ee]", 4));
    assert(!memcmp(segment + 0xaa8f, "[\x4a\x85]", 4));

    static const struct {
        uint16_t word, immediate, flags;
    } cases[] = {
        {0x8549, 0x854a, 0x095},
        {0x854b, 0x854a, 0},
        {0x8000, 1, 0x814},
        {0x7fff, 0x8000, 0x885},
        {0xff80, 0x0080, 0x084},
        {0xff80, 0xff80, 0x044}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        map = split_map();
        cpu = split_cpu;
        cpu.flags = i & 1 ? 0x0602 : 0x0ed7;
        expected = cpu;
        memcpy(segment, "\x36\x81\x7e\0\0\0\x76\x10", 8);
        assert(guest_write16(&map, cpu.cs, 0x104, cases[i].immediate));
        assert(guest_write16(&map, cpu.ss, 0x301, cases[i].word));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += 6;
        expected.flags = 0x602 | cases[i].flags;
        check_cpu(&cpu, &expected);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += (cases[i].flags & (CPU_FLAG_CF | CPU_FLAG_ZF)) ? 18 : 2;
        check_cpu(&cpu, &expected);
        char ss[4] = {'[', (char)cases[i].word, (char)(cases[i].word >> 8), ']'};
        check_windows("[Dd]", "[Ee]", ss);
    }

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    memcpy(wide + COM_ENTRY, "\x36\x81\x3f\x4a\x85\x36\x81\x7f\x01\x4a\x85", 11);
    memcpy(wide + 0xfffd, "[\x4a\x85]", 4);
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected = cpu;
    assert(expected.ip == COM_ENTRY + 5 && expected.flags == 0x0246);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x4a\x85]", 4) && wide[0] == '!');
}

static void ss_compare_signed_byte(void)
{
    static const struct {
        uint16_t word;
        uint8_t immediate;
        uint16_t flags;
    } cases[] = {
        {0, 0, 0x044}, {0, 0x80, 0x001}, {0, 0xff, 0x011},
        {0x8000, 0x7f, 0x814}, {0x7fff, 0xff, 0x885}, {0xff80, 0x80, 0x044}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        map.length = 0xa500;
        Cpu cpu = split_cpu;
        cpu.flags = i & 1 ? 0x0602 : 0x0ed7;
        Cpu expected = cpu;
        memcpy(segment, "\x36\x83\x3e\x78\x74\0\x75\x5f", 8);
        segment[5] = cases[i].immediate;
        assert(guest_write16(&map, cpu.ss, 0x7478, cases[i].word));
        assert(guest_write16(&map, cpu.ds, 0x7478, 0xaaaa));
        assert(guest_write16(&map, cpu.es, 0x7478, 0xbbbb));
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 6;
        expected.flags = 0x602 | cases[i].flags;
        check_cpu(&cpu, &expected);
        uint16_t word;
        assert(guest_read16(&map, cpu.ss, 0x7478, &word) && word == cases[i].word);
        assert(guest_read16(&map, cpu.ds, 0x7478, &word) && word == 0xaaaa);
        assert(guest_read16(&map, cpu.es, 0x7478, &word) && word == 0xbbbb);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += cases[i].flags & CPU_FLAG_ZF ? 2 : 0x61;
        check_cpu(&cpu, &expected);
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment, "\x36\x83\x7e\0\xff", 5);
    assert(guest_write16(&map, cpu.ss, cpu.reg[BP], 0xffff));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x246;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\xff\xff]");

    cpu = copy_cpu;
    memcpy(segment + COM_ENTRY, "\x36\x83\x3e\xfe\xff\x80\x36\x83\x3e\xff\xff\0", 12);
    memcpy(segment + 0xfffe, "\x80\xff", 2);
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 6;
    expected.flags = 0x246;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xfffe, "\x80\xff", 2));
}

static void es_register_compare_word(void)
{
    static const struct {
        uint16_t left, right, flags;
    } cases[] = {
        {0x2002, 0x2000, 0}, {0x2000, 0x2002, 0x091},
        {0, 0, 0x044}, {0x8000, 1, 0x814}, {0x7fff, 0xffff, 0x885}
    };
    for (unsigned rm = 0; rm < 8; ++rm) {
        for (unsigned reg = 0; reg < 8; ++reg) {
            for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
                GuestMemory map = limited(split_map(), 5);
                Cpu cpu = split_cpu;
                cpu.es = 0xffff;
                cpu.reg[rm] = cases[i].left;
                cpu.reg[reg] = cases[i].right;
                cpu.flags = i & 1 ? 0x0602 : 0x0ed7;
                Cpu expected = cpu;
                uint8_t code[] = {0x26, 0x39, (uint8_t)(0xc0 | reg << 3 | rm), 0x73, 3};
                memcpy(segment, code, sizeof code);
                size_t budget = 0;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                budget = 1;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                expected.ip += 3;
                expected.flags = 0x602 | (rm == reg ? 0x044 : cases[i].flags);
                check_cpu(&cpu, &expected);
                map = split_map();
                assert(step(&cpu, map) == CPU_BUDGET);
                expected.ip += expected.flags & CPU_FLAG_CF ? 2 : 5;
                check_cpu(&cpu, &expected);
                assert(!memcmp(segment, code, sizeof code));
                check_windows("[Dd]", "[Ee]", "[Ss]");
            }
        }
    }
}

static void es_memory_compare_word(void)
{
    static const struct {
        uint16_t memory, reg, flags;
        unsigned taken;
    } cases[] = {
        {0, 1, 0x095, 1},            /* borrow, negative */
        {1, 1, 0x044, 0},            /* equal, even parity */
        {0x8000, 1, 0x814, 1},       /* overflow without borrow */
        {0x7fff, 0xffff, 0x885, 0},  /* borrow and overflow */
        {0x0100, 0x00ff, 0x010, 0}   /* odd parity */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned carry = 0; carry < 2; ++carry) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[BX] = 0x2f5;
            cpu.reg[AX] = cases[i].reg;
            cpu.flags = 0xfffe | carry;
            Cpu expected = cpu;
            memcpy(segment, "\x26\x39\x47\x0c\x7c\x03", 6); /* CMP ES:[BX+12],AX; JL */
            assert(guest_write16(&map, cpu.es, 0x301, cases[i].memory));
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 4;
            expected.flags = 0xf72a | cases[i].flags;
            check_cpu(&cpu, &expected);
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += cases[i].taken ? 5 : 2;
            check_cpu(&cpu, &expected);
            uint16_t word;
            assert(guest_read16(&map, cpu.es, 0x301, &word) && word == cases[i].memory);
            assert(!memcmp(segment + 0x1200, "[Dd]", 4));
            assert(!memcmp(segment + 0x3200, "[Ss]", 4));
        }
    }

    /* Same operand pair, reversed order. BX and BP also supply the address. */
    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        unsigned reg = bp ? BP : BX;
        cpu.reg[reg] = 0x301;
        Cpu expected = cpu;
        memcpy(segment + 0x2201, "\x00\x03", 2);
        if (bp)
            memcpy(segment, "\x26\x39\x6e\x00\x26\x3b\x6e\x00", 8);
        else
            memcpy(segment, "\x26\x39\x1f\x26\x3b\x1f", 6);
        for (unsigned reverse = 0; reverse < 2; ++reverse) {
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += bp ? 4 : 3;
            expected.flags = reverse ? 0x0202 : 0x0297;
            check_cpu(&cpu, &expected);
            check_windows("[Dd]", "[\0\x03]", "[Ss]");
        }
    }
}

static void es_word_compare(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x2fb;
    cpu.reg[DX] = 0;
    Cpu expected = cpu;
    memcpy(segment, "\x26\x3b\x57\x06\x73\x03", 6); /* CMP DX,ES:[BX+6]; JAE */
    memcpy(segment + 0x2201, "\0\0", 2);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\0\0]", "[Ss]");

    static const struct {
        uint16_t left, right, flags;
    } cases[] = {
        {0, 1, 0x095},            /* FFFFh with borrow */
        {0x8000, 1, 0x814},       /* 7FFFh, signed overflow */
        {0x7fff, 0xffff, 0x885},  /* 8000h, borrow and overflow */
        {0x0100, 0x00ff, 0x010}   /* 0001h, odd parity */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        map = split_map();
        cpu = split_cpu;
        cpu.reg[DX] = cases[i].left;
        cpu.flags = 0xffff;
        expected = cpu;
        memcpy(segment, "\x26\x3b\x56\x00", 4); /* DX,ES:[BP+0], odd offset */
        assert(guest_write16(&map, cpu.es, cpu.reg[BP], cases[i].right));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += 4;
        expected.flags = 0xf72a | cases[i].flags;
        check_cpu(&cpu, &expected);
        uint16_t source;
        assert(guest_read16(&map, cpu.es, cpu.reg[BP], &source) && source == cases[i].right);
        assert(!memcmp(segment + 0x1200, "[Dd]", 4));
        assert(!memcmp(segment + 0x3200, "[Ss]", 4));
    }

    static const uint8_t ops[] = {0x39, 0x3b};
    for (size_t i = 0; i < sizeof ops; ++i) {
        cpu = copy_cpu;
        cpu.reg[BX] = 0xfffe;
        cpu.reg[DX] = 0x8016;
        expected = cpu;
        memcpy(wide + COM_ENTRY, "\x26\x3b\x17", 3);
        wide[COM_ENTRY + 1] = ops[i];
        memcpy(wide + 0xfffe, "\x16\x80", 2);
        assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
        expected.ip += 3;
        expected.flags = 0x0246;
        check_cpu(&cpu, &expected);
        cpu.reg[BX] = 0xffff;
        expected = cpu;
        memcpy(wide + cpu.ip, wide + COM_ENTRY, 3);
        assert(step(&cpu, wide_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + 0xfffe, "\x16\x80", 2));
    }
}

static void es_word_reads(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x2ff;
    Cpu expected = cpu;
    memcpy(segment, "\x26\x8b\x47\x02\x26\x0b\x47\x04", 8);
    memcpy(segment + 0x2201, "\x01\x00\x00\x80", 4);
    uint8_t value;
    for (unsigned step = 0; step < 2; ++step) {
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.reg[AX] = step ? 0x8001 : 1;
        if (step)
            expected.flags = 0x0282; /* IF, SF, odd low-byte parity, reserved bit */
        check_cpu(&cpu, &expected);
    }
    assert(!memcmp(segment + 0x2201, "\x01\x00\x00\x80", 4));

    static const uint8_t ops[] = {0x03, 0x0b, 0x2b, 0x39, 0x3b, 0x8b};
    for (size_t i = 0; i < sizeof ops; ++i) {
        uint8_t op = ops[i];
        cpu = split_cpu;
        cpu.reg[CX] = 0;
        expected = cpu;
        memcpy(segment, "\x26\x00\x4e\x00", 4); /* CX,ES:[BP+0] */
        segment[1] = (uint8_t)op;
        segment[0x2201] = 0;
        segment[0x2202] = 0;
        for (unsigned length = 1; length <= 3; ++length) {
            map.length = length;
            size_t budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
            check_cpu(&cpu, &expected);
        }
        map.length = 0x2202;
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        map.length = 0x3203;
        if (op != 0x39) { /* Only 26 39 accepts a register destination here. */
            segment[2] = 0xc8;
            budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && !budget);
            check_cpu(&cpu, &expected);
        }
        segment[2] = 0x4e;
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        if (op != 0x8b)
            expected.flags = 0x0246; /* zero and even parity */
        check_cpu(&cpu, &expected);
    }
}

static void es_cmp_word(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.flags = 0x0202 | CPU_FLAG_CF | CPU_FLAG_SF | CPU_FLAG_ZF;
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value = 0;
    /* CMP word [ES:DI],1; CMP word [DI],1. Both immediates use 81, not 83. */
    memcpy(segment, "\x26\x81\x3d\x01\x00\x81\x3d\x01\x00", 9);
    memcpy(segment + 0x1201, "\x01\x00", 2);
    memcpy(segment + 0x2201, "\x00\x80", 2);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.flags = 0x0202 | CPU_FLAG_OF | CPU_FLAG_AF | CPU_FLAG_PF; /* 7FFFh */
    check_cpu(&cpu, &expected);
    check_windows("[\x01\x00]", "[\x00\x80]", "[Ss]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0202 | CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
    check_windows("[\x01\x00]", "[\x00\x80]", "[Ss]");
}

static void es_cmp_byte(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x5345; /* AH = 'S', AL = 'E' */
    Cpu expected = cpu;
    /* CMP [ES:BP],AH; CMP [BP],AH. 'E' - 'S' = F2h, then equality via SS. */
    memcpy(segment, "\x26\x38\x66\x00\x38\x66\x00", 7);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0202 | CPU_FLAG_CF | CPU_FLAG_SF;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0202 | CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
}

static void es_cmp_register_first(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x0100;
    cpu.reg[BX] = 0;
    Cpu expected = cpu;
    memcpy(segment, "\x26\x3a\x07\x74\x01\xf4\x90", 7);
    segment[0x1f00] = 0;
    segment[0xf00] = 1;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(segment[0x1f00] == 0 && segment[0xf00] == 1);

    cpu = split_cpu;
    cpu.reg[AX] = 0x805a;
    expected = cpu;
    memcpy(segment, "\x26\x3a\x66\x00", 4);
    segment[0x2201] = 1;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0202 | CPU_FLAG_OF | CPU_FLAG_AF; /* 80h - 1 = 7Fh */
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\x01" "e]", "[Ss]");

    cpu = copy_cpu;
    cpu.reg[BX] = 0xffff;
    cpu.reg[AX] = 0x0100;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\x3a\x07", 3);
    segment[0xffff] = 1;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0202 | CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_SF;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 1);
}

static void es_cmp_immediate_byte(void)
{
    for (unsigned byte = 0; byte <= 1; ++byte) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, "\x26\x80\x3f\x00\x75\x02", 6); /* CMP ES:[BX],0; JNE +2 */
        segment[0x2201] = (uint8_t)byte;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += 4;
        expected.flags = 0x0202 | (byte ? 0 : CPU_FLAG_ZF | CPU_FLAG_PF);
        check_cpu(&cpu, &expected);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += byte ? 4 : 2;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", byte ? "[\x01" "e]" : "[\0e]", "[Ss]");
    }

    static const struct {
        uint8_t left, right;
        uint16_t flags;
    } cases[] = {
        {0x80, 1, CPU_FLAG_OF | CPU_FLAG_AF}, /* 7Fh */
        {0, 0xff, CPU_FLAG_CF | CPU_FLAG_AF}, /* 01h */
        {0x7f, 0xff, CPU_FLAG_CF | CPU_FLAG_OF | CPU_FLAG_SF}, /* 80h */
        {0xff, 0, CPU_FLAG_SF | CPU_FLAG_PF}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.flags = 0xffff;
        Cpu expected = cpu;
        memcpy(segment, "\x26\x80\x7e\x00", 4); /* CMP ES:[BP+0],imm8 */
        segment[4] = cases[i].right;
        segment[0x2201] = cases[i].left;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += 5;
        expected.flags = 0xf72a | cases[i].flags;
        check_cpu(&cpu, &expected);
        char es[] = "[Ee]";
        es[1] = (char)cases[i].left;
        check_windows("[Dd]", es, "[Ss]");
        assert(segment[4] == cases[i].right);
    }
}

static void es_word_shift_one(void)
{
    static const struct {
        uint16_t before, after, flags;
    } cases[] = {
        {1, 2, 0},
        {0x0081, 0x0102, 0}, /* PF considers only 02h */
        {0x4000, 0x8000, CPU_FLAG_OF | CPU_FLAG_SF | CPU_FLAG_PF},
        {0x8000, 0, CPU_FLAG_CF | CPU_FLAG_OF | CPU_FLAG_ZF | CPU_FLAG_PF},
        {0xc000, 0x8000, CPU_FLAG_CF | CPU_FLAG_SF | CPU_FLAG_PF},
        {0xffff, 0xfffe, CPU_FLAG_CF | CPU_FLAG_SF}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned count = 0; count < 2; ++count) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[BX] = 0x2f3;
            cpu.reg[CX] = count ? 0xffff : 0;
            cpu.flags = count ? 0xffff : 0x0202;
            Cpu expected = cpu;
            memcpy(segment, "\x26\xd1\x67\x0e", 4);
            assert(guest_write16(&map, cpu.es, 0x301, cases[i].before));
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 4;
            expected.flags = (count ? 0xf72a : 0x0202) | cases[i].flags;
            check_cpu(&cpu, &expected);
            uint16_t result;
            assert(guest_read16(&map, cpu.es, 0x301, &result) && result == cases[i].after);
            assert(segment[0x2200] == '[' && segment[0x2203] == ']');
            assert(!memcmp(segment + 0x1200, "[Dd]", 4));
            assert(!memcmp(segment + 0x3200, "[Ss]", 4));
        }
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x26\xd1\x66\x00", 4); /* odd BP, default SS overridden */
    memcpy(segment + 0x2201, "\x81\x40", 2);
    assert(step(&cpu, limited(map, 0x2202)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\x81\x40]", "[Ss]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0a82;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\x02\x81]", "[Ss]");

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\xd1\x27\x26\xd1\x27", 6);
    memcpy(wide + 0xfffd, "[\x81\x80]", 4);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x81\x80]", 4));
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0a03;
    check_cpu(&cpu, &expected);
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x02\x01]", 4));

    cpu = copy_cpu;
    cpu.es = 0xffff;
    cpu.reg[BX] = 5; /* synthetic DOS firmware date */
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\xd1\x27", 3);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DOS_DATA)
           == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);

    for (unsigned byte = 0; byte < 256; ++byte) {
        if (byte < 0xc0 && ((byte >> 3) & 7) == 4)
            continue;
        map = split_map();
        cpu = split_cpu;
        memcpy(segment, "\x26\xd1\x00\x00\x00", 5);
        segment[2] = (uint8_t)byte;
        budget = 2;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
        assert(budget == 1 && value == 0x26);
        check_cpu(&cpu, &split_cpu);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void es_word_adjustment(void)
{
    for (unsigned modrm = 0xc0; modrm < 0x100; ++modrm) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        memcpy(segment, "\x26\xff", 2);
        segment[2] = (uint8_t)modrm;
        uint8_t value = 0;
        size_t budget = 2;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
        assert(budget == 1 && value == 0x26);
        check_cpu(&cpu, &split_cpu);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    static const struct {
        uint16_t before, after, flags;
        int decrement;
    } cases[] = {
        {0, 1, 0, 0}, {2, 3, CPU_FLAG_PF, 0}, {0x000f, 0x0010, CPU_FLAG_AF, 0},
        {0x00ff, 0x0100, CPU_FLAG_AF | CPU_FLAG_PF, 0},
        {0x7fff, 0x8000, CPU_FLAG_OF | CPU_FLAG_AF | CPU_FLAG_SF | CPU_FLAG_PF, 0},
        {0x8000, 0x8001, CPU_FLAG_SF, 0},
        {0xffff, 0, CPU_FLAG_AF | CPU_FLAG_ZF | CPU_FLAG_PF, 0},
        {0, 0xffff, CPU_FLAG_SF | CPU_FLAG_AF | CPU_FLAG_PF, 1},
        {1, 0, CPU_FLAG_ZF | CPU_FLAG_PF, 1},
        {2, 1, 0, 1},
        {0x10, 0x0f, CPU_FLAG_AF | CPU_FLAG_PF, 1},
        {0x8000, 0x7fff, CPU_FLAG_OF | CPU_FLAG_AF | CPU_FLAG_PF, 1},
        {0xffff, 0xfffe, CPU_FLAG_SF, 1}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned carry = 0; carry < 2; ++carry) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[BX] = cases[i].decrement ? 0x2fd : 0x2f5;
            cpu.flags = 0xfffe | carry;
            Cpu expected = cpu;
            memcpy(segment, cases[i].decrement ? "\x26\xff\x4f\x04" : "\x26\xff\x47\x0c", 4);
            assert(guest_write16(&map, cpu.es, 0x301, cases[i].before));
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 4;
            expected.flags = 0xf72a | carry | cases[i].flags;
            check_cpu(&cpu, &expected);
            uint16_t result;
            assert(guest_read16(&map, cpu.es, 0x301, &result) && result == cases[i].after);
            assert(segment[0x2200] == '[' && segment[0x2203] == ']');
            assert(!memcmp(segment + 0x1200, "[Dd]", 4));
            assert(!memcmp(segment + 0x3200, "[Ss]", 4));
        }
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x26\xff\x46\x00", 4); /* odd ES:[BP+0] */
    memcpy(segment + 0x2201, "\xff\x7f", 2);
    assert(step(&cpu, limited(map, 0x2202)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\xff\x7f]", "[Ss]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0a97;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\x00\x80]", "[Ss]");

    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\x26\xff\x4e\x00", 4);
    assert(step(&cpu, limited(map, 0x2202)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\x00\x80]", "[Ss]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0a17;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\xff\x7f]", "[Ss]");

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.flags = 0x0202;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\xff\x07\x26\xff\x0f", 6);
    memcpy(wide + 0xfffd, "[\xff\xff]", 4);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xff]", 4));
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0256;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0296;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xff]", 4));
    cpu.ip -= 3;
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xff]", 4));

    cpu = copy_cpu;
    cpu.es = 0xffff;
    cpu.reg[BX] = 5;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\xff\x0f", 3);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DOS_DATA)
           == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x26\xff\x0f", 3));
}

static void es_byte_adjustment(void)
{
    static const struct {
        uint8_t before, after;
        uint16_t flags;
    } cases[] = {
        {0, 1, 0}, {2, 3, CPU_FLAG_PF}, {0x0f, 0x10, CPU_FLAG_AF},
        {0x7f, 0x80, CPU_FLAG_OF | CPU_FLAG_AF | CPU_FLAG_SF},
        {0xff, 0, CPU_FLAG_AF | CPU_FLAG_ZF | CPU_FLAG_PF}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned carry = 0; carry < 2; ++carry) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[BX] = 0x301;
            cpu.flags = 0x0202 | carry;
            Cpu expected = cpu;
            memcpy(segment, "\x26\xfe\x07", 3);
            segment[0x2201] = cases[i].before;
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 3;
            expected.flags |= cases[i].flags;
            check_cpu(&cpu, &expected);
            char es[] = "[Ee]";
            es[1] = (char)cases[i].after;
            check_windows("[Dd]", es, "[Ss]");
        }
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x26\xfe\x46\x00", 4); /* ES:[BP+0], odd */
    segment[0x2201] = 0;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0203;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\x01" "e]", "[Ss]");

    static const struct {
        uint8_t before, after;
        uint16_t flags;
    } dec[] = {
        {1, 0, 0x044}, {0, 0xff, 0x094}, {0x80, 0x7f, 0x810},
        {0x10, 0x0f, 0x014}, {2, 1, 0}, {0xff, 0xfe, 0x080}
    };
    for (size_t i = 0; i < sizeof dec / sizeof dec[0]; ++i) {
        for (unsigned carry = 0; carry < 2; ++carry) {
            map = split_map();
            cpu = split_cpu;
            cpu.flags = 0xf72a | carry | (i & 1 ? 0x8d4 : 0);
            expected = cpu;
            memcpy(segment, "\x26\xfe\x4e\x00", 4); /* ES:[BP+0], odd */
            segment[0x2201] = dec[i].before;
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += 4;
            expected.flags = (expected.flags & ~0x8d4u) | dec[i].flags;
            check_cpu(&cpu, &expected);
            char es[] = "[Ee]";
            es[1] = (char)dec[i].after;
            check_windows("[Dd]", es, "[Ss]");
        }
    }

    /* Direct DEC followed by a separate JZ. */
    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\x26\xfe\x0e\xe6\x0b\x74\x02", 7);
    memcpy(segment + 0x2ae5, "[\x01]", 3);
    size_t units = 0;
    uint8_t opcode;
    assert(cpu_run(&cpu, &map, &units, &opcode) == CPU_BUDGET && !units);
    check_cpu(&cpu, &expected);
    assert(segment[0x2ae6] == 1);
    units = 1;
    assert(cpu_run(&cpu, &map, &units, &opcode) == CPU_BUDGET && !units);
    expected.ip += 5;
    expected.flags = (expected.flags & ~0x8d4u) | 0x44;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2ae5, "[\0]", 3));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    check_cpu(&cpu, &expected);

    cpu = copy_cpu;
    cpu.reg[BX] = 0xffff;
    cpu.flags = 0xffff;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\xfe\x07", 3);
    memcpy(wide + 0xfffe, "[\xff]", 3);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "[\xff]", 3));
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0xf77f;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "[\0]", 3));

    cpu = copy_cpu;
    cpu.es = 0xffff;
    cpu.reg[BX] = 5; /* ROM date substitute at FFFF5h is read-only. */
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\xfe\x07", 3);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DOS_DATA)
           == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x26\xfe\x07", 3));

    cpu = split_cpu;
    map = split_map();
    memcpy(segment, "\x26\xfe\x0f", 3);
    cpu.reg[BX] = 0x301;
    expected = cpu;
    map.length = 0x2201;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    for (unsigned field = 0; field < 8; ++field) {
        map = split_map();
        for (unsigned reg = 0; reg < 8; ++reg) {
            cpu = split_cpu;
            memcpy(segment, "\x26\xfe\xc0", 3);
            segment[2] |= (uint8_t)(field * 8 + reg);
            assert(step(&cpu, map) == CPU_UNSUPPORTED);
            check_cpu(&cpu, &split_cpu);
        }
        if (field > 1) {
            cpu = split_cpu;
            segment[2] = (uint8_t)(field * 8 + 4);
            assert(step(&cpu, map) == CPU_UNSUPPORTED);
            check_cpu(&cpu, &split_cpu);
            check_windows("[Dd]", "[Ee]", "[Ss]");
        }
    }
}

static void es_byte_masks(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x2e7;
    cpu.flags = 0xffff;
    Cpu expected = cpu;
    memcpy(segment, "\x26\x80\x67\x1a\xe9\x26\x80\x4f\x1a\x16", 10);
    segment[0x2201] = 0xff;
    for (unsigned i = 0; i < 2; ++i) {
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 5;
        expected.flags = 0xf72a | CPU_FLAG_SF | (i ? CPU_FLAG_PF : 0);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", i ? "[\xff" "e]" : "[\xe9" "e]", "[Ss]");
    }

    /* A wrapped BX displacement can select the already fetched opcode. */
    cpu = copy_cpu;
    cpu.es = 0x1010;
    cpu.reg[BX] = 0xffe7;
    cpu.flags = 0x0ad7;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\x80\x4f\x1a\x01", 5);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x0286;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x26\x81\x4f\x1a\x01", 5));

    cpu = copy_cpu;
    cpu.reg[BX] = 0xffe5;
    cpu.flags = 0x0ad7;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\x80\x67\x1a\xe9", 5);
    wide[0xfffe] = 0xab;
    wide[0xffff] = 0x16;
    wide[0x10000] = 0xcd;
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(wide[0xffff] == 0x16);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(wide[0xfffe] == 0xab && !wide[0xffff] && wide[0x10000] == 0xcd);
}

static void segment_memory_modrm(uint8_t prefix, uint8_t op)
{
    static const uint8_t sources[] = {1, 2, 3, 9, 0x91, 0x42, 0x63, 0}; /* AL through BH */
    unsigned width = op == 0x81 || op == 0x83 || op == 0xf7 ? 2 : 1;
    /* CS, DS, SS, ES in separate 32-byte windows. Expected offsets for
     * no displacement (direct 9), disp8 -2 and disp16 -3 respectively. */
    enum { E = 96 };
    static const uint8_t offsets[3][8] = {
        {22, 24, 24, 26, 13, 15, 9, 9},
        {20, 22, 22, 24, 11, 13, 9, 7},
        {19, 21, 21, 23, 10, 12, 8, 6}
    };
    uint8_t bytes[128], original[sizeof bytes];
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    for (unsigned byte = 0; byte < 256; ++byte) {
        unsigned mod = byte >> 6, rm = byte & 7, reg = (byte >> 3) & 7;
        Cpu cpu = {
            {0x9101, 0x4202, 0x6303, 9, 29, 11, 13, 15},
            0x1000, 0x1002, 0x1006, 0x1004, 0, 0xffff
        };
        Cpu expected = cpu;
        memset(bytes, 0xa5, sizeof bytes);
        bytes[0] = prefix;
        bytes[1] = op;
        bytes[2] = byte;
        unsigned length = 3;
        if (mod == 0 && rm == 6) {
            memcpy(bytes + length, "\x09\x00", 2);
            length += 2;
        } else if (mod == 1) {
            bytes[length++] = 0xfe;
        } else if (mod == 2) {
            memcpy(bytes + length, "\xfd\xff", 2);
            length += 2;
        }
        if (op == 0x80 || op == 0x83)
            bytes[length++] = 0xff;
        else if (op == 0x81 || (op == 0xf7 && !reg && mod != 3)) {
            memcpy(bytes + length, "\x39\x8b", 2);
            length += 2;
        }
        int mask = op == 0x80 && (reg == 1 || reg == 4);
        int supported = mod != 3 && (op == 0xf7 ? reg == 0 :
            mask || op == 0x8a || op == 0x38 || op == 0x3a || reg == 7);
        unsigned data = supported ? (prefix == 0x26 ? E : 0) + offsets[mod][rm] : 0;
        if (supported) {
            if (op == 0x8a)
                bytes[data] = 0xde;
            else if (mask)
                bytes[data] = 0x81;
            else if (op == 0x83)
                memcpy(bytes + data, "\xff\xff", 2);
            else if (op == 0x81 || op == 0xf7)
                memcpy(bytes + data, "\x39\x8b", 2);
            else
                bytes[data] = op == 0x80 ? 0xff : sources[reg];
        }
        memcpy(original, bytes, sizeof bytes);

        /* Truncate every field, even for forms that will be rejected. */
        size_t budget = length;
        uint8_t value = 0;
        for (map.length = 1; map.length < length; ++map.length) {
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH);
            assert(budget == length - map.length && !value);
            check_cpu(&cpu, &expected);
            assert(!memcmp(bytes, original, sizeof bytes));
        }
        if (supported) {
            /* Limit the selected operand window, then retry at exact fit. */
            for (map.length = data; map.length < data + width; ++map.length) {
                budget = 1;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY);
                assert(!budget && !value);
                check_cpu(&cpu, &expected);
                assert(!memcmp(bytes, original, sizeof bytes));
            }
            assert(step(&cpu, map) == CPU_BUDGET); /* retry at exact fit */
            expected.ip = length;
            if (op == 0x8a) {
                unsigned shift = reg < 4 ? 0 : 8;
                unsigned dest = reg & 3;
                expected.reg[dest] = (expected.reg[dest] & ~(0xffu << shift)) | (0xdeu << shift);
            } else {
                expected.flags = 0xf72a | CPU_FLAG_PF | ((mask || op == 0xf7) ? CPU_FLAG_SF : CPU_FLAG_ZF);
            }
            if (mask && reg == 1)
                original[data] = 0xff;
        } else {
            /* Complete invalid forms win over unmapped data. */
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
            assert(!budget && value == prefix);
            check_cpu(&cpu, &expected);
            assert(!memcmp(bytes, original, sizeof bytes));
            map.length = sizeof bytes;
            budget = 1;
            value = 0;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
            assert(!budget && value == prefix);
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(bytes, original, sizeof bytes));
    }
}

static void es_cmp_signed_byte(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x2ed;
    cpu.flags = 0x0203;
    Cpu expected = cpu;
    memcpy(segment, "\x26\x83\x7f\x14\x00\x74\x08", 7);
    memcpy(segment + 0x2201, "\0\0", 2);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 10; /* JZ +8 */
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[\0\0]", "[Ss]");

    static const struct {
        uint16_t source, immediate, flags;
    } cases[] = {
        {0, 0x007f, 0x095},      /* FF81h, borrow */
        {0x8000, 0x007f, 0x814}, /* 7F81h, signed overflow */
        {0x0080, 0xff80, 0x005}, /* 0100h, borrow, even low parity */
        {0x7fff, 0xff80, 0x881}, /* 807Fh, borrow and overflow */
        {0, 0xffff, 0x011},      /* 0001h, auxiliary borrow */
        {0xffff, 0xffff, 0x044}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        map = split_map();
        cpu = split_cpu;
        cpu.flags = 0xffff;
        expected = cpu;
        /* Pair the short form with a full immediate at the same odd ES:[BP]. */
        memcpy(segment, "\x26\x83\x7e\x00\x00\x26\x81\x7e\x00\x00\x00", 11);
        segment[4] = segment[9] = (uint8_t)cases[i].immediate;
        segment[10] = (uint8_t)(cases[i].immediate >> 8);
        assert(guest_write16(&map, cpu.es, cpu.reg[BP], cases[i].source));
        for (unsigned form = 0; form < 2; ++form) {
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += 5 + form;
            expected.flags = 0xf72a | cases[i].flags;
            check_cpu(&cpu, &expected);
            uint16_t source;
            assert(guest_read16(&map, cpu.es, cpu.reg[BP], &source) && source == cases[i].source);
            assert(!memcmp(segment + 0x1200, "[Dd]", 4));
            assert(!memcmp(segment + 0x3200, "[Ss]", 4));
        }
    }

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\x83\x3f\x80\x26\x83\x3f\x80", 8);
    memcpy(wide + 0xfffe, "\x80\xff", 2);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x80\xff", 2));
}

static void es_cmp_wrap(void)
{
    /* IP wraps between fields, never within disp16 or imm16. */
    static const uint8_t code[] = {0x26, 0x81, 0x3e, 1, 3, 1, 0};
    for (unsigned start = 0xfff9; start <= 0xffff; ++start) {
        Cpu cpu = copy_cpu;
        cpu.ip = start;
        Cpu expected = cpu;
        memcpy(wide + 0x301, "\x00\x00", 2);
        for (unsigned i = 0; i < sizeof code; ++i)
            wide[(uint16_t)(start + i)] = code[i];
        if (start == 0xfffc || start == 0xfffa) {
            assert(step(&cpu, wide_map) == CPU_FETCH);
        } else {
            assert(step(&cpu, wide_map) == CPU_BUDGET);
            expected.ip = (uint16_t)(start + sizeof code);
            expected.flags = 0x0202 | CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_SF;
        }
        check_cpu(&cpu, &expected);
    }

    /* ES:FFFF cannot start a word even with a mapped linear continuation.
     * Retry after changing SI so BP+SI wraps to 0001, and changing imm16. */
    Cpu cpu = copy_cpu;
    cpu.reg[BP] = 0xfffe;
    cpu.reg[SI] = 1;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\x81\x3a\x23\x45", 5);
    memcpy(wide + 1, "\x23\x67", 2);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    cpu.reg[SI] = expected.reg[SI] = 3;
    wide[COM_ENTRY + 4] = 0x67;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x0202 | CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);

    /* Unlike a word, a single byte at ES:FFFF fits. 00h - AL (1) = FFh. */
    memcpy(wide + cpu.ip, "\x26\x38\x06\xff\xff", 5);
    wide[0xffff] = 0;
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x0202 | CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_SF;
    check_cpu(&cpu, &expected);
    assert(!wide[0xffff]);
}

static void es_cmp_alias(void)
{
    /* ES:0003 aliases the odd immediate at CS:0103. */
    Cpu cpu = copy_cpu;
    cpu.es = 0x1010;
    cpu.reg[DI] = 3;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\x81\x3d\x51\xa9", 5);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x0202 | CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x26\x81\x3d\x51\xa9", 5));

    /* IP wraps at the prefix. BX+SI wraps to zero, aliasing the follower
     * through ES. 38h - 80h = B8h: signed overflow and unsigned borrow. */
    cpu = copy_cpu;
    cpu.ip = cpu.reg[BX] = 0xffff;
    cpu.reg[SI] = 1;
    cpu.reg[AX] = 0x80;
    cpu.flags = 0;
    expected = cpu;
    segment[0xffff] = 0x26;
    memcpy(segment, "\x38\x00", 2);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 2;
    expected.flags = CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_SF | CPU_FLAG_OF;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x26 && !memcmp(segment, "\x38\x00", 2));
}

static void mov_imm_mem(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    size_t budget = 0;
    uint8_t value = 0;
    /* Both the immediate at CS:0105 and the word at DS:0301 are odd. */
    cpu.ip = expected.ip = 0x101;
    memcpy(segment + 1, "\xc7\x06\x01\x03\x5a\xb4", 6);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x107;
    check_cpu(&cpu, &expected);
    check_windows("[\x5a\xb4]", "[Ee]", "[Ss]");
}

static void mov_imm_mem_retry(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    /* BP+SI wraps to 0381h; disp8 -128 selects SS:0301, not DS:0301. */
    cpu.reg[BP] = 0xfffe;
    cpu.reg[SI] = 0x383;
    Cpu expected = cpu;
    size_t budget = 3;
    uint8_t value = 0;
    memcpy(segment, "\xc7\x42\x80\x12\x34", 5);
    for (map.length = 0x3201; map.length < 0x3203; ++map.length) {
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY);
        assert(budget == 0x3203 - map.length && !value);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
        assert(!memcmp(segment, "\xc7\x42\x80\x12\x34", 5));
    }
    segment[4] = 0xab; /* A retry must fetch the current immediate. */
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x12\xab]");
}

static void mov_imm_mem_wrap(void)
{
    /* IP may wrap between fields but never inside disp16 or imm16. */
    static const uint8_t code[] = {0xc7, 6, 1, 3, 0x56, 0x78};
    for (unsigned start = 0xfffa; start <= 0xffff; ++start) {
        Cpu cpu = copy_cpu;
        cpu.ip = start;
        Cpu expected = cpu;
        memcpy(wide + 0x300, "[xy]", 4);
        memset(wide + 0x10000, 0xa5, 3); /* Mapped linear continuation. */
        for (unsigned i = 0; i < sizeof code; ++i)
            wide[(uint16_t)(start + i)] = code[i];
        size_t budget = 1;
        uint8_t value = 0;
        CpuStop stop = cpu_run(&cpu, &wide_map, &budget, &value);
        assert(!budget && !value);
        if (start == 0xfffd || start == 0xfffb) {
            assert(stop == CPU_FETCH);
            assert(!memcmp(wide + 0x300, "[xy]", 4));
        } else {
            assert(stop == CPU_BUDGET);
            expected.ip = (uint16_t)(start + sizeof code);
            assert(!memcmp(wide + 0x300, "[\x56\x78]", 4));
        }
        check_cpu(&cpu, &expected);
    }

    /* BX+SI selects FFFFh (bad word), then FFFEh (last valid word). */
    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.reg[SI] = 1;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\xc7\x00\x67\x89", 4);
    memcpy(wide + 0xfffd, "[xy]", 4);
    wide[0] = 0x5a;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[xy]", 4) && wide[0] == 0x5a);
    cpu.reg[SI] = expected.reg[SI] = 0;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x67\x89]", 4) && wide[0] == 0x5a);
}

static void mov_imm_mem_alias(void)
{
    /* DS:0005 aliases the high immediate byte. Snapshot CD7Eh before
     * overwriting that byte with 7Eh and the following HLT with INT. */
    Cpu cpu = copy_cpu;
    cpu.ds = 0x1010;
    Cpu expected = cpu;
    size_t budget = 2;
    uint8_t value = 0;
    memcpy(segment + COM_ENTRY, "\xc7\x06\x05\x00\x7e\xcd\xf4\x21", 8);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_INT && !budget);
    assert(value == 0x21);
    expected.ip += 8;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\xc7\x06\x05\x00\x7e\x7e\xcd\x21", 8));
}

static void ss_store_register(void)
{
    for (unsigned field = 0; field < 8; ++field) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x2fd;
        cpu.reg[SP] = 0x5546;
        Cpu expected = cpu;
        memcpy(segment, "\x36\x89\x47\x04", 4);
        segment[2] |= field << 3; /* 36 89 67 04 stores the original SP. */
        uint16_t source = cpu.reg[field];
        char window[] = "[Ss]";
        window[1] = (char)(uint8_t)source;
        window[2] = (char)(uint8_t)(source >> 8);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", window);
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x36\x89\x6e\x00", 4); /* BP supplies both address and data */
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x01\x03]");

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffa;
    cpu.reg[SP] = 0x5546;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x36\x89\x67\x04", 4);
    memcpy(wide + 0xfffd, "[Ss]", 4);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[FU]", 4));
    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffb;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[FU]", 4));
}

static void ss_word_load(void)
{
    static const struct {
        uint8_t code[5], length, destination;
        uint16_t word;
    } cases[] = {
        {{0x36, 0x8b, 0x3d}, 3, DI, 0x7353}, /* DI uses its old value */
        {{0x36, 0x8b, 0x6e, 0}, 4, BP, 0x7353},
        {{0x36, 0x8b, 0x26, 1, 3}, 5, SP, 0x7353},
        {{0x26, 0x8b, 0x3d}, 3, DI, 0x6545},
        {{0x8b, 0x3d}, 2, DI, 0x6444}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu, expected = cpu;
        memcpy(segment, cases[i].code, cases[i].length);
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.reg[cases[i].destination] = cases[i].word;
        expected.ip += cases[i].length;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    GuestMemory map = com_map;
    Cpu cpu = split_cpu;
    cpu.ss = cpu.cs;
    cpu.reg[DI] = 0xfffe;
    memcpy(segment + 0x100, "\x36\x8b\x3d", 3);
    segment[0xfffe] = 0x12;
    segment[0xffff] = 0x34;
    Cpu expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[DI] = 0x3412;
    check_cpu(&cpu, &expected);
    cpu.reg[DI] = 0xffff;
    cpu.ip = 0x100;
    expected = cpu;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x34);
}

static void ss_load_es(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x301;
    Cpu expected = cpu;
    memcpy(segment, "\x36\x8e\x07\x36\x8e\x46\x00", 7);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 3;
    expected.es = 0x7353; /* SS:[BX] rather than DS or the original ES. */
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    /* Source aliases the instruction. Read the original displacement in full. */
    cpu = split_cpu;
    cpu.ss = cpu.cs;
    memcpy(segment, "\x36\x8e\x06\x03\x01", 5);
    expected = cpu;
    expected.ip += 5;
    expected.es = 0x0103;
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, "\x36\x8e\x06\x03\x01", 5));

    cpu = copy_cpu;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x36\x8e\x06\xfe\xff\x36\x8e\x06\xff\xff", 10);
    memcpy(wide + 0xfffe, "\x34\x12!", 3);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.es = 0x1234;
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x34\x12!", 3));
}

static void ss_load_ds(void)
{
    GuestMemory map = {.bytes = segment, sizeof segment, 0x2000, sizeof segment};
    Cpu cpu = split_cpu;
    cpu.cs = 0x600;
    cpu.ss = 0x300;
    cpu.es = 0x400;
    cpu.ds = 0x500;
    Cpu expected = cpu;
    memcpy(segment + 0x2c, "\xff\x01", 2);
    memcpy(segment + 0x1b76, "\x00\x02", 2);
    memset(segment + 0x2b76, 0x55, 2);
    memset(segment + 0x3b76, 0x66, 2);
    memcpy(segment + 0x4100, "\x36\x8e\x1e\x76\x0b\xa1\x2c\x00", 8);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ds = 0x200;
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0x01ff;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x1b76, "\x00\x02", 2));

    for (unsigned bp = 0; bp < 2; ++bp) {
        map = split_map();
        cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        memcpy(segment, "\x36\x8e\x5e\x00\xa1\x00\x00", 7);
        if (!bp) {
            segment[2] = 0x1f;
            segment[3] = 0xa1;
        }
        expected = cpu;
        expected.ip += bp ? 4 : 3;
        expected.ds = 0x7353; /* Unmapped until the following MOV AX,[0]. */
        assert(step(&cpu, map) == CPU_BUDGET);
        check_cpu(&cpu, &expected);
        assert(step(&cpu, map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    map = (GuestMemory){.bytes = segment, sizeof segment, 0x10100, sizeof segment};
    cpu = split_cpu;
    cpu.ss = 0x1010;
    expected = cpu;
    memcpy(segment, "\x36\x8e\x1e\xff\xff", 5);
    segment[0xffff] = 0xaa;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xaa);
}

static void ss_store_ds(void)
{
    static const uint8_t direct[] = {0x36, 0x8c, 0x1e, 0x76, 0x0b};
    static const uint8_t bp[] = {0x36, 0x8c, 0x5e, 0x02};
    for (unsigned i = 0; i < 2; ++i) {
        GuestMemory map = split_map();
        map.length = sizeof segment;
        Cpu cpu = split_cpu;
        cpu.ds = 0x1123;
        Cpu expected = cpu;
        size_t length = i ? sizeof bp : sizeof direct;
        size_t offset = i ? 0x303 : 0xb76;
        memcpy(segment, i ? bp : direct, length);
        memcpy(segment + 0x1130 + offset - 1, "[Dd]", 4);
        memcpy(segment + 0x1f00 + offset - 1, "[Ee]", 4);
        memcpy(segment + 0x2f00 + offset - 1, "[Ss]", 4);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += length;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, i ? bp : direct, length));
        assert(!memcmp(segment + 0x1130 + offset - 1, "[Dd]", 4));
        assert(!memcmp(segment + 0x1f00 + offset - 1, "[Ee]", 4));
        assert(!memcmp(segment + 0x2f00 + offset - 1, "[\x23\x11]", 4));
    }
}

static void ss_store_segment(void)
{
    static const uint8_t bx[] = {0x36, 0x8c, 0x17};
    static const uint8_t bp[] = {0x36, 0x8c, 0x56, 0x02};
    for (unsigned i = 0; i < 2; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        cpu.ss = 0x1327;
        map.length = sizeof segment;
        Cpu expected = cpu;
        size_t length = i ? sizeof bp : sizeof bx;
        size_t offset = i ? 0x303 : 0x301;
        memcpy(segment, i ? bp : bx, length);
        memcpy(segment + 0xf00 + offset - 1, "[Dd]", 4);
        memcpy(segment + 0x1f00 + offset - 1, "[Ee]", 4);
        memcpy(segment + 0x3170 + offset - 1, "[Ss]", 4);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += length;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, i ? bp : bx, length));
        assert(!memcmp(segment + 0xf00 + offset - 1, "[Dd]", 4));
        assert(!memcmp(segment + 0x1f00 + offset - 1, "[Ee]", 4));
        assert(!memcmp(segment + 0x3170 + offset - 1, "[\x27\x13]", 4));
    }
    for (unsigned field = 0; field < 8; ++field) {
        if (field == 2 || field == 3)
            continue;
        GuestMemory map = limited(split_map(), 3);
        Cpu cpu = split_cpu;
        memcpy(segment, "\x36\x8c\x07", 3);
        segment[2] |= field << 3;
        assert(step(&cpu, map) == CPU_UNSUPPORTED);
        check_cpu(&cpu, &split_cpu);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void ss_direct_store(void)
{
    GuestMemory map = split_map();
    map.length = sizeof segment;
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x5a37;
    Cpu expected = cpu;
    memcpy(segment, "\x36\xa3\x7a\x0b\x36\xa3\x01\x03", 8);
    memcpy(segment + 0x1a79, "[Dd]", 4);
    memcpy(segment + 0x2a79, "[Ee]", 4);
    memcpy(segment + 0x3a79, "[Ss]", 4);
    for (unsigned i = 0; i < 2; ++i) {
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x1a79, "[Dd]", 4));
        assert(!memcmp(segment + 0x2a79, "[Ee]", 4));
        assert(!memcmp(segment + 0x3a79, "[7Z]", 4));
        check_windows("[Dd]", "[Ee]", i ? "[7Z]" : "[Ss]");
    }

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.reg[AX] = 0x5a37;
        cpu.ds = cpu.es = 0xffff;
        expected = cpu;
        memcpy(wide + COM_ENTRY, "\x36\xa3\xfe\xff", 4);
        wide[COM_ENTRY + 2] += i;
        memcpy(wide + 0xfffd, "[Ss]", 4);
        wide[0] = 0x55;
        assert(step(&cpu, wide_map) == (i ? CPU_MEMORY : CPU_BUDGET));
        if (!i)
            expected.ip += 4;
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + 0xfffd, i ? "[Ss]" : "[7Z]", 4) && wide[0] == 0x55);
    }
}

static void direct_ax_moves(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    /* MOV [0301],AX; MOV AX,[0301]. Encoding in CS, odd word in DS. */
    memcpy(segment, "\xa3\x01\x03\xa1\x01\x03", 6);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    check_windows("[\x34\x12]", "[Ee]", "[Ss]");
    cpu.reg[AX] = 0xffff;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    check_windows("[\x34\x12]", "[Ee]", "[Ss]");

    /* The last complete offset word advances IP to zero. The store
     * patches the next instruction's offset before it is fetched. */
    cpu.ip = 0xfffd;
    cpu.ds = cpu.cs;
    cpu.reg[AX] = 0xfffe;
    expected = cpu;
    memcpy(segment + 0xfffd, "\xa3\x01\x00", 3);
    memcpy(segment, "\xa1\xff\xff", 3);
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 3;
    expected.reg[AX] = 1; /* DS:FFFE still holds the store's offset. */
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, "\xa1\xfe\xff", 3));
}

static void segment_reads(void)
{
    GuestMemory map = split_map();
    const uint16_t sources[] = {split_cpu.es, split_cpu.cs, split_cpu.ss, split_cpu.ds};
    segment[0] = 0x8c;
    for (unsigned src = 0; src < 4; ++src) {
        for (unsigned dst = 0; dst < 8; ++dst) {
            Cpu cpu = split_cpu, expected = cpu;
            segment[1] = 0xc0 | (src << 3) | dst;
            /* Only the instruction is mapped. Even SP is just a destination. */
            assert(step(&cpu, limited(map, 2)) == CPU_BUDGET);
            expected.reg[dst] = sources[src];
            expected.ip += 2;
            check_cpu(&cpu, &expected);
        }
    }

    /* MOV [0301],ES; MOV [BP],CS. The source does not select the window. */
    Cpu cpu = split_cpu;
    cpu.es = 0xabcd;
    Cpu expected = cpu;
    memcpy(segment, "\x8c\x06\x01\x03\x8c\x4e\x00", 7);
    assert(step(&cpu, map) == CPU_BUDGET);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 7;
    check_cpu(&cpu, &expected);
    check_windows("[\xcd\xab]", "[Ee]", "[\x00\x10]");

    /* MOV DX,CS with the ModR/M byte at CS:0000. */
    cpu = split_cpu;
    cpu.ip = 0xffff;
    expected = cpu;
    segment[0xffff] = 0x8c;
    segment[0] = 0xca;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.reg[DX] = expected.cs;
    expected.ip = 1;
    check_cpu(&cpu, &expected);
}

static void segment_load_modrm(uint16_t flags)
{
    GuestMemory map = split_map();
    for (unsigned byte = 0; byte < 256; ++byte) {
        unsigned mod = byte >> 6, dst = (byte >> 3) & 7, rm = byte & 7;
        int direct = mod == 0 && rm == 6;
        int supported = dst == 0 || dst == 2 || dst == 3;
        unsigned length = direct || mod == 2 ? 4 : mod == 1 ? 3 : 2;
        uint8_t code[] = {0x8e, byte, 1, 3};
        Cpu cpu = split_cpu;
        cpu.flags = flags;
        uint16_t source;
        if (mod == 3) {
            for (unsigned i = 0; i < 8; ++i)
                cpu.reg[i] = 0xfff8 + i; /* Distinct, unmapped, including SP. */
            source = cpu.reg[rm];
        } else {
            /* Aim every form at 0301. Paired bases wrap; disp8 = -2, disp16 = -3. */
            uint16_t base = mod == 1 ? 0x303 : mod == 2 ? 0x304 : 0x301;
            cpu.reg[BX] = cpu.reg[BP] = rm < 4 ? 0xfffe : base;
            cpu.reg[SI] = cpu.reg[DI] = rm < 4 ? base + 2 : base;
            if (mod == 1)
                code[2] = 0xfe;
            if (mod == 2)
                memcpy(code + 2, "\xfd\xff", 2);
            source = rm == 2 || rm == 3 || (rm == 6 && !direct) ? 0x7353 : 0x6444;
        }
        Cpu expected = cpu;
        memcpy(segment, code, sizeof code);
        /* Invalid destinations must not try to read even an unmapped operand. */
        map.length = supported && mod != 3 ? 0x3203 : length;
        size_t budget = 1;
        uint8_t value = 0;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget);
        if (supported) {
            assert(stop == CPU_BUDGET);
            if (dst == 0)
                expected.es = source;
            else if (dst == 2)
                expected.ss = source;
            else
                expected.ds = source;
            expected.ip += length;
        } else {
            assert(stop == CPU_UNSUPPORTED && value == 0x8e);
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, code, sizeof code));
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void segment_loads(void)
{
    /* MOV DS,DX across IP wrap. No charge or change before the first fetch. */
    Cpu cpu = split_cpu;
    cpu.ip = 0xffff;
    Cpu expected = cpu;
    segment[0xffff] = 0x8e;
    segment[0] = 0xda;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ds = expected.reg[DX];
    expected.ip = 1;
    check_cpu(&cpu, &expected);
}

static void mov_ss_bounds(void)
{
    /* MOV SS,AX. An unmapped opcode costs nothing, even after the load. */
    GuestMemory map = limited(com_map, 0);
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment + COM_ENTRY, "\x8e\xd0\xf4", 3);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY);
    map.length = COM_ENTRY;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 2);
    check_cpu(&cpu, &expected);
    map.length += 2;
    budget = 0;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    expected.ss = expected.reg[AX];
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    ++map.length;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && !budget && value == 0xf4);
    check_cpu(&cpu, &expected);

    /* A disp16 cannot straddle FFFFh, but the opcode and ModR/M can. */
    cpu = copy_cpu;
    cpu.ip = 0xfffd;
    expected = cpu;
    memcpy(wide + 0xfffd, "\x8e\x16\x01\x03", 4);
    assert(step(&cpu, wide_map) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    wide[0xffff] = 0x8e;
    memcpy(wide, "\x16\xff\xff", 3); /* MOV SS,[FFFFh] cannot read the linear continuation. */
    cpu.ip = expected.ip = 0xffff;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    wide[1] = 0xfe; /* [FFFEh] includes the opcode itself. */
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 3;
    expected.ss = 0x8e16;
    check_cpu(&cpu, &expected);
}

static void mov_ss_stack(void)
{
    /* CLI; MOV SS,DX; MOV SP,0; STI; PUSH AX; POP BX. Stop before MOV SP. */
    Cpu cpu = split_cpu;
    cpu.reg[DX] = 0x0fff;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\xfa\x8e\xd2\xbc\x00\x00\xfb\x50\x5b", 9);
    memcpy(segment + 0xffed, "[Ss]", 4); /* 0FFF:FFFE aliases 1000:FFEE. */
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.flags &= ~CPU_FLAG_IF;
    expected.ss = expected.reg[DX];
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.reg[SP] = 0;
    expected.ip += 3;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xffed, "[Ss]", 4));
    budget = 2;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.flags |= CPU_FLAG_IF;
    expected.reg[SP] = 0xfffe;
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xffed, "[\x34\x12]", 4));
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.reg[BX] = expected.reg[AX];
    expected.reg[SP] = 0;
    ++expected.ip;
    check_cpu(&cpu, &expected);

    /* Reload the same SS. SP=1 makes the push straddle the offset limit,
     * despite a mapped continuation. Repair SP and retry just the push. */
    memcpy(segment + COM_ENTRY, "\x8e\xd2\x50", 3);
    cpu.ip = expected.ip = COM_ENTRY;
    cpu.reg[SP] = expected.reg[SP] = 1;
    budget = 3;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_MEMORY && budget == 1);
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xffed, "[\x34\x12]", 4));
    cpu.reg[SP] = 0;
    cpu.reg[AX] = expected.reg[AX] = 0xabcd;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.reg[SP] = 0xfffe;
    ++expected.ip;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xffed, "[\xcd\xab]", 4));
}

static void mov_ss_frames(void)
{
    /* MOV SS,[BP] reads old SS; CALL [BP] reads new SS at the same offset.
     * PUSH CS and the call build a frame for RETF or RET followed by POP CX. */
    for (int far_return = 0; far_return <= 1; ++far_return) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[SP] = 0x309;
        Cpu expected = cpu;
        memcpy(segment, "\x8e\x56\x00\x8c\xd2\x0e\xff\x56\x00\x59\xf4", 11);
        segment[11] = far_return ? 0xcb : 0xc3;
        memcpy(segment + 0x3201, "\x00\x12", 2);
        memcpy(segment + 0x2200, "[\x0b\x01][....]", 10);
        size_t budget = 4;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ss = expected.reg[DX] = 0x1200; /* MOV DX,SS */
        expected.reg[SP] = 0x305;
        expected.ip = 0x10b;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x2204, "[\x09\x01\x00\x10]", 6));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip = 0x109;
        expected.reg[SP] = far_return ? 0x309 : 0x307;
        check_cpu(&cpu, &expected);
        if (!far_return) {
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.reg[CX] = expected.cs;
            expected.reg[SP] = 0x309;
            ++expected.ip;
            check_cpu(&cpu, &expected);
        }
        check_windows("[Dd]", "[\x0b\x01]", "[\x00\x12]");
        assert(!memcmp(segment + 0x2204, "[\x09\x01\x00\x10]", 6));
    }
}

static void mov_ss_interrupts(void)
{
    /* No interrupt frame, even immediately after loading an unusable SS. */
    GuestMemory map = limited(split_map(), 5);
    Cpu cpu = split_cpu;
    cpu.reg[DX] = 0xffff;
    Cpu expected = cpu;
    memcpy(segment, "\x8e\xd2\xcd\x21\x50", 5);
    size_t budget = 3;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT && budget == 1 && value == 0x21);
    expected.ss = 0xffff;
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);

    /* A push through the new SS can replace the next instruction in CS. */
    cpu = split_cpu;
    cpu.reg[DX] = 0x1010;
    cpu.reg[SP] = 5;
    cpu.reg[AX] = 0x21cd;
    expected = cpu;
    memcpy(segment, "\x8e\xd2\x50\xf4\xf4", 5);
    budget = 3;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT && !budget && value == 0x21);
    expected.ss = 0x1010;
    expected.reg[SP] = 3;
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, "\x8e\xd2\x50\xcd\x21", 5));
}

static void pointer_modrm(uint8_t op, uint16_t flags)
{
    /* Four 64-byte windows. Offsets for no displacement (direct 21),
     * disp8 -2 and disp16 FFFDh (wrap), independent of the decoder. */
    static const uint8_t offsets[3][8] = {
        {26, 34, 30, 38, 17, 25, 21, 9},
        {24, 32, 28, 36, 15, 23, 11, 7},
        {23, 31, 27, 35, 14, 22, 10, 6}
    };
    const Cpu initial = {{1, 2, 3, 9, 0xffff, 13, 17, 25}, 0x1000, 0x1004, 0x1008, 0x100c, 0, 0};
    uint8_t bytes[256], before[sizeof bytes];
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    for (unsigned byte = 0; byte < 256; ++byte) {
        unsigned mod = byte >> 6, rm = byte & 7, dst = (byte >> 3) & 7;
        Cpu cpu = initial;
        cpu.flags = flags;
        Cpu expected = cpu;
        memset(bytes, 0, sizeof bytes);
        bytes[0] = op;
        bytes[1] = byte;
        if (mod != 3) {
            unsigned at = offsets[mod][rm];
            int direct = mod == 0 && rm == 6;
            int ss = rm == 2 || rm == 3 || (rm == 6 && !direct);
            bytes[2] = direct ? 21 : mod == 1 ? 0xfe : 0xfd;
            bytes[3] = mod == 2 ? 0xff : 0;
            memcpy(bytes + at, "Code", 4);
            memcpy(bytes + 64 + at, "\x76\x54\x32\x10", 4);
            memcpy(bytes + 128 + at, "Old!", 4);
            memcpy(bytes + 192 + at, "\x89\xab\xcd\xef", 4);
            expect_pointer(&expected, op, dst, ss ? 0xab89 : 0x5476, ss ? 0xefcd : 0x1032);
            expected.ip = direct ? 4 : 2 + mod;
        }
        memcpy(before, bytes, sizeof bytes);
        uint8_t value = 0;
        size_t budget = 1;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget);
        if (mod == 3)
            assert(stop == CPU_UNSUPPORTED && value == op);
        else
            assert(stop == CPU_BUDGET);
        check_cpu(&cpu, &expected);
        assert(!memcmp(bytes, before, sizeof bytes));
    }
}

static void pointer_bounds(uint8_t op)
{
    /* LES/LDS SP,[0301] with spare capacity, but only 0..4 source bytes mapped. */
    GuestMemory map = limited(com_map, COM_ENTRY);
    const uint8_t code[] = {op, 0x26, 1, 3};
    memcpy(segment + COM_ENTRY, code, sizeof code);
    memcpy(segment + 0x1300, "[\0\0\0\0]", 6);
    Cpu cpu = split_cpu, expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    for (map.length = 0x1301; map.length < 0x1305; ++map.length) {
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x1300, "[\0\0\0\0]", 6));
    }
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expect_pointer(&expected, op, SP, 0, 0);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, code, sizeof code));
    assert(!memcmp(segment + 0x1300, "[\0\0\0\0]", 6));

    /* Prefixed LES/LDS AX,[BX] report the first byte. */
    static const uint8_t prefixes[] = {0x26, 0x2e, 0x36, 0x3e, 0xf0, 0xf2, 0xf3};
    for (size_t i = 0; i < sizeof prefixes; ++i) {
        if (prefixes[i] == 0x36 || (prefixes[i] == 0x26 && op == 0xc4))
            continue;
        const uint8_t rejected[] = {prefixes[i], op, 7};
        cpu = split_cpu;
        memcpy(segment + COM_ENTRY, rejected, sizeof rejected);
        budget = 1;
        value = 0;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && !budget);
        assert(value == prefixes[i]);
        check_cpu(&cpu, &split_cpu);
        assert(!memcmp(segment + COM_ENTRY, rejected, sizeof rejected));
    }
}

static void les_movsb(void)
{
    /* Two spellings of 1200:0301, then a pair that only faults on use. */
    static const struct { uint16_t es, di; } pairs[] = {
        {0x11ff, 0x0311}, {0x1201, 0x02f1}, {0xffff, 0x0311}
    };
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu, expected = cpu;
        memcpy(segment, "\xc4\x3e\x01\x02\xa4", 5); /* LES DI,[0201]; MOVSB */
        assert(guest_write16(&map, cpu.ds, 0x201, pairs[i].di));
        assert(guest_write16(&map, cpu.ds, 0x203, pairs[i].es));
        size_t budget = 2;
        uint8_t value;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget);
        expected.ip += 4;
        expected.es = pairs[i].es;
        expected.reg[DI] = pairs[i].di;
        if (expected.es == 0xffff) {
            assert(stop == CPU_MEMORY);
            check_windows("[Dd]", "[Ee]", "[Ss]");
        } else {
            assert(stop == CPU_BUDGET);
            expected.ip++;
            expected.reg[SI]++;
            expected.reg[DI]++;
            check_windows("[Dd]", "[De]", "[Ss]");
        }
        check_cpu(&cpu, &expected);
    }
}

static void xlat_byte(void)
{
    static const struct {
        uint16_t base, offset;
        uint8_t index, value;
    } cases[] = {
        {0x0301, 0x0301, 0, 0x41},
        {0x0281, 0x0301, 0x80, 0xff},
        {0x0202, 0x0301, 0xff, 0}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = cases[i].base;
        cpu.reg[AX] = 0xa500 | cases[i].index;
        cpu.flags = i ? 0xffff : 0x0202;
        Cpu expected = cpu;
        segment[0] = 0xd7;
        assert(guest_write8(&map, cpu.ds, cases[i].offset, cases[i].value));
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip++;
        expected.reg[AX] = 0xa500 | cases[i].value;
        check_cpu(&cpu, &expected);
        char ds[] = "[Dd]";
        ds[1] = (char)cases[i].value;
        check_windows(ds, "[Ee]", "[Ss]");
        assert(segment[0] == 0xd7);
    }

    /* Fetch at FFFFh, then fetch at zero and wrap the data offset as well. */
    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[BX] = 0xff00;
    cpu.reg[AX] = 0x34ff;
    Cpu expected = cpu;
    wide[0xffff] = wide[0] = 0xd7;
    wide[0xffd7] = 0x55;
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip = 0;
    expected.reg[AX] = 0x34d7;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip++;
    expected.reg[AX] = 0x3455;
    check_cpu(&cpu, &expected);
    assert(wide[0xffff] == 0xd7 && wide[0] == 0xd7 && wide[0xffd7] == 0x55);

    cpu = copy_cpu;
    cpu.reg[BX] = 0xffff;
    cpu.reg[AX] = 0xfe01;
    expected = cpu;
    segment[COM_ENTRY] = 0xd7;
    segment[0] = 0x80;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip++;
    expected.reg[AX] = 0xfe80;
    check_cpu(&cpu, &expected);
    assert(segment[0] == 0x80);

    static const struct {
        uint16_t ds, offset;
        GuestDataMode mode;
    } special[] = {
        {0x40, 0x4a, GUEST_DISPLAY_UNAVAILABLE},
        {0xffff, 5, GUEST_DOS_DATA}
    };
    for (size_t i = 0; i < sizeof special / sizeof special[0]; ++i) {
        cpu = copy_cpu;
        cpu.ds = special[i].ds;
        cpu.reg[BX] = special[i].offset - 1;
        cpu.reg[AX] = 0x5a01;
        expected = cpu;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, special[i].mode)
               == CPU_BUDGET && !budget);
        expected.ip++;
        expected.reg[AX] = 0x5a00;
        check_cpu(&cpu, &expected);
    }
}

static void lds_lodsb(void)
{
    /* LDS SI,[SI]; LODSB. 1010:0301 aliases CS:0401, not any old window. */
    static const uint16_t segments[] = {0x1010, 0xffff};
    for (size_t i = 0; i < sizeof segments / sizeof segments[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[SI] = 0x201;
        Cpu expected = cpu;
        memcpy(segment, "\xc5\x34\xac", 3);
        assert(guest_write16(&map, cpu.ds, 0x201, 0x301));
        assert(guest_write16(&map, cpu.ds, 0x203, segments[i]));
        assert(guest_write8(&map, cpu.cs, 0x401, '!'));
        size_t budget = 2;
        uint8_t value;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget);
        expected.ip += 2;
        expected.ds = segments[i];
        expected.reg[SI] = 0x301;
        if (expected.ds == 0xffff) {
            assert(stop == CPU_MEMORY);
        } else {
            assert(stop == CPU_BUDGET);
            expected.ip++;
            expected.reg[SI]++;
            expected.reg[AX] = 0x1221;
        }
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void loaded_windows(void)
{
    /* MOV DS,[0301] via old DS; MOV ES,[BP] via SS; PUSH AX; MOVSB.
     * ES:0000 is unmapped, but ES:0119 aliases the next opcode at CS:0109. */
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[DI] = 0x119;
    Cpu expected = cpu;
    memcpy(segment, "\x8e\x1e\x01\x03\x8e\x46\x00\x50\xa4\xf4\x21", 11);
    memcpy(segment + 0x1201, "\x00\x12", 2);
    memcpy(segment + 0x3201, "\xff\x0f", 2);
    memcpy(segment + 0x2201, "\xcd\x21", 2);
    size_t budget = 5;
    uint8_t vector;
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_INT && !budget && vector == 0x21);
    expected.ds = 0x1200;
    expected.es = 0x0fff;
    expected.reg[SP] -= 2;
    expected.reg[SI]++;
    expected.reg[DI]++;
    expected.ip += 11;
    check_cpu(&cpu, &expected);
    check_windows("[\x00\x12]", "[\xcd\x21]", "[\x34\x12]");
    assert(segment[9] == 0xcd);
}

static void loaded_access_faults(void)
{
    /* MOV DS,DX or MOV ES,DX succeeds. Only MOVSB faults: masking
     * FFFF:0301 to 20 bits would incorrectly access mapped 0000:02F1. */
    for (unsigned load_es = 0; load_es < 2; ++load_es) {
        Cpu cpu = {.ip = COM_ENTRY, .flags = 0x0ad7};
        cpu.reg[DX] = 0xffff;
        cpu.reg[SI] = cpu.reg[DI] = 0x301;
        Cpu expected = cpu;
        segment[0x2f1] = '!';
        segment[0x301] = '?';
        memcpy(segment + COM_ENTRY, load_es ? "\x8e\xc2\xa4" : "\x8e\xda\xa4", 3);
        size_t budget = 3;
        uint8_t value;
        assert(cpu_run(&cpu, &full, &budget, &value) == CPU_MEMORY && budget == 1);
        if (load_es)
            expected.es = 0xffff;
        else
            expected.ds = 0xffff;
        expected.ip += 2;
        check_cpu(&cpu, &expected);
        assert(segment[0x2f1] == '!' && segment[0x301] == '?');
    }
}

static void cs_word_stores(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[DX] = 0xabcd;
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value;

    /* MOV [CS:0301],DX; MOV [0301],AX. Only the first store overrides DS. */
    memcpy(segment, "\x2e\x89\x16\x01\x03\x89\x06\x01\x03", 9);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 9;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x0200, "[\xcd\xab]", 4));
    assert(!memcmp(segment + 0x1200, "[\x34\x12]", 4));

    /* Prefix at FFFFh. MOV [CS:BP-2],AX overrides SS, not just DS. */
    cpu.ip = 0xffff;
    cpu.reg[BP] = 0x303;
    expected = cpu;
    segment[0xffff] = 0x2e;
    memcpy(segment, "\x89\x46\xfe", 3);
    memcpy(segment + 0x300, "[Cc]", 4);
    memcpy(segment + 0x3300, "[Ss]", 4);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 3;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x300, "[\x34\x12]", 4));
    assert(!memcmp(segment + 0x3300, "[Ss]", 4));
}

static void split_strings(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    segment[0] = 0xad; /* LODSW */
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip++;
    expected.reg[AX] = 0x6444;
    expected.reg[SI] += 2;
    check_cpu(&cpu, &expected);
    cpu = expected = split_cpu;
    memcpy(segment, "\xac\xa4", 2); /* LODSB then MOVSB */
    assert(step(&cpu, map) == CPU_BUDGET);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 0x1244;
    expected.reg[SI] += 2;
    expected.reg[DI]++;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[de]", "[Ss]");
}

static void split_stack(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment, "\x54\x5c", 2); /* PUSH SP; POP SP */
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip++;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x01\x03]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip++;
    check_cpu(&cpu, &expected);

    cpu = expected = split_cpu;
    memcpy(segment, "\xe8\x01\x00\xf4\xc2\x06\x00", 7); /* CALL 0104; HLT; RET 6 */
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x104;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x03\x01]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x103;
    expected.reg[SP] = 0x309;
    check_cpu(&cpu, &expected);
}

static void ds_stack(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    uint8_t value;
    size_t budget = 1;
    /* PUSH DS; MOV DS,AX; POP DS. Stop after the odd SS store. */
    memcpy(segment, "\x1e\x8e\xd8\x1f", 4);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip++;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x00\x11]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.ds = expected.reg[AX];
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip++;
    expected.ds = split_cpu.ds;
    expected.reg[SP] = 0x303;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x00\x11]");

    /* POP DS from an independent stack word. Only MOV AX,[0301] faults:
     * SS:0301 contains 'S','s', but 7353:0301 is unmapped. */
    map = split_map();
    cpu = split_cpu;
    cpu.reg[SP] = 0x301;
    expected = cpu;
    memcpy(segment, "\x1f\xa1\x01\x03", 4);
    budget = 3;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && budget == 1);
    expected.ip++;
    expected.reg[SP] = 0x303;
    expected.ds = 0x7353;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
}

static void ds_stack_wrap(void)
{
    Cpu cpu = split_cpu;
    /* Put CS one paragraph below SS so CS:FFFF misses the stack word. */
    cpu.cs = 0x0fff;
    cpu.ss = 0x1000;
    cpu.ds = 0xffff;
    cpu.ip = 0xffff;
    cpu.reg[SP] = 0;
    cpu.flags |= CPU_FLAG_DF;
    Cpu expected = cpu;
    assert(guest_write8(&com_map, cpu.cs, cpu.ip, 0x1e));
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 0;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(segment[0xfffe] == 0xff && segment[0xffff] == 0xff);

    cpu.ip = 0xffff;
    cpu.ds = 0;
    assert(guest_write8(&com_map, cpu.cs, cpu.ip, 0x1f));
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.reg[SP] = 0;
    check_cpu(&cpu, &expected);
}

static void ss_push_cs(void)
{
    GuestMemory map = {.bytes = segment, sizeof segment, 0x2100, 0x10000};
    Cpu cpu = split_cpu;
    cpu.cs = 0x0210;
    cpu.ds = 0x0310;
    cpu.es = 0x0410;
    cpu.ss = 0x0510;
    cpu.ip = 0x2550;
    cpu.reg[SP] = 0x90ee;
    cpu.flags = 0xfad7;
    Cpu expected = cpu;
    memcpy(segment + 0x2550, "\x36\x0e\x58", 3);
    memcpy(segment + 0xa0eb, "[Dd]", 4);
    memcpy(segment + 0xb0eb, "[Ee]", 4);
    memcpy(segment + 0xc0eb, "[Ss]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    map.length = 0x2551;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    map.length = 0xc0ee;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.reg[SP] -= 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xa0eb, "[Dd]", 4));
    assert(!memcmp(segment + 0xb0eb, "[Ee]", 4));
    assert(!memcmp(segment + 0xc0eb, "[\x10\x02]", 4));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip++;
    expected.reg[SP] += 2;
    expected.reg[AX] = expected.cs;
    check_cpu(&cpu, &expected);

    map = split_map();
    cpu = split_cpu;
    memcpy(segment, "\x36\x0e", 2);
    expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[SP] -= 2;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x00\x10]");

    cpu = copy_cpu;
    cpu.reg[SP] = COM_ENTRY + 2;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x36\x0e!", 3);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[SP] -= 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x00\x10!", 3));

    cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[SP] = 0;
    expected = cpu;
    wide[0xffff] = 0x36;
    wide[0] = 0x0e;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\0\x10", 2) && wide[0] == 0x0e);
}

static void push_cs(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.flags = 0xa55b; /* Include DF and reserved bits. */
    Cpu expected = cpu;
    memcpy(segment, "\x0e\x58", 2); /* PUSH CS; POP AX */
    size_t budget = 3;
    uint8_t value;
    for (map.length = 0x3201; map.length < 0x3203; ++map.length) {
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY);
        assert(budget == 0x3203 - map.length);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip++;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x00\x10]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip++;
    expected.reg[AX] = expected.cs;
    expected.reg[SP] = 0x303;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x00\x10]");
}

static void push_cs_wrap(void)
{
    /* Neither the linear continuation nor SS:0000 can supply the high byte. */
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 1;
    Cpu expected = cpu;
    wide[COM_ENTRY] = 0x0e;
    wide[0] = 0xa5;
    memcpy(wide + 0xfffe, "[Ss]", 4);
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "[Ss]", 4) && wide[0] == 0xa5);

    /* Both IP and SP wrap. CS:0000 and DS are outside the map. */
    cpu.cs = 0x0fff;
    cpu.ds = 0xffff;
    cpu.ip = 0xffff;
    cpu.reg[SP] = 0;
    expected = cpu;
    assert(guest_write8(&com_map, cpu.cs, cpu.ip, 0x0e));
    memcpy(segment + 0xfffd, "[Ss", 3);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xfffd, "[\xff\x0f", 3));
}

static void push_cs_budget(void)
{
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0x83;
    Cpu initial = cpu, expected = cpu;
    GuestMemory map = limited(com_map, 0);
    size_t budget = 0;
    uint8_t value;
    segment[COM_ENTRY] = 0x0e;
    memcpy(segment + 0x80, "[Ss]", 4);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    map.length = COM_ENTRY;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &initial);
    assert(!memcmp(segment + 0x80, "[Ss]", 4));

    /* Only the opcode fits. The next fetch costs nothing and leaves CS saved. */
    map.length++;
    expected.ip++;
    expected.reg[SP] = 0x81;
    for (size_t units = 1; units <= 2; ++units) {
        cpu = initial;
        budget = units;
        memcpy(segment + 0x80, "[Ss]", 4);
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(stop == (units == 1 ? CPU_BUDGET : CPU_FETCH) && budget == units - 1);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x80, "[\x00\x10]", 4));
    }

    /* SS:0001 aliases CS:0101. Saving 21CDh replaces two traps with INT 21h. */
    uint8_t bytes[] = {0x0e, 0xf4, 0xf4, ']'};
    map = (GuestMemory){.bytes = bytes, sizeof bytes, 0x21dd0, sizeof bytes};
    cpu = split_cpu;
    cpu.cs = 0x21cd;
    cpu.ss = 0x21dd;
    cpu.reg[SP] = 3;
    expected = cpu;
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT && !budget && value == 0x21);
    expected.ip = 0x103;
    expected.reg[SP] = 1;
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "\x0e\xcd\x21]", 4));
}

static void push_cs_call(void)
{
    /* PUSH CS; CALL word [0301]; POP AX. A bad target faults at CALL. */
    GuestMemory map = split_map();
    memcpy(segment, "\x0e\xff\x16\x01\x03\x58", 6);
    memcpy(segment + 0x1201, "\xff\x00", 2);
    memcpy(segment + 0x31fe, "[....]", 6);
    Cpu cpu = split_cpu, expected = cpu;
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
    expected.ip = 0x101;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31fe, "[..\x00\x10]", 6));

    /* Stop after the push, the near call and the same-CS return. */
    static const struct {
        uint16_t ip, sp;
        const char *frame;
    } checkpoints[] = {
        {0x101, 0x301, "[..\x00\x10]"},
        {0x109, 0x2ff, "[\x05\x01\x00\x10]"},
        {0x105, 0x303, "[\x05\x01\x00\x10]"}
    };
    memcpy(segment + 0x1201, "\x09\x01", 2);
    segment[9] = 0xcb;
    for (size_t i = 0; i < sizeof checkpoints / sizeof checkpoints[0]; ++i) {
        cpu = split_cpu;
        budget = i + 1;
        memcpy(segment + 0x31fe, "[....]", 6);
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip = checkpoints[i].ip;
        expected.reg[SP] = checkpoints[i].sp;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x31fe, checkpoints[i].frame, 6));
    }
    /* Build a fresh frame. Near RET consumes only the IP; POP AX recovers CS. */
    cpu = split_cpu;
    memcpy(segment + 0x31fe, "[....]", 6);
    segment[9] = 0xc3;
    budget = 4;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x106;
    expected.reg[SP] = 0x303;
    expected.reg[AX] = expected.cs;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31fe, "[\x05\x01\x00\x10]", 6));
}

static void retf_adjustment(void)
{
    static const struct {
        uint16_t cleanup, final_sp;
    } cases[] = {
        {0, 0x303}, {3, 0x306}, {0x8001, 0x8304}, {0xfcfd, 0}, {0xffff, 0x302}
    };
    GuestMemory map = split_map();
    Cpu initial = split_cpu;
    initial.reg[SP] = 0x2ff;
    segment[0] = 0xca;
    memcpy(segment + 0x31fe, "[\x09\x01\x00\x10]", 6);
    /* The map ends immediately after the frame. Cleanup skips unmapped bytes. */
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = initial, expected = cpu;
        segment[1] = (uint8_t)cases[i].cleanup;
        segment[2] = (uint8_t)(cases[i].cleanup >> 8);
        expected.ip = 0x109;
        expected.reg[SP] = cases[i].final_sp;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x31fe, "[\x09\x01\x00\x10]", 6));
    }

    static const struct {
        size_t length;
        uint16_t ip, cs;
        CpuStop stop;
    } faults[] = {
        {1, 0x109, 0x1000, CPU_FETCH},
        {2, 0x109, 0x1000, CPU_FETCH},
        {0x31ff, 0x109, 0x1000, CPU_MEMORY},
        {0x3200, 0x109, 0x1000, CPU_MEMORY},
        {0x3201, 0x109, 0x1000, CPU_MEMORY},
        {0x3202, 0x00ff, 0xffff, CPU_MEMORY},
        {0x3203, 0x00ff, 0xffff, CPU_FETCH},
        {0x3203, 0x00ff, 0x1000, CPU_FETCH}
    };
    for (size_t i = 0; i < sizeof faults / sizeof faults[0]; ++i) {
        Cpu cpu = initial;
        assert(guest_write16(&map, cpu.ss, 0x2ff, faults[i].ip));
        assert(guest_write16(&map, cpu.ss, 0x301, faults[i].cs));
        uint8_t frame[6], value = 0;
        memcpy(frame, segment + 0x31fe, sizeof frame);
        GuestMemory short_map = limited(map, faults[i].length);
        size_t budget = 2;
        assert(cpu_run(&cpu, &short_map, &budget, &value) == faults[i].stop && budget == 1);
        check_cpu(&cpu, &initial);
        assert(!memcmp(segment + 0x31fe, frame, sizeof frame));
    }

    /* Preserve the exact saved pair for an alias and a distinct mapped target. */
    for (unsigned cs = 0x1001; cs <= 0x1100; cs += 0xff) {
        Cpu cpu = initial, expected = cpu;
        uint16_t target = cs == 0x1001 ? 0xf9 : 0x109;
        memcpy(segment, "\xca\x03\x00", 3);
        assert(guest_write16(&map, cpu.ss, 0x2ff, target));
        assert(guest_write16(&map, cpu.ss, 0x301, (uint16_t)cs));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.cs = (uint16_t)cs;
        expected.ip = target;
        expected.reg[SP] = 0x306;
        check_cpu(&cpu, &expected);
    }

    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0xfffe;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\xca\x03\x00", 3);
    memcpy(wide + 0xfffe, "\x09\x01", 2);
    memcpy(wide, "\x00\x10", 2);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.reg[SP] = 5;
    expected.ip = 0x109;
    check_cpu(&cpu, &expected);
}

static void immediate_far_call(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    /* 1001:00F6 aliases CS:0106. Preserve the actual target pair. */
    memcpy(segment, "\x9a\xf6\x00\x01\x10\x90\xcb", 7);
    memcpy(segment + 0x31fe, "[abcd]", 6);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.cs = 0x1001;
    expected.ip = 0xf6;
    expected.reg[SP] -= 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31fe, "[\x05\x01\x00\x10]", 6));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected = split_cpu;
    expected.ip += 5;
    check_cpu(&cpu, &expected);

    /* SP=2 wraps between words. SP=1 or 3 straddles FFFF within a word. */
    for (unsigned sp = 1; sp <= 3; ++sp) {
        cpu = copy_cpu;
        cpu.reg[SP] = sp;
        expected = cpu;
        memcpy(wide + COM_ENTRY, "\x9a\x30\x01\x00\x10", 5);
        memset(wide, '!', 4);
        memset(wide + 0xfffd, '!', 4);
        assert(step(&cpu, wide_map) == (sp == 2 ? CPU_BUDGET : CPU_MEMORY));
        if (sp == 2) {
            expected.reg[SP] = 0xfffe;
            expected.ip = 0x130;
            assert(!memcmp(wide, "\x00\x10!!", 4));
            assert(!memcmp(wide + 0xfffd, "!\x05\x01!", 4));
        } else {
            assert(!memcmp(wide, "!!!!", 4) && !memcmp(wide + 0xfffd, "!!!!", 4));
        }
        check_cpu(&cpu, &expected);
    }

    /* Only the low byte of the second push fits below the map end. */
    cpu = copy_cpu;
    cpu.reg[SP] = 2;
    expected = cpu;
    GuestMemory short_map = limited(wide_map, 0xffff);
    assert(step(&cpu, short_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide, "!!!!", 4) && !memcmp(wide + 0xfffd, "!!!!", 4));

    /* Both immediates are latched before the stack overwrites them. */
    cpu = copy_cpu;
    cpu.reg[SP] = COM_ENTRY + 5;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x9a\x20\x01\x01\x10", 5);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.cs = 0x1001;
    expected.ip = 0x120;
    expected.reg[SP] -= 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x9a\x05\x01\x00\x10", 5));
}

static void interrupt_entry(void)
{
    /* The frame may replace the instruction and even the target byte. */
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0x107;
    cpu.flags = 0xffff;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\xcd\x60......", 8);
    size_t budget = 1;
    uint8_t vector;
    assert(cpu_run(&cpu, &com_map, &budget, &vector) == CPU_INT && !budget && vector == 0x60);
    assert(cpu_enter_interrupt(&cpu, &com_map, 0x1010, 1) == CPU_OK);
    expected.cs = 0x1010;
    expected.ip = 1;
    expected.reg[SP] = 0x101;
    expected.flags = 0xfcff;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\xcd\x02\x01\x00\x10\xd7\xff.", 8));
    assert(cpu_run(&cpu, &com_map, &budget, &vector) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);

    /* An INT ending at FFFFh returns to zero. */
    cpu = copy_cpu;
    cpu.ip = 0xfffe;
    wide[0xfffe] = 0xcd;
    wide[0xffff] = 0xff;
    wide[1] = 0xcf;
    budget = 1;
    assert(cpu_run(&cpu, &wide_map, &budget, &vector) == CPU_INT && !budget && vector == 0xff);
    assert(cpu_enter_interrupt(&cpu, &wide_map, cpu.cs, 1) == CPU_OK);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected = copy_cpu;
    expected.ip = 0;
    check_cpu(&cpu, &expected);

    for (unsigned sp = 0; sp <= 5; ++sp) {
        cpu = copy_cpu;
        cpu.ip = 0;
        cpu.reg[SP] = sp;
        expected = cpu;
        memset(wide, 0x5a, 6);
        memset(wide + 0xfffa, 0x5a, 8);
        if (sp & 1) {
            assert(cpu_enter_interrupt(&cpu, &wide_map, cpu.cs, 1) == CPU_MEMORY);
            expected.ip = 0xfffe;
            assert(!memcmp(wide, "ZZZZZZ", 6) && !memcmp(wide + 0xfffa, "ZZZZZZZZ", 8));
        } else {
            assert(cpu_enter_interrupt(&cpu, &wide_map, cpu.cs, 1) == CPU_OK);
            expected.ip = 1;
            expected.reg[SP] = (uint16_t)(sp - 6);
            expected.flags &= ~(CPU_FLAG_IF | CPU_FLAG_TF);
            uint16_t word;
            assert(guest_read16(&wide_map, cpu.ss, (uint16_t)(sp - 2), &word) && word == 0xfad7);
            assert(guest_read16(&wide_map, cpu.ss, (uint16_t)(sp - 4), &word) && word == cpu.cs);
            assert(guest_read16(&wide_map, cpu.ss, (uint16_t)(sp - 6), &word) && !word);
        }
        check_cpu(&cpu, &expected);
    }

    GuestMemory map = split_map();
    cpu = split_cpu;
    cpu.ip += 2;
    expected = split_cpu;
    assert(cpu_enter_interrupt(&cpu, &map, 0xffff, 0xffff) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
    map.length = 0x3202;
    assert(cpu_enter_interrupt(&cpu, &map, cpu.cs, 0x100) == CPU_MEMORY);
    expected.ip -= 2;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
}

static void interrupt_return(void)
{
    static const uint16_t offsets[] = {1, 0xfffa, 0xfffb, 0xfffc, 0xfffd, 0xfffe, 0xffff};
    for (size_t i = 0; i < sizeof offsets / sizeof offsets[0]; ++i) {
        uint16_t sp = offsets[i];
        Cpu cpu = copy_cpu;
        cpu.reg[SP] = sp;
        Cpu expected = cpu;
        wide[COM_ENTRY] = 0xcf;
        const uint16_t frame[] = {0x11, 0x1010, i & 1 ? 0 : 0xffff};
        for (unsigned j = 0; j < 3; ++j) {
            uint16_t offset = (uint16_t)(sp + 2 * j);
            if (offset != 0xffff)
                assert(guest_write16(&wide_map, cpu.ss, offset, frame[j]));
        }
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        int fault = sp >= 0xfffb && (sp & 1);
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == (fault ? CPU_MEMORY : CPU_BUDGET));
        assert(!budget);
        if (!fault) {
            expected.ip = 0x11;
            expected.cs = 0x1010;
            expected.reg[SP] = (uint16_t)(sp + 6);
            expected.flags = i & 1 ? 2 : 0x0fd7;
        }
        check_cpu(&cpu, &expected);
        for (unsigned j = 0; j < 3; ++j) {
            uint16_t offset = (uint16_t)(sp + 2 * j), word;
            if (offset != 0xffff)
                assert(guest_read16(&wide_map, cpu.ss, offset, &word) && word == frame[j]);
        }
    }

    GuestMemory map = split_map();
    memcpy(segment, "\xcf", 1);
    memcpy(segment + 0x3201, "\xff\xff\xff\xff\x00\x01", 6);
    for (unsigned n = 0; n <= 6; ++n) {
        Cpu cpu = split_cpu;
        cpu.reg[SP] = 0x301;
        Cpu expected = cpu;
        map.length = 0x3201 + n;
        assert(step(&cpu, map) == (n == 6 ? CPU_FETCH : CPU_MEMORY));
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x3201, "\xff\xff\xff\xff\x00\x01", 6));
    }
}

static void retf_alias(void)
{
    /* STOSB through ES:0009 replaces HLT at CS:0109. DS is unmapped.
     * The hand-built frame starts at SS:0001 (backing index 17). */
    uint8_t bytes[22] = {0xaa, 0xcb};
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x23550, sizeof bytes};
    memcpy(bytes + 8, "[\xf4\x21]", 4);
    memcpy(bytes + 16, "[\x09\x01\x45\x23]", 6);
    const Cpu initial = {
        {0x12cd, 2, 3, 4, 1, 6, 7, 9}, 0x2345, 0xffff, 0x2355, 0x2356, 0x100, 0xa55b
    };
    Cpu cpu = initial, expected = initial;
    size_t budget = 3;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT && !budget && value == 0x21);
    expected.reg[DI] = 8;
    expected.reg[SP] = 5;
    expected.ip = 0x10b;
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes + 8, "[\xcd\x21]", 4));
    assert(!memcmp(bytes + 16, "[\x09\x01\x45\x23]", 6));
}

static void retf_faults(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[SP] = 0x2ff;
    Cpu initial = cpu, expected = cpu;
    segment[0] = 0xcb;
    expected.ip = 0x109;
    expected.reg[SP] = 0x303;
    uint8_t value;
    size_t budget;

    /* Leave zero or one byte of each word, then retry with all four. */
    memcpy(segment + 0x31fe, "[\x09\x01\x00\x10]", 6);
    for (map.length = 0x31ff; map.length <= 0x3203; ++map.length) {
        budget = 1;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        int complete = map.length == 0x3203;
        assert(stop == (complete ? CPU_BUDGET : CPU_MEMORY) && !budget);
        check_cpu(&cpu, complete ? &expected : &initial);
        assert(!memcmp(segment + 0x31fe, "[\x09\x01\x00\x10]", 6));
    }

    /* An incomplete CS beats a bad IP. A complete frame needs a mapped target. */
    static const struct {
        const char *frame;
        size_t length;
        CpuStop stop;
    } cases[] = {
        {"[\xff\x00\x00\x10]", 0x3202, CPU_MEMORY},
        {"[\xff\x00\x00\x10]", 0x3203, CPU_FETCH},
        {"[\x09\x01\xff\xff]", 0x3203, CPU_FETCH}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        cpu = initial;
        map.length = cases[i].length;
        memcpy(segment + 0x31fe, cases[i].frame, 6);
        budget = 2;
        value = 0;
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop && budget == 1);

        check_cpu(&cpu, &initial);
        assert(!memcmp(segment + 0x31fe, cases[i].frame, 6) && segment[0] == 0xcb);

        map.length = 0x3203;
        memcpy(segment + 0x31ff, "\x09\x01\x00\x10", 4);
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x31fe, "[\x09\x01\x00\x10]", 6));
    }
}

static void retf_segments(void)
{
    GuestMemory map = split_map();
    for (unsigned cs = 0x1001; cs <= 0x1100; cs += 0xff) {
        Cpu cpu = split_cpu;
        cpu.reg[SP] = 0x2f1;
        segment[0] = 0xcb;
        uint16_t ip = cs == 0x1001 ? 0xf9 : 0x109;
        assert(guest_write16(&map, cpu.ss, 0x2f1, ip));
        assert(guest_write16(&map, cpu.ss, 0x2f3, cs));
        assert(step(&cpu, map) == CPU_BUDGET);
        assert(cpu.cs == cs && cpu.ip == ip && cpu.reg[SP] == 0x2f5);
    }
}

static void retf_wrap(void)
{
    /* Starting at zero, PUSH CS; CALL AX builds a frame at FFFC. */
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0;
    cpu.reg[AX] = 0x109;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\x0e\xff\xd0", 3);
    wide[0x109] = 0xcb;
    memcpy(wide + 0xfffb, "[....]xy", 8);
    memcpy(wide, "abc", 3);
    size_t budget = 3;
    uint8_t value;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x103;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffb, "[\x03\x01\x00\x10]xy", 8) && !memcmp(wide, "abc", 3));

    /* Only FFFE can wrap between words. At FFFD the second word straddles;
     * at FFFF the first does. Linear continuation is mapped but not usable. */
    memcpy(wide + 0xfffc, "[.\x03\x01]xy", 7);
    memcpy(wide, "\x00\x10]", 3);
    for (unsigned sp = 0xfffd; sp <= 0xffff; ++sp) {
        cpu = copy_cpu;
        cpu.ip = 0x109;
        cpu.reg[SP] = sp;
        expected = cpu;
        budget = 1;
        CpuStop stop = cpu_run(&cpu, &wide_map, &budget, &value);
        assert(!budget);
        if (sp == 0xfffe) {
            assert(stop == CPU_BUDGET);
            expected.ip = 0x103;
            expected.reg[SP] = 2;
        } else {
            assert(stop == CPU_MEMORY);
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + 0xfffc, "[.\x03\x01]xy", 7) && !memcmp(wide, "\x00\x10]", 3));
    }

    /* Return to the very last mapped byte, itself a RETF to offset zero. */
    cpu = copy_cpu;
    cpu.reg[SP] = 0x81;
    expected = cpu;
    segment[COM_ENTRY] = segment[0xffff] = 0xcb;
    memcpy(segment + 0x80, "[\xff\xff\x00\x10\x00\x00\x00\x10]", 10);
    for (int i = 0; i < 2; ++i) {
        budget = 1;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip = i ? 0 : 0xffff;
        expected.reg[SP] += 4;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x80, "[\xff\xff\x00\x10\x00\x00\x00\x10]", 10));
    }
}

static void retf_budget(void)
{
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0x81;
    Cpu initial = cpu, expected = cpu;
    GuestMemory map = limited(com_map, 0);
    size_t budget = 0;
    uint8_t value;
    segment[COM_ENTRY] = 0xcb;
    memcpy(segment + 0x80, "[\x03\x01\x00\x10]", 6);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    map.length = COM_ENTRY;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &initial);

    /* Check one target byte only. The next unit faults there, not at RETF. */
    map.length = 0x104;
    expected.ip = 0x103;
    expected.reg[SP] = 0x85;
    for (int trap = 0; trap <= 1; ++trap) {
        segment[0x103] = trap ? 0xf4 : 0xcd;
        for (size_t units = 1; units <= 2; ++units) {
            cpu = initial;
            budget = units;
            CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
            assert(!budget);
            if (units == 1)
                assert(stop == CPU_BUDGET);
            else if (trap)
                assert(stop == CPU_UNSUPPORTED && value == 0xf4);
            else
                assert(stop == CPU_FETCH);
            check_cpu(&cpu, &expected);
            assert(!memcmp(segment + 0x80, "[\x03\x01\x00\x10]", 6));
        }
    }
}

/* POP m16 and MOV m16,imm16 accept the same 24 memory /0 destinations. */
static void store_mem_modrm(uint8_t op, uint16_t flags)
{
    /* Four 32-byte windows. Expected backing indices for no displacement
     * (direct 9), disp8 -2 (except [BP+0]) and disp16 FFFDh (wrap). */
    enum { D = 32, S = 96 };
    static const uint8_t dest[3][8] = {
        {D+20, D+22, S+24, S+26, D+13, D+15, D+9,  D+7},
        {D+18, D+20, S+22, S+24, D+11, D+13, S+11, D+5},
        {D+17, D+19, S+21, S+23, D+10, D+12, S+8,  D+4}
    };
    const Cpu initial = {
        {0x1234, 2, 3, 7, 29, 11, 13, 15}, 0x1000, 0x1002, 0x1004, 0x1006, 0, flags
    };
    uint8_t bytes[128], result[sizeof bytes];
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    for (unsigned byte = 0; byte < 256; ++byte) {
        unsigned mod = byte >> 6, rm = byte & 7;
        int direct = mod == 0 && rm == 6;
        Cpu cpu = initial, expected = cpu;
        memset(bytes, 0xa5, sizeof bytes);
        unsigned length = direct || mod == 2 ? 4 : mod == 1 ? 3 : 2;
        bytes[0] = op;
        bytes[1] = byte;
        if (direct)
            memcpy(bytes + 2, "\x09\x00", 2);
        else if (mod == 1)
            bytes[2] = rm == 6 ? 0 : 0xfe;
        else if (mod == 2)
            memcpy(bytes + 2, "\xfd\xff", 2);
        if (op == 0xc7) {
            memcpy(bytes + length, "\x39\x8b", 2);
            length += 2;
        }
        memcpy(bytes + S + 29, "Ss", 2);
        memcpy(result, bytes, sizeof bytes);
        size_t budget = length;
        uint8_t value = 0;
        /* Even rejected forms must first fetch the complete encoding. */
        for (map.length = 1; map.length < length; ++map.length) {
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH);
            assert(budget == length - map.length && !value);
            check_cpu(&cpu, &expected);
            assert(!memcmp(bytes, result, sizeof bytes));
        }
        int supported = mod != 3 && !(byte & 0x38);
        if (!supported) {
            /* A complete but unsupported encoding wins over unmapped data. */
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
            assert(!budget && value == op);
            check_cpu(&cpu, &expected);
            assert(!memcmp(bytes, result, sizeof bytes));
            budget = 1;
            value = 0;
        }
        map.length = sizeof bytes;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget);
        if (supported) {
            assert(stop == CPU_BUDGET);
            expected.ip = length;
            if (op == 0x8f)
                expected.reg[SP] = 31;
            memcpy(result + dest[mod][rm], op == 0x8f ? "Ss" : "\x39\x8b", 2);
        } else {
            assert(stop == CPU_UNSUPPORTED && value == op);
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(bytes, result, sizeof bytes));
    }
}

static void pop_mem_bounds(void)
{
    /* POP [0301]. Swap DS and SS to truncate each word independently. */
    for (int short_dest = 0; short_dest <= 1; ++short_dest) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[SP] = 0x301;
        if (short_dest) {
            cpu.ds = split_cpu.ss;
            cpu.ss = split_cpu.ds;
        }
        Cpu expected = cpu;
        memcpy(segment, "\x8f\x06\x01\x03", 4);
        size_t budget = 3;
        uint8_t value;
        for (map.length = 0x3201; map.length < 0x3203; ++map.length) {
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY);
            assert(budget == 0x3203 - map.length);
            check_cpu(&cpu, &expected);
            check_windows("[Dd]", "[Ee]", "[Ss]");
        }
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.reg[SP] = 0x303;
        check_cpu(&cpu, &expected);
        const char *result = short_dest ? "[Dd]" : "[Ss]";
        check_windows(result, "[Ee]", result);
        assert(!memcmp(segment, "\x8f\x06\x01\x03", 4));
    }
}

static void unsupported_word_prefixes(uint8_t op, uint8_t modrm)
{
    /* 26, F2 and F3 have separate exhaustive follower tests. */
    static const uint8_t prefixes[] = {0x2e, 0x36, 0x3e, 0xf0};
    GuestMemory map = split_map();
    for (size_t i = 0; i < sizeof prefixes; ++i) {
        Cpu cpu = split_cpu;
        cpu.reg[SP] = 0x301;
        Cpu expected = cpu;
        const uint8_t code[] = {prefixes[i], op, modrm, 1, 3};
        if ((prefixes[i] == 0x3e && (op == 0xc7 || (op == 0xff && modrm == 0x26))) || (prefixes[i] == 0x36 && (op == 0x0e || op == 0xc7)))
            continue;
        if (prefixes[i] == 0x36 && op == 0xff && (modrm == 0x36 || modrm == 0x0e || modrm == 0x06))
            continue; /* PUSH, DEC and INC through SS */
        if (prefixes[i] == 0x2e && (op == 0xc7 || op == 0x8f || (op == 0xff && (modrm == 0x26 || modrm == 0x16 || modrm == 0x36 || modrm == 0x0e || modrm == 0x06))))
            continue; /* POP, DEC, PUSH, near CALL and JMP support CS memory. */
        memcpy(segment, code, sizeof code);
        size_t budget = 2;
        uint8_t value = 0;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && budget == 1);
        assert(value == prefixes[i] && !memcmp(segment, code, sizeof code));
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void pop_mem_aliases(void)
{
    /* DS:0201 aliases SS:0301. Check both overlap directions and equality. */
    static const char *const results[] = {"[ABBy]", "[xABy]", "[xAAB]"};
    Cpu cpu = copy_cpu;
    cpu.ds = 0x1010;
    cpu.reg[SP] = 0x301;
    Cpu expected = cpu;
    expected.ip += 4;
    expected.reg[SP] += 2;
    for (unsigned i = 0; i < 3; ++i) {
        Cpu attempt = cpu;
        const uint8_t code[] = {0x8f, 6, i, 2};
        memcpy(segment + COM_ENTRY, code, sizeof code);
        memcpy(segment + 0x2ff, "[xABy]", 6);
        assert(step(&attempt, com_map) == CPU_BUDGET);
        check_cpu(&attempt, &expected);
        assert(!memcmp(segment + 0x2ff, results[i], 6));
    }

    /* DS:0004 replaces the next instruction at CS:0104 with INT 21h. */
    memcpy(segment + COM_ENTRY, "\x8f\x06\x04\x00\xf4\xf4", 6);
    memcpy(segment + 0x300, "[\xcd\x21]", 4);
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_INT && !budget && value == 0x21);
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x8f\x06\x04\x00\xcd\x21", 6));
    assert(!memcmp(segment + 0x300, "[\xcd\x21]", 4));
}

static void pop_mem_wrap(void)
{
    /* Both offset zero and the linear continuation are mapped. */
    Cpu cpu = copy_cpu, expected;
    uint8_t value;
    size_t budget = 2;
    cpu.reg[SP] = 0x301;
    memcpy(wide + 0x300, "[AB]", 4);
    memcpy(wide + 0x400, "[xy]", 4);
    memcpy(wide + 0xfffd, "\x8f\x06\x01\x04", 4);
    wide[0] = 4;
    cpu.ip = 0xfffd; /* disp16 starts at FFFFh */
    expected = cpu;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[AB]", 4) && !memcmp(wide + 0x400, "[xy]", 4));

    wide[0xffff] = 0x8f;
    memcpy(wide, "\x06\x01\x04", 3);
    cpu.ip = 0xffff; /* ModR/M at 0000h */
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 3;
    expected.reg[SP] = 0x303;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x400, "[AB]", 4));

    memcpy(wide + COM_ENTRY, "\x8f\x07", 2); /* POP [BX] */
    /* Put the source, then the destination, at FFFFh and retry at FFFEh. */
    static const unsigned edge[] = {SP, BX};
    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.reg[SP] = cpu.reg[BX] = 0x301;
        cpu.reg[edge[i]] = 0xffff;
        expected = cpu;
        memcpy(wide + 0x300, "[AB]", 4);
        memcpy(wide + 0xfffd, "[XY]", 4);
        budget = 2;
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + 0xfffd, "[XY]", 4) && !memcmp(wide + 0x300, "[AB]", 4));
        assert(!memcmp(wide, "\x06\x01\x04", 3));

        cpu.reg[edge[i]] = 0xfffe;
        expected = cpu;
        expected.reg[SP] = edge[i] == SP ? 0 : 0x303;
        expected.ip += 2;
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        const char *result = edge[i] == SP ? "[XY]" : "[AB]";
        assert(!memcmp(wide + 0xfffd, result, 4) && !memcmp(wide + 0x300, result, 4));
    }
}

static void pop_mem_budget(void)
{
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0x81;
    cpu.flags = 0;
    Cpu initial = cpu, expected = cpu;
    GuestMemory map = limited(com_map, 0);
    size_t budget = 0;
    uint8_t value;
    memcpy(segment + COM_ENTRY, "\x8f\x06\x91\x00\x8f\x06\xff\xff", 8);
    memcpy(segment + 0x80, "[ABCD]", 6);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    map.length = COM_ENTRY;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &initial);

    /* First POP commits even if the next fetch or the next store fails. */
    expected.ip += 4;
    expected.reg[SP] += 2;
    static const struct { size_t length, units, left; CpuStop stop; } cases[] = {
        {4, 1, 0, CPU_BUDGET},
        {4, 2, 1, CPU_FETCH},
        {8, 3, 1, CPU_MEMORY}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        cpu = initial;
        budget = cases[i].units;
        map.length = COM_ENTRY + cases[i].length;
        memcpy(segment + 0x90, "[xy]", 4);
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop);
        assert(budget == cases[i].left);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x80, "[ABCD]", 6) && !memcmp(segment + 0x90, "[AB]", 4));
    }
}

enum { DEC_FLAGS = CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_ZF | CPU_FLAG_SF | CPU_FLAG_OF };

static void ff_modrm(void)
{
    /* Independent offsets for no displacement (direct 9), disp8 -2
     * and disp16 FFFDh (wrap). Four 32-byte windows start at CS, DS, ES, SS. */
    static const uint8_t offsets[3][8] = {
        {20, 22, 24, 26, 13, 15, 9, 7},
        {18, 20, 22, 24, 11, 13, 9, 5},
        {17, 19, 21, 23, 10, 12, 8, 4}
    };
    const Cpu initial = {
        {28, 25, 18, 7, 31, 11, 13, 15}, 0x1000, 0x1002, 0x1004, 0x1006, 0, 0xa55b
    };
    uint8_t bytes[128], expected_bytes[sizeof bytes];
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    for (unsigned byte = 0; byte < 256; ++byte) {
        unsigned mod = byte >> 6, rm = byte & 7;
        unsigned group = (byte >> 3) & 7;
        int call = group == 2, jump = group == 4, push = group == 6;
        int far_transfer = (group == 3 || group == 5) && mod != 3;
        int direct = mod == 0 && rm == 6;
        unsigned operand_index = 0;
        unsigned length = direct || mod == 2 ? 4 : mod == 1 ? 3 : 2;
        Cpu cpu = initial, expected = cpu;
        uint16_t operand = cpu.reg[rm];
        memset(bytes, 0xa5, sizeof bytes);
        bytes[0] = 0xff;
        bytes[1] = byte;
        map.length = mod == 3 && !call && !push ? 32 : sizeof bytes; /* JMP SP needs no stack. */
        if (mod != 3) {
            unsigned at = offsets[mod][rm];
            bytes[2] = direct ? 9 : mod == 1 ? 0xfe : 0xfd;
            bytes[3] = mod == 2 ? 0xff : 0;
            memcpy(bytes + at, "\x40\x00", 2);
            memcpy(bytes + 32 + at, "\x50\x00", 2);
            memcpy(bytes + 64 + at, "\x60\x00", 2);
            memcpy(bytes + 96 + at, "\x70\x00", 2);
            int uses_ss = rm == 2 || rm == 3 || (rm == 6 && !direct);
            operand_index = (uses_ss ? 96 : 32) + at;
            operand = uses_ss ? 0x70 : 0x50;
            if (far_transfer)
                memcpy(bytes + operand_index + 2, "\xff\x0f", 2);
        }
        memcpy(expected_bytes, bytes, sizeof bytes);
        size_t budget = 1;
        uint8_t value = 0;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget);
        if (group <= 1 && mod != 3) {
            assert(stop == CPU_BUDGET);
            expected.ip = length;
            expected_bytes[operand_index] = group ? operand - 1 : operand + 1;
            expected.flags = initial.flags & ~DEC_FLAGS;
            if (group) /* DEC borrows from bit 4 for both input words. */
                expected.flags |= CPU_FLAG_AF;
            if (operand == 0x70)
                expected.flags |= CPU_FLAG_PF;
        } else if (far_transfer) {
            assert(stop == CPU_BUDGET);
            expected.cs = 0x0fff;
            expected.ip = operand;
            if (group == 3) {
                expected.reg[SP] = 27;
                expected_bytes[96 + 27] = (uint8_t)length;
                expected_bytes[96 + 28] = 0;
                expected_bytes[96 + 29] = 0;
                expected_bytes[96 + 30] = 0x10;
            }
        } else if (call || jump || push) {
            assert(stop == CPU_BUDGET);
            expected.ip = push ? length : operand;
            if (call || push) {
                expected.reg[SP] = 29;
                unsigned saved = call ? length : byte == 0xf4 ? 29 : operand;
                expected_bytes[96 + 29] = (uint8_t)saved;
                expected_bytes[96 + 30] = (uint8_t)(saved >> 8);
            }
        } else {
            assert(stop == CPU_UNSUPPORTED && value == 0xff);
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(bytes, expected_bytes, sizeof bytes));
    }
}

static void dec_mem_edges(void)
{
    static const struct { uint16_t input, result, flags; } cases[] = {
        {0x0000, 0xffff, 0x094}, /* borrow must not set CF */
        {0x0001, 0x0000, 0x044},
        {0x0002, 0x0001, 0},
        {0x0010, 0x000f, 0x014},
        {0x0100, 0x00ff, 0x014},
        {0x0101, 0x0100, 0x004}, /* low byte even, word nonzero */
        {0x8000, 0x7fff, 0x814},
        {0x8001, 0x8000, 0x084},
        {0xffff, 0xfffe, 0x080}
    };
    GuestMemory map = split_map();
    memcpy(segment, "\xff\x0e\x01\x03", 4); /* DEC word [0301] */
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned set = 0; set <= 1; ++set) {
            Cpu cpu = split_cpu;
            cpu.flags = set ? 0xffff : 0;
            cpu.reg[SP] = 0xffff; /* Neither stack nor CS:input need be mapped. */
            Cpu expected = cpu;
            expected.ip += 4;
            expected.flags = (cpu.flags & ~DEC_FLAGS) | cases[i].flags;
            segment[0x1201] = (uint8_t)cases[i].input;
            segment[0x1202] = cases[i].input >> 8;
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            char result[] = {'[', (char)cases[i].result, (char)(cases[i].result >> 8), ']'};
            check_windows(result, "[Ee]", "[Ss]");
        }
    }
}

static void dec_mem_retry(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BP] = 0xffff;
    cpu.reg[SI] = 0x302;
    cpu.reg[SP] = 0xffff;
    Cpu expected = cpu;
    memcpy(segment, "\xff\x0a", 2); /* [BP+SI] wraps to SS:0301, not DS:0301. */
    memcpy(segment + 0x3200, "[\x00\x80]", 4);
    uint8_t value;
    for (map.length = 0x3201; map.length < 0x3203; ++map.length) {
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[\x00\x80]");
    }
    size_t budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.flags = (expected.flags & ~DEC_FLAGS) | 0x814;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\xff\x7f]");
}

static void dec_mem_wrap(void)
{
    Cpu cpu = copy_cpu;
    cpu.ip = 0xfffd;
    Cpu expected = cpu;
    memcpy(wide + 0xfffd, "\xff\x0e\x01\x03", 4);
    wide[0] = 3; /* Neither continuation can complete a disp16 at FFFFh. */
    memcpy(wide + 0x300, "[Dd]", 4);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[Dd]", 4));

    /* IP wraps to fetch ModR/M, but the data word cannot wrap. */
    cpu.ip = cpu.reg[SI] = 0xffff;
    expected = cpu;
    memcpy(wide + 0xfffd, "[\x00\xff]", 4);
    wide[0] = 0x0c; /* DEC word [SI] */
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x00\xff]", 4) && wide[0] == 0x0c);
    cpu.reg[SI] = 0xfffe; /* FF00 -> FEFF overwrites the fetched opcode. */
    expected = cpu;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 1;
    expected.flags = (expected.flags & ~DEC_FLAGS) | 0x094;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xfe]", 4) && wide[0] == 0x0c);
}

static void dec_mem_budget(void)
{
    static const struct { size_t length, units, left; CpuStop stop; } cases[] = {
        {0, 0, 0, CPU_MEMORY},
        {COM_ENTRY, 0, 0, CPU_BUDGET},
        {COM_ENTRY, 1, 1, CPU_FETCH},
        {COM_ENTRY + 2, 1, 0, CPU_BUDGET},
        {COM_ENTRY + 2, 2, 1, CPU_FETCH}
    };
    memcpy(segment + COM_ENTRY, "\xff\x0c", 2);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu;
        cpu.reg[SI] = 0x91;
        Cpu expected = cpu;
        GuestMemory map = limited(com_map, cases[i].length);
        memcpy(segment + 0x90, "[\x01\x00]", 4);
        size_t budget = cases[i].units;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop && budget == cases[i].left);
        if (map.length == COM_ENTRY + 2) {
            expected.ip += 2;
            expected.flags = (expected.flags & ~DEC_FLAGS) | 0x044;
            assert(!memcmp(segment + 0x90, "[\x00\x00]", 4));
        } else {
            assert(!memcmp(segment + 0x90, "[\x01\x00]", 4));
        }
        check_cpu(&cpu, &expected);
    }
}

static void dec_mem_alias(void)
{
    /* DS:0004 aliases CS:0104. Decrementing 21CEh produces INT 21h. */
    for (size_t units = 1; units <= 2; ++units) {
        Cpu cpu = copy_cpu;
        cpu.ds = 0x1010;
        Cpu expected = cpu;
        memcpy(segment + COM_ENTRY, "\xff\x0e\x04\x00\xce\x21]", 7);
        size_t budget = units;
        uint8_t value;
        CpuStop stop = cpu_run(&cpu, &com_map, &budget, &value);
        assert(!budget);
        if (units == 1)
            assert(stop == CPU_BUDGET);
        else
            assert(stop == CPU_INT && value == 0x21);
        expected.ip += units == 1 ? 4 : 6;
        expected.flags &= ~DEC_FLAGS;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + COM_ENTRY, "\xff\x0e\x04\x00\xcd\x21]", 7));
    }
}

static void es_indirect_far_call(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x05ee;
    Cpu expected = cpu;
    memcpy(segment, "\x26\xff\x5f\x1c\x90\xcb", 6);
    memcpy(segment + 0x250a, "\xf5\x00\x01\x10", 4);
    memcpy(segment + 0x31fe, "[abcd]", 6);
    uint8_t value;
    size_t budget = 0;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.cs = 0x1001;
    expected.ip = 0xf5;
    expected.reg[SP] -= 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31fe, "[\x04\x01\x00\x10]", 6));
    assert(!memcmp(segment + 0x250a, "\xf5\x00\x01\x10", 4));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected = split_cpu;
    expected.reg[BX] = 0x05ee;
    expected.ip += 4;
    check_cpu(&cpu, &expected);

    for (unsigned rm = 0; rm < 8; ++rm) {
        cpu = split_cpu;
        segment[2] = (uint8_t)(0xd8 + rm);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && !budget);
        assert(value == 0x26);
        check_cpu(&cpu, &split_cpu);
        assert(!memcmp(segment + 0x31fe, "[\x04\x01\x00\x10]", 6));
    }

    /* Odd ES:BP aliases SS:0301. Read the entire pointer before either push. */
    cpu = split_cpu;
    cpu.reg[BP] = 0x1301;
    cpu.reg[SP] = 0x305;
    expected = cpu;
    memcpy(segment, "\x26\xff\x5e\x00", 4);
    memcpy(segment + 0x3200, "[\xdc\x01\x90\x10]", 6);
    map.length = 0x3205;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.cs = 0x1090;
    expected.ip = 0x1dc;
    expected.reg[SP] -= 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3200, "[\x04\x01\x00\x10]", 6));

    /* Incomplete pointer, then unmapped target, then only the IP slot maps. */
    cpu = split_cpu;
    cpu.reg[SP] = 0x305;
    expected = cpu;
    memcpy(segment, "\x26\xff\x1e\x01\x03", 5);
    memcpy(segment + 0x2201, "\x05\x23\x00\x10", 4);
    memcpy(segment + 0x3200, "[abcd]", 6);
    map.length = 0x2204;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    ++map.length;
    assert(step(&cpu, map) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    segment[0x2201] = 4;
    map.length = 0x3204;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3200, "[abcd]", 6));

    cpu = copy_cpu;
    cpu.reg[SP] = 2;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\xff\x1e\xfd\xff", 5);
    memcpy(wide + 0xfffd, "\x30\x01\x00\x10", 4);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "\x30\x01\x00\x10", 4));
    wide[COM_ENTRY + 3] = 0xfc;
    memcpy(wide + 0xfffc, "\x30\x01\x00\x10", 4);
    memcpy(wide, "!!", 2);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 0x130;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffc, "\x30\x01\x05\x01", 4));
    assert(!memcmp(wide, "\x00\x10", 2));

    /* CS push would fit, but IP push lacks its high byte. */
    cpu = copy_cpu;
    cpu.reg[SP] = 2;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x26\xff\x1e\x00\x02", 5);
    memcpy(wide + 0x200, "\x30\x01\x00\x10", 4);
    memcpy(wide, "!!", 2);
    assert(step(&cpu, limited(wide_map, 0xffff)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide, "!!", 2) && !memcmp(wide + 0xfffe, "\x05\x01", 2));
}

static void indirect_far_call(void)
{
    GuestMemory map = split_map();
    map.length = sizeof segment;
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\xff\x1e\x70\x13\x90\xcb", 6);
    memcpy(segment + 0x2270, "\xf5\x00\x01\x10", 4);
    memcpy(segment + 0x31fe, "[abcd]", 6);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.cs = 0x1001;
    expected.ip = 0xf5;
    expected.reg[SP] -= 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31fe, "[\x04\x01\x00\x10]", 6));
    assert(!memcmp(segment + 0x2270, "\xf5\x00\x01\x10", 4));
    assert(step(&cpu, map) == CPU_BUDGET);
    expected = split_cpu;
    expected.ip += 4;
    check_cpu(&cpu, &expected);

    /* SS:BP is odd and both pointer words alias the return frame. */
    map = split_map();
    cpu = split_cpu;
    cpu.reg[SP] = 0x305;
    expected = cpu;
    memcpy(segment, "\xff\x5e\x00", 3);
    memcpy(segment + 0x3201, "\xdc\x01\x90\x10", 4);
    map.length = 0x3205;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.cs = 0x1090;
    expected.ip = 0x1dc;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3201, "\x03\x01\x00\x10", 4));

    /* A missing pointer byte precedes an unmapped target, then a bad stack. */
    cpu = split_cpu;
    cpu.reg[SP] = 1;
    expected = cpu;
    memcpy(segment, "\xff\x1e\x01\x03", 4);
    memcpy(segment + 0x1201, "\x05\x13\x00\x10", 4);
    map.length = 0x1204;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    map.length++;
    assert(step(&cpu, map) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    segment[0x1201] = 4;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);

    for (unsigned sp = 0; sp <= 3; ++sp) {
        cpu = copy_cpu;
        cpu.reg[SP] = sp;
        expected = cpu;
        memcpy(wide + COM_ENTRY, "\xff\x1e\xfd\xff", 4);
        memcpy(wide + 0xfffd, "\x30\x01\x00\x10", 4);
        assert(step(&cpu, wide_map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        wide[COM_ENTRY + 2] = 0xfc;
        memcpy(wide + 0xfffc, "\x30\x01\x00\x10", 4);
        memset(wide, '!', 2);
        if (sp == 2) {
            /* The first push fits at zero. The second lacks its high byte. */
            memcpy(wide + COM_ENTRY, "\xff\x1e\x00\x02", 4);
            memcpy(wide + 0x200, "\x30\x01\x00\x10", 4);
            assert(step(&cpu, limited(wide_map, 0xffff)) == CPU_MEMORY);
            check_cpu(&cpu, &expected);
            assert(!memcmp(wide, "!!", 2) && wide[0xfffe] == 0);
            memcpy(wide + COM_ENTRY, "\xff\x1e\xfc\xff", 4);
        }
        assert(step(&cpu, wide_map) == (sp & 1 ? CPU_MEMORY : CPU_BUDGET));
        if (sp == 0 || sp == 2) {
            expected.ip = 0x130;
            expected.reg[SP] = (uint16_t)(sp - 4u);
            assert(!memcmp(wide + expected.reg[SP], "\x04\x01", 2));
            assert(!memcmp(wide + (uint16_t)(sp - 2u), "\x00\x10", 2));
        } else {
            assert(!memcmp(wide, "!!", 2));
            assert(!memcmp(wide + 0xfffc, "\x30\x01\x00\x10", 4));
        }
        check_cpu(&cpu, &expected);
    }
}

static void indirect_far_jump(void)
{
    GuestMemory map = split_map();
    map.length = sizeof segment;
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\xff\x2e\xb4\x0b", 4);
    memcpy(segment + 0x1ab4, "\xc1\x00\x51\x12", 4);
    segment[0x24d1] = 0x40; /* 1251:00C1 aliases 1000:25D1 */
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.cs = 0x1251;
    expected.ip = 0xc1;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x1ab4, "\xc1\x00\x51\x12", 4));
    check_windows("[Dd]", "[Ee]", "[Ss]");

    map = split_map();
    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\xff\x6e\x00", 3); /* SS:0301 odd BP */
    memcpy(segment + 0x3201, "\x05\x33\x00\x10", 4);
    map.length = 0x3205;
    assert(step(&cpu, map) == CPU_FETCH); /* One byte past the map. */
    check_cpu(&cpu, &expected);
    map.length++;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x3305;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3201, "\x05\x33\x00\x10", 4));

    map = (GuestMemory){.bytes = wide, sizeof wide, 0x10000, sizeof wide};
    cpu = split_cpu;
    cpu.ds = cpu.cs;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\xff\x2e\xfd\xff", 4);
    memcpy(wide + 0xfffd, "\x00\x01\x00\x10", 4);
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    wide[COM_ENTRY + 2] = 0xfc;
    memcpy(wide + 0xfffc, "\xff\xff\x00\x10", 4);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0xffff;
    check_cpu(&cpu, &expected);
}

static void indirect_jmp_routing(void)
{
    GuestMemory map = split_map();
    memcpy(segment + 0x1201, "\x09\x01", 2);
    memcpy(segment + 0x3201, "\x11\x01", 2);
    memcpy(segment + 9, "\xcd\x21", 2);
    memcpy(segment + 17, "\xcd\x20", 2);
    for (int bp = 0; bp <= 1; ++bp) {
        Cpu cpu = split_cpu, expected = cpu;
        memcpy(segment, bp ? "\xff\x66\x00\xf4" : "\xff\x26\x01\x03", 4);
        segment[4] = 0xf4;
        size_t budget = 2;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT && !budget);
        assert(value == (bp ? 0x20 : 0x21));
        expected.ip = bp ? 0x113 : 0x10b;
        check_cpu(&cpu, &expected);
        check_windows("[\x09\x01]", "[Ee]", "[\x11\x01]");
    }

    /* Both operands name 00FFh, mapped through DS and SS but not CS.
     * Even on the last unit the jump must fail. Repair the operand and retry. */
    for (int reg = 0; reg <= 1; ++reg) {
        Cpu cpu = split_cpu;
        cpu.reg[AX] = 0xff;
        Cpu expected = cpu;
        memcpy(segment, reg ? "\xff\xe0\xf4\xf4" : "\xff\x26\x01\x03", 4);
        memcpy(segment + 0x1201, "\xff\x00", 2);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
        check_cpu(&cpu, &expected);
        check_windows("[\xff\x00]", "[Ee]", "[\x11\x01]");
        if (reg)
            cpu.reg[AX] = expected.reg[AX] = 0x109;
        else
            memcpy(segment + 0x1201, "\x09\x01", 2);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip = 0x109;
        check_cpu(&cpu, &expected);
    }
}

static void indirect_jmp_wrap(void)
{
    /* Both offset zero and the next linear byte exist, but a word at
     * FFFFh is invalid as either an encoded disp16 or a data operand. */
    Cpu cpu = copy_cpu, expected;
    size_t budget = 3;
    uint8_t value;
    memcpy(wide + 0xfffd, "\xff\x26\x01\x03", 4);
    wide[0] = 3;
    cpu.ip = 0xfffd;
    expected = cpu;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && budget == 2);
    check_cpu(&cpu, &expected);
    cpu.ip = expected.ip = COM_ENTRY;
    memcpy(wide + COM_ENTRY, "\xff\x26\xff\xff", 4);
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    wide[COM_ENTRY + 2] = 0xfe;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x126;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "\xff\x26\x01\x03", 4) && wide[0] == 3);

    /* Wrap between opcode and ModR/M, then use FFFFh as a byte target. */
    wide[0xffff] = 0xff;
    wide[0] = 0xe4; /* JMP SP */
    cpu.ip = 0xffff;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 0xfffe;
    check_cpu(&cpu, &expected);
    memcpy(wide + COM_ENTRY, "\xff\xe0", 2);
    wide[0xffff] = 0xcd;
    wide[0] = 0x21;
    cpu.ip = COM_ENTRY;
    cpu.reg[AX] = expected.reg[AX] = 0xffff;
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_INT && !budget && value == 0x21);
    expected.ip = 1;
    check_cpu(&cpu, &expected);
}

static void indirect_jmp_budget(void)
{
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x103;
    Cpu initial = cpu, expected = cpu;
    GuestMemory map = limited(com_map, 0);
    size_t budget = 0;
    uint8_t value;
    memcpy(segment + COM_ENTRY, "\xff\xe0\xf4\xcd\x21", 5);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    map.length = COM_ENTRY;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &initial);

    /* The target byte fits, not its INT vector. Only the second unit faults. */
    map.length = COM_ENTRY + 4;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x103;
    check_cpu(&cpu, &expected);
    cpu = initial;
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    cpu = initial;
    cpu.reg[AX] = COM_ENTRY;
    expected = cpu;
    budget = 5;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);

    /* POP patches the pointer. The HLT fault belongs to the new target. */
    map = split_map();
    cpu = split_cpu;
    cpu.reg[SP] = 0x301;
    expected = cpu;
    memcpy(segment, "\x8f\x06\x01\x03\xff\x26\x01\x03\x90\xf4", 10);
    memcpy(segment + 0x3201, "\x09\x01", 2);
    budget = 4;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && budget == 1);
    assert(value == 0xf4);
    expected.ip = 0x109;
    expected.reg[SP] += 2;
    check_cpu(&cpu, &expected);
    check_windows("[\x09\x01]", "[Ee]", "[\x09\x01]");
}

static void indirect_call_routing(void)
{
    /* The BP-based call pushes over its own operand at SS:0301. */
    for (int bp = 0; bp <= 1; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu, expected = cpu;
        memcpy(segment + 0x1201, "\x09\x01", 2);
        memcpy(segment + 0x3201, "\x11\x01", 2);
        memcpy(segment, bp ? "\xff\x56\x00\xcd\x21" : "\xff\x16\x01\x03\xcd\x21", bp ? 5 : 6);
        segment[9] = bp ? 0xf4 : 0xc3;
        segment[17] = bp ? 0xc3 : 0xf4;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip = bp ? 0x111 : 0x109;
        expected.reg[SP] = 0x301;
        check_cpu(&cpu, &expected);
        check_windows("[\x09\x01]", "[Ee]", bp ? "[\x03\x01]" : "[\x04\x01]");

        size_t budget = 2;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT && !budget && value == 0x21);
        expected.ip = bp ? 0x105 : 0x106;
        expected.reg[SP] = split_cpu.reg[SP];
        check_cpu(&cpu, &expected);
    }

    /* SS:0201 aliases CS:0301. Pushing 21CDh replaces HLT with INT 21h. */
    Cpu cpu = copy_cpu;
    cpu.ip = 0x21cb;
    cpu.ss = 0x1010;
    cpu.reg[SP] = 0x203;
    cpu.reg[AX] = 0x301;
    Cpu expected = cpu;
    memcpy(segment + cpu.ip, "\xff\xd0", 2);
    memcpy(segment + 0x300, "[\xf4\xf4]", 4);
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_INT && !budget && value == 0x21);
    expected.ip = 0x303;
    expected.reg[SP] = 0x201;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x300, "[\xcd\x21]", 4));
}

static void ff_word_faults(uint8_t modrm, const char *operand, const char *saved, uint16_t next_ip)
{
    /* Swap DS and SS to truncate just the source or just the push. */
    const uint8_t code[] = {0xff, modrm, 1, 3};
    for (int source = 0; source <= 1; ++source) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        if (source) {
            cpu.ds = split_cpu.ss;
            cpu.ss = split_cpu.ds;
        }
        Cpu expected = cpu;
        memcpy(segment, code, sizeof code);
        memcpy(segment + (source ? 0x3200 : 0x1200), operand, 4);
        uint8_t value;
        for (map.length = 0x3201; map.length < 0x3203; ++map.length) {
            size_t budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
            check_cpu(&cpu, &expected);
            check_windows(source ? "[Dd]" : operand, "[Ee]", source ? operand : "[Ss]");
        }
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip = next_ip;
        expected.reg[SP] = 0x301;
        check_cpu(&cpu, &expected);
        check_windows(source ? saved : operand, "[Ee]", source ? operand : saved);
    }
}

static void indirect_call_faults(void)
{
    /* CS:00FF is unmapped even though DS:00FF and SS:00FF are valid.
     * A bad target takes precedence over a one-byte stack slot. */
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0xff;
    Cpu expected = cpu;
    memcpy(segment + 0x1201, "\xff\x00", 2);
    memcpy(segment, "\xff\x16\x01\x03", 4);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    check_windows("[\xff\x00]", "[Ee]", "[Ss]");
    memcpy(segment, "\xff\xd0", 2);
    map.length = 0x3202;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    check_windows("[\xff\x00]", "[Ee]", "[Ss]");
    cpu.reg[AX] = expected.reg[AX] = 0x109;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    check_windows("[\xff\x00]", "[Ee]", "[Ss]");
    map.length = 0x3203;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip = 0x109;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    check_windows("[\xff\x00]", "[Ee]", "[\x02\x01]");
}

static void indirect_call_wrap(void)
{
    uint8_t value;
    for (unsigned i = 0; i < 2; ++i) {
        Cpu cpu = copy_cpu;
        cpu.reg[SP] = 0x303;
        cpu.ip = 0xfffe + i;
        wide[cpu.ip] = 0xff;
        wide[(uint16_t)(cpu.ip + 1)] = 0xd0;
        memcpy(wide + 0x300, "[Ss]", 4);
        Cpu expected = cpu;
        size_t budget = 1;
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip = copy_cpu.reg[AX];
        expected.reg[SP] = 0x301;
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + 0x300, i ? "[\x01\x00]" : "[\x00\x00]", 4));
    }

    /* A disp16 cannot start at FFFFh, even for rejected /3. */
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0x303;
    cpu.ip = 0xfffd;
    Cpu expected = cpu;
    memcpy(wide + 0xfffd, "\xff\x16\x01\x03", 4);
    wide[0] = 3;
    memcpy(wide + 0x300, "[Ss]", 4);
    size_t budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && budget == 1);
    wide[0xfffe] = 0x1e;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[Ss]", 4));

    /* FFFFh is a valid target byte but not a valid source word. */
    cpu.ip = expected.ip = COM_ENTRY;
    memcpy(wide + COM_ENTRY, "\xff\x16\xff\xff", 4);
    memcpy(wide + 0xfffd, "[\xff\xff]", 4);
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[Ss]", 4));
    wide[COM_ENTRY + 2] = 0xfe;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0xffff;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[\x04\x01]", 4));

    /* CALL SP takes the old SP. From 1 the push straddles; from 0 it fits. */
    cpu.ip = COM_ENTRY;
    cpu.reg[SP] = 1;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\xff\xd4", 2);
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xff]", 4) && wide[0] == 3);
    cpu.reg[SP] = 0;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0;
    expected.reg[SP] = 0xfffe;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x02\x01]", 4) && wide[0] == 3);
}

static void indirect_call_budget(void)
{
    Cpu cpu = copy_cpu;
    cpu.reg[SP] = 0x83;
    cpu.reg[AX] = 0x103;
    Cpu initial = cpu, expected = cpu;
    GuestMemory map = limited(com_map, 0);
    size_t budget = 0;
    uint8_t value;
    memcpy(segment + COM_ENTRY, "\xff\xd0\xf4\xcd\x21", 5);
    memcpy(segment + 0x80, "[Ss]", 4);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    map.length = COM_ENTRY;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &initial);
    assert(!memcmp(segment + 0x80, "[Ss]", 4));

    /* Validate only CD, not its missing vector. A later fault keeps the push. */
    map.length = COM_ENTRY + 4;
    expected.ip = 0x103;
    expected.reg[SP] = 0x81;
    for (size_t units = 1; units <= 2; ++units) {
        cpu = initial;
        budget = units;
        memcpy(segment + 0x80, "[Ss]", 4);
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(stop == (units == 1 ? CPU_BUDGET : CPU_FETCH) && !budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x80, "[\x02\x01]", 4));
    }
    cpu = initial;
    segment[0x103] = 0xf4;
    memcpy(segment + 0x80, "[Ss]", 4);
    budget = 3;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && budget == 1);
    assert(value == 0xf4 && !memcmp(segment + 0x80, "[\x02\x01]", 4));
    check_cpu(&cpu, &expected);

    cpu = initial;
    cpu.reg[AX] = COM_ENTRY;
    expected = cpu;
    expected.reg[SP] = 0x7d;
    memcpy(segment + 0x7c, "[......]", 8);
    budget = 3;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x7c, "[\x02\x01\x02\x01\x02\x01]", 8));
}

static void push_rm_registers(void)
{
    /* Both register encodings must leave the same word for POP DX. */
    for (unsigned reg = AX; reg <= DI; ++reg) {
        for (unsigned wrap = 0; wrap <= 1; ++wrap) {
            Cpu initial = copy_cpu;
            initial.reg[reg] = 0xabcd;
            initial.reg[SP] = wrap ? 0 : 0x303;
            initial.flags = wrap ? 0xffff : 0;
            uint16_t at = wrap ? 0xfffe : 0x301;
            uint16_t saved = reg == SP ? at : 0xabcd;
            for (unsigned length = 1; length <= 2; ++length) {
                Cpu cpu = initial, expected = cpu;
                wide[COM_ENTRY] = length == 1 ? 0x50 + reg : 0xff;
                if (length == 2)
                    wide[COM_ENTRY + 1] = 0xf0 + reg;
                wide[COM_ENTRY + length] = 0x5a;
                memcpy(wide + at - 1, "[Ss]", 4);
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
                expected.ip += length;
                expected.reg[SP] = at;
                check_cpu(&cpu, &expected);
                assert(wide[at - 1] == '[' && wide[at + 2] == ']');
                assert(wide[at] == (uint8_t)saved && wide[at + 1] == saved >> 8);
                budget = 1;
                assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
                expected.ip++;
                expected.reg[SP] = initial.reg[SP];
                expected.reg[DX] = saved;
                check_cpu(&cpu, &expected);
            }
        }
    }
}

static void push_rm_aliases(void)
{
    /* DS:0201 aliases SS:0301. Move the source one byte either side too. */
    static const char *const results[] = {"[xxAy]", "[xABy]", "[xByy]"};
    uint8_t value;
    for (unsigned i = 0; i < 3; ++i) {
        Cpu cpu = copy_cpu;
        cpu.ds = 0x1010;
        cpu.reg[SI] = 0x200 + i;
        cpu.reg[SP] = 0x303;
        Cpu expected = cpu;
        memcpy(segment + COM_ENTRY, "\xff\x34", 2); /* PUSH [SI], not PUSH SP */
        memcpy(segment + 0x2ff, "[xABy]", 6);
        size_t budget = 1;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 2;
        expected.reg[SP] = 0x301;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x2ff, results[i], 6));
    }

    /* SS:0003 aliases CS:0103. PUSH [BP] replaces two traps with INT 21h. */
    Cpu cpu = copy_cpu;
    cpu.ss = 0x1010;
    cpu.reg[BP] = 0x201;
    cpu.reg[SP] = 5;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\xff\x76\x00\xf4\xf4]", 6);
    memcpy(segment + 0x200, "[Dd]", 4);
    memcpy(segment + 0x300, "[\xcd\x21]", 4);
    size_t budget = 2;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_INT && !budget && value == 0x21);
    expected.ip += 5;
    expected.reg[SP] = 3;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\xff\x76\x00\xcd\x21]", 6));
    assert(!memcmp(segment + 0x200, "[Dd]", 4) && !memcmp(segment + 0x300, "[\xcd\x21]", 4));
}

static void push_rm_wrap(void)
{
    Cpu cpu = copy_cpu;
    cpu.ip = 0xfffd;
    cpu.reg[SP] = 0x303;
    Cpu expected = cpu;
    memcpy(wide + 0x300, "[Ss]", 4);
    memcpy(wide + 0xfffd, "\xff\x36\x01\x04", 4);
    wide[0] = 4; /* Neither mapped continuation can complete a disp16 at FFFFh. */
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[Ss]", 4));

    cpu.ip = 0xffff; /* ModR/M at zero, [SI+2] wraps to DS:0001. */
    cpu.reg[SI] = 0xffff;
    wide[0xffff] = 0xff;
    memcpy(wide, "\x74\x02\xab", 3);
    expected = cpu;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 2;
    expected.reg[SP] = 0x301;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[\x02\xab]", 4));

    /* Try a straddling source and destination independently, then repair each. */
    memcpy(wide + COM_ENTRY, "\xff\x34", 2);
    for (int source = 0; source <= 1; ++source) {
        cpu = copy_cpu;
        cpu.reg[SI] = source ? 0xffff : 0x301;
        cpu.reg[SP] = source ? 0x303 : 1;
        expected = cpu;
        memcpy(wide + 0xfffd, "[XY]", 4);
        memcpy(wide + 0x300, "[AB]", 4);
        budget = 2;
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
        check_cpu(&cpu, &expected);
        assert(!memcmp(wide + 0xfffd, "[XY]", 4) && !memcmp(wide + 0x300, "[AB]", 4));
        cpu.reg[source ? SI : SP]--;
        expected = cpu;
        expected.ip += 2;
        expected.reg[SP] = source ? 0x301 : 0xfffe;
        assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        const char *result = source ? "[XY]" : "[AB]";
        assert(!memcmp(wide + 0xfffd, result, 4) && !memcmp(wide + 0x300, result, 4));
        assert(!memcmp(wide, "\x74\x02\xab", 3));
    }
}

static void push_rm_budget(void)
{
    Cpu initial = copy_cpu;
    initial.reg[SI] = 0x91;
    initial.reg[SP] = 0x83;
    memcpy(segment + COM_ENTRY, "\xff\x34", 2);
    memcpy(segment + 0x90, "[\x83\x00]", 4); /* Data equal to SP is not PUSH SP. */
    static const struct { size_t length, units, left; CpuStop stop; } cases[] = {
        {0, 0, 0, CPU_MEMORY},
        {COM_ENTRY, 0, 0, CPU_BUDGET},
        {COM_ENTRY, 1, 1, CPU_FETCH},
        {COM_ENTRY + 2, 1, 0, CPU_BUDGET},
        {COM_ENTRY + 2, 2, 1, CPU_FETCH}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = initial, expected = cpu;
        GuestMemory map = limited(com_map, cases[i].length);
        memcpy(segment + 0x80, "[Ss]", 4);
        size_t budget = cases[i].units;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == cases[i].stop && budget == cases[i].left);
        if (map.length == COM_ENTRY + 2) {
            expected.ip += 2;
            expected.reg[SP] = 0x81;
            assert(!memcmp(segment + 0x80, "[\x83\x00]", 4));
        } else {
            assert(!memcmp(segment + 0x80, "[Ss]", 4));
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x90, "[\x83\x00]", 4));
    }
}

static void split_faults(void)
{
    /* CS:00ff is below the map, but DS/ES/SS:00ff are mapped. Shorten
     * the map by one to leave only the low byte of SS:0301. */
    static const struct {
        uint8_t code[7], length;
        uint16_t sp;
        size_t mapped_length;
        CpuStop stop;
    } cases[] = {
        {{0xff, 0x36, 1, 3}, 4, 0x303, 0x3202, CPU_MEMORY}, /* PUSH [0301], short stack */
        {{0xff, 0x76, 0}, 3, 0x2fd, 0x3202, CPU_MEMORY}, /* PUSH [BP], short source */
        {{0xff, 0xb2, 1, 3}, 4, 0x303, 0x3203, CPU_MEMORY}, /* PUSH [BP+SI+0301] */
        {{0xff, 0xf4}, 2, 0x303, 0x3202, CPU_MEMORY}, /* PUSH SP */
        {{0xff, 0x06, 0xff, 0xff}, 4, 1, 4, CPU_MEMORY}, /* INC word [FFFFh] */
        {{0xff, 0xc0}, 2, 1, 2, CPU_UNSUPPORTED}, /* register INC uses 40h */
        {{0xff, 0x3e, 0xff, 0xff}, 4, 1, 4, CPU_UNSUPPORTED},
        {{0xff, 0xc8}, 2, 1, 2, CPU_UNSUPPORTED}, /* register DEC uses 48 */
        {{0xff, 0x0e, 0xff, 0xff}, 4, 1, 4, CPU_MEMORY}, /* DEC word [FFFFh] */
        {{0xff, 0x4e, 0}, 3, 1, 0x3202, CPU_MEMORY}, /* DEC [BP], low byte only */
        {{0xff, 0x8a, 1, 3}, 4, 1, 0x3203, CPU_MEMORY}, /* DEC [BP+SI+0301] */
        {{0xff, 0x16, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY}, /* CALL [0301] */
        {{0xff, 0x56, 0}, 3, 0x2fd, 0x3202, CPU_MEMORY},    /* CALL [BP] */
        {{0xff, 0x92, 1, 3}, 4, 0x303, 0x3203, CPU_MEMORY}, /* CALL [BP+SI+0301] */
        {{0xff, 0x1e, 0xff, 0xff}, 4, 0x303, 4, CPU_MEMORY},
        {{0xff, 0x5e, 0}, 3, 0x303, 3, CPU_MEMORY},
        {{0xff, 0x9e, 1, 3}, 4, 0x303, 4, CPU_MEMORY},
        {{0xff, 0x1e, 1}, 3, 0x303, 3, CPU_FETCH},
        {{0xff, 0x5e}, 2, 0x303, 2, CPU_FETCH},
        {{0xff, 0x9e, 1}, 3, 0x303, 3, CPU_FETCH},
        {{0xff, 0x1e, 1, 3}, 4, 0x303, 0x1204, CPU_MEMORY},
        {{0x26, 0xf6}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0xf6, 0x47, 0x28, 1}, 5, 0x303, 0x1f2c, CPU_MEMORY},
        {{0x26, 0xf6, 6, 1, 3, 1}, 6, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xf6, 0x86, 0, 0, 0xff}, 6, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xf6, 0x96, 0, 0}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0xf6, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0xfe}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0xfe, 0x07}, 3, 0x303, 0x1f04, CPU_MEMORY},
        {{0x26, 0xfe, 0x46, 0}, 4, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xfe, 6, 1, 3}, 5, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xfe, 0x0e, 1, 3}, 5, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xfe, 0x4e, 0}, 4, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xfe, 0x16, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0xfe, 0xc8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0xfe, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xfe}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0xff}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0xff, 0x47, 0x0c}, 4, 0x303, 0x1f11, CPU_MEMORY},
        {{0x26, 0xff, 0x86, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0xff, 6, 1, 3}, 5, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xff, 0x06, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0xff, 0x0e, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0xff, 0x8e, 1, 0}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0xff, 0x3e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0xff, 0x1e, 1, 3}, 5, 0x303, 0x2204, CPU_MEMORY},
        {{0x26, 0xff, 0x5f, 0x1c}, 4, 0x303, 0x1f20, CPU_MEMORY},
        {{0x26, 0xff, 0x9e, 0, 0}, 5, 0x303, 0x2203, CPU_MEMORY},
        {{0x26, 0xff, 0xd8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0xff, 0x1e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0xc7, 6, 0x76, 0x74, 1, 0}, 7, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xc7, 7, 1, 2}, 5, 0x303, 0x2f05, CPU_MEMORY},
        {{0x36, 0xc7, 0x46, 0, 1, 2}, 6, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0xc7, 0xc0, 1, 2}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0xc7, 0x0f, 1, 2}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0xc6}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xf7, 0x5e, 0xf2}, 3, 0x303, 0x31f4, CPU_MEMORY},
        {{0xf7, 0x1f}, 2, 0x303, 0x0f05, CPU_MEMORY},
        {{0xf7, 0x1e, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY},
        {{0xf7, 0x9a, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xff, 0x0e, 0x8c, 0x7b}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xff, 0x4e, 0}, 4, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0xff, 0x8f, 0xfd, 2}, 5, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0xff, 0xcf}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xff, 0x06, 0x12, 0x7a}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xff, 0x46, 0}, 4, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0xff, 0x87, 0xfd, 2}, 5, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0xff, 0x07}, 3, 0x303, 0x2f05, CPU_MEMORY},
        {{0x36, 0xff, 0xc7}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xff, 0x17}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xff, 0x1f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xff, 0x27}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xff, 0x36, 1, 3}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0xff, 0x77, 0}, 4, 0x303, 0x2f05, CPU_MEMORY},
        {{0x36, 0xff, 0x76, 0}, 4, 0x304, 0x3203, CPU_MEMORY},
        {{0x36, 0xff, 0x37}, 3, 1, 0x3203, CPU_MEMORY},
        {{0x36, 0xff, 0xf4}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xff, 0x3f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0xff, 0x26, 1, 3}, 4, 0x303, 0x1201, CPU_MEMORY}, /* no DS source bytes */
        {{0xff, 0x26, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY}, /* low byte only */
        {{0xff, 0x66, 0}, 3, 0x303, 0x3201, CPU_MEMORY},   /* no SS source bytes */
        {{0xff, 0x66, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xff, 0xa2, 1, 3}, 4, 0x303, 0x3203, CPU_MEMORY}, /* BP+SI+disp16 */
        {{0xff, 0x2e, 0xff, 0xff}, 4, 0x303, 4, CPU_MEMORY},
        {{0xff, 0x6e, 0}, 3, 0x303, 3, CPU_MEMORY},
        {{0xff, 0xae, 1, 3}, 4, 0x303, 4, CPU_MEMORY},
        {{0xff, 0x2e, 1}, 3, 0x303, 3, CPU_FETCH},
        {{0xff, 0x6e}, 2, 0x303, 2, CPU_FETCH},
        {{0xff, 0xae, 1}, 3, 0x303, 3, CPU_FETCH},
        {{0xff, 0x2e, 1, 3}, 4, 0x303, 0x1204, CPU_MEMORY},
        {{0x26, 0xff, 0x2e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x2e, 0xff, 0x2e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0xff, 0x2f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0xe8, 0xfc, 0xff}, 3, 0x303, 0x3202, CPU_FETCH},  /* bad CALL target and stack */
        {{0xe8, 0xfd, 0xff}, 3, 0x303, 0x3202, CPU_MEMORY}, /* valid target */
        {{0xc2, 6, 0}, 3, 0x301, 0x3202, CPU_MEMORY},      /* RET: incomplete word */
        {{0xc2, 6, 0}, 3, 0x301, 0x3203, CPU_FETCH},       /* RET: target 7353 */
        {{0x6a}, 1, 0x303, 1, CPU_FETCH}, /* missing byte before bad stack */
        {{0x6a, 0x80}, 2, 0x303, 0x3202, CPU_MEMORY}, /* low byte only */
        {{0x6a, 0xff}, 2, 1, 0x3203, CPU_MEMORY}, /* word at FFFF */
        {{0x68}, 1, 0x303, 1, CPU_UNSUPPORTED},
        {{0x50}, 1, 0x303, 0x3202, CPU_MEMORY},
        {{0x5c}, 1, 0x301, 0x3202, CPU_MEMORY},
        {{0x1e}, 1, 0x303, 0x3202, CPU_MEMORY}, /* SS:0301 low byte only */
        {{0x1f}, 1, 0x301, 0x3202, CPU_MEMORY},
        {{0x1e}, 1, 0x303, 0x3201, CPU_MEMORY}, /* SS:0301 unmapped */
        {{0x1f}, 1, 0x301, 0x3201, CPU_MEMORY},
        {{0x8f, 0x06, 1, 3}, 4, 0x301, 0x3202, CPU_MEMORY}, /* short stack */
        {{0x8f, 0x46, 0}, 3, 0x2fd, 0x3202, CPU_MEMORY}, /* short SS:[BP] destination */
        {{0x8f, 0x82, 1, 3}, 4, 0x301, 0x3203, CPU_MEMORY}, /* unmapped SS:[BP+SI+0301] */
        {{0x8f, 0x0e, 0xff, 0xff}, 4, 0x303, 4, CPU_UNSUPPORTED}, /* /1 before either access */
        {{0x8f, 0x4e, 0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x8f, 0x8e, 1, 3}, 4, 0x303, 4, CPU_UNSUPPORTED},
        {{0x8f, 0xc0}, 2, 0x303, 2, CPU_UNSUPPORTED}, /* not the one-byte POP AX */
        {{0x0e}, 1, 0x303, 1, CPU_MEMORY}, /* PUSH CS: opcode fits, stack does not */
        {{0x9a, 0, 1, 0, 0x10}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x9a, 0, 1, 0xff, 0xff}, 5, 0x303, 5, CPU_FETCH},
        {{0x9a, 0, 0, 0, 0x10}, 5, 0x303, 0x3203, CPU_FETCH},
        {{0x26, 0x9a}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xcb}, 1, 0x303, 1, CPU_MEMORY}, /* RETF: no follower needed */
        {{0xca, 1}, 2, 0x303, 2, CPU_FETCH}, /* immediate before stack */
        {{0x2e, 0xca}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x2e, 0xcb}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x06}, 1, 0x303, 1, CPU_MEMORY}, /* PUSH ES with unmapped stack */
        {{0x9c}, 1, 0x303, 1, CPU_MEMORY}, /* PUSHF with unmapped stack */
        {{0x07}, 1, 0x301, 1, CPU_MEMORY}, /* POP ES with unmapped stack */
        {{0x0f}, 1, 0x301, 1, CPU_UNSUPPORTED},
        {{0x16}, 1, 0x303, 1, CPU_MEMORY},
        {{0x17}, 1, 0x301, 1, CPU_UNSUPPORTED},
        {{0x2e, 0x0e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x2e, 0x1e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x2e, 0x1f}, 2, 0x301, 2, CPU_UNSUPPORTED},
        {{0xe2, 0xfd}, 2, 0x303, 0x3203, CPU_FETCH},       /* LOOP to 00ff */
        {{0xa1, 1, 3}, 3, 0x303, 0x1202, CPU_MEMORY}, /* DS:0301 low byte only */
        {{0xa3, 1, 3}, 3, 0x303, 0x1202, CPU_MEMORY},
        {{0xd0}, 1, 1, 1, CPU_FETCH},
        {{0xd0, 0x6e, 1}, 3, 1, 3, CPU_UNSUPPORTED},
        {{0xd0, 0xf1}, 2, 1, 2, CPU_UNSUPPORTED},
        {{0xd1}, 1, 1, 1, CPU_FETCH},
        {{0xd1, 0x1e, 0xff, 0xff}, 4, 1, 4, CPU_UNSUPPORTED},
        {{0x26, 0xd1}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0xd1, 0x67, 0x0e}, 4, 0x303, 0x1f13, CPU_MEMORY},
        {{0x26, 0xd1, 0xa6, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0xd1, 0x26, 1, 3}, 5, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xd1, 0x26, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0xd1, 0x2e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0xd1, 0xe0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0xd3}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0xc1}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xd1, 0x67, 0x0e}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0xd1, 0x2f}, 2, 1, 2, CPU_UNSUPPORTED}, /* SHR [BX],1 */
        {{0xd2, 0x2f}, 2, 1, 2, CPU_UNSUPPORTED}, /* SHR byte [BX],CL */
        {{0xd2, 0xf8}, 2, 1, 2, CPU_UNSUPPORTED}, /* SAR AL,CL */
        {{0x26, 0xd2}, 2, 1, 2, CPU_UNSUPPORTED},
        {{0xd2, 0x24}, 2, 1, 2, CPU_UNSUPPORTED}, /* byte memory by CL */
        {{0xc0}, 1, 1, 1, CPU_UNSUPPORTED}, /* immediate counts */
        {{0xc1}, 1, 1, 1, CPU_FETCH},
        {{0xa0, 1, 3}, 3, 0x303, 0x1201, CPU_MEMORY},
        {{0x36, 0xa0, 0x7c, 0x77}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xa0, 1, 3}, 4, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0xa0, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0xa2, 1, 3}, 3, 0x303, 0x1201, CPU_MEMORY},
        {{0x2e, 0xa2}, 2, 0x303, 2, CPU_FETCH},
        {{0x2e, 0xa1}, 2, 0x303, 2, CPU_FETCH},
        {{0x2e, 0xa0}, 2, 0x303, 2, CPU_FETCH},
        {{0x2e, 0xa3, 0xf9, 1}, 4, 0x303, 0xfa, CPU_MEMORY},
        {{0x2e, 0xa3, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x2e, 0x36}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x87, 0x6e, 0}, 3, 1, 0x3202, CPU_MEMORY}, /* XCHG [BP],BP: low byte only */
        {{0x86, 0x05}, 2, 0x303, 0x1201, CPU_MEMORY},
        {{0x86, 0x47, 1}, 3, 0x303, 0x104, CPU_MEMORY},
        {{0x86, 0x46, 0}, 3, 0x303, 0x3201, CPU_MEMORY},
        {{0x86, 0x82, 1, 3}, 4, 1, 0x3203, CPU_MEMORY},
        {{0x86, 0x06, 1, 3}, 4, 0x303, 0x1201, CPU_MEMORY},
        {{0x87, 0x82, 1, 3}, 4, 1, 0x3203, CPU_MEMORY}, /* XCHG [BP+SI+0301],AX */
        {{0x8b, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0x89, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0x8c, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY}, /* MOV [BP],ES: low byte only */
        {{0x8c, 0x0e, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x8c, 0xe0}, 2, 0x303, 2, CPU_UNSUPPORTED}, /* reserved segment fields 4..7 */
        {{0x8c, 0xe8}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x8c, 0xf0}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x8c, 0x3e, 0xff, 0xff}, 4, 0x303, 4, CPU_UNSUPPORTED},
        {{0x8e, 0x1e, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY}, /* DS:0301 low byte only */
        {{0x8e, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY}, /* ES from truncated SS:[BP] */
        {{0x8e, 0x0e, 0xff, 0xff}, 4, 0x303, 4, CPU_UNSUPPORTED}, /* CS, not a data fault */
        {{0x8e, 0x56, 0}, 3, 0x303, 3, CPU_MEMORY}, /* SS from unmapped old SS:[BP] */
        {{0x8e, 0x56, 0}, 3, 0x303, 0x3202, CPU_MEMORY}, /* low byte only */
        {{0x8e, 0x16, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY}, /* SS from short DS:0301 */
        {{0x8e, 0x3e, 0xff, 0xff}, 4, 0x303, 4, CPU_UNSUPPORTED}, /* reserved */
        {{0x2e, 0xff, 0x97, 0x7c, 0x4c}, 5, 0x303, 0x303, CPU_MEMORY},
        {{0x2e, 0xff, 0x56, 0}, 4, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0xff, 0x16, 1, 3}, 5, 0x303, 0x3202, CPU_FETCH},
        {{0x2e, 0xff, 0xd0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0xff, 0x36, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0xff, 0x76, 0}, 4, 0x303, 0x3202, CPU_MEMORY},
        {{0x2e, 0xff, 0xb7, 0x9b, 0x4d}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x2e, 0xff, 0x37}, 3, 1, 0x3203, CPU_MEMORY},
        {{0x2e, 0xff, 0xf4}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0xff, 0x3e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x2e, 0xff, 0x26, 1}, 4, 0x301, 4, CPU_FETCH},
        {{0x2e, 0xff, 0x26, 1, 3}, 5, 0x301, 0x202, CPU_MEMORY},
        {{0x2e, 0xff, 0x26, 1, 3}, 5, 0x301, 0x3203, CPU_FETCH},
        {{0x2e, 0xff, 0xe0}, 3, 0x301, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x8f, 6, 1}, 4, 0x301, 4, CPU_FETCH},
        {{0x2e, 0x8f, 6, 1, 3}, 5, 0x301, 0x3202, CPU_MEMORY},
        {{0x2e, 0x8f, 6, 1, 3}, 5, 0x103, 0x202, CPU_MEMORY},
        {{0x2e, 0x8f, 0xc0}, 3, 0x301, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x8f, 0x0e, 1, 3}, 5, 0x301, 5, CPU_UNSUPPORTED},
        {{0x2e, 0x8e}, 2, 0x303, 2, CPU_FETCH},
        {{0x2e, 0x8e, 6, 1}, 4, 0x303, 4, CPU_FETCH},
        {{0x2e, 0x8e, 6, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0x8e, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x8e, 0x16, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0xc4, 0x06, 1, 3}, 4, 0x303, 0x1204, CPU_MEMORY}, /* LES AX,[0301]: three bytes */
        {{0xc4, 0x46, 0}, 3, 0x303, 0x3203, CPU_MEMORY}, /* LES AX,[BP]: first word only */
        {{0xc4, 0x82, 0xff, 0xff}, 4, 0x303, 4, CPU_MEMORY}, /* unmapped BP+SI-1 */
        {{0xc5, 0x06, 1, 3}, 4, 0x303, 0x1204, CPU_MEMORY}, /* LDS AX,[0301]: three bytes */
        {{0xc5, 0x46, 0}, 3, 0x303, 0x3203, CPU_MEMORY}, /* LDS AX,[BP]: first word only */
        {{0xc5, 0x82, 0xff, 0xff}, 4, 0x303, 4, CPU_MEMORY}, /* unmapped BP+SI-1 */
        {{0x2e, 0x89, 0x16, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY}, /* CS:0301 low byte only */
        {{0x2e, 0x89, 0x46, 0}, 4, 0x303, 0x202, CPU_MEMORY}, /* CS:[BP] low byte only */
        {{0x2e, 0x89, 0x06, 0xff, 0}, 5, 0x303, 0x3203, CPU_MEMORY}, /* CS:00ff unmapped, DS:00ff valid */
        {{0x2e, 0x89, 0xc2}, 3, 0x303, 3, CPU_UNSUPPORTED}, /* register destination */
        {{0xd8, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xd9, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xda, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xdb, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xdc, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xdd, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xde, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xdf, 0x46, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0xd9, 0x06, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY},
        {{0xdf, 0x87, 0xfd, 2}, 4, 0x303, 0x1202, CPU_MEMORY},
        {{0x26, 0xd9}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x9b}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xf3, 0x9b}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x66, 0x68}, 4, 0x303, 0x126a, CPU_MEMORY},
        {{0x3e, 0xff, 0x66, 0x68}, 4, 0x303, 0x126b, CPU_FETCH},
        {{0x3e, 0xff, 0x26, 1, 3}, 5, 0x303, 0x1202, CPU_MEMORY},
        {{0x3e, 0xff, 0x26, 1, 3}, 5, 0x303, 0x3203, CPU_FETCH},
        {{0x3e, 0xff, 0xa6, 0, 0}, 5, 0x303, 0x1201, CPU_MEMORY},
        {{0x3e, 0xff, 0xe0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0xe7}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x07}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x0f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x17}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x1f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x2f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x37}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xff, 0x3f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0xfe}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0xe8, 0, 0}, 4, 0x303, 4, CPU_FETCH},
        {{0x3e, 0xe8, 0, 0}, 4, 0x303, 0x3202, CPU_MEMORY},
        {{0x3e, 0xe8, 0, 0}, 4, 1, 0x3203, CPU_MEMORY},
        {{0x3e, 0xe7}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0xe9}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x3e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x26}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x81, 0x66, 2, 0xff, 0xc7}, 6, 0x303, 0x1204, CPU_MEMORY},
        {{0x3e, 0x21, 0x5e, 4}, 4, 0x303, 0x1206, CPU_MEMORY},
        {{0x3e, 0x21, 0x9e, 0, 0}, 5, 0x303, 0x1202, CPU_MEMORY},
        {{0x3e, 0x21, 0x1e, 1, 3}, 5, 0x303, 0x1201, CPU_MEMORY},
        {{0x3e, 0x21, 0xd8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0x20}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x22}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x23}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x09, 0x5e, 2}, 4, 0x303, 0x1204, CPU_MEMORY},
        {{0x3e, 0x81, 0xa6, 1, 0, 1, 0}, 7, 0x303, 7, CPU_MEMORY},
        {{0x3e, 0x09, 0x9e, 1, 0}, 5, 0x303, 5, CPU_MEMORY},
        {{0x3e, 0x81, 0xe0, 0, 0}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x3e, 0x81, 0x0f, 1, 2}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x3e, 0x81, 0x2f, 1, 2}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x3e, 0x09, 0xd8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0x08}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x0b}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x83}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x8b, 0x56, 2}, 4, 0x303, 0x1204, CPU_MEMORY},
        {{0x3e, 0x8b, 0x96, 0, 0}, 5, 0x303, 0x1202, CPU_MEMORY},
        {{0x3e, 0x8b, 0x16, 1, 3}, 5, 0x303, 0x1201, CPU_MEMORY},
        {{0x3e, 0x8b, 0x1f}, 3, 0x303, 0xf05, CPU_MEMORY},
        {{0x3e, 0x8b, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0x8b, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x3e, 0x8d}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x89, 0x56, 0x68}, 4, 0x303, 0x126a, CPU_MEMORY},
        {{0x3e, 0x89, 0x96, 0, 0}, 5, 0x303, 0x1202, CPU_MEMORY},
        {{0x3e, 0x89, 0x16, 1, 3}, 5, 0x303, 0x1201, CPU_MEMORY},
        {{0x3e, 0x3e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x2e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x88}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0x8a}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x3e, 0xc7, 0x46, 0, 0}, 5, 0x303, 5, CPU_FETCH},
        {{0x3e, 0xc7, 0x46, 0, 0, 0}, 6, 0x303, 0x1202, CPU_MEMORY},
        {{0x3e, 0xc7, 0x46, 0xfe, 1, 2}, 6, 0x303, 0x1200, CPU_MEMORY},
        {{0x3e, 0xc7, 0xc0, 1, 2}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x3e, 0xc7, 0x0f, 1, 2}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x2e, 0x88}, 2, 0x303, 2, CPU_FETCH},
        {{0x2e, 0x88, 0x16, 1, 3}, 5, 0x303, 0x201, CPU_MEMORY},
        {{0x2e, 0x3b}, 2, 0x303, 2, CPU_FETCH},
        {{0x2e, 0x3b, 0x46}, 3, 0x303, 3, CPU_FETCH},
        {{0x2e, 0x3b, 6, 1}, 4, 0x303, 4, CPU_FETCH},
        {{0x2e, 0x3b, 6, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0x3b, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x8a, 0x4d, 3}, 4, 0x303, 0x204, CPU_MEMORY},
        {{0x2e, 0x38, 0x35}, 3, 0x303, 3, CPU_MEMORY},
        {{0x2e, 0x39}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x2e, 0x0a, 0xb7, 0xf4, 0x49}, 5, 0x303, 5, CPU_MEMORY},
        {{0x2e, 0x0a, 0x46, 0}, 4, 0x303, 0x201, CPU_MEMORY},
        {{0x2e, 0x0a, 0x06, 1, 3}, 5, 0x303, 0x201, CPU_MEMORY},
        {{0x2e, 0x0a, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x0a, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x08}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x2e, 0x0b}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x2e, 0x3a, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x83, 6, 1, 3}, 5, 0x303, 5, CPU_FETCH},
        {{0x2e, 0x83, 6, 1, 3, 2}, 6, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0x83, 0x2e, 1, 3}, 5, 0x303, 0x303, CPU_UNSUPPORTED},
        {{0x2e, 0xff, 0x0e, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0xf7, 0x26, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0xf7, 0x66, 0}, 4, 0x303, 0x201, CPU_MEMORY},
        {{0x2e, 0xf7, 0xe0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0xf7, 0x2e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x2e, 0xf7, 0x76, 0}, 4, 0x303, 4, CPU_UNSUPPORTED},
        {{0x2e, 0xf7, 0x27}, 3, 0x303, 3, CPU_MEMORY},
        {{0x2e, 0x03, 6, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0x2b, 6, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0x8b, 0x1e, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY}, /* high byte missing */
        {{0x2e, 0x8b, 0xc2}, 3, 0x303, 3, CPU_UNSUPPORTED}, /* register source */
        {{0x13}, 1, 0x303, 1, CPU_FETCH},
        {{0x12, 0x7e, 0}, 3, 0x303, 0x3201, CPU_MEMORY},
        {{0x12, 0x3e, 1, 3}, 4, 0x303, 0x1201, CPU_MEMORY},
        {{0x12, 0xbf, 0, 0}, 4, 0x303, 4, CPU_MEMORY},
        {{0x13, 0x6e}, 2, 0x303, 2, CPU_FETCH},
        {{0x13, 0x06, 1}, 3, 0x303, 3, CPU_FETCH},
        {{0x13, 0x6e, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0x13, 0x06, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY},
        {{0x13, 0x06, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x1b, 0x6e, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0x1b, 0x06, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY},
        {{0x18}, 1, 0x303, 1, CPU_UNSUPPORTED},
        {{0x19, 0x6e, 0}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0x19, 0x06, 1, 3}, 4, 0x303, 0x1202, CPU_MEMORY},
        {{0x1a}, 1, 0x303, 1, CPU_FETCH},
        {{0x1a, 0x7e}, 2, 0x303, 2, CPU_FETCH},
        {{0x1a, 0x06, 1}, 3, 0x303, 3, CPU_FETCH},
        {{0x1a, 0x7e, 0}, 3, 0x303, 0x3201, CPU_MEMORY},
        {{0x1a, 0x06, 1, 3}, 4, 0x303, 0x1201, CPU_MEMORY},
        {{0x26, 0x1a}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x1a}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xf6, 0x46, 0, 1}, 4, 0x303, 0x3201, CPU_MEMORY},
        {{0xf6, 0x06, 1, 3, 1}, 5, 0x303, 0x1201, CPU_MEMORY},
        {{0xf6, 0xc8}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xf6, 0x14}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xf7, 0x06, 1, 3, 0, 2}, 6, 0x303, 0x1202, CPU_MEMORY},
        {{0xf7, 0x46, 0, 0, 2}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0xf7, 0x84, 2, 0, 0, 2}, 6, 0x303, 6, CPU_MEMORY},
        {{0xf7, 0x0c}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0xf7}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0xf7, 0x47, 2, 0x20, 0}, 6, 0x303, 0x1f05, CPU_MEMORY},
        {{0x26, 0xa2, 1, 3}, 4, 0x303, 0x2201, CPU_MEMORY},
        {{0x36, 0x89, 0xa6, 0, 0}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x89, 0x26, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0x89, 0xe7}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x88, 0x05}, 3, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x88, 0x66, 0}, 4, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x88, 0x86, 1, 0}, 5, 0x303, 5, CPU_MEMORY},
        {{0x36, 0x88, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x88, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xc4, 0x7f, 8}, 4, 0x303, 4, CPU_MEMORY},
        {{0x36, 0xc4, 0xae, 0, 0}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xc4, 6, 1, 3}, 5, 0x303, 0x3204, CPU_MEMORY},
        {{0x36, 0xc4, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xc4, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xc5, 0x77, 4}, 4, 0x303, 4, CPU_MEMORY},
        {{0x36, 0xc5, 0xae, 0, 0}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xc5, 6, 1, 3}, 5, 0x303, 0x3204, CPU_MEMORY},
        {{0x36, 0xc5, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xc5, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0xc5}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x26}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x36}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x36}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x8a, 0x87, 0x75, 0x72}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0x8a, 0x66, 0}, 4, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x8a, 0x06, 1, 3}, 5, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x8a, 0x3f}, 3, 0x303, 0x2f04, CPU_MEMORY},
        {{0x36, 0x8a, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x8a, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x8b, 0x3d}, 3, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x8b, 0x46, 0}, 4, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x8b, 6, 1, 3}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x8b, 0x86, 1, 0}, 5, 0x303, 5, CPU_MEMORY},
        {{0x36, 0x8b, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x8b, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x26}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x8e}, 2, 0x303, 2, CPU_FETCH},
        {{0x36, 0x8e, 0x1e, 1}, 4, 0x303, 4, CPU_FETCH},
        {{0x36, 0x8e, 0x1e, 1, 3}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x8e, 0x1e, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0x8e, 0xd8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x8e, 0x06, 1, 3}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x8e, 0x46, 0}, 4, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x8e, 0x07}, 3, 0x303, 0x2f05, CPU_MEMORY},
        {{0x36, 0x8e, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x8e, 0x0e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0x8e, 0x16, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0x8e, 0x3e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0x8c, 0x1e, 1, 3}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x8c, 0x1e, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0x8c, 0xdb}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x8c, 0x16, 1, 3}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x8c, 0x16, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0x8c, 0xd0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x83, 0x3e, 1, 3, 0}, 6, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x83, 0x7e, 0, 0x80}, 5, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x83, 0xfe, 0}, 4, 0x303, 4, CPU_UNSUPPORTED},
        {{0x36, 0x83, 0x36, 1, 3, 1}, 6, 0x303, 6, CPU_UNSUPPORTED},
        {{0x36, 0x83, 0x06, 1, 3, 1}, 6, 0x303, 6, CPU_UNSUPPORTED},
        {{0x36, 0x81, 0x3e, 1, 3, 0x4a, 0x85}, 7, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x81, 0x7e, 0, 0x4a, 0x85}, 6, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x81, 0xfe, 1, 2}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0x81, 0x36, 1, 3, 1, 2}, 7, 0x303, 7, CPU_UNSUPPORTED},
        {{0x36, 0x81, 0x06, 1, 3, 1, 2}, 7, 0x303, 7, CPU_UNSUPPORTED},
        {{0x36, 0x82}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x80}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0xa1, 1, 3}, 4, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0xa1, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xa2}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0xa3, 1, 3}, 4, 0x303, 0x3202, CPU_MEMORY}, /* SS low byte only */
        {{0x36, 0xa3, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0xa6}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xf2, 0xa6}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0xa7}, 1, 0x303, 1, CPU_UNSUPPORTED},
        {{0x26, 0xa3, 1, 3}, 4, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0xa3, 0xff, 0xff}, 4, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0x3b, 0x57, 6}, 4, 0x303, 0x1f0b, CPU_MEMORY},
        {{0x26, 0x3b, 6, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x3b, 0x96, 1, 3}, 5, 0x303, 5, CPU_MEMORY},
        {{0x26, 0x3b, 0xd3}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x83, 0x7f, 0x14, 0}, 5, 0x303, 0x1f19, CPU_MEMORY},
        {{0x26, 0x83, 0x3e, 1, 3, 0xff}, 6, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x83, 0x3e, 0xff, 0xff, 1}, 6, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0x83, 0xfe, 1}, 4, 0x303, 4, CPU_UNSUPPORTED},
        {{0x26, 0x83, 0x06, 1, 3, 1}, 6, 0x303, 6, CPU_UNSUPPORTED},
        {{0x26, 0x39}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0x39, 0x47, 0x0c}, 4, 0x303, 0x1f11, CPU_MEMORY},
        {{0x26, 0x39, 0x86, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x39, 6, 1, 3}, 5, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0x38, 0xc2}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x3a, 0xc2}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x89, 0xc2}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x2e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x29}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x39}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x0e}, 2, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x0e}, 2, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x0e}, 2, 1, 0x3203, CPU_MEMORY},
        {{0x36, 0x0f}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x1e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x16}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x0e}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0xf7, 0x37}, 3, 0x303, 0x2f05, CPU_MEMORY},
        {{0x36, 0xf7, 0x76, 0}, 4, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0xf7, 0x36, 1, 3}, 5, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0xf7, 0xf3}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xf7, 0x2f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xf7, 0x27}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xf7, 0x3f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xf6, 0x87, 0x75, 0x72, 0xe0}, 6, 0x303, 0x3203, CPU_MEMORY},
        {{0x36, 0xf6, 0x46, 0, 1}, 5, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0xf6, 0x06, 1, 3, 0}, 6, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0xf6, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xf6, 0x8f, 1, 0}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0xf6, 0x16, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x36, 0xf6, 0x3f}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0xf7, 0x07}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x2b, 6, 1, 3}, 5, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x2b, 0x46, 0}, 4, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x2b, 0x17}, 3, 0x303, 0x2f05, CPU_MEMORY},
        {{0x36, 0x2b, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x2b, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x29}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x3b, 0x17}, 3, 0x303, 0x2f05, CPU_MEMORY},
        {{0x36, 0x3b, 0x56, 0}, 4, 0x303, 0x3202, CPU_MEMORY},
        {{0x36, 0x3b, 0x16, 1, 3}, 5, 0x303, 0x3201, CPU_MEMORY},
        {{0x36, 0x3b, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x3b, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x3a}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x3c}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x13}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0x13, 0x57, 0x0e}, 4, 0x303, 0x1f13, CPU_MEMORY},
        {{0x26, 0x13, 0x86, 0, 0}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x13, 6, 1, 3}, 5, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0x13, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x13, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x11}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x03, 0x44, 0x1e}, 4, 0x303, 0x221f, CPU_MEMORY},
        {{0x26, 0x03, 6, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x03, 0x86, 1, 3}, 5, 0x303, 5, CPU_MEMORY},
        {{0x26, 0x03, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x03, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x02, 0x04}, 3, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0x02, 0x66, 0}, 4, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0x02, 0xbe, 0, 0}, 5, 0x303, 5, CPU_MEMORY},
        {{0x26, 0x02, 6, 1, 3}, 5, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0x02, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x02, 0xff}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x36, 0x02}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x2e, 0x02}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x00}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x36}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x04}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x36, 0x03}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0x2b, 6, 1}, 4, 0x303, 4, CPU_FETCH},
        {{0x26, 0x2b, 6, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x2b, 0x04}, 3, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0x2b, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0xa1, 1, 3}, 4, 0x303, 0x2202, CPU_MEMORY}, /* ES low byte only */
        {{0x26, 0x8e}, 2, 0x303, 2, CPU_FETCH},
        {{0x26, 0x8e, 6, 1}, 4, 0x303, 4, CPU_FETCH},
        {{0x26, 0x8e, 6, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x8e, 6, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0x8e, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x8e, 0x0e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8e, 0x16, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8e, 0x1e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8e, 0x26, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x1e, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY}, /* partial ES word */
        {{0x26, 0x8c, 0x1e, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0x8c, 0xd8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x06, 1, 3}, 5, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0x8c, 0x06, 0xff, 0xff}, 5, 0x303, 0x3203, CPU_MEMORY},
        {{0x26, 0x8c, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x0e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x16, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x26, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x2e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x36, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x26, 0x8c, 0x3e, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x2e, 0x8c}, 2, 0x303, 2, CPU_FETCH},
        {{0x2e, 0x8c, 0x1e, 1}, 4, 0x303, 4, CPU_FETCH},
        {{0x2e, 0x8c, 0x1e, 1, 3}, 5, 0x303, 0x202, CPU_MEMORY},
        {{0x2e, 0x8c, 0xd8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x8c, 6, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x2e, 0xc6, 6, 1, 3, 0x72}, 6, 0x303, 0x201, CPU_MEMORY},
        {{0x2e, 0xc6, 0xc0}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0xc6, 0x0f}, 3, 0x303, 0x3203, CPU_UNSUPPORTED},
        {{0x2e, 0xc6, 0x3f}, 3, 0x303, 0x3203, CPU_UNSUPPORTED},
        {{0x2e, 0x80, 0x2e, 1, 3}, 5, 0x303, 5, CPU_FETCH},
        {{0x2e, 0x80, 0xe8}, 3, 0x303, 3, CPU_UNSUPPORTED},
        {{0x2e, 0x80, 0x06, 1, 3}, 5, 0x303, 5, CPU_UNSUPPORTED},
        {{0x2e, 0x2e}, 2, 0x303, 2, CPU_UNSUPPORTED}, /* no prefix chains */
        {{0x2e, 0xf3}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x81, 0x46, 0, 1, 0}, 5, 0x303, 0x3202, CPU_MEMORY}, /* ADD [BP],1 */
        {{0x81, 0x5e, 0, 1, 0}, 5, 0x303, 0x3202, CPU_MEMORY}, /* /3 reads before rejection */
        {{0x81, 0x5e, 0, 1, 0}, 5, 0x303, 0x3203, CPU_UNSUPPORTED},
        {{0xcd}, 1, 0x303, 1, CPU_FETCH}, /* missing vector */
        {{0xaa}, 1, 0x303, 0x2201, CPU_MEMORY}, /* ES:0301 just outside despite spare backing */
        {{0xf3, 0xab}, 2, 0x303, 0x2202, CPU_MEMORY}, /* missing follower or short word */
        {{0xf3, 0xaa}, 2, 0x303, 0x2201, CPU_MEMORY},
        {{0xae}, 1, 0x303, 0x2201, CPU_MEMORY},
        {{0xf2, 0xae}, 2, 0x303, 0x2201, CPU_MEMORY}, /* first scan byte unmapped */
        {{0xd7}, 1, 0x303, 0x0f38, CPU_MEMORY}, /* BX=4 plus AL=34h */
        {{0x26, 0xd7}, 2, 0x303, 2, CPU_UNSUPPORTED},
        {{0x26, 0xad}, 2, 0x303, 0x2202, CPU_MEMORY},
        {{0x26, 0xad}, 2, 0x303, 0x2201, CPU_MEMORY},
        {{0x26, 0xac}, 2, 0x303, 0x2201, CPU_MEMORY}, /* DS:0301 mapped, ES:0301 just outside */
        {{0x36, 0xac}, 2, 0x303, 0x3201, CPU_MEMORY}, /* DS and ES mapped, SS:0301 just outside */
        {{0xf3, 0xa4}, 2, 0x303, 0x2201, CPU_MEMORY} /* first ES byte unmapped */
    };
    GuestMemory map = split_map();
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = split_cpu, expected;
        cpu.reg[SP] = cases[i].sp;
        expected = cpu;
        memcpy(segment, cases[i].code, cases[i].length);
        for (size_t n = 1; n <= cases[i].length; ++n) {
            size_t budget = 2;
            uint8_t value = 0;
            int complete = n == cases[i].length;
            map.length = complete ? cases[i].mapped_length : n;
            CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
            assert(stop == (complete ? cases[i].stop : CPU_FETCH) && budget == 1);
            if (stop == CPU_UNSUPPORTED)
                assert(value == cases[i].code[0]);
            check_cpu(&cpu, &expected);
            assert(!memcmp(segment, cases[i].code, cases[i].length));
            check_windows("[Dd]", "[Ee]", "[Ss]");
        }
    }
}

static void alias_overlap(void)
{
    /* ES:0201 is DS:0301, one byte into the source. */
    static const struct {
        uint16_t df, si, di, final_si, final_di;
        const char *result;
    } cases[] = {
        {0,           0x300, 0x201, 0x305, 0x206, "[AAAAAA]"},
        {CPU_FLAG_DF, 0x304, 0x205, 0x2ff, 0x200, "[AABCDE]"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu, expected;
        size_t budget = 5;
        uint8_t value;
        cpu.es = 0x1010;
        cpu.flags |= cases[i].df;
        cpu.reg[CX] = 5;
        cpu.reg[SI] = cases[i].si;
        cpu.reg[DI] = cases[i].di;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\xf3\xa4\x40", 3); /* INC AX must not run. */
        memcpy(segment + 0x2ff, "[ABCDE_]", 8);
        memcpy(segment + 0x200, "[decoy]", 7);
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip = 0x102;
        expected.reg[CX] = 0;
        expected.reg[SI] = cases[i].final_si;
        expected.reg[DI] = cases[i].final_di;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x2ff, cases[i].result, 8));
        assert(!memcmp(segment + 0x200, "[decoy]", 7));
    }
}

static void alias_fetch(void)
{
    /* MOV [0006],AL replaces HLT at CS:0106; JMP short +0 takes the new INT. */
    Cpu cpu = copy_cpu, expected;
    size_t budget = 3;
    uint8_t vector = 0;
    cpu.ds = 0x1010;
    cpu.reg[AX] = 0x5acd;
    expected = cpu;
    segment[6] = '!';
    memcpy(segment + COM_ENTRY, "\x88\x06\x06\x00\xeb\x00\xf4\x21", 8);
    assert(cpu_run(&cpu, &com_map, &budget, &vector) == CPU_INT);
    assert(!budget && vector == 0x21);
    expected.ip = 0x108;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x88\x06\x06\x00\xeb\x00\xcd\x21", 8));
    assert(segment[6] == '!');
}

static void split_repeat_faults(void)
{
    /* The third read or write is exactly at the mapping end, inside the backing. */
    static const struct {
        uint16_t ds, es;
        size_t source_guard, dest_guard, length;
    } cases[] = {
        {0x1100, 0x1000, 0x1300, 0x0400, 0x1303}, /* DS:0303 unmapped */
        {0x1000, 0x1100, 0x0300, 0x1400, 0x1403}  /* ES:0403 unmapped */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = limited(com_map, cases[i].length);
        Cpu cpu = copy_cpu, expected;
        size_t budget = 4;
        uint8_t value;
        cpu.ds = cases[i].ds;
        cpu.es = cases[i].es;
        cpu.reg[CX] = 4;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\xf3\xa4", 2);
        memcpy(segment + cases[i].source_guard, "[ABCD]", 6);
        memcpy(segment + cases[i].dest_guard, "[____]", 6);
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && budget == 1);
        expected.reg[SI] = 0x303;
        expected.reg[DI] = 0x403;
        expected.reg[CX] = 2;
        check_cpu(&cpu, &expected); /* IP still at F3 */
        assert(!memcmp(segment + cases[i].source_guard, "[ABCD]", 6));
        assert(!memcmp(segment + cases[i].dest_guard, "[AB__]", 6));
    }
}

static void alias_repeat_budget(void)
{
    /* Put CS:0100 above the overlapping data so the map ends right after A4. */
    GuestMemory map = limited(com_map, 0x504);
    Cpu cpu = copy_cpu, expected;
    size_t budget = 3;
    uint8_t vector = 0;
    cpu.cs = 0x1040;
    cpu.es = 0x1010;
    cpu.reg[SI] = 0x300;
    cpu.reg[DI] = 0x201;
    cpu.reg[CX] = 5;
    expected = cpu;
    memcpy(segment + 0x500, "\xcd\x21\xf3\xa4", 4);
    memcpy(segment + 0x2ff, "[ABCDE_]", 8);
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_INT);
    assert(vector == 0x21 && budget == 2);
    expected.ip = 0x102;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2ff, "[ABCDE_]", 8));

    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
    expected.reg[SI] = 0x302;
    expected.reg[DI] = 0x203;
    expected.reg[CX] = 3;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2ff, "[AAADE_]", 8));
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2ff, "[AAADE_]", 8));

    budget = 3;
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
    expected.ip = 0x104;
    expected.reg[SI] = 0x305;
    expected.reg[DI] = 0x206;
    expected.reg[CX] = 0;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2ff, "[AAAAAA]", 8));
}

static void empty_repeat_unmapped(uint8_t prefix, uint8_t follower)
{
    /* CX=0 still requires the follower, but neither data address needs to exist. */
    GuestMemory map = limited(com_map, COM_ENTRY + 1);
    Cpu cpu = split_cpu, expected;
    size_t budget = 1;
    uint8_t value;
    cpu.reg[CX] = 0;
    expected = cpu;
    segment[COM_ENTRY] = prefix;
    segment[COM_ENTRY + 1] = follower;
    segment[0x1301] = 'S';
    segment[0x2301] = 'D';
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);

    map.length = COM_ENTRY + 2;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 0x102;
    check_cpu(&cpu, &expected);
    assert(segment[0x1301] == 'S' && segment[0x2301] == 'D');
}

static void word_copy(void)
{
    Cpu cpu = copy_cpu;
    cpu.flags |= CPU_FLAG_DF;
    cpu.reg[CX] = 2;
    cpu.reg[SI] = 0x303;
    cpu.reg[DI] = 0x403;
    memcpy(segment + COM_ENTRY, "\xf3\xa5\xa5", 3);
    memcpy(segment + 0x301, "abcd", 4);
    memset(segment + 0x401, 0, 4);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(cpu.ip == COM_ENTRY && cpu.reg[CX] == 1);
    assert(!memcmp(segment + 0x401, "\0\0cd", 4));
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(cpu.ip == COM_ENTRY + 2 && !cpu.reg[CX]);
    assert(cpu.reg[SI] == 0x2ff && cpu.reg[DI] == 0x3ff);
    assert(!memcmp(segment + 0x401, "abcd", 4));
    cpu.reg[DI] = 0xffff;
    segment[0xffff] = 42;
    Cpu before = cpu;
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &before);
    assert(segment[0xffff] == 42);
}

static void direction_and_movsb(void)
{
    Cpu cpu = copy_cpu, expected = cpu;
    memcpy(segment + COM_ENTRY, "\xfd\xa4\xfc\xa4", 4);
    memcpy(segment + 0x300, "AB", 2);
    memcpy(segment + 0x3ff, "[__]", 4);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.flags |= CPU_FLAG_DF;
    ++expected.ip;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET); /* bare MOVSB ignores CX=0 */
    --expected.reg[SI];
    --expected.reg[DI];
    ++expected.ip;
    check_cpu(&cpu, &expected);
    assert(memcmp(segment + 0x3ff, "[_B]", 4) == 0);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.flags &= ~CPU_FLAG_DF;
    ++expected.ip;
    check_cpu(&cpu, &expected);
    cpu.reg[CX] = expected.reg[CX] = 0x1234;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    ++expected.reg[SI];
    ++expected.reg[DI];
    ++expected.ip;
    check_cpu(&cpu, &expected);
    assert(memcmp(segment + 0x3ff, "[AB]", 4) == 0);
}

static void directional_stosb(void)
{
    for (unsigned df = 0; df < 2; ++df) {
        for (unsigned nonzero = 0; nonzero < 2; ++nonzero) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[AX] = 0x5a21; /* AL = '!' */
            cpu.reg[SI] = 0x302;
            cpu.reg[CX] = nonzero ? 0x1234 : 0;
            cpu.flags = nonzero ? 0xf202 : 0x0ad7;
            if (df)
                cpu.flags |= CPU_FLAG_DF;
            Cpu expected = cpu;
            size_t budget = 1;
            uint8_t value;
            segment[0] = 0xaa;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip++;
            expected.reg[DI] = df ? 0x300 : 0x302;
            check_cpu(&cpu, &expected);
            assert(segment[0] == 0xaa);
            check_windows("[Dd]", "[!e]", "[Ss]");
        }
    }
}

static void stosb_wrap(void)
{
    for (unsigned df = 0; df < 2; ++df) {
        Cpu cpu = copy_cpu;
        cpu.reg[DI] = df ? 0 : 0xffff;
        if (df)
            cpu.flags |= CPU_FLAG_DF;
        Cpu expected = cpu;
        segment[COM_ENTRY] = 0xaa;
        segment[0] = segment[0xffff] = '_';
        assert(step(&cpu, com_map) == CPU_BUDGET);
        assert(segment[expected.reg[DI]] == 1);
        expected.reg[DI] = df ? 0xffff : 0;
        expected.ip++;
        check_cpu(&cpu, &expected);
        assert(segment[cpu.reg[DI]] == '_' && segment[COM_ENTRY] == 0xaa);
    }

    Cpu cpu = copy_cpu, expected = cpu;
    cpu.ip = 0xffff;
    segment[0xffff] = 0xaa;
    segment[0x401] = '_';
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 0;
    expected.reg[DI]++;
    check_cpu(&cpu, &expected);
    assert(segment[0x401] == 1 && segment[0xffff] == 0xaa);
}

static void stosb_budget(void)
{
    /* ES:0001 precedes the opcode at CS:0103, the last byte of the map. */
    uint8_t bytes[] = {'[', '_', ']', 0xaa};
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10100, 0};
    Cpu cpu = split_cpu;
    cpu.ip = 0x103;
    cpu.es = 0x1010;
    cpu.reg[DI] = 1;
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    map.length = 3;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[_]\xaa", 4));
    map.length = sizeof bytes;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip++;
    expected.reg[DI]++;
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[4]\xaa", 4));
}

static void loaded_es_stosb(void)
{
    /* MOV ES,DX; STOSB. The old ES and DS:DI are valid on the fault path. */
    for (unsigned invalid = 0; invalid < 2; ++invalid) {
        GuestMemory map = limited(split_map(), 0x2202); /* 'E' is the last byte. */
        Cpu cpu = split_cpu;
        cpu.es = cpu.ds;
        cpu.reg[DX] = invalid ? 0xffff : 0x1200;
        if (!invalid)
            cpu.ds = 0xffff;
        Cpu expected = cpu;
        size_t budget = 2;
        uint8_t value;
        memcpy(segment, "\x8e\xc2\xaa", 3);
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget && stop == (invalid ? CPU_MEMORY : CPU_BUDGET));
        expected.es = expected.reg[DX];
        expected.ip += 2;
        if (!invalid) {
            expected.ip++;
            expected.reg[DI]++;
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, "\x8e\xc2\xaa", 3));
        check_windows("[Dd]", invalid ? "[Ee]" : "[4e]", "[Ss]");
    }
}

static void stosb_alias_fetch(void)
{
    /* ES:0001 aliases CS:0101. Replace HLT with INT before falling through. */
    Cpu cpu = split_cpu;
    cpu.es = 0x1010;
    cpu.reg[DI] = 1;
    cpu.reg[AX] = 0x5acd;
    Cpu expected = cpu;
    GuestMemory map = limited(split_map(), 3);
    size_t budget = 2;
    uint8_t vector;
    memcpy(segment, "\xaa\xf4\x21", 3);
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_INT);
    assert(!budget && vector == 0x21);
    expected.ip += 3;
    expected.reg[DI]++;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, "\xaa\xcd\x21", 3));
}

static void unsupported_stores(void)
{
    static const uint8_t forms[][2] = {
        {0xf2, 0xab}, {0x26, 0xab}, {0xf2, 0xaa}, {0x26, 0xaa},
        {0x2e, 0xaa}, {0x36, 0xaa}, {0x3e, 0xaa}, {0xf0, 0xaa}
    };
    for (unsigned unmapped = 0; unmapped < 2; ++unmapped) {
        GuestMemory map = split_map();
        if (unmapped)
            map.length = 2;
        for (size_t i = 0; i < sizeof forms / sizeof forms[0]; ++i) {
            Cpu cpu = split_cpu;
            if (unmapped)
                cpu.reg[CX] = 0; /* Reject invalid prefixes even with CX zero. */
            Cpu expected = cpu;
            size_t budget = 2;
            uint8_t value = 0;
            memcpy(segment, forms[i], 2);
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
            assert(budget == 1 && value == forms[i][0]);
            check_cpu(&cpu, &expected);
            assert(!memcmp(segment, forms[i], 2));
            check_windows("[Dd]", "[Ee]", "[Ss]");
        }
    }
}

static void unsupported_repeat_followers(uint8_t prefix)
{
    GuestMemory map = limited(split_map(), 2); /* No data or third byte mapped. */
    for (unsigned count = 0; count <= 1; ++count) {
        Cpu cpu = split_cpu;
        cpu.reg[CX] = count;
        Cpu expected = cpu;
        for (unsigned next = 0; next < 256; ++next) {
            if (next == 0xae || (prefix == 0xf3 && (next == 0xa4 || next == 0xa5 ||
                next == 0xaa || next == 0xab || next == 0xa6 || next == 0xaf)))
                continue;
            size_t budget = 2;
            uint8_t value = 0;
            segment[0] = prefix;
            segment[1] = next;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
            assert(budget == 1 && value == prefix);
            check_cpu(&cpu, &expected);
            assert(segment[0] == prefix && segment[1] == next);
            check_windows("[Dd]", "[Ee]", "[Ss]");
        }
    }
}

static void repe_scasw(void)
{
    for (unsigned zf = 0; zf < 2; ++zf) {
        for (unsigned mismatch = 0; mismatch < 16; mismatch += 15) {
            Cpu cpu = copy_cpu;
            cpu.reg[AX] = 0x0101;
            cpu.reg[CX] = 16;
            cpu.reg[DI] = 0;
            cpu.flags = 0x0206 | (zf ? CPU_FLAG_ZF : 0);
            Cpu expected = cpu;
            memcpy(segment + COM_ENTRY, "\xf3\xaf\x58\x74\x01\xf4\x90", 7);
            memset(segment, 1, 32);
            if (mismatch < 16)
                segment[2 * mismatch] = 2;
            memcpy(segment + 0xfffe, "\x78\x56", 2);
            size_t budget = mismatch + 1;
            uint8_t value;
            assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
            expected.reg[DI] = 2 * (mismatch + 1);
            expected.reg[CX] = 15 - mismatch;
            expected.flags = 0x0297;
            expected.ip += 2;
            check_cpu(&cpu, &expected);
            assert(segment[2 * mismatch] == 2);
        }
    }

    for (unsigned back = 0; back < 2; ++back) {
        Cpu cpu = copy_cpu;
        cpu.reg[AX] = 0x0101;
        cpu.reg[CX] = 16;
        cpu.reg[DI] = back ? 0 : 0xfffe;
        cpu.flags = back ? 0x0602 : 0x0202;
        Cpu expected = cpu;
        memset(segment, 1, 32);
        memset(segment + 0xffe0, 1, 32);
        memcpy(segment + COM_ENTRY, "\xf3\xaf", 2);
        assert(step(&cpu, com_map) == CPU_BUDGET);
        expected.reg[DI] = back ? 0xfffe : 0;
        expected.reg[CX] = 15;
        expected.flags |= CPU_FLAG_ZF | CPU_FLAG_PF;
        check_cpu(&cpu, &expected);
        size_t budget = 15;
        uint8_t value;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 2;
        expected.reg[CX] = 0;
        expected.reg[DI] = back ? 0xffe0 : 30;
        check_cpu(&cpu, &expected);
    }

    GuestMemory map = limited(split_map(), 0x2204);
    memcpy(segment, "\xf3\xaf", 2);
    memcpy(segment + 0x2201, "\x01\x01\x01\x01", 4);
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x0101;
    cpu.reg[CX] = 2;
    Cpu expected = cpu;
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    expected.reg[DI] += 2;
    expected.reg[CX]--;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    map.length++;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[DI] += 2;
    expected.reg[CX] = 0;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2201, "\x01\x01\x01\x01", 4));

    cpu = copy_cpu;
    cpu.reg[DI] = 0xffff;
    cpu.reg[CX] = 1;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\xf3\xaf", 2);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
}

static void word_stores(void)
{
    Cpu cpu = copy_cpu;
    cpu.reg[AX] = 0;
    cpu.reg[CX] = 0x100;
    cpu.reg[DI] = 0x534c;
    cpu.flags = 0x0206;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\xf3\xab\x11\xc9\xf3\xaa", 6);
    memset(segment + 0x534b, '!', 514);
    size_t budget = 0x100;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.reg[CX] = 0;
    expected.reg[DI] = 0x554c;
    check_cpu(&cpu, &expected);
    for (unsigned i = 0x534c; i < 0x554c; ++i)
        assert(!segment[i]);
    budget = 2;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(segment[0x534b] == '!' && segment[0x554c] == '!');

    for (unsigned back = 0; back < 2; ++back) {
        cpu = copy_cpu;
        cpu.reg[AX] = 0x1234;
        cpu.reg[DI] = back ? 0 : 0xfffe;
        cpu.reg[CX] = 0;
        cpu.flags = back ? 0x0ed7 : 0x0ad7;
        expected = cpu;
        segment[COM_ENTRY] = 0xab;
        memset(segment, '!', 3);
        memset(segment + 0xfffd, '!', 3);
        assert(step(&cpu, com_map) == CPU_BUDGET);
        expected.ip++;
        expected.reg[DI] = back ? 0xfffe : 0;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + (back ? 0 : 0xfffe), "\x34\x12", 2));
        assert(segment[0xfffd] == '!' && segment[2] == '!');
    }

    cpu = copy_cpu;
    cpu.reg[DI] = 0xffff;
    expected = cpu;
    wide[COM_ENTRY] = 0xab;
    wide[0xffff] = wide[0x10000] = wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(wide[0xffff] == '!' && wide[0x10000] == '!' && wide[0] == '!');

    GuestMemory map = limited(split_map(), 0x2206);
    memcpy(segment, "\xf3\xab", 2);
    memset(segment + 0x2200, '!', 8);
    cpu = split_cpu;
    cpu.reg[CX] = 3;
    expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.reg[DI] += 2;
    expected.reg[CX]--;
    check_cpu(&cpu, &expected);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    expected.reg[DI] += 2;
    expected.reg[CX]--;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2200, "!\x34\x12\x34\x12!!!", 8));
    map.length++;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.reg[DI] += 2;
    expected.reg[CX] = 0;
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2200, "!\x34\x12\x34\x12\x34\x12!", 8));
}

static void directional_rep_stosb(void)
{
    for (unsigned df = 0; df < 2; ++df) {
        for (unsigned zf = 0; zf < 2; ++zf) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[AX] = 0x5a21; /* AL = '!', CX = 2 */
            cpu.reg[DI] = df ? 0x302 : 0x301;
            cpu.flags = zf ? 0x0ad7 : 0xf202;
            if (df)
                cpu.flags |= CPU_FLAG_DF;
            Cpu expected = cpu;
            size_t budget = 2;
            uint8_t value;
            memcpy(segment, "\xf3\xaa", 2);
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += 2;
            expected.reg[CX] = 0;
            expected.reg[DI] = df ? 0x300 : 0x303;
            check_cpu(&cpu, &expected);
            assert(!memcmp(segment, "\xf3\xaa", 2));
            check_windows("[Dd]", "[!!]", "[Ss]");
        }
    }
}

static void rep_stosb_clear(void)
{
    /* Synthetic BSS extent from the static trace. MOV ES,DX; REP STOSB. */
    Cpu cpu = split_cpu;
    cpu.ds = 0xffff;
    cpu.reg[DX] = cpu.cs;
    cpu.reg[AX] = 0x5a00;
    cpu.reg[DI] = 0x3568;
    cpu.reg[CX] = 0x8236 - 0x3568;
    Cpu expected = cpu;
    size_t budget = 1 + cpu.reg[CX];
    uint8_t value;
    memcpy(segment + COM_ENTRY, "\x8e\xc2\xf3\xaa", 4);
    memset(segment + 0x3567, '!', cpu.reg[CX] + 2u);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.es = expected.reg[DX];
    expected.ip += 4;
    expected.reg[CX] = 0;
    expected.reg[DI] = 0x8236;
    check_cpu(&cpu, &expected);
    for (unsigned i = 0x3568; i < 0x8236; ++i)
        assert(segment[i] == 0);
    assert(segment[0x3567] == '!' && segment[0x8236] == '!');
}

static void rep_stosb_wrap(void)
{
    for (unsigned df = 0; df < 2; ++df) {
        Cpu cpu = split_cpu;
        cpu.es = cpu.cs;
        cpu.reg[DI] = df ? 0 : 0xffff;
        if (df)
            cpu.flags |= CPU_FLAG_DF;
        Cpu expected = cpu;
        size_t budget = 2;
        uint8_t value;
        memcpy(segment + COM_ENTRY, "\xf3\xaa", 2);
        memcpy(segment + 0xfffe, "[_", 2);
        memcpy(segment, "_]", 2);
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 2;
        expected.reg[CX] = 0;
        expected.reg[DI] = df ? 0xfffe : 1;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0xfffe, "[4", 2) && !memcmp(segment, "4]", 2));
    }

    /* The follower wraps through CS:0000. Bare AA then ignores the zero CX. */
    Cpu cpu = split_cpu;
    cpu.ip = 0xffff;
    cpu.reg[CX] = 1;
    Cpu expected = cpu;
    segment[0xffff] = 0xf3;
    segment[0] = segment[1] = 0xaa;
    memcpy(segment + 0x2300, "[__]", 4);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[CX] = 0;
    expected.reg[DI]++;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2300, "[4_]", 4));
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip++;
    expected.reg[DI]++;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2300, "[44]", 4));
}

static void rep_stosb_faults(void)
{
    /* The third destination is outside the map but inside the backing. */
    for (unsigned fault = 0; fault < 2; ++fault) {
        GuestMemory map = limited(split_map(), 0x2203);
        Cpu cpu = split_cpu;
        cpu.reg[CX] = 4;
        Cpu expected = cpu;
        size_t budget = fault ? 4 : 2;
        uint8_t value;
        memcpy(segment, "\xf3\xaa", 2);
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(stop == (fault ? CPU_MEMORY : CPU_BUDGET));
        assert(budget == (fault ? 1u : 0u));
        expected.reg[DI] += 2;
        expected.reg[CX] = 2;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, "\xf3\xaa", 2));
        check_windows("[Dd]", "[44]", "[Ss]");
    }
}

static void rep_stosb_budget(void)
{
    /* Data below code; AA is the last mapped byte on exact completion. */
    uint8_t bytes[] = {'[', '_', '_', '_', ']', 0xcd, 0x21, 0xf3, 0xaa};
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10100, sizeof bytes};
    Cpu cpu = split_cpu;
    cpu.ip = 0x105;
    cpu.es = 0x1010;
    cpu.reg[DI] = 1;
    cpu.reg[CX] = 3;
    Cpu expected = cpu;
    size_t budget = 3;
    uint8_t vector;
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_INT);
    assert(vector == 0x21 && budget == 2);
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[___]", 5));
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
    expected.reg[DI] = 3;
    expected.reg[CX] = 1;
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[44_]", 5));
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[44_]\xcd\x21\xf3\xaa", sizeof bytes));

    map.length = 0;
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    map.length = 7; /* Even the prefix is unmapped. */
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[44_]\xcd\x21\xf3\xaa", sizeof bytes));
    map.length = sizeof bytes;
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.reg[DI]++;
    expected.reg[CX] = 0;
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[444]\xcd\x21\xf3\xaa", sizeof bytes));
}

static void rep_stosb_alias_fetch(void)
{
    /* ES:0000 aliases CS:0100. A fresh call decodes the overwritten prefix. */
    for (unsigned retry = 0; retry < 2; ++retry) {
        GuestMemory map = limited(split_map(), 4);
        Cpu cpu = split_cpu;
        cpu.es = 0x1010;
        cpu.reg[DI] = 0;
        cpu.reg[CX] = 3;
        cpu.reg[AX] = 0x5acd;
        Cpu expected = cpu;
        size_t budget = retry ? 1 : 4;
        uint8_t vector;
        memcpy(segment, "\xf3\xaa\xf4\x21", 4);
        if (retry) {
            assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_BUDGET && !budget);
            expected.reg[DI] = 1;
            expected.reg[CX] = 2;
            check_cpu(&cpu, &expected);
            assert(!memcmp(segment, "\xcd\xaa\xf4\x21", 4));
            budget = 1;
        }
        assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_INT && !budget);
        if (retry) {
            assert(vector == 0xaa && !memcmp(segment, "\xcd\xaa\xf4\x21", 4));
            expected.ip += 2;
        } else {
            assert(vector == 0x21 && !memcmp(segment, "\xcd\xcd\xcd\x21", 4));
            expected.ip += 4;
            expected.reg[DI] = 3;
            expected.reg[CX] = 0;
        }
        check_cpu(&cpu, &expected);
    }
}

static void single_scasb(void)
{
    static const struct {
        uint8_t al, byte;
        uint16_t flags;
    } cases[] = {
        {0x33, 0x33, 0x0044}, /* zero, even parity */
        {0x00, 0x01, 0x0095}, /* FF, borrow and auxiliary borrow */
        {0x80, 0x01, 0x0810}, /* positive overflow, odd parity */
        {0x7f, 0xff, 0x0881}  /* negative overflow and borrow */
    };
    segment[COM_ENTRY] = 0xae;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned variant = 0; variant < 4; ++variant) {
            Cpu cpu = copy_cpu;
            cpu.ds = 0xffff;
            cpu.reg[AX] = 0xa500 | cases[i].al;
            cpu.reg[CX] = variant & 1 ? 0x1234 : 0;
            cpu.reg[DI] = variant & 2 ? 0 : 0xffff;
            cpu.flags = (variant & 1 ? 0xffff : 0x0202) & ~CPU_FLAG_DF;
            if (variant & 2)
                cpu.flags |= CPU_FLAG_DF;
            segment[cpu.reg[DI]] = cases[i].byte;
            Cpu expected = cpu;
            expected.ip++;
            expected.reg[DI] = variant & 2 ? 0xffff : 0;
            expected.flags = (cpu.flags & ~0x08d5u) | cases[i].flags;
            assert(step(&cpu, com_map) == CPU_BUDGET);
            check_cpu(&cpu, &expected);
            assert(segment[cpu.reg[DI] ? 0 : 0xffff] == cases[i].byte);
            assert(segment[COM_ENTRY] == 0xae);
        }
    }

    Cpu cpu = copy_cpu;
    cpu.es = 0x40;
    cpu.reg[DI] = 0x4a;
    cpu.reg[AX] = 0x5a00;
    cpu.reg[CX] = 0;
    cpu.flags = 0x0202;
    Cpu expected = cpu;
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    ++expected.ip;
    ++expected.reg[DI];
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
}

static void repe_scasb(void)
{
    uint8_t code[] = {0xf3, 0xae};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x4a20;
    cpu.reg[CX] = 0;
    cpu.reg[DI] = 0x81;
    cpu.flags = 0x0206;
    Cpu expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    check_cpu(&cpu, &expected);

    /* Resume at the prefix after an equal byte, then fault on the third. */
    map = split_map();
    map.length = 0x2203;
    memcpy(segment, code, sizeof code);
    memcpy(segment + 0x2201, "  !", 3);
    cpu = split_cpu;
    cpu.reg[AX] = 0x4a20;
    cpu.reg[CX] = 4;
    cpu.flags = 0x0206;
    expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.reg[DI]++;
    expected.reg[CX]--;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    expected.reg[DI]++;
    expected.reg[CX]--;
    check_cpu(&cpu, &expected);
    map.length++;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[DI]++;
    expected.reg[CX]--;
    expected.flags = 0x0297; /* 20h minus 21h */
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2201, "  !", 3));

    for (unsigned back = 0; back < 2; ++back) {
        cpu = split_cpu;
        cpu.es = cpu.cs;
        cpu.reg[DI] = back ? 0 : 0xffff;
        cpu.reg[CX] = 2;
        cpu.reg[AX] = 0x4a20;
        cpu.flags = back ? 0x0602 : 0x0202;
        expected = cpu;
        memcpy(segment + COM_ENTRY, code, sizeof code);
        segment[0xffff] = segment[0] = 0x20;
        budget = 2;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 2;
        expected.reg[DI] = back ? 0xfffe : 1;
        expected.reg[CX] = 0;
        expected.flags |= CPU_FLAG_ZF | CPU_FLAG_PF;
        check_cpu(&cpu, &expected);
    }
}

static void directional_repne_scasb(void)
{
    /* ES:0300 contains [Ee]. The matching byte counts in both directions. */
    static const struct {
        uint8_t al;
        uint16_t di, cx, flags, final_di, remaining, final_flags;
    } cases[] = {
        {'e', 0x301, 4, 0x0ad7, 0x303, 2, 0x0246}, /* incoming ZF set */
        {'E', 0x302, 4, 0xf602, 0x300, 2, 0xf646}, /* reverse */
        {'E', 0x301, 3, 0xf202, 0x302, 2, 0xf246}, /* first byte */
        {'E', 0x302, 2, 0x0ed7, 0x300, 0, 0x0646}, /* last byte */
        {'d', 0x301, 2, 0x0ad7, 0x303, 0, 0x0297}  /* miss: 'd' - 'e' = FF */
    };
    GuestMemory map = split_map();
    memcpy(segment, "\xf2\xae", 2);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.reg[AX] = 0x5a00 | cases[i].al;
        cpu.reg[DI] = cases[i].di;
        cpu.reg[CX] = cases[i].cx;
        cpu.flags = cases[i].flags;
        Cpu expected = cpu;
        size_t budget = cases[i].cx - cases[i].remaining;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 2;
        expected.reg[DI] = cases[i].final_di;
        expected.reg[CX] = cases[i].remaining;
        expected.flags = cases[i].final_flags;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, "\xf2\xae", 2));
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void repne_scasb_flags(void)
{
    static const struct { uint8_t al; uint16_t flags; } cases[] = {
        {0x00, CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_SF},
        {0x80, CPU_FLAG_AF | CPU_FLAG_OF},
        {0x01, CPU_FLAG_PF | CPU_FLAG_ZF},
        {0x02, 0}
    };
    GuestMemory map = split_map();
    memcpy(segment, "\xf2\xae", 2);
    segment[0x2201] = 1;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (unsigned set = 0; set < 2; ++set) {
            Cpu cpu = split_cpu;
            cpu.flags = set ? 0xffff : 0;
            cpu.reg[AX] = 0x5a00 | cases[i].al;
            cpu.reg[CX] = 1;
            Cpu expected = cpu;
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += 2;
            expected.reg[DI] = set ? 0x300 : 0x302;
            expected.reg[CX] = 0;
            expected.flags = (set ? 0xf72a : 0) | cases[i].flags;
            check_cpu(&cpu, &expected);
            check_windows("[Dd]", "[\001e]", "[Ss]");
        }
    }
}

static void loaded_es_repne_scasb(void)
{
    /* MOV ES,DX; REPNE SCASB; JZ over HLT to INT 21h. DS:SI is unmapped. */
    static const uint8_t code[] = {0x8e, 0xc2, 0xf2, 0xae, 0x74, 1, 0xf4, 0xcd, 0x21};
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[DX] = cpu.es;
    cpu.es = cpu.ds;
    cpu.ds = 0xffff;
    cpu.reg[AX] = 0x5a00;
    cpu.reg[CX] = 0x102;
    Cpu expected = cpu;
    size_t budget = 1 + 257 + 2;
    uint8_t vector;
    memcpy(segment, code, sizeof code);
    memset(segment + 0x2201, 'x', 256);
    memcpy(segment + 0x2301, "\0]", 2);
    assert(cpu_run(&cpu, &map, &budget, &vector) == CPU_INT);
    assert(!budget && vector == 0x21);
    expected.es = expected.reg[DX];
    expected.reg[DI] = 0x402;
    expected.reg[CX] = 1;
    expected.flags = 0x0246;
    expected.ip += sizeof code;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, code, sizeof code) && segment[0x2200] == '[');
    for (unsigned i = 0x2201; i < 0x2301; ++i)
        assert(segment[i] == 'x');
    assert(!memcmp(segment + 0x2301, "\0]", 2));
}

static void repne_scasb_wrap(void)
{
    for (unsigned df = 0; df < 2; ++df) {
        Cpu cpu = split_cpu;
        cpu.es = cpu.cs;
        cpu.reg[DI] = df ? 0 : 0xffff;
        cpu.reg[AX] = df ? 0x5a41 : 0x5a42;
        if (df)
            cpu.flags |= CPU_FLAG_DF;
        Cpu expected = cpu;
        size_t budget = 2;
        uint8_t value;
        memcpy(segment + COM_ENTRY, "\xf2\xae", 2);
        memcpy(segment + 0xfffe, "[A", 2);
        memcpy(segment, "B]", 2);
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 2;
        expected.reg[CX] = 0;
        expected.reg[DI] = df ? 0xfffe : 1;
        expected.flags = df ? 0x0646 : 0x0246;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0xfffe, "[A", 2) && !memcmp(segment, "B]", 2));
    }

    Cpu cpu = split_cpu;
    cpu.ip = 0xffff;
    Cpu expected = cpu;
    segment[0xffff] = 0xf2;
    segment[0] = 0xae;
    memcpy(segment + 0x2300, "[4]", 3);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[CX] = 1;
    expected.reg[DI]++;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x2300, "[4]", 3));
    assert(segment[0xffff] == 0xf2 && segment[0] == 0xae);
}

static void repne_scasb_limits(void)
{
    /* The third byte is backed but unmapped. A match on the second finishes
     * even with CX left. With spare budget the next unit buys the INT. */
    for (unsigned match = 0; match < 2; ++match) {
        for (unsigned spare = 0; spare < 2; ++spare) {
            GuestMemory map = limited(split_map(), 0x2203);
            Cpu cpu = split_cpu;
            cpu.reg[AX] = 0x5a64; /* 'd' */
            cpu.reg[CX] = 4;
            Cpu expected = cpu;
            size_t budget = spare ? 4 : 2;
            uint8_t value;
            memcpy(segment, "\xf2\xae\xcd\x21", 4);
            if (match)
                segment[0x2202] = 'd';
            CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
            if (!spare)
                assert(stop == CPU_BUDGET && !budget);
            else if (match)
                assert(stop == CPU_INT && value == 0x21 && budget == 1);
            else
                assert(stop == CPU_MEMORY && budget == 1);
            if (match)
                expected.ip += spare ? 4 : 2;
            expected.reg[DI] += 2;
            expected.reg[CX] = 2;
            expected.flags = match ? 0x0246 : 0x0297;
            check_cpu(&cpu, &expected);
            assert(!memcmp(segment, "\xf2\xae\xcd\x21", 4));
            check_windows("[Dd]", match ? "[Ed]" : "[Ee]", "[Ss]");
        }
    }
}

static void repne_scasb_resume(void)
{
    /* AL = '4'. Data precedes the code; AE is the last mapped byte. */
    uint8_t bytes[] = {'[', '1', '5', '4', ']', 0xcd, 0x21, 0xf2, 0xae};
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10100, sizeof bytes};
    Cpu cpu = split_cpu;
    cpu.ip = 0x105;
    cpu.es = 0x1010;
    cpu.reg[DI] = 1;
    cpu.reg[CX] = 4;
    Cpu expected = cpu;
    size_t budget = 3;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT);
    assert(value == 0x21 && budget == 2);
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.reg[DI] = 3;
    expected.reg[CX] = 2;
    expected.flags = 0x0297; /* '4' - '5' */
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[154]\xcd\x21\xf2\xae", sizeof bytes));

    map.length = 0;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    map.length = 7;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    map.length = sizeof bytes;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.reg[DI]++;
    expected.reg[CX] = 1;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(!memcmp(bytes, "[154]\xcd\x21\xf2\xae", sizeof bytes));
}

static void repne_scasb_redecode(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[AX] = 0x5a65; /* 'e' */
    Cpu expected = cpu;
    size_t budget = 2;
    uint8_t value;
    memcpy(segment, "\xf2\xae", 2);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.reg[DI]++;
    expected.reg[CX] = 1;
    expected.flags = 0x0202; /* 'e' - 'E' = 20h */
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, "\xf2\xae", 2));
    segment[1] = 0xaf;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
    assert(value == 0xf2 && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment, "\xf2\xaf", 2));
    check_windows("[Dd]", "[Ee]", "[Ss]");
}

static void directional_loads(void)
{
    /* LODSW at odd SI, then LODSB from the next source, preserving AH. */
    static const struct { uint16_t flags, cx, after_word, after_byte, final_ax; } cases[] = {
        {0x0ad7, 0,      0x1819, 0x181a, 0xb76e},
        {0x0602, 0x1234, 0x1815, 0x1814, 0xb741}
    };
    static const uint8_t data[] = {'[', 0x41, 0x92, 0x35, 0xb7, 0x6e, ']'};
    size_t i;
    memcpy(segment + COM_ENTRY, "\xad\xac\x40", 3); /* INC AX must not run. */
    memcpy(segment + 0x1814, data, sizeof data);
    memcpy(segment + 0x400, "[__]", 4);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu, expected;
        size_t budget = 0;
        uint8_t value;
        cpu.flags = cases[i].flags;
        cpu.reg[CX] = cases[i].cx;
        cpu.reg[SI] = 0x1817;
        expected = cpu;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.reg[AX] = 0xb735;
        expected.reg[SI] = cases[i].after_word;
        ++expected.ip;
        check_cpu(&cpu, &expected);
        assert(step(&cpu, com_map) == CPU_BUDGET);
        expected.reg[AX] = cases[i].final_ax;
        expected.reg[SI] = cases[i].after_byte;
        ++expected.ip;
        check_cpu(&cpu, &expected);
        assert(memcmp(segment + 0x1814, data, sizeof data) == 0);
        assert(memcmp(segment + 0x400, "[__]", 4) == 0);
    }
}

static void load_wrap(void)
{
    static const struct { uint8_t op; uint16_t flags, si, next_si, ax; } cases[] = {
        {0xac, 0,           0xffff, 0,      0x5abc},
        {0xac, CPU_FLAG_DF, 0,      0xffff, 0x5a23},
        {0xad, 0,           0xfffe, 0,      0xbc81},
        {0xad, CPU_FLAG_DF, 0,      0xfffe, 0x6723}
    };
    Cpu cpu, expected;
    size_t i;
    memcpy(segment + 0xfffd, "[\x81\xbc", 3);
    memcpy(segment, "\x23\x67]", 3);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        cpu = copy_cpu;
        cpu.flags |= cases[i].flags;
        cpu.reg[AX] = 0x5a11;
        cpu.reg[SI] = cases[i].si;
        segment[COM_ENTRY] = cases[i].op;
        expected = cpu;
        expected.reg[AX] = cases[i].ax;
        expected.reg[SI] = cases[i].next_si;
        ++expected.ip;
        assert(step(&cpu, com_map) == CPU_BUDGET);
        check_cpu(&cpu, &expected);
        assert(memcmp(segment + 0xfffd, "[\x81\xbc", 3) == 0);
        assert(memcmp(segment, "\x23\x67]", 3) == 0);
    }

    /* Only IP wraps here, not the data address. */
    cpu = copy_cpu;
    cpu.ip = 0xffff;
    segment[0xffff] = 0xad;
    memcpy(segment + 0x300, "[\x72\xa9]", 4);
    expected = cpu;
    expected.ip = 0;
    expected.reg[AX] = 0xa972;
    expected.reg[SI] = 0x303;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(memcmp(segment + 0x300, "[\x72\xa9]", 4) == 0);
}

static void load_faults(void)
{
    static const struct { uint8_t op; uint16_t si; size_t size; } cases[] = {
        {0xac, 0x301, 0x301}, /* unmapped byte */
        {0xad, 0x301, 0x302}, /* low byte only */
        {0xad, 0xffff, SEGMENT_SIZE}
    };
    size_t i;
    unsigned df;
    memcpy(segment + 0x300, "[ab]", 4);
    segment[0xffff] = '!';
    segment[0] = '?';
    segment[0x401] = '_';
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        segment[COM_ENTRY] = cases[i].op;
        for (df = 0; df <= 1; ++df) {
            GuestMemory memory = limited(com_map, COM_ENTRY);
            Cpu cpu = copy_cpu, expected;
            size_t budget = 2;
            uint8_t value;
            cpu.reg[AX] = 0xbeef;
            cpu.reg[SI] = cases[i].si;
            if (df)
                cpu.flags |= CPU_FLAG_DF;
            expected = cpu;
            assert(cpu_run(&cpu, &memory, &budget, &value) == CPU_FETCH && budget == 2);
            check_cpu(&cpu, &expected);
            memory.length = cases[i].size;
            assert(cpu_run(&cpu, &memory, &budget, &value) == CPU_MEMORY && budget == 1);
            check_cpu(&cpu, &expected);
            assert(memcmp(segment + 0x300, "[ab]", 4) == 0);
            assert(segment[0xffff] == '!' && segment[0] == '?' && segment[0x401] == '_');
        }
    }
}

static void es_lodsw(void)
{
    uint8_t value;
    for (int reverse = 0; reverse < 2; ++reverse) {
        GuestMemory map = split_map();
        map.length = sizeof segment;
        Cpu cpu = split_cpu;
        cpu.flags = reverse ? 0xffff : 0x0202;
        cpu.reg[CX] = reverse ? 0x2204 : 0;
        cpu.reg[SI] = reverse ? 0x97c6 : 0x97c4;
        memcpy(segment, "\x26\xad\x26\xad\xad", 5);
        assert(guest_write16(&map, cpu.es, 0x97c4, 0x0019));
        assert(guest_write16(&map, cpu.es, 0x97c6, 0x25e3));
        assert(guest_write16(&map, cpu.ds, reverse ? 0x97c2 : 0x97c8, 0x5a42));
        Cpu expected = cpu;
        for (int i = 0; i < 3; ++i) {
            size_t budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip += i == 2 ? 1 : 2;
            expected.reg[SI] += reverse ? -2 : 2;
            expected.reg[AX] = i == 2 ? 0x5a42 : (i == reverse ? 0x0019 : 0x25e3);
            check_cpu(&cpu, &expected);
        }
        assert(!memcmp(segment + 0xb6c4, "\x19\x00\xe3\x25", 4));
    }

    GuestMemory map = split_map();
    memcpy(segment, "\x26\xad", 2);
    Cpu cpu = split_cpu, expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 0x6545;
    expected.reg[SI] += 2;
    check_cpu(&cpu, &expected);

    memcpy(wide + COM_ENTRY, "\x26\xad\x26\xad", 4);
    cpu = copy_cpu;
    cpu.reg[SI] = 0xfffe;
    wide[0xfffe] = 0x19;
    wide[0xffff] = 0;
    expected = cpu;
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 0x19;
    expected.reg[SI] = 0;
    check_cpu(&cpu, &expected);
    cpu.reg[SI] = 0xffff;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);

    cpu.ip = 0xffff;
    cpu.reg[SI] = 0;
    cpu.flags |= CPU_FLAG_DF;
    wide[0xffff] = 0x26;
    wide[0] = 0xad;
    wide[1] = 0x42;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[AX] = 0x42ad;
    expected.reg[SI] = 0xfffe;
    check_cpu(&cpu, &expected);

    memcpy(segment + COM_ENTRY, "\x26\xad", 2);
    cpu = copy_cpu;
    cpu.es = 0x40;
    cpu.reg[SI] = 0x4a;
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    size_t budget = 1;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.reg[AX] = 0;
    expected.reg[SI] += 2;
    check_cpu(&cpu, &expected);
}

static void lodsb_scope(uint8_t prefix, uint16_t first_ax)
{
    /* CS:0301 is 'C', ES:0301 is 'E', SS:0301 is 'S'. The next load reads 'd' or '[D' through DS. */
    static const struct { uint8_t next; uint16_t flags, cx, si, final_si, ax; } cases[] = {
        {0xac, 0x0ad7, 0,      0x302, 0x303, 0x1264},
        {0xad, 0xf602, 0x1234, 0x300, 0x2fe, 0x445b}
    };
    GuestMemory map = split_map();
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const uint8_t code[] = {prefix, 0xac, cases[i].next};
        memcpy(segment, code, sizeof code);
        Cpu initial = split_cpu;
        initial.flags = cases[i].flags;
        initial.reg[CX] = cases[i].cx;
        initial.reg[DI] = initial.reg[BP] = 0x302; /* Not SI. */
        Cpu cpu = initial, expected = initial;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 2;
        expected.reg[AX] = first_ax;
        expected.reg[SI] = cases[i].si;
        check_cpu(&cpu, &expected);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip++;
        expected.reg[AX] = cases[i].ax;
        expected.reg[SI] = cases[i].final_si;
        check_cpu(&cpu, &expected);

        /* The override must also expire without leaving cpu_run. */
        cpu = initial;
        budget = 2;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, code, sizeof code));
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void cs_lodsb(void)
{
    uint8_t value;
    for (unsigned reverse = 0; reverse < 2; ++reverse) {
        Cpu cpu = split_cpu;
        cpu.reg[SI] = reverse ? 0 : 0xffff;
        cpu.flags = reverse ? 0xffff : 0x0202;
        Cpu expected = cpu;
        memcpy(segment + COM_ENTRY, "\x2e\xac", 2);
        segment[0xffff] = 0x91;
        segment[0] = 0x27;
        size_t budget = 1;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.reg[AX] = reverse ? 0x1227 : 0x1291;
        expected.reg[SI] = reverse ? 0xffff : 0;
        expected.ip += 2;
        check_cpu(&cpu, &expected);
        assert(segment[0] == 0x27 && segment[0xffff] == 0x91);
    }

    Cpu cpu = split_cpu;
    cpu.ip = 0xffff;
    segment[0xffff] = 0x2e;
    segment[0] = 0xac;
    segment[0x301] = 0xda;
    Cpu expected = cpu;
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    size_t budget = 2;
    assert(cpu_run(&cpu, &last, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[SI]++;
    expected.reg[AX] = 0x12da;
    check_cpu(&cpu, &expected);

    /* Both instruction bytes map. DS:SI is valid but CS:SI falls just outside. */
    GuestMemory map = {.bytes = segment, sizeof segment, 0x10000, 0x303};
    cpu = split_cpu;
    cpu.ds = cpu.cs;
    cpu.cs++;
    cpu.reg[SI] = 0x2f3;
    segment[0x2f3] = 0x57;
    memcpy(segment + 0x110, "\x2e\xac", 2);
    expected = cpu;
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    assert(segment[0x2f3] == 0x57 && !memcmp(segment + 0x110, "\x2e\xac", 2));

    /* A data-only display byte is visible to LODSB but cannot supply AC. */
    map = (GuestMemory){.bytes = segment, sizeof segment, 0x500, 2};
    cpu = split_cpu;
    cpu.cs = 0x40;
    cpu.reg[SI] = 0x4a;
    memcpy(segment, "\x2e\xac", 2);
    expected = cpu;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run_with_data(&cpu, &map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.reg[AX] = 0x1200;
    expected.reg[SI]++;
    check_cpu(&cpu, &expected);
    cpu.ip = 0x49;
    expected = cpu;
    map.base = 0x449;
    map.length = 1;
    budget = 1;
    assert(cpu_run_with_data(&cpu, &map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
}

static void loaded_es_lodsb(void)
{
    /* MOV ES,DX; ES:LODSB. Only the new ES:SI matters, not DS or the old ES. */
    GuestMemory map = limited(split_map(), 0x2202); /* 'E' is the last mapped byte. */
    memcpy(segment, "\x8e\xc2\x26\xac", 4);
    for (unsigned invalid = 0; invalid < 2; ++invalid) {
        Cpu cpu = split_cpu;
        cpu.reg[DX] = invalid ? 0xffff : 0x1200;
        cpu.es = 0x1400;
        if (!invalid)
            cpu.ds = 0xffff;
        Cpu expected = cpu;
        size_t budget = 2;
        uint8_t value;
        CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
        assert(!budget);
        expected.es = expected.reg[DX];
        expected.ip += 2;
        if (invalid) {
            assert(stop == CPU_MEMORY);
        } else {
            assert(stop == CPU_BUDGET);
            expected.ip += 2;
            expected.reg[AX] = 0x1245;
            expected.reg[SI]++;
        }
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, "\x8e\xc2\x26\xac", 4));
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void lodsb_override_wrap(uint8_t prefix)
{
    /* Give the source the full window and place CS one paragraph above it. */
    const uint8_t code[] = {prefix, 0xac};
    memcpy(segment + 0x110, code, 2);
    segment[0xffff] = 0xbc;
    segment[0] = 0x23;
    for (unsigned df = 0; df < 2; ++df) {
        Cpu cpu = split_cpu;
        if (prefix == 0x26)
            cpu.es = 0x1000;
        else
            cpu.ss = 0x1000;
        cpu.cs = 0x1001;
        cpu.reg[SI] = df ? 0 : 0xffff;
        if (df)
            cpu.flags |= CPU_FLAG_DF;
        Cpu expected = cpu;
        assert(step(&cpu, com_map) == CPU_BUDGET);
        expected.ip += 2;
        expected.reg[AX] = df ? 0x1223 : 0x12bc;
        expected.reg[SI] = df ? 0xffff : 0;
        check_cpu(&cpu, &expected);
        assert(segment[0xffff] == 0xbc && segment[0] == 0x23);
        assert(!memcmp(segment + 0x110, code, 2));
    }

    /* Fetch the follower at CS:0000 without wrapping SI. */
    Cpu cpu = split_cpu, expected = cpu;
    cpu.ip = 0xffff;
    segment[0xffff] = prefix;
    segment[0] = 0xac;
    memcpy(segment + 0x2300, "[Ee]", 4);
    memcpy(segment + 0x3300, "[Ss]", 4);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[AX] = prefix == 0x26 ? 0x1245 : 0x1253;
    expected.reg[SI]++;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == prefix && segment[0] == 0xac);
    assert(!memcmp(segment + 0x2300, "[Ee]", 4));
    assert(!memcmp(segment + 0x3300, "[Ss]", 4));
}

static void lodsb_prefix_faults(uint8_t prefix)
{
    const uint8_t code[] = {prefix, 0xac};
    GuestMemory map = limited(com_map, COM_ENTRY);
    Cpu cpu = split_cpu;
    size_t budget = 0;
    uint8_t value;
    memcpy(segment + COM_ENTRY, code, sizeof code);
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &split_cpu);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 2);
    check_cpu(&cpu, &split_cpu);
    assert(!memcmp(segment + COM_ENTRY, code, sizeof code));

    /* segment_memory_modrm checks all four comparisons with the same two-byte limit. */
    map = limited(split_map(), 2);
    segment[0] = prefix;
    for (unsigned next = 0; next < 256; ++next) {
        if (next == 0xac || next == 0xc4 || (prefix == 0x36 && (next == 0x8a || next == 0xf6 || next == 0xc7 || next == 0xff || next == 0x0e || next == 0xf7 || next == 0x2b || next == 0x3b || next == 0x81 || next == 0x83 || next == 0xc5 || next == 0xa0 || next == 0xa1 || next == 0xa3 || next == 0x88 || next == 0x8b || next == 0x8c || next == 0x8e || next == 0x89)) || (prefix == 0x26 &&
            (next == 0xad || next == 0x01 || next == 0x02 || next == 0x03 || next == 0x13 || next == 0x89 || next == 0x8a || next == 0xc7 ||
             next == 0x80 || next == 0x81 || next == 0x83 || next == 0x38 || next == 0x3a || next == 0x8b || next == 0x8e ||
             next == 0x0b || next == 0x2b || next == 0x39 || next == 0x3b || next == 0xc6 || next == 0x88 || next == 0xd1 || next == 0xf6 || next == 0xf7 || next == 0xfe || next == 0xff ||
             next == 0xa0 || next == 0xa1 || next == 0xa2 || next == 0xa3 || next == 0x8c)))
            continue;
        segment[1] = next;
        value = 0;
        budget = 2;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
        assert(budget == 1 && value == prefix);
        check_cpu(&cpu, &split_cpu);
        assert(segment[0] == prefix && segment[1] == next);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void repeat_edges(void)
{
    Cpu cpu = {0};
    size_t budget;
    uint8_t value;
    memcpy(segment + COM_ENTRY, "\xf3\xa4\xf3\xa4", 4);
    cpu.ip = COM_ENTRY;
    cpu.reg[SI] = 0xffff;
    cpu.reg[DI] = 0x301;
    segment[0xffff] = 'X';
    segment[0] = 'Y';
    memcpy(segment + 0x300, "[__]", 4);
    assert(step(&cpu, full) == CPU_BUDGET); /* empty repeat still costs one */
    assert(cpu.ip == COM_ENTRY + 2 && cpu.reg[CX] == 0);
    assert(cpu.reg[SI] == 0xffff && cpu.reg[DI] == 0x301);
    assert(memcmp(segment + 0x300, "[__]", 4) == 0);
    cpu.reg[CX] = 1;
    assert(step(&cpu, full) == CPU_BUDGET);
    assert(cpu.ip == COM_ENTRY + 4 && cpu.reg[CX] == 0);
    assert(cpu.reg[SI] == 0 && cpu.reg[DI] == 0x302);
    assert(memcmp(segment + 0x300, "[X_]", 4) == 0);

    /* Decode once even if the destination overwrites the instruction.
     * Fall through to the newly copied STD, not the old F3. */
    cpu.ip = COM_ENTRY;
    cpu.flags = 0;
    cpu.reg[SI] = 0x301;
    cpu.reg[DI] = COM_ENTRY;
    cpu.reg[CX] = 3;
    memcpy(segment + 0x301, "XY\xfd", 3);
    budget = 4;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_BUDGET);
    assert(cpu.ip == COM_ENTRY + 3 && cpu.flags == CPU_FLAG_DF && !budget);
    assert(memcmp(segment + COM_ENTRY, "XY\xfd", 3) == 0);
}

static void repeat_wrap(void)
{
    /* Copy across FFFFh/0000h and back, once in each direction. */
    static const struct { uint16_t flags, edge, data, after_edge, after_data; } cases[] = {
        {0, 0xffff, 0x301, 1, 0x303},
        {CPU_FLAG_DF | CPU_FLAG_ZF, 0, 0x302, 0xfffe, 0x300}
    };
    size_t i;
    memcpy(segment + COM_ENTRY, "\xf3\xa4\xf3\xa4", 4);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = {0};
        size_t budget = 2;
        uint8_t value;
        cpu.ip = COM_ENTRY;
        cpu.flags = cases[i].flags;
        cpu.reg[SI] = cases[i].edge;
        cpu.reg[DI] = cases[i].data;
        cpu.reg[CX] = 2;
        segment[0xffff] = 'X';
        segment[0] = 'Y';
        memcpy(segment + 0x300, "[__]", 4);
        assert(cpu_run(&cpu, &full, &budget, &value) == CPU_BUDGET);
        assert(!budget && cpu.ip == COM_ENTRY + 2 && cpu.reg[CX] == 0);
        assert(cpu.reg[SI] == cases[i].after_edge && cpu.reg[DI] == cases[i].after_data);
        assert(memcmp(segment + 0x300, "[XY]", 4) == 0);
        cpu.reg[SI] = cases[i].data;
        cpu.reg[DI] = cases[i].edge;
        cpu.reg[CX] = 2;
        segment[0] = segment[0xffff] = '_';
        segment[1] = segment[0xfffe] = '!';
        budget = 2;
        assert(cpu_run(&cpu, &full, &budget, &value) == CPU_BUDGET);
        assert(!budget && cpu.ip == COM_ENTRY + 4 && cpu.reg[CX] == 0);
        assert(cpu.reg[SI] == cases[i].after_data && cpu.reg[DI] == cases[i].after_edge);
        assert(segment[0] == 'Y' && segment[0xffff] == 'X');
        assert(segment[1] == '!' && segment[0xfffe] == '!');
        assert(cpu.flags == cases[i].flags);
    }
}

static void backward_repeat(void)
{
    /* Synthetic overlapping spans with the Phase 2C offsets. The first
     * source byte is zero-filled data just past the loaded image. */
    Cpu cpu = {0};
    size_t budget = 0x1df7;
    uint8_t value;
    unsigned i;
    for (i = 0x101; i < 0x1ef7; ++i)
        segment[i] = (uint8_t)i;
    segment[0x1ef7] = 0;
    segment[0x35d6] = segment[0x35d7] = '!';
    memcpy(segment + 0x115, "\xf3\xa4", 2);
    cpu.ip = 0x115;
    cpu.flags = CPU_FLAG_DF | CPU_FLAG_CF;
    cpu.reg[SI] = 0x1ef7;
    cpu.reg[DI] = 0x35d6;
    cpu.reg[CX] = 0x1df7;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_BUDGET);
    assert(!budget && cpu.ip == 0x117 && cpu.reg[CX] == 0);
    assert(cpu.reg[SI] == 0x100 && cpu.reg[DI] == 0x17df);
    assert(cpu.flags == (CPU_FLAG_DF | CPU_FLAG_CF));
    assert(segment[0x17df] == 0xdf && segment[0x35d7] == '!');
    assert(segment[0x17e0] == 1 && segment[0x35d6] == 0);
    assert(segment[0x35d5] == 0xf6); /* source overwritten later */
}

static void exchange_after_copy(void)
{
    /* Post-copy indices after CLD. Check flags before SUB SI,-38h. */
    Cpu cpu = copy_cpu, expected;
    size_t budget = 1;
    uint8_t value;
    cpu.ip = 0x118;
    cpu.reg[SI] = 0x0100;
    cpu.reg[DI] = 0x17df;
    memcpy(segment + cpu.ip, "\x87\xf7\x83\xee\xc8", 5);
    expected = cpu;
    expected.reg[SI] = 0x17df;
    expected.reg[DI] = 0x0100;
    expected.ip += 2;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(cpu.ip == 0x11d && cpu.reg[SI] == 0x1817 && cpu.reg[DI] == 0x0100);
}

static const Cpu exchange_cpu = {
    {0x5511, 0x6622, 0x7733, 0x8844, 0x99aa, 0xbbcc, 0xddee, 0xff00},
    0x1000, 0x2000, 0x3000, 0x4000, COM_ENTRY, 0
};

static void check_exchange(Cpu expected, unsigned length)
{
    unsigned i;
    segment[COM_ENTRY + length] = 0x40; /* INC AX must not run. */
    expected.ip += length;
    for (i = 0; i < 2; ++i) {
        Cpu initial = exchange_cpu, cpu;
        size_t budget = 0;
        uint8_t value;
        initial.flags = expected.flags = i ? 0xffff : 0;
        cpu = initial;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &initial);
        budget = 1;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
    }
}

static void register_exchanges(void)
{
    unsigned a, b, r;
    uint8_t *code = segment + COM_ENTRY;
    memcpy(segment + exchange_cpu.reg[SP] - 2, "[SP]", 4);
    for (a = 0; a < 8; ++a) {
        Cpu expected = exchange_cpu;
        code[0] = 0x90 + a;
        expected.reg[AX] = exchange_cpu.reg[a];
        expected.reg[a] = exchange_cpu.reg[AX];
        check_exchange(expected, 1);
        for (b = 0; b < 8; ++b) {
            /* AL..BL then AH..BH, independent of host byte order. */
            uint8_t bytes[] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
            uint8_t tmp = bytes[a];
            code[0] = 0x87;
            code[1] = 0xc0 | (a << 3) | b;
            expected = exchange_cpu;
            expected.reg[a] = exchange_cpu.reg[b];
            expected.reg[b] = exchange_cpu.reg[a];
            check_exchange(expected, 2);

            code[0] = 0x86;
            bytes[a] = bytes[b];
            bytes[b] = tmp;
            expected = exchange_cpu;
            for (r = 0; r < 4; ++r)
                expected.reg[r] = bytes[r] | (bytes[r + 4] << 8);
            check_exchange(expected, 2);
        }
    }
    assert(memcmp(segment + exchange_cpu.reg[SP] - 2, "[SP]", 4) == 0);
}

static void exchange_faults(void)
{
    static const struct { uint8_t length, bytes[4]; CpuStop stop; } forms[] = {
        {2, {0x86, 0x04}, CPU_BUDGET},         /* [SI] */
        {3, {0x86, 0x44, 1}, CPU_BUDGET},      /* [SI+disp8] */
        {4, {0x87, 0x84, 2, 0}, CPU_BUDGET},   /* [SI+2] at 0303h */
        {4, {0x87, 0x06, 0xff, 0xff}, CPU_MEMORY}
    };
    Cpu cpu, expected;
    for (size_t i = 0; i < sizeof forms / sizeof forms[0]; ++i) {
        cpu = expected = copy_cpu;
        memcpy(segment + 0x300, "[abcd]", 6);
        segment[0xffff] = '!';
        segment[0] = '?';
        GuestMemory memory = limited(com_map, COM_ENTRY + 1);
        uint8_t value = 0;
        size_t budget;
        memcpy(segment + COM_ENTRY, forms[i].bytes, forms[i].length);
        for (; memory.length < COM_ENTRY + forms[i].length; ++memory.length) {
            budget = 1;
            assert(cpu_run(&cpu, &memory, &budget, &value) == CPU_FETCH && !budget);
            check_cpu(&cpu, &copy_cpu);
            assert(!memcmp(segment + 0x300, "[abcd]", 6));
            assert(segment[0xffff] == '!' && segment[0] == '?');
        }
        budget = 1;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == forms[i].stop && !budget);
        if (forms[i].bytes[0] == 0x86) {
            unsigned index = forms[i].length - 1;
            expected.reg[AX] = "[abcd]"[index];
            expected.ip += forms[i].length;
            char data[] = "[abcd]";
            data[index] = 1;
            assert(!memcmp(segment + 0x300, data, 6));
        } else if (forms[i].stop == CPU_BUDGET) {
            expected.reg[AX] = 0x6463;
            expected.ip += 4;
            assert(!memcmp(segment + 0x300, "[ab\x01\x00]", 6));
        } else {
            assert(!memcmp(segment + 0x300, "[abcd]", 6));
        }
        check_cpu(&cpu, &expected);
        assert(segment[0xffff] == '!' && segment[0] == '?');
    }

    cpu = exchange_cpu;
    cpu.ip = 0xffff;
    segment[0xffff] = 0x86;
    segment[0] = 0xdf; /* BL and BH share BX */
    expected = cpu;
    expected.reg[BX] = 0x4488;
    expected.ip = 1;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
}

static void exchange_memory_modrm(unsigned bits)
{
    /* Four 32-byte windows. Expected offsets for no displacement (direct 11),
     * disp8 -3 and disp16 FFFCh, independent of the decoder. */
    static const uint8_t offsets[3][8] = {
        {23, 25, 27, 29, 15, 17, 11, 8},
        {20, 22, 24, 26, 12, 14, 9, 5},
        {19, 21, 23, 25, 11, 13, 8, 4}
    };
    const Cpu initial = {
        {0x1234, 0x5678, 0x9abc, 8, 0xfedc, 12, 15, 17}, 0x1000, 0x1002, 0x1004, 0x1006, 0, 0
    };
    uint8_t bytes[128], expected_bytes[sizeof bytes];
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    for (unsigned byte = 0; byte < 0xc0; ++byte) {
        unsigned mod = byte >> 6, reg = (byte >> 3) & 7, rm = byte & 7;
        int direct = mod == 0 && rm == 6;
        int ss = rm == 2 || rm == 3 || (rm == 6 && !direct);
        unsigned at = offsets[mod][rm], index = (ss ? 96 : 32) + at;
        for (unsigned set = 0; set <= 1; ++set) {
            Cpu cpu = initial;
            cpu.flags = set ? 0xffff : 0;
            Cpu expected = cpu;
            memset(bytes, 0xa5, sizeof bytes);
            bytes[0] = bits == 8 ? 0x86 : 0x87;
            bytes[1] = byte;
            bytes[2] = direct ? 11 : mod == 1 ? 0xfd : 0xfc;
            bytes[3] = mod == 2 ? 0xff : 0;
            memcpy(bytes + at, "Cc", 2);
            memcpy(bytes + 32 + at, "Dd", 2);
            memcpy(bytes + 64 + at, "Ee", 2);
            memcpy(bytes + 96 + at, "Ss", 2);
            memcpy(expected_bytes, bytes, sizeof bytes);
            if (bits == 8) {
                unsigned target = reg & 3u;
                unsigned shift = reg < 4 ? 0 : 8;
                uint16_t word = cpu.reg[target];
                expected_bytes[index] = (uint8_t)(word >> shift);
                expected.reg[target] = (word & ~(0xffu << shift)) | ((unsigned)bytes[index] << shift);
            } else {
                expected_bytes[index] = (uint8_t)cpu.reg[reg];
                expected_bytes[index + 1] = cpu.reg[reg] >> 8;
                expected.reg[reg] = ss ? 0x7353 : 0x6444;
            }
            expected.ip = direct ? 4 : 2 + mod;
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            assert(!memcmp(bytes, expected_bytes, sizeof bytes));
        }
    }
}

static void convert_byte_to_word(void)
{
    static const uint16_t inputs[] = {0xff00, 0xff7f, 0x0080, 0x00ff};
    static const uint16_t results[] = {0x0000, 0x007f, 0xff80, 0xffff};
    GuestMemory map = split_map();
    segment[0] = 0x98;
    for (unsigned i = 0; i < sizeof inputs / sizeof inputs[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.reg[AX] = inputs[i];
        cpu.flags = i & 1u ? 0xffffu : 0;
        Cpu expected = cpu;
        expected.reg[AX] = results[i];
        expected.ip++;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
    }
}

static void convert_word_to_doubleword(void)
{
    static const uint16_t inputs[] = {0x0000, 0x7fff, 0x8000, 0xffff};
    static const uint16_t high[] = {0, 0, 0xffff, 0xffff};
    GuestMemory map = split_map();
    segment[0] = 0x99;
    for (unsigned i = 0; i < sizeof inputs / sizeof inputs[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.reg[AX] = inputs[i];
        cpu.reg[DX] = 0x5aa5;
        cpu.flags = i & 1u ? 0x0ad7u : 0x0522u;
        Cpu expected = cpu;
        expected.reg[DX] = high[i];
        expected.ip++;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
    }
}

static void exchange_byte_memory(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x86\x05\x86\x66\x00", 5); /* AL,[DI] then AH,[BP] */
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 2;
    expected.reg[AX] = 0x1244;
    check_cpu(&cpu, &expected);
    check_windows("[4d]", "[Ee]", "[Ss]");
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0x5344;
    check_cpu(&cpu, &expected);
    check_windows("[4d]", "[Ee]", "[\x12s]");

    /* Replace the next opcode through an alias, then fetch it separately. */
    cpu = copy_cpu;
    cpu.reg[AX] = 0x55f9;
    cpu.reg[DI] = COM_ENTRY + 2;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x86\x05\xf4!", 4);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 0x55f4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x86\x05\xf9!", 4));
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip++;
    expected.flags |= CPU_FLAG_CF;
    check_cpu(&cpu, &expected);

    cpu = copy_cpu;
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    memcpy(wide + COM_ENTRY, "\x86\x3f", 2); /* BH aliases the original BX. */
    memcpy(wide + 0xfffe, "[a]", 3);
    assert(step(&cpu, limited(wide_map, 0xffff)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "[a]", 3));
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[BX] = 0x61ff;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "[\xff]", 3));
}

static void exchange_memory_retry(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu, expected = cpu;
    memcpy(segment, "\x87\x6e\x00", 3); /* XCHG [BP+0],BP */
    memcpy(segment + 0x3200, "[\xf1\x02]", 4);
    memcpy(segment + 0x31f0, "[xy]", 4); /* SS:02F1, addressed by the new BP */
    uint8_t value;
    for (map.length = 0x3201; map.length < 0x3203; ++map.length) {
        size_t budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[\xf1\x02]");
        assert(!memcmp(segment + 0x31f0, "[xy]", 4));
    }
    size_t budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 3;
    expected.reg[BP] = 0x2f1;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x01\x03]");
    assert(!memcmp(segment + 0x31f0, "[xy]", 4));
}

static void exchange_memory_wrap(void)
{
    Cpu cpu = copy_cpu;
    cpu.ip = 0xfffd;
    Cpu expected = cpu;
    memcpy(wide + 0xfffd, "\x87\x06\x01\x03", 4);
    wide[0] = 3; /* Neither continuation can complete disp16 at FFFFh. */
    memcpy(wide + 0x300, "[Dd]", 4);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_FETCH && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0x300, "[Dd]", 4));

    /* IP wraps between bytes of XCHG [SI],AX. The data word cannot wrap. */
    cpu.ip = cpu.reg[SI] = 0xffff;
    cpu.reg[AX] = 0xabcd;
    expected = cpu;
    memcpy(wide + 0xfffd, "[\x45\x87]", 4);
    wide[0] = 0x04;
    budget = 2;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\x45\x87]", 4) && wide[0] == 0x04);
    cpu.reg[SI] = 0xfffe;
    expected = cpu;
    assert(cpu_run(&cpu, &wide_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 1;
    expected.reg[AX] = 0x8745;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xcd\xab]", 4) && wide[0] == 0x04);
}

static void exchange_memory_budget(void)
{
    /* XCHG [BX+SI],SP twice. The sum wraps to 0091h; neither SP is usable. */
    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xff90;
    cpu.reg[SI] = 0x101;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\x87\x20\x87\x20", 4);
    memcpy(segment + 0x90, "[\x34\xde]", 4);
    GuestMemory map = limited(com_map, 0);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    map.length = COM_ENTRY;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x90, "[\x34\xde]", 4));
    map.length += 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.reg[SP] = 0xde34;
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x90, "[\xfe\xff]", 4));
    map.length += 2;
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    expected.reg[SP] = copy_cpu.reg[SP];
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x90, "[\x34\xde]", 4));
}

static void exchange_memory_alias(void)
{
    /* DS:0004 aliases CS:0104. Exchange two traps for INT 21h. */
    for (size_t units = 1; units <= 2; ++units) {
        Cpu cpu = copy_cpu;
        cpu.ds = 0x1010;
        cpu.reg[AX] = 0x21cd;
        Cpu expected = cpu;
        memcpy(segment + COM_ENTRY, "\x87\x06\x04\x00\xf4\xf4]", 7);
        size_t budget = units;
        uint8_t value;
        CpuStop stop = cpu_run(&cpu, &com_map, &budget, &value);
        assert(!budget);
        if (units == 1)
            assert(stop == CPU_BUDGET);
        else
            assert(stop == CPU_INT && value == 0x21);
        expected.ip += units == 1 ? 4 : 6;
        expected.reg[AX] = 0xf4f4;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + COM_ENTRY, "\x87\x06\x04\x00\xcd\x21]", 7));
    }
}

static void check_adc(Cpu initial, unsigned dest, unsigned length,
                      uint16_t result, uint16_t flags)
{
    Cpu cpu = initial, expected = initial;
    size_t budget = 0;
    uint8_t value;
    segment[COM_ENTRY + length] = 0x40; /* INC AX must not run. */
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &initial);
    budget = 1;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += length;
    expected.reg[dest] = result;
    expected.flags = (initial.flags & ~0x08d5u) | flags;
    check_cpu(&cpu, &expected);
}

static void adc_byte_sources(void)
{
    static const struct {
        uint8_t modrm, reg;
        uint16_t before, carry, after, flags;
    } cases[] = {
        {0xfb, BX, 0x7f00, 1, 0x8000, 0x890}, /* BH,BL */
        {0xfb, BX, 0xff00, 1, 0x0000, 0x055},
        {0xdc, BX, 0x8001, 0, 0x8002, 0},     /* BL,AH with AX=0134h */
        {0xc4, AX, 0x0180, 1, 0x0182, 0x084}, /* AL,AH */
        {0xe0, AX, 0x0f80, 1, 0x9080, 0x094}, /* AH,AL */
        {0xed, CX, 0x8042, 0, 0x0042, 0x845}, /* CH,CH */
        {0xd2, DX, 0x5aff, 1, 0x5aff, 0x095}  /* DL,DL */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu;
        cpu.reg[AX] = 0x0134;
        cpu.reg[cases[i].reg] = cases[i].before;
        cpu.flags = 0xfffe | cases[i].carry;
        segment[COM_ENTRY] = 0x12;
        segment[COM_ENTRY + 1] = cases[i].modrm;
        check_adc(cpu, cases[i].reg, 2, cases[i].after, cases[i].flags);
    }

    static const struct {
        uint8_t code[4], length;
        uint16_t bx, flags;
    } memory[] = {
        {{0x12, 0x1f}, 2, 0x0346, 0},          /* BL,[BX] uses the old BX */
        {{0x12, 0x7e, 0}, 3, 0x5701, 0},       /* BH,[BP+0] through SS */
        {{0x12, 0x3e, 1, 3}, 4, 0x4801, CPU_FLAG_PF}
    };
    for (size_t i = 0; i < sizeof memory / sizeof memory[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, memory[i].code, memory[i].length);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += memory[i].length;
        expected.reg[BX] = memory[i].bx;
        expected.flags = (expected.flags & ~0x08d5u) | memory[i].flags;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void adc_word_destination(void)
{
    static const struct {
        uint16_t dest, source, carry, result, flags;
    } cases[] = {
        {0, 0, 0, 0, 0x044},       /* 11 16 A8 13 */
        {0, 0, 1, 1, 0},
        {0x000f, 0, 1, 0x0010, 0x010},
        {0x7fff, 0, 1, 0x8000, 0x894},
        {0x8000, 0x8000, 0, 0, 0x845},
        {0xffff, 0, 1, 0, 0x055},
        {0x8000, 0xffff, 1, 0x8000, 0x095}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[DX] = cases[i].source;
        cpu.flags = 0xfffe | cases[i].carry;
        Cpu expected = cpu;
        memcpy(segment, "\x11\x16\xa8\x13", 4);
        memcpy(segment + 0x22a7, "[..]", 4);
        assert(guest_write16(&map, cpu.ds, 0x13a8, cases[i].dest));
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.flags = 0xf72a | cases[i].flags;
        check_cpu(&cpu, &expected);
        uint16_t result;
        assert(guest_read16(&map, cpu.ds, 0x13a8, &result) && result == cases[i].result);
        assert(segment[0x22a7] == '[' && segment[0x22aa] == ']');
        assert(!memcmp(segment, "\x11\x16\xa8\x13", 4));
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    /* The source also supplies the effective address. BP defaults to SS. */
    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[bp ? BP : BX] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x11\x6e\x00" : "\x11\x1f", bp ? 3 : 2);
        memcpy(segment + (bp ? 0x3201 : 0x1201), "\x02\x01", 2);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 3 : 2;
        expected.flags = 0x0202;
        check_cpu(&cpu, &expected);
        check_windows(bp ? "[Dd]" : "[\x04\x04]", "[Ee]", bp ? "[\x04\x04]" : "[Ss]");
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    cpu.reg[DX] = 0;
    cpu.flags = 0x0203;
    Cpu expected = cpu;
    memcpy(wide + COM_ENTRY, "\x11\x17\x11\x17", 4);
    memcpy(wide + 0xfffd, "[\xff\xff]", 4);
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE - 1)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xff]", 4));
    assert(step(&cpu, limited(wide_map, SEGMENT_SIZE)) == CPU_BUDGET);
    expected.ip += 2;
    expected.flags = 0x0257;
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\0\0]", 4));
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\0\0]", 4));

    cpu = copy_cpu;
    cpu.ds = 0xffff;
    cpu.reg[BX] = 5;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x11\x17", 2);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DOS_DATA)
           == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, "\x11\x17", 2));
}

static void adc_registers(void)
{
    uint8_t *code = segment + COM_ENTRY;
    unsigned dest, src, cf;
    memcpy(segment + 0x7ffe, "[SP]", 4);
    for (cf = 0; cf <= 1; ++cf) {
        for (dest = 0; dest < 8; ++dest) {
            Cpu cpu = exchange_cpu;
            cpu.flags = cf ? 0xffff : 0;
            cpu.reg[dest] = 0x8000;
            code[0] = 0x83;
            code[1] = 0xd0 | dest;
            code[2] = 0xff; /* -1 */
            check_adc(cpu, dest, 3, cf ? 0x8000 : 0x7fff, cf ? 0x095 : 0x805);
            for (src = 0; src < 8; ++src) {
                code[0] = 0x11;
                code[1] = 0xc0 | (src << 3) | dest;
                if (src == dest) {
                    check_adc(cpu, dest, 2, cf, cf ? 0x801 : 0x845);
                } else {
                    Cpu pair = cpu;
                    pair.reg[src] = 0x8001;
                    check_adc(pair, dest, 2, 1 + cf, 0x801);
                }
            }
        }
    }
    assert(memcmp(segment + 0x7ffe, "[SP]", 4) == 0);
}

static void adc_edges(void)
{
    /* ADC AX,BX or ADC AX,byte imm. Expected flags are CF/PF/AF/ZF/SF/OF. */
    static const struct { uint8_t op; uint16_t ax, source, cf, result, flags; } cases[] = {
        {0x11, 0x0000, 0x0000, 0, 0x0000, 0x044},
        {0x11, 0x0000, 0x0000, 1, 0x0001, 0x000},
        {0x11, 0x000f, 0x0000, 1, 0x0010, 0x010},
        {0x11, 0x0000, 0x7fff, 1, 0x8000, 0x894},
        {0x11, 0x0000, 0xffff, 1, 0x0000, 0x055},
        {0x11, 0x8000, 0xffff, 0, 0x7fff, 0x805},
        {0x83, 0x7fff, 0x00,   1, 0x8000, 0x894},
        {0x83, 0x00ff, 0x01,   0, 0x0100, 0x014},
        {0x83, 0xff80, 0x7f,   1, 0x0000, 0x055},
        {0x83, 0x0080, 0x80,   0, 0x0000, 0x045},
        {0x83, 0x0000, 0xff,   1, 0x0000, 0x055}
    };
    size_t i;
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu;
        int imm = cases[i].op == 0x83;
        cpu.reg[AX] = cases[i].ax;
        cpu.flags = 0x0ed6 | cases[i].cf;
        segment[COM_ENTRY] = cases[i].op;
        segment[COM_ENTRY + 1] = imm ? 0xd0 : 0xd8;
        if (imm)
            segment[COM_ENTRY + 2] = cases[i].source;
        else
            cpu.reg[BX] = cases[i].source;
        check_adc(cpu, AX, 2 + imm, cases[i].result, cases[i].flags);
    }
}

static void flag_effect(uint8_t op, uint16_t flag, int set)
{
    static const uint16_t flags[] = {0, 1, 0xfffe, 0xffff, 0x0202, 0x0440, 0x0801, 0xa5a4};
    uint8_t code[] = {'[', op, ']'};
    GuestMemory map = {.bytes = code + 1, 2, 0x10100, 1}; /* Only CS:0100 is mapped. */
    for (size_t i = 0; i < sizeof flags / sizeof flags[0]; ++i) {
        Cpu cpu = split_cpu, expected;
        cpu.flags = flags[i];
        expected = cpu;
        ++expected.ip;
        if (set)
            expected.flags |= flag;
        else
            expected.flags &= ~flag;
        assert(step(&cpu, map) == CPU_BUDGET);
        check_cpu(&cpu, &expected);
        assert(code[0] == '[' && code[1] == op && code[2] == ']');
    }
}

static void pop_flags(void)
{
    GuestMemory map = split_map();
    segment[0] = 0x9d;
    for (unsigned image = 0; image <= 0xffff; ++image) {
        Cpu cpu = split_cpu;
        cpu.reg[SP] = 0x301;
        cpu.flags = (uint16_t)~image;
        Cpu expected = cpu;
        segment[0x3201] = (uint8_t)image;
        segment[0x3202] = (uint8_t)(image >> 8);
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.flags = (image & 0x0fd5u) | 2u;
        expected.reg[SP] += 2;
        ++expected.ip;
        check_cpu(&cpu, &expected);
        assert(segment[0x3201] == (uint8_t)image && segment[0x3202] == (image >> 8));
    }

    Cpu cpu = split_cpu;
    cpu.reg[SP] = 0x301;
    Cpu expected = cpu;
    map.length = 0x3202; /* low byte only */
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 2;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && budget == 1);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3200, "[\xff\xff]", 4));

    /* SP wraps after a complete word. The high byte at FFFF cannot wrap. */
    cpu = copy_cpu;
    cpu.reg[SP] = 0xfffe;
    expected = cpu;
    wide[COM_ENTRY] = 0x9d;
    memcpy(wide + 0xfffe, "\x01\xf0!", 3);
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected.reg[SP] = 0;
    expected.flags = 3;
    ++expected.ip;
    check_cpu(&cpu, &expected);
    cpu.reg[SP] = expected.reg[SP] = 0xffff;
    wide[cpu.ip] = 0x9d;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffe, "\x01\xf0!", 3));

    /* SS:SP aliases the opcode itself. No write or next-byte fetch. */
    uint8_t alias[] = {0x9d, 0xff};
    GuestMemory code = {.bytes = alias, sizeof alias, 0x10100, sizeof alias};
    cpu = copy_cpu;
    cpu.ss = 0x1001;
    cpu.reg[SP] = 0xf0;
    expected = cpu;
    assert(step(&cpu, code) == CPU_BUDGET);
    expected.reg[SP] += 2;
    expected.flags = 0x0f97;
    ++expected.ip;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, code) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(alias[0] == 0x9d && alias[1] == 0xff);
}

static void load_flags_into_ah(void)
{
    uint8_t code[] = {0x9f, 0xf4};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    uint8_t value;
    /* Vary all five status bits independently, with both stale AH extremes. */
    for (unsigned high = 0; high < 2; ++high) {
        for (unsigned low = 0; low < 256; ++low) {
            Cpu cpu = split_cpu;
            cpu.flags = (high ? 0xff00 : 0) | low;
            cpu.reg[AX] = high ? 0xff0b : 0x00a5;
            Cpu expected = cpu;
            size_t budget = 0;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            uint8_t ah = 2 | (low & (CPU_FLAG_SF | CPU_FLAG_ZF | CPU_FLAG_AF |
                                     CPU_FLAG_PF | CPU_FLAG_CF));
            expected.reg[AX] = (expected.reg[AX] & 0xffu) | ((uint16_t)ah << 8);
            ++expected.ip;
            check_cpu(&cpu, &expected);
            assert(code[0] == 0x9f && code[1] == 0xf4);
        }
    }

    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.flags = 0x0202;
    cpu.reg[AX] = 0x000b;
    Cpu expected = cpu;
    segment[0xffff] = 0x9f;
    segment[0] = 0xf4;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 0;
    expected.reg[AX] = 0x020b;
    check_cpu(&cpu, &expected);
    size_t budget = 1;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_UNSUPPORTED && !budget);
    assert(value == 0xf4 && segment[0xffff] == 0x9f && segment[0] == 0xf4);
    check_cpu(&cpu, &expected);
}

static void store_ah_into_flags(void)
{
    uint8_t code[] = {0x9e, 0x9f};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, 1};
    uint8_t value;
    for (unsigned high = 0; high < 2; ++high) {
        for (unsigned ah = 0; ah < 256; ++ah) {
            Cpu cpu = split_cpu;
            cpu.flags = high ? 0xffff : 0;
            cpu.reg[AX] = (ah << 8) | (high ? 0x5a : 0xa5);
            Cpu expected = cpu;
            size_t budget = 0;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.flags = (high ? 0xff2au : 0) | (ah & 0xd5u);
            ++expected.ip;
            check_cpu(&cpu, &expected);
            assert(code[0] == 0x9e && code[1] == 0x9f);
        }
    }

    /* Save carry and zero, then produce signed overflow before restoring AH. */
    static const uint8_t roundtrip[] = {
        0x9f, 0x04, 1, 0x9e, 0x72, 1, 0xf4, 0x74, 1, 0xf4, 0x70, 1, 0xf4
    };
    memcpy(segment + COM_ENTRY, roundtrip, sizeof roundtrip);
    Cpu cpu = copy_cpu;
    cpu.flags = 0x0647;
    cpu.reg[AX] = 0xff7f;
    Cpu expected = cpu;
    size_t budget = 6;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.reg[AX] = 0x4780;
    expected.flags = 0x0e47;
    expected.ip += sizeof roundtrip;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + COM_ENTRY, roundtrip, sizeof roundtrip));
}

static void flag_transfer_prefixes(uint8_t op)
{
    uint8_t code[] = {0, op};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    uint8_t value;
    Cpu cpu;
    size_t budget;
    static const uint8_t prefixes[] = {0x26, 0x2e, 0x36, 0x3e, 0xf0, 0xf2, 0xf3};
    for (size_t i = 0; i < sizeof prefixes; ++i) {
        code[0] = prefixes[i];
        cpu = split_cpu;
        budget = 2;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && budget == 1);
        assert(value == prefixes[i] && code[0] == prefixes[i] && code[1] == op);
        check_cpu(&cpu, &split_cpu);
    }
}

static void flag_bounds(uint8_t op, uint16_t before, uint16_t after)
{
    uint8_t code[] = {op, 0xf4};
    GuestMemory map = {.bytes = code, sizeof code, 0x10101, 0};
    Cpu cpu = split_cpu, expected;
    size_t budget = 0;
    uint8_t value;
    cpu.flags = before;
    expected = cpu;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && !budget);
    check_cpu(&cpu, &expected);
    map.length = 1; /* Valid, but CS:0100 is below the mapping. */
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);

    map.base = 0x10100;
    Cpu initial = cpu;
    expected.ip = 0x101;
    expected.flags = after;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    cpu = initial;
    budget = 2; /* HLT is in the backing, not the map. */
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);

    map.length = 2; /* Retry the missing fetch with HLT now mapped. */
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED && !budget);
    assert(value == 0xf4);
    check_cpu(&cpu, &expected);

    map.base = 0x1ffff;
    map.length = 1;
    cpu = initial;
    cpu.ip = 0xffff;
    expected.ip = 0;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(code[0] == op && code[1] == 0xf4);
}

static void stc_consumers(void)
{
    /* STC; JC over HLT; INT 21h */
    uint8_t code[] = {0xf9, 0x72, 1, 0xf4, 0xcd, 0x21};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    Cpu initial = split_cpu;
    initial.flags = 0x0202;
    Cpu cpu = initial, expected = initial;
    size_t budget = 3;
    uint8_t value;
    expected.flags = 0x0203;
    expected.ip = 0x106;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT);
    assert(!budget && value == 0x21);
    check_cpu(&cpu, &expected);

    /* An unmapped taken target faults at JC, not STC. */
    map.length = 3;
    cpu = initial;
    budget = 3;
    expected.ip = 0x101;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);

    /* STC; STC; JNC to an unmapped target must fall through. */
    memcpy(code, "\xf9\xf9\x73\x01", 4);
    map.length = 4;
    cpu = initial;
    budget = 3;
    expected.ip = 0x104;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
}

static void interrupt_flags(void)
{
    /* CLI; INT 21h; STI; INT 1Ah. Only the code is mapped. */
    uint8_t code[] = {0xfa, 0xcd, 0x21, 0xfb, 0xcd, 0x1a};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    Cpu cpu = split_cpu, expected = cpu;
    size_t budget = 3;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT);
    assert(value == 0x21 && budget == 1);
    expected.flags &= ~CPU_FLAG_IF;
    expected.ip = 0x103;
    check_cpu(&cpu, &expected);

    Cpu before_sti = cpu;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.flags |= CPU_FLAG_IF;
    expected.ip = 0x104;
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT);
    assert(value == 0x1a && !budget);
    expected.ip = 0x106;
    check_cpu(&cpu, &expected);

    budget = 2; /* Same result without stopping between STI and INT. */
    assert(cpu_run(&before_sti, &map, &budget, &value) == CPU_INT);
    assert(value == 0x1a && !budget);
    check_cpu(&before_sti, &expected);
    assert(!memcmp(code, "\xfa\xcd\x21\xfb\xcd\x1a", sizeof code));
}

static void direction_and_interrupt_flags(void)
{
    /* STD; CLI; CLI; STI; STI; CLI; CLD; STI */
    uint8_t code[] = {0xfd, 0xfa, 0xfa, 0xfb, 0xfb, 0xfa, 0xfc, 0xfb};
    static const uint16_t flags[] = {
        0x0603, 0x0403, 0x0403, 0x0603, 0x0603, 0x0403, 0x0003, 0x0203
    };
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    Cpu cpu = split_cpu;
    cpu.flags = 0x0203;
    Cpu expected = cpu;
    for (size_t i = 0; i < sizeof code; ++i) {
        assert(step(&cpu, map) == CPU_BUDGET);
        ++expected.ip;
        expected.flags = flags[i];
        check_cpu(&cpu, &expected);
    }
    assert(!memcmp(code, "\xfd\xfa\xfa\xfb\xfb\xfa\xfc\xfb", sizeof code));
}

static void carry_operations(uint8_t op)
{
    uint8_t code[] = {op, op};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    static const uint16_t flags[] = {0, 1, 0xffff, 0xfffe, 0x5a5a, 0xa5a5};
    for (size_t i = 0; i < sizeof flags / sizeof flags[0]; ++i) {
        Cpu cpu = split_cpu;
        cpu.flags = flags[i];
        Cpu expected = cpu;
        for (unsigned n = 0; n < 2; ++n) {
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip++;
            if (op == 0xf8)
                expected.flags &= ~CPU_FLAG_CF;
            else
                expected.flags ^= CPU_FLAG_CF;
            check_cpu(&cpu, &expected);
        }
        assert(code[0] == op && code[1] == op);
    }
}

static void unsupported_flags(uint8_t follower)
{
    /* Prefixes before CMC, CLC, STC, CLI or STI. */
    static const uint8_t ops[] = {0x26, 0x2e, 0x36, 0x3e, 0xf0, 0xf2, 0xf3};
    GuestMemory map = limited(split_map(), 2);
    for (size_t i = 0; i < sizeof ops; ++i) {
        Cpu cpu = split_cpu;
        size_t budget = 2;
        uint8_t value = 0;
        if (follower == 0xfb)
            cpu.flags &= ~CPU_FLAG_IF;
        Cpu expected = cpu;
        segment[0] = ops[i];
        segment[1] = follower;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_UNSUPPORTED);
        assert(budget == 1 && value == ops[i]);
        check_cpu(&cpu, &expected);
        assert(segment[0] == ops[i] && segment[1] == follower);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void adc_chain(void)
{
    Cpu cpu = copy_cpu, expected;
    size_t budget = 5;
    uint8_t value;
    /* ADC AX,AX sets carry; odd LODSW preserves it for the next doubling. */
    memcpy(segment + COM_ENTRY, "\x11\xc0\xad\x11\xc0\x11\xc9\x83\xd1\x01\x40", 11);
    memcpy(segment + 0x300, "[\x00\x80]", 4);
    cpu.flags = 0x202;
    cpu.reg[AX] = cpu.reg[CX] = 0x8000;
    expected = cpu;
    expected.ip += 10;
    expected.reg[AX] = 1;
    expected.reg[CX] = 3;
    expected.reg[SI] += 2;
    expected.flags = 0x206;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(memcmp(segment + 0x300, "[\x00\x80]", 4) == 0);

    /* Only fetch wraps: the immediate follows the ModR/M at FFFFh. */
    cpu.ip = 0xfffe;
    memcpy(segment + 0xfffe, "\x83\xd1", 2);
    segment[0] = 1;
    expected.ip = 1;
    expected.reg[CX] = 4;
    expected.flags = 0x202;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
}

static void adc_immediate_byte(void)
{
    static const struct {
        uint8_t left, immediate, carry, result;
        uint16_t flags;
    } cases[] = {
        {0, 0, 0, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {0, 0, 1, 1, 0},
        {0xff, 0, 1, 0, CPU_FLAG_CF | CPU_FLAG_AF | CPU_FLAG_PF | CPU_FLAG_ZF},
        {0x7f, 0, 1, 0x80, CPU_FLAG_OF | CPU_FLAG_AF | CPU_FLAG_SF},
        {0x80, 0xff, 1, 0x80, CPU_FLAG_CF | CPU_FLAG_AF | CPU_FLAG_SF},
        {0x80, 0x80, 0, 0, CPU_FLAG_CF | CPU_FLAG_OF | CPU_FLAG_ZF | CPU_FLAG_PF}
    };
    for (unsigned rm = 0; rm < 8; ++rm) {
        for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            Cpu cpu = copy_cpu;
            unsigned dest = rm & 3u;
            segment[COM_ENTRY] = 0x80;
            segment[COM_ENTRY + 1] = (uint8_t)(0xd0 + rm); /* 80 D4 00 for AH */
            segment[COM_ENTRY + 2] = cases[i].immediate;
            cpu.reg[dest] = rm < 4 ? 0x5a00u | cases[i].left :
                            ((unsigned)cases[i].left << 8) | 0x5au;
            cpu.flags = (cpu.flags & ~CPU_FLAG_CF) | cases[i].carry;
            uint16_t result = rm < 4 ? 0x5a00u | cases[i].result :
                              ((unsigned)cases[i].result << 8) | 0x5au;
            check_adc(cpu, dest, 3, result, cases[i].flags);
        }
    }

    /* Odd offsets, distinct segments. A missing byte must preserve flags and IP. */
    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x80\x56\x00\x00" : "\x80\x17\xff", bp ? 4 : 3);
        size_t index = bp ? 0x3201 : 0x1201;
        segment[index] = bp ? 0x7f : 0;
        map.length = index;
        assert(step(&cpu, map) == CPU_MEMORY);
        check_cpu(&cpu, &expected);
        check_windows(bp ? "[Dd]" : "[\0d]", "[Ee]", bp ? "[\x7f" "s]" : "[Ss]");
        ++map.length;
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 4 : 3;
        expected.flags = 0x0202 | CPU_FLAG_AF |
            (bp ? CPU_FLAG_OF | CPU_FLAG_SF : CPU_FLAG_CF | CPU_FLAG_ZF | CPU_FLAG_PF);
        check_cpu(&cpu, &expected);
        check_windows(bp ? "[Dd]" : "[\0d]", "[Ee]", bp ? "[\x80" "s]" : "[Ss]");
    }
}

static void adc_faults(void)
{
    /* Truncation must fault before touching any effective address. */
    static const struct { uint8_t length, bytes[5]; } forms[] = {
        {3, {0x80, 0xd4, 0}}, {4, {0x80, 0x56, 0, 1}}, {5, {0x80, 0x16, 1, 3, 1}},
        {2, {0x11, 0xc0}}, {3, {0x83, 0xd1, 1}},
        {2, {0x11, 0x04}}, {3, {0x83, 0x14, 1}}, /* [SI] */
        {3, {0x11, 0x44, 1}}, {5, {0x83, 0x94, 2, 0, 1}},
        {4, {0x11, 0x06, 0xff, 0xff}}, {5, {0x83, 0x16, 0xff, 0xff, 1}}
    };
    static const uint8_t unsupported[][4] = {
        {0x10, 0x04}, {0x10, 0x16, 1, 3}, {0x26, 0x11, 0x07}, {0x36, 0x11, 0x07},
        {0x36, 0x12, 0x04}, {0x26, 0x12, 0x04}, {0x2e, 0x12, 0x04}, {0x3e, 0x12, 0x04}, {0x14, 1}, {0x15, 1, 0},
        {0x80, 0xd8, 1}, {0x81, 0xd0, 1, 0}, {0x81, 0xd8, 1, 0}, /* SBB */
        {0xf0, 0x11, 0xc0}, {0x26, 0x83, 0xd1, 1}, {0xf3, 0x11, 0xc0}
    };
    Cpu cpu = copy_cpu;
    size_t i, budget;
    uint8_t value;
    memcpy(segment + 0x300, "[abcd]", 6);
    segment[0xffff] = '!';
    segment[0] = '?';
    for (i = 0; i < sizeof forms / sizeof forms[0]; ++i) {
        GuestMemory memory = limited(com_map, COM_ENTRY);
        memcpy(segment + COM_ENTRY, forms[i].bytes, forms[i].length);
        for (; memory.length < COM_ENTRY + forms[i].length; ++memory.length) {
            budget = 2;
            assert(cpu_run(&cpu, &memory, &budget, &value) == CPU_FETCH);
            assert(budget == (memory.length == COM_ENTRY ? 2u : 1u));
            check_cpu(&cpu, &copy_cpu);
        }
        if (forms[i].bytes[2] == 0xff && forms[i].bytes[3] == 0xff) {
            budget = 2;
            assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_MEMORY && budget == 1);
            check_cpu(&cpu, &copy_cpu);
        }
    }
    for (i = 0; i < sizeof unsupported / sizeof unsupported[0]; ++i) {
        memcpy(segment + COM_ENTRY, unsupported[i], sizeof unsupported[i]);
        value = 0;
        budget = 2;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_UNSUPPORTED);
        assert(budget == 1 && value == unsupported[i][0]);
        check_cpu(&cpu, &copy_cpu);
    }
    assert(memcmp(segment + 0x300, "[abcd]", 6) == 0);
    assert(segment[0xffff] == '!' && segment[0] == '?');
}

static void not_registers(void)
{
    static const Cpu initial = {
        {0x0000, 0xffff, 0x8000, 0x7fff, 0x1234, 0x00ff, 0xa55a, 0x0101},
        0x1000, 0x2000, 0x3000, 0x4000, COM_ENTRY, 0
    };
    static const uint16_t result[] = {
        0xffff, 0x0000, 0x7fff, 0x8000, 0xedcb, 0xff00, 0x5aa5, 0xfefe
    };
    uint8_t *code = segment + COM_ENTRY;
    unsigned dest, set;
    memcpy(segment + 0x1232, "[SP]", 4);
    memcpy(segment + 0xedc9, "[sp]", 4);
    for (dest = 0; dest < 8; ++dest) {
        Cpu cpu = initial, expected = initial;
        cpu.flags = expected.flags = 0xa55a;
        code[0] = 0xf6;
        code[1] = 0xd0 + dest;
        expected.reg[dest % 4] ^= dest < 4 ? 0xff : 0xff00;
        expected.ip += 2;
        assert(step(&cpu, com_map) == CPU_BUDGET);
        check_cpu(&cpu, &expected);
    }
    code[0] = code[2] = 0xf7;
    for (dest = 0; dest < 8; ++dest) {
        code[1] = code[3] = 0xd0 + dest;
        for (set = 0; set <= 1; ++set) {
            Cpu cpu = initial, expected = initial;
            size_t budget = 0;
            uint8_t value;
            cpu.flags = expected.flags = set ? 0xffff : 0;
            assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            budget = 1;
            assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
            expected.reg[dest] = result[dest];
            expected.ip += 2;
            check_cpu(&cpu, &expected);
            assert(step(&cpu, com_map) == CPU_BUDGET);
            expected.reg[dest] = initial.reg[dest];
            expected.ip += 2;
            check_cpu(&cpu, &expected);
            assert(memcmp(segment + 0x1232, "[SP]", 4) == 0);
            assert(memcmp(segment + 0xedc9, "[sp]", 4) == 0);
        }
    }
}

static void not_wrap(void)
{
    Cpu cpu = copy_cpu, expected;
    cpu.ip = 0xffff;
    cpu.flags = 0x0203; /* CF set, SF clear despite the negative result */
    segment[0xffff] = 0xf7;
    memcpy(segment, "\xd0\x72\x01\x40", 4); /* NOT AX; JC over INC AX */
    expected = cpu;
    expected.reg[AX] = 0xfffe;
    expected.ip = 1;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    expected.ip = 4;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
}

static void neg_registers(void)
{
    static const struct { uint16_t input, result, flags; } cases[] = {
        {0x0000, 0x0000, 0x044},
        {0x0001, 0xffff, 0x095},
        {0x0002, 0xfffe, 0x091},
        {0x000f, 0xfff1, 0x091},
        {0x0010, 0xfff0, 0x085},
        {0x7fff, 0x8001, 0x091},
        {0x8000, 0x8000, 0x885}, /* signed overflow */
        {0x8001, 0x7fff, 0x015},
        {0xff00, 0x0100, 0x005}, /* even low byte parity, nonzero word */
        {0xffff, 0x0001, 0x011}
    };
    /* Only CS:0100..0101 is mapped, even when negating SP. */
    uint8_t code[2] = {0xf7, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = 0xd8 + dest;
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            for (unsigned set = 0; set <= 1; ++set) {
                Cpu cpu = split_cpu, expected;
                size_t budget = 1;
                uint8_t value;
                cpu.reg[dest] = cases[i].input;
                cpu.flags = set ? 0xffff : 0;
                expected = cpu;
                expected.reg[dest] = cases[i].result;
                expected.flags = (cpu.flags & ~0x08d5u) | cases[i].flags;
                expected.ip += 2;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xf7 && code[1] == 0xd8 + dest);
            }
        }
    }
}

static void neg_wrap(void)
{
    Cpu cpu = split_cpu, expected;
    GuestMemory short_map = limited(com_map, 0xffff);
    size_t budget = 0;
    uint8_t value;
    cpu.ip = 0xffff;
    cpu.reg[CX] = 0x8000;
    cpu.flags = 0x0602;
    expected = cpu;
    segment[0xffff] = 0xf7;
    memcpy(segment, "\xd9\x70\x01\x40", 4); /* NEG CX; JO over INC AX */
    assert(cpu_run(&cpu, &short_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &short_map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 1;
    expected.flags = 0x0e87;
    check_cpu(&cpu, &expected);
    expected.ip = 4;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xf7 && !memcmp(segment, "\xd9\x70\x01\x40", 4));
}

/* Independent oracle: move one bit at a time, then count low-byte ones. */
static void expect_shift(Cpu *cpu, unsigned dest, unsigned field, unsigned count)
{
    uint16_t word = cpu->reg[dest];
    unsigned carry = 0, ones = 0;
    unsigned fill = field == 7 ? word & 0x8000u : 0;
    cpu->ip += 2;
    if (!count)
        return;
    for (unsigned i = 0; i < count; ++i) {
        carry = field == 4 ? word / 0x8000u : word & 1u;
        word = field == 4 ? (uint16_t)(word * 2u) : (word / 2u) | fill;
    }
    for (unsigned byte = word & 0xffu; byte; byte /= 2)
        ones += byte & 1u;
    cpu->flags &= ~0x08d5u;
    if (carry) cpu->flags |= CPU_FLAG_CF;
    if (!(ones & 1u)) cpu->flags |= CPU_FLAG_PF;
    if (!word) cpu->flags |= CPU_FLAG_ZF;
    if (word & 0x8000) cpu->flags |= CPU_FLAG_SF;
    if (count == 1 && ((cpu->reg[dest] ^ word) & 0x8000))
        cpu->flags |= CPU_FLAG_OF;
    cpu->reg[dest] = word;
}

static void sar_word_one(void)
{
    static const struct {
        uint16_t input, result, status;
    } cases[] = {
        {0x8800, 0xc400, CPU_FLAG_SF | CPU_FLAG_PF},
        {0x8001, 0xc000, CPU_FLAG_CF | CPU_FLAG_SF | CPU_FLAG_PF},
        {0xffff, 0xffff, CPU_FLAG_CF | CPU_FLAG_SF | CPU_FLAG_PF},
        {0x8002, 0xc001, CPU_FLAG_SF},
        {0x7fff, 0x3fff, CPU_FLAG_CF | CPU_FLAG_PF},
        {2, 1, 0},
        {1, 0, CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_ZF},
        {0, 0, CPU_FLAG_PF | CPU_FLAG_ZF}
    };
    uint8_t code[] = {0xd1, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = 0xf8 + dest;
        for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            for (unsigned carry = 0; carry < 2; ++carry) {
                Cpu cpu = split_cpu;
                cpu.flags = carry ? 0xffff : 0x0246;
                cpu.reg[CX] = carry ? 0x1200 : 0x34ff;
                cpu.reg[dest] = cases[i].input;
                Cpu expected = cpu;
                expected.ip += 2;
                expected.reg[dest] = cases[i].result;
                expected.flags = (cpu.flags & ~0x08d5u) | cases[i].status;
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xd1 && code[1] == 0xf8 + dest);
            }
        }
    }

    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[DI] = 0x8800;
    cpu.reg[CX] = 0;
    cpu.flags = 0x0246;
    segment[0xffff] = 0xd1;
    segment[0] = 0xff;
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    assert(step(&cpu, last) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[DI] = 0xc400;
    expected.flags = 0x0286;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xd1 && segment[0] == 0xff);
}

static void sar_word_count(void)
{
    /* The destination can contain the count itself, including its sign. */
    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[CX] = 0x8020;
    cpu.flags = 0xffff;
    Cpu expected = cpu;
    segment[0xffff] = 0xd3;
    segment[0] = 0xf9;
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    uint8_t value;
    size_t budget = 0;
    assert(cpu_run(&cpu, &last, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 2;
    assert(cpu_run(&cpu, &last, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 1;
    expected.reg[CX] = 0xffff;
    expected.flags = 0xf7af;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xd3 && segment[0] == 0xf9);

    static const struct {
        uint16_t source, count, result, flags;
    } cases[] = {
        {0x8001, 0x1200, 0x8001, 0xffff},
        {0xfffd, 1, 0xfffe, 0xf72b | CPU_FLAG_SF},
        {0x8000, 15, 0xffff, 0xf7ae},
        {0x8000, 16, 0xffff, 0xf7af},
        {0x7fff, 15, 0, 0xf76f},
        {0x7fff, 16, 0, 0xf76e},
        {0x8000, 17, 0xffff, 0xf7af},
        {0x0001, 32, 0, 0xf76e},
        {0xffff, 255, 0xffff, 0xf7af}
    };
    memcpy(segment + COM_ENTRY, "\xd3\xfb", 2);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        cpu = copy_cpu;
        cpu.flags = 0xffff;
        cpu.reg[BX] = cases[i].source;
        cpu.reg[CX] = cases[i].count;
        expected = cpu;
        expected.ip += 2;
        expected.reg[BX] = cases[i].result;
        expected.flags = cases[i].flags;
        assert(step(&cpu, com_map) == CPU_BUDGET);
        check_cpu(&cpu, &expected);
    }
}

static void shr_word_one(void)
{
    static const struct {
        uint8_t modrm;
        uint16_t input, result, flags;
    } cases[] = {
        {0xe8, 3, 1, CPU_FLAG_CF},
        {0xe8, 0x8000, 0x4000, CPU_FLAG_OF | CPU_FLAG_PF},
        {0xeb, 0, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {0xe9, 0x8007, 0x4003, CPU_FLAG_CF | CPU_FLAG_OF | CPU_FLAG_PF}
    };
    uint8_t code[] = {0xd1, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = split_cpu;
        code[1] = cases[i].modrm;
        unsigned dest = code[1] & 7u;
        cpu.reg[dest] = cases[i].input;
        cpu.flags = CPU_FLAG_DF | CPU_FLAG_IF | CPU_FLAG_AF | CPU_FLAG_SF |
                    CPU_FLAG_ZF | CPU_FLAG_PF | CPU_FLAG_CF | CPU_FLAG_OF;
        Cpu expected = cpu;
        expected.ip += 2;
        expected.reg[dest] = cases[i].result;
        expected.flags = CPU_FLAG_DF | CPU_FLAG_IF | cases[i].flags;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
    }
}

static void rcl_word(void)
{
    uint8_t code[] = {0xd1, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = 0xd0 + dest;
        for (unsigned top = 0; top < 4; ++top) {
            for (unsigned carry = 0; carry < 2; ++carry) {
                Cpu cpu = split_cpu;
                cpu.reg[dest] = (top << 14) | 0x1235;
                cpu.flags = (top & 1 ? 0xfffe : 0x0202) | carry;
                Cpu expected = cpu;
                expected.ip += 2;
                expected.reg[dest] = (uint16_t)(2u * cpu.reg[dest] + carry);
                expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
                if (top >= 2)
                    expected.flags |= CPU_FLAG_CF;
                if (top == 1 || top == 2)
                    expected.flags |= CPU_FLAG_OF;
                size_t budget = 0;
                uint8_t value;
                Cpu before = cpu;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET);
                check_cpu(&cpu, &before);
                budget = 1;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xd1 && code[1] == 0xd0 + dest);
            }
        }
    }
}

static void rotate_word_carry(void)
{
    uint8_t code[] = {0xd1, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = 0xd8 + dest;
        for (unsigned top = 0; top < 4; ++top) {
            for (unsigned low = 0; low < 2; ++low) {
                for (unsigned carry = 0; carry < 2; ++carry) {
                    Cpu cpu = split_cpu;
                    uint16_t word = (top << 14) | 0x1256 | low;
                    cpu.reg[dest] = word;
                    cpu.flags = (low ? 0xf7fe : 0x0800) | carry;
                    Cpu expected = cpu;
                    expected.ip += 2;
                    expected.reg[dest] = word / 2u + carry * 0x8000u;
                    expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
                    if (low)
                        expected.flags |= CPU_FLAG_CF;
                    if (carry != (top >> 1))
                        expected.flags |= CPU_FLAG_OF;
                    size_t budget = 1;
                    uint8_t value;
                    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                    check_cpu(&cpu, &expected);
                    assert(code[0] == 0xd1 && code[1] == 0xd8 + dest);
                }
            }
        }
    }
}

static void shift_registers(void)
{
    /* Only the encoding is mapped. SP is data; CX supplies its own count. */
    static const Cpu initial = {
        {0x8001, 0xc000, 0x4000, 0x9236, 0x1000, 0x0080, 0xffff, 0x0001},
        0x1000, 0x1100, 0x1200, 0x1300, COM_ENTRY, 0
    };
    uint8_t code[2] = {0xd3, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned byte = 0xe0; byte <= 0xff; ++byte) {
        if (byte >= 0xf0 && byte < 0xf8)
            continue;
        code[1] = byte;
        for (unsigned count = 0; count <= 255; ++count) {
            for (unsigned set = 0; set <= 1; ++set) {
                Cpu cpu = initial;
                if (byte >= 0xf8 && set)
                    cpu.reg[byte & 7] ^= 0x8000u;
                cpu.reg[CX] |= count;
                cpu.flags = set ? 0xffff : 0;
                Cpu expected = cpu;
                expect_shift(&expected, byte & 7, (byte >> 3) & 7u, count);
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xd3 && code[1] == byte);
            }
        }
    }
}

static void immediate_byte_store_and_word_inc(void)
{
    static const uint8_t code[] = {0xc6, 0x46, 0, 0xff, 0xff, 0x46, 0};
    GuestMemory map = split_map();
    memcpy(segment, code, sizeof code);
    segment[0x3202] = 0xff;
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    map.length = 3;
    assert(step(&cpu, map) == CPU_FETCH);
    check_cpu(&cpu, &expected);

    map.length = 0x3203;
    expected.ip += 4;
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3200, "[\xff\xff", 3));

    map.length = 0x3202;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3200, "[\xff\xff", 3));

    map.length = 0x3203;
    expected.ip += 3;
    expected.flags = (uint16_t)((cpu.flags & ~(CPU_FLAG_SF | CPU_FLAG_OF)) |
                               CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_ZF);
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x3200, "[\0\0", 3));
}

static void bare_cmpsb(void)
{
    static const struct {
        uint8_t source, destination;
        uint16_t flags;
    } cases[] = {
        {0x43, 0x43, 0x044}, {0x80, 1, 0x810}, {0x7f, 0xff, 0x881},
        {0, 1, 0x095}, {1, 0, 0}, {0x10, 1, 0x014}
    };
    for (unsigned backwards = 0; backwards <= 1; ++backwards) {
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            GuestMemory map = split_map();
            Cpu cpu = split_cpu;
            cpu.reg[SI] = cpu.reg[DI] = 0x301;
            cpu.reg[CX] = i ? 0x1f0c : 0;
            cpu.flags = (i & 1 ? 0x0202 : 0x0bd7) | (backwards ? CPU_FLAG_DF : 0);
            Cpu expected = cpu;
            memcpy(segment, "\xa6\x75\x11", 3);
            segment[0x1201] = cases[i].source;
            segment[0x2201] = cases[i].destination;
            size_t budget = 0;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
            budget = 1;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            expected.ip++;
            expected.flags = (expected.flags & ~0x08d5u) | cases[i].flags;
            expected.reg[SI] = expected.reg[DI] = backwards ? 0x300 : 0x302;
            check_cpu(&cpu, &expected);
            assert(segment[0x1201] == cases[i].source && segment[0x2201] == cases[i].destination);
            assert(step(&cpu, map) == CPU_BUDGET);
            expected.ip += i ? 0x13 : 2;
            check_cpu(&cpu, &expected);
        }
    }

    for (unsigned backwards = 0; backwards <= 1; ++backwards) {
        Cpu cpu = copy_cpu;
        cpu.reg[SI] = cpu.reg[DI] = backwards ? 0 : 0xffff;
        cpu.flags = backwards ? CPU_FLAG_DF : 0;
        Cpu expected = cpu;
        segment[COM_ENTRY] = 0xa6;
        assert(step(&cpu, com_map) == CPU_BUDGET);
        expected.ip++;
        expected.reg[SI] = expected.reg[DI] = backwards ? 0xffff : 0;
        expected.flags |= CPU_FLAG_ZF | CPU_FLAG_PF;
        check_cpu(&cpu, &expected);
    }

    for (unsigned bad_source = 0; bad_source <= 1; ++bad_source) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        segment[0] = 0xa6;
        if (bad_source)
            cpu.ds = 0xffff;
        else
            cpu.es = 0xffff;
        Cpu expected = cpu;
        size_t budget = 2;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_MEMORY && budget == 1);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }
}

static void repe_cmpsb(void)
{
    static const uint8_t code[] = {0xf3, 0xa6};
    GuestMemory map = split_map();
    memcpy(segment, code, sizeof code);
    /* DS:0300 and ES:0300 refer to different bytes in the split map. */
    Cpu cpu = split_cpu;
    cpu.reg[SI] = cpu.reg[DI] = 0x300;
    cpu.flags = CPU_FLAG_CF;
    cpu.reg[CX] = 0;
    Cpu expected = cpu;
    expected.ip += 2;
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);

    /* Normal matching, a mid-repeat budget stop, then a mismatch. */
    cpu = split_cpu;
    cpu.reg[SI] = cpu.reg[DI] = 0x2ff;
    cpu.reg[CX] = 3;
    cpu.flags = CPU_FLAG_CF;
    memcpy(segment + 0x11ff, "aab", 3);
    memcpy(segment + 0x21ff, "abb", 3);
    expected = cpu;
    expected.reg[SI]++;
    expected.reg[DI]++;
    expected.reg[CX]--;
    expected.flags = CPU_FLAG_PF | CPU_FLAG_ZF;
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    expected.ip += 2;
    expected.reg[SI]++;
    expected.reg[DI]++;
    expected.reg[CX]--;
    expected.flags = CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_SF;
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);

    /* A failed ES access leaves FLAGS and both indices unchanged. */
    cpu = split_cpu;
    cpu.reg[SI] = cpu.reg[DI] = 0x301;
    cpu.reg[CX] = 2;
    cpu.flags = CPU_FLAG_DF | CPU_FLAG_ZF;
    expected = cpu;
    map.length = 0x2201;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);

    map = split_map();
    cpu.reg[SI] = cpu.reg[DI] = 0x300;
    cpu.reg[CX] = 2;
    expected = cpu;
    expected.ip += 2;
    expected.reg[SI] -= 2;
    expected.reg[DI] -= 2;
    expected.reg[CX] = 0;
    expected.flags = CPU_FLAG_DF | CPU_FLAG_ZF | CPU_FLAG_PF;
    segment[0x2200] = segment[0x1200];
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
}

static void adc_memory(void)
{
    /* ADC word [BP+1],-1 uses SS, with an odd destination. */
    static const uint8_t code[] = {0x83, 0x56, 1, 0xff};
    GuestMemory map = split_map();
    memcpy(segment, code, sizeof code);
    Cpu cpu = split_cpu;
    cpu.reg[BP] = 0x2fe;
    cpu.flags = CPU_FLAG_CF | CPU_FLAG_DF;
    memcpy(segment + 0x31ff, "\x34\x12!", 3);
    Cpu expected = cpu;
    expected.ip += 4;
    expected.flags = CPU_FLAG_CF | CPU_FLAG_AF | CPU_FLAG_DF;
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31ff, "\x34\x12!", 3));

    cpu.ip = COM_ENTRY;
    cpu.flags = 0;
    expected.flags = CPU_FLAG_CF | CPU_FLAG_AF | CPU_FLAG_PF;
    assert(step(&cpu, map) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31ff, "\x33\x12!", 3));

    cpu.ip = COM_ENTRY;
    expected = cpu;
    map.length = 0x3200;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31ff, "\x33\x12!", 3));
}

static void es_and_flags_stack(void)
{
    uint8_t code[] = {0x06, 0x9c, 0x58, 0x07, 0xcd, 0x20};
    uint8_t bytes[24] = {0};
    Cpu cpu = {0};
    cpu.cs = cpu.ss = 0x1000;
    cpu.ds = 0x4321;
    cpu.es = 0x1234;
    cpu.reg[SP] = 23;
    cpu.flags = 0x8021;
    memcpy(bytes, code, sizeof code);
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    size_t budget = 2;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    assert(cpu.reg[SP] == 19 && cpu.flags == 0x8021);
    assert(!memcmp(bytes + 19, "\x03\xf0\x34\x12", 4));

    cpu.es = 0xabcd;
    budget = 3;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_INT && value == 0x20);
    assert(cpu.reg[SP] == 23 && cpu.reg[AX] == 0xf003);
    assert(cpu.es == 0x1234 && cpu.ds == 0x4321 && cpu.flags == 0x8021);
}

static void argument_path_instructions(void)
{
    uint8_t code[] = {0xd1, 0xe3, 0xf7, 0xc6, 1, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    Cpu cpu = split_cpu;
    cpu.ip = COM_ENTRY;
    cpu.reg[BX] = 0xc001;
    cpu.reg[CX] = 0;
    cpu.reg[SI] = 0x8001;
    cpu.flags = CPU_FLAG_DF | CPU_FLAG_AF;
    Cpu expected = cpu;
    expected.reg[BX] = 0x8002;
    expected.flags = CPU_FLAG_DF | CPU_FLAG_CF | CPU_FLAG_SF;
    expected.ip += 2;
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);

    for (map.length = 3; map.length < sizeof code; ++map.length) {
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && !budget);
        check_cpu(&cpu, &expected);
    }
    budget = 1;
    expected.ip += 4;
    expected.flags = CPU_FLAG_DF;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);

    cpu.ip -= 4;
    cpu.reg[SI] &= 0xfffeu;
    expected.reg[SI] = cpu.reg[SI];
    expected.flags |= CPU_FLAG_ZF | CPU_FLAG_PF;
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
}

static void immediate_shifts(void)
{
    uint8_t code[] = {0xc1, 0, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = 0xe0 + dest;
        for (unsigned count = 0; count <= 255; ++count) {
            code[2] = count;
            Cpu cpu = split_cpu;
            cpu.ip = COM_ENTRY;
            cpu.reg[CX] = 1;
            if (dest != CX)
                cpu.reg[dest] = 0x8001;
            cpu.flags = dest == CX ? 0x0203 : 0xffff;
            Cpu expected = cpu;
            expect_shift(&expected, dest, 4, count);
            ++expected.ip;
            size_t budget = 1;
            uint8_t value;
            assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
            check_cpu(&cpu, &expected);
        }
    }
}

static void shift_faults(uint8_t opcode)
{
    /* Odd disp16, unmapped data. Reject only after the last encoding byte. */
    for (unsigned byte = 0; byte < 256; ++byte) {
        if (opcode == 0xd0 && ((byte >= 0xc0 && byte <= 0xc7) || (byte >= 0xd8 && byte <= 0xdf)))
            continue;
        if (opcode == 0xd3 && byte >= 0xf8)
            continue;
        if (opcode == 0xd1 && ((byte >= 0xc0 && byte <= 0xdf) || byte >= 0xf8))
            continue;
        if (byte >= 0xe0 && byte <= (opcode == 0xc1 ? 0xe7 : 0xef))
            continue;
        unsigned mod = byte >> 6;
        size_t length = opcode == 0xc1 ? 3 : 2;
        if (mod == 2 || (mod == 0 && (byte & 7) == 6))
            length += 2;
        else if (mod == 1)
            length += 1;
        const uint8_t original[] = {opcode, byte, 0xff, 0xff, 4};
        uint8_t code[sizeof original];
        memcpy(code, original, sizeof code);
        GuestMemory map = {.bytes = code, sizeof code, 0x10101, length};
        for (unsigned count = 0; count <= 1; ++count) {
            Cpu cpu = split_cpu;
            cpu.ip = 0x101;
            cpu.reg[CX] = 0x1200 | count;
            Cpu expected = cpu;
            for (map.length = 1; map.length <= length; ++map.length) {
                size_t budget = 2;
                uint8_t value = 0;
                CpuStop stop = cpu_run(&cpu, &map, &budget, &value);
                if (map.length < length)
                    assert(stop == CPU_FETCH);
                else
                    assert(stop == CPU_UNSUPPORTED && value == opcode);
                assert(budget == 1);
                check_cpu(&cpu, &expected);
                assert(!memcmp(code, original, sizeof code));
            }
        }
    }
}

static void shift_wrap(void)
{
    Cpu cpu = split_cpu;
    cpu.ip = 0xffff;
    cpu.reg[CX] = 0x8001;
    cpu.flags = 0x0612;
    Cpu expected = cpu;
    segment[0xffff] = 0xd3;
    memcpy(segment, "\xe9\x70\x01\x40\xf4", 5); /* SHR CX,CL; JO over INC AX to HLT */
    GuestMemory map = limited(com_map, 0xffff);
    size_t budget = 0;
    uint8_t value = 0;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1);
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 1;
    expected.reg[CX] = 0x4000;
    expected.flags = 0x0e07;
    check_cpu(&cpu, &expected);
    budget = 2;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_UNSUPPORTED && !budget);
    assert(value == 0xf4);
    expected.ip = 4;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xd3 && !memcmp(segment, "\xe9\x70\x01\x40\xf4", 5));
}

static void neg_byte(void)
{
    uint8_t code[] = {0xf6, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned reg = 0; reg < 8; ++reg) {
        code[1] = 0xd8 + reg;
        for (unsigned x = 0; x < 256; ++x) {
            for (unsigned carry = 0; carry < 2; ++carry) {
                Cpu cpu = split_cpu;
                cpu.flags = carry ? 0xffff : 0x0202;
                cpu.reg[reg & 3] = reg < 4 ? 0xa500 | x : (x << 8) | 0x5a;
                Cpu expected = cpu;
                unsigned result = (256 - x) & 255;
                expected.reg[reg & 3] = reg < 4 ? 0xa500 | result : (result << 8) | 0x5a;
                expected.flags &= ~0x08d5u;
                if (x) expected.flags |= CPU_FLAG_CF;
                else expected.flags |= CPU_FLAG_ZF;
                if (x & 15) expected.flags |= CPU_FLAG_AF;
                if (x == 128) expected.flags |= CPU_FLAG_OF;
                if (result & 128) expected.flags |= CPU_FLAG_SF;
                unsigned parity = 0;
                for (unsigned v = result; v; v >>= 1)
                    parity ^= v & 1u;
                if (!parity) expected.flags |= CPU_FLAG_PF;
                expected.ip += 2;
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xf6 && code[1] == 0xd8 + reg);
            }
        }
    }

    for (unsigned length = 0; length < 2; ++length) {
        map.base = length ? 0x10100 : 0x10101;
        map.length = 1;
        Cpu cpu = split_cpu;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_FETCH && budget == 1 - length);
        check_cpu(&cpu, &split_cpu);
    }

    map = split_map();
    memcpy(segment, "\xf6\x1e\x01\x03", 4);
    Cpu direct = split_cpu;
    Cpu after = direct;
    size_t remaining = 0;
    uint8_t stop_value;
    assert(cpu_run(&direct, &map, &remaining, &stop_value) == CPU_BUDGET && !remaining);
    check_cpu(&direct, &after);
    check_windows("[Dd]", "[Ee]", "[Ss]");
    remaining = 1;
    assert(cpu_run(&direct, &map, &remaining, &stop_value) == CPU_BUDGET && !remaining);
    after.ip += 4;
    after.flags = (after.flags & ~0x08d5u) | 0x91; /* 44h -> BCh */
    check_cpu(&direct, &after);
    check_windows("[\xbc" "d]", "[Ee]", "[Ss]");

    map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BP] = 0x303;
    cpu.flags = 0x0603;
    Cpu expected = cpu;
    memcpy(segment, "\xf6\x5e\xfe", 3);
    map.length = 2;
    assert(step(&cpu, map) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    map.length = 0x3201;
    assert(step(&cpu, map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");
    map.length++;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags = 0x0693; /* 53h -> ADh, odd parity */
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\xad" "s]");

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.ds = i ? 0xffff : 0x40;
        cpu.reg[BX] = i ? 5 : 0x4a;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\xf6\x1f", 2);
        size_t budget = 1;
        uint8_t value;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
    }

    cpu = copy_cpu;
    cpu.reg[BX] = 0xffff;
    memcpy(wide + COM_ENTRY, "\xf6\x1f", 2);
    wide[0xffff] = 0x80;
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    assert(wide[0xffff] == 0x80 && wide[0] == '!' && cpu.flags == 0x0a83);

    cpu = copy_cpu;
    memcpy(segment + COM_ENTRY, "\xf6\x1e\x02\x01!", 5);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(!memcmp(segment + COM_ENTRY, "\xf6\x1e\xfe\x01!", 5));
}

static void neg_memory_word(void)
{
    GuestMemory map = split_map();
    map.length = 0xcb4c;
    Cpu cpu = split_cpu;
    cpu.ip = 0xcb49;
    cpu.reg[BP] = 0x90e8;
    cpu.flags = 0x0206;
    Cpu expected = cpu;
    memcpy(segment + 0xca49, "\xf7\x5e\xf2", 3);
    memcpy(segment + 0x9fd9, "[Dd]", 4);
    memcpy(segment + 0xafd9, "[Ee]", 4);
    memcpy(segment + 0xbfd9, "[\xe3\xff]", 4);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0xbfd9, "[\xe3\xff]", 4));
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 3;
    expected.flags = 0x0217;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x9fd9, "[Dd]", 4));
    assert(!memcmp(segment + 0xafd9, "[Ee]", 4));
    assert(!memcmp(segment + 0xbfd9, "[\x1d\0]", 4));

    static const struct {
        uint16_t operand, result, status;
    } cases[] = {
        {0, 0, CPU_FLAG_PF | CPU_FLAG_ZF},
        {1, 0xffff, CPU_FLAG_CF | CPU_FLAG_AF | CPU_FLAG_PF | CPU_FLAG_SF},
        {0x8000, 0x8000, CPU_FLAG_CF | CPU_FLAG_OF | CPU_FLAG_SF | CPU_FLAG_PF},
        {0xffff, 1, CPU_FLAG_CF | CPU_FLAG_AF},
        {0x0100, 0xff00, CPU_FLAG_CF | CPU_FLAG_SF | CPU_FLAG_PF}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        map = split_map();
        cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        cpu.flags = i & 1 ? 0x0602 : 0xffff;
        expected = cpu;
        memcpy(segment, i & 1 ? "\xf7\x1f" : "\xf7\x1e\x01\x03", i & 1 ? 2 : 4);
        assert(guest_write16(&map, cpu.ds, 0x301, cases[i].operand));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += i & 1 ? 2 : 4;
        expected.flags = (expected.flags & ~0x08d5u) | cases[i].status;
        check_cpu(&cpu, &expected);
        char ds[4] = {'[', (char)cases[i].result, (char)(cases[i].result >> 8), ']'};
        check_windows(ds, "[Ee]", "[Ss]");
    }

    /* Destination aliases the already decoded displacement. */
    cpu = copy_cpu;
    memcpy(segment + COM_ENTRY, "\xf7\x1e\x02\x01!", 5);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    assert(!memcmp(segment + COM_ENTRY, "\xf7\x1e\xfe\xfe!", 5));

    cpu = copy_cpu;
    cpu.reg[BX] = 0xfffe;
    memcpy(wide + COM_ENTRY, "\xf7\x1f\xf7\x5f\x01", 5);
    memcpy(wide + 0xfffd, "[\x01\0]", 4);
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expected = cpu;
    assert(cpu.ip == COM_ENTRY + 2 && cpu.flags == 0x0297);
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(!memcmp(wide + 0xfffd, "[\xff\xff]", 4) && wide[0] == '!');

    for (unsigned i = 0; i < 2; ++i) {
        cpu = copy_cpu;
        cpu.ds = i ? 0xffff : 0x40;
        cpu.reg[BX] = i ? 5 : 0x4a;
        expected = cpu;
        memcpy(segment + COM_ENTRY, "\xf7\x1f", 2);
        budget = 1;
        GuestDataMode mode = i ? GUEST_DOS_DATA : GUEST_DISPLAY_UNAVAILABLE;
        assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, mode) == CPU_MEMORY && !budget);
        check_cpu(&cpu, &expected);
    }
}

static void f7_faults(void)
{
    static const struct { uint8_t length, bytes[4]; } forms[] = {
        {2, {0xf7, 0x14}},             /* [SI] */
        {3, {0xf7, 0x54, 1}},          /* [SI+disp8] */
        {4, {0xf7, 0x94, 2, 0}},       /* [SI+disp16] */
        {4, {0xf7, 0x16, 0xff, 0xff}}, /* no word access at FFFFh */
        {3, {0x36, 0xf6, 0x1c}}, {3, {0x36, 0xf7, 0x1c}},
        {3, {0x26, 0xf7, 0x1c}}, {3, {0xf0, 0xf7, 0x1c}},
        {2, {0xf7, 0xc8}},
        {2, {0xf6, 0x2c}}, {2, {0xf6, 0xe8}}, {2, {0xf6, 0xf0}}, {2, {0xf6, 0x3f}}, {2, {0xf6, 0xf8}},
        {2, {0xf6, 0x14}}, {3, {0xf0, 0xf7, 0xd0}}, {3, {0xf3, 0xf7, 0xd0}},
        {3, {0xf2, 0xf7, 0xd0}}, {3, {0x26, 0xf7, 0xd0}},
        {3, {0x26, 0xf6, 0x1c}}, {3, {0xf0, 0xf7, 0xd9}}, {3, {0xf3, 0xf7, 0xd9}},
        {3, {0xf2, 0xf7, 0xd9}}, {3, {0x26, 0xf7, 0xd9}}, {3, {0x2e, 0xf7, 0xd9}}
    };
    Cpu cpu = copy_cpu;
    size_t i;
    memcpy(segment + 0x300, "[abcd]", 6);
    memcpy(segment + 0xfffc, "[SP]", 4);
    segment[0] = '?';
    for (i = 0; i < sizeof forms / sizeof forms[0]; ++i) {
        GuestMemory memory = limited(com_map, COM_ENTRY);
        size_t budget;
        uint8_t value = 0;
        memcpy(segment + COM_ENTRY, forms[i].bytes, forms[i].length);
        if (forms[i].bytes[0] == 0xf7) {
            /* Stop at the last encoding byte: no data mapped. */
            for (; memory.length <= COM_ENTRY + forms[i].length; ++memory.length) {
                int complete = memory.length == COM_ENTRY + forms[i].length;
                budget = 2;
                CpuStop stop = cpu_run(&cpu, &memory, &budget, &value);
                assert(stop == (complete ? CPU_UNSUPPORTED : CPU_FETCH));
                assert(budget == (memory.length == COM_ENTRY ? 2u : 1u));
                if (complete)
                    assert(value == 0xf7);
                check_cpu(&cpu, &copy_cpu);
                assert(!memcmp(segment + COM_ENTRY, forms[i].bytes, forms[i].length));
            }
        }
        /* Reject even with the full data window available. */
        value = 0;
        budget = 2;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_UNSUPPORTED);
        assert(budget == 1 && value == forms[i].bytes[0]);
        check_cpu(&cpu, &copy_cpu);
        assert(!memcmp(segment + COM_ENTRY, forms[i].bytes, forms[i].length));
        assert(memcmp(segment + 0x300, "[abcd]", 6) == 0);
        assert(memcmp(segment + 0xfffc, "[SP]", 4) == 0 && segment[0] == '?');
    }
}

static void repeat_budget(void)
{
    Cpu cpu = copy_cpu, expected;
    size_t budget = 3;
    uint8_t value;
    cpu.reg[CX] = 5;
    cpu.reg[DI] = 0x302;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\xcd\x21\xf3\xa4\xa4", 5);
    memcpy(segment + 0x300, "[A______]", 9);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_INT);
    assert(value == 0x21 && budget == 2);
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET);
    assert(!budget && memcmp(segment + 0x300, "[AAA____]", 9) == 0);
    expected.reg[SI] += 2;
    expected.reg[DI] += 2;
    expected.reg[CX] = 3;
    check_cpu(&cpu, &expected); /* still at F3 */
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(!budget && memcmp(segment + 0x300, "[AAA____]", 9) == 0);
    budget = 3;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[SI] += 3;
    expected.reg[DI] += 3;
    expected.reg[CX] = 0;
    check_cpu(&cpu, &expected);
    assert(!budget && memcmp(segment + 0x300, "[AAAAAA_]", 9) == 0);
    assert(step(&cpu, com_map) == CPU_BUDGET); /* following A4 is not repeated */
    assert(cpu.ip == COM_ENTRY + 5 && memcmp(segment + 0x300, "[AAAAAAA]", 9) == 0);
}

static void repeat_faults(void)
{
    static const uint8_t forms[][3] = {
        {0x26, 0xae}, {0x2e, 0xae}, {0x36, 0xae}, {0x3e, 0xae},
        {0x26, 0xf2, 0xae}, {0x2e, 0xf2, 0xae},
        {0x36, 0xf2, 0xae}, {0x3e, 0xf2, 0xae}, {0xf0, 0xf2, 0xae},
        {0xf2, 0xf2, 0xae}, {0xf3, 0xf2, 0xae},
        {0xf3, 0xf3}, {0xf3, 0xfc}, {0xf3, 0x40},
        {0xf2, 0xa4}, {0x26, 0xa4},
        {0xf3, 0xac}, {0xf3, 0xad}, {0xf2, 0xac}, {0xf2, 0xad},
        {0x26, 0x26}, {0x2e, 0xad}, {0x2e, 0xa4}, {0x2e, 0x26, 0xac}, {0xf3, 0x2e, 0xac}, {0x36, 0xad}, {0x3e, 0xac},
        {0xf3, 0x26}, {0xf0, 0xac}, {0xf0, 0x26}
    };
    Cpu initial = copy_cpu;
    size_t i;
    initial.flags |= CPU_FLAG_DF;
    segment[0x301] = 'A';
    segment[0x401] = '_';
    for (initial.reg[CX] = 0; initial.reg[CX] <= 1; ++initial.reg[CX]) {
        Cpu cpu = initial;
        memcpy(segment + COM_ENTRY, "\xf3\xa4", 2); /* A4 outside the short mapping */
        assert(step(&cpu, limited(com_map, COM_ENTRY + 1)) == CPU_FETCH);
        check_cpu(&cpu, &initial);
        assert(segment[0x401] == '_');
        for (i = 0; i < sizeof forms / sizeof forms[0]; ++i) {
            size_t budget = 1;
            uint8_t value = 0;
            memcpy(segment + COM_ENTRY, forms[i], sizeof forms[i]);
            assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_UNSUPPORTED);
            assert(!memcmp(segment + COM_ENTRY, forms[i], sizeof forms[i]));
            assert(!budget && value == forms[i][0]);
            check_cpu(&cpu, &initial);
            assert(segment[0x301] == 'A' && segment[0x401] == '_');
        }
    }
}

static void stack_edges(void)
{
    Cpu cpu = {0};
    uint8_t *code = segment + COM_ENTRY;
    uint16_t word;
    size_t budget = 2;
    uint8_t vector;
    cpu.reg[AX] = 0x1234;
    cpu.ip = COM_ENTRY;
    segment[0xffff] = 0xaa;
    segment[0] = 0xcd;
    segment[1] = 0x20;
    code[0] = 0x50; /* PUSH AX */
    cpu.reg[SP] = 1;
    assert(step(&cpu, full) == CPU_MEMORY);
    assert(cpu.ip == COM_ENTRY && cpu.reg[SP] == 1);
    assert(segment[0xffff] == 0xaa && segment[0] == 0xcd);
    cpu.reg[SP] = 0xffff; /* odd but in range after decrement */
    assert(step(&cpu, full) == CPU_BUDGET);
    assert(cpu.reg[SP] == 0xfffd && segment[0xfffd] == 0x34 && segment[0xfffe] == 0x12);
    code[1] = 0x5b; /* POP BX */
    assert(step(&cpu, full) == CPU_BUDGET);
    assert(cpu.reg[SP] == 0xffff && cpu.reg[BX] == 0x1234);
    code[2] = 0x58;
    assert(step(&cpu, full) == CPU_MEMORY);
    assert(cpu.ip == COM_ENTRY + 2 && cpu.reg[SP] == 0xffff && cpu.reg[AX] == 0x1234);
    code[2] = 0xc3;
    assert(step(&cpu, full) == CPU_MEMORY && cpu.reg[SP] == 0xffff);
    cpu.reg[SP] = 0xfffe;
    assert(guest_write16(&full, cpu.ss, 0xfffe, 0));
    assert(cpu_run(&cpu, &full, &budget, &vector) == CPU_INT);
    assert(cpu.ip == 2 && vector == 0x20 && cpu.reg[SP] == 0 && budget == 0);

    cpu.ip = COM_ENTRY;
    cpu.reg[SP] = 1;
    memcpy(code, "\xe8\x00\x00\xc3", 4);
    assert(step(&cpu, full) == CPU_MEMORY);
    assert(cpu.ip == COM_ENTRY && cpu.reg[SP] == 1);
    /* A short mapping includes the stack but not the target. */
    cpu.reg[SP] = 0x80;
    assert(guest_write16(&full, cpu.ss, 0x7e, 0xabcd));
    code[1] = 1;
    assert(step(&cpu, limited(full, COM_ENTRY + 4)) == CPU_FETCH && cpu.ip == COM_ENTRY);
    assert(cpu.reg[SP] == 0x80);
    assert(guest_read16(&full, cpu.ss, 0x7e, &word) && word == 0xabcd);
    memcpy(code, "\xc2\x06\x00", 3);
    assert(guest_write16(&full, cpu.ss, 0x80, COM_ENTRY + 4));
    assert(step(&cpu, limited(full, COM_ENTRY + 4)) == CPU_FETCH && cpu.ip == COM_ENTRY);
    assert(cpu.reg[SP] == 0x80);
    cpu.reg[SP] = 0xfffe;
    assert(guest_write16(&full, cpu.ss, 0xfffe, 2));
    assert(step(&cpu, full) == CPU_BUDGET);
    assert(cpu.ip == 2 && cpu.reg[SP] == 6);
}

static void operand_faults(void)
{
    static const struct { uint8_t size, bytes[6]; } instructions[] = {
        {2, {0x74, 0}}, {2, {0xe2, 0}}, {3, {0xe9, 0, 0}},
        {3, {0xe8, 0, 0}}, {3, {0xc2, 4, 0}}, {3, {0xb8, 1, 0}},
        {4, {0x8b, 0x06, 1, 2}}, {6, {0x81, 0x86, 1, 2, 3, 4}},
        {4, {0x8d, 0x86, 0xff, 0xff}}
    };
    Cpu cpu = {0};
    size_t i, length;
    cpu.ip = COM_ENTRY;
    cpu.reg[SP] = 0xfffe;
    cpu.reg[CX] = 5;
    for (i = 0; i < sizeof instructions / sizeof instructions[0]; ++i) {
        memcpy(segment + COM_ENTRY, instructions[i].bytes, instructions[i].size);
        for (length = 1; length < instructions[i].size; ++length) {
            assert(step(&cpu, limited(full, COM_ENTRY + length)) == CPU_FETCH);
            assert(cpu.ip == COM_ENTRY && cpu.reg[SP] == 0xfffe);
            assert(cpu.reg[AX] == 0 && cpu.reg[CX] == 5 && cpu.flags == 0);
        }
    }
    memcpy(segment + COM_ENTRY, "\x8b\x06\xff\xff", 4);
    assert(step(&cpu, full) == CPU_MEMORY && cpu.ip == COM_ENTRY);
    segment[COM_ENTRY] = 0x89;
    segment[0xffff] = 0xab;
    segment[0] = 0xcd;
    assert(step(&cpu, full) == CPU_MEMORY && cpu.ip == COM_ENTRY);
    assert(segment[0xffff] == 0xab && segment[0] == 0xcd);
    /* LEA calculates FFFFh without reading a word there. */
    segment[COM_ENTRY] = 0x8d;
    cpu.flags = 0x0ad7;
    assert(step(&cpu, full) == CPU_BUDGET);
    assert(cpu.reg[AX] == 0xffff && cpu.ip == COM_ENTRY + 4 && cpu.flags == 0x0ad7);
    cpu.reg[AX] = 0;
    /* A word immediate at FFFFh may not take its high byte from the PSP. */
    segment[0xfffe] = 0xb8;
    cpu.ip = 0xfffe;
    assert(step(&cpu, full) == CPU_FETCH);
    assert(cpu.ip == 0xfffe && cpu.reg[AX] == 0);
}

static void mapping_edges(void)
{
    uint8_t bytes[] = {0x40, 0x41, 0xaa};
    GuestMemory memory = {.bytes = bytes, sizeof bytes, 0, 2};
    Cpu cpu = {0};
    size_t budget = 3;
    uint8_t value;
    uint16_t word;
    assert(cpu_run(&cpu, &memory, &budget, &value) == CPU_FETCH);
    assert(cpu.ip == 2 && budget == 1 && cpu.reg[AX] == 1 && cpu.reg[CX] == 1);
    assert(!guest_read8(&memory, 0, 2, &value) && !guest_write8(&memory, 0, 2, 0));
    assert(!guest_read16(&memory, 0, 1, &word) && !guest_write16(&memory, 0, 1, 0));
    assert(bytes[1] == 0x41 && bytes[2] == 0xaa);
    assert(step(&cpu, limited(full, 0)) == CPU_MEMORY);
    assert(step(&cpu, limited(full, SEGMENT_SIZE + 1)) == CPU_MEMORY);

    /* A byte fetch at FFFFh wraps IP. A complete word ending there does too. */
    cpu.ip = 0xffff;
    segment[0xffff] = 0xb0;
    segment[0] = 0x42;
    assert(step(&cpu, full) == CPU_BUDGET && cpu.ip == 1 && cpu.reg[AX] == 0x42);
    cpu.ip = 0xfffd;
    memcpy(segment + 0xfffd, "\xb8\x34\x12", 3);
    assert(step(&cpu, full) == CPU_BUDGET && cpu.ip == 0 && cpu.reg[AX] == 0x1234);
}

static void relocated_call(void)
{
    /* REP MOVSB; CALL 3579h; INT 20h. The copied routine sets AX and returns. */
    Cpu cpu = {0};
    size_t budget = 5;
    uint8_t vector;
    uint16_t word;
    memcpy(segment + COM_ENTRY, "\xf3\xa4\xe8\x74\x34\xcd\x20\xb8\x34\x12\xc3", 11);
    memset(segment + 0x3579, 0, 4);
    cpu.ip = COM_ENTRY;
    cpu.reg[SI] = COM_ENTRY + 7;
    cpu.reg[DI] = 0x3579;
    cpu.reg[CX] = 4;
    cpu.reg[SP] = 0xfffe;
    assert(cpu_run(&cpu, &full, &budget, &vector) == CPU_BUDGET);
    assert(!budget && cpu.ip == 0x3579 && cpu.reg[SP] == 0xfffc);
    assert(guest_read16(&full, cpu.ss, 0xfffc, &word) && word == COM_ENTRY + 5);
    assert(cpu.reg[CX] == 0 && cpu.reg[SI] == COM_ENTRY + 11 && cpu.reg[DI] == 0x357d);
    budget = 3;
    assert(cpu_run(&cpu, &full, &budget, &vector) == CPU_INT);
    assert(!budget && vector == 0x20 && cpu.ip == COM_ENTRY + 7);
    assert(cpu.reg[AX] == 0x1234 && cpu.reg[SP] == 0xfffe);
}

static void ss_far_load(uint8_t op)
{
    static const uint8_t pointer[] = {0xbc, 0x45, 0xe0, 0x0d};
    for (unsigned dest = 0; dest < 8; ++dest) {
        GuestMemory map = split_map();
        map.length = 0x3205;
        Cpu cpu = split_cpu;
        cpu.reg[BX] = op == 0xc4 ? 0x2f9 : 0x2fd;
        Cpu expected = cpu;
        const uint8_t code[] = {0x36, op, 0x47 + dest * 8, op == 0xc4 ? 8 : 4};
        memcpy(segment, code, sizeof code);
        memcpy(segment + 0x3201, pointer, sizeof pointer);
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += sizeof code;
        expect_pointer(&expected, op, dest, 0x45bc, 0x0de0);
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment, code, sizeof code));
        assert(!memcmp(segment + 0x3201, pointer, sizeof pointer));
        assert(!memcmp(segment + 0x1200, "[Dd]", 4));
        assert(!memcmp(segment + 0x2200, "[Ee]", 4));
    }

    /* Address via old BP, with just the high segment byte missing on failure. */
    GuestMemory map = split_map();
    memcpy(segment, "\x36\xc4\x6e\xfe", 4);
    segment[1] = op;
    memcpy(segment + 0x31ff, pointer, sizeof pointer);
    Cpu cpu = split_cpu, expected = cpu;
    assert(step(&cpu, limited(map, 0x3202)) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expect_pointer(&expected, op, BP, 0x45bc, 0x0de0);
    expected.ip += 4;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x31ff, pointer, sizeof pointer));

    /* Even a mapped byte past FFFFh cannot extend the SS offset window. */
    memcpy(wide + COM_ENTRY, "\x36\xc4\x06\xfc\xff", 5);
    wide[COM_ENTRY + 1] = op;
    memcpy(wide + 0xfffc, "\x12\x34\xff\xff\x56", 5);
    cpu = copy_cpu;
    expected = cpu;
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    expect_pointer(&expected, op, AX, 0x3412, 0xffff);
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    wide[COM_ENTRY + 3] = 0xfd;
    cpu = copy_cpu;
    assert(step(&cpu, wide_map) == CPU_MEMORY);
    check_cpu(&cpu, &copy_cpu);
    assert(!memcmp(wide + 0xfffc, "\x12\x34\xff\xff\x56", 5));
}

static void lds_ss_then_ds(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BX] = 0x2fd;
    Cpu expected = cpu;
    memcpy(segment, "\x36\xc5\x77\x04\x8b\x04", 6);
    memcpy(segment + 0x3201, "\x01\x03\x00\x10", 4);
    map.length = 0x3205;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.ds = 0x1000;
    expected.reg[SI] = 0x301;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 0x6343; /* new DS sees [Cc] */
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[\x01\x03\x00");
    assert(segment[0x3204] == 0x10);
}

static void les_es_source(void)
{
    GuestMemory map = split_map();
    Cpu load = split_cpu, expected = load;
    memcpy(segment, "\x26\xc4\x3d", 3);
    memcpy(segment + 0x2201, "\x45\x23\xba\xcd", 4);
    map.length = 0x2204;
    assert(step(&load, map) == CPU_MEMORY);
    check_cpu(&load, &expected);
    ++map.length;
    expected.reg[DI] = 0x2345;
    expected.es = 0xcdba;
    expected.ip += 3;
    assert(step(&load, map) == CPU_BUDGET);
    check_cpu(&load, &expected);
}

static void es_test_word(void)
{
    Cpu cpu = copy_cpu;
    cpu.es = cpu.cs;
    cpu.reg[BX] = 0xfffc;
    cpu.flags = 0xffff;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\xf7\x47\x02\x20\x00", 6);
    segment[0xfffe] = 0x20;
    segment[0xffff] = 0x80;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 6;
    expected.flags = 0xf72a;
    check_cpu(&cpu, &expected);
    assert(segment[0xfffe] == 0x20 && segment[0xffff] == 0x80);

    cpu.ip = COM_ENTRY;
    cpu.reg[BX] = 0xfffd;
    expected = cpu;
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x80);
    cpu.reg[BX] = 0xffff;
    expected = cpu;
    segment[1] = 0xdf;
    segment[2] = 0x80;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 6;
    expected.flags |= CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
}

static void cs_byte_load(void)
{
    Cpu cpu = copy_cpu;
    cpu.reg[DI] = 0xfffc;
    cpu.reg[CX] = 0x5a10;
    cpu.flags = 0xffff;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\x2e\x8a\x4d\x03", 4);
    segment[0xffff] = 0x81;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.reg[CX] = 0x5a81;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x81);

    cpu.reg[DI] = 0xfffd;
    expected = cpu;
    memcpy(segment + cpu.ip, "\x2e\x8a\x4d\x03", 4);
    segment[0] = 0x37;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[CX] = 0x5a37;
    check_cpu(&cpu, &expected);
    assert(segment[0] == 0x37);
}

static void ss_byte_load(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.ip = 0xb44a;
    cpu.reg[AX] = 0xab61;
    cpu.reg[BX] = 0x61;
    cpu.flags = 0x0246;
    Cpu expected = cpu;
    memcpy(segment + 0xb34a, "\x36\x8a\x87\x75\x72", 5);
    map.length = 0xb34f;
    memcpy(segment + 0x81d5, "[\0]", 3);
    memcpy(segment + 0x91d5, "[E]", 3);
    memcpy(segment + 0xa1d5, "[\x98]", 3);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
    expected.reg[AX] = 0xab98;
    expected.ip += 5;
    check_cpu(&cpu, &expected);
    assert(!memcmp(segment + 0x81d5, "[\0]", 3));
    assert(!memcmp(segment + 0x91d5, "[E]", 3));
    assert(!memcmp(segment + 0xa1d5, "[\x98]", 3));

    for (unsigned dest = 0; dest < 8; ++dest) {
        map = split_map();
        cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        expected = cpu;
        memcpy(segment, "\x36\x8a\x07", 3);
        segment[2] |= dest << 3;
        unsigned reg = dest & 3u;
        unsigned shift = dest < 4 ? 0 : 8;
        expected.reg[reg] = (cpu.reg[reg] & ~(0xffu << shift)) | (0x53u << shift);
        expected.ip += 3;
        assert(step(&cpu, map) == CPU_BUDGET);
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    cpu = split_cpu;
    expected = cpu;
    memcpy(segment, "\x36\x8a\x66\0\x8a\x05\x26\x8a\x05", 9);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[AX] = 0x5334;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    expected.reg[AX] = 0x5344;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.reg[AX] = 0x5345;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    cpu = copy_cpu;
    cpu.reg[BP] = 0;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x36\x8a\x7e\xff", 4);
    segment[0xffff] = 0x98;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 4;
    expected.reg[BX] = 0x9804;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x98);

    cpu = copy_cpu;
    cpu.ss = 0x40;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x36\x8a\x06\x4a\0", 5);
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    budget = 1;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 5;
    expected.reg[AX] = 0;
    check_cpu(&cpu, &expected);
}

static void es_byte_load(void)
{
    GuestMemory map = split_map();
    Cpu load = split_cpu, expected = load;
    memcpy(segment, "\x26\x8a\x25", 3);
    segment[0x2201] = 0x77;
    expected.reg[AX] = 0x7734;
    expected.ip += 3;
    assert(step(&load, map) == CPU_BUDGET);
    check_cpu(&load, &expected);
}

static void es_immediate_store(void)
{
    GuestMemory map = split_map();
    Cpu store = split_cpu;
    store.reg[BX] = 0x2fd;
    memcpy(segment, "\x26\xc7\x47\x04\x56\x78", 6);
    map.length = 5;
    assert(step(&store, map) == CPU_FETCH);
    assert(store.ip == 0x100);
    map = split_map();
    assert(step(&store, map) == CPU_BUDGET);
    assert(segment[0x2201] == 0x56 && segment[0x2202] == 0x78);
}

static void mul_dx(void)
{
    Cpu mul = copy_cpu;
    mul.reg[AX] = 0xffff;
    mul.reg[DX] = 0xffff;
    memcpy(segment + COM_ENTRY, "\xf7\xe2", 2);
    assert(step(&mul, com_map) == CPU_BUDGET);
    assert(mul.reg[DX] == 0xfffe && mul.reg[AX] == 1);
    assert((mul.flags & 0x801) == 0x801);
    mul.ip = COM_ENTRY;
    assert(step(&mul, com_map) == CPU_BUDGET);
    assert(!mul.reg[DX] && mul.reg[AX] == 0xfffe && !(mul.flags & 0x801));
}

static void es_register_store(void)
{
    GuestMemory map = split_map();
    Cpu store = split_cpu;
    store.reg[BX] = 0x2ff;
    store.reg[DX] = 0x7134;
    memcpy(segment, "\x26\x89\x57\x02", 4);
    map.length = 0x2202;
    segment[0x2201] = 42;
    assert(step(&store, map) == CPU_MEMORY);
    assert(segment[0x2201] == 42 && store.ip == 0x100);
    ++map.length;
    assert(step(&store, map) == CPU_BUDGET);
    assert(segment[0x2201] == 0x34 && segment[0x2202] == 0x71);
}

static void rotate_word_one(void)
{
    static const struct {
        uint16_t input, left, right, left_flags, right_flags;
    } cases[] = {
        {0, 0, 0, 0, 0},
        {1, 2, 0x8000, 0, CPU_FLAG_CF | CPU_FLAG_OF},
        {0x4000, 0x8000, 0x2000, CPU_FLAG_OF, 0},
        {0x8000, 1, 0x4000, CPU_FLAG_CF | CPU_FLAG_OF, CPU_FLAG_OF},
        {0x8001, 3, 0xc000, CPU_FLAG_CF | CPU_FLAG_OF, CPU_FLAG_CF},
        {0xc000, 0x8001, 0x6000, CPU_FLAG_CF, CPU_FLAG_OF},
        {0xffff, 0xffff, 0xffff, CPU_FLAG_CF, CPU_FLAG_CF}
    };
    uint8_t code[] = {0xd1, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned right = 0; right < 2; ++right) {
        for (unsigned dest = 0; dest < 8; ++dest) {
            code[1] = (right ? 0xc8 : 0xc0) + dest;
            for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
                for (unsigned carry = 0; carry < 2; ++carry) {
                    Cpu cpu = split_cpu;
                    cpu.flags = carry ? 0xffff : 0x0202;
                    cpu.reg[CX] = carry ? 0x5500 : 0xa5ff;
                    cpu.reg[dest] = cases[i].input;
                    Cpu expected = cpu;
                    expected.reg[dest] = right ? cases[i].right : cases[i].left;
                    expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
                    expected.flags |= right ? cases[i].right_flags : cases[i].left_flags;
                    expected.ip += 2;
                    size_t budget = 1;
                    uint8_t value;
                    assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                    check_cpu(&cpu, &expected);
                    assert(code[0] == 0xd1 && code[1] == (right ? 0xc8 : 0xc0) + dest);
                }
            }
        }
    }

    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[DI] = 0;
    cpu.reg[CX] = 0;
    cpu.flags = 0x0a06;
    Cpu expected = cpu;
    segment[0xffff] = 0xd1;
    memcpy(segment, "\xc7\xd1\xcf", 3);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    assert(step(&cpu, last) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.flags = 0x0206;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 3;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xd1 && !memcmp(segment, "\xc7\xd1\xcf", 3));
}

static void rcr_byte_one(void)
{
    uint8_t code[] = {0xd0, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = 0xd8 + dest;
        unsigned reg = dest & 3, shift = dest >= 4 ? 8 : 0;
        for (unsigned source = 0; source < 256; ++source) {
            for (unsigned carry = 0; carry < 2; ++carry) {
                Cpu cpu = split_cpu;
                cpu.flags = carry ? 0xffff : 0x0246;
                cpu.reg[CX] = carry ? 0x5a00 : 0xa5ff;
                cpu.reg[reg] = (cpu.reg[reg] & ~(0xffu << shift)) | (source << shift);
                Cpu expected = cpu;
                unsigned result = source / 2 + carry * 128;
                expected.reg[reg] = (expected.reg[reg] & ~(0xffu << shift)) | (result << shift);
                expected.ip += 2;
                expected.flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
                if (source & 1)
                    expected.flags |= CPU_FLAG_CF;
                if (carry != source / 128)
                    expected.flags |= CPU_FLAG_OF;
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xd0 && code[1] == 0xd8 + dest);
            }
        }
    }

    /* AH is zero but ZF remains clear, and the following DEC sets ZF. */
    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.flags = 0x0206;
    cpu.reg[AX] = 0;
    cpu.reg[CX] = 0;
    cpu.reg[SI] = 1;
    Cpu expected = cpu;
    segment[0xffff] = 0xd0;
    memcpy(segment, "\xdc\x4e", 2);
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    assert(step(&cpu, last) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 2;
    expected.reg[SI] = 0;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xd0 && segment[0] == 0xdc && segment[1] == 0x4e);

    /* A nonzero sibling must survive the observed high-byte form. */
    cpu = split_cpu;
    cpu.reg[AX] = 0x005a;
    cpu.flags = 0x0246;
    expected = cpu;
    code[1] = 0xdc;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    check_cpu(&cpu, &expected);
}

static void rol_byte_one(void)
{
    static const struct {
        uint8_t source, result;
        uint16_t flags;
    } cases[] = {
        {0, 0, 0}, {1, 2, 0}, {0x40, 0x80, CPU_FLAG_OF},
        {0x80, 1, CPU_FLAG_CF | CPU_FLAG_OF},
        {0xc0, 0x81, CPU_FLAG_CF}, {0xff, 0xff, CPU_FLAG_CF}
    };
    uint8_t code[] = {0xd0, 0xc0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = 0xc0 + dest;
        unsigned reg = dest & 3;
        unsigned shift = dest >= 4 ? 8 : 0;
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            for (unsigned preset = 0; preset < 2; ++preset) {
                Cpu cpu = split_cpu;
                cpu.flags = preset ? 0xffff : 2;
                cpu.reg[CX] = preset ? 0xa500 : 0x5aff;
                cpu.reg[reg] = (cpu.reg[reg] & ~(0xffu << shift)) | (cases[i].source << shift);
                Cpu expected = cpu;
                expected.reg[reg] = (expected.reg[reg] & ~(0xffu << shift)) | (cases[i].result << shift);
                expected.flags = (expected.flags & ~(CPU_FLAG_CF | CPU_FLAG_OF)) | cases[i].flags;
                expected.ip += 2;
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xd0 && code[1] == 0xc0 + dest);
            }
        }
    }

    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[BX] = 0x5a80;
    cpu.flags = 0x0202;
    segment[0xffff] = 0xd0;
    segment[0] = 0xc3;
    Cpu expected = cpu;
    uint8_t value;
    size_t budget = 0;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    GuestMemory last = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    assert(step(&cpu, last) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[BX] = 0x5a01;
    expected.flags |= CPU_FLAG_CF | CPU_FLAG_OF;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0xd0 && segment[0] == 0xc3);
}

static void shift_byte_one(unsigned base)
{
    static const struct ShiftCase {
        uint8_t source, result;
        uint16_t flags;
    } right[] = {
        {0, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {1, 0, CPU_FLAG_CF | CPU_FLAG_ZF | CPU_FLAG_PF},
        {2, 1, 0}, {6, 3, CPU_FLAG_PF},
        {0x80, 0x40, CPU_FLAG_OF},
        {0xc0, 0x60, CPU_FLAG_OF | CPU_FLAG_PF},
        {0xff, 0x7f, CPU_FLAG_OF | CPU_FLAG_CF}
    };
    static const struct ShiftCase left[] = {
        {0, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {1, 2, 0}, {3, 6, CPU_FLAG_PF},
        {0x40, 0x80, CPU_FLAG_OF | CPU_FLAG_SF},
        {0x80, 0, CPU_FLAG_OF | CPU_FLAG_CF | CPU_FLAG_ZF | CPU_FLAG_PF},
        {0xc0, 0x80, CPU_FLAG_CF | CPU_FLAG_SF},
        {0xff, 0xfe, CPU_FLAG_CF | CPU_FLAG_SF}
    };
    const struct ShiftCase *cases = base == 0xe0 ? left : right;
    size_t count = base == 0xe0 ? sizeof left / sizeof left[0] : sizeof right / sizeof right[0];
    uint8_t code[] = {0xd0, 0};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = base + dest;
        unsigned reg = dest & 3;
        unsigned shift = dest >= 4 ? 8 : 0;
        for (size_t i = 0; i < count; ++i) {
            for (unsigned carry = 0; carry < 2; ++carry) {
                Cpu cpu = split_cpu;
                cpu.flags = carry ? 0xffff : 0x0202;
                cpu.reg[CX] = carry ? 0xa500 : 0x5aff;
                cpu.reg[reg] = (cpu.reg[reg] & ~(0xffu << shift)) | (cases[i].source << shift);
                Cpu expected = cpu;
                expected.reg[reg] = (cpu.reg[reg] & ~(0xffu << shift)) | (cases[i].result << shift);
                expected.flags = (cpu.flags & ~0x08d5u) | cases[i].flags;
                expected.ip += 2;
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xd0 && code[1] == base + dest);
            }
        }
    }

}

static void shl_byte_one(void)
{
    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[BX] = 0x7e40;
    cpu.reg[CX] = 0x5580;
    cpu.flags = 0x0202;
    segment[0xffff] = 0xd0;
    memcpy(segment, "\xe3\xd0\xe1", 3);
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    check_cpu(&cpu, &expected);
    GuestMemory opcode_only = {.bytes = segment + 0xffff, 1, 0x1ffff, 1};
    assert(step(&cpu, opcode_only) == CPU_FETCH);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[BX] = 0x7e80;
    expected.flags = 0x0a82;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 3;
    expected.reg[CX] = 0x5500;
    expected.flags = 0x0a47;
    check_cpu(&cpu, &expected);
}

static void shr_byte_one(void)
{
    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[AX] = 0x0030;
    cpu.reg[CX] = 0x22c0;
    cpu.flags = 0x0203;
    segment[0xffff] = 0xd0;
    memcpy(segment, "\xe9\xd0\xe9\x3a\xc8\x74\x01\xf4", 8);
    Cpu expected = cpu;
    size_t budget = 0;
    uint8_t value;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET);
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[CX] = 0x2260;
    expected.flags = 0x0a06;
    check_cpu(&cpu, &expected);
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 3;
    expected.reg[CX] = 0x2230;
    expected.flags = 0x0206;
    check_cpu(&cpu, &expected);
    budget = 2;
    assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
    expected.ip = 8;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
}

static void shr_byte_by_cl(void)
{
    /* AL, CL, DL, BL, AH, CH, DH, BH are all destinations. CL also
     * supplies its own source, so compute that case from the original count. */
    static const struct {
        uint8_t source, count, result;
        uint16_t flags;
    } cases[] = {
        {0x10, 4, 1, 0}, /* D2 E8 with AX=0010h and CX=2204h */
        {0x81, 0, 0x81, 0},
        {0x83, 1, 0x41, CPU_FLAG_OF | CPU_FLAG_CF | CPU_FLAG_PF},
        {0x06, 1, 3, CPU_FLAG_PF},
        {0xc0, 7, 1, CPU_FLAG_CF},
        {0x80, 8, 0, CPU_FLAG_CF | CPU_FLAG_ZF | CPU_FLAG_PF},
        {0xff, 9, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {0x91, 32, 0, CPU_FLAG_ZF | CPU_FLAG_PF},
        {0xfe, 255, 0, CPU_FLAG_ZF | CPU_FLAG_PF}
    };
    uint8_t code[] = {0xd2, 0xe8};
    GuestMemory map = {.bytes = code, sizeof code, 0x10100, sizeof code};
    for (unsigned dest = 0; dest < 8; ++dest) {
        code[1] = (uint8_t)(0xe8 + dest);
        unsigned reg = dest & 3;
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            for (unsigned set = 0; set < 2; ++set) {
                Cpu cpu = split_cpu;
                cpu.reg[CX] = 0x2200 | cases[i].count;
                cpu.flags = set ? 0xffff : 0x0202;
                if (dest >= 4)
                    cpu.reg[reg] = (cpu.reg[reg] & 0xffu) | (cases[i].source << 8);
                else if (dest != CX)
                    cpu.reg[reg] = (i ? 0xa500 : 0) | cases[i].source;
                Cpu expected = cpu;
                expected.ip += 2;
                if (cases[i].count) {
                    unsigned result = cases[i].result;
                    uint16_t flags = cases[i].flags;
                    if (dest == CX) {
                        result = 0; /* CL >> CL for nonzero CL */
                        flags = CPU_FLAG_PF | CPU_FLAG_ZF;
                        if (cases[i].count == 1)
                            flags |= CPU_FLAG_CF;
                    }
                    expected.flags = (cpu.flags & ~0x08d5u) | flags;
                    if (dest >= 4)
                        expected.reg[reg] = (cpu.reg[reg] & 0xffu) | (result << 8);
                    else
                        expected.reg[reg] = (cpu.reg[reg] & 0xff00u) | result;
                }
                size_t budget = 1;
                uint8_t value;
                assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
                check_cpu(&cpu, &expected);
                assert(code[0] == 0xd2 && code[1] == 0xe8 + dest);
            }
        }
    }

    Cpu cpu = copy_cpu;
    cpu.ip = 0xffff;
    cpu.reg[AX] = 0xa580;
    cpu.reg[CX] = 1;
    Cpu expected = cpu;
    segment[0xffff] = 0xd2;
    segment[0] = 0xe8;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip = 1;
    expected.reg[AX] = 0xa540;
    expected.flags = 0x0a02;
    check_cpu(&cpu, &expected);
}

static void shift_ch_by_cl(void)
{
    Cpu shift = copy_cpu, expected = shift;
    memcpy(segment + COM_ENTRY, "\xd2\xe5", 2);
    shift.reg[CX] = 0xc101;
    expected.reg[CX] = 0x8201;
    expected.ip += 2;
    expected.flags = (shift.flags & ~0x8d5u) | 0x85;
    assert(step(&shift, com_map) == CPU_BUDGET);
    check_cpu(&shift, &expected);
}

static void es_word_add(void)
{
    GuestMemory map = split_map();
    Cpu add = split_cpu;
    add.reg[DI] = 0x301;
    add.reg[BP] = 1;
    memcpy(segment, "\x26\x01\x2d", 3);
    memcpy(segment + 0x2201, "\xff\xff", 2);
    assert(step(&add, map) == CPU_BUDGET);
    assert(!segment[0x2201] && !segment[0x2202]);
    assert((add.flags & 0x8d5) == 0x55);
}

static void ss_test_byte_immediate(void)
{
    static const struct {
        uint8_t source, mask;
        uint16_t status;
    } cases[] = {
        {0x58, 0xe0, 0},
        {0xff, 0, CPU_FLAG_PF | CPU_FLAG_ZF},
        {0x81, 0xff, CPU_FLAG_SF | CPU_FLAG_PF},
        {0xc0, 0x80, CPU_FLAG_SF},
        {0x03, 0x03, CPU_FLAG_PF}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        map.length = 0xb000;
        Cpu cpu = split_cpu;
        cpu.ip = 0xb0ec;
        cpu.reg[BX] = 0x45;
        cpu.flags = i ? 0xffff : 0x0246;
        Cpu expected = cpu;
        memcpy(segment + 0xafec, "\x36\xf6\x87\x75\x72\xe0\x75\x0a", 8);
        segment[0xaff1] = cases[i].mask;
        memcpy(segment + 0x81b9, "[\0]", 3);
        memcpy(segment + 0x91b9, "[E]", 3);
        memcpy(segment + 0xa1b9, "[X]", 3);
        segment[0xa1ba] = cases[i].source;
        size_t budget = 0;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        check_cpu(&cpu, &expected);
        budget = 1;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 6;
        expected.flags = (expected.flags & ~0x08d5u) | cases[i].status;
        check_cpu(&cpu, &expected);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += (expected.flags & CPU_FLAG_ZF) ? 2 : 12;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x81b9, "[\0]", 3));
        assert(!memcmp(segment + 0x91b9, "[E]", 3));
        assert(segment[0xa1b9] == '[' && segment[0xa1ba] == cases[i].source &&
               segment[0xa1bb] == ']');
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    cpu.reg[BP] = 0xffff;
    Cpu expected = cpu;
    memcpy(segment, "\x36\xf6\x46\x02\x80", 5);
    segment[0x2f01] = 0x80;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = 0x0282;
    check_cpu(&cpu, &expected);
    assert(segment[0x2f01] == 0x80);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    cpu = copy_cpu;
    cpu.reg[SI] = 0xffff;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x36\xf6\x04\x01", 4);
    segment[0xffff] = 0x81;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = 0x0202;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x81);

    cpu = copy_cpu;
    cpu.ss = 0x40;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x36\xf6\x06\x4a\0\xff", 6);
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 6;
    expected.flags = 0x0246;
    check_cpu(&cpu, &expected);
}

static void es_test_byte_immediate(void)
{
    static const struct {
        uint8_t byte, mask;
        uint16_t flags;
    } cases[] = {
        {0, 1, CPU_FLAG_ZF | CPU_FLAG_PF},
        {1, 1, 0},
        {0xfe, 1, CPU_FLAG_ZF | CPU_FLAG_PF},
        {0xc3, 0x81, CPU_FLAG_SF | CPU_FLAG_PF},
        {0x80, 0xff, CPU_FLAG_SF}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x05ee;
        cpu.flags = i ? 0xffff : 0x0246;
        Cpu expected = cpu;
        memcpy(segment, "\x26\xf6\x47\x28\x01\x74\x18", 7);
        segment[4] = cases[i].mask;
        memcpy(segment + 0x2515, "[\0]", 3);
        segment[0x2516] = cases[i].byte;
        segment[0x1516] = cases[i].byte ^ 0xff;
        size_t budget = 1;
        uint8_t value;
        assert(cpu_run(&cpu, &map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 5;
        expected.flags = (expected.flags & ~0x08d5u) | cases[i].flags;
        check_cpu(&cpu, &expected);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += (expected.flags & CPU_FLAG_ZF) ? 0x1a : 2;
        check_cpu(&cpu, &expected);
        assert(segment[0x2515] == '[' && segment[0x2517] == ']');
        assert(segment[0x2516] == cases[i].byte && segment[0x1516] == (cases[i].byte ^ 0xff));
    }

    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\x26\xf6\x46\x00\x02", 5); /* odd BP, only 'S' has bit 1 */
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 5;
    expected.flags = (expected.flags & ~0x08d5u) | CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
    check_windows("[Dd]", "[Ee]", "[Ss]");

    cpu = copy_cpu;
    cpu.reg[SI] = 0xffff;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\xf6\x04\x80", 4);
    segment[0xffff] = 0x81;
    assert(step(&cpu, com_map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = (expected.flags & ~0x08d5u) | CPU_FLAG_SF;
    check_cpu(&cpu, &expected);
    assert(segment[0xffff] == 0x81);

    cpu = copy_cpu;
    cpu.es = 0x40;
    expected = cpu;
    memcpy(segment + COM_ENTRY, "\x26\xf6\x06\x4a\x00\xff", 6);
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 6;
    expected.flags = (expected.flags & ~0x08d5u) | CPU_FLAG_ZF | CPU_FLAG_PF;
    check_cpu(&cpu, &expected);
}

static void test_word_immediate(void)
{
    static const struct {
        uint8_t code[6], length;
        uint16_t source, flags;
    } cases[] = {
        {{0xf7, 0x06, 1, 3, 0, 2}, 6, 0x0200, CPU_FLAG_PF},
        {{0xf7, 0x06, 1, 3, 0, 2}, 6, 0xfdff, CPU_FLAG_ZF | CPU_FLAG_PF},
        {{0xf7, 0x46, 0, 1, 0x80}, 5, 0x8001, CPU_FLAG_SF},
        {{0xf7, 0xc0, 0xff, 0}, 4, 0x1234, 0} /* AL=34h has odd parity */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.flags |= CPU_FLAG_IF | CPU_FLAG_DF;
        Cpu expected = cpu;
        memcpy(segment, cases[i].code, cases[i].length);
        uint16_t source_segment = cases[i].code[1] == 0x46 ? cpu.ss : cpu.ds;
        if (cases[i].code[1] == 0xc0)
            map.length = cases[i].length; /* Register TEST needs no data mapping. */
        else
            assert(guest_write16(&map, source_segment, 0x301, cases[i].source));
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += cases[i].length;
        expected.flags = (expected.flags & ~0x08d5u) | cases[i].flags;
        check_cpu(&cpu, &expected);
        uint16_t word;
        if (cases[i].code[1] != 0xc0) {
            assert(guest_read16(&map, source_segment, 0x301, &word) && word == cases[i].source);
            assert(segment[0x1200] == '[' && segment[0x1203] == ']');
            assert(segment[0x3200] == '[' && segment[0x3203] == ']');
        }
        assert(!memcmp(segment, cases[i].code, cases[i].length));
    }
}

static void test_byte_immediate(void)
{
    GuestMemory map = split_map();
    Cpu cpu = split_cpu;
    Cpu expected = cpu;
    memcpy(segment, "\xf6\x04\x01\x74\x02", 5);
    segment[0x1201] = 0x0f;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 3;
    expected.flags &= ~0x08d5u; /* 0F AND 01 = 01, odd parity */
    check_cpu(&cpu, &expected);
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 2;
    check_cpu(&cpu, &expected);
    check_windows("[\x0f" "d]", "[Ee]", "[Ss]");

    memcpy(segment, "\xf6\x46\x00\x80", 4);
    segment[0x3201] = 0x81;
    cpu = split_cpu;
    expected = cpu;
    assert(step(&cpu, map) == CPU_BUDGET);
    expected.ip += 4;
    expected.flags = (cpu.flags & ~0x08d5u) | CPU_FLAG_SF;
    check_cpu(&cpu, &expected);
    assert(segment[0x3201] == 0x81);

    cpu = copy_cpu;
    cpu.reg[AX] = 0x8355;
    memcpy(segment + COM_ENTRY, "\xf6\xc4\x03", 3);
    check_adc(cpu, AX, 3, 0x8355, CPU_FLAG_PF);
    cpu.reg[SI] = 0xffff;
    memcpy(segment + COM_ENTRY, "\xf6\x04\x01", 3);
    segment[0xffff] = 0xfe;
    check_adc(cpu, AX, 3, 0x8355, CPU_FLAG_PF | CPU_FLAG_ZF);
    assert(segment[0xffff] == 0xfe);
}

static void sbb_word_destinations(void)
{
    for (unsigned carry = 0; carry < 2; ++carry) {
        Cpu cpu = copy_cpu;
        cpu.reg[CX] = 1;
        cpu.flags = 0x0202 | carry;
        memcpy(segment + COM_ENTRY, "\x19\xc9", 2);
        check_adc(cpu, CX, 2, carry ? 0xffff : 0, carry ? 0x095 : 0x044);
    }
    Cpu cpu = copy_cpu;
    cpu.reg[AX] = 0x8000;
    cpu.reg[DX] = 0x7fff;
    cpu.flags = 0x0203;
    memcpy(segment + COM_ENTRY, "\x19\xd0", 2); /* AX minus DX minus CF */
    check_adc(cpu, AX, 2, 0, 0x854);
    memcpy(segment + COM_ENTRY, "\x1b\xd0", 2); /* DX minus AX minus CF */
    check_adc(cpu, DX, 2, 0xfffe, 0x881);

    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        cpu = split_cpu;
        cpu.reg[bp ? BP : BX] = 0x301;
        cpu.flags = 0x0203;
        Cpu expected = cpu;
        /* The source register also supplies the odd destination address. */
        memcpy(segment, bp ? "\x19\x6e\x00" : "\x19\x1f", bp ? 3 : 2);
        memcpy(segment + 0x1200, "[\x02\x03]", 4);
        memcpy(segment + 0x3200, "[\x01\x03]", 4);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 3 : 2;
        expected.flags = bp ? 0x0297 : 0x0246;
        check_cpu(&cpu, &expected);
        check_windows(bp ? "[\x02\x03]" : "[\x00\x00]", "[Ee]",
                      bp ? "[\xff\xff]" : "[\x01\x03]");
    }

    /* FFFFh plus borrow wraps, but CF remains set. */
    cpu = copy_cpu;
    cpu.reg[DX] = 0xffff;
    cpu.flags = 0x0203;
    memcpy(segment + COM_ENTRY, "\x19\xd0", 2);
    check_adc(cpu, AX, 2, 1, CPU_FLAG_CF | CPU_FLAG_AF);
}

static void adc_word_sources(void)
{
    static const struct {
        uint16_t left, right, carry, result, flags;
    } cases[] = {
        {1, 1, 0, 2, 0},
        {1, 1, 1, 3, 0x004},
        {0, 0xffff, 1, 0, 0x055},
        {0x7fff, 0, 1, 0x8000, 0x894},
        {0x8000, 0x8000, 0, 0, 0x845},
        {0xffff, 0xffff, 1, 0xffff, 0x095}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu;
        cpu.reg[CX] = cases[i].left;
        cpu.reg[DX] = cases[i].right;
        cpu.flags = 0xf72a | cases[i].carry;
        segment[COM_ENTRY] = 0x13;
        segment[COM_ENTRY + 1] = i < 2 ? 0xc9 : 0xca;
        check_adc(cpu, CX, 2, cases[i].result, cases[i].flags);
    }

    for (unsigned carry = 0; carry < 2; ++carry) {
        Cpu cpu = copy_cpu;
        cpu.reg[CX] = 1;
        cpu.reg[SI] = 0x401;
        cpu.reg[DI] = 0x501;
        cpu.flags = 0x0202 | carry;
        memcpy(segment + COM_ENTRY, "\x13\xc9\xf3\xa4", 4);
        memcpy(segment + 0x401, "abc", 3);
        memcpy(segment + 0x500, "[...]", 5);
        Cpu expected = cpu;
        size_t budget = 3 + carry;
        uint8_t value;
        assert(cpu_run(&cpu, &com_map, &budget, &value) == CPU_BUDGET && !budget);
        expected.ip += 4;
        expected.reg[CX] = 0;
        expected.reg[SI] += 2 + carry;
        expected.reg[DI] += 2 + carry;
        expected.flags = carry ? 0x0206 : 0x0202;
        check_cpu(&cpu, &expected);
        assert(!memcmp(segment + 0x500, carry ? "[abc]" : "[ab.]", 5));
    }

    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        unsigned dest = bp ? BP : BX;
        cpu.reg[dest] = 0x301;
        cpu.flags = 0x0203;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x13\x6e\x00" : "\x13\x1f", bp ? 3 : 2);
        memcpy(segment + 0x1200, "[\xfe\xfc]", 4);
        memcpy(segment + 0x3200, "[\xff\xfc]", 4);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 3 : 2;
        expected.reg[dest] = bp ? 1 : 0;
        expected.flags = bp ? 0x0213 : 0x0257;
        check_cpu(&cpu, &expected);
        check_windows("[\xfe\xfc]", "[Ee]", "[\xff\xfc]");
    }

    Cpu cpu = copy_cpu;
    cpu.ds = 0x40;
    cpu.reg[AX] = 0xffff;
    cpu.flags = 0x0203;
    Cpu expected = cpu;
    memcpy(segment + COM_ENTRY, "\x13\x06\x4a\x00", 4);
    assert(step(&cpu, com_map) == CPU_MEMORY);
    check_cpu(&cpu, &expected);
    size_t budget = 1;
    uint8_t value;
    assert(cpu_run_with_data(&cpu, &com_map, &budget, &value, GUEST_DISPLAY_UNAVAILABLE)
           == CPU_BUDGET && !budget);
    expected.ip += 4;
    expected.reg[AX] = 0;
    expected.flags = 0x0257;
    check_cpu(&cpu, &expected);
}

static void sbb_byte_sources(void)
{
    static const struct {
        uint8_t modrm, reg;
        uint16_t before, carry, after, flags;
    } cases[] = {
        {0xc0, AX, 0x5aff, 1, 0x5aff, 0x095}, /* AL,AL */
        {0xff, BX, 0x8001, 0, 0x0001, 0x044}, /* BH,BH */
        {0xe0, AX, 0x807f, 1, 0x007f, 0x854}, /* AH,AL */
        {0xc4, AX, 0xff00, 1, 0xff00, 0x055}, /* AL,AH */
        {0xf1, DX, 0x10ab, 1, 0x0fab, 0x014}, /* DH,CL */
        {0xcb, CX, 0xa57f, 0, 0xa580, 0x881}  /* CL,BL */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu;
        cpu.reg[BX] = 0x45ff;
        cpu.reg[cases[i].reg] = cases[i].before;
        cpu.flags = 0xfffe | cases[i].carry;
        segment[COM_ENTRY] = 0x1a;
        segment[COM_ENTRY + 1] = cases[i].modrm;
        check_adc(cpu, cases[i].reg, 2, cases[i].after, cases[i].flags);
    }

    for (unsigned reg = 0; reg < 8; ++reg) {
        for (unsigned borrow = 0; borrow < 2; ++borrow) {
            Cpu cpu = copy_cpu;
            cpu.reg[reg & 3] = 0x5a81;
            cpu.flags = 0x0602 | borrow;
            segment[COM_ENTRY] = 0x1a;
            segment[COM_ENTRY + 1] = 0xc0 + 9 * reg;
            uint16_t result = reg < 4 ? (borrow ? 0x5aff : 0x5a00)
                                      : (borrow ? 0xff81 : 0x0081);
            check_adc(cpu, reg & 3, 2, result, borrow ? 0x095 : 0x044);
        }
    }

    /* Read the source through the original BX, or SS for BP forms. */
    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        cpu.reg[BX] = 0x301;
        cpu.reg[BP] = 0x303;
        cpu.flags = 0x0603;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x1a\x7e\xfe" : "\x1a\x1f", bp ? 3 : 2);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 3 : 2;
        expected.reg[BX] = bp ? 0xaf01 : 0x03bc;
        expected.flags = bp ? 0x0697 : 0x0693;
        check_cpu(&cpu, &expected);
        check_windows("[Dd]", "[Ee]", "[Ss]");
    }

    Cpu cpu = copy_cpu;
    cpu.reg[BX] = 0xffff;
    cpu.reg[AX] = 0x7e00;
    cpu.flags = 0x0203;
    memcpy(wide + COM_ENTRY, "\x1a\x07", 2);
    wide[0xffff] = 0xff;
    wide[0] = '!';
    assert(step(&cpu, wide_map) == CPU_BUDGET);
    assert(cpu.reg[AX] == 0x7e00 && cpu.flags == 0x0257);
    assert(wide[0xffff] == 0xff && wide[0] == '!');
}

static void sbb_word_sources(void)
{
    static const struct {
        uint16_t left, right, borrow, result, flags;
    } cases[] = {
        {0x1234, 0x1234, 0, 0, 0x044},
        {0x1234, 0x1234, 1, 0xffff, 0x095},
        {0, 0xffff, 1, 0, 0x055},
        {0x8000, 0x7fff, 1, 0, 0x854},
        {0x7fff, 0xffff, 0, 0x8000, 0x885},
        {0x0010, 0, 1, 0x000f, 0x014}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Cpu cpu = copy_cpu;
        cpu.reg[AX] = cases[i].left;
        cpu.reg[DX] = cases[i].right;
        cpu.flags = 0x0602 | cases[i].borrow;
        segment[COM_ENTRY] = 0x1b;
        segment[COM_ENTRY + 1] = i < 2 ? 0xc0 : 0xc2;
        check_adc(cpu, AX, 2, cases[i].result, cases[i].flags);
    }

    /* The destination also supplies the address. BP selects SS and BX selects DS. */
    for (unsigned bp = 0; bp < 2; ++bp) {
        GuestMemory map = split_map();
        Cpu cpu = split_cpu;
        unsigned dest = bp ? BP : BX;
        cpu.reg[dest] = 0x301;
        cpu.flags = 0x0203;
        Cpu expected = cpu;
        memcpy(segment, bp ? "\x1b\x6e\x00" : "\x1b\x1f", bp ? 3 : 2);
        memcpy(segment + 0x1200, "[\x00\x03]", 4);
        memcpy(segment + 0x3200, "[\x01\x03]", 4);
        assert(step(&cpu, map) == CPU_BUDGET);
        expected.ip += bp ? 3 : 2;
        expected.reg[dest] = bp ? 0xffff : 0;
        expected.flags = bp ? 0x0297 : 0x0246;
        check_cpu(&cpu, &expected);
        check_windows("[\x00\x03]", "[Ee]", "[\x01\x03]");
    }
}

static void sbb_wrapped_borrow(void)
{
    Cpu sub = copy_cpu;
    sub.reg[AX] = 0xffff;
    sub.flags |= CPU_FLAG_CF;
    memcpy(segment + COM_ENTRY, "\x83\xd8\xff", 3);
    check_adc(sub, AX, 3, 0xffff, 0x095);
}

static void adc_high_byte(void)
{
    Cpu adc = copy_cpu;
    adc.reg[BX] = 0x40ab;
    adc.flags |= CPU_FLAG_CF;
    memcpy(segment + COM_ENTRY, "\x10\xff", 2);
    check_adc(adc, BX, 2, 0x81ab, 0x884);
}

int main(void)
{
    Cpu cpu;
    uint8_t value;
    size_t budget;

    code_window();
    split_operands();
    ss_div_word();
    div_word();
    idiv_word_bounds();
    imul_word();
    cs_mul_word();
    mul_word_memory();
    cs_word_load();
    cs_byte_immediate();
    display_geometry();
    display_arithmetic();
    ds_load_al();
    es_direct_byte();
    ds_store_al();
    cs_store_imm16();
    mul_byte();
    cs_accumulator();
    cs_store_ax();
    es_store_ax();
    es_store_al();
    ss_load_al();
    ss_direct_word();
    es_direct_word();
    cs_push_word();
    cs_indirect_call();
    es_indirect_call();
    push_immediate_byte();
    es_store_segment();
    ss_store_immediate();
    ss_increment_word();
    ss_decrement_word();
    ss_push_word();
    es_push_word();
    ss_byte_register();
    es_byte_register();
    es_byte_immediate();
    es_segment_load();
    ss_subtract_word();
    ss_compare_register_word();
    ss_compare_immediate_word();
    ss_compare_signed_byte();
    es_register_compare_word();
    es_memory_compare_word();
    es_word_compare();
    es_word_adc_source();
    absent_coprocessor();
    ds_indirect_jump();
    ds_relative_call();
    ds_and_register();
    ds_word_logic();
    ds_load_word();
    ds_store_word();
    ds_immediate_word();
    cs_or_byte();
    cs_word_compare();
    cs_memory_arithmetic();
    es_byte_add_source();
    es_word_add_source();
    es_word_subtract();
    es_word_reads();
    es_cmp_word();
    es_cmp_byte();
    es_cmp_register_first();
    es_cmp_immediate_byte();
    es_word_shift_one();
    es_word_adjustment();
    es_byte_adjustment();
    es_byte_masks();
    segment_memory_modrm(0x26, 0x80);
    segment_memory_modrm(0x26, 0xf7);
    segment_memory_modrm(0x26, 0x81);
    segment_memory_modrm(0x26, 0x83);
    es_cmp_signed_byte();
    segment_memory_modrm(0x2e, 0x8a);
    segment_memory_modrm(0x2e, 0x38);
    segment_memory_modrm(0x26, 0x38);
    segment_memory_modrm(0x26, 0x3a);
    es_cmp_wrap();
    es_cmp_alias();
    mov_imm_mem();
    mov_imm_mem_retry();
    mov_imm_mem_wrap();
    mov_imm_mem_alias();
    ss_store_register();
    ss_word_load();
    ss_load_es();
    ss_load_ds();
    ss_store_ds();
    ss_store_segment();
    ss_direct_store();
    direct_ax_moves();
    segment_reads();
    segment_load_modrm(0);
    segment_load_modrm(0xffff);
    segment_loads();
    mov_ss_bounds();
    mov_ss_stack();
    mov_ss_frames();
    mov_ss_interrupts();
    unsupported_word_prefixes(0x8e, 0x16);
    for (unsigned op = 0xc4; op <= 0xc5; ++op) {
        pointer_window(op);
        pointer_modrm(op, 0x0202);
        pointer_modrm(op, 0xfed7);
        pointer_bounds(op);
    }
    les_movsb();
    xlat_byte();
    unsupported_word_prefixes(0xd7, 0xf4); /* XLAT rejects segment overrides and LOCK. */
    lds_lodsb();
    loaded_windows();
    loaded_access_faults();
    cs_word_stores();
    split_strings();
    split_stack();
    ds_stack();
    ds_stack_wrap();
    ss_push_cs();
    push_cs();
    {
        Cpu push = split_cpu;
        GuestMemory map = split_map();
        memcpy(segment, "\x16\x58", 2);
        assert(step(&push, map) == CPU_BUDGET);
        assert(step(&push, map) == CPU_BUDGET);
        assert(push.reg[AX] == push.ss && push.reg[SP] == split_cpu.reg[SP]);
    }
    push_cs_wrap();
    push_cs_budget();
    push_cs_call();
    retf_adjustment();
    immediate_far_call();
    interrupt_entry();
    interrupt_return();
    retf_alias();
    retf_faults();
    retf_segments();
    {
        GuestMemory map = split_map();
        Cpu jump = split_cpu, expected = jump;
        memcpy(segment, "\xea\x01\x03\x00\x11", 5);
        map.length = 4;
        assert(step(&jump, map) == CPU_FETCH);
        check_cpu(&jump, &expected);
        map.length = 0x1201;
        assert(step(&jump, map) == CPU_FETCH);
        check_cpu(&jump, &expected);
        ++map.length;
        assert(step(&jump, map) == CPU_BUDGET);
        expected.cs = 0x1100;
        expected.ip = 0x301;
        check_cpu(&jump, &expected);
    }
    retf_wrap();
    retf_budget();
    store_mem_modrm(0x8f, 0xf6d7);
    store_mem_modrm(0xc7, 0);
    store_mem_modrm(0xc7, 0xffff);
    unsupported_word_prefixes(0xc7, 0x06);
    pop_mem_bounds();
    unsupported_word_prefixes(0x0e, 0xf4); /* PUSH CS followed by a trap */
    unsupported_word_prefixes(0x9d, 0xf4); /* POPF */
    unsupported_word_prefixes(0xcf, 0xf4); /* IRET */
    unsupported_word_prefixes(0xcb, 0xf4); /* RETF with incomplete stack frame */
    unsupported_word_prefixes(0x8f, 0x06);
    unsupported_word_prefixes(0xff, 0x0e);
    unsupported_word_prefixes(0xff, 0x16);
    unsupported_word_prefixes(0xff, 0x26);
    unsupported_word_prefixes(0xff, 0x36);
    pop_mem_aliases();
    pop_mem_wrap();
    pop_mem_budget();
    ff_modrm();
    dec_mem_edges();
    dec_mem_retry();
    dec_mem_wrap();
    dec_mem_budget();
    dec_mem_alias();
    ff_word_faults(0x16, "[\x09\x01]", "[\x04\x01]", 0x109); /* CALL saves IP. */
    ff_word_faults(0x36, "[\xff\xff]", "[\xff\xff]", 0x104); /* PUSH: FFFFh is data, not a target. */
    push_rm_registers();
    push_rm_aliases();
    push_rm_wrap();
    push_rm_budget();
    indirect_call_routing();
    indirect_call_faults();
    indirect_call_wrap();
    indirect_call_budget();
    es_indirect_far_call();
    indirect_far_call();
    indirect_far_jump();
    indirect_jmp_routing();
    indirect_jmp_wrap();
    indirect_jmp_budget();
    split_faults();
    alias_overlap();
    alias_fetch();
    split_repeat_faults();
    alias_repeat_budget();
    empty_repeat_unmapped(0xf3, 0xa4);
    empty_repeat_unmapped(0xf3, 0xaa);
    empty_repeat_unmapped(0xf3, 0xab);
    empty_repeat_unmapped(0xf2, 0xae);
    empty_repeat_unmapped(0xf3, 0xae);
    empty_repeat_unmapped(0xf3, 0xaf);
    hardware_vectors();
    arithmetic_edges();
    pop_flags();
    load_flags_into_ah();
    store_ah_into_flags();
    flag_transfer_prefixes(0x9e);
    flag_transfer_prefixes(0x9f);
    flag_bounds(0x9e, 0xffff, 0xff3a); /* split_cpu AH=12h supplies AF only */
    flag_effect(0xf9, CPU_FLAG_CF, 1);
    flag_effect(0xfa, CPU_FLAG_IF, 0);
    flag_effect(0xfb, CPU_FLAG_IF, 1);
    carry_operations(0xf5);
    carry_operations(0xf8);
    flag_bounds(0xf5, 0x0202, 0x0203);
    flag_bounds(0xf5, 0x0203, 0x0202);
    flag_bounds(0xf9, 0x0202, 0x0203);
    flag_bounds(0xfa, 0x0202, 0x0002);
    flag_bounds(0xfb, 0x0002, 0x0202);
    stc_consumers();
    interrupt_flags();
    direction_and_interrupt_flags();
    flag_bounds(0xf8, 0xa5a5, 0xa5a4);
    flag_bounds(0xf8, 0x5a5a, 0x5a5a);
    unsupported_flags(0xf8);
    unsupported_flags(0xf5);
    unsupported_flags(0xf9);
    unsupported_flags(0xfa);
    unsupported_flags(0xfb);
    adc_byte_sources();
    adc_word_destination();
    adc_registers();
    adc_edges();
    ss_far_load(0xc4);
    ss_far_load(0xc5);
    lds_ss_then_ds();
    les_es_source();
    es_test_word();
    cs_byte_load();
    ss_byte_load();
    es_byte_load();
    es_immediate_store();
    mul_dx();
    es_register_store();
    rotate_word_one();
    rcr_byte_one();
    rol_byte_one();
    shift_byte_one(0xe0);
    shift_byte_one(0xe8);
    shl_byte_one();
    shr_byte_one();
    shr_byte_by_cl();
    shift_ch_by_cl();
    es_word_add();
    ss_test_byte_immediate();
    es_test_byte_immediate();
    test_word_immediate();
    test_byte_immediate();
    sbb_word_destinations();
    adc_word_sources();
    sbb_byte_sources();
    sbb_word_sources();
    sbb_wrapped_borrow();
    adc_high_byte();
    adc_chain();
    adc_immediate_byte();
    adc_faults();
    not_registers();
    not_wrap();
    neg_registers();
    neg_wrap();
    neg_byte();
    neg_memory_word();
    f7_faults();
    sar_word_one();
    sar_word_count();
    shr_word_one();
    shift_registers();
    immediate_shifts();
    rcl_word();
    rotate_word_carry();
    shift_faults(0xd1);
    shift_faults(0xd0);
    shift_faults(0xd2);
    shift_faults(0xd3);
    shift_faults(0xc1);
    argument_path_instructions();
    es_and_flags_stack();
    bare_cmpsb();
    repe_cmpsb();
    adc_memory();
    immediate_byte_store_and_word_inc();
    shift_wrap();
    unsupported_word_prefixes(0xd3, 0xe0);
    unsupported_word_prefixes(0xd3, 0xe9);
    unsupported_word_prefixes(0xd3, 0xfb);
    modrm_cases();
    branch_cases();
    stack_edges();
    loop_cases();
    operand_faults();
    {
        Cpu sub = copy_cpu;
        sub.ds = 0xffff;
        sub.reg[SI] = 0x301;
        memcpy(segment + COM_ENTRY, "\x2e\x80\x6c\x12\x10", 5);
        segment[0x313] = 9;
        assert(step(&sub, com_map) == CPU_BUDGET);
        assert(segment[0x313] == 0xf9 && (sub.flags & CPU_FLAG_CF));
        assert(sub.ip == COM_ENTRY + 5);
    }
    {
        Cpu scan = copy_cpu;
        scan.reg[AX] = 0x8000;
        scan.reg[DI] = 0x401;
        scan.reg[CX] = 3;
        segment[COM_ENTRY] = 0xaf;
        segment[0x401] = 1;
        segment[0x402] = 0;
        assert(step(&scan, com_map) == CPU_BUDGET);
        assert(scan.flags & CPU_FLAG_OF);
        assert(scan.reg[DI] == 0x403 && scan.reg[CX] == 3);
        scan.ip = COM_ENTRY;
        scan.reg[DI] = 0xffff;
        Cpu before = scan;
        assert(step(&scan, com_map) == CPU_MEMORY);
        check_cpu(&scan, &before);
    }
    word_copy();
    direction_and_movsb();
    empty_repeat_unmapped(0xf3, 0xa5);
    directional_stosb();
    stosb_wrap();
    stosb_budget();
    loaded_es_stosb();
    stosb_alias_fetch();
    unsupported_stores();
    unsupported_repeat_followers(0xf3);
    unsupported_repeat_followers(0xf2);
    repe_scasw();
    word_stores();
    directional_rep_stosb();
    rep_stosb_clear();
    rep_stosb_wrap();
    rep_stosb_faults();
    rep_stosb_budget();
    rep_stosb_alias_fetch();
    single_scasb();
    repe_scasb();
    directional_repne_scasb();
    repne_scasb_flags();
    loaded_es_repne_scasb();
    repne_scasb_wrap();
    repne_scasb_limits();
    repne_scasb_resume();
    repne_scasb_redecode();
    directional_loads();
    load_wrap();
    load_faults();
    es_lodsw();
    lodsb_scope(0x2e, 0x1243);
    lodsb_scope(0x26, 0x1245);
    lodsb_scope(0x36, 0x1253);
    cs_lodsb();
    loaded_es_lodsb();
    lodsb_override_wrap(0x26);
    lodsb_override_wrap(0x36);
    lodsb_prefix_faults(0x26);
    lodsb_prefix_faults(0x36);
    repeat_edges();
    repeat_wrap();
    backward_repeat();
    exchange_after_copy();
    convert_byte_to_word();
    convert_word_to_doubleword();
    register_exchanges();
    exchange_faults();
    exchange_memory_modrm(8);
    exchange_memory_modrm(16);
    exchange_byte_memory();
    exchange_memory_retry();
    exchange_memory_wrap();
    exchange_memory_budget();
    exchange_memory_alias();
    unsupported_word_prefixes(0x86, 0x05);
    unsupported_word_prefixes(0x87, 0x06);
    repeat_budget();
    repeat_faults();
    mapping_edges();
    relocated_call();
    memset(segment, 0, sizeof segment);
    assert(guest_write16(&full, 0, 0x0101, 0x1234));
    assert(segment[0x0101] == 0x34 && segment[0x0102] == 0x12);
    assert(guest_read16(&full, 0, 0x0101, &cpu.reg[AX]));
    assert(cpu.reg[AX] == 0x1234);
    assert(!guest_read16(&full, 0, 0xffff, &cpu.reg[AX]));
    assert(guest_write8(&full, 0, 0xffff, 0xaa));
    assert(segment[0xffff] == 0xaa);

    /* Immediate starts at an odd offset: no guest word is a host word. */
    memset(segment, 0, sizeof segment);
    memcpy(segment + COM_ENTRY, "\272\064\022\315\041\266\253\315\020"
           "\262\315\315\040\364", 14);
    memset(&cpu, 0, sizeof cpu);
    cpu.ip = COM_ENTRY;
    cpu.flags = 0x0ad7;
    cpu.ds = 0x1234;
    budget = 20;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert(cpu.ip == COM_ENTRY + 5 && value == 0x21 && cpu.reg[DX] == 0x1234);
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert(cpu.ip == COM_ENTRY + 9 && value == 0x10 && cpu.reg[DX] == 0xab34);
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert(cpu.ip == COM_ENTRY + 13 && value == 0x20 && cpu.reg[DX] == 0xabcd);
    assert(cpu.ds == 0x1234 && cpu.flags == 0x0ad7);
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_UNSUPPORTED);
    assert(cpu.ip == COM_ENTRY + 13 && value == 0xf4);

    /* ADD, INC and DEC preserve the carry flag correctly for INC/DEC. */
    memset(segment, 0, sizeof segment);
    memcpy(segment + COM_ENTRY, "\270\377\377\005\001\000\100\110\315\040", 10);
    memset(&cpu, 0, sizeof cpu);
    cpu.ip = COM_ENTRY;
    budget = 20;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert(cpu.reg[AX] == 0 && (cpu.flags & CPU_FLAG_CF));
    assert((cpu.flags & (CPU_FLAG_ZF | CPU_FLAG_SF | CPU_FLAG_OF)) == CPU_FLAG_ZF);

    /* AF and even parity come from the low result byte for byte arithmetic. */
    memset(segment, 0, sizeof segment);
    memcpy(segment + COM_ENTRY, "\260\017\004\001\315\040", 6);
    memset(&cpu, 0, sizeof cpu);
    cpu.ip = COM_ENTRY;
    budget = 10;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert((cpu.reg[AX] & 0xffu) == 0x10);
    assert((cpu.flags & CPU_FLAG_AF) && !(cpu.flags & CPU_FLAG_PF));
    memcpy(segment + COM_ENTRY, "\260\000\054\001\315\040", 6);
    memset(&cpu, 0, sizeof cpu);
    cpu.ip = COM_ENTRY;
    budget = 10;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert((cpu.reg[AX] & 0xffu) == 0xff);
    assert((cpu.flags & (CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_SF)) ==
           (CPU_FLAG_CF | CPU_FLAG_PF | CPU_FLAG_AF | CPU_FLAG_SF));

    /* ModR/M register and odd effective-address word accesses are explicit. */
    memset(segment, 0, sizeof segment);
    memcpy(segment + COM_ENTRY, "\270\003\000\273\000\002\276\002\000\001\100\001\315\040", 14);
    assert(guest_write16(&full, 0, 0x0203, 4));
    memset(&cpu, 0, sizeof cpu);
    cpu.ip = COM_ENTRY;
    budget = 30;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert(guest_read16(&full, cpu.ds, 0x0203, &cpu.reg[AX]) && cpu.reg[AX] == 7);

    segment[COM_ENTRY] = 0x46; /* mod=01, reg=0, r/m=BP, disp8=-2 */
    segment[COM_ENTRY + 1] = 0xfe;
    memset(&cpu, 0, sizeof cpu);
    cpu.reg[BP] = 0x0200;
    {
        GuestMemory memory = limited(full, COM_ENTRY + 2);
        CpuModRm modrm;
        uint16_t ip = COM_ENTRY;
        assert(cpu_decode_modrm(&cpu, &memory, &ip, &modrm) == CPU_OK);
        assert(modrm.is_memory && modrm.uses_ss && modrm.offset == 0x01fe);
        assert(ip == COM_ENTRY + 2);
    }

    /* PUSH/POP and near CALL/RET use the bounded SS:SP stack. */
    memset(segment, 0, sizeof segment);
    memcpy(segment + COM_ENTRY, "\270\064\022\120\133\350\002\000\315\040\103\303", 12);
    memset(&cpu, 0, sizeof cpu);
    cpu.ip = COM_ENTRY;
    cpu.reg[SP] = 0xfffe;
    budget = 30;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_INT);
    assert(cpu.reg[BX] == 0x1235 && cpu.reg[SP] == 0xfffe);

    /* Control-flow targets are checked and loops cannot consume the host. */
    memset(segment, 0, sizeof segment);
    memcpy(segment + COM_ENTRY, "\353\376", 2);
    memset(&cpu, 0, sizeof cpu);
    cpu.ip = COM_ENTRY;
    budget = 4;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_BUDGET);
    assert(budget == 0 && cpu.ip == COM_ENTRY);
    /* Jump into untouched zeros: 00 00 is ADD [BX+SI],AL, not a fetch fault. */
    segment[COM_ENTRY + 1] = 0x7f;
    cpu.reg[AX] = 1;
    budget = 4;
    assert(cpu_run(&cpu, &full, &budget, &value) == CPU_BUDGET);
    assert(!budget && cpu.ip == 0x187 && segment[0] == 3);
    memcpy(segment + COM_ENTRY, "\270\001", 2);
    cpu.ip = COM_ENTRY;
    cpu.reg[AX] = 0xffff;
    assert(step(&cpu, full) == CPU_BUDGET);
    assert(cpu.ip == COM_ENTRY + 3 && cpu.reg[AX] == 1);
    return 0;
}
