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
 * the fragment writes the albedo attachment alone, blended over the
 * wall's texel by the mark's alpha, and leaves the normal, the material,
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
	float4 pos;
	float2 uv;
	float fade;
	float pad;
};

static_assert(sizeof(rm_mark_vert) == 32, "rm_mark_vert_t's 32 bytes");

struct rm_mark_varying
{
	float4 position [[position]];
	float2 uv;
	float fade;
};

vertex rm_mark_varying
rm_vertex_mark(uint vid [[vertex_id]],
		const device rm_mark_vert *v [[buffer(0)]],
		constant float4x4 &mvp [[buffer(1)]])
{
	rm_mark_varying out;
	float4 p = mvp * float4(v[vid].pos.xyz, 1.0f);

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = v[vid].uv;
	out.fade = v[vid].fade;
	return out;
}

struct rm_mark_out
{
	float4 albedo [[color(0)]];
};

fragment rm_mark_out
rm_fragment_mark(rm_mark_varying in [[stage_in]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	rm_mark_out out;
	const float4 t = tex.sample(smp, in.uv);
	mtl_rgba_t c;

	c.r = t.r;
	c.g = t.g;
	c.b = t.b;
	c.a = t.a;
	c = mtl_mark_color(c, in.fade);
	out.albedo = float4(c.r, c.g, c.b, c.a);
	return out;
}
