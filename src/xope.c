/* Xope 2.01 (Micael Hildenborg, 1993) in C: the STE (blitter) routine.
 *
 * As the original sources have been lost, this code was made from the
 * disassembly of the public domain release; the $xxxx numbers are addresses
 * in that code.
 *
 * How Xope draws
 * --------------
 * Init builds tables of edge masks. A "group" holds the lines that cross a
 * 16-pixel column in g rows (g = 0..200, plus 16 groups of nearly vertical
 * lines), one line for each x offset 0..15 where the line can enter the
 * column. For each such line the table has its mask words, one per row,
 * and how many rows it stays in the column. There are two sets: lines going
 * down to the right and to the left.
 *
 * An edge is approximated by these lines: it crosses each column in g or
 * g + 1 rows, and a 32-bit Bresenham pattern picks which one, column by
 * column. Only the first column uses the edge's real x offset; the others
 * start at offset 0 (or 15 going left).
 *
 * The polygon is drawn from the top vertex down in bands: runs of rows in
 * which the left edge stays in one word and the right edge in another.
 * Per band and plane the blitter copies the left masks, the right masks
 * (inverted), and fills the words between them; where both edges are in
 * one word the masks are ANDed in a buffer first. Each side keeps two
 * counters, the rows left in its current column and in its edge; the band
 * ends where the first of them runs out, and that side then moves on to its
 * next column or edge.
 *
 * This port keeps Xope's arithmetic (16-bit words, the 68000's divu and
 * mulu) so that it draws the same pixels; the band loop is written as one
 * loop where Xope has every case unrolled ($14E8-$60F6), and the clipper as
 * one pass for x, y and z where Xope has three with six helpers each. On
 * the host the blits are done in software, a band at a time (put()). On
 * the ST (XC_BLITTER) xcblit.s draws the polygon (the entries, the back
 * side test, the edges, the bands) on the blitter, with far fewer blits
 * than Xope (see there); this file is then the clipper, the tables and the
 * plane plans, and the model of the pixels.
 *
 * Small polygons are not drawn Xope's way: they are filled row by row (see
 * "Small polygons" below), on the ST by the CPU.
 *
 * With -DXC_EXACT (make EXACT=1; xcblit.s needs it too) the large ones are
 * as well, on the ST with a blit per row: every edge is then the exact line,
 * so polygons of any size fit where they share one, and none of the edge
 * tables are made.
 */
#include <stddef.h>
#include <string.h>
#include "xope.h"

/* ------------------------------------------------------------------------
 * 68000 arithmetic
 */
/* (a * t) >> 16: mulu.w then swap, the 16.16 fixed point step of the
 * clipper */
static uint16_t mulhi(uint16_t a, uint16_t t)
{
    return (uint16_t)(((uint32_t)a * t) >> 16);
}

/* (n << 16) / d: swap, clr.w, divu.w; on overflow divu leaves the register
 * as it was, which is 0 here */
static uint16_t frac(uint16_t n, uint16_t d)
{
#ifdef __m68k__
    uint32_t a = (uint32_t)n << 16;
    __asm__("divu.w %1,%0" : "+d"(a) : "dm"(d));
    return (uint16_t)a;
#else
    uint32_t q = ((uint32_t)n << 16) / d;
    return q > 0xFFFF ? 0 : (uint16_t)q;
#endif
}

#ifndef XC_BLITTER
/* a / b, the quotient fits in 16 bits (divu.w on the 68000): the quotient
 * in the low word, the remainder in the high one, as divu leaves them */
static uint32_t udivmod(uint32_t a, uint16_t b)
{
#ifdef __m68k__
    __asm__("divu.w %1,%0" : "+d"(a) : "dm"(b));
    return a;
#else
    return (a % b) << 16 | (a / b);
#endif
}
#endif

static int16_t iabs(int16_t v) { return v < 0 ? (int16_t)-v : v; }

/* ------------------------------------------------------------------------
 * Tables ($1FA-$522)
 */
#ifndef XC_EXACT
#define MASKWORDS 24104         /* $BC50 bytes per set */
#define NGROUPS 217             /* group numbers 0..216 */

#endif
typedef struct {
    int16_t count;              /* rows the line stays in the column */
    const uint16_t *m;          /* its masks, one per row */
} desc_t;

typedef struct {
    uint32_t pat;               /* 0: bit set: the long run (g + 1 rows) */
    const desc_t *rs[2], *rl[2];    /* 4, 12: the rows (16 lines, by the x
                                 * offset) of the short and the long run,
                                 * for the two sets */
    uint8_t gs, gl;             /* 20: (packed) groups of the two runs */
    int16_t pad;
} step_t;                       /* 24 bytes (xcblit.s: ST_*) */

#ifndef XC_EXACT
static uint16_t masks[2][MASKWORDS];        /* $0 and $BC50 */
static desc_t desc[2][NGROUPS][16];         /* $178A0 and $1AF00, only the
                                             * used groups, packed */
static int16_t packed[NGROUPS + 1];         /* group g at desc[][packed[g]],
                                             * -1: not made */
static step_t shallow[320];                 /* $1E560: dx >= dy */
static step_t steep[200];                   /* $1EF60: dy > dx */
static uint16_t t320[320], t200[320];       /* $1F5A0, $1F820 */
#endif
static uint16_t rcp[2048];                  /* $1FAA0 */

#ifndef XC_EXACT
static const int16_t steep_y[15] = {        /* $62F6: 3200 / k */
    3200, 1600, 1066, 800, 640, 533, 457, 400, 355, 320, 290, 266, 246, 228, 213
};
#endif

static uint16_t **scrptr;
static int16_t clip_lo[3], clip_hi[3];      /* $6336 */
#ifdef XC_BLITTER
static void make_plans(void);
#endif

#ifndef XC_EXACT
/* Bresenham: `ones` of `cols` columns get a set bit, the first column in
 * bit 31 ($824, $886) */
static uint32_t bres(int16_t ones, int16_t cols)
{
    int16_t err = 2 * ones - (cols - 1), i;
    uint32_t pat = 0;
    for (i = 0; i < cols; i++) {
        pat <<= 1;
        if (err > 0) {
            err += 2 * (ones - (cols - 1));
            pat |= 1;
        } else
            err += 2 * ones;
    }
    return pat << (32 - cols);
}

/* the mask of a row whose line is at x ($7D6, $7EE, $808) */
static uint16_t *mp;
static void emit(uint16_t m) { *mp++ = m; }

/* $5BA / $524: group y1 + 1 (y1 = 0..15): the lines from (s, 0) to
 * (s + 15, y1), s = 0..15, going right (set 0) or left (set 1) from s; a
 * mask for every row until the line leaves the column */
static void gen_shallow(int set, desc_t *d, int16_t y1)
{
    int s, i;
    for (s = 0; s < 16; s++) {
        int16_t x = s, err = 2 * y1 - 15;
        d[s].m = mp;
        emit(set ? 0xFFFF >> ((x & 15) + 1) : 0xFFFF >> (x & 15));
        for (i = 0; i < 15; i++) {
            x += set ? -1 : 1;
            if (err <= 0) {
                err += 2 * y1;
                continue;
            }
            err += 2 * (y1 - 15);
            if (set ? x < 0 : x > 15)
                break;
            emit(set ? 0xFFFF >> ((x & 15) + 1) : 0xFFFF >> (x & 15));
        }
        d[s].count = (int16_t)(mp - d[s].m);
    }
}

/* $656 / $6EE: a steep line from (0, 0) to (15, y1); the line entering at
 * offset s is its part from the row where it reaches x = s (going left:
 * x = 15 - s, so the list of those rows is read backwards) */
static void gen_steep(int set, desc_t *d, int16_t y1)
{
    const uint16_t *at[18], *start = mp;
    int na = 0, s, i;
    int16_t x = 0, err = 30 - y1;

    if (set)
        at[na++] = start;
    at[na++] = start;
    emit(set ? 0xFFFF >> ((x & 15) ^ 15) : 0xFFFF >> (x & 15));
    for (i = 0; i < y1; i++) {
        if (err > 0) {
            err += 2 * (15 - y1);
            x++;
            at[na++] = mp;
        } else
            err += 30;
        emit(set ? 0xFFFF >> ((x & 15) ^ 15) : 0xFFFF >> (x & 15));
    }
    for (s = 0; s < 16; s++) {
        const uint16_t *m = at[set ? na - 1 - s : s];
        d[s].count = (int16_t)(mp - m);
        d[s].m = m;
    }
}

/* $7AE / $782: vertical lines, one block of 200 equal masks per x */
static void gen_vertical(int set, desc_t *d)
{
    int k, i;
    uint16_t m = set ? 1 : 0xFFFF;
    const uint16_t *start = mp;
    for (k = 0; k < 16; k++) {
        for (i = 0; i < 200; i++)
            emit(m);
        m = set ? (uint16_t)(m << 1) + 1 : m >> 1;
        /* (the counts only have to be large) */
        d[k].count = set ? 1600 * (k + 1) : 25600 - 1600 * k;
        d[k].m = set ? start + 200 * (15 - k) : start + 200 * k;
    }
}

/* $886: the step of a steep edge, index n = dx * 200 / (dy + 1): an edge
 * over 199 rows and n pixels */
static void gen_steep_step(step_t *e, uint16_t n, uint8_t *used)
{
    uint16_t c16, k, R, h;
    if (n < 16) {                       /* $910: nearly vertical */
        e->pat = 0;
        e->gs = e->gl = n + 201;
        used[n + 201] = 1;
        return;
    }
    c16 = (n + 15) & ~15;               /* the columns it crosses, as pixels */
    k = c16 >> 4;
    R = (uint16_t)((((uint32_t)c16 << 16) / n * 199) >> 16);   /* rows */
    h = R / k;
    e->pat = bres(R - h * k, k);        /* columns with one row more */
    e->gs = h;
    e->gl = h + 1;
    used[h] = used[h + 1] = 1;
}

#endif

void xc_init(const xc_params_t *p)
{
#ifndef XC_EXACT
    uint8_t used[NGROUPS + 1] = { 0 }, pack[NGROUPS + 1];
    int set, g, n;
#endif
    int i;

    scrptr = p->screen;
    for (i = 0; i < 3; i++) {
        clip_lo[i] = p->lo[i];
        clip_hi[i] = p->hi[i];
    }

#ifndef XC_EXACT
    /* $824: shallow steps, index dy * 320 / (dx + 1) = 20 * g + k: g rows per
     * column, k of every 20 columns one row more */
    for (g = 0; g < 16; g++) {
        for (i = 0; i < 20; i++) {
            shallow[20 * g + i].pat = bres(i, 20);
            shallow[20 * g + i].gs = g;
            shallow[20 * g + i].gl = g + 1;
        }
        used[g] = 1;
    }
    for (i = 0; i < 200; i++)
        gen_steep_step(&steep[i], i, used);

    /* only the groups the steps use are made, packed ($30A-$44A, $44E) */
    for (g = n = 0; g < NGROUPS; g++) {
        pack[g] = used[g] ? n++ : 0;
        packed[g] = used[g] ? pack[g] : -1;
    }
    packed[NGROUPS] = -1;
    for (i = 0; i < 320; i++) {
        shallow[i].gs = pack[shallow[i].gs];
        shallow[i].gl = pack[shallow[i].gl];
    }
    for (i = 0; i < 200; i++) {
        steep[i].gs = pack[steep[i].gs];
        steep[i].gl = pack[steep[i].gl];
    }
    for (set = 0; set < 2; set++) {
        for (i = 0; i < 320; i++) {
            shallow[i].rs[set] = desc[set][shallow[i].gs];
            shallow[i].rl[set] = desc[set][shallow[i].gl];
        }
        for (i = 0; i < 200; i++) {
            steep[i].rs[set] = desc[set][steep[i].gs];
            steep[i].rl[set] = desc[set][steep[i].gl];
        }
    }
    for (set = 0; set < 2; set++) {
        mp = masks[set];
        for (i = 0; i < 16; i++) {          /* group 0: no rows */
            desc[set][0][i].count = 0;
            desc[set][0][i].m = NULL;
        }
        for (g = 1; g < NGROUPS; g++) {
            desc_t *d = desc[set][pack[g]];
            if (!used[g])
                continue;
            if (g <= 16)
                gen_shallow(set, d, g - 1);
            else if (g <= 200)
                gen_steep(set, d, g - 1);
            else if (g == 201)
                gen_vertical(set, d);
            else
                gen_steep(set, d, steep_y[g - 202]);
        }
    }

#endif
    /* $494, $4C4: 2047 * 16 / x (rcp[0] = $FFFF), and 320 * 128 / (i + 1)
     * and 200 * 128 / (i + 1) (Xope's fixed point divisions round down) */
    rcp[0] = 0xFFFF;
    for (i = 1; i < 2048; i++)
        rcp[i] = 2047 * 16 / i;
#ifndef XC_EXACT
    for (i = 0; i < 320; i++) {
        t320[i] = 320 * 128 / (i + 1);
        t200[i] = 200 * 128 / (i + 1);
    }
#endif
#ifdef XC_BLITTER
    make_plans();
#endif
}

/* ------------------------------------------------------------------------
 * Edges ($60F8-$62F4)
 *
 * A side: Xope keeps the right side in a0/a2/d3/d4/d7 and $D6-$E8, the
 * left side in a1/a3/d2/d1/d6 and $C0-$D2.
 */
typedef struct {
    uint16_t *a;            /* 0: screen word (plane 0) in the current
                             * column and row */
    const uint16_t *m;      /* 4: mask of the current row */
    int16_t c;              /* 8: rows left in the current column */
    int16_t e;              /* 10: rows left in the edge */
    uint32_t pat;           /* 12: next columns: long (bit 31 set) or short */
    int16_t step;           /* 16: next column: +8 / -8 bytes */
    const desc_t *srun, *lrun;  /* 18, 22: short / long run of the next
                             * columns */
} side_t;                   /* (the offsets: xcblit.s reads it, S_*) */

#ifdef __m68k__             /* xcblit.s relies on these layouts */
typedef char xc_check_side[offsetof(side_t, lrun) == 22 && sizeof(side_t) == 26 ? 1 : -1];
typedef char xc_check_desc[offsetof(desc_t, m) == 2 && sizeof(desc_t) == 6 ? 1 : -1];
typedef char xc_check_step[offsetof(step_t, rl) == 12 && offsetof(step_t, gs) == 20 &&
                           sizeof(step_t) == 24 ? 1 : -1];
#endif

typedef struct { int16_t x, y, z; } pt_t;

#define MAXCLIP 256
static pt_t list[2 * MAXCLIP + 4];  /* the vertices to draw, twice */

#ifndef XC_BLITTER
static uint16_t *screen;            /* $64D6 */
static pt_t *wr, *wl;               /* $64E4, $64E8: right walker going
                                     * forwards, left walker backwards */
#ifndef XC_EXACT
static side_t L, R;
#endif
#endif

#if !defined(XC_BLITTER) && !defined(XC_EXACT)
/* Xope takes an edge's rows per column from a table entry,
 * rounded down (dy * 320 / (dx + 1) to 1/20 row for shallow edges); along
 * a long edge that adds up to more than a row. Here the runs (g and g + 1
 * rows, g = 16 * dy / dx) are picked from the edge's own line: after each
 * column the rows so far are those of the line up to the column's last
 * pixel, rounded down from a quarter row above it (the phase that matches
 * where the table lines step). The first
 * column takes the run that fits best. Only where Xope made both groups.
 * Returns 0 if it did not (the table's pattern stays). xcblit.s has the
 * same in assembler. */
static int exact_pattern(side_t *s, int set, int16_t dx, int16_t dy, int xoff)
{
    uint32_t qr, pat = 0, bit = 0x80000000u;
    uint16_t g, D, q, r, dr;
    int16_t cum, sc, lc, want, j, jmax;
    const desc_t *rs, *rl, *f;
    if (dx == 0)
        return 0;
    qr = udivmod((uint32_t)(uint16_t)dy << 4, dx);  /* 16 dy / dx, and the
                                                     * rest for below */
    g = (uint16_t)qr;
    if (g >= NGROUPS - 1 || packed[g] < 0 || packed[g + 1] < 0)
        return 0;
    rs = desc[set][packed[g]];              /* the rows of the two runs */
    rl = desc[set][packed[g + 1]];
    /* the rows of the line up to the end of a column, u pixels from the
     * start: floor((4 u dy + 3 dx) / (4 dx)), as quotient q and remainder r
     * of 4 dx. The next column (u + 16) adds 64 dy = g * 4 dx + 4 * (16 dy
     * mod dx): one division for the first column, then adds (the 68000
     * divides in 140 cycles) */
    D = 4 * dx;
    dr = 4 * (uint16_t)(qr >> 16);
    qr = udivmod(4 * ((uint32_t)(uint16_t)(set ? xoff : 15 - xoff) * (uint16_t)dy) + 3 * (uint16_t)dx, D);
    q = (uint16_t)qr;
    r = (uint16_t)(qr >> 16);
    want = (int16_t)q;
    f = iabs(rl[xoff].count - want) < iabs(rs[xoff].count - want) ? &rl[xoff] : &rs[xoff];
    s->c = cum = f->count;
    s->m = f->m;
    if (set) {                              /* the next columns enter at 15 */
        rs += 15;
        rl += 15;
    }
    s->srun = rs;
    s->lrun = rl;
    sc = rs->count;
    lc = rl->count;
    jmax = (dx >> 4) + 2;                   /* the columns it can reach */
    if (jmax > 31)
        jmax = 31;
    for (j = 0; j <= jmax; j++) {
        q += g;
        r += dr;
        if (r >= D) {
            q++;
            r -= D;
        }
        if ((int16_t)q - cum > sc) {
            pat |= bit;
            cum += lc;
        } else
            cum += sc;
        bit >>= 1;
    }
    s->pat = pat;
    return 1;
}

/* Set up the edge A -> B of a side ($6110 left, $620E right). Returns 0 for
 * a horizontal edge (the caller takes the next one). xcblit.s has the same
 * in assembler. */
static int edge_setup(side_t *s, pt_t A, pt_t B)
{
    int16_t dx = B.x - A.x, dy = B.y - A.y, xa = A.x;
    int set = dx < 0;
    const step_t *st;

    if (set) {
        dx = -dx;
        s->step = -8;
    } else {
        s->step = 8;
        xa++;                       /* $6224: an edge starts one pixel
                                     * further right going down-right. The
                                     * lines going right have masks of the
                                     * pixels from x on, those going left
                                     * from x + 1 on ($7D6, $7EE); Xope
                                     * makes up for it on the right side
                                     * only, here on both */
    }
    s->a = screen + (int32_t)A.y * 80 + (((uint16_t)xa >> 4) << 2);
    if (dy == 0)
        return 0;
    s->e = dy;
    /* the step index: dx * 200 / (dy + 1) or dy * 320 / (dx + 1). The
     * "+ 1" (t200[i] is 200 * 128 / (i + 1)) looks like an off-by-one but
     * makes up for the table lines, which go 15 pixels, not 16, per column:
     * with dy and dx it draws worse. */
    if ((uint16_t)dy > (uint16_t)dx)
        st = &steep[(uint16_t)(dx * t200[dy]) >> 7];
    else
        st = &shallow[(uint16_t)(dy * t320[dx]) >> 7];
    s->pat = st->pat;
    /* the first column at the edge's x offset, the next ones enter at the
     * side of the column (offset 0, or 15 going left) */
    {
        const desc_t *first = &(st->pat & 0x80000000u ? st->rl : st->rs)[set][xa & 15];
        s->c = first->count;
        s->m = first->m;
    }
    s->srun = &st->rs[set][set ? 15 : 0];
    s->lrun = &st->rl[set][set ? 15 : 0];
    s->pat <<= 1;                   /* the first column used bit 31 (Xope
                                     * uses it again for the second) */
    if ((uint16_t)dy <= (uint16_t)dx)   /* the row pattern of a shallow
                                     * edge from its own slope (steep edges
                                     * draw better with Xope's pattern) */
        exact_pattern(s, set, dx, dy, xa & 15);
    return 1;
}

/* the next edge of a side ($60F8 left, $61F6 right); 0 when the sides meet */
static int side_next(side_t *s)
{
    for (;;) {
        pt_t A, B;
        if (wl == wr)
            return 0;
        if (s == &L) {
            A = *wl;
            B = *--wl;
        } else {
            A = *wr++;
            B = *wr;
        }
        if (edge_setup(s, A, B))
            return 1;
    }
}

/* the next column of a side's edge ($425C...: the pattern bit picks the
 * long or the short run) */
static void next_column(side_t *s)
{
    const desc_t *r = s->pat & 0x80000000u ? s->lrun : s->srun;
    s->a = (uint16_t *)((uint8_t *)s->a + s->step);
    s->m = r->m;
    s->c = r->count;
    s->pat <<= 1;
}
#endif /* !XC_BLITTER */

/* ------------------------------------------------------------------------
 * The bands ($14E8 one plane, $2818 two, $40B0 four)
 *
 * A band is the rows until the first side's column or edge ends: the
 * smallest of the four counts. (Xope keeps the smaller count of each side
 * in one counter and a mode flag that says which it is; the pixels are the
 * same.) On the ST (XC_BLITTER) the bands are drawn by xcblit.s on the
 * blitter; the software model below draws the same pixels and is what the
 * host tests run.
 */
#ifdef XC_BLITTER

/* xcblit.s draws the polygon from its vertex list on. It gets the plane
 * groups of the colour (planes with the same value and equal spacing are
 * one blit, X count = planes), made once per colour here, and the
 * parameters of the polygon. */
typedef struct {
    int16_t dxinc, dyinc;           /* written as one long; dyinc = 160 -
                                     * (xcount - 1) * dxinc */
    int16_t doff;                   /* byte offset of the group's first
                                     * plane from the group before's */
    int16_t xcount;                 /* planes */
    int16_t hopl, hopr;             /* HOP, op for the left masks (S|D or
                                     * ~S&D) and the right ones (~S|D, S&D) */
} xcb_group_t;
typedef struct {
    int16_t nplanes, npl1;          /* planes, planes - 1 */
    uint16_t set[4];                /* the planes' values */
    uint16_t midhop[4];             /* per plane: no source, 1s or 0s */
    int16_t ngrp1;                  /* groups - 1 */
    xcb_group_t g[3];
    uint16_t setr[3];               /* the values of planes 3, 2, 1 */
} xcb_plan_t;                       /* 64 bytes, xcblit.s: P_* */
typedef struct {
    /* per polygon */
    const int16_t *block;           /* 0: pocom, colour */
    const int16_t *v;               /* 4: x, y (, z) per vertex */
    int16_t n;                      /* 8 */
    int16_t stride;                 /* 10: bytes per vertex */
    int16_t top;                    /* 12: the start vertex; -1: the last of
                                     * the highest (draw_vertices) */
    int16_t flip;                   /* 14: walk the list the other way */
    /* the instance (make_plans) */
    int16_t pad[2];                 /* 16 */
    uint16_t **scrptr;              /* 20 */
    const xcb_plan_t *plans;        /* 24: [0], [1]: one plane, OR / AND;
                                     * [2 + colour]: two planes; [6 +
                                     * colour]: four */
    const int16_t *packed;          /* 28: the tables */
    const uint16_t *t200, *t320;    /* 32, 36 */
    const step_t *shallow, *steep;  /* 40, 44 */
    const desc_t *desc;             /* 48 */
    const uint16_t *rcp;            /* 52 */
    const int16_t *clip;            /* 56: the limits: low x, y, z, high
                                     * x, y, z */
} xcb_poly_t;                       /* 60 bytes, xcblit.s: X_* */
typedef char xc_check_plan[sizeof(xcb_plan_t) == 64 && sizeof(xcb_poly_t) == 60 ? 1 : -1];
void xcb_init(const xcb_poly_t *p);
void xcb_poly(const xcb_poly_t *p);
int xc_clipped(int16_t *block, int flip);   /* (xcblit.s's xc_draw calls it) */
int xcb_facing(const int16_t *d, const int16_t *la, const int16_t *se, const uint16_t *rcp);

static xcb_plan_t plans[22];
static xcb_poly_t pp;               /* the constant fields: make_plans */
static int16_t clipbox[6];          /* clip_lo, clip_hi */

static void add_group(xcb_plan_t *pl, int16_t first, int16_t n, int16_t step, int set,
                      int16_t *prev)
{
    xcb_group_t *g = &pl->g[++pl->ngrp1];
    int16_t i;
    g->dxinc = 2 * step;
    g->dyinc = 160;
    for (i = 1; i < n; i++)             /* (no 32-bit multiply) */
        g->dyinc -= g->dxinc;
    g->doff = 2 * first - *prev;
    *prev = 2 * first;
    g->xcount = n;
    g->hopl = set ? 0x0207 : 0x0204;
    g->hopr = set ? 0x020D : 0x0201;
}

static void make_plan(xcb_plan_t *pl, int np, const uint16_t *set)
{
    int16_t p, s, prev = 0;
    pl->nplanes = np;
    pl->npl1 = np - 1;
    pl->ngrp1 = -1;
    for (p = 0; p < 4; p++) {
        pl->set[p] = p < np ? set[p] : 0;
        pl->midhop[p] = p < np && set[p] ? 0x000F : 0;
    }
    for (p = 0; p < 3; p++)
        pl->setr[p] = pl->set[3 - p];
    for (s = 1; s >= 0; s--) {
        int16_t pl4[4], n = 0;
        for (p = 0; p < np; p++)
            if ((set[p] != 0) == s)
                pl4[n++] = p;
        if (n == 0)
            continue;
        if (n == 3 && pl4[1] - pl4[0] != pl4[2] - pl4[1]) {
            add_group(pl, pl4[0], 2, pl4[1] - pl4[0], s, &prev);
            add_group(pl, pl4[2], 1, 1, s, &prev);
        } else
            add_group(pl, pl4[0], n, n > 1 ? pl4[1] - pl4[0] : 1, s, &prev);
    }
}

static void make_plans(void)
{
    uint16_t set[4];
    int c, p;
    pp.top = -1;
    pp.scrptr = scrptr;
    pp.plans = plans;
#ifndef XC_EXACT
    pp.packed = packed;
    pp.desc = &desc[0][0][0];
    pp.t200 = t200;
    pp.t320 = t320;
    pp.shallow = shallow;
    pp.steep = steep;
#endif
    pp.rcp = rcp;
    for (c = 0; c < 3; c++) {
        clipbox[c] = clip_lo[c];
        clipbox[3 + c] = clip_hi[c];
    }
    pp.clip = clipbox;
    xcb_init(&pp);
    set[0] = 0xFFFF;
    make_plan(&plans[0], 1, set);
    set[0] = 0;
    make_plan(&plans[1], 1, set);
    for (c = 0; c < 4; c++) {
        for (p = 0; p < 2; p++)
            set[p] = (c >> p) & 1 ? 0xFFFF : 0;
        make_plan(&plans[2 + c], 2, set);
    }
    for (c = 0; c < 16; c++) {
        for (p = 0; p < 4; p++)
            set[p] = (c >> p) & 1 ? 0xFFFF : 0;
        make_plan(&plans[6 + c], 4, set);
    }
}

/* the polygon from its vertices (x, y words, stride bytes apart; see
 * draw_vertices for top and flip); xcblit.s reads the colour ($14A6) */
static int draw_list(const int16_t *block, const int16_t *xy, int n, int stride,
                     int top, int flip)
{
    pp.block = block;
    pp.v = xy;
    pp.n = n;
    pp.stride = stride;
    pp.top = top;
    pp.flip = flip;
    xcb_poly(&pp);
    pp.top = -1;                        /* (xc_draw takes it as that) */
    return 0;
}

#else /* !XC_BLITTER */

static int nplanes;
static uint16_t plane_set[4];       /* $FFFF: the colour sets the plane */

/* Every blitter op Xope uses sets or clears the pixels of a mask in a
 * plane: S|D, ~S|D and fill 15 set, ~S&D, S&D and fill 0 clear. So a band
 * is done here in one pass over its rows, each row's "inside" mask put
 * into all planes at once; the pixels are those of Xope's blits. */

static inline void put(uint16_t *d, uint16_t in)
{
    uint16_t out = ~in;
    switch (nplanes) {
    case 4:
        d[3] = (d[3] & out) | (in & plane_set[3]);
        d[2] = (d[2] & out) | (in & plane_set[2]);
        /* fall through */
    case 2:
        d[1] = (d[1] & out) | (in & plane_set[1]);
        /* fall through */
    default:
        d[0] = (d[0] & out) | (in & plane_set[0]);
    }
}

#ifndef XC_EXACT
/* both edges in one word: Xope ANDs the masks in a buffer ($6C78), the
 * right ones inverted, then blits the buffer to each plane */
static void band_same(int16_t n)
{
    int16_t y;
    for (y = 0; y < n; y++, R.a += 80)
        put(R.a, (uint16_t)~*R.m++ & *L.m++);
    L.a = R.a;
}

/* the edges in different words: the words between them filled (per plane
 * a blit with no source, op 0 or 15), the left masks and the right ones
 * inverted */
static void band_diff(int16_t n)
{
    int16_t y, i, words = (int16_t)((R.a - L.a) / 4) - 1;
    int p;
    for (y = 0; y < n; y++, R.a += 80, L.a += 80) {
        uint16_t *w = L.a + 4;
        if (nplanes == 4)
            for (i = 0; i < words; i++, w += 4) {
                w[0] = plane_set[0];
                w[1] = plane_set[1];
                w[2] = plane_set[2];
                w[3] = plane_set[3];
            }
        else
            for (i = 0; i < words; i++, w += 4)
                for (p = 0; p < nplanes; p++)
                    w[p] = plane_set[p];
        put(R.a, (uint16_t)~*R.m++);
        put(L.a, *L.m++);
    }
}

static int bands(void)
{
    if (!edge_setup(&L, wr[0], wl[0]) && !side_next(&L))
        return 0;
    {
        pt_t A = *wr++, B = *wr;
        if (!edge_setup(&R, A, B) && !side_next(&R))
            return 0;
    }
    for (;;) {
        int16_t n = L.c < L.e ? L.c : L.e;
        if (R.c < n)
            n = R.c;
        if (R.e < n)
            n = R.e;
        if (n) {
            if (R.a == L.a)
                band_same(n);
            else if (L.a > R.a) {       /* crossed: nothing to draw */
                R.m += n;
                L.m += n;
                R.a += 80 * n;
                L.a += 80 * n;
            } else
                band_diff(n);
        }
        L.c -= n;
        L.e -= n;
        R.c -= n;
        R.e -= n;
        /* the side(s) whose rows ran out: the next edge (also when the
         * column ends with it: Xope's e - c <= 0) or column, left first */
        if (L.e == 0) {
            if (!side_next(&L))
                return 0;
        } else if (L.c == 0)
            next_column(&L);
        if (R.e == 0) {
            if (!side_next(&R))
                return 0;
        } else if (R.c == 0)
            next_column(&R);
    }
}

#endif /* !XC_EXACT */

/* $14A6: the colour */
static void set_colour(uint16_t pocom, uint16_t color)
{
    uint8_t c = color >> 8;
    int p, mode = (pocom >> 2) & 3;
    screen = *scrptr;
    if (mode == 1 || mode == 2) {           /* two ($2818), four ($40B0) */
        if (mode == 1)
            screen += c >> 4;               /* plane offset */
        nplanes = mode == 1 ? 2 : 4;
        for (p = 0; p < nplanes; p++)
            plane_set[p] = (c >> p) & 1 ? 0xFFFF : 0;
    } else {                                /* one plane ($14E8) */
        screen += c & 0x7F;
        nplanes = 1;
        plane_set[0] = c & 0x80 ? 0 : 0xFFFF;   /* bit 7: AND polygon */
    }
}

/* then the bands */
static int draw_list(uint16_t pocom, uint16_t color)
{
    set_colour(pocom, color);
#ifdef XC_EXACT
    return 0;                       /* (scan() has drawn it) */
#else
    return bands();
#endif
}

/* ------------------------------------------------------------------------
 * Small polygons: row by row
 *
 * Xope's tables cost a lot per edge and per band, so a polygon of up to
 * SCAN_H rows and SCAN_W pixels across (and on the screen) is filled row
 * by row instead: the ends of a row are where its two edges are at the
 * row, x = xa + (y - ya) * dx / dy, and the pixels xl < x <= xr are inside,
 * as between the tables' vertical edges: the point just left of and below
 * a pixel's coordinates decides.
 *
 * The ends are stepped in 13.19 fixed point. The step is |dx| times the
 * step for dx = 1 from a table, rounded to 16 bits, and an end starts half
 * such a step into its pixel: the rounding errors stay below that, so the
 * whole part of an end is that of the exact line (up to 80 rows and
 * pixels). An edge is the same numbers for two
 * small polygons that share it, so they neither overlap nor leave a gap.
 * A small one and one from the tables can, which is why
 * bit 4 of pocom keeps a polygon from being filled this way.
 *
 * On the ST xcblit.s does this with the CPU (.Lscan); this is the model of
 * its arithmetic.
 */
#define SCAN_H 64
#define SCAN_W 64

typedef struct {
    int32_t x, step;        /* the end at the row and its step, 13.19 */
    int16_t rows;           /* rows left in the edge */
    int16_t xa;             /* where the edge starts */
} scan_t;

/* the next edge of a side: from the vertex its walker is at to the next
 * one, forwards or backwards; horizontal edges are skipped. 0 when the
 * walker is where the other side's is, the bottom vertex, or the edge goes
 * up */
static int scan_edge(pt_t **w, const pt_t *other, int fwd, scan_t *s)
{
    for (;;) {
        pt_t A, B;
        int16_t dy, dx;
        uint16_t r, half;
        uint32_t step;
        if (*w == other)
            return 0;
        A = **w;
        *w += fwd ? 1 : -1;
        B = **w;
        dy = B.y - A.y;
        if (dy == 0)
            continue;
        if (dy < 0)                 /* (not convex: stay within its rows) */
            return 0;
        s->rows = dy;
        /* the step for dx = 1: 13.19, or 16.16 where that does not fit in a
         * word; half a step, 13.19 (xcblit.s: scanrcp) */
        dx = B.x - A.x;
        half = dy <= 4 ? 0xFFFF : (uint16_t)((1L << 18) / dy);
        s->x = (int32_t)((uint32_t)(uint16_t)(A.x << 3) << 16 | half);
        s->xa = A.x;
#ifdef XC_EXACT
        /* too long for the table: |dx| << 19 / dy in full, rounded down, in
         * two divisions (at most 200 / 2^19 too little at the end, and the
         * half step is 1/400 or more: exact up to 200 rows) */
        if (dy > SCAN_H || iabs(dx) > SCAN_W) {
            uint32_t q = udivmod((uint32_t)iabs(dx) << 3, dy);
            step = q << 16 | (uint16_t)udivmod(q & 0xFFFF0000u, dy);
            s->step = dx < 0 ? -(int32_t)step : (int32_t)step;
            return 1;
        }
#endif
        r = dy == 1 ? 0xFFFF : (uint16_t)(((dy <= 8 ? 1L << 16 : 1L << 19) + dy / 2) / dy);
        step = (uint32_t)(uint16_t)iabs(dx) * r;
        if (dy <= 8)
            step <<= 3;
        s->step = dx < 0 ? -(int32_t)step : (int32_t)step;
        return 1;
    }
}

/* a row: the pixels after the whole part of xl up to that of xr */
static void scan_row(uint16_t *row, int32_t xl, int32_t xr)
{
    uint16_t first = (uint16_t)((((uint32_t)xl >> 16) & 0xFFF8) >> 3) + 1;
    uint16_t last = (uint16_t)((((uint32_t)xr >> 16) & 0xFFF8) >> 3);
    uint16_t lm = 0xFFFF >> (first & 15), rm = (uint16_t)(0xFFFF << (15 - (last & 15)));
    int lw = first >> 4, rw = last >> 4, w;
    if (lw == rw)
        put(row + 4 * lw, lm & rm);
    else if (lw < rw) {                     /* (else crossed: nothing) */
        put(row + 4 * lw, lm);
        for (w = lw + 1; w < rw; w++)
            put(row + 4 * w, 0xFFFF);
        put(row + 4 * rw, rm);
    }
}

/* the polygon whose top vertex is at top, with its n vertices again after
 * them, from row ymin on. Which side is the left one shows at the top: the
 * edges start at the ends of the top edge, or at one vertex, where the
 * steps tell (and that row is empty) */
static int scan(pt_t *top, int n, int16_t ymin)
{
    pt_t *f = top, *b = top + n;
    scan_t F, B, *L, *R;
    uint16_t *row = screen + (int32_t)ymin * 80;
    int lf;
    if (!scan_edge(&f, b, 1, &F) || !scan_edge(&b, f, 0, &B))
        return 0;
    if (B.xa != F.xa)
        lf = B.xa > F.xa;
    else {
        F.x += F.step;
        B.x += B.step;
        F.rows--;
        B.rows--;
        row += 80;
        lf = B.step > F.step;
    }
    L = lf ? &F : &B;
    R = lf ? &B : &F;
    for (;;) {
        int16_t rows;
        if (L->rows == 0 && !(lf ? scan_edge(&f, b, 1, L) : scan_edge(&b, f, 0, L)))
            return 0;
        if (R->rows == 0 && !(lf ? scan_edge(&b, f, 0, R) : scan_edge(&f, b, 1, R)))
            return 0;
        rows = L->rows < R->rows ? L->rows : R->rows;
        L->rows -= rows;
        R->rows -= rows;
        for (; rows; rows--, row += 80) {
            scan_row(row, L->x, R->x);
            L->x += L->step;
            R->x += R->step;
        }
    }
}

/* list[0..n-1]: again after them, the top vertex (the last of the highest)
 * and whether the polygon is small enough for the rows (xcblit.s: VERTS,
 * SMALL) */
static int scan_wanted(int n, uint16_t pocom, int *top, int16_t *ymin)
{
    int16_t y0 = 4096, y1 = -4096, x0 = 4096, x1 = -4096;
    int i;
    for (i = 0; i < n; i++) {
        list[n + i] = list[i];
        if (!(y0 < list[i].y)) {
            y0 = list[i].y;
            *top = i;
        }
        if (y1 < list[i].y)
            y1 = list[i].y;
        if (x0 > list[i].x)
            x0 = list[i].x;
        if (x1 < list[i].x)
            x1 = list[i].x;
    }
    *ymin = y0;
#ifdef XC_EXACT
    return 1;                       /* (bit 4 of pocom has nothing to do) */
#endif
    return !(pocom & 0x10) &&       /* (bit 4: from the tables) */
           (uint16_t)(y1 - y0) <= SCAN_H && x0 >= 0 && x1 <= 319 && (uint16_t)(x1 - x0) <= SCAN_W;
}

#endif /* !XC_BLITTER */

/* ------------------------------------------------------------------------
 * Back side test ($92A and the jump table at $6316)
 *
 * The directions to the last and to the second vertex as pseudo angles:
 * the slope times 2047*16/x, in one octant; the quadrants (the signs) decide
 * on their own or say which way to compare.
 */
#ifndef XC_BLITTER
enum { CMP_LAST, CMP_SECOND, BACK, FRONT };
static const uint8_t facetab[16] = {
    CMP_SECOND, BACK, FRONT, CMP_LAST, FRONT, CMP_LAST, CMP_SECOND, BACK,
    BACK, CMP_SECOND, CMP_LAST, FRONT, CMP_LAST, FRONT, BACK, CMP_SECOND
};
#endif

#ifdef XC_BLITTER
#define facing(d, la, se) xcb_facing(d, la, se, rcp)
#else
/* pseudo angle of (dx, dy) */
static uint16_t angle(uint16_t dx, uint16_t dy)
{
    if (dy > dx)
        return (uint16_t)(dx * rcp[dy]);
    return (uint16_t)(-32 - (uint16_t)(dy * rcp[dx]));
}

/* 0: the back side is towards the viewer, 1: the front. d, la, se: the
 * first, the last and the second vertex (x, y words). xcblit.s has the
 * same in assembler. */
static int facing(const int16_t *d, const int16_t *la, const int16_t *se)
{
    int16_t x0 = d[0], y0 = d[1], xa = la[0], ya = la[1], xb = se[0], yb = se[1];
    int q = (x0 < xa) | (y0 < ya) << 1 | (x0 < xb) << 2 | (y0 < yb) << 3;
    uint16_t a, b;
    switch (facetab[q]) {
    case BACK:
        return 0;
    case FRONT:
        return 1;
    }
    a = angle(iabs(x0 - xa), iabs(y0 - ya));
    b = angle(iabs(x0 - xb), iabs(y0 - yb));
    return facetab[q] == CMP_LAST ? b > a : a > b;
}
#endif

/* ------------------------------------------------------------------------
 * Clipping ($B5C-$1418), Sutherland-Hodgman against z, then x, then y.
 *
 * A pass reads the vertices from one buffer and writes to the other. Like
 * Xope's it copies the first two vertices after the last and walks n + 1
 * edges, starting as if the first vertex were inside; the state (inside,
 * below, above) is where the loop is, and how the loop ends decides
 * whether the last vertex, which repeats the first, is dropped.
 */
/* base +- ((|to - base| * t) >> 16) */
static int16_t lerp(int16_t base, int16_t to, uint16_t t)
{
    int16_t d = to - base;
    return d >= 0 ? (int16_t)(base + mulhi(d, t)) : (int16_t)(base - mulhi(-d, t));
}

/* coordinate k of p (pt_t is x, y, z) */
#define COORD(p, k) (((const int16_t *)(p))[k])

/* Where the edge from p to q crosses coordinate k = b, measured from p, in
 * Xope's 16.16 fixed point (all the crossing helpers do this) */
static void cut(const pt_t *p, const pt_t *q, int k, int16_t b, pt_t *r)
{
    uint16_t t = frac(iabs(b - COORD(p, k)), iabs(COORD(q, k) - COORD(p, k)));
    r->x = lerp(p->x, q->x, t);
    r->y = lerp(p->y, q->y, t);
    r->z = 0;
    ((int16_t *)r)[k] = b;
}

/* An edge across both limits ($E66 / $EC6 and in z $1242 / $132E): at b1
 * from prev, at b2 from cur. (In z, where x decreases, Xope steps y the
 * wrong way.) */
static pt_t *cross2(const pt_t *prev, const pt_t *cur, int k, int16_t b1, int16_t b2,
                    pt_t *out)
{
    cut(prev, cur, k, b1, &out[0]);
    cut(cur, prev, k, b2, &out[1]);
    return out + 2;
}

/* One pass ($B76 z, $C28 x, $CCA y): clips coordinate k. in[0..n] (n =
 * count - 1); returns the new count - 1. Xope copies the first two vertices
 * after the last and walks n + 1 edges from the second one, starting as if
 * the first vertex were inside: here the walk wraps round instead. The
 * state (inside, below, above) is where the loop is, and how the loop ends
 * decides whether the last vertex, which repeats the first, is dropped. The
 * labels are the x pass's. */
static int16_t clip_pass(const pt_t *in, pt_t *out, int16_t n, int k)
{
    const pt_t *cur = in + 1, *prev = in, *end = in + n + 1;
    int16_t lo = clip_lo[k], hi = clip_hi[k], fp = -1, d0 = n + 1, c;
#define STEP() do { prev = cur; if (++cur == end) cur = in; } while (0)

inside:                                 /* $C4A */
    c = COORD(cur, k);
    if (c < lo || hi < c) {             /* leaving ($D6A, $DAA) */
        int16_t pc = COORD(prev, k);
        if (c < lo ? hi < pc : pc < lo) {
            out = c < lo ? cross2(prev, cur, k, hi, lo, out)
                         : cross2(prev, cur, k, lo, hi, out);
            fp += 2;
        } else if (c < lo ? !(pc < lo) : !(hi < pc)) {
            cut(prev, cur, k, c < lo ? lo : hi, out++);
            fp++;
        }
        STEP();
        if (--d0 == -1)
            return fp;
        goto outside;
    }
    *out++ = *cur;
    fp++;
    STEP();
next:
    if (--d0 != -1)
        goto inside;
    return fp - 1;

outside:                                /* $C72 below, $C9A above */
    {
        int below = c < lo;             /* where the last vertex was */
        c = COORD(cur, k);
        if (below ? hi < c : c < lo) {  /* across both: $E66, $EC6 */
            out = below ? cross2(prev, cur, k, lo, hi, out)
                        : cross2(prev, cur, k, hi, lo, out);
            fp += 2;
            STEP();
            if (--d0 != -1)
                goto outside;
            return fp - 1;
        }
        if (below ? c < lo : hi < c) {  /* still outside */
            STEP();
            if (--d0 != -1)
                goto outside;
            return fp;
        }
        /* entering ($DEA, $E28): at the limit from cur, then cur */
        if (c != (below ? lo : hi)) {
            cut(cur, prev, k, below ? lo : hi, out++);
            fp++;
        }
        *out++ = *cur;
        fp++;
        STEP();
        goto next;
    }
#undef STEP
}

/* ------------------------------------------------------------------------
 * Entries
 */
/* walk the list from list[0] forwards and from list[last] backwards */
static int draw_from(int last, const int16_t *block)
{
#ifdef XC_BLITTER
    return draw_list(block, &list[0].x, last + 1, sizeof(pt_t), 0, 0);
#else
    uint16_t pocom = block[0], color = block[1];
    int top = 0;
    int16_t ymin;
    if (scan_wanted(last + 1, pocom, &top, &ymin)) {
        set_colour(pocom, color);
        return scan(&list[top], last + 1, ymin);
    }
    wr = &list[0];
    wl = &list[last];
    return draw_list(pocom, color);
#endif
}

/* $1464: double the list (for walking round it), find the top vertex (the
 * last of the highest), turn the list round if the polygon faces the other
 * way, and draw. The vertices are x, y words, stride bytes apart. */
static int draw_vertices(const int16_t *xy, int n, int stride, int flip,
                         const int16_t *block)
{
#ifdef XC_BLITTER
    return draw_list(block, xy, n, stride, -1, flip);
#else
    uint16_t pocom = block[0], color = block[1];
    int i, top = 0;
    int16_t ymin;
    for (i = 0; i < n; i++) {
        list[i].x = xy[0];
        list[i].y = xy[1];
        xy = (const int16_t *)((const uint8_t *)xy + stride);
    }
    if (scan_wanted(n, pocom, &top, &ymin)) {
        set_colour(pocom, color);
        return scan(&list[top], n, ymin);
    }
    if (flip)                       /* reverse list[top + 1 .. top + n - 1] */
        for (i = 1; i < n - i; i++) {
            pt_t t = list[top + i];
            list[top + i] = list[top + n - i];
            list[top + n - i] = t;
        }
    wr = &list[top];
    wl = &list[top + n - 1];
    return draw_list(pocom, color);
#endif
}

/* $AD0 with clipping: against z if bit 6 says the data has it, then x and
 * y; then repeated vertices are dropped ($141A) */
static int __attribute__((noinline)) draw_clipped(int16_t *block, int n, int flip)
{
    int16_t *d = block + 2;
    int i, k = 0, z = (block[0] & 0x40) != 0, stride = z ? 3 : 2;
    pt_t bufa[MAXCLIP], bufb[MAXCLIP];
    int16_t fp;
    const int16_t *p;

#ifndef XC_BLITTER                      /* (xcblit.s did this on the ST) */
    /* all inside the limits (the usual case): the passes would only turn
     * the list round, which draws the same; the repeated vertices are
     * still dropped, from the block */
    p = d;
    for (i = 0; i < n; i++, p += stride)
        if (p[0] < clip_lo[0] || clip_hi[0] < p[0] || p[1] < clip_lo[1] || clip_hi[1] < p[1] ||
            (z && (p[2] < clip_lo[2] || clip_hi[2] < p[2])))
            break;
    if (i == n) {
        int16_t px = -1, py = -1;
        for (i = 0, p = d; i < n; i++, p += stride)
            if (p[0] != px || p[1] != py) {
                bufa[k].x = px = p[0];
                bufa[k].y = py = p[1];
                k++;
            }
        if (px == d[0] && py == d[1])
            k--;
        if (k < 3)
            return -1;
        return draw_vertices(&bufa[0].x, k, sizeof(pt_t), flip, block);
    }
#endif
    for (i = 0, p = d; i < n; i++, p += stride) {
        bufb[i].x = p[0];
        bufb[i].y = p[1];
        bufb[i].z = z ? p[2] : 0;
    }
    fp = n - 1;
    if (z) {
        fp = clip_pass(bufb, bufa, fp, 2);
        if (fp < 2)
            return -1;
        memcpy(bufb, bufa, sizeof(pt_t) * (fp + 1));
    }
    fp = clip_pass(bufb, bufa, fp, 0);
    if (fp < 2)
        return -1;
    fp = clip_pass(bufa, bufb, fp, 1);

    /* $141A: drop repeated vertices (also the last if it is the first);
     * (-1, -1) counts as repeated at the start */
    if (fp < 0)
        return -1;
    {
        pt_t prev = { -1, -1, 0 };
        for (i = 0; i <= fp; i++)
            if (bufb[i].x != prev.x || bufb[i].y != prev.y)
                bufa[k++] = prev = bufb[i];
        if (prev.x == bufb[0].x && prev.y == bufb[0].y)
            k--;
        if (k < 3)
            return -1;
        return draw_vertices(&bufa[0].x, k, sizeof(pt_t), flip, block);
    }
}

#ifdef XC_BLITTER
/* xc_draw is in xcblit.s: the back side test and the polygon. With a
 * vertex outside the limits it comes here */
int xc_clipped(int16_t *block, int flip)
{
    return draw_clipped(block, ((uint16_t)block[0] >> 8) + 1, flip);
}
#else
int xc_draw(int16_t *block)
{
    uint16_t pocom = block[0];
    int n = (pocom >> 8) + 1, flip;
    const int16_t *d = block + 2;

    /* $AD0: which side is towards the viewer */
    flip = pocom & 0x40 ? facing(d, d + 3 * (n - 1), d + 3) : facing(d, d + 2 * (n - 1), d + 2);
    if (!(pocom & (flip ? 2 : 1)))
        return -1;
    if (pocom & 0x20)                       /* $1456: no clipping: x, y */
        return draw_vertices(d, n, 4, flip, block);
    return draw_clipped(block, n, flip);
}
#endif

#ifdef XC_BLITTER
/* xc_draw3 and xc_draw4 are in xcblit.s, which draws the small ones; the
 * others come here */
int xc_tri(int16_t *block);
int xc_quad(int16_t *block);
#define xc_draw3 xc_tri
#define xc_draw4 xc_quad
#endif

/* the vertices of the triangle and quad entries, maybe turned round */
static int corners(int16_t *block, pt_t *v, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        v[i].x = block[2 + 2 * i];
        v[i].y = block[3 + 2 * i];
    }
    i = facing(block + 2, block + 2 + 2 * (n - 1), block + 4);
    if (!(block[0] & (i ? 2 : 1)))
        return 0;
    if (i) {
        pt_t t = v[1];
        v[1] = v[n - 1];
        v[n - 1] = t;
    }
    return 1;
}

/* list[] = v rotated to start at v[s] (the original rotates the block
 * too) */
static void rotate(const pt_t *v, int n, int s)
{
    int i;
    for (i = 0; i < n; i++)
        list[i] = v[s + i < n ? s + i : s + i - n];
}

/* $962: triangles; the top vertex is rotated to the front, the list is
 * walked without doubling it */
int xc_draw3(int16_t *block)
{
    pt_t v[3];
    int s;
    if (!corners(block, v, 3))
        return -1;
    if (v[1].y > v[0].y)            /* the start, as Xope's comparisons
                                     * choose it ($9DE) */
        s = v[2].y < v[0].y ? 2 : 0;
    else
        s = v[2].y > v[1].y ? 1 : 2;
    rotate(v, 3, s);
    return draw_from(2, block);
}

/* $A0A: quadrangles */
int xc_draw4(int16_t *block)
{
    pt_t v[4];
    int s;
    if (!corners(block, v, 4))
        return -1;
    /* $A88: the start, as Xope's comparisons choose it */
    if (v[1].y > v[0].y && !(v[2].y < v[0].y))
        s = v[3].y < v[0].y ? 3 : 0;
    else if (!(v[1].y > v[0].y) && v[2].y > v[1].y)
        s = v[3].y < v[1].y ? 3 : 1;
    else
        s = v[3].y > v[2].y ? 2 : 3;
    rotate(v, 4, s);
    return draw_from(3, block);
}

/* for tests: the tables in Xope's layout, to compare with its buffer
 * (offsets from the buffer start, BASE its address) */
size_t xc_dump_tables(uint8_t *buf, size_t size, uint32_t base)
{
#ifdef XC_EXACT
    (void)buf, (void)size, (void)base;
    return 0;                       /* there are none */
#else
    int set, g, s, i;
    size_t o;
#define W16(off, v) do { if ((size_t)(off) + 2 <= size) { buf[(off)] = (uint8_t)((v) >> 8); \
                         buf[(off) + 1] = (uint8_t)(v); } } while (0)
#define W32(off, v) do { W16((off), (uint32_t)(v) >> 16); W16((off) + 2, (v)); } while (0)
    memset(buf, 0, size);
    for (set = 0; set < 2; set++) {
        size_t mbase = set ? 0xbc50 : 0, dbase = set ? 0x1af00 : 0x178a0;
        for (i = 0; i < MASKWORDS; i++)
            W16(mbase + 2 * i, masks[set][i]);
        for (g = 0; g < NGROUPS; g++)
            for (s = 0; s < 16; s++) {
                const desc_t *d = &desc[set][g][s];
                o = dbase + 96 * g + 6 * s;
                if (o + 6 > 0x1e560 || (set == 0 && o + 6 > 0x1af00))
                    continue;
                W16(o, d->count);
                if (d->m)
                    W32(o + 2, base + mbase + 2 * (uint32_t)(d->m - masks[set]));
                else                    /* group 0: Xope stores small numbers */
                    W32(o + 2, set ? 2 * s + 2 : 2 * s);
            }
    }
    for (i = 0; i < 520; i++) {
        const step_t *e = i < 320 ? &shallow[i] : &steep[i - 320];
        o = 0x1e560 + 8 * i;
        W32(o, e->pat);
        W16(o + 4, 96 * e->gs);
        W16(o + 6, 96 * e->gl);
    }
    for (i = 0; i < 320; i++) {
        W16(0x1f5a0 + 2 * i, t320[i]);
        W16(0x1f820 + 2 * i, t200[i]);
    }
    for (i = 0; i < 2048; i++)
        W16(0x1faa0 + 2 * i, rcp[i]);
    return 0x1faa0 + 2 * 2048;
#undef W16
#undef W32
#endif
}
