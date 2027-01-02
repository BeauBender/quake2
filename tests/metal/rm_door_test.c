/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A door, a lift or a window of glass on the host (TASK382): the
 * renderer's own rm_surf.c and rm_warp.c draw a brush entity, and the
 * back end here counts what comes. A translucent one is drawn, blended,
 * once for each face that is seen, and gl_zfix is on for the entity's
 * draws and off for all others. Run by tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>

#include "header/local.h"
#include "header/rm_gbufscene.h"
#include "common/mtl_matrix.h"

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

/* ---- the engine ---- */

refimport_t ri;
refdef_t r_newrefdef;
image_t gltextures[MAX_GLTEXTURES];
image_t *r_notexture = gltextures;
int numgltextures;
byte gammatable[256];
vec3_t vup, vpn, vright;
float rm_sw_gamma = 1, rm_inverse_intensity_value = 0.5f;
model_t *r_worldmodel;
int r_viewcluster, r_viewcluster2, r_oldviewcluster, r_oldviewcluster2;

static cvar_t t_zero, t_one = { .value = 1 }, t_zfix;
cvar_t *metal_stats = &t_zero, *gl1_flashblend = &t_zero, *gl1_minlight = &t_zero, *r_modulate = &t_one,
	*r_fixsurfsky = &t_zero, *r_lightlevel = &t_zero, *gl3_colorlight = &t_one, *r_pixel_dlights = &t_zero,
	*gl1_dynamic = &t_one, *gl1_overbrightbits = &t_zero, *gl_lightmap = &t_zero, *gl_zfix = &t_zfix,
	*metal_lightmap_filter = &t_zero, *r_cull = &t_zero, *r_drawentities = &t_one, *r_drawworld = &t_one,
	*r_farsee = &t_zero, *r_fullbright = &t_zero, *r_lockpvs = &t_zero, *r_novis = &t_zero;

void Com_Printf(const char *msg, ...) { (void)msg; }
float RM_Effect(const cvar_t *cv) { return cv->value; }

/* ---- the back end: what was drawn ---- */

typedef struct
{
	int lit;                /* rmb_draw_world_lm */
	int offset;             /* gl_zfix in force */
	const entity_t *detail; /* TASK432: whose space the walls' detail has its eye and lights in */
	unsigned long indices;
	rmb_dyn_t d;            /* of the other draws */
} t_draw_t;

static t_draw_t drawn[16];
static int ndrawn, offset;
static const entity_t *detail;

static t_draw_t *
t_drawn(unsigned long indices)
{
	t_draw_t *t = &drawn[ndrawn < 15 ? ndrawn++ : 15];

	memset(t, 0, sizeof(*t));
	t->offset = offset;
	t->detail = detail;
	t->indices = indices;
	return t;
}

void rmb_depth_offset(int on) { offset = on; }

/* TASK432: a wall's detail: whose space it is asked for */
void
RM_Detail_Lights(const entity_t *e)
{
	detail = e;
}

void
RM_Detail_Wall(const image_t *image)
{
	(void)image;
}

/* TASK449: no screen of the game's is here */
int RM_Screens_Glows(const image_t *image) { (void)image; return 0; }
int RM_Screens_Light(const image_t *image) { (void)image; return 0; }

int
rmb_draw_world_dyn(const rm_wvert_t *v, unsigned nv, const unsigned *idx, unsigned long ni, const rmb_dyn_t *d,
		const float *mvp, const rm_viewport_t *vp, int cull)
{
	(void)v; (void)nv; (void)idx; (void)mvp; (void)vp; (void)cull;
	t_drawn(ni)->d = *d;
	return 1;
}

int
rmb_draw_world_lm(int vbuf, const unsigned *idx, unsigned long count, const rmb_lm_draw_t *d, const float *mvp,
		const rm_viewport_t *vp, int cull)
{
	(void)vbuf; (void)idx; (void)d; (void)mvp; (void)vp; (void)cull;
	t_drawn(count)->lit = 1;
	return 1;
}

int
rmb_draw_world(int vbuf, const unsigned *idx, unsigned long count, int tex, int smp, const float *mvp,
		const rm_viewport_t *vp, int cull)
{
	(void)vbuf; (void)idx; (void)tex; (void)smp; (void)mvp; (void)vp; (void)cull;
	t_drawn(count);
	return 1;
}

/* ---- what no draw of a door needs ---- */

int RM_GB_Path(void) { return RM_GB_PATH_FORWARD; }
int RM_GB_RegionView(void) { return 0; }
int RM_GB_Raster(void) { return 0; }
int RM_GB_Material(void) { return 0; }
void RM_GB_SetMaterial(int material) { (void)material; }
void RM_GB_FlushMaterial(int material) { (void)material; }
void RM_GB_WorldMotion(int material) { (void)material; }
void RM_GB_EntityMotion(const entity_t *e, const float *vm, int brush, const float *w) { (void)e; (void)vm; (void)brush; (void)w; }
void RM_GB_SkyMotion(const float *vm, const float *prev) { (void)vm; (void)prev; }
int RM_GB_PrevView(const float **w, const float **org, float *time) { (void)w; (void)org; (void)time; return 0; }
void rmb_gbuf_set_forward(unsigned code) { (void)code; }
void rmb_gbuf_set_dyn_normals(const float (*n)[4], unsigned nv) { (void)n; (void)nv; }
void rmb_draw_lights(const rm_plights_t *l) { (void)l; }
int rmb_texture_array(int slices) { (void)slices; return 1; }
void rmb_texture_free(int id) { (void)id; }

int
rmb_texture_region(int id, int slice, int x, int y, int w, int h, const unsigned char *rgba, long stride)
{
	(void)id; (void)slice; (void)x; (void)y; (void)w; (void)h; (void)rgba; (void)stride;
	return 1;
}

int
rmb_draw_alias(const rm_avert_t *v, unsigned nv, const unsigned short *idx, unsigned long ni, const rmb_alias_draw_t *d,
		const float *mvp, const rm_viewport_t *vp)
{
	(void)v; (void)nv; (void)idx; (void)ni; (void)d; (void)mvp; (void)vp;
	return 1;
}

const byte *Mod_ClusterPVS(int cluster, const model_t *model) { (void)cluster; (void)model; return NULL; }
struct image_s *R_FindImage(const char *name, imagetype_t type) { (void)name; (void)type; return NULL; }
struct image_s *GetSkyImage(const char *skyname, const char *surfname, qboolean palettedtexture, findimage_t find_image)
{ (void)skyname; (void)surfname; (void)palettedtexture; (void)find_image; return NULL; }
void R_Printf(int level, const char *msg, ...) { (void)level; (void)msg; }

/* ---- a door: a box of six faces, each a fan of 4 ---- */

#define FACES 6

static rm_wvert_t verts[4 * FACES];
static unsigned indices[6 * FACES], scratch[6 * FACES];
static cplane_t planes[FACES];
static msurface_t surfs[FACES];
static mtexinfo_t texinfo;
static rm_world_t world;
static model_t worldmodel, door;
static rm_view_t view;

static void
t_door(void)
{
	int i, k;

	for (i = 0; i < FACES; i++)
	{
		planes[i].normal[i / 2] = (i & 1) ? -1 : 1;
		planes[i].dist = 16;
		surfs[i].plane = &planes[i];
		surfs[i].texinfo = &texinfo;
		surfs[i].first_vertex = 4 * i;
		surfs[i].num_vertices = 4;
		surfs[i].first_index = 6 * i;
		surfs[i].num_indices = 6;

		for (k = 0; k < 6; k++)
		{
			indices[6 * i + k] = 4 * i + ((k < 3) ? k : (k == 3) ? 0 : k - 2);
		}
	}

	gltextures[1].texnum = 7;
	texinfo.image = &gltextures[1];
	world.verts = verts;
	world.indices = indices;
	world.scratch = scratch;
	world.size.verts = 4 * FACES;
	world.size.indices = 6 * FACES;
	worldmodel.world = &world;
	worldmodel.surfaces = surfs;
	worldmodel.numsurfaces = FACES;
	r_worldmodel = &worldmodel;
	door.nummodelsurfaces = FACES;
	door.radius = 28;

	for (i = 0; i < 3; i++)
	{
		door.mins[i] = -16;
		door.maxs[i] = 16;
	}

	mtl_mat_identity(view.mvp);
	mtl_mat_identity(view.proj);
	mtl_mat_identity(view.world);
}

/* the door, drawn for an eye at x 100, y 100, which sees two of its faces */
static void
t_draw(int flags, int depth_write)
{
	entity_t e;

	memset(&e, 0, sizeof(e));
	e.flags = flags;
	e.alpha = 0.5f;
	r_newrefdef.vieworg[0] = r_newrefdef.vieworg[1] = 100;
	ndrawn = 0;
	CHECK(R_DrawBrushModel(&e, &door, &view, depth_write) == 1);
	CHECK(offset == 0);   /* the draws after it are not moved */
	CHECK((ndrawn > 0) && (drawn[0].detail == &e));   /* a turned door's detail has the eye and the lights as the door sees them */
	CHECK(detail == NULL);   /* and the world's walls after it as the world does */
}

int
main(void)
{
	int fix;

	t_door();

	for (fix = 0; fix < 2; fix++)
	{
		t_zfix.value = fix;

		/* a solid door: its two faces in one lit draw */
		t_draw(0, 1);
		CHECK((ndrawn == 1) && drawn[0].lit && (drawn[0].indices == 12) && (drawn[0].offset == fix));

		/* a translucent one: the same two faces, blended with the door's texture, and depth as it is asked */
		t_draw(RF_TRANSLUCENT, 0);
		CHECK((ndrawn == 1) && !drawn[0].lit && (drawn[0].indices == 12) && (drawn[0].offset == fix));
		CHECK((drawn[0].d.kind == RM_DYN_TEXC_BLEND) && (drawn[0].d.tex == 7) && drawn[0].d.nowrite);
		CHECK((drawn[0].d.color[3] > 0) && (drawn[0].d.color[3] < 1));
		t_draw(RF_TRANSLUCENT, 1);
		CHECK((ndrawn == 1) && (drawn[0].indices == 12) && !drawn[0].d.nowrite);

		/* one whose texture flows */
		texinfo.flags = SURF_FLOWING;
		t_draw(RF_TRANSLUCENT, 0);
		CHECK((ndrawn == 1) && (drawn[0].indices == 12) && (drawn[0].d.kind == RM_DYN_TEXC_BLEND));
		texinfo.flags = 0;
	}

	printf("rm_door_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
