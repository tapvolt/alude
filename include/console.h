#ifndef ALUDE_CONSOLE_H
#define ALUDE_CONSOLE_H
#include "text_display.h"
#include "keyboard.h"
#include "document.h"

/* Borrowed by one run. A request for presentation can promote a lazy backend. */
typedef struct Console {
    TextDisplay *display;
    TextDisplay *(*acquire)(int present);
    int active;
    int dos_in, dos_out;
    int running;
    unsigned empty_polls;
    void (*idle)(void);
    int mapped, bios;
    Keyboard keyboard;
    Document *document;
    void (*refresh)(const TextDisplay *, int);
} Console;
#endif
