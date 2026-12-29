#include "render.h"

static uint8_t cursor_rows(const TextDisplay *d)
{
    unsigned first = d->start & 31, last = d->end & 31;
    if ((d->start & 32) || first >= 8 || first > last)
        return 0;
    if (last > 7)
        last = 7;
    return (uint8_t)((0xffu << first) & (0xffu >> (7 - last)));
}

unsigned text_render(TextFrame *f, const TextDisplay *d, int force, int phase,
                     PaintCell paint, void *ctx)
{
    TextCursor pos = d->cursor[d->page];
    unsigned cursor = pos.col < TEXT_COLS && pos.row < TEXT_ROWS
        ? pos.row * TEXT_COLS + pos.col : TEXT_CELLS;
    uint8_t mask = phase ? cursor_rows(d) : 0;
    unsigned count = 0;
    const uint8_t *src = d->bytes[d->page];
    uint8_t *dst = f->cells;
    for (unsigned i = 0; i < TEXT_CELLS; i++, src += 2, dst += 2) {
        uint8_t attr = src[1];
        uint8_t shape = i == cursor ? mask : 0;
        if (!force && src[0] == dst[0] && attr == dst[1] &&
            shape == (i == f->cursor ? f->mask : 0) &&
            (!(attr & 128) || (d->blink == f->blink && (!d->blink || phase == f->phase))))
            continue;
        dst[0] = src[0];
        dst[1] = attr;
        unsigned bg = (attr >> 4) & (d->blink ? 7 : 15);
        unsigned fg = attr & 15;
        uint8_t ch = d->blink && (attr & 128) && !phase ? ' ' : src[0];
        if (shape && fg == bg)
            fg ^= 15;
        paint(ctx, i % TEXT_COLS, i / TEXT_COLS, ch, fg, bg, shape);
        ++count;
    }
    f->cursor = cursor;
    f->mask = mask;
    f->phase = phase;
    f->blink = d->blink;
    return count;
}
