# Model the guest interrupt flag without interrupt delivery

The [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main) lists `CLI` and `STI` in decoded `017Ah`–`01F0h` and proposes guest IF only. It gives no exact sites, surrounding bytes, ordering or observed FLAGS. `01D6h` is the [resize interrupt](0018-program-resize.md). Neither opcode has a [local 8088 capture](../../tests/8088.inc).

Keep IF in the guest FLAGS word rather than treating these instructions as no-ops. Unprefixed `CLI` clears bit 9 and `STI` sets it immediately. IF controls maskable external interrupts, not software `INT`. Leave interception independent of IF and [saved vectors](0014-vector-storage.md). Never change host interrupt masks or signals.

When `STI` enables interrupts, the 8086 inhibits recognition of maskable external interrupts through the following instruction. ALUDE delivers none, so there is no pending interrupt or inhibition state to save across stops. Delaying the flag change or executing the next instruction as part of `STI` would give the wrong state at a budget boundary. Revisit inhibition before adding asynchronous delivery. [Decision 0021](0021-stack-segment-loads.md) revisits it for stack segment loads and supersedes this decision’s fixed-SS assumption. CS stays fixed.
