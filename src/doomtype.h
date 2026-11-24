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
//      Simple basic typedefs, isolated here to make it easier
//       separating modules.
//
//-----------------------------------------------------------------------------


#ifndef __DOOMTYPE__
#define __DOOMTYPE__


#ifndef __BYTEBOOL__
#define __BYTEBOOL__
// Fixed to use builtin bool type with C++.
#ifdef __cplusplus
typedef bool boolean;
#else
typedef enum {false, true} boolean;
#endif
typedef unsigned char byte;
#endif


// Limits alias
#include <limits.h>

#define MAXCHAR         ((char)CHAR_MAX)
#define MINCHAR         ((char)CHAR_MIN)

#define MAXSHORT        ((short)SHRT_MAX)
#define MINSHORT        ((short)SHRT_MIN)

#define MAXINT          ((int)INT_MAX)
#define MININT          ((int)INT_MIN)

#define MAXLONG         ((long)LONG_MAX)
#define MINLONG         ((long)LONG_MIN)


// Placement hooks for platforms with fast on-chip RAM, empty by default. A platform header (-include) may
// define them as section/noinline attributes; the engine only marks the hot renderer state.
// SRAM_HOT, SRAM_HOT1, SRAM_HOT3: hot globals by priority (scalars, clip arrays, larger tables), only on
// variables WITHOUT an initialiser (such sections are zeroed, not loaded).
// SRAM_NOINLINE: keeps a hot function out of line (LTO) so the platform's linker script can place it.
// FAST_BSS: hot scratch buffers of the FAST_* drawer options.
#ifndef SRAM_HOT
#define SRAM_HOT
#endif
#ifndef SRAM_HOT1
#define SRAM_HOT1
#endif
#ifndef SRAM_HOT3
#define SRAM_HOT3
#endif
#ifndef SRAM_NOINLINE
#define SRAM_NOINLINE
#endif
#ifndef FAST_BSS
#define FAST_BSS
#endif

#endif
//-----------------------------------------------------------------------------
//
// $Log:$
//
//-----------------------------------------------------------------------------
