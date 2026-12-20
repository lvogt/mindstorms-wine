# LEGO MINDSTORMS NXT-G on Linux

Run the original **LEGO MINDSTORMS NXT-G 2.x** programming software on Linux with wine, and use it
with a real NXT brick over **USB and Bluetooth**.

Project home, source and releases: <https://github.com/lvogt/mindstorms-wine>

## Why

NXT-G was only ever released for Windows and macOS, and it has been discontinued for years. Under
wine it does not even start: NXT-G loads LEGO's brick driver `fantom.dll` at startup, and that DLL
needs NI-VISA and the `fantom.sys` kernel driver. Neither can work under wine (the installer
already crashes at the driver step), so NXT-G stops with "DLL initialisation failed".

This project replaces that driver stack. With the replacement `fantom.dll`, NXT-G starts and the
whole application works under wine (editor, palettes, Robot Educator tutorials), and it can talk
to a real brick:

```
NXT-G (wine) ── fantom.dll (this project) ──TCP 127.0.0.1── nxtbridge (native Linux) ── USB / Bluetooth
```

- **`fantom-shim/`**: an open re-implementation of the Fantom driver API (all 62 `nFANTOM100_*`
  functions) as a drop-in `fantom.dll`, plus **`nxtbridge`**, a small native Linux program that
  talks to the brick over libusb or BlueZ. The DLL starts the bridge by itself.
- **`mods/robocenter/`**: optional. Adds the retail NXT 2.0 "Robo-Center" tutorials (Shooterbot,
  Color Sorter, Robogator, Alpha Rex) as an extra section to the Education software's
  Robot Educator.

With these, old NXT bricks and the original NXT-G programs (`.rbt`) stay usable on a Linux machine.

### What works

Tested with NXT-G 2.1 Education under wine 10 (Ubuntu, 32-bit prefix) and a real NXT 2.0 brick
(firmware 1.31):

- find and connect to the brick over USB and Bluetooth, read battery and firmware info, rename it
- download and run programs
- memory tab: list, upload, delete files
- data logging and live sensor values in a block's feedback box

Firmware updates are **not** done through NXT-G. Use `fwflash` from libnxt instead (see
[Firmware update](#firmware-update)). The retail NXT-G 2.0 and a 64-bit (WoW64) prefix under wine 11
have only been tested against the built-in simulated brick so far. Details and the full status are
in [`fantom-shim/README.md`](fantom-shim/README.md).

### What you need

This repository contains no LEGO software or content. You need your own copies of:

- the **NXT-G 2.1 Education** installer (`NXT_Installer_2.1.0_Global_WIN`)
- optionally, the **retail NXT 2.0 disc** (or an image of it) for the Robo-Center mod

## 1. Get fantom-shim

**Prebuilt:** download `mindstorms-wine-<version>-linux-x86_64.tar.gz` from the
[releases page](https://github.com/lvogt/mindstorms-wine/releases) and unpack it. It has the
same layout as this repository, with `fantom.dll` and `nxtbridge` ready in `fantom-shim/`, so run the
commands below from the unpacked folder. `nxtbridge` runs on x86_64 distributions with glibc 2.34 or
newer (Ubuntu 22.04, Debian 12, Fedora 35 and later) and needs `libusb-1.0` and `libdbus-1`, which
desktop systems normally have.

**From source:** on Debian/Ubuntu

```sh
sudo apt install gcc make pkg-config libusb-1.0-0-dev libdbus-1-dev gcc-mingw-w64-i686
cd fantom-shim
make          # build/fantom.dll, build/nxtbridge, build/libnxtfantom.so, build/test_fantom
make check    # optional: API test against a simulated brick
```

## 2. Install NXT-G 2.1 Education under wine

Use a separate prefix. NXT-G is a 32-bit program, but it does not need a 32-bit prefix: both a
32-bit prefix (`WINEARCH=win32`) and a 64-bit WoW64 prefix (`WINEARCH=win64`, wine's default) work.
Use whichever your wine supports: a pure WoW64 build such as WineHQ's wine 11 has no 32-bit prefixes,
and a distribution wine with only the 32-bit part installed (Debian/Ubuntu `wine32` without
`wine64`) has no 64-bit ones. `winemenubuilder.exe=d` keeps wine from adding menu entries and file
associations to your desktop.

```sh
sudo apt install wine      # Debian/Ubuntu; for a 32-bit prefix also wine32:i386 (dpkg --add-architecture i386)

export WINEPREFIX=$HOME/wine/nxt WINEDLLOVERRIDES=winemenubuilder.exe=d
wineboot -i      # if wine offers to download Wine Mono or Gecko: NXT-G needs neither, cancel is fine

# optional: replace the prefix's links to your home directories (Desktop, Documents, ...) with plain folders
for d in "$WINEPREFIX/drive_c/users/$USER"/*; do [ -L "$d" ] && rm "$d" && mkdir "$d"; done

cd /path/to/NXT_Installer_2.1.0_Global_WIN
wine setup.exe /q /AcceptLicenses yes /r:n
```

The installer copies the application and then **crashes** at the "LEGO MINDSTORMS NXT Driver" step
(a D-Bus assertion, see wine bug 53779). That is expected and harmless: the driver is exactly what
fantom-shim replaces. NXT-G will not start until fantom-shim is installed (step 3).

The program folder depends on the prefix type. The steps below refer to it as `$NXTG`:

```sh
NXTG="$WINEPREFIX/drive_c/Program Files (x86)/LEGO Software/LEGO MINDSTORMS Edu NXT"      # 64-bit prefix
[ -d "$NXTG" ] || NXTG="$WINEPREFIX/drive_c/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT"   # 32-bit prefix
```

On wine 10.0, also switch off wine's Bluetooth driver, see
[Known issues](#wine-100-winedeviceexe-at-100--cpu).

## 3. Install the shim and the bridge

From the repository folder (or the unpacked release archive):

```sh
# USB access to the brick for normal users (also covers the firmware boot loader)
sudo cp fantom-shim/udev/70-lego-nxt.rules /etc/udev/rules.d/
sudo udevadm control --reload

# copy fantom.dll, nxtbridge and a commented fantom-shim.conf into the prefix
fantom-shim/install.sh "$WINEPREFIX"
```

`install.sh` keeps an existing original `fantom.dll` as `fantom.dll.orig`. There is nothing else to
set up for the bridge: when NXT-G loads `fantom.dll`, the DLL starts `nxtbridge` from the same folder,
and the bridge quits two minutes after NXT-G closes. You can also start `nxtbridge` yourself before
NXT-G, for example with `-v` to see what it does, and the DLL will use the running bridge. Settings
such as the port, logging or a simulated brick (`--mock`) are in `fantom-shim.conf`, next to the DLL.

## 4. Start NXT-G and connect

With `WINEPREFIX` set as in step 2 (there are no menu entries, as winemenubuilder is off):

```sh
cd "$NXTG" && wine MINDSTORMSNXT.exe
```

In NXT-G, open a program first (File → New, or any `.rbt`). The controller then appears at the
bottom right of the program area. Its top-left button opens the NXT window: **Scan**, select the
brick, **Connect**. NXT-G only searches when you click Scan, so scan again after plugging in the brick.

## 5. Bluetooth

Pair the brick once with BlueZ; NXT-G then finds it like a USB brick. Pairing from NXT-G itself is
not supported.

The NXT only does legacy PIN pairing, and desktop wizards (e.g. KDE's) usually pick their own random
PIN, which fails with "Authentication Failed". Use `bluetoothctl`, where you type the PIN yourself.
On the brick, turn Bluetooth on and make it visible, then:

```
$ bluetoothctl
agent KeyboardOnly
default-agent
scan on                      # wait until the NXT appears, then: scan off
pair 00:16:53:XX:XX:XX       # "Enter PIN code:" -> 1234
                             # the brick beeps and shows 1234 -> confirm with the orange button
trust 00:16:53:XX:XX:XX
```

In NXT-G's NXT window, **Scan** now also lists every paired NXT, and **Connect** opens a Bluetooth
connection directly (no `rfcomm bind` needed). If NXT-G asks for a passkey, it doesn't matter what
you enter: the pairing in BlueZ is what counts. Bluetooth is noticeably slower than USB (about
30 ms per request), which shows in downloads and the memory tab.

## 6. Optional: Robo-Center tutorials

The Education Robot Educator and the retail 2.0 Robo-Center are the same small web app with
different content. The mod copies the 2.0 tutorials from your own disc (or disc image, or an
installed NXT 2.0) into the Education install and adds a "Robo-Center" button to the Robot
Educator. NXT 2.0 doesn't need to be installed.

```sh
sudo apt install python3 cabextract 7zip      # 7zip (older releases: p7zip-full) only for disc images

mods/robocenter/install-robocenter.sh "$NXTG" /path/to/mindstorms.iso   # or a mounted/copied disc
mods/robocenter/install-robocenter.sh --remove "$NXTG"                  # undo
```

The tutorials exist in German, English, French and Dutch; other languages get English.
More in [`mods/robocenter/README.md`](mods/robocenter/README.md).

## Firmware update

Firmware updates and recovering a brick that only clicks are done with `fwflash` from libnxt,
not with NXT-G. If you start a firmware update in NXT-G, it shows a hint and leaves the brick alone.
Close NXT-G first, then flash the firmware file that ships with NXT-G:

```sh
sudo apt install libnxt
fwflash "$NXTG/engine/Firmware/LEGO MINDSTORMS NXT Firmware V1.31.rfw"
```

Flashing erases all files on the brick.

## Known issues

### Wine 10.0: `winedevice.exe` at 100 % CPU

With wine 10.0, one `winedevice.exe` process (the one that hosts wine's USB, HID and Bluetooth
drivers) often keeps a CPU core fully busy for as long as the prefix runs (in about every second
start in our tests). The culprit is wine's new Bluetooth driver `winebth.sys`: when the Bluetooth adapter
starts or stops searching for devices, it trips a D-Bus assertion
(`dbus_pending_call_set_notify() ... "pending != NULL" failed`), and its event thread then loops
without pause.

It is fixed in wine 10.2 (merge request 7302), so wine 11 and later are fine; there is no wine 10.0.x
release with the fix. NXT-G doesn't need `winebth.sys`, because fantom-shim talks to BlueZ through
nxtbridge directly, so on wine 10.0 turn it off in the prefix
(with `WINEPREFIX` set as in step 2):

```sh
wine reg add 'HKCU\Software\Wine\DllOverrides' /v winebth.sys /t REG_SZ /d "" /f
wineserver -k
```

(or add `winebth.sys=d` to `WINEDLLOVERRIDES`).

## More

- [`fantom-shim/README.md`](fantom-shim/README.md): architecture, settings, logging, sandboxed wine
  (Bottles/Flatpak), the simulated brick, portability of the binaries
- [`NOTES.md`](NOTES.md): research notes on NXT-G's internals (LabVIEW 7.1, `.rbt` format, the retail
  2.0 disc, EV3 software)

## Releases

`.github/workflows/build.yml` builds and tests fantom-shim on Ubuntu 22.04 for every push or pull
request that changes the shipped files, and keeps the archive as a workflow artifact. Pushing a tag
`v*` (e.g. `git tag v1.0.0 && git push origin v1.0.0`) also publishes the archive, its SHA-256
and this README as a GitHub release.

## License

MIT, see [LICENSE](LICENSE).

LEGO and MINDSTORMS are trademarks of the LEGO Group. This project is not affiliated with,
sponsored or endorsed by the LEGO Group or National Instruments.
