# 0033. Allocate DOS paragraphs from the existing partition

Accepted for Phase 2Q.

At 640 KiB GREP shrank its PSP block to 23DEh paragraphs and requested
two paragraphs at 31ABh. The free run began at 25DEh and contained 7A22h
paragraphs. The original [resize decision](0018-program-resize.md) covers
only the program, so use the existing checked first-fit allocator for AH=48h.

Keep eight records including the environment and program. With a trailing
free run this allows five split allocations and a sixth exact fit. A full
table can consume an exact first fit. If the first fit needs a split, return
error 8 even when a later run fits exactly. BX reports physical contiguous
space, so retrying that size can still fail when fragmentation requires a
split. Reject zero with the same size reply to avoid empty records.
A program shrink needing an extra record can now fail too. Report error 8
and the existing program size in that case. All failures preserve the table.

Ownership lasts for one launch. Allocation changes accounting only. It leaves
the launch word, arena bytes, access checks and stack intact. Guests must
keep live code and stack clear of reused space. Keep AH=49h unsupported,
restrict AH=4Ah to the PSP and keep host paths and guest MCBs out of scope.
