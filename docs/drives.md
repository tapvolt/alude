# DOS profile and drive configuration

Read one optional `S:ALUDE.cfg` or, on POSIX, `$HOME/.config/alude/ALUDE.cfg`
per launch. Create this file yourself or merge with existing keys. ALUDE
does not write it. A missing file keeps the DOS 3.30 profile and synthetic
C:. The version controls all existing profile services. Explicit `--dos`
wins over settings, then the built-in profile. No executable-name detection.

```ini
[General]
DOSVersion=4.00
DefaultDrive=C:

[Memory]
MinRAM=72
MaxRAM=640
PreferFastRAM=Yes
SystemReserve=128

[Drives]
A:=DF0:
B:=DF1:
C:=DH0:DOS
D:=DH1:GAMES
E:=RAM:
```

For POSIX replace each value with an absolute native directory such as
`C:=/Users/gareth/DOS`. No root is built in. Prefer a private drawer.
A whole device like `DH0:` exposes the metadata of the volume. A through
Z are independent. The selected drive defaults to C: and must appear in
a nonempty table. `--catalog ... --` is an independent synthetic C: override
for the launch. The config file must still be valid.

Use at most 1,024 bytes (including LF or CRLF). Printable ASCII and tabs
only. Leading and trailing spaces and tabs around settings are skipped.
Blank lines and whole-line comments beginning with # or ; after indentation
are ignored. No inline comments, quoting or interpolation. Use exact key
and section case, except drive letters are case insensitive. Use 3.30
or 4.00 exactly. Each section and setting appears at most once. Old RAM
and Display keys can precede all sections. RAM keys also belong in [Memory]
and Display works there or under [General]. Reject duplicate keys across
formats. See [RAM](architecture/conventional-ram.md#optional-host-settings).

Split at the equals sign. Include the colon in the key and preserve the
volume colon in the value. Absolute paths are limited to 255 bytes. Use
one leading slash on POSIX or an Amiga device or volume of up to 30
characters starting with a letter and continuing with letters, digits,
hyphen or underscore and one colon. A slash alone or volume alone is an
explicit whole-root grant. Inside a nonempty path, reject dot and parent
components, repeated or trailing slashes, whitespace and
`:`, `;`, `#`, `=`, backslash, wildcard, quotation mark, pipe and angle
brackets. Reject the entire file on malformed fields or overflow. Verify
the exact trusted operand including trimmed whitespace before use.

## Run TREE from AmigaShell

Use the MS-DOS 4.00 build described in [TREE](research/tree.md). Keep its
licence with your own copy. Place TREE.COM in the Shell's current directory
and put ALUDE on the command path. The smallest settings for a drawer
containing GAMES and UTILS are:

~~~ini
[General]
DOSVersion=4.00
[Drives]
C:=DH0:DOS
~~~

Add the drive lines you need. For example, add `A:=DF0:` and `D:=DH1:`
under [Drives]. Use the following ordinary Shell commands. No padding
or input file is needed.

~~~text
ALUDE TREE.COM
ALUDE TREE.COM /A
ALUDE TREE.COM /A /F
ALUDE TREE.COM C:\UTILS /F
ALUDE TREE.COM D:\GAMES
ALUDE TREE.COM A:
~~~

Plain TREE emits OEM graphics. Use /A for ASCII connectors and add /F
for files. Redirect only if you want to save the listing. The tested guest
includes a NUL in its path heading. Test raw bytes with a binary-safe tool.
Version 4.00 also enables DOS services used during startup. Version selection
alone supplies no directory or media. Old examples with padded tails still work.

## What guests can see

* Each configured root grants read-only directory **metadata**, including file
  sizes, to every program launched in this mode. No drive is opened at
  startup. An explicit catalog bypasses the table. To use the separate
  document editor mode remove mappings from that launch's settings.
  Executable loading, standard streams and redirection keep their normal
  host meanings. Never point redirected output into the tree being searched.
* Use trusted, stable local roots. The operator controls the volume handler,
  mount namespace and root selection. Choose a direct filesystem device or
  mounted volume on AmigaOS. Avoid assigns, paths with links, network
  handlers, proxies that hide indirection and changing mounts mid-search.
  An emulator's shared directory must itself be confined. Never expose a
  real personal folder through a handler that silently follows host aliases.
* Linux needs working openat2. On macOS use a real absolute path without
  symlinks (e.g. /private/tmp rather than the /tmp alias) and a system
  supporting O_NOFOLLOW_ANY. A missing root or unsupported lookup fails
  on demand. Other drives remain usable. A newly inserted disk can be
  searched afresh. Each drive starts at its own root on every launch.
* Visible names use one uppercase 8.3 spelling. Use letters, digits, hyphen
  and underscore, with one optional extension. ALUDE skips device stems,
  hidden dot names, longer names, unsupported characters and special
  entries. There are no invented aliases. A folded duplicate fails the
  listing. Use simple names even if the host can store more. Regular files
  report logical bytes, archive and native write protection. Directories
  have size zero. DOS timestamps are zero.
* Each directory can contain 256 visible siblings. The total tree can
  exceed 64 entries. There are 40 directory search slots, 63 bytes per
  canonical directory path excluding the drive and leading slash, and
  one shared sorting buffer. Allow roughly 11 KiB of extra native memory
  for mapped mode plus transient DOS resources. The CLI reports a limit
  error on oversized batches or exhausted slots. Do not use partial output
  after an error. A program may ignore DOS errors including path too long.
  Repeated counts on large directories can be slow on a 68000.

## Check on an Amiga

1. Keep a backup of your settings. Use spare media and a new drawer DOS
   on DH0:. Put GAMES/ACTION, GAMES/PUZZLE, UTILS/EDITORS and README.TXT
   there. Make a sibling drawer OUTSIDE on DH0: and GAMES/OTHER on DH1:.
   On a separate floppy create TOOLS. Use the example with A:, C: and D:.
2. With DF0: empty try the first five commands above. Check both children
   of GAMES and EDITORS, no OUTSIDE, README.TXT only with /F, and OTHER
   only on D:. The UTILS command should exclude GAMES. Record any requester.
3. Check A: empty, then insert the floppy and repeat A:. Only the latter
   should list TOOLS. Switch DefaultDrive to D: under [General] and check
   the plain command. Rename OTHER between launches and verify the change.
4. Restore the original settings. Record the DOS handler, ROM, available
   memory, raw output and return codes. Hardware and macOS checks remain open.
