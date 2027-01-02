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
#include "rm_burststep.h"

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

/*
 * The fire and the smoke along the ray of a fragment whose place on the
 * box is from, pixel its place in the picture. walls is where along the
 * ray the level stands, at each of taps places of the pixel, and shares
 * what each place has of it: one place where the depth is of the pass's
 * own size (rm_fragment_burst), the four around the pixel where it is a
 * smaller view's (rm_fragment_burst_late). Each place has its own sum
 * and the samples are made once for all. What the burst adds, and what it
 * leaves of the picture behind it (the pipeline blends one, one minus
 * alpha).
 */
static float4
rm_burst_walk(float3 from, float2 pixel, constant rm_burst_u &u, float4 walls, float4 shares, const int taps)
{
	const float3 ro = u.eye.xyz;
	const float3 rd = normalize(from - ro);
	const float3 o = float3(dot(u.m0.xyz, ro), dot(u.m1.xyz, ro), dot(u.m2.xyz, ro));
	const float3 d = float3(dot(u.m0.xyz, rd), dot(u.m1.xyz, rd), dot(u.m2.xyz, rd));
	const float qa = dot(d, d), qb = dot(o, d), qc = dot(o, o) - 1.0f;
	const float disc = qb * qb - qa * qc;
	const float age = u.eye.w, life = u.fwd.w;
	const float left = mtl_burst_left(age, life);
	const float thick = mtl_burst_smoke_left(age, life);   /* TASK461: what is left of its smoke, which is more at the end */
	const float wisp = mtl_burst_wisp(age, life);          /* and how much of a sample's smoke counts on the way */
	mtl_burst_rgb_t room;
	const float flash = mtl_burst_flash(age) * u.light.w;
	/* fewer samples for a burst that is small in the picture: its radius over its distance */
	const int steps = mtl_burst_steps(1.0f / (max(length(u.eye.xyz), 1.0f) *
			max(min(length(u.m0.xyz), min(length(u.m1.xyz), length(u.m2.xyz))), 1.0e-6f)), age);
	float t0, t1, dt, t, most = 1.0f, wall = walls[0];
	float trans[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float burn[4] = { 0.0f, 0.0f, 0.0f, 0.0f };   /* TASK461: how much of what each place's sum covers is fire */
	float3 sum[4] = { float3(0.0f), float3(0.0f), float3(0.0f), float3(0.0f) };
	float4 out = float4(0.0f);
	int i, k;

	room.r = u.light.x;
	room.g = u.light.y;
	room.b = u.light.z;

	if (!(disc > 0.0f) || !(qa > 0.0f) || !(thick > 0.0f))
	{
		discard_fragment();
	}

	t0 = max((-qb - sqrt(disc)) / qa, 0.0f);
	t1 = (-qb + sqrt(disc)) / qa;

	/* no further than the level, where the pixel sees the farthest */
	for (k = 1; k < taps; k++)
	{
		wall = max(wall, walls[k]);
	}

	t1 = min(t1, wall);

	if (!(t1 > t0))
	{
		discard_fragment();
	}

	dt = (t1 - t0) / float(steps);
	t = t0 + dt * rm_burst_grain(pixel);

	/* it stops where nothing of what is behind is left to see */
	for (i = 0; (i < steps) && (most > 0.02f); i++, t += dt)
	{
		/* at ro + rd * t from the middle, in units, which is o + d * t in the ellipsoid */
		const rm_burst_lit_t l = rm_burst_lit(ro + rd * t, o + d * t, age, life, u.col, u.seed, room, flash);

		if (!(l.dens > 0.0f))
		{
			continue;
		}

		most = 0.0f;

		for (k = 0; k < taps; k++)
		{
			const float dens = l.dens * mtl_burst_touch(walls[k] - t);   /* it thins before the level */

			if (dens > 0.0f)
			{
				const float cover = mtl_burst_cover(dens, l.fire, dt, mtl_burst_left_of(l.fire, left, wisp));

				sum[k] += trans[k] * cover * l.colour;
				burn[k] += trans[k] * cover * l.fire;
				trans[k] *= 1.0f - cover;
			}

			/* a place whose level is behind has something left to hide */
			if (walls[k] > t)
			{
				most = max(most, trans[k]);
			}
		}
	}

	for (k = 0; k < taps; k++)
	{
		/* TASK461: the fire's part of the sum covers no more than is left of the fire, the smoke's no more than is left of the smoke */
		out += shares[k] * (float4(sum[k], 1.0f - trans[k]) *
				mtl_burst_keep(1.0f - trans[k], mtl_burst_left_of(burn[k] / max(1.0f - trans[k], 1.0e-6f), left, thick)));
	}

	return out;
}

/*
 * TASK461 (docs/runbook/TASK461.md): the light where a bolt hit, in the
 * place of the game's ball. The burst's values are a room on the face
 * that was hit (rm_burst_hit: rows that take a place from the hit into
 * the room, whose third is the face's normal); the ray's stretch in that
 * room (mtl_hit_span) is marched, the light of common/mtl_burst_math.h
 * added up (mtl_hit_at) and held under 1 (mtl_hit_cover). It hides a
 * part of what is behind it and adds the rest (MTL_HIT_HIDES), so the
 * game's sparks under it show. On a face it is there only where the
 * level stands at the face's plane (mtl_hit_backed): past the face's
 * edge no light hangs in the air. walls, shares and taps as
 * rm_burst_walk has them.
 */
static float4
rm_hit_walk(float3 from, float2 pixel, constant rm_burst_u &u, float4 walls, float4 shares, const int taps)
{
	const float3 ro = u.eye.xyz;
	const float3 rd = normalize(from - ro);
	const float3 o = float3(dot(u.m0.xyz, ro), dot(u.m1.xyz, ro), dot(u.m2.xyz, ro));
	const float3 d = float3(dot(u.m0.xyz, rd), dot(u.m1.xyz, rd), dot(u.m2.xyz, rd));
	const bool face = int(u.m0.w) == MTL_HIT_FACE;
	const int tint = int(u.m1.w);
	const float high = 1.0f / max(length(u.m2.xyz), 1.0e-6f);   /* the room's height in units */
	float sum[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float3 rgb[4] = { float3(0.0f), float3(0.0f), float3(0.0f), float3(0.0f) };
	float4 out = float4(0.0f);
	float wall = walls[0], dt, t;
	mtl_burst_span_t s;
	int i, k;

	for (k = 1; k < taps; k++)
	{
		wall = max(wall, walls[k]);
	}

	s = mtl_hit_span(o.x, o.y, o.z, d.x, d.y, d.z, face ? 0.0f : -1.0f, wall);

	if (!(s.t1 > s.t0))
	{
		discard_fragment();
	}

	dt = (s.t1 - s.t0) / float(MTL_HIT_STEPS);
	t = s.t0 + dt * rm_burst_grain(pixel);

	for (i = 0; i < MTL_HIT_STEPS; i++, t += dt)
	{
		const float3 e = o + d * t;
		const mtl_hit_at_t at = mtl_hit_at(e.x, e.y, e.z, u.eye.w, u.seed);
		const mtl_burst_rgb_t c = mtl_hit_colour(at.heat, tint);
		const float g = at.glow * dt * MTL_HIT_GAIN;

		if (!(g > 0.0f))
		{
			continue;
		}

		for (k = 0; k < taps; k++)
		{
			/* what stands in front of the place hides it */
			if (walls[k] > t)
			{
				sum[k] += g;
				rgb[k] += g * float3(c.r, c.g, c.b);
			}
		}
	}

	for (k = 0; k < taps; k++)
	{
		if (sum[k] > 0.0f)
		{
			/* how far behind the face's plane the level stands at this place of the pixel, in units */
			const float under = -(o.z + d.z * walls[k]) * high;
			const float cover = mtl_hit_cover(sum[k]) * (face ? mtl_hit_backed(under) : 1.0f);

			out += shares[k] * float4(rgb[k] / sum[k] * cover, MTL_HIT_HIDES * cover);
		}
	}

	return out;
}

fragment float4
rm_fragment_burst(rm_burst_varying in [[stage_in]],
		constant rm_burst_u &u [[buffer(8)]],
		depth2d<float> scene [[texture(8)]])
{
	/* the level's distance along the view's direction, so along this ray */
	const float along = dot(normalize(in.from - u.eye.xyz), u.fwd.xyz);
	const float wall = mtl_burst_level(scene.read(uint2(in.position.xy)), u.a, u.b, along);

	/* TASK461: the light of a bolt's hit */
	if (u.m0.w != 0.0f)
	{
		return rm_hit_walk(in.from, in.position.xy, u, float4(wall), float4(1.0f, 0.0f, 0.0f, 0.0f), 1);
	}

	return rm_burst_walk(in.from, in.position.xy, u, float4(wall), float4(1.0f, 0.0f, 0.0f, 0.0f), 1);
}

/*
 * The fire after a scaler, over the picture at its own size (TASK457,
 * under MetalFX's denoiser: rmb_burst_fx_late): the same walk, with no
 * depth test of a pass, so the small view's depth says both what the
 * level hides and what stands in the view weapon's range
 * (mtl_burst_wall), at the four places around the pixel, each with its
 * share: the burst ends softly at an edge of that depth. The screen's
 * blend is under the fire already, so the fire takes it here.
 */
fragment float4
rm_fragment_burst_late(rm_burst_varying in [[stage_in]],
		constant rm_burst_u &u [[buffer(8)]],
		constant mtl_burst_late_t &l [[buffer(9)]],
		depth2d<float> scene [[texture(8)]])
{
	const float along = dot(normalize(in.from - u.eye.xyz), u.fwd.xyz);
	const float2 s = float2(mtl_burst_late_at(in.position.x, l.at[0], l.from[0], l.deep),
			mtl_burst_late_at(in.position.y, l.at[1], l.from[1], l.deep));
	const float2 first = floor(s);
	const float2 part = s - first;
	const int2 last = int2(int(scene.get_width()) - 1, int(scene.get_height()) - 1);
	float4 walls, shares, out;
	int k;

	for (k = 0; k < 4; k++)
	{
		const int2 p = clamp(int2(first) + int2(k & 1, k >> 1), int2(0), last);

		walls[k] = mtl_burst_wall(scene.read(uint2(p)), u.a, u.b, along);
		shares[k] = mtl_burst_share(part.x, part.y, k);
	}

	/* TASK461: the light of a bolt's hit */
	if (u.m0.w != 0.0f)
	{
		out = rm_hit_walk(in.from, in.position.xy, u, walls, shares, 4);
	}
	else
	{
		out = rm_burst_walk(in.from, in.position.xy, u, walls, shares, 4);
	}
	return float4(mtl_burst_under(out.r, out.a, l.blend[0], l.blend[3]), mtl_burst_under(out.g, out.a, l.blend[1], l.blend[3]),
			mtl_burst_under(out.b, out.a, l.blend[2], l.blend[3]), out.a);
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
