/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The arithmetic of a skin's detail up close (TASK437, docs/runbook/TASK437.md),
 * for the shaders and tests/metal/rm_skin_test.c: plain C99 and Metal alike.
 *
 * =======================================================================
 */

#ifndef MTL_SKIN_MATH_H
#define MTL_SKIN_MATH_H

#define MTL_SKIN_MAX 2.0f            /* the largest r_skin_detail that counts */
#define MTL_SKIN_EDGE_LO 0.12f       /* the darkest and the lightest colour this far apart (0 to 1 a channel): no border */
#define MTL_SKIN_EDGE_HI 0.5f        /* and this far apart: a whole one */
#define MTL_SKIN_GAIN 3.0f           /* how many times steeper a whole border is at r_skin_detail 1 */
#define MTL_SKIN_EDGE_PIXELS 1.5f    /* a border's least width in pixels */
#define MTL_SKIN_AMBIENT 0.45f       /* the share of the light that comes from everywhere */
#define MTL_SKIN_RATIO_MIN 0.45f     /* the limits of what a slope makes of a texel */
#define MTL_SKIN_RATIO_MAX 1.9f
#define MTL_SKIN_SHINE 2.2f          /* how much of the texel bare metal's highlight adds at the most */
#define MTL_SKIN_GRAIN_FINE 6.0f     /* grains to a texel: bare metal's, and the coarse one of paint and grip */
#define MTL_SKIN_GRAIN_COARSE 3.0f
#define MTL_SKIN_GRAIN_PIXELS 2.5f   /* a grain smaller than this many pixels is left out */
#define MTL_SKIN_RELIEF 1.5f         /* the height of the painting's relief from black to white, in texels */
#define MTL_SKIN_GRAIN_COLOUR 0.9f   /* how much a grain's height changes the colour */
#define MTL_SKIN_SOFT_GRAIN 0.8f     /* the share of the grain that skin and cloth lose (TASK460) */
#define MTL_SKIN_SOFT_RELIEF 1.0f    /* and of the relief's height: all of it, as of the steeper borders (rm_skin_colour) */
#define MTL_SKIN_EVEN_LO 2.25f       /* a texel not much longer than wide on the screen (up to 1.64 times: 1.64 + 1 / 1.64) keeps all of its grain */
#define MTL_SKIN_EVEN_HI 4.25f       /* and one four times as long (4 + 1/4) none: drawn out so a grain is streaks */
#define MTL_SKIN_FACING_LO 0.2f      /* a place seen this much from the side (its normal on the line to the eye) has no relief and no steeper border: what is taken from pixel to pixel is stairs there */
#define MTL_SKIN_FACING_HI 0.5f      /* and from here on all of it */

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

/* how much of a border there is where the two colours are this far apart, times r_skin_detail */
static inline float
mtl_skin_edge(float contrast, float strength)
{
	const float k = (strength > 0.0f) ? ((strength < MTL_SKIN_MAX) ? strength : MTL_SKIN_MAX) : 0.0f;

	return mtl_skin_smooth(MTL_SKIN_EDGE_LO, MTL_SKIN_EDGE_HI, contrast) * k;
}

/* t is where the colour lies from the darkest (0) to the lightest (1), fw its change over a pixel, s mtl_skin_edge: the middle stays, the change gets steeper, never under MTL_SKIN_EDGE_PIXELS pixels */
static inline float
mtl_skin_step(float t, float fw, float s)
{
	const float most = 1.0f / (((fw > 0.0005f) ? fw : 0.0005f) * MTL_SKIN_EDGE_PIXELS);
	float g = 1.0f + (MTL_SKIN_GAIN - 1.0f) * s;

	g = (g < most) ? g : most;
	return (g > 1.0f) ? mtl_skin_sat((t - 0.5f) * g + 0.5f) : t;
}

/* the share kept of what a colour holds beside the line from the darkest to the lightest, when the place on it goes from t to t2: all of it where nothing moves, none at either end, so that no hue of its own is left in a dark or a light place */
static inline float
mtl_skin_keep(float t, float t2)
{
	return (t2 < t) ? t2 / t : ((t2 > t) ? (1.0f - t2) / (1.0f - t) : 1.0f);
}

/* the strength that a glow picture's borders take: 1.3 times steeper at 1, so that a thin lit line stays thin and a gap narrow */
static inline float
mtl_skin_glow(float strength)
{
	return 0.15f * strength;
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

/* TASK460: what a row's boxes say of a place, lo's alpha from 0 to 1 (rm_skin_box_t's over 255): how much of it is skin or cloth, all at 0 and none from 0.4 on */
static inline float
mtl_skin_soft(float what)
{
	return 1.0f - mtl_skin_sat(what * 2.5f);
}

/* and how much of bare metal's fine grain and highlight its colour may give it: none up to a dull thing's half, all from 0.9 on, which is every place of a picture with no box */
static inline float
mtl_skin_bare(float what)
{
	return mtl_skin_sat((what - 0.5f) * 2.5f);
}

/* TASK460: the share of the relief and of the steeper borders kept at a place by how it faces the eye, ndv its normal on the line to the eye, from either side */
static inline float
mtl_skin_facing(float ndv)
{
	return mtl_skin_smooth(MTL_SKIN_FACING_LO, MTL_SKIN_FACING_HI, (ndv < 0.0f) ? -ndv : ndv);
}

/* TASK460: the share of the grain kept where a texel is drawn out on the screen: a the sum of the squares of its two sides, det the area between them, either way round; long / short + short / long is a / det, 2 for a square */
static inline float
mtl_skin_even(float a, float det)
{
	const float d = (det < 0.0f) ? -det : det;

	return 1.0f - mtl_skin_smooth(MTL_SKIN_EVEN_LO, MTL_SKIN_EVEN_HI, a / ((d > 1.0e-12f) ? d : 1.0e-12f));
}

/* smooth noise from -0.5 to 0.5 at a place that is not negative, one grain to a unit, from a number for each corner of its grid */
static inline float
mtl_skin_noise(float x, float y)
{
	const int ix = (int)x, iy = (int)y;
	float fx = x - (float)ix, fy = y - (float)iy, v[4];
	int i;

	for (i = 0; i < 4; i++)
	{
		unsigned int h = (unsigned int)(ix + (i & 1)) * 374761393u + (unsigned int)(iy + (i >> 1)) * 668265263u;

		h = (h ^ (h >> 13)) * 1274126177u;
		v[i] = (float)((h ^ (h >> 16)) & 0xffffu) * (1.0f / 65535.0f);
	}

	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	return v[0] + (v[1] - v[0]) * fx + (v[2] - v[0]) * fy + (v[0] - v[1] - v[2] + v[3]) * fx * fy - 0.5f;
}

/* the grain's height at a place, both in texels, about -0.1 to 0.1: fine on bare metal, coarse on the rest; px is a texel's width in pixels */
static inline float
mtl_skin_grain(float x, float y, float metal, float px)
{
	const float fine = mtl_skin_noise(x * MTL_SKIN_GRAIN_FINE, y * MTL_SKIN_GRAIN_FINE) *
		mtl_skin_smooth(MTL_SKIN_GRAIN_PIXELS * MTL_SKIN_GRAIN_FINE, 2.0f * MTL_SKIN_GRAIN_PIXELS * MTL_SKIN_GRAIN_FINE, px);
	const float coarse = mtl_skin_noise(x * MTL_SKIN_GRAIN_COARSE + 57.0f, y * MTL_SKIN_GRAIN_COARSE + 113.0f) *
		mtl_skin_smooth(MTL_SKIN_GRAIN_PIXELS * MTL_SKIN_GRAIN_COARSE, 2.0f * MTL_SKIN_GRAIN_PIXELS * MTL_SKIN_GRAIN_COARSE, px);

	/* each weight one constant: relaxed math folds a product of two into an instruction marked fast (check-ref-metal, n) */
	return coarse * (0.16f - 0.096f * metal) + fine * (0.021f + 0.039f * metal);
}

/* what a slope makes of a texel: the light on the tilted place (lit) over that on the smooth one (flat), each 0 to 1 */
static inline float
mtl_skin_ratio(float flat, float lit)
{
	const float r = (MTL_SKIN_AMBIENT + (1.0f - MTL_SKIN_AMBIENT) * mtl_skin_sat(lit)) /
		(MTL_SKIN_AMBIENT + (1.0f - MTL_SKIN_AMBIENT) * mtl_skin_sat(flat));

	return (r > MTL_SKIN_RATIO_MIN) ? ((r < MTL_SKIN_RATIO_MAX) ? r : MTL_SKIN_RATIO_MAX) : MTL_SKIN_RATIO_MIN;
}

/* the share of its own colour that a highlight adds to a texel: ndh the tilted place toward the half-way direction, to the power 28 */
static inline float
mtl_skin_shine(float ndh, float metal, float strength)
{
	float p = mtl_skin_sat(ndh), q;

	p = p * p;
	q = p * p;
	q = q * q * q;
	q = q * q * p * p;
	return MTL_SKIN_SHINE * q * mtl_skin_sat(metal) * mtl_skin_sat(strength);
}

#ifdef __METAL_VERSION__
/* rmb_alias_draw_t's skin */
struct rm_skin_u
{
	float4 light;       /* to the light, in the model's space, unit length; w: the row's share of the relief's slopes */
	float4 eye;         /* to the eye from the model's origin, in the model's space */
	float4 k;           /* x: r_skin_detail, at most MTL_SKIN_MAX; y: the row's share of the grain; z: 1 when the grain fades where a texel is drawn out, and the relief and the steeper borders where a place is seen from the side; w: the row's share of the highlight */
};

static_assert(sizeof(rm_skin_u) == 48, "rmb_alias_draw_t's skin, 48 bytes");

/* t at uv smoothed over four by four texels: a cubic B-spline in four taps of a sampler that is linear */
static float4
rm_skin_smooth(texture2d<float> t, sampler s, float2 uv)
{
	const float2 size = float2(float(t.get_width()), float(t.get_height())), p = uv * size - 0.5f, i = floor(p), f = p - i;
	const float2 w0 = (1.0f - f) * (1.0f - f) * (1.0f - f) / 6.0f, w1 = (4.0f - 6.0f * f * f + 3.0f * f * f * f) / 6.0f;
	const float2 w3 = f * f * f / 6.0f, g0 = w0 + w1, g1 = 1.0f - g0;
	const float2 h0 = (i - 0.5f + w1 / g0) / size, h1 = (i + 1.5f + w3 / g1) / size;

	return g0.y * (g0.x * t.sample(s, h0) + g1.x * t.sample(s, float2(h1.x, h0.y))) +
		g1.y * (g0.x * t.sample(s, float2(h0.x, h1.y)) + g1.x * t.sample(s, h1));
}

/* the colour c of a picture at uv, kept between its neighbours' darkest (lo) and lightest (hi), which holds the atlas's ground out of it, the change between the two made steeper; own is the share kept of what c holds beside the line between the two (none for a glow picture, whose colour under no alpha is not seen); the alpha is the relief's height, and what gets what the row's boxes say the place is (mtl_skin_soft, mtl_skin_bare) */
static float4
rm_skin_colour(float3 c, texture2d<float> lo, texture2d<float> hi, sampler s, float2 uv, float strength, float own, float &what)
{
	const float4 h = rm_skin_smooth(hi, s, uv), ls = rm_skin_smooth(lo, s, uv);
	const float3 l = min(ls.rgb, h.rgb), d = h.rgb - l, x = clamp(c, l, h.rgb);
	const float dd = dot(d, d);
	const float t = (dd > 1.0e-5f) ? dot(x - l, d) / dd : 0.5f;

	/* TASK460: skin has no steeper borders: a hand's pieces lie side by side in its picture, and a pixel on the edge of one took the colour of the next, a dotted line across an arm */
	const float t2 = mtl_skin_step(t, fwidth(t), mtl_skin_edge(sqrt(dd), strength * (1.0f - mtl_skin_soft(ls.a))));

	what = ls.a;

	return float4(l + d * t2 + (x - l - d * t) * (own * mtl_skin_keep(t, t2)), h.a);
}
#endif

#endif
