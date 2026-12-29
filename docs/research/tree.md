# Microsoft TREE on a small directory catalog

With the tested MS-DOS 4.00 TREE.COM, ALUDE lists a directory and its
child on the native host, in vamos and in stock A500 emulation. The catalog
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

## What passed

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
