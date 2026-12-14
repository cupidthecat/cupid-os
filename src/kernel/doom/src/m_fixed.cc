//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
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
//	Fixed point implementation.
//

#include "stdlib.h"

#include "doomtype.h"
#include "i_system.h"

#include "m_fixed.h"
#include "raster_i386.h"

// Fixme. __USE_C_FIXED__ or something.

fixed_t FixedMul(fixed_t a, fixed_t b) {
#ifdef DOOM_PORT_CUPIDOS
    return doom_fixed_multiply(a, b);
#else
    return ((int64_t)a * (int64_t)b) >> FRACBITS;
#endif
}

//
// FixedDiv, C version.
//

fixed_t FixedDiv(fixed_t a, fixed_t b) {
    unsigned magnitude_a = a < 0 ? 0u - (unsigned)a : (unsigned)a;
    unsigned magnitude_b = b < 0 ? 0u - (unsigned)b : (unsigned)b;
    if ((magnitude_a >> 14) >= magnitude_b) {
        return (a ^ b) < 0 ? INT_MIN : INT_MAX;
    }
#ifdef DOOM_PORT_CUPIDOS
    return doom_fixed_divide_in_range(a, b);
#else
    return (fixed_t)(((int64_t)a * FRACUNIT) / b);
#endif
}
