# Microsoft MS-DOS 2.0 filters

## External inventory

Use the [Microsoft archive](https://github.com/microsoft/MS-DOS/tree/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0)
at commit `2d04cacc5322951f187bb17e017c12920ac8ebe2`. See [terms and provenance](engines.md#microsoft-ms-dos-20--external-research-only).
Download raw bytes into a private temporary directory, preserve line endings
and verify length and Git blob identity against the recursive tree before
checking SHA-256. The links below use the archive's actual case and spelling.

| File relative to v2.0 | Bytes | SHA-256 |
|---|---:|---|
| [bin/MORE.COM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/bin/MORE.COM) | 4,364 | `56830889fef22d56ef5938df0394bf30a8416cc06225b8dc35adc74bb13416b7` |
| [bin/SORT.EXE](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/bin/SORT.EXE) | 1,216 | `f2135e16cd1ebff6233b4d01fcb7f73b311a1f5524ddca21056248b29fa015b8` |
| [bin/FIND.EXE](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/bin/FIND.EXE) | 5,796 | `d57bab73ba6a77be1aa8d2d3f1fd7d1d6ce6d459b2ab067d26cf63228e940198` |
| [source/MORE.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/source/MORE.ASM) | 3,712 | `b3b56fad5c9938a08de03209c21085e814b74f4299d152cd5fe2ec490c50305f` |
| [source/SORT.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/source/SORT.ASM) | 17,099 | `4d99cb8ab2772d7f228d5cab27f3650e40728c5738865ae2db6aad67b3cf3b49` |
| [source/FIND.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/source/FIND.ASM) | 39,168 | `487307c6982c72f544b6f8a89dd99ff16ee949a8f00fa298f5c7048a94edaba4` |
| [source/DOSSYM.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/source/DOSSYM.ASM) | 42,112 | `6ced8dec5ea565c9ae782051735550bd9fbae69b983e645425d47075aa8b1dc3` |

## Static assessment

The binaries enter ordinary 16-bit 8086 code. The DOS version checks, branches,
unpacked messages, buffer layout and interrupt sites are directly visible.
There is no evident decompressor, extender or packed entry stub. This is a
static classification, not a guarantee about every path. Disassemble the COM
at 0100h, the EXEs after their 512-byte headers starting at the declared IP.
Exclude data and alignment padding from CPU requirements. Check the shipped
bytes first. The source files describe related builds and options.

| Image | Entry and stack | Memory and loader |
|---|---|---|
| MORE.COM | Flat PSP:0100h, ALUDE SS:SP = PSP:FFFEh | 4,364 bytes including a 4,096-byte input area at 020Ah–1209h. PSP plus file ends at exclusive 120Ch. The stack uses the top of the COM segment. |
| SORT.EXE | MZ relative CS:IP 0000:0000, SS:SP 0026:0060 | 704 physical bytes after header, 706 declared. Three relocations, min/max extra 1/1 paragraph. 736 bytes after PSP including rounding before separate workspace. |
| FIND.EXE | MZ relative CS:IP 0000:002A, SS:SP 014B:0100 | 5,284-byte image, zero relocations, min/max extra 0011h/FFFFh. Rounded image plus minimum is 5,568 bytes after PSP, including room for the stack. |

With the bounded EOF and grant changes both EXEs fit the [bounded loader](../architecture/runtime.md#bounded-mz-startup).
These figures exclude the 256-byte PSP, environment and host costs. They
are loader bounds, not measured whole-program minima. FIND was subsequently exercised with redirected stdin.

### MORE first

The executable checks the DOS version (INT 21h AH=30h), swaps the version bytes
and accepts DOS 2 or later. ALUDE reports 3.30. The shipped build starts
with 24 rows, 80 columns and row/column 1. The IBM conditional in MORE.ASM
uses decimal INT 16 (video BIOS 10h, AH=0Fh) for display geometry. The
binary goes directly to DOS string output after the version gate. It also
skips column increments for control bytes below space after special handling.
Do not infer a BIOS dependency from that source configuration.

DOS 09h emits the initial CRLF. Functions 45h, 3Eh and 45h save stdin,
close slot zero and duplicate stderr into it. The saved handle supplies
3Fh reads. CLD, LODSB, byte arithmetic, comparisons and conditional branches
maintain the cursor. Function 02h emits each character. Zero-length reads
and a DOS text EOF byte (1Ah) lead to INT 20h. Existing code covers the four
paths below. The prompt uses 09h and 0Ch with AL=1. A flushed console read,
keyboard input and real terminal semantics for the opaque handle are separate
work. Short redirected tests cannot establish interactive paging.

### SORT loader and workspace

The [tested path](#redirected-sort-comparison) uses version 30h, the switch
character query 3700h, the PSP tail, allocation 48h, input 3Fh, output 40h
and exit 4Ch. The old-version path uses 09h and a far return. No BIOS call
was identified. This is the linked machine code. The source enables an
international translation option while the pinned image uses REPE CMPSB
for its comparison. Keep optional reverse and column selection separate.
Column parsing includes CS-relative unsigned MUL and a direct AX store.

### FIND on redirected input

The program parses the PSP tail and uses DOS version 30h and the switch
character query 3700h. Its line search uses LODSB, JCXZ, REPNE SCASB and
REPE CMPSB. Output uses 40h and 4Ch supplies the guest return code.
The existing loader, CPU and DOS paths suffice for the cases below.
No direct BIOS dependency was found. See the [switch comparisons](#find-with-switches) for counting,
numbering and inverted selection. The [4 KiB boundary](#find-at-a-4-kib-boundary)
now has its own controls. AX=4201h backs up over a partial line. Named
files use 3Dh/3Eh and require a contained, read-only drive design.
Neither arbitrary host paths nor seekable pipes are available.

## Redirected MORE comparison

Run the pinned Microsoft binary unchanged with no arguments. Each case
used an independent disposable FAT12 image under [Bochs 3.1 and FreeDOS
1.4](engines.md#freedos-find--external-research-only), 8 MiB, headless,
15 seconds per boot, 2 MiB file limit.
Boot image SHA-256 was
`552f7cbb0625960c050a3e682a4d2121cc2ffdfa9dc9d592ccd49edf179333dc`. Only the boot sector, kernel,
FreeCOM, control and test files were needed. The batch ran an input echo
control returning 7, then `MORE.COM <INPUT.TXT >RESULT.TXT` and immediately
saved `%ERRORLEVEL%`. Check ready and done markers, original guest hash,
echo and control status before accepting each disk. Inspect raw files after
shutdown. This is a DOS reference independent of ALUDE, using FreeDOS as
the kernel. The MORE executable itself is Microsoft's.

| Case | stdin | DOS and ALUDE stdout | Bytes | Exit | Host budget units |
|---|---|---|---:|---:|---:|
| EMPTY | empty | `\r\n` | 2 | 0 | 26 |
| ONE | `Alpha\r\n` | `\r\nAlpha\r\n` | 9 | 0 | 200 |
| LINES | `Alpha\r\nBeta\r\n` | `\r\nAlpha\r\nBeta\r\n` | 15 | 0 | 338 |
| LAST | `Alpha` | `\r\nAlpha` | 7 | 0 | 166 |

Escapes denote literal bytes. All 16 ALUDE comparisons matched on the
first utility run per case and configuration. In particular, empty input
still produces a line break and EOF adds no terminator. No unsupported
operation or output/status divergence arose. No CPU, DOS or loader change
was needed. The [original regression](../../tests/fixtures/saved-input.asm)
forces repeated reads through a saved handle without distributing MORE.

| Environment | Conventional KiB | Evidence |
|---|---:|---|
| Native POSIX CLI | 72 | 4/4, empty stderr |
| vamos 68000, 2 MiB | 72 | 4/4, empty stderr |
| FS-UAE A500, 68000, Kickstart 1.3 rev 34.5, 512 KiB Chip only | 72 | 4/4 |
| FS-UAE A500, 68000, same ROM, 1 MiB Chip and 8 MiB Fast | 640 | 4/4 |
| Physical hardware | — | Untested |

Set MinRAM and MaxRAM equal. The PSP exclusive ends were 1200h and A000h.
At the [72 KiB policy floor](../architecture/conventional-ram.md), the
program has 64 KiB including its PSP. Each ROM profile passed a separate
empty-tail PSP and four stdin controls. Each utility boot saved the immediate
CLI return byte (00h) and a final PSP marker. The ROM runs have no separate
stderr capture. A harness variable error stopped preparation before the
first ROM utility launch. Correcting it required no guest retry.

Use a private work directory, pinned images, disposable input and output,
no networking or host guest mounts beyond the isolated test drive, and
pre/post hashes. Landlock and seccomp probes must deny private reads,
out-of-scope creation and sockets. Host and vamos runs had 64 KiB per-file
limits and 25 second timeouts. The ROM harness bounded files at 8 MiB
and each boot at 900 seconds. Keep executables and media out of the tree.

## Measurement protocol

The native CLI used its normal million-unit allowance. In a separate
temporary POSIX build, at the INT 20h return record
`COM_EXECUTION_BUDGET - budget` on a separate diagnostic channel with the
break callback disabled as usual on POSIX. Repeat the same isolated inputs
and verify output and status again. The table includes the exit instruction
and excludes host setup. On sliced targets subtract both unused units in
the current slice and the unissued reserve if instrumenting. Counts here
are native guest work measurements, not elapsed 68000 cycles.

For a FreeDOS comparison, pin the [FreeDOS MORE](more-reference.md) hash
and keep the same ALUDE build, memory, CPU, ROM, disk and redirected bytes.
Verify each against its own reference, including different newline rules.
Measure from just before the CLI command to its return using a native
timer around the invocation, save RC before logging and subtract a matched
empty launcher control. Separate cold boots from one warm-up and at least
five warm runs per case. Report median and range, bytes and units, emulator
version and cycle settings, plus any host load. Keep boots and filesystem
setup outside the timed interval. Use the same protocol on a physical A500
before drawing hardware conclusions. No comparative speedup is claimed.

## Redirected SORT comparison

Use the pinned Microsoft SORT.EXE without switches. These results are separate
from [FreeDOS SORT](sort-reference.md). Run the Microsoft binary under the
[same independent DOS setup](#redirected-more-comparison) with one fresh
disk per input. Verify the input mirror and control status 7, both batch
markers, guest hash and immediate decimal ERRORLEVEL. Preserve every output
byte including embedded zeroes. A last line without CRLF is a distinct case.

| Case | Input bytes | Output bytes | Length | Exit | Host units at 128 KiB |
|---|---|---|---:|---:|---:|
| NAMES | `Zulu\r\nAlpha\r\nMike\r\n` | `Alpha\r\nMike\r\nZulu` | 17 | 17 | 914 |
| DUPES | `Beta\r\nAlpha\r\nBeta\r\n` | `Alpha\r\nBeta\r\nBeta` | 17 | 17 | 863 |
| EMPTY | zero bytes | `\x00` | 1 | 1 | 625 |
| LAST | `Zulu\r\nAlpha` | `Alpha\x00\r\nZulu` | 12 | 12 | 768 |

The guest calls AH=40h and loads only AH for 4Ch on success. AL retains
the low byte of the write count. These nonzero statuses are expected.
The byte values above come from captures. They are not corrections made
by the CLI. A private native build reported remaining budget at AH=4Ch,
using the same subtraction and checks as the MORE measurement.

### First differences

The initial host rejected the MZ file before executing its first instruction.
Three pages with 194 bytes on the last page declare 1,218 bytes. The
1,216-byte physical file ends on a paragraph boundary. With a 512-byte
header the declared image rounds to 45 paragraphs. One extra paragraph and
the PSP give 62 paragraphs in total, so PSP:0002 is 023Eh and AH=48h can
use the free successor. At 72 KiB the largest initial free block is 4,034
paragraphs (64,544 bytes). At 128 KiB the requested 4,096 paragraphs fit.
See the [grant decision](../decisions/0035-mz-grant.md) and
[synthetic executable](../../tests/fixtures/grant.asm).

The option parser needs the fixed slash query and a checked byte store
through CS. In the default path it updates a code-relative column word,
compares it and decrements it, then uses CS-relative additions and
subtractions during sorting. The next measured stop was IP=00F7h. A store
via BP requires an explicit DS override to avoid writing to SS.
The [original CPU probe](../../tests/fixtures/test-cs-arithmetic.asm)
distinguishes those segments. No executable patch or filename check is used.

### Target checks

Each row below compared all output bytes and guest statuses with DOS.
No arguments were supplied. Fix MinRAM and MaxRAM to the indicated KiB.
Verify the empty PSP command tail and redirected input independently.
Use the isolation and resource limits above, with executable hashes checked
before and after each run. The guest has no access to a host directory API.

| Platform | Conventional KiB | Cases matched |
|---|---:|---:|
| Native CLI | 72, 128, 640 | 12/12 |
| vamos 68000, 2 MiB | 72 | 4/4 |
| FS-UAE Kickstart 1.3, 68000, 512 KiB Chip only | 72 | 4/4 |
| FS-UAE Kickstart 1.3, 68000, 1 MiB Chip and 8 MiB Fast | 640 | 4/4 |
| Physical A500 | — | Untested |

The host and vamos captured empty stderr. Each emulated Amiga used a control
boot and fresh utility drives with redirection, immediate binary CLI RC and
a final PSP check. The initial expanded NAMES boot captured the correct
17 bytes but stopped before RC because the shell failure threshold was
too low. That launch was excluded. The complete expanded run used the
same elevated script failure threshold as stock so RC could capture 11h.
Separate ROM stderr was unavailable. Boot durations include setup and
the final control. Large inputs, other switches, arbitrary encodings, hardware
timings and interactive use remain outside this evidence.

### Reverse time order or sort on column seven

Use the 1,216-byte Microsoft SORT from the [external inventory](#external-inventory).
The three records below have five timestamp characters and a comma,
so the category starts at column seven. Save the lines with CRLF after
each one, including the last (35 bytes).

```text
09:01,wire
09:02,disk
09:03,net
```

`/R` reverses the comparison of the full lines. With these timestamps,
the newest record comes first. `/+7` starts the comparison at the seventh
character. It keeps each timestamp with its category.

| Switch | Output bytes in order | Decimal return code |
|---|---|---:|
| `/R` | `09:03,net\r\n09:02,disk\r\n09:01,wire` | 33 |
| `/+7` | `09:02,disk\r\n09:03,net\r\n09:01,wire` | 33 |

Put `SORT.EXE` in the current directory and ALUDE on the CLI path.
Save the input as `DH0:0.in`. Choose one command per fresh drive with
a fixed 128 KiB guest. Keep the two spaces inside the closing quote
to reproduce the DOS command tail. Capture the return code immediately.

```text
ALUDE <DH0:0.in >DH0:m0.out SORT.EXE "/R  "
ALUDE <DH0:0.in >DH0:m0.out SORT.EXE "/+7  "
```

Both DOS outputs contain 33 bytes. The two internal CRLF pairs remain
and the final CRLF is absent. Check the output as well as the status.
The low byte of the write count survives in AL on the success path of
this executable. A script that requires zero would stop on both samples.

On the native host at `7f0b1e5`, `/R` matched immediately. `/+7` stopped
at IP 0065h on `MUL word CS:[01F9h]`. At `f6c562c` the same case reached
IP 006Ch and stopped on `MOV CS:[01F9h],AX`. Both stops returned 10 with
empty stdout. At `f2d778d` the column case matched DOS. The two changes
use the interpreter’s shared word multiplier and checked AX store.
The native reverse result comes from the first build.

The 68000 vamos comparison at `f2d778d` used 2 MiB with a 128 KiB guest.
Both cases matched DOS with empty stderr. The argument probe captured
`05 20 2F 52 20 20 0D` and `06 20 2F 2B 37 20 20 0D`, each followed by
`31 00 20`. Both input echoes were exactly 35 bytes.

On the emulated A500 (Kickstart 1.3, 68000, 512 KiB Chip only, 128 KiB
guest), a control boot checked both tails and both input echoes. Two
separate boots ran the switches. The harness used FAILHIGH first so the
CLI could capture the return code before the completion probe. Each
SORT return file contained the single byte `21h` (decimal 33). All four
control return bytes were zero, all three completion markers matched,
and both outputs matched DOS exactly. Separate ROM stderr was unavailable.
This covers one input per switch. Combined switches, ties, other start
columns and physical A500 performance remain unverified.

## Redirected FIND comparison

Run the original Microsoft FIND.EXE from the [external inventory](#external-inventory)
with one quoted literal. Distinguish it from the [FreeDOS program](find-reference.md).
The independent reference used the [isolated DOS setup](#redirected-more-comparison)
with FreeDOS, FreeCOM and Bochs. Each case booted its own FAT12 image once.
A private control echoed the exact redirected input and returned 7. A
second control dumped the counted PSP tail through CR and returned 9.
Capture stdout and immediate decimal ERRORLEVEL for the utility. Verify both
batch markers, both controls, the executable and original input before
accepting the result. The first assertion expected no trailing blanks in
the command tail. We checked the original NAMES capture offline and corrected
the harness expectation. There was no need to run that guest again.

### How to preserve the quotes

FIND expects the double quotes themselves. On a POSIX shell, pass one
argument that contains both quote bytes. With vamos use the same argument
after the guest program name. In a disposable Amiga 1.3 startup sequence
use star escapes inside a quoted argument. The following are shell spellings
for previously verified disposable environments only.

```sh
# FreeCOM, reference batch
FIND.EXE "Alpha" <INPUT.TXT >RESULT.TXT

# POSIX
ALUDE FIND.EXE '"Alpha"' <input >result

# Amiga CLI, from the isolated test drive
ALUDE <DH0:0.in >DH0:m0.out FIND.EXE "*"Alpha*""
```

The DOS control recorded ten counted bytes, a space, `"Alpha"` and two
trailing spaces from the redirects, followed by CR. All three ALUDE launch
paths produced eight counted bytes, a space and `"Alpha"`, then CR. In a
separate native comparison the single argument `'"Alpha"  '` reproduced
the exact DOS tail and all four results. [CLI checks](../../tests/cli.sh)
use the [original PSP probe](../../tests/fixtures/psp.asm) to guard both
forms without including any Microsoft files in the build.

### Raw reference results

All rows returned status zero, including a miss and an empty stream.
Compare lengths and exact bytes before interpreting a match. In the last
case the guest supplies CRLF to terminate the matching line.

| Case | Redirected bytes | Raw stdout | Bytes | Status | Native units |
|---|---|---|---:|---:|---:|
| NAMES | `Zulu\r\nAlpha\r\nMike\r\n` | `Alpha\r\n` | 7 | 0 | 275 |
| MISS | `Beta\r\n` | empty | 0 | 0 | 186 |
| EMPTY | empty | empty | 0 | 0 | 123 |
| LAST | `Zulu\r\nAlpha` | `Alpha\r\n` | 7 | 0 | 247 |

All four cases matched the independent output and status on each of the
following configurations. Use [the same isolation controls](#redirected-more-comparison),
private inputs, preset equal MinRAM and MaxRAM, pinned hashes, clean startup
state and a stop at the first discrepancy. All echo and PSP probes passed.

| Platform | Conventional KiB | Matches |
|---|---:|---:|
| POSIX CLI, normal and DOS-padded tails | 72 | 4/4 each |
| vamos, 68000 and 2 MiB | 72 | 4/4 |
| FS-UAE A500, Kickstart 1.3, 68000, 512 KiB Chip only | 72 | 4/4 |
| FS-UAE A500, same ROM and CPU, 1 MiB Chip and 8 MiB Fast | 640 | 4/4 |
| Physical A500 | — | Untested |

Host and vamos captured empty stderr. ROM tests captured the immediate
CLI return byte and final PSP marker on a fresh drive per case. They did
not capture a separate stderr stream. At 72 KiB the initial program block
has 64 KiB including PSP, with the 5,284-byte load image and 4 KiB buffer
inside it. This is the lowest selectable memory tested. The 640 KiB profile
reported PSP end A000h.

A separate private host build logged the budget consumed at AH=4Ch as in
the [measurement protocol](#measurement-protocol), checking all four
outputs and statuses again. The diagnostic channel is external to normal
runs. Counts include exit. They do not predict physical startup speed.
No runtime change was required on this path. Other terms, named files,
console use and physical measurements remain outside these results.

## FIND with switches

Redirect the same 33 bytes for every row, with a final CRLF.
The input is `Beta\r\nAlpha\r\nAlpha Alpha\r\nalpha\r\n`. Use the
[shell quoting rules](#how-to-preserve-the-quotes) above. For example,
pass `/V /C '"Alpha"'` after the executable on POSIX. Each switch is
a separate argument. The quotes reach the guest.

| DOS arguments | Raw stdout | Bytes | Exit |
|---|---|---:|---:|
| `/C "Alpha"` | `2\r\n` | 3 | 0 |
| `/N "Alpha"` | `[2]Alpha\r\n[3]Alpha Alpha\r\n` | 26 | 0 |
| `/V "Alpha"` | `Beta\r\nalpha\r\n` | 13 | 0 |
| `/V /C "Alpha"` | `2\r\n` | 3 | 0 |

The repeated term on line 3 counts once. Line numbers start at one.
Lowercase `alpha` survives inversion. Two lines match and two do not,
so the combined result alone cannot establish whether inversion affected
the count.

The pinned executable ran under FreeDOS in Bochs with a fresh disk per
row. The echo control returned the exact input with status 7. The DOS
tail probe returned 9 and showed two trailing spaces from redirection.
ALUDE received 11 bytes for one switch and 14 for two, including the
leading space and excluding the terminating CR. The [CLI regression](../../tests/cli.sh)
checks both lengths and the literal argument bytes without Microsoft files.

All four outputs and exit codes matched on the host and 68000 vamos
at 72 KiB, with empty stderr. The vamos launcher supplied a seekable
input file to the production Hunk. Both [Kickstart profiles](#raw-reference-results)
also matched all four rows at 72 KiB stock and 640 KiB expanded.
Each ROM profile passed an initial argument and input check for every
row. Each fresh utility boot recorded the immediate return byte and
a final command-tail probe. ROM runs had no separate stderr capture.
Physical hardware remains untested.

## FIND at a 4 KiB boundary

Use [the same executable, term and shell quoting](#how-to-preserve-the-quotes)
and the original independent DOS setup. Construct each input from 63 copies
of 62 uppercase Z bytes followed by CRLF, then a line of uppercase Y bytes
and CRLF. Set the number of Y bytes to the offset below minus 4,034.
Append `Alpha\r\nEnd\r\n`. Offset zero is the first file byte. These
cases move a short record across a read boundary without a long line.

| Input | Alpha offset | Input bytes | At the first 4,096-byte read boundary |
|---|---:|---:|---|
| BEFORE | 4,089 | 4,101 | After the entire matching line |
| AFTER | 4,096 | 4,108 | Immediately before the A |
| SPLIT | 4,094 | 4,106 | Between Al and pha |
| CR | 4,090 | 4,102 | Between carriage return and line feed |

The four fresh isolated Bochs boots used a larger echo control (8,192
bytes), exact input, tail, marker, hash and exit checks. Each independent
reference emitted exactly seven bytes `Alpha\r\n` and returned 0.
BEFORE and AFTER already passed on the unmodified host. SPLIT stopped with
no stdout and status 10 at IP=023Fh on INT 21h AH=42h. The initial pass
stopped there. The code negates the unconsumed length, sets CX to FFFFh
and requests an input-relative move. The prior short examples never
needed that operation.

The [relative input service](../architecture/runtime.md#relative-input-position)
allows the same redirect to supply the unfinished line again. Every
configuration below matched all four DOS outputs and statuses. Use the
[same private drives and controls](#redirected-find-comparison), changing
the data and pinning the new executable under test. Each of the eight
FS-UAE utility runs used a fresh boot, raw output, the immediate return byte and
a final PSP marker. Both control boots echoed all four binary inputs.
There is no physical hardware measurement.

| Platform with a seekable input file | Conventional KiB | Matched |
|---|---:|---:|
| Native POSIX | 72 | 4/4 |
| 68000 vamos with AmigaDOS file input | 72 | 4/4 |
| FS-UAE stock A500, 512 KiB Chip, Kickstart 1.3 | 72 | 4/4 |
| FS-UAE expanded A500, 1 MiB Chip and 8 MiB Fast, Kickstart 1.3 | 640 | 4/4 |

**vamos launch distinction.** The direct CLI supplies a console handler
for stdin even with shell redirection. Its 4,096-byte Read succeeded,
but a zero CURRENT Seek returned -1. The CLI regression exercises this
rejection. For the positive comparison a separate temporary 68000 launcher
in vamos opened only the prepared input file on the private drive. It
used SelectInput and RunCommand to give the unmodified ALUDE Hunk a file
handle, restored the previous input and closed the test file. The launcher
needs DOS v36 in vamos. The production Hunk still runs on Kickstart 1.3.
A preliminary PSP control stopped before any FIND launch because the
emulator requested an update-mode open for the scratch input. Allowing
that single disposable file to be reopened and checking its bytes before
and after enabled the file comparison. A pipe or console cannot guarantee a rewind. The program may silently omit a line on
such a stream. Use input redirection from a regular file for these cases.
See the [full-record checks](#find-with-a-full-record) for longer lines. Named files remain untested.

## FIND with a full record

**Count the LF as part of the record.** When the first 4,096 bytes of a
record contain LF, a complete match can be processed. When they contain
no LF, the Microsoft executable can repeat its read from the same offset.
This is distinct from a [short record across two reads](#find-at-a-4-kib-boundary),
where backing up over the unconsumed suffix leaves room for more bytes.

### Reproduce the six inputs

Use the [pinned executable](#external-inventory) unchanged, literal
`"Alpha"` in the PSP and redirected regular files as in the
[quoted search comparison](#how-to-preserve-the-quotes). Define `P(n)`
as the five ASCII bytes `Alpha` followed by exactly `n - 5` lower-case
`x` bytes. Use the following independent files without a BOM or implicit
newline. Count all bytes, including CR and LF.

| Case | Input | File bytes | Independent DOS observation |
|---|---|---:|---|
| FIT | P(4094) + CRLF | 4,096 | Entire input, exit 0 |
| EDGE | P(4095) + CRLF | 4,097 | No completion within 15 s |
| FULL | P(4096) + CRLF | 4,098 | No completion within 15 s |
| OVER | P(4097) + CRLF | 4,099 | No completion within 15 s |
| END | P(4096), EOF immediately | 4,096 | No completion within 15 s |
| NEXT | `Zulu\r\n` + P(4097) + CRLF + `Alpha\r\n` | 4,112 | No completion within 15 s |

Each [isolated DOS boot](#redirected-more-comparison) included the same
PSP probe, bounded 8,192-byte input echo and completion markers as the
short-line reference. Compare the raw echo, status 7, counted tail, status 9,
batch and program hashes before interpreting any utility result. The control
files passed in all six images. FIT saved its immediate status and DONE
marker. The other five had an empty result file and neither status nor DONE.
The first EDGE parser expected every batch to finish. Checking the saved
disk offline distinguished a missing result marker from an empty match.
Do not assign DOS a zero exit code, a fabricated timeout code or a completed
output comparison on those five disks. A time bound alone cannot prove that
a program would never finish.

### Why relative seeking matters

On the native CLI the normal build copied all 4,096 FIT bytes. The other
five cases left stdout empty and returned CLI status 10 with an execution
budget diagnostic. A private diagnostic build counted DOS reads and seeks
and checked standard output and status again. A full first read led to a
signed move of −4,096 bytes for EDGE, FULL, OVER and END. The sampled
moves returned position zero. NEXT first skipped the six bytes of the
completed nonmatching line by seeking back 4,090 bytes. Subsequent full
rewinds returned position six. The next matching line was never reached.

| Native trace | Successful and attempted reads | Relative seeks | Termination |
|---|---:|---:|---|
| FIT | 2 including EOF | 0 | DOS exit 0 |
| Each of the other five | 243 | 242 | ALUDE budget, IP 01CFh |

The trace counted service entries and logged the first four replies of each
kind. Verify CF and DX:AX on the seek samples. The final stop is consistent
with a repeated scan of the same bytes. These numbers describe the pinned
guest on the POSIX interpreter. The emulator does not insert LF, drop part of
a line, force EOF or treat an input rewind as an invalid instruction.

### Bounded outcomes

For each case compare the echo, PSP, pre/post guest digest, isolation probes,
output file and immediate return status. Use private disposable workspaces,
the [original isolation controls](#redirected-find-comparison) and the
[seekable input setup](#find-at-a-4-kib-boundary). Pin the tested build.
Host and file-backed 68000 vamos (72 KiB) both matched the completed FIT
reference. On all five other cases each reported budget exhaustion and
status 10. POSIX sent the diagnostic to stderr. The Amiga CLI under vamos
shared the output channel. The first EDGE check under vamos stopped on this
channel difference. Inspect the saved bytes before separating guest output
from ALUDE diagnostics. Deadline stops and ALUDE budget reports are distinct
outcomes. Only FIT supplies a DOS success comparison here.

### Kickstart 1.3 controls and limits

On FS-UAE the same utility returned the complete 4,096 FIT bytes and CLI
status 0 on both stock and expanded [ROM profiles](#find-at-a-4-kib-boundary).
The conventional totals were 72 and 640 KiB respectively. All six per-profile
input echoes and both control tails passed. The first stock harness stopped
at echo four because it retained the earlier four-input completion test.
Wait for the last echo before shutting down the control boot. That error
preceded all utility boots.

On the stock profile EDGE reached the utility invocation, but neither the
immediate RC file nor the final PSP marker appeared in 100 seconds or on
a separate 420-second boot. The executable hashes still matched. The empty
output file at shutdown does not establish the final guest output.
This is an inconclusive ROM result. Do not count it as a detected execution
limit or a successful comparison. The other overlength ROM runs were left
unverified. The ROM tests covered ordinary AmigaDOS redirection without
the vamos launcher. No physical A500 result is available.

### Practical limit

Validate record lengths before launching this utility. Supply complete
lines of at most 4,096 bytes including LF
(up to 4,094 data bytes with CRLF) for the tested, seekable case. Reflowing
a record can change which lines match. Keep longer records as explicit
limitations. Do not infer console, pipe, named-file or hardware behaviour.
