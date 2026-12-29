#include "mapped.h"
#include "host.h"
#include "search.h"
#include "bios_video.h"
#include "dos_blocks.h"
#include <string.h>

#define CONVENTIONAL_LIMIT 0xa0000ul /* exclusive linear address */

/* Empty variable list, one following string, guest-only DOS path. The explicit
 * NUL must fit even if the array has no room for the implicit terminator. */
static const uint8_t environment[ENV_BYTES] = "\0\0\x01\0" "C:\\APP.COM\0";

#define LOAD_SEGMENT (PSP_SEGMENT + 0x10u)

static uint16_t word(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t relative_address(const uint8_t *pair)
{
    return word(pair + 2) * 16ul + word(pair);
}

size_t com_stage(GuestMemory *memory, size_t program_bytes, uint8_t **image)
{
    uint8_t *psp;
    if (!image || program_bytes < SEGMENT_SIZE || program_bytes % 16ul ||
        program_bytes > CONVENTIONAL_LIMIT - PSP_SEGMENT * 16ul ||
        !guest_borrow_mut(memory, PSP_SEGMENT, 0, SEGMENT_SIZE, &psp))
        return 0;

    /* The loader spans paragraphs in the same allocation. The checked PSP
     * borrow proves the subtraction below and supplies the starting pointer. */
    size_t mapped = memory->length - (size_t)(psp - memory->bytes);
    size_t count = (mapped < program_bytes ? mapped : program_bytes) - COM_ENTRY;
    *image = psp + COM_ENTRY;
    return count < MZ_FILE_MAX + 1 ? count : MZ_FILE_MAX + 1;
}

/* Validate the entire file before applying even the first fixup. */
static int load_mz(Cpu *state, uint8_t *file, size_t size, size_t available,
                   size_t *grant)
{
    if (size < 28)
        return 0;
    size_t header = word(file + 8) * 16ul;
    size_t table = word(file + 24);
    size_t count = word(file + 6);
    unsigned last = word(file + 2);
    uint32_t pages = word(file + 4);
    if (!pages || last >= 512)
        return 0;
    uint32_t declared = (pages - 1) * 512ul + (last ? last : 512);
    /* Permit an omitted final partial paragraph only at an aligned EOF.
     * Code entry and fixups must still be backed by physical file bytes. */
    if (declared < size || (declared != size && (size % 16 || declared - size >= 16)) ||
        header < 28 || header >= size || word(file + 26) ||
        (count && (table < 28 || table > header || count > (header - table) / 4)))
        return 0;

    size_t image = size - header;
    uint32_t rounded = (declared - header + 15) / 16;
    uint32_t minimum = rounded + word(file + 10);
    uint32_t maximum = rounded + word(file + 12);
    *grant = maximum < available / 16 ? (size_t)maximum : available / 16;
    /* SS precedes SP in the header, unlike a relocation record. */
    uint32_t stack = word(file + 14) * 16ul + word(file + 16);
    if (minimum > available / 16 || word(file + 10) > word(file + 12) ||
        relative_address(file + 20) >= image || word(file + 16) < 2 ||
        stack > *grant * 16ul)
        return 0;
    for (size_t i = 0; i < count; ++i) {
        if (relative_address(file + table + i * 4) + 2 > image)
            return 0;
    }

    state->cs = LOAD_SEGMENT + word(file + 22);
    state->ip = word(file + 20);
    state->ss = LOAD_SEGMENT + word(file + 14);
    state->reg[SP] = word(file + 16);
    for (size_t i = 0; i < count; ++i) {
        uint8_t *target = file + header + relative_address(file + table + i * 4);
        uint16_t value = word(target) + LOAD_SEGMENT;
        target[0] = (uint8_t)value;
        target[1] = (uint8_t)(value >> 8);
    }
    memmove(file, file + header, image);
    memset(file + image, 0, available - image);
    return 1;
}

const char *com_start(Cpu *cpu, DosBlocks *blocks, GuestMemory *memory,
                      size_t program_bytes, size_t size, const uint8_t *tail, size_t length)
{
    uint8_t *mem, *env;
    if (!cpu)
        return "invalid CPU state";
    if (!size || size > MZ_FILE_MAX)
        return "invalid COM size";
    int mz = 0;
    if (size >= 2) {
        uint8_t first, second;
        if (!guest_read8(memory, PSP_SEGMENT, COM_ENTRY, &first) ||
            !guest_read8(memory, PSP_SEGMENT, COM_ENTRY + 1, &second))
            return "invalid guest memory access";
        mz = first == 'M' && second == 'Z';
        if ((mz && size < 28) || (first == 'Z' && second == 'M'))
            return "MZ executable not supported";
    }
    if (!mz && size > COM_MAX)
        return "invalid COM size";
    if (length > COM_TAIL_MAX || (length && !tail))
        return "invalid command tail";
    if (!guest_borrow_mut(memory, PSP_SEGMENT, 0, SEGMENT_SIZE, &mem) ||
        !guest_borrow_mut(memory, ENV_SEGMENT, 0, sizeof environment, &env))
        return "invalid guest memory access";

    if (program_bytes < SEGMENT_SIZE || program_bytes % 16ul ||
        program_bytes > CONVENTIONAL_LIMIT - PSP_SEGMENT * 16ul)
        return "invalid DOS program block";
    const uint32_t paragraphs = program_bytes / 16ul;
    DosBlocks initial = {
        .memory = memory, .first = ENV_SEGMENT, .limit = PSP_SEGMENT + paragraphs,
        .used = 2, .records = {
            {ENV_SEGMENT, ENV_BYTES / 16ul, DOS_AUXILIARY, PSP_SEGMENT},
            {PSP_SEGMENT, paragraphs, DOS_PROGRAM, PSP_SEGMENT}
        }
    };
    uint16_t end_paragraph;
    if (!blocks || !dos_program_end(&initial, PSP_SEGMENT, &end_paragraph))
        return "invalid DOS program block";

    /* Both borrows and the entire partition are valid before the first write. */
    Cpu state ={
        .reg = {[SP] = 0xfffe}, .ip = COM_ENTRY, .flags = 0x0202,
        .cs = PSP_SEGMENT, .ds = PSP_SEGMENT, .es = PSP_SEGMENT, .ss = PSP_SEGMENT
    };
    if (mz) {
        uint8_t *file;
        if (size >= com_stage(memory, program_bytes, &file))
            return "invalid MZ image";
        size_t grant;
        if (!load_mz(&state, file, size, program_bytes - COM_ENTRY, &grant))
            return "invalid MZ image";
        if (grant + PSP_PARAGRAPHS < paragraphs) {
            initial.records[1].count = grant + PSP_PARAGRAPHS;
            end_paragraph = PSP_SEGMENT + initial.records[1].count;
            initial.records[2] = (DosBlock){end_paragraph, initial.limit - end_paragraph,
                                           DOS_FREE, 0};
            initial.used = 3;
        }
        memcpy(env, environment, sizeof environment);
        memcpy(env + 11, "EXE", 3);
    } else {
        memcpy(env, environment, sizeof environment);
        memset(mem + COM_ENTRY + size, 0, SEGMENT_SIZE - COM_ENTRY - size);
    }
    memset(mem, 0, COM_ENTRY);
    mem[0] = 0xcd;
    mem[1] = 0x20;
    mem[2] = (uint8_t)end_paragraph;
    mem[3] = (uint8_t)(end_paragraph >> 8);
    mem[0x2c] = (uint8_t)ENV_SEGMENT;
    mem[0x2d] = (uint8_t)(ENV_SEGMENT >> 8);
    mem[0x80] = (uint8_t)length;
    if (length)
        memcpy(mem + 0x81, tail, length);
    mem[0x81 + length] = '\r';

    *blocks = initial;
    *cpu = state;
    return NULL;
}

void bios_ticks(Cpu *cpu)
{
    /* Nominal noon, half of 001800B0h ticks per day. */
    cpu->reg[CX] = 0x000c;
    cpu->reg[DX] = 0x0058;
    cpu->reg[AX] = 0; /* AH is already zero; AL reports no rollover. */
}

enum { CURRENT_DRIVE = 2 }; /* Zero-based C:, as in the guest environment. */

void dos_current_drive(Cpu *cpu)
{
    cpu->reg[AX] = (cpu->reg[AX] & 0xff00u) | CURRENT_DRIVE;
}

const char *dos_current_directory(Cpu *cpu, GuestMemory *memory)
{
    uint8_t drive = (uint8_t)cpu->reg[DX]; /* Default or one-based drive. */
    if (drive != 0 && drive != CURRENT_DRIVE + 1) {
        cpu->reg[AX] = 15; /* Invalid drive */
        cpu->flags |= CPU_FLAG_CF;
        return NULL;
    }
    /* DOS omits the drive and leading backslash: root is just the NUL. */
    if (!guest_write8(memory, cpu->ds, cpu->reg[SI], 0))
        return "invalid DOS directory buffer";
    cpu->reg[AX] = 0x0100;
    cpu->flags &= ~CPU_FLAG_CF;
    return NULL;
}

void dos_set_dta(DosDta *dta, const Cpu *cpu)
{
    /* Preserve the exact pair, including aliases and unmapped addresses. */
    *dta = (DosDta){cpu->ds, cpu->reg[DX]};
}

void dos_get_dta(Cpu *cpu, const DosDta *dta)
{
    cpu->es = dta->segment;
    cpu->reg[BX] = dta->offset;
}

void dos_no_more_files(Cpu *cpu)
{
    cpu->reg[AX] = 0x0012; /* DOS error 18: no more files */
    cpu->flags |= CPU_FLAG_CF;
}

static uint16_t version_word(DosVersion version)
{
    switch (version) {
    case DOS_330: return 0x1e03;
    case DOS_400: return 0x0004;
    default: return 0;
    }
}

int dos_version_for(Cpu *cpu, DosVersion version)
{
    uint16_t word = version_word(version);
    if (!word)
        return 0;
    cpu->reg[AX] = word;
    cpu->reg[BX] = 0; /* OEM in BH, serial in BL:CX */
    cpu->reg[CX] = 0;
    return 1;
}

void dos_version(Cpu *cpu)
{
    dos_version_for(cpu, DOS_330);
}

void dos_set_vector(DosVectors *vectors, const Cpu *cpu)
{
    uint8_t number = (uint8_t)cpu->reg[AX];
    vectors->pairs[number] = (DosVector){cpu->ds, cpu->reg[DX]};
    vectors->present[number / 8] |= 1u << (number % 8);
}

static DosVector lookup_vector(const DosVectors *vectors, uint8_t number)
{
    DosVector pair = {0xf000, number};
    if (vectors->present[number / 8] & (1u << (number % 8)))
        pair = vectors->pairs[number];
    return pair;
}

void dos_get_vector(Cpu *cpu, const DosVectors *vectors)
{
    DosVector pair = lookup_vector(vectors, (uint8_t)cpu->reg[AX]);
    cpu->es = pair.segment;
    cpu->reg[BX] = pair.offset;
}

static void insufficient_memory(Cpu *cpu, uint16_t maximum)
{
    cpu->reg[AX] = 8;
    cpu->reg[BX] = maximum;
    cpu->flags |= CPU_FLAG_CF;
}

const char *dos_allocate_memory(Cpu *cpu, DosBlocks *blocks)
{
    uint16_t start, largest;
    uint16_t count = cpu->reg[BX];
    if (!dos_largest_free(blocks, PSP_SEGMENT, &largest))
        return "invalid DOS program block";
    if (!count || count > largest) {
        insufficient_memory(cpu, largest);
        return NULL;
    }
    DosBlockResult result = dos_allocate(blocks, PSP_SEGMENT, count, &start);
    if (result == DOS_BLOCK_INVALID)
        return "DOS allocation failed";
    if (result == DOS_BLOCK_NO_MEMORY) {
        insufficient_memory(cpu, largest);
        return NULL;
    }
    cpu->reg[AX] = start;
    cpu->flags &= ~CPU_FLAG_CF;
    return NULL;
}

const char *dos_resize_program(Cpu *cpu, DosBlocks *blocks)
{
    uint16_t maximum;
    if (!dos_owned_capacity(blocks, PSP_SEGMENT, cpu->es, &maximum))
        return "invalid DOS program block";

    uint16_t count = cpu->reg[BX];
    if (!maximum || !count || (cpu->es == PSP_SEGMENT && count < PSP_PARAGRAPHS)) {
        cpu->reg[AX] = 9; /* Invalid block */
        cpu->flags |= CPU_FLAG_CF;
    } else {
        DosBlockResult result = dos_resize(blocks, PSP_SEGMENT, cpu->es, count);
        if (result == DOS_BLOCK_INVALID)
            return "DOS program resize failed";
        if (result == DOS_BLOCK_NO_MEMORY)
            insufficient_memory(cpu, maximum);
        else
            cpu->flags &= ~CPU_FLAG_CF;
    }
    return NULL;
}

void dos_change_handle(Cpu *cpu, DosHandles *handles)
{
    uint16_t source = cpu->reg[BX];
    uint16_t target = cpu->reg[CX];
    uint8_t stream = dos_stream(handles, source);
    unsigned function = cpu->reg[AX] >> 8;
    if (stream == DOS_CLOSED || (function == 0x46 && target >= DOS_HANDLE_COUNT)) {
        cpu->reg[AX] = 6; /* invalid handle */
        cpu->flags |= CPU_FLAG_CF;
        return;
    }

    if (cpu->reg[AX] == 0x4400) {
        cpu->reg[DX] = 0; /* Redirected stream, no character-device capabilities. */
    } else if (cpu->reg[AX] == 0x4401) {
        /* A redirected file ignores DL. DH bit zero controls critical-error
         * delivery, which these streams never generate or expose on GET. */
        if (cpu->reg[DX] & 0xfe00u) {
            cpu->reg[AX] = 13; /* invalid data */
            cpu->flags |= CPU_FLAG_CF;
            return;
        }
        cpu->reg[AX] = 0x4400; /* AL is the previous low information byte. */
    } else if (function == 0x3e) {
        handles->slots[source] = DOS_CLOSED;
    } else if (function == 0x45) {
        for (target = 0; target < DOS_HANDLE_COUNT; ++target)
            if (handles->slots[target] == DOS_CLOSED)
                break;
        if (target == DOS_HANDLE_COUNT) {
            cpu->reg[AX] = 4; /* too many open files */
            cpu->flags |= CPU_FLAG_CF;
            return;
        }
        handles->slots[target] = stream;
        cpu->reg[AX] = target;
    } else { /* AH=46h: source was sampled before replacing the destination. */
        handles->slots[target] = stream;
    }
    cpu->flags &= ~CPU_FLAG_CF;
}

/* INT 21h AH=59h, BX=0. Only scalar results, never a device pointer. */
static void extended_error(Cpu *cpu, uint16_t error)
{
    uint16_t classification = 0; /* BH class, BL action */
    unsigned locus = 0;
    switch (error) {
    case 0: break;
    case 1: case 6: /* Application error, abort */
        classification = 0x0704;
        locus = 1;
        break;
    case 3: case 15: case 18: /* Not found, ask user, disk */
        classification = 0x0803;
        locus = 2;
        break;
    case 4: case 8: /* Resources exhausted, abort */
        classification = 0x0104;
        locus = error == 8 ? 5 : 1;
        break;
    case 9: /* Invalid memory block */
        classification = 0x0704;
        locus = 5;
        break;
    case 13: /* Invalid data */
        classification = 0x0904;
        locus = 1;
        break;
    case 25: /* Seek failure */
        classification = 0x0501;
        locus = 2;
        break;
    default: /* Unclassified DOS error */
        classification = 0x0d05;
        locus = 1;
        break;
    }
    cpu->reg[AX] = error;
    cpu->reg[BX] = classification;
    cpu->reg[CX] = (locus << 8) | (cpu->reg[CX] & 0xff);
    cpu->flags &= ~CPU_FLAG_CF;
}

typedef struct {
    size_t remaining;
    int (*take_break)(void);
    Console *console;
} ExecutionSlices;

/* DOS byte input and BIOS word input share one native event stream. */
static int console_input(Console *con, Cpu *cpu, unsigned fn)
{
    uint8_t ch = 0;
    int rc;
    if (fn == 0x0b) {
        rc = con->keyboard.scan ? 1 : keyboard_poll(&con->keyboard, 0);
        ch = rc > 0 ? 255 : 0;
    } else {
        rc = console_byte(&con->keyboard, fn != 6, &ch);
        if (fn == 6) {
            if (rc == 0)
                cpu->flags |= CPU_FLAG_ZF;
            else
                cpu->flags &= ~CPU_FLAG_ZF;
        }
        if (fn == 1 && rc > 0)
            text_tty(con->display, ch);
    }
    cpu->reg[AX] = (cpu->reg[AX] & 0xff00u) | ch;
    return rc >= 0;
}

static size_t refill_slice(void *context)
{
    ExecutionSlices *slices = context;
    Console *con = slices->console;
    if (con && con->active) {
        con->refresh(con->display, 0);
        if ((con->running ? keyboard_pump(&con->keyboard) : keyboard_poll(&con->keyboard, 0)) < 0)
            return 0;
        if (!slices->remaining && con->running)
            slices->remaining = COM_EXECUTION_BUDGET;
    }
    if (!slices->remaining || (slices->take_break && slices->take_break()))
        return 0;
    size_t grant = slices->remaining < COM_BREAK_INTERVAL ? slices->remaining : COM_BREAK_INTERVAL;
    slices->remaining -= grant;
    return grant;
}

ComResult com_run(GuestMemory *memory, size_t program_bytes, size_t size,
                  const uint8_t *tail, size_t length, DosVector pairs[DOS_VECTOR_COUNT],
                  int (*take_break)(void))
{
    return com_run_with_drive(memory, program_bytes, size, tail, length, pairs, take_break, NULL);
}

ComResult com_run_with_drive(GuestMemory *memory, size_t program_bytes, size_t size,
                             const uint8_t *tail, size_t length, DosVector pairs[DOS_VECTOR_COUNT],
                             int (*take_break)(void), const DosDrive *drive)
{
    const ComConfig config = {.drive = drive};
    return com_run_configured(memory, program_bytes, size, tail, length, pairs, take_break, &config);
}

ComResult com_run_configured(GuestMemory *memory, size_t program_bytes, size_t size,
                             const uint8_t *tail, size_t length, DosVector pairs[DOS_VECTOR_COUNT],
                             int (*take_break)(void), const ComConfig *config)
{
    const DosDrive *drive = config ? config->drive : NULL;
    DosVersion version = config ? config->version : DOS_330;
    if (!version_word(version))
        return (ComResult){.error = "invalid DOS version"};
    if (drive && !dos_drive_valid(drive))
        return (ComResult){.error = "invalid DOS drive"};
    GuestDataMode mode = version == DOS_400 ? GUEST_DOS4_DATA : GUEST_DOS_DATA;
    Cpu cpu;
    DosBlocks blocks;
    DosHandles handles = {{DOS_STDIN, DOS_STDOUT, DOS_OPAQUE}};
    /* Only this run's bitmap can make a scratch slot visible. */
    DosVectors vectors = {.pairs = pairs};
    DosDta dta = {PSP_SEGMENT, 0x80}; /* Initially shared with the command tail. */
    uint8_t cwd = 0;
    uint16_t last_error = 0;
    ComResult result = {0};
    if (!pairs) {
        result.error = "missing DOS vector storage";
        return result;
    }
    Console *term = config ? config->console : NULL;
    int sliced = take_break || term;
    ExecutionSlices slices = {COM_EXECUTION_BUDGET, take_break, term};
    size_t budget = sliced ? 0 : COM_EXECUTION_BUDGET;
    result.error = com_start(&cpu, &blocks, memory, program_bytes, size, tail, length);
    if (result.error)
        return result;
    for (;;) {
        uint8_t vector = 0;
        CpuStop stop = cpu_run_sliced(&cpu, memory, &budget, &vector, mode,
                                      sliced ? refill_slice : NULL, &slices);
        result.ip = cpu.ip;
        result.value = vector;
        if (stop == CPU_FETCH) {
            result.error = "invalid instruction fetch";
            return result;
        }
        if (stop == CPU_MEMORY) {
            result.error = "invalid guest memory access";
            return result;
        }
        if (stop == CPU_BUDGET) {
            if ((take_break && slices.remaining) || (term && term->keyboard.stopped))
                goto interrupted;
            result.error = "execution budget exhausted";
            return result;
        }
        if (stop == CPU_DIVIDE_ERROR) {
            result.error = "divide error";
            result.value = 0xf7;
            return result;
        }
        if (stop == CPU_UNSUPPORTED) {
            result.error = "unsupported opcode";
            return result;
        }
        if (stop != CPU_INT) {
            result.error = "CPU execution failure";
            return result;
        }
        result.ip -= 2; /* report the INT, not the following instruction */
        if (vector == 0x20) {
            result.value = 0;
            return result;
        }
        if (vector != 0x1a && vector != 0x21) {
            DosVector handler = lookup_vector(&vectors, vector);
            if (handler.segment != 0xf000 || handler.offset != vector) {
                stop = cpu_enter_interrupt(&cpu, memory, handler.segment, handler.offset);
                if (stop == CPU_OK)
                    continue;
                if (stop == CPU_MEMORY) {
                    result.error = "invalid guest memory access";
                    return result;
                }
            } else if (vector == 0x16 && config && config->console) {
                Console *con = config->console;
                if (!con->active && !con->acquire(1)) {
                    result.error = "keyboard unavailable";
                    return result;
                }
                unsigned fn = cpu.reg[AX] >> 8;
                if (con->active && (fn == 0 || fn == 16))
                    con->refresh(con->display, 1);
                int rc = bios_keyboard(&con->keyboard, &cpu);
                if (rc > 0 && con->running && (fn == 1 || fn == 17) &&
                    (cpu.flags & CPU_FLAG_ZF)) {
                    if (++con->empty_polls >= 4) {
                        con->empty_polls = 0;
                        con->idle();
                    }
                } else
                    con->empty_polls = 0;
                if (rc < 0)
                    goto interrupted;
                if (!rc) {
                    result.value = fn;
                    result.error = "unsupported INT 16h function";
                    return result;
                }
                continue;
            } else if (vector == 0x10 && config && config->console) {
                Console *con = config->console;
                unsigned fn = cpu.reg[AX] >> 8;
                if (fn == 0 && (uint8_t)(cpu.reg[AX] & 127) != 3) {
                    result.value = cpu.reg[AX] & 255;
                    result.error = "unsupported BIOS video mode";
                    return result;
                }
                if (fn == 0x12) {
                    if (bios_video(con->display, &cpu)) {
                        con->bios = 1;
                        continue;
                    }
                    result.value = fn;
                    result.error = "unsupported INT 10h function or argument";
                    return result;
                }
                if (fn == 14 && !con->active && !con->dos_out) {
                    uint8_t ch = cpu.reg[AX];
                    if (!host_write(&ch, 1)) {
                        result.error = "console write failed";
                        return result;
                    }
                }
                if (fn == 15 && !con->display) {
                    cpu.reg[AX] = 0x5003;
                    cpu.reg[BX] &= 255;
                    continue;
                }
                int present = fn != 14 && fn != 3 && fn != 8 && fn != 15;
                if (present)
                    con->bios = 1;
                if (!con->display || (present && !con->active))
                    con->display = con->acquire(present);
                if (!con->display || !bios_video(con->display, &cpu)) {
                    result.value = fn;
                    result.error = con->display ? "unsupported INT 10h function or argument"
                                                : "text display unavailable";
                    return result;
                }
                continue;
            } else if (vector == 0x2f &&
                       (cpu.reg[AX] == 0xb700 ||
                        (cpu.reg[AX] == 0xb707 && cpu.reg[BX] == 0))) {
                /* APPEND is absent. AL already reports absence on query,
                 * and disabling an absent extension needs no state change. */
                continue;
            } else if (version == DOS_400 && vector == 0x2f && cpu.reg[AX] == 0x0500) {
                /* No resident IFSFUNC provider. AL is already zero. */
                continue;
            } else if (version == DOS_400 && vector == 0x2f && cpu.reg[AX] == 0x122e) {
                /* No resident message provider. Keep the caller's ES:DI
                 * fallback and accept only the five read selectors. */
                uint8_t dl = (uint8_t)cpu.reg[DX];
                if (dl <= 8 && !(dl & 1))
                    continue;
            }
            result.error = "unsupported interrupt";
            return result;
        }

        result.value = (uint8_t)(cpu.reg[AX] >> 8);
        if (vector == 0x1a) {
            if (result.value != 0) {
                result.error = "unsupported INT 1Ah function";
                return result;
            }
            bios_ticks(&cpu);
            continue;
        }

        Console *con = config ? config->console : NULL;
        if (con && result.value == 6 && (uint8_t)cpu.reg[DX] != 255) {
            uint8_t ch = (uint8_t)cpu.reg[DX];
            if (con->dos_out)
                text_tty(con->display, ch);
            else if (!host_write(&ch, 1)) {
                result.error = "console write failed";
                return result;
            }
            cpu.reg[AX] = 0x0600 | ch;
            continue;
        }
        if (con && (con->dos_in || result.value == 6 || result.value == 11) && (result.value == 1 || result.value == 7 ||
            result.value == 8 || result.value == 11 ||
            (result.value == 6 && (uint8_t)cpu.reg[DX] == 255))) {
            if (con->active && result.value != 6 && result.value != 11)
                con->refresh(con->display, 1);
            if (!console_input(con, &cpu, result.value))
                goto interrupted;
            continue;
        }
        if (con && (result.value == 1 || result.value == 7 || result.value == 8)) {
            uint8_t ch;
            if (host_read_stdin(&ch, 1) != 1) {
                result.error = "console input ended";
                return result;
            }
            if (result.value == 1 && !con->dos_out && !host_write(&ch, 1)) {
                result.error = "console write failed";
                return result;
            }
            if (result.value == 1 && con->dos_out)
                text_tty(con->display, ch);
            cpu.reg[AX] = (cpu.reg[AX] & 0xff00) | ch;
            continue;
        }
        if (result.value == 0x4c) {
            result.value = (uint8_t)cpu.reg[AX];
            return result;
        }
        if (result.value == 0x59 && cpu.reg[BX] == 0) {
            extended_error(&cpu, last_error);
            continue;
        }
        if (config && config->mapped &&
            mapped_service(config->mapped, &cpu, memory, dta, result.value, &result.error)) {
            if (result.error) return result;
            if (result.value == 0x19 || result.value == 0x0e) continue;
            goto dos_status;
        }
        if (result.value == 0x19) {
            dos_current_drive(&cpu);
            continue;
        }
        if (result.value == 0x1a) {
            dos_set_dta(&dta, &cpu);
            continue;
        }
        if (result.value == 0x25) {
            dos_set_vector(&vectors, &cpu);
            continue;
        }
        if (result.value == 0x2f) {
            dos_get_dta(&cpu, &dta);
            continue;
        }
        if (result.value == 0x30) {
            dos_version_for(&cpu, version);
            continue;
        }
        if (cpu.reg[AX] == 0x3700) { /* Query the fixed DOS switch character. */
            cpu.reg[DX] = (cpu.reg[DX] & 0xff00u) | '/';
            continue;
        }
        if (result.value == 0x35) {
            dos_get_vector(&cpu, &vectors);
            continue;
        }
        if (drive && result.value == 0x0e) {
            /* DL is zero-based. Selecting C: succeeds and all other requests
             * leave C: selected. AL counts drive letters through C:. */
            cpu.reg[AX] = (cpu.reg[AX] & 0xff00u) | (CURRENT_DRIVE + 1);
            continue;
        }
        if (drive && cpu.reg[AX] == 0x6900) {
            /* The metadata has no media ID. Never access the DS:DX buffer. */
            uint8_t number = (uint8_t)cpu.reg[BX];
            cpu.reg[AX] = number && number != CURRENT_DRIVE + 1 ? 15 : 1;
            cpu.flags |= CPU_FLAG_CF;
            goto dos_status;
        }
        if (drive && result.value == 0x3b) {
            dos_chdir(&cpu, memory, drive, &cwd);
            goto dos_status;
        }
        if (drive && result.value == 0x47) {
            result.error = dos_getcwd(&cpu, memory, drive, cwd);
            if (result.error)
                return result;
            goto dos_status;
        }
        if (result.value == 0x4e || result.value == 0x4f) {
            if (drive)
                dos_search_validated(&cpu, memory, dta, drive, cwd);
            else
                dos_no_more_files(&cpu);
            goto dos_status;
        }
        if (cpu.reg[AX] == 0x6300) {
            if (version == DOS_400 && guest_dbcs_available(memory)) {
                cpu.ds = DBCS_SEGMENT;
                cpu.reg[SI] = DBCS_OFFSET;
                cpu.flags &= ~CPU_FLAG_CF;
            } else {
                cpu.reg[AX] = 0x63ff;
                cpu.flags |= CPU_FLAG_CF;
            }
            continue;
        }
        if (cpu.reg[AX] == 0x6506) { /* No extended country collating table. */
            cpu.reg[AX] = 1; /* DOS invalid function */
            cpu.flags |= CPU_FLAG_CF;
            goto dos_status;
        }
        Document *doc = con ? con->document : NULL;
        int opening = result.value == 0x3d || result.value == 0x3c;
        int changing = result.value == 0x41 || result.value == 0x56;
        if (doc && (opening || changing || result.value == 0x43 || ((result.value == 0x3f || result.value == 0x40 ||
            result.value == 0x42) && dos_stream(&handles, cpu.reg[BX]) == DOS_DOCUMENT))) {
            unsigned slot = 0xffff;
            if (changing && memchr(handles.slots, DOS_DOCUMENT, sizeof handles.slots)) {
                cpu.reg[AX] = 5;
                cpu.flags |= CPU_FLAG_CF;
                goto dos_status;
            }
            if (opening) {
                for (unsigned i = 0; i < DOS_HANDLE_COUNT; ++i) {
                    if (handles.slots[i] == DOS_DOCUMENT) {
                        slot = 0xffff;
                        break;
                    }
                    if (i >= 5 && handles.slots[i] == DOS_CLOSED && slot == 0xffff)
                        slot = i;
                }
            }
            unsigned err = document_io(doc, memory, &cpu, slot);
            if (err) {
                cpu.reg[AX] = err;
                cpu.flags |= CPU_FLAG_CF;
            } else {
                if (opening)
                    handles.slots[slot] = DOS_DOCUMENT;
                cpu.flags &= ~CPU_FLAG_CF;
            }
            goto dos_status;
        }
        if (result.value == 0x3e || cpu.reg[AX] == 0x4400 || cpu.reg[AX] == 0x4401 ||
            result.value == 0x45 || result.value == 0x46) {
            /* Force-duplicate implicitly closes its target on success. */
            int closing = (result.value == 0x3e || result.value == 0x46) &&
                dos_stream(&handles, cpu.reg[result.value == 0x46 ? CX : BX]) == DOS_DOCUMENT;
            dos_change_handle(&cpu, &handles);
            if (doc && closing && !(cpu.flags & CPU_FLAG_CF) &&
                !memchr(handles.slots,DOS_DOCUMENT,sizeof handles.slots)) {
                Document *closed = document_active(doc);
                if (closed->dirty) {
                    closed->saved = 1;
                    closed->dirty = 0;
                }
                doc->staging = 0;
            }
            goto dos_status;
        }
        if (result.value == 0x42) {
            dos_seek_input(&cpu, &handles);
            goto dos_status;
        }
        if (result.value == 0x3f) {
            /* A synchronous host read may return an error on Ctrl+C. */
            if (take_break && take_break())
                goto interrupted;
            if (con && con->dos_in && dos_stream(&handles, cpu.reg[BX]) == DOS_STDIN && cpu.reg[CX]) {
                uint8_t *dst;
                if (!guest_borrow_mut(memory, cpu.ds, cpu.reg[DX], cpu.reg[CX], &dst)) {
                    result.error = "invalid DOS read buffer";
                    return result;
                }
                con->refresh(con->display, 1);
                if (console_byte(&con->keyboard, 1, dst) != 1)
                    goto interrupted;
                cpu.reg[AX] = 1;
                cpu.flags &= ~CPU_FLAG_CF;
            } else
                result.error = dos_input(&cpu, memory, &handles);
            if (take_break && take_break())
                goto interrupted;
        } else if (result.value == 0x47)
            result.error = dos_current_directory(&cpu, memory);
        else if (result.value == 0x48)
            result.error = dos_allocate_memory(&cpu, &blocks);
        else if (result.value == 0x4a)
            result.error = dos_resize_program(&cpu, &blocks);
        else
            result.error = dos_output(&cpu, memory, &handles);
        if (result.error)
            return result;
        /* Character output preserves the caller's carry. */
        if (result.value == 0x02 || result.value == 0x09)
            continue;
dos_status:
        /* Only services reporting a DOS error in AX participate. */
        if (cpu.flags & CPU_FLAG_CF)
            last_error = cpu.reg[AX];
    }
interrupted:
    result.interrupted = 1;
    result.ip = cpu.ip;
    return result;
}
