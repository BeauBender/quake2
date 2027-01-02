/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * The shaders of ref_metal's shot marks (TASK427): a draw of the
 * G-buffer raster, after the world and the models (rmb_gbuf_marks). The
 * marks' triangles lie on the map's faces (rm_marks.c cut them there);
 * the fragment writes the albedo attachment alone, the mark's colour
 * shaded by the slope of its relief and read aside by the view (a height
 * in the picture's lower half), blended over the wall's texel by the
 * mark's alpha, and leaves the normal, the material,
 * the motion, the light and the depth as the wall's draw wrote them. So
 * the resolve, and every ray-traced effect before it, lights the mark as
 * the wall under it. The arithmetic is common/mtl_marks_math.h's.
 *
 * TASK436: on a wall that shows its material (r_detail, TASK432) a dent
 * is the plate bent, with its rust and its streaks on it: the light and
 * dark of the bowl's slope stand out, the wall's own fine relief is calmed
 * in the bowl, and bare plate (the vertex's metal) shows only where the
 * bullet scraped (rm_mark_at, mtl_mark_plated). In Ray traced, where the
 * trace lights such a wall by a tilt in the alphas of the albedo and of
 * the light, a second draw (rm_fragment_mark_level) adds the bowl's tilt
 * there, so that the lamp's light bends over the dent.
 *
 * TASK449: on a screen's glass (the pixel's material, read beside its
 * albedo) a mark is cracks and a dead spot in the display: rm_mark_glass.
 *
 * =======================================================================
 */

#include <metal_stdlib>

using namespace metal;

#include "common/mtl_shader_math.h"
#include "common/mtl_marks_math.h"
#include "common/mtl_detail_math.h"   /* TASK436: the tilt and the polish in the two alphas, which the trace reads */
#include "common/mtl_gbuf_math.h"     /* TASK449: the material of a screen's glass, and its colour unlit */

/* rm_mark_vert_t (header/rm_marks.h) */
struct rm_mark_vert
{
	packed_float3 pos;
	packed_float2 uv;
	float fade;
	packed_float2 light;
	packed_float3 view;
	float glow;
	float lighter;
	float dent;
	packed_float3 metal;
	packed_float2 turn;
	float graze;
};

static_assert(sizeof(rm_mark_vert) == 80, "rm_mark_vert_t's 80 bytes");

/* header/rm_marks.h: the tiles' size in the picture, whose lower half is the relief */
#define RM_MARK_UV_S (0.5f * 127.0f / 512.0f)
#define RM_MARK_UV_T (0.5f * 127.0f / 1024.0f)
#define RM_MARK_COLS 4.0f   /* the tiles across the picture; 8 down, with the relief */

struct rm_mark_varying
{
	float4 position [[position]];
	float2 uv;
	float fade;
	float2 light [[flat]];
	float3 view;
	float glow [[flat]];
	float lighter [[flat]];
	float dent [[flat]];
	float3 metal [[flat]];
	float2 turn [[flat]];
	float graze [[flat]];
};

vertex rm_mark_varying
rm_vertex_mark(uint vid [[vertex_id]],
		const device rm_mark_vert *v [[buffer(0)]],
		constant float4x4 &mvp [[buffer(1)]])
{
	rm_mark_varying out;
	float4 p = mvp * float4(float3(v[vid].pos), 1.0f);

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = v[vid].uv;
	out.fade = v[vid].fade;
	out.light = float2(v[vid].light);
	out.view = float3(v[vid].view);
	out.glow = v[vid].glow;
	out.lighter = v[vid].lighter;
	out.dent = v[vid].dent;
	out.metal = float3(v[vid].metal);
	out.turn = float2(v[vid].turn);
	out.graze = v[vid].graze;
	return out;
}

struct rm_mark_out
{
	float4 albedo [[color(0)]];
	float4 light [[color(4)]];   /* TASK450: its alpha alone is written: what a shot glass has left of its mirror */
};

/* what a fragment reads of the picture: its colour t and its relief r, at the place uv */
struct rm_mark_texel
{
	float4 t, r;
	float2 uv;
};

static rm_mark_texel
rm_mark_read(rm_mark_varying in, texture2d<float> tex, sampler smp)
{
	rm_mark_texel p;
	const float2 below = float2(0.0f, 0.5f);
	/* the picture's texels along a map unit: both change evenly over a mark's triangle, in the same axes */
	const float2 texels = in.uv * float2(tex.get_width(), tex.get_height());
	const float unit = length(dfdx(in.view.xy)) + length(dfdy(in.view.xy));
	const float density = (length(dfdx(texels)) + length(dfdy(texels))) / max(unit, 1.0e-6f);
	const min_lod_clamp soft(log2(mtl_mark_soft(density *
					((in.dent > 0.0f) ? MTL_MARK_DENSITY / MTL_MARK_DENT_DENSITY : 1.0f))));   /* the mip level to start from */
	/* the depth where the view meets the wall, and the picture read aside by it: a crater's floor moves with the eye */
	const float deep = tex.sample(smp, in.uv + below, soft).b;
	const float2 uv = in.uv + float2(mtl_mark_parallax(in.view.x, in.view.y, in.view.z, deep, 0) * RM_MARK_UV_S,
			-mtl_mark_parallax(in.view.x, in.view.y, in.view.z, deep, 1) * RM_MARK_UV_T);

	p.t = tex.sample(smp, uv, soft);
	p.r = tex.sample(smp, uv + below, soft);
	p.uv = uv;
	return p;
}

/* TASK436: a place of a dent on a wall with detail: how much of it is scraped bare (core), the dark edge of a
   graze's scratch (edge), the bowl (calm), how much the plate bends there (gain), and the tile's inside */
struct rm_mark_place
{
	float core, edge, calm, gain, inside;
};

static rm_mark_place
rm_mark_at(rm_mark_varying in, rm_mark_texel p)
{
	rm_mark_place o;
	const float2 f = fract(p.uv * float2(RM_MARK_COLS, 8.0f));
	const float2 q = float2(2.0f * f.x - 1.0f, 1.0f - 2.0f * f.y);
	/* a pixel in the tile's measure, and a number of the mark's own, by the way it is turned */
	const float px = max(length(dfdx(q)) + length(dfdy(q)), 1.0e-5f);
	const float seed = 16.0f * fract(in.turn.x * 13.7f + in.turn.y * 7.3f + in.light.x * 3.1f);
	/* one texel of the wall's detail in the tile's measure (r_detail_scale 1), and a grain of that size, which fades
	   where the texels are smaller than the pixels: the scraped metal's edge breaks up over two or three of them */
	const float unit = length(dfdx(in.view.xy)) + length(dfdy(in.view.xy));
	const float texel = ((unit > 1.0e-6f) ? px / unit : 0.2f) / MTL_DETAIL_DENSITY;
	const float fine = 0.5f + (mtl_mark_grain(q.x / texel + seed, q.y / texel - seed) - 0.5f) * clamp(texel / px, 0.0f, 1.0f);

	o.inside = mtl_mark_inside(f.x, f.y);
	o.edge = 0.0f;
	o.calm = 0.0f;

	if (in.graze > 1.0f)
	{
		const float d = mtl_mark_scratch(q.x, q.y, mtl_mark_grain(q.x * 11.0f + seed, seed));

		o.core = mtl_mark_broken(-d, max(0.4f * texel, px), fine);
		o.edge = max(clamp(0.5f - (d - MTL_MARK_EDGE_WIDE) / px, 0.0f, 1.0f) - o.core, 0.0f);
		o.gain = MTL_MARK_BEND_GRAZE;
	}
	else
	{
		const float s = mtl_mark_scraped(p.r.b, mtl_mark_ragged(q.x, q.y, seed));
		/* a short scratch or two from where the bullet touched */
		const float a1 = 6.2832f * mtl_mark_hash(seed, 1.0f), a2 = a1 + 2.0f + 2.3f * mtl_mark_hash(seed, 2.0f);
		const float d1 = mtl_mark_stroke(q.x, q.y, cos(a1), sin(a1), 0.08f, 0.3f + 0.2f * mtl_mark_hash(seed, 3.0f));
		const float d2 = mtl_mark_stroke(q.x, q.y, cos(a2), sin(a2), 0.08f, 0.22f + 0.15f * mtl_mark_hash(seed, 4.0f));
		const float hair = clamp(0.5f - (min(d1, d2) - MTL_MARK_HAIR) / px, 0.0f, 1.0f);

		/* (s by its own change along a pixel is how many pixels the place is inside the edge) */
		o.core = max(mtl_mark_broken(s / max(fwidth(s), 1.0e-5f) * px, max(texel, px), fine), 0.85f * hair);
		o.calm = clamp(p.r.b * 20.0f, 0.0f, 1.0f);
		o.gain = 1.0f;
	}

	return o;
}

/* TASK449: a mark on a screen's glass: cracks, and the display dead behind them (mtl_mark_glass); soot is a blast's burn there.
   TASK450: broken is how much of its mirror the place has lost (mtl_gb_glass_broken) */
static mtl_rgba_t
rm_mark_glass(rm_mark_varying in, float4 wall, float soot, thread float &broken)
{
	const float2 f = fract(in.uv * float2(RM_MARK_COLS, 8.0f));
	const float2 q = float2(2.0f * f.x - 1.0f, 1.0f - 2.0f * f.y);
	const float px = max(length(dfdx(q)) + length(dfdy(q)), 1.0e-5f);
	const float seed = 16.0f * fract(in.turn.x * 13.7f + in.turn.y * 7.3f + in.light.x * 3.1f);
	const bool blast = !(in.dent > 0.0f);
	/* no crack is straight */
	const float2 j = q + 0.02f * (float2(mtl_mark_grain(q.x * 9.0f + seed, q.y * 9.0f), mtl_mark_grain(q.x * 9.0f, q.y * 9.0f + seed)) - 0.5f);
	/* a blast's second, shorter set lies between the first, turned by half the angle from one crack to the next */
	const float d = blast ? min(mtl_mark_crack(j.x, j.y, seed, 1.0f), mtl_mark_crack(j.x * 0.901f - j.y * 0.434f, j.x * 0.434f + j.y * 0.901f, seed + 3.7f, 0.6f)) :
		mtl_mark_crack(j.x, j.y, seed, MTL_MARK_CRACK_REACH);
	const float wide = MTL_MARK_CRACK_WIDE * (blast ? 0.15f : 1.0f);
	const mtl_rgba_t w = { wall.r, wall.g, wall.b, 1.0f }, g = { MTL_GB_SCREEN_GLASS_R, MTL_GB_SCREEN_GLASS_G, MTL_GB_SCREEN_GLASS_B, 1.0f };
	const float dead = clamp(0.5f + mtl_mark_star(d, length(j), blast ? 0.5f : 1.0f) / px, 0.0f, 1.0f);
	const float crack = clamp(0.75f - (d - wide) / px, 0.0f, 1.0f) * (1.0f - 0.5f * length(j));   /* fine, and finer to its end */
	mtl_rgba_t c = mtl_mark_glass(w, g, dead, crack, blast ? soot : 0.0f);

	broken = mtl_gb_glass_broken(dead, crack);
	c.a = mtl_mark_inside(f.x, f.y);
	return c;
}

fragment rm_mark_out
rm_fragment_mark(rm_mark_varying in [[stage_in]],
		float4 wall [[color(0)]],   /* the albedo under the mark, through framebuffer fetch */
		uint mat [[color(2)]],      /* and its material: a screen's glass breaks (TASK449) */
		float4 second [[color(4)]], /* and its light, whose alpha says how whole the glass is (TASK450) */
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	rm_mark_out out;
	const rm_mark_texel p = rm_mark_read(in, tex, smp);
	const float4 t = p.t, r = p.r;
	const float2 uv = p.uv;
	const float lit = mtl_mark_lit((r.r - MTL_MARK_LEVEL) * MTL_MARK_RELIEF, (r.g - MTL_MARK_LEVEL) * MTL_MARK_RELIEF,
			in.light.x, in.light.y);
	const float shade = clamp(lit, MTL_MARK_SHADE_MIN, MTL_MARK_SHADE_MAX);
	const float hot = r.a * in.glow;
	const float bright = (t.r + t.g + t.b) * shade / 3.0f;
	const float solid = mtl_mark_solid(wall.r, wall.g, wall.b);
	mtl_rgba_t c;
	float broken = 0.0f;

	if (mat == MTL_GB_MAT_GLASS)
	{
		c = rm_mark_glass(in, wall, t.a, broken);
	}
	else if (in.dent > 0.0f)
	{
		/* a dent (TASK436): bare metal where the picture has it, and the wall there shaded by the dent's form and its
		   burnt edge, paint and metal alike. All of the pixel is written, so a dent over another is shaded as the first */
		const float2 f = fract(uv * float2(RM_MARK_COLS, 8.0f));
		const float tm = (t.r + t.g + t.b) / 3.0f;

		if ((in.metal.x + in.metal.y + in.metal.z) > 0.0f)
		{
			/* on a wall that shows its material the plate bends and keeps its rust: mtl_mark_plated. Where the trace
			   lights the bowl by its tilt (the wall's alpha holds one), less of the light is painted, no highlight, and
			   the wall's brushing makes the bare metal no lighter: the trace's lamp on it would make a white patch */
			const rm_mark_place o = rm_mark_at(in, p);
			const bool traced = mtl_detail_packed(wall.a);
			const float bend = mtl_mark_bend(lit, in.dent, o.gain * (traced ? MTL_MARK_BEND * MTL_MARK_BEND_TRACED : MTL_MARK_BEND));
			const mtl_rgba_t w = { wall.r, wall.g, wall.b, 1.0f }, m = { in.metal.x, in.metal.y, in.metal.z, 1.0f };
			const mtl_rgba_t d = mtl_mark_plated(w, m, traced ? tm * MTL_MARK_TRACED : tm, o.calm * in.dent, o.core, o.edge, bend, traced ? 0.0f : mtl_mark_glint(lit) * o.core * in.dent,
					traced ? MTL_MARK_BRUSH_TRACED : MTL_MARK_BRUSH);

			const mtl_rgba_t x = mtl_mark_laid(w, d, o.inside);   /* a grate's gap stays a gap */

			c.r = x.r;
			c.g = x.g;
			c.b = x.b;
		}
		else
		{
			const float in_tile = mtl_mark_inside(f.x, f.y) * solid;
			/* (the mean's least before its third: two constant factors in a row are folded into one that assumes no NaN) */
			const float form = mtl_mark_dent(lit, r.a, in.dent);
			const float wm = max(wall.r + wall.g + wall.b, 3.0e-4f) / 3.0f;

			c.r = mtl_mark_dented(wall.r, mtl_mark_bare(tm, wall.r, wm, in.lighter), t.a, form, in_tile);
			c.g = mtl_mark_dented(wall.g, mtl_mark_bare(tm, wall.g, wm, in.lighter), t.a, form, in_tile);
			c.b = mtl_mark_dented(wall.b, mtl_mark_bare(tm, wall.b, wm, in.lighter), t.a, form, in_tile);
		}

		c.a = 1.0f;
	}
	else
	{
		/* shaded by its slope, with the wall's colour and grain in it; a fresh burn's middle glows and cools */
		c.r = mix(mtl_mark_tone(t.r * shade, bright, wall.r, in.lighter), 1.0f, hot);
		c.g = mix(mtl_mark_tone(t.g * shade, bright, wall.g, in.lighter), 0.62f, hot);
		c.b = mix(mtl_mark_tone(t.b * shade, bright, wall.b, in.lighter), 0.2f, hot);
		c.a = max(t.a, hot) * solid;
	}

	c = mtl_mark_color(c, in.fade);
	out.albedo = float4(c.r, c.g, c.b, c.a);
	/* TASK450: every other pixel keeps the alpha it has, a wall's tilt among them */
	out.light = float4(second.rgb, (mat == MTL_GB_MAT_GLASS) ? mtl_gb_glass_whole(second.a, broken, c.a) : second.a);
	return out;
}

/* the two alphas of rm_gbuf.metal's rm_gb_out that hold a wall's tilt and polish in Ray traced */
struct rm_mark_level_out
{
	float4 albedo [[color(0)]];
	float4 light [[color(4)]];
};

/*
 * TASK436: the marks' second draw, in a view whose walls with detail have
 * their tilt packed (rmb_marks.m; its pipeline writes the two alphas alone).
 * A dent on such a wall adds its bowl's tilt to the wall's own there, of
 * which the bowl keeps a third, so that the trace's light and its highlight
 * bend over the dent. The polish stays the wall's.
 */
fragment rm_mark_level_out
rm_fragment_mark_level(rm_mark_varying in [[stage_in]],
		float4 first [[color(0)]],    /* the wall's two alphas, through framebuffer fetch */
		float4 second [[color(4)]],
		uint mat [[color(2)]],        /* TASK450: a glass's alpha there is no tilt, and stays */
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	rm_mark_level_out out;
	const rm_mark_texel p = rm_mark_read(in, tex, smp);

	if ((mat == MTL_GB_MAT_GLASS) || !(in.dent > 0.0f) || !((in.metal.x + in.metal.y + in.metal.z) > 0.0f) ||
		!mtl_detail_packed(first.a) || !mtl_detail_packed(second.a))
	{
		discard_fragment();
	}

	const rm_mark_place o = rm_mark_at(in, p);
	mtl_rgba_t c = { 0.0f, 0.0f, 0.0f, o.inside };

	c = mtl_mark_color(c, in.fade);

	/* a mark that is drawn out is as much flatter along its length, as its painted light is */
	const float sx = (p.r.r - MTL_MARK_LEVEL) * MTL_MARK_RELIEF / max(in.graze, 1.0f);
	const float sy = (p.r.g - MTL_MARK_LEVEL) * MTL_MARK_RELIEF;
	const float much = in.dent * o.gain;

	out.albedo = float4(0.0f, 0.0f, 0.0f, mtl_detail_pack(mtl_mark_tilted(mtl_detail_unpack(first.a),
					mtl_mark_tilt(sx, sy, in.turn.x, in.turn.y, 0) * much, o.calm * in.dent, c.a), mtl_detail_bit(first.a)));
	out.light = float4(0.0f, 0.0f, 0.0f, mtl_detail_pack(mtl_mark_tilted(mtl_detail_unpack(second.a),
					mtl_mark_tilt(sx, sy, in.turn.x, in.turn.y, 1) * much, o.calm * in.dent, c.a), mtl_detail_bit(second.a)));
	return out;
}
