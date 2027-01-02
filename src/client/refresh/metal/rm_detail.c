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
#include "header/rm_md5.h"
#include "header/rm_relief.h"   /* TASK429: the walls with a worked shape */
#include "common/mtl_relief_math.h"

#define SIDE MTL_DETAIL_SIZE
#define AT(x, y) ((((y) & (SIDE - 1)) * SIDE) + ((x) & (SIDE - 1)))   /* the picture repeats */

typedef struct
{
	float x, y;
} detail_at_t;

/* the painted rivets of metal2_1, their middles in the wall's texels from its left and top edge */
static const detail_at_t metal2_1_rivets[] = {
	{ 5.5f, 4.5f }, { 16.5f, 4.2f }, { 27.8f, 4.3f }, { 38.8f, 4.3f }, { 50.6f, 4.3f }, { 60.2f, 4.5f },
	{ 4.4f, 16.0f }, { 5.5f, 26.4f }, { 5.5f, 37.5f }, { 5.5f, 50.4f }, { 5.5f, 61.5f }, { 5.2f, 73.4f }, { 4.4f, 80.0f },
	{ 5.5f, 90.4f }, { 5.5f, 101.5f }, { 5.5f, 120.3f },
	{ 61.3f, 15.5f }, { 59.3f, 26.7f }, { 59.3f, 37.5f }, { 59.3f, 58.7f }, { 59.3f, 69.5f }, { 61.3f, 80.5f },
	{ 59.3f, 90.7f }, { 59.3f, 101.5f }, { 60.0f, 113.3f }, { 59.5f, 123.0f },
	{ 28.3f, 121.8f }, { 38.8f, 122.4f }, { 50.3f, 122.5f },
};

/* metal2_4 is the same plate to the texel down to row 102, and moss below that, which hides the lowest rivets */
static const detail_at_t metal2_4_rivets[] = {
	{ 5.5f, 4.5f }, { 16.5f, 4.2f }, { 27.8f, 4.3f }, { 38.8f, 4.3f }, { 50.6f, 4.3f }, { 60.2f, 4.5f },
	{ 4.4f, 16.0f }, { 5.5f, 26.4f }, { 5.5f, 37.5f }, { 5.5f, 50.4f }, { 5.5f, 61.5f }, { 5.2f, 73.4f }, { 4.4f, 80.0f },
	{ 5.5f, 90.4f }, { 5.5f, 101.5f },
	{ 61.3f, 15.5f }, { 59.3f, 26.7f }, { 59.3f, 37.5f }, { 59.3f, 58.7f }, { 59.3f, 69.5f }, { 61.3f, 80.5f },
	{ 59.3f, 90.7f }, { 59.3f, 101.5f },
};

/* the bolts of metal2_2 and of metl5b_1, 1.7 times as large, each on a ring (rm_relief.c) */
static const detail_at_t bolts[] = {
	{ 10.4f, 11.2f }, { 10.4f, 43.2f }, { 10.4f, 75.4f }, { 10.4f, 107.2f },
	{ 118.6f, 12.4f }, { 118.6f, 44.4f }, { 118.6f, 76.6f }, { 117.4f, 107.6f },
};

#define RIVET 1.6f    /* a rivet's radius */

/*
 * The textures that have detail, without "textures/" and extension. Each is
 * a plate of w x h units whose edges, where the picture repeats, are its
 * seams, but for one whose worked shape is whole (rm_relief.h). A new row
 * comes after the first, whose draw is as it was approved (detail_told).
 */
static const struct
{
	const char *name;
	long size;                /* the original game's .wal, its bytes and rm_md5_sum */
	unsigned long long sum;
	int material;
	int w, h;
	detail_at_t spare;    /* the middle of a strip across and of one down, 10 wide, whose picture covers the seams in the plain picture */
	const detail_at_t *rivets;
	int nrivets;
	int keeps;            /* TASK429: its lower part is not as its upper one (moss): each part of the plain picture stays at its height */
	int relief;           /* TASK429: its worked shape, a row of rm_relief.c; such a wall keeps every part of its picture where it is, and has no spare place */
} detail_textures[] = {
	{ "e1u1/metal2_1", 10980, 0x4a2408bd8bd51f16ull, RM_DETAIL_RUST, 64, 128, { 26.0f, 44.0f },
		metal2_1_rivets, sizeof(metal2_1_rivets) / sizeof(metal2_1_rivets[0]), 0, RM_RELIEF_NONE },
	{ "e1u1/ggrat4_2", 21860, 0x76e2904ebdebc087ull, RM_DETAIL_RUST, 128, 128, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GGRAT4_2 },
	{ "e1u1/ggrat4_1", 21860, 0xcded16f1a405c39eull, RM_DETAIL_RUST, 128, 128, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GGRAT4_1 },
	{ "e1u1/metal3_5", 5540, 0xf15c8ff166689326ull, RM_DETAIL_RUST, 64, 64, { 32.0f, 32.0f }, NULL, 0, 0, RM_RELIEF_NONE },
	{ "e1u1/grate2_5", 5540, 0x52f4e4657800f85cull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GRATE2_5 },
	{ "e1u1/grate2_2", 5540, 0x84fe21195f992a41ull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GRATE2_2 },
	{ "e1u1/floor3_1", 5540, 0xec124d518ab7a2deull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_DIAMONDS },
	{ "e2u3/floor1_6", 5540, 0xc1286b0e0fe4f11aull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_DIAMONDS },
	{ "e2u3/metal2_2", 21860, 0x99dccf88fdd08b34ull, RM_DETAIL_RUST, 128, 128, { 0.0f, 0.0f },
		bolts, sizeof(bolts) / sizeof(bolts[0]), 1, RM_RELIEF_METAL2_2 },
	{ "e2u3/metl10_2", 21860, 0x08609be39baca8a2ull, RM_DETAIL_RUST, 128, 128, { 0.0f, 0.0f },
		bolts, sizeof(bolts) / sizeof(bolts[0]), 1, RM_RELIEF_METAL2_2 },
	{ "e2u3/lead1_2", 10980, 0x8d1180aad123a5b5ull, RM_DETAIL_RUST, 64, 128, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_LEAD1_2 },
	{ "e2u3/metl5b_1", 21860, 0x23a652b2db5053adull, RM_DETAIL_RUST, 128, 128, { 0.0f, 0.0f },
		bolts, sizeof(bolts) / sizeof(bolts[0]), 1, RM_RELIEF_METL5B_1 },
	{ "e1u1/metal2_4", 10980, 0xa5ead682049598b5ull, RM_DETAIL_RUST, 64, 128, { 26.0f, 44.0f },
		metal2_4_rivets, sizeof(metal2_4_rivets) / sizeof(metal2_4_rivets[0]), 1, RM_RELIEF_NONE },
	{ "e1u1/grate1_4", 5540, 0x33824e9427fb8b7dull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GRATE1_4 },
	{ "e1u1/grate1_2", 5540, 0x3779b7910f553c5cull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GRATE1_2 },
	{ "e1u1/grate1_1", 5540, 0x30e68847714c5c3aull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GRATE1_1 },
	{ "e1u1/grate2_7", 5540, 0x49fec59dc1ef0d3aull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GRATE2_7 },
	{ "e1u1/grnx2_7", 5540, 0xae6bbb4b6da52b63ull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GRNX2_7 },
	{ "e1u1/metal3_2", 5540, 0x83228a17389c4dedull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_METAL3_2 },
	{ "e1u1/metal3_3", 5540, 0xbe90b813dbdcaacfull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_METAL3_3 },
	{ "e1u1/rocks19_1", 43620, 0xd628b744bcb215b0ull, RM_DETAIL_RUST, 256, 128, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_ROCKS19_1 },
	{ "e2u3/blum12_1", 21860, 0x359ace5a2f8a8337ull, RM_DETAIL_RUST, 128, 128, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_BLUM12_1 },
	{ "e2u3/blume6_2", 21860, 0xc286b4b5d490efcfull, RM_DETAIL_RUST, 128, 128, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_BLUME6_2 },
	{ "e2u3/green3_3", 10980, 0xe960b61d5e52e208ull, RM_DETAIL_RUST, 64, 128, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_GREEN3_3 },
	{ "e2u3/floor2_7", 5540, 0x4ada6d8a2de74d56ull, RM_DETAIL_RUST, 64, 64, { 0.0f, 0.0f }, NULL, 0, 1, RM_RELIEF_DIAMONDS },
};

_Static_assert(sizeof(detail_textures) / sizeof(detail_textures[0]) == RM_DETAIL_WALLS,
		"RM_DETAIL_WALLS (header/rm_detail.h) is the number of rows of detail_textures");

int
rm_detail_row(int row, rm_detail_row_t *out)
{
	if ((row < 0) || (row >= (int)(sizeof(detail_textures) / sizeof(detail_textures[0]))))
	{
		return 0;
	}

	out->name = detail_textures[row].name;
	out->size = detail_textures[row].size;
	out->sum = detail_textures[row].sum;
	out->w = detail_textures[row].w;
	out->h = detail_textures[row].h;
	out->nrivets = detail_textures[row].nrivets;
	out->relief = detail_textures[row].relief;
	return 1;
}

/* the texture's row, -1 without one */
static int
detail_row(const char *name)
{
	static const char dir[] = "textures/";
	size_t i;

	if (!name || strncasecmp(name, dir, sizeof(dir) - 1))
	{
		return -1;
	}

	name += sizeof(dir) - 1;

	for (i = 0; i < sizeof(detail_textures) / sizeof(detail_textures[0]); i++)
	{
		const size_t len = strlen(detail_textures[i].name);

		if (!strncasecmp(name, detail_textures[i].name, len) && (!name[len] || (name[len] == '.')))
		{
			return (int)i;
		}
	}

	return -1;
}

int
rm_detail_material(const char *name)
{
	const int row = detail_row(name);

	return (row < 0) ? RM_DETAIL_NONE : detail_textures[row].material;
}

int
rm_detail_listed(const char *name, long size, unsigned long long sum)
{
	const int row = detail_row(name);

	return (row >= 0) && (detail_textures[row].size == size) && (detail_textures[row].sum == sum);
}

int
rm_detail_same(const char *name, const unsigned char *rgba, int w, int h, const unsigned char *texels, long size,
	const unsigned *palette)
{
	const int row = detail_row(name);
	double apart = 0.0;
	int tw, th, x, y, k;

	if (row < 0)
	{
		return 0;
	}

	tw = detail_textures[row].w;
	th = detail_textures[row].h;

	if ((w < tw) || (h < th) || (size < (long)tw * th))
	{
		return 0;
	}

	for (y = 0; y < th; y++)
	{
		for (x = 0; x < tw; x++)
		{
			const unsigned char *own = (const unsigned char *)&palette[texels[y * tw + x]];
			/* the picture's texels over this one */
			const int x0 = (int)((long long)x * w / tw), x1 = (int)((long long)(x + 1) * w / tw);
			const int y0 = (int)((long long)y * h / th), y1 = (int)((long long)(y + 1) * h / th);
			double sum[3] = { 0.0, 0.0, 0.0 };
			int px, py;

			for (py = y0; py < y1; py++)
			{
				for (px = x0; px < x1; px++)
				{
					const unsigned char *t = &rgba[((size_t)py * (size_t)w + (size_t)px) * 4];

					for (k = 0; k < 3; k++)
					{
						sum[k] += t[k];
					}
				}
			}

			for (k = 0; k < 3; k++)
			{
				apart += fabs(sum[k] / ((double)(x1 - x0) * (double)(y1 - y0)) - own[k]);
			}
		}
	}

	return apart / (3.0 * tw * th) <= RM_DETAIL_APART;
}

float
rm_detail_strength(float v, float max)
{
	return !(v > 0.0f) ? 0.0f : (v > max) ? max : v;
}

/* 0 to 1, the i-th number of seed */
static float
detail_rand(unsigned seed, unsigned i)
{
	return (float)(mtl_detail_hash(mtl_detail_hash(i * 0x27d4eb2du ^ seed) + seed) & 0xffffu) / 65535.0f;
}

/* smooth noise, 0 to 1, of cells to the picture's side across and down of them down: the grid repeats with it */
static float
detail_grid(int x, int y, int cells, int down, unsigned seed)
{
	const float fx = ((float)x + 0.5f) * (float)cells / SIDE, fy = ((float)y + 0.5f) * (float)down / SIDE;
	const int ix = (int)fx, iy = (int)fy, jx = (ix + 1) % cells, jy = (iy + 1) % down;
	float tx = fx - (float)ix, ty = fy - (float)iy, a, b;

	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);
	a = detail_rand(seed, (unsigned)(iy * cells + ix));
	a += tx * (detail_rand(seed, (unsigned)(iy * cells + jx)) - a);
	b = detail_rand(seed, (unsigned)(jy * cells + ix));
	b += tx * (detail_rand(seed, (unsigned)(jy * cells + jx)) - b);
	return a + ty * (b - a);
}

static float
detail_noise(int x, int y, int cells, unsigned seed)
{
	return detail_grid(x, y, cells, cells, seed);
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

/* shallow pits with a ragged rim: the height h (in texels) and the colour c */
static void
detail_pits(float *h, float *c, int n, float least, float most, unsigned seed)
{
	int i, x, y;

	for (i = 0; i < n; i++)
	{
		const float big = detail_rand(seed, (unsigned)i * 3u + 2u), r = least + (most - least) * big * big * big;
		const int cx = (int)(detail_rand(seed, (unsigned)i * 3u) * SIDE), cy = (int)(detail_rand(seed, (unsigned)i * 3u + 1u) * SIDE);
		const int reach = (int)(1.5f * r) + 1;

		for (y = -reach; y <= reach; y++)
		{
			for (x = -reach; x <= reach; x++)
			{
				const int at = AT(cx + x, cy + y);
				const float wide = r * (0.5f + detail_noise(at % SIDE, at / SIDE, 128, seed + 1u));
				const float d = mtl_clamp01(1.0f - (float)(x * x + y * y) / (wide * wide));

				h[at] -= 0.28f * r * d;
				c[at] -= 0.3f * d;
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

			h[AT(ix, iy)] -= 0.3f * w * (1.0f - f);
			h[AT(ix + 1, iy)] -= 0.3f * w * f;
			c[AT(ix, iy)] += 0.35f * w * (1.0f - f);
			c[AT(ix + 1, iy)] += 0.35f * w * f;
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
rm_detail_picture(int material, unsigned char *rgba)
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
			i = y * SIDE + x;

			if (material == RM_DETAIL_RUST)
			{
				const float grain = detail_octaves(x, y, 64, 3, 23u) - 0.5f, crust = detail_octaves(x, y, 20, 4, 37u) - 0.5f;

				h[i] = 3.2f * crust + 1.6f * grain;
				c[i] = 0.9f * crust + 0.5f * grain;
			}
			else
			{
				/* rolled plate: fine lines up and down, and a broad unevenness that only the colour has */
				const float line = detail_grid(x, y, 256, 6, 71u) + detail_grid(x, y, 128, 10, 73u) - 1.0f;

				h[i] = 0.28f * line;
				c[i] = 0.2f * line + 0.3f * (detail_octaves(x, y, 6, 4, 79u) - 0.5f);
			}
		}
	}

	if (material == RM_DETAIL_RUST)
	{
		detail_pits(h, c, 220, 1.5f, 5.0f, 51u);
	}
	else
	{
		detail_scratches(h, c, 110, 67u);
	}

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

/* from a to the nearest repeat of b */
static float
detail_apart(float a, float b, float period)
{
	const float d = a - b;

	return d - period * floorf(d / period + 0.5f);
}

static unsigned char
detail_byte(float v)
{
	return (unsigned char)(128.5f + 127.0f * ((v < -1.0f) ? -1.0f : (v > 1.0f) ? 1.0f : v));
}

/* the wall's colour at a place in units, between its texels as the sampler reads it */
static void
detail_color(const unsigned char *rgba, int w, int h, int row, float u, float v, float *out)
{
	const float x = u / (float)detail_textures[row].w * (float)w - 0.5f, y = v / (float)detail_textures[row].h * (float)h - 0.5f;
	const float fx = x - floorf(x), fy = y - floorf(y);
	const int ix = (int)floorf(x), iy = (int)floorf(y);
	const int xs[2] = { (ix % w + w) % w, ((ix + 1) % w + w) % w }, ys[2] = { (iy % h + h) % h, ((iy + 1) % h + h) % h };
	int k, i;

	out[0] = out[1] = out[2] = 0.0f;

	for (k = 0; k < 4; k++)
	{
		const int px = xs[k & 1], py = ys[k >> 1];
		const float part = ((k & 1) ? fx : 1.0f - fx) * ((k >> 1) ? fy : 1.0f - fy);

		for (i = 0; i < 3; i++)
		{
			out[i] += part * (float)rgba[((size_t)py * (size_t)w + (size_t)px) * 4 + (size_t)i] / 255.0f;
		}
	}
}

/* TASK429: moss is as dull and as rough as rust, but it is no part of the rust's colour */
static int
detail_mossy(const float *c)
{
	return mtl_relief_moss(c[0], c[1], c[2]) > 0.5f;
}

/* red over blue */
static float
detail_rusty(const float *c)
{
	return mtl_clamp01(2.0f * (c[0] - c[2]) / (c[0] + 0.004f));
}

/* how much of a place is a seam across (x) or down (y) and the rivet there: the painted ones with what is round them */
static void
detail_frame(int row, float u, float v, float *across, float *down, float *rivet, int *which)
{
	const float w = (float)detail_textures[row].w, h = (float)detail_textures[row].h;
	int i;

	*across = 1.0f - detail_step(3.0f, 4.8f, fabsf(detail_apart(u, 0.0f, w)));
	*down = 1.0f - detail_step(3.0f, 4.8f, fabsf(detail_apart(v, -0.3f, h)));
	*rivet = 0.0f;
	*which = 0;

	for (i = 0; i < detail_textures[row].nrivets; i++)
	{
		const float dx = detail_apart(u, detail_textures[row].rivets[i].x, w), dy = detail_apart(v, detail_textures[row].rivets[i].y, h);
		const float in = 1.0f - detail_step(1.8f, 2.7f, sqrtf(dx * dx + dy * dy) / RIVET);

		if (in > *rivet)
		{
			*rivet = in;
			*which = i;
		}
	}
}

/* the wall's colour without seams and rivets: there it has that of a place near by (seams: do those too) */
static void
detail_plain(const unsigned char *rgba, int w, int h, int row, float u, float v, int seams, float *out)
{
	const float pw = (float)detail_textures[row].w, ph = (float)detail_textures[row].h;
	float across, down, rivet, other[3], part;
	int which, i;

	detail_color(rgba, w, h, row, u, v, out);
	detail_frame(row, u, v, &across, &down, &rivet, &which);
	part = rivet;

	if (rivet > 0.0f)
	{
		const detail_at_t *r = &detail_textures[row].rivets[which];

		detail_color(rgba, w, h, row, (r->x < 10.0f) ? u + 9.0f : (r->x > pw - 10.0f) ? u - 9.0f : u,
				(r->y < 10.0f) ? v + 9.0f : (r->y > ph - 10.0f) ? v - 9.0f : v, other);

		for (i = 0; i < 3; i++)
		{
			out[i] += part * (other[i] - out[i]);
		}
	}

	part = (across > down) ? across : down;

	if (seams && (part > 0.0f))
	{
		const float over = detail_apart(v, 0.0f, ph);

		/* where the lower part is not as the upper one, a seam across has what is next to it, on its own side */
		detail_plain(rgba, w, h, row, (across > 0.0f) ? detail_textures[row].spare.x + detail_apart(u, 0.0f, pw) : u,
				!(down > 0.0f) ? v : detail_textures[row].keeps ? ((over < 0.0f) ? -11.0f : 11.0f) - over : detail_textures[row].spare.y + over, 0, other);

		for (i = 0; i < 3; i++)
		{
			out[i] += part * (other[i] - out[i]);
		}
	}
}

/* TASK429: what the draw of a wall with a worked shape is told of it, in the fields that a wall of its class alone uses else */
static void
detail_told(int row, int keeps, int later, rm_detail_t *d)
{
	const rm_relief_t *r = rm_relief(row);

	if (!r)
	{
		d->worn[0] = keeps ? 1.0f : 0.0f;
		d->worn[1] = later ? 1.0f : 0.0f;
		return;
	}

	d->on = d->on ? MTL_RELIEF_ON : 0;
	d->worn[0] = r->deep;
	d->worn[1] = r->high;
	d->worn[2] = r->bend;
	d->worn[3] = r->plate;
	d->worn[4] = (float)r->whole;
	d->worn[5] = r->rivet;
}

void
rm_detail_plate(const char *name, rm_detail_t *d)
{
	const int row = detail_row(name);

	d->nrivets = 0;

	if (row >= 0)
	{
		d->size[0] = (float)detail_textures[row].w;
		d->size[1] = (float)detail_textures[row].h;
		d->nrivets = (detail_textures[row].nrivets < RM_DETAIL_RIVETS) ? detail_textures[row].nrivets : RM_DETAIL_RIVETS;

		if (d->nrivets > 0)
		{
			memcpy(d->rivets, detail_textures[row].rivets, (size_t)d->nrivets * sizeof(d->rivets[0]));
		}

		detail_told(detail_textures[row].relief, detail_textures[row].keeps, row > 0, d);   /* TASK429 */
	}
}

/* TASK429: the wall's colour at a place, for rm_relief_plain */
typedef struct
{
	const unsigned char *rgba;
	int w, h, row;
} detail_from_t;

static void
detail_from(void *arg, float u, float v, float *rgb)
{
	const detail_from_t *f = arg;

	detail_color(f->rgba, f->w, f->h, f->row, u, v, rgb);
}

/* what the rows of rm_detail_wall read and write: each row its own places (rm_relief_rows) */
typedef struct
{
	const rm_detail_wall_t *out;
	float *field, *noise;   /* noise: the part of the field that is noise, of a square of SIDE texels at the most, which it repeats with */
	int row, nw;
} detail_field_t;

static void
detail_noise_rows(void *arg, int from, int to)
{
	const detail_field_t *d = arg;
	int x, y;

	for (y = from; y < to; y++)
	{
		for (x = 0; x < d->nw; x++)
		{
			d->noise[y * d->nw + x] = 0.9f * (detail_octaves(x, y, 40, 4, 11u) - 0.5f);
		}
	}
}

/* how rusty: the plain wall's own colour says it, a little round the place or the corners of its texels stay, and noise frays it */
static void
detail_field_rows(void *arg, int from, int to)
{
	const detail_field_t *d = arg;
	const rm_detail_wall_t *out = d->out;
	const int row = d->row;
	float *field = d->field;
	int x, y, i;

	for (y = from; y < to; y++)
	{
		for (x = 0; x < out->sw; x++)
		{
			const float u = ((float)x + 0.5f) / MTL_DETAIL_DENSITY, v = ((float)y + 0.5f) / MTL_DETAIL_DENSITY;
			float f = d->noise[(y & (SIDE - 1)) * d->nw + (x & (SIDE - 1))], c[3];

			for (i = 0; i < 4; i++)
			{
				detail_color(out->plain, out->pw, out->ph, row, u + ((i & 1) ? 0.6f : -0.6f), v + ((i >> 1) ? 0.6f : -0.6f), c);
				f += 0.25f * detail_rusty(c);
			}

			field[y * out->sw + x] = f;
		}
	}
}

static void
detail_shapes_rows(void *arg, int from, int to)
{
	const detail_field_t *d = arg;
	const rm_detail_wall_t *out = d->out;
	const int row = d->row;
	int x, y;

	for (y = from; y < to; y++)
	{
		for (x = 0; x < out->sw; x++)
		{
			const float *f = d->field;
			const int W = out->sw, H = out->sh;
			unsigned char *t = &out->shapes[(y * W + x) * 4];
			float across, down, rivet;
			int which;

			detail_frame(row, ((float)x + 0.5f) / MTL_DETAIL_DENSITY, ((float)y + 0.5f) / MTL_DETAIL_DENSITY, &across, &down, &rivet, &which);
			t[0] = detail_byte(MTL_DETAIL_FIELD_SLOPE * 0.5f * (f[y * W + (x + 1) % W] - f[y * W + (x + W - 1) % W]));
			t[1] = detail_byte(MTL_DETAIL_FIELD_SLOPE * 0.5f * (f[((y + 1) % H) * W + x] - f[((y + H - 1) % H) * W + x]));
			t[2] = (unsigned char)(255.0f * mtl_clamp01(MTL_DETAIL_FIELD(f[y * W + x])) + 0.5f);
			across = (across > down) ? across : down;
			t[3] = (unsigned char)(255.0f * ((across > rivet) ? across : rivet) + 0.5f);
		}
	}
}

int
rm_detail_wall(const char *name, const unsigned char *rgba, int w, int h, rm_detail_wall_t *out)
{
	const int row = detail_row(name);
	const rm_relief_t *relief = rm_relief((row < 0) ? RM_RELIEF_NONE : detail_textures[row].relief);   /* TASK429 */
	detail_from_t from = { rgba, w, h, row };
	rm_relief_wall_t wall = { 0, 0, detail_from, &from, NULL, 0, 0.0f };
	double sum[2][3] = { { 0 } }, part[2] = { 0 };
	float *field, *heights = NULL;
	int nw, nh, i, k;

	memset(out, 0, sizeof(*out));

	if ((row < 0) || !rgba || (w <= 0) || (h <= 0))
	{
		return 0;
	}

	wall.w = detail_textures[row].w;
	wall.h = detail_textures[row].h;
	wall.rivets = (const float *)detail_textures[row].rivets;
	wall.nrivets = detail_textures[row].nrivets;
	wall.rivet = relief ? RIVET * relief->rivet : RIVET;
	out->pw = detail_textures[row].w * 2;
	out->ph = detail_textures[row].h * 2;
	out->sw = detail_textures[row].w * (int)MTL_DETAIL_DENSITY;
	out->sh = detail_textures[row].h * (int)MTL_DETAIL_DENSITY;
	out->plain = malloc((size_t)out->pw * (size_t)out->ph * 4);
	out->shapes = malloc((size_t)out->sw * (size_t)out->sh * 4);
	nw = (out->sw < SIDE) ? out->sw : SIDE;
	nh = (out->sh < SIDE) ? out->sh : SIDE;
	field = malloc(((size_t)out->sw * (size_t)out->sh + (size_t)nw * (size_t)nh) * sizeof(*field));

	if (relief && out->plain)
	{
		heights = rm_relief_heights(relief, &wall);
	}

	if (!out->plain || !out->shapes || !field || (relief && (!heights ||
		!rm_relief_plain(relief, &wall, heights, out->plain))))
	{
		free(heights);
		free(out->plain);
		free(out->shapes);
		free(field);
		out->plain = out->shapes = NULL;
		return 0;
	}

	for (i = 0; i < out->pw * out->ph; i++)
	{
		float c[3], rust;

		if (relief)
		{
			for (k = 0; k < 3; k++)
			{
				c[k] = (float)out->plain[i * 4 + k] / 255.0f;
			}
		}
		else
		{
			detail_plain(rgba, w, h, row, ((float)(i % out->pw) + 0.5f) * 0.5f, ((float)(i / out->pw) + 0.5f) * 0.5f, 1, c);
		}

		rust = detail_rusty(c);

		for (k = 0; k < 3; k++)
		{
			out->plain[i * 4 + k] = (unsigned char)(255.0f * mtl_clamp01(c[k]) + 0.5f);
			sum[0][k] += c[k] * (1.0f - rust);
			sum[1][k] += detail_mossy(c) ? 0.0f : c[k] * rust;
		}

		out->plain[i * 4 + 3] = (unsigned char)(255.0f * rust + 0.5f);
		part[0] += 1.0f - rust;
		part[1] += detail_mossy(c) ? 0.0f : rust;
	}

	for (k = 0; k < 3; k++)
	{
		const float metal = (part[0] > 0.0) ? (float)(sum[0][k] / part[0]) : 0.3f, rust = (part[1] > 0.0) ? (float)(sum[1][k] / part[1]) : metal;
		const float r = rust / ((metal > 0.01f) ? metal : 0.01f);

		out->tone[k] = metal;
		out->tone[3 + k] = (r < 0.2f) ? 0.2f : (r > 4.0f) ? 4.0f : r;
	}

	/* the field, whose noise is made once for the square it repeats with, and then the shapes by it */
	{
		detail_field_t d = { out, field, field + (size_t)out->sw * (size_t)out->sh, row, nw };

		rm_relief_rows(nh, RM_RELIEF_RUN, &d, detail_noise_rows);
		rm_relief_rows(out->sh, RM_RELIEF_RUN, &d, detail_field_rows);
		rm_relief_rows(out->sh, RM_RELIEF_RUN, &d, detail_shapes_rows);
	}

	if (relief)
	{
		rm_relief_shapes(relief, detail_textures[row].w, detail_textures[row].h, heights, out->shapes);
	}

	free(heights);
	free(field);
	return 1;
}
