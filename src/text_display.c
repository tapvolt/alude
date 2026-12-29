#include "text_display.h"
#include <string.h>

static uint8_t *cell(TextDisplay *d, unsigned p, unsigned x, unsigned y)
{
    return d->bytes[p] + 2 * (y * TEXT_COLS + x);
}

static void fill(uint8_t *dst, unsigned count, uint8_t ch, int attr)
{
    while (count--) {
        dst[0] = ch;
        if (attr >= 0)
            dst[1] = (uint8_t)attr;
        dst += 2;
    }
}

void text_reset(TextDisplay *d, int preserve)
{
    if (!preserve)
        for (unsigned i = 0; i < TEXT_PAGES; i++)
            fill(d->bytes[i], TEXT_PAGE / 2, ' ', 7);
    memset(d->cursor, 0, sizeof d->cursor);
    d->page = 0;
    d->start = 6;
    d->end = 7;
    d->blink = 1;
}

static int valid(unsigned page, unsigned col, unsigned row)
{
    return page < TEXT_PAGES && col < TEXT_COLS && row < TEXT_ROWS;
}

int text_locate(TextDisplay *d, unsigned p, unsigned x, unsigned y)
{
    if (!valid(p, x, y))
        return 0;
    d->cursor[p] = (TextCursor){x,y};
    return 1;
}

int text_cell(const TextDisplay *d, unsigned p, unsigned x, unsigned y,
              uint8_t *ch, uint8_t *attr)
{
    if (!valid(p, x, y))
        return 0;
    unsigned i = 2 * (y * TEXT_COLS + x);
    *ch = d->bytes[p][i];
    *attr = d->bytes[p][i + 1];
    return 1;
}

void text_repeat(TextDisplay *d, unsigned p, uint8_t ch, int attr, unsigned count)
{
    if (p >= TEXT_PAGES)
        return;
    TextCursor pos = d->cursor[p];
    if (!valid(p, pos.col, pos.row))
        return;
    unsigned left = TEXT_CELLS - (pos.row * TEXT_COLS + pos.col);
    fill(cell(d, p, pos.col, pos.row), count < left ? count : left, ch, attr);
}

int text_scroll(TextDisplay *d, unsigned l, unsigned t, unsigned r,
                unsigned b, unsigned n, int down, uint8_t attr)
{
    if (l > r || t > b || !valid(d->page, r, b))
        return 0;
    unsigned height = b - t + 1, width = r - l + 1;
    if (!n || n > height)
        n = height;
    for (unsigned i = 0; i < height; i++) {
        unsigned y = down ? b - i : t + i;
        uint8_t *dst = cell(d, d->page, l, y);
        if (i + n < height)
            memcpy(dst, cell(d, d->page, l, down ? y - n : y + n), 2 * width);
        else
            fill(dst, width, ' ', attr);
    }
    return 1;
}

void text_tty(TextDisplay *d, uint8_t ch)
{
    TextCursor *pos = &d->cursor[d->page];
    if (!valid(d->page, pos->col, pos->row))
        return;
    switch (ch) {
    case 7: return;
    case 8:
        if (pos->col)
            --pos->col;
        return;
    case 13: pos->col = 0; return;
    case 10: break;
    default:
        *cell(d, d->page, pos->col, pos->row) = ch;
        if (++pos->col < TEXT_COLS)
            return;
        pos->col = 0;
    }
    if (++pos->row == TEXT_ROWS) {
        --pos->row;
        text_scroll(d, 0, 0, TEXT_COLS-1, TEXT_ROWS-1, 1, 0, 7);
    }
}
