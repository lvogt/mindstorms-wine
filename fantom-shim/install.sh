#!/bin/sh
# Install the fantom.dll replacement into a wine prefix (32-bit or WoW64).
# usage: ./install.sh WINEPREFIX
set -eu
prefix=${1:?usage: $0 WINEPREFIX}
here=$(cd "$(dirname "$0")" && pwd)
dll="$here/build/fantom.dll"
[ -f "$dll" ] || { echo "build first: make" >&2; exit 1; }

# 32-bit DLLs live in syswow64 on a 64-bit prefix, in system32 on a 32-bit one
if [ -d "$prefix/drive_c/windows/syswow64" ]; then dir="$prefix/drive_c/windows/syswow64"
else dir="$prefix/drive_c/windows/system32"; fi
[ -d "$dir" ] || { echo "not a wine prefix: $prefix" >&2; exit 1; }

target="$dir/fantom.dll"
if [ -f "$target" ] && ! grep -q nxtbridge "$target" 2>/dev/null; then
    cp -n "$target" "$target.orig"
    echo "kept original as $target.orig"
fi
rm -f "$target"
cp "$dll" "$target"
echo "installed $target"
