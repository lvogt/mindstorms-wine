#!/bin/sh
# Add the retail NXT 2.0 "Robo-Center" tutorials as an extra section to the
# Education NXT-G 2.1 "Robot Educator".
#
#   install-robocenter.sh EDU_DIR RETAIL_DIR   install (or update)
#   install-robocenter.sh --remove EDU_DIR     undo
#
# EDU_DIR / RETAIL_DIR are the installed program folders (the ones containing
# MINDSTORMSNXT.exe), e.g. .../drive_c/Program Files/LEGO Software/LEGO MINDSTORMS Edu NXT
# and .../LEGO MINDSTORMS NXT. Nothing is downloaded and no LEGO content leaves your
# machine: the 2.0 tutorial app is copied from your own retail install into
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

ret="$2/$CONTENT"
[ -f "$ret/main.html" ] && [ -d "$ret/activities/vehicles" ] ||
    { echo "not a retail NXT 2.0 install (no Robo-Center content): $2" >&2; exit 1; }

# 1. copy the 2.0 tutorial app (replacing an older copy)
rm -rf "$dest"
cp -R "$ret" "$dest"

# 2. its only absolute path: siteRoot -> new location, as a URL like the Edu one
edu_root=$(sed -n 's/^[[:space:]]*siteRoot[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' "$edu/globalvars.js" | head -n 1)
[ -n "$edu_root" ] || { echo "cannot read siteRoot from $edu/globalvars.js" >&2; exit 1; }
printf 'siteRoot = "%srobocenter/";\r\n' "$edu_root" > "$dest/globalvars.js"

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
