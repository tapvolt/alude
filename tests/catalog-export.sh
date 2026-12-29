#!/bin/sh
set -eu
tool=$PWD/build/catalog-export
cli=$PWD/build/alude
probe=$PWD/build/test-catalog.com
tmp=$(mktemp -d build/catalog-export.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
(
    cd "$tmp"
    reject() {
        if "$tool" "$@" >out 2>err || test -s out || ! test -s err; then
            echo "expected clean rejection: $*" >&2
            exit 1
        fi
    }
    mkdir snap
    "$tool" snap >out
    printf '\n' >expected
    cmp expected out
    mkdir snap/Z snap/A snap/A/SUB
    printf 'abc' >snap/Z/X
    printf '1' >snap/A/NOTE.TXT
    : >snap/B
    truncate -s 4294967295 snap/A/SUB/BIG
    printf 'D:0:A F:0:B:0 D:0:Z F:1:NOTE.TXT:1 D:1:SUB F:3:X:3 F:5:BIG:4294967295\n' >expected
    "$tool" snap >out
    cmp expected out
    # Feed the generated IDs to DOS. The probe visits A and lists only its files.
    IFS=' ' read -r records <out
    set -f
    # Split the validated record line into separate launcher arguments.
    set -- $records
    "$cli" --dos=4.00 --catalog "$@" -- "$probe" </dev/null >report 2>err
    test ! -s err
    printf '4.00\r\nA\r\n  NOTE.TXT\r\n' >listing
    cmp listing report
    if "$tool" snap >/dev/full 2>err; then exit 1; fi
    reject
    reject snap snap
    reject .
    reject ..
    reject /snap
    reject snap/A
    reject snap/../snap
    reject missing
    reject snap/B
    ln -s snap link
    reject link
    for name in lower A.B.C NUL.TXT COM0 LPT9.X 'A B' .HIDDEN ABCDEFGHI A. 'A:B' 'A\B' 'A*' 'É'; do
        : >"snap/Z/$name"
        reject snap
        rm "snap/Z/$name"
    done
    truncate -s 4294967296 snap/A/SUB/BIG
    reject snap
    truncate -s 4294967295 snap/A/SUB/BIG
    "$tool" snap >out
    cmp expected out
    mkfifo pipe
    reject pipe
    mkdir other
    : >other/F
    for target in ../other ../other/F ../pipe .. nowhere; do
        ln -s "$target" snap/L
        reject snap
        rm snap/L
    done
    ln other/F snap/H
    reject snap
    rm snap/H
    mv pipe snap/Z/PIPE
    reject snap

    mkdir depth
    path=depth
    for i in 1 2 3 4 5 6 7 8; do path=$path/ABCDEFG; done
    mkdir -p "$path"
    "$tool" depth >out
    mv "$path" "${path}H"
    reject depth

    mkdir many
    i=64
    while test "$i" -gt 0; do
        mkdir "many/D$i"
        i=$((i-1))
    done
    (ulimit -n 12; "$tool" many >out)
    test "$(wc -w <out)" -eq 64
    : >many/D9/LAST
    reject many
)
