# Testing on a physical Amiga

The most useful result is a run of the current build on a real A500. The [roadmap](../ROADMAP.md) records an earlier Phase 1C hardware report. The more recent Kickstart tests used [FS-UAE](testing.md#kickstart-13-in-fs-uae), not physical hardware.

## Prepare the machine

1. [Build the Amiga executable](building.md#amiga-cross-build). Transfer `ALUDE` and the eleven `.COM` files from `build/amiga/` to an Amiga disk or accessible directory.
2. Note the model, CPU, accelerator (including ACA500+ if fitted), Kickstart version, Chip, slow and Fast RAM, and whether you booted into the CLI or Workbench. Note any `S:ALUDE.cfg` overrides. No settings file is required.
3. Open the Amiga Shell. Substitute the actual drive or path for `DF1:` in both places in each command.

## Run the examples

Start with the greeting, then check the two ways of writing the arguments. Each should print one line with CRLF and return to the prompt.

```text
DF1:ALUDE DF1:HELLO.COM
Hello from ALUDE

DF1:ALUDE DF1:ARGS.COM alpha beta
alpha beta

DF1:ALUDE DF1:WRITE.COM alpha beta
alpha beta
```

Run the remaining examples in order. Some deliberately omit the final newline, so the next prompt may appear on the same line.

| Command | Expected result |
| --- | --- |
| `DF1:ALUDE DF1:RET.COM` | Silent return to the Shell |
| `DF1:ALUDE DF1:COUNT.COM` | `123456789` |
| `DF1:ALUDE DF1:ALPHABET.COM` | `ABCDEFGHIJKLMNOPQRSTUVWXYZ` |
| `DF1:ALUDE DF1:SUM.COM` | `55` |
| `DF1:ALUDE DF1:CALL.COM` | `Subroutine test passed` |
| `DF1:ALUDE DF1:FLAGS.COM` | `CPU flag tests passed` |
| `DF1:ALUDE DF1:TRIM.COM` | `Left trimmed` |
| `DF1:ALUDE DF1:LOOP.COM` | Execution budget diagnostic, status 10 and return to the Shell |

Run `LOOP.COM` last. It deliberately loops forever in guest code to test whether ALUDE stops it. The diagnostic is expected for this program only.

## Report the results

Please include the build revision if known, the machine details above, each command, its actual output and whether the Shell prompt returned. For failures, include the full diagnostic and any steps needed to reproduce it. Partial runs are useful too, especially `ARGS.COM` and `WRITE.COM` on a physical A500. Do not attach ROMs, toolchain archives or commercial applications.

## Interactive text check

Build locally with `make test amiga verify-amiga-hunk`. Copy the following
binary files into a fresh writable test drawer and use the short destination
names shown. The repository includes the assembly for every guest. Keep
your existing configuration backed up. Use a private boot or spare boot disk
with its own S: if possible. No Workbench icons or installation required.

| Build file | Copy as |
| --- | --- |
| build/amiga/ALUDE | ALUDE |
| build/video_palette.com | P |
| build/keyboard_check.com | K |
| build/interactive_screen.com | D |
| build/interactive_file.com | J |
| build/video_memory.com | V |

On the test boot set these four lines in S:ALUDE.cfg. The 32 KiB reserve
is a small test setting. Close other applications first. Raising the memory
cap can leave insufficient Chip RAM for a contiguous screen.

```ini
MinRAM=128
MaxRAM=128
SystemReserve=32
Display=Screen
```

Run from that drawer in AmigaShell. After each command use `Echo $RC`
if your shell provides it, or check the immediate return code before
proceeding. Record failures and any diagnostic. Each successful test
should give zero and return to the Shell with the original colours.
Escape in the editor is a deliberate exception.

1. `Avail`, then `ALUDE P`. Expect a brief palette grid, full blocks,
   horizontal and vertical strokes and a heading. Some cells intentionally
   use equal foreground and background. Check both bottom corners and
   clipping on the monitor. The timed final frame closes itself.
2. `ALUDE V`. Check exit zero for direct colour memory and BIOS readback.
3. `ALUDE K`. Tap lowercase **a**, **Up**, **Escape** once each, in order.
   This checks BIOS peeking twice and consuming once. The display can be
   blank during this test. Use Ctrl+C to cancel if necessary.
4. `ALUDE D`. Read the banner, move the cursor and draw a trail. Stop
   typing to check cursor blink. Use Left Amiga+M/N to cycle screens
   and come back, then Escape. Repeat once and use Ctrl+C for status 10.
   Check memory with `Avail` after each return. Record free Chip and Fast,
   largest block and any growing loss. Watch for stuck key repeat.
5. Put **two bytes** `ab` without a newline in a new file named OLD.
   Use a fresh target NEW each time. AmigaDOS opens it before launch.
   Keep the Amiga output redirection immediately after the command name.

   ```text
   ALUDE >NEW --document=OLD --save-stdout J EDIT.TXT
   ```

   Move right once, type Shift+Z, press Return. Check status before
   `Type NEW` (aZb) and `Type OLD` (ab). Try Escape with another fresh
   target for status 2 and no published bytes. Inspect the source again.
   Avoid the CLI command-length limit by keeping paths short.

Report the ROM revision, CPU, PAL or NTSC, memory profile, screen switch,
key delay, font defects and any failure to restore the Shell. An optional
`build/bench-text-68k` measures execution and in-memory painting. It needs
additional memory. A stopwatch on the real editor and Chip RAM before,
during and after a session give separate evidence of actual usability.

## Original editor on an expanded A500

Use [the private TED 3.0 checklist](research/ted3.md), an authorised local
copy of the listed image and a fresh writable test drawer. Start with the
normal production Hunk and the 256 KiB profile there. The keyboard check
on real equipment must use actual keys. Report Right, Delete, Shift+Z,
F7 and Return individually, typed contents after returning to AmigaShell,
the OLD and NEW byte lengths, immediate exit code, PAL or NTSC and free RAM.
A guest can fill its working buffer without writing any output. On
failure keep OLD and capture the fault and startup settings. Do not include
the editor, its text, a ROM or an emulator disk image in your report.
