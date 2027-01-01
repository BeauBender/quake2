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
 * (rm_skinpure.c), on a small atlas made here. tests/check-ref-metal.sh
 * runs it, and once more on each of its mutants of the two files.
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

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* a border is redrawn only where the colours differ and the setting is on; it stays where it was and is a pixel and a half wide */
static void
test_border(void)
{
	const float fw = 0.05f;
	float t, last = -1.0f;

	CHECK(mtl_skin_edge(1.0f, 0.0f) == 0.0f);
	CHECK(mtl_skin_edge(MTL_SKIN_EDGE_LO, 1.0f) == 0.0f);
	CHECK(mtl_skin_edge(MTL_SKIN_EDGE_HI, 1.0f) == 1.0f && mtl_skin_edge(1.7f, MTL_SKIN_MAX) == 1.0f);

	for (t = 0.0f; t <= 1.0f; t += 0.0625f)
	{
		const float s = mtl_skin_step(t, fw, 1.0f);

		CHECK(mtl_skin_step(t, fw, 0.0f) == t);
		CHECK(s >= last && s >= 0.0f && s <= 1.0f);
		last = s;
	}

	CHECK(mtl_skin_step(0.5f, fw, 1.0f) == 0.5f && mtl_skin_step(0.5f, 0.0f, 1.0f) == 0.5f);
	CHECK(mtl_skin_step(0.5f + 0.6f * fw, fw, 1.0f) < 1.0f && mtl_skin_step(0.5f - 0.6f * fw, fw, 1.0f) > 0.0f);
	CHECK(mtl_skin_step(0.5f + 0.76f * fw, fw, 1.0f) == 1.0f && mtl_skin_step(0.5f - 0.76f * fw, fw, 1.0f) == 0.0f);
	CHECK(mtl_skin_step(0.7f, 0.0f, 1.0f) == 1.0f);
}

/* bare metal is grey and light, and it alone shines; a flat place keeps its texel, and a slope changes it within limits */
static void
test_material_and_light(void)
{
	float lum[4] = { 0.3f, 0.3f, 0.3f, 0.3f }, dir[3], x;

	CHECK(mtl_skin_metal(0.6f, 0.6f, 0.62f) == 1.0f);
	CHECK(mtl_skin_metal(0.8f, 0.3f, 0.1f) == 0.0f);
	CHECK(mtl_skin_metal(0.1f, 0.1f, 0.1f) == 0.0f && mtl_skin_metal(0.0f, 0.0f, 0.0f) == 0.0f);
	CHECK(mtl_skin_shine(1.0f, 0.0f, 1.0f) == 0.0f);
	CHECK(mtl_skin_shine(1.0f, 1.0f, 0.0f) == 0.0f && mtl_skin_shine(1.0f, 1.0f, 1.0f) == MTL_SKIN_SHINE);
	CHECK(mtl_skin_shine(0.9f, 1.0f, 1.0f) < 0.06f * MTL_SKIN_SHINE && mtl_skin_shine(-1.0f, 1.0f, 1.0f) == 0.0f);
	CHECK(fabsf(mtl_skin_shine(0.9f, 1.0f, 1.0f) / MTL_SKIN_SHINE - powf(0.9f, MTL_SKIN_SHINE_POWER)) < 0.001f);

	for (x = 0.0f; x <= 1.0f; x += 0.125f)
	{
		CHECK(mtl_skin_ratio(x, x) == 1.0f);
		CHECK(mtl_skin_ratio(x, 1.0f) >= mtl_skin_ratio(x, 0.5f) && mtl_skin_ratio(x, 0.5f) >= mtl_skin_ratio(x, 0.0f));
	}

	CHECK(mtl_skin_ratio(0.0f, 1.0f) <= MTL_SKIN_RATIO_MAX && mtl_skin_ratio(0.0f, 1.0f) > 1.5f);
	CHECK(mtl_skin_ratio(1.0f, 0.0f) >= MTL_SKIN_RATIO_MIN && mtl_skin_ratio(1.0f, 0.0f) < 0.7f);

	/* even light comes from above; it leans to the brighter side, by 50 degrees at the most, whatever the samples are */
	rm_skin_light(lum, dir);
	CHECK(dir[0] == 0.0f && dir[1] == 0.0f && dir[2] == 1.0f);
	lum[1] = 0.5f;
	rm_skin_light(lum, dir);
	CHECK(dir[0] > 0.2f && dir[1] == 0.0f && fabsf(dir[0] * dir[0] + dir[2] * dir[2] - 1.0f) < 1.0e-5f);
	lum[1] = 1000.0f;
	lum[2] = 1000.0f;
	rm_skin_light(lum, dir);
	CHECK(dir[0] > 0.0f && dir[1] < 0.0f && dir[2] >= 0.64f);
	lum[0] = lum[1] = lum[2] = lum[3] = 0.0f;
	rm_skin_light(lum, dir);
	CHECK(dir[2] == 1.0f);
	lum[3] = nanf("");
	rm_skin_light(lum, dir);
	CHECK(dir[2] >= 0.64f && dir[2] <= 1.0f && fabsf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2] - 1.0f) < 1.0e-5f);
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
			CHECK(mtl_skin_grain(x, y, (float)(i & 1), 0.5f) == 0.0f);
		}
	}

	CHECK(fabs(sum / 40000.0) < 0.004);
	CHECK(far > 0.02f && far <= 0.135f);
	CHECK(differ > 0.02f);
	CHECK(jump < 0.01f);
	CHECK(mtl_skin_fade(100.0f, MTL_SKIN_GRAIN_FINE) == 1.0f && mtl_skin_fade(2.0f * MTL_SKIN_GRAIN_PIXELS, 1.0f) == 1.0f);
}

/* a 16 x 16 atlas: black ground, an island with a black hole in it, and an island that is dark on the left and light on the right */
#define W 16
#define AT(p, x, y) ((p) + ((y) * W + (x)) * 4)

static void
paint(unsigned char *pic, int x0, int x1, int y0, int y1, int r, int g, int b, int a)
{
	int x, y;

	for (y = y0; y <= y1; y++)
	{
		for (x = x0; x <= x1; x++)
		{
			const unsigned char c[4] = { (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a };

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
	static unsigned char pic[W * W * 4], lo[W * W * 4], hi[W * W * 4], mask[W * W];
	rm_skin_row_t row = { "a/skin.pcx", W, W, 0, NULL };
	const rm_skin_row_t *r;
	unsigned long long sum;
	int i, c, inside = 1, rows = 0;

	paint(pic, 0, 15, 0, 15, 0, 0, 0, 255);
	paint(pic, 2, 7, 2, 7, 200, 100, 50, 255);
	paint(pic, 4, 5, 4, 5, 0, 0, 0, 255);
	paint(pic, 10, 11, 2, 7, 40, 40, 40, 255);
	paint(pic, 12, 13, 2, 7, 220, 220, 220, 255);

	/* the ground is what is joined to the first texel: not the hole, which is part of the painting */
	rm_skin_mask(pic, W, W, mask);
	CHECK(mask[0] == 1 && mask[3 * W + 8] == 1 && mask[15 * W + 15] == 1 && mask[2 * W + 2] == 0 && mask[4 * W + 12] == 0);
	CHECK(mask[4 * W + 4] == 0 && mask[5 * W + 5] == 0);

	/* the ground counts for nothing: an island's edge has no border, and its colour lies under the ground beside it */
	CHECK(rm_skin_make(pic, mask, W, W, 0, lo, hi) == 1);
	CHECK(is(AT(lo, 2, 2), 200, 100, 50) && is(AT(hi, 2, 2), 200, 100, 50) && is(AT(lo, 7, 6), 200, 100, 50));
	CHECK(AT(hi, 1, 3)[3] == 124 && AT(hi, 0, 3)[3] == 124 && is(AT(lo, 1, 3), 200, 100, 50));
	CHECK(AT(hi, 8, 12)[3] == 0 && is(AT(hi, 8, 12), 0, 0, 0));
	/* the painting's own borders: the hole's, and the dark half against the light one; none inside a half */
	CHECK(is(AT(lo, 3, 4), 0, 0, 0) && is(AT(hi, 3, 4), 200, 100, 50) && is(AT(hi, 4, 4), 200, 100, 50));
	CHECK(is(AT(lo, 11, 4), 40, 40, 40) && is(AT(hi, 11, 4), 220, 220, 220) && is(AT(lo, 12, 4), 40, 40, 40));
	CHECK(is(AT(lo, 10, 4), 40, 40, 40) && is(AT(hi, 10, 4), 40, 40, 40) && is(AT(hi, 13, 4), 220, 220, 220));
	CHECK(AT(hi, 12, 4)[3] == 220 && AT(hi, 10, 4)[3] == 40 && AT(lo, 12, 4)[3] == 255);

	for (i = 0; i < W * W; i++)
	{
		for (c = 0; c < 3; c++)
		{
			inside = inside && (mask[i] || ((lo[i * 4 + c] <= pic[i * 4 + c]) && (pic[i * 4 + c] <= hi[i * 4 + c])));
		}
	}

	CHECK(inside);

	/* a glow picture counts as its colour times its alpha */
	paint(pic, 2, 7, 2, 7, 255, 255, 255, 0);
	paint(pic, 12, 13, 2, 7, 200, 100, 0, 128);
	CHECK(rm_skin_make(pic, mask, W, W, 1, lo, hi) == 1);
	CHECK(is(AT(hi, 3, 3), 0, 0, 0));
	CHECK(is(AT(hi, 13, 4), 100, 50, 0) && is(AT(lo, 13, 4), 100, 50, 0) && is(AT(lo, 12, 4), 40, 40, 0));

	/* a picture is the row's by its size and every byte, under the row's name alone */
	row.sum = rm_md5_sum(RM_MD5_SUM, pic, W * W * 4);
	CHECK(rm_skin_is(&row, W, W, pic, &sum) == 1 && sum == row.sum);
	pic[W * W * 4 - 2] ^= 1;
	CHECK(rm_skin_is(&row, W, W, pic, &sum) == 0);
	pic[W * W * 4 - 2] ^= 1;
	CHECK(rm_skin_is(&row, W, W / 2, pic, &sum) == 0 && rm_skin_is(&row, 0, 0, pic, &sum) == 0 && rm_skin_is(NULL, W, W, pic, &sum) == 0);
	CHECK(rm_skin_row("models/weapons/v_rail/skin.pcx") == &rm_skin_rows[0] && rm_skin_row("models/weapons/v_rail/md5/skin.png"));
	CHECK(!rm_skin_row("models/weapons/v_rail/skin.png") && !rm_skin_row("models/weapons/g_rail/skin.pcx") && !rm_skin_row(NULL));

	/* the table: the railgun's three pictures, each with its size and sum, a glow picture after its skin and of its size */
	for (r = rm_skin_rows; r->name; r++, rows++)
	{
		const rm_skin_row_t *of = r->of ? rm_skin_row(r->of) : NULL;

		CHECK(r->w > 0 && r->h > 0 && r->sum != 0 && rm_skin_row(r->name) == r);
		CHECK(!r->of || (of && of < r && !of->of && of->w == r->w && of->h == r->h));
	}

	CHECK(rows == 3);
}

int
main(void)
{
	test_border();
	test_material_and_light();
	test_grain();
	test_picture();
	printf("rm_skin_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
