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
 * The shaders of r_burst (docs/runbook/BOOM.md), 0 by default: the fire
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
	float rise;          /* how far the noise has drifted down, so that the lumps rise */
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
	float t0, t1, dt, t, trans = 1.0f, level, along;
	float3 sum = float3(0.0f);
	int i;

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
		t1 = min(t1, level / along);
	}

	if (!(t1 > t0))
	{
		discard_fragment();
	}

	dt = (t1 - t0) / float(MTL_BURST_STEPS);
	t = t0 + dt * rm_burst_grain(in.position.xy);

	for (i = 0; (i < MTL_BURST_STEPS) && (trans > 0.02f); i++, t += dt)
	{
		const float3 p = ro + rd * t;                 /* from the middle, in units */
		const float3 e = o + d * t;                   /* in the ellipsoid */
		const float r = length(e);
		float3 q = p * (1.0f / MTL_BURST_LUMP);
		float w, n, dens, heat, fire, cover;
		mtl_burst_rgb_t c;
		float3 smoke;

		if (r >= 1.0f)
		{
			continue;
		}

		/* the lumps rise and are turned a little by a slower noise, so they roll and do not slide */
		q.z -= u.rise;
		w = mtl_burst_noise(q.x * 0.6f + 11.0f, q.y * 0.6f + 3.0f, q.z * 0.6f + u.rise * 0.5f, u.seed + 7u) - 0.5f;
		q += float3(1.3f, -1.1f, 0.9f) * w;
		n = mtl_burst_fbm(q.x, q.y, q.z, u.seed);
		dens = mtl_burst_density(r, n, age, life);

		if (!(dens > 0.0f))
		{
			continue;
		}

		heat = mtl_burst_heat(r, n, age);
		fire = mtl_burst_fire(heat);
		c = mtl_burst_emit(heat);
		cover = mtl_burst_cover(dens, dt, left);
		/* soot: dark, a little cold, lighter in its thin parts, lit by its room and from inside by what still burns */
		smoke = float3(0.20f, 0.205f, 0.215f) * (0.55f + 0.9f * n) * (u.light.xyz + 0.5f * float3(c.r, c.g, c.b));
		sum += trans * cover * mix(smoke, float3(c.r, c.g, c.b) * u.light.w, fire);
		trans *= 1.0f - cover;
	}

	/* what the burst adds, and what it leaves of the picture behind it (the pipeline blends one, one minus alpha) */
	return float4(sum, 1.0f - trans) * mtl_burst_keep(1.0f - trans, left);
}
