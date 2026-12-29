#!/bin/sh
set -eu

tmp=$(mktemp -d build/cli.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
image=$tmp/test.com
export HOME="$PWD/$tmp/home"
mkdir "$HOME"

case "$1" in
    host)
        prefix=build/
        settings=$HOME/.config/alude
        location=$settings/ALUDE.cfg
        run() { ./build/alude "$@"; } ;;
    amiga)
        prefix=DF1:
        printf '\000\000\003\363' > "$tmp/magic" # HUNK_HEADER
        dd if=build/amiga/ALUDE bs=4 count=1 2>/dev/null | cmp "$tmp/magic" -
        settings=$tmp/S
        location=S:ALUDE.cfg
        mkdir "$settings"
        run() {
            # Preserve binary output (notably A0h) without console UTF-8 conversion.
            PYTHONIOENCODING=latin1 "$VAMOS" -S -C 68000 -m 2048 -V "DF1:$PWD/build/amiga" \
                -V "MAP:$PWD/$tmp" -V "S:$PWD/$tmp/S" -- DF1:ALUDE "$@"
        } ;;
    *) exit 2 ;;
esac

# AmigaDOS 1.3 diagnostics may share the output handle, so capture both.
check() {
    expected=$1
    shift
    status=0
    run "$@" > "$tmp/out" 2>&1 || status=$?
    if [ "$status" != "$expected" ]; then
        printf 'Expected status %s, got %s for %s\n' "$expected" "$status" "$*" >&2
        head "$tmp/out" >&2
        exit 1
    fi
}

check_output() {
    expected_output=$1
    shift
    check 0 "$@"
    printf '%b' "$expected_output" | cmp - "$tmp/out"
}

check_probe_line() {
    run "$1" > "$tmp/out" 2> "$tmp/err"
    test ! -s "$tmp/err"
    printf '%s\r\n' "$2" | cmp - "$tmp/out"
}

check_echo() {
    status=0
    run build/test-stdin.com > "$tmp/out" 2> "$tmp/err" || status=$?
    test "$status" = 0
    test ! -s "$tmp/err"
    cmp "$tmp/in" "$tmp/out"
}

check_startup_exit() {
    check_output 'STARTUP EXIT OK\r\n' build/test-startup-exit.com
    check 1 build/test-startup-exit.com 1
    printf 'STARTUP EXIT OK\r\n' | cmp - "$tmp/out"
}

check_startup_tail() {
    check_output 'STARTUP TAIL EMPTY OK\r\n' build/test-startup-tail.com
    check_output 'STARTUP TAIL ARG OK\r\n' build/test-startup-tail.com Amiga
    check_output 'STARTUP TAIL LIMIT OK\r\n' build/test-startup-tail.com "$limit"
    check 2 build/test-startup-tail.com AmigX
    test ! -s "$tmp/out"
    check 2 build/test-startup-tail.com Amiga OS
    test ! -s "$tmp/out"
    check 2 build/test-startup-tail.com ''
    test ! -s "$tmp/out"
}

check_startup_quotes() {
    # Only the third spelling delivers literal double quotes to the guest.
    check_output 'STARTUP QUOTES TWO OK\r\n' build/test-startup-quotes.com Amiga OS
    check_output 'STARTUP QUOTES TWO OK\r\n' build/test-startup-quotes.com 'Amiga OS'
    check_output 'STARTUP QUOTES ONE OK\r\n' build/test-startup-quotes.com '"Amiga OS"'
    check 2 build/test-startup-quotes.com AmigX OS
    test ! -s "$tmp/out"
    check 2 build/test-startup-quotes.com '"Amiga OX"'
    test ! -s "$tmp/out"
    check 2 build/test-startup-quotes.com Amiga OS extra
    test ! -s "$tmp/out"
    check 2 build/test-startup-quotes.com '"Amiga OS'
    test ! -s "$tmp/out"
    check 2 build/test-startup-quotes.com "$limit"
    test ! -s "$tmp/out"
}

check_startup_argv() {
    check_output 'STARTUP ARGV OK\r\n' build/test-startup-argv.com Amiga
    check 2 build/test-startup-argv.com AmigX
    test ! -s "$tmp/out"
    check 2 build/test-startup-argv.com
    test ! -s "$tmp/out"
    check 2 build/test-startup-argv.com ''
    test ! -s "$tmp/out"
    check 2 build/test-startup-argv.com Amiga OS
    test ! -s "$tmp/out"
    check 2 build/test-startup-argv.com "$limit"
    test ! -s "$tmp/out"
}

check_startup_quoted_argv() {
    # Unlike the quotes probe, argc includes the guest program name.
    check_output 'STARTUP QUOTED ARGV THREE OK\r\n' build/test-startup-quoted-argv.com Amiga OS
    check_output 'STARTUP QUOTED ARGV THREE OK\r\n' build/test-startup-quoted-argv.com 'Amiga OS'
    check_output 'STARTUP QUOTED ARGV TWO OK\r\n' build/test-startup-quoted-argv.com '"Amiga OS"'
    check 2 build/test-startup-quoted-argv.com AmigX OS
    test ! -s "$tmp/out"
    check 2 build/test-startup-quoted-argv.com '"Amiga OX"'
    test ! -s "$tmp/out"
    check 2 build/test-startup-quoted-argv.com
    test ! -s "$tmp/out"
    check 2 build/test-startup-quoted-argv.com ''
    test ! -s "$tmp/out"
    check 2 build/test-startup-quoted-argv.com Amiga
    test ! -s "$tmp/out"
    check 2 build/test-startup-quoted-argv.com Amiga OS extra
    test ! -s "$tmp/out"
    check 2 build/test-startup-quoted-argv.com '"Amiga OS'
    test ! -s "$tmp/out"
    check 2 build/test-startup-quoted-argv.com "$limit"
    test ! -s "$tmp/out"
}

check_startup_single_word() {
    probe=build/test-startup-single-word.com
    check_output 'STARTUP SINGLE WORD PLAIN OK\r\n' "$probe" Amiga
    check_output 'STARTUP SINGLE WORD QUOTED OK\r\n' "$probe" '"Amiga"'
    check 2 "$probe"
    test ! -s "$tmp/out"
    check 2 "$probe" Amiga OS
    test ! -s "$tmp/out"
    # Include malformed tails with the same counts as both successful forms.
    for arg in AmigX '"AmigX"' '' '""' '"Amiga' 'Amiga"' '"Amiga"X' 'Amig"' '"Amig"X' "$limit"; do
        check 2 "$probe" "$arg"
        test ! -s "$tmp/out"
    done
}

check_startup_quoted_limit() {
    limit_probe=build/test-startup-quoted-limit.com
    zeros=$(printf '%0123d' 0)
    shorter=${zeros%0}
    quoted_limit="\"$zeros\""
    test "${#quoted_limit}" -eq 125
    check_output 'STARTUP QUOTED LIMIT OK\r\n' "$limit_probe" "$quoted_limit"
    check 2 "$limit_probe"
    test ! -s "$tmp/out"
    check 2 "$limit_probe" '"Amiga"'
    test ! -s "$tmp/out"
    # Keep the full count while changing the digits or quote positions.
    for bad_limit in "$limit" "\"X$shorter\"" "\"${shorter}X\"" \
                     "\"${zeros}X" "\"$shorter\"X" "X$zeros\""; do
        test "${#bad_limit}" -eq 125
        check 2 "$limit_probe" "$bad_limit"
        test ! -s "$tmp/out"
    done
    # One extra digit leaves no room for CR. The CLI rejects it before launch.
    check 10 "$limit_probe" "\"${zeros}0\""
    printf 'ALUDE: command tail exceeds 126 bytes\n' | cmp - "$tmp/out"
}

check_startup_quoted_second() {
    second_probe=build/test-startup-quoted-second.com
    check_output 'STARTUP QUOTED SECOND OK\r\n' "$second_probe" Amiga '"OS 3"'
    check_output 'STARTUP QUOTED SECOND OK\r\n' "$second_probe" 'Amiga "OS 3"'

    # Keep the count at 13 while changing content, spaces or quotes.
    check 2 "$second_probe" AmigX '"OS 3"'
    test ! -s "$tmp/out"
    check 2 "$second_probe" 'AmigaX"OS 3"'
    test ! -s "$tmp/out"
    for bad_second in '"OX 3"' '"OS 4"' '"OSX3"' 'XOS 3"' '"OS 3X' '"OS "X'; do
        check 2 "$second_probe" Amiga "$bad_second"
        test ! -s "$tmp/out"
    done

    check 2 "$second_probe"
    test ! -s "$tmp/out"
    check 2 "$second_probe" Amiga OS 3
    test ! -s "$tmp/out"
    check 2 "$second_probe" Amiga 'OS 3'
    test ! -s "$tmp/out"
    check 2 "$second_probe" Amiga '"OS 3'
    test ! -s "$tmp/out"
    check 2 "$second_probe" Amiga '"OS 3"' extra
    test ! -s "$tmp/out"
    check 2 "$second_probe" "$limit"
    test ! -s "$tmp/out"
}

reject_quoted_middle() {
    check 2 build/test-startup-quoted-middle.com "$@"
    test ! -s "$tmp/out"
}

check_startup_quoted_middle() {
    middle_probe=build/test-startup-quoted-middle.com
    check_output 'STARTUP QUOTED MIDDLE OK\r\n' "$middle_probe" Amiga '"OS 3"' DOS
    check_output 'STARTUP QUOTED MIDDLE OK\r\n' "$middle_probe" 'Amiga "OS 3" DOS'

    # Keep all 17 bytes, including cases that move or replace the post-quote space.
    reject_quoted_middle AmigX '"OS 3"' DOS
    reject_quoted_middle Amiga '"OS 3"' DOX
    reject_quoted_middle Amiga '"OS 3"' 'D"S'
    reject_quoted_middle 'AmigaX"OS 3" DOS'
    reject_quoted_middle 'Amiga "OS 3"XDOS'
    reject_quoted_middle 'Amiga "OS 3 "DOS'
    for bad_middle in '"OX 3"' '"OS 4"' '"OSX3"' 'XOS 3"' '"OS 3X' '"OS "X'; do
        reject_quoted_middle Amiga "$bad_middle" DOS
    done

    reject_quoted_middle
    reject_quoted_middle Amiga OS 3 DOS
    reject_quoted_middle Amiga 'OS 3' DOS
    reject_quoted_middle Amiga '"OS 3"'
    reject_quoted_middle Amiga '"OS 3' DOS
    reject_quoted_middle Amiga '"OS 3"' DOS extra
    reject_quoted_middle "$limit"
}

reject_quoted_pair() {
    check 2 build/test-startup-quoted-pair.com "$@"
    test ! -s "$tmp/out"
}

check_startup_quoted_pair() {
    pair_probe=build/test-startup-quoted-pair.com
    check_output 'STARTUP QUOTED PAIR OK\r\n' "$pair_probe" '"Amiga OS"' '"DOS 3"'
    check_output 'STARTUP QUOTED PAIR OK\r\n' "$pair_probe" '"Amiga OS" "DOS 3"'

    # Keep the count at 19, changing one quoted word or the close/space/open boundary.
    for bad_first in '"AmigX OS"' '"Amiga OX"' '"AmigaXOS"' 'XAmiga OS"' \
                     '"Amiga OSX' '"Amiga O"X' '" AmigaOS"'; do
        reject_quoted_pair "$bad_first" '"DOS 3"'
    done
    for bad_last in '"DOX 3"' '"DOS 4"' '"DOSX3"' 'XDOS 3"' '"DOS 3X' \
                    '"DOS "X' '"DOS3 "' '"D"S 3"' '"DO  3"'; do
        reject_quoted_pair '"Amiga OS"' "$bad_last"
    done
    reject_quoted_pair '"Amiga OS"X"DOS 3"'
    reject_quoted_pair '"Amiga OS ""DOS 3"'
    reject_quoted_pair '"Amiga OS"" DOS 3"'

    reject_quoted_pair
    reject_quoted_pair Amiga OS DOS 3
    reject_quoted_pair 'Amiga OS' 'DOS 3'
    reject_quoted_pair '"Amiga OS"'
    reject_quoted_pair '"Amiga OS"' 'DOS 3'
    reject_quoted_pair 'Amiga OS' '"DOS 3"'
    reject_quoted_pair '"Amiga OS"' '"DOS 3'
    reject_quoted_pair '"Amiga OS""DOS 3"'
    reject_quoted_pair '"Amiga OS"' '"DOS 3"' extra
    reject_quoted_pair Amiga '"OS 3"' DOS
    reject_quoted_pair "$limit"
}

reject() {
    check 10 "$image"
    grep -F "ALUDE: $1" "$tmp/out" >/dev/null
}

check_output 'Hello from ALUDE\r
' "${prefix}HELLO.COM"
printf '\303' | cmp - build/RET.COM # minimum image: a single RET through the PSP
check 0 "${prefix}RET.COM"
test ! -s "$tmp/out"
check_output '123456789' "${prefix}COUNT.COM"
check_output 'ABCDEFGHIJKLMNOPQRSTUVWXYZ' "${prefix}ALPHABET.COM"
check_output '55' "${prefix}SUM.COM"
check_output 'Subroutine test passed\r
' "${prefix}CALL.COM"
check_output 'CPU flag tests passed\r
' "${prefix}FLAGS.COM"
check_output 'Left trimmed\r\n' "${prefix}TRIM.COM"

args=${prefix}ARGS.COM
check_output '\r\n' "$args"
check_output 'one\r\n' "$args" one
check_output 'alpha beta\r\n' "$args" alpha beta
check_output 'a  b $ -n DF0:missing\r\n' "$args" 'a  b' '$' -n DF0:missing
check_output ' beta \r\n' "$args" '' beta ''
limit=$(printf '%0125d' 0)
check_output "$limit\r\n" "$args" "$limit"

write=${prefix}WRITE.COM
check_output '\r\n' "$write"
check_output '\r\n' "$write" ''
check_output 'alpha beta\r\n' "$write" alpha beta
check_output 'a$b  end\r\n' "$write" 'a$b' '' end
check_output "$limit\r\n" "$write" "$limit"

# The same one-byte overlap shifts backward and propagates forward.
check_output 'AABCDE\r\nAAAAAA\r\n' build/test-copy.com
check_output 'Relocated\r\n' build/test-relocate.com
check_output 'XCHG OK\r\n' build/test-xchg.com
check_output 'LODS OK\r\n' build/test-lods.com
check_output 'ADC OK\r\n' build/test-adc.com
check_output 'NOT OK\r\n' build/test-not.com
check_output 'NEG OK\r\n' build/test-neg.com
check_output 'STC OK\r\n' build/test-stc.com
check_output 'ABABAB\r\n' build/test-unpack.com
check_output 'CS OK\r\n' build/test-cs-store.com
check_output 'DOS 3.30\r\n' build/test-version.com
check_output 'AX OK\r\n' build/test-moffs.com

# Last byte, then FEFFh..FFFFh, then four counted bytes (no sentinel).
check 0 build/test-write.com
{
    printf '!'
    dd if=/dev/zero bs=256 count=1 2>/dev/null
    printf '!A\000$B'
} | cmp - "$tmp/out"

# BX=1, CX=2, DX=FFFFh: not even the valid first byte may precede the error.
printf '\273\001\000\271\002\000\272\377\377\264\100\315\041' > "$image"
check 10 "$image"
printf 'ALUDE: DOS write exceeds COM segment (IP=010B, value=40)\n' | cmp - "$tmp/out"

# Inspect the tail, CR, entry opcode 31h ('1') and little-endian PSP:0002.
launch_end='\0000\0240' # 00 A0: no settings, enough memory for 640 KiB
psp_segment='\0000\0002' # 00 02: CS, DS, ES and SS all start at 0200h
segments="$psp_segment$psp_segment$psp_segment$psp_segment"
environment='\0377\0001' # FF 01: environment pointer at PSP:002C
check_output "$segments$launch_end$environment" build/test-segments.com
check_probe_line build/test-drive.com 'DRIVE OK'
check_output 'IFSFUNC ABSENT\r\n' --dos=4.00 -- build/test-ifs-check.com
check_output 'IFSFUNC ABSENT\r\n' --dos=4.00 --catalog D:0:LOGS -- build/test-ifs-check.com
check_output 'APPEND ABSENT OFF\r\n' build/test-append-query.com
check_output 'APPEND ABSENT OFF\r\n' --dos=4.00 --catalog D:0:LOGS -- build/test-append-query.com
check_output 'QUERY OK\r\n' --dos=4.00 build/test-msg-query.com
check_output 'QUERY OK\r\n' --dos=4.00 --catalog D:0:LOGS -- build/test-msg-query.com
check 10 build/test-msg-query.com
grep -F 'unsupported interrupt (IP=010B, value=2F)' "$tmp/out" >/dev/null
check_output 'MEDIA OK\r\n' --catalog D:0:LOGS -- build/test-media.com
check 10 build/test-media.com
grep -F 'unsupported INT 21h function' "$tmp/out" >/dev/null
# Root files only, in record order. A small result follows a full 32-bit size.
check_output 'Z.BIN,4294967295\r\nA,0\r\nB.ZIP,65537\r\n' --dos=4.00 --catalog \
    D:0:S F:1:H:4 F:0:Z.BIN:4294967295 F:0:A:0 F:0:B.ZIP:65537 -- build/test-manifest.com < /dev/null
check_output '' --catalog D:0:S D:1:T -- build/test-manifest.com < /dev/null
check_output '' --catalog D:0:S F:1:H:1 -- build/test-manifest.com < /dev/null
check_output '' build/test-manifest.com < /dev/null
check_output '4.00\r\nLOGS\r\n  ERR.TXT\r\n  OK\r\n' --dos=4.00 --catalog D:0:LOGS F:1:ERR.TXT:42 F:1:OK:4294967295 -- build/test-catalog.com < /dev/null
check_output '3.30\r\nLOGS\r\n' --catalog D:0:LOGS -- build/test-catalog.com < /dev/null
check_output '4.00\r\n' --dos=4.00 build/test-catalog.com
check_output '3.30\r\n' --dos=3.30 -- build/test-catalog.com
check_output '3.30\r\n' build/test-catalog.com
check_output "\012 --catalog\r1$launch_end" -- build/test-psp.com --catalog
check_output "\012 --catalog\r1$launch_end" --dos=4.00 --catalog D:0:X -- build/test-psp.com --catalog
for row in D:1:X D:0:CON D:0:.. D:0:a F:0:A:4294967296 F:0:A:-1 D:0:X:1 F:0:X: D:0:A/B; do
    check 10 --catalog "$row" -- build/test-catalog.com
    grep -F 'invalid catalog' "$tmp/out" >/dev/null
done
check 10 --catalog D:0:X F:0:X:0 -- build/test-catalog.com
check 10 --catalog F:0:X:0 D:1:Y -- build/test-catalog.com
check 10 --catalog D:0:X build/test-catalog.com
check 10 --catalog -- build/test-catalog.com
check 10 --dos=4.01 build/test-catalog.com
check_output '--dos=4.00 --catalog --\r\n' "$args" --dos=4.00 --catalog --
printf 'LOGS on stdin only' > "$tmp/redirect"
check_output '4.00\r\nLOGS\r\n  ERR.TXT\r\n' --dos=4.00 --catalog D:0:LOGS F:1:ERR.TXT:42 -- build/test-catalog.com < "$tmp/redirect"
check_output '4.00\r\n' --dos=4.00 build/test-catalog.com < "$tmp/redirect"
check 10 --dos=4.00 --dos=3.30 build/test-catalog.com
check_probe_line build/test-ss-store-byte.com 'SS BYTE OK'
check_probe_line build/test-ss-byte-load.com 'SS BYTE LOAD OK'
check_probe_line build/test-ss-load.com 'SS LOAD OK'
check_probe_line build/test-cs-lodsb.com 'CS LODSB OK'
check_probe_line build/test-ss-lodsb.com 'SS LODSB OK'
check_probe_line build/test-mov-imm-mem.com 'MOV IMM MEM OK'
check_probe_line build/test-es-cmp.com 'ES CMP OK'
check_probe_line build/test-ds-and.com 'DS AND OK'
check_probe_line build/test-ds-logic.com 'DS LOGIC OK'
check_probe_line build/test-ds-jmp.com 'DS JMP OK'
check_probe_line build/test-ds-load-word.com 'DS LOAD OK'
check_probe_line build/test-ds-store-word.com 'DS STORE OK'
check_probe_line build/test-ss-store-imm.com 'SS STORE IMM OK'
check_probe_line build/test-neg-byte.com 'NEG BYTE OK'
check_probe_line build/test-neg-memory.com 'NEG MEM OK'
check_probe_line build/test-ss-inc.com 'SS INC OK'
check_probe_line build/test-ss-dec.com 'SS DEC OK'
check_probe_line build/test-ss-push-word.com 'SS PUSH WORD OK'
check_probe_line build/test-ss-push-cs.com 'SS PUSH CS OK'
check_probe_line build/test-imul.com 'IMUL OK'
check_probe_line build/test-idiv.com 'IDIV OK'
check_probe_line build/test-cs-mul.com 'CS MUL OK'
check_probe_line build/test-ss-div-word.com 'SS DIV OK'
check_probe_line build/test-ss-es.com 'SS ES OK'
check_probe_line build/test-ss-sub.com 'SS SUB OK'
check_probe_line build/test-ss-cmp-source.com 'SS CMP SOURCE OK'
check_probe_line build/test-es-reg-cmp.com 'ES REG CMP OK'
check_probe_line build/test-ss-direct-al.com 'SS LOAD AL OK'
check_probe_line build/test-ss-direct-ax.com 'SS LOAD AX OK'
check_probe_line build/test-ss-cmp-iw.com 'SS CMP IW OK'
check_probe_line build/test-ss-imm-cmp.com 'SS CMP OK'
check_probe_line build/test-cmpsb.com 'CMPSB OK'
check_probe_line build/test-cs-store-ax.com 'CS STORE AX OK'
check_probe_line build/test-es-store-ax.com 'ES STORE AX OK'
check_probe_line build/test-cs-push-word.com 'CS PUSH OK'
check_probe_line build/test-cs-call-word.com 'CS CALL OK'
check_probe_line build/test-guest-int.com 'GUEST INT OK'
check_probe_line build/test-popf.com 'POPF OK'
check_probe_line build/test-iret.com 'IRET OK'
check_probe_line build/test-escape.com 'ESC OK'
check_probe_line build/test-ds-call.com 'DS CALL OK'
check_probe_line build/test-cs-or-byte.com 'CS OR OK'
check_probe_line build/test-cs-byte-cmp.com 'CS CMP BYTE OK'
check_probe_line build/test-cs-byte-load.com 'CS LOAD OK'
check_probe_line build/test-cs-word-cmp.com 'CS WORD CMP OK'
check_probe_line build/test-es-word-cmp.com 'ES WORD CMP OK'
check_probe_line build/test-es-imm-cmp.com 'ES IMM CMP OK'
check_probe_line build/test-es-add-byte.com 'ES BYTE ADD OK'
check_probe_line build/test-es-add-source.com 'ES ADD OK'
check_probe_line build/test-es-adc.com 'ES ADC OK'
check_probe_line build/test-sbb-byte.com 'SBB BYTE OK'
check_probe_line build/test-adc-byte-source.com 'ADC BYTE OK'
check_probe_line build/test-adc-dest.com 'ADC DEST OK'
check_probe_line build/test-lahf.com 'LAHF OK'
check_probe_line build/test-sahf.com 'SAHF OK'
check_probe_line build/test-es-dec.com 'ES DEC OK'
check_probe_line build/test-es-inc.com 'ES INC OK'
check_probe_line build/test-word-mask.com 'WORD MASK OK'
check_probe_line build/test-ss-test.com 'SS TEST OK'
check_probe_line build/test-es-test.com 'ES TEST OK'
check_probe_line build/test-es-word-test.com 'ES WORD TEST OK'
check_probe_line build/test-es-shl.com 'ES SHL OK'
check_output 'MOV SS OK\r\n' build/test-mov-ss.com
check_output 'CLI STI OK\r\n' build/test-cli-sti.com
check_output 'SHIFT CL OK\r\n' build/test-shift-cl.com
check_output 'RESIZE OK\r\n' build/test-resize.com
check_output 'STARTUP OK\r\n' build/test-startup.com
check_output 'SHR BYTE OK\r\n' build/test-shr-byte.com
check_output 'RCL WORD OK\r\n' build/test-rcl-word.com
check_output 'ROTATE WORD OK\r\n' build/test-rotate-word.com
check_output 'RCR BYTE OK\r\n' build/test-rcr-byte.com
check_output 'ROL BYTE OK\r\n' build/test-rol-byte.com
check_output 'SAR CL OK\r\n' build/test-sar-cl.com
check_output 'SAR ONE OK\r\n' build/test-sar-one.com
check_output 'SHL ONE OK\r\n' build/test-shl-one.com
check_output 'SHR ONE OK\r\n' build/test-shr-one.com
check_output 'XLAT OK\r\n' build/test-xlat.com
check_output 'ES LODSB OK\r\n' build/test-es-lodsb.com
check_output 'ES LODSW OK\r\n' build/test-es-lodsw.com
check_output 'DS LOAD AL OK\r\n' build/test-ds-load-al.com
check_output 'STOSB OK\r\n' build/test-stosb.com
check_output 'REP STOSB OK\r\n' build/test-rep-stosb.com
check_output 'REPNE SCASB OK\r\n' build/test-repne-scasb.com
check_output 'C:\\APP.COM\r\n' build/test-environment.com
check_output 'DS STACK OK\r\n' build/test-ds-stack.com
check_output 'POP MEM OK\r\n' build/test-pop-mem.com
check_output 'JMP INDIRECT OK\r\n' build/test-jmp-indirect.com
check_output 'CALL INDIRECT OK\r\n' build/test-call-indirect.com
check_output 'ES FAR CALL OK\r\n' build/test-es-far-call.com
check_output 'PUSH CS OK\r\n' build/test-push-cs.com
check_output 'RETF OK\r\n' build/test-retf.com
check_output 'PUSH RM OK\r\n' build/test-push-rm.com
check_output 'DEC MEM OK\r\n' build/test-dec-mem.com
check_output 'XCHG BYTE OK\r\n' build/test-xchg-byte.com
check_output 'XCHG MEM OK\r\n' build/test-xchg-mem.com
check_output 'VECTORS OK\r\n' build/test-vectors.com
check_output 'SET VECTORS OK\r\n' build/test-set-vectors.com
check_output 'SS LES LDS OK\r\n' build/test-ss-les.com
check_output 'LES OK\r\n' build/test-les.com
check_output 'LDS OK\r\n' build/test-lds.com
check_output 'BIOS TICKS OK\r\n' build/test-bios-ticks.com
check_output 'STARTUP TIME OK\r\n' build/test-startup-time.com
check_output 'STARTUP ARGS OK\r\n' build/test-startup-args.com
check_startup_exit
check_output 'STARTUP ENV OK\r\n' build/test-startup-env.com
check_startup_tail
check_startup_quotes
check_startup_argv
check_output 'STARTUP ENV COPY OK\r\n' build/test-startup-env-copy.com
check_output 'STARTUP ALLOC OK\r\n' build/test-startup-alloc.com
check_output 'STARTUP VERSION OK\r\n' build/test-startup-version.com
check_output 'STARTUP NAME BOUNDARY OK\r\n' build/test-startup-name-boundary.com
check_startup_quoted_argv
check_output 'STARTUP SEPARATORS OK\r\n' build/test-startup-separators.com
check_output 'STARTUP QUOTED TAB OK\r\n' build/test-startup-quoted-tab.com
check_output 'STARTUP QUOTE TRANSITION OK\r\n' build/test-startup-quote-transition.com
check_startup_single_word
check_startup_quoted_limit
check_startup_quoted_second
check_startup_quoted_middle
check_startup_quoted_pair
check_output '' build/test-display.com
check_output '' build/video_info.com
check_output '' build/word_math.com
check_output '' --display=cli build/video_cursor.com
check_output '' --display=cli build/video_memory.com
check_output '' --display=cli build/video_transfer.com
check_output '' --display=cli build/video_scroll.com
check_output '' --display=cli build/video_bda.com
check_output '' --display=cli build/video_palette.com
doc="$tmp/doc"
if [ "$1" = amiga ]; then
    doc=S:doc
    printf ab >"$settings/doc"
else
    printf ab >"$doc"
fi
check_output '' "--document=$doc" build/document_check.com
check_output 'Hi\r\n' build/video_hello.com
check_output '' build/test-date.com
check_output '' build/test-dbcs.com
check_output '' --dos=4.00 build/test-dbcs4.com
check_output '' --dos=4.00 --catalog D:0:LOGS -- build/test-dbcs4.exe
check_output '' build/test-ioctl.com
check_output '' build/test-error-query.com
check_output '' --dos=4.00 --catalog D:0:LOGS -- build/test-error-query.com
check_output '' build/test-ioctl-set.com
check_output '' --dos=4.00 build/test-ioctl-set.com
check_output "\000\r1$launch_end" build/test-psp.com
check_output "\0013 alpha beta\r1$launch_end" build/test-psp.com alpha beta
check_output "\0001 \r1$launch_end" build/test-psp.com ''
# Literal quotes are guest bytes. A DOS shell can also leave redirect padding.
check_output "\0010 \"Alpha\"\r1$launch_end" build/test-psp.com '"Alpha"'
check_output "\0013 /N \"Alpha\"\r1$launch_end" build/test-psp.com /N '"Alpha"'
check_output "\0016 /V /C \"Alpha\"\r1$launch_end" build/test-psp.com /V /C '"Alpha"'
check_output "\0012 \"Alpha\"  \r1$launch_end" build/test-psp.com '"Alpha"  '
check_output "~ $limit\r1$launch_end" build/test-psp.com "$limit" # '~' = 126

mkdir -p "$settings"
config=$settings/ALUDE.cfg
test ! -e "$config"
mkdir "$config" # A directory is not a missing or empty file, even as root.
check 10 "$args"
printf 'ALUDE: %s: cannot read settings\n' "$location" | cmp - "$tmp/out"
rmdir "$config"
printf '[General]\nDOSVersion=4.00\n[Memory]\nMinRAM=72\nMaxRAM=640\n' >"$config"
check_output '4' build/drive_profile.com
check_output '3' --dos=3.30 build/drive_profile.com
printf '[General]\nDOSVersion=3.30\n[Drives]\nC:=DH0:DOS\na:=DF0:\n' >"$config"
check_output '4' --dos=4.00 --catalog D:0:TEST -- build/drive_profile.com
check_output '3' --catalog D:0:TEST -- build/drive_profile.com
mkdir -p "$tmp/c/box" "$tmp/d"
printf abc >"$tmp/c/a.txt"
: >"$tmp/c/R"
: >"$tmp/d/Z"
root=$PWD/$tmp/
if test "$1" = amiga; then root=MAP:; fi
printf '[Drives]\nC:=%sc\nD:=%sd\nA:=%sabsent\n' "$root" "$root" "$root" >"$config"
check_output '' build/drive_map.com
check_output 'A.TXT,3\r\nR,0\r\n' build/test-manifest.com
printf '[General]\nDefaultDrive=D:\n[Drives]\nD:=%sd\nC:=%sc\n' "$root" "$root" >"$config"
check_output 'Z,0\r\n' build/test-manifest.com
check_output 'X,8\r\n' --catalog F:0:X:8 -- build/test-manifest.com
printf '[General]\nDOSVersion=3.31\n' >"$config"
check 10 --dos=4.00 build/drive_profile.com
printf '[Drives]\nD:=DH1:\n' >"$config"
check 10 build/drive_profile.com
grep -q 'default drive has no mapping' "$tmp/out"

: > "$config"
check_output "\000\r1$launch_end" build/test-psp.com
printf 'MaxRAM=72' > "$config" # Omitted MinRAM defaults to 72.
check_output "$segments\0000\0022$environment" build/test-segments.com
check_probe_line build/test-drive.com 'DRIVE OK'
check_probe_line build/test-ss-store-byte.com 'SS BYTE OK'
check_probe_line build/test-ss-byte-load.com 'SS BYTE LOAD OK'
check_probe_line build/test-ss-load.com 'SS LOAD OK'
check_probe_line build/test-cs-lodsb.com 'CS LODSB OK'
check_probe_line build/test-ss-lodsb.com 'SS LODSB OK'
check_probe_line build/test-mov-imm-mem.com 'MOV IMM MEM OK'
check_probe_line build/test-es-cmp.com 'ES CMP OK'
check_probe_line build/test-ds-and.com 'DS AND OK'
check_probe_line build/test-ds-logic.com 'DS LOGIC OK'
check_probe_line build/test-ds-jmp.com 'DS JMP OK'
check_probe_line build/test-ds-load-word.com 'DS LOAD OK'
check_probe_line build/test-ds-store-word.com 'DS STORE OK'
check_probe_line build/test-ss-store-imm.com 'SS STORE IMM OK'
check_probe_line build/test-neg-byte.com 'NEG BYTE OK'
check_probe_line build/test-neg-memory.com 'NEG MEM OK'
check_probe_line build/test-ss-inc.com 'SS INC OK'
check_probe_line build/test-ss-dec.com 'SS DEC OK'
check_probe_line build/test-ss-push-word.com 'SS PUSH WORD OK'
check_probe_line build/test-ss-push-cs.com 'SS PUSH CS OK'
check_probe_line build/test-imul.com 'IMUL OK'
check_probe_line build/test-idiv.com 'IDIV OK'
check_probe_line build/test-cs-mul.com 'CS MUL OK'
check_probe_line build/test-ss-div-word.com 'SS DIV OK'
check_probe_line build/test-ss-es.com 'SS ES OK'
check_probe_line build/test-ss-sub.com 'SS SUB OK'
check_probe_line build/test-ss-cmp-source.com 'SS CMP SOURCE OK'
check_probe_line build/test-es-reg-cmp.com 'ES REG CMP OK'
check_probe_line build/test-ss-direct-al.com 'SS LOAD AL OK'
check_probe_line build/test-ss-direct-ax.com 'SS LOAD AX OK'
check_probe_line build/test-ss-cmp-iw.com 'SS CMP IW OK'
check_probe_line build/test-ss-imm-cmp.com 'SS CMP OK'
check_probe_line build/test-cmpsb.com 'CMPSB OK'
check_probe_line build/test-cs-store-ax.com 'CS STORE AX OK'
check_probe_line build/test-es-store-ax.com 'ES STORE AX OK'
check_probe_line build/test-cs-push-word.com 'CS PUSH OK'
check_probe_line build/test-cs-call-word.com 'CS CALL OK'
check_probe_line build/test-guest-int.com 'GUEST INT OK'
check_probe_line build/test-popf.com 'POPF OK'
check_probe_line build/test-iret.com 'IRET OK'
check_probe_line build/test-escape.com 'ESC OK'
check_probe_line build/test-ds-call.com 'DS CALL OK'
check_probe_line build/test-cs-or-byte.com 'CS OR OK'
check_probe_line build/test-cs-byte-cmp.com 'CS CMP BYTE OK'
check_probe_line build/test-cs-byte-load.com 'CS LOAD OK'
check_probe_line build/test-cs-word-cmp.com 'CS WORD CMP OK'
check_probe_line build/test-es-word-cmp.com 'ES WORD CMP OK'
check_probe_line build/test-es-imm-cmp.com 'ES IMM CMP OK'
check_probe_line build/test-cs-arithmetic.com 'CS MATH OK'
check_output 'SEARCH OK\r\n' build/test-search.com
for probe in build/test-dta.com build/test-dta.exe; do
    check_output '\000\r' "$probe"
    check_output '\013 alpha beta\r' "$probe" alpha beta
done
check 0 build/test-grant.exe
test ! -s "$tmp/out"
check_probe_line build/test-es-add-byte.com 'ES BYTE ADD OK'
check_probe_line build/test-es-add-source.com 'ES ADD OK'
check_probe_line build/test-es-adc.com 'ES ADC OK'
check_probe_line build/test-sbb-byte.com 'SBB BYTE OK'
check_probe_line build/test-adc-byte-source.com 'ADC BYTE OK'
check_probe_line build/test-adc-dest.com 'ADC DEST OK'
check_probe_line build/test-lahf.com 'LAHF OK'
check_probe_line build/test-sahf.com 'SAHF OK'
check_probe_line build/test-es-dec.com 'ES DEC OK'
check_probe_line build/test-es-inc.com 'ES INC OK'
check_probe_line build/test-word-mask.com 'WORD MASK OK'
check_probe_line build/test-ss-test.com 'SS TEST OK'
check_probe_line build/test-es-test.com 'ES TEST OK'
check_probe_line build/test-es-word-test.com 'ES WORD TEST OK'
check_probe_line build/test-es-shl.com 'ES SHL OK'
check_output 'MOV SS OK\r\n' build/test-mov-ss.com
check_output 'CLI STI OK\r\n' build/test-cli-sti.com
check_output 'SHIFT CL OK\r\n' build/test-shift-cl.com
check_output 'RESIZE OK\r\n' build/test-resize.com
check_output 'STARTUP OK\r\n' build/test-startup.com
check_output 'SHR BYTE OK\r\n' build/test-shr-byte.com
check_output 'RCL WORD OK\r\n' build/test-rcl-word.com
check_output 'ROTATE WORD OK\r\n' build/test-rotate-word.com
check_output 'RCR BYTE OK\r\n' build/test-rcr-byte.com
check_output 'ROL BYTE OK\r\n' build/test-rol-byte.com
check_output 'SAR CL OK\r\n' build/test-sar-cl.com
check_output 'SAR ONE OK\r\n' build/test-sar-one.com
check_output 'SHL ONE OK\r\n' build/test-shl-one.com
check_output 'SHR ONE OK\r\n' build/test-shr-one.com
check_output 'XLAT OK\r\n' build/test-xlat.com
check_output 'ES LODSB OK\r\n' build/test-es-lodsb.com
check_output 'ES LODSW OK\r\n' build/test-es-lodsw.com
check_output 'DS LOAD AL OK\r\n' build/test-ds-load-al.com
check_output 'STOSB OK\r\n' build/test-stosb.com
check_output 'REP STOSB OK\r\n' build/test-rep-stosb.com
check_output 'REPNE SCASB OK\r\n' build/test-repne-scasb.com
check_output 'C:\\APP.COM\r\n' build/test-environment.com
check_output 'DS STACK OK\r\n' build/test-ds-stack.com
check_output 'POP MEM OK\r\n' build/test-pop-mem.com
check_output 'JMP INDIRECT OK\r\n' build/test-jmp-indirect.com
check_output 'CALL INDIRECT OK\r\n' build/test-call-indirect.com
check_output 'ES FAR CALL OK\r\n' build/test-es-far-call.com
check_output 'PUSH CS OK\r\n' build/test-push-cs.com
check_output 'RETF OK\r\n' build/test-retf.com
check_output 'PUSH RM OK\r\n' build/test-push-rm.com
check_output 'DEC MEM OK\r\n' build/test-dec-mem.com
check_output 'XCHG BYTE OK\r\n' build/test-xchg-byte.com
check_output 'XCHG MEM OK\r\n' build/test-xchg-mem.com
check_output 'VECTORS OK\r\n' build/test-vectors.com
check_output 'SET VECTORS OK\r\n' build/test-set-vectors.com
check_output 'SS LES LDS OK\r\n' build/test-ss-les.com
check_output 'LES OK\r\n' build/test-les.com
check_output 'LDS OK\r\n' build/test-lds.com
check_output 'BIOS TICKS OK\r\n' build/test-bios-ticks.com
check_output 'STARTUP TIME OK\r\n' build/test-startup-time.com
check_output 'STARTUP ARGS OK\r\n' build/test-startup-args.com
check_startup_exit
check_output 'STARTUP ENV OK\r\n' build/test-startup-env.com
check_startup_tail
check_startup_quotes
check_startup_argv
check_output 'STARTUP ENV COPY OK\r\n' build/test-startup-env-copy.com
check_output 'STARTUP ALLOC OK\r\n' build/test-startup-alloc.com
check_output 'STARTUP VERSION OK\r\n' build/test-startup-version.com
check_output 'STARTUP NAME BOUNDARY OK\r\n' build/test-startup-name-boundary.com
check_startup_quoted_argv
check_output 'STARTUP SEPARATORS OK\r\n' build/test-startup-separators.com
check_output 'STARTUP QUOTED TAB OK\r\n' build/test-startup-quoted-tab.com
check_output 'STARTUP QUOTE TRANSITION OK\r\n' build/test-startup-quote-transition.com
check_startup_single_word
check_startup_quoted_limit
check_startup_quoted_second
check_startup_quoted_middle
check_startup_quoted_pair
check_output '\000\r1\0000\0022' build/test-psp.com
printf 'MinRAM=73\nMaxRAM=73\n' > "$config"
check_output "$segments\0100\0022$environment" build/test-segments.com # 40 12: 73 KiB
check_output 'RESIZE OK\r\n' build/test-resize.com
check_output 'STARTUP OK\r\n' build/test-startup.com
printf 'MinRAM=256\nMaxRAM=256\nPreferFastRAM=No\nSystemReserve=0\n' > "$config"
check_output "$segments\0000\0100$environment" build/test-segments.com
check_output 'RESIZE OK\r\n' build/test-resize.com
check_output 'STARTUP OK\r\n' build/test-startup.com
check_output '\000\r1\0000\0100' build/test-psp.com # 00 40: 256 KiB
check_output '--ram=72 DF0:missing\r\n' "$args" --ram=72 DF0:missing

# Valid on both hosts, impossible to reserve in the 2 MiB vamos machine.
printf 'MaxRAM=72\nSystemReserve=4194303\n' > "$config"
if [ "$1" = amiga ]; then
    check 10 "$tmp/missing.com"
    printf 'ALUDE: cannot allocate guest RAM; free memory or check MinRAM and SystemReserve\n' | cmp - "$tmp/out"
else
    check_output '\000\r1\0000\0022' build/test-psp.com
fi

# A valid last assignment ends at byte 1024. Even a space beyond it is fatal.
printf '%1015sMaxRAM=72' '' > "$config"
check_output '\000\r1\0000\0022' build/test-psp.com
printf ' ' >> "$config"
check 10 "$args"
printf 'ALUDE: %s: settings exceed 1024 bytes\n' "$location" | cmp - "$tmp/out"
printf 'MaxRAM=72\n#\000' > "$config"
check 10 "$args"
printf 'ALUDE: %s:2: expected printable ASCII, tab, LF or CRLF\n' "$location" | cmp - "$tmp/out"

printf 'MaxRAM=256\r\n\n # comment\nPreferFastRAM=yes\n' > "$config"
check 10 "$args" -n
printf 'ALUDE: %s:4: PreferFastRAM must be Yes or No\n' "$location" | cmp - "$tmp/out"
check 10
printf 'Usage: ALUDE program.com [arguments ...]\n' | cmp - "$tmp/out"

# Require only the diagnostic: ARGS would always write at least CRLF.
check 10 "$args" "${limit}x"
printf 'ALUDE: command tail exceeds 126 bytes\n' | cmp - "$tmp/out"
check 10 "$args" "$limit" ''
printf 'ALUDE: command tail exceeds 126 bytes\n' | cmp - "$tmp/out"
check 10 "$args" "$(printf 'a\rb')"
printf 'ALUDE: command tail contains CR or LF\n' | cmp - "$tmp/out"
if [ "$1" = host ]; then
    # Relative HOME would find the malformed file if lookup were not skipped.
    (export HOME="$tmp/home"; check_output "\000\r1$launch_end" build/test-psp.com)
    (export HOME=''; check_output "\000\r1$launch_end" build/test-psp.com)
    (unset HOME; check_output "\000\r1$launch_end" build/test-psp.com)
    (export HOME="$HOME/$(printf '%05000d' 0)"; check 10 "$args")
    printf '%s\n' 'ALUDE: $HOME/.config/alude/ALUDE.cfg: cannot read settings' | cmp - "$tmp/out"
fi
rm "$config"

# Split Al|pha at 4096. Seeking the duplicate must reposition handle zero.
printf '%04094dAlpha\r\n\000\032\200\377' 0 > "$tmp/in"
if [ "$1" = host ]; then
    check_output 'Alpha\r\n\000\032\200\377' build/test-seek-stdin.com < "$tmp/in"
    # A rejected pipe seek must leave the unread suffix intact.
    cat "$tmp/in" | check_output 'pha\r\n\000\032\200\377' build/test-seek-stdin.com pipe
else
    # This vamos CLI maps stdin to CONSOLE: even with '< regular-file'.
    # Require a DOS error and verify that the suffix is still readable.
    check_output 'pha\r\n\000\032\200\377' build/test-seek-stdin.com console < "$tmp/in"
fi

printf 'AB' > "$tmp/in"
check_output 'AB' build/test-handles.com < "$tmp/in"
# Redirected output starts before the first read. Preserve the final byte at EOF.
for sample in '' 'A\r\n' 'A\r\nB\r\n' 'A'; do
    printf '%b' "$sample" > "$tmp/in"
    check_output "\r\n$sample" build/test-saved-input.com < "$tmp/in"
done
: > "$tmp/in"
check_echo < "$tmp/in"
printf 'A\000$\032\200\377B' > "$tmp/in"
check_echo < "$tmp/in"
# CR ends the first 256-byte request; LF begins the second. No final LF.
printf '%0255d\r\n\000$\032\200\377%0256dEND' 0 0 > "$tmp/in"
check_echo < "$tmp/in"
dd if="$tmp/in" bs=512 2>/dev/null | check_echo

if [ "$1" = host ]; then
    # Recording host, real CLI and COM runtime. Check the diagnostics too.
    if ! ./build/test-ownership > "$tmp/out" 2>&1; then
        head "$tmp/out" >&2
        exit 1
    fi
    diff -u - "$tmp/out" <<'END'
Usage: ALUDE program.com [arguments ...]
ALUDE: command tail exceeds 126 bytes
ALUDE: command tail contains CR or LF
ALUDE: command tail contains CR or LF
ALUDE: invalid DOS version
ALUDE: invalid catalog
ALUDE: cannot allocate startup workspace
ALUDE: cannot allocate catalog
ALUDE: invalid catalog
ALUDE: invalid catalog
ALUDE: test.cfg: cannot read settings
ALUDE: test.cfg: cannot read settings
ALUDE: test.cfg:2: MinRAM exceeds MaxRAM
ALUDE: test.cfg: settings exceed 1024 bytes
ALUDE: cannot allocate guest RAM; free memory or check MinRAM and SystemReserve
ALUDE: cannot allocate guest RAM; free memory or check MinRAM and SystemReserve
ALUDE: cannot read program
ALUDE: cannot read program
ALUDE: cannot read program
ALUDE: MZ executable not supported (IP=0000, value=00)
ALUDE: unsupported opcode (IP=0100, value=F4)
ALUDE: console write failed (IP=0104, value=02)
ALUDE: standard input read failed (IP=0107, value=3F)
ALUDE: Execution interrupted
ALUDE: Execution interrupted
ALUDE: Execution interrupted
END

    # A closed descriptor must not look like EOF.
    status=0
    run build/test-stdin.com > "$tmp/out" 2> "$tmp/err" <&- || status=$?
    test "$status" = 10
    test ! -s "$tmp/out"
    printf 'ALUDE: standard input read failed (IP=010A, value=3F)\n' | cmp - "$tmp/err"

    # BX=0, CX=2, DX=FFFFh: preflight even on an empty stream.
    printf '\272\377\377\261\002\264\077\315\041\303' > "$image"
    status=0
    run "$image" < /dev/null > "$tmp/out" 2> "$tmp/err" || status=$?
    test "$status" = 10
    test ! -s "$tmp/out"
    printf 'ALUDE: invalid DOS read buffer (IP=0107, value=3F)\n' | cmp - "$tmp/err"

    # A failed stdout write is fatal, not a guest short write.
    status=0
    run "$write" alpha 1>&- 2> "$tmp/out" || status=$?
    test "$status" = 10
    grep 'ALUDE: console write failed (IP=...., value=40)' "$tmp/out" >/dev/null

    # One UTF-8 character takes two bytes, plus the separator.
    check_output "\0003 \0303\0251\r1$launch_end" build/test-psp.com "$(printf '\303\251')"
    # vamos encodes LF as *N; nix13 delivers N rather than a literal LF.
    check 10 "$args" "$(printf 'a\nb')"
    printf 'ALUDE: command tail contains CR or LF\n' | cmp - "$tmp/out"
fi

check 10 "${prefix}LOOP.COM"
grep -F 'ALUDE: execution budget exhausted' "$tmp/out" >/dev/null

check 10
grep -F 'Usage: ALUDE program.com [arguments ...]' "$tmp/out" >/dev/null
check 10 "$tmp/missing.com"
grep -F 'cannot read program' "$tmp/out" >/dev/null

# MOV AX,4C2Ah / INT 21h returns AL, not a fixed success status.
printf '\270\052\114\315\041' > "$image"
check 42 "$image"
test ! -s "$tmp/out"

# INT 21h/AH=02h writes DL and returns it in AL.
printf '\262X\264\002\315\041\315\040' > "$image"
check_output X "$image"

# Print twice from DS:010Bh; '$' ends the string, not NUL. Exit via INT 20h.
printf '\272\013\001\264\011\315\041\315\041\315\040A\000B$ignored' > "$image"
check_output 'A\000BA\000B' "$image"

: > "$image"
reject 'invalid COM size'
printf 'MZ' > "$image"
reject 'MZ executable not supported'
printf 'ZM' > "$image"
reject 'MZ executable not supported'
# Write INT 21h to 010Ch. MOV AL at EOF takes its zero immediate from RAM
# and falls through to the new instruction with AH=4Ch.
printf '\273\014\001\270\315\041\211\007\264\114\260' > "$image"
check 0 "$image"
test ! -s "$tmp/out"
printf '\315' > "$image" # the zero-filled vector is decoded, not a fetch fault
reject 'unsupported interrupt (IP=0100, value=00)'
printf '\362\256\303' > "$image" # REPNE SCASB with CX=0; RET via the PSP
check_output '' "$image"
printf '\362' > "$image" # F2 00: zero-filled follower, not a fetch fault
reject 'unsupported opcode (IP=0100, value=F2)'
printf '\362\257' > "$image" # REPNE SCASW
reject 'unsupported opcode (IP=0100, value=F2)'
printf '\363\257\303' > "$image" # REPE SCASW with CX=0
check_output '' "$image"
printf '\270\377\377\216\300\271\001\000\362\256' > "$image" # ES=FFFFh, CX=1; REPNE SCASB
reject 'invalid guest memory access (IP=0108, value=00)'
printf '\363' > "$image" # F3 00: zero-filled follower, not a fetch fault
reject 'unsupported opcode (IP=0100, value=F3)'
printf '\363\252\303' > "$image" # REP STOSB with CX=0; RET via the PSP
check_output '' "$image"
printf '\362\253' > "$image" # REPNE STOSW
reject 'unsupported opcode (IP=0100, value=F2)'
printf '\270\377\377\216\300\271\001\000\363\252' > "$image" # ES=FFFFh, CX=1; REP STOSB
reject 'invalid guest memory access (IP=0108, value=00)'
printf '\270\377\377\216\300\252' > "$image" # MOV AX,FFFFh / MOV ES,AX / STOSB
reject 'invalid guest memory access (IP=0105, value=00)'
printf '\046' > "$image" # 26 00: zero-filled follower, not a fetch fault
reject 'unsupported opcode (IP=0100, value=26)'
printf '\066\255' > "$image" # SS:LODSW
reject 'unsupported opcode (IP=0100, value=36)'
printf '\270\377\377\216\320\066\254' > "$image" # MOV AX,FFFFh / MOV SS,AX / SS:LODSB
reject 'invalid guest memory access (IP=0105, value=00)'
printf '\046\046\255' > "$image" # chained ES overrides
reject 'unsupported opcode (IP=0100, value=26)'
printf '\270\377\377\216\300\046\254' > "$image" # MOV AX,FFFFh / MOV ES,AX / ES:LODSB
reject 'invalid guest memory access (IP=0105, value=00)'
# PUSH 00B8h via AX at SP=0, then JMP FFFEh: MOV AX's word starts at FFFFh.
printf '\274\000\000\270\270\000\120\351\364\376' > "$image"
reject 'invalid instruction fetch (IP=FFFE, value=00)'
printf '\274\001\000\120' > "$image" # MOV SP,1 / PUSH AX
reject 'invalid guest memory access (IP=0103'
printf '\306\006\001\003\132\212\026\001\003\264\002\315\041\303' > "$image"
check_output 'Z' "$image" # MOV byte [0301h],5Ah, then print the stored byte
printf '\306\300\132' > "$image" # C6 register form, not B0
reject 'unsupported opcode (IP=0100, value=C6)'
printf '\307\300\064\022' > "$image" # C7 register form, not B8
reject 'unsupported opcode (IP=0100, value=C7)'
printf '\307\016\377\377\064\022' > "$image" # C7 /1 rejected before accessing [FFFFh]
reject 'unsupported opcode (IP=0100, value=C7)'
printf '\307\006\377\377\064\022' > "$image" # MOV word [FFFFh],1234h
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\217\300' > "$image" # register form of 8F, not the one-byte POP AX
reject 'unsupported opcode (IP=0100, value=8F)'
printf '\217\016\377\377' > "$image" # 8F /1 rejected before accessing [FFFFh]
reject 'unsupported opcode (IP=0100, value=8F)'
printf '\217\006\377\377' > "$image" # POP word [FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\274\377\377\217\006\000\002' > "$image" # MOV SP,FFFFh / POP word [0200h]
reject 'invalid guest memory access (IP=0103, value=00)'
printf '\377\340' > "$image" # JMP AX with AX=0 reaches PSP:0000
check_output '' "$image"
printf '\377\350' > "$image" # FF /5 register form
reject 'unsupported opcode (IP=0100, value=FF)'
printf '\377\056\377\377' > "$image" # far JMP pointer cannot start at FFFFh
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\377\046\377\377' > "$image" # near JMP word [FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\270\006\001\377\340\220\364' > "$image" # JMP AX skips NOP and lands on HLT
reject 'unsupported opcode (IP=0106, value=F4)'
printf '\377\320' > "$image" # CALL AX with AX=0 reaches PSP:0000
check_output '' "$image"
printf '\377\330' > "$image" # FF /3 register form
reject 'unsupported opcode (IP=0100, value=FF)'
printf '\377\036\377\377' > "$image" # far CALL pointer crosses the segment end
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\377\026\377\377' > "$image" # near CALL word [FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\274\001\000\377\320' > "$image" # CALL AX with SP=1 cannot push the return IP
reject 'invalid guest memory access (IP=0103, value=00)'
printf '\270\006\001\377\320\220\364' > "$image" # CALL AX skips NOP and lands on HLT
reject 'unsupported opcode (IP=0106, value=F4)'
printf '\377\360\303' > "$image" # PUSH AX (AX=0); RET to PSP:0000
check_output '' "$image"
printf '\377\066\377\377' > "$image" # PUSH word [FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\274\001\000\377\360' > "$image" # MOV SP,1; PUSH AX (FF /6)
reject 'invalid guest memory access (IP=0103, value=00)'
printf '\377\076\377\377' > "$image" # FF /7 rejected before accessing [FFFFh]
reject 'unsupported opcode (IP=0100, value=FF)'
printf '\377\016\000\002\303' > "$image" # DEC word [0200h] in zero-filled RAM; RET
check_output '' "$image"
printf '\377\016\377\377' > "$image" # DEC word [FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\377\310' > "$image" # FF /1 register form, not 48
reject 'unsupported opcode (IP=0100, value=FF)'
printf '\377\006\377\377' > "$image" # INC word [FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\016\130\303' > "$image" # PUSH CS; POP AX; RET via the PSP
check_output '' "$image"
printf '\274\001\000\016' > "$image" # MOV SP,1 / PUSH CS
reject 'invalid guest memory access (IP=0103, value=00)'
printf '\016\313' > "$image" # PUSH CS alone gives RETF IP=0200h, saved CS=0000h (unmapped)
reject 'invalid instruction fetch (IP=0101, value=00)'
printf '\016\061\300\120\313' > "$image" # PUSH CS; XOR AX,AX; PUSH AX; RETF to PSP:0000
check_output '' "$image"
printf '\274\375\377\313' > "$image" # MOV SP,FFFDh; RETF cannot read CS at FFFFh
reject 'invalid guest memory access (IP=0103, value=00)'
printf '\016\270\006\001\120\313\364' > "$image" # RETF to HLT
reject 'unsupported opcode (IP=0106, value=F4)'
printf '\016\270\010\001\120\312\003\000\315\040' > "$image" # PUSH CS; PUSH 0108h; RETF 3; INT 20h
check_output '' "$image"
printf '\270\377\377\120\270\000\001\120\312\002\000' > "$image" # FFFF:0100 above 1 MiB
reject 'invalid instruction fetch (IP=0108, value=00)'
printf '\270\001\002\120\270\373\000\120\312\002\000\315\040' > "$image" # 0201:00FB aliases 0200:010B
check_output '' "$image"
printf '\056\313' > "$image" # CS override on RETF
reject 'unsupported opcode (IP=0100, value=2E)'
printf '\017' > "$image" # POP CS
reject 'unsupported opcode (IP=0100, value=0F)'
printf '\056\016' > "$image" # CS override on PUSH CS
reject 'unsupported opcode (IP=0100, value=2E)'
# Store INT 20h at PSP:0002h and RET there via PUSH BX.
printf '\273\002\000\270\315\040\211\007\123\303' > "$image"
check 0 "$image"
test ! -s "$tmp/out"
printf '\215\300' > "$image" # LEA requires a memory addressing form
reject 'unsupported opcode (IP=0100, value=8D)'
printf '\046\200\340\351' > "$image" # ES AND register form
reject 'unsupported opcode (IP=0100, value=26)'
printf '\046\200\310\026' > "$image" # ES OR register form
reject 'unsupported opcode (IP=0100, value=26)'
printf '\046\216\300' > "$image" # ES override with register source
reject 'unsupported opcode (IP=0100, value=26)'
printf '\216\310' > "$image" # MOV CS,AX
reject 'unsupported opcode (IP=0100, value=8E)'
printf '\216\026\377\377' > "$image" # MOV SS,[FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\270\377\377\216\320\120' > "$image" # MOV AX,FFFFh; MOV SS,AX; PUSH AX
reject 'invalid guest memory access (IP=0105, value=00)'
printf '\216\320\364' > "$image" # MOV SS,AX; HLT
reject 'unsupported opcode (IP=0102, value=F4)'
printf '\304\300' > "$image" # LES requires memory, not AX
reject 'unsupported opcode (IP=0100, value=C4)'
printf '\304\076\376\377' > "$image" # LES DI,[FFFE]: second word cannot wrap
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\305\300' > "$image" # LDS requires memory, not AX
reject 'unsupported opcode (IP=0100, value=C5)'
printf '\305\026\376\377' > "$image" # LDS DX,[FFFE]: second word cannot wrap
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\367\036\377\377' > "$image" # NEG word [FFFFh]: complete encoding, invalid word
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\366\330\303' > "$image" # NEG AL; RET
check_output '' "$image"
printf '\366\320\303' > "$image" # NOT AL; RET
check_output '' "$image"
printf '\366\350' > "$image" # IMUL AL remains unsupported
reject 'unsupported opcode (IP=0100, value=F6)'
printf '\323\340\303' > "$image" # SHL AX,CL with CL=0; RET via the PSP
check_output '' "$image"
printf '\323' > "$image" # zero-filled ModR/M selects unsupported D3 /0
reject 'unsupported opcode (IP=0100, value=D3)'
printf '\323\046\377\377' > "$image" # SHL word [FFFFh],CL even with CL=0
reject 'unsupported opcode (IP=0100, value=D3)'
printf '\323\360' > "$image" # reserved D3 /6
reject 'unsupported opcode (IP=0100, value=D3)'
printf '\321\343\367\306\001\000\303' > "$image" # SHL BX,1; TEST SI,1; RET
check_output '' "$image"
printf '\270\006\145\315\041\162\001\364\075\001\000\164\001\364\303' > "$image" # AX=6506h; require CF and AX=1; RET
check_output '' "$image"
printf '\270\007\145\315\041' > "$image" # AX=6507h
reject 'unsupported INT 21h function (IP=0103, value=65)'
printf '\270\002\000\273\012\000\367\363\264\114\315\041' > "$image" # DIV BX, quotient zero
check_output '' "$image"
printf '\367\373' > "$image" # IDIV BX with zero divisor
reject 'divide error (IP=0100, value=F7)'
printf '\272\000\200\270\000\000\273\377\377\367\373' > "$image" # -2147483648 / -1
reject 'divide error (IP=0109, value=F7)'
printf '\367\363' > "$image" # BX=0
reject 'divide error (IP=0100, value=F7)'
printf '\272\001\000\273\001\000\367\363' > "$image" # DX=BX=1
reject 'divide error (IP=0106, value=F7)'
printf '\365\321\333\321\353\303' > "$image" # CMC; RCR BX,1; SHR BX,1; RET
check_output '' "$image"
printf '\321\323\303' > "$image" # RCL BX,1; RET
check_output '' "$image"
printf '\321\027' > "$image" # RCL word [BX],1
reject 'unsupported opcode (IP=0100, value=D1)'
printf '\321\353\303' > "$image" # SHR BX,1; RET
check_output '' "$image"
printf '\321\057' > "$image" # SHR word [BX],1
reject 'unsupported opcode (IP=0100, value=D1)'
printf '\363\323\350' > "$image" # REP SHR AX,CL
reject 'unsupported opcode (IP=0100, value=F3)'
printf '\261\004\323\350\364' > "$image" # MOV CL,4; SHR AX,CL; HLT
reject 'unsupported opcode (IP=0104, value=F4)'
printf '\363\372' > "$image" # REP CLI
reject 'unsupported opcode (IP=0100, value=F3)'
printf '\373\364' > "$image" # STI; HLT
reject 'unsupported opcode (IP=0101, value=F4)'
printf '\372\315\020' > "$image" # CLI; INT 10h
reject 'unsupported BIOS video mode (IP=0101, value=00)'
printf '\365\365\303' > "$image" # CMC twice; RET
check_output '' "$image"
printf '\363\370' > "$image" # REP CLC
reject 'unsupported opcode (IP=0100, value=F3)'
printf '\363\365' > "$image" # REP CMC
reject 'unsupported opcode (IP=0100, value=F3)'
printf '\371\303' > "$image" # STC; RET via the PSP
check_output '' "$image"
printf '\363\371' > "$image" # REP STC
reject 'unsupported opcode (IP=0100, value=F3)'
printf '\371\364' > "$image" # STC; HLT
reject 'unsupported opcode (IP=0101, value=F4)'
printf '\360\206\005' > "$image" # LOCK XCHG AL,[DI]
reject 'unsupported opcode (IP=0100, value=F0)'
printf '\207\006\001\002\303' > "$image" # XCHG AX,[0201h] in zero-filled RAM; RET
check_output '' "$image"
printf '\207\006\377\377' > "$image" # XCHG AX,[FFFFh]
reject 'invalid guest memory access (IP=0100, value=00)'
printf '\206\006\377\377\315\040' > "$image" # a single byte fits at FFFFh
check_output '' "$image"
printf '\360\207\006\001\002' > "$image" # LOCK XCHG AX,[0201h]
reject 'unsupported opcode (IP=0100, value=F0)'
printf '\364' > "$image"
reject 'unsupported opcode (IP=0100, value=F4)'
printf '\315\020' > "$image"
reject 'unsupported BIOS video mode (IP=0100, value=00)'
printf '\315\032\303' > "$image" # INT 1Ah with initial AH=0; RET via the PSP
check_output '' "$image"
printf '\264\001\315\032' > "$image"
reject 'unsupported INT 1Ah function (IP=0102, value=01)'
printf '\315\032\364' > "$image" # Successful query followed by HLT
reject 'unsupported opcode (IP=0102, value=F4)'
printf '\315\032\264\377\315\032' > "$image"
reject 'unsupported INT 1Ah function (IP=0104, value=FF)'
# Empty stdin request with carry set: JNC skips HLT, then RET via PSP.
printf '\371\264\077\315\041\163\001\364\303' > "$image"
check_output '' "$image" < /dev/null
# BX=0100h, CX=0: JC skips HLT and AH=4Ch exits with the error in AL.
printf '\273\000\001\264\077\315\041\162\001\364\264\114\315\041' > "$image"
check 6 "$image" < /dev/null
test ! -s "$tmp/out"
# A second INT uses the returned minor version as AH, not the original 30h.
printf '\270\001\060\315\041\315\041' > "$image"
reject 'unsupported INT 21h function (IP=0105, value=1E)'
# Querying vector 06h leaves it unset. Installing DS:0000 enters the PSP INT 20h.
printf '\270\006\065\315\041\315\006' > "$image"
reject 'unsupported interrupt (IP=0105, value=06)'
printf '\270\006\045\315\041\315\006' > "$image"
check_output '' "$image"
# Set 21h to DS:002A, read it back and exit with BL through the same INT.
printf '\262\052\270\041\045\315\041\264\065\315\041\210\330\264\114\315\041' > "$image"
check 42 "$image"
test ! -s "$tmp/out"
# Unsupported functions still report their own IP and AH after set/get.
printf '\270\006\045\315\041\264\065\315\041\264\046\315\041' > "$image"
reject 'unsupported INT 21h function (IP=010B, value=26)'
# MOV DI,BX / MOVSB: only the access through the returned ES:DI faults.
printf '\270\006\065\315\041\211\337\244' > "$image"
reject 'invalid guest memory access (IP=0107'
# Get current directory at unmapped FFFF:0000, default drive.
printf '\270\377\377\216\330\264\107\315\041' > "$image"
reject 'invalid DOS directory buffer (IP=0107, value=47)'
# The fixed drive reply does not enable changing drive, directory or opening files.
printf '\264\016\315\041' > "$image"
reject 'unsupported INT 21h function (IP=0102, value=0E)'
printf '\264\073\315\041' > "$image"
reject 'unsupported INT 21h function (IP=0102, value=3B)'
printf '\264\075\315\041' > "$image"
reject 'unsupported INT 21h function (IP=0102, value=3D)'
check_output 'ALLOC OK\r\n' build/test-allocate.com
# Free remains unsupported.
printf '\264\111\315\041' > "$image"
reject 'unsupported INT 21h function (IP=0102, value=49)'
# BX=0: JC skips HLT, then AH=4Ch returns the guest error in AL.
printf '\264\112\315\041\162\001\364\264\114\315\041' > "$image"
check 9 "$image"
test ! -s "$tmp/out"
printf '\273\020\000\264\112\315\041\364' > "$image" # shrink to PSP, then HLT
reject 'unsupported opcode (IP=0107, value=F4)'
printf '\264\112\315\032' > "$image"
reject 'unsupported INT 1Ah function (IP=0102, value=4A)'
printf '\272\377\377\264\011\315\041' > "$image" # DS:FFFF, no delimiter
check 10 "$image"
printf 'ALUDE: unterminated DOS string (IP=0105, value=09)\n' | cmp - "$tmp/out"

# Last valid image byte is at FFFD. The initial zero stack word is reserved.
printf '\315\040' > "$image"
dd if=/dev/zero bs=65276 count=1 2>/dev/null >> "$image"
check 0 "$image"
test ! -s "$tmp/out"
printf 'x' >> "$image"
reject 'invalid COM size'
# A 32-byte MZ header and code at relative 1000:0000, past the COM window.
printf 'MZ\152\001\060\001\000\000\002\000\000\000\377\377\000\020\000\200' > "$image"
printf '\000\000\000\000\000\020\034\000\000\000\000\000\000\000' >> "$image"
dd if=/dev/zero bs=65536 count=1 2>/dev/null >> "$image"
printf '\315\040' >> "$image"
dd if=/dev/zero bs=89928 count=1 2>/dev/null >> "$image"
check_output '' "$image"
printf 'x' >> "$image"
reject 'invalid COM size'
printf '%s CLI checks passed\n' "$1"
