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
 * texture coordinate lists, the points a texture seam splits and their
 * normals, the nearest light normal and the lerp. The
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

TEST(rm_md5_file_reasons)
{
	T_EQ_INT(rm_md5_file_why(-1, RM_MD5_NOMESH), RM_MD5_NOMESH);
	T_EQ_INT(rm_md5_file_why(-1, RM_MD5_NOANIM), RM_MD5_NOANIM);
	T_EQ_INT(rm_md5_file_why(0, RM_MD5_NOMESH), RM_MD5_NODATA);
	T_EQ_INT(rm_md5_file_why(1, RM_MD5_NOMESH), RM_MD5_OK);
	T_EQ_INT(rm_md5_file_why(MD5_MAX_FILE, RM_MD5_NOMESH), RM_MD5_OK);
	T_EQ_INT(rm_md5_file_why(MD5_MAX_FILE + 1, RM_MD5_NOMESH), RM_MD5_TOOBIG);

	/* the text names the cap as a number */
	T_EQ_INT(MD5_MAX_FILE, 16 * 1024 * 1024);
	T_CHECK(strstr(rm_md5_why_text(RM_MD5_TOOBIG), "16 MB") != NULL);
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

TEST(rm_md5_traced_frames)
{
	/* lit by the rays, a world model is the MD2 the traced scene holds; the view weapon is in no traced scene */
	T_EQ_INT(rm_md5_drawn(0, 0), 1);
	T_EQ_INT(rm_md5_drawn(0, 1), 1);
	T_EQ_INT(rm_md5_drawn(1, 0), 0);
	T_EQ_INT(rm_md5_drawn(1, 1), 1);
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

/* Two joints: 0 at the origin, 1 wherever a test puts it. Meshes over weights w, one weight a vertex: vertex k of
 * mesh i has weight vw[i][k]. Every array is the caller's. */
#define T_SEAM_VERTS 8

typedef struct
{
	md5_joint_t joints[2];
	md5_pose_t pose[2];
	md5_mesh_t meshes[2];
	md5_vert_t verts[2][T_SEAM_VERTS];
	md5_model_t model;
	float pos[2 * T_SEAM_VERTS * 3], own[2 * T_SEAM_VERTS * 3], nrm[2 * T_SEAM_VERTS * 3];
	unsigned short same[2 * T_SEAM_VERTS], idx[64];
	float sum[2 * T_SEAM_VERTS][4];
	long nv, points;
} t_seam_t;

static void
t_seam_mesh(t_seam_t *s, int i, md5_weight_t *w, int nw, const int *vw, int nv, int (*tris)[3], int nt)
{
	md5_mesh_t *m = &s->meshes[i];
	int k;

	for (k = 0; k < nv; k++)
	{
		s->verts[i][k].st[0] = k / 10.0f;
		s->verts[i][k].start_weight = vw[k];
		s->verts[i][k].num_weights = 1;
	}

	m->num_verts = nv;
	m->verts = s->verts[i];
	m->num_weights = nw;
	m->weights = w;
	m->num_tris = nt;
	m->tris = tris;
	s->model.num_meshes = i + 1;
}

static void
t_seam_start(t_seam_t *s)
{
	memset(s, 0, sizeof(*s));
	s->model.num_joints = 2;
	s->model.joints = s->joints;
	s->model.meshes = s->meshes;
	s->pose[0].orient[3] = s->pose[1].orient[3] = 1.0f;
}

/* the model skinned as rm_md5.c skins it: own holds MD5_SkinMesh's normals, nrm the points' */
static void
t_seam_run(t_seam_t *s)
{
	long ni;
	int i;

	s->nv = 0;

	for (i = 0; i < s->model.num_meshes; i++)
	{
		T_REQUIRE(MD5_SkinMesh(&s->model, i, s->pose, 2, s->pos + 3 * s->nv, s->own + 3 * s->nv, T_SEAM_VERTS,
				NULL) == MD5_OK);
		s->nv += s->meshes[i].num_verts;
	}

	ni = rm_md5_indices(&s->model, s->idx, 64);
	T_REQUIRE(ni > 0);
	s->points = rm_md5_points(&s->model, s->same, 2 * T_SEAM_VERTS);
	memcpy(s->nrm, s->own, sizeof(s->nrm));
	rm_md5_point_normals(s->nv, s->pos, s->idx, ni, s->same, s->sum, s->nrm);
}

/* how far apart the shell (four units out) puts vertices a and b, which are at one place */
static double
t_seam_gap(const t_seam_t *s, int a, int b)
{
	const float move[3] = { 0, 0, 0 }, front[3] = { 1, 1, 1 };
	float out[2 * T_SEAM_VERTS][4];
	double d = 0;
	int k;

	rm_md5_lerp(s->nv, s->pos, s->pos, s->nrm, 1, move, front, move, out);

	for (k = 0; k < 3; k++)
	{
		d += (out[a][k] - out[b][k]) * (double)(out[a][k] - out[b][k]);
	}

	return sqrt(d);
}

/* vertex v's normal is the unit vector along (x, y, z) */
static int
t_seam_is(const float *nrm, int v, double x, double y, double z)
{
	const double l = sqrt(x * x + y * y + z * z);

	return (fabs(nrm[3 * v] - x / l) < 1e-6) && (fabs(nrm[3 * v + 1] - y / l) < 1e-6) &&
		   (fabs(nrm[3 * v + 2] - z / l) < 1e-6);
}

/* the corner points of a box: 0 to 2 the top's, 3 below 1 */
static md5_weight_t t_box[] = {
	{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, 0 } }
};

TEST(rm_md5_seam_one_normal)
{
	/* the top (up) and the side (along x) meet at a 90 degree edge, whose two points a texture seam splits: vertices
	 * 1 and 4, 2 and 5 */
	const int vw[] = { 0, 1, 2, 3, 1, 2 };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, t_box, 4, vw, 6, tris, 2);
	t_seam_run(&s);

	T_CHECK(t_seam_is(s.own, 1, 0, 0, 1));
	T_CHECK(t_seam_is(s.own, 4, 1, 0, 0));
	T_EQ_INT(s.points, 2);
	T_EQ_INT(s.same[0], 0);
	T_EQ_INT(s.same[1], 1);
	T_EQ_INT(s.same[3], 3);
	T_EQ_INT(s.same[4], 1);
	T_EQ_INT(s.same[5], 2);
	T_CHECK(t_seam_is(s.nrm, 1, 1, 0, 1));
	T_CHECK(memcmp(&s.nrm[3 * 1], &s.nrm[3 * 4], 3 * sizeof(float)) == 0);
	T_CHECK(memcmp(&s.nrm[3 * 2], &s.nrm[3 * 5], 3 * sizeof(float)) == 0);
	T_EQ_FLT(t_seam_gap(&s, 1, 4), 0.0f);
	T_EQ_FLT(t_seam_gap(&s, 2, 5), 0.0f);

	/* the vertices of no seam keep theirs to the bit */
	T_CHECK(memcmp(&s.nrm[0], &s.own[0], 3 * sizeof(float)) == 0);
	T_CHECK(memcmp(&s.nrm[3 * 3], &s.own[3 * 3], 3 * sizeof(float)) == 0);

	/* too little room */
	T_EQ_INT(rm_md5_points(&s.model, s.same, 5), -1);
}

TEST(rm_md5_seam_area_weights)
{
	/* the side's triangle three times the top's area: the sum leans to it as one mesh's would */
	md5_weight_t w[] = {
		{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, -20 } }
	};
	const int vw[] = { 0, 1, 2, 3, 1, 2 };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 4, vw, 6, tris, 2);
	t_seam_run(&s);
	T_CHECK(t_seam_is(s.nrm, 1, 3, 0, 1));
	T_CHECK(t_seam_is(s.nrm, 4, 3, 0, 1));
}

TEST(rm_md5_seam_three_copies)
{
	/* the corner of a box, one vertex a face: up, along x, and against y */
	md5_weight_t w[] = {
		{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, 0 } }
	};
	const int vw[] = { 1, 0, 2, 1, 2, 3, 1, 3 };
	int tris[][3] = { { 1, 2, 0 }, { 3, 4, 5 }, { 1, 6, 7 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 4, vw, 8, tris, 3);
	t_seam_run(&s);
	T_EQ_INT(s.points, 3);
	T_EQ_INT(s.same[3], 0);
	T_EQ_INT(s.same[6], 0);
	T_CHECK(t_seam_is(s.nrm, 0, 1, -1, 1));
	T_CHECK(memcmp(&s.nrm[0], &s.nrm[3 * 3], 3 * sizeof(float)) == 0);
	T_CHECK(memcmp(&s.nrm[0], &s.nrm[3 * 6], 3 * sizeof(float)) == 0);
	T_EQ_FLT(t_seam_gap(&s, 0, 3), 0.0f);
	T_EQ_FLT(t_seam_gap(&s, 3, 6), 0.0f);
}

TEST(rm_md5_seam_other_weights)
{
	/* vertices 4 and 5 hang on joint 1, so they meet 1 and 2 only while it is at the origin: other points */
	md5_weight_t w[] = {
		{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 1, 1, { 10, 0, 0 } },
		{ 1, 1, { 10, 0, 10 } }, { 1, 1, { 10, 10, 10 } }
	};
	const int vw[] = { 0, 1, 2, 3, 4, 5 };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };
	t_seam_t s;
	int f, v;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 6, vw, 6, tris, 2);

	for (f = 0; f < 2; f++)
	{
		s.pose[1].pos[0] = 25.0f * f;
		t_seam_run(&s);
		T_EQ_INT(s.points, 0);

		for (v = 0; v < 6; v++)
		{
			T_EQ_INT(s.same[v], v);
		}

		T_CHECK(memcmp(s.nrm, s.own, 6 * 3 * sizeof(float)) == 0);
		T_EQ_FLT(s.pos[3 * 4] - s.pos[3 * 1], 25.0f * f);
	}

	/* each field of a weight, and the count, tells two points apart; the sign of a zero does not */
	{
		md5_weight_t two[] = { { 0, 1, { 0, 5, 5 } }, { 0, 1, { 0, 5, 5 } } };
		const int one[] = { 0, 1, 1 };
		int tri[][3] = { { 0, 1, 2 } };
		const md5_weight_t w0 = two[0];
		unsigned short same[3];

		t_seam_start(&s);
		t_seam_mesh(&s, 0, two, 2, one, 3, tri, 1);
		T_EQ_INT(rm_md5_points(&s.model, same, 3), 1);
		T_EQ_INT(same[1], 0);
		T_EQ_INT(same[2], 0);
		two[1].pos[0] = -0.0f;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 0);
		two[1].joint = 1;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 1);
		T_EQ_INT(same[2], 1);
		two[1] = w0;
		two[1].bias = 0.5f;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 1);

		for (v = 0; v < 3; v++)
		{
			two[1] = w0;
			two[1].pos[v] += 0.001f;
			rm_md5_points(&s.model, same, 3);
			T_EQ_INT(same[1], 1);
		}

		two[1] = w0;
		s.verts[0][0].num_weights = 2;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 1);
	}
}

TEST(rm_md5_seam_across_meshes)
{
	/* the same edge with the side in a mesh of its own, which has its own weights */
	md5_weight_t side[] = { { 0, 1, { 10, 0, 0 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, 10 } } };
	const int top_vw[] = { 0, 1, 2 }, side_vw[] = { 0, 1, 2 };
	int top[][3] = { { 0, 2, 1 } }, sides[][3] = { { 2, 1, 0 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, t_box, 4, top_vw, 3, top, 1);
	t_seam_mesh(&s, 1, side, 3, side_vw, 3, sides, 1);
	t_seam_run(&s);
	T_EQ_INT(s.points, 2);
	T_EQ_INT(s.same[3], 3);
	T_EQ_INT(s.same[4], 2);
	T_EQ_INT(s.same[5], 1);
	T_CHECK(t_seam_is(s.nrm, 1, 1, 0, 1));
	T_EQ_FLT(t_seam_gap(&s, 1, 5), 0.0f);
	T_EQ_FLT(t_seam_gap(&s, 2, 4), 0.0f);
}

TEST(rm_md5_seam_two_sides)
{
	/* a sheet with both sides drawn on the same points: the sum cancels, and both take the first side's, as an MD2,
	 * whose point has one normal */
	const int vw[] = { 0, 1, 2, 0, 1, 2 };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };
	t_seam_t s;
	int v;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, t_box, 4, vw, 6, tris, 2);
	t_seam_run(&s);
	T_EQ_INT(s.points, 3);

	for (v = 0; v < 3; v++)
	{
		T_CHECK(t_seam_is(s.own, v + 3, 0, 0, -1));
		T_CHECK(t_seam_is(s.nrm, v, 0, 0, 1));
		T_CHECK(t_seam_is(s.nrm, v + 3, 0, 0, 1));
		T_EQ_FLT(t_seam_gap(&s, v, v + 3), 0.0f);
	}
}

/* anorms.h itself, beside the copy rm_md5_anorm searches */
static const float t_anorms[][3] = {
#include "../../src/client/refresh/constants/anorms.h"
};

TEST(rm_md5_nearest_normal_table)
{
	int i;

	T_EQ_INT(sizeof(t_anorms) / sizeof(t_anorms[0]), 162);

	/* every entry is its own nearest, at any length */
	for (i = 0; i < 162; i++)
	{
		const float n[3] = { 3 * t_anorms[i][0], 3 * t_anorms[i][1], 3 * t_anorms[i][2] };

		T_EQ_INT(rm_md5_anorm(t_anorms[i]), i);
		T_EQ_INT(rm_md5_anorm(n), i);
	}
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

	/* each axis has its own weights (an MD2's come with its frames' scales) */
	{
		const float m[3] = { 10, 20, 30 }, fv[3] = { 1, 2, 3 }, bv[3] = { 5, 7, 11 };
		const float c1[3] = { 2, 3, 4 }, o1[3] = { 1, 10, 100 };

		rm_md5_lerp(1, c1, o1, curn, 0, m, fv, bv, out);
		T_EQ_FLT(out[0][0], 10 + 5 + 2);
		T_EQ_FLT(out[0][1], 20 + 70 + 6);
		T_EQ_FLT(out[0][2], 30 + 1100 + 12);
	}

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
