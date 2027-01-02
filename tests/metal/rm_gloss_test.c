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
 *
 * The host test of the blurred mirror on worn metal and floors
 * (r_rt_gloss, TASK430), over common/mtl_gloss_math.h, and over the text
 * of the shader's side (rm_rtgloss.h, and the lines of rm_rtdir.metal that
 * call it): what sends a ray and what sends none, how much of its mirror a
 * place shows by its polish and its slant, what one ray and one lamp may
 * bring, and that a strength of 0 leaves every number as it was. It is
 * built and run by tests/check-ref-metal.sh from the repository's top,
 * which also checks that it fails the mutants of the header listed there.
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

/* what the walls pack with, and the polish that the mirror reads back: r_material's strength changes neither */
static void
test_packs(void)
{
	int i;

	CHECK(mtl_gloss_packs(0.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_packs(0.0f, 1.0f) == 1.0f);
	CHECK(mtl_gloss_packs(0.0f, 0.01f) == 1.0f);
	CHECK(mtl_gloss_packs(0.5f, 0.0f) == 0.5f);
	CHECK(mtl_gloss_packs(0.5f, 2.0f) == 0.5f);
	CHECK(mtl_gloss_packs(2.0f, 1.0f) == 2.0f);
	CHECK(mtl_gloss_polish(0.5f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_polish(0.5f, -1.0f) == 0.0f);
	CHECK(near(mtl_gloss_polish(0.45f, 1.0f), 0.45f));
	CHECK(near(mtl_gloss_polish(0.225f, 0.5f), 0.45f));
	CHECK(near(mtl_gloss_polish(0.9f, 2.0f), 0.45f));
	CHECK(mtl_gloss_polish(1.0f, 0.5f) == 1.0f);
	CHECK(mtl_gloss_polish(7.0f, 1.0f) == 1.0f);

	/* every value that the attachment holds, at the three strengths: never outside 0 to 1 */
	for (i = 0; i < 256; i++)
	{
		const float a = (float)i / 255.0f;

		CHECK((mtl_gloss_polish(a, 0.5f) >= 0.0f) && (mtl_gloss_polish(a, 0.5f) <= 1.0f));
		CHECK(near(mtl_gloss_polish(a, 1.0f), a));
		CHECK(near(mtl_gloss_polish(a, 2.0f), 0.5f * a));
	}
}

/* the largest polish that a class has anywhere: its middle and all its spread, unstained, near */
static float
most_polish(int klass, float stained)
{
	const rm_material_shine_t *s = rm_material_shine(klass);

	return mtl_material_polish(s->mid, s->spread, s->stain, 1.0f, stained);
}

/* what sends a ray: a wall by its class past the step, with the setting on; rock, flesh, wood, concrete and rust send none */
static void
test_sends(void)
{
	static const int none[] = { RM_MATERIAL_UNKNOWN, RM_MATERIAL_ROCK, RM_MATERIAL_FLESH, RM_MATERIAL_WOOD, RM_MATERIAL_CONCRETE };
	static const int some[] = { RM_MATERIAL_BARE, RM_MATERIAL_PIPE, RM_MATERIAL_GRATE, RM_MATERIAL_FLOOR, RM_MATERIAL_PAINT };
	unsigned i;
	int a, w;

	CHECK(MTL_GLOSS_STEP == 0.25f);

	for (i = 0; i < sizeof(none) / sizeof(none[0]); i++)
	{
		CHECK(!mtl_gloss_sends(rm_material_shine(none[i])->width, most_polish(none[i], 0.0f), MTL_GLOSS_MOST));
	}

	for (i = 0; i < sizeof(some) / sizeof(some[0]); i++)
	{
		const rm_material_shine_t *s = rm_material_shine(some[i]);

		CHECK(mtl_gloss_sends(s->width, most_polish(some[i], 0.0f), 0.01f));
		CHECK(!mtl_gloss_sends(s->width, most_polish(some[i], 0.0f), 0.0f));
	}

	/* rust: a plate, a pipe, a grate or a floor that is stained through, at its middle, sends none */
	CHECK(!mtl_gloss_sends(MTL_MATERIAL_MIDDLE, mtl_material_polish(0.58f, 0.3f, 0.85f, 0.0f, 1.0f), MTL_GLOSS_MOST));
	CHECK(!mtl_gloss_sends(MTL_MATERIAL_NARROW, mtl_material_polish(0.6f, 0.28f, 0.6f, 0.0f, 1.0f), MTL_GLOSS_MOST));
	CHECK(!mtl_gloss_sends(MTL_MATERIAL_MIDDLE, mtl_material_polish(0.47f, 0.36f, 0.9f, 0.0f, 1.0f), MTL_GLOSS_MOST));
	CHECK(!mtl_gloss_sends(MTL_MATERIAL_WIDE, mtl_material_polish(0.45f, 0.4f, 0.7f, 0.0f, 1.0f), MTL_GLOSS_MOST));
	CHECK(!mtl_gloss_sends(MTL_MATERIAL_MIDDLE, most_polish(RM_MATERIAL_BARE, 1.0f), MTL_GLOSS_MOST));

	/* each value of the attachment, each width and no width: at and below the step none, above it one; off none; no class none */
	for (a = 0; a < 256; a++)
	{
		const float p = (float)a / 255.0f;

		for (w = -1; w <= MTL_MATERIAL_NARROW; w++)
		{
			CHECK(mtl_gloss_sends(w, p, 1.0f) == ((w >= 0) && (a >= 64)));
			CHECK(!mtl_gloss_sends(w, p, 0.0f));
			CHECK(!mtl_gloss_sends(w, p, -1.0f));
			CHECK(!mtl_gloss_sends(w, p, NAN));
		}
	}

	CHECK(!mtl_gloss_sends(MTL_MATERIAL_WIDE, NAN, 1.0f));
	CHECK(!mtl_gloss_sends(MTL_MATERIAL_WIDE, MTL_GLOSS_STEP, 1.0f));
}

/* how much of its mirror a place shows: by the polish with a slope at both ends, by the slant, by the setting, and never all */
static void
test_share(void)
{
	float p, last = 0.0f;
	int i;

	CHECK(mtl_gloss_smooth(0.0f) == 0.0f);
	CHECK(mtl_gloss_smooth(MTL_GLOSS_STEP) == 0.0f);
	CHECK(mtl_gloss_smooth(MTL_GLOSS_FULL) == 1.0f);
	CHECK(mtl_gloss_smooth(1.0f) == 1.0f);
	CHECK(near(mtl_gloss_smooth(0.5f * (MTL_GLOSS_STEP + MTL_GLOSS_FULL)), 0.5f));
	/* the slope at both ends: a hundredth of the way in is less than a thousandth of the way up */
	CHECK(mtl_gloss_smooth(MTL_GLOSS_STEP + 0.01f * (MTL_GLOSS_FULL - MTL_GLOSS_STEP)) < 0.001f);
	CHECK(mtl_gloss_smooth(MTL_GLOSS_FULL - 0.01f * (MTL_GLOSS_FULL - MTL_GLOSS_STEP)) > 0.999f);
	CHECK(MTL_GLOSS_FULL == 0.6f);

	for (i = 0; i <= 100; i++)
	{
		p = mtl_gloss_smooth((float)i / 100.0f);
		CHECK(p >= last);
		last = p;
	}

	/* the slant: next to nothing straight on, all of it along the face, and it only grows on the way */
	CHECK(mtl_gloss_slant(1.0f) == MTL_GLOSS_FRONT);
	CHECK(mtl_gloss_slant(2.0f) == MTL_GLOSS_FRONT);
	CHECK(mtl_gloss_slant(NAN) == MTL_GLOSS_FRONT);
	CHECK(MTL_GLOSS_FRONT <= 0.05f);
	CHECK(near(mtl_gloss_slant(0.0f), 1.0f));
	CHECK(near(mtl_gloss_slant(-1.0f), 1.0f));
	CHECK(near(mtl_gloss_slant(0.5f), MTL_GLOSS_FRONT + (1.0f - MTL_GLOSS_FRONT) * 0.25f));
	CHECK(mtl_gloss_slant(0.9f) < 0.05f);
	last = 0.0f;

	for (i = 100; i >= 0; i--)
	{
		p = mtl_gloss_slant((float)i / 100.0f);
		CHECK(p >= last);
		last = p;
	}

	/* the share: the three together, 0 for a strength of 0, twice for 2, and MTL_GLOSS_SHARE_MOST at most */
	CHECK(mtl_gloss_share(0.0f, 1.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_share(NAN, 1.0f, 0.0f) == 0.0f);
	CHECK(mtl_gloss_share(1.0f, MTL_GLOSS_STEP, 0.0f) == 0.0f);
	CHECK(near(mtl_gloss_share(1.0f, 0.425f, 0.5f), 0.5f * mtl_gloss_slant(0.5f)));
	CHECK(near(mtl_gloss_share(2.0f, 0.425f, 0.5f), mtl_gloss_slant(0.5f)));
	CHECK(near(mtl_gloss_share(0.5f, 1.0f, 0.5f), 0.5f * mtl_gloss_slant(0.5f)));
	CHECK(mtl_gloss_share(1.0f, 1.0f, 0.0f) == MTL_GLOSS_SHARE_MOST);
	CHECK(mtl_gloss_share(2.0f, 1.0f, 0.0f) == MTL_GLOSS_SHARE_MOST);
	CHECK(MTL_GLOSS_SHARE_MOST < 1.0f);
	/* a floor at one's feet (looked at from 60 degrees above it) shows less than a twelfth of its mirror at full polish */
	CHECK(mtl_gloss_share(1.0f, 1.0f, 0.8660254f) < 1.0f / 12.0f);
}

/* what it keeps of its dull light: all without a mirror, less with one, and never less than 1 - MTL_GLOSS_TAKES x the most */
static void
test_keep(void)
{
	CHECK(mtl_gloss_keep(0.0f) == 1.0f);
	CHECK(mtl_gloss_keep(-1.0f) == 1.0f);
	CHECK(mtl_gloss_keep(NAN) == 1.0f);
	CHECK(near(mtl_gloss_keep(0.5f), 1.0f - 0.5f * MTL_GLOSS_TAKES));
	CHECK(near(mtl_gloss_keep(1.0f), 1.0f - MTL_GLOSS_SHARE_MOST * MTL_GLOSS_TAKES));
	CHECK(near(mtl_gloss_keep(9.0f), 1.0f - MTL_GLOSS_SHARE_MOST * MTL_GLOSS_TAKES));
	CHECK(mtl_gloss_keep(1.0f) > 0.0f);
	CHECK((MTL_GLOSS_TAKES > 0.0f) && (MTL_GLOSS_TAKES <= 1.0f));
	/* a room whose walls are all as light: what the mirror adds is at most what it took plus the rest of the share */
	CHECK(mtl_gloss_keep(0.4f) + 0.4f <= 1.0f + 0.4f * (1.0f - MTL_GLOSS_TAKES) + 1e-6f);
}

/* the lift: a dark plate's mirror is as bright as what it shows, and a black texel's is held */
static void
test_lift(void)
{
	CHECK(near(mtl_gloss_lift(0.5f), 2.0f));
	CHECK(near(mtl_gloss_lift(0.25f), 4.0f));
	CHECK(near(mtl_gloss_lift(1.0f), 1.0f));
	CHECK(near(mtl_gloss_lift(0.0f), 1.0f / MTL_GLOSS_DARK));
	CHECK(near(mtl_gloss_lift(-1.0f), 1.0f / MTL_GLOSS_DARK));
	CHECK(near(mtl_gloss_lift(NAN), 1.0f / MTL_GLOSS_DARK));
	CHECK(near(mtl_gloss_lift(0.5f * MTL_GLOSS_DARK), 1.0f / MTL_GLOSS_DARK));
	CHECK(MTL_GLOSS_DARK >= 0.05f);
}

/* a lamp's smear: none without a mirror, by the share, widest and strongest low over the face, and never without end */
static void
test_lamp(void)
{
	float nh, last = 2.0f;
	int i, j;

	CHECK(mtl_gloss_lamp(0.0f, 0.5f) == 0.0f);
	CHECK(mtl_gloss_lamp(-1.0f, 0.5f) == 0.0f);
	CHECK(mtl_gloss_lamp(NAN, 0.5f) == 0.0f);
	CHECK(near(mtl_gloss_lamp(0.2f, 0.5f), MTL_GLOSS_LAMP * 0.2f * 2.0f));
	CHECK(near(mtl_gloss_lamp(0.4f, 0.5f), 2.0f * mtl_gloss_lamp(0.2f, 0.5f)));
	CHECK(near(mtl_gloss_lamp(0.2f, 0.0f), MTL_GLOSS_LAMP * 0.2f / MTL_GLOSS_DARK));

	/* the middle: 1 where the light and the eye are steep enough, more as they are low, MTL_GLOSS_LOW at most */
	CHECK(near(mtl_gloss_smear(1.0f, 0.5f, 0.5f, 0.6f), 1.0f));
	CHECK(near(mtl_gloss_smear(1.0f, 1.0f, 1.0f, 0.6f), 0.25f));
	CHECK(near(mtl_gloss_smear(1.0f, 0.25f, 0.5f, 0.6f), 2.0f));
	CHECK(near(mtl_gloss_smear(1.0f, 0.25f, 0.25f, 0.6f), 4.0f));
	CHECK(near(mtl_gloss_smear(1.0f, 0.1f, 0.1f, 0.6f), MTL_GLOSS_LOW));
	CHECK(near(mtl_gloss_smear(1.0f, 0.001f, 0.001f, 0.6f), MTL_GLOSS_LOW));
	CHECK(near(mtl_gloss_smear(1.0f, 0.5f, 0.0f, 0.6f), MTL_GLOSS_LOW));
	/* a light behind the face has none, and what is no number none */
	CHECK(mtl_gloss_smear(1.0f, 0.0f, 0.5f, 0.6f) == 0.0f);
	CHECK(mtl_gloss_smear(1.0f, -0.5f, 0.5f, 0.6f) == 0.0f);
	CHECK(mtl_gloss_smear(1.0f, NAN, 0.5f, 0.6f) == 0.0f);
	CHECK(mtl_gloss_smear(NAN, 0.5f, 0.5f, 0.6f) >= 0.0f);

	/* it falls from the middle, slower on a rougher face */
	for (i = 100; i >= 0; i--)
	{
		nh = mtl_gloss_smear((float)i / 100.0f, 0.5f, 0.5f, 0.6f);
		CHECK((nh <= last) && (nh >= 0.0f));
		last = nh;
	}

	CHECK(mtl_gloss_smear(0.95f, 0.5f, 0.5f, 0.7f) > mtl_gloss_smear(0.95f, 0.5f, 0.5f, 0.4f));
	CHECK(mtl_gloss_smear(0.95f, 0.5f, 0.5f, 0.4f) < 0.1f);
	CHECK(mtl_gloss_smear(0.95f, 0.5f, 0.5f, 0.7f) > 0.5f);

	/* every cosine with every other, and each roughness that a class has: a number from 0 to MTL_GLOSS_LOW */
	for (i = -2; i <= 12; i++)
	{
		for (j = -2; j <= 12; j++)
		{
			const float s = mtl_gloss_smear(1.0f - 0.01f * (float)(i + 2), 0.1f * (float)i, 0.1f * (float)j, 0.34f + 0.03f * (float)(j + 2));

			CHECK((s >= 0.0f) && (s <= MTL_GLOSS_LOW + 1e-4f));
		}
	}
}

/* the ray: how rough, how far it leans, and what it may bring back */
static void
test_ray(void)
{
	int w, i;

	for (w = MTL_MATERIAL_WIDE; w <= MTL_MATERIAL_NARROW; w++)
	{
		for (i = 0; i <= 10; i++)
		{
			const float r = mtl_gloss_rough(w, 0.1f * (float)i);

			CHECK((r >= MTL_GLOSS_ROUGH) && (r <= 0.75f));
			CHECK((r == MTL_GLOSS_ROUGH) || near(r, mtl_material_rough(w, 0.1f * (float)i)));
		}
	}

	/* a floor is rougher than a plate, and a plate than a pipe; the smoothest pipe is held at MTL_GLOSS_ROUGH */
	CHECK(mtl_gloss_rough(MTL_MATERIAL_WIDE, 0.5f) > mtl_gloss_rough(MTL_MATERIAL_MIDDLE, 0.5f));
	CHECK(mtl_gloss_rough(MTL_MATERIAL_MIDDLE, 0.5f) > mtl_gloss_rough(MTL_MATERIAL_NARROW, 0.5f));
	CHECK(mtl_gloss_rough(MTL_MATERIAL_NARROW, 1.0f) == MTL_GLOSS_ROUGH);
	CHECK(mtl_material_rough(MTL_MATERIAL_NARROW, 1.0f) < MTL_GLOSS_ROUGH);

	/* the lean: none for the first number, the square of the roughness at most, and MTL_GLOSS_LEAN at most */
	CHECK(mtl_gloss_lean(0.5f, 0.0f) == 0.0f);
	CHECK(near(mtl_gloss_lean(0.5f, 1.0f), 0.25f));
	CHECK(near(mtl_gloss_lean(0.5f, 0.25f), 0.125f));
	CHECK(near(mtl_gloss_lean(0.75f, 1.0f), MTL_GLOSS_LEAN));
	CHECK(near(mtl_gloss_lean(0.75f, 7.0f), MTL_GLOSS_LEAN));
	CHECK(mtl_gloss_lean(0.75f, -1.0f) == 0.0f);
	CHECK(mtl_gloss_lean(0.34f, 0.999f) < mtl_gloss_lean(0.5f, 0.999f));
	CHECK(MTL_GLOSS_LEAN <= 0.35f);

	/* what it brings: as it is below the top, the top above it with its colour, nothing for nothing; with the head room a sixteenth */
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
	{ 1, "constant rm_rtgloss_u &gl [[buffer(18)]],", "the kernel is not told the mirror" },
	{ 1, "const float smooth = (classed && (gl.strength > 0.0f)) ? rm_rtgloss_polish(albedo, lm, px, gl.packed) : 0.0f;", "a wall of no class, or the setting off, has a polish for the mirror" },
	{ 1, "const float mirrors = (mtl_gloss_sends(width, smooth, gl.strength) && (v.show == 0u)) ? mtl_gloss_share(gl.strength, smooth,", "a place below the step, or a development view, mirrors" },
	{ 1, "const float3 own = (mirrors > 0.0f) ? rm_rtgloss_own(albedo, px) : float3(0.0f);", "a place without a mirror reads its picture" },
	{ 1, "t.glint = mtl_gloss_lamp(mirrors, rm_rtgloss_lum(own));", "a lamp has no smear by the share" },
	{ 1, "t.rough = mtl_gloss_rough(width, smooth);", "the smear and the ray have not the class's roughness" },
	{ 1, "t.gain = (gl.alone > 0.0f) ? 0.0f : t.gain;", "packed for the mirror alone, a class has TASK451's highlight" },
	{ 1, "const float4 dull = float4(((gl.alone > 0.0f) ? rm_rtdir_out_open(lamps, open + bounce, v.show, v.sun.w) : flat).rgb *\n\t\t\t\t\tmtl_gloss_keep(mirrors), flat.a);", "a place that mirrors keeps all its dull light, or one packed for the mirror alone is darkened as TASK451's" },
	{ 1, "if (mirrors > 0.0f)\n\t\t\t{\n\t\t\t\tconst float3 p = rm_rtdir_position(v, px, d);\n\n\t\t\t\tgloss += rm_rtgloss_add(gl, rm_rtgloss_ray(v, gl, px, p, t.bent, t.rough, styles,", "a place without a share sends a ray" },
	{ 1, "\tif (t.glint > 0.0f) \\\n\t{ \\\n\t\tt.sum += (e) * (t.glint * mtl_gloss_smear(dot(t.bent, normalize(normalize(dir) + normalize(v.eye.xyz - p))), dot(t.bent, normalize(dir)), \\\n\t\t\t\tdot(t.bent, normalize(v.eye.xyz - p)), t.rough)); \\\n\t}\n", "a light's highlight is without the smear" },
	{ 0, "if ((hit.type == intersection_type::none) || (inst[2 * hit.instance_id] == 0xffffffffu))\n\t\t{\n\t\t\treturn float3(0.0f);", "a monster in the mirror is no dark shape" },
	{ 0, "const float lean = mtl_gloss_lean(rough, w), turn = 6.2831853f * u;", "the ray does not lean by the roughness" },
	{ 0, "dir = (in < 0.02f) ? normalize(dir + n * (0.02f - in)) : dir;", "a ray goes into its wall" },
	{ 0, "c += atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb * gl.head *", "the lightmap at the ray's end is without the head room" },
	{ 0, "return c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.head);", "one ray brings back more than the top" },
	{ 0, "const float3 add = seen * (share * mtl_gloss_lift(rm_rtgloss_lum(own)));", "the mirror is as dark as its plate" },
	{ 0, "const float3 room = max(float3(mtl_material_top(1, lim) * gl.head) - dull, 0.0f) / max(add, 0.0001f);", "the mirror passes the top of a wall by its class" },
	{ 0, "return add * min(1.0f, min(room.r, min(room.g, room.b)));", "the mirror is cut channel by channel" },
	{ 0, "if (mtl_material_width(lm.read(at).a) >= 0)", "a place of no class counts into the polish" },
	{ 0, "sum += mtl_gloss_polish(mtl_material_unpack(albedo.read(at).a), packed);", "the polish is not the one packed" },
	{ 0, "return (n > 0.0f) ? sum / n : 0.0f;", "the polish is no mean of the places about" },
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

	/* the mirror's reads of the G-buffer are these three and no other; its ray reads the one lightmap */
	if ((count(gloss, ".read(") != 3) || (count(gloss, "lm.read(at).a") != 1) || (count(gloss, "albedo.read(at).a") != 1) ||
		(count(gloss, "albedo.read(px).rgb") != 1) || (count(gloss, ".sample(") != 1))
	{
		return "the mirror reads more of the G-buffer than its three";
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
		{ 1, "(classed && (gl.strength > 0.0f)) ? rm_rtgloss_polish(", "classed ? rm_rtgloss_polish(", "a wall of no class, or the setting off, has a polish for the mirror" },
		{ 1, "(mtl_gloss_sends(width, smooth, gl.strength) && (v.show == 0u)) ?", "(v.show == 0u) ?", "a place below the step, or a development view, mirrors" },
		{ 1, "(mirrors > 0.0f) ? rm_rtgloss_own(albedo, px) : float3(0.0f);", "rm_rtgloss_own(albedo, px);", "a place without a mirror reads its picture" },
		{ 1, "t.gain = (gl.alone > 0.0f) ? 0.0f : t.gain;", "", "packed for the mirror alone, a class has TASK451's highlight" },
		{ 1, "\t\t\t\t\tmtl_gloss_keep(mirrors), flat.a);", "\t\t\t\t\t1.0f, flat.a);", "a place that mirrors keeps all its dull light, or one packed for the mirror alone is darkened as TASK451's" },
		{ 1, "((gl.alone > 0.0f) ? rm_rtdir_out_open(lamps, open + bounce, v.show, v.sun.w) : flat).rgb", "flat.rgb", "a place that mirrors keeps all its dull light, or one packed for the mirror alone is darkened as TASK451's" },
		{ 1, "if (mirrors > 0.0f)\n\t\t\t{\n\t\t\t\tconst float3 p = rm_rtdir_position(v, px, d);", "{\n\t\t\t\tconst float3 p = rm_rtdir_position(v, px, d);", "a place without a share sends a ray" },
		{ 1, "t.glint * mtl_gloss_smear(", "t.gain * mtl_gloss_smear(", "a light's highlight is without the smear" },
		{ 0, " || (inst[2 * hit.instance_id] == 0xffffffffu))\n\t\t{\n\t\t\treturn float3(0.0f);", ")\n\t\t{\n\t\t\treturn float3(0.0f);", "a monster in the mirror is no dark shape" },
		{ 0, "mtl_gloss_lean(rough, w)", "w", "the ray does not lean by the roughness" },
		{ 0, ".rgb * gl.head *", ".rgb *", "the lightmap at the ray's end is without the head room" },
		{ 0, "return c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.head);", "return c;", "one ray brings back more than the top" },
		{ 0, "(share * mtl_gloss_lift(rm_rtgloss_lum(own)))", "share", "the mirror is as dark as its plate" },
		{ 0, "float3(mtl_material_top(1, lim) * gl.head)", "float3(lim)", "the mirror passes the top of a wall by its class" },
		{ 0, "min(1.0f, min(room.r, min(room.g, room.b)))", "min(float3(1.0f), room)", "the mirror is cut channel by channel" },
		{ 0, "if (mtl_material_width(lm.read(at).a) >= 0)", "if (lm.read(at).a >= 0.0f)", "a place of no class counts into the polish" },
		{ 0, "return albedo.read(px).rgb;", "return albedo.read(px).rgb * albedo.read(px + uint2(1u, 0u)).rgb;", "the mirror reads more of the G-buffer than its three" },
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
	test_packs();
	test_sends();
	test_share();
	test_keep();
	test_lift();
	test_lamp();
	test_ray();
	test_shader();
	printf("rm_gloss_test: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
