# Robo-Center section for the Education Robot Educator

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
part of this repository: the script copies from your own installs.

## Usage
You need both programs installed, e.g. in two wine prefixes. The retail 2.0 disc's
`setup.exe` does not run under wine, but its two MSI packages install fine:
```sh
7z x -o/tmp/nxt20 mindstorms.img                     # or a mounted disc
cd /tmp/nxt20/Products/LEGO_Retail_Neutral/NXT_LEGO_MS && wine msiexec /i Mindstorms.msi /qn ADDLOCAL=ALL
cd ../../LEGO_Retail_German/LEGO_Ger && wine msiexec /i MindstormsGer.msi /qn ADDLOCAL=ALL   # your language
```
(`ADDLOCAL=ALL` is required, otherwise nothing is copied.) Then:
```sh
./install-robocenter.sh \
    "$EDU_PREFIX/drive_c/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT" \
    "$RETAIL_PREFIX/drive_c/Program Files/LEGO Software/LEGO MINDSTORMS NXT"
./install-robocenter.sh --remove "$EDU_PREFIX/drive_c/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT"
```
Running it again replaces the previous copy. `--remove` restores `main.html` exactly.
Needs `python3`; uses about 130 MB.

## Tested (NXT-G 2.1 Education, German, wine 10)
- Robo-Center button, the four categories, model pages, building and programming slide shows
- example programs open from the guide ("Shooterbot 1", "Color Sorter 2" with the color sensor)
- the way back: Robo-Center home → "« Robot Educator"

## Limits
- The 2.0 content exists in German, English, French and Dutch; other Education languages get English.
- The Robo-Center keeps its own look and navigation (it is the 2.0 app); it is not merged into
  the Education menu tabs.
