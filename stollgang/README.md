# Stollgång

A roguelike written in C and compiled to WebAssembly. A *stoll* is a
horizontal mine tunnel; *Stollgång* is the walk down one. You climb down
eight levels of an old mine, find the glowstone at the bottom, and carry it
back up and out. The levels are generated, your lamp burns oil, and the
darker it gets, the less you see.

The game is new; the genre and its methods come from Rogue (1980) and the
decades after it. The page has a panel that plays back how the level you
are on was built, stage by stage, and overlays that show what the
algorithms see: the cells the field of view examined, and the distance maps
the monsters walk on.

```
        C core (no libc)                          browser
  ┌───────────────────────────────┐        ┌────────────────────┐
  │ game.c    turns, monsters     │  keys  │ index.html         │
  │ map.c     two generators      │ ◀───── │  key → command     │
  │ fov.c     shadowcasting       │        │                    │
  │ dmap.c    Dijkstra maps       │ ─────▶ │  80 × 24 cells     │
  │ screen.c  80 × 24 characters  │ screen │  painted on canvas │
  └───────────────────────────────┘        └────────────────────┘
```

As in Kalkylark, the VT100 spreadsheet, the program's output is a terminal
screen: 80 columns by 24 rows of characters, each with a
foreground and a background colour. The C code composes all of it,
including the message line, the status line and the title. JavaScript reads
the cells out of the module's memory and paints them. The module is about
50 KB, with no libc and no Emscripten.

## Play

Open `index.html`; a double-click is enough. The built module is checked in,
both as `stollgang.wasm` and as base64 in `stollgang.wasm.js`, which the page
loads with a plain `<script>` tag because browsers will not `fetch()` from
`file://`.

| key | action |
| --- | --- |
| arrows, `h` `j` `k` `l` | move, or attack what is there |
| `y` `u` `b` `n`, numpad | diagonals |
| `.` or numpad 5 | wait a turn |
| `x` | explore until something happens |
| `q` | drink a healing draught |
| `>` `<` | climb down or up a ladder |
| `Enter` | start, or play the same mine again |
| `N` | another mine |
| `1`–`6` | overlays |
| `?` | hide the panel |

Gold `$`, draughts `!`, lamp oil `~`, a sturdier pick `)`, and the
glowstone `*`. Rats, bats, cave spiders and goblins at first; trolls
further down; a warden at the bottom.

## Build

```
make            # stollgang.wasm, stollgang.wasm.js, test_core
make test       # native tests
```

You need a clang that can target `wasm32` (Apple's can) and `wasm-ld`
(`brew install lld` or LLVM).

## The techniques

**One seed, many levels** (`game.c`). Each level has its own generator,
seeded from the mine number and the depth. Level 5 therefore comes out the
same whatever you did on levels 1 to 4. Combat and wandering monsters draw
from a second generator. With both seeded, a mine number and a list of keys
replay a whole game, and the tests check that they do.

**Rooms: binary space partitioning** (`map.c`). The level is split in two,
and each half again, into a tree whose leaves are rectangles. Each leaf gets
a room. Then every split in the tree is bridged by a corridor between a room
on each side, so all rooms are connected by construction, with no checking
needed. Two extra corridors between random rooms add loops, so that there
is more than one way round.

**Caves: a cellular automaton.** Fill the grid with 45% random rock. Then,
several times over, make each cell rock if at least five of the nine cells
around it are. The noise clumps into caverns. In the first two passes a cell
also turns to rock when nothing within two cells is rock, which breaks wide
open halls up with pillars. A flood fill then labels each separate cave.
Specks are filled, and the rest are tunnelled to the largest. (The specks
have to go first: filling one after a tunnel ran through it cuts the tunnel.
A test across 2400 levels caught that.)

**Generation in stages.** Both generators can stop after any stage. Since
stopping early leaves every random draw before that point unchanged, the
slider shows the stages of the very level you are standing on.

**Ladders by distance.** The ladder up goes on a random floor cell. A
Dijkstra map from it numbers every cell with its walking distance, and the
ladder down goes on the largest number.

**Recursive shadowcasting** (`fov.c`). The view is cut into eight octants.
Each is scanned row by row outward from the eye, keeping the range of slopes
that is still open. A wall narrows the range, and the stretch beyond it is
handed to a recursive call. Cells in shadow are never looked at: in a
corridor, about fifty of the 289 cells in the square around you are
touched. Overlay `2` shows examined and visible cells. The lamp's oil sets
the radius, rounded as `r² + r` so that the circle is round and radius 1
still shows all eight neighbours.

**Dijkstra maps** (`dmap.c`). Every turn a breadth-first search from the
player numbers each cell with its distance. A monster steps to its lowest
neighbour, like water running downhill, so no monster needs a path of its
own (overlay `3`). The same machinery does three more jobs:

- *Flee* (overlay `4`): multiply the distances by −1.2, then settle the map
  with sweeps until nothing changes. Downhill now leads away from you, and
  toward distant open ground rather than into the nearest dead end. Wounded
  goblins use it. A sweep carries a low value any distance in its own
  direction but only one cell against it, so the sweeps alternate forward
  and backward: about 6 per turn, where one direction alone took about 50.
- *Explore* (overlay `5`): the goals are known floor cells next to something
  unseen. `x` walks downhill until a monster comes into view or something
  else happens.
- *Ladders*, as above.

**Energy for speed.** Every turn each monster gains its speed in energy and
acts once per 100. Bats (200) act twice for each of your turns, and trolls
(60) skip two turns in five.

## Balance

A simple bot is the yardstick: it explores each level fully, fights
whatever is next to it, drinks when below 40% and then takes the ladder.
At first it won 65% of mines, so healing was slowed, draughts weakened and
monsters made more numerous; now it wins about half (64 of 120). Most of
its deaths come on depth 5, where trolls appear, and at the warden. A
person who backs into corridors, saves draughts and watches the oil does
better than the bot.

## History

In 1980 two students at UC Santa Cruz wrote a dungeon game for Unix
terminals in which the dungeon was made anew for every game, drawn in
letters on an 80 × 24 screen, and death was final. It spread across
university machines and gave the roguelike its name. Its own level maker
put rooms in a 3 × 3 grid. The methods used here came later, out of the
genre's long tail: BSP splitting and cave automata for levels,
shadowcasting for sight (described around 2001), and Dijkstra maps for
movement (popularised around 2010). The
[book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection tells the longer story.

## Files

| file | contents |
| --- | --- |
| `rng.h` | xorshift32 and a hash for per-level seeds |
| `map.c/h` | the grid, BSP rooms, cellular-automaton caves, ladders |
| `fov.c/h` | recursive shadowcasting |
| `dmap.c/h` | breadth-first distance maps, and settling by sweeps |
| `game.c/h` | player, monsters, items, energy, levels, messages |
| `screen.c/h` | the 80 × 24 screen: map, overlays, status, title |
| `wasm.c` | the exports, and `memset`/`memcpy` for a libc-free build |
| `test_core.c` | native tests: 2400 levels connected, stages, FOV, maps, replay |
| `index.html` | loader, keys, painting the cells, the panel |
