# Report a fixed guest DOS version

Return DOS 3.30 for INT 21h/AH=30h by default on every host. [Decision 0040](0040-dos-version-profile.md) adds a per-run C override. This selects the DOS 3+ program-path branch identified in the [static startup analysis](../research/freedos-find.md#turbo-c-before-and-after-main) rather than reporting an older version to avoid it. It does not supply the environment that branch needs or imply full DOS 3.30 support.

Ignore incoming AL rather than implementing later DOS selectors. Use zero for the OEM and serial fields so the result depends on neither host identity nor stale register values. Preserve FLAGS and all non-result registers, notably DX where startup saves CS.
