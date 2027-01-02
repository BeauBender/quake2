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
 * curve, its unrest and what it gives a face. Run by
 * tests/check-ref-metal.sh.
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
	CHECK(mtl_rtmove_add(at, up, mtl_rts_v3(30, 7, 50), 200, 0) == mtl_rtdir_dlight_add(at, up, mtl_rts_v3(30, 7, 50), 200));
	CHECK(mtl_rtmove_add(at, up, mtl_rts_v3(0, 0, 100), 875, 16) == near);
	CHECK(mtl_rtmove_return(0) == 1 && mtl_rtmove_return(16) == MTL_RTFIRE_RETURN);
}

int
main(void)
{
	test_age();
	test_curve();
	test_wave();
	test_add();
	printf("rm_rtmove_test: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
