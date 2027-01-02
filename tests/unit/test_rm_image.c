/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * And r_retexturing: any number but 0 loads the finer textures. And what
 * Retro uploads (TASK186).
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
/* without the last argument, R_LoadPic: a build that drops no unused code would ask for all that it calls */
#define R_LoadImage(name, namewe, ext, type, finer, load) t_rmi_LoadImage(name, namewe, ext, type, finer)
#define r_retexturing t_rmi_retexturing
#define r_validation t_rmi_validation
#define r_scale8bittextures t_rmi_scale8bittextures
#define gl_texturemode t_rmi_texturemode
#define vid_gamma t_rmi_vid_gamma
#define rm_upload_bytes t_rmi_upload_bytes
#define rmb_upload_refused t_rmi_upload_refused
#define rmb_texture_upload t_rmi_texture_upload
#define rmb_texture_free t_rmi_texture_free
#define SmoothColorImage t_rmi_SmoothColorImage
#define rm_rtsun_mean t_rmi_rtsun_mean
#define rm_inverse_intensity t_rmi_inverse_intensity
#define Scrap_Init t_rmi_Scrap_Init
#define GetPCXPalette t_rmi_GetPCXPalette
#define RM_Detail_Its t_rmi_Detail_Its
#define RM_Detail_Keep t_rmi_Detail_Keep
#define RM_Detail_Free t_rmi_Detail_Free
#define RM_Screens_Its t_rmi_Screens_Its

#include "../../src/client/refresh/metal/rm_image.c"

/* TASK437: rm_skin.c's, which rm_image.c calls; no picture here has detail */
void RM_Skin_Seen(const char *n, imagetype_t t, const byte *p, int w, int h, int b) { (void)n, (void)t, (void)p, (void)w, (void)h, (void)b; }
void RM_Skin_Upload(image_t *image) { (void)image; }
void RM_Skin_Keep(image_t *image) { (void)image; }
int RM_Skin_Slopes(void) { return 0; }
int RM_Skin_Wait(const image_t *skin) { (void)skin; return 0; }
void RM_Skin_Mesh(image_t *skin, const float *pos, const float (*uv)[2], const unsigned short *idx, int nt) { (void)skin, (void)pos, (void)uv, (void)idx, (void)nt; }
void RM_Skin_MD2(const model_t *mod, const void *file, int len) { (void)mod, (void)file, (void)len; }

cvar_t *gl_anisotropic, *r_2D_unfiltered, *gl_nolerp_list, *r_lerp_list;
static cvar_t t_aniso;
static int t_level, t_mode = RM_PRES_STOCK;

int
RM_PresentationMode(void)
{
	return t_mode;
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

static cvar_t t_retex;
cvar_t *r_retexturing = &t_retex, *r_validation = &t_retex;
static qboolean t_finer;

struct image_s *
t_rmi_LoadImage(const char *name, const char *namewe, const char *ext, imagetype_t type, qboolean finer)
{
	(void)name;
	(void)namewe;
	(void)ext;
	(void)type;
	t_finer = finer;
	return gltextures;
}

refimport_t ri = {.Cvar_SetValue = t_setvalue};

TEST(rm_loaded_textures_take_every_anisotropy)
{
	static const struct { float value; int level; } sets[] = {
		{16, 16}, {0, 0}, {8, 8}, {0, 0}, {0.5f, 0}, {2, 2}, {1, 1}, {64, 16}
	};
	/* two walls and a picture: a wall's sampler has the level, which rmb_samplers_set gives to that class alone */
	static const struct { imagetype_t type; int sampler; } images[] = {
		{it_wall, RMB_SAMPLER(RMB_SMP_MIP, 0)}, {it_pic, RMB_SAMPLER(RMB_SMP_FLAT, 0)},
		{it_wall, RMB_SAMPLER(RMB_SMP_MIP, 0)}
	};
	static cvar_t zero, none = {.string = ""};
	size_t i, k;

	gl_anisotropic = &t_aniso;
	r_2D_unfiltered = &zero;
	gl_nolerp_list = r_lerp_list = &none;
	numgltextures = sizeof(images) / sizeof(images[0]);

	for (k = 0; k < sizeof(images) / sizeof(images[0]); k++)
	{
		strcpy(gltextures[k].name, "t");	/* an empty name is in every list */
		gltextures[k].type = images[k].type;
		gltextures[k].texnum = (int)k + 1;
	}

	for (i = 0; i < sizeof(sets) / sizeof(sets[0]); i++)
	{
		t_level = -1;

		for (k = 0; k < sizeof(images) / sizeof(images[0]); k++)
		{
			gltextures[k].sampler = -1;
		}

		t_aniso.value = sets[i].value;
		R_TextureMode("GL_LINEAR_MIPMAP_LINEAR");
		T_EQ_INT(t_level, sets[i].level);

		for (k = 0; k < sizeof(images) / sizeof(images[0]); k++)
		{
			T_EQ_INT(gltextures[k].sampler, images[k].sampler);
		}
	}

	T_CHECK(t_aniso.value == 16);
	memset(gltextures, 0, sizeof(gltextures[0]) * numgltextures);
	numgltextures = 0;
}

/* TASK385: the menu calls r_retexturing on with any number but 0, and so does the loader, whose parameter is no float */
TEST(rm_any_number_but_0_loads_the_finer_textures)
{
	static const float on[] = {1, 0.5f, 0.001f, 2, -1};

	for (size_t i = 0; i < sizeof(on) / sizeof(on[0]); i++)
	{
		t_finer = false;
		t_retex.value = on[i];
		T_CHECK(R_FindImage("textures/t.wal", it_wall) == gltextures);
		T_CHECK(t_finer);
	}

	t_retex.value = 0;
	R_FindImage("textures/t.wal", it_wall);
	T_CHECK(!t_finer);
}

static cvar_t t_vid_gamma, t_scale8, t_intensity = {.value = 2}, t_texmode = {.string = "GL_LINEAR_MIPMAP_LINEAR"};
cvar_t *vid_gamma = &t_vid_gamma, *r_scale8bittextures = &t_scale8, *gl_texturemode = &t_texmode;
static int t_w, t_h;
static byte t_texel[4];

int
rm_upload_bytes(long w, long h, size_t max, size_t *bytes)
{
	*bytes = (size_t)w * (size_t)h * 4;
	return *bytes <= max;
}

int
rmb_texture_upload(int texnum, const unsigned char *data, int w, int h, int mipmap, int opaque)
{
	(void)texnum;
	(void)mipmap;
	(void)opaque;
	t_w = w;
	t_h = h;
	memcpy(t_texel, data, 4);
	return 1;
}

void rmb_texture_free(int texnum) { (void)texnum; }

/* TASK432: a wall's detail; the first texel it was asked about and the one it was given */
static int t_has_detail, t_asked, t_kept;

int
RM_Detail_Its(const image_t *image, const unsigned *data, int width, int height)
{
	(void)width;
	(void)height;
	t_asked = *(const byte *)data;
	return t_has_detail && (image->type == it_wall);
}

/* TASK449: asked beside it, with the same picture */
static int t_screen_asked;

void
RM_Screens_Its(const image_t *image, const unsigned *data, int width, int height)
{
	(void)image;
	(void)width;
	(void)height;
	t_screen_asked = *(const byte *)data;
}

void
RM_Detail_Keep(image_t *image, const unsigned *data, int width, int height)
{
	T_CHECK((image->upload_width == width) && (image->upload_height == height));
	t_kept = *(const byte *)data;
}

/* the walls it was called for, by the name that they still had */
static int t_freed;
static char t_freed_names[4][MAX_QPATH];

void
RM_Detail_Free(image_t *image)
{
	T_CHECK(t_freed < 4);

	if (t_freed < 4)
	{
		Q_strlcpy(t_freed_names[t_freed++], image->name, MAX_QPATH);
	}
}

void rmb_upload_refused(void) {}
void SmoothColorImage(unsigned *dst, size_t size, size_t rstep) { (void)dst; (void)size; (void)rstep; }
void rm_rtsun_mean(const unsigned char *px, size_t n, float *mean) { (void)px; (void)n; (void)mean; }
float rm_inverse_intensity(float g, float i) { return g / i; }
void Scrap_Init(void) {}
void GetPCXPalette(byte **colormap, unsigned *table) { (void)colormap; (void)table; }

static cvar_t *
t_cvar_get(const char *name, const char *value, int flags)
{
	(void)value;
	(void)flags;
	T_EQ_STR(name, "gl1_intensity");
	return &t_intensity;
}

/* one flat image of w by h texels of the grey 40 through R_Upload32; its size and first texel are in t_w, t_h and t_texel */
static void
t_upload(imagetype_t type, int w, int h)
{
	unsigned *px = malloc((size_t)w * h * 4);
	image_t image = {.type = type};

	for (int i = 0; i < w * h; i++)
	{
		memcpy(&px[i], (const byte[4]){40, 40, 40, 255}, 4);
	}

	R_Upload32(&image, px, w, h, type != it_pic);
	T_CHECK((image.upload_width == t_w) && (image.upload_height == t_h));
	free(px);
}

/*
 * TASK186: Retro resamples a texture before the intensity, as id's
 * renderer did, so a texel between a dark and a bright one is the
 * intensity of their mean and not the mean of two clamped values; and one
 * texel with alpha in the source makes the whole image ARGB4444.
 */
TEST(rm_retro_resamples_before_the_intensity_and_keeps_the_alpha_class)
{
	static cvar_t zero, none = {.string = ""};
	static const byte dark[3][4] = {{0, 0, 0, 255}, {200, 200, 200, 255}, {200, 200, 200, 255}};
	static const byte clear[2][4] = {{100, 100, 100, 255}, {100, 100, 100, 0}};
	image_t image = {.type = it_skin};
	unsigned px[3];

	gl_anisotropic = &t_aniso;
	r_2D_unfiltered = &zero;
	gl_nolerp_list = r_lerp_list = &none;
	ri.Cvar_Get = t_cvar_get;
	t_vid_gamma.value = 1;
	t_mode = RM_PRES_RETRO;
	R_InitImages();

	/* 3 texels become 2: the first is half 0 and half 200, 100, and the intensity makes it 200; the other way round it is 127 */
	memcpy(px, dark, sizeof(dark));
	R_Upload32(&image, px, 3, 1, true);
	T_CHECK((t_w == 2) && (t_h == 1) && (t_texel[0] == mtl_retro_quant(200, 5, 0)));

	memcpy(px, clear, sizeof(clear));
	R_Upload32(&image, px, 2, 1, true);
	T_CHECK((t_w == 2) && (t_h == 1) && (t_texel[0] == mtl_retro_quant(200, 4, 0)));
	T_CHECK(mtl_retro_quant(200, 4, 0) != mtl_retro_quant(200, 5, 0));

	t_mode = RM_PRES_STOCK;
	ri.Cvar_Get = NULL;
}

/*
 * TASK186: under Retro vid_gamma is in no texture, table or colour of the
 * 3D view, whose pass has it, and a skin's sides are powers of two; a
 * picture of the 2D layer is what it is in stock, and so is stock itself.
 */
TEST(rm_retro_leaves_the_gamma_to_its_pass)
{
	static cvar_t zero, none = {.string = ""};
	byte pic;

	gl_anisotropic = &t_aniso;
	r_2D_unfiltered = &zero;
	gl_nolerp_list = r_lerp_list = &none;
	ri.Cvar_Get = t_cvar_get;
	t_vid_gamma.value = 1.6f;

	t_mode = RM_PRES_STOCK;
	R_InitImages();
	T_CHECK((rm_sw_gamma == 1.6f) && (rm_2d_gamma == 1.6f));
	T_CHECK((gammatable[40] > 70) && !memcmp(gammatable, gammatable2d, sizeof(gammatable)));
	t_upload(it_skin, 260, 195);
	T_CHECK((t_w == 260) && (t_h == 195) && (t_texel[0] == gammatable[80]));
	t_upload(it_pic, 260, 195);
	pic = t_texel[0];
	T_CHECK((t_w == 260) && (t_h == 195) && (pic == gammatable[40]));

	t_mode = RM_PRES_RETRO;
	R_InitImages();
	T_CHECK((rm_sw_gamma == 1) && (rm_2d_gamma == 1.6f));
	T_CHECK((gammatable[40] == 40) && (gammatable2d[40] == pic));
	t_upload(it_skin, 260, 195);
	T_CHECK((t_w == 256) && (t_h == 128) && (t_texel[0] == mtl_retro_quant(80, 5, 0)));
	t_upload(it_wall, 64, 128);
	T_CHECK((t_w == 64) && (t_h == 128) && (t_texel[0] == mtl_retro_quant(80, 5, 0)));
	t_upload(it_pic, 260, 195);
	T_CHECK((t_w == 260) && (t_h == 195) && (t_texel[0] == pic));

	t_mode = RM_PRES_STOCK;
	ri.Cvar_Get = NULL;
}

/* TASK432: whether a picture is the game's is asked before the intensity changes it, and its detail is made from what is drawn; Retro has none */
TEST(rm_a_walls_detail_is_asked_before_the_intensity)
{
	static cvar_t zero, none = {.string = ""};

	gl_anisotropic = &t_aniso;
	r_2D_unfiltered = &zero;
	gl_nolerp_list = r_lerp_list = &none;
	ri.Cvar_Get = t_cvar_get;
	t_vid_gamma.value = 1;
	R_InitImages();
	t_has_detail = 1;

	t_asked = t_kept = t_screen_asked = -1;
	t_upload(it_wall, 64, 128);
	T_CHECK((t_asked == 40) && (t_kept == 80));
	T_EQ_INT(t_screen_asked, 40);   /* TASK449: the screens are asked with the picture before its change too */

	t_asked = t_kept = t_screen_asked = -1;
	t_mode = RM_PRES_RETRO;
	t_upload(it_wall, 64, 128);
	T_CHECK((t_asked == -1) && (t_kept == -1));
	T_EQ_INT(t_screen_asked, -1);

	t_mode = RM_PRES_STOCK;
	t_has_detail = 0;
	t_upload(it_wall, 64, 128);
	T_CHECK(t_kept == -1);
	ri.Cvar_Get = NULL;
}

/* TASK432: a wall's detail goes with the wall, at a level that does not have it and at the end; the texture of a wall that stays keeps it */
TEST(rm_a_walls_detail_is_freed_with_the_wall)
{
	static const char *names[3] = { "textures/t/gone.wal", "textures/t/stays.wal", "pics/t.pcx" };

	memset(gltextures, 0, 3 * sizeof(gltextures[0]));
	r_notexture = r_particletexture = NULL;

	for (int i = 0; i < 3; i++)
	{
		Q_strlcpy(gltextures[i].name, names[i], sizeof(gltextures[i].name));
		gltextures[i].type = (i == 2) ? it_pic : it_wall;
		gltextures[i].texnum = 100 + i;
		gltextures[i].registration_sequence = (i == 1) ? 7 : 6;
	}

	numgltextures = 3;
	registration_sequence = 7;

	t_freed = 0;
	R_FreeUnusedImages();
	T_EQ_INT(t_freed, 1);
	T_EQ_STR(t_freed_names[0], names[0]);
	T_CHECK(!gltextures[0].name[0] && gltextures[1].name[0]);

	t_freed = 0;
	R_ShutdownImages();
	T_EQ_INT(t_freed, 2);
	T_EQ_STR(t_freed_names[0], names[1]);
	T_EQ_STR(t_freed_names[1], names[2]);
	T_EQ_INT(numgltextures, 0);
}
