/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * What the scene gives the bloom on the host (TASK425): the renderer's
 * own rm_effects.c, rm_surf.c and rm_warp.c draw a small view with one of
 * each kind of thing, then its sources, and the back end here writes down
 * what comes, in order: what is drawn as light, what as a cover, with
 * which depth writes, and the jitter that is passed on. And what
 * r_particle_soft (TASK428) makes of the same view's particles and of a
 * sprite. Run by tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>

#include "header/local.h"
#include "header/rm_gbufscene.h"
#include "common/mtl_matrix.h"
#include "common/mtl_bloom_math.h"
#include "common/mtl_shader_math.h"
#include "common/rm_pres_table.h"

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

/* ---- what was drawn, a word each ---- */

static char said[1024];
static int cover, in_glow, keep_ok = 1, begin_ok = 1;

static void
say(const char *fmt, ...)
{
	const size_t n = strlen(said);
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(said + n, sizeof(said) - n, fmt, ap);
	va_end(ap);
}

/* in the sources' pass: the word and, for a cover, a dash behind it */
static void
draws(const char *what, int id, const char *more)
{
	if (in_glow)
	{
		say(" %s%d%s%s", what, id, more, cover ? "-" : "");
	}
}

/* ---- the engine ---- */

refimport_t ri;
refdef_t r_newrefdef;
image_t gltextures[MAX_GLTEXTURES];
image_t *r_notexture = gltextures, *r_particletexture;
int numgltextures = 32;
byte gammatable[256];
unsigned d_8to24table[256];
vec3_t vup, vpn, vright, r_origin;
float rm_sw_gamma = 1, rm_inverse_intensity_value = 0.5f;
model_t *r_worldmodel;
int r_viewcluster, r_viewcluster2, r_oldviewcluster, r_oldviewcluster2;

static cvar_t t_zero, t_one = { .value = 1 }, t_size = { .value = 40 }, t_ents = { .value = 1 };
cvar_t *metal_stats = &t_zero, *gl1_flashblend = &t_zero, *gl1_minlight = &t_zero, *r_modulate = &t_one,
	*r_fixsurfsky = &t_zero, *r_lightlevel = &t_zero, *gl3_colorlight = &t_one, *r_pixel_dlights = &t_zero,
	*gl1_dynamic = &t_zero, *gl1_overbrightbits = &t_zero, *gl_lightmap = &t_zero, *gl_zfix = &t_zero,
	*metal_lightmap_filter = &t_zero, *r_cull = &t_zero, *r_drawentities = &t_ents, *r_drawworld = &t_one,
	*r_farsee = &t_zero, *r_fullbright = &t_one, *r_lockpvs = &t_zero, *r_novis = &t_zero, *gl1_pointparameters = &t_one,
	*gl1_particle_min_size = &t_one, *gl1_particle_max_size = &t_size, *gl1_particle_size = &t_size,
	*gl1_particle_att_a = &t_one, *gl1_particle_att_b = &t_zero, *gl1_particle_att_c = &t_zero,
	*gl1_particle_square = &t_one, *metal_particle_cap = &t_zero, *r_particle_fade = &t_zero, *r_particle_soft = &t_zero;

void Com_Printf(const char *msg, ...) { (void)msg; }
void R_Printf(int level, const char *msg, ...) { (void)level; (void)msg; }
float RM_Effect(const cvar_t *cv) { return cv->value; }

static int look = RM_PRES_ENHANCED;

static int layers;   /* a ray-traced layer is on */
int RM_PresentationMode(void) { return look; }
/* rm_main.c's rule */
int R_BloomLook(void) { return mtl_bloom_look(look == RM_PRES_ENHANCED, look == RM_PRES_RTPRIMARY, look == RM_PRES_RETRO, layers); }
void R_InitParticleTexture(void) { }

/* ---- rm_main.c and the entities ---- */

static float strength;
static int alias_mode;
static model_t doors[2];
static rm_view_t view;

float R_BloomStrength(const refdef_t *fd) { (void)fd; return strength; }
static float bright;   /* TASK433: what the Ray traced view is lifted by, 0 where nothing follows the light */
float RM_RTDir_Bright(void) { return bright; }
void RM_Detail_Lights(const entity_t *e) { (void)e; }   /* TASK432: a wall's detail, off here */
void RM_Detail_Wall(const image_t *image) { (void)image; }
/* TASK449: the screens of the game: the wall and the door are one when screens is set; the picture of their light is their texture's number and 80, none at 2 */
static int screens;
int RM_Screens_Glows(const image_t *image) { return screens && image && ((image->texnum == 10) || (image->texnum == 14)); }
int RM_Screens_Light(const image_t *image) { return (screens == 1) ? image->texnum + 80 : 0; }
void R_PolyBlend(void) { draws("blend", 0, ""); }
void R_AliasPassMode(int mode) { alias_mode = mode; }

void
R_DrawEntity(const entity_t *e, int *depth_write)
{
	if (e->model && (e->model->type == mod_brush))
	{
		R_DrawBrushModel(e, e->model, &view, *depth_write);
		return;
	}

	CHECK(!in_glow || (alias_mode == RM_ALIAS_GLOW));
	draws("ent", (int)(e - r_newrefdef.entities), *depth_write ? "w" : "");

	if (e->flags & RF_BEAM)
	{
		*depth_write = 1;
	}
}

/* ---- the back end ---- */

int
rmb_glow_keep(void)
{
	say(" keep");
	return keep_ok;
}

int
rmb_glow_begin(const rm_viewport_t *vp, const float *jitter)
{
	CHECK(vp == &view.vp);
	say(" begin(%g %g)", jitter[0], jitter[1]);
	in_glow = begin_ok;
	return begin_ok;
}

void rmb_glow_end(void) { say(" end"); in_glow = cover = 0; }
void rmb_glow_cover(int on) { cover = on; }

const float *
RM_GB_JitterOut(void)
{
	static const float j[2] = { 0.25f, -0.5f };

	return j;
}

int
rmb_draw_world_dyn(const rm_wvert_t *v, unsigned nv, const unsigned *idx, unsigned long ni, const rmb_dyn_t *d,
		const float *mvp, const rm_viewport_t *vp, int cull)
{
	char dim[16] = "";

	(void)v; (void)nv; (void)idx; (void)ni; (void)mvp; (void)vp; (void)cull;

	if (d->kind == RM_DYN_TEXC)
	{
		snprintf(dim, sizeof(dim), "*%g", d->color[2]);
	}

	draws((d->kind == RM_DYN_TEXC_BLEND) ? "pane" : "face", d->tex, (d->kind == RM_DYN_TEXC_BLEND) ? (d->nowrite ? "" : "w") : dim);
	return 1;
}

int
rmb_draw_world(int vbuf, const unsigned *idx, unsigned long count, int tex, int smp, const float *mvp,
		const rm_viewport_t *vp, int cull)
{
	(void)vbuf; (void)idx; (void)count; (void)smp; (void)mvp; (void)vp; (void)cull;
	draws("face", tex, "");
	return 1;
}

/* r_particle_soft: what the back end was told of the view and of the last sprite, and the last particles' colours */
static int soft_told = -1;
static float soft_row[2], sprite_soft, drawn[3][4];

void
rmb_gbuf_set_soft(int want, float a, float b)
{
	soft_told = want;
	soft_row[0] = a;
	soft_row[1] = b;
}

/* the particles: each one's red as a letter, L for light, 0 for black */
int
rmb_draw_alias(const rm_avert_t *v, unsigned nv, const unsigned short *idx, unsigned long ni, const rmb_alias_draw_t *d,
		const float *mvp, const rm_viewport_t *vp)
{
	char each[32] = ":";
	unsigned i;

	(void)idx; (void)ni; (void)mvp; (void)vp;

	if (d->tex)
	{
		sprite_soft = d->soft;
		return 1;
	}

	CHECK(d->point && d->blend && (d->soft == 0));

	for (i = 0; (i < nv) && (i < 4 * 16); i += 4)
	{
		if (!in_glow && (i < 4 * 3))
		{
			memcpy(drawn[i / 4], v[i].color, sizeof(drawn[0]));
		}

		CHECK(v[i].color[3] == 1);
		strcat(each, (v[i].color[0] + v[i].color[1] + v[i].color[2] > 0) ? "L" : "0");
	}

	draws("points", (int)(nv / 4), each);
	return 1;
}

int
rmb_draw_world_lm(int vbuf, const unsigned *idx, unsigned long count, const rmb_lm_draw_t *d, const float *mvp,
		const rm_viewport_t *vp, int cull)
{
	(void)vbuf; (void)idx; (void)count; (void)mvp; (void)vp; (void)cull;
	draws("lit", d->tex, "");
	return 1;
}

/* ---- what this view does not need ---- */

int RM_GB_Path(void) { return RM_GB_PATH_FORWARD; }
int RM_GB_RegionView(void) { return 0; }
int RM_GB_Raster(void) { return 0; }
int RM_GB_Material(void) { return 0; }
float RM_GB_PixelScale(void) { return 1; }
void RM_GB_TargetSize(int *w, int *h) { *w = *h = 64; }
void RM_GB_SetMaterial(int material) { (void)material; }
void RM_GB_FlushMaterial(int material) { (void)material; }
void RM_GB_WorldMotion(int material) { (void)material; }
void RM_GB_EntityMotion(const entity_t *e, const float *vm, int brush, const float *w) { (void)e; (void)vm; (void)brush; (void)w; }
void RM_GB_SkyMotion(const float *vm, const float *prev) { (void)vm; (void)prev; }
int RM_GB_PrevView(const float **w, const float **org, float *time) { (void)w; (void)org; (void)time; return 0; }
void rmb_gbuf_set_forward(unsigned code) { (void)code; }
void rmb_gbuf_set_dyn_normals(const float (*n)[4], unsigned nv) { (void)n; (void)nv; }
void rmb_draw_lights(const rm_plights_t *l) { (void)l; }
void rmb_depth_offset(int on) { (void)on; }
int rmb_texture_array(int slices) { (void)slices; return 1; }
void rmb_texture_free(int id) { (void)id; }

int
rmb_texture_region(int id, int slice, int x, int y, int w, int h, const unsigned char *rgba, long stride)
{
	(void)id; (void)slice; (void)x; (void)y; (void)w; (void)h; (void)rgba; (void)stride;
	return 1;
}

const byte *Mod_ClusterPVS(int cluster, const model_t *model) { (void)cluster; (void)model; return NULL; }
struct image_s *R_FindImage(const char *name, imagetype_t type) { (void)name; (void)type; return NULL; }

struct image_s *
GetSkyImage(const char *skyname, const char *surfname, qboolean palettedtexture, findimage_t find_image)
{
	(void)skyname; (void)surfname; (void)palettedtexture; (void)find_image;
	return &gltextures[3];
}

/* ---- the view: a wall, a lamp, a glass pane and a sky in the world, and the two doors' faces; each its texture's number ---- */

enum { WALL, LAMP, GLASS, SKY, DOOR, DOOR_LAMP, DOOR_GLASS, PANE, PANE_GLASS, FACES };

static const int face_flags[FACES] = { 0, SURF_LIGHT, SURF_TRANS33, SURF_SKY, 0, SURF_LIGHT, SURF_TRANS66, 0, SURF_TRANS33 };
static rm_wvert_t verts[4];
static unsigned indices[6] = { 0, 1, 2, 0, 2, 3 }, scratch[6 * FACES];
static cplane_t plane;
static msurface_t surfs[FACES], *marks[4];
static mtexinfo_t infos[FACES];
static rm_world_t world;
static model_t worldmodel, alias[4];
static mnode_t node;
static mleaf_t leafs[2];
static entity_t ents[10];
static particle_t parts[3];
static byte areas[32];

static void
t_setup(void)
{
	static const float corner[4][2] = { { -50, -50 }, { 50, -50 }, { 50, 50 }, { -50, 50 } };
	int i;

	for (i = 0; i < 256; i++)
	{
		gammatable[i] = i;
		d_8to24table[i] = 0xffffffff;
	}

	plane.normal[0] = 1;
	plane.type = PLANE_X;

	for (i = 0; i < 4; i++)
	{
		verts[i].pos[0] = -50;
		verts[i].pos[1] = corner[i][0];
		verts[i].pos[2] = corner[i][1];
		verts[i].pos[3] = 1;
		marks[i] = &surfs[i];
	}

	for (i = 0; i < FACES; i++)
	{
		infos[i].flags = face_flags[i];
		infos[i].image = &gltextures[i];
		gltextures[i].texnum = 10 + i;
		gltextures[i].registration_sequence = 1;
		surfs[i].plane = &plane;
		surfs[i].texinfo = &infos[i];
		surfs[i].num_vertices = 4;
		surfs[i].num_indices = 6;
		surfs[i].lightmaptexturenum = -1;
		memset(surfs[i].styles, 255, sizeof(surfs[i].styles));
	}

	world.verts = verts;
	world.indices = indices;
	world.scratch = scratch;
	world.size.verts = 4;
	world.size.indices = 6 * FACES;
	worldmodel.world = &world;
	worldmodel.surfaces = surfs;
	worldmodel.numsurfaces = FACES;
	worldmodel.nodes = &node;
	node.contents = CONTENTS_NODE;
	node.plane = &plane;
	node.numsurfaces = 4;
	node.children[0] = (mnode_t *)&leafs[0];
	node.children[1] = (mnode_t *)&leafs[1];
	leafs[0].firstmarksurface = marks;
	leafs[0].nummarksurfaces = 4;
	leafs[1].contents = CONTENTS_SOLID;
	memset(areas, 255, sizeof(areas));
	r_newrefdef.areabits = areas;
	r_worldmodel = &worldmodel;

	for (i = 0; i < 2; i++)
	{
		doors[i].type = mod_brush;
		doors[i].firstmodelsurface = i ? PANE : DOOR;
		doors[i].nummodelsurfaces = i ? 2 : 3;
		doors[i].radius = 50;
	}

	for (i = 0; i < 4; i++)
	{
		alias[i].type = mod_alias;
	}

	strcpy(alias[0].name, "models/monsters/soldier/tris.md2");
	strcpy(alias[1].name, "models/objects/explode/tris.md2");
	strcpy(alias[2].name, "models/objects/smoke/tris.md2");
	strcpy(alias[3].name, "models/objects/laser/tris.md2");

	ents[0].model = &doors[0];
	ents[1].model = &alias[2];
	ents[1].flags = RF_TRANSLUCENT;   /* smoke */
	ents[2].model = &alias[0];        /* a soldier, and the shell round one below */
	ents[3].flags = RF_TRANSLUCENT | RF_BEAM;
	ents[4].model = &alias[1];        /* an explosion */
	ents[4].flags = RF_FULLBRIGHT;
	ents[5].model = &alias[3];        /* a bolt, translucent */
	ents[5].flags = RF_TRANSLUCENT;
	ents[6].model = &doors[1];        /* a door of glass */
	ents[6].flags = RF_TRANSLUCENT;
	ents[7].flags = RF_TRANSLUCENT;   /* no model */
	ents[8].model = &alias[0];
	ents[8].flags = RF_TRANSLUCENT | RF_WEAPONMODEL | RF_SHELL_RED;
	ents[9].model = &alias[0];        /* the player's gun, fullbright */
	ents[9].flags = RF_WEAPONMODEL | RF_FULLBRIGHT;
	r_newrefdef.entities = ents;

	for (i = 0; i < 3; i++)
	{
		parts[i].alpha = 1;
		parts[i].color = (i == 1) ? 4 : 0xe0;   /* a spark, a grey of smoke, a spark */
	}

	r_newrefdef.particles = parts;
	r_newrefdef.width = r_newrefdef.height = 64;
	r_newrefdef.vieworg[0] = r_origin[0] = 100;
	mtl_mat_identity(view.mvp);
	mtl_mat_identity(view.proj);
	mtl_mat_identity(view.world);
	view.vp.w = view.vp.h = 64;
	view.vp.zfar = 1;
	R_InitParticles();
	RM_SetSky("unit", 0, vup);
}

/* a view as R_RenderViewDraw has it, and its sources; what came in said */
static void
t_view(int nents, int nparts)
{
	int i, pass, depth_write;

	said[0] = 0;
	r_newrefdef.num_entities = nents;
	r_newrefdef.num_particles = nparts;
	r_framecount++;
	RM_WorldSkipsClear();
	R_DrawWorld(&view);

	for (pass = 0; pass < 2; pass++)
	{
		for (i = 0, depth_write = !pass; i < nents; i++)
		{
			if (((ents[i].flags & RF_TRANSLUCENT) != 0) == pass)
			{
				R_DrawEntity(&ents[i], &depth_write);
			}
		}

		if (!pass)
		{
			R_GlowKeep();
		}
	}

	R_DrawParticles(&view);
	R_DrawAlphaSurfaces(&view);
	R_DrawGlow(&view);
	CHECK(!in_glow && !cover && (alias_mode == RM_ALIAS_ALL));
}

static void
t_said(int line, const char *want)
{
	checks++;

	if (strcmp(said, want))
	{
		failures++;
		printf("FAIL %s:%d:\n  got %s\n want %s\n", __FILE__, line, said, want);
	}
}

/* TASK428: which particles take the light of their place, the light's cache, and the fade where a sprite meets the level */
static void
soft_rules(void)
{
	static rm_plight_t c;
	const float n = 4.0f, f = 4096.0f, a = -(f + n) / (f - n), b = -2.0f * f * n / (f - n);
	float o[3] = { 10, 20, 30 }, rgba[4], light[3], *cell, *other;
	int i, fresh, lit = 0;

	/* on in a look that has it, with a value that is a number and not 0 */
	CHECK(rm_soft_on(1, 1) && rm_soft_on(1, 7));
	CHECK(!rm_soft_on(1, 0) && !rm_soft_on(1, NAN));
	CHECK(!rm_soft_on(0, 1) && !rm_soft_on(0, 7));

	/* the rule, over every index: the greys (0 to 15: smoke, dust, bubbles) and the blood reds (232 to 239) take light */
	for (i = -2; i < 300; i++)
	{
		const int want = ((i >= 0) && (i <= 15)) || ((i >= 232) && (i <= 239));

		CHECK(rm_particle_lit(i) == want);
		lit += rm_particle_lit(i);
	}

	CHECK(lit == 24);
	/* what the client sends for the things that glow: sparks and the blaster (0xe0), fire (0xdc), the BFG (0xd0), the railgun's spiral (0x74) */
	CHECK(!rm_particle_lit(0xe0) && !rm_particle_lit(0xe7) && !rm_particle_lit(0xdc) && !rm_particle_lit(0xd0) && !rm_particle_lit(0x74));

	/* the light multiplies the colour, never the alpha; it brightens nothing, and no light or a bad one is black */
	rgba[0] = 0.8f; rgba[1] = 0.5f; rgba[2] = 0.25f; rgba[3] = 0.6f;
	light[0] = 0.5f; light[1] = 3.0f; light[2] = -1.0f;
	rm_particle_light(rgba, light);
	CHECK((rgba[0] == 0.4f) && (rgba[1] == 0.5f) && (rgba[2] == 0) && (rgba[3] == 0.6f));
	light[0] = NAN; light[1] = 1; light[2] = 1;
	rm_particle_light(rgba, light);
	CHECK((rgba[0] == 0) && (rgba[1] == 0.5f) && (rgba[3] == 0.6f));

	/* the cache: one lookup for a cell of RM_PLIGHT_CELL units a view, another for the next cell, and again in the next view */
	memset(&c, 0, sizeof(c));
	rm_plight_begin(&c);
	cell = rm_plight_cell(&c, o, &fresh);
	CHECK(cell && fresh);
	cell[0] = 0.25f;
	o[0] = 31.5f;
	CHECK((rm_plight_cell(&c, o, &fresh) == cell) && !fresh);
	o[0] = 32.5f;
	other = rm_plight_cell(&c, o, &fresh);
	CHECK(other && fresh);
	o[0] = -0.5f;   /* the cell on the other side of 0 is another one */
	CHECK(rm_plight_cell(&c, o, &fresh) && fresh);
	o[0] = 10;
	CHECK((rm_plight_cell(&c, o, &fresh) == cell) && !fresh && (cell[0] == 0.25f));
	rm_plight_begin(&c);
	CHECK((rm_plight_cell(&c, o, &fresh) == cell) && fresh);

	/* 4,096 particles in a row of cells: at most RM_PLIGHT_MAX lookups a view; past them a particle takes the last light found */
	rm_plight_begin(&c);
	lit = 0;
	cell = NULL;

	for (i = 0; i < 4096; i++)
	{
		float *at;

		o[0] = (float)i * RM_PLIGHT_CELL;
		o[1] = (float)(i % 7) * -RM_PLIGHT_CELL;
		o[2] = 1e9f;
		at = rm_plight_cell(&c, o, &fresh);
		CHECK(at != NULL);
		lit += fresh;

		if (fresh)
		{
			cell = at;
		}
		else
		{
			CHECK(at == cell);
		}
	}

	CHECK(lit == RM_PLIGHT_MAX);

	/* the stamp's wrap forgets every cell and finds none of an older view */
	c.stamp = UINT_MAX;
	rm_plight_begin(&c);
	o[0] = 10; o[1] = 20; o[2] = 30;
	CHECK(rm_plight_cell(&c, o, &fresh) && fresh && (c.stamp == 1));

	/* a depth value's distance from the eye: the near plane at 0, the far one at 1 */
	CHECK(fabsf(mtl_soft_dist(0, a, b) - n) < 1e-3f);
	CHECK(fabsf(mtl_soft_dist(1, a, b) - f) < 2.0f);
	CHECK(mtl_soft_dist(0.5f, a, b) > n && mtl_soft_dist(0.5f, a, b) < mtl_soft_dist(0.75f, a, b));

	/* the fade: nothing at the level, all of it a range in front, linear between; no range or no number is the stock draw */
	CHECK(mtl_soft_fade(100, 100, 2) == 0);
	CHECK(mtl_soft_fade(100, 99, 2) == 0.5f);
	CHECK(mtl_soft_fade(100, 98, 2) == 1);
	CHECK(mtl_soft_fade(100, 50, 2) == 1);
	CHECK(mtl_soft_fade(99, 100, 2) == 0);
	CHECK(mtl_soft_fade(100, 99, 0) == 1);
	CHECK(mtl_soft_fade(100, 99, -1) == 1);
	CHECK(mtl_soft_fade(NAN, 99, 2) == 1);
	CHECK(mtl_soft_fade(INFINITY, 99, 2) == 1);

	/* a sprite fades over a quarter of its smaller side, from 2 to RM_SOFT_SPRITE_MAX units */
	CHECK(rm_sprite_soft(32, 48) == 8);
	CHECK(rm_sprite_soft(256, 256) == RM_SOFT_SPRITE_MAX);
	CHECK(rm_sprite_soft(1, 1) == 2);
	CHECK(rm_sprite_soft(NAN, 4) == 2);
}

/* the colours of the three particles of the view, as it draws them */
static void
t_colors(int line, const float *spark, const float *smoke, const float *blood)
{
	memset(drawn, 0, sizeof(drawn));
	R_DrawParticles(&view);
	checks++;

	if (memcmp(drawn[0], spark, sizeof(drawn[0])) || memcmp(drawn[1], smoke, sizeof(drawn[0])) || memcmp(drawn[2], blood, sizeof(drawn[0])))
	{
		int i;

		failures++;
		printf("FAIL %s:%d: the particles are", __FILE__, line);

		for (i = 0; i < 3; i++)
		{
			printf(" (%g %g %g %g)", drawn[i][0], drawn[i][1], drawn[i][2], drawn[i][3]);
		}

		printf("\n");
	}
}

/* a sprite of 32 x 48 units, drawn with flags: what it fades over, and what the back end is told of a view that has it */
static void
t_sprite(int line, int flags, float want, int told)
{
	static dsprite_t sp = { .numframes = 1, .frames = { { .width = 32, .height = 48 } } };
	static model_t m = { .type = mod_sprite };
	entity_t e = { .model = &m, .flags = flags, .alpha = 0.5f }, *was = r_newrefdef.entities;
	static image_t skin = { .texnum = 9 };

	m.extradata = &sp;
	m.skins[0] = &skin;
	sprite_soft = -1;
	soft_told = -1;
	CHECK(R_DrawSpriteModel(&e, &m, &view, 0));
	r_newrefdef.entities = &e;
	r_newrefdef.num_entities = 1;
	R_SoftView(&view);
	r_newrefdef.entities = was;
	r_newrefdef.num_entities = 0;
	checks++;

	if ((sprite_soft != want) || (soft_told != told))
	{
		failures++;
		printf("FAIL %s:%d: the sprite fades over %g, the view is told %d\n", __FILE__, line, sprite_soft, soft_told);
	}
}

/* r_particle_soft (TASK428) in a view: a spark, smoke and blood in a dark room, in the flash of a light, and where it is off */
static void
soft_view(void)
{
	static const float full[4] = { 1, 1, 1, 1 }, dark[4] = { 0, 0, 0, 1 }, lit[4] = { 0.5f, 0.25f, 0, 1 };
	static cvar_t soft = { .value = 1 };
	static byte samples[4];
	static cplane_t floorplane = { .normal = { 0, 0, 1 }, .dist = -10, .type = PLANE_Z };
	static dlight_t flash = { .color = { 1, 0.5f, 0 }, .intensity = 128 };
	static const int off[] = { RM_PRES_STOCK, RM_PRES_RETRO, RM_PRES_RETRO };
	vec3_t none = { 0, 0, 500 }, spot;
	int i;

	/* a room with a floor that has no light */
	worldmodel.lightdata = samples;
	node.plane = &floorplane;
	node.numsurfaces = 0;
	r_newrefdef.num_entities = 0;
	r_newrefdef.num_particles = 3;
	r_newrefdef.dlights = &flash;
	r_fullbright = &t_zero;
	r_particle_soft = &soft;
	parts[0].color = 0xe0;
	parts[1].color = 4;
	parts[2].color = 0xe8;
	look = RM_PRES_ENHANCED;
	view.mvp[0] = view.mvp[5] = 1.0f / 128;   /* so that all of them are in the picture */
	t_colors(__LINE__, full, dark, dark);

	/* the shadows' light point stays the last entity's */
	R_LightPoint(ents, none, spot);
	VectorCopy(R_LightSpot(), spot);
	parts[1].origin[0] = 7;
	t_colors(__LINE__, full, dark, dark);
	CHECK(VectorCompare(R_LightSpot(), spot));
	parts[1].origin[0] = 0;

	/* beside a light: in its colour, and one 64 units off takes less of it */
	r_newrefdef.num_dlights = 1;
	t_colors(__LINE__, full, lit, lit);
	look = RM_PRES_RTPRIMARY;
	t_colors(__LINE__, full, lit, lit);
	parts[2].origin[1] = 64;
	t_colors(__LINE__, full, lit, (const float[4]){ 0.25f, 0.125f, 0, 1 });

	/*
	 * with the brightness that the world of this view has (TASK433): the light of the place times it, above it and below
	 * it; past the most by its strongest channel, so its colour stays; what glows is as it was, and the next view without it too
	 */
	bright = 1.5f;
	t_colors(__LINE__, full, (const float[4]){ 0.75f, 0.375f, 0, 1 }, (const float[4]){ 0.375f, 0.1875f, 0, 1 });
	bright = 0.5f;
	t_colors(__LINE__, full, (const float[4]){ 0.25f, 0.125f, 0, 1 }, (const float[4]){ 0.125f, 0.0625f, 0, 1 });
	bright = 4;
	t_colors(__LINE__, full, (const float[4]){ 1, 0.5f, 0, 1 }, (const float[4]){ 1, 0.5f, 0, 1 });
	r_newrefdef.rdflags = RDF_NOWORLDMODEL;
	t_colors(__LINE__, full, full, full);
	r_newrefdef.rdflags = 0;
	bright = 0;
	t_colors(__LINE__, full, lit, (const float[4]){ 0.25f, 0.125f, 0, 1 });
	parts[2].origin[1] = 0;
	r_newrefdef.num_dlights = 0;

	/* without a world, and with r_fullbright, as they come */
	r_newrefdef.rdflags = RDF_NOWORLDMODEL;
	t_colors(__LINE__, full, full, full);
	r_newrefdef.rdflags = 0;
	r_fullbright = &t_one;
	t_colors(__LINE__, full, full, full);
	r_fullbright = &t_zero;

	/* a blended sprite fades over a quarter of its smaller side, a solid one does not, and only a view with the first copies the depth */
	view.proj[10] = -1.5f;
	view.proj[14] = -8;
	t_sprite(__LINE__, RF_TRANSLUCENT, 8, 1);
	CHECK((soft_row[0] == -1.5f) && (soft_row[1] == -8));
	t_sprite(__LINE__, 0, 0, 0);

	/* Enhanced as the menu and the presets write it: the stock look with a ray-traced layer on */
	look = RM_PRES_STOCK;
	layers = 1;
	t_colors(__LINE__, full, dark, dark);
	t_sprite(__LINE__, RF_TRANSLUCENT, 8, 1);

	/* the other looks, whatever is set, Retro with a layer too; and off */
	for (i = 0; i < 4; i++)
	{
		look = (i < 3) ? off[i] : RM_PRES_ENHANCED;
		layers = (i == 2);
		soft.value = (i < 3) ? 1 : 0;
		t_colors(__LINE__, full, full, full);
		t_sprite(__LINE__, RF_TRANSLUCENT, 0, -1);
	}
}

int
main(void)
{
	static const int at[] = { LAMP, SKY, DOOR_LAMP };
	int i;

	t_setup();
	strength = 6;

	/*
	 * the lamp, the sky darker, the door's lamp and the explosion; then in the list's order the smoke as a cover, the
	 * beam, after which depth is written, the bolt, the glass door whole, what has no model and the shell as covers; the
	 * particles, the grey one black; the glass of the doors and of the world, and the screen's blend. The view has
	 * drawn all of it before in the same order.
	 */
	t_view(10, 3);
	t_said(__LINE__, " keep begin(0.25 -0.5) face11 face13*0.7 face15 ent4w ent1- ent3 ent5w pane17w- ent7w- ent8w-"
			" points3:L0L pane18w- pane16w- pane12w- blend0- end");
	t_view(10, 3);   /* and again: the chains of the view before are gone */
	t_said(__LINE__, " keep begin(0.25 -0.5) face11 face13*0.7 face15 ent4w ent1- ent3 ent5w pane17w- ent7w- ent8w-"
			" points3:L0L pane18w- pane16w- pane12w- blend0- end");

	/* r_drawentities 0: none of them */
	t_ents.value = 0;
	t_view(0, 3);
	r_newrefdef.num_entities = 10;
	R_GlowKeep();
	R_DrawGlow(&view);
	t_said(__LINE__, " keep begin(0.25 -0.5) face11 face13*0.7 points3:L0L pane12w- blend0- end"
			" keep begin(0.25 -0.5) face11 face13*0.7 points3:L0L pane12w- blend0- end");
	t_ents.value = 1;

	/* off: not a call; no depth kept, or no pass: nothing drawn */
	strength = 0;
	t_view(10, 3);
	t_said(__LINE__, "");
	strength = 6;
	keep_ok = 0;
	t_view(10, 3);
	t_said(__LINE__, " keep");
	keep_ok = 1;
	begin_ok = 0;
	t_view(10, 3);
	t_said(__LINE__, " keep begin(0.25 -0.5)");
	begin_ok = 1;

	/* no source in the view, with smoke, a soldier, glass and a grey particle in it: no pass */
	for (i = 0; i < 3; i++)
	{
		infos[at[i]].flags = 0;
	}

	parts[0].color = 4;
	t_view(3, 1);
	t_said(__LINE__, "");

	/* each kind of source alone is one */
	for (i = 0; i < 3; i++)
	{
		infos[at[i]].flags = face_flags[at[i]];
		t_view(3, 0);
		CHECK(!strncmp(said, " keep begin", 11));
		infos[at[i]].flags = 0;
	}

	t_view(4, 0);   /* the beam */
	CHECK(!strncmp(said, " keep begin", 11));
	parts[0].color = 0xe0;
	t_view(3, 1);
	CHECK(!strncmp(said, " keep begin", 11));

	/*
	 * TASK449: a screen of the game's gives the halo its display: the wall of the world and the door's face, which are
	 * no lamps, are drawn there with the picture of their own light and not with their texture; without that picture
	 * they are not drawn, and with no screen the halo is what it was (the lamps were put out above).
	 */
	parts[0].color = 0;
	screens = 1;
	t_view(10, 0);
	t_said(__LINE__, " keep begin(0.25 -0.5) face90 face94 ent4w ent1- ent3 ent5w pane17w- ent7w- ent8w- pane18w- pane16w- pane12w- blend0- end");
	screens = 2;
	t_view(10, 0);
	t_said(__LINE__, " keep begin(0.25 -0.5) ent4w ent1- ent3 ent5w pane17w- ent7w- ent8w- pane18w- pane16w- pane12w- blend0- end");
	screens = 0;
	t_view(10, 0);
	t_said(__LINE__, " keep begin(0.25 -0.5) ent4w ent1- ent3 ent5w pane17w- ent7w- ent8w- pane18w- pane16w- pane12w- blend0- end");

	soft_rules();
	soft_view();   /* the last: it leaves the room without a surface */

	printf("rm_glow_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
