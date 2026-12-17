# Use the full 8086 CL count for logical word shifts

The [block size, stack and BSS trace](../research/freedos-find.md#turbo-c-before-and-after-main) lists `D3` shifts in decoded `017Ah`–`01F0h` but gives no shift sites, ModR/M bytes, operands or live counts. `01D6h` is the [resize interrupt](0018-program-resize.md). The minimum check and later zero SP suggest useful **synthetic** examples: `9236h >> 4` plus one gives `0924h` paragraphs, and `1000h << 4` gives a zero 16-bit byte offset. Neither establishes FIND’s instruction sequence or its request at larger launch sizes.

Support unprefixed `SHL` (`SAL`) and `SHR` on any word register by CL. This covers both unsigned conversions without guessing a memory addressing mode or adding memory writes. The filter’s `D1 E3` shifts by one, a different encoding; the unpacker’s `83 D1 01` is ADC. Neither expands this slice.

Use all eight bits of the original CL, even when shifting CX. A five-bit mask would turn 32 into a no-op. Zero preserves all flags. Otherwise model the last bit shifted out: at 16 take the original low bit for SHL or high bit for SHR; above 16 both result and carry are zero. This lets one budget unit cover the operation without looping over the count. It is not a timing model.

Clear undefined AF as for logical operations, and clear OF for counts above one rather than leaking earlier flags into a branch. These and the carry rule at and above word width are deterministic interpreter choices, not hardware observations. The [local 8088 cases](../../tests/8088.inc) contain no `D3` captures.
