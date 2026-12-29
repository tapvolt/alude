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

# These are original guest programs. No guest-provided native filename.
printf ab >"$tmp/input"
printf '\033[CZ\r' | build/alude --display=screen "--document=$tmp/input" --save-stdout build/interactive_file.com EDIT.TXT >"$tmp/new"
printf aZb | cmp - "$tmp/new"
printf ab | cmp - "$tmp/input"
rc=0
printf '\033' | build/alude --display=screen "--document=$tmp/input" --save-stdout build/interactive_file.com EDIT.TXT >"$tmp/cancel" || rc=$?
test "$rc" -eq 2 && test ! -s "$tmp/cancel"
rc=0
build/alude "--document=$tmp/input" build/interactive_file.com >"$tmp/ro" || rc=$?
test "$rc" -eq 1 && test ! -s "$tmp/ro"
echo 'Document insert, save, cancel and read-only probes OK'
build/alude "--document=$tmp/input" build/document_check.com
printf '\033[DZ' >"$tmp/keys"
build/alude --display=screen build/keyboard_bytes.com <"$tmp/keys" >"$tmp/out"
test ! -s "$tmp/out"
build/alude "--document=$tmp/input" --save-stdout build/document_dup.com >"$tmp/replaced"
printf OK | cmp - "$tmp/replaced"
printf ab | cmp - "$tmp/input"
build/alude "--document=$tmp/input" --save-stdout build/document_stage.com >"$tmp/staged"
printf abc | cmp - "$tmp/staged"
printf ab | cmp - "$tmp/input"
rc=0
build/alude "--document=$tmp/input" build/document_stage.com >"$tmp/forbidden" || rc=$?
test "$rc" -eq 1 && test ! -s "$tmp/forbidden"
