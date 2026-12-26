# Phase 2P — TEE without file operands

At `51a0f2f`, [FreeDOS TEE 2.0.3a](engines.md#freedos-tee--external-research-only)
matched three independent FreeDOS captures on each of four ALUDE configurations.
All 12 comparisons used the same unmodified executable, no arguments and redirected
standard input and output. No file operands, append mode or console interaction
were exercised. No host filesystem mapping was needed.

## Independent FreeDOS reference

Verify the [53,706-byte Unix package](engines.md#freedos-tee--external-research-only)
by SHA-256 `c1e392e1212f5431e359506a5d8b44fbc1087d17b1bfdc2a75ae8ae728da4de7`
before opening it. Select only the unique `BIN/TEE.EXE` (12,315 bytes,
SHA-256 `3978d0c741d8b2289547e78650426a5515c827eece6797d0c66648429a907d03`).
Exclude `BIN/_TEE.EXE`. Keep the archive, source, executable, ROMs and
captures outside the repository.

Use the [pinned Bochs 3.1 and FreeDOS 1.4 media](engines.md#freedos-find--external-research-only)
from the [FIND reference](find-reference.md). Check the boot image SHA-256
`552f7cbb0625960c050a3e682a4d2121cc2ffdfa9dc9d592ccd49edf179333dc`.
Boot each fresh 1.44 MiB FAT12 image separately with its boot sector, kernel
and FreeCOM. The headless 8 MiB Bochs setup used the bundled BIOS and LGPL
VGA firmware, a 20-second timeout, a 2 MiB file cap and no network or shared drives.

Between READY and DONE markers an original control echoed up to 32 bytes
and exited 7. FreeCOM recorded each status immediately after its command.

```bat
CONTROL.COM <INPUT.TXT >ECHO.TXT
echo %ERRORLEVEL%>CHECK.TXT
TEE.EXE <INPUT.TXT >RESULT.TXT
echo %ERRORLEVEL%>STATUS.TXT
```

After shutdown, read the raw files by FAT directory length. Both markers
were present in all three cases. The control echoed each input exactly,
CHECK contained `7\r\n`, STATUS contained `0\r\n` and the executable hash
matched on each image.

| Input | Raw stdin and FreeDOS stdout | Bytes | Exit |
|---|---|---:|---:|
| LINES | `Alpha\r\nBeta\r\n` | 13 | 0 |
| LAST | `Alpha\r\nBeta` | 11 | 0 |
| EMPTY | zero bytes | 0 | 0 |

Compare bytes without newline conversion. CR and LF are `0D` and `0A`.
LAST ends at the final `a`. The reference captures stdout and status only.

## Startup and exit work

The first unsupported startup instructions included immediate word shifts,
sign-extended pushes, checked ES stores and loads, repeated byte scans and
word subtraction with borrow. The checked byte TEST reached a firmware date
probe. On the isolated LINES path, a single zero at F000:FFF5 took the
below branch but the following byte faulted. The [eight-byte DOS policy](../decisions/0030-unavailable-date.md)
let startup read each date byte twice. This gives no general ROM access.

The [unavailable DBCS query](../decisions/0031-dbcs.md) and [stream classification](../decisions/0032-stream-info.md)
cover the observed AX=6300h and AX=4400h requests. TEE tested bit 7 of DL
after querying handle 2. The remaining work included register-first ES byte
comparison, a direct AL store, SBB CX,CX and checked repeated word stores.
At `4e7d3ba` LINES already produced the correct 13 bytes but still exited 10
at `F3 AF` at IP `11E8h`. [REPE SCASW](../architecture/runtime.md#directional-byte-scans)
resolved that stop. Original synthetic fixtures exercise the instruction
and service contracts without distributing the utility.

## ALUDE comparison

| Configuration at `51a0f2f` | Guest KiB | LINES bytes / exit | LAST bytes / exit | EMPTY bytes / exit |
|---|---:|---:|---:|---:|
| Linux host | 640 | 13 / 0 | 11 / 0 | 0 / 0 |
| 68000 vamos, 2 MiB | 640 | 13 / 0 | 11 / 0 | 0 / 0 |
| FS-UAE A500, 1 MiB Chip + 8 MiB Fast | 640 | 13 / 0 | 11 / 0 | 0 / 0 |
| FS-UAE A500, 512 KiB Chip only | 128 | 13 / 0 | 11 / 0 | 0 / 0 |

Each cell represents one launch with an exact raw match against the independent
reference. The acceptance runs used the standard host build and 68000 Hunk.
They exclude earlier development stops and diagnostic builds. Use a private
workspace with a fixed guest RAM configuration and the default one-million-unit
budget. Check executable hashes before and after, then remove disposable
guest copies. Landlock denied control-file reads and out-of-scope creation.
Seccomp denied socket creation.

- **Host and vamos.** Run the absolute host CLI with `TEE.EXE` or use
  `vamos -S -C 68000 -m 2048` with Latin-1 streams and
  `DF1:ALUDE DH1:TEE.EXE` on isolated volumes. Each case first passed
  the no-argument PSP check (`00 0D 31 00 A0`) and exact stdin echo.
  All twelve controls and six utility processes exited zero with empty
  separate stderr. Each process had a 10-second timeout and a 65,536-byte
  file limit.
- **FS-UAE.** Kickstart 1.3 rev 34.5, cycle-exact 68000, no slow RAM, JIT,
  MMU or FPU. Each profile first passed a 90-second control boot with PSP
  (`00 0D 31 00 A0` expanded or `00 0D 31 00 20` stock) and all three
  exact echoes, each with status zero. Use a fresh writable DH0 per boot,
  `S:ALUDE.cfg`, default reserve and an 8 MiB file limit. For N=0, 1, 2
  in table order, each separate boot had a 900-second ceiling and ran
  `ALUDE <DH0:N.in >DH0:mN.out TEE.EXE` followed immediately by
  `RC >DH0:rN.out`. The temporary native RC command saved the low byte
  of the previous CLI's `cli_ReturnCode`. A final PSP probe signalled
  completion. After shutdown each status file contained one `00` byte.
  These eight boots provide no separate stderr capture or physical hardware result.

This covers only short, redirected, no-argument input. Binary transparency,
large streams, file creation, multiple outputs, append and interactive use
remain unverified.
