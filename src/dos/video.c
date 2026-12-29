#include "bios_video.h"

int bios_video(TextDisplay *d, Cpu *cpu)
{
    unsigned ax = cpu->reg[AX], bx = cpu->reg[BX], dx = cpu->reg[DX];
    uint8_t ch = ax, page = bx >> 8, attr = bx;
    /* Colour text profile, base EGA memory class, feature bits clear,
     * 80-column colour switches. No page access or mode transition. */
    if ((ax >> 8) == 0x12) {
        if ((bx & 0xff) != 0x10)
            return 0;
        cpu->reg[BX] = 0;
        cpu->reg[CX] = 7;
        return 1;
    }
    switch (ax >> 8) {
    case 0:
        if ((ch & 0x7f) != 3)
            return 0;
        text_reset(d, ch & 0x80);
        cpu->reg[AX] = (ax & 0xff00) | 0x30;
        break;
    case 1:
        d->start = cpu->reg[CX] >> 8;
        d->end = cpu->reg[CX];
        break;
    case 2:
        if (page >= TEXT_PAGES)
            return 0;
        /* BIOS stores both raw cursor bytes. A program may park the
         * cursor just beyond the right edge without touching any cell. */
        d->cursor[page] = (TextCursor){dx & 255, dx >> 8};
        break;
    case 3:
        if (page >= TEXT_PAGES)
            return 0;
        cpu->reg[CX] = ((unsigned)d->start << 8) | d->end;
        cpu->reg[DX] = ((unsigned)d->cursor[page].row << 8) | d->cursor[page].col;
        break;
    case 5:
        if (ch >= TEXT_PAGES)
            return 0;
        d->page = ch;
        break;
    case 6:
    case 7: {
        /* Clip the inclusive lower corner before performing any arithmetic. */
        unsigned right = dx & 255, bottom = dx >> 8;
        if (right >= TEXT_COLS)
            right = TEXT_COLS - 1;
        if (bottom >= TEXT_ROWS)
            bottom = TEXT_ROWS - 1;
        return text_scroll(d, cpu->reg[CX] & 255, cpu->reg[CX] >> 8, right,
                           bottom, ch, (ax >> 8) == 7, page);
    }
    case 8: {
        uint8_t c, a;
        if (page >= TEXT_PAGES ||
            !text_cell(d,page,d->cursor[page].col,d->cursor[page].row,&c,&a))
            return 0;
        cpu->reg[AX] = ((unsigned)a << 8) | c;
        break;
    }
    case 9:
    case 10:
        if (page >= TEXT_PAGES)
            return 0;
        text_repeat(d, page, ch, (ax >> 8) == 9 ? (int)attr : -1, cpu->reg[CX]);
        break;
    case 14:
        text_tty(d, ch);
        break;
    case 15:
        cpu->reg[AX] = (TEXT_COLS << 8) | 3;
        cpu->reg[BX] = ((unsigned)d->page << 8) | attr;
        break;
    default:
        if (ax != 0x1003 || bx > 1)
            return 0;
        d->blink = attr;
    }
    return 1;
}
