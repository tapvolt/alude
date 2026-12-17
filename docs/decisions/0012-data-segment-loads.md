# Check data accesses, not loaded segment values

Support unprefixed `MOV DS,r/m16` and `MOV ES,r/m16` together. [DOS startup](../research/freedos-find.md#turbo-c-before-and-after-main) reloads DS from a register, and the [environment](0011-dos-environment.md) can be reached directly with `MOV DS,[002Ch]`. Both source forms use the existing operand reader. Resolve the source with the old registers before replacing the destination.

A segment value names a paragraph, not an allocation. Accept any 16-bit value: a program can use ES as scratch, and a valid access need not have a mapped offset zero or a whole 64 KiB window. For example, `01FE:0000` is unmapped in the CLI but `01FE:0010` names the first environment byte. Check each actual access against the [fixed guest map](0008-guest-memory.md), never against DOS ownership. All mapped bytes, including aliases and RAM above the COM window, are now reachable as data. Callers must not map private guard bytes.

This decision originally rejected CS, SS and fields 4–7 to keep code and stack in the COM window. [Decision 0021](0021-stack-segment-loads.md) supersedes the SS restriction after considering stack switching and interrupt inhibition through the following instruction. CS and fields 4–7 remain unsupported.
