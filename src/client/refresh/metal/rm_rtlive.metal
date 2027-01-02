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
 * rm_rtlive_trace (TASK433), the live returned light of the Ray traced
 * look, run only while r_rt_live is on, in the place of rm_rtdir_bounce,
 * which the host then turns off for the world's pixels: after the trace,
 * for each world pixel, r_rt_live_rays cosine-weighted rays, and where one
 * ends at a lightmapped world face the light that reaches that point in
 * this frame: map lights and glowing faces (MTL_RTLIVE_LIGHTS of them
 * chosen by their strength there, a shadow ray each, their odds taken
 * out), one of the moving lights chosen alike, the sun and the sky with a
 * ray each, the face's own glow, and a share of the stock lightmap for the
 * light that took more than one turn; times the face's mean colour.
 * rm_rtlive_add, right after it, adds that returned light, smoothed over
 * the pixels of the same face around (r_rt_live_smooth), to the trace's
 * light in a texture of its own, which the accumulation then reads.
 *
 * It takes rm_rtdir.metal's helpers by including it, its two entry points
 * renamed first: that file's kernel is as it was.
 *
 * =======================================================================
 */

#define rm_rtdir_trace rm_rtlive_unused_trace
#define rm_fragment_rtdir_show rm_rtlive_unused_show
#include "rm_rtdir.metal"
#include "common/mtl_rtlive_math.h"
#include "common/mtl_mood_math.h"

/* a map triangle's unit normal, on the side that a ray of direction dir meets; 0 for a triangle outside the buffers */
static float3
rm_rtlive_normal(device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g, uint tri, float3 dir)
{
	uint3 i;
	float3 n;
	float len;

	if ((tri >= g.ntris) || (g.stride4 < 2u))
	{
		return float3(0.0f);
	}

	i = uint3(idx[3 * tri], idx[3 * tri + 1], idx[3 * tri + 2]);

	if (any(i >= g.nverts))
	{
		return float3(0.0f);
	}

	n = cross(verts[i.y * g.stride4].xyz - verts[i.x * g.stride4].xyz, verts[i.z * g.stride4].xyz - verts[i.x * g.stride4].xyz);
	len = length(n);
	n = (len > 0.0f) ? n / len : float3(0.0f);
	return (dot(n, dir) > 0.0f) ? -n : n;
}

/* 1 when nothing stands between o and the light at to */
static bool
rm_rtlive_reaches(float3 o, float3 to, uint carry, instance_acceleration_structure ias, device const uint *inst,
		device const uchar *tmat, uint ntris)
{
	const float len = length(to - o);

	return (len <= 1.0f) || (rm_rtdir_seen(ray(o, (to - o) / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, carry) > 0.5f);
}

/* the strength by which a light of colour c is chosen */
static float
rm_rtlive_strength(float3 c)
{
	return dot(c, float3(0.299f, 0.587f, 0.114f));
}

/*
 * The light that reaches the point p of unit normal n of map triangle tri
 * now, in the light attachment's units. s is the pixel's random state.
 */
static float3
rm_rtlive_light(constant rm_rtdir_view &v, float3 p, float3 n, uint tri,
		constant packed_float3 *styles, instance_acceleration_structure ias, device const uint *inst,
		device const uchar *tmat, uint ntris, device const rm_rtdir_light *lights, device const uint *grid,
		constant rm_rtdir_dlight *dl, device const uint *self, thread uint &s)
{
	const float3 o = p + n;
	mtl_rtlive_pick_t pick[MTL_RTLIVE_LIGHTS];
	mtl_rtlive_pick_t moving = { 0.0f, 0.0f, 0u };
	float3 traced = float3(0.0f), open = float3(0.0f);

	for (uint j = 0u; j < MTL_RTLIVE_LIGHTS; j++)
	{
		pick[j] = { 0.0f, 0.0f, 0u };
	}

	/* the map's lights and glowing faces in reach, from the grid's cell */
	{
		const uint cell = mtl_rtdir_grid_cell(p.x, p.y, p.z, as_type<float>(grid[0]), as_type<float>(grid[1]),
				as_type<float>(grid[2]), as_type<float>(grid[3]), grid[4], grid[5], grid[6]);
		const uint cend = grid[MTL_RTDIR_GRID_HEAD + cell + 1u];

		for (uint q = grid[MTL_RTDIR_GRID_HEAD + cell]; (q < cend) && (grid[q] < v.nlights); q++)
		{
			const rm_rtdir_light l = lights[grid[q]];
			const float3 to = l.pos.xyz - p;
			const float dist = length(to);

			if (mtl_rtdir_reach(l.pos.w, dist, l.spot.w))
			{
				const float3 dir = to / dist;
				const float w = mtl_rtdir_contrib(l.pos.w, dist, dot(n, dir), -dot(dir, l.spot.xyz), l.spot.w) *
					rm_rtlive_strength(l.color.rgb * float3(styles[(uint)l.color.w & 255u]));

				for (uint j = 0u; (w > 0.0f) && (j < MTL_RTLIVE_LIGHTS); j++)
				{
					s = mtl_rtlive_next(s);
					pick[j] = mtl_rtlive_offer(pick[j], grid[q], w, mtl_rtlive_rand(s));
				}
			}
		}
	}

	for (uint j = 0u; j < MTL_RTLIVE_LIGHTS; j++)
	{
		if (pick[j].w > 0.0f)
		{
			const rm_rtdir_light l = lights[pick[j].i];

			if (rm_rtlive_reaches(o, l.pos.xyz, 0u, ias, inst, tmat, ntris))
			{
				const float3 c = l.color.rgb * float3(styles[(uint)l.color.w & 255u]);

				/* the choice's weight is the light's contribution times its colour's strength: that strength taken out */
				traced += c * (pick[j].sum / rm_rtlive_strength(c)) * (1.0f / float(MTL_RTLIVE_LIGHTS));
			}
		}
	}

	/* the moving lights: a rocket, an explosion, a muzzle flash */
	for (uint i = 0u; mtl_rtdir_dlight_walk(i, v.ndlights); i++)
	{
		const float w = mtl_rtdir_dlight_add(mtl_rts_v3(p.x, p.y, p.z), mtl_rts_v3(n.x, n.y, n.z),
				mtl_rts_v3(dl[i].pos.x, dl[i].pos.y, dl[i].pos.z), dl[i].pos.w);

		s = mtl_rtlive_next(s);
		moving = mtl_rtlive_offer(moving, i, w, mtl_rtlive_rand(s));
	}

	if ((moving.w > 0.0f) && rm_rtlive_reaches(o, dl[moving.i].pos.xyz, mtl_rtdir_dlight_bit(moving.i), ias, inst, tmat, ntris))
	{
		traced += moving.w * mtl_rtlive_odds(moving) * dl[moving.i].color.rgb;
	}

	/* the face's own glow */
	{
		const mtl_rgba_t c = mtl_rtdir_self((tri < v.nself) ? self[tri] : 0u);

		traced += float3(c.r, c.g, c.b) * float3(styles[0]);
	}

	/* the sun and the sky */
	if (max(v.sun.r, max(v.sun.g, v.sun.b)) > 0.0f)
	{
		const float nl = dot(n, v.sun_dir.xyz);

		if (nl > 0.0f)
		{
			open += v.sun.rgb * nl * rm_rtdir_sky_hit(ray(o, v.sun_dir.xyz, 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris);
		}
	}

	if (max(v.sky.r, max(v.sky.g, v.sky.b)) > 0.0f)
	{
		mtl_rtao_v3_t d;
		float u;

		s = mtl_rtlive_next(s);
		u = mtl_rtlive_rand(s);
		s = mtl_rtlive_next(s);
		d = mtl_rtsky_dir(mtl_rtao_v3(n.x, n.y, n.z), u, mtl_rtlive_rand(s));
		open += v.sky.rgb * rm_rtdir_sky_hit(ray(o, float3(d.x, d.y, d.z), 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris);
	}

	return traced * MTL_RTDIR_UNIT * v.exposure + open;
}

/* one returned ray from o along dir: the light of the face it ends at times that face's mean colour, 0 where there is none */
static float3
rm_rtlive_ray(constant rm_rtdir_view &v, constant mtl_rtlive_t &k, float3 o, float3 dir,
		constant packed_float3 *styles, instance_acceleration_structure ias, device const uint *inst,
		device const uchar *tmat, uint ntris, device const rm_rtdir_light *lights, device const uint *grid,
		constant rm_rtdir_dlight *dl, device const uint *self, texture2d_array<float> atlas, device const float4 *verts,
		device const uint *idx, constant rm_rtdir_geom &g, device const uint *brec, thread uint &s)
{
	intersector<triangle_data, instancing> isect;
	ray r = ray(o, dir, 0.0f, MTL_RTSUN_RANGE);

	isect.assume_geometry_type(geometry_type::triangle);

	for (int face = 0; face <= MTL_RTDIR_LAYERS; face++)
	{
		intersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, MTL_RTAO_MASK);
		uint tri, at, rec, slice;
		float2 st;
		float3 n, l;

		/* nothing, or a model: it holds no light to give back */
		if ((hit.type == intersection_type::none) || (inst[2 * hit.instance_id] == 0xffffffffu))
		{
			return float3(0.0f);
		}

		tri = inst[2 * hit.instance_id] + hit.primitive_id;
		at = mtl_rtsky_bounce_at((tri < ntris) ? (uint)tmat[tri] : (uint)MTL_GB_MAT_WORLD, face);

		if (at == MTL_RTSKY_BOUNCE_PASS)
		{
			r.min_distance = hit.distance + 0.01f;
			continue;
		}

		if ((at != MTL_RTSKY_BOUNCE_SHADE) || (tri >= v.nbrec))
		{
			return float3(0.0f);
		}

		rec = brec[tri];
		slice = mtl_rtsky_brec_slice(rec);
		n = rm_rtlive_normal(verts, idx, g, tri, dir);

		if ((slice == MTL_RTSKY_NOLM) || (slice >= atlas.get_array_size()) || !(dot(n, n) > 0.5f) ||
			!rm_rtdir_tri_lm(verts, idx, g, tri, hit.triangle_barycentric_coord, st))
		{
			return float3(0.0f);
		}

		l = rm_rtlive_light(v, o + dir * hit.distance, n, tri, styles, ias, inst, tmat, ntris, lights, grid, dl, self, s);
		l += k.lightmap * atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;
		/* a light of negative colour darkens, to black at most */
		return clamp(l, 0.0f, MTL_RTLIVE_LIMIT) * float3(mtl_rtsky_brec_albedo(rec, 0u), mtl_rtsky_brec_albedo(rec, 1u),
				mtl_rtsky_brec_albedo(rec, 2u));
	}

	return float3(0.0f);
}

kernel void
rm_rtlive_trace(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::write> returned [[texture(6)]],
		texture2d_array<float> atlas [[texture(7)]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant packed_float3 *styles [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		constant mtl_rtlive_t &k [[buffer(6)]],
		device const uint *grid [[buffer(7)]],
		device const rm_rtdir_light *lights [[buffer(9)]],
		constant rm_rtdir_dlight *dl [[buffer(10)]],
		device const uint *self [[buffer(11)]],
		device const ushort *tile [[buffer(12)]],
		device const float4 *verts [[buffer(13)]],
		device const uint *idx [[buffer(14)]],
		constant rm_rtdir_geom &g [[buffer(15)]],
		device const uint *brec [[buffer(16)]],
		uint2 px [[thread_position_in_grid]])
{
	float4 c = float4(0.0f);

	if ((px.x >= returned.get_width()) || (px.y >= returned.get_height()))
	{
		return;
	}

	if (mat.read(px).r == MTL_GB_MAT_WORLD)
	{
		const float d = depth.read(px);
		const float4 nn = normal.read(px);

		if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))
		{
			const float3 p = rm_rtdir_position(v, px, d), n = normalize(nn.xyz * 2.0f - 1.0f);
			const float3 o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);
			const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2u)], v.frame, 2u);
			const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 3u)], v.frame, 3u);
			uint s = mtl_rtlive_seed(px.x, px.y, v.frame);
			float3 sum = float3(0.0f);

			for (uint j = 0u; (j < k.rays) && (j < MTL_RTLIVE_RAYS); j++)
			{
				/* the pixel's blue-noise pair, moved on by the plane's golden ratio for each further ray */
				const mtl_rtao_v3_t dir = mtl_rtsky_dir(mtl_rtao_v3(n.x, n.y, n.z), mtl_rtao_fract(u + 0.7548777f * float(j)),
						mtl_rtao_fract(w + 0.5698403f * float(j)));

				sum += rm_rtlive_ray(v, k, o, float3(dir.x, dir.y, dir.z), styles, ias, inst, tmat, ntris, lights, grid, dl,
						self, atlas, verts, idx, g, brec, s);
			}

			sum *= k.scale / float(max(k.rays, 1u));

			/* TASK446: with the mood, light that a wall gives back has lost warmth, and strength where it was strong */
			if (k.cool > 0.0f)
			{
				const float back = mtl_mood_back(mtl_mood_luma(sum.r, sum.g, sum.b), k.share, k.knee);
				const mtl_mood_rgb_t o = mtl_mood_light(sum.r * back, sum.g * back, sum.b * back, k.cool);

				sum = float3(o.r, o.g, o.b);
			}

			c = float4(sum, 1.0f);
		}
	}

	returned.write(c, px);
}

/* the returned light added to the trace's; its alpha is 1 where a pixel has one */
kernel void
rm_rtlive_add(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<float, access::read> light_in [[texture(3)]],
		texture2d<float, access::read> returned [[texture(4)]],
		texture2d<float, access::write> light_out [[texture(5)]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant mtl_rtlive_t &k [[buffer(6)]],
		uint2 px [[thread_position_in_grid]])
{
	const int2 size = int2(light_out.get_width(), light_out.get_height());
	const int taps = (k.smooth != 0u) ? MTL_RTLIVE_TAPS : 0;
	float4 c, r;

	if (any(int2(px) >= size))
	{
		return;
	}

	c = light_in.read(px);
	r = returned.read(px);

	if (r.a > 0.5f)
	{
		const float3 p = rm_rtdir_position(v, px, depth.read(px)), n = normalize(normal.read(px).xyz * 2.0f - 1.0f);
		const float dist = distance(p, v.eye.xyz);
		float4 sum = float4(r.rgb, 1.0f);

		for (int dy = -taps; dy <= taps; dy++)
		{
			for (int dx = -taps; dx <= taps; dx++)
			{
				const int2 q = int2(px) + int2(mtl_rtlive_tap(dx), mtl_rtlive_tap(dy));
				float4 rn;

				if (((dx == 0) && (dy == 0)) || any(q < 0) || any(q >= size))
				{
					continue;
				}

				rn = returned.read(uint2(q));

				if (rn.a > 0.5f)
				{
					const float3 nn = normalize(normal.read(uint2(q)).xyz * 2.0f - 1.0f);
					const float w = mtl_rtlive_weight(dx, dy, dot(n, nn),
							dot(n, rm_rtdir_position(v, uint2(q), depth.read(uint2(q))) - p), dist);

					sum += float4(rn.rgb, 1.0f) * w;
				}
			}
		}

		c = rm_rtdir_out_open(c, sum.rgb / sum.w, 0u, v.sun.w);
	}

	light_out.write(c, px);
}
