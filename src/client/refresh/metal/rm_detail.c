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
 * A wall's detail up close (TASK432): which textures have one, the
 * The pure part of a wall's detail up close (TASK432): header/rm_detail.h
 * says what each function does. The C library alone.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "header/rm_detail.h"

#define SIDE MTL_DETAIL_SIZE
#define AT(x, y) ((((y) & (SIDE - 1)) * SIDE) + ((x) & (SIDE - 1)))   /* the picture repeats */

/* the textures that have detail, without "textures/" and extension; the other walls come after the first looks right */
static const struct
{
	const char *name;
	int material;
} detail_textures[] = {
	{ "e1u1/metal2_1", RM_DETAIL_RUST },
};

int
rm_detail_material(const char *name)
{
	static const char dir[] = "textures/";
	size_t i;

	if (!name || strncasecmp(name, dir, sizeof(dir) - 1))
	{
		return RM_DETAIL_NONE;
	}

	name += sizeof(dir) - 1;

	for (i = 0; i < sizeof(detail_textures) / sizeof(detail_textures[0]); i++)
	{
		const size_t len = strlen(detail_textures[i].name);

		if (!strncasecmp(name, detail_textures[i].name, len) && (!name[len] || (name[len] == '.')))
		{
			return detail_textures[i].material;
		}
	}

	return RM_DETAIL_NONE;
}

float
rm_detail_strength(float v, float max)
{
	return !(v > 0.0f) ? 0.0f : (v > max) ? max : v;
}

/* an integer's hash (the finalizer of MurmurHash3, public domain) */
static unsigned
detail_hash(unsigned h)
{
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return h;
}

/* 0 to 1, the i-th number of seed */
static float
detail_rand(unsigned seed, unsigned i)
{
	return (float)(detail_hash(detail_hash(i * 0x27d4eb2du ^ seed) + seed) & 0xffffu) / 65535.0f;
}

/* smooth noise, 0 to 1, of cells to the picture's side: the grid repeats with it */
static float
detail_noise(int x, int y, int cells, unsigned seed)
{
	const float fx = ((float)x + 0.5f) * (float)cells / SIDE, fy = ((float)y + 0.5f) * (float)cells / SIDE;
	const int ix = (int)fx, iy = (int)fy, jx = (ix + 1) % cells, jy = (iy + 1) % cells;
	float tx = fx - (float)ix, ty = fy - (float)iy, a, b;

	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);
	a = detail_rand(seed, (unsigned)(iy * cells + ix));
	a += tx * (detail_rand(seed, (unsigned)(iy * cells + jx)) - a);
	b = detail_rand(seed, (unsigned)(jy * cells + ix));
	b += tx * (detail_rand(seed, (unsigned)(jy * cells + jx)) - b);
	return a + ty * (b - a);
}

/* octaves of it, each twice as fine and half as strong, 0 to 1 */
static float
detail_octaves(int x, int y, int cells, int octaves, unsigned seed)
{
	float sum = 0.0f, all = 0.0f, w = 1.0f;

	for (; octaves > 0; octaves--, cells *= 2, w *= 0.5f, seed += 101u)
	{
		sum += w * detail_noise(x, y, cells, seed);
		all += w;
	}

	return sum / all;
}

static float
detail_step(float from, float to, float v)
{
	const float t = mtl_clamp01((v - from) / (to - from));

	return t * t * (3.0f - 2.0f * t);
}

/* rust where this is high: 0 to 1, and how much of it there is at a texel */
static float
detail_patches(int x, int y)
{
	return detail_octaves(x & (SIDE - 1), y & (SIDE - 1), 6, 5, 11u);
}

static float
detail_rust(float patch)
{
	return detail_step(0.49f, 0.54f, patch);
}

/* pits with a ragged rim, deepest in the middle, most of them where there is rust: the height h (in texels) and the colour c */
static void
detail_pits(float *h, float *c, int n, float least, float most, unsigned seed)
{
	int i, x, y;

	for (i = 0; i < n; i++)
	{
		const float big = detail_rand(seed, (unsigned)i * 3u + 2u), r = least + (most - least) * big * big * big;
		const int cx = (int)(detail_rand(seed, (unsigned)i * 3u) * SIDE), cy = (int)(detail_rand(seed, (unsigned)i * 3u + 1u) * SIDE);
		const int reach = (int)(1.5f * r) + 1;
		const float deep = 0.12f + 0.88f * detail_rust(detail_patches(cx, cy));

		for (y = -reach; y <= reach; y++)
		{
			for (x = -reach; x <= reach; x++)
			{
				const int at = AT(cx + x, cy + y);
				const float wide = r * (0.5f + detail_noise(at % SIDE, at / SIDE, 128, seed + 1u));
				const float d = deep * mtl_clamp01(1.0f - (float)(x * x + y * y) / (wide * wide));

				h[at] -= 0.5f * r * d;
				c[at] -= 0.5f * d;
			}
		}
	}
}

/* fine scratches, most of them nearly upright: a groove with bright bare metal in it */
static void
detail_scratches(float *h, float *c, int n, unsigned seed)
{
	int i, k;

	for (i = 0; i < n; i++)
	{
		const unsigned at = (unsigned)i * 5u;
		const float turn = detail_rand(seed, at) - 0.5f;
		const float a = 1.5708f + 5.0f * turn * turn * turn * 2.0f, dx = cosf(a), dy = sinf(a);
		const int len = 30 + (int)(150.0f * detail_rand(seed, at + 1u));
		const float x0 = detail_rand(seed, at + 2u) * SIDE, y0 = detail_rand(seed, at + 3u) * SIDE;
		const float deep = 0.3f + 0.7f * detail_rand(seed, at + 4u);

		for (k = 0; k < len; k++)
		{
			/* it thins towards both ends; each step covers the two texels beside the line */
			const float w = deep * mtl_clamp01(4.0f * (float)((k < len - k) ? k : len - k) / (float)len);
			const float x = x0 + dx * (float)k, y = y0 + dy * (float)k, f = x - floorf(x);
			const int ix = (int)floorf(x), iy = (int)floorf(y);

			h[AT(ix, iy)] -= 0.5f * w * (1.0f - f);
			h[AT(ix + 1, iy)] -= 0.5f * w * f;
			c[AT(ix, iy)] += 0.6f * w * (1.0f - f);
			c[AT(ix + 1, iy)] += 0.6f * w * f;
		}
	}
}

/*
 * The n numbers of v (-1 to 1, more is cut) as channel k of out, 128 for 0,
 * with the mean taken off and what rounding and the cut leave of it spread
 * one step a texel, so the bytes' mean is exactly 128.
 */
static void
detail_bytes(const float *v, int n, unsigned char *out, int k)
{
	double mean = 0.0;
	long off = 0;
	int i;

	for (i = 0; i < n; i++)
	{
		mean += v[i];
	}

	mean /= n;

	for (i = 0; i < n; i++)
	{
		float b = 128.0f + 127.0f * (v[i] - (float)mean);

		b = (b < 1.0f) ? 1.0f : (b > 255.0f) ? 255.0f : b;
		out[i * 4 + k] = (unsigned char)(b + 0.5f);
		off += out[i * 4 + k] - 128;
	}

	/* far steps spread them over the picture, and a prime reaches every texel of a side that is no multiple of it */
	for (i = 0; off; i = (i + ((n % 7919) ? 7919 : 1)) % n)
	{
		unsigned char *b = &out[i * 4 + k];

		if ((off > 0) && (*b > 1))
		{
			(*b)--;
			off--;
		}
		else if ((off < 0) && (*b < 255))
		{
			(*b)++;
			off++;
		}
	}
}

int
rm_detail_picture(unsigned char *rgba)
{
	const int n = SIDE * SIDE;
	float *h = malloc((size_t)n * 3 * sizeof(float)), *c, *s;
	int x, y, i;

	if (!h)
	{
		return 0;
	}

	c = h + n;
	s = c + n;

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			const float patch = detail_patches(x, y), grain = detail_octaves(x, y, 64, 3, 23u);
			/* rust where patch is high; its rim is a step, as paint that flakes off */
			const float rust = detail_rust(patch);
			const float rim = rust * (1.0f - rust) * 4.0f;
			const float crust = detail_octaves(x, y, 24, 4, 37u);

			i = y * SIDE + x;
			h[i] = -1.6f * rust + rust * 5.0f * (crust - 0.5f) + (1.5f + 1.5f * rust) * (grain - 0.5f);
			c[i] = 0.5f * (patch - 0.5f) - 0.16f * rust + 0.9f * rust * (crust - 0.5f) + 0.8f * (grain - 0.5f) - 0.25f * rim;
		}
	}

	detail_pits(h, c, 1100, 1.5f, 5.5f, 51u);
	detail_scratches(h, c, 60, 67u);
	detail_bytes(c, n, rgba, 0);

	for (i = 0; i < n; i++)
	{
		s[i] = 0.5f * (h[AT(i % SIDE + 1, i / SIDE)] - h[AT(i % SIDE - 1, i / SIDE)]);
	}

	detail_bytes(s, n, rgba, 1);

	for (i = 0; i < n; i++)
	{
		s[i] = 0.5f * (h[AT(i % SIDE, i / SIDE + 1)] - h[AT(i % SIDE, i / SIDE - 1)]);
	}

	detail_bytes(s, n, rgba, 2);

	for (i = 0; i < n; i++)
	{
		s[i] = 0.12f * h[i];
	}

	detail_bytes(s, n, rgba, 3);
	free(h);
	return 1;
}

/* how high white stands over black, in texels of the wall */
#define SHAPE_HEIGHT 2.5f

int
rm_detail_shapes(const unsigned char *rgba, int w, int h, unsigned char *out)
{
	float *l, *s;
	int x, y, k, pass;
	const size_t n = ((w > 0) && (h > 0)) ? (size_t)w * (size_t)h : 0;

	l = n ? malloc(n * 2 * sizeof(float)) : NULL;

	if (!l)
	{
		return 0;
	}

	s = l + n;

	for (k = 0; k < (int)n; k++)
	{
		l[k] = (0.299f * rgba[k * 4] + 0.587f * rgba[k * 4 + 1] + 0.114f * rgba[k * 4 + 2]) / 255.0f;
		out[k * 4 + 2] = 0;
		out[k * 4 + 3] = 255;
	}

	/* softened across, then Sobel's three rows (1 2 1) and its step: the same pass for both directions */
	for (pass = 0; pass < 2; pass++)
	{
		for (y = 0; y < h; y++)
		{
			for (x = 0; x < w; x++)
			{
				float sum = 0.0f;
				int a, b;

				for (b = -1; b <= 1; b++)
				{
					/* the step -1 0 1 of a softened (1 2 1) / 4 row is -1 -2 0 2 1 */
					for (a = -2; a <= 2; a++)
					{
						static const float step[5] = { -1.0f, -2.0f, 0.0f, 2.0f, 1.0f };
						const int dx = pass ? b : a, dy = pass ? a : b;
						const int px = ((x + dx) % w + w) % w, py = ((y + dy) % h + h) % h;

						sum += step[a + 2] * (b ? 1.0f : 2.0f) * l[(size_t)py * (size_t)w + (size_t)px];
					}
				}

				s[(size_t)y * (size_t)w + (size_t)x] = SHAPE_HEIGHT * sum / 32.0f;
			}
		}

		detail_bytes(s, (int)n, out, pass);
	}

	free(l);
	return 1;
}
