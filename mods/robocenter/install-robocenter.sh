#!/bin/sh
# Add the retail NXT 2.0 "Robo-Center" tutorials as an extra section to the
# Education NXT-G 2.1 "Robot Educator".
#
#   install-robocenter.sh EDU_DIR SOURCE      install (or update)
#   install-robocenter.sh --remove EDU_DIR    undo
#
# EDU_DIR is the installed Education program folder (the one containing MINDSTORMSNXT.exe),
# e.g. .../drive_c/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT.
# SOURCE is one of: the NXT 2.0 disc image (.iso/.img), the disc (mounted or copied), or an
# installed NXT 2.0 program folder (.../LEGO MINDSTORMS NXT). From a disc NXT 2.0 is not
# installed; its tutorials are unpacked directly (needs 7z for an image, and cabextract).
# Nothing is downloaded and no LEGO content leaves your machine: the 2.0 tutorial app is
# copied from your own disc or install into
#   EDU_DIR/engine/EditorVIs/Academy Content/robocenter/
# and the Robot Educator start page gets one more button that opens it (marked with
# "robocenter-mod" comments so it can be replaced or removed again).
set -eu

usage() { sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2; }

CONTENT="engine/EditorVIs/Academy Content"
remove=0
[ "${1:-}" = "--remove" ] && { remove=1; shift; }
[ $# -eq $((2 - remove)) ] || usage

edu="$1/$CONTENT"
[ -f "$edu/main.html" ] && grep -q 'Data_Logging-edit' "$edu/main.html" ||
    { echo "not an Education NXT-G 2.1 install: $1" >&2; exit 1; }
dest="$edu/robocenter"

# Edit the Robot Educator start page: drop an old mod block, optionally add a new one.
# Arguments: main.html, and (for install) the button label.
patch_edu_main() {
    python3 -I - "$@" <<'EOF'
import re, sys
path = sys.argv[1]
label = sys.argv[2] if len(sys.argv) > 2 else None
s = open(path, 'rb').read().decode('utf-8')
s = re.sub(r'\s*<!-- robocenter-mod begin -->.*?<!-- robocenter-mod end -->', '', s, flags=re.S)
if label:
    nl = '\r\n' if '\r\n' in s else '\n'
    style = ('<!-- robocenter-mod begin -->' + nl +
             '\t<style type="text/css">' + nl +
             '\t.button-main span.btn_RoboCenter { background-image: url(robocenter/activities/vehicles/btn_up.png); }' + nl +
             '\t</style>' + nl +
             '\t<!-- robocenter-mod end -->' + nl)
    button = (nl + '\t\t\t\t<!-- robocenter-mod begin -->' + nl +
              '\t\t\t\t<div id="RoboCenter-edit" class="button-main">' + nl +
              '\t\t\t\t<a href="robocenter/index.html" target="_top" title="LEGO MINDSTORMS NXT 2.0"><span class="btn_RoboCenter">' + nl +
              '\t\t\t\t<h2>' + label + '</h2>' + nl +
              '\t\t\t\t</span></a></div>' + nl +
              '\t\t\t\t<!-- robocenter-mod end -->')
    # style: end of <head>; button: after the Data Logging list, before the filter box
    if '</head>' not in s: sys.exit('main.html: no </head>')
    s = s.replace('</head>', style + '</head>', 1)
    m = re.search(r'(<ul class="content-list-box" id="Data_Logging".*?</ul>)', s, flags=re.S)
    if not m: sys.exit('main.html: Data Logging list not found')
    s = s[:m.end()] + button + s[m.end():]
open(path, 'wb').write(s.encode('utf-8'))
EOF
}

if [ $remove -eq 1 ]; then
    patch_edu_main "$edu/main.html"
    rm -rf "$dest"
    echo "removed the Robo-Center section from $1"
    exit 0
fi

here=$(cd "$(dirname "$0")" && pwd)
src=$2
tmp=
cleanup() { rc=$?; if [ -n "$tmp" ]; then rm -rf "$tmp"; fi; exit $rc; }
trap cleanup EXIT

# unpack the tutorials from the disc's main package (Products/LEGO_Retail_Neutral/.../Mindstorms.msi)
from_disc() {    # $1 = folder with the disc's files
    command -v cabextract >/dev/null || { echo "cabextract is needed to unpack the disc's package" >&2; exit 1; }
    msi=$(find "$1" -ipath '*products/lego_retail_neutral/*' -iname 'mindstorms.msi' | head -n 1)
    [ -n "$msi" ] || { echo "no NXT 2.0 package (Products/LEGO_Retail_Neutral/.../Mindstorms.msi) in $src" >&2; exit 1; }
    python3 -I "$here/msi_files.py" extract "$msi" "$tmp/msi" "$CONTENT/"
    ret=$(find "$tmp/msi" -type d -path "*/$CONTENT" | head -n 1)
}

if [ -f "$src/$CONTENT/main.html" ]; then
    ret="$src/$CONTENT"                                       # installed NXT 2.0
elif [ -d "$src" ]; then
    tmp=$(mktemp -d); from_disc "$src"                         # disc folder
elif [ -f "$src" ]; then
    command -v 7z >/dev/null || { echo "7z is needed to read $src (package p7zip-full / 7zip)" >&2; exit 1; }
    tmp=$(mktemp -d)
    echo "unpacking the NXT 2.0 package from $src ..."
    7z x -y -bso0 -bsp0 -o"$tmp/disc" "$src" -ir!'Products/LEGO_Retail_Neutral/*' ||
        { echo "cannot read $src as a disc image" >&2; exit 1; }
    from_disc "$tmp/disc"
else
    echo "not found: $src" >&2; exit 1
fi
[ -n "${ret:-}" ] && [ -f "$ret/main.html" ] && [ -d "$ret/activities/vehicles" ] ||
    { echo "no NXT 2.0 Robo-Center content found in $src" >&2; exit 1; }

# 1. copy the 2.0 tutorial app (replacing an older copy)
rm -rf "$dest"
cp -R "$ret" "$dest"

# 2. its only absolute path: siteRoot. Not copied from the Edu globalvars.js: NXT-G rewrites
#    that one at every start, and before the first start it still holds LEGO's development
#    path (file:///W|/clients/...). The copy works out its own location from the page that
#    loads it (all its pages live below robocenter/); the fallback is the URL NXT-G would use
#    for this folder inside a wine prefix (drive_c -> C:).
fallback=$(python3 -I -c '
import sys, urllib.parse
p = sys.argv[1]
i = p.find("/drive_c/")
print("file:///C|/" + urllib.parse.quote(p[i + 9:].strip("/"), safe="/") + "/" if i >= 0 else "")
' "$dest")
printf '// robocenter-mod: location of this copy, taken from the page that loads this file\r\nsiteRoot = (function () {\r\n    var h = String(document.location.href), i = h.lastIndexOf("/robocenter/");\r\n    return i >= 0 ? h.substring(0, i + 12) : "%s";\r\n})();\r\n' "$fallback" > "$dest/globalvars.js"

# 3. language: the Education one if the 2.0 content has it (de/en/fr/nl), else English
lang=$(sed -n 's/^[[:space:]]*lang[[:space:]]*=[[:space:]]*"\([a-z]*\)".*/\1/p' "$edu/lang.js" | head -n 1)
[ -n "$lang" ] && [ -f "$dest/strings_$lang.xml" ] || lang=en
printf '/*\r\n\r\n\tLang.js - Define the language used (set by install-robocenter.sh)\r\n\r\n*/\r\ntop.lang = "%s";\r\nlang = "%s";\r\n' \
    "$lang" "$lang" > "$dest/lang.js"

# 4. labels from the content's own translations
title=$(sed -n 's:.*<title>\(.*\)</title>.*:\1:p' "$dest/strings_$lang.xml" | head -n 1)
back=$(sed -n 's:.*<title>\(.*\)</title>.*:\1:p' "$edu/strings_$lang.xml" 2>/dev/null | head -n 1)
[ -n "$title" ] || title="Robo Center"
[ -n "$back" ] || back="Robot Educator"

# 5. a way back on the Robo-Center start page
python3 -I - "$dest/main.html" "$back" <<'EOF'
import re, sys
path, label = sys.argv[1], sys.argv[2]
s = open(path, 'rb').read().decode('utf-8')
link = ('<!-- robocenter-mod begin -->'
        '<div style="padding: 6px 12px; font: bold 12px Verdana, Arial, sans-serif;">'
        '<a href="../index.html" target="_top" style="color: #e8510c; text-decoration: none;">&laquo; '
        + label + '</a></div><!-- robocenter-mod end -->')
s, n = re.subn(r'(<body[^>]*>)', lambda m: m.group(1) + link, s, count=1)
if not n: sys.exit('robocenter/main.html: no <body>')
open(path, 'wb').write(s.encode('utf-8'))
EOF

# 6. the button on the Robot Educator start page (longer labels run under the banner picture)
patch_edu_main "$edu/main.html" "$title"

echo "installed \"$title\" (NXT 2.0) into the Robot Educator of $1 (language: $lang)"
