/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The software renderer's own functions over its own tables and frame
 * (FIX437, holding FIX62, FIX63 and FIX282; FIX445; FIX465; FIX466). The files of src/client/refresh/soft
 * are included whole, so each test calls the function the game runs:
 *
 * - SWimp_CreateRender at 480x640 and 640x480, then the code that indexes
 *   what it allocated: an underwater frame through R_BeginEdgeFrame,
 *   R_EmitEdge, R_ScanEdges and D_WarpScreen. Every request it makes of
 *   malloc ends at a page that cannot be touched, so one element past a
 *   table ends the test, with or without a sanitizer.
 * - SWimp_CreateRender a second time at the same size, then D_WarpScreen
 *   over the new tables.
 * - R_InitGraphics a second time under a view that stands still (FIX445),
 *   then RE_RenderFrame over the new depth buffer.
 * - RE_RenderFrame over depth values of another picture (FIX465): which of
 *   them the frame writes again, and which a view that stands still keeps.
 * - RE_Draw_CharScaled at the edges of a small frame, against a plain
 *   drawing without a clip, with guard rows before and after the frame.
 *
 * - SCR_UpdateScreen and SCR_DrawCinematic over this renderer, started by
 *   RE_Init, with its context made by GLimp_InitGraphics (FIX466): the
 *   border, the first frame and a cinematic's palette after a rebuild, and
 *   the border and that palette when the brightness changes (FIX476).
 *
 * No window, no SDL library and no game data: what these functions do not
 * call is left out of the test binary by the linker (TEST_LDFLAGS).
 *
 * =======================================================================
 */

#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <limits.h>
#include <sys/mman.h>
#include <unistd.h>

#include "test.h"

/* the names other test files define too */
#define ri soft_ri
#define R_FindImage Soft_FindImage
#define GetPCXPalette Soft_GetPCXPalette
#define r_lerpmodels soft_lerpmodels

#include "../../src/client/refresh/soft/header/local.h"

/* The last byte of a request lies right before a page nobody may read or
   write, and nothing in it is zero before it is set. */
static void *
fence_malloc(size_t size)
{
	const size_t page = (size_t)sysconf(_SC_PAGESIZE);
	const size_t room = (size + page - 1) / page * page;
	byte *base = mmap(NULL, room + page, PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_ANON, -1, 0);

	if (base == MAP_FAILED || mprotect(base + room, page, PROT_NONE))
	{
		return NULL;
	}

	memset(base, 0x7f, room);
	return base + room - size;
}

/* nothing is given back: what is freed here may be fence_malloc's */
#define malloc fence_malloc
#define free(p) ((void)(p))
#include "../../src/client/refresh/soft/sw_main.c"
#undef malloc
#undef free

#include "../../src/client/refresh/soft/sw_aclip.c"
#include "../../src/client/refresh/soft/sw_alias.c"
#include "../../src/client/refresh/soft/sw_bsp.c"
#include "../../src/client/refresh/soft/sw_draw.c"
#include "../../src/client/refresh/soft/sw_edge.c"
#include "../../src/client/refresh/soft/sw_image.c"
#include "../../src/client/refresh/soft/sw_light.c"
#include "../../src/client/refresh/soft/sw_misc.c"
#include "../../src/client/refresh/soft/sw_part.c"
#include "../../src/client/refresh/soft/sw_poly.c"
#include "../../src/client/refresh/soft/sw_polyset.c"
#include "../../src/client/refresh/soft/sw_rast.c"
#include "../../src/client/refresh/soft/sw_scan.c"
#include "../../src/client/refresh/soft/sw_sprite.c"
#include "../../src/client/refresh/soft/sw_surf.c"

/* src/client/refresh/files/common.c's */
refdef_t r_newrefdef;
viddef_t vid;

/* ---- the tables (FIX62) ---- */

/* A face straight ahead, from column x0 to x1 and row y0 to y1 of the
   view, through R_EmitEdge: up its left side and down its right one. */
static void
face(float x0, float y0, float x1, float y1)
{
	static entity_t ent;
	static mtexinfo_t tex;
	static cplane_t plane;
	static msurface_t surf;
	mvertex_t v[4];
	bedge_t e[4];
	int i;

	for (i = 0; i < 4; i++)
	{
		const float x = (i == 1 || i == 2) ? x1 : x0;
		const float y = (i == 2 || i == 3) ? y1 : y0;

		v[i].position[0] = 64;
		v[i].position[1] = -(x - xcenter) / xscale * 64;
		v[i].position[2] = -(y - ycenter) / yscale * 64;
		e[i].v[0] = &v[(i + 3) % 4];
		e[i].v[1] = &v[i];
		e[i].pnext = (i < 3) ? &e[i + 1] : NULL;
	}

	plane.normal[0] = -1;
	plane.dist = -64;
	surf.plane = &plane;
	surf.texinfo = &tex;
	surf.numedges = 4;
	r_clipflags = 0;
	R_RenderBmodelFace(&ent, e, &surf, 1);
}

/* the wave of the underwater view, SPEED steps a second */
static int
wave(int i)
{
	return AMP2 + sin(i * 3.14159 * 2 / CYCLE) * AMP2;
}

/* the buffers for an underwater view of w by h */
static void
underwater_view(int w, int h)
{
	static cvar_t off, on = { .value = 1 };

	r_farsee = sw_surfcacheoverride = r_fullbright = sw_mipcap = &off;
	sw_draworder = sw_clearcolor = &off;
	sw_waterwarp = sw_drawflat = sw_mipscale = &on;

	vid_buffer_width = w;
	vid_buffer_height = h;
	R_InitGraphics(w, h);
	SWimp_CreateRender(w, h);

	r_newrefdef.width = w;
	r_newrefdef.height = h;
	r_newrefdef.fov_x = r_newrefdef.fov_y = 90;
	r_newrefdef.rdflags = RDF_NOWORLDMODEL | RDF_UNDERWATER;
	r_refdef.xOrigin = XCENTERING;
	r_refdef.yOrigin = YCENTERING;
	R_SetupFrame();
}

/* a pattern in r_warpbuffer, warped into vid_buffer and compared */
static void
warped_picture(int w, int h)
{
	static const int phases[] = { 0, CYCLE - 1 };
	int u, v, i, bad = 0;

	for (i = 0; i < w * h; i++)
	{
		r_warpbuffer[i] = (i % w) * 7 + (i / w) * 13;
	}

	/* the first and the last start of the wave: with the last one, the
	   longer side reads to the end of the turbulence table */
	for (i = 0; i < 2; i++)
	{
		r_newrefdef.time = (phases[i] + 0.5f) / SPEED;
		D_WarpScreen();

		for (v = 0; v < h; v++)
		{
			for (u = 0; u < w; u++)
			{
				const int row = (float)(v + wave(u + phases[i])) / (h + AMP2 * 2) * h;
				const int col = (float)(u + wave(v + phases[i])) / (w + AMP2 * 2) * w;

				bad += vid_buffer[v * w + u] != (byte)(col * 7 + row * 13);
			}
		}
	}

	T_EQ_INT(bad, 0);
}

static void
underwater_frame(void *arg)
{
	const int w = ((const int *)arg)[0], h = ((const int *)arg)[1];
	int u, v, bad = 0;

	underwater_view(w, h);

	/* R_EdgeDrawing's steps around two faces: the left half of every
	   row, and the right half of the last row alone, so an edge enters
	   and leaves at the first and at the last row */
	R_BeginEdgeFrame();
	edge_p = r_edges;
	surface_p = &surfaces[2];
	/* D_BackgroundSurf's depth: the flat drawing reads it and sets none */
	surfaces[1].d_ziorigin = -0.9f;
	surfaces[1].d_zistepu = surfaces[1].d_zistepv = 0;
	face(-1, -1, xcenter, h);
	face(xcenter, h - 1.25f, w, h);
	R_ScanEdges(NULL, surface_p);

	for (v = 0; v < h; v++)
	{
		for (u = 0; u < w; u++)
		{
			const int want = (u < w / 2) ? 1 : (v == h - 1) ? 2 : 0;

			bad += r_warpbuffer[v * w + u] != want;
		}
	}

	T_EQ_INT(bad, 0);

	warped_picture(w, h);
}

/* A context rebuild at the size last warped (FIX282). fence_malloc gives
   every table of the second set new pages, filled with 0x7f, so none is
   right unless D_WarpScreen fills it again. */
static void
rebuilt_view(void *arg)
{
	(void)arg;
	underwater_view(640, 480);
	warped_picture(640, 480);
	SWimp_CreateRender(640, 480);
	warped_picture(640, 480);
}

/* ---- the depth buffer (FIX445) ---- */

/* the world: one leaf with no face in it, so the background is all of it */
static mleaf_t leaf;

const byte *
Mod_ClusterPVS(int cluster, const model_t *model)
{
	(void)cluster;
	(void)model;
	return NULL;
}

Uint64
SDL_GetTicks(void)
{
	return 0;
}

/* The depth values of the view that nobody wrote since fence_malloc, or
   kept(), filled the buffer: a depth has 16 bits, so none is 0x7f7f7f7f. */
static int
unwritten(void)
{
	const vrect_t *r = &r_refdef.vrect;
	int u, v, n = 0;

	for (v = r->y; v < r->y + r->height; v++)
	{
		for (u = r->x; u < r->x + r->width; u++)
		{
			n += d_pzbuffer[v * vid_buffer_width + u] == 0x7f7f7f7f;
		}
	}

	return n;
}

/* a context of w by h and that world */
static void
begin_world(int w, int h)
{
	static cvar_t off, on = { .value = 1 }, level;  /* the frame writes r_lightlevel */
	static model_t world = { .nodes = (mnode_t *)&leaf, .leafs = &leaf, .numleafs = 1 };

	underwater_view(w, h);
	sw_drawflat = sw_aliasstats = sw_custom_particles = &off;
	r_drawentities = r_novis = r_lockpvs = &off;
	r_drawworld = &on;
	r_speeds = r_dspeeds = r_cull = &off;
	r_lightlevel = &level;
	r_worldmodel = &world;
}

/* The view leaves a border on all sides (viewsize under 100), so no span
   touches an edge of the buffer. */
static const refdef_t small_view = { .x = 64, .y = 36, .width = 1152, .height = 648,
	.fov_x = 90, .fov_y = 59, .vieworg = { 8, 8, 8 } };

#define SMALL (1152 * 648)

/* A context, two frames of a view that stands still, and the same again. */
static void
standing_view(void *arg)
{
	refdef_t view = small_view;
	int i;

	(void)arg;
	begin_world(1280, 720);

	for (i = 0; i < 2; i++)
	{
		R_InitGraphics(1280, 720);
		SWimp_CreateRender(1280, 720);
		RE_RenderFrame(&view);
		T_EQ_INT(fastmoving, i == 0);
		T_EQ_INT(unwritten(), 0);
		RE_RenderFrame(&view);
		T_EQ_INT(fastmoving, false);
	}
}

/* ---- depth values of another picture (FIX465) ---- */

/* Draws a frame over a buffer in which every value is marked, and returns
   how many values of the view the frame left, for its models to be tested
   against. What a frame writes does not depend on the values. */
static int
kept(refdef_t *view)
{
	memset(d_pzbuffer, 0x7f, vid_buffer_width * vid_buffer_height * sizeof(zvalue_t));
	RE_RenderFrame(view);
	return unwritten();
}

/* Three frames of a view that stands still: the last one keeps it all. */
static void
stand(refdef_t *view)
{
	kept(view);
	kept(view);
	T_EQ_INT(kept(view), r_refdef.vrect.width * r_refdef.vrect.height);
}

/* The view's rectangle on the screen, or its zoom, changes and nothing else. */
static void
changed_rectangle(void *arg)
{
	static const int next[][6] = {
		{ 0, 0, 1280, 720, 90 },                /* viewsize 90 to 100 */
		{ 64, 36, 1152, 648, 90 },
		{ 128, 36, 1152, 648, 90 },
		{ 128, 72, 1152, 648, 90 },
		{ 128, 72, 1152, 640, 90 },
		{ 128, 72, 1152, 640, 40 },
		{ 64, 36, 1152, 648, 90, RDF_UNDERWATER },      /* drawn from 0,0, then warped into its place */
		{ 64, 36, 1152, 648, 90 },
	};
	refdef_t view = small_view;
	int i;

	(void)arg;
	begin_world(1280, 720);
	stand(&view);

	for (i = 0; i < (int)(sizeof(next) / sizeof(next[0])); i++)
	{
		view.x = next[i][0];
		view.y = next[i][1];
		view.width = next[i][2];
		view.height = next[i][3];
		view.fov_x = next[i][4];
		view.rdflags = next[i][5];
		T_EQ_INT(kept(&view), 0);
		T_EQ_INT(fastmoving, false);
		stand(&view);
	}
}

/* Movement and turning under a unit a frame, along one axis and all three:
   no frame keeps values from more than a unit or a degree away. */
static void
slow_view(void *arg)
{
	static const vec3_t steps[][2] = {
		{ { 0.75f, 0, 0 } }, { { 0, -0.125f, 0 } }, { { 0.57f, 0.57f, 0.57f } },
		{ { 0 }, { 0, 0.3f, 0 } }, { { 0 }, { 0.4f, -0.4f, 0.4f } },
		{ { 0.01f, 0, 0.01f }, { 0, 0.01f, 0 } },
	};
	refdef_t view = { .width = 656, .height = 48, .fov_x = 90, .fov_y = 8 };
	vec3_t moved = { 0 }, turned = { 0 };   /* since every value was written */
	int i, frame, n, whole, some;

	(void)arg;
	begin_world(656, 48);

	for (i = 0; i < (int)(sizeof(steps) / sizeof(steps[0])); i++)
	{
		stand(&view);

		/* So many frames are kept after a whole one: the last is that many
		   steps from it, and the one before, a step less, may have written
		   values on its other side for all the rule knows. */
		some = (1 / Q_max(VectorLength(steps[i][0]), VectorLength(steps[i][1])) + 1) / 2;

		for (frame = whole = 0; frame < 1000 && !t_failures(); frame++)
		{
			VectorAdd(view.vieworg, steps[i][0], view.vieworg);
			VectorAdd(view.viewangles, steps[i][1], view.viewangles);
			VectorAdd(moved, steps[i][0], moved);
			VectorAdd(turned, steps[i][1], turned);
			n = kept(&view);
			T_EQ_INT(fastmoving, false);
			T_CHECK(n == 0 || (n == 656 * 48 && VectorLength(moved) <= 1 && VectorLength(turned) <= 1));

			if (n == 0)
			{
				VectorClear(moved);
				VectorClear(turned);
				whole++;
			}
		}

		T_CHECK(whole <= 1000 / (some + 1) + 1);        /* at most every second */
		VectorClear(moved);
		VectorClear(turned);
	}
}

/* Frames from places at random, up to a unit apart on each axis, and then in
   directions as many degrees apart. About half of them have a particle, so
   frames that keep values write some too: no value is used further away than a unit
   or a degree from the place of the frame that wrote it last. */
static void
wandering_view(void *arg)
{
	static int writer[656 * 48];
	static refdef_t at[2000];
	particle_t dot = { .origin = { 40, 0, 0 }, .color = 1, .alpha = 1 };
	int i, frame, keeps, some = 0, far = 0;
	vec3_t moved, turned;

	(void)arg;
	begin_world(656, 48);

	for (frame = 0; frame < 2000; frame++, some += keeps)
	{
		at[frame] = (refdef_t){ .width = 656, .height = 48, .fov_x = 90, .fov_y = 8,
			.particles = &dot, .num_particles = frandk() < 0.5f };

		for (i = 0; i < 3; i++)
		{
			((frame < 1000) ? at[frame].vieworg : at[frame].viewangles)[i] = frandk();
		}

		memset(d_pzbuffer, 0x80, sizeof(writer));       /* less than any depth */
		RE_RenderFrame(&at[frame]);

		for (i = keeps = 0; i < 656 * 48; i++)
		{
			writer[i] = (d_pzbuffer[i] != (int)0x80808080) ? frame : writer[i];
			keeps |= writer[i] != frame;
			VectorSubtract(at[frame].vieworg, at[writer[i]].vieworg, moved);
			VectorSubtract(at[frame].viewangles, at[writer[i]].viewangles, turned);
			far += VectorLength(moved) > 1 || VectorLength(turned) > 1;
		}
	}

	T_EQ_INT(far, 0);
	T_CHECK(some >= 800);   /* about 1060, and 560 if each may be half as far */
}

/* The first frame of the world from another place, after a model view in a
   menu, in a new map, and through the surface of lava, up and down by half a
   unit, each after a view that stood still. The lava is a detail brush, so
   its cluster is that of the air. */
static void
jumping_view(void *arg)
{
	static cplane_t surface = { .normal = { 0, 0, 1 }, .dist = 8.25f };
	static mleaf_t lava = { .contents = CONTENTS_LAVA };
	mnode_t node = { .contents = CONTENTS_NODE, .plane = &surface,
		.children = { (mnode_t *)&leaf, (mnode_t *)&lava } };
	refdef_t view = small_view, model = small_view;
	int i;

	(void)arg;
	begin_world(1280, 720);
	r_worldmodel->nodes = &node;
	stand(&view);

	for (i = 0; i < 7; i++)
	{
		switch (i)
		{
			case 0: view.vieworg[0] += 512; break;
			case 1: view.viewangles[YAW] += 90; break;
			case 2: break;                  /* a model view from its own place */
			case 3: model = view; break;    /* and from the world's */
			case 4: R_NewMap(); break;
			case 5: view.vieworg[2] += 0.5f; break;
			case 6: view.vieworg[2] -= 0.5f; break;
		}

		if (i == 2 || i == 3)
		{
			model.rdflags = RDF_NOWORLDMODEL;
			RE_RenderFrame(&model);
			RE_RenderFrame(&model);
		}

		T_EQ_INT(kept(&view), 0);
		T_EQ_INT(kept(&view), SMALL);
	}
}

/* A brush model of one face, 64 units high and wide, across the view of
   somebody who looks along the x axis. */
static mvertex_t wall_vertexes[] = { { { 0, 32, -32 } }, { { 0, 32, 32 } }, { { 0, -32, 32 } }, { { 0, -32, -32 } } };
static medge_t wall_edges[] = { { { 0 } }, { { 0, 1 } }, { { 1, 2 } }, { { 2, 3 } }, { { 3, 0 } } };
static int wall_surfedges[] = { 1, 2, 3, 4 };
static cplane_t wall_plane = { .normal = { -1, 0, 0 } };
static byte wall_pixels[64 * 64];
static image_t wall_image = { .pixels = { wall_pixels } };
static mtexinfo_t wall_tex = { .image = &wall_image };
static msurface_t wall_surface = { .plane = &wall_plane, .flags = SURF_DRAWTURB, .numedges = 4,
	.texinfo = &wall_tex };
static model_t wall = { .type = mod_brush, .mins = { -1, -32, -32 }, .maxs = { 1, 32, 32 },
	.nummodelsurfaces = 1, .surfaces = &wall_surface, .surfedges = wall_surfedges,
	.edges = wall_edges, .vertexes = wall_vertexes };

/* that wall, 64 units ahead of small_view */
static refdef_t
wall_view(entity_t *ent)
{
	static cvar_t on = { .value = 1 };
	refdef_t view = small_view;

	begin_world(1280, 720);
	r_drawentities = &on;
	*ent = (entity_t){ .model = &wall, .origin = { 72, 8, 8 } };
	view.entities = ent;
	view.num_entities = 1;
	return view;
}

/* Draws a frame, and returns the depth in the middle of the view as a
   distance, 0 for none (the background). */
static int
distance(refdef_t *view)
{
	int z;

	RE_RenderFrame(view);
	z = d_pzbuffer[(view->y + view->height / 2) * vid_buffer_width + view->x + view->width / 2];
	return (z > 0) ? (int)(32768.0f / z + 0.5f) : 0;
}

/* The view goes 0.9 units, or degrees, to one side of the place that every
   value was written from, back, and then as far to the other side. The
   particle was over the middle, so the first step writes the values there
   again, and the last one is too far from those. */
static void
back_and_forth(void *arg)
{
	static const float steps[] = { 0, 0, 0, 0.9f, 0, -0.9f, -0.9f };
	particle_t dot = { .origin = { 40, 8, 8 }, .color = 1, .alpha = 1 };
	entity_t ent;
	refdef_t view = wall_view(&ent);
	int i, turn, got;

	(void)arg;
	view.particles = &dot;

	for (i = 0; i < 14; i++)
	{
		/* for the turn, the wall ends 0.3 degrees left of the middle */
		turn = i / 7;
		ent.origin[1] = turn ? -23.67f : 8;
		view.vieworg[0] = 8 + (turn ? 0 : steps[i % 7]);
		view.viewangles[YAW] = turn ? steps[i % 7] : 0;
		view.num_particles = i % 7 == 2;
		got = distance(&view);

		if (i % 7 > 4)
		{
			T_EQ_INT(got, turn ? 64 : 65);
		}
	}
}

/* A model's triangle over the right side of the wall, which ends at column
   928. The first row is its longest, up to column 959, and the next one is
   40 shorter. The frame after it writes the background there again. */
static void
model_corner(void *arg)
{
	static void (*const draw[])(const entity_t *, spanpackage_t *) = {
		R_PolysetDrawSpans8_Opaque, R_PolysetDrawSpans8_66 };
	static const finalvert_t v[] = { { { .u = 880, .v = 300, .zi = 1000 << SHIFT16XYZ } },
		{ { .u = 960, .v = 300, .zi = 1000 << SHIFT16XYZ } },
		{ { .u = 880, .v = 302, .zi = 1000 << SHIFT16XYZ } } };
	static pixel_t pixels[64 * 256 + 256 * 256];
	entity_t ent;
	refdef_t view;
	const zvalue_t *last;
	int i;

	(void)arg;
	vid.height = 720;
	view = wall_view(&ent);
	vid_colormap = vid_alphamap = r_affinetridesc.pskin = pixels;
	last = d_pzbuffer + 300 * 1280 + 959;

	for (i = 0; i < 2; i++)
	{
		RE_RenderFrame(&view);
		d_pdrawspans = draw[i];
		R_DrawTriangle(&ent, &v[0], &v[1], &v[2]);
		T_EQ_INT(*last, 1000);
		RE_RenderFrame(&view);
		T_CHECK(*last < 0);
	}
}

/* The tables of the edges and of the surfaces are too short for the wall in
   one frame, which leaves it out, and long enough in the next. */
static void
short_tables(void *arg)
{
	entity_t ent;
	refdef_t view = wall_view(&ent);

	(void)arg;
	r_numallocatededges = 2;
	edge_max = r_edges + r_numallocatededges;
	T_EQ_INT(distance(&view), 0);
	T_EQ_INT(distance(&view), 64);

	view.vieworg[0] -= 32;
	r_cnumsurfs = 1;
	surf_max = &surfaces[2];
	T_EQ_INT(distance(&view), 0);
	T_EQ_INT(distance(&view), 96);
}

/* A door in front of a view that stands still: each frame has its depth of
   that frame. The last one is another door, with the same origin. */
static void
moving_door(void *arg)
{
	static const int places[][4] = { { 72, 8, 0, 64 }, { 104, 8, 0, 96 }, { 104, 48, 0, 0 },
		{ 104, 8, 0, 96 }, { 104, 8, 90, 0 }, { 104, 8, 0, 96 } };
	static mvertex_t aside[] = { { { 0, 96, -32 } }, { { 0, 96, 32 } }, { { 0, 32, 32 } }, { { 0, 32, -32 } } };
	entity_t ent;
	refdef_t view = wall_view(&ent);
	model_t other = wall;
	int i;

	(void)arg;

	for (i = 0; i < 12; i++)
	{
		ent.origin[0] = places[i / 2][0];
		ent.origin[1] = places[i / 2][1];
		ent.angles[YAW] = places[i / 2][2];
		T_EQ_INT(distance(&view), places[i / 2][3]);
	}

	for (i = 0; i < 4; i++)
	{
		view.num_entities = i % 2;
		T_EQ_INT(distance(&view), (i % 2) ? 96 : 0);
	}

	other.vertexes = aside;
	other.maxs[1] = 96;
	ent.model = &other;
	T_EQ_INT(distance(&view), 0);
}

/* What a view that stands still writes from the second frame on: the rows
   that a particle covered in the frame before, as before FIX465. The wall
   stands still too. A buffer up to 640 wide keeps nothing, as before. */
static void
still_view(void *arg)
{
	particle_t dot = { .origin = { 40, 8, 8 }, .color = 1, .alpha = 1 };
	entity_t ent;
	refdef_t view = wall_view(&ent);
	int i, n;

	(void)arg;
	view.particles = &dot;
	view.num_particles = 1;

	for (i = 0; i < 8; i++)
	{
		n = SMALL - kept(&view);
		T_EQ_INT(n, (i == 0) ? SMALL : 6 * 1152);
	}

	view = (refdef_t){ .width = 640, .height = 48, .fov_x = 90, .fov_y = 9 };
	begin_world(640, 48);

	for (i = 0; i < 3; i++)
	{
		T_EQ_INT(kept(&view), 0);
	}
}

TEST(soft_tables_hold_every_row_and_column)
{
	int sizes[][2] = { { 480, 640 }, { 640, 480 } };
	char out[4096];
	int i;

	for (i = 0; i < 2; i++)
	{
		T_EQ_INT(t_expect_exit(underwater_frame, sizes[i], out, sizeof(out)), 0);
	}
}

/* ---- the scaled character (FIX63) ---- */

#define CH_W 160
#define CH_H 48
#define CH_GUARD 32                     /* rows before and after the frame */
#define CH_ATLAS 128                    /* conchars: 16 x 16 glyphs of 8 x 8 */

static byte ch_got[(CH_H + 2 * CH_GUARD) * CH_W], ch_want[sizeof(ch_got)];
static byte ch_atlas[CH_ATLAS * CH_ATLAS * 2];

/* The drawing, with no clip: every pixel of the character is worked out
   and the ones outside the frame are dropped. A glyph row covers
   (int)scale rows, so at a fractional scale the last rows show the top of
   the glyph below, and near the bottom only the glyph rows that fit are
   drawn; both are as they were before FIX63. Returns whether the
   character is drawn at all. */
static qboolean
plain_char(int x, int y, int c, float scale)
{
	const int cell = (int)scale;
	const int step = (CH_ATLAS << 16) / (scale * CH_ATLAS);
	const int top = (y < 0) ? -y : 0;       /* glyph rows above the frame */
	const int y0 = (y < 0) ? 0 : y;
	int rows, r, k;

	if (y <= -8 || y > CH_H - 8 || x >= CH_W || (long long)x + 8 * cell <= 0)
	{
		return false;
	}

	rows = (8 - top) * scale;

	if (y0 + cell * (8 - top + 1) > CH_H)
	{
		rows = (int)((CH_H - y0) / scale) * scale;
	}

	for (r = 0; r < rows; r++)
	{
		for (k = 0; k < 8 * cell; k++)
		{
			const byte p = ch_atlas[((c >> 4) * 8 + top + r / cell) * CH_ATLAS +
				(c & 15) * 8 + ((k * step) >> 16)];

			if (x + k >= 0 && x + k < CH_W && y0 + r < CH_H && p != TRANSPARENT_COLOR)
			{
				ch_want[(CH_GUARD + y0 + r) * CH_W + x + k] = p;
			}
		}
	}

	return true;
}

static void
char_case(int x, int y, int c, float scale)
{
	qboolean drawn;

	memset(ch_got, 0xee, sizeof(ch_got));
	memset(ch_want, 0xee, sizeof(ch_want));
	VID_NoDamageBuffer();
	drawn = plain_char(x, y, c, scale);
	RE_Draw_CharScaled(x, y, c, scale);

	if (memcmp(ch_got, ch_want, sizeof(ch_got)) != 0)
	{
		T_CHECK(!"the frame and its guard rows are the plain drawing's");
		printf("character %d at %d, %d, scale %g\n", c, x, y, scale);
	}

	/* a refused character marks no part of the frame to be shown again */
	if (!drawn && (vid_minu != CH_W || vid_maxu != 0 || vid_minv != CH_H || vid_maxv != 0))
	{
		T_CHECK(!"a refused character damages nothing");
		printf("character %d at %d, %d, scale %g\n", c, x, y, scale);
	}
}

/* Every place from which a character of the given size crosses an edge of
   a side of len pixels, one in the middle, and the integer limits. */
static int
places(int *out, int size, int len)
{
	int n = 0, i;

	for (i = -size - 1; i <= 1; i++)
	{
		out[n++] = i;
		out[n++] = len + i;
	}

	for (i = 0; i <= size; i++)
	{
		out[n++] = INT_MAX - i;
		out[n++] = INT_MIN + i;
	}

	out[n++] = len / 2 - size / 2;
	return n;
}

static void
char_begin(void)
{
	static image_t conchars;
	int i;

	for (i = 0; i < (int)sizeof(ch_atlas); i++)
	{
		ch_atlas[i] = (i % 5) ? i * 31 % 251 : TRANSPARENT_COLOR;
	}

	conchars.width = conchars.height = CH_ATLAS;
	conchars.asset_width = conchars.asset_height = CH_ATLAS;
	conchars.mip_levels = NUM_MIPS;
	conchars.pixels[0] = ch_atlas;

	for (i = 1; i < NUM_MIPS; i++)
	{
		conchars.pixels[i] = conchars.pixels[i - 1] + (CH_ATLAS >> (i - 1)) * (CH_ATLAS >> (i - 1));
	}

	draw_chars = &conchars;
	vid_buffer = ch_got + CH_GUARD * CH_W;
	vid_buffer_width = CH_W;
	vid_buffer_height = CH_H;
}

static void
char_edges(void *arg)
{
	static const float scales[] = { 1, 1.5f, 2, 2.6f };
	static const int glyphs[] = { 'A', 'o' };       /* 'o': the atlas's last column */
	int xs[128], ys[128], nx, ny, s, i, j, g;

	(void)arg;
	char_begin();

	for (s = 0; s < 4 && !t_failures(); s++)
	{
		nx = places(xs, 8 * (int)scales[s], CH_W);
		ny = places(ys, 8 * scales[s], CH_H);

		for (i = 0; i < nx && !t_failures(); i++)
		{
			for (j = 0; j < ny && !t_failures(); j++)
			{
				for (g = 0; g < 2; g++)
				{
					char_case(xs[i], ys[j], glyphs[g], scales[s]);
				}
			}
		}
	}
}

#ifndef T_UBSAN
/* 8 * scale is a little under INT_MAX, so x + 8 * scale is over it: the
   right edge is found without the sum. Only the clip is held: at this
   scale the glyph is one colour. Not under UBSan: the damaged column,
   x + scale * 8 as a float, is no int either, and UBSan reports that. */
static void
char_wide(void *arg)
{
	int i;

	(void)arg;
	char_begin();
	memset(ch_got, 0xee, sizeof(ch_got));
	RE_Draw_CharScaled(CH_W - 20, 10, 'A', 268435440.0f);

	for (i = 0; i < (int)sizeof(ch_got); i++)
	{
		const int row = i / CH_W - CH_GUARD, col = i % CH_W;

		if ((row < 10 || row >= CH_H || col < CH_W - 20) && ch_got[i] != 0xee)
		{
			T_CHECK(!"only the character's own part of the frame is drawn");
			return;
		}
	}
}
#endif

TEST(soft_char_stays_in_the_frame)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(char_edges, NULL, out, sizeof(out)), 0);
#ifndef T_UBSAN
	T_EQ_INT(t_expect_exit(char_wide, NULL, out, sizeof(out)), 0);
#endif
}

TEST(soft_warp_tables_are_filled_after_a_rebuild)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(rebuilt_view, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_is_written_after_a_rebuild)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(standing_view, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_is_written_when_the_view_rectangle_changes)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(changed_rectangle, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_follows_a_slow_view)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(slow_view, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_follows_a_view_that_goes_back_and_forth)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(back_and_forth, NULL, out, sizeof(out)), 0);
	T_EQ_INT(t_expect_exit(wandering_view, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_is_written_before_a_jump_is_drawn)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(jumping_view, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_is_written_after_short_tables)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(short_tables, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_follows_a_door)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(moving_door, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_of_a_model_does_not_stay)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(model_corner, NULL, out, sizeof(out)), 0);
}

TEST(soft_depth_is_kept_when_the_view_stands_still)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(still_view, NULL, out, sizeof(out)), 0);
}

/* ---- a context rebuild with the client in it (FIX466) ---- */

#include "../../src/client/header/client.h"
#include "stub_client.h"

/* SDL's window and renderer, for GLimp_InitGraphics and RE_InitContext:
   one 640x480 window without high density pixels, not fullscreen */
#define W 640
#define H 480
#define THING(type) ((type *)(void *)&sdl_thing)
static int sdl_thing;
static Uint32 sdl_pixels[W * H];        /* what the texture is written through */
static int sdl_rows;                    /* the rows given out by SDL_LockTexture */

bool SDL_LockTexture(SDL_Texture *t, const SDL_Rect *r, void **pixels, int *pitch)
{ *pixels = sdl_pixels + (r ? r->y * W : 0); *pitch = W * 4; sdl_rows += r ? r->h : H; return true; }
void SDL_UnlockTexture(SDL_Texture *t) { }
SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, SDL_PixelFormat f, SDL_TextureAccess a, int w, int h) { return THING(SDL_Texture); }
void SDL_DestroyTexture(SDL_Texture *t) { }
SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, const char *name) { return THING(SDL_Renderer); }
void SDL_DestroyRenderer(SDL_Renderer *r) { }
bool SDL_SetRenderVSync(SDL_Renderer *r, int vsync) { return true; }
void *SDL_GetRenderMetalLayer(SDL_Renderer *r) { return NULL; }
bool SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 red, Uint8 g, Uint8 b, Uint8 a) { return true; }
bool SDL_RenderClear(SDL_Renderer *r) { return true; }
bool SDL_RenderTexture(SDL_Renderer *r, SDL_Texture *t, const SDL_FRect *s, const SDL_FRect *d) { return true; }
bool SDL_RenderPresent(SDL_Renderer *r) { return true; }
bool SDL_GetCurrentRenderOutputSize(SDL_Renderer *r, int *w, int *h) { *w = W; *h = H; return true; }
SDL_PropertiesID SDL_CreateProperties(void) { return 1; }
void SDL_DestroyProperties(SDL_PropertiesID p) { }
bool SDL_SetNumberProperty(SDL_PropertiesID p, const char *name, Sint64 v) { return true; }
bool SDL_SetStringProperty(SDL_PropertiesID p, const char *name, const char *v) { return true; }
bool SDL_SetHint(const char *name, const char *v)
{ T_CHECK(strcmp(name, SDL_HINT_AUDIO_DRIVER) != 0); return true; }     /* sdl.c sets that one with a priority */
SDL_Window *SDL_CreateWindowWithProperties(SDL_PropertiesID p) { return THING(SDL_Window); }
void SDL_DestroyWindow(SDL_Window *w) { }
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *w) { return 0; }
const SDL_DisplayMode *SDL_GetWindowFullscreenMode(SDL_Window *w) { return NULL; }
bool SDL_SetWindowFullscreenMode(SDL_Window *w, const SDL_DisplayMode *m) { return true; }
bool SDL_SetWindowFullscreen(SDL_Window *w, bool on) { return true; }
bool SDL_SyncWindow(SDL_Window *w) { return true; }
bool SDL_GetWindowSize(SDL_Window *win, int *w, int *h) { *w = W; *h = H; return true; }
bool SDL_GetWindowPosition(SDL_Window *w, int *x, int *y) { *x = *y = 100; return true; }
bool SDL_SetWindowTitle(SDL_Window *w, const char *title) { return true; }
bool SDL_SetWindowIcon(SDL_Window *w, SDL_Surface *icon) { return true; }
bool SDL_SetWindowMouseGrab(SDL_Window *w, bool on) { return true; }
bool SDL_SetWindowRelativeMouseMode(SDL_Window *w, bool on) { return true; }
bool SDL_HasMouse(void) { return true; }
bool SDL_ShowCursor(void) { return true; }
bool SDL_StartTextInput(SDL_Window *w) { return true; }
SDL_Surface *SDL_CreateSurfaceFrom(int w, int h, SDL_PixelFormat f, void *p, int pitch) { return NULL; }
void SDL_DestroySurface(SDL_Surface *s) { }
SDL_PixelFormat SDL_GetPixelFormatForMasks(int bpp, Uint32 r, Uint32 g, Uint32 b, Uint32 a) { return SDL_PIXELFORMAT_UNKNOWN; }
SDL_DisplayID *SDL_GetDisplays(int *n) { SDL_DisplayID *d = malloc(sizeof(*d)); *d = 1; *n = 1; return d; }
SDL_DisplayID SDL_GetPrimaryDisplay(void) { return 1; }
SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window *w) { return 1; }
SDL_DisplayMode **SDL_GetFullscreenDisplayModes(SDL_DisplayID d, int *n) { return NULL; }
const SDL_DisplayMode *SDL_GetCurrentDisplayMode(SDL_DisplayID d) { return NULL; }
bool SDL_GetClosestFullscreenDisplayMode(SDL_DisplayID d, int w, int h, float rate, bool high, SDL_DisplayMode *m) { return false; }
const char *SDL_GetCurrentVideoDriver(void) { return "none"; }
int SDL_GetVersion(void) { return SDL_VERSION; }
bool SDL_GL_SetAttribute(SDL_GLAttr a, int v) { return true; }
void SDL_GL_ResetAttributes(void) { }
void SDL_free(void *p) { free(p); }

/* the game's palette and the one colour of the cinematic's: three channels
   that differ, so a swapped red and blue shows */
#define GAME_RGB(i, c) ((byte)((c) == 0 ? (i) : (c) == 1 ? (i) / 2 : (i) * 3))
static const byte cin_rgb[3] = { 77, 140, 200 };

/* the renderer's files and models: one tile, a palette, no model */
static byte tile_pixels[64 * 64];
static image_t tile = { .width = 64, .height = 64, .pixels = { tile_pixels } };
struct image_s *R_FindPic(const char *name, findimage_t find) { return &tile; }
struct image_s *R_LoadImage(const char *name, const char *namewe, const char *ext, imagetype_t type, qboolean retex, loadimage_t load) { return NULL; }
int registration_sequence;
void SmoothColorImage(unsigned *dst, size_t size, size_t rstep) { }
qboolean ResizeSTB(const byte *in, int w, int h, byte *out, int ow, int oh) { return false; }
void Mod_Init(void) { }
void Mod_FreeAll(void) { }
void Mod_Modellist_f(void) { }
static int load_file(const char *name, void **buf) { *buf = calloc(1, 65536); return 65536; }
static void free_file(void *buf) { free(buf); }
static qboolean mode_info(int *w, int *h, int mode) { *w = W; *h = H; return true; }
static void menu_init(void) { }

void
GetPCXPalette(byte **map, unsigned *palette)
{
	int i;

	*map = malloc(64 * 256 + 256 * 256);

	for (i = 0; i < 1024; i++)
	{
		((byte *)palette)[i] = GAME_RGB(i / 4, i % 4);
	}
}

/* Of the pixels each frame shows: how many are not the frame's own in the
   palette and the brightness of now, and how many around the view are not
   the tile's. */
static int wrong, untiled;

/* A channel in the brightness of now, as Draw_BuildGammaTable has it,
   with its limits and its shortcut for a gamma of 1.0. */
static int
corrected(int c)
{
	const float over = Q_min(Q_max(sw_overbrightbits->value, 0.5f), 4.0f);
	const float g = 2.1 - vid_gamma->value;
	const int v = (g == 1.0f) ? (int)(c * over) :
		(int)((255 * pow((c + 0.5) / 255.5, g) + 0.5) * over);

	return Q_min(v, 255);
}

static void
end_frame(void)
{
	static int colour = 100;
	const pixel_t *frame = vid_buffer;
	Uint32 want[256];
	int i, c;

	for (i = 0; i < 256; i++)
	{
		want[i] = 0xff;

		for (c = 0; c < 3; c++)
		{
			const int in = (cl.cinematictime > 0) ? cin_rgb[c] : GAME_RGB(i, c);

			want[i] = (want[i] << 8) | corrected(in);
		}
	}

	/* the view, in a new colour: the buffers take turns */
	RE_Draw_Fill(scr_vrect.x, scr_vrect.y, scr_vrect.width, scr_vrect.height, colour++);
	sdl_rows = 0;
	RE_EndFrame();

	for (wrong = untiled = i = 0; i < W * H; i++)
	{
		const int x = i % W - scr_vrect.x, y = i / W - scr_vrect.y;

		wrong += sdl_pixels[i] != want[frame[i]];
		untiled += (x < 0 || x >= scr_vrect.width || y < 0 || y >= scr_vrect.height) &&
			sdl_pixels[i] != want[tile_pixels[0]];
	}
}

static int tiled;                       /* calls of the tile drawing */

static void
draw_tile(int x, int y, int w, int h, const char *name)
{
	tiled++;
	RE_Draw_TileClear(x, y, w, h, name);
}

/* VID_LoadRenderer's sequence with the renderer linked in: the first start,
   and a vid_restart when it runs again. */
static void
start_renderer(void)
{
	if (re.Shutdown)
	{
		re.Shutdown();
		GLimp_ShutdownGraphics();
	}

	ri = (refimport_t){ .Cvar_Get = Cvar_Get, .Cvar_Set = Cvar_Set, .Cvar_SetValue = Cvar_SetValue,
		.Cmd_AddCommand = Cmd_AddCommand, .Cmd_RemoveCommand = Cmd_RemoveCommand,
		.FS_LoadFile = load_file, .FS_FreeFile = free_file, .Vid_MenuInit = menu_init,
		.Vid_GetModeInfo = mode_info, .GLimp_InitGraphics = GLimp_InitGraphics };
	re = (refexport_t){ .Shutdown = RE_Shutdown, .PrepareForWindow = RE_PrepareForWindow,
		.InitContext = RE_InitContext, .ShutdownContext = RE_ShutdownContext,
		.GetDrawableSize = RE_GetDrawableSize, .BeginFrame = RE_BeginFrame, .EndFrame = end_frame,
		.SetPalette = RE_SetPalette, .DrawTileClear = draw_tile };
	T_REQUIRE(RE_Init());
}

/* the client in a game, drawn by the renderer, with a border around the view */
static void
start_client(void)
{
	memset(tile_pixels, 5, sizeof(tile_pixels));
	T_REQUIRE(GLimp_Init());
	stub_client_cvars();
	Q_strlcpy(vid_loaded_renderer, "soft", sizeof(vid_loaded_renderer));
	Cvar_Set("viewsize", "90");
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	memset(&viddef, 0, sizeof(viddef));
	con.initialized = true;
	cls.state = ca_active;
	cl.refresh_prepped = true;
	start_renderer();
}

/* The border around a small view: r_vsync makes the context again inside
   SCR_UpdateScreen, a vid_restart outside it. */
static void
border_view(void *arg)
{
	static const char *const others[] = { "gl1", "gl3", "metal" };
	int i;

	(void)arg;
	start_client();

	for (i = 0; i < 24; i++)
	{
		if (i == 8)
		{
			Cvar_Set("r_vsync", "0");
		}
		else if (i == 16)
		{
			start_renderer();
		}

		tiled = 0;
		SCR_UpdateScreen();
		T_EQ_INT(untiled, 0);
		/* the frame of a new context and the two after it, no other */
		T_EQ_INT(tiled, (i % 8 < 3) ? 4 : 0);
	}

	/* under another renderer's name every frame has the whole border */
	for (i = 0; i < 9; i++)
	{
		Q_strlcpy(vid_loaded_renderer, others[i / 3], sizeof(vid_loaded_renderer));
		tiled = 0;
		SCR_UpdateScreen();
		T_EQ_INT(untiled, 0);
		T_EQ_INT(tiled, 4);
	}
}

/* A vid_restart keeps the module, and its palette, in a build with
   STATIC_MODULES=1: the first frame still goes over whole, also its rows
   that are what the other new buffer holds unwritten, fence_malloc's 0x7f. */
static void
first_frame(void *arg)
{
	int i;

	(void)arg;
	Cvar_Set("sw_partialrefresh", "1");
	T_REQUIRE(GLimp_Init());

	for (i = 0; i < 2; i++)
	{
		start_renderer();
		RE_BeginFrame(0);
		RE_Draw_Fill(0, 0, W, H, 0x7f);
		RE_Draw_Fill(0, 40, W, 400, 9);
		sdl_rows = 0;
		RE_EndFrame();
		T_EQ_INT(sdl_rows, H);

		/* and the frame after it only the rows that changed */
		RE_BeginFrame(0);
		RE_Draw_Fill(0, 0, W, H, 0x7f);
		RE_Draw_Fill(0, 40, W, 401, 9);
		sdl_rows = 0;
		RE_EndFrame();
		T_CHECK(sdl_rows > 0 && sdl_rows < 4);
	}
}

/* The brightness changes in a game with a border around the view. */
static void
brighter_view(void *partial)
{
	int i;

	Cvar_Set("sw_partialrefresh", partial);
	start_client();

	for (i = 0; i < 24; i++)
	{
		if (i == 8 || i == 16)
		{
			Cvar_Set((i == 8) ? "vid_gamma" : "sw_overbrightbits", "1.3");
		}

		tiled = 0;
		SCR_UpdateScreen();
		T_EQ_INT(untiled, 0);
		T_EQ_INT(wrong, 0);
		/* no border is drawn for it, and only its own frame goes over whole */
		T_EQ_INT(tiled, (i < 3) ? 4 : 0);
		T_EQ_INT(sdl_rows, (sw_partialrefresh->value && i % 8) ? scr_vrect.height : H);
	}
}

/* A 256-colour cinematic plays through an r_vsync change, a start of the
   renderer and both changes of the brightness; the game follows it. */
static void
cinematic_palette(void *partial)
{
	int i;

	Cvar_Set("sw_partialrefresh", partial);
	start_client();
	cl.cinematictime = 1;
	for (i = 0; i < 256; i++)
	{
		memcpy(&cl.cinematicpalette[i * 3], cin_rgb, sizeof(cin_rgb));
	}

	scr_vrect = (vrect_t){ .width = W, .height = H };

	for (i = 0; i < 10; i++)
	{
		switch (i)
		{
			case 2: Cvar_Set("r_vsync", "0"); break;
			case 4: start_renderer(); break;
			/* a gamma table of 1.0, the renderer's shortcut */
			case 6: Cvar_Set("vid_gamma", "1.1"); break;
			case 8: Cvar_Set("sw_overbrightbits", "0.7"); break;
		}

		SCR_UpdateScreen();
		T_EQ_INT(r_vsync->modified, false);
		T_EQ_INT(wrong, 0);
	}

	cl.cinematictime = 0;
	SCR_UpdateScreen();
	Cvar_Set("vid_gamma", "1");
	SCR_UpdateScreen();
	T_EQ_INT(wrong, 0);
}

TEST(soft_border_is_drawn_after_a_rebuild)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(border_view, NULL, out, sizeof(out)), 0);
}

TEST(soft_first_frame_fills_a_new_texture)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(first_frame, NULL, out, sizeof(out)), 0);
}

TEST(soft_border_stays_when_the_brightness_changes)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(brighter_view, "0", out, sizeof(out)), 0);
	T_EQ_INT(t_expect_exit(brighter_view, "1", out, sizeof(out)), 0);
}

TEST(soft_cinematic_keeps_its_palette)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(cinematic_palette, "0", out, sizeof(out)), 0);
	T_EQ_INT(t_expect_exit(cinematic_palette, "1", out, sizeof(out)), 0);
}
