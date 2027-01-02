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
 * The ripples of light on what lies under water (r_rt_caustics, TASK440),
 * run after the trace and its accumulation while the setting is on and
 * water is in view: for each world pixel the lights that reach it are
 * found again, each with one ray, by the rules of rm_rtdir_direct, and the
 * sun with one. The first water that the ray to a light crosses says
 * whether the pixel is under water and how deep: a light whose way crosses
 * the top of water from below is stronger or weaker by the surface's
 * pattern at that place, and what all of them change the pixel's light by
 * goes onto it, after the picture's brightness was made (rm_rtexp_tone), so
 * that the lines are not pressed flat with it. A pixel whose ways cross no
 * water keeps its light to the bit.
 *
 * It takes rm_rtdir.metal's helpers by including it, its two entry points
 * renamed first: that file's kernel is as it was.
 *
 * =======================================================================
 */

#define rm_rtdir_trace rm_caustic_unused_trace
#define rm_fragment_rtdir_show rm_caustic_unused_show
#include "rm_rtdir.metal"
#include "common/mtl_caustic_math.h"

static_assert(sizeof(mtl_ctc_view_t) == 32, "the host's 32 bytes (rmb_rtcaustic.m)");

/* the most lights of a pixel, strongest first, whose ripples are asked for */
#define RM_CAUSTIC_LIGHTS 12

/*
 * The walk of r to its light: 1 when it is reached (sky: the sky, for the
 * sun's), 0 when a face is in the way, by the rules of rm_rtdir_seen and
 * rm_rtdir_sky_hit. word: what the table says of the first water on the
 * way, and at how far away that is.
 */
static bool
rm_caustic_way(ray r, bool sky, instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat,
		uint ntris, device const uint *water, uint nwater, thread uint &word, thread float &at)
{
	intersector<triangle_data, instancing> isect;
	bool met = false;

	isect.assume_geometry_type(geometry_type::triangle);
	word = MTL_CTC_NONE;
	at = 0.0f;

	for (int layer = 0; layer <= MTL_RTDIR_LAYERS; layer++)
	{
		const intersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, MTL_RTAO_MASK);
		uint b, m = 0xffu;

		if (hit.type == intersection_type::none)
		{
			return !sky;
		}

		b = inst[2 * hit.instance_id];

		if (b != 0xffffffffu)
		{
			m = (b + hit.primitive_id < ntris) ? (uint)tmat[b + hit.primitive_id] : (uint)MTL_GB_MAT_WORLD;
		}

		if (mtl_rtdir_at(m, layer) != MTL_RTDIR_AT_PASS)
		{
			return sky && (mtl_rtsky_at(m, layer) == MTL_RTSUN_AT_LIT);
		}

		if ((m == MTL_GB_MAT_WATER) && !met)
		{
			met = true;
			word = (b + hit.primitive_id < nwater) ? water[b + hit.primitive_id] : MTL_CTC_NONE;
			at = hit.distance;
		}

		r.min_distance = hit.distance + 0.01f;

		if (!(r.min_distance < r.max_distance))
		{
			return !sky;
		}
	}

	return false;
}

/*
 * What the surface does to the light that comes to o from the unit
 * direction dir, through the water word at the distance at: its factor
 * less 1, and the contrast of its lines. Both 0 from below and where no
 * water is on the way.
 */
static float2
rm_caustic_of(constant mtl_ctc_view_t &k, float3 o, float3 dir, uint word, float at, float size, float rest)
{
	const float depth = at * dir.z, aside = length(dir.xy);
	float2 q;

	if ((word == MTL_CTC_NONE) || !(depth > 0.0f))
	{
		return float2(0.0f);
	}

	/* the light's way under water is steeper than in the air */
	q = o.xy + dir.xy * (depth * mtl_ctc_lean(aside) / max(aside, 0.0001f));
	q -= float2(mtl_ctc_flow(word, 0), mtl_ctc_flow(word, 1)) * (MTL_CTC_FLOW * k.time);

	const float c = mtl_ctc_contrast(depth, size, k.strength, rest);

	return float2(mtl_ctc_factor(mtl_ctc_pattern(q.x, q.y, k.time, mtl_ctc_focus(depth)), c) - 1.0f, c);
}

kernel void
rm_caustic_light(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> light [[texture(3)]],
		texture2d<float, access::write> light_out [[texture(4)]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant packed_float3 *styles [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		constant mtl_ctc_view_t &k [[buffer(6)]],
		device const uint *grid [[buffer(7)]],
		device const uint *water [[buffer(8)]],
		device const rm_rtdir_light *lights [[buffer(9)]],
		constant uint &nwater [[buffer(10)]],
		texture2d<float, access::read> traced [[texture(5)]],
		uint2 px [[thread_position_in_grid]])
{
	float4 l;
	float3 all = float3(0.0f), more = float3(0.0f), lines = float3(0.0f);
	float d = 1.0f;
	float4 nn = float4(0.0f);

	if ((px.x >= light_out.get_width()) || (px.y >= light_out.get_height()))
	{
		return;
	}

	l = light.read(px);

	if (mat.read(px).r == MTL_GB_MAT_WORLD)
	{
		d = depth.read(px);
		nn = normal.read(px);
	}

	const float3 p = rm_rtdir_position(v, px, d);

	if (!(mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a)) || !(p.z < k.high))
	{
		light_out.write(l, px);
		return;
	}

	const float3 n = normalize(nn.xyz * 2.0f - 1.0f);
	const float away = distance(p, v.eye.xyz);
	const float3 o = p + n * mtl_rtao_bias(away, v.bias_k);
	const float size = away * k.pixel / max(abs(dot(n, v.eye.xyz - p)) / max(away, 0.001f), 0.05f);
	uint word;
	float at;

	/* the sun */
	{
		const float nl = dot(n, v.sun_dir.xyz);

		if ((nl > 0.0f) && (max(v.sun.r, max(v.sun.g, v.sun.b)) > 0.0f) &&
			rm_caustic_way(ray(o, v.sun_dir.xyz, 0.0f, MTL_RTSUN_RANGE), true, ias, inst, tmat, ntris, water, nwater, word, at))
		{
			const float3 e = v.sun.rgb * nl;

			const float2 c = rm_caustic_of(k, o, v.sun_dir.xyz, word, at, size, 1.0f);

			all += e;
			more += e * c.x;
			lines += e * c.y;
		}
	}

	/* the map's lights and glowing faces, chosen by the rules of rm_rtdir_direct */
	{
		const uint cell = mtl_rtdir_grid_cell(p.x, p.y, p.z, as_type<float>(grid[0]), as_type<float>(grid[1]),
				as_type<float>(grid[2]), as_type<float>(grid[3]), grid[4], grid[5], grid[6]);
		const uint cend = grid[MTL_RTDIR_GRID_HEAD + cell + 1u];
		const float shown = (v.bounce.y > 0.0f) ? v.bounce.y : v.exposure;
		mtl_rtdir_walk_t st = mtl_rtdir_begin();
		mtl_rtdir_keep_t c;

		c.n = 0u;
		c.capped = 0u;

		for (uint q = grid[MTL_RTDIR_GRID_HEAD + cell]; (q < cend) && (grid[q] < v.nlights); q++)
		{
			const rm_rtdir_light w = lights[grid[q]];
			const float3 to = w.pos.xyz - p;
			const float dist = length(to);

			if (!mtl_rtdir_reach(w.pos.w, dist, w.spot.w))
			{
				continue;
			}

			const float3 rgb = w.color.rgb * float3(styles[(uint)w.color.w & 255u]);
			const float s = mtl_rtdir_contrib(w.pos.w, dist, dot(n, to / dist), -dot(to / dist, w.spot.xyz), w.spot.w) *
				mtl_rtdir_top(rgb.r, rgb.g, rgb.b);

			if (s > 0.0f)
			{
				mtl_rtdir_keep(&c, grid[q], s);
			}
		}

		mtl_rtdir_keep_rank(&c);

		for (uint j = 0; mtl_rtdir_walk(j, c.n, st.seen) && (st.seen < RM_CAUSTIC_LIGHTS); j++)
		{
			const float part = mtl_rtdir_weight(&c, j, st.found, shown);
			const rm_rtdir_light w = lights[c.i[j]];
			const float3 to = w.pos.xyz - o;
			const float len = length(to);

			if (!(part > 0.0f))
			{
				break;
			}

			if (!(len > 1.0f) || !rm_caustic_way(ray(o, to / len, 0.0f, len - 1.0f), false, ias, inst, tmat, ntris, water, nwater, word, at))
			{
				continue;
			}

			const float3 rgb = w.color.rgb * float3(styles[(uint)w.color.w & 255u]);
			const float3 raw = part * c.s[j] * (rgb / mtl_rtdir_top(rgb.r, rgb.g, rgb.b));
			const float3 e = raw * (MTL_RTDIR_UNIT * v.exposure);
			const float2 f = rm_caustic_of(k, o, to / len, word, at, size, (w.spot.w == MTL_RTDIR_EMITTER) ? MTL_CTC_PANEL : 1.0f);

			mtl_rtdir_found(&st, raw.r, raw.g, raw.b);
			all += e;
			more += e * f.x;
			lines += e * f.y;
		}
	}

	/* of the whole light here, smoothed and with the bounce, the share that these lights have in it changes */
	if (any(lines > 0.0f))
	{
		const float3 whole = max(max(all, k.unit * traced.read(px).rgb), 0.0001f);
		const float3 share = lines / whole;

		l.rgb *= (1.0f + more / whole) * mtl_ctc_room(max(l.r, max(l.g, l.b)), k.top, max(share.r, max(share.g, share.b)));
		l.rgb = min(l.rgb, k.top);
	}

	light_out.write(l, px);
}
