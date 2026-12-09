// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 1993-1996 by id Software, Inc.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//      Gamma correction LUT.
//      Functions to draw patches (by post) directly to screen.
//      Functions to blit a block to the screen.
//
//-----------------------------------------------------------------------------


#ifndef __V_VIDEO__
#define __V_VIDEO__

#include "doomtype.h"

#include "doomdef.h"

// Needed because we are refering to patches.
#include "r_data.h"

//
// VIDEO
//

#define CENTERY                 (SCREENHEIGHT/2)


// Screen 0 is the screen updated by I_Update screen.
// Screen 1 is an extra buffer.



extern  byte*           screens[5];

extern  int     dirtybox[4];

extern  byte    gammatable[5][256];
extern  int     usegamma;

// VIDEO_BAR_SKIP: set when screens[0] status bar rows (ST_Y..) may have changed since the platform last sent them
// (V_MarkRect, every screens[0] draw outside the 3D view); the platform clears it when it sends the bar.
#ifndef VIDEO_BAR_SKIP
#define VIDEO_BAR_SKIP 0
#endif
#if VIDEO_BAR_SKIP
extern  int     v_bar_dirty;
#endif
// VIDEO_BORDER_SKIP: set when screens[0] game-area rows (above ST_Y) outside the 3D view window may have changed
// (V_MarkRect outside the window, R_VideoErase, HUD message on/off); the platform clears it when it sends them.
// VIDEO_HUD_FULL: hu_msg_shown = the HUD message is drawn in screens[0] this frame (platform: sharper text rows).
#ifndef VIDEO_BORDER_SKIP
#define VIDEO_BORDER_SKIP 0
#endif
#ifndef VIDEO_HUD_FULL
#define VIDEO_HUD_FULL 0
#endif
#if VIDEO_BORDER_SKIP
extern  int     v_border_dirty;
#endif
#if VIDEO_HUD_FULL
extern  int     hu_msg_shown;
#endif



// Allocates buffer screens, call before R_Init.
void V_Init (void);


void
V_CopyRect
( int           srcx,
  int           srcy,
  int           srcscrn,
  int           width,
  int           height,
  int           destx,
  int           desty,
  int           destscrn );

void
V_DrawPatch
( int           x,
  int           y,
  int           scrn,
  patch_t*      patch);

void
V_DrawPatchDirect
( int           x,
  int           y,
  int           scrn,
  patch_t*      patch );


// Draw a linear block of pixels into the view buffer.
void
V_DrawBlock
( int           x,
  int           y,
  int           scrn,
  int           width,
  int           height,
  byte*         src );

// Reads a linear block of pixels into the view buffer.
void
V_GetBlock
( int           x,
  int           y,
  int           scrn,
  int           width,
  int           height,
  byte*         dest );


void
V_MarkRect
( int           x,
  int           y,
  int           width,
  int           height );

#endif
//-----------------------------------------------------------------------------
//
// $Log:$
//
//-----------------------------------------------------------------------------
