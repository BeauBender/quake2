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
 * The shaders of RT-primary's direct light (TASK188, PM6 slices 1 to 3;
 * docs/plans/presentation-modes.md, section 4.1), linked into
 * ref_metal.metallib beside rm_rtsun.metal:
 *
 * - rm_rtdir_trace, the compute pass after the G-buffer raster and before
 *   the other effects' kernels and the resolve: for each lightmapped world
 *   pixel (material 1), the sum over the map's lights in range of qrad3's
 *   (intensity - dist) x N.L (mtl_rtdir_scale) and over its emissive
 *   faces in range of qrad3's intensity / dist^2 x both cosines
 *   (mtl_rtdir_emit_scale, slice 2) times the light's colour and
 *   lightstyle, each light with one shadow ray from the surface
 *   offset along its normal (TASK57's mtl_rtao_bias) to the light,
 *   against the frame's instance structure with MTL_RTAO_MASK. Out: the
 *   light the resolve reads (RGBA16Unorm, RGBA16Float under r_hdr 1): that sum in the lightmap's
 *   units times the exposure (mtl_rtdir_light), never the pixel's
 *   lightmap; every other pixel's light as it was. The visibility
 *   (RGBA8Unorm: the share of the lights in range seen, whether any was,
 *   whether the pixel is a traced world pixel) for the development view.
 *   The counts and the exposure fit's sums. TASK189 (PM7 slice 1) adds
 *   the sky light and the sun (rm_rtdir_open: one cosine-weighted sky ray
 *   and one sun ray a pixel, RT2's rule at a face), after the exposure;
 *   slice 2 the bounce (rm_rtdir_bounce: one cosine-weighted closest-hit
 *   ray a pixel, the stock lightmap read at its hit times the hit's
 *   albedo), after the exposure too;
 * - rm_fragment_rtdir_show, r_rt_direct_show's views over the resolve.
 *
 * =======================================================================
 */

#include <metal_stdlib>
#include <metal_raytracing>

using namespace metal;
using namespace metal::raytracing;

#include "common/mtl_shader_math.h"
#include "common/mtl_gbuf_math.h"
#include "common/mtl_rtp_math.h"   /* FIX219: the G-buffer depth and normal tests (mtl_rtp_below1, mtl_rtp_above_half) */
#include "common/mtl_rtao_math.h"
#include "common/mtl_rts_math.h"
#include "common/mtl_rtdir_math.h"
#include "common/mtl_rtsun_math.h"
#include "common/mtl_rtsky_math.h"
#include "common/mtl_rtbody_math.h"   /* TASK448: the rays that meet the player's own body */
#include "common/mtl_rtmove_math.h"

/*
 * TASK432: rm_rtdir_detail.metal compiles this file once more, with the
 * kernel rm_rtdir_trace_detail, where a pixel with a tilt (mtl_detail_pack,
 * in the alphas of the albedo and the raster's light) takes each light
 * times the bump's share of it. Here the macro is nothing, so this unit's
 * code is what it was. Every ray starts from the face's own normal in both.
 */
#ifdef RM_RTDIR_DETAIL_TU
#include "common/mtl_detail_math.h"
#include "common/mtl_material_math.h"
#include "common/mtl_rtw_math.h"     /* TASK442: MTL_RTW_MASK, what the water's rays meet */
#include "common/mtl_rthit_math.h"   /* TASK442: rm_rthit_over, the colour where a ray meets a model */
#include "common/mtl_gloss_math.h"   /* TASK430 (r_rt_gloss) */
#define RM_RTDIR_BUMP(dir) * mtl_detail_ratio(dot(n, normalize(dir)), dot(t.bent, normalize(dir)))
/*
 * TASK430: one light's highlight, added to the tally's sum (t.lamps or
 * t.sun) and not to the light itself. e is what the light gives the flat
 * wall here, in the units of that sum: a lamp's as it goes into raw, before
 * MTL_RTDIR_UNIT and the exposure, and the sun's as it goes into the open
 * light. dir is the way from the pixel to the light, of any length. How
 * polished the pixel is, t.polish, gives the highlight's width, and t.gain
 * its strength.
 */
#define RM_RTDIR_SHINE(sum, e, dir) \
	t.sum += (e) * (t.gain * mtl_detail_gloss(dot(t.bent, normalize(normalize(dir) + normalize(v.eye.xyz - p))), t.polish));
#else
#define RM_RTDIR_BUMP(dir)
#define RM_RTDIR_SHINE(sum, e, dir)
#endif

/* rm_rtdir.h's rm_rtdir_view_t */
struct rm_rtdir_view
{
	float4x4 inv;
	float4 vp;
	float4 eye;
	float bias_k;
	float exposure;
	uint nlights;
	uint show;
	uint ndlights;
	uint nself;
	uint frame;
	uint nbrec;
	float4 sun_dir;     /* w: the tangent of half the sun's width (TASK447), 0 for one ray */
	float4 sun;         /* w: the light's limit (HD6) */
	float4 sky;
	float4 bounce;      /* x: the bounce's scale; y: the exposure the light is shown at, 0 where it is exposure; z: what a stored light (the mirror's lightmap) is traced at, 0 for 1 (TASK433); w: 0 */
};

static_assert(sizeof(rm_rtdir_view) == 192, "the view is rm_rtdir.h's 192 bytes (rmb_rtdir.m asserts the host's)");

/* the map's buffers (rmb_rt_bind_geometry, rm_rtwater.metal's rm_rtw_geom): vertices, triangles, the stride in float4s */
struct rm_rtdir_geom
{
	uint nverts;
	uint ntris;
	uint stride4;
	uint world;
};

/* TASK189 slice 2: the bounce's lightmap read, as the stock draw samples it (rm_rtwater.metal's rm_rtw_csmp) */
constexpr sampler rm_rtdir_lmsmp(filter::linear, address::clamp_to_edge);

/* rm_rtdir.h's rm_rtdir_light_t */
struct rm_rtdir_light
{
	float4 pos;     /* origin, intensity */
	float4 color;   /* rgb, style */
	float4 spot;    /* direction, cos(cone) or MTL_RTDIR_NOSPOT */
};

static_assert(sizeof(rm_rtdir_light) == 48, "rm_rtdir_light_t's 48 bytes");

/* rm_rtdir.h's rm_rtdir_dlight_t (TASK188 slice 3b) */
struct rm_rtdir_dlight
{
	float4 pos;     /* origin, intensity */
	float4 color;   /* rgb; the radius of a ball of fire (TASK453), a laser's glow below 0 (TASK454), 0 for any other light */
	float4 end;     /* a laser's other end */
};

static_assert(sizeof(rm_rtdir_dlight) == 48, "rm_rtdir_dlight_t's 48 bytes");

/* what the moving light d gives the point p of unit normal n, per unit of its colour, and where its shadow ray goes */
static float
rm_rtdir_move(rm_rtdir_dlight d, float3 p, float3 n)
{
	return mtl_rtmove_add(mtl_rts_v3(p.x, p.y, p.z), mtl_rts_v3(n.x, n.y, n.z), mtl_rts_v3(d.pos.x, d.pos.y, d.pos.z),
			mtl_rts_v3(d.end.x, d.end.y, d.end.z), d.pos.w, d.color.w);
}

static float3
rm_rtdir_move_at(rm_rtdir_dlight d, float3 p, float3 n)
{
	const mtl_rts_v3_t q = mtl_rtmove_at(mtl_rts_v3(p.x, p.y, p.z), mtl_rts_v3(n.x, n.y, n.z),
			mtl_rts_v3(d.pos.x, d.pos.y, d.pos.z), mtl_rts_v3(d.end.x, d.end.y, d.end.z), d.color.w);

	return float3(q.x, q.y, q.z);
}

/* rm_gbuf.metal's rm_fs_varying (rm_vertex_fullscreen's output) */
struct rm_fs_varying
{
	float4 position [[position]];
	float2 uv;
};

/* the world position of a pixel's centre at its depth, as rm_rts_unproject (TASK55) */
static float3
rm_rtdir_position(constant rm_rtdir_view &v, uint2 px, float depth)
{
	const float cx = (float(px.x) + 0.5f - v.vp.x) / v.vp.z * 2.0f - 1.0f;
	const float cy = 1.0f - (float(px.y) + 0.5f - v.vp.y) / v.vp.w * 2.0f;
	const float4 h = v.inv * float4(cx, cy, depth * 2.0f - 1.0f, 1.0f);

	return h.xyz / h.w;
}

/*
 * 1 when r reaches its end (the light) unblocked, 0 when a face shadows
 * it: the nearest face decides (mtl_rtdir_at); a water or translucent
 * face is passed, the nearest first, up to MTL_RTDIR_LAYERS of them, and
 * so is an alias model that carries the light (TASK188 slice 3b: carry,
 * the dynamic light's mtl_rtdir_dlight_bit; 0 for a map light).
 * inst holds two words an instance (rmb_rt_frame): its first triangle of
 * the map's buffers (~0 for an alias model) and the lights it carries;
 * tmat the map's material id of each of its ntris triangles.
 */
static float
rm_rtdir_seen_of(ray r, instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		uint carry, uint mask)
{
	intersector<triangle_data, instancing> isect;

	isect.assume_geometry_type(geometry_type::triangle);

	for (int layer = 0; layer <= MTL_RTDIR_LAYERS; layer++)
	{
		intersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, mask);
		uint b, m = 0xffu;

		if (hit.type == intersection_type::none)
		{
			return 1.0f;
		}

		b = inst[2 * hit.instance_id];

		/* a map triangle outside the table (none uploaded) counts as the world's */
		if (b != 0xffffffffu)
		{
			m = (b + hit.primitive_id < ntris) ? (uint)tmat[b + hit.primitive_id] : (uint)MTL_GB_MAT_WORLD;
		}
		else if ((carry & inst[2 * hit.instance_id + 1]) != 0u)
		{
			m = MTL_RTDIR_MAT_CARRIER;
		}

		if (mtl_rtdir_at(m, layer) != MTL_RTDIR_AT_PASS)
		{
			return 0.0f;
		}

		r.min_distance = hit.distance + 0.01f;

		if (!(r.min_distance < r.max_distance))
		{
			return 1.0f;
		}
	}

	return 0.0f;
}

/* rm_rtdir_seen_of with the mask of before: a ray that never meets the player's own body (TASK448); for the units that take this file in */
__attribute__((unused)) static float
rm_rtdir_seen(ray r, instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		uint carry)
{
	return rm_rtdir_seen_of(r, ias, inst, tmat, ntris, carry, MTL_RTAO_MASK);
}

/*
 * The frame's counts (rmb_rtdir.m's RMB_RTDIR_COUNTS). The lights in
 * range, the rays and the lit ones are 64-bit, a low word and a high one
 * (rm_rtdir_add64): with up to RM_RTDIR_MAX_UPLOAD lights in range a pixel,
 * 32 bits would wrap at 4K.
 */
#define RM_RTDIR_C_WORLD 0
#define RM_RTDIR_C_INRANGE 1
#define RM_RTDIR_C_RAYS 2
#define RM_RTDIR_C_LIT 3
#define RM_RTDIR_C_FIT_LM 4
#define RM_RTDIR_C_FIT_RAW 5
#define RM_RTDIR_C_FIT_N 6
#define RM_RTDIR_C_INRANGE_HI 7
#define RM_RTDIR_C_RAYS_HI 8
#define RM_RTDIR_C_LIT_HI 9
#define RM_RTDIR_C_CAPPED 10
#define RM_RTDIR_C_SKY_RAYS 11
#define RM_RTDIR_C_SKY_HITS 12
#define RM_RTDIR_C_SUN_RAYS 13
#define RM_RTDIR_C_SUN_LIT 14
#define RM_RTDIR_C_BOUNCE_RAYS 15
#define RM_RTDIR_C_BOUNCE_HITS 16

/* a pixel's counts: the lights in range and facing, the shadow rays, the ones that reached their light, the cap; the sky's and the sun's rays and hits (TASK189); the bounce's rays and shaded hits (slice 2) */
struct rm_rtdir_tally
{
	uint inrange;
	uint rays;
	uint lit;
	uint capped;
	uint sky_rays;
	uint sky_hits;
	uint sun_rays;
	uint sun_lit;
	uint bounce_rays;
	uint bounce_hits;
	uint own;       /* TASK448: 1 at a pixel of the weapon in the hand, whose shadow rays pass the player's own body */
#ifdef RM_RTDIR_DETAIL_TU
	float3 bent;    /* the bump's direction, the face's without one */
	float polish, gain;    /* TASK430: how it shines (mtl_detail_rough, mtl_detail_gain times r_detail_shine) */
	float3 lamps, sun;     /* the highlights: of the lights, before the exposure, and of the sun, after it */
#endif
};

/*
 * TASK188 slice 3b: the light of the face a world pixel at p is on, its
 * own (qrad3 adds an emissive face's patch light to its own lightmap), in
 * the lightmap's units: the word of the triangle the ray from the eye to
 * p meets (self, the map's per-triangle table, mtl_rtdir_self), passing
 * water and translucent faces as a shadow ray does, at most
 * MTL_RTDIR_LAYERS + 1 intersections; 0 for a triangle past the table, an
 * alias model or nothing met.
 */
static float3
rm_rtdir_own(constant rm_rtdir_view &v, float3 p, instance_acceleration_structure ias, device const uint *inst,
		device const uchar *tmat, uint ntris, device const uint *self)
{
	intersector<triangle_data, instancing> isect;
	const float3 to = p - v.eye.xyz;
	const float len = length(to);
	ray r;

	if (!(len > 0.0f) || (v.nself == 0u))
	{
		return float3(0.0f);
	}

	isect.assume_geometry_type(geometry_type::triangle);
	r = ray(v.eye.xyz, to / len, 0.0f, len + 1.0f);

	for (int hop = 0; hop <= MTL_RTDIR_LAYERS; hop++)
	{
		intersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, MTL_RTAO_MASK);
		uint b, tri, m;

		if (hit.type == intersection_type::none)
		{
			return float3(0.0f);
		}

		b = inst[2 * hit.instance_id];

		if (b == 0xffffffffu)
		{
			return float3(0.0f);
		}

		tri = b + hit.primitive_id;
		m = (tri < ntris) ? (uint)tmat[tri] : (uint)MTL_GB_MAT_WORLD;

		if (mtl_rtdir_at(m, hop) != MTL_RTDIR_AT_PASS)
		{
			const mtl_rgba_t c = mtl_rtdir_self((tri < v.nself) ? self[tri] : 0u);

			return float3(c.r, c.g, c.b);
		}

		r.min_distance = hit.distance + 0.01f;
	}

	return float3(0.0f);
}

/*
 * TASK188 slice 3b, RT3's dynamic lights as a term of RT-primary's light,
 * in the lightmap's units: each of the frame's dynamic lights (at most
 * MTL_RTDIR_MAX_DLIGHTS, mtl_rtdir_dlight_walk) that adds at p by gl1's
 * rule (mtl_rtdir_dlight_add, its radius rule as RT3 measures it) adds
 * that times its colour where its one shadow ray, from o, reaches it,
 * passing a model that carries it. A term of its own beside the map's
 * lights: none of them takes a dynamic light's place, so a dynamic light
 * reaches as far as in the stock lightmaps; under r_rt_direct_show 3 no
 * ray is traced. At most MTL_RTDIR_MAX_DLIGHTS rays a pixel.
 */
static float3
rm_rtdir_dyn(constant rm_rtdir_view &v, float3 p, float3 n, float3 o, instance_acceleration_structure ias,
		device const uint *inst, device const uchar *tmat, uint ntris, constant rm_rtdir_dlight *dl,
		thread rm_rtdir_tally &t)
{
	float3 sum = float3(0.0f);

	for (uint i = 0; mtl_rtdir_dlight_walk(i, v.ndlights); i++)
	{
		const rm_rtdir_dlight d = dl[i];
		const float a = rm_rtdir_move(d, p, n);
		const float3 at = rm_rtdir_move_at(d, p, n);

		if (!(a > 0.0f))
		{
			continue;
		}

		t.inrange++;

		if (v.show != 3u)
		{
			const float3 to = at - o;
			const float len = length(to);

			t.rays++;

			if ((len > 1.0f) &&
				(rm_rtdir_seen_of(ray(o, to / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, mtl_rtdir_dlight_bit(i),
					mtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own)) < 0.5f))
			{
				continue;
			}

			t.lit++;
		}

		sum += a * d.color.rgb RM_RTDIR_BUMP(at - p + n * 32.0f);
		RM_RTDIR_SHINE(lamps, a * d.color.rgb, at - p)
	}

	return sum;
}

/*
 * The direct light at the world point p of unit normal n, in the
 * lightmap's units: of the lights in range and facing, point lights and
 * emissive faces alike (mtl_rtdir_reach, mtl_rtdir_contrib), the
 * MTL_RTDIR_MAX_RAYS strongest are the candidates (mtl_rtdir_keep), by
 * the contribution times the colour and style (mtl_rtdir_top, TASK419);
 * traced strongest first (mtl_rtdir_keep_rank, TASK188 slice 3), the first
 * MTL_RTDIR_MAX_TRACED whose shadow ray reaches the point (mtl_rtdir_walk)
 * are summed, each one's contribution times its colour and style, so an
 * occluded light takes no place; the last ones fade out and the walk ends
 * where the candidates left cannot add what the picture shows
 * (mtl_rtdir_weight, TASK419). Under r_rt_direct_show 3 no ray is traced
 * and the first MTL_RTDIR_MAX_TRACED are summed; under it and the views 2
 * and 4 to 7 every light is whole and the walk goes to its bounds. At most
 * MTL_RTDIR_MAX_RAYS rays a pixel; past the bound a pixel is capped
 * (mtl_rtdir_capped). TASK188 slice 3b adds the frame's dynamic lights
 * (rm_rtdir_dyn, their own term) and the light of an emissive face the
 * pixel is on (rm_rtdir_own, times style 0, as qrad3 adds it to the
 * style-0 lightmap); r_rt_direct_show 4 is the dynamic lights alone.
 * Under views 3 and 4 the own light's eye ray is not cast (TASK188
 * slice 3c): view 3 traces no ray at all, and view 4 does not show it. It
 * takes no texture: the light a world pixel is written with comes from
 * the lights alone. A ray stops a unit short of its light: an entity's
 * origin is in open space.
 */
static float3
rm_rtdir_direct(constant rm_rtdir_view &v, float3 p, float3 n, constant packed_float3 *styles,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		device const rm_rtdir_light *lights, device const uint *grid, constant rm_rtdir_dlight *dl,
		device const uint *self, thread rm_rtdir_tally &t)
{
	const float3 o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);
	mtl_rtdir_keep_t k;
	float3 raw = float3(0.0f);

	k.n = 0u;
	k.capped = 0u;

	/* TASK414: the lights of the point's cell, in the buffer's order; a point outside the grid reads the cell of them all */
	const uint cell = mtl_rtdir_grid_cell(p.x, p.y, p.z, as_type<float>(grid[0]), as_type<float>(grid[1]),
			as_type<float>(grid[2]), as_type<float>(grid[3]), grid[4], grid[5], grid[6]);
	const uint cend = grid[MTL_RTDIR_GRID_HEAD + cell + 1u];

	for (uint q = grid[MTL_RTDIR_GRID_HEAD + cell]; q < cend; q++)
	{
		const uint i = grid[q];

		/* ascending: past the view's lights there is none */
		if (!(i < v.nlights))
		{
			break;
		}

		const rm_rtdir_light l = lights[i];
		const float3 dv = l.pos.xyz - p;
		const float dist = length(dv);
		float3 dir;
		float s;

		/* the cheap test first: a point light's linear falloff ends at its intensity, a face's at its cut */
		if (!mtl_rtdir_reach(l.pos.w, dist, l.spot.w))
		{
			continue;
		}

		/* a point or spot light (qrad3's emit_point, emit_spotlight) or an emissive face (emit_surface) */
		dir = dv / dist;
		s = mtl_rtdir_contrib(l.pos.w, dist, dot(n, dir), -dot(dir, l.spot.xyz), l.spot.w);

		if (!(s > 0.0f))
		{
			continue;
		}

		t.inrange++;

		/* TASK419: kept by the light it would be written with; one that is switched off is no candidate */
		const float3 c = l.color.rgb * float3(styles[(uint)l.color.w & 255u]);

		s *= mtl_rtdir_top(c.r, c.g, c.b);

		if (s > 0.0f)
		{
			mtl_rtdir_keep(&k, i, s);
		}
	}

	mtl_rtdir_keep_rank(&k);

	mtl_rtdir_walk_t st = mtl_rtdir_begin();
	const float shown = (v.bounce.y > 0.0f) ? v.bounce.y : v.exposure;

	for (uint j = 0; mtl_rtdir_walk(j, k.n, st.seen); j++)
	{
		/* TASK419: the last lights fade out, and none gets a ray that the picture cannot show beside the light found */
		const float w = (v.show < 2u) ? mtl_rtdir_weight(&k, j, st.found, shown) : 1.0f;

		if (!(w > 0.0f))
		{
			st.cut = 1u;
			break;
		}

		const rm_rtdir_light l = lights[k.i[j]];

		if (v.show != 3u)
		{
			const float3 to = l.pos.xyz - o;
			const float len = length(to);

			t.rays++;

			if ((len > 1.0f) && (rm_rtdir_seen_of(ray(o, to / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, 0u,
					mtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own)) < 0.5f))
			{
				continue;
			}

			t.lit++;
		}

		const float3 c = l.color.rgb * float3(styles[(uint)l.color.w & 255u]);
		const float3 add = w * k.s[j] * (c / mtl_rtdir_top(c.r, c.g, c.b));

		mtl_rtdir_found(&st, add.r, add.g, add.b);
		raw += add RM_RTDIR_BUMP(l.pos.xyz - p);
		RM_RTDIR_SHINE(lamps, add, l.pos.xyz - p)
	}

	t.capped = mtl_rtdir_capped(k.capped, st);

	{
		const float3 dyn = rm_rtdir_dyn(v, p, n, o, ias, inst, tmat, ntris, dl, t);
		const float3 own = ((v.show == 3u) || (v.show == 4u)) ? float3(0.0f) :
				rm_rtdir_own(v, p, ias, inst, tmat, ntris, self) * float3(styles[0]);

		return ((v.show == 4u) ? dyn : (raw + dyn + own)) * MTL_RTDIR_UNIT;
	}
}

/*
 * TASK189: 1 when r reaches the sky, 0 when it is shadowed, by RT2's sun
 * rule (mtl_rtsky_at): the nearest face decides; a water or translucent
 * face is passed, the nearest first, up to MTL_RTSUN_LAYERS of them, and
 * what is behind the last still decides; nothing met, or one more such
 * face, is shadowed. At most MTL_RTSUN_LAYERS + 1 intersections. inst and
 * tmat as rm_rtdir_seen's (a map triangle outside the table counts as the
 * world's). RT2's own loop (rm_rtsun.metal's rm_rtsun_hit)
 * is left as it is: this is its rule in a function of this file.
 */
static float
rm_rtdir_sky_hit_of(ray r, instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		uint mask)
{
	intersector<triangle_data, instancing> isect;

	isect.assume_geometry_type(geometry_type::triangle);

	for (int layer = 0; layer <= MTL_RTSUN_LAYERS; layer++)
	{
		intersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, mask);
		uint b, m = 0xffu, at;

		if (hit.type == intersection_type::none)
		{
			return 0.0f;
		}

		b = inst[2 * hit.instance_id];

		if (b != 0xffffffffu)
		{
			m = (b + hit.primitive_id < ntris) ? (uint)tmat[b + hit.primitive_id] : (uint)MTL_GB_MAT_WORLD;
		}

		at = mtl_rtsky_at(m, layer);

		if (at != MTL_RTSUN_AT_PASS)
		{
			return (at == MTL_RTSUN_AT_LIT) ? 1.0f : 0.0f;
		}

		r.min_distance = hit.distance + 0.01f;

		if (!(r.min_distance < r.max_distance))
		{
			return 0.0f;
		}
	}

	return 0.0f;
}

/* rm_rtdir_sky_hit_of with the mask of before: a ray that never meets the player's own body (TASK448) */
static float
rm_rtdir_sky_hit(ray r, instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris)
{
	return rm_rtdir_sky_hit_of(r, ias, inst, tmat, ntris, MTL_RTAO_MASK);
}

/*
 * TASK447: how much of the sun the world point at o (a pixel px's, moved
 * off its face) sees, 0 to 1: the one ray to its middle where it has no
 * width, else MTL_RTDIR_SUN_RAYS rays to points of its disc
 * (v.sun_dir.w the tangent of half its width, r_rt_sun_soft's) that lie
 * apart from each other, by the sky ray's two numbers taken half a tile
 * away from them, so that the sky's and the sun's rays are not drawn alike.
 */
static float
rm_rtdir_sun_seen(constant rm_rtdir_view &v, uint2 px, float3 o, instance_acceleration_structure ias,
		device const uint *inst, device const uchar *tmat, uint ntris, device const ushort *tile, thread rm_rtdir_tally &t)
{
	const uint h = MTL_RTAO_TILE / 2;
	float u, w, lit = 0.0f;

	if (!(v.sun_dir.w > 0.0f))
	{
		lit = rm_rtdir_sky_hit_of(ray(o, v.sun_dir.xyz, 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris,
			mtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own));
		t.sun_rays++;
		t.sun_lit += (lit > 0.5f) ? 1u : 0u;
		return lit;
	}

	u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x + h, px.y + h, 0u)], v.frame, 0u);
	w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x + h, px.y + h, 1u)], v.frame, 1u);

	for (int k = 0; k < MTL_RTDIR_SUN_RAYS; k++)
	{
		const mtl_rtao_v3_t d = mtl_rtdir_sun_ray(mtl_rtao_v3(v.sun_dir.x, v.sun_dir.y, v.sun_dir.z), v.sun_dir.w, k, u, w);

		lit += rm_rtdir_sky_hit_of(ray(o, float3(d.x, d.y, d.z), 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris,
			mtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own));
	}

	t.sun_rays += MTL_RTDIR_SUN_RAYS;
	t.sun_lit += uint(lit);
	return lit / float(MTL_RTDIR_SUN_RAYS);
}

/*
 * TASK189, the sky light and the sun of RT-primary's light model at the
 * world point p of unit normal n (pixel px), in the light attachment's
 * units (mtl_rtsky_light adds them after the exposure): the sky's colour
 * (v.sky) where one cosine-weighted ray (mtl_rtsky_dir, the blue-noise
 * tile's numbers at px moved on by v.frame, the AO's noise) reaches a sky
 * face, and the sun's (v.sun) times max(0, N.L) where one ray toward
 * v.sun_dir does (rm_rtdir_sky_hit, RT2's rule). Each traced only where
 * the view and its colour want it (mtl_rtsky_traces), so a pixel traces
 * at most MTL_RTSKY_RAYS + MTL_RTSKY_SUN_RAYS rays here. No texture is
 * read: the lightmap never enters.
 */
static float3
rm_rtdir_open(constant rm_rtdir_view &v, uint2 px, float3 p, float3 n, instance_acceleration_structure ias,
		device const uint *inst, device const uchar *tmat, uint ntris, device const ushort *tile, thread rm_rtdir_tally &t)
{
	const float3 o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);
	const mtl_rtao_v3_t nv = mtl_rtao_v3(n.x, n.y, n.z);
	float3 sum = float3(0.0f);

	if (mtl_rtsky_traces(v.show, MTL_RTSKY_TERM_SKY, max(v.sky.r, max(v.sky.g, v.sky.b))))
	{
		const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 0u)], v.frame, 0u);
		const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 1u)], v.frame, 1u);
		const mtl_rtao_v3_t d = mtl_rtsky_dir(nv, u, w);
		const float hit = rm_rtdir_sky_hit(ray(o, float3(d.x, d.y, d.z), 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris);

		t.sky_rays++;
		t.sky_hits += (hit > 0.5f) ? 1u : 0u;
		sum += float3(mtl_rtsky_term(v.sky.r, hit), mtl_rtsky_term(v.sky.g, hit), mtl_rtsky_term(v.sky.b, hit));
	}

	if (mtl_rtsky_traces(v.show, MTL_RTSKY_TERM_SUN, max(v.sun.r, max(v.sun.g, v.sun.b))))
	{
		const float nl = mtl_rtsun_ndotl(nv, mtl_rtao_v3(v.sun_dir.x, v.sun_dir.y, v.sun_dir.z));

		if (nl > 0.0f)
		{
			const float vis = rm_rtdir_sun_seen(v, px, o, ias, inst, tmat, ntris, tile, t);

			sum += float3(mtl_rtsky_term(v.sun.r, vis * nl), mtl_rtsky_term(v.sun.g, vis * nl),
					mtl_rtsky_term(v.sun.b, vis * nl)) RM_RTDIR_BUMP(v.sun_dir.xyz);
			RM_RTDIR_SHINE(sun, v.sun.rgb * (vis * nl), v.sun_dir.xyz)
		}
	}

	return sum;
}

/*
 * TASK189 slice 2: the lightmap coordinates of a map triangle at a hit,
 * its vertices' (the second float4's zw, rm_rtwater.metal's
 * rm_rtw_tri_uv) by the hit's barycentrics. 0 when the triangle or a
 * vertex is outside the buffers.
 */
static bool
rm_rtdir_tri_lm(device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g, uint tri, float2 bc,
		thread float2 &st)
{
	uint i0, i1, i2;
	float4 a0, a1, a2;

	if ((tri >= g.ntris) || (g.stride4 < 2))
	{
		return false;
	}

	i0 = idx[3 * tri];
	i1 = idx[3 * tri + 1];
	i2 = idx[3 * tri + 2];

	if ((i0 >= g.nverts) || (i1 >= g.nverts) || (i2 >= g.nverts))
	{
		return false;
	}

	a0 = verts[i0 * g.stride4 + 1];
	a1 = verts[i1 * g.stride4 + 1];
	a2 = verts[i2 * g.stride4 + 1];
	st = float2(mtl_rtsky_bary(a0.z, a1.z, a2.z, bc.x, bc.y), mtl_rtsky_bary(a0.w, a1.w, a2.w, bc.x, bc.y));
	return true;
}

/*
 * TASK189 slice 2, the one bounce of indirect light at the world point p
 * of unit normal n (pixel px), in the light attachment's units (added
 * after the exposure, as the sky's and the sun's terms): one
 * cosine-weighted closest-hit ray (mtl_rtsky_dir, on the blue-noise
 * tile's third and fourth numbers at px moved on by v.frame, the AO's
 * second ray's), its faces by mtl_rtsky_bounce_at: water and translucent
 * faces passed, a lightmapped world face shaded with the stock lightmap at
 * the hit (the array the stock draw samples, which R_RegenAllLightmaps
 * keeps with the frame's lightstyles), times that face's albedo (its
 * record's, brec) and v.bounce.x; the sky, a model and nothing met give 0.
 * Only where the view and the scale want it (mtl_rtsky_bounces). No shadow
 * ray: the lightmap holds qrad3's light at the hit. The pixel's own
 * lightmap never enters: atlas is read at the hit's coordinates alone.
 */
static float3
rm_rtdir_bounce(constant rm_rtdir_view &v, uint2 px, float3 p, float3 n, instance_acceleration_structure ias,
		device const uint *inst, device const uchar *tmat, uint ntris, device const ushort *tile,
		texture2d_array<float> atlas, device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g,
		device const uint *brec, thread rm_rtdir_tally &t)
{
	intersector<triangle_data, instancing> isect;
	float3 o, dir;
	ray r;

	if (!mtl_rtsky_bounces(v.show, v.bounce.x))
	{
		return float3(0.0f);
	}

	o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);

	{
		const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2u)], v.frame, 2u);
		const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 3u)], v.frame, 3u);
		const mtl_rtao_v3_t d = mtl_rtsky_dir(mtl_rtao_v3(n.x, n.y, n.z), u, w);

		dir = float3(d.x, d.y, d.z);
	}

	isect.assume_geometry_type(geometry_type::triangle);
	r = ray(o, dir, 0.0f, MTL_RTSUN_RANGE);
	t.bounce_rays++;

	for (int face = 0; face <= MTL_RTDIR_LAYERS; face++)
	{
		intersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, MTL_RTAO_MASK);
		uint b, tri = 0xffffffffu, m = 0xffu, at, rec, slice;
		float2 st;
		float3 l;

		if (hit.type == intersection_type::none)
		{
			return float3(0.0f);
		}

		b = inst[2 * hit.instance_id];

		if (b != 0xffffffffu)
		{
			tri = b + hit.primitive_id;
			m = (tri < ntris) ? (uint)tmat[tri] : (uint)MTL_GB_MAT_WORLD;
		}

		at = mtl_rtsky_bounce_at(m, face);

		if (at == MTL_RTSKY_BOUNCE_PASS)
		{
			r.min_distance = hit.distance + 0.01f;

			if (!(r.min_distance < r.max_distance))
			{
				return float3(0.0f);
			}

			continue;
		}

		if ((at != MTL_RTSKY_BOUNCE_SHADE) || (tri >= v.nbrec))
		{
			return float3(0.0f);
		}

		rec = brec[tri];
		slice = mtl_rtsky_brec_slice(rec);

		if ((slice == MTL_RTSKY_NOLM) || (slice >= atlas.get_array_size()) ||
			!rm_rtdir_tri_lm(verts, idx, g, tri, hit.triangle_barycentric_coord, st))
		{
			return float3(0.0f);
		}

		l = atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;
		t.bounce_hits++;
		return float3(mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 0u), l.r, v.bounce.x),
				mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 1u), l.g, v.bounce.x),
				mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 2u), l.b, v.bounce.x));
	}

	return float3(0.0f);
}

/* TASK189: a traced world pixel's light (rm_rtdir_out's) with the sky light and the sun added, the two alone under views 5 and 6 (slice 2: and the bounce, alone under view 7) */
static float4
rm_rtdir_out_open(float4 c, float3 open, uint show, float lim)
{
	mtl_rgba_t l;

	l.r = c.r;
	l.g = c.g;
	l.b = c.b;
	l.a = c.a;
	l = mtl_rtsky_light(l, open.r, open.g, open.b, mtl_rtsky_alone(show), lim);
	return float4(l.r, l.g, l.b, l.a);
}

/* the exposure fit's samples: every MTL_RTDIR_FIT_STEP-th pixel a row and a column */
static bool
rm_rtdir_fit_at(uint2 px)
{
	return ((px.x % MTL_RTDIR_FIT_STEP) == 0u) && ((px.y % MTL_RTDIR_FIT_STEP) == 0u);
}

/*
 * The exposure fit's sample at px, the one read of the lightmap: its
 * quantized value and the traced light's (mtl_rtdir_q), for the frame's
 * sums. raw comes by value: nothing here reaches a pixel's light.
 */
static uint2
rm_rtdir_fit_sample(texture2d<float, access::read> lm, uint2 px, float3 raw)
{
	const float4 lms = lm.read(px);

	return uint2(mtl_rtdir_q(lms.r, lms.g, lms.b), mtl_rtdir_q(raw.r, raw.g, raw.b));
}

/* the light a traced world pixel is written with: mtl_rtdir_light of its traced light and the exposure */
static float4
rm_rtdir_out(float3 raw, float exposure, float lim)
{
	const mtl_rgba_t c = mtl_rtdir_light(raw.r, raw.g, raw.b, exposure, lim);

	return float4(c.r, c.g, c.b, c.a);
}

/* the visibility a traced world pixel is written with: the share of its rays that reached their light, whether any light was in range */
static float4
rm_rtdir_vis(uint show, rm_rtdir_tally t)
{
	const float seen = (show == 3u) ? 1.0f : (t.rays ? float(t.lit) / float(t.rays) : 0.0f);

	return float4(seen, t.inrange ? 1.0f : 0.0f, 1.0f, 1.0f);
}

/* a 64-bit count in two words: the carry into hi when this add wraps lo */
static void
rm_rtdir_add64(device atomic_uint *lo, device atomic_uint *hi, uint n)
{
	const uint was = atomic_fetch_add_explicit(lo, n, memory_order_relaxed);

	if (was + n < was)
	{
		atomic_fetch_add_explicit(hi, 1u, memory_order_relaxed);
	}
}

/* TASK459: in the stock unit alone, not in the detail's nor in a unit that includes this file for its helpers (each renames rm_rtdir_trace) */
#ifndef RM_RTDIR_DETAIL_TU
#ifndef rm_rtdir_trace
#include "common/mtl_rtw_math.h"   /* MTL_RTW_MASK_MAP: the map's instances alone */

/*
 * TASK459 (r_rt_mirror_models): one light for each model of the frame, for a
 * mirror whose pass has no lights to trace, the water's: where the picture
 * does not show a model, the water has its skin in the stock light of its
 * row, and a model that is looked at has the traced light. After the trace
 * and with its bindings (rmb_rtdir_relight), a thread a model: the direct
 * light, with its shadow rays and the dynamic lights, on each of its six
 * sides, at a place outside the model by its box (so its own skin does not
 * shade it) and before a wall that is nearer, over the head room, into the
 * table of common/mtl_rtdir_math.h. No sky and no bounce: their rays are
 * noise, which a picture's history smooths and one light a model would
 * show as flicker; the reader adds the room's share of the stock light
 * in their place, as the glass of a monitor does.
 */
kernel void
rm_rtdir_relight(constant rm_rtdir_view &v [[buffer(0)]],
		constant packed_float3 *styles [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device const uint *grid [[buffer(7)]],
		device const rm_rtdir_light *lights [[buffer(9)]],
		constant rm_rtdir_dlight *dl [[buffer(10)]],
		device const uint *self [[buffer(11)]],
		device uint *relit [[buffer(24)]],
		uint i [[thread_position_in_grid]])
{
	if (!(i < relit[1]))
	{
		return;
	}

	const uint at = MTL_RELIT_HEAD + i * MTL_RELIT_STRIDE;
	const float3 c = float3(as_type<float>(relit[at]), as_type<float>(relit[at + 1u]), as_type<float>(relit[at + 2u]));
	const float2 reach = float2(as_type<float>(relit[at + MTL_RELIT_REACH]), as_type<float>(relit[at + MTL_RELIT_REACH + 1u]));
	const float lit = (v.bounce.z > 0.0f) ? v.bounce.z : 1.0f;
	intersector<triangle_data, instancing> isect;

	if (!(reach.x > 0.0f) || !(reach.y > 0.0f))
	{
		return;
	}

	isect.assume_geometry_type(geometry_type::triangle);

	for (uint a = 0; a < MTL_RELIT_SIDES; a++)
	{
		const float s = (a & 1u) ? -1.0f : 1.0f, far = (a < 4u) ? reach.x : reach.y;
		const float3 n = (a < 2u) ? float3(s, 0.0f, 0.0f) : ((a < 4u) ? float3(0.0f, s, 0.0f) : float3(0.0f, 0.0f, s));
		const intersection_result<triangle_data, instancing> hit = isect.intersect(ray(c, n, 0.0f, far), ias, MTL_RTW_MASK_MAP);
		const float3 p = c + n * ((hit.type == intersection_type::none) ? far : max(hit.distance - 2.0f, 0.0f));
		rm_rtdir_tally t = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };
		const float3 l = rm_rtdir_out(rm_rtdir_direct(v, p, n, styles, ias, inst, tmat, ntris, lights, grid, dl, self, t),
				v.exposure, v.sun.w).rgb / lit;

		relit[at + MTL_RELIT_LIGHT + 3u * a] = as_type<uint>(l.r);
		relit[at + MTL_RELIT_LIGHT + 3u * a + 1u] = as_type<uint>(l.g);
		relit[at + MTL_RELIT_LIGHT + 3u * a + 2u] = as_type<uint>(l.b);
	}

	relit[at + MTL_RELIT_DONE] = as_type<uint>(1.0f);
}
#endif
#endif

#ifdef RM_RTDIR_DETAIL_TU
#define rm_rtdir_trace rm_rtdir_trace_detail

/*
 * TASK430: what stands at the end of a mirror ray (way), in the light
 * attachment's units: the face as the bounce shades it (the lightmap, times
 * lit, times the face's mean colour), a lamp's own light (times glow), or
 * the sky. Water and translucent faces are passed. The one walk of TASK432's
 * mirror (rm_rtdir_mirror: glow 1) and of r_rt_gloss's rays (rm_rtgloss.h:
 * no lamp, which has its streak there). lit is the head room of TASK433,
 * which a stored light takes here and the lamp and the sky have already.
 *
 * TASK442: a model on the way is what the frame's table says of it
 * (rm_rthit_over: its skin's texel times its light, a stored one too), and
 * the ray goes on behind a see-through one. Without a table
 * (r_rt_mirror_models 0: no rows) every model is black and ends the ray, and
 * the ray meets what it met before. from is the ray's place from the eye and
 * lean how far its facets lean, which choose the skin's step.
 */
static float3
rm_rtdir_under(float4 acc, float3 c)
{
	return (acc.a < 1.0f) ? acc.rgb + acc.a * c : c;
}

/* TASK450: the first model that a mirror's ray met, for a caller that lights it anew (rm_rtdir_glass); dist 0: none */
struct rm_rtdir_met
{
	float3 part;    /* what it added to the ray's colour, lit in it */
	float dist;     /* how far along the ray */
	uint inst;      /* the hit, as the frame's table of models takes it (mtl_rthit_at) */
	uint prim;
	float2 bc;
	float end;      /* TASK459: how far along the ray the last thing it met is, where the walk stopped */
};

/*
 * TASK450: the walk has two more numbers for a monitor's glass
 * (rm_rtdir_glass): wall is what the face at the ray's end is times, its
 * lamp with it (1 for light that the resolve still multiplies by a wall's
 * colour), and met takes the first model on the way. The mirror on metal
 * and the gloss's rays call it with a wall of 1 (rm_rtdir_mirror_seen).
 */
static float3
rm_rtdir_mirror_walk(constant rm_rtdir_view &v, ray way, float from, float lean, float lit, float glow, float wall,
		constant packed_float3 *styles, instance_acceleration_structure ias, device const uint *inst,
		device const uchar *tmat, uint ntris, device const uint *self, texture2d_array<float> atlas,
		device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g, device const uint *brec,
		device const uint *hits, constant rm_rthit_skins &skins, thread rm_rtdir_met &met)
{
	intersector<triangle_data, instancing> isect;
	const uint mask = (hits[0] != 0u) ? MTL_RTW_MASK : MTL_RTAO_MASK;
	float4 acc = float4(0.0f, 0.0f, 0.0f, 1.0f);

	isect.assume_geometry_type(geometry_type::triangle);

	for (int face = 0; face <= MTL_RTDIR_LAYERS; face++)
	{
		const intersection_result<triangle_data, instancing> hit = isect.intersect(way, ias, mtl_rtbody_mirror_ray(mtl_rtbody_walk(mask, (uint)(v.sky.w > 0.0f), MTL_RTAO_MASK)));

		if (hit.type == intersection_type::none)
		{
			return acc.rgb;
		}

		met.end = hit.distance;   /* TASK459 */

		if (inst[2 * hit.instance_id] == 0xffffffffu)
		{
			float4 seen = float4(0.0f, 0.0f, 0.0f, acc.a);

			if (rm_rthit_over(hits, skins, hit.instance_id, hit.primitive_id, hit.triangle_barycentric_coord,
					(from + hit.distance) * (2.0f / v.vp.w) + hit.distance * lean, seen))
			{
				if (!(met.dist > 0.0f))
				{
					met.part = lit * seen.rgb;
					met.dist = hit.distance;
					met.inst = hit.instance_id;
					met.prim = hit.primitive_id;
					met.bc = hit.triangle_barycentric_coord;
				}

				acc = float4(acc.rgb + lit * seen.rgb, seen.a);

				if (rm_rthit_done(acc))
				{
					return acc.rgb;
				}

				way.min_distance = hit.distance + 0.01f;
				continue;
			}

			return acc.rgb;
		}

		const uint tri = inst[2 * hit.instance_id] + hit.primitive_id;
		const uint m = (tri < ntris) ? (uint)tmat[tri] : (uint)MTL_GB_MAT_WORLD;
		const uint at = mtl_rtsky_bounce_at(m, face);

		if (at == MTL_RTSKY_BOUNCE_PASS)
		{
			way.min_distance = hit.distance + 0.01f;
			continue;
		}

		if (mtl_rtsky_at(m, face) == MTL_RTSUN_AT_LIT)
		{
			return rm_rtdir_under(acc, v.sky.rgb);
		}

		const mtl_rgba_t lamp = mtl_rtdir_self((tri < v.nself) ? self[tri] : 0u);
		float3 c = float3(lamp.r, lamp.g, lamp.b) * float3(styles[0]) * (MTL_RTDIR_UNIT * v.exposure) * glow;
		float2 st;

		if ((at == MTL_RTSKY_BOUNCE_SHADE) && (tri < v.nbrec))
		{
			const uint rec = brec[tri], slice = mtl_rtsky_brec_slice(rec);

			if ((slice != MTL_RTSKY_NOLM) && (slice < atlas.get_array_size()) &&
				rm_rtdir_tri_lm(verts, idx, g, tri, hit.triangle_barycentric_coord, st))
			{
				c += lit * atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb *
					float3(mtl_rtsky_brec_albedo(rec, 0u), mtl_rtsky_brec_albedo(rec, 1u), mtl_rtsky_brec_albedo(rec, 2u));
			}
		}

		return rm_rtdir_under(acc, c * wall);
	}

	return acc.rgb;
}

#include "rm_rtmirror.h"   /* TASK459: rm_mirror_u */

/* TASK459: the traced light at the first model that the mirror of a pixel shows, as a stored light counts (1 is full) */
struct rm_rtdir_relit
{
	float3 light;
	uint have;      /* 1 once it is traced: a pixel's other rays take it as it is */
	float end;      /* how far the ray went to the first thing that stopped it or was a model: where a burst's fire on it ends */
};

/*
 * TASK459: the walk for polished metal and for the gloss's rays, with the
 * first model on the way in the light of the room (r_rt_mirror_models;
 * mir.models 0: the walk alone, bit for bit). Its row in the frame's table
 * has the stock light under its feet; a model that is looked at has the
 * traced light of its pixel (rm_rtm_trace). So the light is traced here as
 * there: the map's lights with their shadow rays, the dynamic lights, the
 * sky, the sun and the bounce, a little before the model and facing back
 * along the ray, under the view's exposure. Once a pixel: its other rays
 * meet the same figure or one beside it and take that light (r). A model
 * with a light of its own (a blast, a shell) stays as it is.
 */
static float3
rm_rtdir_mirror_seen(constant rm_rtdir_view &v, uint2 px, ray way, float from, float lean, float lit, float glow,
		constant packed_float3 *styles, instance_acceleration_structure ias, device const uint *inst,
		device const uchar *tmat, uint ntris, device const uint *self, device const ushort *tile,
		texture2d_array<float> atlas, device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g,
		device const uint *brec, device const uint *hits, constant rm_rthit_skins &skins,
		device const rm_rtdir_light *lights, device const uint *grid, constant rm_rtdir_dlight *dl,
		constant rm_mirror_u &mir, thread rm_rtdir_relit &r)
{
	rm_rtdir_met met = { float3(0.0f), 0.0f, 0u, 0u, float2(0.0f) };
	float3 c = rm_rtdir_mirror_walk(v, way, from, lean, lit, glow, 1.0f, styles, ias, inst, tmat, ntris, self, atlas, verts, idx, g,
			brec, hits, skins, met);

	r.end = (met.dist > 0.0f) ? met.dist : met.end;   /* TASK459 */

	if ((mir.models != 0u) && (met.dist > 0.0f))
	{
		const mtl_rthit_at_t row = mtl_rthit_at(hits, met.inst, met.prim, met.bc.x, met.bc.y);

		/* the stock light of its row, not one of its own */
		if (row.known && (mtl_rtdir_glass_lit(row.r, row.g, row.b) != 0))
		{
			if (r.have == 0u)
			{
				const float3 at = way.origin + way.direction * max(met.dist - MTL_RTDIR_GLASS_BEFORE, 0.0f), n = -way.direction;
				rm_rtdir_tally t = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };

				t.bent = n;
				t.polish = t.gain = 0.0f;
				t.lamps = t.sun = float3(0.0f);

				const float3 raw = rm_rtdir_direct(v, at, n, styles, ias, inst, tmat, ntris, lights, grid, dl, self, t);
				const float3 open = rm_rtdir_open(v, px, at, n, ias, inst, tmat, ntris, tile, t);
				const float3 bounce = rm_rtdir_bounce(v, px, at, n, ias, inst, tmat, ntris, tile, atlas, verts, idx, g, brec, t);

				/* over the head room, which a stored light is times (lit) */
				r.light = rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w).rgb / lit;
				r.have = 1u;
			}

			const float top = max(r.light.r, max(r.light.g, r.light.b));

			c += met.part * (float3(mtl_rtdir_mirror_relit(row.r, r.light.r, top), mtl_rtdir_mirror_relit(row.g, r.light.g, top),
					mtl_rtdir_mirror_relit(row.b, r.light.b, top)) - 1.0f);
		}
	}

	return c;
}

/*
 * TASK430: what a place mirrors, in the light attachment's units: one ray
 * from the eye's mirror direction about the bump, spread by the roughness on
 * the tile's numbers, and at its end the face as the bounce shades it (the
 * lightmap times the face's mean colour), a lamp's own light, or the sky
 * (rm_rtdir_mirror_walk).
 */
static float3
rm_rtdir_mirror(constant rm_rtdir_view &v, uint2 px, float3 p, float3 n, constant packed_float3 *styles,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		device const uint *self, device const ushort *tile, texture2d_array<float> atlas, device const float4 *verts,
		device const uint *idx, constant rm_rtdir_geom &g, device const uint *brec, float3 bent, float polish,
		device const uint *hits, constant rm_rthit_skins &skins, device const rm_rtdir_light *lights, device const uint *grid,
		constant rm_rtdir_dlight *dl, constant rm_mirror_u &mir, thread float &under)
{
	rm_rtdir_relit relit = { float3(0.0f), 0u };
	const float a = mtl_detail_rough(polish);
	const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2u)], v.frame, 2u);
	const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 3u)], v.frame, 3u);
	const float r = a * a * sqrt(w), turn = 6.2831853f * u;
	const float3 t0 = normalize(cross((abs(bent.z) < 0.9f) ? float3(0.0f, 0.0f, 1.0f) : float3(1.0f, 0.0f, 0.0f), bent));
	const float3 facet = normalize(bent + r * (cos(turn) * t0 + sin(turn) * cross(bent, t0)));
	float3 dir = reflect(normalize(p - v.eye.xyz), facet);
	const float in = dot(dir, n);

	/* never into the wall */
	dir = (in < 0.02f) ? normalize(dir + n * (0.02f - in)) : dir;

	float3 c = rm_rtdir_mirror_seen(v, px, ray(p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k), dir, 0.0f, MTL_RTSUN_RANGE),
			distance(p, v.eye.xyz), a * a, (v.bounce.z > 0.0f) ? v.bounce.z : 1.0f, 1.0f,
			styles, ias, inst, tmat, ntris, self, tile, atlas, verts, idx, g, brec, hits, skins, lights, grid, dl, mir, relit);

	/*
	 * TASK459 (r_burst): the fire of the view's bursts on the ray's way, over what the ray found behind it, in the
	 * head room the other colours of the ray have. under is what it leaves of what is behind it.
	 */
	if (mir.n != 0u)
	{
		const float4 f = rm_mirror_fire(mir, p, dir, (relit.end > 0.0f) ? relit.end : MTL_RTSUN_RANGE, rm_mirror_grain(float2(px)),
				MTL_BURST_MIRROR_STEPS);

		c = f.rgb * ((v.bounce.z > 0.0f) ? v.bounce.z : 1.0f) + c * (1.0f - f.a);
		under = 1.0f - f.a;
	}

	return c;
}

/*
 * TASK450 (r_rt_glass): what the glass of a monitor mirrors at the pixel
 * px of depth d and normal n, as the light that the resolve adds to the
 * glass's own colour (mtl_gb_glass): one ray in the mirror's direction, not
 * spread, so the picture in the glass is sharp and has no noise that a
 * history would have to smooth; at its end what rm_rtdir_mirror_walk finds,
 * a model's skin in its light, a wall in the lightmap's light, a lamp, the
 * sky. They are colours as the picture shows them: a wall's mean colour is
 * its file's, which the picture draws MTL_RTDIR_GLASS_WALL times as bright,
 * and where the view traces at the head room of TASK433 the walk's colours
 * have it (lit, the view's exposure and sky), with the room's brightness of
 * r_rt_adapt in it. The glass is no world pixel, which the tone pass would
 * bring back, so the head room is taken out here, once (back). How much
 * of it the glass gives back is mtl_rtdir_glass's, by the angle of the
 * view; glass.x is the setting.
 *
 * The first model in the glass is in the light that the traced picture
 * has where the ray met it, not in the lightmap's under its feet
 * (mtl_rtdir_glass_relit): the direct light there, towards the glass, with
 * its shadow rays, so the monitor's own glow (TASK455), a shot's flash, the
 * mood and the adapted brightness are on it as they are on the model that
 * is looked at. A model with a light of its own (a blast) stays as it is.
 */
static float3
rm_rtdir_glass(constant rm_rtdir_view &v, uint2 px, float d, float3 n, float2 glass, constant packed_float3 *styles,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		device const uint *self, texture2d_array<float> atlas, device const float4 *verts,
		device const uint *idx, constant rm_rtdir_geom &g, device const uint *brec,
		device const uint *hits, constant rm_rthit_skins &skins, device const rm_rtdir_light *lights,
		device const uint *grid, constant rm_rtdir_dlight *dl)
{
	const float3 p = rm_rtdir_position(v, px, d);
	const float3 eye = normalize(v.eye.xyz - p);
	const float part = mtl_rtdir_glass(dot(n, eye), glass.x);

	if (!(part > 0.0f))
	{
		return float3(0.0f);
	}

	const float3 dir = reflect(-eye, n);
	const float from = distance(p, v.eye.xyz);
	const float shown = (v.bounce.y > 0.0f) ? v.bounce.y : v.exposure;
	const float lit = (v.bounce.z > 0.0f) ? v.bounce.z : 1.0f;
	const float back = ((v.bounce.y > 0.0f) && (v.exposure > 0.0f)) ? v.bounce.y / v.exposure : 1.0f;
	rm_rtdir_met met = { float3(0.0f), 0.0f, 0u, 0u, float2(0.0f) };
	float3 seen = back * rm_rtdir_mirror_walk(v, ray(p + n * mtl_rtao_bias(from, v.bias_k), dir, 0.0f, MTL_RTSUN_RANGE), from, 0.0f,
			lit, 1.0f, MTL_RTDIR_GLASS_WALL, styles, ias, inst, tmat, ntris, self, atlas, verts, idx, g, brec, hits, skins, met);
	float3 model = back * met.part;

	if (met.dist > 0.0f)
	{
		const mtl_rthit_at_t row = mtl_rthit_at(hits, met.inst, met.prim, met.bc.x, met.bc.y);

		if (row.known && mtl_rtdir_glass_lit(row.r, row.g, row.b))
		{
			rm_rtdir_tally t = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };

			t.bent = -dir;
			t.polish = t.gain = 0.0f;
			t.lamps = t.sun = float3(0.0f);

			/* a little before the model, so that its own skin does not shade it */
			const float3 raw = rm_rtdir_direct(v, p + dir * max(met.dist - MTL_RTDIR_GLASS_BEFORE, 0.0f), -dir, styles, ias, inst,
					tmat, ntris, lights, grid, dl, self, t);
			const float4 l = rm_rtdir_out(raw, shown, 1.0f);
			const float room = glass.y * mtl_rtdir_glass_grey(row.r, row.g, row.b);

			/* met.part / lit: the model as the table has it, its skin in the stock light */
			model = (met.part / lit) * float3(mtl_rtdir_glass_relit(row.r, l.r, room), mtl_rtdir_glass_relit(row.g, l.g, room),
					mtl_rtdir_glass_relit(row.b, l.b, room));
		}
	}

	/* the room behind the model by the glass's part, the model by its own (mtl_rtdir_glass_model) */
	seen = max(seen - back * met.part, float3(0.0f));

	const float top = max(seen.r, max(seen.g, seen.b)), mtop = max(model.r, max(model.g, model.b));
	const float mpart = mtl_rtdir_glass_model(part);

	return float3(mtl_rtdir_glass_light(seen.r, top, part) + mtl_rtdir_glass_light(model.r, mtop, mpart),
			mtl_rtdir_glass_light(seen.g, top, part) + mtl_rtdir_glass_light(model.g, mtop, mpart),
			mtl_rtdir_glass_light(seen.b, top, part) + mtl_rtdir_glass_light(model.b, mtop, mpart));
}

#include "rm_rtgloss.h"   /* TASK430: floors and metal that answer the lamps (r_rt_gloss) */
#endif

kernel void
rm_rtdir_trace(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> lm [[texture(3)]],
		texture2d<float, access::read> base [[texture(4)]],
		texture2d<float, access::write> vis_out [[texture(5)]],
		texture2d<float, access::write> light_out [[texture(6)]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant packed_float3 *styles [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device atomic_uint *counts [[buffer(6)]],
		device const uint *grid [[buffer(7)]],
		device const rm_rtdir_light *lights [[buffer(9)]],
		constant rm_rtdir_dlight *dl [[buffer(10)]],
		device const uint *self [[buffer(11)]],
		device const ushort *tile [[buffer(12)]],
		texture2d_array<float> atlas [[texture(7)]],
		device const float4 *verts [[buffer(13)]],
		device const uint *idx [[buffer(14)]],
		constant rm_rtdir_geom &g [[buffer(15)]],
		device const uint *brec [[buffer(16)]],
#ifdef RM_RTDIR_DETAIL_TU
		texture2d<float, access::read> albedo [[texture(8)]],
		constant float &shine [[buffer(17)]],
		device const uint *hits [[buffer(18)]],           /* TASK442: the frame's table of its models (rmb_rt_bind_hits) */
		constant rm_rthit_skins &skins [[buffer(19)]],    /* and their skins */
		constant rm_gloss &gl [[buffer(20)]],     /* TASK430 (r_rt_gloss) */
		device const uint *gmap [[buffer(21)]],       /* the map's table of its triangles' polish and its damp places (rm_gloss_map) */
		constant rm_mirror_u &mir [[buffer(23)]],     /* TASK459: the mirrors' models in the room's light; 22 is the glass's */
#endif
		uint2 px [[thread_position_in_grid]])
{
	const bool inside = (px.x < light_out.get_width()) && (px.y < light_out.get_height());
	uint m = MTL_GB_MAT_NONE, world = 0u;
	float d = 1.0f;
	float4 nn = float4(0.0f);
	rm_rtdir_tally t = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };

	if (inside)
	{
		m = mat.read(px).r;
	}

	if (inside && (m == MTL_GB_MAT_WORLD))
	{
		d = depth.read(px);
		nn = normal.read(px);
		world = (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a)) ? 1u : 0u;
	}

#ifdef RM_RTDIR_DETAIL_TU
	const float2 code = world ? float2(albedo.read(px).a, lm.read(px).a) : float2(0.0f);

	/* the face tilted by the two alphas that rm_gb_detail_px packed */
	t.bent = world ? mtl_detail_untilt(normalize(nn.xyz * 2.0f - 1.0f), code.x, code.y) : float3(0.0f);
	t.polish = float(mtl_detail_bit(code.x) + 2 * mtl_detail_bit(code.y)) / 3.0f;
	t.gain = (world && mtl_detail_packed(code.y)) ? shine * mtl_detail_gain(t.polish, 1.0f) : 0.0f;
	t.lamps = t.sun = float3(0.0f);

	/* TASK451: a wall by its class is level, and its polish is the albedo's whole alpha */
	const int width = world ? mtl_material_width(code.y) : -1;
	const bool classed = width >= 0;
	const float worn = mtl_material_unpack(code.x);

	if (classed)
	{
		t.bent = normalize(nn.xyz * 2.0f - 1.0f);
		t.polish = mtl_material_as_polish(width, worn);
		t.gain = shine * mtl_material_gain(worn) * mtl_material_slant(dot(t.bent, normalize(v.eye.xyz - rm_rtdir_position(v, px, d))));
	}
#endif

	/* the traced light, from the lights alone (no texture reaches rm_rtdir_direct) */
	const float3 raw = world ? rm_rtdir_direct(v, rm_rtdir_position(v, px, d), normalize(nn.xyz * 2.0f - 1.0f), styles, ias,
			inst, tmat, ntris, lights, grid, dl, self, t) : float3(0.0f);

	/* TASK189: the sky light and the sun, from their rays alone (no texture reaches rm_rtdir_open) */
	const float3 open = world ? rm_rtdir_open(v, px, rm_rtdir_position(v, px, d), normalize(nn.xyz * 2.0f - 1.0f), ias,
			inst, tmat, ntris, tile, t) : float3(0.0f);

	/* slice 2: the bounce, the stock lightmap read at its hit alone (never at the pixel) */
	const float3 bounce = world ? rm_rtdir_bounce(v, px, rm_rtdir_position(v, px, d), normalize(nn.xyz * 2.0f - 1.0f),
			ias, inst, tmat, ntris, tile, atlas, verts, idx, g, brec, t) : float3(0.0f);

	/* the fit's sample: the lightmap enters the frame's sums, never a pixel's light */
	const uint sampled = (world && rm_rtdir_fit_at(px)) ? 1u : 0u;
	const uint2 fit = sampled ? rm_rtdir_fit_sample(lm, px, raw) : uint2(0u);

	if (inside)
	{
		/* a traced world pixel takes the traced light; any other pixel its light as it was, bit for bit */
		if (world)
		{
#ifdef RM_RTDIR_DETAIL_TU
			/* TASK430: the highlights and the mirror join the light, so they have the wall's colour, as metal has them; more of it at a slant */
			/*
			 * TASK451: a polished place of a wall by its class keeps less of its lamps' dull light. Of that light as it is
			 * under the limit: taken off before, a light that is cut there had changed its colour and lost nothing.
			 */
			const float4 lamps = rm_rtdir_out(raw, v.exposure, v.sun.w);
			const float4 dull = rm_rtdir_out_open(classed ? float4(lamps.rgb * mtl_material_keep(worn), lamps.a) : lamps,
					open + bounce, v.show, v.sun.w);
			float3 gloss = t.lamps * (MTL_RTDIR_UNIT * v.exposure) + t.sun;

			if ((t.gain > 0.0f) && mtl_material_mirrors(classed, t.polish) && (v.show == 0u))
			{
				const float3 p = rm_rtdir_position(v, px, d), n = normalize(nn.xyz * 2.0f - 1.0f);
				const float slant = 1.0f - mtl_clamp01(dot(n, normalize(v.eye.xyz - p)));

				const float3 was = gloss;
				float under = 1.0f;   /* TASK459: what a burst's fire in the metal leaves of what is behind it */

				const float3 seen = rm_rtdir_mirror(v, px, p, n, styles, ias, inst, tmat, ntris, self, tile, atlas, verts, idx, g, brec,
						t.bent, t.polish, hits, skins, lights, grid, dl, mir, under) * (t.gain * (1.0f + 2.0f * slant * slant * slant));

				/* rusty steel is no looking glass: the room in it stays a modest part, which the head room makes smaller too (TASK433) */
				gloss += seen * min(1.0f, 0.4f * shine * ((v.bounce.z > 0.0f) ? v.bounce.z : 1.0f) / max(max(seen.r, max(seen.g, seen.b)), 0.0001f));

				/*
				 * TASK459 (r_burst): a burst's light has its highlight in the metal where the burst's fire now stands in it.
				 * Not both: under the fire the lamps' highlights give way to it, and the brighter of the two is kept, so
				 * the fire never makes a hole in its own light.
				 */
				if (under < 1.0f)
				{
					gloss = max(gloss - (1.0f - under) * (t.lamps * (MTL_RTDIR_UNIT * v.exposure)), was);
				}
			}

			/* made to fit as a whole: cut channel by channel, a bright red in it turned yellow, and green on blue-grey steel */
			const float3 room = max(float3(mtl_material_top(classed, v.sun.w)) - dull.rgb, 0.0f) / max(gloss, 0.0001f);

			float4 lit = float4(dull.rgb + gloss * min(1.0f, min(room.r, min(room.g, room.b))), dull.a);

			/* TASK430 (r_rt_gloss): the one test of its strength. Without it the light is what it was, to the bit. */
			if ((gl.strength > 0.0f) && (v.show == 0u))
			{
				lit = rm_rtgloss_light(v, gl, px, rm_rtdir_position(v, px, d), normalize(nn.xyz * 2.0f - 1.0f), lit, albedo, gmap, styles,
						ias, inst, tmat, ntris, lights, grid, self, tile, atlas, verts, idx, g, brec, hits, skins, dl, mir);
			}

			light_out.write(lit, px);
#else
			light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w), px);
#endif
			vis_out.write(rm_rtdir_vis(v.show, t), px);
		}
		else
		{
			light_out.write(base.read(px), px);
			vis_out.write(float4(0.0f), px);
		}
	}

	/* the frame's counts, one atomic per SIMD group and count */
	{
		const uint c_w = simd_sum(world), c_i = simd_sum(t.inrange), c_r = simd_sum(t.rays), c_l = simd_sum(t.lit);
		const uint c_fl = simd_sum(fit.x), c_fr = simd_sum(fit.y), c_fn = simd_sum(sampled), c_c = simd_sum(t.capped);
		const uint c_sr = simd_sum(t.sky_rays), c_sh = simd_sum(t.sky_hits), c_ur = simd_sum(t.sun_rays);
		const uint c_ul = simd_sum(t.sun_lit), c_br = simd_sum(t.bounce_rays), c_bh = simd_sum(t.bounce_hits);

		if (simd_is_first())
		{
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_WORLD], c_w, memory_order_relaxed);
			rm_rtdir_add64(&counts[RM_RTDIR_C_INRANGE], &counts[RM_RTDIR_C_INRANGE_HI], c_i);
			rm_rtdir_add64(&counts[RM_RTDIR_C_RAYS], &counts[RM_RTDIR_C_RAYS_HI], c_r);
			rm_rtdir_add64(&counts[RM_RTDIR_C_LIT], &counts[RM_RTDIR_C_LIT_HI], c_l);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_FIT_LM], c_fl, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_FIT_RAW], c_fr, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_FIT_N], c_fn, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_CAPPED], c_c, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_SKY_RAYS], c_sr, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_SKY_HITS], c_sh, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_SUN_RAYS], c_ur, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_SUN_LIT], c_ul, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_BOUNCE_RAYS], c_br, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTDIR_C_BOUNCE_HITS], c_bh, memory_order_relaxed);
		}
	}
}

#ifdef RM_RTDIR_DETAIL_TU
/*
 * TASK450 (r_rt_glass): the glass of the monitors, after the trace above
 * in its own pass and with its bindings: a pixel of the glass
 * (MTL_GB_MAT_GLASS, which that trace copies as it is) gets what it
 * mirrors as its light, which the resolve adds to the glass's own colour
 * (mtl_gb_glass); no other pixel is written. It runs only while the
 * setting is above 0 (rmb_rtdir.m), so with 0 nothing of it is there. A
 * development view of the light (r_rt_direct_show) has no mirror.
 */
kernel void
rm_rtdir_glass_trace(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> base [[texture(4)]],    /* the raster's light: its alpha is how whole a shot glass is (mtl_gb_glass_whole) */
		texture2d<float, access::write> light_out [[texture(6)]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant packed_float3 *styles [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device const uint *grid [[buffer(7)]],
		device const rm_rtdir_light *lights [[buffer(9)]],
		constant rm_rtdir_dlight *dl [[buffer(10)]],
		device const uint *self [[buffer(11)]],
		texture2d_array<float> atlas [[texture(7)]],
		device const float4 *verts [[buffer(13)]],
		device const uint *idx [[buffer(14)]],
		constant rm_rtdir_geom &g [[buffer(15)]],
		device const uint *brec [[buffer(16)]],
		device const uint *hits [[buffer(18)]],
		constant rm_rthit_skins &skins [[buffer(19)]],
		constant float2 &glass [[buffer(22)]],    /* the setting, and how bright the room is shown (rmb_rtdir_set_glass); 20 and 21 are the gloss's */
		uint2 px [[thread_position_in_grid]])
{
	if ((px.x >= light_out.get_width()) || (px.y >= light_out.get_height()) || (mat.read(px).r != MTL_GB_MAT_GLASS) ||
		(v.show != 0u))
	{
		return;
	}

	const float d = depth.read(px);
	const float4 nn = normal.read(px);

	if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))
	{
		const float whole = mtl_gb_glass_whole(base.read(px).a, 0.0f, 0.0f);

		light_out.write(float4(whole * rm_rtdir_glass(v, px, d, normalize(nn.xyz * 2.0f - 1.0f), glass, styles, ias, inst, tmat, ntris,
				self, atlas, verts, idx, g, brec, hits, skins, lights, grid, dl), 1.0f), px);
	}
}
#endif

#ifndef RM_RTDIR_DETAIL_TU
/*
 * r_rt_direct_show over the resolved view: 1, 3 and 4, the direct term
 * alone (the light the resolve reads, on white albedo; 4 the dynamic
 * lights' term only; TASK189's 5 and 6 the sky light's and the sun's
 * terms alone, the kernel writing them by themselves; slice 2's 7 the
 * bounce alone); 2, the shadow
 * visibility (grey, the share of the lights in range whose ray reached
 * them; dark blue where no light is in range); black on every pixel that
 * is not a traced world pixel.
 */
fragment float4
rm_fragment_rtdir_show(rm_fs_varying in [[stage_in]],
		constant rm_rtdir_view &v [[buffer(0)]],
		texture2d<float> vis [[texture(0)]],
		texture2d<float> light [[texture(1)]])
{
	const uint2 px = uint2(in.position.xy);
	const float4 s = vis.read(px);

	if (s.b < 0.5f)
	{
		return float4(0.0f, 0.0f, 0.0f, 1.0f);
	}

	if (v.show == 2u)
	{
		return (s.g < 0.5f) ? float4(0.0f, 0.0f, 0.25f, 1.0f) : float4(s.r, s.r, s.r, 1.0f);
	}

	return float4(light.read(px).rgb, 1.0f);
}
#endif /* RM_RTDIR_DETAIL_TU */
