#!/bin/sh
# Optional, project-local AmigaPorts binary distribution. Run from repo root.
set -eu
version=16.2-rc28
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64)
        platform=arm64-darwin
        digest=039065066f0ed646ae932e73e2efdee85d568e487a1f1198e4578e3b61b36348 ;;
    Linux-x86_64)
        platform=x86_64-linux
        digest=2aebb27d4f31ce25b6cbbc2dd82a1184b69898cfa18ea1bce807bd7e352003ea ;;
    *) echo 'Use a local m68k-amigaos-gcc with -mcrt=nix13 support.' >&2; exit 1 ;;
esac
mkdir -p build/tools
cd build/tools
dest=m68k-amigaos-gcc-16.2
if [ -e "$dest" ]; then
    echo "$dest already exists; refusing to overwrite it" >&2
    exit 1
fi
tmp=$(mktemp -d ./gcc.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
asset=m68k-amigaos-gcc-$version-$platform.tar.xz
curl -fLsS "https://github.com/AmigaPorts/m68k-amigaos-gcc/releases/download/v$version/$asset" -o "$tmp/gcc.tar.xz"
printf '%s  %s\n' "$digest" "$tmp/gcc.tar.xz" | shasum -a 256 -c -
tar -xf "$tmp/gcc.tar.xz" -C "$tmp"
"$tmp/$dest/bin/m68k-amigaos-gcc" --version
mv "$tmp/$dest" "$dest"
