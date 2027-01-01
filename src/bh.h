/* Battlehawks 1942 Enhanced - the game's camera and projection, for the
 * high-resolution 3D view (hires.c). GPL-3.0-or-later. */
#ifndef BH_H
#define BH_H
#include <stdint.h>
struct Machine;
typedef struct {
    double pos[3];          /* y (to the right of x seen from above), x, z (up), in inches */
    double M[3][3];         /* rows: to the right, up, depth */
    double C, S;            /* the roll */
    double k1, k2;          /* pixels are not square: height of sideways and of upward */
    double ox, oy;          /* the centre of the view, y upward from the lowest row + 1 */
} BhView;
uint32_t bh_sky_colour(int mode, double d, int x, int y);   /* game.c */
#endif
