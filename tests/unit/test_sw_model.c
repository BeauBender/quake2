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
 * lighting lump, and its R_LightPoint over a face without samples (FIX17).
 *
 * The file is included whole, and sw_light.c; the renderer symbols they use
 * are stubbed below (none of them matters on the paths tested).
 *
 * =======================================================================
 */

#include "test.h"
/* test_rm_md5load.c has one of its own */
#define R_FindImage t_swm_FindImage
#include "../../src/client/refresh/soft/sw_model.c"
#include "../../src/client/refresh/soft/sw_light.c"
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

TEST(sw_model_loads_turned_faces_a_light_tool_rounded_otherwise)
{
	fb_turned_cases();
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
