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
	return name && (!strcmp(name, "models/objects/r_explode/tris.md2") ||
		!strcmp(name, "models/objects/r_explode2/tris.md2"));
}

const rm_burst_file_t rm_burst_files[] = {
	{ NULL, 0, 0 }
};

int
rm_burst_file(const char *name, long size, unsigned long long sum)
{
	(void)name;
	(void)size;
	(void)sum;
	return 0;
}

int
rm_burst_takes(int flags, int has_skin, const char *name, int own)
{
	(void)own;

	if (!(flags & RM_RF_FULLBRIGHT) || has_skin ||
		(flags & (RM_RF_WEAPONMODEL | RM_RF_DEPTHHACK | RM_RF_BEAM | RM_RF_SHELLS)))
	{
		return 0;
	}

	return rm_burst_model(name);
}

int
rm_burst_order(const float *dist, int n, int *order)
{
	(void)dist;
	(void)n;
	(void)order;
	return 0;
}

int
rm_burst_crossed(const float *from, const float *to, const void *verts, long stride, int n)
{
	(void)from;
	(void)to;
	(void)verts;
	(void)stride;
	(void)n;
	return 0;
}

int
rm_burst_side(int crossed)
{
	(void)crossed;
	return RM_BURST_BEHIND;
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
}
