# 0052 — One private document for file-service probes

The editor acceptance test needs an existing text file. A metadata-only
catalog cannot imply permission to read or replace the named entries.
Instead the operator explicitly binds one input via --document=HOSTPATH
to the single DOS name C:\EDIT.TXT. This is the entire flat virtual
root for file opens. The host reads it once into a bounded private buffer.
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
live mount or an atomic replacement. No rename, links, subdirectories,
deletion, temp names or multi-file workflows. One open description,
duplicate aliases share its position. Use normal DOS carry and error
codes for refused paths, access, handles, capacity and seek failures.
