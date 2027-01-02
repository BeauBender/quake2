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
 *
 * =======================================================================
 *
 * The arithmetic of the light seen in the air (r_rt_air, TASK426) that
 * rm_rtair.metal, the back end (rmb_rtair.m) and tests/metal/rm_rtair_test.c
 * share: how much of a light reaches a point of the air, which way the air
 * throws it, where along a view ray it is asked, and how the sum goes over
 * the picture. Plain C99 and Metal Shading Language alike; no pointer, so
 * no address space.
 *
 * =======================================================================
 */

#ifndef MTL_RTAIR_MATH_H
#define MTL_RTAIR_MATH_H

#include "mtl_shader_math.h"   /* MTL_SQRT */
#include "mtl_rts_math.h"      /* what mtl_rtdir_math.h takes from it */
#include "mtl_rtdir_math.h"

/* the air is traced at one pixel of this many on each axis */
#define MTL_RTA_DIV 2u

/* the places asked along a view ray, each moved within its share of the ray from frame to frame */
#define MTL_RTA_STEPS 24u

/* the settings' ends; a value that is no number reads 0 (reach: its least) */
#define MTL_RTA_DENSITY_MAX 8.0f
#define MTL_RTA_STRENGTH_MAX 8.0f
#define MTL_RTA_REACH_MIN 64.0f
#define MTL_RTA_REACH_MAX 4096.0f

/* the share of the light the air scatters in one unit of length at r_rt_air_density 1 */
#define MTL_RTA_SIGMA (1.0f / 1000.0f)

/* how far forward the air throws light (Henyey and Greenstein's g): 0 is every way alike */
#define MTL_RTA_G 0.6f

/*
 * What the glow of each kind of light is worth beside its light on a
 * wall. A glowing face is a lamp that one sees, so its glow is strong and
 * close about it; a light entity is often a helper of the map's author
 * with no lamp there, so it only fills the air, and softly.
 */
#define MTL_RTA_FACE 2.5f
#define MTL_RTA_POINT 0.12f
#define MTL_RTA_SPOT 1.0f
#define MTL_RTA_SUN 42.0f

/* how far from a lamp's face its glow is down to about a third, and the most that the face counts for, in qrad3's units */
#define MTL_RTA_GLOW 80.0f
#define MTL_RTA_LAMP 380.0f

/* of a light in a place of the air, what is left out: the faint rest of many lights, an even fog without a shape */
#define MTL_RTA_BASE 0.08f

/* the most of one light in one place of the air, in the lightmap's units after the exposure */
#define MTL_RTA_MOST 6.0f

/* how far the sun's colour in the air goes from the sky's toward a warm white, so that a shaft under a red sky reads as light */
#define MTL_RTA_PALE 0.6f

/* a view ray through this much sunlit air has half of the sun's most (mtl_rta_open) */
#define MTL_RTA_OPEN 60.0f

/* the most that the sun's light in the air comes to in a picture: a yard under the sky keeps its walls and its dark corners */
#define MTL_RTA_VEIL 0.4f

/* from this far before the eye on, the sun's light in the air counts for half and more (mtl_rta_before) */
#define MTL_RTA_BEFORE 300.0f

/* of the sun's light in the air, what stays where the air lies under the open sky; within walls and a roof all of it does */
#define MTL_RTA_YARD 0.1f

/*
 * The most of the air's light that a traced pixel keeps, far past white:
 * thick air before very many lamps could pass the largest number of the
 * picture's format, and an infinity would stay in the kept picture.
 */
#define MTL_RTA_STORE 1000.0f

/* of what lies behind, the share that the brightest air hides: a little, so that it is the air that glows and not a veil */
#define MTL_RTA_HIDE 0.35f

/* the view that rm_rtair.metal reads, beside the direct light's own (rm_rtdir_view_t) */
typedef struct
{
	float prev[16];     /* the last view's world to clip coordinates, column-major */
	float vp[4];        /* the last view's rectangle in pixels */
	float sigma;        /* the density's share a unit (mtl_rta_sigma) */
	float strength;
	float reach;
	float keep;         /* the history's share of the next picture, 0 to start anew */
	float haze;         /* TASK443: how uneven the air is (mtl_dust_haze's amount), 0 for the even air */
	float time;         /* TASK443: the time its clouds are drawn at, in seconds */
	float cool;         /* TASK446: the share of its warmth that the sun's light in the air loses (mtl_mood_light), 0 without the mood */
	float pad;
} mtl_rta_view_t;

#ifdef __METAL_VERSION__
static_assert(sizeof(mtl_rta_view_t) == 112, "mtl_rta_view_t's 112 bytes");
#else
_Static_assert(sizeof(mtl_rta_view_t) == 112, "mtl_rta_view_t's 112 bytes");
#endif

/* v between lo and hi; lo for a value that is not a number */
static inline float
mtl_rta_clamp(float v, float lo, float hi)
{
	return !(v > lo) ? lo : ((v < hi) ? v : hi);
}

/* r_rt_air_density as the share scattered in one unit */
static inline float
mtl_rta_sigma(float density)
{
	return mtl_rta_clamp(density, 0.0f, MTL_RTA_DENSITY_MAX) * MTL_RTA_SIGMA;
}

/*
 * Which way the air throws light: cosang is that of the angle by which the
 * light turns (1 straight on into the eye, -1 back). The mean over every
 * direction is 1, so the setting moves light about and adds none.
 */
static inline float
mtl_rta_phase(float cosang)
{
	const float g = MTL_RTA_G;
	const float b = 1.0f + g * g - 2.0f * g * mtl_rta_clamp(cosang, -1.0f, 1.0f);

	return (1.0f - g * g) / (b * MTL_SQRT(b));
}

/*
 * A light of the direct light's buffer at a place of the air, in qrad3's
 * units, with nothing between: intensity and stopdot as mtl_rtdir_contrib
 * takes them, dist to the light, spotdot the cosine at the light between
 * its direction and the way to the place. A lamp's face glows close about
 * itself, in the half before it, and a very bright one is held to
 * MTL_RTA_LAMP, or it would fill its room with fog; a light entity
 * falls to 0 at its reach, twice as steeply near its end as on a wall, so
 * its haze has no edge; a spotlight only inside its cone. 0 out of reach.
 */
static inline float
mtl_rta_light(float intensity, float dist, float spotdot, float stopdot)
{
	if (!mtl_rtdir_reach(intensity, dist, stopdot))
	{
		return 0.0f;
	}

	if (stopdot == MTL_RTDIR_EMITTER)
	{
		const float q = 1.0f + dist * dist / (MTL_RTA_GLOW * MTL_RTA_GLOW);
		const float e = intensity / (MTL_RTA_GLOW * MTL_RTA_GLOW);

		/* the constants multiplied here: the compiler does it with an instruction that assumes no NaN (TASK261's rule) */
		return (spotdot > 0.0f) ? (0.3f * MTL_RTA_FACE + 0.7f * MTL_RTA_FACE * spotdot) * ((e < MTL_RTA_LAMP) ? e : MTL_RTA_LAMP) / (q * MTL_SQRT(q)) : 0.0f;
	}

	if (!(spotdot > stopdot))
	{
		return 0.0f;
	}

	return ((stopdot == MTL_RTDIR_NOSPOT) ? MTL_RTA_POINT : MTL_RTA_SPOT) * (intensity - dist) * (1.0f - dist / intensity);
}

/*
 * The sunlit length of a view ray as it counts: nearly all of it where a
 * thin shaft crosses a dark room, and never more than MTL_RTA_OPEN in the
 * open, where every ray is sunlit and the light would be a fog over all.
 */
static inline float
mtl_rta_open(float len)
{
	return len / (1.0f + len / MTL_RTA_OPEN);
}

/*
 * How much the sunlit air at distance t from the eye counts. Who stands
 * in a shaft looks through it every way: its light would be one veil over
 * the picture, with no edge to see, over near and far walls alike. So the
 * air right before the eye counts next to nothing, and a shaft across the
 * room nearly whole.
 */
static inline float
mtl_rta_before(float t)
{
	const float q = t * t / (MTL_RTA_BEFORE * MTL_RTA_BEFORE);

	return q * q / (1.0f + q * q);
}

/* what the sun's light in the air, most in its brightest channel, is multiplied by to stay below MTL_RTA_VEIL */
static inline float
mtl_rta_veil(float most)
{
	return MTL_RTA_VEIL / (MTL_RTA_VEIL + most);
}

/*
 * How far along a ray of length len the i-th of the steps is asked, u in
 * [0, 1) this frame's place within its share; the shares are shorter near
 * the eye, where an edge in the air is larger in the picture.
 */
static inline float
mtl_rta_at(unsigned i, float u, float len)
{
	const float x = ((float)i + u) / (float)MTL_RTA_STEPS;

	return x * (0.5f + 0.5f * x) * len;
}

/* the length that place stands for */
static inline float
mtl_rta_share(unsigned i, float u, float len)
{
	return (0.5f + ((float)i + u) / (float)MTL_RTA_STEPS) * len / (float)MTL_RTA_STEPS;
}

/* the share of what lies behind that the air's light hides, at its brightest channel (0 to 1) */
static inline float
mtl_rta_hide(float most)
{
	return MTL_RTA_HIDE * mtl_rta_clamp(most, 0.0f, 1.0f);
}

/* the air's light as it goes over the picture: as it is while faint, and never past 1 */
static inline float
mtl_rta_tone(float v)
{
	v = mtl_rta_clamp(v, 0.0f, 1.0e6f);
	return v / (1.0f + v);
}

/* the air's light in one channel as the traced picture keeps it: a number from 0 to MTL_RTA_STORE, whatever the sum was */
static inline float
mtl_rta_store(float v)
{
	return mtl_rta_clamp(v, 0.0f, MTL_RTA_STORE);
}

/* how well the air behind a traced pixel at distance a stands for a pixel at distance b: 1 alike, near 0 where an edge is between */
static inline float
mtl_rta_near(float a, float b)
{
	const float d = (a > b) ? a - b : b - a;
	const float m = (a < b) ? a : b;
	const float k = d / (0.08f * m + 4.0f);

	return 1.0f / (1.0f + k * k * k * k);
}

#endif
