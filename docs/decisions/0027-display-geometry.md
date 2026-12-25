# 0027 — Unavailable display dimensions for redirected programs

The DOS launcher redirects byte streams and has no display geometry.
A checked execution trace reached a byte load from 0040:004A. The external
MORE source tests zero columns and page size before choosing its own
defaults. Supplying an invented screen size would make an unverified
paging choice for the caller.

For DOS CPU data reads only, supply zero for the two little-endian words
at linear 044Ah (columns) and 044Ch (page size). This describes unavailable
geometry. It provides no screen, host memory, cursor, video interrupt or
writable BIOS data area. Keep the choice explicit at DOS entry so other
CPU callers can require a strict map.

The [memory rules](../architecture/guest-memory.md#unavailable-display-geometry)
give backing bytes priority and reject partial overlaps. The four-byte
exception grants no execution, stack or DOS buffer access. Revisit this
decision when a real text display supplies dimensions. Redirected-output
comparisons still require a separate run.
