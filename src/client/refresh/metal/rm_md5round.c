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
 * =======================================================================
 *
 * Round heads and forearms for an MD5 model (TASK438, r_md5_round;
 * docs/runbook/TASK438.md). The C library and files/md5.h alone, so the
 * unit suite links it as it ships (tests/unit/test_rm_md5round.c).
 *
 * =======================================================================
 */

#include "header/rm_md5.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ROUND_FIT 4             /* passes that move the file's points out before the first cut */
#define ROUND_STEP 0.8f         /* of each pass: under 1, so a point of three neighbours settles too */

/*
 * What is being cut. keep says of each side of each triangle, side k from
 * corner k to the next, that it is not cut: ROUND_HARD, or ROUND_EDGE where
 * a round part ends
 */
enum { ROUND_CUT = 0, ROUND_HARD, ROUND_EDGE };

typedef struct
{
	long nv, nt;
	unsigned short *idx, *pt, *same;
	unsigned char *keep;
	float (*uv)[2];
} round_mesh_t;

typedef struct
{
	unsigned short lo, hi;      /* the two points, the lower first */
	long at;                    /* triangle * 3 + side */
} round_edge_t;

static void
round_mesh_free(round_mesh_t *m)
{
	free(m->idx);
	free(m->pt);
	free(m->same);
	free(m->keep);
	free(m->uv);
	memset(m, 0, sizeof(*m));
}

static int
round_mesh_alloc(round_mesh_t *m, long nv, long nt)
{
	memset(m, 0, sizeof(*m));
	m->idx = malloc((size_t)nt * 3 * sizeof(m->idx[0]));
	m->pt = malloc((size_t)nv * sizeof(m->pt[0]));
	m->same = malloc((size_t)nv * sizeof(m->same[0]));
	m->keep = malloc((size_t)nt * 3);
	m->uv = malloc((size_t)nv * sizeof(m->uv[0]));
	return m->idx && m->pt && m->same && m->keep && m->uv;
}

/* whether a joint's name, in small letters, has part in it: anywhere, or at its end alone */
static int
round_named(const char *joint, const char *part, int end)
{
	char low[MD5_MAX_NAME];
	const char *at;
	size_t i;

	for (i = 0; (i + 1 < sizeof(low)) && joint[i]; i++)
	{
		low[i] = (char)tolower((unsigned char)joint[i]);
	}

	low[i] = '\0';
	at = strstr(low, part);
	return at && (!end || (i >= strlen(part) && !strcmp(low + i - strlen(part), part)));
}

int
rm_md5_round_part(const md5_model_t *model, int joint)
{
	const char *name = model->joints[joint].name;
	int i;

	if (round_named(name, "head", 0))
	{
		return 1;
	}

	/* a forearm of flesh carries a hand: the infantry's other one is its gun, and carries the gun's handle */
	for (i = 0; i < model->num_joints; i++)
	{
		if ((model->joints[i].parent == joint) && round_named(model->joints[i].name, "hand", 1))
		{
			return round_named(name, "lowerarm", 0) || round_named(name, "forearm", 0);
		}
	}

	return 0;
}

static int
round_edge_cmp(const void *a, const void *b)
{
	const round_edge_t *e = a, *f = b;

	if (e->lo != f->lo)
	{
		return (e->lo < f->lo) ? -1 : 1;
	}

	if (e->hi != f->hi)
	{
		return (e->hi < f->hi) ? -1 : 1;
	}

	return (e->at < f->at) ? -1 : (e->at > f->at);
}

/* the nt * 3 sides of the triangles by their two points, in one order for one mesh */
static round_edge_t *
round_edges(const round_mesh_t *m)
{
	round_edge_t *e = malloc((size_t)m->nt * 3 * sizeof(*e));
	long i;

	for (i = 0; e && (i < m->nt * 3); i++)
	{
		const unsigned short a = m->pt[m->idx[i]], b = m->pt[m->idx[i - i % 3 + (i + 1) % 3]];

		e[i].lo = (a < b) ? a : b;
		e[i].hi = (a < b) ? b : a;
		e[i].at = i;
	}

	if (e)
	{
		qsort(e, (size_t)m->nt * 3, sizeof(*e), round_edge_cmp);
	}

	return e;
}

static void
round_normal(const float *pos, const unsigned short *tri, float *n)
{
	const float *a = pos + 3 * tri[0], *b = pos + 3 * tri[1], *c = pos + 3 * tri[2];
	const float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, v[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };

	n[0] = u[1] * v[2] - u[2] * v[1];
	n[1] = u[2] * v[0] - u[0] * v[2];
	n[2] = u[0] * v[1] - u[1] * v[0];
}

/* the joint that holds most of vertex i of a mesh, the first of them; -1 for a vertex that no joint holds */
static int
round_joint(const md5_mesh_t *mesh, long i)
{
	const md5_weight_t *wt = mesh->weights + mesh->verts[i].start_weight;
	float best = 0.0f;
	int joint = -1, w, x;

	for (w = 0; w < mesh->verts[i].num_weights; w++)
	{
		float sum = 0.0f;

		for (x = 0; x < mesh->verts[i].num_weights; x++)
		{
			sum += (wt[x].joint == wt[w].joint) ? wt[x].bias : 0.0f;
		}

		if (sum > best)
		{
			best = sum;
			joint = wt[w].joint;
		}
	}

	return joint;
}

/* which sides are cut and which are kept, and why: 0 when none is cut, or no memory */
static int
round_keep(const md5_model_t *model, const float *pos, round_mesh_t *m)
{
	unsigned char *part = malloc((size_t)m->nv);
	round_edge_t *e = round_edges(m);
	long n = m->nt * 3, i, j, v = 0, cut = 0;
	int k;

	/* a vertex is of a round part when the joint that holds most of it is */
	for (k = 0; part && (k < model->num_meshes); k++)
	{
		const md5_mesh_t *mesh = &model->meshes[k];

		for (i = 0; (i < mesh->num_verts) && (v < m->nv); i++, v++)
		{
			const int joint = round_joint(mesh, i);

			part[v] = (unsigned char)((joint >= 0) && rm_md5_round_part(model, joint));
		}
	}

	memset(m->keep, ROUND_HARD, (size_t)n);

	for (i = 0; part && e && (i < n); i = j)
	{
		float a[3], b[3], d, len;
		const unsigned short *s, *t;

		for (j = i + 1; (j < n) && (e[j].lo == e[i].lo) && (e[j].hi == e[i].hi); j++)
		{
		}

		s = m->idx + e[i].at - e[i].at % 3;
		t = m->idx + e[i + (j - i == 2)].at - e[i + (j - i == 2)].at % 3;

		if ((j - i != 2) || (e[i].lo == e[i].hi))
		{
			continue;
		}

		if (!part[s[0]] || !part[s[1]] || !part[s[2]] || !part[t[0]] || !part[t[1]] || !part[t[2]])
		{
			m->keep[e[i].at] = m->keep[e[i + 1].at] = ROUND_EDGE;
			continue;
		}

		round_normal(pos, s, a);
		round_normal(pos, t, b);
		d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		len = sqrtf((a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) * (b[0] * b[0] + b[1] * b[1] + b[2] * b[2]));

		if ((len > 0.0f) && (d > RM_MD5_ROUND_HARD * len))
		{
			m->keep[e[i].at] = m->keep[e[i + 1].at] = ROUND_CUT;
			cut++;
		}
	}

	free(part);
	free(e);
	return cut > 0;
}

/* a new vertex of o on the side at of m, whose place is that of vertex first (or its own) */
static long
round_vertex(const round_mesh_t *m, round_mesh_t *o, long at, long first)
{
	const unsigned short a = m->idx[at], b = m->idx[at - at % 3 + (at + 1) % 3];
	const long v = o->nv++;

	o->uv[v][0] = 0.5f * (m->uv[a][0] + m->uv[b][0]);
	o->uv[v][1] = 0.5f * (m->uv[a][1] + m->uv[b][1]);
	o->pt[v] = o->same[v] = (unsigned short)((first < 0) ? v : first);
	return v;
}

static void
round_tri(round_mesh_t *o, long a, long b, long c, int keep)
{
	unsigned short *t = o->idx + 3 * o->nt;

	t[0] = (unsigned short)a;
	t[1] = (unsigned short)b;
	t[2] = (unsigned short)c;
	memset(o->keep + 3 * o->nt, 0, 3);
	o->keep[3 * o->nt++ + 2] = (unsigned char)keep;   /* only the side from c to a can be a whole side of m */
}

/*
 * One cut of m into o, and what a frame does for it into lv; 0, with o
 * freed, when it does not fit or memory ends. At the first cut (fit) the
 * points where a round part ends are listed behind those that move: a
 * frame moves them out with the others before the cut, so that the part
 * is round up to its end, and puts them back where the file has them.
 */
static int
round_level(const round_mesh_t *m, round_mesh_t *o, rm_md5_round_level_t *lv, long vcap, long icap, int fit)
{
	const long n = m->nt * 3;
	long i, j, k, cuts = 0, ok = 0;
	round_edge_t *e = round_edges(m);
	long *mid = malloc((size_t)n * sizeof(*mid)), *deg = calloc((size_t)m->nv, 2 * sizeof(*deg));
	unsigned char *fixed = calloc((size_t)m->nv, 1);

	memset(lv, 0, sizeof(*lv));
	memset(o, 0, sizeof(*o));
	lv->nin = m->nv;

	for (i = 0; i < n; i++)
	{
		cuts += m->keep[i] == ROUND_CUT;
	}

	if (!e || !mid || !deg || !fixed || (cuts < 2) || (3 * (m->nt + cuts) > icap) || !round_mesh_alloc(o, m->nv + cuts,
			m->nt + cuts))
	{
		goto done;
	}

	lv->mid = malloc((size_t)cuts * sizeof(lv->mid[0]));
	lv->at = malloc((size_t)m->nv * sizeof(lv->at[0]));
	lv->first = malloc((size_t)(m->nv + 1) * sizeof(lv->first[0]));
	lv->nb = malloc((size_t)n * 2 * sizeof(lv->nb[0]));
	lv->copy = malloc((size_t)m->nv * sizeof(lv->copy[0]));

	if (!lv->mid || !lv->at || !lv->first || !lv->nb || !lv->copy)
	{
		goto done;
	}

	memcpy(o->pt, m->pt, (size_t)m->nv * sizeof(o->pt[0]));
	memcpy(o->same, m->same, (size_t)m->nv * sizeof(o->same[0]));
	memcpy(o->uv, m->uv, (size_t)m->nv * sizeof(o->uv[0]));
	o->nv = m->nv;

	/*
	 * Each cut side is the side of two triangles: one new vertex, or two at
	 * one place where the texture has a seam. A point at the end of a kept
	 * side stays where it is.
	 */
	for (i = 0; i < n; i = j)
	{
		const long s = e[i].at, t = e[(i + 1 < n) ? i + 1 : i].at;
		const unsigned short s0 = m->idx[s], s1 = m->idx[s - s % 3 + (s + 1) % 3];
		const unsigned short t0 = m->idx[t], t1 = m->idx[t - t % 3 + (t + 1) % 3];
		const int same = ((s0 == t0) && (s1 == t1)) || ((s0 == t1) && (s1 == t0));

		for (j = i; (j < n) && (e[j].lo == e[i].lo) && (e[j].hi == e[i].hi); j++)
		{
			mid[e[j].at] = -1;
			fixed[e[i].lo] |= m->keep[e[j].at];
			fixed[e[i].hi] |= m->keep[e[j].at];
		}

		deg[2 * e[i].lo]++;
		deg[2 * e[i].hi]++;

		if (m->keep[s] != ROUND_CUT)
		{
			continue;
		}

		if ((j - i != 2) || (m->keep[t] != ROUND_CUT) || (o->nv + 1 + !same > vcap))
		{
			goto done;
		}

		mid[s] = round_vertex(m, o, s, -1);
		mid[t] = same ? mid[s] : round_vertex(m, o, t, mid[s]);

		for (k = mid[s]; k < o->nv; k++)
		{
			unsigned short *q = lv->mid[k - m->nv];

			q[0] = e[i].lo;
			q[1] = e[i].hi;
			q[2] = m->pt[m->idx[s - s % 3 + (s + 2) % 3]];
			q[3] = m->pt[m->idx[t - t % 3 + (t + 2) % 3]];
		}

		deg[2 * e[i].lo + 1]++;
		deg[2 * e[i].hi + 1]++;
	}

	/* the points that move have no kept side and three neighbours or more; then those where a round part ends */
	for (k = 0; k < (fit ? 2 : 1); k++)
	{
		for (i = 0; i < m->nv; i++)
		{
			if ((deg[2 * i] >= 3) && (k ? ((fixed[i] == ROUND_EDGE) && deg[2 * i + 1]) : !fixed[i]))
			{
				lv->at[lv->nfit] = (unsigned short)i;
				lv->first[lv->nfit++] = deg[2 * i];
				deg[2 * i + 1] = -lv->nfit;   /* its place in the list, and below zero */
			}
		}

		lv->nfree = k ? lv->nfree : lv->nfit;
	}

	for (i = 0, k = 0; i <= lv->nfit; i++)
	{
		const long d = (i < lv->nfit) ? lv->first[i] : 0;

		lv->first[i] = k;
		k += d;
	}

	for (i = 0; i < n; i = j)
	{
		const long lo = -deg[2 * e[i].lo + 1] - 1, hi = -deg[2 * e[i].hi + 1] - 1;

		for (j = i; (j < n) && (e[j].lo == e[i].lo) && (e[j].hi == e[i].hi); j++)
		{
		}

		if (lo >= 0)
		{
			lv->nb[lv->first[lo]++] = e[i].hi;
		}

		if (hi >= 0)
		{
			lv->nb[lv->first[hi]++] = e[i].lo;
		}
	}

	/* each first is now the next one's start: back by one */
	for (i = lv->nfit; i > 0; i--)
	{
		lv->first[i] = lv->first[i - 1];
	}

	lv->first[0] = 0;

	for (i = 0; i < m->nv; i++)
	{
		if ((m->pt[i] != i) && (deg[2 * m->pt[i] + 1] < 0) && (-deg[2 * m->pt[i] + 1] <= lv->nfree))
		{
			lv->copy[lv->ncopy][0] = (unsigned short)i;
			lv->copy[lv->ncopy++][1] = m->pt[i];
		}
	}

	/* the triangles: four of one with three cut sides, three or two of one with two or one, in the file's winding */
	for (i = 0; i < m->nt; i++)
	{
		const unsigned short *v = m->idx + 3 * i;
		const long *c = mid + 3 * i;
		const unsigned char *kp = m->keep + 3 * i;
		const int cut = (c[0] >= 0) + (c[1] >= 0) + (c[2] >= 0);

		/* k: the corner after the one uncut side, or before the one cut side */
		for (k = 0; (k < 2) && !(((cut == 2) && (c[(k + 2) % 3] < 0)) || ((cut == 1) && (c[k] >= 0))); k++)
		{
		}

		if (cut == 3)
		{
			round_tri(o, v[0], c[0], c[2], 0);
			round_tri(o, c[0], v[1], c[1], 0);
			round_tri(o, c[2], c[1], v[2], 0);
			round_tri(o, c[0], c[1], c[2], 0);
		}
		else if (cut == 2)
		{
			round_tri(o, c[k], v[(k + 1) % 3], c[(k + 1) % 3], 0);
			round_tri(o, v[k], c[k], c[(k + 1) % 3], 0);
			round_tri(o, v[k], c[(k + 1) % 3], v[(k + 2) % 3], kp[(k + 2) % 3]);
		}
		else if (cut == 1)
		{
			round_tri(o, v[k], c[k], v[(k + 2) % 3], kp[(k + 2) % 3]);
			round_tri(o, c[k], v[(k + 1) % 3], v[(k + 2) % 3], 0);
			o->keep[3 * o->nt - 2] = kp[(k + 1) % 3];
		}
		else
		{
			round_tri(o, v[0], v[1], v[2], kp[2]);
			o->keep[3 * o->nt - 3] = kp[0];
			o->keep[3 * o->nt - 2] = kp[1];
		}
	}

	lv->nout = o->nv;
	ok = 1;

done:
	free(e);
	free(mid);
	free(deg);
	free(fixed);

	if (!ok)
	{
		round_mesh_free(o);
	}

	return (int)ok;
}

void
rm_md5_round_free(rm_md5_round_t *r)
{
	int i;

	for (i = 0; i < RM_MD5_ROUND_LEVELS; i++)
	{
		free(r->level[i].mid);
		free(r->level[i].at);
		free(r->level[i].first);
		free(r->level[i].nb);
		free(r->level[i].copy);
	}

	free(r->idx);
	free(r->uv);
	free(r->same);
	free(r->pt);
	free(r->work);
	free(r->joint);
	memset(r, 0, sizeof(*r));
}

int
rm_md5_round(const md5_model_t *model, const float *pos, const unsigned short *idx, long nidx, const float (*uv)[2],
		const unsigned short *pt, const unsigned short *same, long nv, long vcap, long icap, rm_md5_round_t *r)
{
	round_mesh_t m, o;
	long v = 0;
	int i, ok;

	memset(r, 0, sizeof(*r));
	memset(&m, 0, sizeof(m));
	ok = (nv > 0) && (nidx >= 3) && round_mesh_alloc(&m, nv, nidx / 3);

	if (ok)
	{
		m.nv = nv;
		m.nt = nidx / 3;
		memcpy(m.idx, idx, (size_t)m.nt * 3 * sizeof(m.idx[0]));
		memcpy(m.pt, pt, (size_t)nv * sizeof(m.pt[0]));
		memcpy(m.same, same, (size_t)nv * sizeof(m.same[0]));
		memcpy(m.uv, uv, (size_t)nv * sizeof(m.uv[0]));
		ok = round_keep(model, pos, &m);
	}

	for (i = 0; ok && (i < RM_MD5_ROUND_LEVELS); i++)
	{
		ok = round_level(&m, &o, &r->level[i], (vcap < 65535) ? vcap : 65535, icap, i == 0);
		round_mesh_free(&m);
		m = o;
	}

	if (!ok)
	{
		round_mesh_free(&m);
		rm_md5_round_free(r);
		return 0;
	}

	r->nfile = nv;
	r->nverts = m.nv;
	r->nindices = m.nt * 3;
	r->idx = m.idx;
	r->uv = m.uv;
	r->same = m.same;
	r->pt = m.pt;
	free(m.keep);
	r->work = malloc((size_t)m.nv * 3 * sizeof(float));
	r->joint = malloc((size_t)nv * sizeof(r->joint[0]));

	if (!r->work || !r->joint)
	{
		rm_md5_round_free(r);
		return 0;
	}

	memset(r->joint, 0, (size_t)nv * sizeof(r->joint[0]));

	for (i = 0; i < model->num_meshes; i++)
	{
		long k;

		for (k = 0; (k < model->meshes[i].num_verts) && (v < nv); k++, v++)
		{
			const int joint = round_joint(&model->meshes[i], k);

			r->joint[v] = (unsigned short)((joint < 0) ? 0 : joint);
		}
	}

	return 1;
}

/* the work of one frame beyond skinning the file's vertices, in rm_md5_work's units */
unsigned long
rm_md5_round_work(const rm_md5_round_t *r)
{
	unsigned long n = (unsigned long)r->nverts + 2ul * (unsigned long)(r->nindices / 3);
	int l;

	/* each pass of the move before the cut, and each cut, reads a point's neighbours */
	for (l = 0; l < RM_MD5_ROUND_LEVELS; l++)
	{
		const rm_md5_round_level_t *lv = &r->level[l];

		n += (l ? 1ul : (unsigned long)ROUND_FIT + 1ul) * (unsigned long)(lv->first ? lv->first[lv->nfit] : 0);
	}

	return n;
}

/* Loop's weight of each neighbour of a point with n of them, as Warren has it */
static float
round_weight(long n)
{
	return (n == 3) ? 0.1875f : 0.375f / (float)n;
}

/* Loop's place of free point k of lv from the places p, and the point's own place there in *own */
static void
round_point(const rm_md5_round_level_t *lv, long k, const float *p, float *out, const float **own)
{
	const long n = lv->first[k + 1] - lv->first[k];
	const float w = round_weight(n), c = 1.0f - (float)n * w;
	float sum[3] = { 0, 0, 0 };
	long i;

	for (i = lv->first[k]; i < lv->first[k + 1]; i++)
	{
		const float *q = p + 3 * lv->nb[i];

		sum[0] += q[0];
		sum[1] += q[1];
		sum[2] += q[2];
	}

	*own = p + 3 * lv->at[k];
	out[0] = c * (*own)[0] + w * sum[0];
	out[1] = c * (*own)[1] + w * sum[1];
	out[2] = c * (*own)[2] + w * sum[2];
}

/*
 * The picture stays where it was. A vertex has the texture coordinate of
 * a place on the file's triangles: its own, or the middle of a side. The
 * cut moves it from there, out of the surface, which makes the shape
 * round, and along it, which moves the surface under the picture and
 * bends every line of a painted face. So of each move the part along the
 * round shape's normal is kept and the rest is dropped. A vertex that the
 * cut left in its place keeps its bytes.
 */
static void
round_along(const rm_md5_round_t *r, const float *in, float *out, float *nrm)
{
	float *flat = r->work;
	long i, t;
	int l, a;

	/* the place on the file's triangles */
	memcpy(flat, in, (size_t)r->nfile * 3 * sizeof(float));

	for (l = 0; l < RM_MD5_ROUND_LEVELS; l++)
	{
		const rm_md5_round_level_t *lv = &r->level[l];

		for (i = lv->nin; i < lv->nout; i++)
		{
			const unsigned short *q = lv->mid[i - lv->nin];

			for (a = 0; a < 3; a++)
			{
				flat[3 * i + a] = 0.5f * (flat[3 * q[0] + a] + flat[3 * q[1] + a]);
			}
		}
	}

	/* the round shape's normal at each place, the larger triangle counting for more */
	memset(nrm, 0, (size_t)r->nverts * 3 * sizeof(float));

	for (t = 0; t < r->nindices; t += 3)
	{
		const unsigned short v[3] = { r->pt[r->idx[t]], r->pt[r->idx[t + 1]], r->pt[r->idx[t + 2]] };
		float n[3];

		round_normal(out, v, n);

		for (a = 0; a < 3; a++)
		{
			nrm[3 * v[a]] += n[0];
			nrm[3 * v[a] + 1] += n[1];
			nrm[3 * v[a] + 2] += n[2];
		}
	}

	for (i = 0; i < r->nverts; i++)
	{
		const float *n = nrm + 3 * i, *p = out + 3 * i;
		float *f = flat + 3 * i;
		const float d[3] = { p[0] - f[0], p[1] - f[1], p[2] - f[2] };
		const float len = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];

		if ((r->pt[i] != i) || ((d[0] == 0.0f) && (d[1] == 0.0f) && (d[2] == 0.0f)) || !(len > 0.0f))
		{
			memcpy(f, p, 3 * sizeof(float));
		}
		else
		{
			const float h = (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]) / len;

			f[0] += h * n[0];
			f[1] += h * n[1];
			f[2] += h * n[2];
		}
	}

	/* the other vertices at a place first: they compare the first's old place */
	for (i = 0; i < r->nverts; i++)
	{
		const long p = r->pt[i];

		if ((p != i) && memcmp(flat + 3 * p, out + 3 * p, 3 * sizeof(float)))
		{
			memcpy(out + 3 * i, flat + 3 * p, 3 * sizeof(float));
		}
	}

	for (i = 0; i < r->nverts; i++)
	{
		if (r->pt[i] == i)
		{
			memcpy(out + 3 * i, flat + 3 * i, 3 * sizeof(float));
		}
	}
}

void
rm_md5_round_frame(const rm_md5_round_t *r, const float *in, float *out, float *tmp)
{
	const rm_md5_round_level_t *lv = &r->level[0];
	const float *own;
	long i, k;
	int l, a;

	memcpy(out, in, (size_t)r->nfile * 3 * sizeof(float));

	/* out from the file's place by what the cut would take: after a few passes the cut brings each point back */
	for (l = 0; l < ROUND_FIT; l++)
	{
		for (k = 0; k < lv->nfit; k++)
		{
			round_point(lv, k, out, tmp + 3 * k, &own);

			for (a = 0; a < 3; a++)
			{
				tmp[3 * k + a] = own[a] + ROUND_STEP * (in[3 * lv->at[k] + a] - tmp[3 * k + a]);
			}
		}

		for (k = 0; k < lv->nfit; k++)
		{
			memcpy(out + 3 * lv->at[k], tmp + 3 * k, 3 * sizeof(float));
		}
	}

	for (l = 0; l < RM_MD5_ROUND_LEVELS; l++)
	{
		lv = &r->level[l];

		for (k = 0; k < lv->nfree; k++)
		{
			round_point(lv, k, out, tmp + 3 * k, &own);
		}

		for (i = lv->nin; i < lv->nout; i++)
		{
			const unsigned short *q = lv->mid[i - lv->nin];

			for (a = 0; a < 3; a++)
			{
				out[3 * i + a] = 0.375f * (out[3 * q[0] + a] + out[3 * q[1] + a]) +
					0.125f * (out[3 * q[2] + a] + out[3 * q[3] + a]);
			}
		}

		for (k = 0; k < lv->nfree; k++)
		{
			memcpy(out + 3 * lv->at[k], tmp + 3 * k, 3 * sizeof(float));
		}

		/* where a round part ends, the file's place again */
		for (k = lv->nfree; k < lv->nfit; k++)
		{
			memcpy(out + 3 * lv->at[k], in + 3 * lv->at[k], 3 * sizeof(float));
		}

		for (k = 0; k < lv->ncopy; k++)
		{
			memcpy(out + 3 * lv->copy[k][0], out + 3 * lv->copy[k][1], 3 * sizeof(float));
		}
	}

	round_along(r, in, out, tmp);
}

/*
 * A part that a frame folds away (an md5scale of 0 on its joint: a head
 * shot off) has nothing to make round: its places lie in next to no room,
 * and the normals of what the cut makes there are rounding errors, which
 * a shell, four units along each, draws as a ball of splinters. So a
 * vertex of the file is folded when the joint that holds most of it has
 * no size to speak of (RM_MD5_ROUND_FOLD), and a new vertex when an end
 * of its side is.
 */
long
rm_md5_round_fold(const rm_md5_round_t *r, const float *scale, unsigned char *fold)
{
	long i, n = 0;
	int l;

	for (i = 0; i < r->nfile; i++)
	{
		fold[i] = !(scale[r->joint[i]] > RM_MD5_ROUND_FOLD);
		n += fold[i];
	}

	for (l = 0; n && (l < RM_MD5_ROUND_LEVELS); l++)
	{
		const rm_md5_round_level_t *lv = &r->level[l];

		for (i = lv->nin; i < lv->nout; i++)
		{
			const unsigned short *q = lv->mid[i - lv->nin];

			fold[i] = fold[q[0]] | fold[q[1]];
		}
	}

	return n;
}

/*
 * The folded vertices of a frame: one of the file's has the file's place
 * and normal, a new one the middle of its side's two ends' places and of
 * their normals, not made unit. So the shell around a triangle that is
 * all folded is a piece of the shell around the file's triangle it was
 * cut from.
 */
void
rm_md5_round_folded(const rm_md5_round_t *r, const unsigned char *fold, const float *in, const float *nin, float *out,
		float *nout)
{
	long i;
	int l, a;

	for (i = 0; i < r->nfile; i++)
	{
		if (fold[i])
		{
			memcpy(out + 3 * i, in + 3 * i, 3 * sizeof(float));
			memcpy(nout + 3 * i, nin + 3 * i, 3 * sizeof(float));
		}
	}

	for (l = 0; l < RM_MD5_ROUND_LEVELS; l++)
	{
		const rm_md5_round_level_t *lv = &r->level[l];

		for (i = lv->nin; i < lv->nout; i++)
		{
			const unsigned short *q = lv->mid[i - lv->nin];

			for (a = 0; fold[i] && (a < 3); a++)
			{
				out[3 * i + a] = 0.5f * (out[3 * q[0] + a] + out[3 * q[1] + a]);
				nout[3 * i + a] = 0.5f * (nout[3 * q[0] + a] + nout[3 * q[1] + a]);
			}
		}
	}
}
