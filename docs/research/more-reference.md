# Phase 2O — MORE with short redirected input

At `b04ac36` the unmodified [FreeDOS MORE 4.3a](engines.md#freedos-more--external-research-only)
matched all three independent FreeDOS results on four ALUDE configurations.
The comparison covers redirected stdin and stdout with no arguments, below
one screen. It establishes neither interactive paging nor file access.

## Independent FreeDOS reference

Use the 69,829-byte [base package](engines.md#freedos-more--external-research-only)
with SHA-256 `a968c39b4de3a946f0d8e3138668991b97c328c8c95f2a380e249e6fd11da91e`.
Verify it before opening the archive. Select the unique `BIN/MORE.EXE`
(6,942 bytes, SHA-256
`d57bba5d16674ed48f6bb5bf8634bc55f33d14d1171df9d52e4a425fc6a57239`).
Use this same member throughout. The alternate `BIN/_MORE.EXE` was excluded.

Use the [pinned Bochs 3.1 and FreeDOS 1.4 media](engines.md#freedos-find--external-research-only)
from the [FIND reference](find-reference.md). Check the 1.44 MiB boot image
SHA-256 `552f7cbb0625960c050a3e682a4d2121cc2ffdfa9dc9d592ccd49edf179333dc`.
For each input, start a fresh disposable FAT12 floppy using its boot sector,
kernel and FreeCOM. Run headless Bochs with 8 MiB RAM, the bundled BIOS and
LGPL VGA firmware, no network or shared drives, a 20-second boot limit and
a 2 MiB file cap. Boot independently of ALUDE.

The startup batch wrote a READY marker and ran an original control. It
read up to 32 bytes from handle 0 once, echoed those bytes to handle 1
and exited 7. Capture its echo and status before invoking MORE:

```bat
CONTROL.COM <INPUT.TXT >ECHO.TXT
echo %ERRORLEVEL%>CHECK.TXT
MORE.EXE <INPUT.TXT >RESULT.TXT
echo %ERRORLEVEL%>STATUS.TXT
```

A DONE marker preceded an idle loop bounded by the boot timeout. Read the FAT directory lengths
and raw file bytes after shutdown. All three images had both markers, exact
echoes, `7\r\n` in CHECK and `0\r\n` in STATUS. Rechecked the executable
on each image. An initial post-run assertion for EMPTY compared the echo
with a reused loop variable. Checking the saved zero-length echo against
the original input resolved that assertion without another launch.

| Case | Exact stdin | FreeDOS stdout | Bytes | Status |
|---|---|---|---:|---:|
| LINES | `Alpha\r\nBeta\r\n` | `Alpha\r\r\nBeta\r\r\n` | 15 | 0 |
| LAST | `Alpha\r\nBeta` | `Alpha\r\r\nBeta` | 12 | 0 |
| EMPTY | zero bytes | zero bytes | 0 | 0 |

Each `\r` is one byte `0D` and each `\n` is `0A`. Compare binary files.
Normalising CRLF would hide the extra CR before each LF. LAST ends at
the final `a` of Beta. The independent capture pins stdout and status only.

## First host divergences

The first isolated 640 KiB LINES run stopped at `0210:0210` on the ES
prefix with status 10 and empty stdout. The checked runtime fetch showed
`26 FF 57 02` (near CALL through ES:[BX+2]). Startup modifies its code,
so offsets in the executable alone do not establish the executed bytes.
The following observations are intermediate LINES stops, not acceptance runs.

| IP | Observation |
|---|---|
| `00F0` | `2E C6 06 E7 01 72` stores a byte through CS |
| `023F` | `26 A0 4A 00` reads ES=0040h, offset 004Ah, outside the ordinary map |
| `10B7` | `2E 8B 07` reads a word through CS:[BX] |
| `1FD4` | `F7 F3` divides DX:AX=0000:0002 by BX=000Ah |
| `1FD1` | Opcode `CA` requires a far return with stack cleanup |
| `0F00` | `26 80 3F 00` compares an ES byte with zero |
| `1CD6` | INT 21h/AH=45h requests handle duplication |
| `013F` | `80 D4 00` adds carry to AH after stdout already matched. Status was still 10. |

The DOS launch reports [unavailable display geometry](../decisions/0027-display-geometry.md)
and provides [stream aliases](../decisions/0029-stream-handles.md). Handle 2
can be duplicated but counted I/O on that identity returns invalid handle.
The redirected cases do not check a console size, keyboard reads or paging.
See [Phase 2O](../../ROADMAP.md#phase-2o--more-with-short-redirected-input)
for the original CPU tests and COM probes. The interpreter has no MORE-specific path.

## ALUDE comparison

Use the standard `b04ac36` host build and the Makefile 68000 Hunk. Supply
only the guest executable name after ALUDE. Redirect the case bytes as
binary stdin and capture stdout separately from status. Each cell gives
**exact stdout byte count / exit status**, with every byte compared to
the independent table above. All twelve comparisons passed.

| Environment | Guest KiB | LINES | LAST | EMPTY |
|---|---:|---|---|---|
| Linux host | 640 | 15 / 0 | 12 / 0 | 0 / 0 |
| 68000 vamos, 2 MiB | 640 | 15 / 0 | 12 / 0 | 0 / 0 |
| FS-UAE A500, 1 MiB Chip + 8 MiB Fast | 640 | 15 / 0 | 12 / 0 | 0 / 0 |
| FS-UAE A500, 512 KiB Chip only | 128 | 15 / 0 | 12 / 0 | 0 / 0 |

Set MinRAM=MaxRAM to the indicated KiB with the default reserve. Launch
the original [PSP probe](../../tests/fixtures/psp.asm) and
[stdin echo](../../tests/fixtures/test-stdin.asm) first. Require
`00 0D 31 00 A0` at 640 KiB or `00 0D 31 00 20` at 128 KiB, an exact
input echo for each case and status 0. The first two bytes encode an
empty command tail and its CR. The last two give the exclusive end
paragraph in little-endian order.

Use private settings, disposable drives and checked executable hashes
before and after each run. Landlock probes must deny a private file read
and creation outside the allowed workspace. Seccomp must deny socket
creation. Run under the ordinary one-million-unit guest instruction budget.
Keep third-party files, ROMs and captures outside the repository.

- **Host:** `build/alude MORE.EXE` using an absolute CLI path and private HOME.
  **vamos:** `-S -C 68000 -m 2048` with Latin-1 streams and
  `DF1:ALUDE DH1:MORE.EXE` on private guest and settings volumes.
  Both used ten-second timeouts and 64 KiB per-file limits, exact stdin,
  process status and separate empty stderr. Disposable executable copies
  were removed after hashing. The accepted build ran each case once on
  each platform. Host diagnostics and regular builds together consumed
  17 LINES (ten standard and seven diagnostic), one LAST and one EMPTY launch through this comparison.
- **FS-UAE:** Kickstart 1.3 rev 34.5, cycle-exact 68000, no slow RAM, JIT,
  FPU or MMU. Use a fresh writable DH0 per boot with `S:ALUDE.cfg` and
  an 8 MiB per-file limit. Each profile passed a 90-second-bounded control
  boot before three separate boots of at most 900 seconds each. For N=0,
  1 and 2 (LINES, LAST and EMPTY), run `ALUDE <DH0:N.in >DH0:mN.out MORE.EXE`,
  immediately followed by `RC >DH0:rN.out`. A temporary native command
  wrote the low byte of the preceding CLI's `cli_ReturnCode`. All six
  status files contained one `00` byte, including both EMPTY cases.
  A final PSP probe signalled completion. Read the files after shutdown.
  Each profile ran each case once. ROM emulation covers the redirected
  result and return code. It supplies no independent stderr comparison.

Physical Amiga hardware, longer input, interactive prompts, filenames,
switches and non-ASCII encodings remain outside this comparison.
