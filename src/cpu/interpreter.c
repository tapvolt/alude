#include "cpu.h"

enum { DEFINED_FLAGS = 0x0fd5u }; /* Includes TF, excludes reserved image bits. */
enum { AH_STATUS_MASK = CPU_FLAG_SF | CPU_FLAG_ZF | CPU_FLAG_AF | CPU_FLAG_PF | CPU_FLAG_CF };

static uint16_t live_flags(uint16_t image)
{
    return (image & DEFINED_FLAGS) | 2u;
}

static int fetch_byte(const GuestMemory *memory, uint16_t cs, uint16_t *ip, uint8_t *value)
{
    const uint8_t *p;
    if (!guest_borrow(memory, cs, *ip, 1, &p))
        return 0;
    *value = p[0];
    *ip = (uint16_t)(*ip + 1u);
    return 1;
}

static int fetch_word(const GuestMemory *memory, uint16_t cs, uint16_t *ip, uint16_t *value)
{
    const uint8_t *p;
    if (!guest_borrow(memory, cs, *ip, 2, &p))
        return 0;
    *value = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
    *ip = (uint16_t)(*ip + 2u);
    return 1;
}

static uint8_t reg8(const Cpu *cpu, unsigned index)
{
    uint16_t word = cpu->reg[index & 3u];
    return (uint8_t)((index & 4u) ? word >> 8 : word);
}

static void set_reg8(Cpu *cpu, unsigned index, uint8_t value)
{
    uint16_t *word = &cpu->reg[index & 3u];
    if (index & 4u)
        *word = (uint16_t)((*word & 0x00ffu) | ((uint16_t)value << 8));
    else
        *word = (uint16_t)((*word & 0xff00u) | value);
}

static int parity_even(uint8_t value)
{
    value ^= (uint8_t)(value >> 4);
    value ^= (uint8_t)(value >> 2);
    value ^= (uint8_t)(value >> 1);
    return !(value & 1u);
}

static void set_flags(Cpu *cpu, unsigned result, unsigned bits,
                      int carry, int auxiliary, int overflow)
{
    unsigned sign = 1u << (bits - 1u);
    unsigned mask = (1u << bits) - 1u;
    uint16_t flags = (uint16_t)(cpu->flags & ~(CPU_FLAG_CF | CPU_FLAG_PF |
                                                CPU_FLAG_AF | CPU_FLAG_ZF |
                                                CPU_FLAG_SF | CPU_FLAG_OF));
    result &= mask;
    if (carry)
        flags |= CPU_FLAG_CF;
    if (parity_even((uint8_t)result))
        flags |= CPU_FLAG_PF;
    if (auxiliary)
        flags |= CPU_FLAG_AF;
    if (!result)
        flags |= CPU_FLAG_ZF;
    if (result & sign)
        flags |= CPU_FLAG_SF;
    if (overflow)
        flags |= CPU_FLAG_OF;
    cpu->flags = flags;
}

/* Pass the full sum (including carry-in), but the original operands for AF/OF. */
static void flags_add(Cpu *cpu, unsigned a, unsigned b, uint32_t sum,
                      unsigned bits, int preserve_cf)
{
    unsigned mask = (1u << bits) - 1u;
    unsigned sign = 1u << (bits - 1u);
    int carry = preserve_cf ? (cpu->flags & CPU_FLAG_CF) : sum > mask;
    int auxiliary = ((a ^ b ^ sum) & 0x10u) != 0;
    int overflow = ((~(a ^ b) & (a ^ sum) & sign) != 0);
    set_flags(cpu, sum, bits, carry, auxiliary, overflow);
}

static void flags_sub(Cpu *cpu, unsigned a, unsigned b, unsigned result,
                      unsigned bits, int preserve_cf)
{
    unsigned mask = (1u << bits) - 1u;
    unsigned sign = 1u << (bits - 1u);
    int carry = (a & mask) < (b & mask);
    int auxiliary = ((a ^ b ^ result) & 0x10u) != 0;
    int overflow = (((a ^ b) & (a ^ result) & sign) != 0);
    uint16_t old_cf = (uint16_t)(cpu->flags & CPU_FLAG_CF);
    set_flags(cpu, result, bits, carry, auxiliary, overflow);
    if (preserve_cf)
        cpu->flags = (uint16_t)((cpu->flags & ~CPU_FLAG_CF) | old_cf);
}

static uint8_t adjust_byte(Cpu *cpu, unsigned value, int decrement)
{
    if (decrement) {
        uint8_t result = (uint8_t)(value - 1u);
        flags_sub(cpu, value, 1, result, 8, 1);
        return result;
    }
    unsigned result = value + 1u;
    flags_add(cpu, value, 1, result, 8, 1);
    return (uint8_t)result;
}

static unsigned sbb_result(Cpu *cpu, unsigned a, unsigned b, unsigned bits)
{
    unsigned borrow = cpu->flags & CPU_FLAG_CF;
    unsigned result = a - b - borrow;
    /* Keep the original operands for AF and OF even if b + CF wraps. */
    flags_sub(cpu, a, b, result, bits, 0);
    if (borrow && a == b)
        cpu->flags |= CPU_FLAG_CF;
    return result;
}

static void flags_logic(Cpu *cpu, unsigned result, unsigned bits)
{
    /* Intel defines AF as undefined here; the reference interpreter clears it. */
    set_flags(cpu, result, bits, 0, 0, 0);
}

CpuStop cpu_decode_modrm(const Cpu *cpu, const GuestMemory *memory,
                         uint16_t *ip, CpuModRm *modrm)
{
    uint8_t byte;
    unsigned mod, rm;
    uint16_t base = 0;
    int16_t displacement = 0;
    if (!cpu || !ip || !modrm || !fetch_byte(memory, cpu->cs, ip, &byte))
        return CPU_FETCH;
    mod = byte >> 6;
    modrm->reg = (byte >> 3) & 7u;
    rm = byte & 7u;
    modrm->rm = (uint8_t)rm;
    modrm->is_memory = mod != 3u;
    modrm->uses_ss = 0;
    modrm->offset = 0;
    if (mod == 3u)
        return CPU_OK;
    if (mod == 0u && rm == 6u) {
        if (!fetch_word(memory, cpu->cs, ip, &modrm->offset))
            return CPU_FETCH;
        return CPU_OK;
    }
    switch (rm) {
    case 0: base = (uint16_t)(cpu->reg[BX] + cpu->reg[SI]); break;
    case 1: base = (uint16_t)(cpu->reg[BX] + cpu->reg[DI]); break;
    case 2: base = (uint16_t)(cpu->reg[BP] + cpu->reg[SI]); modrm->uses_ss = 1; break;
    case 3: base = (uint16_t)(cpu->reg[BP] + cpu->reg[DI]); modrm->uses_ss = 1; break;
    case 4: base = cpu->reg[SI]; break;
    case 5: base = cpu->reg[DI]; break;
    case 6: base = cpu->reg[BP]; modrm->uses_ss = 1; break;
    default: base = cpu->reg[BX]; break;
    }
    if (mod == 1u) {
        if (!fetch_byte(memory, cpu->cs, ip, &byte))
            return CPU_FETCH;
        displacement = (int8_t)byte;
    } else if (mod == 2u) {
        uint16_t word;
        if (!fetch_word(memory, cpu->cs, ip, &word))
            return CPU_FETCH;
        displacement = (int16_t)word;
    }
    modrm->offset = (uint16_t)(base + (uint16_t)displacement);
    return CPU_OK;
}

static CpuStop read_rm(const Cpu *cpu, const GuestMemory *memory, GuestDataMode mode,
                       const CpuModRm *modrm, unsigned bits, unsigned *value)
{
    uint8_t byte;
    uint16_t word;
    if (!modrm->is_memory) {
        *value = bits == 8u ? reg8(cpu, modrm->rm) : cpu->reg[modrm->rm];
        return CPU_OK;
    }
    uint16_t segment = modrm->uses_ss ? cpu->ss : cpu->ds;
    if (bits == 8u) {
        if (!guest_data8(memory, mode, segment, modrm->offset, &byte))
            return CPU_MEMORY;
        *value = byte;
    } else {
        if (!guest_data16(memory, mode, segment, modrm->offset, &word))
            return CPU_MEMORY;
        *value = word;
    }
    return CPU_OK;
}

static CpuStop write_rm(Cpu *cpu, GuestMemory *memory, const CpuModRm *modrm,
                        unsigned bits, unsigned value)
{
    if (!modrm->is_memory) {
        if (bits == 8u)
            set_reg8(cpu, modrm->rm, (uint8_t)value);
        else
            cpu->reg[modrm->rm] = (uint16_t)value;
        return CPU_OK;
    }
    uint16_t segment = modrm->uses_ss ? cpu->ss : cpu->ds;
    if (bits == 8u)
        return guest_write8(memory, segment, modrm->offset, (uint8_t)value) ? CPU_OK : CPU_MEMORY;
    return guest_write16(memory, segment, modrm->offset, (uint16_t)value) ? CPU_OK : CPU_MEMORY;
}

static unsigned read_reg(const Cpu *cpu, unsigned index, unsigned bits)
{
    return bits == 8u ? reg8(cpu, index) : cpu->reg[index];
}

static void write_reg(Cpu *cpu, unsigned index, unsigned bits, unsigned value)
{
    if (bits == 8u)
        set_reg8(cpu, index, (uint8_t)value);
    else
        cpu->reg[index] = (uint16_t)value;
}

static void rotate_one(Cpu *cpu, unsigned dest, unsigned bits, unsigned operation)
{
    unsigned source = read_reg(cpu, dest, bits);
    unsigned sign = 1u << (bits - 1u);
    int right = operation == 1;
    unsigned incoming = operation == 2 ? (cpu->flags & CPU_FLAG_CF) : source >> (bits - 1u);
    unsigned result = right ? (source >> 1) | ((source & 1u) ? sign : 0)
                            : (source << 1) | incoming;
    write_reg(cpu, dest, bits, result);
    cpu->flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
    if (right ? (source & 1u) : (source & sign))
        cpu->flags |= CPU_FLAG_CF;
    /* ROL and RCL compare the new sign with carry. ROR compares the top two result bits. */
    if ((result ^ source) & sign)
        cpu->flags |= CPU_FLAG_OF;
}

static void rcr_one(Cpu *cpu, unsigned dest, unsigned bits)
{
    unsigned source = read_reg(cpu, dest, bits);
    unsigned sign = 1u << (bits - 1u);
    unsigned result = (source >> 1) | ((cpu->flags & CPU_FLAG_CF) ? sign : 0);
    write_reg(cpu, dest, bits, result);
    cpu->flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
    if (source & 1u)
        cpu->flags |= CPU_FLAG_CF;
    if ((result ^ (result << 1)) & sign)
        cpu->flags |= CPU_FLAG_OF;
}

static void sar_word(Cpu *cpu, unsigned dest, unsigned count)
{
    if (!count)
        return;

    /* After 16 shifts the word and carry both contain only the original sign. */
    uint32_t extended = cpu->reg[dest];
    if (extended & 0x8000u)
        extended |= 0xffff0000u;
    if (count > 16)
        count = 16;
    uint16_t result = (uint16_t)(extended >> count);
    unsigned carry = (extended >> (count - 1u)) & 1u;
    cpu->reg[dest] = result;
    set_flags(cpu, result, 16, carry, 0, 0);
}

static unsigned shift_result(Cpu *cpu, uint32_t word, unsigned bits, unsigned count, int right)
{
    unsigned result = 0, carry = 0;
    int overflow = 0;
    if (!count)
        return word;

    /* After a full width only the last bit out remains. */
    if (count <= bits) {
        if (right) {
            result = word >> count;
            carry = (word >> (count - 1u)) & 1u;
            overflow = count == 1 && (word & (1u << (bits - 1u)));
        } else {
            result = (word << count) & ((1u << bits) - 1u);
            carry = (word >> (bits - count)) & 1u;
            overflow = count == 1 && (result >> (bits - 1u)) != carry;
        }
    }
    set_flags(cpu, result, bits, carry, 0, overflow);
    return result;
}

static uint16_t adc_result(Cpu *cpu, unsigned destination, unsigned source, unsigned bits)
{
    uint32_t sum = (uint32_t)destination + source + (cpu->flags & CPU_FLAG_CF);
    flags_add(cpu, destination, source, sum, bits, 0);
    return (uint16_t)sum;
}

static void exchange_regs(Cpu *cpu, unsigned a, unsigned b, unsigned bits)
{
    unsigned left = read_reg(cpu, a, bits);
    unsigned right = read_reg(cpu, b, bits);
    write_reg(cpu, a, bits, right);
    write_reg(cpu, b, bits, left);
}

static int condition(const Cpu *cpu, unsigned code)
{
    int cf = (cpu->flags & CPU_FLAG_CF) != 0;
    int pf = (cpu->flags & CPU_FLAG_PF) != 0;
    int zf = (cpu->flags & CPU_FLAG_ZF) != 0;
    int sf = (cpu->flags & CPU_FLAG_SF) != 0;
    int of = (cpu->flags & CPU_FLAG_OF) != 0;
    switch (code & 15u) {
    case 0: return of;
    case 1: return !of;
    case 2: return cf;
    case 3: return !cf;
    case 4: return zf;
    case 5: return !zf;
    case 6: return cf || zf;
    case 7: return !cf && !zf;
    case 8: return sf;
    case 9: return !sf;
    case 10: return pf;
    case 11: return !pf;
    case 12: return sf != of;
    case 13: return sf == of;
    case 14: return zf || sf != of;
    default: return !zf && sf == of;
    }
}

static int set_target(const GuestMemory *memory, Cpu *cpu, uint16_t target)
{
    if (!guest_mapped(memory, cpu->cs, target))
        return 0;
    cpu->ip = target;
    return 1;
}

static CpuStop movs(Cpu *cpu, GuestMemory *memory, int width, GuestDataMode mode)
{
    int delta = (cpu->flags & CPU_FLAG_DF) ? -width : width;
    if (width == 2) {
        uint16_t word;
        if (!guest_data16(memory, mode, cpu->ds, cpu->reg[SI], &word) ||
            !guest_write16(memory, cpu->es, cpu->reg[DI], word))
            return CPU_MEMORY;
    } else {
        uint8_t byte;
        if (!guest_data8(memory, mode, cpu->ds, cpu->reg[SI], &byte) ||
            !guest_write8(memory, cpu->es, cpu->reg[DI], byte))
            return CPU_MEMORY;
    }
    cpu->reg[SI] = (uint16_t)(cpu->reg[SI] + delta);
    cpu->reg[DI] = (uint16_t)(cpu->reg[DI] + delta);
    return CPU_OK;
}

static CpuStop stos(Cpu *cpu, GuestMemory *memory, int width)
{
    uint16_t di = cpu->reg[DI];
    int delta = (cpu->flags & CPU_FLAG_DF) ? -width : width;
    int ok = width == 2 ? guest_write16(memory, cpu->es, di, cpu->reg[AX])
                        : guest_write8(memory, cpu->es, di, reg8(cpu, AX));
    if (!ok)
        return CPU_MEMORY;
    cpu->reg[DI] = (uint16_t)(di + delta);
    return CPU_OK;
}

static CpuStop scasw(Cpu *cpu, const GuestMemory *memory, GuestDataMode mode)
{
    uint16_t word;
    uint16_t di = cpu->reg[DI];
    if (!guest_data16(memory, mode, cpu->es, di, &word))
        return CPU_MEMORY;
    unsigned ax = cpu->reg[AX];
    flags_sub(cpu, ax, word, ax - word, 16, 0);
    cpu->reg[DI] = (uint16_t)(di + ((cpu->flags & CPU_FLAG_DF) ? -2 : 2));
    return CPU_OK;
}

static CpuStop scasb(Cpu *cpu, const GuestMemory *memory, GuestDataMode mode)
{
    uint16_t di = cpu->reg[DI];
    unsigned al = reg8(cpu, AX);
    uint8_t byte;
    if (!guest_data8(memory, mode, cpu->es, di, &byte))
        return CPU_MEMORY;
    flags_sub(cpu, al, byte, al - byte, 8, 0);
    cpu->reg[DI] = (uint16_t)(di + ((cpu->flags & CPU_FLAG_DF) ? -1 : 1));
    return CPU_OK;
}

static CpuStop cmpsb(Cpu *cpu, const GuestMemory *memory, GuestDataMode mode)
{
    uint16_t si = cpu->reg[SI], di = cpu->reg[DI];
    int delta = (cpu->flags & CPU_FLAG_DF) ? -1 : 1;
    uint8_t source, dest;
    if (!guest_data8(memory, mode, cpu->ds, si, &source) ||
        !guest_data8(memory, mode, cpu->es, di, &dest))
        return CPU_MEMORY;
    flags_sub(cpu, source, dest, source - dest, 8, 0);
    cpu->reg[SI] = (uint16_t)(si + delta);
    cpu->reg[DI] = (uint16_t)(di + delta);
    return CPU_OK;
}

static CpuStop lods(Cpu *cpu, const GuestMemory *memory, uint16_t segment, int width, GuestDataMode mode)
{
    uint16_t si = cpu->reg[SI];
    int delta = (cpu->flags & CPU_FLAG_DF) ? -width : width;
    if (width == 1) {
        uint8_t byte;
        if (!guest_data8(memory, mode, segment, si, &byte))
            return CPU_MEMORY;
        set_reg8(cpu, AX, byte);
    } else {
        uint16_t word;
        if (!guest_data16(memory, mode, segment, si, &word))
            return CPU_MEMORY;
        cpu->reg[AX] = word;
    }
    cpu->reg[SI] = (uint16_t)(si + delta);
    return CPU_OK;
}

static CpuStop push_word(Cpu *cpu, GuestMemory *memory, uint16_t value)
{
    uint16_t offset = (uint16_t)(cpu->reg[SP] - 2u);
    if (!guest_write16(memory, cpu->ss, offset, value))
        return CPU_MEMORY;
    cpu->reg[SP] = offset;
    return CPU_OK;
}

CpuStop cpu_enter_interrupt(Cpu *cpu, GuestMemory *memory, uint16_t cs, uint16_t ip)
{
    uint16_t sp = cpu->reg[SP];
    uint16_t flags = (cpu->flags & DEFINED_FLAGS) | 0xf002u;
    uint8_t *flags_word, *cs_word, *ip_word;
    /* Validate the target before any overlapping stack writes. */
    if (!guest_mapped(memory, cs, ip)) {
        cpu->ip = (uint16_t)(cpu->ip - 2u);
        return CPU_FETCH;
    }
    if (!guest_borrow_mut(memory, cpu->ss, (uint16_t)(sp - 2u), 2, &flags_word) ||
        !guest_borrow_mut(memory, cpu->ss, (uint16_t)(sp - 4u), 2, &cs_word) ||
        !guest_borrow_mut(memory, cpu->ss, (uint16_t)(sp - 6u), 2, &ip_word)) {
        cpu->ip = (uint16_t)(cpu->ip - 2u);
        return CPU_MEMORY;
    }
    flags_word[0] = (uint8_t)flags;
    flags_word[1] = (uint8_t)(flags >> 8);
    cs_word[0] = (uint8_t)cpu->cs;
    cs_word[1] = (uint8_t)(cpu->cs >> 8);
    ip_word[0] = (uint8_t)cpu->ip;
    ip_word[1] = (uint8_t)(cpu->ip >> 8);
    cpu->reg[SP] = (uint16_t)(sp - 6u);
    cpu->flags &= ~(CPU_FLAG_IF | CPU_FLAG_TF);
    cpu->cs = cs;
    cpu->ip = ip;
    return CPU_OK;
}

static CpuStop call_near(Cpu *cpu, GuestMemory *memory, uint16_t target)
{
    uint16_t return_ip = cpu->ip;
    if (!set_target(memory, cpu, target))
        return CPU_FETCH;
    return push_word(cpu, memory, return_ip);
}

static CpuStop call_relative(Cpu *cpu, GuestMemory *memory)
{
    uint16_t displacement;
    if (!fetch_word(memory, cpu->cs, &cpu->ip, &displacement))
        return CPU_FETCH;
    return call_near(cpu, memory, (uint16_t)(cpu->ip + displacement));
}

static CpuStop push_operand(Cpu *cpu, GuestMemory *memory, uint16_t word, int is_sp)
{
    /* Both encodings of 8086 PUSH SP save the decremented value. */
    return push_word(cpu, memory, is_sp ? (uint16_t)(word - 2u) : word);
}

static CpuStop pop_memory(Cpu *cpu, GuestMemory *memory, uint16_t segment, uint16_t offset)
{
    uint16_t word;
    /* Snapshot the stack word before a possibly overlapping store. */
    if (!guest_read16(memory, cpu->ss, cpu->reg[SP], &word) ||
        !guest_write16(memory, segment, offset, word))
        return CPU_MEMORY;
    cpu->reg[SP] = (uint16_t)(cpu->reg[SP] + 2u);
    return CPU_OK;
}

static CpuStop pop_word(Cpu *cpu, const GuestMemory *memory, uint16_t *value)
{
    uint16_t offset = cpu->reg[SP];
    if (!guest_read16(memory, cpu->ss, offset, value))
        return CPU_MEMORY;
    cpu->reg[SP] = (uint16_t)(offset + 2u);
    return CPU_OK;
}

static CpuStop transfer_far(Cpu *cpu, GuestMemory *memory, uint16_t segment,
                            uint16_t offset, int call)
{
    if (!guest_mapped(memory, segment, offset))
        return CPU_FETCH;
    if (call) {
        /* Both words must fit before either push, even if the stack overlaps the source. */
        uint16_t saved_cs = (uint16_t)(cpu->reg[SP] - 2u);
        uint16_t saved_ip = (uint16_t)(saved_cs - 2u);
        uint8_t *cs_word, *ip_word;
        if (!guest_borrow_mut(memory, cpu->ss, saved_cs, 2, &cs_word) ||
            !guest_borrow_mut(memory, cpu->ss, saved_ip, 2, &ip_word))
            return CPU_MEMORY;
        cs_word[0] = (uint8_t)cpu->cs;
        cs_word[1] = (uint8_t)(cpu->cs >> 8);
        ip_word[0] = (uint8_t)cpu->ip;
        ip_word[1] = (uint8_t)(cpu->ip >> 8);
        cpu->reg[SP] = saved_ip;
    }
    cpu->cs = segment;
    cpu->ip = offset;
    return CPU_OK;
}

static CpuStop read_far_pointer(const GuestMemory *memory, const CpuModRm *modrm,
                                uint16_t source, uint16_t *offset, uint16_t *segment)
{
    if (!modrm->is_memory)
        return CPU_UNSUPPORTED;
    if (modrm->offset > 0xfffc ||
        !guest_read16(memory, source, modrm->offset, offset) ||
        !guest_read16(memory, source, modrm->offset + 2u, segment))
        return CPU_MEMORY;
    return CPU_OK;
}

static CpuStop load_far_pointer(Cpu *cpu, const GuestMemory *memory, const CpuModRm *modrm,
                                uint16_t source, uint16_t *destination)
{
    uint16_t offset, segment;
    CpuStop stop = read_far_pointer(memory, modrm, source, &offset, &segment);
    if (stop != CPU_OK)
        return stop;
    cpu->reg[modrm->reg] = offset;
    *destination = segment;
    return CPU_OK;
}

static CpuStop test_word_immediate(Cpu *cpu, const GuestMemory *memory, GuestDataMode mode,
                                   const CpuModRm *modrm, uint16_t segment)
{
    uint16_t mask, source;
    if (!fetch_word(memory, cpu->cs, &cpu->ip, &mask))
        return CPU_FETCH;
    if (modrm->is_memory) {
        if (!guest_data16(memory, mode, segment, modrm->offset, &source))
            return CPU_MEMORY;
    } else {
        source = cpu->reg[modrm->rm];
    }
    flags_logic(cpu, source & mask, 16);
    return CPU_OK;
}

static CpuStop test_byte_immediate(Cpu *cpu, const GuestMemory *memory, GuestDataMode mode,
                                   const CpuModRm *modrm, uint16_t segment)
{
    uint8_t mask, source;
    if (!fetch_byte(memory, cpu->cs, &cpu->ip, &mask))
        return CPU_FETCH;
    if (modrm->is_memory) {
        if (!guest_data8(memory, mode, segment, modrm->offset, &source))
            return CPU_MEMORY;
    } else {
        source = reg8(cpu, modrm->rm);
    }
    flags_logic(cpu, source & mask, 8);
    return CPU_OK;
}

static CpuStop direct_move(Cpu *cpu, GuestMemory *memory, GuestDataMode mode,
                           uint16_t segment, uint8_t op)
{
    uint16_t offset;
    if (!fetch_word(memory, cpu->cs, &cpu->ip, &offset))
        return CPU_FETCH;
    int ok;
    if (op == 0xa0) {
        uint8_t byte;
        if (!guest_data8(memory, mode, segment, offset, &byte))
            return CPU_MEMORY;
        set_reg8(cpu, AX, byte);
        return CPU_OK;
    }
    if (op == 0xa1)
        ok = guest_data16(memory, mode, segment, offset, &cpu->reg[AX]);
    else if (op == 0xa2)
        ok = guest_write8(memory, segment, offset, reg8(cpu, AX));
    else
        ok = guest_write16(memory, segment, offset, cpu->reg[AX]);
    return ok ? CPU_OK : CPU_MEMORY;
}

static CpuStop adjust_memory_word(Cpu *cpu, GuestMemory *memory, uint16_t segment,
                                  uint16_t offset, int decrement)
{
    uint16_t operand;
    if (!guest_read16(memory, segment, offset, &operand))
        return CPU_MEMORY;
    unsigned result = decrement ? (operand - 1u) & 0xffffu : operand + 1u;
    if (!guest_write16(memory, segment, offset, (uint16_t)result))
        return CPU_MEMORY;
    if (decrement)
        flags_sub(cpu, operand, 1, result, 16, 1);
    else
        flags_add(cpu, operand, 1, result, 16, 1);
    return CPU_OK;
}

static void multiply_word(Cpu *cpu, unsigned source, int signed_product)
{
    /* Snapshot both factors before writing either half, including IMUL DX. */
    uint32_t left = cpu->reg[AX], right = source;
    int negative = 0;
    if (signed_product) {
        negative = ((left ^ right) & 0x8000u) != 0;
        if (left & 0x8000u)
            left = 0x10000u - left;
        if (right & 0x8000u)
            right = 0x10000u - right;
    }
    uint32_t product = left * right;
    if (negative)
        product = 0u - product;
    cpu->reg[AX] = (uint16_t)product;
    cpu->reg[DX] = (uint16_t)(product >> 16);
    uint16_t extension = signed_product && (product & 0x8000u) ? 0xffffu : 0;
    cpu->flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
    if (cpu->reg[DX] != extension)
        cpu->flags |= CPU_FLAG_CF | CPU_FLAG_OF;
}

static CpuStop divide_word(Cpu *cpu, unsigned source)
{
    uint16_t high = cpu->reg[DX];
    /* DX >= divisor includes zero and every quotient over 16 bits. */
    if (high >= source)
        return CPU_DIVIDE_ERROR;
    uint32_t dividend = ((uint32_t)high << 16) | cpu->reg[AX];
    cpu->reg[AX] = (uint16_t)(dividend / source);
    cpu->reg[DX] = (uint16_t)(dividend % source);
    return CPU_OK;
}

static CpuStop divide_signed_word(Cpu *cpu, uint16_t source)
{
    /* Form unsigned magnitudes so even 80000000h / FFFFh is well-defined. */
    uint32_t dividend = ((uint32_t)cpu->reg[DX] << 16) | cpu->reg[AX];
    int negative = (cpu->reg[DX] & 0x8000u) != 0;
    int divisor_negative = (source & 0x8000u) != 0;
    int quotient_negative = negative != divisor_negative;
    uint32_t magnitude = negative ? 0u - dividend : dividend;
    uint32_t divisor = divisor_negative ? 0x10000u - source : source;
    if (!divisor)
        return CPU_DIVIDE_ERROR;
    uint32_t quotient = magnitude / divisor;
    if (quotient > (quotient_negative ? 0x8000u : 0x7fffu))
        return CPU_DIVIDE_ERROR;
    uint32_t remainder = magnitude % divisor;
    cpu->reg[AX] = (uint16_t)(quotient_negative ? 0u - quotient : quotient);
    cpu->reg[DX] = (uint16_t)(negative ? 0u - remainder : remainder);
    return CPU_OK;
}

static CpuStop word_source(Cpu *cpu, GuestMemory *memory, GuestDataMode mode,
                           uint16_t segment, uint8_t next, CpuModRm modrm)
{
    uint16_t word;
    if (!modrm.is_memory) {
        if (next != 0x39) /* Only CMP r/m16,r16 accepts a redundant ES override. */
            return CPU_UNSUPPORTED;
        word = cpu->reg[modrm.rm];
    } else if (!guest_data16(memory, mode, segment, modrm.offset, &word)) {
        return CPU_MEMORY;
    }
    if (next == 0x39) { /* CMP r/m16,r16 */
        unsigned source = cpu->reg[modrm.reg];
        flags_sub(cpu, word, source, word - source, 16, 0);
        return CPU_OK;
    }
    if (next == 0x03) { /* ADD r16,m16 */
        unsigned destination = cpu->reg[modrm.reg];
        uint32_t sum = (uint32_t)destination + word;
        flags_add(cpu, destination, word, sum, 16, 0);
        word = (uint16_t)sum;
    } else if (next == 0x13) { /* ADC r16,m16 */
        word = adc_result(cpu, cpu->reg[modrm.reg], word, 16);
    } else if (next == 0x0b) {
        word |= cpu->reg[modrm.reg];
        flags_logic(cpu, word, 16);
    } else if (next == 0x2b || next == 0x3b) {
        unsigned destination = cpu->reg[modrm.reg];
        unsigned result = destination - word;
        flags_sub(cpu, destination, word, result, 16, 0);
        if (next == 0x3b) /* CMP changes only flags. */
            return CPU_OK;
        word = (uint16_t)result;
    }
    cpu->reg[modrm.reg] = word;
    return CPU_OK;
}

static CpuStop ds_word_logic(Cpu *cpu, GuestMemory *memory, const CpuModRm *modrm,
                             uint8_t opcode)
{
    uint16_t source, word;
    if (opcode == 0x81) {
        if (!fetch_word(memory, cpu->cs, &cpu->ip, &source))
            return CPU_FETCH;
        if (modrm->reg != 4)
            return CPU_UNSUPPORTED;
    } else if (opcode == 0x09 || opcode == 0x21) {
        source = cpu->reg[modrm->reg];
    } else {
        return CPU_UNSUPPORTED;
    }
    if (!modrm->is_memory)
        return CPU_UNSUPPORTED;
    if (!guest_read16(memory, cpu->ds, modrm->offset, &word))
        return CPU_MEMORY;
    uint16_t result = opcode == 0x09 ? word | source : word & source;
    if (!guest_write16(memory, cpu->ds, modrm->offset, result))
        return CPU_MEMORY;
    flags_logic(cpu, result, 16);
    return CPU_OK;
}

static CpuStop store_immediate_word(Cpu *cpu, GuestMemory *memory, uint16_t segment,
                                    const CpuModRm *modrm)
{
    uint16_t source;
    if (!fetch_word(memory, cpu->cs, &cpu->ip, &source))
        return CPU_FETCH;
    if (!modrm->is_memory || modrm->reg != 0)
        return CPU_UNSUPPORTED;
    return guest_write16(memory, segment, modrm->offset, source)
        ? CPU_OK : CPU_MEMORY;
}

static CpuStop es_or_ss_override(Cpu *cpu, GuestMemory *memory, uint8_t prefix, GuestDataMode mode)
{
    uint8_t next;
    CpuModRm modrm;
    if (!fetch_byte(memory, cpu->cs, &cpu->ip, &next))
        return CPU_FETCH;
    if (prefix == 0x36 && next == 0x0e) /* Redundant SS override on PUSH CS */
        return push_word(cpu, memory, cpu->cs);
    if (prefix == 0x26 && next == 0xad)
        return lods(cpu, memory, cpu->es, 2, mode);
    if (next == 0xac)
        return lods(cpu, memory, prefix == 0x36 ? cpu->ss : cpu->es, 1, mode);
    if (prefix == 0x36 && next == 0xf7) { /* DIV SS:m16 */
        uint16_t divisor;
        if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
            return CPU_FETCH;
        if (!modrm.is_memory || modrm.reg != 6)
            return CPU_UNSUPPORTED;
        if (!guest_data16(memory, mode, cpu->ss, modrm.offset, &divisor))
            return CPU_MEMORY;
        return divide_word(cpu, divisor);
    }
    if (next == 0x8b || next == 0x2b || next == 0x3b) { /* MOV, SUB or CMP r16 through SS or ES */
        if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
            return CPU_FETCH;
        return word_source(cpu, memory, mode, prefix == 0x36 ? cpu->ss : cpu->es, next, modrm);
    }
    if (next == 0x8e) { /* MOV ES from SS or ES, or DS from SS */
        if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
            return CPU_FETCH;
        int load_ds = prefix == 0x36 && modrm.reg == 3;
        if (!modrm.is_memory || (modrm.reg != 0 && !load_ds))
            return CPU_UNSUPPORTED;
        uint16_t source = prefix == 0x36 ? cpu->ss : cpu->es;
        uint16_t word;
        if (!guest_data16(memory, mode, source, modrm.offset, &word))
            return CPU_MEMORY;
        if (load_ds)
            cpu->ds = word;
        else
            cpu->es = word;
        return CPU_OK;
    }
    if (next == 0x88 || next == 0x89 || next == 0x8c) { /* Store a register through SS or ES */
        if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
            return CPU_FETCH;
        if (!modrm.is_memory)
            return CPU_UNSUPPORTED;
        uint16_t target = prefix == 0x36 ? cpu->ss : cpu->es;
        if (next == 0x88)
            return guest_write8(memory, target, modrm.offset, reg8(cpu, modrm.reg))
                ? CPU_OK : CPU_MEMORY;
        uint16_t source = cpu->reg[modrm.reg];
        if (next == 0x8c) {
            if (modrm.reg == 3)
                source = cpu->ds;
            else if (modrm.reg == (prefix == 0x36 ? 2 : 0))
                source = target;
            else
                return CPU_UNSUPPORTED;
        }
        return guest_write16(memory, target, modrm.offset, source) ? CPU_OK : CPU_MEMORY;
    }
    if (next == 0xc4 || (prefix == 0x36 && next == 0xc5)) { /* LES via SS or ES, LDS via SS */
        if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
            return CPU_FETCH;
        uint16_t source = prefix == 0x36 ? cpu->ss : cpu->es;
        return load_far_pointer(cpu, memory, &modrm, source, next == 0xc4 ? &cpu->es : &cpu->ds);
    }
    if (prefix == 0x36 && (next == 0xa0 || next == 0xa1 || next == 0xa3))
        return direct_move(cpu, memory, mode, cpu->ss, next);
    if (prefix == 0x26 && next >= 0xa0 && next <= 0xa3)
        return direct_move(cpu, memory, mode, cpu->es, next);
    if (next == 0x83 || next == 0x81) { /* CMP memory word */
        if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
            return CPU_FETCH;
        uint16_t word, immediate;
        if (next == 0x81) {
            if (!fetch_word(memory, cpu->cs, &cpu->ip, &immediate))
                return CPU_FETCH;
        } else {
            uint8_t byte;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                return CPU_FETCH;
            immediate = (uint16_t)(int16_t)(int8_t)byte;
        }
        if (!modrm.is_memory || modrm.reg != 7)
            return CPU_UNSUPPORTED;
        uint16_t source = prefix == 0x36 ? cpu->ss : cpu->es;
        if (!guest_data16(memory, mode, source, modrm.offset, &word))
            return CPU_MEMORY;
        flags_sub(cpu, word, immediate, word - immediate, 16, 0);
        return CPU_OK;
    }
    if ((prefix != 0x26 && next != 0xff && next != 0xc7 && next != 0xf6 && next != 0x8a) ||
        (next != 0x01 && next != 0x02 && next != 0x03 && next != 0x13 && next != 0x8a && next != 0xc7 &&
                           next != 0x80 &&
                           next != 0x38 && next != 0x39 && next != 0x3a &&
                           next != 0x0b &&
                           next != 0xc6 &&
                           next != 0xd1 && next != 0xf6 && next != 0xf7 && next != 0xfe && next != 0xff))
        return CPU_UNSUPPORTED;
    if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
        return CPU_FETCH;
    if (next == 0xd1) { /* SHL ES:m16,1 */
        uint8_t *word;
        if (!modrm.is_memory || modrm.reg != 4)
            return CPU_UNSUPPORTED;
        if (!guest_operand_mut(memory, cpu->es, modrm.offset, 2, &word))
            return CPU_MEMORY;
        /* Validate both bytes before changing either the operand or FLAGS. */
        unsigned source = word[0] | ((unsigned)word[1] << 8);
        unsigned result = shift_result(cpu, source, 16, 1, 0);
        word[0] = (uint8_t)result;
        word[1] = (uint8_t)(result >> 8);
        return CPU_OK;
    }
    if (next == 0xf6 || next == 0xf7) { /* Byte through ES or SS, word through ES */
        if (!modrm.is_memory || modrm.reg != 0)
            return CPU_UNSUPPORTED;
        if (next == 0xf7)
            return test_word_immediate(cpu, memory, mode, &modrm, cpu->es);
        return test_byte_immediate(cpu, memory, mode, &modrm, prefix == 0x36 ? cpu->ss : cpu->es);
    }
    if (next == 0xfe) { /* INC/DEC ES:m8 */
        uint8_t *target;
        if (!modrm.is_memory || modrm.reg > 1)
            return CPU_UNSUPPORTED;
        if (!guest_operand_mut(memory, cpu->es, modrm.offset, 1, &target))
            return CPU_MEMORY;
        *target = adjust_byte(cpu, *target, modrm.reg);
        return CPU_OK;
    }
    if (next == 0xff) { /* ES group 5 or SS memory INC/DEC/PUSH */
        uint16_t word;
        if (!modrm.is_memory || (prefix == 0x36 && modrm.reg > 1 && modrm.reg != 6))
            return CPU_UNSUPPORTED;
        uint16_t source = prefix == 0x36 ? cpu->ss : cpu->es;
        if (modrm.reg <= 1)
            return adjust_memory_word(cpu, memory, source, modrm.offset, modrm.reg);
        if (modrm.reg == 3) {
            uint16_t offset, segment;
            CpuStop stop = read_far_pointer(memory, &modrm, cpu->es, &offset, &segment);
            if (stop != CPU_OK)
                return stop;
            return transfer_far(cpu, memory, segment, offset, 1);
        }
        if (modrm.reg != 2 && modrm.reg != 6)
            return CPU_UNSUPPORTED;
        if (!guest_read16(memory, source, modrm.offset, &word))
            return CPU_MEMORY;
        return modrm.reg == 2 ? call_near(cpu, memory, word) : push_word(cpu, memory, word);
    }
    if (next == 0x03 || next == 0x13 || next == 0x0b || next == 0x39) {
        return word_source(cpu, memory, mode, cpu->es, next, modrm);
    }
    if (next == 0x02 || next == 0x8a) { /* ADD from ES or MOV from ES or SS */
        uint8_t byte;
        if (!modrm.is_memory)
            return CPU_UNSUPPORTED;
        uint16_t source = prefix == 0x36 ? cpu->ss : cpu->es;
        if (!guest_data8(memory, mode, source, modrm.offset, &byte))
            return CPU_MEMORY;
        if (next == 0x02) {
            unsigned destination = reg8(cpu, modrm.reg);
            unsigned sum = destination + byte;
            flags_add(cpu, destination, byte, sum, 8, 0);
            byte = (uint8_t)sum;
        }
        set_reg8(cpu, modrm.reg, byte);
        return CPU_OK;
    }
    if (next == 0xc6) { /* MOV ES:m8,imm8 */
        uint8_t source;
        if (!fetch_byte(memory, cpu->cs, &cpu->ip, &source))
            return CPU_FETCH;
        if (!modrm.is_memory || modrm.reg != 0)
            return CPU_UNSUPPORTED;
        return guest_write8(memory, cpu->es, modrm.offset, source)
            ? CPU_OK : CPU_MEMORY;
    }
    if (next == 0xc7)
        return store_immediate_word(cpu, memory, prefix == 0x36 ? cpu->ss : cpu->es, &modrm);
    if (next == 0x01) { /* ADD ES:m16,r16 */
        uint16_t word;
        if (!modrm.is_memory)
            return CPU_UNSUPPORTED;
        unsigned source = cpu->reg[modrm.reg];
        if (!guest_read16(memory, cpu->es, modrm.offset, &word) ||
            !guest_write16(memory, cpu->es, modrm.offset, (uint16_t)(word + source)))
            return CPU_MEMORY;
        flags_add(cpu, word, source, (uint32_t)word + source, 16, 0);
        return CPU_OK;
    }
    { /* Byte comparisons and immediate masks through ES */
        uint8_t byte, source;
        if (next == 0x80) {
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &source))
                return CPU_FETCH;
            if (modrm.is_memory && (modrm.reg == 1 || modrm.reg == 4)) {
                uint8_t *target;
                if (!guest_operand_mut(memory, cpu->es, modrm.offset, 1, &target))
                    return CPU_MEMORY;
                *target = modrm.reg == 1 ? *target | source : *target & source;
                flags_logic(cpu, *target, 8);
                return CPU_OK;
            }
            if (modrm.reg != 7)
                return CPU_UNSUPPORTED;
        } else {
            source = reg8(cpu, modrm.reg);
        }
        if (!modrm.is_memory)
            return CPU_UNSUPPORTED;
        if (!guest_data8(memory, mode, cpu->es, modrm.offset, &byte))
            return CPU_MEMORY;
        if (next == 0x3a)
            flags_sub(cpu, source, byte, source - byte, 8, 0);
        else
            flags_sub(cpu, byte, source, byte - source, 8, 0);
    }
    return CPU_OK;
}

CpuStop cpu_run(Cpu *cpu, GuestMemory *memory, size_t *budget, uint8_t *value)
{
    return cpu_run_with_data(cpu, memory, budget, value, GUEST_RAM_ONLY);
}

CpuStop cpu_run_with_data(Cpu *cpu, GuestMemory *memory, size_t *budget,
                          uint8_t *value, GuestDataMode mode)
{
    return cpu_run_sliced(cpu, memory, budget, value, mode, NULL, NULL);
}

CpuStop cpu_run_sliced(Cpu *cpu, GuestMemory *memory, size_t *budget,
                       uint8_t *value, GuestDataMode mode, CpuRefill refill, void *context)
{
    if (!cpu || !budget || !value || !guest_valid(memory))
        return CPU_MEMORY;
    for (;;) {
        uint16_t instruction_ip = cpu->ip;
        uint8_t op;
        CpuStop stop;
        if (!*budget && refill)
            *budget = refill(context);
        if (!*budget)
            return CPU_BUDGET;
        if (!fetch_byte(memory, cpu->cs, &cpu->ip, &op))
            return CPU_FETCH;
        --*budget;

        if (op >= 0xb8u && op <= 0xbfu) { /* MOV r16, imm16 */
            uint16_t word;
            if (!fetch_word(memory, cpu->cs, &cpu->ip, &word))
                goto fetch_fault;
            cpu->reg[op & 7u] = word;
        } else if (op >= 0xb0u && op <= 0xb7u) { /* MOV r8, imm8 */
            uint8_t byte;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                goto fetch_fault;
            set_reg8(cpu, op & 7u, byte);
        } else if (op == 0xc6 || op == 0xc7) { /* MOV memory, immediate */
            CpuModRm modrm;
            unsigned bits = op == 0xc6 ? 8u : 16u;
            uint16_t immediate;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (bits == 8u) {
                uint8_t byte;
                if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                    goto fetch_fault;
                immediate = byte;
            } else if (!fetch_word(memory, cpu->cs, &cpu->ip, &immediate)) {
                goto fetch_fault;
            }
            if (modrm.reg != 0 || !modrm.is_memory)
                goto unsupported;
            stop = write_rm(cpu, memory, &modrm, bits, immediate);
            if (stop != CPU_OK)
                goto fault;
        } else if (op >= 0xa0 && op <= 0xa3) { /* Direct DS moves */
            stop = direct_move(cpu, memory, mode, cpu->ds, op);
            if (stop == CPU_FETCH)
                goto fetch_fault;
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0xf5) { /* CMC */
            cpu->flags ^= CPU_FLAG_CF;
        } else if (op == 0xf8) { /* CLC */
            cpu->flags &= ~CPU_FLAG_CF;
        } else if (op == 0xf9) { /* STC */
            cpu->flags |= CPU_FLAG_CF;
        } else if (op == 0xfa) { /* CLI */
            cpu->flags &= ~CPU_FLAG_IF;
        } else if (op == 0xfb) { /* STI */
            cpu->flags |= CPU_FLAG_IF;
        } else if (op == 0xfd) { /* STD */
            cpu->flags |= CPU_FLAG_DF;
        } else if (op == 0xfc) { /* CLD */
            cpu->flags &= ~CPU_FLAG_DF;
        } else if (op == 0xa4 || op == 0xa5) { /* MOVSB / MOVSW */
            stop = movs(cpu, memory, op == 0xa5 ? 2 : 1, mode);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0xae || op == 0xaf) { /* SCASB / SCASW */
            stop = op == 0xae ? scasb(cpu, memory, mode) : scasw(cpu, memory, mode);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0xaa || op == 0xab) { /* STOSB / STOSW */
            stop = stos(cpu, memory, op == 0xab ? 2 : 1);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x9b) { /* WAIT: TEST is low, no coprocessor. */
            continue;
        } else if (op >= 0xd8 && op <= 0xdf) { /* ESC: only the CPU bus read */
            CpuModRm modrm;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (modrm.is_memory) {
                uint16_t ignored;
                uint16_t segment = modrm.uses_ss ? cpu->ss : cpu->ds;
                if (!guest_data16(memory, mode, segment, modrm.offset, &ignored)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
            }
        } else if (op == 0xd7) { /* XLAT */
            uint16_t offset = (uint16_t)(cpu->reg[BX] + reg8(cpu, AX));
            uint8_t byte;
            if (!guest_data8(memory, mode, cpu->ds, offset, &byte)) {
                stop = CPU_MEMORY;
                goto fault;
            }
            set_reg8(cpu, AX, byte);
        } else if (op == 0xac || op == 0xad) { /* LODSB / LODSW */
            stop = lods(cpu, memory, cpu->ds, op == 0xac ? 1 : 2, mode);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x26 || op == 0x36) {
            stop = es_or_ss_override(cpu, memory, op, mode);
            if (stop == CPU_UNSUPPORTED)
                goto unsupported;
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x3e) { /* DS override */
            uint8_t next;
            CpuModRm modrm;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &next))
                goto fetch_fault;
            if (next == 0xe8) { /* DS does not select the implicit stack. */
                stop = call_relative(cpu, memory);
                if (stop != CPU_OK)
                    goto fault;
                continue;
            }
            if (next != 0xff && next != 0xc7 && next != 0x89 && next != 0x8b &&
                next != 0x81 && next != 0x09 && next != 0x21)
                goto unsupported;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (next == 0xff) { /* JMP near through DS memory */
                uint16_t target;
                if (!modrm.is_memory || modrm.reg != 4)
                    goto unsupported;
                if (!guest_read16(memory, cpu->ds, modrm.offset, &target)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
                if (!set_target(memory, cpu, target))
                    goto fetch_fault;
                continue;
            }
            if (next == 0x89) { /* MOV DS:m16,r16 */
                if (!modrm.is_memory)
                    goto unsupported;
                if (!guest_write16(memory, cpu->ds, modrm.offset, cpu->reg[modrm.reg])) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
                continue;
            }
            if (next == 0x8b)
                stop = word_source(cpu, memory, mode, cpu->ds, next, modrm);
            else if (next == 0xc7)
                stop = store_immediate_word(cpu, memory, cpu->ds, &modrm);
            else
                stop = ds_word_logic(cpu, memory, &modrm, next);
            if (stop == CPU_UNSUPPORTED)
                goto unsupported;
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x2e) { /* CS override */
            uint8_t next;
            CpuModRm modrm;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &next))
                goto fetch_fault;
            if ((next >= 0xa0 && next <= 0xa3) || next == 0xac) { /* CS direct moves or LODSB */
                stop = next != 0xac ? direct_move(cpu, memory, mode, cpu->cs, next)
                                    : lods(cpu, memory, cpu->cs, 1, mode);
                if (stop != CPU_OK)
                    goto fault;
                continue;
            }
            if (next != 0x03 && next != 0x0a && next != 0x2b && next != 0x38 && next != 0x3a && next != 0x3b &&
                next != 0x83 && next != 0x88 && next != 0x8a &&
                next != 0x80 && next != 0x89 && next != 0x8b && next != 0x8c && next != 0x8e && next != 0x8f &&
                next != 0xc6 && next != 0xc7 && next != 0xf6 && next != 0xf7 && next != 0xff)
                goto unsupported;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (!modrm.is_memory)
                goto unsupported;
            if (next == 0xf6 || next == 0xc7) {
                if (modrm.reg != 0)
                    goto unsupported;
                stop = next == 0xf6 ? test_byte_immediate(cpu, memory, mode, &modrm, cpu->cs)
                                    : store_immediate_word(cpu, memory, cpu->cs, &modrm);
                if (stop == CPU_FETCH)
                    goto fetch_fault;
                if (stop != CPU_OK)
                    goto fault;
            } else if (next == 0xf7) { /* MUL CS:m16 */
                uint16_t factor;
                if (modrm.reg != 4)
                    goto unsupported;
                if (!guest_data16(memory, mode, cpu->cs, modrm.offset, &factor)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
                multiply_word(cpu, factor, 0);
            } else if (next == 0x03 || next == 0x2b || next == 0x3b) {
                stop = word_source(cpu, memory, mode, cpu->cs, next, modrm);
                if (stop != CPU_OK)
                    goto fault;
            } else if (next == 0x88) {
                if (!guest_write8(memory, cpu->cs, modrm.offset, reg8(cpu, modrm.reg))) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
            } else if (next == 0x0a || next == 0x38 || next == 0x3a || next == 0x8a) {
                uint8_t byte, source = reg8(cpu, modrm.reg);
                if (!guest_data8(memory, mode, cpu->cs, modrm.offset, &byte)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
                if (next == 0x8a) {
                    set_reg8(cpu, modrm.reg, byte);
                } else if (next == 0x0a) {
                    uint8_t result = source | byte;
                    set_reg8(cpu, modrm.reg, result);
                    flags_logic(cpu, result, 8);
                } else if (next == 0x38) {
                    flags_sub(cpu, byte, source, byte - source, 8, 0);
                } else {
                    flags_sub(cpu, source, byte, source - byte, 8, 0);
                }
            } else if (next == 0x83) {
                uint8_t byte;
                uint16_t word;
                if (modrm.reg != 0 && modrm.reg != 7)
                    goto unsupported;
                if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                    goto fetch_fault;
                unsigned immediate = (uint16_t)(int16_t)(int8_t)byte;
                GuestDataMode access = modrm.reg == 7 ? mode : GUEST_RAM_ONLY;
                if (!guest_data16(memory, access, cpu->cs, modrm.offset, &word)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
                if (modrm.reg == 7) {
                    flags_sub(cpu, word, immediate, word - immediate, 16, 0);
                } else {
                    uint32_t sum = (uint32_t)word + immediate;
                    if (!guest_write16(memory, cpu->cs, modrm.offset, (uint16_t)sum)) {
                        stop = CPU_MEMORY;
                        goto fault;
                    }
                    flags_add(cpu, word, immediate, sum, 16, 0);
                }
            } else if (next == 0x80 || next == 0xc6) { /* OR, SUB, CMP or MOV CS:m8,imm8 */
                uint8_t immediate, *target;
                if (next == 0xc6 ? modrm.reg != 0 : (modrm.reg != 1 && modrm.reg != 5 && modrm.reg != 7))
                    goto unsupported;
                if (!fetch_byte(memory, cpu->cs, &cpu->ip, &immediate))
                    goto fetch_fault;
                if (modrm.reg == 7) {
                    uint8_t lhs;
                    if (!guest_data8(memory, mode, cpu->cs, modrm.offset, &lhs)) {
                        stop = CPU_MEMORY;
                        goto fault;
                    }
                    flags_sub(cpu, lhs, immediate, lhs - immediate, 8, 0);
                    continue;
                }
                if (!guest_operand_mut(memory, cpu->cs, modrm.offset, 1, &target)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
                if (next == 0xc6) {
                    *target = immediate;
                    continue;
                }
                if (modrm.reg == 1) {
                    *target |= immediate;
                    flags_logic(cpu, *target, 8);
                    continue;
                }
                unsigned result = *target - immediate;
                flags_sub(cpu, *target, immediate, result, 8, 0);
                *target = (uint8_t)result;
            } else if (next == 0xff) {
                uint16_t word;
                if (modrm.reg <= 1) {
                    stop = adjust_memory_word(cpu, memory, cpu->cs, modrm.offset, modrm.reg);
                    if (stop != CPU_OK)
                        goto fault;
                    continue;
                }
                if (modrm.reg != 2 && modrm.reg != 4 && modrm.reg != 6)
                    goto unsupported;
                if (!guest_read16(memory, cpu->cs, modrm.offset, &word)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
                if (modrm.reg == 2 || modrm.reg == 6) {
                    stop = modrm.reg == 2 ? call_near(cpu, memory, word)
                                          : push_word(cpu, memory, word);
                    if (stop != CPU_OK)
                        goto fault;
                } else if (!set_target(memory, cpu, word))
                    goto fetch_fault;
            } else if (next == 0x8f) {
                if (modrm.reg != 0)
                    goto unsupported;
                stop = pop_memory(cpu, memory, cpu->cs, modrm.offset);
                if (stop != CPU_OK)
                    goto fault;
            } else if (next == 0x8b || next == 0x8e) {
                if (next == 0x8e && modrm.reg != 0 && modrm.reg != 3)
                    goto unsupported;
                uint16_t *destination = next == 0x8b ? &cpu->reg[modrm.reg]
                                                    : (modrm.reg == 0 ? &cpu->es : &cpu->ds);
                if (!guest_data16(memory, mode, cpu->cs, modrm.offset, destination)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
            } else {
                if (next == 0x8c && modrm.reg != 3)
                    goto unsupported;
                uint16_t source = next == 0x8c ? cpu->ds : cpu->reg[modrm.reg];
                if (!guest_write16(memory, cpu->cs, modrm.offset, source)) {
                    stop = CPU_MEMORY;
                    goto fault;
                }
            }
        } else if (op == 0xa6) { /* CMPSB: one comparison regardless of CX */
            stop = cmpsb(cpu, memory, mode);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0xf2 || op == 0xf3) { /* Repeated string operations */
            uint8_t next;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &next))
                goto fetch_fault;
            int scan = next == 0xae || (op == 0xf3 && next == 0xaf);
            int store = next == 0xaa || next == 0xab;
            if (!scan && (op == 0xf2 || (!store && next != 0xa4 && next != 0xa5 && next != 0xa6)))
                goto unsupported;
            int compare = next == 0xa6;
            /* The prefix fetch paid for the first attempt or an empty repeat. */
            while (cpu->reg[CX]) {
                if (scan)
                    stop = next == 0xaf ? scasw(cpu, memory, mode) : scasb(cpu, memory, mode);
                else if (compare)
                    stop = cmpsb(cpu, memory, mode);
                else if (store)
                    stop = stos(cpu, memory, next == 0xab ? 2 : 1);
                else
                    stop = movs(cpu, memory, next == 0xa5 ? 2 : 1, mode);
                if (stop != CPU_OK)
                    goto fault;
                --cpu->reg[CX];
                if (!cpu->reg[CX] || ((scan || compare) &&
                    !!(cpu->flags & CPU_FLAG_ZF) != (op == 0xf3)))
                    break;
                if (!*budget && refill)
                    *budget = refill(context);
                if (!*budget) {
                    stop = CPU_BUDGET;
                    goto fault;
                }
                --*budget;
            }
        } else if (op >= 0x90u && op <= 0x97u) { /* XCHG AX, r16 (90h: NOP) */
            exchange_regs(cpu, AX, op & 7u, 16);
        } else if (op == 0x98u) { /* CBW */
            unsigned al = cpu->reg[AX] & 0xffu;
            cpu->reg[AX] = (uint16_t)(al & 0x80u ? al | 0xff00u : al);
        } else if (op == 0x99u) { /* CWD */
            cpu->reg[DX] = (cpu->reg[AX] & 0x8000u) ? 0xffffu : 0;
        } else if (op == 0x10 || op == 0x86 || op == 0x87) { /* register ADC or XCHG */
            CpuModRm modrm;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (modrm.is_memory) {
                if (op == 0x10)
                    goto unsupported;
                /* BX may supply the address and either byte being exchanged. */
                unsigned bits = op == 0x86 ? 8u : 16u;
                unsigned reg = read_reg(cpu, modrm.reg, bits);
                unsigned saved;
                stop = read_rm(cpu, memory, GUEST_RAM_ONLY, &modrm, bits, &saved);
                if (stop != CPU_OK)
                    goto fault;
                stop = write_rm(cpu, memory, &modrm, bits, reg);
                if (stop != CPU_OK)
                    goto fault;
                write_reg(cpu, modrm.reg, bits, saved);
            } else if (op == 0x10) {
                unsigned dest = reg8(cpu, modrm.rm);
                unsigned source = reg8(cpu, modrm.reg);
                write_reg(cpu, modrm.rm, 8, adc_result(cpu, dest, source, 8));
            } else {
                exchange_regs(cpu, modrm.reg, modrm.rm, op == 0x86 ? 8u : 16u);
            }
        } else if (op == 0xc1 || (op >= 0xd0 && op <= 0xd3)) { /* Register shifts */
            CpuModRm modrm;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            uint8_t count = (op == 0xd0 || op == 0xd1) ? 1u : reg8(cpu, CX);
            if (op == 0xc1 && !fetch_byte(memory, cpu->cs, &cpu->ip, &count))
                goto fetch_fault;
            int right = modrm.reg == 5 && op != 0xc1;
            if (!modrm.is_memory && ((op == 0xd0 && modrm.reg == 0) ||
                                     (op == 0xd1 && modrm.reg <= 2))) {
                rotate_one(cpu, modrm.rm, op == 0xd0 ? 8u : 16u, modrm.reg);
                continue;
            }
            if ((op == 0xd0 || op == 0xd1) && modrm.reg == 3 && !modrm.is_memory) {
                rcr_one(cpu, modrm.rm, op == 0xd0 ? 8u : 16u);
                continue;
            }
            if ((op == 0xd1 || op == 0xd3) && modrm.reg == 7 && !modrm.is_memory) {
                sar_word(cpu, modrm.rm, count);
                continue;
            }
            int left = modrm.reg == 4;
            if (modrm.is_memory || (!left && !right))
                goto unsupported;
            unsigned bits = (op == 0xd0 || op == 0xd2) ? 8 : 16;
            unsigned source = read_reg(cpu, modrm.rm, bits);
            write_reg(cpu, modrm.rm, bits, shift_result(cpu, source, bits, count, right));
        } else if (op == 0xf6 || op == 0xf7) { /* Group 3 arithmetic and logic */
            CpuModRm modrm;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (modrm.reg == 0) { /* TEST r/m,imm */
                uint16_t segment = modrm.uses_ss ? cpu->ss : cpu->ds;
                stop = op == 0xf6 ? test_byte_immediate(cpu, memory, mode, &modrm, segment)
                                  : test_word_immediate(cpu, memory, mode, &modrm, segment);
                if (stop == CPU_FETCH)
                    goto fetch_fault;
                if (stop != CPU_OK)
                    goto fault;
            } else if (modrm.reg == 2 && !modrm.is_memory) { /* NOT preserves all flags. */
                unsigned bits = op == 0xf6 ? 8u : 16u;
                write_reg(cpu, modrm.rm, bits, ~read_reg(cpu, modrm.rm, bits));
            } else if (modrm.reg == 3) { /* NEG r/m8 or r/m16 */
                unsigned bits = op == 0xf6 ? 8u : 16u;
                unsigned source;
                stop = read_rm(cpu, memory, GUEST_RAM_ONLY, &modrm, bits, &source);
                if (stop != CPU_OK)
                    goto fault;
                unsigned result = 0u - source;
                stop = write_rm(cpu, memory, &modrm, bits, result);
                if (stop != CPU_OK)
                    goto fault;
                flags_sub(cpu, 0, source, result, bits, 0);
            } else if (op == 0xf6 && modrm.reg == 4) { /* MUL r/m8 */
                unsigned source;
                stop = read_rm(cpu, memory, mode, &modrm, 8, &source);
                if (stop != CPU_OK)
                    goto fault;
                unsigned product = (cpu->reg[AX] & 0xffu) * source;
                cpu->reg[AX] = (uint16_t)product;
                cpu->flags &= ~(CPU_FLAG_CF | CPU_FLAG_OF);
                if (product > 255)
                    cpu->flags |= CPU_FLAG_CF | CPU_FLAG_OF;
            } else if (op == 0xf7 && modrm.reg >= 4) { /* MUL, IMUL, DIV, IDIV */
                unsigned source;
                stop = read_rm(cpu, memory, mode, &modrm, 16, &source);
                if (stop != CPU_OK)
                    goto fault;
                if (modrm.reg >= 6) {
                    stop = modrm.reg == 6 ? divide_word(cpu, source)
                                          : divide_signed_word(cpu, (uint16_t)source);
                    if (stop != CPU_OK)
                        goto fault;
                    continue;
                }
                multiply_word(cpu, source, modrm.reg == 5);
            } else {
                goto unsupported;
            }
        } else if (op == 0x8c) { /* MOV r/m16, Sreg */
            CpuModRm modrm;
            uint16_t source;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            switch (modrm.reg) {
            case 0: source = cpu->es; break;
            case 1: source = cpu->cs; break;
            case 2: source = cpu->ss; break;
            case 3: source = cpu->ds; break;
            default:
                *value = op;
                stop = CPU_UNSUPPORTED;
                goto fault;
            }
            stop = write_rm(cpu, memory, &modrm, 16, source);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x8e) { /* MOV ES/SS/DS, r/m16 */
            CpuModRm modrm;
            uint16_t *destination;
            unsigned source;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            switch (modrm.reg) {
            case 0: destination = &cpu->es; break;
            case 2: destination = &cpu->ss; break;
            case 3: destination = &cpu->ds; break;
            default: goto unsupported;
            }
            /* Read through the old registers. The new value isn't an access. */
            stop = read_rm(cpu, memory, mode, &modrm, 16, &source);
            if (stop != CPU_OK)
                goto fault;
            *destination = (uint16_t)source;
        } else if (op == 0xc4 || op == 0xc5) { /* LES / LDS r16, m16:16 */
            CpuModRm modrm;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            stop = load_far_pointer(cpu, memory, &modrm, modrm.uses_ss ? cpu->ss : cpu->ds,
                                    op == 0xc4 ? &cpu->es : &cpu->ds);
            if (stop == CPU_UNSUPPORTED)
                goto unsupported;
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x8d) { /* LEA r16, m: compute the offset, never read it. */
            CpuModRm modrm;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (!modrm.is_memory) {
                *value = op;
                stop = CPU_UNSUPPORTED;
                goto fault;
            }
            cpu->reg[modrm.reg] = modrm.offset;
        } else if (op == 0x8f) { /* POP m16 only */
            CpuModRm modrm;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (modrm.reg != 0 || !modrm.is_memory)
                goto unsupported;
            stop = pop_memory(cpu, memory, modrm.uses_ss ? cpu->ss : cpu->ds, modrm.offset);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x06 || op == 0x16) { /* PUSH ES or SS */
            stop = push_word(cpu, memory, op == 0x06 ? cpu->es : cpu->ss);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x9e) { /* SAHF: replace only the five status bits */
            cpu->flags = (cpu->flags & ~AH_STATUS_MASK) | (reg8(cpu, 4) & AH_STATUS_MASK);
        } else if (op == 0x9f) { /* LAHF: SF ZF 0 AF 0 PF 1 CF */
            set_reg8(cpu, 4, (uint8_t)((cpu->flags & AH_STATUS_MASK) | 0x02u));
        } else if (op == 0x9c) { /* PUSHF: 8086 reserved bits in the stack image */
            stop = push_word(cpu, memory, (uint16_t)((cpu->flags & DEFINED_FLAGS) | 0xf002u));
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x9d) { /* POPF */
            uint16_t image;
            stop = pop_word(cpu, memory, &image);
            if (stop != CPU_OK)
                goto fault;
            cpu->flags = live_flags(image);
        } else if (op == 0x0e || op == 0x1e) { /* PUSH CS / PUSH DS */
            stop = push_word(cpu, memory, op == 0x0e ? cpu->cs : cpu->ds);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x07 || op == 0x1f) { /* POP ES / POP DS */
            stop = pop_word(cpu, memory, op == 0x07 ? &cpu->es : &cpu->ds);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x6a) { /* PUSH sign-extended imm8 */
            uint8_t byte;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                goto fetch_fault;
            uint16_t word = (uint16_t)(byte & 0x80u ? byte | 0xff00u : byte);
            stop = push_word(cpu, memory, word);
            if (stop != CPU_OK)
                goto fault;
        } else if (op >= 0x50u && op <= 0x57u) {
            stop = push_operand(cpu, memory, cpu->reg[op & 7u], op == 0x54);
            if (stop != CPU_OK)
                goto fault;
        } else if (op >= 0x58u && op <= 0x5fu) {
            uint16_t word;
            stop = pop_word(cpu, memory, &word);
            if (stop != CPU_OK)
                goto fault;
            cpu->reg[op & 7u] = word;
        } else if (op >= 0x40u && op <= 0x47u) {
            unsigned a = cpu->reg[op & 7u];
            unsigned result = a + 1u;
            cpu->reg[op & 7u] = (uint16_t)result;
            flags_add(cpu, a, 1, result, 16, 1);
        } else if (op == 0xfe) { /* INC/DEC r/m8 */
            CpuModRm modrm;
            unsigned a, result;
            stop = cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm);
            if (stop != CPU_OK)
                goto fetch_fault;
            if (modrm.reg > 1u) {
                *value = op;
                cpu->ip = instruction_ip;
                return CPU_UNSUPPORTED;
            }
            stop = read_rm(cpu, memory, GUEST_RAM_ONLY, &modrm, 8, &a);
            if (stop != CPU_OK)
                goto fault;
            result = adjust_byte(cpu, a, modrm.reg);
            stop = write_rm(cpu, memory, &modrm, 8, result);
            if (stop != CPU_OK)
                goto fault;
        } else if (op >= 0x48u && op <= 0x4fu) {
            unsigned a = cpu->reg[op & 7u];
            unsigned result = (a - 1u) & 0xffffu;
            cpu->reg[op & 7u] = (uint16_t)result;
            flags_sub(cpu, a, 1, result, 16, 1);
        } else if (op >= 0x70u && op <= 0x7fu) {
            uint8_t byte;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                goto fetch_fault;
            if (condition(cpu, op & 15u) &&
                !set_target(memory, cpu, (uint16_t)(cpu->ip + (uint16_t)(int16_t)(int8_t)byte)))
                goto fetch_fault;
        } else if (op == 0xea || op == 0x9a) { /* JMP or CALL ptr16:16 */
            uint16_t offset, segment;
            if (!fetch_word(memory, cpu->cs, &cpu->ip, &offset) ||
                !fetch_word(memory, cpu->cs, &cpu->ip, &segment))
                goto fetch_fault;
            stop = transfer_far(cpu, memory, segment, offset, op == 0x9a);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0xeb || op == 0xe9) {
            uint16_t displacement;
            if (op == 0xeb) {
                uint8_t byte;
                if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                    goto fetch_fault;
                displacement = (uint16_t)(int16_t)(int8_t)byte;
            } else if (!fetch_word(memory, cpu->cs, &cpu->ip, &displacement)) {
                goto fetch_fault;
            }
            if (!set_target(memory, cpu,
                            (uint16_t)(cpu->ip + (uint16_t)(int16_t)displacement)))
                goto fetch_fault;
        } else if (op == 0xff) { /* INC/DEC m16 /0,/1, CALL /2,/3, JMP /4,/5, PUSH /6 */
            CpuModRm modrm;
            unsigned operand;
            if (cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm) != CPU_OK)
                goto fetch_fault;
            if (modrm.reg == 3 || modrm.reg == 5) { /* Far CALL or JMP through memory */
                uint16_t offset, segment;
                stop = read_far_pointer(memory, &modrm, modrm.uses_ss ? cpu->ss : cpu->ds,
                                        &offset, &segment);
                if (stop == CPU_UNSUPPORTED)
                    goto unsupported;
                if (stop != CPU_OK)
                    goto fault;
                stop = transfer_far(cpu, memory, segment, offset, modrm.reg == 3);
                if (stop != CPU_OK)
                    goto fault;
                continue;
            }
            if (modrm.reg <= 1 && modrm.is_memory) {
                stop = adjust_memory_word(cpu, memory, modrm.uses_ss ? cpu->ss : cpu->ds,
                                          modrm.offset, modrm.reg);
                if (stop != CPU_OK)
                    goto fault;
                continue;
            }
            if (modrm.reg != 2 && modrm.reg != 4 && modrm.reg != 6)
                goto unsupported;
            /* Snapshot the entire operand before any overlapping stack write. */
            stop = read_rm(cpu, memory, GUEST_RAM_ONLY, &modrm, 16, &operand);
            if (stop != CPU_OK)
                goto fault;
            if (modrm.reg == 6) { /* Data, not a CS target. */
                stop = push_operand(cpu, memory, (uint16_t)operand, !modrm.is_memory && modrm.rm == SP);
                if (stop != CPU_OK)
                    goto fault;
                continue;
            }
            if (modrm.reg == 2) {
                stop = call_near(cpu, memory, (uint16_t)operand);
                if (stop != CPU_OK)
                    goto fault;
            } else if (!set_target(memory, cpu, (uint16_t)operand)) {
                goto fetch_fault;
            }
        } else if (op >= 0xe0u && op <= 0xe3u) {
            uint8_t byte;
            uint16_t count = cpu->reg[CX];
            int take;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                goto fetch_fault;
            if (op != 0xe3u)
                --count;
            take = op == 0xe3u ? count == 0 : count != 0;
            if (op == 0xe0u)
                take = take && !(cpu->flags & CPU_FLAG_ZF);
            else if (op == 0xe1u)
                take = take && (cpu->flags & CPU_FLAG_ZF);
            if (take && !set_target(memory, cpu,
                                    (uint16_t)(cpu->ip + (uint16_t)(int16_t)(int8_t)byte)))
                goto fetch_fault;
            cpu->reg[CX] = count;
        } else if (op == 0xe8) {
            stop = call_relative(cpu, memory);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0xc3 || op == 0xc2) {
            uint16_t target, adjustment = 0;
            if (op == 0xc2 && !fetch_word(memory, cpu->cs, &cpu->ip, &adjustment))
                goto fetch_fault;
            if (!guest_read16(memory, cpu->ss, cpu->reg[SP], &target)) {
                stop = CPU_MEMORY;
                goto fault;
            }
            if (!set_target(memory, cpu, target))
                goto fetch_fault;
            cpu->reg[SP] = (uint16_t)(cpu->reg[SP] + 2u + adjustment);
        } else if (op == 0xcb || op == 0xca || op == 0xcf) { /* RETF, RETF imm16, IRET */
            uint16_t sp = cpu->reg[SP], target, saved_cs, saved_flags = 0, adjustment = 0;
            if (op == 0xca && !fetch_word(memory, cpu->cs, &cpu->ip, &adjustment))
                goto fetch_fault;
            /* SP can wrap between stack words, never within one. */
            if (!guest_read16(memory, cpu->ss, sp, &target) ||
                !guest_read16(memory, cpu->ss, (uint16_t)(sp + 2u), &saved_cs) ||
                (op == 0xcf && !guest_read16(memory, cpu->ss, (uint16_t)(sp + 4u), &saved_flags))) {
                stop = CPU_MEMORY;
                goto fault;
            }
            if (!guest_mapped(memory, saved_cs, target))
                goto fetch_fault;
            cpu->cs = saved_cs;
            cpu->ip = target;
            if (op == 0xcf) {
                cpu->flags = live_flags(saved_flags);
                adjustment = 2;
            }
            cpu->reg[SP] = (uint16_t)(sp + 4u + adjustment);
        } else if (op == 0xcd) {
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, value))
                goto fetch_fault;
            return CPU_INT;
        } else if (op == 0x80 || op == 0x81 || op == 0x83) {
            CpuModRm modrm;
            unsigned bits = op == 0x80 ? 8u : 16u;
            unsigned a, immediate, result, mask = bits == 8u ? 0xffu : 0xffffu;
            uint8_t byte;
            stop = cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm);
            if (stop != CPU_OK)
                goto fetch_fault;
            if (op == 0x81) {
                uint16_t word;
                if (!fetch_word(memory, cpu->cs, &cpu->ip, &word))
                    goto fetch_fault;
                immediate = word;
            } else {
                if (!fetch_byte(memory, cpu->cs, &cpu->ip, &byte))
                    goto fetch_fault;
                immediate = op == 0x83 ? (uint16_t)(int16_t)(int8_t)byte : byte;
            }
            /* Only CMP can read synthetic data. Every other form writes back. */
            GuestDataMode operand_mode = modrm.reg == 7 ? mode : GUEST_RAM_ONLY;
            stop = read_rm(cpu, memory, operand_mode, &modrm, bits, &a);
            if (stop != CPU_OK)
                goto fault;
            switch (modrm.reg) {
            case 0: result = a + immediate; flags_add(cpu, a, immediate, result, bits, 0); break;
            case 1: result = a | immediate; flags_logic(cpu, result, bits); break;
            case 2: { /* ADC r/m8,imm8 or r/m16,sign-extended imm8 */
                if (op == 0x81)
                    goto unsupported;
                uint32_t sum = (uint32_t)a + immediate + (cpu->flags & CPU_FLAG_CF);
                flags_add(cpu, a, immediate, sum, bits, 0);
                result = sum & mask;
                break;
            }
            case 3: { /* SBB r/m16, sign-extended imm8 */
                if (op != 0x83)
                    goto unsupported;
                result = sbb_result(cpu, a, immediate, 16);
                break;
            }
            case 4: result = a & immediate; flags_logic(cpu, result, bits); break;
            case 5: result = a - immediate; flags_sub(cpu, a, immediate, result, bits, 0); break;
            case 6: result = a ^ immediate; flags_logic(cpu, result, bits); break;
            case 7:
                result = a - immediate;
                flags_sub(cpu, a, immediate, result, bits, 0);
                continue;
            default:
                *value = op;
                cpu->ip = instruction_ip;
                return CPU_UNSUPPORTED;
            }
            stop = write_rm(cpu, memory, &modrm, bits, result & mask);
            if (stop != CPU_OK)
                goto fault;
        } else if (op == 0x04 || op == 0x0c || op == 0x24 || op == 0x2c ||
                   op == 0x34 || op == 0x3c || op == 0xa8) {
            uint8_t immediate;
            unsigned a, result;
            if (!fetch_byte(memory, cpu->cs, &cpu->ip, &immediate))
                goto fetch_fault;
            a = reg8(cpu, AX);
            if (op == 0x04) {
                result = a + immediate;
                set_reg8(cpu, AX, (uint8_t)result);
                flags_add(cpu, a, immediate, result, 8, 0);
            } else if (op == 0x2c || op == 0x3c) {
                result = (a - immediate) & 0xffu;
                if (op == 0x2c)
                    set_reg8(cpu, AX, (uint8_t)result);
                flags_sub(cpu, a, immediate, result, 8, 0);
            } else {
                if (op == 0x0c) result = a | immediate;
                else if (op == 0x24 || op == 0xa8) result = a & immediate;
                else result = a ^ immediate;
                if (op != 0xa8)
                    set_reg8(cpu, AX, (uint8_t)result);
                flags_logic(cpu, result, 8);
            }
        } else if (op == 0x05 || op == 0x0d || op == 0x25 || op == 0x2d ||
                   op == 0x35 || op == 0x3d || op == 0xa9) {
            uint16_t immediate;
            unsigned a, result;
            if (!fetch_word(memory, cpu->cs, &cpu->ip, &immediate))
                goto fetch_fault;
            a = cpu->reg[AX];
            if (op == 0x05) {
                result = a + immediate;
                cpu->reg[AX] = (uint16_t)result;
                flags_add(cpu, a, immediate, result, 16, 0);
            } else if (op == 0x2d || op == 0x3d) {
                result = (a - immediate) & 0xffffu;
                if (op == 0x2d)
                    cpu->reg[AX] = (uint16_t)result;
                flags_sub(cpu, a, immediate, result, 16, 0);
            } else {
                if (op == 0x0d) result = a | immediate;
                else if (op == 0x25 || op == 0xa9) result = a & immediate;
                else result = a ^ immediate;
                if (op != 0xa9)
                    cpu->reg[AX] = (uint16_t)result;
                flags_logic(cpu, result, 16);
            }
        } else if (op <= 0x03 ||
                   (op >= 0x08 && op <= 0x0b) ||
                   (op >= 0x11 && op <= 0x13) || (op >= 0x19 && op <= 0x1b) ||
                   (op >= 0x20 && op <= 0x23) ||
                   (op >= 0x28 && op <= 0x2b) ||
                   (op >= 0x30 && op <= 0x33) ||
                   (op >= 0x38 && op <= 0x3b) || op == 0x84 || op == 0x85 ||
                   op == 0x88 || op == 0x89 || op == 0x8a || op == 0x8b) {
            CpuModRm modrm;
            unsigned bits = (op & 1u) ? 16u : 8u;
            unsigned source, destination, result;
            int direction = (op & 2u) != 0;
            if (op == 0x88 || op == 0x8a) bits = 8;
            if (op == 0x89 || op == 0x8b) bits = 16;
            stop = cpu_decode_modrm(cpu, memory, &cpu->ip, &modrm);
            if (stop != CPU_OK)
                goto fetch_fault;
            if (op >= 0x88 && op <= 0x8b) {
                if (op == 0x88 || op == 0x89) {
                    stop = write_rm(cpu, memory, &modrm, bits, read_reg(cpu, modrm.reg, bits));
                } else {
                    stop = read_rm(cpu, memory, mode, &modrm, bits, &source);
                    if (stop == CPU_OK)
                        write_reg(cpu, modrm.reg, bits, source);
                }
                if (stop != CPU_OK)
                    goto fault;
                continue;
            }
            if (op == 0x84 || op == 0x85) {
                stop = read_rm(cpu, memory, mode, &modrm, bits, &destination);
                if (stop != CPU_OK)
                    goto fault;
                flags_logic(cpu, destination & read_reg(cpu, modrm.reg, bits), bits);
                continue;
            }
            if (direction) {
                destination = read_reg(cpu, modrm.reg, bits);
                stop = read_rm(cpu, memory, mode, &modrm, bits, &source);
            } else {
                GuestDataMode operand_mode = (op & 0xf8u) == 0x38u ? mode : GUEST_RAM_ONLY;
                stop = read_rm(cpu, memory, operand_mode, &modrm, bits, &destination);
                source = read_reg(cpu, modrm.reg, bits);
            }
            if (stop != CPU_OK)
                goto fault;
            if ((op & 0xf8u) == 0x00u) {
                result = destination + source;
                flags_add(cpu, destination, source, result, bits, 0);
            } else if ((op & 0xf8u) == 0x08u) {
                result = destination | source;
                flags_logic(cpu, result, bits);
            } else if (op >= 0x11 && op <= 0x13) { /* ADC with a checked r/m operand */
                result = adc_result(cpu, destination, source, bits);
            } else if (op >= 0x19 && op <= 0x1b) {
                result = sbb_result(cpu, destination, source, bits);
            } else if ((op & 0xf8u) == 0x20u) {
                result = destination & source;
                flags_logic(cpu, result, bits);
            } else if ((op & 0xf8u) == 0x28u) {
                result = destination - source;
                flags_sub(cpu, destination, source, result, bits, 0);
            } else if ((op & 0xf8u) == 0x30u) {
                result = destination ^ source;
                flags_logic(cpu, result, bits);
            } else { /* CMP */
                result = destination - source;
                flags_sub(cpu, destination, source, result, bits, 0);
                continue;
            }
            result &= bits == 8u ? 0xffu : 0xffffu;
            if (direction)
                write_reg(cpu, modrm.reg, bits, result);
            else {
                stop = write_rm(cpu, memory, &modrm, bits, result);
                if (stop != CPU_OK)
                    goto fault;
            }
        } else {
            goto unsupported;
        }
        continue;

unsupported:
        *value = op;
        cpu->ip = instruction_ip;
        return CPU_UNSUPPORTED;
fetch_fault:
        cpu->ip = instruction_ip;
        return CPU_FETCH;
fault:
        cpu->ip = instruction_ip;
        return stop;
    }
}
