#!/bin/sh
# Pack the release archive: prebuilt fantom.dll and nxtbridge with the install scripts and docs,
# laid out like the repository so the README's commands work in the unpacked folder.
# usage: .github/package.sh NAME VERSION [OUTDIR]     (after: make -C fantom-shim)
set -eu
name=${1:?usage: $0 NAME VERSION [OUTDIR]}
version=${2:?usage: $0 NAME VERSION [OUTDIR]}
out=${3:-dist}
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/fantom-shim/build"
for f in fantom.dll nxtbridge; do
    [ -f "$build/$f" ] || { echo "missing $build/$f: run make -C fantom-shim first" >&2; exit 1; }
done

base="$name-$version"
archive="$base-linux-x86_64.tar.gz"
mkdir -p "$out"; out=$(cd "$out" && pwd)
stage=$(mktemp -d); trap 'rm -rf "$stage"' EXIT
d="$stage/$base"
mkdir -p "$d/fantom-shim/udev" "$d/mods/robocenter"

cp "$root/README.md" "$root/LICENSE" "$d/"
cp "$root/fantom-shim/README.md" "$root/fantom-shim/install.sh" "$d/fantom-shim/"
cp "$root/fantom-shim/udev/70-lego-nxt.rules" "$d/fantom-shim/udev/"
cp "$root/mods/robocenter/README.md" "$root/mods/robocenter/install-robocenter.sh" \
   "$root/mods/robocenter/msi_files.py" "$d/mods/robocenter/"
strip -o "$d/fantom-shim/nxtbridge" "$build/nxtbridge"
i686-w64-mingw32-strip -o "$d/fantom-shim/fantom.dll" "$build/fantom.dll"
chmod 644 "$d"/*.md "$d/LICENSE" "$d"/fantom-shim/*.md "$d"/fantom-shim/udev/* "$d"/mods/robocenter/*.md \
          "$d/mods/robocenter/msi_files.py" "$d/fantom-shim/fantom.dll"
chmod 755 "$d/fantom-shim/install.sh" "$d/fantom-shim/nxtbridge" "$d/mods/robocenter/install-robocenter.sh"

tar -C "$stage" --owner=0 --group=0 --numeric-owner -czf "$out/$archive" "$base"
(cd "$out" && sha256sum "$archive" > "$archive.sha256")
cp "$root/README.md" "$out/README.md"      # readable on the release page without unpacking
echo "$out/$archive"
