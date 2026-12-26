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
and keep host paths and guest MCBs out of scope.

## Owned auxiliary resize

After the first two-paragraph allocation at 25DEh, the isolated 640 KiB
GREP trace on `2ac8a21` requested 0200h and then three paragraphs at that
same segment. The program-only rule returned error 9. Later AH=48h calls
failed with error 8 despite 7A00h free paragraphs. The eight records filled
as the guest acquired separate blocks. The trace ended with status 2 before
a stdin read.

Extend [decision 0018](0018-program-resize.md) to every exact start owned
by the launch PSP. Keep the PSP minimum of 16 paragraphs for the program
and one paragraph for auxiliaries. Reject zero or an invalid start with
CF set and AX=9, preserving BX. Validate the entire partition before lookup.
A foreign owner in this single-program partition is a model error.

Use the existing atomic resize operation. Growth can consume only the
immediate free successor. If growth exceeds that capacity, set CF and
return AX=8 with BX equal to the maximum total. A shrink that needs a
ninth record returns the same error with the current size in BX. A shrink
beside free space reuses the free record. Success clears only CF.
The [allocation probe](../../tests/fixtures/allocate.asm) grows two paragraphs
to 0200h, shrinks to three and checks the next first-fit segment.
The record limit, guest bytes and allocation lifetime stay fixed.
