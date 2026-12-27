/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The MD5 model parser, src/client/refresh/files/md5.c (TASK268). Every
 * file here is generated text: no game data is used.
 *
 * - A valid two-joint, one-mesh model and a two-frame animation parse,
 *   their bind pose and a skinned frame equal hand-computed positions
 *   and normals.
 * - Each count over its cap, each index out of range, a parent that is
 *   not an earlier joint, a truncated file (at every length), a missing
 *   keyword, a bad number, NaN and infinity, an oversized
 *   numAnimatedComponents and a mesh and animation whose joints disagree
 *   are refused with their own code and reason.
 * - An md5scale over that animation (TASK270) sizes a joint in the
 *   frames it names and nowhere else, its children not at all, and is
 *   refused whole, with its own reason, for anything it should not hold.
 *
 * Each text is copied into a heap buffer of exactly its length with no
 * terminating NUL, so a read past its end is reported by the address
 * sanitizer (make ASAN=1 test).
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/files/md5.h"

/*
 * The model. Joint 0, "root", at the origin with the identity
 * orientation (stored 0 0 0, so w = -1). Joint 1, "arm", a child of the
 * root at (10, 0, 0), turned 90 degrees about z (stored 0 0 -s with s =
 * sin 45, so w = -s: the quaternion -(0, 0, s, s)).
 *
 * Vertex 0: one weight on the root at (2, 0, 0): (2, 0, 0).
 * Vertex 1: one weight on the arm at (1, 0, 0): turned to (0, 1, 0),
 *           plus the arm's position, (10, 1, 0).
 * Vertex 2: half of each of those two weights: (6, 0.5, 0).
 * Vertex 3: one weight on the root at (0, 0, 4): (0, 0, 4).
 *
 * Triangles (0, 1, 3) and (0, 2, 3) lie in one plane. They wind
 * clockwise seen from outside, as Doom 3's do, so the outward normal is
 * (3 - 0) x (1 - 0) = (-2, 0, 4) x (8, 1, 0) = (-4, 32, -2), that is
 * (-2, 16, -1) / sqrt(261).
 */
static const char t_mesh_text[] =
	"MD5Version 10 // a comment after a keyword\r\n"
	"commandline \"\"\r\n"
	"\r\n"
	"numJoints 2\r\n"
	"numMeshes 1\r\n"
	"\r\n"
	"joints {\r\n"
	"\t\"root\" -1 ( 0 0 0 ) ( 0 0 0 ) // the root\r\n"
	"\t\"arm\" 0 ( 10 0 0 ) ( 0 0 -0.70710678 )\r\n"
	"}\r\n"
	"\r\n"
	"mesh {\r\n"
	"\tshader \"models/test/skin\"\r\n"
	"\tnumverts 4\r\n"
	"\tvert 0 ( 0 0 ) 0 1\r\n"
	"\tvert 1 ( 1 0 ) 1 1\r\n"
	"\tvert 2 ( 0.5 0.5 ) 2 2\r\n"
	"\tvert 3 ( 0 1 ) 4 1\r\n"
	"\tnumtris 2\r\n"
	"\ttri 0 0 1 3\r\n"
	"\ttri 1 0 2 3\r\n"
	"\tnumweights 5\r\n"
	"\tweight 0 0 1 ( 2 0 0 )\r\n"
	"\tweight 1 1 1.0 ( 1 0 0 )\r\n"
	"\tweight 2 0 0.5 ( 2 0 0 )\r\n"
	"\tweight 3 1 0.5 ( 1 0 0 )\r\n"
	"\tweight 4 0 1 ( 0 0 4 )\r\n"
	"}\r\n";

/*
 * The animation. The root animates z and qz (flags 4 | 32 = 36,
 * components 0 and 1), the arm x and qz (flags 1 | 32 = 33, components 2
 * and 3). Frame 0 is the bind pose. In frame 1 the root rises to z = 5
 * and turns 90 degrees about z, and the arm moves to x = 20 in its
 * parent's space with no turn of its own:
 *
 * root (0, 0, 5), turned 90; arm (0, 20, 0) + (0, 0, 5) = (0, 20, 5),
 * turned 90 by its parent.
 * Vertex 0: (2, 0, 0) turned is (0, 2, 0), plus the root: (0, 2, 5).
 * Vertex 1: (1, 0, 0) turned is (0, 1, 0), plus the arm: (0, 21, 5).
 * Vertex 2: (0, 11.5, 5).
 * Vertex 3: (0, 0, 4) turned is (0, 0, 4), plus the root: (0, 0, 9).
 * The plane is x = 0: (3 - 0) x (1 - 0) = (0, -2, 4) x (0, 19, 0) =
 * (-76, 0, 0), normal (-1, 0, 0).
 */
static const char t_anim_text[] =
	"MD5Version 10\n"
	"commandline \"\"\n"
	"\n"
	"numFrames 2\n"
	"numJoints 2\n"
	"frameRate 24\n"
	"numAnimatedComponents 4\n"
	"\n"
	"hierarchy {\n"
	"\t\"root\" -1 36 0 //\n"
	"\t\"arm\" 0 33 2\n"
	"}\n"
	"\n"
	"bounds {\n"
	"\t( -1 -1 -1 ) ( 11 2 5 )\n"
	"\t( -1 -1 4 ) ( 1 22 10 )\n"
	"}\n"
	"\n"
	"baseframe {\n"
	"\t( 0 0 0 ) ( 0 0 0 )\n"
	"\t( 10 0 0 ) ( 0 0 -0.70710678 )\n"
	"}\n"
	"\n"
	"frame 0 {\n"
	"\t0 0 10 -0.70710678\n"
	"}\n"
	"\n"
	"frame 1 {\n"
	"\t5 -0.70710678 20 0\n"
	"}\n";

#define T_EPS 1e-4

/* An exact-length heap copy of len bytes of text, with no NUL after it. */
static char *
t_md5_copy(const char *text, size_t len)
{
	char *buf = malloc(len ? len : 1);

	T_REQUIRE(buf != NULL);
	memcpy(buf, text, len);
	return buf;
}

static md5_status_t
t_parse_mesh_n(const char *text, size_t len, md5_model_t *m, md5_error_t *err)
{
	char *buf = t_md5_copy(text, len);
	md5_status_t st = MD5_ParseMesh(buf, len, m, err);

	free(buf);
	return st;
}

static md5_status_t
t_parse_anim_n(const char *text, size_t len, md5_anim_t *a, md5_error_t *err)
{
	char *buf = t_md5_copy(text, len);
	md5_status_t st = MD5_ParseAnim(buf, len, a, err);

	free(buf);
	return st;
}

static md5_status_t
t_parse_mesh(const char *text, md5_model_t *m, md5_error_t *err)
{
	return t_parse_mesh_n(text, strlen(text), m, err);
}

static md5_status_t
t_parse_anim(const char *text, md5_anim_t *a, md5_error_t *err)
{
	return t_parse_anim_n(text, strlen(text), a, err);
}

/* The text with the first occurrence of from replaced by to, on the heap. */
static char *
t_replace(const char *text, const char *from, const char *to)
{
	const char *at = strstr(text, from);
	size_t head, tail, n;
	char *out;

	T_REQUIRE(at != NULL);
	head = (size_t)(at - text);
	tail = strlen(at + strlen(from));
	n = head + strlen(to) + tail;
	out = malloc(n + 1);
	T_REQUIRE(out != NULL);
	memcpy(out, text, head);
	memcpy(out + head, to, strlen(to));
	memcpy(out + head + strlen(to), at + strlen(from), tail);
	out[n] = '\0';
	return out;
}

static int
t_all_zero(const void *p, size_t n)
{
	const unsigned char *b = p;
	size_t i;

	for (i = 0; i < n; i++)
	{
		if (b[i])
		{
			return 0;
		}
	}
	return 1;
}

/*
 * Expects the mesh text, edited from -> to, to be refused with the code
 * and a reason that contains the word given, and the result left empty.
 */
static void
t_mesh_refused(const char *from, const char *to, md5_status_t want,
		const char *reason)
{
	char *text = t_replace(t_mesh_text, from, to);
	md5_model_t m;
	md5_error_t err;
	md5_status_t st;

	memset(&m, 0x5a, sizeof(m));
	st = t_parse_mesh(text, &m, &err);
	if (st != want || !strstr(err.reason, reason))
	{
		t_fail(__FILE__, __LINE__, "mesh '%s' -> '%s': got %d \"%s\", want %d \"%s\"",
				from, to, (int)st, err.reason, (int)want, reason);
	}
	T_EQ_INT(err.status, st);
	T_CHECK(t_all_zero(&m, sizeof(m)));
	free(text);
}

static void
t_anim_refused(const char *from, const char *to, md5_status_t want,
		const char *reason)
{
	char *text = t_replace(t_anim_text, from, to);
	md5_anim_t a;
	md5_error_t err;
	md5_status_t st;

	memset(&a, 0x5a, sizeof(a));
	st = t_parse_anim(text, &a, &err);
	if (st != want || !strstr(err.reason, reason))
	{
		t_fail(__FILE__, __LINE__, "anim '%s' -> '%s': got %d \"%s\", want %d \"%s\"",
				from, to, (int)st, err.reason, (int)want, reason);
	}
	T_EQ_INT(err.status, st);
	T_CHECK(t_all_zero(&a, sizeof(a)));
	free(text);
}

static void
t_check_vec(const float *got, double x, double y, double z, const char *what, int i)
{
	if (fabs(got[0] - x) > T_EPS || fabs(got[1] - y) > T_EPS ||
			fabs(got[2] - z) > T_EPS)
	{
		t_fail(__FILE__, __LINE__, "%s %d: got (%.6f %.6f %.6f), want (%.6f %.6f %.6f)",
				what, i, got[0], got[1], got[2], x, y, z);
	}
}

/* ---- the valid model and animation ---- */

TEST(md5_mesh_parses)
{
	md5_model_t m;
	md5_error_t err;

	T_REQUIRE(t_parse_mesh(t_mesh_text, &m, &err) == MD5_OK);
	T_EQ_INT(err.status, MD5_OK);
	T_EQ_INT(m.num_joints, 2);
	T_EQ_STR(m.joints[0].name, "root");
	T_EQ_STR(m.joints[1].name, "arm");
	T_EQ_INT(m.joints[0].parent, -1);
	T_EQ_INT(m.joints[1].parent, 0);
	T_EQ_FLT(m.joints[0].bind.orient[3], -1.0f);
	T_CHECK(fabs(m.joints[1].bind.orient[2] + 0.70710678) < T_EPS);
	T_CHECK(fabs(m.joints[1].bind.orient[3] + 0.70710678) < T_EPS);
	T_EQ_INT(m.num_meshes, 1);
	T_EQ_STR(m.meshes[0].shader, "models/test/skin");
	T_EQ_INT(m.meshes[0].num_verts, 4);
	T_EQ_INT(m.meshes[0].num_tris, 2);
	T_EQ_INT(m.meshes[0].num_weights, 5);
	T_EQ_FLT(m.meshes[0].verts[2].st[0], 0.5f);
	T_EQ_INT(m.meshes[0].verts[2].start_weight, 2);
	T_EQ_INT(m.meshes[0].verts[2].num_weights, 2);
	T_EQ_INT(m.meshes[0].tris[1][1], 2);
	T_EQ_INT(m.meshes[0].weights[3].joint, 1);
	T_EQ_FLT(m.meshes[0].weights[3].bias, 0.5f);
	T_EQ_FLT(m.meshes[0].weights[4].pos[2], 4.0f);
	MD5_FreeModel(&m);
	T_CHECK(t_all_zero(&m, sizeof(m)));
}

TEST(md5_anim_parses)
{
	md5_anim_t a;
	md5_error_t err;

	T_REQUIRE(t_parse_anim(t_anim_text, &a, &err) == MD5_OK);
	T_EQ_INT(a.num_frames, 2);
	T_EQ_INT(a.num_joints, 2);
	T_EQ_INT(a.frame_rate, 24);
	T_EQ_INT(a.num_components, 4);
	T_EQ_STR(a.hierarchy[1].name, "arm");
	T_EQ_INT(a.hierarchy[1].parent, 0);
	T_EQ_INT(a.hierarchy[1].flags, 33);
	T_EQ_INT(a.hierarchy[1].start, 2);
	T_EQ_FLT(a.bounds[1][1][1], 22.0f);
	T_EQ_FLT(a.baseframe[1].pos[0], 10.0f);
	T_EQ_FLT(a.components[4], 5.0f);
	T_EQ_FLT(a.components[6], 20.0f);
	MD5_FreeAnim(&a);
	T_CHECK(t_all_zero(&a, sizeof(a)));
}

TEST(md5_bind_pose_skins)
{
	md5_model_t m;
	md5_pose_t joints[MD5_MAX_JOINTS];
	float pos[4 * 3], nrm[4 * 3];
	float mat[3][4];
	md5_error_t err;
	double k = 1.0 / sqrt(261.0);
	int i;

	T_REQUIRE(t_parse_mesh(t_mesh_text, &m, &err) == MD5_OK);
	T_REQUIRE(MD5_BindPose(&m, joints, MD5_MAX_JOINTS, &err) == MD5_OK);
	t_check_vec(joints[1].pos, 10, 0, 0, "joint", 1);

	T_REQUIRE(MD5_SkinMesh(&m, 0, joints, 2, pos, nrm, 4, &err) == MD5_OK);
	t_check_vec(pos + 0, 2, 0, 0, "vertex", 0);
	t_check_vec(pos + 3, 10, 1, 0, "vertex", 1);
	t_check_vec(pos + 6, 6, 0.5, 0, "vertex", 2);
	t_check_vec(pos + 9, 0, 0, 4, "vertex", 3);
	for (i = 0; i < 4; i++)
	{
		t_check_vec(nrm + 3 * i, -2 * k, 16 * k, -k, "normal", i);
	}

	/* The arm's matrix takes (1, 0, 0) to vertex 1. */
	MD5_PoseMatrix(&joints[1], mat);
	t_check_vec((float[3]){ mat[0][0] + mat[0][3], mat[1][0] + mat[1][3],
			mat[2][0] + mat[2][3] }, 10, 1, 0, "matrix", 1);

	/* Too small an output, a mesh that is not there, too few joints. */
	T_EQ_INT(MD5_SkinMesh(&m, 0, joints, 2, pos, nrm, 3, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_SkinMesh(&m, 1, joints, 2, pos, nrm, 4, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_SkinMesh(&m, -1, joints, 2, pos, nrm, 4, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_SkinMesh(&m, 0, joints, 1, pos, nrm, 4, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_BindPose(&m, joints, 1, &err), MD5_ERR_ARG);
	MD5_FreeModel(&m);
}

TEST(md5_frames_skin)
{
	md5_model_t m;
	md5_anim_t a;
	md5_pose_t bind[2], joints[2];
	float pos[4 * 3], nrm[4 * 3];
	md5_error_t err;
	int i, j;

	T_REQUIRE(t_parse_mesh(t_mesh_text, &m, &err) == MD5_OK);
	T_REQUIRE(t_parse_anim(t_anim_text, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_CheckPair(&m, &a, &err) == MD5_OK);

	/* Frame 0 is the bind pose. The orientations are the same turn: q
	 * and -q, so their dot product is 1 or -1. */
	T_REQUIRE(MD5_BindPose(&m, bind, 2, &err) == MD5_OK);
	T_REQUIRE(MD5_FrameJoints(&a, 0, joints, 2, &err) == MD5_OK);
	for (i = 0; i < 2; i++)
	{
		double dot = 0;

		for (j = 0; j < 3; j++)
		{
			T_CHECK(fabs(joints[i].pos[j] - bind[i].pos[j]) < T_EPS);
		}
		for (j = 0; j < 4; j++)
		{
			dot += joints[i].orient[j] * bind[i].orient[j];
		}
		T_CHECK(fabs(fabs(dot) - 1) < T_EPS);
	}

	T_REQUIRE(MD5_FrameJoints(&a, 1, joints, 2, &err) == MD5_OK);
	t_check_vec(joints[0].pos, 0, 0, 5, "joint", 0);
	t_check_vec(joints[1].pos, 0, 20, 5, "joint", 1);

	T_REQUIRE(MD5_SkinMesh(&m, 0, joints, 2, pos, nrm, 4, &err) == MD5_OK);
	t_check_vec(pos + 0, 0, 2, 5, "vertex", 0);
	t_check_vec(pos + 3, 0, 21, 5, "vertex", 1);
	t_check_vec(pos + 6, 0, 11.5, 5, "vertex", 2);
	t_check_vec(pos + 9, 0, 0, 9, "vertex", 3);
	for (i = 0; i < 4; i++)
	{
		t_check_vec(nrm + 3 * i, -1, 0, 0, "normal", i);
	}

	T_EQ_INT(MD5_FrameJoints(&a, 2, joints, 2, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_FrameJoints(&a, -1, joints, 2, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_FrameJoints(&a, 1, joints, 1, &err), MD5_ERR_ARG);
	MD5_FreeModel(&m);
	MD5_FreeAnim(&a);
}

/* w is -sqrt(1 - x^2 - y^2 - z^2), and 0 when that term is negative. */
TEST(md5_quat_w)
{
	md5_model_t m;
	md5_error_t err;
	char *text = t_replace(t_mesh_text, "( 0 0 -0.70710678 )", "( 0.6 0 0 )");

	T_REQUIRE(t_parse_mesh(text, &m, &err) == MD5_OK);
	T_CHECK(fabs(m.joints[1].bind.orient[3] + 0.8) < T_EPS);
	MD5_FreeModel(&m);
	free(text);

	/* Components a hair over unit length: w is 0, and x, y and z are
	 * scaled to unit length, each 1 / sqrt(3). */
	text = t_replace(t_mesh_text, "( 0 0 -0.70710678 )", "( 0.6 0.6 0.6 )");
	T_REQUIRE(t_parse_mesh(text, &m, &err) == MD5_OK);
	T_EQ_FLT(m.joints[1].bind.orient[3], 0.0f);
	t_check_vec(m.joints[1].bind.orient, 1 / sqrt(3.0), 1 / sqrt(3.0),
			1 / sqrt(3.0), "orientation", 1);
	MD5_FreeModel(&m);
	free(text);
}

/* The length of a quaternion, in double. */
static double
t_quat_len(const float q[4])
{
	return sqrt((double)q[0] * q[0] + (double)q[1] * q[1] +
			(double)q[2] * q[2] + (double)q[3] * q[3]);
}

/* Turns about different axes do not commute, so these catch a product in
 * the wrong order and a component read into the wrong axis.
 *
 * The animation's root animates qy and qz (flags 16 | 32 = 48,
 * components 0 and 1), the arm qx alone (flags 8, component 2). The base
 * frame has no turn; the arm sits at (10, 0, 0) in its parent's space.
 *
 * Frame 0: the root turns 90 degrees about z (qz = -s), the arm 90
 * degrees about x (qx = -s) in its parent's space. The arm is at (0, 10,
 * 0) and its orientation is the root's times its own, (1/2, 1/2, 1/2,
 * 1/2) up to sign.
 * Vertex 0: (0, 1, 0) on the arm, turned about x to (0, 0, 1), then
 *           about z (no change), plus the arm: (0, 10, 1).
 * Vertex 1: (1, 0, 0) on the root, turned about z: (0, 1, 0).
 * Vertex 2: (0, 0, 1) on the arm, turned about x to (0, -1, 0), then
 *           about z to (1, 0, 0), plus the arm: (1, 10, 0).
 *
 * Frame 1: the root turns 90 degrees about y (qy = -s), the arm not at
 * all. The arm is at (10, 0, 0) turned about y, (0, 0, -10).
 * Vertex 0: (0, 1, 0) is on the axis, plus the arm: (0, 1, -10).
 * Vertex 1: (1, 0, 0) turned about y: (0, 0, -1).
 * Vertex 2: (0, 0, 1) turned about y to (1, 0, 0), plus the arm:
 *           (1, 0, -10).
 */
static const char t_turn_mesh_text[] =
	"MD5Version 10\n"
	"commandline \"\"\n"
	"numJoints 2\n"
	"numMeshes 1\n"
	"joints {\n"
	"\t\"root\" -1 ( 0 0 0 ) ( 0 0 0 )\n"
	"\t\"arm\" 0 ( 10 0 0 ) ( 0 0 0 )\n"
	"}\n"
	"mesh {\n"
	"\tshader \"models/test/turn\"\n"
	"\tnumverts 3\n"
	"\tvert 0 ( 0 0 ) 0 1\n"
	"\tvert 1 ( 1 0 ) 1 1\n"
	"\tvert 2 ( 0 1 ) 2 1\n"
	"\tnumtris 1\n"
	"\ttri 0 0 1 2\n"
	"\tnumweights 3\n"
	"\tweight 0 1 1 ( 0 1 0 )\n"
	"\tweight 1 0 1 ( 1 0 0 )\n"
	"\tweight 2 1 1 ( 0 0 1 )\n"
	"}\n";

static const char t_turn_anim_text[] =
	"MD5Version 10\n"
	"commandline \"\"\n"
	"numFrames 2\n"
	"numJoints 2\n"
	"frameRate 24\n"
	"numAnimatedComponents 3\n"
	"hierarchy {\n"
	"\t\"root\" -1 48 0\n"
	"\t\"arm\" 0 8 2\n"
	"}\n"
	"bounds {\n"
	"\t( -1 -1 -1 ) ( 1 11 2 )\n"
	"\t( -1 -1 -11 ) ( 2 2 1 )\n"
	"}\n"
	"baseframe {\n"
	"\t( 0 0 0 ) ( 0 0 0 )\n"
	"\t( 10 0 0 ) ( 0 0 0 )\n"
	"}\n"
	"frame 0 {\n"
	"\t0 -0.70710678 -0.70710678\n"
	"}\n"
	"frame 1 {\n"
	"\t-0.70710678 0 0\n"
	"}\n";

TEST(md5_turns_compose)
{
	md5_model_t m;
	md5_anim_t a;
	md5_pose_t joints[2];
	float pos[3 * 3], nrm[3 * 3];
	md5_error_t err;
	double dot = 0;
	int i, f;

	T_REQUIRE(t_parse_mesh(t_turn_mesh_text, &m, &err) == MD5_OK);
	T_REQUIRE(t_parse_anim(t_turn_anim_text, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_CheckPair(&m, &a, &err) == MD5_OK);

	T_REQUIRE(MD5_FrameJoints(&a, 0, joints, 2, &err) == MD5_OK);
	t_check_vec(joints[1].pos, 0, 10, 0, "joint", 1);
	for (i = 0; i < 4; i++)
	{
		dot += 0.5 * joints[1].orient[i];
	}
	T_CHECK(fabs(fabs(dot) - 1) < T_EPS);
	T_REQUIRE(MD5_SkinMesh(&m, 0, joints, 2, pos, nrm, 3, &err) == MD5_OK);
	t_check_vec(pos + 0, 0, 10, 1, "frame 0 vertex", 0);
	t_check_vec(pos + 3, 0, 1, 0, "frame 0 vertex", 1);
	t_check_vec(pos + 6, 1, 10, 0, "frame 0 vertex", 2);

	T_REQUIRE(MD5_FrameJoints(&a, 1, joints, 2, &err) == MD5_OK);
	t_check_vec(joints[1].pos, 0, 0, -10, "joint", 1);
	T_REQUIRE(MD5_SkinMesh(&m, 0, joints, 2, pos, nrm, 3, &err) == MD5_OK);
	t_check_vec(pos + 0, 0, 1, -10, "frame 1 vertex", 0);
	t_check_vec(pos + 3, 0, 0, -1, "frame 1 vertex", 1);
	t_check_vec(pos + 6, 1, 0, -10, "frame 1 vertex", 2);

	/* Every orientation handed on is a unit quaternion. */
	for (f = 0; f < 2; f++)
	{
		T_REQUIRE(MD5_FrameJoints(&a, f, joints, 2, &err) == MD5_OK);
		for (i = 0; i < 2; i++)
		{
			T_CHECK(fabs(t_quat_len(joints[i].orient) - 1) < 1e-6);
		}
	}

	MD5_FreeModel(&m);
	MD5_FreeAnim(&a);
}

/*
 * A chain of MD5_MAX_JOINTS joints, each its parent's child, every one
 * turned the same way in its parent's space. A product of unit
 * quaternions drifts from unit length by rounding alone: without the
 * normalization after each product, the last joints here are about 6e-6
 * off; with it, about 1e-7.
 */
TEST(md5_frame_orientations_unit)
{
	t_text_t t = { NULL, 0, 0 };
	md5_anim_t a;
	md5_pose_t joints[MD5_MAX_JOINTS];
	md5_error_t err;
	double worst = 0;
	int i;

	t_text_printf(&t, "MD5Version 10\ncommandline \"\"\nnumFrames 1\n"
			"numJoints %d\nframeRate 24\nnumAnimatedComponents 0\nhierarchy {\n",
			MD5_MAX_JOINTS);
	for (i = 0; i < MD5_MAX_JOINTS; i++)
	{
		t_text_printf(&t, "\"j%d\" %d 0 0\n", i, i - 1);
	}
	t_text_printf(&t, "}\nbounds {\n( 0 0 0 ) ( 0 0 0 )\n}\nbaseframe {\n");
	for (i = 0; i < MD5_MAX_JOINTS; i++)
	{
		t_text_printf(&t, "( 1 0 0 ) ( 0.3 0.4 0.5 )\n");
	}
	t_text_printf(&t, "}\nframe 0 {\n}\n");

	T_REQUIRE(t_parse_anim_n(t.data, t.len, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_FrameJoints(&a, 0, joints, MD5_MAX_JOINTS, &err) == MD5_OK);
	for (i = 0; i < MD5_MAX_JOINTS; i++)
	{
		double d = fabs(t_quat_len(joints[i].orient) - 1);

		if (d > worst)
		{
			worst = d;
		}
	}
	if (worst > 1e-6)
	{
		t_fail(__FILE__, __LINE__, "an orientation %g off unit length", worst);
	}
	MD5_FreeAnim(&a);
	t_text_free(&t);
}

/*
 * A normal whose squared length is past float's range. Two chains of 64
 * joints, each joint (65536, 65536, 65536) or (-65536, 65536, -65536)
 * from its parent, put the chains' ends 64 times the coordinate cap out.
 * Three vertices of 16 weights with a bias of 4 each, on the end of one
 * chain, its root and the end of the other, sit near 2.7e8, so one
 * triangle's normal is near 1e17 and 2048 copies of it sum to past
 * sqrt(FLT_MAX). The normal is still a unit vector along that triangle's.
 */
#define T_CHAIN 64
#define T_HUGE_TRIS 2048

TEST(md5_huge_normal_unit)
{
	t_text_t mt = { NULL, 0, 0 }, at = { NULL, 0, 0 };
	md5_model_t m;
	md5_anim_t a;
	md5_pose_t joints[2 * T_CHAIN];
	float pos[3 * 3], nrm[3 * 3];
	md5_error_t err;
	double e1[3], e2[3], want[3], len;
	int i, k, w = 0;
	const int on[3] = { T_CHAIN - 1, 0, 2 * T_CHAIN - 1 };

	t_text_printf(&mt, "MD5Version 10\ncommandline \"\"\nnumJoints %d\n"
			"numMeshes 1\njoints {\n", 2 * T_CHAIN);
	t_text_printf(&at, "MD5Version 10\ncommandline \"\"\nnumFrames 1\n"
			"numJoints %d\nframeRate 24\nnumAnimatedComponents 0\nhierarchy {\n",
			2 * T_CHAIN);
	for (i = 0; i < 2 * T_CHAIN; i++)
	{
		int parent = (i == 0 || i == T_CHAIN) ? -1 : i - 1;

		t_text_printf(&mt, "\"j%d\" %d ( 0 0 0 ) ( 0 0 0 )\n", i, parent);
		t_text_printf(&at, "\"j%d\" %d 0 0\n", i, parent);
	}
	t_text_printf(&at, "}\nbounds {\n( 0 0 0 ) ( 0 0 0 )\n}\nbaseframe {\n");
	for (i = 0; i < 2 * T_CHAIN; i++)
	{
		t_text_printf(&at, i < T_CHAIN ? "( 65536 65536 65536 ) ( 0 0 0 )\n" :
				"( -65536 65536 -65536 ) ( 0 0 0 )\n");
	}
	t_text_printf(&at, "}\nframe 0 {\n}\n");

	t_text_printf(&mt, "}\nmesh {\nshader \"s\"\nnumverts 3\n");
	for (i = 0; i < 3; i++)
	{
		t_text_printf(&mt, "vert %d ( 0 0 ) %d %d\n", i, i * MD5_MAX_VERT_WEIGHTS,
				MD5_MAX_VERT_WEIGHTS);
	}
	t_text_printf(&mt, "numtris %d\n", T_HUGE_TRIS);
	for (i = 0; i < T_HUGE_TRIS; i++)
	{
		t_text_printf(&mt, "tri %d 0 1 2\n", i);
	}
	t_text_printf(&mt, "numweights %d\n", 3 * MD5_MAX_VERT_WEIGHTS);
	for (i = 0; i < 3; i++)
	{
		for (k = 0; k < MD5_MAX_VERT_WEIGHTS; k++)
		{
			t_text_printf(&mt, "weight %d %d 4 ( 0 0 0 )\n", w++, on[i]);
		}
	}
	t_text_printf(&mt, "}\n");

	T_REQUIRE(t_parse_mesh_n(mt.data, mt.len, &m, &err) == MD5_OK);
	T_REQUIRE(t_parse_anim_n(at.data, at.len, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_CheckPair(&m, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_FrameJoints(&a, 0, joints, 2 * T_CHAIN, &err) == MD5_OK);
	T_REQUIRE(MD5_SkinMesh(&m, 0, joints, 2 * T_CHAIN, pos, nrm, 3, &err) == MD5_OK);

	/* The vertices are where the chains put them. */
	t_check_vec((float[3]){ pos[0] / 268435456.0f, pos[1] / 268435456.0f,
			pos[2] / 268435456.0f }, 1, 1, 1, "scaled vertex", 0);
	t_check_vec((float[3]){ pos[6] / 268435456.0f, pos[7] / 268435456.0f,
			pos[8] / 268435456.0f }, -1, 1, -1, "scaled vertex", 2);

	/* The one triangle's (c - a) x (b - a), made unit in double. */
	for (k = 0; k < 3; k++)
	{
		e1[k] = (double)pos[3 + k] - pos[k];
		e2[k] = (double)pos[6 + k] - pos[k];
	}
	want[0] = e2[1] * e1[2] - e2[2] * e1[1];
	want[1] = e2[2] * e1[0] - e2[0] * e1[2];
	want[2] = e2[0] * e1[1] - e2[1] * e1[0];
	len = sqrt(want[0] * want[0] + want[1] * want[1] + want[2] * want[2]);
	T_REQUIRE(len > 0);
	for (i = 0; i < 3; i++)
	{
		t_check_vec(nrm + 3 * i, want[0] / len, want[1] / len, want[2] / len,
				"normal", i);
	}

	MD5_FreeModel(&m);
	MD5_FreeAnim(&a);
	t_text_free(&mt);
	t_text_free(&at);
}

/* ---- counts over their caps ---- */

TEST(md5_counts_over_cap)
{
	char n[32];

	snprintf(n, sizeof(n), "numJoints %d", MD5_MAX_JOINTS + 1);
	t_mesh_refused("numJoints 2", n, MD5_ERR_COUNT, "numJoints");
	t_mesh_refused("numJoints 2", "numJoints 0", MD5_ERR_COUNT, "numJoints");
	t_mesh_refused("numJoints 2", "numJoints -1", MD5_ERR_COUNT, "numJoints");
	snprintf(n, sizeof(n), "numMeshes %d", MD5_MAX_MESHES + 1);
	t_mesh_refused("numMeshes 1", n, MD5_ERR_COUNT, "numMeshes");
	t_mesh_refused("numMeshes 1", "numMeshes 0", MD5_ERR_COUNT, "numMeshes");
	snprintf(n, sizeof(n), "numverts %d", MD5_MAX_VERTS + 1);
	t_mesh_refused("numverts 4", n, MD5_ERR_COUNT, "numverts");
	snprintf(n, sizeof(n), "numtris %d", MD5_MAX_TRIS + 1);
	t_mesh_refused("numtris 2", n, MD5_ERR_COUNT, "numtris");
	snprintf(n, sizeof(n), "numweights %d", MD5_MAX_WEIGHTS + 1);
	t_mesh_refused("numweights 5", n, MD5_ERR_COUNT, "numweights");
	snprintf(n, sizeof(n), "1 ( 1 0 ) 1 %d", MD5_MAX_VERT_WEIGHTS + 1);
	t_mesh_refused("1 ( 1 0 ) 1 1", n, MD5_ERR_COUNT, "weight count");
	t_mesh_refused("1 ( 1 0 ) 1 1", "1 ( 1 0 ) 1 0", MD5_ERR_COUNT, "weight count");
	/* A count far past int. */
	t_mesh_refused("numJoints 2", "numJoints 99999999999999999999", MD5_ERR_NUMBER,
			"integer");

	snprintf(n, sizeof(n), "numFrames %d", MD5_MAX_FRAMES + 1);
	t_anim_refused("numFrames 2", n, MD5_ERR_COUNT, "numFrames");
	t_anim_refused("numFrames 2", "numFrames 0", MD5_ERR_COUNT, "numFrames");
	snprintf(n, sizeof(n), "numJoints %d", MD5_MAX_JOINTS + 1);
	t_anim_refused("numJoints 2", n, MD5_ERR_COUNT, "numJoints");
	snprintf(n, sizeof(n), "frameRate %d", MD5_MAX_FRAMERATE + 1);
	t_anim_refused("frameRate 24", n, MD5_ERR_COUNT, "frameRate");
	t_anim_refused("frameRate 24", "frameRate 0", MD5_ERR_COUNT, "frameRate");
}

/* More components than six a joint, more than the flags use, a range
 * past the end, flags past the six bits. */
TEST(md5_anim_components)
{
	t_anim_refused("numAnimatedComponents 4", "numAnimatedComponents 13",
			MD5_ERR_COUNT, "numAnimatedComponents");
	t_anim_refused("numAnimatedComponents 4", "numAnimatedComponents 5",
			MD5_ERR_COUNT, "numAnimatedComponents");
	t_anim_refused("numAnimatedComponents 4", "numAnimatedComponents 3",
			MD5_ERR_INDEX, "components");
	t_anim_refused("\"arm\" 0 33 2", "\"arm\" 0 33 3", MD5_ERR_INDEX, "components");
	t_anim_refused("\"arm\" 0 33 2", "\"arm\" 0 33 -1", MD5_ERR_INDEX, "components");
	t_anim_refused("\"arm\" 0 33 2", "\"arm\" 0 97 2", MD5_ERR_SYNTAX, "flags");
	t_anim_refused("\"arm\" 0 33 2", "\"arm\" 0 -1 2", MD5_ERR_SYNTAX, "flags");
	/* A frame with one component too few or too many. */
	t_anim_refused("5 -0.70710678 20 0\n", "5 -0.70710678 20\n", MD5_ERR_NUMBER,
			"number");
	t_anim_refused("5 -0.70710678 20 0\n", "5 -0.70710678 20 0 0\n", MD5_ERR_SYNTAX,
			"}");
}

/* ---- indexes out of range ---- */

TEST(md5_indexes_out_of_range)
{
	/* A parent that is not an earlier joint: itself, a later one, past
	 * the count, below -1. */
	t_mesh_refused("\"arm\" 0", "\"arm\" 1", MD5_ERR_INDEX, "parent");
	t_mesh_refused("\"root\" -1", "\"root\" 1", MD5_ERR_INDEX, "parent");
	t_mesh_refused("\"arm\" 0", "\"arm\" 2", MD5_ERR_INDEX, "parent");
	t_mesh_refused("\"arm\" 0", "\"arm\" -2", MD5_ERR_INDEX, "parent");
	t_anim_refused("\"arm\" 0", "\"arm\" 1", MD5_ERR_INDEX, "parent");
	t_anim_refused("\"root\" -1", "\"root\" 0", MD5_ERR_INDEX, "parent");

	/* Vertex, triangle, weight and frame numbers out of sequence. */
	t_mesh_refused("vert 3 (", "vert 4 (", MD5_ERR_INDEX, "vert");
	t_mesh_refused("tri 1 ", "tri 2 ", MD5_ERR_INDEX, "tri");
	t_mesh_refused("weight 4 ", "weight 5 ", MD5_ERR_INDEX, "weight");
	t_anim_refused("frame 1 {", "frame 2 {", MD5_ERR_INDEX, "frame");

	/* A triangle's vertex past the mesh, or negative. */
	t_mesh_refused("tri 1 0 2 3", "tri 1 0 2 4", MD5_ERR_INDEX, "triangle");
	t_mesh_refused("tri 1 0 2 3", "tri 1 0 -1 3", MD5_ERR_INDEX, "triangle");

	/* A weight's joint past the skeleton, or negative. */
	t_mesh_refused("weight 4 0 1", "weight 4 2 1", MD5_ERR_INDEX, "joint");
	t_mesh_refused("weight 4 0 1", "weight 4 -1 1", MD5_ERR_INDEX, "joint");

	/* A vertex's weights past the mesh's, or starting below 0. */
	t_mesh_refused("( 0 1 ) 4 1", "( 0 1 ) 5 1", MD5_ERR_INDEX, "weights");
	t_mesh_refused("( 0.5 0.5 ) 2 2", "( 0.5 0.5 ) 4 2", MD5_ERR_INDEX, "weights");
	t_mesh_refused("( 0 1 ) 4 1", "( 0 1 ) -1 1", MD5_ERR_INDEX, "weights");

	/* The largest int as a first index: the reason's last index is one
	 * past it, not wrapped to a negative int. */
	t_mesh_refused("( 0.5 0.5 ) 2 2", "( 0.5 0.5 ) 2147483647 2", MD5_ERR_INDEX,
			"..2147483648 ");
	t_anim_refused("\"arm\" 0 33 2", "\"arm\" 0 33 2147483647", MD5_ERR_INDEX,
			"..2147483648 ");
}

/* ---- truncation: every proper prefix of each file is refused ---- */

static void
t_prefixes(const char *text, int mesh)
{
	size_t full = strlen(text), cut, ok_from = full;
	int truncated = 0;

	/* The text's trailing white space may go. */
	while (ok_from > 0 && (text[ok_from - 1] == '\n' || text[ok_from - 1] == '\r'))
	{
		ok_from--;
	}

	for (cut = 0; cut <= full; cut++)
	{
		md5_error_t err;
		md5_status_t st;

		if (mesh)
		{
			md5_model_t m;

			st = t_parse_mesh_n(text, cut, &m, &err);
			if (st == MD5_OK)
			{
				MD5_FreeModel(&m);
			}
		}
		else
		{
			md5_anim_t a;

			st = t_parse_anim_n(text, cut, &a, &err);
			if (st == MD5_OK)
			{
				MD5_FreeAnim(&a);
			}
		}

		if ((cut >= ok_from) != (st == MD5_OK))
		{
			t_fail(__FILE__, __LINE__, "%s cut at %zu of %zu: got %d \"%s\"",
					mesh ? "mesh" : "anim", cut, full, (int)st, err.reason);
		}
		if (st == MD5_ERR_TRUNCATED)
		{
			T_CHECK(strstr(err.reason, "end of file") != NULL);
			truncated++;
		}
	}

	/* Most cuts fall between tokens or inside a number or a name. */
	T_CHECK(truncated > (int)full / 2);
}

TEST(md5_truncated)
{
	md5_model_t m;
	md5_anim_t a;
	md5_error_t err;
	const char *at;

	t_prefixes(t_mesh_text, 1);
	t_prefixes(t_anim_text, 0);

	/* Named cut points: after a count, inside a quoted name, inside a
	 * comment, inside the weights, before the last brace. */
	at = strstr(t_mesh_text, "numJoints 2") + strlen("numJoints 2");
	T_EQ_INT(t_parse_mesh_n(t_mesh_text, at - t_mesh_text, &m, &err), MD5_ERR_TRUNCATED);
	at = strstr(t_mesh_text, "\"arm") + 2;
	T_EQ_INT(t_parse_mesh_n(t_mesh_text, at - t_mesh_text, &m, &err), MD5_ERR_TRUNCATED);
	at = strstr(t_mesh_text, "// the") + 4;
	T_EQ_INT(t_parse_mesh_n(t_mesh_text, at - t_mesh_text, &m, &err), MD5_ERR_TRUNCATED);
	at = strstr(t_mesh_text, "weight 3");
	T_EQ_INT(t_parse_mesh_n(t_mesh_text, at - t_mesh_text, &m, &err), MD5_ERR_TRUNCATED);
	at = strrchr(t_mesh_text, '}');
	T_EQ_INT(t_parse_mesh_n(t_mesh_text, at - t_mesh_text, &m, &err), MD5_ERR_TRUNCATED);
	at = strstr(t_anim_text, "frame 1");
	T_EQ_INT(t_parse_anim_n(t_anim_text, at - t_anim_text, &a, &err), MD5_ERR_TRUNCATED);
	T_CHECK(strstr(err.reason, "end of file") != NULL);
	T_CHECK(err.line > 0);

	/* No text, and a null buffer. */
	T_EQ_INT(t_parse_mesh_n("", 0, &m, &err), MD5_ERR_TRUNCATED);
	T_EQ_INT(MD5_ParseMesh(NULL, 10, &m, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_ParseAnim(NULL, 10, &a, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_ParseMesh(t_mesh_text, MD5_MAX_FILE + (size_t)1, &m, &err),
			MD5_ERR_COUNT);
}

/* ---- keywords, numbers and names ---- */

TEST(md5_missing_keyword)
{
	t_mesh_refused("MD5Version 10", "MD5Version 11", MD5_ERR_SYNTAX, "MD5Version");
	t_mesh_refused("MD5Version 10", "Version 10", MD5_ERR_SYNTAX, "MD5Version");
	t_mesh_refused("commandline \"\"", "\"\"", MD5_ERR_SYNTAX, "commandline");
	t_mesh_refused("joints {", "joints", MD5_ERR_SYNTAX, "{");
	t_mesh_refused("\tshader \"models/test/skin\"\r\n", "", MD5_ERR_SYNTAX, "shader");
	t_mesh_refused("\tnumtris 2", "\tnumtri 2", MD5_ERR_SYNTAX, "numtris");
	t_mesh_refused("( 10 0 0 )", "( 10 0 0", MD5_ERR_SYNTAX, ")");
	t_mesh_refused("( 10 0 0 )", "10 0 0 )", MD5_ERR_SYNTAX, "(");
	/* A token after the end. */
	{
		size_t n = strlen(t_mesh_text);
		char *text = malloc(n + 6);
		md5_model_t m;
		md5_error_t err;

		T_REQUIRE(text != NULL);
		memcpy(text, t_mesh_text, n);
		memcpy(text + n, "mesh\n", 6);
		T_EQ_INT(t_parse_mesh(text, &m, &err), MD5_ERR_SYNTAX);
		T_CHECK(strstr(err.reason, "after") != NULL);
		free(text);
	}
	t_anim_refused("hierarchy {", "hierarchy (", MD5_ERR_SYNTAX, "{");
	t_anim_refused("bounds {", "bound {", MD5_ERR_SYNTAX, "bounds");
	t_anim_refused("baseframe {", "base {", MD5_ERR_SYNTAX, "baseframe");
	t_anim_refused("frame 0 {", "frames 0 {", MD5_ERR_SYNTAX, "frame");
}

TEST(md5_bad_numbers)
{
	t_mesh_refused("( 2 0 0 )", "( 2x 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( nan 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( NaN 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( inf 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( -infinity 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( 0x10 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( 1e39 0 0 )", MD5_ERR_NUMBER, "range");
	t_mesh_refused("( 2 0 0 )", "( 1e99999 0 0 )", MD5_ERR_NUMBER, "range");
	t_mesh_refused("( 2 0 0 )", "( 70000 0 0 )", MD5_ERR_NUMBER, "range");
	t_mesh_refused("( 2 0 0 )", "( . 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( - 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( 1.2.3 0 0 )", MD5_ERR_NUMBER, "number");
	t_mesh_refused("( 2 0 0 )", "( 1e 0 0 )", MD5_ERR_NUMBER, "number");
	/* A long run of digits is a number too long. */
	t_mesh_refused("( 2 0 0 )",
			"( 0.00000000000000000000000000000000000000000000000000000000000000000001 0 0 )",
			MD5_ERR_NUMBER, "number");
	/* A quaternion component past its range, a bias past its range. */
	t_mesh_refused("( 0 0 -0.70710678 )", "( 0 0 -1.5 )", MD5_ERR_NUMBER, "range");
	t_mesh_refused("weight 4 0 1 ", "weight 4 0 5 ", MD5_ERR_NUMBER, "range");
	/* A count that is not an integer. */
	t_mesh_refused("numJoints 2", "numJoints 2.0", MD5_ERR_NUMBER, "integer");
	t_mesh_refused("numJoints 2", "numJoints two", MD5_ERR_NUMBER, "integer");
	t_anim_refused("( 11 2 5 )", "( 11 nan 5 )", MD5_ERR_NUMBER, "number");
	t_anim_refused("5 -0.70710678 20 0", "5 -0.70710678 inf 0", MD5_ERR_NUMBER,
			"number");
	/* A frame component the flags mark as a quaternion part has the
	 * quaternion's range, as in the joints and the base frame; a
	 * position component of the same value is in range. */
	t_anim_refused("5 -0.70710678 20 0", "5 2.0 20 0", MD5_ERR_NUMBER, "range");
	t_anim_refused("5 -0.70710678 20 0", "5 -0.70710678 20 -2.0", MD5_ERR_NUMBER,
			"range");
	{
		md5_anim_t a;
		md5_error_t err;
		char *text = t_replace(t_anim_text, "5 -0.70710678 20 0", "2.0 0 2.0 0");

		T_REQUIRE(t_parse_anim(text, &a, &err) == MD5_OK);
		T_EQ_FLT(a.components[4], 2.0f);
		T_EQ_FLT(a.components[6], 2.0f);
		MD5_FreeAnim(&a);
		free(text);
	}

	/* Accepted spellings: a sign, an exponent, no leading digit. */
	{
		md5_model_t m;
		md5_error_t err;
		char *text = t_replace(t_mesh_text, "( 2 0 0 )", "( +2.0e0 -.0 0. )");

		T_REQUIRE(t_parse_mesh(text, &m, &err) == MD5_OK);
		T_EQ_FLT(m.meshes[0].weights[0].pos[0], 2.0f);
		MD5_FreeModel(&m);
		free(text);
	}
}

TEST(md5_bad_names)
{
	char name[MD5_MAX_NAME + 8];
	char from[MD5_MAX_NAME + 16];

	memset(name, 'a', MD5_MAX_NAME);
	name[MD5_MAX_NAME] = '\0';
	snprintf(from, sizeof(from), "\"%s\" -1", name);
	t_mesh_refused("\"root\" -1", from, MD5_ERR_COUNT, "name");
	/* One shorter fits. */
	{
		md5_model_t m;
		md5_error_t err;
		char *text;

		name[MD5_MAX_NAME - 1] = '\0';
		snprintf(from, sizeof(from), "\"%s\" -1", name);
		text = t_replace(t_mesh_text, "\"root\" -1", from);
		T_REQUIRE(t_parse_mesh(text, &m, &err) == MD5_OK);
		T_EQ_INT((int)strlen(m.joints[0].name), MD5_MAX_NAME - 1);
		MD5_FreeModel(&m);
		free(text);
	}
	/* A quoted string may not span lines, nor hold a NUL. */
	t_mesh_refused("\"root\"", "\"ro\not\"", MD5_ERR_SYNTAX, "string");
	{
		char text[sizeof(t_mesh_text)];
		md5_model_t m;
		md5_error_t err;

		memcpy(text, t_mesh_text, sizeof(text));
		text[strstr(t_mesh_text, "\"root\"") - t_mesh_text + 2] = '\0';
		T_EQ_INT(t_parse_mesh_n(text, sizeof(text) - 1, &m, &err), MD5_ERR_SYNTAX);
		/* nor anywhere else */
		memcpy(text, t_mesh_text, sizeof(text));
		text[5] = '\0';
		T_EQ_INT(t_parse_mesh_n(text, sizeof(text) - 1, &m, &err), MD5_ERR_SYNTAX);
	}
}

/* ---- a mesh and an animation that disagree ---- */

static void
t_pair_refused(const char *from, const char *to, const char *reason)
{
	char *text = t_replace(t_anim_text, from, to);
	md5_model_t m;
	md5_anim_t a;
	md5_error_t err;

	T_REQUIRE(t_parse_mesh(t_mesh_text, &m, &err) == MD5_OK);
	T_REQUIRE(t_parse_anim(text, &a, &err) == MD5_OK);
	T_EQ_INT(MD5_CheckPair(&m, &a, &err), MD5_ERR_MISMATCH);
	if (!strstr(err.reason, reason))
	{
		t_fail(__FILE__, __LINE__, "pair '%s' -> '%s': \"%s\", want \"%s\"",
				from, to, err.reason, reason);
	}
	MD5_FreeModel(&m);
	MD5_FreeAnim(&a);
	free(text);
}

TEST(md5_pair_mismatch)
{
	t_pair_refused("\"arm\" 0 33 2", "\"leg\" 0 33 2", "name");
	t_pair_refused("\"arm\" 0 33 2", "\"arm\" -1 33 2", "parent");
	/* A third joint the mesh does not have. */
	{
		char *one = t_replace(t_anim_text, "numJoints 2", "numJoints 3");
		char *two = t_replace(one, "\"arm\" 0 33 2\n", "\"arm\" 0 33 2\n\t\"tip\" 1 0 4\n");
		char *three = t_replace(two, "( 10 0 0 ) ( 0 0 -0.70710678 )\n",
				"( 10 0 0 ) ( 0 0 -0.70710678 )\n\t( 1 0 0 ) ( 0 0 0 )\n");
		md5_model_t m;
		md5_anim_t a;
		md5_error_t err;

		T_REQUIRE(t_parse_mesh(t_mesh_text, &m, &err) == MD5_OK);
		T_REQUIRE(t_parse_anim(three, &a, &err) == MD5_OK);
		T_EQ_INT(MD5_CheckPair(&m, &a, &err), MD5_ERR_MISMATCH);
		T_CHECK(strstr(err.reason, "joint count") != NULL);
		MD5_FreeModel(&m);
		MD5_FreeAnim(&a);
		free(one);
		free(two);
		free(three);
	}
}

/* ---- a general composition, and the frame caps by kind (review round 2) ---- */

/* The rotation matrix of a stored quaternion (x, y, z, w = -sqrt(1 - ...)),
 * by Rodrigues' formula in double, independent of md5.c's product. */
static void
t_rot(double x, double y, double z, double r[3][3])
{
	double w = -sqrt(1 - x * x - y * y - z * z);
	double s = sqrt(x * x + y * y + z * z);
	double th = 2 * atan2(s, w);
	double k[3] = { x / s, y / s, z / s };
	double c = cos(th), sn = sin(th);
	double K[3][3] = { { 0, -k[2], k[1] }, { k[2], 0, -k[0] },
			{ -k[1], k[0], 0 } };
	int i, j;

	for (i = 0; i < 3; i++)
	{
		for (j = 0; j < 3; j++)
		{
			r[i][j] = (i == j ? c : 0) + sn * K[i][j] +
					(1 - c) * k[i] * k[j];
		}
	}
}

static void
t_mv(double r[3][3], const double v[3], double o[3])
{
	int i;

	for (i = 0; i < 3; i++)
	{
		o[i] = r[i][0] * v[0] + r[i][1] * v[1] + r[i][2] * v[2];
	}
}

/* Both joints turn about all three axes: the root animates qx, qy, qz
 * (flags 56, components 0..2), the arm too (components 3..5). */
static const char t_gen_mesh_text[] =
	"MD5Version 10\n"
	"commandline \"\"\n"
	"numJoints 2\n"
	"numMeshes 1\n"
	"joints {\n"
	"\t\"root\" -1 ( 0 0 0 ) ( 0 0 0 )\n"
	"\t\"arm\" 0 ( 10 -3 7 ) ( 0 0 0 )\n"
	"}\n"
	"mesh {\n"
	"\tshader \"models/test/general\"\n"
	"\tnumverts 3\n"
	"\tvert 0 ( 0 0 ) 0 1\n"
	"\tvert 1 ( 1 0 ) 1 1\n"
	"\tvert 2 ( 0 1 ) 2 1\n"
	"\tnumtris 1\n"
	"\ttri 0 0 1 2\n"
	"\tnumweights 3\n"
	"\tweight 0 1 1 ( 1 2 3 )\n"
	"\tweight 1 1 1 ( -2 0.5 1 )\n"
	"\tweight 2 1 1 ( 0 -1 2 )\n"
	"}\n";

static const char t_gen_anim_text[] =
	"MD5Version 10\n"
	"commandline \"\"\n"
	"numFrames 1\n"
	"numJoints 2\n"
	"frameRate 24\n"
	"numAnimatedComponents 6\n"
	"hierarchy {\n"
	"\t\"root\" -1 56 0\n"
	"\t\"arm\" 0 56 3\n"
	"}\n"
	"bounds {\n"
	"\t( -20 -20 -20 ) ( 20 20 20 )\n"
	"}\n"
	"baseframe {\n"
	"\t( 0 0 0 ) ( 0 0 0 )\n"
	"\t( 10 -3 7 ) ( 0 0 0 )\n"
	"}\n"
	"frame 0 {\n"
	"\t0.1 0.2 0.3 -0.4 0.5 0.2\n"
	"}\n";

TEST(md5_general_turns)
{
	static const double w[3][3] = { { 1, 2, 3 }, { -2, 0.5, 1 }, { 0, -1, 2 } };
	static const double base[3] = { 10, -3, 7 };
	md5_model_t m;
	md5_anim_t a;
	md5_pose_t joints[2];
	float pos[3 * 3], nrm[3 * 3], mat[3][4];
	double rp[3][3], rc[3][3], arm[3], t[3], u[3];
	md5_error_t err;
	int i, j;

	T_REQUIRE(t_parse_mesh(t_gen_mesh_text, &m, &err) == MD5_OK);
	T_REQUIRE(t_parse_anim(t_gen_anim_text, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_CheckPair(&m, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_FrameJoints(&a, 0, joints, 2, &err) == MD5_OK);
	T_REQUIRE(MD5_SkinMesh(&m, 0, joints, 2, pos, nrm, 3, &err) == MD5_OK);

	t_rot(0.1, 0.2, 0.3, rp);
	t_rot(-0.4, 0.5, 0.2, rc);
	t_mv(rp, base, arm);
	t_check_vec(joints[1].pos, arm[0], arm[1], arm[2], "general joint", 1);

	MD5_PoseMatrix(&joints[1], mat);
	for (i = 0; i < 3; i++)
	{
		double want[3], got[3];

		t_mv(rc, w[i], t);
		t_mv(rp, t, u);
		for (j = 0; j < 3; j++)
		{
			want[j] = arm[j] + u[j];
		}
		t_check_vec(pos + 3 * i, want[0], want[1], want[2], "general vertex", i);

		/* The matrix times (w, 1), all three columns. */
		for (j = 0; j < 3; j++)
		{
			got[j] = (double)mat[j][0] * w[i][0] + (double)mat[j][1] * w[i][1] +
					(double)mat[j][2] * w[i][2] + mat[j][3];
		}
		if (fabs(got[0] - want[0]) > T_EPS || fabs(got[1] - want[1]) > T_EPS ||
				fabs(got[2] - want[2]) > T_EPS)
		{
			t_fail(__FILE__, __LINE__,
					"general matrix %d: got (%.6f %.6f %.6f), want (%.6f %.6f %.6f)",
					i, got[0], got[1], got[2], want[0], want[1], want[2]);
		}
	}

	MD5_FreeModel(&m);
	MD5_FreeAnim(&a);
}

/* The frame cap follows the kind of the component: 2.0 is a position but
 * not a quaternion part, and a component two joints share takes the
 * smaller cap. */
TEST(md5_frame_caps_by_kind)
{
	char *text;
	md5_anim_t a;
	md5_error_t err;
	md5_status_t st;

	/* A quaternion x, the root's component 0. */
	text = t_replace(t_gen_anim_text, "0.1 0.2 0.3 -0.4 0.5 0.2",
			"2.0 0.2 0.3 -0.4 0.5 0.2");
	st = t_parse_anim(text, &a, &err);
	T_EQ_INT(st, MD5_ERR_NUMBER);
	T_CHECK(strstr(err.reason, "range") != NULL);
	free(text);

	/* A quaternion z, the arm's component 5. */
	text = t_replace(t_gen_anim_text, "0.1 0.2 0.3 -0.4 0.5 0.2",
			"0.1 0.2 0.3 -0.4 0.5 2.0");
	st = t_parse_anim(text, &a, &err);
	T_EQ_INT(st, MD5_ERR_NUMBER);
	T_CHECK(strstr(err.reason, "range") != NULL);
	free(text);

	/* The ranges overlap: the root reads components 0..2 as a quaternion,
	 * the arm the same three as positions. The quaternion reader comes
	 * first, and its cap holds. */
	{
		char *one = t_replace(t_gen_anim_text, "\"arm\" 0 56 3", "\"arm\" 0 7 0");
		char *ok = t_replace(one, "0.1 0.2 0.3 -0.4 0.5 0.2", "0.1 0 0 0 0 0");
		char *bad = t_replace(one, "0.1 0.2 0.3 -0.4 0.5 0.2", "2.0 0 0 0 0 0");

		T_REQUIRE(t_parse_anim(ok, &a, &err) == MD5_OK);
		T_EQ_FLT(a.components[0], 0.1f);
		MD5_FreeAnim(&a);
		st = t_parse_anim(bad, &a, &err);
		T_EQ_INT(st, MD5_ERR_NUMBER);
		T_CHECK(strstr(err.reason, "range") != NULL);
		free(one);
		free(ok);
		free(bad);
	}
}

/* ---- a bounded mutation run (TASK274) ---- */

/* xorshift32: the same sequence on every libc, unlike rand(). */
static unsigned t_fz_state;

static unsigned
t_fz_next(void)
{
	unsigned x = t_fz_state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	t_fz_state = x;
	return x;
}

static unsigned
t_fz_below(unsigned n)
{
	return t_fz_next() % n;
}

static const char *const t_fz_tokens[] = {
	"0", "-1", "1", "2147483647", "-2147483648", "4294967295", "4294967296",
	"99999999999999999999", "1e39", "-1e39", "1e-39", "nan", "inf", "-inf",
	"0x7fffffff", "//", "/*", "*/", "\"", "\"\"", "{", "}", "(", ")", "\n",
	"\r\n", "\t", " ", "1024", "128", "129", "16384", "8193", "65536.5",
	"-0", ".", "-", "+", "e", "\\"
};
#define T_FZ_NTOKENS ((unsigned)(sizeof(t_fz_tokens) / sizeof(t_fz_tokens[0])))

/* One mutation of text (len bytes) on the heap, its length in *outlen.
 * The result is an exact-length allocation with no NUL after it. */
static char *
t_fz_mutate(const char *text, size_t len, int count, size_t *outlen)
{
	size_t cap = len * 4 + 4096, n = len;
	char *w = malloc(cap);
	char *out;
	int k;

	T_REQUIRE(w != NULL);
	memcpy(w, text, len);
	for (k = 0; k < count; k++)
	{
		unsigned kind = t_fz_below(5);

		if (n == 0)
		{
			kind = 1;
		}
		if (kind == 0) /* flip a byte */
		{
			w[t_fz_below((unsigned)n)] ^= (char)(1u << t_fz_below(8));
		}
		else if (kind == 1) /* insert a token */
		{
			const char *tok = t_fz_tokens[t_fz_below(T_FZ_NTOKENS)];
			size_t tl = strlen(tok), at = n ? t_fz_below((unsigned)n + 1) : 0;

			if (n + tl < cap)
			{
				memmove(w + at + tl, w + at, n - at);
				memcpy(w + at, tok, tl);
				n += tl;
			}
		}
		else if (kind == 2) /* delete a span */
		{
			size_t at = t_fz_below((unsigned)n);
			size_t dl = 1 + t_fz_below(16);

			if (at + dl > n)
			{
				dl = n - at;
			}
			memmove(w + at, w + at + dl, n - at - dl);
			n -= dl;
		}
		else if (kind == 3) /* truncate */
		{
			if (t_fz_below(4) == 0)
			{
				n = t_fz_below((unsigned)n + 1);
			}
		}
		else /* duplicate a span */
		{
			size_t at = t_fz_below((unsigned)n);
			size_t dl = 1 + t_fz_below(64);
			size_t to = t_fz_below((unsigned)n + 1);

			if (at + dl > n)
			{
				dl = n - at;
			}
			if (n + dl < cap)
			{
				char *tmp = malloc(dl);

				T_REQUIRE(tmp != NULL);
				memcpy(tmp, w + at, dl);
				memmove(w + to + dl, w + to, n - to);
				memcpy(w + to, tmp, dl);
				free(tmp);
				n += dl;
			}
		}
	}
	out = malloc(n ? n : 1);
	T_REQUIRE(out != NULL);
	memcpy(out, w, n);
	free(w);
	*outlen = n;
	return out;
}

static int
t_fz_finite_pose(const md5_pose_t *p)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		if (!isfinite(p->pos[i]))
		{
			return 0;
		}
	}
	for (i = 0; i < 4; i++)
	{
		if (!isfinite(p->orient[i]))
		{
			return 0;
		}
	}
	return 1;
}

static int
t_fz_skin_finite(const md5_model_t *m, const md5_pose_t *joints, int nj)
{
	int mi;

	for (mi = 0; mi < m->num_meshes; mi++)
	{
		int nv = m->meshes[mi].num_verts, i;
		float *pos = malloc((size_t)nv * 3 * sizeof(float));
		float *nrm = malloc((size_t)nv * 3 * sizeof(float));
		md5_error_t err;
		int ok = 1;

		T_REQUIRE(pos != NULL && nrm != NULL);
		if (MD5_SkinMesh(m, mi, joints, nj, pos, nrm, nv, &err) != MD5_OK)
		{
			ok = 0;
		}
		for (i = 0; ok && i < nv * 3; i++)
		{
			if (!isfinite(pos[i]) || !isfinite(nrm[i]))
			{
				ok = 0;
			}
		}
		free(pos);
		free(nrm);
		if (!ok)
		{
			return 0;
		}
	}
	return 1;
}

static int t_fz_accepted_meshes, t_fz_accepted_anims, t_fz_paired;
/* Acceptances of the mutants alone: the counters above also count the
 * unmutated partner of each pair. */
static int t_fz_mutant_meshes, t_fz_mutant_anims;

/* The MD5_Parse* functions md5_mutations calls, each with its number of
 * calls. The check functions below bump the entry of the parser they
 * call, so a name listed here and never called fails the case, and
 * md5_mutation_covers_header compares the names with md5.h. */
enum { T_FZ_MESH, T_FZ_ANIM, T_FZ_SCALE };
static struct
{
	const char *name;
	int calls;
} t_fz_parsers[] =
{
	{ "MD5_ParseMesh", 0 },
	{ "MD5_ParseAnim", 0 },
	{ "MD5_ParseScale", 0 }
};

/* Parses one buffer and checks the refusal or the accepted model. */
static int
t_fz_check_mesh(const char *buf, size_t len, md5_model_t *m)
{
	md5_error_t err;
	md5_status_t st;
	md5_pose_t bind[MD5_MAX_JOINTS];
	int i;

	memset(m, 0x5a, sizeof(*m));
	memset(&err, 0x5a, sizeof(err));
	t_fz_parsers[T_FZ_MESH].calls++;
	st = MD5_ParseMesh(buf, len, m, &err);
	if (st != MD5_OK)
	{
		T_CHECK(t_all_zero(m, sizeof(*m)));
		T_CHECK(memchr(err.reason, '\0', sizeof(err.reason)) != NULL);
		return 0;
	}
	t_fz_accepted_meshes++;
	T_REQUIRE(MD5_BindPose(m, bind, MD5_MAX_JOINTS, &err) == MD5_OK);
	for (i = 0; i < m->num_joints; i++)
	{
		T_CHECK(t_fz_finite_pose(&m->joints[i].bind));
		T_CHECK(t_fz_finite_pose(&bind[i]));
	}
	T_CHECK(t_fz_skin_finite(m, bind, m->num_joints));
	return 1;
}

static int
t_fz_check_anim(const char *buf, size_t len, md5_anim_t *a)
{
	md5_error_t err;
	md5_status_t st;

	memset(a, 0x5a, sizeof(*a));
	memset(&err, 0x5a, sizeof(err));
	t_fz_parsers[T_FZ_ANIM].calls++;
	st = MD5_ParseAnim(buf, len, a, &err);
	if (st != MD5_OK)
	{
		T_CHECK(t_all_zero(a, sizeof(*a)));
		T_CHECK(memchr(err.reason, '\0', sizeof(err.reason)) != NULL);
		return 0;
	}
	t_fz_accepted_anims++;
	return 1;
}

/* Every frame of a matched pair, skinned: all values finite. */
static void
t_fz_check_pair(const md5_model_t *m, const md5_anim_t *a)
{
	md5_pose_t joints[MD5_MAX_JOINTS];
	md5_error_t err;
	int f, i;

	if (MD5_CheckPair(m, a, &err) != MD5_OK)
	{
		return;
	}
	t_fz_paired++;
	for (f = 0; f < a->num_frames; f++)
	{
		T_REQUIRE(MD5_FrameJoints(a, f, joints, MD5_MAX_JOINTS, &err) == MD5_OK);
		for (i = 0; i < a->num_joints; i++)
		{
			T_CHECK(t_fz_finite_pose(&joints[i]));
		}
		T_CHECK(t_fz_skin_finite(m, joints, a->num_joints));
	}
}

/* 100,000 mutants of each of the four texts (and 100,000 of the scale text), one to six edits each, from a
 * fixed seed. A mutant mesh is paired with the plain animation of its
 * family, a mutant animation with the plain mesh, and the two mutants
 * with each other. */
#define T_FZ_ITERS 100000

static int t_fz_accepted_scales;
static void t_fz_scale_family(void);

TEST(md5_mutations)
{
	static const char *const mesh_src[2] = { t_mesh_text, t_gen_mesh_text };
	static const char *const anim_src[2] = { t_anim_text, t_gen_anim_text };
	int fam, it;

	t_fz_state = 0x2f6e2b1u;
	for (fam = 0; fam < 2; fam++)
	{
		size_t pml = strlen(mesh_src[fam]), pal = strlen(anim_src[fam]);

		for (it = 0; it < T_FZ_ITERS; it++)
		{
			size_t ml, al;
			char *mb = t_fz_mutate(mesh_src[fam], pml,
					1 + (int)t_fz_below(6), &ml);
			char *ab = t_fz_mutate(anim_src[fam], pal,
					1 + (int)t_fz_below(6), &al);
			md5_model_t m, m0;
			md5_anim_t a, a0;
			int mok = t_fz_check_mesh(mb, ml, &m);
			int aok = t_fz_check_anim(ab, al, &a);

			t_fz_mutant_meshes += mok;
			t_fz_mutant_anims += aok;

			if (mok && aok)
			{
				t_fz_check_pair(&m, &a);
			}
			if (mok && t_fz_check_anim(anim_src[fam], pal, &a0))
			{
				t_fz_check_pair(&m, &a0);
				MD5_FreeAnim(&a0);
			}
			if (aok && t_fz_check_mesh(mesh_src[fam], pml, &m0))
			{
				t_fz_check_pair(&m0, &a);
				MD5_FreeModel(&m0);
			}
			if (mok)
			{
				MD5_FreeModel(&m);
			}
			if (aok)
			{
				MD5_FreeAnim(&a);
			}
			free(mb);
			free(ab);
		}
	}
	/* The run must reach the accepting paths, or it checks nothing. */
	T_CHECK(t_fz_mutant_meshes > 0);
	T_CHECK(t_fz_mutant_anims > 0);
	T_CHECK(t_fz_paired > 0);
	/* The md5scale, from the same stream, after the others. */
	t_fz_scale_family();
	T_CHECK(t_fz_accepted_scales > 0);
	for (it = 0; it < (int)(sizeof(t_fz_parsers) / sizeof(t_fz_parsers[0])); it++)
	{
		if (t_fz_parsers[it].calls <= 0)
		{
			t_fail(__FILE__, __LINE__, "%s is listed in t_fz_parsers and never called",
					t_fz_parsers[it].name);
		}
	}
	printf("md5_mutations: %d mutant meshes, %d mutant anims and %d mutant scales parsed "
			"(%d meshes and %d anims with their partners), %d pairs checked\n",
			t_fz_mutant_meshes, t_fz_mutant_anims, t_fz_accepted_scales,
			t_fz_accepted_meshes, t_fz_accepted_anims, t_fz_paired);
}

/* The names of the MD5_Parse* identifiers md5.h holds, each once, found in
 * the file at path (run from the source root, as the pins are). Every
 * identifier counts wherever it stands (after a tab, before a line end,
 * in a comment), so a declaration in any spelling is seen; the cost is
 * that a comment naming a new MD5_Parse* identifier asks for a case too.
 * -1 when the file cannot be read. */
static int
t_fz_header_parsers(const char *path, char names[][64], int max)
{
	FILE *f = fopen(path, "rb");
	char line[512];
	int n = 0;

	if (f == NULL)
	{
		return -1;
	}
	while (fgets(line, sizeof(line), f) != NULL)
	{
		const char *p = line;

		while ((p = strstr(p, "MD5_Parse")) != NULL)
		{
			size_t k = 0;
			int seen = 0, i;

			while ((p[k] >= 'A' && p[k] <= 'Z') || (p[k] >= 'a' && p[k] <= 'z')
					|| (p[k] >= '0' && p[k] <= '9') || p[k] == '_')
			{
				k++;
			}
			if (p == line || !((p[-1] >= 'A' && p[-1] <= 'Z')
					|| (p[-1] >= 'a' && p[-1] <= 'z')
					|| (p[-1] >= '0' && p[-1] <= '9') || p[-1] == '_'))
			{
				for (i = 0; i < n; i++)
				{
					seen |= strlen(names[i]) == k && memcmp(names[i], p, k) == 0;
				}
				if (!seen && k < 64 && n < max)
				{
					memcpy(names[n], p, k);
					names[n][k] = '\0';
					n++;
				}
			}
			p += k;
		}
	}
	fclose(f);
	return n;
}

/* A parser the header declares and the table lacks, or -1 when the header
 * has none to read. The header's path is a parameter so the mutant below
 * can feed a changed copy. */
static int
t_fz_uncovered(const char *path, char *name, size_t namelen)
{
	char names[16][64];
	int n = t_fz_header_parsers(path, names, 16), i, j, missing = 0;

	if (n <= 0)
	{
		return -1;
	}
	for (i = 0; i < n; i++)
	{
		int found = 0;

		for (j = 0; j < (int)(sizeof(t_fz_parsers) / sizeof(t_fz_parsers[0])); j++)
		{
			found |= strcmp(names[i], t_fz_parsers[j].name) == 0;
		}
		if (!found)
		{
			if (!missing)
			{
				snprintf(name, namelen, "%s", names[i]);
			}
			missing++;
		}
	}
	return missing;
}

TEST(md5_mutation_covers_header)
{
	char name[64] = "";
	int r = t_fz_uncovered("src/client/refresh/files/md5.h", name, sizeof(name));

	if (r < 0)
	{
		t_fail(__FILE__, __LINE__,
				"cannot read src/client/refresh/files/md5.h; run from the source root");
	}
	else if (r != 0)
	{
		t_fail(__FILE__, __LINE__,
				"md5.h declares %d MD5_Parse* function(s) that md5_mutations does not exercise (first: %s); add it to t_fz_parsers and to the case",
				r, name);
	}
}

/* ---- the md5scale ---- */

/* t_anim_text's: the root (which has a child) at half size in frame 1,
 * the arm hidden in frame 0. */
static const char t_scale_text[] =
	"{\r\n"
	"\t\"root\": {\r\n"
	"\t\t\"1\": 0.5\r\n"
	"\t},\r\n"
	"\t\"arm\": { \"0\": 0, \"1\":1 }\r\n"
	"}";

static md5_status_t
t_parse_scale_n(const char *text, size_t len, md5_scale_t *s, md5_error_t *err)
{
	char *buf = t_md5_copy(text, len);
	md5_anim_t a;
	md5_error_t aerr;
	md5_status_t st;

	T_REQUIRE(t_parse_anim(t_anim_text, &a, &aerr) == MD5_OK);
	memset(s, 0x5a, sizeof(*s));
	st = MD5_ParseScale(buf, len, &a, s, err);
	MD5_FreeAnim(&a);
	free(buf);
	return st;
}

/* T_FZ_ITERS mutants of t_scale_text for t_anim_text, one to six edits each:
 * a refusal leaves the result zeroed with a NUL-terminated reason, an
 * accepted scale has the animation's shape and every value from 0 to
 * MD5_MAX_SCALE. */
static void
t_fz_scale_family(void)
{
	size_t sl = strlen(t_scale_text);
	md5_anim_t a;
	md5_error_t err;
	int it;

	T_REQUIRE(t_parse_anim(t_anim_text, &a, &err) == MD5_OK);
	for (it = 0; it < T_FZ_ITERS; it++)
	{
		size_t ml;
		char *mb = t_fz_mutate(t_scale_text, sl, 1 + (int)t_fz_below(6), &ml);
		md5_scale_t s;
		md5_status_t st;
		int i, n;

		memset(&s, 0x5a, sizeof(s));
		memset(&err, 0x5a, sizeof(err));
		t_fz_parsers[T_FZ_SCALE].calls++;
		st = MD5_ParseScale(mb, ml, &a, &s, &err);
		if (st != MD5_OK)
		{
			T_CHECK(t_all_zero(&s, sizeof(s)));
			T_CHECK(memchr(err.reason, '\0', sizeof(err.reason)) != NULL);
		}
		else
		{
			t_fz_accepted_scales++;
			T_CHECK(s.num_frames == a.num_frames);
			T_CHECK(s.num_joints == a.num_joints);
			n = s.num_frames * s.num_joints;
			for (i = 0; i < n; i++)
			{
				T_CHECK(isfinite(s.scale[i]) && s.scale[i] >= 0.0f
						&& s.scale[i] <= MD5_MAX_SCALE);
			}
			MD5_FreeScale(&s);
		}
		free(mb);
	}
	MD5_FreeAnim(&a);
}

/* t_scale_text, edited from -> to, refused with the code and a reason that contains the word, the result empty. */
static void
t_scale_refused(const char *from, const char *to, md5_status_t want, const char *reason)
{
	char *text = t_replace(t_scale_text, from, to);
	md5_scale_t s;
	md5_error_t err;
	md5_status_t st = t_parse_scale_n(text, strlen(text), &s, &err);

	if (st != want || !strstr(err.reason, reason))
	{
		t_fail(__FILE__, __LINE__, "scale '%s' -> '%s': got %d \"%s\", want %d \"%s\"",
				from, to, (int)st, err.reason, (int)want, reason);
	}
	T_EQ_INT(err.status, st);
	T_CHECK(t_all_zero(&s, sizeof(s)));
	free(text);
}

static void
t_scale_accepted(const char *from, const char *to, int index, float want)
{
	char *text = t_replace(t_scale_text, from, to);
	md5_scale_t s;
	md5_error_t err;

	if (t_parse_scale_n(text, strlen(text), &s, &err) != MD5_OK)
	{
		t_fail(__FILE__, __LINE__, "scale '%s' -> '%s': refused: %s", from, to, err.reason);
		free(text);
		return;
	}
	T_EQ_FLT(s.scale[index], want);
	MD5_FreeScale(&s);
	free(text);
}

TEST(md5_scale_parses)
{
	md5_scale_t s;
	md5_error_t err;

	T_REQUIRE(t_parse_scale_n(t_scale_text, strlen(t_scale_text), &s, &err) == MD5_OK);
	T_EQ_INT(err.status, MD5_OK);
	T_EQ_INT(s.num_frames, 2);
	T_EQ_INT(s.num_joints, 2);
	T_EQ_FLT(s.scale[0], 1.0f);   /* frame 0, root: not named */
	T_EQ_FLT(s.scale[1], 0.0f);   /* frame 0, arm */
	T_EQ_FLT(s.scale[2], 0.5f);   /* frame 1, root */
	T_EQ_FLT(s.scale[3], 1.0f);   /* frame 1, arm */
	MD5_FreeScale(&s);
	T_CHECK(t_all_zero(&s, sizeof(s)));

	/* no joint, and a joint with no frame */
	T_REQUIRE(t_parse_scale_n("{ }", 3, &s, &err) == MD5_OK);
	T_EQ_FLT(s.scale[2], 1.0f);
	MD5_FreeScale(&s);
	t_scale_accepted("\r\n\t\t\"1\": 0.5\r\n\t", "", 2, 1.0f);
}

/* Both frames over two meshes: a scale sizes what hangs on its own joint, about that joint, in its own frame. */
TEST(md5_scale_skins)
{
	char *two = t_replace(t_mesh_text, "numMeshes 1", "numMeshes 2");
	const char *block = strstr(t_mesh_text, "mesh {");
	char *text = malloc(strlen(two) + strlen(block) + 1);
	md5_model_t m;
	md5_anim_t a;
	md5_scale_t s;
	md5_pose_t joints[2];
	float pos[4 * 3], nrm[4 * 3];
	md5_error_t err;
	int i;

	T_REQUIRE(text != NULL);
	strcpy(text, two);
	strcat(text, block);
	T_REQUIRE(t_parse_mesh(text, &m, &err) == MD5_OK);
	T_REQUIRE(t_parse_anim(t_anim_text, &a, &err) == MD5_OK);
	T_REQUIRE(t_parse_scale_n(t_scale_text, strlen(t_scale_text), &s, &err) == MD5_OK);

	for (i = 0; i < 2; i++)
	{
		/* frame 0: the arm's own weight is the arm's place, the root's are whole */
		T_REQUIRE(MD5_FrameJoints(&a, 0, joints, 2, &err) == MD5_OK);
		T_REQUIRE(MD5_ScaleJoints(&s, 0, joints, 2, &err) == MD5_OK);
		T_REQUIRE(MD5_SkinMesh(&m, i, joints, 2, pos, nrm, 4, &err) == MD5_OK);
		t_check_vec(pos + 0, 2, 0, 0, "frame 0 vertex", 0);
		t_check_vec(pos + 3, 10, 0, 0, "frame 0 vertex", 1);
		t_check_vec(pos + 6, 6, 0, 0, "frame 0 vertex", 2);
		t_check_vec(pos + 9, 0, 0, 4, "frame 0 vertex", 3);

		/* frame 1: the root's weights are half as far from it; its child is where it was, and whole */
		T_REQUIRE(MD5_FrameJoints(&a, 1, joints, 2, &err) == MD5_OK);
		T_REQUIRE(MD5_ScaleJoints(&s, 1, joints, 2, &err) == MD5_OK);
		t_check_vec(joints[1].pos, 0, 20, 5, "the child", 1);
		T_REQUIRE(MD5_SkinMesh(&m, i, joints, 2, pos, nrm, 4, &err) == MD5_OK);
		t_check_vec(pos + 0, 0, 1, 5, "frame 1 vertex", 0);
		t_check_vec(pos + 3, 0, 21, 5, "frame 1 vertex", 1);
		t_check_vec(pos + 6, 0, 11, 5, "frame 1 vertex", 2);
		t_check_vec(pos + 9, 0, 0, 7, "frame 1 vertex", 3);
	}

	/* the next frame's joints come whole again */
	T_REQUIRE(MD5_FrameJoints(&a, 1, joints, 2, &err) == MD5_OK);
	T_EQ_FLT(joints[0].scale, 1.0f);
	T_REQUIRE(MD5_BindPose(&m, joints, 2, &err) == MD5_OK);
	T_EQ_FLT(joints[0].scale, 1.0f);
	T_EQ_FLT(joints[1].scale, 1.0f);

	/* a frame past the animation, and another skeleton */
	T_EQ_INT(MD5_ScaleJoints(&s, 2, joints, 2, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_ScaleJoints(&s, -1, joints, 2, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_ScaleJoints(&s, 0, joints, 1, &err), MD5_ERR_ARG);
	T_EQ_INT(MD5_ScaleJoints(NULL, 0, joints, 2, &err), MD5_ERR_ARG);
	MD5_FreeScale(&s);
	T_EQ_INT(MD5_ScaleJoints(&s, 0, joints, 0, &err), MD5_ERR_ARG);
	MD5_FreeModel(&m);
	MD5_FreeAnim(&a);
	free(two);
	free(text);
}

/* a scale sizes all three axes: one weight along each, the root at half size */
TEST(md5_scale_every_axis)
{
	md5_pose_t joints[2];
	int j;

	for (j = 0; j < 3; j++)
	{
		md5_mesh_t mesh;
		md5_model_t m;
		md5_vert_t v;
		md5_weight_t w;
		float pos[3], nrm[3];
		md5_error_t err;

		memset(&m, 0, sizeof(m));
		memset(&mesh, 0, sizeof(mesh));
		memset(&v, 0, sizeof(v));
		memset(&w, 0, sizeof(w));
		memset(joints, 0, sizeof(joints));
		m.num_joints = 1;
		m.num_meshes = 1;
		m.meshes = &mesh;
		mesh.num_verts = mesh.num_weights = 1;
		mesh.verts = &v;
		mesh.weights = &w;
		v.num_weights = 1;
		w.bias = 1;
		w.pos[j] = 4;
		joints[0].orient[3] = 1;
		joints[0].scale = 0.5f;
		T_REQUIRE(MD5_SkinMesh(&m, 0, joints, 1, pos, nrm, 1, &err) == MD5_OK);
		t_check_vec(pos, (j == 0) ? 2 : 0, (j == 1) ? 2 : 0, (j == 2) ? 2 : 0, "axis", j);
	}
}

TEST(md5_scale_refusals)
{
	md5_scale_t s;
	md5_error_t err;
	size_t i;

	/* the skeleton and the frames: the last frame, one past it, and a number that would wrap an int */
	t_scale_refused("\"arm\"", "\"leg\"", MD5_ERR_MISMATCH, "no joint 'leg'");
	t_scale_refused("\"arm\"", "\"root\"", MD5_ERR_INDEX, "'root' named twice");
	t_scale_refused("\"1\":1", "\"2\":1", MD5_ERR_INDEX, "frame '2' outside 0..1");
	t_scale_refused("\"1\":1", "\"4294967296\":1", MD5_ERR_INDEX, "outside 0..1");
	t_scale_refused("\"1\":1", "\"0\":1", MD5_ERR_INDEX, "frame 0 given twice");
	t_scale_refused("\"1\":1", "\"00\":1", MD5_ERR_INDEX, "frame 0 given twice");
	t_scale_refused("\"1\":1", "\"-1\":1", MD5_ERR_NUMBER, "not a frame number");
	t_scale_refused("\"1\":1", "\"1x\":1", MD5_ERR_NUMBER, "not a frame number");
	t_scale_refused("\"1\":1", "\"\":1", MD5_ERR_NUMBER, "not a frame number");
	t_scale_refused("\"1\":1", "1:1", MD5_ERR_SYNTAX, "quoted frame number");

	/* the scale: at its cap, over it, at 0, below it, and no number */
	t_scale_accepted("\"1\":1", "\"1\":4", 3, MD5_MAX_SCALE);
	t_scale_refused("\"1\":1", "\"1\":4.001", MD5_ERR_NUMBER, "out of range");
	t_scale_refused("0.5", "-0.001", MD5_ERR_NUMBER, "below 0");
	t_scale_refused("0.5", "nan", MD5_ERR_NUMBER, "not a number");
	t_scale_refused("0.5", "true", MD5_ERR_NUMBER, "not a number");
	t_scale_refused("0.5", "\"0.5\"", MD5_ERR_NUMBER, "expected a number");
	t_scale_refused("0.5", "{ }", MD5_ERR_NUMBER, "expected a number");

	/* the JSON */
	t_scale_refused("{\r\n\t\"root", "[ \"root", MD5_ERR_SYNTAX, "expected '{'");
	t_scale_refused("\"root\":", "\"root\"", MD5_ERR_SYNTAX, "expected ':'");
	t_scale_refused("\"root\": {", "\"root\": 1 {", MD5_ERR_SYNTAX, "expected '{'");
	t_scale_refused("\"0\": 0,", "\"0\" 0,", MD5_ERR_SYNTAX, "expected ':'");
	t_scale_refused("\"0\": 0,", "\"0\": 0", MD5_ERR_SYNTAX, "expected ',' or '}'");
	t_scale_refused("},", "}", MD5_ERR_SYNTAX, "expected ',' or '}'");
	t_scale_refused("1 }", "1, }", MD5_ERR_SYNTAX, "quoted frame number");
	t_scale_refused("1 }", "1 } ,", MD5_ERR_SYNTAX, "quoted joint");
	t_scale_refused("1 }\r\n}", "1 }\r\n} }", MD5_ERR_SYNTAX, "after the last joint");

	/* a name at MD5_MAX_NAME - 1 bytes is read, and is no joint here; one more is too long */
	{
		char name[MD5_MAX_NAME + 3];

		memset(name, 'n', sizeof(name));
		name[0] = name[MD5_MAX_NAME] = '"';
		name[MD5_MAX_NAME + 1] = '\0';
		t_scale_refused("\"arm\"", name, MD5_ERR_MISMATCH, "no joint 'nnnnnnnnnnnnnnnnnnnnnnnn'");
		name[MD5_MAX_NAME] = 'n';
		name[MD5_MAX_NAME + 1] = '"';
		name[MD5_MAX_NAME + 2] = '\0';
		t_scale_refused("\"arm\"", name, MD5_ERR_COUNT, "longer than 63");
	}

	/* cut anywhere, it is refused and holds nothing */
	for (i = 0; i < strlen(t_scale_text); i++)
	{
		T_CHECK(t_parse_scale_n(t_scale_text, i, &s, &err) != MD5_OK);
		T_CHECK(t_all_zero(&s, sizeof(s)));
	}
	T_EQ_INT(t_parse_scale_n("", 0, &s, &err), MD5_ERR_TRUNCATED);

	/* no buffer, animation or output, and a file over the cap, which is not read */
	{
		md5_anim_t a;

		T_REQUIRE(t_parse_anim(t_anim_text, &a, &err) == MD5_OK);
		T_EQ_INT(MD5_ParseScale(NULL, 2, &a, &s, &err), MD5_ERR_ARG);
		T_EQ_INT(MD5_ParseScale("{}", 2, NULL, &s, &err), MD5_ERR_ARG);
		T_EQ_INT(MD5_ParseScale("{}", 2, &a, NULL, &err), MD5_ERR_ARG);
		T_EQ_INT(MD5_ParseScale("{}", MD5_MAX_FILE + (size_t)1, &a, &s, &err), MD5_ERR_COUNT);
		T_CHECK(t_all_zero(&s, sizeof(s)));
		MD5_FreeAnim(&a);
	}
}

/* Every joint in every frame at both caps: the largest file there is to read, each entry where it belongs. */
TEST(md5_scale_full)
{
	t_text_t at = { NULL, 0, 0 }, st = { NULL, 0, 0 };
	md5_anim_t a;
	md5_scale_t s;
	md5_error_t err;
	int i, j, f, bad = 0;

	t_text_printf(&at, "MD5Version 10\ncommandline \"\"\nnumFrames %d\nnumJoints %d\n"
			"frameRate 24\nnumAnimatedComponents 0\nhierarchy {\n", MD5_MAX_FRAMES, MD5_MAX_JOINTS);
	for (i = 0; i < MD5_MAX_JOINTS; i++)
	{
		t_text_printf(&at, "\"j%d\" %d 0 0\n", i, i - 1);
	}
	t_text_printf(&at, "}\nbounds {\n");
	for (f = 0; f < MD5_MAX_FRAMES; f++)
	{
		t_text_printf(&at, "( 0 0 0 ) ( 0 0 0 )\n");
	}
	t_text_printf(&at, "}\nbaseframe {\n");
	for (i = 0; i < MD5_MAX_JOINTS; i++)
	{
		t_text_printf(&at, "( 1 0 0 ) ( 0 0 0 )\n");
	}
	t_text_printf(&at, "}\n");
	for (f = 0; f < MD5_MAX_FRAMES; f++)
	{
		t_text_printf(&at, "frame %d {\n}\n", f);
	}

	/* the joints last to first, so the file's order is not the table's */
	for (j = MD5_MAX_JOINTS - 1; j >= 0; j--)
	{
		t_text_printf(&st, "%s\"j%d\":", (j == MD5_MAX_JOINTS - 1) ? "{" : ",", j);
		for (f = 0; f < MD5_MAX_FRAMES; f++)
		{
			t_text_printf(&st, "%s\"%d\":%d.%02d", f ? "," : "{", f, j % 4, f % 100);
		}
		t_text_printf(&st, "}");
	}
	t_text_printf(&st, "}");

	T_REQUIRE(t_parse_anim_n(at.data, at.len, &a, &err) == MD5_OK);
	T_REQUIRE(MD5_ParseScale(st.data, st.len, &a, &s, &err) == MD5_OK);
	for (f = 0; f < MD5_MAX_FRAMES; f++)
	{
		for (j = 0; j < MD5_MAX_JOINTS; j++)
		{
			bad += fabs(s.scale[f * MD5_MAX_JOINTS + j] - (j % 4 + (f % 100) / 100.0)) > 1e-5;
		}
	}
	T_EQ_INT(bad, 0);
	MD5_FreeScale(&s);
	MD5_FreeAnim(&a);
	t_text_free(&at);
	t_text_free(&st);
}
