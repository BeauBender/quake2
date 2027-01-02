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
 * The live returned light of the Ray traced look (TASK433,
 * docs/runbook/TASK433.md): the parameters of rm_rtlive.metal's pass, the
 * choice of one light among many with its odds taken out, and its random
 * numbers. Shared with the host test (tests/metal/rm_rtexp_test.c); plain
 * C that the Metal shading language compiles too.
 *
 * =======================================================================
 */

#ifndef MTL_RTLIVE_MATH_H
#define MTL_RTLIVE_MATH_H

/* the returned rays a world pixel traces, at most (r_rt_live_rays), and the map lights tried where each ends */
#define MTL_RTLIVE_RAYS 8u
#define MTL_RTLIVE_LIGHTS 2u

/* r_rt_live_scale, r_rt_live_dlights and r_rt_live_sun, at most, and r_rt_live_reach */
#define MTL_RTLIVE_SCALE_MAX 16.0f
#define MTL_RTLIVE_REACH_MAX 4.0f

/* a channel of the light where a ray ends, at most, as traced (MTL_RTEXP_HEAD): one that ends beside a lamp is no white dot */
#define MTL_RTLIVE_LIMIT 0.25f

/* the smoothing's taps a side of the pixel */
#define MTL_RTLIVE_TAPS 3

/* the pass's parameters, beside the trace's own view */
typedef struct
{
	float scale;            /* r_rt_direct_bounce's and r_rt_live_scale's product, 0 to MTL_RTLIVE_SCALE_MAX */
	float lightmap;         /* r_rt_live_lightmap times the brightness: the share of the stock lightmap added where a ray ends */
	unsigned rays;          /* r_rt_live_rays, 1 to MTL_RTLIVE_RAYS */
	unsigned smooth;        /* r_rt_live_smooth: the returned light is taken from the pixels around too */
	float cool;             /* TASK446: the share of its warmth that the returned light loses (mtl_mood_light), 0 without the mood */
	float share;            /* TASK446: of strong returned light, what is left (mtl_mood_back); read only while cool is set */
	float knee;             /* TASK446: the brightness under which nearly all of it is left */
	float pad;
} mtl_rtlive_t;

#ifdef __METAL_VERSION__
static_assert(sizeof(mtl_rtlive_t) == 32, "mtl_rtlive_t's 32 bytes");
#else
_Static_assert(sizeof(mtl_rtlive_t) == 32, "mtl_rtlive_t's 32 bytes");
#endif

/*
 * How many pixels away tap d (-MTL_RTLIVE_TAPS to MTL_RTLIVE_TAPS) is: 1, 5
 * and 6 to each side. Not an even step: with every second pixel the even
 * and the odd ones never meet, each keeps the noise of its own, and the
 * picture shows a grid of every second pixel where no filter follows
 * (MetalFX's denoiser). These let no pattern of 2 to 4 pixels through with
 * more than a quarter of its strength, and reach as far.
 */
static inline int
mtl_rtlive_tap(int d)
{
	const int a = (d < 0) ? -d : d;
	const int px = (a < 2) ? a : a + 3;

	return (d < 0) ? -px : px;
}

/*
 * The weight of the returned light of the pixel (dx, dy) taps away: less
 * with the distance, 0 unless its face looks the same way (facing, the two
 * normals' product) and lies in the same plane (off, how far its point is
 * from the pixel's plane, at dist from the eye).
 */
static inline float
mtl_rtlive_weight(int dx, int dy, float facing, float off, float dist)
{
	const float room = 0.5f + 0.005f * dist;

	off = (off < 0.0f) ? -off : off;

	if (!(facing > 0.9f) || !(off < room))
	{
		return 0.0f;
	}

	return (1.0f - off / room) / (1.0f + 0.15f * (float)(dx * dx + dy * dy));
}

/* the next state of a pixel's random numbers, and a state's number in [0, 1) (PCG's 32-bit permutation) */
static inline unsigned
mtl_rtlive_next(unsigned s)
{
	return s * 747796405u + 2891336453u;
}

static inline float
mtl_rtlive_rand(unsigned s)
{
	unsigned w = ((s >> ((s >> 28) + 4u)) ^ s) * 277803737u;

	w = (w >> 22) ^ w;
	return (float)(w >> 8) * (1.0f / 16777216.0f);
}

/* the first state of pixel (x, y) in frame f */
static inline unsigned
mtl_rtlive_seed(unsigned x, unsigned y, unsigned f)
{
	return mtl_rtlive_next(x + mtl_rtlive_next(y + mtl_rtlive_next(f)));
}

/* one light chosen among those offered, each as likely as its weight's share of their sum */
typedef struct
{
	float sum;
	float w;                /* the chosen one's weight, 0 for none */
	unsigned i;             /* its index */
} mtl_rtlive_pick_t;

/* light i of weight w offered to p, with u a random number of its own; a weight not above 0 is not offered */
static inline mtl_rtlive_pick_t
mtl_rtlive_offer(mtl_rtlive_pick_t p, unsigned i, float w, float u)
{
	if (!(w > 0.0f))
	{
		return p;
	}

	p.sum += w;

	if (u * p.sum < w)
	{
		p.w = w;
		p.i = i;
	}

	return p;
}

/* what the chosen light's light is multiplied with so that the mean over the choices is the sum of all; 0 for none */
static inline float
mtl_rtlive_odds(mtl_rtlive_pick_t p)
{
	return (p.w > 0.0f) ? p.sum / p.w : 0.0f;
}

#endif
