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
 * TASK429, second part: the walls of the table in rm_detail.c, every row by
 * its index, and the worked shape that most of them have,
 * src/client/refresh/metal/rm_relief.c with common/mtl_relief_math.h, which
 * the shader shares. No picture of the game is read: the walls here are
 * made of one colour or of chance.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/header/rm_detail.h"
#include "../../src/client/refresh/metal/header/rm_relief.h"
#include "../../src/client/refresh/metal/common/mtl_detail_math.h"
#include "../../src/client/refresh/metal/common/mtl_relief_math.h"

#define D ((int)MTL_DETAIL_DENSITY)
#define ROWS 25    /* of the table of rm_detail.c: a new one is counted here */

/* a wall for rm_relief.c alone: of one colour, or with a light disc round each rivet, or light in its left half, or with upright stripes of moss */
enum { T_EVEN, T_DISCS, T_HALF, T_MOSS };

typedef struct
{
	int how, w;
	const float *rivets;
	int nrivets;
} t_wall_t;

static void
t_color(void *arg, float u, float v, float *rgb)
{
	const t_wall_t *t = arg;
	float c = 0.3f;
	int i;

	for (i = 0; (t->how == T_DISCS) && (i < t->nrivets); i++)
	{
		const float x = u - t->rivets[i * 2], y = v - t->rivets[i * 2 + 1];

		if (x * x + y * y < 9.0f)
		{
			c = 0.9f;
		}
	}

	if ((t->how == T_HALF) && (fmodf(u, 16.0f) < 8.0f))
	{
		c = 0.5f;
	}

	rgb[0] = c;
	rgb[1] = 0.8f * c;
	rgb[2] = 0.6f * c;

	if ((t->how == T_MOSS) && (fmodf(u, 4.0f) < 2.0f))
	{
		rgb[1] = 1.1f * c;
		rgb[2] = 0.1f * c;
	}
}

/* the heights and the plain picture of row of rm_relief.c on a wall of w x h; the caller frees them */
static float *
t_heights(int row, int w, int h, int how, unsigned char **plain)
{
	static const float bolts[] = { 10.4f, 43.2f, 118.6f, 76.6f };
	const rm_relief_t *r = rm_relief(row);
	t_wall_t t = { how, w, bolts, (r->collar > 0.0f) ? 2 : 0 };
	const rm_relief_wall_t wall = { w, h, t_color, &t, bolts, t.nrivets, 1.6f * r->rivet };
	float *z = rm_relief_heights(r, &wall);

	T_REQUIRE(z != NULL);

	if (plain)
	{
		*plain = calloc((size_t)(w * 2) * (size_t)(h * 2), 4);
		T_REQUIRE(*plain && rm_relief_plain(r, &wall, z, *plain));
	}

	return z;
}

static float
t_at(const float *z, int w, int h, float u, float v)
{
	const int x = (int)floorf(u * MTL_DETAIL_DENSITY), y = (int)floorf(v * MTL_DETAIL_DENSITY), W = w * D, H = h * D;

	return z[((y % H + H) % H) * W + (x % W + W) % W];
}

/* every row by its index, the last one too */
TEST(rm_relief_every_wall_of_the_table_fits)
{
	rm_detail_row_t row, other;
	int i, k;

	for (i = 0; rm_detail_row(i, &row); i++)
	{
		char name[64];
		rm_detail_t d;

		snprintf(name, sizeof(name), "textures/%s.wal", row.name);

		/* as it is written in the table: what the draw is told is cut, so a rivet too many would only be missing */
		T_CHECK(row.nrivets >= 0);
		T_CHECK(row.nrivets <= RM_DETAIL_RIVETS);

		/* the file of the game: its head, the picture and its three smaller ones */
		T_CHECK((row.w > 0) && (row.h > 0) && !(row.w % 16) && !(row.h % 16));
		T_CHECK(row.size == 100 + row.w * row.h * 85L / 64);
		T_CHECK(rm_detail_material(name) == RM_DETAIL_RUST);
		T_CHECK(rm_detail_listed(name, row.size, row.sum));
		T_CHECK(!rm_detail_listed(name, row.size, row.sum ^ 1));
		T_CHECK(!rm_detail_listed(name, row.size + 1, row.sum));

		memset(&d, 0, sizeof(d));
		d.on = 1;
		rm_detail_plate(name, &d);
		T_CHECK((d.size[0] == (float)row.w) && (d.size[1] == (float)row.h));
		T_CHECK(d.nrivets == row.nrivets);

		for (k = 0; k < d.nrivets; k++)
		{
			T_CHECK((d.rivets[k][0] > 0.0f) && (d.rivets[k][0] < d.size[0]) && (d.rivets[k][1] > 0.0f) && (d.rivets[k][1] < d.size[1]));
		}

		T_CHECK((row.relief == RM_RELIEF_NONE) || (rm_relief(row.relief) != NULL));

		for (k = 0; k < i; k++)
		{
			T_CHECK(rm_detail_row(k, &other) && strcmp(other.name, row.name) && (other.sum != row.sum));
		}
	}

	T_CHECK(i == ROWS);
	T_CHECK(!rm_detail_row(-1, &row));
	T_CHECK(!rm_detail_row(i + 1, &row));
}

/* each wall's pictures are made, from the picture of 1997 and from a copy four times as sharp, and come out alike */
TEST(rm_relief_every_wall_is_made_from_both_pictures)
{
	rm_detail_row_t row;
	int i, x, y;

	for (i = 0; rm_detail_row(i, &row); i++)
	{
		rm_detail_wall_t out[2];
		char name[64];
		double apart = 0.0;
		int size;

		snprintf(name, sizeof(name), "textures/%s", row.name);
		memset(out, 0, sizeof(out));

		for (size = 1; size <= 4; size += 3)
		{
			const int w = row.w * size, h = row.h * size;
			unsigned char *rgba = malloc((size_t)w * (size_t)h * 4);
			rm_detail_wall_t *o = &out[size / 4];

			T_REQUIRE(rgba != NULL);

			for (y = 0; y < h; y++)
			{
				for (x = 0; x < w; x++)
				{
					/* rust and steel by chance, a texel of the game's each */
					const float c = 50.0f + 60.0f * mtl_detail_rand((unsigned)(y / size * row.w + x / size), 1);
					const float rust = (mtl_detail_rand((unsigned)(y / size / 8 * 64 + x / size / 8), 2) < 0.5f) ? 0.4f : 1.0f;

					rgba[(y * w + x) * 4] = (unsigned char)c;
					rgba[(y * w + x) * 4 + 1] = (unsigned char)(c * (0.3f + 0.7f * rust));
					rgba[(y * w + x) * 4 + 2] = (unsigned char)(c * rust);
					rgba[(y * w + x) * 4 + 3] = 255;
				}
			}

			T_CHECK(rm_detail_wall(name, rgba, w, h, o));
			free(rgba);
			T_REQUIRE(o->plain && o->shapes);
			T_CHECK((o->pw == row.w * 2) && (o->ph == row.h * 2) && (o->sw == row.w * D) && (o->sh == row.h * D));
		}

		for (x = 0; x < out[0].pw * out[0].ph * 4; x++)
		{
			apart += abs(out[0].plain[x] - out[1].plain[x]);
		}

		T_CHECK(apart / (double)(out[0].pw * out[0].ph * 4) < 12.0);

		for (size = 0; size < 2; size++)
		{
			free(out[size].plain);
			free(out[size].shapes);
		}
	}
}

/* what the draw is told: nothing where the detail is off, and for the first wall what it was told before there were others */
TEST(rm_relief_a_draw_is_told_its_shape_and_off_stays_off)
{
	rm_detail_row_t row;
	int i, k;

	for (i = 0; rm_detail_row(i, &row); i++)
	{
		const rm_relief_t *r = rm_relief(row.relief);
		char name[64];
		rm_detail_t d;

		snprintf(name, sizeof(name), "textures/%s.wal", row.name);
		memset(&d, 0, sizeof(d));
		rm_detail_plate(name, &d);
		T_CHECK(d.on == 0);

		memset(&d, 0, sizeof(d));
		d.on = 1;
		rm_detail_plate(name, &d);
		T_CHECK(d.on == (r ? MTL_RELIEF_ON : 1));

		if (r)
		{
			T_CHECK((d.worn[0] == r->deep) && (d.worn[1] == r->high) && (d.worn[2] == r->bend));
			T_CHECK((d.worn[3] == r->plate) && (d.worn[4] == (float)r->whole) && (d.worn[5] == r->rivet));
		}
		else
		{
			/* the lower part of metal2_4 is mossy: it stays below */
			T_CHECK(d.worn[0] == (strcmp(row.name, "e1u1/metal2_4") ? 0.0f : 1.0f));
			T_CHECK(d.worn[1] == (i ? 1.0f : 0.0f));

			for (k = 2; k < 6; k++)
			{
				T_CHECK(d.worn[k] == 0.0f);
			}
		}
	}

	T_REQUIRE(rm_detail_row(0, &row));
	T_CHECK(!strcmp(row.name, "e1u1/metal2_1"));
}

/* every shape of every row: inside its own two heights, which the shader makes the height of a byte from, and over the picture's edge without a step */
TEST(rm_relief_heights_are_in_range_and_repeat_without_a_seam)
{
	rm_detail_row_t row;
	int i, k, x, y;

	T_CHECK(rm_relief(RM_RELIEF_NONE) == NULL);
	T_CHECK(rm_relief(-1) == NULL);
	T_CHECK(rm_relief(RM_RELIEF_COUNT) == NULL);

	for (i = 1; i < RM_RELIEF_COUNT; i++)
	{
		const rm_relief_t *r = rm_relief(i);
		float over = 0.0f, in = 0.0f, *z;
		int w = 0, h = 0, W, H;

		T_REQUIRE(r != NULL);
		T_CHECK((r->deep > 0.0f) && (r->high > 0.0f) && (r->rivet > 0.0f) && (r->nshapes || (r->painted > 0.0f)));

		for (k = 0; k < r->nshapes; k++)
		{
			T_CHECK((r->shapes[k].h >= -r->deep) && (r->shapes[k].h <= r->high) && (r->shapes[k].nx > 0) && (r->shapes[k].ny > 0));
		}

		/* a wall has it */
		for (k = 0; rm_detail_row(k, &row); k++)
		{
			if (row.relief == i)
			{
				w = row.w;
				h = row.h;
			}
		}

		T_REQUIRE(w && h);
		z = t_heights(i, w, h, T_HALF, NULL);
		W = w * D;
		H = h * D;

		for (y = 0; y < H; y++)
		{
			for (x = 0; x < W; x++)
			{
				const float a = z[y * W + x], right = fabsf(z[y * W + (x + 1) % W] - a), down = fabsf(z[((y + 1) % H) * W + x] - a);
				float *most = ((x == W - 1) || (y == H - 1)) ? &over : &in;

				T_REQUIRE((a >= -r->deep) && (a <= r->high));
				*most = (right > *most) ? right : *most;
				*most = (down > *most) ? down : *most;
			}
		}

		T_CHECK(over <= in * 1.05f + 0.001f);
		free(z);
	}
}

/* what the game has painted dark stays a hole, through and through, and nothing in one is lit */
TEST(rm_relief_holes_are_holes)
{
	float *z = t_heights(RM_RELIEF_GGRAT4_1, 128, 128, T_EVEN, NULL);
	int i, k;

	for (i = 0; i < 20; i++)
	{
		T_CHECK(t_at(z, 128, 128, 3.0f + 6.4f * (float)i, 0.5f) < -3.6f);
		T_CHECK(t_at(z, 128, 128, 6.2f + 6.4f * (float)i, 0.5f) > -1.2f);
	}

	/* between two bars of the grate, and on one */
	for (i = 0; i < 12; i++)
	{
		T_CHECK(t_at(z, 128, 128, 64.0f, 36.5f + 6.0f * (float)i) < -2.3f);
		T_CHECK(t_at(z, 128, 128, 64.0f, 33.5f + 6.0f * (float)i) > 0.0f);
	}

	free(z);
	z = t_heights(RM_RELIEF_GRATE2_5, 64, 64, T_EVEN, NULL);

	for (i = 0; i < 10; i++)
	{
		for (k = 0; k < 2; k++)
		{
			T_CHECK(t_at(z, 64, 64, k ? 57.5f : 7.0f, 3.0f + 6.45f * (float)i) < -3.6f);
			T_CHECK(t_at(z, 64, 64, k ? 57.5f : 7.0f, 6.2f + 6.45f * (float)i) > -1.0f);
		}
	}

	free(z);

	T_CHECK(mtl_relief_shade(4.0f, 0.0f, 0.0f, 0.0f).light == 0.0f);
	T_CHECK(mtl_relief_shade(3.5f, 1.0f, 1.0f, 1.0f).light == 0.0f);
}

/* a slot that is half on a grate and half on the plate under or over it is one slot: as deep on both sides of the seam, and the metal between two as high */
TEST(rm_relief_slots_go_on_in_the_next_texture)
{
	float *plate = t_heights(RM_RELIEF_GRATE2_2, 64, 64, T_EVEN, NULL);
	int i, k;

	for (k = 0; k < 2; k++)
	{
		float *grate = t_heights(k ? RM_RELIEF_GGRAT4_1 : RM_RELIEF_GGRAT4_2, 128, 128, T_EVEN, NULL);

		for (i = 0; i < 20; i++)
		{
			const float slot = 3.0f + 6.4f * (float)i, own = fmodf(slot, 64.0f), bar = fmodf(slot + 3.2f, 64.0f);

			/* under the grate, and over it */
			T_CHECK(fabsf(t_at(grate, 128, 128, slot, 127.5f) - t_at(plate, 64, 64, own, 0.5f)) < 0.3f);
			T_CHECK(fabsf(t_at(grate, 128, 128, slot, 0.5f) - t_at(plate, 64, 64, own, 63.5f)) < 0.3f);
			T_CHECK(t_at(plate, 64, 64, own, 0.5f) < -3.6f);
			T_CHECK(fabsf(t_at(grate, 128, 128, fmodf(slot + 3.2f, 128.0f), 127.5f) - t_at(plate, 64, 64, bar, 0.5f)) < 0.3f);
		}

		free(grate);
	}

	free(plate);
}

/* half a slot at a wall's left edge and half at its right one are one slot, and the two are the same in each of the textures that stand beside each other */
TEST(rm_relief_half_slots_meet_over_the_edge)
{
	static const int rows[] = { RM_RELIEF_GRATE2_7, RM_RELIEF_GRATE1_2, RM_RELIEF_BLUM12_1 };
	int i, k;

	for (k = 0; k < 3; k++)
	{
		const int w = (k == 2) ? 128 : 64;
		float *z = t_heights(rows[k], w, w, T_EVEN, NULL);

		for (i = 0; i < w / 64 * 10; i++)
		{
			const float slot = 2.8f + ((k == 2) ? 6.4f : 6.45f) * (float)i;

			T_CHECK((t_at(z, w, w, 0.5f, slot) < -3.6f) && (t_at(z, w, w, (float)w - 0.5f, slot) < -3.6f));
			T_CHECK((t_at(z, w, w, 0.5f, slot + 3.2f) > -0.4f) && (t_at(z, w, w, (float)w - 0.5f, slot + 3.2f) > -0.4f));
		}

		free(z);
	}
}

/* between the bars of a grate there is nothing, and the last bar is there as the first is: grate1_4, and the floor whose bars lie close */
TEST(rm_relief_grates_are_open_between_their_bars)
{
	float *z = t_heights(RM_RELIEF_GRATE1_4, 64, 64, T_EVEN, NULL);
	int i, k;

	for (i = 0; i < 10; i++)
	{
		T_CHECK(t_at(z, 64, 64, 32.0f, 2.8f + 6.45f * (float)i) < -3.6f);
		T_CHECK(t_at(z, 64, 64, 32.0f, 5.9f + 6.45f * (float)i) > 0.0f);
	}

	free(z);
	z = t_heights(RM_RELIEF_GRNX2_7, 64, 64, T_EVEN, NULL);

	for (k = 0; k < 4; k++)
	{
		const float u = 32.0f * (float)(k & 1), v = 32.0f * (float)(k >> 1);

		for (i = 0; i < 7; i++)
		{
			T_CHECK(t_at(z, 64, 64, u + 7.0f, v + 3.9f + 4.0f * (float)i) < -3.0f);
			T_CHECK((i > 5) || (t_at(z, 64, 64, u + 7.0f, v + 5.95f + 4.0f * (float)i) > 0.0f));
			T_CHECK(t_at(z, 64, 64, u + 12.0f, v + 3.9f + 4.0f * (float)i) > -0.8f);
		}
	}

	free(z);
}

/* a wall of stone, of a picture that says nothing of it: flat faces that lean, and between them edges that break off. Hardly any of it stands out from the wall: the eye's line goes in, never out */
TEST(rm_relief_stone_is_broken_into_faces)
{
	const int W = 256 * D, H = 128 * D;
	float *z = t_heights(RM_RELIEF_ROCKS19_1, 256, 128, T_EVEN, NULL);
	int edges = 0, flat = 0, lean = 0, out = 0, n = 0, x, y;

	for (y = 2; y < H - 2; y += 2)
	{
		for (x = 2; x < W - 2; x += 2)
		{
			const float a = z[y * W + x], right = z[y * W + x + 2] - a, left = a - z[y * W + x - 2], step = fabsf(z[y * W + x + 1] - a);

			n++;
			edges += step > 0.15f;
			flat += fabsf(right - left) < 0.02f;
			lean += fabsf(right) > 0.02f;
			out += a >= 0.0f;
		}
	}

	T_CHECK(edges > n / 100);
	T_CHECK(edges < n / 8);
	T_CHECK(flat > n / 2);
	T_CHECK(lean > n / 4);
	T_CHECK(out < n / 50);
	T_CHECK(rm_relief(RM_RELIEF_ROCKS19_1)->whole == MTL_RELIEF_STONE);
	free(z);
}

/* the mean red of a plain picture of w units across, from u0 to u1 and two rows at v */
static float
t_red(const unsigned char *plain, int w, int u0, int u1, float v)
{
	float sum = 0.0f;
	int x, y;

	for (y = 0; y < 2; y++)
	{
		for (x = u0 * 2; x < u1 * 2; x++)
		{
			sum += plain[(((int)(v * 2.0f) + y) * w * 2 + x) * 4];
		}
	}

	return sum / (float)((u1 - u0) * 4);
}

/* what stands out takes light from what is beside it, and more of it from what is under it: the sheet under the beam of blume6_2, and the plates round the one of blum12_1 */
TEST(rm_relief_shapes_shade_what_is_beside_them)
{
	unsigned char *plain;
	float *z = t_heights(RM_RELIEF_BLUM12_1, 128, 128, T_EVEN, &plain);
	const float under = t_red(plain, 128, 30, 100, 38.3f), over = t_red(plain, 128, 30, 100, 30.3f), open = t_red(plain, 128, 30, 100, 52.0f);

	T_CHECK(under < open * 0.9f);
	T_CHECK(over < open * 0.99f);
	T_CHECK(under < over);
	free(plain);
	free(z);
}

/* the moss of the mossy grate is on the lower half of its bars, and hardly any on the upper one; another wall keeps what it has */
TEST(rm_relief_moss_is_where_the_wet_stays)
{
	int k, i, x;

	for (k = 0; k < 2; k++)
	{
		unsigned char *plain;
		float *z = t_heights(k ? RM_RELIEF_GGRAT4_2 : RM_RELIEF_GGRAT4_1, 128, 128, T_MOSS, &plain);
		int upper = 0, lower = 0;

		for (i = 0; i < 13; i++)
		{
			for (x = 40; x < 216; x++)
			{
				const unsigned char *a = &plain[((64 + i * 12) * 256 + x) * 4], *b = &plain[((69 + i * 12) * 256 + x) * 4];

				upper += mtl_relief_moss(a[0] / 255.0f, a[1] / 255.0f, a[2] / 255.0f) > 0.5f;
				lower += mtl_relief_moss(b[0] / 255.0f, b[1] / 255.0f, b[2] / 255.0f) > 0.5f;
			}
		}

		if (!k)
		{
			T_CHECK(lower > 200);
			T_CHECK(upper * 4 < lower);
		}
		else
		{
			T_CHECK(upper > 200);
		}

		free(plain);
		free(z);
	}
}

/* the slats of a grate do not all stand out as far: the mean height of each, over most of its length */
TEST(rm_relief_slats_stand_out_more_and_less)
{
	float *z = t_heights(RM_RELIEF_GGRAT4_2, 128, 128, T_EVEN, NULL), least = 9.0f, most = -9.0f;
	int i, x, y;

	for (i = 0; i < 15; i++)
	{
		float sum = 0.0f;
		int n = 0;

		for (y = (31 + 5 * i) * D; y < (36 + 5 * i) * D; y++)
		{
			for (x = 20 * D; x < 108 * D; x += 3)
			{
				sum += z[y * 128 * D + x];
				n++;
			}
		}

		sum /= (float)n;
		least = (sum < least) ? sum : least;
		most = (sum > most) ? sum : most;
	}

	T_CHECK(most - least > 0.1f);
	free(z);
}

/* the plates of the floor lie on a point, with a groove round each, where the game has painted it: at x + y and at x - y */
TEST(rm_relief_floor_plates_have_their_grooves)
{
	float *z = t_heights(RM_RELIEF_DIAMONDS, 64, 64, T_EVEN, NULL), groove = 0.0f, plate = 0.0f;
	int i, n = 0;

	for (i = 0; i < 64; i++)
	{
		/* along a groove, but for where it crosses one of the other way, and along the middle between two */
		const float u = 0.5f + (float)i, v = 8.4f - u, across = (u - v - 0.4f) / 16.0f, off = fabsf(across - floorf(across + 0.5f));

		if ((off > 0.2f) && (off < 0.48f))
		{
			groove += t_at(z, 64, 64, u, v);
			plate += t_at(z, 64, 64, u, v + 8.0f);
			n++;
		}
	}

	T_REQUIRE(n > 8);
	T_CHECK(plate / (float)n - groove / (float)n > 0.25f);
	T_CHECK(rm_relief(RM_RELIEF_DIAMONDS)->whole);
	free(z);
}

/* a bolt of metal2_2 is drawn: its painted one goes from the picture, and a ring stands out under it */
TEST(rm_relief_painted_bolts_go_and_leave_their_ring)
{
	unsigned char *plain;
	float *z = t_heights(RM_RELIEF_METAL2_2, 128, 128, T_DISCS, &plain);
	const unsigned char *bolt = &plain[((int)(43.2f * 2.0f) * 256 + (int)(10.4f * 2.0f)) * 4], *far = &plain[(100 * 2 * 256 + 60 * 2) * 4];

	T_CHECK(abs(bolt[0] - far[0]) < 25);
	T_CHECK(t_at(z, 128, 128, 10.4f + 3.2f, 43.2f) - t_at(z, 128, 128, 10.4f + 7.0f, 43.2f) > 0.2f);
	T_CHECK(t_at(z, 128, 128, 118.6f, 76.6f - 3.2f) - t_at(z, 128, 128, 118.6f, 76.6f - 7.0f) > 0.2f);
	free(plain);
	free(z);
}

/* the folds of the rust sheet: where light and dark meet in the picture, the light side stands over the dark one */
TEST(rm_relief_light_places_stand_out)
{
	float *z = t_heights(RM_RELIEF_LEAD1_2, 64, 128, T_HALF, NULL);
	int i;

	for (i = 0; i < 8; i++)
	{
		T_CHECK(t_at(z, 64, 128, 6.8f, 8.0f + 16.0f * (float)i) - t_at(z, 64, 128, 9.2f, 8.0f + 16.0f * (float)i) > 0.15f);
	}

	free(z);
}

/* what a place of a wall has of the height round it, over reach texels of the shapes each way; the shader reads a smaller mip for it */
static float
t_round(const rm_detail_wall_t *o, int x, int y, int reach)
{
	float sum = 0.0f;
	int a, b;

	for (b = -2; b <= 2; b++)
	{
		for (a = -2; a <= 2; a++)
		{
			sum += o->shapes[(((y + b * reach / 2 + o->sh) % o->sh) * o->sw + (x + a * reach / 2 + o->sw) % o->sw) * 4 + 3];
		}
	}

	return sum / (25.0f * 255.0f);
}

/* the mean colour of a panel of a wall close up, in levels, as rm_gb_detail_px colours it, without its scratches, its seam and its rivets */
static void
t_panel(const rm_detail_wall_t *o, const rm_detail_t *d, unsigned panel, float *rgb)
{
	const int relief = d->on == MTL_RELIEF_ON, later = relief || (d->worn[1] > 0.0f), stone = relief && (d->worn[4] == (float)MTL_RELIEF_STONE);
	const float all = d->worn[0] + d->worn[1], wide = (relief && (d->worn[2] > 0.0f)) ? 0.2f : 0.08f;
	const mtl_relief_own_t own = mtl_relief_own(panel, later);
	int i, k, n = 0;

	rgb[0] = rgb[1] = rgb[2] = 0.0f;

	for (i = 0; i < o->pw * o->ph; i += 3)
	{
		const int x = (i % o->pw) * (D / 2) + D / 4, y = (i / o->pw) * (D / 2) + D / 4;
		const unsigned char *s = &o->shapes[(y * o->sw + x) * 4], *t = &o->plain[i * 4];
		const float field = MTL_DETAIL_FIELD_BACK(s[2] / 255.0f), level = mtl_detail_rust(field, 0.0f, wide);
		const float moss = later ? mtl_relief_moss(t[0] / 255.0f, t[1] / 255.0f, t[2] / 255.0f) : 0.0f;
		const float stain = mtl_detail_rust(field, own.share, wide), rust = stain + moss * (1.0f - stain);
		const float warm[3] = { 1.0f + own.warm, 1.0f, 1.0f - own.warm };
		mtl_relief_shade_t shade = { 1.0f, 0.0f, 0.0f };

		if (relief)
		{
			const float high = s[3] / 255.0f;

			shade = mtl_relief_shade((d->worn[0] - high * all) * (stone ? MTL_RELIEF_OPEN : 1.0f), (high - t_round(o, x, y, 8)) * all,
					(high - t_round(o, x, y, 3)) * all, mtl_detail_signed(s[1] / 255.0f) * MTL_RELIEF_STEEP);
		}

		for (k = 0; k < 3; k++)
		{
			const float ratio = o->tone[3 + k];
			float c = t[k];

			if (!stone)
			{
				c *= powf(ratio, 1.8f * (stain - level)) * (1.0f - 0.28f * stain * (1.0f - stain));
				c += moss * (0.8f * t[k] - c);
				c *= powf(0.85f * ratio, 0.5f * shade.pit * (1.0f - rust)) * own.tone * warm[k];
			}

			rgb[k] += c * shade.light;
		}

		n++;
	}

	for (k = 0; k < 3; k++)
	{
		rgb[k] /= (float)n;
	}
}

/*
 * Every wall and floor of the table is as light as the game's picture of it,
 * and of its colour: the mean of each, within four levels. So is every single
 * panel, but those of the first row: that wall's plates differ on purpose.
 */
TEST(rm_relief_every_wall_has_the_mean_of_its_picture)
{
	rm_detail_row_t row;
	int i, k, q;

	for (i = 0; rm_detail_row(i, &row); i++)
	{
		unsigned char *rgba = malloc((size_t)row.w * (size_t)row.h * 4);
		float game[3] = { 0.0f, 0.0f, 0.0f }, mean[3] = { 0.0f, 0.0f, 0.0f };
		rm_detail_wall_t out;
		rm_detail_t d;
		char name[64];

		T_REQUIRE(rgba != NULL);
		snprintf(name, sizeof(name), "textures/%s", row.name);

		for (k = 0; k < row.w * row.h; k++)
		{
			/* as dark as the game's walls: steel, and rust in patches */
			const float c = 30.0f + 30.0f * mtl_detail_rand((unsigned)k, 1);
			const float rust = (mtl_detail_rand((unsigned)(k / row.w / 8 * 64 + k % row.w / 8), 2) < 0.5f) ? 0.45f : 0.95f;

			rgba[k * 4] = (unsigned char)c;
			rgba[k * 4 + 1] = (unsigned char)(c * (0.35f + 0.6f * rust));
			rgba[k * 4 + 2] = (unsigned char)(c * rust);
			rgba[k * 4 + 3] = 255;

			for (q = 0; q < 3; q++)
			{
				game[q] += (float)rgba[k * 4 + q] / (float)(row.w * row.h);
			}
		}

		T_REQUIRE(rm_detail_wall(name, rgba, row.w, row.h, &out));
		memset(&d, 0, sizeof(d));
		d.on = 1;
		rm_detail_plate(name, &d);

		for (q = 0; q < 16; q++)
		{
			float panel[3];

			t_panel(&out, &d, mtl_detail_hash((unsigned)q + 77u), panel);

			for (k = 0; k < 3; k++)
			{
				mean[k] += panel[k] / 16.0f;
				T_CHECK((i == 0) || (fabsf(panel[k] - game[k]) < 4.0f));
			}
		}

		for (k = 0; k < 3; k++)
		{
			T_CHECK(fabsf(mean[k] - game[k]) < 4.0f);
		}

		free(out.plain);
		free(out.shapes);
		free(rgba);
	}
}

/* what a panel has of its own: the first wall's as they always were, and for a later one so little that two beside each other are one floor */
TEST(rm_relief_panels_of_a_floor_are_alike)
{
	float least = 9.0f, most = 0.0f;
	unsigned i;

	for (i = 0; i < 4096; i++)
	{
		const unsigned panel = mtl_detail_hash(i);
		const mtl_relief_own_t first = mtl_relief_own(panel, 0), o = mtl_relief_own(panel, 1);

		T_REQUIRE((fabsf(o.share) <= 0.0401f) && (fabsf(o.tone - 1.0f) <= 0.0251f) && (fabsf(o.warm) <= 0.0101f) && (o.slow <= 0.2f));
		T_REQUIRE((first.share == 0.3f - 0.55f * mtl_detail_rand(panel, 3)) && (first.slow == 1.0f));
		T_REQUIRE((first.tone == 0.81f + 0.38f * mtl_detail_rand(panel, 4)) && (first.warm == 0.16f * mtl_detail_rand(panel, 5) - 0.08f));
		least = (o.tone < least) ? o.tone : least;
		most = (o.tone > most) ? o.tone : most;
	}

	/* and yet not one as the next */
	T_CHECK(most - least > 0.04f);
}

/* a wall is as light as its picture, so its bars are lighter as its gaps are darker, but never by more than eight tenths */
TEST(rm_relief_makes_no_place_glare)
{
	rm_detail_row_t row;
	int i, x;

	for (i = 0; rm_detail_row(i, &row); i++)
	{
		unsigned char *plain;
		float *z;
		int most = 0;

		if (row.relief == RM_RELIEF_NONE)
		{
			continue;
		}

		z = t_heights(row.relief, row.w, row.h, T_EVEN, &plain);

		for (x = 0; x < row.w * row.h * 4; x++)
		{
			most = (plain[x * 4] > most) ? plain[x * 4] : most;
		}

		T_CHECK((most <= 138) && (most >= 50));   /* 0.3 is 77 */
		free(plain);
		free(z);
	}
}

/* a level place has the light it had; higher and lower ones more and less, and never less than none */
TEST(rm_relief_shade_is_one_on_the_face)
{
	const mtl_relief_shade_t level = mtl_relief_shade(0.0f, 0.0f, 0.0f, 0.0f);
	float last = 2.0f, d;

	T_CHECK((level.light == 1.0f) && (level.edge == 0.0f) && (level.pit == 0.0f));

	for (d = -1.0f; d < 5.0f; d += 0.1f)
	{
		const mtl_relief_shade_t s = mtl_relief_shade(d, 0.0f, 0.0f, 0.0f);

		T_CHECK((s.light <= last) && (s.light >= 0.0f));
		last = s.light;
	}

	T_CHECK(mtl_relief_shade(0.0f, 0.5f, 0.5f, 0.0f).edge == 1.0f);
	T_CHECK(mtl_relief_shade(0.0f, -0.5f, -0.5f, 0.0f).pit > 0.5f);
	T_CHECK(mtl_relief_shade(0.0f, 0.0f, 0.0f, 1.0f).light > mtl_relief_shade(0.0f, 0.0f, 0.0f, -1.0f).light);

	/* the eye's line goes no further along the wall than four times its way into it, at no angle and behind the face too */
	T_CHECK(mtl_relief_slant(1.0f) == 1.0f);
	T_CHECK(mtl_relief_slant(0.01f) == 4.0f);
	T_CHECK(mtl_relief_slant(0.0f) == 4.0f);
	T_CHECK(mtl_relief_slant(-1.0f) == 4.0f);
}

/* moss is green; rust and grey steel are not, nor is black */
TEST(rm_relief_moss_is_no_rust)
{
	T_CHECK(mtl_relief_moss(0.25f, 0.30f, 0.08f) == 1.0f);
	T_CHECK(mtl_relief_moss(0.35f, 0.18f, 0.07f) == 0.0f);
	T_CHECK(mtl_relief_moss(0.30f, 0.30f, 0.29f) == 0.0f);
	T_CHECK(mtl_relief_moss(0.0f, 0.0f, 0.0f) == 0.0f);
}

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

	T_EQ_INT(i, ROWS);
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
