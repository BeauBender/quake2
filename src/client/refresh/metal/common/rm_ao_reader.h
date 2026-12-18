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
 * The one reader of r_rt_ao (FIX260), the value ref_metal (rm_rtao.c:
 * rm_rtao_on) and the client's video menu (src/client/menu/videomenu.c:
 * VID_MenuInit calls rm_ao_read, which greys the AO trace-size and rays
 * lists) both turn into on or off: 0 is off, any other finite value is on, and a value
 * that is not finite is off, +inf, -inf and NaN. rm_rt_wanted reads the
 * same way. Header-only: static inline code compiled into each module on
 * its own, so neither links a symbol of the other and no module API
 * changes. No Metal, no SDL, no engine state.
 * tests/metal/rm_reader_parity_test.c holds the two in step.
 *
 * =======================================================================
 */

#ifndef RM_AO_READER_H
#define RM_AO_READER_H

#include <math.h>

static inline int
rm_ao_read(float v)
{
	return isfinite(v) && (v != 0.0f);
}

#endif
