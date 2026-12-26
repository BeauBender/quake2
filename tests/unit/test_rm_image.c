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
 * R_TextureMode of the Metal renderer (rm_image.c, included whole): a
 * change of r_anisotropic reaches the samplers of the loaded textures, down
 * to none, and a level above the largest is written back as the largest.
 * The OpenGL renderers had a test each of their own code until TASK382.
 *
 * =======================================================================
 */

#include "test.h"

/* names that other included renderer files of this suite define too */
#define R_FindImage t_rmi_FindImage
#define R_FreeUnusedImages t_rmi_FreeUnusedImages
#define R_ImageHasFreeSpace t_rmi_ImageHasFreeSpace
#define R_InitImages t_rmi_InitImages
#define R_ShutdownImages t_rmi_ShutdownImages
#define R_TextureMode t_rmi_TextureMode
#define R_ImageList_f t_rmi_ImageList_f
#define registration_sequence t_rmi_registration_sequence
#define gltextures t_rmi_gltextures
#define numgltextures t_rmi_numgltextures
#define ri t_rmi_ri
#define rmb_samplers_set t_rmi_samplers_set
#define gl_anisotropic t_rmi_anisotropic
#define r_2D_unfiltered t_rmi_2D_unfiltered
#define gl_nolerp_list t_rmi_nolerp_list
#define r_lerp_list t_rmi_lerp_list
#define d_8to24table t_rmi_d_8to24table
#define RM_PresentationMode t_rmi_PresentationMode

#include "../../src/client/refresh/metal/rm_image.c"

cvar_t *gl_anisotropic, *r_2D_unfiltered, *gl_nolerp_list, *r_lerp_list;
static cvar_t t_aniso;
static int t_level;

int
RM_PresentationMode(void)
{
	return RM_PRES_STOCK;
}

void
rmb_samplers_set(int min, int mag_linear, int aniso)
{
	(void)min;
	(void)mag_linear;
	t_level = aniso;
}

static void
t_setvalue(const char *name, float value)
{
	T_EQ_STR(name, "r_anisotropic");
	t_aniso.value = value;
}

refimport_t ri = {.Cvar_SetValue = t_setvalue};

TEST(rm_loaded_textures_take_every_anisotropy)
{
	static const struct { float value; int level; } sets[] = {
		{16, 16}, {0, 0}, {8, 8}, {0, 0}, {0.5f, 0}, {2, 2}, {1, 1}, {64, 16}
	};
	static cvar_t zero, none = {.string = ""};
	size_t i;

	gl_anisotropic = &t_aniso;
	r_2D_unfiltered = &zero;
	gl_nolerp_list = r_lerp_list = &none;

	for (i = 0; i < sizeof(sets) / sizeof(sets[0]); i++)
	{
		t_level = -1;
		t_aniso.value = sets[i].value;
		R_TextureMode("GL_LINEAR_MIPMAP_LINEAR");
		T_EQ_INT(t_level, sets[i].level);
	}

	T_CHECK(t_aniso.value == 16);
}
