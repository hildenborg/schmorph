/* The game on the host: xope's software model draws, the demo's pilot flies.
 * Every planet has to be played to its end. Usage: hosttest [planet | route] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common.h"

static u16 buf[200 * 80 + 64];
u16 *screen = buf + 32;
volatile u16 vbls;
static u16 thepal[16];

void hw_palette(const u16 *p) { memcpy(thepal, p, sizeof thepal); }
void palette_flash(s16 on) { (void)on; }
void make_palette(const planet_t *p)
{
    static const u16 rest[7] = { 0xfff, 0xbcd, 0x689, 0x345, 0xfd2, 0xe32, 0x5d5 };
    thepal[0] = 0;
    memcpy(thepal + 1, p->ground, 4);
    memcpy(thepal + 3, p->rock, 8);
    memcpy(thepal + 7, p->sky, 4);
    memcpy(thepal + 9, rest, 14);
}
void hw_fill_rows(s16 y0, s16 y1, s16 c)
{
    s32 i;
    if (y0 < 0 || y1 > 200)
        abort();
    for (i = y0 * 80; i < y1 * 80; i++)
        screen[i] = c >> (i & 3) & 1 ? 0xffff : 0;
}

static void shot(const char *name)
{
    FILE *f = fopen(name, "wb");
    int x, y, k;
    fprintf(f, "P6 320 200 255\n");
    for (y = 0; y < 200; y++)
        for (x = 0; x < 320; x++) {
            u16 *p = screen + y * 80 + x / 16 * 4, c = 0;
            for (k = 0; k < 4; k++)
                c |= (p[k] >> (15 - (x & 15)) & 1) << k;
            c = thepal[c];
            fputc((c >> 8) * 17, f);
            fputc((c >> 4 & 15) * 17, f);
            fputc((c & 15) * 17, f);
        }
    fclose(f);
}

static long ncracks, frames;
static int px(int x, int y)
{
    u16 *p = screen + y * 80 + x / 16 * 4;
    int k, c = 0;
    for (k = 0; k < 4; k++)
        c |= (p[k] >> (15 - (x & 15)) & 1) << k;
    return c;
}
/* ground seen between two pixels of the same rock */
static void cracks(void)
{
    int x, y;
    for (y = 1; y < VIEW_H - 1; y++)
        for (x = 1; x < VIEW_W - 1; x++)
            if (px(x, y) == C_GROUND) {
                int l = px(x - 1, y), r = px(x + 1, y), u = px(x, y - 1), d = px(x, y + 1);
                ncracks += (l == r && l > C_ROCK0 && l <= C_ROCK3) ||
                           (u == d && u > C_ROCK0 && u <= C_ROCK3);
            }
}

/* The planet at a quarter of a cell: which places does the ship get to from
 * the portal when it may not go over what is above the ceiling? All level
 * ground has to be among them. Also: a map (build/shots/map0.ppm). */
#define FINE (MAPN * 4)
static u8 seen[FINE * FINE];
static int todo[FINE * FINE];
static int reach(int n, int *walls)
{
    int i, get = 0, put = 0, lost = 0, x, z;
    char name[64];
    FILE *f;
    memset(seen, 0, sizeof seen);
    *walls = 0;
    todo[put++] = (32 * 4 + 2) * FINE + 32 * 4 + 2;
    seen[todo[0]] = 1;
    while (get < put) {
        static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        int c = todo[get++];
        for (i = 0; i < 4; i++) {
            int nx = (c % FINE + d[i][0]) & (FINE - 1), nz = (c / FINE + d[i][1]) & (FINE - 1);
            if (seen[nz * FINE + nx] || height(nx * 256, nz * 256) + 60 > CEILING)
                continue;
            seen[nz * FINE + nx] = 1;
            todo[put++] = nz * FINE + nx;
        }
    }
    for (i = 0; i < MAPN * MAPN; i++) {
        *walls += hmap[i] + 60 > CEILING;
        if (cells[i].kind == CK_FLAT && !seen[(i / MAPN * 4 + 2) * FINE + i % MAPN * 4 + 2])
            lost++;
    }
    snprintf(name, sizeof name, "build/shots/map%d.ppm", n);
    f = fopen(name, "wb");
    fprintf(f, "P6 %d %d 255\n", FINE, FINE);
    for (z = FINE - 1; z >= 0; z--)
        for (x = 0; x < FINE; x++) {
            int h = height(x * 256, z * 256), k = 40 + h / 14, r = k, g = k, b = k;
            if (h == 0)
                r = 30, g = 90, b = 40;
            if (h + 60 > CEILING)
                r = 255, g = b = k;
            for (i = 0; i < NSOLID; i++) {
                const obj_t *o = &objs[i];
                if (o->type == O_NONE || abs((s16)(o->x - x * 256)) > 300 ||
                    abs((s16)(o->z - z * 256)) > 300)
                    continue;
                if (o->type == O_PART)
                    r = 90, g = 160, b = 255;
                else if (o->type == O_POD || o->type == O_VAULT)
                    r = g = 255, b = 0;
                else if (o->type == O_PORTAL)
                    r = g = b = 255;
                else
                    r = 255, g = 0, b = 255;
            }
            fputc(r > 255 ? 255 : r, f);
            fputc(g > 255 ? 255 : g, f);
            fputc(b > 255 ? 255 : b, f);
        }
    fclose(f);
    return lost;
}

/* Somebody who flies about without looking: never in the ground, in a
 * structure, or over a mountain. */
static int blindly(int p)
{
    int t, bad = 0, walls = 0, built = 0;
    u16 in = 0;
    game_new();
    game_start(p);
    rnd_seed = 77;
    for (t = 0; t < 60000; t++) {
        s16 v = pl.speed, h;
        if (t % 25 == 0) {
            in = rnd() & (IN_LEFT | IN_RIGHT | IN_FAST | IN_UP | IN_DOWN | IN_FIRE);
            if (rndn(12) == 0)
                in |= IN_SLOW;
        }
        pl.shield = 100;
        pl.open = 0;
        game_tick(in, 0);
        h = height(pl.x, pl.z);
        walls += v > 20 && pl.speed < 0;
        built += built_at(pl.x, pl.y, pl.z, 60);
        if (pl.y < h + 60 || pl.y > CEILING) {
            if (!bad++)
                printf("tick %d: the ship at %d, the ground at %d\n", t, pl.y, h);
        }
        if (t % 600 == 0)               /* in the pictures, too */
            game_draw();
    }
    printf("%-10s flown blindly: %d crashes, %d ticks in the ground, %d in structures\n",
           planets[p].name, walls, bad, built);
    return bad + built;
}

/* The benchmark's flight: does it get round without touching anything, and
 * is it the same one however often it is drawn? */
static int fly_route(void)
{
    u32 was = 0;
    int every, bad = 0;
    for (every = 1; every <= 7; every += 3) {
        u32 h = 0;
        int t, i, slow = 0;
        char name[64];
        vbls = every * 77;              /* the time must not matter */
        make_palette(&planets[ROUTE_PLANET]);
        hud_reset();
        route_start();
        for (t = 0; t < ROUTE_TICKS; t++) {
            route_tick();
            slow += pl.speed < 60;      /* it hit something */
            h = h * 31 + pl.x;
            h = h * 31 + pl.z + (u16)pl.y;
            for (i = 0; i < NOBJ; i++)
                if (objs[i].type != O_NONE)
                    h = h * 31 + objs[i].x + objs[i].z + objs[i].type;
            if (t % every == 0) {
                game_draw();
                hud_draw(1);
            }
            if (every == 1 && t % 75 == 0) {
                snprintf(name, sizeof name, "build/shots/route_%03d.ppm", t);
                shot(name);
            }
        }
        bad += slow != 0 || (was && h != was);
        printf("route      drawn every %d ticks: %d ticks slowed down, at %04x,%04x, state %08x\n",
               every, slow, pl.x, pl.z, (unsigned)h);
        was = h;
    }
    return bad;
}

int main(int argc, char **argv)
{
    int p, bad = 0, only = argc > 1 ? atoi(argv[1]) : -1;
    models_init();
    hud_init();
    render_init();
    if (argc > 1 && !strcmp(argv[1], "route"))
        return fly_route() != 0;
    for (p = 0; p < NPLANETS; p++) {
        int t, r = R_PLAYING, i, hilly = 0, deaths = 0, was = 3, low = 100;
        char name[64];
        if (only >= 0 && p != only)
            continue;
        game_new();
        make_palette(&planets[p]);
        hud_reset();
        game_start(p);
        {
            int walls, lost = reach(p, &walls);
            printf("%-10s %d corners above the ceiling, %d level cells out of reach, "
                   "%d parts of structures, %d crest points\n",
                   planets[p].name, walls, lost, nparts, ncrest);
            bad += lost != 0;
        }
        for (i = 0; i < MAPN * MAPN; i++)
            hilly += cells[i].kind != CK_FLAT;
        for (t = 0; t < 30000 && r == R_PLAYING; t++) {
            r = game_tick(autopilot(), 0);
            if (pl.shield < low)
                low = pl.shield;
            if (pl.lives < was)
                deaths++;
            was = pl.lives = 3;         /* the test is about the planet */
            if (t % 3 == 0) {
                game_draw();
                hud_draw(1);
                cracks();
                frames++;
            }
            if (t % 150 == 90 && t < 1800) {
                snprintf(name, sizeof name, "build/shots/p%d_%04d.ppm", p, t);
                shot(name);
            }
        }
        printf("%-10s %s after %5d ticks (%3d s), pods %d/%d, %2d%% hilly, %d ships lost, shield >= %d, score %u0\n",
               planets[p].name, r == R_CLEARED ? "cleared" : "NOT CLEARED", t, t / 25,
               pl.pods, pl.need, hilly * 100 / (MAPN * MAPN), deaths, low, pl.score);
        bad += r != R_CLEARED;
        bad += blindly(p) != 0;
    }
    printf("%ld crack pixels in %ld frames\n", ncracks, frames);
    bad += ncracks > frames;
    for (p = 0; p < 32; p++)
        bad += buf[p] || buf[200 * 80 + 32 + p];
    return bad != 0;
}
