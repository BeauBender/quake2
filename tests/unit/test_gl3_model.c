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
 * The OpenGL 3.x renderer's Mod_ForName against a name its slot cannot
 * hold (FIX40, src/client/refresh/gl3/gl3_model.c): the name was copied
 * with strcpy() into a char[MAX_QPATH] slot, so a name of MAX_QPATH
 * characters or more ran past it. It is now refused with ERR_DROP before
 * it is looked up, and takes no slot.
 *
 * And its Mod_LoadBrushModel against a face whose light samples leave the
 * lighting lump and a warped face of too many edges (FIX17): the edges
 * were copied into a fixed array before they were counted.
 *
 * And its GL3_LightPoint over a face without samples (FIX17): it gave the
 * colour of the light point before it.
 *
 * The file is included whole, and gl3_warp.c, which cuts the warped faces,
 * and gl3_light.c; the renderer symbols they use are stubbed below (none of
 * them matters on the paths tested).
 *
 * =======================================================================
 */

#include "test.h"

/* renamed for this object: the other renderers' files define them too */
#define registration_sequence t_gl3_registration_sequence
#define c_sky t_gl3_c_sky
#define skyclip t_gl3_skyclip
#define st_to_vec t_gl3_st_to_vec
#define vec_to_st t_gl3_vec_to_st
#define lightspot t_gl3_lightspot
#define r_dlightframecount t_gl3_dlightframecount
/* the matrix functions gl3_main.c gives the renderer */
#define HANDMADE_MATH_IMPLEMENTATION

#include "../../src/client/refresh/gl3/gl3_model.c"
#include "../../src/client/refresh/gl3/gl3_warp.c"
#include "../../src/client/refresh/gl3/gl3_light.c"
#define FB_WORLD gl3_worldmodel
#define FB_LIGHTPOINT GL3_LightPoint
#include "facebounds.h"

/* the renderer symbols the three files link against; none matters on the
   paths tested */
gl3model_t *gl3_worldmodel;
gl3image_t *gl3_notexture;
int gl3_viewcluster, gl3_viewcluster2, gl3_oldviewcluster, gl3_oldviewcluster2;
gl3state_t gl3state;

gl3image_t *GL3_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;

	return NULL;
}
void GL3_FreeUnusedImages(void) {}
qboolean GL3_ImageHasFreeSpace(void) { return false; }
void GL3_LM_BuildPolygonFromSurface(gl3model_t *currentmodel, msurface_t *fa)
{
	(void)currentmodel;
	(void)fa;
}
void GL3_LM_CreateSurfaceLightmap(msurface_t *surf) { (void)surf; }
void GL3_LM_BeginBuildingLightmaps(gl3model_t *m) { (void)m; }
void GL3_LM_EndBuildingLightmaps(void) {}

/* what gl3_warp.c draws with (r_newrefdef, r_farsee and GetSkyImage are test_gl1_model.c's) */
vec3_t gl3_origin;
cvar_t *r_palettedtexture;
void GL3_Add3DdrawCmdToBatch(const gl3_3D_vtx_t *verts, int numVerts, GLenum drawMode,
	gl3drawCmd_t drawCmd)
{
	(void)verts;
	(void)numVerts;
	(void)drawMode;
	(void)drawCmd;
}
void GL3_SetDrawCmdTransMatrix(gl3drawCmd_t *drawCmd, hmm_mat4 mat)
{
	(void)drawCmd;
	(void)mat;
}

/* and gl3_light.c (r_modulate is test_gl1_model.c's) */
gl3lightmapstate_t gl3_lms;
int gl3_framecount;
void GL3_UpdateUBOLights(void) {}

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

TEST(gl3_model_forname_refuses_a_name_the_slot_cannot_hold)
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

TEST(gl3_model_forname_accepts_a_name_one_shorter_than_the_slot)
{
	char name[MAX_QPATH + 1];
	int before = mod_numknown;
	gl3model_t *mod;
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

TEST(gl3_model_loads_a_map_whose_lumps_start_anywhere)
{
	fb_placed_cases();
}

TEST(gl3_model_refuses_light_samples_outside_the_lump)
{
	fb_light_cases();
}

TEST(gl3_model_loads_a_map_that_was_never_lit)
{
	fb_unlit_map_cases();
}

TEST(gl3_model_loads_a_sky_face_without_samples)
{
	fb_sky_cases();
}

TEST(gl3_model_gives_a_face_the_light_map_size_of_the_light_tool)
{
	fb_size_cases();
}

TEST(gl3_model_gives_a_face_without_a_finite_range_no_size)
{
	fb_endless_cases();
}

TEST(gl3_model_loads_turned_faces_a_light_tool_rounded_otherwise)
{
	fb_turned_cases();
}

TEST(gl3_light_point_over_a_face_without_samples_is_black)
{
	fb_light_point_cases();
}

TEST(gl3_light_point_reads_no_sample_when_the_coordinate_is_out_of_reach)
{
	fb_light_point_far_cases();
}

TEST(gl3_model_loads_a_narrow_face_at_the_end_of_the_lump)
{
	fb_narrow_cases();
}

TEST(gl3_model_loads_all_unlit_faces_of_a_map_that_was_never_lit)
{
	fb_mixed_unlit_cases();
}

TEST(gl3_model_loads_sky_and_narrow_faces_in_one_lit_map)
{
	fb_mixed_lit_cases();
}

TEST(gl3_model_refuses_a_warped_face_of_too_many_edges)
{
	fb_warp_cases();
}

TEST(gl3_model_refuses_a_file_without_a_whole_file_id)
{
	fb_short_file_cases();
}

TEST(gl3_model_refuses_a_submodel_outside_the_faces_and_nodes)
{
	fb_submodel_cases();
}

TEST(gl3_model_refuses_a_map_that_takes_too_much_memory)
{
	fb_hunk_cases();
}

TEST(gl3_model_refuses_a_face_without_a_texinfo)
{
	fb_texinfo_cases();
}

TEST(gl3_model_counts_the_pieces_of_a_warped_face)
{
	fb_warp_memory_cases();
}
