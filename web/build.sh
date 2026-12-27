#!/bin/sh
# Puts the film maker's page together: the engine for the browser, the page,
# the films and the photos to try them on. Needs clang and wasm-ld.
#
#     web/build.sh build/site
#
# GPL-2.0-or-later. Part of Filmback.
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build/site}
rm -rf "$OUT"; mkdir -p "$OUT/films" "$OUT/photos"
sh web/lab.sh "$OUT/../lab" > /dev/null
cp "$OUT/../lab/engine.wasm" "$OUT/filmback.wasm"
cp web/page/* "$OUT/"
cp films/*.FLM films/ORDER.TXT films/LICENSE.md "$OUT/films/"
cp -r web/photos/*.jpg web/photos/small "$OUT/photos/"
cp icon.png icon.svg docs/OFL.txt "$OUT/"
sed -i "s/@VERSION@/$(cat VERSION)/g" "$OUT/index.html"
# so that a browser takes the new files at once, and not the ones it has kept
STAMP=$(cat web/page/*.js web/page/*.css "$OUT/filmback.wasm" | cksum | cut -d' ' -f1)
sed -i "s/\(style\.css\|lab\.js\)\"/\1?$STAMP\"/g" "$OUT/index.html"
sed -i "s/\(recipe\.js\|can\.js\|controls\.js\|engine\.js\|worker\.js\|roll\.js\|filmback\.wasm\)\"/\1?$STAMP\"/g" "$OUT"/*.js
( cd "$OUT/films" && cat ORDER.TXT > list.txt )
echo "The page is in $OUT"
