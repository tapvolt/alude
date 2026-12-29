#include <proto/dos.h>
#include "presentation.h"
#include "render.h"
#include <devices/inputevent.h>
#include <graphics/gfxbase.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <string.h>

#ifndef __KICK13__
#error Build with -mcrt=nix13
#endif

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
static struct Screen *screen;
static struct Window *window;
static TextFrame frame;
static const TextDisplay *visible;
static ULONG last_sec, last_us, blink_sec, blink_us;
static int first, phase, cancelled, printed;

static void paint(void *ctx, unsigned col, unsigned row, uint8_t ch,
                  uint8_t fg, uint8_t bg, uint8_t cursor_mask)
{
    struct BitMap *bm = ctx;
    unsigned stride = bm->BytesPerRow;
    unsigned offset = row * 8 * stride + col;
    for (unsigned plane = 0; plane < 4; ++plane) {
        UBYTE *dst = bm->Planes[plane] + offset;
        unsigned bit = 1u << plane;
        UBYTE paper = (bg & bit) ? 255 : 0;
        UBYTE ink = (fg & bit) ? 255 : 0;
        for (unsigned y = 0; y < 8; ++y) {
            UBYTE dots = (cursor_mask & (1u << y)) ? 255 : text_font[ch][y];
            *dst = paper ^ (dots & (ink ^ paper));
            dst += stride;
        }
    }
}

void screen_idle(void)
{
    if (window) WaitTOF();
}

int screen_live(void)
{
    return window != NULL;
}

int screen_open(void)
{
    static UWORD colors[16] = {
        0x000, 0x00a, 0x0a0, 0x0aa, 0xa00, 0xa0a, 0xa50, 0xaaa,
        0x555, 0x55f, 0x5f5, 0x5ff, 0xf55, 0xf5f, 0xff5, 0xfff
    };
    struct NewScreen ns = {
        .Width = 640, .Height = 200, .Depth = 4, .ViewModes = HIRES,
        .Type = CUSTOMSCREEN, .BlockPen = 1
    };
    struct NewWindow nw = {
        .Width = 640, .Height = 200, .Type = CUSTOMSCREEN,
        .DetailPen = 0xff, .BlockPen = 0xff,
        .IDCMPFlags = IDCMP_RAWKEY | IDCMP_INTUITICKS,
        .Flags = WFLG_BORDERLESS | WFLG_BACKDROP | WFLG_ACTIVATE |
                 WFLG_SIMPLE_REFRESH | WFLG_NOCAREREFRESH
    };
    if (screen) return 0;
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 33);
    if (!IntuitionBase) goto fail;
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 33);
    if (!GfxBase) goto fail;
    screen = OpenScreen(&ns);
    if (!screen) goto fail;
    ShowTitle(screen, FALSE);
    nw.Screen = screen;
    window = OpenWindow(&nw);
    if (!window) goto fail;
    LoadRGB4(&screen->ViewPort, colors, 16);
    WaitBlit();
    memset(&frame, 0, sizeof frame);
    first = phase = 1;
    cancelled = printed = 0;
    return 1;
fail:
    screen_close();
    return 0;
}

/* Unsigned seconds subtraction also handles a carry across the second. */
static int elapsed(ULONG sec, ULONG us, ULONG old_sec, ULONG old_us, ULONG interval)
{
    return sec - old_sec > 1 || (sec - old_sec) * 1000000UL + us - old_us >= interval;
}

void screen_present(const TextDisplay *display, int force)
{
    ULONG sec, us;
    if (!window) return;
    CurrentTime(&sec, &us);
    if (!first && !force && !elapsed(sec, us, last_sec, last_us, 40000)) return;
    if (first || elapsed(sec, us, blink_sec, blink_us, 500000)) {
        if (!first) phase = !phase;
        blink_sec = sec;
        blink_us = us;
    }
    last_sec = sec;
    last_us = us;
    visible = display;
    text_render(&frame, display, first, phase, paint, &screen->BitMap);
    first = 0;
    printed = force;
}

/* US Amiga raw positions. The keypad supplies PC navigation when unshifted. */
static uint16_t translate(unsigned raw, unsigned q)
{
    static const struct { uint8_t scan, normal, shifted; } keys[0x60] = {
        {41,'`','~'}, {2,'1','!'}, {3,'2','@'}, {4,'3','#'}, {5,'4','$'},
        {6,'5','%'}, {7,'6','^'}, {8,'7','&'}, {9,'8','*'}, {10,'9','('},
        {11,'0',')'}, {12,'-','_'}, {13,'=','+'}, {43,'\\','|'},
        [0x10]={16,'q','Q'}, {17,'w','W'}, {18,'e','E'}, {19,'r','R'},
        {20,'t','T'}, {21,'y','Y'}, {22,'u','U'}, {23,'i','I'}, {24,'o','O'},
        {25,'p','P'}, {26,'[','{'}, {27,']','}'},
        [0x20]={30,'a','A'}, {31,'s','S'}, {32,'d','D'}, {33,'f','F'},
        {34,'g','G'}, {35,'h','H'}, {36,'j','J'}, {37,'k','K'}, {38,'l','L'},
        {39,';',':'}, {40,39,'"'}, {43,'\\','|'},
        [0x30]={86,'<','>'}, {44,'z','Z'}, {45,'x','X'}, {46,'c','C'},
        {47,'v','V'}, {48,'b','B'}, {49,'n','N'}, {50,'m','M'},
        {51,',','<'}, {52,'.','>'}, {53,'/','?'},
        [0x40]={57,32,32}, {14,8,8}, {15,9,0}, {28,13,13}, {28,13,13},
        {1,27,27}, {83,0,0},
        [0x4a]={74,'-','-'}, [0x4c]={72,0,0}, {80,0,0}, {77,0,0}, {75,0,0},
        [0x5a]={26,'(', '('}, {27,')',')'}, {53,'/','/'}, {55,'*','*'},
        {78,'+','+'}, {82,0,0}
    };
    static const uint8_t pad[10] = {82,79,80,81,75,76,77,71,72,73};
    int shift = q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT);
    int ctrl = q & IEQUALIFIER_CONTROL;
    int alt = q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT);
    if (raw >= 0x60) return 0;
    if (raw >= 0x50 && raw <= 0x59)
        return ((alt ? 104 : ctrl ? 94 : shift ? 84 : 59) + raw - 0x50) << 8;
    if (raw == 0x0f || (raw >= 0x1d && raw <= 0x1f) ||
        (raw >= 0x2d && raw <= 0x2f) || (raw >= 0x3d && raw <= 0x3f)) {
        unsigned digit = raw == 0x0f ? 0 : (raw >> 4) * 3 + (raw & 15) - 15;
        return (pad[digit] << 8) | (shift ? '0' + digit : 0);
    }
    if (raw == 0x3c) return shift ? 0x532e : 0x5300;
    unsigned scan = keys[raw].scan;
    unsigned ch = keys[raw].normal;
    if (!scan) return 0;
    if (ch >= 'a' && ch <= 'z') {
        if (q & IEQUALIFIER_CAPSLOCK) shift = !shift;
        if (ctrl) ch &= 31;
        else if (shift) ch = keys[raw].shifted;
    } else if (ctrl && ch == 13) ch = 10;
    else if (ctrl && ch == 8) ch = 127;
    else if (ctrl && ch >= '[' && ch <= ']') ch &= 31;
    else if (shift) ch = keys[raw].shifted;
    return (scan << 8) | (alt ? 0 : ch);
}

int screen_poll(int wait, uint16_t *key, uint8_t *modifiers)
{
    if (!window) {
        BPTR in = Input();
        if (!in || (!wait && !WaitForChar(in, 0)))
            return 0;
        UBYTE ch;
        if (Read(in, &ch, 1) != 1)
            return wait ? -1 : 0;
        *key = ch;
        *modifiers = 0;
        return 1;
    }
    if (cancelled) return -1;
    struct MsgPort *port = window->UserPort;
    ULONG ready = 1UL << port->mp_SigBit;
    for (;;) {
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
            cancelled = 1;
            return -1;
        }
        struct IntuiMessage *msg;
        while ((msg = (struct IntuiMessage *)GetMsg(port))) {
            ULONG kind = msg->Class;
            UWORD raw = msg->Code, q = msg->Qualifier;
            ReplyMsg((struct Message *)msg);
            if (kind == IDCMP_INTUITICKS && wait && visible)
                screen_present(visible, 0);
            if (kind != IDCMP_RAWKEY) continue;
            *modifiers = ((q & IEQUALIFIER_RSHIFT) ? 1 : 0) |
                         ((q & IEQUALIFIER_LSHIFT) ? 2 : 0) |
                         ((q & IEQUALIFIER_CONTROL) ? 4 : 0) |
                         ((q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) ? 8 : 0) |
                         ((q & IEQUALIFIER_CAPSLOCK) ? 64 : 0);
            if (raw & 0x80) continue;
            uint16_t word = translate(raw, q);
            if (word == 0x2e03) {
                cancelled = 1;
                return -1;
            }
            if (word) {
                *key = word;
                return 1;
            }
        }
        if (!wait) return 0;
        if (Wait(ready | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
            cancelled = 1;
            return -1;
        }
    }
}

void screen_close(void)
{
    if (window) {
        /* Give a final frame a short reading interval, interruptible by a key. */
        if (printed && !cancelled) {
            for (unsigned tick = 0; tick < 100; ++tick) {
                uint16_t key;
                uint8_t mods;
                if (screen_poll(0, &key, &mods)) break;
                WaitTOF();
            }
        }
        visible = NULL;
        CloseWindow(window);
        window = NULL;
    }
    if (screen) {
        CloseScreen(screen);
        screen = NULL;
    }
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    GfxBase = NULL;
    IntuitionBase = NULL;
}

int screen_interactive(int output)
{
    BPTR file = output ? Output() : Input();
    return file && IsInteractive(file);
}
