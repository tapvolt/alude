#include "keyboard.h"

int keyboard_poll(Keyboard *k, int wait)
{
    if (k->stopped)
        return -1;
    if (!k->ready) {
        int rc = k->poll(wait, &k->key, &k->modifiers);
        if (rc < 0) {
            k->stopped = 1;
            return -1;
        }
        k->ready = rc != 0;
    }
    return k->ready;
}

int bios_keyboard(Keyboard *k, Cpu *cpu)
{
    unsigned fn = cpu->reg[AX] >> 8;
    if (fn == 2) {
        cpu->reg[AX] = 0x0200 | k->modifiers;
        return 1;
    }
    if (fn != 0 && fn != 1 && fn != 16 && fn != 17)
        return 0;
    int peek = fn & 1;
    int available = keyboard_poll(k, !peek);
    if (available < 0)
        return -1;
    if (peek) {
        if (!available) {
            cpu->flags |= CPU_FLAG_ZF;
            return 1;
        }
        cpu->flags &= ~CPU_FLAG_ZF;
    } else {
        if (!available)
            return -1;
        k->ready = 0;
    }
    cpu->reg[AX] = k->key;
    return 1;
}

int console_byte(Keyboard *k, int wait, uint8_t *byte)
{
    if (k->scan) {
        *byte = k->scan;
        k->scan = 0;
        return 1;
    }
    int status = keyboard_poll(k, wait);
    if (status == 1) {
        *byte = (uint8_t)k->key;
        if (!*byte)
            k->scan = k->key >> 8;
        k->ready = 0;
    }
    return status;
}
