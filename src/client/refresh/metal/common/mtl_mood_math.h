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
 * The mood of the Ray traced look (r_rt_mood, TASK446,
 * docs/runbook/TASK446.md): what a lamp or a fire does not reach is cold,
 * low in colour and dark, and still read as shapes. Shared by the pass
 * over the finished view (rm_fragment_mood in rm_shaders.metal), the light
 * of the Ray traced look (rm_rtdirscene.c, rm_rtlive.metal, rm_rtair.metal)
 * and the host test (tests/metal/rm_mood_test.c); plain C that the Metal
 * shading language compiles too.
 *
 * WIP: the numbers are tried through mtl_mood_t while the look is chosen.
 *
 * =======================================================================
 */

#ifndef MTL_MOOD_MATH_H
#define MTL_MOOD_MATH_H

/* the numbers of the pass over the finished view */
typedef struct
{
	float fade_lit;     /* how far a weakly coloured pixel goes to its grey where the view is bright */
	float fade_dark;    /* and where it is dark */
	float sat_lo;       /* (max - min) / max: up to here a pixel is weakly coloured */
	float sat_hi;       /* from here on it keeps itself */
	float chroma_lo;    /* max - min: up to here a pixel has too little colour to keep */
	float chroma_hi;
	float dark_end;     /* the brightness from which nothing counts as dark */
	float night;        /* how far the dark is weighed as the eye weighs it at night: red falls, blue-green stays */
	float cold[3];      /* the colour of the dark's grey, of brightness 1 */
	float contrast;     /* the slope added about pivot, 0: none */
	float pivot;
	float pad[3];
} mtl_mood_t;

#ifdef __METAL_VERSION__
static_assert(sizeof(mtl_mood_t) == 64, "mtl_mood_t's 64 bytes");
#else
_Static_assert(sizeof(mtl_mood_t) == 64, "mtl_mood_t's 64 bytes");
#endif

typedef struct
{
	float r, g, b;
} mtl_mood_rgb_t;

/* 0 up to lo, 1 from hi on, smooth between; 0 for a value that is not a number */
static inline float
mtl_mood_step(float lo, float hi, float v)
{
	float t;

	if (!(v > lo))
	{
		return 0.0f;
	}

	if (!(v < hi))
	{
		return 1.0f;
	}

	t = (v - lo) / (hi - lo);
	return t * t * (3.0f - 2.0f * t);
}

/* the brightness of a colour as the eye has it by day */
static inline float
mtl_mood_luma(float r, float g, float b)
{
	return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

/* and by night: red counts for little, blue-green for most */
static inline float
mtl_mood_night(float r, float g, float b)
{
	return 0.06f * r + 0.58f * g + 0.36f * b;
}

/*
 * How much of itself a pixel keeps, 0 to 1: a strongly coloured one (a red
 * lamp, lava, blood, a display, a flame) all of it, a weakly coloured one
 * (a brown wall, a grey floor, skin in the dark) none.
 */
static inline float
mtl_mood_keep(float r, float g, float b, const mtl_mood_t k)
{
	const float mx = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
	const float mn = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);

	if (!(mx > 0.0f))
	{
		return 0.0f;
	}

	return mtl_mood_step(k.sat_lo, k.sat_hi, (mx - mn) / mx) * mtl_mood_step(k.chroma_lo, k.chroma_hi, mx - mn);
}

/* the pixel (r, g, b) of the finished view, as it is encoded for the display, with the mood */
static inline mtl_mood_rgb_t
mtl_mood_grade(float r, float g, float b, const mtl_mood_t k)
{
	const float y = mtl_mood_luma(r, g, b);
	const float dark = 1.0f - mtl_mood_step(0.0f, k.dark_end, y);
	const float t = 1.0f - mtl_mood_keep(r, g, b, k);
	const float fade = (k.fade_lit + (k.fade_dark - k.fade_lit) * dark) * t;
	float n = y + (mtl_mood_night(r, g, b) - y) * k.night * dark;
	mtl_mood_rgb_t o;

	/* the slope about the pivot: 0 stays 0 and 1 stays 1, and no dark value falls to 0 */
	n += k.contrast * 4.0f * (n - k.pivot) * n * (1.0f - ((n < 1.0f) ? n : 1.0f));

	o.r = r + (n * (1.0f + (k.cold[0] - 1.0f) * dark) - r) * fade;
	o.g = g + (n * (1.0f + (k.cold[1] - 1.0f) * dark) - g) * fade;
	o.b = b + (n * (1.0f + (k.cold[2] - 1.0f) * dark) - b) * fade;
	return o;
}

/*
 * A light's colour with its warmth taken out by the share k: toward a
 * cold white of the same brightness. k 0 gives the colour itself.
 */
static inline mtl_mood_rgb_t
mtl_mood_light(float r, float g, float b, float k)
{
	const float y = mtl_mood_luma(r, g, b);
	mtl_mood_rgb_t o;

	o.r = r + (y * 0.84f - r) * k;
	o.g = g + (y * 1.00f - g) * k;
	o.b = b + (y * 1.47f - b) * k;
	return o;
}

#endif
