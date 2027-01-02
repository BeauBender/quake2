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
 * The host test of common/mtl_rtmove_math.h: what an explosion is as a
 * ball of fire (TASK453): its age told by the client's strength, its
 * curve, its unrest and what it gives a face; and what a laser gives one
 * along its whole line (TASK454). Run by tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>

#include "common/mtl_rts_math.h"
#include "common/mtl_rtdir_math.h"
#include "common/mtl_rtmove_math.h"

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_rtmove_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

/* the strength the client gives a burst's light f steps after its start (cl_tempentities.c, ex_poly) */
static float
client(int f)
{
	return 350 * ((16.0f - (float)f) / 16.0f);
}

static void
test_age(void)
{
	static const float shots[][4] = {
		/* a rocket, a shot, a flag, a BFG's burst, a plasma ball, a blaster's spark */
		{ 200, 1, 1, 0 }, { 231, 1, 1, 0 }, { 225, 1, 0.1f, 0.1f }, { 350, 0, 1, 0 }, { 130, 1, 0.5f, 0.5f },
		{ 100, 1, 0.5f, 0.5f }, { 150, 1, 1, 0 }, { 350, 1, 0.5f, 0.25f }, { 350, 1, 0.25f, 0.5f }, { 350, 0.5f, 0.5f, 0.5f },
		{ 350, NAN, 0.5f, 0.5f }, { NAN, 1, 0.5f, 0.5f }, { INFINITY, 1, 0.5f, 0.5f }, { 0, 1, 0.5f, 0.5f },
		{ -21.875f, 1, 0.5f, 0.5f }, { 371.875f, 1, 0.5f, 0.5f }, { 1.0e30f, 1, 0.5f, 0.5f }
	};
	int f;
	unsigned i;

	for (f = 0; f < 16; f++)
	{
		CHECK(mtl_rtfire_age(client(f), 1, 0.5f, 0.5f, 0) == (float)f);
		CHECK(mtl_rtfire_age(client(f), 1, 0.5f, 0.5f, 0.5f) == (float)f + 0.5f);
	}

	CHECK(mtl_rtfire_age(client(3), 1, 0.5f, 0.5f, 7) == 4 && mtl_rtfire_age(client(3), 1, 0.5f, 0.5f, NAN) == 3);

	for (i = 0; i < sizeof(shots) / sizeof(shots[0]); i++)
	{
		CHECK(mtl_rtfire_age(shots[i][0], shots[i][1], shots[i][2], shots[i][3], 0.5f) == -1);
	}
}

static void
test_curve(void)
{
	const mtl_rtfire_t born = mtl_rtfire(0), mid = mtl_rtfire(4), old = mtl_rtfire(11);
	mtl_rtfire_t was = born;
	float age;

	/* white-hot, orange, a dull red */
	CHECK(born.g > 0.85f * born.r && born.b > 0.6f * born.r);
	CHECK(mid.g > 0.3f * mid.r && mid.g < 0.6f * mid.r && mid.b < 0.2f * mid.r);
	CHECK(old.g < 0.2f * old.r && old.r < 0.1f * born.r && old.r > 0);

	/* never brighter, smaller or lower than before, never less red, and no step */
	for (age = 0.05f; age < MTL_RTFIRE_END; age += 0.05f)
	{
		const mtl_rtfire_t f = mtl_rtfire(age);

		CHECK(f.r <= was.r && f.g * was.r <= was.g * f.r + 1e-6f && f.b * was.r <= was.b * f.r + 1e-6f);
		CHECK(f.size >= was.size && f.rise >= was.rise && f.size > 0);
		CHECK(was.r - f.r < 0.02f && was.g - f.g < 0.02f && was.b - f.b < 0.02f && f.rise - was.rise < 0.2f);
		was = f;
	}

	CHECK(was.r < 0.01f && mtl_rtfire(12.5f).r > 0.01f);
	/* over with the sprite: no light after it, or before it, or for no age */
	CHECK(mtl_rtfire(MTL_RTFIRE_END).r == 0 && mtl_rtfire(15).size == 0 && mtl_rtfire(-1).r == 0 && mtl_rtfire(NAN).size == 0);
	CHECK(MTL_RTFIRE_END <= 14);
}

static void
test_wave(void)
{
	float was = mtl_rtfire_wave(0, 3), lo = 1, hi = -1, apart = 0;
	int i;

	for (i = 1; i < 2000; i++)
	{
		const float w = mtl_rtfire_wave((float)i * 0.01f, 3);

		CHECK(w >= -1 && w <= 1 && fabsf(w - was) < 0.04f);
		apart = fmaxf(apart, fabsf(w - mtl_rtfire_wave((float)i * 0.01f, 14)));
		lo = fminf(lo, w);
		hi = fmaxf(hi, w);
		was = w;
	}

	CHECK(lo < -0.5f && hi > 0.5f && apart > 0.5f);
}

static void
test_add(void)
{
	const mtl_rts_v3_t up = mtl_rts_v3(0, 0, 1), at = mtl_rts_v3(0, 0, 0);
	const float near = mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, 100), 875, 16);
	const float far = mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, 200), 875, 16);
	const float flat = mtl_rtfire_add(at, up, mtl_rts_v3(99.5f, 0, 10), 875, 16);

	/* the square of the distance, and the angle */
	CHECK(near > 0.9f * MTL_RTFIRE_POWER && near < MTL_RTFIRE_POWER);
	CHECK(far > 0.2f * near && far < 0.25f * near);
	CHECK(flat > 0.1f * near && flat < 0.2f * near);
	/* nothing from behind the face, or from its plane, or past the reach; finite at the middle */
	CHECK(mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, -10), 875, 16) == 0 && mtl_rtfire_add(at, up, mtl_rts_v3(50, 0, 0), 875, 16) == 0);
	CHECK(mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, 875), 875, 16) == 0 && mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, 800), 875, 16) > 0);
	CHECK(mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, 870), 875, 16) < 0.01f);
	CHECK(isfinite(mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, 0.001f), 875, 16)) && mtl_rtfire_add(at, up, at, 875, 16) == 0);
	CHECK(mtl_rtfire_add(at, up, mtl_rts_v3(0, 0, 100), 875, 0) == 0 && mtl_rtfire_add(at, up, mtl_rts_v3(NAN, 0, 100), 875, 16) == 0);

	/* any other light is gl1's to the bit, and the walls give it back whole */
	CHECK(mtl_rtmove_add(at, up, mtl_rts_v3(30, 7, 50), at, 200, 0) == mtl_rtdir_dlight_add(at, up, mtl_rts_v3(30, 7, 50), 200));
	CHECK(mtl_rtmove_add(at, up, mtl_rts_v3(0, 0, 100), at, 875, 16) == near);
	CHECK(mtl_rtmove_return(0) == 1 && mtl_rtmove_return(16) == MTL_RTFIRE_RETURN);
}

/* TASK433: a shot's light, whose brightness may be lifted four times, ends without an edge, and is gl1's near by */
static void
test_shot(void)
{
	const mtl_rts_v3_t up = mtl_rts_v3(0, 0, 1), at = mtl_rts_v3(0, 0, 0);
	float was = mtl_rtmove_add(at, up, mtl_rts_v3(0, 0, 20), at, 200, MTL_RTSHOT), stock = mtl_rtdir_dlight_add(at, up, mtl_rts_v3(0, 0, 20), 200);
	float step = 0, stock_step = 0, sum = 0, stock_sum = 0;
	int i;

	CHECK(was == stock && was == 180);

	for (i = 1; i <= 250; i++)
	{
		const mtl_rts_v3_t o = mtl_rts_v3((float)i, 0, 20);
		const float v = mtl_rtmove_add(at, up, o, at, 200, MTL_RTSHOT), g = mtl_rtdir_dlight_add(at, up, o, 200);

		CHECK(v >= 0 && v <= was);
		step = fmaxf(step, was - v);
		stock_step = fmaxf(stock_step, stock - g);
		sum += v * (float)i;
		stock_sum += g * (float)i;
		was = v;
		stock = g;
	}

	/* no step like gl1's of 64 at its edge; the face has about as much light as with gl1's rule */
	CHECK(stock_step > 60 && step < 2 && was == 0);
	CHECK(sum > 0.8f * stock_sum && sum < 1.25f * stock_sum);
	/* nor a step where the face is too far before the light for gl1 */
	CHECK(mtl_rtmove_add(at, up, mtl_rts_v3(0, 0, 136), at, 200, MTL_RTSHOT) - mtl_rtmove_add(at, up, mtl_rts_v3(0, 0, 137), at, 200, MTL_RTSHOT) < 2);
	/* round: as strong at 45 degrees as along an axis */
	CHECK(fabsf(mtl_rtmove_add(at, up, mtl_rts_v3(60, 80, 20), at, 200, MTL_RTSHOT) - mtl_rtmove_add(at, up, mtl_rts_v3(100, 0, 20), at, 200, MTL_RTSHOT)) < 0.01f);
	/* nothing from behind, or for no number; and the walls give it back whole, its shadow ray goes to its middle */
	CHECK(mtl_rtmove_add(at, up, mtl_rts_v3(0, 0, -5), at, 200, MTL_RTSHOT) == 0 && mtl_rtmove_add(at, up, mtl_rts_v3(NAN, 0, 5), at, 200, MTL_RTSHOT) == 0);
	CHECK(mtl_rtmove_return(MTL_RTSHOT) == 1);
	CHECK(mtl_rtmove_at(at, up, mtl_rts_v3(3, 4, 5), at, MTL_RTSHOT).y == 4);

	/* no ball of fire that gives light is that small */
	for (i = 0; i < 130; i++)
	{
		CHECK(mtl_rtfire(0.1f * (float)i).size > 2 * MTL_RTSHOT);
	}
}

/* the same sum with the line cut in n pieces */
static float
pieces(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, mtl_rts_v3_t e, float thick, int count)
{
	const mtl_rts_v3_t d = mtl_rts_v3(e.x - o.x, e.y - o.y, e.z - o.z);
	double sum = 0;
	int i;

	for (i = 0; i < count; i++)
	{
		const mtl_rts_v3_t q = mtl_rtbeam_on(o, e, ((float)i + 0.5f) / (float)count);
		const mtl_rts_v3_t x = mtl_rts_v3(q.x - p.x, q.y - p.y, q.z - p.z);
		const double h = mtl_rts_dot(x, n), r = sqrt(mtl_rts_dot(x, x) + thick * thick);

		sum += (h > 0) ? h / (r * r * r) : 0;
	}

	return (float)(sum * sqrt(mtl_rts_dot(d, d)) / count) * MTL_RTBEAM_POWER;
}

static void
test_beam(void)
{
	static const float places[][6] = {
		/* along the floor, straight up from it, askew, through the plane, partly behind it, one end far away */
		{ -60, 20, 30, 70, 20, 30 }, { 15, 0, 2, 15, 0, 90 }, { -40, -10, 5, 60, 50, 80 }, { 20, 10, -30, -10, 30, 60 },
		{ 30, 0, 70, 20, 0, -900 }, { 0, 0, 25, 2000, 0, 25 }
	};
	const mtl_rts_v3_t up = mtl_rts_v3(0, 0, 1), p = mtl_rts_v3(0, 0, 0), side = mtl_rts_v3(0.6f, 0, 0.8f);
	float was = 0;
	int i, k;

	/* the closed form is the sum over the line: with no end at the reach, and for a tilted face */
	for (i = 0; i < 6; i++)
	{
		const mtl_rts_v3_t o = mtl_rts_v3(places[i][0], places[i][1], places[i][2]);
		const mtl_rts_v3_t e = mtl_rts_v3(places[i][3], places[i][4], places[i][5]);

		for (k = 0; k < 2; k++)
		{
			const float want = pieces(p, k ? side : up, o, e, 4, 200000), got = mtl_rtbeam_add(p, k ? side : up, o, e, 1.0e6f, 4);

			CHECK(fabsf(want - got) < 0.01f * want + 0.01f);
			/* the two ends are the same */
			CHECK(fabsf(got - mtl_rtbeam_add(p, k ? side : up, e, o, 1.0e6f, 4)) < 0.001f * got);
		}
	}

	/* along a laser over a floor: no step, no bulb, and no end brighter than the middle */
	for (i = -150; i <= 150; i++)
	{
		const mtl_rts_v3_t at = mtl_rts_v3((float)i, 12, 0);
		const float v = mtl_rtbeam_add(at, up, mtl_rts_v3(-100, 0, 30), mtl_rts_v3(100, 0, 30), MTL_RTBEAM_REACH, 4);

		CHECK(v > 0 && v <= mtl_rtbeam_add(mtl_rts_v3(0, 12, 0), up, mtl_rts_v3(-100, 0, 30), mtl_rts_v3(100, 0, 30), MTL_RTBEAM_REACH, 4));
		CHECK((i == -150) || (fabsf(v - was) < 2));
		was = v;
	}

	/* nothing behind the face, for no length, past the reach; near the reach next to nothing; finite on the line */
	CHECK(mtl_rtbeam_add(p, up, mtl_rts_v3(-50, 0, -5), mtl_rts_v3(50, 0, -5), 200, 4) == 0);
	CHECK(mtl_rtbeam_add(p, up, mtl_rts_v3(0, 0, 30), mtl_rts_v3(0, 0, 30), 200, 4) == 0);
	CHECK(mtl_rtbeam_add(p, up, mtl_rts_v3(-50, 0, 200), mtl_rts_v3(50, 0, 200), 200, 4) == 0);
	CHECK(mtl_rtbeam_add(p, up, mtl_rts_v3(-50, 0, 198), mtl_rts_v3(50, 0, 198), 200, 4) < 0.01f);
	CHECK(isfinite(mtl_rtbeam_add(p, up, mtl_rts_v3(-50, 0, 0.001f), mtl_rts_v3(50, 0, 0.001f), 200, 4)));
	CHECK(mtl_rtbeam_add(p, up, mtl_rts_v3(NAN, 0, 30), mtl_rts_v3(50, 0, 30), 200, 4) == 0);
	CHECK(mtl_rtmove_add(p, up, mtl_rts_v3(-50, 0, 30), mtl_rts_v3(50, 0, 30), 200, -4) ==
		mtl_rtbeam_add(p, up, mtl_rts_v3(-50, 0, 30), mtl_rts_v3(50, 0, 30), 200, 4));
	CHECK(mtl_rtmove_return(-4) == 1);

	/* the shadow ray: a light's middle; the nearest place of a laser that the face sees, off its ends */
	{
		const mtl_rts_v3_t o = mtl_rts_v3(-50, 0, 30), e = mtl_rts_v3(50, 0, 30), low = mtl_rts_v3(0, 0, -100), high = mtl_rts_v3(0, 0, 100);
		mtl_rts_v3_t q = mtl_rtmove_at(p, up, o, e, 0);

		CHECK(q.x == -50 && q.y == 0 && q.z == 30);
		q = mtl_rtmove_at(mtl_rts_v3(20, 9, 0), up, o, e, -4);
		CHECK(fabsf(q.x - 20) < 0.01f && q.y == 0 && q.z == 30);
		q = mtl_rtmove_at(mtl_rts_v3(90, 9, 0), up, o, e, -4);
		CHECK(fabsf(q.x - (50 - MTL_RTBEAM_END)) < 0.01f);
		q = mtl_rtmove_at(mtl_rts_v3(-90, 9, 0), up, o, e, -4);
		CHECK(fabsf(q.x + (50 - MTL_RTBEAM_END)) < 0.01f);
		/* a laser whose nearest place stands behind the face: the first one before it; and one shorter than its two ends */
		q = mtl_rtmove_at(mtl_rts_v3(30, 0, 0), mtl_rts_v3(0.6f, 0, 0.8f), low, high, -4);
		CHECK(fabsf(q.z - 22.5f) < 0.01f && q.x == 0);
		q = mtl_rtmove_at(mtl_rts_v3(30, 0, 0), mtl_rts_v3(-0.8f, 0, 0.6f), mtl_rts_v3(0, 0, 90), high, -4);
		CHECK(fabsf(q.z - 95) < 0.01f);
	}
}

int
main(void)
{
	test_age();
	test_curve();
	test_wave();
	test_add();
	test_shot();
	test_beam();
	printf("rm_rtmove_test: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
