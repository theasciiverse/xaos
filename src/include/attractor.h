/* Strange attractors (Asciiverse): Clifford, Peter de Jong, Svensson,
 * Bedhead and Hopalong, drawn as density clouds by the zooming engine's
 * filter in place of its pixel-by-pixel calculation (src/engine/attractor.c). */
#ifndef ATTRACTOR_H
#define ATTRACTOR_H
#include <fractal.h>
#ifdef __cplusplus
extern "C"
{
#endif

#define ATTR_CLIFFORD 0
#define ATTR_DEJONG 1
#define ATTR_SVENSSON 2
#define ATTR_BEDHEAD 3
#define ATTR_HOPALONG 4

/* a formula's flags: ATTRACTOR, and the kind above from bit 8 */
#define ATTRACTOR 16
#define ATTRFLAGS(kind) (ATTRACTOR | ((kind) << 8))
#define ISATTRACTOR(f) ((f)->flags & ATTRACTOR)
#define ATTRKIND(f) (((f)->flags >> 8) & 15)

    struct filter;
    /* how many of a, b, c, d the kind uses (2 to 4) */
    int attractor_nparams (int kind);
    void attractor_defaults (int kind, number_t p[4]);
    /* the view that holds the whole attractor; 0 if the orbit escapes */
    int attractor_fit (int kind, const number_t p[4], vinfo * v);
    /* random parameters until a chaotic, well spread attractor turns up;
       0 if none did in the tries allowed */
    int attractor_random (int kind, number_t p[4], unsigned int *seed);
    /* the zooming engine's doit for an attractor formula */
    int attractor_doit (struct filter *f, void **state, int flags, int time);
    void attractor_free (void *state);

#ifdef __cplusplus
}
#endif
#endif
