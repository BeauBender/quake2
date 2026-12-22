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
 * The file is included whole; the renderer symbols it uses are stubbed
 * below (none of them is reached on the paths tested).
 *
 * =======================================================================
 */

#include "test.h"

/* renamed for this object: the other renderers' model files define it too */
#define registration_sequence t_gl3_registration_sequence

#include "../../src/client/refresh/gl3/gl3_model.c"

/* the renderer symbols gl3_model.c links against; none is reached on the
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
void GL3_SubdivideSurface(msurface_t *fa, gl3model_t *loadmodel)
{
	(void)fa;
	(void)loadmodel;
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
