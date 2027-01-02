/*
 * tests/metal/rm_rtbody_test.c -- the rule of the player's own body in
 * the Ray traced look (TASK448, r_rt_body): the level and the two mask
 * bits of common/mtl_rtbody_math.h, which the shaders share, the list's
 * tail and the box of the carried light of header/rm_rtbody.h, and
 * rm_rt.c's instances with the level. Run by
 * tests/check-ref-metal.sh, which names the three files by -I so that a
 * mutant of each stands in its place. No SDL, no Metal, no game data.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/mtl_rtbody_math.h"
#include "header/rm_rtbody.h"
#include "header/rm_rt.h"
#include "common/mtl_rts_math.h"
#include "common/mtl_rtao_math.h"
#include "common/mtl_rtw_math.h"

/* src/common/shared/shared.c, linked for rm_pure.c, prints through the engine */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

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

/* every bit an instance had before the body: the shadows' two, AO's, the water's two */
#define T_OLD (MTL_RTS_MASK_OTHER | MTL_RTS_MASK_CARRIER | MTL_RTAO_MASK | MTL_RTW_MASK | MTL_RTW_MASK_MAP)

/* the setting's three levels, and no body in a look that is not Ray traced */
static void
test_level(void)
{
	CHECK(mtl_rtbody_level(0.0f, 1) == 0);
	CHECK(mtl_rtbody_level(0.99f, 1) == 0);
	CHECK(mtl_rtbody_level(-3.0f, 1) == 0);
	CHECK(mtl_rtbody_level(1.0f, 1) == 1);
	CHECK(mtl_rtbody_level(1.99f, 1) == 1);
	CHECK(mtl_rtbody_level(2.0f, 1) == 2);
	CHECK(mtl_rtbody_level(1000.0f, 1) == 2);
	CHECK(mtl_rtbody_level(1.0f, 0) == 0);
	CHECK(mtl_rtbody_level(2.0f, 0) == 0);
}

/* the body's bits are its own: no ray of before meets it, and its rays meet what they met */
static void
test_masks(void)
{
	unsigned level, old;

	CHECK((MTL_RTBODY_MASK_MIRROR != 0) && ((MTL_RTBODY_MASK_MIRROR & (MTL_RTBODY_MASK_MIRROR - 1)) == 0));
	CHECK((MTL_RTBODY_MASK_SHADOW != 0) && ((MTL_RTBODY_MASK_SHADOW & (MTL_RTBODY_MASK_SHADOW - 1)) == 0));
	CHECK(MTL_RTBODY_MASK_MIRROR != MTL_RTBODY_MASK_SHADOW);

	/* a mirror's walk: the wider mask only where the models have rows; with the body's rows alone, what it met before */
	CHECK(mtl_rtbody_walk(0x08u, 1, 0x04u) == 0x08u);
	CHECK(mtl_rtbody_walk(0x08u, 0, 0x04u) == 0x04u);
	CHECK(mtl_rtbody_walk(0x04u, 0, 0x04u) == 0x04u);   /* no table: the narrow one either way */
	CHECK(mtl_rtbody_walk(0x04u, 1, 0x04u) == 0x04u);
	CHECK(mtl_rtbody_mirror_ray(mtl_rtbody_walk(0x08u, 0, 0x04u)) == (0x04u | MTL_RTBODY_MASK_MIRROR));   /* and the body is met */
	CHECK(((MTL_RTBODY_MASK_MIRROR | MTL_RTBODY_MASK_SHADOW) & T_OLD) == 0);
	CHECK((MTL_RTBODY_MASK_MIRROR | MTL_RTBODY_MASK_SHADOW) <= 0xffu);   /* an instance has eight */

	CHECK(mtl_rtbody_inst_mask(0) == 0);
	CHECK(mtl_rtbody_inst_mask(1) == MTL_RTBODY_MASK_MIRROR);
	CHECK(mtl_rtbody_inst_mask(2) == (MTL_RTBODY_MASK_MIRROR | MTL_RTBODY_MASK_SHADOW));
	CHECK(mtl_rtbody_inst_mask(3) == mtl_rtbody_inst_mask(2));

	for (level = 0; level <= 2; level++)
	{
		const unsigned m = mtl_rtbody_inst_mask(level);

		/* each single bit of before, and all of them at once, pass the body */
		for (old = 1; old <= 0x10u; old <<= 1)
		{
			CHECK((m & old) == 0);
		}

		CHECK((m & T_OLD) == 0);

		/* a mirror's ray meets it from level 1 */
		CHECK(((mtl_rtbody_mirror_ray(MTL_RTAO_MASK) & m) != 0) == (level >= 1));

		/* a light's ray meets it at level 2, and never from the weapon in the hand */
		CHECK(((mtl_rtbody_shadow_ray(MTL_RTAO_MASK, 0) & m) != 0) == (level == 2));
		CHECK((mtl_rtbody_shadow_ray(MTL_RTAO_MASK, 1) & m) == 0);
	}

	/* what the rays met before, they meet: only the one bit is added */
	for (old = 0; old <= 0x3fu; old++)
	{
		CHECK(mtl_rtbody_mirror_ray(old) == (old | MTL_RTBODY_MASK_MIRROR));
		CHECK(mtl_rtbody_shadow_ray(old, 0) == (old | MTL_RTBODY_MASK_SHADOW));
		CHECK(mtl_rtbody_shadow_ray(old, 1) == old);
		CHECK(mtl_rtbody_shadow_ray(old, 7) == old);
	}
}

typedef struct
{
	float before[3];
	int flags;
	int after;
} t_ent;

/* the body is the list's tail and nothing else: at most MTL_RTBODY_MAX, behind every other entity */
static void
test_tail(void)
{
	static t_ent e[RM_MAX_ENTITIES];
	int i;

	memset(e, 0, sizeof(e));
	CHECK(RM_RTBODY_RF_VIEWERMODEL == RM_RT_RF_VIEWERMODEL);   /* shared.h's RF_VIEWERMODEL, as rm_rt.h has it */
	CHECK((RM_RTBODY_RF_BODY == RM_RT_RF_BODY) && !(RM_RTBODY_RF_BODY & 0x000fffff));   /* the client's mark, no bit of shared.h's list */

	for (i = 0; i < RM_MAX_ENTITIES; i++)
	{
		e[i].after = RM_RTBODY_RF_BODY;   /* a neighbour's bytes are not the flags */
		e[i].flags = 0x4 | 0x20;
	}

	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 0) == 0);
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), -5) == 0);
	CHECK(rm_rtbody_tail(NULL, sizeof(e[0]), 8) == 0);
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(int) - 1, 8) == 0);
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 8) == 0);

	e[7].flags |= RM_RTBODY_RF_BODY | RM_RTBODY_RF_VIEWERMODEL;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 8) == 1);
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 7) == 0);
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 9) == 0);   /* in the middle it is no tail */

	e[6].flags |= RM_RTBODY_RF_BODY | RM_RTBODY_RF_VIEWERMODEL;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 8) == 2);

	e[5].flags |= RM_RTBODY_RF_BODY | RM_RTBODY_RF_VIEWERMODEL;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 8) == MTL_RTBODY_MAX);
	CHECK(MTL_RTBODY_MAX == 2);

	/* a list of one, and the largest list the client has */
	e[0].flags = RM_RTBODY_RF_BODY | RM_RTBODY_RF_VIEWERMODEL;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 1) == 1);
	e[RM_MAX_ENTITIES - 1].flags = RM_RTBODY_RF_BODY | RM_RTBODY_RF_VIEWERMODEL;
	e[RM_MAX_ENTITIES - 2].flags = RM_RTBODY_RF_BODY | RM_RTBODY_RF_VIEWERMODEL;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), RM_MAX_ENTITIES) == 2);
	e[RM_MAX_ENTITIES - 1].flags = 0;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), RM_MAX_ENTITIES) == 0);

	/* an entity that a server flags RF_VIEWERMODEL is no tail, as the last of the list or before the body */
	e[RM_MAX_ENTITIES - 1].flags = RM_RTBODY_RF_VIEWERMODEL;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), RM_MAX_ENTITIES) == 0);
	e[RM_MAX_ENTITIES - 1].flags = 0x7fffffff & ~RM_RTBODY_RF_BODY;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), RM_MAX_ENTITIES) == 0);
	e[RM_MAX_ENTITIES - 1].flags = RM_RTBODY_RF_BODY | RM_RTBODY_RF_VIEWERMODEL;
	e[RM_MAX_ENTITIES - 2].flags = RM_RTBODY_RF_VIEWERMODEL;
	CHECK(rm_rtbody_tail(&e[0].flags, sizeof(e[0]), RM_MAX_ENTITIES) == 1);
}

/* the light of the player's own shot lies in the grown box, so that the carry rule lets its rays pass the body */
static void
test_reach(void)
{
	float mins[3] = { -16.0f, -16.0f, -24.0f }, maxs[3] = { 16.0f, 16.0f, 32.0f };

	rm_rtbody_reach(mins, maxs);
	CHECK((mins[0] == -16.0f - MTL_RTBODY_REACH) && (mins[1] == -16.0f - MTL_RTBODY_REACH) &&
		(mins[2] == -24.0f - MTL_RTBODY_REACH));
	CHECK((maxs[0] == 16.0f + MTL_RTBODY_REACH) && (maxs[1] == 16.0f + MTL_RTBODY_REACH) &&
		(maxs[2] == 32.0f + MTL_RTBODY_REACH));

	/* the client puts the flash 18 forward and 16 to the right of the entity's place, which a fast player is up to 30 ahead of */
	CHECK(hypotf(18.0f, 16.0f) + 30.0f < 16.0f + MTL_RTBODY_REACH);

	/* and a lamp of the room is not carried: the box stays near the body */
	CHECK(MTL_RTBODY_REACH <= 48.0f);
}

static unsigned
t_mask(const rm_rt_inst_t *in, unsigned carry)
{
	/* rmb_rt_frame's: the shadows', with AO's bit, with the reflections' bit; the body's own in their place */
	const unsigned ao = mtl_rtao_inst_mask(mtl_rts_inst_mask(carry), in->noao);

	return in->body ? mtl_rtbody_inst_mask(in->body) : mtl_rtw_inst_mask(ao, in->noao);
}

/* the instances with the level: only the body's two have it, and every other instance is as without them */
static void
test_instances(void)
{
	static rm_rt_ent_t e[RM_MAX_ENTITIES];
	static rm_rt_inst_t a[RM_RT_MAX_INSTANCES], b[RM_RT_MAX_INSTANCES];
	rm_rt_excl_t xa, xb;
	unsigned level;
	int i, na, nb;

	memset(e, 0, sizeof(e));

	for (i = 0; i < RM_MAX_ENTITIES; i++)
	{
		e[i].kind = RM_RT_ENT_ALIAS;
		e[i].model = 1 + i;
		e[i].alpha = 1;
		e[i].origin[0] = (float)i;
	}

	e[3].kind = RM_RT_ENT_BRUSH;
	e[3].flags = RM_RT_RF_VIEWERMODEL | RM_RT_RF_BODY;   /* a brush with the flags is never the body */
	e[5].flags = RM_RT_RF_VIEWERMODEL;   /* a model that a server flags is none either: AO rays pass it, as they always did */
	e[RM_MAX_ENTITIES - 3].flags = RM_RT_RF_VIEWERMODEL;   /* and so the last of the list before the body */
	e[RM_MAX_ENTITIES - 2].flags = RM_RT_RF_VIEWERMODEL | RM_RT_RF_BODY;
	e[RM_MAX_ENTITIES - 1].flags = RM_RT_RF_VIEWERMODEL | RM_RT_RF_BODY;

	/* the list without its tail, as every frame before had it */
	na = rm_rt_instances(e, RM_MAX_ENTITIES - 2, 1, 0, 0, a, RM_RT_MAX_INSTANCES, &xa);
	CHECK(na == RM_MAX_ENTITIES - 1);
	CHECK((a[5].ent == 4) && (a[6].ent == 5) && (a[5].noao == 0) && (a[6].noao == 1) && (a[na - 1].noao == 1));

	for (level = 0; level <= 2; level++)
	{
		memset(b, 0xff, sizeof(b));
		nb = rm_rt_instances_body(e, RM_MAX_ENTITIES, 1, 0, 0, level, b, RM_RT_MAX_INSTANCES, &xb);
		CHECK(nb == RM_RT_MAX_INSTANCES);
		CHECK(nb == na + 2);

		/* no other entity loses its place, and none has a level or another mask */
		for (i = 0; i < na; i++)
		{
			CHECK((b[i].ent == a[i].ent) && (b[i].model == a[i].model) && (b[i].noao == a[i].noao) && (b[i].body == 0));
			CHECK(!memcmp(b[i].xform, a[i].xform, sizeof(a[i].xform)));
			CHECK((t_mask(&b[i], 0) == t_mask(&a[i], 0)) && (t_mask(&b[i], 1) == t_mask(&a[i], 1)));
		}

		/* the body and its weapon, behind them */
		for (i = na; i < nb; i++)
		{
			CHECK(b[i].ent == RM_MAX_ENTITIES - 2 + (i - na));
			CHECK(b[i].body == level);
			CHECK(b[i].noao == 1);

			if (level)
			{
				CHECK(t_mask(&b[i], 0) == mtl_rtbody_inst_mask(level));
				CHECK(t_mask(&b[i], 1) == mtl_rtbody_inst_mask(level));   /* carried or not */
				CHECK((t_mask(&b[i], 0) & T_OLD) == 0);
			}
		}
	}

	/* the level 0 is rm_rt_instances itself */
	na = rm_rt_instances(e, RM_MAX_ENTITIES, 1, 0, 0, a, RM_RT_MAX_INSTANCES, &xa);
	nb = rm_rt_instances_body(e, RM_MAX_ENTITIES, 1, 0, 0, 0, b, RM_RT_MAX_INSTANCES, &xb);
	CHECK((na == nb) && !memcmp(&xa, &xb, sizeof(xa)));

	for (i = 0; (i < na) && (i < nb); i++)
	{
		CHECK((a[i].ent == b[i].ent) && (a[i].body == 0) && (b[i].body == 0) && (a[i].noao == b[i].noao));
	}
}

int
main(void)
{
	test_level();
	test_masks();
	test_tail();
	test_reach();
	test_instances();

	printf("rm_rtbody_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
