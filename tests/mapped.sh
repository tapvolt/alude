#!/bin/sh
# Private roots, including a hostile sibling and a missing removable drive.
set -eu
d=$(mktemp -d build/mappings.XXXXXXXX)
trap 'rm -rf "$d"' EXIT
d=$(cd "$d" && pwd -P)
export HOME=$d
cfg=$HOME/.config/alude/ALUDE.cfg
mkdir -p "$HOME/.config/alude" "$d/vol/root" "$d/sibling"
volume=$d/vol/root
printf '[General]\nDOSVersion=4.00\n[Drives]\nA:=%s/media\nC:=%s\n' "$d" "$volume" >"$cfg"
list() {
    ./build/alude build/test-manifest.com </dev/null >"$d/out" 2>&1
}
reject() {
    status=0
    list || status=$?
    test "$status" = 10
    grep -q "$1" "$d/out"
}
printf hidden >"$d/sibling/SECRET"
ln -s "$d/sibling" "$volume/LEAK"
ln -s . "$volume/LOOP"
ln -s "$d/sibling/SECRET" "$volume/LINK"
ln "$d/sibling/SECRET" "$volume/HARD"
mkfifo "$volume/PIPE"
for name in .hidden reserved.long CON.txt COM1 longname1 two.dots.x; do
    : >"$volume/$name"
done
mkdir "$volume/EMPTY"
printf 1234 >"$volume/a.bin"
list
printf 'A.BIN,4\r\n' | cmp - "$d/out"
mv "$volume/a.bin" "$volume/z.bin"
list
printf 'Z.BIN,4\r\n' | cmp - "$d/out"
if test ! -f "$volume/Z.BIN"; then
    : >"$volume/Z.BIN"
    reject 'unsafe or unreadable'
    rm "$volume/Z.BIN"
fi
ln -s "$volume" "$d/alias"
printf '[Drives]\nC:=%s/alias\n' "$d" >"$cfg"
if list; then exit 1; fi
printf '[Drives]\nC:=%s\n' "$volume" >"$cfg"
i=1
while test "$i" -lt 255; do
    : >"$volume/T$i"
    i=$((i+1))
done
list
test "$(wc -l <"$d/out")" -eq 255
: >"$volume/OVER"
reject 'limit exceeded'
echo 'Mapped metadata checks passed'
