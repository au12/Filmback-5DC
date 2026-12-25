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
CLANG=${CLANG:-clang}
rm -rf "$OUT"; mkdir -p "$OUT/films" "$OUT/photos"
$CLANG --target=wasm32 -O3 -mbulk-memory -ffreestanding -fno-builtin -fvisibility=hidden -nostdlib -Wall -Wextra \
    -Wno-unknown-attributes -DFB_WEB "-DVERSION=\"$(cat VERSION)\"" -Iweb/inc -Iengine \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,--allow-undefined-file=/dev/null -Wl,-z,stack-size=262144 -Wl,--strip-all \
    -o "$OUT/filmback.wasm" web/lab.c engine/*.c app/draw.c app/can.c app/letters.c app/look.c app/films.c app/lib.c app/screens/shelf.c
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
