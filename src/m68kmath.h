/* Small 16-bit arithmetic helpers.
 *
 * The 68000 only has 16x16->32 multiply and 32/16->16 divide. Writing these
 * as inline asm keeps gcc from calling 32-bit libgcc routines. On the host
 * (unit tests) plain C is used.
 */
#ifndef M68KMATH_H
#define M68KMATH_H

#include <stdint.h>

static inline uint32_t umul16(uint16_t a, uint16_t b)
{
#ifdef __m68k__
    uint32_t r = a;
    __asm__("mulu.w %1,%0" : "+d"(r) : "dm"(b));
    return r;
#else
    return (uint32_t)a * b;
#endif
}

static inline int32_t smul16(int16_t a, int16_t b)
{
#ifdef __m68k__
    int32_t r = a;
    __asm__("muls.w %1,%0" : "+d"(r) : "dm"(b));
    return r;
#else
    return (int32_t)a * b;
#endif
}

/* Quotient must fit in 16 bits. */
static inline uint16_t udiv32_16(uint32_t a, uint16_t b)
{
#ifdef __m68k__
    __asm__("divu.w %1,%0" : "+d"(a) : "dm"(b));
    return (uint16_t)a;
#else
    return (uint16_t)(a / b);
#endif
}

#endif
