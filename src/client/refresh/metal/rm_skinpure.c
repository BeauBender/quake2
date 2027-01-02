/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin's detail up close (TASK437): the pictures that get it, and what
 * is made of one on the player's machine (header/rm_skin.h).
 *
 * =======================================================================
 */

#include <stdlib.h>
#include <string.h>

#include "header/rm_skin.h"
#include "header/rm_md5.h"

const rm_skin_row_t rm_skin_rows[] = {
	{ "models/weapons/v_rail/skin.pcx", 308, 181, 0x65effd2a3d63b19full, NULL },
	{ "models/weapons/v_rail/md5/skin.png", 256, 256, 0xf179d9790cace20full, NULL },
	{ "models/weapons/v_rail/md5/skin_glow.png", 256, 256, 0xceffd5341e8cb6a9ull, "models/weapons/v_rail/md5/skin.png" },
	{ NULL, 0, 0, 0ull, NULL }
};

const rm_skin_row_t *
rm_skin_row(const char *name, int w, int h, const unsigned char *rgba, unsigned long long *sum)
{
	const rm_skin_row_t *r = rm_skin_rows;

	while (name && r->name && strcmp(r->name, name))
	{
		r++;
	}

	if (!name || !r->name || !rgba)
	{
		return (name && r->name) ? r : NULL;
	}

	*sum = rm_md5_sum(RM_MD5_SUM, rgba, (long)w * h * 4);
	return ((r->w == w) && (r->h == h) && (r->sum == *sum)) ? r : NULL;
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

/* the texels about texel i of pad, four bytes each, that m does not mask: how many, and of each colour the sum, the least and the most */
static int
rm_skin_about(const unsigned char *pad, const unsigned char *m, int w, int h, int i, int *sum, unsigned char *lo, unsigned char *hi)
{
	int x, y, c, n = 0;

	for (y = i / w - 1; y <= i / w + 1; y++)
	{
		for (x = i % w - 1; x <= i % w + 1; x++)
		{
			if ((x < 0) || (x >= w) || (y < 0) || (y >= h) || (m && m[y * w + x]))
			{
				continue;
			}

			for (c = 0; c < 3; c++)
			{
				const unsigned char v = pad[(y * w + x) * 4 + c];

				sum[c] += v;
				lo[c] = (v < lo[c]) ? v : lo[c];
				hi[c] = (v > hi[c]) ? v : hi[c];
			}

			n++;
		}
	}

	return n;
}

int
rm_skin_make(const unsigned char *rgba, const unsigned char *mask, int w, int h, int glow, unsigned char *lo,
		unsigned char *hi)
{
	const int n = w * h;
	unsigned char *pad = malloc((size_t)n * 6), *m = pad ? pad + n * 4 : NULL, *m2 = pad ? pad + n * 5 : NULL;
	unsigned char l[3] = { 0, 0, 0 }, u[3] = { 0, 0, 0 };
	int i, c, pass, cnt, sum[3];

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
			sum[0] = sum[1] = sum[2] = 0;
			cnt = m[i] ? rm_skin_about(pad, m, w, h, i, sum, l, u) : 0;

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

		memcpy(l, p, 3);
		memcpy(u, p, 3);
		sum[0] = sum[1] = sum[2] = 0;
		rm_skin_about(pad, NULL, w, h, i, sum, l, u);
		memcpy(lo + i * 4, l, 3);
		memcpy(hi + i * 4, u, 3);
		lo[i * 4 + 3] = 255;
		hi[i * 4 + 3] = (unsigned char)((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);
	}

	free(pad);
	return 1;
}
