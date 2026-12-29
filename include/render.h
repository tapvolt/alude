#ifndef ALUDE_RENDER_H
#define ALUDE_RENDER_H
#include "text_display.h"

typedef struct TextFrame {
    uint8_t cells[2 * TEXT_CELLS];
    unsigned cursor;
    uint8_t mask, blink, phase;
} TextFrame;

typedef void (*PaintCell)(void *ctx, unsigned col, unsigned row, uint8_t ch,
                          uint8_t fg, uint8_t bg, uint8_t cursor_mask);

/* force on first frame or surface loss. phase != 0 shows blinking ink. */
unsigned text_render(TextFrame *frame, const TextDisplay *d, int force, int phase,
                     PaintCell paint, void *ctx);
#endif
