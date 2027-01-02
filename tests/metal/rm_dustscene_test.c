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
 *
 * =======================================================================
 *
 * The host test of the scene's side of the dust in the air (r_rt_dust,
 * TASK443), over rm_dust.c itself with the map and the back end stubbed:
 * off leaves the air's view as it is, to the byte, and gives the back end
 * no speck; on, the air is uneven and the view has its specks, none in a
 * wall's solid, outside the map or in water, none for an eye under water,
 * none at strength 0, and never more than the limit. It is built and run
 * by tests/check-ref-metal.sh, which also checks that it fails the
 * mutants of rm_dust.c listed there.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/local.h"
#include "../../src/client/refresh/metal/header/rm_dust.h"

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

refimport_t ri;
refdef_t r_newrefdef;

/* the world view's rectangle in the frame, in pixels: rm_main.c's */
static int out_rows = 720;

int
RM_ViewOutRows(void)
{
	return out_rows;
}
model_t *r_worldmodel;
vec3_t vpn = { 1.0f, 0.0f, 0.0f };
static cvar_t zero, dust = { .name = "r_rt_dust" }, strength = { .name = "r_rt_dust_strength" };
static char asked[128];

static cvar_t *
t_cvar(const char *name, const char *value, int flags)
{
	snprintf(asked + strlen(asked), sizeof(asked) - strlen(asked), "%s=%s/%d ", name, value, flags);
	return !strcmp(name, "r_rt_dust") ? &dust : (!strcmp(name, "r_rt_dust_strength") ? &strength : &zero);
}

/* the map of the test: a wall's solid beyond x = 100, outside the map beyond y = 100, water under z = -40 */
static mleaf_t air_leaf, solid_leaf = { .contents = CONTENTS_SOLID }, out_leaf = { .cluster = -1 }, water_leaf = { .contents = CONTENTS_WATER },
	slime_leaf = { .contents = CONTENTS_SLIME };
static int leaf_asks, all_air;

mleaf_t *
Mod_PointInLeaf(const vec3_t p, mnode_t *node)
{
	(void)node;
	leaf_asks++;
	return all_air ? &air_leaf : (p[0] > 100.0f) ? &solid_leaf : ((p[1] > 100.0f) ? &out_leaf : ((p[2] < -80.0f) ? &slime_leaf : ((p[2] < -40.0f) ? &water_leaf : &air_leaf)));
}

/* what the back end was given last */
static int set_calls;
static unsigned got_n;
static mtl_dust_view_t got_view;
static mtl_dust_mote_t got[MTL_DUST_MAX];
static int got_null;

void
rmb_dust_set_view(const mtl_dust_view_t *d, const mtl_dust_mote_t *motes, unsigned n)
{
	set_calls++;
	got_n = n;
	got_null = !d;

	if (d)
	{
		got_view = *d;
	}

	if (motes && n && (n <= MTL_DUST_MAX))
	{
		memcpy(got, motes, n * sizeof(got[0]));
	}
}

int
main(void)
{
	static mnode_t node;
	static model_t world;
	rm_view_t view;
	mtl_rta_view_t a, was;
	unsigned i, bad = 0, far = 0;
	int k;

	ri.Cvar_Get = t_cvar;
	RM_Dust_Init();
	/* both settings, off and at strength 1, and not saved */
	CHECK(!strcmp(asked, "r_rt_dust=0/0 r_rt_dust_strength=1/0 "));

	memset(&view, 0, sizeof(view));
	view.vp.w = 1280;
	view.vp.h = 720;

	for (k = 0; k < 16; k++)
	{
		view.mvp[k] = (float)(k + 1);
	}

	world.nodes = &node;
	r_worldmodel = &world;
	r_newrefdef.fov_x = 90.0f;
	r_newrefdef.fov_y = 59.0f;
	r_newrefdef.time = 33.25f;
	out_rows = 720;
	memset(&a, 0, sizeof(a));
	a.sigma = 0.0015f;
	a.strength = 2.0f;
	a.reach = 1024.0f;
	a.keep = 0.5f;
	a.cool = 0.625f;
	was = a;

	/* off: the air's view is what it was, to the byte, and the back end has no speck */
	dust.value = 0;
	strength.value = 1;
	RM_Dust_View(&view, &a);
	CHECK(!memcmp(&a, &was, sizeof(a)));
	CHECK((set_calls == 1) && (got_n == 0) && got_null);
	CHECK(leaf_asks == 0);

	/* on: the air is uneven at this time, and nothing else of it has changed */
	dust.value = 1;
	RM_Dust_View(&view, &a);
	CHECK(a.haze == MTL_DUST_HAZE);
	CHECK(a.time == 33.25f);
	a.haze = a.time = 0;
	CHECK(!memcmp(&a, &was, sizeof(a)));

	/* and the view has its specks: a good number, below the limit, where the map has air */
	CHECK((set_calls == 2) && !got_null);
	CHECK((got_n > 100u) && (got_n <= MTL_DUST_MAX));
	CHECK(got_view.count == got_n);
	CHECK((got_view.strength == MTL_DUST_SHOW) && (got_view.time == 33.25f) && (got_view.height == 720.0f));
	CHECK(fabsf(got_view.focal - 360.0f / tanf(29.5f * (float)M_PI / 180.0f)) < 0.5f);
	CHECK(!memcmp(got_view.mvp, view.mvp, sizeof(view.mvp)));
	CHECK(got_view.scale == 1.0f);
	CHECK(got_view.cool == 0.625f);   /* TASK446: the specks' sun is as cold as the air's */
	CHECK(leaf_asks > (int)got_n);

	for (i = 0; i < got_n; i++)
	{
		bad += (got[i].x > 100.0f) || (got[i].y > 100.0f) || (got[i].z < -40.0f);
		far += (got[i].x < -20.0f) || (got[i].x * got[i].x + got[i].y * got[i].y + got[i].z * got[i].z >= MTL_DUST_FAR * MTL_DUST_FAR);
	}

	/* none in the wall, outside the map, in the water or the slime; none behind the eye or past the far end */
	CHECK(bad == 0u);
	CHECK(far == 0u);

	/* the same view again is the same list */
	{
		static mtl_dust_mote_t first[MTL_DUST_MAX];
		const unsigned n = got_n;

		memcpy(first, got, n * sizeof(got[0]));
		RM_Dust_View(&view, &a);
		CHECK((got_n == n) && !memcmp(first, got, n * sizeof(got[0])));
	}

	/* under a scaler the view is half the picture's size: the picture's own height and focal length, and the scale says so */
	out_rows = 1440;
	RM_Dust_View(&view, &a);
	CHECK(!got_null && (got_view.height == 1440.0f) && (got_view.scale == 0.5f));
	CHECK(fabsf(got_view.focal - 720.0f / tanf(29.5f * (float)M_PI / 180.0f)) < 1.0f);
	/* a rectangle smaller than the view it is drawn at is no scaler */
	out_rows = 360;
	RM_Dust_View(&view, &a);
	CHECK(!got_null && (got_view.height == 720.0f) && (got_view.scale == 1.0f));
	out_rows = 720;

	/* the strength is the player's, held to its end */
	strength.value = 100.0f;
	RM_Dust_View(&view, &a);
	CHECK(!got_null && (got_view.strength == MTL_DUST_STRENGTH_MAX * MTL_DUST_SHOW));

	/* at strength 0 no speck is made, and the air is uneven all the same */
	strength.value = 0;
	a = was;
	RM_Dust_View(&view, &a);
	CHECK((got_n == 0u) && got_null);
	CHECK(a.haze == MTL_DUST_HAZE);
	strength.value = 1;

	/* an eye under water sees none */
	r_newrefdef.rdflags = RDF_UNDERWATER;
	RM_Dust_View(&view, &a);
	CHECK((got_n == 0u) && got_null);
	r_newrefdef.rdflags = 0;

	/* the widest view there is, in a map that is all air: many more, and still within the limit */
	r_newrefdef.fov_x = 179.0f;
	r_newrefdef.fov_y = 179.0f;
	all_air = 1;
	RM_Dust_View(&view, &a);
	CHECK(!got_null && (got_n <= MTL_DUST_MAX) && (got_n > MTL_DUST_MAX / 2u));
	all_air = 0;

	/* no map, no dust; and the air is left as it is */
	r_worldmodel = NULL;
	a = was;
	RM_Dust_View(&view, &a);
	CHECK((got_n == 0u) && got_null && !memcmp(&a, &was, sizeof(a)));

	printf("rm_dustscene_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
