# Trådrymd

A wireframe space game written in C and compiled to WebAssembly. *Trådrymd*
is Swedish for roughly *wire space*. You fly through a sector of drifting
rocks that split when you shoot them, while drones march toward you in a
grid that sweeps from side to side and steps closer at each end.

The game is new, but the techniques come from the early 1980s, when there
was no graphics hardware to lean on: 3D vector graphics drawn as lines,
hidden lines removed with face normals, orientations kept without
trigonometry, and a whole universe unfolded from one seed. The page has an
**Under the hood** panel that turns each technique on and off while you play.

```
        C core (no libc)                         browser
  ┌──────────────────────────────┐        ┌───────────────────┐
  │ game.c   simulation          │ input  │ index.html        │
  │ view.c   3D → line segments  │ ◀───── │  keys → bit mask  │
  │ model.c  rocks, drone        │        │                   │
  │ vec.h    vectors, axes, rng  │ ─────▶ │  Float32Array over│
  └──────────────────────────────┘ lines  │  wasm memory →    │
          clang --target=wasm32           │  canvas strokes   │
                                          └───────────────────┘
```

The C code knows nothing about the browser. Each frame it fills an array of
2D line segments (`x0 y0 x1 y1 colour alpha`) in its own memory, like a
vector display list; JavaScript reads that memory directly and strokes the
lines. There is no Emscripten and no libc, only clang and `wasm-ld`. The
module is about 25 KB.

## Build and run

```
make            # tradrymd.wasm, tradrymd.wasm.js and the native test program
make test       # run the tests natively
```

Then open `index.html`; a double-click is enough. Browsers will not
`fetch()` a file from disk, so `make` also writes the module as base64 into
`tradrymd.wasm.js`, which the page loads with an ordinary `<script>` tag.
Both built files are checked in, so playing needs no compiler. To build,
you need a clang that can target `wasm32` (Apple's clang can) and `wasm-ld`
(`brew install lld` or LLVM).

Keys: arrows pitch and yaw, `A` `D` roll, `W` `S` throttle, space fires,
`I` inverts pitch, `Enter` starts or replays the sector, `N` makes a new
one. `1`–`5` toggle the overlays, `P` pauses (it keeps rendering, so you
can change the overlays on a frozen frame), `H` hides the panel. The exports
are on `window.tradrymd` for poking at from the console.

## The techniques

**Orientation without trigonometry** (`vec.h`). Each object carries three
unit vectors, *side*, *roof* and *nose*, as the ships in Elite (1984) did.
Turning by a small angle *t* is done as `a' = a + b·t`, `b' = b − a·t`,
since sin *t* ≈ *t* and cos *t* ≈ 1. That costs two multiplications per
component and no sine table, but every step is a little wrong: the vectors
grow by √(1+*t*²) and drift from right angles. `axes_tidy()` puts them
right each frame with Gram–Schmidt. Overlay `5` turns the tidying off; steer
for a while and watch the *axis error* climb and the view shear. There is no
`sin` or `cos` anywhere in the program; the one circle (the bounding-sphere
overlay) uses a table of sixteen points written out by hand.

**Back-face culling as hidden-line removal** (`view.c`). Every face has an
outward normal, and every edge remembers the two faces it separates. The
viewer is moved into the object's own coordinates with one transform, so the
normals never need transforming. A face is visible when its normal points
toward the eye, and an edge is drawn when either of its faces is visible.
For a convex shape that alone gives a correct hidden-line drawing. The drone
is convex, and a test checks it. The rocks are only nearly convex: a
corner pushed inward can show an edge that should be hidden, as overlay `1`
shows with dashed lines.

**Rejecting whole objects.** Before any vertex is transformed, the bounding
sphere is tested against the view volume. Most of the sector is behind you
or beside you, and the panel shows how much work that saves.

**Near-plane clipping.** Perspective divides by depth. A line with one end
behind the eye would come out mirrored across the screen, so it is first cut
where it crosses *z* = 1. Fly into a rock and the clip counter moves.

**A three-dimensional torus.** The sector is a cube 2400 units across whose
opposite faces are joined, as in the Asteroids screen but in three
dimensions. Positions wrap, and every difference is taken the short way
round (`wrapd()` in `view.h`). Since the far limit (1000) is less than half
the cube, the seam is never in view.

**Procedural rocks** (`model.c`). An icosahedron (12 vertices) for small
and medium rocks, one split into 42 for large ones, with every vertex pushed
in or out at random. Each rock, and each half of a rock that splits, gets a
shape of its own.

**One seed, one game.** A 32-bit xorshift generator, seeded from the sector
number, makes every random choice, and the simulation steps at a fixed
1/60 s. The same sector and the same keys always play out the same way; the
tests replay a scripted game twice and compare.

## The game's own rules

Rocks split in two until they are small; small ones are worth the most.
The drone grid speeds up as it thins out. Each time it reaches the end of a
sweep it turns to face you and steps closer, with longer steps the farther
away you are. Drones fire bolts aimed where you are heading, with the lead
cut short at random. A drone that reaches you rams. The shield recharges
slowly; at zero the game is over.

## History

Vector arcade machines of 1979 and 1980 drew with an electron beam that
traced lines instead of scanning rows: rocks that drift and split, and a
tank battle seen from inside in green wireframe. In 1984 a space game for
a 32 KB home computer brought wireframe 3D with hidden lines removed to
the living room, turned its ships with small-angle steps instead of sine
tables, and unfolded eight galaxies from a few seed numbers rather than
storing them. Trådrymd takes those three ideas (lines, normals, a seed)
and none of the ships, rules or worlds. The
[book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection tells the longer story.

## Files

| file | contents |
| --- | --- |
| `vec.h` | vectors, orientation axes, xorshift generator |
| `model.c/h` | faces, normals, edge-face table; rock and drone builders |
| `view.c/h` | camera, sphere rejection, culling, clipping, projection, the line list |
| `game.c/h` | simulation: player, rocks, formation, bolts, debris, dust, radar |
| `wasm.c` | the exports, and `memset`/`memcpy` for a libc-free build |
| `test_core.c` | native tests: closed meshes, convexity, axis drift, replay, clipping |
| `index.html` | loader, input, line drawing, HUD, radar, the panel |
