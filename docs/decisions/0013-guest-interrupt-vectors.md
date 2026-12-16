# Give each guest interrupt vector a distinct, unmapped default

The [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main) saves four vectors at `0240h` for later restoration. It needs stable segment:offset pairs, not callable handlers. For INT 21h/AH=35h return `F000:00nn` in ES:BX for every vector number `nn` in AL. Preserve AX, all other non-result registers and FLAGS.

`F0000h`–`F00FFh` lie above even the 640 KiB conventional limit. These are synthetic guest values, not BIOS entry points or evidence that a service is installed. Unlike a shared null answer, distinct pairs keep the identity of saved vectors observable. [Check actual accesses](0012-data-segment-loads.md), not the returned words. Programs that inspect handler bytes or chain to handlers are not supported.

Every COM run starts with the same implicit defaults. Compute them on demand: no shared mutable state, 1 KiB table on the 68000 stack, extra allocation or mapping at `0000:0000`. When adding AH=25h, keep overrides in `com_run`, keyed by the full AL byte, and return the exact saved DS:DX words in preference to the default. Discard overrides on exit. Neither queries nor future replacements should redirect intercepted interrupts or consult host vectors.
