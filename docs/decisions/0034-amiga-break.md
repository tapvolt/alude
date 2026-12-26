# 0034. Consume the Amiga Shell break at guest budget boundaries

The Shell sends Ctrl+C to its process. ALUDE needs to release both allocations
and return to that Shell promptly even when the guest loops without DOS calls.
The Kickstart 1.3 headers declare SetSignal in clib/exec_protos.h and describe
its previous-signal return in dos/dos.h. Read and clear only SIGBREAKF_CTRL_C
in one Exec call. A separate test and clear could discard a new break.
Leave Ctrl+D and other task signals alone.

Issue up to 1,024 units at a time on Amiga. The DOS runner owns the one-million
unit total, subtracting each grant once and carrying unused credit across INTs.
This bounds the work between checks without calling Exec inside the instruction
loop on each step. The interval counts guest work. Host scheduling and the cost
of different instructions affect elapsed time.

The portable CPU accepts an optional refill function at its two existing
exhaustion points. Returning to the decoder for every slice would fetch a
possibly overwritten REP prefix. Refilling inside the repeat keeps its decoded
operation and charges each successive attempt once. Declining the refill uses
the usual budget stop. The runner distinguishes a requested break by the
remaining unissued balance. With no credit left the ordinary budget error wins.
POSIX passes no callback and retains its signal handling and single grant.

Check around synchronous DOS stdin reads too. A task waiting for AmigaDOS Read
cannot poll until control returns. Preserve the inherited handle and stream
semantics. Reading with a timeout or using an asynchronous packet would require
separate handler and buffer lifetime rules. The CLI reports a consumed signal
through normal cleanup, independently of any guest return value or DOS vector.

See the [tests and timings](../testing.md#amiga-shell-break).
