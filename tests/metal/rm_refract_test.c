/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * TASK439: the rule that says where behind water or glass a pixel looks,
 * and what the water's depth does to the colour, which the fragment
 * functions of the see-through faces use,
 * src/client/refresh/metal/common/mtl_refract_math.h. Run by
 * tests/check-ref-metal.sh, with mutants of the header it must fail.
 *
 * =======================================================================
 */

#include <math.h>

#include <stdio.h>

#include "common/mtl_refract_math.h"
#include "common/mtl_matrix.h"   /* mtl_mat_invert: the view's matrix back to the world */

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_refract_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

static float
len(mtl_rfr_v3_t v)
{
	return sqrtf(mtl_rfr_dot(v, v));
}

/* the unit direction of a view that meets a floor (normal up) at deg degrees from straight down */
static mtl_rfr_v3_t
view_at(float deg)
{
	const float a = deg * 3.14159265f / 180.0f;

	return mtl_rfr_v3(sinf(a), 0.0f, -cosf(a));
}

static const mtl_rfr_v3_t up = { 0.0f, 0.0f, 1.0f };

static void
the_setting(void)
{
	CHECK(mtl_rfr_on(1, 1.0f) == 1);
	CHECK(mtl_rfr_on(1, 0.0f) == 0);
	CHECK(mtl_rfr_on(0, 1.0f) == 0);   /* Stock and Retro never have it */
	CHECK(mtl_rfr_on(1, NAN) == 0);
	CHECK(mtl_rfr_on(1, INFINITY) == 0);
	CHECK(mtl_rfr_on(1, -1.0f) == 1);
}

static void
straight_down_on_still_water_shifts_nothing(void)
{
	const mtl_rfr_v3_t s = mtl_rfr_shift(view_at(0.0f), up, MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH);
	const mtl_rfr_v3_t g = mtl_rfr_shift(view_at(0.0f), up, MTL_RFR_ETA_GLASS, MTL_RFR_PANE, MTL_RFR_REACH);

	CHECK((s.x == 0.0f) && (s.y == 0.0f) && (s.z == 0.0f));
	CHECK((g.x == 0.0f) && (g.y == 0.0f) && (g.z == 0.0f));
}

/* Snell: the sine of the angle behind the surface is eta times the sine before it, towards the normal */
static void
the_bend_is_snells(void)
{
	float deg;

	for (deg = 5.0f; deg < 90.0f; deg += 5.0f)
	{
		const mtl_rfr_v3_t i = view_at(deg);
		const mtl_rfr_v3_t b = mtl_rfr_bend(i, up, MTL_RFR_ETA_WATER);
		const mtl_rfr_v3_t r = mtl_rfr_v3(i.x + b.x, i.y + b.y, i.z + b.z);

		CHECK(fabsf(len(r) - 1.0f) < 1.0e-4f);
		CHECK(fabsf(r.x - MTL_RFR_ETA_WATER * i.x) < 1.0e-4f);
		CHECK(r.z < i.z);          /* steeper into the water */
		CHECK(r.y == 0.0f);        /* in the plane of the view and the normal */
		CHECK(len(b) > len(mtl_rfr_bend(view_at(deg - 5.0f), up, MTL_RFR_ETA_WATER)));   /* more at a slant */
	}

	/* glass bends more than water */
	CHECK(len(mtl_rfr_bend(view_at(60.0f), up, MTL_RFR_ETA_GLASS)) > len(mtl_rfr_bend(view_at(60.0f), up, MTL_RFR_ETA_WATER)));
}

static void
the_shift_grows_with_the_depth_and_stops_at_its_limit(void)
{
	const mtl_rfr_v3_t i = view_at(50.0f);
	float last = 0.0f, d;

	for (d = 4.0f; d <= MTL_RFR_REACH; d += 4.0f)
	{
		const float l = len(mtl_rfr_shift(i, up, MTL_RFR_ETA_WATER, d, MTL_RFR_REACH));

		CHECK(l > last);
		last = l;
	}

	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_WATER, 4.0f * MTL_RFR_REACH, MTL_RFR_REACH)) == last);
	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_WATER, INFINITY, MTL_RFR_REACH)) == last);
	CHECK(fabsf(last - MTL_RFR_REACH * len(mtl_rfr_bend(i, up, MTL_RFR_ETA_WATER))) < 1.0e-3f);
	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_WATER, 0.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_WATER, -8.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(mtl_rfr_reach(8.0f, 0.0f) == 0.0f);
	CHECK(mtl_rfr_reach(8.0f, 32.0f) == 8.0f);
	CHECK(mtl_rfr_reach(80.0f, 32.0f) == 32.0f);

	/* a pane is the same rule with its thickness for the depth: a little, and the same whatever stands behind it */
	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_GLASS, MTL_RFR_PANE, MTL_RFR_REACH)) > 0.5f);
	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_GLASS, MTL_RFR_PANE, MTL_RFR_REACH)) < MTL_RFR_PANE);
	CHECK(MTL_RFR_PANE < MTL_RFR_REACH);
}

static void
a_place_in_front_of_the_surface_is_never_taken(void)
{
	CHECK(mtl_rfr_take(-8.0f) == 1);            /* the floor of the pool */
	CHECK(mtl_rfr_take(-2.0f * MTL_RFR_EDGE) == 1);
	CHECK(mtl_rfr_take(0.0f) == 0);             /* on the surface: the rim */
	CHECK(mtl_rfr_take(-0.5f * MTL_RFR_EDGE) == 0);
	CHECK(mtl_rfr_take(0.001f) == 0);
	CHECK(mtl_rfr_take(40.0f) == 0);            /* a railing, a monster, the weapon in the hand */
	CHECK(mtl_rfr_take(INFINITY) == 0);
	CHECK(mtl_rfr_take(NAN) == 0);
}

static void
no_number_shifts_nothing(void)
{
	const mtl_rfr_v3_t i = view_at(50.0f);
	const mtl_rfr_v3_t bad = mtl_rfr_v3(NAN, 0.0f, -1.0f), inf = mtl_rfr_v3(INFINITY, 0.0f, -1.0f);

	CHECK(len(mtl_rfr_shift(bad, up, MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(inf, up, MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, bad, MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, mtl_rfr_v3(0.0f, NAN, 1.0f), MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, mtl_rfr_v3(0.0f, 0.0f, NAN), MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, mtl_rfr_v3(-INFINITY, 0.0f, 1.0f), MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, up, NAN, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_WATER, NAN, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, up, MTL_RFR_ETA_WATER, 40.0f, NAN)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, up, 0.0f, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(i, up, -0.75f, 40.0f, MTL_RFR_REACH)) == 0.0f);

	/* a surface that faces away, and light that is all thrown back (from under the water, past 48.6 degrees) */
	CHECK(len(mtl_rfr_shift(i, mtl_rfr_v3(0.0f, 0.0f, -1.0f), MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(view_at(60.0f), up, 1.0f / MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) == 0.0f);
	CHECK(len(mtl_rfr_shift(view_at(30.0f), up, 1.0f / MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) > 0.0f);

	/* the pixel */
	CHECK(mtl_rfr_pixel(100.5f, NAN, 50.0f, 0.5f, 639.5f) == 100.5f);
	CHECK(mtl_rfr_pixel(100.5f, INFINITY, 50.0f, 0.5f, 639.5f) == 100.5f);
	CHECK(mtl_rfr_pixel(100.5f, -INFINITY, 50.0f, 0.5f, 639.5f) == 100.5f);
}

static void
the_pixel_stays_in_the_picture(void)
{
	/* far from the borders: the place itself, at most so far aside */
	CHECK(mtl_rfr_pixel(320.5f, 330.5f, 50.0f, 0.5f, 639.5f) == 330.5f);
	CHECK(mtl_rfr_pixel(320.5f, 310.25f, 50.0f, 0.5f, 639.5f) == 310.25f);
	CHECK(mtl_rfr_pixel(320.5f, 600.0f, 50.0f, 0.5f, 639.5f) == 370.5f);
	CHECK(mtl_rfr_pixel(320.5f, -400.0f, 50.0f, 0.5f, 639.5f) == 270.5f);

	/* at a border, its own row: of the whole target, and of a view that is a part of it */
	CHECK(mtl_rfr_pixel(0.5f, -20.0f, 50.0f, 0.5f, 639.5f) == 0.5f);
	CHECK(mtl_rfr_pixel(639.5f, 660.0f, 50.0f, 0.5f, 639.5f) == 639.5f);
	CHECK(mtl_rfr_pixel(16.5f, -20.0f, 50.0f, 16.5f, 639.5f) == 16.5f);
}

/* one line of n pixels from first on, each of which looks at shift aside of itself (far more than most, either way) */
static void
a_line_keeps_its_order(int first, int n, float most, float shift)
{
	const float lo = (float)first + 0.5f, hi = (float)(first + n) - 0.5f;
	float last = 0.0f, near = 1.0e9f, far = 0.0f;
	int i, inside = 1;

	for (i = 0; i < n; i++)
	{
		const float at = lo + (float)i, to = mtl_rfr_pixel(at, at + shift, most, lo, hi);

		inside = inside && (to >= lo) && (to <= hi);

		if (i)
		{
			near = fminf(near, to - last);
			far = fmaxf(far, to - last);
		}

		last = to;
	}

	/* inside the view; no two neighbours see one place, and nothing is drawn more than one and a half times as wide */
	CHECK(inside);
	CHECK(near > 1.0f / 1.5f);
	CHECK(far < 1.5f);
}

/* the whole bend at all four borders, for every size a view can have: viewsize 40 to 100 of windows from 320 wide, one of them upright */
static void
no_row_is_repeated_at_the_borders(void)
{
	static const int windows[][2] = { { 320, 200 }, { 320, 240 }, { 640, 360 }, { 1280, 720 }, { 5120, 2880 }, { 320, 1280 } };
	unsigned i;
	int size;

	for (i = 0; i < sizeof(windows) / sizeof(windows[0]); i++)
	{
		for (size = 40; size <= 100; size++)
		{
			const int w = windows[i][0] * size / 100, h = windows[i][1] * size / 100;
			const float most = MTL_RFR_SCREEN * (float)h;

			a_line_keeps_its_order((windows[i][0] - w) / 2, w, most, 1.0e6f);
			a_line_keeps_its_order((windows[i][0] - w) / 2, w, most, -1.0e6f);
			a_line_keeps_its_order((windows[i][1] - h) / 2, h, most, 1.0e6f);
			a_line_keeps_its_order((windows[i][1] - h) / 2, h, most, -1.0e6f);
		}
	}
}

static void
the_waters_own_warp(void)
{
	const mtl_rfr_v3_t s = { 1.0f, 0.0f, 0.0f }, t = { 0.0f, -1.0f, 0.0f };
	mtl_rfr_v3_t n;
	float x, lo = 1.0f, hi = -1.0f;

	for (x = 0.0f; x < 512.0f; x += 0.75f)
	{
		const float w = mtl_rfr_wave(x, 3.0f * x, 0.37f * x);

		CHECK((w >= -1.0f) && (w <= 1.0f));
		lo = (w < lo) ? w : lo;
		hi = (w > hi) ? w : hi;
	}

	CHECK((lo < -0.8f) && (hi > 0.8f));

	/* gl1's turbulence, the sine of an eighth of the place plus the time, is the larger part of it */
	CHECK(fabsf(mtl_rfr_wave(8.0f, 0.0f, 0.0f) * (1.0f + MTL_RFR_FINE) - sinf(1.0f) - MTL_RFR_FINE * sinf(8.0f * 0.29f)) < 1.0e-4f);
	CHECK(fabsf(mtl_rfr_wave(16.0f, 4.0f, 2.0f) * (1.0f + MTL_RFR_FINE) - sinf(4.0f) -
		MTL_RFR_FINE * sinf(16.0f * 0.29f + 4.0f * 0.17f - 3.4f)) < 1.0e-4f);
	CHECK(mtl_rfr_wave(8.0f, 0.0f, 0.0f) != mtl_rfr_wave(8.0f, 0.0f, 1.0f));   /* it moves */
	CHECK(mtl_rfr_wave(8.0f, 0.0f, 0.5f) != mtl_rfr_wave(8.0f, 40.0f, 0.5f));  /* and not as one sheet */

	n = mtl_rfr_tilt(up, s, t, 0.0f, 0.0f, MTL_RFR_TILT);
	CHECK((n.x == 0.0f) && (n.y == 0.0f) && (n.z == 1.0f));   /* still water is flat */
	n = mtl_rfr_tilt(up, s, t, 1.0f, -1.0f, 0.0f);
	CHECK((n.x == 0.0f) && (n.y == 0.0f) && (n.z == 1.0f));
	n = mtl_rfr_tilt(up, s, t, NAN, 1.0f, MTL_RFR_TILT);
	CHECK((n.x == 0.0f) && (n.y == 0.0f) && (n.z == 1.0f));
	n = mtl_rfr_tilt(up, s, t, 1.0f, 0.5f, MTL_RFR_TILT);
	CHECK(fabsf(len(n) - 1.0f) < 1.0e-5f);
	CHECK((n.x > 0.0f) && (n.y < 0.0f) && (n.z > 0.95f));
	CHECK(fabsf(n.x / n.z - MTL_RFR_TILT) < 1.0e-5f);
	CHECK(fabsf(n.y / n.z + 0.5f * MTL_RFR_TILT) < 1.0e-5f);

	/* straight down on water that moves does shift, by the tilt */
	CHECK(len(mtl_rfr_shift(view_at(0.0f), n, MTL_RFR_ETA_WATER, 40.0f, MTL_RFR_REACH)) > 0.5f);
}

static void
deep_water_takes_light_and_colour(void)
{
	float d, last = 0.0f;

	CHECK(mtl_rfr_absorb(0.0f) == 0.0f);
	CHECK(mtl_rfr_absorb(-4.0f) == 0.0f);
	CHECK(mtl_rfr_absorb(NAN) == 0.0f);

	for (d = 8.0f; d < 1024.0f; d += 8.0f)
	{
		const float a = mtl_rfr_absorb(d);

		CHECK((a > last) || (a == 1.0f));
		CHECK(a <= 1.0f);
		last = a;
	}

	CHECK(fabsf(mtl_rfr_absorb(MTL_RFR_DEEP) - 0.632f) < 0.001f);
	CHECK(mtl_rfr_absorb(16.0f) < 0.15f);      /* a puddle shows its floor */
	CHECK(mtl_rfr_absorb(4096.0f) > 0.999f);

	/* the share of the water's own colour: less than the face's at the rim, which is clear, more below, never all */
	CHECK(mtl_rfr_alpha(0.33f, 0.0f) == 0.33f * MTL_RFR_CLEAR);
	CHECK(mtl_rfr_alpha(0.66f, 0.0f) == 0.66f * MTL_RFR_CLEAR);
	CHECK(mtl_rfr_alpha(0.66f, 0.0f) < 0.66f);
	CHECK(mtl_rfr_alpha(0.66f, mtl_rfr_absorb(32.0f)) < 0.66f);     /* shallow water shows more of its floor than before */
	CHECK(mtl_rfr_alpha(0.66f, mtl_rfr_absorb(400.0f)) > 0.66f);    /* deep water less */
	CHECK(mtl_rfr_alpha(0.33f, 0.5f) > 0.33f);
	CHECK(mtl_rfr_alpha(0.33f, 0.5f) < mtl_rfr_alpha(0.33f, 0.9f));
	CHECK(fabsf(mtl_rfr_alpha(0.33f, 1.0f) - MTL_RFR_FULL) < 1.0e-6f);
	CHECK(mtl_rfr_alpha(0.33f, 1.0f) < 1.0f);
	CHECK(mtl_rfr_alpha(1.0f, 0.7f) == 1.0f);

	/* and that colour is dark down there, not a holiday pool */
	CHECK(mtl_rfr_dim(0.0f) == 1.0f);
	CHECK(mtl_rfr_dim(0.5f) < 1.0f);
	CHECK(fabsf(mtl_rfr_dim(1.0f) - MTL_RFR_DARK) < 1.0e-6f);
	CHECK(MTL_RFR_DARK < 0.5f);
}

static void
water_mirrors_by_the_angle(void)
{
	float c, last = 2.0f;

	CHECK(fabsf(mtl_rfr_mirror(1.0f) - MTL_RFR_F0) < 1.0e-6f);   /* weak from above: the bottom is seen */
	CHECK(mtl_rfr_mirror(1.0f) < 0.15f);
	CHECK(mtl_rfr_mirror(0.0f) == 1.0f);                        /* full along the surface */
	CHECK(mtl_rfr_mirror(0.1f) > 0.7f);
	CHECK(mtl_rfr_mirror(0.5f) < 0.25f);
	CHECK(mtl_rfr_mirror(0.8f) < 0.14f);

	for (c = 0.0f; c <= 1.0f; c += 0.05f)
	{
		const float m = mtl_rfr_mirror(c);

		CHECK((m >= 0.0f) && (m <= 1.0f));
		CHECK(m < last);
		last = m;
	}

	CHECK(mtl_rfr_mirror(2.0f) == MTL_RFR_F0);
	CHECK(mtl_rfr_mirror(-0.5f) == 1.0f);
	CHECK(mtl_rfr_mirror(NAN) == 0.0f);
}

/* what shines is seen from every angle: the floor of the mirror's share by the light of what is mirrored */
static void
what_shines_is_seen_from_every_angle(void)
{
	float l, last = -1.0f;

	CHECK(mtl_rfr_glint(0.0f, 0.0f) == MTL_RFR_F0);
	CHECK(mtl_rfr_glint(0.0f, MTL_RFR_SHINE_LO) == MTL_RFR_F0);
	CHECK(fabsf(mtl_rfr_glint(0.0f, MTL_RFR_SHINE_HI) - MTL_RFR_SHINE) < 1.0e-6f);
	CHECK(fabsf(mtl_rfr_glint(0.0f, 1.0f) - MTL_RFR_SHINE) < 1.0e-6f);
	CHECK((mtl_rfr_glint(0.0f, 0.3f) > MTL_RFR_F0) && (mtl_rfr_glint(0.0f, 0.3f) < MTL_RFR_SHINE));

	for (l = 0.0f; l <= 1.0f; l += 0.05f)
	{
		CHECK(mtl_rfr_glint(0.0f, l) >= last);
		last = mtl_rfr_glint(0.0f, l);
	}

	/* along the surface the curve is the larger, and no share is over 1 */
	CHECK(mtl_rfr_glint(0.8f, 1.0f) == 0.8f);
	CHECK(mtl_rfr_glint(0.8f, 0.0f) == 0.8f);
	CHECK(mtl_rfr_glint(2.0f, 0.0f) == 1.0f);
	CHECK(mtl_rfr_glint(NAN, 0.0f) == MTL_RFR_F0);
	CHECK(mtl_rfr_glint(0.0f, NAN) == MTL_RFR_F0);

	/* from straight above a lit sign stands in the pool, fainter than the third of the pixel it has today; a dark ceiling veils the bottom less */
	CHECK(mtl_rfr_glint(mtl_rfr_mirror(1.0f), 0.6f) >= 0.2f);
	CHECK(mtl_rfr_glint(mtl_rfr_mirror(1.0f), 0.6f) < 0.33f);
	CHECK(mtl_rfr_glint(mtl_rfr_mirror(1.0f), 0.05f) <= 0.15f);

	CHECK(mtl_rfr_luma(0.0f, 0.0f, 0.0f) == 0.0f);
	CHECK(mtl_rfr_luma(1.0f, 1.0f, 1.0f) > 0.999f);
	CHECK(mtl_rfr_luma(9.0f, 9.0f, 9.0f) == 1.0f);
	CHECK(mtl_rfr_luma(0.0f, 1.0f, 0.0f) > mtl_rfr_luma(1.0f, 0.0f, 0.0f));
	CHECK(mtl_rfr_luma(NAN, 0.0f, 0.0f) == 0.0f);
}

/* where the water is shallow the bend fades to nothing */
static void
the_rim_does_not_tear(void)
{
	float u, last = -1.0f;

	CHECK(mtl_rfr_shallow(0.0f) == 0.0f);
	CHECK(mtl_rfr_shallow(-3.0f) == 0.0f);
	CHECK(mtl_rfr_shallow(MTL_RFR_SHALLOW) == 1.0f);
	CHECK(mtl_rfr_shallow(500.0f) == 1.0f);
	CHECK(mtl_rfr_shallow(NAN) == 0.0f);
	CHECK(fabsf(mtl_rfr_shallow(0.5f * MTL_RFR_SHALLOW) - 0.5f) < 1.0e-6f);
	CHECK(mtl_rfr_shallow(1.0f) < 0.05f);   /* a finger deep: next to no bend */

	for (u = 0.0f; u <= 2.0f * MTL_RFR_SHALLOW; u += 0.5f)
	{
		CHECK(mtl_rfr_shallow(u) >= last);
		last = mtl_rfr_shallow(u);
	}
}

/* the foam of the water's picture keeps what the stock water gives it */
static void
the_foam_stays(void)
{
	CHECK(mtl_rfr_foam(0.0f) == 0.0f);
	CHECK(mtl_rfr_foam(MTL_RFR_FOAM_LO) == 0.0f);
	CHECK(fabsf(mtl_rfr_foam(MTL_RFR_FOAM_HI) - 1.0f) < 1.0e-6f);
	CHECK(mtl_rfr_foam(1.0f) == 1.0f);
	CHECK(fabsf(mtl_rfr_foam(0.5f * (MTL_RFR_FOAM_LO + MTL_RFR_FOAM_HI)) - 0.5f) < 1.0e-6f);
	CHECK(mtl_rfr_foam(NAN) == 0.0f);
}

/* at a slant the water keeps more of its stock share */
static void
the_rim_is_clear_from_above(void)
{
	float c, last = 2.0f;

	CHECK(mtl_rfr_veil(1.0f) == 0.0f);
	CHECK(mtl_rfr_veil(0.0f) == 1.0f);
	CHECK(mtl_rfr_veil(0.5f) == 1.0f);
	CHECK(mtl_rfr_veil(0.9f) < 0.001f);
	CHECK(mtl_rfr_veil(0.87f) < 0.02f);   /* the middle of a view 60 degrees down: the approved look */
	CHECK(fabsf(mtl_rfr_veil(0.7f) - 0.5f) < 1.0e-4f);
	CHECK(mtl_rfr_veil(2.0f) == 0.0f);
	CHECK(mtl_rfr_veil(-0.5f) == 1.0f);
	CHECK(mtl_rfr_veil(NAN) == 0.0f);

	for (c = 0.0f; c <= 1.0f; c += 0.05f)
	{
		CHECK(mtl_rfr_veil(c) <= last);
		last = mtl_rfr_veil(c);
	}

	/* from above: the share and the light that the depth gives; the foam has the stock share at the rim and is not thinner than deep water */
	CHECK(mtl_rfr_share(0.5f, 0.0f, 0.0f, 0.0f) == mtl_rfr_alpha(0.5f, 0.0f));
	CHECK(mtl_rfr_share(0.5f, 1.0f, 0.0f, 0.0f) == mtl_rfr_alpha(0.5f, 1.0f));
	CHECK(mtl_rfr_share(0.5f, 0.0f, 1.0f, 0.0f) == 0.5f);
	CHECK(fabsf(mtl_rfr_share(0.5f, 1.0f, 1.0f, 0.0f) - MTL_RFR_FULL) < 1.0e-6f);
	CHECK(mtl_rfr_light(1.0f, 0.0f, 0.0f) == mtl_rfr_dim(1.0f));
	CHECK(mtl_rfr_light(1.0f, 1.0f, 0.0f) == 1.0f);

	/* at a slant: the stock face, whatever the depth */
	for (c = 0.0f; c <= 1.0f; c += 0.25f)
	{
		CHECK(fabsf(mtl_rfr_share(0.5f, c, 0.0f, 1.0f) - 0.5f) < 1.0e-6f);
		CHECK(fabsf(mtl_rfr_share(0.5f, c, 1.0f, 1.0f) - 0.5f) < 1.0e-6f);
		CHECK(fabsf(mtl_rfr_light(c, 0.0f, 1.0f) - 1.0f) < 1.0e-6f);
	}

	CHECK((mtl_rfr_light(1.0f, 0.0f, 0.5f) > mtl_rfr_dim(1.0f)) && (mtl_rfr_light(1.0f, 0.0f, 0.5f) < 1.0f));
	CHECK((mtl_rfr_share(0.5f, 1.0f, 0.0f, 0.5f) < MTL_RFR_FULL) && (mtl_rfr_share(0.5f, 1.0f, 0.0f, 0.5f) > 0.5f));
}

/* out = a * b, column-major, in double */
static void
mul(const float *a, const float *b, double *out)
{
	int c, r, k;

	for (c = 0; c < 4; c++)
	{
		for (r = 0; r < 4; r++)
		{
			out[c * 4 + r] = 0.0;

			for (k = 0; k < 4; k++)
			{
				out[c * 4 + r] += (double)a[k * 4 + r] * (double)b[c * 4 + k];
			}
		}
	}
}

static int
is_identity(const float *m)
{
	int i;

	for (i = 0; i < 16; i++)
	{
		if (m[i] != ((i % 5 == 0) ? 1.0f : 0.0f))
		{
			return 0;
		}
	}

	return 1;
}

/* the view's matrix back to the world (common/mtl_matrix.h) */
static void
the_views_inverse(void)
{
	/* a frustum (near 4, far 4096), and a turn of 30 degrees about z with a shift: column-major */
	static const float proj[16] = { 1.2f, 0.0f, 0.0f, 0.0f, 0.0f, 1.6f, 0.0f, 0.0f, 0.0f, 0.0f, -1.002f, -1.0f, 0.0f, 0.0f, -8.008f, 0.0f };
	static const float turn[16] = { 0.8660254f, 0.5f, 0.0f, 0.0f, -0.5f, 0.8660254f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
		-420.0f, 700.0f, -150.0f, 1.0f };
	/* rows 0 and 1, and 2 and 3, changed over: its first entry is 0, and it is its own inverse */
	static const float swap[16] = { 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f };
	static const float ident[16] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
	const float p[4] = { 100.0f, 200.0f, -50.0f, 1.0f };
	float m[16], inv[16], bad[16], clip[4], back[4];
	double md[16], one[16];
	int i, c, r;

	mul(proj, turn, md);

	for (i = 0; i < 16; i++)
	{
		m[i] = (float)md[i];
	}

	CHECK(mtl_mat_invert(m, inv) == 1);
	mul(m, inv, one);

	for (i = 0; i < 16; i++)
	{
		CHECK(fabs(one[i] - ((i % 5 == 0) ? 1.0 : 0.0)) < 2.0e-3);
	}

	mul(inv, m, one);

	for (i = 0; i < 16; i++)
	{
		CHECK(fabs(one[i] - ((i % 5 == 0) ? 1.0 : 0.0)) < 2.0e-3);
	}

	/* a place of the world to clip coordinates and back */
	for (r = 0; r < 4; r++)
	{
		clip[r] = 0.0f;

		for (c = 0; c < 4; c++)
		{
			clip[r] += m[c * 4 + r] * p[c];
		}
	}

	for (r = 0; r < 4; r++)
	{
		back[r] = 0.0f;

		for (c = 0; c < 4; c++)
		{
			back[r] += inv[c * 4 + r] * clip[c];
		}
	}

	for (r = 0; r < 3; r++)
	{
		CHECK(fabsf(back[r] / back[3] - p[r]) < 0.05f);
	}

	CHECK(mtl_mat_invert(ident, inv) == 1);
	CHECK(is_identity(inv));
	CHECK(mtl_mat_invert(swap, inv) == 1);

	for (i = 0; i < 16; i++)
	{
		CHECK(inv[i] == swap[i]);
	}

	/* a matrix with no inverse, and one with no number: 0, and the identity */
	for (i = 0; i < 16; i++)
	{
		bad[i] = ((i >= 8) && (i < 12)) ? 0.0f : m[i];
		inv[i] = 7.0f;
	}

	CHECK(mtl_mat_invert(bad, inv) == 0);
	CHECK(is_identity(inv));

	for (i = 0; i < 16; i++)
	{
		bad[i] = m[i];
		inv[i] = 7.0f;
	}

	bad[5] = NAN;
	CHECK(mtl_mat_invert(bad, inv) == 0);
	CHECK(is_identity(inv));
	bad[5] = m[5];
	bad[14] = INFINITY;
	inv[3] = 7.0f;
	CHECK(mtl_mat_invert(bad, inv) == 0);
	CHECK(is_identity(inv));
}

int
main(void)
{
	the_setting();
	straight_down_on_still_water_shifts_nothing();
	the_bend_is_snells();
	the_shift_grows_with_the_depth_and_stops_at_its_limit();
	a_place_in_front_of_the_surface_is_never_taken();
	no_number_shifts_nothing();
	the_pixel_stays_in_the_picture();
	no_row_is_repeated_at_the_borders();
	the_waters_own_warp();
	deep_water_takes_light_and_colour();
	water_mirrors_by_the_angle();
	what_shines_is_seen_from_every_angle();
	the_rim_does_not_tear();
	the_foam_stays();
	the_rim_is_clear_from_above();
	the_views_inverse();
	printf("rm_refract_test: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
