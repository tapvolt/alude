#ifndef ALUDE_TEXT_DISPLAY_H
#define ALUDE_TEXT_DISPLAY_H

#include <stdint.h>

enum { TEXT_COLS = 80, TEXT_ROWS = 25, TEXT_CELLS = 2000,
       TEXT_PAGE = 4096, TEXT_PAGES = 8 };
typedef struct {
    uint8_t col, row;
} TextCursor;

typedef struct {
    uint8_t bytes[TEXT_PAGES][TEXT_PAGE];
    TextCursor cursor[TEXT_PAGES];
    uint8_t page, start, end, blink;
} TextDisplay;

void text_reset(TextDisplay *d, int preserve);
int text_locate(TextDisplay *d, unsigned page, unsigned col, unsigned row);
int text_cell(const TextDisplay *d, unsigned page, unsigned col, unsigned row,
              uint8_t *ch, uint8_t *attr);
void text_repeat(TextDisplay *d, unsigned page, uint8_t ch, int attr, unsigned count);
int text_scroll(TextDisplay *d, unsigned left, unsigned top, unsigned right,
                unsigned bottom, unsigned lines, int down, uint8_t attr);
void text_tty(TextDisplay *d, uint8_t ch);

#endif
