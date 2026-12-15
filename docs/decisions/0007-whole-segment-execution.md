# Allow execution throughout the mapped COM segment

**Implemented in Phase 2E.** See [execution bounds](../architecture/runtime.md#execution-bounds).

ALUDE aims to run unmodified x86 DOS software on AmigaOS. An 8086 does not know where a COM file ended. Programs can copy instructions elsewhere in RAM and run them, as the [FIND unpacker](../research/freedos-find.md#load-and-unpack) is predicted to do. Allow instruction fetches and control transfers anywhere in the mapped 64 KiB COM segment by default, including the PSP, stack and zero-filled space. Fetch current guest bytes. No opt-in mode, execution bitmap or packer-specific exceptions.

This supersedes only the image-and-stub execution restriction in [0002](0002-bounded-com-control-flow.md). The loader still needs the file length for validation and zero-fill. It is not a CPU access limit. A bad jump or an operand extending past EOF may now consume data or zeros instead of immediately faulting. We accept that loss of early diagnostics rather than guessing which guest writes are code or maintaining two execution policies.

The host allocation remains a hard limit. Keep checked accesses, the ban on words starting at `FFFFh`, [fault ordering](0003-control-transfer-faults.md) for genuinely invalid targets and the [execution budget](0006-repeat-budget.md). No 16-bit near target is unmapped in a full COM segment. This decision grants no host memory, device or filesystem access and does not make ALUDE a sandbox. Larger guest memory requires a separate translation and allocation design.
