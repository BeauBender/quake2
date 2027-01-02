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
 * TASK459: what the water's pass, which walks a mirrored ray, is handed besides the
 * frame's table of its models, and the fire of the view's bursts on such a ray
 * (rm_rtwater.metal). The mirror of polished metal took them too in the
 * first round and does not since the second (docs/runbook/TASK459.md). No
 * unit of its own.
 *
 * =======================================================================
 */

#ifndef RM_RTMIRROR_H
#define RM_RTMIRROR_H

/* rm_burst_u_t (header/rm_burst.h), which rm_burst.metal reads too */
struct rm_mirror_burst
{
	float4 m0, m1, m2;   /* the rows that take a place from the middle, in units, into the ellipsoid's own space, whose rim is at 1 */
	float4 eye;          /* the eye from the middle; w: the age in seconds */
	float4 fwd;          /* the view's direction; w: the life in seconds */
	float4 light;        /* the light of the room at the burst; w: how strong the fire's light is */
	float a, b;
	float col;           /* how much the burst is a column (mtl_burst_column) */
	uint seed;
};

static_assert(sizeof(rm_mirror_burst) == 112, "rm_burst_u_t's 112 bytes");

/* rm_mirror_u_t (header/rm_burst.h) */
struct rm_mirror_u
{
	uint n;              /* how many of u are bursts of the view */
	uint models;         /* 1: r_rt_mirror_models is on, and a mirrored model stands in the room's light */
	uint frame;          /* the frame's number, as the table of the models' new light has it */
	uint relit;          /* 1: that table is bound */
	rm_mirror_burst u[4];
};

static_assert(sizeof(rm_mirror_u) == 464, "rm_mirror_u_t's 464 bytes");

#include "rm_burststep.h"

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

/* a number for the pixel, 0..1, that differs from its neighbours': where along its first step a mirror's ray starts in a burst */
static float
rm_mirror_grain(float2 p)
{
	return fract(52.9829189f * fract(dot(p, float2(0.06711056f, 0.00583715f))));
}

/*
 * TASK459 (r_burst): the fire and smoke of the view's bursts on a mirror's
 * ray, which leaves from in the unit direction dir and stops after end
 * units at the first thing it meets. The noise and the colours are the
 * burst's own (common/mtl_burst_math.h, which rm_fragment_burst marches
 * with up to MTL_BURST_STEPS samples); here steps samples, MTL_BURST_MIRROR_STEPS
 * or for moving water MTL_RTW_FIRE_STEPS,
 * cross the ray's stretch inside each burst (mtl_burst_span), so the fire
 * stands in the mirror where the burst is, at its size and at its age. rgb
 * is what the bursts add, a how much they hide of what the ray found
 * behind them: the pair that the fire's own pass blends with (one, one
 * minus a). The bursts are laid over each other in the list's order.
 * Nothing here is a light: the ray's colour alone changes.
 */
static float4
rm_mirror_fire(constant rm_mirror_u &mir, float3 from, float3 dir, float end, float grain, const int steps)
{
	float4 all = float4(0.0f);

	for (uint k = 0u; (k < mir.n) && (k < 4u); k++)
	{
		const float3 ro = from + mir.u[k].eye.xyz;
		const float3 o = float3(dot(mir.u[k].m0.xyz, ro), dot(mir.u[k].m1.xyz, ro), dot(mir.u[k].m2.xyz, ro));
		const float3 d = float3(dot(mir.u[k].m0.xyz, dir), dot(mir.u[k].m1.xyz, dir), dot(mir.u[k].m2.xyz, dir));
		const mtl_burst_span_t s = mtl_burst_span(dot(d, d), dot(o, d), dot(o, o) - 1.0f, end);
		const float age = mir.u[k].eye.w, life = mir.u[k].fwd.w;
		const float left = mtl_burst_left(age, life);
		const float flash = mtl_burst_flash(age) * mir.u[k].light.w;
		const float dt = (s.t1 - s.t0) / float(steps);
		float t = s.t0 + dt * grain, trans = 1.0f;
		float3 sum = float3(0.0f);
		mtl_burst_rgb_t room;

		if (!(s.t1 > s.t0) || !(left > 0.0f))
		{
			continue;
		}

		room.r = mir.u[k].light.x;
		room.g = mir.u[k].light.y;
		room.b = mir.u[k].light.z;

		/* it stops where nothing of what is behind is left to see */
		for (int i = 0; (i < steps) && (trans > 0.02f); i++, t += dt)
		{
			rm_burst_sample(ro + dir * t, o + d * t, end - t, dt, age, life, mir.u[k].col, mir.u[k].seed, room, flash, left, sum, trans);
		}

		const float4 f = float4(sum, 1.0f - trans) * mtl_burst_keep(1.0f - trans, left);

		all = float4(all.rgb + (1.0f - all.a) * f.rgb, 1.0f - (1.0f - all.a) * (1.0f - f.a));
	}

	return all;
}

#endif
