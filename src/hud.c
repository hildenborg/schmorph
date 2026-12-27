/* The panel below the view (rows 160 to 199), text, and Zyla.
 *
 * The screens are three (hw_flip), so whatever changes is drawn three
 * times: each part has a count of how many are left to do.
 */
#include "common.h"

#define TOP VIEW_H

/* 5 x 7 pixels, a byte per column, bit 0 at the top; from ' ' to 'Z' */
static const u8 font5x7[59][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5f,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7f,0x14,0x7f,0x14}, {0x24,0x2a,0x7f,0x2a,0x12}, {0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00}, {0x00,0x1c,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1c,0x00}, {0x14,0x08,0x3e,0x08,0x14}, {0x08,0x08,0x3e,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02}, {0x3e,0x51,0x49,0x45,0x3e}, {0x00,0x42,0x7f,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4b,0x31}, {0x18,0x14,0x12,0x7f,0x10},
    {0x27,0x45,0x45,0x45,0x39}, {0x3c,0x4a,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1e}, {0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00}, {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06}, {0x32,0x49,0x79,0x41,0x3e},
    {0x7e,0x11,0x11,0x11,0x7e}, {0x7f,0x49,0x49,0x49,0x36}, {0x3e,0x41,0x41,0x41,0x22},
    {0x7f,0x41,0x41,0x22,0x1c}, {0x7f,0x49,0x49,0x49,0x41}, {0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a}, {0x7f,0x08,0x08,0x08,0x7f}, {0x00,0x41,0x7f,0x41,0x00},
    {0x20,0x40,0x41,0x3f,0x01}, {0x7f,0x08,0x14,0x22,0x41}, {0x7f,0x40,0x40,0x40,0x40},
    {0x7f,0x02,0x0c,0x02,0x7f}, {0x7f,0x04,0x08,0x10,0x7f}, {0x3e,0x41,0x41,0x41,0x3e},
    {0x7f,0x09,0x09,0x09,0x06}, {0x3e,0x41,0x51,0x21,0x5e}, {0x7f,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7f,0x01,0x01}, {0x3f,0x40,0x40,0x40,0x3f},
    {0x1f,0x20,0x40,0x20,0x1f}, {0x3f,0x40,0x38,0x40,0x3f}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43},
};
static u8 glyphs[59][8];

/* ------------------------------------------------------------------------
 * Text and bytes. A column is 8 pixels; its byte in plane p is at
 * (col / 2) * 8 + 2 p + (col & 1) on the ST.
 */
static u8 *cell_at(s16 col, s16 y)
{
    return (u8 *)screen + smul16(y, 160) + ((col >> 1) << 3) + (col & 1);
}

#ifdef __m68k__
#define PB(p, off) (p)[off]
#else                                   /* the host's words are turned */
#define PB(p, off) (*(u8 *)((uintptr_t)&(p)[off] ^ 1))
#endif

/* rows y..y+n-1 of a column: bits m get the colour */
static void col_fill(s16 col, s16 y, s16 n, u8 m, s16 colour)
{
    u8 *p = cell_at(col, y);
    while (n--) {
        s16 k, c = colour;
        for (k = 0; k < 8; k += 2, c >>= 1)
            PB(p, k) = c & 1 ? PB(p, k) | m : PB(p, k) & ~m;
        p += 160;
    }
}

static void put_char(s16 col, s16 y, char ch, s16 fg, s16 bg)
{
    const u8 *g;
    u8 *p = cell_at(col, y);
    s16 r, k;
    if (ch < ' ' || ch > 'Z' || (u16)col > 39)
        return;
    g = glyphs[ch - ' '];
    for (k = 0; k < 8; k += 2, fg >>= 1, bg >>= 1) {
        u8 *q = p + k;
        u8 f = fg & 1 ? 0xff : 0, b = bg & 1 ? 0xff : 0;
        for (r = 0; r < 7; r++) {       /* the eighth is empty */
            u8 m = g[r];
            PB(q, 0) = (m & f) | (~m & b);
            q += 160;
        }
    }
}

void text(s16 col, s16 y, const char *s, s16 fg, s16 bg)
{
    while (*s)
        put_char(col++, y, *s++, fg, bg);
}

/* on top of the picture, with a black edge below and to the right */
void text_over(s16 col, s16 y, const char *s, s16 fg)
{
    s16 r;
    for (; *s; s++, col++) {
        const u8 *g;
        if (*s <= ' ' || *s > 'Z')
            continue;
        g = glyphs[*s - ' '];
        for (r = 0; r < 8; r++) {
            if (r && g[r - 1])
                col_fill(col, y + r, 1, g[r - 1] | (g[r - 1] >> 1), C_BLACK);
            if (g[r])
                col_fill(col, y + r, 1, g[r], fg);
        }
    }
}

void text_mid(s16 y, const char *s, s16 fg)
{
    s16 n = 0;
    while (s[n])
        n++;
    text_over((40 - n) >> 1, y, s, fg);
}

static void box(s16 c0, s16 c1, s16 y, s16 n, s16 colour)
{
    for (; c0 < c1; c0++)
        col_fill(c0, y, n, 0xff, colour);
}

/* ------------------------------------------------------------------------
 * Zyla, who is always right. 48 x 36 pixels.
 */
static s16 talk, blink = 100, fade;     /* ticks */
static s16 mouth, eyes = 1;             /* what is drawn */

#define HX 4
#define HY (TOP + 2)
static void head(void)
{
    static const s8 face[] = { 13, 2, 27, 2, 33, 9, 34, 19, 29, 29, 23, 35, 17, 35, 11, 29,
                               6, 19, 7, 9 };
    static const s8 shade[] = { 27, 2, 33, 9, 34, 19, 29, 29, 23, 35, 28, 20 };
    static const s8 brow[] = { 9, 12, 18, 14, 18, 16, 9, 14 };
    static const s8 brow2[] = { 31, 12, 22, 14, 22, 16, 31, 14 };
    static const s8 eye1[] = { 10, 17, 13, 15, 17, 17, 13, 19 };
    static const s8 eye2[] = { 23, 17, 27, 15, 30, 17, 27, 19 };
    static const s8 nose[] = { 20, 15, 23, 24, 17, 24 };
    s16 xy[20], i;
#define PART(a, col) do { \
        for (i = 0; i < (s16)sizeof(a); i += 2) \
            xy[i] = HX + a[i], xy[i + 1] = HY + a[i + 1]; \
        poly_panel(xy, sizeof(a) / 2, col); } while (0)
    box(0, 6, TOP + 1, 38, C_BLACK);
    PART(face, C_GREEN);
    PART(shade, C_HULL1);
    PART(nose, C_HULL1);
    PART(brow, C_HULL2);
    PART(brow2, C_HULL2);
    if (eyes) {
        PART(eye1, C_WHITE);
        PART(eye2, C_WHITE);
        col_fill((HX + 13) >> 3, HY + 16, 2, 0xc0 >> ((HX + 13) & 7), C_BLACK);
        col_fill((HX + 26) >> 3, HY + 16, 2, 0xc0 >> ((HX + 26) & 7), C_BLACK);
    }
    {
        s16 y = HY + 28;
        xy[0] = HX + 14; xy[1] = y;
        xy[2] = HX + 20; xy[3] = y - 1 - (mouth >> 1);
        xy[4] = HX + 26; xy[5] = y;
        xy[6] = HX + 20; xy[7] = y + 1 + mouth;
        poly_panel(xy, 4, mouth ? C_BLACK : C_RED);
    }
}

/* ------------------------------------------------------------------------
 */
static char msg[2][SAY_LEN + 1];
static s16 d_all, d_head, d_msg, d_shield, d_speed, d_nums;
static s16 v_shield, v_speed, v_pods, v_lives, v_bombs;
static u16 v_score;
static s16 v_open;

static void set_msg(s16 i, const char *s)
{
    s16 k = 0;
    while (k < SAY_LEN && *s)
        msg[i][k++] = *s++;
    while (k < SAY_LEN)
        msg[i][k++] = ' ';
    msg[i][k] = 0;
}

void hud_init(void)
{
    s16 c, x, y;
    for (c = 0; c < 59; c++)
        for (y = 0; y < 7; y++) {
            u8 m = 0;
            for (x = 0; x < 5; x++)
                if (font5x7[c][x] >> y & 1)
                    m |= 0x40 >> x;
            glyphs[c][y] = m;
        }
    set_msg(0, "");
    set_msg(1, "");
}

typedef struct { u16 *p; u16 m; u8 colour, two; } dot_t;       /* p: an offset */
static dot_t ridge[NCREST];

void hud_reset(void)
{
    s16 i;
    for (i = 0; i < NCREST; i++)        /* another planet's */
        ridge[i].colour = 0;
    d_all = 3;
    talk = 0;
    mouth = 0;
    eyes = 1;
    set_msg(0, "");
    set_msg(1, "");
}

void hud_say(const char *l1, const char *l2)
{
    s16 n = 0;
    set_msg(0, l1);
    set_msg(1, l2);
    d_msg = 3;
    while (l1[n])
        n++;
    talk = 25 + n;
    fade = 130;
    blink = 40;
}

void hud_tick(void)
{
    s16 m = mouth, e = eyes;
    if (talk > 0) {
        talk--;
        if (!(talk & 3))
            m = talk ? rndn(5) : 0;
    }
    if (fade > 0 && --fade == 0) {      /* that is long enough */
        set_msg(0, "");
        set_msg(1, "");
        d_msg = 3;
    }
    if (--blink < 0)
        blink = 60 + rndn(100);
    e = blink > 4;
    if (m != mouth || e != eyes) {
        mouth = m;
        eyes = e;
        d_head = 3;
    }
}

#define BAR0 14                         /* the bars: 6 words */
static void bar(s16 y, s16 v, s16 colour)      /* v: 0..96 */
{
    u16 *p = (u16 *)(void *)cell_at(BAR0, y);
    s16 c, r;
    for (c = 0; c < 6; c++, v -= 16, p += 4) {
        u16 m = v >= 16 ? 0xffff : v <= 0 ? 0 : (u16)~(0xffff >> v), w[4], *q = p;
        for (r = 0; r < 4; r++)
            w[r] = (colour >> r & 1 ? m : 0) | (C_HULL2 >> r & 1 ? (u16)~m : 0);
        for (r = 0; r < 5; r++) {
            q[0] = w[0]; q[1] = w[1]; q[2] = w[2]; q[3] = w[3];
            q += 80;
        }
    }
}

#define RC0 34                          /* the scanner: 48 x 36 pixels */
#define RX (RC0 * 8 + 24)
#define RY (TOP + 20)
static dot_t dots[NSOLID];

static void radar_dot(const dot_t *d)
{
    u16 *p = (u16 *)((u8 *)screen + (uintptr_t)d->p), m = d->m;
    u8 c = d->colour;
    if (c & 1) p[0] |= m;
    if (c & 2) p[1] |= m;
    if (c & 4) p[2] |= m;
    if (c & 8) p[3] |= m;
    if (d->two) {
        p += 80;
        if (c & 1) p[0] |= m;
        if (c & 2) p[1] |= m;
        if (c & 4) p[2] |= m;
        if (c & 8) p[3] |= m;
    }
}

/* the crests of the mountains: some of them are looked up again each time */
static s16 ridge_at;
static void radar_ridges(s16 s, s16 c)
{
    s16 i = ridge_at, n, gx = pl.x >> CSHIFT, gz = pl.z >> CSHIFT;
    dot_t *d;
    const crest_t *q;
    if (i >= ncrest)
        i = 0;
    n = i + 18;
    if (n > ncrest)
        n = ncrest;
    ridge_at = n;
    for (d = &ridge[i], q = &crest[i]; i < n; i++, d++, q++) {
        s16 dx, dz, x, y;
        d->colour = 0;
        dx = ((q->gx - gx + 32) & MAPMASK) - 32;
        dz = ((q->gz - gz + 32) & MAPMASK) - 32;
        if (dx > 28 || dx < -28 || dz > 28 || dz < -28 ||
            q->y < CEILING - 60)
            continue;
        x = (s16)((smul16(dx, c) - smul16(dz, s) + 8192) >> 14);
        y = -(s16)((smul16(dx, s) + smul16(dz, c) + 8192) >> 14);
        if (x < -23 || x > 21 || y < -17 || y > 16)
            continue;
        x += RX;
        d->p = (u16 *)(uintptr_t)(umul16(y + RY, 160) + ((x >> 4) << 3));
        d->m = 0xc000 >> (x & 15);
        d->colour = C_HULL2;
    }
    for (d = ridge, i = ncrest; i > 0; i--, d++)
        if (d->colour) {                /* C_HULL2 is 12 */
            u16 *p = (u16 *)((u8 *)screen + (uintptr_t)d->p);
            p[2] |= d->m;
            p[3] |= d->m;
        }
}

/* where an object is on the scanner, a pixel to a cell */
static void radar_place(dot_t *d, const obj_t *o, s16 s, s16 c)
{
    static const u8 colours[] = { 0, C_YELLOW, C_RED, C_RED, C_RED, C_GREEN, C_RED,
                                  C_HULL0,                                  C_SKY2, C_WHITE, C_SKY2 };
    s16 dx, dz, x, y;
    d->colour = 0;
    if (o->type == O_NONE)
        return;
    dx = (s16)(o->x - pl.x) >> 8;
    dz = (s16)(o->z - pl.z) >> 8;
    x = (s16)((smul16(dx, c) - smul16(dz, s)) >> 16);
    y = -(s16)((smul16(dx, s) + smul16(dz, c)) >> 16);
    if (x < -23 || x > 21 || y < -17 || y > 16)
        return;
    x += RX;
    d->two = o->type == O_POD || o->type == O_PORTAL;
    d->p = (u16 *)(uintptr_t)(umul16(y + RY, 160) + ((x >> 4) << 3));
    d->m = (d->two ? 0xc000 : 0x8000) >> (x & 15);
    d->colour = colours[o->type];
}

static void radar(void)
{
    static s16 half;
    s16 i, s = sn(pl.yaw), c = cs(pl.yaw);
    u16 *p = screen + (TOP + 2) * 80L + RC0 / 2 * 4;
    static const s8 me[3][2] = { { 0, -1 }, { -1, 0 }, { 1, 0 } };
    for (i = 0; i < 36; i++) {
        u32 *q = (u32 *)(void *)p;
        *q++ = 0; *q++ = 0; *q++ = 0; *q++ = 0; *q++ = 0; *q = 0;
        p += 80;
    }
    radar_ridges(s, c);
    half ^= 1;                          /* half of them each time */
    for (i = 0; i < nsolid; i++) {
        if ((i & 1) == half)
            radar_place(&dots[i], &objs[i], s, c);
        if (dots[i].colour)
            radar_dot(&dots[i]);
    }
    for (i = 0; i < 3; i++) {
        s16 x = RX + me[i][0];
        dot_t d;
        d.p = (u16 *)(uintptr_t)(umul16(RY + me[i][1], 160) + ((x >> 4) << 3));
        d.m = 0x8000 >> (x & 15);
        d.colour = C_WHITE;
        d.two = 0;
        radar_dot(&d);
    }
}

static void nums(void)
{
    char s[8];
    s16 bg = C_BLACK, col = pl.open ? C_GREEN : C_YELLOW;
    utoa5(s, pl.score, 5);
    s[5] = '0';
    s[6] = 0;
    text(7, TOP + 33, s, C_WHITE, bg);
    text(14, TOP + 33, "PODS", C_HULL0, bg);
    utoa5(s, pl.pods, 2);
    s[2] = '/';
    utoa5(s + 3, pl.need, 2);
    text(19, TOP + 33, s, col, bg);
    text(27, TOP + 25, "SHIP", C_HULL0, bg);
    utoa5(s, pl.lives, 1);
    text(32, TOP + 25, s, C_WHITE, bg);
    text(27, TOP + 33, "BOMB", C_HULL0, bg);
    utoa5(s, pl.bombs, 1);
    text(32, TOP + 33, s, C_RED, bg);
}

void hud_draw(s16 playing)
{
    if (pl.shield != v_shield) {
        v_shield = pl.shield;
        d_shield = 3;
    }
    if (pl.speed != v_speed) {
        v_speed = pl.speed;
        d_speed = 3;
    }
    if (pl.score != v_score || pl.pods != v_pods || pl.lives != v_lives ||
        pl.bombs != v_bombs || pl.open != v_open) {
        v_score = pl.score;
        v_pods = pl.pods;
        v_lives = pl.lives;
        v_bombs = pl.bombs;
        v_open = pl.open;
        d_nums = 3;
    }
    if (d_all) {
        d_all--;
        hw_fill_rows(TOP, 200, C_BLACK);
        box(0, 40, TOP, 1, C_HULL0);
        col_fill(6, TOP, 40, 0x80, C_HULL0);
        if (playing)
            col_fill(33, TOP, 40, 0x01, C_HULL0);
        d_head = d_msg = 3;
        if (playing) {
            d_shield = d_speed = d_nums = 3;
            text(7, TOP + 17, "SHIELD", C_HULL0, C_BLACK);
            text(7, TOP + 25, "SPEED", C_HULL0, C_BLACK);
        }
    }
    if (d_msg) {
        d_msg--;
        text(7, TOP + (playing ? 1 : 10), msg[0], C_GREEN, C_BLACK);
        text(7, TOP + (playing ? 9 : 22), msg[1], C_GREEN, C_BLACK);
    }
    if (d_head) {
        d_head--;
        head();
    }
    if (!playing)
        return;
    if (d_shield) {
        d_shield--;
        bar(TOP + 18, v_shield > 96 ? 96 : v_shield, v_shield > 25 ? C_GREEN : C_RED);
    }
    if (d_speed) {
        d_speed--;
        bar(TOP + 26, iabs(v_speed), v_speed < 0 ? C_RED : C_SKY2);
    }
    if (d_nums) {
        d_nums--;
        nums();
    }
    radar();
}
