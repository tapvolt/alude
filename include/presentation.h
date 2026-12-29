#ifndef ALUDE_PRESENTATION_H
#define ALUDE_PRESENTATION_H
#include "text_display.h"

/* Backend state belongs to one CLI invocation. poll returns -1 on cancellation,
 * zero if idle, 1 with a BIOS AX word. wait permits sleeping. */
int screen_interactive(int output);
void screen_idle(void);
int screen_live(void);
int screen_open(void);
int screen_poll(int wait, uint16_t *key, uint8_t *modifiers);
void screen_present(const TextDisplay *display, int force);
void screen_close(void);
extern const uint8_t text_font[256][8];
#endif
