# Start with an independent, bounded 8086 interpreter

[EMU2](../research/engines.md) is a close functional match, but adopting its global memory, CPU state and licensing would constrain the 68000 port before we have measurements. Use original C, a single 64 KiB COM segment and explicit interrupt exits to DOS; keep this interpreter as the correctness reference. This trades instruction coverage for a small testable first build, not a claim of better speed.
