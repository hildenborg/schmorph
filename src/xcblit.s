| xcblit.s: the polygon of xope.c (the C port of Xope 2.01) in 68000
| assembler on the STE / Mega ST blitter. Supervisor mode. GNU as, Motorola
| syntax, --register-prefix-optional.
|
|   int xc_draw(int16_t *block)
|       Any polygon ($AD0): the back side test (facing of xope.c), then the
|       polygon from the block's vertices: as they are without clipping
|       ($1456), or, with clipping wanted and every vertex inside the
|       limits, without the repeated ones ($141A; the clipping passes would
|       only turn the list round). With a vertex outside xope.c clips
|       (xc_clipped) and comes back with the list (xcb_poly).
|   int xc_draw3(int16_t *block), xc_draw4(int16_t *block)
|       The triangle and the quadrangle, not clipped ($962, $A0A): the small
|       ones. xope.c has the others (xc_tri, xc_quad).
|   void xcb_poly(const xcb_poly_t *p)
|       The polygon from a vertex list.
|   int xcb_facing(const int16_t *d, const int16_t *la, const int16_t *se,
|                  const uint16_t *rcp)
|       The back side test alone, for xope.c.
|   void xcb_init(const xcb_poly_t *p)
|       xope.c's tables and limits (once).
|
| A polygon of up to SCAN_H rows and SCAN_W pixels across is filled row by
| row by the CPU (.Lscan, below the bands), unless bit 4 of its pocom says
| not to: that costs more per row than the blitter does, but next to
| nothing per edge. The others are drawn from Xope's tables on the blitter:
| the colour's plane plan and screen offset (draw_list of xope.c), the top
| vertex (draw_vertices), the edges from the tables (edge_setup; the row
| pattern of a shallow edge: exact_pattern), the walk down the two sides
| (side_next) and the bands. xope.c does the rest (the clipping, the plane
| groups of the colours) and is the software model of the same pixels,
| which the host tests run.
|
| A band is the rows until a side's column or edge ends (n = the smallest
| of the four counts). Its pixels are those of Xope's blits, drawn with
| fewer:
|
| Short bands (n <= ROWMAX): one blit per row for the left edge, the middle
| and the right edge of all planes. HOP 1 (halftone) with op 3 writes the
| halftone word; the planes are the Y direction (Y count = planes, DYINC =
| 2 - 8 * (words - 1)) and the halftone RAM holds the planes' values: lines
| 0..3 when the line counter goes up (DYINC > 0: one word), 0, 15, 14, 13
| when it goes down (DYINC < 0: the counter follows the sign of DYINC). X
| count = the words from the left word to the right one, ENDMASK1 = the
| left mask, ENDMASK3 = ~the right mask (one word: ENDMASK1 = both). Nothing
| is read but the edge words (read-modify-write for the endmasks); the words
| between are written. Xope does 12 blits per band (4 planes).
|
| Long bands: as Xope, the middle per plane (no source, op 15 / 0), then the
| left masks and the right ones per plane group (planes with the same value
| and equal spacing: X count = planes, source X increment 0, one mask for
| all): S|D or ~S&D for the left masks, ~S|D or S&D for the right. Both sides
| in one word: left & ~right by the CPU into a buffer, then the buffer per
| group.
|
| Register use: a2/a3 the left side's screen word and mask, d2/d3 its
| counts (rows left in the column, in the edge); a4/a5, d4/d5 the right
| side's; d6 the band's rows; a6 the variables (V). The sides' other state
| is in Lside / Rside (side_t of xope.c). A side's edge is set up into its
| registers (EDGE_SETUP) while the other side's stay live.

        .equ    SXINC,    0xffff8a20
        .equ    SYINC,    0xffff8a22
        .equ    SADDR,    0xffff8a24
        .equ    EMASK1,   0xffff8a28
        .equ    EMASK2,   0xffff8a2a
        .equ    EMASK3,   0xffff8a2c
        .equ    DXINC,    0xffff8a2e
        .equ    DYINC,    0xffff8a30
        .equ    DADDR,    0xffff8a32
        .equ    XCOUNT,   0xffff8a36         | reloaded after every line: it
        .equ    YCOUNT,   0xffff8a38         | stays, YCOUNT ends at 0
        .equ    HOP,      0xffff8a3a
        .equ    CTRL,     0xffff8a3c
        .equ    SKEW,     0xffff8a3d
        .equ    HALFTONE, 0xffff8a00
        .equ    GO,       0xc0               | busy + hog: the CPU waits

        .ifndef SCAN_H
        .equ    SCAN_H,   64                 | polygons of up to this many rows
        .endif                               | and pixels across are filled
        .ifndef SCAN_W                       | row by row by the CPU (as in
        .equ    SCAN_W,   64                 | xope.c)
        .endif
        .equ    RCP_MAX,  64                 | edges the table's steps are exact for
        .ifndef ROWMAX
        .equ    ROWMAX,   12                 | bands of up to this many rows
        .endif                               | are drawn per row

        .ifdef  XC_EXACT                    | (as --defsym XC_EXACT=1: every
        .equ    EXACT,    1                 | edge the exact line, .Lbig)
        .else
        .equ    EXACT,    0
        .endif

| side_t (xope.c)
        .equ    S_A,      0                  | screen word, plane 0
        .equ    S_M,      4                  | mask of the row
        .equ    S_C,      8                  | rows left in the column
        .equ    S_E,      10                 | rows left in the edge
        .equ    S_PAT,    12
        .equ    S_STEP,   16
        .equ    S_SRUN,   18
        .equ    S_LRUN,   22
        .equ    S_SIZE,   26
| desc_t
        .equ    D_COUNT,  0
        .equ    D_M,      2
| step_t
        .equ    ST_PAT,   0
        .equ    ST_RS,    4                  | rows of the short run, per set
        .equ    ST_RL,    12                 | of the long run
        .equ    ST_SIZE,  24
| xcb_plan_t
        .equ    P_NPLANES, 0
        .equ    P_NPL1,   2
        .equ    P_SET,    4
        .equ    P_MIDHOP, 12
        .equ    P_NGRP1,  20
        .equ    P_G,      22                 | xcb_group_t: DXINC, DYINC,
                                             | doff, XCOUNT, hopl, hopr
| xcb_poly_t
        .equ    X_BLOCK,  0
        .equ    X_V,      4
        .equ    X_N,      8
        .equ    X_STRIDE, 10
        .equ    X_TOP,    12
        .equ    X_FLIP,   14
        .equ    X_SCRPTR, 20
        .equ    X_PLANS,  24
        .equ    X_PACKED, 28                 | packed, t200, t320, shallow,
                                             | steep, desc: as in V
        .equ    X_RCP,    52
        .equ    X_CLIP,   56
        .equ    NGROUPS,  217
        .equ    DESC_SET, 217*96             | bytes of a set of desc_t rows
        .equ    P_SETR,   58                 | the values of planes 3, 2, 1
        .equ    P_SIZE,   64

        .text
        .globl  xc_draw, xc_draw3, xc_draw4, xcb_poly, xcb_facing, xcb_init

| NEXT_COLUMN side, A, M, C: the side's next column: the pattern bit picks
| the long or the short run.        uses d0, a1
        .macro  NEXT_COLUMN side, A, M, C
        move.l  \side+S_PAT-V(a6),d0
        add.l   d0,d0
        jbcs    1f                      | (a move would clear the carry)
        move.l  d0,\side+S_PAT-V(a6)
        move.l  \side+S_SRUN-V(a6),a1
        jbra    2f
1:      move.l  d0,\side+S_PAT-V(a6)
        move.l  \side+S_LRUN-V(a6),a1
2:      move.w  D_COUNT(a1),\C
        move.l  D_M(a1),\M
        add.w   \side+S_STEP-V(a6),\A
        .endm

| EDGE_SETUP side, A, M, C, E: the edge from d0 (x, y) to d1 of the side
| (its struct, its registers: screen word, mask, counts) ($6110 left, $620E
| right; edge_setup of xope.c). Writes the
| registers and S_PAT, S_STEP, S_SRUN, S_LRUN. d0 = 0 after a horizontal
| edge. The other side's registers stay; d6, d7, a0, a1 are used.
        .macro  EDGE_SETUP side, A, M, C, E
        move.w  d1,\E
        sub.w   d0,\E                   | dy
        move.w  d0,\C                   | y0
        swap    d0
        swap    d1
        moveq   #8,d6                   | step: the next column
        moveq   #0,d7                   | set: 1 going left
        sub.w   d0,d1                   | dx; d0 = x0 = xa
        jbge    1f
        neg.w   d1
        moveq   #-8,d6
        moveq   #1,d7
        jbra    2f
1:      addq.w  #1,d0                   | an edge starts one pixel further
                                        | right going down-right ($6224:
                                        | Xope's right edges only)
2:      move.w  d6,\side+S_STEP-V(a6)
        add.w   \C,\C                   | the screen word: y0 * 160 +
        move.w  (a6,\C\().w),\C          | (xa >> 4) * 8
        move.w  d0,d6
        lsr.w   #4,d6
        lsl.w   #3,d6
        add.w   d6,\C
        move.l  scr-V(a6),\A
        add.w   \C,\A
        tst.w   \E
        jbeq    9f                      | horizontal
        | the step: steep[dx * 200 / (dy + 1)] or shallow[dy * 320 /
        | (dx + 1)]; t200, t320 hold 200 * 128 / (i + 1), the index is the
        | product's low word >> 7
        cmp.w   d1,\E
        jbls    3f                      | dy <= dx: shallow
        move.w  \E,d6
        add.w   d6,d6
        move.l  t200p-V(a6),a1
        move.w  d1,\C
        mulu.w  (a1,d6.w),\C
        move.l  steepp-V(a6),a1
        jbra    4f
3:      move.w  d1,d6
        add.w   d6,d6
        move.l  t320p-V(a6),a1
        move.w  \E,\C
        mulu.w  (a1,d6.w),\C
        move.l  shalp-V(a6),a1
4:      lsr.w   #7,\C
        moveq   #0,d6
        move.w  \C,d6
        lsl.w   #3,d6                   | * ST_SIZE = * 8 * 3
        move.w  d6,\C
        add.w   d6,d6
        add.w   \C,d6
        add.w   d6,a1                   | the step
        move.w  d7,d6
        add.w   d6,d6
        add.w   d6,d6                   | set * 4
        move.l  ST_RS(a1,d6.w),a0       | the rows of the short and the
        move.l  ST_RL(a1,d6.w),\M       | long run
        move.l  ST_PAT(a1),d6           | the columns' pattern
        move.l  a0,a1                   | the first column: the row of the
        tst.l   d6                      | pattern's first bit, at the edge's
        jbpl    5f                      | x offset
        move.l  \M,a1
5:      and.w   #15,d0
        move.w  d0,\C
        add.w   \C,\C
        add.w   d0,\C
        add.w   \C,\C                   | * 6
        add.w   \C,a1                   | its line
        tst.w   d7                      | the next columns enter at offset
        jbeq    6f                      | 0, or 15 going left
        lea     90(a0),a0
        lea     90(\M),\M
6:      move.l  a0,\side+S_SRUN-V(a6)
        move.l  \M,\side+S_LRUN-V(a6)
        add.l   d6,d6                   | the first column used bit 31
        move.l  d6,\side+S_PAT-V(a6)
        move.w  D_COUNT(a1),\C
        move.l  D_M(a1),\M
        cmp.w   d1,\E                   | a shallow edge gets its pattern
        jbhi    8f                      | from its own line (exact_pattern,
                                        | through the struct; steep: Xope's)
        move.w  \C,\side+S_C-V(a6)
        move.l  \M,\side+S_M-V(a6)
        move.w  \E,d6
        lea     \side-V(a6),a0
        jbsr    exact_pattern
        tst.w   d0
        jbeq    8f
        move.w  \side+S_C-V(a6),\C
        move.l  \side+S_M-V(a6),\M
8:      moveq   #1,d0
        jbra    10f
9:      moveq   #0,d0
10:
        .endm

| VERTS dedupe: the vertices (a1, d2 = n of them, d3 bytes apart) into vlist,
| twice (to walk round it), with the top vertex, the last of the highest
| ($1464; a4: 4 past it), and the box: d5 = ymin, d1 = ymax, d6 = xmin, d7 =
| xmax. dedupe: a vertex that repeats the one before is dropped ($141A; a5:
| the last one kept).   uses d0, d4, a1-a3
        .macro  VERTS dedupe
        lea     vlist,a2
        move.w  d2,d4
        add.w   d4,d4
        add.w   d4,d4
        lea     (a2,d4.w),a3            | the second copy
        move.w  #4096,d5
        move.w  #-4096,d1
        move.w  d5,d6
        move.w  d1,d7
        move.w  d2,d4
        subq.w  #1,d4
        .if     \dedupe
        move.w  #-1,a5                  | the vertex before: (-1, -1)
        .endif
1:      move.l  (a1),d0                 | x, y
        .if     \dedupe
        cmp.l   a5,d0
        jbeq    5f
        move.l  d0,a5
        .endif
        move.l  d0,(a2)+
        move.l  d0,(a3)+
        cmp.w   d0,d5                   | ymin < y: keep the top
        jblt    2f
        move.w  d0,d5
        move.l  a2,a4
2:      cmp.w   d0,d1
        jbge    3f
        move.w  d0,d1
3:      swap    d0
        cmp.w   d0,d6
        jble    4f
        move.w  d0,d6
4:      cmp.w   d0,d7
        jbge    5f
        move.w  d0,d7
5:      add.w   d3,a1
        dbra    d4,1b
        .endm

| SMALL big: after VERTS: to big unless the polygon is on the screen and at
| most SCAN_H rows and SCAN_W pixels across
        .macro  SMALL big
        sub.w   d5,d1                   | the rows
        cmp.w   #SCAN_H,d1
        jbhi    \big
        tst.w   d6
        jbmi    \big
        cmp.w   #319,d7
        jbgt    \big
        sub.w   d6,d7
        cmp.w   #SCAN_W,d7
        jbhi    \big
        .endm

| int xc_draw3(int16_t *block), xc_draw4: the triangle and the quadrangle,
| not clipped ($962, $A0A). The small ones are drawn from here; xope.c
| (xc_tri, xc_quad) does the others, with the start vertex Xope chooses
xc_draw3:
        moveq   #3,d0
        jbra    .Ld34
xc_draw4:
        moveq   #4,d0
.Ld34:  movem.l d2-d7/a2-a6,-(sp)
        lea     V,a6
        move.l  polyp-V(a6),a0          | xcb_poly_t
        move.l  48(sp),a1               | the block
        move.l  a1,X_BLOCK(a0)
        move.l  d0,d2                   | n
        moveq   #0x13,d1
        and.w   (a1),d1
        subq.w  #3,d1
        jbeq    .Ld34_verts             | both sides are drawn
        btst    #4,1(a1)
        jbne    .Ld34_big               | wanted from the tables: xope.c
        movem.l d2/a0,-(sp)             | the back side test: the first, the
        move.l  X_RCP(a0),a3            | last and the second vertex
        lea     4(a1),a0
        lea     4(a0),a2
        subq.w  #1,d2
        add.w   d2,d2
        add.w   d2,d2
        lea     (a0,d2.w),a1
        jbsr    .Lfacing
        movem.l (sp)+,d2/a0
        moveq   #1,d1                   | the side to draw: bit 1 the
        tst.w   d0                      | front, bit 0 the back
        jbeq    .Ld34_bit
        moveq   #2,d1
.Ld34_bit:
        move.l  X_BLOCK(a0),a1
        and.w   (a1),d1
        jbne    .Ld34_verts
        moveq   #-1,d0                  | not this side
        jbra    .Lret
.Ld34_verts:
        addq.l  #4,a1                   | the vertices: x, y
        moveq   #4,d3
        VERTS   0
        subq.l  #4,a4                   | &vlist[top]
        SMALL   .Ld34_big
        jbra    .Lscan
.Ld34_big:
        cmp.w   #3,d2
        movem.l (sp)+,d2-d7/a2-a6       | (the flags stay)
        jbeq    xc_tri
        jbra    xc_quad

| int xc_draw(int16_t *block): any polygon ($AD0)
xc_draw:
        movem.l d2-d7/a2-a6,-(sp)
        lea     V,a6
        move.l  polyp-V(a6),a0          | xcb_poly_t
        move.l  48(sp),a1               | the block
        move.l  a1,X_BLOCK(a0)
        move.w  (a1),d0                 | pocom
        moveq   #0x13,d1
        and.w   d0,d1
        subq.w  #3,d1
        jbne    .Ldr_other              | one side only, or from the tables
        move.w  #-1,X_FLIP(a0)          | both sides: the tables ask which
.Ldr_verts:                             | this is (.Ltables)
        moveq   #0,d2
        move.b  (a1),d2
        addq.w  #1,d2                   | n
.Ldr_list:
        addq.l  #4,a1                   | the vertices
        moveq   #4,d3                   | no clipping: drawn as x, y pairs, z
        btst    #5,d0                   | or not ($1456)
        jbne    .Lpass
        | clipping wanted: all inside the limits? (the passes would only
        | turn the list round, which draws the same); the repeated vertices
        | are dropped on the way ($141A)
        btst    #6,d0
        jbeq    .Ldr_xy
        moveq   #6,d3                   | x, y, z
        lea     4(a1),a2
        move.w  d2,d4
        subq.w  #1,d4
.Ldr_z: move.w  (a2),d0
        cmp.w   clip+4-V(a6),d0
        jblt    .Lclipc
        cmp.w   clip+10-V(a6),d0
        jbgt    .Lclipc
        addq.l  #6,a2
        dbra    d4,.Ldr_z
.Ldr_xy:
        VERTS   1
        cmp.w   clip-V(a6),d6           | the box within the limits?
        jblt    .Lclipc
        cmp.w   clip+6-V(a6),d7
        jbgt    .Lclipc
        cmp.w   clip+2-V(a6),d5
        jblt    .Lclipc
        cmp.w   clip+8-V(a6),d1
        jbgt    .Lclipc
        move.l  a2,d4                   | the vertices kept
        sub.l   #vlist,d4
        lsr.w   #2,d4
        move.l  X_BLOCK(a0),a1
        cmp.l   4(a1),a5                | the last kept as the first vertex:
        jbne    .Ldr_kept               | dropped
        subq.w  #1,d4
.Ldr_kept:
        moveq   #-1,d0
        cmp.w   #3,d4
        jblt    .Lret
        cmp.w   d2,d4
        jbeq    .Ldecide                | all of them
        move.w  d4,d2                   | the list without the dropped ones:
        lea     vlist,a1                | its top and its second copy
        moveq   #4,d3
        jbra    .Lpass

.Ldr_other:
        move.w  #-1,X_FLIP(a0)
        moveq   #3,d1
        and.w   d0,d1
        subq.w  #3,d1
        jbeq    .Ldr_rows               | both sides
        jbsr    .Lflip                  | one: which is this?
        moveq   #1,d1                   | the side to draw: bit 1 the
        tst.w   d0                      | front, bit 0 the back
        jbeq    .Ldr_bit
        moveq   #2,d1
.Ldr_bit:
        move.l  X_BLOCK(a0),a1
        move.w  (a1),d0
        and.w   d0,d1
        jbne    .Ldr_rows
        moveq   #-1,d0                  | not this side
        jbra    .Lret
.Ldr_rows:
        btst    #4,d0                   | row by row, if it is small?
        jbeq    .Ldr_verts
        moveq   #0,d2                   | no, from the tables: bit 31 of n
        move.b  (a1),d2                 | says so (.Ldecide)
        addq.w  #1,d2
        bset    #31,d2
        jbra    .Ldr_list

.Lclipc:
        tst.w   X_FLIP(a0)              | a vertex outside: xope.c clips,
        jbpl    .Lcl_side               | and wants the side
        jbsr    .Lflip
.Lcl_side:
        move.w  X_FLIP(a0),d0
        ext.l   d0
        movem.l (sp)+,d2-d7/a2-a6
        move.l  d0,-(sp)
        move.l  8(sp),-(sp)             | the block
        jbsr    xc_clipped
        addq.l  #8,sp
        rts
.Lret:
        movem.l (sp)+,d2-d7/a2-a6
        rts

| void xcb_init(const xcb_poly_t *p): xope.c's tables and limits
xcb_init:
        movem.l d2-d5/a6,-(sp)
        lea     V,a6
        move.l  24(sp),a0
        move.l  a0,polyp-V(a6)
        movem.l X_PACKED(a0),d0-d5
        movem.l d0-d5,packedp-V(a6)     | packedp .. descp
        move.l  X_CLIP(a0),a1
        movem.l (a1),d0-d2
        movem.l d0-d2,clip-V(a6)        | the limits
        movem.l (sp)+,d2-d5/a6
        rts

| the back side test of the block's polygon: the first, the last and the
| second vertex. X_FLIP and d0 (and the flags).   uses d0, d1
.Lflip:
        movem.l d2/a0-a3,-(sp)
        move.l  X_RCP(a0),a3
        move.l  X_BLOCK(a0),a1
        move.w  (a1),d0
        moveq   #0,d1
        move.b  (a1),d1                 | n - 1
        addq.l  #4,a1
        move.l  a1,a0                   | the first vertex
        lea     4(a0),a2                | the second
        add.w   d1,d1
        btst    #6,d0
        jbeq    .Lfl_xy
        addq.l  #2,a2                   | x, y, z
        add.w   d1,a1
.Lfl_xy:
        add.w   d1,d1
        add.w   d1,a1                   | the last
        jbsr    .Lfacing
        movem.l (sp)+,d2/a0-a3
        move.w  d0,X_FLIP(a0)
        rts

xcb_poly:
        movem.l d2-d7/a2-a6,-(sp)
        lea     V,a6
        move.l  48(sp),a0               | xcb_poly_t
        move.l  X_V(a0),a1
        moveq   #0,d2
        move.w  X_N(a0),d2
        move.w  X_STRIDE(a0),d3
        move.l  X_BLOCK(a0),a2
        btst    #4,1(a2)                | row by row, if it is small?
        jbeq    .Lpass
        bset    #31,d2                  | no (.Ldecide)
.Lpass:
        VERTS   0

        | small enough (.Lscan), or with Xope's tables: also when bit 4 of
        | pocom wants them (it is bit 31 of d2 here)
.Ldecide:
        subq.l  #4,a4                   | &vlist[top]
        .if     EXACT
        SMALL   .Lbig                   | (bit 4 makes no difference)
        jbra    .Lscan
.Lbig:                                  | a blit per row: the colour, then
        move.w  d2,-(sp)                | as the small ones
        jbra    .Lt_colour
        .else
        tst.l   d2
        jbmi    .Ltables
        SMALL   .Ltables
        jbra    .Lscan
        .endif
        .if     EXACT == 0
.Ltables:
        tst.w   X_FLIP(a0)              | the side, if not known yet
        jbpl    .Lt_top
        jbsr    .Lflip
.Lt_top:
        move.w  X_TOP(a0),d0            | the given start
        jbmi    .Lt_walk
        lea     vlist,a4
        lsl.w   #2,d0
        add.w   d0,a4
.Lt_walk:
        move.l  a4,a1                   | &vlist[top]
        move.l  a1,wr-V(a6)
        move.w  d2,d0
        lsl.w   #2,d0
        lea     -4(a1,d0.w),a2          | &vlist[top + n - 1]
        move.l  a2,wl-V(a6)
        tst.w   X_FLIP(a0)
        jbeq    .Lt_colour
        addq.l  #4,a1                   | reverse vlist[top + 1 .. top + n - 1]
.Lt_rev:
        cmp.l   a2,a1
        jbcc    .Lt_colour
        move.l  (a1),d0
        move.l  (a2),(a1)+
        move.l  d0,(a2)
        subq.l  #4,a2
        jbra    .Lt_rev
        .endif
.Lt_colour:
        | the colour ($14A6): the plane plan and the plane offset
        move.l  X_BLOCK(a0),a1
        move.w  (a1),d0                 | pocom: bits 2-3 the planes
        move.w  2(a1),d1
        lsr.w   #8,d1                   | the colour byte
        move.l  X_SCRPTR(a0),a1
        move.l  (a1),a1                 | the screen
        move.l  X_PLANS(a0),a2
        lsr.w   #2,d0
        and.w   #3,d0
        cmp.w   #1,d0
        jbeq    .Ltwo
        cmp.w   #2,d0
        jbne    .Lone
        and.w   #15,d1                  | four planes ($40B0): plans[6 + c]
        addq.w  #6,d1
        jbra    .Lplan
.Ltwo:  move.w  d1,d2                   | two ($2818): plane offset c >> 4
        lsr.w   #4,d2                   | words, plans[2 + (c & 3)]
        add.w   d2,d2
        add.w   d2,a1
        and.w   #3,d1
        addq.w  #2,d1
        jbra    .Lplan
.Lone:  move.w  d1,d2                   | one ($14E8): plane offset c & 0x7F
        and.w   #0x7f,d2                | words, plans[c >> 7] (bit 7: AND
        add.w   d2,d2                   | polygon)
        add.w   d2,a1
        lsr.w   #7,d1
.Lplan: lsl.w   #6,d1                   | * P_SIZE
        add.w   d1,a2
        move.l  a1,scr-V(a6)
        move.l  a2,planp-V(a6)
        move.w  P_NPLANES(a2),npl-V(a6)
        clr.w   rowsetup-V(a6)

        | the blitter registers that stay, and the halftone RAM: the planes'
        | values at lines 0..3 and 0, 15, 14, 13
        move.w  #-1,EMASK2.w
        clr.b   SKEW.w
        clr.w   SXINC.w                 | one mask for all planes of a group
        lea     HALFTONE.w,a1
        move.l  P_SET(a2),(a1)          | lines 0, 1
        move.l  P_SET+4(a2),4(a1)       | 2, 3
        move.l  P_SETR(a2),26(a1)       | 13, 14
        move.w  P_SETR+4(a2),30(a1)     | 15

        .if     EXACT
        move.l  scr-V(a6),a0
        move.w  (sp)+,d2                | n
        move.w  2(a4),d5                | ymin
        move.w  #8,DXINC.w
        move.w  #0x0103,HOP.w           | halftone, op S
        move.l  #.Lbrows,d3
        jbra    .Lbig_edges
        .endif

        .if     EXACT == 0
        | the first edges ($14C2): the left one from the top vertex to the
        | one before it, the right one to the one after it
        move.l  wr-V(a6),a1
        move.l  (a1),d0
        move.l  wl-V(a6),a1
        move.l  (a1),d1
        EDGE_SETUP Lside,a2,a3,d2,d3
        tst.w   d0
        jbne    6f
        jbsr    snext_l
        tst.w   d0
        jbeq    .Ldone
6:      move.l  wr-V(a6),a1
        move.l  (a1)+,d0
        move.l  a1,wr-V(a6)
        move.l  (a1),d1
        EDGE_SETUP Rside,a4,a5,d4,d5
        tst.w   d0
        jbne    .Lband
        jbsr    snext_r
        tst.w   d0
        jbeq    .Ldone

| ---- the band loop
.Lband:
        move.w  d2,d6                   | n = min(Lc, Le, Rc, Re)
        cmp.w   d3,d6
        jble    1f
        move.w  d3,d6
1:      cmp.w   d4,d6
        jble    2f
        move.w  d4,d6
2:      cmp.w   d5,d6
        jble    3f
        move.w  d5,d6
3:      sub.w   d6,d2
        sub.w   d6,d3
        sub.w   d6,d4
        sub.w   d6,d5
        tst.w   d6
        jbeq    .Lnext                  | nothing to draw
        move.l  a4,d0
        sub.l   a2,d0                   | the right word - the left, bytes
        jbmi    .Lskip                  | crossed: nothing to draw
        jbne    .Ldiff

        | ---- both sides in one word
        cmp.w   #ROWMAX,d6
        jbhi    .Llong_same
        cmp.w   #1,rowsetup-V(a6)       | the registers as the last short
        jbeq    1f                      | band left them?
        move.w  #1,rowsetup-V(a6)
        move.w  #1,XCOUNT.w
        move.w  #2,DYINC.w
        move.w  #0x0103,HOP.w           | halftone, op S
1:      move.w  npl-V(a6),d1
        moveq   #-64,d7                 | GO (as a byte)
        subq.w  #1,d6
        lea     EMASK1.w,a0             | (An) is 4 cycles less than abs.w
        lea     DADDR.w,a4
.Lsrow:
        move.w  (a5)+,d0                | inside: left mask & ~right mask
        not.w   d0
        and.w   (a3)+,d0
        move.w  d0,(a0)                 | EMASK1
        move.l  a2,(a4)                 | DADDR
        move.w  d1,YCOUNT-DADDR(a4)
        move.b  d7,CTRL-DADDR(a4)
        lea     160(a2),a2
        dbra    d6,.Lsrow
        move.l  a2,a4
        jbra    .Lnext

        | ---- different words
.Ldiff:
        cmp.w   #ROWMAX,d6
        jbhi    .Llong_diff
        move.l  d0,a1                   | (the right word again after)
        lsr.w   #3,d0                   | words - 1
        move.w  d0,d1
        addq.w  #1,d1
        cmp.w   rowsetup-V(a6),d1       | the registers as the last short
        jbeq    1f                      | band left them?
        move.w  d1,rowsetup-V(a6)
        move.w  d1,XCOUNT.w
        lsl.w   #3,d0
        moveq   #2,d1
        sub.w   d0,d1
        move.w  d1,DYINC.w              | 2 - 8 * (words - 1): the next plane
        move.w  #8,DXINC.w
        move.w  #0x0103,HOP.w           | halftone, op S
1:      move.w  npl-V(a6),d1
        moveq   #-64,d7                 | GO (as a byte)
        subq.w  #1,d6
        lea     EMASK1.w,a0             | (An) is 4 cycles less than abs.w
        lea     DADDR.w,a4
.Lrow:
        move.w  (a3)+,(a0)              | EMASK1: the left mask
        move.w  (a5)+,d0
        not.w   d0
        move.w  d0,EMASK3-EMASK1(a0)    | ~the right mask
        move.l  a2,(a4)                 | DADDR
        move.w  d1,YCOUNT-DADDR(a4)
        move.b  d7,CTRL-DADDR(a4)
        lea     160(a2),a2
        dbra    d6,.Lrow
        lea     (a2,a1.l),a4
        jbra    .Lnext

        | ---- long band, different words: the middle per plane, then the
        | masks per plane group
.Llong_diff:
        move.l  d0,d7                   | the right word - the left
        clr.w   rowsetup-V(a6)          | (the registers change)
        moveq   #-1,d1                  | whole words (the row blits leave
        move.w  d1,EMASK1.w             | their masks)
        move.w  d1,EMASK3.w
        subq.w  #8,d0                   | bytes of the words between
        jbeq    .Lld_edges
        move.w  #168,d1
        sub.w   d0,d1
        move.w  d1,DYINC.w              | 160 - (words - 1) * 8
        move.w  #8,DXINC.w
        lsr.w   #3,d0
        move.w  d0,XCOUNT.w
        lea     8(a2),a0                | the first word between, plane 0
        move.l  planp-V(a6),a1
        move.w  P_NPL1(a1),d1
        lea     P_MIDHOP(a1),a1
.Lmid:
        move.l  a0,DADDR.w
        move.w  d6,YCOUNT.w
        move.w  (a1)+,HOP.w             | no source: all ones or all zeros
        move.b  #GO,CTRL.w
        addq.l  #2,a0
        dbra    d1,.Lmid
.Lld_edges:
        move.w  #2,SYINC.w
        move.l  planp-V(a6),a1
        move.w  P_NGRP1(a1),d1
        lea     P_G(a1),a1
        move.l  a2,a0                   | the left word of the group
.Lgrp:
        move.l  (a1)+,DXINC.w           | DXINC, DYINC
        add.w   (a1)+,a0                | the group's first plane
        move.w  (a1)+,XCOUNT.w
        move.l  a3,SADDR.w              | the left masks
        move.l  a0,DADDR.w
        move.w  d6,YCOUNT.w
        move.w  (a1)+,HOP.w
        move.b  #GO,CTRL.w
        move.l  a5,SADDR.w              | the right masks
        move.l  a0,d0
        add.l   d7,d0
        move.l  d0,DADDR.w
        move.w  d6,YCOUNT.w
        move.w  (a1)+,HOP.w
        move.b  #GO,CTRL.w
        dbra    d1,.Lgrp
        | fall through: both sides on by n rows

        | ---- nothing drawn (crossed): both sides on by n rows
.Lskip:
        move.w  d6,d0
        add.w   d0,d0
        add.w   d0,a3
        add.w   d0,a5
        move.w  d6,d0
        lsl.w   #5,d0                   | n * 160
        move.w  d0,d1
        lsl.w   #2,d1
        add.w   d1,d0
        add.w   d0,a2
        add.w   d0,a4
        jbra    .Lnext

        | ---- long band, both sides in one word: left & ~right in a buffer,
        | then the buffer per group
.Llong_same:
        clr.w   rowsetup-V(a6)          | (the registers change)
        moveq   #-1,d1                  | whole words (the row blits leave
        move.w  d1,EMASK1.w             | their masks)
        move.w  d1,EMASK3.w
        lea     andbuf,a0
        move.w  d6,d0
        subq.w  #1,d0
1:      move.w  (a5)+,d1
        not.w   d1
        and.w   (a3)+,d1
        move.w  d1,(a0)+
        dbra    d0,1b
        move.w  #2,SYINC.w
        move.l  #andbuf,d7
        move.l  planp-V(a6),a1
        move.w  P_NGRP1(a1),d1
        lea     P_G(a1),a1
        move.l  a2,a0
.Lsgrp:
        move.l  (a1)+,DXINC.w
        add.w   (a1)+,a0
        move.w  (a1)+,XCOUNT.w
        move.l  d7,SADDR.w
        move.l  a0,DADDR.w
        move.w  d6,YCOUNT.w
        move.w  (a1)+,HOP.w             | as the left masks
        addq.l  #2,a1
        move.b  #GO,CTRL.w
        dbra    d1,.Lsgrp
        move.w  d6,d0                   | the words on by n rows (the masks
        lsl.w   #5,d0                   | are)
        move.w  d0,d1
        lsl.w   #2,d1
        add.w   d1,d0
        add.w   d0,a2
        move.l  a2,a4

        | ---- the side(s) whose rows ran out: the next edge (also when its
        | column ends with it) or the next column, left first
.Lnext:
        tst.w   d3
        jbeq    .Lledge
        tst.w   d2
        jbne    .Lrchk
        NEXT_COLUMN Lside,a2,a3,d2
.Lrchk:
        tst.w   d5
        jbeq    .Lredge
        tst.w   d4
        jbne    .Lband
        NEXT_COLUMN Rside,a4,a5,d4
        jbra    .Lband

.Lledge:
        moveq   #1,d7
        tst.w   d5                      | the right side too?
        jbeq    .Lboth
        tst.w   d4
        jbne    .Ledges
        NEXT_COLUMN Rside,a4,a5,d4
        jbra    .Ledges
.Lboth:
        moveq   #3,d7
        jbra    .Ledges
.Lredge:
        moveq   #2,d7
.Ledges:                                | the next edge of the side(s)
        move.w  d7,ended-V(a6)
        btst    #0,ended+1-V(a6)
        jbeq    1f
        jbsr    snext_l
        tst.w   d0
        jbeq    .Ldone
1:      btst    #1,ended+1-V(a6)
        jbeq    .Lband
        jbsr    snext_r
        tst.w   d0
        jbne    .Lband
        .endif
.Ldone:
        moveq   #0,d0
        movem.l (sp)+,d2-d7/a2-a6
        rts


| ---- small polygons: row by row by the CPU
|
| The ends of a row are where the two edges are at the row: x = xa + (y -
| ya) * dx / dy, 13.19 fixed point, stepped from row to row. The pixels xl <
| x <= xr are inside, as between the tables' vertical edges: the point just
| left of and below a pixel's coordinates decides. scantab gives, for the
| whole part of an end, the mask of its screen word and the word's offset;
| scanrcp gives the step for dx = 1 and half of it, which the ends start
| with: the rounding errors then can't take an end below a whole x, and the
| whole parts are those of the exact line, up to 80 rows and pixels.
|
| Registers in the rows: a0 the row's screen address, a1 scantab, d0 / a3
| the left end and its step, d2 / a4 the right end's, d6 the rows, d7 the
| mask of the table index; d3 the colour's rows. Between the rows the high
| words of d7 and d6 count the rows left in the left and the right edge, and
| a2 and a6 walk the vertex list forwards and backwards from the top
| vertex; (sp) is where the rows go back to.

        .if     SCAN_W > 17                 | whole words between the ends,
        .equ    SCAN_MID, (SCAN_W + 14) / 16 - 1    | at most
        .else
        .equ    SCAN_MID, 0
        .endif

        .macro  SCANPL m, nm, c, bit
        .if     (\c >> \bit) & 1
        or.w    \m,(a5)+
        .else
        and.w   \nm,(a5)+
        .endif
        .endm

| the np planes at (a5)+ for colour c (a bit per plane): the pixels of mask
| m. nm is the mask inverted, where the colour needs it (SCANNOT)
        .macro  SCANWORD m, nm, np, c
        .if     \c == 0
        .rept   \np
        and.w   \m,(a5)+
        .endr
        .else
        SCANPL  \m,\nm,\c,0
        .if     \np > 1
        SCANPL  \m,\nm,\c,1
        .endif
        .if     \np > 2
        SCANPL  \m,\nm,\c,2
        SCANPL  \m,\nm,\c,3
        .endif
        .endif
        .endm

| the mask m inverted for SCANWORD: in place for colour 0, in nm for the
| colours that set and clear planes
        .macro  SCANNOT m, nm, np, c
        .if     \c == 0
        not.w   \m
        .else
        .if     \c != (1 << \np) - 1
        move.w  \m,\nm
        not.w   \nm
        .endif
        .endif
        .endm

| reg = the values of two planes: all ones or zeros in each word
        .macro  SCANVAL hi, lo, reg
        .if     \hi == \lo
        moveq   #-\hi,\reg
        .else
        move.l  #\hi * 0xffff0000 + \lo * 0xffff,\reg
        .endif
        .endm

| the whole words between the ends, d5 = 8 for each: 4 bytes of code a word
        .macro  SCANMID np, c
        .if     \np == 1
        SCANVAL \c,\c,d1
        .else
        SCANVAL (\c & 1),((\c >> 1) & 1),d1
        .endif
        .if     \np == 4
        SCANVAL ((\c >> 2) & 1),((\c >> 3) & 1),d4
        .endif
        lsr.w   #1,d5
        neg.w   d5
        jmp     .Lsmid_e\@(pc,d5.w)
        .rept   SCAN_MID
        .if     \np == 4
        move.l  d1,(a5)+
        move.l  d4,(a5)+
        .else
        .if     \np == 2
        move.l  d1,(a5)
        .else
        move.w  d1,(a5)
        .endif
        addq.l  #8,a5
        .endif
        .endr
.Lsmid_e\@:
        .endm

| the rows of colour c in np planes
        .macro  SCANROWS np, c
.Lsrow\np\()_\c:
        move.l  d0,d4
        swap    d4
        and.w   d7,d4
        move.l  (a1,d4.w),d4            | the left end: mask, offset
        add.l   a3,d0
        move.l  d2,d5
        swap    d5
        and.w   d7,d5
        move.l  4(a1,d5.w),d5           | the right end
        add.l   a4,d2
        move.l  a0,a5
        add.w   d4,a5                   | the left word
        sub.w   d4,d5                   | from it to the right word
        jbne    .Lsdiff\np\()_\c
        and.l   d5,d4                   | one word: both masks
        swap    d4
        SCANNOT d4,d1,\np,\c
        SCANWORD d4,d1,\np,\c
        lea     160(a0),a0
        dbra    d6,.Lsrow\np\()_\c
        move.l  (sp),a5
        jmp     (a5)
.Lsdiff\np\()_\c:
        jbmi    .Lsnext\np\()_\c        | crossed: nothing
        swap    d4
        SCANNOT d4,d1,\np,\c
        SCANWORD d4,d1,\np,\c           | the left word
        .if     \np < 4
        addq.l  #8-2*\np,a5
        .endif
        subq.w  #8,d5                   | the words between
        jbne    .Lsmid\np\()_\c
.Lsright\np\()_\c:
        swap    d5
        SCANNOT d5,d1,\np,\c
        SCANWORD d5,d1,\np,\c           | the right word
.Lsnext\np\()_\c:
        lea     160(a0),a0
        dbra    d6,.Lsrow\np\()_\c
        move.l  (sp),a5
        jmp     (a5)
.Lsmid\np\()_\c:
        SCANMID \np,\c
        jbra    .Lsright\np\()_\c
        .endm

| SCAN_LONG rows, done: d5 = |dx|: an edge over RCP_MAX rows or pixels
| gets its step |dx| << 19 / dy in full, rounded down (scan_edge of xope.c):
| in d1, and to done.   uses d5
        .macro  SCAN_LONG rows, done
        cmp.w   #RCP_MAX,\rows
        jbhi    .Lsl_long\@
        cmp.w   #RCP_MAX,d5
        jbls    .Lsl_short\@
.Lsl_long\@:
        moveq   #0,d1
        move.w  d5,d1
        lsl.w   #3,d1
        divu.w  \rows,d1
        move.w  d1,d5                   | the high word
        clr.w   d1                      | the rest, << 16
        divu.w  \rows,d1
        swap    d1
        move.w  d5,d1
        swap    d1
        jbra    \done
.Lsl_short\@:
        .endm

| SCAN_EDGE w, ow, fwd, x, step, rows, met: the next edge of a side: from
| the vertex its walker w is at to the next one, forwards or backwards;
| horizontal edges are skipped. The rows, the end at the first of them and
| its step; d4 = xa. To met when the walker is where the other side's (ow)
| is, the bottom vertex (or when the edge goes up, so that a polygon that is
| not convex stays within its rows).   uses d1, d4, d5, a5
| big: the edge can be longer than the table's steps are exact for
        .macro  SCAN_EDGE w, ow, fwd, x, step, rows, met, big=0
.Lse_next\@:
        cmp.l   \ow,\w
        jbeq    \met
        .if     \fwd
        move.l  (\w)+,d4                | from A
        move.l  (\w),d5                 | to B
        .else
        move.l  (\w),d4
        move.l  -(\w),d5
        .endif
        sub.w   d4,d5                   | dy
        jble    .Lse_low\@
        move.w  d5,\rows
        add.w   d5,d5
        add.w   d5,d5
        lea     scanrcp(pc),a5
        move.l  (a5,d5.w),d1            | the step for dx = 1, half a step
        swap    d4
        move.w  d4,\x                   | xa
        lsl.w   #3,\x
        swap    \x
        move.w  d1,\x                   | half a step on
        swap    d1
        swap    d5
        sub.w   d4,d5                   | dx
        jbmi    .Lse_neg\@
        .if     \big
        SCAN_LONG \rows,.Lse_pos\@
        .endif
        mulu.w  d5,d1
        cmp.w   #8,\rows
        jbhi    .Lse_pos\@
        lsl.l   #3,d1                   | (the table's step is 65536 / dy)
.Lse_pos\@:
        move.l  d1,\step
        jbra    .Lse_done\@
.Lse_low\@:
        jbeq    .Lse_next\@             | horizontal
        jbra    \met                    | upwards: the polygon is not convex
.Lse_neg\@:
        neg.w   d5
        .if     \big
        SCAN_LONG \rows,.Lse_min\@
        .endif
        mulu.w  d5,d1
        cmp.w   #8,\rows
        jbhi    .Lse_min\@
        lsl.l   #3,d1
.Lse_min\@:
        neg.l   d1
        move.l  d1,\step
.Lse_done\@:
        .endm

| SCAN_SEGS left, right, lfwd, name: the rows between the vertices, with the
| left side's walker going forwards (lfwd) or backwards
        .macro  SCAN_SEGS left, right, lfwd, name, big=0
.Lss_\name:
        swap    d7                      | the rows left in the left edge
        tst.w   d7
        jbne    .Lss_r\name
        SCAN_EDGE \left,\right,\lfwd,d0,a3,d7,.Lss_end,\big
.Lss_r\name:
        swap    d6                      | in the right edge
        tst.w   d6
        jbne    .Lss_n\name
        SCAN_EDGE \right,\left,1-\lfwd,d2,a4,d6,.Lss_end,\big
.Lss_n\name:
        move.w  d7,d1                   | the rows until an edge ends
        cmp.w   d6,d1
        jble    .Lss_go\name
        move.w  d6,d1
.Lss_go\name:
        sub.w   d1,d7
        sub.w   d1,d6
        swap    d7
        swap    d6
        move.w  d1,d6
        subq.w  #1,d6
        move.l  d3,a5
        jmp     (a5)                    | the rows; they come back to .Lss_
        .endm

| SCAN_START k, big: the first edges, and on to the rows (.Lss_f\k, .Lss_b\k).
| a0 = the screen, a4 = &vlist[top], d2 = n, d3 = the row loop, d5 = ymin
        .macro  SCAN_START k, big
        add.w   d5,d5
        add.w   (a6,d5.w),a0            | the top row
        move.l  a4,a2                   | forwards from the top vertex, and
        add.w   d2,d2                   | backwards from the same, n further
        add.w   d2,d2
        lea     (a4,d2.w),a6
        lea     scantab(pc),a1
        move.l  #0xfff80000,d7
        | the first edges; which one is the left one?
        SCAN_EDGE a2,a6,1,d0,a3,d7,.Ldone,\big
        move.w  d4,-(sp)
        SCAN_EDGE a6,a2,0,d2,a4,d6,.Lsc_none\k,\big
        cmp.w   (sp)+,d4                | they start at one vertex, or at the
        jbgt    .Lsc_fwd\k                | ends of the top edge
        jblt    .Lsc_bwd\k
        add.l   a3,d0                   | one vertex: nothing in its row
        add.l   a4,d2
        lea     160(a0),a0
        subq.w  #1,d7
        subq.w  #1,d6
        cmp.l   a3,a4
        jbgt    .Lsc_fwd1\k
        exg     d0,d2                   | the left side backwards
        exg     a3,a4
        exg     d6,d7
        swap    d7
        move.w  #0xfff8,d7
        swap    d6
        pea     .Lss_b\k(pc)
        jbra    .Lss_b\k
.Lsc_fwd1\k:
        swap    d7                      | the left side forwards
        swap    d6
        pea     .Lss_f\k(pc)
        jbra    .Lss_f\k
.Lsc_bwd\k:
        exg     d0,d2
        exg     a3,a4
        exg     d6,d7
        swap    d7
        move.w  #0xfff8,d7
        swap    d7
        pea     .Lss_b\k(pc)
        jbra    .Lss_nb\k
.Lsc_fwd\k:
        pea     .Lss_f\k(pc)
        jbra    .Lss_nf\k
.Lsc_none\k:
        addq.l  #2,sp
        jbra    .Ldone
        .endm

| in: a0 = xcb_poly_t, a4 = &vlist[top], d2 = n, d5 = ymin
.Lscan:
        move.l  X_BLOCK(a0),a1
        moveq   #0x0c,d0
        and.w   (a1),d0                 | pocom: bits 2-3 the planes
        moveq   #0,d1
        move.b  2(a1),d1                | the colour byte
        move.l  X_SCRPTR(a0),a1
        move.l  (a1),a0                 | the screen
        subq.w  #8,d0
        jbne    .Lsc_few
        and.w   #15,d1                  | four planes: rows 6 + c
        addq.w  #6,d1
        jbra    .Lsc_rows
.Lsc_few:
        addq.w  #4,d0
        jbne    .Lsc_one
        move.w  d1,d0                   | two: plane offset c >> 4 words,
        lsr.w   #4,d0                   | rows 2 + (c & 3)
        add.w   d0,d0
        add.w   d0,a0
        and.w   #3,d1
        addq.w  #2,d1
        jbra    .Lsc_rows
.Lsc_one:
        moveq   #0x7f,d0                | one: plane offset c & 0x7f words,
        and.w   d1,d0                   | rows c >> 7 (bit 7: AND polygon)
        add.w   d0,d0
        add.w   d0,a0
        lsr.w   #7,d1
.Lsc_rows:
        add.w   d1,d1
        add.w   d1,d1
        lea     scanrows(pc),a1
        move.l  (a1,d1.w),d3
        SCAN_START ,0
.Lss_end:
        addq.l  #4,sp
        jbra    .Ldone

        SCAN_SEGS a2,a6,1,f
        SCAN_SEGS a6,a2,0,b

        .if     EXACT
| ---- the large polygons the same way, but a blit per row for all planes (as
| the short bands from the tables: halftone mode, the planes are the Y
| direction)
.Lbig_edges:
        SCAN_START x,1
        SCAN_SEGS a2,a6,1,fx,1
        SCAN_SEGS a6,a2,0,bx,1

| the rows: a5 = EMASK1, d1 the width the blitter is set up for (bytes from
| the left word to the right one, -1: none yet), d3 the planes, a6 GO and no
| skew; the rest as in SCANROWS
.Lbrows:
        movem.l d3/a2/a6,-(sp)
        lea     EMASK1.w,a5
        move.w  npl,d3
        move.w  #GO*256,a6
        moveq   #-1,d1
.Lbrow:
        move.l  d0,d4
        swap    d4
        and.w   d7,d4
        move.l  (a1,d4.w),d4            | the left end: mask, offset
        add.l   a3,d0
        move.l  d2,d5
        swap    d5
        and.w   d7,d5
        move.l  4(a1,d5.w),d5           | the right end
        add.l   a4,d2
        move.l  a0,a2
        add.w   d4,a2                   | the left word
        sub.w   d4,d5                   | from it to the right word
        jble    .Lbsame
        swap    d4
        move.w  d4,(a5)                 | EMASK1: the left mask
        cmp.w   d1,d5
        jbne    .Lbwidth
.Lbright:
        swap    d5
        move.w  d5,EMASK3-EMASK1(a5)    | the right mask
.Lbgo:
        move.l  a2,DADDR-EMASK1(a5)
        move.w  d3,YCOUNT-EMASK1(a5)
        move.w  a6,CTRL-EMASK1(a5)
.Lbnext:
        lea     160(a0),a0
        dbra    d6,.Lbrow
        movem.l (sp)+,d3/a2/a6
        move.l  (sp),a5
        jmp     (a5)
.Lbwidth:
        move.w  d5,d1
        moveq   #2,d4
        sub.w   d1,d4
        move.w  d4,DYINC-EMASK1(a5)     | 2 - 8 * (words - 1): the next plane
        move.w  d1,d4
        lsr.w   #3,d4
        addq.w  #1,d4
        move.w  d4,XCOUNT-EMASK1(a5)
        jbra    .Lbright
.Lbsame:
        jbmi    .Lbnext                 | crossed: nothing
        and.l   d5,d4                   | one word: both masks
        swap    d4
        move.w  d4,(a5)
        tst.w   d1
        jbeq    .Lbgo
        moveq   #0,d1
        move.w  #2,DYINC-EMASK1(a5)
        move.w  #1,XCOUNT-EMASK1(a5)
        jbra    .Lbgo
        .endif

        SCANROWS 1,1
        SCANROWS 1,0
        .irp    c,0,1,2,3
        SCANROWS 2,\c
        .endr
        .irp    c,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
        SCANROWS 4,\c
        .endr

scanrows:                               | as the plans: one plane OR, AND;
        .long   .Lsrow1_1, .Lsrow1_0    | two planes; four
        .long   .Lsrow2_0, .Lsrow2_1, .Lsrow2_2, .Lsrow2_3
        .long   .Lsrow4_0, .Lsrow4_1, .Lsrow4_2, .Lsrow4_3
        .long   .Lsrow4_4, .Lsrow4_5, .Lsrow4_6, .Lsrow4_7
        .long   .Lsrow4_8, .Lsrow4_9, .Lsrow4_10, .Lsrow4_11
        .long   .Lsrow4_12, .Lsrow4_13, .Lsrow4_14, .Lsrow4_15

| for the whole part v of a row's end (0..319): the left end's mask and word
| offset (the pixels from v + 1 on), then the right end's (the pixels up to
| v)
scantab:
        .set    scan_v,0
        .rept   320
        .word   0xffff >> ((scan_v + 1) & 15), ((scan_v + 1) >> 4) * 8
        .word   (0xffff << (15 - (scan_v & 15))) & 0xffff, (scan_v >> 4) * 8
        .set    scan_v,scan_v+1
        .endr

| by dy: the step of an end for dx = 1, and half of it in 13.19. The step is
| 13.19 too, from 9 rows on; up to 8 that does not fit and it is 16.16
scanrcp:
        .word   0, 0, 0xffff, 0xffff
        .set    scan_v,2
        .rept   3
        .word   (65536 + scan_v / 2) / scan_v, 0xffff
        .set    scan_v,scan_v+1
        .endr
        .rept   4
        .word   (65536 + scan_v / 2) / scan_v, (1 << 18) / scan_v
        .set    scan_v,scan_v+1
        .endr
        .rept   192
        .word   ((1 << 19) + scan_v / 2) / scan_v, (1 << 18) / scan_v
        .set    scan_v,scan_v+1
        .endr

        .if     EXACT == 0
| ---- the edges

| the next edge of the left side ($60F8): from the end of the current one
| (wl) backwards; of the right side ($61F6): from wr forwards. Horizontal
| edges are skipped. Returns d0 = 0 when the sides met.
|   uses d0, d1, d6, d7, a0, a1 and the side's registers
snext_l:
        move.l  wl-V(a6),a1
        cmp.l   wr-V(a6),a1
        jbeq    .Lsn_met
        move.l  (a1),d0                 | A = *wl
        subq.l  #4,a1
        move.l  a1,wl-V(a6)
        move.l  (a1),d1                 | B = *--wl
        EDGE_SETUP Lside,a2,a3,d2,d3
        tst.w   d0
        jbeq    snext_l
        rts
.Lsn_met:
        moveq   #0,d0
        rts
snext_r:
        move.l  wr-V(a6),a1
        cmp.l   wl-V(a6),a1
        jbeq    .Lsn_met
        move.l  (a1)+,d0                | A = *wr++
        move.l  a1,wr-V(a6)
        move.l  (a1),d1                 | B = *wr
        EDGE_SETUP Rside,a4,a5,d4,d5
        tst.w   d0
        jbeq    snext_r
        rts

| ---- exact_pattern of xope.c: the row pattern of a
| shallow edge from its own line. In: d0 = xoff, d1 = dx, d6 = dy, d7 = set,
| a0 = the side. Writes S_C, S_M, S_SRUN, S_LRUN, S_PAT and returns d0 = 1;
| d0 = 0 (nothing changed) if Xope did not make both groups.
|   The rows of the line up to the end of a column, u pixels from the
| start: floor((4 u dy + 3 dx) / (4 dx)), as quotient q and remainder r of
| 4 dx. The next column (u + 16) adds 64 dy = g * 4 dx + 4 * (16 dy mod dx):
| one division for the first column, then adds.
|   uses d0, d1, d6, d7, a0, a1
exact_pattern:
        movem.l d2-d5/a2-a5,-(sp)
        tst.w   d1
        jbeq    .Lex_no                 | dx = 0
        moveq   #0,d2
        move.w  d6,d2
        lsl.l   #4,d2
        divu.w  d1,d2                   | g = 16 dy / dx, the rest above it
        move.w  d2,d3
        cmp.w   #NGROUPS-1,d3
        jbcc    .Lex_no
        move.l  packedp-V(a6),a3        | the groups g and g + 1 made?
        add.w   d3,d3
        move.w  (a3,d3.w),d4
        jbmi    .Lex_no
        move.w  2(a3,d3.w),d5
        jbmi    .Lex_no
        lsl.w   #5,d4                   | their rows: desc + (set * 217 +
        move.w  d4,a4                   | packed) * 96
        add.w   d4,d4
        add.w   a4,d4
        lsl.w   #5,d5
        move.w  d5,a4
        add.w   d5,d5
        add.w   a4,d5
        move.l  descp-V(a6),a1
        tst.w   d7
        jbeq    1f
        add.l   #DESC_SET,a1
1:      lea     (a1,d5.w),a2            | rl: the long run's row
        add.w   d4,a1                   | rs: the short run's
        move.w  d0,d5                   | xoff * 6: the first column's line
        add.w   d5,d5
        add.w   d0,d5
        add.w   d5,d5
        move.w  d5,a5
        move.l  a1,a3                   | the next columns' lines: at 0, or
        move.l  a2,a4                   | 15 going left
        tst.w   d7
        jbeq    2f
        lea     90(a3),a3
        lea     90(a4),a4
2:      move.l  a3,S_SRUN(a0)
        move.l  a4,S_LRUN(a0)
        move.w  d1,d3
        add.w   d3,d3
        add.w   d3,d3                   | D = 4 dx
        move.l  d2,d4
        swap    d4
        lsl.w   #2,d4                   | dr = 4 * (16 dy mod dx)
        move.w  d0,d5                   | u: 15 - xoff, or xoff going left
        tst.w   d7
        jbne    3f
        neg.w   d5
        add.w   #15,d5
3:      mulu.w  d6,d5                   | 4 u dy + 3 dx
        lsl.l   #2,d5
        move.w  d1,d6
        add.w   d6,d6
        add.w   d1,d6
        ext.l   d6
        add.l   d6,d5
        divu.w  d3,d5                   | q, r
        move.w  d5,d0                   | q = the rows wanted
        swap    d5                      | d5.w = r
        move.w  (a1,a5.w),d6            | the line nearer to it: the short
        sub.w   d0,d6                   | run's or the long run's
        jbpl    4f
        neg.w   d6
4:      move.w  (a2,a5.w),d7
        sub.w   d0,d7
        jbpl    5f
        neg.w   d7
5:      cmp.w   d6,d7
        jbge    6f
        lea     (a2,a5.w),a1
        jbra    7f
6:      add.w   a5,a1
7:      move.w  (a1),d6                 | cum: the rows so far
        move.w  d6,S_C(a0)
        move.l  D_M(a1),S_M(a0)
        move.w  (a3),a1                 | sc, lc: the runs' rows
        move.w  (a4),a2
        move.w  d1,d7                   | the columns it can reach
        lsr.w   #4,d7
        addq.w  #2,d7
        cmp.w   #31,d7
        jble    8f
        moveq   #31,d7
8:      move.w  d7,jm-V(a6)
        moveq   #0,d1                   | the pattern, shifted in
.Lex_loop:
        add.w   d2,d0                   | the rows up to the next column
        add.w   d4,d5
        cmp.w   d3,d5
        jbcs    9f
        addq.w  #1,d0
        sub.w   d3,d5
9:      add.l   d1,d1
        move.w  d0,a5                   | more than the short run above
        sub.w   d6,a5                   | cum: the long run
        cmp.l   a1,a5
        jble    10f
        addq.l  #1,d1
        add.w   a2,d6
        dbra    d7,.Lex_loop
        jbra    11f
10:     add.w   a1,d6
        dbra    d7,.Lex_loop
11:     moveq   #31,d0                  | the first column at bit 31
        sub.w   jm-V(a6),d0
        lsl.l   d0,d1
        move.l  d1,S_PAT(a0)
        moveq   #1,d0
        movem.l (sp)+,d2-d5/a2-a5
        rts
.Lex_no:
        moveq   #0,d0
        movem.l (sp)+,d2-d5/a2-a5
        rts

        .endif                          | EXACT == 0

| ---- the back side test ($92A and the jump table at $6316; facing of
| xope.c): 0 if the back side is towards the viewer, 1 the front. d, la, se:
| the first, the last and the second vertex (x, y words). The directions to
| the last and to the second vertex as pseudo angles: the slope times 2047 *
| 16 / x, in one octant; the quadrants (the signs) decide on their own or
| say which way to compare.
|   int xcb_facing(const int16_t *d, const int16_t *la, const int16_t *se,
|                  const uint16_t *rcp)
xcb_facing:
        movem.l d2/a2-a3,-(sp)
        move.l  16(sp),a0               | d
        move.l  20(sp),a1               | the last vertex
        move.l  24(sp),a2               | the second
        move.l  28(sp),a3               | rcp
        jbsr    .Lfacing
        movem.l (sp)+,d2/a2-a3
        rts

| a0 = d, a1 = la, a2 = se, a3 = rcp; d0 = the result.  uses d0-d2, a1
.Lfacing:
        moveq   #0,d0                   | the quadrants
        move.w  (a0),d1
        cmp.w   (a1),d1                 | x0 < xa
        jbge    1f
        addq.w  #1,d0
1:      move.w  2(a0),d1
        cmp.w   2(a1),d1                | y0 < ya
        jbge    2f
        addq.w  #2,d0
2:      move.w  (a0),d1
        cmp.w   (a2),d1                 | x0 < xb
        jbge    3f
        addq.w  #4,d0
3:      move.w  2(a0),d1
        cmp.w   2(a2),d1                | y0 < yb
        jbge    4f
        addq.w  #8,d0
4:      move.b  facetab(pc,d0.w),d2
        subq.b  #2,d2                   | 0 BACK, 1 FRONT: decided
        jbmi    5f
        moveq   #0,d0
        move.b  d2,d0
        rts
5:      move.w  (a0),d0                 | a: the angle to the last vertex
        sub.w   (a1),d0
        jbpl    6f
        neg.w   d0
6:      move.w  2(a0),d1
        sub.w   2(a1),d1
        jbpl    7f
        neg.w   d1
7:      jbsr    .Langle
        move.w  d0,-(sp)
        move.w  (a0),d0                 | b: to the second
        sub.w   (a2),d0
        jbpl    8f
        neg.w   d0
8:      move.w  2(a0),d1
        sub.w   2(a2),d1
        jbpl    9f
        neg.w   d1
9:      jbsr    .Langle
        move.w  (sp)+,d1
        addq.b  #2,d2                   | -2 CMP_LAST: b > a; -1 CMP_SECOND:
        jbne    10f                     | a > b
        cmp.w   d1,d0
        shi     d0
        jbra    11f
10:     cmp.w   d0,d1
        shi     d0
11:     and.l   #1,d0
        rts

| the pseudo angle of d0 = dx, d1 = dy (both >= 0): dx * rcp[dy] if dy > dx,
| else -32 - dy * rcp[dx] (the low words); a3 = rcp
.Langle:
        cmp.w   d0,d1
        jbls    1f
        add.w   d1,d1
        mulu.w  (a3,d1.w),d0
        rts
1:      add.w   d0,d0
        mulu.w  (a3,d0.w),d1
        moveq   #-32,d0
        sub.w   d1,d0
        rts

facetab:                                | by the quadrants: 0 compare with
        .byte   1, 2, 3, 0, 3, 0, 1, 2  | the last first, 1 the second
        .byte   2, 1, 0, 3, 0, 3, 2, 1  | first, 2 back, 3 front
        .even

        .data
        .balign 4
V:
ytab:                                   | y * 160, at V: (a6,dn.w)
        .set    ytab_y,0
        .rept   200
        .word   ytab_y
        .set    ytab_y,ytab_y+160
        .endr
scr:    .skip   4                       | from xcb_poly_t
planp:  .skip   4
packedp: .skip  4                       | xope.c's tables
t200p:  .skip   4
t320p:  .skip   4
shalp:  .skip   4
steepp: .skip   4
descp:  .skip   4
wr:     .skip   4                       | the walkers: the end vertex of the
wl:     .skip   4                       | right and the left side's edge
polyp:  .skip   4                       | xope.c's xcb_poly_t
clip:   .skip   12                      | the limits: low x, y, z, high x, y, z
ended:  .skip   2
npl:    .skip   2                       | planes
jm:     .skip   2                       | (exact_pattern)
rowsetup: .skip 2                       | X count the row blits are set up
                                        | for, 0: not set up
Lside:  .skip   S_SIZE
Rside:  .skip   S_SIZE


        .bss
        .balign 4
vlist:  .skip   (2*256+4)*4             | the vertices twice: x, y
andbuf: .skip   512                     | left & ~right of a long band
