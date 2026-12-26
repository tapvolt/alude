#include "dos_blocks.h"
#include <string.h>

#define PARAGRAPH_LIMIT 0x10000ul

/* Validate the caller and every record, not just the requested block.
 * Checking both endpoint bytes suffices because the map is contiguous. */
static const DosBlock *validated_program(const DosBlocks *blocks, uint16_t psp)
{
    const DosBlock *live = NULL;
    if (!blocks || !psp || !blocks->used || blocks->used > DOS_BLOCK_LIMIT ||
        blocks->first >= blocks->limit || blocks->limit > PARAGRAPH_LIMIT ||
        !guest_mapped(blocks->memory, (uint16_t)blocks->first, 0) ||
        !guest_mapped(blocks->memory, (uint16_t)(blocks->limit - 1), 15))
        return NULL;

    uint32_t next = blocks->first;
    for (unsigned i = 0; i < blocks->used; ++i) {
        const DosBlock *block = &blocks->records[i];
        if (block->start != next || !block->count || block->count > blocks->limit - next)
            return NULL;
        next += block->count;
        switch (block->kind) {
        case DOS_PROGRAM:
            if (live || block->start != psp || block->owner != psp ||
                block->count < PSP_PARAGRAPHS)
                return NULL;
            live = block;
            break;
        case DOS_AUXILIARY:
            if (block->owner != psp)
                return NULL;
            break;
        case DOS_FREE:
        case DOS_RESERVED:
            if (block->owner || (block->kind == DOS_FREE && i &&
                                 blocks->records[i - 1].kind == DOS_FREE))
                return NULL;
            break;
        default:
            return NULL;
        }
    }
    return next == blocks->limit ? live : NULL;
}

int dos_program_end(const DosBlocks *blocks, uint16_t psp, uint16_t *end)
{
    const DosBlock *block = validated_program(blocks, psp);
    if (!block || !end || block->start + block->count > UINT16_MAX)
        return 0;
    *end = (uint16_t)(block->start + block->count);
    return 1;
}

static unsigned owned_index(const DosBlocks *blocks, uint16_t psp, uint16_t start)
{
    /* Caller has validated the full partition and nonzero owner. */
    for (unsigned i = 0; i < blocks->used; ++i) {
        const DosBlock *block = &blocks->records[i];
        if (block->start == start && block->owner == psp)
            return i;
    }
    return DOS_BLOCK_LIMIT;
}

int dos_owned_capacity(const DosBlocks *blocks, uint16_t psp, uint16_t start,
                       uint16_t *paragraphs)
{
    if (!paragraphs || !validated_program(blocks, psp))
        return 0;
    unsigned i = owned_index(blocks, psp, start);
    if (i == DOS_BLOCK_LIMIT) {
        *paragraphs = 0;
        return 1;
    }
    uint32_t count = blocks->records[i].count;
    if (i + 1 < blocks->used && blocks->records[i + 1].kind == DOS_FREE)
        count += blocks->records[i + 1].count;
    /* An owned run begins above zero and ends at most at 10000h. */
    *paragraphs = (uint16_t)count;
    return 1;
}

int dos_program_capacity(const DosBlocks *blocks, uint16_t psp, uint16_t *paragraphs)
{
    return dos_owned_capacity(blocks, psp, psp, paragraphs);
}

int dos_largest_free(const DosBlocks *blocks, uint16_t psp, uint16_t *largest)
{
    if (!largest || !validated_program(blocks, psp))
        return 0;
    /* The program occupies at least 16 paragraphs, so every free run fits BX. */
    *largest = 0;
    for (unsigned i = 0; i < blocks->used; ++i) {
        const DosBlock *block = &blocks->records[i];
        if (block->kind == DOS_FREE && block->count > *largest)
            *largest = (uint16_t)block->count;
    }
    return 1;
}

static DosBlockResult commit(DosBlocks *blocks, const DosBlocks *next, uint16_t psp)
{
    if (!validated_program(next, psp))
        return DOS_BLOCK_INVALID;
    *blocks = *next;
    return DOS_BLOCK_OK;
}

/* Keep count paragraphs and insert the nonempty suffix as a new free run. */
static int split(DosBlocks *blocks, unsigned i, uint32_t count)
{
    DosBlock *block = &blocks->records[i];
    if (blocks->used == DOS_BLOCK_LIMIT)
        return 0;
    memmove(block + 2, block + 1, (blocks->used - i - 1) * sizeof *block);
    ++blocks->used;
    block[1] = (DosBlock){block->start + count, block->count - count, DOS_FREE, 0};
    block->count = count;
    return 1;
}

DosBlockResult dos_allocate(DosBlocks *blocks, uint16_t psp, uint32_t count, uint16_t *start)
{
    if (!start || !count || count > PARAGRAPH_LIMIT || !validated_program(blocks, psp))
        return DOS_BLOCK_INVALID;
    for (unsigned i = 0; i < blocks->used; ++i) {
        const DosBlock *block = &blocks->records[i];
        if (block->kind != DOS_FREE || block->count < count)
            continue;
        DosBlocks next = *blocks;
        if (block->count > count && !split(&next, i, count))
            return DOS_BLOCK_NO_MEMORY;
        next.records[i].kind = DOS_AUXILIARY;
        next.records[i].owner = psp;
        DosBlockResult result = commit(blocks, &next, psp);
        if (result == DOS_BLOCK_OK)
            *start = (uint16_t)block->start;
        return result;
    }
    return DOS_BLOCK_NO_MEMORY;
}

/* Adjacent records in a validated partition have a bounded combined size. */
static void absorb_free(DosBlocks *blocks, unsigned i)
{
    DosBlock *block = &blocks->records[i];
    if (i + 1 < blocks->used && block[1].kind == DOS_FREE) {
        block->count += block[1].count;
        memmove(block + 1, block + 2, (blocks->used - i - 2) * sizeof *block);
        --blocks->used;
    }
}

DosBlockResult dos_resize(DosBlocks *blocks, uint16_t psp, uint16_t start, uint32_t count)
{
    if (!validated_program(blocks, psp))
        return DOS_BLOCK_INVALID;
    unsigned i = owned_index(blocks, psp, start);
    if (i == DOS_BLOCK_LIMIT || !count || count > PARAGRAPH_LIMIT ||
        (blocks->records[i].kind == DOS_PROGRAM && count < PSP_PARAGRAPHS))
        return DOS_BLOCK_INVALID;
    if (count == blocks->records[i].count)
        return DOS_BLOCK_OK;

    /* Repartition just this block and its free successor, if any. */
    DosBlocks next = *blocks;
    absorb_free(&next, i);
    uint32_t available = next.records[i].count;
    if (count > available || (count < available && !split(&next, i, count)))
        return DOS_BLOCK_NO_MEMORY;
    return commit(blocks, &next, psp);
}

DosBlockResult dos_free(DosBlocks *blocks, uint16_t psp, uint16_t start)
{
    if (!validated_program(blocks, psp))
        return DOS_BLOCK_INVALID;
    unsigned i = owned_index(blocks, psp, start);
    if (i == DOS_BLOCK_LIMIT || blocks->records[i].kind != DOS_AUXILIARY)
        return DOS_BLOCK_INVALID;

    DosBlocks next = *blocks;
    next.records[i].kind = DOS_FREE;
    next.records[i].owner = 0;
    absorb_free(&next, i);
    if (i && next.records[i - 1].kind == DOS_FREE)
        absorb_free(&next, i - 1);
    return commit(blocks, &next, psp);
}
