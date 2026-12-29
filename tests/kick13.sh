#!/bin/sh
# Boot only a fresh directory containing ALUDE and its original fixtures.
set -eu
if [ -z "${KICK13:-}" ]; then
    set -- roms/*.rom
    if [ "$#" != 1 ] || [ ! -f "$1" ]; then
        echo 'Set KICK13 to your Kickstart 1.3 ROM or place one .rom in roms/' >&2
        exit 1
    fi
    KICK13=$1
fi
case "$KICK13" in
    /*) ;;
    *) KICK13=$PWD/$KICK13 ;;
esac
test -r "$KICK13" || { echo 'Cannot read KICK13' >&2; exit 1; }
if [ -z "${FS_UAE:-}" ]; then
    FS_UAE=fs-uae
    if [ -x /Applications/FS-UAE.app/Contents/MacOS/fs-uae ]; then
        FS_UAE=/Applications/FS-UAE.app/Contents/MacOS/fs-uae
    fi
fi

new_drive() {
    dir=$(mktemp -d "$PWD/build/kick13.XXXXXX")
    echo "FS-UAE smoke test: $dir"
    mkdir -p "$dir/drive/S" "$dir/home"
    cp build/amiga/ALUDE "$dir/drive/"
}

new_drive
cp build/amiga/*.COM "$dir/drive/"
# Each command runs only after the preceding one has returned to the ROM CLI.
printf '%s\n' 'ALUDE HELLO.COM' 'ALUDE >DH0:result.txt HELLO.COM' \
    'ALUDE >DH0:ret.txt RET.COM' 'ALUDE >DH0:count.txt COUNT.COM' \
    'ALUDE >DH0:alphabet.txt ALPHABET.COM' 'ALUDE >DH0:sum.txt SUM.COM' \
    'ALUDE >DH0:call.txt CALL.COM' 'ALUDE >DH0:trim.txt TRIM.COM' \
    'ALUDE >DH0:args.txt ARGS.COM alpha beta' \
    'ALUDE >DH0:quoted.txt ARGS.COM "a  b" "" end' \
    'ALUDE >DH0:write.txt WRITE.COM alpha beta' \
    'ALUDE >DH0:flags.txt FLAGS.COM' \
    > "$dir/drive/S/Startup-Sequence"
printf 'Hello from ALUDE\r\n' > "$dir/expected"
printf '123456789' > "$dir/count.expected"
printf 'ABCDEFGHIJKLMNOPQRSTUVWXYZ' > "$dir/alphabet.expected"
printf '55' > "$dir/sum.expected"
printf 'Subroutine test passed\r\n' > "$dir/call.expected"
printf 'Left trimmed\r\n' > "$dir/trim.expected"
printf 'alpha beta\r\n' > "$dir/args.expected"
printf 'a  b  end\r\n' > "$dir/quoted.expected"
printf 'CPU flag tests passed\r\n' > "$dir/flags.expected"

stop() {
    kill "$pid" 2>/dev/null || :
    wait "$pid" || :
}

boot() {
    {
        printf '[fs-uae]\nbase_dir = %s\nkickstart_file = %s\n' "$dir" "$KICK13"
        printf 'amiga_model = A500\nslow_memory = 0\n'
        if [ "${STOCK_A500:-0}" = 1 ]; then
            printf 'chip_memory = 512\nfast_memory = 0\n'
        else
            printf 'chip_memory = 1024\nfast_memory = 8192\n'
        fi
        printf 'hard_drive_0 = %s/drive\nhard_drive_0_label = DH0\n' "$dir"
        printf 'floppy_drive_count = 0\nsound_output = none\n'
    } > "$dir/test.fs-uae"
    HOME="$dir/home" XDG_DATA_HOME="$dir/home" "$FS_UAE" "$dir/test.fs-uae" > "$dir/console.log" 2>&1 &
    pid=$!
    trap stop EXIT
    trap 'exit 1' INT TERM
    seconds=0
    until cmp -s "$dir/$1.expected" "$dir/drive/$1.txt"; do
        if [ "$seconds" -ge 30 ] || ! kill -0 "$pid" 2>/dev/null; then
            echo "No matching $1 output. See $dir/console.log" >&2
            exit 1
        fi
        sleep 1
        seconds=$((seconds + 1))
    done
    stop
    trap - EXIT INT TERM
    log=$dir/Cache/Logs/fs-uae.log.txt
    grep -m 1 'KS ROM v1\.3 .*rev 34\.5' "$log"
    grep -m 1 'CPU=68000, FPU=0, MMU=0' "$log"
}

boot flags
cmp "$dir/expected" "$dir/drive/result.txt"
test -f "$dir/drive/ret.txt" && test ! -s "$dir/drive/ret.txt" || exit 1
cmp "$dir/count.expected" "$dir/drive/count.txt"
cmp "$dir/alphabet.expected" "$dir/drive/alphabet.txt"
cmp "$dir/sum.expected" "$dir/drive/sum.txt"
cmp "$dir/call.expected" "$dir/drive/call.txt"
cmp "$dir/trim.expected" "$dir/drive/trim.txt"
cmp "$dir/args.expected" "$dir/drive/args.txt"
cmp "$dir/quoted.expected" "$dir/drive/quoted.txt"
cmp "$dir/args.expected" "$dir/drive/write.txt"
cmp "$dir/flags.expected" "$dir/drive/flags.txt"
echo 'Kickstart 1.3 CLI smoke test passed without settings'

# 73 KiB is never a default candidate, even under memory pressure.
new_drive
cp build/test-psp.com "$dir/drive/PSP.COM"
cp build/test-stdin.com "$dir/drive/STDIN.COM"
cp build/test-catalog.com "$dir/drive/CAT.COM"
printf '4.00\r\nLOGS\r\n  ERR.TXT\r\n' > "$dir/catalog.expected"
printf '3.30\r\n' > "$dir/default.expected"
printf 'MinRAM=73\nMaxRAM=73\n' > "$dir/drive/S/ALUDE.cfg"
printf '\000\r1\100\022' > "$dir/psp.expected" # launch word 1240h
printf '\006 Amiga\r1\100\022' > "$dir/tail.expected"

# Keep reference bytes outside DH0:. CR and LF straddle the 256-byte boundary.
: > "$dir/empty.expected"
printf 'A\000$\032\200\377B' > "$dir/short.expected"
printf '%0255d\r\n\000$\032\200\377%0256dEND' 0 0 > "$dir/multi.expected"
for name in empty short multi; do
    cp "$dir/$name.expected" "$dir/drive/$name.in"
done

# Only the final output-only PSP dump signals that all echoes have returned.
printf '%s\n' 'ALUDE <DH0:multi.in >DH0:tail.txt PSP.COM Amiga' \
    'ALUDE <DH0:short.in >DH0:none.txt PSP.COM' \
    'ALUDE <DH0:empty.in >DH0:empty.out STDIN.COM' \
    'ALUDE <DH0:short.in >DH0:short.out STDIN.COM' \
    'ALUDE <DH0:multi.in >DH0:multi.out STDIN.COM' \
    'ALUDE <DH0:empty.in >DH0:cat.out --dos=4.00 --catalog D:0:LOGS F:1:ERR.TXT:42 -- CAT.COM' \
    'ALUDE >DH0:default.out CAT.COM' \
    'ALUDE >DH0:psp.txt PSP.COM' \
    > "$dir/drive/S/Startup-Sequence"
boot psp
cmp "$dir/catalog.expected" "$dir/drive/cat.out"
cmp "$dir/default.expected" "$dir/drive/default.out"
cmp "$dir/tail.expected" "$dir/drive/tail.txt"
cmp "$dir/psp.expected" "$dir/drive/none.txt"
for name in empty short multi; do
    cmp "$dir/$name.expected" "$dir/drive/$name.out"
done
echo 'Kickstart 1.3 configured PSP and redirected stdin checks passed'

# Exercise native locks, descent and DTA continuation on the 1.3 handler.
new_drive
mkdir -p "$dir/drive/DOS/SUB" "$dir/drive/DOS/BOX"
cp build/test-manifest.com "$dir/drive/M.COM"
printf 'abc' > "$dir/drive/DOS/SUB/a.txt"
: > "$dir/drive/DOS/SUB/B"
printf '[General]\nDOSVersion=4.00\n[Drives]\nC:=DH0:DOS/SUB\nA:=DF0:\n' > "$dir/drive/S/ALUDE.cfg"
printf '%s\n' 'ALUDE >DH0:mapped.txt M.COM' > "$dir/drive/S/Startup-Sequence"
printf 'A.TXT,3\r\nB,0\r\n' > "$dir/mapped.expected"
boot mapped
echo 'Kickstart 1.3 mapped directory checks passed'
