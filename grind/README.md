# Grind

A ball game with no program. *Grind* is Swedish for a gate, and for a logic
gate.

Turn the paddle's knob and send the ball through a gap that wanders up and
down the wall on the far side. Three misses and the game is over; the gap
narrows and moves faster as you score. With two players, the second holds
the gap and scores when the first misses. First to nine.

Open `index.html` by double-clicking it. W / S, ↑ / ↓ or the mouse turn the
first knob; I / K or the right half of the screen the second. 1 and 2 start a
game, P pauses, M mutes, ? hides the panel.

## What it is made of

Arcade games of the early 1970s had no processor and no memory. They were
boards of logic chips: counters, gates, flip-flops and timers, wired so that
the right pixels turned white as the electron beam swept past. Grind is
simulated at that level, one pixel clock at a time, 7,136,880 clocks a second.
The C code keeps no record of where anything is; it holds the counters and
flip-flops a board would hold, and asks at each clock which signals are on.

- **The beam.** Two counters: 454 clocks a line, 262 lines a frame, 60 frames
  a second. Blanking, the walls and the court are gates on their outputs.
- **The ball** is a coincidence. It has two counters of its own, counting the
  same clocks and lines. Where both are below 6 the ball's signal is on: a
  6 × 6 square, wherever the beam happens to be.
- **Motion** is a count run short or long. Once a frame the ball's clock
  counter runs to 454 + dx instead of 454, and its line counter to 262 + dy.
  From then on it meets the beam dx clocks later, dy lines lower. Nothing adds
  dx to a position, because there is no position.
- **Bounces are flip-flops.** The ball's signal ANDed with each of the others
  (walls, paddle, gate, goal strip, miss strip) sets a flip-flop during the
  scan. In vertical blanking they are read and cleared: a wall flips dy, the
  paddle flips dx, the goal counts.
- **The paddle is a timer.** At the top of the field a one-shot starts; its
  delay is the knob. When it runs out, a small line counter turns the paddle
  on for 32 lines. The eighth of the paddle the ball first touches, bits 4–2
  of that counter, is latched and sets the new slope. The gap in the gate wall
  is the same circuit, with the wall drawn except while it is on.
- **The score** is decade counters, a seven-segment decoder and gates on the
  low bits of the beam counters that say where each segment lies.
- **The sounds** are bits of the line counter sent to the speaker: bit 4 for
  the paddle (491 Hz), bit 5 for a wall (246 Hz), bit 6 for a miss (123 Hz).
- **The serve** takes its height and angle from the low bits of a frame
  counter that never stops, as the boards did; there is no random number.

## The panel

- **Which signal lit each pixel**: walls, gate, paddle, ball and digits in
  their own colours.
- **The counters' windows**: the stripe where the ball's clock counter is below
  6 and the band where its line counter is, with the paddle's and gate's, so
  you can see each object appear where two windows cross.
- **The beam, slowed down**: from four clocks a frame to many lines; ahead of
  the beam the tube still shows the last frame, fading.
- **A logic analyser** on the line through the ball (or the line the beam is
  on): video out, the ball's two windows and their AND, the paddle's timer and
  column and their AND, the gate wall, the digits.
- **The board**: the beam and ball counters, the counts in progress, the motion,
  the two timers, the rally, and the flip-flops set last frame.

## Files

| file | what it holds |
| --- | --- |
| `machine.h`, `machine.c` | the board: counters, signals, collision flip-flops, the rules clocked in blanking |
| `render.h`, `render.c` | the tube: colours for the four views, the slowed beam |
| `wasm.c` | the boundary to the browser |
| `test_core.c` | native checks: timing, motion, bounces, paddle eighths, goals, misses, digits, repeatability |
| `index.html` | the page, the analyser, the sound |

`make` builds `grind.wasm`, `grind.wasm.js` (the module as base64, so the page
works from disk) and `test_core`; `make test` runs 148 checks.

## History

The [book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection has the history, and
the method of each game in its own chapter.
