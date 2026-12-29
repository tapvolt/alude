#ifndef ALUDE_DOS_LAYOUT_H
#define ALUDE_DOS_LAYOUT_H

/* One mapped environment paragraph immediately below the program block. */
#define PSP_SEGMENT 0x0200u
#define ENV_SEGMENT (PSP_SEGMENT - 1u)
/* Immutable two-byte data view just below the environment. */
#define DBCS_SEGMENT (ENV_SEGMENT - 1u)
#define DBCS_OFFSET 0x000eu
#define DBCS_LINEAR (DBCS_SEGMENT * 16ul + DBCS_OFFSET)
#define ENV_BYTES ((PSP_SEGMENT - ENV_SEGMENT) * 16ul)

#endif
