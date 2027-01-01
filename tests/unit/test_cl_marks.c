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
 * read back by the renderer's own rm_mark_parse. Then the whole way: each
 * temp entity through the real CL_ParseTEnt (the object of test_cl_time.c,
 * which has it as fx_CL_ParseTEnt) in a small map made here, with a door,
 * and the marks that reach r_mark.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/header/marks.h"
#include "../../src/client/refresh/metal/header/rm_marks.h"
#include "stub_client.h"

/* test_cl_time.c */
void fx_CL_ParseTEnt(void);
void fx_CL_ClearEffects(void);
void fx_CL_ClearTEnts(void);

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
	T_CHECK(t_lines == 8);   /* and one point, for where they start, and a line straight at the floor */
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

/* a map of one endless wall through the origin, which looks along t_slope */
static vec3_t t_slope;

static trace_t
t_slanted(const vec3_t start, const vec3_t end)
{
	const float a = DotProduct(start, t_slope), b = DotProduct(end, t_slope);
	trace_t tr;
	int i;

	memset(&tr, 0, sizeof(tr));
	tr.fraction = 1.0f;
	VectorCopy(end, tr.endpos);
	tr.startsolid = (a <= 0.0f);

	if ((a > 0.0f) && (b < 0.0f))
	{
		tr.fraction = a / (a - b);

		for (i = 0; i < 3; i++)
		{
			tr.endpos[i] = start[i] + tr.fraction * (end[i] - start[i]);
		}

		VectorCopy(t_slope, tr.plane.normal);
		tr.surface = &t_surf;
	}

	return tr;
}

/* a blast before a wall that is square to no axis: one mark, straight across from it, where a rocket hit */
TEST(cl_marks_blast_marks_a_slanted_wall_once)
{
	static const vec3_t slopes[] = { { 1, 1, 0 }, { 1, 1, 1 }, { -1, 2, 0 }, { 0, -1, 3 }, { 1, 0, 0 } };
	cl_markhit_t h[CL_MARK_BLAST_HITS];
	size_t i;

	t_reset();

	for (i = 0; i < sizeof(slopes) / sizeof(slopes[0]); i++)
	{
		vec3_t pos;

		VectorCopy(slopes[i], t_slope);
		VectorNormalize(t_slope);
		VectorScale(t_slope, 13.0f, pos);
		T_REQUIRE(CL_MarkBlastAt(t_slanted, pos, h) == 1);
		T_CHECK(VectorLength(h[0].at) < 0.01f);
		T_CHECK(DotProduct(h[0].normal, t_slope) > 0.999f);
		T_CHECK(h[0].scale > 0.8f && h[0].scale < 0.85f);
	}
}

/* the renderer's command, as the test registers it: what it was given */
static int t_argc;
static char t_argv[RM_MARK_ARGS_WAY][64];

static void
t_r_mark(void)
{
	int i;

	t_argc = Cmd_Argc() - 1;

	for (i = 0; (i < t_argc) && (i < RM_MARK_ARGS_WAY); i++)
	{
		Q_strlcpy(t_argv[i], Cmd_Argv(i + 1), sizeof(t_argv[i]));
	}
}

TEST(cl_marks_text_is_what_the_renderer_reads)
{
	static const float coords[] = { 0.0f, -0.125f, 4095.875f, -4096.0f, 1234.5678f, 1e-7f };
	char buf[256], tiny[16];
	const char *argv[RM_MARK_ARGS_WAY];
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
			VectorClear(h.way);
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

	/* TASK436: with the way the shot flew the text has three numbers more, which the renderer reads back too */
	h.way[0] = 0.0f;
	h.way[1] = -0.6f;
	h.way[2] = 0.8f;
	T_REQUIRE(CL_MarkText(buf, sizeof(buf), 0, &h) == (int)strlen(buf));
	Cmd_AddCommand("r_mark", t_r_mark);
	Cmd_ExecuteString(buf);
	Cmd_RemoveCommand("r_mark");
	T_REQUIRE(t_argc == RM_MARK_ARGS_WAY);

	for (i = 0; i < RM_MARK_ARGS_WAY; i++)
	{
		argv[i] = t_argv[i];
	}

	T_REQUIRE(rm_mark_parse(RM_MARK_ARGS_WAY, argv, &r));
	T_CHECK(fabsf(r.way[1] + 0.6f) < 1e-6f && fabsf(r.way[2] - 0.8f) < 1e-6f && r.scale == h.scale);
	VectorClear(h.way);

	T_CHECK(CL_MarkText(tiny, sizeof(tiny), 0, &h) == 0);
	T_CHECK(CL_MarkText(NULL, 0, 0, &h) == 0);
}

/* TASK436: whose shot a hit is, which way it flew, and the size of its mark by the gun */
TEST(cl_marks_own_shot_way_and_size)
{
	const vec3_t eye = { 0, 0, 40 }, fwd = { 1, 0, 0 }, mid = { 200, 0, 40 }, pellet = { 200, 52, 40 }, aside = { 200, 70, 40 };
	const vec3_t behind = { -200, 0, 40 }, slant = { 30, 0, 0 }, down = { 0.6f, 0, -0.8f };
	vec3_t way;

	T_CHECK(CL_MarkOwn(eye, fwd, mid, way) && way[0] == 1.0f && way[1] == 0.0f && way[2] == 0.0f);
	/* 14.6 degrees off the middle: the super shotgun's widest pellet; 19.3 degrees: somebody else's */
	T_CHECK(CL_MarkOwn(eye, fwd, pellet, way) && way[1] > 0.25f && fabsf(DotProduct(way, way) - 1.0f) < 1e-5f);
	T_CHECK(!CL_MarkOwn(eye, fwd, aside, way) && way[0] == 0.0f && way[1] == 0.0f && way[2] == 0.0f);
	T_CHECK(!CL_MarkOwn(eye, fwd, behind, way) && !CL_MarkOwn(eye, fwd, eye, way));
	T_CHECK(!CL_MarkOwn(eye, vec3_origin, mid, way));   /* no view yet */
	T_CHECK(CL_MarkOwn(eye, down, slant, way) && fabsf(way[0] - 0.6f) < 1e-6f && fabsf(way[2] + 0.8f) < 1e-6f);
	T_CHECK(!CL_MarkOwn(eye, fwd, slant, way));   /* at the player's feet while they look ahead */

	/* the machine gun, the chaingun, a pellet (its kind is the smaller, rm_mark_radius) and a soldier's gun: four sizes */
	T_CHECK(CL_MarkSize(CL_MARK_BULLET, 1, "models/weapons/v_machn/tris.md2") == 1.0f && CL_MarkSize(CL_MARK_BULLET, 1, NULL) == 1.0f);
	T_CHECK(CL_MarkSize(CL_MARK_BULLET, 1, "models/weapons/v_chain/tris.md2") == 0.8f);
	T_CHECK(CL_MarkSize(CL_MARK_BULLET, 0, "models/weapons/v_chain/tris.md2") == 0.6f);
	T_CHECK(CL_MarkSize(CL_MARK_SHELL, 1, "") == 1.0f && CL_MarkSize(CL_MARK_SHELL, 0, "") == 0.8f);
	T_CHECK(CL_MarkSize(CL_MARK_ROCKET, 0, "") == 1.0f && CL_MarkSize(CL_MARK_RAIL, 1, "") == 1.0f);
	T_CHECK(rm_mark_radius(RM_MARK_SHELL) < 0.8f * rm_mark_radius(RM_MARK_BULLET) &&
			rm_mark_radius(RM_MARK_SHELL) > 0.6f * rm_mark_radius(RM_MARK_BULLET));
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

/*
 * A map of a room with no end to three sides: a floor at z = 0, a ceiling at z = 128 and a wall at x = 26. Its model *1 is a
 * door, all that is between x = 20 and x = 24.
 */
#define T_UP(D) { { 0, 0, 1 }, (D), PLANE_Z }
#define T_DOWN(D) { { 0, 0, -1 }, -(D), PLANE_Z }
#define T_EAST(D) { { 1, 0, 0 }, (D), PLANE_X }
#define T_WEST(D) { { -1, 0, 0 }, -(D), PLANE_X }

static dplane_t t_planes[] = { T_UP(0), T_EAST(26), T_UP(128), T_EAST(24), T_EAST(20), T_WEST(26), T_DOWN(128), T_WEST(20) };
static const dnode_t t_nodes[] = {
	{ 0, { 1, -1 }, { 0 }, { 0 }, 0, 0 },     /* the world: above the floor, or in it */
	{ 1, { -3, 2 }, { 0 }, { 0 }, 0, 0 },     /* in the wall, or not */
	{ 2, { -4, -2 }, { 0 }, { 0 }, 0, 0 },    /* in the ceiling, or in the room */
	{ 3, { -5, 4 }, { 0 }, { 0 }, 0, 0 },     /* the door: past it */
	{ 4, { -6, -7 }, { 0 }, { 0 }, 0, 0 } };  /* in it, or in front */
static const dleaf_t t_leafs[] = {
	{ .contents = CONTENTS_SOLID, .cluster = -1, .firstleafbrush = 0, .numleafbrushes = 1 },
	{ .contents = 0 },
	{ .contents = CONTENTS_SOLID, .cluster = -1, .firstleafbrush = 1, .numleafbrushes = 1 },
	{ .contents = CONTENTS_SOLID, .cluster = -1, .firstleafbrush = 2, .numleafbrushes = 1 },
	{ .contents = 0 },
	{ .contents = CONTENTS_SOLID, .cluster = -1, .firstleafbrush = 3, .numleafbrushes = 1 },
	{ .contents = 0 } };
static const unsigned short t_leafbrushes[] = { 0, 1, 2, 3 };
static const dbrush_t t_brushes[] = { { 0, 1, CONTENTS_SOLID }, { 1, 1, CONTENTS_SOLID }, { 2, 1, CONTENTS_SOLID }, { 3, 2, CONTENTS_SOLID } };
static const dbrushside_t t_sides[] = { { 0, 0 }, { 5, 0 }, { 6, 0 }, { 3, 0 }, { 7, 0 } };
static const texinfo_t t_texinfo[] = { { .texture = "t/wall", .nexttexinfo = -1 } };
static const dmodel_t t_models[] = {
	{ { -512, -512, -512 }, { 512, 512, 512 }, { 0, 0, 0 }, 0, 0, 0 },
	{ { 20, -512, -512 }, { 24, 512, 512 }, { 0, 0, 0 }, 3, 0, 0 } };
static const darea_t t_areas[] = { { 0, 0 } };
static const char t_ents[] = "{\n\"classname\" \"worldspawn\"\n}\n";

#define T_DOOR 5   /* the door's model index */
#define T_MANY 16

static rm_mark_hit_t t_hits[T_MANY];
static int t_nhits;

/* r_mark, as the renderer reads it */
static void
t_r_mark_hit(void)
{
	const char *argv[RM_MARK_ARGS];
	int i;

	for (i = 0; i < RM_MARK_ARGS; i++)
	{
		argv[i] = Cmd_Argv(i + 1);
	}

	T_REQUIRE(t_nhits < T_MANY);
	T_REQUIRE(rm_mark_parse(Cmd_Argc() - 1, argv, &t_hits[t_nhits]));
	t_nhits++;
}

/* the client in the map, with the door where it is closed or, with open, 400 units to the side */
static void
t_enter(int door, int open)
{
	static const struct { int lump; const void *data; size_t len; } lumps[] = {
		{ LUMP_ENTITIES, t_ents, sizeof(t_ents) }, { LUMP_PLANES, t_planes, sizeof(t_planes) },
		{ LUMP_NODES, t_nodes, sizeof(t_nodes) }, { LUMP_TEXINFO, t_texinfo, sizeof(t_texinfo) },
		{ LUMP_LEAFS, t_leafs, sizeof(t_leafs) }, { LUMP_LEAFBRUSHES, t_leafbrushes, sizeof(t_leafbrushes) },
		{ LUMP_MODELS, t_models, sizeof(t_models) }, { LUMP_BRUSHES, t_brushes, sizeof(t_brushes) },
		{ LUMP_BRUSHSIDES, t_sides, sizeof(t_sides) }, { LUMP_AREAS, t_areas, sizeof(t_areas) } };
	static union { dheader_t h; byte b[4096]; } map;
	entity_state_t *ent;
	unsigned sum;
	size_t i, at = sizeof(dheader_t);

	memset(&map, 0, sizeof(map));
	map.h.ident = IDBSPHEADER;
	map.h.version = BSPVERSION;

	for (i = 0; i < sizeof(lumps) / sizeof(lumps[0]); i++)
	{
		T_REQUIRE(at + lumps[i].len <= sizeof(map));
		map.h.lumps[lumps[i].lump].fileofs = (int)at;
		map.h.lumps[lumps[i].lump].filelen = (int)lumps[i].len;
		memcpy(map.b + at, lumps[i].data, lumps[i].len);
		at += (lumps[i].len + 3) & ~(size_t)3;
	}

	t_write_file("data/baseq2/maps/t_marks.bsp", map.b, at);
	CM_LoadMap("", true, &sum);   /* a map of the same name is kept, and the test may have moved its floor */
	T_REQUIRE(CM_LoadMap("maps/t_marks.bsp", true, &sum) != NULL);

	stub_client_cvars();
	Cvar_Get("r_marks", "1", 0);
	Cvar_Set("r_marks", "1");   /* the renderer's setting, which the client reads */
	cl_limitsparksounds = Cvar_Get("cl_limitsparksounds", "0", 0);   /* CL_ParseTEnt reads it */
	memset(&cl, 0, sizeof(cl));
	fx_CL_ClearEffects();
	fx_CL_ClearTEnts();
	cl.model_clip[T_DOOR] = CM_InlineModel("*1");

	/* the door is the second of the frame's two entities, and they lie over the end of the list */
	cl.frame.parse_entities = MAX_PARSE_ENTITIES - 1;
	cl.frame.num_entities = door ? 2 : 0;
	memset(&cl_parse_entities[MAX_PARSE_ENTITIES - 1], 0, sizeof(cl_parse_entities[0]));
	ent = &cl_parse_entities[0];
	memset(ent, 0, sizeof(*ent));
	ent->number = 7;
	ent->modelindex = T_DOOR;
	ent->solid = 31;
	ent->origin[0] = open ? 400.0f : 0.0f;
	t_nhits = 0;
}

/* a temp entity as the server writes it: fields has p (at), q (to), d (dir), b (a byte), e (an entity's
   number) and s (a short of -1). It is read to
   its last byte, so at was read as a place */
static void
t_tent(int type, const char *fields, const vec3_t at, const vec3_t to, const vec3_t dir)
{
	static byte buf[256];
	vec3_t v;

	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteByte(&net_message, type);

	for (; *fields; fields++)
	{
		switch (*fields)
		{
			case 'p': VectorCopy(at, v); MSG_WritePos(&net_message, v); break;
			case 'q': VectorCopy(to, v); MSG_WritePos(&net_message, v); break;
			case 'd': VectorCopy(dir, v); MSG_WriteDir(&net_message, v); break;
			case 'b': MSG_WriteByte(&net_message, 1); break;
			case 'e': MSG_WriteShort(&net_message, 3); break;
			case 's': MSG_WriteShort(&net_message, -1); break;
		}
	}

	MSG_BeginReading(&net_message);
	t_nhits = 0;
	Cmd_AddCommand("r_mark", t_r_mark_hit);
	fx_CL_ParseTEnt();
	Cmd_RemoveCommand("r_mark");

	if (net_message.readcount != net_message.cursize)
	{
		t_fail(__FILE__, __LINE__, "temp entity %d: %d of %d bytes read", type, net_message.readcount, net_message.cursize);
	}
}

/* mark i of the last temp entity is of kind, at x y z, with the normal nx ny nz */
static void
t_is(int type, int i, int kind, float x, float y, float z, float nx, float ny, float nz)
{
	const rm_mark_hit_t *h = &t_hits[i];

	if ((i >= t_nhits) || (h->kind != kind) || (fabsf(h->origin[0] - x) > 0.05f) || (fabsf(h->origin[1] - y) > 0.05f) ||
		(fabsf(h->origin[2] - z) > 0.05f) || (h->normal[0] != nx) || (h->normal[1] != ny) || (h->normal[2] != nz))
	{
		t_fail(__FILE__, __LINE__, "temp entity %d, mark %d of %d: kind %d at %g %g %g, normal %g %g %g", type, i, t_nhits,
				h->kind, (double)h->origin[0], (double)h->origin[1], (double)h->origin[2], (double)h->normal[0],
				(double)h->normal[1], (double)h->normal[2]);
	}
}

static const struct { int type; const char *fields; int kind; } t_marking[] = {
	{ TE_GUNSHOT, "pd", RM_MARK_BULLET }, { TE_SHOTGUN, "pd", RM_MARK_SHELL }, { TE_BLASTER, "pd", RM_MARK_BLASTER },
	{ TE_BLASTER2, "pd", RM_MARK_BLASTER }, { TE_FLECHETTE, "pd", RM_MARK_BLASTER }, { TE_RAILTRAIL, "qp", RM_MARK_RAIL },
	{ TE_ROCKET_EXPLOSION, "p", RM_MARK_ROCKET }, { TE_ROCKET_EXPLOSION_WATER, "p", RM_MARK_ROCKET },
	{ TE_EXPLOSION1, "p", RM_MARK_ROCKET }, { TE_EXPLOSION1_BIG, "p", RM_MARK_ROCKET }, { TE_EXPLOSION1_NP, "p", RM_MARK_ROCKET },
	{ TE_GRENADE_EXPLOSION, "p", RM_MARK_GRENADE }, { TE_GRENADE_EXPLOSION_WATER, "p", RM_MARK_GRENADE },
	{ TE_EXPLOSION2, "p", RM_MARK_GRENADE } };

static const struct { int type; const char *fields; } t_bare[] = {
	{ TE_BLOOD, "pd" }, { TE_SPARKS, "pd" }, { TE_BULLET_SPARKS, "pd" }, { TE_SCREEN_SPARKS, "pd" }, { TE_SHIELD_SPARKS, "pd" },
	{ TE_SPLASH, "bpdb" }, { TE_LASER_SPARKS, "bpdb" }, { TE_WELDING_SPARKS, "bpdb" }, { TE_TUNNEL_SPARKS, "bpdb" },
	{ TE_BLUEHYPERBLASTER, "pp" }, { TE_BUBBLETRAIL, "qp" }, { TE_PARASITE_ATTACK, "eqp" }, { TE_MEDIC_CABLE_ATTACK, "eqp" },
	{ TE_BFG_EXPLOSION, "p" }, { TE_BFG_BIGEXPLOSION, "p" }, { TE_BFG_LASER, "qp" }, { TE_BOSSTPORT, "p" },
	{ TE_GRAPPLE_CABLE, "eqpp" }, { TE_GREENBLOOD, "pd" }, { TE_PLASMA_EXPLOSION, "p" }, { TE_LIGHTNING, "eeqp" },
	{ TE_DEBUGTRAIL, "qp" }, { TE_PLAIN_EXPLOSION, "p" }, { TE_FLASHLIGHT, "pe" }, { TE_FORCEWALL, "qpb" },
	{ TE_HEATBEAM, "eqp" }, { TE_MONSTER_HEATBEAM, "eqp" }, { TE_STEAM, "sbpdbs" }, { TE_BUBBLETRAIL2, "qp" },
	{ TE_MOREBLOOD, "pd" }, { TE_HEATBEAM_SPARKS, "pd" }, { TE_HEATBEAM_STEAM, "pd" }, { TE_CHAINFIST_SMOKE, "p" },
	{ TE_ELECTRIC_SPARKS, "pd" }, { TE_TRACKER_EXPLOSION, "p" }, { TE_TELEPORT_EFFECT, "p" }, { TE_DBALL_GOAL, "p" },
	{ TE_WIDOWBEAMOUT, "sp" }, { TE_NUKEBLAST, "p" }, { TE_WIDOWSPLASH, "p" } };

#define T_LEN(A) ((int)(sizeof(A) / sizeof((A)[0])))

/* each temp entity of a weapon that marks gives its own kind, on a floor, a ceiling and a wall, at the face with its normal */
TEST(cl_marks_each_temp_entity_its_kind)
{
	static const struct { vec3_t at, to, dir; float on[3]; } shots[] = {
		{ { 8, 4, 2 }, { 8, 4, 60 }, { 0, 0, 1 }, { 8, 4, 0 } },
		{ { 8, 4, 127 }, { 8, 4, 60 }, { 0, 0, -1 }, { 8, 4, 128 } },
		{ { 25, 4, 60 }, { -60, 4, 60 }, { -1, 0, 0 }, { 26, 4, 60 } } };
	int i, j;

	for (i = 0; i < T_LEN(t_marking); i++)
	{
		const int type = t_marking[i].type, kind = t_marking[i].kind;

		for (j = 0; j < 3; j++)
		{
			t_enter(0, 0);
			t_tent(type, t_marking[i].fields, shots[j].at, shots[j].to, shots[j].dir);

			if (kind < RM_MARK_ROCKET)
			{
				T_EQ_INT(t_nhits, 1);
			}
			else
			{
				/* a blast marks the wall 18 units from the first two places too, and only it from the third */
				T_EQ_INT(t_nhits, (j < 2) ? 2 : 1);

				if (j < 2)
				{
					t_is(type, 0, kind, 26, 4, shots[j].at[2], -1, 0, 0);
				}
			}

			t_is(type, (t_nhits == 2) ? 1 : 0, kind, shots[j].on[0], shots[j].on[1], shots[j].on[2], shots[j].dir[0],
					shots[j].dir[1], shots[j].dir[2]);
		}
	}
}

/* and every other temp entity at the same place gives none; the two tables have every one the client knows */
TEST(cl_marks_no_other_temp_entity)
{
	const vec3_t at = { 8, 4, 2 }, to = { 8, 4, 60 }, dir = { 0, 0, 1 };
	int i, type;

	for (i = 0; i < T_LEN(t_bare); i++)
	{
		t_enter(0, 0);
		t_tent(t_bare[i].type, t_bare[i].fields, at, to, dir);

		if (t_nhits)
		{
			t_fail(__FILE__, __LINE__, "temp entity %d left %d marks", t_bare[i].type, t_nhits);
		}
	}

	for (type = 0; type <= TE_FLECHETTE; type++)
	{
		int n = (type == TE_RAILTRAIL2) || (type == TE_FLAME);   /* CL_ParseTEnt ends the game on these two */

		for (i = 0; i < T_LEN(t_marking); i++)
		{
			n += (t_marking[i].type == type);
		}

		for (i = 0; i < T_LEN(t_bare); i++)
		{
			n += (t_bare[i].type == type);
		}

		if (n != 1)
		{
			t_fail(__FILE__, __LINE__, "temp entity %d is in the tables %d times", type, n);
		}
	}
}

/*
 * A grenade and a barrel go off where they lie: a 32nd off the floor, which the message cuts to an eighth towards 0, so at 0
 * or above they are sent from in the floor's plane. The floor has its mark there as below 0, and so has the wall beside it.
 */
TEST(cl_marks_a_grenade_at_rest)
{
	static const int types[] = { TE_GRENADE_EXPLOSION, TE_GRENADE_EXPLOSION_WATER, TE_EXPLOSION2 };
	static const float floors[] = { 0, 64, -64 };
	const vec3_t none = { 0, 0, 0 };
	size_t f, i;

	for (f = 0; f < 3; f++)
	{
		const vec3_t from = { -100, 4, floors[f] + 30 }, to = { -100, 4, floors[f] - 30 };
		const vec3_t wfrom = { 0, 4, floors[f] + 30 }, wto = { 0, 4, floors[f] - 30 };

		t_planes[0].dist = floors[f];

		for (i = 0; i < 3; i++)
		{
			trace_t tr;

			t_enter(0, 0);
			tr = CM_BoxTrace(from, to, none, none, 0, MASK_SOLID);
			T_REQUIRE(tr.fraction < 1.0f);
			t_tent(types[i], "p", tr.endpos, none, none);
			T_EQ_INT(t_nhits, 1);
			T_CHECK(fabsf(t_hits[0].origin[2] - floors[f]) < 0.1f && t_hits[0].normal[2] == 1.0f);

			/* 26 units from the wall */
			t_enter(0, 0);
			tr = CM_BoxTrace(wfrom, wto, none, none, 0, MASK_SOLID);
			t_tent(types[i], "p", tr.endpos, none, none);
			T_EQ_INT(t_nhits, 2);
		}
	}

	t_planes[0].dist = 0;
}

/* a shot in the corner of a wall and the floor: the line to the floor starts in no wall */
TEST(cl_marks_a_shot_beside_a_wall)
{
	const vec3_t at = { 25, 4, 0.125f }, slant = { 1, 0, 1 }, none = { 0, 0, 0 };

	t_enter(0, 0);
	t_tent(TE_GUNSHOT, "pd", at, none, slant);
	T_EQ_INT(t_nhits, 1);
	T_CHECK(t_hits[0].normal[2] == 1.0f);
}

/* switched off, the client asks for no line and hands nothing on */
TEST(cl_marks_off_is_off)
{
	const vec3_t at = { -100, 4, 2 }, none = { 0, 0, 0 };

	t_enter(0, 0);
	Cvar_Set("r_marks", "0");
	t_tent(TE_GRENADE_EXPLOSION, "p", at, none, none);
	T_EQ_INT(t_nhits, 0);
}

/* the wall is 2 units behind a closed door: no weapon that hits the door marks it. With the door away, each does */
TEST(cl_marks_a_door_keeps_what_is_behind_it)
{
	const vec3_t at = { 19, 4, 60 }, to = { -60, 4, 60 }, dir = { -1, 0, 0 }, low = { 10, 4, 2 };
	int i, open;

	for (i = 0; i < T_LEN(t_marking); i++)
	{
		for (open = 0; open < 2; open++)
		{
			t_enter(1, open);
			t_tent(t_marking[i].type, t_marking[i].fields, at, to, dir);
			T_EQ_INT(t_nhits, open);

			if (open)
			{
				t_is(t_marking[i].type, 0, t_marking[i].kind, 26, 4, 60, -1, 0, 0);
			}
		}
	}

	/* the floor in front of the door is marked all the same */
	t_enter(1, 0);
	t_tent(TE_ROCKET_EXPLOSION, "p", low, to, dir);
	T_EQ_INT(t_nhits, 1);
	t_is(TE_ROCKET_EXPLOSION, 0, RM_MARK_ROCKET, 10, 4, 0, 0, 0, 1);

	/* one that is not solid, or of a model the client does not have, is not there */
	t_enter(1, 0);
	cl_parse_entities[0].solid = 0;
	t_tent(TE_GUNSHOT, "pd", at, to, dir);
	T_EQ_INT(t_nhits, 1);
	t_enter(1, 0);
	cl.model_clip[T_DOOR] = NULL;
	t_tent(TE_GUNSHOT, "pd", at, to, dir);
	T_EQ_INT(t_nhits, 1);
	memset(&cl, 0, sizeof(cl));
}
