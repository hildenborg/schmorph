/* The 3D view: 320 x 160 pixels, drawn with xope.
 *
 * The camera only turns about the vertical axis; looking up and down moves
 * the horizon. The terrain's cells are drawn from far to near: row by row
 * along the grid axis the camera looks along most, and in a row from both
 * ends towards the camera. Seen from the camera a cell can only hide cells
 * that come before it in this order, so nothing has to be sorted; an
 * object is drawn right after the cell it is in.
 *
 * Projection: x * FOCAL / z is a table lookup (65536 * FOCAL / z) and a
 * multiply, of which the high word is the result.
 */
#include "common.h"
#include "xope.h"

#define ZFAR   (7 * CELL)               /* cells that begin beyond: not drawn */
#define ZTAB   (16 * CELL)
#define BMAX   10                       /* cells to each side */
#define KMAX   9                        /* rows of cells */
#define MIDX_X (VIEW_W / 2)

typedef struct { s16 x, y, z, sx, sy; } vtx_t;          /* view.s knows this */
typedef struct { s16 x, z, dx, dz, camy, horizon; } line_t;     /* and this */

camera_t cam;
s16 view_rcp[ZTAB / 4];                 /* 65536 * FOCAL / z, by z / 4 */
#define rcp view_rcp
static s16 cam_s, cam_c;                /* sine and cosine of cam.yaw */

static vtx_t lines[2][2 * BMAX + 2];
static u8 bucket[KMAX + 1][2 * BMAX + 1];       /* object + 1 */
static u8 chain[NOBJ];

static xc_params_t xpar = { &screen, { 0, 0, -1000 }, { VIEW_W - 1, VIEW_H, 1000 } };
/* (xope leaves out the row a polygon ends in: with VIEW_H as the limit the
 * view's last row is drawn, and nothing below it) */

void render_init(void)
{
    s16 i;
    xc_init(&xpar);
    for (i = 0; i < ZTAB / 4; i++) {
        /* 65536 * FOCAL / z, z = 4 i + 2 */
        u16 z = 4 * i + 2;
        if (z < ZNEAR)
            z = ZNEAR;
        rcp[i] = (s16)udiv32_16((u32)FOCAL << 16, z);
    }
}

/* ------------------------------------------------------------------------
 * Polygons in screen coordinates
 */
static s16 block[2 + 2 * 12];
/* 4 planes, both sides, clipped to the view. The terrain's polygons share
 * edges, so they are all drawn from xope's tables (bit 4): a small one
 * filled row by row and a large one would leave cracks between them. (With
 * xope's exact edges, the default here, the bit makes no difference.) */
#define PLAIN   0x0b
#define FITTING 0x1b

/* the n vertices in block[2..]: visible at all? then draw */
static void poly_out(s16 n, s16 colour, s16 how)
{
    s16 *p = block + 2, k = n, out = 15;
    do {
        s16 x = *p++, y = *p++, o = 0;
        if (x < 0)
            o = 1;
        else if (x >= VIEW_W)
            o = 2;
        if (y < 0)
            o |= 4;
        else if (y >= VIEW_H)
            o |= 8;
        out &= o;
    } while (--k);
    if (out)
        return;
    block[0] = (s16)(((n - 1) << 8) | how);
    block[1] = (s16)(colour << 8);
    xc_draw(block);
}

void poly2d(const s16 *xy, s16 n, s16 colour)
{
    s16 i;
    for (i = 0; i < 2 * n; i++)
        block[2 + i] = xy[i];
    poly_out(n, colour, PLAIN);
}

void poly_panel(const s16 *xy, s16 n, s16 colour)
{
    s16 i;
    for (i = 0; i < 2 * n; i++)
        block[2 + i] = xy[i];
    block[0] = (s16)(((n - 1) << 8) | 0x2b);
    block[1] = (s16)(colour << 8);
    xc_draw(block);
}

void plot2(s16 x, s16 y, s16 colour)
{
    u16 *p, m;
    if (x < 0 || x >= VIEW_W - 1 || y < 0 || y >= VIEW_H)
        return;
    p = screen + (s16)umul16(y, 80) + ((x >> 4) << 2);
    m = 0xc000 >> (x & 15);
    if (colour & 1) *p++ |= m; else *p++ &= ~m;
    if (colour & 2) *p++ |= m; else *p++ &= ~m;
    if (colour & 4) *p++ |= m; else *p++ &= ~m;
    if (colour & 8) *p++ |= m; else *p++ &= ~m;
}

/* ------------------------------------------------------------------------
 * Polygons in view coordinates: x to the right, y down, z forward
 */
static void project(vtx_t *v)
{
    s16 r = rcp[(u16)v->z >> 2];
    v->sx = MIDX_X + mulhi16(v->x, r);
    v->sy = cam.horizon + mulhi16(v->y, r);
}

/* a point in the world, as seen from the camera */
static void to_view(u16 x, s16 y, u16 z, vtx_t *v)
{
    s16 rx = x - cam.x, rz = z - cam.z;
    v->x = mul14(rx, cam_c) - mul14(rz, cam_s);
    v->z = mul14(rx, cam_s) + mul14(rz, cam_c);
    v->y = cam.y - y;
}

/* a polygon with vertices before and behind the near plane */
static void draw_near(const vtx_t *const *v, s16 n, s16 colour)
{
    const vtx_t *a = v[n - 1], *b;
    s16 i, m = 0, *o = block + 2;
    for (i = 0; i < n; i++, a = b) {
        b = v[i];
        if ((a->z < ZNEAR) != (b->z < ZNEAR)) {
            const vtx_t *p = a->z < ZNEAR ? a : b, *q = a->z < ZNEAR ? b : a;
            s16 t = (s16)udiv32_16((u32)(u16)(ZNEAR - p->z) << 14, q->z - p->z);
            *o++ = MIDX_X + mulhi16(p->x + mul14(q->x - p->x, t), rcp[ZNEAR / 4]);
            *o++ = cam.horizon + mulhi16(p->y + mul14(q->y - p->y, t), rcp[ZNEAR / 4]);
            m++;
        }
        if (b->z >= ZNEAR) {
            *o++ = b->sx;
            *o++ = b->sy;
            m++;
        }
    }
    if (m >= 3)
        poly_out(m, colour, FITTING);
}

/* clockwise on the screen: seen from outside */
static void draw_tri(const vtx_t *a, const vtx_t *b, const vtx_t *c, s16 colour)
{
    s16 *o;
    if (a->z < ZNEAR || b->z < ZNEAR || c->z < ZNEAR) {
        const vtx_t *v[3];
        if (a->z < ZNEAR && b->z < ZNEAR && c->z < ZNEAR)
            return;
        v[0] = a, v[1] = b, v[2] = c;
        draw_near(v, 3, colour);
        return;
    }
    if (smul16(b->sx - a->sx, c->sy - b->sy) <= smul16(c->sx - b->sx, b->sy - a->sy))
        return;
    o = block + 2;
    *o++ = a->sx; *o++ = a->sy;
    *o++ = b->sx; *o++ = b->sy;
    *o++ = c->sx; *o++ = c->sy;
    poly_out(3, colour, FITTING);
}

static void draw_quad(const vtx_t *a, const vtx_t *b, const vtx_t *c, const vtx_t *d,
                      s16 colour)
{
    s16 *o;
    if (a->z < ZNEAR || b->z < ZNEAR || c->z < ZNEAR || d->z < ZNEAR) {
        const vtx_t *v[4];
        if (a->z < ZNEAR && b->z < ZNEAR && c->z < ZNEAR && d->z < ZNEAR)
            return;
        v[0] = a, v[1] = b, v[2] = c, v[3] = d;
        draw_near(v, 4, colour);
        return;
    }
    if (smul16(c->sx - a->sx, d->sy - b->sy) <= smul16(d->sx - b->sx, c->sy - a->sy))
        return;
    o = block + 2;
    *o++ = a->sx; *o++ = a->sy;
    *o++ = b->sx; *o++ = b->sy;
    *o++ = c->sx; *o++ = c->sy;
    *o++ = d->sx; *o++ = d->sy;
    poly_out(4, colour, FITTING);
}

/* ------------------------------------------------------------------------
 * Models
 */
static vtx_t mv[MAXVERTS];

/* the faces of the model whose vertices are in mv[] */
static void draw_faces(const model_t *m, u8 ca, u8 cb)
{
    static s16 key[MAXFACES];
    static const u8 *order[MAXFACES];
    s16 i, j, n = 0;

    for (i = 0; i < m->nf; i++) {
        const u8 *f = m->f[i];
        const vtx_t *a = &mv[f[2]], *b = &mv[f[3]], *c = &mv[f[4]];
        if (!(f[0] & F_BOTH) &&
            smul16(b->sx - a->sx, c->sy - b->sy) <= smul16(c->sx - b->sx, b->sy - a->sy))
            continue;
        if (m->flags & MF_SORT) {       /* far ones first */
            s16 k = a->z + c->z;
            k += f[0] == 3 || f[0] == (3 | F_BOTH) ? (b->z + b->z) : (b->z + mv[f[5]].z);
            for (j = n; j > 0 && key[j - 1] < k; j--) {
                key[j] = key[j - 1];
                order[j] = order[j - 1];
            }
            key[j] = k;
            order[j] = f;
        } else
            order[n] = f;
        n++;
    }
    for (i = 0; i < n; i++) {
        const u8 *f = order[i];
        s16 k = f[0] & 15, col = f[1], *o = block + 2;
        if (col & 0x80)
            col = col == COL_A ? ca : cb;
        f += 2;
        for (j = 0; j < k; j++) {
            const vtx_t *v = &mv[*f++];
            *o++ = v->sx;
            *o++ = v->sy;
        }
        poly_out(k, col, PLAIN);
    }
}

/* a model at a place in the view, turned by yaw about its vertical axis */
void draw_model_at(const model_t *m, s16 vx, s16 vy, s16 vz, u16 yaw, u8 ca, u8 cb)
{
    s16 s = sn(yaw), c = cs(yaw), i, r;
    const s16 *p = m->v[0];

    if (vz < ZNEAR + m->radius || vz > ZSEEN)
        return;
    r = vz - m->radius;                 /* well outside the view? */
    if (iabs(vx) - m->radius - (m->radius >> 1) > r - (r >> 3))
        return;
    for (i = 0; i < m->nv; i++) {
        s16 x = *p++, y = *p++, z = *p++;
        mv[i].x = vx + mul14(x, c) + mul14(z, s);
        mv[i].z = vz + mul14(z, c) - mul14(x, s);
        mv[i].y = vy - y;
        project(&mv[i]);
    }
    if (vz > 8000)                      /* keeps the sort keys in 16 bits */
        for (i = 0; i < m->nv; i++)
            mv[i].z -= 8000;
    draw_faces(m, ca, cb);
}

static void draw_shard(const obj_t *o, const vtx_t *v)
{
    s16 r = mulhi16(o->hp, rcp[(u16)v->z >> 2]), i, *p = block + 2;
    u16 a = o->yaw;
    if (r < 1)
        r = 1;
    for (i = 0; i < 3; i++) {
        *p++ = v->sx + mul14(r, sn(a));
        *p++ = v->sy - mul14(r, cs(a));
        a += 0x5555 + (o->yaw >> 3);
    }
    poly_out(3, o->ca, PLAIN);
}

static void draw_flash(const obj_t *o, const vtx_t *v)
{
    s16 r = mulhi16(500 - 60 * o->timer, rcp[(u16)v->z >> 2]), i, *p = block + 2;
    u16 a = o->yaw;
    if (r < 2)
        r = 2;
    for (i = 0; i < 8; i++) {
        *p++ = v->sx + mul14(r, sn(a));
        *p++ = v->sy - mul14(r, cs(a));
        a += 0x2000;
    }
    poly_out(8, o->timer & 1 ? C_WHITE : C_YELLOW, PLAIN);
}

static void draw_bolt(const vtx_t *v, s16 size, s16 colour)
{
    s16 r = mulhi16(size, rcp[(u16)v->z >> 2]), *p = block + 2;
    if (r < 2) {
        plot2(v->sx, v->sy, colour);
        plot2(v->sx, v->sy + 1, colour);
        return;
    }
    *p++ = v->sx;     *p++ = v->sy - r;
    *p++ = v->sx + r; *p++ = v->sy;
    *p++ = v->sx;     *p++ = v->sy + r;
    *p++ = v->sx - r; *p++ = v->sy;
    poly_out(4, colour, PLAIN);
}

/* ------------------------------------------------------------------------
 * Structures: boxes along the grid, so where the camera is tells which of
 * their sides are seen. They are clipped at the near plane, as the ship
 * flies right through them.
 */
static void face(const vtx_t *a, const vtx_t *b, const vtx_t *c, const vtx_t *d, s16 colour)
{
    const vtx_t *v[4];
    s16 i, *o = block + 2;
    v[0] = a, v[1] = b, v[2] = c, v[3] = d;
    if (a->z < ZNEAR || b->z < ZNEAR || c->z < ZNEAR || d->z < ZNEAR) {
        draw_near(v, 4, colour);
        return;
    }
    for (i = 0; i < 4; i++) {
        *o++ = v[i]->sx;
        *o++ = v[i]->sy;
    }
    poly_out(4, colour, PLAIN);
}

/* a corner: rx, rz from the camera along the world's axes */
static void box_corner(vtx_t *v, s16 rx, s16 y, s16 rz)
{
    v->x = mul14(rx, cam_c) - mul14(rz, cam_s);
    v->z = mul14(rx, cam_s) + mul14(rz, cam_c);
    v->y = cam.y - y;
    if (v->z >= ZNEAR)
        project(v);
}

static void draw_pillar(s16 rx, s16 rz, s16 w, s16 y0, s16 y1, s16 cx, s16 cz)
{
    vtx_t v[6];
    s16 x = rx > 0 ? rx - w : rx + w, z = rz > 0 ? rz - w : rz + w;     /* the near sides */
    s16 sx = iabs(rx) > w, sz = iabs(rz) > w;
    if (sx || sz) {
        box_corner(&v[0], x, y0, z);
        box_corner(&v[1], x, y1, z);
    }
    if (sx) {                           /* the side that looks along x */
        box_corner(&v[2], x, y0, rz + rz - z);
        box_corner(&v[3], x, y1, rz + rz - z);
        face(&v[0], &v[1], &v[3], &v[2], cx);
    }
    if (sz) {
        box_corner(&v[4], rx + rx - x, y0, z);
        box_corner(&v[5], rx + rx - x, y1, z);
        face(&v[0], &v[1], &v[5], &v[4], cz);
    }
}

static void draw_deck(const part_t *t, s16 rx, s16 rz)
{
    vtx_t v[8];                         /* bit 0: the bottom, 1: the end, 2: the side */
    s16 i, ra = t->axis ? rz : rx, rb = t->axis ? rx : rz;
    for (i = 0; i < 8; i++) {
        s16 a = ra + (i & 2 ? (i & 1 ? t->a1b : t->a1t) : (i & 1 ? t->a0b : t->a0t));
        s16 b = rb + (i & 4 ? DECK_W : -DECK_W);
        s16 y = i & 1 ? (i & 2 ? t->b1 : t->b0) : t->top;
        if (t->axis)
            box_corner(&v[i], b, y, a);
        else
            box_corner(&v[i], a, y, b);
    }
    if (cam.y < t->b0 || cam.y < t->b1)
        face(&v[1], &v[3], &v[7], &v[5], C_HULL2);
    if (t->kind & PK_END0 && ra + t->a0t > 0)
        face(&v[0], &v[1], &v[5], &v[4], C_HULL2);
    if (t->kind & PK_END1 && ra + t->a1t < 0)
        face(&v[2], &v[3], &v[7], &v[6], C_HULL2);
    if (rb > DECK_W)
        face(&v[0], &v[2], &v[3], &v[1], C_HULL1);
    else if (rb < -DECK_W)
        face(&v[4], &v[6], &v[7], &v[5], C_HULL1);
    if (cam.y > t->top)
        face(&v[0], &v[2], &v[6], &v[4], C_HULL0);
}

static void draw_part(const obj_t *o)
{
    const part_t *t = &parts[o->link];
    s16 rx = o->x - cam.x, rz = o->z - cam.z;
    s16 z = mul14(rx, cam_s) + mul14(rz, cam_c);
    if (z > (t->kind & PK_DECK ? ZFAR + CELL : ZSEEN))
        return;
    if (!(t->kind & PK_DECK)) {         /* a tower. Its nest is an object. */
        draw_pillar(rx, rz, PILLAR_W, 0, t->top, C_HULL1, C_HULL2);
        if (cam.y > t->top) {
            vtx_t v[4];
            box_corner(&v[0], rx - PILLAR_W, t->top, rz - PILLAR_W);
            box_corner(&v[1], rx + PILLAR_W, t->top, rz - PILLAR_W);
            box_corner(&v[2], rx + PILLAR_W, t->top, rz + PILLAR_W);
            box_corner(&v[3], rx - PILLAR_W, t->top, rz + PILLAR_W);
            face(&v[0], &v[1], &v[2], &v[3], C_HULL0);
        }
        return;
    }
    if (cam.y <= t->b0)                 /* the pillar hides the deck's underside */
        draw_deck(t, rx, rz);
    if (t->kind & PK_PILLAR)
        draw_pillar(rx, rz, PILLAR_W, 0, t->b0, C_HULL0, C_HULL1);
    if (cam.y > t->b0)
        draw_deck(t, rx, rz);
}

/* ------------------------------------------------------------------------
 * The mountains beyond the last cells drawn: their outline in one colour,
 * from their crests. They rise from the horizon as they get closer.
 */
#define FAR0 (15 * CELL)
#define FAR1 (11 * CELL)
static void draw_far(void)
{
    static vtx_t v[2][2];               /* foot, top */
    s16 i, was = 0, k = 0;
    const crest_t *c = crest;
    for (i = 0; i < ncrest; i++, c++) {
        s16 rx = c->x - cam.x, rz = c->z - cam.z, y, z, ok = 0;
        vtx_t *a = v[k];
        if (iabs(rx) < FAR0 && iabs(rz) < FAR0) {
            z = mul14(rx, cam_s) + mul14(rz, cam_c);
            if (z >= ZNEAR && z < FAR0) {
                ok = 1;
                y = c->y;
                if (z > FAR1)
                    y = mul14(y, (FAR0 - z) << 2);
                a[0].x = a[1].x = mul14(rx, cam_c) - mul14(rz, cam_s);
                a[0].z = a[1].z = z;
                a[0].y = cam.y;
                a[1].y = cam.y - y;
                project(&a[0]);
                project(&a[1]);
                if (was && c->joined && (z > ZFAR - CELL || v[k ^ 1][0].z > ZFAR - CELL)) {
                    const vtx_t *b = v[k ^ 1];
                    s16 *o = block + 2;
                    *o++ = b[0].sx; *o++ = b[0].sy;
                    *o++ = b[1].sx; *o++ = b[1].sy;
                    *o++ = a[1].sx; *o++ = a[1].sy;
                    *o++ = a[0].sx; *o++ = a[0].sy;
                    poly_out(4, C_ROCK1, PLAIN);
                }
            }
        }
        was = ok;
        k ^= 1;
    }
}

static void draw_object(const obj_t *o)
{
    static const u8 model_of[] = { 0, M_POD, M_TURRET, M_CRAWLER, M_FIGHTER, M_SNATCHER,
                                   M_NEST, M_VAULT, M_POWER, M_PORTAL };
    vtx_t v;
    if (o->type == O_PART) {
        draw_part(o);
        return;
    }
    to_view(o->x, o->y, o->z, &v);
    if (v.z < ZNEAR || v.z > ZSEEN)
        return;
    if (o->type <= O_PORTAL) {
        draw_model_at(&models[model_of[o->type]], v.x, v.y, v.z, o->yaw - cam.yaw,
                      o->ca, o->cb);
        return;
    }
    if (iabs(v.x) > v.z)
        return;
    project(&v);
    switch (o->type) {
    case O_SHOT:
        draw_bolt(&v, 34, C_WHITE);
        break;
    case O_ESHOT:
        draw_bolt(&v, 60, o->timer & 1 ? C_RED : C_YELLOW);
        break;
    case O_SHARD:
        draw_shard(o, &v);
        break;
    case O_FLASH:
        draw_flash(o, &v);
        break;
    }
}

/* The enemies and towers beyond the last cells. They are drawn before the
 * terrain, so that covers them where it has to; for the mountains that are
 * only an outline, look along the line from there to the camera. */
static void draw_distant(void)
{
    s16 i;
    for (i = nsolid - 1; i > 0; i--) {  /* a tower before its nest */
        const obj_t *o = &objs[i];
        s16 rx, rz, z, y, n;
        if (o->type == O_PART) {
            if (parts[o->link].kind & PK_DECK)
                continue;
            y = parts[o->link].top;
        } else if (o->type >= O_TURRET && o->type <= O_NEST)
            y = o->y + 100;
        else
            continue;
        rx = o->x - cam.x;
        rz = o->z - cam.z;
        if (iabs(rx) >= ZSEEN || iabs(rz) >= ZSEEN)
            continue;
        z = mul14(rx, cam_s) + mul14(rz, cam_c);
        if (z <= ZFAR - CELL || z > ZSEEN ||
            iabs(mul14(rx, cam_c) - mul14(rz, cam_s)) > z - (z >> 4))
            continue;
        {                               /* in 16 steps */
            s16 sx = rx >> 4, sz = rz >> 4, sy = (y - cam.y) >> 4, dz = z >> 4;
            u16 x = o->x, zz = o->z;
            for (n = 0; n < 9; n++) {
                x -= sx;
                zz -= sz;
                y -= sy;
                z -= dz;
                if (z < ZFAR - CELL ||
                    hmap[MIDX((u16)(x + CELL / 2) >> CSHIFT, (u16)(zz + CELL / 2) >> CSHIFT)] > y)
                    break;
            }
            if (n < 9 && z >= ZFAR - CELL)
                continue;
        }
        draw_object(o);
    }
}

/* ------------------------------------------------------------------------
 * The view
 */
void view_begin(void)
{
    s16 h;
    static const s8 stripes[] = { -30, 1, -26, 2, -21, 3, -15, 4 };
    s16 i, y = 0;

    cam_s = sn(cam.yaw);
    cam_c = cs(cam.yaw);
    h = cam.horizon;
    if (h < 0)
        h = 0;
    if (h > VIEW_H)
        h = VIEW_H;
    /* the sky's two colours, with some stripes between them */
    for (i = 0; i < 8; i += 2) {
        s16 a = h + stripes[i], b = a + stripes[i + 1];
        if (a > y) {
            hw_fill_rows(y, a, C_SKY);
            hw_fill_rows(a, b, C_SKY2);
            y = b;
        }
    }
    if (h - 9 > y) {
        hw_fill_rows(y, h - 9, C_SKY);
        y = h - 9;
    }
    if (h > y)
        hw_fill_rows(y, h, C_SKY2);
    if (h < VIEW_H)
        hw_fill_rows(h, VIEW_H, C_GROUND);

    /* a moon, to steer by */
    {
        s16 a = (s16)(0x1800 - cam.yaw);
        if (iabs(a) < 0x2000) {
            static const s8 oct[16] = { -5, -13, 5, -13, 13, -5, 13, 5, 5, 13, -5, 13,
                                        -13, 5, -13, -5 };
            s16 mx = MIDX_X + (a >> 6) + (a >> 9), *p = block + 2;
            for (i = 0; i < 16; i += 2) {
                *p++ = mx + oct[i];
                *p++ = h - 46 + oct[i + 1];
            }
            poly_out(8, C_WHITE, PLAIN);
        }
    }
}

/* the rows of cells: which cells to draw, and the objects in them */
static s16 rlo[KMAX + 2], rhi[KMAX + 2];

#ifdef __m68k__
void view_line(vtx_t *v, const s16 *h, s16 i, s16 step, s16 mask, s16 n, const line_t *l);
#else                                   /* (view.s) */
static void view_line(vtx_t *v, const s16 *h, s16 i, s16 step, s16 mask, s16 n,
                      const line_t *l)
{
    s16 x = l->x, z = l->z;
    for (; n >= 0; n--, v++) {
        v->x = x;
        v->z = z;
        v->y = l->camy - h[i];
        if (z >= ZNEAR)
            project(v);
        x += l->dx;
        z += l->dz;
        i = (i + step) & mask;
    }
}
#endif

/* A corner of level ground: a dot. What is behind it is always the ground
 * (colour 1), so a bit in one plane makes it C_ROCK0 (3). */
static inline void dot(const vtx_t *v)
{
    s16 x = v->sx, y = v->sy;
    u16 *p, m;
    if ((u16)x >= VIEW_W - 1 || (u16)y >= VIEW_H - 1)
        return;
    p = (u16 *)((u8 *)screen + (u16)umul16(y, 160));
    m = 0xc000 >> (x & 15);
    p += (x >> 4) << 2;
    p[1] |= m;
    if (v->z < 2600)
        p[81] |= m;
}

/* n + 1 cells of a row, from the one with the near corners v on */
static inline __attribute__((always_inline))
void row_cells(s16 zmajor, s16 neg, const vtx_t *v, const vtx_t *w, const u8 *bk,
               s16 fix, s16 lat, s16 step, s16 n)
{
#define CELL_AT(l) (&cells[zmajor ? fix | ((l) & MAPMASK) : fix | ((l) & MAPMASK) << 6])
    for (; n >= 0; n--, v += step, w += step, bk += step, lat += step) {
        const cell_t *c;
        u8 q;
        if (v->z > ZFAR)
            continue;
        c = CELL_AT(lat);
        if (c->kind == CK_FLAT) {
            if (v->z >= ZNEAR)
                dot(v);
        } else {
            const vtx_t *p00, *p10, *p01, *p11;
            if (zmajor) {
                p00 = neg ? w : v;
                p01 = neg ? v : w;
                p10 = p00 + 1;
                p11 = p01 + 1;
            } else {
                p00 = neg ? w : v;
                p10 = neg ? v : w;
                p01 = p00 + 1;
                p11 = p10 + 1;
            }
            /* (cells that make one plane are not joined to one polygon:
             * that gains 2% and leaves cracks where the rows' polygons
             * end at different corners) */
            if (c->kind == CK_QUAD)
                draw_quad(p00, p01, p11, p10, c->ca);
            else if (c->kind == CK_DIAG0) {
                draw_tri(p00, p01, p11, c->ca);
                draw_tri(p00, p11, p10, c->cb);
            } else {
                draw_tri(p00, p01, p10, c->ca);
                draw_tri(p01, p11, p10, c->cb);
            }
        }
        for (q = *bk; q; q = chain[q - 1])
            draw_object(&objs[q - 1]);
    }
#undef CELL_AT
}

/* a loop for each axis and direction */
static void draw_row(s16 zmajor, s16 neg, const vtx_t *v, const vtx_t *w, const u8 *bk,
                     s16 fix, s16 lat, s16 step, s16 n)
{
    if (zmajor) {
        if (step > 0)
            row_cells(1, neg, v, w, bk, fix, lat, 1, n);
        else
            row_cells(1, neg, v, w, bk, fix, lat, -1, n);
    } else {
        if (step > 0)
            row_cells(0, neg, v, w, bk, fix, lat, 1, n);
        else
            row_cells(0, neg, v, w, bk, fix, lat, -1, n);
    }
}

void draw_terrain(void)
{
    s16 ccx = cam.x >> CSHIFT, ccz = cam.z >> CSHIFT;
    s16 fx = cam.x & (CELL - 1), fz = cam.z & (CELL - 1);
    s16 zmajor = iabs(cam_c) >= iabs(cam_s);
    s16 neg = zmajor ? cam_c < 0 : cam_s < 0;
    s16 fd = zmajor ? fz : fx, fl = zmajor ? fx : fz;   /* depth, lateral */
    s16 t1, t2, k, b, i;
    u16 ox, oz;
    line_t l;                           /* a cell's step along a row */
    vtx_t *nearl = lines[0], *farl = lines[1];

    draw_far();
    draw_distant();
    if (neg)
        fd = CELL - fd;

    /* The edges of the view as lateral / depth, 8.8 */
    {
        s16 wx, wz, l, m;
#define VX 5300                         /* (160 + 5) * 32 */
#define VZ 6144                         /* FOCAL * 32 */
        wx = mul14(-VX, cam_c) + mul14(VZ, cam_s);
        wz = mul14(VX, cam_s) + mul14(VZ, cam_c);
        l = zmajor ? wx : wz;
        m = iabs(zmajor ? wz : wx);
        t1 = sdiv((s32)((u32)(s32)l << 8), m < 64 ? 64 : m);
        wx = mul14(VX, cam_c) + mul14(VZ, cam_s);
        wz = mul14(-VX, cam_s) + mul14(VZ, cam_c);
        l = zmajor ? wx : wz;
        m = iabs(zmajor ? wz : wx);
        t2 = sdiv((s32)((u32)(s32)l << 8), m < 64 ? 64 : m);
        if (t1 > t2) {
            s16 t = t1;
            t1 = t2;
            t2 = t;
        }
    }
    for (k = 0; k < KMAX; k++) {
        s16 d1 = (k + 1) * CELL - fd, d0 = d1 - CELL;
        s32 lo, hi;
        if (d0 < 0)
            d0 = 0;
        lo = (smul16(t1 < 0 ? d1 : d0, t1) >> 8) + fl;
        hi = (smul16(t2 > 0 ? d1 : d0, t2) >> 8) + fl;
        lo >>= CSHIFT;
        hi >>= CSHIFT;
        rlo[k] = lo < -BMAX ? -BMAX : lo > BMAX - 1 ? BMAX - 1 : (s16)lo;
        rhi[k] = hi < -BMAX ? -BMAX : hi > BMAX - 1 ? BMAX - 1 : (s16)hi;
    }

    /* put the objects in their cells */
    {
        u32 *p = (u32 *)(void *)bucket;
        for (i = 0; i < (s16)(sizeof(bucket) / 4); i++)
            *p++ = 0;
    }
    ox = cam.x & 0xfc00;
    oz = cam.z & 0xfc00;
    for (i = 0; i < NOBJ; i++) {
        const obj_t *o = &objs[i];
        s16 gx, gz;
        u8 *q;
        if (o->type == O_NONE)
            continue;
        /* cells away, the short way round */
        gx = (s16)((o->x & 0xfc00) - ox) >> CSHIFT;
        gz = (s16)((o->z & 0xfc00) - oz) >> CSHIFT;
        k = zmajor ? gz : gx;
        b = zmajor ? gx : gz;
        if (neg)
            k = -k;
        if ((u16)k >= KMAX || b < rlo[k] || b > rhi[k])
            continue;
        q = &bucket[k][b + BMAX];
        chain[i] = *q;
        *q = i + 1;
    }

    if (zmajor) {
        l.dx = cam_c >> 4;
        l.dz = cam_s >> 4;
    } else {
        l.dx = -(cam_s >> 4);
        l.dz = cam_c >> 4;
    }
    l.camy = cam.y;
    l.horizon = cam.horizon;

    for (k = KMAX; k >= 0; k--) {
        s16 lo, hi, mi, fix;
        {
            vtx_t *t = farl;
            farl = nearl;
            nearl = t;
        }
        /* the corners on the near side of row k: for the rows k and k - 1 */
        lo = k < KMAX ? rlo[k] : BMAX;
        hi = k < KMAX ? rhi[k] : -BMAX;
        if (k > 0) {
            if (rlo[k - 1] < lo)
                lo = rlo[k - 1];
            if (rhi[k - 1] > hi)
                hi = rhi[k - 1];
        }
        {
            s16 rd = k * CELL - fd, rl = lo * CELL - fl, x, z, gx, gz;
            vtx_t *v = &nearl[lo + BMAX];
            u16 mx, mz;
            if (neg)
                rd = -rd;
            if (zmajor) {
                x = mul14(rl, cam_c) - mul14(rd, cam_s);
                z = mul14(rl, cam_s) + mul14(rd, cam_c);
                gx = ccx + lo;
                gz = neg ? ccz + 1 - k : ccz + k;
            } else {
                x = mul14(rd, cam_c) - mul14(rl, cam_s);
                z = mul14(rd, cam_s) + mul14(rl, cam_c);
                gz = ccz + lo;
                gx = neg ? ccx + 1 - k : ccx + k;
            }
            mx = gx & MAPMASK;
            mz = (gz & MAPMASK) << 6;
            l.x = x;
            l.z = z;
            if (zmajor)
                view_line(v, &hmap[mz], mx, 1, MAPMASK, hi + 1 - lo, &l);
            else
                view_line(v, &hmap[mx], mz, 64, MAPMASK << 6, hi + 1 - lo, &l);
        }
        if (k == KMAX)
            continue;

        /* row k: from the left end to the camera, then from the right end */
        lo = rlo[k];
        hi = rhi[k];
        mi = hi < 0 ? hi : 0;           /* the last one from the left */
        fix = zmajor ? ((neg ? ccz - k : ccz + k) & MAPMASK) << 6
                     : (neg ? ccx - k : ccx + k) & MAPMASK;
        if (lo <= mi)
            draw_row(zmajor, neg, nearl + BMAX + lo, farl + BMAX + lo, &bucket[k][BMAX + lo],
                     fix, zmajor ? ccx + lo : ccz + lo, 1, mi - lo);
        else
            mi = lo - 1;
        if (hi > mi)
            draw_row(zmajor, neg, nearl + BMAX + hi, farl + BMAX + hi, &bucket[k][BMAX + hi],
                     fix, zmajor ? ccx + hi : ccz + hi, -1, hi - mi - 1);
    }
}

/* ------------------------------------------------------------------------
 * The player's ship: turned about all three axes, and its shape in between
 */
void draw_ship(u16 x, s16 y, u16 z, u16 yaw, u16 pitch, u16 roll, s16 morph, s16 glow)
{
    s16 sr = sn(roll), cr = cs(roll), sp = sn(pitch), cp = cs(pitch);
    s16 sy, cy, i, t;
    static s16 shape[SHIPV][3], shaped = -1;
    const s16 *a;
    vtx_t o;

    to_view(x, y, z, &o);
    if (o.z < ZNEAR + 260 || o.z > 7000)
        return;
    yaw -= cam.yaw;
    sy = sn(yaw);
    cy = cs(yaw);
    /* morph: 0..512, 256 is the shape in the middle */
    morph &= ~3;
    if (morph != shaped) {
        const s16 *b;
        s16 *d = shape[0];
        shaped = morph;
        i = morph >= 256;
        a = ship_shapes[i][0];
        b = ship_shapes[i + 1][0];
        t = (morph - (i << 8)) << 6;
        for (i = 0; i < 3 * SHIPV; i++, a++)
            *d++ = *a + mul14(*b++ - *a, t);
    }
    a = shape[0];
    for (i = 0; i < SHIPV; i++) {
        s16 px = *a++, py = *a++, pz = *a++, h;
        h = mul14(px, cr) + mul14(py, sr);      /* roll: right wing down */
        py = mul14(py, cr) - mul14(px, sr);
        px = h;
        h = mul14(py, cp) + mul14(pz, sp);      /* pitch: nose up */
        pz = mul14(pz, cp) - mul14(py, sp);
        mv[i].y = o.y - h;
        mv[i].x = o.x + mul14(px, cy) + mul14(pz, sy);
        mv[i].z = o.z + mul14(pz, cy) - mul14(px, sy);
        project(&mv[i]);
    }
    draw_faces(&ship_model, glow ? C_YELLOW : C_RED, C_RED);
}

void draw_shadow(u16 x, u16 z)
{
    vtx_t v;
    s16 rx, ry, *p = block + 2;
    to_view(x, height(x, z) + 4, z, &v);
    if (v.z < ZNEAR || v.z > ZFAR)
        return;
    project(&v);
    rx = mulhi16(110, rcp[(u16)v.z >> 2]);
    /* how flat it looks: the height above it over the distance */
    ry = sdiv(smul16(rx, v.y > 0 ? v.y : 0), v.z);
    if (ry < 1)
        ry = 1;
    *p++ = v.sx - rx; *p++ = v.sy;
    *p++ = v.sx;      *p++ = v.sy - ry;
    *p++ = v.sx + rx; *p++ = v.sy;
    *p++ = v.sx;      *p++ = v.sy + ry;
    poly_out(4, C_BLACK, PLAIN);
}

void draw_sight(u16 x, s16 y, u16 z)
{
    vtx_t v;
    to_view(x, y, z, &v);
    if (v.z < ZNEAR || v.z > 12 * CELL)
        return;
    project(&v);
    plot2(v.sx - 7, v.sy, C_WHITE);
    plot2(v.sx - 5, v.sy, C_WHITE);
    plot2(v.sx + 4, v.sy, C_WHITE);
    plot2(v.sx + 6, v.sy, C_WHITE);
    plot2(v.sx, v.sy - 4, C_WHITE);
    plot2(v.sx, v.sy + 4, C_WHITE);
}

/* ------------------------------------------------------------------------
 * The way to the portal: an arrow at the top of the view, up is ahead, with
 * the distance in cells. Once the place is in the view the arrow is above
 * it and points down, whatever is in between.
 */
static void arrow(s16 x, s16 y, u16 a, s16 k, s16 colour)
{
    static const s8 shape[14] = { 0, -13, 11, 0, -11, 0, 4, 0, 4, 11, -4, 11, -4, 0 };
    static const s8 edge[14] = { 0, -17, 15, 2, -15, 2, 6, 0, 6, 13, -6, 13, -6, 0 };
    const s8 *p = k ? edge : shape;
    s16 s = sn(a), c = cs(a), i, *o = block + 2;
    for (i = 0; i < 7; i++) {
        s16 px = *p++, py = *p++;
        /* (* 16: or they round to one side) */
        *o++ = x + ((mul14(px * 16, c) - mul14(py * 16, s) + 8) >> 4);
        *o++ = y + ((mul14(px * 16, s) + mul14(py * 16, c) + 8) >> 4);
        if (i == 2) {
            poly_out(3, colour, PLAIN);
            o = block + 2;
        }
    }
    poly_out(4, colour, PLAIN);
}

void draw_pointer(u16 x, s16 y, u16 z, s16 t)
{
    s16 dx = x - cam.x, dz = z - cam.z, d = dist2(dx, dz), px = MIDX_X, py = 20;
    u16 a = angle_to(dx, dz) - cam.yaw;
    s16 inside = 0;
    if (d < 15 * CELL && d > ZNEAR) {
        vtx_t v;
        to_view(x, y, z, &v);
        if (v.z >= ZNEAR && v.z < 15 * CELL) {
            project(&v);
            if (v.sx > 8 && v.sx < VIEW_W - 8) {
                inside = 1;
                a = 0x8000;
                px = v.sx;
                py = v.sy - 20 - ((t & 8) ? 8 - (t & 7) : (t & 7));
                py = py < 20 ? 20 : py > VIEW_H - 20 ? VIEW_H - 20 : py;
            }
        }
    }
    arrow(px, py, a, 1, C_BLACK);
    arrow(px, py, a, 0, t & 4 ? C_YELLOW : C_WHITE);
    if (!inside) {
        char s[4];
        utoa5(s, dist2(dx >> 3, dz >> 3) >> (CSHIFT - 3), 2);
        text_over(19, 38, s, C_WHITE);
    }
}
