#!/bin/sh
# insert/tools/make_insert.sh OPEN_FIELD OUT: insert's page (insert/tools/insert_face.py; UNIT_DISPLAY names a copy of the unit's content/display), its directory of pictures, then the pack, into OUT.
set -e
OF=$1; OUT=$2
HERE=$(cd "$(dirname "$0")/../.." && pwd)
OPEN_FIELD="$OF" python3 -I "$HERE/insert/tools/insert_face.py" make
W=$(mktemp -d)
cp -R "$OF/tools" "$W/tools"; ln -s "$OF/open-xy" "$W/open-xy"; cp -R "$HERE/insert" "$W/insert"
(cd "$W" && python3.12 -I tools/pack_build.py pictures --recipe insert/recipe.json --out insert/insert_pictures.s)
cp "$W/insert/insert_pictures.s" "$HERE/insert/insert_pictures.s"; rm -rf "$W"
cd "$HERE" && python3.12 -I build.py --open-field "$OF" --make --out "$OUT" insert
