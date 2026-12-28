# 0046 — Accept a request to disable absent APPEND

The saved production case at f08669d stopped at IP=0498h on INT 2Fh
with status 10 and empty stdout. Static bytes at 0493h load AX=B707h
and clear BX before the interrupt. The [pinned TREE source](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE/TREE.ASM#L685)
requests APPEND off even when the installation check indicates absence.
The operands are inferred from code, without a live register capture.

[Decision 0045](0045-append-installation.md) previously rejected every
nonzero AL in the B7h group. Accept exactly B707h with the full BX zero
on the default vector. Both profiles lack a resident APPEND provider,
so there is no state to change. Preserve registers and flags and charge
one interrupt unit. Guest handlers retain precedence. Nonzero BX and
B702h remain unsupported. This adds no host search or path access.
