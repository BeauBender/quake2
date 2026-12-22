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
 * Whether the view weapon enters the ray-traced scene, r_rt_gunshadow's
 * effect (FIX474): the one copy that ref_metal (rm_rtscene.c,
 * rm_rtmodelscene.c, rm_rtdirscene.c) and the settings optimizer
 * (src/client/menu/optsearch.c) both ask, so the optimizer never tries a
 * weapon's shadow that the renderer leaves out. Header-only: static inline
 * code compiled into each module on its own, so neither links a symbol of
 * the other and no module API changes. No Metal, no SDL, no engine state.
 * Host-tested by tests/metal/rm_rtmodel_test.c and rm_rtdir_test.c.
 *
 * =======================================================================
 */

#ifndef RM_GUN_READER_H
#define RM_GUN_READER_H

#include <math.h>

#include "rm_pres_table.h"

/*
 * 1 when a frame traces the direct light: the presentation in use is
 * RT-primary (pres, RM_PRES_*), r_rt_direct reads not 0 (the mode's
 * overlay reads it 1), the device has ray tracing, and r_fullbright is 0.
 * A value that is not finite counts as 0 for r_rt_direct and as set for
 * r_fullbright, the rule of rm_surf.c.
 */
static inline int
rm_rtdir_on(int pres, float direct, int device_rt, float fullbright)
{
	if ((pres != RM_PRES_RTPRIMARY) || !device_rt || !isfinite(direct) || (direct == 0))
	{
		return 0;
	}

	/* r_fullbright draws the world without its light: any value but 0, NaN among them, the rule of rm_surf.c */
	return (fullbright != 0) ? 0 : 1;
}

/*
 * Slice 3's review: 1 when the frame's models will be traced once its
 * scene is built (rm_rtm_gunshadow's models): a device with ray tracing
 * (device), the model pass not refused in this context (refused 0),
 * r_rt_direct_models' value models not 0, and the direct light about to
 * trace the frame (direct, RM_RTDir_Will). The scene is built before the
 * passes open, so on the one frame a pass first fails to open, the weapon
 * is out of the scene and stock-lit.
 */
static inline int
rm_rtm_wants(int device, int refused, float models, int direct)
{
	return device && !refused && (models != 0.0f) && direct;
}

/*
 * Slice 3: whether the view weapon enters the ray-traced scene
 * (rm_rt_instances' gunshadow): r_rt_gunshadow's gunshadow, never while
 * the traced models are wanted (models not 0), so no ray meets the
 * weapon, its own pixels' rays among them.
 */
static inline int
rm_rtm_gunshadow(int gunshadow, int models)
{
	return gunshadow && !models;
}

#endif
