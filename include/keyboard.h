#ifndef ALUDE_KEYBOARD_H
#define ALUDE_KEYBOARD_H
#include "cpu.h"

/* Keep peeks stable while continuing to service cancellation on live screens. DOS consumes
 * an extended key in two reads. A BIOS peek never consumes that word. */
typedef struct {
    int (*poll)(int wait, uint16_t *key, uint8_t *modifiers);
    uint16_t key;
    uint8_t modifiers, scan;
    int ready, stopped;
    uint16_t pending[15];
    unsigned count, head;
} Keyboard;

int keyboard_pump(Keyboard *k);
int keyboard_poll(Keyboard *k, int wait);
int bios_keyboard(Keyboard *k, Cpu *cpu);
int console_byte(Keyboard *k, int wait, uint8_t *byte);
#endif
