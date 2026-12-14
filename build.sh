#!/usr/bin/env bash
# Build the two plugins (needs x86_64-w64-mingw32-gcc). "./build.sh release" also makes the release zip.
set -euo pipefail
cd "$(dirname "$0")"
CC=x86_64-w64-mingw32-gcc
FLAGS=(-shared -O2 -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type -static-libgcc)
mkdir -p dist/plugins
mh=${MINHOOK_DIR:-../minhook}
if [[ ! -f "$mh/include/MinHook.h" ]]; then
    echo "Set MINHOOK_DIR to the MinHook source directory." >&2
    exit 1
fi
cp "$mh/LICENSE.txt" dist/MinHook-LICENSE.txt
FLAGS+=("-I$mh/include")
hooks=("$mh"/src/{buffer,hook,trampoline,hde/hde64}.c)
"$CC" "${FLAGS[@]}" -o dist/plugins/LSWSSPad.dll pad/pad.c pad/glyphs.c "${hooks[@]}" -ldxguid -lgdi32
"$CC" "${FLAGS[@]}" -o dist/plugins/LSWSSDebugLog.dll debuglog/debuglog.c -lpsapi
cp pad/LSWSSPad.ini dist/plugins/
if [ "${1:-}" = release ]; then
    name=script-hook-linux-strikes-back
    rm -rf "dist/$name" "dist/$name.zip"
    mkdir -p "dist/$name/plugins"
    cp dist/MinHook-LICENSE.txt patch.py patch_hook.py patch_jetpack.py patch_customizer.py README.md "dist/$name/"
    cp dist/plugins/LSWSSPad.dll dist/plugins/LSWSSPad.ini "dist/$name/plugins/"
    (cd dist && zip -qr "$name.zip" "$name")
    echo "dist/$name.zip"
fi
if [ "${1:-}" = drop ]; then python3 package_drop.py; fi
if [ "${1:-}" = unified ]; then python3 package_unified.py; fi
