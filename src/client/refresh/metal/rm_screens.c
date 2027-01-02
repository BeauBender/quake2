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
 * The screens of the game (TASK449), the pure part: header/rm_detail.h
 * says what each function does. The C library alone.
 *
 * =======================================================================
 */


#include <string.h>

#include "header/rm_detail.h"
#include <strings.h>

/*
 * The screens of the maps of the first two units, found by looking through
 * every wall texture that they use (docs/runbook/TASK449.md has the list,
 * and what was left out). The glass was read off each picture by hand. A
 * chain's frames come one after the other.
 */
static const rm_screen_t screens[] = {
	/* a terminal whose text runs, five frames: the tube over its console */
	{ "e1u1/+0comp10_1", 5540, 0x8ca56b4ff5b78d4eull, 64, 64, 1, { { 0, 3, 64, 37 } } },
	{ "e1u1/+1comp10_1", 5540, 0x6850d247c2b1c318ull, 64, 64, 1, { { 0, 3, 64, 37 } } },
	{ "e1u1/+2comp10_1", 5540, 0xe87dcb0d3c051153ull, 64, 64, 1, { { 0, 3, 64, 37 } } },
	{ "e1u1/+3comp10_1", 5540, 0x2740bea80a243814ull, 64, 64, 1, { { 0, 3, 64, 37 } } },
	{ "e1u1/+4comp10_1", 5540, 0x07956dfb6b119b40ull, 64, 64, 1, { { 0, 3, 64, 37 } } },
	/* the same terminal, its text still */
	{ "e1u1/comp3_1", 5540, 0x891dc7362521407aull, 64, 64, 1, { { 0, 3, 64, 37 } } },
	/* the emblem, a whole tile */
	{ "e1u1/comp3_3", 5540, 0x3b6aa774c9a01acaull, 64, 64, 1, { { 2, 8, 62, 55 } } },
	/* a plan of machines over cables, and one of a ship over a console */
	{ "e1u1/comp3_4", 5540, 0x69801d286824cc49ull, 64, 64, 1, { { 2, 8, 62, 31 } } },
	{ "e1u1/comp3_7", 5540, 0x787c37966667af5full, 64, 64, 1, { { 2, 8, 62, 31 } } },
	/* three charts, a whole tile each */
	{ "e1u1/comp3_8", 5540, 0x0568047e01d61c92ull, 64, 64, 1, { { 2, 8, 62, 55 } } },
	{ "e1u1/comp5_2", 5540, 0xa22253c776db2c17ull, 64, 64, 1, { { 2, 8, 62, 55 } } },
	{ "e1u1/comp5_3", 5540, 0x05c1d0e88a9cb497ull, 64, 64, 1, { { 2, 8, 62, 55 } } },
	/* a tube with a label alone, over a console */
	{ "e1u1/comp5_4", 5540, 0x17109e482b2825dfull, 64, 64, 1, { { 2, 8, 62, 31 } } },
	/* the map of the base; the grid to its right is no part of it */
	{ "e1u1/basemap", 43620, 0x8839280570092e3cull, 256, 128, 1, { { 2, 5, 190, 122 } } },
	/* the three signs that blink, lit and dark, and their base, which is never lit */
	{ "e1u1/+0cgrate1_1", 2820, 0xfb8b690f99aa1afdull, 64, 32, 1, { { 11, 9, 54, 22 } } },
	{ "e1u1/+1cgrate1_1", 2820, 0x479da8a3b543a344ull, 64, 32, 1, { { 11, 9, 54, 22 } } },
	{ "e1u1/+0cgrate2_1", 2820, 0xc4b48cb4c97d1263ull, 64, 32, 1, { { 11, 9, 54, 22 } } },
	{ "e1u1/+1cgrate2_1", 2820, 0xdffc28ef937589f0ull, 64, 32, 1, { { 11, 9, 54, 22 } } },
	{ "e1u1/+0cgrate3_1", 2820, 0xf9c5e99764bc08f5ull, 64, 32, 1, { { 11, 9, 54, 22 } } },
	{ "e1u1/+1cgrate3_1", 2820, 0x930360e051e5bf20ull, 64, 32, 1, { { 11, 9, 54, 22 } } },
	{ "e1u1/cgrbase1_1", 5540, 0xb554887556a8e238ull, 64, 64, 1, { { 11, 9, 54, 22 } } },
};

#define SCREENS ((int)(sizeof(screens) / sizeof(screens[0])))

int
rm_screen_count(void)
{
	return SCREENS;
}

const rm_screen_t *
rm_screen(int row)
{
	return ((row >= 0) && (row < SCREENS)) ? &screens[row] : NULL;
}

int
rm_screen_row(const char *name)
{
	static const char dir[] = "textures/";
	int i;

	if (!name || strncasecmp(name, dir, sizeof(dir) - 1))
	{
		return -1;
	}

	name += sizeof(dir) - 1;

	for (i = 0; i < SCREENS; i++)
	{
		const size_t len = strlen(screens[i].name);

		if (!strncasecmp(name, screens[i].name, len) && (!name[len] || (name[len] == '.')))
		{
			return i;
		}
	}

	return -1;
}

int
rm_screen_listed(const char *name, long size, unsigned long long sum)
{
	const rm_screen_t *s = rm_screen(rm_screen_row(name));

	return s && (s->size == size) && (s->sum == sum);
}

int
rm_screen_same(const char *name, const unsigned char *rgba, int w, int h, const unsigned char *texels, const unsigned *palette)
{
	const rm_screen_t *s = rm_screen(rm_screen_row(name));

	return s && rm_detail_alike(rgba, w, h, texels, palette, s->w, s->h);
}

void
rm_screen_glass(int row, rm_detail_t *d)
{
	const rm_screen_t *s = rm_screen(row);
	int i;

	if (!s)
	{
		return;
	}

	d->on = MTL_GB_SCREEN;
	d->nrivets = 2 * s->nrects;

	for (i = 0; i < s->nrects; i++)
	{
		d->rivets[2 * i][0] = (float)s->rects[i].x0 / (float)s->w;
		d->rivets[2 * i][1] = (float)s->rects[i].y0 / (float)s->h;
		d->rivets[2 * i + 1][0] = (float)s->rects[i].x1 / (float)s->w;
		d->rivets[2 * i + 1][1] = (float)s->rects[i].y1 / (float)s->h;
	}
}

void
rm_screen_light(int row, const unsigned char *rgba, int w, int h, unsigned char *out)
{
	const rm_screen_t *s = rm_screen(row);
	rm_detail_t d;
	int x, y, i;

	memset(&d, 0, sizeof(d));
	rm_screen_glass(row, &d);

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			const unsigned char *in = &rgba[((size_t)y * (size_t)w + (size_t)x) * 4];
			unsigned char *px = &out[((size_t)y * (size_t)w + (size_t)x) * 4];
			const float u = ((float)x + 0.5f) / (float)w, v = ((float)y + 0.5f) / (float)h;
			mtl_rgba_t t, c;
			float lit = 0.0f;

			t.r = (float)in[0] / 255.0f;
			t.g = (float)in[1] / 255.0f;
			t.b = (float)in[2] / 255.0f;
			t.a = 1.0f;

			for (i = 0; s && (i < s->nrects); i++)
			{
				if (mtl_gb_screen_in(u, v, d.rivets[2 * i][0], d.rivets[2 * i][1], d.rivets[2 * i + 1][0], d.rivets[2 * i + 1][1]))
				{
					lit = mtl_gb_screen_lit((t.r > t.g) ? ((t.r > t.b) ? t.r : t.b) : ((t.g > t.b) ? t.g : t.b));
				}
			}

			c = mtl_gb_screen(t);
			px[0] = (unsigned char)(c.r * lit * 255.0f + 0.5f);
			px[1] = (unsigned char)(c.g * lit * 255.0f + 0.5f);
			px[2] = (unsigned char)(c.b * lit * 255.0f + 0.5f);
			px[3] = 255;
		}
	}
}
