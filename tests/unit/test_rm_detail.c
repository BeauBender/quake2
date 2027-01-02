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

void rm_entity_matrix(float *out, const float *world, const float *origin, const float *a);   /* rm_pure.c, as header/rmb.h has it */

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

TEST(rm_detail_tells_the_games_picture_from_a_mods)
{
	static unsigned char texels[64 * 128], rgba[64 * 4 * 128 * 4 * 4];
	static unsigned palette[256];
	const char *name = "textures/e1u1/metal2_1.wal";
	int size, more, i, k;

	T_CHECK(rm_detail_listed(name, 10980, 0x4a2408bd8bd51f16ull));
	T_CHECK(!rm_detail_listed(name, 10979, 0x4a2408bd8bd51f16ull));
	T_CHECK(!rm_detail_listed(name, 10980, 0x4a2408bd8bd51f17ull));
	T_CHECK(!rm_detail_listed("textures/e1u1/metal2_2.wal", 10980, 0x4a2408bd8bd51f16ull));

	for (i = 0; i < 256; i++)
	{
		const unsigned char c[4] = { (unsigned char)i, (unsigned char)(i / 2), (unsigned char)(i / 3), 255 };

		memcpy(&palette[i], c, 4);
	}

	for (i = 0; i < 64 * 128; i++)
	{
		texels[i] = (unsigned char)(30 + mtl_detail_hash((unsigned)i) % 100u);
	}

	/* at each size up to four times as many texels, and lighter all over by 0, 4 and 6 */
	for (size = 1; size <= 4; size++)
	{
		const int w = 64 * size, h = 128 * size;

		for (more = 0; more <= 6; more += (more ? 2 : 4))
		{
			for (i = 0; i < w * h; i++)
			{
				for (k = 0; k < 4; k++)
				{
					rgba[i * 4 + k] = (unsigned char)(((const unsigned char *)&palette[texels[i / w / size * 64 + i % w / size]])[k] + ((k < 3) ? more : 0));
				}
			}

			T_EQ_INT(rm_detail_same(name, rgba, w, h, texels, 64 * 128, palette), more < 5);
			T_CHECK(!rm_detail_same(name, rgba, w, h, texels, 64 * 128 - 1, palette));   /* a .wal with a texel too few */
		}
	}

	/* the same colours in other places are another picture, and a smaller one is none of it */
	for (i = 0; i < 64 * 128; i++)
	{
		memcpy(&rgba[i * 4], &palette[texels[64 * 128 - 1 - i]], 4);
	}

	T_CHECK(!rm_detail_same(name, rgba, 64, 128, texels, 64 * 128, palette));
	T_CHECK(!rm_detail_same(name, rgba, 63, 128, texels, 64 * 128, palette));
	T_CHECK(!rm_detail_same(name, rgba, 64, 127, texels, 64 * 128, palette));
	T_CHECK(!rm_detail_same("textures/e1u1/metal2_2.wal", rgba, 64, 128, texels, 64 * 128, palette));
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

TEST(rm_detail_wall_has_its_rust_and_no_rivets_or_seams)
{
	static unsigned char in[64 * 128 * 4];
	rm_detail_wall_t o;
	rm_detail_t d;
	const char *name = "textures/e1u1/metal2_1.wal";
	long sum[2] = { 0, 0 };
	int x, y, k, i;

	memset(&d, 0, sizeof(d));
	rm_detail_plate(name, &d);
	T_CHECK((d.size[0] == 64.0f) && (d.size[1] == 128.0f) && (d.nrivets > 20) && (d.nrivets <= RM_DETAIL_RIVETS));

	/* grey metal with white seams and black rivets, and a square of rust in it */
	for (y = 0; y < 128; y++)
	{
		for (x = 0; x < 64; x++)
		{
			const int rusty = (x >= 24) && (x < 40) && (y >= 60) && (y < 80);
			unsigned char *t = &in[(y * 64 + x) * 4];
			int grey = ((x < 2) || (x > 61) || (y < 2) || (y > 125)) ? 255 : 70;

			for (i = 0; i < d.nrivets; i++)
			{
				if (hypot(x + 0.5 - d.rivets[i][0], y + 0.5 - d.rivets[i][1]) < 1.8)
				{
					grey = 0;
				}
			}

			t[0] = grey;
			t[1] = rusty ? 40 : grey;
			t[2] = rusty ? 15 : grey;
			t[3] = 255;
		}
	}

	T_REQUIRE(rm_detail_wall(name, in, 64, 128, &o));
	T_EQ_INT(o.pw, 128);
	T_EQ_INT(o.ph, 256);
	T_EQ_INT(o.sw, 512);
	T_EQ_INT(o.sh, 1024);

	/* the plain picture is the metal and the rust alone, so any part of it can lie anywhere */
	for (i = 0; i < o.pw * o.ph; i++)
	{
		T_CHECK(abs(o.plain[i * 4] - 70) <= 1);
	}

	for (k = 0; k < 3; k++)
	{
		T_CHECK(fabsf(o.tone[k] - 70.0f / 255.0f) < 0.02f);
	}

	T_CHECK((o.tone[3] > 0.95f) && (o.tone[3] < 1.05f) && (o.tone[5] < 0.35f));

#define S(u, v, k) o.shapes[((int)((v) * 8) * 512 + (int)((u) * 8)) * 4 + (k)]
#define RUST(u, v, share) mtl_detail_rust(MTL_DETAIL_FIELD_BACK(S(u, v, 2) / 255.0f), share, 0.08f)
	/* rust where the colour is, whatever the share of a panel; its border has a slope */
	T_CHECK((RUST(32, 70, 0.0f) == 1.0f) && (RUST(15, 70, 0.0f) == 0.0f));
	T_CHECK(mtl_detail_rust(0.5f, -0.3f, 0.08f) > mtl_detail_rust(0.5f, 0.3f, 0.08f));
	/* where the wall's own picture has its seams and rivets */
	T_CHECK((S(0.2f, 64, 3) == 255) && (S(30, 0.2f, 3) == 255) && (S(5.5f, 26.4f, 3) == 255) && (S(32, 70, 3) == 0));
#undef RUST
#undef S

	for (x = 0; x < o.sw * o.sh; x++)
	{
		sum[0] += o.shapes[x * 4] - 128;
		sum[1] += o.shapes[x * 4 + 1] - 128;
	}

	/* level on the whole: what goes up comes down */
	T_CHECK((labs(sum[0]) < (long)o.sw * o.sh / 20) && (labs(sum[1]) < (long)o.sw * o.sh / 20));
	free(o.plain);
	free(o.shapes);
	T_CHECK(!rm_detail_wall(name, in, 0, 128, &o) && !o.plain && !o.shapes);
	T_CHECK(!rm_detail_wall("textures/e1u1/metal1_1.wal", in, 64, 128, &o) && !o.plain && !o.shapes);
}

TEST(rm_detail_panels_are_each_their_own)
{
	double sum = 0, differ = 0;
	int u, v;

	for (v = -20; v < 20; v++)
	{
		for (u = -20; u < 20; u++)
		{
			const unsigned p = mtl_detail_panel(u, v, 8, 0, 0, 512);
			const float r = mtl_detail_rand(p, 3);

			T_CHECK((r >= 0.0f) && (r <= 1.0f));
			T_CHECK(p == mtl_detail_panel(u, v, 8, 0, 0, 512));
			/* beside, below, on the wall across and on the one behind it */
			T_CHECK((p != mtl_detail_panel(u + 1, v, 8, 0, 0, 512)) && (p != mtl_detail_panel(u, v + 1, 8, 0, 0, 512)));
			T_CHECK((p != mtl_detail_panel(u, v, -8, 0, 0, 512)) && (p != mtl_detail_panel(u, v, 8, 0, 0, 520)));
			sum += r;
			differ += fabs(r - mtl_detail_rand(mtl_detail_panel(u + 1, v, 8, 0, 0, 512), 3));
		}
	}

	/* spread over the range, and no kin to the next: two such numbers are a third apart */
	T_CHECK(fabs(sum / 1600 - 0.5) < 0.04);
	T_CHECK(fabs(differ / 1600 - 1.0 / 3.0) < 0.04);
}

/* the panel as rm_gb_detail_px asks for it: the face's direction f turned by the door's angles, as the vertices hand it on */
static unsigned
t_panel_on(const float *angles, const float *f, float dist)
{
	static const float none[3] = { 0, 0, 0 };
	float id[16], m[16], w[3];
	int i;

	memset(id, 0, sizeof(id));
	id[0] = id[5] = id[10] = id[15] = 1;
	rm_entity_matrix(m, id, none, angles);

	for (i = 0; i < 3; i++)
	{
		w[i] = m[i] * f[0] + m[4 + i] * f[1] + m[8 + i] * f[2];
	}

	return mtl_detail_face(3, 1, mtl_detail_back(m[0], m[1], m[2], w[0], w[1], w[2]),
			mtl_detail_back(m[4], m[5], m[6], w[0], w[1], w[2]), mtl_detail_back(m[8], m[9], m[10], w[0], w[1], w[2]), dist);
}

TEST(rm_detail_a_door_keeps_its_panels_as_it_turns)
{
	static const float faces[][3] = {
		{ 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0.6f, 0.8f, 0 }, { 0.48f, -0.6f, 0.64f },
	};
	static const float turns[] = { 0, 1, 45, 90 };
	static const float none[3] = { 0, 0, 0 };
	int i, axis, t;

	for (i = 0; i < (int)(sizeof(faces) / sizeof(faces[0])); i++)
	{
		const unsigned still = t_panel_on(none, faces[i], 512);

		/* unturned it is the number the approved picture has */
		T_CHECK(still == mtl_detail_panel(3, 1, (int)floorf(faces[i][0] * 8 + 0.5f), (int)floorf(faces[i][1] * 8 + 0.5f),
				(int)floorf(faces[i][2] * 8 + 0.5f), (i < 6) ? 512 : 0));

		for (axis = 0; axis < 3; axis++)
		{
			for (t = 0; t < 4; t++)
			{
				float a[3] = { 0, 0, 0 };

				a[axis] = turns[t];
				T_CHECK(t_panel_on(a, faces[i], 512) == still);
				a[axis] = -turns[t];
				T_CHECK(t_panel_on(a, faces[i], 512) == still);
			}
		}

		/* and it is still told from the one behind it and from its neighbour */
		T_CHECK(t_panel_on(turns + 1, faces[i], 512) != t_panel_on(turns + 1, faces[i ^ 1], 512));
	}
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

	/* and a shine of 0 is still a view whose alphas are codes */
	T_CHECK(mtl_detail_told(0.0f) && mtl_detail_told(4.0f) && !mtl_detail_told(MTL_DETAIL_UNTOLD) && !mtl_detail_told(NAN));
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
	T_CHECK(mtl_detail_gain(1.0f, 1.0f) > 20.0f * mtl_detail_gain(0.0f, 1.0f));
}

/* the raster's sum for a place of polish p at so many detail texels a pixel */
static float
t_shine(float p, float texels)
{
	const float fade = mtl_detail_fade(texels * 0.6f);

	return mtl_detail_gain(p * fade, mtl_detail_dull(fade));
}

/* the same as the trace gets it, over the pixels: the mean gain, and how many of them kept their tilt */
static float
t_traced(float p, float texels, int *tilts)
{
	const float fade = mtl_detail_fade(texels * 0.6f);
	float sum = 0.0f;
	int i;

	*tilts = 0;

	for (i = 0; i < 1000; i++)
	{
		const float scatter = (float)i / 1000.0f;
		const int level = (int)(p * fade * 3.0f + scatter);

		if (!mtl_detail_plain(level, mtl_detail_dull(fade), scatter))
		{
			(*tilts)++;
			sum += mtl_detail_gain((float)level / 3.0f, 1.0f);
		}
	}

	return sum / 1000.0f;
}

TEST(rm_detail_shine_is_gone_far_away)
{
	static const float polish[] = { 0.0f, 0.1f, 0.4f, 1.0f };
	int i, k, tilts;

	for (i = 0; i < 4; i++)
	{
		float last = 100.0f, traced = 100.0f;

		/* close up as it was: 0.15 on rust, and every pixel has its tilt */
		T_CHECK(t_shine(polish[i], 1.0f) == 0.15f + 5.0f * polish[i] * polish[i]);
		T_CHECK(t_traced(polish[i], 1.0f, &tilts) >= 0.15f);
		T_CHECK(tilts == 1000);

		/* less and less of it */
		for (k = 10; k <= 80; k++)
		{
			const float a = t_shine(polish[i], (float)k / 10.0f), b = t_traced(polish[i], (float)k / 10.0f, &tilts);

			T_CHECK((a <= last) && (b <= traced + 1e-5f));
			last = a;
			traced = b;
		}

		/* and nothing at all, whatever the place is, once 6.7 texels share a pixel: 540 units from a wall in a picture 1280 wide */
		for (k = 7; k <= 4096; k *= 2)
		{
			T_CHECK(t_shine(polish[i], (float)k) == 0.0f);
			T_CHECK(t_traced(polish[i], (float)k, &tilts) == 0.0f);
			T_CHECK(tilts == 0);
		}
	}

	/* rust keeps its tilts for as long as the small bumps are there, 4 texels a pixel */
	(void)t_traced(0.0f, 4.0f, &tilts);
	T_CHECK(tilts == 1000);
}
