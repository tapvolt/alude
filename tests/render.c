#include "render.h"
#include "presentation.h"
#include <assert.h>
#include <stdio.h>

static TextDisplay d;
static TextFrame f;
static uint8_t glyph, ink, paper, mask;
static void sample(void *ctx, unsigned x, unsigned y, uint8_t c, uint8_t fg, uint8_t bg, uint8_t cursor)
{
    assert(ctx == &d && x < 80 && y < 25);
    glyph = c;
    ink = fg;
    paper = bg;
    mask = cursor;
}

int main(void)
{
    text_reset(&d, 0);
    assert(text_render(&f,&d,1,1,sample,&d) == 2000);
    assert(text_render(&f,&d,0,1,sample,&d) == 0);
    assert(text_locate(&d,0,1,1));
    assert(text_render(&f,&d,0,1,sample,&d) == 2 && mask == 0xc0);
    d.start = 32;
    assert(text_render(&f,&d,0,1,sample,&d) == 1 && mask == 0);
    d.bytes[0][0] = 0xc4;
    d.bytes[0][1] = 0x9e;
    assert(text_render(&f,&d,0,1,sample,&d) == 1 && ink == 14 && paper == 1 && glyph == 0xc4);
    assert(text_render(&f,&d,0,0,sample,&d) == 1 && glyph == 32);
    d.blink = 0;
    assert(text_render(&f,&d,0,0,sample,&d) == 1 && glyph == 0xc4 && paper == 9);
    d.page = 1;
    assert(text_render(&f,&d,0,1,sample,&d) == 1);
    assert(text_render(&f,&d,0,0,sample,&d) == 0);
    d.cursor[1].col = 80;
    d.cursor[1].row = 0;
    d.bytes[1][160] = 65;
    assert(text_render(&f,&d,0,1,sample,&d) == 1 && mask == 0);
    unsigned row = 0;
    for (unsigned i = 0; i < 8; ++i) {
        row |= text_font[0xc4][i];
        assert(text_font[0xb3][i] && text_font[0xdb][i] == 255);
    }
    assert(row == 255);
    puts("render OK");
    return 0;
}
