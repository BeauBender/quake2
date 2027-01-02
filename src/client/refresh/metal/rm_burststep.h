/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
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
 * =======================================================================
 *
 * TASK459: what the passes that walk a mirrored ray are handed besides the
 * frame's table of its models: rm_rtdir.metal's detail unit for polished
 * metal and floors, rm_rtwater.metal for water. No unit of its own.
 *
 * =======================================================================
 */

#ifndef RM_BURSTSTEP_H
#define RM_BURSTSTEP_H

#include "common/mtl_burst_math.h"

/*
 * One sample of the march through a burst (r_burst, docs/runbook/TASK457.md):
 * at p from the burst's middle, in units, which is e in the ellipsoid's own
 * space, for a step of dt units that is before units short of the thing
 * behind the burst on the ray. It adds the sample's fire and smoke to sum
 * and takes what the sample covers from trans. The fire's own pass
 * (rm_fragment_burst) and the mirrors' rays (rm_mirror_fire, TASK459) both
 * march with it, so a burst in a mirror is the same fire.
 */
static void
rm_burst_sample(float3 p, float3 e, float before, float dt, float age, float life, float col, uint seed,
		mtl_burst_rgb_t room, float flash, float left, thread float3 &sum, thread float &trans)
{
	mtl_burst_at_t at;
	mtl_burst_rgb_t c, s;
	float fire, cover;

	if (length(e) >= 1.0f)
	{
		return;
	}

	at = mtl_burst_at(p.x, p.y, p.z, e.x, e.y, e.z, age, life, col, seed);
	at.dens *= mtl_burst_touch(before);   /* it thins before the level */

	if (!(at.dens > 0.0f))
	{
		return;
	}

	fire = mtl_burst_fire(at.heat);
	c = mtl_burst_emit(at.heat);
	s = mtl_burst_smoke(at.n, at.r, e.z, room, c, age);
	cover = mtl_burst_cover(at.dens, fire, dt, left);
	sum += trans * cover * mix(float3(s.r, s.g, s.b), float3(c.r, c.g, c.b) * flash, fire);
	trans *= 1.0f - cover;
}

#endif
