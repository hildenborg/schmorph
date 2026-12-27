/* The models: x to the right, y up, z forward. The faces' order does not
 * matter here: models_init() turns them so that they are clockwise seen
 * from outside. */
#include "common.h"

#define LEN(a) (sizeof(a) / sizeof((a)[0]))

/* ---- the pod: a crystal */
static const s16 pod_v[][3] = {
    { 0, 170, 0 }, { 0, -170, 0 }, { 100, 0, 0 }, { 0, 0, 100 }, { -100, 0, 0 }, { 0, 0, -100 },
};
static u8 pod_f[][8] = {
    { 3, C_YELLOW, 0, 2, 3 }, { 3, C_WHITE, 0, 3, 4 }, { 3, C_YELLOW, 0, 4, 5 },
    { 3, C_WHITE, 0, 5, 2 }, { 3, C_RED, 1, 2, 3 }, { 3, C_YELLOW, 1, 3, 4 },
    { 3, C_RED, 1, 4, 5 }, { 3, C_YELLOW, 1, 5, 2 },
};

/* ---- the turret: a block with a gun, it turns towards the player */
static const s16 turret_v[][3] = {
    { -190, 0, -190 }, { 190, 0, -190 }, { 190, 0, 190 }, { -190, 0, 190 },
    { -110, 210, -110 }, { 110, 210, -110 }, { 110, 210, 110 }, { -110, 210, 110 },
    { -45, 215, 0 }, { 45, 215, 0 }, { 0, 270, 380 }, { 0, 330, -40 },
};
static u8 turret_f[][8] = {
    { 4, C_HULL2, 0, 1, 5, 4 }, { 4, C_HULL1, 1, 2, 6, 5 }, { 4, C_RED, 2, 3, 7, 6 },
    { 4, C_HULL1, 3, 0, 4, 7 }, { 4, C_HULL0, 4, 5, 6, 7 },
    { 3 | F_BOTH, C_RED, 8, 10, 11 }, { 3 | F_BOTH, C_WHITE, 9, 10, 11 },
};

/* ---- the crawler: a wedge */
static const s16 crawler_v[][3] = {
    { -200, 0, -230 }, { 200, 0, -230 }, { 170, 0, 260 }, { -170, 0, 260 },
    { -110, 220, -170 }, { 110, 220, -170 },
};
static u8 crawler_f[][8] = {
    { 4, C_HULL2, 0, 1, 5, 4 }, { 4, C_RED, 4, 5, 2, 3 }, { 3, C_HULL1, 0, 4, 3 },
    { 3, C_HULL1, 1, 2, 5 },
};

/* ---- the fighter: a dart */
static const s16 fighter_v[][3] = {
    { 0, 0, 260 }, { -240, 10, -150 }, { 240, 10, -150 }, { 0, 90, -120 }, { 0, -60, -120 },
};
static u8 fighter_f[][8] = {
    { 3, C_RED, 0, 1, 3 }, { 3, C_HULL0, 0, 3, 2 }, { 3, C_HULL2, 0, 1, 4 },
    { 3, C_HULL1, 0, 2, 4 }, { 3, C_YELLOW, 1, 3, 4 }, { 3, C_YELLOW, 2, 3, 4 },
};

/* ---- the snatcher: a flat, wide one that carries pods below it */
static const s16 snatcher_v[][3] = {
    { 0, 110, 0 }, { 0, -50, 0 }, { 260, 0, 120 }, { 0, 0, 260 }, { -260, 0, 120 },
    { -200, 0, -200 }, { 200, 0, -200 },
};
static u8 snatcher_f[][8] = {
    { 3, C_GREEN, 0, 2, 3 }, { 3, C_HULL0, 0, 3, 4 }, { 3, C_GREEN, 0, 4, 5 },
    { 3, C_HULL0, 0, 5, 6 }, { 3, C_GREEN, 0, 6, 2 },
    { 3, C_HULL2, 1, 2, 3 }, { 3, C_HULL1, 1, 3, 4 }, { 3, C_HULL2, 1, 4, 5 },
    { 3, C_HULL1, 1, 5, 6 }, { 3, C_HULL2, 1, 6, 2 },
};

/* ---- the vault: a tower with something in it */
static const s16 vault_v[][3] = {
    { -260, 0, -260 }, { 260, 0, -260 }, { 260, 0, 260 }, { -260, 0, 260 },
    { -170, 620, -170 }, { 170, 620, -170 }, { 170, 620, 170 }, { -170, 620, 170 },
};
static u8 vault_f[][8] = {
    { 4, COL_A, 0, 1, 5, 4 }, { 4, COL_B, 1, 2, 6, 5 }, { 4, COL_A, 2, 3, 7, 6 },
    { 4, COL_B, 3, 0, 4, 7 }, { 4, C_WHITE, 4, 5, 6, 7 },
};

/* ---- the nest: the top of a tower, where fighters come from */
static const s16 nest_v[][3] = {
    { -110, 0, -110 }, { 110, 0, -110 }, { 110, 0, 110 }, { -110, 0, 110 },
    { -260, 150, -260 }, { 260, 150, -260 }, { 260, 150, 260 }, { -260, 150, 260 },
    { 0, 340, 0 },
};
static u8 nest_f[][8] = {
    { 4, C_HULL2, 0, 1, 5, 4 }, { 4, C_HULL1, 1, 2, 6, 5 }, { 4, C_HULL2, 2, 3, 7, 6 },
    { 4, C_HULL1, 3, 0, 4, 7 },
    { 3, COL_A, 4, 5, 8 }, { 3, COL_B, 5, 6, 8 }, { 3, COL_A, 6, 7, 8 }, { 3, COL_B, 7, 4, 8 },
};

/* ---- something useful: a box */
static const s16 power_v[][3] = {
    { -90, -90, -90 }, { 90, -90, -90 }, { 90, -90, 90 }, { -90, -90, 90 },
    { -90, 90, -90 }, { 90, 90, -90 }, { 90, 90, 90 }, { -90, 90, 90 },
};
static u8 power_f[][8] = {
    { 4, COL_A, 0, 1, 5, 4 }, { 4, COL_B, 1, 2, 6, 5 }, { 4, COL_A, 2, 3, 7, 6 },
    { 4, COL_B, 3, 0, 4, 7 }, { 4, C_WHITE, 4, 5, 6, 7 }, { 4, C_BLACK, 0, 1, 2, 3 },
};

/* ---- the portal: a ring of six, with a sheet in it when it is open */
static const s16 portal_v[][3] = {
    { 480, 500, 0 }, { 240, 916, 0 }, { -240, 916, 0 }, { -480, 500, 0 }, { -240, 84, 0 },
    { 240, 84, 0 },
    { 330, 500, 0 }, { 165, 786, 0 }, { -165, 786, 0 }, { -330, 500, 0 }, { -165, 214, 0 },
    { 165, 214, 0 },
};
static u8 portal_f[][8] = {
    { 6 | F_BOTH, COL_A, 6, 7, 8, 9, 10, 11 },
    { 4 | F_BOTH, C_HULL0, 0, 1, 7, 6 }, { 4 | F_BOTH, COL_B, 1, 2, 8, 7 },
    { 4 | F_BOTH, C_HULL0, 2, 3, 9, 8 }, { 4 | F_BOTH, COL_B, 3, 4, 10, 9 },
    { 4 | F_BOTH, C_HULL0, 4, 5, 11, 10 }, { 4 | F_BOTH, COL_B, 5, 0, 6, 11 },
};

#define MODEL(n, fl, r) { LEN(n##_v), LEN(n##_f), fl, r, n##_v, n##_f }
const model_t models[NMODELS] = {
    MODEL(pod, 0, 180), MODEL(turret, MF_SORT, 400), MODEL(crawler, 0, 300),
    MODEL(fighter, 0, 300), MODEL(snatcher, 0, 300), MODEL(vault, 0, 640),
    MODEL(power, 0, 160), MODEL(portal, 0, 900),
    MODEL(nest, 0, 400),
};

/* ---- the ship. It has three shapes with the same faces, and flies in
 * something between two of them: wings out when slow, a delta, and folded
 * back at full speed. */
const s16 ship_shapes[3][SHIPV][3] = {
    {   { 0, 0, 130 }, { 0, 55, 0 }, { -55, 5, -100 }, { 55, 5, -100 }, { 0, -35, -40 },
        { 0, 45, -100 }, { -30, 5, 50 }, { 30, 5, 50 },
        { -205, -20, 40 }, { 205, -20, 40 }, { -200, -20, -50 }, { 200, -20, -50 },
        { -215, 55, -80 }, { 215, 55, -80 } },
    {   { 0, 0, 160 }, { 0, 50, -10 }, { -55, 5, -110 }, { 55, 5, -110 }, { 0, -32, -40 },
        { 0, 42, -110 }, { -25, 5, 60 }, { 25, 5, 60 },
        { -160, 0, -70 }, { 160, 0, -70 }, { -160, 0, -140 }, { 160, 0, -140 },
        { -175, 65, -170 }, { 175, 65, -170 } },
    {   { 0, 0, 220 }, { 0, 42, -20 }, { -48, 5, -120 }, { 48, 5, -120 }, { 0, -28, -40 },
        { 0, 36, -120 }, { -20, 5, 80 }, { 20, 5, 80 },
        { -85, 12, -120 }, { 85, 12, -120 }, { -80, 12, -190 }, { 80, 12, -190 },
        { -95, 60, -220 }, { 95, 60, -220 } },
};
static u8 ship_f[][8] = {
    { 3, C_HULL0, 0, 1, 2 }, { 3, C_HULL1, 0, 1, 3 }, { 3, C_HULL0, 1, 5, 2 },
    { 3, C_HULL1, 1, 5, 3 }, { 3, C_HULL2, 0, 2, 4 }, { 3, C_HULL2, 0, 3, 4 },
    { 3, COL_A, 5, 2, 4 }, { 3, COL_B, 5, 3, 4 },
    { 4 | F_BOTH, C_WHITE, 6, 8, 10, 2 }, { 4 | F_BOTH, C_HULL0, 7, 9, 11, 3 },
    { 3 | F_BOTH, C_HULL2, 8, 10, 12 }, { 3 | F_BOTH, C_HULL2, 9, 11, 13 },
};
const model_t ship_model = { SHIPV, LEN(ship_f), MF_SORT, 260, ship_shapes[1], ship_f };

/* A face is right when the cross product of its first two edges points
 * away from the model's middle. */
static void orient(const model_t *m)
{
    s16 i, k, mid[3];
    for (k = 0; k < 3; k++) {
        s16 lo = 32767, hi = -32767;
        for (i = 0; i < m->nv; i++) {
            if (m->v[i][k] < lo)
                lo = m->v[i][k];
            if (m->v[i][k] > hi)
                hi = m->v[i][k];
        }
        mid[k] = (lo + hi) / 2;
    }
    if (m == &ship_model || m == &models[M_TURRET])
        mid[1] = m == &ship_model ? 5 : 100;    /* the middle of the hull */
    for (i = 0; i < m->nf; i++) {
        u8 *f = m->f[i];
        const s16 *a = m->v[f[2]], *b = m->v[f[3]], *c = m->v[f[4]];
        s16 e[3], g[3];
        s32 d;
        if (f[0] & F_BOTH)
            continue;
        for (k = 0; k < 3; k++) {
            e[k] = b[k] - a[k];
            g[k] = c[k] - b[k];
        }
        d = smul16((smul16(e[1], g[2]) - smul16(e[2], g[1])) >> 5, a[0] - mid[0]) +
            smul16((smul16(e[2], g[0]) - smul16(e[0], g[2])) >> 5, a[1] - mid[1]) +
            smul16((smul16(e[0], g[1]) - smul16(e[1], g[0])) >> 5, a[2] - mid[2]);
        if (d < 0) {
            s16 n = f[0], j;
            for (j = 0; j < n / 2; j++) {
                u8 t = f[2 + j];
                f[2 + j] = f[1 + n - j];
                f[1 + n - j] = t;
            }
        }
    }
}

void models_init(void)
{
    s16 i;
    for (i = 0; i < NMODELS; i++)
        orient(&models[i]);
    orient(&ship_model);
}
