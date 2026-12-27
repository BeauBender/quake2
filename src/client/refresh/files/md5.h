/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * A bounded parser for the id Tech 4 skeletal model format, MD5 version
 * 10: the md5mesh (joints in their bind pose, meshes of vertices,
 * triangles and weights) and the md5anim (a joint hierarchy, a base
 * frame and the animated components of each frame), the md5scale the
 * re-release puts beside some of them (a size for a joint in a frame),
 * and the arithmetic that turns them into one frame's joints and skinned
 * vertices.
 *
 * The text comes from a file, so it is untrusted (the asset loaders in
 * CLAUDE.md's "Security-relevant boundaries"). The parser reads a buffer
 * of a given length and never relies on a terminating NUL. Every count
 * is held to the named cap below before anything is allocated for it,
 * every index to its count before it is used, and every number to a
 * finite range. A refusal frees all it allocated and returns one of the
 * md5_status_t codes with a short reason and the line it was found on.
 *
 * The caps are at least twice the largest count in the player's
 * re-release copy (docs/runbook/TASK268.md has the measured maxima).
 *
 * The module depends on the C library alone (no renderer, no cvar), so
 * the unit suite links it as it ships.
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_FILES_MD5_H_
#define SRC_CLIENT_REFRESH_FILES_MD5_H_

#include <stddef.h>

/* Counts: a model's joints and meshes, a mesh's vertices, triangles and
 * weights, a vertex's weights, an animation's frames. */
#define MD5_MAX_JOINTS 128
#define MD5_MAX_MESHES 16
#define MD5_MAX_VERTS 8192
#define MD5_MAX_TRIS 16384
#define MD5_MAX_WEIGHTS 16384
#define MD5_MAX_VERT_WEIGHTS 16
#define MD5_MAX_FRAMES 2048
/* Six components a joint (three of position, three of orientation). */
#define MD5_MAX_COMPONENTS (6 * MD5_MAX_JOINTS)
#define MD5_MAX_FRAMERATE 240
/* A joint or shader name, the terminating NUL included. */
#define MD5_MAX_NAME 64
/* The longest token: a number, a keyword or a quoted string. */
#define MD5_MAX_TOKEN 1024
/* The largest file, in bytes. */
#define MD5_MAX_FILE (16 * 1024 * 1024)
/* The largest magnitude of a position, texture coordinate or bound. */
#define MD5_MAX_COORD 65536.0f
/* The largest magnitude of a stored quaternion component: 1 and a
 * margin for rounding in the exporter. */
#define MD5_MAX_QUAT 1.01f
/* The largest magnitude of a weight's bias. */
#define MD5_MAX_BIAS 4.0f
/* The largest scale of a joint in an md5scale; the smallest is 0. */
#define MD5_MAX_SCALE 4.0f

/* The bits of a hierarchy entry's flags, one for each animated
 * component, in the order the components follow each other. */
#define MD5_ANIM_TX 1
#define MD5_ANIM_TY 2
#define MD5_ANIM_TZ 4
#define MD5_ANIM_QX 8
#define MD5_ANIM_QY 16
#define MD5_ANIM_QZ 32
#define MD5_ANIM_ALL 63

typedef enum
{
	MD5_OK = 0,
	MD5_ERR_ARG,       /* a null pointer, a length or index out of range */
	MD5_ERR_TRUNCATED, /* the text ends before the format does */
	MD5_ERR_SYNTAX,    /* a keyword or a punctuation mark is not the expected one */
	MD5_ERR_NUMBER,    /* not a number, NaN, an infinity or out of range */
	MD5_ERR_COUNT,     /* a count is below 1 or above its cap */
	MD5_ERR_INDEX,     /* an index refers past its count or forward */
	MD5_ERR_NOMEM,     /* an allocation failed */
	MD5_ERR_MISMATCH   /* a mesh and an animation have other skeletons */
} md5_status_t;

typedef struct
{
	md5_status_t status;
	int line;          /* 1-based line of the refusal, 0 when not in a file */
	char reason[128];
} md5_error_t;

/* A joint's position and orientation. orient holds x, y, z and w, with
 * w derived from the three stored components. scale is the size of what
 * hangs on the joint: MD5_SkinMesh takes a weight's position times it.
 * MD5_BindPose and MD5_FrameJoints set it to 1; a file's poses (bind,
 * baseframe) do not use it. */
typedef struct
{
	float pos[3];
	float orient[4];
	float scale;
} md5_pose_t;

typedef struct
{
	char name[MD5_MAX_NAME];
	int parent;        /* -1 for a root, else an earlier joint */
	md5_pose_t bind;   /* model space */
} md5_joint_t;

typedef struct
{
	float st[2];
	int start_weight;
	int num_weights;
} md5_vert_t;

typedef struct
{
	int joint;
	float bias;
	float pos[3];      /* in the joint's space */
} md5_weight_t;

typedef struct
{
	char shader[MD5_MAX_NAME];
	int num_verts;
	md5_vert_t *verts;
	int num_tris;
	int (*tris)[3];
	int num_weights;
	md5_weight_t *weights;
} md5_mesh_t;

typedef struct
{
	int num_joints;
	md5_joint_t *joints;
	int num_meshes;
	md5_mesh_t *meshes;
} md5_model_t;

typedef struct
{
	char name[MD5_MAX_NAME];
	int parent;
	int flags;         /* MD5_ANIM_* */
	int start;         /* the first of its components in a frame */
} md5_hier_t;

typedef struct
{
	int num_frames;
	int num_joints;
	int frame_rate;
	int num_components;
	md5_hier_t *hierarchy;      /* num_joints */
	float (*bounds)[2][3];      /* num_frames: mins, maxs */
	md5_pose_t *baseframe;      /* num_joints, parent space */
	float *components;          /* num_frames * num_components */
} md5_anim_t;

/* An md5scale over its animation: the scale of joint j in frame f is
 * scale[f * num_joints + j], 1 where the file names none. */
typedef struct
{
	int num_frames;
	int num_joints;
	float *scale;
} md5_scale_t;

/*
 * Parses an md5mesh or an md5anim of len bytes. On MD5_OK the result
 * owns its arrays until MD5_FreeModel or MD5_FreeAnim. On a refusal it is
 * left zeroed and holds nothing, and err (if not null) says why.
 */
md5_status_t MD5_ParseMesh(const char *buf, size_t len, md5_model_t *out,
		md5_error_t *err);
md5_status_t MD5_ParseAnim(const char *buf, size_t len, md5_anim_t *out,
		md5_error_t *err);
void MD5_FreeModel(md5_model_t *model);
void MD5_FreeAnim(md5_anim_t *anim);

/*
 * Parses an md5scale of len bytes for the animation anim, with the same
 * terms. It is one JSON object: the name of a joint to an object of frame
 * numbers (in quotes, as a JSON key is) to a scale, 0 to MD5_MAX_SCALE.
 * Refused: a name no joint of the animation has, a joint named twice, a
 * frame the animation does not have, a frame given twice for one joint,
 * and any other JSON. Where two joints share a name, it means the first.
 */
md5_status_t MD5_ParseScale(const char *buf, size_t len,
		const md5_anim_t *anim, md5_scale_t *out, md5_error_t *err);
void MD5_FreeScale(md5_scale_t *scale);

/* Puts frame frame's scales into num_joints joints MD5_FrameJoints gave.
 * A scale is its joint's alone: a child keeps its place and its size. */
md5_status_t MD5_ScaleJoints(const md5_scale_t *scale, int frame,
		md5_pose_t *joints, int num_joints, md5_error_t *err);

/* MD5_OK when the animation drives the model's skeleton: the same joint
 * count, and each joint with the same name and parent. */
md5_status_t MD5_CheckPair(const md5_model_t *model, const md5_anim_t *anim,
		md5_error_t *err);

/* The bind pose, the model's joints in model space, into out[0 ..
 * model->num_joints - 1]; capacity is the length of out. */
md5_status_t MD5_BindPose(const md5_model_t *model, md5_pose_t *out,
		int capacity, md5_error_t *err);

/* Frame frame's joints in model space, into out[0 .. anim->num_joints -
 * 1]; capacity is the length of out. */
md5_status_t MD5_FrameJoints(const md5_anim_t *anim, int frame,
		md5_pose_t *out, int capacity, md5_error_t *err);

/* The 3x4 matrix of a pose, without its scale: a point p goes to
 * m * (p, 1). */
void MD5_PoseMatrix(const md5_pose_t *pose, float m[3][4]);

/*
 * Skins mesh mesh of the model at joints (num_joints model-space poses,
 * from MD5_BindPose or MD5_FrameJoints) into positions and normals, three
 * floats a vertex each, capacity vertices long. A vertex's normal is the
 * normalized sum of its triangles' area-weighted outward normals, where a
 * triangle (a, b, c) winds clockwise seen from outside, as Doom 3's do:
 * (c - a) x (b - a). It is (0, 0, 1) for a vertex whose sum is zero
 * (one no triangle with an area uses) or not finite.
 */
md5_status_t MD5_SkinMesh(const md5_model_t *model, int mesh,
		const md5_pose_t *joints, int num_joints, float *positions,
		float *normals, int capacity, md5_error_t *err);

#endif
