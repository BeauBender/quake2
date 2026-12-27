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
 * The 3D view behind an open menu (FIX533): how many scenes the Metal
 * renderer draws for it, and which picture is on the screen. The client's
 * screen and view (cl_screen.c, cl_view.c) and the renderer's decision
 * (rm_hold.c) are included whole. R_RenderFrame below stands in for
 * R_HoldBegin and R_HoldEnd of rm_main.c: a picture is the place the
 * scene was seen from and the size it was drawn at.
 *
 * All names in this object are its own (TEST_PRIVATE in the Makefile).
 *
 * =======================================================================
 */

#include "test.h"

#include "../../src/client/cl_screen.c"
#include "../../src/client/cl_view.c"
#include "../../src/client/refresh/metal/rm_hold.c"
#include "stub_client.h"

typedef struct
{
	float org;
	int w, h;
} picture_t;

static rm_hold_t hold;
static picture_t kept, seen;    /* the renderer's copy, and what the frame shows; w 0 is black */
static qboolean have;
static int scenes, resets, several;
static int gpu;                 /* frames that the GPU still needs for the last scene */
static int cost;                /* and what each scene takes */
static int marks;               /* of the last view */
static int drawing;             /* 0 is a frame that the renderer skips */
static int views;               /* how often a view was handed over at all, */
static int newest;              /* and the first entity's frame in the last one, a mark of the level it is of */
static float drawn_time;        /* the last scene's, by which the water moves, */
static int times;               /* and how often it was another one than before */

void
R_RenderFrame(refdef_t *fd)
{
	const rm_hold_in_t in = {
		.menu = (fd->rdflags & RDF_MENU) != 0, .renew = (fd->rdflags & RDF_MENU_NEW) != 0,
		.wait = (fd->rdflags & RDF_MENU_WAIT) != 0, .drawing = drawing,
		.have = have && kept.w == viddef.width && kept.h == viddef.height, .busy = gpu > 0
	};
	int reset;
	const int what = rm_hold_step(&hold, &in, &reset);

	views++;
	newest = fd->num_entities ? fd->entities[0].frame : -1;
	marks = fd->rdflags;
	resets += reset;

	if (!drawing)
	{
		T_CHECK(what != RM_HOLD_DRAW);
		return;
	}

	if (what == RM_HOLD_SHOW)
	{
		seen = kept;
		return;
	}

	scenes++;
	times += fd->time != drawn_time;
	drawn_time = fd->time;
	gpu = cost;
	seen = (picture_t){ fd->vieworg[0], viddef.width, viddef.height };

	if (what == RM_HOLD_DRAW)
	{
		kept = seen;
		have = true;
		rm_hold_drew(&hold, 1, several);
	}
	else
	{
		have = false;
	}
}

static char registered[MAX_QPATH];	/* the last map that the renderer was asked for */
void R_EndRegistration(void) { }
void R_BeginRegistration(const char *map) { Q_strlcpy(registered, map, sizeof(registered)); }

void R_BeginFrame(float s) { seen = (picture_t){ 0 }; }
void M_Draw(void) { }

void
R_EndFrame(void)
{
	gpu -= gpu > 0;

	if (rm_hold_frame_end(&hold))
	{
		have = false;
	}
}

/* n frames of ms each; the world moves by one with each when the game goes on */
static int
frames(int n, int ms)
{
	const int before = scenes;

	while (n-- > 0)
	{
		cls.realtime += ms;
		cl.time += ms;
		cl.frame.playerstate.pmove.origin[0] += 8;
		SCR_UpdateScreen();
	}

	return scenes - before;
}

/* a game that is played, one frame of it drawn; paused is what a menu does to a single player one */
static void
start(const char *renderer)
{
	static const char *const zero[] = { "crosshair", "netgraph", "timegraph", "debuggraph", "cl_stats", "log_stats",
		"r_metalfx" };
	cvar_t **const stubs[] = { &cl_paused, &cl_showfps, &cl_showspeed, &cl_timedemo, &cl_predict };
	size_t i;

	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	memset(&hold, 0, sizeof(hold));
	Q_strlcpy(vid_loaded_renderer, renderer, sizeof(vid_loaded_renderer));
	SCR_Init();
	V_Init();

	for (i = 0; i < ARRLEN(zero); i++)
	{
		Cvar_Get(zero[i], "0", 0);
		Cvar_Set(zero[i], "0");
	}

	for (i = 0; i < ARRLEN(stubs); i++)
	{
		Cvar_Set((*stubs[i])->name, "0");
		(*stubs[i])->value = 0;    /* another test may have set the number alone */
	}

	Cvar_Get("optimize_state", "0", 0);
	Cvar_ForceSet("optimize_state", "0");
	Cvar_Set("viewsize", "100");
	Cvar_Set(horplus->name, "0");
	horplus->value = 0;
	log_stats = Cvar_Get("log_stats", "0", 0);
	cl_add_entities = cl_add_particles = cl_add_lights = cl_add_blend = Cvar_Get("t_menu_hold_add", "1", 0);
	CL_AllocEntity(0);
	con.initialized = true;
	viddef.width = 640;
	viddef.height = 480;
	cls.realtime = 100000;
	cls.state = ca_active;
	cl.refresh_prepped = true;
	cl.frame.valid = true;
	cl.frame.playerstate.fov = 90;
	have = false;
	drawing = 1;
	several = gpu = cost = resets = 0;
	T_EQ_INT(frames(20, 16), 20);
	T_EQ_INT(marks & RDF_MENU_MARKS, 0);
}

static void
open_menu(qboolean paused)
{
	cls.key_dest = key_menu;
	cls.input_time = cls.realtime;
	Cvar_Set(cl_paused->name, paused ? "1" : "0");
}

static void
key(void)
{
	cls.input_time = cls.realtime;
}

/* in a process of its own, which keeps the stand-ins from the rest of the suite; what it says is said on */
static void
run(void (*test)(void *))
{
	static char out[8192];

	if (t_expect_exit(test, NULL, out, sizeof(out)) != 0)
	{
		t_fail(__FILE__, __LINE__, "%s", out);
	}
}

static void
still(void *arg)
{
	int i;

	for (i = 0; i < 4; i++)
	{
		start("metal");
		several = i & 1;                /* ray traced, or not */
		open_menu((i & 2) == 0);        /* a single player game, or one that goes on */
		T_EQ_INT(frames(1000, 16), 1);
		T_CHECK(seen.w == 640 && seen.org == kept.org);
	}
}

TEST(menu_view_is_drawn_once)
{
	run(still);
}

static void
setting(void *arg)
{
	int i, n;

	start("metal");
	open_menu(true);
	frames(100, 16);

	/* one that alters the picture: one scene, or as many as a scaler needs */
	Cvar_Set("r_metalfx", "2");
	T_EQ_INT(frames(300, 16), 1);
	several = 1;
	Cvar_Set("r_metalfx", "0");
	T_EQ_INT(frames(300, 16), RM_HOLD_SETTLE);
	T_EQ_INT(resets, 2);

	/* one that does not, and what the renderer writes itself */
	Cvar_Get("s_volume", "0.5", 0);
	Cvar_Get("metal_view_size", "", 0);
	frames(300, 16);
	i = scenes;
	Cvar_Set("s_volume", "0.7");
	Cvar_Set("metal_view_size", "1x1 2x2");
	frames(300, 16);
	T_EQ_INT(scenes - i, 0);

	/* a slider that moves: nothing until it rests, then the last value alone */
	for (i = 0, n = 0; i < 200; i++)
	{
		key();
		Cvar_SetValue("r_metalfx", 3 + i);
		n += frames(1, 16);
		n += (seen.w != 640) * 1000;
	}

	T_EQ_INT(n, 0);

	T_EQ_INT(frames(300, 16), RM_HOLD_SETTLE);

	/* a key while the picture settles: no scene until the player rests again, and it goes on where it was */
	Cvar_SetValue("r_metalfx", 1);
	i = frames(10, 16);
	T_CHECK(i > 0 && i < RM_HOLD_SETTLE);
	key();
	T_EQ_INT(frames(8, 16), 0);
	T_EQ_INT(i + frames(300, 16), RM_HOLD_SETTLE);

	/* scenes that take long are never two at a time */
	cost = 25;
	Cvar_SetValue("r_metalfx", 2);
	T_EQ_INT(frames(1, 16), 1);
	T_EQ_INT(frames(24, 16), 0);
	T_EQ_INT(frames(25, 16), 1);
}

TEST(menu_view_follows_a_setting)
{
	run(setting);
}

/* TASK381: the cvars in which the renderer reports are declared once (cvar_reports.h), and what a server's line may do
   and what the view behind a menu does both follow from it. This says what the engine has to do with each of them, by
   doing it: a row that is left out there, or answers otherwise, is red */
static void
reports(void *arg)
{
	static const struct { const char *name; qboolean refused; int scenes; } want[] = {
		{ "r_metalfx_modes", true, 1 }, { "r_rt_available", true, 1 }, { "r_gpu", true, 1 }, { "r_hdr_headroom", true, 1 },
		{ "r_rt_sun_sky", false, 1 },
		{ "metal_view_size", false, 0 }, { "metal_presented", false, 0 }, { "metal_gpu_busy", false, 0 }, { "metal_rt_cost", false, 0 },
	};

	start("metal");
	open_menu(true);

	for (int i = 0; i < (int)ARRLEN(want); i++)
	{
		const char *const name = want[i].name;
		int n;

		Cvar_Get(name, "", 0);
		frames(100, 16);
		Cvar_SetByRenderer(name, "12345");

		if ((n = frames(100, 16)) != want[i].scenes)
		{
			t_fail(__FILE__, __LINE__, "%s: the renderer reported in it, and the view behind the menu was drawn %d times, not %d",
				name, n, want[i].scenes);
		}

		Cbuf_AddServerText(va("set %s 7\n", name));
		Cbuf_Execute();

		if (!strcmp(Cvar_VariableString(name), "12345") != want[i].refused)
		{
			t_fail(__FILE__, __LINE__, "%s: a server's line wrote it: %s", name, Cvar_VariableString(name));
		}
	}

	T_EQ_INT(ARRLEN(want), ARRLEN(cvar_reports));	/* a new report says here what it does */
}

TEST(menu_view_and_what_the_renderer_reports)
{
	run(reports);
}

/* TASK382: the settings that Metal took over from the OpenGL 3.2 renderer. The ripple under water moves with the
   view's time: that stands still with the view, so the picture settles in a game that goes on, too */
static int
frames_of_a_server(int n)
{
	int drawn = 0;

	while (n-- > 0)
	{
		cl.frame.servertime = cl.time + 16;	/* its clock, which the view's follows */
		drawn += frames(1, 16);
	}

	return drawn;
}

static void
taken_over(void *arg)
{
	static const char *const names[] = { "r_pixel_dlights", "r_particle_fade", "r_water_ripple", "r_2d_brightness",
		"gl1_waterwarp", "gl3_colorlight" };

	for (int i = 0; i < 2 * (int)ARRLEN(names); i++)
	{
		const char *name = names[i / 2];

		Cvar_Get(name, "1", 0);
		Cvar_Set(name, "1");
		start("metal");
		several = i & 1;
		open_menu(false);
		frames_of_a_server(100);
		times = 0;
		Cvar_Set(name, "0");
		T_EQ_INT(frames_of_a_server(1000), several ? RM_HOLD_SETTLE : 1);
		T_EQ_INT(times, 1);	/* one new moment, however many scenes it takes */
	}
}

TEST(menu_view_follows_the_settings_taken_over)
{
	run(taken_over);
}

static void
events(void *arg)
{
	int n;

	start("metal");
	open_menu(true);
	frames(100, 16);

	/* another size, a turn: right with its first frame, whatever waits */
	viddef.width = 480;
	viddef.height = 640;
	key();
	T_EQ_INT(frames(1, 16), 1);
	T_CHECK(seen.w == 480 && seen.h == 640);
	T_EQ_INT(frames(100, 16), 0);

	/* the background */
	SCR_SetSuspended(true);
	T_EQ_INT(frames(10, 16), 0);
	SCR_SetSuspended(false);
	T_EQ_INT(frames(100, 16), 1);

	/* the renderer starts again, or a level loads: its copy is gone, and the models are others */
	cl.refresh_prepped = false;
	cls.state = ca_connected;
	have = false;
	frames(2, 16);
	T_EQ_INT(seen.w, 0);
	cls.state = ca_active;
	cl.refresh_prepped = true;
	cl.force_refdef = true;
	cl.frame.playerstate.pmove.origin[0] = 4000;
	T_EQ_INT(frames(1, 16), 1);
	T_EQ_INT((int)seen.org, 501);   /* 4000 and one step of 8, in eighths */
	T_EQ_INT(frames(100, 16), 0);

	/* the game ends: nothing of it is left behind the menu */
	cls.state = ca_disconnected;
	frames(1, 16);
	T_EQ_INT(seen.w, 0);
	T_CHECK(!have);

	/* the menu closes: live again */
	cls.state = ca_active;
	n = frames(1, 16);
	T_EQ_INT(n, 1);
	cls.key_dest = key_game;
	Cvar_Set(cl_paused->name, "0");
	T_EQ_INT(frames(10, 16), 10);
}

TEST(menu_view_after_what_happens_to_the_window_and_the_game)
{
	run(events);
}

/* TASK390: the pages of Video write a preset's settings at once, and the picture beside them follows with one scene, or with
   as many as a scaler needs; a server's line does the same, and nothing else does */
static void
preset(void *arg)
{
	static const char *const rows[] = { "r_presentation", "r_metalfx", "r_metalfx_scale", "r_rt_denoiser", "r_anisotropic",
		"r_md5", "r_retexturing", "r_hdr", "r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_gun", "vid_preset_saved" };

	for (int i = 0; i < 4; i++)
	{
		for (int k = 0; k < (int)ARRLEN(rows); k++)
		{
			Cvar_Get(rows[k], "0", 0);
			Cvar_Set(rows[k], "0");
		}
		start("metal");
		stub_preview_shown = true;
		several = i & 1;
		open_menu((i & 2) == 0);
		T_EQ_INT(frames(500, 16), 1);
		key();
		for (int k = 0; k < (int)ARRLEN(rows); k++)
		{
			Cvar_Set(rows[k], "1");
		}
		T_EQ_INT(frames(9, 16), 0);	/* not under the player's hand */
		T_EQ_INT(frames(1000, 16), several ? RM_HOLD_SETTLE : 1);
		T_EQ_INT(frames(1000, 16), 0);
	}
	stub_preview_shown = false;

	/* the word "pause" stands over a paused game, and not over the picture beside a page */
	start("metal");
	Cvar_Set("scr_showpause", "1");
	open_menu(true);
	stub_calls.pics = 0;
	frames(10, 16);
	T_EQ_INT(stub_calls.pics, 10);
	stub_preview_shown = true;
	frames(10, 16);
	T_EQ_INT(stub_calls.pics, 10);

	/* nor the status bar, or the help computer, which the panel and the line under the picture would cut in half */
	for (int i = 0; i < 2; i++)
	{
		start("metal");
		Q_strlcpy(cl.configstrings[CS_STATUSBAR], "xv 0 yb -24 picn i_health", sizeof(cl.configstrings[0]));
		Q_strlcpy(cl.layout, "xv 32 yv 8 picn help", sizeof(cl.layout));
		cl.frame.playerstate.stats[STAT_LAYOUTS] = 1;
		Cvar_Set("scr_showpause", "0");
		open_menu(true);
		stub_preview_shown = i;
		stub_calls.pics = 0;
		frames(10, 16);
		T_EQ_INT(stub_calls.pics, i ? 0 : 20);
	}
	stub_preview_shown = false;
}

TEST(menu_view_follows_a_preset_once)
{
	run(preset);
}

/* another level, and a lost connection, while a page is open: no view is handed over from the moment that the old level is
   gone, whatever setting changes, and the first one after it has the entities of the new one */
static void
another_level(void *arg)
{
	start("metal");
	r_entities[0].frame = 1;
	open_menu(false);
	frames(100, 16);
	T_CHECK(v_still.on);

	for (int i = 0; i < 2; i++)
	{
		int before;

		/* CL_ClearState, by a server's "reconnect" or by CL_Disconnect */
		memset(&cl, 0, sizeof(cl));
		cls.state = i ? ca_disconnected : ca_connected;
		before = views;
		Cvar_Set("r_metalfx", i ? "2" : "1");
		frames(50, 16);
		T_EQ_INT(views, before);
		T_CHECK(!seen.w && !have);

		cls.state = ca_active;
		cl.frame.valid = true;
		cl.frame.playerstate.fov = 90;
		cl.frame.playerstate.pmove.origin[0] = 8000 * (i + 1);
		frames(20, 16);	/* its models still load */
		T_EQ_INT(views, before);
		cl.refresh_prepped = cl.force_refdef = true;
		T_EQ_INT(frames(1, 16), 1);
		T_CHECK(seen.org >= 1000 * (i + 1) && seen.org < 1000 * (i + 1) + 50);
		T_CHECK(newest != 1);
		T_EQ_INT(frames(100, 16), 0);
	}
}

TEST(menu_view_of_another_level)
{
	run(another_level);
}

static void
network(void *arg)
{
	float org;
	int added;

	start("metal");
	several = 1;
	open_menu(false);
	frames(1, 16);
	org = seen.org;
	added = cl.refdef.vieworg[0];
	T_EQ_INT(frames(200, 16), 0);
	T_CHECK(seen.org == org);
	/* the game goes on: what the sound is heard from moves */
	T_CHECK(cl.refdef.vieworg[0] > added + 150);

	/* a setting shows the world as it is now, and it stands still while the picture settles */
	Cvar_Set("r_metalfx", "1");
	frames(1, 16);
	T_CHECK(seen.org > org + 150);
	org = seen.org;
	T_EQ_INT(frames(200, 16), RM_HOLD_SETTLE - 1);
	T_CHECK(seen.org == org);

	/* and out: the live view with the next frame, its histories new */
	resets = 0;
	cls.key_dest = key_game;
	T_EQ_INT(frames(1, 16), 1);
	T_EQ_INT(resets, 1);
	T_CHECK(seen.org == cl.refdef.vieworg[0] && seen.org > org);
	T_EQ_INT(frames(50, 16), 50);
	T_EQ_INT(resets, 1);
}

TEST(menu_view_of_a_network_game)
{
	run(network);
}

/* the field of view of the kept view and of the game's, in thousandths of a degree */
#define FOV_IS_THE_GAMES() \
	T_EQ_INT((int)(v_still.fd.fov_x * 1000), (int)(cl.refdef.fov_x * 1000)); \
	T_EQ_INT((int)(v_still.fd.fov_y * 1000), (int)(cl.refdef.fov_y * 1000))

/* the slider writes fov, and the server's answer (the player's state) is there some frames later */
static void
late_fov(void *arg)
{
	int i, n;

	start("metal");
	Cvar_Get("fov", "90", 0);
	open_menu(false);
	frames(50, 16);
	key();
	Cvar_Set("fov", "110");
	frames(3, 16);
	cl.frame.playerstate.fov = 110;
	n = frames(300, 16);
	T_EQ_INT((int)cl.refdef.fov_x, 110);
	FOV_IS_THE_GAMES();
	T_CHECK(n == 1 || n == 2);      /* the setting's own scene, if the answer comes after it */

	/* later than the scene of the setting: one more, and no more than one */
	Cvar_Set("fov", "100");
	T_EQ_INT(frames(20, 16), 1);
	cl.frame.playerstate.fov = 100;
	T_EQ_INT(frames(300, 16), 1);
	T_EQ_INT((int)v_still.fd.fov_x, 100);

	/* one that moves by itself in each frame, or in each frame of the server, a zoom: no scene until it rests */
	for (i = 0, n = 0; i < 600; i++)
	{
		if ((i < 300) || !(i % 6))
		{
			cl.frame.playerstate.fov = 40 + (i % 50);
		}

		n += frames(1, 16);
	}

	T_EQ_INT(n, 0);
	T_EQ_INT(frames(300, 16), 1);
	FOV_IS_THE_GAMES();
}

TEST(menu_view_follows_a_late_field_of_view)
{
	run(late_fov);
}

/* with horplus the field of view goes by the shape of the view, and the client has it a frame after the shape */
static void
shape(void *arg)
{
	start("metal");
	Cvar_Set(horplus->name, "1");
	horplus->value = 1;
	viddef.width = 1280;
	viddef.height = 591;
	open_menu(false);
	frames(50, 16);
	FOV_IS_THE_GAMES();
	viddef.width = 591;
	viddef.height = 1280;
	T_EQ_INT(frames(1, 16), 1);
	T_EQ_INT(frames(300, 16), 1);
	FOV_IS_THE_GAMES();

	/* the view size of the menu is a shape too */
	Cvar_Set("viewsize", "70");
	T_CHECK(frames(300, 16) <= 2);
	T_CHECK(cl.refdef.width < 591);
	FOV_IS_THE_GAMES();
}

TEST(menu_view_has_the_field_of_view_of_its_shape)
{
	run(shape);
}

/* frames that the renderer skips: no scene, and what they were asked is not forgotten */
static void
skipped(void *arg)
{
	int n;

	/* at the opening: the view goes on from the last frame, histories and all */
	start("metal");
	several = 1;
	open_menu(true);
	drawing = 0;
	T_EQ_INT(frames(3, 16), 0);
	drawing = 1;
	T_EQ_INT(frames(100, 16), 1);
	T_EQ_INT(resets, 0);

	/* at a change */
	Cvar_Set("r_metalfx", "1");
	drawing = 0;
	T_EQ_INT(frames(3, 16), 0);
	T_EQ_INT(resets, 0);
	drawing = 1;
	n = frames(10, 16);
	T_EQ_INT(n, 10);
	T_EQ_INT(resets, 1);

	/* while the picture settles */
	drawing = 0;
	T_EQ_INT(frames(5, 16), 0);
	drawing = 1;
	T_EQ_INT(n + frames(300, 16), RM_HOLD_SETTLE);
	T_EQ_INT(resets, 1);

	/* a skipped frame does not say that the picture is lost */
	drawing = 0;
	have = false;
	frames(1, 16);
	drawing = 1;
	have = true;
	T_EQ_INT(frames(100, 16), 0);

	/* at the close: the histories start again with the first frame that is drawn */
	resets = 0;
	cls.key_dest = key_game;
	Cvar_Set(cl_paused->name, "0");
	drawing = 0;
	frames(3, 16);
	T_EQ_INT(resets, 0);
	drawing = 1;
	T_EQ_INT(frames(1, 16), 1);
	T_EQ_INT(resets, 1);
	T_EQ_INT(frames(10, 16), 10);
	T_EQ_INT(resets, 1);

	/* closed for skipped frames alone, and open again: the histories are still old ones */
	open_menu(true);
	frames(100, 16);
	resets = 0;
	cls.key_dest = key_game;
	drawing = 0;
	frames(3, 16);
	cls.key_dest = key_menu;
	drawing = 1;
	T_EQ_INT(frames(300, 16), RM_HOLD_SETTLE);
	T_EQ_INT(resets, 1);
}

TEST(menu_view_and_frames_that_are_skipped)
{
	run(skipped);
}

/* the GPU did not draw the picture: a new one at once, though it is busy and a key was just there */
static void
lost(void *arg)
{
	start("metal");
	several = 1;
	cost = 25;
	open_menu(true);
	T_EQ_INT(frames(1, 16), 1);
	T_EQ_INT(frames(5, 16), 0);
	T_EQ_INT(resets, 0);
	have = false;
	key();
	T_EQ_INT(frames(1, 16), 1);
	T_EQ_INT(seen.w, 640);
	T_EQ_INT(resets, 1);
	T_EQ_INT(frames(24, 16), 0);
	cost = 0;
	T_EQ_INT(frames(300, 16), RM_HOLD_SETTLE - 1);
	T_EQ_INT(resets, 1);
}

TEST(menu_view_that_the_gpu_lost)
{
	run(lost);
}

static void
exempt(void *arg)
{
	int i;

	for (i = 0; i < 4; i++)
	{
		start((i == 3) ? "mylib" : "metal");
		open_menu(true);
		Cvar_Set(cl_timedemo->name, (i == 0) ? "1" : "0");
		Cvar_ForceSet("optimize_state", (i == 1) ? "3" : "0");
		stub_pins_run = i == 2;
		T_EQ_INT(frames(50, 16), 50);
		T_EQ_INT(marks & RDF_MENU_MARKS, 0);
	}

	/* no server can ask for it: its flags are a byte, and the client gives its own marks alone */
	start("metal");
	cl.frame.playerstate.rdflags = ~RDF_NOWORLDMODEL;
	T_EQ_INT(frames(5, 16), 5);
	T_EQ_INT(marks & RDF_MENU_MARKS, 0);
	T_CHECK((RDF_MENU_MARKS & 0xff) == 0);
}

TEST(menu_view_is_live_for_what_measures_it)
{
	run(exempt);
}

/*
 * FIX463: a map's name from the server that is no "maps/<name>.bsp" ends the
 * connection before the renderer is asked for it. This file runs the
 * client's own CL_PrepRefresh.
 */
static void
bad_map_name(void *arg)
{
	static const char *const bad[] = { "a", "maps/x", "x.bsp", "maps/.bsp", "maps/x.ent" };

	start("metal");

	for (size_t i = 0; i < ARRLEN(bad); i++)
	{
		Q_strlcpy(cl.configstrings[CS_MODELS + 1], bad[i], sizeof(cl.configstrings[0]));
		Q_strlcpy(registered, "none", sizeof(registered));
		cl.refresh_prepped = false;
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

TEST(bad_map_name_never_reaches_the_renderer)
{
	run(bad_map_name);
}
