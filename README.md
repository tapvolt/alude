# ALUDE — Amiga Lightweight Universal Dynamic Execution

ALUDE is an experimental DOS compatibility layer for classic Amigas. The goal is to run unmodified x86 DOS programs from the Amiga Shell, starting with a plain Motorola 68000 and Kickstart 1.3.

ALUDE interprets the program’s x86 instructions and handles its DOS calls using AmigaOS. It doesn’t emulate a whole PC, so you don’t need a PC BIOS, a DOS installation or a separate boot disk for DOS.

**What runs today:** small 16-bit `.COM` programs and [bounded MZ executables](docs/architecture/runtime.md#bounded-mz-startup). The original FreeDOS [FIND](docs/research/find-reference.md#step-3-alude-comparison), [SORT](docs/research/sort-reference.md#phase-2n--redirected-sort-acceptance), [MORE](docs/research/more-reference.md#alude-comparison), [TEE](docs/research/tee-reference.md#alude-comparison) and [GREP](docs/research/grep-reference.md#alude-comparison) utilities passed the documented redirected cases on Linux, 68000 vamos and two emulated Kickstart 1.3 A500 profiles. All five utilities stay external. General DOS applications remain outside the verified scope.

## What you can try

[Original TED 3.0 edit trial](docs/research/ted3.md) — A short file was opened, edited and saved under Linux and in expanded A500 emulation with scripted keys. An independent AmigaDOS reader checked the result. TED is supplied privately by the operator.

[Try the interactive screen and one-line editor](docs/interactive.md). The original assembly examples exercise BIOS keys, direct video memory and a save-as operation. Ordinary redirected DOS filters keep their existing streams.

The build includes [eleven example programs](tests/fixtures/). Here’s an Amiga Shell session with the files on `DF1:`:

```text
DF1:ALUDE DF1:HELLO.COM
Hello from ALUDE

DF1:ALUDE DF1:WRITE.COM alpha beta
alpha beta

DF1:ALUDE DF1:SUM.COM
55
```

`WRITE.COM` receives the arguments in DOS format and writes them back through a DOS call. `SUM.COM` does the arithmetic on the interpreted 8086. Each program returns control to the Amiga Shell.

| Area | Current support |
| --- | --- |
| Programs | 16-bit `.COM` files up to 65,278 bytes. [Bounded MZ files](docs/architecture/runtime.md#bounded-mz-startup) can occupy up to 155,498 bytes including the header when guest RAM permits. |
| CPU | A [subset of the 8086](docs/architecture/instruction-coverage.md), including arithmetic, branches, loops, calls, [stack operations including PUSHF and POPF](docs/architecture/runtime.md#es-and-flags-stack-operations), string copies, [directional loads](docs/architecture/runtime.md#directional-loads), [byte stores](docs/architecture/runtime.md#directional-byte-stores) and [byte scans](docs/architecture/runtime.md#directional-byte-scans). |
| Numeric hardware | ALUDE models an [absent 8087](docs/decisions/0037-absent-coprocessor.md). Programs that assume one is present can silently give incorrect results. |
| DOS services | Command-line arguments, the [per-run disk transfer address](docs/architecture/runtime.md#disk-transfer-address), [empty searches by default](docs/architecture/runtime.md#empty-file-searches), a [DOS 3.30 default reply and optional 4.00 reply](docs/architecture/runtime.md#dos-version), [guest drive and directory queries](docs/architecture/runtime.md#current-drive-and-directory), [reading and setting interrupt vectors](docs/architecture/runtime.md#guest-interrupt-vectors), [redirected standard input](docs/architecture/runtime.md#counted-stdin), standard output, [20 launch-local stream slots](docs/architecture/runtime.md#redirected-stream-handles) with close, duplication and [limited IOCTL set requests](docs/decisions/0044-set-stream-info.md), and exit codes. [Relative input seek](docs/architecture/runtime.md#relative-input-position) on seekable stdin aliases. The [optional catalog](#supply-a-guest-directory-catalog) can change the guest [working directory](docs/architecture/runtime.md#mapped-working-directory) and enumerate synthetic metadata with relative searches. An explicit [single-document option](docs/interactive.md) binds EDIT.TXT. |
| BIOS | [Mode 3 video](docs/architecture/runtime.md#text-bios), [INT 16h keyboard](docs/interactive.md) and [fixed INT 1Ah ticks](docs/architecture/runtime.md#fixed-bios-ticks). |
| Memory | Configurable conventional RAM. Programs can [resize their program and owned auxiliary blocks](docs/architecture/runtime.md#program-block-resize) and [allocate auxiliary blocks](docs/decisions/0033-paragraphs.md). Guest free remains unsupported. Code stays in the 64 KiB COM segment. Programs can load DS and ES for data and [switch SS](docs/architecture/runtime.md#loading-the-stack-segment) for the stack. Each access must fit in mapped guest RAM. |
| Display and devices | Shell streams, 80×25 colour text, checked B800 data and an optional native Amiga screen. PC graphics, sound and port I/O remain outside scope. |

ALUDE stops on unsupported instructions and limits batch execution to catch runaway loops, but programs can still send control sequences to your terminal. Supply finite input to programs that read stdin: the batch limit cannot interrupt a blocked read. A live text screen renews its allowance until exit or cancellation.

**Amiga Shell:** Press **Ctrl+C** during guest execution to return to the Shell with status 10 and `ALUDE: Execution interrupted`. If AmigaDOS is waiting for console input, the handler may need Return or EOF before ALUDE can check the signal. If Ctrl+C leaves the console waiting, press Return. Use redirected input for repeatable runs. See the [manual break check](docs/testing.md#amiga-shell-break).

## Why start with DOS utilities?

A command-line utility can use the Amiga’s existing Shell and output stream. This stream path remains available alongside the dedicated text screen.

For example, `FIND` reads text and prints matching lines. Running the original binary means ALUDE must first execute its unpacker and set up the DOS environment it expects, then let it read input. The [compatibility investigation](docs/research/freedos-find.md) guides that work. The [first host run](docs/research/find-reference.md#step-2-host-diagnostic) stopped during startup at an unsupported ES prefix (`0138h`), before producing any output.

## How it works

```mermaid
flowchart LR
    A["DOS .COM file"] --> B["COM loader"]
    B --> C["8086 interpreter"]
    C -->|DOS calls| D["DOS services"]
    D --> E["AmigaOS"]
    B --> M["Guest memory"]
    C <--> M
    D --> M
```

ALUDE is a native Amiga executable. It loads the DOS program into a separate block of memory and checks each guest memory access. When the program asks DOS to print text, ALUDE writes to the Amiga command’s output stream. The same interpreter and DOS code run on macOS and Linux for development.

## Quick start

### Amiga 68000

The target is a 68000 with Kickstart 1.3. No accelerator, FPU, MMU or Fast RAM is required. The minimum guest allocation needs 65,552 contiguous bytes (64 KiB plus a 16-byte [DOS environment](docs/architecture/runtime.md#dos-environment)) in addition to ALUDE, its [1,026-byte startup workspace](docs/decisions/0014-vector-storage.md), the operating system and the configured system reserve.

Build on macOS or Linux with GNU Make, NASM and an Amiga cross-compiler. On Apple Silicon macOS or x86-64 Linux, the first command downloads a verified compiler into `build/tools/`. Skip it if you already have `m68k-amigaos-gcc` with `nix13` support.

```sh
sh tools/fetch-amiga-gcc.sh
make amiga
```

Copy `ALUDE` and the `.COM` files from `build/amiga/` to a disk or directory accessible to your Amiga. If you use `amigahd/` as a mounted drive, `make deploy` copies them there for you.

In the Amiga Shell, replace `DF1:` with your drive or path:

```text
DF1:ALUDE DF1:HELLO.COM
```

You should see `Hello from ALUDE` and get the prompt back. See the [build guide](docs/building.md) for other toolchain options and the [hardware checklist](docs/hardware-testing.md) for all eleven programs.

### macOS or Linux

To try the examples without an Amiga or a ROM, use a C99 compiler, GNU Make and NASM. From the repository root:

```sh
make test
./build/alude build/HELLO.COM
./build/alude build/ARGS.COM alpha beta
printf 'Amiga\r\n' | ./build/alude build/test-stdin.com
```

`build/alude` runs on the development machine. Only `build/amiga/ALUDE` runs on the Amiga.

### Find errors in a log

Use [SEDMOD to print line numbers or full matching records](docs/research/everyday-filters.md#find-errors-in-a-64-line-log).
The 64-line examples passed in stock A500 emulation with 128 KiB of guest
RAM. The 4,103-byte line-number test timed out on that profile.

If `ERR` can also appear in a message or in `ERROR`, [match the exact
second field](docs/research/everyday-filters.md#match-the-error-code-in-the-second-field)
to avoid including unrelated records.

To [extract the details of matching events](docs/research/everyday-filters.md#extract-event-details-from-a-log),
redirect SEDMOD’s output into a file and feed it to FAM. The Amiga CLI
handles the files. A successful search with no matches gives an empty report.

### Count records or drop blank lines

Use [AWK with redirected input](docs/research/everyday-filters.md#count-rows-and-remove-blank-lines-on-an-a500)
to count log records or remove empty and whitespace-only rows from a
table. Both examples matched FreeDOS in stock A500 emulation under
Kickstart 1.3 with 208 KiB of guest memory.

### Edit a log or remove a row

Use [CSed with redirected input](docs/research/everyday-filters.md#replaying-both-edits)
to rename warning labels or remove a numbered row from a table. Both
examples ran under Kickstart 1.3 on an emulated 512 KiB A500.

### Extract warning values from a log

The [three-command example](docs/research/everyday-filters.md#extract-warning-values-from-a-tab-separated-log)
turns tabs into commas, selects warning rows and writes just their values
to a file. It ran under Kickstart 1.3 on an emulated 512 KiB A500 with
72 KiB of guest memory. Bring your own DOS utilities.

For a log with few matches, [filter before converting tabs](docs/research/everyday-filters.md#filter-a-large-log-before-converting-it).
In the 456-row example this reduced the temporary file from 4,104 bytes to
9 while keeping the same report. Use this order when the search means the
same thing on either side of the conversion.

### Select rows and extract a column

The [two-command report](docs/research/everyday-filters.md#a-two-command-amiga-report)
uses XGREP to select matching log entries and FAM to extract their values.
It ran in Kickstart 1.3 emulation with 512 KiB of Chip RAM and a 72 KiB
guest. You supply the DOS utilities separately. Check XGREP’s exit code
before running FAM. A [search with no matches](docs/research/everyday-filters.md#empty-reports-and-a-missing-final-newline)
returns 1, and FAM returns 0 on the resulting empty file.

To [count matching lines, words and characters](docs/research/everyday-filters.md#count-the-rows-that-match-a-search),
feed XGREP’s output file into WC.EXE. A miss gives zero counts. Check the
search status first because WC returns zero in both examples.

[Count lines containing ERR](docs/research/everyday-filters.md#count-lines-containing-err)
with MS-DOS 2.0 FIND and WC. FIND returns zero even on a miss here.
Check the first count in the report to see how many lines matched.

[Count consecutive error categories](docs/research/everyday-filters.md#count-consecutive-error-categories)
with SEDMOD, FAM and UNIQ. The example groups errors across intervening
OK records and shows how to check an empty report.

For [totals across the whole log](docs/research/everyday-filters.md#count-errors-across-the-whole-log),
sort the extracted categories with FreeDOS SORT before running UNIQ.
This combines separate runs of the same category into one count.

[Collapse adjacent duplicate lines or count each run](docs/research/everyday-filters.md#collapse-adjacent-records-and-count-runs)
with UNIQ 1.2. For example, `A A B A` on separate lines gives `A B A`.
Both examples matched FreeDOS in stock A500 emulation with a 128 KiB guest.

For a simpler task, [turn tabs into commas](docs/research/everyday-filters.md#convert-a-tab-separated-table-on-an-a500)
with TRCH and Amiga CLI redirection. Both byte conversion examples matched
FreeDOS on the stock A500 emulator.

## List a real drawer with TREE

Merge these lines into **S:ALUDE.cfg**. Give the guest only the directory
you want to list. On Linux or macOS use an absolute directory path in
$HOME/.config/alude/ALUDE.cfg, for example `C:=/Users/gareth/DOS`.

~~~ini
[General]
DOSVersion=4.00
[Drives]
C:=DH0:DOS
~~~

With your own MS-DOS 4.00 TREE.COM in the current directory, run
`ALUDE TREE.COM`. Try `ALUDE TREE.COM /A /F` for an ASCII listing
including filenames. See [drive mappings](docs/drives.md) for removable
media, root boundaries, short names, resource limits and physical tests.
Each mapping exposes names and metadata. The drive API exposes no file contents.

## Supply a guest directory catalog

Without mappings the default drive is empty. To try a directory search, build the original
[CAT probe](tests/fixtures/test-catalog.asm) with `make build/test-catalog.com`.
Copy the resulting file to the current directory as `CAT.COM` on the Amiga
and put ALUDE on the command path. Use a fresh output file.

```text
ALUDE >report.txt --dos=4.00 --catalog D:0:LOGS F:1:ERR.TXT:42 -- CAT.COM
```

The redirected report contains these three lines with CRLF endings.

```text
4.00
LOGS
  ERR.TXT
```

On the host, run `./build/alude --catalog D:0:LOGS -- build/test-catalog.com`
to see the default version and an empty directory. The probe prints the first
root directory and its immediate files in catalog order.

For a nested example, [list LOGS and its child SUB with Microsoft TREE](docs/research/tree.md#list-two-nested-directories). Add [/F to list files at each level](docs/research/tree.md#include-files-with-f). You can also [start at `\LOGS` to skip its sibling TMP](docs/research/tree.md#start-at-a-subdirectory). Check the [exit status for an empty or missing path](docs/research/tree.md#distinguish-an-empty-directory-from-a-missing-path) before using the listing.

Use `ALUDE [--dos=3.30|--dos=4.00] [--catalog record ... --] program [arguments ...]`.
Supply the version switch first. It selects the INT 21h/AH=30h reply.
The 4.00 profile supplies a [read-only empty lead-byte list](docs/architecture/runtime.md#dbcs-lead-byte-table)
for INT 21h AX=6300h. The default 3.30 profile reports it unavailable.
The 4.00 profile also preserves the caller’s fallback for five optional
[message address queries](docs/architecture/runtime.md#optional-message-addresses).
In DOS 4.00 the default INT 2Fh vector reports
[IFSFUNC absent](docs/architecture/runtime.md#ifsfunc-installation-check)
for AX=0500h. Extended error text retrieval remains unsupported.
[Immediate TEST](docs/architecture/runtime.md#register-immediate-test) accepts
an ES memory word and a full 16-bit mask (`26 F7 /0`).
A [CS byte load](docs/architecture/runtime.md#cs-byte-register-loads) can
target any low or high byte register (`2E 8A /r`).
The CPU supports [byte comparison through CS](docs/architecture/runtime.md#cs-byte-comparison)
in both operand orders (`2E 38` and `2E 3A`).

Both DOS profiles support [extended error retrieval](docs/architecture/runtime.md#extended-error-query)
with AH=59h and BX=0. A failed search with no more files returns error 18
even after an intervening successful handle query.

Both profiles report [APPEND absent](docs/architecture/runtime.md#append-installation-query)
on the default vector and accept a request to turn it off with BX=0. Catalog searches stay within the selected directory.
A catalog needs 1–64 records followed by a literal `--`. Use `D:parent:NAME`
for a directory or `F:parent:NAME:size` for a file. Parent 0 means root.
Count all records from 1 and refer only to earlier directories. Use up to
two decimal digits for the parent and ten for a size from 0 to 4294967295.
Use uppercase [short names](docs/architecture/runtime.md#read-only-c-drive-fixture).
A device name, duplicate sibling, invalid size or path separator rejects
the launch with status 10.

Use `ALUDE -- --catalog` to run a host program literally named `--catalog`.
All words after the program go to the ordinary DOS command tail.
The catalog describes guest C: for one invocation. Selecting another
drive leaves C: current. A [media ID query](docs/architecture/runtime.md#catalog-drive-selection-and-media-id)
reports that the catalog has no serial number. A record exposes its
name, attributes and declared size to the guest. It grants no file contents
or host directory access. The program operand still names the host image.
Shell redirection still controls standard input and output.

### List root file sizes

Build the [8086 report](tests/fixtures/test-manifest.asm) with
`make build/test-manifest.com`. On the host, try:

```sh
./build/alude --catalog F:0:A.ZIP:0 F:0:B.ZIP:65537 -- build/test-manifest.com
```

The report writes `A.ZIP,0` then `B.ZIP,65537`, each followed by CRLF.
It lists only root files in catalog order using unsigned decimal byte sizes.
Names and sizes come entirely from DOS search metadata. The program never
opens the listed files. An empty report succeeds. Check for exit status zero
before using the output because an error can leave a partial line.

For a short Amiga command, put a copy of the COM in the current directory
as M and use a fresh report name:

```text
ALUDE >report --catalog F:0:A.ZIP:0 F:0:B.ZIP:65537 -- M
```

[Extract just the sizes with FAM](docs/research/everyday-filters.md#extract-byte-sizes-from-a-root-listing), including the difference between a zero-byte file and an empty report.
Then [count consecutive files of the same size](docs/research/everyday-filters.md#count-adjacent-file-sizes) with UNIQ.
[Sort before counting](docs/research/everyday-filters.md#count-each-size-across-the-whole-listing) to include matching sizes anywhere in the listing.
Check [an empty listing versus a zero-byte file](docs/research/everyday-filters.md#empty-listing-or-zero-byte-file) before interpreting the counts.

### Export a private Linux snapshot

Build with `make build/catalog-export` and check with `make test-catalog-export`.
Use Linux with openat2 and statx mount IDs (5.8+, suitable headers and libc).
From a trusted working directory select **one immediate child** containing
only your private, stable synthetic data. Keep the tree and mounts unchanged
throughout. The exporter lists directory metadata and regular file sizes.
It rejects links, mount crossings, special files, noncanonical names, oversized
files and directories beyond 63 DOS path characters. Even hidden entries
must qualify. Use uppercase 8.3 names as above. No names are shortened.

For example, prepare a private directory named SNAP in the project root.
Place your own MS-DOS 4.00 TREE.COM beside SNAP. In Bash, capture the
complete result before constructing the command. This example requires
at least one record. Choose a new output name outside SNAP. The subshell
uses `set -C` to prevent overwriting an existing regular file.

```bash
records=$(./build/catalog-export SNAP) || exit 1
[[ -n $records ]] || { echo "SNAP is empty" >&2; exit 1; }
IFS=' ' read -r -a words <<< "$records" || exit 1
(
    set -C
    ./build/alude --dos=4.00 --catalog "${words[@]}" -- TREE.COM '/A /F  ' </dev/null >listing.out
) || exit "$?"
```

An empty root yields a blank line. Omit the catalog option in that case
to use the default empty drive. Keep the report outside SNAP. Discard all
output on failure. Never evaluate the line as shell code. On AmigaDOS,
count the whole command as typed, including redirection, quotes and spaces.
The longest [recorded A500 TREE command](docs/research/tree.md#start-at-a-subdirectory)
was 98 bytes before LF. The 64-record catalog limit alone cannot guarantee
a line will fit.

See the [four-record TREE example](docs/research/tree.md#list-an-exported-snapshot) for the exact listing and Amiga command.

To [list root file sizes](#list-root-file-sizes) instead, build the report
above and use this Bash block in place of the TREE example. Start with a
fresh `sizes.out` outside SNAP. Keep all records in order so parent IDs
still refer to the right directories.

```bash
records=$(./build/catalog-export SNAP) || exit 1
args=()
if [[ -n $records ]]; then
    IFS=' ' read -r -a words <<< "$records" || exit 1
    args=(--catalog "${words[@]}" --)
fi
(
    set -C
    ./build/alude "${args[@]}" build/test-manifest.com </dev/null >sizes.out
) || exit "$?"
```

A nonempty catalog can still give an empty report. In the four-record
example, BIN and DOC are the only root entries. B.DAT and D.TXT have
parent IDs 1 and 2, so neither qualifies as a root file (`F:0:`).
For an empty SNAP the array supplies no arguments and ALUDE uses its
default empty drive.

## Optional RAM settings

See [DOS version and drive settings](docs/drives.md) for sectioned configuration and legacy keys.

No configuration file is needed. To override the defaults, use `S:ALUDE.cfg` on AmigaOS or `$HOME/.config/alude/ALUDE.cfg` on macOS and Linux:

```ini
MinRAM=72
MaxRAM=640
PreferFastRAM=Yes
SystemReserve=128
Display=Auto
```

Sizes are in KiB. By default ALUDE tries Fast RAM first on the Amiga, falls back to any available memory and aims to leave 128 KiB free for the system. It tries smaller allocations down to `MinRAM`, so you don’t need 640 KiB free to run the examples. See [memory sizing and settings](docs/architecture/conventional-ram.md) for the exact rules.

## What’s been tested

| Environment | Recorded results |
| --- | --- |
| Apple Silicon macOS | Host regression suite passed, including sanitizer runs. The [echo probe](tests/fixtures/test-stdin.asm) copied binary input byte for byte from a pipe and a redirected file. |
| vamos, 68000 | Regression suite passed with replacement OS calls. The same echo probe copied binary input from a pipe and a redirected file through AmigaDOS `Input()` and `Read`. No ROM involved. |
| FS-UAE A500, Kickstart 1.3 rev 34.5 | Both 512 KiB Chip only and 1 MiB Chip + 8 MiB Fast passed all ten terminating examples. At 73 KiB guest RAM, [combined redirection](docs/testing.md#kickstart-13-in-fs-uae) preserved 0, 7 and 521 bytes exactly and left only ` Amiga` or an empty guest tail. |
| Physical Amiga 500 | An earlier build (Phase 1C) was reported working. The current build still needs hardware verification. |

At 72 and 640 KiB the host and vamos suites run seven test-only string and table probes:

- [XLAT](tests/fixtures/test-xlat.asm) checks unsigned table indices and a wrapped read from the PSP.
- [ES:LODSB](tests/fixtures/test-es-lodsb.asm) reads from the DOS environment and then the PSP.
- [ES:LODSW](tests/fixtures/test-es-lodsw.asm) reads two odd-offset words in both directions and checks that a bare load uses DS.
- [SS:LODSB](tests/fixtures/test-ss-lodsb.asm) reads through a changed SS, then reads through DS without restoring SS first.
- [STOSB](tests/fixtures/test-stosb.asm) writes `OK` between two guards through ES, checks the bytes through DS and prints `STOSB OK`.
- [REP STOSB](tests/fixtures/test-rep-stosb.asm) clears four bytes forward, fills two backward and prints `REP STOSB OK`.
- [REPNE SCASB](tests/fixtures/test-repne-scasb.asm) searches the environment path in both directions, checks a bounded miss and prints `REPNE SCASB OK`.

Both suites also verified that the [STC probe](tests/fixtures/test-stc.asm) sets carry without clearing the zero flag, takes a carry branch and adds the carry to DX. It printed `STC OK` plus CRLF and returned 0.

The [immediate word store probe](tests/fixtures/test-mov-imm-mem.asm) checked byte order and flags at odd addresses through DS and BP-based SS. The [ES comparison probe](tests/fixtures/test-es-cmp.asm) checked word overflow and byte borrow through ES, then verified that bare comparisons still use DS or SS. They printed `MOV IMM MEM OK` and `ES CMP OK` respectively, each with CRLF, empty stderr and status 0 on host and 68000 vamos at 72 and 640 KiB.

At 72 and 640 KiB the [memory POP probe](tests/fixtures/test-pop-mem.asm) verified two guarded word stores, preserved carry and zero flags, and a balanced stack. It printed `POP MEM OK` plus CRLF and returned 0 on both host and vamos.

At both sizes the [indirect jump probe](tests/fixtures/test-jmp-indirect.asm) jumped through AX, a word written by `POP` and a BP-based word in SS while DS pointed elsewhere. It printed `JMP INDIRECT OK` plus CRLF and returned 0 on host and vamos.

The [indirect call probe](tests/fixtures/test-call-indirect.asm) called three routines through AX, an odd DS word and a BP-based SS word. It checked the saved return addresses and stack balance, printed `CALL INDIRECT OK` plus CRLF and returned 0 on host and vamos at 72 and 640 KiB.

At both sizes the [PUSH CS probe](tests/fixtures/test-push-cs.asm) checked the return IP and saved CS after `PUSH CS; CALL AX`. It balanced the stack with near `RET` and `POP AX`, printed `PUSH CS OK` plus CRLF and returned 0 on host and vamos.

The [RETF probe](tests/fixtures/test-retf.asm) checked the same two words with DS changed. A single `RETF` restored the entry SP and preserved carry and zero. It printed `RETF OK` plus CRLF and returned 0 on host and vamos at 72 and 640 KiB.

The [word push probe](tests/fixtures/test-push-rm.asm) pushed two guarded words through DS and BP-based SS, then popped them in reverse order. It checked carry, zero and stack balance, printed `PUSH RM OK` plus CRLF and returned 0 on host and vamos at 72 and 640 KiB.

The [memory DEC probe](tests/fixtures/test-dec-mem.asm) checked that decrementing 1 to 0 keeps carry set and decrementing 0 to `FFFFh` keeps it clear. It printed `DEC MEM OK` plus CRLF and returned 0 on host and vamos at 72 and 640 KiB.

The [memory exchange probe](tests/fixtures/test-xchg-mem.asm) swapped AX with an odd word and BP with the word it addressed, checking the original slot and an untouched decoy in another segment. It printed `XCHG MEM OK` plus CRLF and returned 0 on host and vamos at 72 and 640 KiB.

The [BIOS tick probe](tests/fixtures/test-bios-ticks.asm) checked two identical replies with different inputs, saved both words between guards and verified the flags and stack balance. It printed `BIOS TICKS OK` plus CRLF and returned 0 on host and vamos at 72 and 640 KiB.

At 72, 73, 256 and 640 KiB the [resize probe](tests/fixtures/test-resize.asm) requested the launch size and 64 KiB, checked the maximum reported after an oversized request and restored the launch size. It printed `RESIZE OK` plus CRLF and returned 0 on host and vamos.

At 72 and 640 KiB the [shift probe](tests/fixtures/test-shift-cl.asm) checked two synthetic paragraph conversions and a shift of CX by its own low byte. It printed `SHIFT CL OK` plus CRLF and returned 0 on host and vamos.

At both sizes the [CLI/STI probe](tests/fixtures/test-cli-sti.asm) queried the DOS version with IF clear, checked the carry and zero flags and the entry stack, and returned 0 after printing `CLI STI OK` plus CRLF on host and vamos. The CPU tests check IF directly.

The [MOV SS probe](tests/fixtures/test-mov-ss.asm) switched stacks, pushed a marker from SP=0, checked it through DS and restored the entry stack. It printed `MOV SS OK` plus CRLF and returned 0 via the PSP on host and vamos at 72 and 640 KiB.

At 72, 73, 256 and 640 KiB the [synthetic startup probe](tests/fixtures/test-startup.asm) requested a 64 KiB program block, set up a stack at SP=0 and cleared 19,662 bytes. It checked every byte, both guards and a live stack marker, then restored the return word. It printed `STARTUP OK` plus CRLF and returned 0 on host and vamos.

At 72 and 640 KiB the [startup time probe](tests/fixtures/test-startup-time.asm) checked that `PUSH CS` and a near call through memory built the two-word frame consumed by `RETF`. It verified the stack stayed balanced and the fixed BIOS ticks were stored as `58 00 0C 00` between guards. It printed `STARTUP TIME OK` plus CRLF and returned 0 on host and vamos.

At 72 and 640 KiB the [startup arguments probe](tests/fixtures/test-startup-args.asm) checked that an indirect near call returned with the stack balanced. It then pushed two memory words, checked their order in a second callee and popped both in the caller. It printed `STARTUP ARGS OK` plus CRLF and returned 0 on host and vamos.

At 72 and 640 KiB the [startup exit probe](tests/fixtures/test-startup-exit.asm) preserved the selected exit status through three cleanup calls and restoration of four interrupt vectors. On host and vamos it printed `STARTUP EXIT OK` plus CRLF once per run. INT 21h/AH=4Ch returned 0 with no argument and intentionally returned 1 with argument `1`.

At 72 and 640 KiB the [startup environment probe](tests/fixtures/test-startup-env.asm) found `C:\APP.COM` by scanning the environment rather than assuming a path offset. It copied the name and its NUL without touching the pad, then repeated the check with two local variables and a different name. On host and vamos it printed `STARTUP ENV OK` plus CRLF and returned 0 via the PSP.

At 72 and 640 KiB the [startup tail probe](tests/fixtures/test-startup-tail.asm) left its buffer untouched for an empty tail. For `Amiga` and 125 ASCII zeros it copied the argument without the leading space or trailing CR, added a NUL and checked every byte. On host and vamos the three cases printed `STARTUP TAIL EMPTY OK`, `STARTUP TAIL ARG OK` and `STARTUP TAIL LIMIT OK` respectively, each with CRLF and status 0. Only the probe parses these bytes, not ALUDE.

The [startup quotes probe](tests/fixtures/test-startup-quotes.asm) built two strings for both `Amiga OS` and `'Amiga OS'` in a POSIX shell. Only `'"Amiga OS"'` put literal double quotes in the tail, so the probe kept the space in one string. At 72 and 640 KiB on host and vamos it printed `STARTUP QUOTES TWO OK` or `STARTUP QUOTES ONE OK` respectively, with CRLF and status 0.

The [startup argv probe](tests/fixtures/test-startup-argv.asm) copied `C:\APP.COM` from the environment and `Amiga` from the command tail. It passed a count and a pointer to a table of offsets on the stack. A near routine followed both offsets and checked the strings. On host and vamos at 72 and 640 KiB it printed `STARTUP ARGV OK` plus CRLF and returned 0. The probe defines its own calling convention.

The [startup environment copy probe](tests/fixtures/test-startup-env-copy.asm) copied just the variable list, including both terminating zeros. Its local allocator accepted exact fits of 2 bytes for the launch environment and 9 for a two-variable sample. With one byte less, it left each buffer and its capacity untouched. On host and vamos at 72 and 640 KiB the probe printed `STARTUP ENV COPY OK` plus CRLF once and returned 0.

The [startup allocator probe](tests/fixtures/test-startup-alloc.asm) filled an eight-byte pool in two requests. It checked that a wrapped offset and three requests beyond the limit left the saved offset and all eight bytes unchanged. On host and vamos at 72 and 640 KiB it printed `STARTUP ALLOC OK` plus CRLF once and returned 0. The pool belongs to the probe, not DOS.

The [startup version probe](tests/fixtures/test-startup-version.asm) used the major version returned by DOS 3.30 to copy `C:\APP.COM` and its NUL from the environment. The same routine skipped the lookup for synthetic major 2 and copied the name for synthetic major 4. On host and vamos at 72 and 640 KiB it printed `STARTUP VERSION OK` plus CRLF once and returned 0.

The [startup name boundary probe](tests/fixtures/test-startup-name-boundary.asm) copied `C:\EDGE.COM` and its NUL when the NUL was byte 16 of a local record. When the first name terminator was byte 17, it left the entire destination untouched. On host and vamos at 72 and 640 KiB it printed `STARTUP NAME BOUNDARY OK` plus CRLF once and returned 0.

The [quoted argv probe](tests/fixtures/test-startup-quoted-argv.asm) passed a table of offsets to a guest routine that checked each string, including `C:\APP.COM`. On host and vamos at 72 and 640 KiB, `Amiga OS` and `'Amiga OS'` both produced `STARTUP QUOTED ARGV THREE OK`. Only `'"Amiga OS"'` supplied literal quotes, giving `STARTUP QUOTED ARGV TWO OK`. Each run printed one line with CRLF and returned 0. The probe parses the tail, not ALUDE.

The [startup separators probe](tests/fixtures/test-startup-separators.asm) parsed two local command tails, one with a space between `Amiga` and `OS`, the other with a tab. Both produced `Amiga\0OS\0` with two strings starting at offsets 0 and 6. On host and vamos at 72 and 640 KiB, each run printed `STARTUP SEPARATORS OK` once with CRLF and returned 0. No shell had to pass a tab.

The [quoted tab probe](tests/fixtures/test-startup-quoted-tab.asm) split `Amiga` and `OS` at an unquoted tab but kept the same `09h` byte inside one string when literal double quotes surrounded the words. Both tails are local to the probe. On host and vamos at 72 and 640 KiB, each run printed `STARTUP QUOTED TAB OK` once with CRLF and returned 0.

The [quote transition probe](tests/fixtures/test-startup-quote-transition.asm) parsed one local tail, ` "Amiga\tOS"\tDOS`, with two tabs. It kept the quoted tab and split at the tab after the closing quote, producing `Amiga\tOS\0DOS\0`. On host and vamos at 72 and 640 KiB, each run printed `STARTUP QUOTE TRANSITION OK` once with CRLF and returned 0.

The [single-word probe](tests/fixtures/test-startup-single-word.asm) built `Amiga\0` from two different PSP tails: ` Amiga` and ` "Amiga"`. The guest consumed the literal quotes, not ALUDE. At 72 and 640 KiB on host and vamos, the two runs printed `STARTUP SINGLE WORD PLAIN OK` and `STARTUP SINGLE WORD QUOTED OK` respectively, each once with CRLF and status 0.

The [quoted limit probe](tests/fixtures/test-startup-quoted-limit.asm) read a full 126-byte PSP tail: a space and 123 ASCII zeros inside literal quotes. It consumed the closing quote at `00FEh` and CR at `00FFh`, leaving the entry opcode unread by the parser. The guest verified one string of 123 zeros plus NUL. At 72 and 640 KiB on host and vamos, it printed `STARTUP QUOTED LIMIT OK` once with CRLF and returned 0.

The [quoted second word probe](tests/fixtures/test-startup-quoted-second.asm) split the live PSP tail ` Amiga "OS 3"` after `Amiga` but kept the space inside `OS 3`. The guest verified `Amiga\0OS 3\0` and printed `STARTUP QUOTED SECOND OK` once with CRLF and status 0 on host and vamos at 72 and 640 KiB.

The [quoted middle argument probe](tests/fixtures/test-startup-quoted-middle.asm) parsed ` Amiga "OS 3" DOS` from the live PSP. The guest kept the space in `OS 3` and split at the space **after** the closing quote, producing `Amiga\0OS 3\0DOS\0`. On host and vamos at 72 and 640 KiB, both [launch spellings](docs/building.md#development-host) printed `STARTUP QUOTED MIDDLE OK` once with CRLF and returned 0.

The [quoted pair probe](tests/fixtures/test-startup-quoted-pair.asm) parsed ` "Amiga OS" "DOS 3"` from the live PSP. The guest split at the space between the quotes, then entered quote mode again, preserving both internal spaces in `Amiga OS\0DOS 3\0`. On host and vamos at 72 and 640 KiB, both [launch spellings](docs/building.md#development-host) printed `STARTUP QUOTED PAIR OK` once with CRLF and returned 0.

The FS-UAE runs use the Kickstart CLI, not a full Workbench installation. They run the PSP and stdin probes, not the synthetic startup probes. See [running the tests](docs/testing.md) for commands and coverage.

## Roadmap

- **Verified:** [Phase 2L — FIND acceptance](ROADMAP.md#phase-2l--find-acceptance). The pinned FreeDOS `FIND.COM Amiga` matched the [four redirected input cases](docs/research/find-reference.md#step-3-alude-comparison) on Linux, 68000 vamos and two emulated Kickstart 1.3 A500 configurations. The comparison covers the filter with redirected stdin and stdout. The executable stays external.
- **Tested in Phase 2J:** Programs can read segment registers, store a word through a CS override, [move words between AX and DS-relative memory](docs/architecture/runtime.md#direct-ax-moves) and query the DOS version. They can now [save DS on the stack](docs/architecture/runtime.md#saving-and-restoring-ds), follow the PSP pointer to the [DOS environment](docs/architecture/runtime.md#dos-environment) and restore DS to access their own data. The environment contains no variables and gives every program the guest name `C:\APP.COM`.
  Programs can also [load an offset together with ES (`LES`) or DS (`LDS`)](docs/architecture/runtime.md#loading-an-offset-and-a-data-segment). This lets them restore a saved interrupt vector from memory. Vector changes last for one run. Software INT calls can enter [installed guest handlers](docs/architecture/runtime.md#guest-interrupt-vectors) outside the fixed 1Ah, 20h and 21h services.
  [Direct AX stores through CS](docs/architecture/runtime.md#direct-ax-moves) (`2E A3 iw`) fetch the full offset before writing the checked word, even when the store overlaps its own instruction.
  [Unsigned word MUL through CS](docs/architecture/runtime.md#cs-word-stores) (`2E F7 /4`) reads the factor from CS even with BP and returns the full product in DX:AX.
  [Byte SBB](docs/architecture/runtime.md#sort-startup-arithmetic) (`1A /r`) subtracts a register or checked memory byte and incoming carry from a byte register.
  The interpreter supports [8-bit and 16-bit register and memory negation (`NEG`)](docs/architecture/runtime.md#register-negation), including `NEG CX` and `NEG word [BP-0Eh]`.
  Bare [`XLAT`](docs/architecture/runtime.md#byte-table-lookup) (`D7`) reads one byte through DS at BX plus unsigned AL, preserving AH and flags.
  [ES:LODSB and ES:LODSW](docs/architecture/runtime.md#directional-loads) read a byte or word through ES without changing DS. Bare `LODSB` and `LODSW` still use DS. Phase 2L adds the SS override for `LODSB` only.
  Bare `STOSB` writes AL to ES:DI and moves DI forward or backward by one. `REP STOSB` repeats that store until CX reaches zero. Like `REP MOVSB`, it costs [one budget unit per byte attempted](docs/architecture/runtime.md#execution-bounds), minimum one. Word stores in this family remain unsupported.
  `REPNE SCASB` (`F2 AE`) compares AL with bytes at ES:DI until a match or CX reaches zero. It charges only for bytes attempted (minimum one) and leaves the last comparison flags visible. Bare `SCASB` (`AE`) and `SCASW` (`AF`) compare once and preserve CX.
  Unprefixed [`STC`](docs/architecture/runtime.md#set-carry) (`F9`) sets carry, `CMC` (`F5`) toggles it and `CLC` (`F8`) clears it. All preserve the other flags.
  Unprefixed [`POP m16`](docs/architecture/runtime.md#popping-a-word-into-memory) (`8F /0`) pops a word into memory. If the store fails, the word stays on the stack. Register pops still use `58`–`5F`.
  [Near indirect `CALL r/m16`](docs/architecture/runtime.md#near-indirect-calls) (`FF /2`) and [near indirect `JMP r/m16`](docs/architecture/runtime.md#near-indirect-jumps) (`FF /4`) take an absolute offset from a register or memory. Only the call pushes a return IP, just like relative `CALL` (`E8`). Neither changes flags. A [far indirect jump](docs/architecture/runtime.md#far-indirect-jumps) (`FF /5`) reads a checked offset and segment from memory and validates the target before changing CS:IP. A [far indirect call](docs/architecture/runtime.md#far-indirect-calls) (`FF /3`) checks the same pointer and target, then saves CS and the return IP on the stack.
  Unprefixed [`PUSH CS`](docs/architecture/runtime.md#saving-cs) (`0E`) saves the code segment without changing it. A following near call still pushes only IP. [Far return](docs/architecture/runtime.md#same-cs-returns) (`CB`) restores a mapped CS:IP. Immediate far jump (`EA`) can also change CS. `RETF imm16` and `POP CS` remain unsupported.
  Unprefixed [`PUSH r/m16`](docs/architecture/runtime.md#pushing-a-register-or-memory-word) (`FF /6`) saves a register or memory word as data and falls through. Both encodings of `PUSH SP` save the decremented SP.
  [ES byte masks](docs/architecture/runtime.md#es-byte-masks) use `26 80 /4` for AND and `26 80 /1` for OR on writable guest RAM.
  [`ADC r16,r/m16`](docs/architecture/runtime.md#add-with-carry) (`13 /r`) adds a register or checked word and incoming carry to a word register.
  Unprefixed [`DEC m16`](docs/architecture/runtime.md#decrementing-a-memory-word) (`FF /1`) decrements a word in memory without changing carry. A failed access leaves both bytes and all flags intact. Register DEC uses `48`–`4F`, not `FF /1`.
  Unprefixed [`XCHG`](docs/architecture/runtime.md#exchanging-a-register-and-memory) swaps a byte or word register with another register or checked RAM of the same width. FLAGS are preserved. A bad address leaves both operands intact. `LOCK` remains unsupported.
  INT 1Ah/AH=00h returns [fixed ticks](docs/decisions/0017-bios-ticks.md) in CX:DX (`000C:0058`) with AL=0. Programs waiting for the count to change can exhaust the execution budget.
  INT 21h/AH=48h allocates contiguous 16-byte paragraphs from released space.
  INT 21h/AH=4Ah can shrink and regrow the [program block](docs/decisions/0018-program-resize.md) and [owned auxiliary blocks](docs/decisions/0033-paragraphs.md#owned-auxiliary-resize) without changing the launch word, memory map or stack.
  [`SHL ES:m16,1`](docs/architecture/runtime.md#es-word-shift-by-one) (`26 D1 /4`) shifts a checked memory word left once regardless of CL.
  [Word register RCL by one](docs/architecture/runtime.md#word-register-rotates-by-one) (`D1 /2`) inserts the incoming carry at bit zero and moves old bit 15 to carry.
  [Byte register SHR by one](docs/architecture/runtime.md#byte-register-shift-right-by-one) uses a fixed count even when shifting CL.
  [Byte register shifts by CL](docs/architecture/runtime.md#byte-shifts-by-cl) support `SHL` and `SHR` on low and high bytes. They use the original CL even when shifting CL itself.
  [Word shifts by CL](docs/architecture/runtime.md#word-shifts-by-cl) support `SHL`, `SHR` and `SAR` on registers only. They use the full eight-bit count and cost one unit even at CL=0.
  Unprefixed [`CLI` and `STI`](docs/architecture/runtime.md#guest-interrupt-flag) clear and set the guest interrupt flag. They never mask software `INT` calls or change host interrupts.
  Unprefixed [`MOV SS,r/m16`](docs/decisions/0021-stack-segment-loads.md) loads SS from a register or memory without changing SP or flags. A push from SP=0 in the entry stack segment overwrites the zero return word. Restoring SS and SP alone won’t restore that word for `RET`.
- **Verified:** [SORT](docs/research/sort-reference.md#phase-2n--redirected-sort-acceptance) matched four FreeDOS ASCII cases with redirected stdin and stdout, including duplicates and a final line without CRLF. The stock 512 KiB Chip-only A500 profile used 128 KiB guest RAM. SORT falls back when the collation table is unavailable.
- **Verified:** [MORE](docs/research/more-reference.md#alude-comparison) matched FreeDOS on three short redirected cases across all four environments. Each input CRLF became CR CR LF. The unterminated final line stayed unterminated. Interactive paging remains untested.
- **Verified:** [TEE](docs/research/tee-reference.md#alude-comparison) preserved all 13, 11 and 0 bytes with zero exit status across four configurations. This covers redirected streams without file operands.
- **Verified:** [GREP Alpha](docs/research/grep-reference.md#alude-comparison) matched FreeDOS on four short redirected inputs. A matching final line without CRLF stayed unterminated. Misses and empty input returned 1. The emulated 512 KiB Chip-only A500 used 208 KiB of guest RAM. The expanded profile used 640 KiB on an earlier build. The [memory checks](docs/research/grep-reference.md#lower-memory-observations) leave the minimum open.
- **Verified:** [Microsoft MS-DOS 2.0 MORE.COM](docs/research/msdos-2.md#redirected-more-comparison) matched the independent DOS reference on four short redirected inputs across host, vamos and both Kickstart 1.3 profiles. It emits an initial CRLF even for empty input. The emulated 512 KiB A500 ran it with 72 KiB conventional RAM. Interactive paging remains open.
- **Verified:** [Microsoft MS-DOS 2.0 SORT.EXE](docs/research/msdos-2.md#redirected-sort-comparison) matched four short redirected cases without switches on host, vamos and both emulated A500 profiles. This version omits the final CRLF and returns the low byte of bytes written on success. Empty input produces one NUL byte and status 1. [Reverse order and column seven](docs/research/msdos-2.md#reverse-time-order-or-sort-on-column-seven) also matched DOS on the host, 68000 vamos and the emulated 512 KiB A500. Both examples returned 33 for 33 bytes.
- **Verified:** [Microsoft MS-DOS 2.0 FIND.EXE](docs/research/msdos-2.md#redirected-find-comparison) with the literal quoted term `"Alpha"` matched DOS on four short redirected inputs. A miss and empty input both return 0. A matching final line gains CRLF. The [switch checks](docs/research/msdos-2.md#find-with-switches) cover counting, line numbering, inverted selection and a combined `/V /C` example. See [shell quoting](docs/research/msdos-2.md#how-to-preserve-the-quotes). [Four additional cases](docs/research/msdos-2.md#find-at-a-4-kib-boundary) verified matches around the 4 KiB boundary on seekable input. Use a redirected file when a line spans reads. A [4,096-byte line including CRLF](docs/research/msdos-2.md#find-with-a-full-record) worked. Without LF in a full block this utility can reread the same line. Host and vamos reached ALUDE’s execution limit. On the stock emulated A500 the shell had not returned after 420 seconds.
- **Later:** broaden DOS executable support and add controlled filesystem access and interactive text applications. Graphics and more advanced CPU support are longer-term goals.

The [roadmap](ROADMAP.md) tracks individual milestones, test results and outstanding work.

## Documentation

- [Building and command-line usage](docs/building.md) · [Test suites](docs/testing.md) · [Physical Amiga testing](docs/hardware-testing.md)
- [Runtime](docs/architecture/runtime.md) · [8086 coverage](docs/architecture/instruction-coverage.md) · [Guest memory](docs/architecture/guest-memory.md)
- [Design decisions](docs/decisions/) · [Development tools](docs/research/tooling.md) · [Project terminology](CONTEXT.md)

## Contributing

Reports from real Amigas are especially useful. If you can run the [hardware checklist](docs/hardware-testing.md), please open an issue with your machine configuration, the commands you tried, the output and whether you got back to the Shell. Don’t attach ROMs or commercial software.

## Licence

A project licence hasn’t been chosen yet. The [third-party licences](docs/research/engines.md) cover their respective materials, not ALUDE itself.
