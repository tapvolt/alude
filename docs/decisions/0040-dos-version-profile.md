# 0040 — Select the AH=30h reply for one launch

Keep [3.30](0010-dos-version.md) as the default. Some DOS utilities compare
both bytes of AX for equality. Microsoft's MS-DOS source at revision
`2d04cacc5322951f187bb17e017c12920ac8ebe2` defines major 4 and minor 0
in `v4.0/src/INC/VERSIONA.INC`. In `MSGSERV.ASM` the version check sets
AH alone, issues INT 21h and compares the entire AX against that constant.
A check of AL alone would miss an incorrect minor version.

Let the embedding caller select exactly one of two replies for one launch.
Copy the choice before guest initialization and reject unknown values before
touching the PSP or polling for cancellation. The metadata fixture and the
version are independent. Keep the choice local so a nested default run cannot
change the outer reply. Avoid inferring it from program names or guest RAM.

The profile describes the reported number only. Both replies retain the
same synthetic zero OEM and serial fields, ignore incoming AL, preserve
FLAGS and leave PSP construction and the environment alone. This does not
establish MS-DOS 4 kernel behavior, a version-specific PSP, or a successful
run of any external application.


[Decision 0043](0043-default-message-queries.md) adds five optional address
queries to the 4.00 choice. The original 3.30 default remains in force.
