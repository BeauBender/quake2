/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * The light that the game's screens give the room before them (TASK455),
 * the pure part: header/rm_screenlight.h says what each function does. The
 * C library alone.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#include "header/rm_detail.h"
#include "header/rm_screenlight.h"

/* how often a picture can repeat along a face, and the smallest part of a pane that gives light, in square units */
#define SL_REPEATS 32
#define SL_LEAST 8.0f

/*
 * A pane's two kinds of light, both points before the glass with qrad3's
 * linear falloff (mtl_rtdir_scale). A surface's true light, one over the
 * square of the distance, was tried: it burnt a spot into whatever wall
 * stood beside the glass and did not reach the floor. A pane is cut in
 * parts of at most part units a side, no more than SL_PARTS a side, each
 * with its light front units before its middle; nothing of it is reach
 * units away. bright is how bright it is at no distance beside a display of
 * the brightness 1, for a part as large as SL_SIZE a side; a larger one is
 * brighter as its side, since what is near a large pane sees only a part of it.
 */
typedef struct
{
	float part, front, reach, bright;
} sl_kind_t;

static const sl_kind_t kinds[RM_SCREENLIGHT_KINDS] = {
	{ 32.0f, 6.0f, 44.0f, 4.0f },     /* for the frame round the glass */
	{ 96.0f, 12.0f, 104.0f, 2.3f },   /* for the floor and who stands there */
};

#define SL_PARTS 3
#define SL_SIZE 30.0f

int
rm_screenlight_glow(int row, const unsigned char *texels, const unsigned *palette, float *out)
{
	const rm_screen_t *s = rm_screen(row);
	double sum[3] = { 0.0, 0.0, 0.0 };
	long n = 0;
	int i, x, y, k;

	out[0] = out[1] = out[2] = 0.0f;

	if (!s || !texels || !palette)
	{
		return 0;
	}

	for (i = 0; (i < s->nrects) && (i < RM_SCREEN_RECTS); i++)
	{
		const rm_screen_rect_t *r = &s->rects[i];

		for (y = (r->y0 > 0) ? r->y0 : 0; (y < r->y1) && (y < s->h); y++)
		{
			for (x = (r->x0 > 0) ? r->x0 : 0; (x < r->x1) && (x < s->w); x++)
			{
				const unsigned char *c = (const unsigned char *)&palette[texels[y * s->w + x]];
				float v[3], m, lit;
				mtl_rgba_t t;

				/* as it is uploaded: gl1_intensity 2, held at white */
				for (k = 0; k < 3; k++)
				{
					v[k] = (c[k] < 128) ? (float)c[k] * 2.0f / 255.0f : 1.0f;
				}

				t.r = v[0];
				t.g = v[1];
				t.b = v[2];
				t.a = 1.0f;
				m = (t.r > t.g) ? ((t.r > t.b) ? t.r : t.b) : ((t.g > t.b) ? t.g : t.b);
				lit = mtl_gb_screen_lit(m);
				t = mtl_gb_screen(t);
				sum[0] += t.r * lit;
				sum[1] += t.g * lit;
				sum[2] += t.b * lit;
				n++;
			}
		}
	}

	for (k = 0; n && (k < 3); k++)
	{
		out[k] = (float)(sum[k] / (double)n);
	}

	return (out[0] > 0.0f) || (out[1] > 0.0f) || (out[2] > 0.0f);
}

/* a corner of a face and where the picture is there, in texels */
typedef struct
{
	float v[5];
} sl_point_t;

/* a cut by a line adds one corner at most */
#define SL_POINTS (RM_RTDIR_EMIT_MAXPTS + 4)

/* what of the polygon in[n] has its value axis (3 or 4) on the side of at that sign says (1 above, -1 below), into out */
static int
sl_cut(const sl_point_t *in, int n, int axis, float at, float sign, sl_point_t *out)
{
	int i, k, m = 0;

	for (i = 0; i < n; i++)
	{
		const sl_point_t *a = &in[i], *b = &in[(i + 1) % n];
		const float da = (a->v[axis] - at) * sign, db = (b->v[axis] - at) * sign;

		if ((da >= 0.0f) && (m < SL_POINTS))
		{
			out[m++] = *a;
		}

		if (((da >= 0.0f) != (db >= 0.0f)) && (m < SL_POINTS))
		{
			for (k = 0; k < 5; k++)
			{
				out[m].v[k] = a->v[k] + (b->v[k] - a->v[k]) * (da / (da - db));
			}

			m++;
		}
	}

	return m;
}

/* the area of a polygon and its middle */
static float
sl_area(const sl_point_t *p, int n, float *mid)
{
	double sum = 0.0, c[3] = { 0.0, 0.0, 0.0 };
	int i, k;

	for (i = 1; i + 1 < n; i++)
	{
		double a[3], b[3], x[3], area;

		for (k = 0; k < 3; k++)
		{
			a[k] = (double)p[i].v[k] - p[0].v[k];
			b[k] = (double)p[i + 1].v[k] - p[0].v[k];
		}

		x[0] = a[1] * b[2] - a[2] * b[1];
		x[1] = a[2] * b[0] - a[0] * b[2];
		x[2] = a[0] * b[1] - a[1] * b[0];
		area = 0.5 * sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
		sum += area;

		for (k = 0; k < 3; k++)
		{
			c[k] += area * ((double)p[0].v[k] + p[i].v[k] + p[i + 1].v[k]) / 3.0;
		}
	}

	for (k = 0; k < 3; k++)
	{
		mid[k] = (sum > 0.0) ? (float)(c[k] / sum) : 0.0f;
	}

	return (float)sum;
}

/* into how many parts of at most part units a side of len units is cut */
static int
sl_parts(float len, float part)
{
	int n;

	for (n = 1; (n < SL_PARTS) && (len > part * (float)n); n++)
	{
	}

	return n;
}

/* the light of kind before a part whose middle is mid, on a face of the unit normal n; side is how large the part is, as the side of a square */
static void
sl_light(const sl_kind_t *kind, const float *mid, const float *n, float side, int style, rm_rtdir_light_t *out)
{
	int k;

	memset(out, 0, sizeof(*out));

	for (k = 0; k < 3; k++)
	{
		out->pos[k] = mid[k] + n[k] * kind->front;
		out->color[k] = 255.0f * kind->bright / kind->reach * side / SL_SIZE;   /* mtl_rtdir_scale is reach at no distance, in bytes of light */
	}

	out->pos[3] = kind->reach;
	out->color[3] = (float)style;
	out->spot[3] = MTL_RTDIR_NOSPOT;
}

long
rm_screenlight_face(const rm_rtdir_face_t *f, const float vecs[2][4], int row, int style, rm_rtdir_light_t *out, long cap)
{
	const rm_screen_t *s = rm_screen(row);
	sl_point_t face[SL_POINTS], a[SL_POINTS], b[SL_POINTS];
	float lo[2] = { 0.0f, 0.0f }, hi[2] = { 0.0f, 0.0f }, unit[2], size[2];
	int first[2], last[2], i, j, k, x, y;
	long n = 0;

	if (!s || !f || !f->pts || !vecs || !out || (f->n < 3) || (f->n > RM_RTDIR_EMIT_MAXPTS))
	{
		return 0;
	}

	size[0] = (float)s->w;
	size[1] = (float)s->h;

	for (k = 0; k < 2; k++)
	{
		const float len = sqrtf(vecs[k][0] * vecs[k][0] + vecs[k][1] * vecs[k][1] + vecs[k][2] * vecs[k][2]);

		if (!(len > 0.0001f) || !isfinite(len) || !isfinite(vecs[k][3]))
		{
			return 0;
		}

		unit[k] = 1.0f / len;   /* a texel in units */
	}

	for (i = 0; i < f->n; i++)
	{
		const float *p = &f->pts[i * f->stride];

		for (k = 0; k < 3; k++)
		{
			face[i].v[k] = p[k];
		}

		for (k = 0; k < 2; k++)
		{
			const float at = p[0] * vecs[k][0] + p[1] * vecs[k][1] + p[2] * vecs[k][2] + vecs[k][3];

			if (!isfinite(at))
			{
				return 0;
			}

			face[i].v[3 + k] = at;
			lo[k] = (!i || (at < lo[k])) ? at : lo[k];
			hi[k] = (!i || (at > hi[k])) ? at : hi[k];
		}
	}

	for (k = 0; k < 2; k++)
	{
		if (!(hi[k] - lo[k] <= size[k] * SL_REPEATS) || !(fabsf(lo[k]) < 1.0e6f))
		{
			return 0;
		}

		first[k] = (int)floorf(lo[k] / size[k]);
		last[k] = (int)floorf(hi[k] / size[k]);
	}

	for (j = first[1]; j <= last[1]; j++)
	{
		for (i = first[0]; i <= last[0]; i++)
		{
			for (k = 0; k < RM_SCREENLIGHT_KINDS * s->nrects; k++)
			{
				const rm_screen_rect_t *r = &s->rects[k / RM_SCREENLIGHT_KINDS];
				const sl_kind_t *kind = &kinds[k % RM_SCREENLIGHT_KINDS];
				const float w = (float)(r->x1 - r->x0), h = (float)(r->y1 - r->y0);
				const int u = sl_parts(w * unit[0], kind->part), v = sl_parts(h * unit[1], kind->part);
				const float x0 = (float)i * size[0] + (float)r->x0, y0 = (float)j * size[1] + (float)r->y0;
				const float whole = w * unit[0] / (float)u * (h * unit[1] / (float)v);

				for (y = 0; y < v; y++)
				{
					for (x = 0; x < u; x++)
					{
						float mid[3], area;
						int m;

						m = sl_cut(face, f->n, 3, x0 + w * (float)x / (float)u, 1.0f, a);
						m = sl_cut(a, m, 3, x0 + w * (float)(x + 1) / (float)u, -1.0f, b);
						m = sl_cut(b, m, 4, y0 + h * (float)y / (float)v, 1.0f, a);
						m = sl_cut(a, m, 4, y0 + h * (float)(y + 1) / (float)v, -1.0f, b);
						area = (m >= 3) ? sl_area(b, m, mid) : 0.0f;

						if (!(area >= SL_LEAST) || !isfinite(area))
						{
							continue;
						}

						if (n >= cap)
						{
							return n;
						}

						sl_light(kind, mid, f->normal, area / sqrtf(whole), style, &out[n++]);
					}
				}
			}
		}
	}

	return n;
}

int
rm_screenlight_style(const rm_rtdir_light_t *l, long n, int below)
{
	int s;
	long i;

	for (s = ((below < RM_RTL_STYLES) ? below : RM_RTL_STYLES) - 1; s > 0; s--)
	{
		for (i = 0; (i < n) && (l[i].color[3] != (float)s); i++)
		{
		}

		if (i >= n)
		{
			return s;
		}
	}

	return -1;
}

void
rm_screenlight_mix(const float (*glow)[3], int n, float time, float *out)
{
	/* rm_world_frame's two pictures a second */
	const float at = (time > 0.0f) ? time * 2.0f : 0.0f;
	const int frame = (at < 1.0e6f) ? (int)at : 0;
	float part = (at < 1.0e6f) ? (at - (float)frame) / (2.0f * RM_SCREENLIGHT_FADE) : 1.0f;
	int k;

	part = (part < 1.0f) ? part * part * (3.0f - 2.0f * part) : 1.0f;

	for (k = 0; k < 3; k++)
	{
		const float now = (n > 0) ? glow[frame % n][k] : 0.0f, was = ((n > 0) && frame) ? glow[(frame - 1) % n][k] : now;

		out[k] = was + (now - was) * part;
	}
}
