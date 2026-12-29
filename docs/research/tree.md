# Microsoft TREE on a small directory catalog

With the tested MS-DOS 4.00 TREE.COM, ALUDE lists nested directories
and files on the native host, in vamos and in stock A500 emulation. The catalog
supplies guest metadata. The guest cannot inspect your host directories.

## List two nested directories

Supply your own matching executable. Use a fresh report file. On AmigaOS,
put TREE.COM in the current directory and ALUDE on the command path.
The test used an empty input file named `e`, the startup drive DH0: and
`MinRAM=128` and `MaxRAM=128` in S:ALUDE.cfg (KiB).

```text
ALUDE <DH0:e >DH0:m.out --dos=4.00 --catalog D:0:LOGS D:1:SUB -- TREE.COM "/A  "
```

On a POSIX host with TREE.COM in the working directory and the same memory
settings, use the production build from the project root.

```sh
./build/alude --dos=4.00 --catalog D:0:LOGS D:1:SUB -- TREE.COM '/A  ' </dev/null >m.out
```

Keep the two spaces after `/A` inside the quotes for this comparison.
DOS receives a leading space, the switch, two spaces and a carriage return.
The length byte is 5. `D` means directory, `0` means the root of guest C:,
and `1` identifies the first catalog entry, LOGS. The second record makes
SUB a child of LOGS. See [catalog syntax](../../README.md#supply-a-guest-directory-catalog).

The raw 53 bytes below use Python byte-string notation. Each line ends
in CRLF. The root line includes a NUL at zero-based byte 27. A text viewer
can hide that byte. To check a transferred report, use binary transfer
and run this in the folder containing the report.

```python
from pathlib import Path

expected = (b"Directory PATH listing\r\n"
            b"C:.\x00\r\n"
            b"\\---LOGS\r\n"
            b"    \\---SUB\r\n")
assert Path("m.out").read_bytes() == expected
```

## Include files with /F

Give each file a parent, an 8.3 name and a size in bytes. Here R.TXT
belongs to the root, A.LOG to LOGS and N.ERR to SUB. The sizes describe
the entries. TREE prints only their names. The catalog supplies no file
contents.

Run these commands from the project root with the private COM in that
directory. Check each exit status before using its output. Both quoted
arguments end in two spaces.

```sh
./build/alude --dos=4.00 --catalog D:0:LOGS D:1:SUB F:0:R.TXT:3 F:1:A.LOG:5 F:2:N.ERR:7 -- TREE.COM '/A  ' </dev/null >dirs.out
./build/alude --dos=4.00 --catalog D:0:LOGS D:1:SUB F:0:R.TXT:3 F:1:A.LOG:5 F:2:N.ERR:7 -- TREE.COM '/A /F  ' </dev/null >files.out
```

On the emulated A500 we used a fresh drive per command. In the boot
drive root, A is ALUDE, T is TREE.COM and e is empty. The short names
keep both lines below 100 bytes. Read the binary return code immediately.

```text
A <e >m --dos=4.00 --catalog D:0:LOGS D:1:SUB F:0:R.TXT:3 F:1:A.LOG:5 F:2:N.ERR:7 -- T "/A  "
RC >DH0:m.rc
A <e >m --dos=4.00 --catalog D:0:LOGS D:1:SUB F:0:R.TXT:3 F:1:A.LOG:5 F:2:N.ERR:7 -- T "/A /F  "
RC >DH0:m.rc
```

The directory report matched the 53 bytes above. The file report retained
the NUL and included three lines of padding. This check uses the previous
example's `expected` value and preserves every trailing space.

```python
assert Path("dirs.out").read_bytes() == expected
files = (expected[:30]
         + b"|   R.TXT\r\n" + b"|" + b" " * 16 + b"\r\n"
         + b"\\---LOGS\r\n"
         + b"    |   A.LOG\r\n" + b"    |" + b" " * 16 + b"\r\n"
         + b"    \\---SUB\r\n"
         + b"            N.ERR\r\n" + b" " * 25 + b"\r\n")
assert len(files) == 167
assert Path("files.out").read_bytes() == files
```

For each command all three targets produced identical bytes. All six utility runs returned zero. Before
the two A500 boots a separate control boot verified both command tails,
binary stdin and catalog lookups using the same relative redirections.
The A500 captures include one zero byte per immediate status and a
completion marker on each drive.

## Start at a subdirectory

Use the same five records for both commands. LOGS and TMP are siblings
at the root. SUB belongs to LOGS. The first listing finishes SUB and then
returns to the root to print TMP. The second starts at `\LOGS`, so A.LOG
and SUB move left by one level and TMP disappears. The leading backslash
selects a path on guest C:.

On the host, keep the path and switches in one argument with two final
spaces. Use the same setup as above and check each exit status.

```sh
./build/alude --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- TREE.COM '/A /F  ' </dev/null >root.out
./build/alude --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- TREE.COM '\LOGS /A /F  ' </dev/null >logs.out
```

On the emulated A500 use the same short names as above. Run each pair
on its own fresh drive. Save `m` as `root.out` on the first drive and
`logs.out` on the second using binary transfer. Check each `m.rc` for
one zero byte.

```text
A <e >m --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- T "/A /F  "
RC >DH0:m.rc
A <e >m --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- T "\LOGS /A /F  "
RC >DH0:m.rc
```

Check the raw reports with Python. The bars in the root report show
where the next sibling will appear. The NUL follows the path in each
heading. The spaces on the separator lines are part of the output.

```python
from pathlib import Path

title = b"Directory PATH listing\r\n"
root = (title + b"C:.\x00\r\n"
        + b"+---LOGS\r\n"
        + b"|   |   A.LOG\r\n"
        + b"|   |" + b" " * 16 + b"\r\n"
        + b"|   \\---SUB\r\n"
        + b"|           N.ERR\r\n"
        + b"|" + b" " * 24 + b"\r\n"
        + b"\\---TMP\r\n")
logs = (title + b"C:\\LOGS\x00\r\n"
        + b"|   A.LOG\r\n"
        + b"|" + b" " * 16 + b"\r\n"
        + b"\\---SUB\r\n"
        + b"        N.ERR\r\n"
        + b" " * 21 + b"\r\n")
assert len(root) == 146 and Path("root.out").read_bytes() == root
assert len(logs) == 111 and Path("logs.out").read_bytes() == logs
```

The host, 68000 vamos and emulated A500 matched both reports exactly.
All six TREE calls returned zero. The A500 control boot verified the
two command tails, redirected input and catalog before the two utility
boots. The A500 commands measured 92 and 98 bytes before the line feed.

## Distinguish an empty directory from a missing path

**Check the exit status before accepting a report.** The catalog above
contains an empty TMP directory. BAD has no entry. Both commands printed
`No sub-directories exist` after the path heading. Only the status
distinguished success from failure independently of the path spelling.

```sh
./build/alude --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- TREE.COM '\TMP /A /F  ' </dev/null >tmp.out
printf '%s\n' "$?"
./build/alude --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- TREE.COM '\BAD /A /F  ' </dev/null >bad.out
printf '%s\n' "$?"
```

The host and 68000 vamos returned **0** for `\TMP` and **1** for `\BAD`,
with empty stderr. On the emulated A500, use the same short names as
above on separate fresh drives. Save each report before switching drives.

```text
A <e >m --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- T "\TMP /A /F  "
RC >DH0:m.rc
A <e >m --dos=4.00 --catalog D:0:LOGS D:1:SUB D:0:TMP F:1:A.LOG:5 F:2:N.ERR:7 -- T "\BAD /A /F  "
RC >DH0:m.rc
```

The immediate `m.rc` contained one byte, hex `00` then `01` respectively.
The A500 test captured no separate guest stderr. All three targets produced
these exact 60-byte reports, including the NUL at offset 30 and extra LF.

```python
from pathlib import Path

for name, path in [("tmp.out", b"C:\\TMP"), ("bad.out", b"C:\\BAD")]:
    report = (b"Directory PATH listing\r\n" + path + b"\x00\r\n"
              + b"No sub-directories exist\r\n\n")
    assert len(report) == 60 and Path(name).read_bytes() == report
```

The missing path remains a diagnostic case. The earlier native build
stopped at IP 149Fh with status 10 after the 33-byte heading. The
[IFSFUNC installation reply](../decisions/0049-ifs-installation.md)
in `7a6a59a` let TREE return 1. The expected `Invalid path` text was
absent from both native streams. [DOS handle 2](../architecture/runtime.md#redirected-stream-handles)
is opaque. The native empty case used `9b056eb`, and both Amiga emulators
used the same `7a6a59a` executable.

## Directory listing test setup

At `9b056eb` each target returned zero. The native CLI and 68000 vamos
(2 MiB) produced empty stderr. A separate vamos driver redirected input.
The production executable was identical in vamos and FS-UAE. FS-UAE used
a 68000 A500 with Kickstart 1.3 revision 34.5, 512 KiB Chip RAM, no slow
or fast RAM, cycle-exact CPU and JIT off. This was emulation.

On a fresh control drive the command tail, six binary input bytes and
catalog probes passed before a separate boot with the utility. Each boot
started with FAILHIGH. RC captured the immediate CLI result as a single
zero byte after each program. A final PSP marker confirmed completion.
Guest stderr was not captured separately there. The first setup script
stopped before boot because it omitted the drive directory. The corrected
script created that directory before S: on each fresh drive.

The previous build stopped after LOGS on a failed word read at 08CCh.
The [empty DOS 4 lead-byte list](../decisions/0048-empty-lead-list.md)
let traversal reach SUB. A separate FreeDOS run reporting DOS 7.10 returned 2 with
empty stdout, consistent with the utility's version check. The DOS 4.00
profile selects specific services. An independent DOS 4 directory listing
is still needed for a compatibility comparison.

## External executable

The private build used [Microsoft's TREE sources](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE/TREE.ASM)
and [build rules](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE/MAKEFILE) at revision `2d04cacc5322951f187bb17e017c12920ac8ebe2`.
The [output routine](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE/TREE.ASM#L1428)
and [length calculation](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE/TREE.ASM#L778)
explain why the terminator can reach redirected output.
The resulting 6,302-byte COM has SHA-256
`a830b50b7304bebda3d82e98e13f758b1ede9a90bcb6917ea8f62aab6b01a0d5`. See the
[research review](engines.md#microsoft-ms-dos-40-tree).
