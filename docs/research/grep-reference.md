# Phase 2Q — GREP on redirected input

## Independent FreeDOS reference

Use the [pinned FreeDOS 1.4 Unix package](engines.md#freedos-grep--external-research-only)
and the [Bochs and boot media pins](engines.md#freedos-find--external-research-only).
The 226,527-byte ZIP has SHA-256
`32cf9391bd24e366337e731a6027421217d2255fa71f735984597debde78f5b0`.
Select the unique `BIN/GREP.EXE` with SHA-256
`0109fc4200e9834c0de121ee1c8ba45243a1976666cf0756e9907aad90aa1e15`.
Keep this external GPL package and all captures outside the checkout.

Following the [TEE reference](tee-reference.md#independent-freedos-reference),
verify Bochs 3.1 source, FreeDOS 1.4 Floppy Edition and the 1,440 KiB boot
image before preparing four disposable FAT12 disks. Each disk used the
boot sector, DOS kernel, FreeCOM and an original echo control. Run headless
with 8 MiB RAM, no host mounts or networking, a 20-second timeout and 2 MiB
per-file cap. Probes denied a private read, creation outside the permitted
files and socket creation. Each input ran once independently of ALUDE.

Between READY and DONE the batch ran these commands. The redirections belong
to the shell. The sole guest argument is the case-sensitive pattern `Alpha`.

```bat
CONTROL.COM <INPUT.TXT >ECHO.TXT
echo %ERRORLEVEL%>CHECK.TXT
GREP.EXE Alpha <INPUT.TXT >RESULT.TXT
echo %ERRORLEVEL%>STATUS.TXT
```

After shutdown, verify both markers, executable bytes and input against
the pre-boot copies. Read files at their FAT directory lengths. All four
controls echoed the complete input and returned `7\r\n` in CHECK. STATUS
contained one ASCII digit followed by CRLF. There is no separate DOS stderr
capture. Remove each image after extraction.

| Case | Raw input | Echo bytes | Raw stdout | Output bytes | Exit |
|---|---|---:|---|---:|---:|
| LINES | `Alpha\r\nBeta\r\n` | 13 | `Alpha\r\n` | 7 | 0 |
| LAST | `Beta\r\nAlpha` | 11 | `Alpha` | 5 | 0 |
| MISS | `Beta\r\n` | 6 | empty | 0 | 1 |
| EMPTY | empty | 0 | empty | 0 | 1 |

Here `\r\n` denotes the two bytes `0D 0A`. LAST ends with the final
`a`. A no-match result returns 1 even on zero input. These cases establish
the reference for redirected input only.

On `e737805`, the first ALUDE difference was LINES. With 640 KiB guest RAM and
`Alpha` as the only argument, the host returned 10 with empty stdout and
reported unsupported opcode `26` at IP `0065h`. A separate checked trace
at `1035:0065` identified `26 F6 47 28 01` (TEST byte ES:[BX+28h],1).
The byte at `25DE:0616` was zero. The comparison stopped before LAST, MISS
or EMPTY.

## Static MZ feasibility at 51a0f2f

All offsets below are relative to the start of the load image unless
specified otherwise. The executable uses a conventional MZ header. A scan for
`GO32`, `go32`, `DPMI`, `CWSDPMI`, `DOS/4G`, `PMODE` and `Phar Lap` found no matches. The
source makefile distinguishes the default DOS build from the 386 build.
The four reference runs needed no external extender. The catalogue's 386
minimum still applies to planning. Neither the header nor these four runs
establishes an 8086-only instruction stream.

| Check in [load_mz](../../src/dos/com.c) | Pinned value and result |
|---|---|
| File length | 176 pages, last page 79 bytes. 175 × 512 + 79 = 89,679 bytes exactly. Overlay number zero. |
| Header | 224 paragraphs = 3,584 bytes. Remaining image 86,095 bytes. |
| Relocation table | 784 records at file offset `001Eh`. Exclusive end `0C5Eh` (3,166) fits before `0E00h`. |
| Fixup targets | 784 distinct linear offsets. Highest `14F0:000A` = 85,770. Both bytes fit. Original word `13CEh` becomes `15DEh` at load segment `0210h`. |
| Entry | Relative `1041:0014` = 66,596, inside image. Loaded CS:IP `1251:0014`. |
| Stack | Relative SS:SP `155E:8000` = 120,288. Loaded SS:SP `176E:8000`. SP exceeds the two-byte minimum. |
| Allocation | Image rounds to 5,381 paragraphs. Minimum extra `085Ah` = 2,138 paragraphs, maximum `FFFFh`. Minimum total 7,519 paragraphs = 120,304 bytes. |

A 128 KiB allocation leaves 130,800 bytes after the 16-byte environment
and 256-byte PSP, enough for both file staging and the minimum image plus
extra RAM. The 640 KiB profile also fits. At `51a0f2f` the first blocker was earlier:
[read_image](../../src/main.c) requested only 65,279 bytes including the
oversize sentinel. [com_start](../../src/dos/com.c) rejected sizes above
65,278 before inspecting the signature. Simply increasing the count would
also violate the [segment span check](../../src/guest_memory.c).

## Checked staging boundary

The synthetic staging step keeps COM at 1–65,278 bytes. [Decision 24](../decisions/0024-mz.md) permits MZ files up to **89,679 bytes**,
the smallest file ceiling covering this pin. The read count is
the lesser of 89,680 (one sentinel byte included) and the available
program block after subtracting the PSP with checked arithmetic. Reject a full read conservatively even when RAM sets the bound. Require a valid map and
a complete checked linear span from the load base within both the backing
and the program block. Keep segment-relative CPU access limits intact.

Use the existing allocation for the file and relocate only after the
full header, table, targets, entry, stack and minimum allocation validate.
Retain the overlapping move and zero-fill. Reject oversize non-MZ and ZM
before treating them as COM. Test a word relocation beyond 64 KiB,
truncated tables, incomplete final fixups, a late bad relocation with no
prior mutation, the exact file ceiling and one more byte, and unchanged
COM boundaries. This proposal adds no instruction or CPU generation.

The [host reader](../../src/platform/posix.c) uses `fread` with `size_t`
and converts the result to `long`. The [Amiga reader](../../src/platform/amiga.c)
loops over DOS `Read` with signed 32-bit `LONG` results and a `long` total.
The bounded 89,680-byte request fits both. Keep the count and all address,
page, image and relocation arithmetic at least 32 bits on the 68000.
Do not narrow the request to a 16-bit offset or allocate a second image.

## ALUDE comparison

All 28 comparisons below matched the [independent FreeDOS reference](#independent-freedos-reference)
byte for byte and returned its status. Each cell gives **stdout bytes / exit**
from one launch of the pinned GREP with `Alpha` as its sole argument.
LAST preserved the missing final newline. MISS and EMPTY produced no output
and returned 1. The case names label redirected input, never file arguments.

| Reviewed build | Platform | Guest KiB | LINES | LAST | MISS | EMPTY |
|---|---|---:|---:|---:|---:|---:|
| Before LAHF | Linux host | 640 | 7 / 0 | 5 / 0 | 0 / 1 | 0 / 1 |
| Before LAHF | 68000 vamos, 2 MiB | 640 | 7 / 0 | 5 / 0 | 0 / 1 | 0 / 1 |
| Before LAHF | FS-UAE A500, 1 MiB Chip + 8 MiB Fast | 640 | 7 / 0 | 5 / 0 | 0 / 1 | 0 / 1 |
| Through SAHF | Linux host | 256 | 7 / 0 | 5 / 0 | 0 / 1 | 0 / 1 |
| Through SAHF | Linux host | 224 | 7 / 0 | 5 / 0 | 0 / 1 | 0 / 1 |
| Through SAHF | Linux host | 208 | 7 / 0 | 5 / 0 | 0 / 1 | 0 / 1 |
| Through SAHF | FS-UAE A500, 512 KiB Chip only | 208 | 7 / 0 | 5 / 0 | 0 / 1 | 0 / 1 |

### Build identities

The two working trees shared base `e737805` and the Amiga break changes.
The first included [ADC into a RAM word](../architecture/runtime.md#add-with-carry)
and preceded LAHF. The second also included [LAHF](../architecture/runtime.md#load-flags-into-ah)
and [SAHF](../architecture/runtime.md#store-ah-into-flags). The stock and
expanded results used different Hunks. The 640 KiB rows belong to the
earlier build. SHA-256 identifies the measured binaries independently of
the base revision.

| Build | Linux CLI SHA-256 | 68000 Hunk SHA-256 |
|---|---|---|
| Before LAHF | `420b88d40ae60a4c7ccb5c7523fd3ee66bb589a2e57bbafb1dd5ff9942271e44` | `95d86483a8bb291ef41dd9cd1955f9fdca02e4618413aed368b1806b13c0beca` |
| Through SAHF | `3051a7fb916e868d361dae321c2a78547cd37435c5fe04a01355645811836781` | `db1bfcfddde10bb57a4886aab0e19523d13f850214875b248f903a28fdaa408b` |

### Controls and isolation

Use a private working directory and the default one-million-unit budget.
Set only `MinRAM` and `MaxRAM` to the same KiB value in ALUDE.cfg, retaining
the default system reserve. The guest memory setting fixes the conventional
total. Chip and Fast figures describe the emulated Amiga running ALUDE.
Verify the archive and unique executable against the pins above. Check the
extracted executable before and after each run and remove the working copy.
Landlock probes denied private-file reads and file creation outside the
allowed area. Seccomp denied socket creation.

The PSP probe concatenates the length, space plus `Alpha`, CR, first code
byte and little-endian PSP:0002. The exact sequence is
`06 20 41 6C 70 68 61 0D 31` followed by `00 A0` at 640 KiB,
`00 40` at 256, `00 38` at 224 or `00 34` at 208.

- **Host and vamos.** Each of 20 cases first passed the exact [PSP](../../tests/fixtures/psp.asm)
  and [stdin](../../tests/fixtures/stdin.asm) checks with status zero.
  The echoes contained 13, 11, 6 and 0 bytes in table order. Run the host
  CLI with `GREP.EXE Alpha` or use `vamos -S -C 68000 -m 2048` with isolated
  volumes, Latin-1 streams and `DF1:ALUDE DH1:GREP.EXE Alpha`.
  All 60 processes had empty separate stderr, a 10-second timeout and
  a 65,536-byte file limit.
- **FS-UAE.** Each profile used Kickstart 1.3 rev 34.5, a cycle-exact 68000,
  zero slow RAM, no JIT, FPU or MMU, private HOME, a fresh DH0 per boot,
  `S:ALUDE.cfg` and an 8 MiB file limit. One control boot per profile
  checked the exact PSP and all four echoes with five binary zero statuses
  before running GREP. The expanded control took 17.081 s and stock took
  16.089 s, each within 90 s. On stock, the original FAILHIGH helper
  set `cli_FailLevel` to 100 first so the script could record failures.
  Its clean rebuild matched SHA-256
  `e446ac1c2bc4a8001a672c6ed76a467952588e9c3c12299dfb4d4e431b277738`.

Each utility boot had a 900-second ceiling. For N=0 through 3 in table
order, the startup sequence ran the following commands after FAILHIGH on
stock or directly on the expanded profile:

```text
ALUDE <DH0:N.in >DH0:mN.out GREP.EXE Alpha
RC >DH0:rN.out
ALUDE >DH0:end.out test-psp.com Alpha
```

RC (SHA-256 `a87142b2009a76119ff8b9e55e181fa7fea07442398bd28a3110665fa11008ff`)
saved the low byte of the immediately preceding CLI return code. Parse the
FreeDOS decimal status before comparing it with that single binary byte.
The first expanded LINES checker compared binary `00` with ASCII `30`.
The saved output and RC passed the corrected comparison offline. There was
one LINES launch on that profile. Both sets of four RC files contained
`00 00 01 01`, one byte per file. All eight final PSP captures matched.
These ROM runs have no separate guest stderr capture.

| FS-UAE elapsed seconds including boot | Control | LINES | LAST | MISS | EMPTY |
|---|---:|---:|---:|---:|---:|
| Expanded | 17.081 | 50.105 | 50.158 | 49.110 | 49.105 |
| Stock | 16.089 | 50.119 | 50.188 | 49.642 | 49.137 |

### Lower-memory observations

These separate LINES stops and control boots are outside the passing table.

- At 128 KiB before LAHF the host returned 255 with both streams empty.
  The cause remains unresolved. The MZ minimum covers loading only.
- At 192 KiB the host first stopped on `9F` at IP `28C1h`, then after
  LAHF on `9E` at `28CCh`. With SAHF it exited 2 with empty streams.
  A separate bounded diagnostic recorded 17 INT 21h calls and no AH=3Fh
  read. After AH=48h allocated two paragraphs at `25DEh`, AH=4Ah grew
  the block to `0200h`. Requests for `0C00h` and `0BB2h` returned CF set,
  AX=8, BX=`0A22h`. AH=48h then requested `0A02h` with only `0822h` free.
  Four of eight records were occupied. GREP tried to write the 27 bytes
  `app.exe: memory exhausted\r\n` to handle 2. [AH=40h](../architecture/runtime.md#counted-stdout)
  returned CF set and AX=6, so that text never reached host stderr.
- At 256 and 224 KiB on the stock A500, separate 90-second control boots
  left empty PSP output, no immediate status and no completed echoes.
  Neither launched GREP. The cause of these timeouts is unresolved.
  The successful 208 KiB stock checks used FAILHIGH. The earlier two
  controls did not.

208 KiB is the smallest guest size verified here. These captures establish
neither a minimum nor physical A500 compatibility. Scope is the four short
redirected inputs and one literal pattern. Switches, named files, interactive
input, large streams and broader regular expressions remain untested.
