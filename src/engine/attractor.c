/*
 * Strange attractors for XaoS (Asciiverse, 2026): Clifford, Peter de Jong,
 * Svensson, Bedhead and Hopalong.
 *
 * An attractor is not a picture of pixels each computed on its own, as
 * XaoS's escape-time fractals are: a single point hops about the plane by
 * a two-dimensional map, millions of times, and the picture is how often
 * it landed in each pixel.  So the zooming engine hands the whole image to
 * attractor_doit when the formula is an attractor, in place of its own
 * pixel-moving calculation (src/engine/zoom.c).  The view is the fractal
 * context's, so zooming and panning with the mouse, the View dialog, undo,
 * position files and animated (morphview ...) flights work as for any
 * fractal: each new view is counted again from nothing.
 *
 * The counts are kept as floats per pixel.  They are drawn on a log scale,
 * log(1 + n), so the faint filaments show and the dense core does not burn
 * out; the densest few pixels take the brightest colour, and a gamma
 * keeps the middle densities darker, for depth.  The colours are the
 * current named palette's way from its darkest colour to its brightest,
 * out of black.  While the cloud builds, every frame adds as many points
 * as fit in about 22 ms and shows the result, until twice the iteration
 * count's points a pixel (four million at least) have landed in the view,
 * or eight times that were made when few land there; then it rests.  With
 * Drift on, the parameters wander slowly round their values on sine waves
 * of unrelated periods; every frame the old counts fade and new points
 * are added, so the cloud morphs with a short glow trail.
 *
 * Rendering (-render, Render animation: the fractal context's slowmode)
 * counts every point in one go, so a picture is the same every time.
 */
#include <config.h>
#ifndef _plan9_
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <time.h>
#endif
#include <filter.h>
#include <fractal.h>
#include <attractor.h>

#define LUTSIZE 2048
#define FRAMEBUDGET (CLOCKS_PER_SEC / 45)       /* about 22 ms of points a frame */
#define CHUNK 32768
#define DRIFTFADE 0.80f         /* what is left of the old counts each drifting frame */
#define BRIGHTPART 0.004        /* the part of the cloud drawn in the brightest colour */
#define TONEGAMMA 1.6           /* above 1: the middle densities darker, for depth */
#define DRIFTPOINTS 16          /* points a pixel each drifting frame */
#define MAXSPREAD 8             /* points made at most, in targets, however few land in view */
#define DRIFTAMP 0.025          /* drift amplitude, as a part of the random range */

struct kindinfo
{
    int nparams;
    double lo[4], hi[4];        /* the range random attractors are drawn from */
    double def[4];
};

static const struct kindinfo kinds[NATTRACTORS] = {
    /* Clifford: Paul Bourke's first example */
    {4, {-2.2, -2.2, -2.2, -2.2}, {2.2, 2.2, 2.2, 2.2}, {-1.4, 1.6, 1.0, 0.7}},
    /* Peter de Jong: one of Bourke's */
    {4, {-3, -3, -3, -3}, {3, 3, 3, 3}, {1.4, -2.3, 2.4, -2.1}},
    /* Svensson: Johnny Svensson's "one ring", from Bourke's de Jong page */
    {4, {-3, -3, -3, -3}, {3, 3, 3, 3}, {1.4, 1.56, 1.4, -6.56}},
    /* Bedhead: the HoloViz gallery's */
    {2, {-1, -1, 0, 0}, {1, 1, 0, 0}, {0.64, 0.76, 0, 0}},
    /* Hopalong: Barry Martin's map, the HoloViz gallery's numbers */
    {3, {0, 0, 0, 0}, {10, 10, 10, 0}, {9.8, 4.1, 3.8, 0}},
};

int
attractor_nparams (int kind)
{
    return kinds[kind].nparams;
}

/* a short decimal as number_t (long double on x86) reads back as typed
   in dialogs and files, where the double nearest it would not */
static number_t
tidy (double v)
{
    char buf[40];
    sprintf (buf, "%.10g", v);
    return (number_t) strtold (buf, NULL);
}

void
attractor_defaults (int kind, number_t p[4])
{
    int i;
    for (i = 0; i < 4; i++)
        p[i] = tidy (kinds[kind].def[i]);
}

/* sine to about 1e-8, several times faster than libm's: an attractor
 * needs millions of them a frame, and its picture is a statistic of the
 * orbit, which no exact sine would make any more right */
static INLINE double
fsin (double x)
{
    double x2;
    x -= 6.283185307179586 * floor (x * 0.15915494309189535 + 0.5);
    if (x > 1.5707963267948966)
        x = 3.141592653589793 - x;
    else if (x < -1.5707963267948966)
        x = -3.141592653589793 - x;
    x2 = x * x;
    return x * (1 + x2 * (-1.6666666666666666e-1 + x2 * (8.3333333333333332e-3 + x2 * (-1.9841269841269841e-4 + x2 * (2.7557319223985893e-6 + x2 * (-2.5052108385441720e-8 + x2 * 1.6059043836821613e-10))))));
}

#define fcos(x) fsin ((x) + 1.5707963267948966)

/* one step of the map */
#define STEP_CLIFFORD nx = fsin (a * y) + c * fcos (a * x); ny = fsin (b * x) + d * fcos (b * y);
#define STEP_DEJONG nx = fsin (a * y) - fcos (b * x); ny = fsin (c * x) - fcos (d * y);
#define STEP_SVENSSON nx = d * fsin (a * x) - fsin (b * y); ny = c * fcos (a * x) + fcos (b * y);
#define STEP_BEDHEAD nx = fsin (x * y / b) * y + fcos (a * x - y); ny = x + fsin (y) / b;
#define STEP_HOPALONG nx = y - (x < 0 ? -1 : 1) * sqrt (fabs (b * x - c)); ny = a - x;

/* Bedhead divides by b */
static void
safeparams (int kind, const number_t p[4], double q[4])
{
    int i;
    for (i = 0; i < 4; i++)
        q[i] = p[i];
    if (kind == ATTR_BEDHEAD && fabs (q[1]) < 0.05)
        q[1] = q[1] < 0 ? -0.05 : 0.05;
}

/* n steps from (*px, *py); each point visited is handed to VISIT */
#define RUNLOOP(STEP, VISIT) \
    for (; n > 0; n--) { \
        double nx, ny; \
        STEP \
        x = nx, y = ny; \
        VISIT \
    }
#define RUN(kind, VISIT) \
    switch (kind) { \
        case ATTR_CLIFFORD: RUNLOOP (STEP_CLIFFORD, VISIT) break; \
        case ATTR_DEJONG: RUNLOOP (STEP_DEJONG, VISIT) break; \
        case ATTR_SVENSSON: RUNLOOP (STEP_SVENSSON, VISIT) break; \
        case ATTR_BEDHEAD: RUNLOOP (STEP_BEDHEAD, VISIT) break; \
        default: RUNLOOP (STEP_HOPALONG, VISIT) break; \
    }

#define ESCAPED(x, y) (!((x) > -1e6 && (x) < 1e6 && (y) > -1e6 && (y) < 1e6))

/* plain steps, to settle on the attractor; 0 if the orbit runs away */
static int
settle (int kind, const double q[4], double *px, double *py, long n)
{
    double a = q[0], b = q[1], c = q[2], d = q[3], x = *px, y = *py;
    RUN (kind,;);
    *px = x, *py = y;
    return !ESCAPED (x, y);
}

static int
bounds (int kind, const double q[4], double *minx, double *maxx, double *miny, double *maxy, long npoints)
{
    double a = q[0], b = q[1], c = q[2], d = q[3], x = 0.1, y = 0.1;
    double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
    long n;
    if (!settle (kind, q, &x, &y, 1000))
        return 0;
    n = npoints;
    RUN (kind, if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;);
    if (ESCAPED (x, y) || ESCAPED (x0, y0) || ESCAPED (x1, y1))
        return 0;
    *minx = x0, *maxx = x1, *miny = y0, *maxy = y1;
    return 1;
}

static int
cmpdouble (const void *a, const void *b)
{
    double x = *(const double *) a, y = *(const double *) b;
    return x < y ? -1 : x > y;
}

/* the view round all but the outermost FITTRIM of the points on either
 * side, so a few stray points far out do not shrink the cloud to a speck */
#define FITPOINTS 100000
#define FITTRIM 0.002
int
attractor_fit (int kind, const number_t p[4], vinfo * v)
{
    double q[4], x = 0.1, y = 0.1, x0, x1, y0, y1;
    double *xs, *ys;
    int i, lo = (int) (FITPOINTS * FITTRIM), hi = FITPOINTS - 1 - lo, ok = 0;
    safeparams (kind, p, q);
    if (!settle (kind, q, &x, &y, 1000))
        return 0;
    xs = (double *) malloc (sizeof (double) * FITPOINTS);
    ys = (double *) malloc (sizeof (double) * FITPOINTS);
    if (xs != NULL && ys != NULL) {
        double a = q[0], b = q[1], c = q[2], d = q[3];
        long n = FITPOINTS;
        i = 0;
        RUN (kind, xs[i] = x; ys[i] = y; i++;);
        if (!ESCAPED (x, y)) {
            qsort (xs, FITPOINTS, sizeof (double), cmpdouble);
            qsort (ys, FITPOINTS, sizeof (double), cmpdouble);
            x0 = xs[lo], x1 = xs[hi], y0 = ys[lo], y1 = ys[hi];
            if (x1 - x0 > 1e-9 && y1 - y0 > 1e-9 && !ESCAPED (x0, y0) && !ESCAPED (x1, y1)) {
                v->cr = (x0 + x1) / 2;
                v->ci = (y0 + y1) / 2;
                v->rr = (x1 - x0) * 1.12;
                v->ri = (y1 - y0) * 1.12;
                ok = 1;
            }
        }
    }
    free (xs);
    free (ys);
    return ok;
}

static double
rnd (unsigned int *seed)
{
    *seed = *seed * 1103515245u + 12345u;
    return ((*seed >> 8) & 0xffffff) / (double) 0x1000000;
}

/* the largest Lyapunov exponent, from a second orbit kept 1e-9 away */
static double
lyapunov (int kind, const double q[4], double x, double y, long steps)
{
    double a = q[0], b = q[1], c = q[2], d = q[3];
    double sum = 0, d0 = 1e-9;
    double ex = x + d0, ey = y;
    long i;
    for (i = 0; i < steps; i++) {
        double dx, dy, dist;
        double sx, sy;
        long n = 1;
        RUN (kind,;);
        sx = x, sy = y;
        x = ex, y = ey, n = 1;
        RUN (kind,;);
        ex = x, ey = y;
        x = sx, y = sy;
        if (ESCAPED (x, y) || ESCAPED (ex, ey))
            return -1;
        dx = ex - x, dy = ey - y;
        dist = sqrt (dx * dx + dy * dy);
        if (dist == 0)
            dist = 1e-300, dx = d0;
        sum += log (dist / d0);
        ex = x + dx * d0 / dist, ey = y + dy * d0 / dist;
    }
    return sum / steps;
}

/* random parameters, kept only for a chaotic orbit (Lyapunov exponent
 * above 0.05) whose points spread over a good part of a 48x48 grid on
 * their bounding box (a fifth of it at least): no fixed points, cycles,
 * thin curves or orbits running off */
int
attractor_random (int kind, number_t p[4], unsigned int *seed)
{
    const struct kindinfo *k = kinds + kind;
    static unsigned char grid[48 * 48];
    int tries;
    for (tries = 0; tries < 4000; tries++) {
        double q[4], x = 0.1, y = 0.1, x0, x1, y0, y1;
        number_t r[4];
        int i, filled = 0;
        for (i = 0; i < 4; i++)
            r[i] = i < k->nparams ? k->lo[i] + (k->hi[i] - k->lo[i]) * rnd (seed) : 0;
        /* two decimals, easy to read and type */
        for (i = 0; i < 4; i++)
            r[i] = floor (r[i] * 100 + 0.5) / 100;
        safeparams (kind, r, q);
        if (!settle (kind, q, &x, &y, 500))
            continue;
        if (lyapunov (kind, q, x, y, 2000) < 0.05)
            continue;
        if (!bounds (kind, q, &x0, &x1, &y0, &y1, 20000) || x1 - x0 < 0.05 || y1 - y0 < 0.05)
            continue;
        memset (grid, 0, sizeof (grid));
        {
            double a = q[0], b = q[1], c = q[2], d = q[3];
            double sx = 47.999 / (x1 - x0), sy = 47.999 / (y1 - y0);
            long n = 20000;
            RUN (kind, if (x >= x0 && x <= x1 && y >= y0 && y <= y1) grid[(int) ((y - y0) * sy) * 48 + (int) ((x - x0) * sx)] = 1;);
        }
        for (i = 0; i < 48 * 48; i++)
            filled += grid[i];
        if (filled < 48 * 48 / 5)
            continue;
        for (i = 0; i < 4; i++)
            p[i] = tidy (r[i]);
        return 1;
    }
    return 0;
}

/* the cloud being counted in one zooming engine */
struct attrstate
{
    int width, height;
    float *hist;
    double x, y;                /* where the orbit is */
    double total, hits, target; /* points made, those in the view, and enough */
    int version, kind;
    vrect rs;                   /* the view counted */
    double phase;               /* drift's clock, in seconds */
    int lutpversion, lutnamed;  /* what the colours were made for */
    struct palette *lutpalette;
    unsigned int lut[LUTSIZE + 1];      /* pixel values from black (0) up */
};

void
attractor_free (void *data)
{
    struct attrstate *s = (struct attrstate *) data;
    if (s == NULL)
        return;
    free (s->hist);
    free (s);
}

static int
istruecolor (const struct palette *p)
{
    return p->type & (TRUECOLOR | TRUECOLOR24 | TRUECOLOR16);
}

static unsigned int
packrgb (const struct palette *p, int r, int g, int b)
{
    const struct truec *t = &p->info.truec;
    unsigned int rm = t->rmask >> t->rshift, gm = t->gmask >> t->gshift, bm = t->bmask >> t->bshift;
    return ((r * rm / 255) << t->rshift) | ((g * gm / 255) << t->gshift) | ((b * bm / 255) << t->bshift);
}

static void
unpackrgb (const struct palette *p, unsigned int v, double *r, double *g, double *b)
{
    const struct truec *t = &p->info.truec;
    unsigned int rm = t->rmask >> t->rshift, gm = t->gmask >> t->gshift, bm = t->bmask >> t->bshift;
    *r = rm ? ((v & t->rmask) >> t->rshift) * 255.0 / rm : 0;
    *g = gm ? ((v & t->gmask) >> t->gshift) * 255.0 / gm : 0;
    *b = bm ? ((v & t->bmask) >> t->bshift) * 255.0 / bm : 0;
}

/* where a named palette's loop is brightest, from its dark start: half
 * way round for most, a little further for Ember's white heat */
static double
brightest (int named)
{
    static double where[64];
    static int known[64];
    if (named < 0 || named >= 64)
        return 0.5;
    if (!known[named]) {
        int i, r, g, b;
        double best = -1;
        for (i = 1; i < 256; i++) {
            double t = i / 256.0, lum;
            namedpalettecolor (named, t, &r, &g, &b);
            lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
            if (lum > best + 1e-9)
                best = lum, where[named] = t;
        }
        known[named] = 1;
    }
    return where[named];
}

/* the colour of density level t (0 to 1): out of black into the named
 * palette's darkest colour over the first fifth, then up its loop to its
 * brightest.  Without a named palette, the palette's own first
 * entries, smoothly, the same way. */
static void
levelcolor (const struct palette *p, int named, double t, int *r, int *g, int *b)
{
    double fade = t < 0.2 ? t / 0.2 : 1, u = t < 0.2 ? 0 : (t - 0.2) / 0.8;
    double fr, fg, fb;
    fade = fade * fade * (3 - 2 * fade);
    if (named >= 0) {
        int ir, ig, ib;
        namedpalettecolor (named, brightest (named) * u, &ir, &ig, &ib);
        fr = ir, fg = ig, fb = ib;
    } else {
        int span = p->size - 1 < 16 ? p->size - 1 : 16;
        double f = u * (span - 1);
        int i = (int) f;
        double r0, g0, b0, r1, g1, b1;
        if (span < 1) {
            *r = *g = *b = (int) (255 * t);
            return;
        }
        if (i >= span - 1)
            i = span > 1 ? span - 2 : 0;
        f -= i;
        if (f > 1)
            f = 1;
        unpackrgb (p, p->pixels[1 + i], &r0, &g0, &b0);
        unpackrgb (p, p->pixels[1 + (span > 1 ? i + 1 : i)], &r1, &g1, &b1);
        fr = r0 + (r1 - r0) * f, fg = g0 + (g1 - g0) * f, fb = b0 + (b1 - b0) * f;
    }
    *r = (int) (fr * fade + 0.5);
    *g = (int) (fg * fade + 0.5);
    *b = (int) (fb * fade + 0.5);
}

static void
makelut (struct attrstate *s, struct palette *p, int named)
{
    int i;
    s->lutpalette = p;
    s->lutpversion = p->version;
    s->lutnamed = named;
    for (i = 0; i <= LUTSIZE; i++) {
        double t = pow (i / (double) LUTSIZE, TONEGAMMA);
        if (i == 0) {
            s->lut[i] = istruecolor (p) ? packrgb (p, 0, 0, 0) : p->pixels[0];
        } else if (istruecolor (p)) {
            int r, g, b;
            levelcolor (p, named, t, &r, &g, &b);
            s->lut[i] = packrgb (p, r, g, b);
        } else {
            /* 256 colours and iteration images: the palette's first
               entries, as the named palettes lay their gradients out */
            int span = p->size - 1 < 16 ? p->size - 1 : 16;
            int idx = span < 1 ? 0 : 1 + (int) (t * (span - 1) + 0.5);
            s->lut[i] = p->pixels[idx];
        }
    }
}

static void
reset (struct attrstate *s, int kind, const double q[4])
{
    memset (s->hist, 0, sizeof (float) * s->width * s->height);
    s->total = s->hits = 0;
    s->x = 0.1, s->y = 0.1;
    if (!settle (kind, q, &s->x, &s->y, 1000))
        s->x = 0.1, s->y = 0.1;
}

/* npoints more points into the counts */
static void
count (struct attrstate *s, int kind, const double q[4], const vrect * rs, long npoints)
{
    double a = q[0], b = q[1], c = q[2], d = q[3], x = s->x, y = s->y;
    double sx = s->width / (rs->mc - rs->nc), sy = s->height / (rs->mi - rs->ni);
    double ox = rs->nc, oy = rs->ni;
    double w = s->width, h = s->height;
    int width = s->width;
    float *hist = s->hist;
    long hits = 0;
    s->total += npoints;
    while (npoints > 0) {
        long n = npoints < CHUNK ? npoints : CHUNK;
        npoints -= n;
        {
            RUN (kind, {
                 double px = (x - ox) * sx;
                 double py = (y - oy) * sy;
                 if (px >= 0 && px < w && py >= 0 && py < h)
                    { hist[(int) py * width + (int) px] += 1.0f; hits++; }}
            );
        }
        if (ESCAPED (x, y) || x != x || y != y) {
            /* a drift through a range where the orbit runs off: start again */
            x = 0.1, y = 0.1;
        }
    }
    s->x = x, s->y = y;
    s->hits += hits;
}

/* enough points in the view, or, zoomed in far, enough made in all */
#define DONE(s) ((s)->hits >= (s)->target || (s)->total >= (s)->target * MAXSPREAD)

static void
draw (struct attrstate *s, struct image *img)
{
    int xx, yy, w = s->width, h = s->height, bpp = img->bytesperpixel;
    float maxv = 0, *hp;
    double scale;
    for (hp = s->hist; hp < s->hist + w * h; hp++)
        if (*hp > maxv)
            maxv = *hp;
    scale = maxv > 0 ? LUTSIZE / log (1.0 + maxv) : 0;
    /* the brightest colour for the densest few pixels (BRIGHTPART of the
       cloud), not only the single densest, so the core glows */
    if (maxv > 0) {
        static int levels[LUTSIZE + 1];
        int npix = 0, l, acc = 0;
        memset (levels, 0, sizeof (levels));
        for (hp = s->hist; hp < s->hist + w * h; hp++)
            if (*hp > 0) {
                l = (int) (log (1.0 + *hp) * scale);
                levels[l > LUTSIZE ? LUTSIZE : l]++;
                npix++;
            }
        for (l = LUTSIZE; l > LUTSIZE / 4; l--) {
            acc += levels[l];
            if (acc > npix * BRIGHTPART)
                break;
        }
        scale *= LUTSIZE / (double) l;
    }
    for (yy = 0; yy < h; yy++) {
        unsigned char *line = img->currlines[yy];
        const float *row = s->hist + yy * w;
        for (xx = 0; xx < w; xx++) {
            float v = row[xx];
            unsigned int pix;
            if (v <= 0)
                pix = s->lut[0];
            else {
                int l = (int) (log (1.0 + v) * scale + 0.5);
                pix = s->lut[l < 1 ? 1 : l > LUTSIZE ? LUTSIZE : l];
            }
            switch (bpp) {
                case 1:
                    line[xx] = (unsigned char) pix;
                    break;
                case 2:
                    ((unsigned short *) line)[xx] = (unsigned short) pix;
                    break;
                case 3:
                    line[3 * xx] = pix & 255;
                    line[3 * xx + 1] = (pix >> 8) & 255;
                    line[3 * xx + 2] = (pix >> 16) & 255;
                    break;
                default:
                    ((unsigned int *) line)[xx] = pix;
                    break;
            }
        }
    }
}

static const double driftspeed[4] = { 0.131, 0.097, 0.071, 0.113 };    /* radians a second */
static const double driftphase[4] = { 0.0, 1.9, 3.7, 5.3 };

int
attractor_doit (struct filter *f, void **state, int flags, int time)
{
    struct attrstate *s = (struct attrstate *) *state;
    struct fractal_context *fc = f->fractalc;
    struct image *img = f->image;
    int kind = ATTRKIND (fc->currentformula);
    int slow = fc->slowmode, drift = fc->attrdrift;
    number_t p[4];
    double q[4];
    int i, ret = CHANGED;
    (void) flags;

    if (s == NULL || s->width != img->width || s->height != img->height) {
        if (s == NULL) {
            s = (struct attrstate *) calloc (1, sizeof (*s));
            if (s == NULL)
                return 0;
            s->version = -1;
            *state = s;
        }
        free (s->hist);
        s->width = img->width, s->height = img->height;
        s->hist = (float *) malloc (sizeof (float) * s->width * s->height);
        if (s->hist == NULL) {
            s->width = s->height = 0;
            return 0;
        }
        s->version = -1;
    }
    if (s->lutpalette != img->palette || s->lutpversion != img->palette->version || s->lutnamed != fc->namedpal)
        makelut (s, img->palette, fc->namedpal);

    for (i = 0; i < 4; i++)
        p[i] = fc->attrp[kind][i];
    if (drift) {
        if (time > 0)
            s->phase += (time > 200000 ? 200000 : time) / 1e6;
        for (i = 0; i < kinds[kind].nparams; i++)
            p[i] += DRIFTAMP * (kinds[kind].hi[i] - kinds[kind].lo[i]) * (sin (s->phase * driftspeed[i] + driftphase[i]) - sin (driftphase[i]));
    }
    safeparams (kind, p, q);

    s->target = 2.0 * fc->maxiter * s->width * s->height;
    if (s->target < 4e6)
        s->target = 4e6;
    if (s->target > 2e9)
        s->target = 2e9;

    /* zooming moves the view without a new version */
    if (s->version != fc->version || s->kind != kind || s->rs.nc != fc->rs.nc || s->rs.mc != fc->rs.mc || s->rs.ni != fc->rs.ni || s->rs.mi != fc->rs.mi) {
        s->version = fc->version;
        s->kind = kind;
        s->rs = fc->rs;
        reset (s, kind, q);
    }

    if (slow) {
        /* rendering: everything at once, the same each time */
        if (drift) {
            reset (s, kind, q);
            count (s, kind, q, &fc->rs, (long) (s->target / 4));
            ret |= ANIMATION;
        } else
            while (!DONE (s))
                count (s, kind, q, &fc->rs, CHUNK * 32);
    } else {
        clock_t start = clock ();
        if (drift) {
            /* DRIFTPOINTS a pixel a frame are plenty, with the counts of
               the frames before fading in */
            float *hp, fade = DRIFTFADE;
            double want = (double) DRIFTPOINTS * s->width * s->height;
            for (hp = s->hist; hp < s->hist + s->width * s->height; hp++)
                *hp *= fade;
            s->total = s->hits = 0;
            do
                count (s, kind, q, &fc->rs, CHUNK * 4);
            while (s->total < want && clock () - start < FRAMEBUDGET && clock () >= start);
            ret |= ANIMATION;
        } else if (!DONE (s)) {
            do
                count (s, kind, q, &fc->rs, CHUNK * 4);
            while (!DONE (s) && clock () - start < FRAMEBUDGET && clock () >= start);
            ret |= ANIMATION;
        }
    }
    draw (s, img);
    return ret;
}
