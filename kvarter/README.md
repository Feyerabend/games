# Kvarter

A city simulation in isometric 2.5D, written in C and compiled to
WebAssembly. *Kvarter* is Swedish for city blocks. A road leads into a
valley of terraced hills; you zone homes, commerce and industry, run power
to them, and the city grows, or doesn't, month by month. Day turns to night,
windows light up, cars follow the traffic and chimneys smoke.

The genre goes back to the late 1980s, and the isometric look a little
further, to arcade games that tilted the playfield. The game is new; what it
borrows is the view and the methods. The C code draws every pixel itself,
into a framebuffer, with no graphics library and no GPU. The page has a
panel that replays the drawing order, shows the buffer used for picking,
and lays each part of the simulation over the map.

```
        C core (no libc)                         browser
  ┌──────────────────────────────┐        ┌──────────────────────┐
  │ city.c    terrain, tools,    │ mouse, │ index.html           │
  │           the monthly sim    │ keys   │  tools, panel, HUD   │
  │ draw.c    isometric painter  │ ◀───── │                      │
  │ raster.c  spans, triangles,  │        │  ImageData over wasm │
  │           ID buffer          │ ─────▶ │  memory → canvas,    │
  │ anim.c    cars, smoke        │ pixels │  scaled crisp        │
  └──────────────────────────────┘        └──────────────────────┘
```

The framebuffer is 640 × 400 pixels, RGBA in the module's memory, which the
page wraps in an `ImageData` and puts on a canvas, scaled up without
smoothing. The module is about 36 KB.

## Play

Open `index.html`; a double-click is enough (the module is also embedded as
base64 in `kvarter.wasm.js`, because browsers will not `fetch()` from
`file://`).

Pick a tool on the left (or press its letter) and drag on the map: `B`
bulldoze, `R` road, `L` power line, `H` homes, `C` commerce, `I` industry,
`P` park, `O` power plant, `U` and `D` raise and lower land. Right-drag or
the arrow keys pan; `Q` and `E` rotate the view; space pauses; `0`–`7` pick
an overlay; `?` hides the panel. Hover over a tile for its numbers.

Homes need power, a road within two tiles, and work within reach by road.
At first the work is in the next town, down the road that leaves the
valley; later the city's own commerce and industry provide it. The three
bars at the top are demand for homes, commerce and industry.

## Build

```
make            # kvarter.wasm, kvarter.wasm.js, test_core
make test       # native tests
```

You need a clang that can target `wasm32` (Apple's can) and `wasm-ld`
(`brew install lld` or LLVM).

## The techniques

### Drawing

**Isometric projection** (`draw.c`). Map tile (i, j) lands at screen
x = 16(i − j), y = 8(i + j) − 6h: a grid of 2:1 diamonds, each lifted by its
height. Rotating the view in quarter turns changes only which map tile sits
at view position (i, j); the drawing code never knows.

**The painter's algorithm.** Tiles are drawn one diagonal at a time,
i + j = 0, 1, 2 …, from the back of the view to the front. Whatever is drawn
later covers what came before, so a tower hides the tiles behind it without
any depth buffer. Inside a tile the order is the same: cliff walls, ground,
then whatever stands on it. *Watch the painter* in the panel replays a frame
in that order.

**Spans, not triangles** (`raster.c`). A diamond is a stack of horizontal
runs, two pixels wider each row and then narrower. A wall below a diamond's
edge is a row of vertical runs whose top steps down one pixel every two
columns. Both are filled exactly with nothing but additions. Only roofs and
trees need a general triangle, filled with edge functions.

**Picking by ID buffer.** Next to every pixel the renderer writes the
number of the tile that drew it. The mouse simply reads that number back.
Working backward from screen to map would need every height on the way and
would still be wrong behind a tall building; the ID buffer is exact for
free (overlay `7` shows it).

**Culling.** A tile whose bounding box is off screen is skipped before
anything is drawn; usually about two thirds of the map.

**Day and night.** One light level shades every colour toward a dark blue;
lit windows, street lamps and headlights are left out of it and added on
top, the lamps as additive glows.

### Terrain

**Value noise** (`city.c`): random heights on a coarse lattice, smoothly
interpolated, four octaves added. Sorted into terraces, with the lowest
22 % as water.

**A slope limit.** Neighbouring tiles never differ by more than one level,
so a road can join any two. After generation, any tile more than one above
a neighbour is lowered, repeatedly, until nothing changes. Raising or
lowering land (`U`, `D`) pushes the neighbours along to keep the rule: a
breadth-first cascade that is planned in full and refused if it would
disturb anything built.

### The month

1. **Power** floods out from each plant, through roads, power lines, zones
   and parks. A connected network shares the capacity of its plants, given
   out in the order the flood reaches tiles, so when it runs short the far
   end goes dark first (overlay `1`).
2. **Commute** is a breadth-first search along the roads, from every road
   tile beside a workplace and from the roads that leave the map (overlay
   `5`).
3. **Traffic.** Every home's trips run downhill on the commute distances, and
   each road tile counts what passes (overlay `4`). The cars you see are
   only for show: about one for every twenty trips, choosing the busier way
   at junctions.
4. **Pollution** spreads like heat in a plate: each cell becomes a weighted
   average of itself and its four neighbours, a little decays, and trees,
   parks and water soak some up (overlay `2`).
5. **Land value** moves toward a target: higher ground, water and green
   nearby raise it, pollution lowers it (overlay `3`).
6. **Demand** for homes follows the jobs, inside the valley and out; demand
   for commerce and industry follows the residents. Taxes above 7 % weigh on
   all three.
7. **Growth.** Each zone tile that has power and a road weighs demand, land
   value, pollution and commute, and builds up or runs down a level.

## History

In 1982 arcade games tilted the playfield to a diagonal, showing the top
and two sides of everything with no 3D maths: the isometric view. In 1989
the city simulation arrived: a game with no goal and no end, where you
zone land, lay roads and power lines, and a city grows or decays by rules
of its own, month by month. Kvarter puts the two together, and draws its
isometric world with a software rasterizer rather than pre-drawn tiles,
which machines of the time could not afford. The
[book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection tells the longer story.

## Files

| file | contents |
| --- | --- |
| `rng.h` | xorshift32 and position hashes |
| `city.c/h` | terrain, slope limit, tools and terraforming, the monthly simulation |
| `raster.c/h` | the framebuffer and ID buffer; diamonds, walls, triangles, lines |
| `draw.c/h` | projection, rotation, the painter's loop, buildings, overlays, light |
| `anim.c/h` | cars following the traffic, smoke |
| `wasm.c` | the exports, and `memset`/`memcpy` for a libc-free build |
| `test_core.c` | native tests: slope rule, terraform cascades, a scripted town and its replay, brownout order, picking |
| `index.html` | loader, tools, mouse and keys, HUD, the panel |
