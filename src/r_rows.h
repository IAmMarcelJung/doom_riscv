// r_rows.h — which screens[0] rows the renderer fills. I_FinishUpdate shows Doom row
// k * SCREENHEIGHT / DISPLAY_ROWS on fb row k, so the drawers skip all other rows
// (RENDER_ALL_ROWS: draw every row).
#ifndef R_ROWS_H
#define R_ROWS_H

#include "doomdef.h"

#ifdef VIDEO_FULLSCREEN
#define DISPLAY_ROWS       120
#define DISPLAY_ROW_PERIOD 3    // row steps 1,2,2 repeat (200/120 = 5/3)
#else
#define DISPLAY_ROWS       100
#define DISPLAY_ROW_PERIOD 1    // every 2nd row
#endif

#ifdef RENDER_ALL_ROWS
#define DRAW_ROWS       SCREENHEIGHT
#define DRAW_ROW_PERIOD 1
#else
#define DRAW_ROWS       DISPLAY_ROWS
#define DRAW_ROW_PERIOD DISPLAY_ROW_PERIOD
#endif

// Low detail: Doom column x lands on screen column x << LOW_DETAIL_SHIFT, the one shown.
// RENDER_FULL_COLS: high detail through the low drawers, shift 0 = all 320 columns, row skip kept.
#ifdef RENDER_FULL_COLS
#define LOW_DETAIL_SHIFT 0
#define LOW_DRAWERS_ALWAYS 1
#else
#define LOW_DETAIL_SHIFT 1
#define LOW_DRAWERS_ALWAYS 0
#endif
#define LOW_COL_STEP     (1 << LOW_DETAIL_SHIFT)

// Screen row of drawn row k; number of drawn rows above screen row r.
#define DRAW_ROW(k)        ((k) * SCREENHEIGHT / DRAW_ROWS)
#define DRAWN_BEFORE(r)    (((r) * DRAW_ROWS + SCREENHEIGHT - 1) / SCREENHEIGHT)
// Step from drawn row k to k+1 as a shift: 0 = next row, 1 = two rows down.
#define ROW_SHIFT(k)       (DRAW_ROW((k) + 1) - DRAW_ROW(k) - 1)
#define ROW_PAT_MASK       ((1u << DRAW_ROW_PERIOD) - 1u)
// Shifts of DRAW_ROW_PERIOD steps from drawn row 0, bit j = step j.
#define ROW_PAT0 \
    ((unsigned)(ROW_SHIFT(0) | ROW_SHIFT(1) << 1 | ROW_SHIFT(2) << 2) & ROW_PAT_MASK)
#define ROW_STEP_MAX       ((SCREENHEIGHT + DRAW_ROWS - 1) / DRAW_ROWS)

_Static_assert(DRAW_ROWS <= SCREENHEIGHT && SCREENHEIGHT <= 2 * DRAW_ROWS, "row steps must be 1 or 2");
_Static_assert(DRAW_ROW_PERIOD <= 3, "ROW_PAT0 holds 3 steps");
_Static_assert(DRAW_ROW_PERIOD * SCREENHEIGHT % DRAW_ROWS == 0, "row steps repeat every DRAW_ROW_PERIOD");

#if ROW_TABLES
// Cores without a divider: DRAWN_BEFORE / DRAW_ROW / % DRAW_ROW_PERIOD at run time are libgcc divide calls,
// so R_DrawnRows / R_RowDrawn use tables. The platform builds r_rows.c and calls R_InitRowTables before any drawing.
extern unsigned char r_drawn_before[SCREENHEIGHT + 1];   // DRAWN_BEFORE(r)
extern unsigned char r_draw_row[DRAW_ROWS + 1];          // DRAW_ROW(k)
extern unsigned char r_row_rot[DRAW_ROWS + 1];           // k % DRAW_ROW_PERIOD
void R_InitRowTables(void);
#endif

// Drawn rows within screen rows [r0, r1].
typedef struct {
    int      first;   // screen row of the first one
    int      count;   // <= 0: none
    unsigned pat;     // step shifts from first on, bit 0 first
} rowspan_t;

static inline rowspan_t R_DrawnRows(int r0, int r1)
{
    rowspan_t s = {0, 0, 0};
    // Callers pass empty spans (R_RenderSegLoop: yh far above yl).
    if (r0 < 0)
        r0 = 0;
    if (r1 < r0)
        return s;
#if ROW_TABLES
    unsigned k0 = r_drawn_before[r0];
    unsigned rot = r_row_rot[k0];
    s.first = (int)r_draw_row[k0];
    s.count = (int)r_drawn_before[r1 + 1] - (int)k0;
#else
    unsigned k0 = DRAWN_BEFORE((unsigned)r0);
    unsigned rot = k0 % DRAW_ROW_PERIOD;
    s.first = (int)DRAW_ROW(k0);
    s.count = (int)DRAWN_BEFORE((unsigned)(r1 + 1)) - (int)k0;
#endif
    s.pat = ((ROW_PAT0 >> rot) | (ROW_PAT0 << (DRAW_ROW_PERIOD - rot))) & ROW_PAT_MASK;
    return s;
}

static inline int R_RowDrawn(int r)
{
#if ROW_TABLES
    return r_drawn_before[r + 1] != r_drawn_before[r];
#else
    return DRAWN_BEFORE((unsigned)r + 1u) != DRAWN_BEFORE((unsigned)r);
#endif
}

// Shift of the step to the next drawn row; advances pat.
static inline unsigned R_NextRowShift(unsigned *pat)
{
#if DRAW_ROW_PERIOD == 1
    (void)pat;
    return ROW_PAT0;
#else
    unsigned s = *pat & 1u;
    *pat = (*pat >> 1) | (s << (DRAW_ROW_PERIOD - 1));
    return s;
#endif
}

// Shift of the step from the previous drawn row.
static inline unsigned R_PrevRowShift(unsigned pat)
{
#if DRAW_ROW_PERIOD == 1
    (void)pat;
    return ROW_PAT0;
#else
    return (pat >> (DRAW_ROW_PERIOD - 1)) & 1u;
#endif
}

#endif
