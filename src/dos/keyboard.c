#include "keyboard.h"

/* One native poll per live slice, including when a program leaves the
 * first key pending. Drop excess typeahead at the DOS queue limit. */
int keyboard_pump(Keyboard *k)
{
    if (!k->ready || k->stopped)
        return keyboard_poll(k, 0);
    uint16_t key;
    int rc = k->poll(0, &key, &k->modifiers);
    if (rc < 0) {
        k->stopped = 1;
        return -1;
    }
    if (rc && k->count < 15) {
        k->pending[(k->head + k->count) % 15] = key;
        ++k->count;
    }
    return 1;
}

static void consume(Keyboard *k)
{
    if (k->count) {
        k->key = k->pending[k->head];
        k->head = (k->head + 1) % 15;
        --k->count;
    } else
        k->ready = 0;
}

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
        consume(k);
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
        consume(k);
    }
    return status;
}
