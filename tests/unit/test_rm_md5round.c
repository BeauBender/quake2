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
 * Rounder MD5 models (TASK415), rm_md5_round of
 * src/client/refresh/metal/rm_md5round.c: one triangle, a flat square, a
 * ball, a seam, creases, a triangle without area, a mesh at the parser's
 * limits, vertices of more joints than a new one keeps and seeded models
 * as a hostile file may have them; and how long a crowded view keeps the
 * files' own shapes (rm_md5_round_wait). Every place is measured where MD5_SkinMesh puts it, in
 * the bind pose and in a pose that turns one of the two joints.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_md5.h"

#define T_BIG 65535     /* a cap that nothing small here reaches */

typedef float t_vec_t[3];

/* the two joints: the bind pose, and a pose with the second one turned and moved */
static const md5_pose_t t_bind[2] = {
	{ { 0, 0, 0 }, { 0, 0, 0, 1 }, 1 },
	{ { 0.25f, 0, 0.5f }, { 0.18257419f, 0.36514837f, 0.54772256f, 0.73029674f }, 1 }
};
static const md5_pose_t t_pose[2] = {
	{ { 1, 2, 3 }, { 0, 0, 0, 1 }, 1 },
	{ { 0.5f, -0.25f, 1.5f }, { 0.5f, 0.5f, 0.5f, 0.5f }, 1 }
};

/* v turned by the inverse of q */
static void
t_unturn(const float *q, const float *v, float *out)
{
	const float c[3] = { -q[0], -q[1], -q[2] };
	const float t[3] = { 2 * (c[1] * v[2] - c[2] * v[1]), 2 * (c[2] * v[0] - c[0] * v[2]), 2 * (c[0] * v[1] - c[1] * v[0]) };

	out[0] = v[0] + q[3] * t[0] + (c[1] * t[2] - c[2] * t[1]);
	out[1] = v[1] + q[3] * t[1] + (c[2] * t[0] - c[0] * t[2]);
	out[2] = v[2] + q[3] * t[2] + (c[0] * t[1] - c[1] * t[0]);
}

/* wound as the parser's triangles are: (c - a) x (b - a) points away from the origin */
static void
t_outward(const t_vec_t *p, int (*tri)[3], int nt)
{
	int i;

	for (i = 0; i < nt; i++)
	{
		const float *a = p[tri[i][0]], *b = p[tri[i][1]], *c = p[tri[i][2]];
		const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
		const float n[3] = { e2[1] * e1[2] - e2[2] * e1[1], e2[2] * e1[0] - e2[0] * e1[2], e2[0] * e1[1] - e2[1] * e1[0] };

		if (n[0] * (a[0] + b[0] + c[0]) + n[1] * (a[1] + b[1] + c[1]) + n[2] * (a[2] + b[2] + c[2]) < 0)
		{
			const int s = tri[i][1];

			tri[i][1] = tri[i][2];
			tri[i][2] = s;
		}
	}
}

/*
 * A model of np points and nt triangles. how 0: one mesh, a vertex a
 * point. 1: one mesh, every triangle with vertices of its own, so every
 * edge is a seam of the texture. 2: as 1 in two meshes, the triangles in
 * turn. A point hangs on the first joint below z -0.5, on the second
 * above 0.5 and on both between.
 */
static void
t_make(md5_model_t *m, const t_vec_t *p, int np, int (*tri)[3], int nt, int how)
{
	const int meshes = (how == 2) ? 2 : 1;
	int i, k, me;

	memset(m, 0, sizeof(*m));
	m->num_joints = 2;
	m->joints = calloc(2, sizeof(m->joints[0]));
	m->joints[0].parent = -1;
	m->joints[0].bind = t_bind[0];
	m->joints[1].bind = t_bind[1];
	m->num_meshes = meshes;
	m->meshes = calloc((size_t)meshes, sizeof(m->meshes[0]));

	for (me = 0; me < meshes; me++)
	{
		md5_mesh_t *o = &m->meshes[me];
		const int cap = how ? 3 * nt : np;

		o->verts = calloc((size_t)cap, sizeof(o->verts[0]));
		o->tris = calloc((size_t)nt, sizeof(o->tris[0]));
		o->weights = calloc((size_t)cap * 2, sizeof(o->weights[0]));

		for (i = 0; i < (how ? 0 : np); i++)
		{
			o->num_verts++;
		}

		for (i = 0; i < nt; i++)
		{
			if ((how == 2) && ((i & 1) != me))
			{
				continue;
			}

			for (k = 0; k < 3; k++)
			{
				o->tris[o->num_tris][k] = how ? o->num_verts++ : tri[i][k];
			}

			o->num_tris++;
		}

		for (i = 0; i < o->num_verts; i++)
		{
			int pi = i, t = 0, j;
			float b;

			if (how)
			{
				/* the i / 3 th triangle of this mesh */
				for (t = 0, j = -1; t < nt; t++)
				{
					if (((how != 2) || ((t & 1) == me)) && (++j == i / 3))
					{
						break;
					}
				}

				pi = tri[t][i % 3];
			}

			b = p[pi][2] + 0.5f;
			b = (b < 0) ? 0 : (b > 1) ? 1 : b;
			o->verts[i].st[0] = how ? (float)(i % 3 == 1) : p[pi][0];
			o->verts[i].st[1] = how ? (float)(i % 3 == 2) : p[pi][1];
			o->verts[i].start_weight = o->num_weights;

			for (j = 0; j < 2; j++)
			{
				const float bias = j ? b : 1 - b;
				const float d[3] = { p[pi][0] - t_bind[j].pos[0], p[pi][1] - t_bind[j].pos[1], p[pi][2] - t_bind[j].pos[2] };

				if (bias > 0)
				{
					md5_weight_t *w = &o->weights[o->num_weights++];

					w->joint = j;
					w->bias = bias;
					t_unturn(t_bind[j].orient, d, w->pos);
					o->verts[i].num_weights++;
				}
			}
		}
	}
}

/* every mesh's vertices at joints, one after another (free it), and the model's indices into them; the vertex count */
static long
t_skin(const md5_model_t *m, const md5_pose_t *joints, float **pos, unsigned short **idx, long *nidx)
{
	long nv = 0, ni = 0, at = 0;
	float *nrm;
	int i;

	for (i = 0; i < m->num_meshes; i++)
	{
		nv += m->meshes[i].num_verts;
		ni += 3l * m->meshes[i].num_tris;
	}

	*pos = malloc((size_t)nv * 3 * sizeof(float));
	nrm = malloc((size_t)nv * 3 * sizeof(float));
	*idx = malloc((size_t)ni * sizeof(**idx));
	*nidx = rm_md5_indices(m, *idx, ni);

	for (i = 0; i < m->num_meshes; i++)
	{
		if (MD5_SkinMesh(m, i, joints, 2, *pos + 3 * at, nrm + 3 * at, m->meshes[i].num_verts, NULL) != MD5_OK)
		{
			nv = -1;
			break;
		}

		at += m->meshes[i].num_verts;
	}

	free(nrm);
	return (*nidx == ni) ? nv : -1;
}

typedef struct
{
	float a[3], b[3];
} t_side_t;

static int
t_side_cmp(const void *x, const void *y)
{
	return memcmp(x, y, sizeof(t_side_t));
}

/*
 * The cracks of the model at joints: the sides of its triangles, by the
 * very bytes of their two places, that no other triangle has the other
 * way round. A closed surface has none.
 */
static long
t_cracks(const md5_model_t *m, const md5_pose_t *joints)
{
	unsigned short *idx;
	float *pos;
	long ni, i, open = 0;
	const long nv = t_skin(m, joints, &pos, &idx, &ni);
	t_side_t *fwd, *back;

	if (nv < 0)
	{
		return -1;
	}

	fwd = calloc((size_t)ni, sizeof(*fwd));
	back = calloc((size_t)ni, sizeof(*back));

	for (i = 0; i < ni; i++)
	{
		const float *a = &pos[3 * idx[i]], *b = &pos[3 * idx[i - i % 3 + (i % 3 + 1) % 3]];
		int k;

		/* minus zero is the place zero is */
		for (k = 0; k < 3; k++)
		{
			fwd[i].a[k] = back[i].b[k] = a[k] + 0.0f;
			fwd[i].b[k] = back[i].a[k] = b[k] + 0.0f;
		}
	}

	qsort(back, (size_t)ni, sizeof(*back), t_side_cmp);

	for (i = 0; i < ni; i++)
	{
		open += !bsearch(&fwd[i], back, (size_t)ni, sizeof(*back), t_side_cmp);
	}

	free(fwd);
	free(back);
	free(pos);
	free(idx);
	return open;
}

/*
 * How round the model is about the origin, in the bind pose: the nearest
 * and the furthest of its vertices and of the middles of its triangles.
 * A ball of radius one has one and one.
 */
static void
t_radii(const md5_model_t *m, float *nearest, float *furthest)
{
	unsigned short *idx;
	float *pos;
	long ni, i;
	const long nv = t_skin(m, t_bind, &pos, &idx, &ni);

	*nearest = 1e30f;
	*furthest = 0;

	for (i = 0; (nv > 0) && (i < ni); i += 3)
	{
		const float *a = &pos[3 * idx[i]], *b = &pos[3 * idx[i + 1]], *c = &pos[3 * idx[i + 2]];
		const float mid[3] = { (a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3 };
		const float *at[4] = { a, b, c, mid };
		int k;

		for (k = 0; k < 4; k++)
		{
			const float r = sqrtf(at[k][0] * at[k][0] + at[k][1] * at[k][1] + at[k][2] * at[k][2]);

			*nearest = (r < *nearest) ? r : *nearest;
			*furthest = (r > *furthest) ? r : *furthest;
		}
	}

	free(pos);
	free(idx);
}

/* the summed area of the triangles in the bind pose, and the largest of f over the vertices */
static float
t_area(const md5_model_t *m, float (*f)(const float *), float *most)
{
	unsigned short *idx;
	float *pos, sum = 0;
	long ni, i;
	const long nv = t_skin(m, t_bind, &pos, &idx, &ni);

	*most = 0;

	for (i = 0; (nv > 0) && (i < ni); i += 3)
	{
		const float *a = &pos[3 * idx[i]], *b = &pos[3 * idx[i + 1]], *c = &pos[3 * idx[i + 2]];
		const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
		const float n[3] = { e2[1] * e1[2] - e2[2] * e1[1], e2[2] * e1[0] - e2[0] * e1[2], e2[0] * e1[1] - e2[1] * e1[0] };

		sum += sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2;
	}

	for (i = 0; i < nv; i++)
	{
		const float v = f(&pos[3 * i]);

		*most = (v > *most) ? v : *most;
	}

	free(pos);
	free(idx);
	return sum;
}

/* every vertex has 1 to RM_MD5_ROUND_WEIGHTS weights inside its mesh's, of joints the model has, that sum to one */
static int
t_weights_ok(const md5_model_t *m)
{
	int i, k, j;

	for (i = 0; i < m->num_meshes; i++)
	{
		const md5_mesh_t *me = &m->meshes[i];

		for (k = 0; k < me->num_verts; k++)
		{
			const md5_vert_t *v = &me->verts[k];
			float sum = 0;

			if ((v->num_weights < 1) || (v->num_weights > RM_MD5_ROUND_WEIGHTS) || (v->start_weight < 0) ||
				(v->start_weight + v->num_weights > me->num_weights))
			{
				return 0;
			}

			for (j = 0; j < v->num_weights; j++)
			{
				const md5_weight_t *w = &me->weights[v->start_weight + j];

				if ((w->joint < 0) || (w->joint >= m->num_joints) || !(w->bias > 0))
				{
					return 0;
				}

				sum += w->bias;
			}

			if (fabsf(sum - 1) > 1e-5f)
			{
				return 0;
			}
		}

		for (k = 0; k < me->num_tris; k++)
		{
			for (j = 0; j < 3; j++)
			{
				if ((me->tris[k][j] < 0) || (me->tris[k][j] >= me->num_verts))
				{
					return 0;
				}
			}
		}
	}

	return 1;
}

static long
t_count(const md5_model_t *m, int tris)
{
	long n = 0;
	int i;

	for (i = 0; i < m->num_meshes; i++)
	{
		n += tris ? m->meshes[i].num_tris : m->meshes[i].num_verts;
	}

	return n;
}

static float
t_height(const float *p)
{
	return fabsf(p[2]);
}

/* how far a place is from the surface of the cube of half side one */
static float
t_off_cube(const float *p)
{
	const float x = fabsf(p[0]), y = fabsf(p[1]), z = fabsf(p[2]);
	const float m = (x > y) ? ((x > z) ? x : z) : ((y > z) ? y : z);

	return fabsf(m - 1);
}

/* the twelve points of a ball of radius one and its twenty triangles */
static int
t_ball(t_vec_t *p, int (*tri)[3])
{
	const float g = 1.6180340f, s = 1 / sqrtf(1 + g * g);
	int i, j, k, n = 0;

	for (i = 0; i < 12; i++)
	{
		const float a = (i & 1) ? s : -s, b = (i & 2) ? g * s : -g * s;

		p[i][i / 4] = 0;
		p[i][(i / 4 + 1) % 3] = a;
		p[i][(i / 4 + 2) % 3] = b;
	}

	for (i = 0; i < 12; i++)
	{
		for (j = i + 1; j < 12; j++)
		{
			for (k = j + 1; k < 12; k++)
			{
				const float want = 4 * s * s;
				const int pair[3][2] = { { i, j }, { j, k }, { i, k } };
				int e, ok = 1;

				for (e = 0; e < 3; e++)
				{
					const float *a = p[pair[e][0]], *b = p[pair[e][1]];
					const float d = (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);

					ok = ok && (fabsf(d - want) < 1e-3f);
				}

				if (ok && (n < 20))
				{
					tri[n][0] = i;
					tri[n][1] = j;
					tri[n++][2] = k;
				}
			}
		}
	}

	t_outward((const t_vec_t *)p, tri, n);
	return n;
}

TEST(rm_md5_round_one_triangle)
{
	static const t_vec_t p[3] = { { 0, 0, 0 }, { 1, 0, 0.5f }, { 0, 1, 1 } };
	int tri[1][3] = { { 0, 1, 2 } };
	md5_model_t in, out;
	unsigned short *idx;
	float *pos, most, area;
	long ni, nv, i;

	t_make(&in, p, 3, tri, 1, 0);
	T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
	T_EQ_INT(t_count(&out, 0), 6);
	T_EQ_INT(t_count(&out, 1), 4);
	T_CHECK(t_weights_ok(&out));

	/* the model's own vertices first, as they were */
	T_CHECK(!memcmp(out.meshes[0].verts, in.meshes[0].verts, 3 * sizeof(md5_vert_t)));
	T_CHECK(!memcmp(out.meshes[0].weights, in.meshes[0].weights, (size_t)in.meshes[0].num_weights * sizeof(md5_weight_t)));

	/* its edges are open, so it stays the flat triangle: each vertex where its texture coordinate says */
	nv = t_skin(&out, t_bind, &pos, &idx, &ni);
	T_REQUIRE(nv > 0);

	for (i = 0; i < nv; i++)
	{
		const float *st = out.meshes[0].verts[i].st;

		T_CHECK(fabsf(pos[3 * i] - st[0]) < 1e-5f && fabsf(pos[3 * i + 1] - st[1]) < 1e-5f &&
				fabsf(pos[3 * i + 2] - (0.5f * st[0] + st[1])) < 1e-5f);
	}

	/* every small triangle faces as the large one, and together they are as large */
	for (i = 0; i < ni; i += 3)
	{
		const float *a = &pos[3 * idx[i]], *b = &pos[3 * idx[i + 1]], *c = &pos[3 * idx[i + 2]];

		T_CHECK((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0);
	}

	free(pos);
	free(idx);
	area = t_area(&out, t_height, &most);
	T_CHECK(fabsf(area - t_area(&in, t_height, &most)) < 1e-5f);
	MD5_FreeModel(&out);
	MD5_FreeModel(&in);
}

TEST(rm_md5_round_flat_square_stays_flat)
{
	static const t_vec_t p[4] = { { -1, -1, 0 }, { 1, -1, 0 }, { 1, 1, 0 }, { -1, 1, 0 } };
	int tri[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
	md5_model_t in, out;
	float most;
	int how;

	for (how = 0; how < 3; how++)
	{
		t_make(&in, p, 4, tri, 2, how);
		T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
		T_EQ_INT(t_count(&out, 1), 2 * 4);
		T_CHECK(fabsf(t_area(&out, t_height, &most) - 4) < 1e-5f);
		T_CHECK(most < 1e-6f);
		T_CHECK(t_weights_ok(&out));
		MD5_FreeModel(&out);
		MD5_FreeModel(&in);
	}
}

/*
 * The measure of round: the nearest that a vertex or the middle of a
 * triangle comes to the centre, for a ball of radius one. The twenty
 * triangles come to 0.795; with four times as many it is 0.904, and
 * nothing swells past the ball.
 */
TEST(rm_md5_round_ball_gets_rounder)
{
	t_vec_t p[12];
	int tri[20][3];
	md5_model_t in, out;
	float nearest, furthest;

	T_EQ_INT(t_ball(p, tri), 20);
	t_make(&in, (const t_vec_t *)p, 12, tri, 20, 0);
	t_radii(&in, &nearest, &furthest);
	T_CHECK(fabsf(nearest - 0.7947f) < 1e-3f && fabsf(furthest - 1) < 1e-5f);
	T_EQ_INT(t_cracks(&in, t_pose), 0);
	T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
	T_EQ_INT(t_count(&out, 1), 20 * 4);
	T_EQ_INT(t_count(&out, 0), 12 + 30);
	t_radii(&out, &nearest, &furthest);
	T_CHECK(nearest > 0.90f);
	T_CHECK(furthest < 1.02f);
	T_CHECK(t_weights_ok(&out));
	T_EQ_INT(t_cracks(&out, t_bind), 0);
	T_EQ_INT(t_cracks(&out, t_pose), 0);
	MD5_FreeModel(&out);
	MD5_FreeModel(&in);
}

/* every edge a seam of the texture, in one mesh and across two: the same shape, closed in every pose */
TEST(rm_md5_round_seam_has_no_crack)
{
	t_vec_t p[12];
	int tri[20][3];
	md5_model_t whole, in, out, ref;
	float a[2], b[2];
	int how;

	T_EQ_INT(t_ball(p, tri), 20);
	t_make(&whole, (const t_vec_t *)p, 12, tri, 20, 0);

	for (how = 1; how < 3; how++)
	{
		t_make(&in, (const t_vec_t *)p, 12, tri, 20, how);
		T_EQ_INT(in.num_meshes, how);
		T_EQ_INT(t_count(&in, 0), 60);
		T_EQ_INT(t_cracks(&in, t_pose), 0);
		T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
		T_EQ_INT(rm_md5_round(&whole, T_BIG, T_BIG, &ref), 1);
		T_EQ_INT(t_count(&out, 1), 20 * 4);

		/* every triangle has its own vertices on its sides */
		T_EQ_INT(t_count(&out, 0), 20 * 6);
		T_EQ_INT(t_cracks(&out, t_bind), 0);
		T_EQ_INT(t_cracks(&out, t_pose), 0);
		t_radii(&out, &a[0], &a[1]);
		t_radii(&ref, &b[0], &b[1]);
		T_CHECK(fabsf(a[0] - b[0]) < 1e-6f && fabsf(a[1] - b[1]) < 1e-6f);
		T_CHECK(t_weights_ok(&out));
		MD5_FreeModel(&out);
		MD5_FreeModel(&ref);
		MD5_FreeModel(&in);
	}

	MD5_FreeModel(&whole);
}

/* a cube stays the cube; a drum of eight sides gets a round rim, flat lids and no crack between them */
TEST(rm_md5_round_crease_stays_sharp)
{
	t_vec_t cube[8], drum[18];
	int ctri[12][3], dtri[32][3], i, n = 0, how;
	md5_model_t in, out;
	float most;

	for (i = 0; i < 8; i++)
	{
		cube[i][0] = (i & 1) ? 1 : -1;
		cube[i][1] = (i & 2) ? 1 : -1;
		cube[i][2] = (i & 4) ? 1 : -1;
	}

	for (i = 0; i < 3; i++)
	{
		const int u = 1 << ((i + 1) % 3), v = 1 << ((i + 2) % 3), w = 1 << i;
		int side;

		for (side = 0; side <= w; side += w)
		{
			const int q[4] = { side, side + u, side + u + v, side + v };

			ctri[n][0] = q[0];
			ctri[n][1] = q[1];
			ctri[n++][2] = q[2];
			ctri[n][0] = q[0];
			ctri[n][1] = q[2];
			ctri[n++][2] = q[3];
		}
	}

	T_EQ_INT(n, 12);
	t_outward((const t_vec_t *)cube, ctri, 12);

	for (how = 0; how < 3; how++)
	{
		t_make(&in, (const t_vec_t *)cube, 8, ctri, 12, how);
		T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
		T_CHECK(fabsf(t_area(&out, t_off_cube, &most) - 24) < 1e-4f);
		T_CHECK(most < 1e-5f);
		T_EQ_INT(t_cracks(&out, t_bind), 0);
		T_EQ_INT(t_cracks(&out, t_pose), 0);
		MD5_FreeModel(&out);
		MD5_FreeModel(&in);
	}

	/* the drum: eight points round each lid at z -1 and 1, and the middle of each lid */
	for (i = 0; i < 8; i++)
	{
		const float a = (float)i * 0.78539816f;

		drum[i][0] = drum[8 + i][0] = cosf(a);
		drum[i][1] = drum[8 + i][1] = sinf(a);
		drum[i][2] = -1;
		drum[8 + i][2] = 1;
	}

	memset(drum[16], 0, 2 * sizeof(drum[0]));
	drum[16][2] = -1;
	drum[17][2] = 1;

	for (i = 0, n = 0; i < 8; i++)
	{
		const int j = (i + 1) % 8;
		const int t[4][3] = { { i, j, 8 + j }, { i, 8 + j, 8 + i }, { 16, i, j }, { 17, 8 + i, 8 + j } };

		memcpy(dtri[n], t, sizeof(t));
		n += 4;
	}

	t_outward((const t_vec_t *)drum, dtri, 32);

	for (how = 0; how < 3; how++)
	{
		unsigned short *idx;
		float *pos, rim = 2, wall = 2;
		long ni, nv, k;

		t_make(&in, (const t_vec_t *)drum, 18, dtri, 32, how);
		T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
		T_EQ_INT(t_cracks(&out, t_bind), 0);
		T_EQ_INT(t_cracks(&out, t_pose), 0);
		nv = t_skin(&out, t_bind, &pos, &idx, &ni);
		T_REQUIRE(nv > 0);

		for (k = 0; k < ni; k++)
		{
			const float *a = &pos[3 * idx[k]], *b = &pos[3 * idx[k - k % 3 + (k % 3 + 1) % 3]];
			const float m[3] = { (a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2 };
			const float r = sqrtf(m[0] * m[0] + m[1] * m[1]), ra = sqrtf(a[0] * a[0] + a[1] * a[1]);

			/* nothing leaves the lids' planes or the wall's height, and the lids stay flat */
			T_CHECK(fabsf(a[2]) < 1 + 1e-5f);
			T_CHECK(ra < 1.01f);

			/* the nearest that a side on the rim, and one on the wall, comes to the axis */
			if ((fabsf(fabsf(a[2]) - 1) < 1e-5f) && (fabsf(fabsf(b[2]) - 1) < 1e-5f) && (ra > 0.9f) &&
				(sqrtf(b[0] * b[0] + b[1] * b[1]) > 0.9f))
			{
				rim = (r < rim) ? r : rim;
			}
			else if ((fabsf(a[2]) < 0.99f) && (ra > 0.9f))
			{
				wall = (ra < wall) ? ra : wall;
			}
		}

		/* eight straight sides come to 0.924 */
		T_CHECK(rim > 0.975f);
		T_CHECK(wall > 0.975f);
		free(pos);
		free(idx);
		MD5_FreeModel(&out);
		MD5_FreeModel(&in);
	}
}

/* how far a place is outside the square bar of half side one along x */
static float
t_off_bar(const float *p)
{
	const float y = fabsf(p[1]), z = fabsf(p[2]), m = (y > z) ? y : z;

	return (m > 1) ? m - 1 : 0;
}

/*
 * A weapon must not look like soap: a bar of flat sides 1.8 wide with its
 * four long edges cut off by a bevel 0.14 wide, each face 45 degrees from
 * the next, so all of it is one smooth surface. A side's edges would
 * bulge by their own length's measure, 0.13 here; they are held to a
 * quarter of the bevel's width.
 */
TEST(rm_md5_round_flat_side_beside_a_bevel)
{
	static const float ring[8][2] = { { 1, 0.9f }, { 0.9f, 1 }, { -0.9f, 1 }, { -1, 0.9f }, { -1, -0.9f }, { -0.9f, -1 },
		{ 0.9f, -1 }, { 1, -0.9f } };
	t_vec_t p[18];
	int tri[32][3], i, n = 0;
	md5_model_t in, out;
	float most;

	for (i = 0; i < 8; i++)
	{
		p[i][0] = -2;
		p[8 + i][0] = 2;
		p[i][1] = p[8 + i][1] = ring[i][0];
		p[i][2] = p[8 + i][2] = ring[i][1];
	}

	memset(p[16], 0, 2 * sizeof(p[0]));
	p[16][0] = -2;
	p[17][0] = 2;

	for (i = 0; i < 8; i++)
	{
		const int j = (i + 1) % 8;
		const int t[4][3] = { { i, j, 8 + j }, { i, 8 + j, 8 + i }, { 16, i, j }, { 17, 8 + i, 8 + j } };

		memcpy(tri[n], t, sizeof(t));
		n += 4;
	}

	t_outward((const t_vec_t *)p, tri, 32);
	t_make(&in, (const t_vec_t *)p, 18, tri, 32, 0);
	T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
	t_area(&out, t_off_bar, &most);
	T_CHECK(most < 0.04f);
	T_EQ_INT(t_cracks(&out, t_bind), 0);
	T_EQ_INT(t_cracks(&out, t_pose), 0);
	MD5_FreeModel(&out);
	MD5_FreeModel(&in);
}

/* triangles without area, of one point twice and of three in a line, between the ball's: still closed, every place finite */
TEST(rm_md5_round_no_area)
{
	t_vec_t p[13];
	int tri[23][3];
	md5_model_t in, out;
	unsigned short *idx;
	float *pos;
	long ni, nv, i;

	T_EQ_INT(t_ball(p, tri), 20);

	/* a point in the middle of the first triangle's first side, which splits that triangle in two and its neighbour not */
	p[12][0] = (p[tri[0][0]][0] + p[tri[0][1]][0]) / 2;
	p[12][1] = (p[tri[0][0]][1] + p[tri[0][1]][1]) / 2;
	p[12][2] = (p[tri[0][0]][2] + p[tri[0][1]][2]) / 2;
	tri[20][0] = tri[0][0];
	tri[20][1] = 12;
	tri[20][2] = tri[0][1];
	tri[21][0] = tri[21][1] = tri[1][0];
	tri[21][2] = tri[1][1];
	tri[22][0] = tri[22][1] = tri[22][2] = 3;
	t_make(&in, (const t_vec_t *)p, 13, tri, 23, 0);
	T_EQ_INT(rm_md5_round(&in, T_BIG, T_BIG, &out), 1);
	T_EQ_INT(t_count(&out, 1), 23 * 4);
	T_CHECK(t_weights_ok(&out));
	nv = t_skin(&out, t_pose, &pos, &idx, &ni);
	T_REQUIRE(nv > 0);

	for (i = 0; i < 3 * nv; i++)
	{
		T_CHECK(isfinite(pos[i]) && fabsf(pos[i]) < 10);
	}

	free(pos);
	free(idx);
	MD5_FreeModel(&out);
	MD5_FreeModel(&in);
}

/* a sheet of the parser's most triangles, and the caps: with a vertex or an index fewer nothing is made */
TEST(rm_md5_round_at_the_limit)
{
	enum { SIDE = 90 };
	static t_vec_t p[SIDE * SIDE];
	static int tri[2 * (SIDE - 1) * (SIDE - 1)][3];
	md5_model_t in, out;
	int x, y, n = 0;
	long nv, nt;

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			p[y * SIDE + x][0] = (float)x / SIDE - 0.5f;
			p[y * SIDE + x][1] = (float)y / SIDE - 0.5f;
			p[y * SIDE + x][2] = 0.3f * sinf((float)x * 0.2f) * cosf((float)y * 0.2f);
		}
	}

	for (y = 0; y + 1 < SIDE; y++)
	{
		for (x = 0; x + 1 < SIDE; x++)
		{
			const int a = y * SIDE + x;

			tri[n][0] = a;
			tri[n][1] = a + SIDE;
			tri[n++][2] = a + 1;
			tri[n][0] = a + 1;
			tri[n][1] = a + SIDE;
			tri[n++][2] = a + SIDE + 1;
		}
	}

	T_CHECK((SIDE * SIDE <= MD5_MAX_VERTS) && (n <= MD5_MAX_TRIS) && (n > MD5_MAX_TRIS - 1000));
	t_make(&in, (const t_vec_t *)p, SIDE * SIDE, tri, n, 0);

	T_EQ_INT(rm_md5_round(&in, T_BIG, 12l * n, &out), 1);
	nv = t_count(&out, 0);
	nt = t_count(&out, 1);
	T_EQ_INT(nt, 4l * n);
	T_EQ_INT(nv, SIDE * SIDE + (3l * (SIDE - 1) * (SIDE - 1) + 2 * (SIDE - 1)));
	T_CHECK(t_weights_ok(&out));
	MD5_FreeModel(&out);
	T_EQ_INT(rm_md5_round(&in, nv, 3 * nt, &out), 1);
	MD5_FreeModel(&out);
	T_EQ_INT(rm_md5_round(&in, nv - 1, 3 * nt, &out), 0);
	T_CHECK(!out.meshes && !out.joints && !out.num_meshes);
	T_EQ_INT(rm_md5_round(&in, nv, 3 * nt - 1, &out), 0);
	T_CHECK(!out.meshes && !out.joints && !out.num_meshes);
	MD5_FreeModel(&in);
}

/*
 * A ball with a flap on one of its sides, as two parts of a model that
 * touch: the flap's two points are a hair beside the ball's and not one
 * with them (rm_md5_points). The side they meet at stays straight in
 * both, so its middle opens no gap, and the ball's others are round.
 */
TEST(rm_md5_round_parts_that_touch)
{
	t_vec_t p[15];
	int tri[21][3], i, k, met = 0;
	md5_model_t in, out;
	unsigned short *idx;
	float *pos;
	long ni;

	T_EQ_INT(t_ball(p, tri), 20);

	for (k = 0; k < 3; k++)
	{
		p[12][k] = p[tri[0][0]][k] + 0.002f;
		p[13][k] = p[tri[0][1]][k] + 0.002f;
		p[14][k] = 2 * (p[12][k] + p[13][k]);
	}

	tri[20][0] = 13;
	tri[20][1] = 12;
	tri[20][2] = 14;
	t_make(&in, (const t_vec_t *)p, 15, tri, 21, 0);
	T_REQUIRE(rm_md5_round(&in, T_BIG, T_BIG, &out) == 1);
	T_REQUIRE(t_skin(&out, t_bind, &pos, &idx, &ni) > 0);

	/* the middle of each side of the ball: a triangle's four are {a, ab, ca}, {ab, bc, ca}, ... */
	for (i = 0; i < 60; i++)
	{
		static const int at[3] = { 1, 4, 2 };
		const float *a = p[tri[i / 3][i % 3]], *b = p[tri[i / 3][(i % 3 + 1) % 3]];
		const float *x = &pos[3 * idx[12 * (i / 3) + at[i % 3]]], *y = &pos[3 * idx[12 * 20 + 1]];
		const float off[3] = { x[0] - (a[0] + b[0]) / 2, x[1] - (a[1] + b[1]) / 2, x[2] - (a[2] + b[2]) / 2 };
		const float bent = sqrtf(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);

		if (((a == p[tri[0][0]]) && (b == p[tri[0][1]])) || ((b == p[tri[0][0]]) && (a == p[tri[0][1]])))
		{
			met++;
			T_CHECK(bent < 1e-5f);
			T_CHECK((fabsf(x[0] - y[0]) < 0.0021f) && (fabsf(x[1] - y[1]) < 0.0021f) && (fabsf(x[2] - y[2]) < 0.0021f));
		}
		else
		{
			T_CHECK(bent > 0.05f);
		}
	}

	T_EQ_INT(met, 2);
	free(pos);
	free(idx);
	MD5_FreeModel(&out);
	MD5_FreeModel(&in);
}

/* three vertices of six joints each: a new one has the four that hold most of it, made to sum to one, at the edge's middle */
TEST(rm_md5_round_keeps_four_joints)
{
	static const float bias[6] = { 0.30f, 0.25f, 0.20f, 0.15f, 0.06f, 0.04f };
	static const t_vec_t p[3] = { { 0, 0, 0 }, { 1, 0, 0.5f }, { 0, 1, 1 } };
	static const int want[4] = { 2, 3, 0, 4 };      /* the first edge's: 0.25, 0.20, 0.15 and 0.13 */
	static const float half[4] = { 0.25f, 0.20f, 0.15f, 0.13f };
	md5_model_t in, out;
	md5_mesh_t *me;
	float pos[6 * 3], nrm[6 * 3];
	int seen[3] = { 0, 0, 0 };
	int i, j, k;

	memset(&in, 0, sizeof(in));
	in.num_joints = 8;
	in.joints = calloc(8, sizeof(in.joints[0]));
	in.num_meshes = 1;
	in.meshes = me = calloc(1, sizeof(in.meshes[0]));

	for (i = 0; i < 8; i++)
	{
		in.joints[i].parent = i - 1;
		in.joints[i].bind.orient[3] = 1;
		in.joints[i].bind.scale = 1;
	}

	me->num_verts = 3;
	me->num_tris = 1;
	me->num_weights = 18;
	me->verts = calloc(3, sizeof(me->verts[0]));
	me->tris = calloc(1, sizeof(me->tris[0]));
	me->weights = calloc(18, sizeof(me->weights[0]));

	for (i = 0; i < 3; i++)
	{
		me->tris[0][i] = i;
		me->verts[i].start_weight = 6 * i;
		me->verts[i].num_weights = 6;

		for (k = 0; k < 6; k++)
		{
			me->weights[6 * i + k].joint = (2 * i + k) % 8;
			me->weights[6 * i + k].bias = bias[k];
			memcpy(me->weights[6 * i + k].pos, p[i], sizeof(p[i]));
		}
	}

	T_REQUIRE(rm_md5_round(&in, T_BIG, T_BIG, &out) == 1);
	me = &out.meshes[0];
	T_EQ_INT(me->num_verts, 6);
	{
		md5_pose_t joints[8];

		for (i = 0; i < 8; i++)
		{
			joints[i] = out.joints[i].bind;
		}

		T_REQUIRE(MD5_SkinMesh(&out, 0, joints, 8, pos, nrm, 6, NULL) == MD5_OK);
	}

	for (i = 3; i < 6; i++)
	{
		const md5_vert_t *v = &me->verts[i];
		float sum = 0;
		int e = -1;

		T_EQ_INT(v->num_weights, RM_MD5_ROUND_WEIGHTS);
		T_REQUIRE((v->start_weight >= 0) && (v->start_weight + v->num_weights <= me->num_weights));

		for (j = 0; j < v->num_weights; j++)
		{
			sum += me->weights[v->start_weight + j].bias;
		}

		T_CHECK(fabsf(sum - 1) < 1e-5f);

		/* it is in the middle of one of the three edges, each once */
		for (k = 0; k < 3; k++)
		{
			const float *a = p[k], *b = p[(k + 1) % 3], *at = &pos[3 * i];

			if ((fabsf(at[0] - (a[0] + b[0]) / 2) < 1e-4f) && (fabsf(at[1] - (a[1] + b[1]) / 2) < 1e-4f) &&
				(fabsf(at[2] - (a[2] + b[2]) / 2) < 1e-4f))
			{
				e = k;
				seen[k]++;
			}
		}

		T_CHECK(e >= 0);

		for (j = 0; (e == 0) && (j < 4); j++)
		{
			const md5_weight_t *w = &me->weights[v->start_weight + j];

			T_EQ_INT(w->joint, want[j]);
			T_CHECK(fabsf(w->bias - half[j] / 0.73f) < 1e-5f);
		}
	}

	T_CHECK((seen[0] == 1) && (seen[1] == 1) && (seen[2] == 1));
	MD5_FreeModel(&out);
	MD5_FreeModel(&in);
}

static unsigned long long t_seed;

static unsigned
t_rnd(unsigned n)
{
	t_seed ^= t_seed << 13;
	t_seed ^= t_seed >> 7;
	t_seed ^= t_seed << 17;
	return (unsigned)(t_seed >> 16) % n;
}

static float
t_coord(unsigned kind)
{
	const float s = (float)((int)t_rnd(3) - 1);

	return (kind == 0) ? s : (kind == 1) ? 65536 * s : (kind == 2) ? 1e-20f * s : 0.01f * (float)((int)t_rnd(20001) - 10000);
}

/*
 * A model inside the parser's bounds (md5.c: coordinates to 65536, biases
 * to 4 either way, 1 to 16 weights a vertex, unit quaternions) and of no
 * more sense than that: triangles of random vertices, the same one twice
 * among them, so edges of any number of faces, and biases that sum to
 * anything. shared: every mesh has the first one's weights, so their
 * vertices are points in common.
 */
static void
t_hostile(md5_model_t *m, int big)
{
	static const float bias[8] = { 0, 0.5f, 1, -1, 4, -4, 1e-30f, 0.25f };
	const unsigned kind = t_rnd(4);
	const int shared = t_rnd(2) == 0;
	int i, k, n;

	memset(m, 0, sizeof(*m));
	m->num_joints = 1 + (int)t_rnd(8);
	m->joints = calloc((size_t)m->num_joints, sizeof(m->joints[0]));
	m->num_meshes = 1 + (int)t_rnd(4);
	m->meshes = calloc((size_t)m->num_meshes, sizeof(m->meshes[0]));

	for (i = 0; i < m->num_joints; i++)
	{
		md5_pose_t *b = &m->joints[i].bind;
		float l = 0;

		m->joints[i].parent = i - 1;
		b->scale = 1;

		for (k = 0; k < 4; k++)
		{
			b->orient[k] = 0.1f + 0.01f * (float)t_rnd(100);
			l += b->orient[k] * b->orient[k];
		}

		for (k = 0; k < 4; k++)
		{
			b->orient[k] /= sqrtf(l);
		}

		for (k = 0; k < 3; k++)
		{
			b->pos[k] = t_coord(kind);
		}
	}

	for (n = 0; n < m->num_meshes; n++)
	{
		md5_mesh_t *me = &m->meshes[n];

		me->num_verts = 1 + (int)t_rnd(big ? 8192 : 30);
		me->num_tris = 1 + (int)t_rnd(big ? 4096 : 80);
		me->num_weights = (shared && n) ? m->meshes[0].num_weights : 1 + (int)t_rnd(40);
		me->verts = calloc((size_t)me->num_verts, sizeof(me->verts[0]));
		me->tris = calloc((size_t)me->num_tris, sizeof(me->tris[0]));
		me->weights = calloc((size_t)me->num_weights, sizeof(me->weights[0]));

		for (i = 0; i < me->num_weights; i++)
		{
			me->weights[i].joint = (int)t_rnd((unsigned)m->num_joints);
			me->weights[i].bias = bias[t_rnd(8)];

			for (k = 0; k < 3; k++)
			{
				me->weights[i].pos[k] = t_coord(kind);
			}
		}

		if (shared && n)
		{
			memcpy(me->weights, m->meshes[0].weights, (size_t)me->num_weights * sizeof(me->weights[0]));
		}

		for (i = 0; i < me->num_verts; i++)
		{
			const int most = (me->num_weights < MD5_MAX_VERT_WEIGHTS) ? me->num_weights : MD5_MAX_VERT_WEIGHTS;

			me->verts[i].num_weights = t_rnd(2) ? 1 : 1 + (int)t_rnd((unsigned)most);
			me->verts[i].start_weight = (int)t_rnd((unsigned)(me->num_weights - me->verts[i].num_weights + 1));
			me->verts[i].st[0] = 0.01f * (float)t_rnd(100);
			me->verts[i].st[1] = 0.01f * (float)t_rnd(100);
		}

		for (i = 0; i < me->num_tris; i++)
		{
			for (k = 0; k < 3; k++)
			{
				me->tris[i][k] = (int)t_rnd((unsigned)me->num_verts);
			}
		}
	}
}

/* what of out, made of in, a draw would read past its end or could not draw; NULL for nothing */
static const char *
t_wrong(const md5_model_t *in, const md5_model_t *out)
{
	static float pos[16384 * 3], nrm[16384 * 3];
	md5_pose_t joints[8];
	int i, k, n;

	if ((out->num_meshes != in->num_meshes) || (out->num_joints != in->num_joints) || (t_count(out, 0) > 16384) ||
		(t_count(out, 1) != 4 * t_count(in, 1)) || (t_count(out, 1) > 16384) ||
		(MD5_BindPose(out, joints, 8, NULL) != MD5_OK))
	{
		return "the counts";
	}

	for (n = 0; n < out->num_meshes; n++)
	{
		const md5_mesh_t *me = &out->meshes[n];

		for (i = 0; i < 3 * me->num_tris; i++)
		{
			if ((me->tris[i / 3][i % 3] < 0) || (me->tris[i / 3][i % 3] >= me->num_verts))
			{
				return "a triangle's index";
			}
		}

		for (i = 0; i < me->num_verts; i++)
		{
			const md5_vert_t *v = &me->verts[i];

			if ((v->num_weights < 1) || (v->num_weights > MD5_MAX_VERT_WEIGHTS) || (v->start_weight < 0) ||
				(v->start_weight > me->num_weights - v->num_weights))
			{
				return "a vertex's weights";
			}
		}

		for (i = 0; i < me->num_weights; i++)
		{
			const md5_weight_t *w = &me->weights[i];

			if ((w->joint < 0) || (w->joint >= out->num_joints))
			{
				return "a weight's joint";
			}

			if (!isfinite(w->bias) || !isfinite(w->pos[0]) || !isfinite(w->pos[1]) || !isfinite(w->pos[2]))
			{
				return "a weight that is no number";
			}
		}

		if (MD5_SkinMesh(out, n, joints, out->num_joints, pos, nrm, me->num_verts, NULL) != MD5_OK)
		{
			return "the skinning";
		}

		for (i = 0; i < me->num_verts; i++)
		{
			for (k = 0; k < 3; k++)
			{
				if (!isfinite(pos[3 * i + k]))
				{
					return "a place that is no number";
				}
			}
		}
	}

	return NULL;
}

/* 3000 seeded models that the parser would pass, one in 100 of them large: each is refused with nothing left, or can be drawn */
TEST(rm_md5_round_hostile_models)
{
	int i, made = 0, refused = 0, bad = 0;

	t_seed = 88172645463325252ull;

	for (i = 0; i < 3000; i++)
	{
		md5_model_t in, out;
		const char *why = NULL;

		t_hostile(&in, i % 100 == 99);

		if (rm_md5_round(&in, 16384, 3l * 16384, &out))
		{
			made++;
			why = t_wrong(&in, &out);
			MD5_FreeModel(&out);
		}
		else
		{
			refused++;
			why = (out.meshes || out.joints || out.num_meshes || out.num_joints) ? "something left of a refused one" : NULL;
		}

		MD5_FreeModel(&in);

		if (why && (bad++ < 5))
		{
			t_fail(__FILE__, __LINE__, "model %d: %s", i, why);
		}
	}

	T_CHECK((made > 2900) && (refused > 10));
}

/* the changes of shape over n views whose work is work[i % period] of a room of 1000 */
static int
t_changes(int *wait, const int *work, int period, int n, int *last)
{
	int i, changes = 0;

	for (i = 0; i < n; i++)
	{
		const int w = work[i % period], round = rm_md5_round_wait(wait, w <= 1000, w <= 875);

		T_CHECK(!round || (w <= 1000));
		changes += round != *last;
		*last = round;
	}

	return changes;
}

/*
 * Views round the limit: the first without room is plain, and the models
 * stay plain until RM_MD5_ROUND_VIEWS views in a row were under the lower
 * limit. Works that go over the limit and back at every view change the
 * shape once and not at every view.
 */
TEST(rm_md5_round_wait_round_the_limit)
{
	static const int over_under[2] = { 1001, 999 }, over_low[2] = { 1001, 500 }, full[1] = { 1000 }, low[1] = { 875 },
		over[1] = { 1001 }, dip[RM_MD5_ROUND_VIEWS] = { 876 };     /* the others 0 */
	int wait = 0, last = 1;

	/* with room, up to the last of it, from the first view on */
	T_EQ_INT(t_changes(&wait, full, 1, 100, &last), 0);
	T_EQ_INT(last, 1);

	/* over and just under by turns, then over and far under: one change, at the first */
	T_EQ_INT(t_changes(&wait, over_under, 2, 1000, &last), 1);
	T_EQ_INT(last, 0);
	T_EQ_INT(t_changes(&wait, over_low, 2, 1000, &last), 0);

	/* room again, but not under the lower limit: plain for good; nor with one view above it in each 30 */
	T_EQ_INT(t_changes(&wait, full, 1, 1000, &last), 0);
	T_EQ_INT(t_changes(&wait, dip, RM_MD5_ROUND_VIEWS, 1000 * RM_MD5_ROUND_VIEWS, &last), 0);

	/* under it: plain for one view less than the wait, and rounder from the next on, up to the room */
	T_EQ_INT(t_changes(&wait, over, 1, 1, &last), 0);
	T_EQ_INT(t_changes(&wait, low, 1, RM_MD5_ROUND_VIEWS - 1, &last), 0);
	T_EQ_INT(t_changes(&wait, low, 1, 1, &last), 1);
	T_EQ_INT(last, 1);
	T_EQ_INT(t_changes(&wait, full, 1, 1000, &last), 0);
	T_EQ_INT(last, 1);
}
