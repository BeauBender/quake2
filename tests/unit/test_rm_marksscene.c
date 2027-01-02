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
 * TASK427: the Metal renderer's shot marks in the scene,
 * src/client/refresh/metal/rm_marksscene.c, included whole: the command
 * r_mark on a small world built here, and what the draw hands to the
 * back end. The engine and the back end are stubs below; the rules are
 * the linked rm_marks.c's.
 *
 * =======================================================================
 */

#include "test.h"

/* the names other tests' stubs have too are renamed for this object */
#define ri t_ms_ri
#define r_worldmodel t_ms_worldmodel
#define R_Printf t_ms_Printf
#define RM_GB_Raster t_ms_GB_Raster
#define RM_PresentationMode t_ms_PresentationMode
#define rmb_texture_upload t_ms_texture_upload
#define rmb_texture_free t_ms_texture_free
#define rmb_gbuf_marks t_ms_gbuf_marks
#define rmb_marks_close t_ms_marks_close
#define RM_Marks_NewMap t_ms_Marks_NewMap
#define RM_Detail_Metal t_ms_Detail_Metal

#include "../../src/client/refresh/metal/rm_marksscene.c"
#include "../../src/client/refresh/metal/header/rm_detail.h"   /* the table of walls with detail, by its rows */

#define T_TEX 77

model_t *r_worldmodel;
static void (*t_cmd)(void);          /* what r_mark runs, NULL when there is no such command */
static cvar_t t_r_marks;
static const char *t_args[RM_MARK_ARGS + 1];
static int t_uploads, t_frees, t_closes, t_draws, t_says, t_raster, t_mode;
static long t_nv;                    /* the vertices of the last draw */
static rm_mark_vert_t t_v[RM_MARK_MAX * RM_MARK_VERTS];

static cvar_t *t_Cvar_Get(const char *name, const char *value, int flags) { T_EQ_STR(name, "r_marks"); T_EQ_STR(value, "0"); return &t_r_marks; }
static void t_Cmd_AddCommand(const char *name, void (*cmd)(void)) { T_EQ_STR(name, "r_mark"); t_cmd = cmd; }
static void t_Cmd_RemoveCommand(const char *name) { T_EQ_STR(name, "r_mark"); t_cmd = NULL; }
static int t_Cmd_Argc(void) { return RM_MARK_ARGS + 1; }
static char *t_Cmd_Argv(int i) { return (char *)t_args[i]; }

refimport_t ri = { .Cvar_Get = t_Cvar_Get, .Cmd_AddCommand = t_Cmd_AddCommand, .Cmd_RemoveCommand = t_Cmd_RemoveCommand,
	.Cmd_Argc = t_Cmd_Argc, .Cmd_Argv = t_Cmd_Argv };

static image_t t_image[RM_MARK_WALLS + 2];
static int t_detail;                 /* this view draws the walls that can have detail with it */
#define T_PLATE(i) (0.25f + 0.01f * (float)(i))   /* the plate of t_image[i] */

/* rm_detailscene.c's: the plate of a wall that this view draws with detail */
int
RM_Detail_Metal(const image_t *image, float *rgb)
{
	if (!t_detail || !image || !image->detail)
	{
		return 0;
	}

	rgb[0] = rgb[1] = rgb[2] = T_PLATE(image - t_image);
	return 1;
}

void R_Printf(int level, const char *msg, ...) { t_says++; }
int RM_GB_Raster(void) { return t_raster; }
int RM_PresentationMode(void) { return t_mode; }
void rmb_texture_free(int id) { T_EQ_INT(id, T_TEX); t_frees++; }
void rmb_marks_close(void) { t_closes++; }

int
rmb_texture_upload(int id, const unsigned char *rgba, int w, int h, int mipmapped, int opaque)
{
	T_CHECK(!id && (w == RM_MARK_TEX_W) && (h == RM_MARK_TEX_H) && mipmapped && !opaque);
	T_CHECK(rgba[(RM_MARK_TILE / 2 * RM_MARK_TEX_W + RM_MARK_TILE / 2) * 4 + 3] > 0);   /* it is drawn by now */
	t_uploads++;
	return T_TEX;
}

int
rmb_gbuf_marks(const void *verts, unsigned long nv, int tex, int smp, const float *mvp, const rm_viewport_t *vp)
{
	T_EQ_INT(tex, T_TEX);
	t_draws++;
	t_nv = (long)nv;
	memcpy(t_v, verts, nv * sizeof(t_v[0]));
	return 1;
}

/*
 * The world: a floor at z = 0 and a ceiling at z = 128, each of T_SIDE by T_SIDE square faces of 32 units round the origin,
 * and a wall at x = 64. The ceiling lies on a plane that looks up, so its faces have SURF_PLANEBACK, and the wall on one that
 * looks along +x, so its face has it too. After the faces of the nodes comes one of a door: it lies on the floor's plane, as a
 * closed door's can, and no node has it.
 */
#define T_SIDE 6
#define T_CELLS (T_SIDE * T_SIDE)
#define T_FACES (2 * T_CELLS + 2)
#define T_WALL (2 * T_CELLS)
#define T_DOORFACE (T_WALL + 1)

static cplane_t t_plane[3];
static mtexinfo_t t_tex[2];          /* of every face, and of the one a test changes */
static msurface_t t_surf[T_FACES];
static rm_wvert_t t_vert[T_FACES * 4];
static mnode_t t_node[3];
static mleaf_t t_leaf;
static rm_world_t t_world;
static model_t t_model;

static void
t_face(int f, int plane, int back, float a0, float a1, float b0, float b1)
{
	const float corner[4][2] = { { a0, b0 }, { a1, b0 }, { a1, b1 }, { a0, b1 } };
	const int n = plane == 2 ? 0 : 2, a = plane == 2 ? 1 : 0, b = plane == 2 ? 2 : 1;   /* the axes: the plane's, the face's */
	int i;

	t_surf[f].plane = &t_plane[plane];
	t_surf[f].flags = back ? SURF_PLANEBACK : 0;
	t_surf[f].texinfo = &t_tex[0];
	t_surf[f].first_vertex = (unsigned)f * 4;
	t_surf[f].num_vertices = 4;

	for (i = 0; i < 4; i++)
	{
		t_vert[f * 4 + i].pos[n] = t_plane[plane].dist;
		t_vert[f * 4 + i].pos[a] = corner[i][0];
		t_vert[f * 4 + i].pos[b] = corner[i][1];
	}
}

/* the renderer starts with r_marks at value, and the map is loaded */
static void
t_start(float value)
{
	static const float dist[3] = { 0, 128, 64 };
	int i;

	memset(t_surf, 0, sizeof(t_surf));
	memset(t_vert, 0, sizeof(t_vert));
	memset(t_node, 0, sizeof(t_node));
	memset(t_tex, 0, sizeof(t_tex));
	memset(t_plane, 0, sizeof(t_plane));
	memset(&t_world, 0, sizeof(t_world));
	memset(&t_model, 0, sizeof(t_model));

	for (i = 0; i < 3; i++)
	{
		t_plane[i].normal[(i == 2) ? 0 : 2] = 1;
		t_plane[i].dist = dist[i];
		t_node[i].contents = CONTENTS_NODE;
		t_node[i].plane = &t_plane[i];
		t_node[i].children[0] = t_node[i].children[1] = (mnode_t *)&t_leaf;
	}

	for (i = 0; i < T_CELLS; i++)
	{
		const float x = (float)(i % T_SIDE - T_SIDE / 2) * 32.0f, y = (float)(i / T_SIDE - T_SIDE / 2) * 32.0f;

		t_face(i, 0, 0, x, x + 32, y, y + 32);
		t_face(T_CELLS + i, 1, 1, x, x + 32, y, y + 32);
	}

	t_face(T_WALL, 2, 1, -96, 96, 0, 128);
	t_face(T_DOORFACE, 0, 0, -96, 96, -96, 96);

	/* the floor's node, above it the ceiling's, below that the wall's */
	t_leaf.contents = 0;
	t_node[0].numsurfaces = t_node[1].numsurfaces = T_CELLS;
	t_node[1].firstsurface = T_CELLS;
	t_node[2].firstsurface = T_WALL;
	t_node[2].numsurfaces = 1;
	t_node[0].children[0] = &t_node[1];
	t_node[1].children[1] = &t_node[2];

	t_world.size.verts = T_FACES * 4;
	t_world.verts = t_vert;
	t_model.world = &t_world;
	t_model.surfaces = t_surf;
	t_model.numsurfaces = T_FACES;
	t_model.nodes = t_node;

	t_uploads = t_frees = t_closes = t_draws = t_says = 0;
	memset(t_image, 0, sizeof(t_image));
	t_detail = 0;
	t_raster = 1;
	t_mode = RM_PRES_ENHANCED;
	t_r_marks.value = value;
	RM_Marks_Init();
	RM_Marks_NewMap();
	r_worldmodel = &t_model;
}

static void
t_end(void)
{
	RM_Marks_Shutdown();
	T_CHECK(t_cmd == NULL);
	r_worldmodel = NULL;
}

/* a hit: r_mark as the client runs it */
static void
t_hit(const char *kind, const char *x, const char *y, const char *z, const char *nx, const char *ny, const char *nz)
{
	const char *args[RM_MARK_ARGS + 1] = { "r_mark", kind, x, y, z, nx, ny, nz, "1" };

	memcpy(t_args, args, sizeof(t_args));
	T_REQUIRE(t_cmd != NULL);
	t_cmd();
}

/* the vertices a view at time draws */
static long
t_view(float time)
{
	static rm_view_t view;
	static refdef_t fd;

	fd.time = time;
	t_nv = 0;
	RM_Marks_Draw(&view, &fd);
	return t_nv;
}

/* the area of the drawn triangles, all of which lie RM_MARK_LIFT in front of the plane at on along axis, which looks along way */
static double
t_drawn_area(int axis, float on, float way)
{
	const int a = (axis + 1) % 3, b = (axis + 2) % 3;
	double sum = 0;
	long i;

	for (i = 0; i + 2 < t_nv; i += 3)
	{
		const float *p = t_v[i].pos, *q = t_v[i + 1].pos, *r = t_v[i + 2].pos;

		T_CHECK(fabsf(p[axis] - on - way * RM_MARK_LIFT) < 1e-3f);
		sum += 0.5 * fabs(((double)q[a] - p[a]) * ((double)r[b] - p[b]) - ((double)q[b] - p[b]) * ((double)r[a] - p[a]));
	}

	return sum;
}

/* a mark's square, and a little room */
static void
t_whole(int kind, int axis, float on, float way)
{
	const double side = 2.0 * rm_mark_radius(kind), got = t_drawn_area(axis, on, way);

	if (fabs(got - side * side) > side * side * 1e-3)
	{
		t_fail(__FILE__, __LINE__, "kind %d, axis %d: an area of %g, not of %g", kind, axis, got, side * side);
	}
}

/* the second hit in one place is drawn with no light of its own: a burst grows into no white patch */
TEST(rm_marks_scene_a_second_hit_lightens_nothing)
{
	char beside[32];
	long one;

	t_start(1);
	t_hit("0", "16", "16", "0", "0", "0", "1");
	one = t_view(1);
	T_REQUIRE(one > 0);
	T_CHECK(t_v[0].lighter == rm_mark_lighter(0) && t_v[0].lighter > 1.0f);
	/* beside the first, a mark's half away: the two still lie over each other */
	snprintf(beside, sizeof(beside), "%g", (double)(16.0f + rm_mark_radius(RM_MARK_BULLET)));
	t_hit("0", beside, "16", "0", "0", "0", "1");
	T_REQUIRE(t_view(1) > one);
	T_CHECK(t_v[0].lighter == rm_mark_lighter(0) && t_v[one].lighter == 1.0f);
	t_end();
}

TEST(rm_marks_scene_floor_ceiling_and_wall)
{
	t_start(1);

	/* a rail's mark over the corner of four faces, a blast's over more */
	t_hit("3", "0", "0", "0", "0", "0", "1");
	T_CHECK(t_view(1) > 0);
	t_whole(RM_MARK_RAIL, 2, 0, 1);
	RM_Marks_NewMap();
	t_hit("5", "3", "-7", "0", "0", "0", "1");
	T_CHECK(t_view(1) > RM_MARK_VERTS);
	t_whole(RM_MARK_GRENADE, 2, 0, 1);

	/* the ceiling's faces look against their plane */
	RM_Marks_NewMap();
	t_hit("4", "3", "-7", "128", "0", "0", "-1");
	T_CHECK(t_view(1) > RM_MARK_VERTS);
	t_whole(RM_MARK_ROCKET, 2, 128, -1);

	RM_Marks_NewMap();
	t_hit("2", "64", "5", "60", "-1", "0", "0");
	T_CHECK(t_view(1) > 0);
	t_whole(RM_MARK_BLASTER, 0, 64, -1);

	/* from the other side of each face, and in the middle of the room: none */
	RM_Marks_NewMap();
	t_hit("3", "0", "0", "0", "0", "0", "-1");
	t_hit("3", "0", "0", "128", "0", "0", "1");
	t_hit("3", "64", "5", "60", "1", "0", "0");
	t_hit("4", "0", "0", "60", "0", "0", "1");
	T_EQ_INT(t_view(1), 0);

	/* what is no hit prints the usage and leaves none */
	T_EQ_INT(t_says, 0);
	t_hit("9", "0", "0", "0", "0", "0", "1");
	T_EQ_INT(t_says, 1);
	T_EQ_INT(t_view(1), 0);
	t_end();
}

/* each face that is no wall: none on it, and the faces beside it have their part */
TEST(rm_marks_scene_no_sky_water_or_glass)
{
	static const struct { int surf, tex; } kinds[] = { { SURF_DRAWSKY, 0 }, { SURF_DRAWTURB, 0 }, { 0, SURF_SKY }, { 0, SURF_WARP },
		{ 0, SURF_TRANS33 }, { 0, SURF_TRANS66 }, { 0, SURF_NODRAW } };
	const int mid = T_CELLS / 2 + T_SIDE / 2;   /* the face from the origin to 32, 32 */
	size_t i;

	for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
	{
		t_start(1);
		t_surf[mid].flags = kinds[i].surf;
		t_tex[1].flags = kinds[i].tex;
		t_surf[mid].texinfo = &t_tex[1];
		t_hit("3", "16", "16", "0", "0", "0", "1");
		T_EQ_INT(t_view(1), 0);

		t_hit("3", "-16", "16", "0", "0", "0", "1");
		T_CHECK(t_view(1) > 0);
		t_whole(RM_MARK_RAIL, 2, 0, 1);
		t_end();
	}

	/* a light and a slippery floor are walls */
	t_start(1);
	t_tex[0].flags = SURF_LIGHT | SURF_SLICK | SURF_FLOWING;
	t_hit("3", "16", "16", "0", "0", "0", "1");
	T_CHECK(t_view(1) > 0);
	t_end();
}

/* a door's face in the floor's plane is no face of the world's tree: the floor's own take the mark once, and where there is no
   floor there is none */
TEST(rm_marks_scene_never_a_doors_face)
{
	t_start(1);
	t_hit("3", "16", "16", "0", "0", "0", "1");
	T_CHECK(t_view(1) > 0);
	t_whole(RM_MARK_RAIL, 2, 0, 1);

	RM_Marks_NewMap();
	t_node[0].numsurfaces = 0;
	t_hit("3", "16", "16", "0", "0", "0", "1");
	T_EQ_INT(t_view(1), 0);
	t_end();
}

TEST(rm_marks_scene_a_new_map_and_the_setting_off_empty_it)
{
	t_start(1);
	t_hit("0", "16", "16", "0", "0", "0", "1");
	T_CHECK(t_view(1) > 0);
	RM_Marks_NewMap();
	T_EQ_INT(t_view(1), 0);

	/* off for one view: none is there when it is on again */
	t_hit("0", "16", "16", "0", "0", "0", "1");
	T_CHECK(t_view(1) > 0);
	t_r_marks.value = 0;
	T_EQ_INT(t_view(1.1f), 0);
	t_r_marks.value = 1;
	T_EQ_INT(t_view(1.2f), 0);

	/* a view that draws no marks keeps them: Retro, and one of another path */
	t_hit("0", "16", "16", "0", "0", "0", "1");
	t_mode = RM_PRES_RETRO;
	T_EQ_INT(t_view(1.3f), 0);
	t_mode = RM_PRES_ENHANCED;
	t_raster = 0;
	T_EQ_INT(t_view(1.3f), 0);
	t_raster = 1;
	T_CHECK(t_view(1.3f) > 0);
	t_end();
}

/* the picture: with the setting on it is there when the map has loaded, once; with it off nothing is made at all */
TEST(rm_marks_scene_makes_the_picture_with_the_map)
{
	t_start(1);
	T_EQ_INT(t_uploads, 1);
	t_hit("0", "16", "16", "0", "0", "0", "1");
	RM_Marks_NewMap();
	T_EQ_INT(t_uploads, 1);
	t_end();
	T_EQ_INT(t_frees, 1);
	T_EQ_INT(t_closes, 1);

	t_start(0);
	t_hit("0", "16", "16", "0", "0", "0", "1");
	T_EQ_INT(t_view(1), 0);
	T_EQ_INT(t_uploads, 0);
	T_EQ_INT(t_draws, 0);

	/* switched on in the level: made at the first hit */
	t_r_marks.value = 1;
	t_hit("0", "16", "16", "0", "0", "0", "1");
	T_EQ_INT(t_uploads, 1);
	T_CHECK(t_view(1) > 0);
	t_end();
	T_EQ_INT(t_frees, 1);
}

/* TASK436: a dent on a wall that the view draws with detail (r_detail) has that wall's plate, on its faces alone,
   and only in such a view; a new map forgets the walls */
TEST(rm_marks_scene_a_dent_has_the_plate_of_a_wall_with_detail)
{
	long n, i, with = 0;
	rm_detail_row_t row;
	int rows;

	t_start(1);
	t_image[1].detail = 5;                       /* its pictures are made */
	t_image[2].detail_rgba = (byte *)t_image;    /* can have detail, when r_detail comes on */
	t_tex[1].image = &t_image[1];
	t_surf[T_SIDE * 3 + 3].texinfo = &t_tex[1];  /* the floor's face from 0 to 32 each way; its neighbours have no detail */
	t_detail = 1;
	t_hit("0", "1", "16", "0", "0", "0", "1");   /* over the edge to the next face */
	n = t_view(1);
	T_REQUIRE(n >= 6);

	for (i = 0; i < n; i++)
	{
		/* by the triangle: the edge's vertices are both faces' */
		const int own = (t_v[i - i % 3].pos[0] + t_v[i - i % 3 + 1].pos[0] + t_v[i - i % 3 + 2].pos[0] > 0.0f);

		with += own;
		T_CHECK(t_v[i].metal[0] == (own ? T_PLATE(1) : 0.0f) && t_v[i].metal[2] == t_v[i].metal[0]);
	}

	T_CHECK(with >= 3 && with < n);
	/* a view without the detail (the setting off, a look that has none): the pixel's rule, as on every other wall */
	t_detail = 0;
	T_REQUIRE(t_view(1) == n);

	for (i = 0; i < n; i++)
	{
		T_CHECK(t_v[i].metal[0] == 0.0f && t_v[i].metal[1] == 0.0f && t_v[i].metal[2] == 0.0f);
	}

	/* a wall whose pictures are made later, in the level: the dent that was there gets the plate then */
	t_tex[1].image = &t_image[2];
	t_hit("0", "16", "16", "0", "0", "0", "1");
	t_detail = 1;
	n = t_view(1) - n;
	T_REQUIRE(n >= 3);
	T_CHECK(t_v[t_nv - 1].metal[0] == 0.0f);
	t_image[2].detail = 6;
	T_REQUIRE(t_view(1) > n);
	T_CHECK(t_v[t_nv - 1].metal[0] == T_PLATE(2));

	/* RM_MARK_WALLS is every row of the table of walls with detail (rm_detail.c), so the marks of one map can lie on
	   all of them and the last row's dents have their plate. Only a picture more than the table holds, which no map
	   has, keeps the pixel's rule. The next map starts anew */
	for (rows = 0; rm_detail_row(rows, &row); rows++)
	{
	}

	T_EQ_INT(RM_MARK_WALLS, rows);

	for (i = 3; i <= RM_MARK_WALLS + 1; i++)
	{
		t_image[i].detail = 7;
		t_tex[1].image = &t_image[i];
		t_hit("0", "16", "16", "0", "0", "0", "1");
		T_REQUIRE(t_view(1) >= 3);
		T_CHECK(t_v[t_nv - 1].metal[0] == ((i <= RM_MARK_WALLS) ? T_PLATE(i) : 0.0f));
	}

	RM_Marks_NewMap();
	t_hit("0", "16", "16", "0", "0", "0", "1");
	T_REQUIRE(t_view(1) >= 3);
	T_CHECK(t_v[0].metal[0] == T_PLATE(RM_MARK_WALLS + 1));
	t_end();
}
