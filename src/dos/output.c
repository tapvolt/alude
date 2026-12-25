#include "com.h"
#include "host.h"

static const char *write_buffer(const Cpu *cpu, const GuestMemory *memory,
                                size_t count, const char *range_error)
{
    const uint8_t *buffer;
    if (!count)
        return NULL;
    if (!guest_borrow(memory, cpu->ds, cpu->reg[DX], count, &buffer))
        return range_error;
    return host_write(buffer, count) ? NULL : "console write failed";
}

const char *dos_output(Cpu *cpu, const GuestMemory *memory, const DosHandles *handles)
{
    const char *error;
    if (!cpu)
        return "invalid CPU state";
    switch (cpu->reg[AX] >> 8) {
    case 0x02: {
        uint8_t character = (uint8_t)cpu->reg[DX];
        if (!host_write(&character, 1))
            return "console write failed";
        cpu->reg[AX] = 0x0200u | character;
        return NULL;
    }
    case 0x09: {
        /* Check the delimiter before emitting anything. Don't wrap at FFFFh. */
        const char *missing = "unterminated DOS string";
        uint32_t offset = cpu->reg[DX];
        uint8_t byte;
        for (;;) {
            if (offset > UINT16_MAX || !guest_read8(memory, cpu->ds, (uint16_t)offset, &byte))
                return missing;
            if (byte == '$')
                break;
            ++offset;
        }
        error = write_buffer(cpu, memory, offset - cpu->reg[DX], missing);
        if (error)
            return error;
        cpu->reg[AX] = 0x0924; /* DOS returns the delimiter in AL */
        return NULL;
    }
    case 0x40:
        if (dos_stream(handles, cpu->reg[BX]) != DOS_STDOUT) {
            cpu->reg[AX] = 6; /* DOS invalid handle */
            cpu->flags |= CPU_FLAG_CF;
            return NULL;
        }
        error = write_buffer(cpu, memory, cpu->reg[CX], "DOS write exceeds COM segment");
        if (error)
            return error;
        cpu->reg[AX] = cpu->reg[CX];
        cpu->flags &= ~CPU_FLAG_CF;
        return NULL;
    default:
        return "unsupported INT 21h function";
    }
}
