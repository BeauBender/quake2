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
 * (FIX437, holding FIX62, FIX63 and FIX282; FIX445; FIX466; FIX476). The files of src/client/refresh/soft
 * are included whole, so each test calls the function the game runs:
 *
 * - SWimp_CreateRender at 480x640 and 640x480, then the code that indexes
 *   what it allocated: an underwater frame through R_BeginEdgeFrame,
 *   R_EmitEdge, R_ScanEdges and D_WarpScreen. Every request it makes of
 *   malloc ends at a page that cannot be touched, so one element past a
 *   table ends the test, with or without a sanitizer.
 * - SWimp_CreateRender a second time at the same size, then D_WarpScreen
 *   over the new tables.
 * - R_InitGraphics, and again with the module's data kept, under a view
 *   that stands still (FIX445), then RE_RenderFrame over the depth buffer.
 * - RE_Draw_CharScaled at the edges of a small frame, against a plain
 *   drawing without a clip, with guard rows before and after the frame.
 * - The renderer started by RE_Init, with SCR_UpdateScreen to say which part
 *   of the border is tiled (FIX466): the border and a cinematic's palette
 *   when a setting changes (the brightness: FIX476), and the first frame of
 *   a start.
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

/* A start of the renderer, two frames of a view that stands still, and the
   same again, as a vid_restart does where the module stays loaded.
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
   and the ones outside the frame are dropped. Row r shows glyph row
   r / scale (FIX281), and near the bottom only the glyph rows that fit are
   drawn, as before FIX63. Returns whether the character is drawn at all. */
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
			const byte p = ch_atlas[((c >> 4) * 8 + top + (int)(r / (double)scale)) * CH_ATLAS +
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

TEST(soft_char_stays_in_the_frame)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(char_edges, NULL, out, sizeof(out)), 0);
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

/* ---- a started renderer under the client's screen code (FIX466) ---- */

#include "../../src/client/header/client.h"
#include "stub_client.h"

/* SDL's renderer in one 640x480 window without high density pixels */
#define W 640
#define H 480
#define THING(type) ((type *)(void *)&sdl_thing)
static int sdl_thing, sdl_contexts, sdl_vsync;
static Uint32 sdl_pixels[W * H];        /* what the texture is written through */
static int sdl_rows;                    /* the rows given out by SDL_LockTexture */

SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, const char *name) { sdl_contexts++; return THING(SDL_Renderer); }
void SDL_DestroyRenderer(SDL_Renderer *r) { }
bool SDL_SetRenderVSync(SDL_Renderer *r, int vsync) { sdl_vsync = vsync; return true; }
void *SDL_GetRenderMetalLayer(SDL_Renderer *r) { return NULL; }
bool SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 red, Uint8 g, Uint8 b, Uint8 a) { return true; }
bool SDL_RenderClear(SDL_Renderer *r) { return true; }
bool SDL_RenderTexture(SDL_Renderer *r, SDL_Texture *t, const SDL_FRect *s, const SDL_FRect *d) { return true; }
bool SDL_RenderPresent(SDL_Renderer *r) { return true; }
bool SDL_GetCurrentRenderOutputSize(SDL_Renderer *r, int *w, int *h) { *w = W; *h = H; return true; }
bool SDL_SetWindowTitle(SDL_Window *w, const char *title) { return true; }
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *w) { return 0; }
SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, SDL_PixelFormat f, SDL_TextureAccess a, int w, int h) { return THING(SDL_Texture); }
void SDL_DestroyTexture(SDL_Texture *t) { }
void SDL_UnlockTexture(SDL_Texture *t) { }
bool SDL_LockTexture(SDL_Texture *t, const SDL_Rect *r, void **pixels, int *pitch)
{ *pixels = sdl_pixels + (r ? r->y * W : 0); *pitch = W * 4; sdl_rows += r ? r->h : H; return true; }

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
static qboolean init_graphics(int fullscreen, int *w, int *h) { return RE_InitContext(THING(SDL_Window)); }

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

/* VID_LoadRenderer's sequence with the renderer linked in: the first start,
   and a vid_restart when it runs again. */
static void
start_renderer(void)
{
	if (sdl_contexts)
	{
		RE_Shutdown();
	}

	ri = (refimport_t){ .Cvar_Get = Cvar_Get, .Cvar_Set = Cvar_Set, .Cvar_SetValue = Cvar_SetValue,
		.Cmd_AddCommand = Cmd_AddCommand, .Cmd_RemoveCommand = Cmd_RemoveCommand,
		.FS_LoadFile = load_file, .FS_FreeFile = free_file, .Vid_MenuInit = menu_init,
		.Vid_GetModeInfo = mode_info, .GLimp_InitGraphics = init_graphics };
	T_REQUIRE(RE_Init());
}

/* the client in a game, drawn by the renderer, with a border around the view */
static void
start_client(void)
{
	memset(tile_pixels, 5, sizeof(tile_pixels));
	stub_client_cvars();
	Q_strlcpy(vid_loaded_renderer, "soft", sizeof(vid_loaded_renderer));
	Cvar_Set("viewsize", "90");
	Cvar_Set("r_vsync", "1");       /* the tests turn it off; an earlier test may have */
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	viddef.width = W;
	viddef.height = H;
	con.initialized = true;
	cls.state = ca_active;
	cl.refresh_prepped = true;
	start_renderer();
	T_EQ_INT(sdl_vsync, 1);
	SCR_DirtyScreen();      /* CL_PrepRefresh's, after every start */
}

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

/* Shows a frame: what SCR_UpdateScreen has tiled of the border, and the view
   in a new colour, so the buffers take turns. Of the pixels shown, none may
   be another than the frame's own in the palette and the brightness of now,
   and none around the view another than the tile's. */
static void
show_frame(void)
{
	static int colour = 100;
	const pixel_t *frame = vid_buffer;
	int (*const t)[4] = stub_calls.tile;
	int i, c, wrong = 0, untiled = 0;
	Uint32 want[256];

	memset(&stub_calls, 0, sizeof(stub_calls));
	sdl_rows = 0;
	RE_BeginFrame(0);
	SCR_UpdateScreen();

	for (i = 0; i < stub_calls.tiles; i++)
	{
		RE_Draw_TileClear(t[i][0], t[i][1], t[i][2], t[i][3], "backtile");
	}

	RE_Draw_Fill(scr_vrect.x, scr_vrect.y, scr_vrect.width, scr_vrect.height, colour++);
	RE_EndFrame();

	for (i = 0; i < 256; i++)
	{
		want[i] = 0xff;

		for (c = 0; c < 3; c++)
		{
			want[i] = (want[i] << 8) | corrected(cl.cinematictime > 0 ? cin_rgb[c] : GAME_RGB(i, c));
		}
	}

	for (i = 0; i < W * H; i++)
	{
		const int x = i % W - scr_vrect.x, y = i / W - scr_vrect.y;

		wrong += sdl_pixels[i] != want[frame[i]];
		untiled += (x < 0 || x >= scr_vrect.width || y < 0 || y >= scr_vrect.height) &&
			sdl_pixels[i] != want[tile_pixels[0]];
	}

	T_EQ_INT(wrong, 0);
	T_EQ_INT(untiled, 0);
}

/* A game with a border around the view, in which a setting changes. */
static void
border_view(void *partial)
{
	static const char *const change[] = { NULL, "r_vsync", "vid_gamma", "sw_overbrightbits" };
	int i;

	Cvar_Set("sw_partialrefresh", partial);
	start_client();

	for (i = 0; i < 32; i++)
	{
		if (i == 8 || i == 16 || i == 24)
		{
			Cvar_Set(change[i / 8], (i == 8) ? "0" : "1.3");
		}

		show_frame();
		/* no border is drawn for it, and only the first frame and those with
		   a new brightness go over whole */
		T_EQ_INT(stub_calls.tiles, (i < 3) ? 4 : 0);
		T_EQ_INT(sdl_rows, (sw_partialrefresh->value && (i % 8 || i == 8)) ? scr_vrect.height : H);
	}

	T_EQ_INT(sdl_vsync, 0);
	T_EQ_INT(sdl_contexts, 1);
}

/* A 256-colour cinematic, whose palette the client sends once, and the game
   after it. */
static void
cinematic_palette(void *partial)
{
	int i;

	Cvar_Set("sw_partialrefresh", partial);
	start_client();
	show_frame();
	scr_vrect = (vrect_t){ .width = W, .height = H };
	cl.cinematictime = 1;

	for (i = 0; i < 256; i++)
	{
		memcpy(&cl.cinematicpalette[i * 3], cin_rgb, sizeof(cin_rgb));
	}

	RE_SetPalette(cl.cinematicpalette);

	for (i = 0; i < 8; i++)
	{
		switch (i)
		{
			case 2: Cvar_Set("r_vsync", "0"); break;
			/* a gamma table of 1.0, the renderer's shortcut */
			case 4: Cvar_Set("vid_gamma", "1.1"); break;
			case 6: Cvar_Set("sw_overbrightbits", "0.7"); break;
		}

		show_frame();
	}

	RE_SetPalette(NULL);
	cl.cinematictime = 0;
	Cvar_Set("vid_gamma", "1");
	show_frame();

	T_EQ_INT(sdl_vsync, 0);
	T_EQ_INT(sdl_contexts, 1);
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

TEST(soft_border_stays_when_a_setting_changes)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(border_view, "0", out, sizeof(out)), 0);
	T_EQ_INT(t_expect_exit(border_view, "1", out, sizeof(out)), 0);
}

TEST(soft_cinematic_keeps_its_palette)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(cinematic_palette, "0", out, sizeof(out)), 0);
	T_EQ_INT(t_expect_exit(cinematic_palette, "1", out, sizeof(out)), 0);
}

TEST(soft_first_frame_fills_a_new_texture)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(first_frame, NULL, out, sizeof(out)), 0);
}
