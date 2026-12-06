/*
 *     XaoS, a fast portable realtime fractal zoomer
 *
 * Notcurses driver: the fractal in full colour in a terminal.
 *
 * XaoS renders a truecolor image whose size follows the chosen blitter's
 * cell geometry (2x4 image pixels per cell for octants, 2x3 for sextants,
 * the cell's real pixels for Sixel or Kitty graphics, ...), and notcurses
 * draws it on a plane. Menus, help and messages use XaoS's text-mode
 * (AAIMAGE) path: grlib draws the boxes into the image and the text goes
 * through this driver's image_driver hooks into a grid of cells, which is
 * drawn on a second plane above the picture, so it stays readable over
 * any fractal.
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
#include <notcurses/notcurses.h>
#include <filter.h>
#include <grlib.h>
#include <ui.h>
#include <xmenu.h>

/* from ncurses' term.h, which is not included for its many macros */
struct term;
extern struct term *cur_term;
extern int setupterm (const char *, int, int *);
extern int del_curterm (struct term *);

/* grlib's text-mode overlay */
extern unsigned char *aa_chardata;
extern unsigned char *aa_colordata;
extern int aa_cursorx, aa_cursory;
extern int aa_cellw, aa_cellh;

struct ui_driver nc_driver;

static struct notcurses *nc;
static struct ncplane *stdp, *imgplane, *textplane;
static unsigned cols, rows;     /* terminal size in cells */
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
static int mousex, mousey, mouseb;
static int keys;                /* arrows held, where the terminal reports releases */
static int releases;            /* it does (kitty keyboard protocol) */
static int cursorshown;
static uint32_t bgpixel;        /* XaoS's background colour (BGCOLOR) */

#define STYLE_NORMAL 0
#define STYLE_SELECTED 1
#define STYLE_SPECIAL 2

/* the -blitter option and the Blitter menu */
static const char *const blitnames[] = {
    "Best available",
    "Pixels (Sixel or Kitty graphics)",
    "Octants (2x4)",
    "Sextants (2x3)",
    "Quadrants (2x2)",
    "Half blocks (1x2)",
    "Braille (2x4, one colour)",
    "ASCII (1x1)",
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
    if (b == NCBLIT_PIXEL) {
        int f = 1;
        while ((int) (cols * scalex) / f > MAXPIXELW || (int) (rows * scaley) / f > MAXPIXELH)
            f++;
        scalex = scalex / f > 0 ? scalex / f : 1;
        scaley = scaley / f > 0 ? scaley / f : 1;
    }
    cellw = scalex;
    cellh = scaley;
    aa_cellw = cellw;
    aa_cellh = cellh;
    nc_driver.textwidth = cellw;
    nc_driver.textheight = cellh;
}

/* the planes, sized to the terminal: the picture below, the text above.
   They are made anew when the blitter changes, as a plane that held a
   Sixel or Kitty image does not go back to cells cleanly. */
static void
make_planes (void)
{
    struct ncplane_options po;
    uint64_t channels = 0;
    if (textplane)
        ncplane_destroy (textplane);
    if (imgplane)
        ncplane_destroy (imgplane);
    memset (&po, 0, sizeof (po));
    po.rows = rows;
    po.cols = cols;
    imgplane = ncplane_create (stdp, &po);
    textplane = ncplane_create (stdp, &po);
    ncchannels_set_fg_alpha (&channels, NCALPHA_TRANSPARENT);
    ncchannels_set_bg_alpha (&channels, NCALPHA_TRANSPARENT);
    ncplane_set_base (textplane, "", 0, channels);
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
        if (row >= 0 && row < (int) rows && col >= 0 && col < (int) cols) {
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
   line during long calculations: reversed, as AAlib shows them */
static void
nc_print (int x, int y, const char *text)
{
    int col = x / cellw, row = y / cellh;
    if (!textplane || row < 0 || row >= (int) rows || !*text)
        return;
    ncplane_set_fg_rgb8 (textplane, 0, 0, 0);
    ncplane_set_bg_rgb8 (textplane, 192, 192, 192);
    ncplane_set_styles (textplane, NCSTYLE_NONE);
    ncplane_putstr_yx (textplane, row, col, text);
}

/* the colour behind a text cell: the image under it, darkened. Menus and
   help sit in boxes XaoS has already darkened to half brightness, so the
   text seems written on them, and stays readable over any fractal. */
static void
cell_shade (int x, int y, unsigned *r, unsigned *g, unsigned *b)
{
    unsigned long sr = 0, sg = 0, sb = 0, n = (unsigned long) cellw * cellh;
    int px, py;
    for (py = y * cellh; py < (y + 1) * cellh; py++) {
        const uint32_t *line = (const uint32_t *) (buffers[current] + (size_t) py * cols * cellw * 4);
        for (px = x * cellw; px < (x + 1) * cellw; px++) {
            unsigned pr, pg, pb;
            rgb_of (line[px], &pr, &pg, &pb);
            sr += pr, sg += pg, sb += pb;
        }
    }
    *r = sr * 3 / (n * 5);
    *g = sg * 3 / (n * 5);
    *b = sb * 3 / (n * 5);
}

static void
draw_overlay (void)
{
    int x, y;
    char egc[5];
    ncplane_erase (textplane);
    if (!aa_colordata)
        return;
    for (y = 0; y < (int) rows; y++)
        for (x = 0; x < (int) cols; x++) {
            int i = x + y * cols;
            unsigned r, g, b;
            uint32_t c;
            if (aa_colordata[i] == 255)
                continue;
            switch (cellstyle[i]) {
                case STYLE_SPECIAL:
                    ncplane_set_fg_rgb8 (textplane, 0, 0, 0);
                    ncplane_set_bg_rgb8 (textplane, 192, 192, 192);
                    ncplane_set_styles (textplane, NCSTYLE_NONE);
                    break;
                default:
                    rgb_of (cellfg[i], &r, &g, &b);
                    ncplane_set_fg_rgb8 (textplane, r, g, b);
                    if (cellbg[i] == bgpixel)
                        cell_shade (x, y, &r, &g, &b);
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
        size_t i, n = (size_t) cols * cellw * rows * cellh;
        for (i = 0; i < n; i++, out += 4) {
            uint32_t p = in[i];
            out[0] = p >> 16;
            out[1] = p >> 8;
            out[2] = p;
            out[3] = 255;
        }
    }
    v = ncvisual_from_rgba (rgba, rows * cellh, cols * cellw * 4, cols * cellw);
    if (v) {
        memset (&vo, 0, sizeof (vo));
        vo.n = imgplane;
        vo.blitter = blitter;
        vo.scaling = NCSCALE_STRETCH;
        ncvisual_blit (nc, v, &vo);
        ncvisual_destroy (v);
    }
    draw_overlay ();
}

static void
nc_flush (void)
{
    if (aa_cursorx >= 0 && aa_cursorx < (int) cols && aa_cursory >= 0 && aa_cursory < (int) rows) {
        notcurses_cursor_enable (nc, aa_cursory, aa_cursorx);
        cursorshown = 1;
    } else if (cursorshown) {
        notcurses_cursor_disable (nc);
        cursorshown = 0;
    }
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
    size_t size = (size_t) cols * cellw * rows * cellh * 4;
    size_t ncells = (size_t) cols * rows;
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
    make_planes ();
    choose_geometry ();
    *w = cols * cellw;
    *h = rows * cellh;
    /* the screen's size, for the pixels' aspect ratio (XaoS keeps the
       fractal round); cells are taken as 1:2 when the terminal does not
       tell their size in pixels */
    nc_driver.width = cols * (cpixw ? cpixw : 8) * 0.025;
    nc_driver.height = rows * (cpixh ? cpixh : 16) * 0.025;
}

static void
mouse_at (const ncinput * ni)
{
    if (ni->x < 0 || ni->y < 0)
        return;
    mousex = ni->x * cellw + cellw / 2;
    mousey = ni->y * cellh + cellh / 2;
    if (blitter == NCBLIT_PIXEL && cpixw && cpixh) {
        if (ni->xpx >= 0)
            mousex = ni->x * cellw + ni->xpx * cellw / (int) cpixw;
        if (ni->ypx >= 0)
            mousey = ni->y * cellh + ni->ypx * cellh / (int) cpixh;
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
        if (wait)
            id = notcurses_get_blocking (nc, &ni);
        else
            id = notcurses_get_nblock (nc, &ni);
        wait = 0;
        if (id == 0 || id == (uint32_t) - 1)
            break;
        if (nckey_mouse_p (id)) {
            mouse_at (&ni);
            if (id >= NCKEY_BUTTON1 && id <= NCKEY_BUTTON3) {
                int b = id == NCKEY_BUTTON1 ? BUTTON1 : id == NCKEY_BUTTON2 ? BUTTON2 : BUTTON3;
                if (ni.evtype == NCTYPE_RELEASE)
                    mouseb &= ~b;
                else
                    mouseb |= b;
            }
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
        if (bit) {
            int key = bit == 1 ? UIKEY_LEFT : bit == 2 ? UIKEY_RIGHT : bit == 4 ? UIKEY_UP : UIKEY_DOWN;
            if (ni.evtype == NCTYPE_RELEASE) {
                releases = 1;
                keys &= ~bit;
            } else if (ni.evtype == NCTYPE_PRESS || ni.evtype == NCTYPE_REPEAT) {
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
        if (ni.evtype == NCTYPE_RELEASE)
            continue;
        if (id == NCKEY_RESIZE) {
            ui_resize ();
            continue;
        }
        if ((ni.modifiers & NCKEY_MOD_CTRL) && (id == 'c' || id == 'C')) {
            ui_quit ();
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
    *mx = mousex;
    *my = mousey;
    *mb = mouseb;
    *k = keys | pulse;
}

static void
nc_get_mouse (int *x, int *y, int *b)
{
    *x = mousex;
    *y = mousey;
    *b = mouseb;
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
    ui_call_resize ();
}

static int
nc_getblitter (struct uih_context *c, int m)
{
    return m == blitchoice;
}

static const menuitem menuitems[] = {
    SUBMENU ("ui", NULL, "Blitter", "nc_blitter"),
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
    if (setupterm (NULL, 1, &err) != 0)
        opts.termtype = "xterm-256color";
    else
        del_curterm (cur_term);
    if (blitparam) {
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
    imgplane = textplane = NULL;
    releases = 0;
    keys = mouseb = 0;
    menu_add (menuitems, NITEMS (menuitems));
    menu_genernumbered (NBLITTERS, "nc_blitter", blitnames, NULL, MENU_INT, MENUFLAG_RADIO, nc_setblitter, nc_getblitter, "blitter");
    return 1;
}

static void
nc_uninitialise (void)
{
    menu_delnumbered (NBLITTERS, "blitter");
    menu_delete (menuitems, NITEMS (menuitems));
    imgplane = textplane = NULL;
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
    NULL,
    &nc_image_driver
};

#endif
