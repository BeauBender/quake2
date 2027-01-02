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
 * The shaders of r_burst (docs/runbook/TASK457.md), 0 by default: the fire
 * and the smoke of an explosion in place of its model, in the forward
 * pass of a G-buffer view. The draw is the far faces of the box around
 * the burst (rm_burst.c), at one depth in front of the level and behind
 * the view weapon; each fragment walks its ray through the ellipsoid in
 * that box, from where it enters (or from the eye inside it) to where it
 * leaves or meets the level, whose depth is TASK428's copy (rmb_gbuf.m),
 * and adds up the fire and the smoke of common/mtl_burst_math.h. Nothing
 * is there at the ellipsoid's rim, so neither it nor the box shows.
 *
 * With the setting off no pipeline holds these functions.
 *
 * =======================================================================
 */

#include <metal_stdlib>

using namespace metal;

#include "common/mtl_shader_math.h"
#include "common/mtl_burst_math.h"

/* rm_avert_t (header/rmb.h): a corner of the box, its place from the burst's middle in color */
struct rm_burst_vert
{
	float4 pos;
	float2 uv;
	float2 pad;
	float4 color;
};

static_assert(sizeof(rm_burst_vert) == 48, "rm_avert_t's 48 bytes");

/* rmb_uniforms3d_t's first member */
struct rm_burst_mvp
{
	float4x4 mvp;
};

/* rm_burst_u_t (header/rm_burst.h) */
struct rm_burst_u
{
	float4 m0, m1, m2;   /* the rows that take a place from the middle, in units, into the ellipsoid's own space, whose rim is at 1 */
	float4 eye;          /* the eye from the middle; w: the age in seconds */
	float4 fwd;          /* the view's direction; w: the life in seconds */
	float4 light;        /* the light of the room at the burst; w: how strong the fire's light is */
	float a, b;          /* the projection's depth row (mtl_soft_dist) */
	float col;           /* how much the burst is a column (mtl_burst_column) */
	uint seed;
};

static_assert(sizeof(rm_burst_u) == 112, "rm_burst_u_t's 112 bytes");

struct rm_burst_varying
{
	float4 position [[position]];
	float3 from;         /* the fragment's place on the box from the burst's middle */
};

vertex rm_burst_varying
rm_vertex_burst(uint vid [[vertex_id]],
		const device rm_burst_vert *v [[buffer(0)]],
		constant rm_burst_mvp &u [[buffer(1)]])
{
	rm_burst_varying out;
	float4 p = u.mvp * v[vid].pos;

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.from = v[vid].color.xyz;
	return out;
}

/* a number for the pixel, 0..1, that differs from its neighbours': where along its step a ray starts, so the steps show as grain and not as rings */
static float
rm_burst_grain(float2 p)
{
	return fract(52.9829189f * fract(dot(p, float2(0.06711056f, 0.00583715f))));
}

fragment float4
rm_fragment_burst(rm_burst_varying in [[stage_in]],
		constant rm_burst_u &u [[buffer(8)]],
		depth2d<float> scene [[texture(8)]])
{
	const float3 ro = u.eye.xyz;
	const float3 rd = normalize(in.from - ro);
	const float3 o = float3(dot(u.m0.xyz, ro), dot(u.m1.xyz, ro), dot(u.m2.xyz, ro));
	const float3 d = float3(dot(u.m0.xyz, rd), dot(u.m1.xyz, rd), dot(u.m2.xyz, rd));
	const float qa = dot(d, d), qb = dot(o, d), qc = dot(o, o) - 1.0f;
	const float disc = qb * qb - qa * qc;
	const float age = u.eye.w, life = u.fwd.w;
	const float left = mtl_burst_left(age, life);
	mtl_burst_rgb_t room;
	const float flash = mtl_burst_flash(age) * u.light.w;
	/* fewer samples for a burst that is small in the picture: its radius over its distance */
	const int steps = mtl_burst_steps(1.0f / (max(length(u.eye.xyz), 1.0f) *
			max(min(length(u.m0.xyz), min(length(u.m1.xyz), length(u.m2.xyz))), 1.0e-6f)), age);
	float t0, t1, dt, t, trans = 1.0f, level, along, wall = 1.0e30f;
	float3 sum = float3(0.0f);
	int i;

	room.r = u.light.x;
	room.g = u.light.y;
	room.b = u.light.z;

	if (!(disc > 0.0f) || !(qa > 0.0f) || !(left > 0.0f))
	{
		discard_fragment();
	}

	t0 = max((-qb - sqrt(disc)) / qa, 0.0f);
	t1 = (-qb + sqrt(disc)) / qa;

	/* the level's distance along the view's direction, so along this ray */
	level = mtl_soft_dist(scene.read(uint2(in.position.xy)), u.a, u.b);
	along = dot(rd, u.fwd.xyz);

	if ((level > 0.0f) && (along > 1.0e-4f))
	{
		wall = level / along;
		t1 = min(t1, wall);
	}

	if (!(t1 > t0))
	{
		discard_fragment();
	}

	dt = (t1 - t0) / float(steps);
	t = t0 + dt * rm_burst_grain(in.position.xy);

	/* it stops where nothing of what is behind is left to see */
	for (i = 0; (i < steps) && (trans > 0.02f); i++, t += dt)
	{
		const float3 p = ro + rd * t;                 /* from the middle, in units */
		const float3 e = o + d * t;                   /* in the ellipsoid */
		const float r = length(e);
		mtl_burst_at_t at;
		mtl_burst_rgb_t c, s;
		float fire, cover;

		if (r >= 1.0f)
		{
			continue;
		}

		at = mtl_burst_at(p.x, p.y, p.z, e.x, e.y, e.z, age, life, u.col, u.seed);
		at.dens *= mtl_burst_touch(wall - t);   /* it thins before the level */

		if (!(at.dens > 0.0f))
		{
			continue;
		}

		fire = mtl_burst_fire(at.heat);
		c = mtl_burst_emit(at.heat);
		s = mtl_burst_smoke(at.n, at.r, e.z, room, c, age);
		cover = mtl_burst_cover(at.dens, fire, dt, left);
		sum += trans * cover * mix(float3(s.r, s.g, s.b), float3(c.r, c.g, c.b) * flash, fire);
		trans *= 1.0f - cover;
	}

	/* what the burst adds, and what it leaves of the picture behind it (the pipeline blends one, one minus alpha) */
	return float4(sum, 1.0f - trans) * mtl_burst_keep(1.0f - trans, left);
}

struct rm_burst_depth_out
{
	float depth [[depth(any)]];
};

/*
 * The burst's depth for what is drawn after it, its sparks first: where a
 * ray meets the part of the burst that is as good as opaque
 * (mtl_burst_solid), the depth of the place where the ray enters the
 * burst (mtl_burst_front); nowhere else, and no colour. The depth test against what is there keeps the level, a
 * monster and the view weapon in front of it as they are.
 */
fragment rm_burst_depth_out
rm_fragment_burst_depth(rm_burst_varying in [[stage_in]],
		constant rm_burst_u &u [[buffer(8)]])
{
	const float3 ro = u.eye.xyz;
	const float3 rd = normalize(in.from - ro);
	const float3 o = float3(dot(u.m0.xyz, ro), dot(u.m1.xyz, ro), dot(u.m2.xyz, ro));
	const float3 d = float3(dot(u.m0.xyz, rd), dot(u.m1.xyz, rd), dot(u.m2.xyz, rd));
	const float qa = dot(d, d), qb = dot(o, d);
	const float age = u.eye.w, life = u.fwd.w;
	const float along = dot(rd, u.fwd.xyz);
	const float lu = clamp(age / max(life, 0.1f), 0.0f, 1.0f);
	rm_burst_depth_out out;
	float3 e;
	float rho, disc, t;

	out.depth = 1.0f;

	if (!(qa > 0.0f) || !(along > 1.0e-4f))
	{
		discard_fragment();
	}

	/* the lobes where the ray is nearest to the middle say how far out the burst is opaque there */
	e = o - d * (qb / qa);
	rho = mtl_burst_solid(mtl_burst_lobes(e.x, e.y, e.z, age, u.seed), age, life);
	disc = qb * qb - qa * (dot(o, o) - rho * rho);

	if (!(rho > 0.0f) || !(disc > 0.0f))
	{
		discard_fragment();
	}

	t = (-qb - sqrt(disc)) / qa;
	e = o + d * t;

	/* the eye in front of that part, and the place inside it as a column counts it too */
	if (!(t > 0.0f) || !(mtl_burst_reach(e.x, e.y, e.z, u.col, lu) <= rho + 0.02f))
	{
		discard_fragment();
	}

	/* never nearer than the box itself is drawn, which is where the view weapon's range ends */
	t = mtl_burst_front((-qb - sqrt(qb * qb - qa * (dot(o, o) - 1.0f))) / qa, t);
	out.depth = clamp(mtl_burst_depth(t * along, u.a, u.b), in.position.z, 1.0f);
	return out;
}
