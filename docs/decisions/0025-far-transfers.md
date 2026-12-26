# 25. Permit checked segment changes on RETF and immediate far JMP

This supersedes the saved-CS equality rule in decision 15. The packed MZ
startup builds a return frame pointing at a relocated unpacker and later
jumps back into the expanded module. Segment equality excludes valid targets
and provides no extra memory containment beyond the existing checked map.

Read both words from the old stack for CB or the old instruction stream for EA and 9A.
For immediate far CALL (9A), check the destination byte and both stack words
before writing the old CS at SS:SP−2 and the fallthrough IP at SS:SP−4.
Offsets wrap between words only. Latch the address first so that either
store can overlap the instruction. Indirect far CALL stays unsupported.
Validate one mapped target byte before committing CS:IP or consuming the frame.
Faults retain the original CS:IP and SP. Preserve the exact segment even
when a different pair addresses the same byte. No additional memory is mapped.
The same semantics apply to COM programs and EXEs.
