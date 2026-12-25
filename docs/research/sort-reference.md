# SORT startup investigation

The [pinned executable](engines.md#freedos-sort--external-research-only)
reached its MZ entry on the Linux host. Independent FreeDOS results are pending.
The local Bochs installation, instrumented callback and FreeDOS boot media used
for FIND could not be located. No DOS output, exit status or PSP tail is inferred.

## Host diagnostics

Normal Makefile build, isolated HOME with equal MinRAM and MaxRAM, Landlock
read/execute allowlist and seccomp network denial. Probes confirmed denied
access to /etc/passwd and socket creation. File output capped at 64 KiB,
10 seconds per launch, 1,000,000 guest units. Checked executable SHA-256
before and after each invocation. Run from the private case directory as
`build/alude SORT.EXE < NAMES.IN > NAMES.OUT` using the absolute CLI path.
All three passes used the same four inputs at both sizes.

| Case | Exact stdin | 640 KiB | 73 KiB |
|---|---|---|---|
| NAMES | `Zulu\r\nAlpha\r\nMike\r\n` | 0 bytes / 10 | 0 bytes / 10 |
| DUPES | `Beta\r\nAlpha\r\nBeta\r\n` | 0 bytes / 10 | 0 bytes / 10 |
| EMPTY | zero bytes | 0 bytes / 10 | 0 bytes / 10 |
| LAST | `Zulu\r\nAlpha` | 0 bytes / 10 | 0 bytes / 10 |

PSP.COM returned 0 with hex `00 0D 31 00 A0` and `00 0D 31 40 12`
respectively (empty tail, first COM byte, PSP end). The stdin probe echoed
each input exactly with status 0. These are separate launch controls.

Each row above applies to each pass. The common stderr was
`ALUDE: unsupported opcode (IP=hhhh, value=xx)` followed by LF.

| Host pass | IP | Value | Decoded instruction |
|---|---|---|---|
| MZ loader | 0019 | F3 | F3 A5, REP MOVSW with DF set |
| After word copies | 001C | 2E | 2E 80 6C 12 10, SUB byte CS:[SI+12h],10h |
| After CS subtraction | 0024 | AF | SCASW |

Bare SCASW passed the synthetic CPU test after the last diagnostic.
Target regression tests use original programs. SORT comparisons on vamos
and both ROM profiles await a host match and independent captures.

## Follow-up after SCASW

Reverified the ZIP checksum and both SHA-256 digests. Used the same isolated
host controls, redirection and limits as above. Passes 1–3 used the normal
host build. Passes 4–15 compiled the same sources with an extra check at
CPU_UNSUPPORTED that read up to ten bytes via guest_read8 at CS:IP for
diagnostics. The additional check runs only on an unsupported instruction.
Normal host build SHA-256 at the final revision was
`a15f65ad5457159a06ee26e62a3b489bbf5e8221a1121c23f33874dfe0d7b92e`.

Every listed stop occurred for NAMES, DUPES, EMPTY and LAST individually.
Every output file existed with zero bytes. Every SORT process exited with
ALUDE status 10. The empty command tail, allocation end and binary echo
controls above passed each time.

At 73 KiB both the first and final normal builds stopped with
`ALUDE: invalid guest memory access (IP=0024, value=00)`. This is SCASW
after the backward word copy. The mapped end is 12400h. ES:FFFE with
ES=0350h requires bytes 134FEh and 134FFh. Keep the checked range intact.
A smaller reproducer sets ES=0350h and DI=FFFEh and executes AF with that map.

At 640 KiB the first fourteen stops used the unsupported opcode diagnostic
above. Pass 4 repeated pass 3 to capture the live unpacked operand.

| Pass | IP | Instruction or service |
|---|---|---|
| 1 | 002C | 16 PUSH SS |
| 2 | 0034 | CB RETF into relocated code |
| 3–4 | 0077 | 10 FF ADC BH,BH |
| 5 | 0027 | F6 D3 NOT BL |
| 6 | 003E | 83 D9 FE SBB CX,-2 |
| 7 | 0091 | 26 01 2D ADD ES:[DI],BP |
| 8 | 00AD | EA 00 00 10 02 JMP 0210:0000 |
| 9 | 19B5 | D2 E5 SHL CH,CL |
| 10 | 1711 | 26 89 57 02 MOV ES:[BX+2],DX |
| 11 | 0C0E | F7 E2 MUL DX |
| 12 | 0C18 | 26 C7 47 04 00 00 MOV word ES:[BX+4],0 |
| 13 | 27EB | 26 8A 25 MOV AH,ES:[DI] |
| 14 | 2817 | 26 C4 3D LES DI,ES:[DI] |
| 15 | 289D | ALUDE: unsupported INT 21h function (IP=289D, value=65) |

The final stop reports AH only. The bundled SOURCE/SORT/SORT.C enables
national language support by default and requests AX=6506h for a collation
table. Confirm AL and the call registers at the interrupt before choosing
a DOS response. A minimal service probe is MOV AX,6506h followed by INT 21h.
Keep the command argument-free. No DOS oracle or SORT target match yet.

## Independent FreeDOS capture

Headless Bochs 3.1 on Linux with bundled latest BIOS and LGPL VGA BIOS,
8 MiB RAM and a disposable FAT12 A: per case. Verified both distribution
hashes from the [research review](engines.md) and the 144m boot image
SHA-256 from the FIND reference. Used its boot sector, kernel and FreeCOM.
A shell-only boot wrote READY and DONE. After a nine-second attempt without
completion markers, fresh 20-second boots all wrote both markers around
`SORT.EXE <INPUT.TXT >RESULT.TXT` and FreeCOM's redirected
`echo %ERRORLEVEL%`. Read the stopped images directly. SORT.EXE SHA-256
`48f016b0147f49459aec90a51d45a8579cfc67b51442e4b6b407a7d2916eaee2`.

| Input above | Exact stdout (escaped) | FreeCOM status |
|---|---|---|
| NAMES | `Alpha\r\nMike\r\nZulu\r\n` | 0 |
| DUPES | `Alpha\r\nBeta\r\nBeta\r\n` | 0 |
| EMPTY | zero bytes | 0 |
| LAST | `Zulu\r\n` | 0 |

The 640 KiB host capture confirmed AX=6506 BX=FFFF CX=0005 DX=FFFF
ES:DI=074C:3FBE at 0210:289D across all cases. SORT.C reports a
collation error to stderr and clears nls on carry. A temporary host
build returning CF set and AX=1 for that request reached unsupported
98h (CBW) at 1379 in every case, status 10 and empty stdout, before
confirming the warning. This diagnostic used private HOME, time and
output bounds without the earlier Landlock or seccomp filters.

## Phase 2N — redirected SORT acceptance

The earlier stops describe diagnostic builds and intermediate revisions.
The standard builds below ran the pinned, unmodified `SORT.EXE` without
arguments. Each row matched the [independent FreeDOS capture](#independent-freedos-capture)
byte for byte, including the final CRLF for LAST. Each cell gives stdout
bytes / status. EMPTY produced an existing zero-length output file.

| Revision | Environment | Guest KiB | NAMES | DUPES | EMPTY | LAST |
|---|---|---:|---|---|---|---|
| `28c56a0` | Linux host | 640 | 19 / 0 | 19 / 0 | 0 / 0 | 6 / 0 |
| `28c56a0` | vamos, 68000, 2 MiB | 640 | 19 / 0 | 19 / 0 | 0 / 0 | 6 / 0 |
| `28c56a0` | FS-UAE A500, 1 MiB Chip + 8 MiB Fast | 640 | 19 / 0 | 19 / 0 | 0 / 0 | 6 / 0 |
| `95de8a6` | Linux host | 256 | 19 / 0 | 19 / 0 | 0 / 0 | 6 / 0 |
| `95de8a6` | Linux host | 128 | 19 / 0 | 19 / 0 | 0 / 0 | 6 / 0 |
| `95de8a6` | FS-UAE A500, 512 KiB Chip only | 128 | 19 / 0 | 19 / 0 | 0 / 0 | 6 / 0 |

### Launch and capture controls

Set MinRAM and MaxRAM to the same value with the default reserve in private
settings. The PSP fixture returned `00 0D 31` followed by the little-endian
end paragraph: `00 A0` at 640, `00 40` at 256 and `00 20` at 128 KiB.
The stdin fixture echoed the case inputs exactly, including EMPTY and LAST.
The initial 640 KiB host probe results are recorded above. The standard
640 KiB host comparison reused those launch settings. Host and vamos
captured stdout and stderr separately, with empty stderr and process status
zero. The host used the absolute CLI path with `SORT.EXE` in the case
directory. The 68000 vamos launch used Latin-1 streams and
`DF1:ALUDE DH1:SORT.EXE` with a disposable guest copy.

Before execution, Landlock and seccomp probes checked denial of a private
file read, file creation outside the writable area and socket creation.
The temporary ROM drive was writable inside the isolated emulator workspace.
Host and vamos had a ten-second timeout and 64 KiB file limit. The FS-UAE
work files had an 8 MiB per-file cap. Checked the pinned executable hash
before and after use. The normal one-million-unit guest budget applied.
All third-party executables and captures stayed outside the checkout.

Both FS-UAE profiles used Kickstart 1.3 rev 34.5, cycle-exact 68000, no
JIT, FPU, MMU or slow RAM. Separate control boots verified the PSP and
redirected inputs. The disposable drive used `S:ALUDE.cfg`. For N=0 through
3 in table order the ROM CLI ran `ALUDE <DH0:N.in >DH0:mN.out SORT.EXE`
followed by `RC >DH0:rN.out`. A temporary native command read the low byte
of the previous command's `cli_ReturnCode` independently of stdout length.
A final PSP capture signalled completion. The expanded run used a single
900-second bounded boot. The stock runs used one fresh boot per case,
each bounded at 900 seconds. Read the files after shutdown. ROM captures
establish redirected output and status only. Physical hardware is unverified.

### Limits and failed controls

- At 73 KiB the host SCASW range fault is detailed above. At 96 KiB NAMES
  returned 10 with empty stdout, first at unsupported `99h` (IP=`1C95`,
  `28c56a0`), then after CWD at `95de8a6` with
  `ALUDE: invalid guest memory access (IP=1C2E, value=00)` plus LF.
  The 96 KiB PSP ended at `1800h` and the input echoed exactly.
  The smallest passing size tested here was 128 KiB.
- The 512 KiB Chip-only profile cannot hold a 640 KiB guest. At fixed
  256 KiB the 90-second PSP control timed out with empty output and no
  status byte. The cause is unresolved. Neither control launched SORT.
  A separate stock boot with MinRAM=73 and MaxRAM=256 returned PSP end
  `3000h` (192 KiB) and echoed all inputs with status zero. A temporary
  helper raised the CLI failure threshold for that measurement.
- A temporary failure response for AX=6506h exposed the ASCII fallback.
  The trace recorded an attempted 33-byte `Error reading NLS collate table\r\n`
  write to handle 2. [DOS output](../../src/dos/output.c) returns carry
  and AX=6 on that handle. The attempt is invisible on host stderr.
  The [normal DOS response](../decisions/0026-collation.md) returns carry
  and AX=1 for AX=6506h. The four comparisons cover short redirected ASCII
  only. Locale ordering, filenames, switches and larger data sets remain
  unverified.
