# Engine and licence review

Source inspection, not a benchmark or a full legal audit. Links pin the GitHub trees inspected. No upstream emulator code, ROMs or DOS images are included. The only external test data is the selection documented below. No candidate demonstrated a 68000 translation backend. Performance on the target is unknown for all of them.

| Candidate | Coverage and portability | Reuse assessment |
|---|---|---|
| [EMU2](https://github.com/dmsc/emu2/tree/9d8698d) | Closest model: C, 8086/186 with some later behaviour, COM/MZ, PSP, DOS files, console and EXEC on Unix. `src/cpu.c` uses bytewise little-endian words (odd addresses OK), but static registers, global memory (`0x110000` bytes in `src/loader.c`), timers and host integration. | Best behavioural reference. Extracting a reentrant core and replacing Unix I/O and memory would be substantial. GPLv2 text; `src/cpu.h` credits PCemu. Check original grants before reuse; don't assume “or later”. |
| [8086tiny](https://github.com/adriancable/8086tiny/tree/c79ca2a) | MIT. Small C XT interpreter, BIOS tables, disk images, optional SDL, not a DOS layer. `8086tiny.c` uses `0x10fff0` RAM plus I/O, native word casts and overlaid registers. | Little-endian and odd-word assumptions unsafe on 68000. Dense macros make repair, verification and separating decode for translation costly. |
| [XTulator](https://github.com/mikechambers84/XTulator/tree/211791d) | C 8086/186, PC peripherals, SDL; needs guest DOS. CPU headers account for big endian; byte bus avoids raw odd words. `XTulator/memory.c` uses five pointer tables per MiB of byte addresses (~20 MiB at 32 bits) before RAM. | CPU structs are interesting; replace the bus and separate devices before reuse. CPU headers say GPL-2.0-or-later. |
| [DOSBox Staging](https://github.com/dosbox-staging/dosbox-staging/tree/e3956e8) | Extensive x86 including protected mode, DOS, BIOS and devices. Modern C++/SDL and PC-sized RAM. `src/utils/mem_unaligned.h` uses memcpy helpers; audit endian conversion separately. | Good semantics and dynamic-core reference, too much integration and memory for the baseline. GPL-2.0-or-later with separately licensed dependencies (see `LICENSE`). |
| [DOSBox Pure](https://github.com/schellingb/dosbox-pure/tree/99ddb85) | [Now on Codeberg](https://codeberg.org/schelling/dosbox-pure). DOSBox CPU/DOS/device stack packaged for libretro. `include/mem.h` has big-endian and strict-alignment paths. | Similar memory and porting costs; frontend integration and existing dynarecs don't solve 68k code generation. GPL-2.0-or-later; check individual files. |
| [RetroTick](https://github.com/lqs/retrotick/tree/41d35ce) | TypeScript x86/ARM interpreter with partial DOS/Win APIs. Browser heap and JS memory operations aren't portable C memory primitives. | Useful interception examples, not a small 68k runtime or translator. CC0-1.0 for project code, **not** permission to redistribute demo applications. |
| [WineVDM](https://github.com/otya128/winevdm/tree/b88d7f8) | Win16 CPU emulation and Wine-derived Win32 forwarding, not a standalone DOS engine. Depends on Windows host layout and libraries. | Not a candidate for a small big-endian host. GPLv2 root text; review Wine and CPU subtrees separately before any use. |
| [KvikDOS](https://github.com/pts/kvikdos/tree/a1c84a0) | GPL-2.0-or-later. Headless real-mode DOS translation, Linux KVM on x86, native guest instruction execution. | Interesting file/PSP behaviour, but its speed depends on unavailable hardware. No portable decoder, alignment model or translation path. |
| [FreeCOM](https://github.com/FDOS/freecom/tree/352c845) | GPLv2 text. DOS command shell, consumes DOS services rather than supplying a CPU or kernel. | Possible future guest workload only; host endian, alignment, JIT and footprint comparisons don't apply. |

**Recommendation:** implement the tiny reference interpreter independently. Keep a register-state seam at software interrupts, use byte loads, and measure on target before expanding or replacing it. Revisit extraction if the cost of instruction correctness outweighs the port and licence costs. Validate defined state changes against hardware, not bus timing or prefetch equivalence.

## AmigaOS compatibility reference: Execintosh

[Execintosh](execintosh.md) runs 68k Macintosh code natively, so it is not an x86 engine candidate. Revisit its trap census, diagnostic history and display updates for DOS compatibility work and its Toolbox implementation for Win16 planning. GPL-3.0; documentation review only, no imports.

## Test-only data: SingleStepTests/8088

[Revision `8c57917bdb99550f4e3a1f90cef0d0f499f6aaf9`](https://github.com/SingleStepTests/8088/tree/8c57917bdb99550f4e3a1f90cef0d0f499f6aaf9), Daniel Balsom's AMD D8088 hardware captures (Arduino8088/MartyPC). Source files under `v2/`, each with suffix `.json.gz`: `04`, `05`, `2C`, `2D`, `3C`, `3D`, `40`, `48`, `FE.0`, `FE.1`, `A9`, `54`, `8D`. Keep only selected instruction bytes and state projections with source indices in `tests/8088.inc`; no upstream tools, queues, cycles or full archives. These are test inputs, not part of either ALUDE executable.

Copyright (c) 2024 SingleStepTests. The root `LICENSE` (MIT) permits copying, adaptation and redistribution subject to retaining the copyright and permission notices. Preserve the complete notice in `tests/8088.LICENSE` with the derived data. This grant does not cover ALUDE itself.

## FreeDOS FIND — external research only

[FreeDOS 1.4 Base, find 3.0b LFN, revision 20260218.6](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/base/find/20260218.6/find.zip): `BIN/FIND.COM`, `APPINFO/FIND.LSM`, `DOC/FIND/{NEWS,README,INSTALL,BUGS,COPYING}` and `SOURCE/FIND/SOURCES.ZIP` (`FIND.C`, `FIND_STR.C`, `KITTEN.C`, `KITTEN.H`, `LFNAPI.C`, `MAKEFILE`, `TURBOC.CFG`, `IO95/{README,FIND95.C,OPEN95.C}`). Compare [2019 3.0b release](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/dos/find/3.0/find-lfn-3.0b.zip), `find-3.0/bin/find.com`, `find-3.0/appinfo/find.lsm`, `find-3.0/doc/find/{news,copying}` and corresponding lowercase source paths under `find-3.0/source/find/`. Earlier packaging checks only: [3.0a](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/dos/find/3.0/find-lfn-3.0a.zip) (same COM, LSM, COPYING and find.c paths as 2019) and [2.9 archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/dos/find/2.9/find-01nov2003.zip) (`bin/find.com`, `doc/find/copying`, `source/find/find.c`); both supply GPLv2 text and GPLv2-or-later FIND source notices.

Package declares GPLv2; `FIND.C` (Jim Hall, Eric Auer, Imre Leber) and `FIND_STR.C` (Hall) grant GPLv2 or later. KITTEN (Hall, with work by Tom Ehlert and Auer) specifies LGPL 2.1 or later; IO95 README (Steffen Kaiser) specifies GNU Library GPL 2 or later. Keep external: no import, linking or redistribution. Execution is limited to the two separately authorised scopes below. Redistribution would require checking individual grants (including LFN additions), preserving notices and licences, satisfying corresponding-source and applicable library relinking requirements, and clearing any linked compiler runtime or packer separately. The decoded 3.0b program identifies Borland Turbo-C (1988); no separate runtime grant verified. The [UPX/UCL stub exception](https://upx.github.io/upx-license.html) requires unmodified UPX and stub and restricted startup use; don't assume these conditions or a particular packer release from a signature. Package metadata alone does not establish those rights.

**Phase 2L Step 1 — [independent reference](find-reference.md):** a fresh in-memory check matched the pinned archive, packed executable and nested source archive. This establishes identity against Phase 2C, not safety or authorisation. The project owner authorised isolated independent DOS reference testing of this exact utility, not execution under ALUDE or deployment. Keep all third-party files, builds, firmware, disk images and captures external, including during preparation. No system installs.

**Phase 2L Step 2 — one host diagnostic:** The owner separately approved obtaining the pinned package and running its unmodified packed `FIND.COM` once under the normal host ALUDE with finite `MATCH` input to identify the first divergence. Verified the archive before opening it and the unique `BIN/FIND.COM` before writing it to a fixed external path against the [size and SHA-256 pins](freedos-find.md#reproduction-notes). Treat the self-modifying code as untrusted: require a verified OS sandbox, isolated settings, bounded output, a wall timeout and successful original launch controls. No other cases, reruns, installation, redistribution, vamos, ROM or hardware execution. Keep the package, executable and captures outside the checkout and delete the disposable download and executable after the check.

External tools for the Step 1 capture only:

- [Bochs 3.1 source distribution](https://downloads.sourceforge.net/project/bochs/bochs/3.1/bochs-3.1.tar.gz), Bochs project contributors, SHA-256 `14aaf78dbe1337987923fffc4e7a962ae56abcf9a87474ace39e593f9f84ee84` from [Homebrew's formula](https://formulae.brew.sh/formula/bochs). LGPL 2.1 project; use only a private headless build and its accompanying Bochs BIOS and VGA firmware. Do not copy into ALUDE. Individual source, firmware and modification notices, licence and corresponding-source requirements would need separate review before any redistribution.
- [FreeDOS 1.4 Floppy Edition](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.4/FD14-FloppyEdition.zip), [published SHA-256](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.4/verify.txt) `45b1fa7c52dd996c3bfa5e352ffcd410781b952a6ad629f15a4c9ec4bbaefc5a`. FreeDOS kernel and FreeCOM contributors (GPL; package-specific terms across the distribution). Use the boot sector, kernel and shell on disposable media only. No redistribution of media or components; check each grant, notices and matching source before any reuse.

## FreeDOS SORT — external research only

The [FreeDOS 1.4 catalogue](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/html/en/base/sort/20260309.3/index.html)
lists James Lynch's SORT 1.5.1a, revision 20260309.3, under GNU GPL version 2.
The [package](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/base/sort.zip)
has published CRC32 `8403d5b8`. Check this before opening and record separate
archive and executable SHA-256 digests locally. Keep both external. Redistribution
requires preserving notices and licence, meeting GPLv2 corresponding source
requirements for binaries and checking individual archive members' terms.

## FreeDOS MORE — external research only

The external `more.zip` has 69,829 bytes and SHA-256
`a968c39b4de3a946f0d8e3138668991b97c328c8c95f2a380e249e6fd11da91e`.
`APPINFO/MORE.LSM` identifies Jim Hall’s MORE 4.3a, maintained by Imre,
modified 2026-03-13.7, with [FDOS/more](https://github.com/FDOS/more)
as primary site. The [FreeDOS 1.4 catalogue](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/html/en/base/more/20260313.7/index.html)
lists CRC32 `6279fa2a`, which matches the local archive. A fresh read of
the [base package](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/base/more.zip)
matched the archive SHA-256 above. The comparison used `BIN/MORE.EXE` exclusively.

| Archive member | Bytes | SHA-256 |
|---|---:|---|
| `BIN/MORE.EXE` | 6,942 | `d57bba5d16674ed48f6bb5bf8634bc55f33d14d1171df9d52e4a425fc6a57239` |
| `BIN/_MORE.EXE` | 5,873 | `d2c4d26b1e0b6ce521d9ed1c5f3037dcc659b866cc9defcc1bf2ac80e9b416bc` |

The LSM lists GPLv2. `SOURCE/MORE/MORE.C` credits Jim Hall (1994–2002)
and permits GPLv2 or later. See `DOC/MORE/GPL-20.TXT` and
`DOC/MORE/README`. Keep the archive, executables and source external.
Before any redistribution verify each component’s terms, preserve notices
and licence text and provide corresponding source under the applicable GPL.
[Phase 2O](more-reference.md) used the pinned binary for an independent
FreeDOS capture and isolated redirected comparisons on Linux, 68000 vamos
and two emulated Kickstart 1.3 profiles. Scope was three short inputs,
no arguments and bounded diagnostics. The alternate binary stayed unused.

## FreeDOS TEE — external research only

[FreeDOS 1.4 TEE](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/pkg-html/tee.html)
2.0.3a, revision 20260218.6, credits Jim Hall and lists Alex Malozemoff as
maintainer. Checked the [Unix package](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/unix/tee.zip)
in memory against the catalogue CRC32 `8ef01a0d` and SHA-1
`f5b8f7e2bf814901d6639d30df68373923964166`. The 53,706-byte archive has SHA-256
`c1e392e1212f5431e359506a5d8b44fbc1087d17b1bfdc2a75ae8ae728da4de7`.

| Archive member | Bytes | SHA-256 |
|---|---:|---|
| `BIN/TEE.EXE` | 12,315 | `3978d0c741d8b2289547e78650426a5515c827eece6797d0c66648429a907d03` |
| `BIN/_TEE.EXE` | 10,548 | `e64d50564546d13d05aeea101e351860b8f3efe30e165d38bd6d207ab379a69a` |

`SOURCE/TEE/TEE.C` passes the remaining argument count to `outtee` after
option parsing. At zero operands it reserves one slot for stdout (handle 1),
skips the named-file loops and copies counted reads from handle 0 to handle 1.
The [redirected comparison](tee-reference.md#alude-comparison) matched all three FreeDOS captures on four configurations at `51a0f2f`.
`APPINFO/TEE.LSM` lists GPLv2 and `TEE.C` permits GPLv2 or later. Keep the
package external. Verify component licences, retain notices and provide
corresponding source before redistribution.
## FreeDOS GREP — external research only

The [FreeDOS 1.4 catalogue](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/html/en/unix/grep/20251129.2/index.html)
lists GNU grep 2.0a, revision 20251129.2. Verified the
[Unix archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/unix/grep.zip)
against CRC32 `25e9e00e` and SHA-1 `1338cb53207e9ef2d3e70234784ba1f0d11fcabc`
before static inspection. The 226,527-byte ZIP has SHA-256
`32cf9391bd24e366337e731a6027421217d2255fa71f735984597debde78f5b0`.

| Member | Bytes | SHA-256 |
|---|---:|---|
| `BIN/GREP.EXE` | 89,679 | `0109fc4200e9834c0de121ee1c8ba45243a1976666cf0756e9907aad90aa1e15` |
| `SOURCE/GREP/SOURCES.ZIP` | 173,617 | `0c106898a379a6a6c25df2a6d4b6bbf72cc311c19fba28c53d55cdc988f5fd41` |

`APPINFO/GREP.LSM` lists GPLv2 and requires a 386 or better. The nested
`GREP.C` permits GPLv2 or later. See `DOC/GREP/COPYING`. Keep the package
external and retain notices and corresponding source for any redistribution.
The nested README calls the upstream source 2.0. MSDOS/MAKEFILE has separate
build paths including a 386 target. A DOS MZ header alone cannot establish
8086 compatibility.

In `GREP.C`, the first non-option argument supplies the pattern. With no
remaining filenames the stdin branch calls `grep(0)`. Matching lines go
through `fwrite` to stdout. A match changes the initial status from 1 to 0.
A single plain token `Alpha` needs no regular-expression metacharacters.
The [independent FreeDOS reference](grep-reference.md) captured two matches and
two no-match statuses. The [MZ inspection](grep-reference.md#static-mz-feasibility-at-51a0f2f)
identified the original staging limit. The [ALUDE comparison](grep-reference.md#alude-comparison)
matched the four raw outputs and exit statuses on Linux, 68000 vamos and two
Kickstart 1.3 profiles. The expanded and stock boots used different reviewed
builds and guest sizes. Keep the catalogue CPU requirement in the package record.

## Redistribution gate

Before importing anything, record exact files, revisions, copyright holders and compatible terms here. Distributing a combined GPL derivative generally requires GPL-compatible licensing, notices, licence and corresponding source or a compliant offer. MIT requires preserving notices; CC0 does not clear third-party rights. Running tools separately is not copying an emulator. No ALUDE distribution licence has been selected yet.

Build tools stay local. [AmigaPorts terms](https://github.com/AmigaPorts/m68k-amigaos-gcc/blob/v16.2-rc28/COPYING-THIRD-PARTY.md) list GCC/binutils under GPLv3, GCC runtime exception for eligible runtime code, and libnix as public domain. The build selects libnix for 1.3; review linked objects and SDK terms before release. Do not redistribute the toolchain or NDK. Bundled VBCC/VASM/VLINK have non-commercial restrictions and aren't used. NASM (BSD-2-Clause) assembles our own source. vamos is an external test tool, not linked into ALUDE.

**Phase 2L Step 3 — external comparison:** The owner authorised the pinned download and the four reference inputs under isolated host, 68000 vamos and both Kickstart 1.3 profiles, including reruns to resolve divergences. The same external-only handling, executable pin, launch controls and resource bounds apply. See the [comparison record](find-reference.md#step-3-alude-comparison). Keep third-party files out of fixtures, deployment and distribution.

Static inspection after download approval confirmed the CRC32 before opening.
The 40,259-byte ZIP has SHA-256
`3c9ed55ef7425272c313431ac3e02605d1e9ce1ce1d8e32cefb575e36077d6cf`.
`BIN/SORT.EXE` is 8,409 bytes, SHA-256
`48f016b0147f49459aec90a51d45a8579cfc67b51442e4b6b407a7d2916eaee2`.
It starts with `4D 5A`, has one relocation and a 32-byte header.
Initial CS:IP is load-relative 0000:0000 (file offset 32, `B9 31 10`),
SS:SP is 033B:0200. The COM format gate rejects it before startup.

## Microsoft MS-DOS 2.0 — external research only

Microsoft’s [archive README](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/README.md) identifies the 1.25 and 2.0
sources and compiled binaries as historical material shared with the Computer
History Museum on 25 March 2014. The pinned directory is **v2.0**. Its
[distribution notes](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/bin/README.DOC) and
[source release notes](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v2.0/source/README.txt) describe contemporary OEM
packaging. Microsoft asks that historical files remain static upstream.

The README expressly covers all files, including the binaries, under the
[root MIT licence](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/LICENSE). It permits use, study, modification,
copying, distribution, sublicensing and sale. Copies or substantial portions
must carry the copyright notice (Copyright (c) Microsoft Corporation.) and
permission notice. Retain the full licence including the warranty disclaimer
if redistributing. The README separately reserves trademark rights. This
assessment covers only the pinned repository material. The DOS reference
media, emulator and Kickstart ROM have separate terms.

Keep downloads, disassembly, guest drives and captures outside this checkout.
Use original probes in the build. No upstream program, source or include file
is needed to build or distribute ALUDE. See the [inventory and comparison](msdos-2.md).

## Microsoft MS-DOS 4.0 TREE

Use the [pinned source](https://github.com/microsoft/MS-DOS/tree/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/CMD/TREE) for
private compatibility research. The [v4.0 MIT licence](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/LICENSE)
names IBM and Microsoft Corporation. Retain the copyright and permission
notice with copies or substantial portions. Keep historical tools, build
products and guest media outside the repository. ALUDE needs none of
them to build. See the [directory listing case](tree.md).

## Everyday text filters

External research only. The FreeDOS 1.4 [XGREP 1.03a package](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/unix/xgrep.zip)
lists the Zero Clause BSD licence. The [DOSUTIL 2012a package](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/util/dosutil.zip)
lists EUPL 1.1 for the collection containing TR, FAM and PRINTF.
Keep the original archives, source and executables outside the tree.
Review individual notices and redistribution obligations before bundling.
The [first-run report](everyday-filters.md) pins the four extracted COM files.

| Archive | SHA-256 |
|---|---|
| dosutil.zip | `33d57d1d3c4573f68c72dcd9a519fb38e9d946c78ea7060748fd927e779daa9c` |
| xgrep.zip | `66263984c1fc73148eb81799cc0bc4ff1c6085044e0de2df9a57ad300c71a5ef` |

## Standalone TAIL

External evaluation only. The [FreeDOS TAIL archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/unix/tail.zip)
contains M. Aitchison’s TAIL.EXE. The package metadata reports 7.02a and
the Pascal source declares 7.02b. Use the binary hash as the identifier.
The catalogue label does not establish unrestricted redistribution.
Read the warranty disclaimer and distribution conditions in `SOURCE/TAIL/TAIL.DOC`,
including terms for complete, unmodified non-commercial copies and
derivative works. Clause 2 requires specific prior written permission
to use the authors’ names for endorsement. Clause 3 requires the authors’
permission for commercial distribution or departures from the conditions. Keep the entire package outside the project.
The documentation describes stdin when no filename is supplied.

| External item | Bytes | SHA-256 |
|---|---:|---|
| `tail.zip` | 38822 | `58b6ee676532c6355bccbad2a4436de5e127d1cb00a6d7f28cf446684fa4a4a9` |
| `BIN/TAIL.EXE` | 55536 | `175bea3bcb45d8676a0d35a631c3c485cb427cfcaa3dfedd5eec8cda9bdf093b` |
| `SOURCE/TAIL/TAIL.PAS` | 5542 | `64b12445e8be2a56c7c7540ec2306a9d9e2e0bf12d9c0eba2dbb8d9f8cfb9bab` |
| `SOURCE/TAIL/TAIL.DOC` | 4956 | `b2d12d621b1af35187d92f1eaca13bd6010b077313aa3a80af219812c0a9cd74` |
| `APPINFO/TAIL.LSM` | 780 | `99a07e73e16407e473b80220129164e5e7023b68223fcf6e64a6a4887d93ecd7` |

## TRCH

The [FreeDOS TRCH 2.0 archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/user/trch/trch20.zip)
includes Jim Hall’s 1998 C source, executable and COPYING. The notice in
`TRCH/TRCH.C` specifies GPL version 2 or later. Retain the licence and
corresponding source obligations if redistributing. All testing used
external files. This project distributes only the [trial description](everyday-filters.md#tab-and-letter-conversion).

| External item | Bytes | SHA-256 |
|---|---:|---|
| `trch20.zip` | 14662 | `f592ea17a687f1ec1fdf2bcee8307144705286cfba40916284a2b372b1842efa` |
| `TRCH/TRCH.EXE` | 8396 | `f16e19c09a804fae6d9f5ad4a1dca96d9e299405528574e5e71d3c56aa7a1290` |
| `TRCH/TRCH.C` | 3547 | `933cba81d25e5732e954462153a599221beda294f21db99789cb358774b81538` |
| `TRCH/COPYING` | 18321 | `61b65d8be67f0acb3a370ce0826c073b7c54a5c08b502ed6f7ffec94a300477f` |

## CSed

[The FreeDOS CSed DOS package](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/unix/sed/csed/csed-dos.zip) supplies Laurent Vogel’s
`CSED.EXE`. The included README specifies GPL version 2 or later. Keep the
unmodified archive and its notices outside the checkout. A party distributing
the executable should first check the corresponding source obligations.
No application code, image or archive is shipped with ALUDE.

| Item | Bytes | SHA-256 |
|---|---:|---|
| `csed.zip` | 30014 | `c53431a64e1bd7dcf0d61f7941697c730318fb8939f8ecd9e33d3d1b5ae93a9e` |
| `CSED.EXE` | 26870 | `c8c9a87fc53199d40810ace7fed7ee6c54c21bb5cc4d86a32bca48fe2eb3ce91` |
| `README.TXT` | 5821 | `8d6a8f6b9f9f85fab514d3b398c932f1c6800932787c870c0f1f9367a4a86ba2` |
| `COPYING.TXT` | 18332 | `da0eca0fb517ac939d167924c9d4b3f8750a6b7191932ef2cb145acfa624ac7e` |

### BWK awk for DOS, 20100523

[FreeDOS archive](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/unix/awk/awk/awk-20100523-dos.zip)
contains a DOS build, manual and README. The Lucent Technologies 1997
notice permits use, copying, modification and distribution without a fee
subject to retaining the copyright notice in copies and the copyright,
permission and warranty disclaimer in supporting documentation. Keep
the original notices with the external package. We distribute only
[our observations](everyday-filters.md#count-records-and-drop-blank-rows).

| Item | Bytes | SHA-256 |
|---|---:|---|
| awk-20100523-dos.zip | 105579 | `ec855d16ef3357960fdb4d1773ebc91a318d8935a571eab8e5d3ffb0a4926d21` |
| awk-20100523-dos/awk.exe | 155498 | `4b92ea2248644427537111e9c5c61aebfeb5d1edd17d65cecffeb2e9d76ba57d` |

## Redirected word count

The [FUNET archive](https://ftp.funet.fi/pub/msdos/utilities/textutil/tr10.zip)
contains Vesa Kolhinen’s WC 1.0. Its WC.DOC permits copying and distribution
without charge. Keep the archive, manual and executable outside the checkout.
The [comparison](everyday-filters.md#count-lines-words-and-characters) uses
only redirected input. The DOS MZ file has a 512-byte header, one relocation
and a 10,478-byte image. Static inspection left indirect paths unresolved.

| File | Bytes | SHA-256 |
|---|---:|---|
| `tr10.zip` | 23295 | `8ea4a5fbc827af6fc433fee8ffcd4e4269c1aaa4ba2dd62c2f7631ba89700be0` |
| `WC.EXE` | 10990 | `9d5dacba506414c45f0aaa4ea72f6d7a75782cd8db097ce79e3660e71a82c1b4` |
| `WC.DOC` | 709 | `a37e094fa591e5c0ec6d474ff48c852c29d85dd9076e05034132f28fc7145eb2` |

## SEDMOD line numbering

[SEDMOD 1.0](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/unix/sed/sedmod/sedmod10.zip) is a modified sed.
The included READ.ME refers to the GPL without specifying a clear version.
The manual asks distributors to retain authorship and include source
with the executable. Keep the complete package outside the checkout.
The [line-number comparison](everyday-filters.md#number-lines-including-blank-lines)
used the original MZ executable with a 512-byte header, three relocations
and entry point `0000:2A45`. Indirect branches limit static CPU coverage.

- `sedmod10.zip` (41076 bytes), SHA-256 `04f3be9a81303f5d348cdf53fbb206d1e9ddcbf5d4ca9324e1b3342946c66f35`.
- `SEDMOD.EXE` (22575 bytes), SHA-256 `edc8405b892c3e27d7439e664c18bd81ec6cc941304151f5fff697ac66fca672`.

## Adjacent duplicate counts

[Jason Mathews’ UNIQ 1.2](https://ftp.sunet.se/mirror/archive/ftp.sunet.se/pub/simtelnet/msdos/txtutl/uniq12.zip) reads redirected input without
a filename. The archive index dates the package to 14 January 1995.
The source notice permits use, copying and redistribution. The manual
also mentions modification. Both require retaining the copyright notice
and forbid sale for profit. The executable includes a separate runtime.
Keep the intact archive and its notices outside the checkout. This
comparison assumes no right to redistribute a modified executable.

| File | Bytes | SHA-256 |
|---|---:|---|
| `uniq12.zip` | 10689 | `f497ec1ed7d5e71793f0d710eae983f4d57fa052463a912d0d2d486b6f76868c` |
| `UNIQ.EXE` | 12532 | `cda0b580fd9323ff4df662809b7a49f9ed54fa3de5f10034f73a7da3dc421ffb` |

The MZ header occupies 512 bytes and declares one relocation. The
12,020-byte load image starts execution at relative CS:IP 0000:0000.
Direct inspection left eleven indirect transfers unresolved. No claim
of complete instruction coverage follows from that inspection.

## ALUDE text glyphs

The bitmap in src/font.c is original project artwork drawn for this
implementation. Its indexes follow the IBM PC character repertoire, with
line drawing extended to the cell edges and no ninth pixel column. It
contains no ROM dump, third-party font file or external font code. Keep
the source under the same terms as ALUDE. No external editor or executable
is a dependency of the screen.

## Tiny EDitor trial gate

The candidate is David King's TED 3.0, 2 March 1991, descended from
Tom Kihlken's PC Magazine TED via James Galbraith's revision. The
[version 3 manual](https://files.mpoli.fi/unpacked/software/dos/offline/rnt010b.zip/ted3.doc)
describes DOS 2 or later, PC/XT/AT, text mode and 150 KiB free memory.
XT suitability suggests an 8088-class candidate. Verify the actual image
before claiming ISA coverage. The small 128 KiB screen profile is too small.
The [earlier TED2 notice](https://files.mpoli.fi/unpacked/software/programm/asm/asm_n-z.zip/ted2.doc)
explicitly discusses continuing magazine copyright. A matching source,
redistribution grant and authoritative reference image remain unresolved.

### Private TED 3.0 launch

The operator specified [Internet Archive item msdos_TED3_shareware](https://archive.org/details/msdos_TED3_shareware)
and its [ZIP](https://archive.org/download/msdos_TED3_shareware/TED3.zip).
The private copy passed CRC and byte comparison. TED3.DOC (27,957 bytes)
identifies Tiny EDitor 3.0, March 1991, and credits King in the revision log.
The manual supplies no clear redistribution grant. Keep the entire archive
and extracted files private and external, including all test media. Do not
ship them or include them in CI. These digests identify the received files
without claiming a publisher signature.

```text
b60bd7de07fb82d2ec75a8659e1b2e0aaa4c5bbc8a44959d9f694e45d555f961  TED3.zip
94b7d6e4e8891cdb717a9ef8a4de0d1d5564b8dba5cc61756a22d89d8d3b8f84  TED3.COM (12,320 bytes)
```

The first isolated run used the unchanged COM with EDIT.TXT and a two-byte
document on the hosted interpreter. At b6b7390 it stopped at 188Ch,
unsupported INT 10h, status 10, zero export. The call site selects AH=12h
and BL=10h. Original assembly probes exercise the service independently.
See the [completed edit and compatibility limits](ted3.md).

After the register reply, the next private stop at 1893h was a read
of the video subsystem inactive bit at 0040:0087h. With the checked
adapter status view the next stop was a CS override at 189Ah. These
are static call-site decodes with saved host faults, not register traces.

[The private launch report](ted3.md) records the subsequent interpreter
and save trials. The untouched COM remains optional. Keep an independent
minimal fixture for each implemented instruction or service, and compare
the native output bytes with a separate read of the original. Never treat
an editor name, a banner or a zero exit as a file-service oracle.
