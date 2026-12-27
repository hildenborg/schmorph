#include "common.h"
#include "sintab.h"

s16 sdiv(s32 a, s16 b)
{
#ifdef __m68k__
    __asm__("divs.w %1,%0" : "+d"(a) : "dm"(b));
    return (s16)a;
#else
    return (s16)(a / b);
#endif
}

u16 angle_to(s16 dx, s16 dz)
{
    u16 ax = iabs(dx), az = iabs(dz), a;
    s16 r;
    if (ax == 0 && az == 0)
        return 0;
    /* atan(r) = r (pi/4 + 0.273 (1 - r)), within a quarter of a degree */
    if (ax <= az) {
        r = (s16)udiv32_16((u32)ax << 14, az);
        a = mul14(r, 8192 + mul14(2847, 16384 - r));
    } else {
        r = (s16)udiv32_16((u32)az << 14, ax);
        a = 0x4000 - mul14(r, 8192 + mul14(2847, 16384 - r));
    }
    if (dz < 0)
        a = 0x8000 - a;
    return dx < 0 ? (u16)-a : a;
}

s16 dist2(s16 dx, s16 dz)
{
    u16 a = iabs(dx), b = iabs(dz), d;
    if (a < b) {
        u16 t = a;
        a = b;
        b = t;
    }
    d = a + (b >> 2) + (b >> 3);
    return d > 32767 ? 32767 : (s16)d;
}

u16 rnd_seed = 0x1993;

u16 rnd(void)
{
    u16 s = rnd_seed;
    s ^= s << 7;
    s ^= s >> 9;
    s ^= s << 8;
    return rnd_seed = s;
}

s16 rndn(s16 n)
{
    return (s16)(umul16(rnd(), n) >> 16);
}

void utoa5(char *s, u16 v, s16 digits)
{
    s[digits] = 0;
    while (digits > 0) {
        u16 q = udiv32_16(v, 10);
        s[--digits] = '0' + (v - (u16)umul16(q, 10));
        v = q;
    }
}
