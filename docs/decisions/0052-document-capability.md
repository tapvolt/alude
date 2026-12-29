# 0052 — One private document for file-service probes

The editor acceptance test needs an existing text file. A metadata-only
catalog cannot imply permission to read or replace the named entries.
Instead the operator explicitly binds one input via --document=HOSTPATH
to the single DOS name C:\EDIT.TXT. This grants one native document. The virtual root also permits
one unbacked stage in write mode, as described below. The host reads it once into a bounded private buffer.
No guest string is ever passed to a host function. Reject other drives,
subdirectories, parent paths, native volume prefixes and device names.
No directory scan, concatenation, symlink traversal or implicit wildcard
access is involved. The CLI-supplied operand itself must be trusted, as
with the program image. Do not combine this with a catalog.

Default read-only. A second explicit --save-stdout opt-in authorizes a
working copy. The only publication is to the already-selected host output
stream after a clean zero guest exit following a DOS close. Reserve guest
output for a virtual screen in this mode. The operator selects a fresh
destination outside the source. Never use the same redirection destination
as the input: the shell opens it first. This is a staged save-as, not a
live mount or an atomic replacement. General pathnames, links, subdirectories and multi-file workflows stay outside this grant. One open description,
duplicate aliases share its position. Use normal DOS carry and error
codes for refused paths, access, handles, capacity and seek failures.


## Replacement through a DOS staging file

Some DOS editors create a temporary sibling, close it, remove the primary
name and rename the sibling over that missing name. One private sibling
`EDIT.$$$` supports that pattern. Neither DOS name grants a second host
object. Reserve a second record of 16 KiB plus metadata only with the
save opt-in. The read-only root has one record and rejects slot one before
computing any pointer to it. No directory traversal or implicit drive map.

INT 21h AX=4300h reads synthetic read-only status. Refuse attribute changes.
AH=41h removes an existing virtual entry and its saved state only. AH=56h
requires the closed clean saved stage at DS:DX, an absent primary and
the checked EDIT.TXT destination at ES:DI. Reject an open alias on either
operation. A successful move copies at most 16,384 bytes, carries no access
rights, clears the staging record and makes the primary exportable.
Publishing requires a present, closed, saved and clean primary and normal
status zero. No host removal, rename or implicit .BAK operation exists.
The generic guest cannot select the export path. Missing or partial writes
should still be detected by comparing the new output before using it.
