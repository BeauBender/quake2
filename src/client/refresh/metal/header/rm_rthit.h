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
 * TASK442: the host's side of the table of common/mtl_rthit_math.h, which
 * says what a ray finds where it meets a model:
 *
 * - rm_rthit_md2 and rm_rthit_uv make a model's triangles, a word a
 *   corner, from an MD2 as the loader left it and from a detailed model's
 *   vertices; each offset, count and index is checked against the length
 *   it is given, and a model that fails one has none.
 * - rm_rthit_begin, rm_rthit_tris, rm_rthit_row and rm_rthit_end write a
 *   frame's table into words the caller owns; rm_rthit_skin gives a skin
 *   its place among the frame's, the same place for the same image, and
 *   -1 past MTL_RTHIT_SKINS: that instance then has no row.
 * - The back end (rmb_rt.m): rmb_rt_hit_model keeps a model's triangles
 *   with its structure, rmb_rt_hits takes what the scene says of each
 *   instance of the frame it is about to build, and rmb_rt_bind_hits binds
 *   the table and the skins for a kernel that calls rm_rthit_color.
 *
 * All of it is static inline: tests/metal/rm_mirror_test.c runs it as it
 * is here.
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_METAL_HEADER_RM_RTHIT_H_
#define SRC_CLIENT_REFRESH_METAL_HEADER_RM_RTHIT_H_

#include <string.h>
#include <math.h>

#include "../common/mtl_rthit_math.h"

#define RM_RTHIT_MD2_HEADER 68   /* dmdl_t: 17 ints */

/* what the scene says of one instance of the frame (rm_rt_inst_t's order); tid 0: nothing, and the instance has no row */
typedef struct
{
	int tid;          /* its skin's texture */
	float light[3];   /* what the skin's texel is multiplied by */
	float alpha;      /* how solid: 1 all of it */
} rm_rthit_inst_t;

/* a table being written into w */
typedef struct
{
	unsigned *w;
	unsigned cap, rows, used;
} rm_rthit_table_t;

/* an int of the model's header, which the loader left in the host's order */
static inline long
rm_rthit_int(const unsigned char *mdl, int i)
{
	int v;

	memcpy(&v, mdl + 4 * i, sizeof(v));
	return v;
}

static inline long
rm_rthit_short(const unsigned char *p)
{
	short v;

	memcpy(&v, p, sizeof(v));
	return v;
}

/* count things of size bytes each at ofs lie inside len bytes, past the header */
static inline int
rm_rthit_range(long ofs, long count, long size, long len)
{
	return (ofs >= RM_RTHIT_MD2_HEADER) && (count >= 0) && (ofs <= len) && (count <= (len - ofs) / size);
}

/*
 * The triangles of the MD2 in the len bytes at mdl, as the loader left them
 * (the host's byte order): each corner's place in the skin, the middle of
 * its texel. The number written, its num_tris; 0, out untouched past what
 * was written, when the header, a range or an index does not fit len, or
 * out has no room for cap words.
 */
static inline long
rm_rthit_md2(const unsigned char *mdl, long len, unsigned *out, long cap)
{
	long w, h, num_st, num_tris, ofs_st, ofs_tris, t;
	int k;

	if (!mdl || !out || (len < RM_RTHIT_MD2_HEADER))
	{
		return 0;
	}

	/* dmdl_t: ident, version, skinwidth, skinheight, framesize, num_skins, num_xyz, num_st, num_tris, num_glcmds,
	   num_frames, ofs_skins, ofs_st, ofs_tris, ofs_frames, ofs_glcmds, ofs_end */
	w = rm_rthit_int(mdl, 2);
	h = rm_rthit_int(mdl, 3);
	num_st = rm_rthit_int(mdl, 7);
	num_tris = rm_rthit_int(mdl, 8);
	ofs_st = rm_rthit_int(mdl, 12);
	ofs_tris = rm_rthit_int(mdl, 13);

	if ((w < 1) || (h < 1) || (w > 65535) || (h > 65535) || (num_st < 1) || (num_tris < 1) || (cap < 0) ||
		(num_tris > cap / (long)MTL_RTHIT_TRI) || !rm_rthit_range(ofs_st, num_st, 4, len) ||
		!rm_rthit_range(ofs_tris, num_tris, 12, len))
	{
		return 0;
	}

	for (t = 0; t < num_tris; t++)
	{
		for (k = 0; k < 3; k++)
		{
			/* dtriangle_t: index_xyz[3], index_st[3] */
			const long i = rm_rthit_short(mdl + ofs_tris + 12 * t + 6 + 2 * k);

			if ((i < 0) || (i >= num_st))
			{
				return 0;
			}

			out[MTL_RTHIT_TRI * t + k] = mtl_rthit_corner(((float)rm_rthit_short(mdl + ofs_st + 4 * i) + 0.5f) / (float)w,
					((float)rm_rthit_short(mdl + ofs_st + 4 * i + 2) + 0.5f) / (float)h);
		}
	}

	return num_tris;
}

/* the triangles of a model whose nverts vertices have their own places uv: ntris, or 0 for an index outside them or no room */
static inline long
rm_rthit_uv(const float (*uv)[2], long nverts, const unsigned short *idx, long ntris, unsigned *out, long cap)
{
	long i;

	if (!uv || !idx || !out || (nverts < 1) || (ntris < 1) || (cap < 0) || (ntris > cap / (long)MTL_RTHIT_TRI))
	{
		return 0;
	}

	for (i = 0; i < 3 * ntris; i++)
	{
		if (idx[i] >= nverts)
		{
			return 0;
		}

		out[i] = mtl_rthit_corner(uv[idx[i]][0], uv[idx[i]][1]);
	}

	return ntris;
}

/* the place of texture tid among the frame's n skins, added when it is new; -1 for no texture or no place left */
static inline int
rm_rthit_skin(int *tids, int *n, int tid)
{
	int i;

	if (tid <= 0)
	{
		return -1;
	}

	for (i = 0; i < *n; i++)
	{
		if (tids[i] == tid)
		{
			return i;
		}
	}

	if (*n >= (int)MTL_RTHIT_SKINS)
	{
		return -1;
	}

	tids[*n] = tid;
	return (*n)++;
}

/* a table of rows rows in the cap words at w, every row saying nothing yet: 0 when they do not fit */
static inline int
rm_rthit_begin(rm_rthit_table_t *t, unsigned *w, unsigned cap, unsigned rows)
{
	memset(t, 0, sizeof(*t));

	if (!w || (cap < MTL_RTHIT_HEAD) || (cap > MTL_RTHIT_MAX_WORDS) || (rows > (cap - MTL_RTHIT_HEAD) / MTL_RTHIT_ROW))
	{
		return 0;
	}

	t->w = w;
	t->cap = cap;
	t->rows = rows;
	t->used = MTL_RTHIT_HEAD + rows * MTL_RTHIT_ROW;
	memset(w, 0, (size_t)t->used * sizeof(unsigned));
	w[0] = rows;
	w[1] = t->used;
	return 1;
}

/* ntris triangles copied behind what the table holds: their first word, or 0 when there is no room for them */
static inline unsigned
rm_rthit_tris(rm_rthit_table_t *t, const unsigned *st, unsigned ntris)
{
	const unsigned at = t->used;

	if (!t->w || !st || (ntris < 1) || (ntris > (t->cap - t->used) / MTL_RTHIT_TRI))
	{
		return 0;
	}

	memcpy(t->w + at, st, (size_t)ntris * MTL_RTHIT_TRI * sizeof(unsigned));
	t->used += ntris * MTL_RTHIT_TRI;
	t->w[1] = t->used;
	return at;
}

/* row i: the ntris triangles at st (rm_rthit_tris's answer), the skin's place, the light and how solid; a row outside says nothing */
static inline void
rm_rthit_row(rm_rthit_table_t *t, unsigned i, unsigned st, unsigned ntris, int skin, const float *light, float alpha)
{
	unsigned *r;

	if (!t->w || (i >= t->rows) || (st < MTL_RTHIT_HEAD + t->rows * MTL_RTHIT_ROW) || (st > t->used) ||
		(ntris < 1) || (ntris > (t->used - st) / MTL_RTHIT_TRI) || (skin < 0) || (skin >= (int)MTL_RTHIT_SKINS))
	{
		return;
	}

	r = t->w + MTL_RTHIT_HEAD + i * MTL_RTHIT_ROW;
	r[0] = st;
	r[1] = ntris;
	r[2] = (unsigned)skin;
	r[3] = mtl_rthit_light(light[0]) | (mtl_rthit_light(light[1]) << 16);
	r[4] = mtl_rthit_light(light[2]) | ((unsigned)(mtl_rthit_01(alpha) * 65535.0f + 0.5f) << 16);
}

/* the table's words */
static inline unsigned
rm_rthit_end(const rm_rthit_table_t *t)
{
	return t->w ? t->used : 0;
}

/*
 * The back end (rmb_rt.m). rmb_rt_hit_model: with st, model mid keeps a
 * copy of its ntris triangles (rm_rthit_md2's or rm_rthit_uv's words) until
 * it is freed; 1 when the model has them, also with st NULL, which asks
 * alone. rmb_rt_hits: what the n instances of the frame that rmb_rt_frame
 * builds next wear, in rm_rt_inst_t's order; NULL or 0 for a frame without
 * a table. The table is made in rmb_rt_frame.
 */
int rmb_rt_hit_model(int mid, const unsigned *st, long ntris);
void rmb_rt_hits(const rm_rthit_inst_t *hits, int n);

#ifdef __OBJC__
/*
 * The table of frame fno at buffer index table_at of ce and its skins at
 * skins_at, each skin made resident; the table of no rows when that frame
 * has none. 0 when there is nothing to bind: the kernel is not to run.
 */
int rmb_rt_bind_hits(id<MTLComputeCommandEncoder> ce, unsigned long fno, int table_at, int skins_at);
#endif

#endif
