#include "com.h"
#include "host.h"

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
