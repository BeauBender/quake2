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
 * The one reader of a development view's cvar, r_rt_*_show (FIX419), the
 * value ref_metal (rm_gb_show, rm_rtao_show, rm_rtdir_show, rm_rts_show,
 * rm_rtsun_show, rm_rtw_show, each with its own maximum) turns into a view
 * number and the client's video menu (src/client/menu/vidrules.c:
 * VidRules_ShowRead) into asked or not. Header-only: static inline code
 * compiled into each module on its own, so neither links a symbol of the
 * other and no module API changes. No Metal, no SDL, no engine state.
 * In the renderer's directory tests/check-ref-metal.sh refuses an rm_*_show
 * function with this body; tests/metal/rm_reader_parity_test.c holds the
 * menu's answers to the renderer's.
 *
 * =======================================================================
 */

#ifndef RM_SHOW_READER_H
#define RM_SHOW_READER_H

#include <math.h>

/*
 * The view v asks for, 0 (the picture) to max: v clamped, then cut to an
 * int, so no value reaches the conversion outside an int's range; 0 for a
 * value that is not finite. With max 1, whether a view is asked.
 */
static inline int
rm_show_read(float v, int max)
{
	if (!isfinite(v) || !(v > 0))
	{
		return 0;
	}

	return (v >= max) ? max : (int)v;
}

#endif
