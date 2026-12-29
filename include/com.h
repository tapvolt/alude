#ifndef ALUDE_COM_H
#define ALUDE_COM_H

#include "cpu.h"
#include "console.h"
#include "dos_layout.h"
#include "guest_memory.h"

#define SEGMENT_SIZE 65536ul
#define COM_ENTRY 0x100u
#define COM_MAX (SEGMENT_SIZE - COM_ENTRY - 2) /* initial stack word */
#define MZ_FILE_MAX 155498ul /* whole file, including the header */
#define COM_TAIL_MAX 126u /* PSP 81h..FEh, reserving FFh for CR */
#define COM_EXECUTION_BUDGET 1000000ul
#define COM_BREAK_INTERVAL 1024u

typedef struct {
    const char *error; /* NULL on normal termination */
    uint16_t ip;
    uint8_t value;     /* exit status, or offending opcode/vector/function */
    int interrupted; /* Host break, distinct from a guest exit code. */
} ComResult;

struct DosBlocks;

/* Loader-only linear span at PSP:0100. Includes one oversize probe byte.
 * A full read must be rejected. Never use for CPU operands. */
size_t com_stage(GuestMemory *memory, size_t program_bytes, uint8_t **image);

/* Caller maps ENV_BYTES at ENV_SEGMENT:0000 and program_bytes from PSP:0000,
 * loads size bytes at COM_ENTRY and initialises RAM beyond the COM window.
 * All mapped bytes are guest-accessible, even outside the DOS arena.
 * The separate command tail includes separators but not the terminating CR.
 * On success initialise CPU and blocks for the lifetime of this map and
 * return NULL. A diagnostic leaves memory and both outputs unchanged. */
const char *com_start(Cpu *cpu, struct DosBlocks *blocks, GuestMemory *memory,
                      size_t program_bytes, size_t size, const uint8_t *tail, size_t length);

/* INT 1Ah/AH=00h: return fixed ticks in CX:DX and clear AL. */
void bios_ticks(Cpu *cpu);

/* INT 21h/AH=19h and 47h: fixed guest C: and its root, no host paths.
 * A bad directory buffer leaves CPU and memory unchanged. */
void dos_current_drive(Cpu *cpu);
const char *dos_current_directory(Cpu *cpu, GuestMemory *memory);

/* Current disk transfer address. No guest access until a service uses it. */
typedef struct {
    uint16_t segment, offset;
} DosDta;

void dos_set_dta(DosDta *dta, const Cpu *cpu);
void dos_get_dta(Cpu *cpu, const DosDta *dta);

/* INT 21h/AH=4Eh and 4Fh: no matching entries in the guest namespace. */
void dos_no_more_files(Cpu *cpu);

/* AH=30h only. The zero-initialized profile retains the default reply. */
typedef enum { DOS_330, DOS_400 } DosVersion;
int dos_version_for(Cpu *cpu, DosVersion version); /* Invalid choice returns zero unchanged. */
void dos_version(Cpu *cpu);

#define DOS_VECTOR_COUNT 256u

typedef struct {
    uint16_t segment, offset;
} DosVector;

typedef struct {
    DosVector *pairs; /* DOS_VECTOR_COUNT slots; only marked slots are live. */
    uint8_t present[DOS_VECTOR_COUNT / 8];
} DosVectors;

/* AL selects the vector. AH=25h saves DS:DX; AH=35h returns ES:BX only. */
void dos_set_vector(DosVectors *vectors, const Cpu *cpu);
void dos_get_vector(Cpu *cpu, const DosVectors *vectors);

/* INT 21h/AH=48h allocates auxiliary paragraphs. AH=4Ah resizes owned blocks. NULL resumes
 * execution (including guest errors in CF); a diagnostic leaves state intact. */
const char *dos_allocate_memory(Cpu *cpu, struct DosBlocks *blocks);
const char *dos_resize_program(Cpu *cpu, struct DosBlocks *blocks);

/* Per-run stream identities. No guest table or host descriptors. */
enum { DOS_HANDLE_COUNT = 20 };
enum { DOS_CLOSED, DOS_STDIN, DOS_STDOUT, DOS_OPAQUE, DOS_DOCUMENT };
typedef struct {
    uint8_t slots[DOS_HANDLE_COUNT];
} DosHandles;

static inline uint8_t dos_stream(const DosHandles *handles, uint16_t number)
{
    return number < DOS_HANDLE_COUNT ? handles->slots[number] : DOS_CLOSED;
}

/* AH=3Eh, AX=4400h/4401h, AH=45h/46h: close, query, set, copy or replace a stream. */
void dos_change_handle(Cpu *cpu, DosHandles *handles);

/* INT 21h/AH=42h: only a relative move on an existing stdin alias. */
void dos_seek_input(Cpu *cpu, const DosHandles *handles);

/* INT 21h/AH=3Fh: read stdin. NULL resumes execution; a fatal error
 * leaves the CPU unchanged, but host I/O cannot be rolled back. */
const char *dos_input(Cpu *cpu, GuestMemory *memory, const DosHandles *handles);

/* Returning INT 21h output services. NULL resumes execution; on error the
 * CPU is unchanged, but the host may have written a prefix. */
const char *dos_output(Cpu *cpu, const GuestMemory *memory, const DosHandles *handles);

/* Supply private scratch outside guest memory for this call only. The slots
 * need no initialisation and may be reused after any return. A NULL poll
 * uses the whole budget directly. Otherwise consume a break on entry,
 * between slices and around returning DOS stdin reads. */
ComResult com_run(GuestMemory *memory, size_t program_bytes, size_t size,
                  const uint8_t *tail, size_t length, DosVector pairs[DOS_VECTOR_COUNT],
                  int (*take_break)(void));

/* Read-only metadata, separate from guest RAM and scratch for the whole run.
 * Uppercase short names, parent zero for root or one-based earlier directory. */
#define DOS_ENTRY_LIMIT 64u
typedef struct {
    char name[13];
    uint8_t parent, attr;
    uint32_t size;
} DosEntry;

typedef struct {
    const DosEntry *entries;
    size_t count;
} DosDrive;

/* Validate a non-NULL metadata table before allocating guest memory. */
int dos_drive_valid(const DosDrive *drive);

/* NULL keeps the default empty drive. Invalid tables fail before guest startup. */
ComResult com_run_with_drive(GuestMemory *memory, size_t program_bytes, size_t size,
                             const uint8_t *tail, size_t length, DosVector pairs[DOS_VECTOR_COUNT],
                             int (*take_break)(void), const DosDrive *drive);

/* Borrowed for one launch. Version selection is independent of metadata.
 * NULL or a zeroed configuration selects the original CLI defaults. */
typedef struct {
    const DosDrive *drive;
    struct MappedDrives *mapped;
    DosVersion version;
    Console *console;
} ComConfig;

ComResult com_run_configured(GuestMemory *memory, size_t program_bytes, size_t size,
                             const uint8_t *tail, size_t length, DosVector pairs[DOS_VECTOR_COUNT],
                             int (*take_break)(void), const ComConfig *config);

#endif
