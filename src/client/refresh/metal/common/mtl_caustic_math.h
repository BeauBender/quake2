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
 * Light ripples on what lies under water (r_rt_caustics, TASK440,
 * docs/runbook/TASK440.md): the arithmetic that rm_rtcaustic.metal, the
 * renderer and tests/metal/rm_caustic_test.c share. The pattern is no
 * picture: the surface is a few waves, each of them bends the light that
 * falls through it, and a place under it is as bright as the patch of the
 * surface that its light comes through is larger than the patch it lands
 * on. So the mean of the pattern is 1: the lines take their light from the
 * floor between them. Plain C99 and Metal Shading Language alike.
 *
 * =======================================================================
 */

#ifndef MTL_CAUSTIC_MATH_H
#define MTL_CAUSTIC_MATH_H

#include "mtl_shader_math.h"   /* MTL_SQRT */
#include "mtl_rtt_math.h"      /* mtl_rtt_finite: a test for a number that relaxed math keeps */

#ifdef __METAL_VERSION__
#define MTL_CTC_SIN sin
#define MTL_CTC_COS cos
#define MTL_CTC_EXP exp
#define MTL_CTC_FLOOR floor
#define MTL_CTC_TABLE constant
#else
#include <math.h>
#define MTL_CTC_SIN sinf
#define MTL_CTC_COS cosf
#define MTL_CTC_EXP expf
#define MTL_CTC_FLOOR floorf
#define MTL_CTC_TABLE static const
#endif

#define MTL_CTC_TAU 6.2831853f

/* the pattern is the same again after this many units on each axis, and after this many seconds */
#define MTL_CTC_PERIOD 2048.0f
#define MTL_CTC_LOOP 1024.0f

/* the strength of r_rt_caustics, at most */
#define MTL_CTC_MOST 2.0f

/* how strongly the waves gather the light, at most: from about 0.8 on the lines close to a hard net */
#define MTL_CTC_FOCUS 0.78f

/* the depth in units at which the waves have half of that: at the surface the light is not gathered yet */
#define MTL_CTC_NEAR 9.0f

/* the depth at which deep water has left 37 % of the contrast, and the depth where nothing of it is left */
#define MTL_CTC_DEEP 320.0f
#define MTL_CTC_END 900.0f

/* a line is at most this much brighter than the even floor */
#define MTL_CTC_CAP 6.0f

/* what that and the last step's error take of the pattern's mean, measured: this times the square of the gathering, given back */
#define MTL_CTC_MEAN 0.030f

/* the most that a floor as bright as the picture can show gives way for its lines */
#define MTL_CTC_GIVE 0.42f

/* the steps that look for the place on the surface whose light lands here */
#define MTL_CTC_STEPS 4

/* the index of refraction of water */
#define MTL_CTC_INDEX 1.333f

/*
 * A pixel that covers this many units of the floor still shows the lines
 * whole; one that covers the second number shows the even light: lines
 * thinner than a pixel would flicker
 */
#define MTL_CTC_SHARP 1.5f
#define MTL_CTC_BLUR 9.0f

/* what an emissive face (a lit panel, as wide as it is) leaves of the contrast that a lamp's point of light has */
#define MTL_CTC_PANEL 0.6f

/* the units a second that a flowing picture moves (rm_flow_scroll: 64 texels in 2 seconds) */
#define MTL_CTC_FLOW 32.0f

/*
 * The waves: how often each fits into MTL_CTC_PERIOD along x and y and
 * into MTL_CTC_LOOP seconds, all of them whole numbers, so that the
 * pattern comes round without a jump; its share of the gathering; and where
 * it begins, in turns. The stock water's warp is a wave of 50 units that
 * takes 2 pi seconds (the sine of an eighth of the place plus the time):
 * the waves here are 23 to 78 units long and go by that clock, a longer
 * one slower for its length, as on real water.
 */
#define MTL_CTC_WAVES 8

typedef struct
{
	float mx, my, mt;
	float share, turn;
} mtl_ctc_wave_t;

MTL_CTC_TABLE mtl_ctc_wave_t mtl_ctc_waves[MTL_CTC_WAVES] = {
	{ 40.0f, 10.0f, 163.0f, 0.45f, 0.00f },
	{ 9.0f, 40.0f, 167.0f, 0.45f, 0.16f },
	{ -27.0f, 20.0f, 148.0f, 0.40f, 0.32f },
	{ -39.0f, -25.0f, 174.0f, 0.40f, 0.48f },
	{ 10.0f, -54.0f, 189.0f, 0.35f, 0.64f },
	{ 59.0f, -39.0f, 214.0f, 0.30f, 0.80f },
	{ -8.0f, 25.0f, 130.0f, 0.35f, 0.40f },
	{ -89.0f, 4.0f, 240.0f, 0.20f, 0.08f }
};

static inline float
mtl_ctc_01(float v)
{
	return !(v > 0.0f) ? 0.0f : ((v < 1.0f) ? v : 1.0f);
}

/* r_rt_caustics as the renderer takes it: a strength, 0 for none, a negative one and no number */
static inline float
mtl_ctc_strength(float v)
{
	return (!mtl_rtt_finite(v) || !(v > 0.0f)) ? 0.0f : ((v < MTL_CTC_MOST) ? v : MTL_CTC_MOST);
}

/* the view's time in the pattern's loop: 0 to MTL_CTC_LOOP; 0 for no number */
static inline float
mtl_ctc_time(float t)
{
	return mtl_rtt_finite(t) ? t - MTL_CTC_LOOP * MTL_CTC_FLOOR(t / MTL_CTC_LOOP) : 0.0f;
}

/*
 * How strongly the waves gather the light depth units under the surface:
 * nothing at the surface, half of MTL_CTC_FOCUS at MTL_CTC_NEAR. Nothing
 * for a place that is not under it.
 */
static inline float
mtl_ctc_focus(float depth)
{
	return (depth > 0.0f) ? MTL_CTC_FOCUS * depth / (depth + MTL_CTC_NEAR) : 0.0f;
}

/* what the depth leaves of the contrast: less the deeper, nothing from MTL_CTC_END on */
static inline float
mtl_ctc_fade(float depth)
{
	return (depth > 0.0f) ? MTL_CTC_EXP(-depth / MTL_CTC_DEEP) * mtl_ctc_01(2.0f - 2.0f * depth / MTL_CTC_END) : 0.0f;
}

/* what the size of a pixel on the floor, in units, leaves of it: all of it up to MTL_CTC_SHARP, nothing from MTL_CTC_BLUR on and for no number */
static inline float
mtl_ctc_far(float size)
{
	const float k = (size >= 0.0f) ? mtl_ctc_01((MTL_CTC_BLUR - size) / (MTL_CTC_BLUR - MTL_CTC_SHARP)) : 0.0f;

	return k * k * (3.0f - 2.0f * k);
}

/*
 * How far aside, for a unit of depth, light falls under the surface whose
 * way in the air is aside from straight down by the sine s: Snell's. The
 * steepest way under water is 49 degrees from straight down.
 */
static inline float
mtl_ctc_lean(float s)
{
	const float w = mtl_ctc_01(s) / MTL_CTC_INDEX;

	return w / MTL_SQRT(1.0f - w * w);
}

/*
 * The light at the place (x, y), counted on the surface, at the time t
 * (mtl_ctc_time), gathered by focus (mtl_ctc_focus): 1 for the even light.
 * The place q on the surface whose light lands at the place is found in
 * MTL_CTC_STEPS steps; how much the waves narrow a patch there is the
 * determinant of the landing's change by q, and the light is its inverse,
 * held under MTL_CTC_CAP softly. 1 for a value that is not a number.
 */
static inline float
mtl_ctc_pattern(float x, float y, float t, float focus)
{
	float qx = x, qy = y, det = 1.0f, l;
	int i, k;

	if (!mtl_rtt_finite(x) || !mtl_rtt_finite(y) || !mtl_rtt_finite(t) || !mtl_rtt_finite(focus) || !(focus > 0.0f))
	{
		return 1.0f;
	}

	for (k = 0; k <= MTL_CTC_STEPS; k++)
	{
		float gx = 0.0f, gy = 0.0f, xx = 0.0f, xy = 0.0f, yy = 0.0f;

		for (i = 0; i < MTL_CTC_WAVES; i++)
		{
			const mtl_ctc_wave_t w = mtl_ctc_waves[i];
			const float len = MTL_SQRT(w.mx * w.mx + w.my * w.my);
			const float ux = w.mx / len, uy = w.my / len;
			const float turns = (qx * w.mx + qy * w.my) / MTL_CTC_PERIOD + t * w.mt / MTL_CTC_LOOP + w.turn;
			const float a = MTL_CTC_TAU * (turns - MTL_CTC_FLOOR(turns));
			const float s = focus * w.share * MTL_CTC_SIN(a);
			const float c = focus * w.share * MTL_CTC_COS(a) * (MTL_CTC_PERIOD / (MTL_CTC_TAU * len));

			gx += c * ux;
			gy += c * uy;
			xx += s * ux * ux;
			xy += s * ux * uy;
			yy += s * uy * uy;
		}

		det = (1.0f + xx) * (1.0f + yy) - xy * xy;
		qx = (k < MTL_CTC_STEPS) ? x + gx : qx;
		qy = (k < MTL_CTC_STEPS) ? y + gy : qy;
	}

	l = MTL_SQRT((1.0f + 1.0f / (MTL_CTC_CAP * MTL_CTC_CAP)) / (det * det + 1.0f / (MTL_CTC_CAP * MTL_CTC_CAP)));
	return l * (1.0f + MTL_CTC_MEAN * focus * focus);
}

/*
 * The factor of a light whose way to a place under water crosses the
 * surface where the pattern is this: 1 for no contrast and for what is no
 * number, never below 0.
 */
static inline float
mtl_ctc_factor(float pattern, float contrast)
{
	const float f = 1.0f + contrast * (pattern - 1.0f);

	return !mtl_rtt_finite(f) ? 1.0f : ((f > 0.0f) ? f : 0.0f);
}

/* the contrast of one light's lines: the setting's strength, what the kind of light leaves, the depth and the size of a pixel */
static inline float
mtl_ctc_contrast(float depth, float size, float strength, float rest)
{
	return strength * rest * mtl_ctc_fade(depth) * mtl_ctc_far(size);
}

/*
 * What a floor that is as bright as the picture can show gives way, so that
 * its lines can be seen: lit is its strongest channel, top the most that a
 * channel can be, contrast that of the lines on it. Without lines it is 1,
 * and it is next to 1 for a floor that is not near the top.
 */
static inline float
mtl_ctc_room(float lit, float top, float contrast)
{
	const float r = (top > 0.0f) ? mtl_ctc_01(lit / top) : 0.0f;

	return 1.0f - MTL_CTC_GIVE * r * r * mtl_ctc_01(contrast);
}

/* what the table of the map's triangles says of one: no face whose light ripples, the top of still water, the top of flowing water */
#define MTL_CTC_NONE 0u
#define MTL_CTC_STILL 1u
#define MTL_CTC_FLOWS 2u

/*
 * The word of a water face: nz its normal's upward part, below what the
 * map says is right under it (1 water, 0 anything else: slime, lava, air,
 * a wall), above 1 where a liquid or a wall is right over it. Only the
 * level top of water counts, seen from either side: a fall, the lower side
 * of a body of water, slime and lava do not. fx and fy are where its
 * picture flows to, 0 and 0 for still water.
 */
static inline unsigned
mtl_ctc_word(float nz, int below, int above, float fx, float fy)
{
	const float l = MTL_SQRT(fx * fx + fy * fy);
	const float z = (nz < 0.0f) ? -nz : nz;

	if (!(z > 0.7f) || !below || above)
	{
		return MTL_CTC_NONE;
	}

	if (!mtl_rtt_finite(l) || !(l > 0.0f))
	{
		return MTL_CTC_STILL;
	}

	return MTL_CTC_FLOWS | ((unsigned)((fx / l + 1.0f) * 2047.0f + 0.5f) << 4) | ((unsigned)((fy / l + 1.0f) * 2047.0f + 0.5f) << 16);
}

/* one part of the way a word's water flows, -1 to 1: part 0 along x, part 1 along y; 0 for still water */
static inline float
mtl_ctc_flow(unsigned word, int part)
{
	return ((word & 15u) != MTL_CTC_FLOWS) ? 0.0f : (float)((word >> (part ? 16 : 4)) & 4095u) / 2047.0f - 1.0f;
}

/* mtl_ctc_view_t.high where water may be at any height */
#define MTL_CTC_ANYWHERE 1.0e9f

/* rm_rtcaustic.metal's view, beside the direct light's own */
typedef struct
{
	float time;         /* mtl_ctc_time */
	float strength;     /* mtl_ctc_strength, above 0 */
	float pixel;        /* what a pixel covers at one unit of distance */
	float high;         /* the highest water of the map: nothing above it is under any */
	float unit;         /* the lights' sum over what the traced light's picture holds (the back end's: TASK433's head room) */
	float top;          /* the most that a channel of the shown light is (the back end's) */
	float pad[2];
} mtl_ctc_view_t;

#endif /* MTL_CAUSTIC_MATH_H */
