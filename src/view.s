| void view_line(vtx_t *v, const s16 *h, s16 i, s16 step, s16 mask, s16 n,
|                const line_t *l)
|
| Transforms and projects a line of the terrain's corners; view_line() in
| render.c is the same in C. h[i] is the height of the first corner, i goes
| on by step under mask (all in bytes here), n is the number of corners - 1.
| A corner before the near plane gets no screen position.
|
| vtx_t: x, y, z, sx, sy. line_t: x, z, dx, dz, camera y, horizon.

        .equ    ZNEAR, 400
        .equ    MIDDLE, 160

        .text
        .globl  view_line
view_line:
        movem.l d2-d7/a2-a6,-(sp)       | 44 bytes + 4
        movem.l 48(sp),a0-a1            | v, h
        move.l  56(sp),d5               | i (the caller's words are longs)
        add.w   d5,d5
        move.l  60(sp),d0
        add.w   d0,d0
        move.w  d0,a3                   | step
        move.l  64(sp),d7
        add.w   d7,d7                   | mask
        move.l  68(sp),d6               | n
        move.l  72(sp),a6
        movem.w (a6),d0-d3/a4-a5        | x z dx dz, camera y, horizon
        lea     view_rcp,a2
        swap    d6
        move.w  d7,d6
        swap    d6                      | the mask in d6's high word
.Lvl:
        move.w  d0,(a0)+                | x
        move.w  a4,d4
        sub.w   (a1,d5.w),d4
        move.w  d4,(a0)+                | y
        move.w  d1,(a0)+                | z
        cmp.w   #ZNEAR,d1
        jblt    .Lvnear
        move.w  d1,d7
        lsr.w   #1,d7
        and.w   #-2,d7
        move.w  (a2,d7.w),d7            | 65536 * FOCAL / z
        muls    d7,d4
        swap    d4
        add.w   a5,d4
        muls    d0,d7
        swap    d7
        add.w   #MIDDLE,d7
        move.w  d7,(a0)+                | sx
        move.w  d4,(a0)+                | sy
.Lvnext:
        add.w   d2,d0
        add.w   d3,d1
        add.w   a3,d5
        move.l  d6,d7
        swap    d7
        and.w   d7,d5
        dbra    d6,.Lvl
        movem.l (sp)+,d2-d7/a2-a6
        rts
.Lvnear:
        addq.l  #4,a0
        jbra    .Lvnext
