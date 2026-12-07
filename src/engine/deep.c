/*
 *     XaoS, a fast portable realtime fractal zoomer
 *     Deep zoom, for the Asciiverse build: Copyright (C) 2026 David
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
 *
 * Deep zoom into the Mandelbrot set (deep.h).
 *
 * The high precision numbers are fixed point, a few dozen 32-bit limbs,
 * which is all one Mandelbrot orbit needs: adding, subtracting and
 * multiplying numbers below 2^32.  Only the reference orbit is computed
 * with them, one orbit a view, so speed matters little.
 *
 * The frame: in a deep view the fractal context's view and everything
 * the engine holds in its coordinates are relative to the deep origin.
 * deep_check moves the frame when the view gets deep (the origin becomes
 * the centre), when it wanders far from the origin (rebase) and back to
 * absolute coordinates when it is shallow again; the caller shifts what
 * it holds in the old frame by the same amount, and the zooming engine
 * shifts its own tables (zoom.c), so no pixel is lost on the way.
 *
 * The reference: perturbation needs one orbit that stays bounded at least
 * as long as the pixels'.  The nucleus of a minibrot in or near the view
 * is periodic, so it never escapes: deep_prepare finds the lowest period
 * of a nucleus near the view with a ball around the centre (the first
 * iteration whose ball holds 0; Robert Munafo's and Claude Heiland-Allen's
 * method), then the nucleus itself by Newton's method on z_p(c) = 0, and
 * keeps its orbit for one period.  Pixels wrap round it, rebasing when
 * they come closer to 0 than to the reference (Zhuoran's rebasing, 2021),
 * so the one reference serves every pixel without glitches.
 */
#include <config.h>
#include <fconfig.h>
#include <aconfig.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include <filter.h>
#include <fractal.h>
#include <deep.h>

#ifdef HAVE_LONG_DOUBLE
#define NUM_EPS LDBL_EPSILON
#define NUM_MIN_EXP LDBL_MIN_EXP
#define NUM_LDEXP(x, e) ldexpl (x, e)
#define NUM_FLOOR(x) floorl (x)
#else
#define NUM_EPS DBL_EPSILON
#define NUM_MIN_EXP DBL_MIN_EXP
#define NUM_LDEXP(x, e) ldexp (x, e)
#define NUM_FLOOR(x) floor (x)
#endif

/* When the view goes deep, by number_t's own precision (its epsilon:
   1.1e-19 for x87's long double, 2.2e-16 for double):
   - DEEP_STATIC: any view smaller than this, a position loaded or typed.
     Just below the deepest example position (1.18e-16), which renders
     as it always did;
   - DEEP_MOVING: while zooming or flying, where number_t starts to show
     its steps on a 1024 pixel picture, so the switch is never seen;
   - DEEP_OFF: back to plain coordinates, well above both. */
#define DEEP_STATIC ((number_t) (900 * NUM_EPS))
#define DEEP_MOVING ((number_t) (16000 * NUM_EPS))
#define DEEP_OFF ((number_t) (1000000 * NUM_EPS))
/* the origin moves to the view when the view is this many sizes away */
#define DEEP_REBASE 64
/* the reference must be within this many pixels of the view.  Delta c,
   their difference plus the pixel's offset, is a number_t either way, but
   a far reference makes the linear steps' d -> A d + B dc the difference
   of two large terms, and their small errors grow with it: at 1e15
   pixels a frame came out a few iterations off here and there, at 1e9 it
   was still exact.  A search for a nearer one costs a few milliseconds. */
#define DEEP_LIMIT ((number_t) 1e6)

struct deepref deepref;

/* ---------------------------------------------------------------------
 * High precision fixed point
 */

void
hp_zero (hpnum * r)
{
    memset (r, 0, sizeof (*r));
}

int
hp_iszero (const hpnum * a, int p)
{
    int i;
    for (i = 0; i < p; i++)
        if (a->l[i])
            return 0;
    return 1;
}

void
hp_fromn (hpnum * r, number_t x, int p)
{
    int i;
    r->neg = x < 0;
    if (x < 0)
        x = -x;
    if (!(x < 4294967296.0))    /* also NaN */
        x = 0;
    for (i = 0; i < p; i++) {
        number_t t = NUM_FLOOR (x);
        r->l[i] = (uint32_t) t;
        x = (x - t) * 4294967296.0;
    }
}

number_t
hp_ton (const hpnum * a, int p)
{
    int i, i0;
    number_t v = 0;
    for (i0 = 0; i0 < p && !a->l[i0]; i0++);
    for (i = p - 1 < i0 + 3 ? p - 1 : i0 + 3; i >= i0; i--)
        v += NUM_LDEXP ((number_t) a->l[i], -32 * i);
    return a->neg ? -v : v;
}

/* |a| compared with |b| */
static int
hp_cmpmag (const hpnum * a, const hpnum * b, int p)
{
    int i;
    for (i = 0; i < p; i++)
        if (a->l[i] != b->l[i])
            return a->l[i] < b->l[i] ? -1 : 1;
    return 0;
}

/* r = |a| + |b| or |a| - |b| (|a| >= |b|) */
static void
hp_addmag (hpnum * r, const hpnum * a, const hpnum * b, int p)
{
    uint64_t c = 0;
    int i;
    for (i = p - 1; i >= 0; i--) {
        c += (uint64_t) a->l[i] + b->l[i];
        r->l[i] = (uint32_t) c;
        c >>= 32;
    }
}

static void
hp_submag (hpnum * r, const hpnum * a, const hpnum * b, int p)
{
    int64_t c = 0;
    int i;
    for (i = p - 1; i >= 0; i--) {
        c += (int64_t) a->l[i] - b->l[i];
        r->l[i] = (uint32_t) c;
        c = c < 0 ? -1 : 0;
    }
}

static void
hp_addsigned (hpnum * r, const hpnum * a, const hpnum * b, int bneg, int p)
{
    if (a->neg == bneg) {
        r->neg = bneg;
        hp_addmag (r, a, b, p);
    } else if (hp_cmpmag (a, b, p) >= 0) {
        r->neg = a->neg;
        hp_submag (r, a, b, p);
    } else {
        r->neg = bneg;
        hp_submag (r, b, a, p);
    }
}

void
hp_add (hpnum * r, const hpnum * a, const hpnum * b, int p)
{
    hp_addsigned (r, a, b, b->neg, p);
}

void
hp_sub (hpnum * r, const hpnum * a, const hpnum * b, int p)
{
    hp_addsigned (r, a, b, !b->neg, p);
}

/* r = a * b, the product's first p limbs (one more column for rounding);
   each column is summed in 96 bits, two 64-bit words, so it needs no
   128-bit type */
void
hp_mul (hpnum * r, const hpnum * a, const hpnum * b, int p)
{
    uint32_t out[HPLIMBS];
    uint64_t clo = 0, chi = 0;
    int k;
    for (k = p; k >= 0; k--) {
        uint64_t lo = clo, hi = chi;
        int i = k - (p - 1) > 0 ? k - (p - 1) : 0;
        int iend = k < p - 1 ? k : p - 1;
        for (; i <= iend; i++) {
            uint64_t t = (uint64_t) a->l[i] * b->l[k - i];
            lo += t;
            hi += lo < t;
        }
        if (k < p)
            out[k] = (uint32_t) lo;
        clo = (lo >> 32) | (hi << 32);
        chi = hi >> 32;
    }
    memcpy (r->l, out, p * sizeof (uint32_t));
    r->neg = a->neg ^ b->neg;
}

static void
hp_divsmall (hpnum * r, uint32_t d, int p)
{
    uint64_t rem = 0;
    int i;
    for (i = 0; i < p; i++) {
        rem = (rem << 32) | r->l[i];
        r->l[i] = (uint32_t) (rem / d);
        rem %= d;
    }
}

/* the fraction times d; returns what passed into the integer part */
static uint32_t
hp_mulfrac (hpnum * r, uint32_t d, int p)
{
    uint64_t c = 0;
    int i;
    for (i = p - 1; i >= 1; i--) {
        c += (uint64_t) r->l[i] * d;
        r->l[i] = (uint32_t) c;
        c >>= 32;
    }
    return (uint32_t) c;
}

/* a decimal number: [-+]digits[.digits][e[-+]digits], as precise as it
   is written (up to HPLIMBS); returns 0 if it is not one */
int
hp_parse (hpnum * r, const char *s)
{
    char digits[1200];
    int n = 0, point = -1, neg = 0, e = 0, i;
    hp_zero (r);
    while (*s == ' ')
        s++;
    if (*s == '-' || *s == '+')
        neg = *s++ == '-';
    for (; (*s >= '0' && *s <= '9') || *s == '.'; s++) {
        if (*s == '.') {
            if (point >= 0)
                return 0;
            point = n;
        } else if (n < (int) sizeof (digits))
            digits[n++] = *s - '0';
        else if (point < 0)
            return 0;
    }
    if (!n)
        return 0;
    if (point < 0)
        point = n;
    if (*s == 'e' || *s == 'E') {
        int eneg = 0;
        s++;
        if (*s == '-' || *s == '+')
            eneg = *s++ == '-';
        if (*s < '0' || *s > '9')
            return 0;
        for (; *s >= '0' && *s <= '9'; s++)
            if (e < 100000)
                e = e * 10 + *s - '0';
        if (eneg)
            e = -e;
    }
    while (*s == ' ')
        s++;
    if (*s)
        return 0;
    /* 0.d1d2...dn by Horner from the last digit, then times 10^(point+e) */
    for (i = n - 1; i >= 0; i--) {
        r->l[0] += digits[i];
        hp_divsmall (r, 10, HPLIMBS);
    }
    e += point;
    if (e > 9)
        return 0;
    for (; e > 0; e--) {
        uint32_t c = hp_mulfrac (r, 10, HPLIMBS);
        r->l[0] = r->l[0] * 10 + c;
    }
    for (; e < 0 && !hp_iszero (r, HPLIMBS); e++)
        hp_divsmall (r, 10, HPLIMBS);
    r->neg = neg && !hp_iszero (r, HPLIMBS);
    return 1;
}

/* a with digits decimals, rounded */
void
hp_print (char *buf, size_t size, const hpnum * a, int digits)
{
    hpnum t = *a, h;
    char *d;
    int i;
    if (digits < 1)
        digits = 1;
    if (digits > 1000)
        digits = 1000;
    d = (char *) malloc (digits + 1);
    if (d == NULL) {
        snprintf (buf, size, "0");
        return;
    }
    /* add half of the last digit, for rounding */
    hp_zero (&h);
    h.l[0] = 5;
    for (i = 0; i <= digits; i++)
        hp_divsmall (&h, 10, HPLIMBS);
    hp_addmag (&t, &t, &h, HPLIMBS);
    for (i = 0; i < digits; i++)
        d[i] = '0' + hp_mulfrac (&t, 10, HPLIMBS);
    d[digits] = 0;
    snprintf (buf, size, "%s%u.%s", a->neg && !hp_iszero (a, HPLIMBS) ? "-" : "", (unsigned) t.l[0], d);
    free (d);
}

/* ---------------------------------------------------------------------
 * The frame
 */

int
deep_frameok (const struct fractal_context *c)
{
    return c->currentformula == formulas && c->mandelbrot && !c->plane;
}

number_t
deep_minsize (void)
{
    /* where the high precision runs out: 96 bits of 3200 kept for the
       pixels.  With double, the squares of the smallest deltas, a pixel
       to the 2, must stay above its exponent's end near 1e-308 */
    return NUM_MIN_EXP < -10000 ? (number_t) 1e-900L : (number_t) 1e-140;
}

static number_t
deep_size (const struct fractal_context *c)
{
    number_t xs = DEEP_FABS (c->s.rr), ys = DEEP_FABS (c->s.ri * c->windowwidth / c->windowheight);
    return xs > ys ? xs : ys;
}

/* decimals that tell this view's neighbouring pixels apart, and some */
int
deep_digits (const struct fractal_context *c)
{
    number_t size = deep_size (c);
    int d = 8;
    if (size > 0 && size < 1)
        d += (int) ceil ((double) -DEEP_LOG10 (size));
    return d;
}

void
deep_setframe (struct fractal_context *c, int deep, const hpnum * re, const hpnum * im, number_t * dx, number_t * dy)
{
    hpnum o, n, d;
    if (c->deep)
        o = c->dre;
    else
        hp_zero (&o);
    if (deep)
        n = *re;
    else
        hp_zero (&n);
    hp_sub (&d, &n, &o, HPLIMBS);
    *dx = hp_ton (&d, HPLIMBS);
    if (c->deep)
        o = c->dim;
    else
        hp_zero (&o);
    if (deep)
        n = *im;
    else
        hp_zero (&n);
    hp_sub (&d, &n, &o, HPLIMBS);
    *dy = hp_ton (&d, HPLIMBS);
    c->s.cr -= *dx;
    c->s.ci -= *dy;
    c->deep = deep;
    if (deep) {
        c->dre = *re;
        c->dim = *im;
    }
}

/* the view's frame is absolute from now on (the view is set anew) */
void
deep_off (struct fractal_context *c)
{
    c->deep = 0;
}

void
deep_originn (const struct fractal_context *c, number_t * re, number_t * im)
{
    if (c->deep) {
        *re = hp_ton (&c->dre, HPLIMBS);
        *im = hp_ton (&c->dim, HPLIMBS);
    } else
        *re = *im = 0;
}

/* the centre of the view, in full */
void
deep_absolute (const struct fractal_context *c, hpnum * re, hpnum * im)
{
    hpnum t;
    hp_fromn (re, c->s.cr, HPLIMBS);
    hp_fromn (im, c->s.ci, HPLIMBS);
    if (c->deep) {
        t = *re;
        hp_add (re, &c->dre, &t, HPLIMBS);
        t = *im;
        hp_add (im, &c->dim, &t, HPLIMBS);
    }
}

/* Called before each frame; moving: zooming or flying; pinned: a flight
   to a deep place, whose frame stays put.  Returns 1 when the frame
   moved, by dx and dy, to be taken off whatever the caller holds in it. */
int
deep_check (struct fractal_context *c, int moving, int pinned, number_t * dx, number_t * dy)
{
    number_t size = deep_size (c);
    hpnum re, im;
    if (!c->deep) {
        if (!deep_frameok (c) || !(size > 0))
            return 0;
        if (size < DEEP_STATIC || (moving && size < DEEP_MOVING)) {
            deep_absolute (c, &re, &im);
            deep_setframe (c, 1, &re, &im, dx, dy);
            return 1;
        }
        return 0;
    }
    if (!deep_frameok (c) || (!pinned && size > DEEP_OFF)) {
        deep_setframe (c, 0, NULL, NULL, dx, dy);
        return 1;
    }
    if (size < deep_minsize ()) {
        number_t m = deep_minsize () / size;
        c->s.rr *= m;
        c->s.ri *= m;
    }
    if (!pinned && (DEEP_FABS (c->s.cr) > DEEP_REBASE * size || DEEP_FABS (c->s.ci) > DEEP_REBASE * size)) {
        deep_absolute (c, &re, &im);
        deep_setframe (c, 1, &re, &im, dx, dy);
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------------
 * The reference orbit
 */

static int
deep_limbs (number_t h)
{
    int p = 3;
    if (h > 0 && h < 1)
        p = (int) ((-DEEP_LOG (h) / log (2.0) + 64) / 32) + 2;
    if (p < 3)
        p = 3;
    if (p > HPLIMBS)
        p = HPLIMBS;
    return p;
}

/* z = z^2 + c */
static void
hp_step (hpnum * zr, hpnum * zi, const hpnum * cr, const hpnum * ci, int p)
{
    hpnum r2, i2, ri;
    hp_mul (&r2, zr, zr, p);
    hp_mul (&i2, zi, zi, p);
    hp_mul (&ri, zr, zi, p);
    hp_sub (zr, &r2, &i2, p);
    hp_add (zr, zr, cr, p);
    hp_add (zi, &ri, &ri, p);
    hp_add (zi, zi, ci, p);
}

static int
deep_alloc (int n)
{
    if (n + 1 > deepref.alloc) {
        number_t *zr = (number_t *) realloc (deepref.zr, (n + 1) * sizeof (number_t));
        number_t *zi;
        if (zr == NULL)
            return 0;
        deepref.zr = zr;
        zi = (number_t *) realloc (deepref.zi, (n + 1) * sizeof (number_t));
        if (zi == NULL)
            return 0;
        deepref.zi = zi;
        deepref.alloc = n + 1;
    }
    return 1;
}

/* the orbit of deepref.cre, cim: one period, or until it escapes or
   nmax iterations are done */
static int
deep_orbit (int nmax, int periodic, int p)
{
    hpnum zr, zi;
    int n;
    if (!deep_alloc (nmax))
        return 0;
    hp_zero (&zr);
    hp_zero (&zi);
    deepref.zr[0] = deepref.zi[0] = 0;
    deepref.escaped = 0;
    for (n = 1; n <= nmax; n++) {
        number_t r, i;
        hp_step (&zr, &zi, &deepref.cre, &deepref.cim, p);
        deepref.zr[n] = r = hp_ton (&zr, p);
        deepref.zi[n] = i = hp_ton (&zi, p);
        if (!periodic && r * r + i * i > 256) {
            deepref.escaped = 1;
            break;
        }
    }
    deepref.n = n > nmax ? nmax : n;
    deepref.periodic = periodic;
    deepref.prec = p;
    deepref.generation++;
    return 1;
}

/* the lowest period of a nucleus near the ball of radius r0 round c */
static int
deep_period (const hpnum * cr, const hpnum * ci, number_t r0, unsigned int maxiter, int p)
{
    hpnum zr, zi;
    number_t r = 0, az = 0;
    unsigned int n;
    hp_zero (&zr);
    hp_zero (&zi);
    for (n = 1; n <= maxiter; n++) {
        number_t a, b;
        hp_step (&zr, &zi, cr, ci, p);
        r = 2 * az * r + r * r + r0;
        a = hp_ton (&zr, p);
        b = hp_ton (&zi, p);
        az = DEEP_SQRT ((a * a + b * b));
        if (a * a + b * b < r * r)
            return (int) n;
        if (a * a + b * b > 4 || !(r < 1e30))
            return 0;
    }
    return 0;
}

/* Newton's method for the nucleus of period per near c; h is the pixel
   size, to know when to stop */
static int
deep_nucleus (hpnum * cr, hpnum * ci, int per, number_t h, int p)
{
    int k;
    for (k = 0; k < 64; k++) {
        hpnum zr, zi, t;
        number_t dr = 0, di = 0, a = 0, b = 0, q, xr, xi;
        int n;
        hp_zero (&zr);
        hp_zero (&zi);
        for (n = 0; n < per; n++) {
            number_t ndr = 2 * (a * dr - b * di) + 1;
            di = 2 * (a * di + b * dr);
            dr = ndr;
            hp_step (&zr, &zi, cr, ci, p);
            a = hp_ton (&zr, p);
            b = hp_ton (&zi, p);
        }
        /* step = z / dz */
        q = dr * dr + di * di;
        if (!(q > 0))
            return 0;
        xr = (a * dr + b * di) / q;
        xi = (b * dr - a * di) / q;
        if (!(xr == xr) || !(xi == xi) || DEEP_FABS (xr) > 4 || DEEP_FABS (xi) > 4)
            return 0;
        hp_fromn (&t, xr, p);
        hp_sub (cr, cr, &t, p);
        hp_fromn (&t, xi, p);
        hp_sub (ci, ci, &t, p);
        if (DEEP_FABS (xr) + DEEP_FABS (xi) < h * 1e-6)
            return 1;
    }
    return 0;
}

/* deepref's offsets for the context's origin */
static void
deep_offsets (struct fractal_context *c)
{
    hpnum d;
    hp_sub (&d, &c->dre, &deepref.cre, HPLIMBS);
    deepref.dx = hp_ton (&d, HPLIMBS);
    hp_sub (&d, &c->dim, &deepref.cim, HPLIMBS);
    deepref.dy = hp_ton (&d, HPLIMBS);
    deepref.fre = c->dre;
    deepref.fim = c->dim;
    deepref.fdeep = 1;
    deepref.ore = hp_ton (&c->dre, HPLIMBS);
    deepref.oim = hp_ton (&c->dim, HPLIMBS);
}

static void
deep_search (struct fractal_context *c, number_t h, int p)
{
    hpnum cr, ci, t;
    number_t r0 = 0.5 * DEEP_SQRT (((c->rs.mc - c->rs.nc) * (c->rs.mc - c->rs.nc) + (c->rs.mi - c->rs.ni) * (c->rs.mi - c->rs.ni)));
    int per;
    deep_absolute (c, &cr, &ci);
    /* the reference's c holds no more than p limbs, as its orbit */
    memset (cr.l + p, 0, (HPLIMBS - p) * sizeof (uint32_t));
    memset (ci.l + p, 0, (HPLIMBS - p) * sizeof (uint32_t));
    per = deep_period (&cr, &ci, r0, c->maxiter, p);
    if (per > 0) {
        hpnum nr = cr, ni = ci;
        if (deep_nucleus (&nr, &ni, per, h, p)) {
            number_t ex, ey;
            hp_sub (&t, &nr, &cr, p);
            ex = hp_ton (&t, p);
            hp_sub (&t, &ni, &ci, p);
            ey = hp_ton (&t, p);
            if (DEEP_FABS (ex) + DEEP_FABS (ey) < DEEP_LIMIT * h / 4) {
                deepref.cre = nr;
                deepref.cim = ni;
                deepref.valid = deep_orbit (per, 1, p);
                deepref.maxiter = c->maxiter;
                deepref.tried = 0;
                return;
            }
        }
    }
    /* no nucleus: the centre itself, as long as the iterations go */
    deepref.cre = cr;
    deepref.cim = ci;
    deepref.valid = deep_orbit (c->maxiter, 0, p);
    deepref.maxiter = c->maxiter;
    deepref.tried = h;
}

/* The bivariate linear approximation (Zhuoran, 2021; as Claude
   Heiland-Allen describes it): while d is small next to Z, d^2 is
   nothing beside 2 Z d, and an iteration is linear in d and dc,
   d -> 2 Z_m d + dc.  Linear steps compose: x then y is
   d -> (Ay Ax) d + (Ay Bx + By) dc, good while d stays inside x's radius
   and lands inside y's.  The table holds steps of 1, 2, 4, ... iterations,
   so a pixel deep inside a long orbit skips most of it in a few big
   steps, and comes out exactly where plain iterations would have taken
   it, give or take DEEP_EPS.  2^-40 was measured against a brute-force
   render: images that cannot be told apart from 2^-56 (one pixel in a
   hundred in the busiest views differs by a few iterations), at half the
   time. */
#define DEEP_EPS ((number_t) (1.0 / 1099511627776.0))   /* 2^-40 */

static void
deep_bla (number_t dcmax)
{
    int n = deepref.n, k, j, total = 0, count = n - 1;
    struct deepbla *b;
    deepref.blalevels = 0;
    if (count < 1)
        return;
    for (k = 0; k < DEEP_BLALEVELS && count >= 1; k++, count /= 2) {
        deepref.blaoff[k] = total;
        deepref.blacount[k] = count;
        total += count;
    }
    if (total > deepref.blasize) {
        struct deepbla *nb = (struct deepbla *) realloc (deepref.bla, total * sizeof (struct deepbla));
        if (nb == NULL)
            return;
        deepref.bla = nb;
        deepref.blasize = total;
    }
    b = deepref.bla;
    /* single iterations, from Z_1 on (Z_0 is 0: d^2 is all there is) */
    for (j = 0; j < deepref.blacount[0]; j++) {
        number_t zr = deepref.zr[j + 1], zi = deepref.zi[j + 1];
        number_t az = DEEP_SQRT ((zr * zr + zi * zi));
        number_t r = DEEP_EPS * 2 * az;
        b[j].ar = 2 * zr;
        b[j].ai = 2 * zi;
        b[j].br = 1;
        b[j].bi = 0;
        b[j].r2 = r * r;
    }
    for (k = 1; k < DEEP_BLALEVELS && k < 32 && deepref.blacount[k - 1] >= 2; k++) {
        struct deepbla *lo = b + deepref.blaoff[k - 1], *hi = b + deepref.blaoff[k];
        if (!deepref.blacount[k])
            break;
        for (j = 0; j < deepref.blacount[k]; j++) {
            const struct deepbla *x = lo + 2 * j, *y = lo + 2 * j + 1;
            number_t ax = DEEP_SQRT ((x->ar * x->ar + x->ai * x->ai));
            number_t bx = DEEP_SQRT ((x->br * x->br + x->bi * x->bi));
            number_t rx = DEEP_SQRT (x->r2), ry = DEEP_SQRT (y->r2), r;
            hi[j].ar = y->ar * x->ar - y->ai * x->ai;
            hi[j].ai = y->ar * x->ai + y->ai * x->ar;
            hi[j].br = y->ar * x->br - y->ai * x->bi + y->br;
            hi[j].bi = y->ar * x->bi + y->ai * x->br + y->bi;
            r = ax > 0 ? (ry - bx * dcmax) / ax : 0;
            if (r > rx)
                r = rx;
            if (!(r > 0))
                r = 0;
            hi[j].r2 = r * r;
        }
    }
    deepref.blalevels = k;
    deepref.bladc = dcmax;
    deepref.blagen = deepref.generation;
}

void
deep_prepare (struct fractal_context *c, struct image *img)
{
    number_t h = (c->rs.mc - c->rs.nc) / img->width;
    int p = deep_limbs (h);
    if (deepref.valid) {
        number_t ex, ey;
        if (!deepref.fdeep || memcmp (&deepref.fre, &c->dre, sizeof (hpnum)) || memcmp (&deepref.fim, &c->dim, sizeof (hpnum)))
            deep_offsets (c);
        ex = DEEP_FABS (deepref.dx + c->s.cr);
        ey = DEEP_FABS (deepref.dy + c->s.ci);
        if (!(ex + ey < DEEP_LIMIT * h))
            deepref.valid = 0;
        else if (!deepref.periodic && !deepref.escaped && (unsigned int) deepref.n < c->maxiter)
            deepref.valid = 0;
        else if (!deepref.periodic && deepref.tried > 0 && h < deepref.tried / 1024)
            deepref.valid = 0;
        else if (deepref.prec < p) {
            /* the same c, more digits */
            deepref.valid = deep_orbit (deepref.periodic ? deepref.n : (int) c->maxiter, deepref.periodic, p);
            deepref.maxiter = c->maxiter;
        }
    }
    if (!deepref.valid)
        deep_search (c, h, p);
    deep_offsets (c);
    if (deepref.valid) {
        /* the largest delta c in the view: its corners */
        number_t hw = (c->rs.mc - c->rs.nc) / 2, hh = (c->rs.mi - c->rs.ni) / 2;
        number_t ex = DEEP_FABS (deepref.dx + c->s.cr) + hw, ey = DEEP_FABS (deepref.dy + c->s.ci) + hh;
        number_t dcmax = DEEP_SQRT ((ex * ex + ey * ey));
        if (deepref.blagen != deepref.generation || dcmax > deepref.bladc || dcmax < deepref.bladc / 4)
            deep_bla (dcmax * 1.25);
    }
}
