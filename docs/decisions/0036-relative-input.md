# 36. Reposition an existing input stream without opening files

A DOS filter may read ahead, back up over an incomplete record and read
again. [FIND at a block boundary](../research/msdos-2.md#find-at-a-4-kib-boundary)
showed the distinction between a short read and a seek. Original aliases
already share the [same stream](0029-stream-handles.md). Use its actual
cursor. Per-slot counters would disagree after a duplicate or forced copy.

Provide only current-relative positioning on a guest alias of inherited
stdin. Decode the signed offset in portable DOS code. Let the platform
query and move its own existing descriptor. Use the common signed 32-bit
position range so a successful result fits on both platforms. Check the
bounds by subtraction before moving. Negative positions, unsupported
devices and handler failures return a DOS error. No path, private host
handle, directory access, read-ahead cache or repositioning of output is
exposed. Absolute and end-relative requests remain outside the contract.

POSIX checks for a regular file and uses the descriptor already used by
read. AmigaDOS checks Input and rejects interactive handles. Seek returns
the previous position, so a zero relative query precedes any absolute move.
This costs an extra handler call for a nonzero move but prevents a wrapped
target on a 68000. Either platform can reject a seek its handler cannot
perform. Assume a single owner of the stream while the command runs. An
unrelated concurrent reposition of the underlying handle is outside that
model. No allocation or per-run buffering is added.

A pipe cannot generally replay bytes. Returning carry lets the DOS program
choose its error path. Quietly consuming the requested count or retaining
a private 4 KiB history would impose surprising semantics on other filters.
