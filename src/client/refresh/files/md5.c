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
 * The MD5 model parser (md5.h). Not yet written: every entry refuses.
 *
 * =======================================================================
 */

#include <string.h>

#include "md5.h"

static md5_status_t
MD5_NotYet(md5_error_t *err)
{
	if (err)
	{
		memset(err, 0, sizeof(*err));
		err->status = MD5_ERR_ARG;
	}
	return MD5_ERR_ARG;
}

md5_status_t
MD5_ParseMesh(const char *buf, size_t len, md5_model_t *out, md5_error_t *err)
{
	(void)buf;
	(void)len;
	if (out)
	{
		memset(out, 0, sizeof(*out));
	}
	return MD5_NotYet(err);
}

md5_status_t
MD5_ParseAnim(const char *buf, size_t len, md5_anim_t *out, md5_error_t *err)
{
	(void)buf;
	(void)len;
	if (out)
	{
		memset(out, 0, sizeof(*out));
	}
	return MD5_NotYet(err);
}

void
MD5_FreeModel(md5_model_t *model)
{
	(void)model;
}

void
MD5_FreeAnim(md5_anim_t *anim)
{
	(void)anim;
}

md5_status_t
MD5_CheckPair(const md5_model_t *model, const md5_anim_t *anim, md5_error_t *err)
{
	(void)model;
	(void)anim;
	return MD5_NotYet(err);
}

md5_status_t
MD5_BindPose(const md5_model_t *model, md5_pose_t *out, int capacity,
		md5_error_t *err)
{
	(void)model;
	(void)out;
	(void)capacity;
	return MD5_NotYet(err);
}

md5_status_t
MD5_FrameJoints(const md5_anim_t *anim, int frame, md5_pose_t *out,
		int capacity, md5_error_t *err)
{
	(void)anim;
	(void)frame;
	(void)out;
	(void)capacity;
	return MD5_NotYet(err);
}

void
MD5_PoseMatrix(const md5_pose_t *pose, float m[3][4])
{
	(void)pose;
	memset(m, 0, sizeof(float) * 12);
}

md5_status_t
MD5_SkinMesh(const md5_model_t *model, int mesh, const md5_pose_t *joints,
		int num_joints, float *positions, float *normals, int capacity,
		md5_error_t *err)
{
	(void)model;
	(void)mesh;
	(void)joints;
	(void)num_joints;
	(void)positions;
	(void)normals;
	(void)capacity;
	return MD5_NotYet(err);
}
