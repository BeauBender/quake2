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
 * The OpenGL 1.x renderer's Mod_ForName against a name its slot cannot
 * hold (FIX40, src/client/refresh/gl1/gl1_model.c): the name was copied
 * with strcpy() into a char[MAX_QPATH] slot, so a name of MAX_QPATH
 * characters or more ran past it. It is now refused with ERR_DROP before
 * it is looked up, and takes no slot.
 *
 * And its Mod_LoadBrushModel against a face whose light samples leave the
 * lighting lump and a warped face of too many edges (FIX17): the edges
 * were copied into a fixed array before they were counted.
 *
 * And its R_LightPoint over a face without samples (FIX17): it gave the
 * colour of the light point before it.
 *
 * The file is included whole, and gl1_warp.c, which cuts the warped faces,
 * and gl1_light.c; the renderer symbols they use are stubbed below (none of
 * them matters on the paths tested).
 *
 * =======================================================================
 */

#include "test.h"

/* the names gl1 shares with the other renderers' stubs (test_sw_model.c,
   test_rm_md5load.c) are renamed for this object, so that all link */
#define R_FindImage t_gl1_FindImage
#define r_worldmodel t_gl1_worldmodel
#define r_viewcluster t_gl1_viewcluster
#define r_oldviewcluster t_gl1_oldviewcluster
#define r_notexture t_gl1_notexture
#define R_FreeUnusedImages t_gl1_FreeUnusedImages
#define R_ImageHasFreeSpace t_gl1_ImageHasFreeSpace
#define R_NewMap t_gl1_NewMap
#define Mod_FreeAll t_gl1_Mod_FreeAll
#define Mod_Init t_gl1_Mod_Init
#define Mod_ClusterPVS t_gl1_Mod_ClusterPVS
#define Mod_Modellist_f t_gl1_Mod_Modellist_f
#define Mod_Free t_gl1_Mod_Free
#define registration_sequence t_gl1_registration_sequence
#define R_LightPoint t_gl1_LightPoint
#define R_PushDlights t_gl1_PushDlights
#define R_BuildLightMap t_gl1_BuildLightMap
#define r_framecount t_gl1_framecount

#include "../../src/client/refresh/gl1/gl1_model.c"
#include "../../src/client/refresh/gl1/gl1_warp.c"
#include "../../src/client/refresh/gl1/gl1_light.c"
#define FB_WORLD r_worldmodel
#define FB_LIGHTPOINT R_LightPoint
#include "facebounds.h"

/* the renderer symbols the three files link against; none matters on the
   paths tested */
model_t *r_worldmodel;
int r_viewcluster, r_oldviewcluster;
image_t *r_notexture;

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;

	return NULL;
}

void R_FreeUnusedImages(void) {}
qboolean R_ImageHasFreeSpace(void) { return false; }
void LM_BeginBuildingLightmaps(model_t *m) { (void)m; }
void LM_BuildPolygonFromSurface(model_t *currentmodel, msurface_t *fa)
{
	(void)currentmodel;
	(void)fa;
}
void LM_CreateSurfaceLightmap(msurface_t *surf) { (void)surf; }
void LM_EndBuildingLightmaps(void) {}

/* what gl1_warp.c draws with */
glbuffer_t gl_buf;
glconfig_t gl_config;
refdef_t r_newrefdef;
vec3_t r_origin;
cvar_t *r_farsee;
qboolean R_Bind(int texnum) { (void)texnum; return false; }
void R_SetBufferIndices(GLenum primitive, GLuint vertices_num)
{
	(void)primitive;
	(void)vertices_num;
}
struct image_s *
GetSkyImage(const char *skyname, const char *surfname, qboolean palettedtexture,
	findimage_t find_image)
{
	(void)skyname;
	(void)surfname;
	(void)palettedtexture;
	(void)find_image;

	return NULL;
}
/* the names are in brackets because a debug build (DEBUG, and so ASAN and
   UBSAN) makes a macro of each call, with glCheckError_ behind it
   (gl1/header/local.h) */
#ifdef DEBUG
void glCheckError_(const char *file, const char *function, int line)
{
	(void)file;
	(void)function;
	(void)line;
}
#endif
void (glDisableClientState)(GLenum array) { (void)array; }
void (glEnableClientState)(GLenum array) { (void)array; }
void (glDrawArrays)(GLenum mode, GLint first, GLsizei count) { (void)mode; (void)first; (void)count; }
void (glPopMatrix)(void) {}
void (glPushMatrix)(void) {}
void (glRotatef)(GLfloat a, GLfloat x, GLfloat y, GLfloat z) { (void)a; (void)x; (void)y; (void)z; }
void (glTranslatef)(GLfloat x, GLfloat y, GLfloat z) { (void)x; (void)y; (void)z; }
void (glTexCoordPointer)(GLint n, GLenum t, GLsizei s, const GLvoid *p) { (void)n; (void)t; (void)s; (void)p; }
void (glVertexPointer)(GLint n, GLenum t, GLsizei s, const GLvoid *p) { (void)n; (void)t; (void)s; (void)p; }

/* and gl1_light.c; r_modulate is here for test_gl3_model.c and test_sw_model.c too */
cvar_t *r_modulate, *gl1_flashblend;
int r_framecount;
vec3_t vpn, vright, vup;
byte gammatable[256];
glstate_t gl_state;
void R_ApplyGLBuffer(void) {}
void R_UpdateGLBuffer(buffered_draw_t type, int colortex, int lighttex, int flags, float alpha)
{
	(void)type;
	(void)colortex;
	(void)lighttex;
	(void)flags;
	(void)alpha;
}
void (glBlendFunc)(GLenum s, GLenum d) { (void)s; (void)d; }
void (glColor4f)(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { (void)r; (void)g; (void)b; (void)a; }
void (glDepthMask)(GLboolean on) { (void)on; }
void (glDisable)(GLenum cap) { (void)cap; }
void (glEnable)(GLenum cap) { (void)cap; }
void (glShadeModel)(GLenum mode) { (void)mode; }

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

TEST(gl1_model_forname_refuses_a_name_the_slot_cannot_hold)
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

TEST(gl1_model_forname_accepts_a_name_one_shorter_than_the_slot)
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

TEST(gl1_model_loads_a_map_whose_lumps_start_anywhere)
{
	fb_placed_cases();
}

TEST(gl1_model_refuses_light_samples_outside_the_lump)
{
	fb_light_cases();
}

TEST(gl1_model_loads_a_map_that_was_never_lit)
{
	fb_unlit_map_cases();
}

TEST(gl1_model_loads_a_sky_face_without_samples)
{
	fb_sky_cases();
}

TEST(gl1_model_gives_a_face_the_light_map_size_of_the_light_tool)
{
	fb_size_cases();
}

TEST(gl1_model_gives_a_face_without_a_finite_range_no_size)
{
	fb_endless_cases();
}

TEST(gl1_model_loads_turned_faces_a_light_tool_rounded_otherwise)
{
	fb_turned_cases();
}

TEST(gl1_light_point_over_a_face_without_samples_is_black)
{
	fb_light_point_cases();
}

TEST(gl1_light_point_reads_no_sample_when_the_coordinate_is_out_of_reach)
{
	fb_light_point_far_cases();
}

TEST(gl1_model_loads_a_narrow_face_at_the_end_of_the_lump)
{
	fb_narrow_cases();
}

TEST(gl1_model_loads_all_unlit_faces_of_a_map_that_was_never_lit)
{
	fb_mixed_unlit_cases();
}

TEST(gl1_model_loads_sky_and_narrow_faces_in_one_lit_map)
{
	fb_mixed_lit_cases();
}

TEST(gl1_model_refuses_a_warped_face_of_too_many_edges)
{
	fb_warp_cases();
}

/* the light map that soft's surface cache is held to in test_sw_model.c (FIX480) */
TEST(gl1_light_map_holds_the_light_of_a_turned_wall_of_240_units)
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

TEST(gl1_model_refuses_a_file_without_a_whole_file_id)
{
	fb_short_file_cases();
}

TEST(gl1_model_refuses_a_submodel_outside_the_faces_and_nodes)
{
	fb_submodel_cases();
}

TEST(gl1_model_refuses_a_map_that_takes_too_much_memory)
{
	fb_hunk_cases();
}

TEST(gl1_model_refuses_a_face_without_a_texinfo)
{
	fb_texinfo_cases();
}

TEST(gl1_model_counts_the_pieces_of_a_warped_face)
{
	fb_warp_memory_cases();
}
