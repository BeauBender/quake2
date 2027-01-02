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
 * The player's own body in the traced scene (TASK448, r_rt_body): the
 * host's part of common/mtl_rtbody_math.h. The client hands the body and
 * its weapon over as the last entities of the list, flagged
 * RF_VIEWERMODEL, after it has sorted the others (CL_AddViewerBody). The
 * renderer takes them off the list before anything reads it
 * (RM_RT_BodyTake), so every draw, every count and the light level see
 * the list that they saw before; the traced scene alone takes them back.
 *
 * =======================================================================
 */

#ifndef RM_RTBODY_H
#define RM_RTBODY_H

#include <stddef.h>
#include <string.h>

#include "../common/mtl_rtbody_math.h"

/* shared.h's RF_VIEWERMODEL (rm_rtaoscene.c checks rm_rt.h's copy; this is the same number) */
#define RM_RTBODY_RF_VIEWERMODEL 0x2

/*
 * How many entities at the end of a list of n are the viewer's own: the
 * last ones that carry the flag, at most MTL_RTBODY_MAX. flags is the
 * first entity's flags, stride an entity's bytes. One further up the
 * list, behind another entity, is not counted: it is not the client's
 * tail, and no draw and no ray takes it (rm_alias_drawn's caller,
 * rm_rt_instances).
 */
static inline int
rm_rtbody_tail(const int *flags, size_t stride, long n)
{
	int k = 0;

	if (!flags || (stride < sizeof(int)))
	{
		return 0;
	}

	while ((k < MTL_RTBODY_MAX) && (n - k > 0) &&
		(*(const int *)(const void *)((const char *)flags + (size_t)(n - k - 1) * stride) & RM_RTBODY_RF_VIEWERMODEL))
	{
		k++;
	}

	return k;
}

/* the body's box, grown by MTL_RTBODY_REACH each way: the light of its own shot is one it carries (rm_rts_carried) */
static inline void
rm_rtbody_reach(float *mins, float *maxs)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		mins[i] -= MTL_RTBODY_REACH;
		maxs[i] += MTL_RTBODY_REACH;
	}
}

/* the floats a triangle has in the table of rm_rtbody_st: s and t of each of its three corners */
#define RM_RTBODY_ST_FLOATS 6

/* the largest skin an MD2's header may name here (the format's own pictures are 256 wide at most) */
#define RM_RTBODY_SKIN_MAX 8192

/*
 * The texture coordinates of an MD2's triangles, for a mirror's ray that
 * meets the body: into out, RM_RTBODY_ST_FLOATS a triangle in the file's
 * order (the order of the ray-traced triangle list, rm_rt_alias_indices),
 * each 0 to 1 of the skin (the file's texel counts over the skin's size).
 * buf is the model's file as the loader keeps it, len its bytes; the
 * counts and offsets are the header's (dmdl_t). Every size and offset is
 * checked against len here, whatever checked them before: the st region
 * (4 bytes each) and the triangles (12 bytes each: three vertex indices,
 * then three st indices, shorts) lie inside the file, the counts are at
 * least 1, at most cap triangles, the skin's size is 1 to
 * RM_RTBODY_SKIN_MAX, and each st index is below num_st. The triangle
 * count; 0, with out untouched past what was written, when refused.
 */
static inline long
rm_rtbody_st(const unsigned char *buf, long len, long skinwidth, long skinheight, long num_st, long ofs_st,
		long num_tris, long ofs_tris, float *out, long cap)
{
	long t;
	int k;

	if (!buf || !out || (len < 0) || (skinwidth < 1) || (skinwidth > RM_RTBODY_SKIN_MAX) || (skinheight < 1) ||
		(skinheight > RM_RTBODY_SKIN_MAX) || (num_st < 1) || (ofs_st < 0) || (ofs_st > len) ||
		(num_st > (len - ofs_st) / 4) || (num_tris < 1) || (num_tris > cap) || (ofs_tris < 0) || (ofs_tris > len) ||
		(num_tris > (len - ofs_tris) / 12))
	{
		return 0;
	}

	for (t = 0; t < num_tris; t++)
	{
		for (k = 0; k < 3; k++)
		{
			short i, st[2];

			memcpy(&i, buf + ofs_tris + t * 12 + 6 + k * 2, sizeof(i));

			if ((i < 0) || (i >= num_st))
			{
				return 0;
			}

			memcpy(st, buf + ofs_st + (long)i * 4, sizeof(st));
			out[t * RM_RTBODY_ST_FLOATS + k * 2] = (float)st[0] / (float)skinwidth;
			out[t * RM_RTBODY_ST_FLOATS + k * 2 + 1] = (float)st[1] / (float)skinheight;
		}
	}

	return num_tris;
}

#endif /* RM_RTBODY_H */
