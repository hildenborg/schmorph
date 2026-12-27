/* Xope 2.01 (Micael Hildenborg, 1993) in C.
 *
 * A port of the STE (blitter) routine of xope2_01.img, made from its
 * disassembly; see xope.c. On the host what Xope's blits do is done in
 * software, a band at a time (xope.c); on the ST (-DXC_BLITTER) xcblit.s
 * draws the polygon on the blitter with far fewer blits than Xope, and
 * faster.
 *
 * The interface follows doc.txt. The polygon block is the one Xope hands
 * out as "variables":
 *   block[0]  pocom: bits 8-15 edges - 1; bit 0 back side visible, bit 1
 *             front side visible; bits 2-3 planes (0: 1, 1: 2, 2: 4); bit 5:
 *             do NOT clip to the borders (doc.txt's list says "is border
 *             cut wanted?", but its example, $303 with border cut, has
 *             bit 5 clear, and so does the code); bit 6: data is x,y,z and
 *             is clipped against z too; bit 4 (reserved in doc.txt): do
 *             NOT fill row by row, see below
 *   block[1]  color: high byte, see doc.txt (4 planes: colour 0-15;
 *             2 planes: colour in bits 0-1, plane offset in bits 4-7;
 *             1 plane: plane offset in bits 0-6, bit 7 = AND polygon)
 *   block[2]  the coordinates: x,y (or x,y,z) words
 * Xope's bugs are fixed and its edges are more exact (see
 * xope.c), and the block is left as it was.
 *
 * Polygons of up to 64 rows and 64 pixels across are not drawn from Xope's
 * tables but filled row by row: their edges are exact, and they take less
 * time. Where such a polygon shares an edge with a larger one the two can
 * be a pixel apart, or overlap by one, in some of the rows.
 * A polygon with bit 4 of pocom set is drawn from the tables whatever its
 * size, and fits its larger neighbours.
 *
 * Built with XC_EXACT (make EXACT=1) every edge is exact whatever the size:
 * all polygons fit, and bit 4 makes no difference.
 */
#ifndef XOPE_H
#define XOPE_H

#include <stdint.h>

typedef struct {
    uint16_t **screen;      /* pointer to the screen pointer, read every call */
    int16_t lo[3], hi[3];   /* clip limits x, y, z (inclusive) */
} xc_params_t;

/* Build the tables (once). */
void xc_init(const xc_params_t *p);

/* The three entry points; they return -1 when nothing was drawn (back side
 * not wanted, clipped away, fewer than 3 vertices), else 0. */
int xc_draw(int16_t *block);     /* any polygon, 3..16 edges ($AD0) */
int xc_draw3(int16_t *block);    /* triangle, not clipped ($962) */
int xc_draw4(int16_t *block);    /* quadrangle, not clipped ($A0A) */

#endif
