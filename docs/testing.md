# Running the ALUDE tests

Run commands from the repository root. See the [build guide](building.md) for prerequisites. The host tests need no Amiga tools. The 68000 tests need the cross-compiler, but only the FS-UAE test needs a Kickstart ROM. For real machines use the [hardware checklist](hardware-testing.md).

## Host regression suite

```sh
make test
```

This builds the host CLI, examples, test executables and DOS probes. It runs the allocation, RAM policy, configuration, guest memory, DOS block, COM startup, CPU, ownership and CLI checks. For a separate sanitizer run see the [tooling notes](research/tooling.md).

## 68000 regression suite in vamos

After setting up the [Amiga cross-compiler](building.md#amiga-cross-build), use Python 3.11–3.14 to install the optional tools locally:

```sh
python3 -m venv build/vamos
build/vamos/bin/python -m pip install 'amitools[vamos]==0.10.2' machine68k==0.5.3 greenlet==3.5.6
make test-amiga
```

This runs the 68000 binaries with replacement OS calls. It covers the same areas as the host suite except the host-only CLI ownership test. The platform allocation test substitutes recording functions for `AllocMem`, `FreeMem` and `AvailMem`. It verifies the requested flags and sizes, not where a real Amiga places the memory.

## Kickstart 1.3 in FS-UAE

Use FS-UAE (tested with 3.1.66) and your own Kickstart 1.3 revision 34.5 ROM. Put one `.rom` in the ignored `roms/` directory or set `KICK13` to the file path. Set `FS_UAE` to override the macOS app or `fs-uae` command. No ROM is included or used by CI.

```sh
make test-kick13                  # A500, 1 MiB Chip + 8 MiB Fast
STOCK_A500=1 make test-kick13     # A500, 512 KiB Chip only
```

Each invocation of [the smoke test](../tests/kick13.sh) boots two fresh directories and checks the ROM revision and CPU configuration in both logs:

1. With no settings file, run the ten terminating examples and compare redirected output byte for byte. This excludes `LOOP.COM`, which deliberately exhausts the execution budget.
2. On a separate drive, set both RAM bounds to 73 KiB in `S:ALUDE.cfg`. Run the [Program Segment Prefix (PSP) probe](../tests/fixtures/psp.asm) and check for `40 12` at PSP:0002. This value cannot result from the default allocation sequence.

Logs and drives remain under `build/kick13.*/`. These are ROM CLI smoke tests, not the CPU suite, a Workbench installation or a physical Amiga test.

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

Both CLI suites require silent success for `SHL AX,CL; RET` at CL=0. At `0100h`, a lone `D3` at EOF (zero-filled ModR/M), `SHL word [FFFFh],CL` and `SAR AX,CL` must report unsupported `D3`; `SHL BX,1` and `REP SHR AX,CL` report `D1` and `F3` respectively. After `MOV CL,4; SHR AX,CL`, `HLT` must report `F4` at `0104h`. Each diagnostic returns 10.

For [NEG](architecture/runtime.md#register-negation), both CPU suites check ten inputs on each word register with incoming FLAGS all clear and all set. Only the two instruction bytes are mapped. Separate tests cover `NEG CX` across IP wrap followed by `JO`, zero and exact budgets, truncated ModR/M and displacements, a displacement starting at `FFFFh` and unsupported forms. Both CLI suites require status 10 and an unsupported opcode at `0100h` for `NEG word [FFFFh]` (`F7`) and `NEG AL` (`F6`).

For [ES:LODSB](architecture/runtime.md#directional-loads), both CPU suites check both directions, SI and IP wrap, the last mapped byte, a live ES from `MOV ES,DX` and a following bare byte or word load through DS. They check single steps and uninterrupted execution, zero and exact budgets, missing instruction bytes, all 255 rejected followers and a data fault that leaves the earlier ES load intact. Both CLI suites require status 10 for `26 AD` and a lone `26` at EOF (unsupported `26` at `0100h`), and for `ES:LODSB` after loading ES=`FFFFh` (invalid memory access at `0105h`).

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

For [memory POP](architecture/runtime.md#popping-a-word-into-memory), both CPU suites compare all registers, FLAGS and the entire test window for all 256 ModR/M bytes (24 accepted, 232 rejected). Tests cover odd and wrapped offsets, IP and SP wrap, truncated encodings including `/1`, rejected prefixes, exact budgets and later faults. Shortening either word to zero or one byte must leave SP and memory intact; retrying with both bytes mapped must succeed. Alias tests cover equality, one-byte overlap in both directions and replacing the next instruction with `INT 21h` in a two-unit run.

Both CLI suites require status 10 for `8F C0` and `8F 0E FF FF` (unsupported `8F` at `0100h`), `POP word [FFFFh]` (invalid memory at `0100h`) and `MOV SP,FFFFh; POP word [0200h]` (invalid memory at `0103h`).

For `FF`, both CPU suites compare full CPU state and all 128 bytes in the test window across 256 ModR/M values (120 accepted, 136 rejected). The accepted cases are 24 [memory decrements](architecture/runtime.md#decrementing-a-memory-word), 32 [near indirect calls](architecture/runtime.md#near-indirect-calls), 32 [near indirect jumps](architecture/runtime.md#near-indirect-jumps) and 32 [word pushes](architecture/runtime.md#pushing-a-register-or-memory-word). Only calls write a return IP. Short maps distinguish truncated instructions, missing source bytes and unmapped CS targets. Tests cover DS versus BP-based SS, `JMP SP` without a mapped stack, prefixes, wrap, retry, self-jumps and a pointer patched by `POP`. Jumping to a final mapped `CD` takes one unit; only the next unit faults on the missing vector. At `FFFFh`, `CD` can instead fetch its vector at `0000h`.

For `DEC m16`, both CPU suites check nine word inputs with FLAGS all clear and all set, including carry opposite to borrow, low-byte parity, whole-word zero and signed overflow. A wrapped BP+SI address selects SS even with an invalid stack pointer. With zero or one byte mapped the word and FLAGS stay intact; mapping both allows retry. Tests cover `FFFEh` versus `FFFFh`, truncated displacements, IP wrap, rejected prefixes, exact budgets and a later fetch fault. Through a DS alias, `21CEh` becomes `21CDh`: one unit stops before the new `INT 21h`, two execute it.

Both CLI suites require silent success for `DEC word [0200h]; RET` in a zero-filled COM window beyond the file. They require status 10 at `0100h` for `DEC word [FFFFh]` (invalid memory, value `00`) and for `FF C8` and `FF 06 FF FF` (unsupported opcode, value `FF`).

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
| [test-environment.com](../tests/fixtures/test-environment.asm) | `C:\APP.COM` | At 72 and 640 KiB, loads DS from the PSP environment pointer, checks the layout, prints the path directly and restores DS for CRLF. |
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

See [instruction coverage](architecture/instruction-coverage.md) for the exact supported forms and [runtime notes](architecture/runtime.md) for flags and memory effects.

## Reproducing the CPU test vectors

Normal tests use [checked-in vectors](../tests/8088.inc) offline. They don’t need Python or a corpus download to generate vectors. To reproduce the selection, put the [listed `.json.gz` files from the pinned revision](research/engines.md#test-only-data-singlesteptests8088) in `build/8088/`, then run:

```sh
python3 tools/select-8088.py build/8088 | cmp - tests/8088.inc
```
