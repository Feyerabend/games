# Taklopp

A chimney sweep runs across the roofs of a city at night, from one end of
the street to the church bell at the other. It is a platform game with
smooth scrolling, written in C and compiled to WebAssembly. *Taklopp* is
Swedish for a run over the roofs.

Jump the alleys between the buildings, land on clothes lines, climb
chimneys and water tanks for the brass buttons on top, stamp on the cats,
duck under the pigeons and never step on a skylight. Flags are
checkpoints. Ring the bell to finish; the next street is longer and the
gaps wider.

The game is new; what it borrows is the method. In the mid-1980s home
consoles made side-scrolling worlds smooth, pixel by pixel, at 60 frames a
second, on machines that could not redraw a screen in one frame. They kept
a small ring of tiles in video memory, wrote only the column that scrolled
into view, and let a fine-scroll register do the rest. The same years
taught platform games to feel fair: speed that builds up, jumps whose
height you control, and a little forgiveness at the edges. The C code here
draws every pixel itself, through such a ring. The page's panel shows the
ring as it fills, the runner's numbers frame by frame, and the path a
search found to prove the street can be finished.

```
        C core (no libc)                          browser
  ┌───────────────────────────────┐        ┌──────────────────────┐
  │ level.c   the street from one │  keys, │ index.html           │
  │           number              │  time  │  HUD, sound,         │
  │ player.c  sub-pixel physics,  │ ◀───── │  the ring, panel     │
  │           tile collision      │        │                      │
  │ solve.c   best-first search   │        │                      │
  │ game.c    fixed timestep,     │ ─────▶ │                      │
  │           enemies, camera     │ pixels │  ImageData over wasm │
  │ render.c  ring buffer, city,  │        │  memory → canvas     │
  │           sprites             │        │                      │
  └───────────────────────────────┘        └──────────────────────┘
```

The framebuffer is 320 × 180. The module is about 50 KB.

## Play

Open `index.html`; a double-click is enough. The module is also embedded as
base64 in `taklopp.wasm.js`, because browsers will not `fetch()` from
`file://`.

`← →` (or `A D`) run. Space, `Z` or `↑` jump: hold it for a high jump, tap
it for a hop. `↓` with jump drops through a clothes line. `R` restarts the
street, `N` goes to the next one and `B` back, `Shift-D` replays the
solver's proof (any key takes over), `P` pauses and `.` steps one frame,
`M` mutes, `0`–`3` choose a view and `?` hides the panel. The street number
is in the address (`#3`). Your best time is kept in the browser for each
street.

## Build

```
make            # taklopp.wasm, taklopp.wasm.js, test_core
make test       # native tests
./test_core snap out.ppm 3 0 1500   # street 3, view 0, frame 1500 of the proof
```

You need a clang that can target `wasm32` (Apple's can) and `wasm-ld`
(`brew install lld` or LLVM).

## The techniques

### Scrolling

**A ring of tiles** (`render.c`). The street is a grid of 16-pixel tiles,
up to 340 wide and 30 high. The screen shows 20 × 11¼ of them. Video
memory holds a ring of 22 × 14: a column wider and two rows taller than
the screen, so a scroll always has room. Street tile (c, r) lives in slot
(c mod 22, r mod 14), and each slot remembers which tile it holds. Every
frame the visible tiles are checked against the slots, and only the ones
that do not match are painted. Running at full speed that is a column of
12 tiles every 7 frames or so; a test scrolls 600 frames and never paints
more than 36 in one, against 252 for a whole screen.

**Fine scroll.** The picture is read out of the ring starting at the
camera position modulo the ring size, wrapping at the edges. That is all a
console's scroll register did. View `2` marks fresh tiles in yellow and
the ring's seams in magenta; the panel shows the whole ring with the
screen's window wandering round it.

**Behind the roofs.** Where the ring is see-through (index 0) the city
behind shows: a near skyline with lit windows moving at half the camera's
speed, a far one at a quarter, and the sky at an eighth. The sky is eight
colour bands blended with a 4 × 4 ordered (Bayer) dither, the way
machines with few colours made gradients.

**Palette cycling.** Every pixel is an index into 64 colours. Lit windows
flicker, a television glows blue and the stars twinkle by changing a few
palette entries each frame; the pixels stay put.

### Running and jumping

**Sub-pixels** (`player.c`). Position and speed are whole numbers in
1/256 of a pixel. Running speeds up by a little each frame to a top speed
of about 2.2 pixels a frame, and slows by friction; turning round at speed
skids. There is no floating point in the physics, so the same keys always
give the same run, and the demo can replay the solver's keys exactly.

**Jumps you can steer.** A jump starts with an upward speed that grows a
little with running speed. While you hold the button and are still
rising, gravity is about 40 % as strong; let go and it is full. A held
jump rises 63 pixels, a tap 29. In the air you can still steer, more
slowly than on the ground.

**Forgiveness.** Press jump up to 8 frames before you land and the jump
happens on landing (the buffer). Run off an edge and you can still jump
for 6 frames (coyote time). Clip a ceiling corner by a few pixels and you
are nudged round it. These are why a jump feels as if it did what you
meant.

**Tile collision, one axis at a time.** Move across, then push out of any
solid tile; then move up or down, and push out again. Separating the axes
means a wall never stops a fall and a floor never stops a run. One-way
tiles (lines, awnings) only stop you from above and only if your feet
were above them before the move. A test throws 120,000 random frames at
the runner and checks he is never inside a wall.

**A fixed timestep** (`game.c`). The physics ticks 60 times a second
whatever the screen's rate; the page's frame time fills an accumulator,
and drawing places the sprites between their last two ticks.

**The camera.** Across, the runner moves freely in a dead zone in the
middle of the screen, and the camera leads in the direction he faces so
you see what is coming. Up and down it settles on the height you landed
at instead of following every jump. View `1` draws the dead zone, the
tile grid and the hitboxes.

### Making the street

**From one number** (`level.c`). Walk left to right: a building, an alley,
a building. Each roof is a few tiles higher or lower than the last; alleys
are 2 to 5 tiles and grow with the street number; climbing roofs get
narrower gaps. Wide alleys get a clothes line. Roofs fill with chimneys,
tanks, skylights, aerials, buttons and cats, and the gaps with pigeons,
more of them as the streets go on. The last building carries the church
tower and the bell.

**Proven finishable** (`solve.c`). The rules make sensible streets but
prove nothing. So before you see a street a search plays it, with the same
`body_step` the runner uses. From each state it tries six key choices
(stand, run, run and jump, each way) held for five frames, and expands the
state that is furthest right for the least time. States that round to the
same position and speed are visited once. If it reaches the bell, the
street is kept; if not, the next seed is tried. A test checks that a
7-tile alley is crossed and a 9-tile one is refused. `Shift-D` replays the
keys it found, and view `3` draws its path, with the arcs of a held and a
tapped jump from where you stand.

## History

In 1983 home consoles kept the world in video memory as a small map of
tile numbers, a little bigger than the screen, with a register that said
where the picture began. Scrolling meant writing one new column of tile
numbers now and then; the hardware did the rest. By 1985 platform games
used it to run through long worlds pixel by pixel at 60 frames a second,
with momentum and jumps whose height you control. The forgiving touches
(a jump pressed early still counts, a jump just after the edge still
works) were later given names: the jump buffer and coyote time. Taklopp
has no tile hardware, so it builds the ring in memory and reads the
picture out of it the same way. The
[book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection tells the longer story.

## Files

| file | contents |
| --- | --- |
| `rng.h` | xorshift32 and position hashes |
| `level.c/h` | tiles and their flags, things, the street generator |
| `player.c/h` | one frame of running, jumping and colliding |
| `solve.c/h` | the best-first search that proves a street |
| `art.c/h` | the palette and its cycling, procedural tiles and sprites |
| `game.c/h` | fixed timestep, buttons, cats, pigeons, checkpoints, deaths, the camera, particles |
| `render.c/h` | the ring buffer, fine scroll, the city behind, sprites, the debug views |
| `wasm.c` | the exports, and `memset`/`memcpy` for a libc-free build |
| `test_core.c` | native tests: physics, collision under random input, streets 1–20 solved, the proof replayed without a fall, enemies, the ring against the street; `snap` writes a frame |
| `index.html` | loader, keys, HUD, sound, the ring, the panel |
