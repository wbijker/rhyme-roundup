# Rhyme Roundup

![Rhyme Roundup: the road to Banbury Cross, with the castle behind it](assets/screenshot.png)

Rhyme Roundup is a small, original 3D fetch-quest game for all ages. Eighteen
nursery-rhyme characters have each lost one thing, and the things are scattered
all over the land. Walk around, find them, and bring each one back to its owner.

- You can only carry one thing at a time; picking up another swaps them.
- Nobody speaks. Walk up to a character and a picture bubble shows
  what they are missing.
- Bring the right thing and you score a point, and the character's rhyme comes up
  while its tune plays on a music box (any key carries on). Return all 18 to finish.
- Every game shuffles the hiding places, so no two rounds are the same.
- Every building can be entered: walk up to a door and it swings open, walk
  through and you are inside. Each room has a spot where a lost thing may be hiding. In the castle, stairs on
  both sides of the hall lead up to the roof, where there is one more hiding spot.
- The game opens with you arriving on the back of a big goose, flying in from the west
  and landing by the river (Space skips it). Afterwards the goose wanders the meadow
  where you start. Bump into it and it honks.

- Two can play together, each at their own computer: one picks **Create a game for two** on
  the title screen, the other **Join a friend's game** (see below).

![Old King Cole showing a picture of the bowl he lost](assets/screenshot-bubble.png)

## Playing together

The title screen offers three things: play alone, create a game, or join one.

- **Create a game for two** starts a game straight away and keeps it open for a friend. Until
  they arrive, the address to join at is shown under the score.
- **Join a friend's game** lists the games found on the same network (home Wi-Fi, say): pick
  one and press Enter. If none shows up, type the address the friend's game shows.
- Both players walk the same valley and see each other (the one who joined wears a blue cap),
  and work together: 18 things to return between them, with a count of who returned how many.
  Each still carries one thing at a time. Whoever hands a thing back gets the rhyme; the other
  is told about it in a line at the top.
- A friend can join a game that is already under way, and leave again; what they carried stays
  where they stood. If the one who created the game leaves, the game ends for both.
- R on the creating side deals a new game for both; on the joining side it leaves the game.

The two computers talk directly to each other on port 27182 (TCP for the game, UDP for
finding games on the local network). The first time, the computer that creates the game may
ask whether to allow incoming connections: say yes. Playing over the internet works too if
the creating side forwards TCP port 27182 on its router and the other types its public address.

## Built with

| What | Used for |
|------|----------|
| C (C99) | all game code, about 6,500 lines in `src/` |
| [raylib 5.5](https://www.raylib.com) | window, input, 2D/3D drawing, sound; linked statically |
| BSD sockets / Winsock | the two-player game: no library, just the system's own sockets |
| OpenGL 3.3 / GLSL 330 | a lit shader (sun, sky light, baked sun shadows, haze, filmic tone mapping) and a sky shader |
| make + clang | build (`make`, `make test`, `make build`) |
| sips, iconutil, codesign | macOS app bundle and icon |
| mingw-w64 | the Windows build (`brew install mingw-w64`) |
| Docker or Podman | the Linux build, compiled in an Ubuntu 20.04 container |

There are no model, texture or sound files (the goose's honk and the music-box tunes are synthesised). Every building, character and item
is assembled in code from basic shapes. The world is Nursery Valley: a 7 x 5
grid of "screens" (A1 to G5) joined into one walkable valley, with a castle
and four walled homes in the middle, Banbury Cross at the centre, the shoe
house in the east, the crooked house in the west, a low bank to the west and north,
a river down the east side joining the river along the south, and
three screens in the north-east where it is always night. The valley (ground,
mountains, river, trees, grass and all buildings) is generated once at
start-up and baked into a few meshes, and the item pictures in the
bubbles are rendered from those same models when the game starts. The world,
characters and name are original to this project.

## Build and run

    make        # first run clones and builds raylib 5.5 into vendor/
    ./rhyme
    make test   # headless tests: rules over 300 shuffles, that every place can be walked to,
                # and two programs playing a short game with each other over the network

## Release builds

    make build                 # all four below, into dist/
    make build macos:silicon   # Apple Silicon: "dist/macos-silicon/Rhyme Roundup.app"
    make build macos:intel     # Intel Mac:     "dist/macos-intel/Rhyme Roundup.app"
    make build windows         # Windows x64:   "dist/windows/Rhyme Roundup.exe"
    make build linux           # Linux x86-64:  "dist/linux/rhyme-roundup"

All four are built on a Mac. Each is a single program with raylib linked in.

- **Windows**: cross-compiled with mingw-w64 and linked statically, so it needs no
  extra DLLs, only ones that ship with Windows 10 and later (Winsock among them).
- **Linux**: compiled in a container (Docker or Podman must be running) against
  an old glibc, so it runs on distributions from about 2020 on (glibc 2.29+) that
  have X11 and OpenGL 3.3.

### macOS apps

raylib is linked statically into the binary, so the app has no third-party
dynamic libraries; only Apple's own system frameworks are loaded at run time
(macOS does not allow those to be linked statically). The script checks this
with `otool -L` and fails if anything else shows up. The bundle is ad-hoc signed.

Each app is built for one kind of Mac and aimed at the oldest macOS it can run
on: Apple Silicon from macOS 11.0, Intel from macOS 10.13 (plain `make` only
targets the macOS it is built on). Both can be built on either kind of Mac.

All models, item pictures and the shader are generated in code and compiled
into the binary, so the only asset file is the app icon (`assets/icon.png`,
rendered by `./rhyme --icon`), which is converted to `AppIcon.icns`.

## Controls

The camera stays behind you and turns with you. Moving the mouse sideways turns you, like the left
and right keys; while you stand still, moving it up and down tilts the view.

| Input | Action |
|-------|--------|
| Up / Down (or W / S) | walk forward / back |
| Left / Right (or A / D) | turn (the view turns with you) |
| Walk up to a door | it opens; walk through to go inside, and back to the door to leave |
| Walk up to an item | pick it up, or swap it for the one you carry |
| Walk up to a character | they show what they want, and take it if you carry it |
| Mouse left / right | turn, like the left and right keys |
| Mouse up / down (standing still) | tilt the view; it comes back level when you walk |
| Shift | run |
| Q | drop the carried item |
| Tab | map with names and your position |
| I | item checklist |
| F or F11 | toggle fullscreen (the game starts fullscreen; `./rhyme --windowed` starts in a window) |
| F3 | show or hide the FPS counter |
| R | restart with a new shuffle (asks first: Y / Enter to confirm, N to cancel) |

Things happen once per approach: to swap back or ask again, step away and walk up again.
Esc does nothing; close the window to quit.

Walk up to a character empty-handed and a picture bubble shows what they want.
Bring the right thing to score. 18 of 18 ends the game.

See DESIGN.md for the character/item table and code layout.
