# 25. Permit checked segment changes on RETF and immediate far JMP

This supersedes the saved-CS equality rule in decision 15. The packed MZ
startup builds a return frame pointing at a relocated unpacker and later
jumps back into the expanded module. Segment equality excludes valid targets
and provides no extra memory containment beyond the existing checked map.

Read both words from the old stack for CB or the old instruction stream for EA and 9A.
For immediate far CALL (9A), check the destination byte and both stack words
before writing the old CS at SS:SP−2 and the fallthrough IP at SS:SP−4.
Offsets wrap between words only. Latch the address first so that either
store can overlap the instruction. The memory form follows below.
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
needed, so the transfer leaves stack bytes and SP intact. Keep prefixed far jumps unsupported.

## Indirect far call in Phase 2Q

GREP uses `FF 1E 70 13` to call through a data pointer. Accept memory
`FF /3` with the checked DS or BP-based SS pointer reader used by `FF /5`.
Latch the complete offset and segment before writing a possibly overlapping
return frame. Validate the destination first and both stack slots second,
then use the same CS and fallthrough IP layout as 9A. This keeps RETF
compatible with either call and prevents a failed second push from leaving
a partial frame. Register sources remain unsupported.

## ES source for an indirect far call

At `1035:008E` GREP used `26 FF 5F 1C` with BX=`05EEh` and
ES=`25DEh`. The four bytes at ES:060Ah selected `0210:008C`.
Allow the single ES override on memory `FF /3` using the existing checked
pointer reader and far transfer. ES selects both input words, including
for BP forms. SS still selects both output words. The saved return address
is `1035:0092` for that encoding. The [probe](../../tests/fixtures/test-es-far-call.asm)
checks the same encoding and an odd BP form with a decoy through DS and SS.
Keep prefixed far JMP and register operands unsupported.
