#include "bios_video.h"
#include <assert.h>
#include <stdio.h>

static TextDisplay d;

static void check(unsigned p, unsigned x, unsigned y, unsigned ch, unsigned attr)
{
    uint8_t a, c;
    assert(text_cell(&d,p,x,y,&c,&a) && c == ch && a == attr);
}

static void bios(void)
{
    Cpu cpu = {.flags=0x203};
    uint16_t *r = cpu.reg;
    for (unsigned selector = 0; selector <= 255; ++selector) {
        r[AX] = 0x12ab;
        r[BX] = 0xff00 | selector;
        r[CX] = 0x5aa5;
        r[DX] = 0xabcd;
        int ok = bios_video(NULL, &cpu);
        assert(ok == (selector == 0x10));
        assert(r[AX] == 0x12ab && r[DX] == 0xabcd && cpu.flags == 0x203);
        assert(r[BX] == (ok ? 0 : (0xff00 | selector)));
        assert(r[CX] == (ok ? 7 : 0x5aa5));
    }
    r[AX] = 3;
    assert(bios_video(&d,&cpu) && r[AX] == 0x30);
    r[AX] = 0x500 + 3;
    assert(bios_video(&d,&cpu));
    r[AX] = 0x0f00;
    r[BX] = 0xf0;
    assert(bios_video(&d,&cpu) && r[AX] == 0x5003 && r[BX] == 0x3f0);
    r[AX] = 0x0100;
    r[CX] = 0x2007;
    assert(bios_video(&d,&cpu));
    r[AX] = 0x0200;
    r[DX] = 0x184f;
    assert(bios_video(&d,&cpu));
    r[AX] = 0x09da;
    r[CX] = 42;
    assert(bios_video(&d,&cpu));
    r[AX] = 0x0a41;
    assert(bios_video(&d,&cpu));
    r[AX] = 0x0800;
    assert(bios_video(&d,&cpu) && r[AX] == 0xf041);
    r[AX] = 0x0300;
    assert(bios_video(&d,&cpu) && r[DX] == 0x184f && r[CX] == 0x2007);
    r[AX] = 0x0e58;
    assert(bios_video(&d,&cpu));
    check(3,79,23,'X',0xf0);
    r[CX] = 0;
    r[AX] = 0x0701;
    assert(bios_video(&d,&cpu));
    check(3,79,24,'X',0xf0);
    r[AX] = 0x0600;
    assert(bios_video(&d,&cpu));
    check(3,79,24,' ',3);
    r[AX] = 0x0200;
    r[BX] = 0x0300;
    r[DX] = 0x1850;
    assert(bios_video(&d,&cpu));
    r[DX] = 0;
    r[AX] = 0x0300;
    assert(bios_video(&d,&cpu) && r[DX] == 0x1850);
    r[AX] = 0x0200;
    r[DX] = 0xffff;
    assert(bios_video(&d,&cpu));
    text_repeat(&d, 3, '!', 5, 0xffff);
    text_tty(&d, '!');
    check(3,79,24,' ',3);
    r[AX] = 0x0600;
    r[BX] = 0x1e00;
    r[CX] = 0x184f;
    r[DX] = 0x1850;
    assert(bios_video(&d,&cpu));
    check(3,79,24,' ',0x1e);
    check(3,78,24,' ',3);
    r[CX] = 0x1850;
    assert(!bios_video(&d,&cpu));
    r[AX] = 0x1003;
    r[BX] = 0;
    assert(bios_video(&d,&cpu) && !d.blink);
    r[AX] = 0x13;
    assert(!bios_video(&d,&cpu) && d.page == 3 && cpu.flags == 0x203);
    r[AX] = 0x508;
    assert(!bios_video(&d,&cpu) && d.page == 3);
}

int main(void)
{
    text_reset(&d, 0);
    assert(d.page == 0 && d.blink && d.start == 6 && d.end == 7);
    for (unsigned p = 0; p < 8; p++) {
        for (unsigned y = 0; y < 25; y++)
            for (unsigned x = 0; x < 80; x++)
                check(p,x,y,32,7);
        assert(text_locate(&d,p,79,24));
        text_repeat(&d,p,0xdb,0xf0+p,65535);
        check(p,79,24,0xdb,0xf0+p);
        assert(d.bytes[p][4000] == ' ');
    }
    uint8_t a = 4;
    assert(!text_cell(&d,8,0,0,&a,&a) && a == 4);
    assert(!text_locate(&d,0,80,0) && !text_locate(&d,0,0,25));
    assert(!text_scroll(&d,1,0,0,0,1,1,0));
    assert(!text_scroll(&d,0,0,79,25,0,0,0));
    d.page = 7;
    text_tty(&d,'!');
    check(7,79,23,'!',0xf7);
    check(7,79,24,' ',7);
    text_tty(&d,8);
    text_tty(&d,7);
    assert(!d.cursor[7].col && d.cursor[7].row == 24);
    text_reset(&d,1);
    check(1,79,24,0xdb,0xf1);
    assert(d.cursor[1].row == 0 && d.page == 0);
    for (unsigned i = 0; i < 25; i++) {
        text_locate(&d,0,0,i);
        text_repeat(&d,0,'A'+i,i,80);
    }
    assert(text_scroll(&d,2,1,4,4,2,1,0xfe));
    check(0,2,1,' ',0xfe);
    check(0,4,4,'C',2);
    check(0,5,4,'E',4);
    assert(text_scroll(&d,2,1,4,4,2,0,3));
    check(0,4,2,'C',2);
    check(0,4,3,' ',3);
    assert(text_scroll(&d,0,0,79,24,0,0,1));
    text_repeat(&d,0,0x80,-1,1);
    check(0,0,24,128,1);
    text_tty(&d,13);
    text_tty(&d,10);
    check(0,0,23,128,1);
    bios();
    puts("text pages OK");
    return 0;
}
