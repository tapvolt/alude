# Running the ALUDE tests

Run commands from the repository root. See the [build guide](building.md) for prerequisites. The host tests need no Amiga tools. The 68000 tests need the cross-compiler, but only the FS-UAE test needs a Kickstart ROM. For real machines use the [hardware checklist](hardware-testing.md).

## Host regression suite

```sh
make test
```

This builds the host CLI, examples, test executables and DOS probes. It runs the allocation, RAM policy, configuration, guest memory, DOS block, COM startup, CPU, ownership and CLI checks. For a separate sanitizer run see the [tooling notes](research/tooling.md).

The shared CPU suite checks the FIND filter instruction forms with original
bytes. It tests single-bit shift flags independent of CL, zero and nonzero
register TEST results, truncated immediates, odd ES and FLAGS stack words,
and flag preservation on failed stack access. Repeated byte comparisons
check distinct DS and ES, both directions, empty counts, early mismatch,
budget resumption and an unmapped comparison operand. Memory ADC and INC
check odd SS operands and short word faults. The byte-store test checks a
truncated immediate and the CLI reads the stored byte back through DOS output.

## 68000 regression suite in vamos

After setting up the [Amiga cross-compiler](building.md#amiga-cross-build), use Python 3.11–3.14 to install the optional tools locally:

```sh
python3 -m venv build/vamos
build/vamos/bin/python -m pip install 'amitools[vamos]==0.10.2' machine68k==0.5.3 greenlet==3.5.6
make test-amiga
```

This runs the 68000 binaries with replacement OS calls. The CLI suite runs the Hunk with [redirected stdin](#redirected-stdin). CLI ownership and closed-descriptor checks are host-only. The platform allocation test substitutes recording functions for `AllocMem`, `FreeMem` and `AvailMem`. It verifies the requested flags and sizes, not where a real Amiga places the memory.

## Kickstart 1.3 in FS-UAE

Use FS-UAE (tested with 3.1.66) and your own Kickstart 1.3 revision 34.5 ROM. Put one `.rom` in the ignored `roms/` directory or set `KICK13` to the file path. Set `FS_UAE` to override the macOS app or `fs-uae` command. No ROM is included or used by CI.

```sh
make test-kick13                  # A500, 1 MiB Chip + 8 MiB Fast
STOCK_A500=1 make test-kick13     # A500, 512 KiB Chip only
```

### Headless Ubuntu 24.04

FS-UAE 3.1.66 runs without a display server using SDL’s offscreen driver
and Mesa’s software OpenGL renderer. The emulator needs the Mesa EGL
runtime and software driver (Ubuntu packages `libegl1`, `libegl-mesa0`
and `libgl1-mesa-dri`). Use OpenAL’s null backend on servers without audio.

```sh
export SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null
make test-kick13
STOCK_A500=1 make test-kick13
```

On the development server with workspace-local packages, source
`build/ubuntu/env.sh` from the repository root first. This ignored file
also exposes the local NASM and sets the library and EGL vendor paths
for the unpacked packages. The host and vamos suites use the same
`make test` and `make test-amiga` targets as on other systems.

Each invocation of [the smoke test](../tests/kick13.sh) boots two fresh directories and checks the ROM revision and CPU configuration in both logs:

1. With no settings file, run the ten terminating examples and compare redirected output byte for byte. This excludes `LOOP.COM`, which deliberately exhausts the execution budget.
2. On a separate drive, set both RAM bounds to 73 KiB in `S:ALUDE.cfg`. Run the [Program Segment Prefix (PSP) probe](../tests/fixtures/psp.asm) and [stdin echo probe](../tests/fixtures/test-stdin.asm) from `S:Startup-Sequence`:

```text
ALUDE <DH0:multi.in >DH0:tail.txt PSP.COM Amiga
ALUDE <DH0:short.in >DH0:none.txt PSP.COM
ALUDE <DH0:empty.in >DH0:empty.out STDIN.COM
ALUDE <DH0:short.in >DH0:short.out STDIN.COM
ALUDE <DH0:multi.in >DH0:multi.out STDIN.COM
ALUDE >DH0:psp.txt PSP.COM
```

Both profiles produced the same complete files:

| Output | Expected bytes (hex) |
| --- | --- |
| `tail.txt` | `06 20 41 6D 69 67 61 0D 31 40 12` |
| `none.txt`, `psp.txt` | `00 0D 31 40 12` each |
| `empty.out` | File exists, zero bytes |
| `short.out` | `41 00 24 1A 80 FF 42` |
| `multi.out` | 255 × `30`, `0D 0A 00 24 1A 80 FF`, 256 × `30`, `45 4E 44` (521 bytes, no final newline) |

The PSP dumps contain the count, payload, uncounted CR, entry opcode `31` and PSP:0002 (`40 12`, impossible with default fallback). Neither operator nor path appears in the tail. The echo checks use the same redirection syntax with finite files, not pipes or console input.

The harness waits up to 30 seconds for the exact final `psp.txt`, then compares each earlier output against a reference outside `DH0:`. No output is precreated or filtered; AmigaDOS diagnostics can share the output handle. The final command shows that the echoes returned to the CLI, not their numeric exit codes.

Logs and drives remain under `build/kick13.*/`. These are ROM CLI smoke tests, not the CPU suite, a Workbench installation or a physical Amiga test.

## Amiga Shell break

The host recording CLI injects a break in LOOP.COM and before and after a simulated stdin read. It checks status 10, the exact diagnostic, both releases and a clean following launch. The COM suite checks partial and completed REP stores, overwritten code, and an INT loop exhausting exactly one million units. The 68000 adapter probe substitutes SetSignal and checks that a second poll sees no Ctrl+C while Ctrl+D remains pending.

For a manual check on a Kickstart 1.3 Shell, use an isolated test drive with ALUDE and the synthetic fixtures. Run `ALUDE LOOP.COM`, press Ctrl+C during execution and check for `ALUDE: Execution interrupted` and a failing return code. Run `ALUDE HELLO.COM` immediately afterwards and check normal output. Let LOOP.COM run again without a keypress and check for budget exhaustion.

With an authorised local FIND.COM, try `ALUDE FIND.COM Amiga` at the console. Press Ctrl+C while waiting for a line. Record whether the console returns immediately or requires Return or EOF. Check the message and the next HELLO run. Compare with finite redirected input. A handler can keep the process inside Read or consume the signal itself. The scripted ROM smoke checks use finite redirection and do not exercise keyboard delivery.

### Kickstart 1.3 keyboard exercise

A separate local FS-UAE check used the production 68000 executable on an
emulated A500 with 512 KiB Chip and 512 KiB slow RAM, Kickstart 1.3 revision
34.5 and a 128 KiB guest. A temporary SDL test driver sent left Ctrl+C to
the emulator during execution. The CLI script recorded the previous command's
return code and allowed the script to continue after a failure.

- Both `LOOP.COM` and a synthetic loop filling 64,768 bytes at ES:0200h
  with `REP STOSB` returned 10 after Ctrl+C alone. A following
  `ALUDE HELLO.COM` in the same CLI printed the expected greeting and returned 0.
  The deterministic COM test checks the exact stopping point inside REP.
- A synthetic DOS handle 0 read of one byte from the console was still
  blocked 22 seconds after Ctrl+C alone. In a separate boot, pressing Return
  two seconds after Ctrl+C let the pending break through. ALUDE returned 10
  and the following HELLO returned 0. **If a console read stays blocked,
  press Return after Ctrl+C.** Other input handlers can behave differently.

These are emulated keyboard results, separate from the scripted ROM suites.
They do not establish physical A500 latency or FIND.COM behaviour.


### LOOP.COM elapsed time

Local comparison against `e737805`, rebuilding the two CLI binaries with the same project settings. Use an empty HOME and empty S: directory, default RAM, and no input. Measure from immediately before process launch to return with Python `time.perf_counter_ns()`, capturing both streams. Check status 10 and the budget diagnostic on every run. Discard one warm-up per binary, then take the median of five fresh launches. Times include CLI startup and, for vamos, emulator startup. They measure the million-unit loop through exhaustion.

| Command | Before (ms) | With 1,024-unit break checks (ms) |
|---|---|---|
| `build/alude build/LOOP.COM` | 18.110, 18.421, 18.217, 18.216, 18.229 (median 18.217) | 18.818, 19.373, 19.755, 19.640, 20.805 (median 19.640) |
| `build/vamos/bin/vamos -S -C 68000 -m 2048 -V "DF1:$PWD/build/amiga" -V "S:$tmp/S" -- DF1:ALUDE DF1:LOOP.COM` | 7809.343, 8082.338, 7917.768, 7977.779, 7918.370 (median 7918.370) | 7692.010, 7569.481, 7655.017, 7930.274, 7777.959 (median 7692.010) |

The host median rose 1.423 ms and the vamos median fell 226.360 ms. These short samples include scheduling variation. Only the Amiga executable polls Exec. Physical keyboard latency requires a separate interactive check.

For a separate A500 emulation comparison in the configuration above, run a
finite COM containing `MOV CX,FFFFh; LOOP $; RET` (65,535 LOOP iterations).
Time the intervals between successive CLI return-code files on the host,
discarding the first invocation. The three baseline intervals were 40.507,
40.406 and 40.495 seconds. With break checks they were 40.019, 40.039 and
40.003 seconds. All runs returned zero. These include CLI and filesystem
overhead, with 50 ms polling resolution. The sample shows no measurable
slowdown in that setup and makes no speed claim for a physical Amiga.

## Running individual checks

For example, run only the settings parser on the host or under vamos:

```sh
make build/test-ram-config && ./build/test-ram-config
make build/test-ram-config-68k && build/vamos/bin/vamos -S -C 68000 build/test-ram-config-68k
```

Replace `test-ram-config` with a name from the table. The `-68k` suffix selects the cross-build. The host-only [ownership test](../tests/ownership.c) runs through the CLI suite, not as a standalone check.

| Test | What it checks |
| --- | --- |
| [test-alloc](../tests/host_alloc.c) | Platform requests and releases of exactly 70,001 bytes. On POSIX a failed 98,320-byte `malloc` leads to a 65,552-byte attempt without Fast or reserve queries. On Amiga the policy tries smaller Fast before larger Any and releases a block before retrying if the reserve falls short. |
| [test-stdin-68k](../tests/amiga_stdin.c) (Amiga only) | [Inherited input](#redirected-stdin) with recording AmigaDOS calls. |
| [test-ram](../tests/ram.c) | [RAM sizing](architecture/conventional-ram.md#allocation-under-pressure) under simulated fragmentation and changing free memory without allocating the requested blocks. |
| [test-ram-config](../tests/ram_config.c) | Settings grammar, defaults, error locations and limits using in-memory input. |
| [test-memory](../tests/guest_memory.c) | Checked guest addresses and ranges. |
| [test-blocks](../tests/dos_blocks.c) | Internal allocation, resize and free operations on synthetic partitions. Capacity checks distinguish adjacent free space from reserved, owned and noncontiguous space, including a full table, truncated maps and the `10000h` exclusive end. One test places an owned auxiliary paragraph before a full COM window and rejects a wrong owner or either missing endpoint. It does not build a DOS environment or expose guest memory calls. |
| [test-com](../tests/com.c) | Startup at [72, 73, 256 and 640 KiB](architecture/conventional-ram.md#from-a-successful-allocation-to-a-dos-program), including the maximum image and tail together at 72 KiB, then a fresh one-byte run on the same backing. Checked guest reads follow PSP:002Ch and verify all 16 environment bytes. Missing environment or program bytes leave memory, CPU and blocks unchanged. A guest store at `1200:0000` faults at 72 KiB; at 73 KiB the same program writes `OK` there and prints it via AH=40h. Version and [vector](architecture/runtime.md#guest-interrupt-vectors) tests check all 256 AL values, preserved registers and FLAGS, and exact exhaustion after the final INT in mixed service loops. Tests fill all 256 slots before reading them back and cover replacement, restoration, aliases, zero and all-ones pairs. Runs with SP=1 compare the entire map against launch contents. Reusing both scratch and backing after termination, a fault or exhaustion must give fresh defaults. A recording writer checks exact output, skipped writes and failures without opening an output device. |
| [test-cpu](../tests/cpu.c) | [Segment and offset translation](architecture/guest-memory.md#access-and-commit-order) with distinct code, data, destination and stack segments, all 256 ModR/M encodings and 27 selected AMD D8088 hardware cases. [Segment loads](architecture/runtime.md#loading-data-segments) cover ES, DS and [SS](architecture/runtime.md#loading-the-stack-segment), fault ordering, budget, IP wrap and code aliases. [DS stack tests](architecture/runtime.md#saving-and-restoring-ds) check odd little-endian SS words, SP and IP wrap, preserved FLAGS, atomic failures and a data fault after a successful pop. |

For [program block resize](architecture/runtime.md#program-block-resize), both COM suites check real launch partitions at 72, 73, 256 and 640 KiB. They verify the current end and free suffix after repeated shrink to the 16-paragraph minimum, partial and exact regrowth, and unchanged records on failure. Cases include a forged PSP:0002, ES pointing into the block, at the environment or outside the map, and BX=0, 15, one too many and `FFFFh`. The suites compare registers and FLAGS, environment, image, stack and guards. A synthetic full table that cannot split and a malformed partition must give runtime diagnostics, not guest errors.

With DS changed and SP=1, a guest checks carry after success and invalid ES, then exits by INT 20h without changing any mapped byte. After shrinking to the PSP, an odd word store at `1200:0001` faults at `010Fh` at 72 KiB. A fresh 73 KiB launch on the same backing completes the store and returns via the released stack word. Two same-size calls per round preserve ZF from `DEC BP`; the last INT spends unit 1,000,000 before `JNZ` at `0112h` (exhaustion value `00`). Both CLI suites check silent guest exit 9 for BX=0, a later `HLT` fault at `0107h`, and rejection of AH=48h/49h and INT 1Ah/AH=4Ah.

For [fixed BIOS ticks](architecture/runtime.md#fixed-bios-ticks), both COM suites check all 256 incoming AL values with FLAGS all clear and all set. Guest loops repeat the query with SP=1 and unmapped DS and ES across fresh runs, comparing the entire launch map and requiring no host writes. Setting vector `1Ah` to `A000:1235` must not redirect the query, change the saved pair or enable AH=4Ch. A fresh run must see `F000:001A`. In a mixed DOS version/tick loop, the last `CD 1A` spends unit 1,000,000: expect exhaustion at `0111h`, value `00`, before `JNZ`.

Both CLI suites require silent success for `INT 1Ah; RET` with initial AH=0. AH=01h must report `unsupported INT 1Ah function` at `0102h` with value `01`. After a successful query, `HLT` must report unsupported `F4` at `0102h`, and `MOV AH,FFh; INT 1Ah` must report function `FF` at `0104h`. All three failures return status 10.

The host and vamos CPU suites exercise all 256 ModR/M bytes for each of [LES and LDS](architecture/runtime.md#loading-an-offset-and-a-data-segment), including 64 rejected register forms per opcode, with CF and DF set and clear. They check original DS versus BP-based SS, destinations used in the address, odd and wrapped offsets, zero to four available bytes, starts at `FFFCh`–`FFFFh`, truncated encodings, IP wrap, prefixes, budget and unchanged state on failure. After `LES`, `MOVSB` writes through two aliases. After `LDS SI,[SI]`, `LODSB` reads through the new DS:SI alias. Unmapped pairs fault only at the string instruction, leaving the load intact. Both CLI suites check diagnostics for `C4 C0`, `C5 C0`, `LES DI,[FFFEh]` and `LDS DX,[FFFEh]`.

For [word shifts by CL](architecture/runtime.md#word-shifts-by-cl), both CPU suites compare the interpreter with a one-bit-at-a-time model. They test each of the 16 register encodings at all 256 counts with FLAGS initially all clear and all set. Only the two code bytes are mapped. Checks include CX as both operand and count source, nonzero CH, SP without a stack, low-byte parity, whole-word zero, carry at 16 and counts above 31. A wrapped `SHR CX,CL` sets OF for `JO` to a later `HLT` fault. Tests also cover zero and exact budgets, missing opcode, prefixes and a disp16 starting at `FFFFh`. Each of the 240 rejected ModR/M forms is tried with CL=0 and 1, first truncated at each byte and then complete with data unmapped.

Both CLI suites require silent success for `SHL AX,CL; RET` at CL=0. At `0100h`, a lone `D3` at EOF (zero-filled ModR/M), `SHL word [FFFFh],CL` and `SAR AX,CL` must report unsupported `D3`; `SHR BX,1` and `REP SHR AX,CL` report `D1` and `F3` respectively. After `MOV CL,4; SHR AX,CL`, `HLT` must report `F4` at `0104h`. Each diagnostic returns 10.

For [NEG](architecture/runtime.md#register-negation), both CPU suites check ten inputs on each word register with incoming FLAGS all clear and all set. Only the two instruction bytes are mapped. Separate tests cover `NEG CX` across IP wrap followed by `JO`, zero and exact budgets, truncated ModR/M and displacements, a displacement starting at `FFFFh` and unsupported forms. Both CLI suites require status 10 and an unsupported opcode at `0100h` for `NEG word [FFFFh]` (`F7`) and `NEG AL` (`F6`).

For [ES:LODSB and SS:LODSB](architecture/runtime.md#directional-loads), both CPU suites check distinct segment bytes, both directions, SI and IP wrap, a following bare byte or word load through DS, single steps and uninterrupted execution, zero and exact budgets, missing instruction bytes, unmapped sources and all 253 rejected `26` and 255 rejected `36` followers. ES tests also check the last mapped byte and a fault after `MOV ES,DX`. Both CLI suites require status 10 for `26 AD`, `36 AD` and a lone `26` at EOF (unsupported prefix at `0100h`), and for a prefixed byte load after setting the selected segment to `FFFFh` (invalid memory access at `0105h`).

For the [current drive and directory](architecture/runtime.md#current-drive-and-directory), both COM suites check all incoming AL and DL values, full register and FLAGS replies, a guarded last byte at DS:FFFF, invalid drive precedence over an unmapped buffer and exhaustion immediately after AH=47h. Both CLI suites check the fatal buffer diagnostic and continued rejection of drive changes, directory changes and file open.

For [ES comparisons](architecture/runtime.md#es-comparisons), both CPU suites try all 256 ModR/M bytes per opcode: 24 accepted for `26 81`, 192 for `26 38`. They truncate each encoding after every byte, reject invalid forms with and without mapped data, then test valid forms with short and exact ES ranges while DS and SS remain mapped. They check full FLAGS, unchanged operands, odd addresses, offset and IP wrap, `FFFFh` straddles, code aliases, budget and retry. The [probe disassembly](architecture/instruction-coverage.md#validation-scope) can be checked with `ndisasm -b16 -o0x100 build/test-es-cmp.com`.

For [bare STOSB](architecture/runtime.md#directional-byte-stores), both CPU suites check both directions, zero and nonzero CX, preserved FLAGS, independent DI and IP wrap, budget and fault ordering at mapping limits. A store through a newly loaded ES succeeds with DS unmapped; a bad destination faults without undoing the ES load. Another store replaces the next opcode through an ES alias. Tests reject bare `AB` and `AA` preceded by `F2`, a segment override or `LOCK`.

For `REP STOSB`, the CPU suites check both DF and ZF states, preserved AX, SI and FLAGS, DI and IP wrap, and a following bare `AA` with CX=0. An original test clears guarded bytes `3568h`–`8235h` through a newly loaded ES with DS unmapped. These offsets come from the [static startup trace](research/freedos-find.md#turbo-c-before-and-after-main), not a FIND run. Even with CX=0, a missing follower faults and all 254 invalid `F3` followers are rejected.

With CX=4 and two mapped destinations, two units stop before the third access; four units fault there with one left. Both leave two writes, CX=2 and IP at `F3`. Tests also reuse the remaining budget after INT, retry with zero, and finish exactly at the mapping end. Overwriting `F3 AA F4 21` through an ES alias yields `CD CD CD 21` and reaches INT 21h in four units. Stopping after one store instead makes the next call decode `CD AA`.

Both CLI suites require silent success for `F3 AA C3` at CX=0 and status 10 for `F3 AB` and a lone `F3` at EOF (unsupported `F3` at `0100h`). With ES=`FFFFh`, bare `STOSB` and `REP STOSB` with CX=1 report invalid memory access at `0105h` and `0108h` respectively.

For [REPNE SCASB](architecture/runtime.md#directional-byte-scans), both CPU suites check DF, incoming ZF and carry, byte subtraction flags, first and last matches, misses, DI and IP wrap and unchanged guest bytes. A scan through a freshly loaded ES with DS unmapped finds zero on comparison 257 and takes a following `JZ`. Short mappings distinguish an unmapped `F2`, a missing follower and a failed data read. Tests reject all 255 invalid followers with zero and nonzero CX.

With CX=4 and two mapped nonmatches, two units stop before the third read; four units fault there with one left. Both keep IP at `F2`, DI at the third byte, CX=2 and the second comparison’s flags. A match on byte two instead completes the scan in two units. Tests also cover budget reuse after INT, a zero-budget retry, exact completion at the last mapped code byte and decoding a changed follower after a partial stop.

Both CLI suites require silent success for `F2 AE C3` with CX=0. A lone `F2` at EOF (zero-filled follower), `F2 AF` and `F3 AE` must return 10 and report the first prefix at `0100h`. With ES=`FFFFh` and CX=1, `F2 AE` must return 10 for invalid guest memory at `0108h`.

For [STC](architecture/runtime.md#set-carry), both CPU suites compare the entire CPU and guarded opcode with only `CS:0100` mapped. They check both carry inputs, reserved bits, IP wrap and the order of map, budget and fetch checks. `STC; JC` skips an unsupported `HLT` and reaches INT 21h in three units. Shortening the map makes the taken target fault at `JC` with CF still set. Two consecutive `STC`s leave `JNC` untaken. The suites reject prefixed forms, `CMC` and `CLC`.

Both CLI suites require silent success for `F9 C3` and status 10 for `F3 F9` (unsupported `F3` at `0100h`) and `F9 F4` (unsupported `F4` at `0101h`).

For [guest `CLI` and `STI`](architecture/runtime.md#guest-interrupt-flag), both CPU suites check the full CPU and guarded bytes with only the opcode mapped. Cases cover both IF inputs, repeated and alternating changes alongside `STD` and `CLD`, IP wrap, invalid maps, zero and exact budgets, missing fetches, later `HLT` faults and rejected segment, repeat and `LOCK` prefixes. `CLI; INT 21h; STI; INT 1Ah` checks both vectors, FLAGS, IP and remaining budget, with and without a stop immediately after `STI`.

Both COM suites check launch FLAGS=`0202h` and run BIOS ticks, DOS version and `RET` to the PSP after `CLI` without changing guest bytes. Both command-line suites require status 10 for `F3 FA` (unsupported `F3` at `0100h`), `FB F4` (unsupported `F4` at `0101h`) and `FA CD 10` (unsupported interrupt `10` at `0101h`).

For `8E`, both CPU suites check all 256 ModR/M bytes with FLAGS all clear and all set. The 96 accepted forms include all eight register and 24 memory sources per destination. The 160 rejected forms must report `8E` even with data unmapped. Tests cover missing encoding and source bytes, prefixes, odd and wrapped addresses, IP wrap, same-value reloads and a budget stop between `MOV SS` and `MOV SP`. `MOV SS,[BP]` and a later `CALL [BP]` read different words at the same offset. The new stack supplies the frame for `RETF` or `RET; POP CX`. Other cases retry a failed push from SP=1 and overwrite the next opcode through a stack alias.

Both COM suites run `CLI; MOV SS,DX; INT 21h` with DX=`1200h` and AH=30h. The query returns despite the unmapped stack. After setting SP=2, `PUSH AX` faults at `0111h` at 72 KiB without changing the guards. At 73 KiB it writes `03 1E` above the COM window and the program restores SS:SP and returns via the PSP.

Both CLI suites require status 10 for `MOV CS,AX` (unsupported `8E` at `0100h`), `MOV SS,[FFFFh]` (invalid memory at `0100h`), `MOV AX,FFFFh; MOV SS,AX; PUSH AX` (invalid memory at `0105h`) and `MOV SS,AX; HLT` (unsupported `F4` at `0102h`). Both memory errors report value `00`.

For [immediate word stores](architecture/runtime.md#immediate-word-stores), both CPU suites try every `C7` ModR/M byte with FLAGS all clear and all set. They truncate each encoding after every byte, reject 232 complete forms with and without mapped data, and check all 24 valid destinations against a guarded memory snapshot. Other cases cover zero and exact budgets, odd words, signed displacement and offset wrap, IP wrap, `FFFEh` versus `FFFFh`, retry with a changed immediate after a short store fault, and a store that replaces its own high immediate byte and the next opcode through an alias. The CLI prints a byte written by `C6 /0` and checks status 10 for register `C6` and `C7`, `C7 /1` and a word destination at `FFFFh`.

For [memory POP](architecture/runtime.md#popping-a-word-into-memory), both CPU suites compare all registers, FLAGS and the entire test window for all 256 ModR/M bytes (24 accepted, 232 rejected). Tests cover odd and wrapped offsets, IP and SP wrap, truncated encodings including `/1`, rejected prefixes, exact budgets and later faults. Shortening either word to zero or one byte must leave SP and memory intact; retrying with both bytes mapped must succeed. Alias tests cover equality, one-byte overlap in both directions and replacing the next instruction with `INT 21h` in a two-unit run.

Both CLI suites require status 10 for `8F C0` and `8F 0E FF FF` (unsupported `8F` at `0100h`), `POP word [FFFFh]` (invalid memory at `0100h`) and `MOV SP,FFFFh; POP word [0200h]` (invalid memory at `0103h`).

For `FF`, both CPU suites compare full CPU state and all 128 bytes in the test window across 256 ModR/M values (144 accepted, 112 rejected). The accepted cases are 48 [memory increments and decrements](architecture/runtime.md#decrementing-a-memory-word), 32 [near indirect calls](architecture/runtime.md#near-indirect-calls), 32 [near indirect jumps](architecture/runtime.md#near-indirect-jumps) and 32 [word pushes](architecture/runtime.md#pushing-a-register-or-memory-word). Only calls write a return IP. Short maps distinguish truncated instructions, missing source bytes and unmapped CS targets. Tests cover DS versus BP-based SS, `JMP SP` without a mapped stack, prefixes, wrap, retry, self-jumps and a pointer patched by `POP`. Jumping to a final mapped `CD` takes one unit; only the next unit faults on the missing vector. At `FFFFh`, `CD` can instead fetch its vector at `0000h`.

For `DEC m16`, both CPU suites check nine word inputs with FLAGS all clear and all set, including carry opposite to borrow, low-byte parity, whole-word zero and signed overflow. A wrapped BP+SI address selects SS even with an invalid stack pointer. With zero or one byte mapped the word and FLAGS stay intact; mapping both allows retry. Tests cover `FFFEh` versus `FFFFh`, truncated displacements, IP wrap, rejected prefixes, exact budgets and a later fetch fault. Through a DS alias, `21CEh` becomes `21CDh`: one unit stops before the new `INT 21h`, two execute it.

Both CLI suites require silent success for `DEC word [0200h]; RET` in a zero-filled COM window beyond the file. They require status 10 at `0100h` for `INC word [FFFFh]` and `DEC word [FFFFh]` (invalid memory, value `00`) and for `FF C8` (unsupported opcode, value `FF`).

For [word XCHG](architecture/runtime.md#exchanging-a-register-and-memory), the 64 register pairs and 192 memory cases cover all 256 `87` ModR/M bytes. For each memory case the CPU suites compare the full CPU and all 128 bytes across four segment windows with FLAGS all clear and all set. `XCHG BP,[BP]` faults with zero or one byte mapped, then retries at the original address without touching the slot named by the new BP. Two exchanges at a wrapped BX+SI offset recover SP and the data word despite an unmapped stack. Tests also cover truncated encodings, IP wrap, `FFFEh` versus `FFFFh`, rejected prefixes, exact budgets and a committed swap before a later fetch fault. Through a DS alias, AX replaces two `F4` bytes with `INT 21h`: one unit stops before the interrupt, two execute it.

Both CLI suites require silent success for `XCHG AX,[0201h]; RET`. At `0100h`, `XCHG AX,[FFFFh]` must return 10 for invalid memory (value `00`), while the byte form reports unsupported `86` and `LOCK XCHG` reports `F0`. A lone `86` at EOF also reports `86`: the zero-filled ModR/M byte selects a rejected byte exchange. A lone `87` would instead exchange AX with the PSP word at `[BX+SI]`.

For `CALL`, the suites verify the original SP as a target, a BP-based operand overwritten by the push, `RET` to the fall-through instruction and a push replacing the target opcode through an alias. Shortening either source or stack word to zero or one byte must leave the call retryable. A bad CS target must fault before a bad push. Tests cover wrapped IP and SP, one push per self-call and a committed return word after the next instruction faults on a missing vector or unsupported opcode.

Both CLI suites require silent success for `FF E0` with initial AX=0 (PSP `INT 20h`). They require status 10 for `FF E8` and `FF 2E FF FF` (unsupported `FF` at `0100h`), `FF 26 FF FF` (invalid memory at `0100h`) and a jump through AX to `HLT` (unsupported `F4` at `0106h`).

`FF D0` with initial AX=0 must also exit silently via the PSP. Both suites require status 10 for `FF D8` and `FF 1E FF FF` (unsupported `FF` at `0100h`), `CALL word [FFFFh]` (invalid memory at `0100h`), `MOV SP,1; CALL AX` (invalid memory at `0103h`) and a call through AX to `HLT` (unsupported `F4` at `0106h`).

For `PUSH r/m16`, the suites compare each register form with `50`–`57` and recover the saved word with `POP DX`, including [both SP encodings](decisions/0016-push-sp.md) at odd SP and zero. Short maps accept `FFFFh` as data and test zero or one mapped byte of either word before retrying. Tests cover `[SI]` containing the original SP, exact and one-byte overlaps in both directions through DS/SS aliases, a BP-based push replacing the next instruction with `INT 21h`, offset and IP wrap, rejected prefixes, truncated encodings and a committed push before a later fetch fault.

Both CLI suites require silent success for `FF F0 C3` (push zero and return to the PSP). They require status 10 for `PUSH word [FFFFh]` (invalid memory at `0100h`), `MOV SP,1; FF F0` (invalid memory at `0103h`) and `FF 3E FF FF` (unsupported `FF` at `0100h` before accessing memory).

For [PUSH CS](architecture/runtime.md#saving-cs), both CPU suites check distinct segments, preserved FLAGS, odd SS words, IP and SP wrap, incomplete stores and retry. A final mapped `0E` commits before an unmapped next fetch. Another push replaces two traps with `INT 21h` through a stack alias. With `PUSH CS; CALL word [0301h]`, a bad target leaves CS saved. A valid call puts the return IP on top. The third unit executes [same-CS `RETF`](architecture/runtime.md#same-cs-returns), restoring SP and returning to `0105h` without clearing either word. A separate run balances the stack with near `RET` followed by `POP AX`.

Both CLI suites require silent success for `0E 58 C3` and status 10 for `MOV SP,1; PUSH CS` (invalid memory at `0103h`), `0F` and `2E 0E` (unsupported `0F` and `2E` respectively at `0100h`).

For `CB`, the CPU suites also check a hand-built odd frame with DS unmapped and a return to code patched through ES. Short maps test each missing stack byte and retry. An incomplete second word takes precedence over a bad IP. A different CS is rejected for mapped, aliased and unmapped targets. Tests cover SP=`FFFCh`–`FFFFh`, a call sequence starting and ending at SP=0, a return to `CB` at `FFFFh` and another to zero. A final mapped `CD` with no vector and an unsupported `F4` fault only on the next unit, with the return committed.

Both CLI suites require `PUSH CS; XOR AX,AX; PUSH AX; RETF` to exit silently via the PSP. `0E CB` alone puts `0200h` in the IP slot and the entry zero in the CS slot, so it must report unsupported `CB` at `0101h`. Other status 10 checks cover SP=`FFFDh` (invalid memory at `0103h`), a return to `HLT` (unsupported `F4` at `0106h`), `CA 00 00` and `2E CB` (unsupported `CA` and `2E` at `0100h`).

The [CLI tests](../tests/cli.sh) isolate `HOME` and the vamos `S:` volume to avoid using personal settings. Both suites check settings discovery, errors and guest-visible memory sizes. The host-only recording adapter checks that the CLI handles workspace failure before settings discovery, releases the workspace last and clears and releases exactly the successful guest allocation, including after fallback. Neither vector set/get nor program resize requires extra host calls. After fallback from 288 to 256 KiB, shrink and failed expansion report maximum BH=`3Eh` and still release the original 253,968 bytes.

## Redirected stream aliases

`make test` and `make test-amiga` assemble the original
[handles probe](../tests/fixtures/handles.asm) with NASM. Both CLI suites
redirect `AB` into `build/test-handles.com` and require exactly `AB` and
status zero. To repeat on the host, run
`printf AB | ./build/alude build/test-handles.com`. The COM unit suite also
checks table exhaustion, error priority, reuse and fresh launch state.

## Redirected stdin

Both `make test` and `make test-amiga` run the same [8086 echo probe](../tests/fixtures/test-stdin.asm) with isolated settings and finite input. The 68000 Hunk uses AmigaDOS `Input` and `Read` under vamos, not a ROM Shell. The [CLI checks](../tests/cli.sh) require status 0, empty stderr and exact stdout with `cmp` for an empty file, a seven-byte file (`41 00 24 1A 80 FF 42`) and 521 bytes supplied both as a file and through a pipe. In the file, CR ends the first 256-byte read and LF starts the second. NUL, `$`, `1Ah`, `80h`, `FFh` and the final nine bytes survive without translation or an added newline. Pipe chunk sizes can vary.

In separate checks on POSIX and 68000 vamos, the writer sent `41 00 24 1A 80 FF 0D`, waited for that exact echo, sent `0A 42` and waited again before closing the pipe. Both replies arrived before EOF; the probe then exited 0 without further output. This distinguishes a short transfer from a reader that waits to fill its buffer.

The [68000 adapter test](../tests/amiga_stdin.c) substitutes `SetSignal`, `Input` and `Read`. A missing handle must fail without a read. With a handle, each call must pass the original destination and capacity to one `Read` and return its full result (3, 0, −1 or 65,536 for a four-byte request). The DOS layer, not the adapter, rejects the impossible count.

On POSIX, closed stdin must give `standard input read failed` at `010Ah`; two bytes at `FFFFh` must give `invalid DOS read buffer` at `0107h` even with empty input. Both require status 10, value `3F`, empty stdout and the exact diagnostic on stderr. The [ownership test](../tests/ownership.c) injects a failed read after RAM fallback and checks release of the original backing and workspace in order.

Both COM suites check full BX before CX, no lookup for a zero request, odd live DS:DX, the last byte at `FFFFh`, offset overrun with extra RAM and a short mapping. A recording reader checks the destination and request size, returns 3 then 1 then 0 for four-byte requests, and injects errors and impossible counts. Tests compare registers, FLAGS, guards, untouched suffix, calls and consumption. A version query followed by a zero-byte read in each round exhausts the shared budget just before `JNZ` at `0111h`. Both CLI suites also check carry and termination for empty requests with BX=0 and `0100h`. The [ROM checks](#kickstart-13-in-fs-uae) cover file redirection through EOF, not injected failures.

### Relative seek on redirected input

[The original seek probe](../tests/fixtures/test-seek-stdin.asm) reads 4,096
bytes, saves a duplicate and backs up by two bytes on that alias. Compare
the absolute return position with 4,094 and read through handle zero. Keep
CRLF, NUL, Ctrl-Z and both high bytes in the comparison. On POSIX use both
a regular file and a pipe. The pipe must reject the move and retain the
unread suffix. The current vamos CLI assigns CONSOLE: to inherited stdin.
It rejects Seek even with a regular file under the host shell. Check that
error and the unchanged suffix under vamos. The separate 68000 adapter
probe substitutes Input, IsInteractive and Seek to check the old-position
return convention, bounds, null input, console and both failure stages.
Use real AmigaDOS file redirection to test successful seeks. See the
[FIND target captures](research/msdos-2.md#find-at-a-4-kib-boundary).

### Repeated input without forward progress

Both COM suites exercise `reread_budget` in [tests/com.c](../tests/com.c).
The synthetic guest reads a byte and backs up by one byte on the same
input handle. The stub verifies that it moves from 1 to 0 on every pass.
The ten-instruction loop ends exactly at its first instruction when the
million-unit allowance runs out. Check the read and seek totals as well
as the diagnostic. A successful DOS service must never refresh that limit.
This probe uses no external guest files. See the [independent DOS
limits](research/msdos-2.md#find-with-a-full-record).

## DOS probes

Both CLI suites run test-only programs in addition to the eleven deployed examples. `make deploy` never copies these probes. The [PSP](../tests/fixtures/psp.asm), [segment](../tests/fixtures/test-segments.asm) and [counted write](../tests/fixtures/test-write.asm) probes produce binary data; use the CLI suite to check them. The segment probe writes six little-endian words: CS, DS, ES, SS, the end paragraph from PSP:0002 and the environment segment from PSP:002Ch. Only the fifth word changes at 72, 73, 256 and 640 KiB (`1200h`, `1240h`, `4000h` and `A000h`). The final bytes are always `FF 01`. The probe reads the pointer, not the environment contents. After `make test`, run a text probe directly, for example:

```sh
./build/alude build/test-unpack.com
# ABABAB
```

| Probe | Expected output (each line ends in CRLF) | Behaviour exercised |
| --- | --- | --- |
| [test-copy.com](../tests/fixtures/test-copy.asm) | `AABCDE` then `AAAAAA` | Overlapping directional byte copies. |
| [test-relocate.com](../tests/fixtures/test-relocate.asm) | `Relocated` | A copied routine runs at `3579h`. |
| [test-xchg.com](../tests/fixtures/test-xchg.asm) | `XCHG OK` | Register swaps only: SI/DI, AX/BX and BL/BH. |
| [test-xchg-mem.com](../tests/fixtures/test-xchg-mem.asm) | `XCHG MEM OK` | At 72 and 640 KiB, exchanges AX and BP with guarded odd DS and SS words. Checks CF, ZF, both directions, the original BP slot, a DS decoy and SP before returning 0 via the PSP. Not run by the ROM smoke tests. |
| [test-lods.com](../tests/fixtures/test-lods.asm) | `LODS OK` | Bare `LODSB` and `LODSW` in both directions without consuming CX. |
| [test-es-cmp.com](../tests/fixtures/test-es-cmp.asm) | `ES CMP OK` | Checks word overflow, byte borrow and equality, then verifies both words and AX. Host and vamos at 72 and 640 KiB require CRLF, empty stderr and status 0. Not run by the ROM smoke tests. |
| [test-drive.com](../tests/fixtures/test-drive.asm) | `DRIVE OK` | Checks two current-drive queries, default and explicit C: root, and invalid B:. Host and vamos at 72 and 640 KiB, not ROM. |
| [test-ss-lodsb.com](../tests/fixtures/test-ss-lodsb.asm) | `SS LODSB OK` | Reads `S` through the new SS then `d` through DS. Host and vamos at 72 and 640 KiB, not ROM. |
| [test-es-lodsb.com](../tests/fixtures/test-es-lodsb.asm) | `ES LODSB OK` | At 72 and 640 KiB, reads `C` from the environment through ES, then zero from the PSP through DS. Checks AX and SI and returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-stosb.com](../tests/fixtures/test-stosb.asm) | `STOSB OK` | At 72 and 640 KiB, stores `O` and `K` through ES with opposite DF settings, checks DI, zero CX and both guards through a DS alias, then returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-rep-stosb.com](../tests/fixtures/test-rep-stosb.asm) | `REP STOSB OK` | At 72 and 640 KiB, clears four bytes forward and fills the last two backward through ES. Checks CX, DI, both words and guards through DS after each repeat and returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-repne-scasb.com](../tests/fixtures/test-repne-scasb.asm) | `REPNE SCASB OK` | At 72 and 640 KiB, searches the environment path for NUL forward and `C` backward, then stops one byte short of `C` on a bounded miss. Checks ZF, DI and CX and returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-adc.com](../tests/fixtures/test-adc.asm) | `ADC OK` | Carry propagation through an odd `LODSW` and three register additions. |
| [test-not.com](../tests/fixtures/test-not.asm) | `NOT OK` | Two complements of AX and flag preservation. |
| [test-shift-cl.com](../tests/fixtures/test-shift-cl.asm) | `SHIFT CL OK` | At 72 and 640 KiB, checks `9236h >> 4` plus one paragraph and the 16-bit wrap of `1000h << 4`. Checks CF and ZF before comparisons, OF on a CX self-shift and the intact entry stack before returning via the PSP. Not run by the ROM smoke tests. |
| [test-neg.com](../tests/fixtures/test-neg.asm) | `NEG OK` | Checks `NEG CX` results and branches on flags for zero, one and `8000h`. Returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-stc.com](../tests/fixtures/test-stc.asm) | `STC OK` | Checks carry and preserved ZF, sets carry again and passes it through a taken `JC` and `MOV` to `ADC DX,0`. Returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-cli-sti.com](../tests/fixtures/test-cli-sti.asm) | `CLI STI OK` | At 72 and 640 KiB, queries DOS version between `CLI` and `STI`, checks CF, ZF, AX, BX, CX and the entry stack, then returns 0 via the PSP. It cannot read IF or test external interrupt delivery. |
| [test-mov-ss.com](../tests/fixtures/test-mov-ss.asm) | `MOV SS OK` | At 72 and 640 KiB, loads SS from DX, checks CF, ZF, the pushed marker through DS and SP wrap, restores SS from memory and SP from BP, then returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-unpack.com](../tests/fixtures/test-unpack.asm) | `ABABAB` | Relocates code and input, rewrites the entry point, fixes a near `CALL` and expands `AB` from the growing buffer. This is an invented stream, not a real packer or FreeDOS `FIND`. |
| [test-cs-store.com](../tests/fixtures/test-cs-store.asm) | `CS OK` | A CS word store patches an odd immediate before execution. A second store uses BP to write `CS` into the output. |
| [test-version.com](../tests/fixtures/test-version.asm) | `DOS 3.30` | Checks the version bytes, saved CS in DX, zero OEM and serial fields, and carry across a second query. |
| [test-bios-ticks.com](../tests/fixtures/test-bios-ticks.asm) | `BIOS TICKS OK` | At 72 and 640 KiB, checks two identical replies with opposite carry and zero flags, guarded odd stores of DX and CX, preserved BX and balanced SP. Returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-resize.com](../tests/fixtures/test-resize.asm) | `RESIZE OK` | At 72, 73, 256 and 640 KiB, requests the launch count and `1000h`, checks the maximum on failed expansion and restores the launch size. Returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-startup.com](../tests/fixtures/test-startup.asm) | `STARTUP OK` | At 72, 73, 256 and 640 KiB, requests `1000h` paragraphs and pushes from SP=0. Checks all 19,662 bytes before and after the guarded BSS clear, the live marker and unchanged PSP:0002. Restores the entry return word and SS:SP and returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-startup-time.com](../tests/fixtures/test-startup-time.asm) | `STARTUP TIME OK` | At 72 and 640 KiB, checks the two-word frame from `PUSH CS; CALL word [slot]`, SP after `RETF`, and the intact frame after INT 1Ah/AH=00h. Checks the guarded pointer and four tick bytes at adjacent odd word offsets. Returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-startup-args.com](../tests/fixtures/test-startup-args.asm) | `STARTUP ARGS OK` | At 72 and 640 KiB, checks the return IP and SP of an indirect near call, then pushes two guarded memory words. Checks the second return IP and argument order in the callee, then pops both words in the caller and verifies the entry stack and guarded sources. Returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-startup-exit.com](../tests/fixtures/test-startup-exit.asm) | `STARTUP EXIT OK` | At 72 and 640 KiB, checks a guarded zero count decremented to `FFFFh`, three cleanup calls, stack balance and four restored vectors after replacing `00h`. Both CLI suites require exactly one line and the INT 21h/AH=4Ch status: 0 without arguments, intentionally 1 with `1`. Invalid selectors and failed assertions return 2 silently. Not run by the ROM smoke tests. |
| [test-startup-env.com](../tests/fixtures/test-startup-env.asm) | `STARTUP ENV OK` | At 72 and 640 KiB, scans the PSP-supplied environment and a local two-variable record, each limited to 16 bytes. Checks the double NUL, both count bytes, guarded copies of `C:\APP.COM` and `DEMO` including their NULs, one versus zero bytes remaining and the entry stack. Returns 0 via the PSP or 2 silently on assertion failure. Not run by the ROM smoke tests. |
| [test-startup-tail.com](../tests/fixtures/test-startup-tail.asm) | `STARTUP TAIL EMPTY OK`, `STARTUP TAIL ARG OK` or `STARTUP TAIL LIMIT OK` | At 72 and 640 KiB, no arguments, `Amiga` and 125 ASCII zeros each produce one line and status 0 via the PSP. Checks the CR (at `00FFh` for the limit), argument count, indices, guarded buffer including any NUL and unused bytes, and entry stack. `AmigX`, `Amiga OS` (two arguments) and `''` (one empty argument) must each return 2 with no output. Not run by the ROM smoke tests. |
| [test-startup-quotes.com](../tests/fixtures/test-startup-quotes.asm) | `STARTUP QUOTES TWO OK` or `STARTUP QUOTES ONE OK` | At 72 and 640 KiB, `Amiga OS` and `'Amiga OS'` produce two strings; `'"Amiga OS"'` produces one. Checks the CR, indices, string count, guarded copies including NULs, spare bytes and entry stack. Each success prints one line and returns 0 via the PSP. `AmigX OS`, `'"Amiga OX"'`, `Amiga OS extra`, `'"Amiga OS'` and 125 ASCII zeros must each return 2 with no output. Not run by the ROM smoke tests. |
| [test-startup-argv.com](../tests/fixtures/test-startup-argv.asm) | `STARTUP ARGV OK` | On host and vamos at 72 and 640 KiB, `Amiga` prints one line with CRLF and returns 0 via the PSP. A near callee checks the stacked count and table pointer, both offsets, the zero sentinel, both strings including NULs, all guards and spare bytes. The caller checks stack cleanup. `AmigX`, no arguments, `''`, `Amiga OS` (two arguments) and 125 ASCII zeros must each return 2 with empty combined output. Not run by the ROM smoke tests. |
| [test-startup-env-copy.com](../tests/fixtures/test-startup-env-copy.asm) | `STARTUP ENV COPY OK` | On host and vamos at 72 and 640 KiB, one run checks `00 00` and `X=1\0Y=2\0\0` in exact fits of 2 and 9 bytes. Capacities 1 and 8 must remain unchanged with no partial copy. A lone NUL in byte 16 must not match the next byte outside the record. Checks both sources, guards, spare bytes, indices and stack. One line and status 0 via the PSP, or 2 silently on assertion failure. Not run by the ROM smoke tests. |
| [test-startup-alloc.com](../tests/fixtures/test-startup-alloc.asm) | `STARTUP ALLOC OK` | On host and vamos at 72 and 640 KiB, reserve 2 bytes, refuse `FFFFh` (wrap), `8000h` (unsigned excess) and 7 (one over), accept 6 exactly, then refuse 1. Check carry, DX:AX, stack, odd cursor, four guards and all eight pool bytes after each request. One line and status 0 via the PSP, or 2 silently on assertion failure. Not run by the ROM smoke tests. |
| [test-startup-version.com](../tests/fixtures/test-startup-version.asm) | `STARTUP VERSION OK` | On host and vamos at 72 and 640 KiB, synthetic major 2 leaves both indices and a guarded buffer untouched. The live DOS 3.30 reply and synthetic major 4 each yield 11 bytes (`C:\APP.COM` and NUL). Checks the header, end indices, remaining count, guards, spare bytes, ES and stack. One line with CRLF and status 0 via the PSP, or 2 silently on assertion failure. Not run by the ROM smoke tests. |
| [test-startup-name-boundary.com](../tests/fixtures/test-startup-name-boundary.asm) | `STARTUP NAME BOUNDARY OK` | On host and vamos at 72 and 640 KiB, reject `C:\EDGE.COMX` with a NUL just outside the record, then copy `C:\EDGE.COM` including the NUL in byte 16. Check the refused buffer immediately and again after the copy, both sources and adjacent bytes, guards, spares, indices, counts and stack. One line with CRLF and status 0 via the PSP, or 2 silently on assertion failure. Not run by the ROM smoke tests. |
| [test-startup-quoted-argv.com](../tests/fixtures/test-startup-quoted-argv.asm) | `STARTUP QUOTED ARGV THREE OK` or `STARTUP QUOTED ARGV TWO OK` | On host and vamos at 72 and 640 KiB, `Amiga OS` and `'Amiga OS'` give argc 3, `'"Amiga OS"'` gives 2, including the guest name. A near callee checks the stacked count and table pointer, follows each offset through the string’s NUL and checks the sentinel, unused storage and guards. After caller cleanup, one line with CRLF and status 0 via the PSP. `AmigX OS`, `'"Amiga OX"'`, no arguments, `''`, `Amiga`, `Amiga OS extra`, `'"Amiga OS'` and 125 ASCII zeros each return 2 with empty combined output. Not run by the ROM smoke tests. |
| [test-startup-separators.com](../tests/fixtures/test-startup-separators.asm) | `STARTUP SEPARATORS OK` | On host and vamos at 72 and 640 KiB, one no-argument run parses two local nine-byte tails with an inner space or tab. Each must consume the trailing CR and produce `Amiga\0OS\0` with two starts at relative offsets 0 and 6. Checks both sources, indices, tables, guards, spares and stack, rechecking the first result after the second parse. One line with CRLF and status 0 via the PSP, or 2 silently on failure. No shell tab transport or ROM probe run. |
| [test-startup-quoted-tab.com](../tests/fixtures/test-startup-quoted-tab.asm) | `STARTUP QUOTED TAB OK` | On host and vamos at 72 and 640 KiB, one no-argument run checks two local tails. The plain tab gives `Amiga\0OS\0` (starts 0 and 6); the quoted tab gives `Amiga\tOS\0` (start 0). Checks counts, offsets, NULs, sentinels, unused storage, guards, sources, CR consumption, indices and entry stack. Rechecks the plain result after the quoted parse. One line with CRLF and status 0 via the PSP, or 2 silently on failure. No shell transport or ROM probe run. |
| [test-startup-quote-transition.com](../tests/fixtures/test-startup-quote-transition.asm) | `STARTUP QUOTE TRANSITION OK` | On host and vamos at 72 and 640 KiB, one no-argument run parses ` "Amiga\tOS"\tDOS` locally. The first tab survives and the second becomes NUL. Checks `Amiga\tOS\0DOS\0` through two near offsets (relative starts 0 and 9), count, sentinel, spares, guards, unchanged input, CR consumption, indices and stack. One line with CRLF and status 0 via the PSP, or 2 silently on failure. No shell transport or ROM probe run. |
| [test-startup-single-word.com](../tests/fixtures/test-startup-single-word.asm) | `STARTUP SINGLE WORD PLAIN OK` or `STARTUP SINGLE WORD QUOTED OK` | At 72 and 640 KiB on host and vamos, `Amiga` and `'"Amiga"'` each produce one `Amiga\0`. Checks the original PSP count, payload and CR, final indices, completed string count, guards, spare bytes and stack. Each run prints its own line once with CRLF and returns 0 via the PSP. No arguments, `''`, `'""'`, `AmigX`, `'"AmigX"'`, `Amiga OS`, `'"Amiga'`, `'Amiga"'`, `'"Amiga"X'`, `'Amig"'`, `'"Amig"X'` and 125 ASCII zeros each return 2 with empty combined output. Not run by the ROM smoke tests. |
| [test-startup-quoted-limit.com](../tests/fixtures/test-startup-quoted-limit.asm) | `STARTUP QUOTED LIMIT OK` | On host and vamos at 72 and 640 KiB, [123 ASCII zeros inside literal quotes](building.md#development-host) give one 124-byte string including NUL, one line with CRLF and status 0 via the PSP. No arguments, `'"Amiga"'`, 125 plain zeros, replacing the first or last digit or either quote with `X`, or moving the closing quote one byte early and appending `X` each return 2 silently. With 124 quoted zeros the CLI returns 10 and only `ALUDE: command tail exceeds 126 bytes` plus LF. Not run by the ROM smoke tests. |
| [test-startup-quoted-second.com](../tests/fixtures/test-startup-quoted-second.asm) | `STARTUP QUOTED SECOND OK` | At 72 and 640 KiB on host and vamos, `Amiga '"OS 3"'` and `'Amiga "OS 3"'` both yield `Amiga\0OS 3\0` (starts 0 and 6), one line with CRLF and status 0 via the PSP. Eight same-count changes to the words, spaces or quotes return 2 with empty combined output. So do no arguments, `Amiga OS 3`, `Amiga 'OS 3'`, a missing close, an extra word and 125 plain zeros. Not run by the ROM smoke tests. |
| [test-startup-quoted-middle.com](../tests/fixtures/test-startup-quoted-middle.asm) | `STARTUP QUOTED MIDDLE OK` | At 72 and 640 KiB on host and vamos, `Amiga '"OS 3"' DOS` and `'Amiga "OS 3" DOS'` both yield `Amiga\0OS 3\0DOS\0` (starts 0, 6 and 11), one line with CRLF and status 0 via the PSP. Twelve same-count changes to content, quotes or spaces return 2 with empty combined output, including moving the outside space inside the quotes or replacing it with `X`. So do no arguments, `Amiga OS 3 DOS`, `Amiga 'OS 3' DOS`, the Step 49 input without `DOS`, a missing close, an extra word and 125 plain zeros. Not run by the ROM smoke tests. |
| [test-startup-quoted-pair.com](../tests/fixtures/test-startup-quoted-pair.asm) | `STARTUP QUOTED PAIR OK` | At 72 and 640 KiB on host and vamos, `'"Amiga OS"' '"DOS 3"'` and `'"Amiga OS" "DOS 3"'` both yield `Amiga OS\0DOS 3\0` (starts 0 and 9), one line with CRLF and status 0 via the PSP. Nineteen same-count changes to the words, spaces or four quotes return 2 with empty combined output, including moving the outside space into either word. So do no arguments, four plain words, shell grouping alone, the first quoted word alone, quoting only one of the two arguments, a missing final quote, adjacent pairs without a space, an extra word, the Step 50 success case and 125 plain zeros. Not run by the ROM smoke tests. |
| [test-environment.com](../tests/fixtures/test-environment.asm) | `C:\APP.COM` | At 72 and 640 KiB, loads DS from the PSP environment pointer, checks the layout, prints the path directly and restores DS for CRLF. |
| [test-mov-imm-mem.com](../tests/fixtures/test-mov-imm-mem.asm) | `MOV IMM MEM OK` | At 72 and 640 KiB, checks guarded odd DS and BP-based SS stores, byte order and both CF/ZF states. Requires CRLF, empty stderr and status 0. Not run by the ROM smoke tests. |
| [test-moffs.com](../tests/fixtures/test-moffs.asm) | `AX OK` | Stores the DOS version with `A3`, reads the environment string count and reloads the version through a different DS with `A1`. |
| [test-ds-stack.com](../tests/fixtures/test-ds-stack.asm) | `DS STACK OK` | At 72 and 640 KiB, saves DS on the stack, checks the environment through a new DS, then restores DS and verifies both DS and SP before returning via the PSP. |
| [test-pop-mem.com](../tests/fixtures/test-pop-mem.asm) | `POP MEM OK` | At 72 and 640 KiB, pops into guarded odd words through DS and BP-based SS with DS changed. Checks CF, ZF and balanced SP, then returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-jmp-indirect.com](../tests/fixtures/test-jmp-indirect.asm) | `JMP INDIRECT OK` | At 72 and 640 KiB, jumps through AX, an odd DS word populated by `POP` and an SS word at BP with a failure offset at DS:BP. Checks CF, ZF, AX, SP and guarded words before returning 0 via the PSP. Not run by the ROM smoke tests. |
| [test-call-indirect.com](../tests/fixtures/test-call-indirect.asm) | `CALL INDIRECT OK` | At 72 and 640 KiB, calls through AX, an odd DS word and an SS word at BP with DS changed. Checks CF, ZF, AX, saved IPs, callee markers, SP and guards before returning 0 via the PSP. Not run by the ROM smoke tests. |
| [test-push-cs.com](../tests/fixtures/test-push-cs.asm) | `PUSH CS OK` | At 72 and 640 KiB, checks CF, ZF and the two SS words after `PUSH CS; CALL AX` with DS changed. Near `RET` and `POP AX` recover IP and CS separately. Checks the marker and entry SP, restores DS and returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-retf.com](../tests/fixtures/test-retf.asm) | `RETF OK` | At 72 and 640 KiB, checks the two SS words after `PUSH CS; CALL AX` with DS changed. Checks CF, ZF, a marker and restored SP after `RETF`, restores DS and returns 0 via the PSP. Not run by the ROM smoke tests. |
| [test-push-rm.com](../tests/fixtures/test-push-rm.asm) | `PUSH RM OK` | At 72 and 640 KiB, pushes two guarded odd words through DS and BP-based SS, with DS changed for the second push. Checks CF, ZF, pop order, sources and balanced SP before returning 0 via the PSP. Not run by the ROM smoke tests. |
| [test-dec-mem.com](../tests/fixtures/test-dec-mem.asm) | `DEC MEM OK` | At 72 and 640 KiB, decrements guarded odd DS and BP-based SS words with opposite carry inputs. Checks flags, both results, an untouched DS decoy and SP before returning 0 via the PSP. Not run by the ROM smoke tests. |
| [test-vectors.com](../tests/fixtures/test-vectors.asm) | `VECTORS OK` | At 72 and 640 KiB, checks all 256 ES:BX results, AX, DS and carry before restoring DS and returning via the PSP. Not run by the ROM smoke tests. |
| [test-set-vectors.com](../tests/fixtures/test-set-vectors.asm) | `SET VECTORS OK` | At 72 and 640 KiB, saves two vectors, replaces `00h`, checks the new value and untouched `01h`, restores and rechecks `00h`, then restores DS and returns via the PSP. Not run by the ROM smoke tests. |
| [test-les.com](../tests/fixtures/test-les.asm) | `LES OK` | At 72 and 640 KiB, loads ES:DI from an odd pointer using the PSP environment segment, copies a marker through an alias into the image, checks both guards and returns via the PSP. Not run by the ROM smoke tests. |
| [test-lds.com](../tests/fixtures/test-lds.asm) | `LDS OK` | At 72 and 640 KiB, saves vector `06h` at an odd address, verifies a replacement and restores the original via `LDS DX,[saved]` and AH=25h. Checks DS, SP and the restored pair before returning via the PSP. Not run by the ROM smoke tests. |

For Step 39, separate host checks used isolated settings at 72 and 640 KiB. The control passed at each size. All 18 temporary source variants assembled under `build/` returned 2 with empty combined output at each size: missing or early double NUL, scanning a seventeenth byte, short length, wrong base, accepting a shortage, rejecting a fit, debiting a refusal, a partial write on each refusal, missing debit on success, shifted return offset, altered copy byte, skipped final NUL, overwritten spare, either guard damaged or altered sample trailer. These variants are not part of the suite.

For Step 40, the segment probe confirmed PSP:0002 bytes `00 12` and `00 A0` in isolated host runs at 72 and 640 KiB. At each size the control passed and 25 temporary source variants under `build/` returned 2 with empty combined output. They dropped carry, ignored or retained stale DX, used a signed limit, rejected equality, allowed an extra byte, returned the new offset, skipped the cursor update, omitted `STC`, changed refused AX or DX, damaged the cursor or one pool byte on each of four refusals, damaged each of four guards, changed the first write or shortened the last. These variants are not suite prerequisites.

For Step 41, isolated host runs confirmed PSP:0002 bytes `00 12` at 72 KiB and `00 A0` at 640 KiB. At each size the control passed and all 33 temporary source variants under `build/` returned 2 with empty combined output. They compared AH or AX, inverted the gate, rejected equality, accepted only equality, copied on major 2, clobbered live AL, changed SI, DI, length or a byte on skip, loaded the wrong pointer, altered each header byte after reading it, shifted the source, shortened either bound, omitted the NUL, copied the pad, omitted ES restoration, shortened the result or damaged individual buffer bytes and guards. These variants are not suite prerequisites.

For Step 42, isolated host runs confirmed PSP:0002 bytes `00 12` at 72 KiB and `00 A0` at 640 KiB. At each size the control passed and all 75 temporary source variants under `build/` returned 2 with empty combined output. They shortened or extended the scan by one, treated exhausted CX as a miss or hit regardless of ZF, altered the loaded header or name terminators, shifted or resized the copy, reduced capacity or changed result registers. Byte checks included each of the 16 guarded bytes on refusal, each of the 32 guarded bytes after success, a byte in each source and both outside sentinels. These variants are not suite prerequisites.

For Step 43, the segment probe confirmed PSP:0002 bytes `00 12` at 72 KiB and `00 A0` at 640 KiB in isolated host runs. At each size all three controls passed. Ten additional inputs with stray quotes, trailing text, empty words, extra spaces, tab or DEL returned 2 silently. The 58 temporary source variants under `build/` gave 110 silent status-2 results per size: 52 variants on both paths and three more on each path. Shared changes flipped each byte of the guarded path, arguments and table individually, or altered bounds, header, tail count, end position, CR, final NUL, sentinel, mode, stacked arguments, popped values or success marker. Plain-only changes kept the space, shifted the second argument or skipped its offset load. Quoted-only changes dropped the space, replaced it with NUL or cleared the unused fourth word. These variants are not suite prerequisites.

For Step 44, isolated host controls passed with PSP:0002 bytes `00 12` at 72 KiB and `00 A0` at 640 KiB. All 96 distinct temporary source variants under `build/` returned 2 with empty combined output at each size (192 negative runs). During the second parse, 66 variants flipped one byte each across the two 12-byte inputs and two 21-byte results, including guards. The others disabled either separator branch, changed input length, content, separators or CR, skipped either NUL, reduced capacity, omitted a pointer load, sentinel or count reset, or changed the CR address or returned SI, DI or CX. These variants are not suite prerequisites.

For Step 45, isolated host controls passed with PSP:0002 bytes `00 12` at 72 KiB and `00 A0` at 640 KiB. All 124 distinct temporary source variants under `build/` returned 2 with empty combined output at each size (248 negative runs). On the second parse, 68 variants each flipped one byte across both inputs and both results, including guards. Another 32 changed an input and its mirror together, including counts, quotes, tabs, content and CR. The remaining 24 altered split or retain behaviour, NULs, bounds, pointers, sentinels, count initialisation, quote mode, tab recognition or returned SI, DI or CX. These variants are not suite prerequisites.

For Step 46, isolated host controls passed with PSP:0002 bytes `00 12` at 72 KiB and `00 A0` at 640 KiB. All 104 distinct temporary source variants under `build/` returned 2 with empty combined output at each size (208 negative runs). Of these, 37 changed the input and its mirror together, including counts, quotes, tabs, suffix and CR. Another 44 flipped one byte each across the guarded input, output and table after parsing. The remaining 23 altered quote or tab handling, suffix copying, NULs, bounds, offset loads, sentinel, count, CR handling or returned registers. These variants are not suite prerequisites.

For Step 47, separate `test-psp.com` runs confirmed all 14 inputs on host and vamos at both sizes. The successful tails through CR were `06 20 41 6D 69 67 61 0D` and `08 20 22 41 6D 69 67 61 22 0D`. The next byte (`31h`) is the PSP probe’s entry opcode, followed by PSP:0002 (`00 12` at 72 KiB, `00 A0` at 640 KiB).

On the host, 48 distinct temporary source variants under `build/` tested the checks themselves. Ten changed individual bytes of the guarded result, 18 changed individual bytes of the expected tails, and 20 changed parsing, bounds, termination, counts, indices or stack balance. At each size, 23 variants affected both paths, 10 only plain and 15 only quoted. All affected runs returned 2 silently (142 negative runs across both sizes); the other 50 runs retained the correct line and status 0. These variants are not suite prerequisites.

For Step 48, separate `test-psp.com` runs confirmed all nine in-limit inputs on host and vamos at both sizes. The successful 131-byte dump starts with `7E 20 22`, then 123 copies of `30`, then `22 0D`. The remaining bytes are the PSP probe’s entry opcode `31` and the launch word `00 12` (72 KiB) or `00 A0` (640 KiB), also checked with `test-segments.com`.

At both host sizes a temporary output control showed `5B`, 123 copies of `30`, then `00 A5 A5 5D` (NUL, two spare bytes and right guard). Of 269 distinct damaged source variants under `build/`, 128 flipped one byte each in the guarded result and 128 in the expected tail, never the live PSP. The other 13 changed capacity, quote handling, CR handling, indices, counts, NUL or stack balance. All returned 2 with empty combined output at each size (538 negative runs). These controls and variants are not suite prerequisites.

For Step 49, separate `test-psp.com` runs confirmed all 16 launches on host and vamos at both sizes. Both successful spellings gave `0D 20 41 6D 69 67 61 20 22 4F 53 20 33 22 0D`. The first `0D` is the count, the last is CR. The dump ends with the PSP probe’s entry opcode `31` and PSP:0002 (`00 12` at 72 KiB, `00 A0` at 640 KiB), also checked with `test-segments.com`.

At both host sizes a temporary binary output control showed `41 6D 69 67 61 00 4F 53 20 33 00` and near offsets `0271h` and `0277h`. Of 56 distinct damaged source variants under `build/`, 22 flipped individual bytes of the guarded result and start table, including spare storage, and 15 flipped bytes of the expected tail, not the PSP. The other 19 changed parsing, capacity, termination, starts, indices, counts or stack balance. All returned 2 silently at each host size (112 negative runs). These controls and variants are not suite prerequisites.

For Step 50, separate `test-psp.com` runs confirmed all 21 launches on host and vamos at both sizes. Both successful spellings gave `11 20 41 6D 69 67 61 20 22 4F 53 20 33 22 20 44 4F 53 0D`. Unlike Step 49, PSP:008Eh is a space, not CR. The dump ends with the PSP probe’s entry opcode `31` and PSP:0002 (`00 12` at 72 KiB, `00 A0` at 640 KiB), also checked with `test-segments.com`.

At both host sizes a temporary binary output control showed `41 6D 69 67 61 00 4F 53 20 33 00 44 4F 53 00` and near offsets `02B3h`, `02B9h`, `02BEh`. Of 77 distinct damaged source variants under `build/`, 28 flipped individual bytes of the guarded result and start table, including spare storage, and 19 flipped bytes of the expected tail, not the PSP. The other 30 changed bounds, quote or space handling, suffix copying, termination, starts, indices, counts or stack balance. All returned 2 silently at each host size (154 negative runs). These controls and variants are not suite prerequisites.

For Step 51, separate `test-psp.com` runs confirmed all 32 launches on host and vamos at both sizes. Both successful spellings gave `13 20 22 41 6D 69 67 61 20 4F 53 22 20 22 44 4F 53 20 33 22 0D`. PSP:008Dh opens the second word. The dump ends with the PSP probe’s entry opcode `31` and PSP:0002 (`00 12` at 72 KiB, `00 A0` at 640 KiB), also checked with `test-segments.com`.

At both host sizes a temporary binary output control preserved the probe’s data addresses and showed `41 6D 69 67 61 20 4F 53 00 44 4F 53 20 33 00` and near offsets `02A3h`, `02ACh`. Of 81 distinct damaged source variants under `build/`, 26 flipped individual bytes of the guarded result and table, including spares, and 21 flipped bytes of the expected tail, not the PSP. The other 34 changed bounds, quote transitions, per-word state, spacing, termination, offsets, indices, counts or stack balance. All returned 2 silently at each host size (162 negative runs). These controls and variants are not suite prerequisites.

See [instruction coverage](architecture/instruction-coverage.md) for the exact supported forms and [runtime notes](architecture/runtime.md) for flags and memory effects.

## Reproducing the CPU test vectors

Normal tests use [checked-in vectors](../tests/8088.inc) offline. They don’t need Python or a corpus download to generate vectors. To reproduce the selection, put the [listed `.json.gz` files from the pinned revision](research/engines.md#test-only-data-singlesteptests8088) in `build/8088/`, then run:

```sh
python3 tools/select-8088.py build/8088 | cmp - tests/8088.inc
```

## Interactive baseline

The [text guide](interactive.md) covers display options. Source probes in
tests/dos are original NASM 8086 flat binaries. `tests/text.c` checks
scroll direction and clipping, repetitions, bytes, attributes and cursor.
`tests/render.c` counts paint callbacks for stable pages, blinking, page
selection and cursor changes. Keyboard tests include repeated peeks,
extended byte order and cancellation after overflow. The CLI exercises
memory, BIOS, BDA and private file access. The scripted host test also
exercises save-as, output isolation, cancellation and forced handle
replacement. The test fixtures run without supplying TED.

### Synthetic timing

Run `make bench-text`, then `make build/bench-text-68k` and
`build/vamos/bin/vamos -S -C 68000 -m 2048 -- build/bench-text-68k`.
Totals are one sample per workload. Linux x86-64 uses cc -O2 and process
clock milliseconds. The soft-float 68000 build uses -Os and DOS DateStamp
ticks under vamos with 2 MiB, with no PAL/NTSC DMA or actual screen.
The interpreter test loops on a short jump. The paint callback writes to
four ordinary arrays, so these figures exclude real display scheduling.

| Work | Iterations | Cells painted | Linux ms | vamos ticks |
|---|---:|---:|---:|---:|
| Guest branch | 200000 | 0 | 5.176 | 77 |
| Forced full | 300 | 600000 | 25.207 | 299 |
| Stable | 300 | 0 | 1.577 | 11 |
| One changed cell | 300 | 300 | 1.772 | 12 |
| Synthetic dirty list | 300 | 300 | 0.467 | 2 |
| Scroll and rewrite | 300 | 576300 | 23.798 | 277 |

The dirty-list comparison assumes perfect knowledge of each changed cell.
It omits the interpreter cost of discovering aliases and in-place updates,
and cursor, blink and page invalidation. Snapshot comparison keeps ordinary
writes cheap. Revisit this trade-off with real Chip RAM measurements.
The live native backend checks time at execution slices and targets a
40 ms minimum interval, with forced presentation on blocking reads and
exit. Empty keyboard probes yield after four misses. Neither target frame
rate nor hardware keystroke latency is measured here.

The 68000 build reports 32,788 bytes for all guest pages and state, 4,008
for a snapshot and 64,000 bytes of Chip plane payload (640×200×4/8).
The original 256×8 glyphs occupy another 2,048 bytes. Pages prefer Fast if
configured, then any RAM. On a Chip-only A500 the pages must also fit Chip.
The file option adds a separate document allocation. Add OS objects,
screen allocation overhead, executable, stack and guest RAM before sizing
a real machine. The build after the keyboard and document fixes has a 54,616-byte Hunk on disk.
A file size does not measure free memory.

### What ran

* Linux shell tests used piped input. A separate pseudo-terminal test
  redirected the edit to an output pipe with the UI on stderr, verified
  aZb and restoration of the original terminal state. A burst of 60
  ordinary keys followed by Ctrl+C ended the drawing probe with status 10.
* The 68000 vamos suite checks COM status, screen logic and CLI streams.
  Its replacement libraries cannot demonstrate native Intuition rendering.
* FS-UAE Kickstart 1.3 34.5 CLI checks cover startup and redirected I/O
  with both the expanded and 512 KiB Chip A500 profiles. During backend
  development a separate stock-profile palette boot returned 10. With
  the explicit [128 KiB guest and 32 KiB reserve](hardware-testing.md#interactive-text-check)
  a separate palette boot reached the completion marker with status zero.
  This demonstrates the screen path and clean return. The cause of the
  first failure and the appearance of individual glyphs remain unverified.
* A separate private test build replaced **only** the Amiga input poll
  with scripted BIOS words while the screen was open. In the 512 KiB
  profile a native AmigaDOS source containing ab stayed intact, a distinct
  output contained aZb, and the status was zero. This tests the save path.
  The stock binary still needs manual raw-key and visual testing.
* No physical Phase 2 measurements yet. Record PAL and NTSC separately.
  Existing physical results apply only to their earlier releases.

### FreeDOS return-code reference

I assembled the original video_cursor, video_memory, video_scroll and
video_hello fixtures and compared their exact COM files with the inputs
on a private FreeDOS boot floppy. Bochs used 8 MiB, a Willamette CPU
profile (CPUID 00000F12h), VGA with VBE and the LGPL VGA BIOS.
One isolated batch recorded READY, then saved the shell error level
immediately after each probe to a separate file. Both FATs and the
cluster owners were checked after the timed spin. Each file held
30 0D 0A hex and the final DONE marker was present.

This is a comparison of reported status only. In particular, the cursor
probe assumes a specific hidden shape and register result. The other three
use a near RET to the PSP and the teletype case lacks a visual readback.
The automated ALUDE checks additionally compare the literal Hi and CRLF.
No firmware image or DOS distribution belongs in the test sources.

### Keyboard preview timing

For a host-only responsiveness check, start the drawing COM with
`--display=screen` on a fresh Linux pseudo-terminal in a private HOME.
Drain the first frame through the initial @. Write one byte at a time,
alternating lowercase x and y, using monotonic time from the master write
until the matching glyph reaches the master. At b2ed396, 24 sequential
samples measured **0.063 ms median** (0.056–0.292 ms range) on this
x86-64 Linux host with the normal optimized build. Escape returned zero
and the saved terminal flags matched. These are blocking-read forced
frames, excluding physical keyboard, monitor, PAL/NTSC and Amiga input.
The 40 ms paced path applies to ordinary ongoing execution. Use the
hardware checklist for the end-to-end comparison.

### Editor acceptance gate

The private [trial report](research/ted3.md) separates the production
Linux run, instrumented Intuition input and native AmigaDOS comparison.
The repository suites require only original applications. At 6bd737b
the host, isolated ASan/UBSan suite, full 68000 vamos CLI and CPU suites,
Hunk checks and both 1.3 smoke profiles passed. In vamos explicit checks
also compared the three bytes written by the replacement probe and
observed clean returns from the adapter and unsigned multiply probes.
A stale test Hunk from before the model-byte change rejected the updated
adapter fixture. Rebuilding ALUDE and all fixtures together and running
the complete suite fixed that version mismatch. The two CLI smoke tests
are separate from the screen trials.
