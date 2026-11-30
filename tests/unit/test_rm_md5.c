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
 * The pure part of ref_metal's MD5 models (TASK270),
 * src/client/refresh/metal/rm_md5pure.c: the file and skin names, the
 * decision to draw the MD5 or the MD2, the frame map, the index and
 * texture coordinate lists, the nearest light normal and the lerp. The
 * models are built in memory; no game data is used.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_md5.h"

#define T_NAME 64

/* A model of n meshes, each of nv vertices and nt triangles (0, 1, 2 repeated); free with t_model_free. */
static void
t_model(md5_model_t *m, int n, int nv, int nt)
{
	int i, k;

	memset(m, 0, sizeof(*m));
	m->num_meshes = n;
	m->meshes = calloc((size_t)(n ? n : 1), sizeof(md5_mesh_t));

	for (i = 0; i < n; i++)
	{
		md5_mesh_t *me = &m->meshes[i];

		me->num_verts = nv;
		me->verts = calloc((size_t)(nv ? nv : 1), sizeof(md5_vert_t));
		me->num_tris = nt;
		me->tris = calloc((size_t)(nt ? nt : 1), sizeof(*me->tris));

		for (k = 0; k < nv; k++)
		{
			me->verts[k].st[0] = (float)i + k / 100.0f;
			me->verts[k].st[1] = 0.5f;
		}

		for (k = 0; k < nt; k++)
		{
			me->tris[k][0] = 0;
			me->tris[k][1] = (nv > 1) ? 1 : 0;
			me->tris[k][2] = (nv > 2) ? 2 : 0;
		}
	}
}

static void
t_model_free(md5_model_t *m)
{
	int i;

	for (i = 0; i < m->num_meshes; i++)
	{
		free(m->meshes[i].verts);
		free(m->meshes[i].tris);
	}

	free(m->meshes);
	memset(m, 0, sizeof(*m));
}

TEST(rm_md5_paths_names)
{
	char mesh[T_NAME], anim[T_NAME];

	T_EQ_INT(rm_md5_paths("models/monsters/soldier/tris.md2", mesh, anim, sizeof(mesh)), 1);
	T_EQ_STR(mesh, "models/monsters/soldier/md5/tris.md5mesh");
	T_EQ_STR(anim, "models/monsters/soldier/md5/tris.md5anim");

	/* the case of the extension, and a model at the top */
	T_EQ_INT(rm_md5_paths("models/a/W_Gun.MD2", mesh, anim, sizeof(mesh)), 1);
	T_EQ_STR(mesh, "models/a/md5/W_Gun.md5mesh");
	T_EQ_INT(rm_md5_paths("tris.md2", mesh, anim, sizeof(mesh)), 1);
	T_EQ_STR(anim, "md5/tris.md5anim");

	/* refused: not an MD2, no base, a sprite, too long; both outputs emptied */
	T_EQ_INT(rm_md5_paths("models/a/tris.sp2", mesh, anim, sizeof(mesh)), 0);
	T_EQ_STR(mesh, "");
	T_EQ_STR(anim, "");
	T_EQ_INT(rm_md5_paths("models/a/.md2", mesh, anim, sizeof(mesh)), 0);
	T_EQ_INT(rm_md5_paths("md2", mesh, anim, sizeof(mesh)), 0);
	T_EQ_INT(rm_md5_paths("", mesh, anim, sizeof(mesh)), 0);

	/* the longest that fits: 63 bytes and the NUL */
	{
		char name[T_NAME + 8], want[T_NAME + 8];
		const char *tail = "/md5/t.md5mesh";
		size_t dir = (T_NAME - 1) - strlen(tail);

		memset(name, 'a', dir);
		strcpy(name + dir, "/t.md2");
		memset(want, 'a', dir);
		strcpy(want + dir, tail);
		T_EQ_INT(strlen(want), T_NAME - 1);
		T_EQ_INT(rm_md5_paths(name, mesh, anim, sizeof(mesh)), 1);
		T_EQ_STR(mesh, want);

		/* one byte more does not fit */
		memset(name, 'a', dir + 1);
		strcpy(name + dir + 1, "/t.md2");
		T_EQ_INT(rm_md5_paths(name, mesh, anim, sizeof(mesh)), 0);
		T_EQ_STR(mesh, "");
	}
}

TEST(rm_md5_skin_names)
{
	char out[T_NAME];

	T_EQ_INT(rm_md5_skin_path("models/monsters/soldier/tris.md2", "models/monsters/soldier/skin_lt.pcx", ".png",
			out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/soldier/md5/skin_lt.png");

	/* the base of a skin in another directory, a backslash, no extension, the last extension only */
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "players/male/grunt.pcx", ".tga", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/grunt.tga");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models\\a\\skin.pcx", ".png", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin.png");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "skin", ".png", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin.png");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/rockets.001.pcx", ".png", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/rockets.001.png");

	/* refused: the file's name may hold anything */
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/", ".png", out, sizeof(out)), 0);
	T_EQ_STR(out, "");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/..pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/.hidden.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/c:x.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/a b.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/\xe9.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "", ".png", out, sizeof(out)), 0);

	/* too long */
	{
		char skin[200];

		memset(skin, 'x', 150);
		strcpy(skin + 150, ".pcx");
		T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", skin, ".png", out, sizeof(out)), 0);
		T_EQ_STR(out, "");
	}
}

TEST(rm_md5_accept_decisions)
{
	md5_model_t m;
	md5_anim_t a;
	long nv = -1, ni = -1;

	memset(&a, 0, sizeof(a));
	a.num_frames = 10;

	/* two meshes of 100 vertices and 50 triangles: 200 vertices, 300 indices */
	t_model(&m, 2, 100, 50);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 16384, 49152, &nv, &ni), RM_MD5_OK);
	T_EQ_INT(nv, 200);
	T_EQ_INT(ni, 300);

	/* more animation frames than the MD2 has: drawn (the frame map is the identity) */
	T_EQ_INT(rm_md5_accept(&m, &a, 9, 16384, 49152, &nv, &ni), RM_MD5_OK);

	/* fewer: the MD2 */
	T_EQ_INT(rm_md5_accept(&m, &a, 11, 16384, 49152, &nv, &ni), RM_MD5_FRAMES);

	/* the draw's caps, at and one past */
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 200, 300, &nv, &ni), RM_MD5_OK);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 199, 300, &nv, &ni), RM_MD5_VERTS);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 200, 299, &nv, &ni), RM_MD5_TRIS);

	/* the 16-bit index holds 65535 vertices whatever the cap */
	t_model_free(&m);
	t_model(&m, 8, 8192, 1);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 1000000, 1000000, &nv, &ni), RM_MD5_VERTS);
	t_model_free(&m);
	t_model(&m, 8, 8191, 1);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 1000000, 1000000, &nv, &ni), RM_MD5_OK);
	T_EQ_INT(nv, 65528);

	/* the order: frames before vertices */
	T_EQ_INT(rm_md5_accept(&m, &a, 11, 10, 10, &nv, &ni), RM_MD5_FRAMES);
	t_model_free(&m);

	/* no mesh */
	t_model(&m, 0, 0, 0);
	T_EQ_INT(rm_md5_accept(&m, &a, 1, 16384, 49152, &nv, &ni), RM_MD5_EMPTY);
	t_model_free(&m);

	/* every reason has its own text */
	{
		int i, j;

		for (i = RM_MD5_OK; i <= RM_MD5_NOMEM; i++)
		{
			T_CHECK(rm_md5_why_text((rm_md5_why_t)i)[0] != '\0');

			for (j = RM_MD5_OK; j < i; j++)
			{
				T_CHECK(strcmp(rm_md5_why_text((rm_md5_why_t)i), rm_md5_why_text((rm_md5_why_t)j)) != 0);
			}
		}

		T_CHECK(rm_md5_why_text((rm_md5_why_t)99) != NULL);
	}
}

TEST(rm_md5_frame_map)
{
	T_EQ_INT(rm_md5_frame(0, 1), 0);
	T_EQ_INT(rm_md5_frame(474, 575), 474);
	T_EQ_INT(rm_md5_frame(574, 575), 574);
	T_EQ_INT(rm_md5_frame(575, 575), -1);
	T_EQ_INT(rm_md5_frame(-1, 575), -1);
	T_EQ_INT(rm_md5_frame(0, 0), -1);
}

TEST(rm_md5_index_list)
{
	md5_model_t m;
	unsigned short idx[16];
	float uv[8][2];

	t_model(&m, 2, 3, 2);
	m.meshes[1].tris[1][0] = 2;
	m.meshes[1].tris[1][1] = 0;
	m.meshes[1].tris[1][2] = 1;

	T_EQ_INT(rm_md5_indices(&m, idx, 12), 12);
	T_EQ_INT(idx[0], 0);
	T_EQ_INT(idx[1], 1);
	T_EQ_INT(idx[2], 2);
	T_EQ_INT(idx[6], 3);
	T_EQ_INT(idx[7], 4);
	T_EQ_INT(idx[8], 5);
	/* the second mesh's second triangle, after the first mesh's three vertices */
	T_EQ_INT(idx[9], 5);
	T_EQ_INT(idx[10], 3);
	T_EQ_INT(idx[11], 4);
	T_EQ_INT(rm_md5_indices(&m, idx, 11), -1);

	T_EQ_INT(rm_md5_uvs(&m, uv, 6), 6);
	T_EQ_FLT(uv[0][0], 0.0f);
	T_EQ_FLT(uv[2][0], 0.02f);
	T_EQ_FLT(uv[3][0], 1.0f);
	T_EQ_FLT(uv[5][1], 0.5f);
	T_EQ_INT(rm_md5_uvs(&m, uv, 5), -1);
	t_model_free(&m);
}

TEST(rm_md5_nearest_normal)
{
	/* anorms.h: 0 is (-0.525731, 0, 0.850651), 5 is (0, 0, 1), 52 is (1, 0, 0), 162 entries */
	const float up[3] = { 0, 0, 1 }, x[3] = { 1, 0, 0 }, near0[3] = { -0.5f, 0.01f, 0.86f };
	const float zero[3] = { 0, 0, 0 }, inf[3] = { INFINITY, 0, 0 }, nan3[3] = { NAN, 0, 0 };
	const float scaled[3] = { 0, 0, 1000 };

	T_EQ_INT(rm_md5_anorm(up), 5);
	T_EQ_INT(rm_md5_anorm(scaled), 5);
	T_EQ_INT(rm_md5_anorm(x), 52);
	T_EQ_INT(rm_md5_anorm(near0), 0);
	T_EQ_INT(rm_md5_anorm(zero), 0);
	T_EQ_INT(rm_md5_anorm(inf), 0);
	T_EQ_INT(rm_md5_anorm(nan3), 0);
}

TEST(rm_md5_lerp_frames)
{
	/* two vertices; move (1, 2, 3), the front weight 0.75, the back weight 0.25 */
	const float cur[6] = { 4, 8, 12, 0, 0, 0 }, old[6] = { 8, 4, 0, 1, 1, 1 }, curn[6] = { 0, 0, 1, 1, 0, 0 };
	const float move[3] = { 1, 2, 3 }, frontv[3] = { 0.75f, 0.75f, 0.75f }, backv[3] = { 0.25f, 0.25f, 0.25f };
	float out[2][4], n[3];
	const float a[3] = { 1, 0, 0 }, b[3] = { 0, 1, 0 }, c[3] = { -1, 0, 0 };

	rm_md5_lerp(2, cur, old, curn, 0, move, frontv, backv, out);
	T_EQ_FLT(out[0][0], 1 + 2 + 3);
	T_EQ_FLT(out[0][1], 2 + 1 + 6);
	T_EQ_FLT(out[0][2], 3 + 0 + 9);
	T_EQ_FLT(out[1][0], 1.25f);
	T_EQ_FLT(out[1][2], 3.25f);

	/* a shell: four units out along the current frame's normal */
	rm_md5_lerp(2, cur, old, curn, 1, move, frontv, backv, out);
	T_EQ_FLT(out[0][2], 3 + 0 + 9 + 4);
	T_EQ_FLT(out[1][0], 1.25f + 4);
	T_EQ_FLT(out[1][1], 2.25f);

	/* the normals: halfway is unit length, opposite ones keep the current one */
	rm_md5_normal_lerp(a, b, 0.5f, n);
	T_CHECK(fabs(n[0] - 1 / sqrt(2)) < 1e-6);
	T_CHECK(fabs(n[1] - 1 / sqrt(2)) < 1e-6);
	T_EQ_FLT(n[2], 0.0f);
	rm_md5_normal_lerp(a, c, 0.5f, n);
	T_EQ_FLT(n[0], 1.0f);
	rm_md5_normal_lerp(a, b, 0.0f, n);
	T_EQ_FLT(n[0], 1.0f);
	T_EQ_FLT(n[1], 0.0f);
}
