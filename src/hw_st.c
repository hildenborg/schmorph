/* The STE: interrupts, screens, palette, input.
 *
 * The game runs in supervisor mode with its own VBL and keyboard (ACIA)
 * interrupts; TOS only keeps its 200 Hz timer. Three screens, so that the
 * drawing never waits for the VBL: one is shown, one may be waiting for
 * the next VBL, one is drawn on.
 *
 * The joystick is asked for in every VBL ($16) and not left to report by
 * itself: a long blit in hog mode can make the CPU miss a byte from the
 * keyboard, and this way a lost one is made up for 20 ms later. Keys can't
 * be asked for, so when a byte got lost they all count as released.
 */
#include <stdlib.h>
#include <tos.h>
#include "common.h"

#define R8(a)  (*(volatile u8 *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define R32(a) (*(volatile u32 *)(a))
#define PALETTE ((volatile u16 *)0xffff8240)
#define FPALETTE ((volatile u32 *)0xffff9800)

u16 *screen;
volatile u16 vbls;

static u16 *scr[3];
static u16 *volatile shown, *volatile waiting;
static const u16 *volatile newpal;
static void *mem;

static volatile u8 keys[128];
static volatile u8 joy;
static u8 pads;                         /* the STE's extra joystick ports */
static u8 inverted, inv_was;

static struct {
    void *ssp, *phys, *log;
    short rez;
    u16 pal[16];
    u32 vbl, acia;
    short mode;                         /* the Falcon's; its own palette */
    u32 fpal[256];
} old;

static void __attribute__((interrupt)) vbl_irq(void)
{
    if (waiting) {
        u32 a = (u32)waiting;
        R8(0xffff8201) = a >> 16;
        R8(0xffff8203) = a >> 8;
        shown = waiting;
        waiting = 0;
    }
    if (newpal) {
        const u16 *p = newpal;
        s16 i;
        for (i = 0; i < 16; i++)
            PALETTE[i] = p[i];
        newpal = 0;
    }
    vbls++;
    if (R8(0xfffffc00) & 2)
        R8(0xfffffc02) = 0x16;          /* where is the joystick? */
    snd_tick();
}

static void __attribute__((interrupt)) acia_irq(void)
{
    static u8 skip, want;
    do {
        u8 st = R8(0xfffffc00);
        if (st & 0x21) {
            u8 b = R8(0xfffffc02);
            if (st & 0x20) {            /* one got lost */
                s16 i;
                for (i = 0; i < 128; i++)
                    keys[i] = 0;
                skip = 0;
            } else if (skip) {
                skip--;
                if (want && !skip)
                    joy = b;            /* the last byte is port 1 */
            } else if (b >= 0xf6) {     /* a packet */
                static const u8 len[10] = { 7, 5, 2, 2, 2, 2, 6, 2, 1, 1 };
                skip = len[b - 0xf6];
                want = b == 0xfd || b == 0xff;
            } else
                keys[b & 0x7f] = !(b & 0x80);
        }
        if (R8(0xfffffc04) & 0x21)      /* MIDI: nobody listens */
            (void)R8(0xfffffc06);
    } while (!(R8(0xfffffa01) & 0x10));
    R8(0xfffffa11) = (u8)~0x40;
}

static void ikbd(u8 c)
{
    while (!(R8(0xfffffc00) & 2))
        ;
    R8(0xfffffc02) = c;
}

static u16 irq_off(void)
{
    u16 sr;
    __asm__ volatile ("move.w %%sr,%0\n\tmove.w #0x2700,%%sr" : "=d"(sr));
    return sr;
}
static void irq_set(u16 sr) { __asm__ volatile ("move.w %0,%%sr" : : "d"(sr) : "cc"); }

/* Back from Super(0), with what that gave. Not by Super(ssp): TOS writes
 * where the user's stack pointer was then, and by now that can be in the
 * middle of what is in use. */
static void user_mode(void *ssp)
{
    void *t;
    __asm__ volatile ("move.l %%sp,%0\n\tmove.l %0,%%usp\n\tmove.l %1,%%sp\n\t"
                      "andi.w #0xdfff,%%sr"
                      : "=&a"(t) : "a"(ssp) : "cc", "memory");
}

enum { M_ST, M_STE, M_TT, M_FALCON };
static s16 machine;
static s16 find_machine(void)           /* (in supervisor mode) */
{
    const u32 *c = *(const u32 *const *)0x5a0;
    if (c)
        for (; c[0]; c += 2)
            if (c[0] == 0x5f4d4348)     /* _MCH */
                return c[1] >> 16;
    return M_ST;
}

/* On a Falcon Getrez() can be 2 in colour as well (EmuTOS): there the
 * monitor is asked for instead. */
static s16 is_mono(void)
{
    if (machine == M_FALCON)
        return (R8(0xffff8006) & 0xc0) == 0;
    return Getrez() == 2;
}

/* Setscreen() with the Falcon's mode: TOS' text output follows it, which
 * it does not after Vsetmode(). */
static void falcon_screen(void *log, void *phys, s16 mode)
{
    __asm__ volatile ("move.w %2,-(%%sp)\n\tmove.w #3,-(%%sp)\n\t"
                      "move.l %1,-(%%sp)\n\tmove.l %0,-(%%sp)\n\t"
                      "move.w #5,-(%%sp)\n\ttrap #14\n\tlea 14(%%sp),%%sp"
                      : : "a"(log), "a"(phys), "d"(mode)
                      : "d0", "d1", "d2", "a0", "a1", "a2", "cc", "memory");
}

int hw_init(void)
{
    s16 i;
    u16 sr;

    s16 mono, blitter = Blitmode(-1) & 2;
    void *ssp = (void *)Super(0);
    machine = find_machine();
    mono = is_mono();
    user_mode(ssp);
    if (mono || !blitter) {
        Cconws(mono ? "Schmorph needs a colour monitor.\r\n"
                    : "Schmorph needs a blitter (STE, Mega ST, Falcon).\r\n");
        Cnecin();
        return 0;
    }
    mem = malloc(3 * 32000L + 256);
    if (!mem) {
        Cconws("Not enough memory.\r\n");
        Cnecin();
        return 0;
    }
    Cconws("\033E Schmorph\r\n\n Unfolding the ship...\r\n");
    for (i = 0; i < 3; i++)
        scr[i] = (u16 *)(((u32)mem + 255) & ~255UL) + 16000L * i;
    for (i = 0; i < 3; i++) {
        s16 k;
        u32 *p = (u32 *)scr[i];
        for (k = 0; k < 8000; k++)
            *p++ = 0;
    }

    old.phys = Physbase();
    old.log = Logbase();
    old.rez = Getrez();
    old.ssp = (void *)Super(0);
    for (i = 0; i < 16; i++)
        old.pal[i] = PALETTE[i];
    if (machine == M_FALCON) {
        old.mode = Vsetmode(-1);
        for (i = 0; i < 256; i++)
            old.fpal[i] = FPALETTE[i];
    }
    pads = machine == M_STE || machine == M_FALCON;
    snd_init(pads);
    Setscreen(scr[0], scr[0], 0);
    Vsync();

    shown = scr[0];
    waiting = 0;
    screen = scr[1];
    ikbd(0x12);                         /* no mouse */
    ikbd(0x15);                         /* the joystick only when asked */
    sr = irq_off();
    old.vbl = R32(0x70);
    old.acia = R32(0x118);
    R32(0x70) = (u32)vbl_irq;
    R32(0x118) = (u32)acia_irq;
    irq_set(sr);
    return 1;
}

void hw_exit(void)
{
    s16 i;
    u16 sr = irq_off();
    R32(0x70) = old.vbl;
    snd_off();
    irq_set(sr);
    Vsync();                            /* the last answers about the joystick: */
    Vsync();                            /* TOS would take them for keys */
    sr = irq_off();
    R32(0x118) = old.acia;
    irq_set(sr);
    ikbd(0x08);                         /* the mouse again */
    ikbd(0x14);
    Vsync();
    if (machine == M_FALCON) {
        falcon_screen(old.log, old.phys, old.mode);
        Vsync();
        for (i = 0; i < 256; i++)
            FPALETTE[i] = old.fpal[i];
    } else
        Setscreen(old.log, old.phys, old.rez);
    for (i = 0; i < 16; i++)
        PALETTE[i] = old.pal[i];
    user_mode(old.ssp);
    free(mem);
}

void hw_flip(void)
{
    s16 i;
    while (waiting)                     /* the last one is not shown yet */
        ;
    waiting = screen;
    /* neither shown nor waiting. If the VBL comes in between, `shown` is
     * the new one: the old one is free then too, but this one is as well */
    for (i = 0; i < 3; i++)
        if (scr[i] != screen && scr[i] != shown) {
            screen = scr[i];
            break;
        }
}

void hw_palette(const u16 *p) { newpal = p; }

u16 hw_input(void)
{
    u16 in = joy & 0x0f;
    const volatile u8 *k = keys;

    if (joy & 0x80)
        in |= IN_FIRE;
    if (k[0x48]) in |= IN_UP;
    if (k[0x50]) in |= IN_DOWN;
    if (k[0x4b]) in |= IN_LEFT;
    if (k[0x4d]) in |= IN_RIGHT;
    if (k[0x39]) in |= IN_FIRE;
    if (k[0x2a] || k[0x1e]) in |= IN_FAST;
    if (k[0x1d] || k[0x2c]) in |= IN_SLOW;
    if (k[0x38] || k[0x30]) in |= IN_BOMB;
    if (k[0x19]) in |= IN_PAUSE;
    if (k[0x01]) in |= IN_QUIT;

    if (pads) {                         /* a Jaguar pad in port A */
        u16 v, b;
        R16(0xffff9202) = 0xfffe;
        v = ~R16(0xffff9202) >> 8;
        b = ~R16(0xffff9200);
        in |= v & 0x0f;
        if (b & 2) in |= IN_FAST;       /* A */
        if (b & 1) in |= IN_PAUSE;
        R16(0xffff9202) = 0xfffd;
        if (~R16(0xffff9200) & 2) in |= IN_FIRE;        /* B */
        R16(0xffff9202) = 0xfffb;
        if (~R16(0xffff9200) & 2) in |= IN_SLOW;        /* C */
        R16(0xffff9202) = 0xfff7;
        if (~R16(0xffff9200) & 2) in |= IN_BOMB;        /* Option */
        R16(0xffff9202) = 0xffff;
    }

    if (k[0x17] && !inv_was)            /* I: up is up, or up is down */
        inverted ^= 1;
    inv_was = k[0x17];
    if (inverted && (in & (IN_UP | IN_DOWN)))
        in ^= IN_UP | IN_DOWN;
    return in;
}

/* A plane at a time, and at most 80 rows: 0.8 ms, so that no byte from
 * the keyboard gets lost while the blitter has the bus. */
void hw_fill_rows(s16 y0, s16 y1, s16 colour)
{
    s16 k, n;
    u16 *p = screen + umul16(y0, 80);
    R32(0xffff8a28) = 0xffffffff;       /* the end masks */
    R16(0xffff8a2c) = 0xffff;
    R16(0xffff8a2e) = 8;                /* X and Y increments */
    R16(0xffff8a30) = 8;
    R16(0xffff8a36) = 20;
    for (; (n = y1 - y0) > 0; y0 += n) {
        s16 c = colour;
        if (n > 80)
            n = 80;
        for (k = 0; k < 4; k++, c >>= 1) {
            R32(0xffff8a32) = (u32)(p + k);
            R16(0xffff8a38) = n;
            R16(0xffff8a3a) = c & 1 ? 0x000f : 0x0000;
            R8(0xffff8a3d) = 0;
            R8(0xffff8a3c) = 0xc0;      /* go, hog */
        }
        p += umul16(n, 80);
    }
}

#ifdef BENCH
void bench_report(s16 planet, u16 frames, u16 vbl)
{
    char s[40] = "BENCH 0 frames 00000 vbls 00000\r\n";
    s[6] += planet;
    utoa5(s + 15, frames, 5);
    s[20] = ' ';
    utoa5(s + 26, vbl, 5);
    s[31] = '\r';
    Cconws(s);
}
#endif

#ifdef ROUTE
void __attribute__((noinline)) route_shown(void) { __asm__ volatile (""); }
void route_report(u16 frames, u16 vbl, u16 t200)
{
    static char s[] = "00000 frames in 00000 VBLs at 00 Hz:\r\n00.00 a second\r\n";
    u16 hz = udiv32_16(umul16(vbl, 200) + (t200 >> 1), t200);
    u16 r = udiv32_16(umul16(frames, 20000), t200), whole = udiv32_16(r, 100);
    utoa5(s, frames, 5);
    s[5] = ' ';
    utoa5(s + 16, vbl, 5);
    s[21] = ' ';
    utoa5(s + 30, hz, 2);
    s[32] = ' ';
    utoa5(s + 38, whole, 2);
    s[40] = '.';
    utoa5(s + 41, r - 100 * whole, 2);
    s[43] = ' ';
    Cconws(s);
    route_shown();
    Cnecin();
}
#endif
