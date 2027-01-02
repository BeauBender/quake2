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
 * The display of a screen, sharp (TASK452): the larger picture that
 * rm_displays.c makes of a screen's texels, its letters, its outlines and
 * its dead spots, and the rule that rm_gbuf.metal shares
 * (common/mtl_display_math.h). The pictures here are made up: no game data.
 * tests/check-ref-metal.sh has the mutants.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_display_math.h"
#include "../../src/client/refresh/metal/common/mtl_gbuf_math.h"
#include "../../src/client/refresh/metal/header/rm_detail.h"

/* the palette of the pictures here: black, an ink, a bar's colour, a glare under what is lit, a second ink, a dim edge */
#define T_BLACK 0
#define T_INK 1
#define T_BAR 2
#define T_GLARE 3
#define T_INK2 4
#define T_DIM 5
#define T_COLORS 6

static const unsigned char t_colors[T_COLORS][3] = { { 0, 0, 0 }, { 200, 40, 10 }, { 180, 120, 30 }, { 30, 20, 10 }, { 120, 24, 8 }, { 40, 30, 12 } };

typedef struct
{
	int row, k, w, h, x0, y0;
	unsigned palette[256];
	unsigned char texels[256 * 128];
	unsigned char *rgba;
} t_pic_t;

/* an empty picture of the screen of that name */
static void
t_begin(t_pic_t *p, const char *name)
{
	int i, x1, y1;

	memset(p, 0, sizeof(*p));
	p->row = rm_screen_row(name);
	T_REQUIRE(p->row >= 0);
	T_REQUIRE((size_t)rm_screen(p->row)->w * (size_t)rm_screen(p->row)->h <= sizeof(p->texels));

	for (i = 0; i < T_COLORS; i++)
	{
		unsigned char *c = (unsigned char *)&p->palette[i];

		memcpy(c, t_colors[i], 3);
		c[3] = 255;
	}

	p->k = rm_display_box(p->row, &p->x0, &p->y0, &x1, &y1);
	T_REQUIRE(p->k > 0);
	T_EQ_INT(rm_display_size(p->row, &p->w, &p->h), p->k);
	T_EQ_INT(p->w, (x1 - p->x0) * p->k);
	T_EQ_INT(p->h, (y1 - p->y0) * p->k);
}

/* texels from x0, y0 up to but without x1, y1 */
static void
t_fill(t_pic_t *p, int x0, int y0, int x1, int y1, int index)
{
	const int w = rm_screen(p->row)->w;
	int x, y;

	for (y = y0; y < y1; y++)
	{
		for (x = x0; x < x1; x++)
		{
			p->texels[y * w + x] = (unsigned char)index;
		}
	}
}

static void
t_make(t_pic_t *p)
{
	p->rgba = malloc((size_t)p->w * (size_t)p->h * 4);
	T_REQUIRE(p->rgba != NULL);
	memset(p->rgba, 0x5a, (size_t)p->w * (size_t)p->h * 4);
	T_REQUIRE(rm_display_picture(p->row, p->texels, p->palette, NULL, p->rgba));
}

/* the pixel i, j of the texel x, y */
static const unsigned char *
t_px(const t_pic_t *p, int x, int y, int i, int j)
{
	static const unsigned char none[4] = { 1, 2, 3, 4 };
	const int px = (x - p->x0) * p->k + i, py = (y - p->y0) * p->k + j;

	return ((px >= 0) && (px < p->w) && (py >= 0) && (py < p->h)) ? &p->rgba[((size_t)py * (size_t)p->w + (size_t)px) * 4] : none;
}

/* what the picture holds for a colour of the palette: the glass's (mtl_gb_screen) */
static const unsigned char *
t_shown(int index)
{
	static unsigned char shown[T_COLORS][3];
	mtl_rgba_t t = { (float)t_colors[index][0] / 255.0f, (float)t_colors[index][1] / 255.0f, (float)t_colors[index][2] / 255.0f, 1.0f };

	t = mtl_gb_screen(t);
	shown[index][0] = (unsigned char)(255.0f * ((t.r < 1.0f) ? t.r : 1.0f) + 0.5f);
	shown[index][1] = (unsigned char)(255.0f * ((t.g < 1.0f) ? t.g : 1.0f) + 0.5f);
	shown[index][2] = (unsigned char)(255.0f * ((t.b < 1.0f) ? t.b : 1.0f) + 0.5f);
	return shown[index];
}

static int
t_is(const unsigned char *px, int index)
{
	return !memcmp(px, t_shown(index), 3);
}

/*
 * The word whose first texel is x, y: n texels, in cells cw wide and ch
 * high, in the colour of index. How many of its pixels are not what
 * rm_display_stroke says of the letter that rm_display_glyph names for the
 * cell's place: the texel's colour, as bright as the cell's strokes where
 * the letter covers the pixel, as the cell's band where it does not, and
 * between the two by how much it covers. A dead spot's black is none of
 * them.
 */
static int
t_word(const t_pic_t *p, int x, int y, int n, int cw, int ch, int index)
{
	int cx, i, j, c, wrong = 0;

	for (cx = x; cx < x + n; cx += cw)
	{
		const int wide = (x + n - cx < cw) ? x + n - cx : cw;
		const int glyph = rm_display_glyph(cx, y, wide < cw);
		float stroke, band, most = -1.0f, least = 2.0f, red1 = 0.0f, red0 = 0.0f;

		/* the cell's strokes and its band, from the two pixels that the letter covers most and least */
		for (j = 0; j < ch * p->k; j++)
		{
			for (i = 0; i < wide * p->k; i++)
			{
				const unsigned char *px = t_px(p, cx, y, i, j);
				const float cover = rm_display_stroke(glyph, (float)i + 0.5f, (float)j + 0.5f, (float)(wide * p->k), (float)(ch * p->k));

				if (!t_is(px, T_BLACK))
				{
					red1 = (cover > most) ? (float)px[0] : red1;
					most = (cover > most) ? cover : most;
					red0 = (cover < least) ? (float)px[0] : red0;
					least = (cover < least) ? cover : least;
				}
			}
		}

		if (!(most > least + 0.5f))
		{
			wrong++;
			continue;
		}

		stroke = (red1 - red0) / (most - least);   /* more than the band by this */
		band = red0 - stroke * least;
		stroke += band;
		wrong += !(stroke > band) || (band < -1.0f);

		for (j = 0; j < ch * p->k; j++)
		{
			for (i = 0; i < wide * p->k; i++)
			{
				const unsigned char *px = t_px(p, cx, y, i, j);
				const float cover = rm_display_stroke(glyph, (float)i + 0.5f, (float)j + 0.5f, (float)(wide * p->k), (float)(ch * p->k));
				const float v = band + (stroke - band) * cover;

				for (c = 0; c < 3; c++)
				{
					if ((fabsf((float)px[c] - v * (float)t_shown(index)[c] / (float)t_shown(index)[0]) > 2.0f) && ((float)px[c] > (float)t_shown(T_BLACK)[c] + 1.0f || v * (float)t_shown(index)[c] / (float)t_shown(index)[0] > (float)t_shown(T_BLACK)[c] + 1.0f))
					{
						wrong++;
						break;
					}
				}
			}
		}
	}

	return wrong;
}

/* the share of the texels from x, y, n wide and rows high, that is lit: half as bright as the ink of index, or more */
static float
t_ink_share(const t_pic_t *p, int x, int y, int n, int rows, int index)
{
	int i, j, lit = 0;

	for (j = 0; j < rows * p->k; j++)
	{
		for (i = 0; i < n * p->k; i++)
		{
			lit += t_px(p, x, y, i, j)[0] * 2 >= t_shown(index)[0] + 2 * t_shown(T_BLACK)[0];
		}
	}

	return (float)lit / (float)(n * p->k * rows * p->k);
}

/* the share of them that is a stroke: nearly as bright as the brightest pixel there */
static float
t_stroke_share(const t_pic_t *p, int x, int y, int n, int rows)
{
	int i, j, lit = 0, most = 1;

	for (j = 0; j < rows * p->k; j++)
	{
		for (i = 0; i < n * p->k; i++)
		{
			most = (t_px(p, x, y, i, j)[0] > most) ? t_px(p, x, y, i, j)[0] : most;
		}
	}

	for (j = 0; j < rows * p->k; j++)
	{
		for (i = 0; i < n * p->k; i++)
		{
			lit += t_px(p, x, y, i, j)[0] * 10 >= most * 9;
		}
	}

	return (float)lit / (float)(n * p->k * rows * p->k);
}

/* what the glass shows of a pixel of these bytes, as the albedo holds it (mtl_gb_screen) */
static void
t_glass(const float *rgb, float *out)
{
	mtl_rgba_t t = { rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f, 1.0f };

	t = mtl_gb_screen(t);
	out[0] = (t.r < 1.0f) ? t.r : 1.0f;
	out[1] = (t.g < 1.0f) ? t.g : 1.0f;
	out[2] = (t.b < 1.0f) ? t.b : 1.0f;
}

/*
 * The light of the texels from x, y, n wide and rows high, in a frame whose
 * pixel covers step pixels of the larger picture each way, which is step /
 * k texels (under 1: a pixel of the picture is 1 / step pixels of the frame
 * high, and the raster is seen): with the larger picture (ours) as
 * rm_gbuf.metal mixes it in by common/mtl_display_math.h, or without.
 */
static float
t_seen(const t_pic_t *p, int x, int y, int n, int rows, float step, int ours)
{
	const int block = (step >= 1.0f) ? (int)step : 1, zoom = (step >= 1.0f) ? 1 : (int)(1.0f / step + 0.5f);
	const float texels = step / (float)p->k;
	const int w = rm_screen(p->row)->w;
	float sum = 0.0f;
	int bi, bj, i, j, c, z;

	for (bj = 0; bj < rows * p->k; bj += block)
	{
		for (bi = 0; bi < n * p->k; bi += block)
		{
			float own[3] = { 0.0f, 0.0f, 0.0f }, pic[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, glass[3], sharp;
			int count = 0;

			for (j = bj; (j < bj + block) && (j < rows * p->k); j++)
			{
				for (i = bi; (i < bi + block) && (i < n * p->k); i++, count++)
				{
					const unsigned char *t = (const unsigned char *)&p->palette[p->texels[(y + j / p->k) * w + x + i / p->k]];

					for (c = 0; c < 4; c++)
					{
						own[c % 3] += (c < 3) ? (float)t[c] : 0.0f;
						pic[c] += (float)t_px(p, x, y, i, j)[c];
					}
				}
			}

			for (c = 0; c < 4; c++)
			{
				own[c % 3] = (c < 3) ? own[c] / (float)count : own[c % 3];
				pic[c] /= (float)count;
			}

			sharp = ours ? mtl_display_sharp(texels, pic[3] / 255.0f) * mtl_display_glass(pic[3] / 255.0f) : 0.0f;
			t_glass(own, glass);

			for (z = 0; z < zoom; z++)
			{
				const float line = mtl_display_raster((float)y + ((float)bj + ((float)z + 0.5f) / (float)zoom) / (float)p->k, texels);

				/* the glass of the game's texel, and the larger picture, which is the glass's colours already, mixed into it */
				for (c = 0; c < 3; c++)
				{
					const float mixed = glass[c] + (pic[c] / 255.0f * line - glass[c]) * sharp;

					sum += (float)count / (float)zoom * ((mixed < 1.0f) ? mixed : 1.0f);
				}
			}
		}
	}

	return sum;
}


/* ---- the table ------------------------------------------------------------------------------ */

/* every strip of text is under its screen's glass, and a terminal has text */
TEST(rm_displays_strips_are_under_the_glass)
{
	static const char *const terminals[] = { "+0comp10_1", "+1comp10_1", "+2comp10_1", "+3comp10_1", "+4comp10_1", "comp3_1" };
	const rm_display_strip_t *strips;
	char path[64];
	int row, i, with = 0;

	for (row = 0; row < rm_screen_count(); row++)
	{
		const int n = rm_display_strips(row, &strips);
		int x0, y0, x1, y1;

		T_REQUIRE(rm_display_box(row, &x0, &y0, &x1, &y1) > 0);
		T_CHECK((n >= 0) && (n <= RM_DISPLAY_STRIPS));
		T_CHECK((n == 0) == (strips == NULL));
		with += n > 0;

		for (i = 0; i < n; i++)
		{
			const rm_display_strip_t *s = &strips[i];

			T_CHECK((s->x0 >= x0) && (s->y0 >= y0) && (s->x1 <= x1) && (s->y1 <= y1));
			T_CHECK((s->x0 < s->x1) && (s->y0 < s->y1));
			T_CHECK((s->cw >= 1) && (s->ch >= 1) && (s->pitch >= s->ch));
		}
	}

	T_CHECK(with >= 6);

	for (i = 0; i < 6; i++)
	{
		snprintf(path, sizeof(path), "textures/e1u1/%s.wal", terminals[i]);
		T_CHECK(rm_display_strips(rm_screen_row(path), &strips) >= 2);
	}

	T_EQ_INT(rm_display_strips(-1, &strips), 0);
	T_CHECK(strips == NULL);
	T_EQ_INT(rm_display_strips(rm_screen_count(), &strips), 0);
}

/* the picture's size by the glass, a large screen's half as fine, all of them in 56 MB with their smaller sizes; and what a draw is told */
TEST(rm_displays_size_and_what_a_draw_is_told)
{
	int row, w, h, x0, y0, x1, y1;
	double bytes = 0.0;
	rm_detail_t d, none;

	for (row = 0; row < rm_screen_count(); row++)
	{
		const rm_screen_t *s = rm_screen(row);
		const int k = rm_display_size(row, &w, &h);

		T_EQ_INT(k, ((s->w > 64) || (s->h > 64)) ? RM_DISPLAY_SCALE / 2 : RM_DISPLAY_SCALE);
		T_EQ_INT(rm_display_box(row, &x0, &y0, &x1, &y1), k);
		T_CHECK((x0 >= 0) && (y0 >= 0) && (x1 <= s->w) && (y1 <= s->h));
		T_EQ_INT(x0, s->rects[0].x0);
		T_EQ_INT(y1, s->rects[0].y1);
		T_EQ_INT(w, (x1 - x0) * k);
		T_EQ_INT(h, (y1 - y0) * k);
		T_CHECK((k & (k - 1)) == 0);   /* rm_display_edges doubles */
		T_CHECK(k % RM_DISPLAY_LINES == 0);
		bytes += (double)w * (double)h * 4.0 * 4.0 / 3.0;

		memset(&d, 0, sizeof(d));
		d.on = MTL_GB_SCREEN;
		d.nrivets = 2;
		rm_display_told(row, &d);
		T_EQ_INT(d.on, MTL_GB_SCREEN);
		T_EQ_INT(d.nrivets, 2);
		T_CHECK(d.color == (float)k);
		T_CHECK((d.tile[0] == (float)s->w) && (d.tile[1] == (float)s->h));
		T_CHECK((d.size[0] == (float)x0) && (d.size[1] == (float)y0));
	}

	T_CHECK(bytes < 56.0 * 1048576.0);

	memset(&d, 0, sizeof(d));
	memset(&none, 0, sizeof(none));
	rm_display_told(-1, &d);
	rm_display_told(rm_screen_count(), &d);
	T_EQ_MEM(&d, &none, sizeof(d));
	T_EQ_INT(rm_display_size(-1, &w, &h), 0);
	T_CHECK(!w && !h);
	T_EQ_INT(rm_display_box(rm_screen_count(), &x0, &y0, &x1, &y1), 0);
	T_CHECK(!x0 && !y0 && !x1 && !y1);
}

/* ---- the letters ---------------------------------------------------------------------------- */

/* a letter is by its place alone, all of them are used, and no two places beside each other agree more than chance has it */
TEST(rm_displays_a_letter_goes_by_its_place)
{
	const int wide = rm_display_glyphs(0), narrow = rm_display_glyphs(1);
	int used[64], x, y, i, same = 0, most = 0;

	T_REQUIRE((wide >= 24) && (wide <= 60) && (narrow >= 2) && (wide + narrow <= 64));
	memset(used, 0, sizeof(used));

	for (y = 0; y < 128; y++)
	{
		for (x = 0; x < 256; x++)
		{
			const int g = rm_display_glyph(x, y, 0), n = rm_display_glyph(x, y, 1);

			T_REQUIRE((g >= 0) && (g < wide));
			T_REQUIRE((n >= wide) && (n < wide + narrow));
			T_EQ_INT(rm_display_glyph(x, y, 0), g);
			used[g]++;
			used[n]++;
			same += (g == rm_display_glyph(x + 2, y, 0)) + (g == rm_display_glyph(x, y + 3, 0));
		}
	}

	for (i = 0; i < wide; i++)
	{
		T_CHECK(used[i] > 0);
		most = (used[i] > most) ? used[i] : most;
	}

	for (i = wide; i < wide + narrow; i++)
	{
		T_CHECK(used[i] > 0);
	}

	T_CHECK(most < 2 * 256 * 128 / wide);
	T_CHECK(same < 2 * 2 * 256 * 128 / wide);
}

/* a letter stays inside its cell with room to the next, is neither a speck nor a block, has a faint light round it, and is no other of the table */
TEST(rm_displays_a_letter_is_strokes_in_its_cell)
{
	static const int cells[4][2] = { { 32, 48 }, { 16, 48 }, { 16, 16 }, { 16, 32 } };
	const int all = rm_display_glyphs(0) + rm_display_glyphs(1);
	static unsigned char cover[64][32 * 48];
	int g, o, c, x, y;

	T_REQUIRE(all <= 64);

	for (c = 0; c < 4; c++)
	{
		const int w = cells[c][0], h = cells[c][1];

		for (g = 0; g < all; g++)
		{
			int lit = 0, edge = 0, halo = 0;
			float light = 0.0f;

			for (y = 0; y < h; y++)
			{
				for (x = 0; x < w; x++)
				{
					const float v = rm_display_stroke(g, (float)x + 0.5f, (float)y + 0.5f, (float)w, (float)h);

					T_REQUIRE((v >= 0.0f) && (v <= 1.0f));
					cover[g][y * w + x] = v >= 0.5f;
					lit += v >= 0.5f;
					light += v;
					halo += (v > 0.0f) && (v <= RM_DISPLAY_GLOW);
					edge += (v > 0.25f * RM_DISPLAY_GLOW) && ((x == 0) || (y == 0) || (x == w - 1) || (y == h - 1));
				}
			}

			T_CHECK(edge == 0);
			T_CHECK(lit * 50 >= w * h);
			T_CHECK(lit * 100 <= w * h * 55);
			T_CHECK(halo * 2 >= lit);               /* the light round the strokes: half as many pixels have some of it as are a stroke, or more */
			T_CHECK(light <= (float)lit * 3.0f);    /* and it is no second letter */
		}

		/* no two letters of the same width are one */
		for (g = 0; g < all; g++)
		{
			for (o = g + 1; o < all; o++)
			{
				if ((g < rm_display_glyphs(0)) == (o < rm_display_glyphs(0)))
				{
					T_CHECK(memcmp(cover[g], cover[o], (size_t)(w * h)) != 0);
				}
			}
		}
	}

	T_CHECK(rm_display_stroke(-1, 8.0f, 8.0f, 16.0f, 16.0f) == 0.0f);
	T_CHECK(rm_display_stroke(all, 8.0f, 8.0f, 16.0f, 16.0f) == 0.0f);
}

/* ---- the outline ---------------------------------------------------------------------------- */

/* a straight edge stays where it was, a texel alone stays in its place with its corners cut, and a stair becomes a slope */
TEST(rm_displays_edges_keep_a_line_and_slope_a_stair)
{
	enum { N = 8, TIMES = 4, K = 1 << TIMES };
	unsigned char mask[N * N], *big;
	int x, y, lit, stair;

	/* the left half, and a texel by itself in the right one */
	memset(mask, 0, sizeof(mask));

	for (y = 0; y < N; y++)
	{
		mask[y * N] = mask[y * N + 1] = mask[y * N + 2] = 1;
	}

	mask[3 * N + 5] = 1;
	big = rm_display_edges(mask, N, N, TIMES);
	T_REQUIRE(big != NULL);

	for (y = 0, lit = 0; y < N * K; y++)
	{
		for (x = 0; x < N * K; x++)
		{
			const int in = big[y * N * K + x];

			T_REQUIRE((in == 0) || (in == 1));

			if (x < 4 * K)
			{
				T_REQUIRE(in == (x < 3 * K));
			}
			else
			{
				lit += in;
				T_REQUIRE(!in || ((x >= 5 * K) && (x < 6 * K) && (y >= 3 * K) && (y < 4 * K)));
			}
		}
	}

	T_CHECK((lit > K * K / 2) && (lit < K * K));
	free(big);

	/* a stair down to the right, a texel a step: lit under it */
	for (y = 0; y < N; y++)
	{
		for (x = 0; x < N; x++)
		{
			mask[y * N + x] = x <= y;
		}
	}

	big = rm_display_edges(mask, N, N, TIMES);
	T_REQUIRE(big != NULL);

	/* how far the outline is from the straight line through the steps' middles, at its worst, in the middle texels */
	for (y = 2 * K, stair = 0; y < 6 * K; y++)
	{
		for (x = 0; (x < N * K) && big[y * N * K + x]; x++)
		{
		}

		stair = (abs(x - (y + K / 2)) > stair) ? abs(x - (y + K / 2)) : stair;
	}

	T_CHECK(stair <= K / 4);   /* plain doubling leaves K / 2 */
	free(big);

	/* nothing and everything stay what they are */
	memset(mask, 0, sizeof(mask));
	big = rm_display_edges(mask, N, N, 2);
	T_REQUIRE(big != NULL);

	for (x = 0; x < N * N * 16; x++)
	{
		T_REQUIRE(big[x] == 0);
	}

	free(big);
}

/* ---- the picture ---------------------------------------------------------------------------- */

/*
 * A plan with a caption: the caption's lit texels are letters in their own
 * colour and nothing else, as long as the run of texels; the bar beside it is
 * the same bar with a hard edge where it was, and a cut corner; a dim texel
 * beside it is its edge, the glare beside it is not, and a glare or a dim
 * line by itself stays soft; no colour is brighter than the game's.
 */
TEST(rm_displays_picture_has_letters_for_text_and_edges_for_the_rest)
{
	t_pic_t p;
	int x, y, i, c, steps, soft;

	t_begin(&p, "textures/e1u1/comp3_4.wal");   /* glass (2, 8) to (62, 31); a caption's strip from (4, 8) to (18, 9) */
	T_EQ_INT(p.k, 16);
	t_fill(&p, 5, 8, 11, 9, T_INK);             /* a word of six texels */
	t_fill(&p, 13, 8, 14, 9, T_INK2);           /* and one of one, dimmer */
	t_fill(&p, 20, 15, 30, 18, T_BAR);          /* a bar, in no strip */
	t_fill(&p, 40, 12, 46, 18, T_GLARE);        /* the glare that is painted into the tube */
	t_fill(&p, 30, 15, 32, 18, T_GLARE);        /* and some of it right beside the bar */
	t_fill(&p, 20, 21, 30, 24, T_BAR);          /* a second bar */
	t_fill(&p, 30, 21, 31, 24, T_DIM);          /* with a dim edge, as an artist smooths one */
	t_fill(&p, 36, 20, 46, 21, T_DIM);          /* and a dim line by itself */
	t_fill(&p, 0, 0, 64, 8, T_BAR);             /* the frame over the glass is bright */
	t_make(&p);

	/* all of it is under the glass, so every pixel says how wide what it draws is; and no byte is brighter than the brightest texel's, which the glass shows as white */
	for (i = 0; i < p.w * p.h; i++)
	{
		T_REQUIRE(p.rgba[i * 4 + 3] >= RM_DISPLAY_CODE);

		for (c = 0; c < 3; c++)
		{
			T_REQUIRE(p.rgba[i * 4 + c] <= t_shown(T_INK)[0]);
		}
	}

	/* the words: letters by their place, in the texels' colour, and black beside them */
	T_CHECK(t_word(&p, 5, 8, 6, 1, 1, T_INK) == 0);
	T_CHECK(t_word(&p, 13, 8, 1, 1, 1, T_INK2) == 0);
	T_CHECK(t_ink_share(&p, 5, 8, 6, 1, T_INK) > 0.08f);
	T_CHECK(t_stroke_share(&p, 5, 8, 6, 1) < 0.6f);
	T_CHECK(t_ink_share(&p, 4, 8, 1, 1, T_GLARE) == 0.0f);
	T_CHECK(t_ink_share(&p, 11, 8, 2, 1, T_GLARE) == 0.0f);

	/* the bar: its colour inside, black outside, and the edge where the texels' was: no pixel between the two */
	T_CHECK(t_is(t_px(&p, 25, 16, 8, 8), T_BAR));
	T_CHECK(t_is(t_px(&p, 25, 13, 8, 8), T_BLACK));

	for (y = 14 * p.k; y < 19 * p.k; y++)
	{
		const unsigned char *px = t_px(&p, 25, 0, 6, y);

		T_REQUIRE(t_is(px, ((y >= 15 * p.k) && (y < 18 * p.k)) ? T_BAR : T_BLACK));
	}

	/* its corner is cut, as the signs' letters have theirs */
	T_CHECK(t_is(t_px(&p, 20, 15, 0, 0), T_BLACK));
	T_CHECK(t_is(t_px(&p, 20, 15, 12, 8), T_BAR));

	/* the glare has no edge: from its middle to the dark the pixels go down in many steps */
	for (x = 44 * p.k, steps = 0; x < 48 * p.k; x++)
	{
		steps += t_px(&p, 0, 15, x, 8)[0] != t_px(&p, 0, 15, x + 1, 8)[0];
	}

	T_CHECK(steps >= 3);
	T_CHECK(t_px(&p, 43, 15, 8, 8)[0] == t_shown(T_GLARE)[0]);

	/* the glare beside the bar is no part of it: the bar is its own colour up to its last pixel, and the glare no brighter for it */
	T_CHECK(t_is(t_px(&p, 29, 16, 15, 8), T_BAR));
	T_CHECK(t_px(&p, 30, 16, 0, 8)[0] <= t_shown(T_GLARE)[0]);
	T_CHECK(t_is(t_px(&p, 30, 16, 8, 8), T_GLARE));

	/* the dim texel beside the second bar is its edge: inside the outline in its own colour, and black right outside */
	T_CHECK(t_is(t_px(&p, 30, 22, 15, 8), T_DIM));
	T_CHECK(t_is(t_px(&p, 31, 22, 0, 8), T_BLACK));

	/* the dim line by itself is no shape: down from its middle the pixels go out in steps */
	for (y = 0, soft = 0; y < p.k; y++)
	{
		soft += t_px(&p, 40, 20, 8, 8 + y)[0] != t_px(&p, 40, 20, 8, 9 + y)[0];
	}

	T_CHECK(soft >= 3);

	/* the bright frame is no part of the display: the glass is dark right under it */
	T_CHECK(t_is(t_px(&p, 30, 8, 8, 0), T_BLACK));
	free(p.rgba);
}

/* a terminal's line: letters two texels wide over its lit rows and its shade, a narrow one for the texel left over */
TEST(rm_displays_picture_of_a_terminals_line)
{
	t_pic_t p;
	int i, j, narrow;

	t_begin(&p, "textures/e1u1/+0comp10_1.wal");   /* glass (0, 3) to (64, 37); lines of three texels from (6, 8) on */
	t_fill(&p, 6, 8, 11, 10, T_INK);               /* a word of five texels: two letters and one texel over */
	t_fill(&p, 6, 10, 11, 11, T_GLARE);            /* its shade */
	t_fill(&p, 20, 11, 24, 13, T_INK2);            /* the next line, two letters */
	t_make(&p);

	T_CHECK(t_word(&p, 6, 8, 5, 2, 3, T_INK) == 0);
	T_CHECK(t_word(&p, 20, 11, 4, 2, 3, T_INK2) == 0);
	T_CHECK(t_ink_share(&p, 6, 8, 4, 3, T_INK) > 0.15f);
	T_CHECK(t_stroke_share(&p, 6, 8, 4, 3) < 0.6f);

	/* the shade's own colour is nowhere: a cell is its letter and the band under it, in the ink's colour */
	for (j = 0; j < 3 * p.k; j++)
	{
		for (i = 0; i < 5 * p.k; i++)
		{
			T_REQUIRE(!t_is(t_px(&p, 6, 8, i, j), T_GLARE));
		}
	}

	/* the texel left over: the narrow letter of its place */
	narrow = rm_display_glyph(10, 8, 1);
	T_CHECK(narrow >= rm_display_glyphs(0));
	T_CHECK(t_ink_share(&p, 10, 8, 1, 3, T_GLARE) > 0.0f);
	free(p.rgba);
}

/*
 * A sign gives the light that the bar gave which it replaces: summed over
 * the strip, through the glass, 0.9 to 1.1 of the texels' from right in
 * front of it (the raster is seen) to where a texel is a pixel, the
 * hand-over to the game's own bar included. Its strokes are brighter than
 * the texels were where those were dim, in the texels' own colour, and no
 * brighter than what the glass shows as white.
 */
TEST(rm_displays_a_sign_gives_the_light_of_its_bar)
{
	static const float steps[] = { 0.25f, 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f, 12.0f, 16.0f };
	t_pic_t p;
	size_t n;
	int i, j, top = 0, yellow = 0, signs = 0;

	t_begin(&p, "textures/e1u1/+0comp10_1.wal");   /* glass (0, 3) to (64, 37); lines of three texels from (6, 8) on */
	T_EQ_INT(p.k, 16);
	t_fill(&p, 6, 8, 31, 10, T_INK);               /* a line as bright as the glass shows anything */
	t_fill(&p, 6, 10, 31, 11, T_GLARE);            /* and its shade */
	t_fill(&p, 6, 14, 26, 16, T_INK2);             /* a dim line */
	t_make(&p);

	for (n = 0; n < sizeof(steps) / sizeof(steps[0]); n++)
	{
		const float bright = t_seen(&p, 6, 8, 25, 3, steps[n], 1) / t_seen(&p, 6, 8, 25, 3, steps[n], 0);
		const float dim = t_seen(&p, 6, 14, 20, 3, steps[n], 1) / t_seen(&p, 6, 14, 20, 3, steps[n], 0);

		T_CHECK((bright >= 0.9f) && (bright <= 1.1f));
		T_CHECK((dim >= 0.9f) && (dim <= 1.1f));
		signs += mtl_display_sharp(steps[n] / (float)p.k, t_px(&p, 6, 8, 8, 8)[3] / 255.0f) == 1.0f;
	}

	/* of those distances some show the signs alone and the last ones the bars alone */
	T_CHECK(signs >= 3);
	T_CHECK(mtl_display_sharp(8.0f / (float)p.k, t_px(&p, 6, 8, 8, 8)[3] / 255.0f) == 0.0f);
	T_CHECK(t_seen(&p, 6, 8, 25, 3, 16.0f, 1) == t_seen(&p, 6, 8, 25, 3, 16.0f, 0));

	/* the dim line: strokes brighter than its texels are through the glass, and as orange as those */
	for (j = 0; j < 3 * p.k; j++)
	{
		for (i = 0; i < 20 * p.k; i++)
		{
			const unsigned char *px = t_px(&p, 6, 14, i, j);

			top = (px[0] > top) ? px[0] : top;
			yellow += (px[0] > 2 * t_shown(T_BLACK)[0] + 8) && (abs(px[1] * t_shown(T_INK2)[0] - px[0] * t_shown(T_INK2)[1]) > 2 * t_shown(T_INK2)[0]);
		}
	}

	T_CHECK(top > t_shown(T_INK2)[0] * 5 / 4);
	T_CHECK(yellow == 0);
	free(p.rgba);

	/*
	 * A caption is one row of texels, all of them lit: as white as the
	 * glass shows anything, its signs cannot give all of that light and be
	 * signs. They give what the strokes and the band under them can, which
	 * is less; a dimmer caption's give all of it.
	 */
	t_begin(&p, "textures/e1u1/comp3_4.wal");   /* a caption's strip from (4, 8) to (18, 9) */
	t_fill(&p, 5, 8, 11, 9, T_INK);
	t_make(&p);

	for (n = 0; n < sizeof(steps) / sizeof(steps[0]); n++)
	{
		const float white = t_seen(&p, 5, 8, 6, 1, steps[n], 1) / t_seen(&p, 5, 8, 6, 1, steps[n], 0);

		T_CHECK((white >= 0.7f) && (white <= 1.1f));
	}

	free(p.rgba);
	t_begin(&p, "textures/e1u1/comp3_4.wal");
	t_fill(&p, 5, 8, 11, 9, T_INK2);
	t_make(&p);

	for (n = 0; n < sizeof(steps) / sizeof(steps[0]); n++)
	{
		const float dim = t_seen(&p, 5, 8, 6, 1, steps[n], 1) / t_seen(&p, 5, 8, 6, 1, steps[n], 0);

		T_CHECK((dim >= 0.9f) && (dim <= 1.1f));
	}

	free(p.rgba);
}

/* a screen whose drawings are shaded blots and beams gets no outline for them: they stay as soft as the game draws them, and its labels are signs all the same */
TEST(rm_displays_soft_drawings_stay_soft)
{
	t_pic_t p;
	int i, between = 0;

	T_CHECK(rm_display_soft(rm_screen_row("textures/e1u1/comp3_8.wal")));
	T_CHECK(rm_display_soft(rm_screen_row("textures/e1u1/comp5_3.wal")));
	T_CHECK(!rm_display_soft(rm_screen_row("textures/e1u1/comp3_4.wal")));
	T_CHECK(!rm_display_soft(rm_screen_row("textures/e1u1/basemap.wal")));
	T_CHECK(!rm_display_soft(-1));
	T_CHECK(!rm_display_soft(rm_screen_count()));

	t_begin(&p, "textures/e1u1/comp3_8.wal");   /* a label's strip from (6, 8) to (20, 10) */
	t_fill(&p, 20, 20, 30, 23, T_BAR);          /* a beam, in no strip */
	t_fill(&p, 6, 8, 12, 9, T_INK);             /* a word of the label */
	t_make(&p);

	/* down across the beam's edge the colour changes over a texel's height, not from one pixel to the next */
	for (i = 0; i < 2 * p.k; i++)
	{
		const unsigned char *px = t_px(&p, 25, 19, 8, i);

		between += !t_is(px, T_BAR) && !t_is(px, T_BLACK);
	}

	T_CHECK(between >= p.k / 2);
	T_CHECK(t_is(t_px(&p, 25, 21, 8, 8), T_BAR));
	T_CHECK(t_ink_share(&p, 6, 8, 6, 2, T_INK) > 0.08f);
	T_CHECK(t_stroke_share(&p, 6, 8, 6, 2) < 0.6f);
	free(p.rgba);
}

/* two frames of a chain have the same letters wherever both have a word, whatever else differs, and the same dead spots */
TEST(rm_displays_frames_agree)
{
	t_pic_t a, b;
	int i, j, dead = 0;

	t_begin(&a, "textures/e1u1/+0comp10_1.wal");
	t_begin(&b, "textures/e1u1/+0comp10_1.wal");
	t_fill(&a, 6, 14, 26, 16, T_INK);
	t_fill(&b, 6, 14, 26, 16, T_INK);      /* the same line */
	t_fill(&b, 6, 17, 40, 19, T_INK2);     /* and another under it, which a has not */
	t_fill(&b, 30, 14, 36, 16, T_INK2);    /* and a second word in the line */
	t_make(&a);
	t_make(&b);

	for (j = 0; j < 3 * a.k; j++)
	{
		T_EQ_MEM(t_px(&a, 6, 14, 0, j), t_px(&b, 6, 14, 0, j), (size_t)(20 * a.k * 4));
	}

	T_CHECK(t_ink_share(&a, 6, 17, 34, 3, T_GLARE) == 0.0f);
	T_CHECK(t_ink_share(&b, 6, 17, 34, 3, T_INK2) > 0.15f);
	free(a.rgba);
	free(b.rgba);

	/* a sign, lit from edge to edge, and its other frame: the spots that are dead are the same ones, and there are a few */
	t_begin(&a, "textures/e1u1/+0cgrate1_1.wal");   /* glass (11, 9) to (54, 22) */
	t_begin(&b, "textures/e1u1/+1cgrate1_1.wal");
	t_fill(&a, 0, 0, 64, 32, T_BAR);
	t_fill(&b, 0, 0, 64, 32, T_BAR);
	t_make(&a);
	t_make(&b);
	T_REQUIRE((a.w == b.w) && (a.h == b.h));
	T_EQ_MEM(a.rgba, b.rgba, (size_t)(a.w * a.h * 4));

	/* away from the corners of the glass, which are cut */
	for (j = 0; j < 13 * a.k; j++)
	{
		for (i = 2 * a.k; i < 41 * a.k; i++)
		{
			const unsigned char *px = t_px(&a, 11, 9, i, j);
			const int black = t_is(px, T_BLACK);

			T_REQUIRE(black || t_is(px, T_BAR));
			dead += black;
		}
	}

	/* 43 by 13 texels of glass: six spots, of one cell of the raster or of four */
	T_CHECK(dead >= 2 * 16);
	T_CHECK(dead <= 6 * 64);
	free(a.rgba);
	free(b.rgba);
}

/* what cannot be made is refused, and nothing is written */
TEST(rm_displays_picture_refuses_what_is_no_screen)
{
	t_pic_t p;
	unsigned char out[16];

	t_begin(&p, "textures/e1u1/comp5_4.wal");
	memset(out, 0x5a, sizeof(out));
	T_EQ_INT(rm_display_picture(-1, p.texels, p.palette, NULL, out), 0);
	T_EQ_INT(rm_display_picture(rm_screen_count(), p.texels, p.palette, NULL, out), 0);
	T_EQ_INT(rm_display_picture(p.row, NULL, p.palette, NULL, out), 0);
	T_EQ_INT(rm_display_picture(p.row, p.texels, NULL, NULL, out), 0);
	T_EQ_INT(rm_display_picture(p.row, p.texels, p.palette, NULL, NULL), 0);
	T_CHECK((out[0] == 0x5a) && (out[15] == 0x5a));
	T_EQ_INT(rm_display_lit(RM_DISPLAY_LIT - 1), 0);
	T_EQ_INT(rm_display_lit(RM_DISPLAY_LIT), 1);
	T_EQ_INT(rm_display_lit(RM_DISPLAY_INK - 1), 1);
	T_EQ_INT(rm_display_lit(RM_DISPLAY_INK), 2);
	T_EQ_INT(rm_display_lit(255), 2);
	T_CHECK(RM_DISPLAY_LIT > 33);   /* the glare of a tube is up to the byte 33 of the palette (TASK449) */
	T_CHECK(RM_DISPLAY_INK >= RM_DISPLAY_LIT);
}

/* ---- the rule that the shader shares -------------------------------------------------------- */

/* a sign is a sign while its stroke is wider than a pixel and a half, and the game's bar from there on; from afar nothing of the larger picture is in a pixel */
TEST(rm_displays_from_afar_the_pixel_is_the_games_own)
{
	static const float widths[3] = { 0.25f, 0.4f, 1.0f };
	float t, last;
	int i;

	/* a stroke of 0.4 texels: two pixels wide it is the picture's alone, one pixel wide the game's alone */
	T_CHECK(mtl_display_sharp(0.2f, 0.4f) == 1.0f);
	T_CHECK(mtl_display_sharp(0.4f, 0.4f) == 0.0f);
	T_CHECK(mtl_display_sharp(0.5f, 0.4f) == 0.0f);
	T_CHECK(mtl_display_sharp(0.0f, 0.4f) == 1.0f);
	T_CHECK(mtl_display_sharp(0.001f, 0.4f) == 1.0f);
	/* the frame round the glass says no width: never */
	T_CHECK(mtl_display_sharp(0.0f, 0.0f) == 0.0f);
	T_CHECK(mtl_display_sharp(0.001f, 0.0f) == 0.0f);
	/* an outline is a texel wide, and no pixel that covers MTL_DISPLAY_FAR texels has any of it */
	T_CHECK(mtl_display_sharp(MTL_DISPLAY_FAR, 1.0f) == 0.0f);
	T_CHECK(mtl_display_sharp(4.0f, 1.0f) == 0.0f);
	T_CHECK(mtl_display_sharp(1e30f, 1.0f) == 0.0f);
	T_CHECK(mtl_display_sharp(0.5f, 1.0f) == 1.0f);
	T_CHECK(MTL_DISPLAY_FAR * (MTL_DISPLAY_STROKE - MTL_DISPLAY_HAND) >= 1.0f);
	T_CHECK(MTL_DISPLAY_FAR <= 1.0f);   /* a texel is a pixel there, and the game's own picture shows all of it */
	T_CHECK(mtl_display_sharp(NAN, 1.0f) == 0.0f);
	T_CHECK(mtl_display_sharp(0.2f, NAN) == 0.0f);

	for (i = 0; i < 3; i++)
	{
		for (t = 0.0f, last = 1.0f; t < 1.0f; t += 0.001f)
		{
			const float s = mtl_display_sharp(t, widths[i]);

			T_REQUIRE((s >= 0.0f) && (s <= 1.0f) && (s <= last));
			last = s;
		}

		T_CHECK(last == 0.0f);
	}

	/* a pixel at the glass's edge is part frame: it says less than the least width */
	T_CHECK(mtl_display_glass(0.0f) == 0.0f);
	T_CHECK(mtl_display_glass(MTL_DISPLAY_LEAST) == 1.0f);
	T_CHECK(mtl_display_glass(1.0f) == 1.0f);
	T_CHECK(mtl_display_glass(0.5f * MTL_DISPLAY_LEAST) == 0.5f);
	T_CHECK(fabsf(MTL_DISPLAY_LEAST - (float)RM_DISPLAY_CODE / 255.0f) < 0.002f);

	T_CHECK(mtl_display_step(0.0f, 1.0f, NAN) == 0.0f);

	/* under a scaler that makes the frame of several views, it is the frame's pixel that counts */
	T_CHECK(mtl_display_frame(0.4f, 0.5f) == 0.2f);
	T_CHECK(mtl_display_sharp(mtl_display_frame(0.4f, 0.5f), 0.4f) == 1.0f);
	T_CHECK(mtl_display_frame(0.4f, 1.0f) == 0.4f);
	T_CHECK(mtl_display_frame(0.4f, 0.0f) == 0.4f);
	T_CHECK(mtl_display_frame(0.4f, -0.5f) == 0.4f);
	T_CHECK(mtl_display_frame(0.4f, 3.0f) == 0.4f);
	T_CHECK(mtl_display_frame(0.4f, NAN) == 0.4f);
}

/* the raster is there while a line is several pixels high and gone before it could beat with the view's pixels */
TEST(rm_displays_raster_is_gone_before_it_beats)
{
	float v, lo = 1.0f, hi = 0.0f, sum = 0.0f;
	int n = 0;

	/* a line of the raster is 1 / (texels * MTL_DISPLAY_LINES) pixels high */
	for (v = 0.0f; v < 2.0f; v += 0.001f, n++)
	{
		const float near = mtl_display_raster(v, 1.0f / (MTL_DISPLAY_LINES * 8.0f));

		T_REQUIRE(mtl_display_raster(v, MTL_DISPLAY_RASTER_NONE) == 1.0f);
		T_REQUIRE(mtl_display_raster(v, 1.0f / (MTL_DISPLAY_LINES * 2.0f)) == 1.0f);
		T_REQUIRE(mtl_display_raster(v, MTL_DISPLAY_FAR) == 1.0f);
		T_REQUIRE(mtl_display_raster(v, 0.0f) == 1.0f);
		lo = (near < lo) ? near : lo;
		hi = (near > hi) ? near : hi;
		sum += near;
	}

	T_CHECK(MTL_DISPLAY_RASTER_NONE * MTL_DISPLAY_LINES * 3.0f <= 1.0001f);   /* gone while a line is still three pixels high */
	/* a line is darker by as much as what is between two is brighter: the raster takes no light */
	T_CHECK(fabsf(hi - (1.0f + 0.5f * MTL_DISPLAY_RASTER)) < 0.001f);
	T_CHECK(fabsf(lo - (1.0f - 0.5f * MTL_DISPLAY_RASTER)) < 0.001f);
	T_CHECK(fabsf(sum / (float)n - 1.0f) < 0.002f);
	/* MTL_DISPLAY_LINES lines a texel: the same place a texel further down */
	T_CHECK(fabsf(mtl_display_raster(0.3f, 0.01f) - mtl_display_raster(1.3f, 0.01f)) < 0.001f);
	T_CHECK(fabsf(mtl_display_raster(0.3f, 0.01f) - mtl_display_raster(0.3f + 1.0f / MTL_DISPLAY_LINES, 0.01f)) < 0.001f);
	T_CHECK((int)MTL_DISPLAY_LINES == RM_DISPLAY_LINES);
}
