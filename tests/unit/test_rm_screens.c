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
 * The screens of the game (TASK449): the table of rm_screens.c, which
 * picture is the game's own, what a draw is told, and the rule of the glass
 * that rm_gbuf.metal shares (common/mtl_gbuf_math.h). tests/check-ref-metal.sh
 * has the mutants.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_gbuf_math.h"
#include "../../src/client/refresh/metal/common/mtl_iq_math.h"
#include "../../src/client/refresh/metal/header/rm_detail.h"

static mtl_rgba_t
t_texel(int r, int g, int b)
{
	mtl_rgba_t t;

	t.r = (float)r / 255.0f;
	t.g = (float)g / 255.0f;
	t.b = (float)b / 255.0f;
	t.a = 1.0f;
	return t;
}

static float
t_max(mtl_rgba_t c)
{
	return fmaxf(c.r, fmaxf(c.g, c.b));
}

/* every row: a name of its own, a size and a sum, glass inside the picture, and a path finds it in any case and with any extension */
TEST(rm_screens_table_is_sound)
{
	const int n = rm_screen_count();
	int i, k;

	T_CHECK(n >= 5);

	for (i = 0; i < n; i++)
	{
		const rm_screen_t *s = rm_screen(i);
		char path[96];

		T_REQUIRE(s != NULL);
		T_CHECK(s->size > 100 + (long)s->w * s->h);   /* a .wal's header and its four sizes */
		T_CHECK(s->sum != 0);
		T_CHECK((s->nrects >= 1) && (s->nrects <= RM_SCREEN_RECTS));

		for (k = 0; k < s->nrects; k++)
		{
			const rm_screen_rect_t *r = &s->rects[k];

			T_CHECK((r->x0 >= 0) && (r->x0 < r->x1) && (r->x1 <= s->w));
			T_CHECK((r->y0 >= 0) && (r->y0 < r->y1) && (r->y1 <= s->h));
		}

		for (k = 0; k < i; k++)
		{
			T_CHECK(strcmp(rm_screen(k)->name, s->name) != 0);
		}

		snprintf(path, sizeof(path), "textures/%s.wal", s->name);
		T_EQ_INT(rm_screen_row(path), i);
		snprintf(path, sizeof(path), "TEXTURES/%s.TGA", s->name);
		T_EQ_INT(rm_screen_row(path), i);
		snprintf(path, sizeof(path), "textures/%sx.wal", s->name);
		T_EQ_INT(rm_screen_row(path), -1);
		snprintf(path, sizeof(path), "%s.wal", s->name);
		T_EQ_INT(rm_screen_row(path), -1);
	}

	T_CHECK(rm_screen(-1) == NULL);
	T_CHECK(rm_screen(n) == NULL);
	T_EQ_INT(rm_screen_row("textures/e1u1/metal2_1.wal"), -1);   /* a wall */
	T_EQ_INT(rm_screen_row("textures/e1u1/broken2_1.wal"), -1);  /* a broken one has no row */
	T_EQ_INT(rm_screen_row(""), -1);
	T_EQ_INT(rm_screen_row(NULL), -1);
}

/* each frame of a chain has its row: the text that runs, and the sign that blinks, lit and dark */
TEST(rm_screens_each_frame_has_a_row)
{
	static const char *const frames[] = {
		"textures/e1u1/+0comp10_1.wal", "textures/e1u1/+1comp10_1.wal", "textures/e1u1/+2comp10_1.wal",
		"textures/e1u1/+3comp10_1.wal", "textures/e1u1/+4comp10_1.wal",
		"textures/e1u1/+0cgrate1_1.wal", "textures/e1u1/+1cgrate1_1.wal",
		"textures/e1u1/+0cgrate2_1.wal", "textures/e1u1/+1cgrate2_1.wal",
		"textures/e1u1/+0cgrate3_1.wal", "textures/e1u1/+1cgrate3_1.wal",
	};
	size_t i;

	for (i = 0; i < sizeof(frames) / sizeof(frames[0]); i++)
	{
		const int row = rm_screen_row(frames[i]), first = rm_screen_row(frames[(i < 5) ? 0 : 5 + (i - 5) / 2 * 2]);

		T_REQUIRE(row >= 0);
		T_REQUIRE(first >= 0);
		/* the glass does not move from frame to frame */
		T_EQ_MEM(rm_screen(row)->rects, rm_screen(first)->rects, sizeof(rm_screen(row)->rects));
	}
}

/* a mod's picture of the same name is not the game's: another file, or the game's file with another picture drawn for it */
TEST(rm_screens_tell_the_games_picture_from_a_mods)
{
	const int n = rm_screen_count();
	static unsigned char texels[256 * 128], rgba[256 * 2 * 128 * 2 * 4];
	static unsigned palette[256];
	int i, row, size;

	for (i = 0; i < 256; i++)
	{
		const unsigned char c[4] = { (unsigned char)i, (unsigned char)(i / 2), (unsigned char)(i / 3), 255 };

		memcpy(&palette[i], c, 4);
	}

	for (row = 0; row < n; row++)
	{
		const rm_screen_t *s = rm_screen(row);
		char path[96];

		T_REQUIRE((size_t)s->w * (size_t)s->h <= sizeof(texels));
		snprintf(path, sizeof(path), "textures/%s.wal", s->name);
		T_CHECK(rm_screen_listed(path, s->size, s->sum));
		T_CHECK(!rm_screen_listed(path, s->size + 1, s->sum));
		T_CHECK(!rm_screen_listed(path, s->size, s->sum + 1));

		for (i = 0; i < s->w * s->h; i++)
		{
			texels[i] = (unsigned char)(20 + (i * 7 + row) % 90);
		}

		/* the .wal's own picture, and one made from it with four times the texels */
		for (size = 1; size <= 2; size++)
		{
			const int w = s->w * size, h = s->h * size;

			for (i = 0; i < w * h; i++)
			{
				memcpy(&rgba[i * 4], &palette[texels[(i / w / size) * s->w + (i % w) / size]], 4);
			}

			T_CHECK(rm_screen_same(row, rgba, w, h, texels, palette));
		}

		/* another picture of the same size */
		for (i = 0; i < s->w * s->h; i++)
		{
			const unsigned char c[4] = { 90, 200, 40, 255 };

			memcpy(&rgba[i * 4], c, 4);
		}

		T_CHECK(!rm_screen_same(row, rgba, s->w, s->h, texels, palette));
		/* a smaller one, and none */
		T_CHECK(!rm_screen_same(row, rgba, s->w / 2, s->h / 2, texels, palette));
		T_CHECK(!rm_screen_same(row, NULL, s->w, s->h, texels, palette));
		T_CHECK(!rm_screen_same(row, rgba, s->w, s->h, NULL, palette));
	}

	T_CHECK(!rm_screen_listed("textures/e1u1/metal2_1.wal", 10980, 0x4a2408bd8bd51f16ull));
	T_CHECK(!rm_screen_same(-1, rgba, 64, 128, texels, palette));
	T_CHECK(!rm_screen_same(n, rgba, 64, 128, texels, palette));
}

static void
t_le32(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
}

/*
 * A sum can be forged, so a .wal's header is read as any file's: the picture
 * it names has the row's size and is inside the file, or nothing of the file
 * is read. Every row, with the file's true length.
 */
TEST(rm_screens_a_forged_header_reads_nothing)
{
	const int n = rm_screen_count();
	static unsigned char file[43620 + 8];
	int row;

	for (row = 0; row < n; row++)
	{
		const rm_screen_t *s = rm_screen(row);
		const unsigned long body = (unsigned long)s->w * (unsigned long)s->h;
		const unsigned char *texels;
		char path[96];

		T_REQUIRE((size_t)s->size <= sizeof(file));
		memset(file, 0, sizeof(file));
		t_le32(file + 32, (unsigned long)s->w);
		t_le32(file + 36, (unsigned long)s->h);
		t_le32(file + 40, 100);

		/* as the game's own file says it */
		T_CHECK(rm_screen_header(row, file, s->size) == file + 100);
		/* the last place where the picture still ends inside the file, and one past it */
		t_le32(file + 40, (unsigned long)s->size - body);
		T_CHECK(rm_screen_header(row, file, s->size) == file + s->size - body);
		t_le32(file + 40, (unsigned long)s->size - body + 1);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		/* far past the end, at no place, and a number that is negative as an int */
		t_le32(file + 40, 0x7fffff00ul);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		t_le32(file + 40, 0);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		t_le32(file + 40, 0xffffff00ul);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		t_le32(file + 40, 100);
		/* another picture's size: larger, smaller, none, and huge */
		t_le32(file + 32, (unsigned long)s->w * 2);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		t_le32(file + 32, (unsigned long)s->w / 2);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		t_le32(file + 32, 0);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		t_le32(file + 32, (unsigned long)s->w);
		t_le32(file + 36, 0x40000000ul);
		T_CHECK(rm_screen_header(row, file, s->size) == NULL);
		t_le32(file + 36, (unsigned long)s->h);
		/* a file that ends in its header, or in its picture */
		T_CHECK(rm_screen_header(row, file, 99) == NULL);
		T_CHECK(rm_screen_header(row, file, 100 + (long)body - 1) == NULL);
		T_CHECK(rm_screen_header(row, file, 100 + (long)body) == file + 100);
		T_CHECK(rm_screen_header(row, NULL, s->size) == NULL);

		/* the game's .wal by its name, size and sum: its row and its picture */
		snprintf(path, sizeof(path), "textures/%s.wal", s->name);
		texels = NULL;
		T_EQ_INT(rm_screen_wal(path, file, s->size, s->sum, &texels), row);
		T_CHECK(texels == file + 100);
		/* another sum or size, and no file */
		T_EQ_INT(rm_screen_wal(path, file, s->size, s->sum + 1, &texels), -1);
		T_CHECK(texels == NULL);
		T_EQ_INT(rm_screen_wal(path, file, s->size - 1, s->sum, &texels), -1);
		T_EQ_INT(rm_screen_wal(path, NULL, s->size, s->sum, &texels), -1);
		T_EQ_INT(rm_screen_wal(path, file, 0, s->sum, &texels), -1);
		/* the forged file: the sum is the game's, and its header names a picture outside it */
		t_le32(file + 40, (unsigned long)s->size - body + 1);
		texels = file;
		T_EQ_INT(rm_screen_wal(path, file, s->size, s->sum, &texels), -1);
		T_CHECK(texels == NULL);
		t_le32(file + 40, 100);
		t_le32(file + 36, (unsigned long)s->h + 1);
		T_EQ_INT(rm_screen_wal(path, file, s->size, s->sum, &texels), -1);
	}

	T_CHECK(rm_screen_header(-1, file, 5540) == NULL);
	T_CHECK(rm_screen_header(n, file, 5540) == NULL);
}

/* what a draw is told: the mark of a screen, and each rectangle as parts of the picture */
TEST(rm_screens_tell_the_draw_their_glass)
{
	const int n = rm_screen_count();
	int row, k;

	for (row = 0; row < n; row++)
	{
		const rm_screen_t *s = rm_screen(row);
		rm_detail_t d;

		memset(&d, 0, sizeof(d));
		d.pack = 1;
		rm_screen_glass(row, &d);
		T_EQ_INT(d.on, MTL_GB_SCREEN);
		T_EQ_INT(d.pack, 1);
		T_EQ_INT(d.nrivets, 2 * s->nrects);
		T_CHECK(2 * RM_SCREEN_RECTS <= RM_DETAIL_RIVETS);

		for (k = 0; k < s->nrects; k++)
		{
			const rm_screen_rect_t *r = &s->rects[k];
			const float *a = d.rivets[2 * k], *b = d.rivets[2 * k + 1];
			/* the middle of the corner texels inside and of those just outside */
			const float u0 = ((float)r->x0 + 0.5f) / (float)s->w, u1 = ((float)r->x1 - 0.5f) / (float)s->w;
			const float v0 = ((float)r->y0 + 0.5f) / (float)s->h, v1 = ((float)r->y1 - 0.5f) / (float)s->h;
			const float tu = 1.0f / (float)s->w, tv = 1.0f / (float)s->h;

			T_CHECK((a[0] >= 0.0f) && (a[1] >= 0.0f) && (b[0] <= 1.0f) && (b[1] <= 1.0f) && (a[0] < b[0]) && (a[1] < b[1]));
			T_CHECK(mtl_gb_screen_in(u0, v0, a[0], a[1], b[0], b[1]));
			T_CHECK(mtl_gb_screen_in(u1, v1, a[0], a[1], b[0], b[1]));
			/* a tube as wide as its picture has no frame to its sides: the next repeat's glass begins there */
			T_CHECK(mtl_gb_screen_in(u0 - tu, v0, a[0], a[1], b[0], b[1]) == ((r->x0 == 0) && (r->x1 == s->w)));
			T_CHECK(mtl_gb_screen_in(u1 + tu, v1, a[0], a[1], b[0], b[1]) == ((r->x0 == 0) && (r->x1 == s->w)));
			T_CHECK((r->y0 > 0) && (r->y1 < s->h));   /* every one has a frame above and below */
			T_CHECK(!mtl_gb_screen_in(u0, v0 - tv, a[0], a[1], b[0], b[1]));
			T_CHECK(!mtl_gb_screen_in(u1, v1 + tv, a[0], a[1], b[0], b[1]));
			/* the picture repeats over a wall, to both sides */
			T_CHECK(mtl_gb_screen_in(u0 + 3.0f, v1 - 2.0f, a[0], a[1], b[0], b[1]));
			T_CHECK(mtl_gb_screen_in(u1 - 4.0f, v0 + 6.0f, a[0], a[1], b[0], b[1]));
			T_CHECK(!mtl_gb_screen_in(u0 - 5.0f, v0 - tv + 7.0f, a[0], a[1], b[0], b[1]));
		}
	}

	/* no row: the draw is told nothing */
	{
		rm_detail_t d, was;

		memset(&d, 0, sizeof(d));
		was = d;
		rm_screen_glass(-1, &d);
		rm_screen_glass(n, &d);
		T_EQ_MEM(&d, &was, sizeof(d));
	}
}

/* the rule of the glass: dark texels nearly black and cool, the display bright with its own range */
TEST(rm_screens_glass_is_dark_and_the_display_bright)
{
	int i;

	/* the black of a tube, its dark bezel and the glare painted into it, as they are uploaded: nearly black, never a hole, and cool */
	for (i = 0; i <= 64; i++)
	{
		const mtl_rgba_t c = mtl_gb_screen(t_texel(i, i * 2 / 3, i / 2));

		T_CHECK(t_max(c) <= 0.07f);
		T_CHECK(c.b >= 4.0f / 255.0f);
		T_CHECK((c.b > c.g) && (c.g > c.r));
		T_EQ_FLT(c.a, 1.0f);
	}

	/* a trace of the picture stays in it: a lighter dark texel is a lighter glass */
	T_CHECK(mtl_gb_screen(t_texel(54, 38, 22)).b > mtl_gb_screen(t_texel(8, 4, 2)).b + 4.0f / 255.0f);

	/* the display's own colour: the emblem, a terminal's text and its dimmer rows, and what would pass white */
	{
		const mtl_rgba_t dim = mtl_gb_screen(t_texel(102, 22, 0)), mid = mtl_gb_screen(t_texel(142, 30, 0));
		const mtl_rgba_t lit = mtl_gb_screen(t_texel(174, 38, 0));
		const mtl_rgba_t top = mtl_gb_screen(t_texel(255, 200, 100)), white = mtl_gb_screen(t_texel(255, 255, 255));

		T_CHECK(dim.r > 0.25f);                              /* the dimmest display is well above the glass */
		T_CHECK(lit.r > 174.0f / 255.0f);                    /* a text no darker than its paint fully lit */
		T_CHECK(lit.r < 0.9f);                               /* and not the brightest there is */
		/* its own range of dim and bright, wider than it was painted: lit by itself it is not one flat colour */
		T_CHECK(lit.r / dim.r > 174.0f / 102.0f * 1.2f);
		T_CHECK(lit.r / mid.r > 174.0f / 142.0f * 1.1f);
		T_CHECK((mid.r > dim.r) && (top.r > lit.r));
		T_CHECK((dim.r > dim.g * 4.0f) && (lit.r > lit.g * 4.0f));   /* red stays red */
		T_CHECK((top.r <= 1.000001f) && (top.r > 0.95f));
		T_CHECK(fabsf(top.g / top.r - 200.0f / 255.0f) < 0.01f);   /* what is past white keeps its colour */
		T_CHECK(fabsf(top.b / top.r - 100.0f / 255.0f) < 0.01f);
		T_CHECK((white.r <= 1.000001f) && (white.g <= 1.000001f) && (white.b <= 1.000001f) && (white.r > 0.95f));
	}

	/*
	 * No step between the two: a brighter texel is never a darker pixel. By
	 * its brightness, not by one colour: the cool glass has more blue than a
	 * red display that is only just lit, so the blue alone falls a little
	 * where the red comes up.
	 */
	{
		float last = 0.0f;

		for (i = 0; i <= 255; i++)
		{
			const mtl_rgba_t c = mtl_gb_screen(t_texel(i, 0, 0));   /* one colour: what is held at white keeps its own */
			const float m = 0.3f * c.r + 0.6f * c.g + 0.1f * c.b;

			T_CHECK(m >= last - 0.000001f);   /* white is held to within a rounding */
			T_CHECK(m - last < 0.02f);
			last = m;
		}
	}

	/* the share of a texel that is display: none of the tube's black, all of a lit texel */
	T_EQ_FLT(mtl_gb_screen_lit(0.0f), 0.0f);
	T_EQ_FLT(mtl_gb_screen_lit(MTL_GB_SCREEN_LO), 0.0f);
	T_EQ_FLT(mtl_gb_screen_lit(MTL_GB_SCREEN_HI), 1.0f);
	T_EQ_FLT(mtl_gb_screen_lit(1.0f), 1.0f);
	T_CHECK((mtl_gb_screen_lit(0.5f * (MTL_GB_SCREEN_LO + MTL_GB_SCREEN_HI)) > 0.45f) &&
			(mtl_gb_screen_lit(0.5f * (MTL_GB_SCREEN_LO + MTL_GB_SCREEN_HI)) < 0.55f));
}

/* the halo's picture of a screen: the display's light inside the glass, black round it and where the glass is dark */
TEST(rm_screens_light_is_the_display_alone)
{
	const int row = rm_screen_row("textures/e1u1/comp3_7.wal");
	const rm_screen_t *s = rm_screen(row);
	static unsigned char rgba[64 * 64 * 4], out[64 * 64 * 4];
	int x, y, lit = 0;

	T_REQUIRE(s && (s->w == 64) && (s->h == 64));

	/* a text all over the picture, its frame too, with dark rows between */
	for (y = 0; y < 64; y++)
	{
		for (x = 0; x < 64; x++)
		{
			const unsigned char c[4] = { (unsigned char)((y & 1) ? 174 : 40), (unsigned char)((y & 1) ? 38 : 24), 0, 255 };

			memcpy(&rgba[(y * 64 + x) * 4], c, 4);
		}
	}

	memset(out, 77, sizeof(out));
	rm_screen_light(row, rgba, 64, 64, out);

	for (y = 0; y < 64; y++)
	{
		for (x = 0; x < 64; x++)
		{
			const unsigned char *px = &out[(y * 64 + x) * 4];
			const rm_screen_rect_t *r = &s->rects[0];
			const int in = (x >= r->x0) && (x < r->x1) && (y >= r->y0) && (y < r->y1);

			T_EQ_INT(px[3], 255);

			if (in && (y & 1))
			{
				const mtl_rgba_t c = mtl_gb_screen(t_texel(174, 38, 0));

				T_EQ_INT(px[0], (int)(c.r * 255.0f + 0.5f));
				T_EQ_INT(px[1], (int)(c.g * 255.0f + 0.5f));
				lit++;
			}
			else
			{
				T_CHECK(!px[0] && !px[1] && !px[2]);
			}
		}
	}

	T_EQ_INT(lit, (s->rects[0].x1 - s->rects[0].x0) * ((s->rects[0].y1 - s->rects[0].y0) / 2 + ((s->rects[0].y1 - s->rects[0].y0) & s->rects[0].y0 & 1)));

	/* no row: black */
	rm_screen_light(-1, rgba, 64, 64, out);
	T_CHECK(!out[0] && !out[64 * 33 * 4] && (out[3] == 255));
}

/* no light of the room is multiplied into the glass: the resolve gives its colour as it is, in the dark and in the light */
TEST(rm_screens_glass_takes_no_light_of_the_room)
{
	const mtl_rgba_t glass = mtl_gb_screen(t_texel(174, 38, 0));
	static const float rooms[] = { 0.0f, 0.02f, 0.3f, 1.0f };
	size_t i;
	int env;

	for (i = 0; i < sizeof(rooms) / sizeof(rooms[0]); i++)
	{
		mtl_rgba_t light;

		light.r = light.g = light.b = rooms[i];
		light.a = 1.0f;

		for (env = 0; env <= 2; env++)
		{
			const mtl_rgba_t c = mtl_gb_resolve(glass, light, MTL_GB_MAT_GLASS, env, 2.0f, 1.0f);
			const mtl_rgba_t wall = mtl_gb_resolve(glass, light, MTL_GB_MAT_WORLD, 0, 1.0f, 1.0f);

			T_EQ_MEM(&c, &glass, sizeof(c));
			T_CHECK((rooms[i] == 1.0f) || (wall.r < glass.r));   /* and a wall of that colour is lit by it */
		}
	}

	/* a mark of its own that a pass can test, no other material's, and the region views count it with the walls */
	T_CHECK((MTL_GB_MAT_GLASS != MTL_GB_MAT_NONE) && (MTL_GB_MAT_GLASS > MTL_GB_MAT_TRANS) && (MTL_GB_MAT_GLASS < 256));
	T_EQ_INT((int)mtl_iq_region(MTL_GB_MAT_GLASS, 0u), MTL_GB_MAT_WORLD);
	T_EQ_INT((int)mtl_iq_region(MTL_GB_MAT_GLASS + 1u, 0u), 0);
}
