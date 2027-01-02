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
 *
 * =======================================================================
 *
 * The light seen in the air (r_rt_air, TASK426; rmb_rtair.m), in a
 * translation unit of its own: it includes rm_rtdir.metal for the direct
 * light's rays, lights and view, its entry points renamed.
 *
 * - rm_rta_trace, at one pixel in MTL_RTA_DIV on each axis: along the ray
 *   from the eye to what the G-buffer shows, MTL_RTA_STEPS places, each
 *   moved within its share every frame. At a place, of the lights in reach
 *   (the direct light's grid) one is taken by chance, a strong one more
 *   often, in the measure that makes the mean right, and one ray asks if
 *   it is seen; another asks for the sun. Out: the light thrown into the
 *   eye, and in a the distance in the middle of it.
 * - rm_rta_gather: that picture smoothed within its depth and blended with
 *   the one before, read where the middle of the light was then, held to
 *   what this frame's surroundings show. Out: the light, and in a the
 *   distance of what lies behind it.
 * - rm_fragment_rta: the light over the lit picture at its full size, from
 *   the traced pixels at a like distance; not where the sky is seen.
 * - rm_fragment_rta_sky: the same light where the sky is seen, for a pass
 *   that keeps the brighter of it and the sky, and once more for the
 *   G-buffer's albedo (rmb_rtair_fx_post says why).
 *
 * =======================================================================
 */

#define rm_rtdir_trace rm_rta_unused_trace
#define rm_fragment_rtdir_show rm_rta_unused_show
#include "rm_rtdir.metal"
#include "common/mtl_rtair_math.h"
#include "common/mtl_mood_math.h"
#include "common/mtl_dust_math.h"

/* the distance from the eye to what pixel px shows, at most reach (the sky: reach), and the way there */
static float
rm_rta_ray(constant rm_rtdir_view &v, uint2 px, float depth, float reach, thread float3 &dir)
{
	const float3 to = rm_rtdir_position(v, px, min(depth, 0.9995f)) - v.eye.xyz;
	const float len = max(length(to), 0.001f);

	dir = to / len;
	return mtl_rtp_below1(depth) ? min(len, reach) : reach;
}

/*
 * The light of the map's lights that the air at p throws toward -dir,
 * before the density, in the lightmap's units; sunlit.x 1 where the
 * sun is seen, and sunlit.y then how much of it counts: two ways up, by turn,
 * ask whether the place is within a room or under the open sky.
 */
static float3
rm_rta_at(constant rm_rtdir_view &v, float3 p, float3 dir, float pick, float2 turn, thread float2 &sunlit, constant packed_float3 *styles,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		device const rm_rtdir_light *lights, device const uint *grid)
{
	const uint cell = mtl_rtdir_grid_cell(p.x, p.y, p.z, as_type<float>(grid[0]), as_type<float>(grid[1]),
			as_type<float>(grid[2]), as_type<float>(grid[3]), grid[4], grid[5], grid[6]);
	const uint cend = grid[MTL_RTDIR_GRID_HEAD + cell + 1u];
	float3 sum = float3(0.0f), chosen = float3(0.0f), to = float3(0.0f);
	float total = 0.0f, mine = 0.0f;

	for (uint q = grid[MTL_RTDIR_GRID_HEAD + cell]; (q < cend) && (grid[q] < v.nlights); q++)
	{
		const rm_rtdir_light l = lights[grid[q]];
		const float3 d = l.pos.xyz - p;
		const float dist = length(d);
		const float s = mtl_rta_light(l.pos.w, dist, -dot(d, l.spot.xyz) / max(dist, 0.001f), l.spot.w);

		if (s > 0.0f)
		{
			const float3 c = clamp(s * v.exposure * MTL_RTDIR_UNIT - MTL_RTA_BASE, 0.0f, MTL_RTA_MOST) * mtl_rta_phase(dot(d, dir) / max(dist, 0.001f)) *
					l.color.rgb * float3(styles[(uint)l.color.w & 255u]);
			const float w = max(c.r, max(c.g, c.b));

			if (w > 0.0f)
			{
				total += w;

				/* one light stays, each with its weight's chance: the number is used again within the share it fell in */
				if (pick * total < w)
				{
					pick = pick * total / w;
					chosen = c;
					mine = w;
					to = d;
				}
				else
				{
					pick = (pick * total - w) / (total - w);
				}
			}
		}
	}

	if (mine > 0.0f)
	{
		const float len = length(to);

		if ((len <= 2.0f) || (rm_rtdir_seen(ray(p, to / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, 0u) > 0.5f))
		{
			sum += chosen * (total / mine);
		}
	}

	if ((max(v.sun.r, max(v.sun.g, v.sun.b)) > 0.0f) &&
		(rm_rtdir_sky_hit(ray(p, v.sun_dir.xyz, 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris) > 0.5f))
	{
		float roof = 1.0f;

		for (uint i = 0u; i < 2u; i++)
		{
			const float a = 6.2831853f * (turn.x + 0.5f * float(i));
			const float z = mix(0.6f, 1.0f, fract(turn.y + 0.5f * float(i))), r = sqrt(1.0f - z * z);

			roof *= 1.0f - rm_rtdir_sky_hit(ray(p, float3(r * cos(a), r * sin(a), z), 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris);
		}

		sunlit = float2(1.0f, mix(MTL_RTA_YARD, 1.0f, roof));
	}

	return sum;
}

/* TASK446: the sun's light in the air with the mood's share cool of its warmth out; a lamp's glow is not asked, it stays the lamp's */
static float3
rm_rta_mood(float3 sun, float cool)
{
	if (cool > 0.0f)
	{
		const mtl_mood_rgb_t o = mtl_mood_light(sun.r, sun.g, sun.b, cool);

		return float3(o.r, o.g, o.b);
	}

	return sun;
}

kernel void
rm_rta_trace(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::write> out [[texture(1)]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant packed_float3 *styles [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device const uint *grid [[buffer(6)]],
		device const rm_rtdir_light *lights [[buffer(9)]],
		device const ushort *tile [[buffer(10)]],
		constant mtl_rta_view_t &a [[buffer(11)]],
		uint2 px [[thread_position_in_grid]])
{
	const uint2 full = min(px * MTL_RTA_DIV, uint2(depth.get_width() - 1u, depth.get_height() - 1u));
	const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 0u)], v.frame, 0u);
	const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 1u)], v.frame, 1u);
	float3 dir, sum = float3(0.0f);
	const float len = rm_rta_ray(v, full, depth.read(full), a.reach, dir);
	const float3 sun = MTL_RTA_SUN * mtl_rta_phase(dot(v.sun_dir.xyz, dir)) *
			mix(v.sun.rgb, max(v.sun.r, max(v.sun.g, v.sun.b)) * float3(1.0f, 0.86f, 0.66f), MTL_RTA_PALE);
	const float bright = max(sun.r, max(sun.g, sun.b));
	float mid = 0.0f, weight = 0.0f, open = 0.0f, room = 0.0f;

	for (uint i = 0u; i < MTL_RTA_STEPS; i++)
	{
		const float t = mtl_rta_at(i, u, len);
		/* TASK443: the air is thicker here and thinner there (r_rt_dust); without it the even air, to the bit */
		const float3 here = v.eye.xyz + dir * t;
		const float part = mtl_rta_share(i, u, len) * exp(-a.sigma * t) * ((a.haze > 0.0f) ? mtl_dust_haze(here.x, here.y, here.z, a.time, a.haze) : 1.0f);
		float2 lit = float2(0.0f);
		const float3 c = part * rm_rta_at(v, v.eye.xyz + dir * t, dir, fract(w + float(i) * 0.6180340f),
				fract(float2(u, w) + float(i) * float2(0.7548777f, 0.5698403f)), lit, styles, ias, inst, tmat, ntris, lights, grid);
		const float shaft = lit.x * part * mtl_rta_before(t);
		const float m = max(c.r, max(c.g, c.b)) + bright * shaft;

		open += shaft;
		room += lit.y * shaft;
		sum += c;
		mid += m * t;
		weight += m;
	}

	open = mtl_rta_open(open) * a.sigma * (room / max(open, 1.0e-6f));
	sum = sum * a.sigma + rm_rta_mood(sun, a.cool) * open * mtl_rta_veil(bright * open);
	out.write(float4(mtl_rta_store(sum.r), mtl_rta_store(sum.g), mtl_rta_store(sum.b), (weight > 0.0f) ? mid / weight : 0.5f * len), px);
}

kernel void
rm_rta_gather(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> in [[texture(1)]],
		texture2d<float, access::sample> was [[texture(2)]],
		texture2d<float, access::write> out [[texture(3)]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant mtl_rta_view_t &a [[buffer(11)]],
		uint2 px [[thread_position_in_grid]])
{
	constexpr sampler smp(filter::linear, address::clamp_to_edge);
	const int2 size = int2(in.get_width(), in.get_height());
	const uint2 last = uint2(depth.get_width() - 1u, depth.get_height() - 1u);
	float3 dir, other, near = float3(0.0f), mean = float3(0.0f), sq = float3(0.0f);
	const float len = rm_rta_ray(v, min(px * MTL_RTA_DIV, last), depth.read(min(px * MTL_RTA_DIV, last)), a.reach, dir);
	float mid = 0.0f, wn = 0.0f, wm = 0.0f;

	for (int y = -2; y <= 2; y++)
	{
		for (int x = -2; x <= 2; x++)
		{
			const uint2 at = uint2(clamp(int2(px) + int2(x, y), int2(0), size - 1));
			const uint2 f = min(at * MTL_RTA_DIV, last);
			const float4 c = in.read(at);
			const float w = mtl_rta_near(rm_rta_ray(v, f, depth.read(f), a.reach, other), len);
			const float n = w * exp(-1.5f * float(x * x + y * y));

			near += n * c.rgb;
			wn += n;
			mean += w * c.rgb;
			sq += w * c.rgb * c.rgb;
			mid += w * c.a;
			wm += w;
		}
	}

	near /= wn;
	mean /= wm;
	sq = sqrt(max(sq / wm - mean * mean, 0.0f));
	mid /= wm;

	if (a.keep > 0.0f)
	{
		const float3 p = v.eye.xyz + dir * mid;
		const float4x4 m = float4x4(float4(a.prev[0], a.prev[1], a.prev[2], a.prev[3]),
				float4(a.prev[4], a.prev[5], a.prev[6], a.prev[7]), float4(a.prev[8], a.prev[9], a.prev[10], a.prev[11]),
				float4(a.prev[12], a.prev[13], a.prev[14], a.prev[15]));
		const float4 h = m * float4(p, 1.0f);

		if (h.w > 0.0f)
		{
			const float2 n = h.xy / h.w;
			/* a traced pixel stands for the first pixel of its block, whose middle is half a pixel in: the kept picture's is later by the rest */
			const float2 uv = (float2(a.vp[0] + (n.x * 0.5f + 0.5f) * a.vp[2], a.vp[1] + (0.5f - n.y * 0.5f) * a.vp[3]) +
					0.5f * float(MTL_RTA_DIV - 1u)) / (float2(size) * float(MTL_RTA_DIV));

			if (all(uv >= 0.0f) && all(uv <= 1.0f))
			{
				const float3 old = was.sample(smp, uv, level(0.0f)).rgb;

				near = mix(near, clamp(old, mean - 1.5f * sq - 0.002f, mean + 1.5f * sq + 0.002f), a.keep);
			}
		}
	}

	out.write(float4(near, len), px);
}

/*
 * The air's light at pixel px as it goes over the picture, and in a the
 * share of what is behind that it hides. sky: the pixels that show the sky
 * (the G-buffer's material) and no others; else every pixel of the view but
 * those. The rest is left as it is.
 */
static float4
rm_rta_light(uint2 px, bool sky, constant rm_rtdir_view &v, constant mtl_rta_view_t &a,
		depth2d<float, access::read> depth, texture2d<float, access::read> air, texture2d<uint, access::read> mat)
{
	const int2 size = int2(air.get_width(), air.get_height());
	const float2 at = float2(px) / float(MTL_RTA_DIV);
	const int2 base = int2(floor(at));
	const float z = depth.read(px);
	const uint m = mat.read(px).r;
	float3 dir, sum = float3(0.0f);
	const float len = rm_rta_ray(v, px, z, a.reach, dir);
	float total = 0.0f;

	/* outside a view smaller than the picture there is nothing; the sky is drawn at a depth like a wall's: its material says what it is */
	if ((m == MTL_GB_MAT_NONE) || ((m == MTL_GB_MAT_SKY) != sky))
	{
		discard_fragment();
		return float4(0.0f);
	}

	for (int y = -1; y <= 2; y++)
	{
		for (int x = -1; x <= 2; x++)
		{
			const float4 c = air.read(uint2(clamp(base + int2(x, y), int2(0), size - 1)));
			const float2 d = float2(base + int2(x, y)) - at;
			const float w = max(mtl_rta_near(c.a, len), 1.0e-4f) * exp(-1.5f * dot(d, d));

			sum += w * c.rgb;
			total += w;
		}
	}

	sum *= a.strength / total;

	{
		const float most = max(sum.r, max(sum.g, sum.b)), t = mtl_rta_tone(most);

		return float4(sum * (t / max(most, 1.0e-6f)), mtl_rta_hide(t));
	}
}

fragment float4
rm_fragment_rta(rm_fs_varying in [[stage_in]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant mtl_rta_view_t &a [[buffer(11)]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> air [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]])
{
	return rm_rta_light(uint2(in.position.xy), false, v, a, depth, air, mat);
}

fragment float4
rm_fragment_rta_sky(rm_fs_varying in [[stage_in]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant mtl_rta_view_t &a [[buffer(11)]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> air [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]])
{
	return rm_rta_light(uint2(in.position.xy), true, v, a, depth, air, mat);
}
