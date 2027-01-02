/*
 * tests/metal/rm_rtglass_test.c -- the glass of a monitor as a mirror in
 * the Ray traced look (TASK450, r_rt_glass): how much the glass gives back
 * by the angle of the view, what the trace writes for a pixel of it and
 * the light of a model in it (common/mtl_rtdir_math.h), and how a pixel of
 * the glass adds what it mirrors to its own colour
 * (common/mtl_gbuf_math.h), which the shaders share. Run by
 * tests/check-ref-metal.sh, which names the two files by -I so that a
 * mutant of each stands in its place. No SDL, no Metal, no game data.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/mtl_shader_math.h"
#include "common/mtl_gbuf_math.h"
#include "common/mtl_rts_math.h"     /* what common/mtl_rtdir_math.h's dynamic lights are written with */
#include "common/mtl_rtdir_math.h"
#include "common/mtl_rtw_math.h"     /* TASK459: mtl_rtw_figure */
#include "common/mtl_burst_math.h"   /* TASK459: mtl_burst_span */

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

static float
t_nan(void)
{
	volatile float z = 0.0f;

	return z / z;
}

/* a twentieth from the front, more at a slant, all of it along the glass, never more than all */
static void
test_part(void)
{
	float last = 0.0f;
	int i;

	CHECK(mtl_rtdir_glass(1.0f, 1.0f) == MTL_RTDIR_GLASS_FRONT);
	CHECK(NEAR(MTL_RTDIR_GLASS_FRONT, 1.0f / 20.0f, 1.0e-6f));
	CHECK(mtl_rtdir_glass(1.5f, 1.0f) == MTL_RTDIR_GLASS_FRONT);

	/* every angle from the front to along the glass, a thousandth of the cosine at a time: never less than before */
	for (i = 1000; i >= 1; i--)
	{
		const float part = mtl_rtdir_glass((float)i / 1000.0f, 1.0f);

		CHECK((part >= last) && (part >= MTL_RTDIR_GLASS_FRONT) && (part <= 1.0f));
		last = part;
	}

	CHECK(mtl_rtdir_glass(0.001f, 1.0f) > 0.99f);
	/* at 45 degrees the glass is nearly what it is from the front; at 70 over three times that; at 80 a third of all */
	CHECK(mtl_rtdir_glass(0.70710678f, 1.0f) < MTL_RTDIR_GLASS_FRONT + 0.005f);
	CHECK(mtl_rtdir_glass(0.34202014f, 1.0f) > 3.0f * MTL_RTDIR_GLASS_FRONT);
	CHECK(mtl_rtdir_glass(0.17364818f, 1.0f) > 1.0f / 3.0f);

	/* the setting: nothing at 0 and below, twice at 2, never more than all */
	CHECK(mtl_rtdir_glass(1.0f, 0.0f) == 0.0f);
	CHECK(mtl_rtdir_glass(1.0f, -1.0f) == 0.0f);
	CHECK(NEAR(mtl_rtdir_glass(1.0f, 2.0f), 0.1f, 1.0e-6f));
	CHECK(mtl_rtdir_glass(1.0f, 50.0f) == 1.0f);
	CHECK(mtl_rtdir_glass(0.1f, 1.0e30f) == 1.0f);

	/* a view from behind, along the glass, and what is no number */
	CHECK(mtl_rtdir_glass(0.0f, 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass(-0.5f, 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass(t_nan(), 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass(1.0f, t_nan()) == 0.0f);
}

/* the mirrored colour: the root of the part times the light, the hue kept, nothing brighter than it is */
static void
test_light(void)
{
	const float front = MTL_RTDIR_GLASS_FRONT;
	int ci, ti, pi;

	/* a white thing from the front: a little over a fifth */
	CHECK(NEAR(mtl_rtdir_glass_light(1.0f, 1.0f, front), sqrtf(front), 1.0e-6f));
	CHECK(mtl_rtdir_glass_light(1.0f, 1.0f, front) > 0.2f);
	CHECK(mtl_rtdir_glass_light(1.0f, 1.0f, front) < 0.25f);
	/* a dim wall keeps more of itself: over half */
	CHECK(NEAR(mtl_rtdir_glass_light(0.16f, 0.16f, front), sqrtf(front * 0.16f), 1.0e-6f));
	CHECK(mtl_rtdir_glass_light(0.16f, 0.16f, front) > 0.5f * 0.16f);
	/* what is darker than the part comes back whole, and no more */
	CHECK(mtl_rtdir_glass_light(0.04f, 0.04f, front) == 0.04f);
	CHECK(mtl_rtdir_glass_light(0.5f, 0.5f, 1.0f) == 0.5f);
	/* the hue: every channel by the top channel's factor */
	CHECK(NEAR(mtl_rtdir_glass_light(0.4f, 0.8f, front), 0.5f * mtl_rtdir_glass_light(0.8f, 0.8f, front), 1.0e-6f));
	/* a lamp above MTL_RTDIR_GLASS_TOP counts as one at it, its hue kept: whatever its size, the same colour */
	CHECK(NEAR(mtl_rtdir_glass_light(4.0f, 4.0f, 1.0f), sqrtf(MTL_RTDIR_GLASS_TOP), 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_glass_light(2.0f, 4.0f, 1.0f), 0.5f * sqrtf(MTL_RTDIR_GLASS_TOP), 1.0e-6f));
	CHECK(mtl_rtdir_glass_light(1.0e30f, 1.0e30f, 1.0f) == mtl_rtdir_glass_light(4.0f, 4.0f, 1.0f));
	CHECK(mtl_rtdir_glass_light(MTL_RTDIR_GLASS_TOP, MTL_RTDIR_GLASS_TOP, MTL_RTDIR_GLASS_TOP) == MTL_RTDIR_GLASS_TOP);

	/* every colour, top and part of a grid: never brighter than the thing, never below 0, more for a larger part */
	for (ci = 0; ci <= 40; ci++)
	{
		for (ti = ci; ti <= 40; ti++)
		{
			float last = 0.0f;

			for (pi = 0; pi <= 20; pi++)
			{
				const float c = (float)ci / 20.0f, top = (float)ti / 20.0f, part = (float)pi / 20.0f;
				const float l = mtl_rtdir_glass_light(c, top, part);

				CHECK((l >= 0.0f) && (l <= c) && (l <= MTL_RTDIR_GLASS_TOP) && (l >= last));
				last = l;
			}
		}
	}

	/* nothing of nothing, and of what is no number */
	CHECK(mtl_rtdir_glass_light(0.0f, 1.0f, 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_light(-1.0f, 1.0f, 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_light(1.0f, 0.0f, 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_light(1.0f, 1.0f, 0.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_light(t_nan(), 1.0f, 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_light(1.0f, t_nan(), 1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_light(1.0f, 1.0f, t_nan()) == 0.0f);
	/* a channel above its top (a caller's slip) is held to the top */
	CHECK(mtl_rtdir_glass_light(0.9f, 0.5f, 1.0f) == 0.5f);
}

/* the glass's pixel: its own colour bit for bit without a mirror, the two as light with one */
static void
test_pixel(void)
{
	const mtl_rgba_t own = { 0.25f, 0.5f, 0.1f, 0.75f }, lit = { 0.25f, 0.5f, 1.0f, 0.75f }, black = { 0.0f, 0.0f, 0.0f, 1.0f };
	mtl_rgba_t none = { 0.0f, 0.0f, 0.0f, 1.0f }, some = { 0.1f, 0.0f, 0.2f, 0.3f }, o;
	int i;

	/* every 8-bit colour of the glass without a mirror's light: the very bits */
	for (i = 0; i <= 255; i++)
	{
		const float a = (float)i / 255.0f;

		CHECK(mtl_gb_glass1(a, 0.0f) == a);
		CHECK(mtl_gb_glass1(a, -1.0f) == a);
		CHECK(mtl_gb_glass1(a, t_nan()) == a);
	}

	o = mtl_gb_glass(own, none);
	CHECK(!memcmp(&o, &own, sizeof(o)));
	none.r = t_nan();
	o = mtl_gb_glass(own, none);
	CHECK(!memcmp(&o, &own, sizeof(o)));

	/* how much of the mirror a pixel of the display lets through: all where it is black, a quarter at half, none where a sign is lit */
	CHECK(mtl_gb_glass_through(0.0f) == 1.0f);
	CHECK(NEAR(mtl_gb_glass_through(0.5f), 0.25f, 1.0e-6f));
	CHECK(mtl_gb_glass_through(1.0f) == 0.0f);
	CHECK(mtl_gb_glass_through(2.0f) == 0.0f);
	CHECK(mtl_gb_glass_through(-1.0f) == 1.0f);
	CHECK(mtl_gb_glass_through(t_nan()) == 1.0f);

	/* with one: the root of the squares, each channel by itself, of what the pixel lets through; the alpha the glass's */
	o = mtl_gb_glass(own, some);
	CHECK(NEAR(o.r, sqrtf(0.25f * 0.25f + 0.025f * 0.025f), 1.0e-6f));
	CHECK(o.g == own.g);
	CHECK(NEAR(o.b, sqrtf(0.1f * 0.1f + 0.05f * 0.05f), 1.0e-6f));
	CHECK(o.a == own.a);

	/* black glass shows all that it mirrors; a sign at its full brightness is the very bits of before */
	o = mtl_gb_glass(black, some);
	CHECK((o.r == some.r) && (o.g == 0.0f) && (o.b == some.b) && (o.a == black.a));
	o = mtl_gb_glass(lit, some);
	CHECK(!memcmp(&o, &lit, sizeof(o)));

	/* black glass shows what it mirrors; a lit display keeps its brightness */
	CHECK(mtl_gb_glass1(0.0f, 0.3f) == 0.3f);
	CHECK(mtl_gb_glass1(0.5f, 0.1f) - 0.5f < 0.01f);
	CHECK(mtl_gb_glass1(1.0f, 0.1f) - 1.0f < 0.01f);
	CHECK(mtl_gb_glass1(0.5f, sqrtf(MTL_RTDIR_GLASS_FRONT)) - 0.5f < 0.05f);
	CHECK(mtl_gb_glass1(0.5f, 0.1f) > 0.5f);

	/* a sign at half with a model at its full brightness behind it: a hundredth and a half brighter, no more */
	o = mtl_gb_glass(own, (mtl_rgba_t){ 0.5f, 0.5f, 0.5f, 1.0f });
	CHECK(o.g - own.g < 0.016f);
}

/* a model in the glass: the traced light and the room's share over the stock light it came with */
static void
test_relit(void)
{
	/* the room's share: three tenths of the stock light's grey, no colour of it */
	CHECK(NEAR(mtl_rtdir_glass_grey(1.0f, 1.0f, 1.0f), MTL_RTDIR_GLASS_ROOM, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_glass_grey(1.0f, 0.0f, 0.0f), 0.3f * MTL_RTDIR_GLASS_ROOM, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_glass_grey(0.0f, 1.0f, 0.0f), 0.59f * MTL_RTDIR_GLASS_ROOM, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_glass_grey(0.0f, 0.0f, 1.0f), 0.11f * MTL_RTDIR_GLASS_ROOM, 1.0e-6f));
	CHECK(MTL_RTDIR_GLASS_ROOM < 0.5f);

	/* the light wanted over the light it has; a model under a lamp is not brighter than white */
	CHECK(NEAR(mtl_rtdir_glass_relit(0.5f, 0.6f, 0.15f), 1.5f, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_glass_relit(0.5f, 7.0f, 1.0f), 2.0f, 1.0e-6f));
	/* a model in the dark stands in the least light, which is a half: the eye finds a figure in a dark pane */
	CHECK(MTL_RTDIR_GLASS_LEAST == 0.5f);
	CHECK(NEAR(mtl_rtdir_glass_relit(0.5f, 0.2f, 0.05f), 2.0f * MTL_RTDIR_GLASS_LEAST, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_glass_relit(0.5f, 0.0f, 0.0f), 2.0f * MTL_RTDIR_GLASS_LEAST, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_glass_relit(0.25f, 0.25f, 0.0f), 4.0f * MTL_RTDIR_GLASS_LEAST, 1.0e-6f));
	/* a stock light near nothing never makes the factor larger than 256 */
	CHECK(mtl_rtdir_glass_relit(1.0e-9f, 1.0f, 0.0f) <= 256.0f);
	/* nothing to go by: the colour as it came */
	CHECK(mtl_rtdir_glass_relit(0.0f, 0.5f, 0.1f) == 1.0f);
	CHECK(mtl_rtdir_glass_relit(-1.0f, 0.5f, 0.1f) == 1.0f);
	CHECK(mtl_rtdir_glass_relit(t_nan(), 0.5f, 0.1f) == 1.0f);
	CHECK(mtl_rtdir_glass_relit(0.5f, t_nan(), 0.1f) == 1.0f);
	CHECK(mtl_rtdir_glass_relit(0.5f, -1.0f, 0.1f) == 1.0f);

	/* a model with a light of its own (white or more) is not lit anew; any other is */
	CHECK(!mtl_rtdir_glass_lit(1.0f, 1.0f, 1.0f));
	CHECK(!mtl_rtdir_glass_lit(2.0f, 1.0f, 1.5f));
	CHECK(mtl_rtdir_glass_lit(0.98f, 1.0f, 1.0f));
	CHECK(mtl_rtdir_glass_lit(1.0f, 1.0f, 0.5f));
	CHECK(mtl_rtdir_glass_lit(0.0f, 0.0f, 0.0f));

	/* TASK459: a model in metal, in a floor and in water: the traced light over the stock light, and no least light of the mirror's own */
	CHECK(NEAR(mtl_rtdir_mirror_relit(0.5f, 0.6f, 0.6f), 1.2f, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_mirror_relit(0.5f, 0.2f, 0.25f), 0.4f, 1.0e-6f));
	/* gl1's floor for a model where no channel is above a tenth; with one above, the others are as they are */
	CHECK(NEAR(mtl_rtdir_mirror_relit(0.5f, 0.02f, 0.05f), 2.0f * MTL_RTDIR_MIRROR_FLOOR, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_mirror_relit(0.5f, 0.02f, 0.3f), 0.04f, 1.0e-6f));
	CHECK(mtl_rtdir_mirror_relit(0.5f, 1.0e9f, 1.0e9f) <= 2.0f * MTL_RTDIR_MIRROR_MOST);
	CHECK(mtl_rtdir_mirror_relit(1.0e-9f, 1.0f, 1.0f) <= 256.0f);
	CHECK(mtl_rtdir_mirror_relit(0.0f, 0.5f, 0.5f) == 1.0f);
	CHECK(mtl_rtdir_mirror_relit(t_nan(), 0.5f, 0.5f) == 1.0f);
	CHECK(mtl_rtdir_mirror_relit(0.5f, t_nan(), 0.5f) == 1.0f);
	CHECK(mtl_rtdir_mirror_relit(0.5f, 0.5f, t_nan()) == 1.0f);
	CHECK(mtl_rtdir_mirror_relit(0.5f, -1.0f, 0.5f) == 1.0f);

	/* the room's share for a model in the water: a fifth of the stock light's grey, less than the glass's */
	CHECK(NEAR(mtl_rtdir_mirror_room(1.0f, 1.0f, 1.0f), MTL_RTDIR_MIRROR_ROOM, 1.0e-6f));
	CHECK(NEAR(mtl_rtdir_mirror_room(0.0f, 1.0f, 0.0f), 0.59f * MTL_RTDIR_MIRROR_ROOM, 1.0e-6f));
	CHECK(MTL_RTDIR_MIRROR_ROOM < MTL_RTDIR_GLASS_ROOM);

	/* the light of a model's six sides: all of the side a face looks along, none of the side behind, 1 together whatever the direction */
	CHECK(mtl_relit_side(0u, 1.0f, 0.0f, 0.0f) == 1.0f);
	CHECK(mtl_relit_side(1u, 1.0f, 0.0f, 0.0f) == 0.0f);
	CHECK(mtl_relit_side(3u, 0.0f, -1.0f, 0.0f) == 1.0f);
	CHECK(mtl_relit_side(4u, 0.0f, 0.0f, 1.0f) == 1.0f);
	CHECK(mtl_relit_side(5u, 0.0f, 0.0f, -1.0f) == 1.0f);

	for (int i = 0; i < 64; i++)
	{
		const float az = 0.41f * (float)i, el = 0.23f * (float)i - 1.5f;
		const float x = cosf(az) * cosf(el), y = sinf(az) * cosf(el), z = sinf(el);
		float sum = 0.0f;
		unsigned a;

		for (a = 0; a < MTL_RELIT_SIDES; a++)
		{
			sum += mtl_relit_side(a, x, y, z);
		}

		CHECK(NEAR(sum, 1.0f, 1.0e-5f));
	}

	/* the table of the models' light: a model past its count, or a table of another frame, has none */
	CHECK(mtl_relit_at(7u, 3u, 7u, 2u) == MTL_RELIT_HEAD + 2u * MTL_RELIT_STRIDE);
	CHECK(mtl_relit_at(7u, 3u, 7u, 3u) == 0u);
	CHECK(mtl_relit_at(6u, 3u, 7u, 0u) == 0u);
	CHECK(MTL_RELIT_LIGHT + 3u * MTL_RELIT_SIDES == MTL_RELIT_DONE);
	CHECK(MTL_RELIT_DONE < MTL_RELIT_STRIDE);

	/* TASK459: the stretch of a mirror's ray in a burst: through it, cut at the ray's end, from the start when inside, else none */
	CHECK(NEAR(mtl_burst_span(1.0f, -3.0f, 8.0f, 9.0f).t0, 2.0f, 1.0e-5f));
	CHECK(NEAR(mtl_burst_span(1.0f, -3.0f, 8.0f, 9.0f).t1, 4.0f, 1.0e-5f));
	CHECK(mtl_burst_span(1.0f, -3.0f, 8.0f, 3.0f).t1 == 3.0f);
	CHECK(mtl_burst_span(1.0f, -3.0f, 8.0f, 1.5f).t1 == 0.0f);
	CHECK(mtl_burst_span(1.0f, -3.0f, 8.0f, 1.5f).t0 == 0.0f);
	CHECK(mtl_burst_span(1.0f, 0.0f, -1.0f, 9.0f).t0 == 0.0f);
	CHECK(NEAR(mtl_burst_span(1.0f, 0.0f, -1.0f, 9.0f).t1, 1.0f, 1.0e-5f));
	CHECK(mtl_burst_span(1.0f, 3.0f, 8.0f, 9.0f).t1 == 0.0f);
	CHECK(mtl_burst_span(1.0f, -3.0f, 12.0f, 9.0f).t1 == 0.0f);
	CHECK(mtl_burst_span(0.0f, -3.0f, 8.0f, 9.0f).t1 == 0.0f);
	CHECK(mtl_burst_span(1.0f, -3.0f, 8.0f, 0.0f).t1 == 0.0f);
	CHECK(mtl_burst_span(t_nan(), -3.0f, 8.0f, 9.0f).t1 == 0.0f);
	CHECK(mtl_burst_span(1.0f, -3.0f, 8.0f, t_nan()).t1 == 0.0f);
	CHECK((MTL_BURST_MIRROR_STEPS >= 4) && (MTL_BURST_MIRROR_STEPS <= MTL_BURST_STEPS_FAR));

	/* TASK459: a figure in moving water is mirrored with a part of the ripple's tilt, and with none in still water */
	CHECK(NEAR(mtl_rtw_figure(0.08f), 0.08f * MTL_RTW_FIGURE, 1.0e-7f));
	CHECK((MTL_RTW_FIGURE > 0.0f) && (MTL_RTW_FIGURE <= 0.5f));
	CHECK(mtl_rtw_figure(0.0f) == 0.0f);
	CHECK(mtl_rtw_figure(-1.0f) == 0.0f);
	CHECK(mtl_rtw_figure(t_nan()) == 0.0f);

	/* TASK459, the second round: a burst's fire in moving water (mtl_rtw_fine's words) */
	{
		const mtl_rtw_v3_t up = mtl_rtw_v3(0.0f, 0.0f, 1.0f), fwd = mtl_rtw_v3(1.0f, 0.0f, 0.0f);
		const mtl_rtw_axes_t ax = mtl_rtw_axes(up);
		const mtl_rtw_v3_t plain = mtl_rtw_normal(up, ax, 0.3f, -0.6f, 0.08f);
		const mtl_rtw_v3_t same = mtl_rtw_fire_normal(up, ax, 0.3f, -0.6f, 0.0f, 0.0f, fwd, 0.0f, 0.08f, MTL_RTW_FIRE_FINE, MTL_RTW_FIRE_SPREAD);
		const mtl_rtw_v3_t lean = mtl_rtw_fire_normal(up, ax, 0.0f, 0.0f, 0.0f, 0.0f, fwd, 1.0f, 0.08f, MTL_RTW_FIRE_FINE, MTL_RTW_FIRE_SPREAD);
		const mtl_rtw_v3_t fine = mtl_rtw_fire_normal(up, ax, 0.0f, 0.0f, 1.0f, 0.0f, fwd, 0.0f, 0.08f, MTL_RTW_FIRE_FINE, 0.0f);
		const mtl_rtw_v3_t still = mtl_rtw_fire_normal(up, ax, 0.3f, -0.6f, 1.0f, 1.0f, fwd, 1.0f, 0.0f, MTL_RTW_FIRE_FINE, MTL_RTW_FIRE_SPREAD);
		const mtl_rgba_t keep = mtl_rtw_carry(0.8f, 0.4f, 0.2f, 0.66f), more = mtl_rtw_carry(2.0f, 1.0f, 0.5f, 0.25f);
		const mtl_rgba_t most = mtl_rtw_carry(4.0f, 2.0f, 1.0f, 0.5f), none = mtl_rtw_carry(4.0f, 2.0f, 1.0f, 0.0f);
		float sum = 0.0f;
		int k;

		/* the finer ripple: three waves at the warp's clock, the tilt along t out of step, nothing for no number */
		CHECK(NEAR(mtl_rtw_fine(0.0f, 0.0f, 1.0f).s, 0.4f * sinf(-1.7f) + 0.33f * sinf(2.16f) + 0.27f * sinf(-2.87f), 1.0e-5f));
		CHECK(NEAR(mtl_rtw_fine(0.0f, 0.0f, 1.0f).t, 0.4f * sinf(-0.4f) + 0.33f * sinf(4.26f) + 0.27f * sinf(-2.17f), 1.0e-5f));
		CHECK(NEAR(mtl_rtw_fine(10.0f, 0.0f, 0.0f).s, 0.4f * sinf(1.7f) + 0.33f * sinf(4.9f) + 0.27f * sinf(-6.1f), 1.0e-5f));
		CHECK(NEAR(mtl_rtw_fine(0.0f, 10.0f, 0.0f).s, 0.4f * sinf(2.9f) + 0.33f * sinf(-3.1f) + 0.27f * sinf(8.3f), 1.0e-5f));
		CHECK(mtl_rtw_fine(t_nan(), 0.0f, 0.0f).s == 0.0f);
		CHECK(mtl_rtw_fine(0.0f, t_nan(), 0.0f).t == 0.0f);
		CHECK(mtl_rtw_fine(0.0f, 0.0f, t_nan()).t == 0.0f);

		/* the directions of a pixel: each part of the spread once, the grain within the part */
		CHECK(NEAR(mtl_rtw_fire_tilt(0, 4, 0.0f), -1.0f, 1.0e-6f));
		CHECK(NEAR(mtl_rtw_fire_tilt(1, 4, 0.5f), -0.25f, 1.0e-6f));
		CHECK(NEAR(mtl_rtw_fire_tilt(3, 4, 1.0f), 1.0f, 1.0e-6f));
		CHECK(mtl_rtw_fire_tilt(4, 4, 0.5f) == 0.0f);
		CHECK(mtl_rtw_fire_tilt(-1, 4, 0.5f) == 0.0f);
		CHECK(mtl_rtw_fire_tilt(0, 0, 0.5f) == 0.0f);
		CHECK(mtl_rtw_fire_tilt(1, 4, t_nan()) == 0.0f);
		CHECK(mtl_rtw_fire_tilt(1, 4, 1.5f) == 0.0f);

		/* a streak ends softly: the ends count nothing, and the whole spread counts as one direction */
		CHECK(NEAR(mtl_rtw_fire_soft(0.0f), 1.5f, 1.0e-6f));
		CHECK(mtl_rtw_fire_soft(1.0f) == 0.0f);
		CHECK(mtl_rtw_fire_soft(-1.0f) == 0.0f);
		CHECK(mtl_rtw_fire_soft(3.0f) == 0.0f);
		CHECK(mtl_rtw_fire_soft(t_nan()) == 0.0f);

		for (k = 0; k < 64; k++)
		{
			sum += mtl_rtw_fire_soft(mtl_rtw_fire_tilt(k, 64, 0.5f)) / 64.0f;
		}

		CHECK(NEAR(sum, 1.0f, 1.0e-3f));

		/* as bright as the ripple's angle makes it: 1 from above, the most along the surface */
		CHECK(mtl_rtw_fire_share(1.0f) == 1.0f);
		CHECK(mtl_rtw_fire_share(2.0f) == 1.0f);
		CHECK(NEAR(mtl_rtw_fire_share(0.0f), MTL_RTW_FIRE_MOST, 1.0e-6f));
		CHECK(NEAR(mtl_rtw_fire_share(0.5f), 1.0f + (MTL_RTW_FIRE_MOST - 1.0f) / 8.0f, 1.0e-6f));
		CHECK(mtl_rtw_fire_share(0.2f) > mtl_rtw_fire_share(0.4f));
		CHECK(mtl_rtw_fire_share(-0.5f) == MTL_RTW_FIRE_MOST);
		CHECK(mtl_rtw_fire_share(t_nan()) == 1.0f);

		/* the normal: the warp's own with no finer ripple and no spread, and each of the two tilts it */
		CHECK(NEAR(same.x, plain.x, 1.0e-6f) && NEAR(same.y, plain.y, 1.0e-6f) && NEAR(same.z, plain.z, 1.0e-6f));
		CHECK(NEAR(lean.x, 0.08f * MTL_RTW_FIRE_SPREAD / sqrtf(1.0f + 0.0064f * MTL_RTW_FIRE_SPREAD * MTL_RTW_FIRE_SPREAD), 1.0e-5f));
		CHECK(NEAR(fine.x, 0.08f * MTL_RTW_FIRE_FINE / sqrtf(1.0f + 0.0064f * MTL_RTW_FIRE_FINE * MTL_RTW_FIRE_FINE), 1.0e-5f));
		CHECK((still.x == 0.0f) && (still.y == 0.0f) && (still.z == 1.0f));
		CHECK((MTL_RTW_FIRE_RAYS >= 2) && (MTL_RTW_FIRE_RAYS * MTL_RTW_FIRE_STEPS <= 2 * MTL_BURST_MIRROR_STEPS));

		/* a frame with a burst in it stores its reflections at a part of themselves, and the class says so */
		CHECK(mtl_rtw_stored(MTL_RTW_CLASS_WATER | MTL_RTW_LIT) == 1.0f);
		CHECK(mtl_rtw_stored(MTL_RTW_CLASS_WATER | MTL_RTW_LIT | MTL_RTW_CLASS_FIRE) == MTL_RTW_FIRE_MOST);
		CHECK(NEAR(mtl_rtw_store(0.5f) * mtl_rtw_stored(MTL_RTW_CLASS_FIRE), 1.0f, 1.0e-6f));
		CHECK(NEAR(mtl_rtw_store(8.0f), 0.125f, 1.0e-7f));
		CHECK(mtl_rtw_store(t_nan()) == 1.0f / MTL_RTW_FIRE_MOST);
		CHECK(mtl_rtw_class(1, 1, MTL_RTW_LIT | MTL_RTW_CLASS_FIRE) == (MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS | MTL_RTW_LIT | MTL_RTW_CLASS_FIRE));
		CHECK(mtl_rtw_class(1, 0, MTL_RTW_LIT) == (MTL_RTW_CLASS_WATER | MTL_RTW_LIT));
		CHECK(mtl_rtw_class(0, 0, MTL_RTW_LIT | MTL_RTW_CLASS_FIRE) == 0u);

		/* the face's light that the blend can lay down: as it is where the alpha carries it, else the alpha rises, and the hue stays */
		CHECK((keep.r == 0.8f) && (keep.g == 0.4f) && (keep.b == 0.2f) && (keep.a == 0.66f));
		CHECK(NEAR(more.a, 0.5f, 1.0e-6f));
		CHECK(NEAR(more.r * more.a, 2.0f * 0.25f, 1.0e-6f) && NEAR(more.g * more.a, 1.0f * 0.25f, 1.0e-6f));
		CHECK(NEAR(most.a, 1.0f, 1.0e-6f) && NEAR(most.r, 1.0f, 1.0e-6f));
		CHECK(NEAR(most.g, 0.5f, 1.0e-6f));
		CHECK((none.r == 4.0f) && (none.a == 0.0f));
		CHECK(mtl_rtw_carry(t_nan(), 0.5f, 0.5f, 0.5f).a == 0.5f);
	}

	/* a wall in the glass is drawn twice as bright as its file, and the light is traced a little before the model */
	CHECK(MTL_RTDIR_GLASS_WALL == 2.0f);
	CHECK((MTL_RTDIR_GLASS_BEFORE >= 4.0f) && (MTL_RTDIR_GLASS_BEFORE <= 16.0f));
}

/* the part of a model in the glass: MTL_RTDIR_GLASS_MODEL times the room's, never more than all */
static void
test_model(void)
{
	CHECK(MTL_RTDIR_GLASS_MODEL == 20.0f);
	CHECK(NEAR(mtl_rtdir_glass_model(0.01f), 0.2f, 1.0e-6f));
	CHECK(mtl_rtdir_glass_model(0.5f) == 1.0f);
	CHECK(mtl_rtdir_glass_model(1.0f) == 1.0f);
	CHECK(mtl_rtdir_glass_model(0.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_model(-1.0f) == 0.0f);
	CHECK(mtl_rtdir_glass_model(t_nan()) == 0.0f);
	/* at the setting 1 a model comes back whole from the front, and the room at a twentieth */
	CHECK(mtl_rtdir_glass_model(mtl_rtdir_glass(1.0f, 1.0f)) == 1.0f);
	CHECK(mtl_rtdir_glass_light(0.3f, 0.3f, mtl_rtdir_glass_model(mtl_rtdir_glass(1.0f, 1.0f))) == 0.3f);
	CHECK(mtl_rtdir_glass_light(0.3f, 0.3f, mtl_rtdir_glass(1.0f, 1.0f)) < 0.15f);
}

/* a shot glass: a crack mirrors nothing, the dead spot a part, and a mark that fades gives the mirror back */
static void
test_broken(void)
{
	const mtl_rgba_t crack = { 0.078f, 0.078f, 0.085f, 1.0f }, fig = { 0.6f, 0.5f, 0.4f, 1.0f };
	mtl_rgba_t o, l;
	float d, c, last = 0.0f;
	int i;

	CHECK(mtl_gb_glass_broken(0.0f, 0.0f) == 0.0f);
	CHECK(mtl_gb_glass_broken(0.0f, 1.0f) == 1.0f);   /* a crack cuts the mirror's picture */
	CHECK(NEAR(mtl_gb_glass_broken(1.0f, 0.0f), 1.0f - MTL_GB_GLASS_DEAD, 1.0e-6f));   /* the dead spot mirrors less, not nothing */
	CHECK((MTL_GB_GLASS_DEAD > 0.1f) && (MTL_GB_GLASS_DEAD < 0.6f));
	CHECK(mtl_gb_glass_broken(1.0f, 1.0f) == 1.0f);
	CHECK((mtl_gb_glass_broken(-3.0f, -1.0f) == 0.0f) && (mtl_gb_glass_broken(9.0f, 9.0f) == 1.0f));
	CHECK(mtl_gb_glass_broken(nanf(""), nanf("")) == 0.0f);

	for (i = 0; i <= 100; i++)
	{
		d = (float)i / 100.0f;

		for (c = 0.0f; c <= 1.0f; c += 0.125f)
		{
			const float b = mtl_gb_glass_broken(d, c);

			CHECK((b >= c) && (b >= d * (1.0f - MTL_GB_GLASS_DEAD) - 1.0e-6f) && (b <= 1.0f));
		}

		CHECK(mtl_gb_glass_broken(d, 0.0f) >= last);
		last = mtl_gb_glass_broken(d, 0.0f);
	}

	/* what is left: whole glass keeps its 1 to the bit, a mark that is not there changes nothing, two marks multiply */
	CHECK(mtl_gb_glass_whole(1.0f, 0.0f, 1.0f) == 1.0f);
	CHECK(mtl_gb_glass_whole(1.0f, 1.0f, 0.0f) == 1.0f);
	CHECK(mtl_gb_glass_whole(1.0f, 1.0f, 1.0f) == 0.0f);
	CHECK(NEAR(mtl_gb_glass_whole(1.0f, 0.7f, 0.5f), 0.65f, 1.0e-6f));
	CHECK(NEAR(mtl_gb_glass_whole(mtl_gb_glass_whole(1.0f, 0.5f, 1.0f), 0.5f, 1.0f), 0.25f, 1.0e-6f));
	CHECK(mtl_gb_glass_whole(0.25f, 0.0f, 0.0f) == 0.25f);   /* as the glass's pass reads it */
	CHECK((mtl_gb_glass_whole(7.0f, 0.0f, 0.0f) == 1.0f) && (mtl_gb_glass_whole(-7.0f, 0.0f, 0.0f) == 0.0f));
	CHECK(mtl_gb_glass_whole(nanf(""), nanf(""), nanf("")) == 1.0f);

	for (i = 0; i <= 64; i++)
	{
		const float had = (float)i / 64.0f;

		CHECK((mtl_gb_glass_whole(had, 0.3f, 0.8f) <= had) && (mtl_gb_glass_whole(had, 0.3f, 0.8f) >= 0.0f));
	}

	/* a figure over a crack: the crack is the very bits of before, since nothing of the mirror is left there */
	l.r = fig.r * mtl_gb_glass_whole(1.0f, mtl_gb_glass_broken(0.0f, 1.0f), 1.0f);
	l.g = fig.g * mtl_gb_glass_whole(1.0f, mtl_gb_glass_broken(0.0f, 1.0f), 1.0f);
	l.b = fig.b * mtl_gb_glass_whole(1.0f, mtl_gb_glass_broken(0.0f, 1.0f), 1.0f);
	l.a = 1.0f;
	o = mtl_gb_glass(crack, l);
	CHECK(!memcmp(&o, &crack, sizeof(o)));

	/* and in the dead spot the figure is there, weaker than on whole glass */
	l.r = fig.r * mtl_gb_glass_whole(1.0f, mtl_gb_glass_broken(1.0f, 0.0f), 1.0f);
	CHECK((l.r > 0.0f) && (l.r < 0.5f * fig.r));
}

/*
 * TASK462 (r_rt_windows): a window's pane as a mirror. What the eye's ray does at a face, the pane's part by the
 * angle (Schlick's rule at each of its two faces), what the dirt of the face's own picture leaves of it, the two
 * lights added as light adds, and the class's bit.
 */
static void
test_window(void)
{
	const float c80 = 0.17364818f, c60 = 0.5f, c45 = 0.70710678f;
	float last = 0.0f;
	int i;

	/* the eye's ray: a see-through face of the map that the table knows is the pixel's mirror, and nothing else is */
	CHECK(mtl_rtw_eye_step_at(MTL_GB_MAT_TRANS, MTL_RTW_SF_TRANS | MTL_RTW_SF_GLASS) == MTL_RTW_EYE_GLASS);
	CHECK(mtl_rtw_eye_step_at(MTL_GB_MAT_TRANS, MTL_RTW_SF_TRANS) == MTL_RTW_EYE_PASS);
	CHECK(mtl_rtw_eye_step_at(MTL_GB_MAT_WATER, MTL_RTW_SF_WARP | MTL_RTW_SF_GLASS) == MTL_RTW_EYE_WATER);
	CHECK(mtl_rtw_eye_step_at(MTL_RTW_MAT_ALIAS, MTL_RTW_SF_GLASS) == MTL_RTW_EYE_PASS);
	CHECK(mtl_rtw_eye_step_at(MTL_GB_MAT_WORLD, MTL_RTW_SF_GLASS) == MTL_RTW_EYE_STOP);
	CHECK(mtl_rtw_eye_step_at(MTL_GB_MAT_SKY, MTL_RTW_SF_GLASS) == MTL_RTW_EYE_STOP);

	for (i = 0; i < 8; i++)
	{
		const unsigned mat = (unsigned)i;

		/* without the table's word every face is what it was */
		CHECK(mtl_rtw_eye_step_at(mat, 0u) == mtl_rtw_eye_step(mat));
		CHECK(mtl_rtw_eye_step_at(mat, MTL_RTW_SF_WARP | MTL_RTW_SF_FLOW | MTL_RTW_SF_TRANS | MTL_RTW_SF_SKY) == mtl_rtw_eye_step(mat));
	}

	/* the shading record carries the word, and the other flags are what they were */
	CHECK(mtl_rtw_shade_flags(mtl_rtw_shade_pack(5u, 2u, MTL_RTW_SF_TRANS | MTL_RTW_SF_GLASS)) == (MTL_RTW_SF_TRANS | MTL_RTW_SF_GLASS));
	CHECK((MTL_RTW_SF_GLASS & (MTL_RTW_SF_WARP | MTL_RTW_SF_FLOW | MTL_RTW_SF_TRANS | MTL_RTW_SF_SKY)) == 0u);

	/* one face from the front, and the pane: a twentieth from the front, at least half at 80 degrees, all along the glass */
	CHECK(NEAR(mtl_rtw_glass_face(1.0f), MTL_RTW_GLASS_FACE, 1.0e-7f));
	CHECK(NEAR(mtl_rtw_glass_part(1.0f), 1.0f / 20.0f, 1.0e-6f));
	CHECK(mtl_rtw_glass_part(1.5f) == mtl_rtw_glass_part(1.0f));
	CHECK(mtl_rtw_glass_part(c80) >= 0.5f);
	CHECK(NEAR(mtl_rtw_glass_part(c80), 0.5725f, 0.001f));
	CHECK(NEAR(mtl_rtw_glass_part(c60), 0.1062f, 0.001f));
	CHECK(mtl_rtw_glass_part(c45) < 0.06f);
	CHECK(mtl_rtw_glass_part(0.0f) == 1.0f);
	CHECK(mtl_rtw_glass_part(-0.5f) == 1.0f);
	CHECK(mtl_rtw_glass_part(t_nan()) == 0.0f);
	CHECK(NEAR(mtl_rtw_glass_face(c60), MTL_RTW_GLASS_FACE + (1.0f - MTL_RTW_GLASS_FACE) / 32.0f, 1.0e-6f));

	for (i = 0; i <= 90; i++)
	{
		const float part = mtl_rtw_glass_part(cosf((float)(90 - i) * 0.017453293f));

		/* from along the glass to the front: never more, never above all, never under the front's */
		CHECK((i == 0) || (part <= last));
		CHECK((part <= 1.0f) && (part >= 1.0f / 20.0f - 1.0e-6f));
		last = part;
	}

	/* the dirt: a texel as light as the picture's mean leaves the mirror whole, one far from it takes the most, no more */
	CHECK(mtl_rtw_glass_clean(0.3f, 0.3f) == 1.0f);
	CHECK(NEAR(mtl_rtw_glass_clean(0.3f + 0.5f * MTL_RTW_GLASS_STREAK, 0.3f), 1.0f - 0.5f * MTL_RTW_GLASS_DIRT, 1.0e-5f));
	CHECK(NEAR(mtl_rtw_glass_clean(0.3f - 0.5f * MTL_RTW_GLASS_STREAK, 0.3f), 1.0f - 0.5f * MTL_RTW_GLASS_DIRT, 1.0e-5f));
	CHECK(NEAR(mtl_rtw_glass_clean(1.0f, 0.0f), 1.0f - MTL_RTW_GLASS_DIRT, 1.0e-6f));
	CHECK(NEAR(mtl_rtw_glass_clean(0.0f, 1.0f), 1.0f - MTL_RTW_GLASS_DIRT, 1.0e-6f));
	CHECK(mtl_rtw_glass_clean(t_nan(), 0.3f) == 1.0f);
	CHECK(mtl_rtw_glass_clean(0.3f, t_nan()) == 1.0f);
	CHECK((MTL_RTW_GLASS_DIRT > 0.2f) && (MTL_RTW_GLASS_DIRT <= 0.6f));

	/* the part is light: the mirror's number is times its root, less by the dirt; what is behind is times the root of the rest */
	CHECK(NEAR(mtl_rtw_glass_mirror(mtl_rtw_glass_part(1.0f), 1.0f), sqrtf(1.0f / 20.0f), 1.0e-6f));
	CHECK(mtl_rtw_glass_mirror(mtl_rtw_glass_part(c80), 1.0f) * mtl_rtw_glass_mirror(mtl_rtw_glass_part(c80), 1.0f) >= 0.5f);
	CHECK(NEAR(mtl_rtw_glass_mirror(0.25f, 0.5f), 0.25f, 1.0e-6f));
	CHECK(mtl_rtw_glass_mirror(1.0f, 1.0f) == 1.0f);
	CHECK(mtl_rtw_glass_mirror(4.0f, 3.0f) == 1.0f);
	CHECK(mtl_rtw_glass_mirror(0.0f, 1.0f) == 0.0f);
	CHECK(mtl_rtw_glass_mirror(0.5f, 0.0f) == 0.0f);
	CHECK(mtl_rtw_glass_mirror(t_nan(), 1.0f) == 0.0f);
	CHECK(mtl_rtw_glass_mirror(0.5f, t_nan()) == 0.0f);
	CHECK(NEAR(mtl_rtw_glass_through(mtl_rtw_glass_part(1.0f)), sqrtf(0.95f), 1.0e-6f));
	CHECK(mtl_rtw_glass_through(mtl_rtw_glass_part(1.0f)) >= 0.95f);
	CHECK(NEAR(mtl_rtw_glass_through(0.75f), 0.5f, 1.0e-6f));
	CHECK(mtl_rtw_glass_through(1.0f) == 0.0f);
	CHECK(mtl_rtw_glass_through(2.0f) == 0.0f);
	CHECK(mtl_rtw_glass_through(0.0f) == 1.0f);
	CHECK(mtl_rtw_glass_through(t_nan()) == 1.0f);

	/* the mix for the stock blend: keep times the face over what is behind it, plus add times the mirror */
	{
		const float behind[3] = { 0.0f, 0.35f, 1.0f }, alpha[3] = { 0.33f, 0.66f, 1.0f }, keeps[4] = { 0.975f, 0.65f, 0.0f, 1.0f },
			adds[3] = { 0.22f, 0.76f, 1.0f };
		mtl_rgba_t face, got;
		int a, b, k, w;

		face.r = 0.41f;
		face.g = 0.37f;
		face.b = 0.3f;

		for (a = 0; a < 3; a++)
		{
			for (b = 0; b < 3; b++)
			{
				for (k = 0; k < 4; k++)
				{
					for (w = 0; w < 3; w++)
					{
						const float through_r = face.r * alpha[a] + behind[b] * (1.0f - alpha[a]);
						const float through_b = face.b * alpha[a] + behind[b] * (1.0f - alpha[a]);

						face.a = alpha[a];
						got = mtl_rtw_glass_mix(face, 0.9f, 0.5f, 0.1f, keeps[k], adds[w]);
						CHECK(NEAR(got.r * got.a + behind[b] * (1.0f - got.a), through_r * keeps[k] + 0.9f * adds[w], 2.0e-6f));
						CHECK(NEAR(got.b * got.a + behind[b] * (1.0f - got.a), through_b * keeps[k] + 0.1f * adds[w], 2.0e-6f));
						/* what is behind fades by keep, whatever the mirror shows */
						CHECK(NEAR(1.0f - got.a, (1.0f - alpha[a]) * keeps[k], 1.0e-6f));
					}
				}
			}
		}

		/* no mirror, and what is no number, is the face bit for bit */
		face.a = 0.33f;
		got = mtl_rtw_glass_mix(face, 0.9f, 0.5f, 0.1f, 0.9f, 0.0f);
		CHECK((got.r == face.r) && (got.g == face.g) && (got.b == face.b) && (got.a == face.a));
		got = mtl_rtw_glass_mix(face, 0.9f, 0.5f, 0.1f, 0.9f, -1.0f);
		CHECK((got.r == face.r) && (got.a == face.a));
		got = mtl_rtw_glass_mix(face, 0.9f, 0.5f, 0.1f, 0.9f, t_nan());
		CHECK((got.r == face.r) && (got.a == face.a));
		got = mtl_rtw_glass_mix(face, 0.9f, 0.5f, 0.1f, t_nan(), 0.5f);
		CHECK((got.r == face.r) && (got.a == face.a));
		got = mtl_rtw_glass_mix(face, 0.9f, t_nan(), 0.1f, 0.9f, 0.5f);
		CHECK((got.r == face.r) && (got.g == face.g) && (got.a == face.a));
		/* the green of the mirror is the green's own */
		got = mtl_rtw_glass_mix(face, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
		CHECK(NEAR(got.g, 1.0f, 1.0e-6f) && NEAR(got.r, 0.0f, 1.0e-6f) && NEAR(got.a, 1.0f, 1.0e-6f));
		/* keep above 1 adds no light to what is behind */
		got = mtl_rtw_glass_mix(face, 0.5f, 0.5f, 0.5f, 7.0f, 0.5f);
		CHECK(NEAR(1.0f - got.a, 1.0f - face.a, 1.0e-6f));
		/* a monster behind the glass from the front: the difference of two places behind it falls by 5 in 100 at most */
		got = mtl_rtw_glass_mix(face, 0.8f, 0.8f, 0.8f, mtl_rtw_glass_through(mtl_rtw_glass_part(1.0f)),
				mtl_rtw_glass_mirror(mtl_rtw_glass_part(1.0f), 1.0f));
		CHECK(((got.r * got.a + 0.6f * (1.0f - got.a)) - (got.r * got.a + 0.2f * (1.0f - got.a))) /
			((face.r * face.a + 0.6f * (1.0f - face.a)) - (face.r * face.a + 0.2f * (1.0f - face.a))) >= 0.95f);
	}

	/* the class keeps the pane's bit beside the fire's, and a pixel without water has neither */
	CHECK(mtl_rtw_class(1, 1, MTL_RTW_LIT | MTL_RTW_CLASS_GLASS) == (MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS | MTL_RTW_LIT | MTL_RTW_CLASS_GLASS));
	CHECK(mtl_rtw_class(1, 1, MTL_RTW_LIT | MTL_RTW_WS | MTL_RTW_CLASS_FIRE | MTL_RTW_CLASS_GLASS) ==
		(MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS | MTL_RTW_LIT | MTL_RTW_WS | MTL_RTW_CLASS_FIRE | MTL_RTW_CLASS_GLASS));
	CHECK(mtl_rtw_class(0, 1, MTL_RTW_LIT | MTL_RTW_CLASS_GLASS) == 0u);
	CHECK((MTL_RTW_CLASS_GLASS & (MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS | MTL_RTW_CLASS_FROM | MTL_RTW_CLASS_WS | MTL_RTW_CLASS_FIRE |
		MTL_RTW_CLASS_CAND)) == 0u);
	CHECK(MTL_RTW_CLASS_GLASS < 256u);
	CHECK(mtl_rtw_is_trans_water(MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS | MTL_RTW_CLASS_GLASS | MTL_RTW_LIT, 100.0f, 101.0f));
	/* the far face of a pane, 8 units behind, is not the glass that the kernel found */
	CHECK(!mtl_rtw_is_trans_water(MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS | MTL_RTW_CLASS_GLASS | MTL_RTW_LIT, 100.0f, 108.0f));
}

int
main(void)
{
	test_part();
	test_light();
	test_pixel();
	test_relit();
	test_model();
	test_broken();
	test_window();

	printf("rm_rtglass_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
