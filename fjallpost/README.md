# Fjällpost

A mail plane over mountains that no one drew: the landscape is made from
one number by a fractal, worn down by erosion, lit by a low sun, and drawn
column by column as a height field. It is written in C and compiled to
WebAssembly. *Fjällpost* is Swedish for mountain post.

Take off from the airstrip and drop a parcel at each of eight huts in the
fells. A ring shows where a parcel will land if you let go now; the wind
carries it. Land back on the strip to refuel and reload. When every hut
has its post, land at home to stop the clock.

The game is new; what it borrows is the method. In the mid-1980s it became
possible to fly over terrain that was computed rather than drawn; a
little later, over landscapes drawn as height fields, a column at a
time. The C code draws every pixel itself. The page has a panel that steps
through the generator, colours each pixel by the mipmap it came from,
shows the depth buffer and the rising air, and draws one frame slowly,
from near to far.

```
        C core (no libc)                          browser
  ┌───────────────────────────────┐        ┌──────────────────────┐
  │ terrain.c diamond-square,     │  keys, │ index.html           │
  │           erosion, shadows,   │  time  │  HUD, drop sight,    │
  │           mipmaps, sites      │ ◀───── │  minimap, sound,     │
  │ flight.c  wings, stall, wind, │        │  the generator,      │
  │           landing, parcels    │        │  panel               │
  │ game.c    fixed timestep,     │ ─────▶ │                      │
  │           drops, crashes      │ pixels │  ImageData over wasm │
  │ render.c  height field, plane,│        │  memory → canvas     │
  │           huts, smoke, sun    │        │                      │
  └───────────────────────────────┘        └──────────────────────┘
```

The framebuffer is 480 × 270. The module is about 64 KB, and a frame
takes 2–3 ms.

## Play

Open `index.html`; a double-click is enough. The module is also embedded as
base64 in `fjallpost.wasm.js`, because browsers will not `fetch()` from
`file://`.

`W` opens the throttle and `S` closes it; at idle on the ground `S`
brakes. `↑ ↓` pitch and `← →` roll (`I` swaps up and down), space drops a
parcel. `C` switches between the chase camera and the cockpit. `R`
restarts, `N` makes a new world, `M` mutes, `P` pauses, `0`–`3` choose a
view and `?` hides the panel. The world number is in the address
(`#1984`). Your best time is kept in the browser for each world.

Lift off at about 90 km/h. Bank to turn; the wings hold the height in a
turn by themselves. Slow down too much, or pull too hard, and the plane
stalls. Land gently, wings level, on flat ground: the strip, or a meadow if
you must.

## Build

```
make            # fjallpost.wasm, fjallpost.wasm.js, test_core
make test       # native tests
./test_core snap out.ppm 1984 0    # one frame to a file
```

You need a clang that can target `wasm32` (Apple's can) and `wasm-ld`
(`brew install lld` or LLVM).

## The techniques

### Making the world

**Diamond-square** (`terrain.c`). Start with a random height every 512 m:
a 4 × 4 grid. Then, level by level, set the centre of each square to the
average of its four corners plus a random nudge (the diamond step), and
the middle of each edge to the average of the four points round it plus a
nudge (the square step). Each level halves the spacing and shrinks the
nudge, so the big shapes come first and the detail last. Seven levels
reach every 4 m cell of the 512 × 512 map. Indices wrap, so the world has
no edge: fly off the east side and you come in from the west. The random
numbers are drawn in the same order however far the generator runs, so
the panel can show exactly what it had after each level.

**Shaping and erosion.** Raw fractal terrain is spiky everywhere. Squaring
the heights flattens the valleys and steepens the tops. Then thermal
erosion: wherever the drop to a neighbour is steeper than scree can lie,
about 35°, part of the excess slides to that neighbour. Fifty passes, with
the sweep direction alternating so the slopes do not lean one way. Nothing
is lost; a test checks that the total stays the same and that a lone spike
slumps into a cone no steeper than scree.

**Sites.** The airstrip is put where the ground under it varies least and
no hill beyond either end rises faster than a light plane climbs, about 1
in 10. The huts go on the flattest ground among a few thousand random
places, kept apart from each other and from home. Each site is levelled
with a soft edge.

**Light in one sweep per row.** The sun stands low in the west, so its
light travels east along the rows. Walk each row eastward carrying the
height of the shadow line: it sinks by tan(elevation) per metre, and any
ground above it lifts it. Ground below the line is in shadow. The row is
walked twice, because the world wraps. That is one pass per row instead
of one ray per cell; a test compares it with marched rays at 3,000 points.
Slopes facing the sun are lit by the angle between them and the light.
All of it is baked into one colour per cell.

### Drawing it

**A height field, column by column** (`render.c`). March outward from the
camera in steps of depth. At each depth the 480 sample points across the
view lie on one line. Read the height under each, project it to a screen
row, and fill that column from the row down to where the column was filled
before. One number per column, `ybuf`, is all the hidden-surface removal
there is: nearer ground hides farther ground for free. A column that
reaches the top of the screen is finished, which is why looking down is
cheaper than looking at the horizon. The sky fills what is left.

**Mipmaps.** The steps grow with distance, about 1 % of the depth each.
Far away one step spans several cells, and reading single cells there
makes the hills shimmer as you fly. So the map is also kept at 256, 128,
64… cells per side, each the average of the one before (for heights, half
the average and half the highest, so far ridges do not sink). Each sample
reads the copy whose cells match the ground it covers. View `1` colours
the pixels by copy.

**Pitch and roll as a shear.** Pitch moves the horizon up and down; roll
tilts it, one column at a time. Vertical lines stay vertical. It is a
shear, not a rotation, and it is why games drawn this way kept the nose
near level.

**Things in the landscape.** The huts, the hangar, the windsock and the
smoke are drawn after the ground. Each pixel is tested against the depth
the ground left there, so a hut sinks behind a ridge. The aeroplane is
seven boxes: 84 flat-lit triangles, sorted far to near.

### Flying

**A point with wings** (`flight.c`). The plane is a point with a speed, a
path angle γ, a heading ψ and a bank φ. The wings give a force across the
path, n times the weight:

```
dv/dt = thrust − drag − g sin γ
dγ/dt = g (n cos φ − cos γ) / v
dψ/dt = −g n sin φ / (v cos γ)
```

With the stick left alone, n is whatever holds the path level, even in a
bank, so a steady bank turns at radius v²/(g tan φ); a test checks that
to 2 %. The stick asks for more or less. The most the wings can give grows
with v² and is exactly the weight at the stall speed. Ask for more and the
plane stalls: n is capped, the path sags, and the nose drops until the
speed returns. Drag has a part that grows with v² and a part, from making
lift, that grows with n²/v², so there is a best speed to cruise at.

**Touching down.** When the wheels reach the ground the game checks the
sink rate (at most 3.8 m/s), the bank and the slope. On the ground the
plane rolls, brakes and is pulled by gravity along the slope; lift-off
needs 90 km/h and the stick back.

**Wind and rising air.** The wind is weaker near the ground. Where it blows
up a slope the air has to rise with it: the vertical air speed is the wind
times the slope along it, from a smoothed copy of the map, fading with
height. On the lee side the air sinks. Out of fuel, the windward face of a
ridge is the only way up. View `3` paints it.

**Where the parcel lands.** A parcel leaves with the plane's velocity over
the ground and then falls with gravity and drag that grows with its speed
through the moving air. Every other tick the game drops an invisible copy
and runs it to the ground with the same steps the real one will take, up
to 2,400 of them. The ring is where the parcel lands if you let go now,
exactly; a test checks the real one lands on the same bit. Because the
ring is often below the view, the page also draws a **drop sight**: a
circle looking straight down at the landing point, heading up, read pixel
by pixel from the colour map.

**A fixed timestep** (`game.c`). The physics runs 120 ticks a second.
The page's frame time fills an accumulator; the leftover fraction is used
to draw the plane between its last two ticks.

## History

In 1980 Loren Carpenter showed a short film at SIGGRAPH, a flight over
mountains made by splitting triangles and nudging the new points at
random. In 1982 he, Fournier and Fussell published the method, and
diamond-square, the version on a square grid used here, followed in the
mid-80s. By 1985 flying games on 8-bit home computers were flying
through fractal mountains computed as they went. Drawing a landscape as a
height field, one screen column at a time, became famous in the early
1990s; Fjällpost pairs it with the 1980s terrain. The
[book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection tells the longer story.

## Files

| file | contents |
| --- | --- |
| `mathx.h` | sin, tan, atan2 and friends as polynomials, for a build without libc |
| `rng.h` | xorshift32 and position hashes |
| `terrain.c/h` | diamond-square, shaping, erosion, the strip and the huts, colour, shadows, mipmaps, rising air |
| `flight.c/h` | one tick of flying, rolling and landing; a falling parcel |
| `game.c/h` | fixed timestep, drops and deliveries, crashes, refuelling, dust and smoke |
| `render.c/h` | the height field, the sky and the sun, huts, hangar, smoke, the plane, its shadow, the ring |
| `wasm.c` | the exports, and `memset`/`memcpy` for a libc-free build |
| `test_core.c` | native tests: generator stages, erosion, the sites, shadows against marched rays, every pixel drawn once, turns, stalls, landings, take-offs, parcels and the exact ring, replay, an autopilot flying whole rounds |
| `index.html` | loader, keys, HUD, drop sight, minimap, sound, the generator's stages, the panel |
