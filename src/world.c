/* The planets: height maps made from a seed. Hills are pyramids, mesas and
 * ridges on a grid, so most of their cells are plane (one polygon), and
 * only the cells on a hill's corners are split in two triangles. Level
 * ground costs no polygons at all: it is the colour below the horizon.
 *
 * Mountains are higher than the ship can fly. A ring of them goes all the
 * way round the planet; three rings or more divide it, and then the valleys
 * cut through them are the only ways across. Bridges go over valleys. */
#include "common.h"

s16 hmap[MAPN * MAPN];
cell_t cells[MAPN * MAPN];
crest_t crest[NCREST];
s16 ncrest;
part_t parts[NPARTS];
s16 nparts;

/*  name     seed  pods need  tur cra fig sna vau  hil mes rid lak  maxh
 *  rings ranges broad valleys width bridges viaducts towers  peak */
const planet_t planets[NPLANETS] = {
    { "OLIVINE",   0x1d3b,  7,  5,  3, 0, 1, 0, 1, 40, 7, 8,  6, 1000,
      0, 3, 0, 1, 2, 2, 1, 1, 2300,
      { 0x25a, 0x9ce }, { 0x483, 0x26a }, { 0x231, 0x452, 0x673, 0x9a5 } },
    { "RUSTBOWL",  0x4a71,  8,  6,  4, 3, 1, 0, 2, 24, 14, 8,  4, 1100,
      1, 2, 0, 2, 2, 2, 1, 2, 2350,
      { 0x623, 0xda6 }, { 0xa63, 0x832 }, { 0x411, 0x721, 0xb42, 0xe85 } },
    { "GLACIA",    0x7e19,  8,  7,  5, 2, 2, 1, 1, 40, 4, 8, 12, 1300,
      1, 3, 0, 2, 2, 3, 1, 1, 2400,
      { 0x127, 0x6ad }, { 0xace, 0x48c }, { 0x347, 0x56a, 0x89c, 0xdef } },
    { "MAUVAIS",   0x2c4d,  9,  7,  4, 4, 2, 1, 3, 24, 10, 12,  5, 1200,
      2, 2, 0, 2, 2, 3, 1, 2, 2400,
      { 0x204, 0x837 }, { 0x648, 0x326 }, { 0x213, 0x435, 0x758, 0xa8b } },
    { "CINDER",    0x5b27,  9,  8,  6, 3, 3, 1, 2, 36, 6, 10, 11, 1500,
      2, 2, 1, 2, 2, 3, 1, 2, 2450,
      { 0x100, 0x721 }, { 0x433, 0xc30 }, { 0x211, 0x422, 0x644, 0x977 } },
    { "VERDIGRIS", 0x6f03, 10,  8,  5, 5, 3, 2, 3, 26, 14, 8,  9, 1300,
      3, 1, 1, 2, 2, 4, 1, 2, 2450,
      { 0x043, 0x4b8 }, { 0x276, 0x154 }, { 0x132, 0x264, 0x4a6, 0x8d9 } },
    { "HALCYON",   0x3a95, 10,  9,  7, 4, 4, 2, 2, 26, 8, 10,  8, 1600,
      3, 2, 1, 2, 1, 4, 1, 2, 2500,
      { 0x349, 0xfb8 }, { 0xca6, 0x79c }, { 0x534, 0x865, 0xb97, 0xeda } },
    { "NADIR",     0x0b6d, 11, 10,  9, 5, 5, 2, 3, 26, 8, 10,  8, 1700,
      4, 1, 1, 3, 1, 4, 1, 3, 2550,
      { 0x000, 0x225 }, { 0x333, 0x808 }, { 0x112, 0x335, 0x558, 0x88c } },
};

static s16 umod3(s16 i) { while (i >= 3) i -= 3; return i; }

static s16 clear_of_portal(s16 gx, s16 gz, s16 r)
{
    return iabs(gx - 32) > r + 3 || iabs(gz - 32) > r + 3;
}

/* raise the corners within r of the segment (x0..x1, z0..z1) to h, going
 * down to the ground from t on */
static void stamp(s16 x0, s16 x1, s16 z0, s16 z1, s16 r, s16 t, s16 h)
{
    s16 x, z, dx, dz, d;
    for (z = z0 - r + 1; z < z1 + r; z++) {
        dz = z < z0 ? z0 - z : z > z1 ? z - z1 : 0;
        for (x = x0 - r + 1; x < x1 + r; x++) {
            s16 v = h, *p = &hmap[MIDX(x, z)];
            dx = x < x0 ? x0 - x : x > x1 ? x - x1 : 0;
            d = dx > dz ? dx : dz;
            if (d > t)
                v = sdiv(smul16(h, r - d), r - t);
            if (v > *p)
                *p = v;
        }
    }
}

/* the colour of a slope: gx, gz are how much it rises along x and z. The
 * light comes from low x and z. */
static u8 slope_colour(s16 gx, s16 gz)
{
    s16 l = gx + (gz >> 1);
    if (gx == 0 && gz == 0)
        return C_GROUND2;
    if (l > 200)
        return C_ROCK3;
    if (l > 0)
        return C_ROCK2;
    return l > -200 ? C_ROCK1 : C_ROCK0;
}

/* ------------------------------------------------------------------------
 * Mountains. a goes along the range and b across it: axis 0 is a range
 * along x.
 */
static s16 *corner(s16 axis, s16 a, s16 b)
{
    return axis ? &hmap[MIDX(b, a)] : &hmap[MIDX(a, b)];
}

typedef struct { s16 axis, a0, len, mid, broad; s8 off[MAPN + 1]; } range_t;
#define NVALLEYS 16
typedef struct { s16 axis, a, b0, b1, width; } valley_t;
static valley_t valleys[NVALLEYS];
static s16 nvalleys;

static void make_range(const range_t *g, const planet_t *p, s16 ring)
{
    static const s16 prof[3] = { 16384, 9000, 3300 };   /* a steep top */
    s16 i, d, h = 0, dh = 0, first = 0, end = g->broad + 2;
    for (i = 0; i <= g->len; i++) {
        s16 a = g->a0 + i, b = g->mid + g->off[i], v;
        if (i == 0) {
            first = h = p->peak + rndn(600);
        }
        if (umod3(i) == 0) {            /* the next top is three cells on */
            s16 to = ring && i + 3 >= g->len ? first : p->peak + rndn(600);
            dh = (to - h) / 3;
        }
        v = h;
        if (!ring) {                    /* down at both ends */
            s16 e = i < g->len - i ? i : g->len - i;
            if (e < 2)
                v = mul14(h, prof[2 - e]);
        }
        for (d = -end; d <= end; d++) {
            s16 e = iabs(d) - g->broad, *q = corner(g->axis, a, b + d);
            s16 y = mul14(v, prof[e < 0 ? 0 : e]);
            if (y > *q)
                *q = y;
        }
        if (!(i & 1) && ncrest < NCREST) {
            crest_t *c = &crest[ncrest++];
            c->gx = (g->axis ? b : a) & MAPMASK;
            c->gz = (g->axis ? a : b) & MAPMASK;
            c->x = c->gx << CSHIFT;
            c->z = c->gz << CSHIFT;
            c->joined = i > 0;
        }
        h += dh;
    }
}

/* Cuts a valley through a range. Its floor is level and width cells wide,
 * the sides go up by WALL a cell, and a broad range's valley has bends. */
#define WALL 1300
static int make_valley(const range_t *g, s16 at, s16 width)
{
    s16 c = g->mid + g->off[at], end = g->broad + 5, a = g->a0 + at, b, i;
    s16 s0 = 0, s1 = 0;
    if (nvalleys >= NVALLEYS)
        return 0;
    if (g->broad) {
        s0 = rndn(3) - 1;
        s1 = rndn(3) - 1;
    }
    for (i = 0; i <= width; i++)        /* is there a way on, at both ends? */
        if (*corner(g->axis, a + s0 + i, c - end - 1) > 800 ||
            *corner(g->axis, a + s0 + i, c - end - 2) > 800 ||
            *corner(g->axis, a + s1 + i, c + end + 1) > 800 ||
            *corner(g->axis, a + s1 + i, c + end + 2) > 800)
            return 0;
    for (b = -end; b <= end; b++) {
        s16 s = b < -1 ? s0 : b > 2 ? s1 : 0;
        for (i = -2; i <= width + 2; i++) {
            s16 e = i < 0 ? -i : i > width ? i - width : 0;
            s16 *q = corner(g->axis, a + s + i, c + b);
            e *= WALL;
            if (*q > e)
                *q = e;
        }
    }
    {
        valley_t *v = &valleys[nvalleys++];
        v->axis = g->axis;
        v->a = a;
        v->b0 = c - end;
        v->b1 = c + end;
        v->width = width;
    }
    return 1;
}

static void make_mountains(const planet_t *p)
{
    static range_t gs[8];               /* (large for the stack) */
    s16 n = p->rings + p->ranges, i, k;
    for (i = 0; i < n; i++) {
        range_t *g = &gs[i];
        s16 ring = i < p->rings, o = 0;
        g->broad = p->broad ? rndn(p->broad + 1) : 0;
        if (ring) {                     /* on both sides of the portal in turn */
            g->axis = i & 1;
            g->a0 = 0;
            g->len = MAPN;
            g->mid = i & 2 ? 14 + rndn(6) : 44 + rndn(6);
        } else {
            s16 tries = 20;
            do {
                g->axis = rnd() & 1;
                g->len = 12 + rndn(10);
                g->a0 = rndn(MAPN);
                g->mid = rndn(MAPN);
            } while (iabs(g->mid - 32) < 11 && --tries);
            if (!tries)
                g->mid = 48;
        }
        for (k = 0; k <= g->len; k++) {         /* it wanders */
            if (ring && k > MAPN - 5)
                o = o > 0 ? o - 1 : o < 0 ? o + 1 : 0;
            else if (k && !(k & 1)) {
                o += rndn(3) - 1;
                o = o > 3 ? 3 : o < -3 ? -3 : o;
            }
            g->off[k] = o;
        }
        make_range(g, p, ring);
    }
    for (i = 0; i < n; i++) {
        range_t *g = &gs[i];
        s16 want = i < p->rings ? p->valleys : 1, tries, part = g->len;
        if (want > 1)
            part = sdiv(g->len, want);
        for (k = 0; k < want; k++)      /* spread along the range */
            for (tries = 0; tries < 30; tries++)
                if (make_valley(g, (k * part + 4 + rndn(part - 7)), p->width))
                    break;
    }
}

/* ------------------------------------------------------------------------
 * Structures
 */
static part_t *new_part(s16 axis, s16 a, s16 b, s16 kind)
{
    part_t *t;
    cell_t *c;
    if (nparts >= NPARTS)
        return 0;
    t = &parts[nparts++];
    t->gx = (axis ? b : a) & MAPMASK;
    t->gz = (axis ? a : b) & MAPMASK;
    t->axis = axis;
    t->kind = kind;
    t->a0t = t->a0b = -CELL / 2;
    t->a1t = t->a1b = CELL / 2;
    c = &cells[MIDX(t->gx, t->gz)];
    c->flags |= CF_BUILT | CF_TAKEN;
    if (kind & PK_PILLAR)
        c->flags |= CF_HIGH;
    return t;
}

/* over a valley, from one side to the other, where the sides are even */
static int make_bridge(const valley_t *v)
{
    s16 b, s, i, w = v->width, mid = (v->b0 + v->b1) >> 1, k;
    for (k = 0; k < 10; k++) {          /* from the middle on */
        b = mid + (k & 1 ? -((k + 1) >> 1) : k >> 1);
        for (s = -1; s <= 1; s++) {
            s16 a = v->a + s, ok = 1, top, r;
            for (i = -1; i <= w + 1; i++) {
                s16 h = i < 0 || i > w ? WALL : 0;
                if (*corner(v->axis, a + i, b) != h || *corner(v->axis, a + i, b + 1) != h)
                    ok = 0;
            }
            if (!ok)
                continue;
            top = 860 + rndn(200);
            for (i = -1; i <= w; i++) {
                part_t *t = new_part(v->axis, a + i, b, PK_DECK);
                if (!t)
                    return 0;
                t->top = top;
                t->b0 = t->b1 = top - 130;
                if (i < 0) {            /* as far as the rock, whose slope it has */
                    t->b0 = top - 300;
                    r = sdiv((s32)top << CSHIFT, WALL);
                    t->a0t = CELL / 2 - r;
                    r = sdiv((s32)t->b0 << CSHIFT, WALL);
                    t->a0b = CELL / 2 - r;
                } else if (i == w) {
                    t->b1 = top - 300;
                    r = sdiv((s32)top << CSHIFT, WALL);
                    t->a1t = r - CELL / 2;
                    r = sdiv((s32)t->b1 << CSHIFT, WALL);
                    t->a1b = r - CELL / 2;
                }
            }
            return 1;
        }
    }
    return 0;
}

/* on level ground, on pillars */
static void make_viaduct(void)
{
    s16 tries = 200, i;
    while (tries--) {
        s16 axis = rnd() & 1, a = rndn(MAPN), b = rndn(MAPN), n = 3 + rndn(3), top;
        for (i = 0; i < n; i++) {
            s16 x = (axis ? b : a + i) & MAPMASK, z = (axis ? a + i : b) & MAPMASK;
            const cell_t *c = &cells[MIDX(x, z)];
            if (c->kind != CK_FLAT || c->flags & CF_TAKEN || !clear_of_portal(x, z, 3))
                break;
        }
        if (i < n)
            continue;
        top = 750 + rndn(300);
        for (i = 0; i < n; i++) {
            part_t *t = new_part(axis, a + i, b, PK_DECK | PK_PILLAR | (i ? 0 : PK_END0) |
                                 (i < n - 1 ? 0 : PK_END1));
            if (!t)
                return;
            t->top = top;
            t->b0 = t->b1 = top - 140;
        }
        return;
    }
}

static void make_structures(const planet_t *p)
{
    s16 i, n = p->bridges;
    for (i = 0; i < nvalleys && n; i++)
        n -= make_bridge(&valleys[i]);
    for (i = 0; i < p->viaducts; i++)
        make_viaduct();
    for (i = 0; i < p->towers; i++) {
        u16 x, z;
        part_t *t;
        if (!flat_spot(&x, &z, 4))
            return;
        t = new_part(0, x >> CSHIFT, z >> CSHIFT, PK_PILLAR);
        if (!t)
            return;
        t->top = 750 + rndn(520);       /* with a nest on it */
        t->b0 = t->b1 = t->top;
    }
}

int built_at(u16 x, s16 y, u16 z, s16 room)
{
    s16 gx = x >> CSHIFT, gz = z >> CSHIFT, i;
    const part_t *t = parts;
    if (!(cells[MIDX(gx, gz)].flags & CF_BUILT))
        return 0;
    for (i = 0; i < nparts; i++, t++) {
        s16 dx, dz, low = t->b0 < t->b1 ? t->b0 : t->b1;
        if (t->gx != gx || t->gz != gz)
            continue;
        dx = (x & (CELL - 1)) - CELL / 2;
        dz = (z & (CELL - 1)) - CELL / 2;
        if (y > t->top + room)
            return 0;
        if (t->kind & PK_DECK && y > low - room &&
            iabs(t->axis ? dx : dz) < DECK_W + room)
            return 1;
        return t->kind & PK_PILLAR && iabs(dx) < PILLAR_W + room && iabs(dz) < PILLAR_W + room;
    }
    return 0;
}

void world_make(const planet_t *p)
{
    s16 i, gx, gz;

    rnd_seed = p->seed;
    ncrest = nparts = nvalleys = 0;
    for (i = 0; i < MAPN * MAPN; i++)
        hmap[i] = 0;

    for (i = 0; i < p->hills + p->mesas + p->ridges; i++) {
        s16 x = rndn(MAPN), z = rndn(MAPN), r = 1 + rndn(3);
        s16 h = (p->maxh >> 2) + rndn(p->maxh - (p->maxh >> 2));
        s16 len = 0, top = 0, x1 = x, z1 = z;
        if (r == 1 && h > 700)
            h = 700;                    /* no needles */
        if (i >= p->hills + p->mesas) {         /* a ridge */
            len = 2 + rndn(5);
            r = 1 + (r > 2);
            if (rnd() & 1)
                x1 += len;
            else
                z1 += len;
        } else if (i >= p->hills) {             /* a mesa */
            r = 2 + rndn(2);
            top = 1;
            h = h / 2 + 100;
        }
        if (clear_of_portal(x, z, r + len) && clear_of_portal(x1, z1, r + len))
            stamp(x, x1, z, z1, r, top, h);
    }

    make_mountains(p);
    for (i = 0; i < ncrest; i++)        /* (the valleys are cut now) */
        crest[i].y = hmap[MIDX(crest[i].gx, crest[i].gz)];

    for (gz = 0; gz < MAPN; gz++)
        for (gx = 0; gx < MAPN; gx++) {
            s16 h00 = hmap[MIDX(gx, gz)], h10 = hmap[MIDX(gx + 1, gz)];
            s16 h01 = hmap[MIDX(gx, gz + 1)], h11 = hmap[MIDX(gx + 1, gz + 1)];
            cell_t *c = &cells[MIDX(gx, gz)];
            s16 twist = h00 + h11 - h01 - h10;
            c->flags = h00 > 1100 || h10 > 1100 || h01 > 1100 || h11 > 1100 ? CF_HIGH : 0;
            if (!(h00 | h10 | h01 | h11)) {
                c->kind = CK_FLAT;
                c->ca = c->cb = C_GROUND;
            } else if (iabs(twist) < 4) {
                c->kind = CK_QUAD;
                c->ca = c->cb = slope_colour(h10 - h00, h01 - h00);
            } else if (twist > 0) {     /* the diagonal that is higher */
                c->kind = CK_DIAG0;
                c->ca = slope_colour(h11 - h01, h01 - h00);
                c->cb = slope_colour(h10 - h00, h11 - h10);
            } else {
                c->kind = CK_DIAG1;
                c->ca = slope_colour(h10 - h00, h01 - h00);
                c->cb = slope_colour(h11 - h01, h11 - h10);
            }
        }

    /* lakes: level cells with a colour of their own */
    for (i = 0; i < p->lakes; i++) {
        s16 x = rndn(MAPN), z = rndn(MAPN), n = 6;
        while (n--) {
            cell_t *c = &cells[MIDX(x, z)];
            if (c->kind == CK_FLAT && clear_of_portal(x & MAPMASK, z & MAPMASK, 0)) {
                c->kind = CK_QUAD;
                c->ca = C_GROUND2;
            }
            if (rnd() & 1)
                x++;
            else
                z++;
        }
    }
    make_structures(p);
}

s16 height(u16 x, u16 z)
{
    s16 gx = x >> CSHIFT, gz = z >> CSHIFT;
    s16 fx = (x & (CELL - 1)) << 4, fz = (z & (CELL - 1)) << 4;     /* 2.14 */
    s16 i = MIDX(gx, gz), kind = cells[i].kind;
    s16 h00 = hmap[i], h10, h01, h11;
    if (kind == CK_FLAT)
        return 0;
    h10 = hmap[MIDX(gx + 1, gz)];
    h01 = hmap[MIDX(gx, gz + 1)];
    h11 = hmap[MIDX(gx + 1, gz + 1)];
    if (kind == CK_DIAG1) {
        if (fx + fz < 16384)
            return h00 + mul14(h10 - h00, fx) + mul14(h01 - h00, fz);
        return h11 + mul14(h01 - h11, 16384 - fx) + mul14(h10 - h11, 16384 - fz);
    }
    if (fz > fx)
        return h00 + mul14(h01 - h00, fz) + mul14(h11 - h01, fx);
    return h00 + mul14(h10 - h00, fx) + mul14(h11 - h10, fz);
}

int flat_spot(u16 *x, u16 *z, s16 clear)
{
    s16 tries = 400;
    while (tries--) {
        s16 gx = rndn(MAPN), gz = rndn(MAPN);
        cell_t *c = &cells[MIDX(gx, gz)];
        if (c->kind == CK_FLAT && !(c->flags & CF_TAKEN) && clear_of_portal(gx, gz, clear)) {
            c->flags |= CF_TAKEN;
            *x = (gx << CSHIFT) + CELL / 2;
            *z = (gz << CSHIFT) + CELL / 2;
            return 1;
        }
    }
    return 0;
}
