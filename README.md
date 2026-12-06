# XaoS in the terminal

[XaoS](https://github.com/xaos-project/XaoS) is a real-time fractal zoomer:
hold a mouse button and fly into the Mandelbrot set, smoothly and without
waiting for each picture to be drawn. This is XaoS 3.7 carried on by
[Asciiverse](https://github.com/theasciiverse) as a terminal-only XaoS,
with the new fractals, colouring and fixes of XaoS 4 brought over. It
draws in full colour through Notcurses, down to the terminal's own pixels
where it shows Sixel or Kitty graphics, or in ASCII art through AAlib,
XaoS's original text-mode driver. It runs on Linux, macOS and Windows
(where it draws through Notcurses alone).

XaoS is by Jan Hubicka, Thomas Marsh and the XaoS contributors (see
CREDITS.md), first released in 1996. AAlib is by Jan Hubicka, Kamil Toman
and others. Notcurses is by Nick Black and its contributors, ncurses by
Thomas E. Dickey and the Free Software Foundation. What changed here, and
why, is in PATCHES.md; upstream's own README is README.upstream.md.

## Playing

- **Left button**: hold to zoom in towards the pointer; drag to steer.
- **Right button**: hold to zoom out. **Middle button** (or both): drag to
  move. **Wheel**: zoom in or out at the pointer.
- **Arrow keys**: up and down change the zoom speed, left and right the
  number of iterations.
- **The menu bar** on the top row: click a title, or press **Esc**,
  **F10**, **Enter** or **Alt** and its letter. **t**: hide or show the bar.
  **h**: help. **a**: autopilot. **u**: undo.
- **m**: from the Mandelbrot set to the Julia set under the pointer, and
  back. **1** to **0**: the first ten fractal types (the rest are in the
  Fractal menu).
- **c** and **f**: outside and inside colouring. **p**: a random palette.
  **y**: colour cycling (left and right set its speed).
- **e**: filters. **n**: the next renderer, from the
  terminal's pixels through ever coarser blocks to AAlib's text art and
  round again. **q**: quit.

## Drawing

XaoS picks the finest way the terminal can draw: its pixels (Sixel or
Kitty graphics), else octants, sextants, quadrants or half blocks. Inside
tmux or GNU screen it keeps to character cells. View, Renderer, the first
item in View, holds every way it can draw, braille dots, plain ASCII and
AAlib's black and white text art among them, and n steps through them
while you fly. The command line chooses too:

```sh
xaos -blitter sextant     # auto, pixel, octant, sextant, quadrant, half, braille, ascii
xaos -driver aa           # ASCII art, as XaoS always drew in a terminal
```

The Help menu has animated tutorials: an introduction to fractals, the
fractal types, XaoS's features, and more, several in other languages too.

## Building

```sh
docker run --rm -v "$PWD":/src -w /src alpine:3.22 sh asciiverse/build.sh   # Linux, static
CC_ARCH=arm64 sh asciiverse/build.sh                                       # macOS
sh asciiverse/build.sh                                                     # Windows, in MSYS2 (UCRT64, CLANGARM64)
sh asciiverse/stage.sh                                                     # the archive, in stage/
```

## Licence

GPL-3.0-or-later as built (XaoS is GPL-2.0-or-later, see COPYING; it is
linked with AAlib, LGPL-2.0-or-later, see aalib/COPYING, GSL,
GPL-3.0-or-later, Notcurses, Apache-2.0, shipped as COPYING.notcurses,
libunistring, LGPL-3.0-or-later or GPL-2.0-or-later, and ncurses, under
its own MIT-style licence, shipped as COPYING.ncurses).
