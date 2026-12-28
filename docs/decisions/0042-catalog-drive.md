# 0042 — Keep the catalog on C: with no media identifier

The [read-only fixture](0039-read-only-search.md) has one root. AH=0Eh
therefore needs no mutable drive index. It returns a count through the
highest letter, while AH=19h reports the actual default. AH=47h still
uses its own one-based convention. Returning three does not add A: or B:.

Handle AX=6900h as a query for unavailable metadata. Report invalid function
for C: and invalid drive for other explicit drives. There is no reason to
access the caller's buffer or consult a host volume. This also keeps the
choice independent of the [version reply](0040-dos-version-profile.md).

Static motivation comes from Microsoft MS-DOS 4.0 TREE.ASM at the pinned
source revision in decision 0040. Lines 597 and 1590 select and restore
a drive. Line 745 queries the media ID and branches on carry before reading
the serial. These observations guide synthetic tests only.
