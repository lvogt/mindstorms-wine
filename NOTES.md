# LEGO MINDSTORMS NXT-G 2.1 (Education) – Linux port analysis

## What the software is
- **`MINDSTORMSNXT.exe`** (9 MB, PE32, 2011): a LEGO-branded build of the **LabVIEW 7.1 core**
  (`//labview/branches/Mercury/Merlot`, ~900 NI source files: editor, diagram, panel, manager,
  compiler, OLE, VI server, plus a Gecko-embedding module). It exports 1606 LabVIEW manager functions.
- **`engine/`**: ~2,500 LabVIEW 7.1 VIs (standalone + inside 18 LLBs). They are the NXT-G application.
- **Gecko 1.7-era** embedded browser (xpcom, gklayout, …) and **Flash** (`plugins/NPSWF32.dll`, 155 `.swf`,
  137 MB) for Robot Educator. `lvrt.dll` + OSG/mesa for the 3D model viewer.
- **Brick communication**: VIs → `fantom.dll` (flat C API, 62 `nFANTOM100_*` cdecl functions) →
  NI-VISA (`visa32.dll`, `NiViUsb`, `NiViAsrl`) → `fantom.sys` kernel driver.

## VI inventory (tools/inventory.py, after tools/llb_extract.py)
| part | VIs | with block diagram | note |
|---|---|---|---|
| `EditorVIs/Editor.llb` (editor) | 767 .vi | 16 | diagrams stripped, x86 only (6.7 MB) |
| `gcompiler.llb` (NXT-G → RXE compiler) | 586 .vi | 5 | diagrams stripped, x86 only (3.4 MB) |
| loose EditorVIs / TargettingVIs / DynamicPalettes | 114 | 5 | mostly stripped |
| `vi.lib/LEGO/**` + `LEGO.llb` (blocks, block support) | ~890 | all | password-protected (LV7.1 BDPW) |
| NI vi.lib (Utility, picture, analysis, …) | ~450 | all | stock NI libraries, password-protected |

Compressed LLB entries (`CPRF`) are **zero-byte elision**: `u32be size`, `size` bits mask (LSB first,
1 = literal byte follows, 0 = 0x00), then literals (decoder at `0x504f30` in the exe).

## Wine status (wine 10.0, win32 prefix in `work/prefix`)
- `source work/env.sh` (sets `WINEDLLOVERRIDES=winemenubuilder.exe=d`; the prefix's Desktop/Documents/…
  symlinks into `$HOME` were replaced by plain dirs).
- `setup.exe /q /AcceptLicenses yes /r:n` installs the app, then crashes (D-Bus assertion) at the
  NXT driver (fantom/VISA) step – the same failure as wine bug 53779.
- With the real `fantom.dll`: "DLL initialisation failed" (NI-VISA not configured).
- With **`fantom-stub/fantom.dll`** (all calls report "no NXT") in `system32`: **NXT-G starts and the full UI
  works** (start page, Robot Educator via Gecko/Flash, palettes).

## Reproduce
```sh
python3 -I tools/llb_extract.py <file.llb> <outdir>      # unpack an LLB
python3 -I tools/inventory.py <dir>                      # diagram/password/x86 stats
python3 -I tools/fantom_arity.py <real fantom.dll>       # export arity -> work/fantom_arity.txt
# regenerate the stub: see the generator in this repo's history / fantom-stub/fantom_stub.c
i686-w64-mingw32-gcc -O2 -shared -o fantom-stub/fantom.dll fantom-stub/fantom_stub.c -Wl,--kill-at
```

## .rbt (NXT-G program) import – findings
- `.rbt` files are LabVIEW 7.1 VIs. Their diagram heap (`BDHP`) is **not compressed** but is a raw
  memory image of LV 7.1 heap objects (big-endian fields mixed with saved in-memory pointers,
  no plain-text strings). Decoding needs the per-class object layouts from `MINDSTORMSNXT.exe`.
- Test corpus: ~890 block VIs under `vi.lib/LEGO` carry the same heap format; NXT-G running in wine
  can produce arbitrary `.rbt` test files (differential analysis).
- The exe still contains VI Server diagram traversal (`panel/traverse.cpp`) and the LV 7.x scripting
  unlock token `SuperSecretPrivateSpecialStuff`; `gcompiler.llb` itself walks .rbt diagrams to emit RXE.
  → possible "oracle" exporter: let the original engine (in wine) dump .rbt diagrams to JSON.

## Open Roberta (checked 2026-12-19)
- `RobotNXT` plugin still in openroberta-lab `develop`, `nxt` in default `robot.whitelist`;
  Blockly → NXC → `nbc` → `.rxe`, simulator available. Recent plugin commits are version bumps only.
- openroberta-connector v1.7.0 (2024-04) does **not** list NXT → manual `.rxe` transfer needed.
- Cannot open `.rbt`.

## fantom.dll replacement (fantom-shim/) – status 2026-12-19
- Open re-implementation of all 62 `nFANTOM100_*` exports + native `nxtbridge` (libusb / rfcomm / mock).
- Verified in NXT-G 2.1 under wine against the mock brick: NXT window (search, connect, name,
  battery, free memory, firmware 1.31), program download (`.rxe` via linear write), memory tab
  (list + delete). Details and usage: `fantom-shim/README.md`.
- Behaviour copied from the original by disassembly; the decisive one for NXT-G:
  `isPaired()` must return true for `USB…` resources, otherwise the NXT window never finishes connecting.
- Open: test with real USB/Bluetooth bricks, SAM-BA firmware update.

## Retail NXT 2.0 (disc) and Robot Educator content – 2026-12-19
- Retail disc: LEGO MINDSTORMS NXT Software v2.0 (2.0.108). Its NI `setup.exe` fails under wine
  (silent mode exits with code 2; basic UI shows the real error when files are missing). The two MSIs
  install fine directly: `msiexec /i products/lego_retail_neutral/nxt_lego_ms/mindstorms.msi /qn ADDLOCAL=ALL`
  plus `products/lego_retail_german/lego_ger/mindstormsger.msi` (without `ADDLOCAL=ALL` nothing is copied).
- fantom-shim works unchanged with 2.0: it uses the same 60 `nFANTOM100_*` functions as Edu 2.1;
  connect, device info and program download verified against the mock brick.
- Tutorial panes in both versions are the same Gecko web app in `engine/EditorVIs/Academy Content`
  (`main.html` + `academy2.js` hard-code the section tabs; `activities/<section>/<model>/` are
  self-contained pages with steps, images and `.rbt` programs; `strings_<lang>.xml` per language).
  - Edu 2.1 "Robot Educator": sections common / complete / collecting (~400 MB).
  - Retail 2.0 "Robo-Center": vehicles / machines / animals / humanoids (Shooterbot, Color Sorter,
    Robogator, Alpha Rex; 132 MB, de/en/fr/nl). Its pages need helper functions that exist only in
    the 2.0 `academy2.js` (`setHeaderText`, `getTranslationForNode`).
  - Both versions ship the Color Sensor / Color Lamp blocks, so the 2.0 example programs should open in 2.1.

## EV3 Classroom 1.5.3 (EV3_Classroom_Windows_1.5.3_Global.msi) – 2026-12-19
Not related to NXT-G. A different, Scratch-based program for the EV3 brick only (LEGO codename
"Flipper", shared with SPIKE): the MSI installs one .NET 5 single-file `f_flipper_windows.exe`
(CefSharp/Chromium embedding a web app). The web app and its content are 660 GUID-named manifest
resources in the main assembly; `assets.map.json` maps them back to paths.
- Offline content (`assets/prepacked`): 4 EV3 core-set models (Gyro Boy, Color Sorter, …) and
  3 getting-started activities, as JSON step lists for the Scratch app, building instructions
  as one WebM video per model, PNGs. No NXT-G programs (.rbt) and no HTML pages.
- The unit plans (lessons) are downloaded at runtime from legocdn.com / education.lego.com.
- Not usable in the NXT-G Robot Educator: Gecko 1.7 cannot play WebM or run the Scratch app,
  the programs are EV3 Scratch blocks, and the models need EV3 parts.

## EV3 Lab Education 1.4.5 (LME-EV3_Full-setup_1.4.5_de-DE_WIN32.exe) – 2026-12-19
7z SFX with the NI installer layout known from NXT-G (setup.exe + Products/*/…msi), 657 MiB.
- Program: `MindstormsEV3.exe`, built on NI "X3" (the .NET/WPF framework that became LabVIEW NXG;
  blocks are `.vix`, the lobby uses Silverlight). Prerequisites: .NET 4.0, Silverlight, VC2008.
  Not LabVIEW 7.1 and not Gecko/Flash like NXT-G.
- NXT support: ships the NXT driver (fantom.dll 1.3.0f1, 76 exports = the 62 C functions + the
  C++ class interface + sdk_init/close) and NXT block variants. EV3 Lab's
  `NationalInstruments.X3.BrickServerService.Core.dll` references 38 `nFANTOM100_*` C functions,
  all exported by fantom-shim, so fantom-shim should serve EV3 Lab's NXT mode (statically checked only).
- Lessons ("Robot Educator" for EV3, design engineering/science packs): `Resources/ContentPacks/
  Education/<lang>/LEGO/packN/pack.xml` + `projects/*.ev3` (zip: `Activity.x3a` = NI GuidedHelp
  slide XML with rich text and media refs, `.ev3p` programs) + jpg/png/mp4/wmv in a 446 MB cab.
  Rendered by EV3 Lab's own engine; no HTML. The models are EV3 core-set models.
- Wine: known trouble per WineHQ bugs 39962/53779 (EV3 USB detection, NXT driver step fails in
  the installer, the latter harmless with fantom-shim); not tried here.
