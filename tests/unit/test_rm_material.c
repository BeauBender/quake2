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
 * TASK451: a wall's class by its texture's name and what its draw is
 * told, src/client/refresh/metal/rm_material.c. The arithmetic of the
 * shine itself, common/mtl_material_math.h, is held by
 * tests/metal/rm_rtdir_test.c, where the check can put a mutant in its
 * place.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_material_math.h"
#include "../../src/client/refresh/metal/header/rm_material.h"

TEST(rm_material_knows_a_wall_by_its_name)
{
	/* one of each class, as the first two units have them */
	T_EQ_INT(rm_material_class("textures/e1u1/metal3_5.wal"), RM_MATERIAL_BARE);
	T_EQ_INT(rm_material_class("textures/e1u2/box3_3.wal"), RM_MATERIAL_PAINT);
	T_EQ_INT(rm_material_class("textures/e1u1/pip01_4.wal"), RM_MATERIAL_PIPE);
	T_EQ_INT(rm_material_class("textures/e1u2/grate1_4.wal"), RM_MATERIAL_GRATE);
	T_EQ_INT(rm_material_class("textures/e1u1/floor3_1.wal"), RM_MATERIAL_FLOOR);
	T_EQ_INT(rm_material_class("textures/e1u1/c_met8_2.wal"), RM_MATERIAL_CONCRETE);
	T_EQ_INT(rm_material_class("textures/e1u1/flat1_1.wal"), RM_MATERIAL_CONCRETE);
	T_EQ_INT(rm_material_class("textures/e1u1/grey_p1_3.wal"), RM_MATERIAL_BARE);
	T_EQ_INT(rm_material_class("textures/e1u2/mvr1_2.wal"), RM_MATERIAL_PAINT);
	T_EQ_INT(rm_material_class("textures/e1u1/doorbot.wal"), RM_MATERIAL_BARE);
	T_EQ_INT(rm_material_class("textures/e1u2/keydran1_1.wal"), RM_MATERIAL_PAINT);
	T_EQ_INT(rm_material_class("textures/e1u1/rocks19_1.wal"), RM_MATERIAL_ROCK);
	T_EQ_INT(rm_material_class("textures/e2u2/flesh1_1.wal"), RM_MATERIAL_FLESH);
	T_EQ_INT(rm_material_class("textures/e1u1/crate1_1.wal"), RM_MATERIAL_WOOD);

	/* any extension, none, and any case: r_retexturing draws a .tga or a .png under the name */
	T_EQ_INT(rm_material_class("textures/E1U1/METAL3_5.tga"), RM_MATERIAL_BARE);
	T_EQ_INT(rm_material_class("textures/e1u1/metal3_5"), RM_MATERIAL_BARE);
	T_EQ_INT(rm_material_class("textures/e1u1/Floor3_1.PNG"), RM_MATERIAL_FLOOR);

	/* the game's animated pictures: the frame's sign does not count */
	T_EQ_INT(rm_material_class("textures/e1u1/+0cgrate2_1.wal"), RM_MATERIAL_GRATE);
	T_EQ_INT(rm_material_class("textures/e1u1/+1comp10_1.wal"), RM_MATERIAL_PAINT);
}

TEST(rm_material_takes_the_longest_family_and_no_longer_name)
{
	/* a family is a whole word: "metal" is not that of a name that goes on with a letter */
	T_EQ_INT(rm_material_class("textures/e1u2/metals_1.wal"), RM_MATERIAL_BARE);       /* its own row */
	T_EQ_INT(rm_material_class("textures/mod/metallic1.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/mod/pipeline.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/mod/rocket1_1.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/e1u1/metal.wal"), RM_MATERIAL_BARE);
	T_EQ_INT(rm_material_class("textures/e1u1/metal_3.wal"), RM_MATERIAL_BARE);

	/* the longer of two families that fit: "pip" and "pipe", "rock" and "rocks", "grate" and "ggrate" */
	T_EQ_INT(rm_material_class("textures/e1u1/pipe1_4.wal"), RM_MATERIAL_PIPE);
	T_EQ_INT(rm_material_class("textures/e1u1/ggrate7_1.wal"), RM_MATERIAL_GRATE);
	T_EQ_INT(rm_material_class("textures/e1u1/c_met51a.wal"), RM_MATERIAL_CONCRETE);

	/* a row with a number is one picture: red1_2 is a row of red pipes among the painted panels of "red" */
	T_EQ_INT(rm_material_class("textures/e1u1/red1_2.wal"), RM_MATERIAL_PIPE);
	T_EQ_INT(rm_material_class("textures/e1u1/red1_3.wal"), RM_MATERIAL_PAINT);
	T_EQ_INT(rm_material_class("textures/e1u1/red1_21.wal"), RM_MATERIAL_PAINT);
	T_EQ_INT(rm_material_class("textures/e1u1/red1_2a.wal"), RM_MATERIAL_PAINT);

	/* what no row names stays without a class: lamps, the sky, water, a mod's own names, and what is no wall's path */
	T_EQ_INT(rm_material_class("textures/e1u1/baselt_2.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/e1u1/sky1.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/e1u1/bluwter.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/mod/no_such_name.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/e1u1/.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/e1u1/+0.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("textures/"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("models/metal3_5.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class("metal3_5.wal"), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class(""), RM_MATERIAL_UNKNOWN);
	T_EQ_INT(rm_material_class(NULL), RM_MATERIAL_UNKNOWN);
}

TEST(rm_material_rock_flesh_and_wood_never_shine)
{
	static const int dull[] = { RM_MATERIAL_UNKNOWN, RM_MATERIAL_ROCK, RM_MATERIAL_FLESH, RM_MATERIAL_WOOD, -1, RM_MATERIAL_CLASSES, 1000 };
	static const int shines[] = { RM_MATERIAL_BARE, RM_MATERIAL_PAINT, RM_MATERIAL_PIPE, RM_MATERIAL_GRATE, RM_MATERIAL_FLOOR, RM_MATERIAL_CONCRETE };
	int i, k;

	for (i = 0; i < (int)(sizeof(dull) / sizeof(dull[0])); i++)
	{
		const rm_material_shine_t *s = rm_material_shine(dull[i]);

		T_CHECK((s->mid == 0.0f) && (s->spread == 0.0f));

		/* whatever its picture: the brightest worn texel of a class without polish has none */
		T_CHECK(mtl_material_polish(s->mid * RM_MATERIAL_MOST, s->spread * RM_MATERIAL_MOST, s->stain, 1.0f, 0.0f) == 0.0f);
	}

	for (i = 0; i < (int)(sizeof(shines) / sizeof(shines[0])); i++)
	{
		const rm_material_shine_t *s = rm_material_shine(shines[i]);

		T_CHECK((s->mid > 0.0f) && (s->mid < 1.0f) && (s->spread > 0.0f) && (s->stain >= 0.0f) && (s->stain <= 1.0f));
		T_CHECK((s->width >= MTL_MATERIAL_WIDE) && (s->width <= MTL_MATERIAL_NARROW));
		/* a worn place shines more than its dirt, and a stain never more than what has none */
		T_CHECK(mtl_material_polish(s->mid, s->spread, s->stain, 1.0f, 0.0f) > mtl_material_polish(s->mid, s->spread, s->stain, -1.0f, 0.0f));
		T_CHECK(mtl_material_polish(s->mid, s->spread, s->stain, 0.0f, 1.0f) <= mtl_material_polish(s->mid, s->spread, s->stain, 0.0f, 0.0f));
		T_CHECK(strcmp(rm_material_name(shines[i]), rm_material_name(RM_MATERIAL_UNKNOWN)));

		/* the classes take the light differently: no two with the same numbers */
		for (k = 0; k < i; k++)
		{
			const rm_material_shine_t *o = rm_material_shine(shines[k]);

			T_CHECK((o->mid != s->mid) || (o->spread != s->spread) || (o->stain != s->stain) || (o->width != s->width));
			T_CHECK(strcmp(rm_material_name(shines[i]), rm_material_name(shines[k])));
		}
	}

	/* wide on a rough face and narrow on a smooth one */
	T_EQ_INT(rm_material_shine(RM_MATERIAL_CONCRETE)->width, MTL_MATERIAL_WIDE);
	T_EQ_INT(rm_material_shine(RM_MATERIAL_FLOOR)->width, MTL_MATERIAL_WIDE);
	T_EQ_INT(rm_material_shine(RM_MATERIAL_PIPE)->width, MTL_MATERIAL_NARROW);
	T_CHECK(rm_material_shine(RM_MATERIAL_BARE)->mid > rm_material_shine(RM_MATERIAL_PAINT)->mid);
	T_CHECK(rm_material_shine(RM_MATERIAL_PAINT)->mid > rm_material_shine(RM_MATERIAL_CONCRETE)->mid);
	T_EQ_STR(rm_material_name(-1), "unknown");
	T_EQ_STR(rm_material_name(RM_MATERIAL_CLASSES), "unknown");
}

TEST(rm_material_blurred_level_covers_the_same_of_any_picture)
{
	/* the game's own: a texel a unit, so 8 units are the level of an eighth */
	T_CHECK(rm_material_level(64, 64) == 3.0f);
	T_CHECK(rm_material_level(128, 128) == 3.0f);
	T_CHECK(rm_material_level(16, 16) == 3.0f);
	/* a finer picture of the same wall (r_retexturing, upscale_textures): as many levels further */
	T_CHECK(rm_material_level(256, 64) == 5.0f);
	T_CHECK(rm_material_level(1024, 128) == 6.0f);
	/* a wall smaller than 8 units ends at its last level, of one texel */
	T_CHECK(rm_material_level(4, 4) == 2.0f);
	T_CHECK(rm_material_level(1, 1) == 0.0f);
	T_CHECK(rm_material_level(2, 64) == 0.0f);      /* coarser than the level already */
	/* no size: no level, and no endless loop */
	T_CHECK(rm_material_level(0, 64) == 0.0f);
	T_CHECK(rm_material_level(64, 0) == 0.0f);
	T_CHECK(rm_material_level(-64, 64) == 0.0f);
	T_CHECK(rm_material_level(64, -1) == 0.0f);
	T_CHECK(rm_material_level(0x7fffffff, 1) <= 31.0f);
}

TEST(rm_material_tells_the_draw_its_class_or_nothing)
{
	const rm_material_shine_t *bare = rm_material_shine(RM_MATERIAL_BARE);
	float w[6], none[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

	rm_material_wall("textures/e1u1/metal3_5.wal", 64, 64, 64, 64, 1.0f, w);
	T_CHECK((w[0] == bare->mid) && (w[1] == bare->spread) && (w[2] == bare->stain) && (w[3] == 3.0f) && (w[4] == (float)bare->width));

	/* the strength moves the polish, not the share of a stain; it ends at RM_MATERIAL_MOST */
	rm_material_wall("textures/e1u1/metal3_5.wal", 64, 64, 256, 256, 0.5f, w);
	T_CHECK((w[0] == bare->mid * 0.5f) && (w[1] == bare->spread * 0.5f) && (w[2] == bare->stain) && (w[3] == 5.0f));
	rm_material_wall("textures/e1u1/metal3_5.wal", 64, 64, 64, 64, 100.0f, w);
	T_CHECK((w[0] == bare->mid * RM_MATERIAL_MOST) && (w[1] == bare->spread * RM_MATERIAL_MOST));

	/* the longer side says the level: 64x128 */
	rm_material_wall("textures/e1u1/metal2_1.wal", 64, 128, 256, 512, 1.0f, w);
	T_CHECK(w[3] == 5.0f);

	/* what stays dull is told nothing: a class that never shines, no class, no strength, no size */
	memset(w, 1, sizeof(w));
	rm_material_wall("textures/e1u1/rocks19_1.wal", 64, 64, 64, 64, 1.0f, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
	memset(w, 1, sizeof(w));
	rm_material_wall("textures/mod/no_such_name.wal", 64, 64, 64, 64, 1.0f, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
	memset(w, 1, sizeof(w));
	rm_material_wall(NULL, 64, 64, 64, 64, 1.0f, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
	memset(w, 1, sizeof(w));
	rm_material_wall("textures/e1u1/metal3_5.wal", 64, 64, 64, 64, 0.0f, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
	memset(w, 1, sizeof(w));
	rm_material_wall("textures/e1u1/metal3_5.wal", 64, 64, 64, 64, -1.0f, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
	memset(w, 1, sizeof(w));
	rm_material_wall("textures/e1u1/metal3_5.wal", 64, 64, 64, 64, NAN, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
	memset(w, 1, sizeof(w));
	rm_material_wall("textures/e1u1/metal3_5.wal", 0, 64, 64, 64, 1.0f, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
	memset(w, 1, sizeof(w));
	rm_material_wall("textures/e1u1/metal3_5.wal", 64, 64, 64, 0, 1.0f, w);
	T_CHECK(!memcmp(w, none, sizeof(w)));
}
