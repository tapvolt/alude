#ifndef ALUDE_BIOS_VIDEO_H
#define ALUDE_BIOS_VIDEO_H

#include "cpu.h"
#include "text_display.h"

/* Default BIOS mode 03h. Return false without modifying registers on rejection. */
int bios_video(TextDisplay *d, Cpu *cpu);
#endif
