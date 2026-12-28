# 0039 — Inject a read-only directory for one DOS run

TREE needs to resume a parent search after enumerating a child. A single
process-wide index would lose the parent. Keep the continuation in the
guest's DTA, where copying or switching the record naturally preserves it.
Treat every byte as untrusted on Find Next. A forged cursor can select
another directory in the same public fixture. It grants no further access.

Use a bounded caller-owned array with an implicit C root and parent indices.
Earlier parents enforce an acyclic tree without recursion. A canonical
short-name alphabet makes collisions decidable before startup. Linear scans
keep workspace fixed on the 68000. The caller keeps the table immutable and
outside guest RAM for the call. No entry carries file contents or a host
path. A future host mapping requires separate containment and link checks.

The CLI uses the empty namespace by default. [Decision 0041](0041-cli-catalog.md) permits explicit guest records. An original COM exercises
the shared API on both test targets. This decision covers only metadata
enumeration and makes no compatibility claim for an external TREE image.

## Working directory for the mapped fixture

Keep one byte in the run for the current directory. Zero denotes root.
Use validated decreasing parent indices to resolve `..` and reconstruct
the path backwards into the fully checked AH=47h buffer. This keeps the
68-byte input scratch in the parser and avoids recursion, an additional
path buffer and host directory state. Enforce the 64-byte output limit
including NUL during descent. A failed change leaves the previous ID
intact. A switched or copied DTA still selects its original search.
