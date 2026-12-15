# Phase 2I — conventional RAM

**Steps 1–6 complete.** Both CLIs validate arguments, read [optional settings](#optional-host-settings), then use the [portable sizing policy](#allocation-under-pressure) before opening the program. The actual allocation determines the mapping and the initial program block, not the configured maximum. See [decision 0009](../decisions/0009-configurable-conventional-ram.md).

## From a successful allocation to a DOS program

Require `72 <= MinRAM <= MaxRAM <= 640` in whole KiB. Each candidate total `T` includes 8 KiB of unmapped low addresses. Request `(T − 8) × 1024` bytes of host backing. The host executable, runtime and system reserve are outside this calculation. Validate numbers before conversion or multiplication; use at least 32-bit unsigned address arithmetic and checked conversions to `size_t` and Exec byte counts.

For a **successful** allocation of `B` bytes, backing index zero maps to `02000h`. The CLI maps exactly `B` bytes; the DOS arena starts at paragraph `0200h` and contains `B / 16` whole paragraphs. These examples use inclusive starts and exclusive ends:

| Successful total | Host bytes | Linear mapping | DOS arena and initial program block | Paragraphs | PSP:0002 (bytes) |
|---|---:|---|---|---:|---|
| 72 KiB (minimum) | 65,536 | `[02000h,12000h)` | `[0200h,1200h)` | 4,096 | `1200h` (`00 12`) |
| 256 KiB (fallback example) | 253,952 | `[02000h,40000h)` | `[0200h,4000h)` | 15,872 | `4000h` (`00 40`) |
| 640 KiB (maximum) | 647,168 | `[02000h,A0000h)` | `[0200h,A000h)` | 40,448 | `A000h` (`00 A0`) |

The CLI owns one pointer and its exact successful byte count until the run ends. Clear the owned allocation before loading the image, not through an oversized logical borrow. Build `GuestMemory` with actual capacity and mapped length, never the requested maximum. Release the original pair exactly once on every exit after acquisition, including read, setup, execution and output failures. DOS ownership changes never release host memory.

`com_run` passes `arena_bytes` to `com_start` separately from the image size and map. A caller may map guards before and after the arena. Startup checks the full COM window, then requires a whole number of paragraphs between 65,536 and 647,168 bytes before narrowing or adding. `dos_program_end` validates the partition, mapped endpoints, 20-bit map and word-sized end before startup changes guest bytes or publishes CPU or block state. Initially there is one program record owned by `0200h` and no free run.

CS=DS=ES=SS=`0200h`, IP=`0100h`, SP=`FFFEh`, FLAGS=`0202h`. Preserve the PSP stub, 126-byte tail with CR, checked 65,279-byte read including the probe, 1–65,278-byte image gate, MZ/ZM rejection and zero return word. Continue to initialise only the COM window around the image in `com_start`. Keep [checked translation](guest-memory.md#one-translation-for-every-access), whole-segment execution, fault order and the shared execution budget. Extra RAM neither permits a word at offset `FFFFh` nor lets today's instructions change segments.

## Allocation under pressure

[ram_acquire](../../src/ram.c) accepts numeric [RamSettings and a RamAdapter](../../include/ram.h). It returns one owned `HostAllocation` for the caller to release through the same adapter, or `{NULL, 0}` for invalid settings or exhaustion. Both backing and reserve must fit `size_t` and a 32-bit byte count, even on POSIX. The largest representable reserve on the supported targets is 4,194,303 KiB.

Each platform exports `host_ram`. Its `try_alloc` makes **one attempt in one class**, leaving all retries to the policy. Both adapters release through `host_free`.

- [POSIX](../../src/platform/posix.c) supports only `RAM_ANY` (one `malloc`) and has no total-free query. A direct Fast request fails without calling `malloc`.
- [Amiga](../../src/platform/amiga.c) passes `MEMF_FAST` or `MEMF_ANY` to `AllocMem` for the requested byte count. Fast support means Exec can accept that flag, not that Fast RAM is installed. The former same-size Fast-to-Any wrapper is retired; it would preempt smaller Fast candidates.

1. For each permitted memory class, start at `MaxRAM`. After a failed or ineligible candidate, subtract 32 KiB or stop at `MinRAM` if closer. Consider the exact minimum once per pass. Stop at the first eligible success.
2. With defaults, the **backing** sizes in KiB are `632, 600, …, 120, 88, 64`: at most 19 candidates per pass, 38 across Fast then Any. `MEMF_ANY` allows any class, not just Chip. For example, if 248 KiB is the largest eligible Fast candidate, take it even if 504 KiB of Chip RAM would fit. The resulting launch word is `4000h`, not `A000h`.
3. For a nonzero Amiga reserve, query total free bytes with `AvailMem(MEMF_ANY)` before attempting allocation. Require `free >= reserve` and `bytes <= free − reserve` in bytes. Recheck after success; if below reserve, release that candidate immediately and continue. A fragmented host can reject an apparently affordable request. Total headroom does not guarantee free Chip RAM or a contiguous block. With reserve zero, skip the queries.
4. If no candidate qualifies, fail before reading the guest image, with status 10 and an actionable diagnostic. Do not silently drop the reserve or the minimum. Successful fallback must not add output to the guest stream.

On a Chip-only A500 the Fast pass cannot succeed. The default minimum needs 64 KiB contiguous and, with the default reserve, at least 192 KiB free at the precheck. This is a policy threshold, not a measured Workbench budget or a guarantee of success.

## Optional host settings

[ram_config_parse](../../include/ram_config.h) takes a read-only byte span and a non-null `RamSettings` destination. It neither opens files nor allocates RAM. Empty input (including `NULL` with length zero) yields the [built-in defaults](../decisions/0009-configurable-conventional-ram.md#host-policy). Each parse starts from `ram_defaults`, so omitted keys never inherit previous overrides.

### Grammar

- At most **1,024 raw bytes**, counting comments and line endings. No terminator is needed or allowed. Oversized lengths fail before reading any bytes. Only printable ASCII, horizontal tab, LF and CRLF are valid, even in comments. Reject NUL, bare CR, DEL and non-ASCII bytes. Line endings may be mixed and the final newline is optional.
- Ignore blank lines and lines whose first non-space, non-tab byte is `#`. Otherwise require one `key=value` per line. Spaces and tabs may surround the key and value. No inline comments, sections, unknown keys or repeated keys, even with the same value. Spelling and case are exact.
- `MinRAM` and `MaxRAM` are conventional totals, `72 <= MinRAM <= MaxRAM <= 640`. Equal and off-step bounds are valid. `SystemReserve` is independent, from 0 (disabled) through 4,194,303 KiB on supported targets. Use decimal digits only: leading zeroes are decimal, not octal. No signs, prefixes or unit suffixes. `PreferFastRAM` takes `Yes` or `No`. Both platforms validate and retain all four settings.

[Parsing](../../src/ram_config.c) checks for 32-bit overflow before each decimal multiply and add. Once all lines parse, the same `ram_validate` used by `ram_acquire` checks the completed settings. Only a successful parse publishes them and returns `{NULL, 0}`. No input pointer is retained. The allocator alone subtracts 8 KiB, scales to bytes and applies the fallback policy.

Errors return a static reason and one-based physical line, counting blanks and comments and treating CRLF as one break. Size and invalid pointer errors use line zero. A duplicate points to the repeated assignment. Range checks follow syntax checks: report the offending bound, the later assignment for reversed bounds, or the `SystemReserve` line for an unrepresentable reserve. The caller supplies the path and prints any diagnostic.

### Discovery

After usage and tail validation, the CLI calls [host_read_config](../../include/host.h) once. It supplies a static `RAM_CONFIG_MAX + 1` byte buffer to keep the 1,025-byte probe off the 68000 stack. A null path means absent or skipped; otherwise the result contains the diagnostic location and either the actual byte count or `-1` for a read failure. The program reader retains its separate `-1` failure contract. No command argument, working directory, executable or guest file selects the settings location.

- POSIX: only `$HOME/.config/alude/ALUDE.cfg`, skipping unset, empty and relative homes. Reject paths that do not fit `PATH_MAX` including the terminator without opening a truncated path. Only `ENOENT` means missing, including missing parents. Read binary bytes with `fread` and check both the stream error and close result.
- AmigaOS: only `S:ALUDE.cfg`. Check `IoErr()` immediately on failed `Open`. Some DOS implementations (observed in vamos) report `ERROR_OBJECT_NOT_FOUND` even for directories. In that case confirm absence with `Lock` for reading. Release a successful lock and report an unreadable object; only a second not-found means missing. On success loop `Read` through short reads to EOF, error or capacity and `Close` the file.

Missing or skipped settings use `ram_defaults` without creating files. Parse a present file once, including any extra probe byte. A read or parse error returns 10 before guest allocation, with `ALUDE: location:line: reason` (omit `:line` for a whole-file error). Never use a prefix or recover with partial settings. Success adds nothing to guest output.

## Review sequence

The fixed CLI was retained through step 5. Step 6 replaced it without adding a second execution mode.

1. **Explicit allocation ownership — complete.** The [recording host](../../tests/ownership.c) checks the real CLI's acquisition, image borrow, I/O and release across success and failure paths. [Adapter tests](../../tests/host_alloc.c) use 70,001 bytes to distinguish the supplied size from the COM segment size. They record POSIX calls and Exec flags, pointer and byte counts without relying on vamos to check placement or release size.
2. **Portable sizing and fallback — complete.** The same [recording adapter tests](../../tests/ram.c) on host and 68000 cover inclusive limits, overflow, exact and off-step minima, pass order, disabled preference, fragmented failures, reserve equality, underflow and post-allocation release.
3. **Platform adapters — complete.** [Recording OS calls](../../tests/host_alloc.c) check the adapters directly and through `ram_acquire`. A failed 98,304-byte Fast request leads to a 65,536-byte Fast request, not Any. A separate Any pass releases a block one byte short of the required headroom before retrying. These tests check Exec flags, snapshots and release sizes, not physical placement.
4. **Expanded startup — complete.** [Host and 68000 COM tests](../../tests/com.c) cover the table above, displaced arenas, untouched guards and extra RAM, rejection without mutation, aliases, truncation and unchanged stack, image and tail limits. The [recording host](../../tests/ownership.c) supplies dirty allocations and checks for zeroes before loading. The [guest probe](../../tests/fixtures/psp.asm) emits `00 12` at the minimum on host and vamos.
5. **Parser — complete.** [Public parser tests](../../tests/ram_config.c) run in `make test` and `make test-amiga`. They check raw spans, defaults, grammar, numeric limits, line diagnostics and failure without mutation. The grammar is unchanged at integration.
6. **CLI integration — complete.** [CLI tests](../../tests/cli.sh) isolate POSIX `HOME` and vamos `S:`. Both verify missing and empty settings at 640 KiB with sufficient memory, partial and complete overrides, binary boundaries, unreadable and malformed files, argument precedence and all prior probes. The [recording host](../../tests/ownership.c) verifies silent fallback from 288 to 256 KiB, rejection one byte below the configured minimum backing, and exact cleanup across exits. Both [Kickstart profiles](../../tests/kick13.sh) run ten finite fixtures with no file and a separate 73 KiB PSP probe on fresh drives. `1240h` cannot result from default fallback.

Banked memory, low-memory structures, guest MCBs, INT 21h/AH=48h, 49h and 4Ah, the environment and real application acceptance remain outside 2I.
