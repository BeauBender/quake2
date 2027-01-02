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
 * The host test of common/mtl_mood_math.h (TASK446): the mood of the Ray
 * traced look. What keeps its colour and what loses it, the dark that is
 * cold and still read, the light that loses warmth and not brightness,
 * and the limits of the brightness that follows the view. Run by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>

#include "common/mtl_mood_math.h"
#include "common/mtl_rtexp_math.h"

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_mood_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

/* the pixel of the bytes (r, g, b) with the mood */
static mtl_mood_rgb_t
grade(int r, int g, int b)
{
	return mtl_mood_grade((float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f, 1.0f);
}

static float
keep(int r, int g, int b)
{
	return mtl_mood_keep((float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f);
}

static float
luma(mtl_mood_rgb_t c)
{
	return mtl_mood_luma(c.r, c.g, c.b);
}

/* whether the pixel of the bytes comes out as it went in */
static int
same(int r, int g, int b)
{
	const mtl_mood_rgb_t o = grade(r, g, b);

	return (fabsf(o.r - (float)r / 255.0f) < 1e-6f) && (fabsf(o.g - (float)g / 255.0f) < 1e-6f) &&
		(fabsf(o.b - (float)b / 255.0f) < 1e-6f);
}

/* max - min of a colour */
static float
chroma(mtl_mood_rgb_t c)
{
	const float mx = fmaxf(c.r, fmaxf(c.g, c.b)), mn = fminf(c.r, fminf(c.g, c.b));

	return mx - mn;
}

/* what gives light or warns keeps its colour, to the byte */
static void
test_kept(void)
{
	CHECK(same(200, 30, 20));     /* a red warning lamp */
	CHECK(same(255, 100, 0));     /* lava */
	CHECK(same(120, 10, 10));     /* blood */
	CHECK(same(40, 230, 40));     /* a display */
	CHECK(same(255, 180, 0));     /* a lamp's face */
	CHECK(same(255, 70, 30));     /* the red sky */
	CHECK(same(30, 60, 255));     /* a blue light */
	CHECK(same(210, 200, 30));    /* a yellow sign: yellow is not the brown of a wall */
	CHECK(same(110, 35, 10));     /* a dim display of orange-red: nearer to red than a wall's brown is */
	CHECK(keep(200, 30, 20) == 1.0f);
	CHECK(keep(255, 180, 0) == 1.0f);
}

/* a wall does not: grey, brown, orange in orange light, and a pale thing */
static void
test_walls(void)
{
	const mtl_mood_rgb_t lit = grade(170, 125, 85), dark = grade(24, 17, 12);

	CHECK(keep(128, 128, 128) == 0.0f);
	CHECK(keep(110, 80, 55) == 0.0f);
	CHECK(keep(150, 80, 30) == 0.0f);      /* an orange wall in orange light is still a wall */
	CHECK(keep(150, 200, 250) == 0.0f);    /* much difference of a bright pixel's channels is not yet a colour */
	CHECK(keep(0, 0, 0) == 0.0f);

	/* in the light it loses a quarter of its colour and keeps more than half: rust is still rust beside grey steel */
	CHECK(chroma(lit) < 0.75f * (170.0f - 85.0f) / 255.0f);
	CHECK(chroma(lit) > 0.5f * (170.0f - 85.0f) / 255.0f);
	CHECK(lit.r > lit.b);
	/* a dark blue that half keeps its colour is not made a light by the lift */
	CHECK(mtl_mood_grade(0.0f, 0.0f, 0.2f, 1.0f).b < 0.5f);

	/* in the dark it is blue-green, not brown */
	CHECK(dark.g > dark.r);
	CHECK(dark.b > dark.r);
	CHECK(chroma(dark) < 0.5f * (24.0f - 12.0f) / 255.0f);
}

/* black and white stay, no grey gets darker, none overtakes the next, and the dark rises faster than it did */
static void
test_greys(void)
{
	const mtl_mood_rgb_t black = grade(0, 0, 0), white = grade(255, 255, 255);
	float last = -1.0f;
	int i;

	CHECK((black.r == 0.0f) && (black.g == 0.0f) && (black.b == 0.0f));
	CHECK((fabsf(white.r - 1.0f) < 1e-6f) && (fabsf(white.g - 1.0f) < 1e-6f) && (fabsf(white.b - 1.0f) < 1e-6f));

	for (i = 0; i < 256; i++)
	{
		const float y = luma(grade(i, i, i));

		CHECK(y > last);
		CHECK(y >= (float)i / 255.0f - 1e-6f);
		last = y;
	}

	/* the foot is lifted: 6 in 255 to more than twice itself, and a wall of 12 stays a sixth further from it than it was */
	CHECK(luma(grade(6, 6, 6)) > 2.0f * 6.0f / 255.0f);
	CHECK(luma(grade(12, 12, 12)) - luma(grade(6, 6, 6)) > 1.15f * 6.0f / 255.0f);
	/* and what is not the foot is not: a monster of 60 before a wall of 95 keeps its distance */
	CHECK(fabsf(luma(grade(60, 60, 60)) - 60.0f / 255.0f) < 0.008f);
	/* and the bright is as it was */
	CHECK(fabsf(luma(grade(230, 230, 230)) - 230.0f / 255.0f) < 0.002f);
}

/* every colour: a number within the picture's range, and never much darker than it was */
static void
test_all(void)
{
	int r, g, b;

	for (r = 0; r < 256; r += 15)
	{
		for (g = 0; g < 256; g += 15)
		{
			for (b = 0; b < 256; b += 15)
			{
				const mtl_mood_rgb_t o = grade(r, g, b);
				const float y = mtl_mood_luma((float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f);

				CHECK((o.r >= 0.0f) && (o.g >= 0.0f) && (o.b >= 0.0f));
				CHECK((o.r <= 1.0f + 1e-5f) && (o.g <= 1.0f + 1e-5f) && (o.b <= 1.0f + 1e-5f));
				CHECK(luma(o) >= 0.8f * y);
			}
		}
	}
}

/* the dark is weighed as the eye weighs it at night: of two dark things equally bright by day, the warm one falls */
static void
test_night(void)
{
	const float red[3] = { 45.0f / 255.0f, 26.0f / 255.0f, 15.0f / 255.0f };
	const float y = mtl_mood_luma(red[0], red[1], red[2]);
	/* a blue-green of the same brightness by day: g = b, r half of them */
	const float c = y / (0.5f * 0.2126f + 0.7152f + 0.0722f);
	const mtl_mood_rgb_t a = mtl_mood_grade(red[0], red[1], red[2], 1.0f), b = mtl_mood_grade(0.5f * c, c, c, 1.0f);

	CHECK(fabsf(mtl_mood_luma(0.5f * c, c, c) - y) < 1e-6f);
	CHECK(mtl_mood_keep(red[0], red[1], red[2]) < 0.2f);
	CHECK(luma(b) > luma(a) + 0.005f);
}

/* a light loses warmth and not brightness */
static void
test_light(void)
{
	static const float ks[3] = { 0.3f, 0.7f, 1.0f };
	const mtl_mood_rgb_t same_light = mtl_mood_light(1.0f, 0.6f, 0.3f, 0.0f);
	float warm = 1.0f / 0.3f;
	int i;

	CHECK((same_light.r == 1.0f) && (same_light.g == 0.6f) && (same_light.b == 0.3f));

	for (i = 0; i < 3; i++)
	{
		const mtl_mood_rgb_t o = mtl_mood_light(1.0f, 0.6f, 0.3f, ks[i]);

		CHECK(fabsf(luma(o) - mtl_mood_luma(1.0f, 0.6f, 0.3f)) < 1e-4f);
		CHECK(o.r / o.b < warm);
		CHECK((o.r > 0.0f) && (o.g > 0.0f) && (o.b > 0.0f));
		warm = o.r / o.b;
	}

	/* all of it out: colder than white, blue above red */
	CHECK(warm < 0.8f);
	/* no light stays none */
	CHECK(luma(mtl_mood_light(0.0f, 0.0f, 0.0f, 1.0f)) == 0.0f);
}

/* a model: the room's light a little stronger, colder, and never less than the floor */
static void
test_model(void)
{
	const mtl_mood_rgb_t lit = mtl_mood_model(1.0f, 0.7f, 0.4f, 1.0f), dark = mtl_mood_model(0.05f, 0.03f, 0.02f, 1.0f),
		none = mtl_mood_model(0.0f, 0.0f, 0.0f, 1.0f);

	/* in the light: dimmer by the share, colder than it was, and still the warmer side of white */
	CHECK(fabsf(luma(lit) - MTL_MOOD_MODEL_DIM * mtl_mood_luma(1.0f, 0.7f, 0.4f)) < 1e-4f);
	CHECK(lit.r / lit.b < 0.7f * 1.0f / 0.4f);
	CHECK(lit.r > 1.2f * lit.b);
	/* in the dark and in none: the floor, blue above red */
	CHECK(fabsf(luma(dark) - MTL_MOOD_MODEL_FLOOR) < 1e-4f);
	CHECK(fabsf(luma(none) - MTL_MOOD_MODEL_FLOOR) < 1e-4f);
	CHECK((dark.b > dark.r) && (none.b > none.r));
	/* the order of two lights stays */
	CHECK(luma(mtl_mood_model(0.6f, 0.6f, 0.6f, 1.0f)) > luma(mtl_mood_model(0.4f, 0.4f, 0.4f, 1.0f)));
	CHECK((MTL_MOOD_MODEL_FLOOR > 0.0f) && (MTL_MOOD_MODEL_FLOOR <= 0.3f));
}

/*
 * FIX585: a model goes by the walls' rule. The light of a shot, an
 * explosion or a bolt is not dimmed, at any strength of the mood; the
 * room's light of a traced model is what the walls' rule leaves of it at
 * the walls' scale; and without the mood, or without r_rt_live, a traced
 * model's light is not touched.
 */
static void
test_model_rule(void)
{
	static const float flash[4][3] = {{1.0f, 0.8f, 0.2f}, {0.3f, 0.3f, 0.3f}, {2.0f, 0.5f, 0.1f}, {0.02f, 0.01f, 0.0f}};
	static const float rooms[4][3] = {{0.4f, 0.3f, 0.2f}, {0.0f, 0.0f, 0.0f}, {1.5f, 1.2f, 0.6f}, {0.03f, 0.02f, 0.02f}};
	const mtl_mood_rgb_t room = mtl_mood_model(0.4f, 0.3f, 0.2f, 0.75f);
	const mtl_mood_rgb_t none = mtl_mood_model_lit(0.4f, 0.3f, 0.2f, 0.0f, 0.0f, 0.0f, 0.75f);
	const mtl_mood_rgb_t neg = mtl_mood_model_lit(0.4f, 0.3f, 0.2f, -0.05f, NAN, 0.3f, 0.75f);
	const mtl_mood_rgb_t off = mtl_mood_model_lit(0.4f, 0.3f, 0.2f, 1.0f, 0.8f, 0.2f, 0.0f);
	mtl_mood_traced_t t;
	float last = 0.0f, s;
	int i, j;

	/* the stock light: every moving light on every room's light, at every strength, adds its own brightness, each colour its own */
	for (s = 0.0f; s <= 1.0f; s += 0.125f)
	{
		for (i = 0; i < 4; i++)
		{
			for (j = 0; j < 4; j++)
			{
				const mtl_mood_rgb_t m = mtl_mood_model(rooms[i][0], rooms[i][1], rooms[i][2], s);
				const mtl_mood_rgb_t l = mtl_mood_model_lit(rooms[i][0], rooms[i][1], rooms[i][2], flash[j][0], flash[j][1],
						flash[j][2], s);

				CHECK(fabsf((l.r - m.r) - flash[j][0]) < 1e-5f);
				CHECK(fabsf((l.g - m.g) - flash[j][1]) < 1e-5f);
				CHECK(fabsf((l.b - m.b) - flash[j][2]) < 1e-5f);
			}
		}
	}

	/* no moving light: the room's light alone; one under nothing or no number adds nothing */
	CHECK((none.r == room.r) && (none.g == room.g) && (none.b == room.b));
	CHECK((neg.r == room.r) && (neg.g == room.g) && (fabsf(neg.b - room.b - 0.3f) < 1e-6f));
	/* without the mood: the two added, which is the light as it was */
	CHECK((fabsf(off.r - 1.4f) < 1e-6f) && (fabsf(off.g - 1.1f) < 1e-6f) && (fabsf(off.b - 0.4f) < 1e-6f));

	/* a traced model without the mood, and with it without r_rt_live, where the walls lose nothing: not touched */
	t = mtl_mood_traced(0.0f, 5.0f);
	CHECK((t.lift == 1.0f) && (t.share == 1.0f) && (t.cool == 0.0f) && (t.flash == 1.0f));
	t = mtl_mood_traced(0.75f, 0.0f);
	CHECK((t.lift == 1.0f) && (t.share == 1.0f) && (t.cool == 0.0f) && (t.flash == 1.0f));
	t = mtl_mood_traced(1.0f, -1.0f);
	CHECK((t.lift == 1.0f) && (t.share == 1.0f) && (t.cool == 0.0f) && (t.flash == 1.0f));

	/* with both, at every strength: the walls' share and cold, and a moving light as strong as without the mood */
	for (s = 0.125f; s <= 1.0f; s += 0.125f)
	{
		t = mtl_mood_traced(s, 5.0f);
		CHECK(fabsf(t.flash * mtl_mood_share(MTL_MOOD_FLASH, s) - 1.0f) < 1e-6f);
		CHECK(t.share == mtl_mood_share(MTL_MOOD_LIVE, s));
		CHECK(t.cool == mtl_mood_cool(MTL_MOOD_BACK, s));
		/* the lift grows with the strength, from 1 to the share of the walls' scale */
		CHECK((t.lift >= last) && (t.lift >= 1.0f) && (t.lift <= 5.0f));
		last = t.lift;
	}

	CHECK(fabsf(last - (1.0f + 4.0f * MTL_MOOD_MODEL_LIFT)) < 1e-6f);
	CHECK((MTL_MOOD_MODEL_LIFT >= 0.0f) && (MTL_MOOD_MODEL_LIFT <= 1.0f));
	/* walls whose returned light is weaker than the stock bounce take nothing from a model */
	CHECK(mtl_mood_traced(0.75f, 0.5f).lift == 1.0f);

	/* the room's light of a traced model is the walls' own two lines (rm_rtlive.metal) at the lifted strength */
	for (i = 0; i < 4; i++)
	{
		for (s = 1.0f; s <= 5.0f; s += 2.0f)
		{
			const float r = rooms[i][0] * s, g = rooms[i][1] * s, b = rooms[i][2] * s;
			const float back = mtl_mood_back(mtl_mood_luma(r, g, b), 0.2f, MTL_MOOD_LIVE_KNEE);
			const mtl_mood_rgb_t want = mtl_mood_light(r * back, g * back, b * back, 0.8f);
			const mtl_mood_rgb_t got = mtl_mood_room(rooms[i][0], rooms[i][1], rooms[i][2], s, 0.2f, 0.8f);

			CHECK((fabsf(got.r - want.r) < 1e-5f) && (fabsf(got.g - want.g) < 1e-5f) && (fabsf(got.b - want.b) < 1e-5f));
		}
	}

	{
		const mtl_mood_rgb_t weak = mtl_mood_room(0.01f, 0.01f, 0.01f, 1.0f, 0.2f, 0.0f);
		const mtl_mood_rgb_t strong = mtl_mood_room(2.0f, 2.0f, 2.0f, 1.0f, 0.2f, 0.0f);
		const mtl_mood_rgb_t lifted = mtl_mood_room(0.01f, 0.02f, 0.03f, 4.0f, 1.0f, 0.0f);
		const mtl_mood_rgb_t cold = mtl_mood_room(1.0f, 0.7f, 0.4f, 1.0f, 1.0f, 0.8f);

		/* weak light stays, strong light goes down to little more than the share, and more light in is never less out */
		CHECK((weak.g > 0.0095f) && (weak.g <= 0.01f));
		CHECK((strong.g > 0.4f) && (strong.g < 0.6f));
		last = 0.0f;

		for (s = 0.0f; s < 8.0f; s += 0.05f)
		{
			const float y = luma(mtl_mood_room(s, s, s, 3.0f, 0.2f, 0.8f));

			CHECK((y >= last) && (y <= 3.0f * s + 1e-5f));
			last = y;
		}

		/* the lift alone, and the cold alone: as bright as it came, and colder */
		CHECK((fabsf(lifted.r - 0.04f) < 1e-6f) && (fabsf(lifted.g - 0.08f) < 1e-6f) && (fabsf(lifted.b - 0.12f) < 1e-6f));
		CHECK(fabsf(luma(cold) - mtl_mood_luma(1.0f, 0.7f, 0.4f)) < 1e-4f);
		CHECK(cold.r / cold.b < 1.3f);
	}
}

/* the strength: none of the mood at 0, all at 1, and a straight way between; lights by stops */
static void
test_strength(void)
{
	int r, g, b;

	for (r = 0; r < 256; r += 51)
	{
		for (g = 0; g < 256; g += 51)
		{
			for (b = 0; b < 256; b += 51)
			{
				const float c[3] = { (float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f };
				const mtl_mood_rgb_t none = mtl_mood_grade(c[0], c[1], c[2], 0.0f), half = mtl_mood_grade(c[0], c[1], c[2], 0.5f),
					all = mtl_mood_grade(c[0], c[1], c[2], 1.0f);

				CHECK((none.r == c[0]) && (none.g == c[1]) && (none.b == c[2]));
				CHECK(fabsf(half.r - 0.5f * (c[0] + all.r)) < 1e-6f);
				CHECK(fabsf(half.g - 0.5f * (c[1] + all.g)) < 1e-6f);
				CHECK(fabsf(half.b - 0.5f * (c[2] + all.b)) < 1e-6f);
			}
		}
	}

	CHECK(mtl_mood_strength(0, 0.75f) == 0.0f);
	CHECK(mtl_mood_strength(1, 0.75f) == 0.75f);
	CHECK(mtl_mood_strength(1, 7.0f) == 1.0f);
	CHECK(mtl_mood_strength(1, -1.0f) == 0.0f);
	CHECK(mtl_mood_strength(1, NAN) == 0.0f);
	CHECK((MTL_MOOD_STRENGTH > 0.0f) && (MTL_MOOD_STRENGTH <= 1.0f));
	CHECK(mtl_mood_mix(0.6f, 0.32f, 0.0f) == 0.6f);
	CHECK(fabsf(mtl_mood_mix(0.6f, 0.32f, 1.0f) - 0.32f) < 1e-6f);
	CHECK(fabsf(mtl_mood_mix(0.6f, 0.32f, 0.5f) - 0.46f) < 1e-6f);
	CHECK(mtl_mood_share(0.12f, 0.0f) == 1.0f);
	CHECK(fabsf(mtl_mood_share(0.12f, 1.0f) - 0.12f) < 1e-6f);
	CHECK(fabsf(mtl_mood_share(0.12f, 0.5f) * mtl_mood_share(0.12f, 0.5f) - 0.12f) < 1e-5f);
	CHECK(mtl_mood_share(0.0f, 0.5f) == 0.0f);
	CHECK(mtl_mood_cool(0.8f, 0.0f) == 0.0f);
	CHECK(fabsf(mtl_mood_cool(0.8f, 1.0f) - 0.8f) < 1e-6f);
	CHECK(fabsf(mtl_mood_cool(0.8f, 0.5f) - 0.6f) < 1e-6f);
	CHECK((MTL_MOOD_MODEL_DIM > 0.3f) && (MTL_MOOD_MODEL_DIM < 1.0f));
	/* the light that walls give back: all of the weak, the share of the strong, half way at the knee, never more than all */
	CHECK(mtl_mood_back(0.0f, 0.2f, 0.25f) == 1.0f);
	CHECK(mtl_mood_back(-1.0f, 0.2f, 0.25f) == 1.0f);
	CHECK(fabsf(mtl_mood_back(0.25f, 0.2f, 0.25f) - 0.6f) < 1e-6f);
	CHECK(mtl_mood_back(1000.0f, 0.2f, 0.25f) < 0.201f);
	CHECK(mtl_mood_back(0.5f, 0.2f, 0.25f) < mtl_mood_back(0.1f, 0.2f, 0.25f));
	CHECK(mtl_mood_back(0.3f, 1.0f, 0.25f) == 1.0f);
	CHECK(mtl_mood_back(0.3f, 0.2f, 0.0f) == 0.2f);
	CHECK((MTL_MOOD_LIVE_KNEE > 0.0f) && (MTL_MOOD_LIVE_KNEE < 1.0f));
	{
		const mtl_mood_rgb_t m0 = mtl_mood_model(0.5f, 0.3f, 0.1f, 0.0f), l0 = mtl_mood_light(0.5f, 0.3f, 0.1f, 0.0f);

		CHECK((m0.r == 0.5f) && (m0.g == 0.3f) && (m0.b == 0.1f));
		CHECK((l0.r == 0.5f) && (l0.g == 0.3f) && (l0.b == 0.1f));
	}
}

/* the brightness that follows the view: a dark room is lifted by less than a stop, a bright one taken down by less than half of one */
static void
test_adapt(void)
{
	const float dark = mtl_rtexp_goal(0.02f, MTL_MOOD_ADAPT_GOAL, MTL_MOOD_ADAPT_AMOUNT, MTL_MOOD_ADAPT_MIN, MTL_MOOD_ADAPT_MAX);
	const float bright = mtl_rtexp_goal(3.0f, MTL_MOOD_ADAPT_GOAL, MTL_MOOD_ADAPT_AMOUNT, MTL_MOOD_ADAPT_MIN, MTL_MOOD_ADAPT_MAX);
	const float room = mtl_rtexp_goal(0.3f, MTL_MOOD_ADAPT_GOAL, MTL_MOOD_ADAPT_AMOUNT, MTL_MOOD_ADAPT_MIN, MTL_MOOD_ADAPT_MAX);

	CHECK((dark > 1.0f) && (dark < 2.0f));
	CHECK((bright < 1.0f) && (bright > 0.7f));
	CHECK((room > 0.95f) && (room < 1.1f));
	/* the setting's own numbers lift the same dark room by two stops */
	CHECK(mtl_rtexp_goal(0.02f, 0.6f, 0.65f, 0.5f, 4.0f) > 2.0f * dark);
	CHECK(MTL_MOOD_ADAPT_GOAL < MTL_RTEXP_PIVOT);
	CHECK((MTL_MOOD_LIVE > 0.0f) && (MTL_MOOD_LIVE < 0.5f));
	CHECK((MTL_MOOD_FLASH > 0.0f) && (MTL_MOOD_FLASH <= 0.6f));
	CHECK((MTL_MOOD_FLASH_REACH >= 0.0f) && (MTL_MOOD_FLASH_REACH <= 0.5f));
	CHECK((MTL_MOOD_BACK > 0.0f) && (MTL_MOOD_BACK <= 1.0f) && (MTL_MOOD_SKY <= 1.0f) && (MTL_MOOD_SUN <= 1.0f) &&
		(MTL_MOOD_AIR <= 1.0f) && (MTL_MOOD_MODEL <= 1.0f));
}

/* a value that is not a number */
static void
test_nan(void)
{
	CHECK(mtl_mood_step(0.0f, 1.0f, NAN) == 0.0f);
	CHECK(mtl_mood_step(0.0f, 1.0f, -1.0f) == 0.0f);
	CHECK(mtl_mood_step(0.0f, 1.0f, 2.0f) == 1.0f);
	CHECK(fabsf(mtl_mood_step(0.0f, 1.0f, 0.5f) - 0.5f) < 1e-6f);
	CHECK(mtl_mood_keep(NAN, 0.5f, 0.5f) >= 0.0f);
	CHECK(mtl_mood_brown(NAN, 0.5f, 0.2f) == 0.0f);
	/* a pixel brighter than white, as the wide target holds them: as it was, since nothing of it is dark or weak */
	CHECK(fabsf(mtl_mood_grade(4.0f, 1.0f, 0.0f, 1.0f).r - 4.0f) < 1e-5f);
	CHECK(mtl_mood_lift(2.0f) == 2.0f);
}

int
main(void)
{
	test_kept();
	test_walls();
	test_greys();
	test_all();
	test_night();
	test_light();
	test_model();
	test_model_rule();
	test_strength();
	test_adapt();
	test_nan();
	printf("rm_mood_test: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
