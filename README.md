# Schmorph

A game for the Atari STE after the idea of Cybermorph on the Jaguar: fly a
ship that changes its shape with its speed over small polygon planets, fetch
the yellow pods, shoot what is in the way, and leave through the portal when
you have enough. The polygons are drawn by xope 2.0  (`xope.c`, `xope.h`, `xcblit.s`, `m68kmath.h` in `src/`).

It needs a blitter and a colour monitor: an STE or Mega STE, a Mega ST, or a
Falcon (tried in Hatari only). 512 KB is enough.

## Playing

| | Keyboard | Joystick (port 1) | Jaguar pad (STE port A) |
|---|---|---|---|
| Steer | arrows | stick | pad |
| Fire | Space | button | B |
| Faster / slower | left Shift or A / Control or Z | | A / C |
| Smart bomb | B or Alternate | | Option |
| Pause | P | | Pause |
| Give up; leave (title) | Esc | | |
| Swap up and down | I | | |

Forward on the stick dives. The speed stays where you leave it. The scanner
at the right has the pods in yellow, the portal in white, enemies in red and
vaults in grey, a pixel to a cell; ahead is up. The dark lines are mountains
and the light blue dots bridges and towers.

- **Mountains** are higher than the ship can fly. The gaps in the lines on
  the scanner are valleys: go through them, under or over the bridges.
- When the portal is open an **arrow** at the top shows the way to it, with
  the distance in cells; once it is in view the arrow points down at it.

- **Vaults**, the grey towers, have a pod in them: shoot them open.
- **Snatchers**, green, carry pods away: shoot them and the pod falls.
- **Towers** have a nest at the top that sends out a fighter every now and then
  from as far off as you can see it. Shoot the top off and that is over.
- Turrets, crawlers and fighters shoot. What you destroy may leave a box:
  green repairs the shields, yellow is another gun, red a bomb.
- Hills hurt, and so do bridges and towers. Level ground does not.

The later planets have more mountains and narrower valleys, and their enemies
fly faster and shoot more, in bursts and with faster shots.

There are two sectors of four planets, in any order within a sector. Leave
the title alone for the length of its tune, two minutes, and the game plays by
itself.

## What you need

- **The m68k-atari-elf toolchain**, from
  [m68k-atari-dev](https://github.com/hildenborg/m68k-atari-dev): gcc, newlib,
  the TOS library and the converter from ELF to PRG. Another m68k gcc won't do
  without the last two. Its README has the packages it needs on Linux, macOS
  and Windows; then

      git clone https://github.com/hildenborg/m68k-atari-dev.git
      cd m68k-atari-dev
      ./build.sh

  builds it (15 minutes or more) and installs it in
  `~/toolchain/m68k-atari-elf`, where the Makefile looks for it. If it is
  somewhere else: `make CROSS=/path/to/bin/m68k-atari-elf-`. The game has been
  built with gcc 16.2.0.
- **[Hatari](https://www.hatari-emu.org/)** for `make run` and `make profile`
  (used here: 2.6.1-devel), and a **TOS 2.06 image** for it. TOS is not free to
  pass on, so it is not included. The Makefile looks for
  `~/tos/tos206.img`; or `make run TOS=/path/to/image`.
- **gcc for the computer you build on**, for `make test`, and **Python 3.8** or
  later for `make profile`.

Only the toolchain is needed to build the game.

## Building

`make` (the m68k-atari-elf toolchain) builds
`build/SCHMORPH.PRG`; `make run` starts it in Hatari.

| | |
|---|---|
| `make test` | on the host, with xope's software model and the sanitizers: the demo's pilot has to clear every planet, all level ground has to be in reach below the ceiling, and a blind pilot must not get into or over a mountain; pictures and maps in `build/shots/` |
| `make pilot` | `SCHPILOT.PRG`: the pilot plays the whole campaign on the ST |
| `make route` | `SCHROUTE.PRG`, the benchmark: see below |
| `make profile` | runs the benchmark in Hatari and shows what the time went to |
| `make release` | `SCHMORPH.ZIP`: the game, the benchmark and `release/README.TXT`; needs `zip` |
| `make bench` | `SCHBENCH.PRG`: 300 frames of every planet, timed in VBLs; `make benches` a program per planet |

## How it works

- `world.c`: a planet is a 64 x 64 height map from a seed, and wraps round.
  Level ground costs no polygons. Mountain ranges go round the planet (three
  or more divide it) or are short; valleys are cut through them, and bridges
  put where a valley's sides are even. A structure is made of parts no larger
  than a cell, so the terrain's drawing order is right for them, too.
- `render.c`, `view.s`: the camera turns about the vertical axis only, so the
  corners of a row of cells are one addition apart. Cells are drawn far to
  near in an order that needs no sorting, objects right after their cell.
  Mountains beyond the last cells are an outline in one colour, made from
  their crests, that rises from the horizon. Enemies and towers are drawn up
  to 14 cells away, the terrain 7.
- xope is built with `EXACT=1` (its variant with exact edges), so
  polygons of any size fit where they share an edge. `make clean; make
  EXACT=0` uses its edge tables instead: 7% more VBLs per frame over the
  eight planets in `make bench`, and 150 KB more memory. The terrain has bit
  4 of `pocom` set for that build: there, small cells filled row by row would
  leave cracks against larger ones. With exact edges it makes no difference.
- `game.c`: the rules, 25 steps a second at any frame rate, and the pilot.
  The pilot finds its way with a flood over the cells below the ceiling.
- `hud.c`: the panel and Zyla.
- `sound.c`: YM2149 effects, and the title's tune: a plucked square
  wave bass, arpeggios, a lead with echo, and drums as DMA samples.
  Explosions are samples, too. A Mega ST has no DMA sound and gets YM drums
  and effects. `tools/mksmp.py` makes the samples (`samples.bin`).
- `hw_st.c`: interrupts, three screens, keyboard, joystick and pad.

## The benchmark

`SCHROUTE.PRG` flies the ship along a fixed route on NADIR for 30 seconds,
where much of the surface is in view, and prints how many frames were drawn. The
flight goes by the clock and not by frames: it is the same at any frame rate,
enemies included, and nothing can hurt or stop the ship. It runs on a real
STE too, and waits for a key at the end.

`make profile` runs it in Hatari (no window) with the profiler on, and divides
the time among polygons, 3D, the panel, the game's logic and so on. "Drawing
polygons" is all of xope, with clipping and the blitter's time; the panel's own
polygons count as the panel's. The route is in `route.c`, the division in
`tools/profile.py`. Compare frames only between builds with the same route.

## About the polygon drawing

The original polygon drawing routine was made by Mikael Hildenborg and used in the 1993 Atari STE demo: "Grotesque".  
The sources have been lost, but a compiled version of the polygon drawing routine "Xope" was released public domain.  
The "Xope" code was disassembled, cleaned up and simplified by using Claude AI.  
Some new ideas (and bugfixes) was also added with the help of Claude AI.  

