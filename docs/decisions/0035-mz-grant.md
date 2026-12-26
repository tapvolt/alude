# 35. Account for MZ image size separately from arena size

[Decision 24](0024-mz.md) gave every program the whole arena. A filter that
specifies a small maximum can then receive no workspace from DOS AH=48h,
even after retrying with the reported largest free block. Honour the MZ
maximum extra paragraphs at launch. Compute the rounded declared image
plus minimum and maximum in wide arithmetic. Reject an unsatisfied minimum,
an inverted range or a stack beyond the grant. Include the PSP in ownership
and put the exclusive program end in PSP:0002. The checked partition now
has a free successor when the maximum fits with space left over. The map
and host allocation stay fixed. A later resize can use the adjacent space.
Flat COM startup still gets the full program block. High loading is deferred.

The [Microsoft SORT image](../research/msdos-2.md#sort-loader-and-workspace) ends exactly on
a paragraph boundary, two bytes before its declared end. DOS runs it from
that file. Allow a short read only when an entire *partial* last paragraph
is absent (aligned physical EOF, 1–15 bytes missing). This deliberately
accepts some truncated inputs. It cannot distinguish an omitted data tail
from lost instructions. Never use absent bytes for entry, relocation or
header validation. Charge the declared length to the grant, move only the
physical payload and zero the remaining mapped bytes. Reject extra data,
incomplete physical paragraphs and missing whole paragraphs. Keep the
staging probe, checked accesses and execution limit. This rule is independent
of name, hash, linker and load address.
