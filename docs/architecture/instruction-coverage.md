# 8086 instruction coverage

ALUDE interprets a bounded real-mode subset. [Checked translation](guest-memory.md#access-and-commit-order) uses
the current CS for fetch and all targets, SS for the stack and the 8086 DS/SS defaults
for ModR/M operands unless a CS word store overrides them. `MOVSB` and bare
`LODSB`/`LODSW` read DS:SI; `ES:LODSB` reads ES:SI once. `MOVSB` writes the
copied byte to ES:DI, while `STOSB` writes AL there without a source read.
`REPNE SCASB` reads ES:DI without writing memory.
COM startup sets all four segment registers to `0200h`. CS and SS stay fixed.
DS and ES can change, but every offset remains 16 bits.

| Family | Supported forms |
|---|---|
| Data movement | `MOV r8/r16, imm`, `MOV r/m8/r16, r8/r16`, `MOV r8/r16, r/m8/r16`, `LEA r16,m` |
| [Direct AX moves](runtime.md#direct-ax-moves) | Unprefixed `MOV moffs16,AX` (`A3`) and `MOV AX,moffs16` (`A1`), DS only. Direct AL forms `A0` and `A2` are unsupported. |
| [Segment reads](runtime.md#reading-segment-registers) | `MOV r/m16,Sreg` (`8C /r`), source ES, CS, SS or DS only |
| [Data segment loads](runtime.md#loading-data-segments) | Unprefixed `MOV Sreg,r/m16` (`8E /r`), destination ES or DS only |
| [LES and LDS](runtime.md#loading-an-offset-and-a-data-segment) | Unprefixed `LES r16,m16:16` (`C4 /r`) and `LDS r16,m16:16` (`C5 /r`), memory only. Load any word register and ES or DS together from four mapped bytes starting at `0000h`–`FFFCh` in the original DS or BP-based SS. |
| [CS word stores](runtime.md#cs-word-stores) | `MOV [CS:mem],r16` (`2E 89 /r`), memory destinations only, including BP-based addresses |
| Register exchange | `XCHG r8,r8` (`86 /r`) and `XCHG r16,r16` (`87 /r`) with `mod=11b`; `XCHG AX,r16` (`90`–`97`, including `90` NOP) |
| [Directional byte copies](runtime.md#directional-byte-copies) | `STD` (`FD`), `CLD` (`FC`), `MOVSB` (`A4`), `REP MOVSB` (`F3 A4`) |
| [Directional byte stores](runtime.md#directional-byte-stores) | `STOSB` (`AA`), `REP STOSB` (`F3 AA`), AL to ES:DI only |
| [Directional byte scans](runtime.md#directional-byte-scans) | `REPNE SCASB` (`F2 AE`, also `REPNZ SCASB`), AL compared with ES:DI only |
| [Directional loads](runtime.md#directional-loads) | Bare `LODSB` (`AC`, AL) and `LODSW` (`AD`, AX) through DS:SI; `ES:LODSB` (`26 AC`, AL) through ES:SI |
| Stack and calls | `PUSH r16`, `POP r16` (`58`–`5F`), unprefixed [PUSH CS (`0E`)](runtime.md#saving-cs), [PUSH DS (`1E`) and POP DS (`1F`)](runtime.md#saving-and-restoring-ds), near relative `CALL` (`E8`), near `RET`, `RET imm16` |
| [Same-CS return](runtime.md#same-cs-returns) | Unprefixed `RETF` (`CB`) only when the saved CS matches the current CS exactly. Consumes IP and CS without changing CS or FLAGS. |
| [Memory POP](runtime.md#popping-a-word-into-memory) | Unprefixed `POP m16` (`8F /0`, `mod` ≠ `11b`), DS or BP-based SS destination only |
| Arithmetic and logic | `ADD`, `SUB`, `CMP`, `AND`, `OR`, `XOR`: accumulator-immediate, register/memory and groups `80`, `81`, `83`; `TEST`: accumulator-immediate and register/memory; `INC`/`DEC` r16 and r/m8 |
| [Set carry](runtime.md#set-carry) | Unprefixed `STC` (`F9`), one byte and one unit. Sets CF without changing any other FLAGS bit. `CLC`, `CMC`, `CLI` and `STI` remain unsupported. |
| [Add with carry](runtime.md#add-with-carry) | `ADC r16,r16` (`11 /r`) and `ADC r16,sign-extended imm8` (`83 /2 ib`), both with `mod=11b` only |
| [Register complement](runtime.md#register-complement) | Unprefixed `NOT r16` (`F7 /2` with `mod=11b`, `F7 D0`–`F7 D7`) |
| [Register negation](runtime.md#register-negation) | Unprefixed `NEG r16` (`F7 /3` with `mod=11b`, `F7 D8`–`F7 DF`) |
| Relative control flow | Short and near relative `JMP` (`EB`, `E9`), all short `Jcc`, `LOOP`, `LOOPE`, `LOOPNE`, `JCXZ` |
| [Near indirect call](runtime.md#near-indirect-calls) | Unprefixed `CALL r/m16` (`FF /2`), absolute offset from a register or a DS or BP-based SS word. Pushes the fall-through IP only. |
| [Near indirect jump](runtime.md#near-indirect-jumps) | Unprefixed `JMP r/m16` (`FF /4`), absolute offset from a register or a DS or BP-based SS word. Only IP changes. |
| DOS boundary | `INT imm8`; runtime handles `20h`, `21h/AH=02h`, `09h`, `25h`/`35h` ([set/get interrupt vector](runtime.md#guest-interrupt-vectors)), `30h` ([DOS version](runtime.md#dos-version)), `40h` ([stdout only](runtime.md#counted-stdout)) and `4Ch` |

The model implements CF, PF, AF, ZF, SF and OF with reference-style eager
updates. `MOV`, `LEA`, `LES`, `LDS`, `XCHG` and `NOT` preserve all flags; `INC` and `DEC` preserve CF.
`NEG` sets all six flags as for word subtraction from zero, independent of incoming CF.
`AND`, `OR`, `XOR` and `TEST` deterministically clear AF although Intel specifies it as
undefined. Arithmetic preserves DF (`0400h`); `STD` sets and `CLD` clears only DF.
String copies, stores and loads preserve flags. `MOVSB` wraps SI and DI
independently. `STOSB` adjusts only DI after the write, wrapping by +1 with
DF clear or −1 with DF set. `LODSB` preserves AH; `LODSW` reads little-endian even
with DF set. Both loads adjust only SI by the operand width after reading.

All repeats use the full 16-bit CX. Zero initial CX skips data access and
preserves FLAGS and indices, but still requires decode. `REP MOVSB` and
`REP STOSB` decrement CX after each write regardless of ZF. `REPNE SCASB`
ignores incoming ZF. Each successful read sets the six arithmetic flags as
for AL minus the byte, moves DI by ±1 according to DF with 16-bit wrap and
decrements CX. Stop on a match or CX=0, retaining the last comparison flags.

`F2` accepts only `AE`, `F3` only `A4` or `AA`, and `26` only `AC`. A missing
follower gives `CPU_FETCH`; any other follower gives `CPU_UNSUPPORTED` at
the prefix before accessing data. Unsupported forms include bare `AE`/`AF`,
`F2 AF`, `F3 AE`, `CMPS`, `STOSW`, `F2 AA`, `F2 A4`, `MOVSW`, repeated loads
and segment overrides on stores or scans.

`XCHG` reads both registers before writing either, including when they share a
word (`86 DF` swaps BL and BH). SP is an ordinary register, with no stack
access. Self-exchanges cost one unit like any other register exchange.

Memory forms of `86`/`87`, `11`, `83 /2`, `F7 /2` and `F7 /3` decode the displacement and any
immediate but never access the operand: a truncated encoding gives `CPU_FETCH`,
a complete one `CPU_UNSUPPORTED` at the original opcode. Other `ADC` encodings
(`10`, `12`–`15`, `80 /2`, `81 /2`), `LOCK` and `SBB` remain unsupported.
Byte `NOT` and `NEG` (`F6 /2` and `/3`) are unsupported. `F7` extensions
`/0`, `/1` and `/4`–`/7` are rejected after ModR/M and displacement decode,
without fetching an immediate. In contrast,
`81 /3` fetches its immediate and reads r/m before rejecting the extension:
an invalid data word gives `CPU_MEMORY` rather than `CPU_UNSUPPORTED`.

`LEA` (`8D`) returns the 16-bit effective offset without accessing the operand.
It can therefore produce `FFFFh`; the register-only encoding is unsupported.
`PUSH SP` stores SP **after** decrement, as on the 8086/8088. `PUSH CS`,
`PUSH DS` and `POP DS` preserve FLAGS and use SS even when DS is unmapped.
`PUSH CS` saves the segment value without changing CS. A following near call
pushes only IP in a separate instruction. `POP CS` (`0F`), ES and SS stack
forms, immediate `PUSH` and `RETF imm16` (`CA`) remain unsupported.

`CB` checks both SS words before testing CS equality and then the target
byte. A different saved CS gives `CPU_UNSUPPORTED` even for an alias.
SP can wrap between the two reads. Only success advances SP by four.

`8F` decodes the full displacement before rejecting `/1`–`/7` or any
register form (including `8F C0`–`8F C7`). Only the 24 memory `/0` forms
read SS:SP. They save the whole word before writing overlapping bytes and
advance SP only after the checked store succeeds. FLAGS are unchanged.

`FF` decodes ModR/M and any displacement before rejecting `/0`, `/1`, `/3`
and `/5`–`/7` (including far transfers and word `PUSH`) without reading the
operand. For `/2` and `/4`, r/m selects the source. `JMP SP` needs no stack
access; `CALL SP` targets the original SP. A bad source word gives `CPU_MEMORY`;
an unmapped CS target byte gives `CPU_FETCH` before the call can push.
An invalid push gives `CPU_MEMORY` without writing either byte. All three
faults leave IP at `FF`. Neither instruction changes CS or FLAGS.

Instruction fetch, fall-through and same-segment transfers can reach any byte of the
[COM segment](runtime.md#execution-bounds), including the PSP, stack, copied
code and zero-filled space past EOF. A byte fetch at `FFFFh` advances IP to
`0000h`. Word operations use explicit little-endian byte accesses, accept
odd offsets, and reject a word starting at `FFFFh` instead of wrapping its high
byte to `0000h`; this is an intentional safety difference from an 8086.

Unsupported: segment overrides other than `2E 89 /r` to memory and `26 AC`, prefix chains,
CS and SS loads, far calls and jumps, returns that change CS, `IRET`, guest allocation, 80186+ instructions,
guest handler dispatch, DOS files and all PC devices. Each run has a fixed
[one-million-unit budget](runtime.md#execution-bounds): one per instruction,
except repeats cost [one per byte attempted](../decisions/0006-repeat-budget.md)
(minimum one). Exhaustion is a runtime failure. A mid-repeat stop keeps
completed writes or comparison flags and index updates, with IP at the
prefix and CX counting the bytes left. A match on the last unit completes
`F2 AE` with IP past `AE`.

## Validation scope

`ARGS.COM` reads the PSP count and walks the tail using existing ModR/M, `JCXZ`, `LOOP` and INT 21h/AH=02h support. No new opcode or DOS call is needed. The host and vamos CLI tests also run a [binary PSP probe](../../tests/fixtures/psp.asm) that emits the count, tail, CR, entry byte and initial PSP:0002 word for exact comparison. The launch word is `00 12`, `00 40` or `00 A0` for 72, 256 or 640 KiB respectively. A separate Kickstart 1.3 smoke test checks `40 12` for a configured 73 KiB total outside the default fallback sequence.

`WRITE.COM` writes the same payload and CRLF in two counted DOS calls, checking CF and AX after each. The [test-only write probe](../../tests/fixtures/test-write.asm) exercises invalid handles, flag preservation, zero and one byte at `FFFFh`, 257 bytes from odd offset `FEFFh`, and a buffer containing NUL and `$`. The CLI also checks that a two-byte request at `FFFFh` emits only the diagnostic.

The [test-only copy probe](../../tests/fixtures/test-copy.asm) shifts `ABCDE_` right to `AABCDE` with DF set, then clears DF and expands `A_____` to `AAAAAA` by reading earlier writes. The CLI checks both CRLF-terminated lines and status 0. CPU tests cover index wrap, a synthetic large backward overlap, invalid prefixes, fetch bounds and partial repeats across budget limits.

The [relocation probe](../../tests/fixtures/test-relocate.asm) jumps to a routine copied to `3579h`. It checks the relocated return IP with `CALL`/`POP`, writes `Relocated` plus CRLF and returns via the PSP. CPU tests also call a copied routine, fall through to overwritten code, execute zeros under budget and use short mappings to test genuine truncation and fault ordering.

The [exchange probe](../../tests/fixtures/test-xchg.asm) checks SI/DI, AX/BX and BL/BH, then writes `XCHG OK` plus CRLF. CPU tests exercise all 64 register pairs at each width and all eight short forms, with flags set and clear, plus IP wrap, truncated decodes and rejected memory forms.

The [test-only load probe](../../tests/fixtures/test-lods.asm) checks SI, AH preservation and odd little-endian words in both directions, then writes `LODS OK` plus CRLF. CPU tests also check flags, zero and nonzero CX, budget limits, independent SI and IP wrap, rejected prefixes and unchanged state on failed reads.

The [ES:LODSB probe](../../tests/fixtures/test-es-lodsb.asm) loads ES from PSP:002Ch. With CX=0, `26 AC` at `010Eh` reads `C` from ES:0004, then `AC` at `011Ah` reads zero from DS:0005 rather than `:` from the environment. The probe checks AX and SI after each load, writes `ES LODSB OK` plus CRLF and returns via the PSP.

The [test-only STOSB probe](../../tests/fixtures/test-stosb.asm) loads ES from PSP:002Ch. With CX=0, `AA` at `010Dh` stores `O` at `01FF:0158` and advances DI. With DF set, `AA` at `0117h` stores `K` at `01FF:0159` and restores DI. The probe checks `[OK]` through DS (the `O` is at `0200:0148`), prints `STOSB OK` plus CRLF and returns via the PSP.

The [REP STOSB probe](../../tests/fixtures/test-rep-stosb.asm) clears four nonzero bytes starting at `01FF:0186` with `F3 AA` at `010Dh`. With DF set, `F3 AA` at `013Dh` writes `!` twice starting at the last byte. After each repeat it checks CX, DI, both words and the guards through DS (`0200:0176` aliases the first byte). It prints `REP STOSB OK` plus CRLF and returns via the PSP.

The [REPNE SCASB probe](../../tests/fixtures/test-repne-scasb.asm) loads ES from PSP:002Ch and searches `C:\APP.COM`. `F2 AE` at `010Dh` finds the NUL going forward (DI=`000Fh`, CX=2); at `0124h` it finds `C` going backward from `M` (DI=`000Ah`, CX=7). At `0139h` the count runs out just before that `C` (DI=`000Bh`, CX=0). The probe checks ZF before comparing DI or CX, prints `REPNE SCASB OK` plus CRLF and returns via the PSP.

The [STC probe](../../tests/fixtures/test-stc.asm) starts with `XOR AX,AX`. `F9` at `0102h` sets carry and leaves ZF set, so neither `JNC` nor `JNZ` branches. `F9` at `0107h` keeps carry set for a taken `JC`. After `MOV DX,0`, `ADC DX,0` (`83 D2 00` at `010Fh`) must yield 1 with carry clear. The probe prints `STC OK` plus CRLF and returns via the PSP.

The [test-only ADC probe](../../tests/fixtures/test-adc.asm) carries through an odd `LODSW`, `ADC AX,AX` (`11 C0`), `ADC CX,CX` (`11 C9`) and `ADC CX,+1` (`83 D1 01`). It checks CF clear, AX=1 and CX=3 before writing `ADC OK` plus CRLF. CPU tests cover all 64 register pairs and eight immediate destinations with both carry inputs, flag edges, sign extension, fetch wrap, budgets and fault ordering.

The [test-only NOT probe](../../tests/fixtures/test-not.asm) checks CF, OF, ZF and SF before comparing the complemented AX with `EDCBh`. A second `F7 D0` restores `1234h` and preserves clear carry. The CLI checks `NOT OK` plus CRLF and status 0. CPU tests cover all eight registers, full FLAGS preservation, a carry branch after wrapping fetch, budgets, truncation and rejected forms.

The [test-only NEG probe](../../tests/fixtures/test-neg.asm) executes `NEG CX` (`F7 D9`) at `0106h`, `0113h` and `0123h`. It checks carry and zero for `0000h`, carry and sign without overflow for `0001h`, and overflow and carry for `8000h` before comparing the results. It prints `NEG OK` plus CRLF and returns via the PSP.

The [synthetic unpacking probe](../../tests/fixtures/test-unpack.asm) combines relocation, string operations, exchange, `ADC` and `NOT` in one COM run. A backward `REP MOVSB` relocates the unpacker and its input to `3579h`. After checking its IP, the copy reads a literal count with `LODSB` and overwrites `0100h` with the payload. `XCHG BL,BH` decodes the high-byte-first target `0104h`; subtracting the return IP `0103h` changes `E8 01 04` to `E8 01 00`.

An odd `LODSW` reads `8000h` with carry set. `ADC AX,AX` yields 1 and sets carry. `NOT AX` yields −2 without clearing carry, so `ADC CX,CX` then `ADC CX,+1` take CX from 1 to 3 to 4. With two literal bytes `AB` at `0600h`, the four-byte forward match reads its own first two writes. The guest appends CRLF, checks the indices, CX and a trailing guard, then returns to `0100h`. The fixed-up call checks the stack and return IP, writes the eight generated bytes via AH=40h and checks CF and AX. The CLI requires `ABABAB` plus CRLF and status 0 via the PSP. This single invented match says nothing about a real unpacker's budget or format.

The [segment probe](../../tests/fixtures/test-segments.asm) starts with `MOV DX,CS` (`8C CA`) and stores CS, DS, ES and SS at odd offsets alongside PSP:0002 and PSP:002Ch. Both CLI suites check all six words at 72, 73, 256 and 640 KiB. Only PSP:0002 varies. This probe reads `01FFh` from the PSP without following it. The COM tests check the [environment contents](runtime.md#dos-environment) separately. CPU tests use distinct segments to distinguish all 32 register forms and verify that memory destinations use DS or SS independently of the source.

The [CS store probe](../../tests/fixtures/test-cs-store.asm) uses `MOV DX,CS` then `MOV [CS:0109h],DX` at `0102h` to patch the immediate of the upcoming `MOV BX,imm16`. After checking BX, it writes `CS` through `[CS:BP]` to produce `CS OK` plus CRLF. The CPU tests distinguish CS from DS and SS, check that the next store uses the default again, and cover IP wrap, budget, truncation and faults without partial writes.

The [version probe](../../tests/fixtures/test-version.asm) saves CS in DX and at `CS:0145h` before INT 21h/AH=30h at `0109h`. It checks both version bytes and the saved segment, then repeats the query with AL=`FFh`, nonzero BX and CX and carry set. Only after checking AX=`1E03h`, BX=CX=0 and preserved carry does it print `DOS 3.30` plus CRLF via AH=09h and return via the PSP.

The [environment probe](../../tests/fixtures/test-environment.asm) reads PSP:002Ch into DX, executes `MOV DS,DX` (`8E DA`), checks the empty list and terminator, and writes ten bytes from DS:0004 via AH=40h. It checks the string count after the call, restores DS and prints a local CRLF via AH=09h. CPU tests cover all 64 register encodings of `8E` (16 supported), odd memory sources, rejected destinations and a `MOVSB` through newly loaded segments that patches the next opcode via an alias.

The [direct AX probe](../../tests/fixtures/test-moffs.asm) places `A3` at `0115h` as in the [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main). It saves the DOS version at `01FF:0311`, reads the environment string count with `A1`, restores DS and reloads the version from `0200:0301`. CPU tests also check a store that patches the next offset across IP wrap, truncated encodings and data faults without partial writes.

The [DS stack probe](../../tests/fixtures/test-ds-stack.asm) saves DS, loads DS directly from PSP:002Ch and checks the environment string count and `C:` prefix. After `POP DS` it checks DS and SP against their entry values, prints `DS STACK OK` plus CRLF and returns via the PSP. CPU tests also exercise an independent pop from an odd SS word, a subsequent fault through the new DS, SP and IP wrap, and incomplete stack words.

The [memory POP probe](../../tests/fixtures/test-pop-mem.asm) pops `1234h` into DS:016D (`8F 06 6D 01` at `0109h`) and tests CF and ZF before comparing SP or data. With DS loaded from PSP:002Ch, `8F 46 00` at `012Ah` pops `ABCDh` into SS:017D. Using DS instead would overwrite the first word. The probe restores DS, checks SP, both words and their guards, prints `POP MEM OK` plus CRLF and returns via the PSP.

The [indirect jump probe](../../tests/fixtures/test-jmp-indirect.asm) jumps through AX (`FF E0` at `0108h`) and checks CF, ZF, SP and AX. After a memory POP, `FF 26 77 01` at `0121h` takes the offset `0127h` from DS:0177. With DS one paragraph below SS, `FF 66 00` at `0134h` jumps through SS:018A to `013Ch`; DS:018A would lead to failure. The probe restores DS, checks SP, both words and their guards, prints `JMP INDIRECT OK` plus CRLF and returns via the PSP.

The [indirect call probe](../../tests/fixtures/test-call-indirect.asm) calls through AX (`FF D0` at `0108h`), DS:01A3 (`FF 16 A3 01` at `0113h`) and SS:01B6 (`FF 56 00` at `0129h`). The first callee tests CF and ZF before comparing AX. For the last call DS:BP points to a failure offset. The callees check the return words `010Ah`, `0117h` and `012Ch` respectively before returning with distinct markers. The caller checks the markers, SP and guarded slots, prints `CALL INDIRECT OK` plus CRLF and returns via the PSP.

The [PUSH CS probe](../../tests/fixtures/test-push-cs.asm) loads DS from PSP:002Ch, then executes `0E` at `0110h` and `FF D0` at `0111h`. The callee checks CF and ZF before comparing SS:[BP] with the return IP `0113h` and SS:[BP+2] with CS saved in DX. Near `RET` leaves the saved CS for `POP AX`. The caller checks AX, the callee marker and SP, restores DS, prints `PUSH CS OK` plus CRLF and returns via the PSP.

The [RETF probe](../../tests/fixtures/test-retf.asm) changes DS, then executes `PUSH CS` at `010Fh` and `CALL AX` at `0110h`. The callee checks the return IP `0112h` and saved CS through SS:BP, sets a marker, ZF and CF, then executes `CB` at `013Dh`. The caller tests both flags before comparing the marker and entry SP. It restores DS, prints `RETF OK` plus CRLF and returns via the PSP with near `RET`.

The [vector probe](../../tests/fixtures/test-vectors.asm) saves DS and loads the environment segment, then queries all 256 vectors. It checks carry, AX, DS and both words of ES:BX before restoring DS, writing `VECTORS OK` plus CRLF and returning via the PSP. A `MOVSB` to the default address still faults.

The [set-vector probe](../../tests/fixtures/test-set-vectors.asm) saves vectors `00h` and `01h`, sets `00h` to CS:`0236h`, changes DS and DX, then checks both pairs. It restores `00h` from the saved words, queries again, pops DS and prints `SET VECTORS OK` plus CRLF before returning via the PSP. Separate CLI cases verify that setting `21h` does not redirect DOS, setting or querying `06h` does not enable `INT 06h`, and AH=26h is still rejected after set/get.

The [LES probe](../../tests/fixtures/test-les.asm) fills the segment word of an odd pointer from PSP:002Ch. `C4 3E 3F 01` at `0108h` loads DI and ES from DS:013Fh. After checking both words, `MOVSB` writes `!` at `01FF:0154`, an alias of `0200:0144` in the image. The probe checks the marker and both guards before printing `LES OK` plus CRLF and returning via the PSP.

The [LDS probe](../../tests/fixtures/test-lds.asm) saves vector `06h` at DS:0169h, replaces it and verifies the change. `C5 16 69 01` at `012Eh` loads the saved offset and segment into DX and DS. AH=25h restores the unmapped pair without reading through it. After `POP DS`, the probe checks SP, DS and both words returned by AH=35h before printing `LDS OK` plus CRLF and returning via the PSP.

`tests/cpu.c` uses a one-unit budget to replay [selected 8088 captures](../research/engines.md#test-only-data-singlesteptests8088) at `0100h`. It checks general registers, instruction length, flags (except undefined AF on `TEST`) and the word stored by `PUSH SP`. These replays use a base-zero map, not the captured segment layout. Separate tests use distinct CS, DS, ES and SS values to check segment selection, truncated accesses and fault ordering. Neither suite validates prefetch, bus timing or every supported opcode.
