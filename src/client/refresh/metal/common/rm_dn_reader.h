/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * The one reader of r_rt_denoiser (TASK113, TASK260), the value ref_metal
 * (rm_metalfx.c: rm_dn_of) and the client's video menu (src/client/menu/
 * vidrules.c: VidRules_DenoiserIndex) both turn into a denoiser: below 1
 * off (0), from 1 bilateral (1), from 2 MetalFX (2), and a value that is
 * not finite off, +inf included. Header-only: static inline code compiled
 * into each module on its own, so neither links a symbol of the other and
 * no module API changes. No Metal, no SDL, no engine state.
 * tests/metal/rm_reader_parity_test.c holds the other mirrored readers in
 * step.
 *
 * =======================================================================
 */

#ifndef RM_DN_READER_H
#define RM_DN_READER_H

#include <math.h>

static inline int
rm_dn_read(float v)
{
	if (!isfinite(v) || (v < 1.0f))
	{
		return 0;
	}

	return (v < 2.0f) ? 1 : 2;
}

#endif
