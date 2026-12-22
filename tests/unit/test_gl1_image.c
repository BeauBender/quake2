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
 * The OpenGL 1.x renderer's R_TextureMode over a change of r_anisotropic
 * (FIX444, src/client/refresh/gl1/gl1_image.c): it runs in the frame after
 * the change (gl1_main.c, RI_BeginFrame) and sets the level of the textures
 * that are loaded. 0 was left out, so they kept the level before it.
 *
 * The file is included whole; the renderer symbols it uses are stubbed
 * below, and glTexParameteri notes the level each texture runs.
 *
 * =======================================================================
 */

#include "test.h"

/* renamed for this object: test_gl1_model.c and test_sw_model.c stub them,
   or define one of their own */
#define R_Bind t_gl1i_Bind
#define R_FindImage t_gl1i_FindImage
#define R_FreeUnusedImages t_gl1i_FreeUnusedImages
#define R_ImageHasFreeSpace t_gl1i_ImageHasFreeSpace
#define d_8to24table t_gl1i_8to24table
#define draw_chars t_gl1i_draw_chars
#define gammatable t_gl1i_gammatable
#define gl_filter_max t_gl1i_filter_max
#define gl_filter_min t_gl1i_filter_min

#include "../../src/client/refresh/gl1/gl1_image.c"

/* the variables the file reads (gl_config and gl_state are
   test_gl1_model.c's); the ones after vid are for test_gl3_image.c too */
image_t *draw_chars, *r_notexture, *r_particletexture;
cvar_t *gl1_minlight, *gl1_palettedtexture, *gl1_picmip, *gl1_round_down;
cvar_t *gl_lightmap, *vid_gamma;
viddef_t vid;
cvar_t *gl_nobind, *gl_nolerp_list, *r_2D_unfiltered, *r_lerp_list;
cvar_t *r_scale8bittextures, *r_validation, *gl_anisotropic;

/* and what it calls: only R_TextureMode runs here */
void (APIENTRY *qglActiveTexture)(GLenum texture);
void (APIENTRY *qglClientActiveTexture)(GLenum texture);
void (APIENTRY *qglColorTableEXT)(GLenum target, GLenum format, GLsizei width, GLenum from,
	GLenum type, const GLvoid *data);
void (glDeleteTextures)(GLsizei n, const GLuint *t) { (void)n; (void)t; }
void (glTexEnvi)(GLenum t, GLenum p, GLint v) { (void)t; (void)p; (void)v; }
void (glTexImage2D)(GLenum t, GLint l, GLint f, GLsizei w, GLsizei h, GLint b, GLenum fmt,
	GLenum type, const GLvoid *p)
{
	(void)t; (void)l; (void)f; (void)w; (void)h; (void)b; (void)fmt; (void)type; (void)p;
}
void Scrap_Init(void) {}
int Scrap_AllocBlock(unsigned w, unsigned h, int *x, int *y, const unsigned *pic, int scrap_offset)
{
	(void)w; (void)h; (void)x; (void)y; (void)pic; (void)scrap_offset;

	return -1;
}
void SmoothColorImage(unsigned *dst, size_t size, size_t rstep) { (void)dst; (void)size; (void)rstep; }
qboolean
ResizeSTB(const byte *in, int iw, int ih, byte *out, int ow, int oh)
{
	(void)in; (void)iw; (void)ih; (void)out; (void)ow; (void)oh;

	return false;
}
struct image_s *
R_LoadImage(const char *name, const char *namewe, const char *ext, imagetype_t type,
	qboolean r_retexturing, loadimage_t load_image)
{
	(void)name; (void)namewe; (void)ext; (void)type; (void)r_retexturing; (void)load_image;

	return NULL;
}

/* the level each texture runs, 1 where nothing set it, as in OpenGL */
#define T_TEXTURES 3
static int t_level[T_TEXTURES + 1], t_bound;

void (glBindTexture)(GLenum target, GLuint texture)
{
	(void)target;
	t_bound = (texture <= T_TEXTURES) ? (int)texture : 0;   /* the scraps go to 0 */
}

void (glTexParameteri)(GLenum target, GLenum pname, GLint param)
{
	(void)target;

	if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT)
	{
		t_level[t_bound] = param;
	}
}

static cvar_t t_aniso;

static void t_setvalue(const char *name, float value)
{
	(void)name;
	t_aniso.value = value;
}

TEST(gl1_loaded_textures_take_every_anisotropy)
{
	static const struct { float value; int level; } sets[] = {
		{16, 16}, {0, 1}, {8, 8}, {0, 1}, {0.5f, 1}, {2, 2}, {1, 1}
	};
	static cvar_t zero, none = {.string = ""};
	void (*const old)(const char *, float) = ri.Cvar_SetValue;
	size_t i;

	memset(&gl_state, 0, sizeof(gl_state));
	gl_config.anisotropic = true;
	gl_config.max_anisotropy = 16;
	gl_anisotropic = &t_aniso;
	ri.Cvar_SetValue = t_setvalue;
	gl_nobind = r_2D_unfiltered = &zero;
	gl_nolerp_list = r_lerp_list = &none;
	numgltextures = T_TEXTURES;
	for (i = 0; i < T_TEXTURES; i++)
	{
		gltextures[i].texnum = (int)i + 1;
		gltextures[i].type = (i == 2) ? it_pic : it_wall;
		t_level[i + 1] = 1;
	}

	for (i = 0; i < ARRLEN(sets); i++)
	{
		t_aniso.value = sets[i].value;
		R_TextureMode("GL_LINEAR_MIPMAP_LINEAR");
		T_EQ_INT(t_level[1], sets[i].level);
		T_EQ_INT(t_level[2], sets[i].level);
		T_EQ_INT(t_level[3], 1);   /* a picture has no mipmaps, and is not filtered so */
	}

	/* a driver without the extension does not know the parameter */
	gl_config.anisotropic = false;
	t_level[1] = -1;
	R_TextureMode("GL_LINEAR_MIPMAP_LINEAR");
	T_EQ_INT(t_level[1], -1);

	numgltextures = 0;
	memset(gltextures, 0, sizeof(gltextures));
	memset(&gl_state, 0, sizeof(gl_state));
	memset(&gl_config, 0, sizeof(gl_config));
	ri.Cvar_SetValue = old;
}
