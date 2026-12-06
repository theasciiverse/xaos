/* The calculation loops of the colouring modes Asciiverse added, and
 * looks_calculate, which set_fractalc asks which loop to use.  Included at
 * the end of formulas.c; the helpers are in lookshlp.c. */

/* ---- lit relief ---------------------------------------------------------
 *
 * The set seen as a landscape lit from the upper left.  Along with z the
 * loop keeps its derivative dz (by the pixel's coordinate), and z/dz points
 * across the level lines of the potential, the way a slope faces: lit by a
 * light above the plane, the bands look embossed.  The colour under the
 * light is the smooth colouring's.  This needs the derivative, so it is
 * offered only for the formulas below; for others the picture stays smooth. */

#define RELIEF_NONE 0
#define RELIEF_POWER 1          /* z^n + c */
#define RELIEF_BARNSLEY1 2
#define RELIEF_BARNSLEY2 3
#define RELIEF_BARNSLEY3 4
static int relief_kind, relief_power;

#define RELIEF_FAR 1e10         /* |z|^2 to go on to after escaping, for clean normals */
#define RELIEF_EXTRA 40         /* iterations at most to get there */

/* one step of z and dz for the formula; c is (pre, pim), m is 1 when dz is
 * by c (Mandelbrot) and 0 when by z0 (Julia) */
#define RELIEF_STEP(zre, zim, dre, dim, pre, pim, m) \
    switch (relief_kind) { \
        case RELIEF_POWER: \
            { \
                /* z^(n-1), then dz = n z^(n-1) dz + m, z = z^(n-1) z + c */ \
                number_t pr = zre, pi = zim, t; \
                int k; \
                for (k = 2; k < relief_power; k++) \
                    t = pr * zre - pi * zim, pi = pr * zim + pi * zre, pr = t; \
                t = relief_power * (pr * dre - pi * dim) + m; \
                dim = relief_power * (pr * dim + pi * dre); \
                dre = t; \
                t = pr * zre - pi * zim + pre; \
                zim = pr * zim + pi * zre + pim; \
                zre = t; \
            } \
            break; \
        case RELIEF_BARNSLEY1: \
        case RELIEF_BARNSLEY2: \
            { \
                /* z = (z -+ 1) c, dz = dz c + m (z -+ 1) */ \
                number_t wr = zre, t; \
                if (relief_kind == RELIEF_BARNSLEY1 ? zre < 0 : zre * pim + zim * pre < 0) \
                    wr += 1; \
                else \
                    wr -= 1; \
                t = dre * pre - dim * pim + m * wr; \
                dim = dre * pim + dim * pre + m * zim; \
                dre = t; \
                zre = wr * pre - zim * pim; \
                zim = wr * pim + zim * pre; \
            } \
            break; \
        default:                /* RELIEF_BARNSLEY3 */ \
            { \
                number_t t; \
                if (zre >= 0) { \
                    /* z = z^2 - 1 + c re(z): dz = 2 z dz + re(dz) c + m re(z) */ \
                    t = 2 * (zre * dre - zim * dim) + dre * pre + m * zre; \
                    dim = 2 * (zre * dim + zim * dre) + dre * pim; \
                    dre = t; \
                    t = zre * zre - zim * zim - 1 + pre * zre; \
                    zim = 2 * zre * zim + pim * zre; \
                    zre = t; \
                } else { \
                    t = 2 * (zre * dre - zim * dim); \
                    dim = 2 * (zre * dim + zim * dre); \
                    dre = t; \
                    t = zre * zre - zim * zim - 1; \
                    zim = 2 * zre * zim; \
                    zre = t; \
                } \
            } \
            break; \
    }

static unsigned int
relief_calc (number_t zre, number_t zim, number_t pre, number_t pim)
     CONSTF REGISTERS (3);
REGISTERS (3)
     static unsigned int relief_calc (number_t zre, number_t zim, number_t pre, number_t pim)
{
    unsigned int iter = cfractalc.maxiter, k;
    number_t dre, dim, mag, pmag, m;
    struct orbitacc a;
    if (cfractalc.mandelbrot) {
        /* z0 is the perturbation, or the pixel where the formula starts there */
        m = 1;
        dre = (cformula.flags & STARTZERO) ? 0 : 1;
    } else
        m = 0, dre = 1;
    dim = 0;
    orbit_init (&a, zre, zim);
    mag = zre * zre + zim * zim;
    pmag = mag;
    while (mag < cfractalc.bailout && iter) {
        pmag = mag;
        RELIEF_STEP (zre, zim, dre, dim, pre, pim, m);
        mag = zre * zre + zim * zim;
        iter--;
        if (orbit_step (&a, zre, zim)) {
            iter = 0;
            break;
        }
    }
    if (!iter)
        return looks_inside (zre, zim, pre, pim, &a);
    {
        /* the smooth colouring's value: iterations plus how far the last
           one went past the bailout */
        number_t frac = 0, t, ure, uim, ul;
        int pos;
        if (mag > pmag && pmag > 0 && cfractalc.bailout > pmag)
            frac = log (cfractalc.bailout / pmag) / log (mag / pmag);
        pos = (int) (((cfractalc.maxiter - iter) + frac) * 256);
        /* on, away from the bailout, for a clean direction; not for the
           first two Barnsleys, whose two halves would scatter it */
        for (k = 0; (relief_kind == RELIEF_POWER || relief_kind == RELIEF_BARNSLEY3) && k < RELIEF_EXTRA && mag < RELIEF_FAR; k++) {
            RELIEF_STEP (zre, zim, dre, dim, pre, pim, m);
            mag = zre * zre + zim * zim;
        }
        /* u = z / dz, as a unit vector */
        ure = zre * dre + zim * dim;
        uim = zim * dre - zre * dim;
        ul = sqrt (ure * ure + uim * uim);
        if (ul > 0 && ul == ul && ul < 1e300) {
            ure /= ul, uim /= ul;
            t = (ure * light_re + uim * light_im + LIGHT_HEIGHT) / (1 + LIGHT_HEIGHT);
        } else
            t = 0.5;
        if (t < 0)
            t = 0;
        if (t > 1)
            t = 1;
        if (!LOOKS_TRUECOLOR)
            /* 256 colours can not be shaded: the light picks from the
               first stretch of the palette, dark to bright in the named
               palettes */
            return pos_output ((int) (t * 31 * 256) + 256);
        return shade_output (pos_output (pos), 0.28 + 0.95 * t * t);
    }
}

static int
relief_setup (void)
{
    relief_kind = RELIEF_NONE;
    if (cformula.calculate == mand_calc)
        relief_kind = RELIEF_POWER, relief_power = 2;
    else if (cformula.calculate == mand3_calc)
        relief_kind = RELIEF_POWER, relief_power = 3;
    else if (cformula.calculate == mand4_calc)
        relief_kind = RELIEF_POWER, relief_power = 4;
    else if (cformula.calculate == mand5_calc)
        relief_kind = RELIEF_POWER, relief_power = 5;
    else if (cformula.calculate == mand6_calc)
        relief_kind = RELIEF_POWER, relief_power = 6;
    else if (cformula.calculate == mand9_calc)
        relief_kind = RELIEF_POWER, relief_power = 9;
    else if (cformula.calculate == barnsley1_calc)
        relief_kind = RELIEF_BARNSLEY1;
    else if (cformula.calculate == barnsley2_calc)
        relief_kind = RELIEF_BARNSLEY2;
    else if (cformula.calculate == barnsley3_calc)
        relief_kind = RELIEF_BARNSLEY3;
    return relief_kind != RELIEF_NONE;
}

/* 1 when lit relief can be drawn for formula f */
int
looks_relief_available (const struct formula *f)
{
    struct formula save = cformula;
    int ok;
    cformula = *f;
    ok = relief_setup ();
    cformula = save;
    return ok;
}

/* Called by set_fractalc once cfractalc and cformula are set: the loop
 * to calculate with when a mode of ours is in use, or NULL.  A mode the
 * formula can not have is turned into the nearest one it can, in
 * cfractalc only, so files and menus keep the choice. */
iterationfunc
looks_calculate (void)
{
    looks_track = 0;
    if (cfractalc.coloringmode == OUT_RELIEF && !relief_setup ())
        cfractalc.coloringmode = 9;
    if (cfractalc.coloringmode != OUT_RELIEF)
        return NULL;
    if (cfractalc.incoloringmode == 0 && cfractalc.periodicity)
        looks_track |= TRACK_PERIOD;
    {
        /* the light from the upper left of the screen, in the fractal's
           coordinates (turned back with the picture's rotation) */
        number_t x = -0.70710678118654752, y = -0.70710678118654752;
        rotateback (cfractalc, x, y);
        light_re = x, light_im = y;
    }
    return relief_calc;
}
