#ifndef ALUDE_COM_H
#define ALUDE_COM_H

#include "cpu.h"
#include "dos_layout.h"
#include "guest_memory.h"

#define SEGMENT_SIZE 65536ul
#define COM_ENTRY 0x100u
#define COM_MAX (SEGMENT_SIZE - COM_ENTRY - 2) /* initial stack word */
#define COM_TAIL_MAX 126u /* PSP 81h..FEh, reserving FFh for CR */
#define COM_EXECUTION_BUDGET 1000000ul

typedef struct {
    const char *error; /* NULL on normal termination */
    uint16_t ip;
    uint8_t value;     /* exit status, or offending opcode/vector/function */
} ComResult;

struct DosBlocks;

/* Caller maps ENV_BYTES at ENV_SEGMENT:0000 and program_bytes from PSP:0000,
 * loads size bytes at COM_ENTRY and initialises RAM beyond the COM window.
 * All mapped bytes are guest-accessible, even outside the DOS arena.
 * The separate command tail includes separators but not the terminating CR.
 * On success initialise CPU and blocks for the lifetime of this map and
 * return NULL. A diagnostic leaves memory and both outputs unchanged. */
const char *com_start(Cpu *cpu, struct DosBlocks *blocks, GuestMemory *memory,
                      size_t program_bytes, size_t size, const uint8_t *tail, size_t length);

/* INT 21h/AH=30h: report the guest DOS version in AX, BX and CX only. */
void dos_version(Cpu *cpu);

/* INT 21h/AH=35h: return the guest vector selected by AL in ES:BX only. */
void dos_get_vector(Cpu *cpu);

/* Returning INT 21h output services. NULL resumes execution; on error the
 * CPU is unchanged, but the host may have written a prefix. */
const char *dos_output(Cpu *cpu, const GuestMemory *memory);

ComResult com_run(GuestMemory *memory, size_t program_bytes, size_t size,
                  const uint8_t *tail, size_t length);

#endif
