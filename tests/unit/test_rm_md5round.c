/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * ref_metal's round heads and forearms (TASK438),
 * src/client/refresh/metal/rm_md5round.c, on dolls made here: a body with
 * a head on a neck, an arm with a forearm between an upper arm and a hand,
 * and a plate with square edges that hangs on the head's joint. Each is a
 * closed tube with a seam of the texture along it. No game data is used.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_md5.h"

enum { J_ROOT, J_CHEST, J_HEAD, J_UPPER, J_LOWER, J_HAND, J_NUM };
enum { D_BODY = 1, D_ARM = 2, D_PLATE = 4 };

#define D_FILEV 512
#define D_FILET 1024
#define D_MAXV 16384
#define D_FRAMES 24
#define D_HEAD_R 4.0f
#define D_ARM_R 1.5f

typedef struct
{
	md5_model_t model;
	md5_joint_t joints[J_NUM];
	md5_mesh_t meshes[3];
	md5_vert_t verts[D_FILEV];
	md5_weight_t weights[2 * D_FILEV];
	int tris[D_FILET][3];
	int joint[D_FILEV];                 /* the joint that holds most of each vertex */
	int hard[D_FILEV][2], nhard;        /* the plate's square edges, by their vertices */
	long nv, nw, nt, nidx;
	unsigned short idx[3 * D_FILET], pt[D_FILEV];
	float uv[D_FILEV][2], bind[3 * D_FILEV];
} doll_t;

/* a closed tube along z as one mesh: rings of sides vertices, and one more on the texture's seam, between two poles */
static void
d_tube(doll_t *d, int sides, int rings, const float *radius, const float *z, const int (*joint)[2], float cx, float zb,
		float zt, int square)
{
	md5_mesh_t *mesh = &d->meshes[d->model.num_meshes++];
	const long v0 = d->nv, w0 = d->nw, t0 = d->nt;
	int r, s, k;

	for (r = -1; r <= rings; r++)
	{
		const int ring = (r < 0) ? 0 : (r == rings) ? rings - 1 : r, pole = (r < 0) || (r == rings);

		for (s = 0; s <= (pole ? 0 : sides); s++)
		{
			const double a = 2.0 * M_PI * (double)(s % sides) / sides;
			const float p[3] = { pole ? cx : cx + radius[ring] * (float)cos(a), pole ? 1.0f : 1.0f + radius[ring] * (float)sin(a),
				(r < 0) ? zb : (r == rings) ? zt : z[r] };
			md5_vert_t *v = &d->verts[d->nv];

			v->st[0] = pole ? 0.5f : (float)s / (float)sides;
			v->st[1] = (float)(r + 1) / (float)(rings + 1);
			v->start_weight = (int)(d->nw - w0);
			v->num_weights = (joint[ring][1] >= 0) ? 2 : 1;
			d->joint[d->nv++] = joint[ring][0];

			for (k = 0; k < v->num_weights; k++)
			{
				md5_weight_t *w = &d->weights[d->nw++];

				w->joint = joint[ring][k];
				w->bias = (v->num_weights == 1) ? 1.0f : k ? 0.4f : 0.6f;
				w->pos[0] = p[0] - d->joints[w->joint].bind.pos[0];
				w->pos[1] = p[1] - d->joints[w->joint].bind.pos[1];
				w->pos[2] = p[2] - d->joints[w->joint].bind.pos[2];
			}
		}
	}

#define D_AT(R, S) (1 + (R) * (sides + 1) + (S))

	for (s = 0; s < sides; s++)
	{
		const int top = 1 + rings * (sides + 1);
		const int fan[2][3] = { { 0, D_AT(0, s + 1), D_AT(0, s) }, { top, D_AT(rings - 1, s), D_AT(rings - 1, s + 1) } };

		memcpy(d->tris[d->nt], fan, sizeof(fan));
		d->nt += 2;

		for (r = 0; r + 1 < rings; r++)
		{
			const int quad[2][3] = { { D_AT(r, s), D_AT(r, s + 1), D_AT(r + 1, s + 1) },
				{ D_AT(r, s), D_AT(r + 1, s + 1), D_AT(r + 1, s) } };

			memcpy(d->tris[d->nt], quad, sizeof(quad));
			d->nt += 2;
		}
	}

	for (r = 0; square && (r < rings); r++)
	{
		for (s = 0; s <= sides; s++)
		{
			const int edge[2][2] = { { (int)v0 + D_AT(r, s), (int)v0 + D_AT(r + 1, s) },
				{ (int)v0 + D_AT(r, s), (int)v0 + D_AT(r, (s + 1) % (sides + 1)) } };

			for (k = (r + 1 < rings) ? 0 : 1; k < (((r == 0) || (r + 1 == rings)) && (s < sides) ? 2 : 1); k++)
			{
				memcpy(d->hard[d->nhard++], edge[k], sizeof(edge[k]));
			}
		}
	}

#undef D_AT

	mesh->num_verts = (int)(d->nv - v0);
	mesh->verts = d->verts + v0;
	mesh->num_weights = (int)(d->nw - w0);
	mesh->weights = d->weights + w0;
	mesh->num_tris = (int)(d->nt - t0);
	mesh->tris = d->tris + t0;
}

static int d_folded = -1;       /* a joint whose part is folded into one point, as an md5scale of 0 does; -1: none */

/* the frame's joints: the bind pose at frame 0, then each joint turned and moved on its own */
static void
d_pose(const doll_t *d, int frame, md5_pose_t *out)
{
	unsigned int seed = 12345u + 977u * (unsigned int)frame;
	int j, k;

	for (j = 0; j < J_NUM; j++)
	{
		float q[4], len = 0;

		out[j] = d->joints[j].bind;

		for (k = 0; frame && (k < 4); k++)
		{
			seed = seed * 1664525u + 1013904223u;
			q[k] = ((k == 3) ? 2.0f : 0.0f) + (float)(seed >> 8) / 16777216.0f - 0.5f;
			len += q[k] * q[k];
			out[j].pos[k % 3] += (float)(seed >> 20) / 1024.0f;
		}

		for (k = 0; frame && (k < 4); k++)
		{
			out[j].orient[k] = q[k] / sqrtf(len);
		}

		out[j].scale = (j == d_folded) ? 0.0f : 1.0f;
	}
}

static void
d_skin(const doll_t *d, int frame, float *pos)
{
	static float nrm[3 * D_FILEV];
	md5_pose_t pose[J_NUM];
	long first = 0;
	int i;

	d_pose(d, frame, pose);

	for (i = 0; i < d->model.num_meshes; i++)
	{
		T_REQUIRE(MD5_SkinMesh(&d->model, i, pose, J_NUM, pos + 3 * first, nrm + 3 * first, (int)(D_FILEV - first),
				NULL) == MD5_OK);
		first += d->model.meshes[i].num_verts;
	}
}

static void
d_make(doll_t *d, int what, const char *const *names)
{
	static const char *const usual[J_NUM] = { "Root", "Chest", "Head", "L_UpperArm", "L_LowerArm", "L_Hand" };
	/* the neck hangs more on the chest; the head's rings lie on a ball of D_HEAD_R about z 11 */
	static const float body_r[] = { 3, 3, 3, 2, 2.6458f, 3.7081f, 4, 3.7081f, 2.6458f }, body_z[] = { 0, 2, 4, 7, 8, 9.5f, 11,
		12.5f, 14 };
	static const int body_j[][2] = { { J_CHEST, -1 }, { J_CHEST, -1 }, { J_CHEST, -1 }, { J_CHEST, J_HEAD }, { J_HEAD, -1 },
		{ J_HEAD, -1 }, { J_HEAD, -1 }, { J_HEAD, -1 }, { J_HEAD, -1 } };
	static const float arm_r[] = { D_ARM_R, D_ARM_R, D_ARM_R, D_ARM_R, D_ARM_R, D_ARM_R, D_ARM_R, D_ARM_R, D_ARM_R, D_ARM_R },
		arm_z[] = { 0, 2, 4, 6, 8, 10, 12, 14, 16, 18 };
	static const int arm_j[][2] = { { J_UPPER, -1 }, { J_UPPER, -1 }, { J_UPPER, J_LOWER }, { J_LOWER, -1 }, { J_LOWER, -1 },
		{ J_LOWER, -1 }, { J_LOWER, -1 }, { J_LOWER, -1 }, { J_HAND, J_LOWER }, { J_HAND, -1 } };
	static const float plate_r[] = { 1, 1, 1 }, plate_z[] = { 20, 21, 22 };
	static const int plate_j[][2] = { { J_HEAD, -1 }, { J_HEAD, -1 }, { J_HEAD, -1 } };
	int j;

	memset(d, 0, sizeof(*d));
	d->model.num_joints = J_NUM;
	d->model.joints = d->joints;
	d->model.meshes = d->meshes;

	for (j = 0; j < J_NUM; j++)
	{
		snprintf(d->joints[j].name, sizeof(d->joints[j].name), "%s", (names ? names : usual)[j]);
		d->joints[j].parent = j - 1;
		d->joints[j].bind.pos[0] = (float)j;
		d->joints[j].bind.pos[2] = 3.0f * (float)j;
		d->joints[j].bind.orient[3] = 1.0f;
		d->joints[j].bind.scale = 1.0f;
	}

	if (what & D_BODY)
	{
		d_tube(d, 8, 9, body_r, body_z, body_j, 0, -0.5f, 15, 0);
	}

	if (what & D_ARM)
	{
		d_tube(d, 8, 10, arm_r, arm_z, arm_j, 20, -0.5f, 18.5f, 0);
	}

	if (what & D_PLATE)
	{
		d_tube(d, 4, 3, plate_r, plate_z, plate_j, 40, 20, 22, 1);
	}

	d->nidx = rm_md5_indices(&d->model, d->idx, 3 * D_FILET);
	T_REQUIRE(d->nidx == 3 * d->nt);
	T_REQUIRE(rm_md5_uvs(&d->model, d->uv, D_FILEV) == d->nv);
	T_REQUIRE(rm_md5_points(&d->model, d->pt, D_FILEV) > 0);
	d_skin(d, 0, d->bind);
}

static int
d_round(const doll_t *d, long vcap, long icap, rm_md5_round_t *r)
{
	return rm_md5_round(&d->model, d->bind, d->idx, d->nidx, (const float (*)[2])d->uv, d->pt, d->pt, d->nv, vcap, icap,
			r);
}

typedef struct
{
	float p[2][3];
	int dir;
} d_side_t;

static int
d_side_cmp(const void *a, const void *b)
{
	return memcmp(((const d_side_t *)a)->p, ((const d_side_t *)b)->p, sizeof(((const d_side_t *)a)->p));
}

/* the sides of the triangles, by the bytes of their two places, that no other triangle has the other way round */
static long
d_open(const float *pos, const unsigned short *idx, long nidx)
{
	d_side_t *s = malloc((size_t)nidx * sizeof(*s));
	long i, j, open = 0;

	T_REQUIRE(s != NULL);

	for (i = 0; i < nidx; i++)
	{
		const float *a = pos + 3 * idx[i], *b = pos + 3 * idx[i - i % 3 + (i + 1) % 3];

		s[i].dir = (memcmp(a, b, 3 * sizeof(float)) < 0) ? 1 : -1;
		memcpy(s[i].p[0], (s[i].dir > 0) ? a : b, 3 * sizeof(float));
		memcpy(s[i].p[1], (s[i].dir > 0) ? b : a, 3 * sizeof(float));
	}

	qsort(s, (size_t)nidx, sizeof(*s), d_side_cmp);

	for (i = 0; i < nidx; i = j)
	{
		long sum = 0;

		for (j = i; (j < nidx) && !d_side_cmp(&s[i], &s[j]); j++)
		{
			sum += s[j].dir;
		}

		open += labs(sum) + ((j - i) % 2);
	}

	free(s);
	return open;
}

static double
d_volume(const float *pos, const unsigned short *idx, long nidx)
{
	double v = 0;
	long i;

	for (i = 0; i < nidx; i += 3)
	{
		const float *a = pos + 3 * idx[i], *b = pos + 3 * idx[i + 1], *c = pos + 3 * idx[i + 2];

		v += (double)a[0] * ((double)b[1] * c[2] - (double)b[2] * c[1]) +
			(double)a[1] * ((double)b[2] * c[0] - (double)b[0] * c[2]) +
			(double)a[2] * ((double)b[0] * c[1] - (double)b[1] * c[0]);
	}

	return fabs(v) / 6.0;
}

static doll_t s_doll, s_twin;
static float s_in[3 * D_FILEV], s_out[3 * D_MAXV], s_tmp[3 * D_MAXV], s_out2[3 * D_MAXV];

TEST(rm_md5round_part_names)
{
	static const char *const gun[J_NUM] = { "HEAD", "Forehead_Plate", "R_LowerArm", "Handle", "l_forearm", "Left_hand" };
	int want[J_NUM] = { 0, 0, 1, 0, 1, 0 }, j;

	d_make(&s_doll, D_BODY, NULL);

	for (j = 0; j < J_NUM; j++)
	{
		T_EQ_INT(rm_md5_round_part(&s_doll.model, j), want[j]);
	}

	/* the arm that ends in a gun's handle is no forearm of flesh; a hand two joints on makes none either */
	d_make(&s_doll, D_BODY, gun);
	want[0] = want[1] = want[4] = 1;
	want[2] = 0;

	for (j = 0; j < J_NUM; j++)
	{
		T_EQ_INT(rm_md5_round_part(&s_doll.model, j), want[j]);
	}

	s_doll.joints[5].parent = 3;
	T_EQ_INT(rm_md5_round_part(&s_doll.model, 4), 0);
}

/* no gap in any frame: every side of the closed dolls still has its other triangle, at the same bytes */
TEST(rm_md5round_no_gap_in_any_frame)
{
	rm_md5_round_t r;
	long seam = 0, i;
	int f;

	d_make(&s_doll, D_BODY | D_ARM | D_PLATE, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));
	T_EQ_INT(r.nfile, s_doll.nv);
	T_CHECK(r.nverts > r.nfile);
	T_CHECK(r.nindices > s_doll.nidx);

	for (i = 0; i < r.nindices; i++)
	{
		T_REQUIRE(r.idx[i] < r.nverts);
	}

	for (i = 0; i < r.nverts; i++)
	{
		T_REQUIRE((r.same[i] <= i) && (r.same[r.same[i]] == r.same[i]));
		seam += (i >= r.nfile) && (r.same[i] != i);
	}

	T_CHECK(seam > 0);   /* the seam of the texture runs through the round parts */

	for (f = 0; f < D_FRAMES; f++)
	{
		d_skin(&s_doll, f, s_in);
		T_EQ_INT(d_open(s_in, s_doll.idx, s_doll.nidx), 0);
		rm_md5_round_frame(&r, s_in, s_out, s_tmp);
		T_EQ_INT(d_open(s_out, r.idx, r.nindices), 0);

		for (i = 0; i < r.nverts; i++)
		{
			T_REQUIRE(!memcmp(&s_out[3 * i], &s_out[3 * r.same[i]], 3 * sizeof(float)));
		}
	}

	/* by the points alone, which no frame changes: every side has its other triangle */
	for (i = 0; i < r.nverts; i++)
	{
		s_tmp[3 * i] = (float)r.same[i];
		s_tmp[3 * i + 1] = s_tmp[3 * i + 2] = 0;
	}

	T_EQ_INT(d_open(s_tmp, r.idx, r.nindices), 0);

	/* a frame that folds the head into one point, as the frames of a head shot off do: every vertex still with its point */
	d_folded = J_HEAD;
	d_skin(&s_doll, 5, s_in);
	d_folded = -1;
	rm_md5_round_frame(&r, s_in, s_out, s_tmp);

	for (i = 0; i < r.nverts; i++)
	{
		T_REQUIRE(isfinite(s_out[3 * i]) && isfinite(s_out[3 * i + 1]) && isfinite(s_out[3 * i + 2]));
		T_REQUIRE(!memcmp(&s_out[3 * i], &s_out[3 * r.same[i]], 3 * sizeof(float)));
	}

	d_skin(&s_doll, 5, s_in);
	rm_md5_round_frame(&r, s_in, s_out, s_tmp);

	/* and the count sees a gap: one new vertex on the seam a little off */
	for (i = r.nverts - 1; r.same[i] == i; i--)
	{
	}

	s_out[3 * i] += 0.001f;
	T_CHECK(d_open(s_out, r.idx, r.nindices) > 0);
	rm_md5_round_free(&r);
	T_CHECK(!r.idx && !r.nverts);
}

/* whether the triangles idx have a side from vertex a to vertex b */
static int
d_has_side(const unsigned short *idx, long nidx, int a, int b)
{
	long i;

	for (i = 0; i < nidx; i++)
	{
		if ((idx[i] == a) && (idx[i - i % 3 + (i + 1) % 3] == b))
		{
			return 1;
		}
	}

	return 0;
}

/* what is not of a round part, and the plate's square edges, are where the file has them in every frame */
TEST(rm_md5round_kept_edges_stay)
{
	static unsigned char stay[D_FILEV];
	rm_md5_round_t r;
	long i, moved = 0, ends = 0;
	int f, k;

	d_make(&s_doll, D_BODY | D_ARM | D_PLATE, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));
	memset(stay, 0, sizeof(stay));
	T_EQ_INT(s_doll.nhard, 18);

	for (i = 0; i < s_doll.nidx; i++)
	{
		const int a = s_doll.idx[i], b = s_doll.idx[i - i % 3 + (i + 1) % 3], c = s_doll.idx[i - i % 3 + (i + 2) % 3];

		/* a side of a triangle with a corner on the chest, the upper arm or the hand is not cut */
		if (!rm_md5_round_part(&s_doll.model, s_doll.joint[a]) ||
			!rm_md5_round_part(&s_doll.model, s_doll.joint[b]) ||
			!rm_md5_round_part(&s_doll.model, s_doll.joint[c]))
		{
			T_CHECK(d_has_side(r.idx, r.nindices, a, b));
			stay[a] = stay[b] = 1;
			ends += rm_md5_round_part(&s_doll.model, s_doll.joint[a]);
		}
	}

	T_CHECK(ends > 0);   /* where the head meets the neck, and the forearm the elbow and the cuff */

	for (i = 0; i < s_doll.nhard; i++)
	{
		T_CHECK(d_has_side(r.idx, r.nindices, s_doll.hard[i][0], s_doll.hard[i][1]) ||
			d_has_side(r.idx, r.nindices, s_doll.hard[i][1], s_doll.hard[i][0]));
	}

	for (f = 0; f < D_FRAMES; f++)
	{
		d_skin(&s_doll, f, s_in);
		rm_md5_round_frame(&r, s_in, s_out, s_tmp);

		for (i = 0; i < s_doll.nv; i++)
		{
			const int same = !memcmp(&s_in[3 * i], &s_out[3 * i], 3 * sizeof(float));

			if (!rm_md5_round_part(&s_doll.model, s_doll.joint[i]) || stay[i])
			{
				T_CHECK(same);
			}

			moved += !same;
		}

		for (i = 0; i < s_doll.nhard; i++)
		{
			for (k = 0; k < 2; k++)
			{
				T_CHECK(!memcmp(&s_in[3 * s_doll.hard[i][k]], &s_out[3 * s_doll.hard[i][k]], 3 * sizeof(float)));
			}
		}
	}

	T_CHECK(moved > 0);

	/* the plate is as thick as it was: no new vertex outside its square or its two ends */
	d_skin(&s_doll, 0, s_in);
	rm_md5_round_frame(&r, s_in, s_out, s_tmp);

	for (i = 0; i < r.nverts; i++)
	{
		if (s_out[3 * i] > 30.0f)
		{
			T_CHECK(fabsf(s_out[3 * i] - 40.0f) + fabsf(s_out[3 * i + 1] - 1.0f) <= 1.0001f);
			T_CHECK((s_out[3 * i + 2] >= 19.9999f) && (s_out[3 * i + 2] <= 22.0001f));
		}
	}

	rm_md5_round_free(&r);
}

/* a round part is round and no smaller: the head's new vertices lie near its ball, the forearm's near its tube */
TEST(rm_md5round_round_and_no_smaller)
{
	rm_md5_round_t r;
	double before, after;
	long i, n = 0;

	d_make(&s_doll, D_BODY, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));
	rm_md5_round_frame(&r, s_doll.bind, s_out, s_tmp);
	before = d_volume(s_doll.bind, s_doll.idx, s_doll.nidx);
	after = d_volume(s_out, r.idx, r.nindices);
	T_CHECK(after >= before);
	T_CHECK(after <= 1.12 * before);

	/* the file's head is an eight-sided ball whose sides' middles are 0.924 of its radius out, and less along a diagonal */
	for (i = 0; i < r.nverts; i++)
	{
		const float *p = &s_out[3 * i];
		const double d = sqrt((double)p[0] * p[0] + ((double)p[1] - 1) * ((double)p[1] - 1) + ((double)p[2] - 11) *
				((double)p[2] - 11));

		if (p[2] >= 9.4f)
		{
			T_CHECK((d >= 0.96 * D_HEAD_R) && (d <= 1.04 * D_HEAD_R));
			n++;
		}
	}

	T_CHECK(n > 200);
	rm_md5_round_free(&r);

	d_make(&s_doll, D_ARM, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));
	rm_md5_round_frame(&r, s_doll.bind, s_out, s_tmp);
	before = d_volume(s_doll.bind, s_doll.idx, s_doll.nidx);
	after = d_volume(s_out, r.idx, r.nindices);
	T_CHECK(after >= before);
	T_CHECK(after <= 1.05 * before);

	for (i = 0, n = 0; i < r.nverts; i++)
	{
		const float *p = &s_out[3 * i];
		const double d = sqrt(((double)p[0] - 20) * ((double)p[0] - 20) + ((double)p[1] - 1) * ((double)p[1] - 1));

		/* between the two rings next to the elbow and the cuff, which stay */
		if ((p[2] >= 9.9f) && (p[2] <= 12.1f))
		{
			T_CHECK((d >= 0.96 * D_ARM_R) && (d <= 1.04 * D_ARM_R));
			n++;
		}
	}

	T_CHECK(n > 40);
	rm_md5_round_free(&r);
}

/* the skin: the file's vertices keep their coordinates, a new one is halfway between the two ends of a side */
TEST(rm_md5round_texture_coordinates)
{
	const rm_md5_round_level_t *lv;
	rm_md5_round_t r;
	long i, j;

	d_make(&s_doll, D_BODY | D_ARM | D_PLATE, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));
	T_EQ_MEM(r.uv, s_doll.uv, (size_t)s_doll.nv * sizeof(r.uv[0]));
	lv = &r.level[0];
	T_EQ_INT(lv->nin, s_doll.nv);

	for (i = lv->nin; i < lv->nout; i++)
	{
		const unsigned short *q = lv->mid[i - lv->nin];

		for (j = 0; j < s_doll.nidx; j++)
		{
			const int a = s_doll.idx[j], b = s_doll.idx[j - j % 3 + (j + 1) % 3];

			if ((((s_doll.pt[a] == q[0]) && (s_doll.pt[b] == q[1])) || ((s_doll.pt[a] == q[1]) && (s_doll.pt[b] == q[0]))) &&
				(r.uv[i][0] == 0.5f * (s_doll.uv[a][0] + s_doll.uv[b][0])) &&
				(r.uv[i][1] == 0.5f * (s_doll.uv[a][1] + s_doll.uv[b][1])))
			{
				break;
			}
		}

		T_CHECK(j < s_doll.nidx);
	}

	rm_md5_round_free(&r);
}

/* the nearest place to p on the triangle a b c, as weights of the three (Ericson); the squared distance to it */
static float
d_nearest(const float *p, const float *a, const float *b, const float *c, float *w)
{
	float ab[3], ac[3], ap[3], bp[3], cp[3], d[6], va, vb, vc, v, len = 0;
	int k;

	for (k = 0; k < 3; k++)
	{
		ab[k] = b[k] - a[k];
		ac[k] = c[k] - a[k];
		ap[k] = p[k] - a[k];
		bp[k] = p[k] - b[k];
		cp[k] = p[k] - c[k];
	}

	d[0] = ab[0] * ap[0] + ab[1] * ap[1] + ab[2] * ap[2];
	d[1] = ac[0] * ap[0] + ac[1] * ap[1] + ac[2] * ap[2];
	d[2] = ab[0] * bp[0] + ab[1] * bp[1] + ab[2] * bp[2];
	d[3] = ac[0] * bp[0] + ac[1] * bp[1] + ac[2] * bp[2];
	d[4] = ab[0] * cp[0] + ab[1] * cp[1] + ab[2] * cp[2];
	d[5] = ac[0] * cp[0] + ac[1] * cp[1] + ac[2] * cp[2];
	vc = d[0] * d[3] - d[2] * d[1];
	vb = d[4] * d[1] - d[0] * d[5];
	va = d[2] * d[5] - d[4] * d[3];
	w[0] = w[1] = w[2] = 0;

	if ((d[0] <= 0) && (d[1] <= 0))
	{
		w[0] = 1;
	}
	else if ((d[2] >= 0) && (d[3] <= d[2]))
	{
		w[1] = 1;
	}
	else if ((vc <= 0) && (d[0] >= 0) && (d[2] <= 0))
	{
		w[1] = d[0] / (d[0] - d[2]);
		w[0] = 1 - w[1];
	}
	else if ((d[5] >= 0) && (d[4] <= d[5]))
	{
		w[2] = 1;
	}
	else if ((vb <= 0) && (d[1] >= 0) && (d[5] <= 0))
	{
		w[2] = d[1] / (d[1] - d[5]);
		w[0] = 1 - w[2];
	}
	else if ((va <= 0) && (d[3] - d[2] >= 0) && (d[4] - d[5] >= 0))
	{
		w[2] = (d[3] - d[2]) / ((d[3] - d[2]) + (d[4] - d[5]));
		w[1] = 1 - w[2];
	}
	else
	{
		v = 1 / (va + vb + vc);
		w[1] = vb * v;
		w[2] = vc * v;
		w[0] = 1 - w[1] - w[2];
	}

	for (k = 0; k < 3; k++)
	{
		v = p[k] - (w[0] * a[k] + w[1] * b[k] + w[2] * c[k]);
		len += v * v;
	}

	return len;
}

/*
 * How far the picture strays on the round shape, at most, in texels of a
 * skin of D_SKIN texels a side: each round triangle's middle has a
 * texture coordinate, and the nearest place on the file's triangles has
 * one; of the triangles as near as the nearest (a seam of the picture
 * lies between two) the one whose picture is nearest counts. The fans
 * about a tube's two poles are left out: all of a pole's picture is one
 * texel, and says nothing. The head alone is measured, where the doll
 * has no other part near; *n counts the triangles that were.
 */
#define D_SKIN 256.0f

static float
d_stray(const doll_t *d, const rm_md5_round_t *r, const float *file, const float *round, long *n)
{
	float worst = 0;
	long t, f;
	int k, pass;

	for (t = 0; t < r->nindices; t += 3)
	{
		const unsigned short *v = r->idx + t;
		float p[3], uv[2], near = 1e30f, fan = 1e30f, best = 1e30f;

		for (k = 0; k < 3; k++)
		{
			p[k] = (round[3 * v[0] + k] + round[3 * v[1] + k] + round[3 * v[2] + k]) / 3;
		}

		for (k = 0; k < 2; k++)
		{
			uv[k] = (r->uv[v[0]][k] + r->uv[v[1]][k] + r->uv[v[2]][k]) / 3;
		}

		for (pass = 0; pass < 2; pass++)
		{
			for (f = 0; f < d->nidx; f += 3)
			{
				const unsigned short *q = d->idx + f;
				float w[3], du, dv;
				const float len = d_nearest(p, file + 3 * q[0], file + 3 * q[1], file + 3 * q[2], w);
				int pole = 0, head = 0;

				for (k = 0; k < 3; k++)
				{
					pole |= (d->uv[q[k]][1] == 0.0f) || (d->uv[q[k]][1] == 1.0f);
					head |= (d->joint[q[k]] == J_HEAD);
				}

				if (!head)
				{
					continue;
				}

				if (pole)
				{
					fan = (len < fan) ? len : fan;
				}
				else if (!pass)
				{
					near = (len < near) ? len : near;
				}
				else if (sqrtf(len) <= sqrtf(near) + 0.001f)
				{
					du = w[0] * d->uv[q[0]][0] + w[1] * d->uv[q[1]][0] + w[2] * d->uv[q[2]][0] - uv[0];
					dv = w[0] * d->uv[q[0]][1] + w[1] * d->uv[q[1]][1] + w[2] * d->uv[q[2]][1] - uv[1];
					du = fabsf(du);
					du = (du > 0.5f) ? 1.0f - du : du;   /* a tube's picture goes round it: across its seam is near */
					best = (du * du + dv * dv < best) ? du * du + dv * dv : best;
				}
			}
		}

		if ((sqrtf(fan) + 0.001f >= sqrtf(near)) && (near < 0.2f * 0.2f))
		{
			*n += 1;
			worst = (sqrtf(best) > worst) ? sqrtf(best) : worst;
		}
	}

	return worst * D_SKIN;
}

/*
 * The picture stays where it was: a painted line does not wander as the
 * shape gets round. In each pose the picture on the doll's round head is
 * within a texel of where the file's triangles have it (0.66 at most; the
 * doll's head has eight sides, so its faces turn by 45 degrees, and 32
 * texels on each). With the whole of each vertex's move it strays by 3.8.
 */
TEST(rm_md5round_picture_stays)
{
	rm_md5_round_t r;
	float worst = 0;
	long n = 0;
	int f;

	d_make(&s_doll, D_BODY | D_ARM | D_PLATE, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));

	for (f = 0; f < D_FRAMES; f += 5)
	{
		float stray;

		d_skin(&s_doll, f, s_in);
		rm_md5_round_frame(&r, s_in, s_out, s_tmp);
		stray = d_stray(&s_doll, &r, s_in, s_out, &n);
		worst = (stray > worst) ? stray : worst;
	}

	if (!(worst < 1.0f))
	{
		t_fail(__FILE__, __LINE__, "the picture strays by %.3f texels", (double)worst);
	}

	T_CHECK(n > 500);
	rm_md5_round_free(&r);
}

/* the same file gives the same shape and the same frames, wherever its arrays lie */
TEST(rm_md5round_same_file_same_result)
{
	rm_md5_round_t r, q;
	void *heap = malloc(4097);
	int f, l;

	d_make(&s_doll, D_BODY | D_ARM | D_PLATE, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));
	d_make(&s_twin, D_BODY | D_ARM | D_PLATE, NULL);
	T_REQUIRE(d_round(&s_twin, D_MAXV, 3 * D_MAXV, &q));
	T_REQUIRE((r.nverts == q.nverts) && (r.nindices == q.nindices));
	T_EQ_MEM(r.idx, q.idx, (size_t)r.nindices * sizeof(r.idx[0]));
	T_EQ_MEM(r.uv, q.uv, (size_t)r.nverts * sizeof(r.uv[0]));
	T_EQ_MEM(r.same, q.same, (size_t)r.nverts * sizeof(r.same[0]));

	for (l = 0; l < RM_MD5_ROUND_LEVELS; l++)
	{
		T_REQUIRE((r.level[l].nout == q.level[l].nout) && (r.level[l].nfree == q.level[l].nfree));
		T_EQ_MEM(r.level[l].mid, q.level[l].mid, (size_t)(r.level[l].nout - r.level[l].nin) * sizeof(r.level[l].mid[0]));
		T_EQ_MEM(r.level[l].at, q.level[l].at, (size_t)r.level[l].nfree * sizeof(r.level[l].at[0]));
		T_EQ_MEM(r.level[l].nb, q.level[l].nb, (size_t)r.level[l].first[r.level[l].nfree] * sizeof(r.level[l].nb[0]));
	}

	for (f = 0; f < D_FRAMES; f++)
	{
		d_skin(&s_doll, f, s_in);
		memset(s_tmp, 0x11, sizeof(s_tmp));
		rm_md5_round_frame(&r, s_in, s_out, s_tmp);
		memset(s_tmp, 0xee, sizeof(s_tmp));
		rm_md5_round_frame(&q, s_in, s_out2, s_tmp);
		T_EQ_MEM(s_out, s_out2, (size_t)r.nverts * 3 * sizeof(float));
	}

	free(heap);
	rm_md5_round_free(&r);
	rm_md5_round_free(&q);
}

/* a shape that does not fit one draw, and a model without a head or a forearm, are left as their files have them */
TEST(rm_md5round_refused)
{
	static const char *const none[J_NUM] = { "Root", "Chest", "Top", "L_UpperArm", "L_Lower", "L_Hand" };
	rm_md5_round_t r, q;

	d_make(&s_doll, D_BODY | D_ARM | D_PLATE, NULL);
	T_REQUIRE(d_round(&s_doll, D_MAXV, 3 * D_MAXV, &r));
	T_CHECK(d_round(&s_doll, r.nverts, r.nindices, &q));
	rm_md5_round_free(&q);
	T_CHECK(!d_round(&s_doll, r.nverts - 1, r.nindices, &q));
	T_CHECK(!q.idx && !q.uv && !q.same && !q.nverts && !q.level[0].mid && !q.level[0].nb);
	T_CHECK(!d_round(&s_doll, r.nverts, r.nindices - 1, &q));
	T_CHECK(!q.idx && !q.nverts);
	T_CHECK(!d_round(&s_doll, r.level[0].nout - 1, r.nindices, &q));
	T_CHECK(!q.idx && !q.nverts);
	rm_md5_round_free(&r);

	d_make(&s_doll, D_BODY | D_ARM | D_PLATE, none);
	T_CHECK(!d_round(&s_doll, D_MAXV, 3 * D_MAXV, &q));
	T_CHECK(!q.idx && !q.nverts);
}
