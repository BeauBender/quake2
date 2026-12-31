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

#define MARK_PI 3.14159265358979f
#define MARK_FACE_COS 0.98f     /* a face within about 11 degrees of the hit's normal */
#define MARK_FACE_DIST 1.5f     /* and no farther from the hit */
#define MARK_POLY 64            /* the most vertices of a face */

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
	float v[RM_MARK_ARGS], len;
	int i;

	if ((argc != RM_MARK_ARGS) || !argv || !hit)
	{
		return 0;
	}

	for (i = 0; i < RM_MARK_ARGS; i++)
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
	*hit = h;
	return 1;
}

float
rm_mark_radius(int kind)
{
	static const float radius[RM_MARK_KINDS] = { 3.0f, 2.25f, 6.0f, 5.0f, 44.0f, 52.0f };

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

int
rm_mark_face_ok(const rm_mark_hit_t *hit, const float *fnormal, float fdist)
{
	const float facing = hit->normal[0] * fnormal[0] + hit->normal[1] * fnormal[1] + hit->normal[2] * fnormal[2];
	const float off = hit->origin[0] * fnormal[0] + hit->origin[1] * fnormal[1] + hit->origin[2] * fnormal[2] - fdist;

	return (facing >= MARK_FACE_COS) && (fabsf(off) <= MARK_FACE_DIST);
}

void
rm_mark_uv(int kind, float s, float t, float *uv)
{
	/* half a texel inside the tile, so no filter reads a neighbour */
	const float half = 0.5f, span = (float)RM_MARK_TILE - 2.0f * half;
	const float x = (float)((kind % RM_MARK_COLS) * RM_MARK_TILE) + half + (s * 0.5f + 0.5f) * span;
	const float y = (float)((kind / RM_MARK_COLS) * RM_MARK_TILE) + half + (0.5f - t * 0.5f) * span;

	uv[0] = x / (float)RM_MARK_TEX_W;
	uv[1] = y / (float)RM_MARK_TEX_H;
}

/* a vertex while it is cut: where it is, and where in the mark (-1 to 1 each way) */
typedef struct
{
	float p[3];
	float st[2];
} mark_pt_t;

/* Sutherland and Hodgman's cut of the convex in (n points) by sign * st[axis] <= 1: the points left, in out */
static int
mark_cut(const mark_pt_t *in, int n, int axis, float sign, mark_pt_t *out)
{
	int i, k, c = 0;

	for (i = 0; i < n; i++)
	{
		const mark_pt_t *a = &in[i], *b = &in[(i + 1) % n];
		const float da = sign * a->st[axis] - 1.0f, db = sign * b->st[axis] - 1.0f;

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

int
rm_mark_clip(const rm_mark_hit_t *hit, float angle, const float *poly, int stride, int n, const float *fnormal,
		rm_mark_t *m)
{
	mark_pt_t a[MARK_POLY + 8], b[MARK_POLY + 8];
	float right[3], up[3], radius;
	int i, k, c, nv;

	if (!hit || !poly || !fnormal || !m || (n < 3) || (n > MARK_POLY) || (stride < 3))
	{
		return 0;
	}

	radius = rm_mark_radius(hit->kind) * hit->scale;

	if (!(radius > 0.0f))
	{
		return 0;
	}

	rm_mark_basis(hit->normal, angle, right, up);

	for (i = 0; i < n; i++)
	{
		const float *p = poly + (size_t)i * (size_t)stride;
		float d[3];

		for (k = 0; k < 3; k++)
		{
			a[i].p[k] = p[k];
			d[k] = p[k] - hit->origin[k];
		}

		a[i].st[0] = (d[0] * right[0] + d[1] * right[1] + d[2] * right[2]) / radius;
		a[i].st[1] = (d[0] * up[0] + d[1] * up[1] + d[2] * up[2]) / radius;
	}

	c = mark_cut(a, n, 0, 1.0f, b);
	c = (c >= 3) ? mark_cut(b, c, 0, -1.0f, a) : 0;
	c = (c >= 3) ? mark_cut(a, c, 1, 1.0f, b) : 0;
	c = (c >= 3) ? mark_cut(b, c, 1, -1.0f, a) : 0;

	if (c < 3)
	{
		return 0;
	}

	nv = (c - 2) * 3;

	if ((m->nv < 0) || (nv > RM_MARK_VERTS - m->nv))
	{
		return 0;
	}

	/* a fan from the first point */
	for (i = 0; i < c - 2; i++)
	{
		const mark_pt_t *tri[3] = { &a[0], &a[i + 1], &a[i + 2] };
		int j;

		for (j = 0; j < 3; j++)
		{
			for (k = 0; k < 3; k++)
			{
				m->xyz[m->nv][k] = tri[j]->p[k] + RM_MARK_LIFT * fnormal[k];
			}

			rm_mark_uv(hit->kind, tri[j]->st[0], tri[j]->st[1], m->uv[m->nv]);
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

int
rm_marks_add(rm_marks_t *r, const rm_mark_t *m)
{
	if (!m || (m->nv < 3) || (m->nv > RM_MARK_VERTS))
	{
		return 0;
	}

	if (r->count >= RM_MARK_MAX)
	{
		r->m[r->first] = *m;
		r->first = (r->first + 1) % RM_MARK_MAX;
		r->count = RM_MARK_MAX;
		return 1;
	}

	r->m[(r->first + r->count) % RM_MARK_MAX] = *m;
	r->count++;
	return 1;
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
		r->first = (r->first + 1) % RM_MARK_MAX;
		r->count--;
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
	/* its rank from the oldest, and the room left in the ring: the next mark's slot shows nothing */
	fc = (float)(i + 1 + (RM_MARK_MAX - r->count)) / (float)RM_MARK_CROWD;

	if (fc < ft)
	{
		ft = fc;
	}

	return !(ft > 0.0f) ? 0.0f : (ft > 1.0f) ? 1.0f : ft;
}

long
rm_marks_emit(const rm_marks_t *r, float now, rm_mark_vert_t *out, long cap)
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
			out[n].pos[0] = m->xyz[j][0];
			out[n].pos[1] = m->xyz[j][1];
			out[n].pos[2] = m->xyz[j][2];
			out[n].pos[3] = 1.0f;
			out[n].uv[0] = m->uv[j][0];
			out[n].uv[1] = m->uv[j][1];
			out[n].fade = f;
			out[n].pad = 0.0f;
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

/* one texel of kind's tile at u, v (-1 to 1): d its distance from the middle */
static void
mark_texel(int kind, float u, float v, float *c)
{
	const float d = sqrtf(u * u + v * v);
	const float dx = (d > 0.0f) ? u / d : 1.0f, dy = (d > 0.0f) ? v / d : 0.0f;
	const unsigned seed = 0x51ed270bu + (unsigned)kind * 977u;
	/* by the direction alone (rays), and by the place (blotches) */
	const float ray = mark_noise(dx * 5.0f + 16.0f, dy * 5.0f + 16.0f, seed);
	const float fine = mark_noise(dx * 11.0f + 40.0f, dy * 11.0f + 40.0f, seed ^ 0x77u);
	const float blot = mark_noise(u * 4.0f + 8.0f, v * 4.0f + 8.0f, seed ^ 0x1234u);
	const float grit = mark_noise(u * 13.0f + 30.0f, v * 13.0f + 30.0f, seed ^ 0x9876u);
	float hole, a;

	c[0] = c[1] = c[2] = c[3] = 0.0f;

	switch (kind)
	{
		case RM_MARK_BULLET:
		case RM_MARK_SHELL:
		{
			const int shell = (kind == RM_MARK_SHELL);
			const float soot = shell ? 0.3f : 0.5f, rim = shell ? 0.14f : 0.22f;

			/* soot round it, the chipped rim, the hole */
			hole = (shell ? 0.15f : 0.2f) + 0.07f * (ray - 0.5f);
			a = mark_clamp01(1.0f - d / (shell ? 0.7f : 0.92f));
			mark_over(c, 22.0f, 20.0f, 18.0f, soot * a * a * (0.55f + 0.45f * blot));
			a = mark_clamp01(1.0f - (d - hole) / (rim * (0.6f + 0.8f * fine)));
			mark_over(c, 104.0f, 98.0f, 88.0f, (d >= hole) ? 0.6f * a * (0.5f + 0.5f * grit) : 0.0f);
			mark_over(c, 9.0f, 8.0f, 8.0f, 0.96f * mark_clamp01((hole - d) * 14.0f + 0.5f));
			break;
		}
		case RM_MARK_BLASTER:
			/* a burn that ends in rays, a faint ring of heat, the charred middle */
			a = mark_clamp01(1.0f - d / (0.62f + 0.32f * ray));
			mark_over(c, 46.0f, 24.0f, 9.0f, 0.8f * powf(a, 1.4f) * (0.6f + 0.4f * grit));
			a = mark_clamp01(1.0f - fabsf(d - 0.58f) / 0.09f);
			mark_over(c, 78.0f, 40.0f, 12.0f, 0.22f * a * (0.4f + 0.6f * fine));
			mark_over(c, 20.0f, 11.0f, 5.0f, 0.92f * mark_clamp01((0.17f + 0.05f * (fine - 0.5f) - d) * 9.0f + 0.5f));
			break;
		case RM_MARK_RAIL:
			/* faint soot, a blued ring, a clean round hole */
			a = mark_clamp01(1.0f - d / 0.88f);
			mark_over(c, 30.0f, 32.0f, 38.0f, 0.3f * a * (0.6f + 0.4f * blot));
			a = mark_clamp01(1.0f - fabsf(d - 0.5f) / 0.07f);
			mark_over(c, 52.0f, 64.0f, 86.0f, 0.55f * a * (0.7f + 0.3f * fine));
			mark_over(c, 6.0f, 6.0f, 9.0f, 0.97f * mark_clamp01((0.2f - d) * 16.0f + 0.5f));
			break;
		case RM_MARK_ROCKET:
			/* black soot that ends in long rays */
			a = mark_clamp01(1.0f - d / (0.5f + 0.42f * ray + 0.06f * fine));
			mark_over(c, 15.0f, 13.0f, 11.0f, 0.9f * powf(a, 1.3f) * (0.72f + 0.28f * blot));
			a = mark_clamp01(1.0f - d / 0.24f);
			mark_over(c, 6.0f, 5.0f, 5.0f, 0.5f * a);
			break;
		default:
			/* a grenade: a browner, blotched burn with pits */
			a = mark_clamp01(1.0f - d / (0.52f + 0.4f * blot));
			mark_over(c, 34.0f, 25.0f, 16.0f, 0.8f * a * (0.75f + 0.25f * ray));
			mark_over(c, 10.0f, 8.0f, 6.0f, (grit > 0.62f) ? 0.7f * a * mark_clamp01((grit - 0.62f) * 8.0f) : 0.0f);
			break;
	}

	/* nothing reaches the tile's edge */
	c[3] *= mark_clamp01((1.0f - d) * 8.0f);
}

void
rm_mark_texture(unsigned char *rgba)
{
	int kind, x, y, k;

	memset(rgba, 0, (size_t)RM_MARK_TEX_W * RM_MARK_TEX_H * 4);

	for (kind = 0; kind < RM_MARK_KINDS; kind++)
	{
		const int ox = (kind % RM_MARK_COLS) * RM_MARK_TILE, oy = (kind / RM_MARK_COLS) * RM_MARK_TILE;

		for (y = 1; y < RM_MARK_TILE - 1; y++)
		{
			for (x = 1; x < RM_MARK_TILE - 1; x++)
			{
				unsigned char *px = rgba + ((size_t)(oy + y) * RM_MARK_TEX_W + (size_t)(ox + x)) * 4;
				float c[4];

				mark_texel(kind, ((float)x + 0.5f) / (float)RM_MARK_TILE * 2.0f - 1.0f,
						((float)y + 0.5f) / (float)RM_MARK_TILE * 2.0f - 1.0f, c);

				for (k = 0; k < 3; k++)
				{
					px[k] = (unsigned char)(mark_clamp01(c[k] / 255.0f) * 255.0f + 0.5f);
				}

				px[3] = (unsigned char)(mark_clamp01(c[3]) * 255.0f + 0.5f);
			}
		}
	}
}
