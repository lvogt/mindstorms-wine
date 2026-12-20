# Robo-Center section for the Education Robot Educator

Part of [mindstorms-wine](https://github.com/lvogt/mindstorms-wine).

Adds the tutorials of the retail **LEGO MINDSTORMS NXT 2.0** software ("Robo-Center":
Shooterbot, Color Sorter, Robogator, Alpha Rex, with building and programming guides and
their example programs) as one more button to the **Education NXT-G 2.1** "Robot Educator".

Both versions show their tutorials with the same small web app
(`engine/EditorVIs/Academy Content`), so the script copies the 2.0 app into the Education
install as a subfolder and links the two:

- `Academy Content/robocenter/` – copy of the 2.0 app; its `globalvars.js` (the only
  absolute path) and `lang.js` are rewritten for the new place
- `Academy Content/main.html` – one more button "Robo-Center" below "Data Logging"
- `robocenter/main.html` – a "« Robot Educator" link back

The changed spots are marked with `robocenter-mod` comments. Nothing of LEGO's content is
part of this repository: the script copies from your own disc or install.

## Usage
NXT 2.0 does **not** need to be installed: the script reads the tutorials straight from the
retail NXT 2.0 disc (as an image, a mounted disc or a copy of it). An installed NXT 2.0 works too.
```sh
EDU="$WINEPREFIX/drive_c/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT"
./install-robocenter.sh "$EDU" mindstorms.img        # disc image (.iso/.img)
./install-robocenter.sh "$EDU" /media/cdrom          # or the disc / a copy of it
./install-robocenter.sh "$EDU" "$OTHER_PREFIX/drive_c/Program Files/LEGO Software/LEGO MINDSTORMS NXT"
./install-robocenter.sh --remove "$EDU"
```
Running it again replaces the previous copy. `--remove` restores `main.html` exactly.
Needs `python3`, plus `cabextract` for a disc and `7z` for an image; uses about 130 MB.

From a disc, `msi_files.py` (no dependencies besides 7z and cabextract) reads the tables of the
disc's main package `Products/LEGO_Retail_Neutral/NXT_LEGO_MS/Mindstorms.msi` and unpacks the
3133 tutorial files from its `mib.cab` – byte-identical to what the NXT 2.0 installer puts on disk.

To install NXT 2.0 itself under wine (not needed for this mod): its `setup.exe` does not run,
but `wine msiexec /i Mindstorms.msi /qn ADDLOCAL=ALL` plus the language package
(e.g. `Products/LEGO_Retail_German/LEGO_Ger/MindstormsGer.msi`) does.

## Tested (NXT-G 2.1 Education, German, wine 10)
- sources: disc image, a disc copy, installed NXT 2.0 – all three give identical files
- Robo-Center button, the four categories, model pages, building and programming slide shows
- example programs open from the guide ("Shooterbot 1", "Color Sorter 2" with the color sensor)
- the way back: Robo-Center home → "« Robot Educator"

## Limits
- The 2.0 content exists in German, English, French and Dutch; other Education languages get English.
- The Robo-Center keeps its own look and navigation (it is the 2.0 app); it is not merged into
  the Education menu tabs.
