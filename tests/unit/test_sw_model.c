/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The software renderer's Mod_ForName against a name its slot cannot
 * hold (FIX40, src/client/refresh/soft/sw_model.c): the name was copied
 * with strcpy() into a char[MAX_QPATH] slot, so a name of MAX_QPATH
 * characters or more ran past it. It is now refused with ERR_DROP before
 * it is looked up, and takes no slot.
 *
 * And its Mod_LoadBrushModel against a face whose light samples leave the
 * lighting lump, its R_LightPoint over a face without samples and far from
 * a face's texturemins, and its R_DrawAlphaSurfaces with a translucent
 * face of many edges (FIX17).
 *
 * The file is included whole, and sw_light.c and sw_poly.c; the renderer
 * symbols they use are stubbed below. sw_poly.c draws into a small view.
 *
 * =======================================================================
 */

#include "test.h"
/* test_rm_md5load.c, test_sw_draw.c and test_gl1_model.c have one of their own */
#define R_FindImage t_swm_FindImage
#define vid_buffer_width t_swm_buffer_width
#define r_origin t_swm_origin
#include "../../src/client/refresh/soft/sw_model.c"
#include "../../src/client/refresh/soft/sw_light.c"
#include "../../src/client/refresh/soft/sw_poly.c"
#define FB_WORLD r_worldmodel
#define FB_LIGHTPOINT R_LightPoint
#include "facebounds.h"

/* the renderer symbols sw_model.c links against; none is reached on the
   paths tested */
static cvar_t t_fixsurfsky;
cvar_t *r_fixsurfsky = &t_fixsurfsky;
static image_t t_notexture;
image_t *r_notexture_mip = &t_notexture;
model_t *r_worldmodel;
int r_viewcluster, r_oldviewcluster;

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;

	return NULL;
}

void D_FlushCaches(void) {}
void R_FreeUnusedImages(void) {}
qboolean R_ImageHasFreeSpace(void) { return false; }
void R_InitSkyBox(model_t *loadmodel) { (void)loadmodel; }
void R_NewMap(void) {}

/* and sw_light.c (r_newrefdef and r_modulate are test_gl1_model.c's) */
cvar_t *r_fullbright, *r_colorlight;
int r_framecount;
qboolean r_outoflights;

/* and sw_poly.c, which draws the translucent faces: a view of T_VIEW by T_VIEW pixels, one to a unit */
enum { T_VIEW = 32 };
static byte t_texels[64 * 64];
static pixel_t t_view[T_VIEW * T_VIEW], t_alphamap[256 * 256];
static zvalue_t t_viewz[T_VIEW * T_VIEW];
static espan_t t_spans[T_VIEW + 2]; /* the last one is not the renderer's */
static int t_turb[2 * CYCLE];
static cvar_t t_stipplealpha;
static struct { surfcache_t cache; byte texels[16 * 16]; } t_cached = {{.width = 16, .height = 16}};
cvar_t *sw_stipplealpha = &t_stipplealpha;
pixel_t *d_viewbuffer = t_view, *vid_alphamap = t_alphamap, *cacheblock;
zvalue_t *d_pzbuffer = t_viewz;
espan_t *vid_polygon_spans = t_spans;
int vid_buffer_width = T_VIEW, cachewidth, sadjust, tadjust, bbextents, bbextentt;
int *sintable = t_turb, *blanktable = t_turb;
float d_sdivzstepu, d_sdivzstepv, d_sdivzorigin, d_tdivzstepu, d_tdivzstepv, d_tdivzorigin;
float xcenter = 16, ycenter = 16, xscale = 16, yscale = 16, xscaleinv = 1.0f / 16, yscaleinv = 1.0f / 16;
vec3_t r_origin = {8, 8, -16}, modelorg;
clipplane_t view_clipplanes[4];
oldrefdef_t r_refdef = {.vrect = {0, 0, T_VIEW, T_VIEW}, .vrectright = T_VIEW, .vrectbottom = T_VIEW,
	.fvrectx_adj = -0.5f, .fvrecty_adj = -0.5f, .fvrectright_adj = T_VIEW - 0.5f, .fvrectbottom_adj = T_VIEW - 0.5f};

void TransformVector(const vec3_t in, vec3_t out) { VectorCopy(in, out); }
void VID_DamageZBuffer(int u, int v) { (void)u; (void)v; }
surfcache_t *
D_CacheSurface(const entity_t *e, msurface_t *surface, int miplevel)
{
	(void)e;
	(void)surface;
	(void)miplevel;

	return &t_cached.cache;
}

/* no file is found: the name is past the length check, nothing more */
static int
t_loadfile(const char *name, void **buf)
{
	(void)name;
	*buf = NULL;

	return -1;
}

static void
t_freefile(void *buf)
{
	(void)buf;
}

/* the slot's name is MAX_QPATH wide */
#define T_LONG (sizeof(mod_known[0].name))

static void
t_name(char *out, size_t len)
{
	memset(out, 'a', len);
	out[len] = 0;
}

TEST(sw_model_forname_refuses_a_name_the_slot_cannot_hold)
{
	char name[2 * MAX_QPATH + 1];
	int before = mod_numknown;
	size_t lens[] = {T_LONG, T_LONG + 1, T_LONG + 64};
	size_t i;

	for (i = 0; i < sizeof(lens) / sizeof(lens[0]); i++)
	{
		t_name(name, lens[i]);
		T_EXPECT_DROP(Mod_ForName(name, NULL, true));
		T_CHECK(strstr(t_console(), "too long") != NULL);
		T_EQ_INT(mod_numknown, before);
	}
}

TEST(sw_model_forname_accepts_a_name_one_shorter_than_the_slot)
{
	char name[MAX_QPATH + 1];
	int before = mod_numknown;
	model_t *mod;
	int (*load)(const char *, void **) = ri.FS_LoadFile;
	void (*release)(void *) = ri.FS_FreeFile;

	ri.FS_LoadFile = t_loadfile;
	ri.FS_FreeFile = t_freefile;

	/* past the length check: no file, crash off, so it is not found
	   and is not refused */
	t_console_reset();
	t_name(name, T_LONG - 1);
	mod = Mod_ForName(name, NULL, false);
	T_CHECK(mod == NULL);
	T_CHECK(strstr(t_console(), "too long") == NULL);
	/* the slot was taken (and left empty by the failed load): the name
	   got past the check */
	T_EQ_INT(mod_numknown, before + 1);

	ri.FS_LoadFile = load;
	ri.FS_FreeFile = release;
}

TEST(sw_model_refuses_light_samples_outside_the_lump)
{
	fb_light_cases();
}

TEST(sw_model_loads_a_map_that_was_never_lit)
{
	fb_unlit_map_cases();
}

TEST(sw_model_loads_a_sky_face_without_samples)
{
	fb_sky_cases();
}

TEST(sw_model_gives_a_face_the_light_map_size_of_the_light_tool)
{
	fb_size_cases();
}

TEST(sw_model_gives_a_face_without_a_finite_range_no_size)
{
	fb_endless_cases();
}

TEST(sw_model_loads_turned_faces_a_light_tool_rounded_otherwise)
{
	fb_turned_cases();
}

/*
 * A translucent face with numedges corners is drawn: these four in turn,
 * or the first three once and then the fourth again and again. The view
 * keeps all of it (0), or with its first plane what is left (-1) or right
 * (1) of x = 8. Returns the number of pixels drawn; the face is refused
 * with why, unless that is NULL.
 */
static int
t_draw_translucent(int flags, int numedges, const float corners[4][3], qboolean inturn, int keep, const char *why)
{
	static const float vecs[2][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}};
	const fb_kind_t kind = {flags, numedges, 1, -1, -1};
	int *surfedges;
	int i, n = 0;

	fb_build(&kind, 1, 0);
	fb_shape(corners, vecs);
	surfedges = (int *)(fb_map + ((const dheader_t *)fb_map)->lumps[LUMP_SURFEDGES].fileofs);

	for (i = 3; i < FB_SURFEDGES && !inturn; i++)
	{
		surfedges[i] = 4;
	}

	for (i = 0; i < 4; i++)
	{
		VectorSet(view_clipplanes[i].normal, (i == 0) ? keep : 0, 0, 0);
		view_clipplanes[i].dist = (i == 0 && keep) ? 8 * keep : -1;
	}

	t_notexture.pixels[0] = t_texels;
	t_notexture.width = t_notexture.height = 64;
	memset(t_view, 0, sizeof(t_view));
	memset(t_alphamap, 1, sizeof(t_alphamap));
	t_spans[T_VIEW + 1].count = 17;

	Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len);
	Hunk_End();
	r_worldmodel = &mod_known[0];
	r_alpha_surfaces = mod_known[0].surfaces;

	if (why)
	{
		T_EXPECT_DROP(R_DrawAlphaSurfaces(NULL));
		T_CONSOLE_HAS(why);
	}
	else
	{
		R_DrawAlphaSurfaces(NULL);
	}

	/* the faces go with the map, so the next frame must not find them */
	T_CHECK(r_alpha_surfaces == NULL);
	T_EQ_INT(t_spans[T_VIEW + 1].count, 17);
	r_worldmodel = NULL;
	fb_free();

	for (i = 0; i < T_VIEW * T_VIEW; i++)
	{
		n += t_view[i];
	}

	return n;
}

TEST(sw_poly_draws_a_translucent_face_inside_its_arrays)
{
	static const int flags[] = {SURF_TRANS33, SURF_TRANS33 | SURF_WARP, SURF_TRANS66 | SURF_FLOWING};
	static const float square[4][3] = {{0, 0, 0}, {0, 16, 0}, {16, 16, 0}, {16, 0, 0}};
	/* on both sides of x = 8 in turn */
	static const float sides[4][3] = {{0, 0, 0}, {16, 0, 0}, {0, 16, 0}, {16, 16, 0}};
	/* at the bottom and the top in turn, and at the top and the bottom */
	static const float up[4][3] = {{0, 0, 0}, {4, 16, 0}, {8, 0, 0}, {12, 16, 0}};
	static const float down[4][3] = {{0, 16, 0}, {4, 0, 0}, {8, 16, 0}, {12, 0, 0}};
	int i, f;

	for (i = 0; i < (int)ARRLEN(flags); i++)
	{
		f = flags[i];

		/* 68 is the most that a plane may leave, and 128 the most that may be there before */
		T_EQ_INT(t_draw_translucent(f, 4, square, false, 0, NULL), 16 * 16);
		T_EQ_INT(t_draw_translucent(f, 68, square, false, 0, NULL), 16 * 16);
		t_draw_translucent(f, 69, square, false, 0, "too many points: 69");
		T_EQ_INT(t_draw_translucent(f, 70, square, false, -1, NULL), 8 * 16);
		T_EQ_INT(t_draw_translucent(f, 128, square, false, -1, NULL), 8 * 16);
		t_draw_translucent(f, 128, square, false, 0, "too many points: 128");
		t_draw_translucent(f, 129, square, false, -1, "face with 129 edges, at most 128");

		/* the plane makes 3 points of every 2 */
		t_draw_translucent(f, 44, sides, true, 1, NULL);
		t_draw_translucent(f, 64, sides, true, 1, "too many points: 96");
		t_draw_translucent(f, 128, sides, true, 1, "too many points: 192");

		/*
		 * One edge of the polygon comes down the view 34 times, and the
		 * other one once, so 16 rows are drawn: row n is n / 2 wide, or
		 * empty where the left edge is on the right.
		 */
		T_EQ_INT(t_draw_translucent(f, 68, up, true, 0, NULL), 60);
		T_EQ_INT(t_draw_translucent(f, 68, down, true, 0, NULL), 0);
	}
}

TEST(sw_light_point_over_a_face_without_samples_is_black)
{
	fb_light_point_cases();
}

TEST(sw_light_point_reads_no_sample_when_the_coordinate_is_out_of_reach)
{
	/* soft takes a coordinate that is 2^31 - 128 all over the face, texturemins -128 */
	static const float s[2][4] = {{1, 0, 0, 2147483520.0f}, {0, 1, 0, 0}};
	static const float t[2][4] = {{1, 0, 0, 0}, {0, 1, 0, 2147483520.0f}};

	fb_light_point_far_cases();
	fb_light_point_corner(s, 0);
	fb_light_point_corner(t, 0);
}

TEST(sw_model_loads_a_narrow_face_at_the_end_of_the_lump)
{
	fb_narrow_cases();
}

TEST(sw_model_loads_all_unlit_faces_of_a_map_that_was_never_lit)
{
	fb_mixed_unlit_cases();
}

TEST(sw_model_loads_sky_and_narrow_faces_in_one_lit_map)
{
	fb_mixed_lit_cases();
}

/* the rules are the same for the three renderers, so these are run once */
TEST(light_run_never_reads_past_the_room_behind_the_lump)
{
	fb_room_cases();
}

TEST(light_coords_are_on_the_face_or_on_none)
{
	fb_light_coords_cases();
}
