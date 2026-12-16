# Roadmap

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

- [x] Register-only `XCHG` (`86`/`87` with `mod=11b`, `90`–`97` including NOP). CPU tests cover all 136 encodings. With synthetic post-copy values, `87 F7` leaves SI=`17DFh`, DI=`0100h`, CX=0 and flags unchanged; `SUB SI,-38h` then gives SI=`1817h`. Memory forms and `LOCK` remain unsupported.
- [x] The [exchange probe](tests/fixtures/test-xchg.asm) printed `XCHG OK` plus CRLF and returned 0. Host CPU/CLI suites passed normally and under ASan+UBSan; 68000 CPU/CLI suites passed in vamos with replacement OS calls.
- [x] FS-UAE A500 with Kickstart 1.3 rev 34.5 passed the ten finite deployed fixtures on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the exchange probe or CPU suite. No new physical hardware results.

## Phase 2G — unpacking

- [x] Bare [directional loads](docs/architecture/runtime.md#directional-loads): `LODSB` (`AC`) into AL and `LODSW` (`AD`) into AX. CPU tests cover odd words, both directions, register and flag preservation, SI and IP wrap, budgets and failed reads. Repeated loads and segment overrides remain unsupported.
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
- [x] **Step 5:** [Load DS and ES](docs/decisions/0012-data-segment-loads.md) with unprefixed `8E /r` from a register or checked word. CPU tests cover all 64 register encodings, old DS and BP-based SS sources, aliases, budget and fault ordering. CS and SS loads remain unsupported.
- [x] Host suites passed normally and under ASan+UBSan; 68000 vamos suites (replacement OS calls) and Hunk header check passed. Both CLI suites verified the [environment probe](tests/fixtures/test-environment.asm) followed PSP:002Ch and printed `C:\APP.COM` plus CRLF at 72 and 640 KiB. COM tests checked access above the COM window at 72 and 73 KiB. FIND was not run.
- [x] FS-UAE A500, Kickstart 1.3 rev 34.5: ten finite fixtures and the configured 73 KiB PSP:0002 check passed on both 1 MiB Chip + 8 MiB Fast and 512 KiB Chip only. Neither profile runs the environment probe or CPU suite. No new physical hardware results.
- [x] **Step 6:** [Direct AX moves](docs/architecture/runtime.md#direct-ax-moves) through DS (`A3` store and `A1` load). CPU tests cover odd offsets, distinct segments, IP wrap, modified code, budget, truncation and atomic word faults. Byte and prefixed forms remain unsupported.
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
- [ ] **Step 10 (next):** `LES r16,m16:16` (`C4`) at [startup `012Dh`](docs/research/freedos-find.md#turbo-c-before-and-after-main), immediately after the vector routine. Check the complete four-byte operand through the original DS or BP-based SS before committing the offset and ES. Test odd addresses, truncation and failure without partial updates. `LDS` (`C5`) for vector restoration at `0283h` can follow separately.

## Planned DOS compatibility work

The goal is to run unmodified x86 DOS applications on AmigaOS, not to special-case one utility.

- **2K–2L — streams and acceptance:** after startup, address redirected input and remaining instruction gaps. Only after trust review and an independent DOS reference capture, compare the pinned unmodified FIND externally. See the [static investigation](docs/research/freedos-find.md). When planning the reference capture, consider an [Execintosh-style DOS call census](docs/research/execintosh.md#first-opportunity-a-dos-call-census) to identify the first divergence.

## Later, not implemented

2. DOS utilities: choose the next capability against a concrete utility need. MZ, filesystem mappings with containment tests and interactive console remain future work.
3. Productivity: text video, keyboard, BIOS calls, application compatibility testing.
4. Performance: profile on hardware, compare with PC-Task/PCx, evaluate optional 68k translation against the interpreter.
5. Graphics and games: introduce devices only for demonstrated application needs.
6. Advanced CPU: later x86 generations, protected mode, x87 and extenders.
7. Win16: NE loading, Windows calls and native Intuition integration.
