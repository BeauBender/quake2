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

/* a pane is cut in parts of at most this many units a side, and in no more than SL_PARTS a side */
#define SL_PART 32.0f
#define SL_PARTS 3

/* how often a picture can repeat along a face, and the smallest part that gives light, in square units */
#define SL_REPEATS 32
#define SL_LEAST 8.0f

/*
 * The light that shines away from the glass: area / (pi x distance^2), as of
 * any small lit surface, times the two cosines (mtl_rtdir_emit_scale). It ends
 * where that is SL_CUT, which no screen is bright enough to show.
 */
#define SL_CUT 0.02f

/*
 * The light for the frame: SL_FRONT units before the glass, and nothing of it
 * SL_REACH units away. SL_FRAME is how bright the frame is beside a display
 * of the brightness 1, for a part of SL_WHOLE square units.
 */
#define SL_FRONT 6.0f
#define SL_REACH 44.0f
#define SL_FRAME 1.0f
#define SL_WHOLE 700.0f

#define SL_PI 3.14159265f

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

/* the two lights of a part of a pane: area square units with their middle mid on a face of the unit normal n */
static void
sl_lights(const float *mid, const float *n, float area, int style, rm_rtdir_light_t *out)
{
	const float away = 255.0f * SL_CUT, frame = 255.0f * SL_FRAME / SL_REACH * area / SL_WHOLE;
	int k;

	memset(out, 0, 2 * sizeof(*out));

	for (k = 0; k < 3; k++)
	{
		out[0].pos[k] = mid[k] + n[k] * RM_RTDIR_EMIT_OFFSET;
		out[0].color[k] = away;
		out[0].spot[k] = n[k];
		out[1].pos[k] = mid[k] + n[k] * SL_FRONT;
		out[1].color[k] = frame;
	}

	out[0].pos[3] = area / (SL_PI * SL_CUT);
	out[0].color[3] = (float)style;
	out[0].spot[3] = MTL_RTDIR_EMITTER;
	out[1].pos[3] = SL_REACH;
	out[1].color[3] = (float)style;
	out[1].spot[3] = MTL_RTDIR_NOSPOT;
}

/* into how many parts a side of len units is cut */
static int
sl_parts(float len)
{
	return (len > SL_PART * (SL_PARTS - 1)) ? SL_PARTS : ((len > SL_PART) ? (int)ceilf(len / SL_PART) : 1);
}

long
rm_screenlight_face(const rm_rtdir_face_t *f, const float vecs[2][4], int row, int style, rm_rtdir_light_t *out, long cap)
{
	const rm_screen_t *s = rm_screen(row);
	sl_point_t face[SL_POINTS], a[SL_POINTS], b[SL_POINTS];
	float lo[2] = { 0.0f, 0.0f }, hi[2] = { 0.0f, 0.0f }, unit[2], size[2];
	int first[2], last[2], i, j, k, u, v, x, y;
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
			for (k = 0; (k < s->nrects) && (k < RM_SCREEN_RECTS); k++)
			{
				const rm_screen_rect_t *r = &s->rects[k];
				const float x0 = (float)i * size[0] + (float)r->x0, y0 = (float)j * size[1] + (float)r->y0;
				const float w = (float)(r->x1 - r->x0), h = (float)(r->y1 - r->y0);

				u = sl_parts(w * unit[0]);
				v = sl_parts(h * unit[1]);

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

						if (n + 2 > cap)
						{
							return n;
						}

						sl_lights(mid, f->normal, area, style, &out[n]);
						n += 2;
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
		for (i = 0; (i < n) && ((int)l[i].color[3] != s); i++)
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
