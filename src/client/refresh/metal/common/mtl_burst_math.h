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
#else
#define MTL_BURST_EXP expf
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

/* the samples along a ray through the burst */
#define MTL_BURST_STEPS 24

/* the game's burst is opaque for its first ten frames of 0.1 s, then alpha (16 - frame) / 16 (CL_AddExplosions, ex_poly) */
#define MTL_BURST_OPAQUE 1.0f

/* the burst's ellipsoid is this much larger than the box of the game's frame: the rim is eaten, so the fire ends about at the box */
#define MTL_BURST_GROW 1.3f

/* the size of the noise's largest lumps, in the game's units */
#define MTL_BURST_LUMP 26.0f

/* the part of the light that a unit of full smoke takes */
#define MTL_BURST_THICK 0.11f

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

/* four of them, each half as strong and twice as fine as the one before, its axes turned: 0..1 */
static inline float
mtl_burst_fbm(float x, float y, float z, unsigned int seed)
{
	float n = 0.5f * mtl_burst_noise(x, y, z, seed);

	n += 0.25f * mtl_burst_noise(y * 2.03f + 1.7f, z * 2.03f + 9.2f, x * 2.03f + 5.3f, seed + 1u);
	n += 0.125f * mtl_burst_noise(z * 4.11f + 3.1f, x * 4.11f + 7.7f, y * 4.11f + 2.9f, seed + 2u);
	n += 0.0625f * mtl_burst_noise(x * 8.27f + 4.4f, y * 8.27f + 0.6f, z * 8.27f + 8.8f, seed + 3u);
	return n * (1.0f / 0.9375f);
}

/*
 * How much of the burst is left at an age, 0..1, of life seconds in all:
 * all of it while the game's model is young, then less, and at every age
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

	if (age < 0.45f)
	{
		return 1.0f;
	}

	if (age < MTL_BURST_OPAQUE)
	{
		return 1.0f - 0.7f * mtl_burst_ease((age - 0.45f) / (MTL_BURST_OPAQUE - 0.45f));
	}

	t = 1.0f - (age - MTL_BURST_OPAQUE) / (end - MTL_BURST_OPAQUE);
	return 0.3f * t * t;
}

/*
 * The smoke and fire at r of the ellipsoid's radius (0 its middle, 1 its
 * rim) where the noise is n, at an age of a life: 0..1. The noise has to
 * be stronger the nearer the rim and the older the burst, so the rim is
 * torn and the burst is eaten from outside; at the rim and past it there
 * is nothing whatever the noise, so the ellipsoid and the box around it
 * never show as an edge.
 */
static inline float
mtl_burst_density(float r, float n, float age, float life)
{
	const float u = mtl_clamp01(age / ((life > 0.1f) ? life : 0.1f));
	const float need = 1.15f * r * r + 0.95f * u * MTL_SQRT(u) - 0.25f;

	if (!(r < 1.0f))
	{
		return 0.0f;
	}

	return mtl_clamp01((n - need) * 4.0f) * mtl_clamp01((1.0f - r) * 6.0f);
}

/* the heat there, 0..1: most in the middle, in veins by the noise, and falling with the age (white for 0.1 s, dull red after 0.8 s) */
static inline float
mtl_burst_heat(float r, float n, float age)
{
	const float cool = 1.2f * MTL_BURST_EXP(-2.1f * ((age > 0.0f) ? age : 0.0f));
	const float at = 1.0f - 0.6f * r + 1.1f * (n - 0.5f);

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
	return mtl_clamp01((t - 0.1f) * 2.6f);
}

/* what a stretch of dt units of density d takes of the light behind it, with left of the burst there: 0..1 */
static inline float
mtl_burst_cover(float d, float dt, float left)
{
	const float x = MTL_BURST_THICK * d * dt * left;

	return (x > 0.0f) ? (1.0f - MTL_BURST_EXP(-x)) : 0.0f;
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
