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
the reference for redirected input only. No ALUDE GREP comparison has run.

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
extra RAM. The 640 KiB profile also fits. The first blocker is earlier:
[read_image](../../src/main.c) requests only 65,279 bytes including the
oversize sentinel. [com_start](../../src/dos/com.c) rejects sizes above
65,278 before inspecting the signature. Simply increasing the count would
also violate the [segment span check](../../src/guest_memory.c).

## Proposed staging boundary

For the next synthetic step, keep COM at 1–65,278 bytes including its
existing oversize rejection. Permit only MZ files up to **89,679 bytes**,
the smallest file ceiling covering this pin. Derive the read count from
the lesser of 89,680 (one sentinel byte included) and the available
program block after subtracting the PSP with checked arithmetic. A map
with insufficient sentinel space needs an explicit EOF check or a
conservative rejection for an exactly full read. Require a valid map and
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
The proposed 89,680-byte request fits both. Keep the count and all address,
page, image and relocation arithmetic at least 32 bits on the 68000.
Do not narrow the request to a 16-bit offset or allocate a second image.
