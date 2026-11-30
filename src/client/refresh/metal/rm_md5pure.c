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
 * (A stub: every helper refuses, so tests/unit/test_rm_md5.c is red.)
 *
 * =======================================================================
 */

#include <string.h>

#include "header/rm_md5.h"

const char *
rm_md5_why_text(rm_md5_why_t why)
{
	(void)why;
	return "";
}

int
rm_md5_paths(const char *md2, char *mesh, char *anim, size_t size)
{
	(void)md2;
	(void)mesh;
	(void)anim;
	(void)size;
	return -1;
}

int
rm_md5_skin_path(const char *md2, const char *skin, const char *ext, char *out, size_t size)
{
	(void)md2;
	(void)skin;
	(void)ext;
	(void)out;
	(void)size;
	return -1;
}

rm_md5_why_t
rm_md5_accept(const md5_model_t *model, const md5_anim_t *anim, int md2_frames, long vcap, long icap,
		long *nverts, long *nindices)
{
	(void)model;
	(void)anim;
	(void)md2_frames;
	(void)vcap;
	(void)icap;
	(void)nverts;
	(void)nindices;
	return RM_MD5_NOMEM;
}

int
rm_md5_frame(int frame, int md5_frames)
{
	(void)frame;
	(void)md5_frames;
	return -2;
}

long
rm_md5_indices(const md5_model_t *model, unsigned short *idx, long icap)
{
	(void)model;
	(void)idx;
	(void)icap;
	return -2;
}

long
rm_md5_uvs(const md5_model_t *model, float (*uv)[2], long vcap)
{
	(void)model;
	(void)uv;
	(void)vcap;
	return -2;
}

int
rm_md5_anorm(const float *n)
{
	(void)n;
	return -1;
}

void
rm_md5_lerp(long n, const float *cur, const float *old, const float *curn, int shell, const float *move,
		const float *frontv, const float *backv, float (*out)[4])
{
	(void)n;
	(void)cur;
	(void)old;
	(void)curn;
	(void)shell;
	(void)move;
	(void)frontv;
	(void)backv;
	memset(out, 0, sizeof(out[0]));
}

void
rm_md5_normal_lerp(const float *n, const float *on, float backlerp, float *out)
{
	(void)n;
	(void)on;
	(void)backlerp;
	out[0] = out[1] = out[2] = 0;
}
