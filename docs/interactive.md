# Interactive DOS text

Start with the supplied 8086 programs. They use the same interpreter, COM
loader and guest services as other utilities. See the [original plan](decisions/0051-interactive-text.md)
and the [hardware checklist](hardware-testing.md#interactive-text-check).

## Try it

After the [normal build setup](../README.md), run:

```sh
make test amiga verify-amiga-hunk
build/alude --display=screen build/interactive_screen.com
```

Use the arrows to move the cursor. Type a letter to draw, then Escape to
return. A hosted interactive terminal needs at least 80 columns by 25 rows,
ANSI colour and UTF-8. It previews ASCII and the shading, line and block
range. Redirected input can drive a headless check. The Amiga uses its own
glyphs and Intuition input port.

For a one-line edit, choose a fresh directory. This example protects existing
files with shell noclobber. Press Right once, Shift+Z, then Return.

```sh
(
    set -eC
    printf ab >original.txt
    build/alude --display=screen --document=original.txt --save-stdout build/interactive_file.com EDIT.TXT >edited.txt
    printf aZb | cmp - edited.txt
    printf ab | cmp - original.txt
)
```

The sample accepts one printable line of at most 78 bytes without a line
ending. Left and Right move, printable characters insert, Return saves,
Escape cancels with status 2. It exercises BIOS, DOS open, read, seek, write
and close. The original input stays separate. The host may already have
created an empty output after cancellation. Only use the new file after
a successful exit. See the [file boundary](decisions/0052-document-capability.md).

## Choosing the backend

Place options before the program, in this order. The file and catalog
options are mutually exclusive. A literal `--` can protect a reserved
program name. Everything after the program becomes the DOS tail.

```text
ALUDE [--dos=3.30|4.00] [--display=auto|cli|screen] [--document=PATH [--save-stdout]] program [args ...]
```

Add one `Display=Auto`, `Display=CLI` or `Display=Screen` line to
`S:ALUDE.cfg` or the existing hosted config. The CLI override wins after
successful parsing. Geometry, font, depth and cadence are internal.
Invalid values and duplicate keys are errors.

* **Auto** starts with streams. A mode query and simple teletype message
  can stay there. A screen operation such as setting the cursor, BIOS
  keyboard input or a mapped video operand can activate presentation.
  Earlier stream writes stay on their original destination. If native
  opening fails, Auto can keep the logical display when resources permit.
* **CLI** keeps the text model available without a graphical surface.
  Use this for BIOS readback and shell filters. Native raw-key translation
  needs a screen. CLI input can remain subject to line buffering.
* **Screen** requests presentation before executing the first instruction.
  It reports an error if the Amiga screen or memory reserve cannot be obtained.
  CLI redirection still applies to DOS streams. In save mode guest console
  writes go to the virtual display so stdout can carry the exported bytes.
  A hosted terminal uses stderr for the preview if stdout is redirected.

A live screen renews the batch instruction allowance. Use Ctrl+C to break a
busy program. A normal filter still has the finite batch limit. Native
screen teardown allows up to 100 vertical blanks to see the last frame.
A key shortens this interval. Avoid redirecting stderr into an export.

## What is implemented

* 80×25 mode 03h. The BIOS page and CPU data operands see the same
  character and attribute pairs at B800:0000. Eight pages use 4,096 bytes
  each, including 96 bytes of padding per page. The cursor is separate.
  Direct VRAM writes never move it. The [BIOS table](architecture/runtime.md#text-bios)
  lists the supported functions. Mode 83h keeps the existing bytes.
* Scroll and clear inside inclusive bounds. AX=1003h selects blinking
  or bright backgrounds. Attribute bit 7 and cursor visibility participate
  in the changed-cell comparison. The native original 8×8 font includes
  single and double rules. The host preview approximates the cursor.
* INT 16h AH=00h and 10h wait, 01h and 11h peek with ZF, 02h gives the
  most recently observed modifiers. AL carries ASCII and AH the scan.
  BIOS peeks and DOS byte reads share typeahead. DOS delivers extended
  keys as zero then scan. INT 21h AH=01h,06h,07h,08h,0Bh and stdin reads
  cover a subset of console input. Blocking reads refresh before waiting.
  Repeated empty BIOS checks yield. The live pump keeps 16 pending words,
  discards overflow and still checks cancellation when full.
* Amiga raw keys currently assume US positions. Try arrows, Esc, Enter,
  Backspace, Tab, F1–F10, Shift, Ctrl and Alt. With Shift released the
  keypad supplies navigation, including 7/1 Home/End, 9/3 Page Up/Down,
  0/decimal Insert/Delete. Shift selects digits. Host terminal scan codes
  and held modifiers are approximations. DOS line editing, arbitrary
  national layouts, machine ports, hardware IRQs and window mode remain open.
* Document opt-in loads up to 16,384 bytes from a trusted operator path.
  The only operator document is EDIT.TXT with optional C: and root prefix. One open
  description, shared alias position. INT 21h AH=3Dh/3Fh/42h/3Eh open,
  read, seek and close. AH=43h/AL=0 returns the virtual read-only bit. Save opt-in adds
  3Ch/40h create and write and the limited 41h/56h staging steps.
  A successful final close, including replacement by force-dup, and
  successful guest exit publish the edited copy. Always choose a fresh,
  separate redirection target. The shell creates it before ALUDE starts.
  Save mode can also use the fixed RAM-only staging name `EDIT.$$$`
  for close, delete and replacement. Neither name is interpreted as a host
  path. This adds one more 16 KiB buffer in write-enabled sessions.

## Verification

The [fixtures](../tests/dos/) cover cursor, palette, BIOS data, scroll,
direct aliases, REP, teletype, peek/read, arrows, modifiers, drawing and
file edits. Run `make test` for portable cell, renderer, CPU, document
and input checks plus scripted CLI sessions. `make test-amiga` exercises
the 68000 logic and CLI in vamos. Native display checks need Intuition.
See [measurements and evidence](testing.md#interactive-baseline).


## Original editor

The [TED 3.0 trial](research/ted3.md) covers opening, cursor movement,
deletion, insertion, F7, confirmation and independent file readback.
Other programs may still hit unsupported CPU operations, interrupts, DOS
files or hardware. Record the first fault with the image hash, profile,
function, registers and IP. There is no application-specific code path.
