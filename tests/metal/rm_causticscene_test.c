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
 * The host test of the scene's side of the ripples of light under water
 * (r_rt_caustics, TASK440), over rm_caustic.c itself with the map and the
 * back end stubbed: off asks the map nothing and gives the back end no
 * view; on, each triangle of a water's level top has its word and no other
 * face's has: not slime's, lava's, mud's, a fall's, one with a wall or more
 * water over it, nor one that is no liquid; and a file's numbers that point
 * outside the map's tables are left out. Built and run by
 * tests/check-ref-metal.sh, which also checks that it fails the mutants of
 * rm_caustic.c listed there.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/local.h"
#include "../../src/client/refresh/metal/header/rm_caustic.h"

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
model_t *r_worldmodel;
static cvar_t setting = { .name = "r_rt_caustics" };
static char asked[64];
static int no_water, leaf_asks;

void
Com_Printf(const char *fmt, ...)
{
	(void)fmt;
}

static cvar_t *
t_cvar(const char *name, const char *value, int flags)
{
	snprintf(asked, sizeof(asked), "%s=%s/%d", name, value, flags);
	return &setting;
}

float
RM_Effect(const cvar_t *v)
{
	return v->value;
}

int
RM_RTSun_ViewNoWater(void)
{
	return no_water;
}

int
rm_rt_range(unsigned long first_index, unsigned long num_indices, unsigned long nindices, unsigned long *first, unsigned long *ntris)
{
	if ((first_index % 3) || (first_index > nindices) || (num_indices > nindices - first_index))
	{
		return 0;
	}

	*first = first_index / 3;
	*ntris = num_indices / 3;
	return 1;
}

long
rm_bmodel_headnode(long firstnode, long numnodes)
{
	return ((firstnode >= 0) && (firstnode < numnodes)) ? firstnode : -1;
}

/* the test's map: face i lies about x = 100 i; what is under and over it is that of its row */
#define FACES 14

typedef struct
{
	int flags, under, over;
	float nz;
	const char *name;
	unsigned want;      /* the kind of its word */
	const char *what;
} row_t;

static const row_t rows[FACES] = {
	{ SURF_WARP, CONTENTS_WATER, 0, 1, "textures/e1u1/bluwter.wal", MTL_CTC_STILL, "still water" },
	{ SURF_WARP, CONTENTS_SLIME, 0, 1, "textures/e1u1/sewer1.wal", MTL_CTC_NONE, "slime" },
	{ SURF_WARP, CONTENTS_LAVA, 0, 1, "textures/e1u1/brlava.wal", MTL_CTC_NONE, "lava" },
	{ SURF_WARP, CONTENTS_WATER | CONTENTS_SLIME, 0, 1, "textures/e1u1/bluwter.wal", MTL_CTC_NONE, "water with slime in it" },
	{ SURF_WARP, 0, 0, 1, "textures/e1u1/bluwter.wal", MTL_CTC_NONE, "no water under it" },
	{ SURF_WARP, CONTENTS_WATER, CONTENTS_WATER, 1, "textures/e1u1/bluwter.wal", MTL_CTC_NONE, "more water over it" },
	{ SURF_WARP, CONTENTS_WATER, CONTENTS_SOLID, 1, "textures/e1u1/bluwter.wal", MTL_CTC_NONE, "a wall over it" },
	{ SURF_WARP, CONTENTS_WATER, 0, 0, "textures/e1u1/bluwter.wal", MTL_CTC_NONE, "a fall" },
	{ 0, CONTENTS_WATER, 0, 1, "textures/e1u1/floor1_1.wal", MTL_CTC_NONE, "a floor" },
	{ SURF_WARP, CONTENTS_WATER, 0, 1, "textures/e2u1/mud1_1.wal", MTL_CTC_NONE, "mud" },
	{ SURF_WARP | SURF_FLOWING, CONTENTS_WATER, 0, 1, "textures/e1u1/bluwter.wal", MTL_CTC_FLOWS, "flowing water" },
	{ SURF_WARP, CONTENTS_WATER, 0, -1, "textures/e1u1/bluwter.wal", MTL_CTC_STILL, "still water, its plane turned round" },
	{ SURF_WARP, CONTENTS_WATER, 0, 1, "textures/e1u1/bluwter.wal", MTL_CTC_NONE, "its vertices outside the map's" },
	{ SURF_WARP, CONTENTS_WATER, 0, 1, "textures/e1u1/bluwter.wal", MTL_CTC_NONE, "its triangles outside the map's" }
};

#define HEIGHT(i) (10.0f * (float)((i) ^ 1))   /* not in their order: the last water is not the highest */

static mleaf_t leaf;
static float level[FACES];   /* how high each face lies */

mleaf_t *
Mod_PointInLeaf(const vec3_t p, mnode_t *node)
{
	const int i = (int)floorf(p[0] / 100.0f + 0.5f);

	(void)node;
	leaf_asks++;
	CHECK((i >= 0) && (i < FACES));
	leaf.contents = (p[2] < level[i]) ? rows[i].under : rows[i].over;
	return &leaf;
}

/* what the back end was given last */
static int set_calls, view_calls, closed, have_view;
static unsigned words[2 * FACES];
static unsigned long nwords;
static mtl_ctc_view_t got;

int
rmb_caustic_set_water(const unsigned *w, unsigned long n)
{
	set_calls++;
	nwords = w ? n : 0;

	if (w && (n <= 2 * FACES))
	{
		memcpy(words, w, n * sizeof(*w));
	}

	return 1;
}

void
rmb_caustic_set_view(const mtl_ctc_view_t *v)
{
	view_calls++;
	have_view = v != NULL;

	if (v)
	{
		got = *v;
	}
}

void
rmb_caustic_close(void)
{
	closed++;
}

int
main(void)
{
	static mnode_t node;
	static rm_wvert_t verts[4 * FACES];
	static rm_surfrec_t recs[FACES];
	static msurface_t faces[FACES];
	static mtexinfo_t tex[FACES];
	static image_t images[FACES];
	static cplane_t planes[FACES];
	static rm_world_t world;
	static model_t map, subs[2];
	rm_view_t view;
	int i, k;

	ri.Cvar_Get = t_cvar;
	RM_Caustic_Init();
	CHECK(!strcmp(asked, "r_rt_caustics=0/1"));   /* off, and saved */

	for (i = 0; i < FACES; i++)
	{
		level[i] = HEIGHT(i);

		for (k = 0; k < 4; k++)
		{
			verts[4 * i + k].pos[0] = 100.0f * (float)i + ((k & 1) ? 20.0f : -20.0f);
			verts[4 * i + k].pos[1] = (k & 2) ? 20.0f : -20.0f;
			verts[4 * i + k].pos[2] = HEIGHT(i);
		}

		planes[i].normal[2] = rows[i].nz;
		snprintf(images[i].name, sizeof(images[i].name), "%s", rows[i].name);
		tex[i].flags = rows[i].flags;
		tex[i].image = &images[i];
		tex[i].vecs[0][1] = 2.0f;   /* a flowing one goes along y */
		faces[i].plane = &planes[i];
		faces[i].texinfo = &tex[i];
		faces[i].first_vertex = 4 * (unsigned)i;
		faces[i].num_vertices = 4;
		recs[i].first_index = 6 * (unsigned)i;
		recs[i].num_indices = 6;
	}

	faces[12].num_vertices = 4 * FACES;
	recs[13].num_indices = 60;
	world.verts = verts;
	world.recs = recs;
	world.size.verts = 4 * FACES;
	world.size.surfs = FACES;
	world.size.indices = 6 * FACES;
	map.world = &world;
	map.surfaces = faces;
	map.numsurfaces = FACES;
	map.nodes = &node;
	map.numnodes = 1;
	map.submodels = subs;
	map.numsubmodels = 1;
	subs[0].nummodelsurfaces = FACES + 3;   /* more than the map has */
	r_worldmodel = &map;
	memset(&view, 0, sizeof(view));
	view.vp.w = 1280;
	view.vp.h = 720;
	r_newrefdef.fov_y = 90;
	r_newrefdef.time = MTL_CTC_LOOP + 5.0f;

	/* off: the map is asked nothing, no table, no view */
	RM_Caustic_Map();
	RM_Caustic_View(&view);
	CHECK(!leaf_asks && !set_calls && !have_view && !closed && (view_calls == 1));
	setting.value = NAN;
	RM_Caustic_View(&view);
	setting.value = -1;
	RM_Caustic_View(&view);
	CHECK(!leaf_asks && !set_calls && !have_view);

	/* on: the table once for the map, and the view's numbers */
	setting.value = 1;
	RM_Caustic_View(&view);
	RM_Caustic_View(&view);
	CHECK((set_calls == 1) && have_view && (nwords == 2 * FACES));
	CHECK((got.strength == 1.0f) && (got.time == 5.0f) && (fabsf(got.pixel - 2.0f / 720.0f) < 1.0e-6f));
	CHECK(got.high == HEIGHT(10));

	for (i = 0; i < FACES; i++)
	{
		for (k = 0; k < 2; k++)
		{
			checks++;

			if ((words[2 * i + k] & 15u) != rows[i].want)
			{
				failures++;
				printf("FAIL %s: triangle %d has the word %u\n", rows[i].what, k, words[2 * i + k]);
			}
		}
	}

	CHECK((fabsf(mtl_ctc_flow(words[20], 0)) < 0.001f) && (mtl_ctc_flow(words[20], 1) == 1.0f));

	setting.value = 50;
	RM_Caustic_View(&view);
	CHECK(got.strength == MTL_CTC_MOST);

	/* a view that can show no water, and no world */
	no_water = 1;
	RM_Caustic_View(&view);
	CHECK(!have_view);
	no_water = 0;
	RM_Caustic_View(&view);
	CHECK(have_view);
	r_worldmodel = NULL;
	RM_Caustic_View(&view);
	CHECK(!have_view);
	r_worldmodel = &map;

	/* off again: the table goes, once; on again: it is made anew */
	setting.value = 0;
	RM_Caustic_View(&view);
	RM_Caustic_View(&view);
	CHECK(!have_view && (closed == 1) && (set_calls == 1));
	setting.value = 1;
	RM_Caustic_View(&view);
	CHECK(have_view && (set_calls == 2));

	/* water of a brush entity may be at any height */
	map.numsubmodels = 2;
	subs[0].nummodelsurfaces = 1;
	subs[1].firstmodelsurface = 11;
	subs[1].nummodelsurfaces = 1;
	RM_Caustic_Map();
	RM_Caustic_View(&view);
	CHECK((set_calls == 3) && (got.high == MTL_CTC_ANYWHERE) && words[0] && !words[20] && words[22]);

	/*
	 * Water that flows one way keeps its flow; one that is partly still, or flows two ways, has the still pattern
	 * as a whole, or its lines stop at the edge between two faces. Face 0 is still, 10 flows along y, and 11 here too
	 */
	map.numsubmodels = 1;
	subs[0].nummodelsurfaces = FACES;
	tex[11].flags |= SURF_FLOWING;

	for (i = 0; i < 7; i++)
	{
		static const struct { float z0, z10, z11; int along, kind0, kind10, kind11; } waters[7] = {
			{ 10, 300, 300, 1, MTL_CTC_STILL, MTL_CTC_FLOWS, MTL_CTC_FLOWS },       /* two faces that flow the same way */
			{ 10, 300, 300, 0, MTL_CTC_STILL, MTL_CTC_STILL, MTL_CTC_STILL },       /* and not the same way */
			{ 300, 300, 200, 1, MTL_CTC_STILL, MTL_CTC_STILL, MTL_CTC_FLOWS },      /* a current in still water */
			{ 300, 100, 300, 1, MTL_CTC_STILL, MTL_CTC_FLOWS, MTL_CTC_STILL },      /* and another water between them in the map's order */
			{ 300, 300.5f, 301, 1, MTL_CTC_STILL, MTL_CTC_STILL, MTL_CTC_STILL },   /* as good as level */
			{ 300, 302, 302, 1, MTL_CTC_STILL, MTL_CTC_FLOWS, MTL_CTC_FLOWS },      /* a step between them */
			{ 300, 300, 300, 1, MTL_CTC_STILL, MTL_CTC_FLOWS, MTL_CTC_FLOWS }       /* still water of another model */
		};

		for (k = 0; k < 4; k++)
		{
			verts[k].pos[2] = waters[i].z0;
			verts[40 + k].pos[2] = waters[i].z10;
			verts[44 + k].pos[2] = waters[i].z11;
		}

		if (i == 6)
		{
			map.numsubmodels = 2;
			subs[0].firstmodelsurface = 1;
			subs[0].nummodelsurfaces = FACES - 1;
			subs[1].firstmodelsurface = 0;
			subs[1].nummodelsurfaces = 1;
		}

		tex[11].vecs[0][0] = waters[i].along ? 0.0f : 2.0f;
		tex[11].vecs[0][1] = waters[i].along ? 2.0f : 0.0f;
		level[0] = waters[i].z0;
		level[10] = waters[i].z10;
		level[11] = waters[i].z11;
		RM_Caustic_Map();
		RM_Caustic_View(&view);
		checks++;

		if (((words[0] & 15u) != (unsigned)waters[i].kind0) || ((words[20] & 15u) != (unsigned)waters[i].kind10) ||
			((words[22] & 15u) != (unsigned)waters[i].kind11) || (words[1] != words[0]) || (words[21] != words[20]))
		{
			failures++;
			printf("FAIL water %d: the words %u %u %u\n", i, words[0], words[20], words[22]);
		}
	}

	for (k = 0; k < 4; k++)
	{
		verts[k].pos[2] = HEIGHT(0);
		verts[40 + k].pos[2] = HEIGHT(10);
		verts[44 + k].pos[2] = HEIGHT(11);
	}

	level[0] = HEIGHT(0);
	level[10] = HEIGHT(10);
	level[11] = HEIGHT(11);
	tex[11].flags = rows[11].flags;
	subs[0].firstmodelsurface = 0;
	subs[0].nummodelsurfaces = 1;
	subs[1].firstmodelsurface = 11;

	/* one whose tree is not in the map is left out */
	subs[1].firstnode = 7;
	RM_Caustic_Map();
	RM_Caustic_View(&view);
	CHECK((got.high == HEIGHT(0)) && words[0] && !words[22]);

	/* a map without water: no view, and it is not looked through again */
	map.numsubmodels = 1;
	subs[0].firstmodelsurface = 1;
	subs[0].nummodelsurfaces = 2;
	RM_Caustic_Map();
	RM_Caustic_View(&view);
	i = leaf_asks;
	RM_Caustic_View(&view);
	CHECK(!have_view && !nwords && (leaf_asks == i));

	printf("rm_causticscene_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
