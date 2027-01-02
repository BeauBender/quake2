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
 * The host test of common/mtl_rtexp_math.h and common/mtl_rtlive_math.h
 * (TASK433): the brightness that follows the light in view, and the choice
 * of the lights of the live returned light. Run by tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>

#include "common/mtl_rtexp_math.h"
#include "common/mtl_rtlive_math.h"

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_rtexp_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

/* the brightness after t seconds at fps frames a second, each view asking for goal */
static float
run(float cur, float goal, float t, int fps)
{
	const int n = (int)(t * (float)fps + 0.5f);
	int i;

	for (i = 0; i < n; i++)
	{
		cur = mtl_rtexp_step(cur, goal, 1.0f / (float)fps);
	}

	return cur;
}

static float
stops(float a, float b)
{
	return fabsf(log2f(a / b));
}

/* the choice among weights 1, 3, none and 4: each taken by its share, and its light over its odds the sum of all */
static void
test_pick(void)
{
	static const float w[4] = { 1.0f, 3.0f, -2.0f, 4.0f };
	unsigned s = mtl_rtlive_seed(3, 5, 7), n[4] = { 0, 0, 0, 0 }, i, t;
	double mean = 0;

	for (t = 0; t < 80000; t++)
	{
		mtl_rtlive_pick_t p = { 0.0f, 0.0f, 0u };

		for (i = 0; i < 4; i++)
		{
			float u;

			s = mtl_rtlive_next(s);
			u = mtl_rtlive_rand(s);
			CHECK((u >= 0.0f) && (u < 1.0f));
			p = mtl_rtlive_offer(p, i, w[i], u);
		}

		n[p.i]++;
		mean += w[p.i] * mtl_rtlive_odds(p) / 80000;
	}

	CHECK(n[2] == 0 && fabs(n[0] / 80000.0 - 0.125) < 0.01 && fabs(n[1] / 80000.0 - 0.375) < 0.01);
	CHECK(fabs(mean - 8.0) < 0.001);

	{
		mtl_rtlive_pick_t p = { 0.0f, 0.0f, 0u };

		p = mtl_rtlive_offer(p, 1, 0.0f, 0.0f);
		p = mtl_rtlive_offer(p, 2, NAN, 0.0f);
		CHECK(p.sum == 0.0f && mtl_rtlive_odds(p) == 0.0f);
	}

	CHECK(mtl_rtlive_seed(1, 2, 3) != mtl_rtlive_seed(2, 1, 3) && mtl_rtlive_seed(1, 2, 3) != mtl_rtlive_seed(1, 2, 4));
}

/* up at once; down only after MTL_RTEXP_WAIT of views on end that ask for less, so a shorter flash moves nothing */
static void
test_follow(void)
{
	static const int rates[] = { 30, 60, 120 };
	unsigned r;

	for (r = 0; r < 3; r++)
	{
		const float dt = 1.0f / (float)rates[r];
		mtl_rtexp_t s = { 2.0f, 0.0f };
		int i;

		for (i = 0; i < (int)(0.45f * (float)rates[r]); i++)
		{
			s = mtl_rtexp_follow(s, 0.5f, dt);
			CHECK(s.k == 2.0f);
		}

		/* the flash is over: the wait begins anew */
		s = mtl_rtexp_follow(s, 2.0f, dt);
		CHECK(s.wait == 0.0f && stops(s.k, 2.0f) < 0.001f);

		for (i = 0; i < (int)(2.5f * (float)rates[r]); i++)
		{
			s = mtl_rtexp_follow(s, 0.5f, dt);
		}

		CHECK(stops(s.k, 0.5f) < 0.06f);
		s = mtl_rtexp_follow(s, 4.0f, dt);
		CHECK(s.k > 0.5f && s.wait == 0.0f);
		i = s.k > 0;
		s = mtl_rtexp_follow(s, NAN, dt);
		s = mtl_rtexp_follow(s, 1.0f, NAN);
		CHECK(i && s.wait == 0.0f);
	}
}

/* the picture's light: as it was up to the knee with no contrast, ever brighter with more light, never past the white */
static void
test_tone(void)
{
	float m, out, last = 0.0f;

	CHECK(fabsf(mtl_rtexp_tone(0.5f / MTL_RTEXP_HEAD, 1.0f) - MTL_RTEXP_HEAD) < 0.01f);
	CHECK(mtl_rtexp_tone(0.0f, 1.2f) == 0.0f && mtl_rtexp_tone(NAN, 1.2f) == 0.0f && mtl_rtexp_tone(-1.0f, 1.2f) == 0.0f);

	for (m = 0.001f; m <= 1.0f; m += 0.001f)
	{
		out = m * mtl_rtexp_tone(m, 1.25f);
		CHECK((out >= last - 1e-5f) && (out <= MTL_RTEXP_WHITE + 1e-5f));
		last = out;
	}

	/* the contrast: less than the pivot darker, more brighter */
	CHECK(mtl_rtexp_tone(0.1f / MTL_RTEXP_HEAD, 1.25f) < MTL_RTEXP_HEAD);
	CHECK(mtl_rtexp_tone(0.65f / MTL_RTEXP_HEAD, 1.25f) > MTL_RTEXP_HEAD);
}

/* the brightness that a view of walls of light l asks for with the air's light a before all of it */
static float
asked(float l, float a)
{
	const unsigned q = mtl_rtexp_q(l, l, l, 1, a);

	return mtl_rtexp_goal(mtl_rtexp_mean(q, 1), 0.6f, 0.65f, 0.5f, 4.0f);
}

/* the light in the air and the brightness that follows, both on (TASK426): what each does to the other */
static void
test_air(void)
{
	int i, j;

	/* the air is drawn as the setting says in a dark view, and goes down with a bright one */
	CHECK((mtl_rtexp_air(4) == 1) && (mtl_rtexp_air(1) == 1) && (mtl_rtexp_air(0.5f) == 0.5f));
	CHECK((mtl_rtexp_air(0) == 1) && (mtl_rtexp_air(NAN) == 1));

	/* the brightness a wall was drawn at is taken out of its light and not of the air's, which was kept before it */
	CHECK(mtl_rtexp_q(0.2f, 0.2f, 0.2f, 4, 0.1f) == mtl_rtexp_q(0.05f, 0.05f, 0.05f, 1, 0.1f));
	CHECK(mtl_rtexp_q(0, 0, 0, 1, NAN) == 0);

	for (i = 1; i <= 40; i++)
	{
		const float l = 0.02f * (float)i;

		for (j = 1; j <= 20; j++)
		{
			const float a = 0.045f * (float)j, none = asked(l, 0), with = asked(l, a);
			/* a wall that returns a third of its light, behind the air */
			const float before = l * none / 3, after = l * with / 3 + a * mtl_rtexp_air(with);

			/* turning the air on makes the view brighter by less than the air itself, and its walls no brighter */
			CHECK((with <= none) && (after - before <= a + 1e-5f));
			/* and a brighter room stays the brighter one */
			CHECK((l + 0.02f) * asked(l + 0.02f, a) > l * with);
		}
	}

	/* the dark room of a picture: air of a third over walls of 0.03 asks for less than half of the brightness */
	CHECK((asked(0.03f, 0) > 3.9f) && (asked(0.03f, 0.33f) < 0.5f * asked(0.03f, 0)));
}

/*
 * What the smoothing's taps leave of a regular pattern over the picture: of
 * one that repeats every 2 to 4 pixels, across, down or both, at most a
 * quarter. Taps that are all an even number of pixels away leave all of it.
 */
static void
test_taps(void)
{
	const int n = MTL_RTLIVE_TAPS;
	float all = 0.0f, most = 0.0f;
	int a, b, x, y;

	for (x = 1; x <= n; x++)
	{
		CHECK(mtl_rtlive_tap(x) > mtl_rtlive_tap(x - 1) && mtl_rtlive_tap(-x) == -mtl_rtlive_tap(x));
	}

	CHECK(mtl_rtlive_tap(0) == 0);

	for (a = 0; a <= 32; a++)
	{
		for (b = 0; b <= 32; b++)
		{
			float left = 0.0f;

			/* a and b 32nds of half a turn from one pixel to the next: 32 repeats every 2 pixels, 16 every 4 */
			if (a < 16 && b < 16 && (a || b))
			{
				continue;
			}

			for (y = -n; y <= n; y++)
			{
				for (x = -n; x <= n; x++)
				{
					left += mtl_rtlive_weight(x, y, 1.0f, 0.0f, 100.0f) *
						cosf((float)M_PI / 32.0f * (float)(a * mtl_rtlive_tap(x) + b * mtl_rtlive_tap(y)));
				}
			}

			if (!a && !b)
			{
				all = left;
			}
			else
			{
				most = fmaxf(most, fabsf(left) / all);
			}
		}
	}

	CHECK(all > 1.0f && most > 0.0f && most <= 0.25f);
}

int
main(void)
{
	static const float ends[][2] = { { 0.5f, 4.0f }, { 4.0f, 0.5f }, { 1.0f, 2.5f }, { 2.0f, 0.5f }, { 1.0f, 1.1f } };
	static const float times[] = { 0.1f, 0.5f, 1.0f, 2.0f };
	unsigned i, k, sum = 0;
	float v, last;

	/* the same views at 30 and at 120 frames a second: the same brightness, whenever it is looked at */
	for (i = 0; i < sizeof(ends) / sizeof(ends[0]); i++)
	{
		for (k = 0; k < sizeof(times) / sizeof(times[0]); k++)
		{
			CHECK(stops(run(ends[i][0], ends[i][1], times[k], 30), run(ends[i][0], ends[i][1], times[k], 120)) < 0.002f);
		}

		/* settled within two seconds, from one end of the widest limits to the other */
		CHECK(stops(run(ends[i][0], ends[i][1], 2.0f, 60), ends[i][1]) < 0.06f);
		/* and not at once: half a second in, the two widest ways are still on their way */
		CHECK((i > 1) || (stops(run(ends[i][0], ends[i][1], 0.5f, 60), ends[i][1]) > 1.0f));
	}

	/* never more than MTL_RTEXP_RATE stops a second, never past the goal */
	for (v = 0.5f, i = 0; i < 240; i++)
	{
		last = v;
		v = mtl_rtexp_step(v, 4.0f, 1.0f / 60.0f);
		CHECK((v >= last) && (v <= 4.0001f) && (stops(v, last) <= MTL_RTEXP_RATE / 60.0f + 0.0005f));
	}

	/* a long stall ends at the goal; no time, or time that goes back, moves nothing */
	CHECK(stops(mtl_rtexp_step(1.0f, 2.0f, 100.0f), 2.0f) < 0.001f);
	CHECK(mtl_rtexp_step(1.5f, 2.0f, 0.0f) == 1.5f && mtl_rtexp_step(1.5f, 2.0f, -1.0f) == 1.5f);

	/* a value that is not a number leaves it where it was; a brightness that is none starts at 1 */
	CHECK(mtl_rtexp_step(1.5f, NAN, 0.1f) == 1.5f && mtl_rtexp_step(1.5f, INFINITY, 0.1f) == 1.5f);
	CHECK(mtl_rtexp_step(1.5f, 2.0f, NAN) == 1.5f && mtl_rtexp_step(1.5f, 0.0f, 0.1f) == 1.5f);
	CHECK(mtl_rtexp_step(NAN, NAN, 0.1f) == 1.0f && mtl_rtexp_step(0.0f, 0.0f, 0.1f) == 1.0f);

	/* the goal: a dark view asks for more, a bright one for less, within the two limits */
	CHECK(fabsf(mtl_rtexp_goal(0.1f, 0.2f, 1.0f, 0.5f, 2.5f) - 2.0f) < 0.001f);
	CHECK(fabsf(mtl_rtexp_goal(0.05f, 0.2f, 0.5f, 0.5f, 2.5f) - 2.0f) < 0.001f);
	CHECK(fabsf(mtl_rtexp_goal(0.2f, 0.2f, 1.0f, 0.5f, 2.5f) - 1.0f) < 0.001f);
	CHECK(mtl_rtexp_goal(0.01f, 0.2f, 1.0f, 0.5f, 2.5f) == 2.5f && mtl_rtexp_goal(3.0f, 0.2f, 1.0f, 0.5f, 2.5f) == 0.5f);
	CHECK(mtl_rtexp_goal(0.01f, 0.2f, 0.0f, 0.5f, 2.5f) == 1.0f);
	/* limits that are none of the allowed ones are the widest */
	CHECK(mtl_rtexp_goal(1e-5f, 0.2f, 1.0f, NAN, 99.0f) == MTL_RTEXP_MAX);
	CHECK(mtl_rtexp_goal(100.0f, 0.2f, 1.0f, -1.0f, NAN) == MTL_RTEXP_MIN);
	/* no goal */
	CHECK(mtl_rtexp_goal(NAN, 0.2f, 1.0f, 0.5f, 2.5f) == 0.0f && mtl_rtexp_goal(0.0f, 0.2f, 1.0f, 0.5f, 2.5f) == 0.0f);
	CHECK(mtl_rtexp_goal(0.1f, NAN, 1.0f, 0.5f, 2.5f) == 0.0f && mtl_rtexp_goal(0.1f, 0.2f, NAN, 0.5f, 2.5f) == 0.0f);

	/* the measure: a light's log, the brightness it was drawn at taken out, and the mean of several */
	CHECK(mtl_rtexp_q(1, 1, 1, 1, 0) == (unsigned)(MTL_RTEXP_FLOOR * MTL_RTEXP_Q));
	CHECK(mtl_rtexp_q(0.5f, 0.5f, 0.5f, 2.0f, 0) == mtl_rtexp_q(0.25f, 0.25f, 0.25f, 1.0f, 0));
	CHECK(mtl_rtexp_q(0, 0, 0, 1, 0) == 0 && mtl_rtexp_q(NAN, 0, 0, 1, 0) == 0 && mtl_rtexp_q(1, 1, 1, 0, 0) == 0);
	CHECK(mtl_rtexp_q(1e9f, 1e9f, 1e9f, 1, 0) == (unsigned)((MTL_RTEXP_FLOOR + MTL_RTEXP_TOP) * MTL_RTEXP_Q));
	sum = mtl_rtexp_q(1, 1, 1, 1, 0) + mtl_rtexp_q(0.0625f, 0.0625f, 0.0625f, 1, 0);
	CHECK(fabsf(mtl_rtexp_mean(sum, 2) - 0.25f) < 0.005f);
	CHECK(mtl_rtexp_mean(5, 0) == 0.0f);
	test_air();

	test_follow();
	test_tone();
	test_pick();
	/* the smoothing: none across an edge, a step or a value that is no number, and less from further away */
	CHECK(mtl_rtlive_weight(1, 0, 1.0f, 0.0f, 100.0f) > mtl_rtlive_weight(3, 3, 1.0f, 0.0f, 100.0f));
	CHECK(mtl_rtlive_weight(3, 3, 1.0f, 0.0f, 100.0f) > 0.0f);
	CHECK(mtl_rtlive_weight(1, 0, 0.0f, 0.0f, 100.0f) == 0.0f && mtl_rtlive_weight(1, 0, 1.0f, -8.0f, 100.0f) == 0.0f);
	CHECK(mtl_rtlive_weight(1, 0, NAN, 0.0f, 100.0f) == 0.0f && mtl_rtlive_weight(1, 0, 1.0f, NAN, 100.0f) == 0.0f);
	test_taps();
	printf("rm_rtexp_test: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
