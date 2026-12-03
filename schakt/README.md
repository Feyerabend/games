# Schakt

A descent down a mine shaft. *Schakt* is Swedish for a shaft.

Steer the miner down a winding shaft, pick up the gems and keep off the rock
and the bats. The shaft falls faster the deeper you go. Three lives. Gems are
counted on the left of the screen, depth in tens of metres on the right.

Open `index.html` by double-clicking it. ← / → or A / D steer, ↓ or S falls
faster, Space starts. P pauses, . steps one frame, M mutes, ? hides the panel.
On a touch screen the left third steers left, the right third right and the
middle falls faster.

## What it is made of

The machine is invented, with the limits of a late-1970s home console: 128
bytes of RAM, no memory for a picture, and a video chip with a few registers
that it turns into colour at the moment the beam passes. The program has 76
processor cycles a line to write those registers in time. Schakt simulates
the chip one colour clock at a time (228 a line, 262 lines, 60 frames a
second) and charges every operation of the program the cycles its
instruction would take, so each write lands on the clock where it would land
on the machine.

- **The walls are 20 bits.** The playfield registers hold 4 + 8 + 8 bits for
  half the screen, each bit 4 pixels wide. The right half reads the same bits
  again, or mirrored.
- **Racing the beam.** A shaft with two different walls needs the right half
  different from the left. The program writes the left values in horizontal
  blanking, then waits until the beam has drawn the left half and writes the
  right values before it reaches them. Each register has a window of a few
  cycles.
- **74 of 76 cycles.** A cave line reads two sprite patterns through pointers,
  writes six playfield registers, fetches two bytes of the next row from the
  cartridge, counts and branches, and waits for the next line.
- **Two copies of the kernel.** A row of rock is six bytes and lasts four
  lines. The kernel draws from one six-byte buffer in RAM while it fills the
  other, and at each new row jumps to a second copy of itself with the buffers
  swapped, because a pointer would cost two cycles on every read.
- **One sprite, four objects.** The shaft is cut into four zones of 44 lines.
  At the top of each, a line is spent moving the second sprite: a loop of 5
  cycles a turn (15 pixels), a strobe, and on the next line a fine move of up
  to 8 pixels. Those two lines draw no rock, so the shaft has cracks, and the
  fine move blanks the first 8 pixels of its line.
- **Collisions are latches** in the chip, set when the miner's pixels meet the
  rock's or the object's, and read once a frame after the picture.
- **The rules** (steering, falling, collisions, score) run in vertical
  blanking and overscan, where a real program has thousands of cycles to
  spare. They are plain C and are not counted.
- **The shaft** is 3 KB of ROM: 512 rows of six pre-made playfield bytes, made
  from three slow waves and a little noise, so it repeats every 2,048 lines.

## The panel

- **The race**: the whole signal, blanking included, with every register
  write drawn on the colour clock where it landed, the time the processor was
  busy on each line, and the windows the right-half writes must hit.
- **The whole signal**: what made each pixel (rock, miner, object, the comb)
  and what each line of the frame was for.
- **Slowed down**: the frame drawn line by line, from 2 to 2,000 lines a
  second, over the one before.
- **One line, clock by clock**: the pixels, the cycles used, the windows and
  the writes of any line you click.
- **Cycles used** on every line of the frame, against the limit of 76.
- **All the RAM there is**: 89 bytes of 128, by name, lit when they change.
- **Experiments**: skip the mid-line writes and get a mirrored shaft; move the
  fetches before the right-half writes and they land late; add two
  instructions and every line runs into the next; stop moving the sprite and
  all four objects stand in one column.

## Files

| file | what it holds |
| --- | --- |
| `chip.h`, `chip.c` | the video chip: registers, playfield, sprites, positions, fine motion, collision latches, palette |
| `cart.h`, `cart.c` | the cartridge: the RAM, the ROM, the cycle-charged kernel and the rules |
| `wasm.c` | the boundary to the browser |
| `test_core.c` | native checks: timing, write windows, walls against the ROM, buffers, positioning, experiments, score, play, repeatability |
| `index.html` | the page, the views, the sound |

`make` builds `schakt.wasm`, `schakt.wasm.js` (the module as base64, so the
page works from disk) and `test_core`; `make test` runs the checks.

## History

The [book](https://feyerabend.github.io/games/) (in a local copy, [`../index.html`](../index.html)) at the top of the collection has the history, and
the method of each game in its own chapter.
