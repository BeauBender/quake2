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
 * The pure part of ref_metal's shot marks (TASK427): header/rm_marks.h
 * says what each function does. The C library alone.
 *
 * =======================================================================
 */

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_marks.h"
#include "common/mtl_shader_math.h"
#include "common/mtl_detail_math.h"   /* mtl_detail_axis: the axes of a wall's packed tilt (TASK436) */

_Static_assert(RM_MARK_WALLS <= 255, "a vertex's wall (rm_mark_t) is a byte");

#define MARK_PI 3.14159265358979f
#define MARK_FACE_COS 0.98f     /* a face within about 11 degrees of the hit's normal */
#define MARK_FACE_DIST 1.5f     /* and no farther from the hit */
#define MARK_POLY 64            /* the most vertices of a face */
#define MARK_CUT (MARK_POLY + 8) /* the most points while a face is cut */
#define MARK_DENT 0.25f         /* a face with a deeper dent is not convex; what a map's compiler rounds is far below */

/* one finite number that is all of s */
static int
mark_float(const char *s, float *out)
{
	char *end = NULL;
	float v;

	if (!s || !*s)
	{
		return 0;
	}

	errno = 0;
	v = strtof(s, &end);

	if (!end || *end || (end == s) || !isfinite(v))
	{
		return 0;
	}

	*out = v;
	return 1;
}

int
rm_mark_parse(int argc, const char *const *argv, rm_mark_hit_t *hit)
{
	rm_mark_hit_t h;
	float v[RM_MARK_ARGS_WAY], len;
	int i;

	if (((argc != RM_MARK_ARGS) && (argc != RM_MARK_ARGS_WAY)) || !argv || !hit)
	{
		return 0;
	}

	for (i = 0; i < argc; i++)
	{
		if (!mark_float(argv[i], &v[i]))
		{
			return 0;
		}
	}

	if (!(v[0] >= 0.0f) || !(v[0] < (float)RM_MARK_KINDS) || (v[0] != floorf(v[0])))
	{
		return 0;
	}

	for (i = 0; i < 3; i++)
	{
		if (!(fabsf(v[1 + i]) <= RM_MARK_COORD))
		{
			return 0;
		}
	}

	len = sqrtf(v[4] * v[4] + v[5] * v[5] + v[6] * v[6]);

	if (!(len >= 0.5f) || !(len <= 2.0f))
	{
		return 0;
	}

	h.kind = (int)v[0];

	for (i = 0; i < 3; i++)
	{
		h.origin[i] = v[1 + i];
		h.normal[i] = v[4 + i] / len;
	}

	h.scale = (v[7] < RM_MARK_MIN_SCALE) ? RM_MARK_MIN_SCALE : (v[7] > RM_MARK_MAX_SCALE) ? RM_MARK_MAX_SCALE : v[7];
	len = (argc == RM_MARK_ARGS_WAY) ? sqrtf(v[8] * v[8] + v[9] * v[9] + v[10] * v[10]) : 0.0f;

	for (i = 0; i < 3; i++)
	{
		h.way[i] = ((len >= 0.5f) && (len <= 2.0f)) ? v[8 + i] / len : 0.0f;
	}

	h.wall = 0;

	*hit = h;
	return 1;
}

float
rm_mark_radius(int kind)
{
	static const float radius[RM_MARK_KINDS] = { 5.0f, 3.6f, 7.0f, 5.0f, 44.0f, 52.0f };

	return ((kind >= 0) && (kind < RM_MARK_KINDS)) ? radius[kind] : 0.0f;
}

/* an integer's hash (the finalizer of MurmurHash3, public domain) */
static unsigned
mark_hash(unsigned h)
{
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return h;
}

float
rm_mark_angle(const float *origin)
{
	unsigned h = 0x9e3779b9u;
	int i;

	for (i = 0; i < 3; i++)
	{
		float v = origin ? origin[i] * 8.0f : 0.0f;

		if (!(v > -1.0e9f) || !(v < 1.0e9f))
		{
			v = 0.0f;
		}

		h = mark_hash(h ^ (unsigned)(long)floorf(v));
	}

	return (float)(h & 0xffffu) * (2.0f * MARK_PI / 65536.0f);
}

void
rm_mark_basis(const float *normal, float angle, float *right, float *up)
{
	const float ax = fabsf(normal[0]), ay = fabsf(normal[1]), az = fabsf(normal[2]);
	float a[3] = { 0.0f, 0.0f, 0.0f }, r[3], u[3], len;
	const float c = cosf(angle), s = sinf(angle);
	int i;

	/* the axis the normal leans on least */
	a[((ax <= ay) && (ax <= az)) ? 0 : (ay <= az) ? 1 : 2] = 1.0f;
	r[0] = a[1] * normal[2] - a[2] * normal[1];
	r[1] = a[2] * normal[0] - a[0] * normal[2];
	r[2] = a[0] * normal[1] - a[1] * normal[0];
	len = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);

	if (!(len > 0.0f))
	{
		len = 1.0f;
	}

	for (i = 0; i < 3; i++)
	{
		r[i] /= len;
	}

	u[0] = normal[1] * r[2] - normal[2] * r[1];
	u[1] = normal[2] * r[0] - normal[0] * r[2];
	u[2] = normal[0] * r[1] - normal[1] * r[0];

	for (i = 0; i < 3; i++)
	{
		right[i] = c * r[i] + s * u[i];
		up[i] = c * u[i] - s * r[i];
	}
}

float
rm_mark_slant(const rm_mark_hit_t *hit, float *angle)
{
	const float in = -(hit->way[0] * hit->normal[0] + hit->way[1] * hit->normal[1] + hit->way[2] * hit->normal[2]);
	float r[3], u[3], along[3], x, y;
	int i;

	/* into the wall by the sine of its angle to it, 1 when straight; a mark drawn out by less than RM_MARK_GRAZE is round */
	if (((hit->kind != RM_MARK_BULLET) && (hit->kind != RM_MARK_SHELL)) || !(in > 0.0f) || !(in * RM_MARK_GRAZE < 1.0f))
	{
		return 1.0f;
	}

	for (i = 0; i < 3; i++)
	{
		along[i] = hit->way[i] + in * hit->normal[i];
	}

	rm_mark_basis(hit->normal, 0.0f, r, u);
	x = along[0] * r[0] + along[1] * r[1] + along[2] * r[2];
	y = along[0] * u[0] + along[1] * u[1] + along[2] * u[2];
	*angle = atan2f(y, x);
	return (in * RM_MARK_STRETCH > 1.0f) ? 1.0f / in : RM_MARK_STRETCH;
}

int
rm_mark_face_ok(const rm_mark_hit_t *hit, const float *fnormal, float fdist)
{
	const float facing = hit->normal[0] * fnormal[0] + hit->normal[1] * fnormal[1] + hit->normal[2] * fnormal[2];
	const float off = hit->origin[0] * fnormal[0] + hit->origin[1] * fnormal[1] + hit->origin[2] * fnormal[2] - fdist;

	return (facing >= MARK_FACE_COS) && (fabsf(off) <= MARK_FACE_DIST);
}

int
rm_mark_tile(int kind, const float *origin)
{
	if ((kind == RM_MARK_BULLET) || (kind == RM_MARK_SHELL))
	{
		/* other bits of the place's hash than the turn's lowest */
		const unsigned h = (unsigned)(rm_mark_angle(origin) * (65536.0f / (2.0f * MARK_PI)) + 0.5f);

		return kind * RM_MARK_VARIANTS + (int)((mark_hash(h ^ 0x5bd1e995u) >> 7) % RM_MARK_VARIANTS);
	}

	return ((kind > RM_MARK_SHELL) && (kind < RM_MARK_KINDS)) ? 2 * RM_MARK_VARIANTS + kind - 2 : -1;
}

int
rm_mark_graze_tile(int kind, const float *origin)
{
	const int t = rm_mark_tile(kind, origin);

	return ((kind == RM_MARK_BULLET) || (kind == RM_MARK_SHELL)) ?
		RM_MARK_TILES - 2 * RM_MARK_GRAZES + kind * RM_MARK_GRAZES + t % RM_MARK_GRAZES : t;
}

void
rm_mark_uv(int tile, float s, float t, float *uv)
{
	/* half a texel inside the tile, so no filter reads a neighbour */
	const float half = 0.5f, span = (float)RM_MARK_TILE - 2.0f * half;
	const float x = (float)((tile % RM_MARK_COLS) * RM_MARK_TILE) + half + (s * 0.5f + 0.5f) * span;
	const float y = (float)((tile / RM_MARK_COLS) * RM_MARK_TILE) + half + (0.5f - t * 0.5f) * span;

	uv[0] = x / (float)RM_MARK_TEX_W;
	uv[1] = y / (float)RM_MARK_TEX_H;
}

/* a vertex while it is cut: where it is, and where in the mark (-1 to 1 each way) */
typedef struct
{
	float p[3];
	float st[2];
} mark_pt_t;

/* Sutherland and Hodgman's cut of in (n points) by sign * st[axis] <= 1: the points left, in out. It adds one point at most to
   a convex face; one whose sides cross each other can cross the line more often, and one that would not fit in MARK_CUT
   points is refused whole: 0 */
static int
mark_cut(const mark_pt_t *in, int n, int axis, float sign, mark_pt_t *out)
{
	int i, k, c = 0;

	for (i = 0; i < n; i++)
	{
		const mark_pt_t *a = &in[i], *b = &in[(i + 1) % n];
		const float da = sign * a->st[axis] - 1.0f, db = sign * b->st[axis] - 1.0f;

		if (c > MARK_CUT - 2)   /* an edge gives two points at most */
		{
			return 0;
		}

		if (da <= 0.0f)
		{
			out[c++] = *a;
		}

		if (((da < 0.0f) && (db > 0.0f)) || ((da > 0.0f) && (db < 0.0f)))
		{
			const float f = da / (da - db);

			for (k = 0; k < 3; k++)
			{
				out[c].p[k] = a->p[k] + f * (b->p[k] - a->p[k]);
			}

			out[c].st[0] = a->st[0] + f * (b->st[0] - a->st[0]);
			out[c].st[1] = a->st[1] + f * (b->st[1] - a->st[1]);
			out[c].st[axis] = sign;   /* on the edge, to the bit */
			c++;
		}
	}

	return c;
}

/* 1 when no corner of the face lies on the other side of its neighbours' line than the rest, by more than MARK_DENT; either
   way round. A fan of a face with a dent would cover what is not of the face */
static int
mark_convex(const float *poly, int stride, int n, const float *fnormal)
{
	float lo = 0.0f, hi = 0.0f;
	int i, k;

	for (i = 0; i < n; i++)
	{
		const float *a = poly + (size_t)i * (size_t)stride;
		const float *b = poly + (size_t)((i + 1) % n) * (size_t)stride;
		const float *c = poly + (size_t)((i + 2) % n) * (size_t)stride;
		float e[3], f[3], area, len, d;

		for (k = 0; k < 3; k++)
		{
			e[k] = b[k] - a[k];
			f[k] = c[k] - a[k];
		}

		area = (e[1] * f[2] - e[2] * f[1]) * fnormal[0] + (e[2] * f[0] - e[0] * f[2]) * fnormal[1] +
			(e[0] * f[1] - e[1] * f[0]) * fnormal[2];
		len = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
		d = (len > 0.0f) ? area / len : 0.0f;   /* how far b stands off the line from a to c */
		lo = (d < lo) ? d : lo;
		hi = (d > hi) ? d : hi;
	}

	return (lo >= -MARK_DENT) || (hi <= MARK_DENT);
}

int
rm_mark_clip(const rm_mark_hit_t *hit, float angle, const float *poly, int stride, int n, const float *fnormal,
		rm_mark_t *m, int parts)
{
	mark_pt_t a[MARK_CUT], b[MARK_CUT];
	float right[3], up[3], radius, stretch;
	int i, k, c, nv, tile, room;

	if (!hit || !poly || !fnormal || !m || (n < 3) || (n > MARK_POLY) || (stride < 3))
	{
		return 0;
	}

	radius = rm_mark_radius(hit->kind) * hit->scale;

	if (!(radius > 0.0f))
	{
		return 0;
	}

	stretch = rm_mark_slant(hit, &angle);
	rm_mark_basis(hit->normal, angle, right, up);
	tile = (stretch > 1.0f) ? rm_mark_graze_tile(hit->kind, hit->origin) : rm_mark_tile(hit->kind, hit->origin);

	for (i = 0; i < n; i++)
	{
		const float *p = poly + (size_t)i * (size_t)stride;
		float d[3];

		for (k = 0; k < 3; k++)
		{
			a[i].p[k] = p[k];
			d[k] = p[k] - hit->origin[k];
		}

		a[i].st[0] = (d[0] * right[0] + d[1] * right[1] + d[2] * right[2]) / (radius * stretch);
		a[i].st[1] = (d[0] * up[0] + d[1] * up[1] + d[2] * up[2]) / radius;
	}

	c = mark_cut(a, n, 0, 1.0f, b);
	c = (c >= 3) ? mark_cut(b, c, 0, -1.0f, a) : 0;
	c = (c >= 3) ? mark_cut(a, c, 1, 1.0f, b) : 0;
	c = (c >= 3) ? mark_cut(b, c, 1, -1.0f, a) : 0;

	if ((c < 3) || !mark_convex(poly, stride, n, fnormal))
	{
		return 0;
	}

	nv = (c - 2) * 3;

	for (i = 0, room = 0; i < parts; i++)
	{
		if ((m[i].nv < 0) || (m[i].nv > RM_MARK_VERTS))
		{
			return 0;
		}

		room += (RM_MARK_VERTS - m[i].nv) / 3 * 3;
	}

	if (nv > room)
	{
		return 0;
	}

	/* a fan from the first point */
	for (i = 0; i < c - 2; i++)
	{
		const mark_pt_t *tri[3] = { &a[0], &a[i + 1], &a[i + 2] };
		int j;

		while (m->nv > RM_MARK_VERTS - 3)
		{
			m++;   /* there is one with room: it was counted */
		}

		for (k = 0; k < 3; k++)
		{
			m->right[k] = right[k];
			m->up[k] = up[k];
			m->normal[k] = hit->normal[k];
		}

		m->stretch = stretch;

		for (j = 0; j < 3; j++)
		{
			for (k = 0; k < 3; k++)
			{
				m->xyz[m->nv][k] = tri[j]->p[k] + RM_MARK_LIFT * fnormal[k];
			}

			rm_mark_uv(tile, tri[j]->st[0], tri[j]->st[1], m->uv[m->nv]);
			m->wall[m->nv] = (unsigned char)(((hit->wall >= 1) && (hit->wall <= RM_MARK_WALLS)) ? hit->wall : 0);
			m->nv++;
		}
	}

	return nv;
}

void
rm_marks_clear(rm_marks_t *r)
{
	r->first = 0;
	r->count = 0;
}

/* the oldest mark goes, with every entry of it */
static void
mark_drop(rm_marks_t *r)
{
	do
	{
		r->first = (r->first + 1) % RM_MARK_MAX;
		r->count--;
	}
	while (r->count && r->m[r->first].part);
}

int
rm_marks_under(const rm_marks_t *r, const rm_mark_hit_t *hit, float half)
{
	int i, j, n = 0;

	for (i = 0; i < r->count; i++)
	{
		const rm_mark_t *m = &r->m[(r->first + i) % RM_MARK_MAX];
		const float reach = (m->half + half) * RM_MARK_NEAR;
		float way = 0.0f, off = 0.0f, same = 0.0f;

		if (m->part)
		{
			continue;
		}

		for (j = 0; j < 3; j++)
		{
			const float d = hit->origin[j] - m->origin[j];

			way += d * d;
			off += d * m->normal[j];
			same += hit->normal[j] * m->normal[j];
		}

		n += (way < reach * reach) && (fabsf(off) <= 1.5f) && (same > 0.98f);
	}

	return n;
}

void
rm_marks_wear(rm_marks_t *r, const rm_mark_hit_t *hit, float half)
{
	float w = 0.0f;
	int i, j;

	for (i = 0; (i < r->count) && (hit->kind <= RM_MARK_SHELL); i++)
	{
		rm_mark_t *m = &r->m[(r->first + i) % RM_MARK_MAX];
		const float reach = (m->half + half) * RM_MARK_WEAR;
		float way = 0.0f, off = 0.0f, same = 0.0f;

		/* a mark's entries are worn as its first */
		if (!m->part)
		{
			for (j = 0; j < 3; j++)
			{
				const float d = hit->origin[j] - m->origin[j];

				way += d * d;
				off += d * m->normal[j];
				same += hit->normal[j] * m->normal[j];
			}

			w = ((way < reach * reach) && (fabsf(off) <= 1.5f) && (same > 0.98f)) ? 1.0f - sqrtf(way) / reach : 0.0f;
		}

		m->worn += w;
	}
}

float
rm_mark_lighter(int under)
{
	return (under > 0) ? 1.0f : 1.35f;
}

int
rm_marks_add(rm_marks_t *r, const rm_mark_t *m, int parts)
{
	int i, n = 0;

	while (m && (n < parts) && (n < RM_MARK_PARTS) && (m[n].nv >= 3) && (m[n].nv <= RM_MARK_VERTS))
	{
		n++;
	}

	while (r->count > RM_MARK_MAX - n)
	{
		mark_drop(r);
	}

	for (i = 0; i < n; i++)
	{
		rm_mark_t *e = &r->m[(r->first + r->count) % RM_MARK_MAX];

		*e = m[i];
		e->part = i;
		r->count++;
	}

	return n;
}

int
rm_marks_expire(rm_marks_t *r, float now)
{
	if (r->count && !(now >= r->m[(r->first + r->count - 1) % RM_MARK_MAX].time - 1.0f))
	{
		rm_marks_clear(r);
	}

	while (r->count && (now - r->m[r->first].time >= RM_MARK_LIFE))
	{
		mark_drop(r);
	}

	return r->count;
}

float
rm_marks_fade(const rm_marks_t *r, int i, float now)
{
	float age, ft, fc;

	if ((i < 0) || (i >= r->count))
	{
		return 0.0f;
	}

	age = now - r->m[(r->first + i) % RM_MARK_MAX].time;
	ft = (age > 0.0f) ? (RM_MARK_LIFE - age) / RM_MARK_FADE : 1.0f;
	/* its mark's rank from the oldest, and the room left in the ring: what a mark of RM_MARK_PARTS entries would replace
	   shows nothing */
	i -= r->m[(r->first + i) % RM_MARK_MAX].part;
	fc = (float)(i + 1 + (RM_MARK_MAX - r->count) - RM_MARK_PARTS) / (float)(RM_MARK_CROWD - RM_MARK_PARTS);

	if (fc < ft)
	{
		ft = fc;
	}

	return !(ft > 0.0f) ? 0.0f : (ft > 1.0f) ? 1.0f : ft;
}

long
rm_marks_emit(const rm_marks_t *r, float now, const float *eye, rm_mark_vert_t *out, long cap)
{
	long n = 0;
	int i, j;

	if (!out)
	{
		return 0;
	}

	for (i = 0; i < r->count; i++)
	{
		const rm_mark_t *m = &r->m[(r->first + i) % RM_MARK_MAX];
		const float f = rm_marks_fade(r, i, now);
		const float lx = RM_MARK_LIGHT_X, ly = RM_MARK_LIGHT_Y, lz = RM_MARK_LIGHT_Z;
		/* TASK436: the first axis along which Ray traced packs this wall's tilt, in the picture's axes */
		const mtl_detail_v3 axis = mtl_detail_axis(MTL_DETAIL_V3(m->normal[0], m->normal[1], m->normal[2]));
		float turn[2] = { m->right[0] * axis.x + m->right[1] * axis.y + m->right[2] * axis.z,
			m->up[0] * axis.x + m->up[1] * axis.y + m->up[2] * axis.z };
		float glow = 0.0f;

		if (!(turn[0] * turn[0] + turn[1] * turn[1] > 0.25f))
		{
			turn[0] = 1.0f;   /* no normal: any axis */
			turn[1] = 0.0f;
		}

		if (m->kind == RM_MARK_BLASTER)
		{
			glow = 1.0f - (now - m->time) / RM_MARK_GLOW;
			glow = !(glow > 0.0f) ? 0.0f : (glow > 1.0f) ? 1.0f : glow;
		}

		if (!(f > 0.0f) || (m->nv <= 0))
		{
			continue;
		}

		if (m->nv > cap - n)
		{
			break;
		}

		for (j = 0; j < m->nv; j++, n++)
		{
			const int wall = ((m->wall[j] >= 1) && (m->wall[j] <= RM_MARK_WALLS)) ? m->wall[j] : 0;

			out[n].metal[0] = wall ? r->metal[wall - 1][0] : 0.0f;
			out[n].metal[1] = wall ? r->metal[wall - 1][1] : 0.0f;
			out[n].metal[2] = wall ? r->metal[wall - 1][2] : 0.0f;
			out[n].turn[0] = turn[0];
			out[n].turn[1] = turn[1];
			out[n].graze = m->stretch;
			out[n].pos[0] = m->xyz[j][0];
			out[n].pos[1] = m->xyz[j][1];
			out[n].pos[2] = m->xyz[j][2];
			out[n].uv[0] = m->uv[j][0];
			out[n].uv[1] = m->uv[j][1];
			out[n].fade = f;
			/* a mark that is drawn out is as much flatter along its length */
			out[n].light[0] = (lx * m->right[0] + ly * m->right[1] + lz * m->right[2]) / ((m->stretch > 1.0f) ? m->stretch : 1.0f);
			out[n].light[1] = lx * m->up[0] + ly * m->up[1] + lz * m->up[2];
			out[n].glow = glow;
			out[n].lighter = rm_mark_lighter(m->under);
			out[n].dent = (m->kind <= RM_MARK_SHELL) ? fmaxf(powf(RM_MARK_WORN, m->worn), RM_MARK_WORN_MIN) : 0.0f;

			if (eye)
			{
				const float e[3] = { eye[0] - m->xyz[j][0], eye[1] - m->xyz[j][1], eye[2] - m->xyz[j][2] };

				out[n].view[0] = e[0] * m->right[0] + e[1] * m->right[1] + e[2] * m->right[2];
				out[n].view[1] = e[0] * m->up[0] + e[1] * m->up[1] + e[2] * m->up[2];
				out[n].view[2] = e[0] * m->normal[0] + e[1] * m->normal[1] + e[2] * m->normal[2];
			}
			else
			{
				out[n].view[0] = out[n].view[1] = 0.0f;
				out[n].view[2] = 1.0f;
			}
		}
	}

	return n;
}

/* ---- the picture -------------------------------------------------------------------- */

/* 0 to 1 at a point of the integer grid */
static float
mark_grid(int x, int y, unsigned seed)
{
	return (float)(mark_hash(mark_hash((unsigned)x * 0x27d4eb2du ^ seed) ^ (unsigned)y) & 0xffffu) / 65535.0f;
}

/* smooth noise, 0 to 1 */
static float
mark_noise(float x, float y, unsigned seed)
{
	const float fx = floorf(x), fy = floorf(y);
	const int ix = (int)fx, iy = (int)fy;
	float tx = x - fx, ty = y - fy;
	float a, b;

	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);
	a = mark_grid(ix, iy, seed) + tx * (mark_grid(ix + 1, iy, seed) - mark_grid(ix, iy, seed));
	b = mark_grid(ix, iy + 1, seed) + tx * (mark_grid(ix + 1, iy + 1, seed) - mark_grid(ix, iy + 1, seed));
	return a + ty * (b - a);
}

static float
mark_clamp01(float v)
{
	return !(v > 0.0f) ? 0.0f : (v > 1.0f) ? 1.0f : v;
}

/* the colour rgb (0 to 255) with alpha a over c (rgb 0 to 255, alpha 0 to 1), both not premultiplied */
static void
mark_over(float *c, float r, float g, float b, float a)
{
	const float oa = a + c[3] * (1.0f - a);

	if (oa > 0.0f)
	{
		c[0] = (r * a + c[0] * c[3] * (1.0f - a)) / oa;
		c[1] = (g * a + c[1] * c[3] * (1.0f - a)) / oa;
		c[2] = (b * a + c[2] * c[3] * (1.0f - a)) / oa;
	}

	c[3] = oa;
}

/* 0 to 1, the i-th number of seed */
static float
mark_rand(unsigned seed, int i)
{
	return mark_grid(i, 7, seed);
}

#define MARK_CORNERS 12

/* how far the broken outline lies from the middle along the unit direction dx, dy: a polygon of corners corners
   about r0, each nearer or farther by up to rough of it, so the outline is angular and not round */
static float
mark_outline(float dx, float dy, unsigned seed, int corners, float r0, float rough)
{
	const float step = 2.0f * MARK_PI / (float)corners;
	float ang = atan2f(dy, dx), a0 = 0.0f, a1 = 0.0f, r1 = r0, ra = r0, ax, ay, ex, ey, den;
	int i;

	if (ang < 0.0f)
	{
		ang += 2.0f * MARK_PI;
	}

	/* the corner before the direction and the one after it; the last pair goes round */
	for (i = -1; i <= corners; i++)
	{
		const int k = (i + corners) % corners;

		a1 = ((float)i + 0.15f + 0.7f * mark_rand(seed, k)) * step;
		r1 = r0 * (1.0f - rough + 2.0f * rough * mark_rand(seed ^ 0x33u, k));

		if ((i >= 0) && (ang < a1))
		{
			break;
		}

		a0 = a1;
		ra = r1;
	}

	ax = ra * cosf(a0);
	ay = ra * sinf(a0);
	ex = r1 * cosf(a1) - ax;
	ey = r1 * sinf(a1) - ay;
	den = dx * ey - dy * ex;
	return (den > 1.0e-5f) ? (ax * ey - ay * ex) / den : ra;
}

/* a crater at u, v: q the distance over the outline's (below 1 inside the broken dish), core the deep middle
   (0 to 1), crack the cracks that run out of it, chip the loose chips round it */
typedef struct
{
	float q, core, crack, chip;
} mark_crater_t;

static void
mark_crater(float u, float v, unsigned seed, float r0, float rough, int corners, float core_r, int cracks,
		float crack_len, int chips, mark_crater_t *o)
{
	const float d = sqrtf(u * u + v * v);
	const float dx = (d > 0.0f) ? u / d : 1.0f, dy = (d > 0.0f) ? v / d : 0.0f;
	/* the deep middle lies off the dish's middle: a crater is lopsided */
	const float cx = (mark_rand(seed ^ 0x101u, 0) - 0.5f) * 0.5f * r0, cy = (mark_rand(seed ^ 0x101u, 1) - 0.5f) * 0.5f * r0;
	const float dc = sqrtf((u - cx) * (u - cx) + (v - cy) * (v - cy));
	const float cr = core_r * (0.75f + 0.5f * mark_noise(dx * 2.5f + 9.0f, dy * 2.5f + 9.0f, seed ^ 0x202u));
	int j;

	o->q = d / mark_outline(dx, dy, seed, corners, r0, rough);
	o->core = mark_clamp01((cr - dc) / (0.45f * cr));
	o->crack = 0.0f;
	o->chip = 0.0f;

	for (j = 0; j < cracks; j++)
	{
		const float phi = ((float)j + 0.1f + 0.8f * mark_rand(seed ^ 0x303u, j)) * 2.0f * MARK_PI / (float)cracks;
		const float c = cosf(phi), s = sinf(phi);
		const float from = 0.6f * mark_outline(c, s, seed, corners, r0, rough);
		const float to = from / 0.6f + crack_len * (0.25f + 0.75f * mark_rand(seed ^ 0x404u, j));
		const float along = u * c + v * s;

		if ((along > from) && (along < to))
		{
			/* it wanders, and thins towards its end */
			const float off = -u * s + v * c + 0.05f * (mark_noise(along * 9.0f + 3.0f, (float)j * 5.0f, seed ^ 0x505u) - 0.5f);
			const float w = 0.01f + 0.03f * (to - along) / (to - from);

			o->crack = fmaxf(o->crack, mark_clamp01(1.0f - fabsf(off) / w));
		}
	}

	for (j = 0; j < chips; j++)
	{
		const float phi = mark_rand(seed ^ 0x606u, j) * 2.0f * MARK_PI;
		const float dist = fminf(r0 * (1.3f + 0.9f * mark_rand(seed ^ 0x707u, j)), 0.82f);
		const float size = 0.025f + 0.035f * mark_rand(seed ^ 0x808u, j);
		const float turn = mark_rand(seed ^ 0x909u, j) * MARK_PI;
		const float x = u - dist * cosf(phi), y = v - dist * sinf(phi);
		const float lx = x * cosf(turn) + y * sinf(turn), ly = -x * sinf(turn) + y * cosf(turn);

		/* a splinter: longer one way, with straight sides */
		o->chip = fmaxf(o->chip, mark_clamp01((size - (fabsf(lx) + 1.7f * fabsf(ly))) / (0.3f * size)));
	}
}

/*
 * TASK436: a bullet's (shell: a pellet's) dent in armour plate at u, v.
 * A shallow bowl of bare metal whose rim is neither round nor even and
 * whose deepest place is off its middle; a raised lip round it, higher
 * on some sides; a thin burnt edge between the two; paint that flaked off
 * beside it, and a grey splash of the bullet's own metal. No place of it
 * is dark by its colour: c is grey, as bright as bare steel, *h the depth
 * (the lip's height is below 0) and *burnt the burnt edge. A graze (the
 * shot flew along +u) is a groove that starts thin and shallow and ends
 * wide and deep, with the lip piled up ahead of it and the splash thrown
 * on.
 */
static void
mark_dent(unsigned seed, int shell, int graze, float u, float v, float grit, float blot, float *c, float *h, float *burnt)
{
	const float run = mark_clamp01(u + 0.7f);   /* along a graze */
	const float x = graze ? ((u > 0.3f) ? u - 0.3f : (u < -0.7f) ? u + 0.7f : 0.0f) : u - (mark_rand(seed ^ 0x101u, 0) - 0.5f) * 0.16f;
	const float y = graze ? v : v - (mark_rand(seed ^ 0x101u, 1) - 0.5f) * 0.16f;
	const float d = sqrtf(x * x + y * y), dx = (d > 0.0f) ? x / d : 1.0f, dy = (d > 0.0f) ? y / d : 0.0f;
	const float rim = mark_noise(dx * 1.7f + 9.0f, dy * 1.7f + 9.0f, seed ^ 0x202u);
	const float high = mark_clamp01(mark_noise(dx * 2.3f + 4.0f, dy * 2.3f + 4.0f, seed ^ 0x303u) * 2.4f - 0.5f);
	const float ray = mark_clamp01(mark_noise(dx * 6.0f + 16.0f, dy * 6.0f + 16.0f, seed) * 3.0f - 1.6f);
	const float r = graze ? (0.08f + 0.17f * run) * (0.85f + 0.3f * mark_noise(u * 3.0f + 7.0f, 1.5f, seed ^ 0x202u)) :
		(shell ? 0.36f : 0.4f) * (0.78f + 0.44f * rim);
	const float deep = (shell ? 0.3f : 0.34f) * (graze ? 0.25f + 0.75f * run * run : 1.0f);
	const float lip = graze ? 0.3f + 1.1f * mark_clamp01(dx) : high, ahead = graze ? mark_clamp01(dx * 1.5f) : 1.0f;
	const float q = d / r, out = (q > 1.0f) ? mark_clamp01(1.0f - (q - 1.0f) / 1.5f) : 0.0f;
	const float g = 255.0f * (0.34f + 0.08f * grit);
	/* bare metal and splash end before the tile's outer eighth, which the fragment does not show (mtl_mark_inside) */
	const float in = mark_clamp01((0.74f - sqrtf(u * u + v * v)) * 8.0f);

	c[0] = c[1] = c[2] = 100.0f;   /* what no layer covers is grey too, so that a coarser level has no dark border */
	/* the splash in rays; the paint gone as far as it flaked, farther on some sides; the bowl and the lip's inside */
	mark_over(c, 106.0f, 106.0f, 108.0f, 0.75f * out * ray * ahead * in);
	mark_over(c, g, g, g + 2.0f, 0.97f * mark_clamp01((1.15f + 0.9f * blot * ahead - q) / 0.2f) * ((q > 1.0f) ? in : 1.0f));
	*h = (q < 1.0f) ? deep * (1.0f - q * q) * (0.96f + 0.08f * grit) :
		(q < 1.6f) ? -0.13f * lip * (q - 1.0f) * (1.6f - q) / 0.09f : 0.0f;
	*burnt = mark_clamp01(1.0f - fabsf(q - 1.05f) / 0.13f) * (0.4f + 0.6f * (1.0f - high)) * (graze ? 0.3f + 0.7f * run : 1.0f);
}

/* one texel of a tile at u, v (-1 to 1): its colour and alpha in c, its depth (0 to 1; a dent's lip is below 0) and
   how much a burn glows or a dent's edge is burnt */
static void
mark_texel(int tile, float u, float v, float *c, float *depth, float *glow)
{
	const int graze = (tile >= RM_MARK_TILES - 2 * RM_MARK_GRAZES);
	const int kind = graze ? (tile - (RM_MARK_TILES - 2 * RM_MARK_GRAZES)) / RM_MARK_GRAZES :
		(tile < 2 * RM_MARK_VARIANTS) ? tile / RM_MARK_VARIANTS : tile - 2 * RM_MARK_VARIANTS + 2;
	const int var = (tile < 2 * RM_MARK_VARIANTS) ? tile % RM_MARK_VARIANTS : 0;
	const float d = sqrtf(u * u + v * v);
	const float dx = (d > 0.0f) ? u / d : 1.0f, dy = (d > 0.0f) ? v / d : 0.0f;
	const unsigned seed = 0x51ed270bu + (unsigned)tile * 977u;
	/* by the direction alone (rays), and by the place (blotches) */
	const float ray = mark_noise(dx * 5.0f + 16.0f, dy * 5.0f + 16.0f, seed);
	const float fine = mark_noise(dx * 11.0f + 40.0f, dy * 11.0f + 40.0f, seed ^ 0x77u);
	const float blot = mark_noise(u * 4.0f + 8.0f, v * 4.0f + 8.0f, seed ^ 0x1234u);
	const float grit = mark_noise(u * 13.0f + 30.0f, v * 13.0f + 30.0f, seed ^ 0x9876u);
	const float facet = mark_noise(u * 7.0f + 5.0f, v * 7.0f + 5.0f, seed ^ 0x4444u);
	mark_crater_t k;
	float a, h = 0.0f, dish, edge, slag, lip;

	c[0] = c[1] = c[2] = c[3] = 0.0f;
	*glow = 0.0f;

	switch (kind)
	{
		case RM_MARK_BULLET:
		case RM_MARK_SHELL:
			mark_dent(seed + (unsigned)var, kind == RM_MARK_SHELL, graze, u, v, grit, blot, c, &h, glow);
			break;
		case RM_MARK_BLASTER:
			mark_crater(u, v, seed, 0.4f, 0.3f, 11, 0.13f, 0, 0.0f, 0, &k);
			/* the metal ran: the burn's border is wavy, and ridges of slag stand in it round the small, deep middle */
			k.q += 0.5f * (facet - 0.5f) + 0.25f * (grit - 0.5f);
			dish = mark_clamp01((1.0f - k.q) * 2.5f);
			slag = mark_clamp01(1.0f - fabsf(mark_noise(u * 9.0f + 12.0f, v * 9.0f + 12.0f, seed ^ 0x2323u) - 0.5f) / 0.13f) * dish;
			/* an uneven scorch that ends in long rays, the brown of heated metal, the burn, its bright, broken lip, the slag */
			a = mark_clamp01(1.0f - d / (0.45f + 0.55f * ray));
			mark_over(c, 30.0f, 20.0f, 12.0f, 0.8f * powf(a, 1.2f) * (0.25f + 0.75f * mark_clamp01(grit * 1.6f - 0.2f)));
			a = mark_clamp01(1.0f - fabsf(k.q - 1.35f) / 0.3f);
			mark_over(c, 122.0f, 74.0f, 34.0f, 0.4f * a * (0.3f + 0.7f * blot));
			mark_over(c, 40.0f, 27.0f, 18.0f, 0.85f * mark_clamp01((1.0f - k.q) * 4.0f) * (0.6f + 0.4f * blot));
			lip = mark_clamp01(1.0f - fabsf(k.q - 0.95f) / 0.16f) * mark_clamp01(fine * 2.2f - 0.6f);
			mark_over(c, 158.0f, 134.0f, 108.0f, 0.7f * lip);
			mark_over(c, 118.0f, 88.0f, 62.0f, 0.6f * slag);
			mark_over(c, 9.0f, 6.0f, 4.0f, 0.95f * k.core);
			h = 0.42f * dish * (0.6f + 0.4f * facet) * (1.0f - 0.7f * slag);
			h += (0.85f - h) * k.core;
			a = mark_clamp01(1.0f - d / 0.42f);
			*glow = a * sqrtf(a);
			break;
		case RM_MARK_RAIL:
			mark_crater(u, v, seed, 0.36f, 0.08f, 10, 0.2f, 0, 0.0f, 3, &k);
			/* faint soot, a blued ring, a clean round hole */
			a = mark_clamp01(1.0f - d / 0.88f);
			mark_over(c, 30.0f, 32.0f, 38.0f, 0.3f * a * (0.6f + 0.4f * blot));
			a = mark_clamp01(1.0f - fabsf(d - 0.5f) / 0.07f);
			mark_over(c, 52.0f, 64.0f, 86.0f, 0.55f * a * (0.7f + 0.3f * fine));
			mark_over(c, 120.0f, 126.0f, 138.0f, 0.6f * mark_clamp01((1.0f - k.q) * 6.0f));
			mark_over(c, 150.0f, 150.0f, 156.0f, 0.7f * k.chip);
			mark_over(c, 6.0f, 6.0f, 9.0f, 0.97f * k.core);
			h = fmaxf(0.15f * k.chip, 0.22f * mark_clamp01((1.0f - k.q) * 3.0f));
			h += (1.0f - h) * k.core;
			break;
		default:
		{
			const int rocket = (kind == RM_MARK_ROCKET);
			/* soot in patches, not one even disc */
			const float patch = mark_clamp01((0.6f * mark_noise(u * 6.0f + 2.0f, v * 6.0f + 2.0f, seed ^ 0x6161u) +
						0.4f * mark_noise(u * 15.0f + 4.0f, v * 15.0f + 4.0f, seed ^ 0x7171u) - 0.22f) * 2.6f);
			const float stone = 0.75f + 0.25f * grit;

			mark_crater(u, v, seed, rocket ? 0.25f : 0.2f, 0.32f, rocket ? 8 : 7, rocket ? 0.09f : 0.07f, rocket ? 7 : 5,
					rocket ? 0.42f : 0.3f, 8, &k);
			/* the edge of the broken stone is ragged, not straight from corner to corner */
			k.q += 0.7f * (facet - 0.5f) + 0.4f * (grit - 0.5f);
			dish = mark_clamp01((1.0f - k.q) * 3.0f);

			if (rocket)
			{
				/* black soot that ends in long rays */
				a = mark_clamp01(1.0f - d / (0.5f + 0.42f * ray + 0.06f * fine));
				mark_over(c, 15.0f, 13.0f, 11.0f, 0.92f * powf(a, 1.2f) * (0.3f + 0.7f * patch));
			}
			else
			{
				/* a grenade: a browner, blotched burn with pits */
				a = mark_clamp01(1.0f - d / (0.52f + 0.4f * blot));
				mark_over(c, 34.0f, 25.0f, 16.0f, 0.85f * a * (0.3f + 0.7f * patch) * (0.75f + 0.25f * ray));
				mark_over(c, 10.0f, 8.0f, 6.0f, (grit > 0.62f) ? 0.7f * a * mark_clamp01((grit - 0.62f) * 8.0f) : 0.0f);
			}

			/* the shallow, cracked crater in the middle, of broken, sooted stone */
			mark_over(c, 20.0f, 18.0f, 16.0f, 0.9f * k.crack);
			mark_over(c, 118.0f * stone, 110.0f * stone, 98.0f * stone, 0.75f * k.chip);
			/* soot lies in its hollows, so it is no even patch */
			a = stone * (0.35f + 0.9f * facet * (0.5f + 0.5f * patch));
			mark_over(c, 112.0f * a, 104.0f * a, 92.0f * a, 0.9f * mark_clamp01((1.0f - k.q) * 4.0f));
			mark_over(c, 14.0f, 12.0f, 11.0f, 0.9f * k.core);
			h = fmaxf(0.3f * k.crack, 0.15f * k.chip);
			h = fmaxf(h, 0.45f * dish * (0.6f + 0.4f * facet));
			h += (0.9f - h) * k.core;
			break;
		}
	}

	/* nothing reaches the tile's edge */
	edge = mark_clamp01((1.0f - d) * 8.0f);
	c[3] *= edge;
	*depth = ((h < 1.0f) ? h : 1.0f) * edge;
	*glow *= edge;
}

static unsigned char
mark_byte(float v)
{
	return (unsigned char)(mark_clamp01(v) * 255.0f + 0.5f);
}

void
rm_mark_texture(unsigned char *rgba)
{
	static float depth[RM_MARK_TILE * RM_MARK_TILE], glow[RM_MARK_TILE * RM_MARK_TILE];
	int tile, x, y, k;

	memset(rgba, 0, (size_t)RM_MARK_TEX_W * RM_MARK_TEX_H * 4);

	for (tile = 0; tile < RM_MARK_TILES; tile++)
	{
		const int ox = (tile % RM_MARK_COLS) * RM_MARK_TILE, oy = (tile / RM_MARK_COLS) * RM_MARK_TILE;

		memset(depth, 0, sizeof(depth));
		memset(glow, 0, sizeof(glow));

		for (y = 1; y < RM_MARK_TILE - 1; y++)
		{
			for (x = 1; x < RM_MARK_TILE - 1; x++)
			{
				unsigned char *px = rgba + ((size_t)(oy + y) * RM_MARK_TEX_W + (size_t)(ox + x)) * 4;
				float c[4];

				mark_texel(tile, ((float)x + 0.5f) / (float)RM_MARK_TILE * 2.0f - 1.0f,
						((float)y + 0.5f) / (float)RM_MARK_TILE * 2.0f - 1.0f, c, &depth[y * RM_MARK_TILE + x],
						&glow[y * RM_MARK_TILE + x]);

				for (k = 0; k < 3; k++)
				{
					px[k] = mark_byte(c[k] / 255.0f);
				}

				px[3] = mark_byte(c[3]);
			}
		}

		/* the relief, RM_MARK_TEX_H / 2 below: level along the tile's edge, as a tile that is not used */
		for (y = 0; y < RM_MARK_TILE; y++)
		{
			for (x = 0; x < RM_MARK_TILE; x++)
			{
				unsigned char *px = rgba + ((size_t)(RM_MARK_TEX_H / 2 + oy + y) * RM_MARK_TEX_W + (size_t)(ox + x)) * 4;
				const int in = (x > 0) && (y > 0) && (x < RM_MARK_TILE - 1) && (y < RM_MARK_TILE - 1);
				const float *h = &depth[y * RM_MARK_TILE + x];

				/* along s the texels go right, along t they go up, the rows down */
				px[0] = mark_byte(0.5f + (in ? h[1] - h[-1] : 0.0f));
				px[1] = mark_byte(0.5f + (in ? h[-RM_MARK_TILE] - h[RM_MARK_TILE] : 0.0f));
				px[2] = mark_byte(h[0]);
				px[3] = mark_byte(glow[y * RM_MARK_TILE + x]);
			}
		}
	}

	/* an unused tile is level too */
	for (y = RM_MARK_TEX_H / 2; y < RM_MARK_TEX_H; y++)
	{
		for (x = 0; x < RM_MARK_TEX_W; x++)
		{
			unsigned char *px = rgba + ((size_t)y * RM_MARK_TEX_W + (size_t)x) * 4;

			if ((y - RM_MARK_TEX_H / 2) / RM_MARK_TILE * RM_MARK_COLS + x / RM_MARK_TILE >= RM_MARK_TILES)
			{
				px[0] = px[1] = 128;
			}
		}
	}
}
