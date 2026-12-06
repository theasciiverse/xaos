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
/* the Burning Ship family: not complex-differentiable, so these follow
   the whole Jacobian (relief_jac_calc) */
#define RELIEF_SHIP 5
#define RELIEF_CELTIC 6
#define RELIEF_BUFFALO 7
#define RELIEF_PERPSHIP 8
#define RELIEF_MORPH 9           /* z^d + c, d real (cfractalc.mpower) */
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
        case RELIEF_MORPH: \
            { \
                /* z^(d-1) in polar form, then as for z^n */ \
                number_t d = cfractalc.mpower, rr, an, pr, pi, t; \
                rr = pow (zre * zre + zim * zim, (d - 1) * 0.5); \
                an = atan2 (zim, zre) * (d - 1); \
                pr = rr * cos (an), pi = rr * sin (an); \
                t = d * (pr * dre - pi * dim) + m; \
                dim = d * (pr * dim + pi * dre); \
                dre = t; \
                t = pr * zre - pi * zim + pre; \
                zim = pr * zim + pi * zre + pim; \
                zre = t; \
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

/* The colour at palette position pos (in 1/256ths of an entry), lit
 * from light_re, light_im: (ure, uim) is the direction the potential
 * slopes in, of any length. */
static unsigned int
relief_light (int pos, number_t ure, number_t uim)
{
    number_t t, ul;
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
        number_t frac = 0, ure, uim;
        int pos;
        if (mag > pmag && pmag > 0 && cfractalc.bailout > pmag)
            frac = log (cfractalc.bailout / pmag) / log (mag / pmag);
        pos = (int) (((cfractalc.maxiter - iter) + frac) * 256);
        /* on, away from the bailout, for a clean direction; not for the
           first two Barnsleys, whose two halves would scatter it */
        for (k = 0; (relief_kind == RELIEF_POWER || relief_kind == RELIEF_BARNSLEY3 || relief_kind == RELIEF_MORPH) && k < RELIEF_EXTRA && mag < RELIEF_FAR; k++) {
            RELIEF_STEP (zre, zim, dre, dim, pre, pim, m);
            mag = zre * zre + zim * zim;
        }
        /* u = z / dz, as a unit vector */
        ure = zre * dre + zim * dim;
        uim = zim * dre - zre * dim;
        return relief_light (pos, ure, uim);
    }
}

/* For the Burning Ship family, whose absolute values make z depend on c
 * in a way no complex derivative describes: the loop follows both columns
 * of the Jacobian, a = dz/d(re c) and b = dz/d(im c) (or by z0 for the
 * Julia sets), and the slope of the potential is (re(conj(z) a),
 * re(conj(z) b)), which for the holomorphic formulas is z / dz again.
 * Each formula is x' = F(x, y), y' = G(x, y) plus c; fx, fy, gx, gy are
 * the partial derivatives of F and G. */
#define RELIEF_JAC_STEP(zre, zim, are, aim, bre, bim, pre, pim, m) \
    { \
        number_t x = zre, y = zim, fx, fy, gx, gy, t; \
        number_t sx = x < 0 ? -1 : 1, sy = y < 0 ? -1 : 1; \
        switch (relief_kind) { \
            case RELIEF_SHIP: /* x^2 - y^2, 2|x||y| */ \
                fx = 2 * x, fy = -2 * y; \
                gx = 2 * sx * myabs (y), gy = 2 * myabs (x) * sy; \
                zre = x * x - y * y + pre; \
                zim = 2 * myabs (x * y) + pim; \
                break; \
            case RELIEF_CELTIC: /* |x^2 - y^2|, 2xy */ \
                t = x * x - y * y < 0 ? -1 : 1; \
                fx = 2 * x * t, fy = -2 * y * t; \
                gx = 2 * y, gy = 2 * x; \
                zre = myabs (x * x - y * y) + pre; \
                zim = 2 * x * y + pim; \
                break; \
            case RELIEF_BUFFALO: /* |x^2 - y^2|, 2|xy| */ \
                t = x * x - y * y < 0 ? -1 : 1; \
                fx = 2 * x * t, fy = -2 * y * t; \
                t = sx * sy; \
                gx = 2 * y * t, gy = 2 * x * t; \
                zre = myabs (x * x - y * y) + pre; \
                zim = 2 * myabs (x * y) + pim; \
                break; \
            default: /* RELIEF_PERPSHIP: x^2 - y^2, -2x|y| */ \
                fx = 2 * x, fy = -2 * y; \
                gx = -2 * myabs (y), gy = -2 * x * sy; \
                zre = x * x - y * y + pre; \
                zim = -2 * x * myabs (y) + pim; \
                break; \
        } \
        t = fx * are + fy * aim + m; \
        aim = gx * are + gy * aim; \
        are = t; \
        t = fx * bre + fy * bim; \
        bim = gx * bre + gy * bim + m; \
        bre = t; \
    }

static unsigned int
relief_jac_calc (number_t zre, number_t zim, number_t pre, number_t pim)
     CONSTF REGISTERS (3);
REGISTERS (3)
     static unsigned int relief_jac_calc (number_t zre, number_t zim, number_t pre, number_t pim)
{
    unsigned int iter = cfractalc.maxiter, k;
    number_t are, aim, bre, bim, mag, pmag, m;
    struct orbitacc a;
    if (cfractalc.mandelbrot) {
        m = 1;
        are = bim = (cformula.flags & STARTZERO) ? 0 : 1;
    } else
        m = 0, are = bim = 1;
    aim = bre = 0;
    orbit_init (&a, zre, zim);
    mag = zre * zre + zim * zim;
    pmag = mag;
    while (mag < cfractalc.bailout && iter) {
        pmag = mag;
        RELIEF_JAC_STEP (zre, zim, are, aim, bre, bim, pre, pim, m);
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
        number_t frac = 0;
        int pos;
        if (mag > pmag && pmag > 0 && cfractalc.bailout > pmag)
            frac = log (cfractalc.bailout / pmag) / log (mag / pmag);
        pos = (int) (((cfractalc.maxiter - iter) + frac) * 256);
        for (k = 0; k < RELIEF_EXTRA && mag < RELIEF_FAR; k++) {
            RELIEF_JAC_STEP (zre, zim, are, aim, bre, bim, pre, pim, m);
            mag = zre * zre + zim * zim;
        }
        return relief_light (pos, zre * are + zim * aim, zre * bre + zim * bim);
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
    else if (cformula.calculate == morph_calc)
        relief_kind = RELIEF_MORPH;
    else if (cformula.calculate == ship_calc)
        relief_kind = RELIEF_SHIP;
    else if (cformula.calculate == celtic_calc)
        relief_kind = RELIEF_CELTIC;
    else if (cformula.calculate == buffalo_calc)
        relief_kind = RELIEF_BUFFALO;
    else if (cformula.calculate == perpship_calc)
        relief_kind = RELIEF_PERPSHIP;
    return relief_kind != RELIEF_NONE;
}

/* ---- orbit traps, stripe average and period ----------------------------
 *
 * These need only the orbit, so every formula has a loop for them, made by
 * docalc.c from the formula's own iteration (ORBIT), found here by the
 * formula's usual loop. */

static const struct
{
    iterationfunc calc, orbit;
} orbitloops[] = {
    {mand_calc, mand_orbit},
    {mand3_calc, mand3_orbit},
    {magnet_calc, magnet_orbit},
    {magnet2_calc, magnet2_orbit},
    {mand4_calc, mand4_orbit},
    {mand5_calc, mand5_orbit},
    {mand6_calc, mand6_orbit},
    {mand9_calc, mand9_orbit},
    {trice_calc, trice_orbit},
    {catseye_calc, catseye_orbit},
    {mbar_calc, mbar_orbit},
    {mlambda_calc, mlambda_orbit},
    {manowar_calc, manowar_orbit},
    {spider_calc, spider_orbit},
    {sier_calc, sier_orbit},
    {goldsier_calc, goldsier_orbit},
    {circle7_calc, circle7_orbit},
    {symbarn_calc, symbarn_orbit},
    {carpet_calc, carpet_orbit},
    {carpet4_calc, carpet4_orbit},
    {koch_calc, koch_orbit},
    {hornflake_calc, hornflake_orbit},
    {barnsley1_calc, barnsley1_orbit},
    {barnsley2_calc, barnsley2_orbit},
    {barnsley3_calc, barnsley3_orbit},
    {newton_calc, newton_orbit},
    {newton4_calc, newton4_orbit},
    {phoenix_calc, phoenix_orbit},
    {octo_calc, octo_orbit},
    {beryl_calc, beryl_orbit},
    {clock_calc, clock_orbit},
    {ship_calc, ship_orbit},
    {celtic_calc, celtic_orbit},
    {buffalo_calc, buffalo_orbit},
    {perpship_calc, perpship_orbit},
    {nova_calc, nova_orbit},
    {morph_calc, morph_orbit},
#ifdef SFFE_USING
    {sffe_calc, sffe_orbit},
#endif
};

static iterationfunc
orbit_loop (void)
{
    unsigned int i;
    for (i = 0; i < sizeof (orbitloops) / sizeof (orbitloops[0]); i++)
        if (orbitloops[i].calc == cformula.calculate)
            return orbitloops[i].orbit;
    return NULL;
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
    int in = cfractalc.incoloringmode, out;
    looks_track = 0;
    if (cfractalc.coloringmode == OUT_RELIEF && !relief_setup ())
        cfractalc.coloringmode = 9;
    out = cfractalc.coloringmode;
    if (out < OUT_RELIEF && in < IN_POINTTRAP)
        return NULL;
    if (in == 0 && cfractalc.periodicity)
        looks_track |= TRACK_PERIOD;        /* inside is black: stop early */
    if (out == OUT_POINTTRAP || in == IN_POINTTRAP)
        looks_track |= TRACK_POINT;
    if (out == OUT_CROSSTRAP || in == IN_CROSSTRAP)
        looks_track |= TRACK_CROSS;
    if (out == OUT_STRIPE || in == IN_STRIPE)
        looks_track |= TRACK_STRIPE;
    if (in == IN_PERIOD)
        looks_track |= TRACK_PERIOD | TRACK_HISTORY;
    if (out == OUT_RELIEF) {
        /* the light from the upper left of the screen, in the fractal's
           coordinates (turned back with the picture's rotation) */
        number_t x = -0.70710678118654752, y = -0.70710678118654752;
        rotateback (cfractalc, x, y);
        light_re = x, light_im = y;
        return relief_kind >= RELIEF_SHIP && relief_kind <= RELIEF_PERPSHIP ? relief_jac_calc : relief_calc;
    }
    {
        iterationfunc f = orbit_loop ();
        if (f == NULL) {
            /* no loop of ours for this formula: the plainest modes */
            if (out >= OUT_RELIEF)
                cfractalc.coloringmode = 0;
            if (in >= IN_POINTTRAP)
                cfractalc.incoloringmode = 0;
        }
        return f;
    }
}
