/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin's detail up close on the host (TASK437): the arithmetic that the
 * shaders share (common/mtl_skin_math.h) and what is made of a picture
 * (rm_skinpure.c), on a small atlas made here, and the bake of a skin from
 * its painting and its model (TASK460, rm_skinbake.c) on a block made here.
 * tests/check-ref-metal.sh runs it, and once more on each of its mutants
 * of the three files.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common/mtl_skin_math.h"
#include "header/rm_skin.h"
#include "header/rm_md5.h"

static int checks, failures;

#define CHECK(cond) ((void)(checks++, (cond) ? 0 : (failures++, printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond))))

/* a border is made steeper only where the colours differ and the setting is on; its middle stays, and it is never under a pixel and a half */
static void
test_border(void)
{
	const float fw = 0.05f;
	float t, last = -1.0f;

	CHECK(mtl_skin_edge(1.0f, 0.0f) == 0.0f && mtl_skin_edge(MTL_SKIN_EDGE_LO, 1.0f) == 0.0f);
	CHECK(mtl_skin_edge(MTL_SKIN_EDGE_HI, 1.0f) == 1.0f && mtl_skin_edge(1.7f, 9.0f) == MTL_SKIN_MAX);

	for (t = 0.0f; t <= 1.0f; t += 0.0625f)
	{
		const float s = mtl_skin_step(t, fw, 1.0f);

		CHECK(mtl_skin_step(t, fw, 0.0f) == t);
		CHECK(s >= last && s >= 0.0f && s <= 1.0f && ((t < 0.5f) ? (s <= t) : (s >= t)));
		last = s;
	}

	CHECK(mtl_skin_step(0.5f, fw, 1.0f) == 0.5f && mtl_skin_step(0.5f, 0.0f, 1.0f) == 0.5f);
	CHECK(fabsf(mtl_skin_step(0.6f, fw, 1.0f) - (0.5f + 0.1f * MTL_SKIN_GAIN)) < 1.0e-6f);
	CHECK(mtl_skin_step(0.5f + 0.51f / MTL_SKIN_GAIN, fw, 1.0f) == 1.0f && mtl_skin_step(0.5f - 0.51f / MTL_SKIN_GAIN, fw, 1.0f) == 0.0f);
	CHECK(fabsf(mtl_skin_step(0.6f, 0.5f, 1.0f) - (0.5f + 0.1f / (0.5f * MTL_SKIN_EDGE_PIXELS))) < 1.0e-6f);
	CHECK(mtl_skin_step(0.6f, 2.0f, 1.0f) == 0.6f);
	/* a glow picture's borders are 1.3 times steeper at the strength 1, not 3 times */
	CHECK(mtl_skin_glow(1.0f) == 0.15f && fabsf(mtl_skin_step(0.6f, fw, mtl_skin_edge(1.0f, mtl_skin_glow(1.0f))) - 0.63f) < 1.0e-6f);
	/* a brown between black and orange that the border makes dark has no green of its own left */
	CHECK(mtl_skin_keep(0.3f, 0.3f) == 1.0f && mtl_skin_keep(0.0f, 0.0f) == 1.0f && mtl_skin_keep(1.0f, 1.0f) == 1.0f);
	CHECK(mtl_skin_keep(0.25f, 0.0f) == 0.0f && mtl_skin_keep(0.75f, 1.0f) == 0.0f);
	CHECK(fabsf(mtl_skin_keep(0.25f, 0.1f) - 0.4f) < 1.0e-6f && fabsf(mtl_skin_keep(0.5f, 0.75f) - 0.5f) < 1.0e-6f);
}

/* bare metal is grey and light, and it alone shines; a flat place keeps its texel, and a slope changes it within limits */
static void
test_material(void)
{
	float x;

	CHECK(mtl_skin_metal(0.6f, 0.6f, 0.62f) == 1.0f);
	CHECK(mtl_skin_metal(0.8f, 0.3f, 0.1f) == 0.0f);
	CHECK(mtl_skin_metal(0.1f, 0.1f, 0.1f) == 0.0f && mtl_skin_metal(0.0f, 0.0f, 0.0f) == 0.0f);
	CHECK(mtl_skin_shine(1.0f, 0.0f, 1.0f) == 0.0f);
	CHECK(mtl_skin_shine(1.0f, 1.0f, 0.0f) == 0.0f && mtl_skin_shine(1.0f, 1.0f, 1.0f) == MTL_SKIN_SHINE);
	CHECK(mtl_skin_shine(-1.0f, 1.0f, 1.0f) == 0.0f && fabsf(mtl_skin_shine(0.9f, 1.0f, 1.0f) / MTL_SKIN_SHINE - powf(0.9f, 28.0f)) < 0.001f);

	for (x = 0.0f; x <= 1.0f; x += 0.125f)
	{
		CHECK(mtl_skin_ratio(x, x) == 1.0f);
		CHECK(mtl_skin_ratio(x, 1.0f) >= mtl_skin_ratio(x, 0.5f) && mtl_skin_ratio(x, 0.5f) >= mtl_skin_ratio(x, 0.0f));
	}

	CHECK(mtl_skin_ratio(0.0f, 1.0f) <= MTL_SKIN_RATIO_MAX && mtl_skin_ratio(0.0f, 1.0f) > 1.5f);
	CHECK(mtl_skin_ratio(1.0f, 0.0f) >= MTL_SKIN_RATIO_MIN && mtl_skin_ratio(1.0f, 0.0f) < 0.7f);
}

/* the grain changes no mean colour, is small, is another on bare metal, and a grain smaller than a few pixels is left out */
static void
test_grain(void)
{
	double sum = 0.0;
	float far = 0.0f, differ = 0.0f, jump = 0.0f;
	int i, j;

	for (i = 0; i < 200; i++)
	{
		for (j = 0; j < 200; j++)
		{
			const float x = (float)i * 0.173f, y = (float)j * 0.191f, g = mtl_skin_grain(x, y, 1.0f, 100.0f);

			sum += g;
			far = fmaxf(far, fabsf(g));
			differ = fmaxf(differ, fabsf(g - mtl_skin_grain(x, y, 0.0f, 100.0f)));
			jump = fmaxf(jump, fabsf(mtl_skin_noise(x + 0.001f, y) - mtl_skin_noise(x, y)));
			CHECK(mtl_skin_grain(x, y, (float)(i & 1), MTL_SKIN_GRAIN_PIXELS * MTL_SKIN_GRAIN_COARSE) == 0.0f);
		}
	}

	CHECK(fabs(sum / 40000.0) < 0.004 && far > 0.02f && far <= 0.135f && differ > 0.02f && jump < 0.01f);
}

/* a 16 x 16 atlas: black ground, an island with a black hole in it, and an island that is dark on the left and light on the right */
#define W 16
#define AT(p, x, y) ((p) + ((y) * W + (x)) * 4)
#define NAMED(name) rm_skin_row(name, 0, 0, NULL, NULL)

static void
paint(unsigned char *pic, int x0, int x1, int y0, int y1, int r, int g, int b, int a)
{
	const unsigned char c[4] = { (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a };
	int x, y;

	for (y = y0; y <= y1; y++)
	{
		for (x = x0; x <= x1; x++)
		{
			memcpy(AT(pic, x, y), c, 4);
		}
	}
}

static int
is(const unsigned char *p, int r, int g, int b)
{
	return (p[0] == r) && (p[1] == g) && (p[2] == b);
}

static void
test_picture(void)
{
	static unsigned char pic[W * W * 4], lo[W * W * 4], hi[W * W * 4], mask[W * W], big[256 * 256 * 4];
	const rm_skin_row_t *r = &rm_skin_rows[1];
	unsigned long long sum;
	int i, c, inside = 1, rows = 0, baked = 0;

	paint(pic, 0, 15, 0, 15, 0, 0, 0, 255);
	paint(pic, 2, 7, 2, 7, 200, 100, 50, 255);
	paint(pic, 4, 5, 4, 5, 0, 0, 0, 255);
	paint(pic, 10, 11, 2, 7, 40, 40, 40, 255);
	paint(pic, 12, 13, 2, 7, 220, 220, 220, 255);

	/* the ground is what is joined to the first texel: not the hole, which is part of the painting */
	rm_skin_mask(pic, W, W, mask);
	CHECK(mask[0] == 1 && mask[3 * W + 8] == 1 && mask[15 * W + 15] == 1 && mask[2 * W + 2] == 0 && mask[4 * W + 12] == 0);
	CHECK(mask[4 * W + 4] == 0 && mask[5 * W + 5] == 0);

	/* an island's edge has no border, and its colour lies under the ground beside it */
	CHECK(rm_skin_make(pic, mask, W, W, 0, lo, hi) == 1);
	CHECK(is(AT(lo, 2, 2), 200, 100, 50) && is(AT(hi, 2, 2), 200, 100, 50) && is(AT(lo, 7, 6), 200, 100, 50));
	CHECK(AT(hi, 1, 3)[3] == 124 && AT(hi, 0, 3)[3] == 124 && is(AT(lo, 1, 3), 200, 100, 50));
	CHECK(AT(hi, 8, 12)[3] == 0 && is(AT(hi, 8, 12), 0, 0, 0));
	/* the painting's own borders: the hole's, and the dark half against the light one; none inside a half */
	CHECK(is(AT(lo, 3, 4), 0, 0, 0) && is(AT(hi, 3, 4), 200, 100, 50) && is(AT(hi, 4, 4), 200, 100, 50));
	CHECK(is(AT(lo, 11, 4), 40, 40, 40) && is(AT(hi, 11, 4), 220, 220, 220) && is(AT(lo, 12, 4), 40, 40, 40));
	CHECK(is(AT(lo, 10, 4), 40, 40, 40) && is(AT(hi, 10, 4), 40, 40, 40) && is(AT(hi, 13, 4), 220, 220, 220));
	CHECK(AT(hi, 12, 4)[3] == 220 && AT(hi, 10, 4)[3] == 40 && AT(lo, 12, 4)[3] == 255);

	for (i = 0; i < W * W * 4; i++)
	{
		c = i & 3;
		inside = inside && ((c == 3) || mask[i / 4] || ((lo[i] <= pic[i]) && (pic[i] <= hi[i])));
	}

	CHECK(inside);

	/* a glow picture counts as its colour times its alpha */
	paint(pic, 2, 7, 2, 7, 255, 255, 255, 0);
	paint(pic, 12, 13, 2, 7, 200, 100, 0, 128);
	CHECK(rm_skin_make(pic, mask, W, W, 1, lo, hi) == 1);
	CHECK(is(AT(hi, 3, 3), 0, 0, 0));
	CHECK(is(AT(hi, 13, 4), 100, 50, 0) && is(AT(lo, 13, 4), 100, 50, 0) && is(AT(lo, 12, 4), 40, 40, 0));

	/* a picture is a row's under the row's name alone, and not by that name or its size alone */
	CHECK(NAMED("models/weapons/v_rail/skin.pcx") == &rm_skin_rows[0] && NAMED("models/weapons/v_rail/md5/skin.png"));
	CHECK(!NAMED("models/weapons/v_rail/skin.png") && !NAMED("models/weapons/g_rail/skin.pcx") && !NAMED(NULL));
	CHECK(!rm_skin_row("a/skin.pcx", W, W, pic, &sum) && !rm_skin_row(r->name, W, W, pic, &sum) && sum == rm_md5_sum(RM_MD5_SUM, pic, W * W * 4));
	CHECK(r->w == 256 && r->h == 256 && !rm_skin_row(r->name, r->w, r->h, big, &sum) && sum == rm_md5_sum(RM_MD5_SUM, big, sizeof(big)));

	/* the table: the railgun's three pictures and the twenty skins that are baked (TASK460), each with its size and sum, a glow picture after its skin and of its size, and only of a skin that is not baked; a baked skin's boxes lie in it, each a hand's or a cloth's */
	for (r = rm_skin_rows; r->name; r++, rows++)
	{
		const rm_skin_row_t *of = r->of ? NAMED(r->of) : NULL;
		const rm_skin_box_t *b;

		CHECK(r->w > 0 && r->h > 0 && r->sum != 0 && NAMED(r->name) == r);
		CHECK(!r->of || (of && of < r && !of->of && !of->baked && !r->baked && of->w == r->w && of->h == r->h));
		CHECK(r->baked == (strstr(r->name, "/v_rail/") == NULL) && (r->baked || !r->boxes));
		baked += r->baked;

		for (b = r->boxes; b && (b->what >= 0); b++)
		{
			CHECK(b->x0 >= 0 && b->x0 <= b->x1 && b->x1 < r->w && b->y0 >= 0 && b->y0 <= b->y1 && b->y1 < r->h);
			CHECK(b->what == (RM_SKIN_SOFT | RM_SKIN_WARM) || b->what == RM_SKIN_SOFT);
		}
	}

	CHECK(rows == 23 && baked == 20);
	CHECK(NAMED("models/weapons/v_shotg2/md5/skin.png")->baked && NAMED("models/weapons/v_rocket/skin.pcx")->baked);
	CHECK(!NAMED("models/weapons/v_shotg2/md5/skin_glow.png") && !NAMED("models/weapons/v_bfg/md5/skin_glow.png"));
}

/*
 * TASK460, the bake. The model: a block of 16 by 16, 8 high, with a
 * quarter cut out of it, so five of its upright edges stand out and one is
 * a corner. In the painting (BW by BH) its six sides are squares in a
 * strip: the first two one piece of a dark coat, with the edge between
 * them inside it; the third red paint, turned over, so it is a piece of
 * its own that touches the second; the fourth and fifth steel, one piece,
 * which begins at the corner; the sixth a hand in a box, with a dark patch
 * in it. The top is two parts that are flat together but apart in the
 * painting: steel with one black speck, and a dark coat that lies right
 * under the brass of the bottom.
 */
#define BW 64
#define BH 48
#define BF RM_SKIN_FINE
#define BAT(p, x, y) ((p) + ((y) * BW * BF + (x)) * 4)

static rm_skin_tri_t btris[24];
static int bnt;

static void
quad(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2, float x3, float y3, float z3,
		float u0, float v0, float u1, float v1, float u2, float v2, float u3, float v3)
{
	const float p[4][3] = { { x0, y0, z0 }, { x1, y1, z1 }, { x2, y2, z2 }, { x3, y3, z3 } };
	const float uv[4][2] = { { u0, v0 }, { u1, v1 }, { u2, v2 }, { u3, v3 } };
	static const int at[6] = { 0, 1, 2, 0, 2, 3 };
	int i;

	for (i = 0; i < 6; i++)
	{
		memcpy(btris[bnt + i / 3].pos[i % 3], p[at[i]], sizeof(p[0]));
		memcpy(btris[bnt + i / 3].uv[i % 3], uv[at[i]], sizeof(uv[0]));
	}

	bnt += 2;
}

/* a side from the corner a to the corner b of the block's outline, in the painting from u0 to u1, its foot at the row vb and its head at vt */
static void
side(const float *a, const float *b, float u0, float u1, float vb, float vt)
{
	quad(a[0], a[1], 0.0f, b[0], b[1], 0.0f, b[0], b[1], 8.0f, a[0], a[1], 8.0f, u0, vb, u1, vb, u1, vt, u0, vt);
}

static void
serial(int n, int run, void *arg, void (*fn)(void *arg, int from, int to))
{
	(void)run;
	fn(arg, 0, n);
}

/* three rows at a time, the last ones first */
static void
chunks(int n, int run, void *arg, void (*fn)(void *arg, int from, int to))
{
	int i;

	(void)run;

	for (i = (n - 1) / 3 * 3; i >= 0; i -= 3)
	{
		fn(arg, i, (i + 3 < n) ? i + 3 : n);
	}
}

/* the mean of channel c (3: the brightness, 4: red less blue) over the fine texels from x0, y0 to x1, y1, both inside */
static float
bmean(const unsigned char *p, int x0, int y0, int x1, int y1, int c)
{
	float sum = 0.0f;
	int x, y;

	for (y = y0; y <= y1; y++)
	{
		for (x = x0; x <= x1; x++)
		{
			const unsigned char *t = BAT(p, x, y);

			sum += (c < 3) ? (float)t[c] : ((c == 3) ? 0.30f * t[0] + 0.59f * t[1] + 0.11f * t[2] : (float)t[0] - (float)t[2]);
		}
	}

	return sum / (float)((x1 - x0 + 1) * (y1 - y0 + 1));
}

/* 1 when every fine texel from x0, y0 to x1, y1 is the colour r, g, b in p and flat with no highlight in s */
static int
ball(const unsigned char *p, const unsigned char *s, int x0, int y0, int x1, int y1, int r, int g, int b)
{
	int x, y, ok = 1;

	for (y = y0; y <= y1; y++)
	{
		for (x = x0; x <= x1; x++)
		{
			ok = ok && is(BAT(p, x, y), r, g, b) && (!s || is(BAT(s, x, y), 128, 128, 0));
		}
	}

	return ok;
}

static void
test_bake(void)
{
	static const float o[6][2] = { { 0.0f, 0.0f }, { 16.0f, 0.0f }, { 16.0f, 8.0f }, { 8.0f, 8.0f }, { 8.0f, 16.0f }, { 0.0f, 16.0f } };
	static const rm_skin_box_t hand[] = { { 2, 14, 17, 21, RM_SKIN_SOFT | RM_SKIN_WARM }, { 0, 0, 0, 0, -1 } };
	static const rm_skin_box_t any[] = { { 2, 2, 10, 10, RM_SKIN_SOFT }, { 0, 0, 0, 0, -1 } };
	static const int rects[8][7] = { { 2, 2, 25, 9, 34, 34, 38 }, { 26, 2, 33, 9, 200, 40, 30 }, { 40, 2, 55, 9, 120, 120, 126 },
		{ 2, 14, 17, 21, 200, 150, 120 }, { 2, 26, 17, 33, 96, 100, 96 }, { 22, 34, 29, 41, 34, 34, 38 }, { 22, 26, 37, 33, 190, 150, 60 },
		{ 44, 30, 51, 37, 190, 150, 60 } };
	static unsigned char pic[BW * BH * 4], col[BW * BH * BF * BF * 4], slp[BW * BH * BF * BF * 4], col2[BW * BH * BF * BF * 4],
		slp2[BW * BH * BF * BF * 4];
	static const unsigned char skin[3] = { 200, 150, 120 }, steel[3] = { 130, 126, 120 }, wood[3] = { 120, 80, 40 };
	float edge, inside, d;
	int i, c, x, y, far = 0, steep = 0, within = 1, lo = 255;

	/* what a box says: skin's colours in it are skin, steel and wood in it are not, and nothing outside it is; a box for every colour takes them all */
	CHECK(rm_skin_what(hand, 4, 16, skin) == RM_SKIN_SOFT && rm_skin_what(hand, 4, 12, skin) == RM_SKIN_BARE && rm_skin_what(NULL, 4, 16, skin) == RM_SKIN_BARE);
	CHECK(rm_skin_what(hand, 4, 16, steel) == RM_SKIN_BARE);
	CHECK(rm_skin_what(hand, 4, 16, wood) == RM_SKIN_BARE);
	CHECK(rm_skin_what(any, 4, 4, steel) == RM_SKIN_SOFT && rm_skin_what(any, 11, 4, steel) == RM_SKIN_BARE);

	/* a slope out of its picture: 128 is flat, 255 the steepest, and the bake writes what the shader reads */
	CHECK(fabsf(mtl_skin_slope(128.0f / 255.0f)) < 1.0e-5f && fabsf(mtl_skin_slope(1.0f) - MTL_SKIN_SLOPE) < 1.0e-5f);
	CHECK(fabsf(mtl_skin_slope(1.0f / 255.0f) + mtl_skin_slope(1.0f)) < 1.0e-5f && MTL_SKIN_SLOPE == RM_SKIN_SLOPE);

	memset(pic, 0, sizeof(pic));

	for (i = 0; i < BW * BH; i++)
	{
		pic[i * 4 + 3] = 255;
	}

	for (i = 0; i < 8; i++)
	{
		for (y = rects[i][1]; y <= rects[i][3]; y++)
		{
			for (x = rects[i][0]; x <= rects[i][2]; x++)
			{
				pic[(y * BW + x) * 4] = (unsigned char)rects[i][4];
				pic[(y * BW + x) * 4 + 1] = (unsigned char)rects[i][5];
				pic[(y * BW + x) * 4 + 2] = (unsigned char)rects[i][6];
			}
		}
	}

	/* the dark patch in the hand, and the speck in the steel of the top */
	for (y = 15; y <= 20; y++)
	{
		for (x = 7; x <= 12; x++)
		{
			pic[(y * BW + x) * 4] = 24;
			pic[(y * BW + x) * 4 + 1] = 18;
			pic[(y * BW + x) * 4 + 2] = 14;
		}
	}

	pic[(30 * BW + 9) * 4] = pic[(30 * BW + 9) * 4 + 1] = pic[(30 * BW + 9) * 4 + 2] = 10;

	bnt = 0;
	side(o[0], o[1], 2.0f, 18.0f, 10.0f, 2.0f);
	side(o[1], o[2], 18.0f, 26.0f, 10.0f, 2.0f);
	side(o[2], o[3], 26.0f, 34.0f, 2.0f, 10.0f);
	side(o[3], o[4], 40.0f, 48.0f, 10.0f, 2.0f);
	side(o[4], o[5], 48.0f, 56.0f, 10.0f, 2.0f);
	side(o[5], o[0], 2.0f, 18.0f, 22.0f, 14.0f);
	quad(0.0f, 0.0f, 8.0f, 16.0f, 0.0f, 8.0f, 16.0f, 8.0f, 8.0f, 0.0f, 8.0f, 8.0f, 2.0f, 26.0f, 18.0f, 26.0f, 18.0f, 34.0f, 2.0f, 34.0f);
	quad(0.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 16.0f, 8.0f, 0.0f, 16.0f, 8.0f, 22.0f, 34.0f, 30.0f, 34.0f, 30.0f, 42.0f, 22.0f, 42.0f);
	quad(0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 0.0f, 16.0f, 8.0f, 0.0f, 16.0f, 0.0f, 0.0f, 22.0f, 26.0f, 22.0f, 34.0f, 38.0f, 34.0f, 38.0f, 26.0f);
	quad(0.0f, 8.0f, 0.0f, 0.0f, 16.0f, 0.0f, 8.0f, 16.0f, 0.0f, 8.0f, 8.0f, 0.0f, 44.0f, 30.0f, 44.0f, 38.0f, 52.0f, 38.0f, 52.0f, 30.0f);
	CHECK(bnt == 20);

	CHECK(rm_skin_bake(pic, BW, BH, btris, bnt, hand, serial, col, slp) == 1);
	CHECK(rm_skin_bake(pic, BW, BH, btris, 0, hand, serial, col2, slp2) == 0);

	/* the hand is the painting alone, flat, with no highlight: the skin, and the dark patch in it, which is of the hand's piece */
	CHECK(ball(col, slp, 12, 64, 19, 79, 200, 150, 120));
	CHECK(ball(col, slp, 36, 68, 43, 75, 24, 18, 14));

	/* a piece is carried past its border: the hand's colour lies six fine texels into the ground, which is black in the painting */
	CHECK(ball(col, NULL, 72, 60, 77, 84, 200, 150, 120));
	CHECK(is(BAT(col, 240, 180), 0, 0, 0) && is(BAT(slp, 240, 180), 128, 128, 0));

	/* no seam: the dark coat of the top keeps the brass that touches it out, up to its last fine texel */
	CHECK(bmean(col, 100, 136, 108, 136, 4) <= 12.0f && bmean(col, 100, 136, 108, 136, 0) <= 80.0f);

	/* and that border, where the top's two parts are flat together, is no edge: it is as bright as the part's middle */
	d = bmean(col, 100, 136, 108, 141, 3) - bmean(col, 100, 148, 108, 156, 3);
	CHECK(fabsf(d) <= 3.0f);

	/* the edges that stand out are worn: the dark coat is lighter within a texel of them than three texels away from all */
	edge = (bmean(col, 68, 12, 75, 35, 3) + bmean(col, 12, 8, 99, 11, 3) + bmean(col, 12, 36, 99, 39, 3)) / 3.0f;
	inside = (bmean(col, 24, 20, 56, 27, 3) + bmean(col, 84, 20, 92, 27, 3)) / 2.0f;
	CHECK(edge >= inside + 3.0f);

	/* the corner is dirty, not worn: the red paint is darker beside it than in its middle, and still red */
	CHECK(bmean(col, 130, 16, 135, 31, 0) <= bmean(col, 112, 16, 123, 31, 0) - 8.0f);
	CHECK(bmean(col, 130, 16, 135, 31, 4) >= 60.0f);

	/* each piece keeps its mean colour, here within 2 of 255 (4 on a weapon's skin) */
	for (i = 0; i < 8; i++)
	{
		for (c = 0; c < 3; c++)
		{
			float mean = 0.0f;

			for (y = rects[i][1]; y <= rects[i][3]; y++)
			{
				for (x = rects[i][0]; x <= rects[i][2]; x++)
				{
					mean += (float)pic[(y * BW + x) * 4 + c];
				}
			}

			mean /= (float)((rects[i][2] - rects[i][0] + 1) * (rects[i][3] - rects[i][1] + 1));
			d = bmean(col, rects[i][0] * BF, rects[i][1] * BF, rects[i][2] * BF + BF - 1, rects[i][3] * BF + BF - 1, c) - mean;
			within = within && (fabsf(d) <= 2.0f);
		}
	}

	CHECK(within);

	/* nothing is smoother than before: the black speck of one texel is darker in its middle than it is drawn between four texels (28.7) */
	for (y = 120; y <= 123; y++)
	{
		for (x = 36; x <= 39; x++)
		{
			const unsigned char *t = BAT(col, x, y);
			const int l = (t[0] * 30 + t[1] * 59 + t[2] * 11) / 100;

			lo = (l < lo) ? l : lo;
		}
	}

	CHECK(lo <= 26);

	/* the slopes: some where the coat is chipped, none past their range, and a highlight's share on the steel */
	for (i = 0; i < BW * BH * BF * BF; i++)
	{
		steep += (slp[i * 4] > 148) || (slp[i * 4] < 108) || (slp[i * 4 + 1] > 148) || (slp[i * 4 + 1] < 108);
		far += (slp[i * 4] < 1) || (slp[i * 4 + 1] < 1) || (slp[i * 4 + 3] != 255) || (col[i * 4 + 3] != 255);
	}

	CHECK(steep > 50 && far == 0 && BAT(slp, 190, 24)[2] > 60 && BAT(slp, 40, 24)[2] < 60);

	/* the rows in any order and in parts give the same two pictures */
	CHECK(rm_skin_bake(pic, BW, BH, btris, bnt, hand, chunks, col2, slp2) == 1);
	CHECK(!memcmp(col, col2, sizeof(col)) && !memcmp(slp, slp2, sizeof(slp)));

	/* the model wound the other way round is the same thing: its edges still stand out and its corner is still one */
	for (i = 0; i < bnt; i++)
	{
		float t[3], u[2];

		memcpy(t, btris[i].pos[1], sizeof(t));
		memcpy(btris[i].pos[1], btris[i].pos[2], sizeof(t));
		memcpy(btris[i].pos[2], t, sizeof(t));
		memcpy(u, btris[i].uv[1], sizeof(u));
		memcpy(btris[i].uv[1], btris[i].uv[2], sizeof(u));
		memcpy(btris[i].uv[2], u, sizeof(u));
	}

	CHECK(rm_skin_bake(pic, BW, BH, btris, bnt, hand, serial, col2, slp2) == 1);

	for (i = 0, far = 0; i < BW * BH * BF * BF * 4; i++)
	{
		far += (col[i] > col2[i] + 2) || (col2[i] > col[i] + 2);
	}

	CHECK(far == 0);
}

int
main(void)
{
	test_border();
	test_material();
	test_grain();
	test_picture();
	test_bake();
	printf("rm_skin_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
