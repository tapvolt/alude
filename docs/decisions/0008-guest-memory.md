# Translate guest addresses independently of DOS ownership

**Implemented in Phase 2H, steps 1–5.** CLI image read, COM startup, DOS buffers and interpreter accesses share one checked map. DOS accounts for paragraphs separately and supplies the launch value at PSP:0002.

Give the CPU, COM loader and DOS one checked segment:offset translation into caller-owned bytes, initially mapping only `[10000h, 20000h)`. Keep DOS paragraph ownership in a separate host-side table: different logical addresses can name the same byte, and neither a segment register nor a writable DOS header proves ownership. This preserves [whole-segment execution](0007-whole-segment-execution.md) without allocating a low-memory prefix or making DOS bookkeeping a CPU access check.

Reject ranges that cross the offset limit, the 20-bit address limit or the mapping rather than wrapping into unrelated bytes. This trades 8086 bus fidelity for predictable faults. Defer guest-visible memory control blocks until software needs to inspect them; headers would consume real mapped paragraphs, including one before the PSP.

Use one live PSP and at most eight records per run. This internal bound fits a fragmented test arena while keeping the whole table small (128 bytes with the pinned 68000 compiler). Validate edits on a temporary copy before publishing them. This costs one more table during an edit but avoids heap allocation and rollback. A required split can fail even with enough free paragraphs; revisit the bound before offering allocation to guests.

[Decision 0011](0011-dos-environment.md) now backs one paragraph before the PSP for the DOS environment. The map and arena start at that auxiliary block, not at the program. Translation and ownership remain separate.

See the [contract, examples and migration tests](../architecture/guest-memory.md). Phase 2H adds no guest RAM or guest operations.
