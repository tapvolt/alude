#ifndef ALUDE_CONSOLE_H
#define ALUDE_CONSOLE_H
#include "text_display.h"
#include "keyboard.h"

/* Borrowed by one run. A request for presentation can promote a lazy backend. */
typedef struct Console {
    TextDisplay *display;
    TextDisplay *(*acquire)(int present);
    int active;
    int mapped;
    Keyboard keyboard;
    void (*refresh)(const TextDisplay *, int);
} Console;
#endif
