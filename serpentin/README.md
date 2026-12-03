# Serpentin

A racing game drawn the way mid-1980s arcade racers drew their roads: one
horizontal row at a time, with no polygons and no 3D maths beyond one
division per road segment. It is written in C and compiled to WebAssembly.
*Serpentin* is Swedish for a winding mountain road.

Each number gives a new road through hills and woods, with bends, crests
and a few jumps. You can race seven rivals over three laps, or drive alone
against a ghost of your own best lap.

The game is new; what it borrows is the method. The C code draws every
pixel itself into a framebuffer. The page has a panel that colours the
segments, shows what the hills hide, paints the rivals' speed plan on the
road, and plots your speed round the lap against it.

```
        C core (no libc)                          browser
  ┌───────────────────────────────┐        ┌──────────────────────┐
  │ track.c   spline, segments,   │  keys, │ index.html           │
  │           heights, AI plan    │  time  │  HUD, minimap, sound │
  │ car.c     tyres, slides, jumps│ ◀───── │  charts, panel       │
  │ race.c    fixed timestep,     │        │                      │
  │           laps, ghost, rivals │ ─────▶ │  ImageData over wasm │
  │ road.c    the pseudo-3D road  │ pixels │  memory → canvas     │
  │ raster.c  rows, scaled sprites│        │                      │
  └───────────────────────────────┘        └──────────────────────┘
```

The framebuffer is 480 × 270 pixels. The module is about 60 KB, and a
frame takes well under a millisecond.

## Play

Open `index.html`; a double-click is enough. The module is also embedded as
base64 in `serpentin.wasm.js`, because browsers will not `fetch()` from
`file://`.

Arrows or `W A S D` drive. `R` restarts, `N` picks a new road, `G` hides
the ghost, `M` mutes, `P` pauses. `0`–`3` choose a view and `?` hides the
panel. The road number is in the address (`#1984`), so a road can be
shared.

Tap the steering in fast bends. Holding it down asks the tyres for more
grip than they have, and the car slides wide and loses speed.

## Build

```
make            # serpentin.wasm, serpentin.wasm.js, test_core
make test       # native tests
```

You need a clang that can target `wasm32` (Apple's can) and `wasm-ld`
(`brew install lld` or LLVM). Both builds use `-ffp-contract=off`, so the
compiler never fuses a multiply and an add into one step with different
rounding.

## The techniques

### The road

**Rows, not polygons** (`road.c`). The road ahead is about 300 segments of
4 m. Each segment boundary is projected with one division:
screen x = W/2 + x·F/z and screen y = horizon − y·F/z. The road between
two boundaries is filled as horizontal rows: grass, kerb, tarmac, kerb,
grass. Every third segment changes shade, so the stripes rush past at the
speed of the road. View `1` gives each segment its own colour: near ones
take many rows, far ones a single row or none.

**Bends from two running sums.** A segment knows only how much the road
turns across it. Walking outward from the camera, the heading grows by
each segment's turn, and the sideways offset grows by the heading. That is
all a bend is to the renderer. A small-angle approximation makes a hairpin
seen from far off a little wrong, as it was in the arcade.

**A one-number depth buffer.** The road is drawn from the nearest segment
outward, and `maxy` remembers the highest screen row covered so far. A
farther segment whose top edge is still below `maxy` is behind a brow and
is skipped outright. View `2` marks hidden segments in red and segments
seen edge-on, beyond a crest, in orange.

**Sprites, back to front.** Trees, signs, lamps and cars are painted by
code into an atlas at start-up (`sprites.c`). To draw one at distance z,
it is scaled by F/z, stepping through the source in 16.16 fixed point.
The sprites are drawn from the far end toward the camera. Each is clipped
at the `maxy` that held where it stands, so a car ahead sinks behind a
crest. Fog fades everything toward the horizon colour.

**The background turns, the road moves.** Mountains, sun and clouds are
infinitely far away. They move only when the heading changes, one pixel
per 1/F radian, and they repeat after a full turn.

### The track

**A closed spline** (`track.c`). About ten control points are placed round
a centre at random distances. A closed centripetal Catmull-Rom spline goes
through them: smooth, and without the loops that the plain kind makes at
sharp corners. The spline is resampled into segments of equal length, and
each segment's turn is the change of heading to the next. The turns of a
closed loop add up to one full revolution. A layout is rejected if it
crosses itself, comes within 40 m of itself, or has a bend tighter than
about 24 m.

**Heights that meet.** The heights are sine waves with whole numbers of
periods per lap, so the road returns to where it started. Some sharp
humps are added on straights. Between segments the height is a uniform
cubic B-spline, whose slope and curvature are both continuous.

### The car

**The road's own frame** (`car.c`). The car is kept as s (distance along
the centre line), x (distance to the right of it) and φ (angle between
its path and the road):

```
ds/dt = v·cos φ / (1 − κx)     the inside of a bend is shorter
dφ/dt = ω − κ·ds/dt           the road turns under the car
dx/dt = v·sin φ
```

Nothing pushes the car outward in a bend. The road turns, the car goes
straight on, and φ grows by itself unless the tyres turn the car too.

**Grip.** The wheel asks for a path curvature, which needs a sideways
acceleration of v² times that curvature. The tyres can give at most
11 m/s² on tarmac, 9 on the kerb and 5.5 on grass. Ask for more and the
car slides: it turns only as much as the grip allows, and the excess
scrubs off speed. The engine gives power over speed, up to the limit of
traction. Air drag rises with v², and gravity acts along the slope.

**Jumps.** Over a crest, staying on the road needs a downward acceleration
of v² times the road's curvature, and gravity gives only g. When the road
asks for more, the car leaves it and flies a parabola until the road
comes back up to meet it. Because the B-spline's curvature is continuous,
the car takes off once rather than skipping from segment to segment.

### Time, laps and the ghost

**A fixed timestep** (`race.c`). The physics runs exactly 120 ticks a
second. The page's frame time only fills an accumulator, and the leftover
fraction is used to draw the cars between their last two ticks.

**The ghost is one byte a tick.** The four keys fit in one byte. A lap is
the car's state where the lap began, plus one byte per tick: roughly 9 KB
for a lap of 70 seconds. A tick is a pure function of the state and that
byte, so playing the bytes back drives the lap again, bit for bit. The
best lap is saved in the browser's `localStorage` for each road, with a
version number. A ghost recorded under different physics is thrown away.

**The rivals' plan.** For each segment the fastest cornering speed is
√(grip / curvature). It is lower where a crest would lift the car off the
road. A backward pass lowers each speed so that a car can brake in time
for the next one, and a forward pass caps how fast it can accelerate. Two
rounds settle it, because the lap is a loop. The rivals drive this
profile at 87–97 % on a line toward the inside of the next bend. They go
round slower cars or wait behind them. View `3` paints the plan on the
road, and the chart in the panel plots it against your own speed.

## History

From 1982 arcade racers drew the road behind the car one screen row at a
time: each row is a slice of road at some distance, wider when near,
shifted sideways by the bends ahead. Sprites of cars and trees were
scaled with the same numbers. By 1986 the road rose and fell over hills
that hid what lay beyond, and ran through changing scenery. No polygons
were involved. Serpentin draws its road that way; racing a ghost of your
own best lap is a later idea, from the 1990s. The
[book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection tells the longer story.

## Files

| file | contents |
| --- | --- |
| `mathx.h` | sin, atan2 and friends as polynomials, for a build without libc |
| `rng.h` | xorshift32 and position hashes |
| `track.c/h` | the spline, segments, heights, scenery, the AI's speed plan and line |
| `car.c/h` | one tick of driving: engine, brakes, grip, the road's frame, flight |
| `race.c/h` | fixed timestep, laps, recording and the ghost, rivals, dust and smoke |
| `raster.c/h` | the framebuffer: rows, lines, discs, scaled sprites |
| `sprites.c/h` | trees, signs, the gantry and the cars, painted at start-up |
| `road.c/h` | the pseudo-3D road, the background, sprites in depth order, the views |
| `wasm.c` | the exports, and `memset`/`memcpy` for a libc-free build |
| `test_core.c` | native tests: closed tracks, corners and slides, jumps, the speed plan, bit-exact replay, the ghost, hidden road, a whole race |
| `index.html` | loader, keys, HUD, minimap, engine sound, charts, the panel |
