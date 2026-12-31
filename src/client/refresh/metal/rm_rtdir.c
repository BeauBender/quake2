/*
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
 * The pure part of the RT-primary presentation's direct light (TASK188,
 * PM6 slice 1): header/rm_rtdir.h says what each function does;
 * tests/metal/rm_rtdir_test.c holds them.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_rtdir.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtshadow.h"
#include "common/rm_show_reader.h"

int
rm_rtdir_show(float v)
{
	return rm_show_read(v, RM_RTDIR_SHOW_MAX);
}

long
rm_rtdir_pack(const rm_rtl_lights_t *l, rm_rtdir_light_t *out, long cap, rm_rtdir_pack_t *why)
{
	rm_rtdir_pack_t w;
	long i, n = 0;

	memset(&w, 0, sizeof(w));

	for (i = 0; l && (i < l->nlights) && (i < RM_RTL_MAX_LIGHTS); i++)
	{
		const rm_rtl_light_t *s = &l->light[i];
		rm_rtdir_light_t *d;
		int k;

		if (!isfinite(s->intensity) || !(s->intensity > 0))
		{
			w.dark++;
			continue;
		}

		if (s->spot && (s->target_state == RM_RTL_TARGET_MISSING))
		{
			w.untargeted++;
			continue;
		}

		if (n >= cap)
		{
			w.over++;
			continue;
		}

		d = &out[n++];

		for (k = 0; k < 3; k++)
		{
			d->pos[k] = s->origin[k];
			d->color[k] = s->color[k];
			d->spot[k] = s->spot ? s->dir[k] : 0.0f;
		}

		/* the range and the brightness held to RM_RTDIR_MAX_INTENSITY: past it a light reaches no further point */
		if (s->intensity > RM_RTDIR_MAX_INTENSITY)
		{
			w.clamped++;
		}

		d->pos[3] = (s->intensity > RM_RTDIR_MAX_INTENSITY) ? RM_RTDIR_MAX_INTENSITY : s->intensity;
		d->color[3] = (float)(((s->style >= 0) && (s->style < RM_RTL_STYLES)) ? s->style : 0);
		d->spot[3] = s->spot ? (float)cos((double)s->cone * M_PI / 180.0) : MTL_RTDIR_NOSPOT;
	}

	w.kept = n;

	if (why)
	{
		*why = w;
	}

	return n;
}

void
rm_rtdir_reflectivity(const float *mean, int read, float *out)
{
	float big = 0.0f;
	int k;

	for (k = 0; k < 3; k++)
	{
		const float v = read ? mean[k] : RM_RTDIR_EMIT_UNREAD;

		out[k] = (isfinite(v) && (v > 0.0f)) ? v : 0.0f;
		big = (out[k] > big) ? out[k] : big;
	}

	/* qrad3 scales the reflectivity up, "because the textures are so dim": doubled when its largest channel is under 0.5 */
	if (RM_RTDIR_EMIT_QRAD3_COLOUR && read && (big < 0.5f))
	{
		for (k = 0; k < 3; k++)
		{
			out[k] *= 2.0f;
		}
	}
}

/* qrad3's patch light in light, its largest channel in *big: 1 when that is at least RM_RTDIR_DIRECT_LIGHT */
static int
rm_rtdir_patch_light_d(int value, const float *refl, double *light, double *big)
{
	double rmax = 0;
	int k;

	for (k = 0; k < 3; k++)
	{
		const double r = (refl && isfinite(refl[k]) && (refl[k] > 0)) ? refl[k] : 0.0;

		rmax = (r > rmax) ? r : rmax;
		light[k] = r;
	}

	*big = 0;

	for (k = 0; k < 3; k++)
	{
		light[k] = ((rmax > 0) && (value > 0)) ? (double)value * light[k] * light[k] / rmax : 0.0;
		*big = (light[k] > *big) ? light[k] : *big;
	}

	return isfinite(*big) && (*big >= RM_RTDIR_DIRECT_LIGHT);
}

int
rm_rtdir_patch_light(int value, const float *refl, float *rgb)
{
	double light[3], big;
	const int ok = rm_rtdir_patch_light_d(value, refl, light, &big);
	int k;

	for (k = 0; k < 3; k++)
	{
		rgb[k] = ok ? (float)light[k] : 0.0f;
	}

	return ok;
}

int
rm_rtdir_emitter(const rm_rtdir_face_t *f, int value, const float *refl, rm_rtdir_light_t *out, int *clamped)
{
	double c[3] = { 0, 0, 0 }, area2[3] = { 0, 0, 0 }, area, nlen, light[3], big, intensity;
	const float *p0;
	int i, k;

	if (clamped)
	{
		*clamped = 0;
	}

	if (!f || !f->pts || (f->n < 3) || (f->n > RM_RTDIR_EMIT_MAXPTS) || (f->stride < 3) || (value <= 0))
	{
		return RM_RTDIR_EMIT_SHAPELESS;
	}

	nlen = sqrt((double)f->normal[0] * f->normal[0] + (double)f->normal[1] * f->normal[1] +
			(double)f->normal[2] * f->normal[2]);

	if (!isfinite(nlen) || (fabs(nlen - 1.0) > 0.01))
	{
		return RM_RTDIR_EMIT_SHAPELESS;
	}

	/* WindingCenter, the points' mean, and WindingArea, the fan's triangles */
	p0 = f->pts;

	for (i = 0; i < f->n; i++)
	{
		const float *p = f->pts + (size_t)i * (size_t)f->stride;

		for (k = 0; k < 3; k++)
		{
			c[k] += p[k];
		}

		if (i >= 2)
		{
			const float *q = f->pts + (size_t)(i - 1) * (size_t)f->stride;
			const double a[3] = { (double)q[0] - p0[0], (double)q[1] - p0[1], (double)q[2] - p0[2] };
			const double b[3] = { (double)p[0] - p0[0], (double)p[1] - p0[1], (double)p[2] - p0[2] };

			area2[0] += a[1] * b[2] - a[2] * b[1];
			area2[1] += a[2] * b[0] - a[0] * b[2];
			area2[2] += a[0] * b[1] - a[1] * b[0];
		}
	}

	area = 0.5 * sqrt(area2[0] * area2[0] + area2[1] * area2[1] + area2[2] * area2[2]);

	for (k = 0; k < 3; k++)
	{
		c[k] = c[k] / f->n + RM_RTDIR_EMIT_OFFSET * f->normal[k];

		if (!isfinite(c[k]))
		{
			return RM_RTDIR_EMIT_SHAPELESS;
		}
	}

	if (!isfinite(area) || !(area > 0))
	{
		return RM_RTDIR_EMIT_SHAPELESS;
	}

	/* the patch's light: BaseLightForFace's refl x value, times the normalized reflectivity (MakePatchForFace) */
	if (!rm_rtdir_patch_light_d(value, refl, light, &big))
	{
		return RM_RTDIR_EMIT_DIM;
	}

	/* CreateDirectLights: ColorNormalize of the light, its largest channel times the area times direct_scale */
	intensity = big * area * RM_RTDIR_DIRECT_SCALE;

	if (!isfinite(intensity) || (intensity > RM_RTDIR_MAX_EMIT_INTENSITY))
	{
		intensity = RM_RTDIR_MAX_EMIT_INTENSITY;

		if (clamped)
		{
			*clamped = 1;
		}
	}

	for (k = 0; k < 3; k++)
	{
		out->pos[k] = (float)c[k];
		out->color[k] = (float)(light[k] / big);
		out->spot[k] = f->normal[k];
	}

	out->pos[3] = (float)intensity;
	out->color[3] = 0.0f;
	out->spot[3] = MTL_RTDIR_EMITTER;
	return RM_RTDIR_EMIT_KEPT;
}

long
rm_rtdir_pack_emitters(const rm_rtl_emitters_t *e, rm_rtdir_face_fn face, void *ctx, rm_rtdir_light_t *out,
		long cap, rm_rtdir_emitpack_t *why)
{
	rm_rtdir_emitpack_t w;
	long i, n = 0;

	memset(&w, 0, sizeof(w));

	for (i = 0; e && face && (i < e->n) && (i < RM_RTL_MAX_EMITTERS); i++)
	{
		static const float grey0[3] = { 0, 0, 0 };
		const rm_rtl_emit_t *s = &e->emit[i];
		const rm_rtl_tex_t *t = ((s->tex >= 0) && (s->tex < e->ntex) && (s->tex < RM_RTL_MAX_TEXTURES)) ?
			&e->tex[s->tex] : NULL;
		rm_rtdir_face_t f;
		rm_rtdir_light_t l;
		float refl[3];
		int r, cl;

		if (!t || !t->read)
		{
			w.unread++;
		}

		if (!face(ctx, s->face, &f))
		{
			w.bmodel++;
			continue;
		}

		rm_rtdir_reflectivity(t ? t->mean : grey0, t ? t->read : 0, refl);
		r = rm_rtdir_emitter(&f, s->value, refl, &l, &cl);

		if (r == RM_RTDIR_EMIT_SHAPELESS)
		{
			w.shapeless++;
			continue;
		}

		if (r == RM_RTDIR_EMIT_DIM)
		{
			w.dim++;
			continue;
		}

		if (n >= cap)
		{
			w.over++;
			continue;
		}

		w.clamped += cl;
		out[n++] = l;
	}

	w.kept = n;

	if (why)
	{
		*why = w;
	}

	return n;
}

long
rm_rtdir_self_table(const rm_rtl_emitters_t *e, rm_rtdir_face_fn face, void *ctx, const rm_surfrec_t *recs,
		long nrecs, unsigned *out, unsigned long ntris)
{
	long i, marked = 0;

	if (!out || (ntris == 0))
	{
		return -1;
	}

	memset(out, 0, ntris * sizeof(*out));

	for (i = 0; e && face && recs && (i < e->n) && (i < RM_RTL_MAX_EMITTERS); i++)
	{
		static const float grey0[3] = { 0, 0, 0 };
		const rm_rtl_emit_t *s = &e->emit[i];
		const rm_rtl_tex_t *t = ((s->tex >= 0) && (s->tex < e->ntex) && (s->tex < RM_RTL_MAX_TEXTURES)) ?
			&e->tex[s->tex] : NULL;
		rm_rtdir_face_t f;
		float refl[3], rgb[3];
		unsigned long first, n, k;
		unsigned w;

		if ((s->face < 0) || (s->face >= nrecs) || !face(ctx, s->face, &f))
		{
			continue;
		}

		rm_rtdir_reflectivity(t ? t->mean : grey0, t ? t->read : 0, refl);

		if (!rm_rtdir_patch_light(s->value, refl, rgb))
		{
			continue;
		}

		/* the face's triangles: whole, inside the buffer */
		first = recs[s->face].first_index;
		n = recs[s->face].num_indices;

		if ((first % 3) || (n % 3) || (first / 3 > ntris) || (n / 3 > ntris - first / 3))
		{
			continue;
		}

		w = mtl_rtdir_self_pack(rgb[0], rgb[1], rgb[2]);

		for (k = 0; k < n / 3; k++)
		{
			out[first / 3 + k] = w;
		}

		marked++;
	}

	return marked;
}

int
rm_rtdir_dlight(const float *origin, const float *color, float intensity, rm_rtdir_dlight_t *out)
{
	int k;

	if (!origin || !color || !out || !rm_dlight_ok(origin, color, intensity))
	{
		return 0;
	}

	for (k = 0; k < 3; k++)
	{
		out->pos[k] = origin[k];
		out->color[k] = color[k];
	}

	out->pos[3] = intensity;
	out->color[3] = 0.0f;
	return 1;
}

void
rm_rtdir_styles(const float (*styles)[3], int n, float modulate, float *out)
{
	int s, k;

	for (s = 0; s < RM_RTL_STYLES; s++)
	{
		for (k = 0; k < 3; k++)
		{
			const float v = (styles && (s < n)) ? styles[s][k] * modulate : modulate;

			out[3 * s + k] = isfinite(v) ? v : 0.0f;
		}
	}
}

float
rm_rtdir_fit(unsigned long lm_sum, unsigned long raw_sum, unsigned long samples, float prev)
{
	double e;

	if (!samples || !raw_sum)
	{
		return prev;
	}

	e = (double)lm_sum / (double)raw_sum;

	if (e < RM_RTDIR_FIT_MIN)
	{
		return RM_RTDIR_FIT_MIN;
	}

	return (e > RM_RTDIR_FIT_MAX) ? RM_RTDIR_FIT_MAX : (float)e;
}

int
rm_rtdir_fit_enters(const float *lm)
{
	float most = 0.0f;
	int k;

	for (k = 0; k < 3; k++)
	{
		if (!isfinite(lm[k]) || (lm[k] >= RM_RTDIR_FIT_CLIP))
		{
			return 0;
		}

		most = (lm[k] > most) ? lm[k] : most;
	}

	return most >= RM_RTDIR_FIT_DARK;
}

void
rm_rtdir_fit_light(const rm_rtdir_light_t *l, long n, const float *p, const float *nrm, rm_rtdir_clear_fn clear,
		void *ctx, float *out, unsigned long *rays)
{
	mtl_rtdir_keep_t k;
	float o[3];
	unsigned seen = 0, j;
	long i;
	int c;

	out[0] = out[1] = out[2] = 0.0f;
	k.n = 0;
	k.capped = 0;

	for (c = 0; c < 3; c++)
	{
		o[c] = p[c] + nrm[c] * RM_RTDIR_FIT_BIAS;
	}

	/* the kernel's first loop: the candidates among the lights in range and facing */
	for (i = 0; l && (i < n); i++)
	{
		const float dv[3] = { l[i].pos[0] - p[0], l[i].pos[1] - p[1], l[i].pos[2] - p[2] };
		const float dist = sqrtf(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]);
		float s, nl = 0.0f, sd = 0.0f;

		if (!mtl_rtdir_reach(l[i].pos[3], dist, l[i].spot[3]))
		{
			continue;
		}

		for (c = 0; c < 3; c++)
		{
			nl += nrm[c] * dv[c] / dist;
			sd -= dv[c] / dist * l[i].spot[c];
		}

		s = mtl_rtdir_contrib(l[i].pos[3], dist, nl, sd, l[i].spot[3]);

		if (s > 0.0f)
		{
			mtl_rtdir_keep(&k, (unsigned)i, s);
		}
	}

	mtl_rtdir_keep_rank(&k);

	/* its second: strongest first, one line each, until MTL_RTDIR_MAX_TRACED clear */
	for (j = 0; mtl_rtdir_walk(j, k.n, seen); j++)
	{
		const rm_rtdir_light_t *li = &l[k.i[j]];
		const float to[3] = { li->pos[0] - o[0], li->pos[1] - o[1], li->pos[2] - o[2] };
		const float len = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
		float end[3];

		for (c = 0; c < 3; c++)
		{
			end[c] = (len > 0.0f) ? o[c] + to[c] * ((len - 1.0f) / len) : o[c];
		}

		if (rays)
		{
			(*rays)++;
		}

		if ((len > 1.0f) && !clear(ctx, o, end))
		{
			continue;
		}

		seen++;

		for (c = 0; c < 3; c++)
		{
			out[c] += k.s[j] * li->color[c];
		}
	}
}

float
rm_rtdir_fit_map(const rm_rtdir_light_t *l, long n, const rm_rtdir_fitpt_t *pts, long npts, rm_rtdir_clear_fn clear,
		void *ctx, rm_rtdir_mapfit_t *out)
{
	rm_rtdir_mapfit_t f;
	long i;

	memset(&f, 0, sizeof(f));

	for (i = 0; pts && clear && (i < npts); i++)
	{
		const float *lm = pts[i].lm;
		float raw[3];

		if (!rm_rtdir_fit_enters(lm))
		{
			int clipped = 0, c;

			for (c = 0; c < 3; c++)
			{
				clipped |= isfinite(lm[c]) && (lm[c] >= RM_RTDIR_FIT_CLIP);
			}

			if (clipped)
			{
				f.clipped++;
			}
			else
			{
				f.dark++;
			}

			continue;
		}

		rm_rtdir_fit_light(l, n, pts[i].pos, pts[i].normal, clear, ctx, raw, &f.rays);
		f.lm += mtl_rtdir_q(lm[0] * MTL_RTDIR_UNIT, lm[1] * MTL_RTDIR_UNIT, lm[2] * MTL_RTDIR_UNIT);
		f.raw += mtl_rtdir_q(raw[0] * MTL_RTDIR_UNIT, raw[1] * MTL_RTDIR_UNIT, raw[2] * MTL_RTDIR_UNIT);
		f.n++;
	}

	f.exposure = rm_rtdir_fit(f.lm, f.raw, f.n, 1.0f);

	if (out)
	{
		*out = f;
	}

	return f.exposure;
}

void
rm_rtdir_fit_luxel(const unsigned char *samples, int nummaps, int smax, int tmax, float s, float t, float *out)
{
	const float half = 0.5f;
	int i = 0, j = 0, m, c;

	out[0] = out[1] = out[2] = 0.0f;

	if (!samples || (nummaps < 1) || (smax < 1) || (tmax < 1))
	{
		return;
	}

	/* the nearest luxel, held to the face; a coordinate that is not a number reads luxel 0 */
	if (s + half > 0.0f)
	{
		i = (s + half < (float)smax) ? (int)(s + half) : smax - 1;
	}

	if (t + half > 0.0f)
	{
		j = (t + half < (float)tmax) ? (int)(t + half) : tmax - 1;
	}

	for (m = 0; m < nummaps; m++)
	{
		const unsigned char *x = samples + ((size_t)m * smax * tmax + (size_t)j * smax + i) * 3;

		for (c = 0; c < 3; c++)
		{
			out[c] += x[c];
		}
	}
}

void
rm_rtdir_fit_st(const float *pos, const float vecs[2][4], const short *texturemins, float *st)
{
	int a;

	for (a = 0; a < 2; a++)
	{
		st[a] = (pos[0] * vecs[a][0] + pos[1] * vecs[a][1] + pos[2] * vecs[a][2] + vecs[a][3] - texturemins[a]) / 16.0f;
	}
}

int
rm_rtdir_fit_face_ok(int flags, int has_samples)
{
	return has_samples &&
		!(flags & (RM_RTDIR_SURF_LIGHT | RM_RTDIR_SURF_TRANS33 | RM_RTDIR_SURF_TRANS66 | RM_RTDIR_SURF_SKY | RM_RTDIR_SURF_WARP));
}

int
rm_rtdir_lights_current(const void *last, const char *last_name, int last_lmtex, const void *world, const char *name,
		int lmtex)
{
	return last_name && name && (last == world) && !strcmp(last_name, name) && (last_lmtex == lmtex);
}

long
rm_rtdir_fit_every(long total, long cap)
{
	if ((total <= cap) || (cap < 1))
	{
		return 1;
	}

	return 1 + (total - 1) / cap;
}

/* rm_rtdir_tree_clear's walk of the tree under node, depth levels down */
static int
rm_rtdir_clear_node(rm_rtdir_tree_t *t, const void *node, const float *a, const float *b, int depth)
{
	rm_rtdir_node_t nd;
	float front, back, frac, mid[3];
	int side, k;

	if (!node || (depth > RM_RTDIR_FIT_DEPTH))
	{
		return 0;
	}

	if (t->visits >= t->cap)
	{
		t->over = 1;
		return 0;
	}

	t->visits++;
	t->read(node, &nd);

	if (nd.leaf)
	{
		return !(nd.contents & RM_RTDIR_CONTENTS_SOLID);
	}

	front = a[0] * nd.normal[0] + a[1] * nd.normal[1] + a[2] * nd.normal[2] - nd.dist;
	back = b[0] * nd.normal[0] + b[1] * nd.normal[1] + b[2] * nd.normal[2] - nd.dist;
	side = front < 0;

	if ((back < 0) == side)
	{
		return rm_rtdir_clear_node(t, nd.child[side], a, b, depth + 1);
	}

	frac = front / (front - back);

	for (k = 0; k < 3; k++)
	{
		mid[k] = a[k] + (b[k] - a[k]) * frac;
	}

	return rm_rtdir_clear_node(t, nd.child[side], a, mid, depth + 1) &&
		rm_rtdir_clear_node(t, nd.child[!side], mid, b, depth + 1);
}

int
rm_rtdir_tree_clear(void *ctx, const float *a, const float *b)
{
	rm_rtdir_tree_t *t = ctx;

	if (!t || !t->read || t->over)
	{
		return 0;
	}

	return rm_rtdir_clear_node(t, t->root, a, b, 0);
}

float
rm_rtdir_fit_tree(const rm_rtdir_light_t *l, long n, const rm_rtdir_fitpt_t *pts, long npts, rm_rtdir_tree_t *tree,
		rm_rtdir_mapfit_t *out)
{
	rm_rtdir_mapfit_t f;

	f.exposure = rm_rtdir_fit_map(l, n, pts, npts, tree ? rm_rtdir_tree_clear : NULL, tree, &f);
	f.visits = tree ? tree->visits : 0;
	f.over = tree && tree->over;

	if (f.over)
	{
		f.exposure = 1.0f;
	}

	if (out)
	{
		*out = f;
	}

	return f.exposure;
}

float
rm_rtdir_exposure(float cvar, float fit, int *fixed)
{
	const int f = isfinite(cvar) && (cvar > 0);

	if (fixed)
	{
		*fixed = f;
	}

	if (f)
	{
		return (cvar > RM_RTDIR_EXPOSURE_MAX) ? RM_RTDIR_EXPOSURE_MAX : cvar;
	}

	return fit;
}

int
rm_rtdir_view(const float *proj, const float *world, const rm_viewport_t *vp, const float *eye, float znear,
		float exposure, unsigned nlights, unsigned show, rm_rtdir_view_t *out)
{
	rm_rts_view_t s;

	memset(out, 0, sizeof(*out));

	/* the shadows' view: the same inverse, viewport, eye and depth bias, so the passes find the same points */
	if (!rm_rts_view(proj, world, vp, eye, znear, &s))
	{
		return 0;
	}

	memcpy(out->inv, s.inv, sizeof(out->inv));
	memcpy(out->vp, s.vp, sizeof(out->vp));
	memcpy(out->eye, s.eye, sizeof(out->eye));
	out->bias_k = s.bias_k;
	out->exposure = exposure;
	out->nlights = nlights;
	out->show = show;
	return 1;
}

float
rm_rtdir_sky_scale(float v)
{
	if (!isfinite(v) || !(v > 0))
	{
		return 0;
	}

	return (v < MTL_RTSKY_SCALE_MAX) ? v : MTL_RTSKY_SCALE_MAX;
}

/* a channel of a term's colour: 0 for a value that is not finite or below 0 */
static float
rtdir_channel(float c)
{
	return (isfinite(c) && (c > 0)) ? c : 0;
}

void
rm_rtdir_view_open(rm_rtdir_view_t *v, const float *sky, float sky_scale, const float *sun_dir, const float *sun,
		unsigned frame)
{
	const float k = rm_rtdir_sky_scale(sky_scale);
	int i, dir_ok = sun_dir != NULL;

	for (i = 0; dir_ok && (i < 3); i++)
	{
		dir_ok = isfinite(sun_dir[i]);
	}

	for (i = 0; i < 3; i++)
	{
		v->sky[i] = sky ? rtdir_channel(rtdir_channel(sky[i]) * k) : 0;
		v->sun[i] = (sun && dir_ok) ? rtdir_channel(sun[i]) : 0;
		v->sun_dir[i] = dir_ok ? sun_dir[i] : 0;
	}

	v->sky[3] = v->sun[3] = v->sun_dir[3] = 0;
	v->frame = frame;
}

void
rm_rtdir_view_bounce(rm_rtdir_view_t *v, float scale)
{
	v->bounce[0] = rm_rtdir_bounce_scale(scale);
	v->bounce[1] = v->bounce[2] = v->bounce[3] = 0;
}

/* snprintf into buf: 1 when it fits, else 0 with buf empty */
static int
rtdir_put(int n, char *buf, size_t len)
{
	if ((n < 0) || ((size_t)n >= len))
	{
		buf[0] = '\0';
		return 0;
	}

	return 1;
}

int
rm_rtdir_stats_format(const rm_rtdir_stats_t *s, int nlights, int fixed, char *buf, size_t len)
{
	char ms[32];

	if (!len)
	{
		return 0;
	}

	if (s->ms >= 0)
	{
		snprintf(ms, sizeof(ms), "%.3f", s->ms);
	}
	else
	{
		snprintf(ms, sizeof(ms), "-");
	}

	return rtdir_put(snprintf(buf, len, "ref_metal: rt direct: frame %lu: %lu pixels, %lu world, %d lights, "
			"%llu in range, %llu shadow rays (%.2f a world pixel), %llu lit, %lu pixels past the bound (%d rays, %d lights), "
			"fit %lu/%lu over %lu samples, exposure %.4f (%s), %s ms", s->frame, s->pixels, s->world, nlights,
			s->inrange, s->rays, s->world ? (double)s->rays / (double)s->world : 0.0, s->lit, s->capped,
			MTL_RTDIR_MAX_RAYS, MTL_RTDIR_MAX_TRACED, s->fit_lm, s->fit_raw, s->fit_n, (double)s->exposure,
			fixed ? "r_rt_direct_exposure" : "fit", ms), buf, len);
}

int
rm_rtdir_temporal_format(const rm_rtdir_stats_t *s, char *buf, size_t len)
{
	char ms[32], rej[96] = "";

	if (!len)
	{
		return 0;
	}

	if (s->tms >= 0)
	{
		snprintf(ms, sizeof(ms), "%.3f", s->tms);
	}
	else
	{
		snprintf(ms, sizeof(ms), "-");
	}

	/* TASK246 slice 2: RT7's rejections under r_rt_stats 2, of the world pixels rm_rtp_temporal judges */
	if (s->counted && s->world)
	{
		snprintf(rej, sizeof(rej), ", rejected %lu of %lu (%.3f %%)", s->rejected, s->world,
				100.0 * (double)s->rejected / (double)s->world);
	}
	else if (s->counted)
	{
		snprintf(rej, sizeof(rej), ", rejected %lu of 0", s->rejected);
	}

	return rtdir_put(snprintf(buf, len, "ref_metal: rt direct temporal: frame %lu: %s ms" "%s", s->frame, ms, rej), buf, len);
}

int
rm_rtdir_open_format(const rm_rtdir_stats_t *s, char *buf, size_t len)
{
	if (!len)
	{
		return 0;
	}

	return rtdir_put(snprintf(buf, len, "ref_metal: rt direct sky: frame %lu: %lu world, %lu sky rays (%lu reached the sky), "
			"%lu sun rays (%lu lit), %lu bounce rays (%lu read a lightmap), at most %d rays a pixel", s->frame, s->world,
			s->sky_rays, s->sky_hits, s->sun_rays, s->sun_lit, s->bounce_rays, s->bounce_hits, (int)MTL_RTSKY_PIXEL_RAYS),
			buf, len);
}

float
rm_rtdir_bounce_scale(float v)
{
	if (!isfinite(v) || !(v > 0))
	{
		return 0;
	}

	return (v < MTL_RTSKY_BOUNCE_MAX) ? v : MTL_RTSKY_BOUNCE_MAX;
}

/* an albedo channel as a record's byte: 0 for a value that is not finite or below 0, 255 at 1 and above */
static unsigned
rtdir_albedo_byte(float a)
{
	if (!isfinite(a) || !(a > 0))
	{
		return 0;
	}

	return (a >= 1) ? 255u : (unsigned)(a * 255.0f + 0.5f);
}

long
rm_rtdir_bounce_table(const rm_surfrec_t *recs, long nrecs, const float (*albedo)[3], unsigned *out,
		unsigned long ntris)
{
	const unsigned none = mtl_rtsky_brec_pack(0, 0, 0, MTL_RTSKY_NOLM);
	unsigned long k, lit = 0;
	long s;

	if (!out || (ntris == 0))
	{
		return -1;
	}

	for (k = 0; k < ntris; k++)
	{
		out[k] = none;
	}

	for (s = 0; recs && albedo && (s < nrecs); s++)
	{
		const rm_surfrec_t *r = &recs[s];
		const unsigned long first = r->first_index, n = r->num_indices;
		const int nolm = (r->texflags & (RM_TEX_SKY | RM_TEX_WARP | RM_TEX_TRANS33 | RM_TEX_TRANS66)) ||
			(r->lm_slice < 0) || (r->lm_slice >= (int)MTL_RTSKY_NOLM);
		unsigned w;

		/* the face's triangles: whole, inside the buffer */
		if ((first % 3) || (n % 3) || (first / 3 > ntris) || (n / 3 > ntris - first / 3))
		{
			continue;
		}

		w = mtl_rtsky_brec_pack(rtdir_albedo_byte(albedo[s][0]), rtdir_albedo_byte(albedo[s][1]),
				rtdir_albedo_byte(albedo[s][2]), nolm ? MTL_RTSKY_NOLM : (unsigned)r->lm_slice);

		for (k = 0; k < n / 3; k++)
		{
			out[first / 3 + k] = w;
		}

		lit += nolm ? 0 : n / 3;
	}

	return (long)lit;
}

int
rm_rtdir_map_format(const char *map, const rm_rtdir_pack_t *p, char *buf, size_t len)
{
	if (!len)
	{
		return 0;
	}

	return rtdir_put(snprintf(buf, len, "ref_metal: rt direct: %s: %ld lights uploaded (%ld dark, %ld spotlights "
			"without a target, %ld past the cap left out, %ld brighter than %d held to it)", map ? map : "?", p->kept,
			p->dark, p->untargeted, p->over, p->clamped, (int)RM_RTDIR_MAX_INTENSITY), buf, len);
}

int
rm_rtdir_emit_format(const char *map, const rm_rtdir_emitpack_t *p, char *buf, size_t len)
{
	if (!len)
	{
		return 0;
	}

	return rtdir_put(snprintf(buf, len, "ref_metal: rt direct: %s: %ld emissive faces uploaded (%ld not the world's, "
			"%ld shapeless, %ld below qrad3's direct light, %ld of an unread texture, %ld past the cap of %d left out, "
			"%ld held to the intensity cap)", map ? map : "?", p->kept, p->bmodel, p->shapeless, p->dim, p->unread,
			p->over, RM_RTDIR_MAX_EMITTERS, p->clamped), buf, len);
}

/* ---- the lights by world cell (TASK414) ------------------------------------------------- */

/* a light's reach with its margin, 0 for one the kernel's test never passes */
static double
rm_rtdir_grid_reach(const rm_rtdir_light_t *l)
{
	const double i = (double)l->pos[3];
	double r;

	if (!(i > 0.0) || !isfinite(l->pos[0]) || !isfinite(l->pos[1]) || !isfinite(l->pos[2]))
	{
		return 0.0;
	}

	/* rm_rtdir_pack keeps no such light; the kernel's test would pass it everywhere */
	if (!isfinite(i))
	{
		return 1e30;
	}

	r = (l->spot[3] == MTL_RTDIR_EMITTER) ? sqrt(i / (double)MTL_RTDIR_EMIT_CUT) : i;
	return r * 1.001 + 0.25;
}

/* the cells along one axis that [lo, hi] meets, held to 0 .. n - 1; 0 when it meets none */
static int
rm_rtdir_grid_span(double lo, double hi, double org, double cell, unsigned n, unsigned *a, unsigned *b)
{
	const double fa = floor((lo - org) / cell), fb = floor((hi - org) / cell);

	if (!(fb >= 0.0) || !(fa < (double)n))
	{
		return 0;
	}

	*a = (fa > 0.0) ? (unsigned)fa : 0u;
	*b = (fb < (double)(n - 1u)) ? (unsigned)fb : n - 1u;
	return 1;
}

/* the square of the distance from c to the nearest point of [lo, lo + cell] */
static double
rm_rtdir_grid_gap2(double c, double lo, double cell)
{
	const double d = (c < lo) ? lo - c : ((c > lo + cell) ? c - (lo + cell) : 0.0);

	return d * d;
}

/* ---- the lights a cell can see (TASK421) ------------------------------------------------ */

typedef unsigned long long rm_rtdir_word_t;

struct rm_rtdir_see_s
{
	long nclusters;
	size_t row;                 /* words a row */
	rm_rtdir_word_t *bits;      /* nclusters rows: bit b of row a, b counts as seen from a */
	rm_rtdir_box_t *leaf;
	long nleafs;
	struct rm_rtdir_wnode_s *wall;  /* the tree's nodes (rm_rtdir_see_walls), NULL without */
	long nwall, cwall;
};

/* a node of the tree as the walls read it: its plane and, each side, a node's index or one of the two below */
#define RM_RTDIR_W_OPEN (-1)    /* nothing that blocks */
#define RM_RTDIR_W_SOLID (-2)   /* a solid region */

typedef struct rm_rtdir_wnode_s
{
	double n[3], d;
	int child[2];
} rm_rtdir_wnode_t;

static int
rm_rtdir_see_bit(const rm_rtdir_word_t *row, long b)
{
	return (int)((row[b >> 6] >> (b & 63)) & 1u);
}

/* a |= b over n words; 1 when a changed */
static int
rm_rtdir_see_or(rm_rtdir_word_t *a, const rm_rtdir_word_t *b, size_t n)
{
	rm_rtdir_word_t d = 0;
	size_t i;

	for (i = 0; i < n; i++)
	{
		d |= b[i] & ~a[i];
		a[i] |= b[i];
	}

	return d != 0;
}

/* 1 when the boxes meet, a made m larger on every side; 0 for a box with a value that is not a number */
static int
rm_rtdir_see_meet(const rm_rtdir_box_t *a, const float *lo, const float *hi, double m)
{
	int k;

	for (k = 0; k < 3; k++)
	{
		if (!((double)a->lo[k] - m <= (double)hi[k]) || !((double)a->hi[k] + m >= (double)lo[k]))
		{
			return 0;
		}
	}

	return 1;
}

void
rm_rtdir_see_free(rm_rtdir_see_t *see)
{
	if (see)
	{
		free(see->bits);
		free(see->leaf);
		free(see->wall);
		free(see);
	}
}

int
rm_rtdir_see_pair(const rm_rtdir_see_t *see, long a, long b)
{
	if (!see || (a < 0) || (b < 0) || (a >= see->nclusters) || (b >= see->nclusters))
	{
		return 1;
	}

	return rm_rtdir_see_bit(see->bits + (size_t)a * see->row, b) || rm_rtdir_see_bit(see->bits + (size_t)b * see->row, a);
}

rm_rtdir_see_t *
rm_rtdir_see_build(long nclusters, rm_rtdir_pvs_fn pvs, void *ctx, const rm_rtdir_box_t *leaf, long nleafs,
		const rm_rtdir_box_t *pass, long npass)
{
	rm_rtdir_see_t *see;
	rm_rtdir_word_t *across = NULL, *wet = NULL, *group = NULL, *t = NULL;
	unsigned char *raw = NULL;
	unsigned long joins = 0;
	size_t row, bytes;
	long a, b, i, f;
	int ok = 0, any = 0, step;

	if ((nclusters < 1) || (nclusters > RM_RTDIR_SEE_CLUSTERS) || !pvs || (nleafs < 1) || !leaf || (npass < 0) ||
		(npass && !pass))
	{
		return NULL;
	}

	see = calloc(1, sizeof(*see));

	if (!see)
	{
		return NULL;
	}

	row = ((size_t)nclusters + 63) / 64;
	bytes = ((size_t)nclusters + 7) / 8;
	see->nclusters = nclusters;
	see->row = row;
	see->nleafs = nleafs;
	see->bits = calloc((size_t)nclusters * row, sizeof(*see->bits));
	see->leaf = malloc((size_t)nleafs * sizeof(*see->leaf));
	raw = malloc(bytes);
	group = calloc(row * 3, sizeof(*group));

	if (!see->bits || !see->leaf || !raw || !group)
	{
		goto done;
	}

	wet = group + row;
	t = group + 2 * row;
	memcpy(see->leaf, leaf, (size_t)nleafs * sizeof(*leaf));

	/* the map's rows, each cluster seen from itself */
	for (a = 0; a < nclusters; a++)
	{
		rm_rtdir_word_t *r = see->bits + (size_t)a * row;

		memset(raw, 0, bytes);

		if (!pvs(ctx, a, raw, bytes))
		{
			goto done;
		}

		for (b = 0; b < nclusters; b++)
		{
			if (raw[b >> 3] & (1u << (b & 7)))
			{
				r[b >> 6] |= (rm_rtdir_word_t)1 << (b & 63);
			}
		}

		r[a >> 6] |= (rm_rtdir_word_t)1 << (a & 63);
	}

	/* in either direction */
	for (a = 0; a < nclusters; a++)
	{
		for (b = a + 1; b < nclusters; b++)
		{
			rm_rtdir_word_t *ra = see->bits + (size_t)a * row, *rb = see->bits + (size_t)b * row;

			if (rm_rtdir_see_bit(ra, b) || rm_rtdir_see_bit(rb, a))
			{
				ra[b >> 6] |= (rm_rtdir_word_t)1 << (b & 63);
				rb[a >> 6] |= (rm_rtdir_word_t)1 << (a & 63);
			}
		}
	}

	/* across[a]: the clusters at a face a ray passes that a is at too; wet: the clusters with any */
	for (f = 0; f < npass; f++)
	{
		int n = 0;

		memset(group, 0, row * sizeof(*group));

		for (i = 0; i < nleafs; i++)
		{
			const long c = leaf[i].cluster;

			if ((c >= 0) && (c < nclusters) && rm_rtdir_see_meet(&leaf[i], pass[f].lo, pass[f].hi, RM_RTDIR_SEE_NEAR))
			{
				n += !rm_rtdir_see_bit(group, c);
				group[c >> 6] |= (rm_rtdir_word_t)1 << (c & 63);
			}
		}

		if (n < 2)
		{
			continue;
		}

		if (!across)
		{
			across = calloc((size_t)nclusters * row, sizeof(*across));

			if (!across)
			{
				goto done;
			}
		}

		for (a = 0; a < nclusters; a++)
		{
			if (rm_rtdir_see_bit(group, a))
			{
				if (++joins > RM_RTDIR_SEE_ROWS)
				{
					goto done;
				}

				rm_rtdir_see_or(across + (size_t)a * row, group, row);
			}
		}

		rm_rtdir_see_or(wet, group, row);
		any = 1;
	}

	/*
	 * A ray passes at most RM_RTDIR_SEE_PASSES such faces: that many times, a row takes in what the clusters
	 * across a face from any cluster of the row see. In place, so a step may reach further than one face: more
	 * seen, never less.
	 */
	for (step = 0; any && (step < RM_RTDIR_SEE_PASSES); step++)
	{
		int grew = 0;

		for (a = 0; a < nclusters; a++)
		{
			rm_rtdir_word_t *r = see->bits + (size_t)a * row;
			size_t w;

			memset(t, 0, row * sizeof(*t));

			for (w = 0; w < row; w++)
			{
				rm_rtdir_word_t m = r[w] & wet[w];

				for (b = (long)w * 64; m; m >>= 1, b++)
				{
					if (m & 1u)
					{
						if (++joins > RM_RTDIR_SEE_ROWS)
						{
							goto done;
						}

						rm_rtdir_see_or(t, across + (size_t)b * row, row);
					}
				}
			}

			for (w = 0; w < row; w++)
			{
				rm_rtdir_word_t m = t[w];

				for (b = (long)w * 64; m; m >>= 1, b++)
				{
					if ((m & 1u) && (b != a))
					{
						if (++joins > RM_RTDIR_SEE_ROWS)
						{
							goto done;
						}

						grew |= rm_rtdir_see_or(r, see->bits + (size_t)b * row, row);
					}
				}
			}
		}

		if (!grew)
		{
			break;
		}
	}

	ok = 1;

done:
	free(across);
	free(group);
	free(raw);

	if (!ok)
	{
		rm_rtdir_see_free(see);
		return NULL;
	}

	return see;
}

/* ---- the walls between a cell and a light (TASK421) ---- */

/* the tree under node into see->wall, depth levels down: the index of its node, or what a leaf is; -3 when the nodes pass the bound */
static int
rm_rtdir_wall_read(rm_rtdir_see_t *see, rm_rtdir_tree_t *tree, const void *node, int depth)
{
	rm_rtdir_node_t nd;
	int at, k, c;

	if (!node || (depth > RM_RTDIR_WALL_DEPTH))
	{
		return RM_RTDIR_W_OPEN;
	}

	tree->read(node, &nd);

	if (nd.leaf)
	{
		return (nd.contents & RM_RTDIR_CONTENTS_SOLID) ? RM_RTDIR_W_SOLID : RM_RTDIR_W_OPEN;
	}

	if (see->nwall >= RM_RTDIR_WALL_NODES)
	{
		return -3;
	}

	if (see->nwall >= see->cwall)
	{
		const long want = see->cwall ? 2 * see->cwall : 4096;
		rm_rtdir_wnode_t *more = realloc(see->wall, (size_t)want * sizeof(*see->wall));

		if (!more)
		{
			return -3;
		}

		see->wall = more;
		see->cwall = want;
	}

	at = (int)see->nwall++;

	for (k = 0; k < 3; k++)
	{
		see->wall[at].n[k] = (double)nd.normal[k];
	}

	see->wall[at].d = (double)nd.dist;

	for (k = 0; k < 2; k++)
	{
		c = rm_rtdir_wall_read(see, tree, nd.child[k], depth + 1);

		if (c == -3)
		{
			return -3;
		}

		see->wall[at].child[k] = c;
	}

	/* both sides solid, or both open: the node's own space is one such region (convex, as every node's) */
	if ((see->wall[at].child[0] < 0) && (see->wall[at].child[0] == see->wall[at].child[1]) && (at == see->nwall - 1) &&
		(depth > 0))
	{
		see->nwall--;
		return see->wall[at].child[0];
	}

	/* a plane that is not a number parts nothing: both sides open */
	if (!isfinite(see->wall[at].d) || !isfinite(see->wall[at].n[0]) || !isfinite(see->wall[at].n[1]) ||
		!isfinite(see->wall[at].n[2]))
	{
		see->wall[at].n[0] = see->wall[at].n[1] = see->wall[at].n[2] = see->wall[at].d = 0.0;
		see->wall[at].child[0] = see->wall[at].child[1] = RM_RTDIR_W_OPEN;
	}

	return at;
}

int
rm_rtdir_see_walls(rm_rtdir_see_t *see, rm_rtdir_tree_t *tree, const float (*behind)[3], long nbehind)
{
	long i;
	int root;

	if (!see || !tree || !tree->read || !tree->root || (nbehind < 0) || (nbehind && !behind))
	{
		return 0;
	}

	free(see->wall);
	see->wall = NULL;
	see->nwall = see->cwall = 0;
	root = rm_rtdir_wall_read(see, tree, tree->root, 0);

	if ((root != 0) || (see->nwall < 1))
	{
		free(see->wall);
		see->wall = NULL;
		see->nwall = see->cwall = 0;
		return 0;
	}

	/* the region behind a face a ray passes is no wall */
	for (i = 0; i < nbehind; i++)
	{
		int at = 0, depth;

		for (depth = 0; depth <= RM_RTDIR_WALL_DEPTH + 1; depth++)
		{
			rm_rtdir_wnode_t *w = &see->wall[at];
			const double f = w->n[0] * (double)behind[i][0] + w->n[1] * (double)behind[i][1] +
				w->n[2] * (double)behind[i][2] - w->d;
			const int side = !(f >= 0.0);

			if (w->child[side] < 0)
			{
				if (isfinite(f))
				{
					w->child[side] = RM_RTDIR_W_OPEN;
				}

				break;
			}

			at = w->child[side];
		}
	}

	return 1;
}

/* one box against one light: the box's centre and corners, the light */
typedef struct
{
	const rm_rtdir_wnode_t *wall;
	double a[3], l[3], c[8][3];
	int solid;                  /* the centre's way met a solid region */
	unsigned long work;
} rm_rtdir_shaft_t;

/* the most corners a piece of a cross-section may have; one with more counts as not solid */
#define RM_RTDIR_WALL_POLY 32

/* the part of the n-cornered convex piece p on one side of w (back: within RM_RTDIR_WALL_BAND in front of it too; else as far behind) into q; its corners */
static int
rm_rtdir_wall_clip(const rm_rtdir_wnode_t *w, const double (*p)[3], int n, int back, double (*q)[3])
{
	int i, k, m = 0;

	for (i = 0; i < n; i++)
	{
		const double *u = p[i], *v = p[(i + 1) % n];
		const double fu = w->n[0] * u[0] + w->n[1] * u[1] + w->n[2] * u[2] - w->d;
		const double fv = w->n[0] * v[0] + w->n[1] * v[1] + w->n[2] * v[2] - w->d;
		/* kept while e >= 0 */
		const double eu = back ? RM_RTDIR_WALL_BAND - fu : fu + RM_RTDIR_WALL_BAND;
		const double ev = back ? RM_RTDIR_WALL_BAND - fv : fv + RM_RTDIR_WALL_BAND;

		if (eu >= 0.0)
		{
			if (m >= RM_RTDIR_WALL_POLY)
			{
				return -1;
			}

			memcpy(q[m++], u, 3 * sizeof(double));
		}

		if ((eu >= 0.0) != (ev >= 0.0))
		{
			const double t = eu / (eu - ev);

			if (m >= RM_RTDIR_WALL_POLY)
			{
				return -1;
			}

			for (k = 0; k < 3; k++)
			{
				q[m][k] = u[k] + (v[k] - u[k]) * t;
			}

			m++;
		}
	}

	return m;
}

/* 1 when every point of the convex piece p (n corners) is in a solid region of the tree under node */
static int
rm_rtdir_wall_solid(rm_rtdir_shaft_t *sh, int node, const double (*p)[3], int n, int depth)
{
	double q[RM_RTDIR_WALL_POLY][3];
	const rm_rtdir_wnode_t *w;
	int side;

	if (node == RM_RTDIR_W_SOLID)
	{
		return 1;
	}

	if ((node < 0) || (depth > RM_RTDIR_WALL_DEPTH) || (sh->work > RM_RTDIR_WALL_WORK))
	{
		return 0;
	}

	w = &sh->wall[node];
	sh->work += 2UL * (unsigned long)n;

	/* each side that holds a part of the piece, the plane's band counted to both */
	for (side = 0; side < 2; side++)
	{
		const int m = rm_rtdir_wall_clip(w, p, n, side, q);

		if (m < 0)
		{
			return 0;
		}

		if ((m >= 1) && !rm_rtdir_wall_solid(sh, w->child[side], (const double (*)[3])q, m, depth + 1))
		{
			return 0;
		}
	}

	return 1;
}

/*
 * 1 when the box's shadow on a plane is solid: the plane of node enter through the point at share tm of the
 * centre's way, the light 2 units beyond it at least and the box's corners on its other side. The ways from the
 * box's points to the light cross that plane in the six four-cornered pieces its sides are thrown on; with each
 * piece in solid regions, every way holds a solid point more than a ray's last unit short of the light.
 */
static int
rm_rtdir_shaft_cross(rm_rtdir_shaft_t *sh, int enter, double tm)
{
	static const unsigned char face[6][4] = {
		{ 0, 2, 6, 4 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 5, 7, 6 }
	};
	const rm_rtdir_wnode_t *w = &sh->wall[enter];
	const double len = sqrt(w->n[0] * w->n[0] + w->n[1] * w->n[1] + w->n[2] * w->n[2]);
	double q[8][3], d, gl;
	int i, k, f;

	if (!(len > 0.0))
	{
		return 0;
	}

	d = 0.0;

	for (k = 0; k < 3; k++)
	{
		d += w->n[k] * (sh->a[k] + (sh->l[k] - sh->a[k]) * tm);
	}

	gl = w->n[0] * sh->l[0] + w->n[1] * sh->l[1] + w->n[2] * sh->l[2] - d;
	sh->work += 9;

	if (!(fabs(gl) >= 2.0 * len))
	{
		return 0;
	}

	for (i = 0; i < 8; i++)
	{
		const double g = w->n[0] * sh->c[i][0] + w->n[1] * sh->c[i][1] + w->n[2] * sh->c[i][2] - d;
		double t;

		/* the corner on the other side than the light, a band off the plane at least */
		if (!((gl > 0.0) ? (g <= -RM_RTDIR_WALL_BAND * len) : (g >= RM_RTDIR_WALL_BAND * len)))
		{
			return 0;
		}

		t = g / (g - gl);

		for (k = 0; k < 3; k++)
		{
			q[i][k] = sh->c[i][k] + (sh->l[k] - sh->c[i][k]) * t;
		}
	}

	for (f = 0; f < 6; f++)
	{
		double p[4][3];

		for (i = 0; i < 4; i++)
		{
			memcpy(p[i], q[face[f][i]], sizeof(p[i]));
		}

		if (!rm_rtdir_wall_solid(sh, 0, (const double (*)[3])p, 4, 0))
		{
			return 0;
		}
	}

	return 1;
}

/*
 * The centre's way from share t0 to t1 down the tree at node, enter the node whose plane it crossed at t0 (below
 * 0: none): 1 when the box's shadow is solid on that plane half way through a solid region the way meets.
 */
static int
rm_rtdir_shaft_node(rm_rtdir_shaft_t *sh, int node, double t0, double t1, int enter, int depth)
{
	const rm_rtdir_wnode_t *w;
	double f0, f1, g0, g1, tm;
	int s0, s1;

	if (node == RM_RTDIR_W_SOLID)
	{
		sh->solid = 1;
		return (enter >= 0) && (t1 > t0) && rm_rtdir_shaft_cross(sh, enter, 0.5 * (t0 + t1));
	}

	if ((node < 0) || (depth > RM_RTDIR_WALL_DEPTH) || (sh->work > RM_RTDIR_WALL_WORK))
	{
		return 0;
	}

	w = &sh->wall[node];
	g0 = w->n[0] * sh->a[0] + w->n[1] * sh->a[1] + w->n[2] * sh->a[2] - w->d;
	g1 = w->n[0] * sh->l[0] + w->n[1] * sh->l[1] + w->n[2] * sh->l[2] - w->d;
	f0 = g0 + (g1 - g0) * t0;
	f1 = g0 + (g1 - g0) * t1;
	s0 = !(f0 >= 0.0);
	s1 = !(f1 >= 0.0);
	sh->work++;

	if (s0 == s1)
	{
		return rm_rtdir_shaft_node(sh, w->child[s0], t0, t1, enter, depth + 1);
	}

	tm = t0 + (t1 - t0) * (f0 / (f0 - f1));
	tm = (tm < t0) ? t0 : ((tm > t1) ? t1 : tm);
	return rm_rtdir_shaft_node(sh, w->child[s0], t0, tm, enter, depth + 1) ||
		rm_rtdir_shaft_node(sh, w->child[s1], tm, t1, node, depth + 1);
}

int
rm_rtdir_see_blocked(const rm_rtdir_see_t *see, const double *lo, const double *hi, const float *light,
		unsigned long *work)
{
	rm_rtdir_shaft_t sh;
	double l[3], d2 = 0.0;
	int i, k;

	if (!see || !see->wall || !lo || !hi || !light || !work)
	{
		return 0;
	}

	for (k = 0; k < 3; k++)
	{
		l[k] = (double)light[k];

		if (!isfinite(l[k]) || !isfinite(lo[k]) || !isfinite(hi[k]) || !(lo[k] <= hi[k]))
		{
			return 0;
		}
	}

	if (*work > RM_RTDIR_WALL_WORK)
	{
		return 0;
	}

	for (k = 0; k < 3; k++)
	{
		const double gap = (l[k] < lo[k]) ? lo[k] - l[k] : ((l[k] > hi[k]) ? l[k] - hi[k] : 0.0);

		d2 += gap * gap;
		sh.a[k] = 0.5 * (lo[k] + hi[k]);
		sh.l[k] = l[k];

		for (i = 0; i < 8; i++)
		{
			sh.c[i][k] = ((i >> k) & 1) ? hi[k] : lo[k];
		}
	}

	if (!(d2 > RM_RTDIR_WALL_NEAR * RM_RTDIR_WALL_NEAR))
	{
		return 0;
	}

	sh.wall = see->wall;
	sh.solid = 0;
	sh.work = *work;
	i = rm_rtdir_shaft_node(&sh, 0, 0.0, 1.0, -1, 0);
	*work = sh.work;
	return i && (sh.work <= RM_RTDIR_WALL_WORK);
}

/* a grid's clusters by cell and its lights' clusters, for one build */
typedef struct
{
	const rm_rtdir_see_t *see;
	unsigned *first;        /* cells + 1: a cell's clusters are clus[first[c]] up to first[c + 1] */
	unsigned *clus;
	unsigned char *all;     /* a cell: 1 when it lists every light in reach */
	unsigned *lfirst;       /* n + 1: a light's clusters, in lclus */
	unsigned *lclus;
	unsigned char *levery;  /* a light: 1 when every cell in reach lists it */
	unsigned char *sees;    /* scratch, a cluster: 1 when the light at hand is seen from it */
	unsigned char *memo;    /* the walls' answers of the counting pass, in its order, for the pass that writes */
	unsigned long nmemo, cmemo, rmemo;
	int nomemo;             /* a note could not be kept: no light is left out for a wall from there on */
	unsigned long work, seen;
} rm_rtdir_cellsee_t;

static void
rm_rtdir_cellsee_free_cells(rm_rtdir_cellsee_t *cs)
{
	free(cs->first);
	free(cs->clus);
	free(cs->all);
	cs->first = cs->clus = NULL;
	cs->all = NULL;
}

static void
rm_rtdir_cellsee_free(rm_rtdir_cellsee_t *cs)
{
	rm_rtdir_cellsee_free_cells(cs);
	free(cs->lfirst);
	free(cs->lclus);
	free(cs->levery);
	free(cs->sees);
	free(cs->memo);
	memset(cs, 0, sizeof(*cs));
}

/* the lights' clusters: of the leaves within RM_RTDIR_SEE_NEAR of each; 0 without memory */
static int
rm_rtdir_cellsee_lights(rm_rtdir_cellsee_t *cs, const rm_rtdir_light_t *l, long n)
{
	const rm_rtdir_see_t *see = cs->see;
	unsigned long at = 0;
	int fill;
	long i, k;

	cs->lfirst = calloc((size_t)n + 1, sizeof(*cs->lfirst));
	cs->levery = calloc((size_t)n + 1, 1);
	cs->sees = malloc((size_t)see->nclusters);

	if (!cs->lfirst || !cs->levery || !cs->sees)
	{
		return 0;
	}

	for (fill = 0; fill < 2; fill++)
	{
		at = 0;

		for (i = 0; i < n; i++)
		{
			int found = 0;

			cs->lfirst[i] = (unsigned)at;

			for (k = 0; k < see->nleafs; k++)
			{
				const rm_rtdir_box_t *b = &see->leaf[k];

				if (!rm_rtdir_see_meet(b, l[i].pos, l[i].pos, RM_RTDIR_SEE_NEAR))
				{
					continue;
				}

				found = 1;

				if ((b->cluster < 0) || (b->cluster >= see->nclusters))
				{
					cs->levery[i] = 1;
					continue;
				}

				if (fill)
				{
					cs->lclus[at] = (unsigned)b->cluster;
				}

				at++;
			}

			if (!found || !isfinite(l[i].pos[0]) || !isfinite(l[i].pos[1]) || !isfinite(l[i].pos[2]))
			{
				cs->levery[i] = 1;
			}
		}

		cs->lfirst[n] = (unsigned)at;

		if (!fill)
		{
			if (at > RM_RTDIR_SEE_REFS)
			{
				return 0;
			}

			cs->lclus = malloc((at + 1) * sizeof(*cs->lclus));

			if (!cs->lclus)
			{
				return 0;
			}
		}
	}

	return 1;
}

/* the clusters of each cell of the grid: of the leaves within RM_RTDIR_SEE_MARGIN of it; 0 when they cannot be listed */
static int
rm_rtdir_cellsee_cells(rm_rtdir_cellsee_t *cs, const double *org, double cell, const unsigned *dim)
{
	const rm_rtdir_see_t *see = cs->see;
	const unsigned long cells = (unsigned long)dim[0] * dim[1] * dim[2];
	unsigned long at = 0, c;
	int fill;
	long k;

	rm_rtdir_cellsee_free_cells(cs);
	cs->first = calloc(cells + 2, sizeof(*cs->first));
	cs->all = calloc(cells + 1, 1);

	if (!cs->first || !cs->all)
	{
		return 0;
	}

	for (fill = 0; fill < 2; fill++)
	{
		for (k = 0; k < see->nleafs; k++)
		{
			const rm_rtdir_box_t *b = &see->leaf[k];
			unsigned lo[3], hi[3], x, y, z;

			if (!rm_rtdir_grid_span(b->lo[0] - RM_RTDIR_SEE_MARGIN, b->hi[0] + RM_RTDIR_SEE_MARGIN, org[0], cell, dim[0],
					&lo[0], &hi[0]) ||
				!rm_rtdir_grid_span(b->lo[1] - RM_RTDIR_SEE_MARGIN, b->hi[1] + RM_RTDIR_SEE_MARGIN, org[1], cell, dim[1],
					&lo[1], &hi[1]) ||
				!rm_rtdir_grid_span(b->lo[2] - RM_RTDIR_SEE_MARGIN, b->hi[2] + RM_RTDIR_SEE_MARGIN, org[2], cell, dim[2],
					&lo[2], &hi[2]))
			{
				continue;
			}

			for (z = lo[2]; z <= hi[2]; z++)
			{
				for (y = lo[1]; y <= hi[1]; y++)
				{
					for (x = lo[0]; x <= hi[0]; x++)
					{
						c = x + dim[0] * (y + (unsigned long)dim[1] * z);

						if ((b->cluster < 0) || (b->cluster >= see->nclusters))
						{
							cs->all[c] = 1;
							continue;
						}

						if (fill)
						{
							cs->clus[cs->first[c]] = (unsigned)b->cluster;
						}
						else if (++at > RM_RTDIR_SEE_REFS)
						{
							return 0;
						}

						cs->first[c]++;
					}
				}
			}
		}

		if (!fill)
		{
			unsigned long sum = 0;

			cs->clus = malloc((at + 1) * sizeof(*cs->clus));

			if (!cs->clus)
			{
				return 0;
			}

			/* the counts become each cell's cursor */
			for (c = 0; c < cells; c++)
			{
				const unsigned n = cs->first[c];

				cs->all[c] = cs->all[c] || !n;
				cs->first[c] = (unsigned)sum;
				sum += n;
			}

			cs->first[cells] = (unsigned)sum;
		}
	}

	/* the cursors, each at its cell's end, back to its start */
	for (c = cells; c > 0; c--)
	{
		cs->first[c] = cs->first[c - 1];
	}

	cs->first[0] = 0;
	return 1;
}

/* the light i at hand: sees[c] for every cluster c */
static void
rm_rtdir_cellsee_light(rm_rtdir_cellsee_t *cs, long i)
{
	const rm_rtdir_see_t *see = cs->see;
	unsigned q;
	long c;

	memset(cs->sees, 0, (size_t)see->nclusters);

	for (q = cs->lfirst[i]; q < cs->lfirst[i + 1]; q++)
	{
		const long b = (long)cs->lclus[q];
		const rm_rtdir_word_t *rb = see->bits + (size_t)b * see->row;

		for (c = 0; c < see->nclusters; c++)
		{
			cs->sees[c] |= (unsigned char)(rm_rtdir_see_bit(rb, c) || rm_rtdir_see_bit(see->bits + (size_t)c * see->row, b));
		}
	}
}

/* 1 when the map's visibility lets cell c see the light at hand (i), or the cell or the light is one it says nothing of */
static int
rm_rtdir_cellsee_lists(const rm_rtdir_cellsee_t *cs, long i, unsigned long c)
{
	unsigned q;

	if (cs->levery[i] || cs->all[c])
	{
		return 1;
	}

	for (q = cs->first[c]; q < cs->first[c + 1]; q++)
	{
		if (cs->sees[cs->clus[q]])
		{
			return 1;
		}
	}

	return 0;
}

/*
 * 1 when the walls hide light l from the whole of the cell at lo (its box RM_RTDIR_SEE_MARGIN larger). The
 * counting pass (fill 0) asks and notes the answer; the writing pass reads the notes in the same order.
 */
static int
rm_rtdir_cellsee_walled(rm_rtdir_cellsee_t *cs, const rm_rtdir_light_t *l, const double *lo, double cell, int fill)
{
	double a[3], b[3];
	int k, r;

	if (!cs->see->wall)
	{
		return 0;
	}

	if (fill)
	{
		return (cs->rmemo < cs->nmemo) ? cs->memo[cs->rmemo++] : 0;
	}

	for (k = 0; k < 3; k++)
	{
		a[k] = lo[k] - RM_RTDIR_SEE_MARGIN;
		b[k] = lo[k] + cell + RM_RTDIR_SEE_MARGIN;
	}

	r = rm_rtdir_see_blocked(cs->see, a, b, l->pos, &cs->work);

	if (!cs->nomemo && (cs->nmemo >= cs->cmemo))
	{
		const unsigned long want = cs->cmemo ? cs->cmemo * 2 : 65536;
		unsigned char *m = realloc(cs->memo, want);

		cs->nomemo = !m;
		cs->memo = m ? m : cs->memo;
		cs->cmemo = m ? want : cs->cmemo;
	}

	/* no note: the writing pass reads "not hidden" from here on, so this pass says the same */
	if (cs->nomemo)
	{
		return 0;
	}

	cs->memo[cs->nmemo++] = (unsigned char)r;
	return r;
}

/*
 * One pass over the lights and the cells each can reach: count[c] grows
 * by one a light (out NULL), or the light's index is written at out[count[c]++].
 * With cs, only in the cells that can see the light (TASK421); *reach
 * counts the cells in reach either way. Returns the lights listed, or
 * max + 1 as soon as they pass max.
 */
static unsigned long
rm_rtdir_grid_pass(const rm_rtdir_light_t *l, long n, const double *org, double cell, const unsigned *dim,
		unsigned *count, unsigned *out, unsigned long max, rm_rtdir_cellsee_t *cs, unsigned long *reach)
{
	unsigned long refs = 0;
	long i;

	*reach = 0;

	if (cs)
	{
		cs->seen = 0;
		cs->rmemo = 0;

		if (!out)
		{
			cs->nmemo = 0;
			cs->nomemo = 0;
			cs->work = 0;
		}
	}

	for (i = 0; i < n; i++)
	{
		const double r = rm_rtdir_grid_reach(&l[i]);
		unsigned a[3], b[3], x, y, z;

		if (!(r > 0.0) || !rm_rtdir_grid_span(l[i].pos[0] - r, l[i].pos[0] + r, org[0], cell, dim[0], &a[0], &b[0]) ||
			!rm_rtdir_grid_span(l[i].pos[1] - r, l[i].pos[1] + r, org[1], cell, dim[1], &a[1], &b[1]) ||
			!rm_rtdir_grid_span(l[i].pos[2] - r, l[i].pos[2] + r, org[2], cell, dim[2], &a[2], &b[2]))
		{
			continue;
		}

		if (cs && !cs->levery[i])
		{
			rm_rtdir_cellsee_light(cs, i);
		}

		for (z = a[2]; z <= b[2]; z++)
		{
			const double dz = rm_rtdir_grid_gap2(l[i].pos[2], org[2] + z * cell, cell);

			for (y = a[1]; y <= b[1]; y++)
			{
				const double dy = dz + rm_rtdir_grid_gap2(l[i].pos[1], org[1] + y * cell, cell);

				for (x = a[0]; x <= b[0]; x++)
				{
					const unsigned c = x + dim[0] * (y + dim[1] * z);

					if (dy + rm_rtdir_grid_gap2(l[i].pos[0], org[0] + x * cell, cell) > r * r)
					{
						continue;
					}

					(*reach)++;

					if (cs)
					{
						const int sees = rm_rtdir_cellsee_lists(cs, i, c);
						const double lo[3] = { org[0] + x * cell, org[1] + y * cell, org[2] + z * cell };

						if (!sees)
						{
							continue;
						}

						cs->seen++;

						if (!cs->all[c] && rm_rtdir_cellsee_walled(cs, &l[i], lo, cell, out != NULL))
						{
							continue;
						}
					}

					if (out)
					{
						out[count[c]] = (unsigned)i;
					}

					count[c]++;

					if (++refs > max)
					{
						return refs;
					}
				}
			}
		}
	}

	return refs;
}

unsigned *
rm_rtdir_grid_build(const rm_rtdir_light_t *l, long n, unsigned long *words)
{
	return rm_rtdir_grid_build_see(l, n, NULL, words, NULL);
}

unsigned *
rm_rtdir_grid_build_see(const rm_rtdir_light_t *l, long n, const rm_rtdir_see_t *see, unsigned long *words,
		rm_rtdir_gridstat_t *st)
{
	double lo[3] = { 0.0, 0.0, 0.0 }, hi[3] = { 0.0, 0.0, 0.0 }, org[3], cell = RM_RTDIR_GRID_CELL;
	unsigned dim[3] = { 1u, 1u, 1u }, *count, *out;
	unsigned long cells, refs, at, total, reach = 0;
	rm_rtdir_cellsee_t cs, *use = NULL;
	float forg[3], inv;
	int any = 0, a;
	long i;

	memset(&cs, 0, sizeof(cs));

	if (st)
	{
		memset(st, 0, sizeof(*st));
	}

	if (!words || (n < 0) || (n > RM_RTDIR_MAX_UPLOAD) || ((n > 0) && !l))
	{
		return NULL;
	}

	/* TASK421: the lights' clusters; without them, as without see */
	if (see && (n > 0))
	{
		cs.see = see;
		use = &cs;

		if (!rm_rtdir_cellsee_lights(&cs, l, n))
		{
			rm_rtdir_cellsee_free(&cs);
			use = NULL;
		}
	}
	/* the box of every reach, held to the bound: what lies outside it is the last cell's */
	for (i = 0; i < n; i++)
	{
		const double r = rm_rtdir_grid_reach(&l[i]);

		for (a = 0; (r > 0.0) && (a < 3); a++)
		{
			const double c = (double)l[i].pos[a];
			const double p = (c - r < -RM_RTDIR_GRID_BOUND) ? -RM_RTDIR_GRID_BOUND : c - r;
			const double q = (c + r > RM_RTDIR_GRID_BOUND) ? RM_RTDIR_GRID_BOUND : c + r;

			if (!(p < q))
			{
				continue;
			}

			lo[a] = (!any || (p < lo[a])) ? p : lo[a];
			hi[a] = (!any || (q > hi[a])) ? q : hi[a];
		}

		any = any || (r > 0.0);
	}

	/* the origin is the float the kernel reads */
	for (a = 0; a < 3; a++)
	{
		forg[a] = (float)lo[a];
		org[a] = (double)forg[a];
	}

	for (;; cell *= 2.0)
	{
		cells = 1;

		for (a = 0; a < 3; a++)
		{
			const double d = ceil((hi[a] - org[a]) / cell);

			dim[a] = (d > (double)RM_RTDIR_GRID_AXIS) ? 0u : ((d >= 1.0) ? (unsigned)d : 1u);
			cells *= dim[a];
		}

		if (!cells || (cells > RM_RTDIR_GRID_CELLS))
		{
			continue;
		}

		count = calloc(cells + 2, sizeof(*count));

		if (!count)
		{
			rm_rtdir_cellsee_free(&cs);
			return NULL;
		}

		/* the clusters of this grid's cells; when they cannot be listed, every light in reach */
		if (use && !rm_rtdir_cellsee_cells(&cs, org, cell, dim))
		{
			rm_rtdir_cellsee_free(&cs);
			use = NULL;
		}

		refs = rm_rtdir_grid_pass(l, n, org, cell, dim, count, NULL, RM_RTDIR_GRID_REFS, use, &reach);

		/* one cell holds at most every light, which is within the bound */
		if ((refs <= RM_RTDIR_GRID_REFS) || (cells == 1))
		{
			break;
		}

		free(count);
	}

	total = MTL_RTDIR_GRID_HEAD + cells + 2 + refs + (unsigned long)n;
	out = malloc(total * sizeof(*out));

	if (!out)
	{
		free(count);
		rm_rtdir_cellsee_free(&cs);
		return NULL;
	}

	inv = (float)(1.0 / cell);
	memcpy(&out[0], forg, sizeof(forg));
	memcpy(&out[3], &inv, sizeof(inv));
	out[4] = dim[0];
	out[5] = dim[1];
	out[6] = dim[2];
	out[7] = 0u;

	/* each cell's first word, then the count becomes the cell's cursor for the second pass */
	at = MTL_RTDIR_GRID_HEAD + cells + 2;

	for (i = 0; (unsigned long)i < cells; i++)
	{
		const unsigned c = count[i];

		out[MTL_RTDIR_GRID_HEAD + i] = (unsigned)at;
		count[i] = (unsigned)at;
		at += c;
	}

	/* the cell of every light, and the end of it */
	out[MTL_RTDIR_GRID_HEAD + cells] = (unsigned)at;
	out[MTL_RTDIR_GRID_HEAD + cells + 1] = (unsigned)(at + (unsigned long)n);
	rm_rtdir_grid_pass(l, n, org, cell, dim, count, out, RM_RTDIR_GRID_REFS, use, &reach);

	for (i = 0; i < n; i++)
	{
		out[at + i] = (unsigned)i;
	}

	if (st)
	{
		st->cells = cells;
		st->reach = reach;
		st->seen = use ? cs.seen : reach;
		st->listed = refs;
		st->work = use ? cs.work : 0;
		st->used = use != NULL;
	}

	free(count);
	rm_rtdir_cellsee_free(&cs);
	*words = total;
	return out;
}
