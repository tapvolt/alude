# Bound COM execution before expanding control flow

> [Decision 0007](0007-whole-segment-execution.md) supersedes the image and PSP fetch restrictions. [Decision 0006](0006-repeat-budget.md) refines the budget for repeated copies.

Control flow changes the original straight-line COM interpreter from a finite
scan into potentially unbounded guest execution. Keep the one-segment model,
but make every fetch, stack access and branch target checked against it. The
only executable PSP bytes are the initial `CD 20` stub; this preserves normal
COM `RET` termination without treating the zero-filled PSP or unloaded segment
space as code.

A caller-owned instruction budget spans resumptions after intercepted DOS
interrupts. The current COM runtime supplies one million instructions. It is
simple, deterministic and gives a later interactive host loop a natural yield
seam without threads or scheduler machinery.

Guest words are always assembled from bytes. A word at `FFFFh` faults rather
than wrapping to `0000h`, intentionally preferring a bounded allocation over
full 8086 offset-wrap fidelity. Segment-register changes remain unsupported;
ModR/M retains whether DS or SS would be selected so that a future segment
translation layer has the necessary semantic boundary.
