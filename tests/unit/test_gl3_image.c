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
 * The OpenGL 3.x renderer's GL3_TextureMode over a change of r_anisotropic
 * (FIX444, src/client/refresh/gl3/gl3_image.c): it runs in the frame after
 * the change (gl3_main.c, RI_BeginFrame) and sets the level of the textures
 * that are loaded. 0 was left out, so they kept the level before it.
 *
 * The file is included whole; the renderer symbols it uses are stubbed
 * below, and glTexParameteri notes the level each texture runs.
 *
 * =======================================================================
 */

#include "test.h"

/* renamed for this object: test_gl1_image.c, test_gl3_model.c and the other
   renderers' tests have one of their own */
#define GL3_FindImage t_gl3i_FindImage
#define GL3_FreeUnusedImages t_gl3i_FreeUnusedImages
#define GL3_ImageHasFreeSpace t_gl3i_ImageHasFreeSpace
#define draw_chars t_gl3i_draw_chars
#define gl_filter_max t_gl3i_filter_max
#define gl_filter_min t_gl3i_filter_min
#define modes t_gl3i_modes

#include "../../src/client/refresh/gl3/gl3_image.c"

/* the variables the file reads (gl3state is test_gl3_model.c's, the cvars
   are test_gl1_image.c's) */
gl3image_t *draw_chars, *gl3_particletexture;
gl3config_t gl3config;

/* and what it calls: only GL3_TextureMode runs here */
PFNGLDELETETEXTURESPROC glad_glDeleteTextures;
PFNGLGENERATEMIPMAPPROC glad_glGenerateMipmap;
PFNGLGENTEXTURESPROC glad_glGenTextures;
PFNGLTEXIMAGE2DPROC glad_glTexImage2D;

/* the level each texture runs, 1 where nothing set it, as in OpenGL */
#define T_TEXTURES 3
static int t_level[T_TEXTURES + 1], t_bound;

static void APIENTRY t_bind(GLenum target, GLuint texture)
{
	(void)target;
	t_bound = (texture <= T_TEXTURES) ? (int)texture : 0;
}

static void APIENTRY t_param(GLenum target, GLenum pname, GLint param)
{
	(void)target;

	if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT)
	{
		t_level[t_bound] = param;
	}
}

static void APIENTRY t_active(GLenum texture) { (void)texture; }

PFNGLACTIVETEXTUREPROC glad_glActiveTexture = t_active;
PFNGLBINDTEXTUREPROC glad_glBindTexture = t_bind;
PFNGLTEXPARAMETERIPROC glad_glTexParameteri = t_param;

static cvar_t t_aniso;

static void t_setvalue(const char *name, float value)
{
	(void)name;
	t_aniso.value = value;
}

TEST(gl3_loaded_textures_take_every_anisotropy)
{
	static const struct { float value; int level; } sets[] = {
		{16, 16}, {0, 1}, {8, 8}, {0, 1}, {0.5f, 1}, {2, 2}, {1, 1}
	};
	static cvar_t zero, none = {.string = ""};
	void (*const old)(const char *, float) = ri.Cvar_SetValue;
	size_t i;

	memset(&gl3state, 0, sizeof(gl3state));
	gl3config.anisotropic = true;
	gl3config.max_anisotropy = 16;
	gl_anisotropic = &t_aniso;
	ri.Cvar_SetValue = t_setvalue;
	gl_nobind = r_2D_unfiltered = &zero;
	gl_nolerp_list = r_lerp_list = &none;
	numgl3textures = T_TEXTURES;
	for (i = 0; i < T_TEXTURES; i++)
	{
		gl3textures[i].texnum = (int)i + 1;
		gl3textures[i].type = (i == 2) ? it_pic : it_wall;
		t_level[i + 1] = 1;
	}

	for (i = 0; i < ARRLEN(sets); i++)
	{
		t_aniso.value = sets[i].value;
		GL3_TextureMode("GL_LINEAR_MIPMAP_LINEAR");
		T_EQ_INT(t_level[1], sets[i].level);
		T_EQ_INT(t_level[2], sets[i].level);
		T_EQ_INT(t_level[3], 1);   /* a picture has no mipmaps, and is not filtered so */
	}

	/* a driver without the extension does not know the parameter */
	gl3config.anisotropic = false;
	t_level[1] = -1;
	GL3_TextureMode("GL_LINEAR_MIPMAP_LINEAR");
	T_EQ_INT(t_level[1], -1);

	numgl3textures = 0;
	memset(gl3textures, 0, sizeof(gl3textures));
	memset(&gl3state, 0, sizeof(gl3state));
	memset(&gl3config, 0, sizeof(gl3config));
	ri.Cvar_SetValue = old;
}
