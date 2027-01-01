/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The arithmetic of a skin's detail up close (TASK437, docs/runbook/TASK437.md),
 * shared by the shaders (rm_gbuf.metal, rm_shaders.metal) and the host test
 * (tests/metal/rm_skin_test.c). A skin has one texel for many pixels on the
 * weapon in the hand. Beside it the program keeps, for each texel, the
 * darkest and the lightest colour among its neighbours (rm_skin_make). Where
 * the two differ much there is a border in the painting: the pixel takes the
 * one or the other, by which of them the filtered colour is nearer to, so the
 * border is a smooth line a pixel and a half wide and no stair of texels
 * (mtl_skin_edge, mtl_skin_step). Where they differ little the colour stays.
 * Grey, light texels are bare metal (mtl_skin_metal): it gets a fine grain
 * and shines; paint and grip get a coarser one and do not. The grain
 * (mtl_skin_grain) is the program's own noise, with no direction, so a seam
 * of the skin's parts does not show in it. Plain C99 and Metal alike.
 *
 * =======================================================================
 */

#ifndef MTL_SKIN_MATH_H
#define MTL_SKIN_MATH_H

/* the largest r_skin_detail that counts */
#define MTL_SKIN_MAX 2.0f
/* the distance of the darkest and the lightest colour (0 to 1 a channel) under which nothing is redrawn, and from which the whole border is */
#define MTL_SKIN_EDGE_LO 0.10f
#define MTL_SKIN_EDGE_HI 0.26f
/* a border's width in pixels */
#define MTL_SKIN_EDGE_PIXELS 1.5f
/* the share of the light that comes from everywhere, and the limits of what a slope makes of a texel */
#define MTL_SKIN_AMBIENT 0.45f
#define MTL_SKIN_RATIO_MIN 0.45f
#define MTL_SKIN_RATIO_MAX 1.9f
/* bare metal's highlight: how narrow, and how much of the texel it adds at the most */
#define MTL_SKIN_SHINE_POWER 28.0f
#define MTL_SKIN_SHINE 2.2f
/* grains to a texel: bare metal's and the coarse one of paint and grip; a grain smaller than this many pixels is left out */
#define MTL_SKIN_GRAIN_FINE 9.0f
#define MTL_SKIN_GRAIN_COARSE 3.0f
#define MTL_SKIN_GRAIN_PIXELS 2.5f
/* the height of the painting's relief from black to white, in texels, and how much a grain's height changes the colour */
#define MTL_SKIN_RELIEF 1.5f
#define MTL_SKIN_GRAIN_COLOUR 1.2f

/* x between 0 and 1; not a number is 0 */
static inline float
mtl_skin_sat(float x)
{
	return (x > 0.0f) ? ((x < 1.0f) ? x : 1.0f) : 0.0f;
}

static inline float
mtl_skin_smooth(float a, float b, float x)
{
	const float t = mtl_skin_sat((x - a) / (b - a));

	return t * t * (3.0f - 2.0f * t);
}

/* how much of a border is redrawn where the two colours are this far apart, at this r_skin_detail */
static inline float
mtl_skin_edge(float contrast, float strength)
{
	return mtl_skin_smooth(MTL_SKIN_EDGE_LO, MTL_SKIN_EDGE_HI, contrast) * mtl_skin_sat(strength);
}

/*
 * t is where the filtered colour lies from the darkest (0) to the lightest
 * (1), fw how much t changes over a pixel, s mtl_skin_edge. The new t: the
 * middle stays where it is, and the change from the one colour to the other
 * takes MTL_SKIN_EDGE_PIXELS pixels, never less.
 */
static inline float
mtl_skin_step(float t, float fw, float s)
{
	const float w = ((fw > 0.0005f) ? fw : 0.0005f) * MTL_SKIN_EDGE_PIXELS;

	return t + (mtl_skin_sat((t - 0.5f) / w + 0.5f) - t) * s;
}

/* how bare the metal of a colour is: 1 grey and light, 0 coloured (paint, rust, a lit part) or dark (grip, a gap) */
static inline float
mtl_skin_metal(float r, float g, float b)
{
	const float mx = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
	const float mn = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
	const float sat = (mx > 0.0f) ? (mx - mn) / mx : 0.0f;

	return (1.0f - mtl_skin_smooth(0.14f, 0.34f, sat)) * mtl_skin_smooth(0.14f, 0.34f, mx);
}

/* a number from 0 to 1 for a corner of the grain's grid */
static inline float
mtl_skin_hash(int x, int y)
{
	unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u;

	h = (h ^ (h >> 13)) * 1274126177u;
	return (float)((h ^ (h >> 16)) & 0xffffu) * (1.0f / 65535.0f);
}

/* smooth noise from -0.5 to 0.5 at a place that is not negative, one grain to a unit */
static inline float
mtl_skin_noise(float x, float y)
{
	const int ix = (int)x, iy = (int)y;
	float fx = x - (float)ix, fy = y - (float)iy;
	const float a = mtl_skin_hash(ix, iy), b = mtl_skin_hash(ix + 1, iy);
	const float c = mtl_skin_hash(ix, iy + 1), d = mtl_skin_hash(ix + 1, iy + 1);

	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy - 0.5f;
}

/* how much of a grain of `grains` to a texel is left where a texel is px pixels wide: none under MTL_SKIN_GRAIN_PIXELS a grain */
static inline float
mtl_skin_fade(float px, float grains)
{
	return mtl_skin_smooth(MTL_SKIN_GRAIN_PIXELS, 2.0f * MTL_SKIN_GRAIN_PIXELS, px / grains);
}

/* the grain's height at a place, both in texels, about -0.1 to 0.1: fine on bare metal, coarse on the rest; px is a texel's width in pixels */
static inline float
mtl_skin_grain(float x, float y, float metal, float px)
{
	const float fine = mtl_skin_noise(x * MTL_SKIN_GRAIN_FINE, y * MTL_SKIN_GRAIN_FINE) * mtl_skin_fade(px, MTL_SKIN_GRAIN_FINE);
	const float coarse = mtl_skin_noise(x * MTL_SKIN_GRAIN_COARSE + 57.0f, y * MTL_SKIN_GRAIN_COARSE + 113.0f) *
		mtl_skin_fade(px, MTL_SKIN_GRAIN_COARSE);

	return 0.2f * coarse * (1.0f - 0.6f * metal) + 0.07f * fine * (0.35f + 0.65f * metal);
}

/* what a slope makes of a texel: the light on the tilted place (lit) over that on the smooth one (flat), each 0 to 1 */
static inline float
mtl_skin_ratio(float flat, float lit)
{
	const float r = (MTL_SKIN_AMBIENT + (1.0f - MTL_SKIN_AMBIENT) * mtl_skin_sat(lit)) /
		(MTL_SKIN_AMBIENT + (1.0f - MTL_SKIN_AMBIENT) * mtl_skin_sat(flat));

	return (r > MTL_SKIN_RATIO_MIN) ? ((r < MTL_SKIN_RATIO_MAX) ? r : MTL_SKIN_RATIO_MAX) : MTL_SKIN_RATIO_MIN;
}

/* the share of its own colour that a highlight adds to a texel: ndh the tilted place toward the half-way direction, 0 to 1 */
static inline float
mtl_skin_shine(float ndh, float metal, float strength)
{
	float p = mtl_skin_sat(ndh), q;

	p = p * p;             /* ^2 */
	q = p * p;             /* ^4 */
	q = q * q * q;         /* ^12 */
	q = q * q * p * p;     /* ^28, MTL_SKIN_SHINE_POWER */
	return MTL_SKIN_SHINE * q * mtl_skin_sat(metal) * mtl_skin_sat(strength);
}

#ifdef __METAL_VERSION__
/* rmb_alias_draw_t's skin */
struct rm_skin_u
{
	float4 light;       /* to the light, in the model's space, unit length */
	float4 eye;         /* to the eye from the model's origin, in the model's space */
	float4 k;           /* x: r_skin_detail, at most MTL_SKIN_MAX */
};

static_assert(sizeof(rm_skin_u) == 48, "rmb_alias_draw_t's skin, 48 bytes");

/* the colour c between its neighbours' darkest and lightest, with the border between the two redrawn (mtl_skin_step) */
static float3
rm_skin_colour(float3 c, float3 lo, float3 hi, float strength)
{
	const float3 d = hi - lo;
	const float dd = dot(d, d);
	const float t = (dd > 1.0e-5f) ? dot(c - lo, d) / dd : 0.5f;

	return c + d * (mtl_skin_step(t, fwidth(t), mtl_skin_edge(sqrt(dd), strength)) - t);
}
#endif

#endif
