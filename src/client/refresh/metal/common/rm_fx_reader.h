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
 * The one reader of r_metalfx (FIX247, as TASK260 did for r_rt_denoiser),
 * and the one fallback to a mode the GPU has (FIX439),
 * the value ref_metal (rm_metalfx.c: rm_fx_mode_of) and the client's video
 * menu (src/client/menu/vidrules.c: VidRules_ScalerIndex) both turn into a
 * scaler mode: below 1 and a value that is not finite off (0), then the
 * value truncated, from 3 the denoised scaler (3). Header-only: static
 * inline code compiled into each module on its own, so neither links a
 * symbol of the other and no module API changes. No Metal, no SDL, no
 * engine state. rm_metalfx.h's RM_FX_MAX is 3, which rm_metalfx.c asserts.
 * tests/metal/rm_reader_parity_test.c holds the other mirrored readers in
 * step, and tests/check-ref-metal.sh that none is left out of it.
 *
 * =======================================================================
 */

#ifndef RM_FX_READER_H
#define RM_FX_READER_H

#include <math.h>

#define RM_FX_READ_MAX 3

static inline int
rm_fx_read(float v)
{
	if (!isfinite(v) || (v < 1.0f))
	{
		return 0;
	}

	return (v >= (float)RM_FX_READ_MAX) ? RM_FX_READ_MAX : (int)v;
}

/*
 * The best mode at or below m that the GPU has: has is r_metalfx_modes,
 * bit 1 << mode. 0 (off) when it has none, or for an m that is no mode.
 * rm_metalfx.c (rm_fx_supported) runs it, the menu's presets ask for it
 * (VidRules_GfxValue).
 */
static inline int
rm_fx_fallback(int m, unsigned has)
{
	if ((m < 0) || (m > RM_FX_READ_MAX))
	{
		return 0;
	}

	for (; m > 0; m--)
	{
		if (has & (1u << m))
		{
			return m;
		}
	}

	return 0;
}

#endif
