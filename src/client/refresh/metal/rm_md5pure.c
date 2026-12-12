/*
 * Copyright (C) 2026 Yamagi Quake II contributors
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
 * The pure part of ref_metal's MD5 models (TASK270): header/rm_md5.h.
 * The C library alone, so the unit suite links it as it ships.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "header/rm_md5.h"

/* anorms.h's 162 light normals, as rm_pure.c holds them */
static const float rm_md5_anorms[][3] = {
#include "../constants/anorms.h"
};

#define RM_MD5_NUM_ANORMS ((int)(sizeof(rm_md5_anorms) / sizeof(rm_md5_anorms[0])))
#define RM_MD5_POWERSUIT_SCALE 4.0f     /* rmb.h's RM_POWERSUIT_SCALE */
#define RM_MD5_MAX_INDEXED 65535        /* the vertices a 16-bit index reaches */

const char *
rm_md5_why_text(rm_md5_why_t why)
{
	switch (why)
	{
		case RM_MD5_OK:
			return "drawn as MD5";
		case RM_MD5_NAME:
			return "not a <dir>/<base>.md2 name, or the MD5 names do not fit";
		case RM_MD5_NOMESH:
			return "no md5mesh";
		case RM_MD5_NOANIM:
			return "no md5anim";
		case RM_MD5_NODATA:
			return "an empty file";
		case RM_MD5_TOOBIG:
			return "a file over the MD5 parser's 16 MB";
		case RM_MD5_PARSE:
			return "refused by the MD5 parser";
		case RM_MD5_EMPTY:
			return "no mesh";
		case RM_MD5_FRAMES:
			return "fewer MD5 frames than MD2 frames";
		case RM_MD5_VERTS:
			return "more vertices than one alias draw holds";
		case RM_MD5_TRIS:
			return "more triangles than one alias draw holds";
		case RM_MD5_SKIN:
			return "no image for the first skin in the md5 directory";
		case RM_MD5_NOMEM:
			return "out of memory";
	}

	return "unknown";
}

/* the length of the directory part of name, its last '/' included (0 for none) */
static size_t
rm_md5_dirlen(const char *name)
{
	const char *slash = strrchr(name, '/');

	return slash ? (size_t)(slash - name) + 1 : 0;
}

/* dir (dirlen bytes of a name), "md5/", base (baselen bytes), tail into out; 1 when it fits */
static int
rm_md5_join(char *out, size_t size, const char *dir, size_t dirlen, const char *base, size_t baselen,
		const char *tail)
{
	size_t taillen = strlen(tail);

	if (!size || (dirlen > size) || (4 > size - dirlen) || (baselen > size - dirlen - 4) ||
		(taillen >= size - dirlen - 4 - baselen))
	{
		if (size)
		{
			out[0] = '\0';
		}

		return 0;
	}

	memcpy(out, dir, dirlen);
	memcpy(out + dirlen, "md5/", 4);
	memcpy(out + dirlen + 4, base, baselen);
	memcpy(out + dirlen + 4 + baselen, tail, taillen + 1);
	return 1;
}

int
rm_md5_paths(const char *md2, char *mesh, char *anim, size_t size)
{
	size_t len = strlen(md2), dirlen = rm_md5_dirlen(md2);

	if (size)
	{
		mesh[0] = anim[0] = '\0';
	}

	/* "<dir><base>.md2" with a base of one byte or more */
	if ((len < 4) || strcasecmp(md2 + len - 4, ".md2") || (len - 4 <= dirlen))
	{
		return 0;
	}

	if (!rm_md5_join(mesh, size, md2, dirlen, md2 + dirlen, len - 4 - dirlen, ".md5mesh") ||
		!rm_md5_join(anim, size, md2, dirlen, md2 + dirlen, len - 4 - dirlen, ".md5anim"))
	{
		mesh[0] = anim[0] = '\0';
		return 0;
	}

	return 1;
}

rm_md5_why_t
rm_md5_file_why(long len, rm_md5_why_t none)
{
	return RM_MD5_OK;
}

int
rm_md5_skin_path(const char *md2, const char *skin, const char *ext, char *out, size_t size)
{
	const char *base = skin, *p, *dot = NULL;
	size_t baselen;

	if (size)
	{
		out[0] = '\0';
	}

	for (p = skin; *p; p++)
	{
		if ((*p == '/') || (*p == '\\'))
		{
			base = p + 1;
		}
	}

	for (p = base; *p; p++)
	{
		const unsigned char c = (unsigned char)*p;

		if (!(((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9')) ||
			  (c == '_') || (c == '-') || (c == '.')))
		{
			return 0;
		}

		if (c == '.')
		{
			dot = p;
		}
	}

	baselen = dot ? (size_t)(dot - base) : strlen(base);

	if (!baselen || (base[0] == '.'))
	{
		return 0;
	}

	return rm_md5_join(out, size, md2, rm_md5_dirlen(md2), base, baselen, ext);
}

rm_md5_why_t
rm_md5_accept(const md5_model_t *model, const md5_anim_t *anim, int md2_frames, long vcap, long icap,
		long *nverts, long *nindices)
{
	long nv = 0, ni = 0;
	int i;

	if (model->num_meshes < 1)
	{
		return RM_MD5_EMPTY;
	}

	if (anim->num_frames < md2_frames)
	{
		return RM_MD5_FRAMES;
	}

	/* the parser holds each count to its cap (16 meshes of 8192 vertices and 16384 triangles): no overflow */
	for (i = 0; i < model->num_meshes; i++)
	{
		nv += model->meshes[i].num_verts;
		ni += 3l * model->meshes[i].num_tris;
	}

	if ((nv > vcap) || (nv > RM_MD5_MAX_INDEXED))
	{
		return RM_MD5_VERTS;
	}

	if (ni > icap)
	{
		return RM_MD5_TRIS;
	}

	*nverts = nv;
	*nindices = ni;
	return RM_MD5_OK;
}

int
rm_md5_frame(int frame, int md5_frames)
{
	return ((frame >= 0) && (frame < md5_frames)) ? frame : -1;
}

long
rm_md5_indices(const md5_model_t *model, unsigned short *idx, long icap)
{
	long first = 0, ni = 0;
	int i, t, k;

	for (i = 0; i < model->num_meshes; i++)
	{
		const md5_mesh_t *m = &model->meshes[i];

		if ((long)m->num_tris * 3 > icap - ni)
		{
			return -1;
		}

		for (t = 0; t < m->num_tris; t++)
		{
			for (k = 0; k < 3; k++)
			{
				/* the parser holds each index below the mesh's vertex count */
				const long v = first + m->tris[t][k];

				if ((v < 0) || (v > RM_MD5_MAX_INDEXED))
				{
					return -1;
				}

				idx[ni++] = (unsigned short)v;
			}
		}

		first += m->num_verts;
	}

	return ni;
}

long
rm_md5_uvs(const md5_model_t *model, float (*uv)[2], long vcap)
{
	long nv = 0;
	int i, k;

	for (i = 0; i < model->num_meshes; i++)
	{
		const md5_mesh_t *m = &model->meshes[i];

		if (m->num_verts > vcap - nv)
		{
			return -1;
		}

		for (k = 0; k < m->num_verts; k++, nv++)
		{
			uv[nv][0] = m->verts[k].st[0];
			uv[nv][1] = m->verts[k].st[1];
		}
	}

	return nv;
}

long
rm_md5_points(const md5_model_t *model, unsigned short *same, long vcap)
{
	long nv = 0;
	int i, k;

	for (i = 0; i < model->num_meshes; i++)
	{
		for (k = 0; k < model->meshes[i].num_verts; k++, nv++)
		{
			same[nv] = (unsigned short)nv;
		}
	}

	return 0;
}

void
rm_md5_point_normals(long nv, const float *pos, const unsigned short *idx, long nidx, const unsigned short *same,
		float (*sum)[4], float *nrm)
{
}

int
rm_md5_anorm(const float *n)
{
	float best;
	int i, b = 0;

	if (!isfinite(n[0]) || !isfinite(n[1]) || !isfinite(n[2]))
	{
		return 0;
	}

	best = n[0] * rm_md5_anorms[0][0] + n[1] * rm_md5_anorms[0][1] + n[2] * rm_md5_anorms[0][2];

	for (i = 1; i < RM_MD5_NUM_ANORMS; i++)
	{
		const float d = n[0] * rm_md5_anorms[i][0] + n[1] * rm_md5_anorms[i][1] + n[2] * rm_md5_anorms[i][2];

		if (d > best)
		{
			best = d;
			b = i;
		}
	}

	return b;
}

void
rm_md5_lerp(long n, const float *cur, const float *old, const float *curn, int shell, const float *move,
		const float *frontv, const float *backv, float (*out)[4])
{
	long i;
	int k;

	for (i = 0; i < n; i++)
	{
		for (k = 0; k < 3; k++)
		{
			out[i][k] = move[k] + old[3 * i + k] * backv[k] + cur[3 * i + k] * frontv[k];

			if (shell)
			{
				out[i][k] += curn[3 * i + k] * RM_MD5_POWERSUIT_SCALE;
			}
		}
	}
}

void
rm_md5_normal_lerp(const float *n, const float *on, float backlerp, float *out)
{
	float len;
	int i;

	for (i = 0; i < 3; i++)
	{
		out[i] = n[i] * (1.0f - backlerp) + on[i] * backlerp;
	}

	len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);

	if (!(len > 1e-6f))
	{
		memcpy(out, n, 3 * sizeof(float));
		return;
	}

	for (i = 0; i < 3; i++)
	{
		out[i] /= len;
	}
}
