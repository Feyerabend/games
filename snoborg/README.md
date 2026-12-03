# Snöborg

A snowball fight between two forts. *Snöborg* is Swedish for a snow fort.

You stand behind your wall on the left, the computer behind its wall on the
right. Hold Space and let go to throw: the longer you hold, the farther the
ball flies. Crouch to duck behind the wall and to scoop snow from the ground
in front of you; twelve scoops make a ball, and you can carry five. Snowballs
blow craters in the walls, and the snow that keeps falling piles up and builds
them again. Three hits win a round. The computer gets better each round, and
from the second round the wind blows.

Open `index.html` by double-clicking it. ← / → or A / D walk, ↓ or S crouch
and scoop, Space throws (and starts). P pauses, . steps one frame, M mutes,
? hides the panel. On a touch screen the left and right thirds walk, the
middle throws, and the bottom of the middle crouches.

## What it is made of

The board is invented, after the arcade boards of 1975 to 1978 that first put
a processor and a picture memory in a game.

- **The picture is memory.** 256 × 224 pixels, one bit each, 32 bytes a
  line: 7 KB. The beam reads them as it sweeps, and there is nothing else on
  the screen. The snow, the walls and the craters exist only as these bits,
  and the game reads them back. A flake has landed when the bit below it is
  set. A snowball has hit something when the bits it is about to draw over
  are already set. Any snow in front of a player stops the player.
- **An 8-bit processor at 2 MHz**, 128 cycles a line, 262 lines a frame. The
  game is written in C, but every operation charges the cycles its
  instructions would take (a pixel 105, a sprite row of three bytes about
  170), so each write lands in memory at the time it would, and the beam
  reads each line at its own time.
- **The shift register.** A sprite drawn at a pixel that is not on a byte
  boundary must be shifted. The board has a shifter: write the amount, write
  two bytes, read the eight bits that straddle them, at the same cost for any
  shift. The panel can instead shift in software, 40 cycles a bit, or use
  eight shifted copies of every image in ROM.
- **Two interrupts a frame.** One comes when the beam reaches the middle
  line, and the program redraws what is in the top half, which the beam has
  just left. One comes at the bottom, and the program runs the rules and
  redraws the lower half. A request that comes while the processor is busy
  waits; a second one replaces it and is lost, and a lost bottom interrupt is
  a lost game tick.
- **Coloured film.** The monitor is black and white. Strips of colour on the
  glass make the score amber, your side warm, the other side cold and the
  ground green.

## The panel

- **The picture memory**: every byte, with those written this frame in the
  colour of the work that wrote them (rules, players, snowballs, flakes,
  score).
- **One frame of the processor's time**: the beam's two halves and the
  blanking, the two interrupts, and the processor's work between them, with
  late interrupts in red.
- **A sprite row by offset**: the cycles to draw a row 16 pixels wide at each
  pixel offset, with the shifter, in software and from tables.
- **Experiments**:
  - shift with the shifter, in software, or from eight shifted copies in ROM;
  - no middle interrupt: rub out and redraw everything at the bottom (the
    players flicker);
  - a snowstorm of 120 flakes;
  - take the coloured film off the glass.

## Files

| file | what it holds |
| --- | --- |
| `board.h`, `board.c` | the board: time, the beam reading memory, the interrupts, the shifter, and what drawing costs |
| `game.h`, `game.c` | the images, the rules, the computer player, the snow, and the two interrupt handlers |
| `wasm.c` | the boundary to the browser |
| `test_core.c` | native checks: the shifter against software and tables bit for bit, costs, the beam, lost and late interrupts, settling snow, craters, hits, walls that block, scooping, rounds, the budget in each mode, flicker without the middle interrupt, repeatability |
| `index.html` | the page, the views, the sound |

`make` builds `snoborg.wasm`, `snoborg.wasm.js` (the module as base64, so the
page works from disk) and `test_core`; `make test` runs the checks.

## History

The [book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection has the history, and
the method of each game in its own chapter.
