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
 * The arithmetic of ref_metal's G-buffer (RT2, TASK54;
 * docs/plans/metal-raytracing-design.md, section 3) that the shaders
 * (rm_gbuf.metal) and the host test (tests/metal/rm_gbuf_test.c) share:
 * the motion vector of a fragment, the stored normal and the lighting
 * resolve with every ray-traced effect off. Plain C99 and Metal Shading
 * Language alike, as common/mtl_shader_math.h, which it needs first.
 *
 * =======================================================================
 */

#ifndef MTL_GBUF_MATH_H
#define MTL_GBUF_MATH_H

/* the material ids of the G-buffer (design section 3), as rm_rt.h's RM_RT_MAT_* */
#define MTL_GB_MAT_NONE 0
#define MTL_GB_MAT_WORLD 1
#define MTL_GB_MAT_ALIAS 2
#define MTL_GB_MAT_WATER 3
#define MTL_GB_MAT_SKY 4
#define MTL_GB_MAT_TRANS 5
#define MTL_GB_MAT_GLASS 6   /* TASK449: the glass of a screen, and the display behind it; no rm_rt.h id, the trace has it as a wall */

typedef struct
{
	float x, y;
} mtl_mv_t;

/*
 * The motion vector of a point from its clip coordinates in this frame
 * (cx, cy, cw) and in the previous one (px, py, pw), both through the
 * unjittered projections, on a viewport of 2 hw by 2 hh pixels: where the
 * point was minus where it is, in pixels, +x right and +y down (the
 * texture's rows), so MTLFXTemporalScaler takes it with a
 * motionVectorScale of (1, 1). A point on or behind either camera's plane
 * (w not above 0) has none: (0, 0).
 */
static inline mtl_mv_t
mtl_gb_motion(float cx, float cy, float cw, float px, float py, float pw, float hw, float hh)
{
	mtl_mv_t m;

	m.x = 0.0f;
	m.y = 0.0f;

	if ((cw > 0.0f) && (pw > 0.0f))
	{
		m.x = (px / pw - cx / cw) * hw;
		m.y = (cy / cw - py / pw) * hh;
	}

	return m;
}

/* a unit normal as rgb10a2 stores it: each axis from [-1, 1] to [0, 1], alpha 1 (0 with no normal) */
static inline mtl_rgba_t
mtl_gb_normal(float nx, float ny, float nz)
{
	mtl_rgba_t c;
	int none = (nx == 0.0f) && (ny == 0.0f) && (nz == 0.0f);

	c.r = mtl_clamp01(nx * 0.5f + 0.5f);
	c.g = mtl_clamp01(ny * 0.5f + 0.5f);
	c.b = mtl_clamp01(nz * 0.5f + 0.5f);
	c.a = none ? 0.0f : 1.0f;
	return c;
}

/*
 * TASK113 slice 2: the unit normal mtl_gb_normal stored (r, g, b, a read
 * back from rgb10a2): each axis from [0, 1] to [-1, 1] and normalized
 * (the 10-bit store is not unit length); +z, with alpha 1, where alpha is
 * not above 0.5 (no normal written). The denoised scaler's normal input.
 */
static inline mtl_rgba_t
mtl_gb_unnormal(float r, float g, float b, float a)
{
	mtl_rgba_t c;
	float x = r * 2.0f - 1.0f, y = g * 2.0f - 1.0f, z = b * 2.0f - 1.0f;
	float len = x * x + y * y + z * z;

	c.a = 1.0f;

	if (!(a > 0.5f) || !(len > 0.0f))
	{
		c.r = 0.0f;
		c.g = 0.0f;
		c.b = 1.0f;
		return c;
	}

	len = 1.0f / sqrt(len);
	c.r = x * len;
	c.g = y * len;
	c.b = z * len;
	return c;
}

/*
 * FIX584: whether something see-through (water, glass, a spark) was laid
 * over a pixel of the view after the resolve, told by the alpha of its
 * colour. What is opaque leaves 1 there, and the blend of every
 * see-through draw (source alpha, one minus source alpha, for the alpha
 * too) leaves a * a + 1 - a, which is below 1 for any a between 0 and 1.
 * The bound is between the two highest steps of an 8-bit alpha.
 */
static inline int
mtl_gb_blended(float a)
{
	return a < 0.998f;
}

/*
 * The lighting resolve with every ray-traced effect at 0 (design section
 * 3, step 5: albedo x (lightmap x AO + dlight x vis + sun x vis) with AO 1
 * and no dlight or sun term): the stock product of the albedo and the
 * light attachment. A world pixel takes gl1's lightmap environment of the
 * frame (mtl_world_lm with env and scale, as rm_fragment_world_lm); an
 * alias model, water and the sky take GL_MODULATE of their light (the
 * vertex colour, the warp's colour, white) and the texel, as
 * rm_fragment_world_color. Any other material is the albedo alone (the
 * resolve does not write those pixels). The world pixel's clamp is at lim,
 * the light's limit: 1 on the stock path (HD6).
 */
static inline mtl_rgba_t
mtl_gb_resolve(mtl_rgba_t albedo, mtl_rgba_t light, unsigned material, int env, float scale, float lim)
{
	if (material == MTL_GB_MAT_WORLD)
	{
		return mtl_world_lm_max(albedo, light, env, scale, lim);
	}

	if ((material == MTL_GB_MAT_ALIAS) || (material == MTL_GB_MAT_WATER) || (material == MTL_GB_MAT_SKY))
	{
		return mtl_world_color(light, albedo);
	}

	return albedo;
}

/*
 * TASK433: a resolved pixel c as the picture takes it. Where the light may
 * go past the picture's most (lim above top: the Ray traced look's soft
 * end), a world pixel that did is held to top with its colour kept
 * (mtl_light_hold); any other is as it was.
 */
static inline mtl_rgba_t
mtl_gb_held(mtl_rgba_t c, unsigned material, float lim, float top)
{
	return ((material == MTL_GB_MAT_WORLD) && (lim > top)) ? mtl_light_hold(c, top) : c;
}

/*
 * TASK449: a screen's glass. Its pixels have MTL_GB_MAT_GLASS, a material
 * that mtl_gb_resolve and the traced passes do not know: the albedo is the
 * pixel's colour as it is, and no light of the room is multiplied into it.
 * So the albedo is made here as the screen looks by itself.
 *
 * MTL_GB_SCREEN is rm_detail_t's on for a draw of a screen (1 is a wall with
 * detail): its glass is the rectangles that rm_screen_glass wrote.
 */
#define MTL_GB_SCREEN 2

/* the point u, v of a picture that repeats (1 is its width and its height) is inside the rectangle from x0, y0 up to but without x1, y1 */
static inline int
mtl_gb_screen_in(float u, float v, float x0, float y0, float x1, float y1)
{
	u -= MTL_FLOOR(u);
	v -= MTL_FLOOR(v);
	return (u >= x0) && (u < x1) && (v >= y0) && (v < y1);
}

/*
 * The share of a texel under the glass that is the display's light, by its
 * largest channel m: none of the tube's black, of its dark bezel and of the
 * glare that is painted into some (up to the byte 66), all of what is lit
 * (from the byte 107), smooth between. The texel is the picture as it is
 * uploaded, gl1_intensity 2 times the file's: there the bezels and the
 * glare are the bytes 30 to 62, the dimmest display (the emblem) 102, the
 * text of a terminal 174 and the letters of a sign 255.
 */
#define MTL_GB_SCREEN_LO 0.26f
#define MTL_GB_SCREEN_HI 0.42f

static inline float
mtl_gb_screen_lit(float m)
{
	float t;

	if (!(m > MTL_GB_SCREEN_LO))
	{
		return 0.0f;
	}

	t = (m < MTL_GB_SCREEN_HI) ? ((m - MTL_GB_SCREEN_LO) / (MTL_GB_SCREEN_HI - MTL_GB_SCREEN_LO)) : 1.0f;
	return t * t * (3.0f - 2.0f * t);
}

/*
 * The colour of a pixel of the glass from its texel t. The display: the
 * texel's own colour, as bright as MTL_GB_SCREEN_GAIN says where it is as
 * bright as a terminal's text (MTL_GB_SCREEN_PIVOT), a dimmer texel less than
 * that and a brighter one more (the power MTL_GB_SCREEN_CURVE of how much
 * dimmer or brighter): its dim and its bright parts are further apart than
 * they were painted, so that lit by itself it is not one flat colour. What
 * would pass white is held at white in its own colour. The glass where
 * nothing is lit: nearly black and cool, never quite black, with the
 * brightness of the texel left in it as a trace (MTL_GB_SCREEN_TRACE of
 * it), so that it is a pane with the game's picture behind it and not a
 * hole. The two are mixed by mtl_gb_screen_lit. The alpha is the texel's.
 */
#define MTL_GB_SCREEN_GAIN 1.2f
#define MTL_GB_SCREEN_PIVOT 0.68f
#define MTL_GB_SCREEN_CURVE 0.6f
#define MTL_GB_SCREEN_TRACE 0.2f
#define MTL_GB_SCREEN_GLASS_R 0.012f
#define MTL_GB_SCREEN_GLASS_G 0.014f
#define MTL_GB_SCREEN_GLASS_B 0.018f

static inline mtl_rgba_t
mtl_gb_screen(mtl_rgba_t t)
{
	const float m = (t.r > t.g) ? ((t.r > t.b) ? t.r : t.b) : ((t.g > t.b) ? t.g : t.b);
	const float lit = mtl_gb_screen_lit(m);
	const float trace = 1.0f + MTL_GB_SCREEN_TRACE * (0.3f * t.r + 0.6f * t.g + 0.1f * t.b) / MTL_GB_SCREEN_GLASS_G;
	float gain = 0.0f;
	mtl_rgba_t c;

	if (m > 0.0f)
	{
		gain = MTL_GB_SCREEN_GAIN * MTL_POW(m / MTL_GB_SCREEN_PIVOT, MTL_GB_SCREEN_CURVE);
		gain = (m * gain > 1.0f) ? (1.0f / m) : gain;
	}

	c.r = MTL_GB_SCREEN_GLASS_R * trace * (1.0f - lit) + t.r * gain * lit;
	c.g = MTL_GB_SCREEN_GLASS_G * trace * (1.0f - lit) + t.g * gain * lit;
	c.b = MTL_GB_SCREEN_GLASS_B * trace * (1.0f - lit) + t.b * gain * lit;
	c.a = t.a;
	return c;
}

/*
 * TASK450 (r_rt_glass): a pixel of a screen's glass with what the glass
 * mirrors. The raster leaves the light of such a pixel at nothing, and the
 * trace writes there what the mirror's ray found (mtl_rtdir_glass_light),
 * so this light is never the room's on the glass and no lightmap. The two
 * add as light does, which for the picture's colours is the root of the
 * sum of their squares, and a lit pixel of the display lets less of the
 * mirror through (mtl_gb_glass_through): a lit display keeps its brightness
 * (at half, a model at its full brightness behind it adds six hundredths, one
 * at half brightness one and a half, a sign at its full brightness nothing), and the black glass beside
 * it shows the room.
 * Without a mirror's light (the setting off, a channel at 0 or no number)
 * the colour is the glass's own, bit for bit.
 */
static inline float
mtl_gb_glass1(float own, float mirror)
{
	return (mirror > 0.0f) ? MTL_SQRT(own * own + mirror * mirror) : own;
}

/*
 * How much of the mirror's light a pixel of the display lets through, by
 * its own largest channel (top): all of it where the glass is black, a
 * quarter at half, next to nothing where a sign is lit, so that a figure in
 * the glass stands in the black between the signs and leaves them as they
 * are. 1 for a top that is no number.
 */
static inline float
mtl_gb_glass_through(float top)
{
	top = (top > 0.0f) ? ((top < 1.0f) ? top : 1.0f) : 0.0f;
	return (1.0f - top) * (1.0f - top);
}

static inline mtl_rgba_t
mtl_gb_glass(mtl_rgba_t albedo, mtl_rgba_t light)
{
	const float top = (albedo.r > albedo.g) ? ((albedo.r > albedo.b) ? albedo.r : albedo.b) :
		((albedo.g > albedo.b) ? albedo.g : albedo.b);
	const float k = mtl_gb_glass_through(top);

	albedo.r = mtl_gb_glass1(albedo.r, light.r * k);
	albedo.g = mtl_gb_glass1(albedo.g, light.g * k);
	albedo.b = mtl_gb_glass1(albedo.b, light.b * k);
	return albedo;
}

/*
 * TASK450: a shot glass mirrors less (TASK449's marks). A crack is a
 * broken edge, which mirrors nothing: the mirror's picture is cut along
 * it. The dead spot is glass crazed fine, which keeps MTL_GB_GLASS_DEAD of
 * its mirror. mtl_gb_glass_broken: how much of its mirror a place under a
 * mark has lost, 0 to 1. mtl_gb_glass_whole: what is left of the mirror
 * after a mark, of what was left before it (had; the raster's 1), much of
 * the mark being there (its shape and its fading). The mark writes that
 * into the alpha of the pixel's light, where a pixel of the glass has no
 * wall's tilt, and the glass's pass takes its mirror times it
 * (rm_rtdir_glass_trace).
 */
#define MTL_GB_GLASS_DEAD 0.3f

static inline float
mtl_gb_glass_broken(float dead, float crack)
{
	dead = (dead > 0.0f) ? ((dead < 1.0f) ? dead : 1.0f) : 0.0f;
	crack = (crack > 0.0f) ? ((crack < 1.0f) ? crack : 1.0f) : 0.0f;
	dead *= 1.0f - MTL_GB_GLASS_DEAD;
	return (crack > dead) ? crack : dead;
}

static inline float
mtl_gb_glass_whole(float had, float broken, float much)
{
	had = (had < 1.0f) ? ((had > 0.0f) ? had : 0.0f) : 1.0f;
	broken = (broken > 0.0f) ? ((broken < 1.0f) ? broken : 1.0f) : 0.0f;
	much = (much > 0.0f) ? ((much < 1.0f) ? much : 1.0f) : 0.0f;
	return had * (1.0f - broken * much);
}

#endif
