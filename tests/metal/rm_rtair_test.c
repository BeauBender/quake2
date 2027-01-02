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
 * TASK426: the arithmetic of the light seen in the air, which its shaders
 * use, src/client/refresh/metal/common/mtl_rtair_math.h. Run by
 * tests/check-ref-metal.sh, with mutants of the header it must fail.
 *
 * =======================================================================
 */

#include <math.h>

#include <stdio.h>

#include "common/mtl_rtair_math.h"

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_rtair_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

static void
settings(void)
{
	CHECK(mtl_rta_sigma(0.0f) == 0.0f);
	CHECK(mtl_rta_sigma(-1.0f) == 0.0f);
	CHECK(mtl_rta_sigma(NAN) == 0.0f);
	CHECK(mtl_rta_sigma(1.0f) == MTL_RTA_SIGMA);
	CHECK(mtl_rta_sigma(INFINITY) == MTL_RTA_DENSITY_MAX * MTL_RTA_SIGMA);
	CHECK(mtl_rta_clamp(NAN, 64.0f, 4096.0f) == 64.0f);
	CHECK(mtl_rta_clamp(1024.0f, 64.0f, 4096.0f) == 1024.0f);
}

/* forward is brightest, back darkest, and over the sphere the air adds nothing of its own */
static void
phase_moves_light_and_makes_none(void)
{
	double sum = 0;
	int i;

	for (i = 0; i < 2000; i++)
	{
		const float c = -1.0f + ((float)i + 0.5f) / 1000.0f;

		CHECK(mtl_rta_phase(c) > mtl_rta_phase(c - 0.001f));
		sum += mtl_rta_phase(c);
	}

	CHECK(fabs(sum / 2000 - 1.0) < 1e-3);
	CHECK(mtl_rta_phase(1.0f) > 3.0f * mtl_rta_phase(0.0f));
}

static void
light_fades_with_distance(void)
{
	static const float stop[3] = { MTL_RTDIR_NOSPOT, MTL_RTDIR_EMITTER, 0.9f };
	int k, d;

	for (k = 0; k < 3; k++)
	{
		const float I = (stop[k] == MTL_RTDIR_EMITTER) ? 90000.0f : 300.0f;   /* both reach 300 units */

		for (d = 2; d < 299; d++)
		{
			const float a = mtl_rta_light(I, (float)d, 1.0f, stop[k]), b = mtl_rta_light(I, (float)d + 1.0f, 1.0f, stop[k]);

			CHECK(isfinite(a) && (a > b) && (b > 0.0f));
		}

		CHECK(mtl_rta_light(I, 301.0f, 1.0f, stop[k]) == 0.0f);
		CHECK(mtl_rta_light(I, NAN, 1.0f, stop[k]) == 0.0f);
	}

	/* nothing behind a lamp's face, nor outside a spotlight's cone; a light entity shines every way */
	CHECK(mtl_rta_light(90000.0f, 50.0f, -0.5f, MTL_RTDIR_EMITTER) == 0.0f);
	CHECK(mtl_rta_light(300.0f, 50.0f, 0.8f, 0.9f) == 0.0f);
	CHECK(mtl_rta_light(300.0f, 50.0f, -1.0f, MTL_RTDIR_NOSPOT) > 0.0f);

	/* a lamp however bright glows no more than MTL_RTA_LAMP allows */
	CHECK(mtl_rta_light(1.0e9f, 1.0f, 1.0f, MTL_RTDIR_EMITTER) <= MTL_RTA_FACE * MTL_RTA_LAMP);

	/* the glow is close about a lamp: at a third of the reach less is left of it than of an entity's haze */
	CHECK(mtl_rta_light(90000.0f, 100.0f, 1.0f, MTL_RTDIR_EMITTER) / mtl_rta_light(90000.0f, 10.0f, 1.0f, MTL_RTDIR_EMITTER) <
			0.6f * mtl_rta_light(300.0f, 100.0f, 1.0f, MTL_RTDIR_NOSPOT) / mtl_rta_light(300.0f, 10.0f, 1.0f, MTL_RTDIR_NOSPOT));
}

/* a thin shaft counts nearly whole, the open sky's light is bounded, and more sun is never less light */
static void
the_open_is_no_fog(void)
{
	float len;

	CHECK(mtl_rta_open(0.0f) == 0.0f);
	CHECK(mtl_rta_open(16.0f) > 0.75f * 16.0f);

	for (len = 1.0f; len < 4096.0f; len += 1.0f)
	{
		CHECK((mtl_rta_open(len) > mtl_rta_open(len - 1.0f)) && (mtl_rta_open(len) < MTL_RTA_OPEN));
	}

	for (len = 0.01f; len < 8.0f; len += 0.01f)
	{
		const float was = (len - 0.01f) * mtl_rta_veil(len - 0.01f), now = len * mtl_rta_veil(len);

		CHECK((now > was) && (now < MTL_RTA_VEIL));
	}
}

/* in a shaft the air before the eye is no veil, a shaft across a room is whole, and there is no edge between the two */
static void
the_eye_in_a_shaft(void)
{
	float t;

	CHECK(mtl_rta_before(0.0f) == 0.0f);
	CHECK(mtl_rta_before(100.0f) < 0.02f);
	CHECK(mtl_rta_before(MTL_RTA_BEFORE) == 0.5f);
	CHECK((mtl_rta_before(600.0f) > 0.9f) && (mtl_rta_before(MTL_RTA_REACH_MAX) <= 1.0f));

	for (t = 1.0f; t < MTL_RTA_REACH_MAX; t += 1.0f)
	{
		const float step = mtl_rta_before(t) - mtl_rta_before(t - 1.0f);

		CHECK((step >= 0.0f) && (step < 0.01f));
	}
}

/* the places lie along the whole ray, in order, each in its own share */
static void
places_along_the_ray(void)
{
	float total = 0.0f;
	unsigned i;

	for (i = 0; i < MTL_RTA_STEPS; i++)
	{
		total += mtl_rta_share(i, 0.5f, 800.0f);
		CHECK(mtl_rta_at(i, 0.999f, 800.0f) < mtl_rta_at(i + 1, 0.0f, 800.0f));
	}

	CHECK(mtl_rta_at(MTL_RTA_STEPS - 1, 0.999f, 800.0f) < 800.0f);
	CHECK(mtl_rta_at(0, 0.0f, 800.0f) == 0.0f);
	CHECK(fabsf(total - 800.0f) < 0.1f);   /* the shares are the whole ray */
}

/* whatever the air's light, what is behind keeps most of itself, and the picture never passes white by it */
static void
never_hides_what_is_behind(void)
{
	float v, was = -1.0f;

	for (v = 0.0f; v < 50.0f; v += 0.05f)
	{
		const float t = mtl_rta_tone(v);

		CHECK((t > was) && (t < 1.0f));
		CHECK(mtl_rta_hide(t) <= MTL_RTA_HIDE);
		was = t;
	}

	CHECK(mtl_rta_tone(0.0f) == 0.0f);
	CHECK(mtl_rta_tone(NAN) == 0.0f);
	CHECK(mtl_rta_hide(0.0f) == 0.0f);

	/* what is kept is a number that the picture's format holds (half floats end at 65504) */
	CHECK((mtl_rta_store(INFINITY) == MTL_RTA_STORE) && (MTL_RTA_STORE < 65504.0f));
	CHECK((mtl_rta_store(NAN) == 0.0f) && (mtl_rta_store(-1.0f) == 0.0f) && (mtl_rta_store(3.5f) == 3.5f));
}

static void
keeps_to_its_side_of_an_edge(void)
{
	CHECK(mtl_rta_near(300.0f, 300.0f) == 1.0f);
	CHECK(mtl_rta_near(300.0f, 310.0f) > 0.9f);
	CHECK(mtl_rta_near(100.0f, 300.0f) < 0.001f);
	CHECK(mtl_rta_near(100.0f, 300.0f) == mtl_rta_near(300.0f, 100.0f));
}

int
main(void)
{
	settings();
	phase_moves_light_and_makes_none();
	light_fades_with_distance();
	the_open_is_no_fog();
	the_eye_in_a_shaft();
	places_along_the_ray();
	never_hides_what_is_behind();
	keeps_to_its_side_of_an_edge();
	printf("rm_rtair_test: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
