/* Sound. Effects on the YM2149, one per channel, a step every VBL; channel
 * A has the engine when nothing else plays there. Explosions are samples if
 * there is DMA sound (STE). The title has a tune, which uses both. */
#include "common.h"
#include "samples.h"

typedef struct { u8 chan, prio, vol, decay, noise, len; u16 tone; s16 slide; } sfx_t;
/* decay: volume - 1 every so many VBLs; noise: 0 none, else period + 1 */
static const sfx_t sfx[NSFX] = {
    [SFX_SHOT]    = { 1, 1, 12, 1,  0, 12, 180,  28 },
    [SFX_ESHOT]   = { 1, 0, 10, 2,  0, 16, 700, -25 },
    [SFX_BOOM]    = { 2, 2, 15, 3, 20, 42,   0,   0 },
    [SFX_BIGBOOM] = { 2, 3, 15, 6, 31, 90,   0,   0 },
    [SFX_POD]     = { 1, 3, 14, 3,  0, 40, 480,  -9 },
    [SFX_HIT]     = { 2, 1, 13, 1,  8, 12,   0,   0 },
    [SFX_CRASH]   = { 2, 2, 15, 2, 28, 28,   0,   0 },
    [SFX_PORTAL]  = { 1, 4, 15, 6,  0, 90, 900,  -8 },
    [SFX_POWER]   = { 1, 3, 14, 3,  0, 40, 300,  -5 },
    [SFX_SELECT]  = { 1, 1, 12, 1,  0, 10, 240,   0 },
    [SFX_ALARM]   = { 1, 2, 13, 4,  0, 50, 400,   6 },
    [SFX_SPAWN]   = { 1, 2, 13, 3,  0, 36, 900, -20 },
};

static struct { const sfx_t *fx; s16 t, vol, tone; } ch[3];
static s16 engine = -1;
static volatile s16 music;
static u16 throb;
static volatile s16 hush;            /* the next VBL turns the volumes off */

static void ym(u8 reg, u8 v)
{
#ifdef __m68k__
    *(volatile u8 *)0xffff8800 = reg;
    *(volatile u8 *)0xffff8802 = v;
#else
    (void)reg;
    (void)v;
#endif
}

/* ------------------------------------------------------------------------
 * The STE's DMA sound: one sample at a time, the newest one that matters
 * as much. A machine without it gets by with the YM.
 */
static s16 dma, dma_left, dma_prio;     /* there is one; VBLs to go */

#ifdef __m68k__
extern const s8 samples[];              /* samples.s */
#define DMA(a) (*(volatile u8 *)(0xffff8900 + (a)))
static void dma_stop(void) { if (dma) DMA(1) = 0; }
static void dma_play(s16 n, s16 rate)   /* rate: 1: 12517 Hz, 2: 25033 Hz */
{
    u32 a = (u32)samples + sample_at[n], e = (u32)samples + sample_at[n + 1];
    DMA(1) = 0;
    DMA(3) = a >> 16;
    DMA(5) = a >> 8;
    DMA(7) = a;
    DMA(0xf) = e >> 16;
    DMA(0x11) = e >> 8;
    DMA(0x13) = e;
    DMA(0x21) = 0x80 | rate;            /* mono */
    DMA(1) = 1;                         /* once */
    dma_left = (s16)udiv32_16(sample_at[n + 1] - sample_at[n], rate == 1 ? 250 : 500) + 1;
}
#else
static void dma_stop(void) { }
static void dma_play(s16 n, s16 rate) { (void)n; (void)rate; }
#endif

void snd_init(s16 has_dma) { dma = has_dma; }

/* ------------------------------------------------------------------------
 * The title's tune: 64 bars in A minor at 125 beats a minute, two minutes.
 * Channel A has the bass, a plucked square wave; B chords
 * as fast arpeggios, or the lead's echo; C the lead. The drums are samples,
 * the hi-hats noise on B.
 *
 * A row is a sixteenth and takes 6 VBLs, a bar has 16, a section 4 bars.
 * Notes are semitones from A 220 Hz, as 0-9 a-z; '.': it goes on.
 */
#define ROWLEN 6
#define ECHO   (3 * ROWLEN)

/* the lead: a section each */
static const char *const leads[] = {
    0,
    "j..o..m.j..h..f." "h..f..h.e...c..." "f..k..j.h..f..h." "e..h..m.k..j..h.",
    "j..o..q.r..q..o." "m..j..m.o..m..j." "k..j..h.f..h..k." "j...n...q...n.j.",
    "o...m.k.h......." "m...k.h.e......." "j...m.j.f..h..j." "k..j..k.m..k..j.",
    "h..k..o.....m.k." "n..q..n.j..n..q." "o.........q.r.q." "o.......n.......",
    "o.......q......." "r.......o......." "m.......j......." "h.......m.......",
    "o.......r......." "w.......v......." "v.......q......." "n.......z.......",
    "fkorokfkorokfkor" "hmqtqmhmqtqmhmqt" "jorvrojorvrojorv" "vtrqrqomomjhjhfe",
    "korwrokorwrokorw" "mqtytqmqtytqmqty" "nqvzvqnqvzvqnqvz" "zvqnvqnjqnjenjeb",
};
/* the bass, a note for nearly every row. 0: the chord's root; 5, 7: its fifth
 * and seventh; o: an octave up; x: root, then its octave for the second half;
 * w: a dive from the octave down to the root */
static const char *const basses[] = {
    0, "0.0.o.0.w.0.o.5.", "0.0o0.0o0.0ow.5o", "00o00o0x00o05o7w", "0o0x0o50xo0o7oxw",
};
/* k, s: bass and snare drum; t, T: toms; c: crash; z: zap; S: the stab */
static const char *const drums[] = {
    "................", "k.......k.......", "k...s.....k.s...", "k...s..kk.k.s..k",
    "k...s..ksssstTtt", "c...s.....k.s...", "S..k....S..k..s.", "k...........z...",
    "c...............", "c...s..kk.k.s..k", "k..k..k.s.s.ssss",
};
enum { ARP_OFF, ARP_SOFT, ARP_BEAT, ARP_ECHO };
typedef struct {
    const char *chords;                 /* one a bar */
    u8 lead, bass, drum[4], arp, hats, up;      /* up: semitones */
} section_t;
static const section_t song[] = {
    { "aFCG", 0, 0, { 8, 0, 0, 7 },   ARP_SOFT, 1, 0 },
    { "aaFG", 0, 2, { 6, 6, 1, 10 },  ARP_BEAT, 1, 0 },
#define AGAIN 2                         /* from here on when it is over */
    { "aaFG", 1, 3, { 5, 2, 2, 2 },   ARP_BEAT, 1, 0 },
    { "aCFE", 2, 3, { 2, 2, 2, 4 },   ARP_BEAT, 1, 0 },
    { "aaFG", 1, 4, { 9, 3, 3, 3 },   ARP_BEAT, 2, 0 },
    { "aCFE", 2, 4, { 3, 3, 3, 4 },   ARP_BEAT, 2, 0 },
    { "dGCF", 3, 3, { 5, 2, 2, 2 },   ARP_BEAT, 2, 0 },
    { "dEaE", 4, 3, { 2, 2, 2, 10 },  ARP_BEAT, 2, 0 },
    { "aFCG", 5, 1, { 8, 0, 0, 0 },   ARP_SOFT, 0, 0 },
    { "aFEE", 6, 1, { 0, 1, 1, 10 },  ARP_SOFT, 1, 0 },
    { "FGaa", 7, 4, { 9, 3, 3, 4 },   ARP_ECHO, 2, 0 },
    { "FGEE", 8, 4, { 3, 3, 3, 10 },  ARP_ECHO, 2, 0 },
    { "aaFG", 1, 4, { 9, 3, 3, 3 },   ARP_BEAT, 2, 2 },
    { "aCFE", 2, 4, { 3, 3, 3, 4 },   ARP_BEAT, 2, 2 },
    { "dGCF", 3, 4, { 9, 3, 3, 3 },   ARP_BEAT, 2, 2 },
    { "FGEE", 8, 3, { 5, 2, 1, 10 },  ARP_BEAT, 1, 0 },
};
#define NSECTIONS ((s16)(sizeof(song) / sizeof(song[0])))

/* the chords: the bass' semitones from A 55 Hz, the arpeggio's from 220 Hz */
typedef struct { char name; s8 root, note[4]; } chord_t;
static const chord_t chords[] = {
    { 'a', 0, { 0, 3, 7, 12 } }, { 'C', 3, { -2, 3, 7, 10 } }, { 'd', 5, { 0, 5, 8, 12 } },
    { 'E', -5, { -1, 2, 7, 11 } }, { 'F', -4, { 0, 3, 8, 12 } }, { 'G', -2, { -2, 2, 5, 10 } },
};

static u16 period(s16 n)                /* semitones from A 27.5 Hz */
{
    static const u16 low[12] = { 4545, 4290, 4050, 3822, 3608, 3405, 3214, 3034, 2863, 2703,
                                 2551, 2408 };
    s16 oct = 0;
    while (n >= 12) {
        n -= 12;
        oct++;
    }
    return oct ? (u16)((low[n] >> (oct - 1)) + 1) >> 1 : low[n];
}

static struct {
    s16 sect, bar, row, sub;
    const section_t *s;
    const chord_t *c;
    u16 lead, bass;                     /* periods */
    s16 lead_age, bass_age, arp_age, drum_age, hat, note;
    char drum, how;                     /* the last drum; the bass note's letter */
    u16 echo[ECHO];                     /* periods, and the volumes above them */
    s16 echo_at;
} m;

static s16 semis(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }

static void drum_hit(char d)
{
    m.drum = d;
    m.drum_age = 0;
    if (!dma)
        return;
    switch (d) {
    case 'k': dma_play(SMP_KICK, 1); break;
    case 's': dma_play(SMP_SNARE, 2); break;
    case 't': dma_play(SMP_TOM, 1); break;
    case 'T': dma_play(SMP_TOM, 2); break;
    case 'c': dma_play(SMP_CRASH, 1); break;
    case 'z': dma_play(SMP_ZAP, 1); break;
    case 'S': dma_play(SMP_STAB, 1); break;
    }
}

static void music_row(void)
{
    char c;
    s16 at = (m.bar << 4) + m.row;
    if (m.row == 0) {
        const chord_t *k = chords;
        if (m.bar == 0)
            m.s = &song[m.sect];
        while (k->name != m.s->chords[m.bar])
            k++;
        m.c = k;
    }
    if (m.s->lead && (c = leads[m.s->lead][at]) != '.') {
        m.lead = period(36 + semis(c) + m.s->up);
        m.lead_age = 0;
    } else if (!m.s->lead)
        m.lead = 0;
    if (m.s->bass && (c = basses[m.s->bass][m.row]) != '.') {
        s16 n = 12 + m.c->root + m.s->up;
        if (c == 'o')
            n += 12;
        else if (c == '5')
            n += 7;
        else if (c == '7')
            n += m.c->name == 'C' || m.c->name == 'F' ? 11 : 10;
        m.how = c;
        m.bass = period(n);
        m.bass_age = 0;
    } else if (!m.s->bass)
        m.bass = 0;
    if ((c = drums[m.s->drum[m.bar]][m.row]) != '.')
        drum_hit(c);
    if (m.s->arp == ARP_SOFT ? !(m.row & 3) : (0x9292 << m.row) & 0x8000)
        m.arp_age = 0;                  /* 3 + 3 + 2 */
    m.hat = m.s->hats && (m.row & 3) == 2 ? 11 : m.s->hats > 1 ? 7 : 0;
}

static void music_tick(void)
{
    static const s8 vib[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    s16 mix = 0x3f, v;
    u16 p, e;

    if (m.sub == 0)
        music_row();

    /* A: the bass. A plain square wave, plucked: the volume falls after the
     * start of a note. How fast changes to and fro over two bars, from
     * short and dry to nearly held. */
    p = m.bass;
    v = 0;
    if (p) {
        static const u8 fall[8] = { 16, 14, 11, 8, 6, 8, 11, 14 };  /* 1/16 a VBL */
        s16 a = m.bass_age;
        if (m.how == 'x' && a >= ROWLEN / 2)
            p >>= 1;
        else if (m.how == 'w' && a < 8)
            p = (p >> 1) + ((p >> 4) * a);
        v = 14 - ((a * fall[((m.bar & 1) << 2) + (m.row >> 2)]) >> 4);
        if (v < 7)
            v = 7;
    }
    if (!dma && m.drum == 'k' && m.drum_age < 4) {
        p = 500 + (m.drum_age << 9);
        v = 15;
    }
    if (v > 0) {
        ym(0, p);
        ym(1, p >> 8);
        mix &= ~1;
    }
    ym(8, v > 0 ? v : 0);
    m.bass_age++;

    /* C: the lead */
    p = m.lead;
    v = 0;
    if (p) {
        s16 a = m.lead_age;
        v = a < 8 ? 14 - (a >> 1) : a < 40 ? 10 : a < 56 ? 9 - ((a - 40) >> 2) : 5;
        if (a > 14)
            p += vib[(a >> 1) & 7] * (p > 180 ? 2 : 1);
        ym(4, p);
        ym(5, p >> 8);
        mix &= ~4;
        m.lead_age++;
    }
    ym(10, v);
    e = m.echo[m.echo_at];
    m.echo[m.echo_at] = p | v << 12;
    if (++m.echo_at == ECHO)
        m.echo_at = 0;

    /* B: the chords or the echo, and the hats in between */
    if (m.s->arp == ARP_ECHO) {
        p = e & 0xfff;
        v = (e >> 12) - 4;
    } else {
        p = period(36 + m.c->note[m.note & 3] + m.s->up);
        v = m.s->arp == ARP_SOFT ? 10 - (m.arp_age >> 2) : 12 - (m.arp_age >> 1);
        m.note++;
    }
    m.arp_age++;
    if (!dma && (m.drum == 's' || m.drum == 'c') && m.drum_age < 6) {
        ym(6, 9);
        mix &= ~16;
        v = 14 - m.drum_age;
    } else if (m.hat && m.sub < 2) {
        ym(6, 1);
        mix &= ~16;
        v = m.hat - (m.sub << 1);
    } else if (v > 0 && p) {
        ym(2, p);
        ym(3, p >> 8);
        mix &= ~2;
    } else
        v = 0;
    ym(9, v);
    ym(7, 0xc0 | mix);
    if (m.drum_age < 100)
        m.drum_age++;

    if (++m.sub == ROWLEN) {
        m.sub = 0;
        if (++m.row == 16) {
            m.row = 0;
            if (++m.bar == 4) {
                m.bar = 0;
                if (++m.sect == NSECTIONS)
                    m.sect = AGAIN;
            }
        }
    }
}

static void music_start(void)
{
    s16 i;
    m.sect = m.bar = m.row = m.sub = 0;
    m.lead = m.bass = 0;
    m.lead_age = m.bass_age = m.arp_age = m.drum_age = m.note = m.echo_at = 0;
    m.drum = '.';
    for (i = 0; i < ECHO; i++)
        m.echo[i] = 0;
}

void snd_tick(void)
{
    s16 i, mix = 0x3f;
    if (hush) {
        hush = 0;
        for (i = 8; i < 11; i++)
            ym(i, 0);
    }
    if (dma_left > 0)
        dma_left--;
    if (music) {
        music_tick();
        return;
    }
    for (i = 0; i < 3; i++) {
        const sfx_t *f = ch[i].fx;
        if (!f)
            continue;
        if (f->tone) {
            ym(2 * i, ch[i].tone);
            ym(2 * i + 1, ch[i].tone >> 8);
            mix &= ~(1 << i);
            ch[i].tone += f->slide;
            if (ch[i].tone < 20)
                ch[i].tone = f->tone;
            else if (ch[i].tone > 4000)
                ch[i].tone = 4000;
        }
        if (f->noise) {
            ym(6, f->noise);
            mix &= ~(8 << i);
        }
        ym(8 + i, ch[i].vol);
        if (++ch[i].t >= f->len) {
            ch[i].fx = 0;
            ym(8 + i, 0);
        } else if (ch[i].vol > 0 && udiv32_16(ch[i].t, f->decay) * f->decay == ch[i].t)
            ch[i].vol--;
    }
    if (!ch[0].fx) {
        if (engine >= 0) {
            u16 p = 2300 - (engine << 4) + ((throb++ & 2) << 3);
            ym(0, p);
            ym(1, p >> 8);
            ym(8, 7 + (engine >> 5));
            mix &= ~1;
        } else
            ym(8, 0);
    }
    ym(7, 0xc0 | mix);
}

void snd_play(s16 fx)
{
    static const s8 sample[NSFX] = {    /* + 1 */
        [SFX_BOOM] = SMP_BOOM + 1, [SFX_BIGBOOM] = SMP_BIGBOOM + 1,
        [SFX_CRASH] = SMP_CLANG + 1, [SFX_PORTAL] = SMP_WARP + 1,
        [SFX_SPAWN] = SMP_ZAP + 1,
    };
    const sfx_t *f = &sfx[fx];
    s16 c = f->chan;
    if (dma && sample[fx]) {
        if (dma_left <= 0 || f->prio >= dma_prio) {
            dma_prio = f->prio;
            dma_play(sample[fx] - 1, 1);
        }
        if (fx != SFX_PORTAL)           /* that one has a tone as well */
            return;
    }
    if (ch[c].fx && ch[c].fx->prio > f->prio)
        return;
    ch[c].fx = 0;                       /* the VBL leaves it alone now */
    __asm__ volatile ("" ::: "memory");
    ch[c].t = 0;
    ch[c].vol = f->vol;
    ch[c].tone = f->tone;
    __asm__ volatile ("" ::: "memory");
    ch[c].fx = f;
}

void snd_engine(s16 speed) { engine = speed; }
void snd_music(s16 on)
{
    if (on && !music)
        music_start();
    if (!on && music) {
        dma_stop();
        hush = 1;
    }
    music = on;
}

void snd_quiet(void)
{
    engine = -1;
    snd_music(0);
    ch[0].fx = ch[1].fx = ch[2].fx = 0;
    hush = 1;
}

/* at once; not while snd_tick() runs from the VBL */
void snd_off(void)
{
    ym(8, 0);
    ym(9, 0);
    ym(10, 0);
    ym(7, 0xff);
    dma_stop();
}
