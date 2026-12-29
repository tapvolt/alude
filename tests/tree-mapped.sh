#!/bin/sh
# Optional local MS-DOS 4.00 compatibility check. No binary in the test suite.
set -eu
test "$#" -eq 1 || { echo 'Usage: sh tests/tree-mapped.sh /path/to/TREE.COM' >&2; exit 2; }
d=$(mktemp -d build/tree.XXXXXXXX)
trap 'rm -rf "$d"' EXIT
d=$(cd "$d" && pwd -P)
export HOME=$d
mkdir -p "$d/.config/alude" "$d/c/DOS/GAMES/ACTION" "$d/c/DOS/GAMES/PUZZLE" \
    "$d/c/DOS/UTILS/EDITORS" "$d/c/SIBLING" "$d/d/GAMES/OTHER" "$d/a/TOOLS"
: >"$d/c/DOS/README.TXT"
: >"$d/c/DOS/UTILS/EDIT.TXT"
: >"$d/c/PRIVATE"
cli=$PWD/build/alude
cp "$1" "$d/TREE.COM"
(
    cd "$d"
    exec </dev/null
    cfg=.config/alude/ALUDE.cfg
    settings() {
        printf '[General]\nDOSVersion=4.00\nDefaultDrive=%s:\n[Drives]\nA:=%s/a\nC:=%s/c/DOS\nD:=%s/d\n' "$1" "$d" "$d" "$d" >"$cfg"
    }
    expect() { LC_ALL=C grep -aFq "$1" "$2"; }
    reject() { if expect "$1" "$2"; then echo "Unexpected $1 in $2"; exit 1; fi; }
    settings C
    "$cli" TREE.COM >plain
    "$cli" TREE.COM /A >ascii
    "$cli" TREE.COM /A /F >files
    "$cli" TREE.COM 'C:\UTILS' /F >utils
    "$cli" TREE.COM 'D:\GAMES' >games
    "$cli" TREE.COM A: >floppy
    for report in plain ascii files; do
        for item in GAMES UTILS ACTION PUZZLE EDITORS; do expect "$item" "$report"; done
        for item in SIBLING PRIVATE OTHER TOOLS; do reject "$item" "$report"; done
    done
    expect '+---GAMES' ascii
    reject README.TXT plain
    reject README.TXT ascii
    expect README.TXT files
    expect EDIT.TXT utils
    reject ACTION utils
    expect OTHER games
    reject PUZZLE games
    expect TOOLS floppy
    mv a removed
    code=0
    "$cli" TREE.COM A: >absent || code=$?
    test "$code" = 1 && test ! -s absent || exit 1
    "$cli" TREE.COM >again
    cmp plain again
    mv removed a
    "$cli" TREE.COM A: >back
    cmp floppy back
    settings D
    "$cli" TREE.COM >default
    expect OTHER default
    mv d/GAMES/OTHER d/GAMES/NEW
    "$cli" TREE.COM >fresh
    expect NEW fresh
    reject OTHER fresh
    "$cli" --catalog D:0:LOGS D:1:SUB -- TREE.COM /A >synthetic
    expect LOGS synthetic
    expect SUB synthetic
    reject NEW synthetic
)
echo 'Mapped TREE checks passed'
