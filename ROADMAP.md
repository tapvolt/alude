# Roadmap

**Microsoft MS-DOS 2.0 — [MORE](docs/research/msdos-2.md#redirected-more-comparison), [SORT](docs/research/msdos-2.md#redirected-sort-comparison) and [FIND](docs/research/msdos-2.md#redirected-find-comparison) verified on redirected inputs, including [FIND at the 4 KiB boundary](docs/research/msdos-2.md#find-at-a-4-kib-boundary).**

## Phase 0 — foundations

- [x] Local Git repository, [candidate review](docs/research/engines.md), [interpreter decision](docs/decisions/0001-reference-engine.md), host and pinned cross-build paths, local regression suite.
- [ ] Run the authored GitHub Actions workflow on Linux when publishing is approved. Choose a project licence and review linked runtime terms before distribution.

## Phase 1 — first COM slice

- [x] NASM HELLO.COM, bounded COM loading, immediate moves and DOS output/termination on arm64 macOS. Host CPU/CLI tests also passed under AddressSanitizer and UndefinedBehaviorSanitizer.
- [x] 68000 native Hunk; CPU and CLI regression suite passed in vamos. FS-UAE 3.1.66 A500 profile (1 MiB Chip, 8 MiB Fast, no FPU/MMU) ran the CLI smoke test using Kickstart 1.3 rev 34.5. The two redirected runs produced the exact 18 bytes including CRLF. This tests the ROM CLI, not a full Workbench installation.
- [x] Same Kickstart test passed with 512 KiB Chip RAM, no slow or Fast RAM, exercising the allocation fallback.
- [x] Bounded Phase 1B interpreter: checked bytewise guest memory, execution budget, PSP `RET` termination, stack/calls, arithmetic flags, ModR/M register and 8086 addressing forms, branches/loops, and INT 21h/AH=02h. Original RET, COUNT, ALPHABET, SUM, CALL, FLAGS and LOOP fixtures cover the supported vertical slice; exact coverage and intentional word-boundary behaviour are documented in `docs/architecture/instruction-coverage.md`.

## Phase 1C — validation and 8086 hardening

- [x] Replay 27 [MIT-licensed AMD D8088 cases](docs/research/engines.md#test-only-data-singlesteptests8088) on host and 68000 vamos. Corrected `PUSH SP` to store the decremented value.
- [x] Exercise arithmetic flag edges, all 256 ModR/M bytes and truncated decodes, all short conditions, loop variants, wrapping branches and stack limits. Reject cross-boundary word fetches and prevent rejected targets from committing stack or CX changes.
- [x] Add `LEA r16,m` for `TRIM.COM`. Host and vamos CPU/CLI suites passed. FS-UAE A500 with Kickstart 1.3 rev 34.5 passed eight finite CLI fixtures with 1 MiB Chip + 8 MiB Fast and with 512 KiB Chip only.
- [x] The user confirmed the Phase 1C build works on their physical A500. Accelerator, ROM, memory and commands were not specified; this is not evidence of stock or ACA500+ coverage, a full suite pass or performance.

## Phase 2A — COM arguments

- [x] Pass a [bounded PSP command tail](docs/architecture/runtime.md#psp-command-tail) to COM utilities. `ARGS.COM` displays it using the existing 8086 and DOS subset. Host and 68000 vamos CPU/CLI tests passed, including guest checks of the count, separators, CR and intact entry byte, and CLI rejection at 127 bytes.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed all nine finite deployed CLI fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. `ARGS.COM` covered `alpha beta` and `"a  b" "" end` with exact redirected CRLF output. The ROM tests do not run the CPU suite or probe long shell lines.
- [ ] Check `ARGS.COM` on a [physical A500](README.md#amiga-68000). Record the command, output, return to Shell and machine configuration.

## Phase 2B — counted stdout

- [x] `WRITE.COM` writes the command tail payload in one [INT 21h/AH=40h stdout call](docs/architecture/runtime.md#counted-stdout), then writes CRLF. Host CPU/CLI tests passed normally and under ASan+UBSan. The 68000 CPU/CLI suites passed under vamos with replacement OS calls. CLI coverage includes binary data, full-width handles, AX/CF results and segment limits. The host suite also checks a failed stdout write.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed all ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Redirected `WRITE.COM alpha beta` produced exactly `alpha beta` plus CRLF. These are ROM smoke tests, not CPU suites or hardware results.
- [ ] Run `DF1:ALUDE DF1:WRITE.COM alpha beta` on a [physical A500](README.md#amiga-68000), substituting the actual mount. Record configuration, output and return to Shell.

## Phase 2C — FreeDOS FIND compatibility investigation

- [x] [Static report and proposed sequence](docs/research/freedos-find.md) for FreeDOS 1.4 `find` 3.0b LFN, package `20260218.6`. The packed `BIN/FIND.COM` passed the format gate but the first predicted unsupported opcode in Phase 2C was `STD` at `0114h`, before any DOS call. FIND was not run; no upstream assets imported.

## Phase 2D — bounded directional byte copies

- [x] `STD`, `CLD`, `MOVSB` and `REP MOVSB` in the fixed COM segment with [per-byte repeat accounting](docs/decisions/0006-repeat-budget.md). Host CPU/CLI tests passed normally and under ASan+UBSan, and 68000 CPU/CLI tests passed in vamos with replacement OS calls. The original [copy probe](tests/fixtures/test-copy.asm) returned 0 and produced `AABCDE` and `AAAAAA` with CRLF. Synthetic backward overlap at the Phase 2C offsets ended at SI=`0100h`, DI=`17DFh`, CX=0.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: the ten finite deployed fixtures passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither ROM profile runs the copy probe or CPU suite. No new physical hardware results.

## Phase 2E — whole-segment execution

- [x] [Decision 0007](docs/decisions/0007-whole-segment-execution.md): fetch, fall-through and near transfers use the full 64 KiB mapping, not file length. CPU tests exercise modified instructions, PSP and zero-filled bytes, word limits, fault ordering and budgets.
- [x] The original [relocation probe](tests/fixtures/test-relocate.asm) copied code to `3579h`, verified the return IP, wrote `Relocated` plus CRLF and exited with status 0. Host CPU/CLI tests passed normally and under ASan+UBSan; 68000 CPU/CLI tests passed in vamos with replacement OS calls.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed the ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither ROM profile runs the relocation probe or CPU suite. No new physical hardware results.

## Phase 2F — register exchange

- [x] Register-only `XCHG` (`86`/`87` with `mod=11b`, `90`–`97` including NOP). CPU tests cover all 136 encodings. With synthetic post-copy values, `87 F7` leaves SI=`17DFh`, DI=`0100h`, CX=0 and flags unchanged; `SUB SI,-38h` then gives SI=`1817h`. Phase 2F excluded memory forms and `LOCK`. Phase 2J Step 25 adds unprefixed word memory exchange.
- [x] The [exchange probe](tests/fixtures/test-xchg.asm) printed `XCHG OK` plus CRLF and returned 0. Host CPU/CLI suites passed normally and under ASan+UBSan; 68000 CPU/CLI suites passed in vamos with replacement OS calls.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed the ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the exchange probe or CPU suite. No new physical hardware results.

## Phase 2G — unpacking

- [x] Bare [directional loads](docs/architecture/runtime.md#directional-loads): `LODSB` (`AC`) into AL and `LODSW` (`AD`) into AX. CPU tests cover odd words, both directions, register and flag preservation, SI and IP wrap, budgets and failed reads. Repeated loads remain unsupported. Phase 2J Step 13 adds the ES override for `LODSB` only.
- [x] The [load probe](tests/fixtures/test-lods.asm) printed `LODS OK` plus CRLF and returned 0. Host CPU/CLI suites passed normally and under ASan+UBSan; 68000 CPU/CLI suites passed in vamos with replacement OS calls.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed the ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the load probe or CPU suite. No new physical hardware results.
- [x] [16-bit register `ADC`](docs/architecture/runtime.md#add-with-carry): `11 /r` and `83 /2 ib` with `mod=11b` only. CPU tests cover all register pairs and immediate destinations, incoming and outgoing carry, arithmetic flags and rejection of memory forms after full decode.
- [x] The [ADC probe](tests/fixtures/test-adc.asm) printed `ADC OK` plus CRLF and returned 0. Host CPU/CLI suites passed normally and under ASan+UBSan; 68000 CPU/CLI suites passed in vamos with replacement OS calls.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed the ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the ADC probe or CPU suite. No new physical hardware results.
- [x] [Register-only `NOT r16`](docs/architecture/runtime.md#register-complement) (`F7 /2`, `mod=11b`), including `F7 D0` from the [static trace](docs/research/freedos-find.md#load-and-unpack). CPU tests cover all eight registers, full FLAGS preservation, IP wrap, budgets and fault ordering. Byte and memory forms remain unsupported.
- [x] The [NOT probe](tests/fixtures/test-not.asm) printed `NOT OK` plus CRLF and returned 0. `ndisasm` confirmed `F7 D0` at `0108h` and `0117h`. Host CPU/CLI suites passed normally and under ASan+UBSan; 68000 CPU/CLI suites passed in vamos with replacement OS calls.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed the ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the NOT probe or CPU suite. No new physical hardware results.
- [x] The [synthetic unpacking probe](tests/fixtures/test-unpack.asm) relocated itself and its input to `3579h`, replaced the entry at `0100h`, fixed a near `CALL` to `0104h` and expanded `AB` with a four-byte overlapping copy. The rewritten code printed `ABABAB` plus CRLF and returned 0 via the PSP. Host CPU/CLI suites passed normally and under ASan+UBSan; 68000 CPU/CLI suites passed in vamos with replacement OS calls. This does not establish real unpacker compatibility or budget fit. FIND is still unsupported and has not been run.
  - FS-UAE A500 with Kickstart 1.3 rev 34.5 passed the ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the unpacking probe or CPU suite. No new physical hardware results.

## Phase 2H — guest memory

- [x] **Step 1:** [Checked guest memory](docs/decisions/0008-guest-memory.md) and CLI image read. The CLI borrows 65,279 bytes at `1000:0100` including the oversize probe. The same 64 KiB allocation goes to `com_run`; no new guest operations.
- [x] Memory, CPU and CLI suites passed on the host normally and under ASan+UBSan, and in 68000 vamos with replacement OS calls. Coverage includes the 27 selected 8088 captures, one-byte `RET`, both MZ/ZM signatures, image size limits and all test-only probes. Synthetic unpacking still returned 0 with `ABABAB` plus CRLF. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures passed with 1 MiB Chip + 8 MiB Fast and with 512 KiB Chip only. Neither profile runs the memory or CPU suite or the probes. No new physical hardware results.
- [x] **Step 2:** COM startup and returning DOS output calls use the same checked map as the CLI. [COM tests](tests/com.c) cover the PSP at a nonzero backing index, unchanged state on setup failure, distinct DS, short buffers, offset limits and host failures. A temporary adapter supplied the offset-only interpreter with a checked 64 KiB PSP window until step 3.
- [x] Memory, COM, CPU and CLI suites passed on the host normally and under ASan+UBSan and in 68000 vamos with replacement OS calls. All 27 selected 8088 captures and all probes passed, including synthetic unpacking (`ABABAB` plus CRLF, status 0). FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed with 1 MiB Chip + 8 MiB Fast and with 512 KiB Chip only. These are ROM smoke tests, not unit suites, probes or physical hardware results.
- [x] **Step 3:** [CPU routing](docs/architecture/guest-memory.md#access-and-commit-order). Fetch, near targets, data, stack and string instructions use logical addresses on the same `GuestMemory` as the loader and DOS. Removed the temporary adapter. Distinct-segment tests check routing, truncation, fault ordering and state preservation. The COM allocation remains 64 KiB.
- [x] Memory, COM, CPU and CLI suites passed on the host normally and under ASan+UBSan and in 68000 vamos with replacement OS calls. All 256 ModR/M decodes, 27 selected 8088 captures and CLI probes passed, including synthetic unpacking (`ABABAB` plus CRLF, status 0). FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed with 1 MiB Chip + 8 MiB Fast and with 512 KiB Chip only. Neither ROM profile runs the unit suites or probes. No new physical hardware results.
- [x] **Step 4:** [CPU regressions](tests/cpu.c) cover overlapping copies through distinct segments, execution of a guest-modified opcode through a CS alias, later source and destination faults, budget reuse after INT, and empty and exact repeats. No runtime changes were needed.
- [x] Memory, COM, CPU and CLI suites passed on the host normally and under ASan+UBSan and in 68000 vamos with replacement OS calls. All 256 ModR/M decodes, 27 selected 8088 captures, CLI probes and the Hunk header check passed. Synthetic unpacking returned 0 with `ABABAB` plus CRLF. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed with 1 MiB Chip + 8 MiB Fast and with 512 KiB Chip only. Neither ROM profile runs the unit suites or probes. No new physical hardware results.
- [x] **Step 5:** [DOS block accounting](docs/architecture/guest-memory.md#dos-accounting-not-protection). A per-run program record supplies PSP:0002 (`2000h`). [Synthetic partitions](tests/dos_blocks.c) exercise first fit, resizing, coalescing, ownership, limits and unchanged state on failure. No additional RAM, guest headers or allocator calls.
- [x] Memory, DOS block, COM, CPU and CLI suites passed on the host normally and under ASan+UBSan and in 68000 vamos with replacement OS calls. All 256 ModR/M decodes, 27 selected 8088 captures, CLI probes and the Hunk header check passed. Synthetic unpacking returned 0 with `ABABAB` plus CRLF. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed with 1 MiB Chip + 8 MiB Fast and with 512 KiB Chip only. Neither profile runs the unit suites or probes. No new physical hardware results.

## Phase 2I — configurable conventional RAM

- [x] **Step 1:** [Explicit allocation ownership](docs/architecture/runtime.md#host-allocation). The CLI requests 65,536 bytes and releases the original pointer and byte count once on every exit after acquisition. No change to the PSP, DOS arena, Fast/Any order or CLI. No configuration lookup.
- [x] Host tests passed normally and under ASan+UBSan, including [CLI ownership and failure paths](tests/ownership.c). [Adapter tests](tests/host_alloc.c) recorded 70,001-byte requests on POSIX and 68000, including Exec flags and matching `FreeMem` sizes. The 68000 vamos suite and Hunk header check passed. Host and vamos CLI probes included synthetic unpacking (`ABABAB` plus CRLF, status 0).
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed with 1 MiB Chip + 8 MiB Fast and with 512 KiB Chip only. These are ROM smoke tests, not unit suites, probes or physical hardware results.
- [x] **Step 2:** [Portable sizing and fallback](docs/architecture/conventional-ram.md#allocation-under-pressure) for 64–632 KiB of contiguous backing above 8 KiB of unmapped low addresses. [Recording adapter tests](tests/ram.c) cover numeric limits, all 38 default Fast/Any candidates, fragmentation, reserve checks and exact release before retry. The CLI still requests a fixed 64 KiB.
- [x] Host suites passed normally and under ASan+UBSan. The 68000 vamos suites and Hunk header check passed. Host and vamos CLI probes included synthetic unpacking (`ABABAB` plus CRLF, status 0). The policy tests simulate memory pressure; they do not verify real Exec placement.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. These exercise the unchanged CLI, not the policy. No new physical hardware results.
- [x] **Step 3:** [Platform adapters](docs/architecture/conventional-ram.md#allocation-under-pressure) provide one exact allocation attempt per request. [Recording OS calls](tests/host_alloc.c) verify POSIX Any-only allocation, Exec Fast and Any flags, exact releases and `AvailMem(MEMF_ANY)` byte counts. With `ram_acquire`, a smaller Fast request precedes Any and a failed reserve recheck releases the block before retry. The CLI still requests a fixed 64 KiB without querying free memory.
- [x] Host suites passed normally and under ASan+UBSan. The 68000 vamos suites and Hunk header check passed. Host and vamos CLI probes included synthetic unpacking (`ABABAB` plus CRLF, status 0). The adapter tests substitute OS calls; they do not measure actual placement.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. These are fixed-size CLI regressions, not policy or physical hardware tests.
- [x] **Step 4:** [Expanded COM startup](docs/architecture/conventional-ram.md#from-a-successful-allocation-to-a-dos-program). The PSP is now `0200h`. The CLI still requests 65,536 bytes, clears the owned allocation before reading and passes its size separately from the image length. One program block covers the arena. [Startup tests](tests/com.c) verify launch words `1200h`, `4000h` and `A000h` with controlled backing, guards, aliases and unchanged state on rejection. The sizing policy remains test-only.
- [x] Host suites passed normally and under ASan+UBSan, including the recording host's pre-read and exact release checks. The 68000 vamos suites and Hunk header check passed. Host and vamos CLI probes verified the initial PSP:0002 bytes `00 12` and synthetic unpacking (`ABABAB` plus CRLF, status 0).
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. These smoke tests use the fixed CLI, not the expanded startup tests or probes. No new physical hardware results.
- [x] **Step 5:** [Bounded settings parser](docs/architecture/conventional-ram.md#optional-host-settings) without file discovery. [Parser tests](tests/ram_config.c) cover independent defaults, case-sensitive assignments, comments, LF/CRLF, the 1,024-byte boundary, decimal overflow, shared policy limits, line diagnostics and unchanged output on error. The CLI still opens only the program and requests 65,536 bytes.
- [x] Host suites passed normally and under ASan+UBSan. The 68000 vamos suites with replacement OS calls and the Hunk header check passed. Host and vamos CLI probes verified PSP:0002 bytes `00 12` and synthetic unpacking (`ABABAB` plus CRLF, status 0).
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite CLI fixtures passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. These exercise the fixed CLI, not the parser. No new physical hardware results.
- [x] **Step 6:** [CLI integration and isolated discovery](docs/architecture/conventional-ram.md#discovery). After argument validation both CLIs read optional host settings, acquire contiguous backing through the portable policy and launch using the actual allocation. Invalid settings or exhaustion stop before opening the program. The recording host verified silent fallback from 288 to 256 KiB, minimum failure, exact clearing and release.
- [x] Host suites passed normally and under ASan+UBSan. The 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites checked `00 A0` with no file and sufficient memory, configured `00 12` and `00 40`, diagnostics including the 1,025th byte and synthetic unpacking (`ABABAB` plus CRLF, status 0).
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: all ten finite fixtures passed without settings on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Separate fresh drives with `S:ALUDE.cfg` requiring 73 KiB produced `40 12` at PSP:0002 on both profiles. No measurement of actual Fast placement or default fallback size. No new physical hardware results.
- [x] Reviewed the implementation at `d88d5ee` against [decision 0009](docs/decisions/0009-configurable-conventional-ram.md) and the [RAM contract](docs/architecture/conventional-ram.md). No blockers found in settings discovery and validation, fallback and reserve checks, allocation lifetime or launch bounds. Host and 68000 vamos suites passed.

## Phase 2J — DOS startup

- [x] **Step 1:** [Read segment registers](docs/architecture/runtime.md#reading-segment-registers) with `MOV r/m16,Sreg` (`8C /r`), including `MOV DX,CS` at the [decoded startup entry](docs/research/freedos-find.md#turbo-c-before-and-after-main). CPU tests cover all 32 register forms, odd DS/SS stores, IP wrap, truncation and fault ordering. This step did not add segment loads or overrides.
- [x] Host tests passed normally and under ASan+UBSan. The 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [segment probe](tests/fixtures/test-segments.asm): CS=DS=ES=SS=`0200h` with PSP:0002=`1200h` or `A000h` at 72 or 640 KiB. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the segment probe or CPU suite. No new physical hardware results.
- [x] **Step 2:** [CS word stores](docs/architecture/runtime.md#cs-word-stores) (`2E 89 /r`, memory only). CPU tests distinguish CS from DS and BP-based SS and check one-instruction scope, odd words, IP wrap, budgets, truncated encodings, rejected forms and unchanged state on faults.
- [x] Host suites passed normally and under ASan+UBSan. The 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [CS store probe](tests/fixtures/test-cs-store.asm) (`CS OK` plus CRLF, status 0). Its store at `0102h` rewrites an immediate at `0109h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the CS store probe or CPU suite. No new physical hardware results.
- [x] **Step 3:** [DOS version reporting](docs/decisions/0010-dos-version.md). INT 21h/AH=30h returns AX=`1E03h` (DOS 3.30), BX=CX=0 for every incoming AL. COM tests check preserved DX, other registers and FLAGS, no output and exhaustion immediately after a query spends the last budget unit.
- [x] Host suites passed normally and under ASan+UBSan. The 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [version probe](tests/fixtures/test-version.asm) (`DOS 3.30` plus CRLF, status 0) and the IP and AH of an unsupported call after a query. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the version probe or CPU suite. No new physical hardware results.
- [x] **Step 4:** [DOS environment and program path](docs/decisions/0011-dos-environment.md). PSP:002Ch points to `01FFh`, one auxiliary paragraph containing an empty variable list and `C:\APP.COM`. The [layout](docs/architecture/conventional-ram.md#from-a-successful-allocation-to-a-dos-program) preserves the full COM window and program end at all sizes. Allocation, reserve checks and release include the extra 16 bytes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites checked `FF 01` and the unchanged launch words at 72, 73, 256 and 640 KiB. COM tests followed the pointer with checked reads, verified fresh environment bytes, maximum image and tail together at minimum RAM and unchanged state on rejection. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP:0002 check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile checks the environment bytes or runs the segment probe. No new physical hardware results.
- [x] **Step 5:** [Load DS and ES](docs/decisions/0012-data-segment-loads.md) with unprefixed `8E /r` from a register or checked word. CPU tests cover all 64 register encodings, old DS and BP-based SS sources, aliases, budget and fault ordering. This step excluded CS and SS loads. Step 30 adds SS.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [environment probe](tests/fixtures/test-environment.asm) followed PSP:002Ch and printed `C:\APP.COM` plus CRLF at 72 and 640 KiB. COM tests checked access above the COM window at 72 and 73 KiB. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP:0002 check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the environment probe or CPU suite. No new physical hardware results.
- [x] **Step 6:** [Direct AX moves](docs/architecture/runtime.md#direct-ax-moves) through DS (`A3` store and `A1` load). CPU tests cover odd offsets, distinct segments, IP wrap, modified code, budget, truncation and atomic word faults. See Phase 2P for subsequent byte and ES forms.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [direct AX probe](tests/fixtures/test-moffs.asm) printed `AX OK` plus CRLF and returned 0. `ndisasm` confirmed `A3` at `0115h` and `A1` at `0118h` and `0122h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP:0002 check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the direct AX probe or CPU suite. No new physical hardware results.
- [x] **Step 7:** [Save and restore DS](docs/architecture/runtime.md#saving-and-restoring-ds) with `PUSH DS` (`1E`) and `POP DS` (`1F`), seen at `0240h` and `0281h` in the [static DOS startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main). CPU tests cover distinct segments, odd SS words, SP and IP wrap, budgets, atomic faults and an unmapped DS that faults only on later use.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [DS stack probe](tests/fixtures/test-ds-stack.asm) printed `DS STACK OK` plus CRLF and returned 0 via the PSP. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP:0002 check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the DS stack probe or CPU suite. No new physical hardware results.
- [x] **Step 8:** [Get Interrupt Vector](docs/decisions/0013-guest-interrupt-vectors.md) (INT 21h/AH=35h). AL selects one of 256 implicit defaults, ES:BX=`F000:00nn` for vector `nn`. COM tests check register and FLAGS preservation, repeated queries across fresh runs, unchanged guest bytes, no output and exact budget exhaustion. No low-memory mapping or handler dispatch.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [vector probe](tests/fixtures/test-vectors.asm) checked all 256 results, printed `VECTORS OK` plus CRLF and returned 0 via the PSP. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP:0002 check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the vector probe or unit suites. No new physical hardware results.
- [x] **Step 9:** [Set Interrupt Vector](docs/decisions/0014-vector-storage.md) (INT 21h/AH=25h). AH=35h returns the exact DS:DX saved for AL in this run. COM tests fill all 256 slots, check replacement and restoration, unchanged registers and FLAGS, interception, exact budgets and fresh defaults after termination, faults and exhaustion. The CLI reuses its settings workspace without changing guest RAM or the launch layout.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [set-vector probe](tests/fixtures/test-set-vectors.asm) printed `SET VECTORS OK` plus CRLF and returned 0 via the PSP. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP:0002 check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the vector probes or unit suites. No new physical hardware results.
- [x] **Step 10:** [LES r16,m16:16](docs/architecture/runtime.md#loading-an-offset-and-a-data-segment) (`C4 /r`), seen at [startup `012Dh`](docs/research/freedos-find.md#turbo-c-before-and-after-main). Read all four bytes through the original DS or BP-based SS before changing either destination. CPU tests cover all 256 ModR/M bytes, offset limits, truncated fetches, atomic faults and later `MOVSB` accesses.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [LES probe](tests/fixtures/test-les.asm) printed `LES OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `C4 3E 3F 01` at `0108h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the LES probe or unit suites. No new physical hardware results.
- [x] **Step 11:** [LDS r16,m16:16](docs/architecture/runtime.md#loading-an-offset-and-a-data-segment) (`C5 /r`), used to restore saved vectors in the [cleanup routine at `0283h`](docs/research/freedos-find.md#turbo-c-before-and-after-main). Shares the checked four-byte read with `LES`. CPU tests cover all 256 ModR/M bytes for each opcode, atomic faults and a subsequent `LODSB` through the new DS:SI.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [LDS probe](tests/fixtures/test-lds.asm) restored vector `06h`, printed `LDS OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `C5 16 69 01` at `012Eh`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the LES/LDS probes or unit suites. No new physical hardware results.
- [x] **Step 12:** [Register-only `NEG r16`](docs/architecture/runtime.md#register-negation) (`F7 /3`, `mod=11b`), including `NEG CX` (`F7 D9`) from the [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main). CPU tests cover all eight registers, subtraction flags, IP wrap, budgets and fault ordering. Byte, memory and prefixed forms remain unsupported.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [NEG probe](tests/fixtures/test-neg.asm) printed `NEG OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `F7 D9` at `0106h`, `0113h` and `0123h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the NEG probe or unit suites. No new physical hardware results.
- [x] **Step 13:** [ES:LODSB](docs/architecture/runtime.md#directional-loads) (`26 AC` at `19B4h` in the [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main)) reads one byte through ES:SI. CPU tests checked the next bare load uses DS, both directions, SI and IP wrap, budgets, fault ordering and all 255 followers unsupported at that step. Phase 2L adds two comparison followers.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [ES:LODSB probe](tests/fixtures/test-es-lodsb.asm) printed `ES LODSB OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `26 AC` at `010Eh` and bare `AC` at `011Ah`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the ES:LODSB probe or unit suites. No new physical hardware results.
- [x] **Step 14:** [Bare STOSB](docs/architecture/runtime.md#directional-byte-stores) (`AA` in the [startup parser](docs/research/freedos-find.md#turbo-c-before-and-after-main)) stores AL at ES:DI once, then adjusts DI according to DF. CPU tests cover both directions, DI and IP wrap, live ES, code aliases, budgets, fault ordering and rejection of `STOSW` and prefixed `STOSB`.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [STOSB probe](tests/fixtures/test-stosb.asm) printed `STOSB OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `AA` at `010Dh` and `0117h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the STOSB probe or unit suites. No new physical hardware results.
- [x] **Step 15:** [REP STOSB](docs/architecture/runtime.md#directional-byte-stores) (`F3 AA`) shares the [per-byte budget](docs/decisions/0006-repeat-budget.md) and partial progress rules of `REP MOVSB` without reading DS:SI or changing SI. CPU tests cover both directions, wrap, truncation, faults, resume, self-modifying code and a synthetic clear of `3568h`–`8235h` from the [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main).
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [REP STOSB probe](tests/fixtures/test-rep-stosb.asm) printed `REP STOSB OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `F3 AA` at `010Dh` and `013Dh`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the REP STOSB probe or unit suites. No new physical hardware results.
- [x] **Step 16:** [REPNE SCASB](docs/architecture/runtime.md#directional-byte-scans) (`F2 AE`), used within the environment scan at `0138h`–`0176h` in the [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main). Compare AL with each ES:DI byte until a match or CX exhaustion. CPU tests cover both directions, subtraction flags, wrap, invalid followers, [per-attempt limits](docs/decisions/0006-repeat-budget.md), faults and resume. Bare and word scans remain unsupported.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [REPNE SCASB probe](tests/fixtures/test-repne-scasb.asm) printed `REPNE SCASB OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `F2 AE` at `010Dh`, `0124h` and `0139h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the REPNE SCASB probe or unit suites. No new physical hardware results.
- [x] **Step 17:** Unprefixed [STC](docs/architecture/runtime.md#set-carry) (`F9`) sets only CF in one unit. CPU tests cover both carry inputs, preservation of all other FLAGS bits, IP wrap, budget and fetch boundaries, taken `JC`, untaken `JNC` and rejected forms. The [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists `F9` in the parser without an exact offset.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [STC probe](tests/fixtures/test-stc.asm) printed `STC OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `F9` at `0102h` and `0107h` and `83 D2 00` at `010Fh` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the STC probe or unit suites. No new physical hardware results.
- [x] **Step 18:** Unprefixed [POP m16](docs/architecture/runtime.md#popping-a-word-into-memory) (`8F /0`, memory only). Read the old SS:SP word, store it through DS or BP-based SS, then advance SP. CPU tests cover all 256 ModR/M bytes, overlaps, modified code, wrap, budgets, atomic faults and retry. The [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists memory POP in the parser without specifying an offset or addressing mode.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [memory POP probe](tests/fixtures/test-pop-mem.asm) printed `POP MEM OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `8F 06 6D 01` at `0109h` and `8F 46 00` at `012Ah` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the memory POP probe or unit suites. No new physical hardware results.
- [x] **Step 19:** Unprefixed [near indirect JMP r/m16](docs/architecture/runtime.md#near-indirect-jumps) (`FF /4`). Read an absolute offset from a register or checked word and validate the CS target byte before changing IP. CPU tests cover all 256 ModR/M bytes, segment selection, wrap, budgets, fault ordering and retry. The [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists this jump in the parser without an exact offset or addressing mode.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [indirect jump probe](tests/fixtures/test-jmp-indirect.asm) printed `JMP INDIRECT OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `FF E0` at `0108h`, `FF 26 77 01` at `0121h` and `FF 66 00` at `0134h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the indirect jump probe or unit suites. No new physical hardware results.
- [x] **Step 20:** Unprefixed [near indirect CALL r/m16](docs/architecture/runtime.md#near-indirect-calls) (`FF /2`). Read the absolute offset and check the CS target before pushing the fall-through IP. CPU tests cover all 256 `FF` ModR/M bytes, including the existing `/4` jumps, plus `CALL SP`, `RET`, overlaps, wrap, budgets, fault order and retry.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [indirect call probe](tests/fixtures/test-call-indirect.asm) printed `CALL INDIRECT OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `FF D0` at `0108h`, `FF 16 A3 01` at `0113h` and `FF 56 00` at `0129h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the indirect call probe or unit suites. No new physical hardware results.
- [x] **Step 21:** Unprefixed [PUSH CS](docs/architecture/runtime.md#saving-cs) (`0E`). Save CS through SS in one unit. A following near call pushes only IP. CPU tests cover distinct segments, odd words, wrap, budgets, atomic faults and retry, modified code and both words of the frame. “Indirect startup and time” in the [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) places the sequence with a call through `[355A]=02B0` within `01F2h`–`0219h`, not at an exact call site.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [PUSH CS probe](tests/fixtures/test-push-cs.asm) printed `PUSH CS OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `0E` at `0110h`, `FF D0` at `0111h` and `58` at `0113h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the PUSH CS probe or unit suites. No new physical hardware results.
- [x] **Step 22:** Unprefixed [same-CS RETF](docs/decisions/0015-same-cs-retf.md) (`CB` only). Check both SS words, require an exact CS match even for aliases, then check the target byte before advancing SP by four. CPU tests cover the three-instruction sequence, hand-built frames, wrap between words, fault precedence, retry, budgets and modified code. General far returns remain unsupported.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [RETF probe](tests/fixtures/test-retf.asm) printed `RETF OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `0E` at `010Fh`, `FF D0` at `0110h` and `CB` at `013Dh` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the RETF probe or unit suites. No new physical hardware results.
- [x] **Step 23:** Unprefixed [PUSH r/m16](docs/architecture/runtime.md#pushing-a-register-or-memory-word) (`FF /6`). Save the operand as data, including across overlapping aliases. The [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists pushes before the call to `02D8h` within `01F2h`–`0219h`, not exact sites, operands or a count. CPU tests cover all 256 `FF` ModR/M bytes, wrap, atomic faults, retry and modified code. [`FF F4` follows `54`](docs/decisions/0016-push-sp.md); only `54` has local hardware vectors.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [word push probe](tests/fixtures/test-push-rm.asm) printed `PUSH RM OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `FF 36 63 01` at `0107h` and `FF 76 00` at `0112h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the word push probe or unit suites. No new physical hardware results.
- [x] **Step 24:** Unprefixed [DEC m16](docs/architecture/runtime.md#decrementing-a-memory-word) (`FF /1`, memory only). Write the checked word before updating five flags, preserving carry even on borrow. CPU tests cover all 256 `FF` ModR/M bytes (120 accepted, 136 rejected), word edges, atomic faults, retry, wrap and modified code. The [static termination trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists a zero initial exit count and memory DEC, not the exact DEC site, address or runtime input. No local `FF /1` hardware captures.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [memory DEC probe](tests/fixtures/test-dec-mem.asm) printed `DEC MEM OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `FF 0E 65 01` at `0105h` and `FF 4E 00` at `0116h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the memory DEC probe or unit suites. No new physical hardware results.
- [x] **Step 25:** Unprefixed [word memory XCHG](docs/architecture/runtime.md#exchanging-a-register-and-memory) (`87 /r`). Store at the original effective address before replacing the register, preserving all FLAGS. CPU tests cover all 256 `87` ModR/M bytes (192 memory, 64 register), address-register overlap, atomic faults, retry, wrap, budgets and modified code. The [static allocator trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) identifies `XCHG AX,[2BB5h]`: the odd offset is the operand, not the instruction IP. Runtime values are unknown. No local memory `87` hardware captures.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [memory exchange probe](tests/fixtures/test-xchg-mem.asm) printed `XCHG MEM OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `87 06 6F 01` at `010Ah` and `87 6E 00` at `0126h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the memory exchange probe or unit suites. No new physical hardware results.
- [x] **Step 26:** [Fixed BIOS ticks](docs/decisions/0017-bios-ticks.md) for INT 1Ah/AH=00h. The [static startup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) identifies the query at decoded offset `01FFh`, not its result. Return CX:DX=`000C:0058` and AL=0 without a running clock. COM tests cover all incoming AL values, preserved FLAGS and registers, unchanged guest bytes, independent vector storage, nonzero AH diagnostics and exact exhaustion after a mixed DOS/BIOS loop.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [tick probe](tests/fixtures/test-bios-ticks.asm) printed `BIOS TICKS OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `CD 1A` at `0110h` and `0137h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the tick probe or unit suites. No new physical hardware results.
- [x] **Step 27:** [Program block resize](docs/decisions/0018-program-resize.md) via INT 21h/AH=4Ah. The [static trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) gives BX=`1000h` at decoded `01D6h` for a `1000h`-paragraph launch, not the BX calculation at larger sizes. Tested both the launch count and `1000h` (same size at 72 KiB, shrink by `8E00h` paragraphs at 640 KiB). COM tests check actual partition changes, contiguous regrowth, atomic failures, preserved guest bytes and exact budgets. No general guest allocator.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [resize probe](tests/fixtures/test-resize.asm) printed `RESIZE OK` plus CRLF and returned 0 via the PSP at 72, 73, 256 and 640 KiB. `ndisasm` confirmed the probe’s four resize calls at `0112h`, `0126h`, `0139h` and `014Ah`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the resize probe or unit suites. No new physical hardware results.
- [x] **Step 28:** Unprefixed [logical word shifts by CL](docs/decisions/0019-word-shifts-by-cl.md) (`D3 /4` SHL and `/5` SHR, registers only). The [block size and stack setup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists `D3` in `017Ah`–`01F0h`, not exact shift sites, forms or counts. CPU tests cover all 256 ModR/M bytes (16 accepted, 240 rejected), all CL values on every accepted form, FLAGS, wrap, budgets and fault ordering. No local `D3` hardware captures.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [synthetic shift probe](tests/fixtures/test-shift-cl.asm) printed `SHIFT CL OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `D3 E8` at `010Bh`, `D3 E3` at `011Ah` and `D3 E1` at `012Eh` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the shift probe or unit suites. No new physical hardware results.
- [x] **Step 29:** Unprefixed [guest `CLI`/`STI`](docs/decisions/0020-guest-interrupt-flag.md) clear/set only IF in one unit. The [stack setup trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists both in `017Ah`–`01F0h` without exact sites or observed FLAGS. CPU tests check IF directly, including across software interrupts and budget stops. Neither instruction delivers asynchronous interrupts, controls host interrupts or changes SS.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [synthetic probe](tests/fixtures/test-cli-sti.asm) printed `CLI STI OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `FA` at `010Dh`, `CD 21` at `010Eh` and `FB` at `0114h` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the CLI/STI probe or unit suites. No new physical hardware results.
- [x] **Step 30:** Unprefixed [MOV SS,r/m16](docs/decisions/0021-stack-segment-loads.md) (`8E /2`) loads SS without changing SP or FLAGS. The [static trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) reports SS=DS and SP=`0000h` in `017Ah`–`01F0h`, not an exact site or source. CPU tests cover all 256 `8E` ModR/M bytes (96 accepted, 160 rejected), old and new SS, budget stops, interrupts, stack faults and return frames. COM tests distinguish a push at `1200:0000` at 72 versus 73 KiB.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified the [synthetic stack switch](tests/fixtures/test-mov-ss.asm) printed `MOV SS OK` plus CRLF and returned 0 via the PSP. `ndisasm` confirmed `8E D2` at `0112h` and `8E 16 63 01` at `013Fh` in the probe. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the MOV SS probe or unit suites. No new physical hardware results.
- [x] **Step 31:** The [synthetic startup probe](tests/fixtures/test-startup.asm) requests `1000h` paragraphs, reloads SS from DS via SI, sets SP=0 and keeps a marker on the stack while filling and clearing `3568h`–`8235h`. It checks every byte after each pass, both guards and the marker, then restores the zero return word and entry SS:SP. The [static trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) does not establish the request at larger launches or the exact stack setup sequence.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified `STARTUP OK` plus CRLF and status 0 via the PSP at 72, 73, 256 and 640 KiB. `ndisasm` confirmed the probe’s resize interrupt at `0138h`, `MOV SS,SI` at `0162h` and `REP STOSB` at `0199h` and `01B6h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the startup probe or unit suites. No new physical hardware results.
- [x] **Step 32:** The [startup time probe](tests/fixtures/test-startup-time.asm) checks the IP and CS saved by `PUSH CS; CALL word [slot]`, SP restored by same-CS `RETF` and the intact frame after INT 1Ah/AH=00h. It saves DX then CX and checks `58 00 0C 00`, the call pointer and both sets of guards. The [static trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) identifies the query at decoded `01FFh`, not the live stack, tick values or storage layout.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP TIME OK` plus CRLF and status 0 via the PSP. `ndisasm` confirmed the probe’s memory call at `0114h`, `CB` at `0158h`, `CD 1A` at `012Ah` and tick stores at `015Eh` and `0162h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the startup time probe or unit suites. No new physical hardware results.
- [x] **Step 33:** The [startup arguments probe](tests/fixtures/test-startup-args.asm) checks a near return without saved CS, then two memory pushes and a second near call. It verifies both return IPs, argument order, caller cleanup and the guarded sources. The [static trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) lists the pointer slot `[355Eh]=02B7h` with near `RET` and `FF /6` pushes before the call to `02D8h`, not the argument count, operands, call encoding or cleanup convention.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP ARGS OK` plus CRLF and status 0 via the PSP. `ndisasm` confirmed the probe’s indirect call at `0111h`, memory pushes at `011Eh` and `0122h`, relative call at `0126h` and near returns at `015Dh`, `018Dh` and `01DBh`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the startup arguments probe or unit suites. No new physical hardware results.
- [x] **Step 34:** The [startup exit probe](tests/fixtures/test-startup-exit.asm) saves vectors `00h`, `04h`, `05h` and `06h`, replaces `00h` and checks the replacement. It decrements a guarded zero word to `FFFFh`, counts three near calls, restores all four pairs via `LDS` and checks them in the same run. The calls and status in CL are probe choices, not an ABI inferred from the [termination trace](docs/research/freedos-find.md#turbo-c-before-and-after-main).
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP EXIT OK` plus CRLF once per run and status 0 without arguments or 1 with `1`. `ndisasm` confirmed the probe’s memory `DEC` at `0183h`, indirect calls at `01A4h`, `01A8h` and `01ACh`, `LDS` at `01EAh` and INT 21h/AH=4Ch at `0248h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the startup probes or unit suites. No new physical hardware results.
- [x] **Step 35:** The [startup environment probe](tests/fixtures/test-startup-env.asm) follows PSP:002Ch, scans at most one paragraph for a double NUL, checks `01 00` and copies the name through its first NUL into a guarded buffer. The same routine finds `C:\APP.COM` at byte 4 and `DEMO` at byte 11 of a local two-variable record. The [static trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) identifies a scan and a later program-name read, not this algorithm or layout.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP ENV OK` plus CRLF once and status 0 via the PSP. Ten damaged copies each returned 2 silently on the host at both sizes. `ndisasm` confirmed the probe’s ES load at `010Eh`, scan at `0178h`, count reads at `018Eh` and `0194h` and copy at `01A5h`–`01A8h`. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the startup probes or unit suites. No new physical hardware results.
- [x] **Step 36:** The [startup tail probe](tests/fixtures/test-startup-tail.asm) reads the PSP count and exactly one trailing CR on valid input. It leaves the guarded buffer untouched for no arguments or builds one NUL-terminated argument from `Amiga` or 125 ASCII zeros. It checks the argument count, indices, all bytes and entry stack. `ndisasm` confirmed the count load at `0116h`, payload load/store at `013Ah`/`0140h`, CR read at `014Ch` and NUL store at `015Eh`. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP TAIL EMPTY OK`, `STARTUP TAIL ARG OK` and `STARTUP TAIL LIMIT OK`, each once with CRLF and status 0 via the PSP. `AmigX`, `Amiga OS` and one empty host argument returned 2 silently. Ten temporary damaged variants also returned 2 silently on the host at both sizes. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the startup probes or unit suites. No new physical hardware results.
- [x] **Step 37:** The [startup quotes probe](tests/fixtures/test-startup-quotes.asm) constructs and verifies `Amiga\0OS\0` or `Amiga OS\0` from the [counted tail](docs/research/freedos-find.md#tail-argv-and-shell-are-different-layers). Only literal `22h` bytes group the words. `ndisasm` confirmed the quote tests at `0135h` and `0140h`, guarded store at `0164h`, CR read at `0187h` and final NUL store at `0195h`. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTES TWO OK` for `Amiga OS` and `'Amiga OS'`, and `STARTUP QUOTES ONE OK` for `'"Amiga OS"'`, each once with CRLF and status 0 via the PSP. Both wrong-content cases, an extra word, a missing closing quote and 125 ASCII zeros returned 2 silently. Ten temporary corruptions per success path also returned 2 silently on the host at both sizes. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 38:** The [startup argv probe](tests/fixtures/test-startup-argv.asm) builds a guarded table of near offsets to copies of `C:\APP.COM` and `Amiga`, followed by a zero word. `ndisasm` confirmed the call at `01F3h`, table pointer load from `[BP+4]` at `024Eh` and offset loads at `0269h` and `0286h`. The callee checks the count, both strings and guards. The caller pops both arguments and checks the entry stack. The convention is synthetic. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP ARGV OK` plus CRLF once and status 0 via the PSP for `Amiga`. `AmigX`, no arguments, one empty argument, `Amiga OS` and 125 ASCII zeros returned 2 silently. At each size 22 temporary damaged variants also returned 2 silently on the host. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 39:** The [startup environment copy probe](tests/fixtures/test-startup-env-copy.asm) measures through the first double NUL within 16 bytes. The live list needs 2 bytes and the sample needs 9. With only 1 or 8 bytes available respectively, the near allocator leaves capacity and storage untouched. Both retries fit exactly in fresh buffers. The count and name stay out of both copies. `ndisasm` confirmed the scan at `01DFh`, allocator call at `01F9h`, capacity check at `0212h` and copy at `0205h`–`020Ah`. The convention is synthetic. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP ENV COPY OK` plus CRLF once and status 0 via the PSP, including rejection of a pair straddling the record limit. At each size 18 temporary damaged variants returned 2 silently on the host. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 40:** The [startup allocator probe](tests/fixtures/test-startup-alloc.asm) fills one eight-byte pool through the old offsets returned for 2 and 6 bytes. It checks the guarded cursor and pool after each request, including refusal of `FFFFh` (wrap), `8000h` (high bit without wrap), 7 (one over) and 1 (full). `ndisasm` confirmed `ADC DX,0` at `01EAh` and `XCHG AX,[01FDh]` at `01F5h`. The [trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) identifies the instruction forms, not this cursor policy or calling convention. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP ALLOC OK` plus CRLF once and status 0 via the PSP. At each size 25 temporary damaged variants returned 2 silently on the host. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 41:** The [startup version probe](tests/fixtures/test-startup-version.asm) skips the environment lookup for synthetic AX=`1E02h`. With the live DOS 3.30 reply and synthetic AX=`1E04h`, the same routine copies `C:\APP.COM` through its NUL, excluding the pad. `ndisasm` confirmed the query at `0134h`, `CMP AL,3; JB` at `01B8h`–`01BAh` and the PSP:002Ch load at `01BCh`. The [trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) identifies the DOS 3+ branch, not the pre-3 behaviour or calling convention. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP VERSION OK` plus CRLF once and status 0 via the PSP. At each size 33 temporary damaged variants returned 2 silently on the host. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 42:** The [startup name boundary probe](tests/fixtures/test-startup-name-boundary.asm) refuses a name whose first NUL is in byte 17 without writing, then copies `C:\EDGE.COM` through the NUL in byte 16 of a second local record. Both scans exhaust CX. `ndisasm` confirmed `REPNE SCASB; JNE` at `01A2h`–`01A4h` and `REP MOVSB` at `01BAh`. The [trace](docs/research/freedos-find.md#turbo-c-before-and-after-main) identifies a program-name read, not this boundary policy. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP NAME BOUNDARY OK` plus CRLF once and status 0 via the PSP. At each size 75 temporary damaged variants returned 2 silently on the host. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 43:** The [quoted argv probe](tests/fixtures/test-startup-quoted-argv.asm) records near offsets as it copies `C:\APP.COM` from the environment and parses the PSP tail. `ndisasm` confirmed the offset store at `016Fh`, zero sentinel at `022Fh`, call at `023Fh` and callee’s offset loads at `02D3h`, `02F5h` and (plain only) `0314h`. The callee checks each string through NUL and the caller checks stack cleanup. Synthetic convention, no runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTED ARGV THREE OK` for `Amiga OS` and `'Amiga OS'`, and `STARTUP QUOTED ARGV TWO OK` for `'"Amiga OS"'`, each once with CRLF and status 0 via the PSP. Eight rejected inputs returned 2 silently. At each host size, 58 temporary variants gave 55 silent failures per parser path. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 44:** The [startup separators probe](tests/fixtures/test-startup-separators.asm) parses local counted tails ` Amiga OS` and ` Amiga\tOS` (`09h` tab). Both yield `Amiga\0OS\0`, two user strings at relative offsets 0 and 6. `ndisasm` confirmed both calls (`0114h`, `012Fh`) reach `0176h`, the tab and space tests at `0198h` and `019Ch` share a branch destination, and the uncounted CR is read at `01D1h`. No shell tab transport or runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP SEPARATORS OK` once with CRLF and status 0 via the PSP. All 96 temporary damaged variants returned 2 silently at each host size. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests tab or literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 45:** The [quoted tab probe](tests/fixtures/test-startup-quoted-tab.asm) parses local counted tails ` Amiga\tOS` and ` "Amiga\tOS"`. The first gives `Amiga\0OS\0` (starts 0 and 6), the second `Amiga\tOS\0` (start 0, tab `09h`). `ndisasm` confirmed calls at `0117h` and `0132h` to `0197h`, the opening quote test at `01B8h`, split and retain calls at `01D1h` and `01DCh`, and CR read at `01F9h`. No shell transport or runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTED TAB OK` once with CRLF and status 0 via the PSP. All 124 distinct temporary damaged variants returned 2 silently at each host size. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests tab or literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 46:** The [quote transition probe](tests/fixtures/test-startup-quote-transition.asm) parses one local counted tail ` "Amiga\tOS"\tDOS` into `Amiga\tOS\0DOS\0` (starts 0 and 9). `ndisasm` confirmed the shared tab test at `01F1h`, quote mode clear at `021Dh`, retain and split calls at `022Fh` and `023Ch`, and uncounted CR read at `0259h`. No shell transport or runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTE TRANSITION OK` once with CRLF and status 0 via the PSP. All 104 distinct temporary damaged variants returned 2 silently at each host size. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests tab or literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 47:** The [single-word probe](tests/fixtures/test-startup-single-word.asm) builds one `Amiga\0` from either live PSP tail ` Amiga` or ` "Amiga"` (counts 6 and 8). `ndisasm` confirmed the opening quote test at `019Dh`, shared letter store at `01BFh`, quote mode clear at `01C6h`, uncounted CR read at `01DBh` and NUL store at `01E9h`. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP SINGLE WORD PLAIN OK` and `STARTUP SINGLE WORD QUOTED OK`, each once with CRLF and status 0 via the PSP. Twelve rejected inputs returned 2 silently. At each host size, 48 distinct temporary variants gave 33 silent failures on the plain path and 38 on the quoted path. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests tab or literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 48:** The [quoted limit probe](tests/fixtures/test-startup-quoted-limit.asm) builds one string of 123 ASCII zeros plus NUL from a live 126-byte PSP tail. The closing quote at `00FEh` exhausts CX. Reading CR at `00FFh` leaves SI=`0100h`. `ndisasm` confirmed the count check at `012Dh`, delimiter comparison at `016Eh`, digit store at `017Ch`, CR load at `018Dh` and NUL store at `01A5h`. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTED LIMIT OK` once with CRLF and status 0 via the PSP. Eight inputs returned 2 silently; a 127-byte tail failed before launch with status 10. All 269 distinct temporary damaged variants returned 2 silently at each host size. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests tab or literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 49:** The [quoted second word probe](tests/fixtures/test-startup-quoted-second.asm) parses the live PSP tail ` Amiga "OS 3"` into `Amiga\0OS 3\0` (starts 0 and 6). `ndisasm` confirmed the shared space test at `0171h`, first NUL at `018Eh`, opening quote test at `019Ah`, retained space at `01A8h`, uncounted CR read at `01C4h` and final NUL at `01DCh`. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTED SECOND OK` once with CRLF and status 0 via the PSP for both spellings. Fourteen inputs returned 2 silently, eight with the correct count. All 56 distinct temporary damaged variants returned 2 silently at each host size. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 50:** The [quoted middle argument probe](tests/fixtures/test-startup-quoted-middle.asm) parses the live PSP tail ` Amiga "OS 3" DOS` into `Amiga\0OS 3\0DOS\0` (starts 0, 6 and 11). `ndisasm` confirmed the shared space test at `017Bh`, quote mode clear at `01C9h` with four counted bytes left, second split call at `01DFh` and uncounted CR read at `01FFh`. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTED MIDDLE OK` once with CRLF and status 0 via the PSP for both spellings. Nineteen inputs returned 2 silently, twelve with the correct count. All 77 distinct temporary damaged variants returned 2 silently at each host size. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.
- [x] **Step 51:** The [quoted pair probe](tests/fixtures/test-startup-quoted-pair.asm) parses the live PSP tail ` "Amiga OS" "DOS 3"` into `Amiga OS\0DOS 3\0` (starts 0 and 9). `ndisasm` confirmed the shared opening quote test at `0172h`, per-word reset at `0178h`, quote mode clear at `01C1h`, outside split call at `01E5h` and uncounted CR read at `0202h`. The two closes leave eight and zero counted bytes respectively. No runtime changes.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `STARTUP QUOTED PAIR OK` once with CRLF and status 0 via the PSP for both spellings. Thirty inputs returned 2 silently, nineteen with the correct count. All 81 distinct temporary damaged variants returned 2 silently at each host size. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten terminating examples and the separate configured 73 KiB PSP check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile tests literal quote transport, startup probes or unit suites. No new physical hardware results.

**Stop at Step 51.** The [first FIND case](docs/research/freedos-find.md#first-acceptance-case-predicted-not-executed) uses the plain tail ` Amiga`, covered by Step 36. More synthetic quoting cases, including the proposed double-space test, would test a guest parser we wrote, not add a capability to ALUDE. Keep the regressions. Reopen startup only for a reproducible failure or a specific missing operation on the target path. This does not establish complete DOS startup or FIND compatibility.

## Phase 2K — redirected input

**Exit criterion:** an original 8086 COM program can echo redirected bytes through EOF on the development host and Amiga, without opening a guest file. Follow the [stream requirements](docs/research/freedos-find.md#proposed-order--no-implementation-in-this-phase). FIND is not a prerequisite.

- [x] **Step 1 — Read standard input on the host.** [INT 21h/AH=3Fh](docs/architecture/runtime.md#counted-stdin) reads handle 0 into a checked writable span. The [echo probe](tests/fixtures/test-stdin.asm) returned 0 with exact binary output for 521 bytes from both a POSIX pipe and a file, including CRLF across a 256-byte boundary. Empty and short files passed. Closed stdin and invalid ranges gave distinct diagnostics and status 10.
  - Host suites passed normally and under ASan+UBSan. The 68000 vamos regression suite (replacement OS calls, recording input in COM tests) and Hunk check passed. At Step 1 the Amiga adapter still rejected positive stdin reads. FS-UAE A500 Kickstart 1.3 rev 34.5 passed ten terminating examples and the separate 73 KiB PSP check on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only, not stdin. No hardware or FIND run.
- [x] **Step 2 — Run the same echo probe on 68000.** The [Amiga adapter](src/platform/amiga.c) gets the process input handle with `Input()` and issues one `Read` into the checked span. On POSIX and 68000 vamos (replacement OS calls), the [echo probe](tests/fixtures/test-stdin.asm) returned 0 with empty stderr and exact output for empty and seven-byte binary files and for 521 bytes from both a file and a pipe. CR and LF at bytes 256 and 257 survived unchanged. Both builds also echoed [two short writes before EOF](docs/testing.md#redirected-stdin).
  - Host suites passed normally and under ASan+UBSan. The 68000 vamos suites, including [recording AmigaDOS calls](tests/amiga_stdin.c), and Hunk check passed. FS-UAE A500 Kickstart 1.3 rev 34.5 passed ten terminating examples and the separate 73 KiB PSP check on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. No ROM stdin, hardware or FIND run.
- [x] **Step 3 — Verify ROM redirection.** FS-UAE A500, Kickstart 1.3 rev 34.5: both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only passed the ten terminating examples and [configured 73 KiB checks](docs/testing.md#kickstart-13-in-fs-uae). With both streams redirected, the echo probe copied 0, 7 and 521 bytes exactly through EOF. The PSP probe showed only ` Amiga` or an empty tail, no operators or paths, and `40 12` at PSP:0002. A later output-only command confirmed return to the CLI, not individual exit codes.
  - Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk check passed. No hardware or FIND run.

## Phase 2L — FIND acceptance

**Exit criterion:** compare the pinned, unmodified utility with independent DOS results for the [minimal redirected filter](docs/research/freedos-find.md#first-acceptance-case-predicted-not-executed). Implement general DOS and CPU behaviour, never special cases for FIND.

- [x] **Step 1 — Establish the reference.** After [review and authorisation](docs/research/engines.md#freedos-find--external-research-only), the pinned unmodified FIND ran independently in Bochs 3.1 with FreeDOS kernel 2043 and FreeCOM 0.86. [Captured results and interrupt census](docs/research/find-reference.md): all four PSP tails were `06 20 41 6D 69 67 61 0D`. `MATCH` read 53 bytes, wrote 39 and exited 0. `MISS`, `EMPTY` and `LAST` read 7, 0 and 5 bytes respectively, wrote nothing and exited 1. FreeCOM's AH=4Dh confirmed each status. Fresh boots reproduced all four cases.
  - The [offline helper](tools/find-reference.py) checked the returned records. Host `make test` passed. No runtime changes, system installs or FIND runs under ALUDE. Keep third-party binaries and traces outside the repository, CI and deployment.
- [x] **Step 2 — Close demonstrated filter gaps.** Reconcile the [static trace](docs/research/freedos-find.md#minimal-filter-branch) with current coverage and the reference. Cover the required drive/root replies (AH=19h/47h, no host paths) and missing instruction forms for argument handling, read flags, matching and output with focused original tests. No guest file access, switches or general shell grammar.
  - [x] [Immediate word stores](docs/architecture/runtime.md#immediate-word-stores) (`C7 /0`, unprefixed memory only). All four [reference paths](docs/research/find-reference.md#first-coverage-gap-for-step-2) executed one at decoded `0124h`. The CPU suites cover all 256 ModR/M bytes. The [original probe](tests/fixtures/test-mov-imm-mem.asm) checked odd DS and BP-based SS stores at 72 and 640 KiB on host and 68000 vamos (replacement OS calls): `MOV IMM MEM OK` plus CRLF, empty stderr, exit 0.
  - Host tests passed normally and under ASan+UBSan, as did the 68000 vamos suite and Hunk header check. Both FS-UAE A500 Kickstart 1.3 profiles passed the existing smoke tests, not the new probe. No hardware test.
  - [First host diagnostic](docs/research/find-reference.md#step-2-host-diagnostic): one sandboxed `MATCH` run at 640 KiB stopped at `IP=0138, value=26` with status 10 and empty stdout. ALUDE reported the ES prefix, not the following opcode. This was not end-to-end acceptance.
  - [x] [ES comparisons](docs/architecture/runtime.md#es-comparisons), memory only. Both FreeDOS `MATCH` traces show `26 81 /7 iw` at decoded `0138h` and `26 38 /r` at `015Dh`. Original CPU tests cover all 256 ModR/M bytes for each. The [probe](tests/fixtures/test-es-cmp.asm) printed `ES CMP OK` plus CRLF with empty stderr and status 0 at 72 and 640 KiB on host and 68000 vamos (replacement OS calls).
  - Host suites passed normally and under ASan+UBSan, as did the 68000 vamos suite and Hunk header check. FS-UAE A500 Kickstart 1.3 rev 34.5 passed existing smoke tests on 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only, not the comparison probe. No hardware test or FIND rerun.
  - [x] [SS:LODSB](docs/architecture/runtime.md#directional-loads) (`36 AC`), [observed at decoded `1A79h`](docs/research/find-reference.md#first-coverage-gap-for-step-2). The [probe](tests/fixtures/test-ss-lodsb.asm) reads `S` through a changed SS and `d` through DS before restoring SS. CPU tests cover both directions, prefix scope, wrap, budgets, truncation, unmapped sources and all 255 rejected followers.
  - [x] [Fixed guest drive and root](docs/decisions/0023-guest-drive.md) for the remaining DOS calls in the [reference census](docs/research/find-reference.md#ordered-interrupt-census). The [probe](tests/fixtures/test-drive.asm) checks two AH=19h replies, AH=47h for default and explicit C: and invalid B:. No host paths or guest file access.
  - Host suites passed normally and under ASan+UBSan. The 68000 vamos suites (replacement OS calls) and Hunk header check passed. At 72 and 640 KiB both CLI suites verified `SS LODSB OK` and `DRIVE OK` with CRLF, empty stderr and status 0. FS-UAE A500 Kickstart 1.3 rev 34.5 passed the existing examples and configured 73 KiB redirection checks on 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only, not the new probes. No hardware test or FIND rerun.
  - [x] Argument handling: [`SHL r16,1`](docs/architecture/runtime.md#word-shifts-by-cl), [`TEST r16,imm16`](docs/architecture/runtime.md#register-immediate-test) and [`INC m16`](docs/architecture/runtime.md#decrementing-a-memory-word) cover the forms in the static filter trace.
  - [x] Stream flags and matching: [ES stack operations and `PUSHF`](docs/architecture/runtime.md#es-and-flags-stack-operations), [`REPE CMPSB`](docs/architecture/runtime.md#execution-bounds) and [`ADC m16,imm8`](docs/architecture/runtime.md#add-with-carry).
  - [x] Output: [`MOV m8,imm8`](docs/architecture/runtime.md#immediate-word-stores) writes one checked byte. The CLI suite prints a byte written by this instruction.
  - Ubuntu host regressions, ASan+UBSan CPU tests, the 68000 vamos suites and the Hunk header check passed. Both FS-UAE Kickstart 1.3 profiles passed the existing CLI and redirected stdin smoke tests. The pinned utility has yet to run on this build, so live path divergences and budget fit remain open.
- [x] **Step 3 — Compare end to end.** The [external comparison](docs/research/find-reference.md#step-3-alude-comparison) matched all four FreeDOS outputs and statuses on Linux, 68000 vamos and both Kickstart 1.3 profiles. MATCH wrote 39 bytes and returned 0. MISS, EMPTY and LAST wrote nothing and returned 1.
  - Added [CS overrides](docs/architecture/runtime.md#cs-word-stores) for loading ES and DS, storing DS, popping a word and jumping through a near pointer. Host, 68000 vamos and both FS-UAE smoke suites passed. No physical hardware run.

**If blocked:** report the first concrete divergence or missing prerequisite and the smallest test that would resolve it. Review any scope expansion before adding milestones; don’t turn speculative edge cases into a new phase gate.

## Phase 2M — bounded MZ startup

- [x] Load an original relocated MZ fixture and exit via INT 21h on host.
- [x] Compare the [pinned SORT MZ](docs/research/engines.md#freedos-sort--external-research-only) with the [independent FreeDOS capture](docs/research/sort-reference.md#independent-freedos-capture).

## Phase 2N — SORT acceptance

- [x] [Host diagnosis](docs/research/sort-reference.md) at 640 and 73 KiB. Add directional MOVSW, CS byte subtraction and bare SCASW.
- [x] Verify the checked far transfers and unpacker arithmetic. At 73 KiB SCASW faults outside the arena. At 640 KiB all four host cases reach INT 21h/AH=65h.
- [x] Implement `CWD` (`99`) at IP 1C95h. CPU tests cover AX=0000h, 7FFFh, 8000h and FFFFh with stale DX, mixed flags and a one-instruction budget.
- [x] Implement `CBW` (`98`). CPU tests check sign extension at 00h, 7Fh, 80h and FFh with stale AH, one-byte IP advance and preserved flags and other registers.
- [x] Support register-only `SHR r16,1` (`D1 /5`) at 0210:2A99. CPU tests cover AX=3, high bits, zero, BX, CX and flags.
- [x] Support unprefixed unsigned `MUL m16` (`F7 /4`) at 0210:2A88. CPU tests cover DS direct and odd SS:BP words, DX:AX, carry, overflow and faults.
- [x] Support `PUSH ES:m16` (`26 FF /6`) at 0210:074B. CPU tests check odd source and stack words, push order and fault atomicity.
- [x] Support memory-only `MOV ES:m8,r8` (`26 88 /r`) at 0210:1328. CPU tests cover AL, AH, BH, BP override, preserved state and faults.
- [x] Support `MOV ES:m8,imm8` (`26 C6 /0`) at 0210:12FF with checked byte stores, BP override and fault tests.
- [x] Support memory-only `MOV r16,ES:m16` and `OR r16,ES:m16`. CPU tests cover the pair at 0210:0B50 with synthetic odd operands, BP addressing, flags and faults.
- [x] [Report unavailable collation](docs/decisions/0026-collation.md) for AX=6506h. Synthetic tests cover carry, AX=1, mapped and unmapped pointers and unsupported neighbors.
- [x] [Match all four redirected ASCII cases](docs/research/sort-reference.md#phase-2n--redirected-sort-acceptance) on host, 68000 vamos and both emulated Kickstart 1.3 profiles. The stock A500 passed at 128 KiB guest RAM. The attempted handle 2 warning returns invalid handle. The 73 and 96 KiB faults remain documented.

## Phase 2O — MORE with short redirected input

- [x] Pin [BIN/MORE.EXE](docs/research/engines.md#freedos-more--external-research-only) and capture the [independent FreeDOS reference](docs/research/more-reference.md#independent-freedos-reference) for three short redirected cases without arguments.
- [x] Support `MOV CS:m8,imm8` (`2E C6 /0`). Synthetic tests cover the direct store at 0210:00F0, next-instruction modification, BP addressing and faults.
- [x] Support memory-only `CALL word ES:[BX+disp8]` and the other ES memory forms (`26 FF /2`). Synthetic tests cover the encoding at 0210:0210, odd BP sources, stack aliasing, RET and fault atomicity.
- [x] Support memory-only `MOV r16,CS:m16` (`2E 8B /r`) at 0210:10B7. Synthetic tests cover BX=121Ah, odd BP self-load, prefix rollback and register rejection.
- [x] Decode `MOV AL,ES:moffs8` (`26 A0 iw`) at 0210:023F. Synthetic tests cover mapped byte reads and the strict CPU fault at 0040:004A.
- [x] [Report unavailable display geometry](docs/decisions/0027-display-geometry.md) to DOS data loads at 044Ah–044Dh. Test the original COM probe, aliases, map priority and strict execution boundaries.
- [x] Implement [unsigned word DIV](docs/decisions/0028-word-divide.md) (`F7 /6`) at 0210:1FD4. Original CPU and CLI tests cover 2 divided by 10, 32-bit dividends, aliases, odd memory sources and atomic divide errors.
- [x] Support [checked far `RETF imm16`](docs/architecture/runtime.md#same-cs-returns) (`CA iw`). Synthetic cases check full immediate fetch, frame and target fault ordering, unsigned cleanup and SP wrap. Both `CA` and `CB` accept mapped aliases and distinct mapped segments.
- [x] Support memory-only `CMP ES:m8,imm8` (`26 80 /7 ib`) at 0210:0F00. Synthetic tests check both JNE paths, all ModR/M bytes, odd BP operands, flags and fault rollback.
- [x] Add [per-launch redirected stream aliases](docs/decisions/0029-stream-handles.md) for INT 21h/AH=45h at IP 1CD6h, 3Eh and 46h. The original [COM probe](tests/fixtures/handles.asm) verifies shared input and output aliases, an opaque handle 2 and slot reuse.
- [x] Support [byte immediate ADC](docs/architecture/runtime.md#add-with-carry) (`80 /2 ib`) at 0210:013F. Original tests cover AH and its low sibling, all byte registers, odd DS and SS operands, flags and faults.
- [x] [Match redirected MORE](docs/research/more-reference.md#alude-comparison) on Linux, 68000 vamos and two emulated Kickstart 1.3 profiles. All 12 comparisons matched exact stdout and status, including CR CR LF expansion and a final line without CRLF. Console paging and file arguments remain open.

## Phase 2P — TEE without file operands

- [x] Support [REPE SCASW](docs/architecture/runtime.md#directional-byte-scans) (`F3 AF`) after TEE output.

- [x] Support checked [STOSW and REP STOSW](docs/architecture/runtime.md#directional-byte-stores) for TEE startup.

- [x] Store AL at a checked DS offset (`A2 iw`) during TEE startup.

- [x] Support checked SBB r/m16,r16 (`19 /r`) after the TEE stream query.

- [x] Classify [redirected streams](docs/decisions/0032-stream-info.md) for AX=4400h.

- [x] Support register-first [ES byte comparison](docs/architecture/runtime.md#es-comparisons) (`26 3A /r`) for TEE.

- [x] Return a [stable empty SBCS list](docs/decisions/0048-empty-lead-list.md) in DOS 4.00 after the saved 08CCh null word read.
- [x] Report [unavailable DBCS lead-byte table](docs/decisions/0031-dbcs.md) for DOS AX=6300h.

- [x] Provide [unavailable firmware date bytes](docs/decisions/0030-unavailable-date.md) for DOS data reads.

- [x] Support checked byte TEST with an immediate mask (`F6 /0`) for TEE.

- [x] Support checked SBB r16,r/m16 (`1B /r`) for TEE startup.

- [x] Store AL through a checked ES byte offset (`26 A2 iw`) for TEE startup.

- [x] Support [REPE SCASB](docs/architecture/runtime.md#directional-byte-scans) (`F3 AE`) for TEE startup.

- [x] Load AX from checked ES memory (`26 A1 iw`) for TEE startup.

- [x] Store ES and DS through checked ES memory (`26 8C /0` and `/3`) for TEE startup.

- [x] Support [sign-extended PUSH imm8](docs/architecture/runtime.md#pushing-a-register-or-memory-word) (`6A ib`) for TEE startup.
- [x] Support register-only [SHL r16,imm8](docs/architecture/runtime.md#word-shifts-by-cl) for TEE startup (`C1 E1 04`).

- [x] [Review the TEE source](docs/research/engines.md#freedos-tee--external-research-only) for a zero-operand path. It copies stdin to stdout without opening an output file.
- [x] Capture [independent FreeDOS output and status](docs/research/tee-reference.md#independent-freedos-reference) for LINES, LAST and EMPTY without switches or file operands.
- [x] [Match all twelve TEE cases](docs/research/tee-reference.md#alude-comparison) at `51a0f2f` with 13, 11 and 0 bytes and zero status on each configuration. Binary input, named files, append and interactive use remain open.

## Amiga Shell interruption

- [x] Check [Ctrl+C](docs/decisions/0034-amiga-break.md) at bounded execution intervals and around DOS stdin reads. Cover signal consumption, repeated strings, interrupt accounting and cleanup with injected breaks.
- [x] Verify [Ctrl+C under Kickstart 1.3 emulation](docs/testing.md#kickstart-13-keyboard-exercise) for LOOP, repeated stores, subsequent launches and a blocked console read.
- [ ] Verify the [FIND.COM procedure](docs/testing.md#amiga-shell-break) on physical hardware.

## Phase 2Q — GREP on redirected input

- [x] Call through a [checked ES far pointer](docs/architecture/runtime.md#far-indirect-calls) (`26 FF /3`) for GREP at `1035:008E`. The [probe](tests/fixtures/test-es-far-call.asm) checks both return addresses through RETF.
- [x] [Test an ES byte](docs/architecture/runtime.md#register-immediate-test) with an immediate mask (`26 F6 /0`) at [GREP 1035:0065](docs/research/grep-reference.md#independent-freedos-reference). The [probe](tests/fixtures/test-es-test.asm) checks both branch outcomes and odd BP addressing.
- [x] Shift a checked [ES word left by one](docs/architecture/runtime.md#es-word-shift-by-one) (`26 D1 /4`) for GREP.

- [x] Read a [direct DS byte](docs/architecture/runtime.md#direct-ax-moves) into AL (`A0 iw`) for GREP at `2F3Ah`. The [probe](tests/fixtures/test-ds-load-al.asm) changes DS between reads at the same offset.
- [x] Increment or decrement a checked [ES word](docs/architecture/runtime.md#es-word-adjustment) (`26 FF /0` and `26 FF /1`) for GREP.

- [x] Load [a word through ES:SI](docs/architecture/runtime.md#directional-loads) (`26 AD`) for GREP at `26C4h`. The [probe](tests/fixtures/test-es-lodsw.asm) checks forward and backward reads and return to DS.
- [x] Shift a [byte register right by one](docs/architecture/runtime.md#byte-register-shift-right-by-one) (`D0 /5`) for GREP. The [probe](tests/fixtures/test-shr-one.asm) checks two shifts of CL followed by a taken equality branch.
- [x] Shift a [byte register right by CL](docs/architecture/runtime.md#byte-shifts-by-cl) (`D2 /5`) for GREP.

- [x] Read a checked [translation table byte](docs/architecture/runtime.md#byte-table-lookup) with bare `XLAT` (`D7`) for GREP.

- [x] [Restore five status flags from AH](docs/architecture/runtime.md#store-ah-into-flags) (`9E`) for the 192 KiB GREP stop at IP `28CCh`. The [probe](tests/fixtures/test-sahf.asm) preserves signed overflow across the restore.
- [x] [Load status flags into AH](docs/architecture/runtime.md#load-flags-into-ah) (`9F`) for the 192 KiB GREP stop at IP `28C1h`. The [probe](tests/fixtures/test-lahf.asm) checks three flag images and preserves AL.
- [x] [Add a register with carry to a checked RAM word](docs/architecture/runtime.md#add-with-carry) (`11 /r`) for GREP at `0210:08A5`. The [probe](tests/fixtures/test-adc-dest.asm) checks both carry inputs and an odd BP destination.
- [x] [Add an ES word with carry](docs/architecture/runtime.md#add-with-carry) (`26 13 /r`) for GREP at `0EBB:0322`. The [probe](tests/fixtures/test-es-adc.asm) checks both carry inputs and low-word carry propagation.
- [x] Add a checked [ES memory word](docs/architecture/runtime.md#es-word-addition) to a register (`26 03 /r`) for GREP.

- [x] Compare an [ES word](docs/architecture/runtime.md#es-comparisons) with a sign-extended immediate byte (`26 83 /7`) for GREP.

- [x] Compare a checked [ES memory word](docs/architecture/runtime.md#es-comparisons) against a register (`26 39 /r`) for GREP.

- [x] Compare a word register against [ES memory](docs/architecture/runtime.md#es-comparisons) (`26 3B /r`) during GREP startup.

- [x] Increment a checked [ES byte](docs/architecture/runtime.md#es-byte-increment-and-decrement) (`26 FE /0`) for GREP.

- [x] Subtract a checked [ES word](docs/architecture/runtime.md#es-word-subtraction) from a register (`26 2B /r`) for GREP.

- [x] Mask GREP stream bytes with [ES AND and OR](docs/architecture/runtime.md#es-byte-masks) (`26 80 /4` and `/1`).

- [x] Call through a checked [far pointer](docs/architecture/runtime.md#far-indirect-calls) (`FF /3`) with an atomic two-word return frame for GREP.

- [x] Jump through a checked [far pointer](docs/architecture/runtime.md#far-indirect-jumps) (`FF /5`) for GREP startup.

- [x] Resize [owned auxiliary blocks](docs/decisions/0033-paragraphs.md#owned-auxiliary-resize) via AH=4Ah. The [allocation probe](tests/fixtures/allocate.asm) grows two paragraphs to 0200h, shrinks to three and checks first fit.
- [x] Allocate [DOS paragraphs](docs/decisions/0033-paragraphs.md) with AH=48h after program shrink. Synthetic coverage includes the two-paragraph startup request. The [192 KiB trace](docs/research/grep-reference.md#lower-memory-observations) distinguishes paragraph limits from table exhaustion.

- [x] Add a checked word with carry into a register ([`13 /r`](docs/architecture/runtime.md#add-with-carry)) for the GREP copy count.

- [x] Restore DS from a checked SS word (`36 8E /3`) during GREP startup.

- [x] Compare AL with one ES byte using [bare SCASB](docs/architecture/runtime.md#directional-byte-scans) (`AE`) for GREP.

- [x] Load ES through the original ES (`26 8E /0`) for the GREP environment pointer.

- [x] Clear carry with [CLC](docs/architecture/runtime.md#set-carry) (`F8`) for GREP startup.

- [x] Rotate a word register right through carry by one ([`D1 /3`](docs/architecture/runtime.md#word-shifts-by-cl)) for GREP startup.

- [x] Complement carry with [CMC](docs/architecture/runtime.md#set-carry) (`F5`) for GREP startup.

- [x] Support checked [immediate far CALL](docs/decisions/0025-far-transfers.md) (`9A`) for GREP startup.

- [x] Store DS through checked SS memory (`36 8C /3`) during GREP startup.

- [x] Store a word register through checked SS memory (`36 89 /r`) for GREP startup.

- [x] Store SS through checked SS memory (`36 8C /2`) for GREP startup.

- [x] Support [direct AX stores through SS](docs/architecture/runtime.md#direct-ax-moves) (`36 A3 iw`) at GREP startup.

- [x] [Verify the package and inspect the source](docs/research/engines.md#freedos-grep--external-research-only). The catalogue lists a 386 minimum. Check the pinned executable's startup requirements before expanding CPU scope.
- [x] [Capture independent FreeDOS results](docs/research/grep-reference.md#independent-freedos-reference) for `GREP.EXE Alpha` with redirected input. LINES, LAST, MISS and EMPTY returned 7/5/0/0 bytes and statuses 0/0/1/1.
- [x] Validate [bounded MZ staging](docs/research/grep-reference.md#checked-staging-boundary) with original fixtures. Keep the 65,278-byte COM limit, use the existing arena and retain CPU scope.
- [x] [Compare GREP Alpha](docs/research/grep-reference.md#alude-comparison) with FreeDOS. All 28 case comparisons matched raw output and status across seven configurations. The earlier build passed at 640 KiB on Linux, vamos and expanded FS-UAE. The SAHF build passed on Linux at 256, 224 and 208 KiB and on a stock emulated A500 at 208 KiB. [Lower-memory observations](docs/research/grep-reference.md#lower-memory-observations) leave the minimum open. Switches, named files, interactive input and broader regular expressions remain outside this slice.

## Microsoft MS-DOS 2.0 — short redirected filters

- [x] Pin [Microsoft’s licence and provenance](docs/research/engines.md#microsoft-ms-dos-20--external-research-only) and [assess all three binaries](docs/research/msdos-2.md#static-assessment). Keep the original downloads external.
- [x] Compare MORE.COM with independent DOS captures for empty input, one line, two lines and an unterminated line. All 16 comparisons matched, including stock A500 emulation. Preserve the saved-input regression and [measurement protocol](docs/research/msdos-2.md#measurement-protocol).
- [x] Honour [bounded MZ grants](docs/decisions/0035-mz-grant.md), query the DOS switch character and test CS arithmetic and DS word stores with original fixtures.
- [x] Match independent Microsoft SORT results for four redirected inputs without switches across six configurations. Keep reverse order and column selection open.
- [x] Verify the quoted search tail and compare Microsoft FIND.EXE on a match, miss, empty stream and unterminated match. All 16 primary comparisons matched. Separate host controls also matched with DOS redirect padding.
- [x] [Reposition redirected input](docs/decisions/0036-relative-input.md) via an existing stdin alias. Verify matches before, after and across a 4 KiB read and with CRLF split across reads. All 16 seekable comparisons passed.
- [x] Test the [Microsoft FIND full-record limit](docs/research/msdos-2.md#find-with-a-full-record). Both Kickstart profiles completed a 4,096-byte matching line with CRLF. The stock 4,097-byte case exceeded the 420-second boot deadline. Host and vamos stopped on the cumulative budget.
- [x] Compare [FIND switches](docs/research/msdos-2.md#find-with-switches) against DOS on redirected text. All four cases matched on host, vamos and both Kickstart profiles. Use unequal match and miss counts to distinguish combined switch behavior in a future test.
- [ ] Keep paging, named files and physical timings separate. Retain the [GREP baseline](docs/research/grep-reference.md#alude-comparison) and open low-memory questions.

## Everyday text filters — first-run compatibility

- [x] [Freeze four](docs/research/everyday-filters.md) unfamiliar 8086 utilities, arguments and redirected inputs before running them on ALUDE. Record provenance and hashes outside the build. Compare each first run at 128 KiB with independent DOS output bytes and exit status. Keep failures in the denominator.
- [x] [Group failures](docs/research/everyday-filters.md#after-the-memory-test-change) by shared CPU, DOS or redirection behaviour. Prioritise a blocker demonstrated by multiple programs. Test any change with original fixtures and repeat the baseline.
- [x] [Produce a short report](docs/research/everyday-filters.md#a-two-command-amiga-report) from a listing or log using Amiga CLI redirection on an emulated 512 KiB A500 with Kickstart 1.3. Record commands, guest RAM, input, output, return codes and any manual steps. Track first-run results separately from later passes.

- [x] [Word TEST with an immediate mask](docs/architecture/runtime.md#register-immediate-test) supports unprefixed `F7 /0` memory operands. The [word mask probe](tests/fixtures/test-word-mask.asm) checks direct DS and BP-based SS reads. CPU cases cover flags, truncated masks and partial words.
- [x] [SS word loads](docs/architecture/runtime.md#reading-segment-registers) cover FAM at IP `20B1h` (`36 8B 3D`, `MOV DI,SS:[DI]`). The [probe](tests/fixtures/test-ss-load.asm) checks the original DI, a BP displacement and a distinct DS word.
- [x] [SS byte stores](docs/architecture/runtime.md#reading-segment-registers) cover FAM’s `36 88 05` (`MOV SS:[DI],AL`) at IP `2202h` and `1E81h`. The [probe](tests/fixtures/test-ss-store-byte.asm) writes two adjacent bytes through DI and BP while checking the DS decoy.
- [x] [Byte ROL by one](docs/architecture/runtime.md#byte-register-rotate-left-by-one) handles XGREP’s `D0 C3` (`ROL BL,1`) and all seven other byte registers. The [probe](tests/fixtures/test-rol-byte.asm) checks carry, overflow, preserved zero and sibling bytes.
- [x] [Byte ADC with a register destination](docs/architecture/runtime.md#add-with-carry) covers XGREP’s match path at IP `08E9h` (`12 FB`, `ADC BH,BL`). The [probe](tests/fixtures/test-adc-byte-source.asm) checks sibling reads, overflow, carry and an odd SS byte through BP.

- [x] Measure a [fifth utility](docs/research/everyday-filters.md#first-run-of-a-fifth-utility) after the four CPU changes. TAIL stopped on both redirected log inputs before output. Keep these results separate from the original four.
- [x] [CS:LODSB](docs/architecture/runtime.md#directional-loads) handles the first TAIL stop at `0958:004C` (`2E AC`). The checked source was CS:01EEh with DF clear. The [synthetic probe](tests/fixtures/test-cs-lodsb.asm) distinguishes CS, DS and ES across consecutive loads.
- [x] [LES through SS](docs/architecture/runtime.md#loading-an-offset-and-a-data-segment) covers TAIL at `0958:04FA` (`36 C4 7F 08`, `LES DI,SS:[BX+8]`). The [synthetic probe](tests/fixtures/test-ss-les.asm) checks an odd pointer, DS and ES decoys and an aliased BP destination.
- [x] [LDS through SS](docs/architecture/runtime.md#loading-an-offset-and-a-data-segment) covers TAIL at `0958:04FE` (`36 C5 77 04`, `LDS SI,SS:[BX+4]`). The checked pointer at SS:3FF0h held 0958:0218. The [probe](tests/fixtures/test-ss-les.asm) reads through the newly loaded DS and checks BP aliasing.
- [x] [Trace the startup boundary](docs/research/everyday-filters.md#where-the-startup-tests-stopped) after three general CPU additions. Both inputs still fail. A private environment experiment reached INT 37h. Keep direct device access blocked.
- [ ] Verify extraction of the last lines from redirected input against the two captured DOS results.

- [x] [Compare TRCH](docs/research/everyday-filters.md#tab-and-letter-conversion) on a tab-separated table and a two-level log. Both first outputs matched exactly but both statuses were wrong. Keep this separate from the original four.
- [x] Support [ADD r8,ES:m8](docs/architecture/runtime.md#es-byte-addition) for TRCH at 0180h (`26 02 04`, ADD AL,ES:[SI]) after output.
- [x] [Verify both conversions and exit codes](docs/research/everyday-filters.md#convert-a-tab-separated-table-on-an-a500) on host, 68000 vamos and a stock emulated A500 at 72 KiB guest RAM on the Amiga targets. Keep first-run results visible.

- [x] [Extract warning values from a tab-separated log](docs/research/everyday-filters.md#extract-warning-values-from-a-tab-separated-log) using three independently supplied programs. All three stages matched DOS on the host, 68000 vamos and stock A500 emulation without further code changes.

- [x] [Compare both orders](docs/research/everyday-filters.md#comparison-with-the-original-order) on a 4,104-byte log. A warning spanning the 4 KiB offset yielded the same four-byte report on all three targets. Keep the original emulator deadline in the evidence.

- [x] [Measure a fresh editor](docs/research/everyday-filters.md#edit-a-log-and-remove-a-stale-row) without changing ALUDE. CSed removed a stale row and stopped on log substitution, scoring 1 of 2 at first run.
- [x] Compare a word register with [checked CS memory](docs/architecture/runtime.md#cs-word-comparison) for CSed LOG at 0A70h (`2E 3B 07`, CMP AX,CS:[BX]).
- [x] [Replay both CSed edits](docs/research/everyday-filters.md#replaying-both-edits) with the shared CS comparison. Both now match on host, 68000 vamos and stock A500 emulation. Preserve the first-run score of 1 of 2.

- [x] Freeze [BWK awk COUNT and BLANK](docs/research/everyday-filters.md#count-records-and-drop-blank-rows) against FreeDOS. Both stop before entry at the host file limit (0/2).
- [x] [Stage MZ files through 155,498 bytes](docs/research/everyday-filters.md#awk-startup-after-larger-mz-staging) in the existing guest allocation. Both cases reach the first near call.
- [x] Accept a redundant DS override on relative near CALL (`3E E8 cw`) for BWK awk startup at 11FAh.
- [x] Model [WAIT and ESC without a coprocessor](docs/architecture/runtime.md#absent-coprocessor) for the startup probe at 4910h. Unchecked floating-point assumptions can silently yield wrong results.

- [x] Restore a checked [interrupt return frame](docs/architecture/runtime.md#interrupt-return) with bare `CF` for guest-built frames. TF is retained without single-step delivery.

- [x] Enter [installed guest software handlers](docs/decisions/0038-software-interrupt-entry.md) on `CD nn` outside the intercepted services. Check the three-word stack frame before transfer.

- [x] Store [a register word through DS](docs/architecture/runtime.md#ds-word-register-store) for BWK awk at 5708h (`3E 89 56 68`).

- [x] Read [near CALL targets through CS](docs/architecture/runtime.md#near-indirect-calls) for BWK awk's installed handler at 4B04h (`2E FF /2`).
- [x] [Push a checked CS word](docs/architecture/runtime.md#pushing-a-register-or-memory-word) in BWK awk's handler at 4B1Ch (`2E FF /6`).
- [x] [Store AX directly through ES](docs/architecture/runtime.md#direct-ax-moves) for BWK awk at 3C91h (`26 A3 E2 85`).
- [x] [Compare one pair of bytes](docs/architecture/runtime.md#execution-bounds) for BWK awk at 0668h (`A6` followed by `JNE`).
- [x] [Compare a checked SS word with a signed byte](docs/architecture/runtime.md#ss-word-comparison) for BWK awk at 24DEh (`36 83 /7 ib`).
- [x] [Load AX directly through SS](docs/architecture/runtime.md#direct-ax-moves) for BWK awk at 2545h (`36 A1 78 77`).
- [x] [Compare two word registers with a redundant ES prefix](docs/architecture/runtime.md#es-comparisons) for BWK awk at 2DE5h (`26 39 C2`).
- [x] [Compare a word register against SS memory](docs/architecture/runtime.md#ss-word-comparison) for BWK awk at D2C3h (`36 3B 17`).
- [x] [Divide DX:AX by a checked SS word](docs/architecture/runtime.md#unsigned-word-division) for BWK awk at D2CFh (`36 F7 37`).
- [x] Accept [PUSH CS with a redundant SS prefix](docs/architecture/runtime.md#saving-cs) at BWK awk 2550h (`36 0E`).
- [x] Support [PUSH word from SS memory](docs/architecture/runtime.md#pushing-a-register-or-memory-word) at BWK awk 2DFFh (`36 FF 36 D2 83`).
- [x] Store an [immediate word through SS](docs/architecture/runtime.md#immediate-word-stores) at BWK awk 2556h (`36 C7 06 76 74 01 00`).
- [x] Add [DS word logic](docs/architecture/runtime.md#ds-word-logic) for BWK awk 504Eh (`3E 81 /4` AND). The following `3E 09 /r` OR restored 3800h in the COUNT trace on 229b782.
- [x] Support [AND of a DS word with a register](docs/architecture/runtime.md#ds-word-logic) at BWK awk 505Dh (`3E 21 5E 04`, BP+4 with BX).
- [x] [Shift a byte register left by one](docs/architecture/runtime.md#byte-register-shift-left-by-one) for BWK awk at 4AD9h (`D0 E3`, BL=40h in the COUNT interrupt handler).
- [x] [Shift a word register right arithmetically by one](docs/architecture/runtime.md#word-shifts-by-cl) for BWK awk at 64BEh (`D1 FF`, DI=8800h in COUNT).
- [x] [Compare an SS word with a full immediate](docs/architecture/runtime.md#ss-word-comparison) at BWK awk C7D3h (`36 81 3E 90 7B 4A 85`, COUNT on 5a8bb3c).
- [x] [Test an SS byte with an immediate mask](docs/architecture/runtime.md#register-immediate-test) for BWK awk COUNT at B0ECh (`36 F6 87 75 72 E0`, BX=0045h).
- [x] [Load a byte register through SS](docs/architecture/runtime.md#ss-byte-register-loads) for BWK awk BLANK at B44Ah (`36 8A 87 75 72`, BX=0061h).
- [x] [Decrement an SS memory word](docs/architecture/runtime.md#ss-word-decrement) at BWK awk COUNT C8A6h (`36 FF 0E 8C 7B`).
- [x] [Divide signed DX:AX by a word](docs/architecture/runtime.md#signed-word-division) for BWK awk COUNT and BLANK at C353h (`F7 FB`, 42 divided by BX=2).
- [x] [Negate a checked memory word](docs/architecture/runtime.md#register-negation) for BWK awk COUNT at CB49h (`F7 5E F2`, SS:[BP−0Eh]).
- [x] [Increment a checked SS word](docs/architecture/runtime.md#ss-word-increment) at BWK awk COUNT BF3Eh (`36 FF 06 12 7A`, SS:7A12h).
- [x] [Load a checked word through DS](docs/architecture/runtime.md#ds-word-register-load) at BWK awk BLANK 4BC0h (`3E 8B 56 02`, DX from BP+2).
- [x] [OR a byte register with a checked CS byte](docs/architecture/runtime.md#cs-byte-or) for BWK awk BLANK at 4BCAh (`2E 0A B7 F4 49`, DH from BX+49F4h).
- [x] [Jump through a checked DS word](docs/architecture/runtime.md#near-indirect-jumps) for BWK awk BLANK at 4F8Eh (`3E FF 66 68`, BP+68h).
- [x] [Rotate a byte register right through carry by one](docs/architecture/runtime.md#byte-register-rotate-right-through-carry-by-one) at BWK awk COUNT 5ABBh (`D0 DC`, AH=00h, CF clear).
- [x] [Read a direct SS byte into AL](docs/architecture/runtime.md#direct-ax-moves) for BWK awk BLANK at 4DB1h (`36 A0 7C 77`, SS:777Ch).
- [x] [Rotate word registers left and right by one](docs/architecture/runtime.md#word-register-rotates-by-one). BWK awk BLANK stopped at 5B1Fh on `D1 C7` (ROL DI,1). The following `D1 CF` (ROR DI,1) came from static lookahead.
- [x] [Multiply signed AX by a register or memory word](docs/architecture/runtime.md#signed-word-multiplication) for BWK awk COUNT at A552h (`F7 EA`, AX=0 and DX=10).
- [x] [Subtract a checked SS word from a register](docs/architecture/runtime.md#ss-word-subtraction) at BWK awk WARN C6D3h (`36 2B 06 84 7B`).
- [x] [Count records and filter blank rows](docs/research/everyday-filters.md#count-rows-and-remove-blank-lines-on-an-a500) with the original BWK awk binary using redirected input. Both frozen cases match on the native host, 68000 vamos and a stock 512 KiB A500 under Kickstart 1.3 emulation. Keep the initial 0 of 2.

- [x] [Set and query the disk transfer address](docs/architecture/runtime.md#disk-transfer-address) with INT 21h/AH=1Ah and 2Fh. Each COM or MZ run starts at PSP:0080h and retains the selected segment and offset across slices.
- [x] Return [no more files](docs/architecture/runtime.md#empty-file-searches) for Find First and Find Next (INT 21h/AH=4Eh and 4Fh) without accessing names, DTA bytes or host directories.

- [x] [Restore live FLAGS from SS:SP](docs/architecture/runtime.md#es-and-flags-stack-operations) with unprefixed POPF (`9D`) at WC IP 1547h.

- [x] [Load ES from checked SS memory](docs/architecture/runtime.md#ss-word-register-loads) with `36 8E /0`. The pinned SEDMOD image has `36 8E 07` at the first reported prefix (IP 281Eh). This is a static decode.

- [x] [Decrement a checked ES byte](docs/architecture/runtime.md#es-byte-increment-and-decrement) with `26 FE /1`. The SEDMOD image contains `26 FE 0E E6 0B` followed by JZ at the reported 372Bh stop. Only the prefix was observed at runtime.

- [x] [Exchange a byte register with checked memory](docs/architecture/runtime.md#exchanging-a-register-and-memory) using `86 /r`. Static decoding at SEDMOD IP 47FFh gives `86 05` (AL with DS:[DI]).

- [x] Bare [SAR r16,CL](docs/architecture/runtime.md#word-shifts-by-cl) shares fixed-count SAR semantics and handles all 256 counts. Static SEDMOD TOKENS decoding at IP 0FCDh identified `D3 FB` (`SAR BX,CL`).

- [x] [Collapse adjacent lines and count runs](docs/research/everyday-filters.md#collapse-adjacent-records-and-count-runs) with UNIQ 1.2. Shared 8086 RCL, NEG and SBB support brought both redirected cases to exact FreeDOS output and exit status on the host, 68000 vamos and the emulated 512 KiB A500.

- [x] [Unsigned MUL through CS](docs/architecture/runtime.md#cs-word-stores) handles all 24 memory forms of `2E F7 /4`. The original Microsoft SORT `/+7` native baseline stopped at 0065h on `2E F7 26 F9 01`. The synthetic probe checks a direct word and a BP displacement. The switch comparison remains pending.

- [x] [Store AX directly through CS](docs/architecture/runtime.md#direct-ax-moves) with `2E A3 iw`. The native Microsoft SORT `/+7` run on `f6c562c` stopped at 006Ch on `2E A3 F9 01`. Synthetic coverage checks odd offsets, aliases and fault rollback. The switch comparison remains pending.

- [x] [Sort timestamped records in reverse or by category](docs/research/msdos-2.md#reverse-time-order-or-sort-on-column-seven) with Microsoft SORT. Shared CS word multiplication and direct AX stores let `/+7` finish. Both switch samples match DOS bytes and status on the host, 68000 vamos and stock A500 emulation.

## TREE — directory enumeration

- [x] Exercise [read-only C drive metadata](docs/architecture/runtime.md#read-only-c-drive-fixture) with a [synthetic COM](tests/fixtures/test-drive-search.asm) switching DTAs between root and nested searches.
- [x] Resolve relative `*.*` and [change the working directory](docs/architecture/runtime.md#mapped-working-directory) within a per-run metadata fixture. Resume a parent search after visiting a child and report an absent volume label.
- [x] Select a [DOS 4.00 AH=30h reply](docs/decisions/0040-dos-version-profile.md) for a single C launch with or without directory metadata. Keep 3.30 as the CLI default.
- [x] Supply [C: records and an optional DOS version](README.md#supply-a-guest-directory-catalog) through both CLIs, with a synthetic redirected report.
- [x] Keep [drive selection and missing media ID](docs/architecture/runtime.md#catalog-drive-selection-and-media-id) scoped to the synthetic catalog.
- [x] Handle [five default-vector message address queries](docs/architecture/runtime.md#optional-message-addresses) in the 4.00 profile after the initial host stop at 1323h.
- [x] Accept [AX=4401h on redirected streams](docs/decisions/0044-set-stream-info.md) for DH=0 or 1 after the saved stop at 13D2h.
- [x] [Retrieve the last DOS failure](docs/architecture/runtime.md#extended-error-query) with INT 21h AH=59h and BX=0 after the saved 3f2e482 stop at 0801h.
- [x] [Test a checked ES word against an immediate](docs/architecture/runtime.md#register-immediate-test) after the saved 4f27e44 stop at 0EA8h (`26 F7 47 02 20 00`, BX+2 masked by 0020h).
- [x] [Load a byte register through CS](docs/architecture/runtime.md#cs-byte-register-loads) after the saved b1cce62 stop at 150Ch (`2E 8A 4D 03`, CL from CS:[DI+3]).
- [x] Support [CMP CS:m8,r8](docs/architecture/runtime.md#cs-byte-comparison) after the saved 24b94b6 stop at 1507h (`2E 38 35`, CS:[DI] minus DH).
- [x] Report [IFSFUNC absent](docs/decisions/0049-ifs-installation.md) for the exact DOS 4.00 default INT 2Fh AX=0500h check after the saved 149Fh stop.
- [x] Accept [APPEND off](docs/decisions/0046-append-off.md) on the default vector for B707h with zero BX under both profiles after the saved 0498h stop.
- [x] Report [APPEND absent](docs/decisions/0045-append-installation.md) for the exact default B700h installation probe in both profiles after the saved 0447h stop.
- [x] [List LOGS and its child SUB](docs/research/tree.md) with MS-DOS 4.00 TREE /A on the host, 68000 vamos and stock A500 emulation. All three return zero and emit the same 53 bytes.
- [x] [List files at three levels](docs/research/tree.md#include-files-with-f) with TREE /A /F. On the same five records, /A returns 53 bytes and /A /F returns 167 bytes on the host, vamos and emulated A500.
- [x] [Check sibling traversal and a rooted path](docs/research/tree.md#start-at-a-subdirectory) with TREE /A /F. The root and `\LOGS` listings match across host, vamos and emulated A500 at 146 and 111 bytes respectively.
- [x] [Distinguish empty and missing directories by status](docs/research/tree.md#distinguish-an-empty-directory-from-a-missing-path) on the host, vamos and emulated A500. Both reports end with the same notice. The missing-path diagnostic text remains absent on the host.
- [x] [List a Linux snapshot with TREE](docs/research/tree.md#list-an-exported-snapshot) using only exported records. The 124-byte report matched on the host, vamos and emulated A500.
- [x] [Report root file sizes](README.md#list-root-file-sizes) from catalog metadata with an original 8086 COM and exact host and vamos CLI comparisons through 4,294,967,295 bytes.
- [x] [Extract byte sizes from the saved root listing](docs/research/everyday-filters.md#extract-byte-sizes-from-a-root-listing) with FAM on the host, vamos and emulated A500, including a directory-only input.
- [x] [Count adjacent file sizes](docs/research/everyday-filters.md#count-adjacent-file-sizes) with FAM and UNIQ on the host, vamos and emulated A500. A zero-byte file separates two runs of the same size.
- [x] [Count each size across the whole listing](docs/research/everyday-filters.md#count-each-size-across-the-whole-listing) with FreeDOS SORT and UNIQ on the host, vamos and emulated A500.
- [ ] Compare the same catalog under Microsoft TREE on an independent DOS 4.00 system, including the raw root line and exit code.

## Phase 2 — [interactive text](docs/decisions/0051-interactive-text.md)

- [x] Portable character and attribute pages and cursor tests.
- [x] INT 10h text services and COM checks.
- [x] Checked B800 data and string transfers.
- [x] Native Amiga screen module, glyphs and incremental refresh (integration below).
- [x] BIOS and DOS keyboard queue.
- [x] Auto, CLI and Screen selection.
- [x] [Interactive probes and measurements](docs/interactive.md), including bounded document save-as.
- [ ] Physical PAL/NTSC input, screen timing, cleanup and memory measurements.
- [x] [Private TED 3.0 file edit and native readback](docs/research/ted3.md) on host and expanded emulation with scripted keys.
- [ ] Verify production Hunk TED interaction with real key events and investigate the 512 KiB editor stop.

## Host directory mappings

- [x] Section-aware launch settings and DOS profile precedence.
- [x] Per-drive DOS state and bounded search protocol against an injected read-only listing.
- [x] Bind configured roots on demand through checked native metadata adapters.
- [x] Bounded real-directory enumeration and compatibility checks.
- [x] Plain [TREE on configured metadata](docs/drives.md) with optional media and a root below the startup volume on a stock A500 emulator.
- [ ] Repeat on physical Kickstart 1.3 media and on macOS, including handler and mount boundary checks.

## Later, not implemented

2. DOS utilities: choose the next capability against a concrete utility need. Named file operations remain outside the metadata grant.
3. Productivity: extend BIOS calls and test real text applications.
4. Performance: profile on hardware, compare with PC-Task/PCx, evaluate optional 68k translation against the interpreter.
5. Graphics and games: introduce devices only for demonstrated application needs.
6. Advanced CPU: later x86 generations, protected mode, x87 and extenders.
7. Win16: NE loading, Windows calls and native Intuition integration.
