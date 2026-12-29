# 0051 — Interactive text on the existing interpreter

## Baseline and plan before implementation (0697d6c)

The runtime and guest-memory invariants and instruction coverage remain the
starting point. The C99 interpreter decodes 8086 instructions, ModR/M and
selected prefixes, charges REP per iteration and returns to the DOS loop
at INT. It supports integer ALU, branches, stack, segment, string and
selected multiply/divide forms. Unsupported encodings fault at the original
IP. There is no JIT, hardware interrupt scheduler, port bus or FPU. The
one-million-unit limit and 1024-unit break callback bound batch work.

The CLI stages COM or bounded relocated MZ at PSP 0200h with environment
01FFh. One checked RAM span starts at 01FF0h and ends at or below A0000h.
Little-endian accesses check the whole width, reject offset wrap and use
individual bytes. DOS data reads additionally expose zero display geometry,
unavailable ROM date and a DOS 4 empty lead-byte list. Code, stack and bulk
DOS transfers have distinct checks. DOS 3.30 or 4.00 supplies termination,
stream handles, stdin read/seek, raw stdout, memory allocation/resize,
vectors, version, directory navigation and DTA searches on an optional
read-only 64-record metadata catalog. No guest file contents or writable
mount. INT 1Ah returns fixed ticks; INT 10h and 16h have no default services.
Installed guest vectors matter. DOS input blocks in the host and standard
output preserves arbitrary binary data.

The POSIX and Amiga adapters share main, strict bounded configuration
(MinRAM, MaxRAM, PreferFast and SystemReserve), allocation and loader.
Kickstart 1.3 uses native DOS streams, Exec memory and Ctrl+C polling.
The Amiga build is a plain soft-float 68000 Hunk. Host and vamos suites
exercise CPU, memory, loader, arenas, services and CLI fixtures. ROM tests
exercise a CLI with redirected streams. Neither proves interactive graphics
or physical hardware. No mission manifest is selected in this working tree;
ROADMAP and this decision track the work.

## Sequence and proof

1. Standalone caller-owned byte pairs, page-local cursors, attributes,
   checked regions, text operations. Test without opening anything.
2. Route default INT 10h through the same state. Test with original COM
   programs, preserving installed handlers and raw CLI teletype output.
3. Map only bounded video data outside RAM. Check aliases, words, REP,
   failure atomicity and BIOS coherence. Compare snapshots at presentation
   time rather than remembering writes in every CPU instruction.
4. Provide an optional Intuition/graphics backend and original bitmap art,
   portable difference detection and resource cleanup. Respect OCS hires
   plane limits. Exercise both display standards where possible.
5. Share a bounded key queue between BIOS and console calls. Poll at
   execution boundaries, wait for events on blocking reads, retain Ctrl+C.
6. Integrate Auto, CLI and Screen via settings and launch override. Keep
   regular redirected streams separate from the display. Reserve a backend
   seam for a future window.
7. Add integrated editing and explicit private file tests. No implicit
   guest filesystem. Identify an editor by documented rights, architecture
   and checksum before any original guest trial. Record stops as stops.

For each change check locally on the host, cross-build, run 68000 vamos
and inspect the Hunk where applicable. Use fresh isolated volumes for ROM
checks. Record measured configuration and distinguish hardware from emulation.

### Portable pages

The eight 4,096-byte strides each expose 4,000 visible bytes. Space/07
initializes all pages including padding; scrolling and repeats stay visible.
Shape scanlines are 0..7 for the initial font. Attribute byte bits 0..3
select foreground, 4..6 background, bit 7 selects blink or bright background.
The portable tests exercise these operations on host and in 68000 vamos.

### OCS presentation

Use one dirty comparison per eligible presentation (40 ms, half-second
phase), including old and new cursor coverage. A stable page repaints
zero cells. A forced first or final frame paints 2,000. This bounds work
without putting a dirty callback in the guest write path or missing alias
writes. Each 8x8 glyph maps to one byte across eight rows of four planes.
A 640x200 four-plane bitmap requires 64,000 Chip bytes excluding system
overhead. The same noninterlaced geometry fits PAL and NTSC. Intuition
owns the screen and backdrop window. Program-owned glyphs require no
installed font. Render tests exercise the portable callback independent
of native window creation.

### Input

INT 16h consumes a scan:ASCII pair. ZF reports empty on peek, otherwise
the next read gets the same pair. DOS reads an extended key as zero then
its scan byte. The backend keeps additional messages until requested;
there is no polling thread. The synthesised BIOS modifier mask follows
the most recent native qualifier. Tests cover peek, read, flags, extended
keys and cancellation using a deterministic source.

### Selection

Display uses the same one-kilobyte per-launch parser as RAM settings.
Auto is lazy: a mode query alone, BIOS teletype and ordinary filter use
do not open a screen. Cursor positioning, mode selection, BIOS keys
and video-memory operands can promote the session. CLI keeps in-memory
BIOS pages. Screen requests immediate presentation before execution.
Redirection remains a property of each native stream. Key events go
through the separate OS window port on Amiga. No CPU headers depend on
Intuition. The hosted backend uses a terminal if interactive, otherwise
it is a headless fixture runner. Ctrl+C cancels the CLI and the native
window. Batch budgets are unchanged. A live screen renews slices until
exit or cancellation. SystemReserve is rechecked on page and screen
acquisition. A large guest allocation can leave too little contiguous
Chip memory. Use fixed 128 KiB for the screen fixtures on a stock A500.
