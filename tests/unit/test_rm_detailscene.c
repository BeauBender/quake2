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
/* and the sum of a file: no game file is here, so one whose first byte is 'G' counts as the game's */
#define rm_md5_sum t_ds_sum

#include "../../src/client/refresh/metal/rm_detailscene.c"

#define T_WAL "textures/e1u1/metal2_1.wal"
#define T_LEN 10980                  /* the game's file */
#define T_HEAD 100

image_t gltextures[MAX_GLTEXTURES];
int numgltextures;
unsigned d_8to24table[256];
static cvar_t t_full, t_dyn, t_blend, t_cvar[7];
int registration_sequence;
static int t_lists;                  /* lines for a developer */
static char t_listed[512];           /* and their text, one after the other */
qboolean r_dlight_term;
cvar_t *r_fullbright = &t_full, *gl1_dynamic = &t_dyn, *gl1_flashblend = &t_blend;
static unsigned char t_file[T_LEN], t_rgba[4 * 64 * 2 * 128 * 2];
static long t_len;                   /* the .wal the filesystem finds, 0 for none */
static int t_reads;                  /* files read and not given back */
static int t_live, t_made, t_refuse, t_says, t_look, t_traced;
static int t_picture, t_pack;        /* the view's */
static float t_shine, t_count;
static rm_detail_t t_wall;           /* the last draw's */
static int t_shapes, t_plain;

static cvar_t *
t_Cvar_Get(const char *name, const char *value, int flags)
{
	static const char *names[7] = { "r_detail", "r_detail_color", "r_detail_bump", "r_detail_shape", "r_detail_shine", "r_detail_scale",
		"r_material" };
	int i;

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

	T_CHECK(!"a setting of that name");
	return &t_cvar[0];
}

static int
t_LoadFile(const char *name, void **buf)
{
	T_EQ_STR(name, T_WAL);
	t_reads += t_len != 0;
	*buf = t_len ? t_file : NULL;
	return t_len ? (int)t_len : -1;
}

static void t_FreeFile(void *buf) { T_CHECK(buf == t_file); t_reads--; }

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
	T_CHECK(!id && rgba && (w > 0) && (h > 0) && mipmapped && !opaque);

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
	return (*(const unsigned char *)data == 'G') ? 0x4a2408bd8bd51f16ull : 1;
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

	memset(t_file, 0, sizeof(t_file));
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
	T_CHECK(!t_load("textures/e1u1/grate1_1.wal", it_wall, 1, 0));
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
	T_EQ_STR(t_listed, "r_material: textures/e1u1/grate1_1.wal: grate\n");
	t_end();
}
