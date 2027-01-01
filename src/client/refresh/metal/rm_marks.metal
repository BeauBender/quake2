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
 * =======================================================================
 */

#include <metal_stdlib>

using namespace metal;

#include "common/mtl_shader_math.h"
#include "common/mtl_marks_math.h"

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
};

static_assert(sizeof(rm_mark_vert) == 56, "rm_mark_vert_t's 56 bytes");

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
	return out;
}

struct rm_mark_out
{
	float4 albedo [[color(0)]];
};

fragment rm_mark_out
rm_fragment_mark(rm_mark_varying in [[stage_in]],
		float4 wall [[color(0)]],   /* the albedo under the mark, through framebuffer fetch */
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	rm_mark_out out;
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
	const float4 t = tex.sample(smp, uv, soft);
	const float4 r = tex.sample(smp, uv + below, soft);
	const float lit = mtl_mark_lit((r.r - MTL_MARK_LEVEL) * MTL_MARK_RELIEF, (r.g - MTL_MARK_LEVEL) * MTL_MARK_RELIEF,
			in.light.x, in.light.y);
	const float shade = clamp(lit, MTL_MARK_SHADE_MIN, MTL_MARK_SHADE_MAX);
	const float hot = r.a * in.glow;
	const float bright = (t.r + t.g + t.b) * shade / 3.0f;
	const float solid = mtl_mark_solid(wall.r, wall.g, wall.b);
	mtl_rgba_t c;

	if (in.dent > 0.0f)
	{
		/* a dent (TASK436): bare metal where the picture has it, and the wall there shaded by the dent's form and its
		   burnt edge, paint and metal alike. All of the pixel is written, so a dent over another is shaded as the first */
		const float2 f = fract(uv * float2(RM_MARK_COLS, 8.0f));
		const float in_tile = mtl_mark_inside(f.x, f.y) * solid;
		/* (the mean's least before its third: two constant factors in a row are folded into one that assumes no NaN) */
		const float form = mtl_mark_dent(lit, r.a, in.dent), tm = (t.r + t.g + t.b) / 3.0f;
		const float wm = max(wall.r + wall.g + wall.b, 3.0e-4f) / 3.0f;

		c.r = mtl_mark_dented(wall.r, mtl_mark_bare(tm, wall.r, wm, in.lighter), t.a, form, in_tile);
		c.g = mtl_mark_dented(wall.g, mtl_mark_bare(tm, wall.g, wm, in.lighter), t.a, form, in_tile);
		c.b = mtl_mark_dented(wall.b, mtl_mark_bare(tm, wall.b, wm, in.lighter), t.a, form, in_tile);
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
	return out;
}
