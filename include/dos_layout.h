#ifndef ALUDE_DOS_LAYOUT_H
#define ALUDE_DOS_LAYOUT_H

/* One mapped environment paragraph immediately below the program block. */
#define PSP_SEGMENT 0x0200u
#define ENV_SEGMENT (PSP_SEGMENT - 1u)
#define ENV_BYTES ((PSP_SEGMENT - ENV_SEGMENT) * 16ul)

#endif
