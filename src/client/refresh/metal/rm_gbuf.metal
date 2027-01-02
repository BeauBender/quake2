/*
 * Copyright (C) 1997-2001 Id Software, Inc.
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * The shaders of ref_metal's G-buffer (RT2, TASK54;
 * docs/plans/metal-raytracing-design.md, section 3), beside
 * rm_shaders.metal's, whose stock functions they repeat and extend:
 *
 * - the G-buffer raster: the world's and an alias model's vertices as
 *   rm_vertex_world and rm_vertex_alias place them, with this frame's
 *   unjittered and the previous frame's clip position and the normal;
 *   one fragment function writes the albedo (the texel), the normal
 *   (rgb10a2: alpha 1 with a normal, 0 without; at r_rt_water_hits 1 the
 *   water's marks, rm_rtwater.metal's last draw of the raster, blend it to
 *   2/3 and 1/3, TASK162), the material id (r8uint), the motion vector (rg16float)
 *   and the light the stock product multiplies by (rgba8: the lightmap
 *   sample, the vertex colour, the warp's colour, or white), and while
 *   the shadows trace (rm_gb_surf, TASK131) the surface (r32uint: a
 *   static world draw's vertex and entity, mtl_rts_gb_value);
 * - the forward pass with a motion vector: the stock fragment's colour
 *   and the motion vector as a second attachment;
 * - the lighting resolve: the stock product from the attachments
 *   (mtl_gb_resolve, common/mtl_gbuf_math.h, held by the host test);
 * - the copy of a render-size view into the frame (a bilinear stretch).
 *
 * =======================================================================
 */

#include <metal_stdlib>

using namespace metal;

#include "common/mtl_shader_math.h"
#include "common/mtl_pixel_lights.h"
#include "common/mtl_gbuf_math.h"
#include "common/mtl_rtp_math.h"   /* FIX219: the G-buffer depth and normal tests (mtl_rtp_below1, mtl_rtp_above_half) */
#include "common/mtl_detail_math.h"   /* TASK432: a wall's detail up close */
#include "common/mtl_relief_math.h"   /* TASK429: and its worked shape */
#include "common/mtl_material_math.h" /* TASK451: a wall's shine by its class */
#include "common/mtl_iq_math.h"    /* TASK110 slice 3a: the region and linear depth views */
#include "common/mtl_skin_math.h"  /* TASK437: a skin's detail up close */
#include "common/mtl_display_math.h"   /* TASK452: a screen's display, sharp */

/* 0 the texel alone, 1 the texel and the lightmap, 2 the vertex colour times the texel, 3 the vertex colour alone */
constant int rm_gb_kind [[function_constant(2)]];
constant bool rm_gb_normals [[function_constant(3)]];   /* the world's per-vertex normals at buffer 2 */
constant bool rm_gb_atest [[function_constant(4)]];     /* gl1's alpha test, GL_GREATER 0.666 */
constant bool rm_gb_surf [[function_constant(5)]];      /* TASK131: the surface attachment at colour 5 (the raster while the shadows trace) */
constant bool rm_gb_skin [[function_constant(7)]];      /* TASK437: an alias model whose skin has detail (rm_skin.c) */
constant bool rm_gb_lit = (rm_gb_kind == 4);     /* 1 with the dynamic lights for each pixel (TASK382), the motion path alone */
constant bool rm_gb_detail [[function_constant(6)]];    /* TASK432: the raster's lightmapped draws while r_detail is on */
constant bool rm_gb_seen = rm_gb_lit || rm_gb_detail;    /* the place from the eye in pt, and the lights */
constant bool rm_gb_lm = (rm_gb_kind == 1) || rm_gb_lit;
constant bool rm_gb_tex = (rm_gb_kind != 3);

/* rm_wvert_t, rm_avert_t, rm_gb_avx_t, rmb_uniforms3d_t, rmb_uniforms_lm_t, rm_gb_uniforms_t, rm_gb_resolve_t */
struct rm_wvert
{
	float4 pos;
	float2 uv;
	float2 lmuv;
	float4 lmrect;
};

static_assert(sizeof(rm_wvert) == 48, "rm_wvert_t's 48 bytes");

struct rm_avert
{
	float4 pos;
	float2 uv;
	float2 pad;
	float4 color;
};

static_assert(sizeof(rm_avert) == 48, "rm_avert_t's 48 bytes");

struct rm_gb_avx
{
	float4 prev;
	float4 normal;
};

static_assert(sizeof(rm_gb_avx) == 32, "rm_gb_avx_t's 32 bytes");

struct rm_uniforms3d
{
	float4x4 mvp;
	float4 color;
};

static_assert(sizeof(rm_uniforms3d) == 80, "rmb_uniforms3d_t's 80 bytes");

struct rm_uniforms_lm
{
	int env;
	float scale;
	uint slice;
	uint filter;
	float flat;   /* TASK173: r_rt_flatlight, the raster's light in place of the lightmap sample; 0 the sample */
};

static_assert(sizeof(rm_uniforms_lm) == 20, "rmb_uniforms_lm_t's 20 bytes");

struct rm_uniforms_mv
{
	float4x4 cur;
	float4x4 prev;
	float4x4 nrm;
	float2 half_vp;
	uint material;
	uint ent;           /* the surface attachment's entity (rm_gb_uniforms_t); read by rmb_gbuf_bind_world, not here */
};

static_assert(sizeof(rm_uniforms_mv) == 208, "rm_gb_uniforms_t's 208 bytes");

struct rm_uniforms_resolve
{
	int env;
	float scale;
	float lim;      /* HD6: the light's limit, 1 but for a traced light under r_hdr 1 */
	float top;      /* HD6: the path's limit; unread here */
};

static_assert(sizeof(rm_uniforms_resolve) == 16, "rm_gb_resolve_t's 16 bytes");

/* rm_shaders.metal's rm_varying3d, member for member, then the G-buffer's */
struct rm_varying_gb
{
	float4 position [[position]];
	float2 uv;
	float2 lmuv;
	float4 color;
	float4 pt;
	float4 lmrect [[flat]];
	float4 cur;         /* this frame's clip position, unjittered */
	float4 prev;        /* the previous frame's */
	float3 normal;      /* world space */
	uint surf [[flat, function_constant(rm_gb_surf)]];   /* the surface attachment's value (mtl_rts_gb_value) */
	float3 mpos [[function_constant(rm_gb_skin)]];       /* TASK437: the place and the normal in the model's space */
	float3 mnrm [[function_constant(rm_gb_skin)]];
};

static mtl_rgba_t
rm_gb_rgba(float4 v)
{
	mtl_rgba_t c;

	c.r = v.r;
	c.g = v.g;
	c.b = v.b;
	c.a = v.a;
	return c;
}

static float4
rm_gb_f4(mtl_rgba_t c)
{
	return float4(c.r, c.g, c.b, c.a);
}

/* rm_shaders.metal's rm_lm_sample_cubic: the lightmap texel the stock fragment reads */
static float4
rm_gb_lm_sample(texture2d_array<float> lm, sampler s, float2 uv, uint slice, float4 rect, uint filter)
{
	if (filter == 0 || !mtl_lm_rect_valid(rect.x, rect.y, rect.z, rect.w))
	{
		return lm.sample(s, uv, slice);
	}

	float2 size = float2(float(lm.get_width()), float(lm.get_height()));
	float2 x = uv * size;
	mtl_cubic_taps_t t = mtl_lm_cubic(x.x, x.y, rect.x, rect.y, rect.z, rect.w);

	return t.w00 * lm.sample(s, float2(t.x0, t.y0) / size, slice, level(0.0f)) +
		t.w10 * lm.sample(s, float2(t.x1, t.y0) / size, slice, level(0.0f)) +
		t.w01 * lm.sample(s, float2(t.x0, t.y1) / size, slice, level(0.0f)) +
		t.w11 * lm.sample(s, float2(t.x1, t.y1) / size, slice, level(0.0f));
}

static float2
rm_gb_motion(rm_varying_gb in, constant rm_uniforms_mv &m)
{
	mtl_mv_t mv = mtl_gb_motion(in.cur.x, in.cur.y, in.cur.w, in.prev.x, in.prev.y, in.prev.w, m.half_vp.x, m.half_vp.y);

	return float2(mv.x, mv.y);
}

/* the world's vertices: rm_vertex_world's position (jittered with the projection), and the unjittered ones */
vertex rm_varying_gb
rm_vertex_world_gb(uint vid [[vertex_id]],
		const device rm_wvert *v [[buffer(0)]],
		constant rm_uniforms3d &u [[buffer(1)]],
		const device float4 *n [[buffer(2), function_constant(rm_gb_normals)]],
		constant rm_uniforms_mv &m [[buffer(3)]],
		constant uint &tag [[buffer(4), function_constant(rm_gb_surf)]],
		constant rm_plights &pl [[buffer(5), function_constant(rm_gb_seen)]])
{
	rm_varying_gb out;
	float4 p = u.mvp * v[vid].pos;

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = v[vid].uv;
	out.lmuv = v[vid].lmuv;
	out.lmrect = v[vid].lmrect;
	out.color = u.color;
	out.pt = float4(0.0f);
	out.cur = m.cur * v[vid].pos;
	out.prev = m.prev * v[vid].pos;
	out.normal = float3(0.0f);

	if (rm_gb_seen)
	{
		out.pt = float4(v[vid].pos.xyz - pl.eye.xyz, 0.0f);
	}

	if (rm_gb_normals)
	{
		out.normal = (m.nrm * float4(n[vid].xyz, 0.0f)).xyz;
	}

	/* the vertex of the world's buffer and the entity (mtl_rts_gb_value); tag 0 for a dynamic draw */
	if (rm_gb_surf)
	{
		out.surf = (tag != 0u) ? tag + vid : 0u;
	}

	return out;
}

/* an alias model's: rm_vertex_alias's position, the previous frame's from x */
vertex rm_varying_gb
rm_vertex_alias_gb(uint vid [[vertex_id]],
		const device rm_avert *v [[buffer(0)]],
		constant rm_uniforms3d &u [[buffer(1)]],
		const device rm_gb_avx *x [[buffer(2)]],
		constant rm_uniforms_mv &m [[buffer(3)]])
{
	rm_varying_gb out;
	float4 p = u.mvp * v[vid].pos;

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = v[vid].uv;
	out.lmuv = float2(0.0f);
	out.lmrect = float4(0.0f);
	out.color = v[vid].color;
	out.pt = float4(0.0f);
	out.cur = m.cur * v[vid].pos;
	out.prev = m.prev * x[vid].prev;
	out.normal = (m.nrm * float4(x[vid].normal.xyz, 0.0f)).xyz;

	if (rm_gb_skin)
	{
		out.mpos = v[vid].pos.xyz;
		out.mnrm = x[vid].normal.xyz;
	}

	/* an alias model names no surface */
	if (rm_gb_surf)
	{
		out.surf = 0u;
	}

	return out;
}

/*
 * TASK437: the texel of a skin with detail (common/mtl_skin_math.h): read
 * smoothed with its borders made steeper, the grain of its material, and
 * what the slopes of the painting's relief and of the grain make of it
 * under the light from sk.light, with bare metal's highlight. The slopes
 * tilt the model's own normal by the change of the height from pixel to
 * pixel. For the forward pass with the motion (rm_fragment_mv), where
 * the weapon in the hand is drawn (rm_gb_entity_split), and for the
 * raster, where it is drawn when the models are traced
 * (rm_rtm_entity_split). TASK460: a baked skin's two pictures (sk.k.y,
 * rm_skinbake.c) are the finer colour and the height's slopes with the
 * highlight's share, both read with their mips, so what is finer than a
 * pixel fades and does not crawl; the slopes tilt the normal by the texel's
 * own change from pixel to pixel, which is one for a whole triangle.
 */
constexpr sampler rm_skin_baked_smp(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(8));

static float3
rm_skin_texel(rm_varying_gb in, constant rm_skin_u &sk, texture2d<float> tex, texture2d<float> lo, texture2d<float> hi, sampler smp)
{
	const float2 p = in.uv * float2(float(hi.get_width()), float(hi.get_height())), px = dfdx(p), py = dfdy(p);
	const float texel = 1.0f / max(max(length(px), length(py)), 1.0e-4f);   /* a texel's width in pixels */
	const float3 dx = dfdx(in.mpos), dy = dfdy(in.mpos);
	const float nl = length(in.mnrm);

	if (sk.k.y > 0.5f)
	{
		const float4 a = lo.sample(rm_skin_baked_smp, in.uv), b = hi.sample(rm_skin_baked_smp, in.uv);
		float3 cb = a.rgb;

		if (nl > 0.0f)
		{
			const float3 n = in.mnrm / nl, r1 = cross(dy, n), r2 = cross(n, dx);
			const float det = dot(dx, r1);
			const float unit = sqrt(abs(det) / max(abs(px.x * py.y - px.y * py.x), 1.0e-8f));
			const float2 sl = float2(mtl_skin_slope(b.x), mtl_skin_slope(b.y)) * sk.k.x;
			const float3 nb = normalize(abs(det) * n - sign(det) * unit * (dot(sl, px) * r1 + dot(sl, py) * r2));
			const float3 v = normalize(sk.eye.xyz - in.mpos);

			cb *= mtl_skin_ratio(dot(n, sk.light.xyz), dot(nb, sk.light.xyz)) *
				(1.0f + mtl_skin_shine(dot(nb, normalize(sk.light.xyz + v)), b.z, sk.k.x));
		}

		return saturate(cb);
	}

	const float4 s = rm_skin_colour(rm_skin_smooth(tex, smp, in.uv).rgb, lo, hi, smp, in.uv, sk.k.x, 1.0f);
	const float metal = mtl_skin_metal(s.r, s.g, s.b);
	const float grain = mtl_skin_grain(p.x, p.y, metal, texel);
	const float h = (s.a * MTL_SKIN_RELIEF + grain) * sk.k.x;   /* in texels */
	float3 c = s.rgb * (1.0f + MTL_SKIN_GRAIN_COLOUR * grain * sk.k.x);

	if (nl > 0.0f)
	{
		const float3 n = in.mnrm / nl, r1 = cross(dy, n), r2 = cross(n, dx);
		const float det = dot(dx, r1);
		/* a texel's width on the model, by the areas a pixel covers on both */
		const float unit = sqrt(abs(det) / max(abs(px.x * py.y - px.y * py.x), 1.0e-8f));
		const float3 nb = normalize(abs(det) * n - sign(det) * unit * (dfdx(h) * r1 + dfdy(h) * r2));
		const float3 v = normalize(sk.eye.xyz - in.mpos);

		c *= mtl_skin_ratio(dot(n, sk.light.xyz), dot(nb, sk.light.xyz)) *
			(1.0f + mtl_skin_shine(dot(nb, normalize(sk.light.xyz + v)), metal, sk.k.x));
	}

	return saturate(c);
}

struct rm_gb_out
{
	float4 albedo [[color(0)]];
	float4 normal [[color(1)]];
	uint material [[color(2)]];
	float2 motion [[color(3)]];
	float4 light [[color(4)]];
	uint surface [[color(5), function_constant(rm_gb_surf)]];
};

/* rm_detail.h's rm_detail_t */
struct rm_detail
{
	float color, bump, shape;
	float tile_s, tile_t;
	int on;
	int pack;
	int lit;
	float shine;
	float size_u, size_v;
	packed_float3 metal;
	packed_float3 ratio;
	int nrivets;
	packed_float2 rivets[32];
	float worn_mid, worn_spread, worn_stain, worn_level, worn_width, worn_tint;   /* TASK451: rm_material_wall's numbers */
};

static_assert(sizeof(rm_detail) == 352, "rm_detail_t's 352 bytes");

constexpr sampler rm_gb_dsmp(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(8));

static float
rm_gb_lum(float3 c)
{
	return dot(c, float3(0.299f, 0.587f, 0.114f));
}

/* how fast v (a number of the surface) grows for each unit along it, as a direction: r1, r2 and det from its place's derivatives */
static float3
rm_gb_along(float v, float3 r1, float3 r2, float det)
{
	return (r1 * dfdx(v) + r2 * dfdy(v)) / det;
}

static float3
rm_gb_unit(float3 v)
{
	const float len = length(v);

	return (len > 0.0f) ? v / len : float3(0.0f);
}

/* what a place of a wall is made of: gathered from its surface, its seams, rivets and streaks */
struct rm_gb_place
{
	float3 color;
	float2 slope;    /* of the large shapes */
	float rust;      /* 0 metal, 1 rust */
	float bumps;     /* how much of the fine picture's bumps is there, 0 to 1: nothing to do with mtl_detail_rough, a highlight's width */
	float worn;      /* rubbed bright */
	float dull;      /* TASK429: grimed over, so that even bare metal hardly shines */
};

/* paint: light and dark of the bare metal, times a number */
static void
rm_gb_paint(thread rm_gb_place &q, constant rm_detail &dt, float bright, float part)
{
	q.color = mix(q.color, float3(dt.metal) * bright, part);
}

/* rust laid over a place, part 0 to 1: its colour goes the way from metal to rust */
static void
rm_gb_stain(thread rm_gb_place &q, constant rm_detail &dt, float part)
{
	const float more = part * (1.0f - q.rust);

	q.color *= pow(float3(dt.ratio) * 0.85f, float3(more));
	q.rust += more;
}

/*
 * The panel's own: streaks of rust down from its upper seam, a dent, a deep
 * scratch. at: the place in units from its upper left corner; pixel: a
 * pixel's size in units; near: the fade of the large shapes. The streaks stay
 * at any distance, no thinner than a pixel.
 */
static void
rm_gb_panel_marks(thread rm_gb_place &q, constant rm_detail &dt, uint panel, float2 at, float fray, float pixel, float near)
{
	for (uint i = 0; i < 4; i++)
	{
		if (mtl_detail_rand(panel, 20 + i) < 0.45f)
		{
			const float wide = 0.7f + 2.2f * mtl_detail_rand(panel, 24 + i), w = max(wide, pixel);
			const float x = at.x - dt.size_u * (0.12f + 0.76f * mtl_detail_rand(panel, 28 + i)) - 1.5f * fray;
			const float end = dt.size_v * (0.15f + 0.6f * mtl_detail_rand(panel, 32 + i)) * (1.0f + 0.5f * fray);

			rm_gb_stain(q, dt, 0.75f * wide / w * exp(-x * x / (w * w)) * (1.0f - mtl_detail_step(0.2f * end, end, at.y)));
		}
	}

	if (!(near > 0.0f))
	{
		return;
	}

	if (mtl_detail_rand(panel, 40) < 0.4f)
	{
		const float2 mid = float2(dt.size_u, dt.size_v) * (0.25f + 0.5f * float2(mtl_detail_rand(panel, 41), mtl_detail_rand(panel, 42)));
		const float2 x = (at - mid) / (float2(6.0f, 8.0f) + 8.0f * mtl_detail_rand(panel, 43));
		const float r = length(x);

		/* a shallow bowl */
		if (r < 1.0f)
		{
			q.slope += x * 3.2f * (1.0f - r) * (1.0f - r) * near;
		}
	}

	if (mtl_detail_rand(panel, 44) < 0.45f)
	{
		const float turn = 0.5f + 2.2f * mtl_detail_rand(panel, 45), len = 7.0f + 12.0f * mtl_detail_rand(panel, 46);
		const float2 mid = float2(dt.size_u, dt.size_v) * (0.3f + 0.4f * float2(mtl_detail_rand(panel, 47), mtl_detail_rand(panel, 48)));
		const float2 dir = float2(cos(turn), sin(turn)), side = float2(-dir.y, dir.x);
		const float a = dot(at - mid, dir) / len, c = dot(at - mid, side) + 0.25f * fray + 0.9f * a * a;
		const float w = 0.24f * (1.0f - a * a), e = max(0.06f, pixel);

		/* a gouge down to bright metal */
		if (abs(a) < 1.0f)
		{
			const float in = (1.0f - mtl_detail_step(w - e, w + e, abs(c))) * near;

			rm_gb_paint(q, dt, 1.9f, 0.8f * in);
			q.rust *= 1.0f - in;
			q.slope += side * sign(c) * in * 0.7f;
			q.worn = max(q.worn, in);
		}
	}
}

/* the seam at a panel's edges, half a texel over them: a groove with a clean bright lip */
static void
rm_gb_seam(thread rm_gb_place &q, constant rm_detail &dt, float2 at, float near)
{
	const float2 size = float2(dt.size_u, dt.size_v);
	const float2 x = at - size * floor(at / size + 0.5f);
	const float g = min(abs(x.x), abs(x.y));
	const float wall = mtl_detail_step(0.1f, 0.3f, g) * (1.0f - mtl_detail_step(0.55f, 0.8f, g));

	q.rust *= mix(1.0f, mtl_detail_step(0.3f, 1.7f, g), near);
	rm_gb_paint(q, dt, 1.65f, 0.65f * near * mtl_detail_step(0.55f, 0.75f, g) * (1.0f - mtl_detail_step(1.4f, 1.7f, g)));
	rm_gb_paint(q, dt, 0.45f, near * (1.0f - mtl_detail_step(0.15f, 0.5f, g)));
	q.slope += near * 0.9f * wall * ((abs(x.x) < abs(x.y)) ? float2(sign(x.x), 0.0f) : float2(0.0f, sign(x.y)));
}

/*
 * The panel's rivets (TASK429), each a forged head of its own by its number
 * (mtl_detail_rivet): low, with a flat crown, an outline that is no circle,
 * the hammer's marks, and grit of its own, a piece of the rust's picture. It
 * has the plate's wear: the plate's rust goes on over it and gathers at its
 * foot, the crown is rubbed brighter than the sides, dirt lies in the gap
 * round it, more of it below. Some are rusted over, some rubbed bright, a few
 * chipped, worn flat, or gone with the hole left. The light on them is
 * painted too, from above, as on the wall's own picture, but dull: a glint is
 * the lights' own, on the bump.
 */
static void
rm_gb_rivets(thread rm_gb_place &q, constant rm_detail &dt, texture2d<float> det, uint panel, float2 at, float fray, float pixel, float near)
{
	const float big = (dt.on == MTL_RELIEF_ON) ? dt.worn_tint : 1.0f;   /* TASK429: how much larger than metal2_1's; all below is in units of its size */

	pixel /= big;

	for (int i = 0; i < dt.nrivets; i++)
	{
		const float2 place = (at - float2(dt.rivets[i])) / big;

		/* none is further off its place than 0.3 */
		if (abs(place.x) > 5.3f)
		{
			continue;
		}

		const uint own = mtl_detail_rivet_own(panel, i);
		const int state = mtl_detail_rivet_state(own);
		const float2 x = place - 0.6f * (float2(mtl_detail_rand(own, 1), mtl_detail_rand(own, 2)) - 0.5f);

		if (abs(x.x) > 5.0f)
		{
			continue;
		}

		/* a streak down from it */
		const float drips = mtl_detail_rand(own, 3);
		const bool gone = state == MTL_DETAIL_RIVET_IS_GONE;

		if (gone || (drips < 0.35f))
		{
			const float len = gone ? 30.0f : 7.0f + 60.0f * drips, wide = gone ? 1.1f : 0.8f, w = max(wide * (1.0f + 0.5f * x.y / len), pixel);
			const float off = x.x - 0.8f * fray;

			if (x.y > 0.0f)
			{
				rm_gb_stain(q, dt, (gone ? 0.95f : 0.75f) * wide / w * exp(-off * off / (w * w)) * mtl_detail_step(0.0f, 1.5f, x.y) *
						(1.0f - mtl_detail_step(0.1f * len, len, x.y)));
			}
		}

		if (!(near > 0.0f) || (dot(x, x) > 16.0f))
		{
			continue;
		}

		const mtl_detail_rivet_t rv = mtl_detail_rivet(own);
		const float2 c = x / rv.size;
		const float r = length(c), e = max(0.05f, pixel * 0.5f);

		if (gone)
		{
			/* the hole: dark, its lower edge lit, rust round it */
			const float in = 1.0f - mtl_detail_step(0.52f - e, 0.52f + e, r), edge = (1.0f - mtl_detail_step(0.6f, 0.8f, r)) * (1.0f - in);

			rm_gb_stain(q, dt, near * 0.9f * (1.0f - mtl_detail_step(0.8f, 1.7f, r + 0.4f * fray)));
			q.color *= 1.0f - near * in * 0.93f;
			q.color *= 1.0f + near * edge * (0.9f * c.y / max(r, 0.01f));
			q.slope += near * edge * c / max(r, 0.01f) * 0.9f;
			q.worn *= 1.0f - in;
			continue;
		}

		const mtl_detail_head_t h = mtl_detail_rivet_head(rv, own, c.x, c.y, max(0.04f, 0.6f * pixel / rv.size));
		const bool rusty = state == MTL_DETAIL_RIVET_IS_RUSTY;
		const bool bright = (state == MTL_DETAIL_RIVET_IS_WORN) || (state == MTL_DETAIL_RIVET_IS_FLAT);
		/* 1 below it, -1 above; and how far it stands out, 1 for the highest */
		const float low = c.y / max(r, 0.01f), tall = mtl_clamp01(rv.high * (1.45f - 1.1f * rv.crown));
		/* its own grit: a piece of the rust's picture, sharp up close, which the dirt round it has too; level where it is not read */
		const float4 grit = (h.way < 1.6f) ? det.sample(rm_gb_dsmp, c * (0.15f * big) + float2(mtl_detail_rand(own, 35), mtl_detail_rand(own, 36)),
				level(log2(max(pixel / rv.size * (0.15f * big * float(MTL_DETAIL_SIZE)), 1.0f)))) : float4(128.0f / 255.0f);
		/* its colour's change, half of mtl_detail_signed, and its height: written out, as the note of mtl_detail_math.h says */
		const float shade = grit.r * (127.5f / 127.0f) - 64.0f / 127.0f, pit = mtl_detail_signed(grit.a);
		/* on the plate: its shadow, a little below it, and dirt in the gap round it, more of it below, ragged and uneven */
		const float shadow = 0.6f * tall * (1.0f - mtl_detail_step(0.85f, 1.1f + 0.25f * tall, length(c - float2(0.1f, 0.3f) * tall)));
		const float dirt = mtl_clamp01((0.3f + 0.45f * mtl_detail_rand(own, 18)) * (1.0f + 1.2f * shade) * (0.65f + 0.35f * low)) *
			(1.0f - mtl_detail_step(1.0f, max(1.1f + 0.08f * low + 0.1f * mtl_detail_rand(own, 19) + 0.1f * fray +
							grit.a * (0.22f * 255.0f / 127.0f) - 0.22f * 128.0f / 127.0f, 1.03f), h.way));

		q.color *= 1.0f - near * max(shadow, dirt) * (1.0f - h.in);

		/* rust gathers at its foot, on the plate and on its side */
		const float foot = mtl_clamp01(1.6f * mtl_detail_rand(own, 38) - 0.6f + (rusty ? 0.5f : bright ? -0.2f : 0.0f));

		/* the band's end never comes down to its start: above a head with little rust it would, and the step would divide by nothing */
		rm_gb_stain(q, dt, near * foot * (1.0f - mtl_detail_step(0.04f, max(0.16f + 0.16f * foot + 0.14f * low, 0.06f),
						abs(h.way - 1.0f) + 0.22f * fray - 0.1f * low + grit.a * (0.3f * 255.0f / 127.0f) - 0.3f * 128.0f / 127.0f)));

		if (h.in > 0.0f)
		{
			const float head = near * h.in;
			/*
			 * where it is rubbed, which smooths it too: a patch over the crown, off
			 * its middle, of a shape of its own, and with an edge that the grit
			 * breaks, so that it is no ring
			 */
			const float2 from = c - (0.5f * float2(mtl_detail_rand(own, 41), mtl_detail_rand(own, 42)) - 0.25f);
			const float far = length(from), turn2 = 6.2831853f * mtl_detail_rand(own, 43), turn3 = 6.2831853f * mtl_detail_rand(own, 44);
			const float a2 = dot(from, float2(cos(turn2), sin(turn2))) / max(far, 0.01f), a3 = dot(from, float2(cos(turn3), sin(turn3))) / max(far, 0.01f);
			const float patch = far / (0.7f + 0.6f * (a2 * a2) + (0.88f * (a3 * a3) - 0.66f) * a3);   /* twice and three times round, written out */
			const float rub = (bright ? 1.0f : rusty ? 0.3f * mtl_detail_rand(own, 40) : 0.3f + 0.6f * mtl_detail_rand(own, 40)) *
				(1.0f - mtl_detail_step(0.5f * rv.crown, 0.45f + 0.6f * rv.crown, patch + grit.a * (0.6f * 255.0f / 127.0f) - 0.6f * 128.0f / 127.0f));
			const float rough = (rusty ? 1.0f : bright ? 0.7f : 0.7f + 0.3f * mtl_detail_rand(own, 37)) * (1.0f - 0.3f * rub);
			const float2 lumps = float2(mtl_detail_signed(grit.g), mtl_detail_signed(grit.b)) * (0.7f * rough);
			/* rust: the plate's goes on over it; on one that is as forged it has crept up from one side, and sits in the pits first */
			const float turn = 6.2831853f * mtl_detail_rand(own, 9);
			const float creep = rusty ? 1.0f : bright ? 0.0f : mtl_detail_step(0.55f, 0.8f,
					1.15f * mtl_detail_rand(own, 39) + 0.3f * dot(c, float2(cos(turn), sin(turn))) - grit.a * (0.9f * 255.0f / 127.0f) + 0.9f * 128.0f / 127.0f + 0.25f * fray);
			float rust = max(q.rust * (bright ? 0.6f : 1.0f), 0.95f * creep);

			rust *= 1.0f - rub * mtl_clamp01(grit.a * (2.5f * 255.0f / 127.0f) + (0.45f - 2.5f * 128.0f / 127.0f));   /* off the high places first */
			/* with an edge, as the plate's rust has one: where it ends the shine begins, in one line */
			rust = max(mtl_detail_step(0.3f, 0.6f, rust), 0.9f * h.cut);

			/* its steel: between the plate's colour there and the bare metal's, each its own tone, and darker in the pits */
			const float3 bare = q.color * pow(float3(dt.ratio), float3(-q.rust));
			const float tone = (0.8f + 0.4f * mtl_detail_rand(own, 8)) * (bright ? 1.15f : 1.0f) *
				(1.0f + rough * (shade + 0.8f * min(pit, 0.0f)));
			/* the painted light, from above and the left; the crown is lighter than the sides, and brighter where it is rubbed */
			const float3 up = normalize(float3(float2(h.sx, h.sy) - 0.5f * lumps, 1.0f));
			const float lit = max(dot(up, normalize(float3(-0.35f, -0.75f, 0.75f))), 0.0f);
			const float paint = (0.5f + lit) * (0.88f + 0.12f * h.crown + 0.35f * rub * (1.0f - rust));

			q.color = mix(q.color, mix(bare, float3(dt.metal), 0.5f) * pow(float3(dt.ratio), float3(rust)) * (max(tone, 0.0f) * paint), head);
			q.rust = mix(q.rust, rust, head);
			q.slope = mix(q.slope, lumps - float2(h.sx, h.sy), head);
			/* the plate's lines and scratches cross it, fainter */
			q.bumps *= 1.0f - 0.5f * head;
			/* no polished plate: its glint is broad and dim, and broken by the grit; one dullness for the whole head, so that no patch of shine has an edge of its own */
			q.worn *= 1.0f - head;
			q.dull = mix(q.dull, bright ? 0.4f : 0.55f, head);
		}
	}
}

/*
 * TASK429: a wall with a worked shape (rm_relief.c): bars, holes, frames and
 * grooves, whose lean is in red and green of the picture shapes and whose
 * height is in its alpha. All of it stays at its place in the wall's own
 * picture. dt.worn_* are its numbers (rm_detail.c, detail_told).
 */
static float
rm_gb_relief_deep(float a, constant rm_detail &dt)
{
	return dt.worn_mid - a * (dt.worn_mid + dt.worn_spread);   /* behind the face, in units; less than 0 stands out */
}

/*
 * How far along the wall's picture the place that the eye sees is from the
 * one where its line meets the face: it goes on into the wall until the
 * shape is there. So bars hide what is behind them, and more of it from the
 * side. tangent: how far u and v go for each unit of depth. Nothing of it far
 * away, where near is 0.
 */
static float2
rm_gb_relief_look(float2 uv, float2 tangent, constant rm_detail &dt, texture2d<float> shapes, float2 uvx, float2 uvy, float near)
{
	const float all = dt.worn_mid * near, each = all / float(MTL_RELIEF_STEPS);

	if (!(near > 0.0f))
	{
		return float2(0.0f);
	}

	for (int i = 0; i <= MTL_RELIEF_STEPS; i++)
	{
		const float line = each * float(i);
		const float wall = max(rm_gb_relief_deep(shapes.sample(rm_gb_dsmp, uv + tangent * line, gradient2d(uvx, uvy)).a, dt), 0.0f) * near;

		if (wall <= line)
		{
			/* between this look and the one before it: halved until it is there, or the side of a hole is a row of lines from a slant */
			float from = max(line - each, 0.0f), to = line;

			for (int k = 0; k < MTL_RELIEF_HALVES; k++)
			{
				const float mid = 0.5f * (from + to);
				const float there = max(rm_gb_relief_deep(shapes.sample(rm_gb_dsmp, uv + tangent * mid, gradient2d(uvx, uvy)).a, dt), 0.0f) * near;

				from = (there <= mid) ? from : mid;
				to = (there <= mid) ? mid : to;
			}

			return tangent * to;
		}
	}

	return tangent * all;
}

/*
 * What the place is made of by its shape: darker behind the face and in a
 * corner, rubbed on an edge, rusty and dirty in a pit. grit: -1 to 1, where
 * an edge has lost its rust and where it has not. bar: the same for a whole
 * bar or a part of one, which is lighter or darker than the next.
 */
static void
rm_gb_relief(thread rm_gb_place &q, constant rm_detail &dt, float4 shape, float2 round, float grit, float bar, float near, bool stone)
{
	const float2 lean = float2(mtl_detail_signed(shape.r), mtl_detail_signed(shape.g)) * MTL_RELIEF_STEEP;
	const float deep = rm_gb_relief_deep(shape.a, dt);
	const mtl_relief_shade_t s = mtl_relief_shade(stone ? MTL_RELIEF_OPEN * deep : deep, rm_gb_relief_deep(round.x, dt) - deep, rm_gb_relief_deep(round.y, dt) - deep, lean.y);

	q.slope = lean * near;

	if (stone)
	{
		/* a broken edge is the rock's own colour, fresh: lighter, and not everywhere */
		q.color *= s.light * (1.0f + 0.3f * s.edge * mtl_clamp01(0.4f + grit));
		q.dull = 1.0f;
		/* most faces lean, and one that turns from the lamp as far as it leans is black: so many of them made the rock a third darker than its picture */
		q.slope *= MTL_RELIEF_TURN / (1.0f + length(lean));
		return;
	}

	rm_gb_stain(q, dt, 0.5f * s.pit * near);

	/* steel shows on the edges, in flecks and runs: the rust has gone from them first */
	const float bare = s.edge * mtl_detail_step(-0.25f, 0.35f, grit + 0.35f * bar) * near;

	q.color *= pow(float3(dt.ratio), float3(-0.8f * bare * q.rust));
	q.rust *= 1.0f - 0.8f * bare;
	rm_gb_paint(q, dt, 1.3f, 0.45f * bare);
	q.worn = bare;
	q.dull = max(0.7f * s.pit, mtl_clamp01(deep - 0.5f)) * near;   /* and nothing shines in a hole */
	q.color *= mix(1.0f, s.light * (1.0f + 0.3f * bar), near);
}

/*
 * TASK432: a wall's detail up close, on its texel t and its light. The
 * colour's change goes on the texel. The bumps' direction goes to what
 * lights the wall: in Ray traced (pack) as its tilt in the two alphas, which
 * the trace reads (rm_rtdir_detail.metal); else the texel takes the light of
 * the bump over that of the flat wall, for the lightmap from the side to
 * which it gets brighter and for each moving light from where it is. All in
 * the draw's own space. The normal attachment stays the face's.
 */
static void
rm_gb_detail_px(rm_varying_gb in, constant rm_detail &dt, constant rm_plights &pl, constant rm_uniforms_mv &m,
		texture2d<float> det, texture2d<float> shapes, texture2d<float> plate, texture2d<float> plain, texture2d_array<float> lm, sampler lsmp, uint slice,
		thread float4 &t, thread float4 &light)
{
	const float3 p = in.pt.xyz, dx = dfdx(p), dy = dfdy(p), n = normalize(cross(dy, dx));
	const float3 r1 = cross(dy, n), r2 = cross(n, dx);
	const float area = dot(dx, r1);
	const float2 uv = in.uv * float2(dt.tile_s, dt.tile_t);
	const float texels = max(length(dfdx(uv)), length(dfdy(uv))) * float(MTL_DETAIL_SIZE);

	if (dt.pack)
	{
		light.a = 0.0f;   /* no tilt: the trace's light as ever */
	}

	const bool relief = dt.on == MTL_RELIEF_ON, later = relief || (dt.worn_spread > 0.0f);   /* TASK429 */

	if (((dt.on != 1) && !relief) || !(abs(area) > 0.0f))   /* 1 a wall with detail; MTL_GB_SCREEN a screen, rm_gb_screen_px */
	{
		return;
	}

	/*
	 * The panel: which repeat of the picture this is, on which wall. Its
	 * edges are its seams, so that what is its own ends there. All reads have
	 * the slopes of the coordinate without the panel's shift, or its edges
	 * would be read from the smallest mip.
	 */
	const float2 size = float2(dt.size_u, dt.size_v), cell = float2(in.uv.x, in.uv.y + 0.3f / size.y), which = (relief && (dt.worn_width > 0.0f)) ? float2(0.0f) : floor(cell);
	float2 at = (cell - which) * size;
	/* the face's direction in the world, which the trace has too, and in the model's own space, which a turning door keeps */
	const float3 wn = normalize(in.normal);
	const float3 wall = float3(mtl_detail_back(m.nrm[0].x, m.nrm[0].y, m.nrm[0].z, wn.x, wn.y, wn.z),
			mtl_detail_back(m.nrm[1].x, m.nrm[1].y, m.nrm[1].z, wn.x, wn.y, wn.z),
			mtl_detail_back(m.nrm[2].x, m.nrm[2].y, m.nrm[2].z, wn.x, wn.y, wn.z));
	const uint panel = mtl_detail_face(int(which.x), int(which.y), wall.x, wall.y, wall.z, dot(p + pl.eye.xyz, n));
	const float2 flip = float2((!relief && (mtl_detail_rand(panel, 0) < 0.5f)) ? -1.0f : 1.0f, 1.0f);
	const float2 move = float2(mtl_detail_rand(panel, 1), mtl_detail_rand(panel, 2));
	const float2 uvx = dfdx(in.uv), uvy = dfdy(in.uv);
	const float near = mtl_detail_fade(texels * 0.6f) * mtl_clamp01(dt.shape);
	float2 own = in.uv * flip + move;

	if (!relief && (dt.worn_mid > 0.0f))
	{
		own.y = in.uv.y;   /* TASK429: a plate that keeps each part of its picture at its height */
	}

	if (relief)
	{
		/* each bar is a little out of line, on each panel in its own way, and at the panel's edges all are in line */
		const float2 in_from = min(at, size - at) * (1.0f / 12.0f);
		const float line = (dt.worn_width > 0.0f) ? 1.0f : mtl_clamp01(min(in_from.x, in_from.y));
		const float bend = mtl_detail_signed(det.sample(rm_gb_dsmp, in.uv * float2(0.13f, 0.29f) + move.yx, level(4.0f)).a) * line * dt.worn_stain;
		const float3 see = normalize(p);
		const float2 tangent = float2(dot(rm_gb_along(in.uv.x, r1, r2, area), see), dot(rm_gb_along(in.uv.y, r1, r2, area), see)) *
			mtl_relief_slant(-dot(see, n));

		own = in.uv + float2(0.0f, 3.0f * bend * near / size.y);
		own += rm_gb_relief_look(own, tangent, dt, shapes, uvx, uvy, near);
		at += (own - in.uv) * size;
	}

	const float2 dx2 = dfdx(uv), dy2 = dfdy(uv), fine = uv * flip + move.yx * 7.0f + (relief ? (own - in.uv) * float2(dt.tile_s, dt.tile_t) : float2(0.0f));
	const float pixel = max(length(dfdx(in.uv * size)), length(dfdy(in.uv * size)));
	/* from nearly clean to heavily rusted; TASK429: a later wall's panels are alike in that, or a floor of them is a chessboard */
	const mtl_relief_own_t each = mtl_relief_own(panel, later);
	const float share = each.share;

	const float4 shape = shapes.sample(rm_gb_dsmp, own, gradient2d(uvx, uvy));
	const float4 stock = plain.sample(rm_gb_dsmp, own, gradient2d(uvx, uvy));
	const float frame = shapes.sample(rm_gb_dsmp, in.uv, gradient2d(uvx, uvy)).a;
	/* slow changes over the panel, and the fraying of its marks */
	const float slow = det.sample(rm_gb_dsmp, in.uv * float2(0.021f, 0.033f) + move, level(0.0f)).a;
	const float fray = mtl_detail_signed(det.sample(rm_gb_dsmp, in.uv * float2(0.5f, 0.35f) + move, level(3.0f)).a);

	const float apart = mtl_detail_fade(texels * 1.6f);
	/* TASK429: the places of a shape's rust are those of its picture, so each panel has more and less of it at places of its own, and that runs on from one to the next, or the seam would be an edge in the colour */
	const float field = MTL_DETAIL_FIELD_BACK(shape.b) + (relief ? 0.8f * (det.sample(rm_gb_dsmp, in.uv * float2(0.31f, 0.37f), level(1.0f)).a - 128.0f / 255.0f) : 0.0f), wide = mix(0.35f, (relief && (dt.worn_stain > 0.0f)) ? 0.2f : 0.08f, apart);
	rm_gb_place q;

	/* the surface: rust by the panel's share. Far away the picture's own rust stays, more or less of it */
	q.rust = mtl_detail_rust(field, share, wide);
	q.color = stock.rgb * pow(float3(dt.ratio), float3(mix(1.8f * (q.rust - mtl_detail_rust(field, 0.0f, wide)), (q.rust - stock.a) * (relief ? 0.75f : 1.0f), apart * mtl_clamp01(dt.shape))));
	q.slope = -(float2(mtl_detail_signed(shape.r), mtl_detail_signed(shape.g)) * flip) * near *
		(0.7f / MTL_DETAIL_FIELD_SLOPE * 1.5f / (2.0f * 0.08f)) * 4.0f * q.rust * (1.0f - q.rust);
	q.color *= 1.0f - 0.28f * near * q.rust * (1.0f - q.rust);
	q.bumps = 1.0f;
	q.worn = 0.0f;
	q.dull = 0.0f;

	/* TASK429: moss is no rust: it keeps its own colour and is dull all over */
	const float moss = later ? mtl_relief_moss(stock.r, stock.g, stock.b) : 0.0f;

	/* it grows in tufts, greener and darker than the dirt between them */
	q.color = mix(q.color, stock.rgb * mix(float3(0.84f, 0.85f, 0.78f), float3(0.62f, 0.84f, 0.44f), mtl_clamp01(0.3f + 0.9f * fray + 0.8f * slow)), moss);
	q.rust = mix(q.rust, 1.0f, moss);
	q.slope *= 1.0f - moss;

	const bool stone = relief && (dt.worn_width > float(MTL_RELIEF_STONE) - 0.5f);

	if (stone)
	{
		/* as rough and as dull as rust everywhere, in its own colour */
		q.color = stock.rgb;
		q.rust = 1.0f;
	}

	if (relief)
	{
		/* far away the wall is its own picture, with this panel's rust on it */
		const float3 stained = stone ? t.rgb : t.rgb * pow(float3(dt.ratio), float3(1.8f * (1.0f - moss) * (q.rust - mtl_detail_rust(MTL_DETAIL_FIELD_BACK(shape.b), 0.0f, wide))));

		const float seen = log2(max(pixel * MTL_DETAIL_DENSITY, 1.0f));
		const float2 round = float2(shapes.sample(rm_gb_dsmp, own, level(max(MTL_RELIEF_ROUND, seen + 1.5f))).a,
				shapes.sample(rm_gb_dsmp, own, level(max(MTL_RELIEF_EDGE, seen + 1.0f))).a);

		rm_gb_relief(q, dt, shape, round,
			mtl_detail_signed(det.sample(rm_gb_dsmp, fine * 0.5f, gradient2d(dx2 * 0.5f, dy2 * 0.5f)).a),
			mtl_clamp01(8.0f * dt.worn_stain) * mtl_detail_signed(det.sample(rm_gb_dsmp, own * float2(0.07f, 3.1f) + move, level(1.0f)).a), near, stone);
		q.color = mix(stained, q.color, near);
		/* a scratch ends where the metal does, at a hole and at a joint */
		rm_gb_panel_marks(q, dt, panel, at, fray, pixel, near * dt.worn_level * (1.0f - mtl_detail_step(0.3f, 0.7f, rm_gb_relief_deep(shape.a, dt))));
	}
	else
	{
		/* far away the picture's own seams and rivets come back */
		q.color = mix(q.color, t.rgb, frame * (1.0f - near));
		rm_gb_panel_marks(q, dt, panel, at, fray, pixel, near);
		rm_gb_seam(q, dt, at, near);
	}

	rm_gb_rivets(q, dt, det, panel, at, fray, pixel, near);

	/* the whole panel lighter or darker, warmer or colder; this and the share of rust do not fade */
	const float tone = each.tone * (1.0f - each.slow * (0.12f * 128.0f / 127.0f) + slow * each.slow * (0.12f * 255.0f / 127.0f)), warm = each.warm;

	/* stone is many faces that lie together: none is told from the next */
	q.color *= stone ? float3(1.0f) : tone * float3(1.0f + warm, 1.0f, 1.0f - warm);

	const float4 d = mix(plate.sample(rm_gb_dsmp, fine, gradient2d(dx2, dy2)), det.sample(rm_gb_dsmp, fine, gradient2d(dx2, dy2)), q.rust);
	/* read far larger, by a factor that never lines up with the tiles */
	const float patch = mtl_detail_patch(det.sample(rm_gb_dsmp, uv * 0.2137f + 0.37f).a);
	const float fade = mtl_detail_fade(texels) * patch * q.bumps;
	const float kb = dt.bump * fade;
	const float s = mtl_detail_signed(d.g) * flip.x * kb + q.slope.x * dt.shape;
	const float v = mtl_detail_signed(d.b) * kb + q.slope.y * dt.shape;
	const float3 bent = normalize(n - s * rm_gb_unit(rm_gb_along(in.uv.x, r1, r2, area)) -
			v * rm_gb_unit(rm_gb_along(in.uv.y, r1, r2, area)));

	/*
	 * TASK430: bare metal is polished, less where it is stained, and rust is
	 * not. As the texels get smaller than the pixels the two first become one
	 * dull shine, and that fades to none: bright metal beside dark rust would
	 * be a pattern of spots.
	 */
	/*
	 * TASK429: the later walls have only the faint shine of rust where the
	 * light is traced, and no mirror. Scattered over the pixels the steps were
	 * a pattern of dots on dark red walls, and not scattered each is an edge:
	 * the room mirrored in metal beside rust in the dark made pale patches,
	 * and r_rt_adapt made them glare. In Enhanced metal shines by its polish.
	 */
	const float shines = mtl_detail_fade(texels * 0.6f), dull = later ? mtl_clamp01(8.0f * shines) : mtl_detail_dull(shines);
	const float polish = mix(later ? 0.0f : 0.4f, mtl_clamp01((1.0f - q.rust) * (1.0f - q.dull) * (0.9f + mtl_detail_signed(d.r) + 0.3f * q.worn)), apart) * shines;

	t.rgb = q.color * mtl_detail_color(d.r, dt.color * fade);

	if (dt.pack)
	{
		const float3 wb = (m.nrm * float4(bent, 0.0f)).xyz;

		/* four steps; where it fades, scattered over the pixels, so that no step shows as a line */
		const float scatter = fract(52.9829189f * fract(dot(floor(in.position.xy), float2(0.06711056f, 0.00583715f))));
		const int level = later ? 0 : int(polish * 3.0f + mix(scatter, 0.5f, apart));

		/* far away no tilt and no shine: the light's alpha stays 0 */
		if (mtl_detail_plain(level, dull, scatter))
		{
			return;
		}

		t.a = mtl_detail_pack(mtl_detail_tilt(wn, wb, 0), level & 1);
		light.a = mtl_detail_pack(mtl_detail_tilt(wn, wb, 1), level >> 1);
		return;
	}

	float3 from = n;
	const float base = rm_gb_lum(light.rgb);

	/* the lightmap a luxel to each side, never another face's */
	if (mtl_lm_rect_valid(in.lmrect.x, in.lmrect.y, in.lmrect.z, in.lmrect.w))
	{
		const float2 size = float2(float(lm.get_width()), float(lm.get_height())), x = in.lmuv * size;
		const float2 lo = max(x - 1.0f, in.lmrect.xy + 0.5f), hi = min(x + 1.0f, in.lmrect.zw - 0.5f);
		const float2 c = clamp(x, in.lmrect.xy + 0.5f, in.lmrect.zw - 0.5f), w = max(hi - lo, 0.5f);
		const float du = rm_gb_lum(lm.sample(lsmp, float2(hi.x, c.y) / size, slice, level(0.0f)).rgb) -
			rm_gb_lum(lm.sample(lsmp, float2(lo.x, c.y) / size, slice, level(0.0f)).rgb);
		const float dv = rm_gb_lum(lm.sample(lsmp, float2(c.x, hi.y) / size, slice, level(0.0f)).rgb) -
			rm_gb_lum(lm.sample(lsmp, float2(c.x, lo.y) / size, slice, level(0.0f)).rgb);
		const float3 g = (du / w.x * rm_gb_along(x.x, r1, r2, area) + dv / w.y * rm_gb_along(x.y, r1, r2, area)) /
			max(base, 0.02f);

		from = normalize(n + rm_gb_unit(g) * mtl_detail_slant(length(g)));
	}

	/* the highlights: what each light adds to its dull light, in the wall's own colour, as metal has them */
	const float3 eye = normalize(-p);
	const float gain = dt.shine * mtl_detail_gain(polish, dull);
	float moving = 0.0f, bright = 0.0f;

	for (int i = 0; i < int(pl.count); i++)
	{
		const float3 to = pl.light[i].xyz - p;
		const float add = max(rm_gb_lum(pl.color[i].rgb), 0.0f) * mtl_pixel_light(to.x, to.y, to.z, n.x, n.y, n.z, pl.light[i].w);
		/* from 32 units above the light, as mtl_pixel_light */
		const float3 dir = normalize(to + n * 32.0f);

		moving += add;
		bright += add * (mtl_detail_ratio(dot(n, dir), dot(bent, dir)) + gain * mtl_detail_gloss(dot(bent, normalize(normalize(to) + eye)), polish));
	}

	const float still = dt.lit ? max(base - moving, 0.0f) : base;
	const float all = still + moving;

	if (all > 0.0f)
	{
		t.rgb *= (still * (mtl_detail_ratio(dot(n, from), dot(bent, from)) + gain * mtl_detail_gloss(dot(bent, normalize(from + eye)), polish)) +
				bright) / all;
	}
}

/*
 * TASK449: a pixel of a screen (dt.on MTL_GB_SCREEN). Inside one of the
 * rectangles of its glass, which rm_screen_glass wrote as pairs of corners
 * in parts of the picture, it has the material of the glass and the colour
 * that the screen has by itself (mtl_gb_screen): the resolve and the traced
 * passes multiply no light of the room into a material they do not know.
 * Outside them it is the wall it was, its frame.
 */
static void
rm_gb_screen_px(float2 uv, constant rm_detail &dt, thread float4 &albedo, thread uint &material)
{
	for (int i = 0; i + 1 < min(dt.nrivets, 32); i += 2)
	{
		const float2 a = float2(dt.rivets[i]), b = float2(dt.rivets[i + 1]);

		if (mtl_gb_screen_in(uv.x, uv.y, a.x, a.y, b.x, b.y))
		{
			albedo = rm_gb_f4(mtl_gb_screen(rm_gb_rgba(albedo)));
			material = MTL_GB_MAT_GLASS;
			return;
		}
	}
}

/*
 * TASK452: the pixel of a screen's display from its larger picture
 * (r_screens_sharp), after rm_gb_screen_px made the glass of the game's
 * texel: the larger picture is in the glass's colours already
 * (rm_display_picture), so a part of it is that part of its light. dt.color
 * is the pixels that picture has for a texel of the game's own, 0 without
 * one; dt.tile the game's picture in texels, dt.size the first texel that
 * the larger one shows (rm_display_told); dt.bump the view's pixels in one
 * of the frame's, under a scaler that fills the frame from fewer. The
 * picture's alpha is the width of what it draws there, which says up to
 * where the pixel is the picture's (mtl_display_sharp).
 */
static void
rm_gb_display_px(float2 uv, constant rm_detail &dt, texture2d<float> pic, thread float4 &albedo)
{
	const float2 size = float2(dt.tile_s, dt.tile_t);
	const float2 vx = dfdx(uv) * size, vy = dfdy(uv) * size;   /* in texels of the game's picture */
	const float seen = sqrt(length(vx) * length(vy));          /* of them, a pixel of the view covers: the mean of across and down, since the sampler takes a slanted view's long side */
	const float texels = mtl_display_frame(seen, dt.bump);     /* and a pixel of the frame */
	const float2 px = float2(float(pic.get_width()), float(pic.get_height()));
	const float2 part = dt.color / px;   /* a texel, of the larger picture */
	float2 at = ((uv - floor(uv)) * size - float2(dt.size_u, dt.size_v)) * part;

	if (!(dt.color > 0.0f) || !(texels < MTL_DISPLAY_FAR) || (at.x < 0.0f) || (at.y < 0.0f) || (at.x >= 1.0f) || (at.y >= 1.0f))
	{
		return;
	}

	/* the picture does not repeat: a pixel at its edge reads nothing of the other edge */
	at = clamp(at, 0.5f * texels * part, 1.0f - 0.5f * texels * part);

	/* read as finely as the frame is, not the view: the scaler makes the frame's pixels of the view's over some frames */
	const float fine = texels / max(seen, 1e-12f);
	const float4 p = pic.sample(rm_gb_dsmp, at, gradient2d(vx * (fine * part), vy * (fine * part)));

	albedo.rgb = mix(albedo.rgb, p.rgb * mtl_display_raster((uv.y - floor(uv.y)) * size.y, length(float2(vx.y, vy.y))),
		mtl_display_sharp(texels, p.a) * mtl_display_glass(p.a));
}

/*
 * TASK451: a wall without detail of its own, in Ray traced: how polished
 * its place is, from its class's numbers and its own picture. A texel that
 * is lighter than the blurred level of the picture is an edge or a worn
 * place and shines more, a darker one is dirt, and a stain is dull. The wall is
 * level, so the light's alpha says only that it is one of these, and the
 * albedo's has the polish (common/mtl_material_math.h). A place without
 * polish packs nothing, and the trace sees the wall that it ever saw.
 */
static void
rm_gb_material_px(rm_varying_gb in, constant rm_detail &dt, texture2d<float> tex, thread float4 &t, thread float4 &light)
{
	if (!dt.pack || dt.on || !(dt.worn_mid + dt.worn_spread > 0.0f))
	{
		return;
	}

	/* the picture round the texel, and the texel a little blurred where it is large on the screen: a worn place has a slope and no edge */
	const float3 around = tex.sample(rm_gb_dsmp, in.uv, level(dt.worn_level)).rgb;
	const float2 across = in.uv * float2(float(tex.get_width()), float(tex.get_height()));
	const float3 soft = mix(t.rgb, tex.sample(rm_gb_dsmp, in.uv, level(min(dt.worn_level, MTL_MATERIAL_SOFT))).rgb,
				mtl_material_blurs(max(length(dfdx(across)), length(dfdy(across)))));
	const float wear = mtl_material_ease(mtl_material_wear(rm_gb_lum(soft), rm_gb_lum(around)));
	/* metal's highlight has the metal's colour: a light texel does not shine towards white */
	const float even = mtl_material_even(max(t.r, max(t.g, t.b)), max(around.r, max(around.g, around.b)), dt.worn_tint);
	const float polish = mtl_material_pack(mtl_material_polish(dt.worn_mid, dt.worn_spread, dt.worn_stain, wear,
				mtl_material_stained(soft.r, soft.g, soft.b)) * even * mtl_material_far(length(in.pt.xyz)));

	if (polish > 0.0f)
	{
		t.a = polish;
		light.a = mtl_material_code(int(dt.worn_width));
	}
}

fragment rm_gb_out
rm_fragment_gbuf(rm_varying_gb in [[stage_in]],
		constant rm_uniforms_lm &l [[buffer(1), function_constant(rm_gb_lm)]],
		constant rm_uniforms_mv &m [[buffer(3)]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]],
		texture2d_array<float> lm [[texture(1), function_constant(rm_gb_lm)]],
		sampler lsmp [[sampler(1), function_constant(rm_gb_lm)]],
		constant rm_plights &pl [[buffer(5), function_constant(rm_gb_detail)]],
		constant rm_detail &dt [[buffer(6), function_constant(rm_gb_detail)]],
		texture2d<float> det [[texture(2), function_constant(rm_gb_detail)]],
		texture2d<float> shapes [[texture(3), function_constant(rm_gb_detail)]],
		texture2d<float> plate [[texture(4), function_constant(rm_gb_detail)]],
		texture2d<float> plain [[texture(5), function_constant(rm_gb_detail)]],
		constant rm_skin_u &sk [[buffer(7), function_constant(rm_gb_skin)]],
		texture2d<float> skin_lo [[texture(6), function_constant(rm_gb_skin)]],
		texture2d<float> skin_hi [[texture(7), function_constant(rm_gb_skin)]])
{
	rm_gb_out out;
	float4 t = tex.sample(smp, in.uv);
	float4 light = float4(1.0f);
	float len = length(in.normal);
	float3 nn = (len > 0.0f) ? in.normal / len : float3(0.0f);

	if (rm_gb_lm)
	{
		light = (l.flat > 0.0f) ? float4(l.flat, l.flat, l.flat, 1.0f) :
			rm_gb_lm_sample(lm, lsmp, in.lmuv, l.slice, in.lmrect, l.filter);
	}
	else if (rm_gb_kind == 2)
	{
		light = saturate(in.color);
	}

	if (rm_gb_detail)
	{
		rm_gb_detail_px(in, dt, pl, m, det, shapes, plate, plain, lm, lsmp, l.slice, t, light);
		rm_gb_material_px(in, dt, tex, t, light);
	}

	if (rm_gb_skin)
	{
		t.rgb = rm_skin_texel(in, sk, tex, skin_lo, skin_hi, smp);   /* Ray traced draws the weapon in the hand here */
	}

	out.albedo = t;
	out.light = light;
	out.normal = rm_gb_f4(mtl_gb_normal(nn.x, nn.y, nn.z));
	out.material = m.material;
	out.motion = rm_gb_motion(in, m);

	if (rm_gb_surf)
	{
		out.surface = in.surf;
	}

	/* TASK449: the glass of a screen */
	if (rm_gb_detail && (dt.on == MTL_GB_SCREEN))
	{
		rm_gb_screen_px(in.uv, dt, out.albedo, out.material);
		rm_gb_display_px(in.uv, dt, shapes, out.albedo);   /* TASK452 */

		/* TASK450: the glass has no light of the room; what stands here is what it mirrors, and the trace alone writes that */
		if (out.material == MTL_GB_MAT_GLASS)
		{
			out.light = float4(0.0f, 0.0f, 0.0f, 1.0f);
		}
	}

	return out;
}

struct rm_mv_out
{
	float4 color [[color(0)]];
	float2 motion [[color(1)]];
};

/* the forward pass with a motion vector: the stock fragment functions' colour (rm_shaders.metal) and the motion */
fragment rm_mv_out
rm_fragment_mv(rm_varying_gb in [[stage_in]],
		constant rm_uniforms_lm &l [[buffer(1), function_constant(rm_gb_lm)]],
		constant rm_uniforms_mv &m [[buffer(3)]],
		constant rm_plights &pl [[buffer(5), function_constant(rm_gb_lit)]],
		texture2d<float> tex [[texture(0), function_constant(rm_gb_tex)]],
		sampler smp [[sampler(0), function_constant(rm_gb_tex)]],
		texture2d_array<float> lm [[texture(1), function_constant(rm_gb_lm)]],
		sampler lsmp [[sampler(1), function_constant(rm_gb_lm)]],
		constant rm_skin_u &sk [[buffer(7), function_constant(rm_gb_skin)]],
		texture2d<float> skin_lo [[texture(6), function_constant(rm_gb_skin)]],
		texture2d<float> skin_hi [[texture(7), function_constant(rm_gb_skin)]])
{
	rm_mv_out out;
	float4 c = saturate(in.color);

	if (rm_gb_kind == 0)
	{
		c = tex.sample(smp, in.uv);
	}
	else if (rm_gb_lm)
	{
		float4 light = rm_gb_lm_sample(lm, lsmp, in.lmuv, l.slice, in.lmrect, l.filter);

		if (rm_gb_lit)
		{
			light = rm_pixel_lights(light, in.pt.xyz, pl);
		}

		c = rm_gb_f4(mtl_world_lm(rm_gb_rgba(tex.sample(smp, in.uv)), rm_gb_rgba(light), l.env, l.scale));

		if (rm_gb_lit)
		{
			c = saturate(c);
		}
	}
	else if (rm_gb_kind == 2)
	{
		float4 t = tex.sample(smp, in.uv);

		if (rm_gb_skin)
		{
			t.rgb = rm_skin_texel(in, sk, tex, skin_lo, skin_hi, smp);   /* TASK437: the weapon in the hand, when no model is traced */
		}

		c = rm_gb_f4(mtl_world_color(rm_gb_rgba(saturate(in.color)), rm_gb_rgba(t)));
	}

	if (rm_gb_atest && !(c.a > 0.666f))
	{
		discard_fragment();
	}

	out.color = c;
	out.motion = rm_gb_motion(in, m);
	return out;
}

/* ---- the lighting resolve and the copy ---------------------------------------------- */

struct rm_fs_varying
{
	float4 position [[position]];
	float2 uv;
};

/* one triangle over the whole target */
vertex rm_fs_varying
rm_vertex_fullscreen(uint vid [[vertex_id]])
{
	rm_fs_varying out;
	float2 p = float2(float((vid << 1) & 2), float(vid & 2));

	out.position = float4(p * 2.0f - 1.0f, 0.0f, 1.0f);
	out.uv = float2(p.x, 1.0f - p.y);
	return out;
}

/*
 * The resolve with every ray-traced effect at 0: each pixel the raster
 * wrote is the stock product of its albedo and light (design section 3,
 * step 5); a pixel no draw wrote (material 0) keeps the target's colour.
 */
fragment float4
rm_fragment_resolve(rm_fs_varying in [[stage_in]],
		constant rm_uniforms_resolve &r [[buffer(0)]],
		texture2d<float> albedo [[texture(0)]],
		texture2d<float> light [[texture(1)]],
		texture2d<uint> mat [[texture(2)]])
{
	uint2 px = uint2(in.position.xy);
	uint m = mat.read(px).r;

	if (m == MTL_GB_MAT_NONE)
	{
		discard_fragment();
	}

	/* TASK450: a screen's glass is its own colour and what it mirrors */
	if (m == MTL_GB_MAT_GLASS)
	{
		return rm_gb_f4(mtl_gb_glass(rm_gb_rgba(albedo.read(px)), rm_gb_rgba(light.read(px))));
	}

	return rm_gb_f4(mtl_gb_held(mtl_gb_resolve(rm_gb_rgba(albedo.read(px)), rm_gb_rgba(light.read(px)), m, r.env, r.scale, r.lim), m, r.lim, r.top));
}

/* the copy of a render-size view: dst and src as (x0, y0, x1, y1), dst in clip coordinates, src in texture coordinates */
struct rm_uniforms_blit
{
	float4 dst;
	float4 src;
};

vertex rm_fs_varying
rm_vertex_blit(uint vid [[vertex_id]], constant rm_uniforms_blit &b [[buffer(0)]])
{
	rm_fs_varying out;
	float2 c = float2(float(vid & 1), float(vid >> 1));

	out.position = float4(mix(b.dst.x, b.dst.z, c.x), mix(b.dst.y, b.dst.w, c.y), 0.0f, 1.0f);
	out.uv = float2(mix(b.src.x, b.src.z, c.x), mix(b.src.y, b.src.w, c.y));
	return out;
}

fragment float4
rm_fragment_blit(rm_fs_varying in [[stage_in]], texture2d<float> src [[texture(0)]])
{
	constexpr sampler s(filter::linear, address::clamp_to_edge);

	return src.sample(s, in.uv);
}

/*
 * r_rt_gbuffer_show (a development view, TASK54): an attachment drawn over
 * the view instead of the image. Motion (what 4): red 0.5 + x / scale,
 * green 0.5 + y / scale (pixels, clamped), blue 1 where a draw wrote depth;
 * depth (6): its value in all three channels; the linear depth (8, TASK110
 * slice 3a): mtl_iq_depth_code's bytes in red, green and blue, through the
 * projection's depth row a and b.
 */
struct rm_uniforms_show
{
	int what;
	float scale;
	float a;
	float b;
};

fragment float4
rm_fragment_show_motion(rm_fs_varying in [[stage_in]],
		constant rm_uniforms_show &s [[buffer(0)]],
		texture2d<float> motion [[texture(0)]],
		depth2d<float> depth [[texture(1)]])
{
	uint2 px = uint2(in.position.xy);
	float d = depth.read(px);
	float2 m = motion.read(px).xy;

	if (s.what == 6)
	{
		return float4(d, d, d, 1.0f);
	}

	if (s.what == 8)
	{
		const uint c = mtl_iq_depth_code(d, s.a, s.b);

		return float4(float(mtl_iq_depth_byte(c, 0)) / 255.0f, float(mtl_iq_depth_byte(c, 1)) / 255.0f,
				float(mtl_iq_depth_byte(c, 2)) / 255.0f, 1.0f);
	}

	return float4(saturate(0.5f + m.x / s.scale), saturate(0.5f + m.y / s.scale), mtl_rtp_below1(d) ? 1.0f : 0.0f, 1.0f);
}

/*
 * The region view (7, TASK110 slice 3a): each pixel's region from its
 * material id and the forward pass's mark in the stencil's high bits
 * (mtl_iq_region), drawn as its level (the id times 40) in every channel.
 */
fragment float4
rm_fragment_show_region(rm_fs_varying in [[stage_in]],
		texture2d<uint> mat [[texture(0)]],
		texture2d<uint> stencil [[texture(1)]])
{
	uint2 px = uint2(in.position.xy);
	const float l = float(mtl_iq_level(mtl_iq_region(mat.read(px).r, stencil.read(px).r))) / 255.0f;

	return float4(l, l, l, 1.0f);
}

/* the G-buffer's own: albedo (1), normal (2), material id (3, times 40), light (5) */
fragment float4
rm_fragment_show_gbuf(rm_fs_varying in [[stage_in]],
		constant rm_uniforms_show &s [[buffer(0)]],
		texture2d<float> albedo [[texture(0)]],
		texture2d<float> normal [[texture(1)]],
		texture2d<uint> mat [[texture(2)]],
		texture2d<float> light [[texture(3)]])
{
	uint2 px = uint2(in.position.xy);

	switch (s.what)
	{
		case 1:
			return float4(albedo.read(px).rgb, 1.0f);
		case 2:
			return float4(normal.read(px).rgb, 1.0f);
		case 3:
			return float4(float3(float(mat.read(px).r) * 40.0f / 255.0f), 1.0f);
		default:
			return float4(light.read(px).rgb, 1.0f);
	}
}

/*
 * TASK113 slice 2: the inputs of MTLFXTemporalDenoisedScaler that the
 * G-buffer holds in other forms, one thread to a pixel at the render size:
 * the normal as a unit vector (rgb10a2's 0 to 1 back to -1 to 1; a pixel
 * with no normal, alpha 0, faces +z), the diffuse albedo (the albedo
 * attachment's texel), the roughness (1: the world, the alias models and
 * the water are diffuse surfaces) and the specular albedo (0: no specular
 * term). The decode is mtl_gb_unnormal's (common/mtl_gbuf_math.h).
 */
kernel void
rm_fx_dn_inputs(texture2d<float, access::read> nrm [[texture(0)]],
		texture2d<float, access::read> alb [[texture(1)]],
		texture2d<float, access::write> o_nrm [[texture(2)]],
		texture2d<float, access::write> o_alb [[texture(3)]],
		texture2d<float, access::write> o_rough [[texture(4)]],
		texture2d<float, access::write> o_spec [[texture(5)]],
		uint2 gid [[thread_position_in_grid]])
{
	if ((gid.x >= o_nrm.get_width()) || (gid.y >= o_nrm.get_height()))
	{
		return;
	}

	const float4 n = nrm.read(gid);
	const mtl_rgba_t u = mtl_gb_unnormal(n.r, n.g, n.b, n.a);

	o_nrm.write(float4(u.r, u.g, u.b, 0.0f), gid);
	o_alb.write(float4(alb.read(gid).rgb, 1.0f), gid);
	o_rough.write(float4(1.0f, 0.0f, 0.0f, 0.0f), gid);
	o_spec.write(float4(0.0f), gid);
}

/*
 * TASK450 (r_rt_glass): the same inputs for a view whose monitors' glass
 * mirrors. A pixel of the glass tells the scaler its whole colour as its
 * albedo, what the display shows and what the glass mirrors, which is the
 * frame's own pixel (color): the light that the scaler takes out of it is
 * then 1 whatever stands in the glass. With the display's albedo alone the
 * mirror's part came out as a light many times the display's in the
 * channels that a sign lacks, and the scaler spread it over the signs
 * beside it as a violet tint. Every other pixel is rm_fx_dn_inputs's.
 */
kernel void
rm_fx_dn_inputs_glass(texture2d<float, access::read> nrm [[texture(0)]],
		texture2d<float, access::read> alb [[texture(1)]],
		texture2d<float, access::write> o_nrm [[texture(2)]],
		texture2d<float, access::write> o_alb [[texture(3)]],
		texture2d<float, access::write> o_rough [[texture(4)]],
		texture2d<float, access::write> o_spec [[texture(5)]],
		texture2d<uint, access::read> mat [[texture(6)]],
		texture2d<float, access::read> color [[texture(7)]],
		uint2 gid [[thread_position_in_grid]])
{
	if ((gid.x >= o_nrm.get_width()) || (gid.y >= o_nrm.get_height()))
	{
		return;
	}

	const float4 n = nrm.read(gid);
	const mtl_rgba_t u = mtl_gb_unnormal(n.r, n.g, n.b, n.a);
	const bool glass = (gid.x < mat.get_width()) && (gid.y < mat.get_height()) && (gid.x < color.get_width()) &&
		(gid.y < color.get_height()) && (mat.read(gid).r == MTL_GB_MAT_GLASS);

	o_nrm.write(float4(u.r, u.g, u.b, 0.0f), gid);
	o_alb.write(float4(glass ? saturate(color.read(gid).rgb) : alb.read(gid).rgb, 1.0f), gid);
	o_rough.write(float4(1.0f, 0.0f, 0.0f, 0.0f), gid);
	o_spec.write(float4(0.0f), gid);
}
