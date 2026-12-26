#include "com.h"
#include "host.h"

void dos_seek_input(Cpu *cpu, const DosHandles *handles)
{
    uint16_t error;
    if (cpu->reg[AX] != 0x4201) {
        error = 1; /* unsupported origin */
    } else if (dos_stream(handles, cpu->reg[BX]) != DOS_STDIN) {
        error = 6; /* invalid input handle */
    } else {
        uint32_t bits = ((uint32_t)cpu->reg[CX] << 16) | cpu->reg[DX];
        /* Convert the two's-complement pattern without out-of-range casts. */
        int32_t delta = bits <= INT32_MAX ? (int32_t)bits : -1 - (int32_t)~bits;
        long position = host_seek_stdin(delta);
        if (position >= 0 && position <= INT32_MAX) {
            cpu->reg[AX] = (uint16_t)position;
            cpu->reg[DX] = (uint16_t)((uint32_t)position >> 16);
            cpu->flags &= ~CPU_FLAG_CF;
            return;
        }
        error = 25; /* seek error */
    }
    cpu->reg[AX] = error;
    cpu->flags |= CPU_FLAG_CF;
}

const char *dos_input(Cpu *cpu, GuestMemory *memory, const DosHandles *handles)
{
    if (!cpu)
        return "invalid CPU state";
    if (dos_stream(handles, cpu->reg[BX]) != DOS_STDIN) {
        cpu->reg[AX] = 6; /* DOS invalid handle */
        cpu->flags |= CPU_FLAG_CF;
        return NULL;
    }

    uint16_t requested = cpu->reg[CX];
    long count = 0;
    if (requested) {
        uint8_t *buffer;
        if (!guest_borrow_mut(memory, cpu->ds, cpu->reg[DX], requested, &buffer))
            return "invalid DOS read buffer";
        count = host_read_stdin(buffer, requested);
        if (count < 0 || count > requested)
            return "standard input read failed";
    }
    cpu->reg[AX] = (uint16_t)count;
    cpu->flags &= ~CPU_FLAG_CF;
    return NULL;
}
