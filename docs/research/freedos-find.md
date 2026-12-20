# Phase 2C — FreeDOS FIND compatibility investigation

> This report describes Phase 2C. [Phase 2D](../../ROADMAP.md#phase-2d--bounded-directional-byte-copies) subsequently added the directional copies using original tests only. [Decision 0007](../decisions/0007-whole-segment-execution.md) supersedes this report's proposed opt-in execution policy and negative tests for mapped targets. [Phase 2E](../../ROADMAP.md#phase-2e--whole-segment-execution) implemented whole-segment execution and verified a jump to `3579h` with an original relocation probe. [Phase 2F](../../ROADMAP.md#phase-2f--register-exchange) added register exchanges including `87 F7` at `0118h`. [Phase 2G](../../ROADMAP.md#phase-2g--unpacking) added bare `LODSB`/`LODSW` and register-only `ADC` (`11 /r` and `83 /2 ib` with `mod=11b`), covering `11 C0`, `11 C9` and `83 D1 01` in the static analysis. Phase 2G also added register-only `NOT r16` (`F7 /2` with `mod=11b`), including `NOT AX` (`F7 D0`) from the static trace. An original [synthetic probe](../../tests/fixtures/test-unpack.asm) now tests relocation, overlapping expansion, a near-call fixup and execution in one run. It does not test the actual packer or its budget. FIND remains unsupported under ALUDE. [Phase 2L's independent FreeDOS runs](find-reference.md) subsequently confirmed the four filter predictions and recorded the child interrupt sequence. The coverage and proposed tests below are historical.

**Target:** the unmodified `BIN/FIND.COM` from FreeDOS 1.4 Base, `find` **3.0b LFN**, package revision **20260218.6**. **Not runnable today.** It passes ALUDE's COM format gate. With the initial SP of `FFFEh`, the first unsupported instruction is `STD` at `0114h` (file `+14h`), in the UPX unpacker. Neither an MZ loader nor stdin alone would get past startup.

**Recommendation:** keep this target, start with bounded directional byte copies in original COM fixtures, and require a separate decision on execution outside the loaded image. The program appears small enough for a 64 KiB **program block**, but not for today's single fixed segment semantics. This is static compatibility evidence, not a FIND run, a distribution proposal or a speed estimate.

## Which FIND?

- [FreeDOS](https://www.freedos.org/) → [software repositories](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/) → [1.4 Base package record](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/html/en/base/find/20260218.6/index.html) → [versioned find.zip](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/base/find/20260218.6/find.zip). This is Jim Hall's DOS line filter. The published size and SHA-1 (`30952a3989c7b554d658f0853fb901fa2838736c`) match. The revision notes translation updates, **not** a new compiler build. ZIP timestamps: executable 2024-09-29, nested `SOURCE/FIND/SOURCES.ZIP` 2019-07-03.
- The [FreeDOS files archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/dos/find/3.0/) also has the [2019 3.0b release](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/dos/find/3.0/find-lfn-3.0b.zip). Its `find-3.0/appinfo/find.lsm` names Eric Auer as maintainer and still says **3.0** (2007), as do the usage banner and decoded strings at `2D52h`. The old maintainer site could not be verified over HTTPS. Use the archived sources, not an assumed Git tag. The C, header and build files checked below match across archives. `MAKEFILE:10,22–23,38` selects Turbo C tiny COM and mentions `upx --8086 --best`, but the UPX invocation is commented out. The decoded program contains a 1988 Borland Turbo-C notice at `2B34h`. Strong correspondence, **not** a reproducible build or proof of exact tool versions. See [provenance and redistribution limits](engines.md#freedos-find--external-research-only).
- **The two 3.0b COMs differ.** Same compressed stream, but the older relocated fixup at `35CAh` uses `C1 04 08` (`ROL word [SI],8`, 80186+). The chosen one uses word load, `XCHG BL,BH`, subtraction and store instead. No post-8086 instruction identified on the traced path of the chosen build; not a certification of every branch. Earlier `3.0a` and `2.9/find-01nov2003` also have `UPX!` and the same initial `STD; REP MOVSB` obstacle. No unpacked release identified in this sample. A custom rebuild or the decoded payload is **not** the target.

## First acceptance case (predicted, not executed)

Supply the DOS equivalent of `FIND Amiga < NOTES.TXT > MATCHES.TXT`: shell redirects handles 0 and 1; only ` Amiga` goes in the PSP tail. No switches, filename, `LANG` or `NLSPATH`. Use these original ASCII bytes (`\r\n` means `0D 0A`):

```text
input:  Amiga one\r\nother\r\namiga\r\nTwo Amiga Amiga\r\nAmiga one\r\n
output: Amiga one\r\nTwo Amiga Amiga\r\nAmiga one\r\n
```

Expect exit **0**, no banner, filename header or extra newline. Case-sensitive substring, once per matching line, retaining duplicate lines. Empty input or only `amiga\r\n` → no output, **1**. A final `Amiga` without a newline is **not returned** by this line reader. Verify against an authorized reference DOS run before treating these as observed binary results.

### Tail, argv and shell are different layers

`src/main.c` prefixes each delivered argument with a space; [the policy](../decisions/0004-command-tail.md) never reconstructs quotes. These POSIX checks used only the project's `build/test-psp.com` (`./build/alude build/test-psp.com ARG | od -An -tx1`). Each captured count and payload below was followed by `0D 31` (CR, probe's entry byte). Last column is **static inference** from the guest parser, not probe output.

| POSIX spelling of ARG | PSP count (hex) | Tail including initial space | Turbo C / FIND interpretation |
|---|---|---|---|
| `Amiga` | `06` | ` Amiga` | One pattern; quotes not required |
| `'"Amiga"'` | `08` | ` "Amiga"` | Same pattern; quotes consumed |
| `'Amiga OS'` | `09` | ` Amiga OS` | Pattern `Amiga`, **filename** `OS`; not stdin |
| `'"Amiga OS"'` | `0B` | ` "Amiga OS"` | One multiword pattern |

Turbo C reads PSP `80h` and length+1 bytes from `81h` (`19A0–19BB`, `1A02–1A54`), recognizes `22h` grouping and outside-quote space/tab/CR separators, then builds argv. `FIND.C:92–139` takes the first non-switch argv entry, not raw quote characters. Do not change ALUDE's 126-byte tail contract for this case.

The [AmigaDOS Shell reference, Redirection](https://wiki.amigaos.net/wiki/AmigaOS_Manual:_AmigaDOS_Working_With_AmigaDOS#Redirection) documents space-prefixed `<file` and `>file`; its `?` example reads command arguments, not proof of raw stdin behaviour under nix13. `tests/kick13.sh` exercises `>DH0:...` and grouped arguments with quotes removed, **not** combined input/output or literal quotes. Candidate to check later with a trusted stream probe first: `ALUDE <RAM:notes.txt >RAM:matches.txt FIND.COM Amiga`. Unverified on the 1.3 CLI/Shell; check actual `Input()` bytes, output and argv separately. Neither path belongs in the guest tail.

## Static trace and compatibility matrix

Hex addresses are COM offsets (origin `0100`), **P** packed, **R** relocated unpacker, **U** decoded image, not offsets into the same file. Evidence follows the normal short-input branch with a valid minimal DOS environment. Tests and emulated responses below are proposals. Compare [coverage](../architecture/instruction-coverage.md), [memory rules](../architecture/runtime.md), `src/cpu/interpreter.c` and `src/dos/com.c`.

### Load and unpack

| Requirement | Evidence | ALUDE today | Gap | Proposed test |
|---|---|---|---|---|
| Flat COM, shared initial CS/DS/ES/SS, high SP | P `0100` starts `81 FC 36 36` (not MZ/ZM); `JA 0108` if SP > `3636`, else INT 20h. File fills `0100–1EF6` | 7,671 fits 1–65,278; `1000:0100`, SP `FFFE`; compare, branch, immediate moves supported | No MZ header or loader relocations; current format check suffices | Original COM with stack guard and both branch outcomes |
| Backward overlapping copy | P `0108–0117`: CX=`1DF7`, SI=`1EF7`, DI=`35D6`, `FD F3 A4 FC`. Reads `1EF7` (first zero past file) down to `0101`, writes `35D6` down to `17E0` | Data offsets legal, DF/string operations absent | **First fault P `0114`**; then repeated byte move and `CLD` | Directional fixture below; verify final SI=`0100`, DI=`17DF`, CX=0 on this geometry |
| Execute copied code | P `0118` `87 F7` swaps SI/DI; sign-extended SUB advances SI to `1817`; pushes `0100` twice, P `011F` jumps to R `3579` | No register XCHG; near jump rejected beyond `1EF6` even after copy | Independent execution-policy blocker before payload. Merely widening `image_end` would authorize holes | Copied original stub; uninitialized gap, adjacent byte, non-stub PSP and stack targets must still fault |
| Expand and fix up in place | R `3578–35BE`: literal `A4`, `AC/AD`, `11 C0`, `11 C9`, `83 D1 01`, `F7 D0`, `93/95/96`, `F3 A4`. R `35BF–35D5` scans 409 E8/E9 sites, swaps bytes (`86 DF`), adjusts operands, `RET` to `0100` | Near calls, loops, LEA and basic arithmetic exist, not these string, ADC, NOT or exchange forms | Forward matches can overlap; must read newly written bytes. Output `0100–3567` replaces entry and extends past file | Carry/refill edges, odd LODSW, repeated pattern expansion, adjusted near target and return; no stale instruction bytes |

### Turbo C before and after main

| Requirement | Evidence | ALUDE today | Gap | Proposed test |
|---|---|---|---|---|
| Version and PSP | U `0100` `8C CA` MOV DX,CS; `0102` CS override store; `0109` INT 21h AH=30h; `010B–0113` read PSP `02`, `2C`, load DS from DX | PSP end=`2000`, environment word zero; no segment moves/overrides or 30h | First decoded opcode unsupported too. Return guest version AL major/AH minor, preserve DX; major ≥3 takes program-path branch at `19C6` | Synthetic DOS 3.30 response, end paragraph and valid guest environment pointer |
| Save, replace, restore vectors | `012A→0240`: AH=35h for 00/04/05/06 returns ES:BX, AH=25h sets 00 to DS:DX=`CS:0236`; `0225→0283` restores all four via `C5` LDS | Intercepts INT, no vector service | Per-run guest values only; no host vector access or implied handler dispatch | Save/set/get/restore round trip, isolation between runs |
| Environment, argv and heap | `012D` LES, `0138–0176` ES reads and `F2 AE` scan to double NUL; `19CD–19FD` reads program name; `1A8B–1AD4` copies environment via near allocator `1BDA→1BA0/1B63→1C71` | One fixed segment, no environment | Need bounded separate environment, e.g. `00 00 01 00` then `C:\FIND.COM` and NUL. Parser also uses segment prefixes, `8F /0` POP memory, `F9`, `AA`, indirect `FF /4` JMP. No DOS heap allocation seen here | Empty environment with path and tail; missing terminators, bad segment, checked aliases; values loaded in ES need not be dereferenced |
| Block size, stack and BSS | `017A–01F0`: words `[3240]=1000`, `[323E]=0`; minimum check `(8236+1000)>>4` plus one = `0924` paragraphs. With PSP end as today requests ES=PSP, BX=`1000` at INT 21h/4Ah `01D6`; no CF branch. Sets SS=DS, SP=`0000` after shift; clears `3568–8235` | Block exists, no resize service; no `D3` shifts, CLI/STI, MOV SS, `F3 AA` | Model same-size success CF clear, preserve DX/CL, guest IF only. Stack pushes from zero to `FFFE`; heap starts at `8236` | Guard word and zero-fill endpoints, reject excess resize, check SP and IF |
| Indirect startup and time | `01F2–0219`: PUSH CS + `FF /2` call through `[355A]=02B0` ends `CB` RETF; argv/env; **INT 1Ah AH=00** `01FF` stores CX:DX; `[355E]=02B7` RET; `FF /6` pushes, call `02D8` | Neither far returns nor BIOS time | Checked CS:IP return and deterministic guest ticks (AL rollover not used), not hardware access | Bad far return must not consume stack; fixed tick pair and unchanged surrounding data |
| Termination | `0763–0774→196B`: zero initial exit count, `FF /1` DEC memory, `[3238/323A/323C]` point to RET `196A`; `1994→0220`, restores vectors, `[355C]=02B0`, AH=4Ch at `0234` | 4Ch already returns AL | Must get through cleanup first. Abnormal `02B8` writes handle 2, not a normal dependency | Preserve exit 0/1 through cleanup; invalid handle 2 remains distinct |

Other confirmed gaps on that startup path include direct accumulator moves (`A3` at U `0115`, `A1` at `01CC`, not ModR/M MOV), `1E/1F` PUSH/POP DS at `0240/0281`, `C4` LES, `F7 D9` NEG CX, `8E` segment loads and `26 AC` ES:LODSB at `19B4`. The allocator uses `83 D2 00` ADC DX,0 and `87 06 B5 2B` XCHG AX,[2BB5]. These are examples for targeted fixtures, not an exhaustive decoder specification.

### Minimal filter branch

| Requirement | Evidence | ALUDE today | Gap | Proposed test |
|---|---|---|---|---|
| Catalogue fallback and argument selection | `02FC→0F62`, `0FE6→28C1`, absent LANG → `0FF0→1142`; `KITTEN.C:189–214`. `0362–039C` checks switches and advances past pattern | No guest environment; register shifts and immediate memory stores missing | No catalogue file needed. Examples: `D1 E3`, `C7 /0`, `FF /0`, `F7 C6 01 00` at `1F7A` | No LANG, no catalogue open, one argument. Missing pattern → usage/1, unknown switch e.g. `/?` → usage/2 (`034D`, `037E`) |
| Drive and directory even without filename | `FIND.C:154–167`; `039F→280A`, `03AE→2840→280A/2823` before `03B9` | No AH=19h or 47h | Two current-drive queries (AL zero-based), then DL=0, DS:SI directory buffer, CF checked at `2831` | Synthetic C: (AL=2), root as empty ASCIIZ, CF clear; bound buffer, never consult host cwd |
| Raw stdin and flags | `03BB–03CD` passes handle 0 to `0A08`; `0C27→1494→1442`, `1450–145B→0E68` requests `2000` bytes at DS:`3FF0`, AH=3Fh. `2946–299C` INT 21h at `296B`, `9C` twice and POP memory capture CF | 3Fh explicitly rejected; `host_read` is program-path only | AX actual count, CF clear; zero EOF. `KITTEN.H:48–57` maps read/write directly to DOS wrappers, not CRT text I/O. Segment loads include scratch ES; validate actual accesses | Short fills splitting CRLF, EOF, zero request, bad full BX, guarded buffer and injected errors |
| Lines and matching | `KITTEN.C:507–570`, `14C4–1515`; `FIND_STR.C:137–210`, `0AF2–0B98`, `2A9E` strstr | No string scans/comparisons | `F2 AE`, `F3 A6`, NOT, XCHG, `83 /2` ADC memory for long counters. CR consumes next byte; LF or second CR finishes line. No Ctrl-Z test | Exact-case hit/miss, repeated hits, LF, split CRLF and unterminated last line |
| Counted stdout, result | `0BE1–0C18`: `C6 /0` appends CR/LF/NUL at line end, strlen excludes NUL, calls `0EA7→2946` with AH=40h BX=1; `0C77–0C91`, `0766–0774` invert hit boolean | 40h already returns AX=CX/CF clear; host failure fatal | Preserve bytes, no second CR translation. Caller ignores write result. KITTEN maps read CF to zero like EOF (`0E96–0EA0`); no reliable guest I/O error status | Exact redirected bytes and AL, no partial-success claim after host failure |

No IOCTL/redirection test, keyboard, video, direct port access or config read established on this path. The BIOS tick call **is** unconditional. `FIND.C` puts the dashed filename header and directory changes on the file branch (`03D9` onward); `/I` can request DOS `6502h` (`FIND_STR.C:96–120`), and valid LANG/NLSPATH can lead to catalogue opens. Exclude these, `/C /N /V`, help, interactive input, long and binary lines from first acceptance. In particular `get_line` can exhaust its 1,024-byte limit without success and still store a terminator; don't generalize the short-line prediction.

## Proposed order — no implementation in this phase

1. **Next slice only: bounded directional byte copies.** Original `tests/fixtures/test-copy.asm` (`cpu 8086`, test-only COM): set SI/DI to overlapping spans, `STD; REP MOVSB; CLD` to shift right, then forward-copy and emit the result through existing 40h. Check `ABCDE_` → `AABCDE` and separately forward expansion `A_____` → `AAAAAA` (sequential semantics, not `memmove`). Add only DF, `FD/FC`, `A4` and `F3 A4` with fixed DS=ES; verify SI/DI, CX (unchanged for bare A4), other flags, zero count, boundaries including `FFFF`, truncated/unsupported prefixes and deterministic budget exhaustion mid-repeat. Proposed charge: one budget unit per byte, minimum one even for CX=0. Keep fetch bounds unchanged and continue rejecting segment changes and 3Fh. Require host and 68000 vamos CPU/CLI passes; document budget semantics.
2. **Execution-policy gate.** Before enabling the relocated jump, decide whether to support bounded self-unpacking at all. Require an explicit opt-in, constrained initialized executable ranges and negative fetch/branch tests; retain current default. If unacceptable, seek an upstream unpacked 8086 release, not a silent substitution. Then add only demonstrated unpacker operations in small carry, exchange and string fixtures. Check synthetic relocation, expansion and fixups end to end.
3. **Startup gate.** Before any segment changes, design checked segment:offset translation for every fetch, target, stack word, operand, string and DOS buffer. Keep odd little-endian words, reject straddles, unmapped ranges and host pointers. Test PSP/environment, stack and far returns independently, then version/vector/block/tick subsets and CRT-like parsing/cleanup. Add virtual drive/root replies without host paths. No guest files without explicit drive roots, read-only policy and parent, volume and link escape tests.
4. **Stream gate.** Original redirected echo probe: 3Fh for full BX=0 only (else AX=6, CF set), preflight entire writable DS:DX/CX before consuming input. Separate host stream adapter, no path; CF clear and AX=actual, including short counts and zero EOF; CX=0 does no I/O. Prefer fatal range/host failure over silent EOF. Test POSIX pipes/files, Amiga `Read(Input(),...)` and existing stdout, never a blocking prompt. Close remaining demonstrated filter instruction gaps with small fixtures.
5. **Acceptance gate.** Only after trust review and an independent DOS reference capture, compare the pinned **packed** executable externally on host, vamos, then both Kickstart 1.3 ROM profiles; no upstream binary in tests, CI or deployment. Record memory, instruction budget and actual shell bytes before any hardware claim.

`8236h` = 33,334 bytes through the start of the heap including PSP; 32,202 bytes remain in a 64 KiB block for heap/stack (main alone subtracts `0328h`). The environment and host bookkeeping are extra. Plausible on 512 KiB, not measured; one million instructions may constrain unpacking plus input. Preserve plain 68000 `-m68000 -msoft-float -mcrt=nix13` at compile and link; no newer OS calls or direct hardware. Phase 2B's vamos and two FS-UAE 1.3 fixture passes are inherited evidence only. Physical confirmation stops at Phase 1C. This phase used host `make test`, the original PSP probe and static inspection only.

## Reproduction notes

Use a fresh temporary directory outside the checkout. Check the [provenance record](engines.md#freedos-find--external-research-only), hashes and both ZIP directories before reading selected members. No extraction by archive-supplied path, installer, build script, emulation or execution of downloaded programs. Commands below consolidate the inspection; `ndisasm` is the existing NASM 3.02 tool. Remove only the temporary research files afterwards.

```sh
nd="$PWD/build/tools/nasm/3.02/bin/ndisasm"
t=$(mktemp -d /tmp/alude-find.XXXXXXXX) && cd "$t" || exit 1
base=https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files
curl -fsSL "$base/repositories/1.4/base/find/20260218.6/find.zip" -o find.zip
curl -fsSL "$base/dos/find/3.0/find-lfn-3.0b.zip" -o release.zip
shasum -a 256 find.zip release.zip
unzip -l find.zip; unzip -l release.zip
unzip -p find.zip SOURCE/FIND/SOURCES.ZIP > sources.zip
unzip -l sources.zip
unzip -p find.zip BIN/FIND.COM > FIND.COM
unzip -p release.zip find-3.0/bin/find.com > release.com
file FIND.COM release.com; od -Ax -tx1 -N96 FIND.COM
cmp -l FIND.COM release.com | head -25
"$nd" -b16 -o0x100 FIND.COM | head -15
"$nd" -b16 -o0x3578 -e0x1d99 FIND.COM
"$nd" -b16 -o0x3578 -e0x1d99 release.com
```

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| find.zip | 102855 | `75dd5bf90821b9ecff67fad36d9da342e48bfb1073e1835e53c9bf560ac5099c` |
| BIN/FIND.COM | 7671 | `0cf1515263147cdb2de7d214e6685c5a208dd5504f8890e09b996ea14aee9fa8` |
| SOURCE/FIND/SOURCES.ZIP | 75301 | `e8eba6e769dc7590ac0247c44456489d32ea661713cc7b3a7b7911e0fda7cf57` |
| Nested FIND.C | 10088 | `843a122bbbd66264bde396f688aa49293c9cbdf98f4a4b2da293f5444bad0d6d` |
| Nested FIND_STR.C | 6916 | `87fbca786ac82156c17fe4fc0d81e8f53e3a92cb0077691e5a56c2fa812ddb40` |
| Nested KITTEN.C | 14140 | `c9b6cdd0a19f6bf8d013ecb2db76cea267ba6ac75af864806ee64c22c095b560` |
| Nested KITTEN.H | 1917 | `57e4bf63d1ab5d1a8ab2b1bc65a1e66e6cbc5e3d56e316c6e166272c13056b24` |
| Nested MAKEFILE | 1314 | `bad5cf5307f4585d1ab23b4509688dd4087f5d018e9c97d585953b6e60126e80` |
| release.zip | 102881 | `6c7f743363b0a34b4abb3d9b3c06f4d3565f6bb98823039553255d3098c23c93` |
| find-3.0/bin/find.com | 7668 | `bd05c7a26bf20b9bcc2ad03b257b35188800a3e452379035e0f5b9ef5d0d7551` |
| Decoded after fixups, analysis only | 13416 | `a1f902a607b2f628729c01899af948b8430f59ef44406abe36c3cdd92c8bc90d` |
| 3.0/find-lfn-3.0a.zip | 97230 | `6799e04cbdccbd830320c92a09921af68605b38fcf399a56dfb2a8d6e8287b2e` |
| Its find-3.0/bin/find.com | 7717 | `75f7c27b71d68bf176c77de54e840ae74c788bd939b83c7843c2291caf8bcdbc` |
| 2.9/find-01nov2003.zip | 33499 | `145c58678651fc53ffb0369c958f56e246e9a26e7d648af482c5bb90be238b6b` |
| Its bin/find.com | 4870 | `bca39bea45c2e2c45635d5c0d8c141da2c8fcfa8cb2074d0463d0a55c80c1eb7` |

For the older comparisons use the last two archive paths under `$base/dos/find/`; `UPX!` at file `+22h` and `+24h` respectively. Recheck member identities and source lines without installing anything:

```sh
python3 - <<'PY'
from hashlib import sha256
from zipfile import ZipFile
s, r = ZipFile('sources.zip'), ZipFile('release.zip')
for name in 'FIND.C FIND_STR.C KITTEN.C KITTEN.H LFNAPI.C MAKEFILE TURBOC.CFG IO95/README IO95/FIND95.C IO95/OPEN95.C'.split():
    data = s.read(name)
    assert data == r.read('find-3.0/source/find/' + name.lower())
    print(name, len(data), sha256(data).hexdigest())
PY
unzip -p sources.zip FIND.C | nl -ba
```

### Checking the decoded offsets without running the stub

`UPX!` at file `+22h`; packed bytes `[38h,1D99h)` map to `1817–3577`. The following independent data calculation applies only to the pinned stream. It uses the bit order inferred from R `35B1–35BE` (little-endian 16-bit refills, high bit first), then the E8/E9 correction from R `35BF`. The **pre-fixup** Adler-32 and packed Adler-32 match the little-endian fields at file `+2Ah` and `+2Eh`. There are 3,362 literals and 2,138 matches, 38 longer than their backward distance.

```sh
python3 - <<'PY'
from pathlib import Path
from hashlib import sha256
from zlib import adler32
b = Path('FIND.COM').read_bytes()
assert sha256(b).hexdigest() == '0cf1515263147cdb2de7d214e6685c5a208dd5504f8890e09b996ea14aee9fa8'
packed = b[0x38:0x1d99]
assert packed == Path('release.com').read_bytes()[0x38:0x1d99]
assert adler32(packed) == int.from_bytes(b[0x2e:0x32], 'little') == 0x08bf172d
src, out = iter(packed), bytearray()
def bits():
    while True:
        w = next(src) + 256 * next(src)
        for k in reversed(range(16)):
            yield (w >> k) & 1
bit = bits().__next__
def code():
    v = 1
    for _ in range(16):
        v = (2*v + bit()) & 65535
        if bit() or not v:
            return v
    raise ValueError
while len(out) <= 13416:
    if bit():
        out.append(next(src))
        continue
    v = code()
    if not v:
        break
    if v != 2:
        distance = 1 + ((256*(v-3) + next(src)) & 65535)
    n = 2*bit() + bit() or code() + 2
    assert 0 < distance <= len(out)
    for _ in range(n + 1 + (distance > 3328)):
        out.append(out[-distance])
assert len(out) == 13416
assert adler32(out) == int.from_bytes(b[0x2a:0x2e], 'little') == 0xe0a35026
j = 0
for _ in range(0x199):
    while out[j] not in (0xe8, 0xe9):
        j += 1
    j += 1
    rel = (int.from_bytes(out[j:j+2], 'big') - 0x100 - j) & 65535
    out[j:j+2] = rel.to_bytes(2, 'little')
    j += 2
print(sha256(out).hexdigest())
Path('payload.bin').write_bytes(out)
PY
"$nd" -b16 -o0x100 payload.bin
"$nd" -b16 -o0x1442 -e0x1342 payload.bin | head -10
```

Restart decoding at known branch/call destinations (`-e` = U offset minus `0100h`), and inspect indirect pointer words as data. For example linear decoding through the table before `1442` misleadingly shows port input at `1444`; the actual call to `1442` starts `PUSH BP; MOV BP,SP`. Neither linear opcode counts nor strings prove reachability.
