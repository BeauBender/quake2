/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * Rounder MD5 models (TASK415): rm_md5_round of header/rm_md5.h. The C
 * library and the MD5 parser's skinning alone, so the unit suite links it
 * as it ships.
 *
 * The surface is that of PN triangles (Vlachos and others, 2001): a cubic
 * patch over each triangle that goes through its corners and stands at
 * right angles to their normals. It is taken, and not Phong tessellation,
 * because its edge is a curve of two control points that belong to the
 * edge alone: here they are made once for each edge of the model, from
 * the normals of the faces on both of its sides, so two triangles that
 * share an edge share its curve whatever their own normals are, across a
 * texture seam and at a crease alike. A crease's curve runs along the
 * line both sides' planes have in common, so the rim of a cylinder gets
 * round and the edge of a box stays straight.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_md5.h"

#define RM_MD5_ROUND_INDEXED 65535     /* the vertices a 16-bit index reaches */
#define RM_MD5_ROUND_TINY 1e-12f       /* a squared length below this has no direction */
/*
 * A control point leaves its place on the straight edge by this part of
 * the shortest edge at its point at most. On a ball or a limb the edges
 * at a point are about as long as each other and the curve needs 0.13 to
 * 0.18 of them, so nothing is held back; where a long flat side meets a
 * narrow bevel, as on a weapon, the long edge would bulge by its own
 * length's measure, and is held to the bevel's.
 */
#define RM_MD5_ROUND_PUSH 0.25f

/* a side of a triangle: from point or vertex a to b (a <= b), and which side it is (3 * triangle + corner) */
typedef struct
{
	long a, b, id;
} rm_md5_half_t;

/* an edge of the model, between two points */
typedef struct
{
	long lo, hi;
	long half[2];           /* the first two sides on it */
	int count;              /* the sides on it */
	float ctrl[2][3];       /* the curve's control points next to lo and to hi */
} rm_md5_edge_t;

/* a new vertex's weights: joint, bias, and the place in the joint's space */
typedef struct
{
	int n;
	md5_weight_t w[RM_MD5_ROUND_WEIGHTS];
} rm_md5_blend_t;

typedef struct
{
	const md5_model_t *in;
	md5_pose_t joints[MD5_MAX_JOINTS];
	long nv, nt;
	long *first;            /* the first global vertex of each mesh, and the first triangle after it (2 a mesh) */
	unsigned short *pt;     /* nv: the point of each vertex (rm_md5_points) */
	float *pos;             /* nv: the bind pose */
	float *scratch;         /* nv: MD5_SkinMesh's normals, not used */
	long (*tri)[3];         /* nt: global vertices */
	float (*fn)[3];         /* nt: (c - a) x (b - a), twice the area long */
	rm_md5_half_t *half;    /* 3 nt, sorted by points */
	long *edge_of;          /* 3 nt: the edge of each side */
	rm_md5_edge_t *edge;
	long ne;
	long *up;               /* 3 nt: the corners that share a normal, as sets */
	float (*cn)[3];         /* 3 nt: a set's summed normal at its first corner, then every corner's unit normal */
	rm_md5_half_t *raw;     /* 3 nt, sorted by vertices */
	long *raw_of;           /* 3 nt: the vertex pair of each side, counted in its mesh */
	long *raw_first;        /* a mesh's pairs */
	float *reach;           /* nv, at a point's first vertex: the shortest edge at the point that has a length */
} rm_md5_round_t;

static int
rm_md5_half_cmp(const void *x, const void *y)
{
	const rm_md5_half_t *a = x, *b = y;

	if (a->a != b->a)
	{
		return (a->a > b->a) ? 1 : -1;
	}

	if (a->b != b->b)
	{
		return (a->b > b->b) ? 1 : -1;
	}

	return (a->id > b->id) - (a->id < b->id);
}

static float
rm_md5_dot(const float *a, const float *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void
rm_md5_cross(const float *a, const float *b, float *out)
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

/* v made unit; 0, v zeroed, when it has no direction */
static int
rm_md5_unit(float *v)
{
	const float l = rm_md5_dot(v, v);

	if (!(l > RM_MD5_ROUND_TINY) || !isfinite(l))
	{
		v[0] = v[1] = v[2] = 0;
		return 0;
	}

	v[0] /= sqrtf(l);
	v[1] /= sqrtf(l);
	v[2] /= sqrtf(l);
	return 1;
}

static long
rm_md5_find(long *up, long i)
{
	while (up[i] != i)
	{
		up[i] = up[up[i]];
		i = up[i];
	}

	return i;
}

static void
rm_md5_join_sets(long *up, long a, long b)
{
	a = rm_md5_find(up, a);
	b = rm_md5_find(up, b);

	if (a < b)
	{
		up[b] = a;
	}
	else
	{
		up[a] = b;
	}
}

/* the point at the start (end 0) or the end of a side */
static long
rm_md5_half_point(const rm_md5_round_t *r, long id, int end)
{
	return r->pt[r->tri[id / 3][(id % 3 + end) % 3]];
}

/* v turned by the inverse of the unit quaternion q */
static void
rm_md5_unturn(const float *q, const float *v, float *out)
{
	const float c[3] = { -q[0], -q[1], -q[2] };
	float t[3], u[3];

	rm_md5_cross(c, v, t);
	t[0] *= 2;
	t[1] *= 2;
	t[2] *= 2;
	rm_md5_cross(c, t, u);
	out[0] = v[0] + q[3] * t[0] + u[0];
	out[1] = v[1] + q[3] * t[1] + u[1];
	out[2] = v[2] + q[3] * t[2] + u[2];
}

/*
 * The weights of a new vertex at at (bind pose) between n vertices (their
 * global numbers in v) taken by the parts part: every joint's biases
 * summed, the RM_MD5_ROUND_WEIGHTS largest kept (the lower joint first of
 * two alike) and made to sum to one, and the vertex's place in each
 * joint's space, so the bind pose puts it at at.
 */
static void
rm_md5_blend(const rm_md5_round_t *r, int n, const long *v, const float *part, const float *at, rm_md5_blend_t *out)
{
	int joint[3 * MD5_MAX_VERT_WEIGHTS];
	float bias[3 * MD5_MAX_VERT_WEIGHTS], sum = 0;
	int count = 0, i, j, k, m;

	for (i = 0; i < n; i++)
	{
		const md5_mesh_t *me;
		const md5_vert_t *mv;

		for (m = 0; v[i] >= r->first[2 * m + 2]; m++)
		{
		}

		me = &r->in->meshes[m];
		mv = &me->verts[v[i] - r->first[2 * m]];

		for (j = 0; (j < mv->num_weights) && (j < MD5_MAX_VERT_WEIGHTS); j++)
		{
			const md5_weight_t *w = &me->weights[mv->start_weight + j];

			for (k = 0; (k < count) && (joint[k] != w->joint); k++)
			{
			}

			if (k == count)
			{
				joint[count] = w->joint;
				bias[count++] = 0;
			}

			bias[k] += part[i] * w->bias;
		}
	}

	out->n = 0;

	for (i = 0; (i < RM_MD5_ROUND_WEIGHTS) && (i < count); i++)
	{
		int best = -1;

		for (k = 0; k < count; k++)
		{
			if ((joint[k] >= 0) && ((best < 0) || (bias[k] > bias[best]) ||
				((bias[k] == bias[best]) && (joint[k] < joint[best]))))
			{
				best = k;
			}
		}

		/* a joint that holds nothing of it is left out, but for the first */
		if (i && !(bias[best] > 0))
		{
			break;
		}

		out->w[out->n].joint = joint[best];
		out->w[out->n++].bias = bias[best];
		sum += bias[best];
		joint[best] = -1;
	}

	for (i = 0; i < out->n; i++)
	{
		const md5_pose_t *jt = &r->joints[out->w[i].joint];
		const float d[3] = { at[0] - jt->pos[0], at[1] - jt->pos[1], at[2] - jt->pos[2] };

		out->w[i].bias = (sum > 0) ? out->w[i].bias / sum : 1.0f / (float)out->n;
		rm_md5_unturn(jt->orient, d, out->w[i].pos);
	}
}

/* the control point of edge e next to its point at (end 0: lo), d from there to the other end */
static void
rm_md5_ctrl(const rm_md5_round_t *r, const rm_md5_edge_t *e, int end, const float *at, const float *d, float *out)
{
	const float v[3] = { d[0] / 3, d[1] / 3, d[2] / 3 };
	float n[2][3], line[3], w[3], off[3], len, most;
	int i, k;

	out[0] = at[0] + v[0];
	out[1] = at[1] + v[1];
	out[2] = at[2] + v[2];

	/* an open edge, or one of three faces and more, stays straight: nothing says which faces go together */
	if ((e->count != 2) || (e->lo == e->hi) ||
		(rm_md5_half_point(r, e->half[0], 0) != rm_md5_half_point(r, e->half[1], 1)))
	{
		return;
	}

	for (i = 0; i < 2; i++)
	{
		const long id = e->half[i];
		const int c = (rm_md5_half_point(r, id, 0) == (end ? e->hi : e->lo)) ? 0 : 1;
		const float *cn = r->cn[3 * (id / 3) + (id % 3 + c) % 3];

		if (!(rm_md5_dot(cn, cn) > 0))
		{
			return;
		}

		memcpy(n[i], cn, sizeof(n[i]));
	}

	rm_md5_cross(n[0], n[1], line);

	if (!memcmp(n[0], n[1], sizeof(n[0])) || !rm_md5_unit(line))
	{
		/* one normal: onto its plane */
		const float along = rm_md5_dot(v, n[0]);

		for (k = 0; k < 3; k++)
		{
			w[k] = v[k] - along * n[0][k];
		}
	}
	else
	{
		/* a crease: onto the line that lies in both planes */
		const float along = rm_md5_dot(v, line);

		for (k = 0; k < 3; k++)
		{
			w[k] = along * line[k];
		}
	}

	for (k = 0; k < 3; k++)
	{
		off[k] = w[k] - v[k];
	}

	len = sqrtf(rm_md5_dot(off, off));
	most = RM_MD5_ROUND_PUSH * r->reach[end ? e->hi : e->lo];

	if (!isfinite(len))
	{
		return;
	}

	for (k = 0; k < 3; k++)
	{
		out[k] += (len > most) ? off[k] * most / len : off[k];
	}
}

/* the place on edge e at step s of parts, counted from lo */
static void
rm_md5_edge_at(const rm_md5_round_t *r, const rm_md5_edge_t *e, int s, int parts, float *out)
{
	const float t = (float)s / (float)parts, u = 1 - t;
	const float *a = &r->pos[3 * e->lo], *b = &r->pos[3 * e->hi];
	int k;

	for (k = 0; k < 3; k++)
	{
		out[k] = u * u * u * a[k] + 3 * u * u * t * e->ctrl[0][k] + 3 * u * t * t * e->ctrl[1][k] + t * t * t * b[k];
	}
}

static void
rm_md5_round_free(rm_md5_round_t *r)
{
	free(r->first);
	free(r->pt);
	free(r->pos);
	free(r->scratch);
	free(r->tri);
	free(r->fn);
	free(r->half);
	free(r->edge_of);
	free(r->edge);
	free(r->up);
	free(r->cn);
	free(r->raw);
	free(r->raw_of);
	free(r->raw_first);
	free(r->reach);
}

/* the model's vertices, triangles, points and bind pose; 0 when refused */
static int
rm_md5_round_read(rm_md5_round_t *r)
{
	const md5_model_t *in = r->in;
	long v = 0, t = 0, i;
	int m, k;

	if ((in->num_joints < 1) || (in->num_joints > MD5_MAX_JOINTS) || (in->num_meshes < 1))
	{
		return 0;
	}

	r->first = malloc(((size_t)in->num_meshes + 1) * 2 * sizeof(r->first[0]));
	r->raw_first = malloc(((size_t)in->num_meshes + 1) * sizeof(r->raw_first[0]));

	if (!r->first || !r->raw_first)
	{
		return 0;
	}

	for (m = 0; m < in->num_meshes; m++)
	{
		r->first[2 * m] = v;
		r->first[2 * m + 1] = t;
		v += in->meshes[m].num_verts;
		t += in->meshes[m].num_tris;
	}

	r->first[2 * m] = r->nv = v;
	r->first[2 * m + 1] = r->nt = t;

	if ((v < 3) || (v > RM_MD5_ROUND_INDEXED) || (t < 1))
	{
		return 0;
	}

	r->pt = malloc((size_t)v * sizeof(r->pt[0]));
	r->pos = malloc((size_t)v * 3 * sizeof(float));
	r->scratch = malloc((size_t)v * 3 * sizeof(float));
	r->tri = malloc((size_t)t * sizeof(r->tri[0]));
	r->fn = malloc((size_t)t * sizeof(r->fn[0]));
	r->half = malloc((size_t)t * 3 * sizeof(r->half[0]));
	r->raw = malloc((size_t)t * 3 * sizeof(r->raw[0]));
	r->edge_of = malloc((size_t)t * 3 * sizeof(r->edge_of[0]));
	r->raw_of = malloc((size_t)t * 3 * sizeof(r->raw_of[0]));
	r->edge = malloc((size_t)t * 3 * sizeof(r->edge[0]));
	r->up = malloc((size_t)t * 3 * sizeof(r->up[0]));
	r->cn = malloc((size_t)t * 3 * sizeof(r->cn[0]));
	r->reach = malloc((size_t)v * sizeof(r->reach[0]));

	if (!r->pt || !r->pos || !r->scratch || !r->tri || !r->fn || !r->half || !r->raw || !r->edge_of || !r->raw_of ||
		!r->edge || !r->up || !r->cn || !r->reach || (rm_md5_points(in, r->pt, v) < 0) ||
		(MD5_BindPose(in, r->joints, MD5_MAX_JOINTS, NULL) != MD5_OK))
	{
		return 0;
	}

	for (m = 0; m < in->num_meshes; m++)
	{
		const md5_mesh_t *me = &in->meshes[m];

		if (MD5_SkinMesh(in, m, r->joints, in->num_joints, r->pos + 3 * r->first[2 * m],
				r->scratch + 3 * r->first[2 * m], me->num_verts, NULL) != MD5_OK)
		{
			return 0;
		}

		for (i = 0; i < me->num_tris; i++)
		{
			for (k = 0; k < 3; k++)
			{
				if ((me->tris[i][k] < 0) || (me->tris[i][k] >= me->num_verts))
				{
					return 0;
				}

				r->tri[r->first[2 * m + 1] + i][k] = r->first[2 * m] + me->tris[i][k];
			}
		}
	}

	for (i = 0; i < v; i++)
	{
		if (!isfinite(r->pos[3 * i]) || !isfinite(r->pos[3 * i + 1]) || !isfinite(r->pos[3 * i + 2]))
		{
			return 0;
		}
	}

	return 1;
}

/* the edges between points and the vertex pairs of each mesh, the normals of the corners, the edges' curves */
static void
rm_md5_round_edges(rm_md5_round_t *r, float crease)
{
	long i, n = 3 * r->nt, pairs = 0;
	int m = 0, k;

	for (i = 0; i < n; i++)
	{
		const long *t = r->tri[i / 3];
		const long a = t[i % 3], b = t[(i % 3 + 1) % 3], pa = r->pt[a], pb = r->pt[b];

		r->half[i].a = (pa < pb) ? pa : pb;
		r->half[i].b = (pa < pb) ? pb : pa;
		r->raw[i].a = (a < b) ? a : b;
		r->raw[i].b = (a < b) ? b : a;
		r->half[i].id = r->raw[i].id = i;
		r->up[i] = i;
		r->cn[i][0] = r->cn[i][1] = r->cn[i][2] = 0;
	}

	qsort(r->half, (size_t)n, sizeof(r->half[0]), rm_md5_half_cmp);
	qsort(r->raw, (size_t)n, sizeof(r->raw[0]), rm_md5_half_cmp);
	r->ne = 0;

	for (i = 0; i < n; i++)
	{
		rm_md5_edge_t *e;

		if (!i || (r->half[i].a != r->half[i - 1].a) || (r->half[i].b != r->half[i - 1].b))
		{
			e = &r->edge[r->ne++];
			e->lo = r->half[i].a;
			e->hi = r->half[i].b;
			e->count = 0;
		}

		e = &r->edge[r->ne - 1];

		if (e->count < 2)
		{
			e->half[e->count] = r->half[i].id;
		}

		e->count++;
		r->edge_of[r->half[i].id] = r->ne - 1;

		/* the pairs are sorted by vertex, so a mesh's are together */
		if (!i || (r->raw[i].a != r->raw[i - 1].a) || (r->raw[i].b != r->raw[i - 1].b))
		{
			for (; r->raw[i].a >= r->first[2 * m + 2]; m++)
			{
				r->raw_first[m + 1] = pairs;
			}

			if (!pairs)
			{
				r->raw_first[0] = 0;
			}

			pairs++;
		}

		r->raw_of[r->raw[i].id] = pairs - 1;
	}

	for (; m < r->in->num_meshes; m++)
	{
		r->raw_first[m + 1] = pairs;
	}

	r->raw_first[0] = 0;

	for (i = 0; i < r->nt; i++)
	{
		const float *a = &r->pos[3 * r->tri[i][0]], *b = &r->pos[3 * r->tri[i][1]], *c = &r->pos[3 * r->tri[i][2]];
		const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };

		/* outward, as MD5_SkinMesh has it */
		rm_md5_cross(e2, e1, r->fn[i]);
	}

	/* two faces at an edge go together when they run along it in opposite ways and turn by less than the crease */
	for (i = 0; i < r->ne; i++)
	{
		const rm_md5_edge_t *e = &r->edge[i];
		float na[3], nb[3];
		const long ha = e->half[0], hb = e->half[1];

		if ((e->count != 2) || (e->lo == e->hi) || (rm_md5_half_point(r, ha, 0) != rm_md5_half_point(r, hb, 1)))
		{
			continue;
		}

		memcpy(na, r->fn[ha / 3], sizeof(na));
		memcpy(nb, r->fn[hb / 3], sizeof(nb));

		if (rm_md5_unit(na) && rm_md5_unit(nb) && (rm_md5_dot(na, nb) >= crease))
		{
			rm_md5_join_sets(r->up, ha, 3 * (hb / 3) + (hb % 3 + 1) % 3);
			rm_md5_join_sets(r->up, 3 * (ha / 3) + (ha % 3 + 1) % 3, hb);
		}
	}

	/*
	 * a set's normal: its faces', each as heavy as its angle at the corner, so the way a flat part is cut
	 * into triangles does not turn it
	 */
	for (i = 0; i < n; i++)
	{
		const long root = rm_md5_find(r->up, i), *t = r->tri[i / 3];
		const float *at = &r->pos[3 * t[i % 3]], *b = &r->pos[3 * t[(i % 3 + 1) % 3]], *c = &r->pos[3 * t[(i % 3 + 2) % 3]];
		float e1[3] = { b[0] - at[0], b[1] - at[1], b[2] - at[2] }, e2[3] = { c[0] - at[0], c[1] - at[1], c[2] - at[2] };
		float fn[3], angle;

		memcpy(fn, r->fn[i / 3], sizeof(fn));

		if (!rm_md5_unit(e1) || !rm_md5_unit(e2) || !rm_md5_unit(fn))
		{
			continue;
		}

		angle = rm_md5_dot(e1, e2);
		angle = acosf((angle > 1) ? 1 : (angle < -1) ? -1 : angle);

		for (k = 0; k < 3; k++)
		{
			r->cn[root][k] += angle * fn[k];
		}
	}

	for (i = 0; i < n; i++)
	{
		if (r->up[i] == i)
		{
			rm_md5_unit(r->cn[i]);
		}
	}

	for (i = 0; i < n; i++)
	{
		memcpy(r->cn[i], r->cn[rm_md5_find(r->up, i)], sizeof(r->cn[i]));
	}

	for (i = 0; i < r->nv; i++)
	{
		r->reach[i] = 0;
	}

	for (i = 0; i < r->ne; i++)
	{
		const rm_md5_edge_t *e = &r->edge[i];
		const float *a = &r->pos[3 * e->lo], *b = &r->pos[3 * e->hi];
		const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, len = sqrtf(rm_md5_dot(d, d));

		if (len * len > RM_MD5_ROUND_TINY)
		{
			r->reach[e->lo] = ((r->reach[e->lo] > 0) && (r->reach[e->lo] < len)) ? r->reach[e->lo] : len;
			r->reach[e->hi] = ((r->reach[e->hi] > 0) && (r->reach[e->hi] < len)) ? r->reach[e->hi] : len;
		}
	}

	for (i = 0; i < r->ne; i++)
	{
		rm_md5_edge_t *e = &r->edge[i];
		const float *a = &r->pos[3 * e->lo], *b = &r->pos[3 * e->hi];
		const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, back[3] = { -d[0], -d[1], -d[2] };

		rm_md5_ctrl(r, e, 0, a, d, e->ctrl[0]);
		rm_md5_ctrl(r, e, 1, b, back, e->ctrl[1]);
	}
}

/* what the model has at that many parts an edge */
static void
rm_md5_round_size(const rm_md5_round_t *r, int parts, long *nverts, long *nindices)
{
	*nverts = r->nv + r->raw_first[r->in->num_meshes] * (parts - 1) + r->nt * ((parts - 1) * (parts - 2) / 2);
	*nindices = 3 * r->nt * parts * parts;
}

/*
 * The vertex, in its mesh, of triangle t (a global number) at i parts of
 * its first corner, j of its second and parts - i - j of its third; base
 * is the mesh's vertex count, pairs and inner the first new vertex of its
 * first pair and of this triangle's inside.
 */
static long
rm_md5_grid(const rm_md5_round_t *r, long t, int parts, int i, int j, long vfirst, long base, long pairs, long inner)
{
	const int k = parts - i - j;
	const long *v = r->tri[t];
	int side, step;

	if (i == parts)
	{
		return v[0] - vfirst;
	}

	if (j == parts)
	{
		return v[1] - vfirst;
	}

	if (k == parts)
	{
		return v[2] - vfirst;
	}

	if (i && j && k)
	{
		/* the rows of the inside, from the first corner's side: j runs 1 to parts - i - 1 in row i */
		long n = 0;
		int row;

		for (row = parts - 2; row > i; row--)
		{
			n += parts - row - 1;
		}

		return base + inner + n + (j - 1);
	}

	/* on a side: steps from its first corner */
	if (!k)
	{
		side = 0;
		step = j;
	}
	else if (!i)
	{
		side = 1;
		step = k;
	}
	else
	{
		side = 2;
		step = i;
	}

	/* the pair's vertices are counted from its lower vertex */
	if (v[side] > v[(side + 1) % 3])
	{
		step = parts - step;
	}

	return base + pairs + (r->raw_of[3 * t + side]) * (parts - 1) + (step - 1);
}

/* mesh m of the model at parts an edge into out; 0 when memory ends */
static int
rm_md5_round_mesh(const rm_md5_round_t *r, int m, int parts, md5_mesh_t *out)
{
	const md5_mesh_t *me = &r->in->meshes[m];
	const long vfirst = r->first[2 * m], tfirst = r->first[2 * m + 1];
	const long npairs = r->raw_first[m + 1] - r->raw_first[m], inside = (parts - 1) * (parts - 2) / 2;
	const long nnew = npairs * (parts - 1) + me->num_tris * inside;
	const long pairs0 = -r->raw_first[m] * (parts - 1), inner0 = npairs * (parts - 1);
	long i, at = 0, nw = me->num_weights;
	rm_md5_blend_t b;
	int s, k;

	memcpy(out->shader, me->shader, sizeof(out->shader));
	out->verts = malloc(((size_t)me->num_verts + (size_t)nnew) * sizeof(out->verts[0]));
	out->tris = malloc((size_t)me->num_tris * (size_t)(parts * parts) * sizeof(out->tris[0]));
	out->weights = malloc(((size_t)me->num_weights + (size_t)nnew * RM_MD5_ROUND_WEIGHTS) * sizeof(out->weights[0]));

	if (!out->verts || !out->tris || !out->weights)
	{
		return 0;
	}

	/* the model's own vertices and weights as they are */
	memcpy(out->verts, me->verts, (size_t)me->num_verts * sizeof(out->verts[0]));
	memcpy(out->weights, me->weights, (size_t)me->num_weights * sizeof(out->weights[0]));
	out->num_verts = me->num_verts + (int)nnew;
	out->num_tris = me->num_tris * parts * parts;

	/* a pair's vertices, written at its first side: the edge's places and weights, which every pair on it gets alike */
	for (i = 0; i < 3 * r->nt; i++)
	{
		const long id = r->raw[i].id, lo = r->raw[i].a, hi = r->raw[i].b;
		const rm_md5_edge_t *e = &r->edge[r->edge_of[id]];
		const md5_vert_t *va, *vb;
		const int turned = (r->pt[lo] != e->lo);
		const long ends[2] = { e->lo, e->hi };

		if ((lo < vfirst) || (lo >= r->first[2 * m + 2]) ||
			(i && (r->raw[i - 1].a == lo) && (r->raw[i - 1].b == hi)))
		{
			continue;
		}

		va = &me->verts[lo - vfirst];
		vb = &me->verts[hi - vfirst];

		for (s = 1; s < parts; s++)
		{
			const int es = turned ? parts - s : s;
			const float part[2] = { (float)(parts - es) / (float)parts, (float)es / (float)parts };
			const float t = (float)s / (float)parts;
			md5_vert_t *v = &out->verts[me->num_verts + pairs0 + r->raw_of[id] * (parts - 1) + (s - 1)];
			float p[3];

			rm_md5_edge_at(r, e, es, parts, p);
			rm_md5_blend(r, 2, ends, part, p, &b);
			v->st[0] = va->st[0] + t * (vb->st[0] - va->st[0]);
			v->st[1] = va->st[1] + t * (vb->st[1] - va->st[1]);
			v->start_weight = (int)nw;
			v->num_weights = b.n;
			memcpy(&out->weights[nw], b.w, (size_t)b.n * sizeof(b.w[0]));
			nw += b.n;
		}
	}

	for (i = 0; i < me->num_tris; i++)
	{
		const long t = tfirst + i, *v = r->tri[t];
		const long inner = inner0 + i * inside;
		const float *c[3] = { &r->pos[3 * r->pt[v[0]]], &r->pos[3 * r->pt[v[1]]], &r->pos[3 * r->pt[v[2]]] };
		float ctrl[6][3], mid[3];
		int a, bb;

		/* the six control points of its sides, each next to the corner it starts from and then the one it ends at */
		for (s = 0; s < 3; s++)
		{
			const rm_md5_edge_t *e = &r->edge[r->edge_of[3 * t + s]];
			const int turned = (r->pt[v[s]] != e->lo);

			memcpy(ctrl[2 * s], e->ctrl[turned], sizeof(ctrl[0]));
			memcpy(ctrl[2 * s + 1], e->ctrl[!turned], sizeof(ctrl[0]));
		}

		for (k = 0; k < 3; k++)
		{
			const float sides = (ctrl[0][k] + ctrl[1][k] + ctrl[2][k] + ctrl[3][k] + ctrl[4][k] + ctrl[5][k]) / 6;
			const float corners = (c[0][k] + c[1][k] + c[2][k]) / 3;

			mid[k] = sides + (sides - corners) / 2;
		}

		/* the vertices inside, row by row as rm_md5_grid counts them */
		for (a = parts - 2; a >= 1; a--)
		{
			for (bb = 1; bb <= parts - a - 1; bb++)
			{
				const float u = (float)a / (float)parts, w = (float)bb / (float)parts, x = 1 - u - w;
				const float part[3] = { u, w, x };
				md5_vert_t *o = &out->verts[rm_md5_grid(r, t, parts, a, bb, vfirst, me->num_verts, pairs0, inner)];
				float p[3];

				for (k = 0; k < 3; k++)
				{
					p[k] = u * u * u * c[0][k] + w * w * w * c[1][k] + x * x * x * c[2][k] +
						3 * (u * u * w * ctrl[0][k] + u * w * w * ctrl[1][k] + w * w * x * ctrl[2][k] +
						w * x * x * ctrl[3][k] + x * x * u * ctrl[4][k] + x * u * u * ctrl[5][k]) +
						6 * u * w * x * mid[k];
				}

				rm_md5_blend(r, 3, v, part, p, &b);

				for (k = 0; k < 2; k++)
				{
					o->st[k] = u * me->verts[v[0] - vfirst].st[k] + w * me->verts[v[1] - vfirst].st[k] +
						x * me->verts[v[2] - vfirst].st[k];
				}

				o->start_weight = (int)nw;
				o->num_weights = b.n;
				memcpy(&out->weights[nw], b.w, (size_t)b.n * sizeof(b.w[0]));
				nw += b.n;
			}
		}

		/* its triangles, wound as it is: a steps towards the second corner, bb towards the third */
		for (a = 0; a < parts; a++)
		{
			for (bb = 0; bb < parts - a; bb++)
			{
#define RM_MD5_GRID(x, y) (int)rm_md5_grid(r, t, parts, parts - (x) - (y), (x), vfirst, me->num_verts, pairs0, inner)
				out->tris[at][0] = RM_MD5_GRID(a, bb);
				out->tris[at][1] = RM_MD5_GRID(a + 1, bb);
				out->tris[at++][2] = RM_MD5_GRID(a, bb + 1);

				if (a + bb < parts - 1)
				{
					out->tris[at][0] = RM_MD5_GRID(a + 1, bb);
					out->tris[at][1] = RM_MD5_GRID(a + 1, bb + 1);
					out->tris[at++][2] = RM_MD5_GRID(a, bb + 1);
				}
#undef RM_MD5_GRID
			}
		}
	}

	out->num_weights = (int)nw;
	return 1;
}

int
rm_md5_round(const md5_model_t *in, int parts, long vcap, long icap, md5_model_t *out)
{
	rm_md5_round_t r;
	long nv, ni;
	int m, ok = 1;

	memset(out, 0, sizeof(*out));
	memset(&r, 0, sizeof(r));

	if (!in || (parts < 1) || (parts > RM_MD5_ROUND_MAX))
	{
		return -1;
	}

	if (parts == 1)
	{
		return 1;
	}

	r.in = in;

	if (!rm_md5_round_read(&r))
	{
		rm_md5_round_free(&r);
		return -1;
	}

	rm_md5_round_edges(&r, RM_MD5_ROUND_CREASE);

	for (; parts > 1; parts--)
	{
		rm_md5_round_size(&r, parts, &nv, &ni);

		if ((nv <= vcap) && (nv <= RM_MD5_ROUND_INDEXED) && (ni <= icap))
		{
			break;
		}
	}

	if (parts > 1)
	{
		out->joints = malloc((size_t)in->num_joints * sizeof(out->joints[0]));
		out->meshes = calloc((size_t)in->num_meshes, sizeof(out->meshes[0]));
		out->num_meshes = in->num_meshes;
		out->num_joints = in->num_joints;
		ok = out->joints && out->meshes;

		if (ok)
		{
			memcpy(out->joints, in->joints, (size_t)in->num_joints * sizeof(out->joints[0]));
		}
		else if (!out->meshes)
		{
			out->num_meshes = 0;
		}

		for (m = 0; ok && (m < in->num_meshes); m++)
		{
			ok = rm_md5_round_mesh(&r, m, parts, &out->meshes[m]);
		}

		if (!ok)
		{
			MD5_FreeModel(out);
		}
	}

	rm_md5_round_free(&r);
	return ok ? parts : -1;
}
