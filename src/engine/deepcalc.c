/* Deep zoom's pixels (deep.h), included from formulas.c after the
 * Mandelbrot set's own loops, whose colourings it shares.
 *
 * In a deep view the pixel's c is the deep origin plus (pre, pim), and
 * the reference orbit Z (deep.c) is that of a c near it.  The pixel
 * follows only its difference from the reference, d = z - Z, which
 * number_t holds however deep the view:
 *
 *     d' = (2 Z + d) d + dc,  dc = (origin - reference c) + (pre, pim)
 *
 * z = Z + d is the pixel's own orbit, so the bailout, the iteration
 * count and the colourings are the Mandelbrot set's as ever.  When z
 * comes closer to 0 than d is, or the reference ends (a nucleus is back
 * at 0 after one period), d becomes z and the reference starts again
 * from its beginning: Zhuoran's rebasing, which keeps d small next to Z,
 * so the precision holds and no pixel glitches.
 */

static iterationfunc deep_inner[2];

/* the longest linear step (deep.c) that is good from Z_m for a d with
   |d|^2 = d2, and no longer than the iterations left; -1 if none.  The
   steps from one m get no larger radius as they get longer, so if one
   iteration will not do, none will. */
static INLINE int
deep_blafind (int m, number_t d2, unsigned int iter)
{
    int j = m - 1, k;
    if (j >= deepref.blacount[0] || !(d2 < deepref.bla[j].r2))
        return -1;
    for (k = deepref.blalevels - 1; k > 0; k--) {
        if ((j & ((1 << k) - 1)) || (j >> k) >= deepref.blacount[k] || (unsigned int) (1 << k) > iter)
            continue;
        if (d2 < deepref.bla[deepref.blaoff[k] + (j >> k)].r2)
            return k;
    }
    return 0;
}

#define DEEPLOOP(save) \
    const number_t *Zr = deepref.zr, *Zi = deepref.zi; \
    const int N = deepref.n; \
    const number_t dcr = pre + deepref.dx, dci = pim + deepref.dy; \
    number_t dr = 0, di = 0, rp = 0, ip = 0; \
    unsigned int iter = cfractalc.maxiter; \
    int m = 0; \
    zre = zim = 0; \
    while (rp + ip < cfractalc.bailout && iter) { \
        number_t ar, ai, t; \
        save; \
        t = dr * dr + di * di; \
        if (m == N || rp + ip < t) { \
            dr = zre; \
            di = zim; \
            m = 0; \
        } else if (m && deepref.blalevels) { \
            int k = deep_blafind (m, t, iter); \
            if (k >= 0) { \
                const struct deepbla *b = deepref.bla + deepref.blaoff[k] + ((m - 1) >> k); \
                t = b->ar * dr - b->ai * di + b->br * dcr - b->bi * dci; \
                di = b->ar * di + b->ai * dr + b->br * dci + b->bi * dcr; \
                dr = t; \
                m += 1 << k; \
                iter -= 1 << k; \
                zre = Zr[m] + dr; \
                zim = Zi[m] + di; \
                rp = zre * zre; \
                ip = zim * zim; \
                continue; \
            } \
        } \
        ar = 2 * Zr[m] + dr; \
        ai = 2 * Zi[m] + di; \
        t = ar * dr - ai * di + dcr; \
        di = ar * di + ai * dr + dci; \
        dr = t; \
        m++; \
        zre = Zr[m] + dr; \
        zim = Zi[m] + di; \
        rp = zre * zre; \
        ip = zim * zim; \
        iter--; \
    } \
    /* colourings that use c get it roughly */ \
    pre += deepref.ore; \
    pim += deepref.oim;

static unsigned int
deep_mand_calc (number_t zre, number_t zim, number_t pre, number_t pim)
{
    DEEPLOOP ((void) 0);
    iter = cfractalc.maxiter - iter;
    OUTPUT ();
}

#define PRESMOOTH zre=rp+ip
static unsigned int
deep_smand_calc (number_t zre, number_t zim, number_t pre, number_t pim)
{
    number_t szmag = 0;
    DEEPLOOP (szmag = rp + ip);
    if (iter)
        SMOOTHOUTPUT ();
    iter = cfractalc.maxiter - iter;
    INOUTPUT ();
}
#undef PRESMOOTH

/* what perturbation does not do (orbit traps, lit relief, a starting
   z), the formulas' own loops do, in absolute terms, with number_t's
   precision as before */
static unsigned int
deep_wrap0 (number_t zre, number_t zim, number_t pre, number_t pim)
{
    return deep_inner[0] (zre, zim, pre + deepref.ore, pim + deepref.oim);
}

static unsigned int
deep_wrap1 (number_t zre, number_t zim, number_t pre, number_t pim)
{
    return deep_inner[1] (zre, zim, pre + deepref.ore, pim + deepref.oim);
}

/* set_fractalc's last word in a deep view: cfractalc.calculate holds
   what it chose for a plain one */
void
deep_calculate (struct fractal_context *context, struct image *img, int looks)
{
    if (!looks && cfractalc.coloringmode <= 11 && cfractalc.incoloringmode <= 10 && !cfractalc.bre && !cfractalc.bim) {
        deep_prepare (context, img);
        if (deepref.valid) {
            iterationfunc f = cfractalc.calculate[0] == smand_calc ? deep_smand_calc : deep_mand_calc;
            cfractalc.calculate[0] = cfractalc.calculate[1] = f;
            return;
        }
    }
    deep_originn (context, &deepref.ore, &deepref.oim);
    deep_inner[0] = cfractalc.calculate[0];
    deep_inner[1] = cfractalc.calculate[1];
    cfractalc.calculate[0] = deep_wrap0;
    cfractalc.calculate[1] = deep_wrap1;
}
