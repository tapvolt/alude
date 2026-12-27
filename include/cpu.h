#ifndef ALUDE_CPU_H
#define ALUDE_CPU_H

#include "guest_memory.h"

/* Word register order is the three-bit 8086 instruction encoding. */
enum { AX, CX, DX, BX, SP, BP, SI, DI };

enum {
    CPU_FLAG_CF = 0x0001,
    CPU_FLAG_PF = 0x0004,
    CPU_FLAG_AF = 0x0010,
    CPU_FLAG_ZF = 0x0040,
    CPU_FLAG_SF = 0x0080,
    CPU_FLAG_TF = 0x0100, /* retained, no single-step delivery */
    CPU_FLAG_IF = 0x0200,
    CPU_FLAG_DF = 0x0400,
    CPU_FLAG_OF = 0x0800
};

typedef struct {
    uint16_t reg[8];
    uint16_t cs, ds, es, ss, ip, flags;
} Cpu;

typedef struct {
    uint8_t reg, rm;
    uint8_t is_memory, uses_ss;
    uint16_t offset;
} CpuModRm;

typedef enum {
    CPU_OK,
    CPU_INT,
    CPU_UNSUPPORTED,
    CPU_FETCH,
    CPU_MEMORY,
    CPU_BUDGET,
    CPU_DIVIDE_ERROR
} CpuStop;

/* Decode at CS:*ip and advance past the ModR/M byte and any displacement. */
CpuStop cpu_decode_modrm(const Cpu *cpu, const GuestMemory *memory,
                         uint16_t *ip, CpuModRm *modrm);

/* Run until an interrupt, fault or budget exhaustion. The caller retains the
 * budget across INT resumptions. Fetching the first byte, even a prefix,
 * costs one unit. Repeated MOVSB, MOVSW, STOSB, STOSW, SCASB, SCASW and CMPSB charge
 * before each additional iteration. REPNE SCASB stops on a match.
 * REPE SCASB, REPE SCASW and REPE CMPSB stop on a mismatch. Each comparison
 * commits flags, indices and CX. Empty repeats leave these unchanged.
 * Mid-repeat CPU_BUDGET or CPU_MEMORY leaves IP at the prefix, CX remaining
 * and all completed writes, comparisons and index updates committed. Exact
 * completion leaves IP past the follower. A new call decodes afresh.
 * CPU_DIVIDE_ERROR preserves the dividend, flags and fault IP.
 * Invalid taken targets return CPU_FETCH at the transferring instruction
 * without committing stack or loop-counter changes. */
/* Complete a decoded CD nn. IP already points past its vector byte.
 * The caller has charged the instruction and selected an installed pair. */
CpuStop cpu_enter_interrupt(Cpu *cpu, GuestMemory *memory, uint16_t cs, uint16_t ip);

CpuStop cpu_run(Cpu *cpu, GuestMemory *memory, size_t *budget, uint8_t *value);

/* Explicit data-read policy for callers that supply a guest environment. */
CpuStop cpu_run_with_data(Cpu *cpu, GuestMemory *memory, size_t *budget,
                          uint8_t *value, GuestDataMode mode);

/* Called only at an empty budget, including inside a decoded repeat.
 * Return the next grant or zero to stop. No CPU or guest access. */
typedef size_t (*CpuRefill)(void *context);
CpuStop cpu_run_sliced(Cpu *cpu, GuestMemory *memory, size_t *budget,
                       uint8_t *value, GuestDataMode mode, CpuRefill refill, void *context);

#endif
