#!/bin/sh
# What this camera brings to the Film Lab of all cameras, https://github.com/au12/Filmback:
# its engine for the browser, its screen, and a few words about it. Needs clang and wasm-ld.
#
#     web/lab.sh build/lab
#
# The same commit gives the same bytes, on any computer with the same clang. The Film Lab
# checks that.
#
# GPL-2.0-or-later. Part of Filmback.
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build/lab}
CLANG=${CLANG:-clang}
rm -rf "$OUT"; mkdir -p "$OUT"
$CLANG --target=wasm32 -O3 -mbulk-memory -ffreestanding -fno-builtin -fvisibility=hidden -nostdlib -Wall -Wextra \
    -Wno-unknown-attributes -DFB_WEB "-DVERSION=\"$(cat VERSION)\"" -Iweb/inc -Iengine \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,--allow-undefined-file=/dev/null -Wl,-z,stack-size=262144 -Wl,--strip-all \
    -o "$OUT/engine.wasm" web/lab.c engine/*.c app/draw.c app/can.c app/letters.c app/look.c app/films.c app/lib.c app/screens/shelf.c
cp web/camera.json web/screen.js web/screen.css "$OUT/"
sed -i "s/^{\$/{\n  \"version\": \"$(cat VERSION)\",/" "$OUT/camera.json"
echo "For the Film Lab: $OUT"
