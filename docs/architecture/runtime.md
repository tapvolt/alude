# First COM execution path

1. `src/main.c` accepts `ALUDE program.com [arguments ...]`. The [optional prefix](../../README.md#supply-a-guest-directory-catalog) ends before the program operand. Only that operand names the program. The CLI validates the entire command tail before [optional host settings discovery](conventional-ram.md#discovery). It [acquires conventional RAM](#host-allocation), clears the successful allocation, maps it at linear `01FF0h` and borrows a [checked destination](guest-memory.md#one-translation-for-every-access) at `0200:0100` for `host_read`. The loader takes the smaller of 155,499 bytes and the mapped program block after the PSP. This linear span includes a probe byte. A full read is rejected even when RAM sets the limit. No seek or second image allocation is required. A failed check skips the host read. Either check or read failure returns status 10 without execution. No guest operation takes a path. For files the POSIX adapter uses stdio; the Amiga adapter uses native DOS `Open`/`Read`/`Close`.
2. `src/dos/com.c` receives the same `GuestMemory`, the explicit program block byte count, image length and separate command tail. `com_start` accepts 1–65,278 bytes for COM and up to 155,498 for MZ, checking for MZ/ZM (see [MZ startup](#bounded-mz-startup) for the MZ branch) with two guest byte reads only when both bytes are in the image. COM has no magic number: this is a size and format gate, not proof of valid code. After validating the tail, it borrows the full 64 KiB window at `0200:0000` and the [environment](#dos-environment) at `01FF:0000`. It validates the [program extent](conventional-ram.md#from-a-successful-allocation-to-a-dos-program) and [both blocks](guest-memory.md#dos-accounting-not-protection) owned by PSP `0200h`, checking that the exclusive program end fits a word before changing any bytes. It fills the environment, clears the PSP, writes `CD 20`, the validated end at `0002h` (for COM, `00 12` at 72 KiB and `00 A0` at 640 KiB), the environment segment at `002Ch` and the counted tail. It preserves the image and zeros the rest of the window including the return word, leaving any extra RAM and guards untouched. Only then does it set CS=DS=ES=SS=`0200h`, IP=`0100h`, SP=`FFFEh`, FLAGS=`0202h` (IF set, DF clear) and all remaining general registers to zero. Setup failure leaves the map contents, CPU and block table unchanged and prevents execution. No relocations.
3. `com_run` owns the table until it returns. Guest writes to the PSP do not change ownership. The guest can [resize its program and owned auxiliary blocks](#program-block-resize) and allocate auxiliary blocks. Guest free remains unsupported. `com_run` passes only the map, not the table, to `cpu_run_sliced` with [unavailable display geometry](guest-memory.md#unavailable-display-geometry) on entry and after each returning interrupt. The interpreter uses [checked logical addresses](guest-memory.md#access-and-commit-order), including for odd little-endian words. It makes no OS calls and never borrows guest bytes. The loader uses file length for validation and zero-fill. The CPU sees the map, not the file length. Copied or modified instructions can execute anywhere in the [COM segment](#execution-bounds). The initial-stack `RET` still reaches the PSP's `INT 20h`. Each COM run has a [one-million-unit execution budget](#execution-bounds), retained across intercepted interrupts. It bounds guest work, not time blocked in host I/O. See [instruction coverage](instruction-coverage.md).
4. INT 1Ah, 20h and 21h are intercepted. A CLI session also serves [default INT 10h and 16h vectors](#interactive-launch-boundary). Other explicit software interrupts can enter [installed guest handlers](#guest-interrupt-vectors). INT 1Ah/AH=00h returns [fixed BIOS ticks](#fixed-bios-ticks). INT 20h returns 0 and INT 21h/AH=4Ch returns AL. INT 21h/AH=1Ah and AH=2Fh set and query the [disk transfer address](#disk-transfer-address). AH=4Eh and AH=4Fh default to [no more files](#empty-file-searches). INT 21h/AH=30h returns the [guest DOS version](#dos-version), AH=19h/47h report the [current drive and directory](#current-drive-and-directory) and AH=25h/35h set and get [guest interrupt vectors](#guest-interrupt-vectors). [Input](../../src/dos/input.c) and [output](../../src/dos/output.c) use the same map as the CPU. AH=3Eh/45h/46h manage [stream handles](#redirected-stream-handles). AH=3Fh reads [counted stdin](#counted-stdin). AX=4201h can [reposition redirected input](#relative-input-position). AH=02h writes DL and returns it in AL. AH=09h reads DS:DX bytewise until the first `$`, without wrapping at `FFFFh`. Reaching the mapping or offset limit first gives `unterminated DOS string` with no output. Only after finding `$` does it borrow the preceding bytes for one write (none for empty text) and return `$` in AL on success. AH=40h writes [counted stdout](#counted-stdout). Output bytes, including CRLF, are preserved. Errors report the INT's original IP and either AH for a recognised service family or the vector number for an unknown interrupt. Returning calls resume after the INT with the remaining budget.

## Launch options

Both hosts parse the same leading arguments. Recognize `--dos=` with exact
3.30 or 4.00, then optional `--display=auto|cli|screen`, then either `--document=PATH`
with optional `--save-stdout` or `--catalog` and its records ending in `--`.
A standalone `--` ends option recognition. Other program names retain
their ordinary interpretation. Tail limits apply only after the program.
The CLI passes one `ComConfig` to `com_run_configured`. A missing catalog
selects the empty namespace even with an explicit version.

[Decision 0041](../decisions/0041-cli-catalog.md) bounds each record.
After the workspace request, allocate a separate table only for a supplied
catalog. Parse without changing argv and check the borrowed metadata through
`dos_drive_valid` before settings discovery. Hold the table through RAM
selection and execution. Release it before the workspace on every return.
The runtime checks the table again before startup for direct callers.

## Host allocation

After validating the command tail the CLI acquires a [private workspace](../decisions/0014-vector-storage.md) with one `RAM_ANY` request. Its 1,026 bytes hold the settings probe, then the vector slots. Failure stops before settings discovery with status 10. The workspace remains allocated during guest RAM sizing and is released exactly once on every subsequent exit, after any guest backing.

For the separate guest backing the CLI calls `ram_acquire(settings, &host_ram)` with validated settings or `ram_defaults`. The [portable policy](conventional-ram.md#allocation-under-pressure) tries descending sizes within each memory class. POSIX uses `malloc` only. AmigaOS optionally tries all `MEMF_FAST` candidates before `MEMF_ANY`, with `AvailMem(MEMF_ANY)` checks before and after allocation for a nonzero reserve. The policy releases any candidate rejected after allocation. Exhaustion returns `{NULL, 0}` and stops the CLI with a diagnostic and status 10 before opening the program.

On success the guest [HostAllocation](../../include/host.h) contains 65,552–647,184 bytes. The first 8,176 bytes of the conventional total are neither allocated nor mapped.

Before mapping, the CLI clears exactly the owned host bytes, not a logical span. The allocation's byte count supplies `GuestMemory.capacity` and `GuestMemory.length`. Subtract the 16-byte environment to obtain `program_bytes` for `com_run`. Other callers must initialise any extra RAM themselves; a larger map does not imply a larger arena. Neither the borrowed image destination nor the file length describes the allocation. After a failed borrow or read, or once `com_run` returns for any reason, the CLI passes the original pair to `host_ram.release` exactly once. POSIX frees the pointer; Exec `FreeMem` requires both the pointer and the exact successful byte count. DOS block accounting never releases host storage.

## PSP command tail

The CLI prefixes each argument after the program operand with one ASCII space, even for an empty string. It checks space for both the separator and argument before each append. CR, LF or more than 126 bytes in total cause status 10 before execution. No quoting, expansion, character conversion, FCB parsing or drive mapping is performed by ALUDE. See [the argument policy](../decisions/0004-command-tail.md).

A guest that parses a quoted literal needs actual 22h bytes in its PSP.
The [FIND controls](../research/msdos-2.md#how-to-preserve-the-quotes) show
the native and Kickstart spellings. Trailing spaces inside an argument
survive tail construction and count toward the 126-byte limit.

Redirection belongs to the host shell. In the [Kickstart 1.3 CLI tests](../testing.md#kickstart-13-in-fs-uae), `ALUDE <DH0:multi.in >DH0:tail.txt PSP.COM Amiga` delivered only `06 20 41 6D 69 67 61 0D` from PSP:0080 through CR. ALUDE uses the inherited streams; it never strips operators or paths from arguments delivered by startup.

`com_run` takes a separate byte span, not `argv`. It rejects lengths above 126 and nonzero lengths with a null pointer before writing the PSP. After clearing the PSP, `com_start` writes the byte count at `80h`, the bytes at `81h`, and one uncounted `0Dh` at `81h + count`. No NUL is appended. No arguments gives `00 0D`; `alpha beta` gives `0B`, the bytes of ` alpha beta`, then `0D`. At capacity the CR is at `FFh`, immediately before the entry opcode. Like the rest of the PSP, the tail is ordinary mapped memory.

## Fixed BIOS ticks

INT 1Ah/AH=00h returns [nominal noon](../decisions/0017-bios-ticks.md) on every call: CX=`000Ch` (high word), DX=`0058h` (low word), AL=0 (no rollover). Incoming AL is ignored. AH stays zero, so AX is zero. Preserve BX, SP, BP, SI, DI, all segments and every FLAGS bit. There is no host time query, guest data access, timer interrupt or advancing clock. Polling for a change can exhaust the budget.

`cpu_run` fetches `CD 1A` through CS, spends one unit and returns `CPU_INT` with IP past the vector. `com_run` changes only the reply registers and resumes with the same budget. If that was the last unit, the next `cpu_run` reports exhaustion at the following IP with value `00` before fetching. With budget left, a fault in the next instruction reports that instruction's IP.

Any nonzero AH stops with `unsupported INT 1Ah function` (status 10, IP of `CD`, value AH). No time setting, RTC or other BIOS service is supported.

## DBCS lead-byte table

Under DOS 4.00, exact INT 21h AX=`6300h` returns AX=6300h, CF clear and
DS:SI=01FE:000Eh. The [empty list](../decisions/0048-empty-lead-list.md)
is a zero word at linear 1FEEh. Repeated queries return the same pointer.
Only DS, SI and carry change. The query leaves the saved extended error
alone and consumes one ordinary INT unit. No drive catalog is required.
If either byte overlaps RAM, use the unavailable result below.

Under DOS 3.30, INT 21h with exactly AX=`6300h` returns AL=`FFh` and sets CF. Preserve AH, DS:SI, all other registers, other flags and guest memory. The [unavailable table policy](../decisions/0031-dbcs.md) consumes the normal interrupt unit and resumes after the interrupt. Other AH=`63h` requests stop as unsupported.

## Unavailable collation table

INT 21h with AX=`6506h` returns [invalid function](../decisions/0026-collation.md) with carry set and AX=1. All other flags and registers are preserved apart from normal IP advancement. The service leaves memory untouched and ignores ES:DI and CX. Other AH=65h requests stop at the INT with an unsupported-function diagnostic.

## DOS switch character

INT 21h AX=3700h returns AL=0 and DL=2Fh (slash), preserving DH, AH,
other registers and flags. The switch character is fixed. Set operations
and other AH=37h requests remain unsupported. This exposes no host paths.

## Disk transfer address

Each COM or MZ run starts with its disk transfer address (DTA) at PSP:0080h,
the length byte of the [command tail](#psp-command-tail). INT 21h/AH=1Ah
saves DS:DX as the current DTA and leaves all registers unchanged. AH=2Fh
copies that exact segment and offset to ES:BX, preserving other registers.
Both ignore AL, preserve FLAGS and cost one INT unit each.

The pair survives execution slices and segment changes within one run. DOS
retains aliases and unmapped values such as FFFF:FFFF without translation.
Neither service reads, checks or writes the pointed-to bytes. Selecting a
new DTA leaves the PSP tail in place. Any future transfer must check its
own guest range before use.

## Extended error query

INT 21h AH=59h accepts BX=0000h in both profiles and ignores AL.
Return AX (last DOS error), BH (class), BL (action) and CH (locus).
Clear carry, preserve CL, all other flags and other registers including
ES:DI. The query costs one INT unit and accesses no guest buffer.
Nonzero BX stops as an unsupported function at the interrupt.

Each run starts with AX, BX and CH results zero. Successful calls and
queries leave the saved error available. Only carry-set DOS failures
with an AX error code replace it. This includes searches, mapped drive
and directory calls, handle changes, reads, writes, seeks, allocation,
resize and unavailable country information. The AL-only 6300h response,
inherited carry on character output, host failures and interpreter stops
do not supply an AX code. See [decision 0047](../decisions/0047-extended-error.md).

| AX decimal | Meaning | BH | BL | CH |
|---|---|---|---|---|
| 1, 6 | Invalid function or handle | 7 | 4 | 1 |
| 3, 15, 18 | Missing path, invalid drive or exhausted search | 8 | 3 | 2 |
| 4 | Handle table full | 1 | 4 | 1 |
| 8 | Insufficient memory | 1 | 4 | 5 |
| 9 | Invalid block | 7 | 4 | 5 |
| 13 | Invalid data | 9 | 4 | 1 |
| 25 | Seek failure | 5 | 1 | 2 |

## Empty file searches

With ordinary `com_run` and both CLIs without a catalog, INT 21h/AH=4Eh (Find First) and AH=4Fh (Find Next) set CF and return
AX=0012h (DOS error 18, no more files). The guest namespace has no searchable
entries. Find Next gives the same result even before Find First. Each call
costs one INT unit and preserves every other register and flag.

Both calls ignore AL, attributes and the pathname pointer. They neither
read DS:DX nor inspect or write the current DTA, even for unmapped pointers.
The selected DTA and its contents survive both calls. No search cursor,
directory entries or host paths are exposed. Named file access and successful
enumeration remain unsupported.

## Read-only C drive fixture

The optional [Linux exporter](../../README.md#export-a-private-linux-snapshot)
runs separately before launch. Only record words cross into the existing
parser. [Decision 0050](../decisions/0050-offline-catalog.md) defines its
snapshot assumptions and rejection rules.

[com_run_with_drive](../../include/com.h) accepts a borrowed immutable
table for one run. NULL selects empty searches. At most 64 entries use
uppercase ASCII letters, digits, underscores and hyphens in 1–8 character
stems with optional 1–3 character extensions. Parent 0 means root, otherwise
use the one-based index of an earlier directory. Reject duplicate siblings,
reserved device stems, invalid names and attributes outside read-only (01h),
directory (10h) and archive (20h). Directory sizes must be zero.

AH=4Eh reads a checked NUL-terminated DS:DX string within 68 bytes including
NUL. Use a final `*.*` alone or after a directory and backslash. Resolution
starts at the [per-run directory](#mapped-working-directory) unless rooted.
CX=0008h alone requests the absent volume label and returns CF set with
AX=18 decimal for a valid pattern and DTA, preserving the entire record.
For ordinary enumeration only CX bits
01h, 10h and 20h are accepted. Files always qualify and 10h adds directories.
AH=4Fh resumes in table order using the current DTA. The checked 43-byte
record contains drive 3, parent, next index and directory mask at bytes 0–3,
attributes at 21, little-endian size at 26 and a terminated uppercase name
at 30. Remaining bytes including timestamps are zero. Success clears CF
and returns AX=0. Invalid path, mask or DTA sets CF with AX=3. Exhaustion
or invalid continuation sets CF with AX=18 decimal. Failures preserve the
DTA bytes. A previous valid cursor can therefore survive a failed Find First.
See [the cursor decision](../decisions/0039-read-only-search.md).

## Mapped working directory

With a validated drive, each mapped run starts at the root of C.
INT 21h/AH=3Bh reads DS:DX up to 68 bytes including NUL without wrapping.
An optional `C:` prefix selects this drive. An initial backslash selects
root. Otherwise start in the current directory. For example, `C:SUB`
descends from the current directory and `C:\SUB` starts at root.
ASCII lowercase folds to uppercase. A single dot stays put. Two dots
follow one guest parent and fail at root. Empty components, a bare drive
prefix, other drives, devices, files and unknown names fail with AX=3 and
CF set. Only root can end in a backslash. Commit the new directory and
clear CF only after resolving the whole string. Leave AX alone on success.
Every intermediate directory must fit 63 characters with internal
backslashes, excluding the drive and leading backslash.

AH=47h returns this uppercase path plus NUL at DS:SI. Validate the exact
span before storing any byte. Drive selection, invalid buffer handling,
registers and flags follow the [root query](#current-drive-and-directory).
Find Next uses the saved DTA parent even after changing directories.
Neither changing directories nor querying them advances an enumeration.
A NULL drive keeps AH=3Bh unsupported and AH=47h at the fixed root.

## Catalog drive selection and media ID

Only a configured metadata table (including an empty table) enables these
two INT 21h services. A version override by itself leaves both unsupported.

- AH=0Eh uses zero-based DL. C: (2) is already selected. All other requests
  leave C: current too. Return AL=3, the drive-letter range through C:.
  Preserve AH, other registers and all flags. Query AH=19h for the actual
  selection. The working directory and every DTA stay in place.
- AX=6900h uses one-based BL with 0 for default. For 0 and 3 set CF and
  return AX=1 (invalid function) because the catalog has no media ID.
  Other BL values set CF and return AX=15 (invalid drive). Ignore BH and
  leave DS:DX entirely untouched even when unmapped. Preserve all other
  registers and flag bits. AX=6901h stays unsupported.

Each request consumes one interrupt unit. The synthetic guest has no
volume serial number or disk label. See [decision 0042](../decisions/0042-catalog-drive.md).

## DOS version

INT 21h/AH=30h ignores incoming AL and by default reports [DOS 3.30](../decisions/0010-dos-version.md): AL=3 and AH=30 decimal (`1Eh`), so AX=`1E03h`. BH (OEM) and BL:CX (serial) are zero. All other registers, including DX, and the entire FLAGS word are preserved. The query accesses no guest data or host services. The INT costs one unit; execution resumes after the vector with the remaining budget.

The C entry point [com_run_configured](../../include/com.h) copies a
[per-run version choice](../decisions/0040-dos-version-profile.md) before
startup. `DOS_400` returns AX=`0004h` for every AL with the same BX, CX,
flags and budget policy. A NULL configuration, zero initialization,
`DOS_330`, `com_run`, `com_run_with_drive` and the CLI without `--dos=4.00` retain 3.30.
Either choice works with or without a validated drive. An unknown version
returns `invalid DOS version` before startup or the first break poll.
The 4.00 choice also enables [message address queries](#optional-message-addresses). The loader still zeroes PSP:0040h,
stores the environment segment at PSP:002Ch and supplies the same program
path. The query never refreshes those bytes.

## Current drive and directory

By default both queries report a [fixed guest `C:\`](../decisions/0023-guest-drive.md), independent of the host, program filename and any edits to the environment. The default queries do not map a host drive or accept a path. Each INT costs one unit and returning calls resume past it with the remaining budget.

- INT 21h/AH=19h sets only AL to 2 (zero-based C:), preserving AH and all FLAGS. No guest data access.
- INT 21h/AH=47h uses only DL: 0 selects the default drive, 3 explicitly selects C: (one-based). All other values return AX=15 (invalid drive) with CF set **before** checking the destination.
- For the default root, write one NUL at live DS:SI using `guest_write8`. DOS excludes the drive and initial backslash, leaving an empty string for root. No padding, SI advance or wrap. A mapped byte at `FFFFh` suffices. Success returns AX=`0100h`, CF clear. Preserve every other register and FLAGS bit on both replies.
- An unmapped destination stops with `invalid DOS directory buffer`, status 10, the INT IP and value `47`, without writing or committing a reply.

## APPEND installation query

With the default `F000:002F` pair, INT 2Fh AX=B700h reports
[APPEND absent](../decisions/0045-append-installation.md) in both DOS profiles,
with or without a drive table. The supplied AL is already zero. Leave all
registers and flags alone, touch no guest data or stack and resume after
the two-byte INT at the cost of one unit. Installed vectors take priority,
including normal entry faults. Restoring the exact default re-enables this
reply.

The same rules apply to [AX=B707h with BX=0000h](../decisions/0046-append-off.md).
Turning off an absent extension leaves AX=B707h and all other registers
and flags intact. The default handler rejects nonzero BX for B707h and
every other B7xxh function except B700h, including B702h.

## IFSFUNC installation check

Only DOS 4.00 with the exact default INT 2Fh vector `F000:002F` accepts
AX=0500h. [IFSFUNC is absent](../decisions/0049-ifs-installation.md).
The caller already supplied AL=00h. Resume at the next IP in one unit.
Preserve all registers, flags, data and stack. No buffer, handler frame,
host service or saved DOS error is involved. No catalog is required.

An installed guest vector takes precedence in either profile. On failed
entry the usual target and stack checks apply at the INT. Restoring the
exact default restores profile-specific handling. Reject all default
05xxh requests under 3.30 and all nonzero AL under 4.00, including 0502h.

## Optional message addresses

Under `--dos=4.00` or `DOS_400`, only an exact default `F000:002F` for
INT 2Fh accepts AX=122Eh with DL=0 (extended errors), 2 (parser), 4
(critical errors), 6 (file system) or 8 (disk procedure). Ignore DH. The
[absent provider](../decisions/0043-default-message-queries.md) preserves
ES:DI and all other registers and flags. Resume past CD 2F at the ordinary
one-unit cost. No stack frame, guest data access or vector update occurs.
The choice is independent of any catalog.

A guest handler replaces that default and runs normally, even for a query.
Restoring the exact pair restores the fallback. Unsupported default calls
include odd setters, other AX=122Eh selectors and all 3.30 message queries.
AH=2Fh on INT 21h still queries the DTA separately.

## Guest interrupt vectors

AL selects one of 256 vectors. Each `com_run` starts with [implicit defaults](../decisions/0013-guest-interrupt-vectors.md): `F000:00nn` for vector `nn`. Its [private bitmap](../decisions/0014-vector-storage.md) tracks which caller-supplied slots have been written during this run only. Normal exit, faults and budget exhaustion all discard the overrides.

- INT 21h/AH=25h (Set Interrupt Vector) copies the current DS:DX into that slot, preserving every register. The last set wins, even when restoring a saved default.
- INT 21h/AH=35h (Get Interrupt Vector) returns the current pair in ES:BX. All other registers, including AX, are unchanged.

Both preserve the full FLAGS word and resume after the INT at a cost of one unit. Neither accesses guest data, the stack or host services. The two words are not translated or normalised: `0000:0000`, `FFFF:FFFF` and distinct aliases are valid. Only a later memory access checks the mapping. `INT 1Ah`, `INT 20h` and `INT 21h` remain intercepted regardless of their stored values. A tick query neither reads nor changes the pair for `1Ah` (default `F000:001A`). For any other `CD nn`, use the same lookup as AH=35h.
Except for the [APPEND query and disable request](#append-installation-query), [IFSFUNC installation check](#ifsfunc-installation-check) and [default message query](#optional-message-addresses), an absent slot, a restored default or an unmapped target reports
`unsupported interrupt` at the original IP with the vector number.

[Guest entry](../decisions/0038-software-interrupt-entry.md) requires one
mapped target byte and three writable SS words. Check them all first.
Store the PUSHF image at SP−2, original CS at SP−4 and IP after the
two-byte INT at SP−6. Wrap between words only. On a stack fault report
`CPU_MEMORY` at the INT without modifying memory, SP or flags. On success
subtract six from SP, clear IF and TF and enter the exact saved pair.
An overlapping stack can change the target byte before the next fetch.
The INT costs one unit even on a fault. The handler and any nested calls
share the remaining budget and cancellation checks. Software INT works
with IF clear. No host vector or guest IVT is consulted.

## DOS environment

Every successful launch writes `FF 01` at PSP:002Ch. The [environment paragraph](../decisions/0011-dos-environment.md#guest-bytes) at `01FF:0000` contains `00 00` (no variables), `01 00` (one following string), the ASCII alias `C:\APP.COM`, a NUL and one zero pad byte. No host path or variable is copied, and `C:` names no mapped drive. The auxiliary block has the same owner and lifetime as the program. Both are rebuilt on each launch; editing the guest bytes cannot change ownership. With DS still pointing to the PSP, `MOV DS,[002Ch]` [loads the environment segment](#loading-data-segments). DS:0004 then names the path and DS:0010 aliases PSP:0000. Alternatively, `MOV ES,[002Ch]` followed by [`ES:LODSB`](#directional-loads) with SI=4 reads the initial `C` without changing DS.

## Program block resize

INT 21h/AH=4Ah takes the block start in live ES and the **new total** in unsigned BX, in 16-byte paragraphs. Only the program count includes the PSP. An auxiliary block can shrink to one paragraph. The one-paragraph launch environment is already at that minimum and the PSP blocks its growth. AL is not a selector. Use the launch PSP (`0200h`) as owner regardless of DS, ES or guest edits. After validating the [partition](guest-memory.md#dos-accounting-not-protection), apply these rules in order:

| Request | CF | AX | BX |
|---|---|---|---|
| ES misses an exact owned start, BX is zero, or the program would fall below 16 paragraphs | Set | `0009h` | Unchanged |
| BX exceeds the current count plus immediately following free space | Set | `0008h` | Maximum total paragraphs |
| Same size, shrink or contiguous growth | Clear | Unchanged | Unchanged |

A full table that prevents a shrink split also sets CF with AX=8 and BX equal to the current size of the selected block. A shrink next to free space can reuse that record even in a full table. Guest errors leave the partition unchanged. Preserve all other registers and FLAGS bits, including DX, CL and DF. Resume past `CD 21` with the remaining budget after one unit. A broken partition or unexpected model failure instead stops at the INT with status 10 and value `4A`, never a guest size reply.

Only the host records change on resize. Do not read or update PSP:0002, move the stack, clear released bytes, alter the map or call the host. Even after shrinking to the PSP, code and stack in the free suffix remain accessible under the same checks. See [decision 0018](../decisions/0018-program-resize.md) for program startup and [decision 0033](../decisions/0033-paragraphs.md#owned-auxiliary-resize) for auxiliary blocks. AH=49h remains unsupported.

## Paragraph allocation

INT 21h/AH=48h requests BX paragraphs regardless of AL or segment registers.
On success AX receives the first-fit segment and CF clears. On zero size,
insufficient space or a required split without a spare record, CF sets,
AX becomes 8 and BX reports the largest contiguous free run (zero if absent).
Only these outputs change. The service spends one interrupt unit and resumes
at the next instruction. Invalid partitions stop execution with status 10
before changing registers. See [decision 0033](../decisions/0033-paragraphs.md).

## Redirected stream handles

Each `com_run` starts with [20 private slots](../decisions/0029-stream-handles.md).
Handle 0 selects redirected input, 1 selects stdout and 2 is opaque.
Slots 3–19 start closed. The table lives across returning interrupts and
expires on every normal or error exit. Guest PSP writes cannot affect it.

| INT 21h | Operation | Success with CF clear |
|---|---|---|
| AX=4400h | [Query an open stream](../decisions/0032-stream-info.md) using all of BX | DX=0000h, AX preserved |
| AX=4401h | [Set stream information](../decisions/0044-set-stream-info.md) for an open BX with DH=0 or 1 | AX=4400h, DX preserved |
| AH=45h | Copy the open BX stream into the lowest free slot, including a closed standard slot | AX is the new handle |
| AH=3Eh | Close only the open BX slot | AX preserved |
| AH=46h | Copy the open BX stream onto CX, replacing an open or closed destination. A valid self-copy succeeds. | AX preserved |

AX=4400h classifies redirected input, output and opaque slot 2, including aliases, as non-character streams. Zero is a synthetic capability word. It identifies no host drive. The query leaves the PSP and handle table intact and costs one interrupt unit. Closed or out-of-range BX sets CF and AX=6 with DX unchanged.

AX=4401h checks the full handle first, then sets CF with AX=13 decimal
(invalid data) for DH above one. Otherwise ignore DL and accept the request
without changing the stream or delivering critical errors. Subsequent queries
still return DX=0. Both version profiles use this rule. Other AH=44h calls remain unsupported. Counted I/O on opaque streams still fails.

Use the full unsigned 16-bit numbers. Validate the source before any change.
An out-of-range or closed source, or an out-of-range force destination,
returns CF set with AX=6. A valid duplicate with no space gives CF set
and AX=4. Failure leaves all slots unchanged. The calls preserve every
register except the stated AX or DX result and every flag except CF. Each costs
one INT unit. No call touches guest buffers or opens, duplicates or closes
host resources. An alias retains its stream when the original is replaced.
AH=02h and AH=09h still write directly to the original output stream.

### Saved input after reassignment

A second AH=45h after closing handle 0 can place an alias of opaque handle 2
in slot 0. AH=3Fh through the saved input handle still reads the original
stream up to EOF. Character and string output continue through stdout.
The [saved-input probe](../../tests/fixtures/saved-input.asm) tests slot
reuse, short refills and exact output. This covers the [redirected DOS 2
filter](../research/msdos-2.md#redirected-more-comparison). Paging would
also need a console read after flushing input (AX=0C01h).

## Relative input position

INT 21h AX=4201h uses all of BX to select an existing input handle.
CX:DX is a signed 32-bit displacement in bytes from the current position.
A displacement of zero queries that position. The [input service](../../src/dos/input.c)
reports the resulting absolute byte position in DX:AX with CF clear.
The position belongs to the shared input stream, including saved aliases
after close or replacement of the original slot.

| Condition in check order | CF set, AX | Host operation |
|---|---:|---|
| AH=42h with AL other than 1 | 1 | None |
| BX outside the table, closed or not an input alias | 6 | None |
| No seek support, invalid position, overflow or handler failure | 25 decimal | No read or emulated discard |

Preserve DX on failure. Preserve all other registers and flags except AX,
successful DX and CF. One returning INT consumes one unit. Ignore guest
memory, including PSP slot bytes. Validate current and destination in
0..7FFFFFFFh before addition. Never open a guest-supplied pathname.
See the [stream boundary decision](../decisions/0036-relative-input.md)
and [regression probe](../../tests/fixtures/test-seek-stdin.asm).

### A rewind does not renew the budget

A successful signed rewind can reread exactly the same data. A read, a
seek and a taken jump debit the same cumulative instruction allowance.
A negative displacement is valid even if the next read matches the last
one byte for byte. Do not infer EOF or change guest flags based on input
progress. The [full-record experiment](../research/msdos-2.md#find-with-a-full-record)
shows when the interpreter limit rather than the guest returns to the CLI.

## Counted stdin

INT 21h/AH=3Fh checks all 16 bits of BX before considering CX or DS:DX. Only an open input alias succeeds. Closed, opaque, output and out-of-range handles return AX=6 with CF set before memory or stdin access. For an input alias, CX=0 returns AX=0 with CF clear without looking up the address or testing the stream for EOF.

For positive CX, borrow the **entire writable range** at live DS:DX with `guest_borrow_mut`. The last byte may be at `FFFFh`, but no byte may wrap or fall outside the mapping. Failure stops with `invalid DOS read buffer` before touching the destination or consuming input, even at EOF.

Pass that span to `host_read_stdin` once. POSIX uses `read(STDIN_FILENO, …)`, retrying only `-1` with `EINTR`. AmigaDOS `Input()` supplies the current process’s input handle. A missing handle returns −1 without reading. Otherwise issue one `Read` into the span and return its signed `LONG` unchanged. Unlike the program loader, neither adapter tries to fill the buffer or closes the inherited stream.

On success return the actual count in AX and clear CF. A short read changes only that prefix; zero means EOF for this positive request. No byte translation, terminator or padding. All returning paths preserve other registers and FLAGS bits and resume after the INT with the same budget (one unit for the INT). **Supply finite input:** the budget cannot interrupt a blocked read.

A negative count or one above CX stops with `standard input read failed`. A pending [host break](#amiga-shell-break) takes priority on return from the read. Otherwise both fatal paths leave the CPU reply uncommitted and report status 10, the original INT IP and value `3F`. After host I/O, neither consumption nor writes to the borrowed span can be undone. See [decision 0022](../decisions/0022-counted-stdin.md).

## Counted stdout

INT 21h/AH=40h checks the full `BX` first. Any open alias of the original output stream selects stdout. Any other handle returns `AX=0006h` with CF set, even for an empty or invalid buffer. No buffer is accessed and the guest resumes.

For stdout, zero `CX` requires no address lookup, even for unmapped `DS:DX`. Otherwise borrow exactly `CX` read-only bytes at `DS:DX` through [guest memory](guest-memory.md#one-translation-for-every-access). The exclusive offset end may be `10000h`. An invalid range stops execution with `DOS write exceeds COM segment`, status 10, the INT's IP and value `40h`, without emitting any bytes from that call.

A nonempty valid range goes to `host_write` once (`Write(Output(), …)` on AmigaDOS), without scanning for `$` or NUL or adding a terminator. Zero length skips the host call. Success returns `AX=CX` and clears CF. Both returning paths preserve all other registers and flags. A host failure stops execution with `console write failed` (status 10); a prefix may already have been written. See [why there is no retry or short count](../decisions/0005-counted-stdout.md).

## Directional byte copies

MOVSW (A5) and REP MOVSW (F3 A5) use the same copy and restart rules
with one checked little-endian word per unit. Read the entire source before
writing ES:DI. A fault leaves that word, SI, DI and CX intact. Successful
iterations move both offsets by two according to DF.

`MOVSB` reads one byte at DS:SI, writes it at ES:DI, then advances both offsets by one if DF is clear or decrements them if set. DS and ES are independent inputs to translation, initially equal in a COM run. Each offset wraps independently between `FFFFh` and `0000h`; no word straddles the boundary. Bare `MOVSB` ignores CX and leaves it unchanged. `REP MOVSB` decodes once. While CX is nonzero, it performs the checked read and write, then decrements the full 16-bit CX regardless of ZF. Overlapping copies see earlier writes even when DS and ES differ. Neither form changes flags. Subsequent instruction fetches see the copied bytes.

If the source read or destination write fails, `CPU_MEMORY` leaves IP at the instruction start. The failed attempt costs one unit but does not change memory, SI, DI or CX. Earlier repeat iterations remain committed.

## Directional byte stores

Bare `STOSB` (`AA`) writes AL, the low byte of AX, to the current ES:DI. It reads no source memory and runs once even with CX=0. Only after the checked write succeeds does DI increase by one if DF is clear or decrease by one if set. IP advances by one independently of DI; both wrap to 16 bits. All other registers, including AX, SI, CX and the entire FLAGS word, are preserved. A later fetch sees the stored byte even through a CS alias.

Fetching `AA` costs one unit. An unmapped destination gives `CPU_MEMORY` at `AA` without changing DI or memory; an earlier ES load stays committed. No follower or next opcode is required. If the store spends the last unit, `CPU_BUDGET` occurs after the store, before the next fetch.

`REP STOSB` (`F3 AA`) repeats that checked store while the full 16-bit CX is nonzero, regardless of ZF. Each successful write advances DI in the direction selected by DF and decrements CX. There is no range preflight. DS:SI need not be mapped. AX, SI, all segments, unrelated registers and the entire FLAGS word stay unchanged. `F2 AA`, `F2 AB` and segment overrides on stores remain unsupported.

`STOSW` (`AB`) stores AX little-endian at ES:DI and advances DI by two or subtracts two when DF is set. Odd words are valid. A word at `FFFEh` can succeed and then DI wraps to zero with DF clear. A word at `FFFFh` or a short mapping faults before either byte changes. `REP STOSW` (`F3 AB`) charges one unit per attempted word, or one unit for zero CX with no access. Each completed word commits DI and decrements CX. A fault or budget stop retains prior progress and restores IP to the prefix.

## Directional byte scans

Bare `SCASB` (`AE`) compares AL minus one checked ES:DI byte regardless of CX or incoming ZF. Replace CF, PF, AF, ZF, SF and OF, preserving the remaining flags, AX, CX and memory. DI advances by one with DF clear or retreats by one with DF set, wrapping at 16 bits. Success advances IP by one. An inaccessible byte leaves IP, DI and flags intact. Either attempt costs one unit. Segment overrides are unsupported.

Bare SCASW (AF) subtracts the checked ES:DI word from AX for flags only,
then steps DI by two according to DF. CX is untouched.

`REPE SCASW` (`F3 AF`) compares AX with one checked ES:DI word per attempt. Zero CX skips data and preserves FLAGS and DI. Otherwise ignore incoming ZF, decrement CX after each complete comparison and stop on inequality or zero remaining count. DI wraps by ±2 after success. An incomplete word or offset `FFFFh` faults before updating flags or indices for that attempt. Budget exhaustion between words and data faults restart at the prefix with completed comparisons retained. `F2 AF` remains unsupported.

`REPE SCASB` (`F3 AE`) scans while bytes equal AL. `REPNE SCASB` (`F2 AE`, also `REPNZ SCASB`) scans while they differ. Both start at the live ES:DI. Zero CX costs one unit and advances IP by two without reading data or changing FLAGS or DI. With nonzero CX, compare the first byte regardless of incoming ZF. Read one checked byte per attempt, without preflighting the range. No DS:SI read or memory write occurs.

After each successful read, set CF, PF, AF, ZF, SF and OF as for byte `CMP AL,[ES:DI]` (AL minus the byte). Preserve every other FLAGS bit. Advance DI by +1 with DF clear or −1 with DF set, wrapping to 16 bits, and decrement the full 16-bit CX. Stop on CX exhaustion, a mismatch for REPE or a match for REPNE. The stopping byte counts, even at the mapping limit. The last comparison supplies the flags, not the count test. AX, SI, all segments and unrelated registers are unchanged.

For example, after loading ES from PSP:002Ch, AL=0, DI=4, CX=13 and DF clear find the [program path](#dos-environment) terminator in 11 comparisons. DI is then `000Fh`, CX=2 and ZF set. Zero is an ordinary search byte; recognising a double NUL is up to the guest.

## Repeat decoding

Fetch the prefix and follower separately through CS:IP, wrapping between bytes. `F2` accepts only `AE`; `F3` accepts `A4`, `A5`, `A6`, `AA`, `AB`, `AE` and `AF`. Even with CX=0, a missing follower gives `CPU_FETCH` and a wrong one (including zero just past EOF) gives `CPU_UNSUPPORTED` reporting the first prefix. Both leave IP at that prefix without touching data. A valid empty repeat advances past the follower without accessing data or changing indices or FLAGS.

Decode once per repeat, even if the writes replace the instruction itself. Later fetches see those writes through any alias. No prefix state survives a stop: a new `cpu_run` decodes the current bytes. See [execution bounds](#execution-bounds) for partial progress.

## Byte table lookup

Bare `XLAT` (`D7`) reads one byte at DS:[(BX + unsigned AL) mod 65536] using the original AL. Only the offset wraps. The checked data read uses the same policy as LODSB, including mapped RAM priority and the selected display or DOS firmware substitutes. On success replace AL, preserve AH and all other registers and FLAGS, and advance IP by one with 16-bit wrap. DF has no effect on the lookup.

Charge one unit after fetching D7h. An unmapped operand gives `CPU_MEMORY` at the original IP with all state intact. No guest byte is written. Segment, LOCK and repeat prefixes remain unsupported at the prefix.

## Directional loads

Bare `LODSB` (`AC`) and `LODSW` (`AD`) read DS:SI. `ES:LODSB` (`26 AC`), `ES:LODSW` (`26 AD`) and `SS:LODSB` (`36 AC`) read the live ES:SI or SS:SI instead, for this instruction alone. The SS form does not use SP or touch the stack pointer. All byte forms replace AL and preserve AH. `LODSW` replaces AX with a little-endian word, even at an odd offset. The high byte is always at SI+1.

For `CS:LODSB` (`2E AC`), fetch both instruction bytes through the strict CS:IP path. Use live CS and the original SI for one checked data byte under the active data policy. A synthetic display byte may supply AL when enabled, but it cannot supply either instruction byte. No ModR/M follows. The next bare load uses DS again. The CS override also retains its [explicit memory forms](#reading-segment-registers).

Only after a successful read, add the width to SI if DF is clear or subtract it if set, wrapping to 16 bits. Every load executes once, even with CX=0. Apart from IP, AL/AX and SI, all registers, FLAGS and memory are unchanged.

Fetch `26`, `2E` or `36` and its follower as separate bytes through CS, so `CS:FFFF` can be followed by `CS:0000`. A missing follower gives `CPU_FETCH`. `36` accepts [word INC](#ss-word-increment) (`FF /0`, memory only), [word DEC](#ss-word-decrement) (`FF /1`, memory only), [byte TEST](#register-immediate-test) (`F6 /0`, memory only), [immediate word stores](#immediate-word-stores) (`C7 /0`, memory only), [PUSH CS](#saving-cs) (`0E`), [word PUSH](#pushing-a-register-or-memory-word) (`FF /6`, memory only), `AC`, [unsigned word division](#unsigned-word-division) (`F7 /6`, memory only), [word subtraction](#ss-word-subtraction) (`2B /r`, memory only), [word comparisons](#ss-word-comparison) (`3B /r`, `81 /7` and `83 /7`, memory only), memory forms of `89 /r`, `8C /2` and `8C /3` and [direct AL and AX transfers](#direct-ax-moves) (`A0`, `A1`, `A3`); `26` also accepts `AD`, [ES comparisons](#es-comparisons), [word addition](#es-word-addition), [word addition with carry](#add-with-carry), [word subtraction](#es-word-subtraction), [byte increment](#es-byte-increment), [word adjustment](#es-word-adjustment), [word shift by one](#es-word-shift-by-one), [immediate byte TEST](#register-immediate-test) and [byte masks](#es-byte-masks). Other followers, including `2E AD`, `36 AD`, any of these overrides on `A4` and another prefix, give `CPU_UNSUPPORTED` reporting the first prefix before any data access. Repeated loads remain unsupported at the first prefix.

A missing source byte, including the high byte of a word starting at `FFFFh`, gives `CPU_MEMORY`. Never fall back to DS if CS:SI, ES:SI or SS:SI is unmapped. All faults preserve state at the original IP (the prefix for `26 AC`, `26 AD`, `2E AC` or `36 AC`). Fetching the first byte pays for the entire instruction, even on a later fault. An unmapped first byte gives `CPU_FETCH` without a charge.

## ES byte addition

`26 02 /r` adds one byte from ES memory to the selected low or high byte
register. Resolve the effective offset with 16-bit wrap, including BP forms,
and read through `guest_data8` under the active data policy. Offset FFFFh
needs only one byte. The source stays read-only. Ignore incoming carry and
set CF, PF, AF, ZF, SF and OF from the byte sum. Preserve the sibling byte
and all other flags. A failed fetch or read leaves IP at the prefix with
registers and flags intact. Success costs one unit. Register sources and
chained prefixes remain unsupported.

## ES word addition

`26 03 /r` adds a checked ES memory word to the word register selected by ModR/M. For `26 03 44 1E`, add the word at ES:[SI+1Eh] to AX. Calculate the address before writing the result, even when BX, BP, SI or DI supplies both the address and the destination. Use ES for BP forms and the same data policy as `26 8B`. The source stays read-only. The reverse form `26 01` still requires writable RAM.

Read both bytes before changing the register or FLAGS. Odd offsets and FFFEh work when fully mapped. A partial word or a word at FFFFh gives `CPU_MEMORY`. A missing ModR/M or displacement gives `CPU_FETCH`. Register sources give `CPU_UNSUPPORTED` reporting `26`. All faults restore the prefix IP and preserve operands and flags.

Ignore incoming carry. Store the low 16 bits of the sum and set CF, PF, AF, ZF, SF and OF using the full sum and low-byte parity. Preserve every other flag and register except IP. Charge one unit including the prefix.

## ES word subtraction

`26 2B /r` subtracts a checked ES word from the selected word register. Decode the complete displacement and reject register sources at the prefix. Use the original effective address even when the destination supplies BX or BP. Read through ES for both, using the same data policy as `26 8B` and `26 0B`. Odd offsets and FFFEh are valid if both bytes map. An incomplete source or a word at FFFFh gives `CPU_MEMORY`. Truncated encodings give `CPU_FETCH`. Faults preserve all registers, flags and memory at the prefix IP.

Store the low 16 bits of register minus source, ignoring incoming carry. Set CF, PF, AF, ZF, SF and OF as for word SUB. Preserve all other flags, the source and other registers. Charge one unit for the entire instruction.

## ES word shift by one

`26 D1 /4` shifts a memory word left by exactly one through ES, independent of CL. For `26 D1 67 0E`, add signed disp8 0Eh to BX and use ES for the word. BP-based forms also use ES. The effective offset wraps to 16 bits. Validate both writable RAM bytes together before changing either byte or FLAGS. Mapped odd words and FFFEh work. FFFFh, a missing byte or a synthetic display or firmware date source gives `CPU_MEMORY`.

Use the [register shift](#word-shifts-by-cl) calculation with count one. Store the low 16 bits, set CF to the old sign bit, set OF when the sign changes, derive SF and ZF from the word and PF from its low byte. Clear undefined AF by convention. Preserve the other flags and all general and segment registers.

Fetch the complete ModR/M and displacement before rejecting register operands and other extensions. Missing bytes give `CPU_FETCH`. Unsupported forms report `26`. Charge one unit for the prefixed instruction. Faults preserve the original prefix IP, registers, flags and memory. Bare `D1` memory shifts and prefixed CL and immediate shifts remain unsupported.

## SS word increment

`36 FF /0` adds one modulo 65,536 to a word through live SS, including
direct offsets and BX. It shares the checked RAM path and fault rules
of [SS DEC](#ss-word-decrement). Decode the whole displacement first,
read both bytes and commit the full word before setting flags. A word
may overlap its own displacement. A partial mapping, FFFFh or synthetic
display or date data faults without modifying the low byte or FLAGS.

Preserve CF and unrelated flags. Set OF only for 7FFFh becoming 8000h
and AF when the old low nibble is Fh. Use the resulting word for SF and
ZF and its low byte for even parity. FFFFh becomes zero. At SS:7A12h,
0000h becomes 0001h and FLAGS 0206h becomes 0202h. One unit advances IP
by 3–5 bytes on success. Register forms and SS FF fields other than
INC, DEC and PUSH give `CPU_UNSUPPORTED` at the prefix after full decode.

## SS word decrement

`36 FF /1` subtracts one from a checked word through live SS. Decode the
complete effective address before rejecting register operands or unsupported
fields. The SS PUSH form (`/6`) retains its separate stack operation.
All 24 memory forms use the same RAM checks as [ES DEC](#es-word-adjustment).
Read the original word and commit both little-endian bytes before changing
flags, even when the destination overlaps the displacement. Preserve CF
and unrelated flags. Set OF for 8000h to 7FFFh, AF on borrow from bit 4,
SF and ZF from the word and PF from low-byte parity. Zero becomes FFFFh.

A mapped odd word or FFFEh works. FFFFh, a partial mapping or synthetic
display or date data gives `CPU_MEMORY`. Truncation gives `CPU_FETCH`.
Faults preserve FLAGS, registers and memory at the prefix IP. A single
unit covers the instruction, advancing IP by 3–5 bytes on success.

## ES word adjustment

`26 FF /0` increments and `26 FF /1` decrements a memory word through live ES. DEC changes zero to `FFFFh` with SF set and sets OF only on `8000h` to `7FFFh`. The same checked RAM path handles bare word INC and DEC. Decode the full displacement before validating the form. Use ES even for BP. The effective offset wraps to 16 bits, but both little-endian bytes must fit. A mapped word at FFFEh works. A word at FFFFh, a partial mapping or a synthetic display or date operand gives `CPU_MEMORY` without updating either byte or FLAGS.

Store the result modulo 65536 before setting OF, SF, ZF, AF and low-byte PF. Preserve CF and every other flag. One budget unit includes the prefix. A missing encoding byte gives `CPU_FETCH`. Register forms and memory extensions other than INC, DEC, near CALL (`/2`) and PUSH (`/6`) give `CPU_UNSUPPORTED` reporting `26`. Faults restore the prefix IP and preserve registers, flags and guest memory.

## ES byte increment and decrement

`26 FE /0` increments and `26 FE /1` decrements one checked byte through ES.
Both accept all 24 memory forms, including BP addresses. Decode the entire
address before rejecting registers or fields /2 through /7. Check that the
byte is writable before changing it or FLAGS. Odd offsets and FFFFh work
when mapped. Synthetic display and date reads grant no write permission.

Use the same arithmetic as bare INC and DEC. Preserve CF and non-arithmetic
flags. Update PF, AF, ZF, SF and OF, leaving all registers except IP intact.
Decrementing 01h gives zero with ZF set.
00h becomes FFh and 80h becomes 7Fh with OF set only in the latter case.

The whole instruction costs one unit. Truncated code gives `CPU_FETCH`,
unmapped data gives `CPU_MEMORY` and invalid forms report `CPU_UNSUPPORTED`
at 26h. Faults preserve the prefix IP, registers, FLAGS and guest bytes.

## ES byte masks

`26 80 /4 ib` ANDs a byte through ES with an immediate. `26 80 /1 ib` ORs it. Both require memory and use ES even with BP. Fetch the entire displacement and immediate before checking the form. Validate one writable RAM byte before changing it, including on a no-op mask. Display and firmware substitutes cannot supply writable storage. Commit the byte first, then set SF, ZF and low-byte parity, clear CF, OF and AF and preserve other flags. One byte at FFFFh fits. Charge one unit and restore the prefix IP on failure.

## SS word subtraction

`36 2B /r` subtracts a word at SS from the selected word register. Decode
the entire memory address using the original registers before reading both
bytes through the checked data path. A register source gives `CPU_UNSUPPORTED`,
an incomplete instruction gives `CPU_FETCH` and an inaccessible word or
offset FFFFh gives `CPU_MEMORY`. Each fault restores IP to the prefix and
preserves registers, flags and memory.

One budget unit covers the prefix and subtraction. Store the low 16 bits,
ignore incoming carry and update CF, PF, AF, ZF, SF and OF. Preserve the
source and all other flags. For `36 2B 06 84 7B` with AX and SS:7B84h both
45C8h, AX becomes zero and FLAGS changes from 0202h to 0246h.

## SS word comparison

`36 3B /r` compares the selected 16-bit register against a checked SS word.
Decode the entire effective address before the read, including when the
compared register also supplies the address. The shared ES and SS word
source path uses the active guest data policy. Compute register minus word
without incoming carry. Only CF, PF, AF, ZF, SF and OF change besides IP.
For `36 3B 17 72 07`, DX=0 and SS:[BX]=000Ah set CF, so the following JB
branches forward seven bytes from its fall-through address.

An incomplete ModR/M or displacement gives `CPU_FETCH`. A partial word
or FFFFh gives `CPU_MEMORY` before changing flags. Register operands
give `CPU_UNSUPPORTED` at the prefix. Each attempt costs one unit once
the prefix is fetched. Faults restore the prefix IP and preserve both
operands. A successful comparison advances IP by three to five bytes.

The SS and ES overrides share the immediate word comparison path. For all
24 memory forms, `36 81 /7 iw` and `36 83 /7 ib` select SS even when the
default would be DS. Fetch the displacement and immediate through CS before
checking the form or reading the operand. Opcode `81` consumes the entire
little-endian word (0080h stays 0080h). Opcode `83` sign-extends the low
byte (80h becomes FF80h). Subtract the immediate from the checked word
for CF, PF, AF, ZF, SF and OF, ignoring incoming carry. Preserve the source,
other FLAGS and all registers except IP. A successful comparison costs one
unit including the prefix. A short displacement or immediate gives
`CPU_FETCH`. An incomplete source gives `CPU_MEMORY`. Both restore IP to
the prefix with FLAGS intact. Register operands, other group fields and
`36 80` and `36 82` remain unsupported. A full immediate advances IP by 5–7 bytes on success. Odd source words and FFFEh work. A word at FFFFh faults even with a mapped linear continuation.

## ES comparisons

The ES prefix also permits memory-only ADD m16,r16 (01), MOV m16,r16 (89),
MOV r8,m8 (8A), MOV m16,imm16 (C7 /0) and LES (C4). Use ES even for BP
addressing. LES reads both words through the original ES before committing.

`26 80 /7 ib` compares a byte in ES with the full unsigned immediate byte. `26 81 /7 iw` compares a memory word with an immediate word. `26 83 /7 ib` compares the same checked word with a signed byte extended to 16 bits (7Fh, 80h and FFh become 007Fh, FF80h and FFFFh). Compute memory minus the extended value, ignoring incoming CF. For `26 83 7F 14 00`, a zero word at ES:[BX+14h] sets ZF and PF, clears CF, AF, SF and OF and makes the next JZ branch. `26 38 /r` compares a memory byte with the byte register selected by the reg field (AL through BH). For memory operands, `26 39 /r` compares a checked ES word with the selected word register, using **memory minus register** and ignoring incoming carry. For example, `26 39 47 0C` compares ES:[BX+0Ch] with AX. Zero minus one sets CF and SF and clears OF, so a following JL branches. Read through live ES instead of DS or BP-based SS for this operand only. Set CF, PF, AF, ZF, SF and OF for **memory minus source** at the encoded width for these forms. `26 3A /r` computes **register minus memory** for bytes. `26 3B /r` compares a word register with a checked ES memory word in the same order, ignoring incoming carry. Use the [ES word subtraction](#es-word-subtraction) read policy, including odd BP offsets, and charge one unit for the whole instruction. Only `26 39` among these comparisons accepts register-only ModR/M. A missing displacement gives `CPU_FETCH`, and a partial word or a source at FFFFh gives `CPU_MEMORY`. Faults restore the prefix IP and preserve FLAGS. On success only the six arithmetic flags and IP can change. Both operands remain intact.

With `26 39` and mod=11, compare the r/m word register minus the reg word
register. The ES prefix is redundant. No data address is translated. All 64
pairs preserve the operands, segments, memory and non-arithmetic flags. At
`26 39 C2 73 03`, DX=2002h minus AX=2000h clears carry so JAE skips three
bytes. One unit advances IP by three. A missing ModR/M gives `CPU_FETCH`
at the prefix. Prefix chains remain unsupported.

Fetch ModR/M, any displacement and (for `80`, `81` and `83`) the full immediate through CS before checking the form. A missing byte or a word starting at `FFFFh` gives `CPU_FETCH`. Reject register forms except `26 39`, `80` fields outside `/1`, `/4`, `/7` and `81` or `83` fields other than `/7` with `CPU_UNSUPPORTED` reporting `26`, before reading data. `26 29` remains unsupported.

The effective offset wraps to 16 bits. A byte at `FFFFh` fits; a word there or any unmapped operand gives `CPU_MEMORY` without trying another segment. Fetching `26` costs one unit even on a later fault. Faults leave state unchanged at the prefix; retries decode afresh. Exact exhaustion on success stops after the full instruction.

## Load flags into AH

Bare `LAHF` (`9F`) replaces AH with `(FLAGS & 00D5h) | 02h`.
Bits 7 through 0 read SF, ZF, zero, AF, zero, PF, one and CF.
The reserved bits in AH are fixed even if the corresponding guest FLAGS
bits differ. Preserve AL, all 16 FLAGS bits and every other register.
The instruction performs no stack or data access.

One successful opcode fetch costs one unit. Advance IP by one with 16-bit
wrap. No follower is required. With zero budget leave IP and AX untouched.
A later fetch fault leaves the completed load intact. Prefixes remain unsupported.

## Store AH into flags

Bare `SAHF` (`9E`) copies AH bits 7, 6, 4, 2 and 0 to SF, ZF, AF, PF and CF
respectively. Ignore AH bits 5, 3 and 1. Keep every other guest FLAGS bit,
including OF, DF, IF and any reserved bits, exactly as it was. AX, all
other registers and guest memory stay intact. For example, saving CF and ZF
with [LAHF](#load-flags-into-ah), adding one to AL=7Fh and executing SAHF
restores carry and zero while retaining the addition’s signed overflow.

Fetch only the opcode, spend one unit and advance IP by one, wrapping from
FFFFh to zero. Zero budget leaves the CPU untouched. A later fetch fault
preserves the completed flag update. No stack or data access is needed.
SAHF rejects prefixes. [POPF](#es-and-flags-stack-operations) restores the full set of live flags from the stack.

## Set carry

Unprefixed `STC` (`F9`) sets guest CF to 1 even if already set. It preserves the other 15 FLAGS bits, including reserved bits, and all general and segment registers. It accesses no data or stack. The next `JC`, `JNC` or [ADC](#add-with-carry) sees the set carry immediately. Unprefixed `CMC` (`F5`) toggles only CF and has the same one-byte cost and fault behavior. Two consecutive complements restore the original FLAGS. Unprefixed `CLC` (`F8`) clears only CF, including when already clear. All three reject prefixes.

The single opcode fetch costs one unit and advances IP by one, wrapping at `FFFFh`. No following byte is required. Spending the last unit gives `CPU_BUDGET` past `STC`; with budget left, an unmapped next opcode gives `CPU_FETCH` there without another charge. Neither stop nor a later instruction fault undoes the carry.

## Guest interrupt flag

Unprefixed `CLI` (`FA`) clears IF (FLAGS bit 9, `0200h`); `STI` (`FB`) sets it immediately. Preserve the other 15 bits, including reserved bits, DF and CF. Even if IF already has the requested value, the opcode costs one unit and advances IP by one with 16-bit wrap. No other register, segment or guest byte changes. No operand, stack or following byte is needed. Exact exhaustion stops at the next IP with IF updated.

`CLI; INT 21h` still returns `CPU_INT` at the end of `CD 21`. Likewise an `INT` after `STI` runs on its own unit, even across a budget stop. Interception does not push a frame or change IF. There is [no external interrupt delivery or STI shadow](../decisions/0020-guest-interrupt-flag.md), and neither instruction affects the host.

## Add with carry

Unprefixed `11 /r` adds a word register and incoming CF to a register or RAM word. In `11 16 A8 13` the source is DX and the destination is DS:13A8h. With DX, CF and the word all zero the result stays zero with ZF and PF set. Read the whole original RAM word before calculating flags. The stable checked map guarantees the same two bytes for writeback. An odd BP destination uses SS even when BP is also the source. Preserve the register source on memory forms.

`13 /r` adds a register or checked data word to the word register in the ModR/M reg field with incoming carry. Resolve the effective address before replacing an aliased register. Memory sources follow the data-read policy and remain unchanged. `10` is register-only.

Unprefixed `12 /r` adds a byte register or checked memory byte and incoming CF to the selected byte register. Decode the entire displacement, read both original operands and sample CF before changing flags or writing the byte. For example, `12 FB` adds BL and carry to BH while preserving BL. A source addressed by BX uses the original BX even when BL or BH changes. BP selects SS, other memory forms use DS and the normal data-read policy applies. A missing displacement gives `CPU_FETCH` before a missing source can give `CPU_MEMORY`. Faults restore the opcode IP and preserve all registers, FLAGS and memory. Success costs one unit and preserves the sibling byte and source memory. CF follows the full sum, OF and AF use the original operands and the sum, SF and ZF use the low byte and PF reflects its even parity.

`80 /2 ib` uses an immediate
byte and a byte register (including AH through BH) or a checked memory byte.
`83 /2 ib` sign-extends the immediate to a word for a register or memory word.
Bare BP-based addresses use SS and other bare addresses use DS. Sample both operands
and incoming CF before writing. A byte destination preserves its sibling.

`26 13 /r` accepts only a memory source. Use live ES even for BP addressing.
Decode the full displacement before the checked word read. Use the original
registers to form the offset even if the destination also supplies the base.
At `26 13 57 0E`, BX=`05EEh` selects ES:05FCh. DX=0 plus `25DEh`
with CF clear gives DX=`25DEh`. A mapped odd word or a complete word at
`FFFEh` works. At `FFFFh` or on a missing byte, return `CPU_MEMORY`.
A short encoding gives `CPU_FETCH`. A register source gives `CPU_UNSUPPORTED`
at `26`. All three faults preserve the prefix IP, registers, flags and memory.
Charge one unit for the prefixed instruction. The source uses the same
read-only data policy as [ES word addition](#es-word-addition).

Store the low 8 or 16 bits of destination + source + incoming CF. CF reports
carry from the top bit, AF carry from bit 3 and OF signed overflow at that
width. SF and ZF use the stored result. PF checks even parity of its low
byte. Other flags are preserved.

Each form costs one unit on opcode fetch. Fetch all displacement and
immediate bytes before reading data. Truncation gives `CPU_FETCH`. A memory
form of `10` is unsupported. Segment overrides on `11` remain unsupported. Unmapped byte or word operands give `CPU_MEMORY`
with the original IP, flags and operands intact. A byte fits at `FFFFh`.
A word there faults. `81 /2` remains unsupported.

Before changing flags, an ADC memory destination must pass the strict RAM
read for its full width. [Unavailable display geometry](guest-memory.md#unavailable-display-geometry)
can supply a comparison operand but cannot back a read-modify-write.

## Byte register rotate right through carry by one

Bare register `RCR r8,1` (`D0 /3`, `D0 D8`–`D0 DF`) shifts the original byte
right once. Insert the incoming CF at bit 7 and put old bit 0 into CF.
OF is the XOR of result bits 7 and 6. The [word form](#word-shifts-by-cl)
uses the same helper with a 16-bit width. Preserve all remaining FLAGS,
including SF, ZF, PF and AF. Preserve the sibling byte and memory. CL never
supplies a count, even when CL or CH is selected.

For `D0 DC` with AH=00h and CF clear, AH remains zero and OF and CF clear.
FLAGS=0206h stays 0206h even though the byte is zero. FLAGS=0246h stays
0246h as well. Fetch the entire addressing encoding through CS before
rejecting memory forms. A missing byte yields `CPU_FETCH`, an unsupported
form yields `CPU_UNSUPPORTED`. Both preserve the opcode IP and CPU state.
A fetched instruction costs one unit and advances IP by two on success
with 16-bit wrap.

## Word register rotates by one

Bare `D1 /0` (ROL) and `D1 /1` (ROR) rotate a word once in any general
register, including SP and CX. Both ignore CL and the incoming carry.
ROL copies old bit 15 into result bit 0 and CF. OF is result bit 15 XOR CF.
ROR copies old bit 0 into result bit 15 and CF. OF is result bit 15 XOR
result bit 14. For either direction this is the change in the sign bit.
Preserve every other flag including AF, SF, ZF and PF, all other registers
and memory. With DI=0000h and FLAGS=0A06h, `D1 C7` leaves DI zero and
FLAGS=0206h. ZF stays clear.

Bare register `RCL r16,1` (`D1 /2`) shifts the word left by one, inserting
incoming CF at bit 0. Old bit 15 becomes CF. OF is the new sign XOR the
new CF. Only CF and OF change in FLAGS. All eight destinations, including
SP and CX, consume one unit and advance IP by two regardless of CL.

Decode all displacement bytes before rejecting a memory operand without
accessing data. Missing encoding bytes give `CPU_FETCH`, memory forms
give `CPU_UNSUPPORTED`. Both restore the opcode IP and leave state intact.
One unit covers the instruction, advancing IP by two modulo 65536 on
success. CL and immediate counts for these rotates remain unsupported.

## Byte register rotate left by one

Unprefixed `ROL r8,1` (`D0 /0`, register only) moves the original bit 7 into both bit 0 and CF. OF is the new bit 7 XOR CF, equivalently the original bits 6 and 7 XORed together. The old carry and CL do not supply any input to the rotation. When CL is the destination its original byte rotates once. Preserve the sibling byte, other registers, memory and every other flag including SF, ZF, PF and AF.

Decode the complete ModR/M and displacement through CS before rejecting a memory destination with `CPU_UNSUPPORTED`. A missing byte gives `CPU_FETCH`. Both faults restore the opcode IP and leave registers, flags and memory intact. One unit covers the instruction, including a fault after the opcode fetch. Success advances IP by two with 16-bit wrap.

## Byte register shift left by one

Bare `D0 /4` (`D0 E0`–`D0 E7`) shifts any byte register left once and
fills bit 0 with zero. CL never supplies a count, even for `SHL CL,1`.
Save the old bit 7 in CF. OF is CF XOR the new bit 7. Update SF, ZF
and even parity from the byte result and clear AF by interpreter policy.
Preserve the sibling byte, other registers, remaining flags and memory.
For BX=7E40h and FLAGS=0202h, `D0 E3` gives BX=7E80h and FLAGS=0A82h.

The [right shift](#byte-register-shift-right-by-one) shares the same
fetch, memory rejection, IP wrap and one-unit budget rules.

## Byte register shift right by one

Bare `D0 /5` shifts a byte register right by one with zero fill. The count is always one, even when CL is zero or CL itself is the destination. Copy bit 0 to CF and bit 7 to OF, clear AF, set ZF and PF from the result and clear SF. Preserve all other flags and the sibling byte. Two `D0 E9` instructions take CL from `C0h` through `60h` to `30h` without changing CH.

Decode the entire displacement before rejecting memory forms. The SHR encodings are `D0 E8`–`D0 EF`. [Register ROL](#byte-register-rotate-left-by-one) and [SHL](#byte-register-shift-left-by-one) also use D0h. A truncated encoding gives `CPU_FETCH`. Other forms give `CPU_UNSUPPORTED` at D0h. Both faults preserve registers, IP, flags and memory. Fetching the opcode costs one unit. Success advances IP by two modulo 65536.

## Byte shifts by CL

Bare `D2 /4` (SHL) and `D2 /5` (SHR) take a byte register and the full unsigned CL before writing. ModR/M selects AL, CL, DL, BL, AH, CH, DH or BH. Only the selected byte changes. For example, `D2 E8` with AX=0010h and CX=2204h gives AX=0001h and leaves CX intact. `SHR CL,CL` uses the original CL as both input and count.

CL=0 preserves the destination and every FLAGS bit. Otherwise shift with zero fill. Counts 8 through 255 give zero, including 32. For SHR at counts 1–8, CF is original bit CL−1. For SHL it is original bit 8−CL. Counts above eight clear CF. At count one, SHR takes OF from original bit 7 and SHL uses result bit 7 XOR CF. Larger counts clear OF under the [shift policy](../decisions/0019-word-shifts-by-cl.md). Clear AF for nonzero counts and update PF, ZF and SF from the resulting byte. Preserve all other flags.

Decode ModR/M and the full displacement before rejecting memory operands or any other extension without reading data. A short encoding returns `CPU_FETCH`. Rejected forms return `CPU_UNSUPPORTED` reporting D2h. Faults preserve the original IP, FLAGS, registers and memory. A fetched opcode costs one unit regardless of count. Success advances IP by two with 16-bit wrap.

## Word shifts by CL

Unprefixed `C1 /4 ib` with register addressing adds the 80186 guest encoding for SHL r16,imm8. Apply the same full eight-bit count and flag rules below with the immediate in place of CL. This keeps count 32 distinct from zero and leaves the Amiga 68000 baseline intact. Fetch the immediate after any displacement before rejecting memory or other extensions.

Unprefixed `D3 /4` (`SHL`, also `SAL`) and `D3 /5` (`SHR`) require `mod=11b`. Read the original word selected by r/m and all eight bits of the original CL before writing, even for `SHL CX,CL`. SP is data, not a stack access. Zero count preserves the operand and **every** FLAGS bit. Otherwise shift with zero fill, keeping the low 16 bits. Counts of 16 through 255 produce zero, including 32.

- CF is the last bit shifted out. For counts 1–16 use original bit `16 − CL` for SHL or `CL − 1` for SHR, numbering from bit zero. Above 16 clear CF.
- For CL=1, OF is result bit 15 XOR CF for SHL and original bit 15 for SHR. Clear OF for larger counts and AF for every nonzero count. See [decision 0019](../decisions/0019-word-shifts-by-cl.md) for the limits of this model.
- PF indicates even parity of the low byte, SF is bit 15 and ZF tests the entire word. Preserve all other FLAGS bits, including DF.

Fetch `D3`, ModR/M and any displacement through CS before testing the form, even with CL=0. Missing bytes give `CPU_FETCH`. Memory forms and other extensions give `CPU_UNSUPPORTED` reporting `D3` without operand access. Both faults preserve guest state at the opcode. Fetching `D3` pays one unit regardless of count or later decode failure. Success advances IP by two with 16-bit wrap; exact exhaustion stops there before another fetch.

Register `SAR r16,1` (`D1 /7`) uses one regardless of CL. Bare `SAR r16,CL`
(`D3 /7`) uses the original eight-bit CL even when writing CX. The same
fetch, budget and zero-count rules above apply. For positive counts, fill
from the original sign, rounding negative odd values toward negative infinity.
CF receives the last bit shifted out. At counts 16–255 the result is FFFFh
for negative inputs and zero otherwise, with CF equal to the original sign.
The interpreter sign-extends into an unsigned 32-bit value and caps the
shift at 16 once both outputs stabilize. OF clears for one and the model
clears undefined OF for larger counts and undefined AF for any positive
count. SF, ZF and PF follow the result as above. Preserve all other flags.

Unprefixed register `SHL r16,1` (`D1 /4`) and `SHR r16,1` (`D1 /5`) use the same single-bit result and flags independently of CL. Unprefixed `RCR r16,1` (`D1 /3`, register only) shifts the original word right, inserts incoming CF at bit 15 and copies old bit 0 to CF. OF is the XOR of result bits 15 and 14. Preserve all other FLAGS bits, including AF, PF, SF and ZF. Advance IP by two for one unit independent of CL. Decode any displacement before rejecting memory forms without data access. Other `D1` forms follow the same decode and rejection order as `D3`.

## DOS firmware date reads

DOS selects `GUEST_DOS_DATA` on each CPU entry. It retains the display policy and supplies [eight unavailable date bytes](guest-memory.md#unavailable-firmware-date) for checked byte operands. The [date probe](../../tests/fixtures/date.asm) compares each byte with ASCII zero, branches below and checks the byte again.

## Register immediate TEST

Unprefixed `F6 /0` tests a byte register (including AH through BH) or a checked byte at DS, or SS for BP addressing. Fetch the entire displacement and immediate before reading data. A truncated encoding gives `CPU_FETCH` and an unmapped byte gives `CPU_MEMORY` at the original IP with flags and operands intact. The display read policy applies. A mapped byte at `FFFFh` is valid. The byte AND sets SF, ZF and PF and clears CF, OF and AF. Neither operand changes.

`26 F6 /0 ib` selects ES and `36 F6 /0 ib` selects SS for all 24 memory forms,
including BP. Effective offsets wrap to 16 bits and a single byte at FFFFh
is valid. With BX=0045h, `36 F6 87 75 72 E0` reads SS:72BAh. The byte 58h
masked by E0h yields 40h, clearing ZF so JNE branches.
Decode the entire displacement before rejecting register forms and other fields with `CPU_UNSUPPORTED` at the prefix. For a valid form fetch the mask through CS before checking the source under the active data policy. Apply the same byte TEST flags as above. There is no write or writable borrow. Fetch and memory faults preserve the prefix IP, registers, FLAGS and memory. The prefix costs one unit for the whole instruction.

`26 F7 /0 iw` tests a word through ES, including BP-based addresses.
Decode the displacement and reject register forms and other group fields
before fetching the mask. Read both mask bytes through CS before reading
either operand byte through the checked word path. The effective offset
wraps to 16 bits. FFFEh fits a full segment and FFFFh faults. Apply the
word flags below without writing memory. On failure restore the prefix IP
and preserve FLAGS. The prefixed instruction costs one unit.

Unprefixed `TEST r/m16,imm16` (`F7 /0`) fetches the complete little-endian mask through CS before reading the register or checked word through DS (SS for BP addressing). A truncated displacement or mask gives `CPU_FETCH` even if the source is unmapped. A missing data byte gives `CPU_MEMORY`. Both faults restore the opcode IP and preserve registers, flags and memory. Success sets SF, ZF and PF from the word AND, clears CF, OF and AF, and preserves all other flags and both operands. The data read policy applies without a writable borrow.

## ES and FLAGS stack operations

Unprefixed `PUSH ES` (`06`), `POP ES` (`07`) and `PUSHF` (`9C`) use the checked word stack at SS. `PUSHF` writes the 8086 FLAGS image with bits 12–15 and bit 1 set and bits 3 and 5 clear. These instructions preserve live FLAGS. An invalid word leaves SP, ES and memory unchanged.

Bare `POPF` (`9D`) reads one checked word at the original SS:SP. It restores
the same live flags as [IRET](#interrupt-return): CF, PF, AF, ZF, SF, TF,
IF, DF and OF. The result is `(image & 0FD5h) | 0002h`. The high nibble in
a PUSHF image therefore clears on restore. TF can be read back without
triggering a trap.

One unit advances IP by one and SP by two modulo 65536. Other registers
and memory stay intact. Odd addresses are valid. A word at FFFEh can advance
SP to zero, but a word at FFFFh or a missing byte gives `CPU_MEMORY` at the
original IP with SP and FLAGS intact. Prefixes remain unsupported.

## Register complement

`NOT r16` (`F7 /2`, `mod=11b`) inverts all 16 bits of the register selected by r/m. The reg field is the `/2` opcode extension. SP is ordinary data; there is no stack access. Only the destination and IP change. The entire FLAGS word is preserved, including carry, even when the result is zero or negative.

## Register negation

`NEG r/m16` (`F7 /3`) replaces the word `x` selected by r/m with `0 − x` modulo 65,536. Unlike [NOT](#register-complement), it recomputes all six arithmetic flags, ignoring incoming carry. CF indicates a nonzero input, AF a nonzero low nibble of the input and OF the single input `8000h` (which remains `8000h`). SF is result bit 15, ZF tests the whole result for zero and PF indicates even parity of its low byte. All other FLAGS bits are preserved.

Bare word NEG accepts eight registers including SP and all 24 memory forms.
Decode the full address through CS using the original registers. BP-based
forms use SS, all others use DS. Effective offsets wrap at 16 bits. Read
a complete RAM word and commit its little-endian result before updating
FLAGS. This also covers a destination overlapping the displacement.
Synthetic display and firmware data cannot provide a writable operand.
Odd words and FFFEh work. FFFFh and partially mapped words give `CPU_MEMORY`
without a partial write. At BP=90E8h, `F7 5E F2` selects SS:90DAh and
maps FFE3h to 001Dh with carry set.

Fetching F7h costs one unit. Missing ModR/M or displacement bytes give
`CPU_FETCH` before operand access. Memory NOT (`F7 /2`) still gives
`CPU_UNSUPPORTED` after complete decode. Faults leave IP at F7h and
preserve registers, FLAGS and memory. Success advances IP by 2–4 bytes.
Bare `F6 /3` applies the same checked operation to a single byte, including
AH through BH. The sibling byte is preserved. The result wraps modulo 256,
SF uses bit 7 and OF is set only for 80h. CF is set for any nonzero input,
AF for a nonzero low nibble, ZF for zero and PF for even result parity.
FFFFh is a valid mapped byte. Fetch, budget and rollback rules match word
NEG. Prefixed NEG remains unsupported.

## Reading segment registers

## SS byte register loads

`36 8A /r` loads one checked SS byte into AL, CL, DL, BL, AH, CH, DH or BH.
Compute the effective offset before replacing either half of BX, even when
BX supplies the address. All memory forms select SS under the active data
policy. A byte at FFFFh fits. Preserve the sibling byte, remaining registers,
FLAGS and memory. A missing ModR/M or displacement gives `CPU_FETCH`, a
register source gives `CPU_UNSUPPORTED` and an unavailable byte gives
`CPU_MEMORY`. All three restore the prefix IP and leave the CPU intact.
One unit covers the prefix and instruction. Success advances IP by 3–5 bytes.

## SS word register loads

`36 8B /r` loads a word register through live SS. Decode the displacement and effective offset using the original registers, including when DI or BP is also the destination. The checked data read uses SS even for a direct offset or a non-BP base. Only after both bytes are available does the register change. FLAGS and memory stay intact. Truncation gives `CPU_FETCH`, a register source gives `CPU_UNSUPPORTED` and a partial word gives `CPU_MEMORY` at the prefix. The prefix and load use one budget unit together.

The memory forms of `36 88 /r` and `26 88 /r` store the selected byte register through SS and ES respectively. Decode the complete address using the original registers before taking the low or high byte from the ModR/M register field. The checked write accepts a mapped byte at FFFFh. Synthetic display or date reads grant no write access. A missing displacement gives `CPU_FETCH`, a register destination gives `CPU_UNSUPPORTED` and an unmapped byte gives `CPU_MEMORY`. Each fault leaves IP at the prefix with memory, registers and flags intact. Success costs one unit and changes only the addressed byte and IP.

`36 89 /r` stores the selected word register through SS for memory forms only. Decode the full displacement before the checked word write. Use the original registers for both the address and data. SP is stored unchanged without a stack adjustment. Success advances IP by the encoded length for one budget unit and preserves FLAGS and registers. Truncation gives `CPU_FETCH` and a short word or `FFFFh` gives `CPU_MEMORY` with both bytes intact at the prefix IP. Register forms give `CPU_UNSUPPORTED`.

`36 8E /0` loads ES and `36 8E /3` loads DS from a checked word through live SS.
Both accept all 24 memory addressing forms. For example, `36 8E 07` uses
SS:[BX] even though BX normally selects DS. Fetch the complete displacement
before rejecting register operands or other segment fields. Use the same
data policy as `26 8E /0`. Commit the destination only after both bytes
succeed. The loaded segment is checked on its next use. Preserve FLAGS, the
source and every other register. Charge one unit and restore the prefix IP
on failure. The ES override still accepts only `26 8E /0`.

The SS override accepts `36 8C /2` (SS) and `36 8C /3` (DS) for memory destinations only. Decode the complete address through CS, then store the selected segment value little-endian at SS:offset even for BX addressing. A missing ModR/M or displacement gives `CPU_FETCH`. Reject other fields and register forms before data access. An incomplete word or offset `FFFFh` gives `CPU_MEMORY` without writing either byte. Faults restore prefix IP. Success costs one unit and changes only IP and the destination word.

`26 8E /0` loads ES from a memory word through the original ES, even for BP addressing. Fetch the complete displacement before rejecting register sources or other segment fields. Use the same checked data read as `26 8B`. Only after both bytes succeed does ES change. The new segment needs mapping only on access. Preserve all flags and other registers. Charge one unit and restore the prefix IP on failure.

The ES override accepts `26 8C /0` (ES) and `26 8C /3` (DS) with memory destinations only. Decode the full displacement before rejecting other fields or registers. Store the selected segment value little-endian through ES even for BP addressing. Validate both bytes before writing. Preserve FLAGS and report faults at the prefix IP.

`MOV r/m16,Sreg` (`8C /r`) copies the segment value itself, not bytes at the address it names. The ModR/M reg field selects ES, CS, SS or DS (0–3). A register destination, including SP, needs no data access. A memory destination uses the normal DS or BP-based SS addressing rule regardless of the source. The instruction leaves FLAGS and all segment registers unchanged. Prefixed `8C` remains unsupported.

Fetching `8C` costs one unit. Decode the full ModR/M and displacement before rejecting fields 4–7: a missing encoding byte gives `CPU_FETCH`, a complete reserved encoding gives `CPU_UNSUPPORTED` at `8C` without touching the destination. An invalid destination word gives `CPU_MEMORY` without a partial write. All three faults leave IP at the opcode.

## Loading data segments

Unprefixed `MOV Sreg,r/m16` (`8E /r`) loads ES (reg field 0), [SS](#loading-the-stack-segment) (2) or DS (3). Read a general register, including SP, or a complete little-endian word through the **old** SS for BP-based addressing or DS otherwise, including direct disp16. Only then change the destination. Any 16-bit value is valid: [check the access, not the segment](../decisions/0012-data-segment-loads.md). Only the selected segment and IP change. Subsequent data operands, string operations and DOS buffers use the live registers, including across returning interrupts.

Fetching `8E` costs one unit. Decode ModR/M and any displacement through CS first (`CPU_FETCH` if truncated). Reject CS and fields 4–7 with `CPU_UNSUPPORTED` reporting `8E` before reading data. A bad source word gives `CPU_MEMORY`. All these faults leave IP at `8E` and preserve registers, FLAGS and memory. A fault using the new segment belongs to the later instruction and does not undo the load.

## Loading the stack segment

`MOV SS,r/m16` (`8E /2`) commits SS immediately, even when the value is unchanged or SS:SP is unmapped. It neither moves stack bytes nor changes SP or any FLAGS bit. `MOV SS,SP` reads the original SP as data. `MOV SS,[BP]` reads through the old SS; the next `[BP]` operand uses the new one. All pushes, pops, calls and returns use the live SS, including both words of a same-CS `RETF`. Only CS governs fetch and targets.

A following `MOV SP` is a separate instruction. Exact exhaustion after `MOV SS` leaves the new SS and old SP visible at the fall-through IP. The 8086's interrupt inhibition through the following instruction is [distinct from clearing IF](../decisions/0021-stack-segment-loads.md). With no asynchronous delivery or traps, the interpreter keeps no pending inhibition state. An immediate software `INT` still reaches the runtime without a stack access, even after `CLI`.

## Loading an offset and a data segment

Unprefixed `LES r16,m16:16` (`C4 /r`) and `LDS r16,m16:16` (`C5 /r`) read two little-endian words from memory: offset first, segment second. Compute the 16-bit effective offset with the original registers, even when replacing a base or index. Read both words through SS for BP-based addresses and the **old DS** otherwise, including direct disp16. Odd addresses work. All four bytes must be mapped in that same offset window: `FFFCh` is the last possible start.

Only after both reads succeed, load the offset into the general register selected by the reg field and the segment into ES (`LES`) or DS (`LDS`). SP is ordinary data. Apart from IP, nothing else changes, including FLAGS and memory. As with [MOV ES/DS](#loading-data-segments), the loaded values are neither normalised nor checked as an address. A later `MOVSB` through ES:DI or `LODSB` through DS:SI can fault without undoing the load. After `LDS DX,[saved]`, [AH=25h](#guest-interrupt-vectors) can copy even an unmapped DS:DX and `POP DS` still reads through SS.

The SS override selects the original SS for both `36 C4 /r` (LES) and `36 C5 /r` (LDS), regardless of the effective address. The ES override selects the original ES for `26 C4 /r` only. All three share the checked pointer reader. For example, `36 C4 7F 08` with BX=3FECh reads DI from SS:3FF4h and ES from SS:3FF6h. No stack operation occurs. An aliased BP, BX, SI or DI contributes its old value to the address. A mapped word at FFFCh followed by another at FFFEh succeeds. Starting at FFFDh would cross the segment boundary and fails even if the following linear byte is mapped.

For `36 C5 77 04`, BX=3FECh selects SS:3FF0h. With bytes `18 02 58 09` the instruction loads SI=0218h and DS=0958h, leaving ES, SS and BX intact. A following bare `LODSB` uses the new DS and SI. The override expires after the pointer read.

One unit covers the instruction including an optional override. Decode through CS first. A missing opcode after the override, missing ModR/M or truncated displacement gives `CPU_FETCH`. A register source (`mod=11b`) gives `CPU_UNSUPPORTED` without reading data. A missing source byte or offset straddle gives `CPU_MEMORY`. All three faults restore IP to the first byte and preserve registers, FLAGS and memory. Unsupported forms report the first byte. `26 C5` and prefix chains remain unsupported at the first prefix.

## Exchanging a register and memory

Unprefixed `86 /r` and `87 /r` exchange a byte or word register respectively
with the addressed RAM operand. Decode ModR/M and the complete displacement
through CS first. Compute the effective offset once from the original
registers, wrapping the sum to 16 bits. BP-based forms select SS and the
remaining forms use DS, including direct disp16. For `XCHG BH,[BX]`, store
the old BH at the address formed by the old BX before replacing BH. BL
stays intact. For `XCHG BP,[BP]`, the original BP supplies both the offset
and the word to store. Exchanging SP performs no stack adjustment.

Read the full operand from RAM, write the register value back at the same
address, then load the saved operand into the selected register. Synthetic
display and firmware reads cannot supply the operand. Odd offsets work.
A mapped byte at FFFFh is valid. A word at FFFFh or any missing data byte
gives `CPU_MEMORY`. A missing instruction byte or a disp16 starting at
FFFFh gives `CPU_FETCH`. Faults preserve the opcode IP, registers, FLAGS and
all guest bytes. The interpreter models no bus locking.

Each opcode costs one unit even on failure. Success preserves FLAGS and
advances IP by 2–4 bytes. A later fetch sees any exchanged code bytes and
cannot undo a completed exchange. Segment overrides, repeat prefixes and
`LOCK` remain unsupported at the prefix.

## Immediate word stores

Unprefixed `MOV m16,imm16` (`C7 /0`) fetches ModR/M, any displacement and the entire little-endian immediate through CS. As for `83 /2`, finish decoding before testing the form: a missing encoding byte or a word starting at `FFFFh` gives `CPU_FETCH` even for a rejected form. Reject `/1`–`/7` and register destinations with `CPU_UNSUPPORTED` reporting `C7` before accessing data. Unprefixed `MOV m8,imm8` (`C6 /0`) uses the same addressing and decode order with a one-byte immediate and one-byte destination, including at offset `FFFFh`.

Write the saved word without reading the destination. Use SS for BP-based addresses and DS otherwise, including direct disp16. The effective offset wraps to 16 bits; the word cannot wrap. Odd words work. Both bytes must fit or `CPU_MEMORY` leaves both untouched. A store can overlap its own immediate; the next fetch sees the new bytes even through an alias.

Fetching `C7` costs one unit, including on failure. Faults restore IP to `C7` without changing registers, FLAGS or memory. A retry decodes afresh. Success changes only the destination and IP (4–6 bytes, with 16-bit wrap); exact exhaustion stops there before another fetch.

The SS override (`36 C7 /0`) uses SS for every memory destination, including
direct offsets and BX. Like ES and DS overrides, it fetches the entire immediate
before writing, even when the destination overlaps the encoding. A partial
word leaves memory intact. Register forms and other group fields report
`CPU_UNSUPPORTED` at the prefix after full decode. The prefixed instruction
consumes one unit, advances IP by 5–7 on success and preserves FLAGS and
all general and segment registers. Faults restore the prefix IP.

## Direct AX moves

`36 A0 iw` loads AL through live SS using the same checked byte reader as
`26 A0 iw`. Fetch the entire little-endian offset through CS before the
read. IP may wrap between fields, but the offset cannot start at FFFFh.
The data byte may be odd or at FFFFh. The active display and DOS data
policies apply to the operand. A truncated offset gives `CPU_FETCH` and
an unavailable source gives `CPU_MEMORY`. Both restore the prefix IP
with AX intact. One unit advances IP by four on success. Preserve AH,
FLAGS, every other register and memory. For example, `36 A0 7C 77`
reads the space at SS:777Ch without using SP or BP.

`36 A1 iw` loads AX through live SS. Fetch the complete offset through CS
before reading the little-endian word with `guest_data16` under the active
data policy. The offset is absolute. BP and SP do not contribute. Odd
addresses and FFFEh require two mapped bytes. FFFFh cannot wrap to zero.
A truncated offset gives `CPU_FETCH` and a missing data byte gives
`CPU_MEMORY`. Both restore IP to the prefix and leave AX intact. A successful
load advances IP by four for one unit, preserving all other registers,
FLAGS and memory. The SS byte store `36 A2` remains unsupported.

`2E A3 iw` stores AX through live CS. Fetch the complete little-endian offset
through CS before checking the destination. There is no ModR/M byte.
A store may overwrite its own offset or the next instruction. Only checked
RAM is writable, including with display and firmware read policies enabled.
An odd address or FFFEh works if both bytes map. FFFFh or a partial word
gives `CPU_MEMORY` without writing either byte. A short offset gives
`CPU_FETCH` first. Both faults restore IP to the prefix. Success advances IP
by four and preserves all other registers and FLAGS. Fetching the prefix
costs one unit.

`36 A3 iw` stores AX little-endian through live SS at the offset fetched through CS. It costs one unit, advances IP by four and preserves FLAGS, SP and all other registers. Odd offsets and `FFFEh` are valid when fully mapped. A truncated offset gives `CPU_FETCH` and a partial destination or `FFFFh` gives `CPU_MEMORY` before either byte changes. Both report the prefix IP.

`A3` stores AX at DS:offset and `A1` loads AX from DS:offset. Fetch the 16-bit offset through CS immediately after the opcode, with no ModR/M byte. Use the current DS for the data word. Both words are little-endian and may be odd. Only IP and the destination change; FLAGS are preserved. A store can change the next instruction, including through a segment alias.

The opcode costs one unit. An incomplete offset gives `CPU_FETCH` before any data access. An incomplete data word gives `CPU_MEMORY` without changing AX or writing either byte. Both faults restore IP to the opcode. A word starting at `FFFFh` fails in either role. Unprefixed `A2 iw` stores only AL at DS:offset after fetching the complete offset. A mapped byte at `FFFFh` is valid. An unmapped destination gives `CPU_MEMORY` at the opcode. AX and FLAGS are preserved and success advances IP by three. Bare `A0 iw` reads one byte through live DS at the complete 16-bit offset fetched through CS. It replaces AL and preserves AH and FLAGS. Odd offsets and `FFFFh` work for mapped bytes. The same data policy as `26 A0` applies to display and firmware date reads. Success advances IP by three. A short offset gives `CPU_FETCH` and an unmapped source outside the active policy gives `CPU_MEMORY`. Either fault preserves AX and the opcode IP. Each attempt costs one unit once the opcode is fetched.

`MOV ES:moffs16,AX` (`26 A3 iw`) fetches both offset bytes through CS and
writes AX little-endian through live ES. The direct move uses checked RAM
even when display or firmware data reads are enabled. Odd offsets and FFFEh
are valid when fully mapped. At FFFFh or with just the low byte mapped,
`CPU_MEMORY` leaves both bytes intact. A missing offset byte gives `CPU_FETCH`
first. Both faults restore IP to the prefix. Success advances IP by four
for one unit, preserving all other registers and FLAGS.

`MOV ES:moffs8,AL` (`26 A2 iw`) fetches both offset bytes through CS before writing AL through ES. Odd offsets and `FFFFh` are valid for a mapped byte. The display geometry read policy grants no write access. A short offset gives `CPU_FETCH` and an unmapped destination gives `CPU_MEMORY`. Both restore IP to the prefix and preserve memory. Success costs one unit and advances IP by four. Registers and FLAGS are preserved.

`MOV AX,ES:moffs16` (`26 A1 iw`) fetches the complete little-endian offset through CS before reading a checked word through ES. Odd offsets and `FFFEh` work when both bytes map. `FFFFh` and partial words give `CPU_MEMORY`. A truncated offset gives `CPU_FETCH`. Both faults preserve AX and restore IP to the prefix. Success advances IP by four, costs one unit and preserves FLAGS. The same read-only display geometry policy applies to both widths.

`MOV AL,ES:moffs8` (`26 A0 iw`) fetches a little-endian offset through CS and reads one checked byte through ES. An odd offset or `FFFFh` is valid when mapped. Success costs one unit, advances IP by four and preserves AH and FLAGS. A missing offset byte gives `CPU_FETCH`; a missing source gives `CPU_MEMORY`. Both faults restore IP to the prefix and preserve AX. The normal guest map begins at `01FF:0000`. Bare `cpu_run` faults on `0040:004A`. DOS explicitly enables [zero display geometry](guest-memory.md#unavailable-display-geometry) for data loads on every entry, including after interrupts. The [COM probe](../../tests/fixtures/display.asm) checks both the direct ES byte and a ModR/M word read.

## Absent coprocessor

[TEST stays low](../decisions/0037-absent-coprocessor.md). Bare WAIT (`9B`)
costs one unit. Each unprefixed ESC (`D8`–`DF`) costs another, including
its ModR/M and displacement. Register forms finish without a data access.
Memory forms discard one checked word via `guest_data16` in the current
data mode, using DS or BP-based SS. Even an apparent floating-point store
only reads. A truncated encoding returns a fetch fault before the data read.
An unavailable word faults without wrapping at FFFFh. Both failures restore
IP to the escape. A preceding WAIT stays retired. Preserve registers other
than the advancing IP, flags and memory. Code that assumes an attached
coprocessor can produce incorrect results without an explicit fault.

## DS word logic

`3E 81 /4 iw` ANDs a memory word with a full little-endian immediate.
`3E 09 /r` ORs a memory word with the original general register value.
`3E 21 /r` ANDs a memory word with the original general register value.
All three select DS even for BP-based addresses. A register used in both
the address and the mask supplies its original value to both.
Decode the entire displacement
and any immediate through CS before checking the form. Register destinations
and other `3E 81` fields report `CPU_UNSUPPORTED` at the prefix.

Read the original word from mapped RAM and commit both bytes before
updating FLAGS. Synthetic display and firmware data cannot supply the
operand. An odd offset works. FFFEh is the last valid word start.
An incomplete encoding gives `CPU_FETCH` and an incomplete data word gives
`CPU_MEMORY`. Either fault restores the prefix IP and preserves memory,
registers and FLAGS. Each attempt consumes one unit. Success advances IP
by 5–7 bytes for immediate AND or 3–5 for either register source, sets SF, ZF and low-byte parity from
the result, clears CF and OF, and follows the existing AF-clear policy.
Other flags and registers stay intact.

## DS word register load

`3E 8B /r` loads any general word register from memory through live DS.
The override replaces the usual SS selection for BP forms. Decode ModR/M
and the displacement through CS using the original address registers.
The effective offset wraps to 16 bits before the shared ES, SS and DS
word reader checks both bytes under the current data policy. Only then
replace the destination, including when BP, BX, SI or DI supplied its
own address. SP is an ordinary destination. FLAGS and memory stay intact.

Odd words and FFFEh work. FFFFh and partial mappings give `CPU_MEMORY`.
A missing encoding byte gives `CPU_FETCH`. A register source gives
`CPU_UNSUPPORTED` at 3Eh. Faults preserve the prefix IP and all state.
One unit covers the full load, advancing IP by 3–5 bytes on success.

## DS word register store

`3E 89 /r` writes one word from any general register to DS memory. Decode
the complete effective offset with the original registers. DS replaces
the BP-based SS default for this instruction. The checked `guest_write16`
requires both RAM bytes even under a synthetic read policy. Odd offsets
and FFFEh work when mapped. FFFFh fails without writing the low byte.
Truncated addresses and failed stores roll IP back to the prefix, preserving
memory, FLAGS and registers. Success costs one unit and advances IP by the
complete encoding. Register destinations and prefix chains are unsupported.

## Saving and restoring DS

`PUSH DS` (`1E`) writes the current DS as a little-endian word at SS:(SP−2), then commits the decremented SP. `POP DS` (`1F`) reads the word at SS:SP into DS and advances SP by two. Neither instruction uses DS to address the stack. As with [MOV DS](#loading-data-segments), any 16-bit value is valid; only a later access through it can fault. FLAGS and unrelated registers are preserved.

SP wraps between accesses: a push from zero writes at `FFFEh` and a pop there returns SP to zero. A word starting at `FFFFh` or missing either mapped byte gives `CPU_MEMORY` at the original opcode without changing SP, DS or memory. Each fetched opcode costs one unit even on a stack fault. Both DS forms require an unprefixed opcode.

## Saving CS

PUSH SS (16h) uses the same checked push with the original SS as its source.

Unprefixed `PUSH CS` (`0E`) saves the current 16-bit CS value, not its linear base or the IP. After the one-byte fetch, check both bytes at SS:(SP−2), write the word little-endian, then commit SP. As for `PUSH DS`, odd words work and SP wraps, but the word cannot: SP=0 writes at `FFFEh`; SP=1 or a missing byte gives `CPU_MEMORY` at `0E` with no partial write or SP change. All segment registers, other general registers and every FLAGS bit are preserved.

The opcode costs one unit even on failure. There is no operand fetch or target check. On success IP advances by one modulo 65,536. Exact exhaustion stops there before fetching again. The next fetch sees any code overwritten through an alias.

`36 0E` performs the same checked PUSH CS. The CPU still saves CS
and addresses the stack through SS.
Fetch only the prefix and opcode. There is no ModR/M byte. One unit
advances IP by two modulo 65536. With CS=0210h and SP=90EEh, the word
at SS:90ECh becomes 10h 02h. A missing opcode gives `CPU_FETCH` and an
incomplete stack word gives `CPU_MEMORY`. Both restore IP to the prefix
and preserve SP, FLAGS and every memory byte. An overlapping push can
overwrite its own encoding after both bytes have been fetched. Prefix
chains and other SS-prefixed segment pushes remain unsupported.

`PUSH CS; CALL r/m16` is two instructions. The [near call](#near-indirect-calls) pushes only the return IP, leaving the saved CS at SS:(SP+2). A fault in the call leaves the first push intact. Near `RET` consumes only the IP. [Same-CS `RETF`](#same-cs-returns) consumes both words. `POP CS`, other CS loads and SS stack forms remain unsupported.

## FF group decoding

Fetching `FF` costs one unit. Fetch ModR/M and the full displacement through CS before testing the extension. Missing encoding bytes or a disp16 starting at `FFFFh` give `CPU_FETCH`. Reject `/7` and register forms of `/0`, `/1`, `/3` and `/5` with `CPU_UNSUPPORTED` reporting `FF` before any operand or stack access. The CS near jump and ES near call and push overrides retain their own rules. Other overrides, repeat prefixes and `LOCK` on `FF` fail at the prefix.

For memory INC `/0`, [memory DEC `/1`](#decrementing-a-memory-word), [near CALL `/2`](#near-indirect-calls), [far CALL `/3`](#far-indirect-calls), [near JMP `/4`](#near-indirect-jumps), [far JMP `/5`](#far-indirect-jumps) and [PUSH `/6`](#pushing-a-register-or-memory-word), read the complete operand before any write. A bad source word gives `CPU_MEMORY`. All faults leave IP at `FF` and preserve guest state.

## Decrementing a memory word

Unprefixed `DEC m16` (`FF /1`) subtracts one modulo 65,536 from the little-endian word at the decoded address. Use SS for BP-based forms and DS otherwise, including direct disp16. The effective offset wraps to 16 bits. Odd words work, but a word starting at `FFFFh` or missing either byte gives `CPU_MEMORY` with no partial store or flag change. Neither the operand value nor SP is checked as an address.

Write both bytes back to the same address before updating FLAGS. AF indicates a zero low nibble in the original word, OF an original word of `8000h`. PF indicates even parity of the low result byte, ZF a zero word and SF result bit 15. Preserve all other bits. In particular, CF neither affects the subtraction nor changes on borrow. Register DEC still uses `48`–`4F`. Memory INC (`FF /0`) follows the same access and commit rules. It adds one and updates arithmetic flags while preserving CF. Register INC uses `40`–`47`.

Only the word, those five flags and IP can change. Exact exhaustion stops at the fall-through IP (2–4 bytes past `FF`) before another fetch. The next fetch sees any modified code through aliases; a later fault cannot undo the decrement.

## Pushing a register or memory word

Unprefixed `6A ib` (80186+ guest extension) fetches the immediate before accessing SS. Sign-extend bit 7 through bits 8–15 and push the resulting word with FLAGS preserved. Success advances IP by two and consumes one budget unit. A missing byte gives `CPU_FETCH`. An incomplete destination gives `CPU_MEMORY` with both stack bytes and SP preserved. Opcode `68` remains unsupported.

Unprefixed `PUSH r/m16` (`FF /6`) saves **data**, not a return IP. There is no CS target check, even for `FFFFh`. `FF F0`–`FF F7` act like `50`–`57`: save the original register except for [`PUSH SP`](../decisions/0016-push-sp.md), where both `FF F4` and `54` save the decremented SP. `FF 34` reads `[SI]`, not SP.

The CS, ES and SS overrides (`2E FF /6`, `26 FF /6` and `36 FF /6`) accept only memory sources.
With SS, both operands use the stack segment. The source can start at an odd
offset or at FFFEh. A source at FFFFh faults before the stack write.
The SS override also accepts [memory INC](#ss-word-increment) and [DEC](#ss-word-decrement) and rejects the remaining FF group fields.
Read the complete word through the selected segment even for BP forms,
then push it through SS. The CS form shares the pointer read with near CALL
and JMP, but the word is data. It needs no target fetch. Overlapping source
and stack words use the pre-push value. A partial source or stack word
leaves SP and both bytes intact. Fetch, unsupported-form and memory faults report the prefix IP. A successful prefixed push consumes one unit and advances IP by 3–5 bytes.

For unprefixed memory, compute the 16-bit effective offset using the original registers. Read the whole word through SS for BP-based addresses or DS otherwise, including direct disp16. Only then write it little-endian at SS:(SP−2) and commit SP. Exact and one-byte overlaps through aliases use the original word. Odd words work. SP=0 pushes at `FFFEh`; SP=1 fails. Either word starting at `FFFFh` or missing a mapped byte gives `CPU_MEMORY` at `FF` with no state change.

Success changes only IP, SP and the two stack bytes, preserving every FLAGS bit. IP advances past the full encoding (2–4 bytes). Exact exhaustion gives `CPU_BUDGET` there without fetching. A later fetch sees any overwritten code and cannot undo the push.

## Popping a word into memory

Unprefixed `POP m16` (`8F /0`) computes the 16-bit destination offset from the original registers. BP-based forms use SS; all others, including direct disp16, use DS. Read the entire little-endian word at the old SS:SP before writing either destination byte. Advance SP by two modulo 65,536 only after the checked word store succeeds. The pop does not clear the stack. Exact and partial overlaps work even through different segments, and the next fetch sees any modified code. Only IP, SP and the destination bytes can change; all FLAGS bits are preserved.

Fetching `8F` costs one unit in total. Decode ModR/M and any displacement through CS first: a missing byte or a disp16 starting at `FFFFh` gives `CPU_FETCH` even for an unsupported extension. Reject `/1`–`/7` and all register forms with `CPU_UNSUPPORTED` reporting `8F` before accessing stack or data. Segment overrides, repeat prefixes and `LOCK` on `8F` report `CPU_UNSUPPORTED` at the first prefix. The one-byte register pops (`58`–`5F`) and `POP DS` (`1F`) are separate instructions.

Both words may be odd. A word at `FFFEh` fits (SP wraps to zero if popped there); `FFFFh` or either missing byte gives `CPU_MEMORY`. Faults leave IP at the instruction start, with no SP advance or partial write. Spending the last unit on success stops past the pop before the next fetch. A later fetch or instruction fault does not undo the store or SP change.

## CS byte OR

`2E 0A /r` combines the original byte register with a byte read through CS.
All 24 memory forms use CS even for BP-based offsets. Form the 16-bit
offset before changing the destination, so BL and BH can use the original
BX. Offset FFFFh is a valid byte. The same checked data read as CS CMP
uses the active display and DOS data policy. Instruction fetch remains
strict. Only the destination byte and arithmetic flags change besides IP.

Clear CF, OF and AF under the existing logic policy. SF and ZF describe
the byte result and PF reports even parity. Preserve the sibling byte,
other flags and memory. At BX=1, `2E 0A B7 F4 49` reads CS:49F5h. With
DX=3800h and a byte of 40h the result is DX=7800h with PF set.

A missing opcode, ModR/M or displacement gives `CPU_FETCH`. A register
source gives `CPU_UNSUPPORTED` and an unavailable operand gives `CPU_MEMORY`.
All three restore IP to the prefix without changing registers, memory or
FLAGS. One unit advances IP by 3–5 bytes on success.

## CS byte register loads

`2E 8A /r` reads one byte through CS into AL, CL, DL, BL, AH, CH, DH
or BH. Decode the full memory operand using the original registers, even
when BL or BH changes part of the base. BP also selects CS here. The
effective offset wraps to 16 bits and FFFFh is valid. The checked data
read follows the active memory policy. Fetch stays strict.

Only the selected byte and IP change. Flags, the sibling byte and memory
survive. A fetch or data fault rolls back to the prefix. Register forms
remain unsupported. The whole instruction costs one budget unit.

## CS byte comparison

`2E 38 /r` subtracts the selected low or high byte register from the
checked CS byte for flags only. `2E 3A /r` reverses the subtraction.
Both use the original effective address, including BP forms and wrapped
displacements, and preserve both operands. CF, PF, AF, ZF, SF and OF
describe the byte difference. Other flags survive. The prefix and opcode
cost one unit together. Reject mod=11. A fetch or data fault restores the
prefix IP and leaves flags intact.

## CS word comparison

`2E 3B /r` compares a word register against a memory word read through CS.
The shared word source path uses `guest_data16` with the active data policy.
Even BP addresses use CS. The subtraction uses register minus memory and
ignores incoming carry. Only CF, PF, AF, ZF, SF and OF change. Neither
operand is written. A complete word at FFFEh is valid when mapped. FFFFh
faults without wrapping the high byte. A truncated displacement or failed
read restores IP to the prefix and preserves registers and flags. The
instruction costs one unit. Register sources and chained prefixes are rejected.

## CS word stores

The [segment arithmetic probe](../../tests/fixtures/test-cs-arithmetic.asm)
keeps CS and DS distinct. CS overrides select code memory even for BP-based
addresses. Byte MOV stores and CMP reads, word ADD/SUB memory sources
for registers, ADD/CMP with sign-extended byte and memory DEC retain their
ordinary operand order. DEC preserves carry. The DS override on C7 /0
supersedes BP’s SS default. Fetch the full immediate and validate both
destination bytes before writing. A prefix and its instruction cost one unit.

`MOV r16,CS:m16` (`2E 8B /r`) decodes the effective offset with the original registers, including when the destination supplies the address. The checked data read uses CS even for BP forms. Both bytes must be readable before the destination changes. Success advances IP past the full encoding, costs one unit and preserves FLAGS and memory. A missing displacement or unreadable word restores IP to the prefix. Register sources are unsupported.

`MOV CS:m8,imm8` (`2E C6 /0`) requires a memory destination. Fetch the entire displacement and immediate before checking the destination byte through CS, even for BP addressing. A successful store preserves all flags and registers except IP. The following fetch sees the modified byte. A truncated operand or inaccessible destination leaves memory intact and reports the prefix IP.

CS also accepts byte SUB (2E 80 /5 ib). Decode the displacement and immediate
before borrowing the destination byte at CS:offset. The subtraction uses the
ordinary byte flags and writes the low byte, including for self-modifying code.

`MOV [CS:mem],r16` (`2E 89 /r`) uses the normal 8086 effective offset but selects CS instead of DS or BP-based SS for this store alone. The ModR/M reg field selects the source word register. A successful store writes both bytes little-endian, even at an odd offset. Subsequent fetches see the new bytes. Only memory and IP change; there is no pending prefix or segment register update.

The [direct CS store](#direct-ax-moves) (`2E A3 iw`) uses an absolute
offset without ModR/M. The same one-instruction CS override supports these memory forms:

- `2E 8C /3` stores DS. `2E 8E /0` and `/3` load ES and DS respectively from a checked word. Loading the segment value requires no access through it.
- `2E 8F /0` pops from SS:SP into CS memory. Snapshot the source before writing and advance SP only after the store succeeds.
- `2E FF /4` reads a near jump target from CS memory. A missing pointer byte gives `CPU_MEMORY`; an unmapped target gives `CPU_FETCH`. CS and SP stay intact.
- `2E F7 /4` multiplies unsigned AX by a [checked word through CS](#sort-startup-arithmetic).
  All 24 memory forms use live CS, including BP forms. Read both bytes under
  the current guest data policy before writing DX:AX. Set CF and OF together
  when DX is nonzero, clear both otherwise and preserve all other flags.
  A missing source byte gives `CPU_MEMORY` without changing either half.

Reject other extensions of these five opcodes before accessing data. The prefix also overrides BP-based SS addressing for the explicit operand.

Fetching `2E` pays for the whole instruction, even on failure. A missing follower gives `CPU_FETCH`. [`2E AC`](#directional-loads) reads through CS:SI without ModR/M. For the explicit memory forms listed above, fetch ModR/M and any displacement (`CPU_FETCH` if truncated). Reject any other follower immediately, including another prefix. A register operand or unsupported follower gives `CPU_UNSUPPORTED` reporting `2E`. An invalid destination word gives `CPU_MEMORY` without writing either byte. All faults leave IP at `2E` and preserve registers, FLAGS and memory.

## Far indirect jumps

Unprefixed `FF /5` (`JMP m16:16`) decodes the full effective address before reading data. Only memory operands qualify. Read the offset and then the segment from ordinary mapped RAM through DS or BP-based SS, using the same checked pointer reader as LES and LDS. Odd addresses work. An effective offset above `FFFCh` or either missing word gives `CPU_MEMORY`. A truncated encoding gives `CPU_FETCH`.

Check one byte at the destination as for `EA`. An unmapped destination gives `CPU_FETCH` even if the next instruction would exceed the budget. Commit the exact CS:IP pair together on success. Preserve the stack, other registers, flags and memory. Charge one unit and report any fault at the original instruction. See [decision 0025](../decisions/0025-far-transfers.md).

## Near indirect jumps

`3E FF /4` takes an absolute offset from a memory word through live DS
for all 24 memory forms, including BP. For example, `3E FF 66 68` with
BP=7DF6h reads DS:7E5Eh. A word of 4C49h selects IP=4C49h in the current CS.
The effective address wraps to 16 bits before the read. Odd offsets and
FFFEh work. A word starting at FFFFh, an incomplete mapping or synthetic
display or date data gives `CPU_MEMORY`. Read the complete pointer in RAM
before validating a single instruction byte at CS:target. The target may
alias the instruction or the pointer. An unmapped target gives `CPU_FETCH`.

Fetch the full ModR/M and displacement before rejecting register sources or
other DS group fields with `CPU_UNSUPPORTED`. A truncated encoding gives
`CPU_FETCH`. Each attempt costs one unit including the prefix. All failures
restore the prefix IP. Success replaces only IP. No stack operation occurs
and FLAGS, registers other than IP and memory remain unchanged.

Unlike relative `JMP` (`EB` or `E9`), unprefixed `JMP r/m16` (`FF /4`) takes an **absolute offset** in the current CS. `FF E0`–`FF E7` select AX through DI, including SP as ordinary data. Memory forms read one little-endian word through DS (including direct disp16) or SS for BP-based addresses. The effective offset wraps to 16 bits; the word itself cannot wrap. Its value, not its address, is the target.

After [decoding `FF` and reading the operand](#ff-group-decoding), check **one byte** at CS:target. An unmapped byte gives `CPU_FETCH` at `FF`.

The jump costs one unit including the target check, even on failure. Success changes only IP: no return address, SP adjustment, CS load or FLAGS change. Spending the last unit stops at the target with `CPU_BUDGET`, without decoding it. With budget left, the next fetch sees current code and any fault there belongs to that instruction. A self-jump spends one unit per iteration.

## Near indirect calls

Relative near CALL accepts bare `E8 cw` and `3E E8 cw`. The redundant DS
prefix counts toward instruction length. Use IP after the displacement for
both the return word and the base of the signed displacement, wrapping the
target to 16 bits. Check the target before pushing through SS:SP−2.
A failed fetch or incomplete stack word restores IP to the instruction start
and preserves SP, memory and flags. The whole call costs one unit.

Unprefixed `CALL r/m16` (`FF /2`) uses the same absolute offset, segment defaults and decode checks as [indirect JMP](#near-indirect-jumps). Unlike relative `CALL` (`E8`), it never adds the fall-through IP to the operand. `FF D0`–`FF D7` select AX through DI. `CALL SP` uses the **original** SP. A memory call reads the entire word before any stack write, even if the push will replace the operand.

The CS override (`2E FF /2`) reads the complete little-endian target from
checked CS memory before checking the destination byte in the current CS.
BP forms also use CS. Only then push the full fall-through IP through SS,
even when the stack overlaps the pointer. A short pointer or incomplete
stack write gives `CPU_MEMORY`. A truncated displacement or unmapped target
gives `CPU_FETCH`. Each fault restores the prefix IP without changing SP,
FLAGS or RAM. The call costs one unit. RET uses a separate unit. Register
forms, far calls through CS and prefix chains remain unsupported.

The ES override (`26 FF /2`) accepts only memory forms. ES supplies the target word even for BP addressing. CS still selects the callee and SS the return slot. A prefixed call saves the IP after all 3–5 bytes and reports faults at the prefix.

Read the operand (`CPU_MEMORY` for a bad word), check one byte at CS:target (`CPU_FETCH` if unmapped), then push the IP immediately past the full encoding. Unlike the jump, the call checks SS:(SP−2). SP wraps to 16 bits, but both bytes must fit: SP=0 pushes at `FFFEh`, SP=1 gives `CPU_MEMORY`. Any fault restores IP to the instruction start without changing SP or writing either byte.

Success changes only IP, SP and the two little-endian return bytes. CS is not pushed and FLAGS are unchanged. Near `RET` pops the saved IP. Each call costs one unit, including a call to itself. Spending the last unit stops at the target with the push committed. The next fetch sees any code replaced by the push; a fault there does not undo the call.

## Far indirect calls

Unprefixed `FF /3` (`CALL m16:16`) reads a complete [far pointer](#far-indirect-jumps) from DS or BP-based SS. Decode the displacement before rejecting a register operand. A missing instruction byte gives `CPU_FETCH`. A pointer above FFFCh or an incomplete RAM word gives `CPU_MEMORY`, even if the destination or stack would also fail.

Latch both words before checking the destination byte. An unmapped target yields `CPU_FETCH` before any stack access. As for `9A`, check both SS words before writing either. Save the original CS at SP−2 and the IP after the complete encoding at SP−4. Commit SP−4 and the exact target CS:IP. An overlapping frame can overwrite the pointer safely. SP wraps between words only. A failed push gives `CPU_MEMORY` with both words intact. Preserve FLAGS and all other registers. Charge one unit and restore the opcode IP on faults. The ES override `26 FF /3` selects live ES for the entire pointer, including BP-based addresses. The return frame still uses SS. The saved IP includes the prefix, ModR/M and full displacement. A fault restores the prefix IP. Register forms, other overrides and `26 FF /5` remain unsupported.

## Same-CS returns

Unprefixed `9A iw iw` fetches offset then segment via the original CS.
Check one mapped destination byte before validating the two SS words.
A short operand or unmapped target gives `CPU_FETCH` before any stack access.
If either word fails, `CPU_MEMORY` preserves both words. Faults restore opcode IP.
Success stores old CS at SP−2 and the already decoded fallthrough IP at SP−4,
then commits SP−4 and the exact destination CS:IP for one budget unit.
The stack can wrap between words. A word at FFFFh cannot wrap internally.
Flags and all other registers are preserved. Return mapping is checked by
RETF when executed. The [memory far call](#far-indirect-calls) shares this frame logic.

Unprefixed `RETF` (`CB`) and `RETF imm16` (`CA iw`) restore the exact
mapped CS:IP pair, including segment aliases, under
[decision 0025](../decisions/0025-far-transfers.md). Fetch the unsigned
little-endian byte count for `CA` through the original CS before reading
the stack. Missing immediate bytes give `CPU_FETCH`.
`PUSH CS; CALL r/m16; RETF` costs three separate units.

1. Read IP at SS:SP, then CS at SS:(SP+2), without moving SP. Either incomplete word gives `CPU_MEMORY`, even if IP is already invalid. SP wraps between words, not within them. Before cleanup, starting at `FFFCh` ends at zero; `FFFEh` reads the second word at zero and ends at two. `FFFDh` and `FFFFh` fail on the second and first words respectively.
2. Require one mapped byte at the saved CS:IP (`CPU_FETCH` if missing).
3. Set CS:IP and advance SP by four plus the unsigned adjustment (zero for `CB`) modulo 65,536. Skip cleanup bytes without reading or validating them. Preserve every other register, all FLAGS bits and memory, including the frame.

Fetching either opcode costs one unit, even on failure. Faults leave IP at the opcode and the frame unconsumed. Exact exhaustion on success gives `CPU_BUDGET` at the target. Only the next unit decodes the current bytes there; a later fault does not undo the return.

## Interrupt return

Bare `IRET` (`CF`) consumes one unit. Read IP, CS and FLAGS at SS:SP,
SS:(SP+2) and SS:(SP+4) before validating the target. A missing frame byte
gives `CPU_MEMORY` even if the saved target is unmapped. Each checked word
must fit its segment. The next word can start at zero. Require a mapped byte
at the exact saved CS:IP, preserving segment aliases. A missing target gives
`CPU_FETCH`. Either failure leaves IP at CF and preserves the entire frame,
registers and FLAGS.

On success advance SP by six modulo 65536. Restore CF, PF, AF, ZF, SF, TF,
IF, DF and OF. Live bit 1 is set and other reserved bits clear. PUSHF still
sets the upper nibble in its stack image. TF survives for readback without
single-step delivery. The next instruction needs its own budget unit.
This return accepts a guest-built frame. See [guest interrupt vectors](#guest-interrupt-vectors) for software entry.

## Amiga Shell break

The Amiga CLI supplies `host_take_break`. Exec `SetSignal(0, SIGBREAKF_CTRL_C)` returns the old task signals and clears only Ctrl+C. The portable DOS runner checks before the first guest fetch and after each 1,024 charged units while credit remains. POSIX supplies NULL and runs with the original one-million-unit budget. Guest IF, DOS vectors and stdin byte 03h do not control this host signal.

Each refill subtracts at most 1,024 units from the unissued balance. The current grant survives returning INTs. The last grant is 576 units. A refill inside REP continues the decoded operation with its existing registers and IP. A refused refill stops at the next IP or the partial repeat prefix. Once the global balance is spent, ordinary exhaustion applies. See [decision 0034](../decisions/0034-amiga-break.md).

The runner also checks before and after AH=3Fh. A synchronous AmigaDOS `Read` can block until its handler returns. The check then consumes a pending break even if Read failed. Bytes already transferred remain consumed. Loading, host I/O and cleanup have no instruction-time latency bound.

An observed break returns through the CLI's guest RAM and workspace release paths. The CLI prints `ALUDE: Execution interrupted` once and returns 10. A new invocation starts with its own budget and DOS state.

## Execution bounds

[Whole-segment execution](../decisions/0007-whole-segment-execution.md) is the default. `cpu_run` rejects a malformed map with `CPU_MEMORY` before checking the budget. On a valid map it checks the budget before fetching at CS:IP. An unmapped opcode costs nothing. Every encoding byte and taken target uses the current CS, stack words use SS, and ModR/M memory operands default to SS for BP-based addresses or DS otherwise (including direct disp16). Only [CS memory overrides](#cs-word-stores) and [ES comparisons](#es-comparisons) override the ModR/M default. [ES:LODSB and SS:LODSB](#directional-loads) override the string source, not a ModR/M operand. Register operands and `LEA` require no data access. All 16-bit offsets in that CS are valid targets in a COM run, including the PSP, initial stack and untouched zero-filled memory. Fetch reads current bytes, not a cached image. Falling through EOF or decoding an operand beyond it can consume zeros rather than faulting. For example, `00 00` decodes as `ADD [BX+SI],AL`.

IP wraps after a byte at `FFFFh` or a word at `FFFEh`. Words starting at `FFFFh`, including immediates and displacements, never wrap: they fault before either byte is accessed. A bad instruction operand fetch reports `CPU_FETCH` at the instruction start; a bad stack or data access reports `CPU_MEMORY`.

Fetching the first byte of an instruction costs one unit. That is the entire cost of `STC`, `CLI`, `STI`, `STD`, `CLD`, bare `MOVSB`, `MOVSW`, `CMPSB`, `SCASB`, `SCASW`, `STOSB`, `STOSW`, `LODSB`, `ES:LODSB`, `SS:LODSB`, `LODSW` and `ES:LODSW`. For all eight repeats the prefix pays for the first attempt or an empty repeat. Charge before each additional attempt, following [decision 0006](../decisions/0006-repeat-budget.md). A completed `REP MOVSB`, `REP MOVSW`, `REP STOSB` or `REP STOSW` costs `max(1, initial CX)` units. A completed `REPE SCASW`, `REPE SCASB`, `REPNE SCASB` or `REPE CMPSB` costs `max(1, comparisons performed)`.

If another byte is needed after *k* successful attempts, exhaustion gives `CPU_BUDGET` before that access (*k* units spent). A failed access instead gives `CPU_MEMORY` (*k* + 1 units spent). Both leave IP at the prefix, CX counting the remaining elements and DI at the next element. `MOVSB`, `MOVSW` and `CMPSB` also advance SI. Completed writes stand. The scan and comparison retain the last comparison flags or the original FLAGS if no comparison completed.

Bare `CMPSB` (`A6`) compares exactly once even when CX is zero. Read DS:SI
then ES:DI under the active data policy. A failed read leaves IP at A6,
preserving both indices and FLAGS. On success compute CF, PF, AF, ZF, SF
and OF for the source minus the destination, ignoring incoming carry.
Increment SI and DI with DF clear or decrement both with DF set, wrapping
each at 16 bits. Leave CX, memory and other flags intact. The next opcode
needs its own unit. Only the repeated form uses CX to limit comparisons.

Check for completion before charging again. A match completes the scan, and a mismatch completes `REPE CMPSB` even with CX remaining. `REPE CMPSB` subtracts the byte at ES:DI from the byte at DS:SI for flags and steps both indices according to DF. It checks both bytes before committing a comparison. Incoming ZF does not gate the first iteration. With budget left, execution continues normally; spending the last unit on completion gives `CPU_BUDGET` past the follower without another fetch. The COM runtime reports exhaustion as `execution budget exhausted` (status 10).

Relative targets wrap to 16 bits before the mapping check. [Near indirect jumps](#near-indirect-jumps) and [calls](#near-indirect-calls) use the operand directly, without adding the fall-through IP. CPU tests use shorter mappings to exercise truncated operands and invalid targets. On an unmapped target in the current CS, `cpu_run` reports `CPU_FETCH` at the offending instruction without changing stack memory, SP or CX. The instruction still costs one budget unit. See [control-transfer faults](../decisions/0003-control-transfer-faults.md).

The CLI maps linear memory from `01FF0h` up to the actual conventional limit. For COM, initial CS is `0200h`, initially limiting execution to `[02000h,12000h)`. DS, ES and SS start equal to CS but can address the entire map for data and stack accesses. Loading them never moves the map or changes the PSP, DOS ownership or offset limits. Never treat an x86 value as a host pointer. Keep the interpreter as the reference for future execution engines.

## Bounded MZ startup

The 155,498-byte ceiling bounds file I/O and relocation work independently
of available RAM. At the ceiling, the PSP starts at 2000h and the file at
2100h. Including the probe requires 163,947 bytes of conventional address
space, rounded up to 161 KiB under integer KiB settings. The backing then
uses 156,688 bytes from 1FF0h, plus the separate system reserve and ordinary
launcher costs. The loader reuses that allocation. A stock machine may
obtain a smaller block and reject the image, even when its stripped module
would fit. Staging alone does not guarantee room for the minimum grant or stack.

Only MZ can exceed 65,278 bytes. The complete file must fit in 155,498 bytes with a spare probe byte in the mapped program block after the PSP. For MZ, validate the page-derived
length under the [bounded EOF rule](../decisions/0035-mz-grant.md), header, relocation table, every two-byte fixup, entry inside the image,
minimum and maximum extra paragraphs and initial stack before mutation. Require SP >= 2
and a stack top within or immediately above the load area. Reject overlays
with nonzero overlay number and trailing data. See [decision 24](../decisions/0024-mz.md).

Add 0210h modulo 65536 to each fixup word in table order, slide the module
over its header and clear the remaining load area. CS and SS are relative to
0210h with header IP and SP. DS and ES point to the PSP, and the environment
path is C:\APP.EXE. The host synthetic fixture verifies relocated words
and status 7. The [bounded grant probe](../../tests/fixtures/grant.asm)
checks that the exclusive PSP end also names the first free paragraph for
a small capped image. DOS AH=48h can use this space immediately. Allocate
the rounded declared payload plus the lesser of maximum extra paragraphs
and remaining capacity. Reject a shortfall against the minimum. Exclude
any logically zero-filled EOF tail from relocation and entry checks.
See [Microsoft SORT](../research/msdos-2.md#redirected-sort-comparison)
for the observed shape.


## Signed word multiplication

Bare `IMUL r/m16` (`F7 /5`) multiplies the original signed AX by a signed
register or a checked little-endian memory word. Read the full source
before writing either result, including for `IMUL AX` and `IMUL DX`.
Decode the original address through CS. BP selects SS and other forms
use DS. Apply the same checked word data policy as [MUL](#sort-startup-arithmetic).
Odd offsets and FFFEh work. FFFFh or a partial mapping gives `CPU_MEMORY`.
Truncated ModR/M or displacement bytes give `CPU_FETCH` first. Faults restore
the opcode IP and preserve registers, FLAGS and memory.

The shared multiplier uses unsigned 32-bit magnitudes and applies the
product sign by unsigned subtraction from zero. The largest magnitude,
8000h times 8000h, fits in 40000000h. Write the low half to AX and the
high half to DX. For signed products set CF and OF together when DX
differs from the sign extension of AX. For unsigned MUL the expected
high half is zero. Preserve all other flags, including undefined SF, ZF,
AF and PF. Preserve the source memory and every register except DX, AX
and IP. A successful instruction takes one unit and advances IP by 2–4
bytes. Byte IMUL, immediate IMUL and prefixed IMUL remain unsupported.

## Unsigned word division

Unprefixed `DIV r/m16` (`F7 /6`) divides unsigned DX:AX by the original
register or checked little-endian word. BP-based addresses use SS and
other memory forms use DS. Read the divisor before changing AX or DX,
including `DIV AX` and `DIV DX`. The quotient goes to AX and the remainder
to DX. All flags are preserved by [decision 0028](../decisions/0028-word-divide.md).
Success costs one unit and advances IP by the complete instruction length.

Truncation gives `CPU_FETCH` and an unreadable divisor gives `CPU_MEMORY`
before arithmetic. DX greater than or equal to the divisor gives
`CPU_DIVIDE_ERROR` before any host division. These faults consume the
opcode unit, restore IP to the instruction start and leave registers, flags and memory intact.
The DOS runner reports `divide error` with value `F7` and status 10.
There is no INT 0 dispatch. Byte DIV and byte IDIV remain unsupported.

`36 F7 /6` accepts all 24 memory forms. Decode the full address and read
the complete divisor through SS using the active word data policy, including
BX forms that would normally select DS. Then apply the same unsigned guard
and arithmetic as bare DIV. With DX:AX=0000:0001 and SS:[BX]=000Ah,
`36 F7 37` gives AX=0000h and DX=0001h. With DX:AX=0009:FFFF the same
divisor gives the largest valid quotient FFFFh and remainder 0009h.
DX=000Ah would overflow even with AX zero. Fetch, memory and divide faults
restore IP to `36`. One unit covers the prefix and opcode together. Neither
operand memory nor FLAGS changes. Register forms, other SS group fields and
prefix chains remain unsupported.

## Signed word division

Unprefixed `IDIV r/m16` (`F7 /7`) reads a signed 16-bit divisor from the
original register or a checked little-endian word. Decode the complete
displacement through CS. BP forms select SS, all others DS, including
direct offsets. Use the active word read policy. A truncated instruction
gives `CPU_FETCH` and an inaccessible word gives `CPU_MEMORY` before
arithmetic. Odd words and FFFEh work, while FFFFh cannot start a word.

Treat DX:AX as a single signed 32-bit dividend. Use unsigned 32-bit
magnitudes so the minimum dividend and divisor are representable.
Reject zero before division. The quotient truncates toward zero and
must fit −32768 through 32767. Zero divisors and overflow, including
8000:0000h divided by FFFFh, give `CPU_DIVIDE_ERROR` with the same
[stop and CLI policy](#unsigned-word-division) as DIV. No host signed
negation or signed right shift is required.

Commit AX (quotient) and DX (remainder) only after both checks. Nonzero
remainders have the dividend's sign and a magnitude below the divisor's
magnitude. Preserve all FLAGS by the existing DIV policy, the remaining
registers and memory. Sources AX and DX use their original values.
One unit advances IP by 2–4 bytes on success. Faults after opcode fetch
consume the same unit and restore the opcode IP with the full dividend
intact. Segment overrides and byte IDIV stay unsupported.

## SORT startup arithmetic

Register ADC (10 /r) samples both byte operands before writing the destination.
Word SBB subtracts the source and incoming CF from the original destination.
Unprefixed `19 /r` takes a word register source and a register or memory destination.
Read the entire destination through checked RAM before changing flags and write
the low word back at the original address. BP forms use SS and others use DS.
Synthetic display reads cannot supply a writable operand. A partial word faults
without changing either byte, flags or registers. Bare `1A /r` subtracts a byte register or checked memory byte and the
incoming borrow from a byte register. Sample both bytes and the effective
address before writing, including aliases such as AL,AL or BL,[BX].
BP forms select SS, other addresses DS. A mapped byte at FFFFh is valid.
Only the destination byte and CF, PF, AF, ZF, SF and OF change. Equal
operands give 00h with CF clear or FFh with CF set according to incoming CF.
One unit covers the 2–4 bytes. Missing encoding bytes give `CPU_FETCH`,
unmapped sources give `CPU_MEMORY`, both with original IP, registers,
flags and memory intact. Opcode `18` remains unsupported.
`1B /r` takes a register destination and a register or checked memory word
through SS for BP forms and DS otherwise. Read the source before updating
the register or flags. A truncated displacement gives `CPU_FETCH` and an
incomplete word gives `CPU_MEMORY`, both at the original IP with state
preserved. `83 /3` uses a sign-extended immediate byte. When both
operands are equal, the incoming borrow determines CF. AF and OF use the
original operands and final result. Register NOT (F6 /2) complements only the
selected byte and preserves flags. Unprefixed MUL (F7 /4) samples AX and a register or checked memory word (SS for BP, DS otherwise)
before writing DX:AX. Set CF and OF for nonzero DX, preserving undefined flags.
The [byte shifts by CL](#byte-shifts-by-cl) use the original count even for CH or CL. A zero count preserves all flags.

## Text BIOS

The CLI installs lazy INT 10h services on the default vector. A guest vector
still wins. Mode 03h (83h preserves bytes), functions 01h–03h, 05h–0Ah,
0Eh, 0Fh and AX=1003h (BX=0/1) operate on eight colour pages. Rows and
columns start at zero, scroll windows include both corners. Unavailable
modes and invalid pages fail at the INT. Cursor parking and scroll clipping are described below. Repeats clip at the
visible page end without moving the cursor. The active page receives
teletype output. BEL is silent. Before full-screen activation it also
writes the literal byte to stdout. Other DOS handles retain their stream
semantics. Low-level callers can omit the console to test bare vectors.

## Interactive launch boundary

After the DOS version, parse the [display option](../interactive.md) and
then either a document capability or catalog. See [decision 0052](../decisions/0052-document-capability.md)
for close and publication semantics. Default INT 16h uses the per-launch
keyboard and preserves installed handler precedence like INT 10h. Idle
BIOS peeks may yield after four misses. Terminal sessions renew their
one-million-unit execution allowance while live and still check breaks
at slice boundaries. Ordinary stream sessions remain bounded. Explicit
screen acquisition fails before guest entry if a native surface is
unavailable. The caller owns cleanup on faults, cancellation and exit.

### Installed colour text adapter

Default INT 10h AH=12h accepts BL=10h only. Return BX=0000h and CX=0007h
with AX and flags preserved. This represents an active primary colour
80-column text adapter, minimal EGA memory class, feature bits zero.
The [function fields](https://www.bitsavers.org/components/video7/700-0242_V7_VGA_Technical_Reference_Manual_Jun88.pdf#page=156)
and [switch values](https://book.martypc.net/appendices/video/ega-switches)
describe the logical profile. No additional planes become guest-accessible.
A query marks BIOS information available without allocating pages or
asking the presentation backend to open. It does not alter page or cursor.
Unsupported selectors still stop. The [video option bytes](https://numberformat.github.io/helppc_reference_library_html/tables/video_information.html)
at 0040:0087h and 0088h read as 00h and 07h in the selected DOS view.
The mode, page and cursor remain dependent on the live text state.

### Code-segment data moves

On 2E C7 /0 the ModR/M and full word immediate are fetched before a
checked little-endian CS store. Reject nonzero groups and register operands.
2E A0 through A3 override the segment of the direct accumulator transfers,
including byte stores and both load widths. The prefix and opcode share one
unit. Neither form changes flags. Fetch and data faults retain the prefix IP.

AH=02h retains both cursor bytes verbatim for an existing page, including
coordinates beyond the 80×25 grid. AH=03h returns that position. While
parked the cursor has no visible mask, writes by repetition and teletype
are suppressed and AH=08h cannot obtain a cell. A valid position resumes
normal drawing. This avoids aliasing column 80 onto the next row.


### Further integer and document operations

F6 /4 reads one unsigned r/m8 and the original AL before storing AX. DX
is untouched. Set CF and OF when AH is nonzero and clear them otherwise.
Retain the other, undefined arithmetic flags for deterministic tests.
The 2E prefix now also admits FF /0 (INC memory word), F6 /0 (TEST memory
byte with a mask) and 80 /1 and /7 (OR or CMP memory byte with an immediate).
Use CS for effective addresses, including BP forms. TEST and CMP never
store. OR uses the checked mutable path. INC keeps CF. All instructions
use the same fetch, charge and fault rules as their ordinary forms.

[Document policy](../decisions/0052-document-capability.md) adds AH=41h,
4300h and 56h only inside an explicit document launch. The name operands
are checked in guest RAM up to and including the terminator at both endpoints.
Read-only launches never obtain a stage. No names reach native file APIs.

## Mapped-drive service boundary

[Decision 0053](../decisions/0053-mapped-metadata.md) is an additional
metadata source. One optional owner-supplied table behind ComConfig lives
outside guest memory. An absent table keeps the original empty C: or
validated catalog semantics. A new launch always starts at the configured
root. The record table and this service do not share cursor formats.

AH=19h returns the current zero-based letter without touching media. AH=0Eh
takes zero-based DL, returns the span through the highest configured letter
and changes the default only on success. AH=3Bh changes the addressed
drive's current directory without implicitly switching. AH=47h DL and
AX=6900h BL are one-based, zero selects current. The former copies a checked
NUL-terminated path without letter or initial slash. No volume serial, disk
space information or labels are fabricated. An absent letter gives DOS 15.
No file handles or streams arise from this dispatch.

AH=4Eh reads a bounded ASCIIZ pattern at DS:DX. AX=4Fxx resumes from the
checked 43-byte DTA irrespective of the current directory. Only bytes
0..7 identify drive, slot, ordinal, directory filter and issue number.
Metadata starts at 21, unsigned little-endian size at 26 and the zero-ended
name at 30. Reissue a fresh directory read and compare its change stamp
before continuing. No native address is part of DOS memory. Error 18 means
end or invalid search. The saved directory remains independent of any
later drive selection. The launch can hold 40 searches needing another
record. Exhaustion returns 8. A completed cursor can release its slot.
