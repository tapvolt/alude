# 8086 instruction coverage

The [extended error fixture](../../tests/fixtures/test-error-query.asm)
checks a fresh run, volume search failure, a successful handle query,
an invalid close, exhausted Find Next and insufficient memory. Both CLIs
run it under 3.30 and mapped 4.00. The COM tests reject each nonzero
single-bit BX selector and check fresh state across runs.

The [set information probe](../../tests/fixtures/test-ioctl-set.asm)
queries stdin, sets bit zero of DH, then requests zero. An opaque duplicate
accepts DX=01FFh, rejects 0200h with AX=13 decimal and still reports zero.
Closing it makes even FFFFh return AX=6. The C suite checks both carry
inputs, unchanged slots, neighboring stops and exact budget exhaustion.

The [stream information probe](../../tests/fixtures/ioctl.asm) checks [AX=4400h](runtime.md#redirected-stream-handles) through TEST DL,80h and JZ before duplicating, replacing and closing an alias.

The [DOS 4.00 COM and MZ probe](../../tests/fixtures/dbcs4.asm) reads
the empty word, its high byte and a segment alias. It repeats the call
with opposite carry and verifies that error 18 survives. C tests cover
selector rejection, budget, overlaps, mixed words and read-only bounds.

The [DOS 3.30 DBCS probe](../../tests/fixtures/dbcs.asm) checks the [AX=6300h response](runtime.md#dbcs-lead-byte-table) with both carry inputs and unmapped DS:SI values.

ALUDE interprets a bounded real-mode subset. [Checked translation](guest-memory.md#access-and-commit-order) uses
the current CS for fetch and all targets, SS for the stack and the 8086 DS/SS defaults
for ModR/M operands except for the memory overrides listed below. `MOVSB` and bare
`LODSB`/`LODSW` read DS:SI; `ES:LODSB` and `ES:LODSW` read ES:SI for one instruction. `SS:LODSB` reads SS:SI and `CS:LODSB` reads CS:SI for one byte. `MOVSB` writes the
copied byte to ES:DI, while `STOSB` writes AL there without a source read.
`REPE SCASB` and `REPNE SCASB` read ES:DI without writing memory.
COM startup sets all four segment registers to `0200h`. Only CS stays fixed.
DS, ES and SS can change, but every offset remains 16 bits.

| Family | Supported forms |
|---|---|
| Data movement | `MOV r8/r16, imm`, `MOV r/m8/r16, r8/r16`, `MOV r8/r16, r/m8/r16`, `LEA r16,m` |
| [Immediate memory stores](runtime.md#immediate-word-stores) | Unprefixed `MOV m8,imm8` (`C6 /0`) and `MOV m16,imm16` (`C7 /0`), all 24 memory forms. `36 C7 /0` selects SS for all 24 word destinations. |
| [Direct AX moves](runtime.md#direct-ax-moves) | Unprefixed `MOV moffs16,AX` (`A3`) and `MOV AX,moffs16` (`A1`) through DS. `36 A0 iw` and `36 A1 iw` load AL and AX through SS respectively. `26 A3 iw`, `2E A3 iw` and `36 A3 iw` store AX through ES, CS and SS respectively. `36 8E /0` and `36 8E /3` load ES and DS respectively from checked SS memory. `36 8A /r` and `36 8B /r` load byte and word registers through SS respectively (memory only). `36 88 /r` stores a byte register through SS (memory only). `36 8C /2` stores SS, `36 8C /3` stores DS and `36 89 /r` stores a word register through SS (memory only). Unprefixed `MOV moffs8,AL` (`A2 iw`) writes one DS byte. Bare `MOV AL,DS:moffs8` (`A0 iw`) loads one byte and preserves AH and FLAGS. |
| [Segment reads](runtime.md#reading-segment-registers) | `MOV r/m16,Sreg` (`8C /r`), source ES, CS, SS or DS only |
| [Segment loads](runtime.md#loading-data-segments) | Unprefixed `MOV Sreg,r/m16` (`8E /r`), destination ES (`/0`), [SS](runtime.md#loading-the-stack-segment) (`/2`) or DS (`/3`) only |
| [LES and LDS](runtime.md#loading-an-offset-and-a-data-segment) | Unprefixed `LES r16,m16:16` (`C4 /r`) and `LDS r16,m16:16` (`C5 /r`), memory only. Load any word register and ES or DS together from four mapped bytes starting at `0000h`–`FFFCh` in the original DS or BP-based SS. `36 C4 /r` and `36 C5 /r` select SS for LES and LDS. `26 C4 /r` selects the original ES for LES only. |
| [Absent coprocessor](runtime.md#absent-coprocessor) | Bare WAIT (`9B`) and ESC (`D8`–`DF`, all ModR/M forms). Memory forms read one checked word. No floating-point results. |
| DS override | [JMP through DS memory](runtime.md#near-indirect-jumps) (`3E FF /4`, memory only). [AND DS:m16,imm16 and register-source AND and OR](runtime.md#ds-word-logic) (`3E 81 /4`, `3E 21 /r` and `3E 09 /r`, memory only). [MOV r16,DS:m16](runtime.md#ds-word-register-load) (`3E 8B /r`, memory only). [MOV DS:m16,r16](runtime.md#ds-word-register-store) (`3E 89 /r`, memory only). `3E E8 cw` calls a relative near target using SS for the return word. `3E C7 /0` writes a checked memory word through DS including BP-based forms |
| [CS memory overrides](runtime.md#cs-word-stores) | For explicit operands `2E` requires memory. The separate [CS byte load](runtime.md#directional-loads) uses SI. Explicit forms include SUB byte immediate (80 /5), MOV byte immediate (C6 /0), store r8 or r16, store DS, load r16 (`8B /r`), ES or DS, PUSH or POP a word, unsigned MUL through CS (`2E F7 /4`), CALL or JMP near indirect. Also [OR r8,CS:m8](runtime.md#cs-byte-or) (`2E 0A /r`), [MOV r8,CS:m8](runtime.md#cs-byte-register-loads) (8A), [CMP CS:m8,r8 and r8,CS:m8](runtime.md#cs-byte-comparison) (38 and 3A), [CMP r16,CS:m16](runtime.md#cs-word-comparison) (3B), ADD and SUB r16,m16 (03 and 2B), ADD and CMP m16 with sign-extended imm8 (83 /0 and /7) and DEC m16 (FF /1). Includes BP-based addresses |
| Sign extension | `CBW` (`98`) copies AL bit 7 into every bit of AH, preserving AL. `CWD` (`99`) fills DX with AX bit 15, preserving AX. Both preserve all flags. |
| Register exchange | `XCHG r8,r8` (`86 /r`) and `XCHG r16,r16` (`87 /r`) with `mod=11b`; `XCHG AX,r16` (`90`–`97`, including `90` NOP) |
| [Memory exchange](runtime.md#exchanging-a-register-and-memory) | Unprefixed `XCHG m8,r8` (`86 /r`) and `XCHG m16,r16` (`87 /r`), all 24 memory forms × 8 registers per width. No `LOCK`. |
| [Directional byte copies](runtime.md#directional-byte-copies) | `STD` (`FD`), `CLD` (`FC`), `MOVSB` (`A4`), `REP MOVSB` (`F3 A4`), `MOVSW` (`A5`), `REP MOVSW` (`F3 A5`) |
| [Directional stores](runtime.md#directional-byte-stores) | `STOSB` (`AA`), `STOSW` (`AB`), both with optional `F3` repeat. AL or AX to ES:DI only |
| [Directional byte scans](runtime.md#directional-byte-scans) | Bare `SCASB` (`AE`), `REPE SCASB` (`F3 AE`) and `REPNE SCASB` (`F2 AE`, also `REPNZ SCASB`), AL compared with ES:DI, bare `SCASW` (`AF`) and `REPE SCASW` (`F3 AF`) compare AX with ES:DI |
| [Byte comparison](runtime.md#execution-bounds) | Bare `CMPSB` (`A6`, independent of CX) and `REPE CMPSB` (`F3 A6`), DS:SI compared with ES:DI |
| [Byte table lookup](runtime.md#byte-table-lookup) | Bare `XLAT` (`D7`), checked DS:[BX+unsigned AL], AL only, FLAGS preserved. |
| [Directional loads](runtime.md#directional-loads) | Bare `LODSB` (`AC`, AL) and `LODSW` (`AD`, AX) through DS:SI; `ES:LODSB` (`26 AC`, AL) and `ES:LODSW` (`26 AD`, AX) through ES:SI, `CS:LODSB` (`2E AC`, AL) through CS:SI and `SS:LODSB` (`36 AC`, AL) through SS:SI |
| [Word pushes](runtime.md#pushing-a-register-or-memory-word) | Unprefixed `PUSH imm8` (`6A ib`, sign-extended word, 80186+), `PUSH r16` (`50`–`57`) and `PUSH r/m16` (`FF /6`), all eight registers and all 24 memory forms. `36 FF /6` reads the source through SS in all 24 memory forms |
| [ES and FLAGS stack operations](runtime.md#es-and-flags-stack-operations) | Unprefixed `PUSH ES` (`06`), `POP ES` (`07`), `PUSHF` (`9C`) and `POPF` (`9D`) |
| Stack and calls | `PUSH SS` (`16`), `POP r16` (`58`–`5F`), [PUSH CS](runtime.md#saving-cs) (`0E` or `36 0E`), [PUSH DS (`1E`) and POP DS (`1F`)](runtime.md#saving-and-restoring-ds), near relative `CALL` (`E8`), near `RET`, `RET imm16` |
| [Interrupt return](runtime.md#interrupt-return) | Bare `IRET` (`CF`) restores checked IP, CS and defined FLAGS from SS:SP. TF has no single-step delivery. |
| [Far transfers](runtime.md#same-cs-returns) | `RETF` (`CB`), `RETF imm16` (`CA iw`), direct far CALL (`9A`), [memory far CALL](runtime.md#far-indirect-calls) (`FF /3` or `26 FF /3`), direct far JMP (`EA`) and [memory far JMP](runtime.md#far-indirect-jumps) (`FF /5`) accept mapped CS:IP pairs. `CA` skips an unsigned byte count after the frame. |
| [Signed word multiplication](runtime.md#signed-word-multiplication) | Bare one-operand `IMUL r/m16` (`F7 /5`), eight registers and 24 memory forms. DX:AX receives the full product. |
| [Signed word division](runtime.md#signed-word-division) | Unprefixed `IDIV r/m16` (`F7 /7`), eight register and 24 memory forms. AX receives the signed quotient and DX the remainder. |
| [Unsigned word division](runtime.md#unsigned-word-division) | Unprefixed `DIV r/m16` (`F7 /6`) uses DX:AX and a checked register or memory divisor. The SS override `36 F7 /6` selects a checked SS word in all 24 memory forms. Divide errors stop before writing either result. |
| [SORT arithmetic](runtime.md#sort-startup-arithmetic) | Register ADC byte (`10`), NOT byte (`F6 /2`), unsigned MUL AL by r/m8 (F6 /4) and AX by r/m16 (`F7 /4`, register or memory), SBB r8,r/m8 (`1A /r`, bare register destination), SBB r/m16,imm8 (`83 /3`), SBB r16,r/m16 (`1B /r`) and SBB r/m16,r16 (`19 /r`) |
| [DOS display data](guest-memory.md#unavailable-display-geometry) | The [display probe](../../tests/fixtures/display.asm) reads column and page-size values through ES. CPU-only tests retain strict mapping by default. |
| ES memory override | `26` with direct `MOV AL,ES:moffs8` (`A0 iw`), `MOV AX,ES:moffs16` (`A1 iw`), `MOV ES:moffs8,AL` (`A2 iw`) and `MOV ES:moffs16,AX` (`A3 iw`), ADD (`01`), [ADD r8,ES:m8](runtime.md#es-byte-addition) (`02`, memory only), [ADD r16,ES:m16](runtime.md#es-word-addition) (`03`, memory only), MOV (`88`, `89`, `8A`, `8B`, `8C /0` and `8C /3` memory-only ES and DS stores, `8E /0` memory-only ES load through old ES, `C6 /0`, `C7 /0`), OR (`0B`), [SUB r16,ES:m16](runtime.md#es-word-subtraction) (`2B`, memory only), LES (`C4`) and memory-only near CALL (`FF /2`), far CALL (`FF /3`) and PUSH (`FF /6`) |
| [Memory POP](runtime.md#popping-a-word-into-memory) | Unprefixed `POP m16` (`8F /0`, `mod` ≠ `11b`), DS or BP-based SS destination only |
| Arithmetic and logic | `ADD`, `SUB`, `CMP`, `AND`, `OR`, `XOR`: accumulator-immediate, register/memory and groups `80`, `81`, `83`; `TEST`: accumulator-immediate and register/memory; `INC`/`DEC` r16 (`40`–`4F`) and r/m8 (`FE /0`, `/1`) |
| [ES word shift by one](runtime.md#es-word-shift-by-one) | `SHL ES:m16,1` (`26 D1 /4`), all 24 memory forms, independent of CL. |
| [SS word increment](runtime.md#ss-word-increment) | `INC SS:m16` (`36 FF /0`), 24 memory forms, CF preserved. |
| [SS word decrement](runtime.md#ss-word-decrement) | `DEC SS:m16` (`36 FF /1`), 24 memory forms, CF preserved. |
| [ES word adjustment](runtime.md#es-word-adjustment) | `INC ES:m16` (`26 FF /0`) and `DEC ES:m16` (`26 FF /1`), 24 memory forms each, CF preserved. |
| [ES byte increment and decrement](runtime.md#es-byte-increment-and-decrement) | `INC ES:m8` (`26 FE /0`) and `DEC ES:m8` (`26 FE /1`), 24 memory forms each, CF preserved. |
| [ES byte masks](runtime.md#es-byte-masks) | `AND m8,imm8` (`26 80 /4`) and `OR m8,imm8` (`26 80 /1`), each with 24 memory forms. |
| [SS word subtraction](runtime.md#ss-word-subtraction) | `SUB r16,SS:m16` (`36 2B /r`), 24 memory addresses × 8 destinations |
| [SS word comparison](runtime.md#ss-word-comparison) | `CMP r16,SS:m16` (`36 3B /r`, 24 addresses × 8 registers), `CMP SS:m16,imm16` (`36 81 /7 iw`, 24 memory forms) and `CMP SS:m16,sign-extended imm8` (`36 83 /7 ib`, 24 memory forms) |
| [ES comparisons](runtime.md#es-comparisons) | `CMP m8,imm8` (`26 80 /7 ib`, 24 forms), `CMP m16,imm16` (`26 81 /7 iw`, 24 forms), `CMP m16,sign-extended imm8` (`26 83 /7 ib`, 24 forms), `CMP m8,r8` (`26 38 /r`), `CMP r/m16,r16` (`26 39 /r`, also 64 register pairs), `CMP r8,m8` (`26 3A /r`) and `CMP r16,m16` (`26 3B /r`), each with 24 addresses × 8 registers. Both operands are read-only. |
| [Memory word increment and decrement](runtime.md#decrementing-a-memory-word) | Unprefixed `INC m16` (`FF /0`) and `DEC m16` (`FF /1`), all 24 memory forms. |
| [Store AH into flags](runtime.md#store-ah-into-flags) | Bare `SAHF` (`9E`) replaces SF, ZF, AF, PF and CF from AH. Preserves AX and all other flags. |
| [Load flags into AH](runtime.md#load-flags-into-ah) | Bare `LAHF` (`9F`) copies SF, ZF, AF, PF and CF with fixed reserved bits into AH. AL and FLAGS are preserved. |
| [Set carry](runtime.md#set-carry) | Unprefixed `STC` (`F9`) sets CF and `CMC` (`F5`) complements it. `CLC` (`F8`) clears it. All three cost one unit, advance IP by one and preserve every other flag. |
| [Guest interrupt flag](runtime.md#guest-interrupt-flag) | Unprefixed `CLI` (`FA`) clears IF and `STI` (`FB`) sets IF. Neither masks software `INT` or affects host interrupts. |
| [Add with carry](runtime.md#add-with-carry) | `ADC r8,r/m8` (`12 /r`, unprefixed), `ADC r/m16,r16` (`11 /r`, register or memory destination), `ADC r16,r/m16` (`13 /r`), `ADC r16,ES:m16` (`26 13 /r`, 24 memory forms), `ADC r/m8,imm8` (`80 /2 ib`) and `ADC r/m16,sign-extended imm8` (`83 /2 ib`) |
| [Byte rotate right through carry by one](runtime.md#byte-register-rotate-right-through-carry-by-one) | Bare register `RCR r8,1` (`D0 D8`–`D0 DF`), CF and OF only. |
| [Word rotates by one](runtime.md#word-register-rotates-by-one) | Bare register `ROL r16,1` (`D1 C0`–`D1 C7`), `ROR r16,1` (`D1 C8`–`D1 CF`) and `RCL r16,1` (`D1 D0`–`D1 D7`), CF and OF only. |
| [Byte rotate left by one](runtime.md#byte-register-rotate-left-by-one) | Unprefixed register `ROL r8,1` (`D0 C0`–`D0 C7`). |
| [Byte shift left by one](runtime.md#byte-register-shift-left-by-one) | Register `SHL r8,1` (`D0 E0`–`D0 E7`). |
| [Byte shift right by one](runtime.md#byte-register-shift-right-by-one) | Register `SHR r8,1` (`D0 E8`–`D0 EF`). |
| [Byte shifts by CL](runtime.md#byte-shifts-by-cl) | Register `SHL r8,CL` (`D2 E0`–`D2 E7`) and `SHR r8,CL` (`D2 E8`–`D2 EF`). |
| [Word shifts](runtime.md#word-shifts-by-cl) | Register `SHL r16,imm8` (`C1 E0`–`C1 E7`, 80186+), unprefixed `SHL`/`SAL r16,CL` (`D3 E0`–`D3 E7`) and `SHR r16,CL` (`D3 E8`–`D3 EF`), `SAR r16,CL` (`D3 F8`–`D3 FF`), plus `RCR r16,1` (`D1 D8`–`D1 DF`), `SHL r16,1` (`D1 E0`–`D1 E7`), `SHR r16,1` (`D1 E8`–`D1 EF`) and `SAR r16,1` (`D1 F8`–`D1 FF`) |
| [Immediate TEST](runtime.md#register-immediate-test) | `TEST ES:m16,imm16` (`26 F7 /0`, memory only), `TEST ES:m8,imm8` and `TEST SS:m8,imm8` (`26 F6 /0` and `36 F6 /0`, memory only), unprefixed `TEST r/m8,imm8` (`F6 /0`) and `TEST r/m16,imm16` (`F7 /0`, unprefixed) |
| [Register complement](runtime.md#register-complement) | Unprefixed `NOT r16` (`F7 /2` with `mod=11b`, `F7 D0`–`F7 D7`) |
| [Byte and word negation](runtime.md#register-negation) | Unprefixed `NEG r/m8` (`F6 /3`) and `NEG r/m16` (`F7 /3`), eight registers per width and all 24 memory forms. |
| Relative control flow | Short and near relative `JMP` (`EB`, `E9`), all short `Jcc`, `LOOP`, `LOOPE`, `LOOPNE`, `JCXZ` |
| [Near indirect call](runtime.md#near-indirect-calls) | Unprefixed `CALL r/m16` (`FF /2`), absolute offset from a register or a DS or BP-based SS word. The ES and CS overrides (`26 FF /2` and `2E FF /2`) read memory through the selected segment. All push only the fall-through IP. |
| [Near indirect jump](runtime.md#near-indirect-jumps) | Unprefixed `JMP r/m16` (`FF /4`), absolute offset from a register or a DS or BP-based SS word. Only IP changes. |
| [Relative input position](runtime.md#relative-input-position) | DOS INT 21h AX=4201h, signed CX:DX through an open stdin alias. Other AH=42h origins return a guest error. |
| [Switch character](runtime.md#dos-switch-character) | INT 21h AX=3700h queries the fixed DOS option prefix. |
| Interrupt boundary | `INT imm8` supports [installed guest handlers](runtime.md#guest-interrupt-vectors) outside 1Ah/20h/21h. The runtime handles `1Ah/AH=00h` ([fixed BIOS ticks](runtime.md#fixed-bios-ticks)), `20h`, `21h/AH=02h`, `09h`, `3Bh` ([mapped directory only](runtime.md#mapped-working-directory)), `19h`/`47h` ([current drive and directory](runtime.md#current-drive-and-directory)), `25h`/`35h` ([set/get interrupt vector](runtime.md#guest-interrupt-vectors)), `1Ah`/`2Fh` ([set/get DTA](runtime.md#disk-transfer-address)), `4Eh`/`4Fh` ([empty by default](runtime.md#empty-file-searches), [optional metadata searches](runtime.md#read-only-c-drive-fixture)), `30h` ([DOS version](runtime.md#dos-version)), `3Eh`/`45h`/`46h` ([close, duplicate and force duplicate](runtime.md#redirected-stream-handles)), `3Fh` ([stdin aliases](runtime.md#counted-stdin)), `40h` ([stdout aliases](runtime.md#counted-stdout)), `48h` ([paragraph allocation](runtime.md#paragraph-allocation)), `4Ah` ([program block resize](runtime.md#program-block-resize)) and `4Ch` |

The model implements CF, PF, AF, ZF, SF and OF with reference-style eager
updates. `MOV`, `LEA`, `LES`, `LDS`, `XCHG` and `NOT` preserve all flags; `INC` and `DEC` preserve CF.
`NEG` sets all six flags as for subtraction from zero at operand width, independent of incoming CF.
`AND`, `OR`, `XOR` and `TEST` deterministically clear AF although Intel specifies it as
undefined. Arithmetic preserves IF (`0200h`) and DF (`0400h`); `STD` sets and `CLD` clears only DF.
String copies, stores and loads preserve flags. `MOVSB` wraps SI and DI
independently. `STOSB` adjusts only DI after the write, wrapping by +1 with
DF clear or −1 with DF set. `LODSB` preserves AH; `LODSW` reads little-endian even
with DF set. Both loads adjust only SI by the operand width after reading.

All repeats use the full 16-bit CX. Zero initial CX skips data access and
preserves FLAGS and indices, but still requires decode. `REP MOVSB` and
`REP STOSB` decrement CX after each write regardless of ZF. `REPNE SCASB`
ignores incoming ZF. Each successful read sets the six arithmetic flags as
for AL minus the byte, moves DI by ±1 according to DF with 16-bit wrap and
decrements CX. Stop at CX=0 or on a match for REPNE or mismatch for REPE, retaining the last comparison flags.

`F2` accepts only `AE`, `F3` only `A4`, `A5`, `A6`, `AA`, `AB`, `AE` or `AF`, `36` only `0E`, `AC`, `A0`, `A1`, `A3` or memory forms of `C7 /0`, `FF /0`, `FF /1`, `FF /6`, `F6 /0`, `F7 /6`, `3B /r`, `81 /7`, `83 /7`, `89 /r`, `8C /2` and `8C /3`, and `26` only `AC` or the
ES memory forms listed above. A missing
follower gives `CPU_FETCH`; any other follower gives `CPU_UNSUPPORTED` at
the prefix before accessing data. Unsupported forms include
`F2 AF`, `F2 A6`, `CMPSW`, `F2 AB`, `F2 AA`, `F2 A4`, repeated loads
and segment overrides on string stores or scans.

Register `XCHG` reads both registers before writing either, including when they share a
word (`86 DF` swaps BL and BH). SP is an ordinary register, with no stack
access. Self-exchanges cost one unit like any other register exchange.

Memory `87` reads and writes the word at the original effective address
before replacing the register. A truncated encoding gives `CPU_FETCH`;
an invalid word gives `CPU_MEMORY` without changing either operand.

Memory forms of `86`, `10` and `F7 /2` decode the displacement and any
immediate but never access the operand: a truncated encoding gives `CPU_FETCH`,
a complete one `CPU_UNSUPPORTED` at the original opcode. Other `ADC` encodings
(`14`, `15`, `81 /2`), `LOCK` and other `SBB` forms remain unsupported.
Byte `IMUL` (`F6 /5`) remains unsupported.
`F7 /1` is rejected after ModR/M and displacement decode,
without fetching an immediate. In contrast,
unprefixed `81 /3` fetches its immediate and reads r/m before rejecting the extension:
an invalid data word gives `CPU_MEMORY` rather than `CPU_UNSUPPORTED`.

`D2` and `D3` use the full original CL, not just five bits. Zero preserves all flags;
nonzero counts use the [shift flag policy](../decisions/0019-word-shifts-by-cl.md).
Except for `26 D1 /4`, reject memory forms, rotates other than register `D0 /0`, `D0 /3`, `D1 /0`, `D1 /1`, `D1 /2` and `D1 /3`, `/6` and `SAR` outside register `D1 /7` and `D3 /7` after decoding the complete
ModR/M and displacement but before data access. Byte shifts and rotates outside register `D0 /0`, `D0 /3`, `D0 /4`, `D0 /5`, `D2 /4` and `D2 /5`, implicit-one word forms other than register `D1 /0`, `D1 /1`, `D1 /2`, `D1 /3`, `D1 /4`, `D1 /5` and `D1 /7`, immediate counts outside register `C1 /4` and shift prefixes other than the ES word SHL above remain unsupported.

`8E` decodes the complete displacement before rejecting CS and fields 4–7.
`MOV SS` accepts `8E D0`–`8E D7` (including SP) and 24 memory forms.
Read through the original registers before replacing SS. No SP adjustment,
stack preflight, IF change or extra instruction is part of the load.

`LEA` (`8D`) returns the 16-bit effective offset without accessing the operand.
It can therefore produce `FFFFh`; the register-only encoding is unsupported.
[`PUSH SP`](../decisions/0016-push-sp.md) stores SP **after** decrement for both `54` and `FF F4`. `PUSH CS`,
`PUSH DS` and `POP DS` preserve FLAGS and use SS even when DS is unmapped.
`PUSH CS` saves the segment value without changing CS. A following near call
pushes only IP in a separate instruction. `POP CS` (`0F`), other SS-prefixed stack
forms and `PUSH imm16` (`68`) remain unsupported.

`CB` checks both SS words before testing CS equality and then the target
byte. A different saved CS gives `CPU_UNSUPPORTED` even for an alias.
SP can wrap between the two reads. Only success advances SP by four.

`8F` decodes the full displacement before rejecting `/1`–`/7` or any
register form (including `8F C0`–`8F C7`). Only the 24 memory `/0` forms
read SS:SP. They save the whole word before writing overlapping bytes and
advance SP only after the checked store succeeds. FLAGS are unchanged.

`FF` decodes ModR/M and any displacement before rejecting `/7`
and register forms of `/0`, `/1`, `/3` and `/5` without accessing data or stack. Memory `/1` writes
back the decremented word before updating PF, AF, ZF, SF and OF. There is
no stack or target check for DEC. For `/2` and `/4`, the operand
is an absolute CS offset. `JMP SP` needs no stack access; `CALL SP` targets
the original SP. An unmapped target gives `CPU_FETCH` before the call can push.
For `/6` the operand is data: read the whole source before any overlapping
stack write, then fall through. A bad source or stack word gives `CPU_MEMORY`
without writing either byte. All faults leave IP at `FF`. No supported `FF`
form changes CS, and only DEC changes FLAGS.

Instruction fetch, fall-through and same-segment transfers can reach any byte of the
[COM segment](runtime.md#execution-bounds), including the PSP, initial stack, copied
code and zero-filled space past EOF. A byte fetch at `FFFFh` advances IP to
`0000h`. Word operations use explicit little-endian byte accesses, accept
odd offsets, and reject a word starting at `FFFFh` instead of wrapping its high
byte to `0000h`; this is an intentional safety difference from an 8086.

Unsupported: segment overrides other than the CS memory forms and DS forms listed above, ES word ADC, ES indirect far CALL, ES comparisons, byte and word addition, word subtraction, byte and word increments, word decrement, word shift by one, immediate byte and word TEST and byte masks, `26 AC`, `26 AD`, `2E AC`, `36 AC`, `36 A3`, `36 C4 /r`, `36 C5 /r`, `36 88 /r`, `36 89 /r`, `36 8A /r`, `36 8B /r`, `36 8C /2`, `36 8C /3`, `36 8E /0` and `36 8E /3`, prefix chains,
MOV to CS, `POP SS`, `HLT`, guest free (AH=49h), 80186+ instructions,
hardware interrupt delivery, other BIOS calls, DOS files and all PC devices. Each run has a fixed
[one-million-unit budget](runtime.md#execution-bounds): one per instruction,
except repeats cost [one per byte attempted](../decisions/0006-repeat-budget.md)
(minimum one). Exhaustion is a runtime failure. A mid-repeat stop keeps
completed writes or comparison flags and index updates, with IP at the
prefix and CX counting the bytes left. A match on the last unit completes
`F2 AE` with IP past `AE`.

## Validation scope

`ARGS.COM` reads the PSP count and walks the tail using existing ModR/M, `JCXZ`, `LOOP` and INT 21h/AH=02h support. No new opcode or DOS call is needed. The host and vamos CLI tests also run a [binary PSP probe](../../tests/fixtures/psp.asm) that emits the count, tail, CR, entry byte and initial PSP:0002 word for exact comparison. The launch word is `00 12`, `00 40` or `00 A0` for 72, 256 or 640 KiB respectively. A separate Kickstart 1.3 smoke test checks `40 12` for a configured 73 KiB total outside the default fallback sequence.

`WRITE.COM` writes the same payload and CRLF in two counted DOS calls, checking CF and AX after each. The [test-only write probe](../../tests/fixtures/test-write.asm) exercises invalid handles, flag preservation, zero and one byte at `FFFFh`, 257 bytes from odd offset `FEFFh`, and a buffer containing NUL and `$`. The CLI also checks that a two-byte request at `FFFFh` emits only the diagnostic.

The [handles probe](../../tests/fixtures/handles.asm) saves stdin in 3, closes 0 and forces 2 onto 0. A read through 0 returns error 6. With input `AB`, slots 3 and 4 read successive bytes. After closing 3 the program duplicates stdout into 3, replaces 0 with stdout, closes 1 and writes both bytes through 0. A failed assertion reaches HLT.

The [stdin echo probe](../../tests/fixtures/test-stdin.asm) issues INT 21h/AH=3Fh at `010Ah` with BX=0, CX=256 and DX=`012Dh`. It checks carry, returns via the PSP at `0127h` on AX=0 and rejects counts above CX. `MOV CX,AX` at `0116h` passes the actual count to AH=40h (BX=1) at `011Dh`. Only CF clear and AX=CX allow another read. A failed assertion exits with status 2. The POSIX and 68000 vamos CLI suites check binary echo through EOF from files and pipes. Both [Kickstart 1.3 profiles](../testing.md#kickstart-13-in-fs-uae) check the same files and use the PSP probe separately to verify the tail under combined redirection. No new CPU instructions or guest file operations.

The [test-only copy probe](../../tests/fixtures/test-copy.asm) shifts `ABCDE_` right to `AABCDE` with DF set, then clears DF and expands `A_____` to `AAAAAA` by reading earlier writes. The CLI checks both CRLF-terminated lines and status 0. CPU tests cover index wrap, a synthetic large backward overlap, invalid prefixes, fetch bounds and partial repeats across budget limits.

The [relocation probe](../../tests/fixtures/test-relocate.asm) jumps to a routine copied to `3579h`. It checks the relocated return IP with `CALL`/`POP`, writes `Relocated` plus CRLF and returns via the PSP. CPU tests also call a copied routine, fall through to overwritten code, execute zeros under budget and use short mappings to test genuine truncation and fault ordering.

The [register exchange probe](../../tests/fixtures/test-xchg.asm) checks SI/DI, AX/BX and BL/BH, then writes `XCHG OK` plus CRLF. CPU tests exercise all 64 register pairs at each width, all eight short forms and all 192 memory forms of each of `86` and `87` with FLAGS set and clear. The memory exchanges use synthetic cases, not 8088 captures.

The [byte exchange probe](../../tests/fixtures/test-xchg-byte.asm) runs
`86 05` at 0107h with DI=0147h. It swaps AL=31h with 41h, preserving AH,
carry and the next byte. It then swaps AH with 42h at BX+1, leaving AX=4241h,
the memory word 5A31h and carry clear. It prints `XCHG BYTE OK` plus CRLF.

The [memory exchange probe](../../tests/fixtures/test-xchg-mem.asm) swaps AX=`1234h` with `ABCDh` at DS:016F (`87 06 6F 01` at `010Ah`) and checks carry and zero before comparing the results. With DS one paragraph below SS, `87 6E 00` at `0126h` loads BP=`5678h` and leaves the old BP at SS:0183. After restoring DS it checks the original slot, the decoy at DS:0173, guards and SP, prints `XCHG MEM OK` plus CRLF and returns via the PSP.

The [test-only load probe](../../tests/fixtures/test-lods.asm) checks SI, AH preservation and odd little-endian words in both directions, then writes `LODS OK` plus CRLF. CPU tests also check flags, zero and nonzero CX, budget limits, independent SI and IP wrap, rejected prefixes and unchanged state on failed reads.

The [XLAT probe](../../tests/fixtures/test-xlat.asm) follows a byte table through indices 00h, 80h and FFh, verifying AH, BX, carry and zero. BX=FFFFh plus AL=1 reads CDh at PSP:0000. The probe prints `XLAT OK` plus CRLF and returns via the PSP.

The [DS byte load probe](../../tests/fixtures/test-ds-load-al.asm) executes `A0 3B 01` at `0109h` with DS one paragraph below ES. It checks carry and AX=`5A81h`. After POP DS the same encoding at `0114h` must give AX=`5A32h`.

The [ES:LODSW probe](../../tests/fixtures/test-es-lodsw.asm) reads `0019h` and `25E3h` at ES:0175h and ES:0177h with CX zero (`26 AD` at `010Ch` and `0110h`). Bare `AD` at `0124h` reads `1234h` through DS. With DF set, `012Eh` and `0132h` read the pair in reverse order and leave SI at `0173h`.

The [ES:LODSB probe](../../tests/fixtures/test-es-lodsb.asm) loads ES through the original ES from PSP:002Ch (`26 8E 06 2C 00`). With CX=0, `26 AC` at `010Fh` reads `C` from ES:0004, then `AC` at `011Bh` reads zero from DS:0005 rather than `:` from the environment. The probe checks AX and SI after each load, writes `ES LODSB OK` plus CRLF and returns via the PSP.

The [SS byte store probe](../../tests/fixtures/test-ss-store-byte.asm) writes AL to an odd field at SS:014Dh (`36 88 05` at `010Bh`) and AH to its neighbour through BP−2 (`36 88 66 FE` at `0113h`). It checks carry, the resulting word 4258h, the DS decoy 1234h and the original AX and DI before printing `SS BYTE OK` plus CRLF.

The [SS byte load probe](../../tests/fixtures/test-ss-byte-load.asm) runs
`36 8A 87 75 72` at 010Fh with BX=0061h. SS:72D6h holds 98h, DS holds 00h
and ES holds 45h. AX becomes AB98h and carry stays set. Odd BP plus one
loads AH and BX supplies its own address for a BH load. Success prints
`SS BYTE LOAD OK` and CRLF.

The [SS word load probe](../../tests/fixtures/test-ss-load.asm) executes `36 8B 3D` at `0108h` with DI pointing at an odd word. It reads 4567h through SS, preserves carry and loads the same value using BP−2 at `0116h`. The following BX load reads the DS decoy 1234h. Success prints `SS LOAD OK` plus CRLF.

The [CS:LODSB probe](../../tests/fixtures/test-cs-lodsb.asm) separates DS, CS and ES by one paragraph each. `2E AC` at `0111h` reads C at CS:014Ch and preserves AH=5Ah and carry. Bare `AC` reads d through DS, then `26 AC` reads e through ES. SI ends at 014Fh. Success prints `CS LODSB OK` plus CRLF.

The [SS to ES probe](../../tests/fixtures/test-ss-es.asm) gives DS, ES and
SS separate words at the same odd offset. `36 8E 07` at 010Eh loads ES with
3456h from SS:[BX] and preserves carry. `36 8E 46 02` at 011Dh then loads
5678h through SS:[BP+2]. The probe restores SS before returning through the PSP.

The [SS:LODSB probe](../../tests/fixtures/test-ss-lodsb.asm) loads SS one paragraph above DS. `36 AC` at `010Eh` reads `S` at SS:01B7 rather than `D` at DS:01B7. Bare `AC` at `0112h` reads `d` at DS:01B8 rather than `s`. It restores SS and checks both bytes, AH and SI. The probe then uses `36 A3` through the shifted SS, restores SS, checks the stored word and its DS decoy, repeats the check with `36 8C 17` at `0151h` using BX and SS, verifies the original SP via `36 89 67 04` at `016Ah`, checks the direct DS store `36 8C 1E` at `0185h` through SS, restores DS from that word with `36 8E 1E` at `019Dh`, prints `SS LODSB OK` plus CRLF and returns via the PSP.

The [ES shift probe](../../tests/fixtures/test-es-shl.asm) executes `26 D1 67 0E` at `010Ah` with CL=0 and CF set. It checks that the word changes from 1 to 2 and carry clears. The odd BP form `26 D1 66 02` at `011Fh` shifts 8000h to zero with CL=FFh and verifies OF, CF and ZF. The probe checks adjacent bytes and the DS and SS decoys before printing `ES SHL OK` plus CRLF.

The [ES far CALL probe](../../tests/fixtures/test-es-far-call.asm) executes `26 FF 5F 1C` at `010Fh` and `26 FF 5E 00` at `0120h`. Both read the odd pointer at ES:0173h, one paragraph below the DS and SS decoy. The callee at `0143h` checks the saved CS and returns the saved IP in DX via RETF. The caller checks `0113h` and `0124h` respectively, restored SP and the decoy word.

The [word TEST probe](../../tests/fixtures/test-word-mask.asm) checks the 0200h mask on an odd direct word and the sign bit through BP after changing DS. A zero DS decoy and the intact SS word distinguish the two paths. Success prints `WORD MASK OK` plus CRLF.

The [SS byte TEST probe](../../tests/fixtures/test-ss-test.asm) executes
`36 F6 87 75 72 E0` at 010Ch with BX=0045h. The byte at SS:72BAh is 58h,
while DS and ES hold 00h and 80h. JNE at 0112h takes the 0Ah displacement
to 011Eh. The probe checks the flags, a zero mask, BP addressing and the
unchanged byte before printing `SS TEST OK` plus CRLF.

The [ES word TEST probe](../../tests/fixtures/test-es-word-test.asm)
runs `26 F7 47 02 20 00` at 0109h. ES:0159h holds 8020h while DS:0159h
holds zero. BP selects the same ES word with an 8000h mask. The probe
checks carry, overflow, sign, parity, zero and the unchanged word.
CPU tests cover all ModR/M bytes, short fetches, partial reads and wrap.

The [ES byte TEST probe](../../tests/fixtures/test-es-test.asm) executes `26 F6 47 28 01` at `0108h` against ES:014Eh. The zero byte takes JZ with CF clear. At `0119h`, ES:[BP+1] selects 81h at odd offset 014Fh, so mask 01h leaves ZF clear. Mask 81h at `0120h` sets SF and PF. The probe checks both source and decoy words before printing `ES TEST OK` plus CRLF.

The [ES decrement probe](../../tests/fixtures/test-es-dec.asm) executes
`26 FE 0E E6 0B` at 010Fh. A one becomes zero and JZ takes the branch with
carry still set. The DS decoy remains 55h. The second DEC uses odd ES:[BP]
to turn 80h into 7Fh with overflow set and carry clear.

The [ES increment probe](../../tests/fixtures/test-es-inc.asm) uses `26 FE 07` to increment zero with carry set, then increments FFh through BP with carry clear. It then executes `26 FF 47 0C` at `0142h` with carry set and `26 FF 46 02` at `0155h` with carry clear. The odd ES words change from zero to one and FFFFh to zero respectively. At `018Dh`, `26 FF 4F 04` decrements zero to FFFFh and takes JS with CF set. At `019Fh`, `26 FF 4E 00` decrements one to zero with CF clear. It checks CF, ZF, the DS and SS decoys and the surrounding bytes before printing `ES INC OK` plus CRLF.

The [byte SBB probe](../../tests/fixtures/test-sbb-byte.asm) executes
`1A C0` at 0105h after NEG AL sets carry. AX becomes 5AFFh. It checks
signed overflow with AH minus AL and a borrowed FFh from DS:BX that
leaves AL zero with carry set. Success prints `SBB BYTE OK` and CRLF.

The [byte ADC source probe](../../tests/fixtures/test-adc-byte-source.asm) uses explicit register-direction bytes at `0104h` (`12 FB`) and `0116h` (`12 E0`). With carry set, BH changes from 7Fh to 80h with overflow and AH wraps from FFh to zero with carry. `12 76 FE` at `0129h` adds the odd SS byte 0Fh and carry to DH=F0h, keeping DL=5Ah and the source intact. The DS decoy is 80h. Success prints `ADC BYTE OK` plus CRLF.

The [word ADC destination probe](../../tests/fixtures/test-adc-dest.asm) executes `11 16 A8 13` at `0104h` with DX zero and CF clear, then at `0117h` after ADD wraps AX to zero. The carry changes DS:13A8h from 7FFFh to 8000h with OF set and CF clear. At `013Bh`, `11 6E 01` uses BP=13A8h as both source and address base. The odd SS word at 13A9h becomes 1429h and adjacent bytes stay zero.

The [ES ADC probe](../../tests/fixtures/test-es-adc.asm) executes `26 13 57 0E` at `0109h` with CF clear. The word at ES:016Dh gives DX=`25DEh`. A low-word ADD wraps AX from FFFFh to zero and sets CF. At `0121h`, `26 13 56 02` adds the zero word at ES:016Fh and that carry to `7FFFh`. The probe checks DX=`8000h`, OF, SF and PF set, CF clear and intact source and decoy words.

The [ES byte addition probe](../../tests/fixtures/test-es-add-byte.asm) uses
distinct DS, SS and ES bytes at offset 0165h. At 0110h, `26 02 04` adds
01h to AL with carry set and checks AX=5A80h and signed overflow. At 0125h,
`26 02 7E FC` adds the same byte to BH through BP−4, checking zero, carry,
BL and all three source bytes.

The [ES word addition probe](../../tests/fixtures/test-es-add-source.asm) adds the odd word 00F8h to zero with incoming carry set (`26 03 44 1E`). It checks AX=00F8h and clear CF, then uses BP to add 1 to 7FFFh through ES. It verifies OF set, CF clear, DX=8000h and intact source and decoy words before printing `ES ADD OK` plus CRLF.

The [direct SS byte probe](../../tests/fixtures/test-ss-direct-al.asm)
executes `36 A0 7C 77` at 010Ch with AX=5AFFh and carry set. It checks
AX=5A20h, carry preservation and the comparison with a space. Bare DS
and explicit ES yield 00h and 45h. Odd SS:777Dh reads 81h without
changing AH. The probe prints `SS LOAD AL OK` and CRLF.

The [direct SS load probe](../../tests/fixtures/test-ss-direct-ax.asm)
executes `36 A1 78 77` at 0109h with carry set. Its synthetic bytes B1h,
4Bh and FEh yield 4BB1h at SS:7778h and FE4Bh at SS:7779h. It checks
distinct DS and ES words at 7778h before printing `SS LOAD AX OK` plus CRLF.

The [SS-prefixed PUSH CS probe](../../tests/fixtures/test-ss-push-cs.asm)
selects distinct DS and ES paragraphs, sets carry and pushes CS on an odd
stack. POP DX checks the saved value, carry and SP. Bare PUSH CS restores
DS via POP DS before the probe prints `SS PUSH CS OK` with CRLF.

The [signed word product probe](../../tests/fixtures/test-imul.asm) executes
`F7 EA` at 0107h with AX=0, DX=10 and carry set. It checks for a zero
product and clear CF and OF. It also checks −32768 times −1, the square
of −32768 via AX, an odd DS word of −3 and a BP word of +1. Success
prints `IMUL OK` and CRLF.

The [signed word division probe](../../tests/fixtures/test-idiv.asm)
executes `F7 FB` at 0109h with DX:AX=0000:002Ah and BX=2. It checks
carry preservation, AX=21 and DX=0, then exercises negative dividends,
odd DS and BP-based divisors and the exact minimum quotient. It prints
`IDIV OK` and CRLF. Both CLI suites also check divide-error status 10
and opcode F7h at 0100h for zero and 0109h for −2147483648 divided by −1.

The [CS multiply probe](../../tests/fixtures/test-cs-mul.asm) executes
`2E F7 26 F9 01` at 0109h with AX=10 and CS:01F9h holding 7. It checks
DX:AX=0000:0046h with CF and OF clear, then multiplies FFFFh through BP
by the same word, yielding 0006:FFF9h with CF and OF set. The source
and DS decoy remain intact. Success prints `CS MUL OK` and CRLF.

The [SS division probe](../../tests/fixtures/test-ss-div-word.asm) uses
`36 F7 37` with DX:AX=0000:0001, an odd SS word of 000Ah and DS and ES
decoys of zero and one. It checks carry, AX=0 and DX=1, then divides
0009:FFFF through BP to check quotient FFFFh and remainder 9.

The [SS subtraction probe](../../tests/fixtures/test-ss-sub.asm) executes
`36 2B 06 84 7B` at 010Ch with distinct DS, ES and SS. It checks zero and
clear carry, then subtracts one from 8000h through an odd SS:BP address,
checks overflow and verifies the source before printing `SS SUB OK` plus CRLF.

The [SS word source probe](../../tests/fixtures/test-ss-cmp-source.asm)
executes `36 3B 17` at 010Dh. DX=0 is below the odd SS word 000Ah at
015Dh. The probe takes JB, checks equality with incoming carry set and
tests signed overflow through BP. DS and ES hold separate decoys.

The [SS full immediate probe](../../tests/fixtures/test-ss-cmp-iw.asm)
executes `36 81 3E 90 7B 4A 85` at 0109h with SS:7B90h equal to 854Ah.
`76 10` at 0110h branches to 0122h. The probe checks equality and clear
carry, compares odd SS:7B93h against 0080h and FF81h, then checks the
signed byte form and both segment decoys. It prints `SS CMP IW OK` plus CRLF.

The [SS comparison probe](../../tests/fixtures/test-ss-imm-cmp.asm) executes
`36 83 3E 78 74 00` at 0109h with separate DS and ES decoys. A zero SS
word makes JNE fall through. At odd SS:747Bh, FF80h compares equal to
signed byte 80h, below FFFFh and above 007Fh in unsigned branches.

The [ES immediate comparison probe](../../tests/fixtures/test-es-imm-cmp.asm) executes `26 83 7F 14 00` with an odd zero word through ES and takes JZ despite incoming carry. BP-based comparisons check FF80h against −128, FFFFh against −1 and signed overflow for 8000h minus 127. The probe verifies the source words and prints `ES IMM CMP OK` plus CRLF.

The [register comparison probe](../../tests/fixtures/test-es-reg-cmp.asm)
sets ES to FFFFh and carry to one. At 010Ch `26 39 C2` compares DX=2002h
against AX=2000h. JAE skips the failure jump. The probe reverses the
operands, compares DX with itself and checks both registers before output.

The [ES word comparison probe](../../tests/fixtures/test-es-word-cmp.asm) executes `26 3B 57 06` with DX and the ES word both zero. It takes JAE and verifies ZF. An odd BP-based ES word then produces signed overflow without borrow. The probe checks DX and the source, then executes `26 39 47 0C` with a zero ES word and AX=1. It takes JL, checks the borrow and verifies both operands. Reversing the comparison with `26 3B` clears carry and leaves JL untaken. It finishes by printing `ES WORD CMP OK` plus CRLF.

The [ES comparison probe](../../tests/fixtures/test-es-cmp.asm) loads ES one paragraph below DS and SS. `26 81 3D 01 00` at `0107h` compares the odd word at ES:01A7 (`8000h`) with 1 and checks overflow without borrow. `26 38 66 FF` at `012Ch` compares its low byte with AH=1 and checks borrow. The following bare comparisons see 1 through DS and SS respectively. `26 38 05` at `0139h` checks equality with AL=0. The probe also checks register-first AL equality through BX and AH against an ES byte through BP. It verifies AX and both words, then applies `26 80 67 1A E9` at `0166h` and `26 80 4F 1A 16` at `016Dh`. The low byte becomes `16h` while DS:01B7 remains 1. At `0189h` it subtracts the odd ES word from AX with `26 2B 07` and checks zero, no borrow and an unchanged source before printing `ES CMP OK` plus CRLF and returning via the PSP.

The [test-only STOSB probe](../../tests/fixtures/test-stosb.asm) loads ES from PSP:002Ch. With CX=0, `AA` at `010Dh` stores `O` at `01FF:0158` and advances DI. With DF set, `AA` at `0117h` stores `K` at `01FF:0159` and restores DI. The probe checks `[OK]` through DS (the `O` is at `0200:0148`), prints `STOSB OK` plus CRLF and returns via the PSP.

The [repeat store probe](../../tests/fixtures/test-rep-stosb.asm) clears four bytes forward, writes two exclamation marks backward and stores two copies of AX through ES with `REP STOSW`. It checks the resulting words through DS. It prints `REP STOSB OK` plus CRLF and returns via the PSP.

The [REPNE SCASB probe](../../tests/fixtures/test-repne-scasb.asm) loads ES from PSP:002Ch and searches `C:\APP.COM`. `F2 AE` at `010Dh` finds the NUL going forward (DI=`000Fh`, CX=2); at `012Ah` it finds `C` going backward from `M` (DI=`000Ah`, CX=7). At `013Fh` the count runs out just before that `C` (DI=`000Bh`, CX=0). The final bare `AE` at `0186h` checks equality and a one-byte advance with CX still zero. The probe checks ZF before comparing DI or CX, prints `REPNE SCASB OK` plus CRLF and returns via the PSP.

The [SAHF probe](../../tests/fixtures/test-sahf.asm) saves 47h in AH at `0103h`. After ADD produces AL=80h, `9E` at `0108h` restores CF, ZF and PF, clears SF and keeps OF set. The branches check these flags before comparing AX with 4780h. At `011Ah` and `0123h`, SAHF followed by LAHF maps FFh and 00h in AH to D7h and 02h while preserving AL=80h.

The [LAHF probe](../../tests/fixtures/test-lahf.asm) replaces stale FFh in AH at `0105h` with 06h while AL stays 0Bh. At `0112h` it captures zero, parity and carry as 47h. At `0121h` the sum 7Fh + 1 gives AX=9280h after LAHF. The following branches check that overflow and sign remain set and carry stays clear. Success prints `LAHF OK` plus CRLF.

The [STC probe](../../tests/fixtures/test-stc.asm) starts with `XOR AX,AX`. `F9` at `0102h` sets carry and leaves ZF set, so neither `JNC` nor `JNZ` branches. `F9` at `0107h` keeps carry set for a taken `JC`. After `MOV DX,0`, `ADC DX,0` (`83 D2 00` at `010Fh`) must yield 1 with carry clear. The final pair of `CLC` instructions checks both incoming carry states with `JC` and `JNC` while retaining ZF. Two `CMC` instructions exercise both carry branches while preserving ZF. With BX=3 and carry initially clear, `CMC; RCR BX,1; SHR BX,1` yields `4000h` with carry set. The probe prints `STC OK` plus CRLF and returns via the PSP.

The [CLI/STI probe](../../tests/fixtures/test-cli-sti.asm) executes `CLI` at `010Dh`, queries DOS with `INT 21h` at `010Eh` and executes `STI` at `0114h`. It checks carry and zero before and after `STI`, the version reply and the original stack. Only the C tests inspect IF directly. These offsets are specific to the probe.

With CF set and CX=1, `ADC CX,CX` (`13 C9`) sets CX to 3. The following `REP MOVSB` (`F3 A4`) copies the three letters of `ADC` and leaves the fourth destination byte untouched. The [test-only ADC probe](../../tests/fixtures/test-adc.asm) carries through an odd `LODSW`, `ADC AX,AX` (`11 C0`), `ADC CX,CX` (`11 C9`) and `ADC CX,+1` (`83 D1 01`). It checks CF clear, AX=1 and CX=3 and executes `ADC AH,0` (`80 D4 00`) with carry set and clear, preserving AL=5Ah, before writing `ADC OK` plus CRLF. CPU tests cover all 64 register pairs and eight immediate destinations with both carry inputs, flag edges, sign extension, fetch wrap, budgets and fault ordering.

The [word RCL probe](../../tests/fixtures/test-rcl-word.asm) executes
`D1 D0` at 0107h with AX=8000h and CF set, yielding 0001h with CF and OF set.
It rotates SP from 4000h to 8000h with CF clear and restores the stack
before printing `RCL WORD OK` and CRLF.

The [word rotate probe](../../tests/fixtures/test-rotate-word.asm) executes
`D1 C7` at 010Bh and `D1 CF` at 0115h. With DI and CL zero the first
rotate clears OF and keeps SF set and ZF clear. It rotates CX from
8000h to 0001h and back, then rotates SP=8001h right to C000h and
restores SP before using the stack. Success prints `ROTATE WORD OK` and CRLF.

The [byte RCR probe](../../tests/fixtures/test-rcr-byte.asm) executes
`D0 DC` at 0108h with CL zero and AX=005Ah. It checks that ZF stays
clear and AL survives. With carry set, BL=01h becomes 80h with OF set
and BH=81h becomes C0h with OF clear. The final CL=80h becomes 40h
with carry initially clear. Success prints `RCR BYTE OK` plus CRLF.

The [byte rotate probe](../../tests/fixtures/test-rol-byte.asm) executes `D0 C3` at `0105h` with CL zero. BL changes from 80h to 01h, CF and OF set, ZF stays set and BH remains 5Ah. At `0117h` BH rotates from C0h to 81h with CF set and OF clear. At `0126h` CL rotates from 40h to 80h with CF clear and OF set. Success prints `ROL BYTE OK` and CRLF.

The [variable SAR probe](../../tests/fixtures/test-sar-cl.asm) shifts
FFFDh to FFFEh at 0107h (`D3 FB`), checks CX shifting itself by 32,
restores SP after shifting by 16 and checks CF and ZF at count zero.
Success prints `SAR CL OK` plus CRLF.

The [word SAR probe](../../tests/fixtures/test-sar-one.asm) executes
`D1 FF` at 0105h with CX zero and checks DI=8800h becomes C400h.
It checks carry, overflow, sign, zero and parity, then shifts CX=8001h,
SP=FFFFh and DX=1. It restores SP before using DOS and prints
`SAR ONE OK` plus CRLF.

The [byte SHL probe](../../tests/fixtures/test-shl-one.asm) executes
`D0 E3` at 0107h with CL zero and BX=7E40h. JZ falls through and JNC
branches with BX=7E80h. Shifting CL=80h produces zero with carry and
overflow. AH=C1h becomes 82h with carry and clear overflow. The probe
prints `SHL ONE OK` and CRLF.

The [single-bit byte probe](../../tests/fixtures/test-shr-one.asm) executes `D0 E9` at `0107h` and `0109h`. With AX=0030h and CX=22C0h, `CMP CL,AL` takes JE at `010Dh` and leaves CH intact. `D0 EC` at `0122h` shifts AH=81h into 40h with CF and OF set.

The [byte shift probe](../../tests/fixtures/test-shr-byte.asm) shifts AL=10h right by four with carry set and checks AX=1 and CX=2204h. It verifies OF and CF for AH=81h shifted once, then checks `SHR CL,CL` and a count of 32 on CH. Success prints `SHR BYTE OK` plus CRLF.

The [synthetic shift probe](../../tests/fixtures/test-shift-cl.asm) uses CL=4 for `SHR AX,CL` (`D3 E8` at `010Bh`) and `SHL BX,CL` (`D3 E3` at `011Ah`). It checks the paragraph calculation and a zero word with carry. `SHL CX,CL` (`D3 E1` at `012Eh`) shifts `8001h` to 2 with CF and OF set. These are probe offsets, not observed FIND instructions or 8088 captures.

The [test-only NOT probe](../../tests/fixtures/test-not.asm) checks CF, OF, ZF and SF before comparing the complemented AX with `EDCBh`. A second `F7 D0` restores `1234h` and preserves clear carry. The CLI checks `NOT OK` plus CRLF and status 0. CPU tests cover all eight registers, full FLAGS preservation, a carry branch after wrapping fetch, budgets, truncation and rejected forms.

The [byte NEG probe](../../tests/fixtures/test-neg-byte.asm) executes
`F6 D8` at 0104h with AX=5A80h. AL remains 80h with OF and CF set.
It checks AH independently and negates zero and FFh in adjacent bytes
before printing `NEG BYTE OK` and CRLF.

The [memory NEG probe](../../tests/fixtures/test-neg-memory.asm) executes
`F7 5E F2` at 010Ch. With BP=90E8h, SS:90DAh changes from FFE3h to 001Dh
with carry and even parity set. The probe checks DS and ES decoys, a BX
destination, odd direct words for zero and 8000h, and prints `NEG MEM OK`
plus CRLF. The CLI checks a word at FFFFh reports invalid guest memory at 0100h.

The [test-only NEG probe](../../tests/fixtures/test-neg.asm) executes `NEG CX` (`F7 D9`) at `0106h`, `0113h` and `0123h`. It checks carry and zero for `0000h`, carry and sign without overflow for `0001h`, and overflow and carry for `8000h` before comparing the results. It prints `NEG OK` plus CRLF and returns via the PSP.

The [synthetic unpacking probe](../../tests/fixtures/test-unpack.asm) combines relocation, string operations, exchange, `ADC` and `NOT` in one COM run. A backward `REP MOVSB` relocates the unpacker and its input to `3579h`. After checking its IP, the copy reads a literal count with `LODSB` and overwrites `0100h` with the payload. `XCHG BL,BH` decodes the high-byte-first target `0104h`; subtracting the return IP `0103h` changes `E8 01 04` to `E8 01 00`.

An odd `LODSW` reads `8000h` with carry set. `ADC AX,AX` yields 1 and sets carry. `NOT AX` yields −2 without clearing carry, so `ADC CX,CX` then `ADC CX,+1` take CX from 1 to 3 to 4. With two literal bytes `AB` at `0600h`, the four-byte forward match reads its own first two writes. The guest appends CRLF, checks the indices, CX and a trailing guard, then returns to `0100h`. The fixed-up call checks the stack and return IP, writes the eight generated bytes via AH=40h and checks CF and AX. The CLI requires `ABABAB` plus CRLF and status 0 via the PSP. This single invented match says nothing about a real unpacker's budget or format.

The [segment probe](../../tests/fixtures/test-segments.asm) starts with `MOV DX,CS` (`8C CA`) and stores CS, DS, ES and SS at odd offsets alongside PSP:0002 and PSP:002Ch. Both CLI suites check all six words at 72, 73, 256 and 640 KiB. Only PSP:0002 varies. This probe reads `01FFh` from the PSP without following it. The COM tests check the [environment contents](runtime.md#dos-environment) separately. CPU tests use distinct segments to distinguish all 32 register forms and verify that memory destinations use DS or SS independently of the source.

The [absent coprocessor probe](../../tests/fixtures/test-escape.asm) brackets
register and BP-relative memory escapes with WAIT. It checks carry, the
unchanged zero stack word, the absence branch and restored SP.

The [bare comparison probe](../../tests/fixtures/test-cmpsb.asm) compares
two 43h bytes through different segments with CX zero and carry set.
JNE falls through. The reverse comparison checks 01h minus 02h, both
indices and CX=12 before printing `CMPSB OK` with CRLF.

The [CS direct store probe](../../tests/fixtures/test-cs-store-ax.asm) uses
`2E A3 F9 01` at 010Fh. It replaces the odd CS:01F9h word with 0046h,
checks carry, AX and adjacent guards, and leaves DS and ES decoys intact.
Success prints `CS STORE AX OK` and CRLF.

The [ES direct store probe](../../tests/fixtures/test-es-store-ax.asm) writes
AX=9148h using `26 A3 E2 85`. It checks carry, AX, both adjacent guards
and independent DS and SS words at 85E2h before printing `ES STORE AX OK`.

The [SS INC probe](../../tests/fixtures/test-ss-inc.asm) runs
`36 FF 06 12 7A` at 0109h. It checks SS:7A12h changes from zero to one
with CF clear and preserves distinct DS and ES words. Odd BP increments
7FFFh to 8000h with OF and CF set. BX+5 takes FFFFh to zero while keeping
CF set. Success prints `SS INC OK` followed by CRLF.

The [SS DEC probe](../../tests/fixtures/test-ss-dec.asm) runs
`36 FF 0E 8C 7B` at 0109h. SS:7B8Ch changes from 8422h to 8421h
with carry set. It checks distinct DS and ES decoys, decrements zero
at odd BP with carry clear and takes 8000h to 7FFFh via BX+5 with
overflow set. It prints `SS DEC OK` and CRLF.

The [SS PUSH probe](../../tests/fixtures/test-ss-push-word.asm) executes
`36 FF 36 D2 83` at 010Eh with SP=90E2h. It pops 2EA3h, checks carry,
repeats through odd BP, checks DS and ES decoys via BX and prints
`SS PUSH WORD OK` plus CRLF.

The [CS PUSH probe](../../tests/fixtures/test-cs-push-word.asm) executes
`2E FF B7 9B 4D` at 4B1Ch. BX=0052h selects the odd word at CS:4DEDh.
It pops 51E3h, repeats through BP, checks distinct DS and SS decoys and
prints `CS PUSH OK` plus CRLF.

The [CS CALL probe](../../tests/fixtures/test-cs-call-word.asm) executes
`2E FF 97 7C 4C` at 4B04h with BX=000Ch. CS:4C88h holds 4CD4h.
The callee observes 4B09h on the odd SS stack and returns. A BP call
uses the same CS word despite separate DS and SS failure targets.

The [DS register AND probe](../../tests/fixtures/test-ds-and.asm) executes
`3E 21 5E 04` at 010Fh with BP+4 selecting an odd word. It checks FFFFh
masked by BX=3FFFh, the flags, BX and distinct SS and ES decoys.
A second mask of C000h produces zero. Success prints `DS AND OK` plus CRLF.

The [DS logic probe](../../tests/fixtures/test-ds-logic.asm) masks an odd
DS word at BP+2 with `3E 81 66 02 FF C7` at 010Fh, then sets the cleared
bits with `3E 09 5E 02` at 011Dh. It checks carry, overflow, sign, parity,
the restored BA81h and separate SS and ES words before printing `DS LOGIC OK`
plus CRLF. CPU steps also check the intermediate 8281h and the zero case.

The [DS jump probe](../../tests/fixtures/test-ds-jmp.asm) executes
`3E FF 66 68` at 010Eh. The odd word at DS:[BP+68h] selects 0117h.
CS, SS and ES at that offset point to failure. The probe checks carry,
SP and the SS and ES decoys, then jumps through a direct DS word.
It prints `DS JMP OK` and CRLF.

The [DS load probe](../../tests/fixtures/test-ds-load-word.asm) runs
`3E 8B 56 02` at 010Fh with BP=7DF6h. DX changes from 3FFFh to 3800h
through DS:7DF8h with carry set. Bare and ES loads read 1234h and 5678h.
After BP advances by one, the probe loads BP itself from odd DS:7DF9h
and checks AB38h. It prints `DS LOAD OK` and CRLF.

The [DS store probe](../../tests/fixtures/test-ds-store-word.asm) executes
`3E 89 56 68` at 010Fh. DX supplies 4BB1h at odd DS:014Dh. The probe checks
carry, the adjacent guard bytes and distinct SS and ES words at the same
offset before printing `DS STORE OK` plus CRLF.

The [DS CALL probe](../../tests/fixtures/test-ds-call.asm) selects a distinct
DS, reads the return word through BP and returns with carry set. It checks
the resume address and restored SP before printing `DS CALL OK` plus CRLF.

The [CS byte OR probe](../../tests/fixtures/test-cs-or-byte.asm) executes
`2E 0A B7 F4 49` at 0115h. With BX=1 the byte at CS:49F5h is 40h,
and DX changes from 3800h to 7800h. It checks parity, carry, overflow,
sign and zero, distinct DS, ES and SS decoys, BP addressing and BH
using the old BX. It prints `CS OR OK` and CRLF.

The [CS word comparison probe](../../tests/fixtures/test-cs-word-cmp.asm)
compares AX with the odd word at CS:015D via BX (`2E 3B 07` at 0113h)
and BP−4 (`2E 3B 46 FC` at 0127h). JZ takes the equal branch and falls
through on signed overflow. The probe checks the DS and SS decoys and
the original CS word before printing `CS WORD CMP OK` plus CRLF.

The [CS arithmetic probe](../../tests/fixtures/test-cs-arithmetic.asm) stores DL and compares AL through CS with DS pointing one paragraph lower. It adds two to FFFFh, compares with one and decrements to zero while preserving carry. It then adds and subtracts the same word through CS and checks the DS decoy, then writes through DS at BP and BP−2 before printing `CS MATH OK` plus CRLF.

The [CS store probe](../../tests/fixtures/test-cs-store.asm) uses `MOV DX,CS` then `MOV [CS:0109h],DX` at `0102h` to patch the immediate of the upcoming `MOV BX,imm16`. After checking BX, it writes `CS` through `[CS:BP]` to produce `CS OK` plus CRLF. The CPU tests distinguish CS from DS and SS, check that the next store uses the default again, and cover IP wrap, budget, truncation and faults without partial writes.

The [CS byte load fixture](../../tests/fixtures/test-cs-byte-load.asm)
executes `2E 8A 4D 03` at 010Ch. DI=014Ah selects CS:014Dh containing
76h. CX becomes 5A76h and carry stays set. The DS decoy is zero and BH
loads from the original BX plus three. CPU tests sweep all 256 ModR/M
bytes, each fetch boundary, operand faults, FFFFh and wrap to zero.

The [CS byte comparison fixture](../../tests/fixtures/test-cs-byte-cmp.asm)
uses `2E 38 35` at 010Ch with CS:0151h holding 80h and DH=1. The result
sets overflow and clears carry. The reverse comparison sets carry. The
fixture also checks BP-1 against DL and a distinct DS byte. CPU tests
cover all ModR/M bytes, short encodings, exact bounds and rollback.

The [IFSFUNC probe](../../tests/fixtures/test-ifs-check.asm) checks
0500h with carry and direction set, an unmapped ES:DI and saved FLAGS.
A guest handler replies FFh. Restoring the original pair brings back
zero AL with carry clear on input. Both DOS 4.00 CLI cases check this
with and without a catalog. COM tests sweep all 05xxh values in both
profiles at SP=1, adjacent groups, a different vector, an invalid target
with the default offset, and the final execution unit.

The [APPEND installation probe](../../tests/fixtures/test-append-query.asm)
checks both carry inputs, saved flags, the null AL reply, a guest handler
returning FFh and restoration of the original vector. It checks B707h with
zero BX before, during and after handler installation, including saved flags
and intact AX on the default path. C checks each single-bit nonzero BX for
B707h and all 256 AL
values under both profiles with SP=1, neighboring multiplex numbers, a
bad installed target and the final budget unit.

The [message query probe](../../tests/fixtures/test-msg-query.asm) checks
the five 4.00 read selectors, incoming carry in both states, zero and
unmapped ES:DI, a guest IRET override and restoration. The default CLI
stops at 010Bh. C checks all DL values in both profiles with SP=1 and an
exact final interrupt at budget exhaustion.

The [catalog media probe](../../tests/fixtures/test-media.asm) enters LOGS,
selects C: and requests another drive, then confirms C: and LOGS survive.
Default and explicit C: media queries return carry with AX=1 and preserve
a sentinel word. Another drive returns AX=15 with DS:DX unmapped. The C
suite sweeps all DL and BL values and checks unsupported calls separately.

The [drive probe](../../tests/fixtures/test-drive.asm) queries AH=19h at `0104h` and `010Dh`. The shared AH=47h call at `013Fh` checks default and explicit C: with nonzero DH and a guarded buffer at DS:0159. DL=2 at `0125h` must return error 15 without changing the buffer.

The [POPF probe](../../tests/fixtures/test-popf.asm) saves the carry returned
by Find First, checks error 18 and restores carry before branching. It repeats
the round trip across a switch query, checks SP and restores zero with clear
carry before printing `POPF OK` and CRLF.

The [empty search probe](../../tests/fixtures/test-search.asm) calls Find
First with `*.*` and the default DTA, then Find Next with an unmapped DTA.
It checks carry and error 18 twice, checks the selected pointer through AH=2Fh
and prints `SEARCH OK` plus CRLF. The service tests compare all mapped bytes
and check each call with both default and unmapped addresses.

The [DTA probe](../../tests/fixtures/test-dta.asm) runs as both COM and MZ.
It saves the startup PSP, changes DS and ES to 1234h and queries the default
with AX=2FFFh and carry set. It checks carry, AX, DS and ES:BX. It then sets
01FF:0091, an alias of 0200:0081, checks exact readback, selects FFFF:FFFF
and restores PSP:0080h before writing the length byte, tail and CR. The CLI compares the
exact bytes for empty input and the arguments `alpha beta`.

The [per-run version probe](../../tests/fixtures/test-version-run.asm) takes
an expected word from a two-byte test tail. Across 256 AL values it checks
AX, cleared BX and CX, preserved DX and set carry after AH=30h. The COM
suite runs a nested default guest during a 4.00 run and compares startup
bytes outside the two tail bytes across launches.

The [version probe](../../tests/fixtures/test-version.asm) saves CS in DX and at `CS:0145h` before INT 21h/AH=30h at `0109h`. It checks both version bytes and the saved segment, then repeats the query with AL=`FFh`, nonzero BX and CX and carry set. Only after checking AX=`1E03h`, BX=CX=0 and preserved carry does it print `DOS 3.30` plus CRLF via AH=09h and return via the PSP.

The [BIOS tick probe](../../tests/fixtures/test-bios-ticks.asm) executes `CD 1A` at `0110h` and `0137h`, first with CF and ZF set, then both clear. It checks AX=0 and CX:DX=`000C:0058` both times. Guest `MOV` instructions save DX at DS:018B and CX at DS:018F after the first query. The probe checks those odd words, their guards, BX and SP, prints `BIOS TICKS OK` plus CRLF and returns via the PSP.

The [allocation probe](../../tests/fixtures/allocate.asm) checks the initial FFFFh request, shrinks to 80h paragraphs, allocates two at 0280h and reads back the final byte through ES. It verifies PSP:0002 and prints `ALLOC OK` plus CRLF.

The [resize probe](../../tests/fixtures/test-resize.asm) saves the launch end and subtracts ES to get the program size. It calls INT 21h/AH=4Ah at `0112h` with that size, at `0126h` with `1000h`, at `0139h` with one paragraph too many and at `014Ah` to restore the original size. It checks carry immediately, AX/BX on failure, the unchanged launch word, SP and the zero return word before printing `RESIZE OK` plus CRLF and returning via the PSP.

The [startup probe](../../tests/fixtures/test-startup.asm) derives the launch count from PSP:0002 minus ES. It checks the `0924h` minimum calculation separately from the `1000h` request at `0138h` (same size at 72 KiB, shrink at 73, 256 and 640 KiB). It checks CF immediately, then uses the preserved BX and CL to compute SP=0. `CLI; MOV SS,SI; MOV SP,AX; STI` reloads the same SS with SI=DS. The first push replaces the zero return word at `0200:FFFE` with `A55Ah`.

With that marker live, `REP STOSB` fills `3568h`–`8235h` with `CCh` at `0199h` and clears it at `01B6h`. Independent `LODSB` loops check all `4CCEh` bytes after each pass. The probe checks CX=0, DI=`8236h`, guards at `3567h` and `8236h`, and the marker through SS:BP. After popping back to SP=0 it explicitly restores the zero word and entry SS:SP before returning via the PSP. These instruction offsets, carry checks and register choices belong to the probe, not the [historical trace](../research/freedos-find.md#turbo-c-before-and-after-main). Passing it does not establish FIND compatibility or budget fit.

The [startup time probe](../../tests/fixtures/test-startup-time.asm) keeps the entry SP=`FFFEh`. `PUSH CS` at `0113h` and a near call through DS:01CB (`FF 16 CB 01` at `0114h`) leave IP=`0118h` at SS:FFFA and CS at SS:FFFC. The callee checks both words and the zero entry word, sets DI and returns with `CB` at `0158h`. The caller checks DI and SP before executing `CD 1A` at `012Ah`.

After checking AX=0 and CX:DX=`000C:0058`, the probe stores DX at DS:01CF and CX at DS:01D1. It checks the bytes `58 00 0C 00` individually, the pointer and both pairs of guards. BP still addresses the consumed frame: ALUDE intercepts the interrupt without pushing a new one. The probe rechecks the frame, entry word, DI and SP, prints `STARTUP TIME OK` plus CRLF and returns via the PSP (`C3` at `01C8h`). These offsets and stack checks are local to the probe, not observations of FIND or a hardware BIOS.

The [startup arguments probe](../../tests/fixtures/test-startup-args.asm) calls through DS:01DD (`FF 16 DD 01` at `0111h`) without pushing CS. The hook checks IP=`0115h` at SS:FFFC and zero at SS:FFFE. After `C3` at `015Dh` the caller checks DI=1 and SP=`FFFEh` before reusing the return slot for the first argument.

`FF 36` at `011Eh` and `0122h` pushes `1234h` from DS:01E1 then `ABCDh` from DS:01E5. After `E8` at `0126h`, the worker checks four words starting at SS:FFF8: `0129h`, `ABCDh`, `1234h`, zero. Its `C3` at `018Dh` leaves SP=`FFFAh`. The caller checks DI=2, pops DX then AX and verifies both values, entry SP, the zero word, the pointer and both sources with their guards. It returns via the PSP at `01DBh`; data starts at `01DCh`. The offsets, two arguments, relative call and caller cleanup are probe choices, not a calling convention established by the [static trace](../research/freedos-find.md#turbo-c-before-and-after-main).

The [startup exit probe](../../tests/fixtures/test-startup-exit.asm) accepts PSP tail bytes `00 0D` or `02 20 31 0D` and keeps status 0 or 1 in CL. It queries vectors `00h`, `04h`, `05h` and `06h` with INT 21h/AH=35h at `0146h` and saves each result as offset then segment starting at DS:0263. It replaces `00h` with CS:0255 via AH=25h at `015Fh` and checks both words returned by AH=35h at `0164h`. The replacement points into the data section starting at `024Dh`, not to a handler.

`FF 0E 57 02` at `0183h` decrements the odd word at DS:0257 from zero to `FFFFh`. The probe checks CF and SF set and ZF clear before comparing the result. `FF 16` at `01A4h`, `01A8h` and `01ACh` calls the same local routine through three slots. It increments DX and returns with `C3` at `017Ah`. The caller checks DX=3, the pointers, guards and entry SP.

For each saved pair, `PUSH DS; LDS DX,[DI]; INT 21h; POP DS` at `01E9h`–`01EEh` restores the vector via AH=25h without reading through `F000h`. AH=35h at `0205h` then queries all four in the same run. The probe checks live and saved pairs against `F000:00nn`, the guards, SP and the zero word at SS:FFFE. AH=09h at `0242h` prints `STARTUP EXIT OK` plus CRLF and leaves AL=`24h`. `MOV AL,CL` restores the status for INT 21h/AH=4Ch at `0248h`. These offsets, calls and choice of CL belong to the probe, not the [static termination trace](../research/freedos-find.md#turbo-c-before-and-after-main). They do not establish FIND compatibility or budget fit.

The [startup environment probe](../../tests/fixtures/test-startup-env.asm) loads ES from PSP:002Ch at `010Eh` and starts at DI=0. The routine at `0171h` limits the entire read to 16 bytes because `01FF:0010` aliases PSP:0000. It checks CX before `REPNE SCASB` at `0178h`, tests ZF immediately and requires another byte before `ES:LODSB` at `0180h`. A nonzero byte starts another variable. After a double NUL it requires two bytes left and checks `01 00` at `018Eh` and `0194h`, leaving SI at the name.

The copy checks CX and the exclusive destination limit before each `ES:LODSB` at `01A5h` and `MOV [DI],AL` through DS at `01A8h`. It stops after writing the first NUL and requires DI to equal the limit. `C:\APP.COM` starts at offset 4 and leaves SI=15, CX=1. After restoring ES from DS, the same routine skips `X=1` and `Y=2` in the local record at `01B4h` (start of data). `DEMO` starts at byte 11 and its NUL leaves CX=0.

The probe compares all 20 bytes of the two guarded buffers against independent data, including both terminators over nonzero prefill. It checks SP and the zero return word before AH=09h at `0169h` and near `RET` at `016Bh`. The scan, copy and offsets are synthetic, not a reconstruction of the [historical startup code](../research/freedos-find.md#turbo-c-before-and-after-main).

The [startup tail probe](../../tests/fixtures/test-startup-tail.asm) clears CX, loads CL from PSP:0080h at `0116h` and rejects counts above 126 before saving the count in BX. `JCXZ` skips the copy for an empty tail. Otherwise `ES:LODSB` at `012Bh` must read a space, leaving at least one counted byte. The loop reads each remaining byte at `013Ah`, rejects values ≤ `20h` and stores it with `STOSB` at `0140h`, reserving one byte for NUL.

The only uncounted `ES:LODSB` (`014Ch`) requires SI=`0081h`+BX and must return CR. Only a nonempty argument gets a local NUL (`STOSB` at `015Eh`). For counts 0, 6 and 126 the probe checks SI=`0082h`, `0088h` and `0100h` respectively and DI=`01E3h`+BX. At the limit the last input byte is the CR at `00FFh`, not the entry opcode. The last output byte is the NUL at `0260h`.

The probe checks the `A5h` prefill before copying and every spare byte afterwards. It verifies zero or one user argument, compares the copy against `Amiga` or 125 ASCII zeros including the NUL (`LODSB; CMP [DI],AL` at `01BDh`–`01BEh`), then checks both guards and the entry stack. AH=09h at `01DFh` prints a separate message before near `RET` at `01E1h`. Data starts at `01E2h`. These offsets and checks are synthetic, not a reconstruction of the [historical parser](../research/freedos-find.md#tail-argv-and-shell-are-different-layers).

The [startup quotes probe](../../tests/fixtures/test-startup-quotes.asm) zero-extends PSP:0080h into CX (`0110h` loads CL) and rejects counts above 126 before computing BX=`0081h`+CX. `JCXZ` guards the leading space, first content byte and subsequent `ES:LODSB` reads at `0129h`, `0132h` and `013Dh`. Only a first `22h` (`0135h`) sets AH. A later `22h` (`0140h`) requires AH set and CX exhausted. Neither quote is stored.

The inner space must occur once between nonempty words. With AH clear, the probe replaces it with NUL and increments DL, the completed string count. With AH set, it keeps the space. `STOSB` at `0164h` requires DI below `01F4h`, reserving that byte for termination. With SI=BX, the only uncounted `ES:LODSB` at `0187h` must read CR. The final `STOSB` at `0195h` requires DI below `01F5h` and writes NUL before the last increment of DL.

Both paths require CX=0 and DI=`01F2h` (buffer+9). The plain path checks SI=`008Bh`, DL=2 and `Amiga\0OS\0`; the quoted path checks SI=`008Dh`, DL=1 and `Amiga OS\0`. `LODSB; CMP [DI],AL` at `01D1h`–`01D2h` compares all 14 bytes, including both guards and three unused `A5h` bytes, against independent expectations. After checking SP and the zero return word, the probe prints a separate message via AH=09h at `01E5h` and returns through the PSP at `01E7h`. Data starts at `01E8h`. The grammar and rejection cases are probe assertions, not a general parser or a reconstruction of [Turbo C](../research/freedos-find.md#tail-argv-and-shell-are-different-layers).

The [startup argv probe](../../tests/fixtures/test-startup-argv.asm) loads ES from PSP:002Ch at `0110h`. It bounds the double-NUL scan (`REPNE SCASB` at `0124h` and `ES:LODSB` at `012Ch`) and both count bytes (`01 00`) to one paragraph. The name copy checks CX > 1 and DI below `02B6h` before `ES:LODSB` at `0159h` and `MOV [DI],AL` through DS at `015Ch`. The first NUL leaves SI=15 and CX=1, excluding the pad.

After restoring ES from DS, the probe zero-extends the PSP count (`0185h`) and rejects values above 126 before computing the CR offset. It requires a leading space and a nonempty word without controls, spaces or double quotes. The loop reads at `01AAh` and stores at `01B3h`, reserving the eighth byte for a NUL. For `Amiga`, SI must reach `0087h` before the single CR read at `01BAh`. After `STOSB` at `01C7h`, SI=`0088h`, CX=0 and DI=`02BEh`.

Stores at `0173h`, `01D9h` and `01E6h` build the table at DS:02C2: `02A9h`, `02B8h`, zero. DX counts completed strings. The caller pushes BX then DX at `01EDh`–`01EEh` and clears both registers. `CALL` at `01F3h` leaves four words starting at `SS:FFF8`: return IP `01F6h`, count 2, table offset `02C2h` and the entry zero. The callee loads BX from `[BP+4]` at `024Eh`, checks it and the guarded table’s sentinel, then loads SI through `[BX]` and `[BX+2]` at `0269h` and `0286h`. It checks each offset before use. The loop at `0222h` compares 11 and 6 bytes respectively against independent strings including NULs. Both copies retain two spare `A5h` bytes and distinct guards.

The callee sets DX=1 and returns at `02A7h`. The caller checks SP=`FFFAh` and the marker, pops CX and BX at `0200h`–`0201h` and checks both arguments, SP=`FFFEh` and the zero word. AH=09h at `021Fh` prints the separate success line before `RET` at `0221h` reaches the PSP. Data starts at `02A8h`. These offsets, table layout and caller cleanup belong to the probe, not a Turbo C ABI established by the [static trace](../research/freedos-find.md#turbo-c-before-and-after-main).

The [startup environment copy probe](../../tests/fixtures/test-startup-env-copy.asm) loads ES from PSP:002Ch at `010Eh` and checks `01FFh` before reading. `measure` saves the source offset in BX and starts with CX=16. `JCXZ` guards `REPNE SCASB` at `01DFh` and the lookahead `ES:LODSB` at `01E7h`. The scan tests ZF immediately. A double NUL gives CX=DI−BX (`01F0h`–`01F2h`), including both zeros. Exhaustion gives CX=0. After ES is restored from DS, a local record ending in a lone NUL leaves DI=`022Ch`, without consuming the zero there.

The near call at `01F9h` passes CX and a DS:BX buffer descriptor. `CMP [BX],CX; JB` at `0212h`–`0214h` skips both the capacity debit and `LEA DI,[BX+3]` on shortage. `RET` at `021Bh` leaves SP=`FFFCh`. DI=0 skips the copy, preserving SI and CX for a retry with a fresh descriptor. On success `ES:LODSB; MOV [DI],AL; INC DI; LOOP` at `0205h`–`020Ah` writes through DS at the returned offset. The live list uses 2 bytes at `0257h` (SI=2, DI=`0259h`); the sample uses 9 at `026Ch` (SI=`0246h`, DI=`0275h`). Both leave CX=0 before the count and path.

The comparison loop at `01CAh` checks the 16 live bytes, then in a separate call the 16 sample bytes and all four descriptors and buffers. The two refusals retain capacities 1 and 8 and all `A5h` bytes. Both fits leave zero capacity and one spare `A5h` byte. After checking SP=`FFFEh` and the zero word, AH=09h at `01C7h` prints a separate line and `RET` at `01C9h` reaches the PSP. Data begins at `021Ch`. The [static trace](../research/freedos-find.md#turbo-c-before-and-after-main) identifies a near allocator, not these requests, layout or failure convention.

The [startup allocator probe](../../tests/fixtures/test-startup-alloc.asm) calls `reserve` at `01E3h` six times. It clears DX, loads the odd cursor word at DS:`01FDh` and executes `ADD AX,CX; ADC DX,0` (`01E8h`, `01EAh`). `TEST DX,DX; JNZ` rejects wrap even though `ADC` clears CF. `CMP BX,AX; JB` at `01F1h`–`01F3h` rejects unsigned ends above `0209h`. On fit, `87 06 FD 01` at `01F5h` installs the end and returns the old offset in AX with CF clear. `STC; RET` at `01FAh`–`01FBh` leaves a refused sum in DX:AX. Each caller tests CF immediately. The [static trace](../research/freedos-find.md#turbo-c-before-and-after-main) does not establish this sequence, layout or return convention.

The 2-byte fit returns `0201h` for the `AB` store at `0127h`. Requests `FFFFh`, `8000h` and 7 leave `0001:0202`, `0000:8203` and `0000:020A` respectively. The 6-byte exact fit returns `0203h` for the `C` through `H` loop at `0194h`; a final request for 1 leaves `0000:020A`. Both writes use DI from the checked AX. After each request, `check` at `01C9h` verifies SP=`FFFCh` and the entry zero word, then compares all 14 bytes starting at `01FCh` (first data byte): cursor, pool and four guards. The caller checks SP=`FFFEh` and the zero word before AH=09h at `01C6h` and `RET` to the PSP at `01C8h`.

The [startup version probe](../../tests/fixtures/test-startup-version.asm) calls `01B6h` from `0117h`, `0148h` and `015Ah` with synthetic AX=`1E02h`, the live DOS reply and synthetic AX=`1E04h` respectively. After INT 21h/AH=30h at `0134h`, it checks AX=`1E03h`, BX=CX=0 and DX=`0200h` without replacing AL. `CMP AL,3; JB` at `01B8h`–`01BAh` sends major 2 straight to `RET` at `01FDh`, leaving DX=0 and both indices untouched. The [static trace](../research/freedos-find.md#turbo-c-before-and-after-main) does not establish this skip convention.

Only the copy path loads ES from PSP:002Ch (`01BCh`). After checking `01FFh`, four `ES:LODSB` instructions verify `00 00 01 00`. The loop requires CX > 1 and DX < 11 before reading ES:SI at `01EEh` and writing DS:DI at `01F1h`. The NUL leaves SI=15, CX=1, DX=11 and DI=`0218h` or `0226h`. `MOV ES,AX` restores ES from DS at `01FBh`.

The comparison loop at `019Bh` checks the first 14 bytes immediately after the skip, then all 42 bytes after both copies, including six guards and three spare bytes. Data starts at `01FEh`. The checks at `01A3h` verify ES, SP=`FFFCh` and the entry zero word through SS:BP. The caller checks SP=`FFFEh` and the zero word before AH=09h at `017Ch` and `RET` to the PSP at `017Eh`. Failures use AX=`4C02h` at `017Fh` and INT 21h at `0182h` without printing.

The [startup name boundary probe](../../tests/fixtures/test-startup-name-boundary.asm) calls `018Eh` from `0114h` and `0138h`. DS and ES stay on the COM segment. Two `LODSW` instructions check the empty list and count of one, including at the odd second record. With AL=0 and CX=12, `REPNE SCASB` at `01A2h` scans offsets 4–15. Both scans leave CX=0, so `JNE` at `01A4h` tests the last comparison before any count check or copy.

- `01E0h`–`01EFh`: the final `X` clears ZF. The routine returns DX=0, SI=`01E4h`, DI=`01F0h` without reading the NUL there or writing the destination.
- `01F1h`–`0200h`: the final NUL sets ZF. The routine checks CX=0, saves DI=`0201h` in AX and computes DX=DI−SI. The 13-byte destination limit would allow even the first record’s name plus its outside NUL. `MOV CX,DX; REP MOVSB` at `01B8h`–`01BAh` copies 12 bytes, leaving SI=`0201h`, DI=`01DDh`, CX=0. The `5Ah` at `0201h` stays outside the copy.

Data begins at `01C0h`. The checker at `0174h` verifies SP=`FFFCh` and the zero word through SS:BP. Its loop at `0185h` compares 16 bytes after refusal, then 66 after success: both guarded buffers, both records and their outside bytes. After checking SP=`FFFEh` and the zero word, the caller prints via AH=09h at `016Ch` and returns to the PSP at `016Eh`. Failures exit silently via AX=`4C02h` at `016Fh` and INT 21h at `0172h`. These are probe offsets and a synthetic policy, not a parser recovered from the [static trace](../research/freedos-find.md#turbo-c-before-and-after-main).

The [quoted argv probe](../../tests/fixtures/test-startup-quoted-argv.asm) loads ES from PSP:002Ch at `0113h`, checks `01FFh` and reads `00 00 01 00`. The name loop requires SI < 15 and DI below `034Fh` before `ES:LODSB; MOV [DI],AL` at `0149h`–`014Bh`. It copies `C:\APP.COM` through NUL without reading the pad. `MOV ES,AX` at `0160h` restores ES from DS.

The probe zero-extends PSP:0080h into CX and checks the 126-byte limit before computing BP=`0081h`+CX. It requires the leading space, tests for `22h` at `01BFh` and saves the mode separately from DX (completed strings). `JCXZ` at `0180h` guards each `ES:LODSB` at `0182h` in the word parser. The plain path appends NUL and records the next start (`01DFh`, `01E3h`); the quoted path appends the space (`01E8h`) and requires a closing quote at `01F2h`. With CX=0 and SI=BP, the only uncounted read at `0205h` consumes CR, leaving SI=`008Bh` or `008Dh`. All argument stores, including the final NUL requested at `021Fh`, use `STOSB` at `017Bh` with DI below `035Bh`.

`MOV [BX],DI` at `016Fh` records each start in the table at `035Eh`, reserving `0364h` for the last possible sentinel. `MOV [BX],CX` at `022Fh` writes zero. The plain table contains `0344h, 0352h, 0358h, 0000h`; the quoted table contains `0344h, 0352h, 0000h, A5A5h`. The caller pushes BX and DX at `0239h`–`023Ah`, clears both and calls `0281h` at `023Fh`. The callee checks SP=`FFF8h`, return IP `0242h` and the entry zero. It loads argc and the table from `[BP+2]` and `[BP+4]` at `0295h` and `0298h`, checking the count against the saved mode and the pointer before use.

The callee loads SI at `02D3h`, `02F5h` and (plain only) `0314h`. Each offset must match its local start before the loop at `0275h` compares 11, 6 and 3 bytes or 11 and 9 bytes, including NULs. It checks all guards, spares and the table terminator. After `RET` at `033Fh`, the caller checks SP=`FFFAh` and AX=`1234h`, pops both arguments at `024Ch`–`024Dh` and checks their values, SP=`FFFEh` and the original zero. AH=09h at `0272h` prints once before `RET` at `0274h` reaches the PSP. Failures use AX=`4C02h` at `0164h` and INT 21h at `0167h`. Data begins at `0343h`. The [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers) motivates literal quote grouping, not this grammar, table layout or calling convention.

The [startup separators probe](../../tests/fixtures/test-startup-separators.asm) calls `0176h` at `0114h` and `012Fh`. Data begins at `0246h`: local records at `0246h` and `0252h` have count 9, `20h` or `09h` at +7, CR at +10 and outside guards `5Ah` and `6Bh` at +11. The parser zero-extends the count and requires 9 before computing the CR address. After the leading space, `JCXZ` at `0194h` bounds each payload load. `CMP AL,09h` at `0198h` and `CMP AL,20h` at `019Ch` both lead on equality to `01AFh`. The guarded `STOSB` at `0174h` writes the letters and both NULs. With CX exhausted and SI equal to BP, `LODSB` at `01D1h` consumes the CR. The caller requires SI/DI=`0251h`/`0268h` or `025Dh`/`027Dh`.

The probe stores near offsets at `0191h` and `01BEh`, then a zero word and completed string count at `01DDh` and `01E0h`. The checker loads each offset at `0223h` and `0238h`, requiring the buffer base (`025Fh` or `0274h`) and base+6 before comparing six and three bytes through the NULs. It checks both guarded results, the first twice. After comparing both input records and checking the entry stack, INT 21h/AH=09h at `0168h` prints once and `RET` at `016Ah` reaches the PSP. Failures use AX=`4C02h` at `016Bh`. The [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers) motivates the two separators, not the probe’s table layout or rejection rules.

The [quoted tab probe](../../tests/fixtures/test-startup-quoted-tab.asm) calls `0197h` at `0117h` and `0132h` with DX=9 and 11 respectively. Data starts at `029Bh`. The local records at `029Bh` and `02A7h` each start with a count and space. Tabs are at `02A2h` and `02AFh`; only the second record has quotes (`02A9h`, `02B2h`). The parser checks the zero-extended count against DX at `019Bh` before calculating the CR address. Only a match for `22h` at `01B8h` sets quoted mode. `JCXZ` at `0176h` bounds the fragment load at `0178h`. The tab test at `017Ah` precedes rejection of other controls. After the required tab test at `01C7h`, the plain path appends NUL at `01D1h` and records DI at `01D7h`; the quoted path appends the original tab at `01DCh` and requires a closing quote at `01E6h`. All appends use the bounded `STOSB` at `0171h`.

With CX=0 and SI=BP, `LODSB` at `01F9h` consumes one CR. The caller requires SI/DI=`02A6h`/`02BFh` or `02B4h`/`02D4h`, pointing at the outside input guard and output spare. The probe counts each completed string after its NUL. The tables must contain `02B6h, 02BCh, 0000h` and `02CBh, 0000h, A5A5h`. The checker validates each start before comparing six and three bytes or nine bytes at `0292h`. It checks the plain result twice, compares both records including guards, and verifies the entry stack before INT 21h/AH=09h at `0165h` and `RET` at `0167h`. Failure uses AX=`4C02h` at `0168h`. Retaining `09h` inside quotes is an inference from the [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers), not a DOS capture or a recovered Turbo C grammar or ABI.

The [quote transition probe](../../tests/fixtures/test-startup-quote-transition.asm) calls `01C0h` once at `010Eh`. Data begins at `026Ch` with count 15, a leading space, `"Amiga\tOS"\tDOS`, CR and guard `5Ah`. The zero-extended count must equal 15 at `01C6h` before adding it to the payload address. The opening `22h` test at `01DCh` gates setting AH=1. `JCXZ` at `01EDh` bounds the loop’s `LODSB`. Both tabs (`0274h`, `0278h`) reach `CMP AL,09h` at `01F1h` and `TEST AH,AH` at `0221h`. The quoted path appends AL unchanged at `022Fh`. The closing quote clears AH at `021Dh` with four counted bytes left and no store. The next tab triggers the NUL append at `023Ch` and the second DI store at `0240h`.

With quotes closed, CX=0 and SI=BP=`027Ch`, `LODSB` at `0259h` consumes CR. The final NUL call at `0260h` uses the same bounded `STOSB` at `01BEh` as all other appends. The caller requires SI=`027Dh`, DI=`028Ch`, CX=0 and DX=2. The table at `028Fh` must contain `027Fh, 0288h, 0000h, A5A5h`. The loads at `0127h` and `013Ch` each precede a base check and a comparison through NUL (nine and four bytes). After checking guards, spare storage, all 18 input bytes and the entry stack, INT 21h/AH=09h at `01AFh` prints once and `RET` at `01B1h` reaches the PSP. Failure uses AX=`4C02h` at `0183h`. Resuming splitting after the quote is an inference from the [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers), not a DOS capture or a recovered grammar or ABI.

The [single-word probe](../../tests/fixtures/test-startup-single-word.asm) calls `0179h` at `010Eh` in both launches. It zero-extends PSP:0080h into CX and checks the 126-byte limit before computing BX=`0081h`+CX. `JCXZ` guards the leading space, the opening quote test at `019Dh` and the shared `ES:LODSB` at `01AAh`. Only an opening `22h` advances SI past the lookahead and sets both AH (inside quotes) and DH (observed form). The first plain letter stays in place. `STOSB` at `01BFh` copies up to five live bytes, reserving room for NUL. A closing quote requires AH set and clears it at `01C6h`. With CX=0, AH=0, a nonempty word and SI=BX, `ES:LODSB` at `01DBh` consumes CR. The bounded NUL store at `01E9h` precedes `INC DL`.

The caller requires CX=0, DI=`01F4h`, DL=1 and SI=`0088h` (plain) or `008Ah` (quoted). Calls at `014Dh` and `0159h` compare the original eight or ten PSP bytes through CR and the same guarded `Amiga\0` including two spare `A5h` bytes. After checking SP and the zero return word, INT 21h/AH=09h at `0168h` prints the form-specific message and `RET` at `016Ah` reaches the PSP. Failure uses AX=`4C02h` at `016Bh`. Data starts at `01EDh`. The [two spellings](../research/freedos-find.md#tail-argv-and-shell-are-different-layers) test a static inference, not a DOS capture or a recovered parser or ABI.

The [quoted limit probe](../../tests/fixtures/test-startup-quoted-limit.asm) checks all four entry segments and the stack, then zero-extends PSP:0080h into CX. It requires 126 at `012Dh` before computing BX=`0081h`+CX and checking `00FFh`. `JCXZ` guards the space, opening quote and loop loads at `0141h`, `014Ah` and `016Bh`. AH holds the opening `22h` for `CMP AL,AH` at `016Eh`. Only `30h` reaches `STOSB` at `017Ch`, with DI below the reserved NUL slot `0252h`. A match clears AH at `017Fh`. The parser requires AH=CX=0 and SI=BX, so only a quote at `00FEh` can precede the uncounted `ES:LODSB` at `018Dh`. It checks CR, SI=`0100h` and CX=0 before storing NUL at `01A5h` and counting the completed string.

With DX=1 and DI=`0253h`, the calls at `01B8h` and `01C1h` each compare 128 bytes: the guarded result including two spare bytes, then PSP:`0080h`–`00FFh` through CR. Neither comparison includes the entry opcode. After rechecking SP and the zero return word, INT 21h/AH=09h at `01D3h` prints once and `RET` at `01D5h` reaches the PSP. Data starts at `01D6h`. Failure uses AX=`4C02h` at `0151h`. The [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers) motivates the counted read and quote grouping. The exact boundary is ALUDE’s, not a DOS capture or evidence of Turbo C behaviour at that limit.

The [quoted second word probe](../../tests/fixtures/test-startup-quoted-second.asm) checks the entry segments and stack, zero-extends PSP:0080h into CX and requires 13 at `012Dh` before computing BX=`008Eh`. All counted reads use `JCXZ; ES:LODSB; DEC CX` at `015Ah`–`015Eh`. After the leading space, both spaces reach `CMP AL,20h` at `0171h` and `TEST AH,AH` at `0188h`. With AH clear the probe stores NUL at `018Eh`, increments DL and records the new DI at `0191h`. Only an opening `22h` at the start of the second word sets AH. The quoted space reaches `STOSB` unchanged at `01A8h`. The bounds reserve two NULs for plain data and one for quoted data.

The closing quote clears AH at `01B1h` and must exhaust CX. With SI=BX, `ES:LODSB` at `01C4h` consumes CR. The probe requires SI=`008Fh` and CX=0 before the final NUL at `01DCh`. It checks DL=2 and DI=`027Ch`, validates each recorded start (`0271h`, `0277h`) before use and compares six and five bytes through the NULs. It checks guards, spares, all 15 original PSP bytes through CR and the entry stack before INT 21h/AH=09h at `026Dh` and `RET` at `026Fh`. Data starts at `0270h`. Failure uses AX=`4C02h` at `0155h`. The [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers) motivates the counted read and quote handling, not this synthetic input or acceptance policy. This is not a DOS capture or a recovered grammar or ABI.

The [quoted middle argument probe](../../tests/fixtures/test-startup-quoted-middle.asm) checks all four entry segments and the stack. It requires the zero-extended PSP count to equal 17 at `012Dh` before computing BP=`0092h`. Every counted load uses `JCXZ; ES:LODSB; DEC CX` at `015Bh`–`015Fh`. After the leading space, all spaces reach `CMP AL,20h` at `017Bh` and `TEST AH,AH` at `0190h`. The first split calls `0161h` at `01A2h`. The opening quote test at `01AFh` gates setting AH. Inside quotes the live space reaches the same bounded `STOSB` at `018Dh` as the letters and digit. BX reserves each word’s NUL slot.

The closing quote at PSP:008Dh leaves CX=4. Clearing AH at `01C9h` leaves DI, DL and the table alone. Only the next outside space reaches the second split call at `01DFh`, with CX=3, DL=1 and the third slot still `A5A5h`. Each split writes NUL at `0172h`, increments DL and returns before the caller records the next DI. After `DOS` exhausts CX with SI=BP, `ES:LODSB` at `01FFh` consumes CR. SI must be `0093h` and CX zero before the final NUL call at `020Fh`.

The probe requires DL=3 and DI=`02C2h`, then validates each start (`02B3h`, `02B9h`, `02BEh`) before comparing six, five and four bytes through the NULs. It checks guards, spares, all 19 original PSP bytes through CR and the entry stack before INT 21h/AH=09h at `02AFh` and `RET` at `02B1h`. Data starts at `02B2h`. Failure uses AX=`4C02h` at `0156h`. The [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers) motivates the quote transitions, not this synthetic input or layout. This is not a DOS capture or a recovered grammar or ABI.

The [quoted pair probe](../../tests/fixtures/test-startup-quoted-pair.asm) checks the entry segments and stack and requires the zero-extended PSP count to equal 19 at `012Dh` before computing BP=`0094h`. All counted reads use `JCXZ; ES:LODSB; DEC CX` at `0158h`–`015Ch`. Both opening quotes pass the `22h` test at `0172h`, set AH and reset DH at `0178h`. BX tracks the start of each nonempty fragment. After the leading space, `CMP AL,20h` at `017Fh` and `TEST AH,AH` at `01A5h` distinguish the two quoted spaces from the outside separator. Both internal spaces reach the bounded data store at `01A2h` unchanged.

Both closes clear AH at `01C1h` without completing a string. The first leaves CX=8. Only the outside space with CX=7, DL=0 and the second offset still `A5A5h` reaches the split call at `01E5h`. The routine checks that the NUL slot is untouched, writes NUL at `016Bh` and increments DL. The probe records DI at `01E8h` and returns to `016Fh` for the second opening quote at PSP:008Dh. The final close requires DL=1, CX=0 and SI=BP. `ES:LODSB` at `0202h` consumes one CR. SI must be `0095h` and CX zero before the second termination call at `0212h`.

With DL=2 and DI=`02B2h`, the probe loads and validates each start (`02A3h`, `02ACh`) separately at `0220h` and `0235h` before comparing nine and six bytes through the NULs. It checks guards, spares, all 21 PSP bytes from count through CR and the entry stack before INT 21h/AH=09h at `029Fh` and `RET` at `02A1h`. Data starts at `02A2h`. Failure uses AX=`4C02h` at `0153h`. Re-entering quote mode tests an inference from the [static trace](../research/freedos-find.md#tail-argv-and-shell-are-different-layers), not a DOS capture or a recovered grammar or ABI.

The [environment probe](../../tests/fixtures/test-environment.asm) reads PSP:002Ch into DX, executes `MOV DS,DX` (`8E DA`), checks the empty list and terminator, and writes ten bytes from DS:0004 via AH=40h. It checks the string count after the call, restores DS and prints a local CRLF via AH=09h. CPU tests cover all 256 `8E` ModR/M bytes (24 register and 72 memory forms supported, 160 rejected), odd memory sources and a `MOVSB` through newly loaded segments that patches the next opcode via an alias.

The [MOV SS probe](../../tests/fixtures/test-mov-ss.asm) switches to SS=`01FFh` with `8E D2` at `0112h`, sets SP=0 and pushes `A55Ah`. It checks CF and ZF, verifies the marker through DS:`FFEEh` and the untouched return word at DS:`FFFEh`, then pops back to SP=0. `8E 16 63 01` at `013Fh` restores SS from DS:`0163h`. After restoring SP it prints `MOV SS OK` plus CRLF and returns via the PSP. These are synthetic offsets, not FIND sites or hardware captures.

The [SS immediate store probe](../../tests/fixtures/test-ss-store-imm.asm)
executes `36 C7 06 76 74 01 00` at 0109h, changing SS:7476h from 2 to 1.
It checks carry, verifies the word through BX and checks DS and ES decoys.
Overlapping odd BP and BX-based stores leave DCCDh at SS:7475h.
Success prints `SS STORE IMM OK` plus CRLF.

The [immediate word store probe](../../tests/fixtures/test-mov-imm-mem.asm) writes `B45Ah` to DS:016B (`C7 06 6B 01 5A B4` at `0103h`). With DS one paragraph below SS, `C7 46 FE E7 39` at `0119h` writes `39E7h` to SS:017B via `[BP-2]`. Using DS would overwrite the first word. The probe checks CF and ZF after each store, then checks individual bytes and guards after restoring DS.

The [direct AX probe](../../tests/fixtures/test-moffs.asm) places `A3` at `0115h` as in the [static startup trace](../research/freedos-find.md#turbo-c-before-and-after-main). It saves the DOS version at `01FF:0311`, reads the environment string count with `A1`, restores DS and reloads the version from `0200:0301`. CPU tests also check a store that patches the next offset across IP wrap, truncated encodings and data faults without partial writes.

The [DS stack probe](../../tests/fixtures/test-ds-stack.asm) saves DS, loads DS directly from PSP:002Ch and checks the environment string count and `C:` prefix. After `POP DS` it checks DS and SP against their entry values, prints `DS STACK OK` plus CRLF and returns via the PSP. CPU tests also exercise an independent pop from an odd SS word, a subsequent fault through the new DS, SP and IP wrap, and incomplete stack words.

The [memory POP probe](../../tests/fixtures/test-pop-mem.asm) pops `1234h` into DS:016D (`8F 06 6D 01` at `0109h`) and tests CF and ZF before comparing SP or data. With DS loaded from PSP:002Ch, `8F 46 00` at `012Ah` pops `ABCDh` into SS:017D. Using DS instead would overwrite the first word. The probe restores DS, checks SP, both words and their guards, then jumps through `FF 2E A1 01` at `016Fh` to the alias `0201:0165`. It verifies CF, CS and SP, prints `POP MEM OK` plus CRLF and returns via the PSP.

The [indirect jump probe](../../tests/fixtures/test-jmp-indirect.asm) jumps through AX (`FF E0` at `0108h`) and checks CF, ZF, SP and AX. After a memory POP, `FF 26 91 01` at `0121h` takes the offset `0127h` from DS:0191. With DS one paragraph below SS, `FF 66 00` at `0134h` jumps through SS:01A4 to `013Ch`. DS:01A4 would lead to failure. After restoring DS and checking SP, both words and their guards, `FF 2E A7 01` at `016Fh` jumps via DS:01A7 to `0201:0165`. The probe checks CF, CS and SP, jumps back via `EA` to `0200:0187`, prints `JMP INDIRECT OK` plus CRLF and returns via the PSP.

The [indirect call probe](../../tests/fixtures/test-call-indirect.asm) calls through AX (`FF D0` at `0108h`), DS:01A3 (`FF 16 A3 01` at `0113h`) and SS:01B6 (`FF 56 00` at `0129h`). The first callee tests CF and ZF before comparing AX. For the last call DS:BP points to a failure offset. The callees check the return words `010Ah`, `0117h` and `012Ch` respectively before returning with distinct markers. The caller checks the markers, SP and guarded slots, prints `CALL INDIRECT OK` plus CRLF and returns via the PSP.

The [PUSH CS probe](../../tests/fixtures/test-push-cs.asm) loads DS from PSP:002Ch, then executes `0E` at `0110h` and `FF D0` at `0111h`. The callee checks CF and ZF before comparing SS:[BP] with the return IP `0113h` and SS:[BP+2] with CS saved in DX. Near `RET` leaves the saved CS for `POP AX`. The caller checks AX, the callee marker and SP, restores DS, prints `PUSH CS OK` plus CRLF and returns via the PSP.

The [nested interrupt probe](../../tests/fixtures/test-guest-int.asm)
installs vectors 60h and 61h, checks the saved return IP and cleared IF,
then uses two IRETs to restore SP, IF and carry before printing `GUEST INT OK`.

The [IRET probe](../../tests/fixtures/test-iret.asm) pushes FLAGS, CS and
a resume address, clears carry and direction, then returns through the
frame. It checks both restored flags and SP before printing `IRET OK`.

The [RETF probe](../../tests/fixtures/test-retf.asm) changes DS, then executes `PUSH CS` at `010Fh` and `CALL AX` at `0110h`. The callee checks the return IP `0112h` and saved CS through SS:BP, sets a marker, ZF and CF, then executes `CB` at `015Bh`. The caller tests both flags before comparing the marker and entry SP. It restores DS and reaches `0201:0151` twice, first by `9A` at `0121h` and then by `FF 1E 71 01` at `0132h` through DS:0171. Both return with `CB` at linear alias `0200:016B` and preserve entry SP. It prints `RETF OK` plus CRLF and returns via the PSP with near `RET`.

The [word push probe](../../tests/fixtures/test-push-rm.asm) pushes `1234h` from DS:0163 (`FF 36 63 01` at `0107h`), then changes DS and pushes `ABCDh` from SS:0173 (`FF 76 00` at `0112h`). DS:BP would read the first word again. After `POP DX; POP AX` it restores DS, checks CF, ZF, both values, SP and the guarded sources, prints `PUSH RM OK` plus CRLF and returns via the PSP.

The [memory DEC probe](../../tests/fixtures/test-dec-mem.asm) decrements DS:0165 from 1 to 0 (`FF 0E 65 01` at `0105h`) with carry set. With DS one paragraph below SS and carry clear, `FF 4E 00` at `0116h` decrements SS:0179 from 0 to `FFFFh`. DS:BP would instead select the `1234h` decoy at the original DS:0169. The probe checks carry and zero after each decrement and sign after the second, restores DS, verifies both guarded words, the decoy and SP, prints `DEC MEM OK` plus CRLF and returns via the PSP.

The [vector probe](../../tests/fixtures/test-vectors.asm) saves DS and loads the environment segment, then queries all 256 vectors. It checks carry, AX, DS and both words of ES:BX before restoring DS, writing `VECTORS OK` plus CRLF and returning via the PSP. A `MOVSB` to the default address still faults.

The [set-vector probe](../../tests/fixtures/test-set-vectors.asm) saves vectors `00h` and `01h`, sets `00h` to CS:`0236h`, changes DS and DX, then checks both pairs. It restores `00h` from the saved words, queries again, pops DS and prints `SET VECTORS OK` plus CRLF before returning via the PSP. Separate CLI cases verify that setting `21h` does not redirect DOS, setting or querying `06h` does not enable `INT 06h`, and AH=26h is still rejected after set/get.

The [SS far pointer probe](../../tests/fixtures/test-ss-les.asm) places distinct pointers in DS, SS and ES. `36 C4 7F 08` at `010Fh` reads SS:0193h through BX+8 and loads ES:DI with 0DE0:45BC. At `012Bh` the second LES uses the old BP minus two. With the ES decoy restored, `36 C5 77 04` at `0148h` loads SI and DS from SS:01B7h. The bare `8B 04` at `014Eh` reads 5A43h through the new DS:SI. `36 C5 6E FE` at `016Bh` replaces BP using the original BP. Both BX forms preserve carry. Success prints `SS LES LDS OK` plus CRLF.

The [LES probe](../../tests/fixtures/test-les.asm) fills the segment word of an odd pointer from PSP:002Ch. `C4 3E 3F 01` at `0108h` loads DI and ES from DS:013Fh. After checking both words, `MOVSB` writes `!` at `01FF:0154`, an alias of `0200:0144` in the image. The probe checks the marker and both guards before printing `LES OK` plus CRLF and returning via the PSP.

The [LDS probe](../../tests/fixtures/test-lds.asm) saves vector `06h` at DS:0169h, replaces it and verifies the change. `C5 16 69 01` at `012Eh` loads the saved offset and segment into DX and DS. AH=25h restores the unmapped pair without reading through it. After `POP DS`, the probe checks SP, DS and both words returned by AH=35h before printing `LDS OK` plus CRLF and returning via the PSP.

`tests/cpu.c` uses a one-unit budget to replay [selected 8088 captures](../research/engines.md#test-only-data-singlesteptests8088) at `0100h`. It checks general registers, instruction length, flags (except undefined AF on `TEST`) and the word stored by `PUSH SP` (`54` only, not `FF F4`). The DEC captures cover `48` and `FE /1`, not `FF /1`. These replays use a base-zero map, not the captured segment layout. Separate tests use distinct CS, DS, ES and SS values to check segment selection, truncated accesses and fault ordering. Neither suite validates prefetch, bus timing or every supported opcode.


### Interactive editor operands

The [direct moves](runtime.md#code-segment-data-moves) and
[arithmetic additions](runtime.md#further-integer-and-document-operations)
have original coverage in [word_math](../../tests/dos/word_math.asm) and
the split-segment CPU tests. This extends the supported CS memory subset.
No general segment prefix decoder or signed byte multiplication is implied.
