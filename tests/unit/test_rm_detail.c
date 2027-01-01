/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * TASK432: the pure part of a wall's detail up close,
 * src/client/refresh/metal/rm_detail.c, and the arithmetic that its
 * shaders use, common/mtl_detail_math.h.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/header/rm_detail.h"

#define N MTL_DETAIL_SIZE

static unsigned char pic[N * N * 4], again[N * N * 4];

TEST(rm_detail_knows_its_one_texture)
{
	T_CHECK(rm_detail_material("textures/e1u1/metal2_1.wal") == RM_DETAIL_RUST);
	T_CHECK(rm_detail_material("textures/E1U1/METAL2_1.tga") == RM_DETAIL_RUST);
	T_CHECK(rm_detail_material("textures/e1u1/metal2_10.wal") == RM_DETAIL_NONE);
	T_CHECK(rm_detail_material("textures/e1u1/metal2_.wal") == RM_DETAIL_NONE);
	T_CHECK(rm_detail_material("e1u1/metal2_1.wal") == RM_DETAIL_NONE);
	T_CHECK(rm_detail_material("") == RM_DETAIL_NONE);
	T_CHECK(rm_detail_material(NULL) == RM_DETAIL_NONE);
}

static void
t_level(int material, double least)
{
	long sum[3] = { 0, 0, 0 }, var[3] = { 0, 0, 0 };
	double factor = 0;
	int i, k;

	T_REQUIRE(rm_detail_picture(material, pic));

	for (i = 0; i < N * N; i++)
	{
		for (k = 0; k < 3; k++)
		{
			const int v = pic[i * 4 + k] - 128;

			sum[k] += v;
			var[k] += (long)v * v;
		}

		factor += mtl_detail_color(pic[i * 4] / 255.0f, 1.0f);
	}

	T_EQ_INT(sum[0], 0);
	T_EQ_INT(sum[1], 0);
	T_EQ_INT(sum[2], 0);
	T_CHECK(fabs(factor / (N * N) - 1.0) < 1e-5);

	/* and there is something to see in each */
	for (k = 0; k < 3; k++)
	{
		const double dev = sqrt((double)var[k] / (N * N));

		T_CHECK((dev > least) && (dev < 64.0));
	}

	/* the same picture each time */
	T_REQUIRE(rm_detail_picture(material, again));
	T_CHECK(!memcmp(pic, again, sizeof(pic)));
}

TEST(rm_detail_picture_is_level_on_the_whole)
{
	t_level(RM_DETAIL_RUST, 8.0);
	t_level(RM_DETAIL_METAL, 0.4);
}

/* the mean step between two columns (or rows) a and b of channel k */
static double
t_step(int a, int b, int k, int rows)
{
	double s = 0;
	int i;

	for (i = 0; i < N; i++)
	{
		const int p = rows ? a * N + i : i * N + a, q = rows ? b * N + i : i * N + b;

		s += abs(pic[p * 4 + k] - pic[q * 4 + k]);
	}

	return s / N;
}

static void
t_tiles(int material)
{
	int rows, k, i;

	T_REQUIRE(rm_detail_picture(material, pic));

	for (rows = 0; rows < 2; rows++)
	{
		for (k = 0; k < 4; k++)
		{
			double most = 0;

			for (i = 0; i < N - 1; i++)
			{
				most = fmax(most, t_step(i, i + 1, k, rows));
			}

			/* over the edge as between two neighbours inside */
			T_CHECK(t_step(N - 1, 0, k, rows) <= most);
			/* a seam would show (in the colour and the height; the slopes of two neighbours can differ as much as any two): columns that are no neighbours differ by more than that */
			T_CHECK((k == 1) || (k == 2) || (t_step(N - 1, N / 2, k, rows) > t_step(N - 1, 0, k, rows)));
		}
	}
}

TEST(rm_detail_picture_tiles_without_a_seam)
{
	t_tiles(RM_DETAIL_RUST);
	t_tiles(RM_DETAIL_METAL);
}

TEST(rm_detail_shapes_keep_the_rivets_the_seams_and_the_rust)
{
	static unsigned char in[64 * 128 * 4];
	unsigned char *out;
	const char *name = "textures/e1u1/metal2_1.wal";
	long sum[2] = { 0, 0 };
	int x, y, w = 0, h = 0;

	/* bare grey metal, and a square of rust in it */
	for (y = 0; y < 128; y++)
	{
		for (x = 0; x < 64; x++)
		{
			const int rusty = (x >= 24) && (x < 40) && (y >= 50) && (y < 70);
			unsigned char *t = &in[(y * 64 + x) * 4];

			t[0] = 70;
			t[1] = rusty ? 40 : 70;
			t[2] = rusty ? 15 : 70;
			t[3] = 255;
		}
	}

	out = rm_detail_shapes(name, in, 64, 128, &w, &h);
	T_REQUIRE(out != NULL);
	T_EQ_INT(w, 512);
	T_EQ_INT(h, 1024);

#define S(u, v, k) out[((int)((v) * 8) * 512 + (int)((u) * 8)) * 4 + (k)]
	/* the rivet at 5.5, 26.4 is a round head: up towards its middle from each side, brighter than the plate, a dark ring round it */
	T_CHECK((S(4.5f, 26.4f, 0) > 170) && (S(6.5f, 26.4f, 0) < 86));
	T_CHECK((S(5.5f, 25.4f, 1) > 170) && (S(5.5f, 27.4f, 1) < 86));
	T_CHECK((S(5.5f, 26.4f, 3) > 128) && (S(5.5f, 28.2f, 3) < 110));
	/* the seam at the edge goes down and up again, dark in the middle, with a bright lip */
	T_CHECK((S(63.6f, 64, 0) < 100) && (S(0.4f, 64, 0) > 156));
	T_CHECK((S(0, 64, 3) < 110) && (S(1, 64, 3) > 140));
	/* rust where the colour is, and a step down to it; level between */
	T_CHECK((S(32, 60, 2) == 128) && (S(15, 60, 2) == 0) && (S(5.5f, 26.4f, 2) == 255));
	T_CHECK((mtl_detail_rust(0.5f) == 1.0f) && (mtl_detail_rust(0.0f) == 0.0f) && (mtl_detail_rust(1.0f) == 0.0f));
	T_CHECK((mtl_detail_head(0.5f) == 0.0f) && (mtl_detail_head(1.0f) == 1.0f));
	T_CHECK((S(32, 60, 0) == 128) && (S(15, 60, 0) == 128) && (S(15, 60, 3) == 128));
#undef S

	for (x = 0; x < w * h; x++)
	{
		sum[0] += out[x * 4] - 128;
		sum[1] += out[x * 4 + 1] - 128;
	}

	/* level on the whole: what goes up comes down */
	T_CHECK((labs(sum[0]) < (long)w * h / 50) && (labs(sum[1]) < (long)w * h / 50));
	free(out);
	T_CHECK(rm_detail_shapes(name, in, 0, 128, &w, &h) == NULL);
	T_CHECK(rm_detail_shapes("textures/e1u1/metal1_1.wal", in, 64, 128, &w, &h) == NULL);
}

TEST(rm_detail_light_ratio_is_one_on_a_flat_place_and_held)
{
	int i, j;

	for (i = 1; i <= 1000; i++)
	{
		const float flat = (float)i / 1000.0f;

		T_CHECK(mtl_detail_ratio(flat, flat) == 1.0f);

		for (j = -20; j <= 20; j++)
		{
			const float r = mtl_detail_ratio(flat, (float)j / 20.0f);

			T_CHECK((r >= MTL_DETAIL_RATIO_MIN) && (r <= MTL_DETAIL_RATIO_MAX));
		}
	}

	T_CHECK(mtl_detail_ratio(0.5f, 0.6f) > 1.0f);
	T_CHECK(mtl_detail_ratio(0.5f, 0.4f) < 1.0f);
	T_CHECK(mtl_detail_ratio(0.0f, 0.5f) == 1.0f);
	T_CHECK(mtl_detail_ratio(-0.5f, 0.5f) == 1.0f);
	T_CHECK(mtl_detail_ratio(0.5f, NAN) == 1.0f);
}

TEST(rm_detail_fades_and_keeps_to_its_ranges)
{
	T_CHECK(mtl_detail_fade(0.1f) == 1.0f);
	T_CHECK(mtl_detail_fade(1.0f) == 1.0f);
	T_CHECK((mtl_detail_fade(2.5f) > 0.4f) && (mtl_detail_fade(2.5f) < 0.6f));
	T_CHECK(mtl_detail_fade(4.0f) == 0.0f);
	T_CHECK(mtl_detail_fade(1000.0f) == 0.0f);

	T_CHECK(fabsf(mtl_detail_color(128.0f / 255.0f, 4.0f) - 1.0f) < 1e-6f);
	T_CHECK(mtl_detail_color(0.0f, 4.0f) == 0.0f);
	T_CHECK(fabsf(mtl_detail_shape(128.0f / 255.0f, 1.0f) - 1.0f) < 1e-6f);
	T_CHECK((mtl_detail_shape(0.0f, 0.0f) == 1.0f) && (mtl_detail_shape(1.0f, 9.0f) <= 4.0f + 1e-6f));

	T_CHECK(mtl_detail_slant(0.0f) == 0.0f);
	T_CHECK(mtl_detail_slant(100.0f) == MTL_DETAIL_SLANT);
	T_CHECK(mtl_detail_slant(NAN) == 0.0f);

	T_CHECK(rm_detail_strength(1.5f, 4.0f) == 1.5f);
	T_CHECK(rm_detail_strength(9.0f, 4.0f) == 4.0f);
	T_CHECK(rm_detail_strength(-1.0f, 4.0f) == 0.0f);
	T_CHECK(rm_detail_strength(NAN, 4.0f) == 0.0f);
}

TEST(rm_detail_tilt_and_polish_go_through_eight_bits)
{
	int i, bit;

	for (bit = 0; bit < 2; bit++)
	{
		for (i = -100; i <= 100; i++)
		{
			const float t = (float)i / 100.0f;
			/* what the attachment keeps of it */
			const float a = floorf(mtl_detail_pack(t, bit) * 255.0f + 0.5f) / 255.0f;

			T_CHECK(mtl_detail_packed(a));
			T_CHECK(mtl_detail_bit(a) == bit);
			T_CHECK(fabsf(mtl_detail_unpack(a) - t) <= 0.5f / 62.0f + 1e-5f);
		}

		T_CHECK(fabsf(mtl_detail_unpack(mtl_detail_pack(0.0f, bit))) < 1e-6f);
		T_CHECK(mtl_detail_packed(mtl_detail_pack(50.0f, bit)) && mtl_detail_packed(mtl_detail_pack(-50.0f, bit)));
	}

	T_CHECK(!mtl_detail_packed(0.0f));
	T_CHECK(!mtl_detail_packed(1.0f));
}

TEST(rm_detail_shines_on_metal_and_hardly_on_rust)
{
	int i;

	for (i = 0; i < 100; i++)
	{
		const float c = (float)i / 100.0f;

		/* brightest in the middle, never more than 1, and a polished place has the narrower highlight */
		T_CHECK(mtl_detail_gloss(c, 1.0f) < mtl_detail_gloss(c + 0.01f, 1.0f));
		T_CHECK(mtl_detail_gloss(c, 1.0f) < mtl_detail_gloss(c, 0.0f));
	}

	T_CHECK(fabsf(mtl_detail_gloss(1.0f, 1.0f) - 1.0f) < 1e-4f);
	T_CHECK(mtl_detail_gain(1.0f) > 20.0f * mtl_detail_gain(0.0f));
}
