/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin's detail up close (TASK437): the pictures that get it, and what
 * is made of one on the player's machine (header/rm_skin.h). No engine
 * state: tests/metal/rm_skin_test.c runs it on the host.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_skin.h"
#include "header/rm_md5.h"

const rm_skin_row_t rm_skin_rows[] = {
	{ "models/weapons/v_rail/skin.pcx", 0, 0, 0ull, NULL },
	{ "models/weapons/v_rail/md5/skin.png", 256, 256, 0ull, NULL },
	{ "models/weapons/v_rail/md5/skin_glow.png", 256, 256, 0ull, "models/weapons/v_rail/md5/skin.png" },
	{ NULL, 0, 0, 0ull, NULL }
};

const rm_skin_row_t *
rm_skin_row(const char *name)
{
	const rm_skin_row_t *r;

	for (r = rm_skin_rows; name && r->name; r++)
	{
		if (!strcmp(r->name, name))
		{
			return r;
		}
	}

	return NULL;
}

int
rm_skin_is(const rm_skin_row_t *row, int w, int h, const unsigned char *rgba, unsigned long long *sum)
{
	*sum = ((w > 0) && (h > 0)) ? rm_md5_sum(RM_MD5_SUM, rgba, (long)w * h * 4) : 0;
	return row && (row->w == w) && (row->h == h) && (row->sum == *sum);
}

void
rm_skin_mask(const unsigned char *rgba, int w, int h, unsigned char *mask)
{
	const int n = w * h;
	int i, k, pass, changed;

	memset(mask, 0, (size_t)n);
	mask[0] = 1;

	/* forward and backward until nothing joins: a few rounds for an atlas's ground */
	do
	{
		changed = 0;

		for (pass = 0; pass < 2; pass++)
		{
			for (k = 0; k < n; k++)
			{
				const int x = (i = pass ? n - 1 - k : k) % w, y = i / w;

				if (!mask[i] && !memcmp(rgba + i * 4, rgba, 4) && (((x > 0) && mask[i - 1]) || ((x < w - 1) && mask[i + 1]) ||
					((y > 0) && mask[i - w]) || ((y < h - 1) && mask[i + w])))
				{
					mask[i] = changed = 1;
				}
			}
		}
	}
	while (changed);
}

int
rm_skin_make(const unsigned char *rgba, const unsigned char *mask, int w, int h, int glow, unsigned char *lo,
		unsigned char *hi)
{
	const int n = w * h;
	unsigned char *pad = malloc((size_t)n * 6), *m = pad ? pad + n * 4 : NULL, *m2 = pad ? pad + n * 5 : NULL;
	int i, c, x, y, dx, dy, pass;

	if (!pad)
	{
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		const int a = glow ? rgba[i * 4 + 3] : 255;

		for (c = 0; c < 3; c++)
		{
			pad[i * 4 + c] = (unsigned char)((rgba[i * 4 + c] * a + 127) / 255);
		}

		m[i] = mask ? mask[i] : 0;
	}

	/* the colours beside the ground spread into it, a texel a round */
	for (pass = 0; pass < RM_SKIN_PAD; pass++)
	{
		memcpy(m2, m, (size_t)n);

		for (i = 0; i < n; i++)
		{
			int sum[3] = { 0, 0, 0 }, cnt = 0;

			for (dy = -1; m[i] && (dy <= 1); dy++)
			{
				for (dx = -1; dx <= 1; dx++)
				{
					x = i % w + dx;
					y = i / w + dy;

					if ((x >= 0) && (x < w) && (y >= 0) && (y < h) && !m[y * w + x])
					{
						for (c = 0; c < 3; c++)
						{
							sum[c] += pad[(y * w + x) * 4 + c];
						}

						cnt++;
					}
				}
			}

			for (c = 0; cnt && (c < 3); c++)
			{
				pad[i * 4 + c] = (unsigned char)(sum[c] / cnt);
			}

			m2[i] = m[i] && !cnt;
		}

		memcpy(m, m2, (size_t)n);
	}

	for (i = 0; i < n; i++)
	{
		const unsigned char *p = pad + i * 4;

		memcpy(lo + i * 4, p, 3);
		memcpy(hi + i * 4, p, 3);
		lo[i * 4 + 3] = 255;
		hi[i * 4 + 3] = (unsigned char)((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);

		for (dy = -1; dy <= 1; dy++)
		{
			for (dx = -1; dx <= 1; dx++)
			{
				x = i % w + dx;
				y = i / w + dy;

				if ((x < 0) || (x >= w) || (y < 0) || (y >= h))
				{
					continue;
				}

				for (c = 0; c < 3; c++)
				{
					const unsigned char v = pad[(y * w + x) * 4 + c];

					lo[i * 4 + c] = (v < lo[i * 4 + c]) ? v : lo[i * 4 + c];
					hi[i * 4 + c] = (v > hi[i * 4 + c]) ? v : hi[i * 4 + c];
				}
			}
		}
	}

	free(pad);
	return 1;
}

void
rm_skin_light(const float *lum, float *dir)
{
	const float lean = 1.2f, sum = lum[0] + lum[1] + lum[2] + lum[3] + 0.05f;
	float x = 3.0f * (lum[1] - lum[0]) / sum, y = 3.0f * (lum[3] - lum[2]) / sum, len;

	/* a sample that is not a number leans it as far as it goes, and no further */
	x = (x > -lean) ? ((x < lean) ? x : lean) : -lean;
	y = (y > -lean) ? ((y < lean) ? y : lean) : -lean;
	len = sqrtf(x * x + y * y);

	if (len > lean)
	{
		x *= lean / len;
		y *= lean / len;
		len = lean;
	}

	len = sqrtf(len * len + 1.0f);
	dir[0] = x / len;
	dir[1] = y / len;
	dir[2] = 1.0f / len;
}
