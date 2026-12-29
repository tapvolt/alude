# Phase 2H — guest addresses and DOS blocks

**Steps 1–5 complete.** [Decision 0008](../decisions/0008-guest-memory.md) separates two questions: *is this byte mapped?* and *who owns these paragraphs?* Instruction fetch uses the map. DOS data operands can also query [unavailable display geometry](#unavailable-display-geometry).

[Today](runtime.md) `src/main.c` uses [GuestMemory](../../include/guest_memory.h) to borrow the image destination for `host_read`. It passes the same map to `com_run` for [startup](../../src/dos/com.c), [execution](../../src/cpu/interpreter.c), [DOS input](../../src/dos/input.c) and [DOS output](../../src/dos/output.c). Only DOS uses the separate [block table](../../include/dos_blocks.h). The [historical startup analysis](../research/freedos-find.md#turbo-c-before-and-after-main) suggests why a program might inspect its block end, request the same size and use another segment. It is not execution evidence.

## One translation for every access

The caller owns the backing allocation and its actual byte capacity until the run ends. It lends the memory module a non-null byte array and describes **one contiguous mapped guest span** `[base, base + length)` in linear bytes. The map stays fixed through interrupts. Backing index zero corresponds to `base`, not necessarily guest address zero. No padding, implicit low memory or independent arrays per segment. Reject layouts with internal holes; never bridge a gap with a larger length. Initialise all mapped bytes before execution, including any future free space.

CPU and DOS supply a **logical address** (segment and offset, both unsigned 16-bit values) and a byte count. Wrap effective offsets and relative targets to 16 bits before translation; wrap index updates between accesses. The memory module alone computes the **guest linear address** and **backing index**. Use at least 32-bit unsigned arithmetic for addresses, and `size_t` for capacities and counts without narrowing them. Stop at the first failed check:

```text
map:    require bytes != NULL, 0 < length <= capacity
        require base < 0x100000 and length <= 0x100000 - base
access: if n == 0: succeed with an empty span, no pointer or address lookup
        require n <= 0x10000UL - offset
        linear = (uint32_t)segment * 16UL + offset
        require linear < 0x100000 and n <= 0x100000 - linear
        require linear >= base
        index = linear - base
        require index < length and n <= length - index
        only now use bytes + index for n bytes
```

An empty span on a valid map touches no bytes, so it needs no valid starting address. No A20 emulation or masking to 20 bits: a high address must not alias low RAM. A word or buffer never wraps its offset, even with contiguous RAM beyond it. Thus `0200:FFFF` and `11FF:000F` name the same byte but only the latter can start a word when byte `12000h` is also mapped. A failed check changes neither memory nor a read result.

For the [minimum 72 KiB layout](conventional-ram.md#from-a-successful-allocation-to-a-dos-program) with `base=01FF0h`, `length=capacity=10010h` (addresses below in hex):

| Logical | Linear | Result |
|---|---|---|
| `01FE:000F` | `01FEF` | last byte below the mapping, unmapped |
| `01FF:0000` | `01FF0` | index `0000`, first environment byte |
| `0200:0000` and `01FF:0010` | `02000` | index `0010`, PSP stub |
| `0200:0100` and `0210:0000` | `02100` | index `0110`; a write through either is immediately visible through both, including fetch |
| `0200:FFFF` | `11FFF` | index `1000F` for one byte; a word fails the offset check |
| `1200:0000` | `12000` | first byte above the mapping, not index zero |
| `FFFF:FFFF` | `10FFEF` | outside 20 bits; never redirected to `0FFEF` |

### Memory interface

[The module](../../src/guest_memory.c) uses one private range check for `guest_read8/16`, `guest_write8/16`, the one-byte target check `guest_mapped` and both span borrows. Words use two explicit little-endian byte operations after checking **both** bytes; odd addresses work. `guest_valid` checks the map itself, both on CPU entry and as the first part of every range check. It does not look up a guest address. The CPU selects the segment and classifies failures; it receives values or success indicators, never pointers into guest storage.

The loader/PSP builder and DOS input borrow exact mutable spans; DOS output borrows exact read-only spans. All use the same check. A setup or I/O borrow lasts only for the synchronous fill, copy or host call. Never retain it across guest execution or free. Host adapters receive just the checked pointer and length, never a guest address. The CLI clears its owned host storage before mapping. Once mapped, access guest bytes only through checked operations or within a borrowed span, never from the allocation base. Guest values are never cast to host pointers.

## Access and commit order

### Interpreter (`src/cpu/interpreter.c`)

A malformed map gives `CPU_MEMORY` before execution. Otherwise check budget before fetch. Charge one unit only after fetching the first byte, even if the instruction later fails. Report faults at the original IP; preserve registers, flags and bytes except for completed repeat iterations. Fetch current bytes anywhere mapped within CS, including modified code, PSP, the initial stack and zeros beyond EOF. No execution bitmap or second mode.

| Path | Check in order | Commit or failure |
|---|---|---|
| Opcode and encoding | CS:IP for each opcode, prefix follower, ModR/M, displacement, immediate and INT vector, byte or whole word as encoded | Advance IP after each successful fetch, wrapping after `FFFFh`. Missing bytes: `CPU_FETCH`. Fall-through checks the next opcode only on the next iteration. INT returns `CPU_INT` after its vector regardless of IF; no vector-table or stack access. |
| [CLI / STI](runtime.md#guest-interrupt-flag) | Fetch one opcode byte through CS only. | Clear or set IF and fall through. A later fetch fault leaves the flag change intact. |
| Relative jump, taken condition, loop | Decode first; check one byte at CS:wrapped target only if taken | `CPU_FETCH` before changing IP or committing a tentative CX decrement. `JCXZ` never decrements. No extra fetch charge for checking a target. |
| [DEC m16](runtime.md#decrementing-a-memory-word) | For memory `FF /1`, read the entire DS or BP-based SS word, then write the decremented word at the same address. No target or stack check. | `CPU_MEMORY` at `FF` leaves both bytes and FLAGS intact. Only after the checked store update PF, AF, ZF, SF and OF. Preserve CF and fall through. |
| [Near indirect CALL](runtime.md#near-indirect-calls) and [JMP](runtime.md#near-indirect-jumps) | For `FF /2` and `/4`, read the original register or whole DS or BP-based SS word, then check one byte at CS:operand. CALL then checks the word at SS:(SP−2). | Bad source: `CPU_MEMORY`; unmapped target: `CPU_FETCH` before any push; bad push: `CPU_MEMORY`. All fault at `FF` even on the last unit. JMP changes only IP. CALL also decrements SP and stores the fall-through IP, even over the source or target. |
| [PUSH r/m16](runtime.md#pushing-a-register-or-memory-word) | For `FF /6`, read the register or entire DS or BP-based SS word before checking SS:(SP−2). No CS target check. | Either bad word gives `CPU_MEMORY` at `FF`. Store the saved word even across aliases, then commit SP. Only `FF F4` saves decremented SP. IP falls through. |
| PUSH / POP (short register forms and [DS](runtime.md#saving-and-restoring-ds)) | Whole word at SS:(SP−2) for push, SS:SP for pop. Wrap SP to 16 bits, never the word. | `CPU_MEMORY` before write, SP or destination change. `PUSH SP` stores decremented SP; `POP SP` ends with the popped value. `POP DS` checks the stack word, not the address the new DS might name. |
| [PUSH CS](runtime.md#saving-cs) | Fetch `0E` only, then check the whole word at SS:(SP−2). No target or data read. | Store CS itself little-endian before committing SP. `CPU_MEMORY` leaves IP at `0E` and changes neither byte. A following near CALL pushes only IP; its failure cannot undo the CS push. |
| [POP m16](runtime.md#popping-a-word-into-memory) | Decode `8F`, ModR/M and displacement through CS. Reject nonzero extensions and register destinations before data access. Read the whole old SS:SP word, then write the saved value through DS or BP-based SS. | Advance SP by two only after the checked store succeeds. Either word fault gives `CPU_MEMORY` with no partial write or SP change. Overlap, including through segment aliases, uses the original word. |
| Relative CALL (`E8`) / near RET | CALL: CS target byte **before** SS push of return IP. RET: decode optional adjustment, peek SS:SP word **before** CS target check | Bad target: `CPU_FETCH`; bad stack: `CPU_MEMORY`. Commit transfer and stack only after both succeed; RET adds 2 plus adjustment to SP. |
| [Indirect far CALL](runtime.md#far-indirect-calls) | Fetch the displacement, latch four mapped bytes at DS or BP-based SS (`FF /3`) or live ES (`26 FF /3`), then validate the target byte and both SS slots. | Last pointer start `FFFCh`. A bad target gives `CPU_FETCH` before stack access. Both return words commit together even if they alias the pointer. |
| [Far returns](runtime.md#same-cs-returns) (`CB`) | Peek IP at SS:SP, then CS at SS:(SP+2). Wrap between words only. Validate one byte at the resulting CS:IP. | Incomplete frame gives `CPU_MEMORY`, unmapped target gives `CPU_FETCH`. Commit CS:IP and advance SP by four only on success. |
| Immediate far JMP (`EA`) | Fetch IP and segment through the old CS, then validate the target byte. | A short operand or unmapped target gives `CPU_FETCH` at the jump. SP is unchanged. |
| ModR/M data | Translated byte/word at effective offset. BP, BP+SI, BP+DI default to SS; others to DS, including direct `mod=00,r/m=110` disp16. [CS overrides](runtime.md#cs-word-stores) select CS for one checked MOV, POP destination or near JMP pointer; the two ES comparisons below substitute ES for one read. | `CPU_MEMORY` before changing destination or flags. For read/modify/write the checked read covers the identical write on the fixed read/write map. Register forms and `LEA` never translate data. |
| [MOV ES/DS](runtime.md#loading-data-segments) and [MOV SS](runtime.md#loading-the-stack-segment) | Decode through CS, reject unsupported destinations, then read a register or a whole word through the original DS or BP-based SS. | Commit the new segment only after the read succeeds. No mapping check on the value or preflight of SS:SP. A later failed access keeps the load. |
| [LES / LDS r16,m16:16](runtime.md#loading-an-offset-and-a-data-segment) | Decode through CS and reject register sources. Compute the effective offset with the original registers and require it ≤ `FFFCh` **before** adding two. Read both words through the original DS or BP-based SS with `guest_read16`. | `CPU_MEMORY` on a straddle or either failed read, even with spare capacity or mapped bytes at offset zero. Commit the offset register and ES (`LES`) or DS (`LDS`) together, without translating the resulting pair. |
| [Word XCHG](runtime.md#exchanging-a-register-and-memory) | For memory `87 /r`, decode through CS once. Read the whole DS or BP-based SS word and write the original register to that same address, even when exchanging a base or index. | Commit the saved memory word to the register only after the checked store succeeds. `CPU_MEMORY` at `87` leaves both operands intact. FLAGS never change. |
| [Immediate word stores](runtime.md#immediate-word-stores) | Fetch the full `C7` encoding including imm16 through CS before rejecting anything but memory `/0`. No destination read. | Write the saved word once through DS or BP-based SS. A failed check gives `CPU_MEMORY` before either byte changes. |
| [Direct AX moves](runtime.md#direct-ax-moves) | Fetch the offset word through CS, then check one byte for AL or two for AX at DS:offset | `A0` loads AL under the active data policy and `A2` stores AL to mapped RAM. `A1` replaces AX and `A3` writes the whole word. No partial transfer on failure. |
| [ES word shift by one](runtime.md#es-word-shift-by-one) | Borrow both writable RAM bytes at ES:offset before shifting, including BP forms. | Reject partial words and synthetic data before changing flags or either byte. |
| [ES word adjustment](runtime.md#es-word-adjustment) | Check the complete ES word in mapped RAM, including BP forms. | Validate both bytes before writing either, then update INC or DEC flags while retaining CF. |
| [ES word TEST](runtime.md#register-immediate-test) | Fetch both mask bytes before a checked ES word read (`26 F7 /0`). | No writable borrow. A missing high byte preserves flags and prefix IP. |
| [ES byte TEST](runtime.md#register-immediate-test) | Fetch the full mask before reading one byte at ES:offset with the active data policy (`26 F6 /0`). | Update only logic flags on success. A failed read preserves FLAGS and prefix IP. |
| [ES byte masks](runtime.md#es-byte-masks) | Fetch the complete immediate, then check a mutable RAM byte at ES:offset for `26 80 /1` and `/4`. | Write the byte before updating logic flags. A fault preserves flags, memory and the prefix IP. |
| [Word ADC destination](runtime.md#add-with-carry) | Decode the full address for `11 /r`. Require both bytes in ordinary DS or BP-based SS RAM before computing flags. | Write the low word in place. A partial span or offset FFFFh leaves both bytes, FLAGS, registers and opcode IP intact. Display and firmware date substitutes grant no write access. |
| [ES word ADC](runtime.md#add-with-carry) | Decode the full offset from the original registers and check the entire ES word under the active data policy, even for BP. | Combine the source with the old register and CF only after both bytes succeed. Preserve the source. Partial reads leave FLAGS, destination and prefix IP intact. |
| [ES word addition](runtime.md#es-word-addition) | Fetch the complete address and read a checked word through ES, including BP forms. | Update the selected register and arithmetic flags only after both bytes succeed. The source stays intact. |
| [ES comparisons](runtime.md#es-comparisons) | Fetch the full encoding through CS, including imm16 for `26 81` and imm8 for `26 83`. Reject register forms and non-`/7` extensions of `26 81` and `26 83` before accessing data. Read a word (`26 81 /7`, `26 83 /7`, `26 39`, `26 3B`) or byte (`26 80 /7`, `26 38`, `26 3A`) through ES even for BP-based addresses. | Set subtraction flags after the checked read. Subtract memory from the register for `26 3A` and `26 3B`, and the immediate or register from memory for the other comparisons. No write or fallback to DS or SS. Fault IP is at `26`. |
| [Byte table lookup](runtime.md#byte-table-lookup) | Check one DS byte at the wrapped sum of BX and original unsigned AL. | Replace AL only after a successful data read. Preserve AH, BX, FLAGS and memory. |
| [Directional loads](runtime.md#directional-loads) | Bare `AC`/`AD`: DS:SI byte/word, low byte first even with DF set. `26 AC` and `26 AD` check a byte and a word respectively at ES:SI. `36 AC` checks a byte at SS:SI. | On success set AL/AX then move SI by ±width. No segment change or pending override. `CPU_MEMORY` changes neither AX nor SI; the faulting IP for a prefixed load is at the prefix. |
| [STOSB, REP STOSB](runtime.md#directional-byte-stores) | Call `guest_write8` with the live ES, DI and AL for each byte. No DS:SI read or range preflight. Bare `AA` ignores CX. | Only after success move DI by ±1 with 16-bit wrap and, for REP only, decrement CX. Preserve SI, AX and FLAGS. `CPU_MEMORY` leaves DI at the failed byte and IP at `AA` or the `F3` prefix. |
| [REPE and REPNE SCASB](runtime.md#directional-byte-scans) | With CX nonzero, `guest_read8` at the live ES:DI, regardless of incoming ZF. No DS:SI access, writes or range preflight. | Only after success set byte subtraction flags for AL minus the byte, move DI by ±1 with 16-bit wrap and decrement CX. Stop at CX=0, on equality for REPNE or on inequality for REPE. A stopping comparison at the last mapped byte needs no further read. |
| [REPE CMPSB](runtime.md#execution-bounds) | With CX nonzero, read one byte each through the live DS:SI and ES:DI. | After both reads succeed, set byte subtraction flags for the DS byte minus the ES byte, move SI and DI by ±1 with 16-bit wrap and decrement CX. Stop on inequality or CX=0. |
| `MOVSB`, `REP MOVSB` | Per iteration read DS:SI byte then write ES:DI byte | Only after write advance both indices by ±1 and, for REP only, decrement CX. `CPU_MEMORY` keeps earlier iterations, not progress on the failed byte. Never snapshot the range: aliases must see earlier writes. |

Keep existing decode precedence. For `FF`, fetch ModR/M and any displacement through CS first (`CPU_FETCH` if incomplete). Accept memory `/1` and all forms of `/2`, `/4` and `/6`. Reject the rest at `FF` with `CPU_UNSUPPORTED` before reading data or accessing the stack.

For [word shifts by CL](runtime.md#word-shifts-by-cl), fetch the full `D3` encoding through CS, including any displacement, even with CL=0. Truncation gives `CPU_FETCH` before form checks. Only register `/4` and `/5` execute. Reject all other forms with `CPU_UNSUPPORTED` at `D3` without translating a data or stack address.

For memory `86`, `11` and `83 /2`, decode ModR/M and displacement (also the immediate for `83`) before `CPU_UNSUPPORTED`, without touching data. For `F7`, decode ModR/M and any displacement first (`CPU_FETCH` if truncated). Only register `/2` ([NOT](runtime.md#register-complement)) and `/3` ([NEG](runtime.md#register-negation)) execute. Reject every other form at `F7` with `CPU_UNSUPPORTED` before any data access or immediate fetch, even for `/0`. Do not globally reorder group decoding: e.g. unprefixed `81 /3` reads r/m after its immediate before rejecting the extension.

Fetch the repeat follower as a separate byte through CS, even at CX=0. A missing byte gives `CPU_FETCH`. Accept only `F2 AE`, `F3 A4` and `F3 AA`; otherwise report `CPU_UNSUPPORTED` at the first prefix before accessing data. Decode once even if the repeat overwrites itself. Later fetches, including a new `cpu_run` after a stop, see the current bytes through aliases.

Under [decision 0006](../decisions/0006-repeat-budget.md) the prefix pays for the first attempt or an empty repeat (no data access). Charge before each additional attempt, never after a match or count exhaustion. On mid-repeat fault or budget exhaustion keep IP at the prefix, CX remaining and DI at the next byte. Keep completed writes for `F3` or the last successful comparison flags for `F2` (original FLAGS if none). Only `MOVSB` also moves SI. Exact completion leaves IP past the follower, even for a match with CX left. Preserve the [one-million-unit budget](runtime.md#execution-bounds) across returning interrupts.

### Loader and intercepted services

| Path | Checked range and effects |
|---|---|
| Load | The loader checks a full PSP segment and bounds the linear file window at PSP:0100h by the map, DOS program extent and 155,499 bytes. Reserve one probe byte and reject full reads. Only MZ can exceed 65,278 bytes. The CPU retains checked segment-relative accesses. |
| Startup | Validate the separate tail (≤126 bytes, non-null if nonempty), preflight the full PSP:0000 window and the 16-byte environment, then check the [explicit program extent](conventional-ram.md#from-a-successful-allocation-to-a-dos-program), both records and end before modifying either span. Fill the [environment](runtime.md#dos-environment), clear PSP `[0000,0100)`, set `CD 20`, the little-endian end paragraph at `0002`, environment segment at `002C`, count at `0080`, payload at `0081` and CR at `0081+count` (at most `00FF`). Preserve the image; clear `[0100+size,10000)` including the return word. Publish the block table and initial CPU state only on success. Any setup failure stops before execution, status 10; release any allocation. |
| [INT 1Ah/AH=00h](runtime.md#fixed-bios-ticks) | After the two instruction bytes, return fixed CX:DX and clear AL without any guest memory access. No interrupt frame, vector lookup or BIOS Data Area. Any stores of the reply are separate guest instructions with their own range checks. |
| INT 21h/AH=09h | Scan DS:DX with checked byte reads and a widened cursor, stopping at the first `$`, mapping end or offset end, never rolling to zero. Require the delimiter **before** borrowing the preceding bytes for output. Empty text skips I/O. Missing delimiter or unmapped start: `unterminated DOS string`, no output. Success sets AL=`24h`. |
| [INT 21h/AH=19h and 47h](runtime.md#current-drive-and-directory) | AH=19h returns AL=2 without accessing memory. AH=47h writes just the root terminator at DS:SI for DL=0 or 3, committing success only after the checked write. Other selectors return error 15 without accessing memory. |
| [INT 21h/AH=25h and 35h](runtime.md#guest-interrupt-vectors) | AL selects a private per-run slot. Copy DS:DX into it or return its exact words in ES:BX (default `F000:00nn` for AL=`nn`). Neither operation translates the pair, accesses guest bytes or maps a low interrupt vector table. A later use such as `MOVSB` to ES:DI still checks the destination. |
| [INT 21h/AH=3Fh](runtime.md#counted-stdin) | Check full BX first: nonzero returns AX=6, CF set. For stdin, CX=0 returns AX=0, CF clear. Neither path looks up an address or consumes input. Otherwise borrow all CX writable bytes at live DS:DX before reading, even at EOF. An invalid range leaves memory and input untouched. On success only the returned prefix changes; AX is its length and CF clears. |
| INT 21h/AH=40h | Check full BX **first**. Unless `0001h`, return AX=6, CF set, without any lookup. For stdout, CX=0 succeeds even with unmapped DS:DX, without I/O. Otherwise borrow exactly CX bytes at DS:DX or stop with `DOS write exceeds COM segment` before emitting anything. Write once, including NUL and `$`. Success sets AX=CX and clears CF. Preserve all other registers and flags on return. |
| [INT 21h/AH=48h](runtime.md#paragraph-allocation) | Validate all records and allocate a PSP-owned run without touching guest bytes. |
| [INT 21h/AH=4Ah](runtime.md#program-block-resize) | Validate the partition, require the exact start of a PSP-owned block in ES and a positive BX. Keep at least 16 paragraphs for the program. Resize only the host record and adjacent free space. Neither read nor refresh PSP:0002. Invalid requests return CF set without changing ownership or guest bytes. |

Invalid DOS ranges and host I/O failures stop with status 10 at the INT's IP and AH value, not a CPU fault. A failed [direct input transfer](../decisions/0022-counted-stdin.md) cannot guarantee rollback of stream position or destination bytes. A failed write can already have emitted a prefix; [never retry](../decisions/0005-counted-stdout.md). AH=02h uses DL, not a guest buffer. [AH=30h](runtime.md#dos-version) returns register values without accessing guest memory or supplying an environment. INT 20h and AH=4Ch terminate without memory access.

## DOS accounting, not protection

[DosBlocks](../../include/dos_blocks.h) holds up to [eight records](../decisions/0008-guest-memory.md) per run, sorted by starting **paragraph** (16 bytes). Each record has a start, positive paragraph count, kind (program, auxiliary allocation, free or reserved) and owner. The one live program's nonzero PSP segment is its first paragraph, not necessarily the backing base. It owns the program block and all auxiliary allocations. Free and reserved records have owner zero.

[Validation](../../src/dos/blocks.c) checks the first and last arena bytes with `guest_mapped`. On a valid contiguous map this covers every intervening byte without relying on spare backing capacity or requiring the arena to fit one segment. For arena `[first, limit)` in paragraphs, require `first <= start < limit <= 10000h` and `count <= limit - start` before adding. Compute exclusive ends and convert to bytes (×16) in at least 32 bits. The arena consists of whole mapped paragraphs; records partition it exactly, without overlaps, gaps or adjacent free records. Unmapped space is never free. Mapped free or reserved bytes remain ordinary readable, writable, executable RAM. A DOS free does not unmap or release host memory.

```text
Minimum CLI layout, paragraph numbers in hex, ends exclusive
  [0000,01FF)  unmapped and unallocated, not a reserved DOS block
  [01FF,0200)  environment, auxiliary allocation owned by 0200
  [0200,1200)  program, owner 0200; all 1000h paragraphs, no free space
    [0200,0210)  PSP inside the program block
    0210:0000    image begins; initial stack word at 0200:FFFE
  [1200,10000) unmapped
```

At launch `dos_program_end` supplies the program block's exclusive end for PSP:0002 (`1200h`, bytes `00 12` here), not the end of the file or a promise of free memory there. [Expanded startup](conventional-ram.md#from-a-successful-allocation-to-a-dos-program) assigns every paragraph after the environment to the program, up to paragraph `A000h` exclusive. Generic partitions can end at `10000h` paragraphs, but a program ending there cannot supply a launch word and is rejected rather than truncated. Start CS=DS=ES=SS=`0200h`, IP=`0100h`, SP=`FFFEh`, FLAGS=`0202h`. The zero word lets `RET` wrap SP to zero and reach PSP:0000 `INT 20h`. More backing alone changes neither the 16-bit window nor `COM_MAX = 65536 − 256 − 2`. Guest edits to PSP:0002 cannot resize anything.

[Decision 0011](../decisions/0011-dos-environment.md) places the auxiliary block immediately before the PSP. A segment value is not a length: borrow just 16 bytes for the environment, not the rest of that segment. Guest edits to PSP:002Ch cannot transfer ownership. Future visible headers would require moving the environment.

No guest memory control blocks (MCBs) in 2H. A host table suffices for ownership and resize checks. If a compatibility case needs to walk an MCB chain, explicitly budget one **mapped** header paragraph immediately before each payload, including free blocks. For example, not a RAM recommendation:

```text
Hypothetical mapped arena [0FFF,2200); everything else unmapped
  [0FFF,1000)  program MCB       [1000,2000)  program, owner 1000
  [2000,2001)  second MCB        [2001,2100)  other allocation, owner 1000
  [2100,2101)  free MCB          [2101,2200)  free payload
```

Here the backing starts at `0FFF0h`, so the PSP is at index `10h`; no write before the array. PSP:0002 still says `2000h`. Headers are reserved, excluded from payload counts. Splitting would need room for a new header and nonempty remainder; merging would reclaim the intervening header. Treat headers as checked projections of the host table, never authority for a pointer, map or owner. Decide corruption handling before exposing them.

### Internal operations on the headerless model

Each operation validates the whole partition and caller PSP. It validates any proposed change on a copy before committing. No operation reads or writes guest bytes.

- `dos_allocate` takes a positive count from the low end of the first sufficient free run, splitting only when needed. No compaction or implicit host allocation.
- `dos_owned_capacity` returns the exact owned block count plus only the immediately following free run. A valid partition returns zero capacity for an unknown start. Invalid partitions leave the output intact. `dos_program_capacity` queries the PSP by the same rule and reports total capacity, not the current end from `dos_program_end` or the arena limit. Even if the exclusive end is `10000h`, this count fits a word because the PSP is nonzero.
- `dos_resize` requires an exact owned block start. Same size succeeds unchanged. Shrink releases the suffix; growth consumes only immediately following free space. Repartitioning the block and its free neighbour together avoids needing an extra slot to shrink beside free space. The live program must retain its 16-paragraph PSP. No stack move or liveness inference from guest bytes.
- `dos_free` releases only an exact owned auxiliary block. It merges free neighbours on both sides, never across a reservation. The program's ownership ends when `com_run` returns and discards the table.
- Zero sizes, invalid or foreign owners, interior starts, double frees, overflow and malformed partitions are invalid. Insufficient contiguous space or record slots means out of memory. Failures leave records, outputs, PSP and backing unchanged. These are model outcomes, not DOS calls or error codes.

## Implementation and acceptance sequence

Phase 2H kept one execution path and a 65,536-byte allocation at PSP `1000h`. Phase 2I relocated the PSP; the synthetic maps below remain independent of the live layout.

1. **Memory module and image read — complete.** [Memory tests](../../tests/guest_memory.c) cover the original segment aliases, tiny and malformed maps, full-width counts, empty spans, the last 20-bit byte, odd and truncated words, guards and the offset limit with the following byte mapped. [CLI tests](../../tests/cli.sh) cover one-byte `RET`, maximum image, one extra byte, MZ/ZM, empty and failed reads. The checked borrow changes neither allocation nor execution, output or statuses.
2. **Startup and DOS — complete.** [COM tests](../../tests/com.c) check `com_start` with a displaced PSP, tail and image limits, zero-fill, initial CPU state and unchanged bytes and registers on rejection. `dos_output` tests use a distinct DS, short maps and a recording `host_write` adapter to check delimiters, offset limits, full-width handle precedence, exact binary output, preserved state and host failure without retry. Invalid and empty buffers cause no host call. The CLI checks binary writes, exact diagnostics and failed stdout on the host.
3. **CPU routing — complete.** [CPU tests](../../tests/cpu.c) cover all 256 ModR/M decodes and 27 selected 8088 captures. With CS/DS/ES/SS=`1000/1100/1200/1300` and different sentinels at equal offsets, they check CS fetch and taken targets, direct DS versus BP-based SS reads and writes, `LEA` with unmapped data, odd loads, SS stack and ES copy destination. Truncated encodings and words, simultaneous CALL target and stack faults, bad RET word versus target, and rejected LOOP check stop, IP, budget, registers, flags and guards.
4. **Alias and progress regressions at `cpu_run` — complete.** On fresh `ABCDE_` inputs, copying five bytes forward from `1000:0300` to `1010:0201` produces `AAAAAA`; copying backward from `1000:0304` to `1010:0205` produces `AABCDE`. A guest store to `1010:0006` replaces `F4` with `CD`; a jump to `1000:0106` executes the new `INT 21h`.
   - With CX=4, an unmapped third source or destination byte costs the third unit but leaves just two writes, CX=2, SI and DI at the failed byte and IP at `F3`.
   - After `INT 21h` spends one of three units, two forward copies leave `AAADE_` and CX=3. Resuming with zero changes nothing. Three more units finish at the first unmapped IP after `A4` without a fetch fault.
   - With CX=0 and both data addresses unmapped, one unit buys the empty repeat. A missing `A4` still faults on fetch.
5. **Block accounting — complete.** [Block tests](../../tests/dos_blocks.c) distinguish the program end from the arena limit, check exact fit, splits, same-size `1000h` resize, shrink/regrow, blocked growth despite enough total free space, two-sided merge, reservations, foreign owner, corrupted guest PSP, overflow and exhausted slots. They compare expected partitions on success and snapshots on failure. COM tests now check both launch records, failure atomicity and `RET` via the PSP even after an internal shrink leaves the image and stack in free space. Phase 2H rejected INT 21h/AH=48h, 49h and 4Ah. [Phase 2J Step 27](../decisions/0018-program-resize.md) exposes only program resize via 4Ah, not auxiliary resize, allocation or free.

CPU tests supply maps explicitly, never deriving the base from live CS. Short maps retain the actual backing capacity. `SEGMENT_SIZE + 1` fails against a 64 KiB array but is valid with sufficient backing. Even on the larger map a word immediate starting at `FFFFh` fails.

For subsequent code changes run `make test` at every step, including all [CLI probes](../../tests/cli.sh): relocation, both overlap directions and [synthetic unpacking](../../tests/fixtures/test-unpack.asm) (`ABABAB` plus CRLF, status 0) must stay connected. Run `make test-amiga` for shared code (68000 vamos, replacement OS calls). For startup, OS or build changes run both Kickstart 1.3 FS-UAE profiles where available (ten finite fixtures without settings, then the [configured PSP and stdin probes](../testing.md#kickstart-13-in-fs-uae); not CPU tests or hardware). Preserve `-m68000 -msoft-float -mcrt=nix13` at compile and link, the plain 68000 Hunk without FPU/MMU, and matching Fast-first/any `AllocMem` and `FreeMem` sizes.

**Still open:** Which workloads need more than eight records? What software, if any, requires visible MCBs? [Phase 2I](conventional-ram.md) supplies RAM sizing, configuration, reserves and fallback. Phase 2J allows [DS and ES](../decisions/0012-data-segment-loads.md) and [SS](../decisions/0021-stack-segment-loads.md) loads. Phase 2K adds [inherited stdin](runtime.md#counted-stdin) on POSIX and AmigaDOS. CS changes, guest allocation calls, general handles, files and devices remain out of scope.

## Unavailable display geometry

[Decision 0027](../decisions/0027-display-geometry.md) limits the DOS opt-in
to CPU byte and word data reads. Try ordinary checked RAM first. On a valid
map, an entirely unmapped operand wholly inside linear `044Ah..044Dh`
reads as zero. This includes segment aliases and the odd word at `044Bh`.
A partial RAM overlap or a word starting at `0449h` or `044Dh` fails
without changing the read result. The synthetic values occupy no backing
storage. Fetch, transfer targets and pointers, stack operations, writes,
borrows, DOS buffers and allocation accounting still require ordinary RAM.

Read-modify-write instructions require the entire destination in writable
RAM **before** computing flags. This includes byte INC/DEC, arithmetic and
logical memory destinations and immediate groups `80`, `81` and `83`.
A synthetic zero cannot supply the old value for a store. A fault consumes
one opcode unit and restores IP, registers and FLAGS. Read-only CMP and
TEST and memory sources for register results retain the DOS data policy.

## DOS 4.00 lead-byte list

`GUEST_DOS4_DATA` inherits display and firmware date behavior. Checked
data reads can also see two zero bytes at 1FEEh and 1FEFh, including
segment aliases. Only the word starting at 1FEEh fits. A mixed word fails.
Real RAM wins and any overlap disables both synthetic bytes. The view is
active throughout a 4.00 run. Strict fetch, stack, writes, DTA searches
and DOS buffer borrows still require real RAM. The base remains 1FF0h
for the standard map. See [decision 0048](../decisions/0048-empty-lead-list.md).

## Unavailable firmware date

[Decision 0030](../decisions/0030-unavailable-date.md) adds a DOS-only fallback to `guest_data8`. Real RAM wins. On a valid map, unmapped linear `FFFF5h..FFFFCh` reads as zero in `GUEST_DOS_DATA`, including segment aliases. The display-only and strict modes retain their previous limits. No word can combine RAM with a synthetic date byte. Fetches, branch targets, stack accesses, writes and DOS buffer borrows still require checked RAM.

## Colour text aperture

A launch can supply a session-local console. On a checked operand miss,
linear B8000h through BFFFFh then resolves to the very bytes INT 10h uses.
The 32 KiB region includes eight 4 KiB strides and 96 padding bytes per
page. Segment aliases and unaligned words work. No wrap, partial overlap,
spanning past BFFFFh or word starting at offset FFFFh. Fetch, landing,
image and DOS stream borrows remain RAM-only. Data reads and writes take
the ordinary RAM path first. No display callback runs per RAM store.
The renderer can compare 4,000 bytes even after an in-place operand write.

After a CLI display becomes active through BIOS presentation or the aperture,
DOS operand reads synthesize 0449h–0465h and 0484h–0486h for mode, columns,
page stride and offset, cursor positions and shape, active page, nominal
controller information, rows minus one and glyph height. The view is read-only
and requires the map to leave these addresses free. The earlier zero geometry
reply is retained for cold filters. Querying INT 10h/AH=0Fh alone can report
mode 03h without activating the view. No BIOS data area writes, IVT alias,
port access or direct native framebuffer pointers are exposed.

### PC system model

In both DOS data profiles a byte data read at physical FFFFEh, including
aliases, returns FEh (PC/XT class). Existing mapped RAM takes precedence.
This is a single read-only value, independent of DOS version and display
allocation. Adjacent words, writes, fetches and borrowed ranges gain no
ROM access. See the [model table](https://www.vtda.org/books/Computing/Programming/SystemBIOSforIBMPC_XT_ATComputersandCompatibles_Phoenix.pdf#page=290).
