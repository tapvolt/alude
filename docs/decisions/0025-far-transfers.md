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

## Indirect far jump in Phase 2Q

At GREP startup `FF 2E B4 0B` selects a target through DS:0BB4h. Accept
unprefixed memory `FF /5` under the same mapped-byte rule as EA. Read the
complete four-byte pointer through DS or BP-based SS before validating the
target. Reuse the strict LES/LDS operand check, including the FFFCh last
start. Preserve the supplied segment even for aliases. No return frame is
needed, so the transfer leaves stack bytes and SP intact. Keep indirect
far CALL and prefixed far jumps unsupported.
