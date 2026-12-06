/*
 *     XaoS, a fast portable realtime fractal zoomer
 *
 * Notcurses driver: the fractal in full colour in a terminal.
 *
 * XaoS renders a truecolor image whose size follows the chosen blitter's
 * cell geometry (2x4 image pixels per cell for octants, 2x3 for sextants,
 * the cell's real pixels for Sixel or Kitty graphics, ...), and notcurses
 * draws it on a plane. The menus, dialogs, file picker and help are this
 * driver's own (nc_gui.c), on a plane of their own above it. XaoS's
 * messages and status lines use its text-mode (AAIMAGE) path: the text
 * goes through this driver's image_driver hooks into a grid of cells,
 * drawn on a plane between the two on a shaded copy of the picture, so it
 * stays readable over any fractal.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */
#include "aconfig.h"
#ifdef NC_DRIVER
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <time.h>
#include <notcurses/notcurses.h>
#include <filter.h>
#include <grlib.h>
#include <ui.h>
#include <xmenu.h>
#include "nc_gui.h"

#ifndef _WIN32
/* from ncurses' term.h, which is not included for its many macros */
struct term;
extern struct term *cur_term;
extern int setupterm (const char *, int, int *);
extern int del_curterm (struct term *);
#endif

/* grlib's text-mode overlay */
extern unsigned char *aa_chardata;
extern unsigned char *aa_colordata;
extern int aa_cursorx, aa_cursory;
extern int aa_cellw, aa_cellh;

struct ui_driver nc_driver;

static struct notcurses *nc;
static struct ncplane *stdp, *imgplane, *textplane, *guiplane;
static unsigned cols, rows;     /* terminal size in cells */
static unsigned top;            /* rows above the picture: the menu bar */
static unsigned imgrows;        /* rows the picture covers: all below the
                                   bar, but where pixel graphics must leave
                                   the bottom one */
static unsigned cpixw, cpixh;   /* pixels of one cell, as the terminal reports them */
static int cellw = 2, cellh = 2;        /* image pixels per cell */
static ncblitter_e blitter;     /* the one in use */
static int multiplexer;         /* inside tmux or GNU screen */
static unsigned char *buffers[2];
static unsigned char *rgba;     /* the picture as notcurses reads it */
static int current;
static uint32_t *cellch;        /* text overlay: the character, */
static uint32_t *cellfg, *cellbg;       /* its colours (pixels of the image) */
static unsigned char *cellstyle;
static int mousex, mousey;
static int buttons;             /* mouse buttons held */
static int swallowed;           /* of them, those whose press went to the menus */
static int wasmodal;
static long wheel_until;        /* the wheel holds a button until then */
static int wheel_dir;
static int keys;                /* arrows held, where the terminal reports releases */
static int releases;            /* it does (kitty keyboard protocol) */
static int cursorshown;
static uint32_t bgpixel;        /* XaoS's background colour (BGCOLOR) */

#define STYLE_NORMAL 0
#define STYLE_SELECTED 1
#define STYLE_SPECIAL 2

/* the -blitter option and View, Renderer (in ui.c, which adds AAlib's
   text art after these) */
static const char *const blitnames[] = {
    "Best available",
    "Pixels (Kitty or Sixel graphics)",
    "Octants, finest blocks",
    "Sextants, six blocks per cell",
    "Quadrants, four blocks per cell",
    "Half blocks, two per cell",
    "Braille dots, one colour per cell",
    "ASCII characters",
};
/* the same, as a message says them */
static const char *const blitsay[] = {
    "best available", "pixels", "octants", "sextants", "quadrants", "half blocks",
    "braille dots", "ASCII characters",
};
static const char *const blitshort[] = {
    "auto", "pixel", "octant", "sextant", "quadrant", "half", "braille", "ascii",
};
static const ncblitter_e blitters[] = {
    NCBLIT_DEFAULT, NCBLIT_PIXEL, NCBLIT_4x2, NCBLIT_3x2, NCBLIT_2x2, NCBLIT_2x1,
    NCBLIT_BRAILLE, NCBLIT_1x1,
};
#define NBLITTERS ((int) (sizeof (blitters) / sizeof (*blitters)))
static int blitchoice;
static char *blitparam;
static int blitparsed;          /* -blitter is read once, so a trip to
                                   AAlib and back keeps the choice made */
static char bestname[64] = "Best available";    /* "Best available: octants" */

static int
blitindex (ncblitter_e b)
{
    int i;
    for (i = 1; i < NBLITTERS; i++)
        if (blitters[i] == b)
            return i;
    return 0;
}

/* the largest image a pixel blitter gets; bigger terminals get it scaled */
#define MAXPIXELW 1024
#define MAXPIXELH 768

static ncblitter_e
best_blitter (void)
{
    if (!multiplexer && notcurses_check_pixel_support (nc) > NCPIXEL_NONE)
        return NCBLIT_PIXEL;
    if (notcurses_canoctant (nc))
        return NCBLIT_4x2;
    if (notcurses_cansextant (nc))
        return NCBLIT_3x2;
    if (notcurses_canquadrant (nc))
        return NCBLIT_2x2;
    if (notcurses_canhalfblock (nc))
        return NCBLIT_2x1;
    return NCBLIT_1x1;
}

/* the blitter to use and its cell geometry, in image pixels; notcurses
   falls back to a lesser blitter when the terminal lacks the asked one */
static void
choose_geometry (void)
{
    struct ncvisual_options vo;
    ncvgeom geom;
    unsigned scaley = 2, scalex = 1;
    ncblitter_e b = blitters[blitchoice];
    if (b == NCBLIT_DEFAULT)
        b = best_blitter ();
    memset (&vo, 0, sizeof (vo));
    memset (&geom, 0, sizeof (geom));
    vo.n = imgplane;
    vo.blitter = b;
    vo.scaling = NCSCALE_STRETCH;
    if (!ncvisual_geom (nc, NULL, &vo, &geom) && geom.scalex && geom.scaley) {
        b = geom.blitter;
        scalex = geom.scalex;
        scaley = geom.scaley;
    } else
        b = NCBLIT_2x1;
    blitter = b;
    imgrows = rows - top;
    if (b == NCBLIT_PIXEL) {
        int f = 1;
        /* Sixel, and Kitty graphics without its don't-move-the-cursor
           key, scroll the screen when an image reaches the bottom row, so
           notcurses keeps them out of it: the picture is a row shorter
           then, rather than squeezed into one row less */
        if (geom.maxpixely && scaley && geom.maxpixely < rows * scaley && geom.maxpixely / scaley > top)
            imgrows = geom.maxpixely / scaley - top;
        if (imgrows > rows - top)
            imgrows = rows - top;
        while ((int) (cols * scalex) / f > MAXPIXELW || (int) (imgrows * scaley) / f > MAXPIXELH)
            f++;
        scalex = scalex / f > 0 ? scalex / f : 1;
        scaley = scaley / f > 0 ? scaley / f : 1;
    }
    /* what Best available stands for here, for its menu entry */
    snprintf (bestname, sizeof (bestname), "%s: %s", blitnames[0],
              blitsay[blitindex (blitchoice ? best_blitter () : b)]);
    cellw = scalex;
    cellh = scaley;
    aa_cellw = cellw;
    aa_cellh = cellh;
    nc_driver.textwidth = cellw;
    nc_driver.textheight = cellh;
}

/* the planes: the picture below the menu bar, XaoS's text above it, the
   menus and dialogs on top, over the whole terminal. They are made anew when the blitter
   changes, as a plane that held a Sixel or Kitty image does not go back
   to cells cleanly. */
static void
make_planes (void)
{
    struct ncplane_options po;
    uint64_t channels = 0;
    if (guiplane)
        ncplane_destroy (guiplane);
    if (textplane)
        ncplane_destroy (textplane);
    if (imgplane)
        ncplane_destroy (imgplane);
    memset (&po, 0, sizeof (po));
    po.y = top;
    po.rows = rows - top;
    po.cols = cols;
    imgplane = ncplane_create (stdp, &po);
    textplane = ncplane_create (stdp, &po);
    po.y = 0;
    po.rows = rows;
    guiplane = ncplane_create (stdp, &po);
    ncchannels_set_fg_alpha (&channels, NCALPHA_TRANSPARENT);
    ncchannels_set_bg_alpha (&channels, NCALPHA_TRANSPARENT);
    ncplane_set_base (textplane, "", 0, channels);
    ncplane_set_base (guiplane, "", 0, channels);
    ncgui_setplane (guiplane, rows, cols);
}

static void
rgb_of (uint32_t pixel, unsigned *r, unsigned *g, unsigned *b)
{
    *r = (pixel & nc_driver.rmask) / (nc_driver.rmask & -nc_driver.rmask);
    *g = (pixel & nc_driver.gmask) / (nc_driver.gmask & -nc_driver.gmask);
    *b = (pixel & nc_driver.bmask) / (nc_driver.bmask & -nc_driver.bmask);
}

/* one UTF-8 character from s; its length goes to *len */
static uint32_t
utf8_next (const char *s, int *len)
{
    const unsigned char *u = (const unsigned char *) s;
    uint32_t c = u[0];
    int n = 0, i;
    if (c < 0x80) {
        *len = 1;
        return c;
    }
    if ((c & 0xe0) == 0xc0)
        n = 1, c &= 0x1f;
    else if ((c & 0xf0) == 0xe0)
        n = 2, c &= 0x0f;
    else if ((c & 0xf8) == 0xf0)
        n = 3, c &= 0x07;
    else {
        *len = 1;
        return '?';
    }
    for (i = 1; i <= n; i++) {
        if ((u[i] & 0xc0) != 0x80) {
            *len = i;
            return '?';
        }
        c = (c << 6) | (u[i] & 0x3f);
    }
    *len = n + 1;
    return c;
}

/* image_driver: text into the overlay grid */
static int
nc_textprint (struct image *image, int x, int y, const char *text, int fgcolor, int bgcolor, int mode)
{
    const char *start = text;
    int col = x / cellw, row = y / cellh;
    int style = STYLE_NORMAL;
    bgpixel = image->palette->index[0];
    if ((unsigned) fgcolor == image->palette->index[2])
        style = STYLE_SELECTED;
    else if ((unsigned) fgcolor == image->palette->index[0])
        style = STYLE_SPECIAL;  /* AAlib draws it reversed */
    else if (fgcolor == bgcolor)
        bgcolor = bgpixel;      /* the help's plain text: "pressed", grey on grey */
    while (*text && *text != '\n') {
        int len;
        uint32_t c = utf8_next (text, &len);
        text += len;
        if (row >= 0 && row < (int) imgrows && col >= 0 && col < (int) cols) {
            int i = col + row * cols;
            cellch[i] = c < 32 ? ' ' : c;
            cellfg[i] = fgcolor;
            cellbg[i] = bgcolor;
            cellstyle[i] = style;
            aa_colordata[i] = 0;
        }
        col++;
    }
    return text - start;
}

static int
nc_textwidth (struct image *image, const char *text)
{
    int n = 0, len;
    while (*text && *text != '\n') {
        utf8_next (text, &len);
        text += len;
        n++;
    }
    return n * cellw;
}

static int
nc_textheight (struct image *image)
{
    return cellh;
}

static int
nc_charwidth (struct image *image, const char c)
{
    return cellw;
}

static const struct image_driver nc_image_driver = {
    nc_textprint,
    nc_textwidth,
    nc_textheight,
    nc_charwidth,
    NULL,
    NULL
};

/* driver->print, for the messages before the image exists and the status
   line during long calculations: light on a dark strip */
static void
nc_print (int x, int y, const char *text)
{
    int col = x / cellw, row = y / cellh;
    if (!textplane || row < 0 || row >= (int) (rows - top) || !*text)
        return;
    ncplane_set_fg_rgb8 (textplane, 240, 240, 240);
    ncplane_set_bg_rgb8 (textplane, 16, 18, 26);
    ncplane_set_styles (textplane, NCSTYLE_NONE);
    ncplane_putstr_yx (textplane, row, col, text);
}

/* the picture's colour under a cell, scaled by num/den: the text of
   XaoS's messages sits on the picture darkened, so it reads over any
   fractal */
static void
cell_shade (int x, int y, unsigned *r, unsigned *g, unsigned *b, unsigned num, unsigned den)
{
    unsigned long sr = 0, sg = 0, sb = 0, n = (unsigned long) cellw * cellh;
    int px, py;
    if (!buffers[current] || x < 0 || y < 0 || x >= (int) cols || y >= (int) imgrows) {
        *r = *g = *b = 0;
        return;
    }
    for (py = y * cellh; py < (y + 1) * cellh; py++) {
        const uint32_t *line = (const uint32_t *) (buffers[current] + (size_t) py * cols * cellw * 4);
        for (px = x * cellw; px < (x + 1) * cellw; px++) {
            unsigned pr, pg, pb;
            rgb_of (line[px], &pr, &pg, &pb);
            sr += pr, sg += pg, sb += pb;
        }
    }
    *r = sr * num / (n * den);
    *g = sg * num / (n * den);
    *b = sb * num / (n * den);
}

void
nc_picture_rgb (int col, int row, unsigned *r, unsigned *g, unsigned *b)
{
    cell_shade (col, row - (int) top, r, g, b, 1, 1);
}

int
nc_picture_pixels (void)
{
    return blitter == NCBLIT_PIXEL;
}

static void
draw_overlay (void)
{
    int x, y;
    char egc[5];
    ncplane_erase (textplane);
    if (!aa_colordata)
        return;
    for (y = 0; y < (int) imgrows; y++)
        for (x = 0; x < (int) cols; x++) {
            int i = x + y * cols;
            unsigned r, g, b;
            uint32_t c;
            if (aa_colordata[i] == 255)
                continue;
            switch (cellstyle[i]) {
                case STYLE_SPECIAL:
                    /* AAlib's reversed text (messages, tutorial
                       subtitles): bright, on the picture darkened more */
                    ncplane_set_fg_rgb8 (textplane, 246, 246, 246);
                    cell_shade (x, y, &r, &g, &b, 1, 4);
                    ncplane_set_bg_rgb8 (textplane, r, g, b);
                    ncplane_set_styles (textplane, NCSTYLE_NONE);
                    break;
                default:
                    rgb_of (cellfg[i], &r, &g, &b);
                    ncplane_set_fg_rgb8 (textplane, r, g, b);
                    if (cellbg[i] == bgpixel)
                        cell_shade (x, y, &r, &g, &b, 2, 5);
                    else
                        rgb_of (cellbg[i], &r, &g, &b);
                    ncplane_set_bg_rgb8 (textplane, r, g, b);
                    ncplane_set_styles (textplane, cellstyle[i] == STYLE_SELECTED ? NCSTYLE_BOLD : NCSTYLE_NONE);
            }
            c = cellch[i];
            if (c < 0x80)
                egc[0] = c, egc[1] = 0;
            else if (c < 0x800)
                egc[0] = 0xc0 | (c >> 6), egc[1] = 0x80 | (c & 0x3f), egc[2] = 0;
            else if (c < 0x10000)
                egc[0] = 0xe0 | (c >> 12), egc[1] = 0x80 | ((c >> 6) & 0x3f), egc[2] = 0x80 | (c & 0x3f), egc[3] = 0;
            else
                egc[0] = 0xf0 | (c >> 18), egc[1] = 0x80 | ((c >> 12) & 0x3f), egc[2] = 0x80 | ((c >> 6) & 0x3f), egc[3] = 0x80 | (c & 0x3f), egc[4] = 0;
            ncplane_putegc_yx (textplane, y, x, egc, NULL);
        }
}

static void
nc_display (void)
{
    struct ncvisual *v;
    struct ncvisual_options vo;
    if (!buffers[current])
        return;
    {
        /* XaoS's pixels (0xRRGGBB, as every XaoS driver has them, which its
           filters and colouring modes expect) to the bytes R, G, B, A
           notcurses reads */
        const uint32_t *in = (const uint32_t *) buffers[current];
        unsigned char *out = rgba;
        size_t i, n = (size_t) cols * cellw * imgrows * cellh;
        for (i = 0; i < n; i++, out += 4) {
            uint32_t p = in[i];
            out[0] = p >> 16;
            out[1] = p >> 8;
            out[2] = p;
            out[3] = 255;
        }
    }
    v = ncvisual_from_rgba (rgba, imgrows * cellh, cols * cellw * 4, cols * cellw);
    if (v) {
        memset (&vo, 0, sizeof (vo));
        vo.n = imgplane;
        vo.blitter = blitter;
        vo.scaling = NCSCALE_STRETCH;
        ncvisual_blit (nc, v, &vo);
        ncvisual_destroy (v);
    }
    draw_overlay ();
    /* the menus' shadows show the picture under them */
    if (ncgui_visible ())
        ncgui_draw (1);
}

static void
nc_flush (void)
{
    if (aa_cursorx >= 0 && aa_cursorx < (int) cols && aa_cursory >= 0 && aa_cursory < (int) imgrows) {
        notcurses_cursor_enable (nc, aa_cursory + top, aa_cursorx);
        cursorshown = 1;
    } else if (cursorshown) {
        notcurses_cursor_disable (nc);
        cursorshown = 0;
    }
    ncgui_draw (0);
    notcurses_render (nc);
}

static void
nc_flip_buffers (void)
{
    current ^= 1;
}

static void
nc_free_buffers (char *b1, char *b2)
{
    free (buffers[0]);
    free (buffers[1]);
    buffers[0] = buffers[1] = NULL;
    free (rgba);
    rgba = NULL;
    free (aa_chardata);
    free (aa_colordata);
    aa_chardata = aa_colordata = NULL;
    free (cellch);
    free (cellfg);
    free (cellbg);
    free (cellstyle);
    cellch = cellfg = cellbg = NULL;
    cellstyle = NULL;
}

static int
nc_alloc_buffers (char **b1, char **b2, void **data)
{
    size_t size = (size_t) cols * cellw * imgrows * cellh * 4;
    size_t ncells = (size_t) cols * imgrows;
    buffers[0] = calloc (1, size);
    buffers[1] = calloc (1, size);
    rgba = malloc (size);
    aa_chardata = calloc (1, ncells);
    aa_colordata = malloc (ncells);
    cellch = calloc (ncells, sizeof (*cellch));
    cellfg = calloc (ncells, sizeof (*cellfg));
    cellbg = calloc (ncells, sizeof (*cellbg));
    cellstyle = calloc (ncells, 1);
    if (!buffers[0] || !buffers[1] || !rgba || !aa_chardata || !aa_colordata || !cellch || !cellfg || !cellbg || !cellstyle) {
        nc_free_buffers (NULL, NULL);
        return 0;
    }
    memset (aa_colordata, 255, ncells);
    current = 0;
    *b1 = (char *) buffers[0];
    *b2 = (char *) buffers[1];
    return cols * cellw * 4;    /* bytes per scanline */
}

static void
nc_getsize (int *w, int *h)
{
    notcurses_refresh (nc, &rows, &cols);
    ncplane_pixel_geom (stdp, NULL, NULL, &cpixh, &cpixw, NULL, NULL);
    if (!cols)
        cols = 1;
    if (!rows)
        rows = 1;
    top = ncgui_barrows () && rows > 3 ? 1 : 0;
    make_planes ();
    choose_geometry ();
    *w = cols * cellw;
    *h = imgrows * cellh;
    /* the screen's size, for the pixels' aspect ratio (XaoS keeps the
       fractal round); cells are taken as 1:2 when the terminal does not
       tell their size in pixels */
    nc_driver.width = cols * (cpixw ? cpixw : 8) * 0.025;
    nc_driver.height = imgrows * (cpixh ? cpixh : 16) * 0.025;
}

/* the pointer in image pixels. Terminals that report the pointer in pixels
   (mode 1016, which notcurses turns on where it can) place it within the
   cell, in every blitter: the half of a half block, the dot of a braille
   cell, the pixel of a Kitty or Sixel picture. Elsewhere it is the cell's
   middle. */
static void
mouse_at (const ncinput * ni)
{
    int y = ni->y - (int) top;  /* the picture starts below the bar */
    if (ni->x < 0 || ni->y < 0)
        return;
    mousex = ni->x * cellw + cellw / 2;
    mousey = y * cellh + cellh / 2;
    if (cpixw && cpixh) {
        if (ni->xpx >= 0 && ni->xpx < (int) cpixw)
            mousex = ni->x * cellw + ni->xpx * cellw / (int) cpixw;
        if (ni->ypx >= 0 && ni->ypx < (int) cpixh)
            mousey = y * cellh + ni->ypx * cellh / (int) cpixh;
    }
    if (mousey < 0)
        mousey = 0;
    if (mousey >= (int) (imgrows * cellh))
        mousey = imgrows * cellh - 1;
}

static long
now_ms (void)
{
    struct timespec ts;
    clock_gettime (CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000;
}

/* The wheel zooms at the pointer, as XaoS 4 does it: a turn holds the left
   (in) or right (out) button down for a while. Each notch adds a little,
   so one notch is a nudge, a spin is a dive, and XaoS's own easing makes
   it glide; turning back starts over. */
#define WHEEL_STEP_MS 260
#define WHEEL_MAX_MS 900
static void
wheel (int dir)
{
    long n = now_ms ();
    if (dir != wheel_dir || wheel_until < n)
        wheel_until = n;
    wheel_dir = dir;
    wheel_until += WHEEL_STEP_MS;
    if (wheel_until > n + WHEEL_MAX_MS)
        wheel_until = n + WHEEL_MAX_MS;
}

static int
wheel_buttons (void)
{
    if (!wheel_until)
        return 0;
    if (now_ms () >= wheel_until) {
        wheel_until = 0;
        wheel_dir = 0;
        return 0;
    }
    return wheel_dir > 0 ? BUTTON1 : BUTTON3;
}

/* what XaoS is told is held: nothing while a menu or dialog is open, and
   not a button whose press opened, chose or closed one */
static int
xaos_buttons (void)
{
    int b;
    if (ncgui_modal ())
        return 0;
    b = buttons & ~swallowed;
    if (!b)
        b = wheel_buttons ();
    return b;
}

static void
mouse_event (uint32_t id, const ncinput * ni)
{
    int kind, b = 0, taken;
    mouse_at (ni);
    if (id == NCKEY_BUTTON4 || id == NCKEY_BUTTON5) {
        if (ni->evtype == NCTYPE_RELEASE)
            return;
        kind = id == NCKEY_BUTTON4 ? NCG_WHEELUP : NCG_WHEELDOWN;
    } else if (id == NCKEY_MOTION) {
        kind = buttons ? NCG_DRAG : NCG_MOVE;
    } else if (id >= NCKEY_BUTTON1 && id <= NCKEY_BUTTON3) {
        b = id == NCKEY_BUTTON1 ? BUTTON1 : id == NCKEY_BUTTON2 ? BUTTON2 : BUTTON3;
        if (ni->evtype == NCTYPE_RELEASE)
            kind = NCG_RELEASE;
        else if (buttons & b)
            kind = NCG_DRAG;    /* motion with the button held */
        else
            kind = NCG_PRESS;
    } else
        return;
    taken = ncgui_mouse (kind, b, ni->x, ni->y);
    switch (kind) {
        case NCG_PRESS:
            buttons |= b;
            if (taken)
                swallowed |= b;
            wheel_until = 0;
            break;
        case NCG_RELEASE:
            buttons &= ~b;
            swallowed &= ~b;
            break;
        case NCG_WHEELUP:
        case NCG_WHEELDOWN:
            if (!taken && !buttons)
                wheel (kind == NCG_WHEELUP ? 1 : -1);
            break;
    }
}

static void
nc_processevents (int wait, int *mx, int *my, int *mb, int *k)
{
    ncinput ni;
    uint32_t id;
    /* terminals without key releases (all but the kitty keyboard protocol)
       get each arrow press as a press and release in one, as in the aa
       driver: it steps once, and the terminal's key repeat steps on */
    int pulse = 0;
    for (;;) {
        int bit = 0;
        if (wait) {
            /* XaoS has nothing to do: sleep until input, or until the
               menus' or the wheel's next timer */
            int t = ncgui_timeout ();
            if (wheel_until) {
                long left = wheel_until - now_ms ();
                if (left < 0)
                    left = 0;
                if (t < 0 || left < t)
                    t = left;
            }
            if (t < 0)
                id = notcurses_get_blocking (nc, &ni);
            else {
                struct timespec ts;
                ts.tv_sec = t / 1000;
                ts.tv_nsec = (t % 1000) * 1000000L;
                id = notcurses_get (nc, &ts, &ni);
            }
        } else
            id = notcurses_get_nblock (nc, &ni);
        wait = 0;
        if (id == 0 || id == (uint32_t) - 1)
            break;
        if (nckey_mouse_p (id)) {
            mouse_event (id, &ni);
            continue;
        }
        switch (id) {
            case NCKEY_LEFT:
                bit = 1;
                break;
            case NCKEY_RIGHT:
                bit = 2;
                break;
            case NCKEY_UP:
                bit = 4;
                break;
            case NCKEY_DOWN:
                bit = 8;
                break;
        }
        if (ni.evtype == NCTYPE_RELEASE) {
            if (bit) {
                releases = 1;
                keys &= ~bit;
            }
            continue;
        }
        if (id == NCKEY_RESIZE) {
            ui_resize ();
            continue;
        }
        if ((ni.modifiers & NCKEY_MOD_CTRL) && (id == 'c' || id == 'C')) {
            ui_quit ();
        }
        /* the menus, dialogs and help take what they want first */
        if (ncgui_key (id, &ni))
            continue;
        if (bit) {
            int key = bit == 1 ? UIKEY_LEFT : bit == 2 ? UIKEY_RIGHT : bit == 4 ? UIKEY_UP : UIKEY_DOWN;
            if (ni.evtype == NCTYPE_PRESS || ni.evtype == NCTYPE_REPEAT) {
                if (ni.evtype == NCTYPE_PRESS)
                    ui_key (key);
                if (releases)
                    keys |= bit;
                else
                    pulse |= bit;
            } else {
                ui_key (key);
                pulse |= bit;
            }
            continue;
        }
        switch (id) {
            case NCKEY_ESC:
                ui_key (UIKEY_ESC);
                break;
            case NCKEY_BACKSPACE:
                ui_key (UIKEY_BACKSPACE);
                break;
            case NCKEY_ENTER:
                ui_key (13);
                break;
            case NCKEY_TAB:
                ui_key (UIKEY_TAB);
                break;
            case NCKEY_HOME:
                ui_key (UIKEY_HOME);
                break;
            case NCKEY_END:
                ui_key (UIKEY_END);
                break;
            case NCKEY_PGUP:
                ui_key (UIKEY_PGUP);
                break;
            case NCKEY_PGDOWN:
                ui_key (UIKEY_PGDOWN);
                break;
            default:
                if (id < 256 && !(ni.modifiers & (NCKEY_MOD_CTRL | NCKEY_MOD_ALT))) {
                    /* the kitty protocol reports the key unshifted, and
                       what it typed as its text */
                    uint32_t ch = ni.eff_text[0] ? ni.eff_text[0] : id;
                    if (ch == id && (ni.modifiers & NCKEY_MOD_SHIFT) && id >= 'a' && id <= 'z')
                        ch -= 'a' - 'A';
                    if (ch < 256)
                        ui_key (ch);
                }
        }
    }
    ncgui_tick ();
    /* a menu or dialog that opened while a button was held keeps that
       button from XaoS until it is let go */
    if (ncgui_modal () && !wasmodal)
        swallowed |= buttons;
    wasmodal = ncgui_modal ();
    if (ncgui_draw (0))
        notcurses_render (nc);
    *mx = mousex;
    *my = mousey;
    *mb = xaos_buttons ();
    *k = wasmodal ? 0 : keys | pulse;
}

static void
nc_get_mouse (int *x, int *y, int *b)
{
    *x = mousex;
    *y = mousey;
    *b = xaos_buttons ();
}

static void
nc_mousetype (int type)
{
}

static void
nc_setblitter (struct uih_context *c, int m)
{
    if (m < 0 || m >= NBLITTERS)
        return;
    blitchoice = m;
    blitparsed = 1;
    ui_call_resize ();
}

/* View, Renderer: the blitters, for ui.c, which puts AAlib after them and
   switches drivers */
int
nc_renderers (void)
{
    return NBLITTERS;
}

const char *
nc_renderername (int m)
{
    return m ? blitnames[m] : bestname;
}

int
nc_renderer (void)
{
    return blitchoice;
}

/* the choice, taken up when the driver starts or by ui_call_resize () */
void
nc_setrenderer (int m)
{
    if (m >= 0 && m < NBLITTERS)
        blitchoice = m, blitparsed = 1;
}

/* the message once the driver drew with it: what it is, or what notcurses
   used instead, where the terminal lacks the one asked for */
void
nc_renderermessage (char *s, int size)
{
    int got = blitindex (blitter);
    if (!blitchoice)
        snprintf (s, size, "Renderer: best available, %s", blitsay[got]);
    else if (got != blitchoice)
        snprintf (s, size, "%c%s not supported here: using %s", blitnames[blitchoice][0], blitsay[blitchoice] + 1, blitsay[got]);
    else
        snprintf (s, size, "Renderer: %s", blitsay[got]);
}

static int
nc_getblitter (struct uih_context *c, int m)
{
    return m == blitchoice;
}

/* View, Menu bar: on the top row all the time, or only while a menu is
   open, for the picture on the whole terminal */
static void
nc_menubarsw (struct uih_context *c)
{
    ncgui_setbar (!ncgui_barrows ());
    ui_call_resize ();
}

static int
nc_menubaron (struct uih_context *c)
{
    return ncgui_barrows ();
}

#define NC_UI (MENUFLAG_NOPLAY | MENUFLAG_NOOPTION)
static const menuitem menuitems[] = {
    /* the old Blitter submenu, for scripts: View, Renderer has them now */
    {"ui", NULL, "Blitter", "nc_blitter", MENU_SUBMENU, MENUFLAG_NOMENU, NULL, 0, NULL},
    MENUNOPCB ("ui", "t", "Menu bar", "nc_menubar", NC_UI | MENUFLAG_INCALC, nc_menubarsw, nc_menubaron),
    MENUNOPCB ("uia", "t", "Menu bar", "nc_animmenubar", NC_UI | MENUFLAG_INCALC, nc_menubarsw, nc_menubaron),
};

static void
nc_atexit (void)
{
    if (nc)
        notcurses_stop (nc), nc = NULL;
}

static int
nc_initialize (void)
{
    static int atexit_done;
    struct notcurses_options opts;
    int err, i;
    memset (&opts, 0, sizeof (opts));
    opts.flags = NCOPTION_SUPPRESS_BANNERS;
    opts.loglevel = NCLOGLEVEL_SILENT;
    /* with no terminfo entry for $TERM (a newer terminal over ssh, a bare
       container), carry on as an xterm, built into our ncurses */
#ifndef _WIN32
    if (setupterm (NULL, 1, &err) != 0)
        opts.termtype = "xterm-256color";
    else
        del_curterm (cur_term);
#endif
    if (blitparam && !blitparsed) {
        blitparsed = 1;
        for (i = 0; i < NBLITTERS; i++)
            if (!strcmp (blitparam, blitshort[i]))
                blitchoice = i;
    }
    nc = notcurses_core_init (&opts, NULL);
    if (!nc)
        return 0;
    if (!atexit_done)
        atexit (nc_atexit), atexit_done = 1;
    /* XaoS reads numbers with a point, whatever the locale */
    setlocale (LC_NUMERIC, "C");
    notcurses_linesigs_disable (nc);
    notcurses_mice_enable (nc, NCMICE_ALL_EVENTS);
    notcurses_cursor_disable (nc);
    cursorshown = 0;
    {
        const char *t = notcurses_detected_terminal (nc);
        multiplexer = t && (!strncmp (t, "tmux", 4) || !strncmp (t, "screen", 6) || !strncmp (t, "GNU screen", 10));
    }
    stdp = notcurses_stdplane (nc);
    ncplane_set_base (stdp, " ", 0, 0);
    imgplane = textplane = guiplane = NULL;
    releases = 0;
    keys = buttons = swallowed = wasmodal = 0;
    wheel_until = 0;
    ncgui_start (nc);
    menu_add (menuitems, NITEMS (menuitems));
    menu_genernumbered (NBLITTERS, "nc_blitter", blitnames, NULL, MENU_INT, MENUFLAG_RADIO, nc_setblitter, nc_getblitter, "blitter");
    return 1;
}

static void
nc_uninitialise (void)
{
    menu_delnumbered (NBLITTERS, "blitter");
    menu_delete (menuitems, NITEMS (menuitems));
    ncgui_stop ();
    imgplane = textplane = guiplane = NULL;
    if (nc)
        notcurses_stop (nc), nc = NULL;
    /* back to AAlib's cells, should XaoS switch to the aa driver */
    aa_cellw = aa_cellh = 2;
}

static const struct params params[] = {
    {"", P_HELP, NULL, "Notcurses driver options:"},
    {"-blitter", P_STRING, &blitparam,
     "How to draw: auto, pixel, octant, sextant, quadrant, half, braille or ascii"},
    {NULL, 0, NULL, NULL}
};

struct ui_driver nc_driver = {
    "notcurses",
    nc_initialize,
    nc_getsize,
    nc_processevents,
    nc_get_mouse,
    nc_uninitialise,
    NULL,
    NULL,
    nc_print,
    nc_display,
    nc_alloc_buffers,
    nc_free_buffers,
    nc_flip_buffers,
    nc_mousetype,
    nc_flush,
    2,                          /* text width, set by the blitter */
    2,                          /* text height */
    params,
    SCREENSIZE | UPDATE_AFTER_RESIZE | AALIB,
    0.0, 0.0,                   /* screen size in centimetres, set in getsize */
    0, 0,
    UI_TRUECOLOR,
    0, 0, 0,
    0xff0000, 0xff00, 0xff,     /* rgb masks */
    &nc_gui_driver,
    &nc_image_driver
};

#endif
