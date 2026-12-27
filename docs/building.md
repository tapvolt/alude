# Building and running ALUDE

Run all build commands from the repository root on macOS or Linux. Both builds use GNU Make and NASM (tested with 3.02) to assemble the [original DOS programs](../tests/fixtures/). Use `NASM=/path/to/nasm` on the `make` command line if needed.

## Amiga cross-build

Use `m68k-amigaos-gcc` with `-mcrt=nix13` support. The [Makefile](../Makefile) targets a 68000 with software floating point and the Kickstart 1.3 runtime for both compilation and linking.

On Apple Silicon macOS or x86-64 Linux, the optional [fetcher](../tools/fetch-amiga-gcc.sh) downloads the pinned [AmigaPorts GCC 16.2-rc28](https://github.com/AmigaPorts/m68k-amigaos-gcc/releases/tag/v16.2-rc28) archive, checks its SHA-256 digest and unpacks it under `build/tools/`. You’ll need curl, shasum and tar with xz support. No system install or Docker is needed.

```sh
sh tools/fetch-amiga-gcc.sh  # once
make amiga
```

Alternatively, put a suitable compiler on `PATH` or pass its location explicitly:

```sh
make amiga AMIGA_CC=/path/to/m68k-amigaos-gcc
```

`build/amiga/` now contains a native Hunk executable, `ALUDE`, and eleven `.COM` files. Copy them to an Amiga drive in binary mode. See [physical Amiga testing](hardware-testing.md) for example commands and expected output.

If you use the ignored `amigahd/` directory as a drive, run `make deploy`. It builds the Amiga files, checks the Hunk header and copies only `ALUDE` and the eleven generated programs. It replaces files with those names but leaves unrelated files alone. It doesn’t mount the directory. To check the header without copying, run `make verify-amiga-hunk`.

## Development host

A C99 compiler is required in addition to GNU Make and NASM. Override the compiler with `CC` if needed.

```sh
make
./build/alude build/HELLO.COM
# Hello from ALUDE
./build/alude build/ARGS.COM alpha beta
# alpha beta
./build/alude build/WRITE.COM 'a$b' end
# a$b end
```

`make` builds `build/alude` and the examples under `build/`. Don’t copy this executable to the Amiga. `make test` builds and runs the [host suite](testing.md). `make clean` removes generated executables and fixtures from the build directories, not local tools, ROMs, deployed copies or emulator logs.

To check the [SS byte load](architecture/runtime.md#directional-loads) and [guest drive and root](architecture/runtime.md#current-drive-and-directory) separately, use the original test-only probes. Neither requires a drive mapping or the external utility.

```sh
make build/alude build/test-ss-lodsb.com build/test-drive.com
./build/alude build/test-ss-lodsb.com  # SS LODSB OK
./build/alude build/test-drive.com     # DRIVE OK
```

To echo binary input on the POSIX host, run the [test-only stdin probe](../tests/fixtures/test-stdin.asm) with a finite pipe or redirected file:

```sh
make all build/test-stdin.com
printf 'A\000$\032\377\r\n' | ./build/alude build/test-stdin.com | od -An -tx1
# 41 00 24 1a ff 0d 0a
./build/alude build/test-stdin.com < build/HELLO.COM > build/echo.bin
cmp build/HELLO.COM build/echo.bin
```

The guest reads up to 256 bytes at a time via [AH=3Fh](architecture/runtime.md#counted-stdin), writes exactly the bytes returned and exits 0 at EOF. A failed guest assertion exits 2. The shell supplies the streams; ALUDE does not parse redirection or pass a path to the guest. Don’t run this probe without finite input: a blocked read has no guest timeout. The probe is not deployed.

With [vamos set up](testing.md#68000-regression-suite-in-vamos), `make test-amiga` runs the same probe through the 68000 Hunk. To check a redirected file separately with an empty `S:` volume:

```sh
make amiga build/test-stdin.com
d=$(mktemp -d "$PWD/build/echo.XXXXXXXX")
mkdir "$d/S"
PYTHONIOENCODING=latin1 build/vamos/bin/vamos -S -C 68000 -m 2048 \
    -V "DF1:$PWD/build/amiga" -V "S:$d/S" -- DF1:ALUDE build/test-stdin.com \
    < build/HELLO.COM > "$d/out" 2> "$d/err" &&
    test ! -s "$d/err" && cmp build/HELLO.COM "$d/out"
```

Here the POSIX shell redirects the streams inherited by vamos. This tests AmigaDOS `Input()` and `Read` with replacement OS calls, not Kickstart Shell redirection.

For the [Kickstart 1.3 ROM checks](testing.md#kickstart-13-in-fs-uae), run `make test-kick13` and then `STOCK_A500=1 make test-kick13`. Each run builds both probes and copies them as `STDIN.COM` and `PSP.COM` to a fresh drive with `S:ALUDE.cfg` set to 73 KiB of guest RAM. The ROM CLI accepts both redirections **before** the program argument, for example:

```text
ALUDE <DH0:multi.in >DH0:multi.out STDIN.COM
ALUDE <DH0:multi.in >DH0:tail.txt PSP.COM Amiga
```

These are Amiga startup commands, not POSIX commands. The first copies the finite file unchanged; the second reports just ` Amiga` as the counted payload. Neither probe is part of `make deploy`.

To try the startup probes separately, run the following on the host. None are deployed to the Amiga.

```sh
make build/test-segments.com build/test-cs-store.com build/test-version.com \
     build/test-environment.com build/test-moffs.com build/test-mov-imm-mem.com build/test-ds-stack.com \
     build/test-vectors.com build/test-set-vectors.com build/test-les.com build/test-lds.com \
     build/test-neg.com build/test-es-lodsb.com build/test-es-cmp.com \
     build/test-stosb.com build/test-rep-stosb.com \
     build/test-repne-scasb.com build/test-stc.com build/test-cli-sti.com build/test-pop-mem.com \
     build/test-jmp-indirect.com build/test-call-indirect.com build/test-push-cs.com \
     build/test-retf.com build/test-push-rm.com build/test-dec-mem.com build/test-xchg-mem.com \
     build/test-bios-ticks.com build/test-resize.com build/test-shift-cl.com build/test-mov-ss.com \
     build/test-startup.com build/test-startup-time.com build/test-startup-args.com \
     build/test-startup-exit.com build/test-startup-env.com build/test-startup-tail.com \
     build/test-startup-quotes.com build/test-startup-argv.com build/test-startup-env-copy.com \
     build/test-startup-alloc.com build/test-startup-version.com build/test-startup-name-boundary.com \
     build/test-startup-quoted-argv.com build/test-startup-separators.com \
     build/test-startup-quoted-tab.com build/test-startup-quote-transition.com \
     build/test-startup-single-word.com build/test-startup-quoted-limit.com \
     build/test-startup-quoted-second.com build/test-startup-quoted-middle.com \
     build/test-startup-quoted-pair.com
./build/alude build/test-segments.com | od -An -tx1  # CS, DS, ES, SS, PSP:0002 and PSP:002C
./build/alude build/test-cs-store.com               # CS OK
./build/alude build/test-version.com                # DOS 3.30
./build/alude build/test-environment.com            # C:\APP.COM
./build/alude build/test-moffs.com                  # AX OK
./build/alude build/test-mov-imm-mem.com            # MOV IMM MEM OK
./build/alude build/test-ds-stack.com               # DS STACK OK
./build/alude build/test-pop-mem.com                # POP MEM OK
./build/alude build/test-jmp-indirect.com           # JMP INDIRECT OK
./build/alude build/test-call-indirect.com          # CALL INDIRECT OK
./build/alude build/test-push-cs.com                # PUSH CS OK
./build/alude build/test-retf.com                   # RETF OK
./build/alude build/test-push-rm.com                # PUSH RM OK
./build/alude build/test-dec-mem.com                # DEC MEM OK
./build/alude build/test-xchg-mem.com               # XCHG MEM OK
./build/alude build/test-bios-ticks.com             # BIOS TICKS OK
./build/alude build/test-resize.com                 # RESIZE OK
./build/alude build/test-shift-cl.com               # SHIFT CL OK
./build/alude build/test-vectors.com                # VECTORS OK
./build/alude build/test-set-vectors.com            # SET VECTORS OK
./build/alude build/test-les.com                    # LES OK
./build/alude build/test-lds.com                    # LDS OK
./build/alude build/test-neg.com                    # NEG OK
./build/alude build/test-es-lodsb.com               # ES LODSB OK
./build/alude build/test-es-cmp.com                 # ES CMP OK
./build/alude build/test-stosb.com                  # STOSB OK
./build/alude build/test-rep-stosb.com              # REP STOSB OK
./build/alude build/test-repne-scasb.com            # REPNE SCASB OK
./build/alude build/test-stc.com                    # STC OK
./build/alude build/test-cli-sti.com                # CLI STI OK
./build/alude build/test-mov-ss.com                 # MOV SS OK
./build/alude build/test-startup.com                # STARTUP OK
./build/alude build/test-startup-time.com           # STARTUP TIME OK
./build/alude build/test-startup-args.com           # STARTUP ARGS OK
./build/alude build/test-startup-env.com            # STARTUP ENV OK, status 0
./build/alude build/test-startup-tail.com           # STARTUP TAIL EMPTY OK
./build/alude build/test-startup-tail.com Amiga     # STARTUP TAIL ARG OK
./build/alude build/test-startup-tail.com "$(printf '%0125d' 0)"  # STARTUP TAIL LIMIT OK
./build/alude build/test-startup-quotes.com Amiga OS      # STARTUP QUOTES TWO OK
./build/alude build/test-startup-quotes.com 'Amiga OS'    # STARTUP QUOTES TWO OK
./build/alude build/test-startup-quotes.com '"Amiga OS"'  # STARTUP QUOTES ONE OK
./build/alude build/test-startup-argv.com Amiga     # STARTUP ARGV OK, status 0
./build/alude build/test-startup-env-copy.com       # STARTUP ENV COPY OK, status 0
./build/alude build/test-startup-alloc.com          # STARTUP ALLOC OK, status 0
./build/alude build/test-startup-version.com        # STARTUP VERSION OK, status 0
./build/alude build/test-startup-name-boundary.com  # STARTUP NAME BOUNDARY OK, status 0
./build/alude build/test-startup-quoted-argv.com Amiga OS      # STARTUP QUOTED ARGV THREE OK
./build/alude build/test-startup-quoted-argv.com 'Amiga OS'    # STARTUP QUOTED ARGV THREE OK
./build/alude build/test-startup-quoted-argv.com '"Amiga OS"'  # STARTUP QUOTED ARGV TWO OK
./build/alude build/test-startup-separators.com     # STARTUP SEPARATORS OK, status 0
./build/alude build/test-startup-quoted-tab.com     # STARTUP QUOTED TAB OK, status 0
./build/alude build/test-startup-quote-transition.com  # STARTUP QUOTE TRANSITION OK, status 0
./build/alude build/test-startup-single-word.com Amiga    # STARTUP SINGLE WORD PLAIN OK
./build/alude build/test-startup-single-word.com '"Amiga"'  # STARTUP SINGLE WORD QUOTED OK
zeros=$(printf '%0123d' 0)
quoted_limit="\"$zeros\""
test "${#quoted_limit}" -eq 125
./build/alude build/test-startup-quoted-limit.com "$quoted_limit"  # STARTUP QUOTED LIMIT OK
./build/alude build/test-startup-quoted-second.com Amiga '"OS 3"'  # STARTUP QUOTED SECOND OK
./build/alude build/test-startup-quoted-middle.com Amiga '"OS 3"' DOS  # STARTUP QUOTED MIDDLE OK
./build/alude build/test-startup-quoted-middle.com 'Amiga "OS 3" DOS'  # same result
./build/alude build/test-startup-quoted-pair.com '"Amiga OS"' '"DOS 3"'  # STARTUP QUOTED PAIR OK
./build/alude build/test-startup-quoted-pair.com '"Amiga OS" "DOS 3"'    # same result
./build/alude build/test-startup-exit.com           # STARTUP EXIT OK, status 0
./build/alude build/test-startup-exit.com 1         # STARTUP EXIT OK, intentional status 1
```

The last command tests a nonzero guest exit, so run it outside `set -e` or capture its status explicitly. Both exit probe runs must print the same line with CRLF. An invalid selector or failed assertion returns 2 without printing.

The tail probe accepts only the three inputs shown, each with status 0. Passing `''` supplies one space in the tail, not an empty tail. Like `AmigX` or an extra word, it makes the probe exit 2 silently.

The quotes and quoted argv probe examples use POSIX shell syntax. The first two spellings give the guest the same nine bytes (` Amiga OS`). The third passes two literal `22h` bytes as well (` "Amiga OS"`), so both probes keep the inner space instead of replacing it with NUL. All three spellings return 0. These spellings were tested on the host and through vamos/nix13, not the Kickstart Shell.

The argv probe expects exactly `Amiga`. It gets its program name from the guest environment, so don’t supply `C:\APP.COM` as an argument. Try `AmigX` to check that a same-length mismatch returns 2 without output.

The quoted argv probe counts `C:\APP.COM` as well as the strings built from the tail. Its guest routine follows three offsets for the plain tail and two for the literal quotes. Each success prints one line with CRLF and returns 0. Try `AmigX OS` or `'"Amiga OX"'` for silent status 2.

Run the separators and quoted tab probes without arguments. Each reads two local records, not the PSP tail. The first compares a space with a tab. The second compares an unquoted tab with a tab inside literal double quotes. The fixtures supply `09h` directly, so don’t type a tab or pass `\t`. Each probe checks both results and prints one line with CRLF, or returns 2 silently on failure.

The quote transition probe also takes no arguments. It reads both tabs from one local record, keeping the first inside quotes and splitting at the second just after the closing quote. It prints one line with CRLF or returns 2 silently on failure.

The single-word probe reads the live PSP tail. In a POSIX shell, `Amiga` and `"Amiga"` both select the plain path. Use `'"Amiga"'` to pass both double quotes as bytes. The guest checks the same `Amiga\0` result on both paths, prints the corresponding line with CRLF and returns 0. A missing closing quote or `AmigX` returns 2 silently. These examples don’t establish Kickstart Shell quoting behaviour.

For the quoted limit probe, pass **one** 125-byte argument. The escaped double quotes above supply two literal `22h` bytes around 123 ASCII zeros. ALUDE adds the leading space, bringing the count to 126. The guest checks one string through NUL, prints one line with CRLF and returns 0. Passing 125 plain zeros returns 2 silently. With 124 zeros inside literal quotes the CLI rejects the tail before launch (status 10).

For the quoted second word probe, the POSIX spellings `Amiga '"OS 3"'` and `'Amiga "OS 3"'` give the same 13 bytes on the host and through vamos/nix13. ALUDE supplies the leading space. The guest consumes both literal double quotes, keeps the space in `OS 3` and returns 0 after one line with CRLF. `Amiga "OS 3"` supplies no literal quotes and returns 2 silently. This does not test Kickstart Shell quoting.

For the quoted middle argument probe, both POSIX commands above deliver the same 17 counted bytes on the host and through vamos/nix13. Don’t add a leading space: ALUDE prefixes each argument with one. The guest splits at the space after the closing quote and returns 0 after one line with CRLF. Shell grouping alone (`Amiga "OS 3" DOS`) removes the double quotes and the probe returns 2 silently.

For the quoted pair probe, the first POSIX command passes two arguments and ALUDE supplies the intervening space. The second passes one argument containing that space. Both deliver the same 19 counted bytes, including four literal `22h` bytes, on host and through vamos/nix13. The guest keeps both internal spaces and returns 0 after one line with CRLF. Grouping alone (`"Amiga OS" "DOS 3"`) delivers no quotes and returns 2 silently. These checks don’t establish Kickstart Shell behaviour.

Run the environment copy probe without arguments. One run checks both exact fits, both expected shortages and a missing terminator. The allocator is part of the probe, not a DOS service. A failed assertion returns 2 without output.

The startup allocator probe also takes no arguments. It makes six requests against one eight-byte pool. Four refusals are expected; only a failed assertion returns 2 silently.

Run the startup version probe without arguments. It passes synthetic majors 2 and 4 directly to its own routine and gets major 3 from INT 21h/AH=30h. There is no DOS version setting. A failed assertion returns 2 without output.

The name boundary probe takes no arguments. One run checks both local records: refusal at byte 17 and a successful copy through byte 16. Only a failed assertion returns 2 without output.

## Arguments and output

```text
ALUDE program.com [arguments ...]
```

Only the first argument names a file to open. Everything after it is data for the DOS program, even options and paths. Each argument received from the host adds one ASCII space followed by its bytes to the [DOS command tail](architecture/runtime.md#psp-command-tail). An empty argument adds just a space. Spaces within arguments survive, but the original shell quoting and whitespace between arguments cannot be recovered.

The limit is **126 bytes including separators**: a single 125-byte argument fits. ALUDE rejects longer tails and arguments containing CR or LF with status 10 rather than truncating them. Host shells and startup code may transform input first. For example, under vamos/nix13 a supplied LF reached ALUDE as `N`; on the POSIX host it reached ALUDE as LF and was rejected.

`ARGS.COM` and `WRITE.COM` skip the first space and print the rest, including literal `$`, followed by CRLF. `ARGS.COM` prints one byte at a time with INT 21h/AH=02h. `WRITE.COM` uses [AH=40h](architecture/runtime.md#counted-stdout) once for the payload and once for CRLF. AH=40h supports only standard output. Redirecting the Amiga command’s output does not give the guest access to files.

## Configuration and exit codes

After validating arguments, ALUDE allocates a [1,026-byte workspace](decisions/0014-vector-storage.md) for [optional RAM settings](architecture/conventional-ram.md#discovery) and later reuses it for guest interrupt vectors. This is separate from guest RAM. Workspace allocation failure returns 10 before opening either file. It never creates the file or looks next to the program. Missing files, empty files and omitted keys use the [defaults](../README.md#optional-ram-settings). To require exactly 256 KiB of conventional memory, set both `MinRAM` and `MaxRAM` to `256`. This needs 253,968 contiguous bytes: 248 KiB for the program and 16 bytes for its [DOS environment](architecture/runtime.md#dos-environment). The COM window remains 64 KiB. Every image gets the same guest alias `C:\APP.COM`, not its host path. This does not map a drive.

[Program block resize](architecture/runtime.md#program-block-resize) changes DOS accounting, not the configured RAM bounds or the amount of host memory held. An invalid or excessive request returns carry and an error code to the program, not a CLI diagnostic.

Successful sizing is silent. Unreadable or invalid settings, insufficient memory, loading errors and runtime failures report a diagnostic and return 10. Normal termination via INT 20h returns 0; INT 21h/AH=4Ch returns the guest’s AL value.

INT 1Ah/AH=00h returns [fixed BIOS ticks](architecture/runtime.md#fixed-bios-ticks), not host time. Programs waiting for the count to advance can exhaust the budget. Other INT 1Ah functions return status 10 with the function number in `value`.

Use trusted programs only. The [one-million-unit execution budget](architecture/runtime.md#execution-bounds) spans returning interrupts. Instructions cost one unit except `REP MOVSB`, `REP STOSB` and `REPNE SCASB`, which cost one per byte attempted (minimum one). A scan stops charging at the first match, even if CX is still nonzero. This limits loops, not output bytes or terminal control sequences. Execution can continue beyond the file’s end into zero-filled memory or copied code anywhere in the [COM segment](decisions/0007-whole-segment-execution.md).

## Large MZ staging checks

`make test` and `make test-amiga` generate a temporary 155,498-byte MZ
with an entry beyond the first 64 KiB and verify that one additional byte
is rejected. The CLI case needs a program block with room for the PSP,
file, probe and initial stack. Use the default RAM configuration. The
[loader](architecture/runtime.md#bounded-mz-startup) reuses the same arena
on both platforms. COM keeps its 65,278-byte limit. No external DOS
utility is required.
