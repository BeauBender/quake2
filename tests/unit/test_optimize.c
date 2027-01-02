/*
 * "optimize speed" (TASK374, src/client/menu/optimize.c), the row "measure
 * speed", on the real cvar, command and preset code, with the demo playback
 * replaced: one play in a known look, whose cvars are lent, so nothing of
 * the player's changes and config.cfg keeps what is theirs; each way to end
 * it puts all of it back; no line of a server's runs the command.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>

#include "test.h"
#include <glob.h>

#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/vidrules.h"
#include "../../src/client/menu/header/optimize.h"
/* both headers name a client_state_t, of which this file uses neither */
#define client_state_t sv_client_state_t
#include "../../src/server/header/server.h"
#undef client_state_t
#include "stub_client.h"

extern char vid_loaded_renderer[32];	/* vid.c's, a stub here: "" is none loaded */

extern int cl_serverdata_count;   /* cl_parse.c: each Play parses the demo's serverdata, so it counts up even when the
                                     demo's own cl.servercount equals the old game's (the attract loop's demo1.dm2) */

static cvar_t *kept_vars;
static int plays;
static char played[64];
static int demo_exists = 1;
static int drop_in_play;       /* Play ends the old game first, as SV_InitGame's CL_Drop does */
static long long now_us = 1000000;
static int err_in_play;        /* Play raises an error, as SV_Map's ERR_DROP does */
static int frame_in_play;      /* Play draws one frame of the old game first, as SV_Map's loading plaque does */
static jmp_buf err_jump;
static int shows;

static void
Show(void)
{
	shows++;
}

static void
Play(const char *demo)
{
	plays++;
	if (frame_in_play)
	{
		now_us += 30000;
		Optimize_FrameAt(now_us);
	}
	snprintf(played, sizeof(played), "%s", demo);
	if (err_in_play)
	{
		Cbuf_ResetSource();   /* as Com_Error: the error ends the line that runs */
		longjmp(err_jump, 1);
	}
	if (drop_in_play)
	{
		Optimize_DemoEnd();
	}
	cl_serverdata_count++;
}

static long long
Clock(void)
{
	return now_us;
}

static int
Exists(const char *demo)
{
	(void)demo;
	return demo_exists;
}

/* a fresh table with every tuning row and the capabilities of a Mac with ray tracing and every scaler */
static void
Fresh(void)
{
	if (!kept_vars)
	{
		kept_vars = cvar_vars ? cvar_vars : (cvar_t *)-1;
	}
	cvar_vars = NULL;
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		const char *def;
		const char *cv = VidRules_PresetCvar(i, &def);

		Cvar_Get(cv, def, CVAR_ARCHIVE);
	}
	Cvar_Get("r_rt_ab", "", 0);
	Cvar_Set("r_rt_ab", "");
	Cvar_Get("vid_renderer", "metal", 0);
	Cvar_Get("r_rt_available", "1", 0);
	Cvar_Get("r_metalfx_modes", "15", 0);
	Cvar_Get("timedemo", "0", 0);
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_metalfx_scale", "0.75");
	RTPreset_SetDir(t_tmpdir());
	Optimize_SetHooks(Play, Exists);
	Optimize_SetClock(Clock);
	Optimize_Init();   /* the cvars at their defaults on the fresh table; the command once */
	plays = 0;
	demo_exists = 1;
	drop_in_play = 0;
	err_in_play = 0;
	frame_in_play = 0;
}

static void
Restore(void)
{
	const rtpreset_state_t a = { 0 };

	/* the tests after this file start with nothing measured and on A */
	Optimize_StopSpeed();
	RTPreset_SetState(&a);
	Optimize_SetHooks(NULL, NULL);
	Optimize_SetClock(NULL);
	RTPreset_SetDir(NULL);
	if (kept_vars)
	{
		cvar_vars = (kept_vars == (cvar_t *)-1) ? NULL : kept_vars;
		kept_vars = NULL;
	}
}

#define OPT_REQUIRE(COND) \
	do { if (!(COND)) { Restore(); T_REQUIRE(COND); } } while (0)

static void
Server(const char *line)
{
	t_console_reset();
	Cbuf_AddServerText(line);
	Cbuf_Execute();
}

static void
Player(const char *line)
{
	Cbuf_AddText(line);
	Cbuf_Execute();
}

/* TASK374: optimize speed: one short play in a known look, by the renderer's reading of the GPU's time */
#define SPEED_GPU "9 Apple A19"

static const char *const speed_cvars[] = { "r_presentation", "r_metalfx", "r_metalfx_scale", "r_rt_denoiser", "r_anisotropic",
	"r_md5", "r_retexturing", "r_hdr", "r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_ao_rays", "r_rt_ao_scale",
	"r_vsync", "viewsize", "timedemo", "nextserver", "nextdemo", "r_rt_ab", "r_gpu", VIDGFX_SPEED_CVAR };
#define SPEED_NCV ((int)(sizeof(speed_cvars) / sizeof(speed_cvars[0])))

static char speed_before[SPEED_NCV][1024];
static unsigned long speed_frames;
static double speed_ms;
static int speed_restarts, speed_drops, speed_width, speed_height;

static void SpeedRestart(void) { speed_restarts++; }
static void SpeedDrop(void) { speed_drops++; cls.state = ca_disconnected; }
/* "precache" draws while a level loads, and the renderer reports in it */
static void
SpeedDraws(void)
{
	Cvar_SetByRenderer("metal_presented", "1");
	Cvar_SetByRenderer("metal_gpu_busy", "1 0.5");
	Cvar_SetValueByRenderer("r_metalfx", 1);
}

/* a device with settings of the player's own; state and attract: what is behind the page */
static void
SpeedFresh(const char *presentation, connstate_t state, qboolean attract)
{
	Fresh();
	Cvar_Get("r_presentation", "0", CVAR_ARCHIVE);
	Cvar_Set("r_presentation", presentation);
	Cvar_FindVar("r_presentation")->modified = false;
	Cvar_Get("r_rt_denoiser", "2", CVAR_ARCHIVE);
	Cvar_Get("r_anisotropic", "4", CVAR_ARCHIVE);
	Cvar_Get("r_md5", "0", CVAR_ARCHIVE);
	Cvar_Get("r_retexturing", "0", CVAR_ARCHIVE);
	Cvar_Get("r_hdr", "0", CVAR_ARCHIVE);
	Cvar_Set("r_hdr", "1");
	Cvar_Get("r_vsync", "1", CVAR_ARCHIVE);
	Cvar_Get("viewsize", "70", CVAR_ARCHIVE);
	Cvar_Get("nextserver", "", 0);
	Cvar_Get("nextdemo", "", 0);
	Cvar_Get("metal_gpu_busy", "", 0);
	Cvar_Get("r_gpu", SPEED_GPU, 0);
	Cvar_Get(VIDGFX_SPEED_CVAR, "", CVAR_ARCHIVE);
	Cvar_Set("r_rt_ao_rays", "1");
	speed_width = viddef.width;
	speed_height = viddef.height;
	viddef.width = 2622;
	viddef.height = 1206;
	cls.state = state;
	cl.attractloop = attract;
	Com_SetServerState(ss_demo);
	speed_frames = 0;
	speed_ms = 0;
	speed_restarts = speed_drops = shows = 0;
	Cmd_AddCommand("vid_restart", SpeedRestart);
	Cmd_RemoveCommand("disconnect");   /* the engine's, where a test before this one added it */
	Cmd_AddCommand("disconnect", SpeedDrop);
	Optimize_SetSpeedShow(Show);
	for (int i = 0; i < SPEED_NCV; i++)
	{
		snprintf(speed_before[i], sizeof(speed_before[i]), "%s", Cvar_VariableString(speed_cvars[i]));
	}
}

static void
SpeedRestore(void)
{
	Cbuf_Execute();
	Optimize_SetSpeedShow(NULL);
	Cvar_Set("r_hdr", "0");
	Cmd_RemoveCommand("vid_restart");
	Cmd_RemoveCommand("disconnect");
	viddef.width = speed_width;
	viddef.height = speed_height;
	cls.state = ca_disconnected;
	Com_SetServerState(ss_dead);
	cl.attractloop = false;
	Restore();
}

/* n client frames of step_us, each one of the GPU's of ms */
static void
SpeedFrames(int n, int step_us, double ms)
{
	for (int i = 0; i < n && Optimize_Running(); i++)
	{
		now_us += step_us;
		Optimize_TickAt(now_us);
		if (Optimize_Running())
		{
			Cvar_Set("metal_gpu_busy", va("%lu %.3f", speed_frames, speed_ms));
			Optimize_FrameAt(now_us);
			speed_frames++;
			speed_ms += ms;
		}
	}
}

/* every cvar as before, but for the result */
static void
SpeedUnchanged(void)
{
	for (int i = 0; i < SPEED_NCV - 1; i++)
	{
		T_EQ_STR(Cvar_VariableString(speed_cvars[i]), speed_before[i]);
	}
	T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
}

TEST(optimize_speed_measures_the_known_look)
{
	const double expected = VidRules_GfxTime(VIDGFX_SPEED_LOOK, "11 Apple M6", 1, 2622, 1206, 0);
	double speed;

	/* over the demo loop: no game ends and no restart, and the loop goes on after it */
	SpeedFresh("0", ca_active, true);
	Cvar_Set("nextserver", "d2");
	snprintf(speed_before[17], sizeof(speed_before[17]), "d2");
	T_EQ_INT(Optimize_EndsGame(), 0);
	Optimize_SpeedFromMenu();
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running() && plays == 1);
	T_EQ_STR(Cvar_VariableString("nextdemo"), "d2");
	Cvar_Set("nextdemo", "");   /* SV_Map takes it */
	T_EQ_STR(Cvar_VariableString("optimize_state"), "3");
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
	/* the look, whatever the player has */
	T_EQ_STR(Cvar_VariableString("r_metalfx"), "2");
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.5");
	T_EQ_STR(Cvar_VariableString("r_rt_denoiser"), "1");
	T_EQ_STR(Cvar_VariableString("r_rt_shadows"), "1");
	T_EQ_STR(Cvar_VariableString("r_rt_sun"), "1");
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");
	T_EQ_STR(Cvar_VariableString("r_rt_water"), "1");
	T_EQ_STR(Cvar_VariableString("r_rt_ao_rays"), "2");
	T_EQ_STR(Cvar_VariableString("r_hdr"), "0");   /* the times that it is compared with are without (FIX534) */
	T_EQ_STR(Cvar_VariableString("r_vsync"), "0");
	T_EQ_STR(Cvar_VariableString("viewsize"), "100");
	T_EQ_STR(Cvar_VariableString("r_presentation"), "0");
	T_EQ_STR(Cvar_VariableString("r_md5"), "0");

	/* the warm-up's frames cost ten times as much and do not count; the frames come slower than the GPU draws them */
	SpeedFrames(59, 16667, 40 * expected);
	SpeedFrames(1000, 16667, 4 * expected);
	T_EQ_INT(Optimize_Running(), 0);
	speed = VidRules_GfxSpeedKept(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_GPU);
	T_CHECK(fabs(speed - 0.25) < 0.001);
	T_CHECK(!Cvar_FindVar("r_presentation")->modified);   /* held as it was: the next one needs no restart either */
	T_EQ_STR(Optimize_SpeedWhy(), "");
	SpeedUnchanged();
	T_EQ_INT(shows, 0);
	Cbuf_Execute();
	Optimize_TickAt(now_us);
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 1);
	T_EQ_INT(speed_restarts, 0);
	T_EQ_INT(speed_drops, 0);
	SpeedRestore();
}

/* a look that needs a restart gets one, and one on the way back, before which the page is not opened; a game ends */
TEST(optimize_speed_restarts_and_ends_the_game)
{
	SpeedFresh("3", ca_active, false);
	T_EQ_INT(Optimize_EndsGame(), 1);
	Optimize_SpeedFromMenu();
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running());
	T_EQ_INT(speed_restarts, 0);   /* not in the old level, whose collision model is gone */
	Optimize_TickAt(now_us);
	Optimize_TickAt(now_us);
	T_EQ_INT(speed_restarts, 1);
	T_EQ_STR(Cvar_VariableString("r_presentation"), "1");
	Optimize_Shutdown(0);
	SpeedFrames(1000, 16667, 10);
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(Cvar_VariableString(VIDGFX_SPEED_CVAR)[0]);
	SpeedUnchanged();
	Cbuf_Execute();
	T_EQ_INT(speed_restarts, 2);
	T_EQ_INT(speed_drops, 1);
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 0);
	Optimize_Shutdown(0);
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 1);
	SpeedRestore();
}

/* TASK374: at most 15 seconds by the clock: whatever a frame takes up to two seconds, with a restart and a load of
   up to 12 together, and a way back that takes as long as the way there. One step is not cut: over that it is longer */
TEST(optimize_speed_is_bounded_by_the_clock)
{
	static const int steps[] = { 100, 1000, 16667, 100000, 700000, 2000000 };
	/* the restart, the load of the level */
	static const int loads[][2] = { { 0, 0 }, { 0, 1000000 }, { 0, 12000000 }, { 500000, 500000 }, { 1000000, 3000000 },
		{ 3000000, 3000000 }, { 5000000, 1000000 }, { 7000000, 1000000 } };

	for (int k = 0; k < 2 * 6 * 8; k++)
	{
		const int step = steps[(k / 2) % 6], restart = loads[k / 12][0], load = loads[k / 12][1], loop = k % 2;
		long long start, back;

		SpeedFresh(restart ? "2" : "1", loop ? ca_active : ca_disconnected, loop);
		start = now_us;
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		if (restart)
		{
			Optimize_TickAt(now_us);
			T_EQ_INT(speed_restarts, 1);
			Optimize_Shutdown(0);
			now_us += restart;
			Optimize_TickAt(now_us);
		}
		if (Optimize_Running())
		{
			now_us += load;
		}
		for (int guard = 0; Optimize_Running() && guard < 200000; guard++)
		{
			/* a GPU whose counter stands still: nothing but the clock ends it */
			SpeedFrames(1, step, 0);
			speed_frames = 0;
		}
		T_EQ_INT(Optimize_Running(), 0);
		back = restart ? restart + (loop ? load : 0) : 0;
		if (now_us - start + back > 15 * 1000000LL)
		{
			t_fail(__FILE__, __LINE__, "frames of %d us, a restart of %d, a load of %d us, loop %d: %lld us", step, restart,
				load, loop, now_us - start + back);
		}
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "");
		T_CHECK(Optimize_SpeedWhy()[0]);
		SpeedUnchanged();
		SpeedRestore();
	}

	/* no frame at all */
	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	now_us += 12999999;
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	now_us += 1;
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	SpeedUnchanged();
	SpeedRestore();

	/* a slow device: cut by the clock, with a result out of what it drew */
	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	SpeedFrames(1000, 150000, 150);	/* a speed of 0.018; under 1/64 is no result */
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(VidRules_GfxSpeedKept(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_GPU) > 0);
	SpeedRestore();
}

/* every way to stop it, and every refusal, changes nothing, a speed that was measured before included */
TEST(optimize_speed_stopped_changes_nothing)
{
	for (int way = 0; way < 6; way++)
	{
		SpeedFresh((way & 1) ? "3" : "1", ca_active, false);
		Cvar_Set(VIDGFX_SPEED_CVAR, "0.500000 " VIDGFX_SPEED_MARK " " SPEED_GPU);
		RTPreset_AB();   /* the B side in use */
		snprintf(speed_before[19], sizeof(speed_before[19]), "%s", Cvar_VariableString("r_rt_ab"));
		T_CHECK(speed_before[19][0]);
		Optimize_SpeedFromMenu();
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
		SpeedFrames(70, 16667, 10);
		switch (way)
		{
			case 0:
			case 1:
				T_EQ_INT(Optimize_StopSpeed(), 1);
				break;
			case 2:
				Cmd_ExecuteString("optimize cancel");
				break;
			case 3:   /* the demo ended too soon, by its own text: judged on the next tick */
				Optimize_DemoEnd();
				T_EQ_INT(Optimize_Running(), 1);
				Optimize_TickAt(now_us);
				break;
			case 4:
				Cvar_Set("timedemo", "0");
				Optimize_TickAt(now_us);
				break;
			case 5:
				Optimize_Shutdown(1);
				break;
		}
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(Optimize_StopSpeed(), 0);
		SpeedUnchanged();
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "0.500000 " VIDGFX_SPEED_MARK " " SPEED_GPU);
		T_CHECK((way == 5) == !Optimize_SpeedWhy()[0]);
		RTPreset_AB();
		SpeedRestore();
	}
}

TEST(optimize_speed_refusals)
{
	static const struct { const char *cvar, *value, *back; } rows[] = { { "vid_renderer", "mylib", "metal" },
		{ "r_rt_available", "0", "1" }, { "r_metalfx_modes", "3", "15" }, { "optimize_demo", "../x.dm2", "demo1.dm2" } };

	SpeedFresh("0", ca_active, false);
	T_CHECK(!Optimize_SpeedRefusal());
	for (int i = 0; i < 5; i++)
	{
		demo_exists = i != 4;
		if (i < 4)
		{
			Cvar_Set(rows[i].cvar, rows[i].value);
		}
		T_CHECK(Optimize_SpeedRefusal() && strlen(Optimize_SpeedRefusal()) <= 40);
		Cmd_ExecuteString("optimize speed");
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(plays, 0);
		if (i < 4)
		{
			Cvar_Set(rows[i].cvar, rows[i].back);
		}
	}
	demo_exists = 1;
	SpeedUnchanged();

	/* not during another one, which goes on */
	Cmd_ExecuteString("optimize speed");
	Cmd_ExecuteString("optimize speed");
	T_EQ_INT(plays, 1);
	T_CONSOLE_HAS("a run is on");
	T_EQ_INT(Optimize_StopSpeed(), 1);
	Cmd_ExecuteString("optimize cancel");
	T_CONSOLE_HAS("optimize cancel: no run is on");

	/* a scaler that the renderer would write over with another is not asked for */
	Cvar_Set("r_metalfx_modes", "7");
	Cmd_ExecuteString("optimize speed");
	T_EQ_STR(Cvar_VariableString("r_metalfx"), "2");
	T_EQ_INT(Optimize_StopSpeed(), 1);
	Cvar_Set("r_metalfx_modes", "15");
	/* nor by a server */
	Server("optimize speed\n");
	T_EQ_INT(Optimize_Running(), 0);
	SpeedRestore();
}

/* the recordings of the free demo's data: that of the full game is not there */
static int DemoDataExists(const char *demo) { return !strcmp(demo, "q2demo1.dm2"); }

/* FIX568: without the recording that comes set, which only the full game has, the reason says so; without one that the
   player named, it says that this one is missing. A name that a server's line set is neither */
TEST(optimize_speed_with_the_free_demo)
{
	static const char *const full = "needs the full game, not the free demo";

	SpeedFresh("0", ca_active, false);
	Optimize_SetHooks(Play, DemoDataExists);
	T_EQ_STR(Optimize_SpeedRefusal(), full);
	Cmd_ExecuteString("optimize speed");
	T_CONSOLE_HAS("optimize speed: refused: needs the full game, not the free demo\n");
	T_EQ_STR(Optimize_SpeedWhy(), full);
	Server("set optimize_demo evil.dm2\n");
	T_EQ_STR(Optimize_SpeedRefusal(), full);
	Player("set optimize_demo mine.dm2\n");
	T_EQ_STR(Optimize_SpeedRefusal(), "the demo of optimize_demo is missing");
	Player("set optimize_demo demo1.dm2\n");
	T_EQ_STR(Optimize_SpeedRefusal(), full);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(plays, 0);
	SpeedUnchanged();
	SpeedRestore();
}

/* the play has begun and the client has not left the old level yet: the renderer is not restarted there */
static void PlayStays(const char *demo) { (void)demo; plays++; }

TEST(optimize_speed_restart_waits_for_the_old_level)
{
	SpeedFresh("3", ca_active, false);
	Optimize_SetHooks(PlayStays, Exists);
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running());
	Optimize_TickAt(now_us);
	T_EQ_INT(speed_restarts, 0);
	cl_serverdata_count++;
	Optimize_TickAt(now_us);
	T_EQ_INT(speed_restarts, 1);
	Optimize_StopSpeed();
	SpeedRestore();
}

/* TASK374: no line of a server's or of the demo's has a part in the speed: one in the run that changes what the look
   holds, or the renderer's count, ends it with no result, also where it puts the value back */
TEST(optimize_speed_a_servers_line_in_the_run_ends_it)
{
	static const char *const lines[] = { "set r_drawworld 0\n", "set gl_znear 4000 a\n", "set r_norefresh 1\nset r_norefresh 0\n",
		"toggle r_drawentities\n", "viewsize 40\n", "set paused 1\n", "set r_rt_ab \"b r_rt_ao=0\"\n",
		"set metal_gpu_busy \"1000 7200\"\n", "set r_metalfx_scale 0.34\n", "timedemo 0\ntimedemo 1\n",
		"set crosshair_3d 1\n", "set crosshair_3d_glow 1\n" };

	for (int i = 0; i < (int)(sizeof(lines) / sizeof(lines[0])); i++)
	{
		SpeedFresh("0", ca_active, false);
		Cvar_Get("r_drawworld", "1", 0);
		Cvar_Get("gl_znear", "4", CVAR_ARCHIVE);
		Cvar_Get("r_norefresh", "0", 0);
		Cvar_Get("r_drawentities", "1", 0);
		Cvar_Get("paused", "0", 0);
		Cvar_Get("crosshair_3d", "0", CVAR_ARCHIVE);
		Cvar_Get("crosshair_3d_glow", "0", CVAR_ARCHIVE);
		Cvar_Borrow("r_rt_ab", NULL);   /* as RTPreset_Init */
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		SpeedFrames(70, 16667, 10);
		Server(lines[i]);
		SpeedFrames(1, 16667, 10);
		if (Optimize_Running())
		{
			t_fail(__FILE__, __LINE__, "it goes on after %s", lines[i]);
		}
		SpeedFrames(1000, 16667, 10);
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "");
		T_CHECK(Optimize_SpeedWhy()[0]);
		SpeedUnchanged();
		T_EQ_STR(Cvar_VariableString("gl_znear"), "4");
		SpeedRestore();
	}

	/* what no look holds, a value that is there, the renderer's own writes in such a line, and the player's lines do not */
	SpeedFresh("0", ca_active, false);
	Cvar_Get("r_drawworld", "1", 0);
	Cmd_ExecuteString("optimize speed");
	Server("set t_speed_other 1\nset r_drawworld 1\n");
	Cmd_AddCommand("t_speed_draws", SpeedDraws);
	Server("t_speed_draws\n");
	Player("set r_drawworld 0\n");
	SpeedFrames(1000, 16667, 10);
	T_CHECK(Cvar_VariableString(VIDGFX_SPEED_CVAR)[0]);
	T_EQ_STR(Cvar_VariableString("r_drawworld"), "0");
	Cmd_RemoveCommand("t_speed_draws");
	SpeedRestore();
}

/* the same for "presentation", whatever it is at: the demo's first text comes before a frame is counted, and a restart
   that it asks for would put the renderer in another look for the whole measurement */
TEST(optimize_speed_holds_the_presentation_in_every_look)
{
	static const char *const looks[] = { "0", "1", "2", "3" };

	for (int i = 0; i < 4; i++)
	{
		SpeedFresh(looks[i], ca_active, false);
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		Server(va("set r_presentation %d\nvid_restart\n", (i == 2) ? 3 : 2));
		SpeedFrames(1000, 16667, 10);
		T_EQ_INT(Optimize_Running(), 0);
		if (Cvar_VariableString(VIDGFX_SPEED_CVAR)[0])
		{
			t_fail(__FILE__, __LINE__, "from presentation %s a speed is saved", looks[i]);
		}
		SpeedUnchanged();
		SpeedRestore();
	}
}

/* the demo is the player's, not one that a server's line named */
TEST(optimize_speed_no_server_picks_the_demo)
{
	SpeedFresh("0", ca_disconnected, false);
	Player("set optimize_demo mine.dm2\n");
	Server("set optimize_demo evil.dm2\n");
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running());
	T_EQ_STR(played, "mine.dm2");
	Optimize_StopSpeed();
	Player("set optimize_demo demo1.dm2\n");
	T_CHECK(!Cvar_ServerWrote("optimize_demo"));
	SpeedRestore();
}

/* every cvar that the Metal renderer, the client's own files, the window's or the frame loop's register is held by the
   look, whoever wrote it, or is here with the reason why it is not. A new one fails here until somebody has decided */
static const char *const speed_free[][2] = {
	{ "r_presentation", "held apart (Opt_SpeedLook): at Stock or Enhanced as it is, else at Enhanced" },
	{ "r_md5 r_retexturing r_scale8bittextures r_validation r_nolerp_list r_lerp_list r_fixsurfsky gl1_intensity flushmap",
		"read as files load; the first two made no difference in the table's rates" },
	{ "r_mode r_customwidth r_customheight vid_fullscreen", "read as the renderer starts; the size measured is the one drawn" },
	{ "r_retro_filter r_retro_gamma", "Retro alone" },
	{ "r_rt_direct_exposure r_rt_direct_sky r_rt_direct_seed r_rt_direct_bounce r_rt_direct_models", "Ray traced alone" },
	{ "r_rt_air_density r_rt_air_reach r_rt_air_strength", "nothing while r_rt_air is 0, as the look holds it" },
	{ "r_rt_dust r_rt_dust_strength", "TASK443: the dust in that air: nothing while r_rt_air is 0, as the look holds it" },
	{ "r_rt_adapt r_rt_adapt_amount r_rt_adapt_goal r_rt_adapt_min r_rt_adapt_max r_rt_adapt_contrast", "Ray traced alone" },
	{ "r_rt_live r_rt_live_scale r_rt_live_dlights r_rt_live_lightmap r_rt_live_rays r_rt_live_reach r_rt_live_sun r_rt_live_smooth", "Ray traced alone" },
	{ "r_rt_mirror_models", "TASK442: nothing while it is 0, as every look holds it; the mirror on metal and the water alone" },
	{ "r_rt_body", "Ray traced alone: the player's own body for mirrors and lamps, which no look of the measure draws" },
	{ "r_rt_glass", "TASK450: Ray traced alone, and nothing while r_screens is 0: what a monitor's glass mirrors" },
	{ "r_rt_screens", "Ray traced alone, and nothing while r_screens is 0, as the look holds it" },
	{ "r_rt_caustics", "Ray traced alone" },
	{ "r_rt_sun_soft", "Ray traced alone" },
	{ "r_rt_sun_low", "the sun's direction: the same rays another way" },
	{ "r_2D_unfiltered r_videos_unfiltered metal_2d_sharp metal_colorspace metal_hud", "the 2D and the window" },
	{ "vid_gamma gl1_overbrightbits gl1_minlight r_modulate r_hdr_peak r_hdr_headroom", "colours, the same work" },
	{ "r_lerpmodels r_farsee r_lightlevel r_rt_ao_seed", "the same picture's work: a blend, the far plane, a number, a seed" },
	{ "r_rt_sun_sky metal_view_size metal_rate_start", "the renderer's own answers, and where its rate report starts" },
	{ "metal_presented metal_gpu_busy", "its counts: a server's line that writes one ends the run" },
	{ "r_rt_available r_metalfx_modes r_gpu optimize_state", "refused from a server" },
	/* the client's */
	{ "timedemo", "held apart (Opt_Speed)" },
	{ "crosshair_3d_glow_r crosshair_3d_glow_g crosshair_3d_glow_b", "with crosshair_3d_glow alone" },
	{ "graphheight graphscale graphshift", "with the three graphs alone" },
	{ "crosshair crosshair_scale crosshair_color_r crosshair_color_g crosshair_color_b cl_showfps cl_showspeed r_hudscale "
		"r_consolescale r_menuscale scr_conspeed scr_centertime scr_showturtle scr_showpause scr_drawall con_notifytime "
		"con_backaspect", "the 2D part: letters and pictures" },
	{ "cl_showmiss cl_shownet showclamp cl_stats host_speeds log_stats showtrace developer logfile colorterminal",
		"lines of text on the console or in a file" },
	{ "cl_kickangles cl_predict fov", "where the camera looks: a demo has its own field of view, and freezes the prediction" },
	{ "cl_laseralpha cl_r1q2_lightstyle", "colours: a beam is blended at any alpha, a rocket has its light either way" },
	{ "cl_vwep cl_noskins skin gender gender_auto game", "which file a model or a skin is" },
	{ "cl_maxfps vid_maxfps cl_async busywait vid_displayrefreshrate", "the pace: idle time is not counted" },
	{ "vid_renderer vid_rate vid_displayindex vid_highdpiaware r_msaa_samples",
		"read as the renderer starts or opens its window: the run measures with the player's own" },
	{ "vid_gl3_taken cl_md5_given", "marks, read once as the engine starts" },
	{ "cl_loadpaused cl_audiopaused cl_unpaused_scvis", "the pause of a game's load, and what goes on in a pause" },
	{ "cl_footsteps cl_limitsparksounds", "sounds" },
	{ "cin_force43", "cinematics" },
	{ "cl_run cl_upspeed cl_forwardspeed cl_sidespeed cl_yawspeed cl_pitchspeed cl_anglespeedkey cl_centertime "
		"windowed_mouse cfg_unbindall", "the player's input" },
	{ "cl_nodelta cl_timeout cl_nodownload_list rcon_password rcon_address noudp noipx name rate password spectator",
		"the connection" },
	{ "modder version dedicated", "the program" }
};

static int
SpeedFree(const char *name)
{
	const size_t len = strlen(name);

	for (int i = 0; i < (int)(sizeof(speed_free) / sizeof(speed_free[0])); i++)
	{
		for (const char *p = speed_free[i][0]; (p = strstr(p, name)); p += len)
		{
			if ((p == speed_free[i][0] || p[-1] == ' ') && (!p[len] || p[len] == ' '))
			{
				return 1;
			}
		}
	}
	return 0;
}

static void
SpeedHeldChild(void *arg)
{
	static char names[512][64];
	static const char *const sources[] = { "src/client/refresh/metal/rm_*.c", "src/client/cl_*.c", "src/client/vid/*.c",
		"src/common/frame.c" };
	glob_t g;
	int n = 0;

	(void)arg;
	SpeedFresh("0", ca_active, false);
	for (int i = 0; i < 4; i++)
	{
		T_REQUIRE(glob(sources[i], i ? GLOB_APPEND : 0, NULL, &g) == 0);
	}
	for (size_t i = 0; i < g.gl_pathc; i++)
	{
		char line[1024], *p;
		FILE *f = fopen(g.gl_pathv[i], "r");

		T_REQUIRE(f != NULL);
		while (fgets(line, sizeof(line), f))
		{
			if ((p = strstr(line, "Cvar_Get(")) && sscanf(p + 9, " \"%63[^\"]", names[n]) == 1)
			{
				T_REQUIRE(++n < 512);
			}
		}
		fclose(f);
	}
	globfree(&g);
	T_CHECK(n > 200);
	for (int i = 0; i < n; i++)
	{
		if (!SpeedFree(names[i]))
		{
			Cvar_Get(names[i], "7", 0);
			Cvar_ForceSet(names[i], "7");
		}
	}
	Cmd_ExecuteString("optimize speed");
	T_REQUIRE(Optimize_Running());
	for (int i = 0; i < n; i++)
	{
		if (!SpeedFree(names[i]) && !strcmp(Cvar_VariableString(names[i]), "7"))
		{
			t_fail(__FILE__, __LINE__, "%s is not held", names[i]);
		}
	}
}

TEST(optimize_speed_holds_all_that_the_frame_costs)
{
	char out[65536];

	T_EQ_INT(t_expect_exit(SpeedHeldChild, NULL, out, sizeof(out)), 0);
}

/* the connection that the player made in the run, or a game they started, is theirs; the demo's own ends */
TEST(optimize_speed_leaves_the_players_connection)
{
	static const struct { connstate_t state; int server, drops; } rows[] = { { ca_connecting, ss_dead, 0 },
		{ ca_active, ss_game, 0 }, { ca_connected, ss_demo, 1 } };

	for (int i = 0; i < 3; i++)
	{
		SpeedFresh("0", ca_disconnected, false);
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		cls.state = rows[i].state;
		Com_SetServerState(rows[i].server);
		Optimize_DemoEnd();
		Optimize_TickAt(now_us);
		Cbuf_Execute();
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(speed_drops, rows[i].drops);
		/* the demo ended before a frame of it was drawn: no speed, and the row says why */
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "");
		T_EQ_STR(Optimize_SpeedWhy(), "too few frames in the time");
		SpeedRestore();
	}
}

/* a name that may play is a .dm2 with no way out of demos/ and nothing that a console line could split on */
TEST(optimize_speed_demo_names)
{
	static const char *const bad[] = {
		"../demo1.dm2", "/abs.dm2", ".hidden.dm2", "c:demo.dm2", "a\\b.dm2", "demo1.dm2;quit",
		"demo1.dm2\nquit", "demo 1.dm2", "demo1.dm2\"", "demo1.so", "", "demo1", ".dm2",
		"a123456789012345678901234567890123456789012345678901234567890.dm2"
	};

	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		if (Optimize_DemoOk(bad[i]))
		{
			t_fail(__FILE__, __LINE__, "the demo \"%s\" is accepted", bad[i]);
		}
	}
	T_CHECK(Optimize_DemoOk("demo1.dm2"));
	T_CHECK(Optimize_DemoOk("sub/demo_2-b.dm2"));
}

/* TASK410: the words of the search are the usage line, which says what to use, and do nothing else */
TEST(optimize_the_words_of_the_search_are_gone)
{
	static char *const lines[] = { "optimize run", "optimize run mine", "optimize report", "optimize undo",
		"optimize _play", "optimize", "optimize other", "optimize speed 2" };

	SpeedFresh("0", ca_active, false);
	for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++)
	{
		t_console_reset();
		Cmd_ExecuteString(lines[i]);
		T_EQ_STR(t_console(), "usage: optimize speed | cancel (the search for settings is gone: use vid_preset)\n");
		T_EQ_INT(plays, 0);
		T_EQ_INT(Optimize_Running(), 0);
	}
	SpeedUnchanged();
	SpeedRestore();
}

/* what the screen says while it measures, in a phone's 40 letters, and at no other time; "a tap" where the row's help
   line says it too */
TEST(optimize_speed_says_how_to_stop_it)
{
	const vidplat_t built = VidRules_Platform();

	SpeedFresh("0", ca_active, false);
	T_CHECK(!M_OptimizeText());
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running());
	for (int p = 0; p < VIDPLAT_COUNT; p++)
	{
		VidRules_SetPlatform((vidplat_t)p);
		T_EQ_STR(M_OptimizeText(), (p == VIDPLAT_MAC) ? "measuring speed: Esc or menu stops it" :
			"measuring speed: a tap or menu stops it");
		T_CHECK(strlen(M_OptimizeText()) <= 40);
	}
	VidRules_SetPlatform(built);
	Optimize_StopSpeed();
	T_CHECK(!M_OptimizeText());
	SpeedRestore();
}

/* an error inside the play call (SV_Map's ERR_DROP, "failed to load game DLL") jumps out of it, also after the loading
   plaque drew a frame of the old game inside the call: the next tick ends it with its own reason (TASK207) */
TEST(optimize_speed_error_in_play_ends_it)
{
	for (int frame = 0; frame < 2; frame++)
	{
		SpeedFresh("0", ca_active, false);
		err_in_play = 1;
		frame_in_play = frame;
		if (!setjmp(err_jump))
		{
			Cmd_ExecuteString("optimize speed");
			T_REQUIRE(0);   /* Play jumps out */
		}
		Cbuf_ResetSource();   /* as Com_Error does: the line that ran is over, for the tests after this one too (FIX443) */
		/* Com_Error's CL_Drop: a disconnect inside the unfinished play call */
		Optimize_DemoEnd();
		OPT_REQUIRE(Optimize_Running());
		Optimize_TickAt(now_us);
		T_EQ_INT(Optimize_Running(), 0);
		T_CONSOLE_HAS("an error inside the play");
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "");
		SpeedUnchanged();
		SpeedRestore();
	}
}

/* the frames of the game that it began in, inside the play (the loading plaque's) and before the demo's own serverdata,
   are none of the demo's: the warm-up starts with the demo's first (TASK207) */
TEST(optimize_speed_old_game_frames_not_counted)
{
	const double expected = VidRules_GfxTime(VIDGFX_SPEED_LOOK, "11 Apple M6", 1, 2622, 1206, 0);

	SpeedFresh("0", ca_active, false);
	frame_in_play = drop_in_play = 1;   /* and the old game's own end, inside the play, is not the demo's */
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running());
	cl_serverdata_count--;
	SpeedFrames(100, 16667, 7);
	cl_serverdata_count++;
	SpeedFrames(59, 16667, 40 * expected);
	SpeedFrames(1000, 16667, 4 * expected);
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(fabs(VidRules_GfxSpeedKept(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_GPU) - 0.25) < 0.001);
	SpeedRestore();
}

/* a demo that goes on in another level: what was timed before it counts, and nothing of the level's load */
TEST(optimize_speed_ends_with_the_demos_first_level)
{
	const double expected = VidRules_GfxTime(VIDGFX_SPEED_LOOK, "11 Apple M6", 1, 2622, 1206, 0);

	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	SpeedFrames(59, 16667, 40 * expected);
	SpeedFrames(200, 16667, 4 * expected);
	OPT_REQUIRE(Optimize_Running());
	cl_serverdata_count++;
	SpeedFrames(2, 16667, 400 * expected);
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(fabs(VidRules_GfxSpeedKept(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_GPU) - 0.25) < 0.001);
	SpeedRestore();
}

/* the server plays a demo file to its end marker: SV_DemoEnd says DEMOEND_MARKER from here */
static void
ServerDemoToMarker(void)
{
	static const unsigned char marker[4] = { 0xff, 0xff, 0xff, 0xff };
	cvar_t *const kept_paused = sv_paused;

	t_write_file("data/baseq2/t_opt_marker.dm2", marker, sizeof(marker));
	FS_FOpenFile("t_opt_marker.dm2", &sv.demofile, false);
	T_REQUIRE(sv.demofile != 0);
	sv_paused = Cvar_Get("paused", "0", 0);
	sv.state = ss_demo;
	SV_SendClientMessages();
	sv.state = ss_dead;
	sv_paused = kept_paused;
	T_REQUIRE(SV_DemoEnd() == DEMOEND_MARKER);
}

/* the play forgets how the demo before it ended, which the client asks at a disconnect (TASK207) */
TEST(optimize_speed_resets_the_servers_demo_end)
{
	SpeedFresh("0", ca_active, true);
	ServerDemoToMarker();        /* the attract loop's demo, before it */
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running());
	T_EQ_INT(SV_DemoEnd(), DEMOEND_NONE);
	SpeedRestore();
}

/* the player's lines about timedemo while it is lent are answered, change nothing now, and are theirs at the end */
TEST(optimize_speed_timedemo_line_is_answered)
{
	static char *const lines[] = {"timedemo 0", "set timedemo 0", "set timedemo 0 a", "reset timedemo",
		"toggle timedemo", "toggle timedemo", "timedemo 1", "timedemo 2", "timedemo 2"};
	static const char says[] = "111101011";	/* a toggle counts from the own 0, and the 1 that it chooses is in force (FIX549) */

	SpeedFresh("0", ca_active, false);   /* timedemo 0, the default: the first four change no value */
	Cmd_ExecuteString("optimize speed");
	for (int i = 0; i < (int)ARRLEN(lines); i++)
	{
		t_console_reset();
		Cmd_ExecuteString(lines[i]);
		if (!strstr(t_console(), "timedemo is in use") != (says[i] == '0'))
		{
			t_fail(__FILE__, __LINE__, "%s, in a measurement, prints: \"%s\"", lines[i], t_console());
		}
	}
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
	Cmd_ExecuteString("optimize cancel");
	T_EQ_STR(Cvar_VariableString("timedemo"), "2");
	SpeedRestore();
}

/* a vid_restart in it: the renderer's count of presented frames goes back, and it ends. One before the demo's first
   frame, which the menu's pages ask for as they close (TASK335), is none of it: the old renderer has drawn the loading
   plaque by then */
TEST(optimize_speed_vid_restart_ends_it)
{
	SpeedFresh("0", ca_active, false);
	Cvar_Get("metal_presented", "0", 0);
	Cvar_Set("metal_presented", "5000");   /* a stale count from a renderer before it */
	Cmd_ExecuteString("optimize speed");
	Cvar_Set("metal_presented", "4000");   /* the loading plaque's frame, by the old renderer */
	Optimize_TickAt(now_us);
	Cvar_Set("metal_presented", "1");      /* the new one's first */
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	SpeedFrames(20, 16667, 10);
	Cvar_Set("metal_presented", "20");
	SpeedFrames(20, 16667, 10);
	T_EQ_INT(Optimize_Running(), 1);
	Cvar_Set("metal_presented", "2");      /* the renderer started again */
	SpeedFrames(1, 16667, 10);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("the renderer changed");
	T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "");
	SpeedUnchanged();
	SpeedRestore();
}

/* TASK335: the renderer that runs decides, not an archived name (a static build keeps it) */
TEST(optimize_speed_asks_the_renderer_that_runs)
{
	SpeedFresh("0", ca_active, false);
	Q_strlcpy(vid_loaded_renderer, "mylib", sizeof(vid_loaded_renderer));
	Cmd_ExecuteString("optimize speed");
	T_EQ_INT(plays, 0);
	T_CONSOLE_HAS("refused: needs the Metal renderer");
	Q_strlcpy(vid_loaded_renderer, "metal", sizeof(vid_loaded_renderer));
	Cvar_Set("vid_renderer", "vk");
	Cmd_ExecuteString("optimize speed");
	T_EQ_INT(plays, 1);
	T_EQ_INT(Optimize_Running(), 1);
	Optimize_StopSpeed();
	vid_loaded_renderer[0] = '\0';
	Cvar_Set("vid_renderer", "metal");

	/* optimize_state is the client's: the console may not set it */
	Cmd_ExecuteString("set optimize_state 3");
	T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
	SpeedRestore();
}

/*
 * FIX436: only the player's text runs the command. A server's line, a demo's
 * included, is refused by the player-only registry (Cmd_ExecuteLine), so none
 * of it reaches Optimize_f, whatever the first argument.
 */

/* what a line must leave as it was, in one string */
static const char *
Watched(void)
{
	static char s[2048];

	snprintf(s, sizeof(s), "plays %d, state %s, timedemo %s, side %s, B \"%s\", speed \"%s\"", plays,
		Cvar_VariableString("optimize_state"), Cvar_VariableString("timedemo"), RTPreset_Side(),
		Cvar_VariableString("r_rt_ab"), Cvar_VariableString(VIDGFX_SPEED_CVAR));
	return s;
}

/* as Key_Bind_f binds (cl_keyboard.c is in the suite under other names only, in test_cbuf_lines.c), and as
   Qcommon_ExecConfigs queues autoexec.cfg */
static void
Bind_f(void)
{
	Key_SetBinding('p', "optimize speed");
}

static void
Game_f(void)
{
	Cbuf_AddPlayerText("exec autoexec.cfg\n");
}

/* every form of a server's line is refused and changes nothing: with nothing measured, in a measurement, and after it */
TEST(optimize_refused_from_a_server)
{
	static const char *const lines[] = {
		"optimize speed\n", "optimize cancel\n", "optimize\n", "OPTIMIZE speed\n", "optimize run\n", "optimize other\n"
	};
	char kept[2048];

	SpeedFresh("0", ca_active, false);
	for (int at = 0; at < 3; at++)
	{
		if (at == 1)
		{
			Player("optimize speed\n");
			OPT_REQUIRE(plays == 1);
			SpeedFrames(100, 16667, 10);
		}
		else if (at == 2)
		{
			SpeedFrames(1000, 16667, 10);
			OPT_REQUIRE(!Optimize_Running() && Cvar_VariableString(VIDGFX_SPEED_CVAR)[0]);
		}
		snprintf(kept, sizeof(kept), "%s", Watched());
		for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++)
		{
			char line[64];

			/* run at once, as rcon's is */
			snprintf(line, sizeof(line), "%s", lines[i]);
			t_console_reset();
			Cmd_ExecuteServerString(line);
			if (strcmp(t_console(), OPTIMIZE_SERVER_REFUSAL) || strcmp(Watched(), kept))
			{
				t_fail(__FILE__, __LINE__, "a server's \"%s\" at %d: %s\nwas: %s\nconsole: %s", lines[i], at, Watched(), kept,
					t_console());
			}
		}
	}
	SpeedRestore();
}

/* text a server left for later is the server's when the player's line or key runs it */
TEST(optimize_refused_from_a_servers_alias_key_and_value)
{
	SpeedFresh("0", ca_active, false);
	Server("alias t_opt \"optimize speed\"\n");
	Player("t_opt\n");
	T_CONSOLE_HAS(OPTIMIZE_SERVER_REFUSAL);
	Server("set t_optv \"optimize speed\"\n");
	Player("vstr t_optv\n");
	T_CONSOLE_HAS(OPTIMIZE_SERVER_REFUSAL);
	Cbuf_AddServerText("t_optbind\n");
	Cmd_AddCommand("t_optbind", Bind_f);
	Cbuf_Execute();
	t_console_reset();
	Key_AddBindingText('p', keybindings['p']);
	Cbuf_Execute();
	T_CONSOLE_HAS(OPTIMIZE_SERVER_REFUSAL);
	T_EQ_INT(plays, 0);
	Cmd_RemoveCommand("t_optbind");
	Key_FreeBindings();
	SpeedRestore();
}

/* the player's own ways: the console, an alias, a key, autoexec.cfg (also when a server's line changed the game,
   Qcommon_ExecConfigs) and the menu's line */
TEST(optimize_runs_from_the_player)
{
	static const char cfg[] = "optimize speed\n";

	for (int way = 0; way < 6; way++)
	{
		SpeedFresh("0", ca_active, false);
		t_console_reset();
		switch (way)
		{
			case 0:
				Player("optimize speed\n");
				break;
			case 1:
				Player("alias t_opt \"optimize speed\"\n");
				Player("t_opt\n");
				break;
			case 2:
				Key_SetBinding('p', "optimize speed");
				Key_AddBindingText('p', keybindings['p']);
				Cbuf_Execute();
				Key_FreeBindings();
				break;
			case 3:
				t_write_file("data/baseq2/autoexec.cfg", cfg, sizeof(cfg) - 1);
				Player("exec autoexec.cfg\n");
				break;
			case 4:
				Cmd_AddCommand("t_optgame", Game_f);
				Server("t_optgame\n");
				Cmd_RemoveCommand("t_optgame");
				remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
				break;
			case 5:
				Optimize_SpeedFromMenu();
				Player("optimize speed\n");
				break;
		}
		if (plays != 1 || !Optimize_Running())
		{
			t_fail(__FILE__, __LINE__, "way %d: %s\nconsole: %s", way, Watched(), t_console());
		}
		Player("optimize cancel\n");
		T_EQ_INT(Optimize_Running(), 0);
		T_CONSOLE_HAS("no result, nothing changed: cancelled");
		Optimize_TickAt(now_us);
		T_EQ_INT(shows, way == 5);   /* the page opens again only for the menu's */
		SpeedRestore();
	}
}

/* a demo whose text names the command, and one of whose lines ends the connection (connect calls CL_Disconnect): the
   first is refused, and the result of the second is not that line's, so it is saved, as the player's */
TEST(optimize_speed_with_a_demos_text)
{
	SpeedFresh("0", ca_active, false);
	Cmd_AddCommand("t_optend", Optimize_DemoEnd);
	Player("optimize speed\n");
	SpeedFrames(260, 16667, 10);
	Server("echo t_demo; optimize cancel; optimize speed\n");
	T_CONSOLE_HAS("t_demo");
	T_CONSOLE_HAS(OPTIMIZE_SERVER_REFUSAL);
	OPT_REQUIRE(Optimize_Running() && plays == 1);
	Server("t_optend\n");
	T_EQ_INT(Optimize_Running(), 1);
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(Cvar_VariableString(VIDGFX_SPEED_CVAR)[0] && !Cvar_ServerWrote(VIDGFX_SPEED_CVAR));
	Cmd_RemoveCommand("t_optend");
	SpeedRestore();
}

/* timedemo goes back with its owner: a server's value stays the server's after the player's measurement, and the
   player's own stays the player's, whether it ends in the player's line, in none or in a server's, and also when a
   server's line has written timedemo in it (FIX454) */
TEST(optimize_speed_timedemo_put_back_keeps_its_owner)
{
	for (int way = 0; way < 12; way++)
	{
		const int server = way & 1, over = way & 2, end = way / 4;

		SpeedFresh("0", ca_active, false);
		Cmd_AddCommand("t_optend", Optimize_DemoEnd);
		if (server)
		{
			Server("set timedemo \"a b\"\n");
		}
		else
		{
			Player("set timedemo \"a b\"\n");
		}
		Player("optimize speed\n");
		T_EQ_STR(Cvar_VariableString("timedemo"), "1");
		T_CHECK(!Cvar_ServerWrote("timedemo"));
		if (over)
		{
			Server("set timedemo 5\n");
		}
		switch (end)
		{
			case 0:
				Player("optimize cancel\n");
				break;
			case 1:
				Optimize_DemoEnd();
				break;
			case 2:
				Server("t_optend\n");
				break;
		}
		Optimize_TickAt(now_us);
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_STR(Cvar_VariableString("timedemo"), "a b");
		if (Cvar_ServerWrote("timedemo") != (server ? TEXT_SERVER : TEXT_PLAYER))
		{
			t_fail(__FILE__, __LINE__, "way %d: timedemo is %s", way, server ? "the player's" : "a server's");
		}
		Cmd_RemoveCommand("t_optend");
		Player("set timedemo 0\n");   /* the mark goes with the player's write */
		SpeedRestore();
	}
}

/* ---- config.cfg and a measurement (FIX483): forked children, on the real CL_Disconnect and CL_WriteConfiguration ---- */

void CL_Disconnect(void);
void CL_Drop(void);
qboolean CL_WriteConfiguration(void);

/* how it ends */
enum { END_RESULT, END_CANCEL, END_RESET, END_ERROR, END_QUIT, END_NUM };

static char cfg_ref[65536];   /* what config.cfg may hold */

static const char *
CfgRead(void)
{
	static char text[65536];
	FILE *f = fopen(va("%s/config.cfg", FS_Gamedir()), "r");

	T_REQUIRE(f != NULL);
	text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
	fclose(f);
	return text;
}

/* config.cfg as the engine wrote it last is cfg_ref; each line that differs is printed */
static void
CfgCheck(int line, const char *when)
{
	const char *text = CfgRead();
	char l[1024];

	for (int d = 0; d < 2; d++)
	{
		for (const char *a = d ? cfg_ref : text; *a; a += strlen(l))
		{
			snprintf(l, sizeof(l), "%.*s", (int)strcspn(a, "\n") + 1, a);
			if (!strstr(d ? text : cfg_ref, l))
			{
				t_fail(__FILE__, line, "config.cfg, %s, %s: %s", when, d ? "has not" : "has", l);
			}
		}
	}
}

static void
CfgPlay(const char *demo)
{
	if (stub_client_connected())
	{
		CL_Drop();   /* SV_InitGame's call */
		CfgCheck(__LINE__, "the game it starts from ended");
	}
	stub_client_connect();
	Play(demo);
}

/* n frames of the demo, with the renderer's two writes in them, and config.cfg written in the middle of it */
static void
CfgFrames(int n)
{
	Cvar_Set("metal_presented", va("%d", 500 + plays));
	SpeedFrames(n, 16667, 10);
	CL_WriteConfiguration();
	CfgCheck(__LINE__, "written in it");
}

/* a line of the player's or the server's */
static void
CfgLine(const char *text, int server)
{
	(server ? Cbuf_AddServerText : Cbuf_AddText)(text);
	Cbuf_Execute();
}

/* connected, with every cvar of the table archived and the player's values in those it writes; a server's
   timedemo over the player's when one is given */
static void
CfgStart(const char *servers)
{
	SpeedFresh("0", ca_active, false);
	RTPreset_Init();
	Optimize_SetHooks(CfgPlay, Exists);
	stub_whole_client = 1;
	stub_client_connect();
	CfgLine("set timedemo 0 a\nset metal_presented 7 a\nset metal_gpu_busy mine a\nset r_rt_ab mine a\n", 0);
	for (cvar_t *v = cvar_vars; v; v = v->next)
	{
		v->flags |= CVAR_ARCHIVE;
	}
	CfgLine(servers ? va("timedemo %s\n", servers) : "", 1);
	CL_WriteConfiguration();
	Q_strlcpy(cfg_ref, CfgRead(), sizeof(cfg_ref));
}

/* from the player's line to its end, config.cfg read at each write */
static void
CfgRun(int end)
{
	err_in_play = (end == END_ERROR);
	if (!setjmp(err_jump))
	{
		CfgLine("optimize speed\n", 0);
	}
	T_CHECK(Optimize_Running());
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
	if (end == END_ERROR)
	{
		CL_Drop();   /* Com_Error's */
		CfgCheck(__LINE__, "an error in the play");
	}
	else
	{
		CfgFrames(200);
	}
	if (end == END_RESULT)
	{
		CL_Disconnect();   /* the demo's end */
		CfgCheck(__LINE__, "the demo ended");
	}
	else if (end == END_CANCEL)
	{
		Cmd_ExecuteString("optimize cancel");
	}
	else if (end == END_RESET)
	{
		Cvar_Set("timedemo", "0");   /* CL_FixCvarCheats, which no line runs */
	}
	if (end == END_QUIT)
	{
		Optimize_Shutdown(1);
	}
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(Cvar_VariableString(VIDGFX_SPEED_CVAR)[0] != 0, end == END_RESULT);
	Cvar_Set(VIDGFX_SPEED_CVAR, "");   /* the result, which is saved */
	CL_WriteConfiguration();
	CfgCheck(__LINE__, "it is over");
}

/* every end; servers, over each of two values of a server's timedemo (no server's line starts it, FIX436) */
static void
CfgEndsChild(void *servers)
{
	for (int i = 0; i < (servers ? 2 : 1) * END_NUM; i++)
	{
		const char *was = !servers ? "0" : (i < END_NUM) ? "5" : "1";

		CfgStart(servers ? was : NULL);
		T_EQ_INT(strstr(cfg_ref, "set timedemo \"0\"\n") != NULL, !servers);
		T_EQ_INT(strstr(cfg_ref, "timedemo") != NULL, !servers);
		CfgRun(i % END_NUM);
		T_EQ_STR(Cvar_VariableString("timedemo"), was);
		T_EQ_INT(Cvar_ServerWrote("timedemo"), servers ? TEXT_SERVER : TEXT_PLAYER);
		SpeedRestore();
	}
	remove(va("%s/config.cfg", FS_Gamedir()));
}

/* config.cfg, whenever it is written in a measurement and after it, is the one from before it */
TEST(optimize_config_is_the_players)
{
	char out[65536];

	T_EQ_INT(t_expect_exit(CfgEndsChild, NULL, out, sizeof(out)), 0);
}

/* and a server's timedemo is the server's again, never saved */
TEST(optimize_config_never_a_servers_value)
{
	char out[65536];

	T_EQ_INT(t_expect_exit(CfgEndsChild, out, out, sizeof(out)), 0);
}

static void
CfgLinesChild(void *arg)
{
	char *digit;

	(void)arg;
	CfgStart("5");
	CfgLine("optimize speed\n", 0);
	CfgLine("timedemo 5\n", 0);   /* no change: still the server's */
	CfgFrames(20);

	/* the player's lines, archived: in the next config.cfg, set at the end, and it goes on */
	CfgLine("timedemo 2\n", 0);
	Q_strlcat(cfg_ref, "set timedemo \"2\"\n", sizeof(cfg_ref));
	digit = cfg_ref + strlen(cfg_ref) - 3;
	CfgFrames(20);
	Cvar_Get("timedemo", "0", 0)->flags = 0;
	CfgLine("set timedemo 3 a\n", 0);
	*digit = '3';
	CfgFrames(20);

	/* a change of game writes config.cfg and runs the new directory's, the same file here */
	FS_BuildGameSpecificSearchPath("");
	CfgCheck(__LINE__, "the game directory changed");
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");

	/* a server's line ends it, and neither the file nor the cvar keeps its value */
	CfgLine("timedemo 0\n", 1);
	CL_WriteConfiguration();
	CfgCheck(__LINE__, "a server's line in it");
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_STR(Cvar_VariableString("timedemo"), "3");
	T_CHECK(!Cvar_ServerWrote("timedemo"));
	SpeedRestore();
	remove(va("%s/config.cfg", FS_Gamedir()));
}

TEST(optimize_config_lines_in_a_measurement)
{
	char out[65536];

	T_EQ_INT(t_expect_exit(CfgLinesChild, NULL, out, sizeof(out)), 0);
}
