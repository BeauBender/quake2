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
 * r_burst (docs/runbook/TASK457.md), 0 by default: the arithmetic of the fire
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

/* the samples along a ray through the burst: the most, for one that is near, and the fewest, for one that is far (mtl_burst_steps) */
#define MTL_BURST_STEPS 40
#define MTL_BURST_STEPS_FAR 16

/* the units before the level over which the burst thins, so that it meets a wall or a floor without a line */
#define MTL_BURST_SOFT 10.0f

/* how deep the burst's skin is, in its ellipsoid's radii: it is cooler than what is under it, orange over yellow over white */
#define MTL_BURST_SKIN 0.1f

/* how far inside its own end the burst is as good as opaque, in radii: there it has a depth for what is drawn after it (mtl_burst_solid) */
#define MTL_BURST_SOLID 0.14f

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
 * all of it for 0.87 s, then less, and at every age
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

	if (age < 0.87f)
	{
		return 1.0f;
	}

	if (age < MTL_BURST_OPAQUE)
	{
		return 1.0f - 0.66f * mtl_burst_ease((age - 0.87f) / (MTL_BURST_OPAQUE - 0.87f));
	}

	t = 1.0f - (age - MTL_BURST_OPAQUE) / (end - MTL_BURST_OPAQUE);
	return 0.34f * t * (0.4f + 0.6f * t);
}

/*
 * TASK461: how much of a burst's fire is out at an age, 0..1: none of it
 * for 0.8 s, half where the game's model stops being opaque, all of it
 * from 1.2 s on. What is left then is smoke, which gives no light: the
 * burst ended as a thin orange haze before, and never went dark.
 */
static inline float
mtl_burst_out(float age)
{
	return mtl_burst_ease(mtl_clamp01((age - 0.8f) / 0.4f));
}

/*
 * TASK461: how much of a burst's smoke is left at an age, 0..1, as
 * mtl_burst_left says it of the fire: all of it for 0.87 s and none at
 * the burst's end, which is the game's, and it falls without a step. In
 * between it is more than the fire's and more than the game's own burst
 * hides at that age: smoke that covers a third and less of what is behind
 * it is a grey veil and not smoke. It is never more than the 1 that the
 * game's model hides while it is opaque, and not for longer than the
 * model lives.
 */
static inline float
mtl_burst_smoke_left(float age, float life)
{
	const float end = (life < 1.6f) ? ((life > 1.1f) ? life : 1.1f) : 1.6f;
	float t;

	if (!(age < end) || !(age >= 0.0f))
	{
		return 0.0f;
	}

	if (age < 0.87f)
	{
		return 1.0f;
	}

	t = 1.0f - (age - 0.87f) / (end - 0.87f);
	return t * (2.0f - t);
}

/*
 * TASK461: how much of a sample's smoke counts on a ray's way through a
 * burst at an age: what is left of the smoke (mtl_burst_smoke_left), and
 * half of that once the fire is out. Smoke as thick as the fire was
 * takes all the light on every ray, and the sum is then cut to what is
 * left: a flat grey pane with a torn rim. Thin, a ray through a lump
 * takes more than one through a cleft, and the smoke has lumps.
 */
static inline float
mtl_burst_wisp(float age, float life)
{
	return mtl_burst_smoke_left(age, life) * (1.0f - 0.5f * mtl_burst_out(age));
}

/*
 * TASK461: what is left of a sample, or of a ray's sum, of which fire is
 * burning, 0..1: the fire's part by left (mtl_burst_left) and the smoke's
 * by smoke (mtl_burst_smoke_left).
 */
static inline float
mtl_burst_left_of(float fire, float left, float smoke)
{
	return smoke + (left - smoke) * mtl_clamp01(fire);
}

/* the size of the noise's largest lumps at an age, in the game's units: they grow as the burst does */
static inline float
mtl_burst_lump(float age)
{
	const float t = (age > 0.0f) ? ((age < 1.0f) ? age : 1.0f) : 0.0f;

	return 10.0f + 20.0f * t;
}

/* the burst's size in its first 0.1 s, of what it is after: small at first */
static inline float
mtl_burst_young(float age)
{
	return 0.72f + 0.28f * mtl_burst_ease(mtl_clamp01(((age > 0.0f) ? age : 0.0f) / 0.1f));
}

/* where a burst whose lobes are lobe ends at an age, in its ellipsoid's radii, before the noise tears it */
static inline float
mtl_burst_end(float lobe, float age)
{
	return (MTL_BURST_EDGE + MTL_BURST_LOBE * (lobe - 0.5f)) * mtl_burst_young(age);
}

/* the noise below which the burst is eaten away at u of its life: none of it for six tenths, as long as the game's model is opaque, then more and more, nearly all at the end */
static inline float
mtl_burst_eaten(float u)
{
	return 2.8f * (u - 0.6f) - 0.25f;
}

/* how deep inside the burst's torn end a place at r is, in radii; past the end it is less than 0 */
static inline float
mtl_burst_inside(float r, float n, float lobe, float age, float life)
{
	const float u = mtl_clamp01(age / ((life > 0.1f) ? life : 0.1f));

	return mtl_burst_end(lobe, age) + (n - 0.5f) * (1.0f + 0.8f * u) - r;
}

/*
 * The smoke and fire at r of the ellipsoid's radius (0 its middle, 1 its
 * rim) where the noise is n and the burst's large lobes are lobe (0..1,
 * 0.5 the mean), at an age of a life: 0..1. The burst ends where its lobes
 * say, about MTL_BURST_EDGE of the radius and a third of it more or less,
 * so its outline is a few large lumps of its own and never the ellipsoid;
 * the noise tears that end further the older it is; from six tenths of
 * its life on the weakest noise is eaten away first, as holes
 * (mtl_burst_eaten), until next to nothing is left at its end. At the ellipsoid's rim and past it there is nothing
 * whatever the noise, so neither it nor the box around it shows as an edge.
 */
static inline float
mtl_burst_density(float r, float n, float lobe, float age, float life)
{
	const float u = mtl_clamp01(age / ((life > 0.1f) ? life : 0.1f));
	const float body = mtl_clamp01(mtl_burst_inside(r, n, lobe, age, life) * 24.0f);
	const float holes = mtl_clamp01((n - mtl_burst_eaten(u)) * 4.0f);

	if (!(r < 1.0f))
	{
		return 0.0f;
	}

	return body * holes * mtl_clamp01((1.0f - r) * 6.0f);
}

/*
 * The skin's depth at an age, in radii: two and a half times MTL_BURST_SKIN
 * at first, while the burst is small, and that from 0.2 s on. Written as a
 * sum of two products of constants: as MTL_BURST_SKIN * (1 + 1.5 * x) the
 * shader compiler multiplies it out itself and marks the product "fast",
 * which check-ref-metal refuses in the built library.
 */
static inline float
mtl_burst_skin(float age)
{
	return MTL_BURST_SKIN + (1.5f * MTL_BURST_SKIN) * mtl_clamp01(1.0f - ((age > 0.0f) ? age : 0.0f) / 0.2f);
}

/*
 * How much of the skin's smoke and fire is there while the burst is
 * young, 0.15..1: for its first 0.35 s the skin is thin, so the white
 * under it shows through in the middle of the burst and its edge is torn
 * and orange, and no flat white lump.
 */
static inline float
mtl_burst_thin(float inside, float age)
{
	const float young = mtl_clamp01(1.0f - ((age > 0.0f) ? age : 0.0f) / 0.35f);

	return 1.0f - 0.85f * young * (1.0f - mtl_clamp01(inside / mtl_burst_skin(age)));
}

/* how much brighter than its colours the fire is at an age: 1.8 at first, 1 from 0.1 s on (the flash) */
static inline float
mtl_burst_flash(float age)
{
	return 1.0f + 0.8f * mtl_clamp01(1.0f - ((age > 0.0f) ? age : 0.0f) / 0.1f);
}

/*
 * How much a burst is a column, 0..1, from half its width and half its
 * height: 0 for a ball (a rocket's), 1 for one that is four tenths
 * taller than wide or more (a grenade's from its third frame on).
 */
static inline float
mtl_burst_column(float wide, float tall)
{
	if (!(wide > 0.0f) || !(tall > 0.0f))
	{
		return 0.0f;
	}

	return mtl_clamp01((tall / wide - 1.05f) * 3.0f);
}

/*
 * The distance from the middle that counts for a place ex, ey, ez of the
 * ellipsoid in a burst that is col a column, at u of its life: a ball's
 * own (col 0). A column reaches a little higher and lower than a ball,
 * to the top and the foot of the game's box; what is below a third of the height counts as
 * farther out than it is, the more the older the burst, so the foot thins
 * to a stem; what is above counts as nearer, so the top stands out over
 * the stem as a cap.
 */
static inline float
mtl_burst_reach(float ex, float ey, float ez, float col, float u)
{
	const float stem = 1.0f + col * (1.2f + 2.2f * u) * mtl_clamp01((0.25f - ez) * 1.4f);
	const float cap = 1.0f - 0.35f * col * mtl_clamp01((ez - 0.1f) * 2.5f);
	const float k = stem * cap, v = (1.0f - 0.2f * col) * ez;

	return MTL_BURST_SQRT((ex * ex + ey * ey) * k * k + v * v);
}

/* the samples along a ray for a burst whose radius is ratio of its distance from the eye, at an age: 40 from a fifth on, 16 up to 0.06 */
static inline int
mtl_burst_steps(float ratio, float age)
{
	/* a young burst is small and its skin is thin: all of them */
	if (age < 0.3f)
	{
		return MTL_BURST_STEPS;
	}

	if (!(ratio > 0.06f))
	{
		return MTL_BURST_STEPS_FAR;
	}

	return MTL_BURST_STEPS_FAR + (int)((float)(MTL_BURST_STEPS - MTL_BURST_STEPS_FAR) * mtl_clamp01((ratio - 0.06f) / 0.14f) + 0.5f);
}

/* how much of the burst is there gap units before the level along a ray: nothing at the level, all of it MTL_BURST_SOFT units before */
static inline float
mtl_burst_touch(float gap)
{
	return mtl_clamp01(gap / MTL_BURST_SOFT);
}

/*
 * After a scaler (rm_fragment_burst_late) the burst is drawn over the
 * picture at its own size, with no pass's depth test, and the depth is
 * the small view's: a pixel of the picture reads the four places of that
 * depth around it and is the mean of what each lets through, so the
 * burst ends softly at a wall's edge, a monster's and the view weapon's,
 * over one pixel of the small view and without its stairs.
 */

/* the depth a burst's box is drawn at in its view, where the view weapon's range ends (header/rm_burst.h's RM_BURST_DEPTH) */
#define MTL_BURST_NEAR 0.3f

/*
 * How far along a pixel's ray the level lets the burst be seen, by the
 * depth d there: mtl_soft_dist's distance along the view's direction over
 * along, the ray's share of that direction; without an end (1.0e30) where
 * that distance or along is not positive. The fire in its view and the
 * fire after a scaler both ask here.
 */
static inline float
mtl_burst_level(float d, float a, float b, float along)
{
	const float level = mtl_soft_dist(d, a, b);

	return ((level > 0.0f) && (along > 1.0e-4f)) ? level / along : 1.0e30f;
}

/*
 * The same for the fire after a scaler, by the depth d at one of the four
 * places: nowhere (0) where d is nearer than the box is drawn, which is
 * where the pass's depth test hid it behind the view weapon; else to the
 * level.
 */
static inline float
mtl_burst_wall(float d, float a, float b, float along)
{
	return (d < MTL_BURST_NEAR) ? 0.0f : mtl_burst_level(d, a, b, along);
}

/*
 * Where in the small view's depth the pixel of the picture whose middle
 * is f stands, along one axis: at the picture's rectangle's first corner,
 * from the depth's place of that corner, deep the depth's pixels to one of
 * the picture's. A whole number is the middle of that pixel of the depth.
 */
static inline float
mtl_burst_late_at(float f, float at, float from, float deep)
{
	return from + (f - at) * deep - 0.5f;
}

/*
 * The share that one of the four pixels of the depth around such a place
 * has in it: k 0 the first, 1 the next along x, 2 the next along y, 3 the
 * one across; (px, py) the place's part past the first, 0 to 1.
 */
static inline float
mtl_burst_share(float px, float py, int k)
{
	const float x = ((k == 1) || (k == 3)) ? px : 1.0f - px;
	const float y = (k >= 2) ? py : 1.0f - py;

	return x * y;
}

/*
 * One colour c of a burst that is drawn after the screen's blend (tint,
 * with the alpha b) was laid over the view, a the burst's own alpha: what
 * the blend would have made of it. The sum over the blended view is then
 * what the blend over the burst in the view was.
 */
static inline float
mtl_burst_under(float c, float a, float tint, float b)
{
	return (1.0f - b) * c + a * b * tint;
}

/* what the fire after a scaler reads beside the burst's own values (rm_fragment_burst_late, rmb_burst_fx_late) */
typedef struct
{
	float from[2];   /* where the first corner of the picture's rectangle is in the small view's depth: the view's own corner and its jitter */
	float at[2];     /* that corner in the picture */
	float blend[4];  /* the screen's blend, which the view under the fire has already (R_PolyBlend); [3] is 0 for none */
	float deep;      /* the depth's pixels to one of the picture's */
	float pad[3];
} mtl_burst_late_t;

#ifdef __METAL_VERSION__
static_assert(sizeof(mtl_burst_late_t) == 48, "mtl_burst_late_t's 48 bytes");
#else
_Static_assert(sizeof(mtl_burst_late_t) == 48, "mtl_burst_late_t's 48 bytes");

/*
 * A burst that waited, made ready for the picture: vp the rectangle of
 * the small view it was kept in (x, y, width, height), rect the
 * picture's, which the scaler has written, (jx, jy) the jitter the view
 * was drawn with, in its pixels, +x right and +y down, mvp the view's
 * matrix, which holds that jitter. out's from, at and deep are set (its
 * blend is the caller's) and mvp_out is the matrix without the jitter,
 * for a viewport that is rect. 0, and nothing written, for a rectangle
 * without an area.
 */
static inline int
mtl_burst_late(const float *vp, const float *rect, float jx, float jy, const float *mvp, mtl_burst_late_t *out, float *mvp_out)
{
	float ox, oy;
	int c;

	if (!(vp[2] > 0.0f) || !(vp[3] > 0.0f) || !(rect[2] > 0.0f) || !(rect[3] > 0.0f))
	{
		return 0;
	}

	out->deep = vp[3] / rect[3];
	out->from[0] = vp[0] + jx;
	out->from[1] = vp[1] + jy;
	out->at[0] = rect[0];
	out->at[1] = rect[1];

	/* the view's jitter the other way round (rm_gbuf.c): clip x and y give back the w row's times the offset */
	ox = -2.0f * jx / vp[2];
	oy = 2.0f * jy / vp[3];

	for (c = 0; c < 4; c++)
	{
		mvp_out[c * 4 + 0] = mvp[c * 4 + 0] + ox * mvp[c * 4 + 3];
		mvp_out[c * 4 + 1] = mvp[c * 4 + 1] + oy * mvp[c * 4 + 3];
		mvp_out[c * 4 + 2] = mvp[c * 4 + 2];
		mvp_out[c * 4 + 3] = mvp[c * 4 + 3];
	}

	return 1;
}
#endif

/* the depth buffer's value, 0 near to 1 far, of a place dist units along the view's direction: mtl_soft_dist the other way round */
static inline float
mtl_burst_depth(float dist, float a, float b)
{
	return 0.5f * (b / dist - a) + 0.5f;
}

/*
 * Where along its ray the burst's depth stands: where the ray enters the
 * ellipsoid, so a spark inside the burst and in front of its opaque part
 * is hidden as the model hid it; for an eye inside the ellipsoid (enter
 * is not positive) at the near side of the opaque part itself.
 */
static inline float
mtl_burst_front(float enter, float solid)
{
	return (enter > 0.0f) ? enter : solid;
}

/*
 * The radius, in the ellipsoid's, inside which a burst whose lobes are
 * lobe is as good as opaque at an age of a life, 0 for none: while all of
 * it is left and before it is eaten away. A spark behind that is hidden,
 * as the game's model hid it.
 */
static inline float
mtl_burst_solid(float lobe, float age, float life)
{
	const float u = mtl_clamp01(age / ((life > 0.1f) ? life : 0.1f));
	const float eaten = (mtl_burst_eaten(u) > 0.0f) ? mtl_burst_eaten(u) : 0.0f;
	const float rho = mtl_burst_end(lobe, age) - MTL_BURST_SOLID - eaten;

	return ((age >= 0.0f) && (age < 0.87f) && (rho > 0.0f)) ? rho : 0.0f;
}

/* how far from the middle the burst still burns at an age, in the ellipsoid's radius: well past its rim for the first 0.7 s, still past it where the game's model stops being opaque, a small core at the end */
static inline float
mtl_burst_core(float age)
{
	return 1.45f - 1.0f * mtl_burst_ease(mtl_clamp01((age - 0.7f) / 0.8f));
}

/* how hot what burns still is at an age, 0..1: all of it for 0.7 s, 0.87 at 0.9 s, 0.75 at 1 s, where the game's model stops being opaque, and little after */
static inline float
mtl_burst_cool(float age)
{
	const float a = (age > 0.0f) ? age : 0.0f;
	const float c = 1.7f * MTL_BURST_EXP(-0.75f * a);

	return ((c < 1.0f) ? c : 1.0f) * (1.0f - 0.65f * mtl_burst_ease(mtl_clamp01((a - 0.9f) / 0.5f)));
}

/*
 * The heat there, 0..1, inside of the burst's end deep (mtl_burst_inside):
 * it burns inside mtl_burst_core only, white in the middle and less
 * towards that core's end, and what is outside it is smoke, so the lumps
 * that stand out go dark first and the clefts between them burn longest;
 * the strongest noise, which is what stands out, is the coldest; a little
 * more of it for the first 0.3 s. While the burst is young its skin,
 * mtl_burst_skin deep, is never hotter than orange at its face and as hot
 * as what is under it at its depth, so the burst has a torn edge of
 * orange and yellow from its first moment; from 0.45 s on the skin is as
 * hot as the rest. Only the flash is white: from 0.35 s on nothing is
 * hotter than yellow. All of it falls with mtl_burst_cool.
 */
static inline float
mtl_burst_heat(float r, float n, float inside, float age)
{
	const float a = (age > 0.0f) ? age : 0.0f;
	const float young = mtl_clamp01(1.0f - a / 0.3f);
	const float at = mtl_clamp01((mtl_burst_core(a) - r) * 0.9f - 0.9f * (n - 0.5f) + 0.3f * young);
	const float face = 0.5f + 0.5f * mtl_clamp01(inside / mtl_burst_skin(a));
	const float skin = face + (1.0f - face) * mtl_clamp01((a - 0.15f) / 0.3f);
	const float cap = 1.0f - 0.2f * mtl_clamp01((a - 0.1f) / 0.25f);
	const float low = (at < skin) ? at : skin;

	return ((low < cap) ? low : cap) * mtl_burst_cool(a);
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

/* the burst's lobes at a place of its ellipsoid, as mtl_burst_at takes them: 0..1 */
static inline float
mtl_burst_lobes(float ex, float ey, float ez, float age, unsigned int seed)
{
	const float lz = ez - 0.25f * mtl_burst_rise(age);

	return 0.65f * mtl_burst_noise(ex * 1.6f + 5.0f, ey * 1.6f + 9.0f, lz * 1.6f, seed + 13u)
		+ 0.35f * mtl_burst_noise(ey * 3.3f + 2.0f, lz * 3.3f + 7.0f, ex * 3.3f, seed + 29u);
}

typedef struct
{
	float n;        /* the noise there */
	float dens;     /* mtl_burst_density */
	float heat;     /* mtl_burst_heat */
	float r;        /* mtl_burst_reach: the distance from the middle that counts there */
} mtl_burst_at_t;

/*
 * The burst at a place x, y, z units from its middle (z up), which is ex,
 * ey, ez in its ellipsoid (a length of 1 is the rim), at an age of a life,
 * for a burst's seed that is col a column (mtl_burst_column). The lumps
 * rise, and a slower noise turns them a little, so they roll and do not
 * slide; the lobes are a few to a burst whatever its size, and rise
 * slowly. At the ellipsoid's rim there is nothing, whatever counts.
 */
static inline mtl_burst_at_t
mtl_burst_at(float x, float y, float z, float ex, float ey, float ez, float age, float life, float col, unsigned int seed)
{
	const float k = 1.0f / mtl_burst_lump(age), rise = mtl_burst_rise(age);
	const float qx = x * k, qy = y * k, qz = z * k - rise;
	const float w = mtl_burst_noise(qx * 0.6f + 11.0f, qy * 0.6f + 3.0f, qz * 0.6f + rise * 0.5f, seed + 7u) - 0.5f;
	const float lobe = mtl_burst_lobes(ex, ey, ez, age, seed);
	const float u = mtl_clamp01(age / ((life > 0.1f) ? life : 0.1f));
	const float rim = MTL_BURST_SQRT(ex * ex + ey * ey + ez * ez);
	const float r = mtl_burst_reach(ex, ey, ez, col, u);
	mtl_burst_at_t o;
	float inside;

	o.n = mtl_burst_fbm(qx + 1.3f * w, qy - 1.1f * w, qz + 0.9f * w, seed);
	inside = mtl_burst_inside(r, o.n, lobe, age, life);
	o.dens = mtl_burst_density(r, o.n, lobe, age, life) * mtl_burst_thin(inside, age) * mtl_clamp01((1.0f - rim) * 6.0f);
	o.heat = mtl_burst_heat(r, o.n, inside, age);
	o.heat *= 1.0f - mtl_burst_out(age);   /* TASK461: the fire goes out, and what is left is smoke */
	o.r = r;
	return o;
}


/*
 * The colour of smoke at r of the ellipsoid's radius and up of its height
 * (-1 its bottom, 1 its top) where the noise is n, in a room of this light,
 * lit from inside by what burns there (c): soot, dark and a little cold.
 * The lumps that stand out take the room's light and the clefts between
 * them take little of it, the top more than the bottom, and the side
 * that faces the burst's middle has the light of what still burns there
 * at that age, warm and weak, and none once it is cold: smoke has a shape
 * and is no flat stain, and in a dark room it is dark.
 */
static inline mtl_burst_rgb_t
mtl_burst_smoke(float n, float r, float up, mtl_burst_rgb_t light, mtl_burst_rgb_t c, float age)
{
	const float open = 0.3f + 0.9f * mtl_clamp01((r - 0.35f) * 1.7f);
	const float k = open * (0.7f + 0.6f * n) * (0.72f + 0.4f * ((up > -1.0f) ? ((up < 1.0f) ? up : 1.0f) : -1.0f));
	float g = 0.55f * mtl_clamp01((mtl_burst_cool(age) - 0.3f) * 1.43f) * mtl_clamp01(1.15f - 1.5f * r);
	mtl_burst_rgb_t o;

	g *= 1.0f - mtl_burst_out(age);   /* TASK461: nothing burns in the middle any more */
	o.r = 0.20f * (k * light.r + 0.5f * c.r + g);
	o.g = 0.205f * (k * light.g + 0.5f * c.g + 0.55f * g);
	o.b = 0.215f * (k * light.b + 0.5f * c.b + 0.18f * g);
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

/*
 * TASK459: a burst in a mirror. The samples that a mirror's ray takes on
 * its way through a burst: few, since the mirror is water that moves or
 * worn metal and shows the burst small; the first is moved by the pixel's
 * grain, so the steps show as grain and not as rings.
 */
#define MTL_BURST_MIRROR_STEPS 10

/*
 * The stretch of a ray inside a burst, from t0 to t1 along the ray, for the
 * ray o + t d in the ellipsoid's own space, whose rim is at 1: qa = d . d,
 * qb = o . d, qc = o . o - 1. It starts at the ray's start when that is
 * inside, and stops at end, where the ray met the first thing: a burst
 * behind a wall is not in the mirror. t1 = t0 = 0 for a ray that misses
 * the burst, leaves it behind or ends before it, and for no number.
 */
typedef struct
{
	float t0, t1;
} mtl_burst_span_t;

static inline mtl_burst_span_t
mtl_burst_span(float qa, float qb, float qc, float end)
{
	mtl_burst_span_t s = { 0.0f, 0.0f };
	const float disc = qb * qb - qa * qc;
	float root;

	if (!(disc > 0.0f) || !(qa > 0.0f) || !(end > 0.0f))
	{
		return s;
	}

	root = MTL_BURST_SQRT(disc);
	s.t0 = (-qb - root) / qa;
	s.t1 = (-qb + root) / qa;
	s.t0 = (s.t0 > 0.0f) ? s.t0 : 0.0f;
	s.t1 = (s.t1 < end) ? s.t1 : end;

	if (!(s.t1 > s.t0))
	{
		s.t0 = s.t1 = 0.0f;
	}

	return s;
}

/*
 * TASK461 (docs/runbook/TASK461.md): where a bolt hit. The game's own is a
 * ball of 48 faces; in its place hot light that splashes flat on the face
 * and dies within the game's three tenths of a second: a small white
 * middle for an instant and short tongues along the face away from it,
 * uneven in their number, width, length and run, in the bolt's colour.
 * The light has a room of its own: within MTL_HIT_REACH units of the hit
 * along the face and MTL_HIT_HIGH above it, a place of that room is x, y
 * along the face and z above it, each 0 at the hit and 1 at the room's
 * end, where there is nothing, so the room shows as no edge. Where no
 * face was hit the same light faces the eye, smaller, on both sides of
 * its plane.
 */
#ifdef __METAL_VERSION__
#define MTL_HIT_ATAN2 atan2
#else
#define MTL_HIT_ATAN2 atan2f
#endif

#define MTL_HIT_REACH 12.0f
#define MTL_HIT_HIGH 4.0f

/* of them where no face was hit */
#define MTL_HIT_FREE_REACH 0.6f
#define MTL_HIT_FREE_HIGH 0.5f

/* the game frees its ball at the third tenth of a second (CL_AddExplosions, ex_misc with four frames) */
#define MTL_HIT_LIFE 0.3f

/* the samples along a ray through the light's room */
#define MTL_HIT_STEPS 12

/* the light of a unit of full glow along a ray, before the sum is held under 1 (mtl_hit_cover) */
#define MTL_HIT_GAIN 3.5f

/* what the light hides of the picture behind it, of what it covers; the rest of it is added, so a spark under it shows */
#define MTL_HIT_HIDES 0.7f

/* what rm_burst_u's m0.w says (header/rm_burst.h's RM_BURST_HIT_FACE and RM_BURST_HIT_FREE) */
#define MTL_HIT_FACE 1
#define MTL_HIT_FREE 2

/* a smooth noise around a circle, 0..1: turn is the place around it, 1 once around, cells its lumps, which close the circle */
static inline float
mtl_hit_ring(float turn, int cells, unsigned int seed)
{
	const float at = (turn - MTL_FLOOR(turn)) * (float)cells;
	const float f = MTL_FLOOR(at);
	const int i = (int)f % cells, k = (i + 1) % cells;

	return mtl_burst_mix(mtl_burst_hash(i, cells, 0, seed), mtl_burst_hash(k, cells, 0, seed), mtl_burst_ease(at - f));
}

/* how much of the light is left at an age: all at first, nothing from MTL_HIT_LIFE on, and it lands there without a step */
static inline float
mtl_hit_left(float age)
{
	const float t = mtl_clamp01(1.0f - age / MTL_HIT_LIFE);

	return (age >= 0.0f) ? t * t : 0.0f;
}

/* how far a tongue's head has run at an age, of its length: half at once, all of it within a tenth of a second, ever slower */
static inline float
mtl_hit_head(float age)
{
	const float t = 1.0f - mtl_clamp01(age / 0.1f);

	return 0.5f + 0.5f * (1.0f - t * t);
}

/* how far its foot has left the middle, of its length: from 0.05 s on, so the tongue comes off the hit and is no ray */
static inline float
mtl_hit_foot(float age)
{
	return 0.7f * mtl_burst_ease(mtl_clamp01((age - 0.05f) / 0.2f));
}

/*
 * The white of the middle at an age, 0..1: all of it for 0.06 s, gone at
 * 0.12 s. The game makes its ball a tenth of a second old at the most
 * when a view first shows it, so the first picture of a hit has the white
 * whatever that age is, and it stays two to seven sixtieths of a second.
 */
static inline float
mtl_hit_young(float age)
{
	return mtl_clamp01((0.12f - age) / 0.06f);
}

/* the light's pool at the middle at an age, 0..1: all of it for 0.05 s, gone at 0.18 s */
static inline float
mtl_hit_pool(float age)
{
	return mtl_clamp01((0.18f - age) / 0.13f);
}

/*
 * The tongues of a hit: the circle around it is cut into sectors, eight to
 * twelve of them by the seed, turned by the seed. Each sector has one
 * tongue, somewhere in it, of its own width, length and strength, or
 * none: three in ten have none, the first always has one. Most are thin
 * and short, a few broad or long. So a hit has some tongues, at uneven
 * distances, and is no star. At turn around the hit, 1 once around:
 * across is 1 on the tongue's middle line and 0 at its side and past it,
 * len how far it reaches, of the room, strong how bright it is.
 */
typedef struct
{
	float across;
	float len;
	float strong;
} mtl_hit_tongue_t;

static inline mtl_hit_tongue_t
mtl_hit_tongue(float turn, unsigned int seed)
{
	const int n = 8 + (int)(seed % 5u);
	const float at = turn + mtl_burst_hash(0, 0, 1, seed);
	const float in = (at - MTL_FLOOR(at)) * (float)n;
	const int i = (int)MTL_FLOOR(in) % n;
	const float off = in - MTL_FLOOR(in) - (0.3f + 0.4f * mtl_burst_hash(i, 1, 1, seed));
	const float thin = mtl_burst_hash(i, 2, 1, seed), shrt = mtl_burst_hash(i, 3, 1, seed);
	mtl_hit_tongue_t t;

	t.len = 0.35f + 0.65f * shrt * shrt;
	/*
	 * 0.88 to 1.6, as one sum: as 1.6 times a sum of its own the shader compiler multiplies it out itself and marks
	 * the product "fast", which check-ref-metal refuses in the built library (as mtl_burst_skin says)
	 */
	t.strong = 0.88f + 0.72f * mtl_burst_hash(i, 5, 1, seed);
	t.across = ((i == 0) || (mtl_burst_hash(i, 4, 1, seed) > 0.3f)) ?
		mtl_clamp01(1.0f - ((off < 0.0f) ? -off : off) / (0.16f + 0.3f * thin)) : 0.0f;
	return t;
}

typedef struct
{
	float glow;   /* how much light is there; 0: none */
	float heat;   /* 0: the bolt's own colour; 1: white */
} mtl_hit_at_t;

/* the light at a place of its room (z may be under the plane where no face was hit: both sides are one) at an age, for a hit's seed */
static inline mtl_hit_at_t
mtl_hit_at(float x, float y, float z, float age, unsigned int seed)
{
	const float a = (age > 0.0f) ? age : 0.0f;
	const float h = (z < 0.0f) ? -z : z;
	const float r = MTL_BURST_SQRT(x * x + y * y);
	const float left = mtl_hit_left(age);
	mtl_hit_tongue_t t;
	mtl_hit_at_t o;
	float turn, head, foot, tongue, torn, rim, pool, up, hot, warm;

	o.glow = 0.0f;
	o.heat = 0.0f;

	if (!(r < 1.0f) || !(h < 1.0f) || !(left > 0.0f))
	{
		return o;
	}

	up = (1.0f - h) * (1.0f - h);

	/* the place around the middle; a tongue bends as it runs */
	turn = ((r > 1.0e-5f) ? MTL_HIT_ATAN2(y, x) : 0.0f) * 0.15915494f + 0.5f +
		0.05f * (mtl_burst_noise(r * 5.0f, 0.5f, 0.5f, seed + 5u) - 0.5f);
	t = mtl_hit_tongue(turn, seed);
	head = t.len * mtl_hit_head(a);
	foot = t.len * mtl_hit_foot(a);

	/* it narrows to its head, ends there without a line, and is torn, the more the farther out: spatter, no ray */
	tongue = mtl_clamp01((t.across - 0.75f * r / t.len) * 2.5f) * mtl_clamp01((head - r) / (0.3f * head)) *
		mtl_clamp01((r - foot) * 10.0f + 1.0f);
	torn = mtl_clamp01(1.9f * mtl_burst_noise(x * 9.0f + 3.0f, y * 9.0f + 8.0f, a * 5.0f, seed + 3u) + 0.7f - 1.1f * r / t.len);
	tongue *= t.strong * torn * up * MTL_BURST_EXP(-3.0f * h);

	/* the middle: a small pool of light flat on the face, its rim ragged; it shrinks and is gone at once */
	rim = (0.12f + 0.15f * mtl_hit_ring(turn, 5, seed + 4u) + 0.12f * mtl_hit_ring(turn, 13, seed + 6u)) *
		(0.5f + 0.5f * mtl_hit_pool(a));
	pool = 2.5f * mtl_clamp01((rim - r) / (0.25f * rim)) * up * mtl_hit_pool(a);

	o.glow = left * (pool + tongue);

	if (o.glow > 0.0f)
	{
		/* white at the hit while it is young, the bolt's colour at the pool's rim and toward a tongue's head */
		hot = mtl_clamp01(1.5f - 2.0f * r / rim) * (0.35f + 0.65f * mtl_hit_young(a));
		warm = mtl_clamp01(1.0f - r / (0.6f * t.len)) * (0.4f + 0.6f * mtl_hit_young(a));
		o.heat = (pool * hot + tongue * warm) / (pool + tongue);
	}

	return o;
}

/*
 * The colour of a heat for a bolt's tint, 0 the blaster's orange, 1 the
 * green and 2 the blue of the addons' bolts (the skin the game gives the
 * ball): the tint's own at no heat, white at 1; on the way there the
 * strongest part stays, the next rises first and the weakest last, as
 * hot metal goes from orange through yellow to white.
 */
static inline mtl_burst_rgb_t
mtl_hit_colour(float heat, int tint)
{
	const float w = mtl_clamp01(heat), w2 = w * w, w3 = w2 * w;
	mtl_burst_rgb_t c;

	if (tint == 1)
	{
		c.r = 0.2f + 0.8f * w2;
		c.g = 1.0f;
		c.b = 0.16f + 0.84f * w3;
	}
	else if (tint == 2)
	{
		c.r = 0.24f + 0.76f * w2;
		c.g = 0.52f + 0.48f * w;
		c.b = 1.0f;
	}
	else if (tint == 3)
	{
		/* the game's flash: a yellow white */
		c.r = 1.0f;
		c.g = 0.82f + 0.18f * w;
		c.b = 0.3f + 0.7f * w3;
	}
	else
	{
		c.r = 1.0f;
		c.g = 0.44f + 0.56f * w;
		c.b = 0.06f + 0.94f * w3;
	}

	return c;
}

/* what a ray's sum of glow covers of the picture, 0..1: it never reaches 1, so a sum of many is no flat blot */
static inline float
mtl_hit_cover(float sum)
{
	return (sum > 0.0f) ? (1.0f - MTL_BURST_EXP(-sum)) : 0.0f;
}

/*
 * How much of the light is there at a pixel whose level stands under
 * units behind the face's plane: all of it on the face and before it,
 * none where the level is 4.5 units behind the plane or more. Past the
 * face's edge there is no face to light, and no light hangs in the air.
 */
static inline float
mtl_hit_backed(float under)
{
	return mtl_clamp01(1.0f - (under - 1.5f) / 3.0f);
}

/*
 * The stretch of the ray o + t d, in the room's own space, inside the room:
 * low <= z <= 1 (low 0 over a face, -1 where none was hit) and within 1 of
 * its axis, from the ray's start and no further than end. t1 = t0 = 0 for
 * a ray that misses the room and for no number.
 */
static inline mtl_burst_span_t
mtl_hit_span(float ox, float oy, float oz, float dx, float dy, float dz, float low, float end)
{
	const float qa = dx * dx + dy * dy, qb = ox * dx + oy * dy, qc = ox * ox + oy * oy - 1.0f;
	mtl_burst_span_t s = { 0.0f, 0.0f };
	float t0 = 0.0f, t1 = end, a, b;

	/* from under the room nothing of it is seen: the light lies on the side of the face that was hit */
	if (!(oz >= low))
	{
		return s;
	}

	if (qa > 1.0e-12f)
	{
		const float disc = qb * qb - qa * qc;

		if (!(disc > 0.0f))
		{
			return s;
		}

		a = (-qb - MTL_BURST_SQRT(disc)) / qa;
		b = (-qb + MTL_BURST_SQRT(disc)) / qa;
		t0 = (a > t0) ? a : t0;
		t1 = (b < t1) ? b : t1;
	}
	else if (!(qc < 0.0f))
	{
		return s;
	}

	if ((dz > 1.0e-6f) || (dz < -1.0e-6f))
	{
		a = (low - oz) / dz;
		b = (1.0f - oz) / dz;
		t0 = (((a < b) ? a : b) > t0) ? ((a < b) ? a : b) : t0;
		t1 = (((a < b) ? b : a) < t1) ? ((a < b) ? b : a) : t1;
	}
	else if (!(oz > low) || !(oz < 1.0f))
	{
		return s;
	}

	if (t1 > t0)
	{
		s.t0 = t0;
		s.t1 = t1;
	}

	return s;
}

#endif
