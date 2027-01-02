/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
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
 * =======================================================================
 *
 * Host test of the floors and metal that answer the room's lamps
 * (r_rt_gloss, TASK430), over common/mtl_gloss_math.h, the classes of
 * rm_material.c and the text of the shader's side (rm_rtgloss.h, and the
 * lines of rm_rtdir.metal that call it): which class sends rays and which
 * none, that a lamp's streak on a floor that is looked along is long toward
 * the eye and grows with the slant, what one ray and the whole mirror may
 * bring, where a floor is damp, and that the kernel has one test of the
 * strength before its write. It is built and run by
 * tests/check-ref-metal.sh from the repository's top, which also checks
 * that it fails the mutants of the header listed there.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mtl_shader_math.h"
#include "mtl_material_math.h"
#include "mtl_gloss_math.h"
#include "rm_material.c"   /* the classes as the renderer has them: the test is one unit, as tests/check-ref-metal.sh builds it */

static int checks, failed;

#define CHECK(c) \
	do \
	{ \
		checks++; \
		if (!(c)) \
		{ \
			failed++; \
			printf("rm_gloss_test.c:%d: %s\n", __LINE__, #c); \
		} \
	} while (0)

static int
near(float a, float b)
{
	return fabsf(a - b) <= 1e-5f;
}

/* the setting: 0 to 2, and nothing for what is no number */
static void
test_strength(void)
{
	CHECK(mtl_gloss_strength(0.0f) == 0.0f);
	CHECK(mtl_gloss_strength(-1.0f) == 0.0f);
	CHECK(mtl_gloss_strength(NAN) == 0.0f);
	CHECK(mtl_gloss_strength(0.5f) == 0.5f);
	CHECK(mtl_gloss_strength(1.0f) == 1.0f);
	CHECK(mtl_gloss_strength(2.0f) == MTL_GLOSS_MOST);
	CHECK(mtl_gloss_strength(7.0f) == MTL_GLOSS_MOST);
	CHECK(mtl_gloss_strength(INFINITY) == MTL_GLOSS_MOST);
	CHECK(MTL_GLOSS_MOST == 2.0f);
}

/* a triangle's word: each of the 256 polishes and blurs comes back, with the floor's bit beside them; the table's head */
static void
test_word(void)
{
	int a, f;

	for (a = 0; a < 256; a++)
	{
		for (f = 0; f < 2; f++)
		{
			const unsigned w = mtl_gloss_word((float)a / 255.0f, (float)(255 - a) / 255.0f, f);

			CHECK(near(mtl_gloss_word_polish(w), (float)a / 255.0f));
			CHECK(near(mtl_gloss_word_blur(w), (float)(255 - a) / 255.0f));
			CHECK(mtl_gloss_word_floor(w) == f);
		}
	}

	CHECK(mtl_gloss_word(0.0f, 0.0f, 0) == 0u);
	CHECK(mtl_gloss_word(0.58f, 0.0f, 0) == 148u);   /* the nearest of the 256, not the one below */
	CHECK(mtl_gloss_word(-1.0f, NAN, 0) == 0u);
	CHECK(mtl_gloss_word(7.0f, 7.0f, 1) == (0xffffu | MTL_GLOSS_FLOOR));
	CHECK(!mtl_gloss_word_floor(0xffffu) && mtl_gloss_word_floor(MTL_GLOSS_FLOOR));
	CHECK(MTL_GLOSS_HEAD == 2u + 4u * MTL_GLOSS_SPOTS);
	CHECK(MTL_GLOSS_SPOTS == 128u);
}

/* what sends rays: by the class's own polish, every class of the real table */
static void
test_classes(void)
{
	static const int none[] = { RM_MATERIAL_UNKNOWN, RM_MATERIAL_CONCRETE, RM_MATERIAL_ROCK, RM_MATERIAL_FLESH, RM_MATERIAL_WOOD };
	static const int some[] = { RM_MATERIAL_BARE, RM_MATERIAL_PAINT, RM_MATERIAL_PIPE, RM_MATERIAL_GRATE, RM_MATERIAL_FLOOR };
	float last = -1.0f, p;
	int i;

	CHECK(MTL_GLOSS_STEP == 0.25f);
	CHECK(sizeof(none) / sizeof(none[0]) + sizeof(some) / sizeof(some[0]) == RM_MATERIAL_CLASSES);

	/* looked along, at the most of the setting, with the lightest texture: still nothing */
	for (i = 0; i < 5; i++)
	{
		CHECK(mtl_gloss_share(MTL_GLOSS_MOST, rm_material_shine(none[i])->mid, MTL_GLOSS_LIGHTEST, 0.0f) == 0.0f);
		CHECK(!mtl_gloss_sends(mtl_gloss_share(MTL_GLOSS_MOST, rm_material_shine(none[i])->mid, MTL_GLOSS_LIGHTEST, 0.0f)));
	}

	/* a floor of concrete that is a quarter damp sends one, a dry one none */
	p = rm_material_shine(RM_MATERIAL_CONCRETE)->mid;
	CHECK(mtl_gloss_sends(mtl_gloss_share(1.0f, mtl_gloss_wet_polish(p, 0.25f), 1.0f, 0.3f)));
	CHECK(!mtl_gloss_sends(mtl_gloss_share(1.0f, mtl_gloss_wet_polish(p, 0.0f), 1.0f, 0.3f)));

	/* at strength 1, looked along: a share that sends; with the setting off none; a floor of them that is looked at from above hardly any */
	for (i = 0; i < 5; i++)
	{
		const float mid = rm_material_shine(some[i])->mid;

		CHECK(mtl_gloss_sends(mtl_gloss_share(1.0f, mid, 1.0f, 0.1f)));
		CHECK(mtl_gloss_share(1.0f, mid, 1.0f, 0.1f) > 0.02f);
		CHECK(!mtl_gloss_sends(mtl_gloss_share(0.0f, mid, 1.0f, 0.1f)));
		CHECK(!mtl_gloss_sends(mtl_gloss_share(NAN, mid, 1.0f, 0.1f)));
		CHECK(mtl_gloss_share(1.0f, mid, 1.0f, 1.0f) < 0.05f);
		CHECK(mtl_gloss_blur(mid) > MTL_GLOSS_BLUR_FINE && mtl_gloss_blur(mid) < MTL_GLOSS_BLUR_DULL);
	}

	/* a worn floor, which is most of what one walks on, shows at least a quarter of its mirror where it is looked along */
	CHECK(mtl_gloss_share(1.0f, rm_material_shine(RM_MATERIAL_FLOOR)->mid, 1.0f, 0.15f) > 0.25f);

	/* smooth: nothing to the step, all from the full polish, a slope between and at both ends */
	CHECK(mtl_gloss_smooth(0.0f) == 0.0f);
	CHECK(mtl_gloss_smooth(MTL_GLOSS_STEP) == 0.0f);
	CHECK(mtl_gloss_smooth(MTL_GLOSS_FULL) == 1.0f);
	CHECK(mtl_gloss_smooth(1.0f) == 1.0f);
	CHECK(near(mtl_gloss_smooth(0.5f * (MTL_GLOSS_STEP + MTL_GLOSS_FULL)), 0.5f));
	CHECK(mtl_gloss_smooth(MTL_GLOSS_STEP + 0.01f * (MTL_GLOSS_FULL - MTL_GLOSS_STEP)) < 0.001f);
	CHECK(MTL_GLOSS_FULL == 0.6f);

	for (i = 0; i <= 255; i++)
	{
		p = mtl_gloss_smooth((float)i / 255.0f);
		CHECK(p >= last);
		last = p;
	}

	/* the blur: less as the polish is more, within its two ends, whatever the polish */
	CHECK(mtl_gloss_blur(0.0f) == MTL_GLOSS_BLUR_DULL);
	CHECK(mtl_gloss_blur(MTL_GLOSS_STEP) == MTL_GLOSS_BLUR_DULL);
	CHECK(near(mtl_gloss_blur(1.0f), MTL_GLOSS_BLUR_FINE));
	CHECK(near(mtl_gloss_blur(7.0f), MTL_GLOSS_BLUR_FINE));
	CHECK(mtl_gloss_blur(0.45f) > mtl_gloss_blur(0.58f));
	CHECK(MTL_GLOSS_BLUR_DULL <= 0.2f);
}

/* the share: the slant, the texture's gentle part, the wall's smaller part */
static void
test_share(void)
{
	float last = -1.0f, p;
	int i, j;

	CHECK(mtl_gloss_slant(1.0f) == MTL_GLOSS_FRONT);
	CHECK(mtl_gloss_slant(2.0f) == MTL_GLOSS_FRONT);
	CHECK(mtl_gloss_slant(NAN) == MTL_GLOSS_FRONT);
	CHECK(MTL_GLOSS_FRONT <= 0.05f);
	CHECK(near(mtl_gloss_slant(0.0f), 1.0f));
	CHECK(near(mtl_gloss_slant(-1.0f), 1.0f));
	CHECK(near(mtl_gloss_slant(0.5f), MTL_GLOSS_FRONT + (1.0f - MTL_GLOSS_FRONT) * 0.25f));

	/* it grows with the slant */
	for (i = 0; i <= 100; i++)
	{
		p = mtl_gloss_slant(1.0f - (float)i / 100.0f);
		CHECK(p >= last);
		last = p;
	}

	CHECK(mtl_gloss_share(0.0f, 1.0f, 1.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_share(NAN, 1.0f, 1.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_share(1.0f, NAN, 1.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_share(1.0f, 1.0f, NAN, 0.0f) == 0.0f);
	CHECK(mtl_gloss_share(1.0f, MTL_GLOSS_STEP, 1.0f, 0.0f) == 0.0f);
	CHECK(near(mtl_gloss_share(1.0f, 0.425f, 1.0f, 0.5f), 0.5f * mtl_gloss_slant(0.5f)));
	CHECK(near(mtl_gloss_share(2.0f, 0.425f, 1.0f, 0.5f), mtl_gloss_slant(0.5f)));
	CHECK(near(mtl_gloss_share(1.0f, 0.425f, 0.5f, 0.5f), 0.25f * mtl_gloss_slant(0.5f)));
	CHECK(mtl_gloss_share(2.0f, 1.0f, 1.0f, 0.0f) == MTL_GLOSS_SHARE_MOST);
	CHECK(MTL_GLOSS_SHARE_MOST < 1.0f);
	CHECK(mtl_gloss_sends(MTL_GLOSS_SHARE_LEAST * 2.0f) && !mtl_gloss_sends(MTL_GLOSS_SHARE_LEAST) && !mtl_gloss_sends(NAN));

	/*
	 * The texture's part is a gentle change and never a switch: 1 for a place as light as its face and not stained,
	 * within its two ends for every picture, more for a lighter place and less for a stained one, and from one
	 * step of a picture's 256 to the next by less than a hundredth.
	 */
	CHECK(near(mtl_gloss_worn(1.0f, 0.0f), 1.0f));
	CHECK(near(mtl_gloss_worn(1.0f, 1.0f), MTL_GLOSS_STAINED));
	CHECK(mtl_gloss_worn(NAN, 0.0f) >= MTL_GLOSS_LEAST);
	CHECK(mtl_gloss_worn(0.0f, 1.0f) == MTL_GLOSS_LEAST);
	CHECK(mtl_gloss_worn(100.0f, 0.0f) == MTL_GLOSS_LIGHTEST);
	CHECK((MTL_GLOSS_LEAST >= 0.4f) && (MTL_GLOSS_LIGHTEST <= 1.25f));

	for (i = 0; i <= 510; i++)
	{
		for (j = 0; j <= 10; j++)
		{
			const float w = mtl_gloss_worn((float)i / 255.0f, (float)j / 10.0f);

			CHECK((w >= MTL_GLOSS_LEAST) && (w <= MTL_GLOSS_LIGHTEST));
			CHECK(w <= mtl_gloss_worn((float)(i + 1) / 255.0f, (float)j / 10.0f));
			CHECK(mtl_gloss_worn((float)(i + 1) / 255.0f, (float)j / 10.0f) - w < 0.01f);
			CHECK(w <= mtl_gloss_worn((float)i / 255.0f, (float)j / 10.0f - 0.1f));
		}
	}

	/* a wall and a ceiling keep less than a floor, so a ledge beside a floor never has more than the floor */
	CHECK(mtl_gloss_stands(1.0f) == 1.0f);
	CHECK(mtl_gloss_stands(0.71f) == 1.0f);
	CHECK(mtl_gloss_stands(0.7f) == MTL_GLOSS_WALL);
	CHECK(mtl_gloss_stands(0.0f) == MTL_GLOSS_WALL);
	CHECK(mtl_gloss_stands(-1.0f) == MTL_GLOSS_WALL);
	CHECK(mtl_gloss_stands(NAN) == MTL_GLOSS_WALL);
	CHECK(MTL_GLOSS_WALL < 0.75f);
}

/* the lamp's streak at the point (x, y) of a floor at z 0: the eye at (0, 0, eye), the lamp at (far, 0, high) */
static float
streak_at(float x, float y, float eye, float far, float high, float blur)
{
	const float v[3] = { -x, -y, eye }, l[3] = { far - x, -y, high };
	const float lv = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), ll = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
	const float h[3] = { v[0] / lv + l[0] / ll, v[1] / lv + l[1] / ll, v[2] / lv + l[2] / ll };

	return mtl_gloss_streak(h[2] / sqrtf(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]), l[2] / ll, v[2] / lv, blur);
}

/* how far the streak is at least half of its middle's, from the middle (mid, 0) along dx, dy (one of them 1), in units */
static float
streak_reach(float mid, float dx, float dy, float eye, float far, float high, float blur)
{
	const float top = streak_at(mid, 0.0f, eye, far, high, blur);
	float t;

	for (t = 0.0f; t < 4000.0f; t += 0.25f)
	{
		if (streak_at(mid + dx * t, dy * t, eye, far, high, blur) < 0.5f * top)
		{
			break;
		}
	}

	return t;
}

/* a lamp's streak */
static void
test_streak(void)
{
	const float blur = mtl_gloss_blur(0.45f);   /* a worn floor's */
	float last = 0.0f, at, along, across;
	int i;

	/* all of it where the face stands half-way, over the square of the blur; less beside; none behind the face or for no number */
	CHECK(near(mtl_gloss_streak(1.0f, 0.5f, 0.5f, 0.2f) * 0.04f, 1.0f));
	CHECK(mtl_gloss_streak(0.99f, 0.5f, 0.5f, 0.2f) < mtl_gloss_streak(1.0f, 0.5f, 0.5f, 0.2f));
	CHECK(fabsf(mtl_gloss_streak(0.9f, 0.5f, 0.5f, 0.2f) - 0.04f / (0.2224f * 0.2224f)) < 0.001f);   /* a rough mirror's fall, squared */
	CHECK(mtl_gloss_streak(1.0f, 0.0f, 0.5f, 0.2f) == 0.0f);
	CHECK(mtl_gloss_streak(1.0f, -0.5f, 0.5f, 0.2f) == 0.0f);
	CHECK(mtl_gloss_streak(NAN, 0.5f, 0.5f, 0.2f) == 0.0f);
	CHECK(mtl_gloss_streak(1.0f, NAN, 0.5f, 0.2f) == 0.0f);
	CHECK(mtl_gloss_streak(1.0f, 0.5f, 0.5f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_streak(1.0f, 0.5f, 0.5f, NAN) == 0.0f);

	/* falling all the way from the middle */
	for (i = 100; i >= 0; i--)
	{
		at = mtl_gloss_streak((float)i / 100.0f, 0.5f, 0.5f, blur);
		CHECK((i == 100) || (at < last));
		last = at;
	}

	/* a finer mirror: brighter in the middle and narrower */
	CHECK(mtl_gloss_streak(1.0f, 0.5f, 0.5f, 0.05f) > mtl_gloss_streak(1.0f, 0.5f, 0.5f, 0.15f));
	CHECK(mtl_gloss_streak(0.98f, 0.5f, 0.5f, 0.05f) < mtl_gloss_streak(0.98f, 0.5f, 0.5f, 0.15f));

	/* stronger as the lamp and the eye are low, MTL_GLOSS_LOW at most */
	CHECK(near(mtl_gloss_streak(1.0f, 0.25f, 0.5f, 0.2f) * 0.04f, 2.0f));
	CHECK(near(mtl_gloss_streak(1.0f, 0.01f, 0.01f, 0.2f) * 0.04f, MTL_GLOSS_LOW));
	CHECK(near(mtl_gloss_streak(1.0f, 1.0f, 1.0f, 0.2f) * 0.04f, 0.25f));
	CHECK(MTL_GLOSS_LOW == 8.0f);

	/*
	 * On a worn floor, the eye 46 units over it and a lamp 100 units up at 600 units: the streak's middle is where the
	 * floor mirrors the lamp, and it is at least four times as long toward the eye as it is wide. From lower, it is
	 * longer for its width: it grows with the slant.
	 */
	along = streak_reach(600.0f * 46.0f / 146.0f, -1.0f, 0.0f, 46.0f, 600.0f, 100.0f, blur);
	across = streak_reach(600.0f * 46.0f / 146.0f, 0.0f, 1.0f, 46.0f, 600.0f, 100.0f, blur);
	CHECK(streak_at(600.0f * 46.0f / 146.0f, 0.0f, 46.0f, 600.0f, 100.0f, blur) >= streak_at(600.0f * 46.0f / 146.0f + 8.0f, 6.0f, 46.0f, 600.0f, 100.0f, blur));
	CHECK((across > 2.0f) && (along > 4.0f * across));
	CHECK(along > 40.0f);
	CHECK(streak_reach(600.0f * 23.0f / 123.0f, -1.0f, 0.0f, 23.0f, 600.0f, 100.0f, blur) /
			streak_reach(600.0f * 23.0f / 123.0f, 0.0f, 1.0f, 23.0f, 600.0f, 100.0f, blur) > along / across);

	/* no jump anywhere along it: from one unit of the floor to the next it changes by less than a tenth of its middle's */
	last = streak_at(1.0f, 0.0f, 46.0f, 600.0f, 100.0f, blur);

	for (i = 2; i < 590; i++)
	{
		at = streak_at((float)i, 0.0f, 46.0f, 600.0f, 100.0f, blur);
		CHECK(fabsf(at - last) < 0.1f * streak_at(600.0f * 46.0f / 146.0f, 0.0f, 46.0f, 600.0f, 100.0f, blur));
		last = at;
	}

	/* it ends softly where the lamp's light does: nothing at one step of the lightmap, all from MTL_GLOSS_FADE steps */
	CHECK(mtl_gloss_fade(0.0f) == 0.0f);
	CHECK(mtl_gloss_fade(1.0f) == 0.0f);
	CHECK(mtl_gloss_fade(NAN) == 0.0f);
	CHECK(mtl_gloss_fade(MTL_GLOSS_FADE) == 1.0f);
	CHECK(mtl_gloss_fade(1000.0f) == 1.0f);
	CHECK(near(mtl_gloss_fade(0.5f * (1.0f + MTL_GLOSS_FADE)), 0.5f));
	CHECK((MTL_GLOSS_FADE >= 4.0f) && (MTL_GLOSS_LAMP > 0.0f) && (MTL_GLOSS_LAMPS == 4) && near(MTL_GLOSS_FAINT, 1.0f / 255.0f));
}

/* the room's rays, and how the mirror joins the light */
static void
test_room(void)
{
	float last = -1.0f, p;
	int i, j;

	/* the lean: none at 0, more with the number and with the blur, MTL_GLOSS_LEAN at most, a number for every number */
	CHECK(mtl_gloss_lean(0.15f, 0.0f) == 0.0f);
	CHECK(near(mtl_gloss_lean(0.15f, 0.5f), 0.15f));
	CHECK(mtl_gloss_lean(0.15f, 0.999f) == MTL_GLOSS_LEAN);
	CHECK(mtl_gloss_lean(0.15f, 1.0f) == MTL_GLOSS_LEAN);
	CHECK(mtl_gloss_lean(0.15f, 7.0f) == MTL_GLOSS_LEAN);
	CHECK(mtl_gloss_lean(0.05f, 0.5f) < mtl_gloss_lean(0.15f, 0.5f));
	CHECK(MTL_GLOSS_LEAN <= 0.5f);
	CHECK(MTL_GLOSS_RAYS == 4);

	for (i = 0; i < 100; i++)
	{
		p = mtl_gloss_lean(0.15f, (float)i / 100.0f);
		CHECK((p >= last) && (p <= MTL_GLOSS_LEAN));
		last = p;
	}

	/* what one ray brings: as it is below the top, the top above it with its colour, nothing for nothing; with the head room a sixteenth */
	CHECK(mtl_gloss_hold(0.5f, 1.0f) == 1.0f);
	CHECK(mtl_gloss_hold(MTL_GLOSS_TOP, 1.0f) == 1.0f);
	CHECK(near(mtl_gloss_hold(4.0f * MTL_GLOSS_TOP, 1.0f), 0.25f));
	CHECK(near(mtl_gloss_hold(1000.0f, 1.0f) * 1000.0f, MTL_GLOSS_TOP));
	CHECK(mtl_gloss_hold(0.0f, 1.0f) == 0.0f);
	CHECK(mtl_gloss_hold(-1.0f, 1.0f) == 0.0f);
	CHECK(mtl_gloss_hold(NAN, 1.0f) == 0.0f);
	CHECK(near(mtl_gloss_hold(MTL_GLOSS_TOP, 1.0f / 16.0f), 1.0f / 16.0f));
	CHECK(mtl_gloss_hold(MTL_GLOSS_TOP / 16.0f, 1.0f / 16.0f) == 1.0f);
	CHECK(MTL_GLOSS_TOP <= 1.0f);

	/* the lift: by the face's mean, one number for a plate; a black face's is bounded */
	CHECK(near(mtl_gloss_lift(0.5f), 2.0f));
	CHECK(near(mtl_gloss_lift(1.0f), 1.0f));
	CHECK(near(mtl_gloss_lift(0.0f), 1.0f / MTL_GLOSS_DARK));
	CHECK(near(mtl_gloss_lift(NAN), 1.0f / MTL_GLOSS_DARK));
	CHECK(MTL_GLOSS_DARK >= 0.05f);

	/* the dull light that is left: all without a share, less with it, less again where it is damp, never none */
	CHECK(mtl_gloss_keep(0.0f, 0.0f) == 1.0f);
	CHECK(mtl_gloss_keep(-1.0f, 0.0f) == 1.0f);
	CHECK(mtl_gloss_keep(NAN, NAN) == 1.0f);
	CHECK(near(mtl_gloss_keep(0.5f, 0.0f), 1.0f - 0.5f * MTL_GLOSS_TAKES));
	CHECK(near(mtl_gloss_keep(0.0f, 1.0f), 1.0f - MTL_GLOSS_DAMP_DARK));
	CHECK(near(mtl_gloss_keep(7.0f, 7.0f), (1.0f - MTL_GLOSS_TAKES * MTL_GLOSS_SHARE_MOST) * (1.0f - MTL_GLOSS_DAMP_DARK)));
	CHECK(mtl_gloss_keep(7.0f, 7.0f) > 0.25f);

	/*
	 * The room is to MTL_GLOSS_CEIL of the top that a traced value may reach, less the dull light; with the head room
	 * of TASK433 that top is a sixteenth, whatever the view's brightness is.
	 */
	CHECK(near(mtl_gloss_room(1.0f, 0.0f), MTL_GLOSS_CEIL));
	CHECK(near(mtl_gloss_room(1.0f / 16.0f, 0.01f), MTL_GLOSS_CEIL / 16.0f - 0.01f));
	CHECK(mtl_gloss_room(0.5f, 0.5f) < 0.0f);
	CHECK(mtl_gloss_fit(1.0f, mtl_gloss_room(0.5f, 0.5f)) == 0.0f);
	CHECK((MTL_GLOSS_CEIL >= 0.5f) && (MTL_GLOSS_CEIL <= 0.75f));

	/*
	 * The fit: what is added never brings the place past the room that is left, however bright it is, a small
	 * addition is hardly changed, and a brighter one is never the darker (but for the last bit of a float).
	 */
	CHECK(mtl_gloss_fit(0.0f, 0.5f) == 0.0f);
	CHECK(mtl_gloss_fit(1.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_fit(1.0f, -0.5f) == 0.0f);
	CHECK(mtl_gloss_fit(NAN, 0.5f) == 0.0f);
	CHECK(mtl_gloss_fit(1.0f, NAN) == 0.0f);
	CHECK(mtl_gloss_fit(0.001f, 0.5f) > 0.99f);

	for (j = 1; j <= 8; j++)
	{
		last = 0.0f;

		for (i = 1; i <= 4000; i++)
		{
			const float most = (float)i * (float)i / 1000.0f, room = (float)j / 10.0f;

			p = most * mtl_gloss_fit(most, room);
			CHECK((p < room) && (p > last - 1e-6f) && ((i > 200) || (p > last)));
			last = p;
		}
	}
}

/* damp places */
static void
test_damp(void)
{
	float sum = 0.0f, same = 0.0f, a, b, most = 0.0f;
	int x, y, wet = 0, half = 0, far = 0, n = 0;

	/* a cell's number: in [0, 1), the same each time, and not the same for its neighbours */
	for (x = -40; x < 40; x++)
	{
		for (y = -40; y < 40; y++)
		{
			a = mtl_gloss_cell(x, y);
			CHECK((a >= 0.0f) && (a < 1.0f) && (a == mtl_gloss_cell(x, y)));
			sum += a;
			same += (a == mtl_gloss_cell(x + 1, y)) + (a == mtl_gloss_cell(x, y + 1));
		}
	}

	CHECK((sum / 6400.0f > 0.45f) && (sum / 6400.0f < 0.55f));
	CHECK(same < 4.0f);

	/* the pattern is the cells' numbers at their corners, between 0 and 1 everywhere */
	CHECK(near(mtl_gloss_pattern(3.0f, -2.0f), mtl_gloss_cell(3, -2)));
	CHECK(near(mtl_gloss_pattern(-7.0f, 5.0f), mtl_gloss_cell(-7, 5)));
	CHECK(near(mtl_gloss_pattern(3.5f, -2.0f), 0.5f * (mtl_gloss_cell(3, -2) + mtl_gloss_cell(4, -2))));
	CHECK(near(mtl_gloss_pattern(3.0f, -1.5f), 0.5f * (mtl_gloss_cell(3, -2) + mtl_gloss_cell(3, -1))));
	CHECK(near(mtl_gloss_pattern(3.25f, -2.0f), mtl_gloss_cell(3, -2) + 0.15625f * (mtl_gloss_cell(4, -2) - mtl_gloss_cell(3, -2))));   /* no corner at a cell's edge */

	/* how near: all at the place, none at the end of its reach, beyond it and for no reach */
	CHECK(mtl_gloss_near(0.0f, 200.0f) == 1.0f);
	CHECK(near(mtl_gloss_near(50.0f, 200.0f), 0.75f));
	CHECK(mtl_gloss_near(200.0f, 200.0f) == 0.0f);
	CHECK(mtl_gloss_near(900.0f, 200.0f) == 0.0f);
	CHECK(mtl_gloss_near(10.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_near(NAN, 200.0f) == 0.0f);
	CHECK(mtl_gloss_near(10.0f, NAN) == 0.0f);

	/*
	 * Over 4000 x 4000 units of floor, a point each 4 units: nowhere damp where the map has no damp place in reach;
	 * right at a damp place about half of the floor is, half-way to the end of its reach between a tenth and
	 * three tenths, and at three quarters of the way hardly any; from one unit to the next it changes by less than
	 * 0.15, so a patch's edge is 7 units wide at least and never a line; and the patches of two rooms 3000 units
	 * apart are not the same.
	 */
	same = 0.0f;

	for (x = -2000; x < 2000; x += 4)
	{
		for (y = -2000; y < 2000; y += 4)
		{
			a = mtl_gloss_damp((float)x, (float)y, 1.0f);
			b = mtl_gloss_damp((float)x + 1.0f, (float)y, 1.0f);
			CHECK((a >= 0.0f) && (a <= 1.0f));
			CHECK(mtl_gloss_damp((float)x, (float)y, 0.0f) == 0.0f);
			CHECK(mtl_gloss_damp((float)x, (float)y, 0.4f) <= a);
			most = (fabsf(a - b) > most) ? fabsf(a - b) : most;
			wet += a > 0.5f;
			half += mtl_gloss_damp((float)x, (float)y, 0.5f) > 0.5f;
			far += mtl_gloss_damp((float)x, (float)y, 0.25f) > 0.5f;
			same += (a > 0.5f) == (mtl_gloss_damp((float)x + 3000.0f, (float)y + 3000.0f, 1.0f) > 0.5f);
			n++;
		}
	}

	CHECK((wet > 4 * (n / 10)) && (wet < 7 * (n / 10)));
	CHECK((half > n / 10) && (half < 3 * (n / 10)));
	CHECK(far < n / 50);
	CHECK(most < 0.15f);
	CHECK((same > 0.4f * (float)n) && (same < 0.6f * (float)n));
	CHECK(mtl_gloss_damp(10.0f, 10.0f, NAN) == 0.0f);
	CHECK(mtl_gloss_damp(10.0f, 10.0f, -1.0f) == 0.0f);
	CHECK((MTL_GLOSS_PATCH >= 80.0f) && (MTL_GLOSS_PATCH <= 160.0f));   /* two to four metres, at 40 units a metre */

	/* a damp place: towards a film of water's polish and blur, and the class's own where it is dry */
	CHECK(mtl_gloss_wet_polish(0.45f, 0.0f) == 0.45f);
	CHECK(near(mtl_gloss_wet_polish(0.45f, 1.0f), MTL_GLOSS_WET));
	CHECK(near(mtl_gloss_wet_polish(0.14f, 7.0f), MTL_GLOSS_WET));
	CHECK(mtl_gloss_wet_blur(0.15f, 0.0f) == 0.15f);
	CHECK(near(mtl_gloss_wet_blur(0.15f, 1.0f), MTL_GLOSS_BLUR_WET));
	CHECK(mtl_gloss_wet_blur(0.15f, 0.5f) < 0.15f);
	CHECK(mtl_gloss_smooth(mtl_gloss_wet_polish(0.14f, 1.0f)) == 1.0f);
	CHECK(MTL_GLOSS_BLUR_WET < mtl_gloss_blur(0.45f));   /* finer than a worn floor's */
}

static char text[262144], own[65536], work[262144 + 1024];

static int
read_file(const char *path, char *buf, size_t size)
{
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f)
	{
		return 0;
	}

	n = fread(buf, 1, size - 1, f);
	fclose(f);
	buf[n] = 0;
	return (n > 0) && (n < size - 1);
}

static int
count(const char *in, const char *what)
{
	int n = 0;

	for (in = strstr(in, what); in; in = strstr(in + 1, what))
	{
		n++;
	}

	return n;
}

/* the lines of the kernel (rm_rtdir.metal) and of rm_rtgloss.h that the rules above stand on; NULL when each is there, once */
static const struct
{
	int kernel;
	const char *line, *why;
} pins[] = {
	{ 1, "#include \"rm_rtgloss.h\"", "the detail unit is without the mirror" },
	{ 1, "constant rm_gloss &gl [[buffer(20)]],", "the kernel is not told the mirror at its index" },
	{ 1, "device const uint *gmap [[buffer(21)]],", "the kernel has not the map's table at its index" },
	{ 1, "float4 lit = float4(dull.rgb + gloss * min(1.0f, min(room.r, min(room.g, room.b))), dull.a);", "the light without the mirror is not the line it was" },
	{ 1, "if ((gl.strength > 0.0f) && (v.show == 0u))\n\t\t\t{\n\t\t\t\tlit = rm_rtgloss_light(", "the mirror is not behind the one test of its strength, or shows in a development view" },
	{ 1, "\t\t\tlight_out.write(lit, px);\n#else", "the kernel writes another light than the one it made" },
	{ 1, "(v.bounce.z > 0.0f) ? v.bounce.z : 1.0f, 1.0f,\n\t\t\tstyles, ias, inst, tmat, ntris, self, atlas, verts, idx, g, brec, hits, skins);", "TASK432's mirror does not walk with the lightmap and the lamp as they are" },
	{ 1, "c += lit * atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb *", "the lightmap at a mirror ray's end is without its factor" },
	{ 1, "float3 c = float3(lamp.r, lamp.g, lamp.b) * float3(styles[0]) * (MTL_RTDIR_UNIT * v.exposure) * glow;", "a lamp at a mirror ray's end is without its factor" },
	{ 1, "acc = float4(acc.rgb + lit * seen.rgb, seen.a);", "a model in the mirror is without the head room" },
	{ 0, "if (!(tri < gl.ntris))\n\t{\n\t\treturn at;", "a place outside the map's table has a share" },
	{ 0, "const uint word = gmap[MTL_GLOSS_HEAD + tri];", "a triangle's word is not read behind the table's head" },
	{ 0, "for (uint i = 0; (i < gl.nspots) && (i < MTL_GLOSS_SPOTS); i++)", "the damp places are read past their number or past the table's head" },
	{ 0, "at.damp = (mtl_gloss_word_floor(word) && (n.z > 0.7f)) ?", "what is no floor is damp" },
	{ 0, "mtl_gloss_stands(n.z), dot(n, normalize(v.eye.xyz - p)));", "a wall has a floor's share, or the share is without the slant" },
	{ 0, "at.lift = mtl_gloss_lift(mean);", "the mirror is lifted by a texel and not by the face's mean" },
	{ 0, "(q < last) && (grid[q] < v.nlights) && (rays < MTL_GLOSS_LAMPS); q++)", "the streaks read lights past the view's, or trace more rays than their bound" },
	{ 0, "const float fade = (l.spot.w == MTL_RTDIR_EMITTER) ? mtl_gloss_fade(l.pos.w / max(dist * dist, 1.0f)) : 1.0f;", "a far lamp's streak ends in a line" },
	{ 0, "if (max(c.r, max(c.g, c.b)) > faint)", "a streak that the picture cannot show gets a ray" },
	{ 0, "MTL_GLOSS_FAINT * gl.top, styles, ias, inst,", "a streak is cut where the picture still shows it: the least is not in the view's own scale" },
	{ 0, "(rm_rtdir_seen(ray(o, way / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, 0u) < 0.5f)) ? float3(0.0f) : c;", "a lamp behind a wall has a streak" },
	{ 0, "for (uint k = 0; k < uint(MTL_GLOSS_RAYS); k++)", "the room is not the mean of its rays" },
	{ 0, "const float lean = mtl_gloss_lean(blur, w), turn = 6.2831853f * (u + float(k) / float(MTL_GLOSS_RAYS));", "the rays do not lean by the blur, or all turn alike" },
	{ 0, "ray(o, normalize(out + n * max(0.02f - dot(out, n), 0.0f)), 0.0f, MTL_RTSUN_RANGE),\n\t\t\t\tdistance(p, v.eye.xyz), lean, gl.head, 0.0f,", "a ray goes into its face, or reads the lightmap without the head room, or a lamp that has its streak" },
	{ 0, "sum += c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.top);", "one ray brings back more than the top" },
	{ 0, "return sum / float(MTL_GLOSS_RAYS);", "the room is not the mean of its rays" },
	{ 0, "if (!mtl_gloss_sends(at.share))\n\t{\n\t\treturn was;", "a place without a share is not the picture it was" },
	{ 0, "const float3 dull = was.rgb * mtl_gloss_keep(at.share, at.damp);", "a place that mirrors keeps all its dull light" },
	{ 0, "verts, idx, g, brec, hits, skins) * at.share) * at.lift;", "the room is not by the share, or the mirror not lifted" },
	{ 0, "return float4(dull + add * mtl_gloss_fit(max(add.r, max(add.g, add.b)),\n\t\t\tmtl_gloss_room(mtl_material_top(1, v.sun.w) * gl.top, max(dull.r, max(dull.g, dull.b)))), was.a);", "the mirror passes the top of a wall by its class, or is cut channel by channel" },
};

static const char *
shader_broken(const char *kernel, const char *gloss)
{
	unsigned i;

	for (i = 0; i < sizeof(pins) / sizeof(pins[0]); i++)
	{
		if (count(pins[i].kernel ? kernel : gloss, pins[i].line) != 1)
		{
			return pins[i].why;
		}
	}

	/* the one test of the strength in the kernel, and the mirror's reads: the place's own picture, and no lightmap of its own */
	if ((count(kernel, "gl.") != 1) || (count(kernel, "gmap") != 2) || (count(gloss, ".read(") != 1) ||
		(count(gloss, "albedo.read(px).rgb") != 1) || (count(gloss, ".sample(") != 0))
	{
		return "the kernel reads the mirror's setting outside its one test, or the mirror reads more of the G-buffer than the place's picture";
	}

	return NULL;
}

/* one text in the place of another, once; 0 when it is not there once */
static int
mutate(const char *in, const char *from, const char *to)
{
	const char *at = strstr(in, from);

	if (!at || strstr(at + 1, from) || (strlen(in) + strlen(to) >= sizeof(work)))
	{
		return 0;
	}

	memcpy(work, in, (size_t)(at - in));
	strcpy(work + (at - in), to);
	strcat(work, at + strlen(from));
	return 1;
}

static void
test_shader(void)
{
	static const struct
	{
		int kernel;
		const char *from, *to, *why;
	} mutants[] = {
		{ 1, "if ((gl.strength > 0.0f) && (v.show == 0u))\n\t\t\t{\n\t\t\t\tlit = rm_rtgloss_light(", "if (v.show == 0u)\n\t\t\t{\n\t\t\t\tlit = rm_rtgloss_light(", "the mirror is not behind the one test of its strength, or shows in a development view" },
		{ 1, "if ((gl.strength > 0.0f) && (v.show == 0u))\n\t\t\t{\n\t\t\t\tlit = rm_rtgloss_light(", "if (gl.strength > 0.0f)\n\t\t\t{\n\t\t\t\tlit = rm_rtgloss_light(", "the mirror is not behind the one test of its strength, or shows in a development view" },
		{ 1, "float4 lit = float4(dull.rgb + gloss * min(1.0f, min(room.r, min(room.g, room.b))), dull.a);", "float4 lit = float4(dull.rgb * mtl_gloss_keep(gl.strength, 0.0f) + gloss * min(1.0f, min(room.r, min(room.g, room.b))), dull.a);", "the light without the mirror is not the line it was" },
		{ 1, "\t\t\tlight_out.write(lit, px);\n#else", "\t\t\tlight_out.write(lit * (1.0f + gl.strength), px);\n#else", "the kernel writes another light than the one it made" },
		{ 1, "const float3 room = max(float3(mtl_material_top(classed, v.sun.w)) - dull.rgb, 0.0f) / max(gloss, 0.0001f);", "const float3 room = max(float3(mtl_material_top(classed, v.sun.w)) - dull.rgb, 0.0f) / max(gloss, 0.0001f + gl.head * 0.0f);", "the kernel reads the mirror's setting outside its one test, or the mirror reads more of the G-buffer than the place's picture" },
		{ 1, "(v.bounce.z > 0.0f) ? v.bounce.z : 1.0f, 1.0f,\n\t\t\tstyles, ias, inst, tmat, ntris, self, atlas, verts, idx, g, brec, hits, skins);", "(v.bounce.z > 0.0f) ? v.bounce.z : 1.0f, 0.0f,\n\t\t\tstyles, ias, inst, tmat, ntris, self, atlas, verts, idx, g, brec, hits, skins);", "TASK432's mirror does not walk with the lightmap and the lamp as they are" },
		{ 1, "c += lit * atlas", "c += atlas", "the lightmap at a mirror ray's end is without its factor" },
		{ 1, "constant rm_gloss &gl [[buffer(20)]],", "constant rm_gloss &gl [[buffer(18)]],", "the kernel is not told the mirror at its index" },
		{ 0, "if (!(tri < gl.ntris))", "if (!(tri < 0xffffffffu))", "a place outside the map's table has a share" },
		{ 0, "(i < gl.nspots) && (i < MTL_GLOSS_SPOTS); i++)", "i < gl.nspots; i++)", "the damp places are read past their number or past the table's head" },
		{ 0, "(mtl_gloss_word_floor(word) && (n.z > 0.7f)) ?", "mtl_gloss_word_floor(word) ?", "what is no floor is damp" },
		{ 0, "mtl_gloss_stands(n.z), dot(n, normalize(v.eye.xyz - p)));", "1.0f, dot(n, normalize(v.eye.xyz - p)));", "a wall has a floor's share, or the share is without the slant" },
		{ 0, "at.lift = mtl_gloss_lift(mean);", "at.lift = mtl_gloss_lift(rm_rtgloss_lum(own));", "the mirror is lifted by a texel and not by the face's mean" },
		{ 0, " && (grid[q] < v.nlights) && (rays < MTL_GLOSS_LAMPS); q++)", " && (rays < MTL_GLOSS_LAMPS); q++)", "the streaks read lights past the view's, or trace more rays than their bound" },
		{ 0, " && (rays < MTL_GLOSS_LAMPS); q++)", "; q++)", "the streaks read lights past the view's, or trace more rays than their bound" },
		{ 0, "(l.spot.w == MTL_RTDIR_EMITTER) ? mtl_gloss_fade(l.pos.w / max(dist * dist, 1.0f)) : 1.0f;", "1.0f;", "a far lamp's streak ends in a line" },
		{ 0, "if (max(c.r, max(c.g, c.b)) > faint)", "if (max(c.r, max(c.g, c.b)) > 0.0f)", "a streak that the picture cannot show gets a ray" },
		{ 0, "MTL_GLOSS_FAINT * gl.top, styles, ias, inst,", "MTL_GLOSS_FAINT, styles, ias, inst,", "a streak is cut where the picture still shows it: the least is not in the view's own scale" },
		{ 0, "ntris, 0u) < 0.5f)) ? float3(0.0f) : c;", "ntris, 0u) < 0.5f)) ? c : c;", "a lamp behind a wall has a streak" },
		{ 0, "mtl_gloss_lean(blur, w), turn = 6.2831853f * (u + float(k) / float(MTL_GLOSS_RAYS));", "mtl_gloss_lean(blur, w), turn = 6.2831853f * u;", "the rays do not lean by the blur, or all turn alike" },
		{ 0, "\n\t\t\t\tdistance(p, v.eye.xyz), lean, gl.head, 0.0f,", "\n\t\t\t\tgl.head, 1.0f,", "a ray goes into its face, or reads the lightmap without the head room, or a lamp that has its streak" },
		{ 0, "sum += c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.top);", "sum += c;", "one ray brings back more than the top" },
		{ 0, "sum += c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.top);", "sum += c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.head);", "one ray brings back more than the top" },
		{ 0, "mtl_gloss_room(mtl_material_top(1, v.sun.w) * gl.top, max(dull.r,", "mtl_gloss_room(mtl_material_top(1, v.sun.w) * gl.head, max(dull.r,", "the mirror passes the top of a wall by its class, or is cut channel by channel" },
		{ 0, "if (!mtl_gloss_sends(at.share))\n\t{\n\t\treturn was;", "if (!mtl_gloss_sends(at.share))\n\t{\n\t\treturn was * mtl_gloss_keep(at.share, at.damp);", "a place without a share is not the picture it was" },
		{ 0, "const float3 dull = was.rgb * mtl_gloss_keep(at.share, at.damp);", "const float3 dull = was.rgb;", "a place that mirrors keeps all its dull light" },
		{ 0, "return float4(dull + add * mtl_gloss_fit(max(add.r, max(add.g, add.b)),", "return float4(dull + add * min(1.0f,", "the mirror passes the top of a wall by its class, or is cut channel by channel" },
		{ 0, "albedo.read(px).rgb,", "albedo.read(px).rgb * albedo.read(px + uint2(1u, 0u)).rgb,", "the kernel reads the mirror's setting outside its one test, or the mirror reads more of the G-buffer than the place's picture" },
	};
	const char *why;
	unsigned i;
	int refused = 0;

	CHECK(read_file("src/client/refresh/metal/rm_rtdir.metal", text, sizeof(text)));
	CHECK(read_file("src/client/refresh/metal/rm_rtgloss.h", own, sizeof(own)));
	why = shader_broken(text, own);

	if (why)
	{
		printf("gloss: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < sizeof(mutants) / sizeof(mutants[0]); i++)
	{
		why = mutate(mutants[i].kernel ? text : own, mutants[i].from, mutants[i].to) ?
			shader_broken(mutants[i].kernel ? work : text, mutants[i].kernel ? own : work) : NULL;

		if (!why || strcmp(why, mutants[i].why))
		{
			printf("gloss shader mutant %u: %s\n", i, why ? why : "not refused");
		}

		CHECK(why && !strcmp(why, mutants[i].why));
		refused += why && !strcmp(why, mutants[i].why);
	}

	printf("rm_gloss_test: %d shader mutants refused\n", refused);
}

int
main(void)
{
	test_strength();
	test_word();
	test_classes();
	test_share();
	test_streak();
	test_room();
	test_damp();
	test_shader();
	printf("rm_gloss_test: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
