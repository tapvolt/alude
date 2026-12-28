# 0045 — Report APPEND absent on the default multiplex vector

At `8811501` the saved host diagnostic stopped at IP=0447h with status 10,
empty stdout and unsupported INT 2Fh. Static bytes at 0444h load AX=B700h.
The next instruction after the interrupt tests AL. This identifies a query,
without establishing any subsequent directory behavior.

At Microsoft MS-DOS revision `2d04cacc5322951f187bb17e017c12920ac8ebe2`,
[TREEQU.INC lines 99–107](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE/TREEQU.INC#L99) separates B700h from
the version, get and set operations.
[TREE.ASM lines 638–646](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE/TREE.ASM#L638) branches around the version
call when AL is zero. [APPEND.ASM line 179](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/APPEND/APPEND.ASM#L179)
identifies the multiplex number. These are static observations.

An absent resident extension is independent of the version word and the
catalog. Under both profiles, keep the zero AL supplied by the exact query
and preserve all other state. Previously both profiles stopped here and
the 4.00 message test included B700h as a negative control. Replace that
control with B702h and keep [the five address reads](0043-default-message-queries.md)
exclusive to 4.00. Do not install a vector, search extra directories or
infer support for any other function from this reply.
