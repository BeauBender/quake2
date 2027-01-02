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
 * ref_metal's load of an MD5 model (TASK270),
 * src/client/refresh/metal/rm_md5.c, included whole: which animation
 * frame, at which sizes and where, stands for each MD2 frame, from the
 * files to the skinned positions. The files are made here, under the
 * infantry's name and with its frame counts, so a shipped range, an
 * md5scale and the shifts all apply at once. The positions are read
 * through RM_MD5_Joints and RM_MD5_SkinJoints, and through RM_MD5_Frame,
 * the cache every draw and the ray-traced scene read. The engine's
 * filesystem, the console, the images and the draw's own steps are stubs;
 * no game data is used.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
/* the stand-ins below have names of their own: the suite links rm_pure.c, which has the real ones */
#define rm_shadedot md5load_shadedot
#define rm_alias_color md5load_alias_color
#define rm_shadow_drawn md5load_shadow_drawn
#define rm_alias_frames md5load_alias_frames
#define rm_entity_count md5load_entity_count
#define rm_alias_skin md5load_alias_skin
#define rm_alias_lerp_setup md5load_alias_lerp_setup
/* the shipped lists hold the game's files, which are not here: l_listed has lists of the files made below */
#define rm_md5_listed l_listed
#include "../../src/client/refresh/metal/rm_md5.c"
#undef rm_md5_listed
int rm_md5_listed(const rm_md5_file_t *list, const char *model, long size, unsigned long long sum);

static rm_md5_file_t l_stock[3], l_rerelease[3], l_images[6];

int
l_listed(const rm_md5_file_t *list, const char *model, long size, unsigned long long sum)
{
	return rm_md5_listed((list == rm_md5_stock) ? l_stock : (list == rm_md5_images) ? l_images : l_rerelease, model, size, sum);
}

/* ---- the engine ---- */

static char l_mesh[262144], l_anim[65536], l_scale[512];
static const char *l_scalefile;         /* NULL: no such file */
static int l_noskin;
static const char *const *l_skinfiles;  /* the images of the md5 directory, up to a NULL; NULL: skin.png alone */

typedef struct
{
	const char *name, *text;
} l_file_t;

static const l_file_t *l_painted;       /* the skins and images there are, up to a NULL; NULL: as l_skinfiles says */
static char l_lines[2048];              /* what the load printed */
static image_t l_image;

static int
l_load(const char *name, void **buf)
{
	const char *text = NULL;

	if (!strcasecmp(name, "models/monsters/infantry/md5/tris.md5mesh") ||
		!strcmp(name, "models/monsters/tank/md5/tris.md5mesh") ||
		!strcmp(name, "models/monsters/soldier/md5/tris.md5mesh"))
	{
		text = l_mesh;
	}
	else if (!strcasecmp(name, "models/monsters/infantry/md5/tris.md5anim") ||
			 !strcmp(name, "models/monsters/tank/md5/tris.md5anim") ||
			 !strcmp(name, "models/monsters/soldier/md5/tris.md5anim"))
	{
		text = l_anim;
	}
	else if (!strcmp(name, "models/monsters/infantry/md5/tris.md5scale"))
	{
		text = l_scalefile;
	}
	else if (l_painted)
	{
		int i;

		for (i = 0; l_painted[i].name; i++)
		{
			text = strcmp(name, l_painted[i].name) ? text : l_painted[i].text;
		}
	}
	else if (l_skinfiles)
	{
		int i;

		for (i = 0; l_skinfiles[i]; i++)
		{
			text = strcmp(name, l_skinfiles[i]) ? text : "image";
		}
	}
	else if (strstr(name, "/md5/skin.png") && !l_noskin)
	{
		text = "png";
	}

	if (buf)
	{
		*buf = text ? strdup(text) : NULL;
	}

	return text ? (int)strlen(text) : -1;
}

static void
l_free(void *buf)
{
	free(buf);
}

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;
	return &l_image;
}

void
R_Printf(int level, const char *msg, ...)
{
	const size_t n = strlen(l_lines);
	va_list ap;

	(void)level;
	va_start(ap, msg);
	vsnprintf(l_lines + n, sizeof(l_lines) - n, msg, ap);
	va_end(ap);
}

/* the draw's colour (rm_pure.c), which no test here reads: the whole of rm_pure.c is tests/metal/rm_host_test.c's */
float
rm_shadedot(int row, int normal)
{
	(void)row;
	(void)normal;
	return 1;
}

void
rm_alias_color(float l, const float *shadelight, int shell, const unsigned char *minlight, const unsigned char *gamma,
		unsigned char alpha, float *rgba)
{
	(void)l;
	(void)shadelight;
	(void)shell;
	(void)minlight;
	(void)gamma;
	(void)alpha;
	(void)rgba;
}

/* the steps of a draw and of the scene after the skinned frames, which no test here takes: tests/metal/rm_md5_test.c does */
cvar_t *r_lerpmodels, *gl_shadows;

static cvar_t l_retexturing;
cvar_t *r_retexturing = &l_retexturing;

int
rmb_ring_open(void)
{
	return 1;
}

int
rmb_ring_hold(size_t n)
{
	(void)n;
	return 1;
}

void
rmb_ring_release(size_t n)
{
	(void)n;
}

int
rm_shadow_drawn(int flags, float shadows)
{
	(void)flags;
	(void)shadows;
	return 0;
}

void
rm_alias_frames(int *frame, int *oldframe, int numframes, int cull)
{
	(void)frame;
	(void)oldframe;
	(void)numframes;
	(void)cull;
}

int
rm_entity_count(long n)
{
	return (int)n;
}

int
rm_alias_skin(int skinnum, const void *const *skins)
{
	(void)skinnum;
	(void)skins;
	return 0;
}

void
rm_alias_lerp_setup(const float *fscale, const float *ftranslate, const float *oscale, const float *otranslate,
		float backlerp, const float *delta, const float *forward, const float *right, const float *up, float *move,
		float *frontv, float *backv)
{
	(void)fscale;
	(void)ftranslate;
	(void)oscale;
	(void)otranslate;
	(void)backlerp;
	(void)delta;
	(void)forward;
	(void)right;
	(void)up;

	/* the new frame as it is, for the scene and the raster alike */
	move[0] = move[1] = move[2] = backv[0] = backv[1] = backv[2] = 0;
	frontv[0] = frontv[1] = frontv[2] = 1;
}

static float (*l_scene)[4];     /* the ray-traced scene's room for one model's vertices; NULL: none */
static long l_scene_nv, l_scene_ntris;

float
(*rmb_rt_skin_take(long nv, long ntris, long *ofs))[4]
{
	l_scene_nv = nv;
	l_scene_ntris = ntris;
	*ofs = l_scene ? 0 : -1;
	return l_scene;
}

void
rm_rt_box_grow(const float (*v)[4], long n, float *mins, float *maxs)
{
	(void)v;
	(void)n;
	(void)mins;
	(void)maxs;
}

/* ---- the model: a body on the root, an arm on its child ---- */

#define L_MD2 207
#define L_MD5 264

static const float l_weights[2][4][3] = {
	{ { -8, -6, 0 }, { 8, -6, 0 }, { 8, 6, 0 }, { 0, 0, 10 } },
	{ { 0, 0, 0 }, { 0, 12, 0 }, { 12, 0, 3 }, { 4, 4, 9 } }
};

#define L_PUT(buf, ...) snprintf((buf) + strlen(buf), sizeof(buf) - strlen(buf), __VA_ARGS__)

/* 0, or the vertices a mesh has: copies of its four, each with 15 weights of no influence beside its own */
static int l_fat;

/* the arm's joint is named "Head", and a ball of twenty faces hangs on it: what r_md5_round makes round (TASK438) */
static int l_ball;
#define L_BALL_VERTS 29
#define L_BALL_TRIS 27
#define L_BALL_TIE 20   /* two triangles back to back that meet in one point, which is vertices 20 and 23 */
#define L_BALL_FLAT 26  /* a triangle of no area: its first two vertices are two points at one place */
#define L_BALL_FIRST 8  /* its first vertex in the model */

/* the animation: the root at x = the frame's number, the arm 20 to 23 above it, so no two frames 33 apart are alike */
static void
l_files(void)
{
	int i, k;

	l_mesh[0] = l_anim[0] = '\0';
	L_PUT(l_mesh, "MD5Version 10\ncommandline \"\"\nnumJoints 2\nnumMeshes %d\njoints {\n"
			"\"root\" -1 ( 0 0 0 ) ( 0 0 0 )\n\"%s\" 0 ( 0 0 20 ) ( 0 0 0 )\n}\n", l_ball ? 3 : 2, l_ball ? "Head" : "arm");

	for (i = 0; i < 2; i++)
	{
		if (l_fat)
		{
			size_t at = strlen(l_mesh);

			at += (size_t)snprintf(l_mesh + at, sizeof(l_mesh) - at, "mesh {\nshader \"a\"\nnumverts %d\n", l_fat);

			for (k = 0; k < l_fat; k++)
			{
				at += (size_t)snprintf(l_mesh + at, sizeof(l_mesh) - at, "vert %d ( 0 0 ) %d 16\n", k, 16 * (k % 4));
			}

			L_PUT(l_mesh, "numtris 2\ntri 0 0 1 3\ntri 1 1 2 3\nnumweights 64\n");

			for (k = 0; k < 64; k++)
			{
				const float *w = l_weights[i][k / 16];

				L_PUT(l_mesh, "weight %d %d %d ( %g %g %g )\n", k, i, k % 16 == 0, w[0], w[1], w[2]);
			}

			L_PUT(l_mesh, "}\n");
			continue;
		}

		L_PUT(l_mesh, "mesh {\nshader \"a\"\nnumverts 4\n");

		for (k = 0; k < 4; k++)
		{
			L_PUT(l_mesh, "vert %d ( 0 0 ) %d 1\n", k, k);
		}

		L_PUT(l_mesh, "numtris 2\ntri 0 0 1 3\ntri 1 1 2 3\nnumweights 4\n");

		for (k = 0; k < 4; k++)
		{
			L_PUT(l_mesh, "weight %d %d 1 ( %g %g %g )\n", k, i, l_weights[i][k][0], l_weights[i][k][1],
					l_weights[i][k][2]);
		}

		L_PUT(l_mesh, "}\n");
	}

	if (l_ball)
	{
		static const float g = 1.618034f;
		static const float v[12][3] = { { -1, g, 0 }, { 1, g, 0 }, { -1, -g, 0 }, { 1, -g, 0 }, { 0, -1, g },
			{ 0, 1, g }, { 0, -1, -g }, { 0, 1, -g }, { g, 0, -1 }, { g, 0, 1 }, { -g, 0, -1 }, { -g, 0, 1 } };
		static const int t[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
			{ 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 },
			{ 3, 6, 8 }, { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };

		/* beside the ball a flat sheet of four points with a vertex for each side: its sides part (rm_md5_sides) */
		static const float sheet[4][3] = { { 4, 0, 0 }, { 5, 0, 0 }, { 5, 1, 0 }, { 4, 1, 0 } };

		/* two triangles back to back that meet in one point: its normals cancel, and it keeps the skinning's; and a
		   triangle of no area */
		static const float more[9][3] = { { 8, 0, 0 }, { 9, 0, 0 }, { 8, 1, 0 }, { 8, 0, 0 }, { 7, 0, 0 }, { 8, -1, 0 },
			{ -8, 0, 0 }, { -8, 0, 0 }, { -8, 1, 0 } };

		L_PUT(l_mesh, "mesh {\nshader \"a\"\nnumverts %d\n", L_BALL_VERTS);

		/* vertex 27 has two weights, so it is another point than 26, at the same place */
		for (k = 0; k < L_BALL_VERTS; k++)
		{
			L_PUT(l_mesh, "vert %d ( %g %g ) %d %d\n", k, k / 32.0, k / 64.0, k + (k > 27), 1 + (k == 27));
		}

		L_PUT(l_mesh, "numtris %d\n", L_BALL_TRIS);

		for (k = 0; k < 20; k++)
		{
			L_PUT(l_mesh, "tri %d %d %d %d\n", k, t[k][0], t[k][1], t[k][2]);
		}

		L_PUT(l_mesh, "tri 20 12 13 14\ntri 21 12 14 15\ntri 22 16 18 17\ntri 23 16 19 18\n");
		L_PUT(l_mesh, "tri 24 20 21 22\ntri 25 23 25 24\ntri 26 26 27 28\n");
		L_PUT(l_mesh, "numweights %d\n", L_BALL_VERTS + 1);

		for (k = 0; k < L_BALL_VERTS + 1; k++)
		{
			const int at = k - (k > 27);
			const float *p = (at < 12) ? v[at] : (at < 20) ? sheet[at % 4] : more[at - 20];

			L_PUT(l_mesh, "weight %d 1 %s ( %g %g %g )\n", k, ((k == 27) || (k == 28)) ? "0.5" : "1",
				3 * p[0], 3 * p[1], 3 * p[2]);
		}

		L_PUT(l_mesh, "}\n");
	}

	L_PUT(l_anim, "MD5Version 10\ncommandline \"\"\nnumFrames %d\nnumJoints 2\nframeRate 10\n"
			"numAnimatedComponents 2\nhierarchy {\n\"root\" -1 1 0\n\"%s\" 0 4 1\n}\nbounds {\n", L_MD5,
			l_ball ? "Head" : "arm");

	for (i = 0; i < L_MD5; i++)
	{
		L_PUT(l_anim, "( 0 0 0 ) ( 0 0 0 )\n");
	}

	L_PUT(l_anim, "}\nbaseframe {\n( 0 0 0 ) ( 0 0 0 )\n( 0 0 20 ) ( 0 0 0 )\n}\n");

	for (i = 0; i < L_MD5; i++)
	{
		L_PUT(l_anim, "frame %d {\n%d %d\n}\n", i, i, 20 + i % 4);
	}

	/* by the animation's numbers: 220 is MD2 frame 187, and 187 is none's */
	snprintf(l_scale, sizeof(l_scale), "{ \"%s\": { \"3\": 0.5, \"187\": 0.25, \"220\": 0%s }, \"root\": { \"4\": 2, "
			"\"222\": 1.5 } }", l_ball ? "Head" : "arm", l_ball ? ", \"103\": 0.001953125" : "");
}

/* what the files above say of MD2 frame f: its animation frame, the two sizes, and how far the MD2 is from it */
static int
l_want(int f, float *size, float *shift)
{
	const int n = ((f >= 184) && (f <= 198)) ? f + 33 : f;

	size[0] = (n == 4) ? 2 : (n == 222) ? 1.5f : 1;
	size[1] = (n == 3) ? 0.5f : (n == 220) ? 0 : 1;
	shift[0] = (f >= 186) && (f <= 190) ? 9 : 0;
	shift[1] = (f >= 50) && (f < 100) ? -40 : 0;
	shift[2] = (f >= 50) && (f < 100) ? 12 : (f == 3) ? -5 : 0;
	return n;
}

static void
l_vertex(int f, int mesh, int k, float *p)
{
	float size[2], shift[3];
	const int n = l_want(f, size, shift);

	p[0] = n + l_weights[mesh][k][0] * size[mesh] + shift[0];
	p[1] = l_weights[mesh][k][1] * size[mesh] + shift[1];
	p[2] = (mesh ? 20 + n % 4 : 0) + l_weights[mesh][k][2] * size[mesh] + shift[2];
}

/* whether one byte, which says nothing to the loader, is another: of the MD2, the mesh and the animation */
static int l_change[3];

/* the MD2: each frame the two ends of the box of what it should look like */
static struct
{
	dmdl_t h;
	char skin[4][MAX_SKINNAME];
	struct
	{
		float scale[3], translate[3];
		char name[16];
		dtrivertx_t v[2];
	} f[L_MD2];
} l_md2, l_file;    /* the model as it was loaded, and the bytes of its file */

static model_t l_mod;
static cvar_t l_on;

static void
l_open(const char *name, int md2_frames)
{
	int f, i, k, j;

	_Static_assert(offsetof(daliasframe_t, verts) == offsetof(__typeof__(l_md2.f[0]), v), "an MD2 frame");
	ri.FS_LoadFile = l_load;
	ri.FS_FreeFile = l_free;
	l_on.value = 1;
	r_md5 = &l_on;
	l_files();
	l_lines[0] = '\0';
	memset(&l_md2, 0, sizeof(l_md2));
	l_md2.h.num_xyz = 2;
	l_md2.h.num_frames = md2_frames;
	l_md2.h.num_skins = 1;
	l_md2.h.framesize = sizeof(l_md2.f[0]);
	l_md2.h.ofs_skins = offsetof(__typeof__(l_md2), skin);
	l_md2.h.ofs_frames = offsetof(__typeof__(l_md2), f);
	strcpy(l_md2.skin[0], "models/monsters/infantry/skin.pcx");

	if (l_painted)
	{
		l_md2.h.num_skins = 2;
		strcpy(l_md2.skin[1], "models/monsters/infantry/pain.pcx");
	}

	/* the game's own names: two of the tank's four skins are the commander's */
	if (!strcmp(name, "models/monsters/tank/tris.md2"))
	{
		l_md2.h.num_skins = 4;
		strcpy(l_md2.skin[0], "models/monsters/tank/skin.pcx");
		strcpy(l_md2.skin[1], "models/monsters/tank/pain.pcx");
		strcpy(l_md2.skin[2], "models/monsters/tank/../ctank/skin.pcx");
		strcpy(l_md2.skin[3], "models/monsters/tank/../ctank/pain.pcx");
	}

	for (f = 0; f < L_MD2; f++)
	{
		float lo[3] = { 9999, 9999, 9999 }, hi[3] = { -9999, -9999, -9999 }, p[3];

		for (i = 0; i < 2; i++)
		{
			for (k = 0; k < 4; k++)
			{
				l_vertex(f, i, k, p);

				for (j = 0; j < 3; j++)
				{
					lo[j] = fminf(lo[j], p[j]);
					hi[j] = fmaxf(hi[j], p[j]);
				}
			}
		}

		for (j = 0; j < 3; j++)
		{
			l_md2.f[f].scale[j] = (hi[j] - lo[j]) / 200;
			l_md2.f[f].translate[j] = lo[j];
			l_md2.f[f].v[1].v[j] = 200;
		}

		snprintf(l_md2.f[f].name, sizeof(l_md2.f[f].name), "f%d", f);
	}

	l_md2.f[9].name[15] = (char)l_change[0];
	l_mesh[strlen(l_mesh) - 1] = l_change[1] ? ' ' : '\n';
	l_anim[strlen(l_anim) - 1] = l_change[2] ? ' ' : '\n';
	strcpy(l_md2.f[184].name, "attak101");
	strcpy(l_md2.f[198].name, "attak115");
	l_file = l_md2;
	l_md2.f[8].name[15] = 1;    /* a loader may change what it read */
	memset(&l_mod, 0, sizeof(l_mod));
	Q_strlcpy(l_mod.name, name, sizeof(l_mod.name));
	l_mod.type = mod_alias;
	l_mod.extradata = &l_md2;
	RM_MD5_Load(&l_mod, &l_file, (int)sizeof(l_file));
}

static void
l_close(void)
{
	RM_MD5_Free(l_mod.md5);
	l_mod.md5 = NULL;
}

/* every vertex of every MD2 frame: the range's frame, sized by its own number, moved to the MD2's place */
TEST(rm_md5load_frames_sizes_and_shifts)
{
	float pos[8 * 3], nrm[8 * 3], p[3];
	md5_error_t err;
	int f, i, j, bad = 0;

	memset(&err, 0, sizeof(err));
	l_scalefile = l_scale;
	l_noskin = 0;
	l_open("models/monsters/infantry/tris.md2", L_MD2);

	if (!l_mod.md5)
	{
		t_fail(__FILE__, __LINE__, "not loaded: %s", l_lines);
		return;
	}

	for (f = 0; f < L_MD2; f++)
	{
		if ((RM_MD5_Joints(l_mod.md5, f, &err) != MD5_OK) || (RM_MD5_SkinJoints(l_mod.md5, pos, nrm, &err) != MD5_OK))
		{
			t_fail(__FILE__, __LINE__, "frame %d is refused", f);
			break;
		}

		for (i = 0; i < 8; i++)
		{
			l_vertex(f, i / 4, i % 4, p);

			for (j = 0; j < 3; j++)
			{
				if (!(fabsf(pos[3 * i + j] - p[j]) < 1e-3f) && (bad++ < 4))
				{
					t_fail(__FILE__, __LINE__, "frame %d vertex %d axis %d: %g, want %g", f, i, j, pos[3 * i + j], p[j]);
				}
			}
		}
	}

	T_EQ_INT(bad, 0);

	/* a frame the MD2 does not have, though the animation does */
	T_CHECK(RM_MD5_Joints(l_mod.md5, L_MD2, &err) != MD5_OK);
	T_CHECK(RM_MD5_Joints(l_mod.md5, -1, &err) != MD5_OK);
	l_close();
}

/* what the draws and the scene read is the same, skinned or found in the cache, and each MD2 frame has its own place there */
TEST(rm_md5load_cache_holds_the_placed_frames)
{
	const float *pos, *nrm;
	float p[3];
	int f, i, j, pass, bad = 0;

	l_scalefile = l_scale;
	l_noskin = 0;
	l_open("models/monsters/infantry/tris.md2", L_MD2);

	if (!l_mod.md5)
	{
		t_fail(__FILE__, __LINE__, "not loaded: %s", l_lines);
		return;
	}

	for (pass = 0; pass < 2; pass++)
	{
		RM_MD5_View(NULL);

		for (f = 0; f < L_MD2; f++)
		{
			if (!RM_MD5_Frame(l_mod.md5, f, &pos, &nrm))
			{
				t_fail(__FILE__, __LINE__, "frame %d is refused", f);
				break;
			}

			for (i = 0; i < 8; i++)
			{
				l_vertex(f, i / 4, i % 4, p);

				for (j = 0; j < 3; j++)
				{
					if (!(fabsf(pos[3 * i + j] - p[j]) < 1e-3f) && (bad++ < 4))
					{
						t_fail(__FILE__, __LINE__, "pass %d frame %d vertex %d axis %d: %g, want %g", pass, f, i, j,
								pos[3 * i + j], p[j]);
					}
				}
			}
		}
	}

	T_EQ_INT(bad, 0);
	T_EQ_INT((int)s_cache.skinned, L_MD2);
	T_EQ_INT((int)s_cache.reused, L_MD2);
	T_CHECK(!RM_MD5_Frame(l_mod.md5, L_MD2, &pos, &nrm));
	T_CHECK(!RM_MD5_Frame(l_mod.md5, -1, &pos, &nrm));

	/* two MD2 frames of one animation frame, as the launchers have, in two places */
	RM_MD5_Free(l_mod.md5);
	l_mod.md5 = NULL;
	RM_MD5_Load(&l_mod, &l_file, (int)sizeof(l_file));
	T_CHECK(l_mod.md5 != NULL);

	if (l_mod.md5)
	{
		float x;

		l_mod.md5->at[11] = l_mod.md5->at[10];
		l_mod.md5->at[11].shift[0] += 5;
		RM_MD5_View(NULL);
		T_CHECK(RM_MD5_Frame(l_mod.md5, 10, &pos, &nrm));
		x = pos[0];
		T_CHECK(RM_MD5_Frame(l_mod.md5, 11, &pos, &nrm));
		T_CHECK(fabsf(pos[0] - x - 5) < 1e-3f);
	}

	l_close();
}

/* a model past the load's work limit (2^24 weights and triangles times frames) gets its frames and no shift */
TEST(rm_md5load_work_limit)
{
	static const int verts[2] = { 2000, 2600 };
	int i, f, moved;

	l_scalefile = l_scale;
	l_noskin = 0;

	for (i = 0; i < 2; i++)
	{
		l_fat = verts[i];
		l_open("models/monsters/infantry/tris.md2", L_MD2);
		l_fat = 0;

		if (!l_mod.md5)
		{
			t_fail(__FILE__, __LINE__, "not loaded: %s", l_lines);
			return;
		}

		for (f = 0, moved = 0; f < L_MD2; f++)
		{
			moved += l_mod.md5->at[f].shift[0] || l_mod.md5->at[f].shift[1] || l_mod.md5->at[f].shift[2];
		}

		T_CHECK(i ? (moved == 0) : (moved > 50));
		T_EQ_INT(l_mod.md5->at[187].frame, 220);
		l_close();
	}
}

static int
l_count(const char *word)
{
	const char *p;
	int n = 0;

	for (p = l_lines; (p = strstr(p, word)); p++)
	{
		n++;
	}

	return n;
}

/* an import without the md5scale: one line, once, and only for a model that is drawn from its MD5 */
TEST(rm_md5load_old_import_line)
{
	s_toldscale = 0;
	l_scalefile = NULL;

	/* refused by the skin, then by the frames: the one line that says so, and the other is still to come */
	l_noskin = 1;
	l_open("models/monsters/infantry/tris.md2", L_MD2);
	T_CHECK(l_mod.md5 == NULL);
	T_EQ_INT(l_count("drawn as MD2"), 1);
	T_EQ_INT(l_count("\n"), 1);

	l_noskin = 0;
	l_open("models/monsters/infantry/tris.md2", L_MD5 + 1);
	T_CHECK(l_mod.md5 == NULL);
	T_EQ_INT(l_count("drawn as MD2"), 1);
	T_EQ_INT(l_count("\n"), 1);

	/* a model the re-release has no md5scale for: nothing is missing */
	l_open("models/monsters/soldier/tris.md2", L_MD2);
	T_CHECK(l_mod.md5 != NULL);
	T_EQ_INT(l_count("\n"), 1);
	l_close();

	/* accepted: the model, then the line */
	l_open("models/monsters/infantry/tris.md2", L_MD2);
	T_CHECK(l_mod.md5 != NULL);
	T_EQ_INT(l_count("MD5 loaded"), 1);
	T_EQ_INT(l_count("run import_md5 again"), 1);
	T_EQ_INT(l_count("\n"), 2);
	l_close();

	/* the next one of the nine says nothing more */
	l_open("models/monsters/tank/tris.md2", L_MD2);
	T_CHECK(l_mod.md5 != NULL);
	T_EQ_INT(l_count("MD5 loaded"), 1);
	T_EQ_INT(l_count("\n"), 1);
	l_close();

	/* with the file there is nothing to say, and a broken one keeps the MD2 */
	s_toldscale = 0;
	l_scalefile = l_scale;
	l_open("models/monsters/infantry/tris.md2", L_MD2);
	T_CHECK(l_mod.md5 != NULL);
	T_EQ_INT(l_count("\n"), 1);
	l_close();

	l_scalefile = "{ \"leg\": { } }";
	l_open("models/monsters/infantry/tris.md2", L_MD2);
	T_CHECK(l_mod.md5 == NULL);
	T_EQ_INT(l_count("tris.md5scale: no joint 'leg'"), 1);
	T_EQ_INT(l_count("\n"), 1);
	T_EQ_INT(s_toldscale, 0);
}

#define L_INF "models/monsters/infantry/"

/* no list has a file, as for every other test here */
static void
l_unknown(void)
{
	l_painted = NULL;
	l_change[0] = l_change[1] = l_change[2] = 0;
	l_retexturing.value = 0;
	memset(l_stock, 0, sizeof(l_stock));
	memset(l_rerelease, 0, sizeof(l_rerelease));
	memset(l_images, 0, sizeof(l_images));
}

/*
 * Whose model is drawn (FIX575). An MD2 of the original game or a pack is
 * drawn from the re-release's MD5, and any MD2 from an MD5 that is not the
 * re-release's. Every other MD2 is drawn itself, with the one line that
 * says why: its frames, its skin and its size are the game's, and one byte
 * is not. The MD2 is the file's bytes, not the model that was made of them.
 */
TEST(rm_md5load_own_models_are_drawn)
{
	static const char infantry[] = "models/monsters/infantry/tris.md2", soldier[] = "models/monsters/soldier/tris.md2";
	static const struct
	{
		const char *what, *model;
		int md2, mesh, anim;    /* the byte of each that somebody changed, 0 for none */
		int drawn;
	} c[] = {
		{ "the game's", infantry, 0, 0, 0, 1 },
		{ "the game's, asked for in capitals", "models/monsters/INFANTRY/tris.md2", 0, 0, 0, 1 },
		{ "a mod's MD2", infantry, 1, 0, 0, 0 },
		{ "a mod's MD2 with an md5 folder of its own", infantry, 1, 1, 1, 1 },
		{ "a mod's MD2 with a mesh of its own", infantry, 1, 1, 0, 1 },
		{ "a mod's MD2 with an animation of its own", infantry, 1, 0, 1, 1 },
		{ "the game's MD2 with a mod's md5 folder", infantry, 0, 1, 1, 1 },
		{ "the game's MD2 under another model's name", soldier, 0, 0, 0, 0 }
	};
	size_t i;

	s_toldscale = 1;
	l_scalefile = NULL;
	l_noskin = 0;

	for (i = 0; i < sizeof(c) / sizeof(c[0]); i++)
	{
		/* the files once, for the lists, then with their changes */
		l_change[0] = l_change[1] = l_change[2] = 0;
		memset(l_stock, 0, sizeof(l_stock));
		memset(l_rerelease, 0, sizeof(l_rerelease));
		l_images[0] = (rm_md5_file_t) { L_INF "md5/skin.png", 3, rm_md5_sum(RM_MD5_SUM, "png", 3) };
		l_images[1] = (rm_md5_file_t) { "models/monsters/soldier/md5/skin.png", 3, l_images[0].sum };
		l_open(infantry, L_MD2);
		l_close();
		l_stock[0].model = infantry;
		l_stock[0].size = sizeof(l_file);
		l_stock[0].sum = rm_md5_sum(RM_MD5_SUM, &l_file, sizeof(l_file));
		l_rerelease[0].model = infantry;
		l_rerelease[1].model = soldier;
		l_rerelease[0].size = l_rerelease[1].size = (long)(strlen(l_mesh) + strlen(l_anim));
		l_rerelease[0].sum = l_rerelease[1].sum =
			rm_md5_sum(rm_md5_sum(RM_MD5_SUM, l_mesh, (long)strlen(l_mesh)), l_anim, (long)strlen(l_anim));
		l_change[0] = c[i].md2;
		l_change[1] = c[i].mesh;
		l_change[2] = c[i].anim;
		l_open(c[i].model, L_MD2);

		if ((l_mod.md5 != NULL) != c[i].drawn)
		{
			t_fail(__FILE__, __LINE__, "%s: %s", c[i].what, l_lines);
		}

		T_EQ_INT(l_count("\n"), 1);
		T_EQ_INT(l_count("MD5 loaded"), c[i].drawn);
		T_EQ_INT(l_count(": drawn as MD2: not a model of the original game"), !c[i].drawn);
		l_close();
	}

	l_unknown();
}

/* the lists say that all files are the game's and the re-release's: the infantry's, two skins and their two images */
static void
l_known(void)
{
	static const char *const images[] = { L_INF "skin.pcx", L_INF "pain.pcx", L_INF "md5/skin.png", L_INF "md5/pain.png", L_INF "md5/skin.tga" };
	int i;

	l_change[0] = l_change[1] = l_change[2] = 0;
	l_retexturing.value = 0;
	l_open(L_INF "tris.md2", L_MD2);
	l_close();
	l_stock[0] = (rm_md5_file_t) { L_INF "tris.md2", sizeof(l_file), rm_md5_sum(RM_MD5_SUM, &l_file, sizeof(l_file)) };
	l_rerelease[0] = (rm_md5_file_t) { L_INF "tris.md2", (long)(strlen(l_mesh) + strlen(l_anim)),
		rm_md5_sum(rm_md5_sum(RM_MD5_SUM, l_mesh, (long)strlen(l_mesh)), l_anim, (long)strlen(l_anim)) };

	for (i = 0; i < 5; i++)
	{
		l_images[i] = (rm_md5_file_t) { images[i], 4, rm_md5_sum(RM_MD5_SUM, "game", 4) };
	}
}

/*
 * Whose paint is drawn (FIX577). A skin that is not the game's, any one
 * that the game's MD2 names, keeps that MD2, as long as the MD5 beside it
 * is the re-release's, its images too: paint of somebody's own there is
 * what they want to see. A .tga or .jpg in a skin's place counts where
 * r_retexturing draws it. A .png does not: upscale_textures writes those.
 */
TEST(rm_md5load_own_paint_is_drawn)
{
	static const struct
	{
		const char *what;
		int md2, mesh, retexturing;
		const char *said;   /* NULL: drawn from the MD5 */
		l_file_t f[8];      /* beside the game's four, or in the place of one of them: the last of a name counts */
	} c[] = {
		{ "the game's", 0, 0, 1, NULL, { { NULL, NULL } } },
		{ "no skin file at all", 0, 0, 1, NULL, { { L_INF "skin.pcx", NULL }, { L_INF "pain.pcx", NULL } } },
		{ "a repaint", 0, 0, 0, "MD5 is the re-release's: " L_INF "skin.pcx\n", { { L_INF "skin.pcx", "mine" } } },
		{ "a repaint of another size", 0, 0, 0, "MD5 is the re-release's: " L_INF "skin.pcx\n", { { L_INF "skin.pcx", "games" } } },
		{ "a repaint of the second skin", 0, 0, 0, "MD5 is the re-release's: " L_INF "pain.pcx\n", { { L_INF "pain.pcx", "mine" } } },
		{ "a repaint, and a mesh", 0, 1, 0, NULL, { { L_INF "skin.pcx", "mine" } } },
		{ "a repaint, and one of the MD5", 0, 0, 0, NULL, { { L_INF "skin.pcx", "mine" }, { L_INF "md5/skin.png", "mine" } } },
		{ "a repaint of the MD5", 0, 0, 0, NULL, { { L_INF "md5/skin.png", "mine" } } },
		{ "a .tga that is not drawn", 0, 0, 0, NULL, { { L_INF "skin.tga", "mine" } } },
		{ "a .tga", 0, 0, 1, "MD5 is the re-release's: " L_INF "skin.pcx\n", { { L_INF "skin.tga", "mine" } } },
		{ "a .tga over the player's .png", 0, 0, 1, "MD5 is the re-release's", { { L_INF "skin.tga", "mine" }, { L_INF "skin.png", "2x" } } },
		{ "a .jpg of the second skin", 0, 0, 1, "MD5 is the re-release's: " L_INF "pain.pcx\n", { { L_INF "pain.jpg", "mine" } } },
		{ "a .jpg under the player's .png", 0, 0, 1, NULL, { { L_INF "skin.jpg", "mine" }, { L_INF "skin.png", "2x" } } },
		{ "the player's .png", 0, 0, 1, NULL, { { L_INF "skin.png", "2x" }, { L_INF "pain.png", "2x" } } },
		{ "a repaint and the player's .png of it", 0, 0, 1, "MD5 is the re-release's", { { L_INF "skin.pcx", "mine" }, { L_INF "skin.png", "2x" } } },
		{ "an MD2", 1, 0, 1, "not a model of the original game", { { NULL, NULL } } },
		{ "an MD2 and its skin", 1, 0, 1, "not a model of the original game", { { L_INF "skin.pcx", "mine" } } },
		{ "an MD2 and a repaint of the MD5", 1, 0, 0, NULL, { { L_INF "md5/skin.png", "mine" } } },
		{ "an MD2 and one of the MD5's second image", 1, 0, 0, NULL, { { L_INF "md5/pain.png", "mine" } } },
		{ "an MD2, and the re-release has a .tga", 1, 0, 1, "not a model of the original game", { { L_INF "md5/skin.png", NULL }, { L_INF "md5/skin.tga", "game" } } },
		{ "an MD2 and a .tga over the MD5's", 1, 0, 1, NULL, { { L_INF "md5/skin.tga", "mine" } } },
		{ "an MD2 and a .tga that is not drawn", 1, 0, 0, "not a model of the original game", { { L_INF "md5/skin.tga", "mine" } } }
	};
	l_file_t files[13];
	size_t i;
	int k;

	s_toldscale = 1;
	l_scalefile = NULL;
	l_noskin = 0;

	for (i = 0; i < sizeof(c) / sizeof(c[0]); i++)
	{
		memset(files, 0, sizeof(files));
		files[0] = (l_file_t) { L_INF "skin.pcx", "game" };
		files[1] = (l_file_t) { L_INF "pain.pcx", "game" };
		files[2] = (l_file_t) { L_INF "md5/skin.png", "game" };
		files[3] = (l_file_t) { L_INF "md5/pain.png", "game" };

		for (k = 0; c[i].f[k].name; k++)
		{
			files[4 + k] = c[i].f[k];
		}

		l_painted = files;
		l_known();
		l_change[0] = c[i].md2;
		l_change[1] = c[i].mesh;
		l_retexturing.value = c[i].retexturing;
		l_open(L_INF "tris.md2", L_MD2);

		if (((l_mod.md5 != NULL) != !c[i].said) || !strstr(l_lines, c[i].said ? c[i].said : "MD5 loaded"))
		{
			t_fail(__FILE__, __LINE__, "%s: %s", c[i].what, l_lines);
		}

		T_EQ_INT(l_count("\n"), 1);
		l_close();
	}

	l_unknown();
}

/* a name as a map or a mod may spell it is the model that the filesystem finds under it, for each of the lists (FIX577) */
TEST(rm_md5load_names_as_the_filesystem_finds_them)
{
	static const char *const names[] = {
		"./" L_INF "tris.md2", "/" L_INF "tris.md2", "models//monsters/./infantry//tris.md2", ".//models/monsters/infantry/./tris.md2"
	};
	static l_file_t files[] = {
		{ L_INF "skin.pcx", "game" }, { L_INF "pain.pcx", "game" }, { L_INF "md5/skin.png", "game" },
		{ L_INF "md5/pain.png", "game" }, { NULL, NULL }
	};
	size_t i;
	int k;

	s_toldscale = 1;
	l_scalefile = NULL;
	l_noskin = 0;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		/* the game's, a mod's MD2, a mod's skin */
		for (k = 0; k < 3; k++)
		{
			files[0].text = "game";
			l_painted = files;
			l_known();
			l_change[0] = k == 1;
			files[0].text = (k == 2) ? "mine" : "game";
			s_toldscale = 0;
			l_open(names[i], L_MD2);

			if ((l_mod.md5 != NULL) != !k)
			{
				t_fail(__FILE__, __LINE__, "%s, %d: %s", names[i], k, l_lines);
			}

			/* the frames that have another number in the MD5 go by the name too, and the line on a missing md5scale */
			if (l_mod.md5)
			{
				T_EQ_INT(l_mod.md5->at[187].frame, 220);
			}

			T_EQ_INT(l_count("run import_md5 again"), !k);
			T_EQ_INT(l_count(names[i]), k ? 1 : 2);
			T_EQ_INT(l_count("\n"), k ? 1 : 2);
			l_close();
		}
	}

	l_unknown();
}

#define L_TANK "models/monsters/tank/md5/"

/* the tank's MD5, loaded with these images in its md5 directory, and the image each of its MD2's four skins got */
static void
l_tank(const char *const *files, const char *skin, const char *pain, const char *cskin, const char *cpain)
{
	l_skinfiles = files;
	l_scalefile = NULL;
	s_toldscale = 1;
	l_open("models/monsters/tank/tris.md2", L_MD2);
	l_skinfiles = NULL;

	if (!l_mod.md5)
	{
		t_fail(__FILE__, __LINE__, "not loaded: %s", l_lines);
		return;
	}

	T_EQ_INT(l_mod.md5->num_skins, 4);
	T_EQ_STR(l_mod.md5->skinnames[0], skin);
	T_EQ_STR(l_mod.md5->skinnames[1], pain);
	T_EQ_STR(l_mod.md5->skinnames[2], cskin);
	T_EQ_STR(l_mod.md5->skinnames[3], cpain);
	l_close();
}

/* the tank commander is the tank's skins 2 and 3 (FIX566): the re-release's cskin and cpain, else the tank's own images */
TEST(rm_md5load_tank_commander_skins)
{
	static const char *const all[] = { L_TANK "skin.png", L_TANK "pain.png", L_TANK "cskin.png", L_TANK "cpain.png", NULL };
	static const char *const tga[] = { L_TANK "skin.png", L_TANK "pain.png", L_TANK "cskin.tga", L_TANK "cpain.tga", NULL };
	static const char *const one[] = { L_TANK "skin.png", L_TANK "pain.png", L_TANK "cskin.png", NULL };
	static const char *const none[] = { L_TANK "skin.png", L_TANK "pain.png", NULL };
	static const char *const nopain[] = { L_TANK "skin.png", NULL };

	l_tank(all, L_TANK "skin.png", L_TANK "pain.png", L_TANK "cskin.png", L_TANK "cpain.png");
	l_tank(tga, L_TANK "skin.png", L_TANK "pain.png", L_TANK "cskin.tga", L_TANK "cpain.tga");

	/* one is missing, both are: the image it had before; without that too, none, and RM_MD5_Skin takes the first */
	l_tank(one, L_TANK "skin.png", L_TANK "pain.png", L_TANK "cskin.png", L_TANK "pain.png");
	l_tank(none, L_TANK "skin.png", L_TANK "pain.png", L_TANK "skin.png", L_TANK "pain.png");
	l_tank(nopain, L_TANK "skin.png", "", L_TANK "skin.png", "");
}

/*
 * Of a round model: the sheet's face is not cut, and a frame that folds
 * the head away, to nothing or to next to nothing, has the file's places
 * and normals there.
 */
static void
l_round_frames(struct rm_md5_s *md5)
{
	static float file[6 * (8 + L_BALL_VERTS)];
	static unsigned char fold[RM_ALIAS_MAX_VERTS], flat[RM_ALIAS_MAX_VERTS];

	const rm_md5_round_t *r = &md5->round;
	const long nfile = r->nfile;
	const float *tie = file + 3 * (nfile + L_BALL_FIRST + L_BALL_TIE);
	const float *pos, *nrm;
	float scale[2] = { 1, 0 };
	long i, n = 0;
	int l, k, f;

	/* the sheet beside the ball: its sides have parted for the light, and are one point still for the cut, which
	   finds four triangles at the side across it and leaves it whole; cut by the parted sides it would come apart */
	T_CHECK((md5->fsame[L_BALL_FIRST + 16] == L_BALL_FIRST + 16) && (r->pt[L_BALL_FIRST + 16] == L_BALL_FIRST + 12));

	for (i = 0; i < r->level[0].nout - r->level[0].nin; i++)
	{
		const unsigned short *q = r->level[0].mid[i];

		T_CHECK((q[0] < L_BALL_FIRST + 12) || (q[1] < L_BALL_FIRST + 12));
	}

	/*
	 * A frame with a whole head. The point where the two triangles meet back to back has no normal of its own, and
	 * keeps the one that the skinning gave its first vertex. The triangle of no area has no side that is cut: a side
	 * is cut between two triangles that each have a normal.
	 */
	T_REQUIRE((RM_MD5_Joints(md5, 1, NULL) == MD5_OK) && (RM_MD5_SkinJoints(md5, file, file + 3 * nfile, NULL) == MD5_OK));
	T_CHECK((tie[0] != 0) || (tie[1] != 0) || (tie[2] != 0));
	T_CHECK(r->same[L_BALL_FIRST + L_BALL_TIE + 3] == L_BALL_FIRST + L_BALL_TIE);
	T_CHECK(r->pt[L_BALL_FIRST + L_BALL_FLAT + 1] == L_BALL_FIRST + L_BALL_FLAT + 1);
	RM_MD5_View(NULL);
	T_REQUIRE(RM_MD5_Frame(md5, 1, &pos, &nrm));
	T_EQ_MEM(nrm + 3 * (L_BALL_FIRST + L_BALL_TIE), tie, 3 * sizeof(float));
	T_EQ_MEM(nrm + 3 * (L_BALL_FIRST + L_BALL_TIE + 3), tie, 3 * sizeof(float));
	T_CHECK(!memcmp(pos + 3 * (L_BALL_FIRST + L_BALL_FLAT), pos + 3 * (L_BALL_FIRST + L_BALL_FLAT + 1), 3 * sizeof(float)));
	memset(flat, 0, sizeof(flat));
	flat[L_BALL_FIRST + L_BALL_FLAT] = flat[L_BALL_FIRST + L_BALL_FLAT + 1] = flat[L_BALL_FIRST + L_BALL_FLAT + 2] = 1;

	for (l = 0; l < RM_MD5_ROUND_LEVELS; l++)
	{
		for (i = r->level[l].nin; i < r->level[l].nout; i++)
		{
			const unsigned short *q = r->level[l].mid[i - r->level[l].nin];

			flat[i] = flat[q[0]] && flat[q[1]];
			n += flat[i];
		}
	}

	T_CHECK(n == 0);
	T_CHECK(rm_md5_round_fold(r, scale, fold) >= L_BALL_VERTS);

	/* MD2 frame 187 is the animation's 220, where the head has no size, and in frame 103 it has none to speak of */
	for (f = 0; f < 2; f++)
	{
		const int frame = f ? 103 : 187;

		T_REQUIRE((RM_MD5_Joints(md5, frame, NULL) == MD5_OK) &&
			(RM_MD5_SkinJoints(md5, file, file + 3 * nfile, NULL) == MD5_OK));
		rm_md5_point_normals(nfile, file, md5->fidx, md5->nfidx, md5->fsame, s_sum, file + 3 * nfile);
		RM_MD5_View(NULL);
		T_REQUIRE(RM_MD5_Frame(md5, frame, &pos, &nrm));

		for (i = 0; i < nfile; i++)
		{
			if (fold[i])
			{
				T_REQUIRE(!memcmp(pos + 3 * i, file + 3 * i, 3 * sizeof(float)));
				T_REQUIRE(!memcmp(nrm + 3 * i, file + 3 * (nfile + i), 3 * sizeof(float)));
			}
		}

		for (l = 0, n = 0; l < RM_MD5_ROUND_LEVELS; l++)
		{
			for (i = r->level[l].nin; i < r->level[l].nout; i++)
			{
				const unsigned short *q = r->level[l].mid[i - r->level[l].nin];

				for (k = 0; fold[i] && (k < 3); k++)
				{
					T_REQUIRE(pos[3 * i + k] == 0.5f * (pos[3 * q[0] + k] + pos[3 * q[1] + k]));
					T_REQUIRE(nrm[3 * i + k] == 0.5f * (nrm[3 * q[0] + k] + nrm[3 * q[1] + k]));
				}

				n += fold[i];
			}
		}

		T_CHECK(n > 100);
	}
}

/*
 * r_md5_round (TASK438): the game's own infantry alone is made round, and
 * only at a value of 1 or more. At every other value, and for every other
 * model, a mod's shape or paint included, the frames are the file's to
 * the byte. Round, the ray-traced scene is given the triangles and the
 * places that the raster draws.
 */
TEST(rm_md5load_round_is_the_games_infantry_when_on)
{
	static const char infantry[] = "models/monsters/infantry/tris.md2", soldier[] = "models/monsters/soldier/tris.md2";
	static const struct
	{
		const char *what, *value, *model;
		int md2, mesh;          /* the byte of each that somebody changed, 0 for none */
		int paint;              /* 1: the MD5's image is somebody's own; 2: the MD2's skin is */
		int round;              /* 1: round; 0: the file's shape; -1: the MD2 */
	} c[] = {
		{ "off", "0", infantry, 0, 0, 0, 0 },
		{ "on", "1", infantry, 0, 0, 0, 1 },
		{ "below zero", "-1", infantry, 0, 0, 0, 0 },
		{ "a half", "0.5", infantry, 0, 0, 0, 0 },
		{ "a large value", "1e9", infantry, 0, 0, 0, 1 },
		{ "no number", "nan", infantry, 0, 0, 0, 0 },
		{ "infinity", "inf", infantry, 0, 0, 0, 1 },
		{ "on, another monster", "1", soldier, 0, 0, 0, 0 },
		{ "on, the game's MD2 with a mod's shape", "1", infantry, 0, 1, 0, 0 },
		{ "on, a changed MD2 alone", "1", infantry, 1, 0, 0, -1 },
		{ "on, a mod's MD2 with a mod's shape", "1", infantry, 1, 1, 0, 0 },
		{ "on, somebody's own image in the MD5's directory", "1", infantry, 0, 0, 1, 0 },
		{ "on, somebody's own skin of the MD2", "1", infantry, 0, 0, 2, -1 },
		{ "off, somebody's own image in the MD5's directory", "0", infantry, 0, 0, 1, 0 }
	};
	static const l_file_t mine[] = { { "models/monsters/infantry/skin.pcx", "mine" },
		{ "models/monsters/infantry/md5/skin.png", "png" }, { NULL, NULL } };
	static rm_md5_at_t at[L_MD2];
	unsigned long work = 0;
	static float file[2][6 * (8 + L_BALL_VERTS)], scene[RM_ALIAS_MAX_VERTS][4];
	static rm_avert_t out[RM_ALIAS_MAX_VERTS];
	static unsigned short idx[RM_ALIAS_MAX_INDICES];
	static const float light[3] = { 1, 1, 1 };
	static byte table[256];
	static cvar_t round, lerp;
	const long nfile = 8 + L_BALL_VERTS;
	size_t i;
	int f;

	s_toldscale = 1;
	l_scalefile = l_scale;  /* frame 103 has a head of no size to speak of, and MD2 frame 187 one of none */
	T_CHECK(0.001953125f < RM_MD5_ROUND_FOLD);   /* small, and its triangles still have normals */
	l_noskin = 0;
	l_ball = 1;
	r_md5_round = &round;
	r_lerpmodels = &lerp;

	for (i = 0; i < sizeof(c) / sizeof(c[0]); i++)
	{
		const float *pos, *nrm;
		struct rm_md5_s *md5;

		/* the files once, for the lists, then with their changes */
		l_unknown();
		round.value = 0;
		l_painted = (c[i].paint == 2) ? mine : NULL;   /* which gives the MD2 its second skin name, as the game's has */
		l_images[0] = (rm_md5_file_t) { L_INF "md5/skin.png", 3, rm_md5_sum(RM_MD5_SUM, "png", 3) };
		l_images[1] = (rm_md5_file_t) { "models/monsters/soldier/md5/skin.png", 3, l_images[0].sum };
		l_open(infantry, L_MD2);
		l_close();
		l_stock[0].model = infantry;
		l_stock[1].model = soldier;
		l_stock[0].size = l_stock[1].size = sizeof(l_file);
		l_stock[0].sum = l_stock[1].sum = rm_md5_sum(RM_MD5_SUM, &l_file, sizeof(l_file));
		l_rerelease[0].model = infantry;
		l_rerelease[1].model = soldier;
		l_rerelease[0].size = l_rerelease[1].size = (long)(strlen(l_mesh) + strlen(l_anim));
		l_rerelease[0].sum = l_rerelease[1].sum =
			rm_md5_sum(rm_md5_sum(RM_MD5_SUM, l_mesh, (long)strlen(l_mesh)), l_anim, (long)strlen(l_anim));
		l_change[0] = c[i].md2;
		l_change[1] = c[i].mesh;
		round.value = (float)atof(c[i].value);

		/* the image there is not the one of the list; the MD2's skin is a file that the list does not have */
		l_images[0].sum += (c[i].paint == 1);
		l_open(c[i].model, L_MD2);
		l_painted = NULL;
		md5 = l_mod.md5;

		if (c[i].round < 0)
		{
			/* the MD2, as with the setting off (FIX577) */
			T_CHECK(!md5);
			T_EQ_INT(l_count("r_md5_round: "), 0);
			l_close();
			continue;
		}

		if (!md5)
		{
			t_fail(__FILE__, __LINE__, "%s: not loaded: %s", c[i].what, l_lines);
			continue;
		}

		/* it stands where the file's shape stands, and a frame of the round shape is more work than one of the file's */
		if (i == 0)
		{
			T_EQ_INT(md5->num_at, L_MD2);
			memcpy(at, md5->at, sizeof(at));
			work = md5->work;
		}
		else if ((c[i].model == infantry) && !c[i].md2)
		{
			T_EQ_INT(md5->num_at, L_MD2);
			T_EQ_MEM(md5->at, at, sizeof(at));
			/* the ball's round shape: its vertices, its triangles twice, and the neighbours that the passes read, the
			   first cut's five times (four moves before it and the cut) and the second cut's once */
			if (c[i].round)
			{
				const rm_md5_round_level_t *lv = md5->round.level;
				const unsigned long near0 = lv[0].first[lv[0].nfit], near1 = lv[1].first[lv[1].nfit];

				T_CHECK((near0 > 0) && (near1 > 0));
				T_EQ_INT((long)md5->work, (long)(work + (unsigned long)md5->nverts +
					2 * (unsigned long)(md5->nindices / 3) + 5 * near0 + near1));
			}
			else
			{
				T_CHECK(md5->work == work);
			}
		}

		if ((md5->round.nverts != 0) != c[i].round)
		{
			t_fail(__FILE__, __LINE__, "%s: round %ld, wanted %d: %s", c[i].what, md5->round.nverts, c[i].round, l_lines);
		}

		T_EQ_INT(l_count("r_md5_round: "), c[i].round);
		T_EQ_INT(md5->nfile, nfile);
		T_CHECK(c[i].round ? (md5->nverts > nfile) : (md5->nverts == nfile));
		T_CHECK(c[i].round ? (md5->nindices > 3 * (4 + L_BALL_TRIS)) : (md5->nindices == 3 * (4 + L_BALL_TRIS)));
		RM_MD5_View(NULL);

		for (f = 0; f < 2; f++)
		{
			T_REQUIRE(RM_MD5_Frame(md5, 3 + 100 * f, &pos, &nrm));

			/* the first case is the file's shape; every case that is not round has its bytes */
			if (i == 0)
			{
				T_REQUIRE((RM_MD5_Joints(md5, 3 + 100 * f, NULL) == MD5_OK) &&
					(RM_MD5_SkinJoints(md5, file[f], file[f] + 3 * nfile, NULL) == MD5_OK));
				T_EQ_MEM(pos, file[f], (size_t)nfile * 3 * sizeof(float));
				T_CHECK(nrm == pos + 3 * nfile);

				/* the normals as the load left them for the file's shape: one a point */
				memcpy(file[f] + 3 * nfile, nrm, (size_t)nfile * 3 * sizeof(float));
			}

			/* the other monster has no md5scale here, and a changed byte of the mesh is another model: those have the
			   places that the skinning gives them, and the infantry as the file has it also has the first case's normals */
			if (!c[i].round)
			{
				static float own[6 * (8 + L_BALL_VERTS)];

				T_REQUIRE((RM_MD5_Joints(md5, 3 + 100 * f, NULL) == MD5_OK) &&
					(RM_MD5_SkinJoints(md5, own, own + 3 * nfile, NULL) == MD5_OK));
				T_EQ_MEM(pos, own, (size_t)nfile * 3 * sizeof(float));
				T_CHECK(nrm == pos + 3 * nfile);

				if ((c[i].model == infantry) && !c[i].mesh)
				{
					T_EQ_MEM(pos, file[f], (size_t)nfile * 6 * sizeof(float));
				}
			}
		}

		if (c[i].round)
		{
			const unsigned short *tris;
			rm_md5_factors_t fac;
			rmb_rt_lerp_t l;
			entity_t e;
			float mins[3] = { 0, 0, 0 }, maxs[3] = { 0, 0, 0 };
			long nv, nt, ni, k, got;

			memset(&e, 0, sizeof(e));
			memset(&l, 0, sizeof(l));
			e.model = &l_mod;
			e.frame = 3;
			e.oldframe = 103;
			e.backlerp = 0.25f;
			tris = RM_MD5_Triangles(md5, &nv, &nt);
			T_EQ_INT(nv, md5->nverts);
			T_EQ_INT(3 * nt, md5->nindices);
			l_scene = scene;
			T_CHECK(RM_MD5_Scene(&e, md5, 1, &l, mins, maxs));
			l_scene = NULL;
			T_EQ_INT(l_scene_nv, nv);
			T_EQ_INT(l_scene_ntris, nt);
			RM_MD5_Factors(e.flags, e.frame, e.oldframe, e.origin, e.oldorigin, e.angles, e.backlerp, L_MD2, &fac);
			got = RM_MD5_Emit(md5, &fac, 0, 0, light, 0, table, table, 255, out, RM_ALIAS_MAX_VERTS, idx,
					RM_ALIAS_MAX_INDICES, &ni);
			T_EQ_INT(got, nv);
			T_EQ_INT(ni, 3 * nt);
			T_EQ_MEM(idx, tris, (size_t)ni * sizeof(idx[0]));

			for (k = 0; k < nv; k++)
			{
				const float *n;

				T_REQUIRE(!memcmp(scene[k], out[k].pos, 3 * sizeof(float)));

				/* a normal of its own for every vertex, the new ones too */
				T_REQUIRE(RM_MD5_Frame(md5, 3, &pos, &nrm));
				n = nrm + 3 * k;
				T_REQUIRE(fabsf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] - 1.0f) < 0.001f);
			}

			for (k = 0; k < ni; k++)
			{
				T_REQUIRE(idx[k] < nv);
			}

			l_round_frames(md5);
		}

		l_close();
	}

	l_ball = 0;
	r_md5_round = NULL;
	r_lerpmodels = NULL;
	l_unknown();
}

#define L_INF "models/monsters/infantry/md5/"

/*
 * the glow pictures (TASK424) are looked for once, at the load or at the first registration with r_md5_glow above 0: a model
 * that "measure speed" loaded, which draws with 0, has them on the next map
 */
TEST(rm_md5load_glows_after_the_switch_was_off)
{
	static const char *const files[] = { L_INF "skin.png", L_INF "skin_glow.png", NULL };
	static const float off[] = { 0, -1, NAN };
	static cvar_t glow;
	size_t i;

	r_md5_glow = &glow;
	l_skinfiles = files;
	l_scalefile = NULL;
	s_toldscale = 1;
	l_image.texnum = 1;
	l_image.width = l_image.height = 64;

	for (i = 0; i < sizeof(off) / sizeof(off[0]); i++)
	{
		glow.value = off[i];
		l_open("models/monsters/infantry/tris.md2", L_MD2);

		if (!l_mod.md5)
		{
			t_fail(__FILE__, __LINE__, "not loaded: %s", l_lines);
			break;
		}

		RM_MD5_Register(&l_mod);
		T_EQ_INT(RM_MD5_HasGlow(l_mod.md5), 0);
		glow.value = 1;
		RM_MD5_Register(&l_mod);
		T_EQ_INT(RM_MD5_HasGlow(l_mod.md5), 1);

		/* off again keeps what is loaded, so on again needs no load */
		glow.value = 0;
		RM_MD5_Register(&l_mod);
		T_EQ_INT(RM_MD5_HasGlow(l_mod.md5), 1);
		T_CHECK(strstr(l_lines, "no glow") == NULL);
		l_close();
	}

	/* on at the load; and a skin without a picture says so once, not at every map */
	glow.value = 1;
	l_open("models/monsters/infantry/tris.md2", L_MD2);
	T_EQ_INT(l_mod.md5 ? RM_MD5_HasGlow(l_mod.md5) : -1, 1);
	l_close();
	l_skinfiles = NULL;
	l_open("models/monsters/infantry/tris.md2", L_MD2);

	if (l_mod.md5)
	{
		T_CHECK(strstr(l_lines, "no glow: no glow picture") != NULL);
		l_lines[0] = '\0';
		RM_MD5_Register(&l_mod);
		T_EQ_INT(RM_MD5_HasGlow(l_mod.md5), 0);
		T_EQ_STR(l_lines, "");
	}

	l_close();
	memset(&l_image, 0, sizeof(l_image));
	r_md5_glow = NULL;
}
