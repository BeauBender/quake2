/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * r_burst (docs/runbook/BOOM.md), 0 by default: the arithmetic of the fire
 * and the smoke that stand in for the model of an explosion, shared by
 * rm_burst.metal and the host test (tests/metal/rm_burst_test.c), so the
 * test runs what the shader runs. No picture and no table is read: the
 * fire is a noise made of integer arithmetic, eaten away from the rim of
 * an ellipsoid that has the place and the size of the game's own frames,
 * a heat that falls with the age and towards the rim, and a colour from
 * that heat.
 *
 * Written in the common subset of C99 and the Metal shading language, as
 * common/mtl_shader_math.h is.
 *
 * =======================================================================
 */

#ifndef MTL_BURST_MATH_H
#define MTL_BURST_MATH_H

#include "mtl_shader_math.h"

#ifdef __METAL_VERSION__
#define MTL_BURST_EXP exp
#define MTL_BURST_SQRT sqrt
#else
#define MTL_BURST_EXP expf
#define MTL_BURST_SQRT sqrtf
#endif

/* the samples along a ray through the burst */
#define MTL_BURST_STEPS 40

/* the game's burst is opaque for its first ten frames of 0.1 s, then alpha (16 - frame) / 16 (CL_AddExplosions, ex_poly) */
#define MTL_BURST_OPAQUE 1.0f

/* the burst's ellipsoid is this much larger than the box of the game's frame: the fire ends inside it, in the mean about at the box */
#define MTL_BURST_GROW 1.4f

/* the part of the light that a unit of full smoke takes, and what fire takes more */
#define MTL_BURST_THICK 0.14f
#define MTL_BURST_THICK_FIRE 0.32f

/* where the burst ends in the mean, in its ellipsoid's radii (with MTL_BURST_GROW, about at the game's box), and how far its lobes move that end */
#define MTL_BURST_EDGE 0.62f
#define MTL_BURST_LOBE 0.9f

typedef struct
{
	float r, g, b;
} mtl_burst_rgb_t;

/* what the game's own burst hides at an age in seconds: 1 while its model is opaque, then its alpha */
static inline float
mtl_burst_game_alpha(float age)
{
	float f;

	if (age < MTL_BURST_OPAQUE)
	{
		return (age >= 0.0f) ? 1.0f : 0.0f;
	}

	f = MTL_FLOOR(age * 10.0f);
	return mtl_clamp01((16.0f - f) / 16.0f);
}

/* 0..1 from a lattice point and a seed, by integer arithmetic alone: the host and the GPU agree to the bit */
static inline float
mtl_burst_hash(int x, int y, int z, unsigned int seed)
{
	unsigned int h = ((unsigned int)x * 0x8da6b343u) ^ ((unsigned int)y * 0xd8163841u) ^
		((unsigned int)z * 0xcb1ab31fu) ^ (seed * 0x9e3779b9u);

	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return (float)(h >> 8) * (1.0f / 16777216.0f);
}

static inline float
mtl_burst_ease(float t)
{
	return t * t * (3.0f - 2.0f * t);
}

static inline float
mtl_burst_mix(float a, float b, float t)
{
	return a + (b - a) * t;
}

/* a smooth noise, 0..1, one lump a unit; the place is held to a range an int has */
static inline float
mtl_burst_noise(float x, float y, float z, unsigned int seed)
{
	float fx, fy, fz, ux, uy, uz, a, b, c, d;
	int ix, iy, iz;

	x = (x > -30000.0f) ? ((x < 30000.0f) ? x : 30000.0f) : -30000.0f;   /* no number: -30000 */
	y = (y > -30000.0f) ? ((y < 30000.0f) ? y : 30000.0f) : -30000.0f;
	z = (z > -30000.0f) ? ((z < 30000.0f) ? z : 30000.0f) : -30000.0f;
	fx = MTL_FLOOR(x);
	fy = MTL_FLOOR(y);
	fz = MTL_FLOOR(z);
	ix = (int)fx;
	iy = (int)fy;
	iz = (int)fz;
	ux = mtl_burst_ease(x - fx);
	uy = mtl_burst_ease(y - fy);
	uz = mtl_burst_ease(z - fz);
	a = mtl_burst_mix(mtl_burst_hash(ix, iy, iz, seed), mtl_burst_hash(ix + 1, iy, iz, seed), ux);
	b = mtl_burst_mix(mtl_burst_hash(ix, iy + 1, iz, seed), mtl_burst_hash(ix + 1, iy + 1, iz, seed), ux);
	c = mtl_burst_mix(mtl_burst_hash(ix, iy, iz + 1, seed), mtl_burst_hash(ix + 1, iy, iz + 1, seed), ux);
	d = mtl_burst_mix(mtl_burst_hash(ix, iy + 1, iz + 1, seed), mtl_burst_hash(ix + 1, iy + 1, iz + 1, seed), ux);
	return mtl_burst_mix(mtl_burst_mix(a, b, uy), mtl_burst_mix(c, d, uy), uz);
}

/* four of them, each weaker and twice as fine as the one before, its axes turned: 0..1 */
static inline float
mtl_burst_fbm(float x, float y, float z, unsigned int seed)
{
	float n = 0.44f * mtl_burst_noise(x, y, z, seed);

	n += 0.27f * mtl_burst_noise(y * 2.03f + 1.7f, z * 2.03f + 9.2f, x * 2.03f + 5.3f, seed + 1u);
	n += 0.17f * mtl_burst_noise(z * 4.11f + 3.1f, x * 4.11f + 7.7f, y * 4.11f + 2.9f, seed + 2u);
	n += 0.12f * mtl_burst_noise(x * 8.27f + 4.4f, y * 8.27f + 0.6f, z * 8.27f + 8.8f, seed + 3u);
	return n;
}

/*
 * How much of the burst is left at an age, 0..1, of life seconds in all:
 * all of it for 0.85 s, then less, and at every age
 * no more than the game's own burst hides (mtl_burst_game_alpha), so that
 * a monster behind it is seen no later than behind the model. It falls
 * without a step; the model's alpha has steps.
 */
static inline float
mtl_burst_left(float age, float life)
{
	const float end = (life < 1.6f) ? ((life > 1.1f) ? life : 1.1f) : 1.6f;
	float t;

	if (!(age >= 0.0f) || !(age < end))
	{
		return 0.0f;
	}

	if (age < 0.85f)
	{
		return 1.0f;
	}

	if (age < MTL_BURST_OPAQUE)
	{
		return 1.0f - 0.66f * mtl_burst_ease((age - 0.85f) / (MTL_BURST_OPAQUE - 0.85f));
	}

	t = 1.0f - (age - MTL_BURST_OPAQUE) / (end - MTL_BURST_OPAQUE);
	return 0.34f * t * t;
}

/* the size of the noise's largest lumps at an age, in the game's units: they grow as the burst does */
static inline float
mtl_burst_lump(float age)
{
	const float t = (age > 0.0f) ? ((age < 1.0f) ? age : 1.0f) : 0.0f;

	return 10.0f + 20.0f * t;
}

/*
 * The smoke and fire at r of the ellipsoid's radius (0 its middle, 1 its
 * rim) where the noise is n and the burst's large lobes are lobe (0..1,
 * 0.5 the mean), at an age of a life: 0..1. The burst ends where its lobes
 * say, about MTL_BURST_EDGE of the radius and a third of it more or less,
 * so its outline is a few large lumps of its own and never the ellipsoid;
 * the noise tears that end further the older it is; from a third of its
 * life on the weakest noise is eaten away first, as holes, until nothing
 * is left at its end. At the ellipsoid's rim and past it there is nothing
 * whatever the noise, so neither it nor the box around it shows as an edge.
 */
static inline float
mtl_burst_density(float r, float n, float lobe, float age, float life)
{
	const float u = mtl_clamp01(age / ((life > 0.1f) ? life : 0.1f));
	const float tear = 1.0f + 0.8f * u;
	const float end = MTL_BURST_EDGE + MTL_BURST_LOBE * (lobe - 0.5f);
	const float body = mtl_clamp01((end + (n - 0.5f) * tear - r) * 24.0f);
	const float holes = mtl_clamp01((n - (1.2f * u - 0.5f)) * 4.0f);

	if (!(r < 1.0f))
	{
		return 0.0f;
	}

	return body * holes * mtl_clamp01((1.0f - r) * 6.0f);
}

/* how far from the middle the burst still burns at an age, in the ellipsoid's radius: past its rim at first, a small core at the end */
static inline float
mtl_burst_core(float age)
{
	const float a = (age > 0.0f) ? age : 0.0f;

	return 1.2f - 0.8f * mtl_burst_ease(a / 1.4f);
}

/*
 * The heat there, 0..1: it burns inside mtl_burst_core only, white in the
 * middle and less towards that core's end, and what is outside it is
 * smoke, so the lumps that stand out go dark first and the clefts between
 * them burn longest; the strongest noise, which is what stands out, is the
 * coldest; a little more of it for the first 0.3 s. All of it falls with
 * the age from 0.3 s on (dull red after 1 s).
 */
static inline float
mtl_burst_heat(float r, float n, float age)
{
	const float a = (age > 0.0f) ? age : 0.0f;
	const float cool = 1.5f * MTL_BURST_EXP(-1.3f * a);
	const float young = mtl_clamp01(1.0f - a / 0.3f);
	const float at = (mtl_burst_core(a) - r) * 2.6f - 0.8f * (n - 0.5f) + 0.3f * young;

	return mtl_clamp01(at) * ((cool < 1.0f) ? cool : 1.0f);
}

/* the light a heat gives: nothing, dull red, orange, yellow, then white; each part rises with the heat and none ever falls */
static inline mtl_burst_rgb_t
mtl_burst_emit(float t)
{
	mtl_burst_rgb_t c;

	t = mtl_clamp01(t);
	c.r = mtl_clamp01(2.1f * t - 0.06f);
	c.g = mtl_clamp01(1.5f * t * t - 0.03f);
	c.b = mtl_clamp01(1.7f * t * t * t - 0.45f);
	return c;
}

/* how much of a sample is fire, 0..1; the rest is smoke, which gives no light and takes the room's */
static inline float
mtl_burst_fire(float t)
{
	return mtl_clamp01((t - 0.12f) * 4.0f);
}

/* what a stretch of dt units of density d, fire of it burning, takes of the light behind it, with left of the burst there: 0..1 */
static inline float
mtl_burst_cover(float d, float fire, float dt, float left)
{
	const float x = (MTL_BURST_THICK + MTL_BURST_THICK_FIRE * fire) * d * dt * left;

	return (x > 0.0f) ? (1.0f - MTL_BURST_EXP(-x)) : 0.0f;
}

/* how far the noise has drifted down at an age, in lumps, so that the lumps rise: fast while the burst is young, then 1.2 a second */
static inline float
mtl_burst_rise(float age)
{
	const float a = (age > 0.0f) ? age : 0.0f;

	return 1.2f * a + 0.5f * (1.0f - MTL_BURST_EXP(-4.0f * a));
}

typedef struct
{
	float n;        /* the noise there */
	float dens;     /* mtl_burst_density */
	float heat;     /* mtl_burst_heat */
} mtl_burst_at_t;

/*
 * The burst at a place x, y, z units from its middle (z up), which is ex,
 * ey, ez in its ellipsoid (a length of 1 is the rim), at an age of a life,
 * for a burst's seed. The lumps rise, and a slower noise turns them a
 * little, so they roll and do not slide; the lobes are a few to a burst
 * whatever its size, and rise slowly.
 */
static inline mtl_burst_at_t
mtl_burst_at(float x, float y, float z, float ex, float ey, float ez, float age, float life, unsigned int seed)
{
	const float k = 1.0f / mtl_burst_lump(age), rise = mtl_burst_rise(age);
	const float qx = x * k, qy = y * k, qz = z * k - rise;
	const float w = mtl_burst_noise(qx * 0.6f + 11.0f, qy * 0.6f + 3.0f, qz * 0.6f + rise * 0.5f, seed + 7u) - 0.5f;
	const float lz = ez - 0.25f * rise;
	const float lobe = 0.65f * mtl_burst_noise(ex * 1.6f + 5.0f, ey * 1.6f + 9.0f, lz * 1.6f, seed + 13u)
		+ 0.35f * mtl_burst_noise(ey * 3.3f + 2.0f, lz * 3.3f + 7.0f, ex * 3.3f, seed + 29u);
	const float r = MTL_BURST_SQRT(ex * ex + ey * ey + ez * ez);
	mtl_burst_at_t o;

	o.n = mtl_burst_fbm(qx + 1.3f * w, qy - 1.1f * w, qz + 0.9f * w, seed);
	o.dens = mtl_burst_density(r, o.n, lobe, age, life);
	o.heat = mtl_burst_heat(r, o.n, age);
	return o;
}

/*
 * The colour of smoke at r of the ellipsoid's radius and up of its height
 * (-1 its bottom, 1 its top) where the noise is n, in a room of this light,
 * lit from inside by what burns there (c): soot, dark and a little cold.
 * The lumps that stand out take the room's light and the clefts between
 * them take little of it, the top more than the bottom, so smoke has a
 * shape and is no flat stain.
 */
static inline mtl_burst_rgb_t
mtl_burst_smoke(float n, float r, float up, mtl_burst_rgb_t light, mtl_burst_rgb_t c)
{
	const float open = 0.3f + 0.9f * mtl_clamp01((r - 0.35f) * 1.7f);
	const float k = open * (0.7f + 0.6f * n) * (0.85f + 0.3f * ((up > -1.0f) ? ((up < 1.0f) ? up : 1.0f) : -1.0f));
	mtl_burst_rgb_t o;

	o.r = 0.20f * (k * light.r + 0.5f * c.r);
	o.g = 0.205f * (k * light.g + 0.5f * c.g);
	o.b = 0.215f * (k * light.b + 0.5f * c.b);
	return o;
}

/*
 * What is kept of a ray's sum that covers a of the picture behind it: the
 * burst never covers more than is left of it, so never more than the game's
 * own burst hides at that age.
 */
static inline float
mtl_burst_keep(float a, float left)
{
	return (a > left) ? ((a > 0.0f) ? (left / a) : 0.0f) : 1.0f;
}

#endif
