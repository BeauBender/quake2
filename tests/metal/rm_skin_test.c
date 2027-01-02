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

	/* what a row's boxes say of a place (TASK460): skin and cloth are soft, a dull thing is not and never shines, and with no box the colour says it all */
	CHECK(mtl_skin_soft(0.0f) == 1.0f && mtl_skin_soft(0.2f) == 0.5f && mtl_skin_soft(0.4f) == 0.0f && mtl_skin_soft(1.0f) == 0.0f);
	CHECK(mtl_skin_bare(1.0f) == 1.0f && mtl_skin_bare(0.95f) == 1.0f && mtl_skin_bare(0.75f) == 0.625f && mtl_skin_bare(0.0f) == 0.0f);
	CHECK(mtl_skin_soft(RM_SKIN_DULL / 255.0f) == 0.0f && mtl_skin_bare(RM_SKIN_DULL / 255.0f) < 0.01f);
	CHECK(mtl_skin_soft(RM_SKIN_SOFT / 255.0f) == 1.0f && mtl_skin_bare(RM_SKIN_BARE / 255.0f) == 1.0f);
	/* a texel that is square on the screen, or half again as long as wide, keeps its grain and relief; four times as long, or flat, it has none; which way round it lies is the same */
	CHECK(mtl_skin_even(2.0f, 1.0f) == 1.0f && mtl_skin_even(3.25f, 1.5f) == 1.0f && mtl_skin_even(2.0f, -1.0f) == 1.0f);
	CHECK(mtl_skin_even(17.0f, 4.0f) == 0.0f && mtl_skin_even(17.0f, -4.0f) == 0.0f && mtl_skin_even(1.0f, 0.0f) == 0.0f);
	CHECK(mtl_skin_even(10.0f, 3.0f) > 0.2f && mtl_skin_even(10.0f, 3.0f) < 0.8f);
	/* a place seen from the front has its relief, from either side of it; seen from the side it has none */
	CHECK(mtl_skin_facing(1.0f) == 1.0f && mtl_skin_facing(-1.0f) == 1.0f && mtl_skin_facing(MTL_SKIN_FACING_HI) == 1.0f);
	CHECK(mtl_skin_facing(0.0f) == 0.0f && mtl_skin_facing(MTL_SKIN_FACING_LO) == 0.0f && mtl_skin_facing(-0.1f) == 0.0f && fabsf(mtl_skin_facing(0.35f) - 0.5f) < 1.0e-5f);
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
	/* skin over the left island and the ground about it, where it is of a warm colour; a dull thing, the light half of the right island; skin that is grey is none */
	static const rm_skin_box_t boxes[] = { { 0, 0, 8, 9, RM_SKIN_SOFT | RM_SKIN_WARM }, { 12, 2, 13, 7, RM_SKIN_DULL },
		{ 10, 2, 10, 7, RM_SKIN_SOFT | RM_SKIN_WARM }, { 0, 0, 0, 0, -1 } };
	const rm_skin_box_t *b;
	const rm_skin_row_t *r = &rm_skin_rows[1];
	unsigned long long sum;
	int i, c, inside = 1, rows = 0;

	paint(pic, 0, 15, 0, 15, 0, 0, 0, 255);
	paint(pic, 2, 7, 2, 7, 200, 150, 110, 255);
	paint(pic, 4, 5, 4, 5, 0, 0, 0, 255);
	paint(pic, 10, 11, 2, 7, 40, 40, 40, 255);
	paint(pic, 12, 13, 2, 7, 220, 220, 220, 255);

	/* the ground is what is joined to the first texel: not the hole, which is part of the painting */
	rm_skin_mask(pic, W, W, mask);
	CHECK(mask[0] == 1 && mask[3 * W + 8] == 1 && mask[15 * W + 15] == 1 && mask[2 * W + 2] == 0 && mask[4 * W + 12] == 0);
	CHECK(mask[4 * W + 4] == 0 && mask[5 * W + 5] == 0);

	/* an island's edge has no border, and its colour lies under the ground beside it */
	CHECK(rm_skin_make(pic, mask, W, W, 0, NULL, lo, hi) == 1);
	CHECK(is(AT(lo, 2, 2), 200, 150, 110) && is(AT(hi, 2, 2), 200, 150, 110) && is(AT(lo, 7, 6), 200, 150, 110));
	CHECK(AT(hi, 1, 3)[3] == 160 && AT(hi, 0, 3)[3] == 160 && is(AT(lo, 1, 3), 200, 150, 110));
	CHECK(AT(hi, 8, 12)[3] == 0 && is(AT(hi, 8, 12), 0, 0, 0));
	/* the painting's own borders: the hole's, and the dark half against the light one; none inside a half */
	CHECK(is(AT(lo, 3, 4), 0, 0, 0) && is(AT(hi, 3, 4), 200, 150, 110) && is(AT(hi, 4, 4), 200, 150, 110));
	CHECK(is(AT(lo, 11, 4), 40, 40, 40) && is(AT(hi, 11, 4), 220, 220, 220) && is(AT(lo, 12, 4), 40, 40, 40));
	CHECK(is(AT(lo, 10, 4), 40, 40, 40) && is(AT(hi, 10, 4), 40, 40, 40) && is(AT(hi, 13, 4), 220, 220, 220));
	CHECK(AT(hi, 12, 4)[3] == 220 && AT(hi, 10, 4)[3] == 40 && AT(lo, 12, 4)[3] == 255);

	for (i = 0; i < W * W * 4; i++)
	{
		c = i & 3;
		inside = inside && ((c == 3) || mask[i / 4] || ((lo[i] <= pic[i]) && (pic[i] <= hi[i])));
	}

	CHECK(inside);

	/* with no box every place is what its colour says, the ground too */
	for (i = 0, c = 1; i < W * W; i++)
	{
		c = c && (lo[i * 4 + 3] == RM_SKIN_BARE);
	}

	CHECK(c);

	/* a row's boxes (TASK460): a hand is skin in all of its island, its black hole and the ground beside it too, so no rim of it is metal */
	CHECK(rm_skin_make(pic, mask, W, W, 0, boxes, lo, hi) == 1);
	CHECK(AT(lo, 2, 2)[3] == RM_SKIN_SOFT && AT(lo, 7, 7)[3] == RM_SKIN_SOFT && AT(lo, 4, 4)[3] == RM_SKIN_SOFT);
	CHECK(AT(lo, 1, 3)[3] == RM_SKIN_SOFT && AT(lo, 0, 3)[3] == RM_SKIN_SOFT && AT(lo, 8, 12)[3] == RM_SKIN_BARE);
	/* a dull thing is every texel of its box, and the texel beside it; a grey texel in a box of skin is no skin */
	CHECK(AT(lo, 13, 4)[3] == RM_SKIN_DULL && AT(lo, 12, 2)[3] == RM_SKIN_DULL && AT(lo, 11, 4)[3] == RM_SKIN_DULL);
	CHECK(AT(lo, 10, 4)[3] == RM_SKIN_BARE && AT(lo, 10, 6)[3] == RM_SKIN_BARE);
	/* wood beside a hand, brown with little blue, is no skin either */
	paint(pic, 10, 11, 2, 7, 120, 90, 45, 255);
	CHECK(rm_skin_make(pic, mask, W, W, 0, boxes, lo, hi) == 1 && AT(lo, 10, 5)[3] == RM_SKIN_BARE && AT(lo, 3, 3)[3] == RM_SKIN_SOFT);
	paint(pic, 10, 11, 2, 7, 40, 40, 40, 255);
	CHECK(rm_skin_make(pic, mask, W, W, 0, boxes, lo, hi) == 1);
	/* the colours and the height are as without boxes */
	CHECK(is(AT(lo, 3, 4), 0, 0, 0) && is(AT(hi, 3, 4), 200, 150, 110) && AT(hi, 12, 4)[3] == 220 && AT(hi, 1, 3)[3] == 160);

	/* a glow picture counts as its colour times its alpha */
	paint(pic, 2, 7, 2, 7, 255, 255, 255, 0);
	paint(pic, 12, 13, 2, 7, 200, 100, 0, 128);
	CHECK(rm_skin_make(pic, mask, W, W, 1, NULL, lo, hi) == 1);
	CHECK(is(AT(hi, 3, 3), 0, 0, 0));
	CHECK(is(AT(hi, 13, 4), 100, 50, 0) && is(AT(lo, 13, 4), 100, 50, 0) && is(AT(lo, 12, 4), 40, 40, 0));

	/* a picture is a row's under the row's name alone, and not by that name or its size alone */
	CHECK(NAMED("models/weapons/v_rail/skin.pcx") == &rm_skin_rows[0] && NAMED("models/weapons/v_rail/md5/skin.png"));
	CHECK(!NAMED("models/weapons/v_rail/skin.png") && !NAMED("models/weapons/g_rail/skin.pcx") && !NAMED(NULL));
	CHECK(!rm_skin_row("a/skin.pcx", W, W, pic, &sum) && !rm_skin_row(r->name, W, W, pic, &sum) && sum == rm_md5_sum(RM_MD5_SUM, pic, W * W * 4));
	CHECK(r->w == 256 && r->h == 256 && !rm_skin_row(r->name, r->w, r->h, big, &sum) && sum == rm_md5_sum(RM_MD5_SUM, big, sizeof(big)));

	/* the table: each picture with its size and sum, a glow picture after its skin and of its size; a box lies inside its picture and says skin of a warm colour or a dull thing; a glow picture has none */
	for (r = rm_skin_rows; r->name; r++, rows++)
	{
		const rm_skin_row_t *of = r->of ? NAMED(r->of) : NULL;

		CHECK(r->w > 0 && r->h > 0 && r->sum != 0 && NAMED(r->name) == r);
		CHECK(r->grain > 0.0f && r->grain <= 1.0f && (r->even == 0.0f || r->even == 1.0f) && r->shine >= 0.0f && r->shine <= 1.0f);
		CHECK(r->relief == 0.0f || r->relief == 1.0f);
		CHECK(!r->of || (of && of < r && !of->of && of->w == r->w && of->h == r->h && !r->boxes));

		for (b = r->boxes; b && (b->what >= 0); b++)
		{
			CHECK(b->x0 >= 0 && b->x0 <= b->x1 && b->x1 < r->w && b->y0 >= 0 && b->y0 <= b->y1 && b->y1 < r->h);
			CHECK(b->what == (RM_SKIN_SOFT | RM_SKIN_WARM) || b->what == RM_SKIN_DULL);
		}
	}

	/* the railgun's three (TASK437), its skins with no box, and the ten other weapons' (TASK460): a skin of 1997 and the re-release's each, and seven glow pictures */
	CHECK(rows == 28 && !rm_skin_rows[0].boxes && !rm_skin_rows[1].boxes);
	/* the shotgun's glow picture is left out, its skin is not */
	CHECK(!NAMED("models/weapons/v_shotg/md5/skin_glow.png") && NAMED("models/weapons/v_shotg/md5/skin.png"));
	/* the rocket launcher's skin of 1997 is left out: drawn as it is */
	CHECK(!NAMED("models/weapons/v_rocket/skin.pcx") && NAMED("models/weapons/v_rocket/md5/skin.png"));
	/* the railgun is drawn as it was: all of the grain and of the highlight, drawn out or not */
	CHECK(rm_skin_rows[0].grain == 1.0f && rm_skin_rows[1].grain == 1.0f && rm_skin_rows[0].even == 0.0f && rm_skin_rows[1].even == 0.0f);
	CHECK(rm_skin_rows[0].shine == 1.0f && rm_skin_rows[1].shine == 1.0f && rm_skin_rows[0].relief == 1.0f && rm_skin_rows[1].relief == 1.0f);
	/* a skin of 1997 of the ten has no slopes and no highlight, the re-release's has both */
	{
		const rm_skin_row_t *of97 = NAMED("models/weapons/v_blast/skin.pcx"), *ofrr = NAMED("models/weapons/v_blast/md5/skin.png");

		CHECK(of97->relief == 0.0f && of97->shine == 0.0f);
		CHECK(ofrr->relief == 1.0f && ofrr->shine > 0.0f);
	}
	CHECK(NAMED("models/weapons/v_blast/skin.pcx") && NAMED("models/weapons/v_blast/skin.pcx")->boxes && NAMED("models/weapons/v_handgr/md5/skin_glow.png"));
	CHECK(NAMED("models/weapons/v_chain/md5/skin.png") && !NAMED("models/weapons/v_chain/md5/skin.png")->boxes && !NAMED("models/weapons/v_chain/md5/skin_glow.png"));
}

int
main(void)
{
	test_border();
	test_material();
	test_grain();
	test_picture();
	printf("rm_skin_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
