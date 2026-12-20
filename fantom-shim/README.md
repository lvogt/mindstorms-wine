# fantom-shim – LEGO NXT driver replacement for NXT-G on Linux

Part of [mindstorms-wine](https://github.com/lvogt/mindstorms-wine).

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
| Brick discovery, connect, firmware/device info, rename | done, tested with NXT-G against the mock; rename also with a real NXT 2.0 over USB |
| Direct commands (battery, tones, run/stop program, …) | done, tested with NXT-G against the mock |
| Program download (`.rxe`), memory tab (list/delete files) | done, tested with NXT-G against the mock; with a real NXT 2.0: program download + run (Robogator 4), memory tab list, upload, delete, download (byte-identical round trip) |
| Modules / IOMap, data/append files, polling buffers | tested natively (`make check`); NXT-G data logging (ultrasonic sensor, 10 s) and the live value in a sensor block's feedback box with a real NXT 2.0 over Bluetooth |
| USB (libusb, `0694:0002`) | tested with a real NXT 2.0 brick (firmware 1.31): discovery via fantom.dll autostart, device info, battery |
| Bluetooth (paired bricks via BlueZ, RFCOMM sockets) | tested with a real NXT 2.0: search, connect, memory tab (delete) and program download in NXT-G, about 30 ms per request (USB: a few ms). Pair with `bluetoothctl` (PIN 1234), see below |
| Firmware update (SAM-BA) | not supported: NXT-G shows a hint to use `fwflash` (libnxt), the brick is left untouched – see below |

Behaviour that NXT-G relies on was copied from fantom.dll 1.2 by disassembly (status codes,
"error in → call is skipped", direct-command framing, `isPaired("USB…") == true`, iterator end codes).

## Build
Needs `gcc`, `libusb-1.0-0-dev`, `libdbus-1-dev`, `pkg-config`, `mingw-w64` (i686).
```sh
make            # build/nxtbridge, build/fantom.dll, build/libnxtfantom.so, build/test_fantom
make check      # API test against a private mock bridge
```

## Install NXT-G 2.1 under wine
Tested with wine 10 (Ubuntu), 32-bit prefix, as below. A 64-bit WoW64 prefix works as well (tested
with WineHQ wine 11 against the mock: start, search, connect, program download); there `install.sh`
puts the files into `syswow64` and NXT-G is installed under `Program Files (x86)`.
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

### winedevice.exe at 100 % CPU (wine 10)
Wine 10's Bluetooth driver `winebth.sys` sometimes ends in a busy loop: when the host adapter's
"Discovering" state changes, it trips a libdbus assertion
(`dbus_pending_call_set_notify() ... "pending != NULL" failed`) and its event thread spins,
keeping one core busy as long as the prefix runs (seen in about every second start here).
NXT-G does not need it – fantom-shim's Bluetooth goes through nxtbridge and BlueZ directly –
so disable it in the prefix:
```sh
wine reg add 'HKCU\Software\Wine\DllOverrides' /v winebth.sys /t REG_SZ /d "" /f
```
(or add `winebth.sys=d` to `WINEDLLOVERRIDES`). Takes effect after `wineserver -k`.
Fixed upstream in wine 10.2 (MR 7302, "winebth.sys: Don't call dbus_pending_call_set_notify
with a NULL pending call": wine 10.0 had the condition inverted, `if (!call)`), so wine 11.0
stable and later are not affected; there is no 10.0.x release with the fix.

## Use with NXT-G
```sh
sudo cp udev/70-lego-nxt.rules /etc/udev/rules.d/ && sudo udevadm control --reload   # USB access
./install.sh /path/to/wineprefix        # copies fantom.dll + nxtbridge into the prefix's system32
wine "C:/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT/MINDSTORMSNXT.exe"
```
`fantom.dll` starts `nxtbridge` by itself (from its own directory) when nothing listens on
127.0.0.1:47910, and the bridge exits 120 s after its last client is gone. A bridge you start
by hand is used as is.

Connecting in NXT-G: open a program first (File → New or any `.rbt`) – only then the
controller appears at the bottom right of the program area. Its top-left button opens the NXT
window; there "Communication" → "Scan" → select the brick → "Connect". NXT-G searches only when
asked: if the brick was plugged in after NXT-G started, click "Scan" again.

### Settings: `fantom-shim.conf`
`install.sh` puts a commented `fantom-shim.conf` next to `fantom.dll` (an existing one is kept).
Environment variables override it; `FANTOM_SHIM_CONF` points to another file.

| key | environment | meaning |
|---|---|---|
| `bridge` | `FANTOM_SHIM_BRIDGE` | nxtbridge binary (Windows or Unix path), or `off` for no autostart |
| `bridge_args` | `FANTOM_SHIM_BRIDGE_ARGS` | extra options for the auto-started bridge, e.g. `--mock -v` |
| `port` | `NXTBRIDGE_PORT` | bridge port on 127.0.0.1 (default 47910) |
| `log` | `FANTOM_SHIM_LOG` | trace every API call: `stderr` or a file (`Z:\tmp\fantom.log`) |

### Bluetooth
Pair the brick once with BlueZ. The NXT only does legacy PIN pairing, and desktop wizards
(e.g. KDE's) tend to use their own random PIN, which fails with "Authentication Failed". With
`bluetoothctl` you type the PIN yourself (brick: Bluetooth on and visible):
```
agent KeyboardOnly
default-agent
scan on                      # until the brick appears, then: scan off
pair 00:16:53:XX:XX:XX       # "Enter PIN code:" -> 1234
                             # brick beeps and shows passkey 1234 -> confirm with the orange button
trust 00:16:53:XX:XX:XX
```
NXT-G's "Search" then lists every paired NXT (found by LEGO's address prefix 00:16:53 or the
"toy/robot" device class) and connects over an RFCOMM socket; no `rfcomm bind` needed. A passkey
NXT-G asks for is not used – the pairing in BlueZ counts. Expect about 30 ms per request (the
brick's Bluetooth module switching direction), so NXT-G feels slower than over USB. `--no-bt` turns this off; `--bt /dev/rfcommN` still works for bound ttys.

### Firmware update / recovery
Not done by fantom-shim. When NXT-G starts a firmware update, the shim refuses to reboot the
brick into its boot loader (where it would be left clicking without a flasher) and shows a message
pointing to `fwflash` from libnxt (Debian/Ubuntu package `libnxt`), which handles this well,
including a brick that only clicks. NXT-G then reports "NXT-Gerät ist nicht mehr angebunden" and
the firmware dialog can be closed. (NXT-G ignores errors from the reboot call and would wait
for a brick in boot-loader mode forever, so the shim reports one placeholder device that cannot
be opened.)
```sh
fwflash ".../LEGO MINDSTORMS Edu NXT/engine/Firmware/LEGO MINDSTORMS NXT Firmware V1.31.rfw"
```
Close NXT-G first. A clicking brick is already in the boot loader (USB `03eb:6124`, covered by the
udev rule); otherwise `fwflash` resets it, or hold the reset button in the pin hole under the USB
port for 5 seconds. Flashing erases all files on the brick.

### Other options
- No brick at hand: `bridge_args = --mock` adds a simulated NXT ("MockNXT", firmware 1.31,
  128 KB in-memory flash).
- Debugging: `-vv` logs every packet (to wine's stderr when auto-started).

### Sandboxed prefixes (Bottles, other Flatpak/Snap wine)
An auto-started bridge runs *inside* the sandbox, as a child of wine. There it uses the
sandbox runtime's libraries and only the sandbox's permissions: USB needs device access
(Bottles has `--device=all`), and Bluetooth is blocked unless the sandbox may talk to BlueZ
and open Bluetooth sockets (for Bottles:
`flatpak override --user --allow=bluetooth --system-talk-name=org.bluez com.usebottles.bottles`).

Better: start `nxtbridge` on the host, outside the sandbox, before NXT-G; it then uses your
system's libusb, udev and BlueZ directly. The sandbox only needs network access to reach it on
127.0.0.1 (Bottles shares the host network). The DLL uses a running bridge as is; set
`bridge = off` in `fantom-shim.conf` so it never tries to start one inside the sandbox.

## Portability of nxtbridge
One x86_64 build runs on any distribution with glibc >= 2.34 (Ubuntu 22.04+, Debian 12+,
Fedora 35+, RHEL 9+, Arch); it needs `libusb-1.0.so.0`, `libudev.so.1` and `libdbus-1.so.3`, which every desktop
distribution ships. `fantom.dll` is a plain Win32 DLL and does not depend on the distribution.

## Layout
- `src/fantom.c` – Fantom C API (shared by the DLL and the native library)
- `src/bridge_client.c` – transport to nxtbridge (Winsock / POSIX)
- `src/nxtbridge.c` – native daemon: USB, Bluetooth, mock; 127.0.0.1 only
- `src/bluez.c` – paired-NXT discovery via BlueZ (D-Bus), RFCOMM sockets
- `src/settings.c` – environment / `fantom-shim.conf` settings
- `src/mock_nxt.c` – simulated brick
- `src/nxt_proto.h` – NXT opcodes, Fantom status codes, bridge protocol
- `test/test_fantom.c` – end-to-end API test
