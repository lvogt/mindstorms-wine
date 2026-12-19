# fantom-shim – LEGO NXT driver replacement for NXT-G on Linux

NXT-G 2.x talks to the brick only through LEGO's `fantom.dll` (→ NI-VISA → `fantom.sys`
kernel driver), which cannot work under wine. This is an open re-implementation of the
Fantom C API (`nFANTOM100_*`, all 62 exports) plus a small native helper that owns the hardware:

```
NXT-G (wine) ── fantom.dll (this, mingw) ──TCP 127.0.0.1:47910── nxtbridge (native) ── libusb / rfcomm / mock
```

The same API layer also builds as a native `libnxtfantom.so` (for tests and a future native IDE).

## Status
| Feature | State |
|---|---|
| Brick discovery, connect, firmware/device info, rename | done, tested with NXT-G against the mock |
| Direct commands (battery, tones, run/stop program, …) | done, tested with NXT-G against the mock |
| Program download (`.rxe`), memory tab (list/delete files) | done, tested with NXT-G against the mock |
| Modules / IOMap, data/append files, polling buffers | implemented, tested natively (`make check`) |
| USB (libusb, `0694:0002`) | implemented, **not yet tested with a real brick** |
| Bluetooth (bound `/dev/rfcommN`) | implemented, **not yet tested with a real brick** |
| Firmware update (SAM-BA) | not yet – returns `kStatusFeatureNotImplemented` |

Behaviour that NXT-G relies on was copied from fantom.dll 1.2 by disassembly (status codes,
"error in → call is skipped", direct-command framing, `isPaired("USB…") == true`, iterator end codes).

## Build
Needs `gcc`, `libusb-1.0-0-dev`, `pkg-config`, `mingw-w64` (i686).
```sh
make            # build/nxtbridge, build/fantom.dll, build/libnxtfantom.so, build/test_fantom
make check      # API test against a private mock bridge
```

## Install NXT-G 2.1 under wine
Tested with wine 10 (Ubuntu), 32-bit prefix:
```sh
export WINEPREFIX=$PWD/nxt-prefix WINEARCH=win32 WINEDLLOVERRIDES=winemenubuilder.exe=d
wineboot -i
# optional: replace the prefix's Desktop/Documents/... symlinks to $HOME with plain dirs
cd NXT_Installer_2.1.0_Global_WIN && wine setup.exe /q /AcceptLicenses yes /r:n
```
The NI installer finishes the application (632 MB) and then crashes at the
"LEGO MINDSTORMS NXT Driver" step with a D-Bus assertion (exit code 67, cf. wine bug 53779).
That is harmless: the driver (fantom.sys + NI-VISA) is exactly what this project replaces, and
nothing else is missing (wine's builtin msvcr71/msvcp71 cover the 3D plugin).

## Use with NXT-G
```sh
sudo cp udev/70-lego-nxt.rules /etc/udev/rules.d/ && sudo udevadm control --reload   # USB access
./install.sh /path/to/wineprefix        # copies fantom.dll + nxtbridge into the prefix's system32
wine "C:/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT/MINDSTORMSNXT.exe"
```
`fantom.dll` starts `nxtbridge` by itself (from its own directory) when nothing listens on
127.0.0.1:47910, and the bridge exits 120 s after its last client is gone. A bridge you start
by hand is used as is.
- `FANTOM_SHIM_BRIDGE=/path/to/nxtbridge` uses another binary, `FANTOM_SHIM_BRIDGE=off` disables autostart.
- `FANTOM_SHIM_BRIDGE_ARGS="--mock -v"` passes options to the auto-started bridge; its log goes to
  wine's stderr.
- Bluetooth: pair the brick with BlueZ, `sudo rfcomm bind 0 <NXT-MAC> 1`, then
  `FANTOM_SHIM_BRIDGE_ARGS="--bt /dev/rfcomm0"` (or run `build/nxtbridge --bt /dev/rfcomm0` yourself).
- No brick at hand: `--mock` adds a simulated NXT ("MockNXT", firmware 1.31, 128 KB in-memory flash).
- Debugging: `-vv` logs every packet; `FANTOM_SHIM_LOG=stderr` (or a Windows path such as
  `Z:\tmp\fantom.log`) traces every API call inside wine. `NXTBRIDGE_PORT` changes the port on both sides.

## Portability of nxtbridge
One x86_64 build runs on any distribution with glibc >= 2.34 (Ubuntu 22.04+, Debian 12+,
Fedora 35+, RHEL 9+, Arch); it needs `libusb-1.0.so.0` and `libudev.so.1`, which every desktop
distribution ships. `fantom.dll` is a plain Win32 DLL and does not depend on the distribution.

## Layout
- `src/fantom.c` – Fantom C API (shared by the DLL and the native library)
- `src/bridge_client.c` – transport to nxtbridge (Winsock / POSIX)
- `src/nxtbridge.c` – native daemon: USB, Bluetooth, mock; 127.0.0.1 only
- `src/mock_nxt.c` – simulated brick
- `src/nxt_proto.h` – NXT opcodes, Fantom status codes, bridge protocol
- `test/test_fantom.c` – end-to-end API test
