#!/bin/sh
# Cross-compiles the game for 64-bit Windows into dist/windows/Rhyme Roundup.exe
# (run via `make build windows`). Needs mingw-w64: brew install mingw-w64
set -eu
cd "$(dirname "$0")/.."

CC=x86_64-w64-mingw32-gcc
command -v $CC >/dev/null || { echo "error: $CC not found (brew install mingw-w64)" >&2; exit 1; }

RAYLIB=vendor/raylib/src
SRC="src/main.c src/game.c src/world.c src/scene.c src/render.c src/draw.c src/rhymes.c src/multi.c src/net.c"
RLFLAGS="-O2 -std=c99 -w -D_GNU_SOURCE -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 -fno-strict-aliasing -I$RAYLIB -I$RAYLIB/external/glfw/include"
OBJ=dist/build/windows
OUT=dist/windows
mkdir -p "$OBJ" "$OUT"

for f in rcore rshapes rtextures rtext utils rmodels raudio rglfw; do
    [ "$OBJ/$f.o" -nt "$RAYLIB/$f.c" ] && continue          # raylib objects are kept between runs
    $CC $RLFLAGS -c "$RAYLIB/$f.c" -o "$OBJ/$f.o" &
done
wait

# the icon: Explorer shows it for the file, and GLFW picks up GLFW_ICON for the window
sips -z 256 256 -s format ico assets/icon.png --out "$OBJ/icon.ico" >/dev/null
echo "GLFW_ICON ICON \"$OBJ/icon.ico\"" > "$OBJ/icon.rc"
x86_64-w64-mingw32-windres "$OBJ/icon.rc" -O coff -o "$OBJ/icon.res"

# -static: no MinGW runtime DLLs to ship. -mwindows: no console window behind the game.
$CC -O2 -Wall -std=c99 -I$RAYLIB -static -mwindows -o "$OUT/Rhyme Roundup.exe" \
    $SRC "$OBJ"/*.o "$OBJ/icon.res" -lopengl32 -lgdi32 -lwinmm -lws2_32

echo "Built $OUT/Rhyme Roundup.exe"
echo "DLLs it loads (only ones that ship with Windows should appear):"
DLLS=$(x86_64-w64-mingw32-objdump -p "$OUT/Rhyme Roundup.exe" | grep "DLL Name" | sed 's/.*DLL Name: //')
echo "$DLLS" | sed 's/^/	/'
if echo "$DLLS" | grep -viqE '^(kernel32|user32|gdi32|opengl32|winmm|ws2_32|shell32|msvcrt|ole32|advapi32|api-ms-win-crt-.*)\.dll$'; then
    echo "error: the program depends on a DLL that does not ship with Windows" >&2
    exit 1
fi
