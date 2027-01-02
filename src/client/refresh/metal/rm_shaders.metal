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
 * The shaders of ref_metal (docs/plans/ref-metal-native.md, section 4).
 * N2 has the 2d class: the vertex function is the shim's (the position
 * times the CPU product mvp, GL clip depth mapped by mtl_gl_clip_z), the
 * fragment function the shim's texture environment of one unit as gl1
 * sets it for 2D (replace, modulate, or the vertex colour alone), with
 * gl1's alpha test (GL_GREATER 0.666) chosen by a function constant.
 *
 * =======================================================================
 */

#include <metal_stdlib>

using namespace metal;

#include "common/mtl_shader_math.h"
#include "common/mtl_pixel_lights.h"
#include "common/mtl_retro_math.h"
#include "common/mtl_hdr_math.h"
#include "common/mtl_bloom_math.h"
#include "common/mtl_skin_math.h"   /* TASK437: rm_fragment_glow_sharp */
#include "common/mtl_mood_math.h"   /* TASK446: rm_fragment_mood */
#include "common/mtl_refract_math.h"   /* TASK439: rm_fragment_world_color_refract */

constant int rm_texenv [[function_constant(0)]];       /* rm_texenv_t */
constant bool rm_alpha_test [[function_constant(1)]];

/* rmb_vert2d_t */
struct rm_vertex2d
{
	float4 pos;
	float2 uv;
	float4 color;
};

static_assert(sizeof(rm_vertex2d) == 48, "rmb_vert2d_t's 48 bytes");

struct rm_uniforms2d
{
	float4x4 mvp;
};

/* the fragment function's: sharp is 1 for a picture drawn with the sharp-bilinear coordinate (metal_2d_sharp), 0 otherwise */
struct rm_params2d
{
	float sharp;
	float bright;   /* r_2d_brightness through rm_2d_bright, 1 the default */
	float2 pad;
};

struct rm_varying2d
{
	float4 position [[position]];
	float2 uv;
	float4 color;
};

vertex rm_varying2d
rm_vertex_2d(uint vid [[vertex_id]],
		const device rm_vertex2d *v [[buffer(0)]],
		constant rm_uniforms2d &u [[buffer(1)]])
{
	rm_varying2d out;
	float4 p = u.mvp * v[vid].pos;

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = v[vid].uv;
	out.color = v[vid].color;
	return out;
}

fragment float4
rm_fragment_2d(rm_varying2d in [[stage_in]],
		constant rm_params2d &params [[buffer(0)]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	float4 c = saturate(in.color);
	float2 uv = in.uv;

	/* metal_2d_sharp: the position in texels, and the texels a pixel covers, per axis (mtl_sharp_coord) */
	if ((rm_texenv != 2) && (params.sharp != 0.0f))
	{
		const float2 size = float2(tex.get_width(), tex.get_height());
		const float2 t = uv * size;
		const float2 d = fwidth(t);

		uv = float2(mtl_sharp_coord(t.x, d.x), mtl_sharp_coord(t.y, d.y)) / size;
	}

	if (rm_texenv == 0)
	{
		/* GL_REPLACE; every image is rgba8 with alpha 255 where gl1 asked for RGB */
		c = tex.sample(smp, uv);
	}
	else if (rm_texenv == 1)
	{
		c = c * tex.sample(smp, uv);   /* GL_MODULATE */
	}

	if (rm_alpha_test && !(c.a > 0.666f))
	{
		discard_fragment();
	}

	c.rgb = min(c.rgb * params.bright, 1.0f);
	return c;
}

/*
 * The 3D classes of N4. The vertex functions are the shim's: the CPU
 * product mvp times the position, GL clip depth mapped by mtl_gl_clip_z.
 * The world's position is read as one float4 with its stored w = 1, as
 * the shim's is: a float3 widened with a w of 1 (a constant or a uniform)
 * gave clip coordinates that differ in the last bits and moved texels on
 * 0.1 to 1 percent of the pixels (design section 19).
 */

/* rm_wvert_t: the position at offset 0 with w = 1, then the coordinates and the face's lightmap rectangle, 48 bytes */
struct rm_wvert
{
	float4 pos;
	float2 uv;
	float2 lmuv;
	float4 lmrect;
};

static_assert(sizeof(rm_wvert) == 48, "rm_wvert_t's 48 bytes");

/* rmb_uniforms3d_t */
struct rm_uniforms3d
{
	float4x4 mvp;
	float4 color;
};

static_assert(sizeof(rm_uniforms3d) == 80, "rmb_uniforms3d_t's 80 bytes");

/* the shim's mgl_varying, member for member, so the interpolation is laid out as the shim's */
struct rm_varying3d
{
	float4 position [[position]];
	float2 uv;
	float2 lmuv;
	float4 color;
	float4 pt;
	float4 lmrect [[flat]];     /* TASK120: the face's lightmap rectangle, 0 where there is none */
};

/* a world vertex, for both vertex functions below */
static rm_varying3d
rm_world_vary(const device rm_wvert &v, constant rm_uniforms3d &u, float4 pt)
{
	rm_varying3d out;
	float4 p = u.mvp * v.pos;

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = v.uv;
	out.lmuv = v.lmuv;
	out.lmrect = v.lmrect;
	out.color = u.color;
	out.pt = pt;
	return out;
}

/* world_tex: the diffuse texel alone, gl1's GL_REPLACE with the lightmap unit off (r_fullbright) */
vertex rm_varying3d
rm_vertex_world(uint vid [[vertex_id]],
		const device rm_wvert *v [[buffer(0)]],
		constant rm_uniforms3d &u [[buffer(1)]])
{
	return rm_world_vary(v[vid], u, float4(0.0f));
}

fragment float4
rm_fragment_world(rm_varying3d in [[stage_in]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	return tex.sample(smp, in.uv);
}

/* rmb_uniforms_lm_t: gl1's lightmap unit (MTL_LM_*, GL_RGB_SCALE) and the draw's slice of the array */
struct rm_uniforms_lm
{
	int env;
	float scale;
	uint slice;
	uint filter;     /* metal_lightmap_filter: 0 bilinear, 1 bicubic */
};

/* the start of rmb_uniforms_lm_t: its last field, flat, is rm_gbuf.metal's alone */
static_assert(sizeof(rm_uniforms_lm) == 16, "rmb_uniforms_lm_t up to flat");

static mtl_rgba_t
rm_rgba(float4 v)
{
	mtl_rgba_t c;

	c.r = v.r;
	c.g = v.g;
	c.b = v.b;
	c.a = v.a;
	return c;
}

/*
 * world_tex with a colour (N6): GL_MODULATE of the colour the vertex
 * function carries (glColor4f, saturated as the shim's fragment function
 * does) and the texel (mtl_world_color, held equal to the shim's by the
 * host test); the pipeline blends or not.
 */
fragment float4
rm_fragment_world_color(rm_varying3d in [[stage_in]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	mtl_rgba_t c = mtl_world_color(rm_rgba(saturate(in.color)), rm_rgba(tex.sample(smp, in.uv)));

	return float4(c.r, c.g, c.b, c.a);
}

/*
 * TASK437: rm_fragment_world_color for the glow picture of a skin with
 * detail: what the picture adds, its colour times its alpha, read as
 * the skin is (common/mtl_skin_math.h), in the pipeline's blend.
 */
fragment float4
rm_fragment_glow_sharp(rm_varying3d in [[stage_in]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]],
		texture2d<float> lo [[texture(6)]],
		texture2d<float> hi [[texture(7)]],
		constant rm_skin_u &sk [[buffer(7)]])
{
	const float4 v = saturate(in.color), g = rm_skin_smooth(tex, smp, in.uv);

	float what;   /* a glow picture has no boxes */

	return float4(v.rgb * saturate(rm_skin_colour(g.rgb * g.a, lo, hi, smp, in.uv, mtl_skin_glow(sk.k.x), 0.0f, what).rgb), v.a);
}

/*
 * The same with gl1's alpha test, glAlphaFunc(GL_GREATER, 0.666) as the
 * shim tests it after the texture units: a sprite of alpha 1 (N8)
 */
fragment float4
rm_fragment_world_color_at(rm_varying3d in [[stage_in]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]])
{
	mtl_rgba_t c = mtl_world_color(rm_rgba(saturate(in.color)), rm_rgba(tex.sample(smp, in.uv)));

	if (!(c.a > 0.666f))
	{
		discard_fragment();
	}

	return float4(c.r, c.g, c.b, c.a);
}

/*
 * The lightmap texel at uv of the slice, filtered: bicubic for filter 1 on
 * a face with a rectangle, the hardware's bilinear tap otherwise
 * (metal_lightmap_filter 0 is the one call, as before). The bicubic is
 * mtl_lm_cubic's four taps (mtl_shader_math.h, held by the host test),
 * every tap clamped half a luxel inside rect = (left, top, right, bottom)
 * in luxels of the slice, so none reads a neighbouring face's luxels. The
 * taps use level 0 (the array has one level), so no derivative is taken
 * in the branch. RT2 (TASK54) calls this function to read the same filtered
 * sample at a hit's lightmap coordinate and face rectangle.
 */
static float4
rm_lm_sample_cubic(texture2d_array<float> lm, sampler s, float2 uv, uint slice, float4 rect, uint filter)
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

/*
 * world_lm (N5): gl1's two texture units on its multitexture path, the
 * diffuse texel replacing the colour and the lightmap slice's texel
 * applied by gl1's lightmap environment (mtl_world_lm, the arithmetic the
 * host test holds equal to the shim's mgl_texenv_stage); the vertex
 * function is world_tex's.
 */
fragment float4
rm_fragment_world_lm(rm_varying3d in [[stage_in]],
		constant rm_uniforms_lm &u [[buffer(1)]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]],
		texture2d_array<float> lm [[texture(1)]],
		sampler lsmp [[sampler(1)]])
{
	mtl_rgba_t c = mtl_world_lm(rm_rgba(tex.sample(smp, in.uv)), rm_rgba(rm_lm_sample_cubic(lm, lsmp, in.lmuv, u.slice, in.lmrect, u.filter)),
			u.env, u.scale);

	return float4(c.r, c.g, c.b, c.a);
}

/* world_lm with the dynamic lights for each pixel (r_pixel_dlights, TASK382); pt is the place from the eye */
vertex rm_varying3d
rm_vertex_world_lit(uint vid [[vertex_id]],
		const device rm_wvert *v [[buffer(0)]],
		constant rm_uniforms3d &u [[buffer(1)]],
		constant rm_plights &l [[buffer(5)]])
{
	return rm_world_vary(v[vid], u, float4(v[vid].pos.xyz - l.eye.xyz, 0.0f));
}

fragment float4
rm_fragment_world_lit(rm_varying3d in [[stage_in]],
		constant rm_uniforms_lm &u [[buffer(1)]],
		constant rm_plights &l [[buffer(5)]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]],
		texture2d_array<float> lm [[texture(1)]],
		sampler lsmp [[sampler(1)]])
{
	const float4 light = rm_pixel_lights(rm_lm_sample_cubic(lm, lsmp, in.lmuv, u.slice, in.lmrect, u.filter), in.pt.xyz, l);
	const mtl_rgba_t c = mtl_world_lm(rm_rgba(tex.sample(smp, in.uv)), rm_rgba(light), u.env, u.scale);

	return saturate(float4(c.r, c.g, c.b, c.a));
}

/*
 * alias (N7): the vertices gl1 lerps and lights on the CPU, in the shim's
 * layout (rm_avert_t: the position with w = 1, the texture coordinate and
 * the colour bytes as the shim normalises them), so the vertex function
 * is the shim's on the same values; the fragment functions are
 * rm_fragment_world_color (GL_MODULATE of the vertex colour and the skin)
 * and rm_fragment_color (a shell, untextured).
 */
struct rm_avert
{
	float4 pos;
	float2 uv;
	float2 pad;
	float4 color;
};

static_assert(sizeof(rm_avert) == 48, "rm_avert_t's 48 bytes");

vertex rm_varying3d
rm_vertex_alias(uint vid [[vertex_id]],
		const device rm_avert *v [[buffer(0)]],
		constant rm_uniforms3d &u [[buffer(1)]])
{
	rm_varying3d out;
	float4 p = u.mvp * v[vid].pos;

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = v[vid].uv;
	out.lmuv = float2(0.0f);
	out.lmrect = float4(0.0f);
	out.color = v[vid].color;
	out.pt = float4(0.0f);
	return out;
}

/* color: one untextured colour per draw, carried as a vertex colour as the shim's glColor4f is; positions with w = 1 */
vertex rm_varying3d
rm_vertex_color(uint vid [[vertex_id]],
		const device float4 *v [[buffer(0)]],
		constant rm_uniforms3d &u [[buffer(1)]])
{
	rm_varying3d out;
	float4 p = u.mvp * v[vid];

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = float2(0.0f);
	out.lmuv = float2(0.0f);
	out.lmrect = float4(0.0f);
	out.color = u.color;
	out.pt = float4(0.0f);
	return out;
}

fragment float4
rm_fragment_color(rm_varying3d in [[stage_in]])
{
	return saturate(in.color);
}

/*
 * particle (N9): the quads of gl1's GL_POINTS as the shim makes them
 * (rm_point_quads: clip coordinates, drawn with the identity), each
 * corner's offset from the centre in uv and the radius and the smooth
 * flag in pad, carried in pt as the shim's vertex carries them
 */
vertex rm_varying3d
rm_vertex_particle(uint vid [[vertex_id]],
		const device rm_avert *v [[buffer(0)]],
		constant rm_uniforms3d &u [[buffer(1)]])
{
	rm_varying3d out;
	float4 p = u.mvp * v[vid].pos;

	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	out.uv = float2(0.0f);
	out.lmuv = float2(0.0f);
	out.lmrect = float4(0.0f);
	out.color = v[vid].color;
	out.pt = float4(v[vid].uv, v[vid].pad);
	return out;
}

/* the shim's fragment function untextured: a smooth point's coverage multiplies the alpha (GL 1.4, section 3.12) */
fragment float4
rm_fragment_particle(rm_varying3d in [[stage_in]])
{
	float4 c = saturate(in.color);

	/* 0, 1, or 2 (RM_POINT_SOFT) and the fade, alike at the four corners: an interpolated 1 may be a little more than 1 */
	if (in.pt.w > 1.5f)
	{
		c.a *= mtl_point_soft(in.pt.x, in.pt.y, in.pt.z, in.pt.w - 2.0f);   /* r_particle_fade */
	}
	else if (in.pt.w > 0.5)
	{
		c.a *= mtl_point_coverage(in.pt.x, in.pt.y, in.pt.z);
	}

	return c;
}

/*
 * r_particle_soft (TASK428): the blended sprites of a G-buffer view's
 * forward pass, which fade where they meet the level. scene is a copy of
 * the raster's depth (rmb_gbuf.m makes it at the resolve), read at the
 * fragment's own pixel; the fade is mtl_soft_fade's, held by the host
 * test. The stock functions above are not touched: with the setting off
 * this one is in no pipeline that is made or bound.
 */
struct rm_soft
{
	float a, b;     /* the projection's depth row (mtl_soft_dist) */
	float range;    /* the units the draw fades over */
	float pad;
};

/* a blended sprite: rm_fragment_world_color's colour, then the fade over the range */
fragment float4
rm_fragment_world_color_soft(rm_varying3d in [[stage_in]],
		constant rm_soft &s [[buffer(8)]],
		texture2d<float> tex [[texture(0)]],
		depth2d<float> scene [[texture(8)]],
		sampler smp [[sampler(0)]])
{
	mtl_rgba_t c = mtl_world_color(rm_rgba(saturate(in.color)), rm_rgba(tex.sample(smp, in.uv)));
	const float frag = mtl_soft_dist(in.position.z, s.a, s.b);
	const float level = mtl_soft_dist(scene.read(uint2(in.position.xy)), s.a, s.b);

	return float4(c.r, c.g, c.b, c.a * mtl_soft_fade(level, frag, s.range));
}

/*
 * r_refract (TASK439): a translucent face of a G-buffer view's forward
 * pass that bends what is behind it, water by its depth and its own warp,
 * glass as a pane. rm_fragment_world_color's colour, then the walk of
 * common/mtl_refract_math.h (mtl_rfr_look), whose rule the host test
 * holds: scene and zcopy are the picture and its depth from before the
 * translucent faces (rmb_gbuf.m copies them), dst the picture as it stands.
 * The alpha written is 1, so the pipeline's blend, the stock one, leaves
 * the colour as it is computed here. The stock functions above are not
 * touched: with the setting off this one is in no pipeline that is made
 * or bound.
 */
fragment float4
rm_fragment_world_color_refract(rm_varying3d in [[stage_in]],
		float4 dst [[color(0)]],
		constant mtl_rfr_view &v [[buffer(9)]],
		texture2d<float> tex [[texture(0)]],
		texture2d<float> scene [[texture(9)]],
		depth2d<float> zcopy [[texture(10)]],
		sampler smp [[sampler(0)]])
{
	const mtl_rgba_t c = mtl_world_color(rm_rgba(saturate(in.color)), rm_rgba(tex.sample(smp, in.uv)));

	return float4(mtl_rfr_look(v, in.position, float4(c.r, c.g, c.b, c.a), dst.rgb, scene, zcopy).rgb, 1.0f);
}

/*
 * FIX53: the alpha pass of a layer that is not opaque. One triangle over
 * the whole target, alpha 1 (the pipeline masks the colour channels).
 */
vertex float4
rm_vertex_alpha(uint vid [[vertex_id]])
{
	float2 p = float2(float((vid << 1) & 2), float(vid & 2));

	return float4(p * 2.0f - 1.0f, 0.0f, 1.0f);
}

fragment float4
rm_fragment_alpha()
{
	return float4(0.0f, 0.0f, 0.0f, 1.0f);
}

/*
 * FIX51: the present of a layer that is not opaque, in one pass. The
 * triangle of rm_vertex_alpha over the viewport the frame lands on; each
 * pixel is the frame's, ofs rows away, with alpha 1, so the copy and
 * FIX53's alpha pass are one pass over the drawable.
 */
fragment float4
rm_fragment_present(float4 pos [[position]], texture2d<float, access::read> frame [[texture(0)]],
		constant int2 &ofs [[buffer(0)]])
{
	return float4(frame.read(uint2(int2(pos.xy) + ofs)).rgb, 1.0f);
}

/*
 * TASK196 (HD2): the present under r_hdr 1, always this pass. The frame
 * target (RGBA16Float) holds the stock, sRGB-encoded values; each pixel
 * is decoded to linear light once (common/mtl_hdr_math.h, extended past
 * 1.0) for the RGBA16Float drawable in extended linear sRGB, alpha 1.
 * Each linear channel is held to [0, peak] (mtl_hdr_show; a NaN is 0),
 * peak the one in force (min(r_hdr_peak, the display's headroom), 1.0
 * without headroom, where this is HD2's clamp to SDR white). The tone map
 * (rm_fragment_tonemap, HD3) rolled the 3D view off below the peak
 * already; this holds what float16 rounding left above it.
 */
fragment float4
rm_fragment_present_hdr(float4 pos [[position]], texture2d<float, access::read> frame [[texture(0)]],
		constant int2 &ofs [[buffer(0)]], constant float &peak [[buffer(1)]])
{
	float3 c = frame.read(uint2(int2(pos.xy) + ofs)).rgb;

	return float4(mtl_hdr_show(c.r, peak), mtl_hdr_show(c.g, peak), mtl_hdr_show(c.b, peak), 1.0f);
}

/*
 * TASK196 (HD3): the tone map under r_hdr 1, in place over the 3D view's
 * rectangle at the output size, at the Retro pass's seat (after the view
 * and MetalFX, before the 2D layer; docs/plans/hdr-output.md, sections
 * 2.3 and 2.6). src is the copy of the rectangle; each pixel's encoded
 * channels are mapped by mtl_hdr_tone: as they are at or below white, the
 * shoulder to the peak above it on the largest linear component (hue
 * kept), and HD2's clamp at a peak of 1.0.
 */
fragment float4
rm_fragment_tonemap(float4 pos [[position]], texture2d<float, access::read> src [[texture(0)]],
		constant float &peak [[buffer(0)]])
{
	float4 c = src.read(uint2(pos.xy));
	float m = mtl_hdr_max(c.r, c.g, c.b);

	return float4(mtl_hdr_tone(c.r, m, peak), mtl_hdr_tone(c.g, m, peak), mtl_hdr_tone(c.b, m, peak), c.a);
}

/*
 * TASK196 (HD2): the SDR fallback rmb_read takes of the RGBA16Float frame
 * target, a plain clamp of each channel to [0, 1], which the BGRA8Unorm
 * target it writes rounds to bytes.
 */
fragment float4
rm_fragment_hdr_read(float4 pos [[position]], texture2d<float, access::read> frame [[texture(0)]])
{
	float4 c = frame.read(uint2(pos.xy));

	return float4(mtl_hdr_clamp(c.r), mtl_hdr_clamp(c.g), mtl_hdr_clamp(c.b), mtl_hdr_clamp(c.a));
}

/*
 * TASK184 (PM2): the Retro post-process over the 3D view's rectangle, as a
 * 16-bit frame buffer of a 3dfx Voodoo-class board finished it
 * (common/mtl_retro_math.h): each pixel quantized to RGB565 with the 4 x 4
 * ordered dither, with the filter on the average of the pixel and three
 * neighbours (clamped to the rectangle), each channel under its board's
 * threshold (TASK186), then the gamma curve. p: the rectangle, the board
 * and the curve's exponent (mtl_retro_args_t).
 *
 * TASK201: no copy of the view. Without the filter, one pass reads its own
 * pixel through framebuffer fetch (rm_fragment_retro_fetch). With the
 * filter, or on a device without framebuffer fetch, two: each pixel is
 * quantized once into a scratch target (rm_fragment_retro_quant), and the
 * filter reads its four pixels from there into the view (rm_fragment_retro_box),
 * where TASK184's one pass quantized four pixels for each one. The bytes
 * are the same: the levels survive the scratch target (mtl_retro_byte).
 */
static uint3
rm_retro_quant(float4 s, uint2 at)
{
	uint3 c = uint3(rint(saturate(s.rgb) * 255.0f));
	unsigned r = mtl_retro_bayer(at.x, at.y);

	return uint3(mtl_retro_quant(c.r, 5u, r), mtl_retro_quant(c.g, 6u, r), mtl_retro_quant(c.b, 5u, r));
}

/* a pixel of the scratch target as its quantized bytes */
static uint3
rm_retro_bytes(float4 s)
{
	return uint3(mtl_retro_byte(s.r), mtl_retro_byte(s.g), mtl_retro_byte(s.b));
}

/* the quantized bytes q to the power expo, with the pixel's own alpha a */
static float4
rm_retro_out(uint3 q, float a, float expo)
{
	float3 v = float3(q) / 255.0f;

	if (expo != 1.0f)
	{
		v = pow(v, float3(expo));
	}

	return float4(v, a);
}

/* the filter off, in place: the pixel's own value through framebuffer fetch */
fragment float4
rm_fragment_retro_fetch(float4 pos [[position]], float4 dst [[color(0)]], constant mtl_retro_args_t &p [[buffer(0)]])
{
	return rm_retro_out(rm_retro_quant(dst, uint2(pos.xy)), dst.a, p.expo);
}

/* the first of the two passes: the pixel quantized once into the scratch target, its alpha kept */
fragment float4
rm_fragment_retro_quant(float4 pos [[position]], texture2d<float, access::read> src [[texture(0)]])
{
	uint2 at = uint2(pos.xy);
	float4 s = src.read(at);

	return float4(float3(rm_retro_quant(s, at)) / 255.0f, s.a);
}

/* the second: the pixel's quantized bytes from the scratch target, averaged with its neighbours' under the filter */
fragment float4
rm_fragment_retro_box(float4 pos [[position]], texture2d<float, access::read> qt [[texture(0)]],
		constant mtl_retro_args_t &p [[buffer(0)]])
{
	uint2 at = uint2(pos.xy);
	float4 s = qt.read(at);
	uint3 q = rm_retro_bytes(s);

	if (p.board != MTL_RETRO_NO_FILTER)
	{
		uint2 hi = uint2(uint(p.x + p.w - 1), uint(p.y + p.h - 1));
		uint3 n[3];

		for (int k = 0; k < 3; k++)
		{
			n[k] = rm_retro_bytes(qt.read(min(at + uint2(mtl_retro_tap_x(p.board, k), mtl_retro_tap_y(p.board, k)), hi)));
		}

		q = uint3(mtl_retro_filter(p.board, 0, q.r, n[0].r, n[1].r, n[2].r),
				mtl_retro_filter(p.board, 1, q.g, n[0].g, n[1].g, n[2].g),
				mtl_retro_filter(p.board, 2, q.b, n[0].b, n[1].b, n[2].b));
	}

	return rm_retro_out(q, s.a, p.expo);
}

/*
 * TASK382: r_water_ripple, over the 3D view's rectangle at the output size:
 * each pixel is the copy's a little beside it (mtl_water_ripple), between
 * the texels and never from outside the rectangle.
 */
struct rm_ripple
{
	float4 rect;   /* x, y, width and height in pixels */
	float4 time;   /* x: seconds */
};

fragment float4
rm_fragment_ripple(float4 pos [[position]], texture2d<float> src [[texture(0)]], constant rm_ripple &r [[buffer(0)]])
{
	constexpr sampler s(coord::pixel, address::clamp_to_edge, filter::linear);
	const float2 uv = (pos.xy - r.rect.xy) / r.rect.zw;
	const mtl_ripple_t d = mtl_water_ripple(uv.x, 1.0f - uv.y, r.time.x);
	const float2 at = pos.xy + float2(d.u, -d.v) * r.rect.zw;

	return src.sample(s, clamp(at, r.rect.xy + 0.5f, r.rect.xy + r.rect.zw - 0.5f));
}

/*
 * TASK446: r_rt_mood, over the 3D view's rectangle at the output size,
 * after the bloom and before the tone map and the 2D layer: each pixel by
 * itself (common/mtl_mood_math.h), its alpha as it is.
 */
fragment float4
rm_fragment_mood(float4 pos [[position]], texture2d<float, access::read> src [[texture(0)]], constant float4 &m [[buffer(0)]])
{
	const float4 c = src.read(uint2(pos.xy));
	const mtl_mood_rgb_t o = mtl_mood_grade(c.r, c.g, c.b, m.x);   /* m.x: the mood's strength */

	return float4(o.r, o.g, o.b, c.a);
}

/*
 * TASK425: the bloom over the 3D view's rectangle at the output size
 * (common/mtl_bloom_math.h, docs/runbook/TASK425.md), after the view and
 * its scaling and before the tone map and the 2D layer. b.rect is the
 * view's rectangle for the first pass (in the sources' picture) and the
 * last (its corner, in the frame; z, w then where the scaler's jitter put
 * the sources, in pixels of the first picture), and the size of the picture
 * written (z, w) for those between.
 */
struct rm_bloom
{
	float4 rect;   /* x, y, width and height in pixels */
	float4 arg;    /* x: what the pass up multiplies with, or the mix's strength; y, z: the first picture's pixels to one of the frame's */
};

/* what spreads of an encoded pixel of the sources, in linear light */
static float3
rm_bloom_bright(float4 s)
{
	if (!(max(s.r, max(s.g, s.b)) > MTL_BLOOM_DIM))
	{
		return float3(0.0f);
	}

	const float3 l = float3(mtl_bloom_cap(mtl_hdr_linear(s.r)), mtl_bloom_cap(mtl_hdr_linear(s.g)), mtl_bloom_cap(mtl_hdr_linear(s.b)));

	return float3(l.r, mtl_bloom_warm(l.r, l.g, l.b), l.b) * mtl_bloom_keep(max(l.r, max(l.g, l.b)));
}

/*
 * The first picture, a quarter of the view as the sources are drawn: each
 * pixel the average of the shares of its 4 x 4 pixels, each share taken of
 * the pixel by itself. Never from outside the rectangle: where its size is no multiple
 * of 4, its last pixels stand for the ones past its edge.
 */
fragment float4
rm_fragment_bloom_first(float4 pos [[position]], texture2d<float, access::read> frame [[texture(0)]],
		constant rm_bloom &b [[buffer(0)]])
{
	const uint2 lo = uint2(b.rect.xy), hi = uint2(b.rect.xy + b.rect.zw) - 1;
	const uint2 at = lo + uint2(pos.xy) * MTL_BLOOM_FIRST;
	float3 sum = float3(0.0f);

	for (uint y = 0; y < MTL_BLOOM_FIRST; y++)
	{
		for (uint x = 0; x < MTL_BLOOM_FIRST; x++)
		{
			sum += rm_bloom_bright(frame.read(min(at + uint2(x, y), hi)));
		}
	}

	return float4(sum / float(MTL_BLOOM_FIRST * MTL_BLOOM_FIRST), 1.0f);
}

/* four taps of src around the pixel's place in it, off texels apart from that place on each axis, averaged */
static float3
rm_bloom_taps(texture2d<float> src, float2 uv, float off)
{
	constexpr sampler s(coord::normalized, address::clamp_to_edge, filter::linear);
	const float2 t = off / float2(src.get_width(), src.get_height());

	return (src.sample(s, uv + float2(-t.x, -t.y)).rgb + src.sample(s, uv + float2(t.x, -t.y)).rgb +
			src.sample(s, uv + float2(-t.x, t.y)).rgb + src.sample(s, uv + float2(t.x, t.y)).rgb) * 0.25f;
}

/* a picture from the one above it, twice its size: four taps a texel off, 4 x 4 of its pixels */
fragment float4
rm_fragment_bloom_down(float4 pos [[position]], texture2d<float> src [[texture(0)]], constant rm_bloom &b [[buffer(0)]])
{
	return float4(rm_bloom_taps(src, pos.xy / b.rect.zw, 1.0f), 1.0f);
}

/*
 * The picture below, half the size, added into this one (the pipeline blends one to one) with its step; and the first
 * picture as it was read into the pyramid's own first one, the same size and cleared before, which smooths it: a pixel
 * and its neighbours at 1/4, 1/2 and 1/4 on each axis
 */
fragment float4
rm_fragment_bloom_up(float4 pos [[position]], texture2d<float> src [[texture(0)]], constant rm_bloom &b [[buffer(0)]])
{
	return float4(rm_bloom_taps(src, pos.xy / b.rect.zw, 0.5f) * b.arg.x, 1.0f);
}

/* the frame's pixel c with the halo of the first picture at its place */
static float4
rm_bloom_mix(float4 c, float2 pos, texture2d<float> bloom, constant rm_bloom &b)
{
	constexpr sampler s(coord::pixel, address::clamp_to_edge, filter::linear);
	const float3 h = bloom.sample(s, (pos - b.rect.xy) * b.arg.yz + b.rect.zw).rgb * b.arg.x;
	const float3 l = float3(mtl_hdr_linear(c.r), mtl_hdr_linear(c.g), mtl_hdr_linear(c.b));
	const float k = mtl_bloom_part(max(h.r, max(h.g, h.b)), max(l.r, max(l.g, l.b)));

	return float4(mtl_bloom_mix(c.r, h.r * k), mtl_bloom_mix(c.g, h.g * k), mtl_bloom_mix(c.b, h.b * k), c.a);
}

/* the mix in place, the pixel's own value through framebuffer fetch */
fragment float4
rm_fragment_bloom_mix_fetch(float4 pos [[position]], float4 dst [[color(0)]], texture2d<float> bloom [[texture(1)]],
		constant rm_bloom &b [[buffer(0)]])
{
	return rm_bloom_mix(dst, pos.xy, bloom, b);
}

/* the mix on a device that reads no framebuffer: the pixel from a copy of the frame */
fragment float4
rm_fragment_bloom_mix(float4 pos [[position]], texture2d<float, access::read> src [[texture(0)]],
		texture2d<float> bloom [[texture(1)]], constant rm_bloom &b [[buffer(0)]])
{
	return rm_bloom_mix(src.read(uint2(pos.xy)), pos.xy, bloom, b);
}
