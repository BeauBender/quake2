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
 * The HUD layout a server sends and the client draws (FIX13,
 * src/client/cl_screen.c):
 *
 * - the "num" and "pic" layout commands take a stat index, and "pic"
 *   takes the stat's value as an image number; both are checked before
 *   they index anything. The layout interpreter is static; the tests
 *   run it through SCR_UpdateScreen with the layout a server sets, the
 *   renderer stubs counting what would be drawn.
 * - DrawHUDStringScaled keeps one line of text in a buffer of its own;
 *   a longer line is drawn in pieces, never past the buffer. DrawHUDString
 *   is its public caller. The address sanitizer reports the overflow.
 *
 * And the scale of the HUD, the console, the menu and the crosshair for a
 * value that is no number (FIX458).
 *
 * The border beside a smaller view, perfdisplay_next and the console's
 * background follow the renderer that runs, not the one vid_renderer names
 * (FIX432).
 *
 * =======================================================================
 */

#include <limits.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "stub_client.h"

#define STAT_LAYOUTS 13
#define PIC_STAT 20
#define PIC_VALUE 7

extern cvar_t *crosshair, *crosshair_scale;

void DrawHUDString(char *string, int x, int y, int centerwidth, int xor);

/* A client that is in the game with a 640x480 screen and a layout. */
static void
show_layout(const char *layout, int statindex, int statvalue)
{
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	memset(&viddef, 0, sizeof(viddef));
	viddef.width = 640;
	viddef.height = 480;
	con.initialized = true;
	cls.state = ca_active;
	cl.refresh_prepped = true;

	/* A centered message an earlier test left behind is still shown. */
	SCR_CenterPrint("");

	cl.frame.playerstate.stats[STAT_LAYOUTS] = 1;
	Q_strlcpy(cl.layout, layout, sizeof(cl.layout));
	strcpy(cl.configstrings[CS_IMAGES + PIC_VALUE], "w_blaster");
	strcpy(cl.configstrings[CS_IMAGES + MAX_IMAGES - 1], "last_image");

	/* What lies right after the stats array names a valid image, so
	   that a read one past the array would draw it. */
	cl.frame.num_entities = PIC_VALUE;

	/* The names past both ends of the image table, so that a read
	   there would draw something. */
	strcpy(cl.configstrings[CS_IMAGES + MAX_IMAGES], "past_the_end");
	strcpy(cl.configstrings[CS_IMAGES - 1], "before_the_start");

	cl.frame.playerstate.stats[1] = 100;       /* health */
	cl.frame.playerstate.stats[3] = 25;        /* ammo */
	cl.frame.playerstate.stats[5] = 50;        /* armor */
	cl.frame.playerstate.stats[11] = 7;        /* flashes */
	cl.frame.playerstate.stats[21] = 40;       /* a configstring number */
	cl.frame.playerstate.stats[22] = SHRT_MAX; /* far past the configstrings */

	if (statindex >= 0 && statindex < MAX_STATS)
	{
		cl.frame.playerstate.stats[statindex] = statvalue;
	}

	memset(&stub_calls, 0, sizeof(stub_calls));
	SCR_UpdateScreen();
}

/* "num" draws a stat; the first and last stat are both fine. */
TEST(hud_num_stat_index_inside_range)
{
	show_layout("num 3 0", 0, 42);
	T_EQ_INT(stub_calls.pics, 2); /* "42" */

	show_layout("num 3 31", MAX_STATS - 1, 7);
	T_EQ_INT(stub_calls.pics, 1);
}

/* One past the last stat, and indexes far outside: nothing is read or drawn. */
TEST(hud_num_stat_index_outside_range)
{
	static const char *layouts[] = {
		"num 3 32",
		"num 3 -1",
		"num 3 100000",
		"num 3 2147483647",
		"num 3 -2147483648",
	};
	size_t i;

	for (i = 0; i < sizeof(layouts) / sizeof(layouts[0]); i++)
	{
		show_layout(layouts[i], -1, 0);
		T_EQ_INT(stub_calls.pics, 0);
	}
}

/* "pic" draws the image a stat names; the stat index and value are checked. */
TEST(hud_pic_inside_range)
{
	show_layout("pic 20", PIC_STAT, PIC_VALUE);
	T_EQ_INT(stub_calls.pics, 1);

	/* The last stat. */
	show_layout("pic 31", MAX_STATS - 1, PIC_VALUE);
	T_EQ_INT(stub_calls.pics, 1);
}

TEST(hud_pic_stat_index_outside_range)
{
	static const char *layouts[] = {
		"pic 32", "pic -1", "pic 100000", "pic 2147483647", "pic -2147483648",
	};
	size_t i;

	for (i = 0; i < sizeof(layouts) / sizeof(layouts[0]); i++)
	{
		show_layout(layouts[i], -1, 0);
		T_EQ_INT(stub_calls.pics, 0);
	}
}

/* An image number just past either end of the table is not looked up. */
TEST(hud_pic_value_outside_range)
{
	static const int values[] = {MAX_IMAGES, -1, MAX_IMAGES + 1, SHRT_MAX, SHRT_MIN};
	size_t i;

	for (i = 0; i < sizeof(values) / sizeof(values[0]); i++)
	{
		show_layout("pic 20", PIC_STAT, values[i]);
		T_EQ_INT(stub_calls.pics, 0);
	}

	/* The last image of the table itself is inside it. */
	show_layout("pic 20", PIC_STAT, MAX_IMAGES - 1);
	T_EQ_INT(stub_calls.pics, 1);
}

/* A string of the given length on one line: every character is drawn. */
static int
chars_drawn_for(size_t len)
{
	char *s = malloc(len + 1);
	int n;

	T_REQUIRE(s != NULL);
	memset(s, 'a', len);
	s[len] = '\0';
	memset(&stub_calls, 0, sizeof(stub_calls));
	DrawHUDString(s, 0, 0, 0, 0);
	n = stub_calls.chars;
	free(s);
	return n;
}

/* Lines up to the buffer size minus its terminator are drawn whole. */
TEST(hud_string_line_inside_buffer)
{
	T_EQ_INT(chars_drawn_for(0), 0);
	T_EQ_INT(chars_drawn_for(1), 1);
	T_EQ_INT(chars_drawn_for(1022), 1022);
	T_EQ_INT(chars_drawn_for(1023), 1023);
}

/* A line one character longer, and much longer, is drawn in pieces. The
   drawing code skips one character at each break (it takes it for the
   newline), which is how it always behaved and not what is tested here:
   the line is cut at the buffer, most of it is drawn, never more than
   there is. */
TEST(hud_string_line_past_buffer)
{
	static const size_t lens[] = {1024, 1025, 2046, 2047, 100000};
	size_t i;

	for (i = 0; i < sizeof(lens) / sizeof(lens[0]); i++)
	{
		int n = chars_drawn_for(lens[i]);

		T_CHECK(n >= 1023);
		T_CHECK((size_t)n <= lens[i]);
		T_CHECK((size_t)n >= lens[i] - lens[i] / 1023 - 1);
	}
}

/* Every layout command with well-formed arguments, and some with arguments
   past the end of a table: nothing is drawn past anything (the sanitizers
   watch) and the well-formed ones draw what they ask for. */
TEST(hud_layout_every_command)
{
	show_layout("xl 4 xr -4 xv 8 yt 4 yb -4 yv 8 "
		"picn net pic 20 num 3 1 hnum anum rnum "
		"client 0 0 0 12 34 56 client 0 0 300 1 2 3 "
		"ctf 0 0 0 5 1500 ctf 0 0 -1 5 7 "
		"stat_string 21 stat_string 32 stat_string 22 "
		"string hello string2 world cstring mid cstring2 mid2 "
		"if 20 string shown endif if 23 string hidden endif if 99 num 3 2 endif "
		"bogus", PIC_STAT, PIC_VALUE);

	/* Pictures: one from its name, one from the stat, the digits of
	   health 100 (num 3), health 100 (hnum), ammo 25 and armor 50 (3 + 3
	   + 2 + 2), and the one client icon; the client, ctf and
	   stat_string commands that name something past a table draw nothing. */
	T_EQ_INT(stub_calls.pics, 1 + 1 + 3 + 3 + 2 + 2 + 1);

	/* Characters: only the centered strings go through the HUD string
	   code, "mid" and "mid2". */
	T_EQ_INT(stub_calls.chars, 3 + 4);
}

/*
 * The app is in the background (TASK148, src/client/cl_screen.c): iOS
 * refuses GPU work then, so SCR_UpdateScreen makes no renderer call at
 * all while the suspended flag is set. Only the iOS input code sets it;
 * nothing in this build does.
 */

/* A client in the game, the renderer counters cleared, one update. */
static void
update_once(void)
{
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	memset(&viddef, 0, sizeof(viddef));
	viddef.width = 640;
	viddef.height = 480;
	con.initialized = true;
	cls.state = ca_active;
	cl.refresh_prepped = true;
	SCR_CenterPrint("");
	memset(&stub_calls, 0, sizeof(stub_calls));
	SCR_UpdateScreen();
}

/* The initial value: not suspended, the screen is drawn. */
TEST(suspend_initial_value_draws)
{
	T_CHECK(!SCR_IsSuspended());
	update_once();
	T_EQ_INT(stub_calls.begins, 1);
	T_EQ_INT(stub_calls.ends, 1);
}

/* Set: no renderer call; cleared: exactly the calls of the default. */
TEST(suspend_set_draws_nothing_cleared_draws_again)
{
	SCR_SetSuspended(true);
	T_CHECK(SCR_IsSuspended());
	update_once();
	T_EQ_INT(stub_calls.begins, 0);
	T_EQ_INT(stub_calls.ends, 0);
	T_EQ_INT(stub_calls.pics, 0);
	T_EQ_INT(stub_calls.chars, 0);

	SCR_SetSuspended(false);
	T_CHECK(!SCR_IsSuspended());
	update_once();
	T_EQ_INT(stub_calls.begins, 1);
	T_EQ_INT(stub_calls.ends, 1);
}

/* Twice in a row draws nothing each time suspended and one frame each time resumed. */
TEST(suspend_twice_draws_each_time)
{
	int i;

	update_once();
	for (i = 0; i < 2; i++)
	{
		/* what a menu page showed before that is not on the screen now (FIX523) */
		stub_covered = 0;
		SCR_SetSuspended(true);
		T_CHECK(stub_covered > 0);
		update_once();
		T_EQ_INT(stub_calls.begins, 0);
		SCR_SetSuspended(false);
		update_once();
		T_EQ_INT(stub_calls.begins, 1);
		T_EQ_INT(stub_calls.ends, 1);
	}

	T_CHECK(!SCR_IsSuspended());
}

/* "timerefresh", which a server may say, shows pictures without the menu: it says that (FIX523). */
TEST(timerefresh_takes_the_menu_from_the_screen)
{
	for (int active = 0; active < 2; active++)
	{
		update_once();
		cls.state = active ? ca_active : ca_connected;
		stub_covered = 0;
		memset(&stub_calls, 0, sizeof(stub_calls));
		Cmd_ExecuteString("timerefresh");
		T_EQ_INT(stub_calls.ends, active ? 128 : 0);
		T_EQ_INT(stub_covered, active);
	}
}

/* CL_Frame's renderer work: suspended asks for neither the video check nor the preparation. */
TEST(suspend_skips_gpu_work)
{
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	cls.state = ca_active;
	cl.refresh_prepped = false;

	/* not suspended: both, as before */
	T_CHECK(SCR_VidCheckDue());
	T_CHECK(SCR_PrepRefreshDue());

	/* suspended: neither */
	SCR_SetSuspended(true);
	T_CHECK(!SCR_VidCheckDue());
	T_CHECK(!SCR_PrepRefreshDue());

	/* back: both again; the preparation still follows its old condition */
	SCR_SetSuspended(false);
	T_CHECK(SCR_VidCheckDue());
	T_CHECK(SCR_PrepRefreshDue());
	cl.refresh_prepped = true;
	T_CHECK(!SCR_PrepRefreshDue());
	cl.refresh_prepped = false;
	cls.state = ca_connected;
	T_CHECK(!SCR_PrepRefreshDue());
}

/* Any non-zero argument sets it, and it is a plain flag. */
TEST(suspend_flag_is_boolean)
{
	SCR_SetSuspended(2);
	T_EQ_INT(SCR_IsSuspended(), 1);
	SCR_SetSuspended(0);
	T_EQ_INT(SCR_IsSuspended(), 0);
}

/* TASK334: perfdisplay_next steps cl_showfps and metal_hud through the performance display's values */
extern cvar_t *cl_showfps;   /* stub_client_full.c's */

static void
perf_step(float want_fps, float want_hud)
{
	Cmd_ExecuteString("perfdisplay_next");
	T_EQ_FLT(cl_showfps->value, want_fps);
	T_EQ_FLT(Cvar_VariableValue("metal_hud"), want_hud);
}

TEST(perfdisplay_next_cycles)
{
	stub_client_cvars();
	Cvar_Set("vid_renderer", "metal");
	Cvar_SetValue(cl_showfps->name, 0);
	Cvar_Set("metal_hud", "0");

	perf_step(1, 0);
	perf_step(3, 0);
	perf_step(0, 1);
	perf_step(0, 0);

	/* off ref_metal the HUD is skipped, and a HUD set there steps to off */
	Cvar_Set("vid_renderer", "soft");
	Cvar_SetValue(cl_showfps->name, 2);
	perf_step(0, 0);
	Cvar_Set("metal_hud", "1");
	Cvar_SetValue(cl_showfps->name, 3);
	perf_step(0, 0);
}

/*
 * FIX458: the scale of the menu, the HUD, the console and the crosshair, as a
 * config or a server's line sets it. SCR_ClampScale holds each number, but no
 * comparison holds a NaN, and the first three cast the scale to an int. The
 * crosshair's is the console's, as it is drawn.
 */
static void
t_scales(const char *value, float hud, float con_s, float menu)
{
	Cvar_Set("r_hudscale", (char *)value);
	Cvar_Set("r_consolescale", (char *)value);
	Cvar_Set("r_menuscale", (char *)value);
	T_EQ_FLT(SCR_GetHUDScale(), hud);
	T_EQ_FLT(SCR_GetConsoleScale(), con_s);
	T_EQ_FLT(SCR_GetMenuScale(), menu);

	Cvar_Set(crosshair_scale->name, (char *)value);
	Cvar_Set(crosshair->name, "1");
	stub_calls.col_scale = -1;
	SCR_DrawCrosshair();
	T_EQ_FLT(stub_calls.col_scale, con_s);
	Cvar_Set(crosshair->name, "0");
}

/* no number, or infinite: the smallest scale, where -1 gives 2 and the largest is 4 */
TEST(scale_not_finite_is_the_smallest)
{
	static const char *values[] = {"nan", "-nan", "inf", "-inf"};
	size_t i;

	stub_client_cvars();
	viddef.width = 1280;
	viddef.height = 960;

	for (i = 0; i < sizeof(values) / sizeof(values[0]); i++)
	{
		t_scales(values[i], 1, 1, 1);
	}

	t_scales("-1", 2, 2, 2);
	memset(&viddef, 0, sizeof(viddef));
}

/* each finite scale is what it was before FIX458, whose code gave these numbers; HUD 0 hides it */
TEST(scale_finite_is_unchanged)
{
	stub_client_cvars();
	viddef.width = 1280;
	viddef.height = 960;
	t_scales("-0.5", 2, 2, 2);
	t_scales("0", 0, 1, 1);
	t_scales("0.5", 1, 1, 1);
	t_scales("1", 1, 1, 1);
	t_scales("2.75", 2.75f, 2.75f, 2.75f);
	t_scales("1000", 4, 4, 4);
	t_scales("1e30", 4, 4, 4);

	/* smaller than 320x240, where the bounds are below 1 */
	viddef.width = 200;
	viddef.height = 100;
	t_scales("0", 0, 1, 1);
	t_scales("2.75", 1, 1, 1);
	t_scales("-1", 1, 1, 1);
	memset(&viddef, 0, sizeof(viddef));
}

/*
 * FIX432: the renderer that runs decides, not vid_renderer, which may name
 * another one: a static build keeps an archived name, and any build has it
 * between a change of vid_renderer and the vid_restart.
 */
static void
run_renderer(const char *running, const char *wanted)
{
	stub_client_cvars();
	Cvar_Set(vid_renderer->name, wanted);   /* the pointer; the stubs give it another name */
	Cvar_Set("vid_renderer", wanted);
	Q_strlcpy(vid_loaded_renderer, running, sizeof(vid_loaded_renderer));
}

/* before one is loaded, the one vid_renderer names */
TEST(running_renderer_is_the_loaded_one)
{
	run_renderer("metal", "vk");
	T_EQ_STR(VID_RunningRenderer(), "metal");
	run_renderer("metal", "mylib");
	T_EQ_STR(VID_RunningRenderer(), "metal");
	run_renderer("", "mylib");
	T_EQ_STR(VID_RunningRenderer(), "mylib");
	run_renderer("", "0");
}

#define BORDER_FRAMES 4

/* The whole screen is touched once, then BORDER_FRAMES frames with the view at half size; what each tiles. */
static void
border_frames(const char *running, const char *wanted, stub_calls_t frames[BORDER_FRAMES])
{
	int i;

	/* first, three frames of the software renderer forget what an earlier test touched */
	run_renderer("soft", "soft");
	Cvar_Set("viewsize", "50");

	for (i = 0; i < 3; i++)
	{
		update_once();
	}

	run_renderer(running, wanted);
	SCR_DirtyScreen();

	for (i = 0; i < BORDER_FRAMES; i++)
	{
		update_once();
		frames[i] = stub_calls;
	}

	Cvar_Set("viewsize", "100");
	run_renderer("", "0");
}

static void
border_same(const char *running, const char *wanted)
{
	stub_calls_t want[BORDER_FRAMES], got[BORDER_FRAMES];
	int i;

	border_frames(running, running, want);
	border_frames(running, wanted, got);

	for (i = 0; i < BORDER_FRAMES; i++)
	{
		if (got[i].tiles != want[i].tiles ||
			memcmp(got[i].tile, want[i].tile, sizeof(want[i].tile)) != 0)
		{
			t_fail(__FILE__, __LINE__, "%s runs, vid_renderer %s: frame %d has another border than with vid_renderer %s (%d pieces, %d)",
				running, wanted, i, running, got[i].tiles, want[i].tiles);
		}
	}
}

TEST(border_follows_the_renderer_that_runs)
{
	border_same("metal", "soft");
	border_same("mylib", "soft");
	border_same("mylib2", "soft");
	border_same("metal", "vk");
	border_same("soft", "metal");
	border_same("soft", "mylib");
}

/* What each kind of renderer gets, as before: soft only the part touched in the last three frames, the others all of it. */
TEST(border_of_each_renderer)
{
	static const int whole[4][4] = {
		{ 160, 0, 320, 120 }, { 160, 360, 320, 480 }, { 0, 0, 160, 480 }, { 480, 0, 640, 480 }
	};
	static const int touched[4][4] = {
		{ 0, 0, 640, 120 }, { 0, 360, 640, 120 }, { 0, 120, 160, 240 }, { 480, 120, 160, 240 }
	};
	static const char *const soft[2] = { "soft", "SOFT" }; /* the letter case does not matter */
	stub_calls_t frames[BORDER_FRAMES];
	int i, k;

	border_frames("metal", "metal", frames);

	for (i = 0; i < BORDER_FRAMES; i++)
	{
		T_EQ_INT(frames[i].tiles, 4);
		T_CHECK(memcmp(frames[i].tile, whole, sizeof(whole)) == 0);
	}

	for (k = 0; k < 2; k++)
	{
		border_frames(soft[k], soft[k], frames);

		for (i = 0; i < 3; i++)
		{
			T_EQ_INT(frames[i].tiles, 4);
			T_CHECK(memcmp(frames[i].tile, touched, sizeof(touched)) == 0);
		}

		T_EQ_INT(frames[3].tiles, 0);
	}
}

/* The Metal HUD can be reached while ref_metal runs, and only then. */
TEST(perfdisplay_next_follows_the_renderer_that_runs)
{
	run_renderer("metal", "soft");
	Cvar_SetValue(cl_showfps->name, 3);
	Cvar_Set("metal_hud", "0");
	perf_step(0, 1);
	perf_step(0, 0);

	run_renderer("mylib", "soft");
	Cvar_SetValue(cl_showfps->name, 3);
	perf_step(0, 0);

	run_renderer("", "0");
}

void cmds_Con_DrawConsole(float frac); /* the real one (stub_client_cmds.c) */
extern cvar_t *con_backaspect;

/* The width of the background of a full console on a 300x600 window, with con_backaspect 1. */
static int
console_width(const char *running, const char *wanted)
{
	static cvar_t aspect;
	cvar_t *const saved = con_backaspect;

	update_once();
	run_renderer(running, wanted);
	viddef.width = 300;
	viddef.height = 600;
	aspect.value = 1;
	con_backaspect = &aspect;
	cmds_Con_DrawConsole(1);
	con_backaspect = saved;
	run_renderer("", "0");
	return stub_calls.stretch[2];
}

/* 4:3 and cropped, but stretched to the window while the software renderer runs, which cannot crop */
TEST(console_background_follows_the_renderer_that_runs)
{
	T_EQ_INT(console_width("metal", "soft"), 800);
	T_EQ_INT(console_width("mylib", "soft"), 800);
	T_EQ_INT(console_width("soft", "metal"), 300);
	T_EQ_INT(console_width("", "soft"), 300);
}
