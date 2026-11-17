// r_rows.c — ROW_TABLES: the tables behind R_DrawnRows / R_RowDrawn (r_rows.h), no run-time divides.
// Built only by platforms that set ROW_TABLES (not in sources.mk).
#include "r_rows.h"

#if ROW_TABLES
unsigned char r_drawn_before[SCREENHEIGHT + 1];
unsigned char r_draw_row[DRAW_ROWS + 1];
unsigned char r_row_rot[DRAW_ROWS + 1];

void R_InitRowTables(void)
{
    for (unsigned r = 0; r <= SCREENHEIGHT; r++)
        r_drawn_before[r] = (unsigned char)DRAWN_BEFORE(r);
    for (unsigned k = 0; k <= DRAW_ROWS; k++) {
        r_draw_row[k] = (unsigned char)DRAW_ROW(k);
        r_row_rot[k] = (unsigned char)(k % DRAW_ROW_PERIOD);
    }
}
#endif
