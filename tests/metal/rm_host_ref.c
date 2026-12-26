/*
 * Copyright (C) 1997-2001 Id Software, Inc.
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * The arithmetic OpenGL 1.4 asks for, as the layer that ran the OpenGL
 * renderer on Metal had it: the viewport, two texture environments and
 * the sizes and quads of points. ref_metal is held to it bit for bit by
 * rm_host_test.c, so the functions are kept here as they were when the
 * layer was taken out (TASK382); tests/check-ref-metal.sh links this file
 * into the host test. Nothing here draws.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rmb.h"
#include "../../src/client/refresh/metal/common/mtl_matrix.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"

/* the largest and smallest point widths */
#define REF_POINT_ALIASED_MAX 8191.0f
#define REF_POINT_SMOOTH_MIN 0.1f
#define REF_POINT_SMOOTH_MAX 256.0f

/* what a texture unit does with its texture */
#define REF_TEXENV_REPLACE 1
#define REF_TEXENV_MODULATE 2
#define REF_TEXENV_COMBINE 3    /* GL_COMBINE with GL_MODULATE for RGB and alpha, GL_RGB_SCALE */

typedef struct
{
	float r, g, b, a;
} ref_rgba_t;

typedef struct
{
	float pos[4];
	float color[4];
	float pt[4];
} ref_vertex_t;

/* the part of GL's state that the points read */
typedef struct
{
	int viewport[4];
	float point_size, point_size_min, point_size_max;
	float point_attenuation[3];
	int smooth;
	float modelview[16], projection[16];
} ref_state_t;

static ref_state_t ref_state;

/*
 * What a draw gets for glViewport(vx, vy, vw, vh) with the depth range 0
 * to 1: Metal's rectangle, from the top of a target of tw by th.
 */
void
rm_host_ref_raster(int vx, int vy, int vw, int vh, int tw, int th, double *out)
{
	(void)tw;
	out[0] = vx;
	out[1] = (double)th - vy - vh;
	out[2] = vw;
	out[3] = vh;
	out[4] = 0;
	out[5] = 1;
}

static float
ref_clamp01(float v)
{
	return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

/* one unit: the colour p that comes in and its texel t; opaque is a texture without alpha */
static ref_rgba_t
ref_texenv_stage(int env, int opaque, float scale, ref_rgba_t p, ref_rgba_t t)
{
	ref_rgba_t c = p;

	if (env == REF_TEXENV_REPLACE)
	{
		c.r = t.r;
		c.g = t.g;
		c.b = t.b;
		c.a = opaque ? p.a : t.a;
	}
	else if (env == REF_TEXENV_MODULATE)
	{
		c.r = p.r * t.r;
		c.g = p.g * t.g;
		c.b = p.b * t.b;
		c.a = p.a * t.a;
	}
	else if (env == REF_TEXENV_COMBINE)
	{
		c.r = ref_clamp01(p.r * t.r * scale);
		c.g = ref_clamp01(p.g * t.g * scale);
		c.b = ref_clamp01(p.b * t.b * scale);
		c.a = p.a * t.a;
	}

	return c;
}

/*
 * What the two units compute for gl1's multitexture
 * world draw (gl1_buffer.c, R_ApplyGLBuffer with buf_mtex): the colour
 * glColor4f(1, 1, 1, 1), unit 0 GL_REPLACE on the diffuse texel d
 * (opaque0: an RGB texture), unit 1 on the lightmap texel l, an RGBA
 * texture, with env1 named as ref_metal names it (MTL_LM_MODULATE,
 * _REPLACE, _COMBINE with GL_RGB_SCALE scale) and given to the units as
 * REF_TEXENV_*.
 */
void
rm_host_ref_world_lm(int env1, float scale, int opaque0, const float *d, const float *l, float *out)
{
	ref_rgba_t c = { 1, 1, 1, 1 }, t0, t1;

	t0.r = d[0];
	t0.g = d[1];
	t0.b = d[2];
	t0.a = d[3];
	t1.r = l[0];
	t1.g = l[1];
	t1.b = l[2];
	t1.a = l[3];
	c = ref_texenv_stage(REF_TEXENV_REPLACE, opaque0, 1.0f, c, t0);
	c = ref_texenv_stage(env1 == MTL_LM_REPLACE ? REF_TEXENV_REPLACE :
			(env1 == MTL_LM_COMBINE ? REF_TEXENV_COMBINE : REF_TEXENV_MODULATE), 0, scale, c, t1);
	out[0] = c.r;
	out[1] = c.g;
	out[2] = c.b;
	out[3] = c.a;
}

/*
 * What a unit computes for one GL_MODULATE unit
 * (gl1's warped water and translucent surfaces, gl1_buffer.c) on the
 * colour p and the texel t.
 */
void
rm_host_ref_modulate(const float *p, const float *t, float *out)
{
	ref_rgba_t c, t0;

	c.r = p[0];
	c.g = p[1];
	c.b = p[2];
	c.a = p[3];
	t0.r = t[0];
	t0.g = t[1];
	t0.b = t[2];
	t0.a = t[3];
	c = ref_texenv_stage(REF_TEXENV_MODULATE, 0, 1.0f, c, t0);
	out[0] = c.r;
	out[1] = c.g;
	out[2] = c.b;
	out[3] = c.a;
}

/* out = m * (x, y, z, w), column-major as GL keeps m. */
static void
ref_xform(const float *m, const float *v, double *out)
{
	int r;

	for (r = 0; r < 4; r++)
	{
		out[r] = (double)m[r] * v[0] + (double)m[4 + r] * v[1] +
			(double)m[8 + r] * v[2] + (double)m[12 + r] * v[3];
	}
}

static float
ref_point_size(const ref_state_t *s, const float eye[4], int smooth)
{
	const float *a = s->point_attenuation;
	double d2 = (double)eye[0] * eye[0] + (double)eye[1] * eye[1] + (double)eye[2] * eye[2];
	double den = a[0] + a[1] * sqrt(d2) + a[2] * d2;
	double size = s->point_size;

	/*
	 * ARB_point_parameters: size * sqrt(1 / (a + b d + c d^2)), d the
	 * distance of the eye coordinates from the eye (Apple's renderer
	 * uses the distance, not |z|: TASK52 measured points off the axis).
	 * A denominator of 0 or less, which GL leaves undefined, leaves the
	 * size as it is.
	 */
	if (den > 0.0)
	{
		size /= sqrt(den);
	}

	size = size < s->point_size_min ? s->point_size_min : size;
	size = size > s->point_size_max ? s->point_size_max : size;

	/* NaN or infinity (from the state or the attenuation) never leaves: 1 */
	if (!isfinite(size))
	{
		size = 1.0;
	}

	if (smooth)
	{
		size = size < REF_POINT_SMOOTH_MIN ? REF_POINT_SMOOTH_MIN : size;
		return (float)(size > REF_POINT_SMOOTH_MAX ? REF_POINT_SMOOTH_MAX : size);
	}

	/* GL 1.4, section 3.3: a whole width, rounded, at least 1 */
	size = floor(size + 0.5);
	size = size < 1.0 ? 1.0 : size;
	return (float)(size > REF_POINT_ALIASED_MAX ? REF_POINT_ALIASED_MAX : size);
}

/*
 * The n points of in as quads: a square of whole pixels, its centre snapped
 * as GL snaps it, or a disc about the exact centre; the number of quads.
 */
static size_t
ref_point_quads(const ref_state_t *s, const ref_vertex_t *in, size_t n, ref_vertex_t *out, uint16_t *idx)
{
	static const double corner[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
	const float *mv = s->modelview;
	float mvp[16];
	double clip[4], eye[4], vx = s->viewport[0], vy = s->viewport[1];
	double vw = s->viewport[2], vh = s->viewport[3], xw, yw, cx, cy, half;
	float e[4], size;
	int smooth = s->smooth != 0, c;
	size_t i, k = 0;

	if (vw <= 0 || vh <= 0)
	{
		return 0;
	}

	mtl_mat_mul(mvp, s->projection, mv);

	for (i = 0; i < n; i++)
	{
		const ref_vertex_t *p = &in[i];

		ref_xform(mvp, p->pos, clip);

		/* GL 1.4, section 2.12: a point outside the clip volume is discarded */
		if (!(clip[3] > 0) || !(fabs(clip[0]) <= clip[3]) || !(fabs(clip[1]) <= clip[3]) || fabs(clip[2]) > clip[3])
		{
			continue;
		}

		ref_xform(mv, p->pos, eye);
		e[0] = (float)eye[0];
		e[1] = (float)eye[1];
		e[2] = (float)eye[2];
		e[3] = (float)eye[3];
		size = ref_point_size(s, e, smooth);

		/* window coordinates, GL's bottom-left origin */
		xw = vx + (clip[0] / clip[3] + 1) * vw * 0.5;
		yw = vy + (clip[1] / clip[3] + 1) * vh * 0.5;

		if (smooth)
		{
			/* section 3.3.2: a disc about the exact centre; no pixel past r + 1/2 is covered */
			cx = xw;
			cy = yw;
			half = size * 0.5 + 0.5;
		}
		else if ((long)size & 1)
		{
			/* section 3.3.1: an odd width is centred on a pixel, an even one on a corner */
			cx = floor(xw) + 0.5;
			cy = floor(yw) + 0.5;
			half = size * 0.5;
		}
		else
		{
			cx = floor(xw + 0.5);
			cy = floor(yw + 0.5);
			half = size * 0.5;
		}

		for (c = 0; c < 4; c++)
		{
			ref_vertex_t *q = &out[4 * k + c];
			double x = cx + corner[c][0] * half, y = cy + corner[c][1] * half;

			*q = *p;
			/* back to clip coordinates at the point's w: the same depth on every corner */
			q->pos[0] = (float)(((x - vx) * 2 / vw - 1) * clip[3]);
			q->pos[1] = (float)(((y - vy) * 2 / vh - 1) * clip[3]);
			q->pos[2] = (float)clip[2];
			q->pos[3] = (float)clip[3];
			q->pt[0] = (float)(corner[c][0] * half);
			q->pt[1] = (float)(corner[c][1] * half);
			q->pt[2] = size * 0.5f;
			q->pt[3] = smooth ? 1.0f : 0.0f;
		}

		idx[6 * k] = (uint16_t)(4 * k);
		idx[6 * k + 1] = (uint16_t)(4 * k + 1);
		idx[6 * k + 2] = (uint16_t)(4 * k + 2);
		idx[6 * k + 3] = (uint16_t)(4 * k);
		idx[6 * k + 4] = (uint16_t)(4 * k + 2);
		idx[6 * k + 5] = (uint16_t)(4 * k + 3);
		k++;
	}

	return k;
}

/* the limits, which rmb.h repeats */
void
rm_host_ref_point_limits(float *out)
{
	out[0] = REF_POINT_ALIASED_MAX;
	out[1] = REF_POINT_SMOOTH_MIN;
	out[2] = REF_POINT_SMOOTH_MAX;
}

/* GL's initial point state */
static void
ref_reset(void)
{
	memset(&ref_state, 0, sizeof(ref_state));
	ref_state.point_size = 1.0f;
	ref_state.point_size_max = REF_POINT_ALIASED_MAX;
	ref_state.point_attenuation[0] = 1.0f;
}

/* glPointSize and the two limits of glPointParameterf: a value GL refuses changes nothing, and a NaN limit passes */
static void
ref_set_sizes(float size, float min, float max)
{
	if (size > 0.0f)
	{
		ref_state.point_size = size;
	}

	if (!(min < 0.0f))
	{
		ref_state.point_size_min = min;
	}

	if (!(max < 0.0f))
	{
		ref_state.point_size_max = max;
	}
}

/* the state the points of ref_metal ask for */
static void
rm_host_ref_points_state(const rm_points_t *p)
{
	ref_reset();
	ref_set_sizes(p->size, p->min, p->max);
	memcpy(ref_state.point_attenuation, p->att, sizeof(ref_state.point_attenuation));
	ref_state.smooth = p->smooth;
	ref_state.viewport[0] = (int)p->vx;
	ref_state.viewport[1] = (int)p->vy;
	ref_state.viewport[2] = (int)p->vw;
	ref_state.viewport[3] = (int)p->vh;
}

float
rm_host_ref_point_size(const rm_points_t *p, const float *eye)
{
	rm_host_ref_points_state(p);
	return ref_point_size(&ref_state, eye, p->smooth);
}

/*
 * ref_point_quads on the points in (positions and colours) under the
 * matrices mv and proj; the corners' clip positions and their pt (the
 * offset, the radius, the smooth flag) go to pos and pt, the indices to
 * idx. The number of quads. n is at most 4096.
 */
long
rm_host_ref_point_quads(const rm_points_t *p, const float *mv, const float *proj, const rm_avert_t *in, long n,
		float (*pos)[4], float (*pt)[4], unsigned short *idx)
{
	static ref_vertex_t pts[4096], quads[4 * 4096];
	size_t k, i;

	rm_host_ref_points_state(p);
	memcpy(ref_state.modelview, mv, sizeof(ref_state.modelview));
	memcpy(ref_state.projection, proj, sizeof(ref_state.projection));

	memset(pts, 0, sizeof(pts));

	for (i = 0; i < (size_t)n; i++)
	{
		memcpy(pts[i].pos, in[i].pos, sizeof(pts[i].pos));
		memcpy(pts[i].color, in[i].color, sizeof(pts[i].color));
	}

	k = ref_point_quads(&ref_state, pts, (size_t)n, quads, idx);

	for (i = 0; i < 4 * k; i++)
	{
		memcpy(pos[i], quads[i].pos, sizeof(pos[i]));
		memcpy(pt[i], quads[i].pt, sizeof(pt[i]));
	}

	return (long)k;
}

/* what glPointSize, glPointParameterf (the minimum, then the maximum) leave of GL's initial state: size, min, max */
void
rm_host_ref_point_set(float size, float min, float max, float *out)
{
	ref_reset();
	ref_set_sizes(size, min, max);
	out[0] = ref_state.point_size;
	out[1] = ref_state.point_size_min;
	out[2] = ref_state.point_size_max;
}
