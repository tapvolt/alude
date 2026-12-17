# Keep RETF within the current code segment

Support only unprefixed `CB` with a saved CS **equal to the live CS**. This subset of 8086 `RETF` handles the `PUSH CS` and near call in the [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main) and manually built frames alike. Check the frame, not the preceding instructions, a PSP constant or DOS ownership.

Accepting any mapped CS:IP would let the guest execute in the environment below the PSP or in RAM above the [COM segment](0007-whole-segment-execution.md). Even `1001:00F9` and `1000:0109` name the same byte but give different windows for fall-through, near transfers and CS-relative data. Defer general far transfers until we decide when execution may move between segments.

Read IP at SS:SP and CS at SS:(SP+2) as two stack words, reversing two pushes. SP wraps between words (`FFFEh` then `0000h`), unlike a contiguous `LES`/`LDS` operand. Neither word may start at `FFFFh`. An incomplete word gives `CPU_MEMORY` before any target check. A different CS gives `CPU_UNSUPPORTED` reporting `CB` regardless of mapping. Only then can an unmapped byte at CS:IP give `CPU_FETCH`.

As with [near returns](0003-control-transfer-faults.md), charge once on fetch and leave the frame and registers intact at the opcode on failure. On success set IP and advance SP by four modulo 65,536. Never load CS or clear the frame.
