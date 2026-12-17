# Return fixed BIOS ticks at nominal noon

The [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main) shows an unconditional INT 1Ah/AH=00h at decoded code offset `01FFh`. Startup stores CX:DX and does not use the rollover indicator on this path. The trace establishes neither the returned count nor a need for elapsed time.

Return `000Ch:0058h` in CX:DX on every query, half the conventional `001800B0h` ticks per day. Both words are nonzero and distinct, so a missed or reversed word is visible. Clear AL (no midnight rollover), leaving AH zero and preserving all other registers and FLAGS. As with [guest vectors](0014-vector-storage.md), interception is independent of the saved pair. Reject nonzero AH as `unsupported INT 1Ah function`, reporting AH rather than the now recognised vector number.

A constant needs no host clock, hardware, instruction counter or state across queries. It never advances or rolls over. Programs polling for a change can exhaust the execution budget. This reply is not a wall clock, timing source or source of entropy.
