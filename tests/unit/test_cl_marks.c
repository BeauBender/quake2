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
 * TASK427: the client's side of the shot marks, src/client/cl_marks.c:
 * which hit gives a mark and where, on a line through a map that the
 * test answers itself, and the text the renderer's command r_mark gets,
 * read back by the renderer's own rm_mark_parse.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#include "test.h"
#include "../../src/client/header/marks.h"
#include "../../src/client/refresh/metal/header/rm_marks.h"

/* the map of the lines below: a floor at z = 0, solid under it, with what the test says of its face */
static csurface_t t_surf;
static int t_startsolid, t_lines, t_open;

static trace_t
t_floor(const vec3_t start, const vec3_t end)
{
	trace_t tr;

	memset(&tr, 0, sizeof(tr));
	t_lines++;
	tr.fraction = 1.0f;
	VectorCopy(end, tr.endpos);
	tr.startsolid = t_startsolid || (start[2] < 0.0f);

	if (!t_open && (start[2] >= 0.0f) && (end[2] < 0.0f))
	{
		tr.fraction = start[2] / (start[2] - end[2]);
		tr.endpos[0] = start[0] + tr.fraction * (end[0] - start[0]);
		tr.endpos[1] = start[1] + tr.fraction * (end[1] - start[1]);
		tr.endpos[2] = 0.0f;
		tr.plane.normal[2] = 1.0f;
		tr.surface = &t_surf;
		tr.contents = CONTENTS_SOLID;
	}

	return tr;
}

static void
t_reset(void)
{
	memset(&t_surf, 0, sizeof(t_surf));
	t_startsolid = t_lines = t_open = 0;
}

/* the client's numbers of the kinds are the renderer's */
TEST(cl_marks_kinds_are_the_renderers)
{
	T_EQ_INT(CL_MARK_BULLET, RM_MARK_BULLET);
	T_EQ_INT(CL_MARK_SHELL, RM_MARK_SHELL);
	T_EQ_INT(CL_MARK_BLASTER, RM_MARK_BLASTER);
	T_EQ_INT(CL_MARK_RAIL, RM_MARK_RAIL);
	T_EQ_INT(CL_MARK_ROCKET, RM_MARK_ROCKET);
	T_EQ_INT(CL_MARK_GRENADE, RM_MARK_GRENADE);
	T_EQ_INT(RM_MARK_KINDS, 6);
}

TEST(cl_marks_shot_on_the_map)
{
	const vec3_t pos = { 10, 20, 0.25f }, upw = { 0, 0, 1 }, slant = { 3, 0, 4 };
	cl_markhit_t h;

	t_reset();
	T_REQUIRE(CL_MarkShotAt(t_floor, pos, upw, &h));
	T_CHECK(h.at[0] == 10.0f && h.at[1] == 20.0f && h.at[2] == 0.0f);
	T_CHECK(h.normal[0] == 0.0f && h.normal[1] == 0.0f && h.normal[2] == 1.0f);
	T_CHECK(h.scale == 1.0f);

	/* the railgun's slug comes in at a slant: the mark is where its line meets the face, with the face's normal */
	T_REQUIRE(CL_MarkShotAt(t_floor, pos, slant, &h));
	T_CHECK(fabsf(h.at[0] - (10.0f - 0.25f * 0.75f)) < 1e-4f && h.at[2] == 0.0f && h.normal[2] == 1.0f);
}

TEST(cl_marks_shot_refusals)
{
	const vec3_t pos = { 10, 20, 0.25f }, high = { 10, 20, 30 }, upw = { 0, 0, 1 }, down = { 0, 0, -1 }, none = { 0, 0, 0 };
	const vec3_t side = { 1, 0, 0 }, bad = { NAN, 0, 1 };
	static const int flags[] = { SURF_SKY, SURF_WARP, SURF_TRANS33, SURF_TRANS66, SURF_NODRAW };
	cl_markhit_t h;
	size_t i;

	/* a door, a lift, a monster: the map's own model has nothing there */
	t_reset();
	t_open = 1;
	T_CHECK(!CL_MarkShotAt(t_floor, pos, upw, &h));
	T_CHECK(t_lines == 1);

	/* too far from any face */
	t_reset();
	T_CHECK(!CL_MarkShotAt(t_floor, high, upw, &h));

	for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++)
	{
		t_reset();
		t_surf.flags = flags[i];
		T_CHECK(!CL_MarkShotAt(t_floor, pos, upw, &h));
		T_CHECK(t_lines == 1);
	}

	/* a face with other flags takes one */
	t_reset();
	t_surf.flags = SURF_LIGHT | SURF_SLICK | SURF_FLOWING;
	T_CHECK(CL_MarkShotAt(t_floor, pos, upw, &h));

	t_reset();
	t_startsolid = 1;
	T_CHECK(!CL_MarkShotAt(t_floor, pos, upw, &h));

	/* no way back, one along the face, one from behind it, one that is no number */
	t_reset();
	T_CHECK(!CL_MarkShotAt(t_floor, pos, none, &h));
	T_CHECK(!CL_MarkShotAt(t_floor, pos, side, &h));
	T_CHECK(!CL_MarkShotAt(t_floor, pos, down, &h));
	T_CHECK(!CL_MarkShotAt(t_floor, pos, bad, &h));
	T_CHECK(!CL_MarkShotAt(NULL, pos, upw, &h));
}

TEST(cl_marks_blast_marks_what_is_near)
{
	const vec3_t near = { 0, 0, 2 }, mid = { 0, 0, 22 }, far = { 0, 0, 60 };
	cl_markhit_t h[CL_MARK_BLAST_HITS], m[CL_MARK_BLAST_HITS];

	/* on the floor: one mark, under the blast, nearly whole; six lines were asked */
	t_reset();
	T_REQUIRE(CL_MarkBlastAt(t_floor, near, h) == 1);
	T_CHECK(t_lines == 6);
	T_CHECK(h[0].at[0] == 0.0f && h[0].at[2] == 0.0f && h[0].normal[2] == 1.0f);
	T_CHECK(h[0].scale > 0.9f && h[0].scale <= 1.0f);

	/* farther: smaller; out of reach: none */
	T_REQUIRE(CL_MarkBlastAt(t_floor, mid, m) == 1);
	T_CHECK(m[0].scale < h[0].scale && m[0].scale >= RM_MARK_MIN_SCALE);
	T_CHECK(CL_MarkBlastAt(t_floor, far, m) == 0);

	/* sky under it: none */
	t_surf.flags = SURF_SKY;
	T_CHECK(CL_MarkBlastAt(t_floor, near, m) == 0);
}

/* the renderer's command, as the test registers it: what it was given */
static int t_argc;
static char t_argv[RM_MARK_ARGS][64];

static void
t_r_mark(void)
{
	int i;

	t_argc = Cmd_Argc() - 1;

	for (i = 0; (i < t_argc) && (i < RM_MARK_ARGS); i++)
	{
		Q_strlcpy(t_argv[i], Cmd_Argv(i + 1), sizeof(t_argv[i]));
	}
}

TEST(cl_marks_text_is_what_the_renderer_reads)
{
	static const float coords[] = { 0.0f, -0.125f, 4095.875f, -4096.0f, 1234.5678f, 1e-7f };
	char buf[256], tiny[16];
	const char *argv[RM_MARK_ARGS];
	cl_markhit_t h;
	rm_mark_hit_t r;
	int kind, i;
	size_t c;

	for (kind = 0; kind < RM_MARK_KINDS; kind++)
	{
		for (c = 0; c < sizeof(coords) / sizeof(coords[0]); c++)
		{
			h.at[0] = coords[c];
			h.at[1] = coords[(c + 1) % 6];
			h.at[2] = coords[(c + 2) % 6];
			h.normal[0] = 0.6f;
			h.normal[1] = 0.0f;
			h.normal[2] = -0.8f;
			h.scale = 0.25f + 0.125f * (float)c;
			T_REQUIRE(CL_MarkText(buf, sizeof(buf), kind, &h) == (int)strlen(buf));
			T_CHECK(!strchr(buf, ';') && !strchr(buf, '"') && !strchr(buf, '$') && !strchr(buf, '\n'));

			/* run as the command it is: the renderer's parser takes every argument back, to the bit */
			Cmd_AddCommand("r_mark", t_r_mark);
			t_argc = 0;
			Cmd_ExecuteString(buf);
			Cmd_RemoveCommand("r_mark");
			T_REQUIRE(t_argc == RM_MARK_ARGS);

			for (i = 0; i < RM_MARK_ARGS; i++)
			{
				argv[i] = t_argv[i];
			}

			T_REQUIRE(rm_mark_parse(RM_MARK_ARGS, argv, &r));
			T_CHECK(r.kind == kind);
			T_CHECK(r.origin[0] == h.at[0] && r.origin[1] == h.at[1] && r.origin[2] == h.at[2]);
			T_CHECK(fabsf(r.normal[0] - 0.6f) < 1e-6f && fabsf(r.normal[2] + 0.8f) < 1e-6f);
			T_CHECK(r.scale == h.scale);
		}
	}

	T_CHECK(CL_MarkText(tiny, sizeof(tiny), 0, &h) == 0);
	T_CHECK(CL_MarkText(NULL, 0, 0, &h) == 0);
}

/* without the command (another renderer, none yet) a hit runs nothing and prints nothing */
TEST(cl_marks_no_command_no_mark)
{
	const vec3_t pos = { 0, 0, 0 }, upw = { 0, 0, 1 };

	T_CHECK(!Cmd_Exists("r_mark"));
	t_argc = -1;
	CL_MarkShot(RM_MARK_BULLET, pos, upw);
	CL_MarkBlast(RM_MARK_ROCKET, pos);
	T_CHECK(t_argc == -1);
}
