#!/bin/sh
# Builds the game for 64-bit (x86-64) Linux into dist/linux/rhyme-roundup (run via `make build linux`).
# The compiling happens in a Linux container, so Docker (or Podman) must be running.
set -eu
cd "$(dirname "$0")/.."

if [ "${1:-}" != --inside ]; then
    DOCKER=docker
    docker info >/dev/null 2>&1 || DOCKER=podman
    $DOCKER info >/dev/null 2>&1 || { echo "error: neither Docker nor Podman is running" >&2; exit 1; }
    $DOCKER build -q --platform linux/amd64 -t rhyme-linux-build -f packaging/linux.Dockerfile packaging >/dev/null
    exec $DOCKER run --rm --platform linux/amd64 -v "$PWD":/src -w /src rhyme-linux-build ./packaging/make_linux.sh --inside
fi

# ---- from here on we are inside the container ----
RAYLIB=vendor/raylib/src
SRC="src/main.c src/game.c src/world.c src/scene.c src/render.c src/draw.c src/rhymes.c src/multi.c src/net.c"
RLFLAGS="-O2 -std=c99 -w -D_GNU_SOURCE -D_GLFW_X11 -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 -fno-strict-aliasing -I$RAYLIB -I$RAYLIB/external/glfw/include"
OBJ=dist/build/linux
OUT=dist/linux
mkdir -p "$OBJ" "$OUT"

for f in rcore rshapes rtextures rtext utils rmodels raudio rglfw; do
    [ "$OBJ/$f.o" -nt "$RAYLIB/$f.c" ] && continue          # raylib objects are kept between runs
    gcc $RLFLAGS -c "$RAYLIB/$f.c" -o "$OBJ/$f.o" &
done
wait

# raylib is linked in; libgcc too. What stays dynamic is what every desktop Linux has: glibc, X11, OpenGL.
gcc -O2 -Wall -std=c99 -I$RAYLIB -static-libgcc -o "$OUT/rhyme-roundup" $SRC "$OBJ"/*.o -lGL -lm -lpthread -ldl -lrt -lX11

echo "Built $OUT/rhyme-roundup"
echo "Shared libraries it loads:"
objdump -p "$OUT/rhyme-roundup" | grep NEEDED | sed 's/ *NEEDED *//; s/^/	/'
echo "Newest glibc it asks for: $(objdump -T "$OUT/rhyme-roundup" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)"
"$OUT/rhyme-roundup" --selftest
