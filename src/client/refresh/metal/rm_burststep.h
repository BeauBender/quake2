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

/* one sample of the march before the thing behind the burst thins it: its colour, how much of it is fire, its density (0: nothing there) */
struct rm_burst_lit_t
{
	float3 colour;
	float fire;
	float dens;
};

/*
 * One sample of the march through a burst (r_burst, docs/runbook/TASK457.md):
 * at p from the burst's middle, in units, which is e in the ellipsoid's own
 * space. The fire's own pass (rm_burst_walk, which thins it at each of its
 * places' levels) and the mirrors' rays (rm_burst_sample, TASK459) both
 * march with it, so a burst in a mirror is the same fire.
 */
static rm_burst_lit_t
rm_burst_lit(float3 p, float3 e, float age, float life, float col, uint seed, mtl_burst_rgb_t room, float flash)
{
	rm_burst_lit_t l;
	mtl_burst_at_t at;
	mtl_burst_rgb_t c, s;

	l.colour = float3(0.0f);
	l.fire = 0.0f;
	l.dens = 0.0f;

	if (length(e) >= 1.0f)
	{
		return l;
	}

	at = mtl_burst_at(p.x, p.y, p.z, e.x, e.y, e.z, age, life, col, seed);

	if (!(at.dens > 0.0f))
	{
		return l;
	}

	l.fire = mtl_burst_fire(at.heat);
	c = mtl_burst_emit(at.heat);
	s = mtl_burst_smoke(at.n, at.r, e.z, room, c, age);
	l.colour = mix(float3(s.r, s.g, s.b), float3(c.r, c.g, c.b) * flash, l.fire);
	l.dens = at.dens;
	return l;
}

/*
 * The sample of a mirror's ray: for a step of dt units that is before units
 * short of the thing behind the burst on the ray. It adds the sample's fire
 * and smoke to sum and takes what the sample covers from trans.
 */
static void
rm_burst_sample(float3 p, float3 e, float before, float dt, float age, float life, float col, uint seed,
		mtl_burst_rgb_t room, float flash, float left, thread float3 &sum, thread float &trans)
{
	const rm_burst_lit_t l = rm_burst_lit(p, e, age, life, col, seed, room, flash);
	const float dens = l.dens * mtl_burst_touch(before);   /* it thins before the level */

	if (dens > 0.0f)
	{
		const float cover = mtl_burst_cover(dens, l.fire, dt, left);

		sum += trans * cover * l.colour;
		trans *= 1.0f - cover;
	}
}

#endif
