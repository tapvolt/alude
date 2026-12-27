# 37. Model an 8086 with no attached numeric coprocessor

Assume a fixed low TEST input. WAIT can finish immediately. For ESC the
8086 still decodes the address and reads a word for a memory operand.
No attached device takes the bus to finish a transfer or perform arithmetic.
See Intel, [The 8086 Family User’s Manual, Numerics Supplement](https://ethw-images.s3.us-east-va.perf.cloud.ovh.us/ethw/2/2f/Intel_8086_family_users_numeric_supp.pdf),
[TEST and WAIT, PDF p. 37](https://ethw-images.s3.us-east-va.perf.cloud.ovh.us/ethw/2/2f/Intel_8086_family_users_numeric_supp.pdf#page=37)
and [dummy read, PDF p. 22](https://ethw-images.s3.us-east-va.perf.cloud.ovh.us/ethw/2/2f/Intel_8086_family_users_numeric_supp.pdf#page=22).

The BWK awk startup probe reaches WAIT before an initialization escape.
Its control-word destination was cleared by guest code. Leaving that word
alone lets the guest test the result itself. Skipping the memory read would
hide address faults. Fabricating a control word could advertise a device
that the interpreter cannot supply.

A program that assumes hardware without checking may silently consume
stale data. Execution past an escape cannot establish numeric correctness.
There is no x87 state, software interrupt emulation for floating point,
busy interval, host FPU use or exception delivery in this model.
