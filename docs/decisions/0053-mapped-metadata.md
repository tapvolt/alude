# 0053 — Lazy, metadata-only drive bindings

Record before runtime traversal. Extend [the C: catalog](0042-catalog-drive.md)
with a separate per-launch service. The explicit catalog still wins in
isolation. There is no name-based utility detection. The command operand,
DOS tail and native redirections remain separate. Synthetic names are
never ambient authority to open host files. Document and mapped mode
are incompatible except when the catalog suppresses all mappings.

## Authority and scope

The operator chooses trusted directory roots, device handlers and mounts.
The root is resolved as named at each request. Mapping a whole volume
deliberately includes its root metadata. A removable slot can contain
different media on a later request. No background scan, write, file
content, fallback to working directory, cross-drive inference or persistent
cache. Do not use an untrusted handler or let another process reorganise
a mapping during a listing. There is no transactional filesystem snapshot.

Use checked guest reads and assemble a canonical drive-relative DOS
directory. Resolve each component against enumerated names. Only an exact
name obtained from enumeration may be used below the root. Reject device
aliases, extra colons, empty components and parent traversal beyond root.
No menu of native paths, handles, pointers or directory locks in guest RAM.
DTA continuations select a bounded launch-owned directory and ordinal.
Reacquire a directory on continuation, including after a drive or cwd
change. Validate identity and metadata and fail a stale search. Keep no
live native handles across DOS calls. A later launch builds fresh state.

## Host contracts

* Linux binds the operator-selected root without following any link in
  its spelling. Require kernel-enforced resolution beneath the root with
  no magic links, symlinks or mount crossings. Resolve selected descendants
  with the whole verified relative host spelling from that pinned root.
  Use directory descriptors and metadata calls only. Reject special objects
  and multiply linked files. Do not read contents, even to decide a type.
* macOS lacks Linux openat2. Require a no-follow descriptor walk on local
  filesystems, component identity and volume checks, rejecting unsupported
  paths and exceptional indirections. If unavailable, report an unavailable
  drive. Other platforms fail closed without a checked implementation.
* Kickstart 1.3 uses DOS locks, Examine and ExNext, ordinary leaf locks and
  a verified parent on the same handler and volume. Only trusted direct
  filesystem roots with a stable DOS namespace are supported. Never use
  guest text as a DOS path, absolute child Lock or a DOS assign as a
  substitute for directory descent. Suppress requesters around synchronous
  DOS operations and restore process state even on failure. An emulator's
  host volume itself must be confined: a handler hiding links or remapping
  names outside that volume cannot be certified by the 1.3 guest. Refuse
  ambiguous objects and handlers lacking the checks. No V36 dependency.

Unlike [0050](0050-offline-catalog.md), this runtime walks only the selected
directory and its ancestors. The exporter remains a Linux-only offline
producer with a strict 64-record whole-tree limit. No guest receives a host
listing by selecting only a DOS version. New code uses project-owned C
and original NASM probes. No imported libraries or utility artifacts.
