# Everyday text filters

## First run on the host

At revision `3ac4adf`, **0 of 4** programs matched the reference on their
first launch. Three stopped on the same word test in memory. The fourth
stopped on a single-bit rotate. This small sample includes three programs
from one package, so the shared failure may reflect a common startup
library. It measures these four invocations only.

All cases used the same 29 bytes from a seekable input file,
`Alpha 12\r\nBeta 34\r\nAlpha 56\r\n`. The comparison uses raw bytes and
the immediate DOS exit code. In the table, command tails omit a leading
space and two trailing spaces preserved from FreeCOM redirection.

| Program and guest arguments | FreeDOS stdout | DOS exit | First ALUDE stop |
|---|---|---:|---|
| `XGREP.COM Alpha` | `Alpha 12\r\nAlpha 56\r\n` | 0 | `0629h` ROL BL,1 |
| `TR.COM a A` | `AlphA 12\r\r\nBetA 34\r\r\nAlphA 56\r\r\n` | 0 | `0D07h` TEST word [29C2h],0200h |
| `FAM.COM \F2` | `\r\n\r\n\r\n` | 0 | `1D73h` TEST word [3E88h],0200h |
| `PRINTF.COM [s]` | `[s]` | 0 | `0E57h` TEST word [2A02h],0200h |

FreeCOM stripped the percent sign from `[%s]` in the batch command.
The PSP probe established the literal `[s]` seen by the guest, which
ALUDE replayed. This row tests literal output only. FAM's selected field
was absent. Keep the blank lines and TR's extra CR in the comparison.

For the independent DOS reference, use the [isolated FreeDOS setup](tee-reference.md)
with a new floppy image per invocation. Record the executable hash,
the echoed input and status 7, the raw command tail and status 9, and
both batch markers. Save the redirected output and capture ERRORLEVEL
immediately after the utility. The captures have no separate DOS stderr.

The host used fixed 128 KiB conventional RAM, a private HOME and independent
PSP and stdin controls before each utility. All four exited 10 with empty
stdout and an unsupported opcode on stderr. The offsets above use the
reported IP and the pinned COM file at origin 0100h. Each isolated host
launch had a 25-second timeout and 64 KiB per output stream. File and
socket denial probes ran before execution. Retain the initial score after
fixes and count timeouts separately within the original four.

### Reproduce the host comparison

Build the host CLI and the PSP and stdin fixtures with `make test`.
Set MinRAM and MaxRAM to 128 in the private configuration. Use a fresh
working directory for each case and a separate process for each control.
Pass the command name by itself as the first argument. Split the switches
and words on spaces but keep two extra spaces inside the final argument.
For example, use `TR.COM a 'A  '` after the ALUDE executable in an isolated
POSIX shell. Capture stdout and stderr separately and save the return
code before comparing. The PSP control should end with CR, byte 31h and
the exclusive program end 2000h in little-endian order.

## External files

The [FreeDOS 1.4 archive](engines.md#everyday-text-filters) supplied these
COM files. Keep them outside the checkout. Static inspection of direct
control flow from 0100h found no later integer instructions on the paths
examined. Indirect transfers leave CPU coverage open.

| Member | Bytes | SHA-256 |
|---|---:|---|
| `BIN/TR.COM` | 11680 | `2c8f60ee5288377fd1cb34fa2be185850c94641a4009e801194265774e8e5f06` |
| `BIN/FAM.COM` | 17696 | `e9ed7b9c215e50dd58549953258dea84bc07b7f01b3cd4f2b27a4a0b19372529` |
| `BIN/PRINTF.COM` | 11160 | `05006447037c2885dfadf732c9cf89c98c392c86edf3aa453e95dc93711c00bd` |
| `BIN/XGREP.COM` | 3380 | `f67e4785ba34b676716aab8e1ea30d1057bab9c62bb979cd9d7d50239b86ae08` |

## Follow-up inputs

For useful field extraction, change each space in the 29-byte example to
a comma and use `FAM.COM /C, \F1`. The reference gives `12\r\n34\r\n56\r\n`.
Use `PRINTF.COM Report` for a heading with no line ending. It writes the
same six bytes on both tested inputs and serves as a startup control.

| Utility | Second input | DOS stdout | Exit |
|---|---|---|---:|
| XGREP | `Gamma 78\r\n` | empty | 1 |
| TR | `Gamma 78\r\n` | `GAmmA 78\r\r\n` | 0 |
| FAM | `Gamma,78\r\n` | `78\r\n` | 0 |
| PRINTF | `Gamma,78\r\n` | `Report` | 0 |

The two follow-up sets reuse the original XGREP and TR three-line captures.
The six additional host launches stopped at the same respective locations
with status 10 and empty stdout. XGREP's expected empty output on a miss
shows why the status matters.

## Format three fields from redirected input

The same [DOSUTIL PRINTF.COM](#external-files) used for the constant
heading can take a format on the first line of stdin. The next three
fields supply the three substitutions. The format ends in a literal
backslash and lowercase n. Each input line ends in CRLF.

| Case | Input bytes written as escapes | Output bytes written as escapes |
|---|---|---|
| LIST | `%s:%s,%s\\n\r\nWARN paper jam\r\n` | `WARN:paper,jam\r\n` |
| TAG | `%s:%s,%s\\n\r\nINFO\tready\r\n42\r\n` | `INFO:ready,42\r\n` |

Here `\\` represents one backslash and `\t` represents a single tab.
Each input is 28 bytes. TAG puts the last field on a separate line.

At `14de81e` the host CLI with 128 KiB of guest RAM matched both FreeDOS
outputs (16 and 15 bytes) and returned zero with empty stderr. FreeCOM
left three spaces after the program name. To reproduce that tail on
the host, pass one argument containing two spaces, as in
`./alude PRINTF.COM '  ' <list.in >list.out`. The loader supplies
the leading space. The PSP probe returned `03 20 20 20 0D 31 00 20`.

The production 68000 Hunk under vamos with 2 MiB and the same 128 KiB
guest allocation also matched both outputs and returned zero with empty
stderr. Both input echoes and PSP probes matched before each case.
An earlier checksum check looked for the host executable in the wrong
directory and stopped before any guest launch. These two cases extend
the existing PRINTF results and leave the original four-program score intact.

On the emulated A500 with 512 KiB Chip RAM, no expansion and Kickstart
1.3, set `MinRAM=128` and `MaxRAM=128` on separate lines in `S:ALUDE.cfg`.
Use a fresh disposable drive for each case. Place the pinned program
in the current directory and save the case input as `DH0:0.in`. Run
this command once per drive, keeping both spaces inside the quotes.

```text
ALUDE <DH0:0.in >DH0:m0.out PRINTF.COM "  "
```

Compare each drive’s `m0.out` with its row above. A control boot verified both
command tails and input echoes. Each fresh FS-UAE utility boot produced
the exact bytes above and an immediate Amiga CLI return byte of 00.
The ROM runs had no separate stderr capture. Physical hardware is untested.

## After the memory TEST change

On host revision `97677b3`, **2 of the original 4** invocations matched.
The three-line and one-line follow-up sets also matched two of four each.
The frozen baseline stays at zero of four. Reused inputs count once per
invocation across the sets, giving five matches in ten distinct cases.

| Program | Exact stdout and exit matches | Observation |
|---|---:|---|
| TR | 2/2 | Both captures include CR CR LF. |
| PRINTF | 3/3 | Both literal arguments worked, including the six-byte heading on two inputs. |
| FAM | 0/3 | All stopped at IP 20B1h on the SS override for MOV DI,[DI]. |
| XGREP | 0/2 | Both still stopped at IP 0629h on ROL BL,1. |

Successful host runs had empty stderr. Each failure produced empty stdout,
status 10 and an unsupported opcode diagnostic. Each of the ten distinct
invocations passed both controls. The same guest file hashes, RAM settings,
command tails and seekable input bytes were used for both builds. The
production change added a general word-sized immediate test to checked
memory operands. Its effect here was to let three programs advance beyond
startup and two finish. These are host results only.

## After the SS word load

At `a2fb5ae`, the host still matched two of the original four programs.
TR and PRINTF retained all five matches across the ten distinct commands.
FAM reached IP 1E81h on the blank field and 2202h on both comma-separated
inputs. Both locations decode to a byte store through SS at DI. XGREP
stopped at the original rotate. All five failures returned 10 with empty
stdout. The PSP and input controls passed throughout.

## After the SS byte store

Host revision `e2a2ba2` matched **3 of 4** original programs and **8 of 10**
distinct cases at 128 KiB. FAM returned three empty lines for the missing
field and extracted the second column on both comma-separated inputs.
All three FAM results matched FreeDOS exactly with status 0. TR and PRINTF
kept all five matches. XGREP still returned 10 with empty stdout on both
inputs, including the miss where the reference returned 1. All command-tail
and redirected-input controls passed. See the [stock report](#a-two-command-amiga-report) for the later workflow.

## After the byte rotate

On host revision `bfc66c2`, XGREP returned 1 with empty stdout and stderr
for the one-line miss, matching FreeDOS. The three-line match still
returned 10 with empty stdout and stopped at IP 08E9h. The pinned file at
that offset decodes as ADC BH,BL. The other three programs kept all eight
matches and the controls passed. This brings the host to **9 of 10**
distinct cases and **3 of 4** original invocations.

## After byte ADC

With `7381649`, the host matched **4 of 4** original invocations and **10 of
10** distinct inputs and argument sets at 128 KiB. The original first-run
score remains **0 of 4**. The matching search produced 20 bytes and returned
0. The miss returned 1 without output. All native diagnostic streams were
empty. The fixes implement ordinary 8086 operations used by these programs.
The argument parser, DOS services and executable images stayed the same.

## Extract byte sizes from a root listing

Use the [original 8086 report](../../README.md#list-root-file-sizes) to
list root files, then use [FAM.COM](#external-files) to keep the second
comma-separated field. The sizes are declared metadata. Neither stage
opens an archive. This example shows why a zero-byte file and a directory
with no root files give different results.

Build the report with `make build/test-manifest.com`. In a private host
directory with the production CLI, a copy of the report as M and your own
matching FAM.COM, use fresh outputs and check each status. The two final
spaces inside the quotes reproduce the FreeDOS tail.

```sh
./alude --catalog F:0:A.ZIP:0 F:0:B.ZIP:65537 -- M </dev/null >q || exit 1
printf 'A.ZIP,0\r\nB.ZIP,65537\r\n' | cmp - q || exit 1
./alude FAM.COM /C, '\F1  ' <q >o || exit 1
printf '0\r\n65537\r\n' | cmp - o || exit 1
```

Check the saved file before starting FAM. On AmigaDOS use the following
commands individually on a fresh drive. A is ALUDE, F is FAM.COM and e
is an empty file. Use different names for the program and its report
because AmigaDOS treats M and m as the same name. RC is a test helper
that writes the low byte of the previous CLI status. For manual use,
omit the RC lines and check each return code immediately in the Shell.

```text
A <e >q --catalog F:0:A.ZIP:0 F:0:B.ZIP:65537 -- M
RC >DH0:q.rc
A <q >o F /C, "\F1  "
RC >DH0:o.rc
```

Check the first status before starting the second command. With RC,
`q.rc` must contain one zero byte. Continue only on success with a fresh
regular q containing the expected bytes. Check `o.rc` and o the same way. On another fresh drive try a root
containing only the directory BOX:

```text
A <e >q --catalog D:0:BOX -- M
RC >DH0:q.rc
A <q >o F /C, "\F1  "
RC >DH0:o.rc
```

| Root entries | Report q | Sizes o | Exit codes |
|---|---|---|---|
| Two files | `A.ZIP,0\r\nB.ZIP,65537\r\n` (22 bytes) | `0\r\n65537\r\n` (10 bytes) | 0, 0 |
| BOX only | New empty file | Separate new empty file | 0, 0 |

Here `\r\n` denotes bytes 0D 0A. The first file contributes the digit
zero. The second size exceeds a 16-bit word. A directory contributes
no file row. A missing report or a failed command invalidates the result.

### What the file-size comparison checked

At `896330a` the host, 68000 vamos with 2 MiB and the emulated A500 agreed
on all four files. Each used a fixed 128 KiB guest and the default DOS
3.30 profile. FreeDOS ran only FAM on the two frozen inputs. The expected
report came from the synthetic catalog. The first FreeDOS checksum list
included its own empty-file hash. A separate check verified all 16 saved
files and preserved the original failed check.

On the host and vamos the report file and FAM input shared the same
device and inode. Both stages returned zero with empty stderr. The
vamos driver opened the saved report read-only with OpenFromLock and
selected it as input for RunCommand. An earlier driver stopped before
loading ALUDE when vamos could not list the input directory.

The first native command-tail probe omitted two trailing blanks. The
corrected tail was `0A 20 2F 43 2C 20 5C 46 31 20 20 0D` through CR.
The directory probe printed the DOS version and returned 1 when it found
a file first. It requires a directory. Only the BOX case exercised that
probe successfully. Separate input echoes matched all 22 bytes and the
empty file.

FS-UAE emulated a 68000 A500 with Kickstart 1.3, 512 KiB Chip RAM and
no expansion RAM. The control boot checked both tails, both inputs and
BOX. The first setup stopped before boot on the M and m name collision.
The corrected scripts used q. Each report boot began with FAILHIGH and
recorded both statuses before the final marker. In the scripts RC only
recorded the status. FAM could start before the host noticed a failure.
We checked both bytes and both reports after shutdown. The scripts fed
q directly to FAM without a host rewrite. We captured no separate guest
stderr on the A500.

## Count adjacent file sizes

To spot consecutive files of the same size, feed the saved sizes from
[the root listing](#extract-byte-sizes-from-a-root-listing) to
[UNIQ 1.2](#collapse-adjacent-records-and-count-runs). A.ZIP and B.ZIP
form one run. C.ZIP breaks it, so D.ZIP starts a new run even though it
has the same declared size as A.ZIP. The catalog supplies names and sizes
only. The commands read no ZIP contents.

In a fresh private host directory put the production CLI, the report as
M, FAM.COM as F and UNIQ.EXE as U. Keep both spaces before each closing
quote in the utility arguments. Each utility reads its predecessor’s
saved output file.

```sh
./alude --catalog F:0:A.ZIP:65537 F:0:B.ZIP:65537 F:0:C.ZIP:0 F:0:D.ZIP:65537 -- M </dev/null >q || exit 1
printf 'A.ZIP,65537\r\nB.ZIP,65537\r\nC.ZIP,0\r\nD.ZIP,65537\r\n' | cmp - q || exit 1
./alude F /C, '\F1  ' <q >o || exit 1
printf '65537\r\n65537\r\n0\r\n65537\r\n' | cmp - o || exit 1
./alude U '-c  ' <o >r || exit 1
printf '   2 65537\r\n   1 0\r\n   1 65537\r\n' | cmp - r || exit 1
```

On a fresh AmigaDOS drive use M, F and U as above, A for ALUDE and an
empty file e.
Run one command at a time. Check the return code immediately and compare
each new file with the bytes above before continuing. The RC helper in
the test records a single zero byte for each successful command.

```text
A <e >q --catalog F:0:A.ZIP:65537 F:0:B.ZIP:65537 F:0:C.ZIP:0 F:0:D.ZIP:65537 -- M
RC >DH0:q.rc
A <q >o F /C, "\F1  "
RC >DH0:o.rc
A <o >r U "-c  "
RC >DH0:r.rc
```

The count takes four columns, followed by a space and the size. Each
line ends in CRLF. The 32-byte report r reads as follows:

```text
   2 65537
   1 0
   1 65537
```

At `8c421a5` the host, 68000 vamos with 2 MiB and FS-UAE emulating a
512 KiB Chip-only A500 with Kickstart 1.3 agreed byte for byte on q
(48 bytes), o (24 bytes) and r (32 bytes). All used a fixed 128 KiB
guest with DOS 3.30. FreeDOS started with the literal 48-byte input
shown above. It ran FAM, then UNIQ on FAM’s saved output.

The host and vamos checks matched each producer’s output file to the
next input by device, inode and digest. Both captured empty stderr.
On the emulated A500 a separate control boot checked the three argument
tails and echoed both inputs. The report script redirected q and o
directly and recorded the three return codes. It could continue after
an error. After shutdown we verified three distinct files, three zero
statuses and the end marker. The A500 test captured no separate stderr.

## Count each size across the whole listing

The [adjacent count](#count-adjacent-file-sizes) splits the three
65,537-byte files into two groups. To get one count per size, start
with the original 24-byte file o, while it still has one line per file.
Sort those lines before counting. Sorting the earlier count report r
would keep the counts attached to the sizes and give a different result.

Copy the 8,409-byte [FreeDOS SORT](engines.md#freedos-sort--external-research-only)
as S on the host and use U from the previous example. Use fresh q and r
in a separate directory with ALUDE and the saved o. Leave the two spaces
after `-c` inside the quotes.

```sh
printf '65537\r\n65537\r\n0\r\n65537\r\n' | cmp - o || exit 1
./alude S <o >q || exit 1
printf '0\r\n65537\r\n65537\r\n65537\r\n' | cmp - q || exit 1
./alude U '-c  ' <q >r || exit 1
printf '   1 0\r\n   3 65537\r\n' | cmp - r || exit 1
```

On AmigaDOS start in the root of a fresh writable `DH0:`. Put ALUDE
there as A, SORT.EXE as T and UNIQ.EXE as U. The name S is already
used by the system directory. Verify o against the first `printf` above
and copy it in binary mode to `DH0:b`. Check that q, r, q.rc and r.rc
are absent so the redirects cannot overwrite the earlier reports.

The commands use relative names for programs and data. The Shell
redirects the RC helper’s output to absolute paths on the same drive.
Put RC in the root too, or omit its lines and check the Shell status
immediately after each command. Before starting U, check
that SORT returned zero and q matches the second `printf` above. Check
r against the third `printf` and confirm U returned zero. With RC, each
status file should contain exactly one zero byte.

```text
A <b >q T
RC >DH0:q.rc
A <q >r U "-c  "
RC >DH0:r.rc
```

Read the first column as a file count and the second as bytes per file.
The 20-byte r has two CRLF-terminated lines:

```text
   1 0
   3 65537
```

SORT compares text. Equal decimal strings group together, but a size
like 10 can precede 2. Equal sizes alone cannot identify duplicate contents.

### What the sorted comparison checked

The host and 68000 vamos (2 MiB) each read their own saved FAM output.
UNIQ read the file SORT wrote. Both handoffs matched by device, inode
and digest. Both utilities returned zero with empty stderr. FreeDOS ran
SORT on the saved 24 bytes from its earlier FAM test, then UNIQ on the
saved SORT result in a separate boot. The FreeDOS input came from a
literal listing of the four synthetic records.

For this comparison FS-UAE emulated a cycle-exact 68000 A500 with
Kickstart 1.3 and 512 KiB Chip RAM only. All three ALUDE runs used
128 KiB of guest RAM and DOS 3.30. A fresh control boot checked SORT’s
empty argument tail and echoed the sorted input. The earlier controls
covered the unsorted input and UNIQ’s argument. A separate report boot
fed q directly to UNIQ. The script recorded each status immediately
and could continue after an error. After shutdown both status bytes
were zero, the end marker was present and q and r matched the other
runs byte for byte. The emulator captured no separate guest stderr.

The A500 input b came from the earlier report’s saved o. Later vamos
staging overwrote five setup files in that earlier test directory.
We verified all 44 files listed in the two original receipts and checked
o against the host, vamos and FreeDOS copies. The original setup can
no longer be verified in full. The new boots used a separate directory
with independently checked inputs.

### Empty listing or zero-byte file?

Check that each command succeeded and created a fresh output file.
Then look at the sizes file **before sorting**. A zero-byte file has a
size to count. A directory-only root has no file sizes to count.

| Example | Sizes from FAM | What to look for |
|---|---|---|
| [BOX only](#extract-byte-sizes-from-a-root-listing) | Empty file (0 bytes) | No size rows |
| A.ZIP and B.ZIP | `0\r\n65537\r\n` (10 bytes) | The first three bytes are the digit zero and CRLF |
| Four files above | `65537\r\n65537\r\n0\r\n65537\r\n` (24 bytes) | The line `   1 0` in r counts one zero-byte file |

The BOX test ended after FAM. A [separate clean-log test](#count-errors-across-the-whole-log)
ran FreeDOS SORT without switches on an empty file, then ran UNIQ
with `-c` on SORT’s empty output. Both commands returned zero and
created distinct empty files. If an output is missing
or a command failed, discard the result even if the redirect created
an empty file.

## A two-command Amiga report

To list the values from the Alpha rows of a simple comma-separated log,
put ALUDE and the [two pinned utilities](#external-files) in the current
directory on a writable disposable drive. Set both `MinRAM` and `MaxRAM`
to 72 in `S:ALUDE.cfg`. Prepare `DH0:0.in` as these three ASCII lines,
each ending with CRLF, including the last one.

```text
Alpha,12
Beta,34
Alpha,56
```

Run the commands from the Amiga CLI. Use fresh output names. Check the
return code after the first command before continuing manually.

```text
ALUDE <DH0:0.in >DH0:m0.out XGREP.COM "Alpha"
ALUDE <DH0:m0.out >DH0:m1.out FAM.COM /C, "\F1"
```

XGREP keeps the two lines containing Alpha. FAM reads the file XGREP just
wrote and selects field 1, counting from zero. The intermediate file
`m0.out` contains `Alpha,12\r\nAlpha,56\r\n` (20 bytes). The report
`m1.out` contains `12\r\n56\r\n` (8 bytes). Both commands returned 0.
The user supplies the input once. The Amiga shell opens the files so the
guest needs no access to host paths. The intermediate file remains on disk
until the user removes it. This example uses plain fields and a simple
search pattern. Quoted CSV, embedded commas and whole-field matching
remain outside the comparison.

### Evidence for the report

Two fresh FreeDOS boots established the reference. The exact output of
the first became stdin for the second. Echo and command-tail checks passed.
FreeCOM left two spaces at the end of each tail after batch redirection.
The primary comparisons retained those spaces inside the last argument.

| Platform | Guest KiB | How the second program received its input | Bytes and return codes |
|---|---:|---|---|
| Linux host | 128 | First output file redirected as stdin | 20 and 8, both 0 |
| 68000 vamos, 2 MiB | 72 | Original Hunk with a file handle to the captured first output bytes | 20 and 8, both 0 |
| FS-UAE stock A500, Kickstart 1.3 | 72 | Amiga CLI redirected the first output file directly | 20 and 8, both 0 |

Host and vamos captured empty stderr. The vamos harness checked status in
process and retained the raw streams. The temporary vamos launcher used
SelectInput and RunCommand under the replacement OS. The Kickstart path
uses the production executable and shell redirection. It ran on an
emulated 68000 with 512 KiB Chip RAM, no other RAM and JIT off.
Each emulated profile run used a separate control boot for both command
tails and input echoes, then a fresh report boot with immediate CLI return
bytes and a final PSP marker. There was no separate ROM stderr capture.
Both the DOS-padded tails and the ordinary commands above passed on the
stock emulator. The ordinary spelling was compared with the same captured
reference bytes. Neither a physical A500 nor a timing comparison was tested.

### Empty reports and a missing final newline

Check XGREP's return code **before** starting FAM. When no rows match,
XGREP returns 1 and creates an empty file. FAM can read that empty file
successfully, so checking only the last command loses the search result.
Stop after the first step on a search error. Decide whether a miss should
produce an empty report or be flagged to the caller.

| Raw log input | XGREP output | Search exit | FAM output | Field exit |
|---|---|---:|---|---:|
| `Gamma,78\r\n` | empty | 1 | empty | 0 |
| `Beta,34\r\nAlpha,56` | `Alpha,56\r\n` | 0 | `56\r\n` | 0 |

XGREP adds the missing line terminator on the selected row. Both tests
passed the actual first output to the second program, including a real
zero-byte file. The checks deliberately ran the second command on a miss
to record its behaviour. Output files started absent, so existing output
replacement and stale reports remain untested.

Both rows matched independent FreeDOS bytes and immediate return codes on
the host at 128 KiB, 68000 vamos at 72 KiB and the same stock Kickstart 1.3
emulator at 72 KiB. The host used ordinary arguments. The emulators used the
two trailing spaces seen under FreeCOM. Initial vamos probes expected the
shorter tails while the launcher still supplied the spaces. Both probes
stopped before either utility ran. The archived probe paths changed when
the work directories moved. Their hashes were checked at the new locations.
After correcting the expected tails,
argument and echo checks passed for every stage. Separate stock control
boots checked the tails and seekable inputs, including the empty file.
All four ROM return bytes were saved immediately after the respective
command. These two workflow checks are separate from the frozen ten cases.

## First run of a fifth utility

The next program came from a separate [TAIL package](engines.md#standalone-tail).
We selected it for a practical job, reading the last lines of a redirected
log without giving DOS a host pathname. This separate sample tests how
the four earlier CPU changes carry over. It leaves the original denominator
and the ten-case comparison intact.

The unmodified 55,536-byte MZ has a 3,824-byte header and a 51,712-byte
load image. All 948 relocation words fit inside the image. Entry is at
0000:0737h relative to the load segment. The PSP, image and minimum extra
space require 83,488 bytes before paragraph alignment. The 128 KiB profile
fits, while the 72 KiB setting from the COM report is too small. This
loader calculation gives no whole-program minimum. A direct-path scan
identified no clear later integer requirement, but indirect transfers and
the optional coprocessor check leave CPU requirements open.

On `5afeae3`, the unchanged host build matched **0 of 2** TAIL cases.
The frozen executable SHA-256 was
`36c18251e5d9bec37add51a786ad66e8dd88ec4953435d5a3f829b0db8995ae0`.
Both native invocations had empty stdout, code 10 and a diagnostic for
unsupported opcode 2Eh at IP 004Ch. The offset alone cannot identify a
segmented instruction.

| Arguments | stdin bytes | FreeDOS output bytes | DOS status |
|---|---|---|---:|
| `-2` | `10 OK\r\n11 WARN\r\n12 END\r\n` | `11 WARN\r\n12 END\r\n` | 0 |
| `-1` | `A,12\r\nB,34\r\n` | `B,34\r\n` | 0 |

Each fresh Bochs boot recorded the exact echo with status 7, the command
tail with status 9, both batch markers and the immediate utility status.
Both command tails contained five bytes, a space, the two-character
switch and two spaces left by redirection. The independent host PSP and
stdin probes confirmed those bytes and the seekable input before each
isolated launch. Programs and temporary drives remain outside the tree.

A separate diagnostic build repeated only the two-line request and stopped
at 0958:004Ch. Checked instruction fetch identified CS-prefixed LODSB.
SI was 01EEh with DF clear. The byte at CS:SI was zero, as was the DS byte,
so a regression probe needs deliberately different segments and byte values.
The diagnostic does not count as another first run.

### Where the startup tests stopped

The two DOS results above remain the acceptance criteria. The host used the
same protected 128 KiB setup, command tails and input files on each build.
Each row below represents one run of each input. Both controls passed for
each launch. Both inputs gave status 10 and zero output bytes at each step.

| Host revision | First reported stop on both inputs | Checked on a separate two-line trace |
|---|---|---|
| `5afeae3` | IP 004Ch, opcode 2Eh | `0958:004C` LODSB through CS |
| `1fc2eb2` | IP 04FAh, opcode 36h | `0958:04FA` LES DI through SS at BX+8 |
| `ecb9e52` | IP 04FEh, opcode 36h | `0958:04FE` LDS SI through SS at BX+4 |
| `41f6ba8` | IP 3C4Dh, opcode E6h | `0958:3C4D` OUT F0h,AL with AL zero |

The three checked CPU extensions work with ordinary segment overrides
and synthetic fixtures. At the fourth stop ALUDE rejected a direct port
write. The trace identified the instruction before execution at image offset B0CDh. The bytes
following it decode as a floating-point initialisation and control-word
probe. That sequence is static evidence only.

### What a DOS environment changed

The pinned startup code scans the environment via PSP:002Ch for a variable
named `87` and compares its first value byte with Y after case folding. To test the software path, a
private loader experiment used `87=N`, a double NUL, the following-string
count and the same synthetic EXE path. This took two paragraphs below the
PSP. The PSP, image address and program block end stayed fixed. The
[production environment](../decisions/0011-dos-environment.md) retains
its empty variable list. No host variables were inherited.

The first preflight stopped on extra diagnostic text from the temporary
loader during the PSP control. It launched no TAIL program. Removing the
startup log allowed the same command-tail and echo probes to pass. One
isolated two-line trial of the unmodified utility then returned status 10
with empty stdout and unsupported INT 37h at IP 3CC1h. There was no live CS
capture at that interrupt. Assuming the same CS as the earlier trace, image offset B141h
decodes as a Borland floating-point software interrupt. The experiment
covered only the two-line case.
DOS vector storage in ALUDE preserves set/get pairs and does not dispatch
guest handlers. Neither interrupt success nor arithmetic was simulated.

**TAIL remains at 0 of 2.** A guest variable alone did not complete even
the two-line example. Port access, coprocessor execution and guest vector
dispatch remain outside this comparison. Neither diagnostic counts as a
new utility or a passing case. No Amiga result is claimed for TAIL.

## Tab and letter conversion

The [TRCH executable](engines.md#trch) measures a second program outside
the original four. It replaces a single byte in redirected text. The
8,396-byte MZ has a 512-byte header, a 7,884-byte load image and one
relocation. Its reference plan fixed both cases before any ALUDE trial.
The FreeDOS controls captured each command tail, including the two final
spaces from redirection. ALUDE’s PSP and stdin controls replayed those
tails and the exact stdin on host revision `2710685` with 128 KiB.

| Switches | Input | Expected stdout | FreeDOS status | First host status |
|---|---|---|---:|---:|
| `\t ,` | `name\tcount\r\nAlpha\t12\r\nBeta\t34\r\n` | `name,count\r\nAlpha,12\r\nBeta,34\r\n` | 0 | 10 |
| `w W` | `warn 10\r\ninfo 20\r\nwarn 30\r\n` | `Warn 10\r\ninfo 20\r\nWarn 30\r\n` | 0 | 10 |

**0 of 2 matched on first use.** Both files were byte-exact, but the
CLI diagnosed an unsupported opcode at IP 0180h, value 26h, on stderr.
A script that checked only the resulting file would miss both failures.
The 31-byte tab conversion and 27-byte log edit are independent of the
ten earlier cases. Each used a fresh FreeDOS boot with an input echo, tail
probe, completion marker and immediate exit status. Two host preflights
stopped before executing either a probe or a utility because the runner
expected its manifest under a different filename. A fresh private
directory with separate archive and runner pins resolved that mismatch
without changing the cases, program, host executable or containment rules.

### Why the exit code changed

On the tab case a separate checked host trace stopped at 0210:0180h
after all 31 bytes had been written. The full instruction was `26 02 04`,
which adds the byte at ES:SI to AL. AL, SI and the addressed byte were zero.
ES, DS and SS had the same value in this run. The [original assembly
probe](../../tests/fixtures/test-es-add-byte.asm) puts different bytes at
the same offset in each segment so choosing the wrong segment fails the test.

At `a18b514`, [ES byte addition](../architecture/runtime.md#es-byte-addition)
brought the host result to **2 of 2**. Output stayed byte-identical and
both runs returned 0 with empty stderr. The original ten distinct cases
still matched in a separate 128 KiB host replay. The original TRCH score
remains 0 of 2. TAIL remains 0 of 2.

### Convert a tab-separated table on an A500

Place the external TRCH.EXE and ALUDE on a disposable drive. Use the two
inputs from the table as `0.in` and `1.in` respectively, with literal tab
bytes in the first file and DOS CRLF in both. Set MinRAM and MaxRAM to
72 in `S:ALUDE.cfg`. These are the exact commands run from the drive root.

```text
ALUDE <DH0:0.in >DH0:m0.out TRCH.EXE \t ",  "
ALUDE <DH0:1.in >DH0:m1.out TRCH.EXE w "W  "
```

Type a literal backslash and t for the first argument. The two spaces
inside each closing quote reproduce the DOS reference tail. The first
output is a comma-separated table. The second changes both occurrences
of lowercase w to uppercase W and leaves the info row intact. Use this
for simple byte replacement. It does not quote existing commas or apply
CSV escaping.

| Target at `a18b514` | Guest RAM | Table bytes / status | Log bytes / status |
|---|---:|---:|---:|
| POSIX host | 128 KiB | 31 / 0 | 27 / 0 |
| 68000 vamos, 2 MiB | 72 KiB | 31 / 0 | 27 / 0 |
| FS-UAE 68000, Kickstart 1.3, 512 KiB Chip only | 72 KiB | 31 / 0 | 27 / 0 |

All six raw outputs matched the DOS captures, including every CRLF.
The host and vamos had empty stderr. The private vamos launcher opened a
real AmigaDOS file for stdin and ran the production executable. The ROM
trial used Amiga CLI redirection. A checksum manifest with one separator
space stopped a preflight before emulator startup. Reformatting it with
two spaces retained every digest and path. A control boot checked both PSP
tails and both redirected inputs, then a fresh utility boot captured each
return code immediately and finished with an empty-tail PSP marker.
The ROM run had no separate stderr capture. The Hunk SHA-256 was
`0e0d30bb6f2765f2a717cee12455a7176a7ca608d62560a838ae89b046cbe75e`.
The host synthetic tests and the 68000 vamos CLI suite exercised the
instruction separately. Physical A500 performance remains unmeasured.

## Extract warning values from a tab-separated log

Start with a three-row text file and finish with the numbers from its two
warning rows. This test used ALUDE at `bb90953` with the same executable
bytes as the [byte addition comparison](#why-the-exit-code-changed).
There were no changes to the interpreter, loader or DOS services for this
workflow. The programs run separately, with a regular file between stages.

### Amiga CLI steps

Put ALUDE, [TRCH.EXE](engines.md#trch), [XGREP.COM and FAM.COM](engines.md#everyday-text-filters)
in the current directory on a private writable drive. Use a copy of the
log. Set both `MinRAM` and `MaxRAM` to 72 in `S:ALUDE.cfg`. The emulated
drive here was DH0. Use fresh names for all three output files.

Make `DH0:0.in` with **one tab** between each label and value. Each row
ends with CRLF, including the last row. The input is 27 bytes.

```text
Warn	12
info	34
Warn	56
```

Run each command in order. The backslashes are literal characters. Check
the return code at each step before running the next command.

```text
ALUDE <DH0:0.in >DH0:m0.out TRCH.EXE \t ","
ALUDE <DH0:m0.out >DH0:m1.out XGREP.COM "Warn"
ALUDE <DH0:m1.out >DH0:m2.out FAM.COM /C, "\F1"
```

| File | What to check | Bytes | Return |
|---|---|---:|---:|
| `m0.out` | `Warn,12\r\ninfo,34\r\nWarn,56\r\n` | 27 | 0 |
| `m1.out` | `Warn,12\r\nWarn,56\r\n` | 18 | 0 |
| `m2.out` | `12\r\n56\r\n` | 8 | 0 |

Read the final report in `m2.out`. XGREP searches for the substring
`Warn` anywhere on a line. FAM numbers fields from zero. Use simple
records without commas in the original fields. A search miss can return
1 even if the next step succeeds on an empty input. See the
[empty report controls](#empty-reports-and-a-missing-final-newline).
The two intermediate files may be removed after checking the result.

### Independent comparison

The 27-byte input and eight-byte target were fixed in advance. Each FreeDOS
stage booted from its own disposable disk in Bochs. The harness carried the
actual previous result into the next disk. All three input echoes returned
7, the tail controls returned 9, and both batch markers and each immediate
utility status were present. Commands included the two trailing spaces that
FreeCOM retained after redirection.

Every output and return code in the table matched on each of these paths.

| Target | Guest RAM | Handoff |
|---|---:|---|
| POSIX host | 128 KiB | Each subsequent process opened the preceding output as stdin. |
| 68000 vamos with 2 MiB | 72 KiB | The private launcher supplied the preceding output bytes in a new AmigaDOS input file. |
| Stock FS-UAE A500, Kickstart 1.3, 512 KiB Chip RAM only | 72 KiB | The CLI opened each preceding file directly, with only the raw log supplied on the utility boot. |

The host and vamos checked argument tails and stdin first and captured
empty stderr. Both used the padded reference tails. The production Hunk
matched the hash in the [conversion comparison](#convert-a-tab-separated-table-on-an-a500).
Stock emulation verified both DOS padding and the ordinary commands above.
Each spelling used a fresh control boot checking all three tails and input
echoes, followed by a utility boot with an immediate return-code capture
after each command and an end marker. The ROM checks did not capture stderr
separately. No timings or physical-machine results are inferred.

## Filter a large log before converting it

If you only need a few rows, try selecting them first. On this 456-line
example, the converter processed **9 bytes instead of 4,104** and the final
report was identical. This works because the pattern `Warn` has no tab or
comma, and the conversion leaves the line boundaries and the search result
intact for these records. Keep the original order if matching depends on
the converted separator.

The [same three tools](#extract-warning-values-from-a-tab-separated-log)
and 72 KiB Amiga settings apply. Start with 455 copies of
`info\t00\r\n` and append `Warn\t99\r\n` once. Use real tab and CRLF bytes.
For example, prepare the file on a host with Python 3 and transfer it in
binary mode to a private Amiga drive.

```python
from pathlib import Path

log = b"info\t00\r\n" * 455 + b"Warn\t99\r\n"
assert len(log) == 4104 and log[4095:4099] == b"Warn"
Path("0.in").write_bytes(log)
```

### Amiga commands for a sparse log

With fresh files on the current drive, run the following commands in
order. Check each status immediately. In particular, XGREP returning 1
means it found no rows. The two spaces inside each closing quote reproduce
the captured DOS tails. These are the tested commands for this input.

```text
ALUDE <DH0:0.in >DH0:m0.out XGREP.COM "Warn  "
ALUDE <DH0:m0.out >DH0:m1.out TRCH.EXE \t ",  "
ALUDE <DH0:m1.out >DH0:m2.out FAM.COM /C, "\F1  "
```

The first result is `Warn\t99\r\n`, the second is `Warn,99\r\n`, and
`m2.out` contains `99\r\n`. The W is byte 4,096 counting from one,
and the other three letters follow it. This tests a pattern spanning a
file offset. The utility's internal read sizes were not traced.

### Check the arguments before processing the log

For the 72 KiB sparse example, you can check how the Amiga CLI passes
the arguments using only ALUDE and the [PSP probe](../../tests/fixtures/psp.asm)
built by `make test`. Put `test-psp.com` beside ALUDE on your private drive.
Use fresh filenames. These commands follow the selection-first order.
Check each return code immediately. Each should be zero.

```text
ALUDE >DH0:p0.out test-psp.com "Warn  "
ALUDE >DH0:p1.out test-psp.com \t ",  "
ALUDE >DH0:p2.out test-psp.com /C, "\F1  "
```

After a binary transfer, check the three files in their own directory with
Python 3. For the conversion-first order, exchange the first two expected
tails. When capturing that order, also exchange the arguments after
`test-psp.com` in the first two commands, keeping the output names fixed.
The backslashes in these byte strings are literal.

```python
from pathlib import Path

tails = [rb" Warn  ", rb" \t ,  ", rb" /C, \F1  "]
for index, tail in enumerate(tails):
    path = Path(f"p{index}.out")
    expected = bytes([len(tail)]) + tail + bytes.fromhex("0d 31 00 12")
    if path.read_bytes() != expected:
        raise SystemExit(f"Check the arguments and memory setting for {path}")
print("All three command tails match")
```

The first byte counts the tail including its leading space. The two final
spaces belong to that count. The CR and the probe's entry byte 31h follow
it. The last two bytes encode 1200h, the exclusive end segment for 72 KiB.
A different memory setting changes those bytes even with identical quoting.

### Check the report after transfer

Copy `0.in`, `m0.out`, `m1.out` and `m2.out` back together in binary mode.
Keep each run in a separate directory. From that directory, run this
read-only Python 3 check for the 456-row example. Set `select_first` to
`False` if you converted the table before searching. Check the three
command statuses on the Amiga as well. The files alone cannot prove them.

```python
from pathlib import Path

select_first = True
log = b"info\t00\r\n" * 455 + b"Warn\t99\r\n"
first = b"Warn\t99\r\n" if select_first else log.replace(b"\t", b",")
for name, expected in [
    ("0.in", log),
    ("m0.out", first),
    ("m1.out", b"Warn,99\r\n"),
    ("m2.out", b"99\r\n"),
]:
    if Path(name).read_bytes() != expected:
        raise SystemExit(f"First mismatch in {name}")
print("All four files match")
```

If the first mismatch is `0.in`, check the tabs and CRLF endings before
repeating any command. If it is `m0.out`, verify the command order. A tab
and a comma each occupy one byte, so the file sizes can be correct even
when the selected row still has the wrong delimiter.

### Comparison with the original order

| Order | First output | Second output | Final output | Stock emulator elapsed |
|---|---:|---:|---:|---:|
| TRCH, XGREP, FAM | 4,104 bytes | 9 bytes | 4 bytes | 173.8 s |
| XGREP, TRCH, FAM | 9 bytes | 9 bytes | 4 bytes | 35.1 s |

Each order had its own FreeDOS reference with three disposable Bochs disks.
The input digest was `d64091d39888b990e9fecd9e25d957e0a822d989c3be886ae39ff053f66e99cb`.
All six DOS runs returned 0. Each stage echoed the actual previous file
or the original input with control code 7, reported its tail with code 9
and produced both startup and completion markers. The first TRCH run saved
the correct result and status before its expected-file check used the
wrong variable. A separate byte comparison verified that capture. The two
remaining steps used the command name for this lookup. Each DOS stage
ran once per order.

On revision `ee00b34` all intermediate bytes and statuses matched on
the 128 KiB host, the 72 KiB guest under 68000 vamos and the 72 KiB guest
under stock Kickstart 1.3 emulation. The host and vamos had empty stderr.
The original host harness rejected inputs of 4,096 bytes or more. The
private test driver raised this input check to 4,104 bytes. Its output
limit, isolation, controls and executable stayed the same. A local setup
error in the selection-first trial stopped before execution. The corrected
private harness verified the reference hashes again before launching.

The emulated A500 used the same 68000 Hunk and settings as the small report.
A separate control boot verified the argument and input probes for each
sequence. On report boots only the source log was supplied as data. Each
command read the preceding output directly and each return byte was zero.
The first conversion-first run hit the harness deadline at 100 seconds
with a correct 2,304-byte prefix, no return marker and no downstream run.
A fresh control and report pair with a 480-second wall limit completed.
Both completed orders used that limit and the standard guest budget.

The elapsed times cover **one report boot per order**, including startup,
file I/O, status capture and the final marker. They exclude the separate
control boots. These measurements apply to this input and emulator session.
A physical Amiga and other data distributions could give different results.

## Edit a log and remove a stale row

We set aside [CSed](engines.md#csed) to check an unfamiliar utility on
an unchanged build. The first run at `61214ec` matched **1 of 2** on the host.
These results are separate from the original four, TAIL and TRCH.
Both commands use redirected standard input and output with no filename
argument. The tests exercised the external program’s own editing language.

| Command tail without padding | Input | FreeDOS output | DOS exit | First host result |
|---|---|---|---:|---|
| `s/Warn/ALERT/g` | `Warn 12\r\ninfo 34\r\nWarn 56\r\n` | `ALERT 12\r\ninfo 34\r\nALERT 56\r\n` | 0 | Empty, exit 10 |
| `2d` | `item,qty\r\nold,0\r\nbolt,12\r\nnut,56\r\n` | `item,qty\r\nbolt,12\r\nnut,56\r\n` | 0 | Exact, exit 0 |

Each of the two independent FreeDOS captures used a separate disposable
Bochs disk. The input echo and command-tail control returned 7 and 9,
respectively. Both batch markers and the utility status were captured.
The POSIX CLI had the same SHA-256 as the build used for the first
three-command report.
At 128 KiB it echoed both command tails with the two trailing spaces
and both inputs before running each program once. The first harness
preflight expected a differently named reference log and stopped before
either control. A fresh private runner corrected that lookup and kept the
same checked launches, utility hash, cases and expected results.

The 26,870-byte MZ has a 512-byte header and two relocations. Its load
image is 26,358 bytes and entry is 0000:0000 relative to the load segment.
The static scan left indirect paths unresolved. The table edit returned
27 bytes with clean stderr. The substitution stopped at IP 0A70h on the
CS prefix. A separate isolated trace of that case found `2E 3B 07` at
0210:0A70h, a word comparison of AX against memory at CS:BX.
The trace is excluded from the first-run count.

### Replaying both edits

After [the checked CS word comparison](../architecture/runtime.md#cs-word-comparison)
at `d7d7419`, both tests matched the captured FreeDOS bytes and exit codes
on all three targets. The original first-run score stays at **1 of 2**.

| Target | Guest RAM | Log bytes / status | Table bytes / status |
|---|---:|---:|---:|
| Host | 128 KiB | 29 / 0 | 27 / 0 |
| 68000 vamos with 2 MiB | 72 KiB | 29 / 0 | 27 / 0 |
| FS-UAE 68000, Kickstart 1.3, 512 KiB Chip only | 72 KiB | 29 / 0 | 27 / 0 |

Place ALUDE and the separately acquired CSed executable in the current
directory on a private writable drive. Use the log and table inputs above
as `0.in` and `1.in`, including CRLF on each line. Set `MinRAM=72` and
`MaxRAM=72` in `S:ALUDE.cfg`. Start with fresh output names.
```text
ALUDE <DH0:0.in >DH0:m0.out CSED.EXE "s/Warn/ALERT/g"
ALUDE <DH0:1.in >DH0:m1.out CSED.EXE "2d"

The first command replaces the two warning labels, preserving the middle
line. The second removes the stale row while keeping the heading. These
tests exercised redirected streams with one expression and no filename.

The host and vamos captured empty stderr. The private vamos launcher
provided an AmigaDOS input handle to the production Hunk. A fresh stock
control boot verified both command tails and input echoes. A second
boot captured both raw outputs with immediate binary CLI return bytes
and a final PSP marker. Both emulators used the same Hunk, SHA-256
`7078e9b655d5c45c96c595a5637727d1b83de8b65c1abed073c9053d22361c24`.
The ROM run had no separate stderr capture. Physical hardware remains
untested.

The primary comparison kept the two trailing spaces seen by the DOS probe
inside the closing quotes. The ordinary commands shown above also passed
on the host and in a separate pair of stock emulator boots. The startup
probe checked the shorter tails before the utility boot.

## Count records and drop blank rows

We fixed both cases before testing BWK awk on ALUDE. See the
[archive and licence](engines.md#bwk-awk-for-dos-20100523).
Each input line below ends in CRLF. The DOS command tails include a
leading space and two trailing spaces. Each independent FreeDOS boot
verified the input echo, argument tail and completion markers.

| Case | Argument | Redirected input in order | FreeDOS stdout | Exit |
|---|---|---|---|---|
| COUNT | `END{print(NR)}` | `boot ok`, `Warn 12`, `saved 56` | `3\r\n` | 0 |
| BLANK | `NF` | `item,qty`, empty, `bolt,12`, space then tab, `nut,56` | `item,qty\r\nbolt,12\r\nnut,56\r\n` | 0 |

**First host comparison at 9efbacd, 0 of 2.** With 256 KiB guest RAM
both isolated launches returned 10 with empty stdout and
`ALUDE: invalid COM size (IP=0000, value=00)` before execution.
Both PSP and echo probes passed. The 89,679-byte staging limit applied
even with room in the allocation. This score measures loader acceptance.
The executable's floating-point and indirect paths remain unverified.

The 155,498-byte MZ file has a 5,232-byte header and 150,266-byte
image. Its 1,300 distinct relocations start at file offset 32 and the
last target by address covers image bytes 150264–150265. Entry is at
image offset 60908 and initial stack top at 154176. Including PSP and
paragraph rounding, the header requests at least 154,448 bytes.
Runtime allocations can raise the requirement.

### AWK startup after larger MZ staging

The same two frozen cases ran once each per build on the isolated
256 KiB host. Both controls passed for each case. Both builds returned
10 with empty stdout in both cases, leaving the comparison at 0 of 2.

| Revision | First stop | What the separate COUNT trace established |
|---|---|---|
| `549c9f0` | `0FEF:11FA` | A DS prefix precedes a relative near CALL. Its return IP is 11FEh and its target is 374Eh in the same code segment. |
| `eff483a` | `0FEF:4910` | WAIT precedes coprocessor initialisation. The following code checks a saved control word before deciding whether to exercise floating-point arithmetic. |

Only COUNT received an additional diagnostic run at each revision.
The matching BLANK stop reports IP and opcode only. The trace proves
arrival at the probe. Whether these workloads require floating-point
arithmetic after detection remains open.

### Software interrupt after detection

At `83dceb8`, COUNT and BLANK each passed the PSP and input controls,
then stopped on unsupported INT 37h at IP 73A5h. Each isolated 256 KiB
host run produced zero stdout bytes and status 10. FreeDOS returned 0
with 3 bytes for COUNT and 27 for BLANK. **The score stays 0 of 2.**

One separate COUNT trace located the interrupt at 0FEF:73A5h, file
offset 165F5h, with AX=1. The encoding is consistent with a software
floating-point initialisation request followed by a control-word load.
See the [DOS emulator encoding explanation](https://www.os2museum.com/wp/learn-something-old-every-day-part-xx-8087-emulation-on-8086-systems/).
The run stopped before either operation completed. [TAIL](#what-a-dos-environment-changed) also
reported interrupt 37h, but its diagnostic captured less context.

A second isolated COUNT diagnostic at the same revision inspected vector
ownership. INT 21h/AH=35h first returned the defaults for 34h through 3Dh.
AH=25h then installed 0FEF:4A5Ah for 34h through 3Bh, 0FEF:4A97h for 3Ch
and 0FEF:135Dh for 3Dh. At the stop a lookup on a copy of the CPU resolved
37h to the mapped guest entry 0FEF:4A5Ah. ALUDE had recorded the handler
but never entered it. The next experiment needs a checked interrupt frame
and a way to return to the caller. An unconditional successful interrupt
would leave the guest's inline operands in the instruction stream.

### Entering the guest handler

At `b89486d`, both host cases passed their launch and input controls and
advanced beyond the INT 37h stop. Both stopped with unsupported prefix
`3E` at IP 5708h, empty stdout and status 10. The result remains 0 of 2.

A separate COUNT trace confirmed entry at 0FEF:4A5Ah with SP=90E0h.
Before an IRET, the handler reached `MOV DS:[BP+68h],DX` at 0FEF:5708h.
The mapped word at 1EA3:7E5Eh held zero and DX held 4BB1h. DS and SS
were equal, so this run alone cannot distinguish correct override handling
from a store through the default stack segment. The
[synthetic store probe](../../tests/fixtures/test-ds-store-word.asm)
uses distinct segments and checks the adjacent bytes.

### A call inside the software handler

At `5ea569c`, COUNT and BLANK cleared the DS store and stopped at IP
4B04h on the CS override. Each 256 KiB host run passed the PSP and
echo probes, returned 10 and produced empty stdout. Both cases still
differed from FreeDOS.

A separate COUNT diagnostic reached 0FEF:4A5Ah on INT 37h. Before IRET
the guest issued a near call through CS:[BX+4C7Ch]. With BX=000Ch,
CS:4C88h contained 4CD4h. The next IP was 4B09h. The
[synthetic near call](../../tests/fixtures/test-cs-call-word.asm)
uses independent DS and SS decoys to check the segment selection.

### Returning from the near call

At `0f85a5c`, each frozen host case passed the 256 KiB launch and stdin
controls. Both stopped at IP 4B1Ch on prefix 2Eh with empty stdout and
status 10. Neither matched the DOS reference.

An additional COUNT trace observed a near RET from 0FEF:4CDAh to
0FEF:4B09h, restoring SP to 90CAh. Still inside the first INT 37h handler,
the program reached a word push through CS:[BX+4D9Bh]. The source word
was 51E3h at odd offset 4DEDh. The stop preceded the write to SS:90CAh.
The [CS push fixture](../../tests/fixtures/test-cs-push-word.asm) checks
both the word and the stack balance.

### First interrupt return

At `5316941`, COUNT and BLANK both stopped on prefix 26h at IP 3C91h,
with exit 10 and empty stdout. Both host PSP and input probes passed.
These cases still scored 0 of 2.

A separate COUNT diagnostic confirmed the word 51E3h at SS:90CAh after
the push. The first INT 37h handler executed IRET at 0FEF:4BB0h and
resumed at 0FEF:73ADh. Later the CPU stopped before storing AX through
ES at offset 85E2h. The destination was mapped. This observation establishes
a return to guest code. It leaves the numerical result unverified.

### Comparing the first byte

At `fb84bd8`, COUNT and BLANK both passed the host argument and stdin
probes and stopped at IP 0668h on bare CMPSB. Each returned 10 with
empty stdout. The comparison remained 0 of 2 at 256 KiB.

A separate COUNT trace at 0FEF:0668h found 43h at both DS:0446h and
ES:1F0Ch with DF clear. A single equal comparison should advance both
indices and leave CX at 1F0Ch. The following JNE should fall through.
The [standalone comparison probe](../../tests/fixtures/test-cmpsb.asm)
also checks CX=0 and compares unequal bytes in reverse.

### From CMPSB to a stack-segment comparison

At `f0be885`, both isolated 256 KiB host rows passed their startup and
input controls. Both stopped at IP 24DEh with unsupported prefix 36h,
status 10 and no stdout, leaving the comparison at 0 of 2.

A separate COUNT run confirmed that CMPSB advanced SI to 0447h and DI
to 1F0Dh, preserved CX=1F0Ch and set ZF. JNE fell through to 066Bh.
At 0210:24DEh the next unsupported operation compared the word at
SS:7478h with an immediate zero. The word was zero and SS equalled DS.
The [SS comparison fixture](../../tests/fixtures/test-ss-imm-cmp.asm)
separates the segments and includes negative immediate values.

### Direct stack-segment load

At `58eb710`, the 256 KiB host PSP and echo checks passed on COUNT and
BLANK. Both exited 10 with empty stdout and unsupported prefix 36h at
IP 2545h. The reference score remained 0 of 2.

One separate COUNT diagnostic saw the zero comparison set ZF and JNE
fall through from 24E4h to 24E6h. At 0210:2545h the guest requested a
direct word load into AX from SS:7778h. This form has no ModR/M byte.
The trace did not sample the word. The [direct load fixture](../../tests/fixtures/test-ss-direct-ax.asm)
supplies its own words at distinct segment addresses.

### Register comparison with a redundant override

At `3790f2a`, COUNT and BLANK stopped at IP 2DE5h on prefix 26h. Both
isolated 256 KiB host runs passed PSP and echo controls, emitted nothing
on stdout and exited 10. Both differed from FreeDOS.

One separate COUNT trace confirmed AX changed from 1EA3h to 2000h on the
SS load, with FLAGS unchanged at 0282h. At 0FEF:2DE5h the guest compared
DX=2002h with AX=2000h. Both operands are registers. ES therefore selects
no data address. The [register comparison probe](../../tests/fixtures/test-es-reg-cmp.asm)
checks JAE with an unmapped ES, reversed operands and equal operands.

### Comparing DX with a stack-segment word

At `9212813`, COUNT and BLANK passed the PSP and stdin probes in separate
256 KiB host runs. Both stopped with unsupported prefix 36h at IP D2C3h
and returned 10 with empty stdout. The score remained 0 of 2.

A separate COUNT trace confirmed that the earlier register comparison
cleared CF and JAE took the branch to 2DEDh. At 0FEF:D2C3h, DX was zero
and SS:8FB0h held 000Ah. Comparing DX minus that word should set carry.
The [SS word source fixture](../../tests/fixtures/test-ss-cmp-source.asm)
uses different values in DS, SS and ES so a wrong segment changes the
branch result.

### Dividing by a stack-segment word

At `91c42a1`, COUNT and BLANK both reached D2CFh and stopped on prefix
36h. Both 256 KiB host comparisons passed the PSP and echo checks but
returned 10 with no output, so the score stayed 0 of 2.

A separate COUNT trace showed FLAGS changing from 0246h to 0297h and JB
taking the branch from D2C6h to D2CFh. The next instruction there was
unsigned word DIV through SS:[BX]. DX:AX held 1 and SS:8FB0h held 10.
The expected quotient and remainder are 0 and 1. The
[division fixture](../../tests/fixtures/test-ss-div-word.asm) also checks
the maximum representable quotient and distinct segment values.

### Saving the code segment

At `ed6b356`, both frozen 256 KiB host cases passed PSP and input controls.
Both stopped with unsupported prefix 36h at IP 2550h, status 10 and empty
stdout. Neither matched the reference.

A separate COUNT run verified AX=0, DX=1 and unchanged FLAGS=0297h after
the unsigned division at D2CFh. At 0210:2550h the next blocker was PUSH CS
with an SS override. The two-byte instruction has no ModR/M byte. It should
save 0210h at SS:90ECh and resume at 2552h. The
[stack probe](../../tests/fixtures/test-ss-push-cs.asm) checks the pushed
value, carry and SP with an odd stack address.

### Reading a word before pushing it

At `8b8528f`, both isolated 256 KiB host rows passed PSP and input probes
and reached 2DFFh. The SS override there stopped both with status 10 and
empty stdout. The result stayed 0 of 2.

A separate COUNT trace checked the saved CS at SS:90ECh and the return IP
2556h at SS:90EAh after the near CALL to 2DF0h. At 0210:2DFFh the guest
requested a push from SS:83D2h. That word held 2EA3h, while both DS and ES
gave zero at the same offset. The
[SS word push probe](../../tests/fixtures/test-ss-push-word.asm) checks
the segment choice with distinct data and checks SP after popping the word.

### Back at the caller

At `8823b43` the two 256 KiB host runs passed the tail and stdin probes.
Both stopped at 2556h with prefix 36h, status 10 and empty stdout. Both
still differed from the independent FreeDOS results.

A separate COUNT trace observed the two pushes at 2DFFh and 2E04h. They
left 2EA3h at SS:90E0h and 0018h at SS:90DEh. Execution resumed at
0210:2556h, where the guest requested a store of 0001h to SS:7476h.
The mapped word held 0002h before the instruction. DS and ES both gave
zero at the same offset. The [immediate store fixture](../../tests/fixtures/test-ss-store-imm.asm)
checks the SS store and guards both other segments.

### Masking bits in a DS word

At `e3aeebd`, both 256 KiB host cases passed startup and stdin checks but
stopped at IP 504Eh with unsupported prefix 3Eh. Both returned 10 with
empty stdout. The comparison stayed at 0 of 2.

A separate COUNT trace confirmed SS:7476h changed from 0002h to 0001h
while FLAGS stayed 0282h. At 0FEF:504Eh the program tried to AND the word
at DS:[BP+2] with C7FFh. The word was zero. The following bytes decoded as
OR through the same address with BX=3800h. That OR was lookahead only.
Since DS and SS coincided, the [logic fixture](../../tests/fixtures/test-ds-logic.asm)
uses distinct segments and a nonzero input to distinguish the two steps.

### A register supplies the second mask

At `229b782`, the original two 256 KiB host cases passed their command
tail and stdin controls. Both stopped on prefix 3Eh at IP 505Dh with
empty stdout and status 10. The result stayed 0 of 2.

One separate COUNT trace verified the word at DS:7DF8h remained zero
after AND and became 3800h after OR. FLAGS went from 0202h to 0246h to
0206h. At 0FEF:505Dh, DS:[BP+4] held FFFFh and BX held 3FFFh. The expected
AND result is 3FFFh. The [register-mask probe](../../tests/fixtures/test-ds-and.asm)
also tests a second mask that clears every remaining bit.

### Shifting one byte in a guest handler

At `613147a`, both 256 KiB host comparisons passed the launch and input
checks but exited 10 with empty stdout and unsupported D0h at IP 4AD9h.
The score stayed 0 of 2. Initial diagnostic logging triggered the PSP
stderr check before AWK launched. A fresh diagnostic buffered that state
and reported it only at the failure, launching COUNT once.

The word at DS:7DFAh changed from FFFFh to 3FFFh and FLAGS stayed 0206h.
Guest INT 3Bh transferred to 0FEF:4A5Ah. At 0FEF:4AD9h the handler needed
a one-bit left shift of BL with BX=7E40h. The
[byte shift fixture](../../tests/fixtures/test-shl-one.asm) checks that
BX becomes 7E80h with sign and overflow set and carry clear. It also shifts
CL when CL holds 80h and checks AH independently of AL.

### Arithmetic right shift by one

At `3d0c636`, the two frozen 256 KiB host comparisons passed the launch
and input checks. COUNT and BLANK both stopped on D1h at IP 64BEh with
status 10 and empty stdout. Both still differed from FreeDOS.

A separate COUNT run showed BX changing from 7E40h to 7E80h with FLAGS
0A82h after SHL. JZ fell through and JNC branched to 4AE4h. At 0FEF:64BEh
the next unsupported instruction was SAR DI,1 with DI=8800h. Preserving
the high bit should give C400h. The
[arithmetic shift fixture](../../tests/fixtures/test-sar-one.asm)
also checks an odd negative value, SP and a zero result with carry.

### Comparing a full word immediate

At `5a8bb3c` both 256 KiB host cases passed the PSP and echo checks.
Both returned 10 with empty output and unsupported prefix 36h at IP C7D3h.
Neither matched FreeDOS.

A separate COUNT trace confirmed DI=C400h and FLAGS=0286h after SAR and a
taken JL to 64EFh. At 0210:C7D3h, SS:7B90h and the immediate both held
854Ah. Equality should take JBE to C7ECh. The
[word comparison probe](../../tests/fixtures/test-ss-cmp-iw.asm) uses
different words in DS and ES. It also distinguishes a full immediate
0080h from a sign-extended byte 80h.

### Testing bits in the stack segment

At `cd30731`, COUNT and BLANK passed the launch and input controls at
256 KiB on the host. Both returned 10 with empty stdout and an unsupported
36h prefix at B0ECh. The reference comparison stayed at 0 of 2.

A separate COUNT trace showed FLAGS=0246h after the comparison at C7D3h.
JBE reached C7ECh and the word remained 854Ah. At 0210:B0ECh, BX=0045h
plus 7275h selected offset 72BAh. SS held 58h there while DS and ES held
zero. Testing 58h with E0h should clear ZF and take JNE to B0FEh. The
[byte mask fixture](../../tests/fixtures/test-ss-test.asm) also verifies
that the source byte survives and a zero mask sets ZF and even parity.

### Two stops before input

At `58c2022`, both frozen host runs passed the 256 KiB tail and input
controls. Both returned 10 with empty output and unsupported prefix 36h,
but COUNT stopped at C8A6h and BLANK at B44Ah. Neither matched FreeDOS.

One isolated diagnostic per case observed a taken JNE to B0FEh. The SS
bytes 58h and 48h both gave 40h after masking with E0h. Neither execution
had read stdin or written stdout at the stop. The argument tails differed
before either input stream was consumed.

| Case | Instruction at the stop | Checked operand |
|---|---|---|
| COUNT | DEC word SS:[7B8Ch] | 8422h |
| BLANK | MOV AL,SS:[BX+7275h] | BX=0061h, SS:72D6h held 98h, ES held zero at that offset |

The [SS byte load probe](../../tests/fixtures/test-ss-byte-load.asm)
uses three distinct bytes and tests a destination that also supplies part
of the source address. COUNT provides an unchanged-stop control for this load.

### Unchanged COUNT control after the byte load

At `b0b6aa8`, both 256 KiB host runs passed the PSP and input checks.
COUNT still stopped on prefix 36h at C8A6h. BLANK moved from B44Ah to
C353h and reported unsupported opcode F7h. Both exited 10 with empty
stdout, so the comparison was still 0 of 2. The first byte F7h alone
does not identify the operation.

The earlier COUNT trace placed 8422h at SS:7B8Ch. The
[stack word decrement probe](../../tests/fixtures/test-ss-dec.asm) checks
that decrementing that value yields 8421h and preserves carry. It also
covers zero and the signed overflow boundary.

### The two paths meet at signed division

At `2ebeb7c`, COUNT advanced from C8A6h to the existing BLANK stop at
C353h. Each 256 KiB host run passed tail and stdin controls, exited 10
with empty stdout and reported F7h. The host comparison remained 0 of 2.

One isolated diagnostic per case, BLANK then COUNT, confirmed AX changed
from 0061h to 0098h at B44Ah with flags unchanged. In COUNT the decrement
at C8A6h changed SS:7B8Ch from 8422h to 8421h while retaining carry.
Both stopped at 0210:C353h before any stdin read or stdout write.
The instruction was IDIV BX with DX:AX=0000:002Ah and BX=0002h. The
[signed word division fixture](../../tests/fixtures/test-idiv.asm) expects
21 with remainder zero and checks both signs of the dividend and divisor.

### Negating a stack word

At `6200d45`, COUNT and BLANK both passed their 256 KiB host command-tail
and echo checks and reached IP CB49h. Each stopped on F7h with empty
stdout and exit 10. Neither matched FreeDOS.

A separate COUNT trace confirmed the first signed divide produced AX=0015h
and DX=0000h with FLAGS unchanged at 0202h. Before any stdin call or stdout
write, the program reached 0210:CB49h. Here F7h selected word NEG through
SS:[BP−0Eh]. SS:90DAh held FFE3h, so the expected result is 001Dh with
carry set. The [memory negation fixture](../../tests/fixtures/test-neg-memory.asm)
also covers zero, the signed minimum and distinct DS and ES values.

### Incrementing a word in COUNT

At `3d3d7ae`, the two 256 KiB host cases passed PSP and stdin controls.
COUNT stopped on 36h at BF3Eh. BLANK stopped on 3Eh at 4BC0h. Each
returned 10 with no stdout. The score remained 0 of 2.

A separate run of each case saw the stack word change from FFE3h to
001Dh at CB49h with FLAGS=0217h. Neither reached stdin or wrote stdout.
COUNT then needed INC word through SS:7A12h with an initial value of
zero. The [word increment probe](../../tests/fixtures/test-ss-inc.asm)
also checks signed overflow, wrap to zero and preserved carry.
BLANK needed MOV DX through DS:[BP+2]. The source held 3800h. In that run
DS and SS were equal, so a distinct-segment control is needed to verify
that override independently.

### COUNT reaches the BLANK control

At `7e3a0b2`, COUNT advanced beyond the SS increment at BF3Eh. BLANK
retained its earlier stop at 4BC0h. Both 256 KiB host cases passed PSP
and echo checks and returned 10 with empty stdout and unsupported DS
prefix 3Eh at that offset. The score remained 0 of 2.

The BLANK trace from `3d3d7ae` had shown a load into DX using BP=7DF6h
and a displacement of two. The explicit DS override matters because BP
normally selects SS. The [word load probe](../../tests/fixtures/test-ds-load-word.asm)
puts 3800h in DS, 1234h in SS and 5678h in ES at offset 7DF8h. It also
checks a load into BP that uses the original BP to calculate the address.

### Combining a register with a code-segment byte

At `707cc38`, both host cases passed the tail and stdin controls at
256 KiB. COUNT and BLANK stopped at 4BCAh with unsupported prefix 2Eh,
empty output and status 10. The score stayed at 0 of 2.

One separate BLANK trace saw DX change from 3FFFh to 3800h on the load
through DS at 4BC0h. FLAGS remained 0202h across that instruction. Before
reading stdin or writing stdout, the program reached 0FEF:4BCAh. BX=1
selected CS:49F5h, where the byte was 40h. DS, SS and ES each held zero
at that offset. OR into DH should produce DX=7800h. The
[byte OR fixture](../../tests/fixtures/test-cs-or-byte.asm) also uses BH
as a destination while BX supplies the address.

### An indirect jump after the first input read

At `c182de4`, both 256 KiB host cases passed the PSP and input checks.
Each stopped at 4F8Eh on prefix 3Eh and exited 10 with empty stdout.
Neither case matched the DOS reference.

A single separate BLANK trace showed DX changing from 3800h to 7800h at
4BCAh, with FLAGS unchanged at 0206h. By the stop AWK had read all 33
bytes in one stdin call and written zero stdout bytes. This observation
covers only BLANK. At 0FEF:4F8Eh, DS:[BP+68h] held 4C49h. A near JMP
should retain CS and load that offset without saving a return address.
The [indirect jump probe](../../tests/fixtures/test-ds-jmp.asm) places
failure targets in SS and ES and checks carry and SP on arrival.

### Both cases read redirected input

At `4dc6166`, COUNT and BLANK passed PSP and input controls at 256 KiB
on the host. COUNT reported D0h at 5ABBh and BLANK reported 36h at 4DB1h.
Both returned 10 with empty stdout, so neither matched FreeDOS.

One diagnostic per case confirmed the near jump reached 0FEF:4C49h with
SP=9090h and FLAGS=0246h unchanged. Each had read its entire input in
one call by the stop, 28 bytes for COUNT and 33 for BLANK. Neither had
written stdout. The two later stops had different register states:

- COUNT needed RCR AH,1 at 0FEF:5ABBh. AH=00h and CF was clear. FLAGS at
  the rotate were 0206h. RCR should keep ZF clear even though the result
  is zero. The earlier jump's 0246h belongs to a different instruction.
- BLANK needed MOV AL from SS:777Ch at 0210:4DB1h. The selected byte
  was 20h while the corresponding DS byte was zero.

### A space in the BLANK input buffer

At `cbc2422`, both 256 KiB host cases passed their input and command-tail
controls. COUNT advanced from 5ABBh to 5B1Fh and reported D1h. BLANK
retained the SS override stop at 4DB1h. Neither emitted stdout and both
returned 10. Neither matched FreeDOS.

The earlier BLANK diagnostic at `4dc6166` observed a space (20h) through
SS at 777Ch. The [direct byte probe](../../tests/fixtures/test-ss-direct-al.asm)
loads that byte with an independent AH sentinel of 5Ah. It also verifies
that a bare load reads zero from DS and an ES override reads 45h.

### Meeting again at a word rotate

At `b869c8d`, BLANK passed 4DB1h and joined COUNT at 5B1Fh. Both
256 KiB host runs passed the command-tail and input checks and returned
10 with empty output on D1h. Neither matched FreeDOS.

One separate BLANK trace verified AX changed from 0000h to 0020h with
FLAGS still 0246h at 4DB5h. The guest read 33 bytes once before reaching
0FEF:5B1Fh. ROL DI,1 had DI=0000h and FLAGS=0A06h on entry. It should keep
DI zero and clear overflow, leaving FLAGS=0206h. The following bytes decoded
as ROR DI,1. That second rotate had not executed. The
[word rotate probe](../../tests/fixtures/test-rotate-word.asm) checks both
directions and also uses CX and SP as destinations.

### First exact host output

At `7cec71c`, **BLANK matched FreeDOS** in the 256 KiB native host
comparison. It produced 27 bytes with CRLF, status 0 and empty host
stderr. The stdout SHA-256 was
`be428ae7d51308d992711d13140c0a836c4d9fa28181de40483002bb4f3ab6d4`.
This was the first exact BLANK result in 35 saved pairs. COUNT still
returned 10 with no stdout at A552h. The score was 1 of 2. A read-only
independent audit verified both saved results, probes and archive pins.
The FreeDOS reference did not capture stderr separately.

One separate COUNT run saw both rotates execute with DI=0. FLAGS changed
from 0A06h to 0206h on ROL and stayed 0206h on ROR. By 0FEF:A552h the guest
had made two stdin calls totalling 28 bytes, with no stdout writes. The
next instruction was one-operand IMUL DX with AX=0 and DX=10. The
[signed multiplication fixture](../../tests/fixtures/test-imul.asm)
also checks nonzero products, register aliases and signed overflow.

### Count rows and remove blank lines on an A500

At `8828210` **both frozen cases matched FreeDOS**. This is the first 2 of 2
in 36 stored 256 KiB native comparisons, including the first 0 of 2.
COUNT wrote three bytes (`3\r\n`). BLANK retained the header and both item
rows with CRLF, dropping the empty and whitespace-only records. Its output
was 27 bytes. Both programs returned zero.

To reproduce the two examples use the [pinned DOS build](engines.md#bwk-awk-for-dos-20100523)
and the [two inputs](#count-records-and-drop-blank-rows) as DH0:0.in and
DH0:1.in. For the stock profile set MinRAM and MaxRAM to 208 in
`S:ALUDE.cfg`, leaving the system reserve at its default 128 KiB.
Use fresh output files. Keep both spaces before each closing quote.
The argument tail probes recorded those spaces in the DOS reference.

```text
ALUDE <DH0:0.in >DH0:m0.out AWK.EXE "END{print(NR)}  "
ALUDE <DH0:1.in >DH0:m1.out AWK.EXE "NF  "
```

Run each command separately. The Amiga shell opens the redirected files.
No guest drive mapping, patch or special handling of the AWK program is
required. These cases cover only short redirected inputs.

| Environment | Guest KiB | COUNT | BLANK |
|---|---:|---|---|
| Native host | 256 | 3 bytes, exit 0 | 27 bytes, exit 0 |
| Native host | 208 | 3 bytes, exit 0 | 27 bytes, exit 0 |
| 68000 vamos, 2 MiB | 256 | 3 bytes, exit 0 | 27 bytes, exit 0 |
| 68000 vamos, 2 MiB | 208 | 3 bytes, exit 0 | 27 bytes, exit 0 |
| FS-UAE stock A500, 512 KiB Chip only | 208 | 3 bytes, RC 00 | 27 bytes, RC 00 |
| FS-UAE expanded A500, 1 MiB Chip + 8 MiB Fast | 256 | 3 bytes, RC 00 | 27 bytes, RC 00 |

All rows used fresh output files, exact byte comparisons and status 0.
The host and vamos captured empty stderr separately. The ROM tests captured
only stdout and the CLI return-code low byte. They provide no separate DOS
stderr comparison. The host ELF and production Amiga Hunk were built from
the same revision. The Hunk SHA-256 was
`40a6e3e89d2d2007b0eca6183643e76b00b087a90903890d65891f9a2f8668d3`.

For each memory setting the PSP controls checked the whole argument tail
including the braces and both spaces. The three bytes after the tail were
31 00 34 at 208 KiB and 31 00 40 at 256 KiB. The stdin echoes matched 28
and 33 bytes. An initial vamos control still expected 31 00 12 from a
72 KiB template. It rejected a correct 31 00 40 before launching AWK.
The corrected harness checked the expected paragraph values offline and
used fresh controls for both configurations.

The production Hunk passed verification and both synthetic Kickstart 1.3
profiles. The 68000 vamos runs used 2 MiB and a RunCommand wrapper to retain
the command tails. In COUNT and BLANK order they took 0.921 and 1.125
seconds at 256 KiB and 0.921 and 1.121 seconds at 208 KiB. These are
emulator process times.

FS-UAE used a cycle-exact 68000, Kickstart 1.3 revision 34.5 and private
drives. Each profile started with a controls-only boot. Each case then
used a fresh boot with FAILHIGH first, an immediate binary return-code
capture and a final PSP marker. Missing status files never count as zero.
On the 512 KiB Chip-only machine the three boots took 15.58, 58.67 and
73.13 seconds in control, COUNT and BLANK order. Those wall times include
boot and capture overhead. 208 KiB is a tested setting. It does not
establish the minimum or physical A500 speed.

On the expanded profile the corresponding boot times were 16.59, 58.13
and 72.18 seconds. Both configurations ran without slow RAM, JIT, MMU or
FPU. The captures establish results under emulation only. Named files,
arbitrary programs, large inputs and physical hardware are unverified.

## Find warning line numbers

After both startup cases passed, we froze a separate one-pass log report.
The program was `/Warn/{print(NR)}` in each case. We chose NR alone before
the first boot to avoid shell expansion of a dollar sign in a field
expression. The same [external AWK](#count-records-and-drop-blank-rows)
and runtime revision `8828210` were used without changes. The SHA-256 of the
18-entry prelaunch pin list was
`271f132fccbb30a327df062f7853b799fe33e21afbe856f494d092e9a92d08a5`.

Each line below ends in CRLF. The case-sensitive expression matches Warn
anywhere in the line. CLEAR includes one empty line and lowercase warn.
The inputs are entirely synthetic.

**WARN** (89 bytes)

```text
08:01 Info open
08:04 Warn paper
08:05 Info ready
08:07 Error feed
08:09 Warn toner
```

**CLEAR** (73 bytes)

```text
08:01 Info open

08:04 warn paper
08:07 Error feed
08:09 Info ready
```

On FreeDOS, WARN wrote `2\r\n5\r\n` and CLEAR wrote zero bytes. Both
returned zero. Each separate boot passed READY, DONE, the input echo
with status 7 and the PSP tail with status 9. The tail begins with length
14h, then a space, the program, two spaces and CR.

**First native run: 0 matches, 1 failed, 1 skipped.** The first preflight
requested WARN.capture instead of AWK-WARN.capture. It stopped before any
probe or guest launch. A fresh harness corrected only that filename lookup.
With 256 KiB, the full tail and all 89 input bytes passed their controls.
WARN returned 10 with no stdout. ALUDE reported an unsupported opcode at
IP C6D3h with value 36h. This identifies the SS prefix only. The saved
diagnostic does not identify the following operation.
The frozen rule stopped the comparison before CLEAR. Its empty FreeDOS
result is not evidence of an ALUDE match. A read-only audit verified both
manifests and the absence of a second host launch.

### What the separate WARN trace established

After the first-run comparison closed, the owner approved one isolated
instrumented WARN launch. Two checks of the diagnostic manifest stopped
before guest execution. The corrected diagnostic passed its isolation
checks, hashes, 25-byte PSP probe and 89-byte input echo at 256 KiB.
It returned 10 with empty stdout. The input echo came from the probe.
This trace did not count AWK's stdin reads.

At 0210:C6D3h the program needed `SUB AX,SS:[7B84h]`. AX and the checked
word at 1EA3:7B84h were both 45C8h. Subtracting them should leave AX zero
and change FLAGS from 0202h to 0246h. DS and SS were equal in this trace,
so the test for segment selection must give them different values.

The diagnostic is separate from the first-run result. CLEAR remains
unrun on ALUDE. No post-change utility result is implied.

The [synthetic SS subtraction probe](../../tests/fixtures/test-ss-sub.asm)
uses the same offset with different words in DS and ES. It checks the
zero result, then subtracts one from 8000h at an odd BP-based address
to exercise signed overflow. The interpreter reads the source before
changing the destination, including when the operand uses that register
to calculate its own address.

## Count lines, words and characters

Use [WC 1.0](engines.md#redirected-word-count) with redirected stdin and
no filenames. A line counts when WC sees LF. A final word still counts
without a terminating newline. Each CRLF contributes one character here.

| Case | Exact input (escaped) | Input bytes | Lines | Words | Characters |
|---|---|---:|---:|---:|---:|
| ROWS | `alpha beta\r\n\r\ngamma\r\n` | 21 | 3 | 3 | 18 |
| FINAL | `A\tB\r\nC D` | 8 | 1 | 4 | 7 |

Use a literal tab for `\t`. FreeDOS returned zero twice. Each output
contains three right-aligned decimal fields of eight bytes each followed
by CRLF, for 26 bytes total. To reproduce the three spaces in the DOS
command tail on the host, pass one argument containing two spaces.

```sh
./alude WC.EXE '  ' <rows.in >rows.out
./alude WC.EXE '  ' <final.in >final.out
```

The first host comparison at `088e359` failed on ROWS. Each build stopped
on its first mismatch, so FINAL was skipped until ROWS passed.

| Host revision | ROWS stop | IP |
|---|---|---|
| `088e359` | Get disk transfer address | `1528h` |
| `1aced3c` | Set disk transfer address | `1531h` |
| `9e04d7e` | Find First | `153Bh` |
| `2cccd22` | POPF | `1547h` |

Each stop returned 10 with empty stdout and a diagnostic on stderr.
At `ebf6bc9` both cases matched FreeDOS on the host and under 68000
vamos with 2 MiB. Both used 128 KiB of guest RAM, returned zero and
had empty stderr. The argument probe produced `03 20 20 20 0D 31 00 20`
and both input echoes matched. File searches return no matches in the
empty guest namespace. Named input files remain outside this comparison.

### Run WC on an emulated stock A500

Set `MinRAM=128` and `MaxRAM=128` on separate lines in `S:ALUDE.cfg`.
Use a fresh writable test drive for each row. Put the utility in the
current directory and write the exact input bytes to `DH0:0.in`.
Keep two spaces between the quotes.

```text
ALUDE <DH0:0.in >DH0:m0.out WC.EXE "  "
```

At `ebf6bc9` a control boot verified the command tail and both input
echoes. Separate FS-UAE boots for ROWS and FINAL each produced the
expected 26 bytes in `m0.out`, an immediate Amiga CLI return byte of
00 and a final PSP marker. The profile used Kickstart 1.3, a 68000 and
512 KiB Chip RAM with no expansion. There was no separate stderr capture.
Two setup failures before boot involved the ROM path and shared library
lookup. Neither launched WC. These results cover emulation only.

## Count the rows that match a search

Keep the search return code before running the counter. Both an empty
report and a report with two matches give WC a successful return code.
Only the first command tells you whether the search found a match.

| Case | Input with CRLF shown explicitly | XGREP status | Bytes passed to WC | WC lines, words, characters |
|---|---|---:|---:|---|
| MIXED | `Alpha 12\r\nBeta 34\r\nAlpha 56\r\n` | 0 | 20 | 2, 4, 18 |
| MISS | `Gamma 78\r\n` | 1 | 0 | 0, 0, 0 |

FreeDOS XGREP wrote `Alpha 12\r\nAlpha 56\r\n` for MIXED and created an
empty output file for MISS. WC read the actual file in each case and
returned zero. Its three eight-column counts and CRLF occupied 26 bytes.
The two CRLF pairs explain why WC counted 18 characters in 20 bytes.

After the first DOS capture, the verifier compared XGREP with the WC
hash. We checked the saved bytes against the XGREP archive member,
corrected the hash selection and ran only the three remaining stages.

### Amiga CLI commands

Set both `MinRAM` and `MaxRAM` to 128 in `S:ALUDE.cfg`. Put the
[pinned XGREP](#external-files) and [WC](engines.md#redirected-word-count)
in the current directory. Use a fresh writable test drive for each case,
with the input in `DH0:0.in`. Keep two spaces before each closing quote.

```text
ALUDE <DH0:0.in >DH0:m0.out XGREP.COM "Alpha  "
ALUDE <DH0:m0.out >DH0:m1.out WC.EXE "  "
```

Run the first command and check its status immediately. Continue for
status 0 or 1 only, with a newly created `m0.out`. A missing file is an
error. Read the counts in `m1.out`. The Amiga shell handles redirection
and each ALUDE invocation starts a fresh DOS program.

At `c694fd7` the host, 68000 vamos (2 MiB) and FS-UAE Kickstart 1.3
A500 (512 KiB Chip only) matched all four FreeDOS outputs and statuses
at 128 KiB guest RAM. The host and vamos had empty stderr. An unquoted
vamos probe lost the final two spaces and stopped before either utility
ran. Quoting preserved the eight-byte XGREP tail and three-byte WC tail.

A stock control boot checked both tails and all four input echoes.
Each case then used a fresh boot. The test harness used FAILHIGH to
let the script continue after a miss and saved the CLI return byte
immediately after each command. MIXED gave `00 00` and MISS gave
`01 00`. Both boots reached their final PSP marker. These are emulated
CLI results with no separate stderr capture or physical hardware test.

## Number lines including blank lines

The [SEDMOD 1.0](engines.md#sedmod-line-numbering) command `=` prints a
line number on its own line before each input line. Leave automatic
printing enabled to keep the original text. The blank line in JOBS
receives number 2. Each new invocation starts at 1.

| Case | Input | FreeDOS output |
|---|---|---|
| JOBS | `open\r\n\r\nclose\r\n` | `1\r\nopen\r\n2\r\n\r\n3\r\nclose\r\n` |
| ONE | `OK 42\r\n` | `1\r\nOK 42\r\n` |

On the first host build `2ec145f`, JOBS stopped at IP 281Eh. The next two
builds (`cae1a46`, `1884665`) stopped at 372Bh and 47FFh respectively.
Each returned 10 with empty stdout, so ONE was skipped each time.
Inspection of the pinned executable at those offsets identified a load
of ES through SS, a byte decrement through ES and a byte exchange with
memory. All three changes use shared 8086 instruction handlers.

At `a4966e0` both the native host and 68000 vamos (2 MiB) matched the
FreeDOS outputs of 24 and 10 bytes with status zero and empty stderr
at 128 KiB guest RAM. The command tail probe gave `04 20 3D 20 20 0D 31 00 20`.
Input echoes matched all 15 and 7 bytes.

### Amiga CLI example

Set `MinRAM=128` and `MaxRAM=128` on separate lines in `S:ALUDE.cfg`.
Place the utility in the current directory on a disposable writable drive.
Save one input as `DH0:0.in` using actual CRLF line endings. Keep both
spaces after the equals sign inside the quotes.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE "=  "
```

Read `DH0:m0.out` as alternating numbers and original lines. In FS-UAE
with Kickstart 1.3, a 68000 and 512 KiB Chip RAM only, a control boot
verified both argument tails and input echoes. Separate JOBS and ONE
boots produced the exact FreeDOS bytes, immediate CLI return byte 00
and a final completion marker. The emulator captured no separate stderr.
Physical hardware and other editing commands remain untested.

### Print only matching line numbers

To locate errors in a redirected log, use `-n` to suppress automatic
printing and `/ERR/=` to print each matching line number. Keep both
spaces after the equals sign inside the quotes to reproduce the
FreeDOS command tail.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "/ERR/=  "
```

| Case | Exact input with CRLF escaped | Output | Exit |
|---|---|---|---:|
| ERRORS | `OK\r\nERR disk\r\nERR net\r\n` | `2\r\n3\r\n` | 0 |
| CLEAN | `OK\r\n` | present empty file | 0 |

Check the return code and the output file separately. A clean log gives
the same status as a log containing errors. At `3d54e2e` the host and
68000 vamos at 128 KiB matched the two FreeDOS captures byte for byte
with empty stderr. Input probes echoed 23 and 4 bytes. The PSP probe
returned `0C 20 2D 6E 20 2F 45 52 52 2F 3D 20 20 0D 31 00 20`.

A post-run audit initially checked the new plan and runner against the
earlier line-numbering experiment’s hashes. Checking each manifest in
its original directory verified both sets of files without rerunning
the programs.

The same command passed in FS-UAE with Kickstart 1.3, a 68000, 512 KiB
Chip RAM only and 128 KiB guest RAM. After a separate control boot,
each case started on a fresh drive without `m0.out`. ERRORS produced six
bytes and CLEAN created a zero-byte file. Both immediate CLI return bytes
were 00 and both boots reached the completion marker. The ROM comparison
had no separate stderr capture. Physical hardware remains untested.

### Replace repeated fields on one line

Use `s/token=[^ ]*/token=REMOVED/g` to replace every occurrence in
these space-separated examples. The final `g` makes the second replacement
on the same line. The bracket expression stops at an ASCII space.
A tab or a comma within a line would also be consumed by this pattern.

| Case | Exact input with CRLF escaped | Expected output |
|---|---|---|
| TOKENS | `token=abc token=xyz\r\nOK\r\n` | `token=REMOVED token=REMOVED\r\nOK\r\n` |
| CLEAN | `OK\r\n` | `OK\r\n` |

For a POSIX shell, place the literal double quotes and both trailing
spaces inside a single argument.

```sh
./alude SEDMOD.EXE '"s/token=[^ ]*/token=REMOVED/g"  ' <sample.in >sample.out
```

At `ebe09a0` the first host test stopped at IP 0FCDh on opcode D3h
with status 10 and empty stdout. CLEAN was skipped. Static inspection
at file offset 11CDh identified `SAR BX,CL`. After adding the general
register form at `75c8389`, both host cases matched FreeDOS at 128 KiB
with exit code zero and empty stderr. The two input echoes were 25 and
4 bytes. The PSP probe counted 34 bytes including the leading space,
the quote characters and the two trailing spaces.

On the Amiga CLI, use `**` for one literal asterisk and `*"` for each
quote that must reach DOS. Keep two spaces before the outer closing quote.
Use a fresh drive per case with the input in `DH0:0.in`.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE "*"s/token=[^ ]**/token=REMOVED/g*"  "
```

The first vamos probe consumed the single asterisk and returned 38 bytes.
It stopped before any SEDMOD launch. Doubling that asterisk in the launcher
restored the full 39-byte probe. The same 68000 executable under vamos
(2 MiB) then matched both outputs with status zero and empty stderr.

In stock A500 emulation (Kickstart 1.3, 512 KiB Chip only, 128 KiB guest),
a control boot checked both tails and echoes. Separate boots produced
33 and 4 bytes in `m0.out`, each with immediate CLI return byte 00 and a
completion marker. The ROM runs had no separate stderr capture.

### Remove consecutive duplicate lines

For both POSIX examples, work in a disposable directory containing a copy
of `build/alude` named `alude`, the pinned `SEDMOD.EXE` and `sample.in`.

For a log with repeated adjacent records, this command keeps one copy
of each run. The last A survives because B separates it from the first
three. A single line passes through unchanged.

```sh
./alude SEDMOD.EXE '"$!N;/^\(.*\)\n\1$/!P;D"  ' <sample.in >sample.out
```

| Case | Exact input with CRLF escaped | Output |
|---|---|---|
| RUN | `A\r\nA\r\nA\r\nB\r\nA\r\n` | `A\r\nB\r\nA\r\n` |
| SINGLE | `B\r\n` | `B\r\n` |

At `98a947b` the host and 68000 vamos with 128 KiB guest RAM matched
both FreeDOS cases with status zero and empty stderr. The first host
comparison script stopped on a missing Python import before any probes
or utility runs. Adding `import json` was the only harness correction.

On Kickstart 1.3 the same single expression failed the argument probe.
A separate argument dumper received a leading quote, `$!N` and LF
(`22 24 21 4E 0A`). ALUDE rejects a line feed in the command tail and
returned 10. The short quoted argument `A;B` passed. The full script
with escaped semicolons still failed. These boots ran probes only.

Splitting the commands into three `-e` pairs without literal guest quotes
also produced both expected outputs on FreeDOS. On the host, RUN passed
the 39-byte PSP and 15-byte echo probes, then returned 10 with empty
stdout. SINGLE and the Amiga comparisons were skipped for this spelling.

A separate trace showed a null pointer in SEDMOD’s startup code. The call
at 31F2h passed a zero segment and offset. At 0210:3332h the comparison
through ES:BX tried to read linear address zero, outside the mapped range
`[1FF0h,20000h)`. DOS memory resizing had succeeded. This explains the
memory fault. The trace alone cannot establish why the caller chose that
pointer.

### Pass the pattern as a quoted expression

Keep the three editing steps separate and send literal double quotes
around the middle expression. On a POSIX shell, single quotes also
protect the dollar signs and backslashes. Keep the two spaces after D.

```sh
./alude SEDMOD.EXE -e '$!N' -e '"/^\(.*\)\n\1$/!P"' -e 'D  ' <sample.in >sample.out
```

The DOS command tail gained two quote bytes. Its length rose from 34 to
36 bytes, and the complete PSP probe from 39 to 41 bytes. FreeDOS produced
the same RUN and SINGLE results as before. On the same ALUDE revision,
both cases now matched on the host and 68000 vamos with status zero and
empty stderr. The guest memory checks stayed in place.

On the Amiga CLI use the following command with the same 128 KiB
configuration. Put the input on a fresh drive as `DH0:0.in`. The doubled
asterisk passes one star. Both spaces after D are inside the quotes.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE "-e" "$!N" "-e" "*"/^\(.**\)\n\1$/!P*"" "-e" "D  "
```

On a Kickstart 1.3 A500 in FS-UAE (68000, 512 KiB Chip only), both
command-tail and input probes passed. Separate boots matched the FreeDOS
outputs of 9 and 3 bytes. Both immediate CLI return bytes were 00 and
both boots reached the end marker. The emulator had no separate stderr
capture. These two short examples cover CRLF-terminated records only.
### Find errors in a 64-line log

Use `-n` to suppress automatic printing and `/ERR/=` to print the
one-based line numbers containing `ERR`. These two 258-byte samples
let you check a match on the last line and a successful empty result.

```python
from pathlib import Path

prefix = b"OK\r\n" * 31
Path("report.in").write_bytes((prefix + b"ERR\r\n") * 2)
Path("clear.in").write_bytes((prefix + b"YES\r\n") * 2)
```

Set `MinRAM=128` and `MaxRAM=128` on separate lines in `S:ALUDE.cfg`.
On a fresh test drive, copy either file in binary mode to `DH0:0.in`.
Run this from the directory containing [SEDMOD](engines.md#sedmod-line-numbering).
Keep two spaces after the equals sign inside the quotes.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "/ERR/=  "
```

Check the CLI return code immediately. Both examples return zero.
With `report.in`, expect `32\r\n64\r\n` in `m0.out`. With `clear.in`,
expect a newly created zero-byte file. A missing file fails the check.

At `de571d3` the host and 68000 vamos (2 MiB) matched both FreeDOS
captures with empty stderr. In FS-UAE, the stock A500 profile below
passed both command-tail and echo checks. REPORT and CLEAN then matched
on separate boots with immediate return bytes 00 and completion markers.
Timing started just before emulator launch and ended after shutdown.
REPORT took 39.6 seconds and CLEAN took 38.6 seconds including boot and
teardown.
The smaller cases leave the longer test below unresolved.

#### Print the matching records

Change `=` to `p` to copy the full matching lines instead of printing
their positions. Use either 64-line input above as `DH0:0.in` with a fresh
output file. Keep the two spaces after `p` inside the quotes.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "/ERR/p  "
```

With `report.in`, the file contains `ERR\r\nERR\r\n` (10 bytes).
Both matching records survive even though their text is identical.
With `clear.in`, the command creates an empty file. Check the return
code immediately in either case.

At `c7e59ed` both cases matched FreeDOS on the host, 68000 vamos and
the same emulated A500 at 128 KiB guest RAM. The host and vamos returned
zero with empty stderr. The A500 control boot verified both 17-byte
argument probes and both 258-byte input echoes. Each utility boot saved
a zero return byte and reached its completion marker. REPORT took 39.1
seconds and CLEAN took 38.1 seconds including boot and shutdown. These
timings cover the short logs only.

### Find error lines around byte 4096

These two files have the same length. Each begins with 1,023 copies of
`OK\r\n` (4,092 bytes). Use the following Python snippet on the host
and transfer the files in binary mode.

```python
from pathlib import Path

prefix = b"OK\r\n" * 1023
Path("split.in").write_bytes(prefix + b"XERR\r\nERR\r\n")
Path("clean.in").write_bytes(prefix + b"XOKK\r\nYES\r\n")
```

In split.in the first match starts at byte offset 4093. Its CR and LF
are at 4096 and 4097, counting from zero. The second match begins at
4098. FreeDOS printed `1024\r\n1025\r\n` for SPLIT and created an
empty file for CLEAN. Both commands returned zero. The offsets describe
the input layout. The captures do not establish how many reads SEDMOD
made.

At `ec5d32c` the host and 68000 vamos (2 MiB) at 128 KiB guest RAM
matched both outputs with status zero and empty stderr.

For the Amiga SPLIT case, copy `split.in` in binary mode to `DH0:0.in`
on a fresh writable test drive. Run the following command from the
directory containing the pinned utility. Keep the two spaces inside
the closing quote to reproduce the FreeDOS command tail.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "/ERR/=  "
```

On a 68000 A500 in FS-UAE (Kickstart 1.3, 512 KiB Chip only, 128 KiB
guest), both 17-byte argument probes and both 4,103-byte input echoes
passed in the control boot. **SPLIT timed out after 180 seconds** on
a fresh boot. At cutoff `m0.out` was empty and neither the immediate
return byte nor the completion marker existed. CLEAN was skipped.
This leaves the stock result unresolved. The time limit covers the
whole boot and cannot distinguish slow execution from a stall.

### Match the error code in the second field

Use `/^[^,]*,ERR,/p` to keep records whose second field is exactly
`ERR`. The first `^` starts the match at the beginning of the line.
`[^,]*` consumes the first field up to the first comma. The comma
after `ERR` excludes `ERROR`. It also means a line ending at `09:01,ERR`
will be skipped because that comma is missing. This assumes simple
comma-separated fields with no quoting or embedded commas.

Save these three lines in `DH0:0.in` with CRLF after every line (55 bytes).

```text
09:00,OK,ERR cleared
09:01,ERR,disk
09:05,ERROR,net
```

Use 128 KiB guest RAM and the [pinned SEDMOD](engines.md#sedmod-line-numbering).
For the Amiga CLI, `*"` passes one double quote and `**` passes one
asterisk. Leave the two spaces before the last quote in each command.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "*"/ERR/p*"  "
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "*"/^[^,]**,ERR,/p*"  "
```

Use a fresh test drive per command and check its return code immediately. The first keeps
all three lines because it also finds `ERR` in the message and inside
`ERROR`. The second writes only `09:01,ERR,disk\r\n` (16 bytes).
Both return zero. Check the output to see which records matched.

At `125b64b` both outputs matched FreeDOS on the host, 68000 vamos (2 MiB)
and an emulated Kickstart 1.3 A500 with 512 KiB Chip only. The host and
vamos had empty stderr. The Amiga control boot checked 19- and 27-byte
argument probes and two 55-byte input echoes. Each command boot recorded
an immediate CLI return byte of 00 and reached its completion marker.
The ROM profile did not capture stderr separately. A setup check stopped
before boot because it expected the previous report’s output lengths.
The corrected harness checked for 55 and 16 bytes before accepting the
saved results.

#### Match mixed-case error codes

Use `[Ee][Rr][Rr]` to allow either case at each letter in the second
field. The two commas still matter. Try this 71-byte file with a CRLF
after every line. Use the same 128 KiB configuration as above and save
the file as `DH0:0.in` on a fresh drive for each case.

```text
09:01,err,disk
09:02,OK,ERR cleared
09:05,ERROR,net
09:07,ErR,wire
```

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "*"/^[^,]**,[Ee][Rr][Rr],/p*"  "
```

Keep the two spaces before the last quote. Check the return code, then
open `DH0:m0.out`. It keeps the second and fourth lines as written.
The `OK` message and the longer code `ERROR` are excluded. For a 69-byte
control, replace `,err,` and `,ErR,` with `,OK,`. This creates an empty file.

In a separate FreeDOS reference, `-n -i "/^[^,]*,ERR,/p"` returned zero
but kept only the lowercase `err` record. The comparison stopped there.
The no-match case was skipped for that spelling. We used the explicit
classes for the ALUDE comparisons.

At `34a7ead` both outputs matched FreeDOS on the host, 68000 vamos
and an emulated Kickstart 1.3 A500 with 512 KiB Chip RAM only. The
output preserved `err` and `ErR` in 32 bytes including both CRLF pairs.
Both cases returned zero. The control boot checked two 36-byte probes
and both input echoes. Each utility boot recorded its return byte
immediately and reached the completion marker. The first host setup
stopped before launch because it looked for the command tail in each
row. Reading the shared tail from the test plan fixed the setup.

### Extract event details from a log

For these simple comma-separated logs, first keep the lines containing
uppercase `ERR`. Then pick field 2, counting from zero. Field 0 is the
time and field 1 is the event code. This example assumes each field is
free of embedded commas. The search examines the whole line.

| Case | Input with CRLF escaped | Intermediate bytes | Final report |
|---|---|---:|---|
| MATCH | `09:00,OK,start\r\n09:01,ERR,disk\r\n09:05,ERR,net\r\n` | 31 | `disk\r\nnet\r\n` |
| CLEAN | `09:00,OK,start\r\n09:01,err,disk\r\n09:05,err,net\r\n` | 0 | empty file |

Use 128 KiB of guest RAM. Put the [pinned SEDMOD](engines.md#sedmod-line-numbering)
and [FAM](#external-files) in the current directory. For each case, start
with a fresh writable test drive and save the 47 input bytes as `DH0:0.in`.
Use real CRLF pairs. Preserve the two spaces before each closing quote.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "/ERR/p  "
ALUDE <DH0:m0.out >DH0:m1.out FAM.COM /C, "\F2  "
```

Check the return code immediately after each command. Continue only when
the first command returned zero and created `m0.out`. In MATCH, open
`m1.out` to see `disk` and `net` on separate lines. In CLEAN, lowercase
`err` leaves both files empty. A missing file or a failed command makes
the report incomplete. The Amiga CLI redirects the files, so the DOS
programs need no filenames.

At `754dd80` the host, 68000 vamos (2 MiB) and FS-UAE A500 (Kickstart
1.3, 68000, 512 KiB Chip only) matched both FreeDOS stages. FAM read the
actual file SEDMOD wrote. The host and vamos captured empty stderr and
zero exit codes. On the emulated A500 each command returned byte 00 and
both case boots reached their final marker. The control boot checked
the 17- and 15-byte argument probes and all four input echoes.
The ROM profile had no separate stderr capture.

The FreeDOS verifier initially compared the first 31-byte intermediate
file with the expected 11-byte final report. The saved file passed an
offline check and fed FAM directly. A stale vamos reference path was
corrected before any guest started. No utility stage was repeated.

#### Use an Amiga log with LF line endings

You can feed the same two sample logs directly to SEDMOD with a single
LF after each line, including the last. Save the 44 bytes as `DH0:0.in`
and run the two commands above. The input echo preserved all three LF
bytes and contained no CR. SEDMOD wrote CRLF after each matching line,
so FAM read the same 31 bytes as in the 47-byte MATCH case. The report
was still `disk\r\nnet\r\n`. CLEAN created two empty files.

At `6fd1d8b`, the host, 68000 vamos and emulated A500 with 128 KiB guest
RAM matched both FreeDOS cases. Both commands returned zero. The stock
startup scripts matched the original 47-byte cases byte for byte.
A setup check initially expected the earlier 45-byte inputs and stopped
before boot. After correcting the reference path and input lengths,
the control boot echoed 44 and 44 bytes for SEDMOD and 31 and zero
for FAM. This comparison covers this pair of filters on LF-only logs.

#### If the final log entry has no newline

Use the same two commands and remove only the last CRLF from each input.
Each file now ends in the three bytes `net` and contains 45 bytes.
In MATCH, SEDMOD kept the final record and added CRLF after `net`.
The 31-byte intermediate file therefore matched the earlier example
before FAM ran. The report still contained `disk\r\nnet\r\n` (11 bytes).
In CLEAN both commands created fresh zero-byte outputs.

At `a17a7d7` these two cases matched FreeDOS on the host, 68000 vamos
and the same emulated A500 with 128 KiB of guest RAM. Every command
returned zero. The stock startup scripts were identical to the 47-byte
cases. The input probes echoed 45 bytes for each log and 31 or zero
bytes for FAM. This checks a complete last record missing its line
ending.

#### Check for an incomplete final field

**A zero exit code does not validate the log.** The same two commands
can print a partial detail or a blank line for a matching event.
Compare the filtered records in `m0.out` with the original log before
treating the report as complete.

Keep the first two MATCH lines and replace the third with the bytes
shown below. End the file immediately after the last character.

| Case | Final input line | Input bytes | Filtered bytes | Report with CRLF escaped |
|---|---|---:|---:|---|
| SHORT | `09:05,ERR,n` | 43 | 29 | `disk\r\nn\r\n` |
| MISSING | `09:05,ERR` | 41 | 27 | `disk\r\n\r\n` |

SEDMOD copied both matching lines and added CRLF to the last one.
FAM printed the available third field in SHORT. In MISSING, the second
comma and the third field were absent. FAM still wrote a second CRLF.
That blank line is different from the zero-byte CLEAN report above.

At `93c2b4c`, both stages matched FreeDOS on the host, 68000 vamos and
the emulated 512 KiB A500 with 128 KiB of guest RAM. Both utilities
returned zero in each case. All three Amiga startup scripts matched
the earlier 45-byte experiment. The control boot echoed 43 and 41 bytes
for SEDMOD and 29 and 27 for FAM. Each utility boot recorded both return
bytes immediately and reached its completion marker.

#### Build a detail report without substring matches

For three-field logs, use the exact code search as the first step.
This keeps `ERR cleared` in an OK message and `ERROR` in the code column
out of the report. The expression requires a comma after the code. It
can skip an incomplete record even when the command returns zero.

Use these four lines with CRLF after every line, including the last.

```text
09:00,OK,ERR cleared
09:01,ERR,disk
09:05,ERROR,net
09:07,ERR,wire
```

Use the same 128 KiB configuration and a fresh writable drive for each
case. Save the 71 bytes as `DH0:0.in`. Keep the two spaces before each
final quote. Run the commands one at a time. Check the first return code
immediately. Run FAM only if SEDMOD returned zero and created `m0.out`,
even if the file is empty. Check FAM’s return code immediately too.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "*"/^[^,]**,ERR,/p*"  "
ALUDE <DH0:m0.out >DH0:m1.out FAM.COM /C, "\F2  "
```

Open `DH0:m1.out`. The 32-byte intermediate file contains the second
and fourth records. The final 12 bytes are `disk\r\nwire\r\n`.
For a no-match control, change the two `,ERR,` strings to `,OK,` and
leave `ERR cleared` and `ERROR` intact. This 69-byte input yields two
fresh empty files. Both commands return zero for both inputs.

At `585f3d0` the host, 68000 vamos and the stock A500 emulator matched
both FreeDOS stages. The control boot verified the command tails and
71/32 and 69/0 input echoes. Each case boot captured two immediate zero
return bytes and its end marker. The initial setup stopped before boot
when a script picked the input-file line instead of FAM’s arguments.
The corrected harness checked both argument strings before boot.

#### What happens to an existing report?

**Use fresh output names when the old report matters.** The Amiga CLI
opens the redirected output before the utility finishes. Check each
return code immediately. An empty file alone cannot tell you whether a
search found no records or a command failed.

We ran the exact two commands above on disposable emulated drives where
`m0.out` and `m1.out` each already contained four copies of
`STALE REPORT!!\r\n` (64 bytes per file). Check the lengths after both
commands succeed.

| Input | Intermediate file after both commands | Final report |
|---|---:|---|
| MATCH | 32 bytes | `disk\r\nwire\r\n` (12 bytes) |
| CLEAN | 0 bytes | 0 bytes |

FreeDOS and the Kickstart 1.3 CLI under FS-UAE produced these same bytes.
Each stage returned zero. Both files still existed in CLEAN. Neither
retained any bytes from the older report. The ALUDE build at `10f6ce6`
ran with 128 KiB of guest RAM on the 512 KiB Chip-only A500 profile.
The startup commands matched the fresh-file comparison. The harness
recorded each return byte and checked the files after shutdown.

This checks successful redirection by the CLI and its filesystem. ALUDE
writes to the supplied output handle. The native and vamos test drivers
create new files exclusively, so their earlier captures cannot answer
the replacement question. That comparison covered successful
commands only. The first FreeDOS harness draft failed a syntax check before
creating any disk images.

#### A missing utility can leave an empty report

**Keep the old report until a new one succeeds.** Redirect to a fresh
temporary name, check the command’s return code immediately and inspect
the new output before replacing any previous report.

At `8ba8858` one isolated Kickstart 1.3 boot on the emulated A500 used
two separate 64-byte placeholders on a disposable drive. The input was
`Hello from ALUDE\r\n`. The second command named an intentionally
absent executable. The CLI captured each return byte before continuing.

| Command | Output after the boot | Return byte (hex) |
|---|---|---|
| Echo input over an existing file | 18 bytes, exact input | `00` |
| Redirect a missing program into the other existing file | 0 bytes, old contents gone | `0A` |
| Echo input to a new file | 18 bytes, exact input | `00` |

The middle return byte was decimal 10. Treat it as binary: stripping
whitespace would discard it. The last probe also reached the completion
marker. No DOS program ran in the missing-program step. The CLI and
filesystem handled the redirection before ALUDE reported the load error.
The test did not separately capture stderr or measure atomic replacement.

#### Keep the last good report

Choose an unused name such as `DH0:temp.out` for the new report. Leave
`DH0:old.out` alone. If the command fails, keep the old report and
discard the temporary output after inspecting it. If the command
succeeds, check that the new file exists and contains what you expect
before replacing the old one. A successful no-match case can be empty.

In a separate emulated A500 boot at `6416d70`, the missing program’s output
went to a fresh `temp.out`. The CLI returned 10 and created a zero-byte
file. The original 64 bytes of `old.out` survived unchanged. Echo probes
before and after the failure each returned zero and copied all 18 bytes.
The test stopped before any rename or replacement. It covers a missing
executable on this Kickstart 1.3 setup, with no physical hardware result.

## Collapse adjacent records and count runs

[UNIQ 1.2](engines.md#adjacent-duplicate-counts) reads redirected input.
It combines consecutive identical lines. A later copy after a different
line starts a new group. Use `-c` to print a count before each group.

| Case | Input with CRLF escaped | FreeDOS output with CRLF escaped | Exit |
|---|---|---|---:|
| RUN | `A\r\nA\r\nB\r\nA\r\n` | `A\r\nB\r\nA\r\n` | 0 |
| COUNT | `NET\r\nNET\r\nUSB\r\n` | `\x20\x20\x202\x20NET\r\n\x20\x20\x201\x20USB\r\n` | 0 |

Each `\x20` is a space. The count occupies four columns followed by one
separator. The first host build at `a8b4b9f` passed the argument and echo
checks, then stopped at IP 0F55h with status 10 and empty output. COUNT
was skipped. The original score remains one failure and one unrun case.
The MZ header is 512 bytes and initial CS is zero. The bytes at file
offset 1155h decode as `RCL AX,1`.

On the native host, RUN stopped next at `61a80de` on `NEG AL`
(IP 036Ah), then at `5438353` on `SBB AL,AL` (IP 036Ch). Both returned
10 with empty stdout and skipped COUNT. At `0a697ee`, RUN and COUNT
matched FreeDOS byte for byte with status zero and empty stderr. These
changes implement register rotates through carry, byte negation and
subtraction with borrow in the shared interpreter.

Both cases used a fixed 128 KiB guest. The DOS command tails were
`03 20 20 20 0D` and `05 20 2D 63 20 20 0D`. The ALUDE argument probe
returned each tail followed by `31 00 20`. The input probe echoed all 12
and 15 bytes respectively before each utility run.

The same two cases passed under 68000 vamos with 2 MiB of emulator RAM.
The first launcher left RUN’s spaces unquoted. The argument probe
returned `00 0D 31 00 20` and the harness stopped before running UNIQ.
Quoting one argument per case preserved the spaces. Both argument and
input checks passed before either utility ran. The production Amiga
executable was byte-identical across the launcher change.

```text
ALUDE <DH0:0.in >DH0:m0.out UNIQ.EXE "  "
ALUDE <DH0:0.in >DH0:m0.out UNIQ.EXE "-c  "
```

Choose one command for the corresponding input. Each closing quote
has two spaces immediately before it. Use fresh files and check the
return code immediately.

In FS-UAE with Kickstart 1.3, a 68000 and 512 KiB of Chip RAM only,
a control boot checked both command tails and input echoes. RUN and COUNT
each used a fresh boot with the same 128 KiB guest. Both matched FreeDOS
exactly. The harness recorded all six immediate return codes as single
zero bytes and checked the final PSP marker on all three boots. Elapsed
times including boot and teardown were 15.6 seconds for controls, 16.6
for RUN and 17.1 for COUNT. These timings cover emulation. Physical
A500 performance, filename arguments and other switches remain unverified.

## Count consecutive error categories

To see how an error changes over time, select the error records with
SEDMOD, extract the third field with FAM and count adjacent copies with
UNIQ. Filtering first matters. The OK record between the two disk errors
drops out, so they count together. The wire error starts another group
and the last disk error starts a third.

Save these five lines as `DH0:0.in` with CRLF after every line (78 bytes).

```text
09:01,ERR,disk
09:02,OK,net
09:03,ERR,disk
09:04,ERR,wire
09:05,ERR,disk
```

Use a fresh writable `DH0:` for each case. Put `SEDMOD.EXE`, `FAM.COM`
and `UNIQ.EXE` in the current directory and ALUDE on the CLI command
path. ALUDE opens each guest by the path you supply. Use a 128 KiB
guest. At the Kickstart 1.3 CLI, keep both spaces before each closing
quote. Run one command at a time and check its return code immediately.
Continue only on zero with a newly created output file, even when it
is empty.

```text
ALUDE <DH0:0.in >DH0:m0.out SEDMOD.EXE -n "*"/^[^,]**,ERR,/p*"  "
ALUDE <DH0:m0.out >DH0:m1.out FAM.COM /C, "\F2  "
ALUDE <DH0:m1.out >DH0:m2.out UNIQ.EXE "-c  "
```

Open `DH0:m2.out`. In this sample each count has three leading spaces and a space
before the category. Each line ends in CRLF.

```text
   2 disk
   1 wire
   1 disk
```

For a clean log, replace every `,ERR,` with `,OK,`. The resulting 74 bytes
give three separate empty files. A missing intermediate file indicates
a failed handoff. Keep an existing report until the new output and all
three return codes have been checked.

At `2834db8`, both cases matched FreeDOS byte for byte on the native
host, 68000 vamos (2 MiB) and the emulated A500 (Kickstart 1.3, 68000,
512 KiB Chip only). Each filter read the preceding stage’s saved file.
The host harness initially expected 25 bytes for the SEDMOD argument
probe and stopped before launch. The 24-byte DOS tail plus the three
probe bytes gives 27. The other probes returned 15 and 10 bytes.

Two A500 control boots verified the command tails and echoed each
stage’s input. Two further boots ran the commands above with a return
code capture after every stage. All 18 return codes were single zero
bytes and all four end markers matched. The harness checked the files
after each boot. MATCH took 49.7 seconds and CLEAN took 34.6 seconds
including boot and teardown. These are emulator timings.

| Case | Input | SEDMOD output | FAM output | UNIQ output |
|---|---:|---:|---:|---:|
| MATCH (bytes) | 78 | 64 | 24 | 33 |
| CLEAN (bytes) | 74 | 0 | 0 | 0 |

## Count errors across the whole log

For one total per category, sort the fields before counting. Start with
a copy of `m1.out` from [the error report](#count-consecutive-error-categories)
saved as `DH0:0.in` on a fresh writable drive. The commands
below reuse the names `m0.out` and `m1.out`, so keep the earlier files
on a separate drive. Use a 128 KiB guest and put ALUDE on the CLI path.
Use the 8,409-byte [FreeDOS SORT](engines.md#freedos-sort--external-research-only)
and [UNIQ 1.2](engines.md#adjacent-duplicate-counts) in the current directory.
Use fresh output names and check each return code immediately. Continue
only when SORT returns zero and creates the intermediate file.

```text
ALUDE <DH0:0.in >DH0:m0.out SORT.EXE
ALUDE <DH0:m0.out >DH0:m1.out UNIQ.EXE "-c  "
```

Keep the two spaces after `-c` inside the quotes. Sorting moves the last
disk error beside the first two. The 24-byte file
now ends with `wire` and CRLF. The 22-byte report `DH0:m1.out` contains these two lines
including their leading spaces and CRLF endings.

```text
   3 disk
   1 wire
```

For the clean log, both files exist and have zero bytes. UNIQ reads
the file that SORT just wrote, including the empty file.

The [MS-DOS 2.0 SORT](msdos-2.md#redirected-sort-comparison) behaves
differently. In the first DOS reference run on the matching fields it
omitted the final CRLF and returned 22, the number of bytes written.
The comparison stopped there before UNIQ. The FreeDOS comparison used
a separate executable and kept the final CRLF.

At `97495f8` the native host, 68000 vamos with 2 MiB and the emulated
A500 with Kickstart 1.3 and 512 KiB Chip RAM only matched the FreeDOS
files and zero statuses for both inputs. The first input to SORT was
a saved copy of the extracted categories. The tests covered these two
commands together. They reuse the earlier field extraction results.

Two emulator control boots checked the argument probes (5 and 10 bytes)
and echoed each stage’s input for both logs. Two fresh boots ran the reports.
All twelve immediate return codes were single zero bytes and all four
completion markers matched. The matching case took 138.7 seconds and
the clean case took 133.2 seconds including boot and teardown. These
times describe the emulator with a 128 KiB guest.

## Count lines containing ERR

Use [MS-DOS 2.0 FIND](msdos-2.md#redirected-find-comparison) to select
lines and [WC](engines.md#redirected-word-count) to count them. Read
the first number in the report for the number of matching lines.
FIND checks for a case-sensitive substring. It selects `ERR` and `ERROR`
and skips lowercase `err`.

Save the following as `DH0:0.in` with CRLF after every line (35 bytes).

```text
disk ERR
wire ERROR
net err
OK
```

For the 33-byte miss case, replace each uppercase `ERR` with `OK`.
That leaves `OR` from `ERROR` on the second line.

```text
disk OK
wire OKOR
net err
OK
```

Put `FIND.EXE` and `WC.EXE` in the current directory with ALUDE on
the CLI path. Use a fresh writable `DH0:` for each log and a 128 KiB
guest. The stars escape the literal quotes around `ERR`. Keep the two
spaces before each closing outer quote.

```text
ALUDE <DH0:0.in >DH0:m0.out FIND.EXE "*"ERR*"  "
```

FIND returns zero for both logs. Check the return code immediately
and confirm that FIND created a fresh `m0.out` before running WC.
An empty result is valid. A missing file means the handoff failed.

```text
ALUDE <DH0:m0.out >DH0:m1.out WC.EXE "  "
```

Check WC’s return code immediately and open `DH0:m1.out`.
For the hit, `DH0:m0.out` contains the first two lines (22 bytes). WC counts
each CRLF as one character here. Both reports occupy 26 bytes with
three right-aligned eight-column fields followed by CRLF. The first
line below shows the matching report and the second shows the miss.

```text
       2       4      20
       0       0       0
```

At `eddf2bc` the native host, 68000 vamos (2 MiB) and the emulated A500
(Kickstart 1.3, 68000, 512 KiB Chip only) matched all four FreeDOS
outputs and exit codes. WC read the actual saved FIND output in each
case. The DOS reference kept two trailing spaces after `"ERR"`. The
argument probes returned 13 and 8 bytes for FIND and WC respectively.

Two A500 control boots verified the arguments and echoed each stage’s
input. Separate boots ran the two reports. The startup scripts captured
each return code immediately and the harness checked the files after
each boot. All twelve status bytes were zero and all four end markers
matched. The hit and miss boots took 19.1 and 18.1 seconds respectively,
including emulator startup and teardown.
