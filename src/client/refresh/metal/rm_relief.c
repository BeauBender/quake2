/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * The worked shape of a wall (TASK429, second part), see header/rm_relief.h.
 * The numbers are places in the original game's textures, read off by hand:
 * where a bar begins, how wide a hole is. Nothing of the pictures is here.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "common/mtl_shader_math.h"
#include "common/mtl_detail_math.h"
#include "common/mtl_relief_math.h"
#include "header/rm_relief.h"

/* the wall is made no lighter than this for what its shapes take: a grate with real gaps is a darker wall, and no paler one */
#define RM_RELIEF_MORE 1.0f

#define DENSITY ((int)MTL_DETAIL_DENSITY)

/*
 * A louvred grate in a frame, between two rails; above and below them the
 * open slots, half of each in this repeat of the picture and half in the next.
 */
static const rm_relief_shape_t ggrat4_2[] = {
	{ RM_RELIEF_FLAT, -2.0f, -7.5f, 130.0f, 5.5f, -0.7f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },      /* the slotted strip lies a little back */
	{ RM_RELIEF_FLAT, 1.9f, -3.2f, 4.1f, 3.2f, -4.0f, 0.0f, 0.35f, 20, 1, 6.4f, 0.0f },       /* the slots */
	{ RM_RELIEF_FLAT, -2.0f, 8.6f, 130.0f, 10.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },      /* the gap under the upper rail */
	{ RM_RELIEF_RIB, -2.0f, 5.4f, 130.0f, 8.8f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 120.4f, 130.0f, 122.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },   /* and under the lower one */
	{ RM_RELIEF_RIB, -2.0f, 117.3f, 130.0f, 120.5f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -0.5f, 9.0f, 0.5f, 120.0f, -0.9f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },       /* the seam to the next panel */
	{ RM_RELIEF_FLAT, 4.6f, 23.8f, 123.2f, 111.4f, 0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },      /* the frame */
	{ RM_RELIEF_FLAT, 8.0f, 27.6f, 119.6f, 108.4f, -2.6f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },     /* what is behind the slats */
	{ RM_RELIEF_SLAT, 8.2f, 31.6f, 119.4f, 35.3f, 0.2f, -1.7f, 0.5f, 1, 15, 0.0f, 5.0f },
	{ RM_RELIEF_SLAT, 8.2f, 27.0f, 119.4f, 30.3f, 0.2f, -1.4f, 0.5f, 1, 1, 0.0f, 0.0f },
};

/* the same wall with thick round bars, far apart, in place of the slats, and moss on them */
static const rm_relief_shape_t ggrat4_1[] = {
	{ RM_RELIEF_FLAT, -2.0f, -7.5f, 130.0f, 5.5f, -0.7f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 1.9f, -3.2f, 4.1f, 3.2f, -4.0f, 0.0f, 0.35f, 20, 1, 6.4f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 8.6f, 130.0f, 10.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, -2.0f, 5.4f, 130.0f, 8.8f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 120.4f, 130.0f, 122.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, -2.0f, 117.3f, 130.0f, 120.5f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -0.5f, 9.0f, 0.5f, 120.0f, -0.9f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 4.6f, 24.2f, 123.4f, 111.0f, 0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 8.4f, 28.4f, 119.4f, 108.4f, -2.8f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 8.6f, 31.7f, 119.2f, 35.3f, 0.4f, -1.2f, 0.3f, 1, 13, 0.0f, 6.0f },
};

/* two sunk plates between two strips with a row of holes in each */
static const rm_relief_shape_t grate2_5[] = {
	{ RM_RELIEF_FLAT, 11.2f, -2.0f, 53.4f, 66.0f, -0.9f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },       /* the plates */
	{ RM_RELIEF_FLAT, 11.2f, -1.5f, 53.4f, -0.3f, -1.9f, 0.0f, 0.4f, 1, 2, 0.0f, 32.0f },      /* the gap over each */
	{ RM_RELIEF_RIB, 11.2f, -0.2f, 53.4f, 1.5f, -0.3f, -0.9f, 0.3f, 1, 2, 0.0f, 32.0f },       /* and its upper edge, turned out */
	{ RM_RELIEF_FLAT, -0.6f, -2.0f, 0.5f, 66.0f, -1.0f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },        /* the seam to the next strip */
	{ RM_RELIEF_RIB, 0.9f, -2.0f, 3.6f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 59.8f, -2.0f, 63.2f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 9.0f, -2.0f, 11.3f, 66.0f, 0.5f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 53.3f, -2.0f, 55.6f, 66.0f, 0.5f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 5.9f, 1.8f, 8.2f, 4.2f, -4.0f, 0.0f, 0.35f, 1, 10, 0.0f, 6.45f },
	{ RM_RELIEF_FLAT, 56.3f, 1.8f, 58.7f, 4.2f, -4.0f, 0.0f, 0.35f, 1, 10, 0.0f, 6.45f },
};

/* the plate under and over the two grates, whose slots are half in this picture and half in theirs: the strip and the slots are as there */
static const rm_relief_shape_t grate2_2[] = {
	{ RM_RELIEF_FLAT, -2.0f, -7.5f, 66.0f, 5.5f, -0.7f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 1.9f, -3.2f, 4.1f, 3.2f, -4.0f, 0.0f, 0.35f, 10, 1, 6.4f, 0.0f },
	{ RM_RELIEF_FLAT, 2.0f, 11.6f, 62.4f, 55.4f, 0.5f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },         /* a low rim */
	{ RM_RELIEF_FLAT, 4.2f, 13.6f, 60.6f, 53.6f, -0.5f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },        /* and the plate in it */
};

/* floor3_1 and floor1_6: plates on a point, with a groove between them */
static const rm_relief_shape_t diamonds[] = {
	{ RM_RELIEF_NET, 8.4f, 0.4f, 1.15f, 0.0f, -0.6f, 0.0f, 0.5f, 1, 1, 16.0f, 16.0f },
};

/* metal2_2 and metl5b_1: a large plate with eight bolts, which the table of rm_detail.c has */
static const rm_relief_shape_t bolted[] = {
	{ RM_RELIEF_FLAT, -0.6f, -2.0f, 0.5f, 130.0f, -0.7f, 0.0f, 0.7f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, -0.6f, 130.0f, 0.5f, -0.7f, 0.0f, 0.7f, 1, 1, 0.0f, 0.0f },
};

#define SHAPES(a) a, (int)(sizeof(a) / sizeof(a[0]))

static const rm_relief_t reliefs[RM_RELIEF_COUNT] = {
	/* shapes, deep, high, bend, plate, whole, rivet, collar, painted */
	{ NULL, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0.0f, 0.0f },
	{ SHAPES(ggrat4_2), 4.0f, 1.0f, 0.5f, 0.0f, 0, 1.0f, 0.0f, 0.0f },
	{ SHAPES(ggrat4_1), 4.0f, 1.0f, 0.5f, 0.0f, 0, 1.0f, 0.0f, 0.0f },
	{ SHAPES(grate2_5), 4.0f, 0.8f, 0.0f, 1.0f, 0, 1.0f, 0.0f, 0.0f },
	{ SHAPES(grate2_2), 4.0f, 0.8f, 0.0f, 1.0f, 0, 1.0f, 0.0f, 0.0f },
	{ SHAPES(diamonds), 1.0f, 0.4f, 0.0f, 0.0f, 1, 1.0f, 0.0f, 0.0f },
	{ SHAPES(bolted), 1.5f, 0.8f, 0.0f, 1.0f, 0, 1.7f, 4.1f, 0.6f },
	{ NULL, 0, 0.8f, 0.8f, 0.0f, 0.0f, 1, 1.0f, 0.0f, 0.5f },
	{ SHAPES(bolted), 1.5f, 1.0f, 0.0f, 0.4f, 0, 1.7f, 4.1f, 0.9f },
};

const rm_relief_t *
rm_relief(int row)
{
	return ((row > RM_RELIEF_NONE) && (row < RM_RELIEF_COUNT)) ? &reliefs[row] : NULL;
}

static float
relief_rand(unsigned seed, unsigned i)
{
	return (float)(mtl_detail_hash(mtl_detail_hash(i * 0x27d4eb2du ^ seed) + seed) & 0xffffu) / 65535.0f;
}

/* smooth noise, -1 to 1, one number each step units; it repeats with the wall, whose sides step has to divide */
static float
relief_noise(float u, float v, int w, int h, int step, unsigned seed)
{
	const int nx = w / step, ny = h / step;
	const float fx = u / (float)step, fy = v / (float)step;
	const int ix = (int)floorf(fx), iy = (int)floorf(fy);
	float tx = fx - (float)ix, ty = fy - (float)iy, n[4];
	int k;

	for (k = 0; k < 4; k++)
	{
		const int x = ((ix + (k & 1)) % nx + nx) % nx, y = ((iy + (k >> 1)) % ny + ny) % ny;

		n[k] = relief_rand(seed, (unsigned)(y * nx + x));
	}

	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);
	n[0] += tx * (n[1] - n[0]);
	n[2] += tx * (n[3] - n[2]);
	return 2.0f * (n[0] + ty * (n[2] - n[0])) - 1.0f;
}

/* the height that one shape gives a place x, y from its rectangle's corner; in: how much of the place it has */
static float
relief_shape(const rm_relief_shape_t *s, float x, float y, float *in)
{
	const float w = s->x1 - s->x0, h = s->y1 - s->y0;
	const float ex = (x < w - x) ? x : w - x, ey = (y < h - y) ? y : h - y, e = (ex < ey) ? ex : ey;

	*in = mtl_detail_step(-0.5f * s->soft, 0.5f * s->soft, e);

	if (s->kind == RM_RELIEF_RIB)
	{
		const float across = (w > h) ? 2.0f * y / h - 1.0f : 2.0f * x / w - 1.0f, a = 1.0f - across * across;

		return s->low + (s->h - s->low) * sqrtf((a > 0.0f) ? a : 0.0f);
	}

	if (s->kind == RM_RELIEF_SLAT)
	{
		const float t = mtl_clamp01(y / h), lip = mtl_clamp01((t - 0.72f) / 0.28f);

		/* it leans out, and its lower edge is turned over */
		return s->low + (s->h - s->low) * (t * 1.1f - 0.1f * t * t) - 0.25f * lip * lip;
	}

	return s->h;
}

/* the net of grooves over the whole wall: both its sides are a whole number of dx long */
static void
relief_net(const rm_relief_shape_t *s, int w, int h, const float *warp, float *z)
{
	const int W = w * DENSITY, n = W * h * DENSITY, across = w / (int)s->dx, down = h / (int)s->dx;
	int i;

	for (i = 0; i < n; i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2], v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2 + 1];
		const float a = (u + v - s->x0) / s->dx, b = (u - v - s->y0) / s->dx, fa = a - floorf(a), fb = b - floorf(b);
		/* from the nearest groove's middle, across it */
		const float from = ((fabsf(fa - 0.5f) > fabsf(fb - 0.5f)) ? 0.5f - fabsf(fa - 0.5f) : 0.5f - fabsf(fb - 0.5f)) * s->dx * 0.7071f;
		/* trodden down and filled with dirt here, as deep as it was made there */
		const float left = 0.65f + 0.35f * relief_noise(u, v, w, h, 8, 13u) + 0.15f * relief_noise(u, v, w, h, 2, 17u);
		const float in = mtl_clamp01(left) * (1.0f - mtl_detail_step(0.5f * (s->x1 - s->soft), 0.5f * (s->x1 + s->soft), from));
		/* the plate between four of them, by its middle: the same one over the wall's edges */
		const float ca = s->x0 + (floorf(a) + 0.5f) * s->dx, cb = s->y0 + (floorf(b) + 0.5f) * s->dx;
		const float mu = 0.5f * (ca + cb), mv = 0.5f * (ca - cb);
		const int ix = (int)floorf(2.0f * mu / s->dx + 0.25f), iy = (int)floorf(2.0f * mv / s->dx + 0.25f);
		const unsigned own = mtl_detail_hash((unsigned)(((iy % (2 * down)) + 2 * down) % (2 * down) * 256 + ((ix % (2 * across)) + 2 * across) % (2 * across)) + 977u);
		const float plate = 0.14f * (mtl_detail_rand(own, 0) - 0.5f) + 0.05f * (mtl_detail_rand(own, 1) - 0.5f) * (u - mu) +
			0.05f * (mtl_detail_rand(own, 2) - 0.5f) * (v - mv);

		z[i] += plate + in * (s->h - plate - z[i]);
	}
}

/* a cubic B-spline of a picture that repeats: a smooth height from its few texels */
static float
relief_spline(const float *v, int w, int h, float x, float y)
{
	const int ix = (int)floorf(x), iy = (int)floorf(y);
	float wx[4], wy[4], sum = 0.0f;
	int i, k;

	for (k = 0; k < 2; k++)
	{
		const float t = k ? y - (float)iy : x - (float)ix, s = 1.0f - t;
		float *o = k ? wy : wx;

		o[0] = s * s * s / 6.0f;
		o[1] = (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
		o[2] = (3.0f * s * s * s - 6.0f * s * s + 4.0f) / 6.0f;
		o[3] = t * t * t / 6.0f;
	}

	for (i = 0; i < 16; i++)
	{
		const int px = ((ix - 1 + (i & 3)) % w + w) % w, py = ((iy - 1 + (i >> 2)) % h + h) % h;

		sum += wx[i & 3] * wy[i >> 2] * v[py * w + px];
	}

	return sum;
}

/* from a to the nearest repeat of b */
static float
relief_apart(float a, float b, float period)
{
	const float d = a - b;

	return d - period * floorf(d / period + 0.5f);
}

/* how much of a place is a painted rivet or the shadow under one */
static float
relief_rivet(const rm_relief_wall_t *wall, float u, float v)
{
	float most = 0.0f;
	int i;

	for (i = 0; i < wall->nrivets; i++)
	{
		const float x = relief_apart(u, wall->rivets[i * 2], (float)wall->w) / wall->rivet;
		const float y = relief_apart(v, wall->rivets[i * 2 + 1] + 0.25f * wall->rivet, (float)wall->h) / wall->rivet;
		const float in = 1.0f - mtl_detail_step(1.5f, 1.8f, sqrtf(x * x + y * y));

		most = (in > most) ? in : most;
	}

	return most;
}

/* one shape, one of its repeats at px, py, put over the heights z; warp: where each place of the wall is moved to */
static void
relief_put(const rm_relief_shape_t *s, int w, int h, float px, float py, float more, const float *warp, float *z)
{
	const int W = w * DENSITY, H = h * DENSITY;
	const float round = 0.5f * s->soft + 0.35f;   /* the edge, and how far a place is moved */
	const int x0 = (int)floorf((px - round) * MTL_DETAIL_DENSITY), x1 = (int)ceilf((px + s->x1 - s->x0 + round) * MTL_DETAIL_DENSITY);
	const int y0 = (int)floorf((py - round) * MTL_DETAIL_DENSITY), y1 = (int)ceilf((py + s->y1 - s->y0 + round) * MTL_DETAIL_DENSITY);
	int x, y;

	for (y = y0; y < y1; y++)
	{
		for (x = x0; x < x1; x++)
		{
			/* the picture repeats: what goes over its edge is there on the other side */
			const int at = ((y % H + H) % H) * W + (x % W + W) % W;
			float in;
			const float to = relief_shape(s, ((float)x + 0.5f) / MTL_DETAIL_DENSITY + warp[at * 2] - px,
					((float)y + 0.5f) / MTL_DETAIL_DENSITY + warp[at * 2 + 1] - py, &in);

			if (in > 0.0f)
			{
				z[at] += in * (to + more - z[at]);
			}
		}
	}
}

/* n numbers a place of a picture that repeats, blurred over reach texels each way, in place; row is room for the longer side */
static void
relief_blur(float *v, int n, int w, int h, int reach, float *row)
{
	const float all = 1.0f / (float)((reach + 1) * (reach + 1));
	int pass, i, j, k, a;

	for (pass = 0; pass < 2; pass++)
	{
		const int len = pass ? h : w, lines = pass ? w : h, step = pass ? w : 1, next = pass ? 1 : w;

		for (i = 0; i < lines; i++)
		{
			for (k = 0; k < n; k++)
			{
				for (j = 0; j < len; j++)
				{
					row[j] = 0.0f;

					for (a = -reach; a <= reach; a++)
					{
						const int at = ((j + a) % len + len) % len;

						row[j] += v[((i * next) + at * step) * n + k] * (float)(reach + 1 - abs(a)) * all;
					}
				}

				for (j = 0; j < len; j++)
				{
					v[((i * next) + j * step) * n + k] = row[j];
				}
			}
		}
	}
}

/*
 * What the picture's own light and dark says of a wall's shape, added to the
 * heights z: a light place stands out and a dark one lies back, each against
 * the light some units round it. Not under a painted rivet.
 */
static int
relief_painted(const rm_relief_t *r, const rm_relief_wall_t *wall, const float *warp, float *z)
{
	const int w = wall->w * 2, h = wall->h * 2, n = w * h, W = wall->w * DENSITY;
	float *light = malloc(((size_t)n * 2 + (size_t)(w + h)) * sizeof(*light)), *round = light + n;
	int i;

	if (!light)
	{
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		float c[3];

		wall->color(wall->arg, ((float)(i % w) + 0.5f) * 0.5f, ((float)(i / w) + 0.5f) * 0.5f, c);
		light[i] = round[i] = 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2];
	}

	relief_blur(round, 1, w, h, 9, light + n * 2);
	relief_blur(light, 1, w, h, 1, light + n * 2);

	for (i = 0; i < n; i++)
	{
		const float v = 2.2f * (light[i] / ((round[i] > 0.01f) ? round[i] : 0.01f) - 1.0f);

		light[i] = r->painted * ((v < -1.0f) ? -1.0f : (v > 1.0f) ? 1.0f : v) *
			(1.0f - relief_rivet(wall, ((float)(i % w) + 0.5f) * 0.5f, ((float)(i / w) + 0.5f) * 0.5f));
	}

	for (i = 0; i < W * wall->h * DENSITY; i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY + 1.6f * warp[i * 2], v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY + 1.6f * warp[i * 2 + 1];

		z[i] += relief_spline(light, w, h, u * 2.0f - 0.5f, v * 2.0f - 0.5f);
	}

	free(light);
	return 1;
}

/* the ring under each large bolt: a plate of its own, with a worn edge, which a bolt that is gone leaves behind */
static void
relief_collars(const rm_relief_t *r, const rm_relief_wall_t *wall, const float *warp, float *z)
{
	const int W = wall->w * DENSITY, n = W * wall->h * DENSITY;
	int i, k;

	for (i = 0; (r->collar > 0.0f) && (i < n); i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2], v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2 + 1];

		for (k = 0; k < wall->nrivets; k++)
		{
			const float x = relief_apart(u, wall->rivets[k * 2], (float)wall->w), y = relief_apart(v, wall->rivets[k * 2 + 1], (float)wall->h);
			const float far = sqrtf(x * x + y * y);

			if (far < r->collar + 0.7f)
			{
				/* a gap pressed into the plate round it, and the ring, higher on one side: it was never straight */
				const float in = 1.0f - mtl_detail_step(r->collar - 0.45f, r->collar + 0.05f, far);
				const float gap = (1.0f - in) * (1.0f - mtl_detail_step(r->collar, r->collar + 0.7f, far));
				const float turn = (float)k * 2.4f, tip = 0.07f * (x * cosf(turn) + y * sinf(turn)) / r->collar;

				z[i] += in * (0.42f + 2.0f * tip - 0.6f * z[i]) - 0.25f * gap;
			}
		}
	}
}

float *
rm_relief_heights(const rm_relief_t *r, const rm_relief_wall_t *wall)
{
	const int w = wall->w, h = wall->h, W = w * DENSITY, n = W * h * DENSITY;
	float *z = calloc((size_t)n, sizeof(*z)), *warp = malloc((size_t)n * 2 * sizeof(*warp));
	int i, nx, ny;

	/* worn edges: each place is moved a little, by lumps of a unit and of four */
	for (i = 0; warp && (i < n); i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY, v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY;

		warp[i * 2] = 0.05f * relief_noise(u, v, w, h, 1, 3u) + 0.16f * relief_noise(u, v, w, h, 4, 5u);
		warp[i * 2 + 1] = 0.05f * relief_noise(u, v, w, h, 1, 7u) + 0.16f * relief_noise(u, v, w, h, 4, 11u);
	}

	if (!z || !warp || ((r->painted > 0.0f) && !relief_painted(r, wall, warp, z)))
	{
		free(z);
		free(warp);
		return NULL;
	}

	for (i = 0; i < r->nshapes; i++)
	{
		const rm_relief_shape_t *s = &r->shapes[i];
		const int row = (s->nx > 1) || (s->ny > 1);

		if (s->kind == RM_RELIEF_NET)
		{
			relief_net(s, w, h, warp, z);
			continue;
		}

		for (ny = 0; ny < s->ny; ny++)
		{
			for (nx = 0; nx < s->nx; nx++)
			{
				/* each of a row of them is a little out of its place, and not as far out as the next */
				const unsigned own = mtl_detail_hash((unsigned)(i * 4096 + ny * 64 + nx));
				const float dx = (s->nx > 1) ? 0.3f * (mtl_detail_rand(own, 0) - 0.5f) : 0.0f;
				const float dy = (s->ny > 1) ? 0.3f * (mtl_detail_rand(own, 1) - 0.5f) : 0.0f;

				relief_put(s, w, h, s->x0 + (float)nx * s->dx + dx, s->y0 + (float)ny * s->dy + dy,
						row ? 0.3f * (mtl_detail_rand(own, 2) - 0.5f) : 0.0f, warp, z);
			}
		}
	}

	relief_collars(r, wall, warp, z);

	for (i = 0; i < n; i++)
	{
		z[i] = (z[i] < -r->deep) ? -r->deep : (z[i] > r->high) ? r->high : z[i];
	}

	free(warp);
	return z;
}

/* the lean of the heights at a texel, to the right and down, in units a unit */
static void
relief_lean(const float *z, int W, int H, int x, int y, float *right, float *down)
{
	*right = (z[y * W + (x + 1) % W] - z[y * W + (x + W - 1) % W]) * 0.5f * MTL_DETAIL_DENSITY;
	*down = (z[((y + 1) % H) * W + x] - z[((y + H - 1) % H) * W + x]) * 0.5f * MTL_DETAIL_DENSITY;
}

int
rm_relief_plain(const rm_relief_t *r, const rm_relief_wall_t *wall, const float *heights, unsigned char *plain)
{
	const int w = wall->w, h = wall->h, W = w * 2, H = h * 2, n = W * H, k = DENSITY / 2;
	float *room = malloc(((size_t)n * 16 + (size_t)(W + H)) * sizeof(*room));
	float *own = room, *far = room + n * 4, *round = room + n * 8, *shade = room + n * 9, *want = room + n * 10, *have = room + n * 13, *row = room + n * 16;
	int i, x, y, c;

	if (!room)
	{
		return 0;
	}

	/* the picture's colour, how level the wall is there, and the mean height */
	for (i = 0; i < n; i++)
	{
		const int x0 = (i % W) * k, y0 = (i / W) * k;
		float level = 0.0f, mean = 0.0f;

		wall->color(wall->arg, ((float)(i % W) + 0.5f) * 0.5f, ((float)(i / W) + 0.5f) * 0.5f, &own[i * 4]);

		for (y = 0; y < k; y++)
		{
			for (x = 0; x < k; x++)
			{
				float right, down;

				relief_lean(heights, w * DENSITY, h * DENSITY, x0 + x, y0 + y, &right, &down);
				level += (right * right + down * down < 0.1f) ? 1.0f : 0.0f;
				mean += heights[(y0 + y) * w * DENSITY + x0 + x];
			}
		}

		round[i] = mean / (float)(k * k);
		level *= 1.0f / (float)(k * k);
		/* a hole's floor is not the wall's colour, and of a shape that the picture itself says all is */
		level = (r->painted > 0.0f) ? 1.0f : level * mtl_clamp01(2.4f + round[i]);
		own[i * 4 + 3] = 0.002f + 0.998f * level * (1.0f - relief_rivet(wall, ((float)(i % W) + 0.5f) * 0.5f, ((float)(i / W) + 0.5f) * 0.5f));

		for (c = 0; c < 3; c++)
		{
			far[i * 4 + c] = own[i * 4 + c] * own[i * 4 + 3];
			want[i * 3 + c] = own[i * 4 + c];
		}

		far[i * 4 + 3] = own[i * 4 + 3];
	}

	relief_blur(far, 4, W, H, (wall->nrivets > 0) ? 16 : 7, row);
	relief_blur(round, 1, W, H, 3, row);

	for (i = 0; i < n; i++)
	{
		const int x0 = (i % W) * k, y0 = (i / W) * k;

		shade[i] = 0.0f;

		for (y = 0; y < k; y++)
		{
			for (x = 0; x < k; x++)
			{
				const float z = heights[(y0 + y) * w * DENSITY + x0 + x];
				float right, down;

				relief_lean(heights, w * DENSITY, h * DENSITY, x0 + x, y0 + y, &right, &down);
				shade[i] += mtl_relief_shade(-z, z - round[i], 0.0f, down).light / (float)(k * k);
			}
		}

		if (r->painted > 0.0f)
		{
			/* its painted light and dark is a shape now: a part of it goes */
			const float a = own[i * 4] + own[i * 4 + 1] + own[i * 4 + 2], b = (far[i * 4] + far[i * 4 + 1] + far[i * 4 + 2]) / far[i * 4 + 3];
			const float f = sqrtf(sqrtf((b + 0.02f) / (a + 0.02f))), even = (f < 0.75f) ? 0.75f : (f > 1.35f) ? 1.35f : f;

			for (c = 0; c < 3; c++)
			{
				own[i * 4 + c] *= even;
			}
		}

		for (c = 0; c < 3; c++)
		{
			own[i * 4 + c] = own[i * 4 + 3] * own[i * 4 + c] + (1.0f - own[i * 4 + 3]) * far[i * 4 + c] / far[i * 4 + 3];
			have[i * 3 + c] = own[i * 4 + c] * shade[i];
		}
	}

	relief_blur(want, 3, W, H, 14, row);
	relief_blur(have, 3, W, H, 14, row);

	for (i = 0; i < n; i++)
	{
		const float a = want[i * 3] + want[i * 3 + 1] + want[i * 3 + 2], b = have[i * 3] + have[i * 3 + 1] + have[i * 3 + 2];
		const float f = (b > 0.001f) ? a / b : 1.0f, more = (f < 0.7f) ? 0.7f : (f > RM_RELIEF_MORE) ? RM_RELIEF_MORE : f;

		for (c = 0; c < 3; c++)
		{
			plain[i * 4 + c] = (unsigned char)(255.0f * mtl_clamp01(own[i * 4 + c] * more) + 0.5f);
		}
	}

	free(room);
	return 1;
}

static unsigned char
relief_byte(float v)
{
	return (unsigned char)(128.5f + 127.0f * ((v < -1.0f) ? -1.0f : (v > 1.0f) ? 1.0f : v));
}

void
rm_relief_shapes(const rm_relief_t *r, int w, int h, const float *heights, unsigned char *shapes)
{
	const int W = w * DENSITY, H = h * DENSITY;
	int x, y;

	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
		{
			unsigned char *t = &shapes[(y * W + x) * 4];
			float right, down;

			relief_lean(heights, W, H, x, y, &right, &down);
			t[0] = relief_byte(right / MTL_RELIEF_STEEP);
			t[1] = relief_byte(down / MTL_RELIEF_STEEP);
			t[3] = (unsigned char)(255.0f * mtl_clamp01((heights[y * W + x] + r->deep) / (r->deep + r->high)) + 0.5f);
		}
	}
}
