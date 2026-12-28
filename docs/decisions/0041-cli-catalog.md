# 0041 — Pass synthetic directory records directly on the command line

Borrow the same per-run metadata used by the C interface. A record can only
identify an earlier guest directory by number. Neither the parser nor guest
searches call the host to look up a record. The host still opens the selected
program and its ordinary settings. Shell redirection remains independent.

Reserve only leading options and a literal escape. End a catalog explicitly
so guest switches never become launcher options. Check decimal widths and
overflow before multiplication. Accept 1–64 entries and use the shared
short-name, device, sibling and parent checks. Only a directory (10h) or
an archive file (20h) can be declared. No guest names become host paths.

Allocate the optional array separately through the host RAM adapter. This
keeps the default workspace size, avoids a large stack table and accounts
for the live bytes before guest RAM selection. The number of records a
particular Shell can pass also depends on its command-line limits.

[Version selection](0040-dos-version-profile.md) remains independent of the
catalog. Neither switch enables named file I/O or a host mount.
