/* The game: the player, the objects and the rules. Runs 25 times a second
 * whatever the frame rate is. */
#include "common.h"

obj_t objs[NOBJ];
s16 nlive, nsolid;
player_t pl;
static const planet_t *planet;
static s16 hint, tickno;
static s16 level;                       /* 0..7: how fast and keen they are */
static s16 shot_speed;
static s16 spawned;
#define NSPARE 6
#define NEST_RANGE ZSEEN                /* as soon as it can be seen */
static void pilot_reset(void);

/* ---- objects */
static obj_t *obj_new(u8 type, s16 from, s16 to, u16 x, s16 y, u16 z)
{
    obj_t *o = &objs[from], *e = &objs[to];
    for (; o < e; o++)
        if (o->type == O_NONE) {
            o->type = type;
            o->state = o->link = 0;
            o->hp = 1;
            o->ca = C_HULL1;
            o->cb = C_HULL2;
            o->x = x;
            o->y = y;
            o->z = z;
            o->yaw = 0;
            o->vx = o->vy = o->vz = 0;
            o->timer = 0;
            return o;
        }
    return 0;
}
#define SOLID(t, x, y, z) obj_new(t, 0, NSOLID, x, y, z)
#define LOOSE(t, x, y, z) obj_new(t, NSOLID, NOBJ, x, y, z)

static void explode(u16 x, s16 y, u16 z, s16 n, u8 colour)
{
    obj_t *o = LOOSE(O_FLASH, x, y, z);
    if (o) {
        o->yaw = rnd();
        o->timer = 5;
    }
    while (n--) {
        o = LOOSE(O_SHARD, x, y, z);
        if (!o)
            return;
        o->vx = rndn(80) - 40;
        o->vz = rndn(80) - 40;
        o->vy = 20 + rndn(50);
        o->hp = 60 + rndn(90);
        o->yaw = rnd();
        o->ca = n & 1 ? colour : C_YELLOW;
        o->timer = 14 + rndn(14);
    }
}

static s16 near_player(const obj_t *o, s16 r, s16 ry)
{
    return iabs((s16)(o->x - pl.x)) < r && iabs((s16)(o->z - pl.z)) < r &&
           iabs(o->y - pl.y) < ry;
}

static void add_score(u16 tens)
{
    if (pl.score < 65000)
        pl.score += tens;
}

/* ---- setting up */
void game_new(void)
{
    pl.lives = 3;
    pl.score = 0;
    pl.weapon = 0;
    pl.bombs = 2;
}

static void put_player(void)
{
    pl.x = 32 * CELL + CELL / 2;
    pl.z = 30 * CELL;
    pl.xf = pl.zf = 0;
    pl.y = 700;
    pl.yaw = 0;
    pl.speed = 20;
    pl.vy = pl.rate = 0;
    pl.shield = 100;
    pl.safe = 50;
    pl.reload = 0;
    pl.dead = 0;
    cam.yaw = 0;
}

static void put_solids(u8 type, s16 n, s16 y, s16 hp)
{
    u16 x, z;
    while (n--) {
        obj_t *o;
        if (!flat_spot(&x, &z, type == O_POD ? 3 : 5))
            return;
        o = SOLID(type, x, y, z);
        if (!o)
            return;
        o->hp = hp;
        o->yaw = rnd();
        o->timer = rndn(60);
    }
}

void game_start(s16 n)
{
    s16 i;
    planet = &planets[n];
    level = n;
    shot_speed = 125 + smul16(n, 8);
    world_make(planet);
    for (i = 0; i < NOBJ; i++)
        objs[i].type = O_NONE;
    {
        obj_t *o = SOLID(O_PORTAL, 32 * CELL + CELL / 2, 0, 32 * CELL + CELL / 2);
        o->ca = C_BLACK;
        o->cb = C_HULL2;
    }
    put_solids(O_VAULT, planet->vaults, 0, 5);
    for (i = 1; i <= planet->vaults; i++) {
        objs[i].yaw = 0;
        objs[i].ca = C_HULL0;
        objs[i].cb = C_HULL2;
    }
    put_solids(O_POD, planet->pods - planet->vaults, 200, 1);   /* the rest: vaults */
    put_solids(O_TURRET, planet->turrets, 0, 3);
    put_solids(O_CRAWLER, planet->crawlers, 0, 2);
    put_solids(O_FIGHTER, planet->fighters, 900, 2);
    put_solids(O_SNATCHER, planet->snatchers, 800, 3);
    for (nlive = NSOLID; nlive > 0 && objs[nlive - 1].type == O_NONE; nlive--)
        ;
    for (i = 0; i < nparts && nlive < NSOLID; i++)
        if (!(parts[i].kind & PK_DECK)) {       /* on each tower */
            obj_t *o = obj_new(O_NEST, nlive, NSOLID, (parts[i].gx << CSHIFT) + CELL / 2,
                               parts[i].top, (parts[i].gz << CSHIFT) + CELL / 2);
            if (!o)
                break;
            o->hp = 4 + (level >> 1);
            o->cb = C_HULL0;
            o->timer = 60 + rndn(60);
            nlive++;
        }
    spawned = 0;
    nlive += NSPARE;                    /* for what comes out of them */
    if (nlive > NSOLID - nparts)
        nlive = NSOLID - nparts;
    for (i = 0; i < nparts; i++) {
        const part_t *t = &parts[i];
        obj_t *o = obj_new(O_PART, nlive, NSOLID, (t->gx << CSHIFT) + CELL / 2, 0, (t->gz << CSHIFT) + CELL / 2);
        if (o)
            o->link = i;
    }
    nsolid = nlive + nparts;
    if (nsolid > NSOLID)
        nsolid = NSOLID;
    pilot_reset();
    pl.pods = 0;
    pl.need = planet->need;
    pl.podsleft = planet->pods;
    pl.open = pl.flash = 0;
    tickno = hint = 0;
    rnd_seed ^= vbls | 1;
    if (!rnd_seed)
        rnd_seed = 1;
    put_player();
}

/* ---- damage */
static void hurt(s16 n)
{
    if (pl.safe > 0 || pl.dead)
        return;
    pl.shield -= n;
    pl.flash = 2;
    if (pl.shield <= 0) {
        pl.shield = 0;
        pl.dead = 60;
        explode(pl.x, pl.y, pl.z, 14, C_HULL0);
        snd_play(SFX_BIGBOOM);
        hud_say("WELL. THAT WAS A SHIP.", "NOW IT IS LITTER.");
    } else if (pl.shield <= 25) {
        snd_play(SFX_ALARM);
        hud_say("SHIELDS ARE NEARLY GONE.", "I AM NOT WORRIED. YOU BE.");
    }
}

static void drop_pod(obj_t *carrier)
{
    if (carrier->link) {
        obj_t *p = &objs[carrier->link - 1];
        if (p->type == O_POD) {
            p->link = 0;
            p->state = 1;               /* it falls */
            p->vy = 0;
        }
        carrier->link = 0;
    }
}

static void kill(obj_t *o)
{
    s16 h = o->y + 120;
    static const u8 worth[] = { 0, 0, 15, 20, 25, 30, 40, 10 };
    add_score(worth[o->type]);
    explode(o->x, h, o->z, o->type == O_VAULT ? 10 : 7,
            o->type == O_VAULT ? C_HULL0 : o->type == O_SNATCHER ? C_GREEN : C_RED);
    snd_play(o->type == O_VAULT ? SFX_BIGBOOM : SFX_BOOM);
    if (o->type == O_SNATCHER)
        drop_pod(o);
    if (o->type == O_VAULT) {           /* there was a pod in it */
        o->type = O_POD;
        o->y = 400;
        o->state = 1;
        o->vy = 0;
        o->link = 0;
        return;
    }
    if (o->type == O_NEST)
        hud_say("THAT TOWER IS QUIET NOW.", "I LIKE QUIET.");
    else if (rndn(3) == 0) {
        o->type = O_POWER;
        o->state = rndn(4);
        if (o->state == 1 && pl.weapon >= 2)
            o->state = 0;
        o->ca = o->state == 1 ? C_YELLOW : o->state == 2 ? C_RED : C_GREEN;
        o->cb = C_HULL1;
        o->y = 200;
        o->timer = 1000;
        return;
    }
    o->type = O_NONE;
}

static void hit(obj_t *o, s16 n)
{
    if (o->hp <= n) {
        kill(o);
        return;
    }
    o->hp -= n;
    snd_play(SFX_HIT);
}

/* ---- shooting */
static s16 is_target(const obj_t *o) { return o->type >= O_TURRET && o->type <= O_VAULT; }
static s16 middle(const obj_t *o)
{
    return o->type == O_VAULT ? 300 : o->type == O_NEST ? 150 : o->type <= O_CRAWLER ? 120 : 0;
}

static void shoot(void)
{
    s16 i, best = 6000, dy = 0, n = pl.weapon + 1;
    u16 aim = pl.yaw;
    s16 side = 70;

    /* the nearest thing in a narrow cone ahead: shoot at it */
    for (i = 0; i < nlive; i++) {
        const obj_t *o = &objs[i];
        s16 dx, dz, d;
        u16 a;
        if (!is_target(o))
            continue;
        dx = o->x - pl.x;
        dz = o->z - pl.z;
        if (iabs(dx) > best || iabs(dz) > best)
            continue;
        d = dist2(dx, dz);
        if (d >= best || d < 200)
            continue;
        a = angle_to(dx, dz);
        if (iabs((s16)(a - pl.yaw)) < 1500) {
            s16 rise = o->y + middle(o) - pl.y;
            if (iabs(rise) > d)
                continue;
            best = d;
            aim = a;
            dy = sdiv(smul16(rise, 230), d);
        }
    }
    for (i = 0; i < n; i++) {
        s16 off = n == 1 ? 0 : n == 2 ? (i ? side : -side) : (i - 1) * 100;
        obj_t *o = LOOSE(O_SHOT, pl.x + mul14(off, cs(pl.yaw)), pl.y,
                         pl.z - mul14(off, sn(pl.yaw)));
        if (!o)
            break;
        o->vx = mul14(230, sn(aim));
        o->vz = mul14(230, cs(aim));
        o->vy = dy;
        o->timer = 26;
    }
    snd_play(SFX_SHOT);
}

static void enemy_shot(obj_t *o, s16 h, s16 d)
{
    obj_t *s = LOOSE(O_ESHOT, o->x, o->y + h, o->z);
    u16 a;
    s16 t;
    if (!s)
        return;
    /* where the player will be when it gets there, more or less */
    t = (s16)udiv32_16(d, shot_speed);
    a = angle_to(pl.x - o->x + smul16(mul14(pl.speed, sn(pl.yaw)), t),
                 pl.z - o->z + smul16(mul14(pl.speed, cs(pl.yaw)), t)) + rndn(1200) - 600;
    s->vx = mul14(shot_speed, sn(a));
    s->vz = mul14(shot_speed, cs(a));
    s->vy = sdiv(smul16(pl.y - o->y - h, shot_speed), d < 200 ? 200 : d);
    s->timer = 50;
    if (d < 5000)
        snd_play(SFX_ESHOT);
}

static void smart_bomb(void)
{
    s16 i;
    if (!pl.bombs) {
        hud_say("NO MORE BOMBS.", "TRY HARSH LANGUAGE.");
        return;
    }
    pl.bombs--;
    pl.flash = 6;
    snd_play(SFX_BIGBOOM);
    for (i = 0; i < NOBJ; i++) {
        obj_t *o = &objs[i];
        if (o->type == O_ESHOT)
            o->type = O_NONE;
        else if (is_target(o) && iabs((s16)(o->x - pl.x)) < 6000 &&
                 iabs((s16)(o->z - pl.z)) < 6000)
            hit(o, 5);
    }
}

/* ---- the objects' turns */
static void turn_to(obj_t *o, u16 a, s16 rate)
{
    s16 d = a - o->yaw;
    o->yaw += d > rate ? rate : d < -rate ? -rate : d;
}

static void forward(obj_t *o, s16 speed)
{
    o->x += mul14(speed, sn(o->yaw));
    o->z += mul14(speed, cs(o->yaw));
}

/* not into the mountains */
static void stay_above(obj_t *o)
{
    s16 h = height(o->x, o->z) + 80;
    if (o->y < h)
        o->y = h;
}

/* shots left in a burst: state; the time to the next one */
static void reload(obj_t *o, s16 wait, s16 more)
{
    if (o->state == 0)
        o->state = level >= 3 ? 2 : 1;
    o->timer = --o->state ? 7 : wait - 2 * level + rndn(more);
}

static void tick_snatcher(obj_t *o, s16 self)
{
    s16 i, h;
    if (!o->link) {
        obj_t *p = o->state ? &objs[o->state - 1] : 0;
        if (!p || p->type != O_POD || p->link) {        /* which one next? */
            s16 best = 32767;
            o->state = 0;
            if (o->timer++ & 15)
                return;
            for (i = 0; i < nlive; i++)
                if (objs[i].type == O_POD && !objs[i].link) {
                    s16 d = dist2(objs[i].x - o->x, objs[i].z - o->z);
                    if (d <= best) {        /* (dist2 ends at 32767) */
                        best = d;
                        o->state = i + 1;
                    }
                }
            return;
        }
        h = dist2(p->x - o->x, p->z - o->z);
        if (h > 100) {
            turn_to(o, angle_to(p->x - o->x, p->z - o->z), 900);
            forward(o, h > 900 ? 26 + 2 * level : 12);
        }
        i = h < 1200 ? p->y + 260 : height(o->x, o->z) + 700;
        o->y += o->y < i ? 14 : o->y > i + 14 ? -14 : 0;
        stay_above(o);
        if (h < 160 && iabs(o->y - p->y) < 320) {
            o->link = o->state;
            p->link = self + 1;
            p->state = 0;
            hud_say("A SNATCHER HAS A POD!", "SHOOT IT DOWN.");
            snd_play(SFX_ALARM);
        }
        return;
    }
    o->yaw += (tickno & 128) ? 60 : -40;        /* wander about with it */
    if (height(o->x + mul14(900, sn(o->yaw)), o->z + mul14(900, cs(o->yaw))) > 1100 &&
        height(o->x, o->z) <= 1100)
        o->yaw += 1200;                 /* not where nobody can follow */
    else
        forward(o, 24 + level);
    h = height(o->x, o->z) + 650;
    if (h > CEILING - 100)
        h = CEILING - 100;
    o->y += o->y < h ? 22 : o->y > h + 200 ? -8 : 0;
    stay_above(o);
    objs[o->link - 1].x = o->x;
    objs[o->link - 1].z = o->z;
    objs[o->link - 1].y = o->y - 220;
}

/* A fighter comes out every now and then, if there are not too many. */
static void tick_nest(obj_t *o, s16 dx, s16 dz, s16 d)
{
    s16 i, n = 0;
    obj_t *f;
    if (d > NEST_RANGE || pl.dead) {
        if (o->timer < 50)
            o->timer = 50;
    } else
        o->timer--;
    o->ca = o->timer < 25 && o->timer & 4 ? C_YELLOW : C_RED;   /* soon */
    if (o->timer > 0)
        return;
    o->timer = 210 - 15 * level + rndn(50);
    for (i = 0; i < nlive; i++)
        n += objs[i].type == O_FIGHTER && iabs((s16)(objs[i].x - pl.x)) < NEST_RANGE &&
             iabs((s16)(objs[i].z - pl.z)) < NEST_RANGE;
    if (n >= 2 + (level >> 2))
        return;
    f = obj_new(O_FIGHTER, 0, nlive, o->x, o->y + 380, o->z);
    if (!f)
        return;
    f->hp = 1;
    f->yaw = angle_to(dx, dz);
    f->timer = 30;
    snd_play(SFX_SPAWN);
    if (!spawned++)
        hud_say("FIGHTERS, FROM THAT TOWER.", "SHOOT ITS TOP OFF.");
}

static void tick_solids(void)
{
    s16 i;
    for (i = 0; i < nlive; i++) {
        obj_t *o = &objs[i];
        s16 dx, dz, d, h;
        if (o->type == O_NONE)
            continue;
        dx = pl.x - o->x;
        dz = pl.z - o->z;
        switch (o->type) {
        case O_POD:
            o->yaw += 900;
            if (o->state) {             /* falling */
                o->vy -= 3;
                o->y += o->vy;
                h = height(o->x, o->z) + 200;
                if (o->y <= h) {
                    o->y = h;
                    o->vy = 0;
                    if (h < 1300)
                        o->state = 0;
                    else {              /* high up: it rolls down */
                        static const s16 way[4][2] = { { 200, 0 }, { -200, 0 },
                                                       { 0, 200 }, { 0, -200 } };
                        s16 k, low = h, to = tickno & 3;
                        for (k = 0; k < 4; k++) {
                            s16 g = height(o->x + way[k][0], o->z + way[k][1]) + 200;
                            if (g < low) {
                                low = g;
                                to = k;
                            }
                        }
                        o->x += way[to][0] >> 2;
                        o->z += way[to][1] >> 2;
                    }
                }
            }
            if (!pl.dead && near_player(o, 330, 330)) {
                if (o->link) {
                    objs[o->link - 1].link = 0;
                    objs[o->link - 1].state = 0;
                }
                o->type = O_NONE;
                pl.pods++;
                pl.podsleft--;
                add_score(50);
                pl.shield += 10;
                if (pl.shield > 100)
                    pl.shield = 100;
                snd_play(SFX_POD);
                if (pl.pods == pl.need) {
                    pl.open = 1;
                    snd_play(SFX_PORTAL);
                    hud_say("THAT IS ENOUGH PODS.", "THE PORTAL IS OPEN.");
                } else if (pl.pods < pl.need) {
                    static const char *const praise[] = {
                        "ONE POD LESS TO FETCH.", "GOOD CATCH.", "THEY ARE WARM. CAREFUL.",
                        "YOU CAN DO THAT AGAIN." };
                    hud_say(praise[pl.pods & 3], "");
                } else
                    hud_say("A SPARE ONE. SHOW-OFF.", "");
            }
            continue;
        case O_POWER:
            o->yaw += 700;
            if (--o->timer <= 0)
                o->type = O_NONE;
            else if (!pl.dead && near_player(o, 330, 330)) {
                o->type = O_NONE;
                snd_play(SFX_POWER);
                add_score(10);
                if (o->state == 1) {
                    if (pl.weapon < 2)
                        pl.weapon++;
                    hud_say("MORE GUNS.", "THE ANSWER TO EVERYTHING.");
                } else if (o->state == 2) {
                    if (pl.bombs < 9)
                        pl.bombs++;
                    hud_say("A SMART BOMB.", "SMARTER THAN SOME.");
                } else {
                    pl.shield = 100;
                    hud_say("SHIELDS REPAIRED.", "TRY TO KEEP THEM.");
                }
            }
            continue;
        case O_PORTAL:
            o->yaw += pl.open ? 500 : 60;
            if (pl.open) {
                static const u8 cyc[4] = { C_SKY, C_SKY2, C_WHITE, C_SKY2 };
                o->ca = cyc[(tickno >> 2) & 3];
                o->cb = C_YELLOW;
            }
            continue;
        case O_PART:
            continue;
        case O_SNATCHER:
            tick_snatcher(o, i);
            break;
        }
        h = o->type == O_NEST ? NEST_RANGE : 9000;
        if (iabs(dx) > h || iabs(dz) > h) {     /* far off: slow lives */
            if (o->type == O_FIGHTER) {
                turn_to(o, angle_to(dx, dz), 200);
                forward(o, 20 + 4 * level);
                stay_above(o);
            }
            continue;
        }
        d = dist2(dx, dz);
        switch (o->type) {
        case O_TURRET:
            turn_to(o, angle_to(dx, dz), 700);
            if (--o->timer <= 0) {
                reload(o, 34, 24);
                if (d < 7000 && !pl.dead)
                    enemy_shot(o, 260, d);
            }
            break;
        case O_NEST:
            tick_nest(o, dx, dz, d);
            break;
        case O_CRAWLER: {
            u16 ox = o->x, oz = o->z;
            forward(o, 14 + 2 * level);
            const cell_t *c = &cells[MIDX((u16)(o->x + mul14(300, sn(o->yaw))) >> CSHIFT,
                                          (u16)(o->z + mul14(300, cs(o->yaw))) >> CSHIFT)];
            if (c->kind != CK_FLAT || c->flags & CF_HIGH) {
                o->x = ox;
                o->z = oz;
                o->yaw += 1500;
            }
            if (--o->timer <= 0) {
                reload(o, 44, 40);
                if (d < 6000 && !pl.dead)
                    enemy_shot(o, 200, d);
            }
            break;
        }
        case O_FIGHTER:
            if (o->state) {             /* breaking away */
                o->state--;
                o->yaw += o->hp & 1 ? 250 : -250;
            } else {
                turn_to(o, angle_to(dx, dz), 420 + (level << 5));
                if (d < 900)
                    o->state = 50 - 3 * level;
            }
            forward(o, 52 + 5 * level);
            h = height(o->x, o->z) + 260;
            if (h < pl.y)
                h = pl.y;
            o->y += o->y < h ? 16 + level : o->y > h + 30 ? -12 - level : 0;
            stay_above(o);
            if (--o->timer <= 0) {
                o->timer = 24 - 2 * level + rndn(26 - 2 * level);
                if (!o->state && d < 6000 && !pl.dead &&
                    iabs((s16)(angle_to(dx, dz) - o->yaw)) < 3000)
                    enemy_shot(o, 0, d);
            }
            break;
        }
        /* into the player? */
        if (!pl.dead && iabs(dx) < 330 && iabs(dz) < 330) {
            s16 top = o->type == O_VAULT ? 700 : o->type <= O_CRAWLER || o->type == O_NEST ? 330 : 200;
            s16 low = o->type == O_FIGHTER || o->type == O_SNATCHER ? -200 : 0;
            if (pl.y < o->y + top && pl.y > o->y + low && pl.safe <= 0) {
                hurt(20);
                pl.safe = 20;
                pl.speed = -pl.speed / 2;
                snd_play(SFX_CRASH);
                hit(o, 2);
            }
        }
    }
}

static void tick_loose(void)
{
    s16 i, k;
    for (i = NSOLID; i < NOBJ; i++) {
        obj_t *o = &objs[i];
        if (o->type == O_NONE)
            continue;
        if (--o->timer < 0) {
            o->type = O_NONE;
            continue;
        }
        o->x += o->vx;
        o->y += o->vy;
        o->z += o->vz;
        if (o->type == O_FLASH)
            continue;
        if (o->type == O_SHARD) {
            o->vy -= 4;
            o->yaw += 3000;
            if (o->y < 0)
                o->type = O_NONE;
            continue;
        }
        if (o->y < height(o->x, o->z) || built_at(o->x, o->y, o->z, 0)) {
            obj_t *f;
            o->type = O_NONE;
            f = LOOSE(O_FLASH, o->x, o->y + 40, o->z);
            if (f)
                f->timer = 1;
            continue;
        }
        if (o->type == O_ESHOT) {
            if (!pl.dead && near_player(o, 170, 150)) {
                o->type = O_NONE;
                snd_play(SFX_HIT);
                hurt(8);
            }
            continue;
        }
        for (k = 0; k < nlive; k++) {
            obj_t *t = &objs[k];
            s16 r, y;
            if (!is_target(t))
                continue;
            r = t->type == O_VAULT ? 330 : 290;
            if (iabs((s16)(t->x - o->x)) > r || iabs((s16)(t->z - o->z)) > r)
                continue;
            y = o->y - t->y - middle(t);
            if (iabs(y) > (t->type == O_VAULT ? 400 : 260))
                continue;
            o->type = O_NONE;
            hit(t, 1);
            break;
        }
    }
}

/* ---- the player's turn */
static void crash(s16 high)
{
    static const char *const quips[][2] = {
        { "THAT WAS A MOUNTAIN.", "IT WAS THERE FIRST." },
        { "WHO GAVE YOU A LICENCE?", "I WANT TO TALK TO THEM." },
        { "THE GROUND IS THE HARD BIT", "AT THE BOTTOM." },
        { "SHALL I DRIVE?", "" },
        { "THAT ONE IS TOO HIGH.", "LOOK FOR A VALLEY." },
        { "GO UNDER IT OR OVER IT.", "NOT INTO IT." },
    };
    pl.speed = pl.speed < 0 ? 10 : -(pl.speed >> 1) - 10;
    snd_play(SFX_CRASH);
    if (pl.safe <= 0) {
        s16 q = high ? 3 + high : rndn(4);
        hud_say(quips[q][0], quips[q][1]);
        hurt(6);
        pl.safe = 15;
    }
}

/* Is the ship in the ground or in a structure? It started at x, y, z. */
static void collide(u16 x, u16 xf, s16 y, u16 z, u16 zf)
{
    s16 was = height(x, z), h = height(pl.x, pl.z);

    if (built_at(pl.x, pl.y, pl.z, 60)) {
        if (built_at(x, pl.y, z, 60)) { /* from above or below */
            pl.y = y;
            pl.vy = -pl.vy;
        }
        pl.x = x, pl.xf = xf, pl.z = z, pl.zf = zf;
        crash(2);
        h = was;
    }
    if (pl.y >= h + 60)
        return;
    if (h - was <= 5 && h + 60 <= CEILING) {
        pl.y = h + 60;                  /* gliding along */
        return;
    }
    if (h + 60 - pl.y < 100 && h + 60 <= CEILING) {
        pl.y = h + 60;                  /* a hill: thrown up */
        pl.vy = 34;
        crash(0);
        return;
    }
    /* A wall: along it, if that is possible, or back. */
    if (height(pl.x, z) + 60 <= pl.y)
        pl.z = z, pl.zf = zf;
    else if (height(x, pl.z) + 60 <= pl.y)
        pl.x = x, pl.xf = xf;
    else {
        s16 top = height(pl.x + mul14(1500, sn(pl.yaw)), pl.z + mul14(1500, cs(pl.yaw)));
        pl.x = x, pl.xf = xf, pl.z = z, pl.zf = zf;
        if (pl.y < was + 60)
            pl.y = was + 60;
        crash(top + 60 > CEILING ? 1 : 0);
        return;
    }
    pl.speed -= pl.speed >> 3;
    if (pl.safe <= 0) {
        snd_play(SFX_HIT);
        hurt(2);
        pl.safe = 8;
    }
}

static void tick_player(u16 in, u16 pressed)
{
    s16 want, y = pl.y;
    u16 x = pl.x, xf = pl.xf, z = pl.z, zf = pl.zf;
    u32 p;

    want = in & IN_LEFT ? -560 : in & IN_RIGHT ? 560 : 0;
    pl.rate += (want - pl.rate) / 4;
    pl.yaw += pl.rate;
    want = in & IN_UP ? -36 : in & IN_DOWN ? 36 : 0;
    pl.vy += (want - pl.vy) / 3;
    if (iabs(want - pl.vy) < 3)
        pl.vy = want;
    if (in & IN_FAST && pl.speed < SPEED_MAX)
        pl.speed += 2;
    if (in & IN_SLOW && pl.speed > -24)
        pl.speed -= 3;
    if (pl.speed < 0 && !(in & IN_SLOW))
        pl.speed++;

    p = (((u32)pl.x << 16) | pl.xf) + ((u32)smul16(sn(pl.yaw), pl.speed) << 2);
    pl.x = p >> 16;
    pl.xf = (u16)p;
    p = (((u32)pl.z << 16) | pl.zf) + ((u32)smul16(cs(pl.yaw), pl.speed) << 2);
    pl.z = p >> 16;
    pl.zf = (u16)p;
    pl.y += pl.vy;
    if (pl.y > CEILING)
        pl.y = CEILING;
    collide(x, xf, y, z, zf);

    if (pl.reload > 0)
        pl.reload--;
    if (in & IN_FIRE && !pl.reload) {
        shoot();
        pl.reload = 6;
    }
    if (pressed & IN_BOMB)
        smart_bomb();
}

s16 game_tick(u16 in, u16 pressed)
{
    s16 h, d;

    tickno++;
    if (pl.safe > 0)
        pl.safe--;
    if (pl.flash > 0)
        pl.flash--;
    if (pl.dead) {
        if (--pl.dead == 0) {
            if (--pl.lives <= 0)
                return R_DEAD;
            put_player();
            hud_say("A NEW SHIP. PLEASE", "BRING THIS ONE BACK.");
        }
    } else
        tick_player(in, pressed);
    tick_solids();
    tick_loose();
    hud_tick();
    snd_engine(pl.dead ? -1 : iabs(pl.speed));

    if (tickno == 10)
        hud_say("FETCH THE YELLOW PODS.", "MIND THE SCENERY.");
    if (pl.open && ++hint >= 700) {
        hint = 0;
        hud_say("FOLLOW THE ARROW TO THE", "PORTAL. IT IS NOT HARD.");
    }

    /* the camera follows, a little late */
    cam.yaw += (s16)(pl.yaw - cam.yaw) / 4;
    cam.x = pl.x - mul14(900, sn(cam.yaw));
    cam.z = pl.z - mul14(900, cs(cam.yaw));
    h = pl.y + 210;
    d = height(cam.x, cam.z) + 170;
    if (h < d)
        h = d;
    cam.y += (h - cam.y) / 2;
    if (cam.y < d)
        cam.y = d;
    /* above the ship, on a valley's side: look down at it */
    h = 62 + (pl.vy >> 1);
    d = cam.y - pl.y - 330;
    if (d > 0)
        h -= d > 1200 ? 240 : (d >> 3) + (d >> 4) + (d >> 6);
    cam.horizon += (h - cam.horizon) / 3;

    if (pl.open && !pl.dead && iabs((s16)(pl.x - (32 * CELL + 512))) < 380 &&
        iabs((s16)(pl.z - (32 * CELL + 512))) < 380 && pl.y < 1000) {
        add_score(200 + pl.shield);
        return R_CLEARED;
    }
    return R_PLAYING;
}

void game_draw(void)
{
    s16 m;
    palette_flash(pl.flash > 0);
    view_begin();
    draw_terrain();
    if (pl.open)
        draw_pointer(objs[0].x, 1000, objs[0].z, tickno);
    if (pl.dead)
        return;
    draw_shadow(pl.x, pl.z);
    if (pl.safe > 0 && (tickno & 2))    /* blinks while nothing can hurt it */
        return;
    m = pl.speed < 0 ? 0 : (s16)udiv32_16(umul16(pl.speed, 512), SPEED_MAX);
    if (m > 511)
        m = 511;
    draw_ship(pl.x, pl.y, pl.z, pl.yaw, pl.vy * 120, pl.rate * 11, m, tickno & 1);
    draw_sight(pl.x + mul14(3500, sn(pl.yaw)), pl.y, pl.z + mul14(3500, cs(pl.yaw)));
}

/* ------------------------------------------------------------------------
 * The demo's pilot. It finds its way with a flood over the cells it can fly
 * across, from all the pods it could have (or the portal) at once: every
 * cell then knows the way to the one that is nearest by that way. A part of
 * the flood is done each tick, as it takes the 68000 a while.
 */
static u8 way[MAPN * MAPN];             /* 0: not known, 1..4: go there, 5: here */
static u16 flood[MAPN * MAPN];
static s16 flood_get, flood_put, flood_for;     /* for: what it was made from */
static s16 stuck, avoid;
#define FLOOD_STEP 160

static void pilot_reset(void)
{
    flood_for = -1;
    stuck = avoid = 0;
}

static s16 way_x(s16 w) { return w == 1 ? 1 : w == 2 ? -1 : 0; }
static s16 way_z(s16 w) { return w == 3 ? 1 : w == 4 ? -1 : 0; }

static s16 wanted(const obj_t *o, s16 all)
{
    if (pl.open)
        return o->type == O_PORTAL;
    return (o->type == O_POD && !o->link) || o->type == O_VAULT ||
           (all && o->type == O_SNATCHER && o->link);
}

static void flood_start(s16 all)
{
    s16 i;
    u32 *p = (u32 *)(void *)way;
    for (i = 0; i < MAPN * MAPN / 4; i++)
        *p++ = 0;
    flood_get = flood_put = 0;
    for (i = 0; i < nlive; i++)
        if (wanted(&objs[i], all)) {
            s16 c = MIDX(objs[i].x >> CSHIFT, objs[i].z >> CSHIFT);
            if (!way[c]) {
                way[c] = 5;
                flood[flood_put++] = c;
            }
        }
}

static inline void flood_to(s16 d, u8 w)
{
    if (!way[d] && !(cells[d].flags & CF_HIGH)) {
        way[d] = w;
        flood[flood_put++] = d;
    }
}

/* on, until it has come to the ship */
static void flood_on(void)
{
    s16 n = FLOOD_STEP;
    if (way[MIDX(pl.x >> CSHIFT, pl.z >> CSHIFT)])
        return;
    while (n-- && flood_get < flood_put) {
        s16 c = flood[flood_get++];     /* who comes here by going w? */
        flood_to((c & ~MAPMASK) | ((c - 1) & MAPMASK), 1);
        flood_to((c & ~MAPMASK) | ((c + 1) & MAPMASK), 2);
        flood_to((c - MAPN) & (MAPN * MAPN - 1), 3);
        flood_to((c + MAPN) & (MAPN * MAPN - 1), 4);
    }
}

/* can it go from the ship to there in a straight line? */
static s16 clear_way(s16 dx, s16 dz)
{
    s16 i;
    for (i = 1; i <= 8; i++) {
        s16 x = pl.x + (s16)(smul16(dx, i) >> 3), z = pl.z + (s16)(smul16(dz, i) >> 3);
        if (cells[MIDX((u16)x >> CSHIFT, (u16)z >> CSHIFT)].flags & CF_HIGH)
            return 0;
    }
    return 1;
}

u16 autopilot(void)
{
    s16 i, best = 32767, dx, dz, d, a, h, k, ty, all = 1, sum = 0, direct;
    const obj_t *t = 0;
    u16 in = 0;

    if (pl.dead)
        return 0;
    for (i = 0; i < nlive; i++)        /* those that carry pods come last */
        if (wanted(&objs[i], 0)) {
            all = 0;
            break;
        }
    for (i = 0; i < nlive; i++) {
        const obj_t *o = &objs[i];
        if (!wanted(o, all))
            continue;
        sum += i + 1 + (o->type << 8);
        if (all)                        /* (this one moves) */
            sum += (o->x >> 12) + (o->z >> 12);
        d = dist2(o->x - pl.x, o->z - pl.z);
        if (d <= best) {        /* (dist2 ends at 32767) */
            best = d;
            t = o;
        }
    }
    if (!t)
        return 0;
    sum &= 0x7fff;
    if (sum != flood_for) {
        flood_for = sum;
        flood_start(all);
    }
    flood_on();

    dx = t->x - pl.x;
    dz = t->z - pl.z;
    d = dist2(dx, dz);
    direct = d < 3000 && clear_way(dx, dz);
    if (!direct) {                      /* some cells on along the way */
        s16 gx = pl.x >> CSHIFT, gz = pl.z >> CSHIFT, fx = 0, fz = 0, found = 0;
        if (!way[MIDX(gx, gz)]) {       /* off it: is there one next to this? */
            static const s8 by[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
                                         { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
            for (k = 1; k <= 3 && !found; k++)
                for (i = 0; i < 8; i++)
                    if (way[MIDX(gx + by[i][0] * k, gz + by[i][1] * k)]) {
                        fx = by[i][0] * k;
                        fz = by[i][1] * k;
                        found = 1;
                        break;
                    }
        } else
            for (i = 0; i < 5; i++) {
                s16 w = way[MIDX(gx + fx, gz + fz)], nx, nz;
                if (w == 5)
                    break;
                fx += way_x(w);
                fz += way_z(w);
                nx = (gx + fx) * CELL + CELL / 2 - pl.x;
                nz = (gz + fz) * CELL + CELL / 2 - pl.z;
                if (i && !clear_way(nx, nz))
                    break;
                dx = nx;
                dz = nz;
                found = 1;
            }
        if (found && !way[MIDX(gx, gz)]) {
            dx = (gx + fx) * CELL + CELL / 2 - pl.x;
            dz = (gz + fz) * CELL + CELL / 2 - pl.z;
        }
        if (!found)                     /* the flood is not here yet */
            dx = dz = 0;
    }
    a = dx | dz ? angle_to(dx, dz) - pl.yaw : 0;

    if (avoid > 0) {                    /* circling: fly straight for a while */
        avoid--;
        a = 0;
    } else if (direct && d < 2500 && iabs(a) > 5000) {
        if (++stuck > 60) {
            stuck = 0;
            avoid = 30;
        }
    }
    if (a > 700)
        in |= IN_RIGHT;
    else if (a < -700)
        in |= IN_LEFT;

    /* over what is ahead, down to the pod */
    h = 0;
    for (i = 0; i < 6; i++) {
        s16 r = 300 * i;
        if (i && direct && r > d)
            break;
        k = height(pl.x + mul14(r, sn(pl.yaw)), pl.z + mul14(r, cs(pl.yaw)));
        if (k > h && k < CEILING - 300)
            h = k;
    }
    ty = h + 260;
    if (direct && d < 2200) {
        if (t->type == O_VAULT)
            ty = 300;
        else if (t->type == O_PORTAL)
            ty = 400;
        else
            ty = t->y > h + 120 ? t->y : h + 120;
    }
    if (pl.y < ty - 40)
        in |= IN_DOWN;
    else if (pl.y > ty + 80)
        in |= IN_UP;

    k = !(dx | dz) ? 6 : iabs(a) > 6000 || (direct && d < 1500) ? 24 : iabs(a) > 2500 ? 40 : 80;
    if (pl.y < h + 60)
        k = 8;
    if (direct && t->type == O_VAULT && d < 1300)
        k = 0;
    if (pl.speed < k)
        in |= IN_FAST;
    else if (pl.speed > k + 4)
        in |= IN_SLOW;

    for (i = 1; i < nlive; i++) {
        const obj_t *o = &objs[i];
        s16 ex, ez;
        if (!is_target(o))
            continue;
        ex = o->x - pl.x;
        ez = o->z - pl.z;
        if (iabs(ex) < 5000 && iabs(ez) < 5000 &&
            iabs((s16)(angle_to(ex, ez) - pl.yaw)) < 1400)
            in |= IN_FIRE;
    }
    return in;
}
