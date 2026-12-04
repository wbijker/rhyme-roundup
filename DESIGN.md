# Rhyme Roundup — design

An original 3D fetch-quest game in the "mixed-up nursery rhyme" genre, written in C
with raylib. Eighteen public-domain nursery-rhyme characters have each lost one thing.
Find the things scattered around the land and bring each back to its owner.

The map, layout, models and name are original; nothing is taken from any existing game.

## Rules

- Arrow keys or WASD. Left / right turn the player, up / down walk forward /
  back, and the camera stays behind the player's back. Hold Shift to run.
- Moving the mouse sideways turns the player, like the left and right keys. While the player stands
  still, moving it up and down tilts the view; walking brings it back level.
- The game starts fullscreen (`--windowed` starts it in a window), on a title screen: play
  alone, create a game for two, or join a friend's game.
- Coming within reach of an item or character triggers the action once; step away and
  return to repeat:
  - near a lost item: pick it up (swaps with whatever you carry — one item at a time);
  - near a character: they show a picture bubble of what they want; if you carry
    it, they take it and you score 1.
- Q drops the carried item. Tab shows the map, I the item checklist.
- 18 deliveries ends the game. R restarts with a new shuffle (or, from the question it asks,
  T goes back to the title screen).
- Characters never speak; they ask with pictures. Giving one back their thing brings up a card
  with their rhyme while its tune plays on a music box; the game waits until a key or click
  puts the card away. The verses are traditional, the tunes the traditional ones as printed in
  old nursery-rhyme song books, written out note by note in `src/rhymes.c` and played from
  scratch (`./rhyme --wav 3 out.wav` writes one to a file to listen to).

## Two players

Two machines, one valley, played together: the 18 deliveries are shared, and each player's
own count is shown beside the other's.

- **Create / join.** One machine creates the game and is its *host*; the other joins it. The
  host starts playing at once and stays open to a guest for as long as its game runs, so a
  guest can arrive late, leave, and come back. The game is for two: a third is turned away.
- **Who decides what.** The host makes the rules: where each thing lies, who carries what,
  who has their thing back, the bubbles, the clock, the goose, the opening flight. Each
  machine moves its own player (walking, doors, rooms, the roof) and tells the other where
  they are 30 times a second. The guest never picks up, drops or hands over by itself: it
  *asks* the host, which does it and answers in the next picture of the world it sends
  (also 30 a second, about 700 bytes, and complete: nothing depends on an earlier one). Two
  players reaching for the same thing therefore cannot both get it; the later one gets nothing.
- **Acting once.** Alone, coming within reach of something uses it once. With two, things
  also come into reach because the other player put them there, so then only *walking* up
  to a thing uses it; otherwise two players standing together would swap things for ever.
  A guest waits for the host's answer before asking again, and takes the answer as what it
  "last acted on", so a swapped-out thing is not swapped straight back.
- **Seeing each other.** The other player is drawn where they were last heard to be, gliding
  between updates; in a room only if they share it, on the map as an orange dot. Players do
  not block each other. Doors open for either. The goose honks at either, and both hear it.
- **Rhymes.** The card and tune go to whoever made the delivery; the other reads a line of
  news. Alone, the game waits while a card or the restart question is up; shared, it cannot.
- **Starting over, leaving.** The host's R deals a new game for both. The guest's R leaves.
  A guest who leaves (or whose connection drops) leaves what they carried where they stood.
  When the host goes, the guest is returned to the title screen.
- **The wire** (`src/net.c`): TCP on port 27182, small typed packets, non-blocking, no
  threads. The host also announces itself once a second by UDP broadcast on the same port
  until someone joins; the join screen lists what it hears, and takes a typed address for
  anything broadcast does not reach (another network, the internet through a forwarded port).
  There is no relay or lobby server: the two machines talk directly.

## Characters and what they lost

| # | Character | Item | Place (screen) |
|---|-----------|------|-------|
| 0 | Old King Cole | bowl | castle gate (D1) |
| 1 | Queen of Hearts | tart | castle gate (D1) |
| 2 | Humpty Dumpty | ladder | on the back fence of the pumpkin home (E1) |
| 3 | Jack and Jill | pail | hilltop well (A1) |
| 4 | Old Woman of the Shoe | soup pot | shoe house yard (G3) |
| 5 | Peter | pumpkin | pumpkin house (E2) |
| 6 | Mary | watering can | flower rows (C5) |
| 7 | Bo Peep | sheep | open meadow (B4) |
| 8 | Little Boy Blue | horn | rolling meadow (B1) |
| 9 | Mother Hubbard | bone | yellow cottage (C2) |
| 10 | Miss Muffet | spoon | under the big tree (B2) |
| 11 | Jack Horner | pie | teal cottage (C4) |
| 12 | The Crooked Man | coin | crooked house gate (A3) |
| 13 | Jack Be Nimble | candlestick | thatched cottage (D5) |
| 14 | The Fiddling Cat | fiddle | beside the cow on moon hill (G1) |
| 15 | Tommy Tucker | bread | timbered house (E4) |
| 16 | Wee Willie Winkie | lantern | Banbury Cross (D3) |
| 17 | Simple Simon | fishing rod | river bank (F5) |

## World

Nursery Valley: one continuous 420 x 300 unit map, a 7 x 5 grid of 60-unit screens
(A-G west to east, 1-5 north to south). People are about 3.4 units tall.

- The middle (C1-E4) is a walled estate: the castle at the north end, an avenue south to
  Banbury Cross on its roundabout, and four fenced homes (yellow cottage, pumpkin house,
  teal cottage, timbered house), each with its own style of fence and a gate.
- West: the hilltop well, pine hills, the big forked tree, the crooked house, deep woods.
- East: the schoolhouse, the shoe house in its brick yard, forest paths.
- North-east (F1, G1, G2): always night, with stars, a moon and lit windows.
- South: flower rows, the thatched cottage, an orchard, and the river.
- Edges: a low bank, just too high to step onto, closes the valley to the west (a steep
  grassy slope) and north (a straight stone step); the east river runs
  down the east edge out of a mountain gorge and joins the main river, which closes the
  south. Beyond them: forest slopes rising into snow-capped mountains.

The ground (`WorldH`) rolls gently and is levelled under each building. Footpaths are laid
out as straight runs between corners but drawn wandering, with ragged edges, gravel, flat
stones and grass creeping in (`WorldPathLook`). Plants are
scattered by a fixed-seed generator, so the valley is identical every time. 38 fixed
hiding spots (27 outdoors, one inside each of the 10 buildings, one on the castle roof); each new game shuffles
the 18 items over them, never closer than 40 units to the owner.

Buildings (castle, yellow cottage, shed, pumpkin house, schoolhouse, crooked house, shoe
house, teal cottage, timbered house, thatched cottage) each have a room in a space of its
own. Their doors swing open as the player approaches; walking into the doorway moves the
player into the room, where only the room is drawn, seen like a doll's house (walls that
face away from the camera are left out). Walking back to the room's door leads out.

The castle hall has a staircase along each side wall. Each climbs to a landing with a door
that comes out of a hatch on the roof of the keep, which is a real place above the valley
(`G.roof`): a parapet keeps the player from falling, the three towers stand in the way,
and there is a place for an object looking out over the gate. Stepping onto a hatch leads
back down to the landing of that side.

The game opens with a 17-second flight: the player rides a large goose in from beyond
the western edge, east across the valley and down to the starting place at the middle of
the southern edge, by the river (`GameIntroPose`; Space, Enter or a click skips it). The
same goose, still big enough to ride, then wanders that screen (D5) and honks when
bumped into. Walls, fences, houses and tree trunks block the way (rounded-box solids);
the self-test floods the walkable ground to make sure every spot and character can be
reached through the gates.

## Code layout

- `src/game.h`, `src/game.c` — characters, hiding spots, shuffle, collisions,
  pick-up/deliver logic.
- `src/world.c` — the lie of the land: heights, river, footpaths, solids. Pure maths.
- `src/scene.c` — builds the valley's geometry in memory with a small mesh builder:
  terrain, buildings, fences, plants, clouds, stars. No GPU calls, so the game logic and
  the scenery can both run headless (`./rhyme --selftest`, `./rhyme --dump dir`).
- `src/render.c` — shaders, sky, the one-off sun shadow map, and per-frame drawing,
  including the few moving parts (flags, swing, clouds, smoke, river). The ground,
  scenery and grass are cut into square chunks and only those in view are drawn;
  characters and items out of view are skipped, and the ones that never change shape
  are recorded once into a mesh instead of being rebuilt every frame.
- `src/draw.c` — items and characters, drawn in immediate mode.
- `src/rhymes.c` — each character's verse and tune, and the music box that plays the tunes.
- `src/net.c`, `src/net.h` — the wire between two machines: hosting, joining, finding hosts
  on the local network, packets. Knows nothing of the game and does not include raylib (on
  Windows its names collide with the socket headers).
- `src/multi.c` — two players: what the host and the guest tell each other, and what each
  does with it. `./rhyme --nettest host` beside `./rhyme --nettest join` (run by `make test`)
  plays a scripted game between two programs.
- `src/main.c` — window, camera, input, title and join screens, HUD, picture bubbles, map.

## Art

Everything is built from simple shapes (boxes, cylinders, spheres, one lofted boot), so
the game has no external asset dependencies. Scenery is smooth-shaded with baked sun
shadows; characters and items are flat-shaded. Each item has one draw function used for the world
model, the carried model and the bubble icon (rendered to a texture at start-up).
Swapping in CC0 model packs (Kenney, Quaternius) later only means replacing those
draw functions with `DrawModel` calls.
