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

TEST(rm_detail_picture_is_level_on_the_whole)
{
	long sum[3] = { 0, 0, 0 }, var[3] = { 0, 0, 0 };
	double factor = 0;
	int i, k;

	T_REQUIRE(rm_detail_picture(pic));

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

		T_CHECK((dev > 12.0) && (dev < 64.0));
	}

	/* the same picture each time */
	T_REQUIRE(rm_detail_picture(again));
	T_CHECK(!memcmp(pic, again, sizeof(pic)));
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

TEST(rm_detail_picture_tiles_without_a_seam)
{
	int rows, k, i;

	T_REQUIRE(rm_detail_picture(pic));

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
			/* a seam would show: columns that are no neighbours differ by more than that */
			T_CHECK(t_step(N - 1, N / 2, k, rows) > t_step(N - 1, 0, k, rows));
		}
	}
}

TEST(rm_detail_shapes_follow_the_light_and_dark)
{
	unsigned char in[16 * 8 * 4], out[16 * 8 * 4];
	long sum[2] = { 0, 0 };
	int x, y;

	/* a wall of one colour is flat */
	memset(in, 90, sizeof(in));
	T_REQUIRE(rm_detail_shapes(in, 16, 8, out));

	for (x = 0; x < 16 * 8; x++)
	{
		T_CHECK((out[x * 4] == 128) && (out[x * 4 + 1] == 128));
	}

	/* a bright upright bar stands out: up on its left side, down on its right, level up and down */
	for (y = 0; y < 8; y++)
	{
		for (x = 0; x < 16; x++)
		{
			memset(&in[(y * 16 + x) * 4], (x >= 6 && x < 10) ? 200 : 60, 4);
		}
	}

	T_REQUIRE(rm_detail_shapes(in, 16, 8, out));
	T_CHECK(out[(3 * 16 + 5) * 4] > 140);
	T_CHECK(out[(3 * 16 + 10) * 4] < 116);

	for (x = 0; x < 16 * 8; x++)
	{
		sum[0] += out[x * 4] - 128;
		sum[1] += abs(out[x * 4 + 1] - 128);
	}

	T_EQ_INT(sum[0], 0);
	T_EQ_INT(sum[1], 0);
	T_CHECK(!rm_detail_shapes(in, 0, 8, out));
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

	T_CHECK(mtl_detail_slant(0.0f) == 0.0f);
	T_CHECK(mtl_detail_slant(100.0f) == MTL_DETAIL_SLANT);
	T_CHECK(mtl_detail_slant(NAN) == 0.0f);

	T_CHECK(rm_detail_strength(1.5f, 4.0f) == 1.5f);
	T_CHECK(rm_detail_strength(9.0f, 4.0f) == 4.0f);
	T_CHECK(rm_detail_strength(-1.0f, 4.0f) == 0.0f);
	T_CHECK(rm_detail_strength(NAN, 4.0f) == 0.0f);
}

TEST(rm_detail_tilt_goes_through_eight_bits)
{
	int i;

	for (i = -100; i <= 100; i++)
	{
		const float t = (float)i / 100.0f;
		/* what the attachment keeps of it */
		const float a = floorf(mtl_detail_pack(t) * 255.0f + 0.5f) / 255.0f;

		T_CHECK(mtl_detail_packed(a));
		T_CHECK(fabsf(mtl_detail_unpack(a) - t) <= 0.5f / 126.0f + 1e-5f);
	}

	T_CHECK(mtl_detail_unpack(mtl_detail_pack(0.0f)) == 0.0f);
	T_CHECK(mtl_detail_packed(mtl_detail_pack(50.0f)) && mtl_detail_packed(mtl_detail_pack(-50.0f)));
	T_CHECK(!mtl_detail_packed(0.0f));
	T_CHECK(!mtl_detail_packed(1.0f));
}
