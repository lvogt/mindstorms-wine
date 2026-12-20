#!/bin/sh
# Install the fantom.dll replacement into a wine prefix (32-bit or WoW64).
# usage: ./install.sh WINEPREFIX
set -eu
prefix=${1:?usage: $0 WINEPREFIX}
here=$(cd "$(dirname "$0")" && pwd)
# a source checkout has the files in build/ (after make), a release archive next to this script
if [ -f "$here/build/fantom.dll" ]; then bin="$here/build"; else bin="$here"; fi
dll="$bin/fantom.dll"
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

# fantom.dll starts "nxtbridge" from its own directory when no bridge is running
bridge="$bin/nxtbridge"
if [ -x "$bridge" ]; then
    rm -f "$dir/nxtbridge"
    cp "$bridge" "$dir/nxtbridge"
    echo "installed $dir/nxtbridge (started automatically by fantom.dll)"
fi

conf="$dir/fantom-shim.conf"
if [ ! -f "$conf" ]; then
    cat > "$conf" <<'CONF'
# fantom-shim settings, read by fantom.dll when NXT-G starts.
# Environment variables override them: FANTOM_SHIM_BRIDGE, FANTOM_SHIM_BRIDGE_ARGS,
# NXTBRIDGE_PORT, FANTOM_SHIM_LOG.

# nxtbridge binary started when no bridge is running: a Windows or Unix path, or "off".
# Default: nxtbridge next to this file.
#bridge = /usr/local/bin/nxtbridge

# Extra options for the auto-started bridge (see nxtbridge --help), e.g.
#   --mock            add a simulated NXT
#   --no-bt           don't list paired Bluetooth NXTs from BlueZ
#   --bt /dev/rfcomm0 use a bound rfcomm tty (normally not needed)
#   -v / -vv          log requests / packets to wine's stderr
#bridge_args = -v

# TCP port of the bridge on 127.0.0.1
#port = 47910

# Trace every Fantom API call: "stderr" or a file (Windows path, e.g. Z:\tmp\fantom.log)
#log = stderr
CONF
    echo "created $conf"
else
    echo "kept existing $conf"
fi
