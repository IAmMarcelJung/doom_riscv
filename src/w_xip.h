// w_xip.h — WAD_XIP: lumps read in place from the WAD in boot flash (XIP) instead of being
// copied into zone memory (PSRAM). Such pointers must never reach Z_ChangeTag/Z_Free.
#ifndef W_XIP_H
#define W_XIP_H

#include "doomtype.h"

// WAD_XIP bit mask (Makefile): which lump ranges stay in flash.
#define WAD_XIP_FLATS   1   // F_START..F_END (spans)
#define WAD_XIP_PATCHES 2   // P_START..P_END (wall columns, incl. single-patch textures)
#define WAD_XIP_SPRITES 4   // S_START..S_END (things, weapons)
#define XIP_RANGE_MASK  7
#ifndef WAD_FAB
#define WAD_FAB 0
#endif
// WAD_FAB (same range bits): copied into the fabric code window on first use; 8 = COLORMAP too.
#define WAD_FAB_COLORMAP 8

#define WAD_FAB_COMPOSITES 16

void W_FabEnable(void);
// Copy len bytes into the fabric window (line-aligned); NULL when full or before W_FabEnable.
void *W_FabStore(const void *src, int len);

boolean W_LumpInFlash(int lump);

#endif
