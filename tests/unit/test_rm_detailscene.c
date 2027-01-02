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
 * The detail of a wall in the scene (TASK432, rm_detailscene.c), with a fake
 * ri and back end: which picture gets it, when its textures are made and
 * freed, and what a draw is told.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdarg.h>

#include "test.h"

/* the names other tests' stubs have too are renamed for this object */
#define ri t_ds_ri
#define R_Printf t_ds_Printf
#define R_BloomLook t_ds_BloomLook
#define R_LightsFor t_ds_LightsFor
#define RM_RTDir_Active t_ds_RTDir_Active
#define rmb_texture_upload t_ds_texture_upload
#define rmb_texture_free t_ds_texture_free
#define rmb_gbuf_set_detail t_ds_set_detail
#define rmb_gbuf_set_detail_lights t_ds_set_detail_lights
#define rmb_gbuf_set_detail_wall t_ds_set_detail_wall
#define gltextures t_ds_gltextures
#define numgltextures t_ds_numgltextures
#define d_8to24table t_ds_8to24table
#define registration_sequence t_ds_registration_sequence
#define r_fullbright t_ds_fullbright
#define gl1_dynamic t_ds_dynamic
#define gl1_flashblend t_ds_flashblend
#define r_dlight_term t_ds_dlight_term
#define gammatable t_ds_gammatable
/* and the sum of a file: no game file is here, so one whose first byte is 'G' counts as the game's */
#define rm_md5_sum t_ds_sum

/* TASK430: the scene's side of r_rt_gloss with it; what it tells the back end is caught here */
#define rmb_rtdir_set_gloss t_ds_set_gloss
#define rmb_rtdir_set_gloss_map t_ds_set_gloss_map
#define r_worldmodel t_ds_worldmodel

#include "../../src/client/refresh/metal/rm_detailscene.c"
#include "../../src/client/refresh/metal/rm_gloss.c"

static cvar_t t_gloss;
static rm_gloss_t t_told;
static unsigned t_gmap[MTL_GLOSS_HEAD + 64];
static unsigned long t_gwords;
static int t_gsets, t_gtakes = 1;
static int t_gtold;                  /* the back end had a table when it was last told of a view */

void
t_ds_set_gloss(const rm_gloss_t *g)
{
	t_told = *g;
	t_gtold = t_gwords != 0;
}

/* the back end's side: it keeps what fits, and says whether it took it */
int
t_ds_set_gloss_map(const unsigned *words, unsigned long n)
{
	t_gsets++;
	t_gwords = 0;

	if (!words || !t_gtakes || (n > sizeof(t_gmap) / sizeof(t_gmap[0])))
	{
		return 0;
	}

	memcpy(t_gmap, words, n * sizeof(*words));
	t_gwords = n;
	return 1;
}

#define T_WAL "textures/e1u1/metal2_1.wal"
#define T_LEN 10980                  /* the game's file */
#define T_HEAD 100
/* TASK449: a screen of the table, 64 by 64 with its glass from (2, 8) to (62, 31); a file whose first byte is 'S' has its sum */
#define S_WAL "textures/e1u1/comp3_7.wal"
#define S_LEN 5540
#define S_SUM 0x787c37966667af5full

static const char *t_wal = T_WAL;   /* the wall's file, and the sum of the game's */
static unsigned long long t_sum = 0x4a2408bd8bd51f16ull;

image_t gltextures[MAX_GLTEXTURES];
model_t *r_worldmodel;
int numgltextures;
unsigned d_8to24table[256];
static cvar_t t_full, t_dyn, t_blend, t_cvar[7], t_scr, t_intensity;
byte gammatable[256];
int registration_sequence;
static int t_lists;                  /* lines for a developer */
static char t_listed[512];           /* and their text, one after the other */
qboolean r_dlight_term;
cvar_t *r_fullbright = &t_full, *gl1_dynamic = &t_dyn, *gl1_flashblend = &t_blend;
static unsigned char t_store[3 * T_LEN], t_rgba[4 * 64 * 2 * 128 * 2];
#define t_file (t_store + T_LEN)     /* the file, with room before and after it for texels that are not in it */
static long t_len;                   /* the .wal the filesystem finds, 0 for none */
static unsigned char t_sfile[S_LEN];
static long t_slen;                  /* the screen's .wal, 0 for none */
static int t_up[4], t_up_in, t_up_out;   /* the last texture made: its width, height, mipmapped, opaque; the light of a texel in the glass and of one outside */
static int t_reads;                  /* files read and not given back */
static int t_live, t_made, t_refuse, t_says, t_look, t_traced;
static int t_picture, t_pack;        /* the view's */
static float t_shine, t_count;
static rm_detail_t t_wall;           /* the last draw's */
static int t_shapes, t_plain;
static cvar_t t_sharp;               /* TASK452: r_screens_sharp */
static float t_jitter[2];            /* TASK452: what a scaler takes out of the view again */
static float t_part = 1.0f;          /* and the view's pixels for each of the frame's */

const float *
RM_GB_JitterOut(void)
{
	return t_jitter;
}

float
RM_GB_PixelScale(void)
{
	return t_part;
}

static cvar_t *
t_Cvar_Get(const char *name, const char *value, int flags)
{
	static const char *names[7] = { "r_detail", "r_detail_color", "r_detail_bump", "r_detail_shape", "r_detail_shine", "r_detail_scale",
		"r_material" };
	int i;

	/* TASK430: off by default, and not saved */
	if (!strcmp(name, "r_rt_gloss"))
	{
		T_EQ_STR(value, "0");
		T_EQ_INT(flags, 0);
		t_gloss.value = 0;
		return &t_gloss;
	}

	for (i = 0; i < 7; i++)
	{
		if (!strcmp(name, names[i]))
		{
			/* what switches an effect on is off: r_detail and TASK451's r_material */
			T_EQ_STR(value, (i && (i < 6)) ? "1" : "0");
			T_EQ_INT(flags, 0);
			t_cvar[i].value = (i && (i < 6)) ? 1.0f : 0.0f;
			return &t_cvar[i];
		}
	}

	/* TASK449 */
	if (!strcmp(name, "r_screens"))
	{
		T_EQ_STR(value, "0");
		T_EQ_INT(flags, 0);
		t_scr.value = 0.0f;
		return &t_scr;
	}

	/* TASK452 */
	if (!strcmp(name, "r_screens_sharp"))
	{
		T_EQ_STR(value, "0");
		T_EQ_INT(flags, 0);
		t_sharp.value = 0.0f;
		return &t_sharp;
	}

	if (!strcmp(name, "gl1_intensity"))
	{
		T_EQ_STR(value, "2");
		T_EQ_INT(flags, CVAR_ARCHIVE);   /* as rm_image.c registers it */
		t_intensity.value = 2.0f;
		return &t_intensity;
	}

	T_CHECK(!"a setting of that name");
	return &t_cvar[0];
}

static int
t_LoadFile(const char *name, void **buf)
{
	if (!strcmp(name, S_WAL))
	{
		t_reads += t_slen != 0;
		*buf = t_slen ? t_sfile : NULL;
		return t_slen ? (int)t_slen : -1;
	}

	T_EQ_STR(name, t_wal);
	t_reads += t_len != 0;
	*buf = t_len ? t_file : NULL;
	return t_len ? (int)t_len : -1;
}

static void t_FreeFile(void *buf) { T_CHECK((buf == t_file) || (buf == t_sfile)); t_reads--; }

refimport_t ri = { .Cvar_Get = t_Cvar_Get, .FS_LoadFile = t_LoadFile, .FS_FreeFile = t_FreeFile };

void
R_Printf(int level, const char *msg, ...)
{
	t_says += level == PRINT_ALL;

	if (level == PRINT_DEVELOPER)
	{
		const size_t had = strlen(t_listed);
		va_list ap;

		t_lists++;
		va_start(ap, msg);
		vsnprintf(t_listed + had, sizeof(t_listed) - had, msg, ap);
		va_end(ap);
	}
}

int R_BloomLook(void) { return t_look; }
int RM_RTDir_Active(void) { return t_traced; }
void rmb_texture_free(int id) { t_live -= id > 0; }
void rmb_gbuf_set_detail(int pic, int pl, int pack, float shine) { t_picture = pic; t_pack = pack; t_shine = shine; T_CHECK(!pic || pl); }
void rmb_gbuf_set_detail_lights(const rm_plights_t *l) { t_count = l->count; }
void rmb_gbuf_set_detail_wall(const rm_detail_t *d, int shapes, int plain) { t_wall = *d; t_shapes = shapes; t_plain = plain; }
void R_LightsFor(const entity_t *e, rm_plights_t *l) { memset(l, 0, sizeof(*l)); l->count = 3.0f; }

int
rmb_texture_upload(int id, const unsigned char *rgba, int w, int h, int mipmapped, int opaque)
{
	T_CHECK(!id && rgba && (w > 0) && (h > 0));
	/* a picture of the detail's; TASK449: the one texel that stands for them, or the light of a screen */
	T_CHECK((mipmapped && !opaque) || ((w == 1) && (h == 1) && !mipmapped && !opaque) || ((w == 64) && (h == 64) && mipmapped && opaque));
	t_up[0] = w;
	t_up[1] = h;
	t_up[2] = mipmapped;
	t_up[3] = opaque;
	t_up_in = t_up_out = -1;

	if ((w == 64) && (h == 64))
	{
		t_up_in = rgba[(22 * 64 + 32) * 4] + rgba[(22 * 64 + 32) * 4 + 1] + rgba[(22 * 64 + 32) * 4 + 2];   /* a bright row of t_stexel */
		t_up_out = rgba[(40 * 64 + 32) * 4] + rgba[(40 * 64 + 32) * 4 + 1] + rgba[(40 * 64 + 32) * 4 + 2] + rgba[0] + rgba[1] + rgba[2];
	}

	if (t_refuse && (--t_refuse == 0))
	{
		return 0;
	}

	t_live++;
	return ++t_made;
}

unsigned long long
rm_md5_sum(unsigned long long sum, const void *data, long len)
{
	return (*(const unsigned char *)data == 'G') ? t_sum : (*(const unsigned char *)data == 'S') ? S_SUM : 1;
}

/* the texel of the game's picture: plates of two greys and a rusty colour */
static unsigned char
t_texel(int x, int y)
{
	return (unsigned char)(40 + (x / 7 * 5 + y / 9 * 3) % 50);
}

/* the renderer starts, and a level's one wall is there: the picture the filesystem finds, and the .wal beside it is the game's */
static void
t_start(void)
{
	int i;

	for (i = 0; i < 256; i++)
	{
		const unsigned char c[4] = { (unsigned char)i, (unsigned char)(i * 3 / 4), (unsigned char)(i / 2), 255 };

		memcpy(&d_8to24table[i], c, 4);
	}

	memset(t_store, 0, sizeof(t_store));
	t_file[0] = 'G';
	((miptex_t *)t_file)->offsets[0] = LittleLong(T_HEAD);

	for (i = 0; i < 64 * 128; i++)
	{
		t_file[T_HEAD + i] = t_texel(i % 64, i / 64);
	}

	t_len = T_LEN;
	t_reads = t_live = t_made = t_refuse = t_says = t_traced = t_picture = t_lists = registration_sequence = 0;
	t_listed[0] = 0;
	t_look = 1;
	t_dyn.value = 1;
	t_full.value = t_blend.value = 0;
	memset(gltextures, 0, sizeof(gltextures[0]) * 4);
	numgltextures = 0;
	RM_Detail_Init();
}

/* an image is loaded under that name, its picture the game's in size times as many texels each way, lighter by more; 1: it can have detail */
static int
t_load(const char *name, imagetype_t type, int size, int more)
{
	const int w = 64 * size, h = 128 * size;
	image_t *image = &gltextures[numgltextures++];
	int i, its;

	for (i = 0; i < w * h; i++)
	{
		memcpy(&t_rgba[i * 4], &d_8to24table[t_texel(i % w / size, i / w / size) + more], 4);
	}

	strcpy(image->name, name);
	image->type = type;
	image->width = 64;
	image->height = 128;
	image->upload_width = w;
	image->upload_height = h;
	its = RM_Detail_Its(image, (const unsigned *)t_rgba, w, h);
	T_EQ_INT(t_reads, 0);

	if (its)
	{
		RM_Detail_Keep(image, (const unsigned *)t_rgba, w, h);
	}

	return its;
}

static void
t_end(void)
{
	int i;

	for (i = 0; i < numgltextures; i++)
	{
		RM_Detail_Free(&gltextures[i]);
	}

	RM_Detail_Shutdown();
	T_EQ_INT(t_live, 0);
	T_EQ_INT(walls, 0);
	T_EQ_INT(screens, 0);
	numgltextures = 0;
}

/* a view with the wall in it: 1 when it is drawn with detail */
static int
t_view(int gbuffer)
{
	memset(&t_wall, 0, sizeof(t_wall));
	RM_Detail_Begin(gbuffer);
	RM_Detail_Wall(&gltextures[0]);
	return t_wall.on && t_picture;
}

/* a forged file has the length and the sum of the game's, and its header puts the texels elsewhere: none is read outside the file */
TEST(rm_detail_scene_a_forged_header_reads_nothing_outside_the_file)
{
	static const int at[] = { -T_LEN, -1, 0, T_LEN - 64 * 128 + 1, T_LEN - 100, T_LEN, T_LEN + 1 };
	size_t k;
	int i;

	for (k = 0; k < sizeof(at) / sizeof(at[0]); k++)
	{
		t_start();
		t_cvar[0].value = 1;

		/* the game's picture stands there, so a read of it would be taken for the game's */
		for (i = 0; i < 64 * 128; i++)
		{
			t_file[at[k] + i] = t_texel(i % 64, i / 64);
		}

		t_file[0] = 'G';
		((miptex_t *)t_file)->offsets[0] = LittleLong(at[k]);
		T_CHECK(!t_load(T_WAL, it_wall, 2, 0));
		t_end();
	}

	/* the last place that is whole in the file is good */
	t_start();
	t_cvar[0].value = 1;

	for (i = 0; i < 64 * 128; i++)
	{
		t_file[T_LEN - 64 * 128 + i] = t_texel(i % 64, i / 64);
	}

	((miptex_t *)t_file)->offsets[0] = LittleLong(T_LEN - 64 * 128);
	T_CHECK(t_load(T_WAL, it_wall, 2, 0));
	t_end();
}

TEST(rm_detail_scene_only_the_games_own_picture_has_it)
{
	t_start();
	t_cvar[0].value = 1;

	/* the .wal itself, and what upscale_textures makes of it */
	T_CHECK(t_load(T_WAL, it_wall, 1, 0) && t_view(1));
	t_end();
	t_start();
	t_cvar[0].value = 1;
	T_CHECK(t_load(T_WAL, it_wall, 2, 3) && t_view(1));
	T_CHECK(fabsf(t_wall.tile[0] - 1.0f) < 1e-6f);   /* by the wall's units, not its texels */
	t_end();
	t_start();
	t_cvar[0].value = 1;

	/* a mod's .wal of that name, one of another length, none at all, and a mod's .tga or .png beside the game's .wal */
	t_file[0] = 'M';
	T_CHECK(!t_load(T_WAL, it_wall, 1, 0));
	t_file[0] = 'G';
	t_len = T_LEN - 1;
	T_CHECK(!t_load(T_WAL, it_wall, 1, 0));
	t_len = 0;
	T_CHECK(!t_load(T_WAL, it_wall, 1, 0));
	t_len = T_LEN;
	T_CHECK(!t_load(T_WAL, it_wall, 2, 40));
	/* no wall, and another name */
	T_CHECK(!t_load(T_WAL, it_skin, 1, 0));
	T_CHECK(!t_load("textures/e1u1/metal2_2.wal", it_wall, 1, 0));

	/* none of them is drawn with it, and nothing at all is made */
	T_CHECK(!t_view(1));
	T_EQ_INT(t_picture, 0);
	T_EQ_INT(t_made, 0);
	t_end();
}

TEST(rm_detail_scene_makes_nothing_until_it_is_on)
{
	static const float off[] = { 0.0f, -1.0f, NAN };
	size_t i;

	t_start();
	T_CHECK(t_load(T_WAL, it_wall, 1, 0));

	for (i = 0; i < sizeof(off) / sizeof(off[0]); i++)
	{
		t_cvar[0].value = off[i];
		T_CHECK(!t_view(1) && !t_picture);
	}

	t_cvar[0].value = 1;
	T_CHECK(!t_view(0));                /* a view without a G-buffer */
	t_look = 0;
	T_CHECK(!t_view(1));                /* Stock and Retro */
	t_look = 1;
	t_full.value = 1;
	T_CHECK(!t_view(1));
	t_full.value = 0;
	T_EQ_INT(t_made, 0);

	/* switched on in the level: two pictures of the material, two of the wall, once */
	T_CHECK(t_view(1) && (t_shapes > 0) && (t_plain > 0) && (t_shapes != t_plain));
	T_EQ_INT(t_made, 4);
	T_CHECK(t_view(1));
	T_EQ_INT(t_made, 4);
	T_CHECK(gltextures[0].detail_rgba == NULL);

	/* off and on again; the next draws' wall without detail */
	t_cvar[0].value = 0;
	T_CHECK(!t_view(1));
	t_cvar[0].value = 1;
	T_CHECK(t_view(1));
	T_EQ_INT(t_made, 4);
	RM_Detail_Wall(NULL);
	T_CHECK(!t_wall.on && !t_shapes);

	/* a new map without the wall, and one with it */
	RM_Detail_Free(&gltextures[0]);
	numgltextures = 0;
	T_EQ_INT(t_live, 2);
	T_CHECK(!t_view(1) && !t_picture);
	T_CHECK(t_load(T_WAL, it_wall, 1, 0) && t_view(1));
	T_EQ_INT(t_live, 4);
	T_EQ_INT(t_says, 0);
	t_end();
}

/* I1 of the last review of TASK429: the walls are made when the level is loaded, and the first view makes nothing more */
TEST(rm_detail_scene_makes_its_walls_when_the_level_is_loaded)
{
	t_start();
	T_CHECK(t_load(T_WAL, it_wall, 1, 0));

	/* off, in a look without it and with r_fullbright: nothing is made behind the loading picture */
	t_cvar[0].value = 0;
	RM_Detail_MapLoaded();
	t_cvar[0].value = 1;
	t_look = 0;
	RM_Detail_MapLoaded();
	t_look = 1;
	t_full.value = 1;
	RM_Detail_MapLoaded();
	t_full.value = 0;
	T_EQ_INT(t_made, 0);
	T_CHECK(gltextures[0].detail_rgba != NULL);

	/* on: two pictures of the material and two of the wall before any view, which then makes none */
	RM_Detail_MapLoaded();
	T_EQ_INT(t_made, 4);
	T_CHECK(gltextures[0].detail_rgba == NULL);
	T_CHECK(t_view(1) && (t_shapes > 0) && (t_plain > 0));
	T_EQ_INT(t_made, 4);

	/* a wall that an earlier level left in the list is not made for this one, in a view either; it is when a level has it again */
	T_CHECK(t_load(T_WAL, it_wall, 1, 0));
	registration_sequence = 7;
	gltextures[0].registration_sequence = 7;
	gltextures[1].registration_sequence = 6;
	RM_Detail_MapLoaded();
	T_CHECK(t_view(1));
	T_EQ_INT(t_made, 4);
	T_CHECK(gltextures[1].detail_rgba != NULL);
	gltextures[1].registration_sequence = 7;
	RM_Detail_MapLoaded();
	T_EQ_INT(t_made, 6);
	T_CHECK(gltextures[1].detail_rgba == NULL);
	T_EQ_INT(t_says, 0);
	t_end();
}

TEST(rm_detail_scene_without_memory_draws_the_wall_as_it_was)
{
	int at;

	for (at = 1; at <= 4; at++)
	{
		t_start();
		t_cvar[0].value = 1;
		T_CHECK(t_load(T_WAL, it_wall, 1, 0));
		t_refuse = at;
		T_CHECK(!t_view(1));
		T_EQ_INT(t_says, 1);
		/* and it is not tried at each view */
		T_CHECK(!t_view(1));
		T_EQ_INT(t_says, 1);
		t_end();
	}
}

TEST(rm_detail_scene_holds_its_settings)
{
	static const struct { float value, held; } sets[] = { { 1, 1 }, { 0, 0 }, { 2.5f, 2.5f }, { 1e9f, 4 }, { -3, 0 }, { INFINITY, 4 }, { NAN, 0 } };
	size_t i;

	t_start();
	t_cvar[0].value = 1;
	T_CHECK(t_load(T_WAL, it_wall, 1, 0));

	for (i = 0; i < sizeof(sets) / sizeof(sets[0]); i++)
	{
		t_cvar[1].value = t_cvar[2].value = t_cvar[3].value = t_cvar[4].value = sets[i].value;
		T_CHECK(t_view(1));
		T_CHECK((t_wall.color == sets[i].held) && (t_wall.bump == sets[i].held) && (t_wall.shape == sets[i].held));
		T_CHECK((t_wall.shine == sets[i].held) && (t_shine == sets[i].held));

		/* a scale of 0 is no detail: it would be one texel over the whole wall */
		t_cvar[5].value = sets[i].value;
		T_EQ_INT(t_view(1), sets[i].held > 0);
		t_cvar[5].value = 1;
	}

	/* the lights, which light no wall with gl1_dynamic 0 or gl1_flashblend 1; the tilt, for the trace alone */
	t_view(1);
	T_CHECK((t_count == 3) && !t_pack && !t_wall.pack);
	t_dyn.value = 0;
	t_traced = 1;
	t_view(1);
	T_CHECK((t_count == 0) && t_pack && t_wall.pack);
	t_dyn.value = t_blend.value = 1;
	t_view(1);
	T_CHECK(t_count == 0);
	t_end();
}

/* TASK436: the marks ask for the plate of a wall, and get it for one that the view being drawn shows with detail */
TEST(rm_detail_scene_tells_the_marks_its_plate)
{
	float rgb[3] = { -1, -1, -1 };

	t_start();
	t_cvar[0].value = 1;
	T_CHECK(t_load(T_WAL, it_wall, 1, 0));
	T_CHECK(!RM_Detail_Metal(&gltextures[0], rgb) && (rgb[0] == -1));   /* before its first view nothing is made */
	T_CHECK(t_view(1));
	T_CHECK(RM_Detail_Metal(&gltextures[0], rgb) && !memcmp(rgb, gltextures[0].detail_tone, sizeof(rgb)) && (rgb[0] > 0.0f));
	rgb[0] = -1;
	T_CHECK(!RM_Detail_Metal(NULL, rgb) && !RM_Detail_Metal(&gltextures[1], rgb));   /* no picture, and one without detail */
	t_cvar[5].value = 0;   /* r_detail_scale 0 is no detail */
	T_CHECK(!t_view(1) && !RM_Detail_Metal(&gltextures[0], rgb));
	t_cvar[5].value = 1;
	T_CHECK(!t_view(0) && !RM_Detail_Metal(&gltextures[0], rgb));   /* a view of another path */
	t_cvar[0].value = 0;
	T_CHECK(!t_view(1) && !RM_Detail_Metal(&gltextures[0], rgb) && (rgb[0] == -1));   /* the setting off */
	t_end();
}

/*
 * TASK429: r_detail_scale 0 is no detail on a worked wall either. Its draw is told nothing of its shape: Ray traced
 * reads those numbers, on a draw that is not on, as the shine of a wall's class, and the wall shone as if wet. It is
 * the wall of r_detail 0 then, with its class where r_material asks for one.
 */
TEST(rm_detail_scene_scale_0_tells_a_worked_wall_nothing)
{
	static const struct { const char *name; unsigned long long sum; } worked[] = {
		{ "textures/e1u1/metal2_4.wal", 0xa5ead682049598b5ull },   /* a later plate, which keeps its parts at their height */
		{ "textures/e2u3/lead1_2.wal", 0x8d1180aad123a5b5ull },    /* and one with a worked shape */
	};
	float off[6];
	size_t i;
	int k;

	for (i = 0; i < sizeof(worked) / sizeof(worked[0]); i++)
	{
		t_start();
		t_wal = worked[i].name;
		t_sum = worked[i].sum;
		t_cvar[0].value = 1;
		t_traced = 1;
		T_CHECK(t_load(worked[i].name, it_wall, 1, 0));
		T_CHECK(t_view(1) && (t_wall.worn[0] + t_wall.worn[1] > 0.0f));   /* the control: on, it is told its shape there */

		t_cvar[5].value = 0;
		T_CHECK(!t_view(1) && !t_wall.on);

		for (k = 0; k < 6; k++)
		{
			T_CHECK(t_wall.worn[k] == 0.0f);
		}

		/* with r_material it has its class, the one it has with r_detail 0 */
		t_cvar[6].value = 1;
		t_cvar[0].value = 0;
		t_view(1);
		memcpy(off, t_wall.worn, sizeof(off));
		t_cvar[0].value = 1;
		T_CHECK(!t_view(1) && !t_wall.on && !memcmp(off, t_wall.worn, sizeof(off)));
		t_cvar[5].value = 1;
		t_cvar[6].value = 0;
		t_end();
		t_wal = T_WAL;
		t_sum = 0x4a2408bd8bd51f16ull;
	}
}

/* ---- TASK449: the screens of the game ---------------------------------------------------- */

/* the texel of the screen's picture: a text of bright rows on a dark tube, all over it */
static unsigned char
t_stexel(int x, int y)
{
	return (unsigned char)((y & 2) ? 80 + (x * 3 + y) % 8 : 6 + (x + y) % 4);
}

/* the game's .wal of the screen is what the filesystem finds */
static void
t_screen_file(void)
{
	miptex_t *mt = (miptex_t *)t_sfile;
	int i;

	for (i = 0; i < 256; i++)
	{
		gammatable[i] = (byte)i;
	}

	memset(t_sfile, 0, sizeof(t_sfile));
	t_sfile[0] = 'S';
	mt->width = LittleLong(64);
	mt->height = LittleLong(64);
	mt->offsets[0] = LittleLong(T_HEAD);

	for (i = 0; i < 64 * 64; i++)
	{
		t_sfile[T_HEAD + i] = t_stexel(i % 64, i / 64);
	}

	t_slen = S_LEN;
}

/* an image is loaded under that name into the place at, its picture the file's lighter by more; 1: it is a screen of the game's */
static int
t_screen(int at, const char *name, imagetype_t type, int more)
{
	image_t *image = &gltextures[at];
	const int before = screens - (screen_row[at] != 0);
	int i;

	for (i = 0; i < 64 * 64; i++)
	{
		memcpy(&t_rgba[i * 4], &d_8to24table[t_stexel(i % 64, i / 64) + more], 4);
	}

	numgltextures = (at >= numgltextures) ? at + 1 : numgltextures;
	strcpy(image->name, name);
	image->type = type;
	image->width = image->upload_width = 64;
	image->height = image->upload_height = 64;
	RM_Screens_Its(image, (const unsigned *)t_rgba, 64, 64);
	T_EQ_INT(t_reads, 0);
	T_CHECK((screens == before) || (screens == before + 1));
	T_EQ_INT(screen_row[at] != 0, screens - before);
	return screens - before;
}

/* a view with the image at in it: what its draw is told */
static int
t_sview(int gbuffer, int at)
{
	memset(&t_wall, 0, sizeof(t_wall));
	t_picture = 0;
	RM_Detail_Begin(gbuffer);
	RM_Detail_Wall(&gltextures[at]);
	return t_wall.on;
}

/* off is the draw as it was: nothing is told and nothing made until r_screens is on, in Ray traced, in a view of the G-buffer */
TEST(rm_screens_scene_is_glass_only_when_asked_in_ray_traced)
{
	static const float off[] = { 0.0f, -1.0f, NAN };
	size_t i;
	int light;

	t_start();
	t_screen_file();
	T_CHECK(t_screen(0, S_WAL, it_wall, 0));
	T_CHECK(!t_load("textures/e1u1/metal2_2.wal", it_wall, 1, 0));   /* a wall beside it, the image at 1 */
	t_traced = 1;

	for (i = 0; i < sizeof(off) / sizeof(off[0]); i++)
	{
		t_scr.value = off[i];
		T_EQ_INT(t_sview(1, 0), 0);
		T_EQ_INT(t_picture, 0);
		T_CHECK(!RM_Screens_Glows(&gltextures[0]));
		T_EQ_INT(RM_Screens_Light(&gltextures[0]), 0);
	}

	/* on: not in another look, not outside the G-buffer, not with r_fullbright */
	t_scr.value = 1;
	t_traced = 0;
	T_EQ_INT(t_sview(1, 0), 0);
	t_traced = 1;
	T_EQ_INT(t_sview(0, 0), 0);
	t_full.value = 1;
	T_EQ_INT(t_sview(1, 0), 0);
	t_full.value = 0;
	T_EQ_INT(t_picture, 0);
	T_CHECK(!RM_Screens_Glows(&gltextures[0]));
	T_EQ_INT(t_made, 0);

	/* and then its glass, by the table: one rectangle from (2, 8) to (62, 31) of 64 by 64 */
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_wall.nrivets, 2);
	T_EQ_FLT(t_wall.rivets[0][0], 2.0f / 64.0f);
	T_EQ_FLT(t_wall.rivets[0][1], 8.0f / 64.0f);
	T_EQ_FLT(t_wall.rivets[1][0], 62.0f / 64.0f);
	T_EQ_FLT(t_wall.rivets[1][1], 31.0f / 64.0f);
	T_CHECK(t_picture > 0);            /* the pipeline has a picture: the one texel */
	T_EQ_INT(t_made, 1);
	T_CHECK((t_up[0] == 1) && (t_up[1] == 1));
	T_CHECK(RM_Screens_Glows(&gltextures[0]));

	/* the wall beside it, and no image, are drawn as they were */
	RM_Detail_Wall(&gltextures[1]);
	T_EQ_INT(t_wall.on, 0);
	T_EQ_INT(t_wall.nrivets, 0);
	RM_Detail_Wall(NULL);
	T_EQ_INT(t_wall.on, 0);
	T_CHECK(!RM_Screens_Glows(&gltextures[1]) && !RM_Screens_Glows(NULL));
	T_EQ_INT(RM_Screens_Light(&gltextures[1]), 0);

	/* the next view makes nothing more */
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_made, 1);

	/* the halo's picture, made once: the display's light in the glass, black round it */
	light = RM_Screens_Light(&gltextures[0]);
	T_CHECK(light > 0);
	T_EQ_INT(t_made, 2);
	T_CHECK((t_up[0] == 64) && (t_up[1] == 64) && t_up[2] && t_up[3]);
	T_CHECK(t_up_in > 100);
	T_EQ_INT(t_up_out, 0);
	T_EQ_INT(RM_Screens_Light(&gltextures[0]), light);
	T_EQ_INT(t_made, 2);
	T_EQ_INT(t_reads, 0);

	/* a view that has no glass has no halo of it either */
	t_traced = 0;
	T_EQ_INT(t_sview(1, 0), 0);
	T_CHECK(!RM_Screens_Glows(&gltextures[0]));
	T_EQ_INT(RM_Screens_Light(&gltextures[0]), 0);

	/* the image goes, and its light with it; the texel goes at the end */
	RM_Detail_Free(&gltextures[0]);
	T_EQ_INT(t_live, 1);
	T_EQ_INT(screens, 0);
	t_traced = 1;
	T_EQ_INT(t_sview(1, 0), 0);
	t_end();
}

/* a mod's texture of the same name is left alone, and so is a file whose header lies */
TEST(rm_screens_scene_leaves_a_mods_picture_alone)
{
	miptex_t *mt = (miptex_t *)t_sfile;

	t_start();
	t_screen_file();
	t_scr.value = 1;
	t_traced = 1;

	/* a mod's .wal, one of another length, none, and a mod's picture beside the game's .wal */
	t_sfile[0] = 'M';
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	t_sfile[0] = 'S';
	t_slen = S_LEN - 1;
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	t_slen = 0;
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	t_slen = S_LEN;
	T_CHECK(!t_screen(0, S_WAL, it_wall, 60));
	T_CHECK(!t_screen(0, "textures/e1u1/comp3_7.tga", it_wall, 60));
	/* no wall, and a name without a row */
	T_CHECK(!t_screen(0, S_WAL, it_skin, 0));
	T_CHECK(!t_screen(0, "textures/e1u1/comp3_5.wal", it_wall, 0));

	/* the sum is the game's and the header is not: a picture that ends past the file, one before it, and another size */
	mt->offsets[0] = LittleLong(S_LEN - 64 * 64 + 1);
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	mt->offsets[0] = LittleLong(0x7ffffff0);
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	mt->offsets[0] = LittleLong(-4096);
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	mt->offsets[0] = LittleLong(T_HEAD);
	mt->width = LittleLong(128);
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	mt->width = LittleLong(64);
	mt->height = LittleLong(0x40000000);
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	mt->height = LittleLong(64);

	/* none of them is glass, and nothing at all is made */
	T_EQ_INT(t_sview(1, 0), 0);
	T_EQ_INT(t_picture, 0);
	T_EQ_INT(t_made, 0);

	/* the game's own, also as the .tga that is made from it; and the same place loaded again with a mod's is none again */
	T_CHECK(t_screen(0, S_WAL, it_wall, 0));
	T_CHECK(t_screen(1, "textures/e1u1/comp3_7.tga", it_wall, 2));
	T_EQ_INT(screens, 2);
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	t_sfile[0] = 'M';
	T_CHECK(!t_screen(0, S_WAL, it_wall, 0));
	T_EQ_INT(screens, 1);
	T_EQ_INT(t_sview(1, 0), 0);
	T_EQ_INT(t_sview(1, 1), MTL_GB_SCREEN);
	t_end();
}

/* beside r_detail: a wall keeps its detail and the screen is glass, each with the other on or off */
TEST(rm_screens_scene_beside_a_walls_detail)
{
	rm_detail_t was;

	t_start();
	t_screen_file();
	t_cvar[0].value = 1;
	t_traced = 1;
	T_CHECK(t_load(T_WAL, it_wall, 1, 0));
	T_CHECK(t_screen(1, S_WAL, it_wall, 0));

	/* r_screens off: the wall as TASK432 has it, the screen a wall without detail */
	T_EQ_INT(t_sview(1, 0), 1);
	T_CHECK(t_picture > 0);
	was = t_wall;
	T_EQ_INT(t_sview(1, 1), 0);
	T_CHECK(!RM_Screens_Glows(&gltextures[1]));

	/* both on: the view has the detail's pictures, the wall its detail and the screen its glass */
	t_scr.value = 1;
	T_EQ_INT(t_sview(1, 0), 1);
	T_CHECK((t_picture > 0) && (t_picture != glass));
	T_EQ_MEM(&t_wall, &was, sizeof(was));   /* the wall's draw is told what it was told */
	RM_Detail_Wall(&gltextures[1]);
	T_EQ_INT(t_wall.on, MTL_GB_SCREEN);
	T_EQ_INT(t_wall.nrivets, 2);
	T_EQ_INT(t_wall.pack, 1);

	/* r_detail off: the screen alone, and the wall that had detail a moment ago has none */
	t_cvar[0].value = 0;
	T_EQ_INT(t_sview(1, 1), MTL_GB_SCREEN);
	T_EQ_INT(t_picture, glass);
	T_EQ_INT(t_wall.pack, 0);
	RM_Detail_Wall(&gltextures[0]);
	memset(&was, 0, sizeof(was));
	T_EQ_MEM(&t_wall, &was, sizeof(was));
	t_end();
}

/* ---- TASK452: the display of a screen, sharp --------------------------------------------- */

/* off is the draw of r_screens alone: no picture is made and nothing more is told, until r_screens_sharp is on where the screens are glass */
TEST(rm_displays_scene_is_sharp_only_when_asked)
{
	static const float off[] = { 0.0f, -1.0f, NAN };
	rm_detail_t plain;
	size_t i;
	int picture;

	t_start();
	t_screen_file();
	T_CHECK(t_screen(0, S_WAL, it_wall, 0));
	T_CHECK(!t_load("textures/e1u1/metal2_2.wal", it_wall, 1, 0));   /* a wall beside it, the image at 1 */
	t_traced = 1;
	t_scr.value = 1;

	for (i = 0; i < sizeof(off) / sizeof(off[0]); i++)
	{
		t_sharp.value = off[i];
		T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
		T_EQ_INT(t_made, 1);   /* the one texel of r_screens */
		T_EQ_INT(t_shapes, 0);
		T_CHECK((t_wall.color == 0.0f) && (t_wall.tile[0] == 0.0f) && (t_wall.tile[1] == 0.0f) && (t_wall.size[0] == 0.0f) && (t_wall.size[1] == 0.0f));
	}

	plain = t_wall;

	/* on, but the screens are no glass: without r_screens, in another look, outside the G-buffer */
	t_sharp.value = 1;
	t_scr.value = 0;
	T_EQ_INT(t_sview(1, 0), 0);
	t_scr.value = 1;
	t_traced = 0;
	T_EQ_INT(t_sview(1, 0), 0);
	t_traced = 1;
	T_EQ_INT(t_sview(0, 0), 0);
	T_EQ_INT(t_shapes, 0);
	T_EQ_INT(t_made, 1);
	T_EQ_INT(t_reads, 0);

	/* and then its picture, made once: the glass of 60 by 23 texels, 16 pixels each, with its smaller sizes and its alpha */
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_made, 2);
	picture = t_made;
	T_CHECK((t_up[0] == 60 * RM_DISPLAY_SCALE) && (t_up[1] == 23 * RM_DISPLAY_SCALE) && t_up[2] && !t_up[3]);
	T_EQ_INT(t_shapes, picture);
	T_CHECK(t_wall.color == (float)RM_DISPLAY_SCALE);
	T_CHECK((t_wall.tile[0] == 64.0f) && (t_wall.tile[1] == 64.0f));
	T_CHECK((t_wall.size[0] == 2.0f) && (t_wall.size[1] == 8.0f));
	T_EQ_INT(t_reads, 0);

	T_CHECK(t_wall.bump == 1.0f);

	/* all else that the draw is told is what r_screens alone tells it */
	t_wall.color = t_wall.bump = 0.0f;
	memset(t_wall.tile, 0, sizeof(t_wall.tile));
	memset(t_wall.size, 0, sizeof(t_wall.size));
	T_EQ_MEM(&t_wall, &plain, sizeof(plain));

	/* the wall beside it, and no image, have none */
	RM_Detail_Wall(&gltextures[1]);
	T_EQ_INT(t_shapes, 0);
	T_CHECK(t_wall.color == 0.0f);
	RM_Detail_Wall(NULL);
	T_EQ_INT(t_shapes, 0);

	/* the next view makes nothing more; switched off, the picture stays and is not shown */
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_shapes, picture);
	T_EQ_INT(t_made, 2);

	/* a view of half the frame's size: read for the frame's pixels where a scaler takes the jitter out, else for its own */
	t_part = 0.5f;
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_CHECK(t_wall.bump == 1.0f);
	t_jitter[1] = -0.25f;
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_CHECK(t_wall.bump == 0.5f);
	T_CHECK(t_wall.color == (float)RM_DISPLAY_SCALE);
	t_jitter[1] = 0.0f;
	t_part = 1.0f;
	t_sharp.value = 0;
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_shapes, 0);
	T_CHECK((t_wall.color == 0.0f) && (t_wall.bump == 0.0f));
	T_EQ_INT(t_made, 2);

	/* the image goes, and its picture with it */
	T_EQ_INT(t_live, 2);
	RM_Detail_Free(&gltextures[0]);
	T_EQ_INT(t_live, 1);

	/* a picture that cannot be made: the screen is drawn as r_screens alone draws it, and it is not tried again */
	T_CHECK(t_screen(0, S_WAL, it_wall, 0));
	t_sharp.value = 1;
	t_refuse = 1;
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_shapes, 0);
	T_CHECK(t_wall.color == 0.0f);
	T_EQ_INT(t_live, 1);
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_shapes, 0);
	T_EQ_INT(t_reads, 0);

	/* nor for a .wal that is gone or another's since the image was loaded */
	RM_Detail_Free(&gltextures[0]);
	T_CHECK(t_screen(0, S_WAL, it_wall, 0));
	t_slen = 0;
	T_EQ_INT(t_sview(1, 0), MTL_GB_SCREEN);
	T_EQ_INT(t_shapes, 0);
	T_EQ_INT(t_reads, 0);
	RM_Detail_Free(&gltextures[0]);
	t_end();
}

#define T_BARE "textures/e1u1/metal1_1.wal"

#define T_UNTOLD 9.0f                /* what no class has: the draw was told nothing at all */

/* what a draw of that image is told of its class: 1 when it is told any */
static int
t_classed(int gbuffer, int image)
{
	memset(&t_wall, 0, sizeof(t_wall));
	t_wall.worn[0] = T_UNTOLD;
	RM_Detail_Begin(gbuffer);
	RM_Detail_Wall(&gltextures[image]);
	return (t_wall.worn[0] != T_UNTOLD) && (t_wall.worn[0] + t_wall.worn[1] > 0.0f) && t_picture;
}

/* TASK430: a damp place of a table made by rm_gloss_map */
static void
t_spot(const unsigned *words, unsigned i, float *at)
{
	memcpy(at, &words[2 + 4 * i], 4 * sizeof(float));
}

/*
 * TASK430: the map's table. A square face of two triangles at z, its corners at x0..x0+size and y 0..size; the
 * vertices and indices go behind those that are there.
 */
static void
t_gface(rm_surfrec_t *r, rm_wvert_t *verts, unsigned *nverts, unsigned *indices, unsigned *nindices, float x0, float z,
		float size, float up, unsigned texflags)
{
	static const unsigned quad[6] = { 0, 1, 2, 0, 2, 3 };
	const float at[4][2] = { { x0, 0 }, { x0 + size, 0 }, { x0 + size, size }, { x0, size } };
	int i;

	memset(r, 0, sizeof(*r));
	r->normal[2] = up;
	r->normal[0] = (up == 0.0f) ? 1.0f : 0.0f;
	r->texflags = texflags;
	r->first_index = *nindices;
	r->num_indices = 6;

	for (i = 0; i < 4; i++)
	{
		memset(&verts[*nverts + i], 0, sizeof(verts[0]));
		verts[*nverts + i].pos[0] = at[i][0];
		verts[*nverts + i].pos[1] = at[i][1];
		verts[*nverts + i].pos[2] = z;
		verts[*nverts + i].pos[3] = 1.0f;
	}

	for (i = 0; i < 6; i++)
	{
		indices[*nindices + i] = *nverts + quad[i];
	}

	*nverts += 4;
	*nindices += 6;
}

TEST(rm_gloss_map_gives_each_triangle_its_class_and_finds_the_damp_places)
{
	static rm_surfrec_t recs[200];
	static rm_gloss_face_t faces[200];
	static rm_wvert_t verts[800];
	static unsigned indices[1200], out[MTL_GLOSS_HEAD + 400 + 1];
	unsigned nverts = 0, nindices = 0, i;
	float at[4];

	/* a class's word: nothing for what has no polish, the floor's bit for what lies, and the class's own polish and blur */
	T_CHECK(rm_gloss_class_word(RM_MATERIAL_ROCK, 1.0f) == 0u);
	T_CHECK(rm_gloss_class_word(RM_MATERIAL_UNKNOWN, 1.0f) == 0u);
	T_CHECK(rm_gloss_class_word(-7, 1.0f) == rm_gloss_class_word(RM_MATERIAL_UNKNOWN, 1.0f));
	T_CHECK(mtl_gloss_word_floor(rm_gloss_class_word(RM_MATERIAL_FLOOR, 1.0f)));
	T_CHECK(!mtl_gloss_word_floor(rm_gloss_class_word(RM_MATERIAL_FLOOR, 0.0f)));
	T_CHECK(!mtl_gloss_word_floor(rm_gloss_class_word(RM_MATERIAL_FLOOR, -1.0f)));
	T_CHECK(fabsf(mtl_gloss_word_polish(rm_gloss_class_word(RM_MATERIAL_BARE, 0.0f)) - rm_material_shine(RM_MATERIAL_BARE)->mid) < 0.003f);
	T_CHECK(fabsf(mtl_gloss_word_blur(rm_gloss_class_word(RM_MATERIAL_BARE, 0.0f)) -
			mtl_gloss_blur(rm_material_shine(RM_MATERIAL_BARE)->mid)) < 0.003f);

	/* a worn floor, water beside it, a pipe on a wall, a grate in the floor, sky, lava, rock, and a window */
	t_gface(&recs[0], verts, &nverts, indices, &nindices, 0, 0, 64, 1, 0);
	faces[0].klass = RM_MATERIAL_FLOOR;
	t_gface(&recs[1], verts, &nverts, indices, &nindices, 1000, -8, 64, 1, RM_TEX_WARP);
	faces[1].klass = RM_MATERIAL_UNKNOWN;
	faces[1].liquid = 1;
	t_gface(&recs[2], verts, &nverts, indices, &nindices, 3000, 100, 64, 0, 0);
	faces[2].klass = RM_MATERIAL_PIPE;
	t_gface(&recs[3], verts, &nverts, indices, &nindices, 5000, 0, 64, 1, 0);
	faces[3].klass = RM_MATERIAL_GRATE;
	t_gface(&recs[4], verts, &nverts, indices, &nindices, 7000, 0, 64, 1, RM_TEX_SKY);
	faces[4].klass = RM_MATERIAL_BARE;
	t_gface(&recs[5], verts, &nverts, indices, &nindices, 9000, 0, 64, 1, RM_TEX_WARP);
	faces[5].klass = RM_MATERIAL_UNKNOWN;
	faces[5].liquid = 0;
	t_gface(&recs[6], verts, &nverts, indices, &nindices, 11000, 0, 64, 1, 0);
	faces[6].klass = RM_MATERIAL_ROCK;
	t_gface(&recs[7], verts, &nverts, indices, &nindices, 13000, 0, 64, 0, RM_TEX_TRANS33);
	faces[7].klass = RM_MATERIAL_PIPE;

	memset(out, 0xa5, sizeof(out));
	T_EQ_INT(rm_gloss_map(recs, faces, 8, verts, nverts, indices, nindices, out, MTL_GLOSS_HEAD + 16), 3);
	T_CHECK((out[0] == 16u) && (out[1] == 3u));
	T_CHECK(out[MTL_GLOSS_HEAD + 16] == 0xa5a5a5a5u);   /* nothing behind the table */

	/* each triangle has its face's word; sky, a liquid, rock and a window have none */
	T_CHECK((out[MTL_GLOSS_HEAD] == rm_gloss_class_word(RM_MATERIAL_FLOOR, 1.0f)) && (out[MTL_GLOSS_HEAD + 1] == out[MTL_GLOSS_HEAD]));
	T_CHECK((out[MTL_GLOSS_HEAD + 2] == 0u) && (out[MTL_GLOSS_HEAD + 3] == 0u));
	T_CHECK((out[MTL_GLOSS_HEAD + 4] == rm_gloss_class_word(RM_MATERIAL_PIPE, 0.0f)) && (out[MTL_GLOSS_HEAD + 5] == out[MTL_GLOSS_HEAD + 4]));
	T_CHECK(out[MTL_GLOSS_HEAD + 6] == rm_gloss_class_word(RM_MATERIAL_GRATE, 1.0f));

	for (i = 8; i < 16; i++)
	{
		T_CHECK(out[MTL_GLOSS_HEAD + i] == 0u);
	}

	/* damp: one place at the water (its corners and edges are nearer to each other than a place's spacing), under the pipe, under the grate */
	t_spot(out, 0, at);
	T_CHECK((at[0] == 1000.0f) && (at[1] == 0.0f) && (at[2] == -8.0f) && (at[3] == RM_GLOSS_REACH_LIQUID));
	t_spot(out, 1, at);
	T_CHECK((fabsf(at[0] - 3032.0f) < 0.01f) && (fabsf(at[1] - 32.0f) < 0.01f) && (fabsf(at[2] - (100.0f - RM_GLOSS_BELOW)) < 0.01f));
	T_CHECK(at[3] == RM_GLOSS_REACH_PIPE);
	t_spot(out, 2, at);
	T_CHECK((fabsf(at[0] - 5032.0f) < 0.01f) && (fabsf(at[2] + RM_GLOSS_BELOW) < 0.01f) && (at[3] == RM_GLOSS_REACH_GRATE));

	/* a table too small for the map's triangles, or none: nothing is written and the answer says so */
	memset(out, 0xa5, sizeof(out));
	T_EQ_INT(rm_gloss_map(recs, faces, 8, verts, nverts, indices, nindices, out, MTL_GLOSS_HEAD + 15), -1);
	T_EQ_INT(rm_gloss_map(recs, faces, 8, verts, nverts, indices, nindices, out, MTL_GLOSS_HEAD - 1), -1);
	T_EQ_INT(rm_gloss_map(recs, faces, 8, verts, nverts, indices, nindices, out, 0), -1);
	T_EQ_INT(rm_gloss_map(recs, faces, 8, verts, nverts, indices, nindices, NULL, MTL_GLOSS_HEAD + 16), -1);
	T_CHECK((out[0] == 0xa5a5a5a5u) && (out[MTL_GLOSS_HEAD + 15] == 0xa5a5a5a5u));

	/* no faces: a table of nothing, which a kernel can read */
	T_EQ_INT(rm_gloss_map(NULL, NULL, 0, NULL, 0, NULL, 0, out, MTL_GLOSS_HEAD), 0);
	T_CHECK((out[0] == 0u) && (out[1] == 0u));
	T_EQ_INT(rm_gloss_map(NULL, faces, 8, verts, nverts, indices, nindices, out, MTL_GLOSS_HEAD + 16), 0);
	T_CHECK((out[0] == 16u) && (out[1] == 0u) && (out[MTL_GLOSS_HEAD] == 0u));

	/*
	 * A face whose range is not inside the index buffer, is no whole triangles or is empty, and one with an index
	 * past the vertices: left out whole, with no read outside the buffers (the test runs with the address
	 * sanitizer in the gate's build), and the faces beside them are as they were.
	 */
	recs[0].first_index = nindices - 3;
	recs[0].num_indices = 6;
	recs[2].first_index = 0xfffffffcu;
	recs[2].num_indices = 6;
	recs[3].num_indices = 5;
	recs[6].num_indices = 0;
	indices[recs[1].first_index + 4] = nverts;
	memset(out, 0xa5, sizeof(out));
	T_EQ_INT(rm_gloss_map(recs, faces, 8, verts, nverts, indices, nindices, out, MTL_GLOSS_HEAD + 16), 0);
	T_CHECK((out[0] == 16u) && (out[1] == 0u));

	for (i = 0; i < 16; i++)
	{
		T_CHECK(out[MTL_GLOSS_HEAD + i] == 0u);
	}

	T_CHECK(out[MTL_GLOSS_HEAD + 16] == 0xa5a5a5a5u);
	indices[recs[1].first_index + 4] = 0xffffffffu;
	T_EQ_INT(rm_gloss_map(recs, faces, 8, verts, nverts, indices, nindices, out, MTL_GLOSS_HEAD + 16), 0);

	/* 200 ponds far from each other, the most this test's buffers hold: the table's MTL_GLOSS_SPOTS places and no more */
	nverts = 0;
	nindices = 0;

	for (i = 0; i < 200; i++)
	{
		t_gface(&recs[i], verts, &nverts, indices, &nindices, 2000.0f * (float)i, 0, 8, 1, RM_TEX_WARP);
		faces[i].klass = RM_MATERIAL_UNKNOWN;
		faces[i].liquid = 1;
	}

	memset(out, 0xa5, sizeof(out));
	T_EQ_INT(rm_gloss_map(recs, faces, 200, verts, nverts, indices, nindices, out, MTL_GLOSS_HEAD + 400), (long)MTL_GLOSS_SPOTS);
	T_CHECK((out[0] == 400u) && (out[1] == MTL_GLOSS_SPOTS) && (out[MTL_GLOSS_HEAD] == 0u) && (out[MTL_GLOSS_HEAD + 400] == 0xa5a5a5a5u));
	t_spot(out, MTL_GLOSS_SPOTS - 1, at);
	T_CHECK((at[0] == 2000.0f * (float)(MTL_GLOSS_SPOTS - 1)) && (at[3] == RM_GLOSS_REACH_LIQUID));
}

/* a view with r_rt_gloss at value */
static void
t_gloss_view(float value)
{
	t_gloss.value = value;
	RM_Gloss_View(1.0f, 1.0f);
}

/* a level of a floor of bare metal, water that is no lava, and lava; pictures by their names */
static void
t_gloss_world(model_t *mod, rm_world_t *world, rm_surfrec_t *recs, rm_wvert_t *verts, unsigned *indices)
{
	unsigned nverts = 0, nindices = 0;

	t_gface(&recs[0], verts, &nverts, indices, &nindices, 0, 0, 64, 1, 0);
	t_gface(&recs[1], verts, &nverts, indices, &nindices, 1000, -8, 64, 1, RM_TEX_WARP);
	t_gface(&recs[2], verts, &nverts, indices, &nindices, 3000, -8, 64, 1, RM_TEX_WARP);
	Q_strlcpy(gltextures[0].name, "textures/e1u1/metal2_1.wal", sizeof(gltextures[0].name));
	Q_strlcpy(gltextures[1].name, "textures/e1u1/water4.wal", sizeof(gltextures[1].name));
	Q_strlcpy(gltextures[2].name, "textures/e1u1/lava1.wal", sizeof(gltextures[2].name));
	recs[0].image = 0;
	recs[1].image = 1;
	recs[2].image = 2;
	world->recs = recs;
	world->verts = verts;
	world->indices = indices;
	world->size.surfs = 3;
	world->size.verts = nverts;
	world->size.indices = nindices;
	Q_strlcpy(mod->name, "maps/t430.bsp", sizeof(mod->name));
}

/* TASK430: what a view tells the kernel, and a level's table on its way to the back end */
TEST(rm_gloss_tells_the_kernel_the_strength_and_hands_over_the_maps_table)
{
	static const float off[] = { 0, -1, NAN };
	static rm_surfrec_t recs[3];
	static rm_wvert_t verts[12];
	static unsigned indices[18];
	static rm_world_t world;
	static model_t mod;
	float at[4];
	int i;

	t_start();
	RM_Gloss_Init();

	/*
	 * off, whatever "off" is: a strength of 0; on: the setting's value, 2 at most; the head room and the part of the
	 * top that a traced value may reach are passed on, 1 for none and for what is no part
	 */
	for (i = 0; i < 3; i++)
	{
		t_gloss.value = off[i];
		RM_Gloss_View(1.0f, 1.0f);
		T_CHECK((t_told.strength == 0.0f) && (t_told.head == 1.0f) && (t_told.top == 1.0f));
		T_CHECK((t_told.ntris == 0u) && (t_told.nspots == 0u));
	}

	t_gloss.value = 0.25f;
	RM_Gloss_View(0.25f, 0.0625f);
	T_CHECK((t_told.strength == 0.25f) && (t_told.head == 0.25f) && (t_told.top == 0.0625f));
	t_gloss.value = 50;
	RM_Gloss_View(NAN, NAN);
	T_CHECK((t_told.strength == MTL_GLOSS_MOST) && (t_told.head == 1.0f) && (t_told.top == 1.0f));
	RM_Gloss_View(-1.0f, -1.0f);
	T_CHECK((t_told.head == 1.0f) && (t_told.top == 1.0f));
	RM_Gloss_View(4.0f, 4.0f);
	T_CHECK((t_told.head == 4.0f) && (t_told.top == 1.0f));
	t_gloss.value = 0;

	/* no map: nothing is made; one without its buffers: the back end is told, once, that there is no table */
	r_worldmodel = NULL;
	t_gsets = 0;
	t_gloss_view(1);
	T_EQ_INT(t_gsets, 0);
	memset(&mod, 0, sizeof(mod));
	r_worldmodel = &mod;
	t_gloss_view(1);
	T_EQ_INT(t_gsets, 0);
	memset(&world, 0, sizeof(world));
	mod.world = &world;
	t_gwords = 7;
	t_gloss_view(1);
	t_gloss_view(1);
	T_CHECK((t_gsets == 1) && (t_gwords == 0));

	t_gloss_world(&mod, &world, recs, verts, indices);
	RM_Gloss_Map();
	t_gsets = 0;
	t_lists = 0;
	t_listed[0] = 0;
	t_gloss_view(1);
	T_CHECK((t_gsets == 1) && (t_gwords == MTL_GLOSS_HEAD + 6));
	T_CHECK((t_gmap[0] == 6u) && (t_gmap[1] == 1u));
	T_CHECK(t_gmap[MTL_GLOSS_HEAD] == rm_gloss_class_word(rm_material_class("textures/e1u1/metal2_1.wal"), 1.0f));
	T_CHECK((t_gmap[MTL_GLOSS_HEAD] != 0u) && (t_gmap[MTL_GLOSS_HEAD + 2] == 0u) && (t_gmap[MTL_GLOSS_HEAD + 4] == 0u));
	t_spot(t_gmap, 0, at);
	T_CHECK((at[0] == 1000.0f) && (at[2] == -8.0f));

	/* with developer 1 the log names the level and the place */
	T_EQ_INT(t_lists, 1);
	T_EQ_STR(t_listed, "r_rt_gloss: maps/t430.bsp: damp about 1000 0 -8, 200 units\n");

	/* a picture's slot outside the table of pictures: the face has no class, and nothing is read outside */
	recs[0].image = MAX_GLTEXTURES;
	recs[1].image = -1;
	RM_Gloss_Map();
	t_gloss_view(1);
	T_CHECK((t_gwords == MTL_GLOSS_HEAD + 6) && (t_gmap[MTL_GLOSS_HEAD] == 0u) && (t_gmap[1] == 1u));

	/* a back end that does not take the table is told that there is none, and is not asked again at each view */
	t_gtakes = 0;
	RM_Gloss_Map();
	t_gsets = 0;
	t_gloss_view(1);
	t_gloss_view(1);
	T_CHECK((t_gsets == 2) && (t_gwords == 0));
	t_gtakes = 1;
	memset(gltextures, 0, sizeof(gltextures[0]) * 4);
	r_worldmodel = NULL;
	t_gloss.value = 0;
	RM_Gloss_Init();
	t_end();
}

/* TASK430: nothing is built while the setting is off, and a view that wants the table has its own map's, whenever that is */
TEST(rm_gloss_builds_its_table_at_the_first_view_that_wants_it)
{
	static const float off[] = { 0, -1, NAN };
	static rm_surfrec_t recs[3];
	static rm_wvert_t verts[12];
	static unsigned indices[18];
	static rm_world_t world;
	static model_t mod;
	int i;

	t_start();
	RM_Gloss_Init();
	memset(&mod, 0, sizeof(mod));
	memset(&world, 0, sizeof(world));
	mod.world = &world;
	t_gloss_world(&mod, &world, recs, verts, indices);
	r_worldmodel = &mod;
	t_gsets = 0;

	/* off, over two maps: the back end never hears of a table */
	for (i = 0; i < 3; i++)
	{
		RM_Gloss_Map();
		t_gloss_view(off[i]);
		t_gloss_view(off[i]);
		T_EQ_INT(t_gsets, 0);
	}

	/* on in the middle of a level: made at that view, before the back end is told of it, and once */
	t_gloss_view(1);
	T_CHECK((t_gsets == 1) && (t_gwords == MTL_GLOSS_HEAD + 6) && (t_told.strength == 1.0f) && (t_gtold == 1));
	t_gloss_view(0.5f);
	T_CHECK((t_gsets == 1) && (t_gwords != 0));

	/* off again: it is given back, once; and on again: made again */
	t_gloss_view(0);
	t_gloss_view(0);
	T_CHECK((t_gsets == 2) && (t_gwords == 0) && (t_told.strength == 0.0f));
	t_gloss_view(1);
	T_CHECK((t_gsets == 3) && (t_gwords != 0));

	/* another map, or the back end opened anew: the old table goes at once, the new one comes with its first view */
	world.size.surfs = 1;
	world.size.indices = 6;
	RM_Gloss_Map();
	T_CHECK((t_gsets == 4) && (t_gwords == 0));
	t_gloss_view(1);
	T_CHECK((t_gsets == 5) && (t_gwords == MTL_GLOSS_HEAD + 2) && (t_gmap[1] == 0u));

	/* and a map that comes while it is off: the old one's goes, and no other is made */
	RM_Gloss_Map();
	t_gloss_view(0);
	T_CHECK((t_gsets == 6) && (t_gwords == 0));

	/* vid_restart: a renderer begun anew has no table, and makes it at its first view */
	t_gloss_view(1);
	RM_Gloss_Init();
	t_gsets = 0;
	t_gwords = 0;
	t_gloss_view(1);
	T_CHECK((t_gsets == 1) && (t_gwords == MTL_GLOSS_HEAD + 2));

	memset(gltextures, 0, sizeof(gltextures[0]) * 4);
	r_worldmodel = NULL;
	t_gloss.value = 0;
	RM_Gloss_Init();
	t_end();
}

/* TASK451: off, a draw is told nothing and nothing is made, whatever the look; on, in the traced look alone */
TEST(rm_material_scene_is_off_until_asked_and_only_where_the_trace_runs)
{
	static const float off[] = { 0, -1, NAN };
	int i;

	t_start();
	T_CHECK(!t_load(T_BARE, it_wall, 1, 0));

	for (i = 0; i < 3; i++)
	{
		t_cvar[6].value = off[i];
		t_traced = 1;
		T_CHECK(!t_classed(1, 0));
		T_CHECK(!t_wall.on && !t_pack && !t_picture && !t_made);
		T_CHECK(t_wall.worn[0] == T_UNTOLD);
	}

	/* asked for: not in a look without the trace, not without the attachments, not with r_fullbright */
	t_cvar[6].value = 1;
	t_traced = 0;
	T_CHECK(!t_classed(1, 0) && !t_pack && !t_picture && !t_made);
	t_traced = 1;
	T_CHECK(!t_classed(0, 0) && !t_pack && !t_picture && !t_made);
	t_full.value = 1;
	T_CHECK(!t_classed(1, 0) && !t_pack && !t_picture && !t_made);
	t_full.value = 0;

	/* and then the wall has its class's numbers, with no detail of its own, packed for the trace */
	T_CHECK(t_classed(1, 0));
	T_CHECK(!t_wall.on && t_pack && (t_picture > 0));
	T_CHECK(fabsf(t_wall.worn[0] - rm_material_shine(RM_MATERIAL_BARE)->mid) < 1e-6f);
	T_CHECK(fabsf(t_wall.worn[1] - rm_material_shine(RM_MATERIAL_BARE)->spread) < 1e-6f);
	T_CHECK(t_wall.worn[3] == rm_material_level(128, 128));
	T_CHECK(t_wall.worn[4] == (float)rm_material_shine(RM_MATERIAL_BARE)->width);
	T_CHECK((t_wall.worn[5] == rm_material_shine(RM_MATERIAL_BARE)->tint) && (t_wall.worn[5] > 0.0f));
	T_EQ_INT(t_shapes, 0);
	T_EQ_INT(t_plain, 0);

	/* the setting's value is its strength, and no more than the most */
	t_cvar[6].value = 0.5f;
	T_CHECK(t_classed(1, 0) && (fabsf(t_wall.worn[0] - 0.5f * rm_material_shine(RM_MATERIAL_BARE)->mid) < 1e-6f));
	t_cvar[6].value = 50;
	T_CHECK(t_classed(1, 0) && (fabsf(t_wall.worn[0] - RM_MATERIAL_MOST * rm_material_shine(RM_MATERIAL_BARE)->mid) < 1e-6f));

	/* off again: nothing again */
	t_cvar[6].value = 0;
	T_CHECK(!t_classed(1, 0) && !t_pack && !t_picture);
	t_end();
}

/* TASK451: a wall of a class that never shines, one of no class and what is no wall are told nothing */
TEST(rm_material_scene_leaves_rock_and_the_unknown_dull)
{
	t_start();
	t_cvar[6].value = 1;
	t_traced = 1;
	T_CHECK(!t_load("textures/e1u1/rocks16_2.wal", it_wall, 1, 0));
	T_CHECK(!t_load("textures/e1u1/zzz9_9.wal", it_wall, 1, 0));
	T_CHECK(!t_load(T_BARE, it_wall, 1, 0));
	T_CHECK(!t_classed(1, 0) && !t_wall.on);
	T_CHECK(!t_classed(1, 1) && !t_wall.on);
	T_CHECK(t_classed(1, 2));
	memset(&t_wall, 0, sizeof(t_wall));
	t_wall.worn[0] = T_UNTOLD;
	RM_Detail_Wall(NULL);
	T_CHECK((t_wall.worn[0] == 0) && (t_wall.worn[1] == 0) && !t_wall.on);
	t_end();
}

/*
 * TASK451: the wall with a row of its own in rm_detail.c keeps its detail where it has it, and the class's shine does
 * not switch that detail on: with r_detail off it is a wall of its class as the others.
 */
TEST(rm_material_scene_a_wall_with_its_own_row_keeps_it)
{
	t_start();
	t_cvar[0].value = 1;
	t_cvar[6].value = 1;
	t_traced = 1;
	T_CHECK(t_load(T_WAL, it_wall, 1, 0));
	T_CHECK(!t_load(T_BARE, it_wall, 1, 0));

	/* its own detail, and nothing of the class; the wall beside it has its class */
	T_CHECK(!t_classed(1, 0));
	T_CHECK(t_wall.on && (t_shapes > 0) && (t_wall.worn[0] == 0) && (t_wall.worn[1] == 0));
	T_CHECK(t_classed(1, 1) && !t_wall.on && (t_shapes == 0));

	/* r_detail off: its class, and none of its own detail */
	t_cvar[0].value = 0;
	T_CHECK(t_classed(1, 0));
	T_CHECK(!t_wall.on && (t_shapes == 0) && (t_plain == 0));

	/* r_material off, r_detail on: as before this effect */
	t_cvar[0].value = 1;
	t_cvar[6].value = 0;
	T_CHECK(!t_classed(1, 0) && t_wall.on && (t_shapes > 0));
	T_CHECK(!t_classed(1, 1) && !t_wall.on);
	t_end();
}

/* TASK451: the log has the class of each wall that the level loaded, once a level, and nothing with the effect off */
TEST(rm_material_scene_lists_each_wall_of_the_level_once)
{
	t_start();
	t_traced = 1;
	registration_sequence = 4;
	T_CHECK(!t_load(T_BARE, it_wall, 1, 0));
	T_CHECK(!t_load("textures/e1u1/rocks16_2.wal", it_wall, 1, 0));
	T_CHECK(!t_load("textures/e1u1/zzz9_9.wal", it_wall, 1, 0));
	T_CHECK(!t_load("models/monsters/soldier/skin.pcx", it_skin, 1, 0));
	T_CHECK(!t_load("textures/e1u1/grate2_1.wal", it_wall, 1, 0));
	gltextures[0].registration_sequence = gltextures[1].registration_sequence = gltextures[2].registration_sequence = 4;
	gltextures[3].registration_sequence = 4;
	gltextures[4].registration_sequence = 3;   /* the level before's */

	t_classed(1, 0);
	T_EQ_INT(t_lists, 0);
	t_cvar[6].value = 1;
	t_classed(1, 0);
	t_classed(1, 0);
	T_EQ_INT(t_lists, 3);
	T_EQ_STR(t_listed, "r_material: " T_BARE ": bare metal\nr_material: textures/e1u1/rocks16_2.wal: rock\n"
			"r_material: textures/e1u1/zzz9_9.wal: unknown\n");
	T_EQ_INT(t_says, 0);

	/* the next level: its walls again */
	registration_sequence = 5;
	gltextures[4].registration_sequence = 5;
	t_listed[0] = 0;
	t_classed(1, 0);
	t_classed(1, 0);
	T_EQ_INT(t_lists, 4);
	T_EQ_STR(t_listed, "r_material: textures/e1u1/grate2_1.wal: grate\n");
	t_end();
}

/* TASK429: a level of more walls than are made at once, of different widths and pictures: each is made, by itself, and
   gets the tone that its own picture has when it is made alone */
TEST(rm_detail_scene_makes_many_walls_side_by_side)
{
	static unsigned char own[4 * 64 * 128];
	float tone[4][6];
	rm_detail_wall_t ref;
	int i, k;

	t_start();
	t_cvar[0].value = 1;
	memset(gltextures, 0, sizeof(gltextures[0]) * 48);

	for (i = 0; i < 40; i++)
	{
		T_CHECK(t_load(T_WAL, it_wall, 1, i % 4));
		gltextures[i].width = 64 + (i * 7) % 40;
	}

	for (k = 0; k < 4; k++)
	{
		for (i = 0; i < 64 * 128; i++)
		{
			memcpy(&own[i * 4], &d_8to24table[t_texel(i % 64, i / 64) + k], 4);
		}

		T_REQUIRE(rm_detail_wall(T_WAL, own, 64, 128, &ref));
		memcpy(tone[k], ref.tone, sizeof(tone[k]));
		free(ref.plain);
		free(ref.shapes);
	}

	T_CHECK(memcmp(tone[0], tone[3], sizeof(tone[0])) != 0);
	RM_Detail_MapLoaded();
	T_EQ_INT(t_made, 2 + 2 * 40);

	for (i = 0; i < 40; i++)
	{
		T_CHECK(gltextures[i].detail_rgba == NULL);
		T_CHECK((gltextures[i].detail > 0) && (gltextures[i].detail_plain > 0));
		T_EQ_MEM(gltextures[i].detail_tone, tone[i % 4], sizeof(tone[0]));
	}

	T_EQ_INT(t_says, 0);
	t_end();
	memset(gltextures, 0, sizeof(gltextures[0]) * 48);
}

/* TASK449 and TASK451 together: the screen is glass and the wall beside it has its class, both packed for the trace */
TEST(rm_material_scene_beside_a_screen)
{
	t_start();
	t_screen_file();
	t_traced = 1;
	t_scr.value = 1;
	t_cvar[6].value = 1;
	T_CHECK(!t_load(T_BARE, it_wall, 1, 0));
	T_CHECK(t_screen(1, S_WAL, it_wall, 0));
	T_CHECK(t_classed(1, 0) && !t_wall.on && t_pack);
	T_CHECK((t_picture > 0) && (t_picture != glass));   /* the wall's pipeline has the detail's pictures, not the one texel */
	RM_Detail_Wall(&gltextures[1]);
	T_EQ_INT(t_wall.on, MTL_GB_SCREEN);
	T_EQ_INT(t_wall.nrivets, 2);
	t_cvar[6].value = 0;
	T_CHECK(!t_classed(1, 0));
	T_EQ_INT(t_picture, glass);
	t_end();
}
