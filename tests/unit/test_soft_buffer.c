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
 * (FIX437, holding FIX62, FIX63 and FIX282; FIX445). The files of src/client/refresh/soft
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
 * - RE_Draw_CharScaled at the edges of a small frame, against a plain
 *   drawing without a clip, with guard rows before and after the frame.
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

/* The depth values of the view that nobody wrote since fence_malloc handed
   the buffer out: a depth has 16 bits, so none is 0x7f7f7f7f. */
static int
unwritten(const refdef_t *fd)
{
	int u, v, n = 0;

	for (v = fd->y; v < fd->y + fd->height; v++)
	{
		for (u = fd->x; u < fd->x + fd->width; u++)
		{
			n += d_pzbuffer[v * vid_buffer_width + u] == 0x7f7f7f7f;
		}
	}

	return n;
}

/* A context, two frames of a view that stands still, and the same again.
   The view leaves a border on all sides (viewsize under 100), so no span
   touches an edge of the buffer. */
static void
standing_view(void *arg)
{
	static cvar_t off, on = { .value = 1 }, level;  /* the frame writes r_lightlevel */
	static model_t world = { .nodes = (mnode_t *)&leaf, .leafs = &leaf, .numleafs = 1 };
	refdef_t view = { .x = 64, .y = 36, .width = 1152, .height = 648,
		.fov_x = 90, .fov_y = 59, .vieworg = { 8, 8, 8 } };
	int i;

	(void)arg;
	underwater_view(1280, 720);
	sw_drawflat = sw_aliasstats = sw_custom_particles = &off;
	r_drawentities = r_novis = r_lockpvs = &off;
	r_drawworld = &on;
	r_speeds = r_dspeeds = r_cull = &off;
	r_lightlevel = &level;
	r_worldmodel = &world;

	for (i = 0; i < 2; i++)
	{
		R_InitGraphics(1280, 720);
		SWimp_CreateRender(1280, 720);
		RE_RenderFrame(&view);
		T_EQ_INT(fastmoving, i == 0);
		T_EQ_INT(unwritten(&view), 0);
		RE_RenderFrame(&view);
		T_EQ_INT(fastmoving, false);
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
