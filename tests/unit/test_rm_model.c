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
 * The Metal renderer's Mod_ForName against a name its slot cannot hold
 * (FIX40), its Mod_LoadBrushModel against a face whose light samples leave
 * the lighting lump and a warped face of too many edges (FIX17), and its
 * R_LightPoint over a face without samples (FIX17): the cases of
 * facebounds.h, which the software renderer's loader runs too
 * (test_sw_model.c). Until TASK382 they ran on the OpenGL renderers'.
 *
 * rm_model.c is included whole, with rm_light.c and rm_warp.c; the renderer
 * symbols they use are stubbed below (none of them matters on the paths
 * tested). tests/metal/rm_lightload_test.c has the light data from the file
 * to the light maps.
 *
 * =======================================================================
 */

#include "test.h"

/* the names rm shares with the other renderers' stubs (test_sw_model.c,
   test_rm_md5load.c) are renamed for this object, so that all link */
#define R_FindImage t_rm_FindImage
#define r_worldmodel t_rm_worldmodel
#define r_viewcluster t_rm_viewcluster
#define r_oldviewcluster t_rm_oldviewcluster
#define r_notexture t_rm_notexture
#define R_FreeUnusedImages t_rm_FreeUnusedImages
#define R_ImageHasFreeSpace t_rm_ImageHasFreeSpace
#define R_NewMap t_rm_NewMap
#define Mod_FreeAll t_rm_Mod_FreeAll
#define Mod_Init t_rm_Mod_Init
#define Mod_ClusterPVS t_rm_Mod_ClusterPVS
#define Mod_Modellist_f t_rm_Mod_Modellist_f
#define Mod_Free t_rm_Mod_Free
#define registration_sequence t_rm_registration_sequence
#define R_LightPoint t_rm_LightPoint
#define R_PushDlights t_rm_PushDlights
#define R_BuildLightMap t_rm_BuildLightMap
#define r_framecount t_rm_framecount
#define ri t_rm_ri

#include "../../src/client/refresh/metal/rm_model.c"
#include "../../src/client/refresh/metal/rm_warp.c"
#include "../../src/client/refresh/metal/rm_light.c"
#define FB_WORLD r_worldmodel
#define FB_LIGHTPOINT R_LightPoint
#define FB_RANGE_WHY "outside the lightmap's range"
#define FB_WARP_WHY "warped) cannot be subdivided within the limits"
#define FB_WARP_HALF_WHY FB_WARP_WHY
#include "facebounds.h"

/* what the three files link against and no other test defines */
refimport_t ri = {.Sys_Error = Com_Error};
model_t *r_worldmodel;
int r_viewcluster, r_oldviewcluster;
static image_t t_notexture = {.width = 64, .height = 64, .texnum = 1};
image_t *r_notexture = &t_notexture;
int registration_sequence;
int r_framecount;
/* r_modulate is here for test_sw_model.c too */
cvar_t *r_modulate, *gl1_flashblend;

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;

	return NULL;
}

void R_FreeUnusedImages(void) {}
qboolean R_ImageHasFreeSpace(void) { return false; }
static cvar_t t_off;
cvar_t *metal_stats = &t_off, *r_farsee = &t_off;
static cvar_t t_colored = { .value = 1 };	/* its default */
cvar_t *gl3_colorlight = &t_colored;
refdef_t r_newrefdef;
image_t gltextures[MAX_GLTEXTURES];
qboolean LM_BeginBuildingLightmaps(void) { return true; }
qboolean LM_CreateSurfaceLightmap(msurface_t *surf) { (void)surf; return true; }
int LM_EndBuildingLightmaps(void) { return 1; }
void LM_FreeLightmapBuffers(void) {}
int LM_UploadSlices(int first) { (void)first; return 1; }
void RM_RT_ModelFree(const struct model_s *m) { (void)m; }
void RM_RTD_BrushLoaded(const char *n, const byte *b, const dheader_t *h) { (void)n; (void)b; (void)h; }
int rmb_buffer_static(const void *data, size_t size) { (void)data; (void)size; return 1; }
void rmb_buffer_free(int id) { (void)id; }
void rmb_texture_free(int id) { (void)id; }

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

TEST(rm_model_forname_refuses_a_name_the_slot_cannot_hold)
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
		/* a new slot may be counted, and it is empty: the next name takes it */
		T_CHECK(mod_numknown == before || (mod_numknown == before + 1 && !mod_known[before].name[0]));
	}
}

TEST(rm_model_forname_accepts_a_name_one_shorter_than_the_slot)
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

TEST(rm_model_loads_a_map_whose_lumps_start_anywhere)
{
	fb_placed_cases();
}

TEST(rm_model_refuses_light_samples_outside_the_lump)
{
	fb_light_cases();
}

TEST(rm_model_loads_a_map_that_was_never_lit)
{
	fb_unlit_map_cases();
}

TEST(rm_model_loads_a_sky_face_without_samples)
{
	fb_sky_cases();
}

TEST(rm_model_gives_a_face_the_light_map_size_of_the_light_tool)
{
	fb_size_cases();
}

TEST(rm_model_refuses_a_face_without_a_finite_range)
{
	fb_endless_cases();
}

TEST(rm_model_loads_turned_faces_a_light_tool_rounded_otherwise)
{
	fb_turned_cases();
}

TEST(rm_light_point_over_a_face_without_samples_is_black)
{
	fb_light_point_cases();
}

TEST(rm_model_refuses_a_face_whose_coordinate_no_light_point_can_reach)
{
	fb_light_point_far_cases();
}

TEST(rm_model_loads_a_narrow_face_at_the_end_of_the_lump)
{
	fb_narrow_cases();
}

TEST(rm_model_loads_all_unlit_faces_of_a_map_that_was_never_lit)
{
	fb_mixed_unlit_cases();
}

TEST(rm_model_loads_sky_and_narrow_faces_in_one_lit_map)
{
	fb_mixed_lit_cases();
}

TEST(rm_model_refuses_a_warped_face_of_too_many_edges)
{
	fb_warp_cases();
}

/* the light map that soft's surface cache is held to in test_sw_model.c (FIX480) */
TEST(rm_light_map_holds_the_light_of_a_turned_wall_of_240_units)
{
	byte dest[6][18][4];
	int s, t;

	fb_build_turned_wall();
	fb_light_world();
	T_EQ_INT(r_worldmodel->surfaces[0].extents[0], 272);
	T_EQ_INT(r_worldmodel->surfaces[0].extents[1], 80);
	R_BuildLightMap(&r_worldmodel->surfaces[0], dest[0][0], sizeof(dest[0]));

	for (t = 0; t < 6; t++)
	{
		for (s = 0; s < 18; s++)
		{
			/* the alpha is the brightest colour, before the gamma table */
			T_EQ_INT(dest[t][s][3], fb_turned_wall_light(s, t));
		}
	}

	r_worldmodel = NULL;
	fb_free();
}
