/* Deep zoom: the Mandelbrot set past the precision of number_t.
 *
 * XaoS computes in number_t, long double on x86 and plain double where
 * long double is double, so its zoom ran out at about 1e-18 (1e-15 on
 * double).  For deep views the fractal context keeps a centre in high
 * precision, the deep origin (dre, dim), and everything else, the view,
 * the zooming engine's coordinates and the pixels handed to the formula,
 * is relative to it, which number_t holds easily.  The Mandelbrot set is
 * then computed by perturbation: one reference orbit in high precision,
 * and per pixel only its difference from it (deepcalc.c).  See deep.c.
 */
#ifndef DEEP_H
#define DEEP_H
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* High precision fixed point: l[0] is the integer part, l[1] on the
   fraction, 32 bits a limb, sign apart.  100 limbs hold about 960
   decimal digits, enough for views down to about 1e-900. */
#define HPLIMBS 100
    typedef struct
    {
        int neg;
        uint32_t l[HPLIMBS];
    } hpnum;

/* every operation works on the first p limbs (p <= HPLIMBS) */
    void hp_zero (hpnum * r);
    void hp_fromn (hpnum * r, number_t x, int p);
    number_t hp_ton (const hpnum * a, int p);
    void hp_add (hpnum * r, const hpnum * a, const hpnum * b, int p);
    void hp_sub (hpnum * r, const hpnum * a, const hpnum * b, int p);
    void hp_mul (hpnum * r, const hpnum * a, const hpnum * b, int p);
    int hp_parse (hpnum * r, const char *s);
    void hp_print (char *buf, size_t size, const hpnum * a, int digits);
    int hp_iszero (const hpnum * a, int p);

/* number_t's own maths, long double where it is long double */
#ifdef HAVE_LONG_DOUBLE
#define DEEP_LOG(x) logl (x)
#define DEEP_EXP(x) expl (x)
#define DEEP_LOG10(x) log10l (x)
#define DEEP_POW10(x) powl (10.0L, (x))
#define DEEP_FABS(x) fabsl (x)
#define DEEP_SQRT(x) sqrtl (x)
#else
#define DEEP_LOG(x) log (x)
#define DEEP_EXP(x) exp (x)
#define DEEP_LOG10(x) log10 (x)
#define DEEP_POW10(x) pow (10.0, (x))
#define DEEP_FABS(x) fabs (x)
#define DEEP_SQRT(x) sqrt (x)
#endif

    struct fractal_context;
    struct image;

/* The view is deep, and relative to the deep origin, while c->deep and
   the Mandelbrot formula in Mandelbrot mode on the plain plane (Julia
   previews borrow the context with mandelbrot off, in absolute terms). */
#define DEEP_ACTIVE(c) ((c)->deep && (c)->mandelbrot)
    int deep_frameok (const struct fractal_context *c);
    int deep_check (struct fractal_context *c, int moving, int pinned, number_t * dx, number_t * dy);
    void deep_setframe (struct fractal_context *c, int deep, const hpnum * re, const hpnum * im, number_t * dx, number_t * dy);
    void deep_off (struct fractal_context *c);
    void deep_absolute (const struct fractal_context *c, hpnum * re, hpnum * im);
    void deep_originn (const struct fractal_context *c, number_t * re, number_t * im);
    number_t deep_minsize (void);
    int deep_digits (const struct fractal_context *c);

/* One linear step of the bivariate linear approximation (deep.c):
   l iterations from Z_m at once, d -> A d + B dc, while |d|^2 < r2 */
    struct deepbla
    {
        number_t ar, ai, br, bi, r2;
    };
#define DEEP_BLALEVELS 24

/* The reference orbit the pixels are perturbed from (deep.c), made by
   set_fractalc before a frame is calculated, read by the threads. */
    struct deepref
    {
        int valid;
        int prec;               /* limbs its orbit was computed with */
        int n;                  /* Z[0..n] are stored */
        int periodic;           /* Z[n] is 0 again: a nucleus of period n */
        int escaped;            /* Z[n] escaped */
        unsigned int maxiter;   /* the iterations it was made for */
        hpnum cre, cim;         /* c of the reference */
        number_t *zr, *zi;
        int alloc;
        number_t dx, dy;        /* deep origin minus c, for the pixels' delta c */
        number_t ore, oim;      /* the deep origin, roughly, for colourings that use c */
        hpnum fre, fim;         /* the origin dx and dy are for */
        int fdeep;
        number_t tried;         /* pixel size of the last search that found no nucleus */
        int generation;         /* counts the orbits made */
        struct deepbla *bla;    /* level k: steps of 2^k from m = 1 + j 2^k */
        int blaoff[DEEP_BLALEVELS], blacount[DEEP_BLALEVELS], blalevels;
        int blagen, blasize;
        number_t bladc;         /* the largest delta c the steps are good for */
    };
    extern struct deepref deepref;
    void deep_prepare (struct fractal_context *c, struct image *img);

#ifdef __cplusplus
}
#endif
#endif
