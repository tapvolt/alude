#include "keyboard.h"
#include <assert.h>
#include <stdio.h>

static int calls;
static int poll_key(int wait, uint16_t *word, uint8_t *shift)
{
    ++calls;
    if (calls == 1)
        return 0;
    if (calls == 2) {
        assert(wait);
        *word = 0x1e61;
        *shift = 4;
        return 1;
    }
    if (calls > 3)
        return -1;
    *word = 0x4800;
    *shift = 0;
    return 1;
}

static int burst(int wait, uint16_t *word, uint8_t *mods)
{
    assert(!wait);
    *mods = 0;
    *word = ++calls;
    return calls == 20 ? -1 : 1;
}

int main(void)
{
    Keyboard k = {.poll = poll_key};
    Cpu cpu = {.flags = CPU_FLAG_CF};
    cpu.reg[AX] = 0x0112;
    assert(bios_keyboard(&k,&cpu)==1 && cpu.flags==(CPU_FLAG_CF|CPU_FLAG_ZF));
    assert(cpu.reg[AX]==0x0112 && calls==1);
    cpu.reg[AX] = 0;
    assert(bios_keyboard(&k,&cpu)==1 && cpu.reg[AX]==0x1e61 && calls==2);
    cpu.reg[AX] = 0x0200;
    assert(bios_keyboard(&k,&cpu)==1 && cpu.reg[AX]==0x0204);
    for (unsigned i=0; i<3; i++) {
        cpu.reg[AX]=0x0100;
        assert(bios_keyboard(&k,&cpu)==1 && cpu.reg[AX]==0x4800);
        assert(cpu.flags==CPU_FLAG_CF && calls==3);
    }
    uint8_t byte = 3;
    assert(console_byte(&k,0,&byte)==1 && byte==0);
    assert(console_byte(&k,1,&byte)==1 && byte==0x48 && calls==3);
    assert(console_byte(&k,1,&byte)<0 && calls==4);
    k = (Keyboard){.poll = burst};
    calls = 0;
    for (int i = 0; i < 19; ++i)
        assert(keyboard_pump(&k) == 1 && k.key == 1);
    for (int i = 1; i < 16; ++i)
        assert(console_byte(&k,0,&byte) == 1 && byte == i);
    assert(k.key == 16 && keyboard_pump(&k) == -1 && k.stopped);
    puts("keyboard OK");
    return 0;
}
