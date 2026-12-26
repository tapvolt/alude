# Resize only the running program’s DOS block

The [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main) reports `[3240h]=1000h`, `[323Eh]=0` and a minimum check of `((8236h + 1000h) >> 4) + 1 = 0924h` paragraphs. It places INT 21h/AH=4Ah at decoded offset `01D6h` with ES=PSP and BX=`1000h` **for the historical layout** (`2000h − 1000h`). It reports no carry branch. The minimum check is not the request, and neither the later stack setup nor the BSS clear is part of the service.

Today the launch size is [PSP:0002 minus `0200h`](../architecture/conventional-ram.md#from-a-successful-allocation-to-a-dos-program), excluding the environment. The local evidence does not distinguish a fixed or capped `1000h` request from one using the full launch size. At 72 KiB both are the same; at 640 KiB one shrinks `9E00h` paragraphs to `1000h` and the other keeps `9E00h`. Test both synthetically. Neither is an observed FIND run. Trust review and independent DOS reference capture remain outstanding.

## Decision

Use the [per-run partition](0008-guest-memory.md), not a success stub. Require live ES to equal the launch PSP exactly. Ignore AL and use unsigned BX as the new total paragraph count. Keep at least the 16 paragraphs of the PSP, not necessarily the whole COM window. A smaller request (including zero) cannot describe a live program block, so treat it like an invalid ES: CF set, AX=`0009h`, BX unchanged. This is a local policy, not a claim about DOS 3.30.

Above the current size plus its immediate free successor, set CF and return AX=`0008h`, BX=that maximum total. Keep failure atomic rather than emulating DOS variants that partially grow on failure. Otherwise use `dos_resize` and clear CF, preserving AX and BX because no success payload is needed. Preserve all other flags and registers, including DX and CL, on every return. A malformed partition or an unexpected model failure is a runtime error, not a guest size limit. The launch records plus one free suffix need at most three of eight slots.

Leave PSP:0002 as launch information: neither consult nor refresh the writable word. There is no evidence requiring a write, and the table already tracks the current end. Shrinking changes accounting only. Code, stack and data can remain in released space; the fixed map, bytes, access checks and host allocation lifetime are unchanged. [Decision 0033](0033-paragraphs.md#owned-auxiliary-resize) extends this initial scope to allocation and owned auxiliary resize. Guest free and MCBs remain unsupported.
