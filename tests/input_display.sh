#!/bin/sh
set -eu
tmp=$(mktemp -d build/keys.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
export HOME=$PWD/$tmp
mkdir -p "$HOME/.config/alude"
cfg="$HOME/.config/alude/ALUDE.cfg"
printf 'Display=Screen\n' >"$cfg"
printf 'a\033[A\033' | build/alude build/keyboard_check.com >"$tmp/out"
test ! -s "$tmp/out"
printf 'k\033[C\033' | build/alude build/interactive_screen.com >"$tmp/out"
test ! -s "$tmp/out"
build/alude --display=cli build/video_hello.com >"$tmp/out"
printf 'Hi\r\n' | cmp - "$tmp/out"
build/alude --display=screen build/video_hello.com >"$tmp/out"
test ! -s "$tmp/out"
build/alude --display=auto build/video_hello.com >"$tmp/out"
printf 'Hi\r\n' | cmp - "$tmp/out"
printf 'Display=CLI\n' >"$cfg"
build/alude build/video_memory.com
for setting in 'Display=Window' 'Display=Invalid' 'Display=Screen\nDisplay=Auto'; do
    printf '%b\n' "$setting" >"$cfg"
    rc=0
    build/alude build/HELLO.COM >"$tmp/out" 2>"$tmp/err" || rc=$?
    test "$rc" = 10 && test ! -s "$tmp/out" && grep -q ALUDE "$tmp/err"
done
rm "$cfg"
rc=0
build/alude --display=window build/HELLO.COM >"$tmp/out" 2>"$tmp/err" || rc=$?
test "$rc" = 10 && test ! -s "$tmp/out" && grep -q 'invalid display' "$tmp/err"
echo 'Display selection and keyboard probes OK'
