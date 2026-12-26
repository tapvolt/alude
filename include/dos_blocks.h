#ifndef ALUDE_DOS_BLOCKS_H
#define ALUDE_DOS_BLOCKS_H

#include "guest_memory.h"

#define DOS_BLOCK_LIMIT 8u
#define PSP_PARAGRAPHS 16u

typedef enum { DOS_PROGRAM, DOS_AUXILIARY, DOS_FREE, DOS_RESERVED } DosBlockKind;

typedef struct {
    uint32_t start, count; /* paragraphs */
    DosBlockKind kind;
    uint16_t owner; /* PSP segment, zero for free and reserved */
} DosBlock;

/* One live program per run. The fixed map outlives this host-side partition. */
typedef struct DosBlocks {
    const GuestMemory *memory;
    uint32_t first, limit; /* exclusive limit may be 10000h */
    unsigned used;
    DosBlock records[DOS_BLOCK_LIMIT];
} DosBlocks;

/* Validate the partition and return the program end if it fits PSP:0002.
 * On failure return zero and leave the output unchanged. */
int dos_program_end(const DosBlocks *blocks, uint16_t psp, uint16_t *end);

/* Current size plus the immediate free successor. Zero paragraphs means
 * no exact owned start. Invalid partitions fail without changing the output. */
int dos_owned_capacity(const DosBlocks *blocks, uint16_t psp, uint16_t start,
                       uint16_t *paragraphs);

/* Maximum total program paragraphs including adjacent free space above it.
 * On failed validation return zero and leave the output unchanged. */
int dos_program_capacity(const DosBlocks *blocks, uint16_t psp, uint16_t *paragraphs);

/* Internal outcomes, not DOS error numbers. Only the host records change;
 * failures leave both the partition and any output unchanged. */
typedef enum { DOS_BLOCK_OK, DOS_BLOCK_INVALID, DOS_BLOCK_NO_MEMORY } DosBlockResult;

int dos_largest_free(const DosBlocks *blocks, uint16_t psp, uint16_t *largest);
DosBlockResult dos_allocate(DosBlocks *blocks, uint16_t psp, uint32_t count, uint16_t *start);
DosBlockResult dos_resize(DosBlocks *blocks, uint16_t psp, uint16_t start, uint32_t count);
DosBlockResult dos_free(DosBlocks *blocks, uint16_t psp, uint16_t start);

#endif
