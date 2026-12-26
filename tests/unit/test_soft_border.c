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
 * The border around a small view (viewsize under 100) in the software
 * renderer after the loading screen (FIX515). The screen code, the
 * console and the view (cl_screen.c, cl_console.c, cl_view.c) and the
 * renderer (src/client/refresh/soft) are included whole and draw into
 * the renderer's own frame buffers: SCR_UpdateScreen, CL_PrepRefresh
 * with the loading screen's frames, and RE_Init to RE_EndFrame.
 *
 * Stand-ins: the window and SDL's calls, the image files, and the 3D
 * view, which is one fill. In that test the menu is the suite's empty
 * stub, the status bar's pictures are not drawn and no text is shown in
 * the game's frames but the console's, above the rows that are looked at,
 * so a pixel of the border that is not the tile's was left there by the
 * loading screen. The status bar still marks where it is.
 *
 * Below it: the border at every viewsize and beside a layout that is far
 * outside the picture (FIX522), and after each text and picture that is
 * drawn over it (FIX520).
 *
 * Last, since the view is here: a map name of a server that names no map
 * ends the load before the renderer is asked for it (FIX463, TASK380).
 *
 * Starting the renderer and the client is taken from the tests that
 * FIX466 (#1519) adds to test_soft_buffer.c, cut down to what this test
 * needs. All names in this object are its own (TEST_PRIVATE in the
 * Makefile).
 *
 * A child of t_expect_exit has 10 seconds, also with the sanitizers on a
 * slow host, so the long tests are cut into parts, one child for each.
 *
 * =======================================================================
 */

#include <SDL3/SDL.h>

#include "test.h"

/* ---- SDL ---- */

/* SDL's calls, answered here for one window of win_w by win_h. They are
   macros, since SDL.h makes its own names visible to every object. */
#define WIDE_W 1280
#define WIDE_H 540
#define THING(type) ((type *)(void *)&sdl_thing)
static int sdl_thing;
static int win_w, win_h;
static Uint32 sdl_pixels[WIDE_W * WIDE_H];      /* what the texture is written through */

static bool
lock_texture(void **pixels, int *pitch)
{
	*pixels = sdl_pixels;
	*pitch = win_w * 4;
	return true;
}

static bool
output_size(int *w, int *h)
{
	*w = win_w;
	*h = win_h;
	return true;
}

#define SDL_LockTexture(t, rect, pixels, pitch) lock_texture(pixels, pitch)
#define SDL_UnlockTexture(t) ((void)0)
#define SDL_CreateTexture(r, format, access, w, h) THING(SDL_Texture)
#define SDL_DestroyTexture(t) ((void)0)
#define SDL_CreateRenderer(w, name) THING(SDL_Renderer)
#define SDL_DestroyRenderer(r) ((void)0)
#define SDL_SetRenderVSync(r, vsync) true
#define SDL_GetRenderMetalLayer(r) NULL
#define SDL_SetRenderDrawColor(r, red, green, blue, alpha) true
#define SDL_RenderClear(r) true
#define SDL_RenderTexture(r, t, from, to) true
#define SDL_RenderPresent(r) true
#define SDL_GetCurrentRenderOutputSize(r, w, h) output_size(w, h)
#define SDL_GetWindowFlags(w) 0
#define SDL_SetWindowTitle(w, title) true
#define SDL_GetError() ""

/* the one name that stays visible, and test_soft_buffer.c has it too */
#define GetRefAPI Border_GetRefAPI

#include "../../src/client/refresh/soft/header/local.h"
#include "../../src/client/refresh/soft/sw_main.c"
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

#include "../../src/client/cl_console.c"
#include "../../src/client/cl_screen.c"
#include "../../src/client/cl_view.c"
#include "stub_client.h"

/* src/client/refresh/files/common.c's */
refdef_t r_newrefdef;
viddef_t vid;

/* ---- what the renderer calls ---- */

#define TILE 5                                  /* the border's colour */
#define OTHER 9                                 /* the view's and the console's */
static byte tile_pixels[64 * 64], other_pixels[128 * 128];
static image_t tile = { .width = 64, .height = 64, .asset_width = 64, .asset_height = 64,
	.mip_levels = 1, .pixels = { tile_pixels } };
static image_t other = { .width = 128, .height = 128, .asset_width = 128, .asset_height = 128,
	.mip_levels = 1, .pixels = { other_pixels } };
/* a mod's, or a new skin's: wider than the smallest view at 640x480 */
static image_t wide = { .width = 300, .height = 32, .asset_width = 300, .asset_height = 32,
	.mip_levels = 1, .pixels = { other_pixels } };
/* a digit of a status bar; a mod's, larger than the game's 16x24 */
static image_t digit = { .width = 20, .height = 30, .asset_width = 20, .asset_height = 30,
	.mip_levels = 1, .pixels = { other_pixels } };

struct image_s *
R_FindPic(const char *name, findimage_t find)
{
	static const char *const wides[] = { "loading", "pause", "net", "field_3", "wide" };
	size_t i;

	for (i = 0; i < ARRLEN(wides); i++)
	{
		if (!strcmp(name, wides[i]))
		{
			return &wide;
		}
	}

	if (!strncmp(name, "num_", 4) || !strncmp(name, "anum_", 5))
	{
		return &digit;
	}

	return strcmp(name, "backtile") ? &other : &tile;
}

struct image_s *R_LoadImage(const char *name, const char *namewe, const char *ext, imagetype_t type, qboolean retex, loadimage_t load) { return NULL; }
int registration_sequence;
void SmoothColorImage(unsigned *dst, size_t size, size_t rstep) { }
qboolean ResizeSTB(const byte *in, int w, int h, byte *out, int ow, int oh) { return false; }
void Mod_Init(void) { }
void Mod_FreeAll(void) { }
void Mod_Modellist_f(void) { }

void
GetPCXPalette(byte **map, unsigned *palette)
{
	*map = calloc(1, 64 * 256 + 256 * 256);
	memset(palette, 0, 1024);
}

static int load_file(const char *name, void **buf) { *buf = calloc(1, 65536); return 65536; }
static void free_file(void *buf) { free(buf); }
static qboolean mode_info(int *w, int *h, int mode) { *w = win_w; *h = win_h; return true; }
static void menu_init(void) { }

static qboolean
init_graphics(int fullscreen, int *w, int *h)
{
	viddef.width = *w;
	viddef.height = *h;
	return RE_InitContext(THING(SDL_Window));
}

/* ---- what the client calls, as vid.c hands it on ---- */

static int untiled;     /* pixels of the border that are not the tile's, as the frame ends */
static int tiled;       /* calls of the tile drawing */
static int loading;     /* frames of the loading screen that went over all of the border */

void
R_EndFrame(void)
{
	/* in the game with the console down, only the rows below it */
	const int top = cl.refresh_prepped ? (int)(scr_con_current * viddef.height) : 0;
	int i;

	for (untiled = 0, i = top * win_w; i < win_w * win_h; i++)
	{
		const int x = i % win_w - scr_vrect.x, y = i / win_w - scr_vrect.y;

		untiled += (x < 0 || x >= scr_vrect.width || y < 0 || y >= scr_vrect.height) &&
			vid_buffer[i] != tile_pixels[i / win_w % 64 * 64 + i % win_w % 64];
	}

	loading += !cl.refresh_prepped && untiled == win_w * win_h - scr_vrect.width * scr_vrect.height;
	RE_EndFrame();
}

void
Draw_TileClear(int x, int y, int w, int h, const char *name)
{
	tiled++;
	RE_Draw_TileClear(x, y, w, h, name);
}

void R_BeginFrame(float s) { RE_BeginFrame(s); }
void R_RenderFrame(refdef_t *fd) { RE_Draw_Fill(fd->x, fd->y, fd->width, fd->height, OTHER); }
void Draw_Fill(int x, int y, int w, int h, int c) { RE_Draw_Fill(x, y, w, h, c); }
void Draw_StretchPic(int x, int y, int w, int h, const char *n) { RE_Draw_StretchPic(x, y, w, h, n); }
void Draw_CharScaled(int x, int y, int num, float scale) { RE_Draw_CharScaled(x, y, num, scale); }

/* the pictures by name, which only the tests that turn them on draw */
static qboolean pics;
void Draw_GetPicSize(int *w, int *h, const char *n) { RE_Draw_GetPicSize(w, h, n); }

void
Draw_PicScaled(int x, int y, const char *n, float scale)
{
	if (pics)
	{
		RE_Draw_PicScaled(x, y, n, scale);
	}
}

/* the menu's and the upscaler's progress texts */
static qboolean optimizing, upscaling;
int M_OptimizeText(char lines[M_OPTIMIZE_LINES][M_OPTIMIZE_LINELEN])
{ Q_strlcpy(lines[0], "a_line_of_the_optimizer", M_OPTIMIZE_LINELEN); return optimizing; }
int CL_UpscaleProgress(char *out, size_t size)
{ Q_strlcpy(out, "upscaling_a_texture_with_a_long_name_1_of_5\nesc", size); return upscaling; }

static char registered[MAX_QPATH];      /* the last map the renderer was given */
void R_BeginRegistration(const char *map) { Q_strlcpy(registered, map, sizeof(registered)); }
void R_EndRegistration(void) { }
void CL_RegisterTEntModels(void) { }

/* ---- the test ---- */

/* VID_CheckChanges with vid_restart, the module linked in */
static void
restart_renderer(void)
{
	cl.refresh_prepped = false;
	cl.cinematicpalette_active = false;
	RE_Shutdown();
	T_CHECK(RE_Init());
}

/* The renderer's part of CL_Frame, n times: a map that is not ready is
   loaded, which draws the loading screen, and then the game is drawn.
   Returns the frames of the game with a border pixel that is not the
   tile's, and the calls of the tile drawing in them. */
static int
game_frames(int n, int *draws)
{
	int wrong = 0;

	for (*draws = 0; n > 0; n--)
	{
		if (SCR_PrepRefreshDue())
		{
			loading = 0;
			CL_PrepRefresh();
			/* more than the three frames SCR_TileClear looks at */
			T_CHECK(loading > 3);
		}

		tiled = 0;
		SCR_UpdateScreen();
		wrong += untiled != 0;
		*draws += tiled;
	}

	return wrong;
}

/* every cvar this test depends on: earlier tests leave their values */
static void
set_cvars(void)
{
	static const char *const zero[] = { "r_mode", "vid_fullscreen", "sw_partialrefresh", "con_backaspect",
		"crosshair", "netgraph", "timegraph", "debuggraph", "cl_stats", "log_stats" };
	cvar_t *const stubs[] = { cl_paused, cl_showfps, cl_showspeed, cl_timedemo, gl1_stereo, cl_noskins, cl_vwep };
	size_t i;

	for (i = 0; i < ARRLEN(zero); i++)
	{
		Cvar_Get(zero[i], "0", 0);
		Cvar_Set(zero[i], "0");
	}

	for (i = 0; i < ARRLEN(stubs); i++)
	{
		Cvar_Set(stubs[i]->name, "0");
	}

	Cvar_Set("r_vsync", "1");
	Cvar_Set("r_consolescale", "-1");
	Cvar_Set("r_menuscale", "-1");
	log_stats = Cvar_Get("log_stats", "0", 0);
}

/* a game's status bar, the same one hidden (it marks nothing), a mod that
   has none, and that mod with the console down */
static const struct
{
	const char *hudscale, *layout;
	float console;
} huds[] = { { "-1", "yb -24 xv 0 hnum", 0 }, { "0", "yb -24 xv 0 hnum", 0 }, { "-1", "", 0 }, { "-1", "", 0.5f } };

typedef struct
{
	int w, h, viewsize;
	int draws[4];   /* of the tile in one frame, with each of the huds */
	int first;      /* of the two huds that one child goes through */
} small_view_t;

/* the client in a game, drawn by the renderer, with no map loaded yet */
static void
start_client(int w, int h, const char *viewsize)
{
	win_w = w;
	win_h = h;
	memset(tile_pixels, TILE, sizeof(tile_pixels));
	memset(other_pixels, OTHER, sizeof(other_pixels));
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	Q_strlcpy(vid_loaded_renderer, "soft", sizeof(vid_loaded_renderer));
	SCR_Init();
	V_Init();
	/* TASK374: there before a view is drawn, for "optimize speed" to hold */
	T_CHECK(Cvar_FindVar("crosshair_3d") && Cvar_FindVar("crosshair_3d_glow"));
	set_cvars();
	Cvar_Set("viewsize", viewsize);

	ri = (refimport_t){ .Cvar_Get = Cvar_Get, .Cvar_Set = Cvar_Set, .Cvar_SetValue = Cvar_SetValue,
		.Cmd_AddCommand = Cmd_AddCommand, .Cmd_RemoveCommand = Cmd_RemoveCommand,
		.FS_LoadFile = load_file, .FS_FreeFile = free_file, .Vid_MenuInit = menu_init,
		.Vid_GetModeInfo = mode_info, .GLimp_InitGraphics = init_graphics };
	T_CHECK(RE_Init());
	Con_Init();
	cls.state = ca_active;
	cl.refdef.fov_x = 90;
	Q_strlcpy(cl.configstrings[CS_MODELS + 1], "maps/test.bsp", sizeof(cl.configstrings[0]));
}

static void
loaded_view(void *arg)
{
	const small_view_t *v = arg;
	int i, draws;

	start_client(v->w, v->h, va("%d", v->viewsize));
	/* three digits, so that the number begins left of the smallest view */
	cl.frame.playerstate.stats[STAT_HEALTH] = 100;

	for (i = 2 * v->first; i < 2 * v->first + 4 && !t_failures(); i++)
	{
		scr_con_current = huds[i / 2].console;
		cls.key_dest = scr_con_current ? key_console : key_game;
		Cvar_Set("r_hudscale", huds[i / 2].hudscale);
		Q_strlcpy(cl.configstrings[CS_STATUSBAR], huds[i / 2].layout, sizeof(cl.configstrings[0]));

		if (i % 2 == 0)
		{
			restart_renderer();
		}
		else
		{
			/* another map in the same context, and the wait for it */
			cl.refresh_prepped = false;
			cls.state = ca_connected;
			SCR_UpdateScreen();
			SCR_UpdateScreen();
			cls.state = ca_active;
		}

		/* the whole border in three frames (the console hides what is
		   above the view), then what the status bar or the console may
		   have drawn over, as before FIX515 */
		T_EQ_INT(game_frames(3, &draws), 0);
		T_EQ_INT(draws, 3 * (scr_con_current ? 3 : 4));
		T_EQ_INT(game_frames(20, &draws), 0);
		T_EQ_INT(draws, 20 * v->draws[i / 2]);

		if (t_failures())
		{
			fprintf(stderr, "\n%dx%d, viewsize %d, status bar %d, %s: %d border pixels wrong in the last frame\n",
				win_w, win_h, v->viewsize, i / 2, (i % 2) ? "another map" : "vid_restart", untiled);
		}
	}
}

TEST(soft_border_is_drawn_after_the_loading_screen)
{
	/* the smallest view, a usual one, and a border of a few pixels; the
	   bar begins left of the smallest view, so it takes two calls, and so
	   does the console, which is wider than any view */
	small_view_t views[] = {
		{ 640, 480, 40, { 2, 0, 0, 2 } }, { 640, 480, 90, { 1, 0, 0, 2 } }, { 640, 480, 99, { 1, 0, 0, 2 } },
		{ WIDE_W, WIDE_H, 40, { 2, 0, 0, 2 } }, { WIDE_W, WIDE_H, 90, { 1, 0, 0, 2 } },
		{ WIDE_W, WIDE_H, 99, { 1, 0, 0, 2 } } };
	char out[4096];
	size_t i;

	for (i = 0; i < ARRLEN(views); i++)
	{
		for (views[i].first = 0; views[i].first < (int)ARRLEN(huds); views[i].first += 2)
		{
			T_EQ_INT(t_expect_exit(loaded_view, &views[i], out, sizeof(out)), 0);
		}
	}
}

/* ---- FIX522 ---- */

/* The border and the view for every size a player can choose: the view as
   it was before FIX522, and the tile, of many colours here, in its place. */
typedef struct
{
	int before, from, to;   /* the size at the start, and those looked at */
} sizes_t;

static void
every_viewsize(void *arg)
{
	const sizes_t *v = arg;
	int size, i, draws;

	start_client(WIDE_W, WIDE_H, va("%d", v->before));
	T_EQ_INT(game_frames(4, &draws), 0);

	for (i = 0; i < 64 * 64; i++)
	{
		tile_pixels[i] = 10 + i % 241;
	}

	for (size = v->from; size >= v->to; size--)
	{
		Cvar_SetValue("viewsize", size);
		/* what of the border is on the screen already is of the old view's */
		SCR_DirtyScreen();
		T_EQ_INT(game_frames(3, &draws), 0);
		T_EQ_INT(scr_vrect.width, WIDE_W * size / 100);
		T_EQ_INT(scr_vrect.height, WIDE_H * size / 100);
		T_EQ_INT(scr_vrect.x, (WIDE_W - scr_vrect.width) / 2);
		T_EQ_INT(scr_vrect.y, (WIDE_H - scr_vrect.height) / 2);
	}
}

TEST(soft_border_is_the_tile_at_every_viewsize)
{
	sizes_t parts[] = { { 100, 100, 80 }, { 80, 79, 60 }, { 60, 59, 40 } };
	char out[4096];
	size_t i;

	for (i = 0; i < ARRLEN(parts); i++)
	{
		T_EQ_INT(t_expect_exit(every_viewsize, &parts[i], out, sizeof(out)), 0);
	}
}

/* a viewsize that is no number, or none that a player can choose */
static void
odd_viewsize(void *arg)
{
	static const struct { const char *set; int is; } odd[] = {
		{ "nan", 40 }, { "-nan", 40 }, { "inf", 100 }, { "-inf", 40 }, { "1e30", 100 }, { "-1e30", 40 }, { "x", 40 } };
	size_t i;
	int draws;

	start_client(640, 480, "90");

	for (i = 0; i < ARRLEN(odd); i++)
	{
		Cvar_Set("viewsize", odd[i].set);
		T_EQ_INT(game_frames(4, &draws), 0);
		T_EQ_INT(scr_vrect.width, 640 * odd[i].is / 100);
		T_EQ_INT(scr_vrect.height, 480 * odd[i].is / 100);
		T_EQ_INT((int)scr_viewsize->value, odd[i].is);
	}
}

TEST(viewsize_that_is_no_number_gives_a_view)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(odd_viewsize, NULL, out, sizeof(out)), 0);
}

/* Every word of a layout that draws, at places up to and past the ends of
   the integer range, by every word that sets a place; one of FAR_PARTS
   equal parts of them. */
#define FAR_PARTS 3

static void
far_layout(void *arg)
{
	const int part = *(const int *)arg;
	static const char *const at[] = { "-99999999999999999999", "-2147483648", "-2147483500", "-70000", "0",
		"70000", "2147483100", "2147483647", "4294967296", "99999999999999999999" };
	static const char *const words[] = { "string \"a word\"", "string2 word", "cstring \"two\nlines\"",
		"cstring2 word", "stat_string 1", "pic 2", "picn wide", "num 3 1", "hnum", "anum", "rnum" };
	static const char *const place[][2] = { { "xl", "yt" }, { "xr", "yb" }, { "xv", "yv" } };
	const int n = ARRLEN(at);
	size_t w;
	int i, draws;

	start_client(640, 480, "40");
	pics = true;
	Q_strlcpy(cl.configstrings[1], "text", sizeof(cl.configstrings[0]));
	Q_strlcpy(cl.configstrings[CS_IMAGES + 1], "wide", sizeof(cl.configstrings[0]));
	Q_strlcpy(cl.clientinfo[0].name, "player", sizeof(cl.clientinfo[0].name));
	Q_strlcpy(cl.clientinfo[0].iconname, "wide", sizeof(cl.clientinfo[0].iconname));
	cl.frame.playerstate.stats[STAT_HEALTH] = 100;
	cl.frame.playerstate.stats[STAT_AMMO] = 100;
	cl.frame.playerstate.stats[STAT_ARMOR] = 100;
	cl.frame.playerstate.stats[STAT_FLASHES] = 7;
	cl.frame.playerstate.stats[1] = 1;
	cl.frame.playerstate.stats[2] = 1;
	game_frames(4, &draws);

	for (i = 3 * n * n * part / FAR_PARTS; i < 3 * n * n * (part + 1) / FAR_PARTS; i++)
	{
		const char *x = at[i / 3 % n], *y = at[i / 3 / n];

		Com_sprintf(cl.configstrings[CS_STATUSBAR], 2 * sizeof(cl.configstrings[0]), "%s %s %s %s ",
			place[i % 3][0], x, place[i % 3][1], y);

		for (w = 0; w < ARRLEN(words); w++)
		{
			Q_strlcat(cl.configstrings[CS_STATUSBAR], va("%s ", words[w]), 8 * sizeof(cl.configstrings[0]));
		}

		Q_strlcat(cl.configstrings[CS_STATUSBAR], va("client %s %s 0 1 2 3 ctf %s %s 0 1 2", x, y, x, y),
			8 * sizeof(cl.configstrings[0]));
		game_frames(1, &draws);
		/* the frame after it draws the border where the marks are */
		cl.configstrings[CS_STATUSBAR][0] = '\0';
		game_frames(1, &draws);
	}
}

TEST(soft_border_with_a_layout_far_outside)
{
	char out[4096];
	int part;

	for (part = 0; part < FAR_PARTS; part++)
	{
		T_EQ_INT(t_expect_exit(far_layout, &part, out, sizeof(out)), 0);
	}
}

/* ---- FIX520 ---- */

/* what is drawn over the border: a layout, or one of the others */
typedef enum { LAYOUT, CENTRE, UPSCALE, OPTIMIZE, PAUSED, NET, LOADING } over_t;

static const struct
{
	const char *name;
	over_t what;
	const char *layout;
} overs[] = {
	{ "centre text", CENTRE },
	{ "string", LAYOUT, "xl 8 yt 8 string a_word" },
	{ "string2", LAYOUT, "xr -80 yb -40 string2 a_word" },
	{ "cstring", LAYOUT, "xv 0 yb -40 cstring \"a_word\nand_a_longer_one_below_it\"" },
	{ "cstring2", LAYOUT, "xv 0 yb -40 cstring2 a_word" },
	{ "stat_string", LAYOUT, "xl 8 yb -40 stat_string 1" },
	{ "client", LAYOUT, "client 60 104 0 1 2 3" },
	{ "ctf", LAYOUT, "ctf 240 200 0 1234567890 2" },
	{ "pic", LAYOUT, "xl 8 yt 8 pic 2" },
	{ "picn", LAYOUT, "xl 8 yb -40 picn wide" },
	{ "hnum", LAYOUT, "xl 8 yb -40 hnum" },
	{ "anum", LAYOUT, "xl 8 yb -40 anum" },
	{ "rnum", LAYOUT, "xl 8 yb -40 rnum" },
	{ "num", LAYOUT, "xl 8 yb -40 num 3 1" },
	{ "upscale_textures", UPSCALE },
	{ "the optimizer", OPTIMIZE },
	{ "pause", PAUSED },
	{ "connection", NET },
	{ "loading", LOADING },
};

static void
show_over(over_t what, const char *layout, qboolean on)
{
	Q_strlcpy(cl.configstrings[CS_STATUSBAR], (on && what == LAYOUT) ? layout : "", sizeof(cl.configstrings[0]));

	if (what == CENTRE && on)
	{
		char text[] = "a_centred_text_that_is_forty_letters_long";

		SCR_CenterPrint(text);
		Con_ClearNotify();
	}

	scr_centertime_off = (on && what == CENTRE) ? 1000 : 0;
	upscaling = on && what == UPSCALE;
	optimizing = on && what == OPTIMIZE;
	Cvar_Set(cl_paused->name, (on && what == PAUSED) ? "1" : "0");
	cls.netchan.outgoing_sequence = (on && what == NET) ? CMD_BACKUP : 0;
	scr_draw_loading = on && what == LOADING;
}

/* a client with a text, a picture or a number for every one of them */
static void
start_drawn_over(int w, int h)
{
	start_client(w, h, "40");
	pics = true;
	Q_strlcpy(cl.configstrings[1], "a_text_of_the_mod", sizeof(cl.configstrings[0]));
	Q_strlcpy(cl.configstrings[CS_IMAGES + 1], "wide", sizeof(cl.configstrings[0]));
	Q_strlcpy(cl.clientinfo[0].name, "a_player_with_a_long_name", sizeof(cl.clientinfo[0].name));
	Q_strlcpy(cl.clientinfo[0].iconname, "wide", sizeof(cl.clientinfo[0].iconname));
	cl.clientinfo[0].icon = (struct image_s *)&wide;
	cl.frame.playerstate.stats[STAT_HEALTH] = 100;
	cl.frame.playerstate.stats[STAT_AMMO] = 100;
	cl.frame.playerstate.stats[STAT_ARMOR] = 100;
	cl.frame.playerstate.stats[STAT_FLASHES] = 7;
	cl.frame.playerstate.stats[1] = 1;
	cl.frame.playerstate.stats[2] = 1;
}

/* the things that one child draws over the border, from the first on */
#define OVERS_PART 3

typedef struct
{
	int w, h;
	size_t first;
} over_part_t;

static void
drawn_over(void *arg)
{
	const over_part_t *v = arg;
	size_t i;
	int over, wrong, after, draws;

	start_drawn_over(v->w, v->h);

	for (i = v->first; i < v->first + OVERS_PART && i < ARRLEN(overs); i++)
	{
		SCR_DirtyScreen();
		T_EQ_INT(game_frames(6, &draws), 0);

		show_over(overs[i].what, overs[i].layout, true);
		over = game_frames(5, &draws);
		show_over(overs[i].what, overs[i].layout, false);
		wrong = game_frames(3, &draws);
		after = game_frames(20, &draws);

		/* it went over the border, no frame shows what it left, and then
		   nothing draws the border any more */
		if (over != 5 || wrong || after || draws)
		{
			t_fail(__FILE__, __LINE__, "%dx%d, %s: over the border in %d of 5 frames; after it %d of 23 frames "
				"wrong, %d pixels in the last; %d tiles drawn when it was gone", win_w, win_h, overs[i].name,
				over, wrong + after, untiled, draws);
		}
	}
}

TEST(soft_border_keeps_nothing_that_was_drawn_over_it)
{
	over_part_t views[] = { { 640, 480 }, { WIDE_W, WIDE_H } };
	char out[16384];
	size_t i;

	for (i = 0; i < ARRLEN(views); i++)
	{
		for (views[i].first = 0; views[i].first < ARRLEN(overs); views[i].first += OVERS_PART)
		{
			T_EQ_INT(t_expect_exit(drawn_over, &views[i], out, sizeof(out)), 0);
		}
	}
}

typedef struct
{
	int w, h;
	const char *scale;
} scale_t;

/* The same at scales that are not whole, where a place and a size are cut to
   whole pixels one by one: two frames of each thing, one for each of the
   renderer's buffers, and the three after them. */
static void
drawn_over_scaled(void *arg)
{
	const scale_t *v = arg;
	size_t i;
	int over, wrong, draws;

	start_drawn_over(v->w, v->h);
	T_EQ_INT(game_frames(4, &draws), 0);
	Cvar_Set("r_consolescale", v->scale);
	Cvar_Set("r_hudscale", v->scale);
	Cvar_Set("r_menuscale", v->scale);

	for (i = 0; i < ARRLEN(overs); i++)
	{
		show_over(overs[i].what, overs[i].layout, true);
		over = game_frames(2, &draws);
		show_over(overs[i].what, overs[i].layout, false);
		wrong = game_frames(3, &draws);

		/* soft draws no picture that does not fit beside its place,
		   as the wide one of the connection in the smaller window */
		if ((over != 2 && overs[i].what != NET) || wrong)
		{
			t_fail(__FILE__, __LINE__, "%dx%d, scale %s, %s: over the border in %d of 2 frames; after it %d "
				"of 3 frames wrong, %d pixels in the last", win_w, win_h, v->scale, overs[i].name,
				over, wrong, untiled);
			SCR_DirtyScreen();
			game_frames(3, &draws);
		}
	}
}

TEST(soft_border_keeps_nothing_at_a_scale_that_is_not_whole)
{
	/* up to the most that each window allows; the centre text's last letter
	   ends right of the whole line's width at 1.04, 1.09 and 2.03 */
	scale_t scales[] = { { 640, 480, "1.04" }, { 640, 480, "1.09" }, { 640, 480, "1.5" }, { 640, 480, "1.99" },
		{ WIDE_W, WIDE_H, "2.03" }, { WIDE_W, WIDE_H, "2.13" }, { WIDE_W, WIDE_H, "2.25" } };
	char out[16384];
	size_t i;

	for (i = 0; i < ARRLEN(scales); i++)
	{
		T_EQ_INT(t_expect_exit(drawn_over_scaled, &scales[i], out, sizeof(out)), 0);
	}
}

/* What is wholly in the view, wholly outside the picture or hidden has the
   border drawn no more than nothing at all. */
static void
not_over(void *arg)
{
	static const struct { const char *hudscale, *layout; } in[] = {
		{ "-1", "xv 100 yv 100 string a_word string2 a_word stat_string 1 yv 120 ctf 80 130 0 1 2" },
		{ "-1", "xv 0 yv 100 cstring a_word cstring2 a_word" },
		{ "-1", "xl -900 yt 8 string a_word xr 8 string2 a_word yb 8 stat_string 1 picn wide" },
		{ "0", "xl 8 yt 8 string a_word xr -80 yb -8 string2 a_word cstring a_word picn wide pic 2" } };
	size_t i;
	int draws;

	start_client(WIDE_W, WIDE_H, "50");
	pics = true;
	Q_strlcpy(cl.configstrings[1], "text", sizeof(cl.configstrings[0]));
	Q_strlcpy(cl.configstrings[CS_IMAGES + 1], "wide", sizeof(cl.configstrings[0]));
	Q_strlcpy(cl.clientinfo[0].name, "player", sizeof(cl.clientinfo[0].name));
	cl.frame.playerstate.stats[1] = 1;
	cl.frame.playerstate.stats[2] = 1;
	T_EQ_INT(game_frames(4, &draws), 0);

	for (i = 0; i < ARRLEN(in); i++)
	{
		Cvar_Set("r_hudscale", in[i].hudscale);
		Q_strlcpy(cl.configstrings[CS_STATUSBAR], in[i].layout, sizeof(cl.configstrings[0]) * 2);
		T_EQ_INT(game_frames(10, &draws), 0);

		if (draws)
		{
			t_fail(__FILE__, __LINE__, "hud scale %s, \"%s\": %d tiles drawn", in[i].hudscale, in[i].layout, draws);
		}
	}
}

TEST(soft_border_is_not_drawn_for_what_does_not_touch_it)
{
	char out[8192];

	T_EQ_INT(t_expect_exit(not_over, NULL, out, sizeof(out)), 0);
}

/* ---- FIX463 ---- */

static void
bad_map_name(void *arg)
{
	static const char *const bad[] = { "a", "maps/x", "x.bsp", "maps/.bsp", "maps/x.ent" };
	size_t i;

	start_client(640, 480, "100");

	for (i = 0; i < ARRLEN(bad); i++)
	{
		Q_strlcpy(cl.configstrings[CS_MODELS + 1], bad[i], sizeof(cl.configstrings[0]));
		Q_strlcpy(registered, "none", sizeof(registered));
		T_EXPECT_DROP(CL_PrepRefresh());
		T_EQ_STR(registered, "none");
		T_CHECK(!cl.refresh_prepped);
	}

	/* and a good one gets there */
	Q_strlcpy(cl.configstrings[CS_MODELS + 1], "maps/x.bsp", sizeof(cl.configstrings[0]));
	CL_PrepRefresh();
	T_EQ_STR(registered, "x");
	T_CHECK(cl.refresh_prepped);
}

/*
 * Kills: the refusal in CL_PrepRefresh gone, or its result not looked at.
 */
TEST(bad_map_name_never_reaches_the_renderer)
{
	char out[8192];

	T_EQ_INT(t_expect_exit(bad_map_name, NULL, out, sizeof(out)), 0);
}
