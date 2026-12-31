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
 * Every edge is cut at its middle, so a triangle becomes four. The middle
 * is on the edge of a PN triangle (Vlachos and others, 2001): a cubic
 * curve through the edge's two ends that stands at right angles to their
 * normals. It is taken, and not Phong tessellation, because its two
 * control points belong to the edge alone: they are made once for each
 * edge of the model, from the normals of the faces on both of its sides,
 * so two triangles that share an edge share its middle whatever their own
 * normals are, across a texture seam and at a crease alike. A crease's
 * curve runs along the line both sides' planes have in common, so the rim
 * of a cylinder gets round and the edge of a box stays straight.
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
/*
 * Two parts of a model that touch have points of their own, nearer to each
 * other than this, a 32nd of a unit. A side between two such points stays
 * straight: bent in one part and not in the other it would open a gap.
 */
#define RM_MD5_ROUND_NEAR 0.03125f
#define RM_MD5_ROUND_LOOK 64    /* the points looked at for each, so that no file makes the look long */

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
	float mid[3];           /* the middle of its curve */
} rm_md5_edge_t;

/* a point, by how far it is along one direction */
typedef struct
{
	float along;
	long v;
} rm_md5_along_t;

typedef struct
{
	const md5_model_t *in;
	md5_pose_t joints[MD5_MAX_JOINTS];
	long nv, nt;
	long vfirst[MD5_MAX_MESHES + 1];        /* the first global vertex of each mesh */
	long nverts[MD5_MAX_MESHES];            /* a mesh's vertices with the new ones */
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
	long *mid_of;           /* 3 nt: the vertex in the middle of each side, in its mesh */
	float *reach;           /* nv, at a point's first vertex: the shortest edge at the point that has a length */
	rm_md5_along_t *along;  /* nv: the points, sorted */
	unsigned char *near;    /* nv, at a point's first vertex: another point is as good as there */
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

static int
rm_md5_along_cmp(const void *x, const void *y)
{
	const rm_md5_along_t *a = x, *b = y;

	if (a->along != b->along)
	{
		return (a->along > b->along) ? 1 : -1;
	}

	return (a->v > b->v) - (a->v < b->v);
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
 * The weights of the vertex in the middle of edge e, into w: every
 * joint's biases at the two ends summed by halves, the
 * RM_MD5_ROUND_WEIGHTS largest kept (the lower joint first of two alike)
 * and made to sum to one, and the vertex's place in each joint's space,
 * so the bind pose puts it at the edge's middle. The number of weights.
 */
static int
rm_md5_blend(const rm_md5_round_t *r, const rm_md5_edge_t *e, md5_weight_t *w)
{
	const long v[2] = { e->lo, e->hi };
	int joint[2 * MD5_MAX_VERT_WEIGHTS];
	float bias[2 * MD5_MAX_VERT_WEIGHTS], sum = 0;
	int count = 0, n = 0, i, j, k, m;

	for (i = 0; i < 2; i++)
	{
		const md5_mesh_t *me;
		const md5_vert_t *mv;

		for (m = 0; v[i] >= r->vfirst[m + 1]; m++)
		{
		}

		me = &r->in->meshes[m];
		mv = &me->verts[v[i] - r->vfirst[m]];

		for (j = 0; (j < mv->num_weights) && (j < MD5_MAX_VERT_WEIGHTS); j++)
		{
			const md5_weight_t *mw = &me->weights[mv->start_weight + j];

			for (k = 0; (k < count) && (joint[k] != mw->joint); k++)
			{
			}

			if (k == count)
			{
				joint[count] = mw->joint;
				bias[count++] = 0;
			}

			bias[k] += 0.5f * mw->bias;
		}
	}

	while ((n < RM_MD5_ROUND_WEIGHTS) && (n < count))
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
		if (n && !(bias[best] > 0))
		{
			break;
		}

		w[n].joint = joint[best];
		w[n++].bias = bias[best];
		sum += bias[best];
		joint[best] = -1;
	}

	for (i = 0; i < n; i++)
	{
		const md5_pose_t *jt = &r->joints[w[i].joint];
		const float d[3] = { e->mid[0] - jt->pos[0], e->mid[1] - jt->pos[1], e->mid[2] - jt->pos[2] };

		w[i].bias = (sum > 0) ? w[i].bias / sum : 1.0f / (float)n;
		rm_md5_unturn(jt->orient, d, w[i].pos);
	}

	return n;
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

	/*
	 * an open edge, or one of three faces and more, stays straight: nothing says which faces go together; and so does
	 * one along another part
	 */
	if ((e->count != 2) || (r->near[e->lo] && r->near[e->hi]) || (e->lo == e->hi) ||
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

static void
rm_md5_round_free(rm_md5_round_t *r)
{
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
	free(r->mid_of);
	free(r->reach);
	free(r->along);
	free(r->near);
}

/*
 * the model's vertices, triangles, points and bind pose; 0 when refused,
 * before any of it for a model whose own vertices or four times whose
 * triangles pass the caps
 */
static int
rm_md5_round_read(rm_md5_round_t *r, long vcap, long icap)
{
	const md5_model_t *in = r->in;
	long i, t = 0;
	int m, k;

	if ((in->num_joints < 1) || (in->num_joints > MD5_MAX_JOINTS) || (in->num_meshes < 1) ||
		(in->num_meshes > MD5_MAX_MESHES))
	{
		return 0;
	}

	for (m = 0; m < in->num_meshes; m++)
	{
		r->vfirst[m + 1] = r->vfirst[m] + in->meshes[m].num_verts;
		r->nt += in->meshes[m].num_tris;
	}

	r->nv = r->vfirst[m];

	if ((r->nv < 3) || (r->nv > RM_MD5_ROUND_INDEXED) || (r->nv > vcap) || (r->nt < 1) || (12 * r->nt > icap))
	{
		return 0;
	}

	r->pt = malloc((size_t)r->nv * sizeof(r->pt[0]));
	r->pos = malloc((size_t)r->nv * 3 * sizeof(float));
	r->scratch = malloc((size_t)r->nv * 3 * sizeof(float));
	r->tri = malloc((size_t)r->nt * sizeof(r->tri[0]));
	r->fn = malloc((size_t)r->nt * sizeof(r->fn[0]));
	r->half = malloc((size_t)r->nt * 3 * sizeof(r->half[0]));
	r->raw = malloc((size_t)r->nt * 3 * sizeof(r->raw[0]));
	r->edge_of = malloc((size_t)r->nt * 3 * sizeof(r->edge_of[0]));
	r->mid_of = malloc((size_t)r->nt * 3 * sizeof(r->mid_of[0]));
	r->edge = malloc((size_t)r->nt * 3 * sizeof(r->edge[0]));
	r->up = malloc((size_t)r->nt * 3 * sizeof(r->up[0]));
	r->cn = malloc((size_t)r->nt * 3 * sizeof(r->cn[0]));
	r->reach = malloc((size_t)r->nv * sizeof(r->reach[0]));
	r->along = malloc((size_t)r->nv * sizeof(r->along[0]));
	r->near = calloc((size_t)r->nv, sizeof(r->near[0]));

	if (!r->pt || !r->pos || !r->scratch || !r->tri || !r->fn || !r->half || !r->raw || !r->edge_of || !r->mid_of ||
		!r->edge || !r->up || !r->cn || !r->reach || !r->along || !r->near ||
		(rm_md5_points(in, r->pt, r->nv) < 0) ||
		(MD5_BindPose(in, r->joints, MD5_MAX_JOINTS, NULL) != MD5_OK))
	{
		return 0;
	}

	for (m = 0; m < in->num_meshes; m++)
	{
		const md5_mesh_t *me = &in->meshes[m];

		if (MD5_SkinMesh(in, m, r->joints, in->num_joints, r->pos + 3 * r->vfirst[m],
				r->scratch + 3 * r->vfirst[m], me->num_verts, NULL) != MD5_OK)
		{
			return 0;
		}

		for (i = 0; i < me->num_tris; i++, t++)
		{
			for (k = 0; k < 3; k++)
			{
				if ((me->tris[i][k] < 0) || (me->tris[i][k] >= me->num_verts))
				{
					return 0;
				}

				r->tri[t][k] = r->vfirst[m] + me->tris[i][k];
			}
		}
	}

	for (i = 0; i < 3 * r->nv; i++)
	{
		if (!isfinite(r->pos[i]))
		{
			return 0;
		}
	}

	return 1;
}

/* the points that another one is as good as at */
static void
rm_md5_round_near(rm_md5_round_t *r)
{
	/* no axis, which many points of a flat part share */
	static const float dir[3] = { 0.48f, 0.6f, 0.64f };
	long n = 0, i, k;

	for (i = 0; i < r->nv; i++)
	{
		if (r->pt[i] == i)
		{
			r->along[n].along = rm_md5_dot(&r->pos[3 * i], dir);
			r->along[n++].v = i;
		}
	}

	qsort(r->along, (size_t)n, sizeof(r->along[0]), rm_md5_along_cmp);

	for (i = 0; i < n; i++)
	{
		for (k = i + 1; (k < n) && (k <= i + RM_MD5_ROUND_LOOK) &&
			(r->along[k].along - r->along[i].along <= RM_MD5_ROUND_NEAR); k++)
		{
			const float *a = &r->pos[3 * r->along[i].v], *b = &r->pos[3 * r->along[k].v];
			const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };

			if (rm_md5_dot(d, d) < RM_MD5_ROUND_NEAR * RM_MD5_ROUND_NEAR)
			{
				r->near[r->along[i].v] = r->near[r->along[k].v] = 1;
			}
		}
	}
}

/* the edges between points, the new vertices of each mesh, the normals of the corners, the edges' middles */
static void
rm_md5_round_edges(rm_md5_round_t *r)
{
	const long n = 3 * r->nt;
	long i, at;
	int m, k;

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
	}

	/*
	 * a new vertex for each pair of vertices that a side runs between, after the mesh's own: an edge on a seam of
	 * the texture has a pair on each side of it. They are sorted by vertex, so a mesh's are together.
	 */
	for (m = 0, i = 0; m < r->in->num_meshes; m++)
	{
		for (at = r->in->meshes[m].num_verts; (i < n) && (r->raw[i].a < r->vfirst[m + 1]); i++)
		{
			at += !i || (r->raw[i].a != r->raw[i - 1].a) || (r->raw[i].b != r->raw[i - 1].b);
			r->mid_of[r->raw[i].id] = at - 1;
		}

		r->nverts[m] = at;
	}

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

		if (rm_md5_unit(na) && rm_md5_unit(nb) && (rm_md5_dot(na, nb) >= RM_MD5_ROUND_CREASE))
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
		float c0[3], c1[3];

		rm_md5_ctrl(r, e, 0, a, d, c0);
		rm_md5_ctrl(r, e, 1, b, back, c1);

		for (k = 0; k < 3; k++)
		{
			e->mid[k] = 0.125f * a[k] + 0.375f * c0[k] + 0.375f * c1[k] + 0.125f * b[k];
		}
	}
}

/* mesh m of the rounder model into out, its triangles from t on in tri; 0 when memory ends */
static int
rm_md5_round_mesh(const rm_md5_round_t *r, int m, long t, md5_mesh_t *out)
{
	const md5_mesh_t *me = &r->in->meshes[m];
	const long made = r->nverts[m] - me->num_verts;
	long i;
	int k;

	memcpy(out->shader, me->shader, sizeof(out->shader));
	out->verts = malloc((size_t)r->nverts[m] * sizeof(out->verts[0]));
	out->tris = malloc((size_t)me->num_tris * 4 * sizeof(out->tris[0]));
	out->weights = malloc(((size_t)me->num_weights + (size_t)made * RM_MD5_ROUND_WEIGHTS) * sizeof(out->weights[0]));

	if (!out->verts || !out->tris || !out->weights)
	{
		return 0;
	}

	/* the model's own vertices and weights as they are */
	memcpy(out->verts, me->verts, (size_t)me->num_verts * sizeof(out->verts[0]));
	memcpy(out->weights, me->weights, (size_t)me->num_weights * sizeof(out->weights[0]));
	out->num_verts = me->num_verts;
	out->num_weights = me->num_weights;

	/* the new ones in their order: the edge's place and weights, which every pair on it gets alike */
	for (i = 0; out->num_verts < r->nverts[m]; i++)
	{
		const long id = r->raw[i].id;

		if ((r->raw[i].a >= r->vfirst[m]) && (r->mid_of[id] == out->num_verts))
		{
			const md5_vert_t *a = &me->verts[r->raw[i].a - r->vfirst[m]], *b = &me->verts[r->raw[i].b - r->vfirst[m]];
			md5_vert_t *v = &out->verts[out->num_verts++];

			v->st[0] = a->st[0] + 0.5f * (b->st[0] - a->st[0]);
			v->st[1] = a->st[1] + 0.5f * (b->st[1] - a->st[1]);
			v->start_weight = out->num_weights;
			v->num_weights = rm_md5_blend(r, &r->edge[r->edge_of[id]], &out->weights[out->num_weights]);
			out->num_weights += v->num_weights;
		}
	}

	/* a triangle's four, wound as it is */
	for (i = 0; i < me->num_tris; i++, t++)
	{
		const int *v = me->tris[i];
		const int ab = (int)r->mid_of[3 * t], bc = (int)r->mid_of[3 * t + 1], ca = (int)r->mid_of[3 * t + 2];
		const int four[4][3] = { { v[0], ab, ca }, { ab, bc, ca }, { ca, bc, v[2] }, { ab, v[1], bc } };

		for (k = 0; k < 4; k++)
		{
			memcpy(out->tris[out->num_tris++], four[k], sizeof(four[k]));
		}
	}

	return 1;
}

int
rm_md5_round(const md5_model_t *in, long vcap, long icap, md5_model_t *out)
{
	rm_md5_round_t r;
	long nv = 0, t = 0;
	int m, ok;

	memset(out, 0, sizeof(*out));
	memset(&r, 0, sizeof(r));
	r.in = in;
	ok = rm_md5_round_read(&r, vcap, icap);

	if (ok)
	{
		rm_md5_round_near(&r);
		rm_md5_round_edges(&r);

		for (m = 0; m < in->num_meshes; m++)
		{
			nv += r.nverts[m];
		}

		ok = nv <= vcap;
	}

	if (ok)
	{
		out->joints = malloc((size_t)in->num_joints * sizeof(out->joints[0]));
		out->meshes = calloc((size_t)in->num_meshes, sizeof(out->meshes[0]));
		out->num_joints = in->num_joints;
		out->num_meshes = out->meshes ? in->num_meshes : 0;
		ok = out->joints && out->meshes;

		if (ok)
		{
			memcpy(out->joints, in->joints, (size_t)in->num_joints * sizeof(out->joints[0]));
		}

		for (m = 0; ok && (m < in->num_meshes); t += in->meshes[m++].num_tris)
		{
			ok = rm_md5_round_mesh(&r, m, t, &out->meshes[m]);
		}

		if (!ok)
		{
			MD5_FreeModel(out);
		}
	}

	rm_md5_round_free(&r);
	return ok;
}

int
rm_md5_round_wait(int *wait, int fits, int low)
{
	if (!fits || (*wait && !low))
	{
		*wait = RM_MD5_ROUND_VIEWS;
		return 0;
	}

	*wait -= *wait > 0;
	return *wait == 0;
}
