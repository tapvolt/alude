#ifndef ALUDE_BIOS_VIDEO_H
#define ALUDE_BIOS_VIDEO_H

#include "cpu.h"
#include "text_display.h"

/* Only AH=12h may take a null display. Return false without modifying registers on rejection. */
int bios_video(TextDisplay *d, Cpu *cpu);
#endif
