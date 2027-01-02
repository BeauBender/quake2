/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * Host test of the questions rm_rtsunscene.c asks the map (TASK420): can a
 * sun ray of this view meet the sky, can this view show water. The file is
 * linked whole and driven as the renderer drives it (RM_RTSun_Init,
 * _Frame, _View, _ViewNoWater), on small maps made here: boxes for leaves,
 * a visibility table the test sets and brush entities. The first answer is
 * read off the view handed to the back end (dir[3]).
 *
 * A map is told from the one before by the world's slot and the
 * registration sequence; a renderer start sets the sequence back, so the
 * first maps of two starts agree in both.
 *
 * Run from the repository's top directory (scripts/rt/sun-angles.txt is
 * built into the file) by tests/check-ref-metal.sh, with the sanitizers and
 * with mutants it must fail.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <stdlib.h>

#include "header/local.h"
#include "header/rm_rt.h"
#include "header/rm_rtsun.h"
#include "header/rm_rtsunscene.h"
#include "header/rm_rtaoscene.h"
#include "header/rm_gbufscene.h"
#include "header/rm_rtscene.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtfx.h"

static int checks, failures;
static const char *what = "";

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s (%s)\n", __FILE__, __LINE__, #cond, what); \
		} \
	} while (0)

/* ---- the renderer's side ---- */

model_t *r_worldmodel;
int r_viewcluster, r_viewcluster2, registration_sequence;
refdef_t r_newrefdef;
refimport_t ri;
cplane_t frustum[4];

static cvar_t c_cull, c_novis, c_lockpvs, c_fullbright, c_znear;
cvar_t *r_cull = &c_cull, *r_novis = &c_novis, *r_lockpvs = &c_lockpvs, *r_fullbright = &c_fullbright, *gl_znear = &c_znear;

static char angles[32];             /* r_rt_sun_angles */
static float low;                   /* r_rt_sun_low */
static float cull_x = 1e9f, cull_z = 1e9f;   /* the frustum: a box that begins at this x, or this z, or beyond is outside */
static byte *sees;                  /* clusters x clusters: b is in a's visibility set */
static int nclusters, rows;         /* rows: the visibility rows asked for */
static int handed;                  /* a view was handed over */
static rm_rtsun_view_t got;

static cvar_t *
t_cvar(const char *name, const char *value, int flags)
{
	static cvar_t pool[16];
	static char names[16][32];
	int i;

	(void)flags;

	for (i = 0; (i < 16) && names[i][0] && strcmp(names[i], name); i++)
	{
	}

	if (i == 16)
	{
		abort();
	}

	snprintf(names[i], sizeof(names[i]), "%s", name);
	pool[i].name = names[i];
	pool[i].string = !strcmp(name, "r_rt_sun_angles") ? angles : (char *)value;
	pool[i].value = !strcmp(name, "r_rt_sun") ? 1.0f : !strcmp(name, "r_rt_sun_low") ? low : (float)atof(value);
	return &pool[i];
}

static cvar_t *
t_cvar_set(const char *name, const char *value)
{
	return t_cvar(name, value, 0);
}

float RM_Effect(const cvar_t *cv) { return cv->value; }
const char *RM_EffectString(const cvar_t *cv) { return cv->string; }
void R_Printf(int level, const char *msg, ...) { (void)level; (void)msg; }
void Com_Printf(const char *msg, ...) { (void)msg; }
void RM_GB_TargetSize(int *w, int *h) { *w = *h = 64; }
void RM_OptCost_Add(int effect, double ms) { (void)effect; (void)ms; }
const rm_rtt_view_t *RM_RTT_ViewFor(const rm_view_t *view) { (void)view; return NULL; }
float RM_RT_StageAsked(void) { return 0; }
void RM_RT_UpFrame(int effect, unsigned long frame, unsigned div, unsigned long tw, unsigned long th, unsigned long w,
		unsigned long h, unsigned long fallbacks)
{ (void)effect; (void)frame; (void)div; (void)tw; (void)th; (void)w; (void)h; (void)fallbacks; }

int
RM_SkyMeans(float (*means)[3], int *have)
{
	memset(means, 0, 6 * sizeof(*means));
	memset(have, 0, 6 * sizeof(*have));
	return 0;
}

int rmb_rtsun_open(char *err, size_t errlen) { (void)err; (void)errlen; return 1; }
int rm_rtfx_is_switch(const char *name) { (void)name; return 0; }
void rmb_rtsun_close(void) {}
int rmb_rtsun_prepare(unsigned long w, unsigned long h, unsigned div) { (void)w; (void)h; (void)div; return 1; }
int rmb_rtsun_ran(void) { return 0; }
int rmb_rtsun_scale_reset(void) { return 0; }
int rmb_rtsun_set_stage(int render) { (void)render; return 0; }
int rmb_rtsun_stats(rm_rtsun_stats_t *s, int cap) { (void)s; (void)cap; return 0; }
int rmb_rtsun_temporal(const rm_rtt_view_t *t, unsigned long w, unsigned long h) { (void)t; (void)w; (void)h; return 0; }

void
rmb_rtsun_set_view(const rm_rtsun_view_t *v)
{
	handed = v != NULL;

	if (v)
	{
		got = *v;
	}
}

qboolean
R_CullBox(vec3_t mins, vec3_t maxs, cplane_t *f)
{
	(void)maxs;
	(void)f;
	return (mins[0] >= cull_x) || (mins[2] >= cull_z);
}

/* one row for every caller, written anew by each call, as rm_model.c's */
const byte *
Mod_ClusterPVS(int cluster, const model_t *m)
{
	static byte row[MAX_MAP_LEAFS / 8];
	int i;

	(void)m;
	rows++;
	memset(row, 0, (size_t)(nclusters + 7) / 8);

	for (i = 0; i < nclusters; i++)
	{
		if (!sees || sees[cluster * nclusters + i])
		{
			row[i >> 3] |= (byte)(1 << (i & 7));
		}
	}

	return row;
}

/* ---- a map ---- */

static model_t slot;                /* the world's, always the same one */
static dvis_t vis;
static mtexinfo_t t_wall, t_sky = { .flags = SURF_SKY }, t_warp = { .flags = SURF_WARP };
static msurface_t f_wall = { .texinfo = &t_wall }, f_sky = { .texinfo = &t_sky }, f_warp = { .texinfo = &t_warp },
	f_turb = { .texinfo = &t_wall, .flags = SURF_DRAWTURB };
static msurface_t *m_wall[1] = { &f_wall }, *m_sky[1] = { &f_sky }, *m_warp[1] = { &f_warp }, *m_turb[1] = { &f_turb };
static entity_t ent;
static model_t ent_model;

/* a triangle of the sky and one of the wall, for the map's share of sky */
static void
world_make(void)
{
	static rm_wvert_t v[3];
	static unsigned idx[6] = { 0, 1, 2, 0, 1, 2 };
	static rm_surfrec_t recs[2];
	static rm_world_t w;
	static model_t sub;

	v[1].pos[0] = v[2].pos[1] = 100;
	recs[0].num_indices = recs[1].num_indices = 3;
	recs[1].first_index = 3;
	recs[0].texflags = SURF_SKY;
	w.size.surfs = 2;
	w.size.verts = 3;
	w.size.indices = 6;
	w.verts = v;
	w.indices = idx;
	w.recs = recs;
	sub.numindices = 6;
	slot.world = &w;
	slot.numsubmodels = 1;
	slot.submodels = &sub;
}

/* n leaves in a row along x, 64 units a side with no gap, a cluster each, none seeing another; a wall in each */
static void
map_load(const char *name, int n)
{
	int i;

	free(slot.leafs);
	free(sees);
	memset(&slot, 0, sizeof(slot));
	snprintf(slot.name, sizeof(slot.name), "maps/%s.bsp", name);
	slot.type = mod_brush;
	slot.leafs = calloc((size_t)n, sizeof(mleaf_t));
	slot.numleafs = n;
	slot.vis = &vis;
	vis.numclusters = nclusters = n;
	sees = (n <= 4096) ? calloc((size_t)n, (size_t)n) : NULL;   /* NULL: every cluster sees every one */
	world_make();

	for (i = 0; i < n; i++)
	{
		mleaf_t *l = &slot.leafs[i];

		l->cluster = i;
		l->minmaxs[0] = (float)(64 * i);
		l->minmaxs[3] = (float)(64 * i + 64);
		l->minmaxs[4] = l->minmaxs[5] = 64;
		l->firstmarksurface = m_wall;
		l->nummarksurfaces = 1;

		if (sees)
		{
			sees[i * n + i] = 1;
		}
	}

	r_worldmodel = &slot;
	r_viewcluster = r_viewcluster2 = 0;
	r_newrefdef.num_entities = 0;
	registration_sequence++;    /* R_BeginImageRegistration */
	what = name;
}

static void
see(int a, int b)
{
	sees[a * nclusters + b] = sees[b * nclusters + a] = 1;
}

/* leaf i, moved to begin at x and z */
static void
leaf_at(int i, float x, float z)
{
	slot.leafs[i].minmaxs[0] = x;
	slot.leafs[i].minmaxs[3] = x + 64;
	slot.leafs[i].minmaxs[2] = z;
	slot.leafs[i].minmaxs[5] = z + 64;
}

/* the renderer starts, or starts again: R_InitImages and the effects' table */
static void
start(void)
{
	rmb_caps_t caps;

	memset(&caps, 0, sizeof(caps));
	caps.raytracing = 1;
	registration_sequence = 1;
	RM_RTSun_Shutdown();
	RM_RTSun_Init(&caps);
}

/* the frame's view: 1 when no sun ray can meet the sky, -1 when no view was handed over */
static int
no_sky(const char *pitch_yaw)
{
	static const float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	rm_view_t view;

	memset(&view, 0, sizeof(view));
	memcpy(view.world, id, sizeof(id));
	memcpy(view.proj, id, sizeof(id));
	view.vp.w = view.vp.h = 64;
	snprintf(angles, sizeof(angles), "%s", pitch_yaw);
	handed = 0;
	RM_RTSun_Frame(&r_newrefdef, 1);
	RM_RTSun_View(&view);
	return handed ? (got.dir[3] > 0.0f) : -1;
}

static void
entity(modtype_t type, msurface_t *faces, int n)
{
	memset(&ent_model, 0, sizeof(ent_model));
	ent_model.type = type;
	ent_model.surfaces = faces;
	ent_model.nummodelsurfaces = n;
	ent.model = &ent_model;
	r_newrefdef.entities = &ent;
	r_newrefdef.num_entities = 1;
}

#define UP "90 0"

/* ---- the cases ---- */

/* the first maps of two starts: one slot, one sequence number, two answers */
static void
test_restart(void)
{
	const model_t *was;
	int seq;

	start();
	map_load("closed", 4);
	CHECK(no_sky(UP) == 1);
	CHECK(RM_RTSun_ViewNoWater() == 1);
	was = r_worldmodel;
	seq = registration_sequence;

	start();
	map_load("open", 4);
	slot.leafs[0].firstmarksurface = m_sky;
	CHECK((r_worldmodel == was) && (registration_sequence == seq));
	CHECK(no_sky(UP) == 0);

	/* the water's question asked first, with the sun's marks of the map before */
	start();
	map_load("wet", 4);
	slot.leafs[0].firstmarksurface = m_warp;
	CHECK((r_worldmodel == was) && (registration_sequence == seq));
	CHECK(RM_RTSun_ViewNoWater() == 0);

	/* and the next map of one start */
	map_load("closed", 4);
	CHECK(RM_RTSun_ViewNoWater() == 1);
	CHECK(no_sky(UP) == 1);
	map_load("open", 4);
	slot.leafs[0].firstmarksurface = m_sky;
	CHECK(no_sky(UP) == 0);

	/* a large map, then a small one under another sun: the large one's list of leaves is no index into it */
	start();
	map_load("large", 4000);

	for (seq = 0; seq < 4000; seq++)
	{
		slot.leafs[seq].firstmarksurface = m_sky;
	}

	CHECK(no_sky(UP) == 0);
	start();
	map_load("small", 4);
	CHECK(no_sky("55 45") == 1);
}

/* where a leaf's sky counts: in the visibility set, over the leaf toward the sun, for a leaf that is in the view */
static void
test_sky(void)
{
	start();
	map_load("over", 3);
	leaf_at(1, 0, 640);
	slot.leafs[1].firstmarksurface = m_sky;
	CHECK(no_sky(UP) == 1);         /* not in the set */
	map_load("over2", 3);
	leaf_at(1, 0, 640);
	slot.leafs[1].firstmarksurface = m_sky;
	see(0, 1);
	CHECK(no_sky("0 90") == 0);     /* the leaf with the sky is in the view, and sees its own */
	cull_z = 640;                   /* it is above the view from here on */
	CHECK(no_sky(UP) == 0);
	CHECK(no_sky("0 90") == 1);     /* another direction: the ray goes along y, below it */
	CHECK(no_sky(UP) == 0);         /* and back */
	r_viewcluster = -1;
	CHECK(no_sky("0 90") == 0);
	r_viewcluster = 0;
	c_novis.value = 1;
	CHECK(no_sky("0 90") == 0);
	c_novis.value = 0;
	c_lockpvs.value = 1;
	CHECK(no_sky("0 90") == 0);
	c_lockpvs.value = 0;
	CHECK(no_sky("0 90") == 1);
	slot.vis = NULL;
	CHECK(no_sky("0 90") == 0);
	cull_z = 1e9f;

	/* the leaf below the sky is seen from the eye's: in the view, outside it, and from the second cluster */
	map_load("beside", 4);
	leaf_at(3, 64, 640);
	slot.leafs[3].firstmarksurface = m_sky;
	see(1, 3);
	CHECK(no_sky(UP) == 1);
	see(0, 1);
	CHECK(no_sky(UP) == 0);
	cull_x = 64;
	CHECK(no_sky(UP) == 1);
	c_cull.value = 0;               /* r_cull 0: nothing is outside */
	CHECK(no_sky(UP) == 0);
	c_cull.value = 1;
	cull_x = 1e9f;
	r_viewcluster = r_viewcluster2 = 2;
	CHECK(no_sky(UP) == 1);
	r_viewcluster2 = 1;
	CHECK(no_sky(UP) == 0);

	/* water between: the set ends at it and the ray does not, so the leaf at it counts */
	map_load("pool", 3);
	leaf_at(1, 0, 64);
	slot.leafs[1].contents = CONTENTS_WATER;
	CHECK(no_sky(UP) == 0);
	CHECK(RM_RTSun_ViewNoWater() == 0);
	slot.leafs[1].contents = 0;
	registration_sequence++;
	CHECK(no_sky(UP) == 1);
	CHECK(RM_RTSun_ViewNoWater() == 1);
}

/* a brush entity is in no leaf: its sky lights a pixel and its water shows wherever the entity is */
static void
test_entities(void)
{
	msurface_t faces[3] = { f_wall, f_wall, f_wall };

	start();
	map_load("entity", 4);
	entity(mod_brush, faces, 3);
	CHECK(no_sky(UP) == 1);
	CHECK(RM_RTSun_ViewNoWater() == 1);
	faces[2] = f_sky;
	CHECK(no_sky(UP) == 0);
	CHECK(RM_RTSun_ViewNoWater() == 1);
	ent_model.nummodelsurfaces = 2;     /* the face is another model's */
	CHECK(no_sky(UP) == 1);
	ent_model.firstmodelsurface = 2;
	ent_model.nummodelsurfaces = 1;
	CHECK(no_sky(UP) == 0);
	faces[2] = f_warp;
	CHECK(no_sky(UP) == 1);
	CHECK(RM_RTSun_ViewNoWater() == 0);
	faces[2] = f_turb;
	CHECK(RM_RTSun_ViewNoWater() == 0);
	entity(mod_brush, NULL, 3);
	CHECK(no_sky(UP) == 0);
	CHECK(RM_RTSun_ViewNoWater() == 0);
	entity(mod_alias, NULL, 0);
	CHECK(no_sky(UP) == 1);
	ent.model = NULL;
	CHECK(no_sky(UP) == 1);
	r_newrefdef.num_entities = 0;
	CHECK(no_sky(UP) == 1);

	map_load("turb", 4);
	slot.leafs[0].firstmarksurface = m_turb;
	CHECK(RM_RTSun_ViewNoWater() == 0);
	CHECK(no_sky(UP) == 1);
}

/* the bound of the work: a map above it by any of its terms has no answer, and no row of it is read */
static void
test_bound(void)
{
	static msurface_t *many[65535];
	int i;

	for (i = 0; i < 65535; i++)
	{
		many[i] = &f_wall;
	}

	/* the most leaves and faces of a map file, one cluster */
	start();
	map_load("faces", 65536);
	vis.numclusters = nclusters = 1;

	for (i = 0; i < 65536; i++)
	{
		slot.leafs[i].cluster = 0;
		slot.leafs[i].firstmarksurface = many;
		slot.leafs[i].nummarksurfaces = 65535;
	}

	rows = 0;
	CHECK(no_sky(UP) == 0);
	CHECK(RM_RTSun_ViewNoWater() == 0);
	CHECK(rows == 0);

	/* the same leaves with a face each are below it */
	for (i = 0; i < 65536; i++)
	{
		slot.leafs[i].nummarksurfaces = 1;
	}

	registration_sequence++;
	CHECK(no_sky(UP) == 1);
	CHECK(rows > 0);

	/* the most leaves and clusters: a row of 8192 bytes for every leaf, and no leaf with sky */
	map_load("rows", 65536);
	rows = 0;
	CHECK(no_sky(UP) == 0);
	CHECK(RM_RTSun_ViewNoWater() == 0);
	CHECK(rows == 0);

	/* a map of an ordinary size has its answer */
	map_load("ordinary", 4000);
	CHECK(no_sky(UP) == 1);

	/* leaves with sky by leaves */
	map_load("boxes", 16384);
	vis.numclusters = nclusters = 1;

	for (i = 0; i < 16384; i++)
	{
		slot.leafs[i].cluster = 0;
		slot.leafs[i].firstmarksurface = (i < 8192) ? m_sky : m_wall;
	}

	slot.leafs[0].firstmarksurface = m_wall;
	rows = 0;
	CHECK(no_sky(UP) == 0);
	CHECK(rows == 0);

	/* leaves of water by leaves, the water far off and in no cluster, so that it lists none */
	map_load("water", 16384);
	vis.numclusters = nclusters = 1;

	for (i = 0; i < 16384; i++)
	{
		slot.leafs[i].cluster = (i < 8192) ? 0 : -1;
		slot.leafs[i].contents = (i < 8192) ? 0 : CONTENTS_WATER;
		leaf_at(i, (float)(64 * (i & 255)), (i < 8192) ? 0 : 8192);
	}

	CHECK(no_sky(UP) == 0);
	CHECK(RM_RTSun_ViewNoWater() == 0);
}

/* the water's question: the second cluster, the cvars that end the visibility's word, and each contents that does */
static void
test_water(void)
{
	static const int odd[6] = { CONTENTS_WINDOW, CONTENTS_AUX, CONTENTS_LAVA, CONTENTS_SLIME, CONTENTS_WATER, CONTENTS_MIST };
	int i;

	start();
	map_load("second", 4);
	slot.leafs[1].firstmarksurface = m_warp;
	r_viewcluster = r_viewcluster2 = 2;
	CHECK(RM_RTSun_ViewNoWater() == 1);
	c_novis.value = 1;
	CHECK(RM_RTSun_ViewNoWater() == 0);
	c_novis.value = 0;
	c_lockpvs.value = 1;
	CHECK(RM_RTSun_ViewNoWater() == 0);
	c_lockpvs.value = 0;
	r_viewcluster2 = 1;
	CHECK(RM_RTSun_ViewNoWater() == 0);

	for (i = 0; i < 6; i++)
	{
		map_load("odd", 3);
		leaf_at(1, 0, 64);
		slot.leafs[1].contents = odd[i];
		CHECK(no_sky(UP) == 0);
		CHECK(RM_RTSun_ViewNoWater() == 0);
	}
}

/* 1 when the layers' sun (RM_RTSun_View) and the direct light's (RM_RTSun_Primary) both stand at pitch yaw */
static int
sun_stands(float pitch, float yaw)
{
	float want[3], dir[3], sun[3];
	int i, ok = 1;

	rm_rtsun_dir(pitch, yaw, want);
	(void)no_sky("33 77");
	RM_RTSun_Primary(dir, sun);

	for (i = 0; i < 3; i++)
	{
		ok = ok && handed && (got.dir[i] == want[i]) && (dir[i] == want[i]);
	}

	return ok;
}

/* TASK447: the table's low row of a map counts while r_rt_sun_low is on, for both suns; a map without a row keeps its own */
static void
test_low(void)
{
	static rm_rtsun_entry_t t[RM_RTSUN_MAPNAME];
	static char text[65536];
	FILE *f = fopen("scripts/rt/sun-angles.txt", "rb");
	const rm_rtsun_entry_t *base1, *low1, *low2;
	int n, nbad, first;

	CHECK(f != NULL);
	n = f ? (int)fread(text, 1, sizeof(text) - 1, f) : 0;
	text[n] = 0;

	if (f)
	{
		fclose(f);
	}

	n = rm_rtsun_table_parse(text, t, RM_RTSUN_MAPNAME, &nbad, &first);
	base1 = rm_rtsun_table_find(t, n, "base1");
	low1 = rm_rtsun_table_find_low(t, n, "base1");
	low2 = rm_rtsun_table_find_low(t, n, "base2");
	CHECK(base1 && low1 && low2);

	for (low = 0; base1 && low1 && low2 && (low < 2); low++)
	{
		start();
		map_load("base1", 4);
		CHECK(low ? sun_stands(low1->pitch, low1->yaw) : sun_stands(base1->pitch, base1->yaw));
		map_load("base2", 4);
		CHECK(low ? sun_stands(low2->pitch, low2->yaw) : sun_stands(33, 77));
		map_load("nowhere", 4);
		CHECK(sun_stands(33, 77));
	}

	low = 0;
}

int
main(void)
{
	ri.Cvar_Get = t_cvar;
	ri.Cvar_Set = t_cvar_set;
	c_znear.value = 4;
	c_cull.value = 1;
	setvbuf(stdout, NULL, _IOLBF, 0);   /* the lines before a sanitizer's stop */

	test_restart();
	test_sky();
	test_entities();
	test_bound();
	test_water();
	test_low();

	free(slot.leafs);
	free(sees);
	printf("rm_rtsunscene_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
