RAYLIB  := vendor/raylib/src
CFLAGS  := -O2 -Wall -std=c99 -I$(RAYLIB)
SRC     := src/main.c src/game.c src/world.c src/scene.c src/render.c src/draw.c src/rhymes.c src/multi.c src/net.c

UNAME := $(shell uname)
ifeq ($(UNAME),Darwin)
LIBS := -framework Cocoa -framework IOKit -framework CoreVideo -framework OpenGL -framework CoreAudio -framework AudioToolbox
else
LIBS := -lGL -lm -lpthread -ldl -lrt -lX11
endif

rhyme: $(SRC) src/game.h src/net.h src/note.h $(RAYLIB)/libraylib.a
	$(CC) $(CFLAGS) -o $@ $(SRC) $(RAYLIB)/libraylib.a $(LIBS)

# raylib is not committed; fetch and build it on first use
$(RAYLIB)/libraylib.a:
	mkdir -p vendor
	test -d vendor/raylib || git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib.git vendor/raylib
	$(MAKE) -C $(RAYLIB) PLATFORM=PLATFORM_DESKTOP

run: rhyme
	./rhyme

# rules and reachability headless, then two programs playing a short scripted game with each other
test: rhyme
	./rhyme --selftest
	./rhyme --nettest host & HOST=$$!; ./rhyme --nettest join; JOIN=$$?; wait $$HOST && test $$JOIN = 0

# 1024px master icon, rendered by the game from its own models (committed; delete to regenerate)
assets/icon.png: | rhyme
	mkdir -p assets
	./rhyme --icon $@

# Release builds, each in its own folder under dist/. `make build` builds all of them;
# `make build macos:silicon`, `make build macos:intel`, `make build windows` or
# `make build linux` builds just that one.
ifeq ($(filter macos:% windows linux,$(MAKECMDGOALS)),)
build: macos-silicon macos-intel windows linux
else
build:
	@:
endif

# macOS app bundles, built for the oldest macOS that kind of Mac runs (packaging/make_app.sh).
# raylib is linked statically; only system frameworks stay dynamic.
macos-silicon macos-intel: rhyme assets/icon.png
	./packaging/make_app.sh $(subst macos-,,$@)

# the names as typed (make 3.81 only copes with a colon in a target when it is spelt out like this)
macos\:silicon: macos-silicon
macos\:intel: macos-intel

# 64-bit Windows program, cross-compiled with mingw-w64 (packaging/make_windows.sh)
windows: rhyme assets/icon.png
	./packaging/make_windows.sh

# 64-bit Linux program, compiled in a container (packaging/make_linux.sh; Docker must be running)
linux: rhyme assets/icon.png
	./packaging/make_linux.sh

clean:
	rm -rf rhyme dist

.PHONY: run test build macos-silicon macos-intel macos\:silicon macos\:intel windows linux clean
