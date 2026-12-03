# Bogser

A tug in orbit. *Bogser* is Swedish for a tug.

Fly a small tug around a planet, hook drifting cargo pods onto your line and
tow them to the station. A longer chain is worth more (1, then 2 more, then
3 more for each pod), but it swings, pulls and drags. Rocks start to fall
from the second wave on. Three tugs.

Open `index.html` by double-clicking it. ← / → or A / D turn, ↑ or W fires
the engine, Space starts and lets go of the line. P pauses, . steps one
frame, M mutes, ? hides the panel. On a touch screen the left third turns
left, the right third right, and the middle fires the engine.

## What it is made of

The machine is invented, after the vector arcade games of 1979 to 1983.
There is no picture memory. Sixty times a second the processor writes a
*display list* (a short program of beam moves) into one of two buffers, and a
vector generator runs it, steering the electron beam across the tube in
straight lines. The phosphor glows where the beam has been and fades.

- **The display list** is 32-bit instructions: `VEC` (a line, lit or dark,
  relative to the beam), `ABS` (jump), `SCALE`, `JSR` and `RTS` (call a
  symbol in ROM), `DOT` (stand still and glow) and `HALT`. Each buffer holds
  256.
- **ROM symbols.** The letters and digits, the pods, the rocks, the planet
  and its craters, and the stars never change. They are subroutines, called
  with one word each. The tug, the station, the line and the sparks move and
  turn, so the processor writes them as fresh vectors every frame.
- **Beam time.** The beam travels 1 unit in 0.8 µs, lit or dark. Every
  instruction costs a fetch, and a jump costs time for the converters to
  settle. A refresh starts on a 60 Hz pulse. If the list takes longer than a
  sixtieth of a second, the next refresh waits for the following pulse and
  the picture is renewed only 30 times a second.
- **Drawing order.** Things are drawn nearest-first, so the dark travel
  between them is short.
- **The phosphor** stores the beam's energy and gives it off with a time
  constant of 1, 5 or 40 ms. Light is added up per display frame exactly, by
  integrating the exponential. A line drawn slowly is brighter, and a dot
  brightest of all.
- **The physics** is one law of gravity for everything. Orbits use
  semi-implicit Euler steps, which keep a circular orbit round. The line is a
  chain of links that can go slack but never stretch, solved a few times a
  tick. The tug weighs as much as four pods.

## The panel

- **The beam's path**: the list drawn as the beam goes, lit lines by what
  they belong to, and dark moves and jumps in red.
- **Slowed down**: 100 to 10,000 times slower. Watch the beam draw the list
  while the phosphor fades behind it.
- **The beam's time**: the last refresh, item by item in drawing order,
  against a sixtieth and two sixtieths of a second.
- **The display list**, decoded, word by word.
- **Experiments**:
  - draw things in the order they are stored;
  - copy the ROM symbols into the list instead of calling them (the buffer
    fills and the end of the picture is lost);
  - a beam half as fast;
  - 90 more stars;
  - a fast or slow phosphor;
  - the flicker at full strength.

## Files

| file | what it holds |
| --- | --- |
| `vg.h`, `vg.c` | the vector generator: instructions, timing, the refresh pulse; the phosphor |
| `game.h`, `game.c` | the ROM symbols, the rules, the display list built each frame |
| `wasm.c` | the boundary to the browser |
| `test_core.c` | native checks: encoding, timing, the generator, light and persistence, 30 Hz refresh, overflow, drawing order, orbits, the line, hooking, delivering, crashing, rocks, waves, repeatability |
| `index.html` | the page, the views, the sound |

`make` builds `bogser.wasm`, `bogser.wasm.js` (the module as base64, so the
page works from disk) and `test_core`; `make test` runs the checks.

## History

The [book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection has the history, and
the method of each game in its own chapter.
