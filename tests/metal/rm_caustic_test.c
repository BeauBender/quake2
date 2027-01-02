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
 * =======================================================================
 *
 * The host test of the ripples of light under water (r_rt_caustics,
 * TASK440), over common/mtl_caustic_math.h: the pattern takes its light
 * from the floor between the lines, comes round without a jump, moves, is
 * nothing at the surface and in the deep, and a value that is no number
 * leaves the light as it is; and which faces of a map are the top of water.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>

#include "common/mtl_caustic_math.h"

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_caustic_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

static float
at(float x, float y, float t, float depth)
{
	return mtl_ctc_pattern(x, y, t, mtl_ctc_focus(depth));
}

static int
near(float a, float b, float by)
{
	return fabsf(a - b) <= by;
}

static void
the_setting(void)
{
	CHECK(mtl_ctc_strength(0.0f) == 0.0f);
	CHECK(mtl_ctc_strength(1.0f) == 1.0f);
	CHECK(mtl_ctc_strength(0.5f) == 0.5f);
	CHECK(mtl_ctc_strength(-1.0f) == 0.0f);
	CHECK(mtl_ctc_strength(50.0f) == MTL_CTC_MOST);
	CHECK(mtl_ctc_strength(NAN) == 0.0f);
	CHECK(mtl_ctc_strength(INFINITY) == 0.0f);
}

/* the mean over the pattern's whole square, at several times and depths, and over time at single places, is 1 */
static void
the_floor_as_a_whole_is_as_bright(void)
{
	static const float depths[] = { 2.0f, 9.0f, 30.0f, 64.0f, 128.0f, 250.0f };
	static const float times[] = { 0.0f, 3.3f, 517.0f };
	float most = 0.0f, least = 9.0f;
	unsigned d, t;
	int x, y, n;
	double sum;

	for (d = 0; d < sizeof(depths) / sizeof(depths[0]); d++)
	{
		for (t = 0; t < sizeof(times) / sizeof(times[0]); t++)
		{
			sum = 0;
			n = 0;

			for (y = 0; y < 2048; y += 8)
			{
				for (x = 0; x < 2048; x += 8)
				{
					const float l = at((float)x, (float)y, times[t], depths[d]);

					sum += mtl_ctc_factor(l, mtl_ctc_contrast(depths[d], 0.0f, 1.0f, 1.0f));
					n++;
					most = (l > most) ? l : most;
					least = (l < least) ? l : least;
				}
			}

			CHECK(fabs(sum / n - 1.0) < 0.01);
		}
	}

	/* there are lines, and they are not hard: never more than the cap, and no place is black */
	CHECK(most > 3.0f);
	CHECK(most < MTL_CTC_CAP * 1.1f);
	CHECK(least > 0.2f);

	sum = 0;
	n = 0;

	for (x = 0; x < 40; x++)
	{
		for (y = 0; y < 512; y++)
		{
			sum += at(37.0f * (float)x, 91.0f * (float)x, 2.0f * (float)y + 0.37f * (float)x, 64.0f);
			n++;
		}
	}

	CHECK(fabs(sum / n - 1.0) < 0.02);
}

/* most of the floor is a little darker and the lines are few: thin lines, no even waves */
static void
the_lines_are_thin(void)
{
	int x, y, n = 0, bright = 0, dim = 0;

	for (y = 0; y < 2048; y += 8)
	{
		for (x = 0; x < 2048; x += 8)
		{
			const float l = at((float)x, (float)y, 11.0f, 64.0f);

			n++;
			bright += l > 1.6f;
			dim += l < 1.0f;
		}
	}

	CHECK(bright > n / 50);
	CHECK(bright < n / 7);
	CHECK(dim > n * 6 / 10);
}

static void
it_comes_round_without_a_jump(void)
{
	float most = 0.0f;
	int i;

	for (i = 0; i < 400; i++)
	{
		const float x = -700.0f + 13.7f * (float)i, y = 900.0f - 7.9f * (float)i, t = 2.3f * (float)i;
		const float l = at(x, y, t, 64.0f);

		CHECK(near(at(x + MTL_CTC_PERIOD, y, t, 64.0f), l, 0.03f));
		CHECK(near(at(x, y - MTL_CTC_PERIOD, t, 64.0f), l, 0.03f));
		CHECK(near(at(x, y, t + MTL_CTC_LOOP, 64.0f), l, 0.03f));
		/* half the way round is another picture */
		most = fmaxf(most, fabsf(at(x + 0.5f * MTL_CTC_PERIOD, y, t, 64.0f) - l));
	}

	CHECK(most > 1.0f);

	/* the time of the view in the loop, and what flows comes round with it */
	CHECK(mtl_ctc_time(5.0f) == 5.0f);
	CHECK(mtl_ctc_time(MTL_CTC_LOOP) == 0.0f);
	CHECK(mtl_ctc_time(MTL_CTC_LOOP * 3.0f + 7.0f) == 7.0f);
	CHECK(mtl_ctc_time(-1.0f) == MTL_CTC_LOOP - 1.0f);
	CHECK(mtl_ctc_time(NAN) == 0.0f);
	CHECK(fmodf(MTL_CTC_FLOW * MTL_CTC_LOOP, MTL_CTC_PERIOD) == 0.0f);

	for (i = 0; i < MTL_CTC_WAVES; i++)
	{
		const mtl_ctc_wave_t w = mtl_ctc_waves[i];

		CHECK((w.mx == floorf(w.mx)) && (w.my == floorf(w.my)) && (w.mt == floorf(w.mt)));
	}
}

/* from one picture of a 30th of a second to the next a place changes a little, and in a second a lot */
static void
it_moves_softly(void)
{
	float step = 0.0f, second = 0.0f;
	int i;

	for (i = 0; i < 2000; i++)
	{
		const float x = 3.1f * (float)i, y = 1.7f * (float)i, t = 0.4f * (float)i, l = at(x, y, t, 64.0f);

		step = fmaxf(step, fabsf(at(x, y, t + 1.0f / 30.0f, 64.0f) - l));
		second = fmaxf(second, fabsf(at(x, y, t + 1.0f, 64.0f) - l));
	}

	CHECK(step > 0.01f);
	CHECK(step < 0.9f);
	CHECK(second > 1.5f);
}

/* the longest waves go by the clock of the stock water's warp: 50 units in 2 pi seconds, a longer one slower for its length */
static void
it_goes_by_the_waters_clock(void)
{
	int i;

	for (i = 0; i < MTL_CTC_WAVES; i++)
	{
		const mtl_ctc_wave_t w = mtl_ctc_waves[i];
		const float len = MTL_CTC_PERIOD / sqrtf(w.mx * w.mx + w.my * w.my);
		const float rate = MTL_CTC_TAU * w.mt / MTL_CTC_LOOP;

		CHECK((len > 20.0f) && (len < 80.0f));
		CHECK(near(rate, sqrtf(50.265f / len), 0.03f));
	}
}

static float
contrast(float depth, float size)
{
	float most = 0.0f;
	int i;

	for (i = 0; i < 4000; i++)
	{
		most = fmaxf(most, mtl_ctc_factor(at(1.3f * (float)i, 0.9f * (float)i, 5.0f, depth), mtl_ctc_contrast(depth, size, 1.0f, 1.0f)) - 1.0f);
	}

	return most;
}

static void
the_depth(void)
{
	float last = 99.0f, d;

	/* nothing at the surface and over it, little right under it */
	CHECK(mtl_ctc_focus(0.0f) == 0.0f);
	CHECK(mtl_ctc_focus(-4.0f) == 0.0f);
	CHECK(mtl_ctc_focus(NAN) == 0.0f);
	CHECK(near(mtl_ctc_focus(MTL_CTC_NEAR), 0.5f * MTL_CTC_FOCUS, 0.0001f));
	CHECK(contrast(0.0f, 0.0f) == 0.0f);
	CHECK(contrast(0.5f, 0.0f) < 0.2f);
	CHECK(contrast(40.0f, 0.0f) > 1.5f);

	/* less the deeper, and nothing at the end */
	for (d = 48.0f; d < MTL_CTC_END; d += 40.0f)
	{
		const float c = contrast(d, 0.0f);

		CHECK(c < last);
		last = c;
	}

	CHECK(contrast(MTL_CTC_END, 0.0f) == 0.0f);
	CHECK(contrast(MTL_CTC_END * 4.0f, 0.0f) == 0.0f);
	CHECK(mtl_ctc_fade(-1.0f) == 0.0f);
	CHECK(mtl_ctc_fade(NAN) == 0.0f);
}

/* lines finer than a pixel are not drawn */
static void
the_pixels_size(void)
{
	CHECK(mtl_ctc_far(0.0f) == 1.0f);
	CHECK(mtl_ctc_far(MTL_CTC_SHARP) == 1.0f);
	CHECK((mtl_ctc_far(4.0f) > 0.2f) && (mtl_ctc_far(4.0f) < 0.9f));
	CHECK(mtl_ctc_far(MTL_CTC_BLUR) == 0.0f);
	CHECK(mtl_ctc_far(1.0e6f) == 0.0f);
	CHECK(mtl_ctc_far(NAN) == 0.0f);
	CHECK(mtl_ctc_far(-1.0f) == 0.0f);
	CHECK(contrast(40.0f, MTL_CTC_BLUR) == 0.0f);
}

static void
the_factor(void)
{
	CHECK(mtl_ctc_factor(3.0f, 0.0f) == 1.0f);
	CHECK(mtl_ctc_factor(3.0f, 0.5f) == 2.0f);
	CHECK(mtl_ctc_factor(0.2f, 2.0f) == 0.0f);   /* never below none */
	CHECK(mtl_ctc_factor(NAN, 1.0f) == 1.0f);
	CHECK(mtl_ctc_factor(3.0f, NAN) == 1.0f);
	CHECK(mtl_ctc_contrast(30.0f, 0.0f, 0.0f, 1.0f) == 0.0f);
	CHECK(near(mtl_ctc_contrast(30.0f, 0.0f, 2.0f, 1.0f), 2.0f * mtl_ctc_contrast(30.0f, 0.0f, 1.0f, 1.0f), 0.0001f));
	CHECK(near(mtl_ctc_contrast(30.0f, 0.0f, 1.0f, MTL_CTC_PANEL), MTL_CTC_PANEL * mtl_ctc_contrast(30.0f, 0.0f, 1.0f, 1.0f), 0.0001f));
}

/* a floor at the top of what can be shown gives way for its lines, a dim one and one without lines do not */
static void
the_room_for_the_lines(void)
{
	CHECK(mtl_ctc_room(1.0f, 1.0f, 0.0f) == 1.0f);
	CHECK(mtl_ctc_room(0.0f, 1.0f, 1.0f) == 1.0f);
	CHECK(near(mtl_ctc_room(1.0f, 1.0f, 1.0f), 1.0f - MTL_CTC_GIVE, 0.0001f));
	CHECK(mtl_ctc_room(9.0f, 1.0f, 9.0f) == mtl_ctc_room(1.0f, 1.0f, 1.0f));
	CHECK(mtl_ctc_room(1.6f, 1.6f, 1.0f) == mtl_ctc_room(1.0f, 1.0f, 1.0f));
	CHECK(mtl_ctc_room(0.8f, 1.6f, 1.0f) == mtl_ctc_room(0.5f, 1.0f, 1.0f));
	CHECK(mtl_ctc_room(0.2f, 1.0f, 1.0f) > 0.97f);
	CHECK(mtl_ctc_room(NAN, 1.0f, 1.0f) == 1.0f);
	CHECK(mtl_ctc_room(1.0f, NAN, 1.0f) == 1.0f);
	CHECK(mtl_ctc_room(1.0f, 1.0f, NAN) == 1.0f);
}

static void
no_number_leaves_the_light(void)
{
	CHECK(mtl_ctc_pattern(NAN, 0.0f, 0.0f, 0.5f) == 1.0f);
	CHECK(mtl_ctc_pattern(0.0f, INFINITY, 0.0f, 0.5f) == 1.0f);
	CHECK(mtl_ctc_pattern(0.0f, 0.0f, NAN, 0.5f) == 1.0f);
	CHECK(mtl_ctc_pattern(0.0f, 0.0f, 0.0f, NAN) == 1.0f);
	CHECK(mtl_ctc_pattern(0.0f, 0.0f, 0.0f, 0.0f) == 1.0f);
	CHECK(mtl_ctc_pattern(0.0f, 0.0f, 0.0f, -1.0f) == 1.0f);
}

/* Snell: straight down stays straight, and no light goes flatter than 49 degrees from straight down */
static void
the_way_under_water(void)
{
	const float s = sinf(45.0f * 3.14159265f / 180.0f);

	CHECK(mtl_ctc_lean(0.0f) == 0.0f);
	CHECK(near(mtl_ctc_lean(s), tanf(asinf(s / 1.333f)), 0.0005f));
	CHECK(near(mtl_ctc_lean(1.0f), tanf(asinf(1.0f / 1.333f)), 0.0005f));
	CHECK(mtl_ctc_lean(3.0f) == mtl_ctc_lean(1.0f));
	CHECK(mtl_ctc_lean(NAN) == 0.0f);
}

static void
which_faces(void)
{
	static const float ways[][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f }, { 3.0f, 4.0f }, { -0.5f, 0.25f } };
	unsigned i, w;

	/* the level top of water from either side; a fall, a lower side, slime, lava and water under more of it are none */
	CHECK(mtl_ctc_word(1.0f, 1, 0, 0.0f, 0.0f) == MTL_CTC_STILL);
	CHECK(mtl_ctc_word(-1.0f, 1, 0, 0.0f, 0.0f) == MTL_CTC_STILL);
	CHECK(mtl_ctc_word(0.0f, 1, 0, 0.0f, 0.0f) == MTL_CTC_NONE);
	CHECK(mtl_ctc_word(0.5f, 1, 0, 0.0f, 0.0f) == MTL_CTC_NONE);
	CHECK(mtl_ctc_word(1.0f, 0, 0, 0.0f, 0.0f) == MTL_CTC_NONE);
	CHECK(mtl_ctc_word(1.0f, 1, 1, 0.0f, 0.0f) == MTL_CTC_NONE);
	CHECK(mtl_ctc_word(1.0f, 0, 1, 1.0f, 0.0f) == MTL_CTC_NONE);
	CHECK(mtl_ctc_word(NAN, 1, 0, 0.0f, 0.0f) == MTL_CTC_NONE);
	CHECK(mtl_ctc_word(1.0f, 1, 0, NAN, 0.0f) == MTL_CTC_STILL);
	CHECK(mtl_ctc_flow(MTL_CTC_STILL, 0) == 0.0f);
	CHECK(mtl_ctc_flow(MTL_CTC_NONE, 1) == 0.0f);

	for (i = 0; i < sizeof(ways) / sizeof(ways[0]); i++)
	{
		const float l = sqrtf(ways[i][0] * ways[i][0] + ways[i][1] * ways[i][1]);

		w = mtl_ctc_word(1.0f, 1, 0, ways[i][0], ways[i][1]);
		CHECK((w & 15u) == MTL_CTC_FLOWS);
		CHECK(near(mtl_ctc_flow(w, 0), ways[i][0] / l, 0.0006f));
		CHECK(near(mtl_ctc_flow(w, 1), ways[i][1] / l, 0.0006f));
	}

	/* along an axis it is that axis to the bit: the pattern then comes round with the time */
	w = mtl_ctc_word(1.0f, 1, 0, 1.0f, 0.0f);
	CHECK((mtl_ctc_flow(w, 0) == 1.0f) && (mtl_ctc_flow(w, 1) == 0.0f));
}

int
main(void)
{
	the_setting();
	the_floor_as_a_whole_is_as_bright();
	the_lines_are_thin();
	it_comes_round_without_a_jump();
	it_moves_softly();
	it_goes_by_the_waters_clock();
	the_depth();
	the_pixels_size();
	the_factor();
	the_room_for_the_lines();
	no_number_leaves_the_light();
	the_way_under_water();
	which_faces();
	printf("rm_caustic_test: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
