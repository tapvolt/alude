# Phase 2L Step 1 — Independent DOS reference

**Captured on FreeDOS, not ALUDE.** All four cases matched the [Phase 2C predictions](freedos-find.md#first-acceptance-case-predicted-not-executed) on two fresh boots per case. The [Step 2 host diagnostic](#step-2-host-diagnostic) was separately authorised and is not part of this reference. The [external-use restrictions](engines.md#freedos-find--external-research-only) remain in force.

## Observed results

FreeCOM ran `C:\FIND.COM Amiga<MATCH.IN>MATCH.OUT` from `C:\`, substituting `MISS`, `EMPTY` or `LAST` in both filenames for the other cases. At the first instruction **every** child had `06 20 41 6D 69 67 61 0D` at PSP:0080 (count 6, ` Amiga`, CR). Neither operator nor path entered the tail. Counts below are decimal, in order.

| Case | Input bytes | Read results | Write results | Exact stdout | Normal exit | Child interrupts |
|---|---:|---|---|---|---:|---:|
| `MATCH` | 53 | 53, 0 | 11, 17, 11 | `Amiga one\r\nTwo Amiga Amiga\r\nAmiga one\r\n` (39 bytes) | 0 | 21 |
| `MISS` | 7 | 7, 0 | none | 0 bytes | 1 | 18 |
| `EMPTY` | 0 | 0 | none | 0 bytes | 1 | 17 |
| `LAST` | 5 | 5, 0 | none | 0 bytes | 1 | 18 |

`MATCH.OUT` SHA-256: `9e760f9a692b1f896b3f68488025dd190d465f227ec69cc4d01fc3ab7fd15c2b`. The duplicate line survived, two hits on one line produced one write, and the lower-case line did not match. `LAST` read all five bytes of `Amiga` but produced no line. Each empty output was a present, zero-length file, not an inferred result.

### Measurement

- Headless Bochs 3.1, i486DX4, 8 MiB RAM, `ips=1000000`, clock `sync=none, time0=1704110400`. FreeDOS kernel 2043 (DOS 7.10, OEM FDh), FreeCOM 0.86 (2024-12-30). Each invocation used a fresh FAT12 boot disk and FAT16 scratch drive (32 cylinders, 16 heads, 63 sectors per track). No installer, guest networking, host mounts or passthrough. The macOS sandbox denied network access, reads under `/Users` and writes outside each run directory. An eight-second host timeout and monitor limits bounded each run. The original [echo probe](../../tests/fixtures/test-stdin.asm) first returned 0 and reproduced all 53 bytes under the same redirection.
- Booted with `PATH=.` and `COMSPEC=A:\COMMAND.COM` in the child, no `LANG` or `NLSPATH`. Rechecked the guest COM and input against the originals before and after every run. Entry CS=DS=ES=SS=`221Ah`, IP=`0100h`, SP=`FFFEh`, PSP:0002=`9F7Fh`, PSP:002C=`2211h`. This is not ALUDE's launch environment.
- A private Bochs before-instruction callback inspected the actual packed child at entry and recorded its CS-local software interrupts and returns without modifying guest instructions. At `221A:0234` FIND requested INT 21h/AX=`4C00h` or `4C01h`. FreeCOM's INT 21h/AH=4Dh at `108D:2BCF` returned AX=`0000h` or `0001h` at `108D:2BD1`, confirming normal termination and status. A separate completion marker stopped the VM after FreeCOM restored the handles. The host read raw files from the stopped disk. The replay added inspection of the directory result; all four inputs, tails, outputs, statuses and child instruction traces agreed with the first runs.

### Ordered interrupt census

The common sequence below excludes shell, DOS and BIOS internals. Addresses are offsets in the **decoded** child. Results describe this DOS setup, not a requirement to reproduce its register values or timings everywhere.

1. INT 21h: AH=30h at `0109h`, AH=35h for vectors 00/04/05/06, AH=25h for 00, AH=4Ah at `01D6h` with ES=PSP, BX=`1000h`, CF clear on return. This was a shrink from `7D65h` paragraphs, not a minimum-size launch.
2. INT 1Ah/AH=00h at `01FFh`. Then INT 21h/AH=19h twice at `280Ch` (AL=2 both times), AH=47h at `282Fh` (DL=0, DS:SI=`221A:FC65`, CF clear, first result byte `00` for root).
3. All stream calls used INT 21h at `296Bh` and returned CF clear. AH=3Fh read BX=0, CX=`2000h`, DS:DX=`221A:3FF0`. For `MATCH`, three AH=40h writes to BX=1 from `221A:3568` occurred between the two reads. No file open was observed.
4. INT 21h: AH=25h restored 00/04/05/06, then AH=4Ch terminated the program. Bochs callback counts are not ALUDE execution-budget units.

### First coverage gap for Step 2

All four decoded paths executed `C7 06 AD 2B FF FF` at `0124h`: `MOV word [2BADh],FFFFh` through DS, before saving vectors. This was the first missing instruction form identified by comparing the observed path with the [interpreter](../../src/cpu/interpreter.c), **not** an observed ALUDE fault. Step 2 now covers [unprefixed memory `C7 /0`](../architecture/runtime.md#immediate-word-stores) with an [original probe](../../tests/fixtures/test-mov-imm-mem.asm) at unrelated odd offsets.

Later observed examples include ES-relative compares (`0138h`, `015Dh`), `SS:LODSB` (`1A79h`), ES stack operations, `SHL BX,1`, `TEST SI,1`, immediate byte stores, `PUSHF`, `REPE CMPSB` and memory `ADC`. Reconcile each with current coverage as needed. ALUDE may follow different branches. Whether it will finish within its execution budget remains untested.

## Trust review before execution

- **Identity:** Rechecked the [versioned FreeDOS 1.4 Base archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/base/find/20260218.6/find.zip) over HTTPS in memory. Verified the archive before reading members. The single `BIN/FIND.COM` and nested `SOURCE/FIND/SOURCES.ZIP` matched the [Phase 2C sizes and SHA-256 pins](freedos-find.md#reproduction-notes). `APPINFO/FIND.LSM` says 3.0b LFN, revision 20260218.6, updated translations. This preliminary check did not extract to disk or execute the program. The [older 3.0b COM differs](freedos-find.md#which-find); do not substitute it, a rebuild or the unpacked image.
- **Limits:** These are repeat checks against the same distribution channel, not an independent signature or a reproducible build. The packed program rewrites its own code. The static trace covers only part of it. The package licence does not resolve the compiler runtime and packer redistribution questions. Do not import, deploy or redistribute the utility.
- **Decision:** After explicit user approval, verified the [Bochs and FreeDOS distribution hashes](engines.md#freedos-find--external-research-only) before building or booting. Used the Bochs legacy BIOS and LGPL VGA BIOS from that source archive. From `144m/x86BOOT.img` (SHA-256 `552f7cbb0625960c050a3e682a4d2121cc2ffdfa9dc9d592ccd49edf179333dc`), used only the boot sector, `KERNEL.SYS` and `FREEDOS/BIN/COMMAND.COM` with an original boot configuration and batch file. No system installation. Keep all images, binaries and raw traces outside the checkout. Stop on a hash mismatch, unexpected access or abnormal termination.

## Prepare the four inputs

From the repository root, using Python 3.11+ and a fresh directory outside the checkout:

```sh
work=$(mktemp -d /tmp/alude-reference.XXXXXXXX) || exit 1
python3 tools/find-reference.py prepare "$work/cases"
```

This creates **only** these `.IN` files. Use binary transfers; no LF conversion, DOS EOF marker or editor-added newline. These are the inputs used for the reference above.

| Case | Bytes | Input (`\r\n` = `0D 0A`) |
|---|---:|---|
| `MATCH` | 53 | `Amiga one\r\nother\r\namiga\r\nTwo Amiga Amiga\r\nAmiga one\r\n` |
| `MISS` | 7 | `amiga\r\n` |
| `EMPTY` | 0 | empty file |
| `LAST` | 5 | `Amiga` without a terminator |

## Capture protocol for the authorised operator

1. Record DOS kernel, shell, emulator/debugger and versions, CPU, conventional memory, current drive and directory, environment and exact command lines. Use `C:\` and unset `LANG` and `NLSPATH`. Verify the actual guest copy before and after the run: 7,671 bytes, SHA-256 `0cf1515263147cdb2de7d214e6685c5a208dd5504f8890e09b996ea14aee9fa8`.
2. Start with **MATCH only**. Redirect handle 0 from `MATCH.IN` and handle 1 to a new `MATCH.OUT`, keeping diagnostics separate. FreeCOM 0.86 accepted `C:\FIND.COM Amiga<MATCH.IN>MATCH.OUT`. Verify how the chosen shell handles redirection; do not infer the tail from this spelling.
3. At the child's first instruction, before unpacking, dump the PSP count byte, exactly that many bytes and the following CR to `MATCH.PSP` in binary. Require `06 20 41 6D 69 67 61 0D`. If an extra space, path or operator leaked into the tail, retain the failed run separately and fix the invocation before proceeding. A different program's PSP is not evidence of FIND's tail.
4. Record the child's normal exit byte immediately, e.g. from the parent's INT 21h/AH=4Dh result (AH=0, AL=status). Save AL as decimal ASCII in `MATCH.RC`, optionally with one LF or CRLF. Keep the observation method and raw result in the run notes. Do not use the emulator process status, a shell prompt or a single `IF ERRORLEVEL 1` threshold. Preserve raw stdout even when zero bytes; a missing file is not empty output.
5. Once the first capture is valid, repeat for `MISS`, `EMPTY` and `LAST`, changing both filenames each time. Keep the actual input copies, outputs, PSP dumps, status files and operator notes together outside the repository. Retain any disagreement with Phase 2C rather than editing the records to match.

If the debugger can trace without changing the program, keep an optional [call census](execintosh.md#first-opportunity-a-dos-call-census) separately. For each child interrupt note CS:IP, vector, selector, arguments and return registers/CF, especially reads and writes. Exclude shell and OS internals. No trace is required to capture the four cases.

## Inspect the returned evidence

```sh
python3 tools/find-reference.py report "$work/cases"
```

The [offline helper](../../tools/find-reference.py) checks each `.IN` and `.PSP`, requires `.OUT` even for zero bytes, and reports exact bytes and the supplied exit byte. It rejects records over 4 KiB for manual review. It does **not** authenticate the run, verify the executable, infer success from output, or compare to predictions. Review the operator notes and all four records separately from the tool's format checks.

## Step 2 host diagnostic

**First reported stop: unsupported ES prefix at `0138h`.** One [separately approved](engines.md#freedos-find--external-research-only) run of the pinned, packed FIND 3.0b LFN (`20260218.6`) under host ALUDE produced **0 bytes of stdout**, status **10** and exactly `ALUDE: unsupported opcode (IP=0138, value=26)\n` on stderr (46 bytes, LF). FreeDOS produced 39 bytes and exited 0. This is an interpreter stop, not a normal FIND miss or an acceptance run.

- **Build:** arm64 macOS 27.2.1, Apple clang 21.0.0, `make -B build/alude build/test-psp.com build/test-stdin.com` (normal `-O2`). HEAD `1fd45ff28abf1e41b28da9c1163bf2208b15d3d4` plus the unstaged and untracked work through `C7 /0`, including `src/dos/input.c`. Host CLI SHA-256 `b47beb775b34cb7a58c4406f0efe75a1be82e3429c388551bd1f6248058206c1`. The source manifest (`shasum -a 256 Makefile src/*.c src/{cpu,dos}/*.c src/platform/posix.c include/*.h`) had SHA-256 `fa8a4b9ec0ed3afaab198c4a527c465ee6124a544daed71849be0d6118df0027`.
- **Isolation:** copied the CLI and probes to a private external directory. A default-deny macOS `sandbox-exec` profile allowed runtime and scratch reads and writes only to each invocation's two output files. A separate check verified denied network access, checkout and sibling reads, and writes outside the directory or to the input. Used a five-second external timeout, 4 KiB limit per output, isolated `HOME` with `MinRAM=640` and `MaxRAM=640` (KiB), and the unchanged 1,000,000-unit budget.
- **Controls:** with the same settings, sandbox and input, `./alude test-psp.com Amiga` returned `06 20 41 6D 69 67 61 0D 31 00 A0` (tail through CR, entry byte, PSP:0002). `./alude test-stdin.com` echoed all 53 bytes exactly. Both exited 0 with empty stderr. These check the launch setup, not FIND's internal state or how many bytes it read.
- **Invocation:** `./alude FIND.COM Amiga < cases/MATCH.IN > match.out 2> match.err`. The input matched the saved DOS `MATCH.IN` byte for byte. The [executable pin](freedos-find.md#reproduction-notes) matched before and after execution. Removed the disposable executable and archive. No other FIND runs.

The diagnostic build of [the interpreter](../../src/cpu/interpreter.c) fetched the follower of `26` but accepted only `AC`. For any other follower it restored the prefix IP and reported `26` to [the COM runtime](../../src/dos/com.c). The CLI did not record the follower, consumed budget or instruction history. The offset agrees with **decoded startup** after relocation and unpacking; it is not an index into the packed file.

Both saved **FreeDOS** `MATCH` instruction logs agree. `ndisasm -b16` on the recorded instructions identifies `CMP word [ES:DI],3738h` (`26 81 /7 iw`) at decoded `0138h` and a different form, `CMP byte [ES:DI],AL` (`26 38 /r`), at `015Dh`. These identify reference forms, not a live ALUDE disassembly or evidence that ALUDE reached `015Dh`.

**Subsequent Step 2 work:** [Original CPU tests](../../tests/cpu.c) and [COM probes](../../tests/fixtures/test-es-cmp.asm) now cover both [ES comparisons](../architecture/runtime.md#es-comparisons) and [SS:LODSB](../../tests/fixtures/test-ss-lodsb.asm). The [drive probe](../../tests/fixtures/test-drive.asm) checks the two AH=19h replies and default AH=47h root from the [census](#ordered-interrupt-census). Explicit C:, invalid drives and the success AX are [ALUDE policy](../decisions/0023-guest-drive.md), not additional observations. These tests do not establish further progress through FIND. No rerun was authorised or performed.

## Step 3 ALUDE comparison

With [owner approval](engines.md#freedos-find--external-research-only), checked the pinned ZIP and unique COM member by SHA-256 outside the checkout. The Linux host first stopped on all four inputs at decoded `01E3` (empty stdout, status 10). A temporary diagnostic build identified the follower and operand after the reported prefix. Successive MATCH diagnostics and regression runs exposed the following CS overrides in order:

| IP | Bytes | Operation |
|---|---|---|
| 01E3 | 2E 8E 06 D6 02 | Load ES |
| 19A0 | 2E 8F 06 9A 19 | Pop a word into CS memory |
| 19A5 | 2E 8C 1E 9C 19 | Save DS |
| 1A57 | 2E 8E 1E 9C 19 | Restore DS |
| 1A86 | 2E FF 26 9A 19 | Jump through the saved near offset |

The [interpreter](../../src/cpu/interpreter.c) uses checked memory operands for these [forms](../architecture/runtime.md#cs-word-stores). Original [CPU tests](../../tests/cpu.c) use distinct CS, DS, ES and SS windows, an odd offset and truncated or unmapped operands.

Used Landlock and seccomp after negative checks for opening a private file outside the allowlist, creating a file in the launch directory and opening a socket. The host and vamos had 10-second process timeouts and 64 KiB file limits. Vamos opens existing files in update mode, so write access was limited to disposable COM copies. Rechecked the executable hash after use. ALUDE retained its 1,000,000 instruction limit per invocation. This records the limit, not the number consumed.

The four inputs in table order above were supplied as binary stdin. The host command was `alude FIND.COM Amiga` and vamos used `DF1:ALUDE DH1:FIND.COM Amiga` (68000, 2048 KiB emulator memory, Latin-1 streams). Original PSP and stdin probes confirmed `06 20 41 6D 69 67 61 0D` and exact input before comparing. PSP:0002 was `00 A0` at 640 KiB and `40 12` at 73 KiB. These are launch controls, not internal traces of FIND.

| Environment | Conventional RAM | MATCH bytes / status | MISS bytes / status | EMPTY bytes / status | LAST bytes / status |
|---|---:|---:|---:|---:|---:|
| Linux host | 640 KiB | 39 / 0 | 0 / 1 | 0 / 1 | 0 / 1 |
| Linux host | 73 KiB | 39 / 0 | 0 / 1 | 0 / 1 | 0 / 1 |
| 68000 vamos | 640 KiB | 39 / 0 | 0 / 1 | 0 / 1 | 0 / 1 |
| A500, 1 MiB Chip + 8 MiB Fast | 73 KiB | 39 / 0 | 0 / 1 | 0 / 1 | 0 / 1 |
| A500, 512 KiB Chip only | 73 KiB | 39 / 0 | 0 / 1 | 0 / 1 | 0 / 1 |

Each MATCH wrote exactly `Amiga one\r\nTwo Amiga Amiga\r\nAmiga one\r\n`. Host and vamos stderr were empty.

### Kickstart protocol

FS-UAE booted the local Kickstart 1.3 rev 34.5 ROM with a cycle-exact 68000, no JIT, FPU, MMU or slow RAM. The temporary drive held the existing Hunk, launch probes, isolated `S:ALUDE.cfg` (`MinRAM=73`, `MaxRAM=73`), case files and a local status probe. Landlock permitted writes under the temporary emulator work directory. A separate control boot checked redirected stdin for every case and the tail with `ALUDE >DH0:tail.out test-psp.com Amiga`.

Cases 0 to 3 correspond to MATCH, MISS, EMPTY and LAST. For each index N the startup sequence ran `ALUDE <DH0:N.in >DH0:mN.out FIND.COM Amiga`, then `RC >DH0:rN.out`. RC was a temporary native command built with the same nix13 compiler. It read the previous command's `cli_ReturnCode` via `BADDR(((struct Process *)FindTask(NULL))->pr_CLI)` and wrote its low byte to Output(). A final PSP probe signalled completion. Thus the return code comes from AmigaDOS, independently of the output file size.

Both ROM profiles matched the reference byte for byte. The initial 40-second expanded run expired during MATCH. With a 290-second boot limit MATCH and MISS finished, then EMPTY was interrupted. Retained only completed command/status pairs and restarted EMPTY and LAST on a fresh boot with a 700-second bound. The Chip-only boot completed all four within its 900-second bound. Verified the input files against the reference helper, the output bytes and RC bytes after shutdown, and the COM hash on both drives. These are ROM emulator results. Physical hardware remains untested for this slice.
