/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin baked finer from its painting and its model (TASK460,
 * docs/runbook/TASK460.md, header/rm_skin.h): no engine state, run by
 * tests/metal/rm_skin_test.c. Nothing here knows a weapon: the rows of
 * rm_skinpure.c say which pictures and where the hands are.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_skin.h"

#define F RM_SKIN_FINE
#define BAKE_PAD 8              /* fine texels that a piece is carried past its border */
#define BAKE_FAR 1.0e9f
#define BAKE_EDGE_LO 0.55f      /* two faces that meet at this angle (radians between their normals) are no edge yet: a round thing of flat strips */
#define BAKE_EDGE_HI 1.2f       /* and at this one a whole edge */
#define BAKE_EDGE_FOLD 2.9f     /* from here on a sheet's two sides back to back: no edge */
#define BAKE_WEAR 1.4f          /* how far from an edge its wear reaches at the most, in texels of the painting */
#define BAKE_DIRT 2.5f          /* and a corner's dirt */
#define BAKE_STRETCH 14.0f      /* how many times longer than wide a brushed grain is */
#define BAKE_SCRATCH 45.0f      /* and a scratch */
#define BAKE_RELIEF 2.0f        /* the height of the painting's own specks, in fine texels from black to white against the mean about them */
#define BAKE_CHIP 1.1f          /* how deep a chip of the coat is, in fine texels */

typedef struct
{
	const unsigned char *rgba;
	const rm_skin_tri_t *tris;
	const rm_skin_box_t *boxes;
	int w, h, nt, W, H;
	float unit;              /* the model's units to a texel of the painting: the median of the triangles */
	float (*nrm)[3];         /* nt: each triangle's normal, outward */
	float (*side)[3];        /* nt: the edge at each side: above 0 it stands out, below 0 a corner, 0 flat, smooth or open */
	float (*axis)[4];        /* nt: the way the triangle's piece runs, and how round the piece is */
	int *piece;              /* nt */
	int *tri;                /* W * H: the triangle a fine texel is of, past its piece's border too; -1 the ground */
	int *pc;                 /* W * H: its piece */
	unsigned char *in;       /* W * H: 1 where a triangle holds the fine texel, 0 where its piece is only carried there */
	int *own;                /* w * h: the piece a texel of the painting is of, -1 none */
	unsigned char *mat;      /* w * h * 8: what the texel is: bare steel, brass, dull and warm, skin, and the brightness about it */
	float *dv, *dc;          /* W * H: the way to the nearest edge and corner within the piece, in fine texels */
	float *height;           /* W * H, in fine texels */
	unsigned char *base;     /* W * H * 3: the painting alone, made finer */
	unsigned char *colour, *slope;
} bake_t;

static float
bake_sat(float x)
{
	return (x > 0.0f) ? ((x < 1.0f) ? x : 1.0f) : 0.0f;
}

static float
bake_smooth(float a, float b, float x)
{
	const float t = bake_sat((x - a) / (b - a));

	return t * t * (3.0f - 2.0f * t);
}

/* smooth noise from 0 to 1 in space, one grain to a unit, from a number for each corner of its grid */
static float
bake_noise(float x, float y, float z)
{
	const float bx = floorf(x), by = floorf(y), bz = floorf(z);
	const int ix = (int)bx, iy = (int)by, iz = (int)bz;
	float fx = x - bx, fy = y - by, fz = z - bz, v[8];
	int i;

	for (i = 0; i < 8; i++)
	{
		unsigned int h = (unsigned int)(ix + (i & 1)) * 374761393u + (unsigned int)(iy + ((i >> 1) & 1)) * 668265263u +
			(unsigned int)(iz + (i >> 2)) * 2246822519u;

		h = (h ^ (h >> 13)) * 1274126177u;
		v[i] = (float)((h ^ (h >> 16)) & 0xffffu) * (1.0f / 65535.0f);
	}

	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	fz = fz * fz * (3.0f - 2.0f * fz);

	for (i = 0; i < 4; i++)
	{
		v[i] += (v[i + 4] - v[i]) * fz;
	}

	v[0] += (v[1] - v[0]) * fx;
	v[2] += (v[3] - v[2]) * fx;
	return v[0] + (v[2] - v[0]) * fy;
}

int
rm_skin_what(const rm_skin_box_t *b, int x, int y, const unsigned char *c)
{
	/* skin's colours: red over green over blue, not dark, the blue from 44 to 80 hundredths of the red (wood and brass have less, steel more) */
	const int warm = (c[0] >= c[1]) && (c[1] >= c[2]) && (c[0] >= 40) && (c[2] * 100 >= c[0] * 44) && (c[2] * 100 <= c[0] * 80);
	int what = RM_SKIN_BARE;

	for (; b && (b->what >= 0); b++)
	{
		if ((x >= b->x0) && (x <= b->x1) && (y >= b->y0) && (y <= b->y1) && (warm || !(b->what & RM_SKIN_WARM)))
		{
			what = b->what & 255;
		}
	}

	return what;
}

static void
bake_cross(const float *a, const float *b, float *out)
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

static float
bake_dot(const float *a, const float *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* a corner by its place, and a side by the two points at its ends */
typedef struct
{
	int q[3], at;
} bake_corner_t;

typedef struct
{
	int a, b, t, i;
} bake_edge_t;

static int
bake_corner_cmp(const void *a, const void *b)
{
	return memcmp(((const bake_corner_t *)a)->q, ((const bake_corner_t *)b)->q, sizeof(int) * 3);
}

static int
bake_edge_cmp(const void *a, const void *b)
{
	const bake_edge_t *x = a, *y = b;

	return (x->a != y->a) ? ((x->a < y->a) ? -1 : 1) : ((x->b != y->b) ? ((x->b < y->b) ? -1 : 1) : 0);
}

static int
bake_float_cmp(const void *a, const void *b)
{
	const float x = *(const float *)a, y = *(const float *)b;

	return (x < y) ? -1 : (x > y);
}

static int
bake_root(int *up, int i)
{
	while (up[i] != i)
	{
		up[i] = up[up[i]];
		i = up[i];
	}

	return i;
}

/* the model alone: the normals, each side's edge, the pieces, each piece's way, the unit. 0 when memory is short */
static int
bake_mesh(bake_t *b)
{
	const int nt = b->nt, nc = nt * 3;
	bake_corner_t *cn = malloc((size_t)nc * sizeof(*cn));
	bake_edge_t *ed = malloc((size_t)nc * sizeof(*ed));
	int *pt = malloc((size_t)nc * sizeof(*pt));
	float *units = malloc((size_t)nt * sizeof(*units));
	double *acc = calloc((size_t)nt, sizeof(double) * 13);   /* for each piece: area, the middle (3), the products (6), the normals' sum (3) */
	float lo[3] = { BAKE_FAR, BAKE_FAR, BAKE_FAR }, hi[3] = { -BAKE_FAR, -BAKE_FAR, -BAKE_FAR }, mid[3], span = 0.0f;
	double volume = 0.0;
	int t, i, k, n = 0, nu = 0;

	if (!cn || !ed || !pt || !units || !acc)
	{
		free(cn);
		free(ed);
		free(pt);
		free(units);
		free(acc);
		return 0;
	}

	for (t = 0; t < nt; t++)
	{
		for (i = 0; i < 3; i++)
		{
			for (k = 0; k < 3; k++)
			{
				const float v = b->tris[t].pos[i][k];

				lo[k] = (v < lo[k]) ? v : lo[k];
				hi[k] = (v > hi[k]) ? v : hi[k];
			}
		}
	}

	for (k = 0; k < 3; k++)
	{
		mid[k] = (lo[k] + hi[k]) * 0.5f;
		span = (hi[k] - lo[k] > span) ? hi[k] - lo[k] : span;
	}

	span = (span > 0.0f) ? span : 1.0f;

	/* corners at one place are one point */
	for (t = 0; t < nt; t++)
	{
		for (i = 0; i < 3; i++)
		{
			for (k = 0; k < 3; k++)
			{
				cn[t * 3 + i].q[k] = (int)lrintf((b->tris[t].pos[i][k] - lo[k]) / span * 1048575.0f);
			}

			cn[t * 3 + i].at = t * 3 + i;
		}
	}

	qsort(cn, (size_t)nc, sizeof(*cn), bake_corner_cmp);

	for (i = 0; i < nc; i++)
	{
		n += (i > 0) && (bake_corner_cmp(cn + i - 1, cn + i) != 0);
		pt[cn[i].at] = n;
	}

	/* the normals by the winding, turned outward by the sign of the volume they enclose */
	for (t = 0; t < nt; t++)
	{
		const rm_skin_tri_t *tr = b->tris + t;
		float e1[3], e2[3], c[3], r[3][3], len, auv;

		for (k = 0; k < 3; k++)
		{
			e1[k] = tr->pos[1][k] - tr->pos[0][k];
			e2[k] = tr->pos[2][k] - tr->pos[0][k];

			for (i = 0; i < 3; i++)
			{
				r[i][k] = tr->pos[i][k] - mid[k];
			}
		}

		bake_cross(e1, e2, b->nrm[t]);
		len = sqrtf(bake_dot(b->nrm[t], b->nrm[t]));
		bake_cross(r[1], r[2], c);
		volume += (double)bake_dot(r[0], c);
		auv = fabsf((tr->uv[1][0] - tr->uv[0][0]) * (tr->uv[2][1] - tr->uv[0][1]) - (tr->uv[2][0] - tr->uv[0][0]) * (tr->uv[1][1] - tr->uv[0][1]));

		for (k = 0; k < 3; k++)
		{
			b->nrm[t][k] = (len > 0.0f) ? b->nrm[t][k] / len : 0.0f;
			b->side[t][k] = 0.0f;
		}

		if ((len > 0.0f) && (auv > 1.0e-3f))
		{
			units[nu++] = sqrtf(len / auv);
		}

		b->piece[t] = t;
	}

	if (volume < 0.0)
	{
		for (t = 0; t < nt; t++)
		{
			for (k = 0; k < 3; k++)
			{
				b->nrm[t][k] = -b->nrm[t][k];
			}
		}
	}

	qsort(units, (size_t)nu, sizeof(*units), bake_float_cmp);
	b->unit = (nu && (units[nu / 2] > 0.0f)) ? units[nu / 2] : 1.0f;

	/* sides between the same two points: two of them are an edge of the model */
	for (t = 0; t < nt; t++)
	{
		for (i = 0; i < 3; i++)
		{
			const int p = pt[t * 3 + i], q = pt[t * 3 + (i + 1) % 3];

			ed[t * 3 + i].a = (p < q) ? p : q;
			ed[t * 3 + i].b = (p < q) ? q : p;
			ed[t * 3 + i].t = t;
			ed[t * 3 + i].i = i;
		}
	}

	qsort(ed, (size_t)nc, sizeof(*ed), bake_edge_cmp);

	for (i = 0; i + 1 < nc; i++)
	{
		const bake_edge_t *x = ed + i, *y = ed + i + 1;
		const rm_skin_tri_t *tx = b->tris + x->t, *ty = b->tris + y->t;
		const float *ux0 = tx->uv[x->i], *ux1 = tx->uv[(x->i + 1) % 3], *uy0 = ty->uv[y->i], *uy1 = ty->uv[(y->i + 1) % 3];   /* the side's ends, which run the other way in the second triangle of a model wound one way */
		float d[3], c, angle, share, out;

		/* a side that two triangles share, and no third; a triangle with no area has no face to meet another */
		if (bake_edge_cmp(x, y) || (x->a == x->b) || ((i + 2 < nc) && !bake_edge_cmp(y, ed + i + 2)) ||
			((i > 0) && !bake_edge_cmp(ed + i - 1, x)) || !(bake_dot(b->nrm[x->t], b->nrm[x->t]) > 0.5f) ||
			!(bake_dot(b->nrm[y->t], b->nrm[y->t]) > 0.5f))
		{
			continue;
		}

		/* one piece where each end of the side is at one place of the painting for both triangles */
		if (pt[x->t * 3 + x->i] == pt[y->t * 3 + y->i])
		{
			const float *swap = uy0;

			uy0 = uy1;
			uy1 = swap;
		}

		if ((fabsf(ux0[0] - uy1[0]) + fabsf(ux0[1] - uy1[1]) + fabsf(ux1[0] - uy0[0]) + fabsf(ux1[1] - uy0[1])) < 0.05f)
		{
			b->piece[bake_root(b->piece, x->t)] = bake_root(b->piece, y->t);
		}

		c = bake_dot(b->nrm[x->t], b->nrm[y->t]);
		angle = acosf((c > 1.0f) ? 1.0f : ((c < -1.0f) ? -1.0f : c));

		for (k = 0; k < 3; k++)
		{
			d[k] = ty->pos[(y->i + 2) % 3][k] - tx->pos[x->i][k];
		}

		/* the other triangle's third corner behind this one's face: the edge stands out */
		out = bake_dot(b->nrm[x->t], d);
		share = (angle < BAKE_EDGE_FOLD) ? bake_smooth(BAKE_EDGE_LO, BAKE_EDGE_HI, angle) : 0.0f;
		b->side[x->t][x->i] = b->side[y->t][y->i] = (out < 0.0f) ? share : -share;
	}

	/* each piece's way: the longest axis of its triangles' middles, and how far round its normals go */
	for (t = 0; t < nt; t++)
	{
		const rm_skin_tri_t *tr = b->tris + t;
		double *a, c[3], area;
		float e1[3], e2[3], x[3];

		b->piece[t] = bake_root(b->piece, t);
		a = acc + (size_t)b->piece[t] * 13;

		for (k = 0; k < 3; k++)
		{
			e1[k] = tr->pos[1][k] - tr->pos[0][k];
			e2[k] = tr->pos[2][k] - tr->pos[0][k];
			c[k] = ((double)tr->pos[0][k] + tr->pos[1][k] + tr->pos[2][k]) / 3.0 - mid[k];
		}

		bake_cross(e1, e2, x);
		area = 0.5 * sqrt((double)bake_dot(x, x));
		a[0] += area;

		for (k = 0; k < 3; k++)
		{
			a[1 + k] += area * c[k];
			a[4 + k] += area * c[k] * c[k];
			a[7 + k] += area * c[k] * c[(k + 1) % 3];
			a[10 + k] += area * b->nrm[t][k];
		}
	}

	for (t = 0; t < nt; t++)
	{
		const double *a = acc + (size_t)b->piece[t] * 13;
		double m[3][3] = { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } }, v[3] = { 0.62, 0.54, 0.57 }, u[3], len;

		if (b->piece[t] != t)
		{
			continue;
		}

		for (k = 0; (k < 3) && (a[0] > 0.0); k++)
		{
			m[k][k] = a[4 + k] / a[0] - a[1 + k] * a[1 + k] / (a[0] * a[0]);
			m[k][(k + 1) % 3] = m[(k + 1) % 3][k] = a[7 + k] / a[0] - a[1 + k] * a[1 + (k + 1) % 3] / (a[0] * a[0]);
		}

		for (i = 0; (i < 32) && (a[0] > 0.0); i++)
		{
			for (k = 0; k < 3; k++)
			{
				u[k] = m[k][0] * v[0] + m[k][1] * v[1] + m[k][2] * v[2];
			}

			len = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);

			for (k = 0; (k < 3) && (len > 1.0e-20); k++)
			{
				v[k] = u[k] / len;
			}
		}

		len = sqrt(a[10] * a[10] + a[11] * a[11] + a[12] * a[12]);

		for (k = 0; k < 3; k++)
		{
			b->axis[t][k] = (float)v[k];
		}

		b->axis[t][3] = (a[0] > 0.0) ? (float)(1.0 - len / a[0]) : 0.0f;
	}

	for (t = 0; t < nt; t++)
	{
		memcpy(b->axis[t], b->axis[b->piece[t]], sizeof(b->axis[t]));
	}

	free(cn);
	free(ed);
	free(pt);
	free(units);
	free(acc);
	return 1;
}

/* where the fine place x, y (in the painting's texels) lies in triangle t: the three shares; 0 for a triangle with no area in the painting */
static int
bake_shares(const rm_skin_tri_t *tr, float x, float y, float *s)
{
	const float x0 = tr->uv[0][0], y0 = tr->uv[0][1], ax = tr->uv[1][0] - x0, ay = tr->uv[1][1] - y0, bx = tr->uv[2][0] - x0, by = tr->uv[2][1] - y0;
	const float det = ax * by - bx * ay;

	if (fabsf(det) < 1.0e-6f)
	{
		return 0;
	}

	s[1] = ((x - x0) * by - bx * (y - y0)) / det;
	s[2] = (ax * (y - y0) - (x - x0) * ay) / det;
	s[0] = 1.0f - s[1] - s[2];
	return 1;
}

/* which triangle each fine texel is of, which piece each texel of the painting, and the pieces carried past their borders */
static void
bake_raster(bake_t *b, int *list)
{
	static const int first[16][2] = { { 1, 1 }, { 2, 2 }, { 2, 1 }, { 1, 2 }, { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 }, { 0, 1 }, { 3, 1 }, { 0, 2 },
		{ 3, 2 }, { 0, 3 }, { 1, 3 }, { 2, 3 }, { 3, 3 } };
	const int W = b->W, H = b->H;
	int t, x, y, i, k, pass, n;

	for (i = 0; i < W * H; i++)
	{
		b->tri[i] = -1;
	}

	for (t = 0; t < b->nt; t++)
	{
		const rm_skin_tri_t *tr = b->tris + t;
		float lo[2] = { BAKE_FAR, BAKE_FAR }, hi[2] = { -BAKE_FAR, -BAKE_FAR }, s[3];
		int x0, x1, y0, y1;

		for (i = 0; i < 3; i++)
		{
			for (k = 0; k < 2; k++)
			{
				lo[k] = (tr->uv[i][k] < lo[k]) ? tr->uv[i][k] : lo[k];
				hi[k] = (tr->uv[i][k] > hi[k]) ? tr->uv[i][k] : hi[k];
			}
		}

		if (!(hi[0] >= 0.0f) || !(hi[1] >= 0.0f) || !(lo[0] <= (float)b->w) || !(lo[1] <= (float)b->h))
		{
			continue;
		}

		x0 = (lo[0] > 0.0f) ? (int)(lo[0] * F) : 0;
		y0 = (lo[1] > 0.0f) ? (int)(lo[1] * F) : 0;
		x1 = (hi[0] < (float)b->w) ? (int)(hi[0] * F) : W - 1;
		y1 = (hi[1] < (float)b->h) ? (int)(hi[1] * F) : H - 1;
		x1 = (x1 < W - 1) ? x1 : W - 1;
		y1 = (y1 < H - 1) ? y1 : H - 1;

		for (y = y0; y <= y1; y++)
		{
			for (x = x0; x <= x1; x++)
			{
				if ((b->tri[y * W + x] < 0) && bake_shares(tr, ((float)x + 0.5f) / F, ((float)y + 0.5f) / F, s) &&
					(s[0] >= -1.0e-3f) && (s[1] >= -1.0e-3f) && (s[2] >= -1.0e-3f))
				{
					b->tri[y * W + x] = t;
				}
			}
		}
	}

	for (i = 0; i < W * H; i++)
	{
		b->in[i] = b->tri[i] >= 0;
	}

	/* a texel of the painting is of the piece at its middle, or of one that reaches it at all */
	for (y = 0; y < b->h; y++)
	{
		for (x = 0; x < b->w; x++)
		{
			for (k = 0, t = -1; (k < 16) && (t < 0); k++)
			{
				t = b->tri[(y * F + first[k][1]) * W + x * F + first[k][0]];
			}

			b->own[y * b->w + x] = (t >= 0) ? b->piece[t] : -1;
		}
	}

	/* a fine texel of the ground beside a piece takes the triangle beside it, a texel a round, along the rows and columns first: the first round looks at every texel, the later ones about those of the round before */
	for (pass = 0, n = 0; pass < BAKE_PAD; pass++)
	{
		static const int about[8][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
		const int last = n, all = pass ? last * 8 : W * H;

		for (n = 0, i = 0; i < all; i++)
		{
			const int at = pass ? list[(i >> 3) * 2] : i;

			x = at % W + (pass ? about[i & 7][0] : 0);
			y = at / W + (pass ? about[i & 7][1] : 0);

			if ((x < 0) || (x >= W) || (y < 0) || (y >= H) || (b->tri[y * W + x] != -1))
			{
				continue;
			}

			for (k = 0, t = -1; (k < 8) && (t < 0); k++)
			{
				const int xx = x + about[k][0], yy = y + about[k][1];

				t = ((xx >= 0) && (xx < W) && (yy >= 0) && (yy < H)) ? b->tri[yy * W + xx] : -1;
			}

			/* marked, so that a round takes a texel once and gives nothing on before it ends */
			if (t >= 0)
			{
				b->tri[y * W + x] = -2;
				list[(W * H + n) * 2] = y * W + x;
				list[(W * H + n) * 2 + 1] = t;
				n++;
			}
		}

		for (i = 0; i < n; i++)
		{
			list[i * 2] = list[(W * H + i) * 2];
			list[i * 2 + 1] = list[(W * H + i) * 2 + 1];
			b->tri[list[i * 2]] = list[i * 2 + 1];
		}
	}

	for (i = 0; i < W * H; i++)
	{
		b->pc[i] = (b->tri[i] >= 0) ? b->piece[b->tri[i]] : -1;
	}
}

/* what each texel of the painting is, by the mean colour of its piece about it, and by the boxes */
static void
bake_materials(bake_t *b, int *count)
{
	const int w = b->w, h = b->h;
	int x, y, xx, yy, i;

	/* a piece most of whose texels the boxes call skin is skin all over: the dark between two fingers too */
	memset(count, 0, (size_t)b->nt * 2 * sizeof(*count));

	for (i = 0; i < w * h; i++)
	{
		if (b->own[i] >= 0)
		{
			count[b->own[i] * 2]++;
			count[b->own[i] * 2 + 1] += rm_skin_what(b->boxes, i % w, i / w, b->rgba + i * 4) == RM_SKIN_SOFT;
		}
	}

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			const int p = b->own[y * w + x];
			unsigned char *m = b->mat + (y * w + x) * 8;
			float c[3] = { 0.0f, 0.0f, 0.0f }, mx, mn, sat, val, warm, steel, brass, dull;
			int n = 0, soft = 0;

			memset(m, 0, 8);

			if (p < 0)
			{
				m[3] = 255;
				continue;
			}

			for (yy = (y > 0) ? y - 1 : 0; yy <= ((y < h - 1) ? y + 1 : y); yy++)
			{
				for (xx = (x > 0) ? x - 1 : 0; xx <= ((x < w - 1) ? x + 1 : x); xx++)
				{
					const unsigned char *t = b->rgba + (yy * w + xx) * 4;

					if (b->own[yy * w + xx] == p)
					{
						c[0] += t[0];
						c[1] += t[1];
						c[2] += t[2];
						n++;
						soft |= rm_skin_what(b->boxes, xx, yy, t) == RM_SKIN_SOFT;
					}
				}
			}

			for (i = 0; i < 3; i++)
			{
				c[i] /= 255.0f * (float)n;
			}

			mx = (c[0] > c[1]) ? ((c[0] > c[2]) ? c[0] : c[2]) : ((c[1] > c[2]) ? c[1] : c[2]);
			mn = (c[0] < c[1]) ? ((c[0] < c[2]) ? c[0] : c[2]) : ((c[1] < c[2]) ? c[1] : c[2]);
			sat = (mx > 0.0f) ? (mx - mn) / mx : 0.0f;
			val = mx;
			/* red over green over blue: brass where the green keeps up with the red, rust, wood and leather where it does not */
			warm = ((c[0] >= c[1]) && (c[1] >= c[2])) ? bake_smooth(0.28f, 0.45f, sat) : 0.0f;
			brass = warm * bake_smooth(0.66f, 0.76f, c[1] / ((c[0] > 0.0f) ? c[0] : 1.0f)) * bake_smooth(0.3f, 0.45f, val);
			dull = warm - brass;
			steel = (1.0f - bake_smooth(0.14f, 0.34f, sat)) * bake_smooth(0.14f, 0.34f, val);
			m[0] = (unsigned char)(steel * 255.0f + 0.5f);
			m[1] = (unsigned char)(brass * 255.0f + 0.5f);
			m[2] = (unsigned char)(dull * 255.0f + 0.5f);
			m[3] = (soft || (count[p * 2 + 1] * 2 > count[p * 2])) ? 255 : 0;
			m[4] = (unsigned char)((c[0] * 0.30f + c[1] * 0.59f + c[2] * 0.11f) * 255.0f + 0.5f);
		}
	}
}

/* the edges into the two maps of ways, then each way followed within its piece */
static void
bake_ways(bake_t *b)
{
	const int W = b->W, H = b->H;
	int t, i, k, x, y, pass;

	for (i = 0; i < W * H; i++)
	{
		b->dv[i] = b->dc[i] = BAKE_FAR;
	}

	for (t = 0; t < b->nt; t++)
	{
		for (i = 0; i < 3; i++)
		{
			const float share = fabsf(b->side[t][i]), *u0 = b->tris[t].uv[i], *u1 = b->tris[t].uv[(i + 1) % 3];
			const float x0 = u0[0] * F, y0 = u0[1] * F, dx = u1[0] * F - x0, dy = u1[1] * F - y0;
			const int steps = (int)(sqrtf(dx * dx + dy * dy) * 2.0f) + 1;
			float *map = (b->side[t][i] > 0.0f) ? b->dv : b->dc;

			if (!(share > 0.0f) || (steps > 16 * (W + H)))
			{
				continue;
			}

			/* a weak edge starts further off, so it reaches less far */
			for (k = 0; k <= steps; k++)
			{
				const float px = x0 + dx * (float)k / (float)steps, py = y0 + dy * (float)k / (float)steps;
				const int cx = (int)floorf(px), cy = (int)floorf(py);

				for (y = cy - 1; y <= cy + 1; y++)
				{
					for (x = cx - 1; x <= cx + 1; x++)
					{
						if ((x >= 0) && (x < W) && (y >= 0) && (y < H) && (b->pc[y * W + x] == b->piece[t]))
						{
							const float ex = (float)x + 0.5f - px, ey = (float)y + 0.5f - py;
							const float d = sqrtf(ex * ex + ey * ey) + (1.0f - share) * BAKE_WEAR * F;

							map[y * W + x] = (d < map[y * W + x]) ? d : map[y * W + x];
						}
					}
				}
			}
		}
	}

	/* down and to the right, then up and to the left: enough for the few texels a way is long */
	for (pass = 0; pass < 2; pass++)
	{
		const int back = pass & 1;

		for (k = 0; k < W * H; k++)
		{
			static const int about[4][2] = { { -1, 0 }, { 0, -1 }, { -1, -1 }, { 1, -1 } };
			const int at = back ? W * H - 1 - k : k, p = b->pc[at];
			float v = b->dv[at], c = b->dc[at];

			if (p < 0)
			{
				continue;
			}

			x = at % W;
			y = at / W;

			for (i = 0; i < 4; i++)
			{
				const int xx = x + (back ? -about[i][0] : about[i][0]), yy = y + (back ? -about[i][1] : about[i][1]);
				const float step = (i < 2) ? 1.0f : 1.41421f;

				if ((xx >= 0) && (xx < W) && (yy >= 0) && (yy < H) && (b->pc[yy * W + xx] == p))
				{
					v = (b->dv[yy * W + xx] + step < v) ? b->dv[yy * W + xx] + step : v;
					c = (b->dc[yy * W + xx] + step < c) ? b->dc[yy * W + xx] + step : c;
				}
			}

			b->dv[at] = v;
			b->dc[at] = c;
		}
	}
}

/* the painting at u, v (its texels), as the piece p has it: a curve through four by four texels, those of another piece replaced by the nearest of its own */
static void
bake_paint(const bake_t *b, float u, float v, int p, float *out)
{
	const float fx = u - 0.5f, fy = v - 0.5f, bx = floorf(fx), by = floorf(fy), tx = fx - bx, ty = fy - by;
	const int x0 = (int)bx - 1, y0 = (int)by - 1;
	const float wx[4] = { ((-0.5f * tx + 1.0f) * tx - 0.5f) * tx, (1.5f * tx - 2.5f) * tx * tx + 1.0f, ((-1.5f * tx + 2.0f) * tx + 0.5f) * tx, (0.5f * tx - 0.5f) * tx * tx };
	const float wy[4] = { ((-0.5f * ty + 1.0f) * ty - 0.5f) * ty, (1.5f * ty - 2.5f) * ty * ty + 1.0f, ((-1.5f * ty + 2.0f) * ty + 0.5f) * ty, (0.5f * ty - 0.5f) * ty * ty };
	const unsigned char *tap[16];
	int ok[16], any = 0, all = 1, i, j, k;

	for (k = 0; k < 16; k++)
	{
		const int x = x0 + (k & 3), y = y0 + (k >> 2);
		const int at = ((y < 0) ? 0 : ((y >= b->h) ? b->h - 1 : y)) * b->w + ((x < 0) ? 0 : ((x >= b->w) ? b->w - 1 : x));

		tap[k] = b->rgba + at * 4;
		ok[k] = (p < 0) || (b->own[at] == p);
		any |= ok[k];
		all &= ok[k];
	}

	for (k = 0; any && !all && (k < 16); k++)
	{
		int best = -1, bd = 99;

		for (j = 0; !ok[k] && (j < 16); j++)
		{
			const int d = ((j & 3) - (k & 3)) * ((j & 3) - (k & 3)) + ((j >> 2) - (k >> 2)) * ((j >> 2) - (k >> 2));

			if (ok[j] && (d < bd))
			{
				bd = d;
				best = j;
			}
		}

		if (best >= 0)
		{
			tap[k] = tap[best];   /* ok[k] stays 0: a texel found this way is not handed on */
		}
	}

	for (i = 0; i < 3; i++)
	{
		float sum = 0.0f;

		for (k = 0; k < 16; k++)
		{
			sum += wx[k & 3] * wy[k >> 2] * (float)tap[k][i];
		}

		out[i] = (sum > 0.0f) ? ((sum < 255.0f) ? sum : 255.0f) : 0.0f;
	}
}

/* what the place is, between the four texels of the painting about it that are of the piece p: out gets the five shares, each 0 to 1; 0 when none of the four is */
static int
bake_what(const bake_t *b, float u, float v, int p, float *out)
{
	const float fx = u - 0.5f, fy = v - 0.5f, bx = floorf(fx), by = floorf(fy), tx = fx - bx, ty = fy - by;
	float sum = 0.0f;
	int i, k;

	memset(out, 0, sizeof(float) * 5);

	for (k = 0; k < 4; k++)
	{
		const int x = (int)bx + (k & 1), y = (int)by + (k >> 1);
		const float wt = ((k & 1) ? tx : 1.0f - tx) * ((k >> 1) ? ty : 1.0f - ty);

		if ((x < 0) || (x >= b->w) || (y < 0) || (y >= b->h) || (b->own[y * b->w + x] != p) || !(wt > 0.0f))
		{
			continue;
		}

		for (i = 0; i < 5; i++)
		{
			out[i] += wt * (float)b->mat[(y * b->w + x) * 8 + i];
		}

		sum += wt;
	}

	for (i = 0; (i < 5) && (sum > 0.0f); i++)
	{
		out[i] /= sum * 255.0f;
	}

	return sum > 0.0f;
}

/* rows from to: each fine texel's colour, height and share of the highlight */
static void
bake_compose(void *arg, int from, int to)
{
	bake_t *b = arg;
	const int W = b->W;
	int x, y, i;

	for (y = from; y < to; y++)
	{
		for (x = 0; x < W; x++)
		{
			const int at = y * W + x, t = b->tri[at];
			const float u = ((float)x + 0.5f) / F, v = ((float)y + 0.5f) / F;
			unsigned char *c = b->colour + at * 4, *s = b->slope + at * 4;
			float c0[3], m[5], sh[3], p[3], q[3], r[3], n[3], along, lum, steel, brass, dull, coat, bare[3];
			float ragged, patch, worn, grain, pit, streak, scratch, ring, edge, chip, rub, polish, dirt, gloss, height, wide, light;
			const float *axis;

			bake_paint(b, u, v, (t >= 0) ? b->piece[t] : -1, c0);
			s[0] = s[1] = 128;
			s[2] = 0;
			s[3] = c[3] = 255;
			b->height[at] = 0.0f;

			for (i = 0; i < 3; i++)
			{
				c[i] = b->base[at * 3 + i] = (unsigned char)(c0[i] + 0.5f);
			}

			/* the ground, skin and cloth, and a place past the border with none of the piece's texels about it: the painting alone */
			if ((t < 0) || !bake_what(b, u, v, b->piece[t], m) || (m[3] > 0.999f) || !bake_shares(b->tris + t, u, v, sh))
			{
				continue;
			}

			/* the place in the model, in texels of the painting, so that a speck is as large on every piece and no pattern ends at a seam */
			for (i = 0; i < 3; i++)
			{
				p[i] = (sh[0] * b->tris[t].pos[0][i] + sh[1] * b->tris[t].pos[1][i] + sh[2] * b->tris[t].pos[2][i]) / b->unit;
			}

			axis = b->axis[t];
			along = bake_dot(p, axis);

			for (i = 0; i < 3; i++)
			{
				q[i] = p[i] + axis[i] * along * (1.0f / BAKE_STRETCH - 1.0f);   /* drawn out along the piece's way */
				r[i] = p[i] + axis[i] * along * (1.0f / BAKE_SCRATCH - 1.0f);
			}

			steel = m[0];
			brass = m[1];
			dull = m[2];
			coat = bake_sat(1.0f - steel - brass - dull);   /* paint, or a dark finish */
			lum = m[4];
			light = (c0[0] * 0.30f + c0[1] * 0.59f + c0[2] * 0.11f) / 255.0f;

			ragged = 0.65f * bake_noise(p[0] * 0.5f + 3.1f, p[1] * 0.5f + 7.7f, p[2] * 0.5f + 1.3f) +
				0.35f * bake_noise(p[0] * 1.5f + 11.0f, p[1] * 1.5f + 5.0f, p[2] * 1.5f + 9.0f);
			patch = 0.65f * bake_noise(p[0] * 0.11f + 41.0f, p[1] * 0.11f + 13.0f, p[2] * 0.11f + 29.0f) +
				0.35f * bake_noise(p[0] * 0.31f + 43.0f, p[1] * 0.31f + 17.0f, p[2] * 0.31f + 37.0f);
			worn = bake_smooth(0.32f, 0.68f, patch);   /* where the thing was handled and knocked: stretches of an edge with next to no wear, others with all of it */
			grain = 0.55f * bake_noise(p[0] * 1.3f + 19.0f, p[1] * 1.3f + 23.0f, p[2] * 1.3f + 31.0f) +
				0.45f * bake_noise(p[0] * 2.1f + 57.0f, p[1] * 2.1f + 61.0f, p[2] * 2.1f + 67.0f);
			/* pits: small, sharp, a few to a texel's neighbourhood, where metal or its coat is */
			pit = bake_smooth(0.86f, 0.91f, bake_noise(p[0] * 2.3f + 211.0f, p[1] * 2.3f + 223.0f, p[2] * 2.3f + 227.0f)) * (1.0f - dull) *
				bake_smooth(0.35f, 0.75f, patch + 0.5f * (ragged - 0.5f));
			streak = bake_noise(q[0] * 2.0f + 71.0f, q[1] * 2.0f + 73.0f, q[2] * 2.0f + 79.0f);
			/* a scratch: the crest of a noise drawn out very long, a few where the thing is worn */
			scratch = bake_smooth(0.9f, 0.95f, bake_noise(r[0] * 1.6f + 83.0f, r[1] * 1.6f + 89.0f, r[2] * 1.6f + 97.0f)) *
				(0.1f + 0.9f * worn * worn);
			/* rings go round a piece where its face looks away from its way */
			n[0] = b->nrm[t][0];
			n[1] = b->nrm[t][1];
			n[2] = b->nrm[t][2];
			wide = bake_smooth(0.25f, 0.6f, axis[3]) * (1.0f - fabsf(bake_dot(n, axis)));
			ring = bake_noise(along * 2.2f + 101.0f, 0.5f, 0.5f) * 0.6f + bake_noise(along * 0.9f + 103.0f, 0.5f, 0.5f) * 0.4f;

			/* an edge that stands out: the coat chipped off in ragged bits, rubbed thin beside them */
			edge = bake_sat(1.0f - b->dv[at] / (BAKE_WEAR * F * (0.25f + 0.75f * worn)));
			chip = bake_smooth(0.5f, 0.62f, edge * (0.35f + 0.8f * worn) + (ragged - 0.5f) * 0.9f) * bake_smooth(0.0f, 0.25f, edge);
			rub = edge * edge * (0.1f + 0.45f * worn) * bake_smooth(0.25f, 0.6f, ragged + 0.3f * worn);
			/* and a flake off here and there away from any edge */
			chip = chip + (1.0f - chip) * bake_smooth(0.88f, 0.91f, bake_noise(p[0] * 0.6f + 7.0f, p[1] * 0.6f + 3.0f, p[2] * 0.6f + 5.0f)) *
				bake_smooth(0.5f, 0.65f, ragged) * worn;
			polish = edge * edge * (0.25f + 0.75f * worn) * bake_smooth(0.3f, 0.6f, ragged + 0.3f * worn);
			dirt = bake_sat(1.0f - b->dc[at] / (BAKE_DIRT * F));
			dirt = bake_sat(dirt * dirt * (0.5f + 1.1f * patch) + dirt * 0.5f * (ragged - 0.35f));

			/* bare metal under the coat: grey and cold, lighter than a dark coat, darker than a light one */
			for (i = 0; i < 3; i++)
			{
				static const float cold[3] = { 0.95f, 0.99f, 1.06f };
				const float under = 0.24f + 0.6f * lum - 0.55f * bake_smooth(0.5f, 0.9f, lum) * (lum - 0.42f);

				bare[i] = 255.0f * under * cold[i] * (0.86f + 0.28f * grain);
			}

			height = BAKE_RELIEF * (light - lum) + (grain - 0.5f) * (0.9f * coat + 0.45f * steel + 0.5f * brass + 1.1f * dull);
			gloss = 0.06f * coat + 0.4f * steel + 0.5f * brass;

			for (i = 0; i < 3; i++)
			{
				float o = c0[i];

				/* the material's grain: a cast coat's skin, steel brushed along its way and turned round it, the fibre of wood and the crust of rust */
				o *= 1.0f + (grain - 0.5f) * (0.16f * coat + 0.07f * steel + 0.06f * brass + 0.2f * dull);
				o *= 1.0f + (streak - 0.5f) * (0.22f * steel * (1.0f - wide) + 0.12f * brass + 0.16f * dull) + (ring - 0.5f) * 0.26f * wide * (steel + brass);
				/* a scratch shows the metal under a coat, and is a bright line on metal */
				o *= 1.0f - 0.22f * pit;
				o += (bare[i] - o) * 0.75f * scratch * coat;
				o *= 1.0f + 0.3f * scratch * (steel + brass);
				/* worn: the coat gone, metal polished, wood and rust rubbed lighter */
				o += (bare[i] - o) * bake_sat(chip + rub) * coat;
				o *= 1.0f + polish * (0.3f * steel + 0.25f * brass + 0.18f * dull);
				/* a corner's dirt: darker and browner */
				o *= 1.0f - dirt * ((i == 0) ? 0.34f : ((i == 1) ? 0.38f : 0.44f));
				c0[i] = o;
			}

			height -= BAKE_CHIP * chip * coat + 0.7f * scratch + 0.8f * pit;
			height += (streak - 0.5f) * 0.5f * (steel * (1.0f - wide) + dull) + (ring - 0.5f) * 0.6f * wide * (steel + brass);
			gloss = bake_sat(gloss + chip * coat * 0.4f + polish * 0.2f * (steel + brass)) * (1.0f - dirt) * (1.0f - m[3]);

			for (i = 0; i < 3; i++)
			{
				const float o = c0[i] + ((float)b->base[at * 3 + i] - c0[i]) * m[3];   /* next to skin the painting comes back */

				c[i] = (unsigned char)(((o > 0.0f) ? ((o < 255.0f) ? o : 255.0f) : 0.0f) + 0.5f);
			}

			b->height[at] = height * (1.0f - m[3]);
			s[2] = (unsigned char)(gloss * 255.0f + 0.5f);
		}
	}
}

/* rows from to: the height's slopes, taken within the piece */
static void
bake_slopes(void *arg, int from, int to)
{
	bake_t *b = arg;
	const int W = b->W, H = b->H;
	int x, y, i;

	for (y = from; y < to; y++)
	{
		for (x = 0; x < W; x++)
		{
			const int at = y * W + x, p = b->pc[at];
			const float h = b->height[at];
			float d[2];

			if (p < 0)
			{
				continue;
			}

			d[0] = (((x < W - 1) && (b->pc[at + 1] == p)) ? b->height[at + 1] : h) - (((x > 0) && (b->pc[at - 1] == p)) ? b->height[at - 1] : h);
			d[1] = (((y < H - 1) && (b->pc[at + W] == p)) ? b->height[at + W] : h) - (((y > 0) && (b->pc[at - W] == p)) ? b->height[at - W] : h);

			for (i = 0; i < 2; i++)
			{
				const float v = 128.0f + 127.0f * d[i] * 0.5f / RM_SKIN_SLOPE;

				b->slope[at * 4 + i] = (unsigned char)(((v > 1.0f) ? ((v < 255.0f) ? v : 255.0f) : 1.0f) + 0.5f);
			}
		}
	}
}

/* each piece keeps the painting's mean colour: what the changed texels that the piece's triangles hold gained or lost together, each changed texel of the piece gives back, those past its border too */
static void
bake_means(bake_t *b, double *sum)
{
	const int n = b->W * b->H;
	int i, k, pass;

	/* four times: a texel that is black or white already gives nothing back, and the others give its share the next time */
	for (pass = 0; pass < 4; pass++)
	{
		memset(sum, 0, (size_t)b->nt * 4 * sizeof(*sum));

		for (i = 0; i < n; i++)
		{
			const unsigned char *c = b->colour + i * 4, *o = b->base + i * 3;

			if (b->in[i] && ((c[0] != o[0]) || (c[1] != o[1]) || (c[2] != o[2])))
			{
				double *s = sum + (size_t)b->pc[i] * 4;

				s[0] += (double)o[0] - c[0];
				s[1] += (double)o[1] - c[1];
				s[2] += (double)o[2] - c[2];
				s[3] += 1.0;
			}
		}

		for (i = 0; i < n; i++)
		{
			unsigned char *c = b->colour + i * 4;
			const unsigned char *o = b->base + i * 3;

			if ((b->pc[i] < 0) || !(sum[(size_t)b->pc[i] * 4 + 3] > 0.0) || ((c[0] == o[0]) && (c[1] == o[1]) && (c[2] == o[2])))
			{
				continue;
			}

			for (k = 0; k < 3; k++)
			{
				const double v = (double)c[k] + sum[(size_t)b->pc[i] * 4 + k] / sum[(size_t)b->pc[i] * 4 + 3];

				c[k] = (unsigned char)(((v > 0.0) ? ((v < 255.0) ? v : 255.0) : 0.0) + 0.5);
			}
		}
	}
}

int
rm_skin_bake(const unsigned char *rgba, int w, int h, const rm_skin_tri_t *tris, int nt, const rm_skin_box_t *boxes,
		rm_skin_rows_t rows, unsigned char *colour, unsigned char *slope)
{
	bake_t b;
	const size_t n = (size_t)w * (size_t)h, N = n * F * F;
	int *list;
	double *sum;
	int ok = 0;

	memset(&b, 0, sizeof(b));

	if ((w < 1) || (h < 1) || (nt < 1) || !rgba || !tris)
	{
		return 0;
	}

	b.rgba = rgba;
	b.tris = tris;
	b.boxes = boxes;
	b.w = w;
	b.h = h;
	b.nt = nt;
	b.W = w * F;
	b.H = h * F;
	b.colour = colour;
	b.slope = slope;
	b.nrm = malloc((size_t)nt * sizeof(*b.nrm));
	b.side = malloc((size_t)nt * sizeof(*b.side));
	b.axis = malloc((size_t)nt * sizeof(*b.axis));
	b.piece = malloc((size_t)nt * sizeof(*b.piece));
	b.tri = malloc(N * sizeof(*b.tri));
	b.pc = malloc(N * sizeof(*b.pc));
	b.in = malloc(N);
	b.own = malloc(n * sizeof(*b.own));
	b.mat = malloc(n * 8);
	b.dv = malloc(N * sizeof(*b.dv));
	b.dc = malloc(N * sizeof(*b.dc));
	b.height = malloc(N * sizeof(*b.height));
	b.base = malloc(N * 3);
	list = malloc(N * 4 * sizeof(*list));
	sum = malloc((size_t)nt * 4 * sizeof(*sum));

	if (b.nrm && b.side && b.axis && b.piece && b.tri && b.pc && b.in && b.own && b.mat && b.dv && b.dc && b.height && b.base && list && sum &&
		bake_mesh(&b))
	{
		bake_raster(&b, list);
		bake_materials(&b, list);
		bake_ways(&b);
		rows(b.H, 16, &b, bake_compose);
		bake_means(&b, sum);
		rows(b.H, 16, &b, bake_slopes);
		ok = 1;
	}

	free(b.nrm);
	free(b.side);
	free(b.axis);
	free(b.piece);
	free(b.tri);
	free(b.pc);
	free(b.in);
	free(b.own);
	free(b.mat);
	free(b.dv);
	free(b.dc);
	free(b.height);
	free(b.base);
	free(list);
	free(sum);
	return ok;
}
