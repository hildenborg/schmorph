/* Schmorph: title, sector map, planets, ending. */
#include "common.h"

#define STE(c) ((u16)((((c) >> 1) & 0x777) | (((c) & 0x111) << 3)))   /* 4 bits a gun */

#ifdef PILOT
#define PILOTED 1
#else
#define PILOTED 0
#endif

static u16 pal[16], pal_hit[16];

void make_palette(const planet_t *p)
{
    s16 i;
    pal[C_BLACK] = 0;
    pal[C_GROUND] = p->ground[0];
    pal[C_GROUND2] = p->ground[1];
    for (i = 0; i < 4; i++)
        pal[C_ROCK0 + i] = p->rock[i];
    pal[C_SKY] = p->sky[0];
    pal[C_SKY2] = p->sky[1];
    pal[C_WHITE] = 0xfff;
    pal[C_HULL0] = 0xbcd;
    pal[C_HULL1] = 0x689;
    pal[C_HULL2] = 0x345;
    pal[C_YELLOW] = 0xfd2;
    pal[C_RED] = 0xe32;
    pal[C_GREEN] = 0x5d5;
    for (i = 0; i < 16; i++) {
        u16 c = pal[i], r = (c >> 8) + 6;
        pal[i] = STE(c);
        c = (r > 15 ? 0xf00 : r << 8) | ((c >> 1) & 0x077);
        pal_hit[i] = i ? STE(c) : 0;
    }
    hw_palette(pal);
}

void palette_flash(s16 on) { hw_palette(on ? pal_hit : pal); }

/* ------------------------------------------------------------------------
 * Time: 25 ticks a second, as many as have gone since the last frame
 */
static u16 last_vbl, last_in;

static s16 ticks_due(void)
{
    s16 n = (u16)(vbls - last_vbl) >> 1;
    if (n > 5) {                        /* don't try to catch up */
        n = 5;
        last_vbl = vbls;
    } else
        last_vbl += n << 1;
    return n;
}

static u16 in_new;
static u16 read_input(void)             /* sets in_new: what was just pressed */
{
    u16 in = hw_input();
#ifdef PILOT                            /* plays the whole game by itself */
    if ((vbls >> 6) & 1)
        in |= IN_FIRE;
#endif
    in_new = in & ~last_in;
    last_in = in;
    return in;
}

/* ------------------------------------------------------------------------
 * The title: the name in polygons, and the ship going through its shapes
 */
/* quads on a grid of half units, 8 wide and 14 high */
typedef struct { u8 letter; u8 q[8]; } stroke_t;
#define BAR(l, x0, y0, x1, y1) { l, { x0, y0, x1, y0, x1, y1, x0, y1 } }
static const stroke_t strokes[] = {
    BAR(0, 0, 0, 8, 2), BAR(0, 0, 2, 2, 6), BAR(0, 0, 6, 8, 8), BAR(0, 6, 8, 8, 12),
    BAR(0, 0, 12, 8, 14),
    BAR(1, 0, 0, 8, 2), BAR(1, 0, 2, 2, 12), BAR(1, 0, 12, 8, 14),
    BAR(2, 0, 0, 2, 14), BAR(2, 6, 0, 8, 14), BAR(2, 2, 6, 6, 8),
    BAR(3, 0, 0, 2, 14), BAR(3, 6, 0, 8, 14), { 3, { 2, 0, 4, 4, 4, 8, 2, 4 } },
    { 3, { 6, 0, 6, 4, 4, 8, 4, 4 } },
    BAR(4, 0, 0, 8, 2), BAR(4, 0, 12, 8, 14), BAR(4, 0, 2, 2, 12), BAR(4, 6, 2, 8, 12),
    BAR(5, 0, 0, 2, 14), BAR(5, 2, 0, 8, 2), BAR(5, 6, 2, 8, 6), BAR(5, 2, 6, 8, 8),
    { 5, { 3, 8, 5, 8, 8, 14, 6, 14 } },
    BAR(6, 0, 0, 2, 14), BAR(6, 2, 0, 8, 2), BAR(6, 6, 2, 8, 6), BAR(6, 2, 6, 8, 8),
    BAR(7, 0, 0, 2, 14), BAR(7, 6, 0, 8, 14), BAR(7, 2, 6, 6, 8),
};

/* Every nine seconds a wave goes through the letters, from the left to the
 * right: each grows by up to 45% and shrinks again. How much, in 2.14. */
#define ZOOM_EVERY 225                  /* ticks */
#define ZOOM_LONG  24                   /* for a letter */
#define ZOOM_NEXT  5                    /* the next letter is this much later */
static s16 letter_zoom(u16 t, s16 letter)
{
    s16 a = (s16)((u16)(t + ZOOM_EVERY - 75) % ZOOM_EVERY) - letter * ZOOM_NEXT;
    return a <= 0 || a >= ZOOM_LONG ? 0 : mul14(7400, sn(a * (0x8000 / ZOOM_LONG)));
}

static void logo(u16 t)
{
    s16 i, k, xy[8], zoom = 0, last = -1;
    for (i = 0; i < (s16)(sizeof(strokes) / sizeof(strokes[0])); i++) {
        const stroke_t *s = &strokes[i];
        s16 x0 = 20 + s->letter * 36;
        if (s->letter != last) {
            last = s->letter;
            zoom = letter_zoom(t, last);
        }
        for (k = 0; k < 8; k += 2) {    /* it morphs, too */
            s16 x = x0 + s->q[k] * 7 / 2, y = s->q[k + 1] * 3;
            xy[k] = x + mul14(3, sn(t * 300 + y * 700));
            xy[k + 1] = 14 + y + mul14(7, sn(t * 450 + x * 190));
            if (zoom) {                 /* from the letter's middle */
                xy[k] += (mul14((x - x0 - 14) * 16, zoom) + 8) >> 4;
                xy[k + 1] += (mul14((y - 21) * 16, zoom) + 8) >> 4;
            }
        }
        poly2d(xy, 4, s->letter & 1 ? C_YELLOW : C_WHITE);
    }
}

static s16 wave(u16 t)                  /* 0..511 */
{
    return 256 + mul14(255, sn(t * 180));
}

static s16 title(void)                  /* 1: play, 0: leave, 2: the demo */
{
    u16 t = 0, idle = 0;
    s16 page = -1;

    make_palette(&planets[0]);
    hud_reset();
    snd_quiet();
    snd_music(1);
    cam.x = cam.z = 0;
    cam.y = 200;
    last_vbl = vbls;
    for (;;) {
        s16 n = ticks_due(), p;
        read_input();
        while (n--) {
            t++;
            idle++;
            hud_tick();
        }
        p = (t / 110) % 5;
        if (p != page) {
            static const char *const lines[5][2] = {
                { "I AM ZYLA. I AM IN CHARGE.", "YOU FLY. TRY NOT TO CRASH." },
                { "STEER: JOYSTICK OR ARROWS.", "FIRE: BUTTON OR SPACE." },
                { "FASTER: LEFT SHIFT OR A.", "SLOWER: CONTROL OR Z." },
                { "BOMB: B OR ALTERNATE.", "PAUSE: P.   GIVE UP: ESC." },
                { "I TURNS UP AND DOWN ROUND.", "A JAGPAD WORKS AS WELL." },
            };
            page = p;
            hud_say(lines[p][0], lines[p][1]);
        }
        if (in_new & IN_FIRE)
            return 1;
        if (in_new & IN_QUIT)
            return 0;
        if (idle > 3200)                /* the whole tune */
            return 2;
        cam.yaw = 0x9000 + mul14(2000, sn(t * 100));
        cam.horizon = 118;
        view_begin();
        logo(t);
        draw_ship(cam.x + mul14(720, sn(cam.yaw)), 215, cam.z + mul14(720, cs(cam.yaw)),
                  cam.yaw + t * 350, mul14(2500, sn(t * 260)), mul14(5000, sn(t * 330)),
                  wave(t), t & 1);
        if (t & 16)
            text_mid(148, "PRESS FIRE", C_WHITE);
        hud_draw(0);
        hw_flip();
    }
}

/* ------------------------------------------------------------------------
 * The sector map: four planets, in any order
 */
static u8 done[NPLANETS];

static void disc(s16 cx, s16 cy, s16 r, s16 colour, s16 lit)
{
    s16 i, xy[24];
    for (i = 0; i < 12; i++) {
        u16 a = umul16(i, 5461);
        xy[2 * i] = cx + mul14(r, sn(a));
        xy[2 * i + 1] = cy - mul14(r, cs(a));
    }
    poly2d(xy, 12, colour);
    /* the lit side: the left half of the disc, less a flatter one */
    for (i = 0; i < 7; i++) {
        u16 a = 0x8000 + umul16(i, 5461);
        xy[2 * i] = cx + mul14(r, sn(a));
        xy[2 * i + 1] = cy - mul14(r, cs(a));
    }
    poly2d(xy, 7, lit);
}

#define NSTARS 48
static s16 star[NSTARS][2];

static s16 sector_map(s16 sector)       /* the planet, or -1 */
{
    s16 cur = 0, i;
    u16 t = 0;
    static const u8 col[4] = { C_GREEN, C_RED, C_SKY2, C_SKY };
    static const u8 lit[4] = { C_YELLOW, C_YELLOW, C_WHITE, C_SKY2 };

    for (i = 0; i < NSTARS; i++) {
        star[i][0] = rndn(320);
        star[i][1] = rndn(118);
    }
    make_palette(&planets[0]);
    hud_reset();
    snd_quiet();
    hud_say(sector ? "THE DEEP SECTOR." : "THE NEAR SECTOR.", "CHOOSE A PLANET.");
    while (cur < 3 && done[sector * 4 + cur])
        cur++;
    last_vbl = vbls;
    for (;;) {
        s16 n = ticks_due(), p;
        const planet_t *q;
        char s[4];
        read_input();
        while (n--) {
            t++;
            hud_tick();
        }
        if (in_new & (IN_LEFT | IN_RIGHT)) {
            cur = (cur + (in_new & IN_LEFT ? 3 : 1)) & 3;
            snd_play(SFX_SELECT);
        }
        p = sector * 4 + cur;
        q = &planets[p];
        if (in_new & IN_QUIT)
            return -1;
        if (in_new & IN_FIRE) {
            if (!done[p]) {
                snd_play(SFX_POWER);
                return p;
            }
            hud_say("YOU HAVE BEEN THERE.", "THEY REMEMBER YOU.");
        }
        hw_fill_rows(0, VIEW_H, C_BLACK);
        for (i = 0; i < NSTARS; i++)
            plot2(star[i][0], star[i][1], i & 3 ? C_HULL1 : C_WHITE);
        for (i = 0; i < 4; i++) {
            s16 r = 24 + (i == cur ? mul14(4, sn(t * 1500)) + 5 : 0), k = sector * 4 + i;
            disc(40 + i * 80, 74 + (i & 1) * 12, r, done[k] ? C_HULL2 : col[i],
                 done[k] ? C_HULL1 : lit[i]);
        }
        text_mid(8, sector ? "SECTOR 2" : "SECTOR 1", C_WHITE);
        text_mid(120, q->name, C_YELLOW);
        text_over(15, 134, "PODS", C_HULL0);
        utoa5(s, q->need, 2);
        text_over(20, 134, s, C_WHITE);
        text_over(23, 134, "OF", C_HULL0);
        utoa5(s, q->pods, 2);
        text_over(26, 134, s, C_WHITE);
        text_mid(146, done[p] ? "CLEARED" : "FIRE TO LAND", C_GREEN);
        hud_draw(0);
        hw_flip();
    }
}

/* ------------------------------------------------------------------------
 * A planet
 */
static s16 play(s16 p, s16 demo)        /* R_CLEARED, R_DEAD */
{
    s16 r = R_PLAYING, paused = 0;
    u16 t = 0;

    snd_quiet();
    make_palette(&planets[p]);
    hud_reset();
    game_start(p);
    game_tick(0, 0);                    /* puts the camera in its place */
    cam.y = pl.y + 210;
    cam.horizon = 62;
    last_vbl = vbls;
    for (;;) {
        s16 n;
        u16 in = read_input(), press = in_new;
        if (demo) {
            if (in_new & (IN_FIRE | IN_QUIT) || t > 2200)
                return R_DEAD;
        } else if (in_new & IN_QUIT) {
            snd_quiet();
            return R_DEAD;
        } else if (in_new & IN_PAUSE) {
            paused = !paused;
            snd_quiet();
        }
        n = ticks_due();
        if (paused)
            n = 0;
        while (n-- && r == R_PLAYING) {
            if (demo || PILOTED)
                in = autopilot();
            if (PILOTED)                /* it does not dodge */
                pl.lives = 3;
            r = game_tick(in, demo ? 0 : press);
            press = 0;
            t++;
        }
        game_draw();
        if (demo && t & 16)
            text_mid(148, "DEMO - PRESS FIRE", C_WHITE);
        if (paused)
            text_mid(70, "PAUSED", C_WHITE);
        hud_draw(1);
        hw_flip();
        if (r != R_PLAYING)
            break;
    }
    snd_quiet();
    return r;
}

/* some lines on top of the last view, until fire */
static void card(const char *l1, const char *l2, const char *say1, const char *say2)
{
    u16 t = 0;
    char s[12];
    make_palette(&planets[0]);
    hud_reset();
    hud_say(say1, say2);
    utoa5(s, pl.score, 5);
    s[5] = '0';
    s[6] = 0;
    last_vbl = vbls;
    cam.horizon = 120;
    for (;;) {
        s16 n = ticks_due();
        read_input();
        while (n--) {
            t++;
            hud_tick();
        }
        if ((in_new & (IN_FIRE | IN_QUIT) && t > 15) || t > 750)
            return;
        cam.yaw += 40;
        view_begin();
        draw_ship(cam.x + mul14(700, sn(cam.yaw)), cam.y + 40, cam.z + mul14(700, cs(cam.yaw)),
                  cam.yaw + t * 300, 1500, mul14(4000, sn(t * 330)), wave(t), t & 1);
        text_mid(16, l1, C_YELLOW);
        text_mid(30, l2, C_WHITE);
        text_mid(134, "SCORE", C_HULL0);
        text_mid(146, s, C_WHITE);
        hud_draw(0);
        hw_flip();
    }
}

static void campaign(void)
{
    s16 i, sector;
    for (i = 0; i < NPLANETS; i++)
        done[i] = 0;
    game_new();
    for (sector = 0; sector < NPLANETS / 4; sector++) {
        s16 left = 4;
        while (left) {
            s16 p = sector_map(sector);
            if (p < 0)
                return;
            if (play(p, 0) == R_DEAD) {
                card("GAME OVER", planets[p].name, "YOU HAD POTENTIAL.",
                     "MOSTLY AS A WARNING.");
                return;
            }
            done[p] = 1;
            left--;
            pl.bombs = pl.bombs < 9 ? pl.bombs + 1 : 9;
            card("PLANET CLEARED", planets[p].name, "THE PODS ARE SAFE.",
                 "I TAKE BACK HALF OF IT.");
        }
        pl.lives++;
    }
    card("ALL PODS ARE HOME", "WELL FLOWN", "YOU DID IT. I SAID SO",
         "ALL ALONG. NEARLY.");
}

#ifdef BENCH
void bench_report(s16 planet, u16 frames, u16 vbl);
#ifndef BENCH_P                          /* one planet only */
#define BENCH_P 0
#define BENCH_N NPLANETS
#else
#define BENCH_N (BENCH_P + 1)
#endif
void __attribute__((noinline)) bench(void)      /* the demo on every planet, timed */
{
    s16 p;
    for (p = BENCH_P; p < BENCH_N; p++) {
        u16 f = 0, t0;
        game_new();
        make_palette(&planets[p]);
        hud_reset();
        rnd_seed = 1;
        vbls = 0;
        game_start(p);
        last_vbl = t0 = vbls;
        while (f < BENCH) {
            s16 n = ticks_due();
            while (n--)
                game_tick(autopilot(), 0);
            game_draw();
            hud_draw(1);
            hw_flip();
            f++;
        }
        bench_report(p, f, vbls - t0);
    }
    snd_quiet();
}
#endif

#ifdef ROUTE
/* tools/profile.py has Hatari measure from here to route_end(). The ship is
 * where the clock says, however few frames that makes. */
static u16 __attribute__((noinline)) route_run(u16 *frames)
{
    u16 t0, f = 0;
    s16 done = 0, due;
    t0 = vbls;
    while ((due = (u16)(vbls - t0) >> 1) < ROUTE_TICKS) {
        for (; done < due; done++)
            route_tick();
        game_draw();
        hud_draw(1);
        hw_flip();
        f++;
    }
    *frames = f;
    return vbls - t0;                   /* (the last frame ends a little late) */
}
static void __attribute__((noinline)) route_end(void) { __asm__ volatile (""); }

static void route(void)
{
    volatile u32 *hz200 = (volatile u32 *)0x4ba;    /* TOS' timer */
    u16 frames, vbl, t;
    make_palette(&planets[ROUTE_PLANET]);
    hud_reset();
    route_start();
    vbl = vbls;
    while (vbls == vbl)                 /* from the start of a VBL */
        ;
    t = *hz200;
    vbl = route_run(&frames);
    route_end();
    t = (u16)*hz200 - t;
    snd_quiet();
    hw_exit();
    route_report(frames, vbl, t);
}
#endif

int main(void)
{
    s16 demo = 0;
    if (!hw_init())
        return 1;
    models_init();
    hud_init();
    render_init();
#ifdef ROUTE
    route();
    return 0;
#endif
#ifdef BENCH
    bench();
    hw_exit();
    return 0;
#endif
    for (;;) {
        s16 r = title();
        if (r == 0)
            break;
        if (r == 1)
            campaign();
        else {
            game_new();
            play(demo, 1);
            demo = (demo + 1) & (NPLANETS - 1);
        }
    }
    hw_exit();
    return 0;
}
