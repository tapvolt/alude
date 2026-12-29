# TED 3.0 compatibility trial

An unchanged, privately held DOS COM loaded **axb**, moved right one
character, deleted **x**, inserted uppercase **Z**, saved **aZb** and
exited with code 0. The original stayed **axb**. A separate native 68000
AmigaDOS program read both files and checked their exact lengths and bytes
in an expanded Kickstart 1.3 A500 emulation.

See [version, source and SHA-256](engines.md#private-ted-30-launch). The
manual is dated March 1991 and its revision entry for David King is dated
2 March. This identifies one tested image. There is no project licence
for redistributing it. Supply your own authorised copy. No third-party
archive, document, executable, screen capture or guest code is part of
this repository or the hardware kit.

## Repeat the edit

Use a fresh private drawer and a trusted input OLD containing just three
ASCII bytes `axb` without a newline. Use a **new** name NEW for stdout.
DOS sees EDIT.TXT. Native redirection can truncate its target before
ALUDE starts. Never select OLD as the target.

The Amiga test used a spare S:ALUDE.cfg with these settings on a machine
with expansion RAM. Record and restore any prior settings.

```ini
MinRAM=256
MaxRAM=256
SystemReserve=64
Display=Screen
```

With ALUDE and your original TED3.COM in the current drawer:

```text
ALUDE >NEW --document=OLD --save-stdout TED3.COM EDIT.TXT
```

On a Linux terminal use:

```sh
(
    set -eC
    printf axb >OLD
    build/alude --display=screen --document=OLD --save-stdout "$TED_PATH" EDIT.TXT >NEW
    printf aZb | cmp - NEW
    printf axb | cmp - OLD
)
```

Set TED_PATH to the absolute path of the verified original before starting.
Keep the terminal at least 80×25. Keep stderr separate. On opening, check
the first line with the cursor at the start and the function-key strip
below. Tap Right, Delete, Shift+Z, F7, then Return at the name prompt.
Keep insert mode on. The preview should show aZb before saving.
If the terminal does not send a DOS-compatible F7 sequence, Ctrl+K then
X is the documented alternate. A separate host insert-only session used
that chord. Do not change the proposed DOS filename or request backups.

After returning to AmigaShell, check the immediate status, then use
`Type NEW` and `Type OLD`. The respective visible strings should be
`aZb` and `axb`. Neither has a final newline. Exact expected byte strings
are `61 5A 62` and `61 78 62`. An empty redirected file alone is not
proof of a save. Keep your source until you have inspected the result.

## Evidence and limits at 6bd737b

The operator supplied the location of the original archive. The measured
display and save failures used the same file hashes throughout. The raw
markers below are from the tool invocation, not the editor executable.


* **Host production CLI.** Input came from a pseudo-terminal with the
  preview on its stderr. The unchanged COM ran with restricted file
  access and network denial. Right, Delete, Z, F7 and Return arrived in
  that order. The controller captured text updates, verified the terminal
  attributes after exit and compared the export and source separately.
  The initial headless budget stop at 1B44h followed a BIOS peek. A live
  terminal provided interactive input without changing the batch limit.
* **Expanded A500.** FS-UAE 68000, cycle exact, JIT off, no FPU or MMU,
  ROM 34.5, 1 MiB Chip, no slow RAM, 8 MiB Fast. The test Hunk used a
  private input harness. It waited for the editor to show axb in the
  active text page, passed five synthetic Amiga raw codes and Shift
  through the native translator and checked the aZb row before F7.
  Intuition screen, rendering, interpreter, DOS calls and save path ran
  normally. The script bypasses physical keys and IDCMP delivery.
  The unmodified DOS guest was copied as J and compared byte for byte
  before removal. Its return code was recorded immediately as 00.
  The Shell then invoked an independent native program. It used AmigaDOS
  Open, Read and Close on the two distinct files, reading up to four bytes
  to detect excess length. Its success marker was `4F 4B 0A` (OK and LF).
  The isolated run completed in 28.1 s including startup and shutdown.
  These timings give no per-key latency or hardware claim.
* **Earlier observations retained.** A first expanded pass produced the
  correct bytes, return 0 and PSP probe `00 0D 31 00 40`. The wrapper
  timed out waiting for a 128 KiB high byte (20h). The configured 256 KiB
  paragraph count ends in 4000h. The separate native-reader trial above
  replaced that check with a direct file comparison.
* **Stock A500.** With 512 KiB Chip alone, a 192 KiB guest, 32 KiB reserve
  and the same automated input build, the immediate result was 10 and
  the new file stayed empty. The cause is undetermined. The 128 KiB
  profile for smaller examples falls below the editor's stated requirement.
* No manual visual assessment, real keyboard, real hardware, multiple
  document support, PC graphics, printer, DOS shell session, backup-file
  support or full editor command matrix is claimed. The real keyboard
  and both PAL and NTSC profiles remain on the [hardware card](../hardware-testing.md#interactive-text-check).

## General changes exercised

The first stop was the BIOS adapter query (188Ch), then unchecked video
status (1893h). Additional stops exposed missing CS data operations and
an XT model read. An unsigned byte multiply blocked cursor calculation.
INT 10h/02h received column 80 on row 24, a parked cursor. A scroll
request used the same oversized inclusive endpoint. Storing raw cursor
coordinates separately from checked cell addresses and clipping the lower
rectangle fixed both cases. Checked CS byte flags and word increments
allowed editing. The final service work was attribute lookup and private
replacement via a DOS temporary name.

The original [adapter](../../tests/dos/video_info.asm),
[arithmetic](../../tests/dos/word_math.asm) and
[replacement](../../tests/dos/document_stage.asm) fixtures plus CPU,
page and renderer tests exercise the behaviour independently. No launch
branch checks the editor binary, name, checksum or guest instruction pointer.
