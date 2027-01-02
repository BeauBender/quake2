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
 * The rules of r_burst (header/rm_burst.h), with no engine in them: which
 * entity is a burst, how old it is, where its ellipsoid stands, what is
 * drawn for it. tests/metal/rm_burst_test.c holds them.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#include "header/rm_burst.h"
#include "common/mtl_shader_math.h"
#include "common/mtl_burst_math.h"

int
rm_burst_on(int look, float value)
{
	return look && (value != 0.0f) && (value == value);
}

int
rm_burst_model(const char *name)
{
	if (name && !strcmp(name, "models/objects/explode/tris.md2"))
	{
		return RM_BURST_HIT;
	}

	if (name && !strcmp(name, "models/objects/flash/tris.md2"))
	{
		return RM_BURST_FLASH;
	}

	return name && (!strcmp(name, "models/objects/r_explode/tris.md2") ||
		!strcmp(name, "models/objects/r_explode2/tris.md2"));
}

/*
 * The game's own files of the two models, by size and rm_md5_sum of their
 * bytes (64-bit FNV-1a): the original game's, which its patch and its
 * packs do not replace, and Ground Zero's larger one. Names, sizes and
 * sums; nothing of the files themselves.
 */
const rm_burst_file_t rm_burst_files[] = {
	{ "models/objects/r_explode/tris.md2", 37464, 0xa9076fa45c13b442ull },
	{ "models/objects/r_explode2/tris.md2", 37464, 0x7ea400a281a8e056ull },
	{ "models/objects/explode/tris.md2", 2596, 0x2e114286b85d230dull },   /* TASK461: the ball of a bolt's hit, the original game's */
	{ "models/objects/flash/tris.md2", 2020, 0xdd4b7fa7f750b354ull },     /* TASK461: the flash, the original game's */
	{ NULL, 0, 0 }
};

int
rm_burst_file(const char *name, long size, unsigned long long sum)
{
	const rm_burst_file_t *f;

	if (!name || (size <= 0))
	{
		return 0;
	}

	for (f = rm_burst_files; f->name; f++)
	{
		if ((f->size == size) && (f->sum == sum) && !strcmp(f->name, name))
		{
			return 1;
		}
	}

	return 0;
}

int
rm_burst_takes(int flags, int has_skin, const char *name, int own)
{
	/* TASK461: the ball of a bolt's hit is lit by the room for the blaster and bright for the addons' bolts */
	if (rm_burst_model(name) == RM_BURST_HIT)
	{
		return (own && !has_skin && !(flags & (RM_RF_WEAPONMODEL | RM_RF_DEPTHHACK | RM_RF_BEAM | RM_RF_SHELLS))) ?
			RM_BURST_HIT : 0;
	}

	if (!(flags & RM_RF_FULLBRIGHT) || has_skin ||
		(flags & (RM_RF_WEAPONMODEL | RM_RF_DEPTHHACK | RM_RF_BEAM | RM_RF_SHELLS)))
	{
		return 0;
	}

	return own && rm_burst_model(name);
}

int
rm_burst_order(const float *dist, int n, int *order)
{
	int i, k;

	if (!dist || !order || (n <= 0) || (n > RM_BURST_MAX))
	{
		return 0;
	}

	/* by insertion, which keeps two of one distance in the list's order; the list is short */
	for (i = 0; i < n; i++)
	{
		const float d = isfinite(dist[i]) ? dist[i] : INFINITY;

		for (k = i; k > 0; k--)
		{
			const float before = isfinite(dist[order[k - 1]]) ? dist[order[k - 1]] : INFINITY;

			if (before >= d)
			{
				break;
			}

			order[k] = order[k - 1];
		}

		order[k] = i;
	}

	return n;
}

int
rm_burst_crossed(const float *from, const float *to, const void *verts, long stride, int n)
{
	const unsigned char *at = (const unsigned char *)verts;
	double nrm[3] = { 0.0, 0.0, 0.0 }, p[3], d0 = 0.0, d1 = 0.0, t;
	float a[3], b[3];
	int i, k;

	if (!from || !to || !verts || (n < 3) || (stride < (long)sizeof(a)))
	{
		return 0;
	}

	for (k = 0; k < 3; k++)
	{
		if (!isfinite(from[k]) || !isfinite(to[k]))
		{
			return 0;
		}
	}

	/* the face's normal by its area along each axis (Newell), which no order of the corners and no corner in a line upsets */
	for (i = 0; i < n; i++)
	{
		memcpy(a, at + (size_t)i * (size_t)stride, sizeof(a));
		memcpy(b, at + (size_t)((i + 1) % n) * (size_t)stride, sizeof(b));

		if (!isfinite(a[0]) || !isfinite(a[1]) || !isfinite(a[2]))
		{
			return 0;
		}

		nrm[0] += ((double)a[1] - (double)b[1]) * ((double)a[2] + (double)b[2]);
		nrm[1] += ((double)a[2] - (double)b[2]) * ((double)a[0] + (double)b[0]);
		nrm[2] += ((double)a[0] - (double)b[0]) * ((double)a[1] + (double)b[1]);
	}

	if (!(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2] > 1.0e-12))
	{
		return 0;
	}

	/* the two ends on different sides of the face's plane: an end in the plane is not through it */
	memcpy(a, at, sizeof(a));

	for (k = 0; k < 3; k++)
	{
		d0 += nrm[k] * ((double)from[k] - (double)a[k]);
		d1 += nrm[k] * ((double)to[k] - (double)a[k]);
	}

	if (!(((d0 > 0.0) && (d1 < 0.0)) || ((d0 < 0.0) && (d1 > 0.0))))
	{
		return 0;
	}

	t = d0 / (d0 - d1);

	for (k = 0; k < 3; k++)
	{
		p[k] = (double)from[k] + ((double)to[k] - (double)from[k]) * t;
	}

	/* where the way meets the plane is on the inner side of every edge */
	for (i = 0; i < n; i++)
	{
		double e[3], w[3];

		memcpy(a, at + (size_t)i * (size_t)stride, sizeof(a));
		memcpy(b, at + (size_t)((i + 1) % n) * (size_t)stride, sizeof(b));

		for (k = 0; k < 3; k++)
		{
			e[k] = (double)b[k] - (double)a[k];
			w[k] = p[k] - (double)a[k];
		}

		if ((e[1] * w[2] - e[2] * w[1]) * nrm[0] + (e[2] * w[0] - e[0] * w[2]) * nrm[1] +
			(e[0] * w[1] - e[1] * w[0]) * nrm[2] < 0.0)
		{
			return 0;
		}
	}

	return 1;
}

int
rm_burst_side(int crossed)
{
	return (crossed > 0) ? RM_BURST_BEHIND : RM_BURST_BEFORE;
}

int
rm_burst_when(int side, int denoised)
{
	return (denoised && (side == RM_BURST_BEFORE)) ? RM_BURST_LATE : side;
}

/* the length of a frame's name without its trailing digits, at most 16 */
static int
rm_burst_stem(const unsigned char *name)
{
	int n = 0;

	while ((n < 16) && name[n])
	{
		n++;
	}

	while ((n > 0) && (name[n - 1] >= '0') && (name[n - 1] <= '9'))
	{
		n--;
	}

	return n;
}

static int
rm_burst_same(const unsigned char *a, const unsigned char *b)
{
	const int n = rm_burst_stem(a);

	return (n > 0) && (n == rm_burst_stem(b)) && !memcmp(a, b, (size_t)n);
}

int
rm_burst_run(const unsigned char *names, long stride, int n, int f, int *index, int *count)
{
	const unsigned char *at;
	int lo, hi;

	if (!names || (stride < 16) || (n <= 0) || (f < 0) || (f >= n) || !index || !count)
	{
		return 0;
	}

	at = names + (size_t)f * (size_t)stride;

	for (lo = f; (lo > 0) && rm_burst_same(at, names + (size_t)(lo - 1) * (size_t)stride); lo--)
	{
	}

	for (hi = f; (hi + 1 < n) && rm_burst_same(at, names + (size_t)(hi + 1) * (size_t)stride); hi++)
	{
	}

	*index = f - lo;
	*count = hi - lo + 1;
	return *count > 1;
}

int
rm_burst_shape(const float *scale, const float *translate, const float *oldscale, const float *oldtranslate,
		float backlerp, const float *origin, const float (*axis)[3], float frames, float run, rm_burst_t *out)
{
	float mid[3];
	int i, k;

	if (!scale || !translate || !oldscale || !oldtranslate || !origin || !axis || !out || !isfinite(backlerp) ||
		!isfinite(frames) || !isfinite(run) || !(run > 0.0f))
	{
		return 0;
	}

	backlerp = mtl_clamp01(backlerp);

	for (i = 0; i < 3; i++)
	{
		const float h = 127.5f * scale[i], oh = 127.5f * oldscale[i];
		const float half = h + (oh - h) * backlerp;
		const float c = translate[i] + h, oc = oldtranslate[i] + oh;

		mid[i] = c + (oc - c) * backlerp;

		if (!isfinite(half) || !isfinite(mid[i]) || !isfinite(origin[i]) || !(half >= 0.0f) ||
			(half > RM_BURST_MAX_HALF) || (fabsf(mid[i]) > RM_BURST_MAX_HALF))
		{
			return 0;
		}

		/* never flat: a ball of two units at the least */
		out->half[i] = half * MTL_BURST_GROW + 2.0f;
	}

	for (i = 0; i < 3; i++)
	{
		for (k = 0; k < 3; k++)
		{
			if (!isfinite(axis[i][k]))
			{
				return 0;
			}

			out->axis[i][k] = axis[i][k];
		}
	}

	for (k = 0; k < 3; k++)
	{
		out->centre[k] = origin[k] + mid[0] * axis[0][k] + mid[1] * axis[1][k] + mid[2] * axis[2][k];
	}

	out->age = ((frames > 0.0f) ? frames : 0.0f) * 0.1f;
	out->life = run * 0.1f;
	out->seed = 0;
	out->hit = 0;
	out->tint = 0;
	return 1;
}

int
rm_burst_hit_dir(float pitch, float yaw, float *dir)
{
	/* bytedirs[0] (src/common/shared/shared.c), which MSG_WriteDir writes for a direction without a length */
	static const float none[3] = { -0.525731f, 0.0f, 0.850651f };
	const float p = pitch * 0.017453292f, y = yaw * 0.017453292f;
	float d[3];
	int k;

	if (!dir || !isfinite(pitch) || !isfinite(yaw))
	{
		return 0;
	}

	d[0] = sinf(p) * cosf(y);
	d[1] = sinf(p) * sinf(y);
	d[2] = cosf(p);

	if ((fabsf(d[0] - none[0]) < 1.0e-3f) && (fabsf(d[1] - none[1]) < 1.0e-3f) && (fabsf(d[2] - none[2]) < 1.0e-3f))
	{
		return 0;
	}

	for (k = 0; k < 3; k++)
	{
		dir[k] = d[k];
	}

	return 1;
}

int
rm_burst_hit(const float *origin, const float *normal, int kind, int skin, float frames, rm_burst_t *out)
{
	const int free_ = (kind == RM_BURST_HIT_FREE);
	float n[3], t[3], len;
	int k, least = 0;

	if (!origin || !normal || !out || !isfinite(frames))
	{
		return 0;
	}

	len = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);

	if (!isfinite(len) || !(len > 1.0e-6f) || !isfinite(origin[0]) || !isfinite(origin[1]) || !isfinite(origin[2]))
	{
		return 0;
	}

	for (k = 0; k < 3; k++)
	{
		n[k] = normal[k] / len;
		least = (fabsf(n[k]) < fabsf(n[least])) ? k : least;
	}

	/* two directions along the face: the first is square to the normal and to the axis the normal has least of */
	t[0] = t[1] = t[2] = 0.0f;
	t[least] = 1.0f;
	out->axis[0][0] = t[1] * n[2] - t[2] * n[1];
	out->axis[0][1] = t[2] * n[0] - t[0] * n[2];
	out->axis[0][2] = t[0] * n[1] - t[1] * n[0];
	len = sqrtf(out->axis[0][0] * out->axis[0][0] + out->axis[0][1] * out->axis[0][1] + out->axis[0][2] * out->axis[0][2]);

	for (k = 0; k < 3; k++)
	{
		out->axis[0][k] /= len;
		out->axis[2][k] = n[k];
		out->centre[k] = origin[k];
	}

	out->axis[1][0] = n[1] * out->axis[0][2] - n[2] * out->axis[0][1];
	out->axis[1][1] = n[2] * out->axis[0][0] - n[0] * out->axis[0][2];
	out->axis[1][2] = n[0] * out->axis[0][1] - n[1] * out->axis[0][0];
	out->half[0] = out->half[1] = MTL_HIT_REACH * (free_ ? MTL_HIT_FREE_REACH : 1.0f);
	out->half[2] = MTL_HIT_HIGH * (free_ ? MTL_HIT_FREE_HIGH : 1.0f);
	out->age = ((frames > 0.0f) ? frames : 0.0f) * 0.1f;
	out->life = MTL_HIT_LIFE;
	out->seed = 0;
	out->hit = free_ ? RM_BURST_HIT_FREE : RM_BURST_HIT_FACE;
	out->tint = ((skin == 1) || (skin == 2)) ? skin : 0;
	return 1;
}

int
rm_burst_flash(const float *origin, const float *normal, float frames, rm_burst_t *out)
{
	if (!rm_burst_hit(origin, normal, RM_BURST_HIT_FREE, 0, frames * 3.0f, out))
	{
		return 0;
	}

	out->tint = 3;
	return 1;
}

unsigned
rm_burst_seed(const float *origin, float yaw)
{
	unsigned h = 0x9e3779b9u, w[4];
	float f[4];
	int i;

	f[0] = origin[0];
	f[1] = origin[1];
	f[2] = origin[2];
	f[3] = yaw;
	memcpy(w, f, sizeof(w));

	for (i = 0; i < 4; i++)
	{
		h ^= w[i] + 0x7f4a7c15u + (h << 6) + (h >> 2);
		h *= 0x2c1b3c6du;
		h ^= h >> 15;
	}

	return h;
}

int
rm_burst_box(const rm_burst_t *b, const float *eye, rm_avert_t *v, unsigned short *idx, int *ni)
{
	/* the two other axes of each, so that the four corners go around the face */
	static const int other[3][2] = { { 1, 2 }, { 2, 0 }, { 0, 1 } };
	static const float corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	float rel[3];
	int i, s, c, k, nv = 0;

	if (!b || !eye || !v || !idx || !ni)
	{
		return 0;
	}

	*ni = 0;

	for (k = 0; k < 3; k++)
	{
		rel[k] = eye[k] - b->centre[k];
	}

	for (i = 0; i < 3; i++)
	{
		const float d = rel[0] * b->axis[i][0] + rel[1] * b->axis[i][1] + rel[2] * b->axis[i][2];

		for (s = -1; s <= 1; s += 2)
		{
			/* the face at s along axis i looks away from the eye when the eye is behind its plane */
			if (!((float)s * d - b->half[i] < 0.0f))
			{
				continue;
			}

			for (c = 0; c < 4; c++)
			{
				rm_avert_t *o = &v[nv + c];
				const float u = corner[c][0] * b->half[other[i][0]], w = corner[c][1] * b->half[other[i][1]];

				memset(o, 0, sizeof(*o));

				for (k = 0; k < 3; k++)
				{
					o->color[k] = (float)s * b->half[i] * b->axis[i][k] + u * b->axis[other[i][0]][k] +
						w * b->axis[other[i][1]][k];
					o->pos[k] = b->centre[k] + o->color[k];
				}

				o->pos[3] = 1.0f;
				o->color[3] = 1.0f;
			}

			idx[*ni + 0] = (unsigned short)nv;
			idx[*ni + 1] = (unsigned short)(nv + 1);
			idx[*ni + 2] = (unsigned short)(nv + 2);
			idx[*ni + 3] = (unsigned short)nv;
			idx[*ni + 4] = (unsigned short)(nv + 2);
			idx[*ni + 5] = (unsigned short)(nv + 3);
			*ni += 6;
			nv += 4;
		}
	}

	return nv;
}

void
rm_burst_uniform(const rm_burst_t *b, const float *eye, const float *fwd, const float *light, float strength,
		rm_burst_u_t *u)
{
	float *rows[3];
	int i, k;

	memset(u, 0, sizeof(*u));
	rows[0] = u->m0;
	rows[1] = u->m1;
	rows[2] = u->m2;

	for (i = 0; i < 3; i++)
	{
		for (k = 0; k < 3; k++)
		{
			rows[i][k] = b->axis[i][k] / b->half[i];
		}
	}

	for (k = 0; k < 3; k++)
	{
		u->eye[k] = eye[k] - b->centre[k];
		u->fwd[k] = fwd[k];
		u->light[k] = mtl_clamp01(light[k]);
	}

	u->eye[3] = b->age;
	u->fwd[3] = b->life;
	u->light[3] = ((strength > 0.0f) && (strength < 16.0f)) ? strength : 1.0f;
	/* axis 2 is up: a box that is taller than wide is a column's */
	u->col = mtl_burst_column((b->half[0] > b->half[1]) ? b->half[0] : b->half[1], b->half[2]);
	u->seed = b->seed;
	/* TASK461: what the fragment function draws, the fire (0) or the light of a hit, and in which colour */
	u->m0[3] = (float)b->hit;
	u->m1[3] = (float)b->tint;
}
