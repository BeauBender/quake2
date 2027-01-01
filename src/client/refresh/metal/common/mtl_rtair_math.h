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
 * rm_rtair.metal, the back end (rmb_rtair.m) and tests/unit/test_rm_rtair.c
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
#define MTL_RTA_STEPS 16u

/* the settings' ends; a value that is no number reads 0 (reach: its least) */
#define MTL_RTA_DENSITY_MAX 8.0f
#define MTL_RTA_STRENGTH_MAX 8.0f
#define MTL_RTA_REACH_MIN 64.0f
#define MTL_RTA_REACH_MAX 4096.0f

/* the share of the light the air scatters in one unit of length at r_rt_air_density 1 */
#define MTL_RTA_SIGMA (1.0f / 1000.0f)

/* how far forward the air throws light (Henyey and Greenstein's g): 0 is every way alike */
#define MTL_RTA_G 0.45f

/*
 * What the glow of each kind of light is worth beside its light on a
 * wall. A glowing face is a lamp that one sees, so its glow is strong and
 * close about it; a light entity is often a helper of the map's author
 * with no lamp there, so it only fills the air, and softly.
 */
#define MTL_RTA_FACE 3.0f
#define MTL_RTA_POINT 0.6f
#define MTL_RTA_SPOT 2.0f
#define MTL_RTA_SUN 2.5f

/* a face's light falls as if it were this far away at least, which keeps the glow finite at the lamp */
#define MTL_RTA_SOFT 20.0f

/* the most of one light in one place of the air, in the lightmap's units after the exposure */
#define MTL_RTA_MOST 6.0f

/* of what lies behind, the share that the brightest air hides: a little, so that it is the air that glows and not a veil */
#define MTL_RTA_HIDE 0.35f

/* the view as rm_rtair.metal reads it, beside the direct light's own (rm_rtdir_view_t) */
typedef struct
{
	float prev[16];     /* the last view's world to clip coordinates, column-major */
	float vp[4];        /* the last view's rectangle in pixels */
	float sigma;        /* the density's share a unit (mtl_rta_sigma) */
	float strength;
	float reach;
	float keep;         /* the history's share of the next picture, 0 to start anew */
} mtl_rta_view_t;

#ifdef __METAL_VERSION__
static_assert(sizeof(mtl_rta_view_t) == 96, "mtl_rta_view_t's 96 bytes");
#else
_Static_assert(sizeof(mtl_rta_view_t) == 96, "mtl_rta_view_t's 96 bytes");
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
 * its direction and the way to the place. A lamp's face falls with the
 * square of the distance and lights the half before it; a light entity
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
		return (spotdot > 0.0f) ? MTL_RTA_FACE * spotdot * intensity / (dist * dist + MTL_RTA_SOFT * MTL_RTA_SOFT) : 0.0f;
	}

	if (!(spotdot > stopdot))
	{
		return 0.0f;
	}

	return ((stopdot == MTL_RTDIR_NOSPOT) ? MTL_RTA_POINT : MTL_RTA_SPOT) * (intensity - dist) * (1.0f - dist / intensity);
}

/* how far along a ray of length len the i-th of the steps is asked, u in [0, 1) this frame's place within its share */
static inline float
mtl_rta_at(unsigned i, float u, float len)
{
	return ((float)i + u) / (float)MTL_RTA_STEPS * len;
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
