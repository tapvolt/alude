# Allocate contiguous conventional RAM, preferring Fast RAM over size

**Accepted and implemented in Phase 2I.** Both CLIs use the [portable sizing policy](../architecture/conventional-ram.md#allocation-under-pressure) and [expanded startup](../architecture/conventional-ram.md#from-a-successful-allocation-to-a-dos-program). The [settings parser](../architecture/conventional-ram.md#optional-host-settings) and allocator share numeric validation.

Use one contiguous host allocation per run. On expanded Amigas this lets us use Fast RAM without a bank lookup on every guest access. On smaller machines, try smaller blocks rather than joining separate banks. This can leave usable memory idle on a fragmented system or a 512 KiB Chip + 512 KiB Slow A500. In return, checked words and DOS buffer borrows still operate on one span. Defer banked backing until an application justifies the extra complexity.

## What the sizes mean

**Amended by [0011](0011-dos-environment.md) in Phase 2J:** the last paragraph below the PSP is now mapped and owned as the environment. Every attempt includes 16 extra bytes. The program extent, conventional totals and host policy below are unchanged.

`MinRAM` and `MaxRAM` bound the guest's conventional address space in KiB, measured from address zero. Keep the conventional ceiling at `A0000h` (640 KiB). Move the PSP from `1000h` to `0200h` so that only the first 8 KiB are set aside for future system structures, rather than losing 64 KiB below the PSP. Leave those low addresses **unmapped and unallocated**. They are not a reserved DOS block.

Back the remaining 64–632 KiB and assign the entire DOS arena to the program at launch. This lets a program see its actual allocation through PSP:0002 without first needing a DOS allocation call. The program record supplies that word, not the configured maximum or a guest-written header. The COM segment, image limit and initial stack remain fixed even when the program block grows.

## Host policy

`ALUDE program.com [arguments ...]` needs no configuration. The optional host file is `S:ALUDE.cfg` on AmigaOS or `$HOME/.config/alude/ALUDE.cfg` on POSIX. Never search relative to a guest program or consume its arguments as settings. Each omitted key inherits its built-in default:

```ini
MinRAM=72
MaxRAM=640
PreferFastRAM=Yes
SystemReserve=128
```

Validate the whole command tail before discovery. Skip POSIX lookup without an absolute home. Keep file discovery in the host adapter and the bounded grammar in the portable parser. Only absence or a skipped lookup bypasses parsing: silently ignoring an unreadable or malformed file could violate the user's minimum or reserve. Stop before acquiring RAM and identify the location, line if known, and reason. No default file is written.

With Fast preference, try the full descending size range in Exec `MEMF_FAST` before restarting at the maximum with `MEMF_ANY`. This favours a smaller Fast block over a larger Chip block, leaving Chip RAM for the chipset. Accept Slow RAM when Exec classifies it as Fast; do not infer speed from addresses. With preference disabled, use only the Any pass. Step down by 32 KiB, including the exact minimum even when off-step. Never run below it.

`SystemReserve` is a best-effort target for **total free Amiga memory** in KiB after allocation, not a second allocation or part of the guest address space. Zero disables it. Neither a free-memory snapshot nor a successful allocation guarantees future headroom. POSIX uses one unrestricted allocation pass without Amiga-specific headroom checks.

The CLI acquires and releases through the same adapter. Remove the old fixed-size allocation wrapper: its same-size Fast-to-Any retry would bypass smaller Fast candidates. Failure to satisfy the policy is fatal before opening the program; a successful fallback produces no extra output.

See the [layout, allocation contract and verification](../architecture/conventional-ram.md). No new guest calls, segment-changing instructions or implicit guest filesystem access.
