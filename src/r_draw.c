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
// $Log:$
//
// DESCRIPTION:
//      The actual span/column drawing functions.
//      Here find the main potential for optimization,
//       e.g. inline assembly, different algorithms.
//
//-----------------------------------------------------------------------------

static const char __attribute__((unused))
rcsid[] = "$Id: r_draw.c,v 1.4 1997/02/03 16:47:55 b1 Exp $";


#include <stdint.h>

#include "doomdef.h"

#include "i_system.h"
#include "z_zone.h"
#include "w_wad.h"

#include "r_local.h"

// Needs access to LFB (guess what).
#include "v_video.h"

// State.
#include "doomstat.h"

// greyhound: low-detail drawers fill only the shown column + rows (r_rows.h).
#include "r_rows.h"
#if FB_RENDER
#include "fb_screen.h"   // the platform's framebuffer render target

// FB_RENDER: each low-detail drawer has an fb twin: the destination is the fb (one byte per shown pixel, row
// stride FB_WIDTH, palette_map applied), chosen per call by fb_view (set per frame in I_UpdateNoBlit).
// A drawn row k is fb row FB_VIEW_Y0 + k; the 1/2/2 row pattern only steps the texture coordinate.
#define FB_COL(dc_xcol)     (((unsigned)viewwindowx >> 1) + (unsigned)(dc_xcol))
#define FB_DEST(first, col) FB_Px((unsigned)(FB_VIEW_Y0 + DRAWN_BEFORE((unsigned)(first))), FB_COL(col))

#if DITHER
// DITHER: 4 palette maps (palette_dmap, built in I_SetPalette with Bayer offsets) selected by (fb row & 1, fb col & 1):
// a column walks down one fb row per drawn row (toggle the row bit), a span walks one fb column per pixel.
#define FB_MAP_ROW_TOGGLE (2u << DITHER_MAP_SHIFT)
#define FB_MAP_COL_TOGGLE (1u << DITHER_MAP_SHIFT)
#define FB_MAP_OFS(row, col) (((((unsigned)(row) & 1u) << 1) | ((unsigned)(col) & 1u)) << DITHER_MAP_SHIFT)
#define FB_PAL(ofs, idx) palette_dmap[(ofs) + (idx)]
#else
#define FB_MAP_OFS(row, col) 0u
#define FB_PAL(ofs, idx) palette_map[idx]
#define FB_MAP_ROW_TOGGLE 0u
#define FB_MAP_COL_TOGGLE 0u
#endif
#endif

#define TEX_HEIGHT_MASK 127   // wall/sprite column texel index wraps at 128
#define FUZZ_COLORMAP   6     // fuzz darkens with colormap 6 of 0-31
#define COLORMAP_SIZE   256
#define FUZZ_DARK_INDEX 0     // black: fuzz without fb reads (FB_RENDER, FB_READS=0)
#define FLAT_BITS       6     // flats are 64x64
#define FLAT_MASK       ((1 << FLAT_BITS) - 1)

// Drawer speed-ups, all default 0 (same pixels): FAST_COL (column loops unrolled; low detail: needs
// LOW_DETAIL_PAIR and RENDER_ALL_ROWS), FAST_COLSRC=n (magnified columns read from a FAST_BSS copy), FAST_COLNOMASK
// (no texel wrap mask when a column does not wrap), FAST_SPAN (spans with word stores; low detail: LOW_DETAIL_PAIR).
// LOW_DETAIL_PAIR=1: low detail fills both screen columns of a pair, for displays that show all 320 columns.
// Default 0: only the shown column (dc_x << LOW_DETAIL_SHIFT).
#ifndef LOW_DETAIL_PAIR
#define LOW_DETAIL_PAIR 0
#endif
#if LOW_DETAIL_PAIR
#define LOW_PUT(d, v) do { byte low_px_ = (v); (d)[0] = low_px_; (d)[1] = low_px_; } while (0)
#else
#define LOW_PUT(d, v) (*(d) = (v))
#endif


// ?
#define MAXWIDTH                        1120
#define MAXHEIGHT                       832

// status bar height at bottom of screen
#define SBARHEIGHT              32

//
// All drawing to the view buffer is accomplished in this file.
// The other refresh files only know about ccordinates,
//  not the architecture of the frame buffer.
// Conveniently, the frame buffer is a linear one,
//  and we need only the base address,
//  and the total size == width*height*depth/8.,
//


byte*           viewimage;
SRAM_HOT int             viewwidth;
int             scaledviewwidth;
SRAM_HOT int             viewheight;
SRAM_HOT int             viewwindowx;
SRAM_HOT int             viewwindowy;

// Color tables for different players,
//  translate a limited part to another
//  (color ramps used for  suit colors).
//
byte            translations[3][256];




//
// R_DrawColumn
// Source is the top of the column to scale.
//
SRAM_HOT lighttable_t*           dc_colormap;
SRAM_HOT int                     dc_x;
SRAM_HOT int                     dc_yl;
SRAM_HOT int                     dc_yh;
SRAM_HOT fixed_t                 dc_iscale;
SRAM_HOT fixed_t                 dc_texturemid;

// first pixel in a column (possibly virtual)
SRAM_HOT byte*                   dc_source;

// just for profiling
int                     dccount;

//
// A column is a vertical slice/span from a wall texture that,
//  given the DOOM style restrictions on the view orientation,
//  will always have constant z depth.
// Thus a special case loop for very fast rendering can
//  be used. It has also been used with Wolfenstein 3D.
//
void R_DrawColumn (void)
{
    int                 count;
    byte*               dest;
    fixed_t             frac;
    fixed_t             fracstep;

    count = dc_yh - dc_yl;

    // Zero length, column does not exceed a pixel.
    if (count < 0)
        return;

#ifdef RANGECHECK
    if ((unsigned)dc_x >= SCREENWIDTH
        || dc_yl < 0
        || dc_yh >= SCREENHEIGHT)
        I_Error ("R_DrawColumn: %i to %i at %i", dc_yl, dc_yh, dc_x);
#endif

    // Framebuffer destination address.
    dest = screens[0] + (viewwindowy + dc_yl) * SCREENWIDTH + (viewwindowx + dc_x);

    // Determine scaling,
    //  which is the only mapping to be done.
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl-centery)*fracstep;

#if FAST_COL
    // FAST_COL: same pixels, loop unrolled 4x (fewer instruction fetches per pixel)
    {
        const byte *src = dc_source, *cmap = dc_colormap;
        int n = count + 1;
#if FAST_COLSRC
        // FAST_COLSRC=n: magnified column of >= n pixels (step <= 3/4 texel per pixel): copy the used texel range
        // into FAST_BSS with word loads first (slow memory: ~1 access per 4 texels instead of 1 per pixel). The
        // indices read stay the same.
        if (n >= FAST_COLSRC && fracstep <= (FRACUNIT * 3) / 4) {
            static byte colbuf[136] FAST_BSS __attribute__((aligned(4)));
            int i0 = frac >> FRACBITS, i1 = (frac + count * fracstep) >> FRACBITS;
            int lo, hi;
            if ((i0 & ~127) == (i1 & ~127)) { lo = i0 & 127; hi = i1 & 127; }
            else { lo = 0; hi = 127; }
            uintptr_t a0 = (uintptr_t)(src + lo) & ~(uintptr_t)3, a1 = (uintptr_t)(src + hi) & ~(uintptr_t)3;
            const uint32_t *ps = (const uint32_t *)a0;
            uint32_t *pd = (uint32_t *)colbuf;
            for (uintptr_t a = a0; a <= a1; a += 4)
                *pd++ = *ps++;
            src = colbuf + ((uintptr_t)src - a0);
        }
#endif
#if FAST_COLNOMASK
        // FAST_COLNOMASK: no texture wrap inside this column (all indices in one 128 block): no &127 mask
        {
            int i0 = frac >> FRACBITS, i1 = (frac + count * fracstep) >> FRACBITS;
            if ((i0 & ~127) == (i1 & ~127)) {
                const byte *s2 = (const byte *)((uintptr_t)src - (uintptr_t)(i0 & ~127));
                while (n >= 4) {
                    dest[0]             = cmap[s2[frac>>FRACBITS]]; frac += fracstep;
                    dest[SCREENWIDTH]   = cmap[s2[frac>>FRACBITS]]; frac += fracstep;
                    dest[2*SCREENWIDTH] = cmap[s2[frac>>FRACBITS]]; frac += fracstep;
                    dest[3*SCREENWIDTH] = cmap[s2[frac>>FRACBITS]]; frac += fracstep;
                    dest += 4*SCREENWIDTH;
                    n -= 4;
                }
                while (n > 0) {
                    *dest = cmap[s2[frac>>FRACBITS]]; frac += fracstep;
                    dest += SCREENWIDTH;
                    n--;
                }
                return;
            }
        }
#endif
        while (n >= 4) {
            dest[0]             = cmap[src[(frac>>FRACBITS)&127]]; frac += fracstep;
            dest[SCREENWIDTH]   = cmap[src[(frac>>FRACBITS)&127]]; frac += fracstep;
            dest[2*SCREENWIDTH] = cmap[src[(frac>>FRACBITS)&127]]; frac += fracstep;
            dest[3*SCREENWIDTH] = cmap[src[(frac>>FRACBITS)&127]]; frac += fracstep;
            dest += 4*SCREENWIDTH;
            n -= 4;
        }
        while (n > 0) {
            *dest = cmap[src[(frac>>FRACBITS)&127]]; frac += fracstep;
            dest += SCREENWIDTH;
            n--;
        }
        return;
    }
#endif

    // Inner loop that does the actual texture mapping,
    //  e.g. a DDA-lile scaling.
    // This is as fast as it gets.
    do
    {
        // Re-map color indices from wall texture column
        //  using a lighting/special effects LUT.
        *dest = dc_colormap[dc_source[(frac>>FRACBITS)&127]];

        dest += SCREENWIDTH;
        frac += fracstep;

    } while (count--);
}



#if FB_RENDER
// screens[0] path (wipes, menu, automap frames): out of line, so the fb path alone sits in SRAM.
static void R_DrawColumnLowScr (void) __attribute__((noinline));
#endif

// Low detail: only screen column dc_x << 1 (the one shown; LOW_DETAIL_PAIR: and its neighbour) and the shown rows.
void R_DrawColumnLow (void)
{
#if FB_RENDER
    rowspan_t           rows;
    int                 count;
    unsigned            pat;
    fixed_t             frac;
    fixed_t             fracstep;

    if (fb_view)
    {
        volatile byte*  fdest;
        unsigned        mo;

        rows = R_DrawnRows(viewwindowy + dc_yl, viewwindowy + dc_yh);
        count = rows.count;
        if (count <= 0)
            return;
        fdest = FB_DEST(rows.first, dc_x);
        mo = FB_MAP_OFS(FB_VIEW_Y0 + DRAWN_BEFORE((unsigned)rows.first), FB_COL(dc_x));
        fracstep = dc_iscale;
        frac = dc_texturemid + (rows.first - viewwindowy - centery) * fracstep;
        pat = rows.pat;
        do
        {
            unsigned s;

            *fdest = FB_PAL(mo, dc_colormap[dc_source[(frac>>FRACBITS)&TEX_HEIGHT_MASK]]);
            mo ^= FB_MAP_ROW_TOGGLE;
            s = R_NextRowShift(&pat);
            fdest += FB_WIDTH;
            frac += fracstep << s;
        } while (--count);
        return;
    }
    R_DrawColumnLowScr();
}

static void R_DrawColumnLowScr (void)
{
#endif
    rowspan_t           rows;
    int                 count;
    unsigned            pat;
    byte*               dest;
    fixed_t             frac;
    fixed_t             fracstep;

    rows = R_DrawnRows(viewwindowy + dc_yl, viewwindowy + dc_yh);
    count = rows.count;
    if (count <= 0)
        return;

    dest = screens[0] + rows.first * SCREENWIDTH + viewwindowx + (dc_x << LOW_DETAIL_SHIFT);
    fracstep = dc_iscale;
    frac = dc_texturemid + (rows.first - viewwindowy - centery) * fracstep;
    pat = rows.pat;

#if FAST_COL && LOW_DETAIL_PAIR && defined(RENDER_ALL_ROWS)
    // FAST_COL (pairs, every row): same pixels, the pixel pair as one 16-bit store (dest is even: viewwindowx and
    // dc_x << 1 are even)
    if ((((uintptr_t)dest) & 1) == 0) {
        const byte *src = dc_source, *cmap = dc_colormap;
        int n = count;
        (void)pat;
        while (n >= 2) {
            unsigned p = cmap[src[(frac>>FRACBITS)&TEX_HEIGHT_MASK]]; frac += fracstep;
            unsigned q = cmap[src[(frac>>FRACBITS)&TEX_HEIGHT_MASK]]; frac += fracstep;
            *(uint16_t *)dest = (uint16_t)(p | (p << 8));
            *(uint16_t *)(dest + SCREENWIDTH) = (uint16_t)(q | (q << 8));
            dest += 2*SCREENWIDTH;
            n -= 2;
        }
        if (n) {
            unsigned p = cmap[src[(frac>>FRACBITS)&TEX_HEIGHT_MASK]];
            *(uint16_t *)dest = (uint16_t)(p | (p << 8));
        }
        return;
    }
#endif
#if COL_UNROLL_PERIOD && DRAW_ROW_PERIOD == 3
    // Unrolled over the row-step period (slow cores: fewer insns per pixel), fixed steps per phase.
    {
        const byte *src = dc_source, *cmap = dc_colormap;
        const unsigned s0 = pat & 1u, s1 = (pat >> 1) & 1u, s2 = (pat >> 2) & 1u;
        const int d0 = SCREENWIDTH << s0, d1 = SCREENWIDTH << s1, d2 = SCREENWIDTH << s2;
        const fixed_t f0 = fracstep << s0, f1 = fracstep << s1, f2 = fracstep << s2;
#define COL_PIX(d, f) do { LOW_PUT(dest, cmap[src[(frac >> FRACBITS) & TEX_HEIGHT_MASK]]); dest += (d); frac += (f); } while (0)
        while (count >= DRAW_ROW_PERIOD) {
            COL_PIX(d0, f0);
            COL_PIX(d1, f1);
            COL_PIX(d2, f2);
            count -= DRAW_ROW_PERIOD;
        }
        if (count) {
            COL_PIX(d0, f0);
            if (count > 1)
                COL_PIX(d1, f1);
        }
#undef COL_PIX
    }
#else
    do
    {
        unsigned s;

        LOW_PUT(dest, dc_colormap[dc_source[(frac>>FRACBITS)&TEX_HEIGHT_MASK]]);
        s = R_NextRowShift(&pat);
        dest += SCREENWIDTH << s;
        frac += fracstep << s;
    } while (--count);
#endif
}


//
// Spectre/Invisibility.
//
#define FUZZTABLE               50
#define FUZZOFF (SCREENWIDTH)


int     fuzzoffset[FUZZTABLE] =
{
    FUZZOFF,-FUZZOFF,FUZZOFF,-FUZZOFF,FUZZOFF,FUZZOFF,-FUZZOFF,
    FUZZOFF,FUZZOFF,-FUZZOFF,FUZZOFF,FUZZOFF,FUZZOFF,-FUZZOFF,
    FUZZOFF,FUZZOFF,FUZZOFF,-FUZZOFF,-FUZZOFF,-FUZZOFF,-FUZZOFF,
    FUZZOFF,-FUZZOFF,-FUZZOFF,FUZZOFF,FUZZOFF,FUZZOFF,FUZZOFF,-FUZZOFF,
    FUZZOFF,-FUZZOFF,FUZZOFF,FUZZOFF,-FUZZOFF,-FUZZOFF,FUZZOFF,
    FUZZOFF,-FUZZOFF,-FUZZOFF,-FUZZOFF,-FUZZOFF,FUZZOFF,FUZZOFF,
    FUZZOFF,FUZZOFF,-FUZZOFF,FUZZOFF,FUZZOFF,-FUZZOFF,FUZZOFF
};

int     fuzzpos = 0;


//
// Framebuffer postprocessing.
// Creates a fuzzy image by copying pixels
//  from adjacent ones to left and right.
// Used with an all black colormap, this
//  could create the SHADOW effect,
//  i.e. spectres and invisible players.
//
// Low detail: the neighbours are the shown rows above/below.
void R_DrawFuzzColumnLow (void)
{
    rowspan_t           rows;
    int                 count;
    unsigned            pat;
    byte*               dest;

    if (dc_yl < ROW_STEP_MAX)
        dc_yl = ROW_STEP_MAX;
    if (dc_yh > viewheight - 1 - ROW_STEP_MAX)
        dc_yh = viewheight - 1 - ROW_STEP_MAX;

    rows = R_DrawnRows(viewwindowy + dc_yl, viewwindowy + dc_yh);
    count = rows.count;
    if (count <= 0)
        return;

#if FB_RENDER
    if (fb_view)
    {
        volatile byte*  fdest = FB_DEST(rows.first, dc_x);

        do
        {
#if FB_READS
            // Exact: the fb pixel above/below, darkened (fuzz_map: fb byte -> fb byte of colormap 6).
            extern uint8_t fuzz_map[256];
            int near = fuzzoffset[fuzzpos] > 0 ? FB_WIDTH : -FB_WIDTH;

            *fdest = fuzz_map[fdest[near]];
#else
            // No fb reads: dark pixels on the fuzz pattern, the view shows through the others.
            if (fuzzoffset[fuzzpos] > 0)
                *fdest = palette_map[FUZZ_DARK_INDEX];
#endif
            if (++fuzzpos == FUZZTABLE)
                fuzzpos = 0;
            fdest += FB_WIDTH;
        } while (--count);
        return;
    }
#endif
    dest = screens[0] + rows.first * SCREENWIDTH + viewwindowx + (dc_x << LOW_DETAIL_SHIFT);
    pat = rows.pat;

    do
    {
        int near = fuzzoffset[fuzzpos] > 0 ? SCREENWIDTH << (pat & 1u)
                                           : -(SCREENWIDTH << R_PrevRowShift(pat));

        *dest = colormaps[FUZZ_COLORMAP*COLORMAP_SIZE+dest[near]];
#if LOW_DETAIL_PAIR
        dest[1] = colormaps[FUZZ_COLORMAP*COLORMAP_SIZE+dest[1+near]];
#endif
        if (++fuzzpos == FUZZTABLE)
            fuzzpos = 0;
        dest += SCREENWIDTH << R_NextRowShift(&pat);
    } while (--count);
}

void R_DrawFuzzColumn (void)
{
    int                 count;
    byte*               dest;
    fixed_t             frac;
    fixed_t             fracstep;

    if (detailshift || LOW_DRAWERS_ALWAYS)
    {
        R_DrawFuzzColumnLow ();
        return;
    }

    // Adjust borders. Low...
    if (!dc_yl)
        dc_yl = 1;

    // .. and high.
    if (dc_yh == viewheight-1)
        dc_yh = viewheight - 2;

    count = dc_yh - dc_yl;

    // Zero length.
    if (count < 0)
        return;


#ifdef RANGECHECK
    if ((unsigned)dc_x >= SCREENWIDTH
        || dc_yl < 0 || dc_yh >= SCREENHEIGHT)
    {
        I_Error ("R_DrawFuzzColumn: %i to %i at %i",
                 dc_yl, dc_yh, dc_x);
    }
#endif


    // Keep till detailshift bug in blocky mode fixed,
    //  or blocky mode removed.
    /* WATCOM code
    if (detailshift)
    {
        if (dc_x & 1)
        {
            outpw (GC_INDEX,GC_READMAP+(2<<8) );
            outp (SC_INDEX+1,12);
        }
        else
        {
            outpw (GC_INDEX,GC_READMAP);
            outp (SC_INDEX+1,3);
        }
        dest = destview + dc_yl*80 + (dc_x>>1);
    }
    else
    {
        outpw (GC_INDEX,GC_READMAP+((dc_x&3)<<8) );
        outp (SC_INDEX+1,1<<(dc_x&3));
        dest = destview + dc_yl*80 + (dc_x>>2);
    }*/


    // Does not work with blocky mode.
    dest = screens[0] + (viewwindowy + dc_yl) * SCREENWIDTH + (viewwindowx + dc_x);

    // Looks familiar.
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl-centery)*fracstep;

    // Looks like an attempt at dithering,
    //  using the colormap #6 (of 0-31, a bit
    //  brighter than average).
    do
    {
        // Lookup framebuffer, and retrieve
        //  a pixel that is either one column
        //  left or right of the current one.
        // Add index from colormap to index.
        *dest = colormaps[6*256+dest[fuzzoffset[fuzzpos]]];

        // Clamp table lookup index.
        if (++fuzzpos == FUZZTABLE)
            fuzzpos = 0;

        dest += SCREENWIDTH;

        frac += fracstep;
    } while (count--);
}




//
// R_DrawTranslatedColumn
// Used to draw player sprites
//  with the green colorramp mapped to others.
// Could be used with different translation
//  tables, e.g. the lighter colored version
//  of the BaronOfHell, the HellKnight, uses
//  identical sprites, kinda brightened up.
//
SRAM_HOT byte*   dc_translation;
byte*   translationtables;

void R_DrawTranslatedColumnLow (void)
{
    rowspan_t           rows;
    int                 count;
    unsigned            pat;
    byte*               dest;
    fixed_t             frac;
    fixed_t             fracstep;

#if FB_RENDER
    if (fb_view)
    {
        volatile byte*  fdest;
        unsigned        mo;

        rows = R_DrawnRows(viewwindowy + dc_yl, viewwindowy + dc_yh);
        count = rows.count;
        if (count <= 0)
            return;
        fdest = FB_DEST(rows.first, dc_x);
        mo = FB_MAP_OFS(FB_VIEW_Y0 + DRAWN_BEFORE((unsigned)rows.first), FB_COL(dc_x));
        fracstep = dc_iscale;
        frac = dc_texturemid + (rows.first - viewwindowy - centery) * fracstep;
        pat = rows.pat;
        do
        {
            unsigned s;

            *fdest = FB_PAL(mo, dc_colormap[dc_translation[dc_source[frac>>FRACBITS]]]);
            mo ^= FB_MAP_ROW_TOGGLE;
            s = R_NextRowShift(&pat);
            fdest += FB_WIDTH;
            frac += fracstep << s;
        } while (--count);
        return;
    }
#endif
    rows = R_DrawnRows(viewwindowy + dc_yl, viewwindowy + dc_yh);
    count = rows.count;
    if (count <= 0)
        return;

    dest = screens[0] + rows.first * SCREENWIDTH + viewwindowx + (dc_x << LOW_DETAIL_SHIFT);
    fracstep = dc_iscale;
    frac = dc_texturemid + (rows.first - viewwindowy - centery) * fracstep;
    pat = rows.pat;

    do
    {
        unsigned s;

        LOW_PUT(dest, dc_colormap[dc_translation[dc_source[frac>>FRACBITS]]]);
        s = R_NextRowShift(&pat);
        dest += SCREENWIDTH << s;
        frac += fracstep << s;
    } while (--count);
}

void R_DrawTranslatedColumn (void)
{
    int                 count;
    byte*               dest;
    fixed_t             frac;
    fixed_t             fracstep;

    // r_things.c calls this directly, also in low detail.
    if (detailshift || LOW_DRAWERS_ALWAYS)
    {
        R_DrawTranslatedColumnLow ();
        return;
    }

    count = dc_yh - dc_yl;
    if (count < 0)
        return;

#ifdef RANGECHECK
    if ((unsigned)dc_x >= SCREENWIDTH
        || dc_yl < 0
        || dc_yh >= SCREENHEIGHT)
    {
        I_Error ( "R_DrawColumn: %i to %i at %i",
                  dc_yl, dc_yh, dc_x);
    }

#endif


    // WATCOM VGA specific.
    /* Keep for fixing.
    if (detailshift)
    {
        if (dc_x & 1)
            outp (SC_INDEX+1,12);
        else
            outp (SC_INDEX+1,3);

        dest = destview + dc_yl*80 + (dc_x>>1);
    }
    else
    {
        outp (SC_INDEX+1,1<<(dc_x&3));

        dest = destview + dc_yl*80 + (dc_x>>2);
    }*/


    // FIXME. As above.
    dest = screens[0] + (viewwindowy + dc_yl) * SCREENWIDTH + (viewwindowx + dc_x);

    // Looks familiar.
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl-centery)*fracstep;

    // Here we do an additional index re-mapping.
    do
    {
        // Translation tables are used
        //  to map certain colorramps to other ones,
        //  used with PLAY sprites.
        // Thus the "green" ramp of the player 0 sprite
        //  is mapped to gray, red, black/indigo.
        *dest = dc_colormap[dc_translation[dc_source[frac>>FRACBITS]]];
        dest += SCREENWIDTH;

        frac += fracstep;
    } while (count--);
}




//
// R_InitTranslationTables
// Creates the translation tables to map
//  the green color ramp to gray, brown, red.
// Assumes a given structure of the PLAYPAL.
// Could be read from a lump instead.
//
void R_InitTranslationTables (void)
{
    int         i;

    translationtables = Z_Malloc (256*3+255, PU_STATIC, 0);
    translationtables = (byte *)(( (int)translationtables + 255 )& ~255);

    // translate just the 16 green colors
    for (i=0 ; i<256 ; i++)
    {
        if (i >= 0x70 && i<= 0x7f)
        {
            // map green ramp to gray, brown, red
            translationtables[i] = 0x60 + (i&0xf);
            translationtables [i+256] = 0x40 + (i&0xf);
            translationtables [i+512] = 0x20 + (i&0xf);
        }
        else
        {
            // Keep all other colors as is.
            translationtables[i] = translationtables[i+256]
                = translationtables[i+512] = i;
        }
    }
}




//
// R_DrawSpan
// With DOOM style restrictions on view orientation,
//  the floors and ceilings consist of horizontal slices
//  or spans with constant z depth.
// However, rotation around the world z axis is possible,
//  thus this mapping, while simpler and faster than
//  perspective correct texture mapping, has to traverse
//  the texture at an angle in all but a few cases.
// In consequence, flats are not stored by column (like walls),
//  and the inner loop has to step in texture space u and v.
//
SRAM_HOT int                     ds_y;
SRAM_HOT int                     ds_x1;
SRAM_HOT int                     ds_x2;

SRAM_HOT lighttable_t*           ds_colormap;

SRAM_HOT fixed_t                 ds_xfrac;
SRAM_HOT fixed_t                 ds_yfrac;
SRAM_HOT fixed_t                 ds_xstep;
SRAM_HOT fixed_t                 ds_ystep;

// start of a 64*64 tile image
SRAM_HOT byte*                   ds_source;

// just for profiling
int                     dscount;


//
// Draws the actual span.
void R_DrawSpan (void)
{
    fixed_t             xfrac;
    fixed_t             yfrac;
    byte*               dest;
    int                 count;
    int                 spot;

#ifdef RANGECHECK
    if (ds_x2 < ds_x1
        || ds_x1<0
        || ds_x2>=SCREENWIDTH
        || (unsigned)ds_y>SCREENHEIGHT)
    {
        I_Error( "R_DrawSpan: %i to %i at %i",
                 ds_x1,ds_x2,ds_y);
    }
//      dscount++;
#endif


    xfrac = ds_xfrac;
    yfrac = ds_yfrac;

    dest = screens[0] + (viewwindowy + ds_y) * SCREENWIDTH + (viewwindowx + ds_x1);

    // We do not check for zero spans here?
    count = ds_x2 - ds_x1;

#if FAST_SPAN
    // FAST_SPAN: same pixels, 4 per 32-bit store (memories where a store costs the same for 1 or 4 bytes)
    {
        const byte *src = ds_source, *cmap = ds_colormap;
        fixed_t xstep = ds_xstep, ystep = ds_ystep;
        int n = count + 1;
#define SPAN_PIX(p) do { spot = ((yfrac>>(16-6))&(63*64)) + ((xfrac>>16)&63); \
                         p = cmap[src[spot]]; xfrac += xstep; yfrac += ystep; } while (0)
        while (n > 0 && ((uintptr_t)dest & 3)) {
            unsigned p; SPAN_PIX(p); *dest++ = (byte)p; n--;
        }
        while (n >= 4) {
            unsigned p0, p1, p2, p3;
            SPAN_PIX(p0); SPAN_PIX(p1); SPAN_PIX(p2); SPAN_PIX(p3);
            *(uint32_t *)dest = p0 | (p1 << 8) | (p2 << 16) | (p3 << 24);
            dest += 4; n -= 4;
        }
        while (n > 0) {
            unsigned p; SPAN_PIX(p); *dest++ = (byte)p; n--;
        }
#undef SPAN_PIX
        return;
    }
#endif

    do
    {
        // Current texture index in u,v.
        spot = ((yfrac>>(16-6))&(63*64)) + ((xfrac>>16)&63);

        // Lookup pixel from flat texture tile,
        //  re-index using light/colormap.
        *dest++ = ds_colormap[ds_source[spot]];

        // Next step in u,v.
        xfrac += ds_xstep;
        yfrac += ds_ystep;

    } while (count--);
}



//
// Again..
//
#if FB_RENDER
// screens[0] path: out of line, as R_DrawColumnLowScr.
static void R_DrawSpanLowScr (void) __attribute__((noinline));
#endif

// Low detail: only the shown (even) screen columns (LOW_DETAIL_PAIR: both); R_MapPlane skips hidden rows.
void R_DrawSpanLow (void)
{
    fixed_t             xfrac;
    fixed_t             yfrac;
    int                 count;
    int                 spot;

#if FB_RENDER
    if (fb_view)
    {
        volatile byte*  fdest = FB_DEST(viewwindowy + ds_y, ds_x1);
        unsigned        mo = FB_MAP_OFS(FB_VIEW_Y0 + DRAWN_BEFORE((unsigned)(viewwindowy + ds_y)), FB_COL(ds_x1));

        xfrac = ds_xfrac;
        yfrac = ds_yfrac;
        count = ds_x2 - ds_x1;
        do
        {
            spot = ((yfrac>>(FRACBITS-FLAT_BITS))&(FLAT_MASK<<FLAT_BITS)) + ((xfrac>>FRACBITS)&FLAT_MASK);
            *fdest++ = FB_PAL(mo, ds_colormap[ds_source[spot]]);
            mo ^= FB_MAP_COL_TOGGLE;
            xfrac += ds_xstep;
            yfrac += ds_ystep;
        } while (count--);
        return;
    }
    R_DrawSpanLowScr();
}

static void R_DrawSpanLowScr (void)
{
    fixed_t             xfrac;
    fixed_t             yfrac;
    int                 count;
    int                 spot;
#endif
    byte*               dest;

    xfrac = ds_xfrac;
    yfrac = ds_yfrac;
    dest = screens[0] + (viewwindowy + ds_y) * SCREENWIDTH + viewwindowx + (ds_x1 << LOW_DETAIL_SHIFT);
    count = ds_x2 - ds_x1;

#if FAST_SPAN && LOW_DETAIL_PAIR
    // FAST_SPAN (pairs): same pixels, two pairs per 32-bit store
    if ((((uintptr_t)dest) & 1) == 0) {
        const byte *src = ds_source, *cmap = ds_colormap;
        fixed_t xstep = ds_xstep, ystep = ds_ystep;
        int n = count + 1;   // pairs
#define SPANL_PIX(p) do { spot = ((yfrac>>(FRACBITS-FLAT_BITS))&(FLAT_MASK<<FLAT_BITS)) + ((xfrac>>FRACBITS)&FLAT_MASK); \
                          p = cmap[src[spot]]; p |= p << 8; xfrac += xstep; yfrac += ystep; } while (0)
        if (n > 0 && (((uintptr_t)dest) & 2)) {
            unsigned p; SPANL_PIX(p); *(uint16_t *)dest = (uint16_t)p; dest += 2; n--;
        }
        while (n >= 2) {
            unsigned p, q; SPANL_PIX(p); SPANL_PIX(q);
            *(uint32_t *)dest = p | (q << 16);
            dest += 4; n -= 2;
        }
        if (n > 0) {
            unsigned p; SPANL_PIX(p); *(uint16_t *)dest = (uint16_t)p;
        }
#undef SPANL_PIX
        return;
    }
#endif
    do
    {
        spot = ((yfrac>>(FRACBITS-FLAT_BITS))&(FLAT_MASK<<FLAT_BITS)) + ((xfrac>>FRACBITS)&FLAT_MASK);
        LOW_PUT(dest, ds_colormap[ds_source[spot]]);
        dest += LOW_COL_STEP;

        xfrac += ds_xstep;
        yfrac += ds_ystep;

    } while (count--);
}

//
// R_InitBuffer
// Creats lookup tables that avoid
//  multiplies and other hazzles
//  for getting the framebuffer address
//  of a pixel to draw.
//
void
R_InitBuffer
( int           width,
  int           height )
{
    // Handle resize,
    //  e.g. smaller view windows
    //  with border and/or status bar.
    viewwindowx = (SCREENWIDTH-width) >> 1;

    // Samw with base row offset.
    if (width == SCREENWIDTH)
        viewwindowy = 0;
    else
        viewwindowy = (SCREENHEIGHT-SBARHEIGHT-height) >> 1;
}




//
// R_FillBackScreen
// Fills the back screen with a pattern
//  for variable screen sizes
// Also draws a beveled edge.
//
void R_FillBackScreen (void)
{
    byte*       src;
    byte*       dest;
    int         x;
    int         y;
    patch_t*    patch;

    // DOOM border patch.
    char        name1[] = "FLOOR7_2";

    // DOOM II border patch.
    char        name2[] = "GRNROCK";

    char*       name;

    if (scaledviewwidth == 320)
        return;

    if ( gamemode == commercial)
        name = name2;
    else
        name = name1;

    src = W_CacheLumpName (name, PU_CACHE);
    dest = screens[1];

    for (y=0 ; y<SCREENHEIGHT-SBARHEIGHT ; y++)
    {
        for (x=0 ; x<SCREENWIDTH/64 ; x++)
        {
            memcpy (dest, src+((y&63)<<6), 64);
            dest += 64;
        }

        if (SCREENWIDTH&63)
        {
            memcpy (dest, src+((y&63)<<6), SCREENWIDTH&63);
            dest += (SCREENWIDTH&63);
        }
    }

    patch = W_CacheLumpName ("brdr_t",PU_CACHE);

    for (x=0 ; x<scaledviewwidth ; x+=8)
        V_DrawPatch (viewwindowx+x,viewwindowy-8,1,patch);
    patch = W_CacheLumpName ("brdr_b",PU_CACHE);

    for (x=0 ; x<scaledviewwidth ; x+=8)
        V_DrawPatch (viewwindowx+x,viewwindowy+viewheight,1,patch);
    patch = W_CacheLumpName ("brdr_l",PU_CACHE);

    for (y=0 ; y<viewheight ; y+=8)
        V_DrawPatch (viewwindowx-8,viewwindowy+y,1,patch);
    patch = W_CacheLumpName ("brdr_r",PU_CACHE);

    for (y=0 ; y<viewheight ; y+=8)
        V_DrawPatch (viewwindowx+scaledviewwidth,viewwindowy+y,1,patch);


    // Draw beveled edge.
    V_DrawPatch (viewwindowx-8,
                 viewwindowy-8,
                 1,
                 W_CacheLumpName ("brdr_tl",PU_CACHE));

    V_DrawPatch (viewwindowx+scaledviewwidth,
                 viewwindowy-8,
                 1,
                 W_CacheLumpName ("brdr_tr",PU_CACHE));

    V_DrawPatch (viewwindowx-8,
                 viewwindowy+viewheight,
                 1,
                 W_CacheLumpName ("brdr_bl",PU_CACHE));

    V_DrawPatch (viewwindowx+scaledviewwidth,
                 viewwindowy+viewheight,
                 1,
                 W_CacheLumpName ("brdr_br",PU_CACHE));
}


//
// Copy a screen buffer.
//
void
R_VideoErase
( unsigned      ofs,
  int           count )
{
  // LFB copy.
  // This might not be a good idea if memcpy
  //  is not optiomal, e.g. byte by byte on
  //  a 32bit CPU, as GNU GCC/Linux libc did
  //  at one point.
    memcpy (screens[0]+ofs, screens[1]+ofs, count);
#if VIDEO_BORDER_SKIP
    v_border_dirty = 1;
#endif
#if FB_RENDER
    if (FB_Direct())
        FB_BlitRange(screens[1]+ofs, ofs, count);
#endif
}


//
// R_DrawViewBorder
// Draws the border around the view
//  for different size windows?
//
void
V_MarkRect
( int           x,
  int           y,
  int           width,
  int           height );

void R_DrawViewBorder (void)
{
    int         top;
    int         side;
    int         ofs;
    int         i;

    if (scaledviewwidth == SCREENWIDTH)
        return;

    top = ((SCREENHEIGHT-SBARHEIGHT)-viewheight)/2;
    side = (SCREENWIDTH-scaledviewwidth)/2;

    // copy top and one line of left side
    R_VideoErase (0, top*SCREENWIDTH+side);

    // copy one line of right side and bottom
    ofs = (viewheight+top)*SCREENWIDTH-side;
    R_VideoErase (ofs, top*SCREENWIDTH+side);

    // copy sides using wraparound
    ofs = top*SCREENWIDTH + SCREENWIDTH-side;
    side <<= 1;

    for (i=1 ; i<viewheight ; i++)
    {
        R_VideoErase (ofs, side);
        ofs += SCREENWIDTH;
    }

    // ?
    V_MarkRect (0,0,SCREENWIDTH, SCREENHEIGHT-SBARHEIGHT);
}


