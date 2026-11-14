// w_xip.h — WAD_XIP: lumps read in place from the WAD in boot flash (XIP) instead of being
// copied into zone memory (PSRAM). Such pointers must never reach Z_ChangeTag/Z_Free.
#ifndef W_XIP_H
#define W_XIP_H

#include "doomtype.h"

// WAD_XIP bit mask (Makefile): which lump ranges stay in flash.
#define WAD_XIP_FLATS   1   // F_START..F_END (spans)
#define WAD_XIP_PATCHES 2   // P_START..P_END (wall columns, incl. single-patch textures)
#define WAD_XIP_SPRITES 4   // S_START..S_END (things, weapons)

boolean W_LumpInFlash(int lump);

#endif
