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
