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
# Voice swap and subtitle speaker names: hooks at play time, they refuse another game build by themselves.
"$CC" "${FLAGS[@]}" -s -o dist/plugins/LSWSSVoiceSwap.dll voice/voiceswap.c
"$CC" "${FLAGS[@]}" -s -o dist/plugins/LSWSSSubLog.dll voice/sublog.c
# Loose files in place of DAT entries (DatLoader folder): scans memory and hooks the engine path resolver (the resolver hook refuses another build by itself).
"$CC" "${FLAGS[@]}" -o dist/plugins/ADatLoader.dll datloader/DatLoader.c "${hooks[@]}"
cp pad/LSWSSPad.ini dist/plugins/
case "${1:-}" in
    release|unified) python3 package_unified.py ;;
    drop) python3 package_drop.py ;;
esac
