/* Helpers for the colouring modes Asciiverse added (lit relief, orbit
 * traps, stripe average, period): the palette lookup they share, shading
 * of a palette colour, and the orbit bookkeeping.  Included from
 * formulas.c, before the formulas, so that docalc.c can use them; the
 * calculation loops themselves are in looks.c.
 *
 * Mode numbers follow the ones XaoS had, so files keep their meaning:
 * outside 12 and on, inside 11 and on (see outcolorname and incolorname). */

#define OUT_RELIEF 12

/* What the orbit loops keep track of, worked out by looks_calculate from
 * the modes in use. */
#define TRACK_PERIOD 1          /* stop at an attracting cycle */
static int looks_track;

/* light for lit relief: a unit vector in the fractal's plane (the screen's
 * upper left, turned with the picture), and how high above it the light is */
static number_t light_re, light_im;
#define LIGHT_HEIGHT 1.5

/* A colour from the palette at i, in 1/256ths of an entry, going round the
 * palette as color_output does; between entries it blends where the image
 * has the colours to. */
static unsigned int
pos_output (int i)
{
    unsigned int iter;
    if (i < 0) {
        i = (((unsigned int) (cpalette.size - 1)) << 8) - ((-i) % (((unsigned int) (cpalette.size - 1) << 8))) - 1;
        if (i < 0)
            i = 0;
    }
    iter = ((unsigned int) i) % ((cpalette.size - 1) << 8);
    if ((cpalette.type & (C256 | SMALLITER)) || !(iter & 255))
        return (cpalette.pixels[1 + (iter >> 8)]);
    {
        unsigned int i1, i2;
        i1 = cpalette.pixels[1 + (iter >> 8)];
        if ((int) (iter >> 8) == cpalette.size - 2)
            i2 = cpalette.pixels[1];
        else
            i2 = cpalette.pixels[2 + (iter >> 8)];
        iter &= 255;
        return (interpoltype (cpalette, i2, i1, iter));
    }
}

/* the image can blend and shade colours (not a 256-colour palette) */
#define LOOKS_TRUECOLOR (cpalette.type & (TRUECOLOR | TRUECOLOR16 | TRUECOLOR24))

/* a true-colour pixel with its brightness times f */
static unsigned int
shade_output (unsigned int p, number_t f)
{
    unsigned int r, g, b, rm, gm, bm;
    const struct truec *t = &cpalette.info.truec;
    if (f < 0)
        f = 0;
    rm = t->rmask >> t->rshift;
    gm = t->gmask >> t->gshift;
    bm = t->bmask >> t->bshift;
    r = (unsigned int) (((p >> t->rshift) & rm) * f + 0.5);
    g = (unsigned int) (((p >> t->gshift) & gm) * f + 0.5);
    b = (unsigned int) (((p >> t->bshift) & bm) * f + 0.5);
    if (r > rm)
        r = rm;
    if (g > gm)
        g = gm;
    if (b > bm)
        b = bm;
    return (r << t->rshift) | (g << t->gshift) | (b << t->bshift) | (p & ~t->allmask);
}

/* What an orbit has done so far.  Period detection is Brent's: the orbit
 * is saved at iterations 1, 2, 4, 8, ..., and each later point is compared
 * with the saved one; when they meet, the distance in iterations is the
 * period of the cycle the orbit has fallen into. */
struct orbitacc
{
    unsigned int n;             /* iterations done */
    unsigned int psave;         /* when the saved point was taken */
    unsigned int pnext;         /* when to take the next */
    number_t pre, pim;          /* the saved point */
    unsigned int period;        /* 0 until found */
};

#define PERIOD_EPS 1e-20        /* squared distance that counts as the same point */

static INLINE void
orbit_init (struct orbitacc *a, number_t zre, number_t zim)
{
    a->n = 0;
    a->psave = 0;
    a->pnext = 1;
    a->pre = zre;
    a->pim = zim;
    a->period = 0;
}

/* one more point of the orbit; 1 when the orbit has been seen to be
 * periodic and the loop can stop */
static INLINE int
orbit_step (struct orbitacc *a, number_t zre, number_t zim)
{
    a->n++;
    if (looks_track & TRACK_PERIOD) {
        number_t dre = zre - a->pre, dim = zim - a->pim;
        if (dre * dre + dim * dim < PERIOD_EPS) {
            a->period = a->n - a->psave;
            return 1;
        }
        if (a->n == a->pnext) {
            a->pre = zre;
            a->pim = zim;
            a->psave = a->n;
            a->pnext <<= 1;
        }
    }
    return 0;
}

/* the colour of a point inside the set, for the inside mode in use */
static unsigned int
looks_inside (number_t zre, number_t zim, number_t pre, number_t pim, const struct orbitacc *a)
{
    if (cfractalc.incoloringmode == 10)
        return (truecolor_output (zre, zim, pre, pim, cfractalc.intcolor, 1));
    if (cfractalc.incoloringmode)
        return (incolor_output (zre, zim, pre, pim, cfractalc.maxiter));
    return (cpalette.pixels[0]);
}
