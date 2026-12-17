# Give both PUSH SP encodings the same 8086 behaviour

Model `FF F4` like `54`: save `(old SP − 2) mod 65536`, not the original register value returned by the operand reader. Otherwise a following `POP DX` would recover different values depending on how the same register push was encoded. Compute the saved word without changing SP until the checked stack write succeeds.

`ndisasm` identifies `FF F0`–`FF F7` as the eight register pushes. That establishes the decoding, not which SP is saved. The [AMD D8088 captures](../../tests/8088.inc) show `54` saving `DD0Eh` from `DD10h` and `2E03h` from `2E05h`. They do **not** cover `FF F4`. Encoding parity is a compatibility choice pending direct hardware evidence, not a result from the [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main).

Apply the rule only when the PUSH source is the SP register. `FF 34` reads the word at DS:SI even if that word equals SP. `CALL SP` and `JMP SP` use the original SP as a target.
