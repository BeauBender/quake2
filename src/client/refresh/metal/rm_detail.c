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

#define RIVET 1.6f    /* a rivet's radius */

/*
 * The textures that have detail, without "textures/" and extension; the
 * other walls come after the first looks right. Each is a plate of w x h
 * units whose edges, where the picture repeats, are its seams.
 */
static const struct
{
	const char *name;
	int material;
	int w, h;
	const detail_at_t *rivets;
	int nrivets;
} detail_textures[] = {
	{ "e1u1/metal2_1", RM_DETAIL_RUST, 64, 128, metal2_1_rivets, sizeof(metal2_1_rivets) / sizeof(metal2_1_rivets[0]) },
};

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

/* the wall's picture at a place in parts of it, between its texels as the sampler reads it: the light and dark, and how rusty (red over blue) */
static void
detail_wall(const unsigned char *rgba, int w, int h, float u, float v, float *lum, float *rust)
{
	const float x = u * (float)w - 0.5f, y = v * (float)h - 0.5f, fx = x - floorf(x), fy = y - floorf(y);
	const int ix = (int)floorf(x), iy = (int)floorf(y);
	int k;

	*lum = *rust = 0.0f;

	for (k = 0; k < 4; k++)
	{
		const int px = ((ix + (k & 1)) % w + w) % w, py = ((iy + (k >> 1)) % h + h) % h;
		const unsigned char *t = &rgba[((size_t)py * (size_t)w + (size_t)px) * 4];
		const float part = ((k & 1) ? fx : 1.0f - fx) * ((k >> 1) ? fy : 1.0f - fy);

		*lum += part * (0.299f * t[0] + 0.587f * t[1] + 0.114f * t[2]) / 255.0f;
		*rust += part * mtl_clamp01(2.0f * (float)(t[0] - t[2]) / (float)(t[0] + 1));
	}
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

/* what the wall's picture is multiplied by to have the light and dark want in place of lum, part of the way: its root, less 1 */
static float
detail_repaint(float lum, float want, float part)
{
	return sqrtf(1.0f + part * (want / ((lum > 0.02f) ? lum : 0.02f) - 1.0f)) - 1.0f;
}

unsigned char *
rm_detail_shapes(const char *name, const unsigned char *rgba, int w, int h, int *ow, int *oh)
{
	const int row = detail_row(name);
	const float unit = 1.0f / MTL_DETAIL_DENSITY;
	unsigned char *out;
	float *edge, metal = 0.0f, most = 0.0f;
	int W, H, x, y, i;

	if ((row < 0) || !rgba || (w <= 0) || (h <= 0))
	{
		return NULL;
	}

	W = detail_textures[row].w * (int)MTL_DETAIL_DENSITY;
	H = detail_textures[row].h * (int)MTL_DETAIL_DENSITY;
	out = malloc((size_t)W * (size_t)H * (4 + sizeof(float)));

	if (!out)
	{
		return NULL;
	}

	edge = (float *)(void *)(out + (size_t)W * (size_t)H * 4);

	/* where rust ends: the wall's own colour decides, and noise frays the border, which its texels would leave square */
	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
		{
			const float u = ((float)x + 0.5f) / (float)W, v = ((float)y + 0.5f) / (float)H;
			float lum, rust = 0.0f, part, unused;

			for (i = 0; i < 4; i++)
			{
				/* a little round the place, or the corners of the texels stay */
				detail_wall(rgba, w, h, u + ((i & 1) ? 0.6f : -0.6f) / (float)detail_textures[row].w,
						v + ((i >> 1) ? 0.6f : -0.6f) / (float)detail_textures[row].h, &unused, &part);
				rust += 0.25f * part;
			}

			detail_wall(rgba, w, h, u, v, &lum, &part);
			edge[y * W + x] = detail_step(0.42f, 0.58f, rust + 0.9f * (detail_octaves(x & (SIDE - 1), y & (SIDE - 1), 40, 4, 11u) - 0.5f));
			out[(y * W + x) * 4 + 3] = (unsigned char)(255.0f * mtl_clamp01(lum));
			metal += lum * (1.0f - rust);
			most += 1.0f - rust;
		}
	}

	metal = (most > 0.0f) ? metal / most : 0.3f;   /* the bare metal's mean light and dark */

	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
		{
			const float u = ((float)x + 0.5f) * unit, v = ((float)y + 0.5f) * unit;
			const float *e = edge;
			const float lum = (float)out[(y * W + x) * 4 + 3] / 255.0f;
			/* the plate's seam, half a texel over its edge: a groove with a clean bright lip */
			const float gx = detail_apart(u, 0.0f, (float)detail_textures[row].w);
			const float gy = detail_apart(v, -0.3f, (float)detail_textures[row].h);
			const float g = (fabsf(gx) < fabsf(gy)) ? fabsf(gx) : fabsf(gy);
			const float wall = detail_step(0.1f, 0.3f, g) * (1.0f - detail_step(0.55f, 0.8f, g));
			const float lip = detail_step(0.55f, 0.75f, g) * (1.0f - detail_step(1.4f, 1.7f, g));
			/* the metal stands a little over the rust beside it */
			float sx = -0.35f * (e[y * W + (x + 1) % W] - e[y * W + (x + W - 1) % W]);
			float sy = -0.35f * (e[((y + 1) % H) * W + x] - e[((y + H - 1) % H) * W + x]);
			float dome = 0.0f, rust = e[y * W + x], c = -0.07f * 4.0f * rust * (1.0f - rust);

			if (fabsf(gx) < fabsf(gy))
			{
				sx += 0.9f * wall * ((gx < 0.0f) ? -1.0f : 1.0f);
			}
			else
			{
				sy += 0.9f * wall * ((gy < 0.0f) ? -1.0f : 1.0f);
			}

			rust *= detail_step(0.3f, 1.7f, g);
			c += detail_repaint(lum, 1.7f * metal, lip) + detail_repaint(lum, 0.45f * metal, 1.0f - detail_step(0.15f, 0.5f, g));

			for (i = 0; i < detail_textures[row].nrivets; i++)
			{
				const float dx = detail_apart(u, detail_textures[row].rivets[i].x, (float)detail_textures[row].w);
				const float dy = detail_apart(v, detail_textures[row].rivets[i].y, (float)detail_textures[row].h);
				const float r = sqrtf(dx * dx + dy * dy) / RIVET;

				if (r < 1.5f)
				{
					/* a round head in the metal's colour, lit a little from the upper left as the painter had it, and a dark ring where it meets the plate */
					const float head = 1.0f - detail_step(0.9f, 1.0f, r), ring = detail_step(0.88f, 1.0f, r) * (1.0f - detail_step(1.05f, 1.5f, r));
					const float lit = 1.25f - 0.45f * (dx + dy) / RIVET;

					sx = sx * (1.0f - head) - 0.85f * head * dx / RIVET;
					sy = sy * (1.0f - head) - 0.85f * head * dy / RIVET;
					c = c * (1.0f - head) * (1.0f - ring) + detail_repaint(lum, lit * metal, head) * head +
						detail_repaint(lum, 0.45f * metal, 1.0f) * ring * (1.0f - head);
					dome = (head > dome) ? head : dome;
				}
			}

			out[(y * W + x) * 4] = detail_byte(sx);
			out[(y * W + x) * 4 + 1] = detail_byte(sy);
			out[(y * W + x) * 4 + 2] = (unsigned char)(127.5f * rust * (1.0f - dome) + 255.0f * dome + 0.5f);
			out[(y * W + x) * 4 + 3] = detail_byte(c);
		}
	}

	*ow = W;
	*oh = H;
	return out;
}
