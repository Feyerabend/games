# Games

New games built with the techniques of early video games, each one small
enough to read. They are not copies of the classics: the mechanics and the
methods are the inheritance, while the names, shapes and rules are new.
All ten are written in C and compiled to WebAssembly.

| game | technique |
| --- | --- |
| [Grind](grind/) | a ball game with no program: the board of logic chips simulated one pixel clock at a time; a ball made of two counters' coincidence, motion as a count run short once a frame, bounces as flip-flops, paddles as timers, seven-segment digits from beam-counter gates |
| [Snöborg](snoborg/) | a processor and a picture memory: an invented 1970s arcade board with a 1-bit bitmap, a hardware shift register and two interrupts a frame; snow, walls and craters kept only as bits and read back for collisions; the shifter against software shifting and pre-shifted tables |
| [Schakt](schakt/) | racing the beam: an invented machine with 128 bytes of RAM and no picture memory; the video chip simulated one colour clock at a time and the program charged cycle by cycle; an asymmetric playfield rewritten mid-line, a kernel in two copies for double buffering, one sprite repositioned for four zones |
| [Bogser](bogser/) | the vector beam: a display list of beam moves run by an invented vector generator, symbols as ROM subroutines, beam time against a 60 Hz refresh, phosphor that glows and fades; orbits under gravity and a towed chain of pods |
| [Trådrymd](tradrymd/) | wireframe 3D: hidden lines by back-face culling, orientation without trigonometry, near-plane clipping, a 3-torus sector from one seed |
| [Fjällpost](fjallpost/) | fractal flight: diamond-square terrain, thermal erosion, shadows from one sweep per row; a height field drawn column by column with mipmaps; wings, stalls and ridge lift; parcels whose landing spot is simulated ahead, exactly |
| [Kvarter](kvarter/) | isometric city simulation: a software rasterizer with the painter's algorithm and an ID buffer for picking; flood-filled power, commute by BFS, traffic as flow, pollution as diffusion; day and night |
| [Serpentin](serpentin/) | pseudo-3D racing: the road drawn row by row, bends from running sums, hills hidden by a one-number depth buffer; tyre grip and jumps in the road's own frame; a fixed timestep and a ghost replayed from one byte per tick |
| [Taklopp](taklopp/) | smooth-scrolling platformer: a ring of tiles in video memory where only the new column is painted, fine scroll, parallax and a dithered sky, palette cycling; sub-pixel physics with buffered jumps and coyote time; streets proven finishable by a search |
| [Stollgång](stollgang/) | roguelike: BSP rooms and cellular-automaton caves shown stage by stage, recursive shadowcasting, Dijkstra maps for chasing, fleeing and exploring |

[`https://feyerabend.github.io/games/index.html`](https://feyerabend.github.io/games/index.html)
opens *Small Machines*, the book about where these methods came from, in [`book/`](book/):
five chapters of history (before, the machines, society, Sweden, after),
ten on the technology, with figures to play with, and a timeline. It
opens from disk like the games. Also there is a EPUB version which contains
the same samples throughout, but not the games themselves: [`EPUB`](games-book.epub).
En version som passar Apple Books: [`EPUB`](small-machines.epub).

Every game opens by double-clicking its `index.html`; the compiled module
is checked in. `make` in a game's folder rebuilds it and the native tests.
