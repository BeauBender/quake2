/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * =======================================================================
 *
 * The light of the game's screens in the scene (TASK455,
 * rm_screenlightscene.c), with a fake ri and renderer: which faces of a map
 * give it, in which style, and what a view puts in the table of styles.
 * tests/check-ref-metal.sh builds this for its mutants, with another copy of
 * the file.
 *
 * =======================================================================
 */

#include <math.h>

#include "test.h"

/* the names other tests' stubs have too are renamed for this object */
#define ri t_sl_ri
#define r_newrefdef t_sl_refdef
#define RM_Effect t_sl_Effect
#define RM_Screens_On t_sl_Screens_On
#define RM_Screens_Glow t_sl_Screens_Glow
#define RM_RTDir_Face t_sl_Face

#ifndef T_SCREENLIGHT_SCENE
#define T_SCREENLIGHT_SCENE "../../src/client/refresh/metal/rm_screenlightscene.c"
#endif
#include T_SCREENLIGHT_SCENE
#include "../../src/client/refresh/metal/header/rm_detail.h"

refdef_t r_newrefdef;
static cvar_t t_cv;
static int t_glass = 1;

static cvar_t *
t_Cvar_Get(const char *name, const char *value, int flags)
{
	T_EQ_STR(name, "r_rt_screens");
	T_EQ_STR(value, "0");
	T_EQ_INT(flags, 0);   /* not saved */
	t_cv.value = 0.0f;
	return &t_cv;
}

refimport_t ri = { .Cvar_Get = t_Cvar_Get };

float RM_Effect(const cvar_t *cv) { return cv->value; }
int RM_Screens_On(void) { return t_glass; }

/* the images: 0 a wall, 1 a screen, 2 one that is dark, 3 and 4 a sign lit and dark, 5 another screen */
static image_t t_img[6];
static const float t_glow[6][3] = { { 0, 0, 0 }, { 0.2f, 0.1f, 0.05f }, { 0, 0, 0 }, { 0.4f, 0.1f, 0 }, { 0, 0, 0 }, { 0.1f, 0.1f, 0.1f } };

int
RM_Screens_Glow(const image_t *image, float *glow)
{
	const long i = image - t_img;

	if (i < 1)
	{
		return -1;
	}

	if (glow)
	{
		memcpy(glow, t_glow[i], sizeof(t_glow[i]));
	}

	return rm_screen_row((i == 3 || i == 4) ? "textures/e1u1/+0cgrate1_1" : "textures/e1u1/comp3_3");
}

#define T_FACES 90
static model_t t_model;
static model_t t_sub[2];
static msurface_t t_surf[T_FACES];
static mtexinfo_t t_tex[T_FACES];
static rm_rtdir_light_t t_l[RM_RTDIR_MAX_UPLOAD];

/* every face is a wall of 64 x 64 units with its picture once on it */
int
RM_RTDir_Face(void *ctx, long face, rm_rtdir_face_t *out)
{
	static const float p[4][3] = { { 0, 0, 0 }, { 0, 0, 64 }, { 64, 0, 64 }, { 64, 0, 0 } };

	T_CHECK((ctx == &t_model) && (face >= 0) && (face < t_model.numsurfaces));
	memset(out, 0, sizeof(*out));
	out->pts = p[0];
	out->stride = 3;
	out->n = 4;
	out->normal[1] = -1.0f;
	return 1;
}

/* a map of n faces of a plain wall, and r_rt_screens as it starts */
static void
t_start(int n)
{
	int i;

	memset(&t_model, 0, sizeof(t_model));
	memset(t_surf, 0, sizeof(t_surf));
	memset(t_tex, 0, sizeof(t_tex));
	memset(t_sub, 0, sizeof(t_sub));
	memset(t_l, 0, sizeof(t_l));
	t_model.numsurfaces = n;
	t_model.surfaces = t_surf;

	for (i = 0; i < T_FACES; i++)
	{
		t_surf[i].texinfo = &t_tex[i];
		t_tex[i].image = &t_img[0];
		t_tex[i].numframes = 1;
		t_tex[i].vecs[0][0] = 1.0f;
		t_tex[i].vecs[1][2] = -1.0f;
		t_tex[i].vecs[1][3] = 64.0f;
	}

	t_glass = 1;
	r_newrefdef.time = 0.45f;
	RM_ScreenLight_Init();
}

/* which faces give light: a screen's, and none that the map marks as a light itself, that is see-through, dark or of no world face */
TEST(rm_screenlight_scene_each_screen_once)
{
	static const struct
	{
		int image, flags, lit;
	} faces[] = {
		{ 0, 0, 0 }, { 1, 0, 1 }, { 1, SURF_LIGHT, 0 }, { 1, SURF_TRANS33, 0 }, { 1, SURF_TRANS66, 0 },
		{ 1, SURF_SKY, 0 }, { 1, SURF_WARP, 0 }, { 1, SURF_NODRAW, 0 }, { 2, 0, 0 }, { 0, SURF_LIGHT, 0 }, { 5, 0, 1 }
	};
	size_t i;

	for (i = 0; i < sizeof(faces) / sizeof(faces[0]); i++)
	{
		t_start(1);
		t_tex[0].image = &t_img[faces[i].image];
		t_tex[0].flags = faces[i].flags;
		T_EQ_INT(RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD) > 0, faces[i].lit);
	}

	/* a door's or a lift's screen moves with it, and its faces are after the world's */
	t_start(2);
	t_tex[1].image = &t_img[1];
	t_model.submodels = t_sub;
	t_model.numsubmodels = 2;
	t_sub[0].nummodelsurfaces = 1;
	T_EQ_INT(RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD), 0);
	t_start(0);
	T_EQ_INT(RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD), 0);
}

/* the map's own lights stay as they are, and the screens' come after them, in styles that none of them has */
TEST(rm_screenlight_scene_leaves_the_maps_lights)
{
	rm_rtdir_light_t was[4];
	float styles[3 * RM_RTL_STYLES];
	long n, i;
	int s;

	t_start(3);
	t_tex[0].image = &t_img[1];
	t_tex[1].image = &t_img[5];
	t_tex[2].image = &t_img[1];
	t_l[0].color[3] = 255.0f;
	t_l[1].color[3] = 253.0f;
	t_l[2].color[3] = 5.0f;
	memcpy(was, t_l, sizeof(was));
	n = RM_ScreenLight_Gather(&t_model, t_l, 4, RM_RTDIR_MAX_UPLOAD);
	T_REQUIRE(n > 0);
	T_EQ_INT(n % 3, 0);
	T_EQ_MEM(t_l, was, sizeof(was));

	for (i = 0; i < n; i++)
	{
		T_EQ_FLT(t_l[4 + i].color[3], ((i / (n / 3)) == 1) ? 252.0f : 254.0f);   /* the same screen twice has one style */
	}

	for (s = 0; s < 3 * RM_RTL_STYLES; s++)
	{
		styles[s] = 1.0f;
	}

	/* twice the strength at half the exposure is four times the value, and shows as twice the light */
	t_cv.value = 2.0f;
	RM_ScreenLight_Styles(styles, 0.5f);

	for (s = 0; s < RM_RTL_STYLES; s++)
	{
		const float *want = (s == 254) ? t_glow[1] : (s == 252) ? t_glow[5] : NULL;

		T_CHECK(fabsf(styles[3 * s] - (want ? 4.0f * want[0] : 1.0f)) < 1e-5f);
		T_CHECK(fabsf(styles[3 * s + 2] - (want ? 4.0f * want[2] : 1.0f)) < 1e-5f);
	}

	/* a map after this one starts anew */
	t_start(1);
	T_EQ_INT(RM_ScreenLight_Gather(&t_model, t_l, 4, RM_RTDIR_MAX_UPLOAD), 0);
	styles[3 * 254] = 1.0f;
	RM_ScreenLight_Styles(styles, 1.0f);
	T_EQ_FLT(styles[3 * 254], 1.0f);
}

/* a sign that blinks: its light is its picture's, whichever of the two the face has first */
TEST(rm_screenlight_scene_a_sign_blinks)
{
	float styles[3 * RM_RTL_STYLES] = { 0 };
	int first;

	for (first = 0; first < 2; first++)
	{
		t_start(1);
		t_tex[0].image = &t_img[3 + first];
		t_tex[0].next = &t_tex[1];
		t_tex[0].numframes = t_tex[1].numframes = 2;
		t_tex[1].image = &t_img[4 - first];
		t_tex[1].next = &t_tex[0];
		t_cv.value = 1.0f;
		T_CHECK(RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD) > 0);
		r_newrefdef.time = 4.49f;
		RM_ScreenLight_Styles(styles, 1.0f);
		T_CHECK(fabsf(styles[3 * 255] - (first ? 0.0f : 0.4f)) < 1e-3f);
		r_newrefdef.time = 4.99f;
		RM_ScreenLight_Styles(styles, 1.0f);
		T_CHECK(fabsf(styles[3 * 255] - (first ? 0.4f : 0.0f)) < 1e-3f);
	}

	/* a chain longer than the table of its pictures gives none, and one that breaks off is not read past its end */
	t_start(1);
	t_tex[0].image = &t_img[1];
	t_tex[0].next = &t_tex[0];
	t_tex[0].numframes = RM_SCREENLIGHT_FRAMES + 1;
	T_EQ_INT(RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD), 0);
	t_tex[0].next = &t_tex[1];
	t_tex[0].numframes = 5;
	t_tex[1].image = &t_img[1];
	T_CHECK(RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD) > 0);
}

/* never more lights than the buffer has room for, nor than RM_SCREENLIGHT_MAX; and off while the switch or the glass is */
TEST(rm_screenlight_scene_bounds_and_switch)
{
	long n;
	int i;

	t_start(T_FACES);

	for (i = 0; i < T_FACES; i++)
	{
		t_tex[i].image = &t_img[1];
		t_tex[i].vecs[0][0] = t_tex[i].vecs[1][2] = 4.0f;   /* sixteen pictures a face */
	}

	memset(t_l, 0x55, sizeof(t_l));
	n = RM_ScreenLight_Gather(&t_model, t_l, 1, RM_RTDIR_MAX_UPLOAD);
	T_EQ_INT(n, RM_SCREENLIGHT_MAX);
	T_EQ_MEM(&t_l[1 + n], &t_l[2 + n], sizeof(t_l[0]));
	memset(t_l, 0, sizeof(t_l));
	T_EQ_INT(RM_ScreenLight_Gather(&t_model, t_l, RM_RTDIR_MAX_UPLOAD - 3, RM_RTDIR_MAX_UPLOAD), 3);
	T_EQ_INT(RM_ScreenLight_Gather(&t_model, t_l, RM_RTDIR_MAX_UPLOAD, RM_RTDIR_MAX_UPLOAD), 0);

	T_CHECK(!RM_ScreenLight_On());
	t_cv.value = 1.0f;
	T_CHECK(RM_ScreenLight_On());
	t_glass = 0;
	T_CHECK(!RM_ScreenLight_On());
	t_glass = 1;
	t_cv.value = -1.0f;
	T_CHECK(!RM_ScreenLight_On());
}
