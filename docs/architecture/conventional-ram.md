# Phase 2I — conventional RAM

**Steps 1–6 complete.** Both CLIs validate arguments, read [optional settings](#optional-host-settings), then use the [portable sizing policy](#allocation-under-pressure) before opening the program. The actual allocation determines the mapping and the initial program block, not the configured maximum. See [decision 0009](../decisions/0009-configurable-conventional-ram.md), amended by [0011](../decisions/0011-dos-environment.md) in Phase 2J.

## From a successful allocation to a DOS program

Require `72 <= MinRAM <= MaxRAM <= 640` in whole KiB before scaling. For each conventional total `T`, the program gets `P = (T − 8) × 1024` bytes. Request `B = T × 1024 − 01FF0h = P + 16` host bytes, using at least 32-bit unsigned arithmetic. The first 8,176 bytes are unmapped. The host executable, runtime, [startup workspace](../decisions/0014-vector-storage.md) and reserve are outside this calculation. The workspace is already allocated when the first reserve check runs.

The table shows successful candidates **at launch**, with exclusive ends. The arena includes one auxiliary paragraph `[01FFh,0200h)` for the [environment](runtime.md#dos-environment) **in addition to** the program. Both belong to PSP `0200h`; there is no free run.

| Total | Host bytes B | Linear map | Arena (paragraphs) | Program (paragraphs) | Program bytes P | PSP:0002 |
|---|---:|---|---|---|---:|---|
| 72 KiB | 65,552 | `[01FF0h,12000h)` | `[01FFh,1200h)` | `[0200h,1200h)` | 65,536 | `1200h` |
| 73 KiB | 66,576 | `[01FF0h,12400h)` | `[01FFh,1240h)` | `[0200h,1240h)` | 66,560 | `1240h` |
| 256 KiB | 253,968 | `[01FF0h,40000h)` | `[01FFh,4000h)` | `[0200h,4000h)` | 253,952 | `4000h` |
| 640 KiB | 647,184 | `[01FF0h,A0000h)` | `[01FFh,A000h)` | `[0200h,A000h)` | 647,168 | `A000h` |

Use `B` for every Fast/Any attempt and reserve precheck. For example, if 288 KiB fails (286,736 bytes) and 256 KiB succeeds, clear, map and eventually release exactly 253,968 bytes. Neither the failed request nor the configured maximum determines the launch word.

Clear the entire owned allocation before mapping it with `base=01FF0h`, `length=capacity=B`. The PSP is at backing index `10h`; the checked image read still starts at `0200:0100` (index `110h`) and includes the oversize probe. Check the returned size before subtracting the prefix. Pass `program_bytes` (`P`) to `com_run` and `com_start` separately from image size, not `B` or map capacity. Other callers may map extra bytes, but every mapped byte is guest-accessible. Keep private guards outside the mapping. At the minimum, mistaking `B` for `P` would claim a nonexistent paragraph and give `1201h` instead of `1200h` if a trailing guard happened to be mapped.

Before writing anything in `com_start`, validate the image and tail, borrow the exact environment and full COM window separately, require `P` to be a whole number of paragraphs in the range 65,536–647,168 bytes before narrowing or adding, and validate both records together with `dos_program_end`. A missing first environment byte or last arena byte must fail even with spare capacity. Leave guest bytes, CPU and blocks unchanged on error. On success initialise the [environment bytes](../decisions/0011-dos-environment.md#guest-bytes) and the usual window around the image, set both PSP words little-endian, then publish the table and CPU. Guest edits to either word never determine ownership or cleanup. Release the original pointer and exact byte count once on every exit after acquisition, not the displaced PSP pointer.

[COM startup](runtime.md) still sets CS=DS=ES=SS=`0200h`, IP=`0100h`, SP=`FFFEh`, FLAGS=`0202h`. Preserve the PSP stub, 126-byte tail with CR, [bounded file staging](runtime.md#bounded-mz-startup), 1–65,278-byte COM gate, separate MZ validation and ZM rejection and zero return word. [DS and ES loads](runtime.md#loading-data-segments) make extra RAM accessible as data and [SS loads](runtime.md#loading-the-stack-segment) allow a stack there without widening offsets. For example, setting SS=`1200h` and SP=2 works at both 72 and 73 KiB. The subsequent push at `1200:0000` fails at 72 KiB but succeeds at 73 KiB, even though only the first KiB of that window is mapped. Neither size permits a word at `0200:FFFF`.

For MZ the arena sizes above are ceilings. [The MZ grant](../decisions/0035-mz-grant.md)
can leave free paragraphs at launch. PSP:0002 then identifies the first
free paragraph. The following full-block examples assume COM startup.

## After launch

[INT 21h/AH=4Ah](runtime.md#program-block-resize) changes paragraph ownership within the acquired arena, not the host allocation. Subtract `0200h` from the initial PSP:0002 to get the program count. Requesting that count at entry changes nothing. A request for `1000h` paragraphs (64 KiB) instead has these effects:

| Conventional total | Launch count | Paragraphs released | Current exclusive end | PSP:0002 (unchanged) |
|---|---|---|---|---|
| 72 KiB | `1000h` | `0000h` | `1200h` | `1200h` |
| 73 KiB | `1040h` | `0040h` | `1200h` | `1240h` |
| 256 KiB | `3E00h` | `2E00h` | `1200h` | `4000h` |
| 640 KiB | `9E00h` | `8E00h` | `1200h` | `A000h` |

These are [synthetic cases](../decisions/0018-program-resize.md), not predictions of which count a particular program will supply. With no other guest allocation calls, the released suffix stays available for regrowth. The CLI releases all `B` bytes on exit regardless of the last request.

## Allocation under pressure

[ram_acquire](../../src/ram.c) accepts numeric [RamSettings and a RamAdapter](../../include/ram.h). It returns one owned `HostAllocation` for the caller to release through the same adapter, or `{NULL, 0}` for invalid settings or exhaustion. Both backing and reserve must fit `size_t` and a 32-bit byte count, even on POSIX. The largest representable reserve on the supported targets is 4,194,303 KiB.

Each platform exports `host_ram`. Its `try_alloc` makes **one attempt in one class**, leaving all retries to the policy. Both adapters release through `host_free`.

- [POSIX](../../src/platform/posix.c) supports only `RAM_ANY` (one `malloc`) and has no total-free query. A direct Fast request fails without calling `malloc`.
- [Amiga](../../src/platform/amiga.c) passes `MEMF_FAST` or `MEMF_ANY` to `AllocMem` for the requested byte count. Fast support means Exec can accept that flag, not that Fast RAM is installed. The former same-size Fast-to-Any wrapper is retired; it would preempt smaller Fast candidates.

1. For each permitted memory class, start at `MaxRAM`. After a failed or ineligible candidate, subtract 32 KiB or stop at `MinRAM` if closer. Consider the exact minimum once per pass. Stop at the first eligible success.
2. With defaults, **program** sizes in KiB are `632, 600, …, 120, 88, 64`, each requiring 16 more bytes of backing: at most 19 candidates per pass, 38 across Fast then Any. `MEMF_ANY` allows any class, not just Chip. For example, if 253,968 bytes is the largest eligible Fast candidate, take it even if 516,112 bytes of Chip RAM would fit. The resulting launch word is `4000h`, not `A000h`.
3. For a nonzero Amiga reserve, query total free bytes with `AvailMem(MEMF_ANY)` before attempting allocation. Require `free >= reserve` and `bytes <= free − reserve` in bytes. Recheck after success; if below reserve, release that candidate immediately and continue. A fragmented host can reject an apparently affordable request. Total headroom does not guarantee free Chip RAM or a contiguous block. With reserve zero, skip the queries.
4. If no candidate qualifies, fail before reading the guest image, with status 10 and an actionable diagnostic. Do not silently drop the reserve or the minimum. Successful fallback must not add output to the guest stream.

On a Chip-only A500 the Fast pass cannot succeed. The default minimum needs 65,552 contiguous bytes and, with the default reserve, at least 196,624 bytes free at the precheck. This is a policy threshold, not a measured Workbench budget or a guarantee of success.

## Optional host settings

[ram_config_parse](../../include/ram_config.h) takes a read-only byte span and a non-null `RamSettings` destination. It neither opens files nor allocates RAM. Empty input (including `NULL` with length zero) yields the [built-in defaults](../decisions/0009-configurable-conventional-ram.md#host-policy). Each parse starts from `ram_defaults`, so omitted keys never inherit previous overrides.

### Grammar

- At most **1,024 raw bytes**, counting comments and line endings. No terminator is needed or allowed. Oversized lengths fail before reading any bytes. Only printable ASCII, horizontal tab, LF and CRLF are valid, even in comments. Reject NUL, bare CR, DEL and non-ASCII bytes. Line endings may be mixed and the final newline is optional.
- Ignore blank lines and lines whose first non-space, non-tab byte is `#`. Otherwise require one `key=value` per line. Spaces and tabs may surround the key and value. No inline comments, sections, unknown keys or repeated keys, even with the same value. Spelling and case are exact.
- `MinRAM` and `MaxRAM` are conventional totals, `72 <= MinRAM <= MaxRAM <= 640`. Equal and off-step bounds are valid. `SystemReserve` is independent, from 0 (disabled) through 4,194,303 KiB on supported targets. Use decimal digits only: leading zeroes are decimal, not octal. No signs, prefixes or unit suffixes. `PreferFastRAM` takes `Yes` or `No`. Both platforms validate and retain all four settings.

[Parsing](../../src/ram_config.c) checks for 32-bit overflow before each decimal multiply and add. Once all lines parse, the same `ram_validate` used by `ram_acquire` checks the completed settings. Only a successful parse publishes them and returns `{NULL, 0}`. No input pointer is retained. The allocator alone scales to bytes, subtracts the unmapped prefix and applies the fallback policy.

Errors return a static reason and one-based physical line, counting blanks and comments and treating CRLF as one break. Size and invalid pointer errors use line zero. A duplicate points to the repeated assignment. Range checks follow syntax checks: report the offending bound, the later assignment for reversed bounds, or the `SystemReserve` line for an unrepresentable reserve. The caller supplies the path and prints any diagnostic.

### Discovery

After usage and tail validation, the CLI requests a 1,026-byte workspace with `RAM_ANY` before settings are known. Failure returns 10 without opening either file. A supplied [catalog](runtime.md#launch-options) takes one additional
`RAM_ANY` allocation of record count times `sizeof(DosEntry)`, before
settings discovery. Its live cost is included in the reserve check.
On the 68000 each entry occupies 20 bytes including alignment, up to
1,280 bytes. Default and version-only launches skip this allocation.
After successful validation the CLI calls [host_read_config](../../include/host.h) once with a `RAM_CONFIG_MAX + 1` byte buffer in that workspace. The 1,025-byte probe stays off the 68000 stack. After parsing, the same storage holds [guest vector pairs](runtime.md#guest-interrupt-vectors), never mapped guest RAM. The CLI releases it last, even on errors. A null path means absent or skipped; otherwise the result contains the diagnostic location and either the actual byte count or `-1` for a read failure. The program reader retains its separate `-1` failure contract. No command argument, working directory, executable or guest file selects the settings location.

- POSIX: only `$HOME/.config/alude/ALUDE.cfg`, skipping unset, empty and relative homes. Reject paths that do not fit `PATH_MAX` including the terminator without opening a truncated path. Only `ENOENT` means missing, including missing parents. Read binary bytes with `fread` and check both the stream error and close result.
- AmigaOS: only `S:ALUDE.cfg`. Check `IoErr()` immediately on failed `Open`. Some DOS implementations (observed in vamos) report `ERROR_OBJECT_NOT_FOUND` even for directories. In that case confirm absence with `Lock` for reading. Release a successful lock and report an unreadable object; only a second not-found means missing. On success loop `Read` through short reads to EOF, error or capacity and `Close` the file.

Missing or skipped settings use `ram_defaults` without creating files. Parse a present file once, including any extra probe byte. A read or parse error returns 10 before guest allocation, with `ALUDE: location:line: reason` (omit `:line` for a whole-file error). Never use a prefix or recover with partial settings. Success adds nothing to guest output.

## Review sequence

The fixed CLI was retained through step 5. Step 6 replaced it without adding a second execution mode.

1. **Explicit allocation ownership — complete.** The [recording host](../../tests/ownership.c) checks the real CLI's acquisition, image borrow, I/O and release across success and failure paths. [Adapter tests](../../tests/host_alloc.c) use 70,001 bytes to distinguish the supplied size from the COM segment size. They record POSIX calls and Exec flags, pointer and byte counts without relying on vamos to check placement or release size.
2. **Portable sizing and fallback — complete.** The same [recording adapter tests](../../tests/ram.c) on host and 68000 cover inclusive limits, overflow, exact and off-step minima, pass order, disabled preference, fragmented failures, reserve equality, underflow and post-allocation release.
3. **Platform adapters — complete.** [Recording OS calls](../../tests/host_alloc.c) check the adapters directly and through `ram_acquire`. A failed 98,320-byte Fast request leads to a 65,552-byte Fast request, not Any. A separate Any pass releases a block one byte short of the required headroom before retrying. These tests check Exec flags, snapshots and release sizes, not physical placement.
4. **Expanded startup — complete.** [Host and 68000 COM tests](../../tests/com.c) cover the table above, displaced arenas, untouched guards and extra RAM, rejection without mutation, aliases, truncation and unchanged stack, image and tail limits. The [recording host](../../tests/ownership.c) supplies dirty allocations and checks for zeroes before loading. The [guest probe](../../tests/fixtures/psp.asm) emits `00 12` at the minimum on host and vamos.
5. **Parser — complete.** [Public parser tests](../../tests/ram_config.c) run in `make test` and `make test-amiga`. They check raw spans, defaults, grammar, numeric limits, line diagnostics and failure without mutation. The grammar is unchanged at integration.
6. **CLI integration — complete.** [CLI tests](../../tests/cli.sh) isolate POSIX `HOME` and vamos `S:`. Both verify missing and empty settings at 640 KiB with sufficient memory, partial and complete overrides, binary boundaries, unreadable and malformed files, argument precedence and all prior probes. The [recording host](../../tests/ownership.c) verifies silent fallback from 288 to 256 KiB, rejection one byte below the configured minimum backing, and exact cleanup across exits. Both [Kickstart profiles](../../tests/kick13.sh) run ten finite fixtures without settings, then the PSP and stdin probes on a separate drive configured for 73 KiB. `1240h` cannot result from default fallback.

Phase 2J added the environment and program-only resize after 2I. Phase 2Q added [paragraph allocation](runtime.md#paragraph-allocation) via INT 21h/AH=48h. Banked memory, low-memory structures, guest MCBs and AH=49h remain out of scope.

The [sectioned syntax](../drives.md) extends this legacy grammar. The
installation locations, byte cap, allocation units and unsuffixed RAM
settings remain compatible. Parsing and validation precede drive use.
