# 0028 — Stop on unsigned word divide errors

A redirected program reached `F7 F3` with DX:AX=0000:0002 and BX=000Ah.
Support the general unprefixed unsigned word operation, including an odd
memory divisor and sources that alias either result register.

ALUDE intercepts interrupts and has no guest exception dispatcher. A zero
divisor and quotient overflow therefore return `CPU_DIVIDE_ERROR` at the
instruction start. The CLI reports the opcode and IP with status 10.
This permits diagnosis without dispatching a guest vector or touching
the stack. Fault IP follows the interpreter's rollback convention. A physical
8086 divide trap can save the following IP.

Compare the original DX with the checked divisor before host division.
For nonzero d the quotient fits exactly when the unsigned dividend is
less than d × 65536, equivalently DX < d. The same guard catches zero.
ALUDE retains all undefined arithmetic flags for repeatable execution.
The [runtime contract](../architecture/runtime.md#unsigned-word-division)
defines the success and fault ordering.
