# XaoS in the terminal

[XaoS](https://github.com/xaos-project/XaoS) is a real-time fractal zoomer:
hold a mouse button and fly into the Mandelbrot set, smoothly and without
waiting for each picture to be drawn. Thirty-eight fractals are built in, from
the Mandelbrot set to the Burning Ship, and you can type in your own;
five strange attractors glow beside them. The Mandelbrot set has no
floor: keep zooming and XaoS goes on, in real time, to magnifications
with hundreds of digits. This is XaoS carried on from its 3.7 release by
[Asciiverse](https://github.com/theasciiverse) as a terminal-only XaoS,
with the new fractals, colouring and fixes of XaoS 4 brought over and
much of its own; its versions go by year and month, from 2026.12. It
draws in full colour through Notcurses, down to the terminal's own pixels
where it shows Sixel or Kitty graphics, or in coloured blocks, braille
dots and ASCII characters where it does not. It runs on Linux, macOS
and Windows.

XaoS is by Jan Hubicka, Thomas Marsh and the XaoS contributors (see
CREDITS.md), first released in 1996. Notcurses is by Nick Black and its contributors, ncurses by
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
  Fractal menu). **[** and **]**: the power of Morphing power.
- **c** and **f**: outside and inside colouring. **p**: a random palette.
  **y**: colour cycling (left and right set its speed).
- **w**: the tour, a flight through famous places one after another
  until you press a key; the Places menu flies to any one of them.
  **l**: where you are (centre, zoom, iterations, fractal).
- **e**: filters. **n**: the next renderer, from the
  terminal's pixels through ever coarser blocks down to ASCII and round
  again. **q**: quit.

## Drawing

XaoS picks the finest way the terminal can draw: its pixels (Sixel or
Kitty graphics), else octants, sextants, quadrants or half blocks. Inside
tmux or GNU screen it keeps to character cells. View, Renderer, the first
item in View, holds every way it can draw, braille dots and plain ASCII
among them, and n steps through them
while you fly. The command line chooses too:

```sh
xaos -blitter sextant     # auto, pixel, octant, sextant, quadrant, half, braille, ascii
```

Zoom into the Mandelbrot set past where every ordinary zoomer turns to
blocks, around 10^-18, and XaoS switches to deep zoom without a seam:
one orbit worked out with hundreds of digits, every pixel following its
own small difference from it. It goes on to 10^-900 (10^-140 on Apple's M
chips and Windows on Arm, whose long double is plain double). Coordinates
(key l) shows how far you are, such as x 4.7e+57, and the centre with
every digit it takes; saved positions keep them all. Deep down, raise the
iterations with the arrow keys when the picture turns black.

Places, on the menu bar, flies to the sights everyone zooms to:
Seahorse and Elephant Valleys, a minibrot four hundred thousand times
down, Douady's rabbit, the Burning Ship's masts, Zircon Zity, the One Ring and more,
each in colours picked for it, and the Deep Dive, straight down to a
minibrot magnified 5 x 10^57 times. Tour flies through them all, a name
under each, and loops until a key brings you back to explore from
wherever it was.

Fractal, Attractors trades the zoomer for strange attractors: Clifford,
Peter de Jong, Svensson, Bedhead and Hopalong, an orbit of millions of
points piling up into veils of light in the colours of the palette.
Zoom into the cloud as into any fractal, set a, b, c and d by hand, ask
for a random beautiful one, or let Drift bend it slowly while you
watch; Back to the zoomer returns you to where you were.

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
linked with GSL,
GPL-3.0-or-later, Notcurses, Apache-2.0, shipped as COPYING.notcurses,
libunistring, LGPL-3.0-or-later or GPL-2.0-or-later, and ncurses, under
its own MIT-style licence, shipped as COPYING.ncurses).
