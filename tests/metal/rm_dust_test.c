/*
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 *
 * =======================================================================
 *
 * The host test of the dust in the air (r_rt_dust, TASK443), over
 * common/mtl_dust_math.h alone: where the specks of a view are (the same
 * for the same place and time, slow and without jumps, none in a wall's
 * solid, none nearer than the stated distance, never more than the
 * limit), how wide one is drawn, and how uneven the haze is. It is built
 * and run by tests/check-ref-metal.sh, which also checks that it fails
 * the mutants of the header listed there.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mtl_dust_math.h"

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_dust_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

/* four times the limit, so that a list that passes it is seen and harms nothing */
static mtl_dust_mote_t la[4u * MTL_DUST_MAX], lb[4u * MTL_DUST_MAX];
static const float ahead[3] = { 1.0f, 0.0f, 0.0f };

static float
gap(const mtl_dust_mote_t *a, const mtl_dust_mote_t *b)
{
	return sqrtf((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) + (a->z - b->z) * (a->z - b->z));
}

static float
from(const mtl_dust_mote_t *m, const float *eye)
{
	return sqrtf((m->x - eye[0]) * (m->x - eye[0]) + (m->y - eye[1]) * (m->y - eye[1]) + (m->z - eye[2]) * (m->z - eye[2]));
}

/* the same place and time give the same specks, and a step of the eye moves none of them */
static void
same_place_and_time_same_specks(void)
{
	static const float eye[3] = { 131.0f, -977.5f, 64.25f }, step[3] = { 128.0f, -980.0f, 65.5f };
	const unsigned na = mtl_dust_list(eye, ahead, 0.6f, 2012.5f, NULL, NULL, la, MTL_DUST_MAX);
	const unsigned nb = mtl_dust_list(eye, ahead, 0.6f, 2012.5f, NULL, NULL, lb, MTL_DUST_MAX);
	unsigned i, j, both = 0, lost = 0, level, all = 0;
	int x, y, z;

	CHECK(na > 200u);

	/* the list is every speck of the cells about the eye that is in the view, and no other: each cell asked here, one by one */
	for (level = 0; level < MTL_DUST_LEVELS; level++)
	{
		const float side = mtl_dust_side(level);
		const int cx = (int)floorf((eye[0] - MTL_DUST_WIND_X * 2012.5f) / side), cy = (int)floorf((eye[1] - MTL_DUST_WIND_Y * 2012.5f) / side);
		const int cz = (int)floorf((eye[2] - MTL_DUST_WIND_Z * 2012.5f) / side);

		for (z = -MTL_DUST_HALF - 2; z <= MTL_DUST_HALF + 2; z++)
		{
			for (y = -MTL_DUST_HALF - 2; y <= MTL_DUST_HALF + 2; y++)
			{
				for (x = -MTL_DUST_HALF - 2; x <= MTL_DUST_HALF + 2; x++)
				{
					const mtl_dust_mote_t m = mtl_dust_at(level, cx + x, cy + y, cz + z, 2012.5f);
					const float d = from(&m, eye);

					all += (d > MTL_DUST_NEAR) && (d < mtl_dust_far(level)) && !((m.x - eye[0]) < 0.6f * d);
				}
			}
		}
	}

	CHECK(all == na);
	CHECK(na == nb);
	CHECK(memcmp(la, lb, na * sizeof(la[0])) == 0);

	/* the eye a little further: every speck well inside both views is there again, in its very place */
	j = mtl_dust_list(step, ahead, 0.6f, 2012.5f, NULL, NULL, lb, MTL_DUST_MAX);

	for (i = 0; i < na; i++)
	{
		const float d = from(&la[i], eye);
		unsigned k, found = 0;

		if ((d < 2.0f * MTL_DUST_NEAR + 8.0f) || (d > mtl_dust_far((unsigned)la[i].seed) - 8.0f) || ((la[i].x - eye[0]) < 0.75f * d))
		{
			continue;
		}

		for (k = 0; k < j; k++)
		{
			if (memcmp(&la[i], &lb[k], sizeof(la[0])) == 0)
			{
				found = 1;
			}
		}

		both += found;
		lost += !found;
	}

	CHECK(both > 100u);
	CHECK(lost == 0u);

	/* another time is another picture */
	j = mtl_dust_list(eye, ahead, 0.6f, 40.0f, NULL, NULL, lb, MTL_DUST_MAX);
	CHECK((j != na) || (memcmp(la, lb, na * sizeof(la[0])) != 0));
}

/* slowly, and without a jump: never more than MTL_DUST_SPEED, from the first second to the hours of a long game */
static void
slow_and_without_jumps(void)
{
	static const float start[4] = { 0.0f, 7.0f, 611.0f, 9000.0f }, dts[3] = { 1.0f / 240.0f, 1.0f / 60.0f, 0.1f };
	double moved = 0;
	int c, s, k, n = 0;

	for (c = 0; c < 400; c++)
	{
		/* a place of a map: the cell that the wind has brought there by then */
		const float wx = (float)((c * 37) % 211 - 105) * 20.0f, wy = (float)((c * 91) % 199 - 99) * 20.0f, wz = (float)((c * 13) % 41 - 20) * 20.0f;
		int cx = 0, cy = 0, cz = 0;

		for (s = 0; s < 4; s++)
		{
			cx = (int)floorf((wx - MTL_DUST_WIND_X * start[s]) / mtl_dust_side((unsigned)(c & 1)));
			cy = (int)floorf((wy - MTL_DUST_WIND_Y * start[s]) / mtl_dust_side((unsigned)(c & 1)));
			cz = (int)floorf((wz - MTL_DUST_WIND_Z * start[s]) / mtl_dust_side((unsigned)(c & 1)));

			for (k = 0; k < 3; k++)
			{
				int i;

				for (i = 0; i < 40; i++)
				{
					const float t = start[s] + (float)i * dts[k];
					const mtl_dust_mote_t a = mtl_dust_at((unsigned)(c & 1), cx, cy, cz, t), b = mtl_dust_at((unsigned)(c & 1), cx, cy, cz, t + dts[k]);

					/* what a float of this size cannot tell apart is allowed for */
					CHECK(gap(&a, &b) <= MTL_DUST_SPEED * dts[k] + 0.008f);
					CHECK(a.seed == b.seed);
				}
			}
		}

		/* and it does move: over ten seconds, a good part of a unit */
		{
			const mtl_dust_mote_t a = mtl_dust_at((unsigned)(c & 1), cx, cy, cz, 9005.0f), b = mtl_dust_at((unsigned)(c & 1), cx, cy, cz, 9015.0f);

			moved += gap(&a, &b);
			n++;
		}
	}

	CHECK(moved / n > 4.0);
	CHECK(moved / n < 10.0 * MTL_DUST_SPEED);
}

/* a wall for the test: all beyond x = 60 before the eye, and a pillar */
static int asked;

static int
wall(const float *p, void *ctx)
{
	const float *eye = ctx;

	asked++;
	return (p[0] - eye[0] > 60.0f) || ((fabsf(p[0] - eye[0] - 40.0f) < 8.0f) && (fabsf(p[1] - eye[1]) < 8.0f));
}

static void
none_in_a_wall(void)
{
	float eye[3] = { -512.0f, 300.0f, 24.0f };
	const unsigned open = mtl_dust_list(eye, ahead, 0.5f, 3.0f, NULL, NULL, lb, MTL_DUST_MAX);
	unsigned n, i, in = 0;

	asked = 0;
	n = mtl_dust_list(eye, ahead, 0.5f, 3.0f, wall, eye, la, MTL_DUST_MAX);
	CHECK(asked > 0);
	CHECK(n > 20u);
	CHECK(n < open);

	for (i = 0; i < n; i++)
	{
		const float p[3] = { la[i].x, la[i].y, la[i].z };

		in += (unsigned)wall(p, eye);
	}

	CHECK(in == 0u);

	/* the ones the wall took are the ones in it, and no other */
	for (i = 0, in = 0; i < open; i++)
	{
		const float p[3] = { lb[i].x, lb[i].y, lb[i].z };

		in += (unsigned)wall(p, eye);
	}

	CHECK(open - in == n);
}

/* never more than the limit, whatever the view, and nothing is written past it */
static void
a_fixed_limit(void)
{
	static const float eyes[4][3] = { { 0.0f, 0.0f, 0.0f }, { 4000.0f, -4000.0f, 512.0f }, { -3.5f, 19.99f, -0.01f }, { 777.0f, 1.0f, -2048.0f } };
	static const float bad[5][3] = { { NAN, 0.0f, 0.0f }, { 0.0f, INFINITY, 0.0f }, { 0.0f, 0.0f, -INFINITY }, { 1.0e30f, 0.0f, 0.0f },
		{ 0.0f, -3.0e9f, 0.0f } };
	unsigned e, most = 0;

	for (e = 0; e < 4u; e++)
	{
		unsigned n, i;

		memset(la, 0x5a, sizeof(la));
		/* every way at once: more cells than the limit lets through */
		n = mtl_dust_list(eyes[e], ahead, -1.0f, 100.0f, NULL, NULL, la, MTL_DUST_MAX);
		CHECK(n <= MTL_DUST_MAX);
		most = (n > most) ? n : most;

		for (i = MTL_DUST_MAX * (unsigned)sizeof(la[0]); i < sizeof(la); i++)
		{
			if (((const unsigned char *)la)[i] != 0x5a)
			{
				break;
			}
		}

		CHECK(i == sizeof(la));

		/* a smaller list is kept to as well */
		memset(lb, 0x5a, sizeof(lb));
		n = mtl_dust_list(eyes[e], ahead, -1.0f, 100.0f, NULL, NULL, lb, 100u);
		CHECK(n == 100u);
		CHECK(((const unsigned char *)&lb[100])[0] == 0x5a);
		CHECK(mtl_dust_list(eyes[e], ahead, -1.0f, 100.0f, NULL, NULL, lb, 0u) == 0u);

		/* a view as the game has it is far below the limit */
		n = mtl_dust_list(eyes[e], ahead, 0.55f, 100.0f, NULL, NULL, lb, MTL_DUST_MAX);
		CHECK((n > 600u) && (n < MTL_DUST_MAX / 2u));
	}

	CHECK(most == MTL_DUST_MAX);

	/* a place or a time that is none gives no speck, and no harm */
	for (e = 0; e < 5u; e++)
	{
		CHECK(mtl_dust_list(bad[e], ahead, 0.5f, 1.0f, NULL, NULL, la, MTL_DUST_MAX) == 0u);
	}

	CHECK(mtl_dust_list(eyes[0], ahead, 0.5f, NAN, NULL, NULL, la, MTL_DUST_MAX) == mtl_dust_list(eyes[0], ahead, 0.5f, 0.0f, NULL, NULL, lb, MTL_DUST_MAX));
	CHECK(mtl_dust_list(eyes[0], ahead, 0.5f, -5.0f, NULL, NULL, la, MTL_DUST_MAX) == mtl_dust_list(eyes[0], ahead, 0.5f, 0.0f, NULL, NULL, lb, MTL_DUST_MAX));
	CHECK(mtl_dust_list(eyes[0], ahead, 0.5f, INFINITY, NULL, NULL, la, MTL_DUST_MAX) == mtl_dust_list(eyes[0], ahead, 0.5f, 0.0f, NULL, NULL, lb, MTL_DUST_MAX));
}

/* none nearer than the stated distance, none past the far end, and they come and go softly at both */
static void
not_before_the_eye(void)
{
	static const float eye[3] = { 40.0f, 40.0f, 40.0f };
	float t, d;
	unsigned seen = 0, coarse = 0, beyond = 0, level;

	for (t = 0.0f; t < 60.0f; t += 1.5f)
	{
		const unsigned n = mtl_dust_list(eye, ahead, 0.3f, t, NULL, NULL, la, MTL_DUST_MAX);
		unsigned i;

		for (i = 0; i < n; i++)
		{
			const float r = from(&la[i], eye);

			CHECK(r > MTL_DUST_NEAR);
			CHECK((la[i].seed >= 0.0f) && (la[i].seed < (float)MTL_DUST_LEVELS));
			CHECK(r < mtl_dust_far((unsigned)la[i].seed));
			seen++;
			coarse += (la[i].seed >= 1.0f);
			beyond += (r > mtl_dust_far(0u));
		}
	}

	CHECK(seen > 1000u);
	/* the coarse grid is there, and it is what reaches across the room */
	CHECK(coarse > seen / 8u);
	CHECK(beyond > seen / 8u);
	CHECK(mtl_dust_far(1u) == MTL_DUST_FAR);
	CHECK(mtl_dust_far(0u) < MTL_DUST_FAR);

	for (level = 0; level < MTL_DUST_LEVELS; level++)
	{
		const float far = mtl_dust_far(level);

		CHECK(mtl_dust_fade(0.0f, far) == 0.0f);
		CHECK(mtl_dust_fade(MTL_DUST_NEAR, far) == 0.0f);
		CHECK(mtl_dust_fade(far, far) == 0.0f);
		CHECK(mtl_dust_fade(1.0e9f, far) == 0.0f);
		CHECK(mtl_dust_fade(NAN, far) == 0.0f);
		CHECK(mtl_dust_fade(-3.0f, far) == 0.0f);
		CHECK(mtl_dust_fade(0.5f * far, far) == 1.0f);

		/* no step in it: a speck that comes nearer or goes does not pop */
		for (d = 0.0f; d < far + 10.0f; d += 0.25f)
		{
			const float a = mtl_dust_fade(d, far), b = mtl_dust_fade(d + 0.25f, far);

			CHECK((a >= 0.0f) && (a <= 1.0f));
			CHECK(fabsf(a - b) < 0.04f);
		}
	}

	/* the far ones are fainter, and no step in that either */
	CHECK(mtl_dust_dim(0.0f) == 1.0f);
	CHECK(mtl_dust_dim(MTL_DUST_DIM) == 0.5f);
	CHECK(mtl_dust_dim(MTL_DUST_FAR) < mtl_dust_dim(100.0f));
}

/* fine: a few pixels at the most at 5120x2880, the near ones wider, softer and no brighter for it */
static void
a_few_pixels_wide(void)
{
	const float focal = 1440.0f;   /* 2880 high, 90 degrees from top to bottom */
	float seed, d;

	CHECK(MTL_DUST_WIDE * 2880.0f <= 8.0f);

	for (seed = 0.0f; seed < 1.0f; seed += 0.01f)
	{
		const float r = mtl_dust_radius(seed);

		CHECK((r >= MTL_DUST_RADIUS * 0.4f) && (r <= MTL_DUST_RADIUS * 2.01f));

		for (d = MTL_DUST_NEAR; d < MTL_DUST_FAR; d += 1.0f)
		{
			const float w = mtl_dust_width(r, d, focal, 2880.0f);
			const float e = mtl_dust_energy(mtl_dust_sharp(r, d, focal), w, mtl_dust_fine(2880.0f));

			CHECK(w <= MTL_DUST_WIDE * 2880.0f);
			CHECK(w >= mtl_dust_fine(2880.0f));
			CHECK((e > 0.0f) && (e <= 1.0f));
		}

		/* a small picture: never under the least width, never over it where the cap is smaller still */
		CHECK(mtl_dust_width(r, 20.0f, 120.0f, 240.0f) == MTL_DUST_FINE);
	}

	/* most are small and a few are large */
	CHECK(mtl_dust_radius(0.5f) < 0.6f * mtl_dust_radius(0.99f));
	CHECK(mtl_dust_radius(0.1f) < mtl_dust_radius(0.9f));

	/* out of focus before the eye: wider than its own size there, and each pixel of it fainter */
	CHECK(mtl_dust_blur(MTL_DUST_FOCUS, focal) == 0.0f);
	CHECK(mtl_dust_blur(2.0f * MTL_DUST_FOCUS, focal) == 0.0f);
	CHECK(mtl_dust_blur(20.0f, focal) > mtl_dust_blur(40.0f, focal));
	CHECK(mtl_dust_blur(40.0f, focal) > 0.0f);
	CHECK(mtl_dust_width(0.05f, 30.0f, 500.0f, 1000.0f) > mtl_dust_sharp(0.05f, 30.0f, 500.0f) + 0.5f);
	/* in focus a glint, whatever its size; out of focus its light is spread: four times as wide, an eighth in each pixel */
	CHECK(mtl_dust_energy(2.0f, 8.0f, MTL_DUST_FINE) == 0.125f);
	CHECK(mtl_dust_energy(3.0f, 2.0f, MTL_DUST_FINE) == 1.0f);
	CHECK(mtl_dust_energy(0.1f, MTL_DUST_FINE, MTL_DUST_FINE) == 1.0f);
	CHECK(mtl_dust_energy(0.1f, 4.0f * MTL_DUST_FINE, MTL_DUST_FINE) == 0.125f);
	/* in a large picture the least width is larger, and a speck drawn at it has all of its light */
	CHECK(mtl_dust_energy(0.1f, 6.0f, 6.0f) == 1.0f);
	CHECK(mtl_dust_energy(0.1f, 24.0f, 6.0f) == 0.125f);

	/* the least width is a share of the picture: 1.5 pixels of 720 rows, 3 of 1440, 6 of 2880, and never under 1.5 */
	CHECK(mtl_dust_fine(240.0f) == MTL_DUST_FINE);
	CHECK(mtl_dust_fine(NAN) == MTL_DUST_FINE);
	CHECK(fabsf(mtl_dust_fine(720.0f) - 1.5f) < 1.0e-5f);
	CHECK(fabsf(mtl_dust_fine(1440.0f) - 3.0f) < 1.0e-5f);
	CHECK(fabsf(mtl_dust_fine(2880.0f) - 6.0f) < 1.0e-5f);
	CHECK(mtl_dust_fine(2880.0f) < MTL_DUST_WIDE * 2880.0f);
	/* so a speck has the same share of the picture at 720, 1440 and 2880 rows, whatever its size and distance */
	{
		int a, b;

		for (a = 0; a < 8; a++)
		{
			for (b = 0; b < 40; b++)
			{
				const float r = mtl_dust_radius((float)a / 8.0f), dist = MTL_DUST_NEAR + 11.0f * (float)b, focal = 636.0f;
				const float w1 = mtl_dust_width(r, dist, focal, 720.0f);

				CHECK(fabsf(mtl_dust_width(r, dist, 2.0f * focal, 1440.0f) - 2.0f * w1) < 1.0e-3f);
				CHECK(fabsf(mtl_dust_width(r, dist, 4.0f * focal, 2880.0f) - 4.0f * w1) < 2.0e-3f);
			}
		}
	}

	/* the air's light in a speck: half at the knee, next to nothing in a dark room, never past white, nothing for no light */
	CHECK(mtl_dust_tone(0.0f) == 0.0f);
	CHECK(mtl_dust_tone(-2.0f) == 0.0f);
	CHECK(mtl_dust_tone(NAN) == 0.0f);
	CHECK(mtl_dust_tone(MTL_DUST_KNEE) == 0.5f);
	CHECK(mtl_dust_tone(0.1f * MTL_DUST_KNEE) < 0.011f);
	CHECK(mtl_dust_tone(0.2f * MTL_DUST_KNEE) < 0.25f * mtl_dust_tone(0.5f * MTL_DUST_KNEE));
	CHECK(mtl_dust_tone(8.0f * MTL_DUST_KNEE) > 0.98f);
	/* from the knee up the curve of a beam: twice the knee's light shows four fifths, three times nine tenths */
	CHECK(mtl_dust_tone(2.0f * MTL_DUST_KNEE) == 0.8f);
	CHECK(mtl_dust_tone(3.0f * MTL_DUST_KNEE) == 0.9f);
	/* below it with the eighth power: at half the knee's light a hundred-and-sixtieth of the knee's speck, at four fifths a fifth */
	CHECK(fabsf(mtl_dust_tone(0.5f * MTL_DUST_KNEE) - 0.003125f) < 1.0e-7f);
	CHECK(mtl_dust_tone(MTL_DUST_KNEE / 3.0f) < 0.0002f);
	CHECK((mtl_dust_tone(0.8f * MTL_DUST_KNEE) > 0.09f) && (mtl_dust_tone(0.8f * MTL_DUST_KNEE) < 0.11f));
	/* and without a step at the knee */
	CHECK(mtl_dust_tone(0.999f * MTL_DUST_KNEE) > 0.49f);
	CHECK((mtl_dust_tone(1.0e30f) <= 1.0f) && (mtl_dust_tone(1.0e30f) > 0.99f));
	CHECK((mtl_dust_tone(INFINITY) <= 1.0f) && (mtl_dust_tone(INFINITY) > 0.99f));

	/* a view drawn at the picture's size draws a speck as wide as it is, with all of its light */
	CHECK(mtl_dust_drawn(2.0f, 1.0f) == 2.0f);
	CHECK(mtl_dust_spread(2.0f, 1.0f, mtl_dust_drawn(2.0f, 1.0f)) == 1.0f);
	CHECK(mtl_dust_spread(MTL_DUST_FINE, 1.0f, mtl_dust_drawn(MTL_DUST_FINE, 1.0f)) == 1.0f);
	/* at half the size a wide one is half as many pixels wide, a fine one no finer than the least, with a quarter of its light */
	CHECK(mtl_dust_drawn(8.0f, 0.5f) == 4.0f);
	CHECK(mtl_dust_spread(8.0f, 0.5f, 4.0f) == 1.0f);
	CHECK(mtl_dust_drawn(MTL_DUST_FINE, 0.5f) == MTL_DUST_FINE);
	CHECK(mtl_dust_spread(MTL_DUST_FINE, 0.5f, MTL_DUST_FINE) == 0.25f);
	CHECK(mtl_dust_spread(MTL_DUST_FINE, 0.25f, MTL_DUST_FINE) == 0.0625f);
	CHECK(mtl_dust_spread(NAN, 0.5f, MTL_DUST_FINE) == 0.0f);

	/* a large one catches more light than a small one, and none catches none */
	CHECK(mtl_dust_catch(0.0f) > 0.05f);
	CHECK(mtl_dust_catch(0.95f) > 2.0f * mtl_dust_catch(0.2f));
	CHECK(mtl_dust_catch(0.5f) < 0.5f);
	CHECK(mtl_dust_catch(1.0f) <= 1.0f);

	/* it glints as it turns, slowly, and never goes out or doubles */
	for (d = 0.0f; d < 30.0f; d += 0.05f)
	{
		const float a = mtl_dust_glint(0.37f, d), b = mtl_dust_glint(0.37f, d + 0.05f);

		CHECK((a >= 0.3f) && (a <= 1.0f));
		CHECK(fabsf(a - b) < 0.06f);
	}
}

/* no grid, no rows: the places within the cells are spread evenly and one axis says nothing of another */
static void
irregular(void)
{
	double sx = 0, sy = 0, sz = 0, sxx = 0, sxy = 0, sxz = 0, ss = 0;
	const int n = 20 * 20 * 20;
	int x, y, z;

	for (z = -10; z < 10; z++)
	{
		for (y = -10; y < 10; y++)
		{
			for (x = -10; x < 10; x++)
			{
				const unsigned h = mtl_dust_cell(x, y, z);
				const double ux = mtl_dust_unit(h, 0u) - 0.5, uy = mtl_dust_unit(h, 1u) - 0.5, uz = mtl_dust_unit(h, 2u) - 0.5;

				CHECK((ux >= -0.5) && (ux < 0.5));
				sx += ux;
				sy += uy;
				sz += uz;
				sxx += ux * ux;
				sxy += ux * uy;
				sxz += ux * uz;
				ss += mtl_dust_at(0u, x, y, z, 1.0f).seed;
				/* a cell is not its neighbour on any axis, and the two grids are not each other */
				CHECK(mtl_dust_cell(x, y, z) != mtl_dust_cell(x + 1, y, z));
				CHECK(mtl_dust_cell(x, y, z) != mtl_dust_cell(x, y + 1, z));
				CHECK(mtl_dust_cell(x, y, z) != mtl_dust_cell(x, y, z + 1));
				CHECK(mtl_dust_cell(x, y, z) != mtl_dust_cell(x, y, z + 2));
				CHECK(mtl_dust_at(0u, x, y, z, 1.0f).seed + 1.0f != mtl_dust_at(1u, x, y, z, 1.0f).seed);
			}
		}
	}

	CHECK(fabs(sx / n) < 0.02);
	CHECK(fabs(sy / n) < 0.02);
	CHECK(fabs(sz / n) < 0.02);
	CHECK(fabs(sxx / n - 1.0 / 12.0) < 0.005);
	CHECK(fabs(sxy / n) < 0.004);
	CHECK(fabs(sxz / n) < 0.004);
	CHECK(fabs(ss / n - 0.5) < 0.02);
}

/* the haze is uneven, softly and slowly, and no thicker or thinner in the mean than the even one */
static void
the_haze_is_uneven_and_no_thicker(void)
{
	double sum = 0, sq = 0;
	float lo = 2.0f, hi = 0.0f;
	int i, n = 0;

	for (i = 0; i < 200000; i++)
	{
		const float x = (float)((i * 7919) % 4001) - 2000.0f + 0.37f, y = (float)((i * 104729) % 3989) - 1994.0f + 0.61f;
		const float z = (float)((i * 1299709) % 1021) - 510.0f + 0.11f, t = (float)(i % 977) * 0.731f;
		const float h = mtl_dust_haze(x, y, z, t, MTL_DUST_HAZE);

		sum += h;
		sq += (double)h * h;
		lo = (h < lo) ? h : lo;
		hi = (h > hi) ? h : hi;
		n++;

		if (i < 4000)
		{
			/* soft: a step of a unit changes little; slow: so does a tenth of a second */
			CHECK(fabsf(mtl_dust_haze(x + 1.0f, y, z, t, MTL_DUST_HAZE) - h) < 0.02f);
			CHECK(fabsf(mtl_dust_haze(x, y, z + 1.0f, t, MTL_DUST_HAZE) - h) < 0.02f);
			CHECK(fabsf(mtl_dust_haze(x, y, z, t + 0.1f, MTL_DUST_HAZE) - h) < 0.02f);
			CHECK(mtl_dust_haze(x, y, z, t, 0.0f) == 1.0f);
		}
	}

	CHECK(fabs(sum / n - 1.0) < 0.01);
	CHECK(lo >= 1.0f - MTL_DUST_HAZE);
	CHECK(hi <= 1.0f + MTL_DUST_HAZE);
	CHECK(lo > 0.0f);
	/* and it is uneven: a good part of the range is used */
	CHECK(sqrt(sq / n - (sum / n) * (sum / n)) > 0.25 * MTL_DUST_HAZE);
	CHECK(hi - lo > MTL_DUST_HAZE);
	/* it moves: the same place a minute later is another air */
	CHECK(fabsf(mtl_dust_haze(100.0f, 200.0f, 30.0f, 0.0f, 1.0f) - mtl_dust_haze(100.0f, 200.0f, 30.0f, 60.0f, 1.0f)) > 0.01f);
}

/* drawn after the scaler, a speck is at the same place of the picture, as wide and as bright as without one */
static void
after_the_scaler(void)
{
	const float rect[4] = { 32, 16, 1280, 720 }, none[4] = { 0, 0, 0, 0 };
	float vp[4] = { 4, 2, 640, 360 };
	mtl_dust_view_t d = { .scale = 0.5f, .height = 720.0f }, was = d;
	float x, in;

	CHECK(!mtl_dust_late(&d, vp, none, 0.25f, -0.5f) && !memcmp(&d, &was, sizeof(d)) && (vp[2] == 640.0f));
	CHECK(mtl_dust_late(&d, vp, rect, 0.25f, -0.5f) && !memcmp(vp, rect, sizeof(vp)));
	CHECK((d.scale == 1.0f) && (d.deep == 0.5f));
	CHECK(mtl_dust_drawn(mtl_dust_fine(720.0f), d.scale) == mtl_dust_fine(720.0f));

	/* a place that the view drew at pixel 100 of its own, jitter and all, is where the depth is read and the speck drawn */
	in = 100.0f;
	x = rect[0] + in / 640.0f * 1280.0f + d.off[0];
	CHECK(fabsf(x - (32.0f + 199.5f)) < 0.001f);
	CHECK(fabsf(d.from[0] + (x - rect[0]) * d.deep - (4.0f + in)) < 0.001f);
	x = rect[1] + in / 360.0f * 720.0f + d.off[1];
	CHECK(fabsf(x - (16.0f + 201.0f)) < 0.001f);
	CHECK(fabsf(d.from[1] + (x - rect[1]) * d.deep - (2.0f + in)) < 0.001f);
}

/* the settings' ends */
static void
settings(void)
{
	CHECK(mtl_dust_strength(NAN) == 0.0f);
	CHECK(mtl_dust_strength(-1.0f) == 0.0f);
	CHECK(mtl_dust_strength(1.0f) == 1.0f);
	CHECK(mtl_dust_strength(INFINITY) == MTL_DUST_STRENGTH_MAX);
	CHECK(sizeof(mtl_dust_mote_t) == 16);
	CHECK(sizeof(mtl_dust_view_t) == 120);
}

int
main(void)
{
	same_place_and_time_same_specks();
	slow_and_without_jumps();
	none_in_a_wall();
	a_fixed_limit();
	not_before_the_eye();
	a_few_pixels_wide();
	irregular();
	the_haze_is_uneven_and_no_thicker();
	after_the_scaler();
	settings();
	printf("rm_dust_test: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
