/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The one fallback from a scaler mode (r_metalfx, as rm_fx_reader.h reads
 * it) to one the GPU has (FIX439), which ref_metal runs (rm_metalfx.c:
 * rm_fx_supported) and the video menu's graphics presets set
 * (src/client/menu/vidrules.c: VidRules_GfxValue). Header-only, as
 * rm_fx_reader.h is.
 *
 * =======================================================================
 */

#ifndef RM_FX_FALLBACK_H
#define RM_FX_FALLBACK_H

#include "rm_fx_reader.h"

/*
 * The best mode at or below m that the GPU has: has is r_metalfx_modes,
 * bit 1 << mode. 0 (off) when it has none, or for an m that is no mode.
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
