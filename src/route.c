/* The benchmark's flight: along places on one planet, with the controls of
 * the game. Everything here goes by ticks, so the flight is the same
 * whatever the frame rate is. Not a part of the game itself. */
#include "common.h"

/* Cells. Found by trying a great many: it never touches the ground, has
 * about 47 polygons of some size in view all the time, few that fill the
 * screen, and gets round (test/host.c checks what matters). */
static const struct { u8 x, z; } way[] = {
    { 59, 27 }, { 0, 19 }, { 4, 19 }, { 7, 25 }, { 8, 21 }, { 6, 18 }, { 3, 19 },
    { 54, 20 }, { 55, 20 }, { 53, 21 }, { 51, 20 }, { 53, 11 }, { 49, 63 }, { 49, 61 },
};
#define NWAY ((s16)(sizeof(way) / sizeof(way[0])))
#define WAY_X(i) (((u16)way[i].x << CSHIFT) + CELL / 2)
#define WAY_Z(i) (((u16)way[i].z << CSHIFT) + CELL / 2)
#define CRUISE 72

static s16 next;

void route_start(void)
{
    game_new();
    game_start(ROUTE_PLANET);
    rnd_seed = 1993;                    /* (game_start() takes the time into it) */
    pl.x = WAY_X(0);
    pl.z = WAY_Z(0);
    pl.yaw = cam.yaw = angle_to(WAY_X(1) - pl.x, WAY_Z(1) - pl.z);
    pl.y = height(pl.x, pl.z) + 500;
    pl.speed = CRUISE;
    next = 1;
    route_tick();                       /* puts the camera in its place */
    cam.y = pl.y + 210;
    cam.horizon = 62;
}

void route_tick(void)
{
    s16 dx = WAY_X(next) - pl.x, dz = WAY_Z(next) - pl.z, a, h = 0, i;
    u16 in = 0;

    if (dist2(dx, dz) < 1300) {
        if (++next == NWAY)
            next = 0;
        dx = WAY_X(next) - pl.x;
        dz = WAY_Z(next) - pl.z;
    }
    a = angle_to(dx, dz) - pl.yaw;
    if (a > 700)
        in |= IN_RIGHT;
    else if (a < -700)
        in |= IN_LEFT;
    for (i = 0; i <= 1800; i += 300) {  /* over what is ahead */
        s16 k = height(pl.x + mul14(i, sn(pl.yaw)), pl.z + mul14(i, cs(pl.yaw)));
        if (k > h)
            h = k;
    }
    h += 500;
    if (pl.y < h - 40)
        in |= IN_DOWN;
    else if (pl.y > h + 80)
        in |= IN_UP;
    if (pl.speed < CRUISE)
        in |= IN_FAST;

    pl.safe = 2;                        /* nothing hurts it or gets in its way */
    pl.shield = 100;
    game_tick(in, 0);
    pl.safe = 0;                        /* (the ship would blink) */
}
