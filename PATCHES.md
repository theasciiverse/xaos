# Changes from upstream

This is a terminal-only continuation of [XaoS](https://github.com/xaos-project/XaoS)
3.7, maintained by Asciiverse. XaoS is the real-time fractal zoomer by Jan
Hubicka, Thomas Marsh and the XaoS contributors (CREDITS.md), first
released in 1996. A Notcurses driver of ours draws the fractal in colour;
it is the only driver.
Upstream is the `upstream` remote; the `asciiverse` branch starts from the
tag `release-3.7` (`1709b93`, 2019-05-11), the last release with the AAlib
driver, and carries features and fixes ported from XaoS 4.x up to 4.3.8
(2026-12-06), listed below. XaoS 4 itself is a Qt program.

`configure.ac` at that tag still says 3.6; the release is 3.7. From
2026.12 this XaoS has its own versions, by year and month
(`asciiverse/include/xaos/version.h`), so it is never taken for
upstream's 4.x and still sorts above it in package managers; a second
release in a month adds a number (2026.12.1). Before that it was
released as v3.7-av.1 to v3.7-av.14.

## Ported from XaoS 4.x

XaoS 4 moved the engine from C to C++, so each change is ported by hand,
one commit each under its upstream author, naming the upstream commit.
`release-4.3.8` is merged with `-s ours` to mark everything up to it as
reviewed; the Qt interface, its dialogs, threads, OpenGL, mobile, web and
Windows builds have nothing to port here.

- New fractal Clock, in More formulae (`9ca9865`).
- New fractal Sierpinski Carpet 4, in More formulae (`a21b3a7`).
- Formula names spelled out, and Octal renamed Octo; files that say
  `'octal` still load (`2b29a0d`, examples and tutorials `ad236f1`).
- New outcoloring mode smooth log (`d80e5eb`, `d30585a`, `9dd4eae`), as
  mode 11 here so files saved with True-color (mode 10) still load.
- Smooth log tutorial, with its German and English texts (`278d125`,
  `4108866`, `7766212`).
- Buffer overflow in new file names fixed (`39538c4`, `bc6ebf6`,
  `f9b2a3a`, `0a236df`).
- Rendered animations: links to repeated frames work in a subfolder
  (`f3d0b58`).
- Tutorial: the Mandelbrot formula is z=z^2+c (`ee86272`).
- User formulas: `n`, the number of iterations done so far (`88f0453`,
  `b8960a2`).
- Tutorial: What's new in 4.0?, without its Qt sentence (`78efb6a`).
- User formulas: the Burning Ship by default, and a formula that does not
  parse keeps the last one (`8169c21`, `14d60dd`).
- Lambda and the user formula start centred on their fractal (`339a0bd`).
- Spidron Hornflake draws again (`f1d5464`).
- Cat's Eye draws again instead of an empty circle (`2a8db44`).
- Typos in messages (`6df9acc`).
- Position files say `-loadpos`, the option that opens them (`2e84065`).
- Tutorial: XaoS's current web address (`67faf3b`).
- Examples README: current names and addresses (`bcbc372`, `07b7bf8`).
- New examples by Rezocrypt (`bb64c0f`, `70911a3`) and Adam Majewski
  (`f654f04`).
- A mistyped option prints the error and a pointer to `-help`, not the
  whole help text (`c2bd042`).
- An on/off value that is neither no longer reports an unknown parameter
  type (`477345f`).

## AAlib, dropped

XaoS's original text driver drew with AAlib, kept in `aalib/` (1.4rc5 with
Debian's patches and fixes of ours) up to v3.7-av.6. Switching to it from
Notcurses left the terminal in Notcurses' modes (the kitty keyboard
protocol among them), so keys arrived as escape codes it could not read
and their digits chose fractals. Rather than keep two terminal libraries
in step, it is gone: `aalib/`, `src/ui/ui-drv/aa/`, the Text art entry in
View, Renderer, `-driver aa`, `tools/update` (which needed it) and
COPYING.AAlib. Its history stays in git (`aalib/debian/1.4p5-51.1` and
before).

## Notcurses, built from its release

[Notcurses](https://github.com/dankamongmen/notcurses), the TUI and
terminal graphics library by Nick Black and its contributors, draws the
colour driver. `asciiverse/build.sh` clones the release **v3.0.18**
(2026-12-05, commit `9a508f418cd4f45327acb8e2a5fdc4708476f24b`, checked)
and compiles only notcurses-core (`src/lib/`, `src/compat/`) with `cc`,
with `asciiverse/include/notcurses/version.h` and
`builddef.h` in place of what its CMake writes. That matches CMake's
`-DUSE_MULTIMEDIA=none -DUSE_DEFLATE=off -DUSE_CXX=off -DUSE_GPM=off
-DUSE_QRCODEGEN=off`, static: no image or video decoding (XaoS hands it
pixels), zlib for Kitty graphics, and none of its programs.

Three patches of ours, in `asciiverse/patches/`. `notcurses-tmux-replies.patch`:

- **It starts inside tmux 3.6.** Notcurses waits at start for the
  terminal's answer to its Device Attributes query, but its table of
  replies had `?1;2c` and the XTSMGRAPHICS answers `?1;3;0S` only as
  fixed strings, and those shadow the general patterns in its input
  automaton. tmux 3.6, built with Sixel, answers `?1;2;4c`,
  `?1;3;256S` and `?1;3;1024S`, so notcurses hung for good, and the
  unmatched answers would have been replayed as key presses. Added
  `[?1;2;\Dc` (read as attributes, so tmux's Sixel is seen) and made the
  two `;3;0S` entries take any number.

`notcurses-ghostty-bottom-row.patch`:

- **Pictures reach the bottom row in Ghostty.** With Kitty graphics
  notcurses keeps images off the last row, for terminals that scroll
  when an image touches it. Ghostty honours C=1 (place the image without
  moving the cursor), as notcurses uses, so the reservation is dropped
  there and the fractal fills the whole window.

`notcurses-mouse-outside.patch`:

- **The mouse outside the window no longer types keys.** Notcurses asks
  for pixel mouse reports (mode 1016) where the terminal has them, as
  Ghostty does, and Ghostty reports a drag past the window's top or left
  edge, and every release wherever it happens, at negative positions.
  Notcurses' input automaton took only digits there, so such a report fell
  apart into key presses: a menu opened on the escape, digits and capitals
  chose formulas (the final `M` of a report is the Koch snowflake's key),
  `m` toggled Mandelbrot mode. Signed coordinates are read now, and a
  position outside the window goes to its nearest edge instead of being
  dropped, so a release there still lets go of the button.

## Code

- **The fractal in colour: a Notcurses driver**, `src/ui/ui-drv/nc/ui_nc.c`,
  the one driver. XaoS renders a truecolor image as large as the blitter's
  cells hold (1x2 pixels per cell for half blocks, 2x2 quadrants, 2x3
  sextants, 2x4 octants and braille, 1x1 ASCII, and the cell's real
  pixels, at most 1024x768 in all, for Sixel and Kitty graphics), and
  notcurses draws it. The best blitter the terminal has is the default,
  but character cells inside tmux and GNU screen, where pixels depend on
  the terminal outside; View, Renderer and `-blitter` choose another.
  Messages and status text go through XaoS's text-mode path (the AALIB
  flag): the driver's image_driver hooks take the text into a grid of
  cells drawn on a plane above the picture, light text on the picture
  under it, darkened, so it reads on any fractal. Menus, dialogs and help
  have their own plane (below). Text is UTF-8, as the
  catalogs are. Keys, mouse buttons, motion with no button held (mode
  1003, for the menu bar and fast Julia; in pixels where the terminal
  reports them, mode 1016), resize; arrow keys are held
  until released where the terminal reports releases (the kitty keyboard
  protocol), and pulse (a press and release in one) elsewhere. Ctrl+C quits; the
  terminal is restored on any exit, SIGTERM included. Where `$TERM` has
  no terminfo entry it carries on as `xterm-256color`.
- **Menus, dialogs, a file picker and help of its own**,
  `src/ui/ui-drv/nc/nc_gui.c`, a `gui_driver` for the notcurses driver,
  as XaoS's GTK and Windows drivers have. Before, XaoS drew its text-mode
  menus into the picture itself, so in pixel mode they came out as boxes
  of mismatched cells with letters missing ("Files", "Filterse"). Now
  everything is drawn on a notcurses
  plane above the picture, the same in every blitter, and gone when
  closed:
  - a menu bar and menus with a letter underlined to choose by,
    dropdowns with rounded borders and a shadow, check and radio marks,
    XaoS's keys on the right, submenus that open to whichever side has
    room, and lists longer than the screen that scroll; arrow keys,
    Home, End, Page Up and Down, Enter, Esc (one level at a time), the
    underlined letters, Alt+letter for a title, XaoS's own key for an
    item, and F1 or ? for the item's help; with the mouse: hover,
    click, or press on a title and release on an item;
  - dialogs with entry fields (Ctrl+A, E, U, K, W, Delete, Backspace),
    choice lists, on/off switches, two-number coordinates, OK and
    Cancel, Tab and Shift+Tab, Enter for OK, Esc to cancel, F1 for
    help, all of it by mouse too; saving over a file asks first;
  - a file picker for Open, Save and the rest: folders first, then the
    files of the dialog's kind, a name field, double-click to open,
    Backspace or Left for the folder above;
  - help in a box up to 88 columns wide with a scroll bar: Tab steps
    through the links, Enter follows one, Backspace goes back, m opens
    the contents, Esc closes; with the mouse: click a link, roll the
    wheel, drag the scroll bar, use Back, Main and Close; tutorial links
    play the tutorial;
  - a row of key hints at the bottom while a menu or dialog is open.

  The menu bar stays on the top row and the picture takes the rows below
  it, so the bar never covers the fractal and the picture's top row can
  be zoomed into like any other. A click on a title opens it, and moving
  along the bar while a menu is open switches menus; Esc, F10, Enter or
  Alt and a title's letter open it from the keyboard. View, Menu bar
  (key t, free in XaoS's key list) hides it for the picture on the whole
  terminal; the keys above still bring the menus up, over the picture,
  until they close. The choice holds for the session. Shadows are one
  cell to the right and one row below.
- **View, Renderer: every way to draw, in one menu.** The choice was
  split over two submenus at the bottom of View, Blitter (Notcurses'
  jargon) and Driver (notcurses or aa). Renderer is now the first item
  in View, with plain names: Best available (which says what it chose,
  "Best available: octants"), Pixels (Kitty or Sixel graphics), Octants,
  Sextants, Quadrants, Half blocks, Braille dots and ASCII characters
  (`src/ui/ui.c` owns the menu, `ui_nc.c` the blitters). A radio mark
  shows the one in use, Next renderer (key n, free: r is Recalculate
  and the capitals choose fractals) steps round them all, and a message says what is drawing
  ("Renderer: half blocks"), or what notcurses used instead where the
  terminal lacks the one asked for ("Pixels not supported here: using
  octants"). Driver and Blitter are hidden from the menu but kept as
  commands, with `-driver` and `-blitter`.
  `menu_insertfirst` (`src/util/xmenu.c`) puts an item at the top of its
  menu. Help: the Renderer page, in View's help.
- **The mouse, as in XaoS 4.** The wheel zooms towards the pointer (each
  notch holds the zoom button for 260 ms, up to 900 ms when rolled
  quickly, about 1.2 times a notch). The point under the pointer is the
  zoom point in every blitter, to the pixel where the terminal reports
  pixel positions, not the corner of the cell it is in. A click that
  opens, closes or chooses in a menu or dialog never reaches the
  picture, so it cannot start a zoom, and the button stays out of
  XaoS's sight until it is released.
- **Pixel pictures use the whole terminal.** Kitty graphics are kept off
  the bottom row by notcurses (so an image does not scroll the screen);
  the driver sizes the picture to the rows notcurses can draw, and under
  Ghostty, which does not scroll for images placed with C=1, the patch
  above gives it the bottom row as well.
- **No warning printed into the screen.** Loading a catalog with a line
  over 40 characters printed "Warning - too long text" to stderr, which
  in a terminal driver lands in the middle of the picture; it is only
  printed in debug builds now.
- **Every filter works in the binary.** `src/include/config.h` turns on
  the image formats per driver, and with only AAlib built in XaoS had no
  16-bit images, so the filters that render iteration counts into one
  (edge detection and 3D) drew a single flat colour: 3D was blank and
  edge2 all white. The notcurses driver now asks for every format the X11
  driver does (truecolor, 16 and 24 bit, fixed colour, bitmaps), and
  takes its pixels in
  XaoS's usual 0xRRGGBB, turned into RGBA for notcurses at each frame.
- **grlib's text cells can be any size.** Its AAIMAGE path took them as
  2x2 image pixels, as AAlib's were; `aa_cellw` and `aa_cellh` say how
  many, for the notcurses blitters.
- **q quits again.** 3.7 removed Quit's key when the Qt driver got its own
  shortcut (`a3223b3`), which left the text driver without one. Reverted:
  q gives Exit now / Not yet, as in 3.6.
- **The built-in help is back.** 3.7 replaced it with a link to the wiki
  (`91c07cb`) and made the help window's buttons run `xdg-open`
  (`e7a7173`). `help/xaos.hlp` is restored from before `91c07cb` and
  `e7a7173` is reverted, so h opens the full help again, with OK, Back and
  Main, and every menu item's help works.
- **User formulas build with current compilers.** 3.7 updated the formula
  parser (sffe), whose function table calls each function with a second
  `payload` argument, but the GSL versions kept one argument; calling them
  through the two-argument pointer is undefined behaviour, and GCC 14
  refuses it. They take (and ignore) the payload now.
- **Named palettes.** Fractal, Palette, Named palettes: Ember, Ice,
  Nebula, Ocean, Gold, Forest, Sunset, Magma and Viridis, nine gradients
  picked by hand beside the random ones, each drawn beside its name in the
  menu. Each is a closed loop of colour stops through a Catmull-Rom
  spline, repeated about every 32 palette entries, so plain iteration
  colouring shows the whole gradient at any iteration count, and colour
  cycling has no seam (Magma and Viridis, matplotlib's perceptual maps, go
  up and back down). Next named palette is key g (free: the capitals are
  formula keys). Position files and animations save them as
  `(namedpalette 'ember 0)`, a new command, so `(palette ...)` keeps its
  meaning and old files load as before. `src/filter/palette.c`
  (`mknamedpalette`), `uih_namedpalette`; New (`initstate`) now forgets a
  random or named palette when it saves, where it used to write the old
  one again. Help: Named palettes, in Palette's help.
- **Colour cycling works on a true-colour picture.** y and Y gave
  "Initialization of color cycling failed. Try to enable palette emulation
  filter", which is every picture here (notcurses draws in true colour);
  they now switch the palette emulator on and start cycling.
- **Lit relief, a new outside colouring mode** (Fractal, Outcoloring
  mode, Lit relief; `(outcoloring 12)`). The set looks embossed, lit from
  the upper left of the screen (turned with the picture): the loop
  follows the derivative dz along with z, and z/dz, the direction the
  potential slopes in, is lit by a light above the plane (normal-map
  shading); the colour under the light is the smooth colouring's. For
  the Mandelbrot set and its Julia sets, the powers 3, 4, 5, 6 and 9, and
  the three Barnsleys; other formulas are drawn smooth, with a message
  ("Lit relief is not available for this formula: drawn smooth"), and
  the file keeps mode 12. With 256 colours (the palette emulator) the
  light picks from the start of the palette. Mode 12, after smooth log,
  so every older number keeps its meaning; no symmetry and no boundary
  tracing for it. `src/engine/looks.c` and `lookshlp.c`, included from
  `formulas.c`; `looks_calculate` gives `set_fractalc` the loop. Mode
  numbers past the end are clamped to the last one (they went one over).
  Help: Lit relief, after Outside coloring mode.
- **Orbit traps and stripe average, new outside and inside colouring
  modes** (Outcoloring mode and Incoloring mode, after a line: Point trap,
  Cross trap, Stripe average). The point trap colours by how close the
  orbit came to 0, the cross trap by how close it came to the axes (both
  on a log scale, so the bands get finer towards the trap); the stripe
  average is Jussi Härkönen's (2007): the mean of 0.5 + 0.5 sin(5 arg z)
  over the orbit, blended between the means with and without the last
  point by how far it went past the escape radius, the orbit followed on
  to |z|^2 = 1e10 for that. Outside modes 13, 14 and 15, inside 11, 12
  and 13, all after the existing numbers, so saved files keep their
  meaning. They work for every formula: `docalc.c` makes one more loop
  per formula (`ORBIT`, e.g. `mand_orbit`) from the formula's own
  iteration, handing each point to `orbit_step`, and colours the modes
  XaoS had exactly as before when only one side uses ours. Inside, with
  the old modes, an orbit found periodic stops early, as the periodicity
  check would. No symmetry for the new modes. Help: Orbit traps and
  Stripe average, after Lit relief.
- **Inside colouring by period, a new inside mode** (Incoloring mode,
  Period; `(incoloring 14)`). Each bulb is coloured by the period of its
  attracting cycle, stepping through the palette by the golden ratio of a
  named palette's loop (the main cardioid half way round, where they are
  brightest), and in true colour shaded by the cycle's multiplier, so the
  bulbs look domed. XaoS's own periodicity check (`PERI` in `docalc.c`)
  only says "periodic" and is off whenever an inside mode is chosen, so
  the orbit loop of the traps does it: Brent's method (the orbit saved at
  iterations 1, 2, 4, 8, ...), then the shortest return among the last 64
  points, since a match can come at a multiple of the period while the
  orbit is still circling in; the ratio of the last two returns is the
  multiplier. Orbits not settled by the last iteration stay black. Every
  formula; the plain inside's symmetry. Help: Inside coloring by period.
- **View, Smooth edges.** XaoS's Antialiasing filter (`src/engine/anti.c`)
  already does what anti-aliasing for still frames should: it computes
  the picture at 4x4 its size and averages each pixel's 16 values (2x2
  and 4 values once the picture passes about 350x350 pixels, a 1997
  memory limit), for every renderer, Pixels included, and for Save image,
  which saves the screen's picture; `-render ... -antialiasing` and
  Render animation use the same filter at any size. It cures the single
  bright pixels along the set's edge. It was only in Filters, as
  Antialiasing; View now has Smooth edges beside Renderer, a checkbox for
  the same filter, with a message when switched. The help said four
  values for every picture; it now says what the filter does, and where.
- **XaoS starts glowing.** The first picture used the default palette
  and plain iteration colouring, flat steps of purple. XaoS now starts,
  and File, New starts again, with the Ember palette and smooth outside
  colouring (`uih_startlook`, before the configuration file and the
  command line, so both can change it). `(initstate)`, which every
  example and tutorial begins with (the tutorials through `head.xhf`),
  keeps the classic defaults, so they look as they were made: all 36
  tutorials render frame for frame as in v3.7-av.6 (sampled at 2 frames
  a second), and 172 of the 173 example positions to the pixel. The
  173rd, Hubicka's `spiral.xpf`, says `(cycling #t)`, which used to fail
  on true colour and stop the render; it now cycles, as written. New is
  a menu item of its own, `(newstart)` (not `new`, the name of the
  "What's new?" tutorials); Reset to defaults (`initstate`) stays a
  command. Help: in Reset to defaults.
- **`-renderimage truecolor` works.** It stopped with "Unknown image
  type:truecolor", the error meant for anything else; true colour was the
  default anyway.
- **The Burning Ship family, four new fractals** (Fractal, More formulae:
  Burning Ship, Celtic, Buffalo, Perpendicular Burning Ship; `(formula
  'burningship)`, `'celtic`, `'buffalo`, `'perpship`). The Mandelbrot
  formula folded with absolute values, as Kalles Fraktaler defines them:
  Michelitsch and Rössler's Burning Ship (1992) folds both parts of z
  before squaring, Celtic the real part after squaring, Buffalo both parts
  after, and the Perpendicular Burning Ship only the imaginary part
  before. Each has its Julia sets (m), smooth colouring, periodicity
  checking, fast Julia, the orbit modes, and lit relief, which follows the
  whole Jacobian, since the folds have no complex derivative. XaoS's
  imaginary axis points down the screen, so the ship sails upright, as in
  the pictures everyone knows. They come after User defined, so every
  older formula keeps its number. The capital keys for formulas 11 and on
  now stop at X, before Y (Reversed color cycling) and the punctuation
  and lower-case keys past Z: Burning Ship is W, Celtic X, the rest have
  no key. Octo left `CUSTOMSAVEZMAG` defined for every later formula; the
  new ones undefine it. Help: Burning Ship, after Magnet.
- **Lyapunov, a new fractal** (Fractal, More formulae, Lyapunov; `(formula
  'lyapunov)`): Mario Markus's fractals of the late 1980s. The pixel (a, b)
  drives the logistic map x = r x (1 - x) from x = 0.5, r taking a or b by
  the letters of a sequence, and the picture is the map's Lyapunov
  exponent over as many steps as the iteration count, after a quarter as
  many to settle. It is not an escape-time fractal, so it has a
  calculation function of its own in `formulas.c` (`lyapunov_calc`) in
  place of the `docalc.c` loops; the engine only asks a formula's
  function for a pixel, so zooming, solid guessing and the filters work as
  for any formula. Negative exponents (stable) take the palette, dark at
  the edge of chaos and brighter the more stable (with Gold, the classic
  look); positive ones (chaos) are dark blue fading to black, or the
  inside colour on a 256-colour palette. A log is taken every 16 steps,
  not every step: at 170 iterations a pixel takes about 0.6 µs here, ten
  times the Mandelbrot set's whole view (which has its inside guessed),
  under 10 ms for a full screen of half blocks, and zooming computes only
  the new pixels, so it flies like any other formula. Fractal,
  Lyapunov sequence picks AB, AABAB, BBBBBBAAAAAA (Zircon Zity), AABB or
  ABBBB, or takes your own of up to 32 letters, and switches to the
  fractal; `(lyapseq "AABAB")` in files, which save it, and Reset to
  defaults sets AB. The sequence lives in the fractal context, so undo
  and recorded animations keep it. Both registration tables in
  `src/ui-hlp/menu.c` (menu items, 250, and dialog lines, 150) now stop
  XaoS with a message if they are ever overfilled. Help: Lyapunov.
- **Nova, a new fractal** (Fractal, More formulae, Nova; `(formula
  'nova)`): Paul Derbyshire's Nova (mid 1990s), Newton's method for
  z^3 = 1 with c added at each step, z = z - (z^3 - 1)/(3 z^2) + c (R = 1),
  in the Mandelbrot-style form started at the critical point z = 1, and
  its Julia sets (m). Like Newton it converges instead of escaping: the
  loop runs while a step still moves z by more than 1e-3, Newton's own
  test, and points that never settle are the inside. XaoS's Newton in
  Julia mode already ran this step with c at the pixel and z starting at
  the seed, which its help calls Julia-like sets "sometimes called Nova
  formulae"; this is the Nova proper, from z = 1, with its own Julia
  sets. The orbit
  modes work; no smooth colouring or lit relief, which assume escape.
  Help: Nova.
- **Morphing power, a new fractal** (Fractal, More formulae, Morphing
  power; `(formula 'morph)`): z = z^d + c with a real power d from 1.5 to
  8 in tenths (2.5 to start), changed while you watch: ] and [ raise and
  lower it by a tenth while it is shown (both keys were free), and
  Fractal, Morphing power sets any value and switches to it. A whole d is
  multiplied out; any other is raised in polar form, |z|^d at d arg z,
  which tears the set along the negative real axis as every real-power
  Mandelbrot set does. `(morphpower 3.7)` in files, which save it, Reset
  to defaults sets 2.5, and it lives in the fractal context like the
  Lyapunov sequence. Julia sets, smooth colouring, periodicity checking,
  boundary tracing, the orbit modes, and lit relief, with dz carried as
  d z^(d-1) dz in the same polar form. Help: Morphing power.
- **Saved user formulas keep their formula.** Saving wrote `usrform` and
  `usrformInit` only when the formula was number 24, which is
  Mandelbrot^9 (User defined is 31), so a saved user formula came back as
  the default one, and a saved Mandelbrot^9 carried the user formula
  along. It now asks the formula itself (`SFFE_FRACTAL`,
  `src/ui-hlp/save.c`).
- **Places, and a tour.** A new menu on the bar, Places, holds thirteen
  of the sights every fractal explorer knows, and XaoS flies to each from
  the whole fractal, its name below the picture on the way: Seahorse,
  Elephant, Triple Spiral and Scepter Valleys, a minibrot of period 39
  four hundred thousand times down the seahorse spiral, the Bulb Garden
  (inside coloured by period), Douady's Rabbit and Julia Island (Julia
  sets that grow out of a circle as their seed moves), the Burning Ship's
  Masts, the Perpendicular Ship, Buffalo Forest, Zircon Zity and Nova.
  Each is set in its own named palette and colouring (Ice and smooth,
  Gold and lit relief, Sunset and stripe average, Ember and period, ...),
  so the place arrives looking its best and is yours to explore on.
  Tour (key w, free) flies through them all, a few seconds at each and
  back out to the whole fractal between them, and starts again until a
  key is pressed; that key does nothing else, and the picture stays where
  the tour was.
  XaoS's own animation language does the flying: each place is a short
  animation file in a new folder, `places/`, beside `tutorial/`
  (`(morphview ...)` for a dive, `(morphjulia ...)` for a Julia set, the
  name by `(text ...)`), and the tour is `places/tour.xaf`, which
  `(load ...)`s them in turn. `xio_getplace` (`src/util/xstdio.c`) finds
  the folder where `xio_gettutorial` finds `tutorial/`, the binary's own
  folder first, which Windows reports through `GetModuleFileName`. The
  replay starts over when the tour reaches its end (`loopname` in the play
  context, `src/ui-hlp/play.c`), and the notcurses driver hands any key
  to `ui_tourkey` before the menus get it, unless a menu or dialog is
  open. Places is on the bar during replays as well, so another place can
  be picked mid-flight; the places' items are their own table
  (`placeitems`, `src/ui-hlp/menu.c`), so the fixed menu table gains only
  the two Places titles (223 of 250). `asciiverse/stage.sh`,
  `asciiverse/nfpm.yaml` and the Windows zip ship `places/`, and the
  Windows smoke test renders a place from it. Help: Places and Tour.
- **View, Coordinates: where you are.** The Ministatus (key l) was a line
  across the top of the picture reading "zoomed 384.62 times (2.6E)
  34.50 frames/sec  10 1 1 1000", coloring and plane numbers counted from
  1, written after each frame and so always a frame late. It is now
  Coordinates, one line at the top left over the picture, drawn as XaoS's
  messages are: the fractal's name, the centre of the view as re + im i,
  the magnification from the fractal's first view ("x 384.6", "x 3.2e+07")
  and the iteration count, plus the seed in Julia mode, worked out from
  the view each time it is drawn. The centre has four digits more than
  the zoom has decades, up to 17, so a spot read off it can be typed into
  Fractal, View to come back. The frame rate went to the Status (key /),
  beside the screen size, so nothing is lost; the coloring numbers are in
  the Status by name already. `(ministatus #t)` keeps its name.
  `src/ui/ui.c`. Help: Coordinates.

- **Strange attractors: Clifford, Peter de Jong, Svensson, Bedhead and
  Hopalong.** Five maps of the plane, x and y fed back through a few sines
  or square roots with parameters a, b, c and d, drawn as glowing clouds
  of where the orbit goes: millions of points counted per pixel, the
  counts tone-mapped on a log scale (the densest few pixels brightest,
  with a gamma), and coloured through the named palette (Ember, Ice,
  Nebula, ...; other palettes through their colours in turn). They are
  formulas in the table like any fractal, marked by a new flag
  (`ATTRACTOR`, `src/include/attractor.h`), and the zooming engine's
  filter hands the whole picture to `attractor_doit`
  (`src/engine/attractor.c`) instead of calculating pixel by pixel
  (`do_fractal`, `src/engine/zoom.c`). So the view, mouse zoom and pan
  (which count afresh the window in sight), Fractal, View, undo, position
  files, `morphview` flights, rotation, the filters, Coordinates and every
  renderer work on them unchanged. A filter of its own was the other way:
  it would have had the fractal still calculated beneath it, and shared
  the zoomer's view, so leaving would not have found the zoomer as it
  was. Live, points are counted for 22 ms a frame and the cloud builds up
  until about twice the iteration count of points has landed per pixel in
  sight (or eight times that made in all, for views that see little of
  the attractor), then it rests at no CPU; renders count it all at once.
  Fractal, Attractors holds the five, then Parameters (a dialog with a,
  b, c, d), Random beautiful attractor (random parameters until one is
  chaotic, a positive Lyapunov exponent, and spread well over its square,
  rounded to two decimals), Drift (the parameters wander slowly round
  where they were, the cloud fading and building as it goes) and Back to
  the zoomer, which loads the position saved on the way in, as undo does.
  Entering an attractor fits the view to it (the orbit's extent, trimmed
  of stragglers). The Julia switch says an attractor has none.
  Coordinates shows a, b, c, d in place of iterations. Position files
  gain `(attractor a b c d)` and `(attrdrift #t)`, written only for an
  attractor, so other files save as before; a render of a drifting
  attractor ends with its animation. Places gains six: Clifford's Veils,
  De Jong's Bell, The One Ring, Bedhead, Hopalong Quilt and Drifting
  Silk, and the tour flies to them between the others. Help: one page for
  the menu, one for each attractor, one for each command. The Windows
  smoke test renders The One Ring and Drifting Silk. The menu table holds
  224 of 250 (the Attractors submenu title; its items are a table of
  their own, `attritems`, `src/ui-hlp/menu.c`). Tutorials, examples and
  the other places render the same as before, frame for frame.

- **Deep zoom for the Mandelbrot set, by perturbation.** XaoS computes in
  `number_t`, long double (x87, 64-bit mantissa) where it has one and
  double elsewhere (macOS on arm64, Windows on Arm), so its zoom ended in
  big blocks near 1e-18 (1e-15 with double). Now the Mandelbrot set goes
  on to about 1e-900 (1e-140 with double), in real time.
  - *The deep frame.* The fractal context gains a high precision origin
    (`deep`, `dre`, `dim`, `src/include/fractal.h`), and in a deep view
    everything else is relative to it: the view, the zooming engine's
    pixel coordinates and the c each pixel is handed. Those offsets are
    small, so `number_t` holds them however deep the view. The frame is
    taken when a view gets smaller than 900 `number_t` epsilons (just
    below the deepest example, 1.18e-16, which renders as before), or
    16000 while zooming or flying, where `number_t` would start to show
    its steps; it follows the view when that wanders 64 sizes away, and
    is dropped above a million epsilons or for any other formula, mode
    or plane. Each change of frame shifts the UI's centre, the morph's
    ends and the zooming engine's tables of reused pixels by the exact
    difference, so no frame is ever recalculated for it (`src/engine/deep.c`,
    `src/engine/zoom.c`, `src/ui-hlp/ui_helper.c`).
  - *High precision, hand-written.* A fixed-point number of 100 32-bit
    limbs, sign apart (about 960 digits): add, subtract, multiply,
    parse and print, with only as many limbs used as the depth needs. No
    library is added (GMP and MPFR would have meant building two more
    libraries for six targets, for one multiplication), so the licences
    are unchanged. Checked digit for digit against mpmath.
  - *The reference orbit.* For each view, the period of the nearest
    minibrot is found by the ball method, then its nucleus by Newton's
    method, and its one period is iterated in high precision and kept in
    `number_t` (`deepref`). If no nucleus is near, the centre's own orbit
    is used. A new one is found when the view has moved more than a
    million pixels from it: a far reference made the linear steps below
    the difference of two large terms, and at 1e15 pixels (the first
    limit) a frame now and then came out a few iterations off.
  - *The pixels* (`src/engine/deepcalc.c`, included from `formulas.c`):
    each follows only its difference d from the reference orbit,
    d' = (2Z + d) d + dc, so z = Z + d gives the iteration count, the
    bailout and the colourings as ever. Zhuoran's rebasing: when z comes
    closer to 0 than d, or the reference's period ends, d becomes z and
    the reference starts again from its beginning; so no glitch
    detection is needed. The bivariate linear approximation skips runs
    of 2, 4, 8, ... iterations at once where d is small next to Z (a
    table of levels per reference, its radii from the largest dc in the
    view; epsilon 2^-40, chosen against brute force below). Colourings
    0 to 11 outside and 0 to 10 inside go through it; the others (orbit
    traps, lit relief) and a starting z (perturbation) are calculated by
    the formula's own loop with the absolute c, at `number_t`'s
    precision as before. Symmetry is off in deep views.
  - *Positions.* `(deepview "re" "im" rr ri)`, with the centre as
    decimal strings to the digits the view needs (8 more than its
    size), written when a deep view is smaller than 1e-12; above that
    the plain `(view ...)` in absolute numbers, so shallow views save as
    before and old files load unchanged. `(animdeepview ...)` and
    `(morphdeepview ...)` for animations: a flight inwards takes its
    frame at the destination from the start, interpolates the view's
    size on a log scale and the centre from whichever end is nearer, so
    it lands exactly. Flights out of a deep view (`morphview`, the tour)
    keep the deep end's frame. 3 new commands: the menu table holds 227
    of 250, the dialogs 113 of 150.
  - *Coordinates* (key `l`) in a deep view: the magnification
    (`x 4.7e+57`, the exponent worked out by hand past double's range)
    and the iterations, then the centre's real and imaginary parts with
    all the digits that tell neighbouring pixels apart, folded to the
    screen's width.
  - Animation files take tokens of up to 4095 characters (1023 before),
    for centres of 900 digits (`src/ui-hlp/play.c`).
  - *Places: The Deep Dive*, a 40 second flight straight down to c = i,
    to a period-78 minibrot 5.3e-58 wide; in the tour after A Deep
    Minibrot. The Windows smoke test renders it.
  - *Checked.* Iteration counts against a brute-force high precision
    renderer (`number_t`-free, XaoS's own pixel grid), with a test build
    without solid guessing: minibrots at 7.8e-26, 4.5e-58 and 1.3e-105,
    about 9,700 pixels each, every one equal; 9.7e-400 (past double's
    exponent), 1,122 pixels, and 4.1e-800, 417 pixels, every one equal; the seahorse point at
    2.7e-32 with 100,000 iterations, 45 of 2,362 differ by a few
    iterations (2 without the linear steps), a period-881 minibrot at
    1.8e-48, 7 of 2,491; these sit in chaotic bands, where `number_t`'s
    rounding alone moves a count. Dives from the whole set to 4.5e-58,
    1.3e-105 and 9.7e-400 checked frame by frame. A build with double as
    on Windows on Arm draws the same images, to 3.3e-129. Tutorials,
    examples and places render the same as before, frame for frame.
  - *Not done.* Julia sets, the other formulas (powers, Burning Ship),
    orbit traps and lit relief stay at `number_t`'s floor. The iteration
    count is not raised by itself as a view gets deeper. Series
    approximation is not used (the linear steps do its work).

## Build

`asciiverse/build.sh` replaces upstream's configure, which looks for a
system AAlib and wants gettext. Everything is built from source into
`av-build/` and linked statically: zlib 1.3.2 and libpng 1.6.59 (saving
images, rendering animations), GSL 2.8 (its complex functions, for user
formulas), ncurses 6.5 and libunistring 1.3 (for notcurses;
GSL, ncurses and libunistring are GNU tarballs checked against their
sha256, the GNU signatures verified when they were pinned), notcurses-core
as above, and XaoS with its notcurses driver only, from `asciiverse/include/xaos/aconfig.h` in place
of configure's. Linux is static musl (Alpine); macOS links only its
system libraries.

ncurses is built twice: first `tic` and `infocmp` for the build machine,
then the library with terminal descriptions compiled in (xterm-256color,
xterm, xterm-direct, tmux-256color, tmux, screen-256color, screen, linux,
vt100, alacritty, foot, wezterm, vte-256color, konsole-256color,
st-256color, ms-terminal), used when the system has no terminfo entry,
so XaoS starts even in a bare container. It looks in /etc/terminfo,
/usr/share/terminfo, /lib/terminfo, /usr/lib/terminfo and Homebrew's
folders first, and in `$TERMINFO`, `~/.terminfo` and `$TERMINFO_DIRS` as
usual. macOS used its system ncurses 5.7 before; notcurses needs 6.1 or
later.

No gettext: the menus and help are English. The animated tutorials keep
all their languages (`catalogs/`). `<malloc.h>`, which macOS lacks, comes
from a one-line shim in `asciiverse/include/compat/`.

## Terminal only

Everything that is not a terminal driver is gone from the tree:
the window drivers (X11, GTK, Qt, Cocoa, Win32 and the driver template in
`src/ui/ui-drv/`), the Qt project files (`XaoS.pro`, `*.pri`), upstream's
autotools build (`configure`, `configure.ac`, `Makefile.in`,
`aconfig.h.in`, `version.h.in`) and its Windows and indent tools in
`tools/`. `src/ui/drivers.c` lists only the terminal drivers. The help no
longer documents the X11, Mac OS X, Win32, DirectX, DOS, GGI, Plan 9,
SVGAlib, DGA and BeOS drivers; its driver page describes the terminal
one. INSTALL.md says how to build
with `asciiverse/build.sh`.

## Windows

XaoS runs on Windows in the terminal too, through the same Notcurses
driver, in Windows Terminal or any console that takes virtual terminal
sequences, which Notcurses switches on. The build is
`asciiverse/build.sh` in an MSYS2 shell, UCRT64 for x86_64 and
CLANGARM64 for Arm, made and tested only on GitHub's Windows runners.

- **Our notcurses, MSYS2's libraries.** notcurses-core is compiled from
  the same pinned release with our patches, as on Linux and macOS. zlib,
  libpng, GSL, ncurses, libunistring and libiconv are MSYS2's own static
  libraries, linked in: on Windows Notcurses reads no terminfo, so our
  ncurses with its built-in terminals has nothing to add, and the others
  are the same upstream releases, already built for both Windows
  architectures. xaos.exe needs only Windows' own DLLs (the C runtime,
  kernel32, user32, advapi32, ws2_32, secur32), which CI checks.
- **The data beside xaos.exe.** XaoS looks for help/, tutorial/, places/,
  catalogs/ and examples/ in the folder of the binary it was started as,
  which it took from `argv[0]`; started from `PATH`, that holds no folder
  on Windows. `src/util/xstdio.c` asks Windows (`GetModuleFileName`)
  instead, so the zip has xaos.exe and its data at the top and no start
  script. Started in that folder, as av starts titles, it moves to the
  user's folder (`%USERPROFILE%`), as the start script does on Unix, so
  saved files stay out of the install folder; `~` in paths is
  `%USERPROFILE%` too, and the settings file (XaoS.cfg) is in `%APPDATA%`.
- **The file picker** takes either slash, drive letters and `_fullpath`
  for `realpath` (`nc_gui.c`), and shows `%USERPROFILE%` as `~`.
- **Smaller things:** no `setupterm` before Notcurses starts
  (`ui_nc.c`); no pipe input (`-pipe`, which wants `select` on a file
  descriptor) and no SIGALRM timer, as `timers.c` has its Windows clock;
  on Arm, `long double` is `double`, so XaoS uses `double` and leaves out
  `xldio.c`'s x87 code. `sffe.c` includes `<ctype.h>` everywhere, not
  only on Linux and macOS.
- **Tested in CI** (`asciiverse/ci/windows-smoke.sh`): only Windows' own
  DLLs remain, `-help` exits 0, headless renders in 256 colours and
  truecolor write their PNG frames, an animation includes a file beside
  it, a random example is found beside xaos.exe (three renders that load
  one, none crashing), and started in its own folder it saves in
  `%USERPROFILE%`.

Three fixes found on the way, for every system:

- **Load random example during an animation no longer crashes.** Loading
  a position file while an animation plays is refused ("Replay is already
  active"), but `uih_load` then ended the replay anyway, the animation's
  own, and its reader carried on in freed memory. Rendering an animation
  that loads an example crashed on Windows every time under gdb (in
  `uih_playupdate`); musl's allocator hid it on Linux. The refused load
  now only closes its file (`src/ui-hlp/play.c`).
- **`-help` exits 0.** It printed the help and then exited with 255, as
  for a mistyped option.
- **Room for every dialog line.** The table the dialogs are registered
  into held 100 lines, and Named palette brought them to 101; the one past
  the end overwrote whatever lay beside it, and on Windows on Arm `-help`
  crashed on a dialog left empty (`src/ui-hlp/menu.c`, now 150).

## Licence

XaoS is GPL-2.0-or-later (COPYING), GSL GPL-3.0-or-later,
Notcurses Apache-2.0 (its COPYRIGHT notice and the licence text, from
`asciiverse/Apache-2.0.txt`, shipped as COPYING.notcurses) and
libunistring LGPL-3.0-or-later or GPL-2.0-or-later, so the binary, which
links them all, is GPL-3.0-or-later. ncurses (shipped as
COPYING.ncurses), zlib and libpng are under their own permissive
licences. The Windows build also links libiconv, LGPL-2.1-or-later.

## Packaging (new files)

- `asciiverse/build.sh`, `asciiverse/include/`, `asciiverse/patches/`:
  the build above.
- `asciiverse/xaos`: the start script. XaoS finds its help, tutorials and
  examples beside the binary it was started as, so the script starts it by
  its full path. XaoS saves to the folder it runs in: the one you started
  it from, or your home folder when that is the install folder (av starts
  titles there), so saved files outlive an uninstall.
- `asciiverse/stage.sh`: the archive, with the start script, `lib/xaos`
  and `lib/{help,tutorial,places,catalogs,examples}` (the examples in one folder,
  as upstream's `make install` does), COPYING,
  COPYING.notcurses, COPYING.ncurses, README.md and this file. On
  Windows: xaos.exe and the five folders at the top, without the start
  script.
- `asciiverse/ci/windows-smoke.sh`: the Windows tests above.
- `asciiverse/nfpm.yaml`: .deb, .rpm and Arch packages, everything in
  `/usr/lib/xaos`, the start script in `/usr/bin`; they conflict with the
  distributions' own `xaos` (XaoS 4).
- `.github/workflows/release.yml`: static Linux (x86_64, aarch64),
  macOS (x86_64, arm64) and Windows (x86_64, Arm64, as .zip), plus the
  packages and SHA256SUMS, on our tags (`v2026.12`, `v2026.12.1`, ...;
  `v3.7-av.N` before).
- `asciiverse/record-preview.py`, `asciiverse/preview.xaf`,
  `asciiverse/xaos.cast`: the catalog preview, 100x30, about 26 s, XaoS
  playing its own animation script: the whole set, a dive into Elephant
  Valley and back, a Julia set morphing into Douady's rabbit, colour
  cycling. Recorded with hub's castrec and re-encoded at 25 fps by
  `asciiverse/cast-cap-fps.py` (from demos/tarts, plus the REP escape
  ncurses uses).
- `README.md` is ours; upstream's is README.upstream.md.
