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
//      Fixed point implementation.
//
//-----------------------------------------------------------------------------

static const char __attribute__((unused))
rcsid[] = "$Id: m_bbox.c,v 1.1 1997/02/03 22:45:10 b1 Exp $";


#include "stdlib.h"

#include "doomtype.h"
#include "i_system.h"

#ifdef __GNUG__
#pragma implementation "m_fixed.h"
#endif
#include "m_fixed.h"




// Fixme. __USE_C_FIXED__ or something.

// FIXEDMUL_EXTERN: the platform provides FixedMul (bit-exact), e.g. for a core without a multiplier.
#if !FIXEDMUL_EXTERN
fixed_t
FixedMul
( fixed_t       a,
  fixed_t       b )
{
    return ((long long) a * (long long) b) >> FRACBITS;
}
#endif



// FIXEDDIV_SHIFT: FixedDiv by a shift-subtract divide (up to 32 steps) instead of the generic 64-bit libgcc
// division (__divdi3), for cores without a divide instruction (default there). Same quotients.
#ifndef FIXEDDIV_SHIFT
#if defined(__riscv) && !defined(__riscv_div)
#define FIXEDDIV_SHIFT 1
#else
#define FIXEDDIV_SHIFT 0
#endif
#endif

#if FIXEDDIV_SHIFT
#define WORD_BITS 32
#define DIV_UNROLL 4
#define DIV_SKIP 8                // leading quotient zeros skipped per test
#define DIV_PRAGMA(x) _Pragma(#x)
#define DIV_UNROLLED(n) DIV_PRAGMA(GCC unroll n)   // #pragma does not expand macros

// (ua << FRACBITS) / ub for ua >> FRACBITS < ub (high word below the divisor: the quotient fits 32 bits).
// r = partial remainder, n shifts the dividend bits out at the top and the quotient bits in at the bottom;
// r < ub < 2^31 stays below 2^32 after the shift. Phase 1 shifts in ua's low FRACBITS bits, phase 2 the
// zero fraction bits. Leading quotient zeros are skipped in steps of DIV_SKIP bits: no subtract happens
// while the shifted-in dividend stays below ub.
static unsigned FixedDivU(unsigned ua, unsigned ub)
{
    unsigned r, n;
    int lead, zeros, i;

    if (ua >= ub)
    {
        lead = (ua >> DIV_SKIP) < ub ? DIV_SKIP : FRACBITS;
        r = ua >> lead;
        n = ua << (WORD_BITS - lead);
        zeros = FRACBITS;
    }
    else
    {
        lead = 0;
        n = 0;
        zeros = ua < (ub >> DIV_SKIP) ? FRACBITS - DIV_SKIP : FRACBITS;
        r = ua << (FRACBITS - zeros);
    }

    DIV_UNROLLED(DIV_UNROLL)
    for (i = 0; i < lead; i++)
    {
        r = (r << 1) | (n >> (WORD_BITS - 1));
        n <<= 1;
        if (r >= ub)
        {
            r -= ub;
            n |= 1;
        }
    }
    DIV_UNROLLED(DIV_UNROLL)
    for (i = 0; i < zeros; i++)
    {
        r <<= 1;
        n <<= 1;
        if (r >= ub)
        {
            r -= ub;
            n |= 1;
        }
    }
    return n;
}

//
// FixedDiv, C version: the same overflow test, abs() once per operand.
//

fixed_t
FixedDiv
( fixed_t       a,
  fixed_t       b )
{
    fixed_t aa = abs(a), ab = abs(b);
    fixed_t q;

    if ( (aa>>14) >= ab)
        return (a^b)<0 ? MININT : MAXINT;
    if (a == MININT)
        return FixedDiv2 (a,b);
    // Past the test (a != MININT): b != 0, b != MININT and |a| < (|b| + 1) << 14, so the quotient
    // magnitude is below 2^31; C division truncates toward zero = the sign applied to the unsigned quotient.
    q = (fixed_t)FixedDivU((unsigned)aa, (unsigned)ab);
    return (a^b)<0 ? -q : q;
}

#else

//
// FixedDiv, C version.
//

fixed_t
FixedDiv
( fixed_t       a,
  fixed_t       b )
{
    if ( (abs(a)>>14) >= abs(b))
        return (a^b)<0 ? MININT : MAXINT;
    return FixedDiv2 (a,b);
}
#endif



fixed_t
FixedDiv2
( fixed_t       a,
  fixed_t       b )
{
#if 1
    long long c;
    c = ((long long)a<<16) / ((long long)b);
    return (fixed_t) c;
#else
    double c;

    c = ((double)a) / ((double)b) * FRACUNIT;

    if (c >= 2147483648.0 || c < -2147483648.0)
        I_Error("FixedDiv: divide by zero");
    return (fixed_t) c;
#endif
}
