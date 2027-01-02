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
 * TASK429, the baking of the walls (I1 of its last review): what
 * rm_detail_wall makes for every row of the table is pinned by its bytes
 * (tests/pins/unit/rm-relief-baked.pin), and is the same whatever the
 * number of cores that share its rows (rm_relief_rows). No picture of
 * the game is read.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/header/rm_detail.h"
#include "../../src/client/refresh/metal/header/rm_relief.h"
#include "../../src/client/refresh/metal/common/mtl_detail_math.h"

/* a sum of bytes that a change of one of them changes (FNV-1a) */
static unsigned long long
t_sum(const void *data, size_t n, unsigned long long h)
{
	const unsigned char *p = data;

	while (n--)
	{
		h = (h ^ *p++) * 0x100000001b3ull;
	}

	return h;
}

/* the two pictures and the tone that are baked for row i of the table, from a picture of steel, rust in patches and moss in stripes, made by whole numbers alone */
static void
t_baked(int i, const rm_detail_row_t *row, unsigned long long *sums)
{
	unsigned char *rgba = malloc((size_t)row->w * (size_t)row->h * 4);
	rm_detail_wall_t out;
	char name[64];
	int k;

	T_REQUIRE(rgba != NULL);
	snprintf(name, sizeof(name), "textures/%s.wal", row->name);

	for (k = 0; k < row->w * row->h; k++)
	{
		const int x = k % row->w, y = k / row->w;
		const unsigned own = mtl_detail_hash((unsigned)(k * 31 + i));
		const int moss = ((x / 8 + y / 16) % 5) == 0;

		rgba[k * 4] = (unsigned char)(moss ? 70 : 60 + (x * 5 + y * 3 + i * 17) % 120 + (int)(own & 31u));
		rgba[k * 4 + 1] = (unsigned char)(moss ? 150 : 50 + (x * 2 + y * 7) % 100 + (int)((own >> 5) & 31u));
		rgba[k * 4 + 2] = (unsigned char)(moss ? 20 : 30 + (x + y) % 60 + (int)((own >> 10) & 15u));
		rgba[k * 4 + 3] = 255;
	}

	T_REQUIRE(rm_detail_wall(name, rgba, row->w, row->h, &out));
	sums[0] = t_sum(out.shapes, (size_t)out.sw * (size_t)out.sh * 4, 0xcbf29ce484222325ull);
	sums[1] = t_sum(out.plain, (size_t)out.pw * (size_t)out.ph * 4, 0xcbf29ce484222325ull);
	sums[2] = t_sum(out.tone, sizeof(out.tone), 0xcbf29ce484222325ull);
	free(out.plain);
	free(out.shapes);
	free(rgba);
}

/*
 * What is baked for every row of the table, by the sum of each picture's
 * bytes: the baking was made cheaper and shared over the cores (I1 of the
 * last review of TASK429), and no byte of any wall changed by it. A row
 * whose look is changed on purpose has a new line here (UPDATE_PINS=1).
 * And the bytes are the same whatever the number of cores: with all rows
 * on one thread, with one row of texels at a time for whatever core is
 * free, with 37 at a time, and as the renderer shares them.
 */
TEST(rm_relief_every_wall_is_baked_to_the_same_bytes)
{
	static const int runs[] = { -1, 1, 37 };
	t_text_t pin = { NULL, 0, 0 };
	rm_detail_row_t row;
	size_t k;
	int i;

	for (i = 0; rm_detail_row(i, &row); i++)
	{
		unsigned long long sums[3], other[3];

		t_baked(i, &row, sums);

		for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++)
		{
			rm_relief_run = runs[k];
			t_baked(i, &row, other);
			rm_relief_run = 0;
			T_EQ_MEM(other, sums, sizeof(sums));
		}

		t_text_printf(&pin, "%s %dx%d shapes %016llx plain %016llx tone %016llx\n", row.name, row.w, row.h, sums[0], sums[1], sums[2]);
	}

	T_EQ_INT(i, RM_DETAIL_WALLS);
#if defined(__aarch64__) || defined(__arm64__)
	/* the sums of a build for Apple's own processors, where the compiler makes one operation of a product and a sum; an Intel Mac's differ in last bits */
	t_pin("rm-relief-baked", pin.data);
#endif
	t_text_free(&pin);
}

/* rm_relief_rows hands out every row once, whatever the run, and nothing for no rows */
static void
t_rows(void *arg, int from, int to)
{
	unsigned char *seen = arg;
	int i;

	for (i = from; i < to; i++)
	{
		seen[i]++;
	}
}

TEST(rm_relief_rows_are_each_taken_once)
{
	static const int runs[] = { 1, 16, 37, 1000, 0, -3 };
	unsigned char seen[301];
	size_t k;
	int i, n;

	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++)
	{
		for (n = 0; n <= 300; n += 75)
		{
			memset(seen, 0, sizeof(seen));
			rm_relief_rows(n, runs[k], seen, t_rows);

			for (i = 0; i <= 300; i++)
			{
				T_EQ_INT(seen[i], i < n);
			}
		}
	}
}
