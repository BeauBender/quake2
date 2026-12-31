/*
 * "optimize speed" (TASK374, TASK411, src/client/menu/optimize.c), the row
 * "measure speed", on the real cvar, command and preset code and the real
 * choice of the rounds (gfxrounds.c), with the demo playback, the clock and
 * the renderer's readings replaced: a few plays, each in one look, whose
 * cvars are lent, so config.cfg keeps what is the player's; each way to end
 * it puts all of it back and keeps the rounds that were over; no line of a
 * server's runs the command. The menu's side, the preset in use, is a stand-in
 * here; tests/unit/test_gfx_saved.c has the real one.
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
#include "../../src/client/menu/header/gfxrounds.h"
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
static int load_us;            /* Play takes that long, as the load of a level does */
static int late_us, late_at;   /* but that long in play late_at, 0: in none */
static int looks[GFXROUNDS_MOST + 1];   /* the look of each play, [0] the first */

static int SpeedLook(void);

static void
Show(void)
{
	shows++;
}

static void
Play(const char *demo)
{
	if (plays < (int)ARRLEN(looks))
	{
		looks[plays] = SpeedLook();
	}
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
	now_us += (plays == late_at) ? late_us : load_us;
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
	load_us = late_at = 0;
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
	Optimize_SetPreset(NULL, NULL);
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

/* TASK374: optimize speed: short plays in known looks, by the renderer's reading of the GPU's time */
#define SPEED_GPU "9 Apple M19"
#define SPEED_V2 "0.500000 " VIDGFX_SPEED_MARK " " SPEED_GPU	/* as the version before TASK411 saved it */

static const char *const speed_cvars[] = { "r_presentation", "r_metalfx", "r_metalfx_scale", "r_rt_denoiser", "r_anisotropic",
	"r_md5", "r_retexturing", "r_hdr", "r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_ao_rays", "r_rt_ao_scale",
	"r_vsync", "viewsize", "timedemo", "nextserver", "nextdemo", "r_rt_ab", "r_gpu", VIDGFX_SPEED_CVAR };
#define SPEED_NCV ((int)(sizeof(speed_cvars) / sizeof(speed_cvars[0])))

static const char *speed_gpu = SPEED_GPU;	/* the device's */
static char speed_before[SPEED_NCV][1024];
static unsigned long speed_frames;
static double speed_ms;
static int speed_restarts, speed_drops, speed_width, speed_height;
static int restart_us;         /* the renderer takes that long to start again */
static int restart_w;          /* and has a frame of that width then, a mode that waited for it; 0: as it was */
static int seen_restarts;      /* the restarts that have come */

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
	Cvar_Get("r_gpu", speed_gpu, 0);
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
	speed_restarts = speed_drops = shows = seen_restarts = restart_us = restart_w = 0;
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

/* the look in force, by the three settings that tell them apart; -1: none of them */
static int
SpeedLook(void)
{
	for (int k = 0; VidRules_GfxLook(k); k++)
	{
		const vidgfx_look_t *l = VidRules_GfxLook(k);
		const int traced = atoi(l->presentation) == 3;

		if (traced == (Cvar_VariableValue("r_presentation") == 3.0f) && l->metalfx == (int)Cvar_VariableValue("r_metalfx") &&
			(float)atof(l->scale) == Cvar_VariableValue("r_metalfx_scale") &&
			(traced || atoi(l->presentation) == (Cvar_VariableValue("r_rt_sun") != 0.0f)))
		{
			return k;
		}
	}
	return -1;
}

/* the times that are kept; none: n is 0 */
static gfxtimes_t
SpeedKept(void)
{
	gfxtimes_t t;

	if (!GfxRounds_Read(Cvar_VariableString(VIDGFX_SPEED_CVAR), speed_gpu, &t))
	{
		t.n = 0;
	}
	return t;
}

/* the ms kept for that look, -1 for none */
static double
SpeedMs(int look, int hdr)
{
	const gfxtimes_t t = SpeedKept();

	for (int i = 0; i < t.n; i++)
	{
		if (t.t[i].look == look && t.t[i].hdr == hdr)
		{
			return t.t[i].ms;
		}
	}
	return -1;
}

/* the round that the screen names, 0 while nothing is measured */
static int
SpeedRound(void)
{
	const char *text = M_OptimizeText(0);
	int n = 0;

	T_CHECK(!text || sscanf(text, "measuring, round %d", &n) == 1);
	return n;
}

/* where a measurement can be stopped: before the first frame of a round, in the frames that are left out, in those that
   count, after the round and before the next, and when it has asked for the restart of the renderer and it has not come */
enum { IN_LOAD, IN_WARM_UP, IN_ROUND, BETWEEN, IN_RESTART, POINTS };
#define TO_THE_END 99

/* the settings that take rays away from Ray traced at 0 */
static const char *const traced_cvars[] = { "r_rt_direct_sky", "r_rt_direct_bounce", "r_rt_direct_models" };

/* a frame of the look in force, in ms. Without one of those rays Ray traced takes 6 % less, as its pass did without the bounce
   (TASK189.md) */
static double
SpeedFrameMs(float speed)
{
	double ms = VidRules_GfxTime(SpeedLook(), speed, viddef.width, viddef.height, Cvar_VariableValue("r_hdr") == 1.0f);

	for (int i = 0; i < (int)ARRLEN(traced_cvars) && Cvar_VariableValue("r_presentation") == 3.0f; i++)
	{
		ms *= (Cvar_FindVar(traced_cvars[i]) && Cvar_VariableValue(traced_cvars[i]) == 0.0f) ? 0.94 : 1.0;
	}
	return ms;
}

/* a device as fast as speed says, by the table's times, goes on to that point of that round, or to the end; a frame takes
   what the GPU needs for it, and step_us at least. With no point reached the measurement is over */
static void
SpeedGo(float speed, int step_us, int round, int point)
{
	int frames = 0, at = plays;

	for (int guard = 0; Optimize_Running() && guard < 400000; guard++)
	{
		double ms = SpeedFrameMs(speed);

		now_us += Q_max(step_us, (int)(1000 * ms));
		Optimize_TickAt(now_us);
		if (plays != at)
		{
			at = plays;
			frames = 0;
		}
		if (plays == round && point == IN_LOAD)
		{
			return;
		}
		if (speed_restarts != seen_restarts)
		{
			if (plays == round && point == IN_RESTART)
			{
				return;
			}
			seen_restarts = speed_restarts;   /* VID_CheckChanges, later in that frame */
			Optimize_Shutdown(0);
			Cvar_FindVar("r_presentation")->modified = false;
			now_us += restart_us;
			viddef.width = restart_w ? restart_w : viddef.width;
			speed_frames = 0;
			speed_ms = 0;
		}
		if (!Optimize_Running())
		{
			return;
		}
		ms = SpeedFrameMs(speed);
		Cvar_Set("metal_gpu_busy", va("%lu %.3f", speed_frames, speed_ms));
		Optimize_FrameAt(now_us);
		speed_frames++;
		speed_ms += ms;
		frames++;
		if (plays == round && ((point == IN_WARM_UP && frames == 10) || (point == IN_ROUND && frames == 150) ||
			(point == BETWEEN && SpeedRound() > round)))
		{
			return;
		}
	}
}

/* the frames after the end: the restart and the disconnect that it asked for, and the page */
static void
SpeedAfter(void)
{
	Cbuf_Execute();
	if (speed_restarts != seen_restarts)
	{
		seen_restarts = speed_restarts;
		Optimize_Shutdown(0);
		Cvar_FindVar("r_presentation")->modified = false;   /* VID_MenuInit, as it starts */
	}
	Optimize_TickAt(now_us);
}

/* the looks of the table that these tests name (gfxrounds_the_looks_are_these) */
enum { R_FULL, R_34, R_23, R_HALF, E_FULL, E_34, E_23, E_HALF };

/* at 2622x1206 the device that needs all four rounds: 4.6 ms for Enhanced at 1/2, 9.1 at full size and 7.9 at 3/4, for 120
   frames a second, and 32.7 for Ray traced at 1/2 */
#define FOUR_ROUNDS 0.72f
/* one that has 27.7 ms for that, which is 32.4 in the whole demo, and three rounds: Enhanced at full size holds 120 */
#define RAY_TRACED 0.85f
/* and one that needs two: 13.2 and 26.2 ms, and too slow for the rest */
#define TWO_ROUNDS 0.25f

static double
SpeedTime(int look, float speed)
{
	return VidRules_GfxTime(look, speed, 2622, 1206, 0);
}

TEST(optimize_speed_measures_known_looks)
{
	const double expected = SpeedTime(VIDGFX_SPEED_LOOK, 1);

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
	/* the first look, whatever the player has */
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
	SpeedFrames(190, 16667, 4 * expected);
	OPT_REQUIRE(plays == 2);
	T_EQ_STR(Cvar_VariableString("nextdemo"), "d2");   /* in each round, for the play before took it */
	Cvar_Set("nextdemo", "");
	T_EQ_STR(Cvar_VariableString("r_metalfx"), "0");   /* the second: Enhanced at full size */
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "1");
	T_EQ_STR(Cvar_VariableString("r_rt_sun"), "1");
	T_EQ_STR(Cvar_VariableString("viewsize"), "100");
	T_EQ_STR(Cvar_VariableString("r_presentation"), "0");
	SpeedFrames(1000, 16667, 8 * expected);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(plays, 2);
	T_EQ_INT(SpeedKept().n, 2);
	T_CHECK(fabs(SpeedMs(E_HALF, 0) - 4 * expected) < 0.002);
	T_CHECK(fabs(SpeedMs(E_FULL, 0) - 8 * expected) < 0.02);   /* the last frames of the first round are in the warm-up */
	T_CHECK(!Cvar_FindVar("r_presentation")->modified);   /* held as it was: the next one needs no restart either */
	T_EQ_STR(Optimize_SpeedLast()->why, "");
	T_EQ_INT(Optimize_SpeedLast()->timed, 2);
	T_EQ_INT(Optimize_SpeedLast()->cut, 0);
	T_EQ_INT(Optimize_SpeedLast()->change, 0);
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

/* TASK411: at most 40 seconds by the clock, the way back included, on the device that needs all four rounds: whatever a frame
   takes, whatever a level's load does and with the restarts for Ray traced, or with one before the first round. What is on
   is not cut: over 40 seconds it may be longer by one frame, and a first load that takes more than is left ends it */
TEST(optimize_speed_is_bounded_by_the_clock)
{
	static const int steps[] = { 100, 16667, 100000, 700000, 2000000 };
	static const int loads[] = { 0, 100000, 2000000, 5000000, 12000000, 31000000, 45000000 };
	static const int restarts[] = { 0, 500000, 3000000 };
	int most = 0;

	for (int k = 0; k < 5 * 7 * 3 * 2 * 2; k++)
	{
		const int step = steps[k % 5], load = loads[k / 5 % 7], restart = restarts[k / 35 % 3], loop = k / 105 % 2,
			traced = k / 210;
		const long long all = GFXROUNDS_ALL * 1000000LL;
		long long start, back, least;

		SpeedFresh(traced ? "3" : "1", loop ? ca_active : ca_disconnected, loop);
		load_us = load;
		restart_us = restart;
		start = now_us;
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		SpeedGo(FOUR_ROUNDS, step, TO_THE_END, 0);
		T_EQ_INT(Optimize_Running(), 0);
		T_CHECK(plays <= GFXROUNDS_MOST);
		most = Q_max(most, plays);
		Cbuf_Execute();
		/* the way back: that restart, and the demo loop's level again */
		back = (speed_restarts != seen_restarts) ? restart + (loop ? load : 0) : 0;
		/* one round's load and what it takes to be back: no clock makes that shorter */
		least = load + (traced ? restart + back : 0);
		if (now_us - start + back > Q_max(all, least) + Q_max(step, 33000))
		{
			t_fail(__FILE__, __LINE__, "frames of %d us, a load of %d, a restart of %d us, loop %d, from %d: %lld us, %d rounds",
				step, load, restart, loop, traced, now_us - start + back, plays);
		}
		SpeedUnchanged();
		SpeedRestore();
	}
	T_EQ_INT(most, GFXROUNDS_MOST);

	/* a GPU whose counter stands still: nothing but the clock ends a round, no look has a time, and it is no result */
	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	for (int guard = 0; Optimize_Running() && guard < 200000; guard++)
	{
		SpeedFrames(1, 16667, 0);
		speed_frames = 0;
	}
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(plays >= 2 && plays <= GFXROUNDS_MOST);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "");
	T_CHECK(Optimize_SpeedLast()->why[0] && !Optimize_SpeedLast()->timed);
	SpeedUnchanged();
	SpeedRestore();

	/* no frame at all */
	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	now_us += GFXROUNDS_ALL * 1000000LL - 1;
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	now_us += 1;
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_STR(Optimize_SpeedLast()->why, "the time is up");
	T_EQ_INT(Optimize_SpeedLast()->cut, 0);
	SpeedUnchanged();
	SpeedRestore();
}

/* a later load that is longer than those before it, which nobody can know as the round begins, and the first restart: the 40
   seconds are passed then, by 7 at most in these cases, the way back included */
TEST(optimize_speed_a_later_load_that_is_longer)
{
	static const int loads[] = { 250000, 500000, 1250000, 2000000, 3000000, 4000000, 6000000 };
	static const int restarts[] = { 0, 500000, 1000000, 3000000 };
	static const int steps[] = { 8333, 16667, 33000 };
	long long worst = 0;
	int most = 0;

	for (int k = 0; k < 7 * 4 * 3 * 3 * 2 * 2; k++)
	{
		const int restart = restarts[k / 7 % 4], loop = k / 252 % 2;
		long long start, all;

		SpeedFresh(k / 504 ? "3" : "1", loop ? ca_active : ca_disconnected, loop);
		load_us = loads[k % 7];
		late_us = 12000000;
		late_at = k / 84 % 3 + 2;
		restart_us = restart;
		start = now_us;
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		SpeedGo(FOUR_ROUNDS, steps[k / 28 % 3], TO_THE_END, 0);
		T_EQ_INT(Optimize_Running(), 0);
		most = Q_max(most, plays);
		Cbuf_Execute();
		all = now_us - start + ((speed_restarts != seen_restarts) ? restart + (loop ? load_us : 0) : 0);
		worst = Q_max(worst, all);
		SpeedUnchanged();
		SpeedRestore();
	}
	T_EQ_INT(most, GFXROUNDS_MOST);
	if (worst <= 41000000 || worst > 47000000)
	{
		t_fail(__FILE__, __LINE__, "%lld us at most", worst);
	}
}

/* a slow device: a round is cut by the clock, with a result out of what was drawn. Six frames of a second each are no 20, and
   too slow for every preset all the same; six fast ones, which the display held back, are no result */
TEST(optimize_speed_of_a_slow_device)
{
	static const struct { int step_us; double ms; int timed; } rows[] = { { 200000, 200, 1 }, { 1000000, 1000, 1 },
		{ 1000000, 5, 0 } };

	for (int i = 0; i < 3; i++)
	{
		const long long start = now_us;

		SpeedFresh("0", ca_active, false);
		Cmd_ExecuteString("optimize speed");
		while (Optimize_Running() && plays == 1)
		{
			SpeedFrames(1, rows[i].step_us, rows[i].ms);
		}
		T_CHECK(now_us - start <= GFXROUNDS_SECS * 1000000LL + 2 * rows[i].step_us);
		Optimize_StopSpeed();
		T_EQ_INT(SpeedKept().n, rows[i].timed);
		if (rows[i].timed)
		{
			T_CHECK(fabs(SpeedMs(E_HALF, 0) - rows[i].ms) < 0.002);
		}
		SpeedRestore();
	}
}

/* the four rounds: which look each has, what is kept of it, and one restart for all light, the last round, and one back. A
   renderer that has just started for it needs none for the next measurement */
TEST(optimize_speed_plays_the_rounds)
{
	static const int want[] = { E_HALF, E_FULL, E_34, R_HALF };

	for (int own = 0; own < 4; own++)
	{
		const char pres[] = { (char)('0' + own), '\0' };

		SpeedFresh(pres, ca_active, false);
		Optimize_SpeedFromMenu();
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		for (int r = 1; r <= GFXROUNDS_MOST; r++)
		{
			SpeedGo(FOUR_ROUNDS, 8333, r, IN_WARM_UP);
			OPT_REQUIRE(Optimize_Running() && plays == r);
			T_EQ_INT(SpeedRound(), r);
			T_EQ_INT(looks[r - 1], want[r - 1]);
			T_EQ_INT(SpeedLook(), want[r - 1]);
			/* Stock and Enhanced are drawn by the renderer that runs either; Retro and Ray traced are not */
			T_EQ_INT(speed_restarts, (own > 1) + (r == GFXROUNDS_MOST));
			T_EQ_INT(Cvar_FindVar("r_presentation")->modified, 0);   /* it runs what is in force: no preset asks for one more */
			T_EQ_STR(Cvar_VariableString("viewsize"), "100");
			T_EQ_STR(Cvar_VariableString("r_rt_ao_rays"), "2");
			T_EQ_STR(Cvar_VariableString("r_hdr"), "0");
		}
		SpeedGo(FOUR_ROUNDS, 8333, TO_THE_END, 0);
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(plays, GFXROUNDS_MOST);
		T_EQ_INT(SpeedKept().n, GFXROUNDS_MOST);
		for (int r = 0; r < GFXROUNDS_MOST; r++)
		{
			T_CHECK(fabs(SpeedMs(want[r], 0) - SpeedTime(want[r], FOUR_ROUNDS)) < 0.05);
		}
		SpeedUnchanged();
		SpeedAfter();
		T_EQ_INT(speed_restarts, (own > 1) + 1 + (own != 3));   /* the renderer runs Ray traced now, as the player has it at 3 */
		T_EQ_INT(speed_drops, 1);
		T_EQ_INT(shows, 1);
		SpeedRestore();
	}
}

/* TASK411, the acceptance line: stopped at each point of each round, in each way. The rounds that were over are kept, and the
   running one where the demo ended after enough of it; the player's settings are as before; and no round follows */
TEST(optimize_speed_stopped_at_each_point)
{
	enum { BY_KEY, BY_CANCEL, BY_DISCONNECT, BY_MAP, BY_VID_RESTART, BY_SERVER, BY_TIMEDEMO, BY_QUIT, WAYS };
	static const int order[] = { E_HALF, E_FULL, E_34, R_HALF };

	for (int k = 0; k < GFXROUNDS_MOST * POINTS * WAYS; k++)
	{
		const int r = k / (POINTS * WAYS) + 1, point = k / WAYS % POINTS, way = k % WAYS, fails = t_failures();
		/* a frame of the round before says nothing of a level that has not come, and the renderer may start before it */
		const int none = !(point == IN_WARM_UP || point == IN_ROUND);
		int over = r - 1 + (point == BETWEEN), was;

		if ((point == IN_RESTART && r != GFXROUNDS_MOST) || (point == BETWEEN && r == GFXROUNDS_MOST) ||
			(none && way == BY_VID_RESTART) || (none && point != BETWEEN && way == BY_MAP))
		{
			continue;
		}
		SpeedFresh("0", ca_active, false);
		Cvar_Get("r_drawworld", "1", 0);
		Cvar_Get("metal_presented", "0", 0);
		Optimize_SpeedFromMenu();
		Cmd_ExecuteString("optimize speed");
		SpeedGo(FOUR_ROUNDS, 8333, r, point);
		OPT_REQUIRE(Optimize_Running() && plays == r);
		was = plays;
		switch (way)
		{
			case BY_KEY:
				T_EQ_INT(Optimize_StopSpeed(), 1);
				break;
			case BY_CANCEL:
				Cmd_ExecuteString("optimize cancel");   /* the player's, and not the line after it, which restarts */
				break;
			case BY_DISCONNECT:   /* the end of the demo's connection, whoever ends it, is the end of the demo */
				Optimize_DemoEnd();
				T_EQ_INT(Optimize_Running(), 1);
				over += point == IN_ROUND;
				break;
			case BY_MAP:   /* a game that the player begins: another level comes, and between two rounds no demo replaces it */
				Com_SetServerState(ss_game);
				cl_serverdata_count += point != BETWEEN;
				Optimize_FrameAt(now_us);
				over += point == IN_ROUND;
				break;
			case BY_VID_RESTART:
				Cvar_Set("metal_presented", "90");
				Optimize_TickAt(now_us);
				Cvar_Set("metal_presented", "1");
				break;
			case BY_SERVER:
				Server("set r_drawworld 0\n");
				break;
			case BY_TIMEDEMO:
				Cvar_Set("timedemo", "0");
				break;
			case BY_QUIT:
				Optimize_Shutdown(1);
				break;
		}
		Optimize_TickAt(now_us);
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(plays, was);
		T_EQ_INT(SpeedKept().n, over);
		for (int i = 0; i < over; i++)
		{
			T_CHECK(fabs(SpeedMs(order[i], 0) - SpeedTime(order[i], FOUR_ROUNDS)) < 0.05);
		}
		if (way != BY_QUIT)
		{
			T_EQ_INT(Optimize_SpeedLast()->timed, over);
			/* the end of the demo is no stop, whatever ended it: the page says what was timed */
			T_EQ_INT(Optimize_SpeedLast()->cut, !(way == BY_DISCONNECT || (way == BY_MAP && point != BETWEEN)));
			T_CHECK(Optimize_SpeedLast()->why[0]);
		}
		SpeedUnchanged();
		T_EQ_STR(Cvar_VariableString("r_drawworld"), "1");
		if (way != BY_QUIT)
		{
			const int asked = speed_restarts;

			/* one that has been asked for and has not come is the way back too; and the page waits for it */
			Cbuf_Execute();
			T_EQ_INT(speed_restarts - asked, r == GFXROUNDS_MOST && point != IN_RESTART && point != IN_LOAD);
			SpeedAfter();
			Optimize_TickAt(now_us);
			T_EQ_INT(shows, 1);
			T_EQ_INT(speed_drops, way != BY_MAP);
			T_EQ_INT(plays, was);
		}
		if (t_failures() != fails)
		{
			printf("  round %d, point %d, way %d\n", r, point, way);
		}
		SpeedRestore();
	}
}

/* stopped again while the renderer restarts on the way back: there is nothing to stop, and what was timed stands */
TEST(optimize_speed_on_the_way_back)
{
	char kept[GFXTIMES_LEN];

	SpeedFresh("0", ca_active, false);
	Optimize_SpeedFromMenu();
	Cmd_ExecuteString("optimize speed");
	SpeedGo(FOUR_ROUNDS, 8333, TO_THE_END, 0);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(SpeedKept().n, GFXROUNDS_MOST);
	snprintf(kept, sizeof(kept), "%s", Cvar_VariableString(VIDGFX_SPEED_CVAR));
	Cbuf_Execute();
	T_EQ_INT(speed_restarts, 2);   /* asked for, and not come */
	T_EQ_INT(Optimize_StopSpeed(), 0);
	Optimize_DemoEnd();
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 0);
	Optimize_Shutdown(1);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), kept);
	SpeedUnchanged();
	Optimize_Shutdown(0);
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 1);
	SpeedRestore();
}

/* an error inside a later round's play: the rounds that were over count */
TEST(optimize_speed_error_in_a_later_play)
{
	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	SpeedGo(FOUR_ROUNDS, 8333, 2, BETWEEN);
	OPT_REQUIRE(Optimize_Running() && plays == 2);
	err_in_play = 1;
	if (!setjmp(err_jump))
	{
		Optimize_TickAt(now_us);
		T_REQUIRE(0);   /* Play jumps out */
	}
	Optimize_DemoEnd();
	T_EQ_INT(Optimize_Running(), 1);
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(plays, 3);
	T_EQ_INT(SpeedKept().n, 2);
	T_CONSOLE_HAS("an error inside the play");
	SpeedUnchanged();
	SpeedRestore();
}

/* what is saved is of one measurement: one that has ended by itself takes the place of what was there, though it timed fewer looks,
   and one that read nothing leaves that */
TEST(optimize_speed_saves_one_measurement)
{
	char kept[GFXTIMES_LEN];

	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	SpeedGo(FOUR_ROUNDS, 8333, TO_THE_END, 0);
	T_EQ_INT(SpeedKept().n, 4);
	SpeedAfter();

	snprintf(kept, sizeof(kept), "%s", Cvar_VariableString(VIDGFX_SPEED_CVAR));
	Cmd_ExecuteString("optimize speed");
	for (int guard = 0; Optimize_Running() && guard < 200000; guard++)
	{
		SpeedFrames(1, 16667, 0);
		speed_frames = 0;
	}
	T_EQ_INT(Optimize_SpeedLast()->timed, 0);
	T_EQ_INT(Optimize_SpeedLast()->before, 0);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), kept);
	SpeedAfter();

	Cmd_ExecuteString("optimize speed");
	plays = 0;
	SpeedGo(TWO_ROUNDS, 8333, TO_THE_END, 0);
	T_EQ_INT(Optimize_SpeedLast()->timed, 2);
	T_EQ_INT(Optimize_SpeedLast()->before, 0);
	T_EQ_INT(SpeedKept().n, 2);
	T_CHECK(fabs(SpeedMs(E_HALF, 0) - SpeedTime(E_HALF, TWO_ROUNDS)) < 0.05);
	T_CHECK(fabs(SpeedMs(E_FULL, 0) - SpeedTime(E_FULL, TWO_ROUNDS)) < 0.05);
	SpeedRestore();
}

/* a speed that the version before saved: it stays until a round is over, and then it is gone */
TEST(optimize_speed_over_a_speed_of_the_version_before)
{
	for (int over = 0; over < 2; over++)
	{
		SpeedFresh("0", ca_active, false);
		Cvar_Set(VIDGFX_SPEED_CVAR, SPEED_V2);
		Cmd_ExecuteString("optimize speed");
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_V2);
		SpeedGo(FOUR_ROUNDS, 8333, 1, over ? BETWEEN : IN_ROUND);
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_V2);
		Optimize_StopSpeed();
		T_EQ_INT(SpeedKept().n, over);
		T_EQ_INT(!strcmp(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_V2), !over);
		SpeedRestore();
	}
}

/* the renderer counts its frames on from round to round. Where the first reading of a later round comes after its first two
   seconds, that round's frames count from there, and none of the round before does */
TEST(optimize_speed_a_late_reading_counts_its_own_round)
{
	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	SpeedGo(TWO_ROUNDS, 13300, 1, BETWEEN);
	OPT_REQUIRE(Optimize_Running() && plays == 1);
	for (int i = 0; i < 100; i++)   /* 2.7 seconds with no reading */
	{
		now_us += 27000;
		Optimize_TickAt(now_us);
		Optimize_FrameAt(now_us);
	}
	OPT_REQUIRE(Optimize_Running() && plays == 2);
	SpeedGo(TWO_ROUNDS, 13300, TO_THE_END, 0);
	T_CHECK(fabs(SpeedMs(E_FULL, 0) - SpeedTime(E_FULL, TWO_ROUNDS)) < 0.05);
	SpeedRestore();
}

/* the demo loop behind the page goes on where it was, after as many plays as there were: SV_Map takes nextdemo for nextserver */
static void
LoopPlay(const char *demo)
{
	Cvar_Set("nextserver", Cvar_VariableString("nextdemo"));
	Cvar_Set("nextdemo", "");
	Play(demo);
}

TEST(optimize_speed_the_demo_loop_goes_on)
{
	SpeedFresh("0", ca_active, true);
	Optimize_SetHooks(LoopPlay, Exists);
	Cvar_Set("nextserver", "d2");
	Cmd_ExecuteString("optimize speed");
	SpeedGo(FOUR_ROUNDS, 8333, TO_THE_END, 0);
	T_EQ_INT(plays, GFXROUNDS_MOST);
	T_EQ_STR(Cvar_VariableString("nextserver"), "d2");
	SpeedAfter();
	T_EQ_INT(speed_drops, 0);
	SpeedRestore();
}

/* ---- the preset in use, with a stand-in for the menu ---- */

static int use_preset, use_look, use_hdr, changes, change_look;

static void
InUse(int *preset, int *look, int *hdr)
{
	*preset = use_preset;
	*look = use_look;
	*hdr = use_hdr;
}

/* as the menu does it: the settings are the player's, and in force, and no line of a server's runs */
static void
Change(int preset, int was, int look)
{
	changes++;
	T_EQ_INT(was, use_look);
	T_EQ_INT(preset, use_preset);
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(!Cbuf_ExecutingServerText());
	T_EQ_STR(Cvar_VariableString("viewsize"), "70");
	change_look = look;
	Cvar_SetByPlayer("r_presentation", (look <= R_HALF) ? "3" : "0");
}

static void
SpeedWith(int preset, int look, int hdr)
{
	SpeedFresh((preset != VIDGFX_CUSTOM && look <= R_HALF) ? "3" : "0", ca_active, false);
	Optimize_SetPreset(InUse, Change);
	use_preset = preset;
	use_look = look;
	use_hdr = hdr;
	changes = 0;
	change_look = -1;
	Cmd_ExecuteString("optimize speed");
	T_REQUIRE(Optimize_Running());
}

/* the acceptance line: the preset in use changes only to a look that was timed and holds its rate, or to Stock, and to a lighter
   one only when its own was timed and is too slow, or is too slow by the times of the others and is a Ray traced one, or had
   no turn before the end. The player's own settings never. stop: after so many rounds, 0 to the end; load: its seconds in the
   first round */
TEST(optimize_speed_changes_the_preset_in_use)
{
	static const struct { float speed; int preset, look, stop, to, change, load; } rows[] = {
		{ TWO_ROUNDS, VIDGFX_QUALITY, E_HALF, 1, -1, 0 },	/* its own held; nothing better was timed */
		{ TWO_ROUNDS, VIDGFX_QUALITY, E_HALF, 0, E_FULL, 1 },
		{ TWO_ROUNDS, VIDGFX_QUALITY, E_FULL, 0, -1, 0 },	/* it has that already */
		{ TWO_ROUNDS, VIDGFX_BALANCED, E_FULL, 1, -1, 0 },	/* 26 ms for 60 frames a second, but not timed yet */
		{ TWO_ROUNDS, VIDGFX_BALANCED, E_FULL, 0, E_HALF, -1 },
		{ TWO_ROUNDS, VIDGFX_BALANCED, E_FULL, 0, E_HALF, -1, 15 },	/* the time has no room for its turn */
		{ TWO_ROUNDS, VIDGFX_QUALITY, E_FULL, 0, -1, 0, 15 },	/* and it is not expected to be too slow */
		{ TWO_ROUNDS, VIDGFX_PERFORMANCE, E_HALF, 1, 8, -1 },	/* 13 ms for 120: Stock, for no other held */
		{ TWO_ROUNDS, VIDGFX_PERFORMANCE, 8, 0, -1, 0 },
		{ FOUR_ROUNDS, VIDGFX_QUALITY, E_FULL, 3, -1, 0 },
		{ FOUR_ROUNDS, VIDGFX_QUALITY, E_FULL, 0, -1, 0 },	/* Ray traced read at 32.7 ms counts as 38 (GFXROUNDS_TRACED_LATER) */
		{ RAY_TRACED, VIDGFX_QUALITY, E_FULL, 2, -1, 0 },
		{ RAY_TRACED, VIDGFX_QUALITY, E_FULL, 0, R_HALF, 1 },
		{ FOUR_ROUNDS, VIDGFX_PERFORMANCE, 8, 0, E_34, 1 },
		{ FOUR_ROUNDS, VIDGFX_CUSTOM, -1, 0, -1, 0 },
		{ TWO_ROUNDS, VIDGFX_QUALITY, R_HALF, 1, E_HALF, -1 },	/* picked in a smaller window: far too slow here */
		{ TWO_ROUNDS, VIDGFX_QUALITY, R_FULL, 0, E_FULL, -1 },
		{ TWO_ROUNDS, VIDGFX_PERFORMANCE, R_23, 1, 8, -1 },
		{ RAY_TRACED, VIDGFX_QUALITY, R_34, 0, R_HALF, -1 },
		{ RAY_TRACED, VIDGFX_QUALITY, R_HALF, 1, -1, 0 },	/* expected to hold, and it does */
		{ RAY_TRACED, VIDGFX_QUALITY, R_HALF, 0, -1, 0 },
		{ 0.68f, VIDGFX_QUALITY, R_HALF, 1, E_HALF, -1 },	/* expected at 34.6 ms, 4 % too slow */
		{ 0.68f, VIDGFX_QUALITY, R_HALF, 0, E_FULL, -1 },
	};

	for (int i = 0; i < (int)ARRLEN(rows); i++)
	{
		const int fails = t_failures();

		SpeedWith(rows[i].preset, rows[i].look, 0);
		now_us += rows[i].load * 1000000LL;	/* the level loads */
		SpeedGo(rows[i].speed, 8333, rows[i].stop ? rows[i].stop : TO_THE_END, BETWEEN);
		T_CHECK(!rows[i].load || plays == 1);
		if (rows[i].stop)
		{
			Optimize_StopSpeed();
		}
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(changes, rows[i].change != 0);
		T_EQ_INT(change_look, rows[i].to);
		T_EQ_INT(Optimize_SpeedLast()->change, rows[i].change);
		T_EQ_INT(Optimize_SpeedLast()->preset, rows[i].change ? rows[i].preset : VIDGFX_CUSTOM);
		T_EQ_INT(Optimize_SpeedLast()->cut, rows[i].stop != 0);
		/* the renderer runs what is in force then: where Ray traced was the last round, a change to it asks for no restart. Where
		   it was in use, an Enhanced round has started the renderer with a light of its own (1), which no preset has */
		{
			const int asked = speed_restarts, last = looks[plays - 1] <= R_HALF, own = rows[i].look >= 0 && rows[i].look <= R_HALF;
			const int then = (rows[i].to < 0) ? own : rows[i].to <= R_HALF;

			Cbuf_Execute();
			T_EQ_INT(speed_restarts - asked, last != then || (own && !last));
		}
		if (t_failures() != fails)
		{
			printf("  row %d\n", i);
		}
		SpeedRestore();
	}
}

/* what the console says of the times on a phone's chip, and how often it has said it, with this number or another one */
#define SPEED_COUNTS "optimize speed: each of these times counts "
#define SPEED_WARM SPEED_COUNTS "1.7 times for the presets, for a device with this chip may " \
	"become warm and slower\n"

static int
SpeedWarmLines(void)
{
	int n = 0;

	for (const char *at = t_console(); (at = strstr(at, SPEED_COUNTS)); at++)
	{
		n++;
	}
	return n;
}

/* TASK412: one device under two names. As a phone's chip its times count 1.7 times, so that other looks are timed, and Quality
   gives up full size, which was read at 21.8 ms, for 3/4 at 18.9. What is saved is what was read, and the console, which has the
   times as they were read, says once what they count, before it says that the look is too slow */
TEST(optimize_speed_a_phones_times_count_as_warm)
{
	static const struct { const char *gpu; int looks[3], to; } rows[] = {
		{ "9 Apple M19", { E_HALF, E_FULL, E_23 }, -1 }, { "9 Apple A19", { E_HALF, E_34, E_FULL }, E_34 } };

	for (int i = 0; i < (int)ARRLEN(rows); i++)
	{
		speed_gpu = rows[i].gpu;
		SpeedWith(VIDGFX_QUALITY, E_FULL, 0);
		t_console_reset();
		SpeedGo(0.3f, 8333, TO_THE_END, 0);
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(SpeedWarmLines(), rows[i].to >= 0);
		if (rows[i].to >= 0)
		{
			T_CONSOLE_HAS(SPEED_WARM "optimize speed: Quality has another look now, a lighter one: its own is too slow\n");
		}
		T_EQ_INT(plays, 3);
		T_EQ_INT(SpeedKept().n, 3);
		for (int r = 0; r < 3; r++)
		{
			T_EQ_INT(looks[r], rows[i].looks[r]);
			T_CHECK(fabs(SpeedMs(rows[i].looks[r], 0) - SpeedTime(rows[i].looks[r], 0.3f)) < 0.05);
		}
		T_EQ_INT(changes, rows[i].to >= 0);
		T_EQ_INT(change_look, rows[i].to);
		SpeedRestore();
	}
	/* a stop in the first round, which leaves no time, and one after it */
	for (int over = 0; over < 2; over++)
	{
		SpeedWith(VIDGFX_QUALITY, E_FULL, 0);
		t_console_reset();
		SpeedGo(0.3f, 8333, 1, over ? BETWEEN : IN_ROUND);
		Optimize_StopSpeed();
		T_EQ_INT(SpeedKept().n, over);
		T_EQ_INT(SpeedWarmLines(), over);
		SpeedRestore();
	}
	speed_gpu = SPEED_GPU;
}

/* a measurement that was stopped, in whatever way, counts where nothing is saved for this GPU at this size, or where it has timed as many
   looks as what is saved. Else that stays, letter by letter, and so does the preset in use, here one that is too slow; as after
   the end of the program, which changes none in either case. The device needs four rounds */
TEST(optimize_speed_a_stop_leaves_a_longer_measurement)
{
	enum { BY_KEY, BY_CANCEL, BY_SERVER, BY_SIZE, BY_QUIT, WAYS };
	static const struct { const char *saved; int stop, counts; } rows[] = {
		{ "v3 2622x1206 effects:0.5=1.000,effects:1=2.000 " SPEED_GPU, 1, 0 },
		{ "v3 2622x1206 effects:0.5=1.000,effects:1=2.000 " SPEED_GPU, 2, 1 },
		{ "v3 2622x1206 effects:0.5=1.000,effects:1=2.000 " SPEED_GPU, 3, 1 },
		{ "v3 2622x1206 effects:0.5=1.000,effects:1=2.000,effects:1:hdr=3.000,all:0.5=9.000 " SPEED_GPU, 3, 0 },
		{ "v3 2622x1206 effects:0.5=1.000,effects:1=2.000,effects:1:hdr=3.000 " SPEED_GPU, 3, 1 },
		{ "v3 2622x1206 all:0.5=9.000 " SPEED_GPU, 1, 1 },
		{ "v3 2621x1206 effects:0.5=1.000,effects:1=2.000 " SPEED_GPU, 1, 1 },	/* another size */
		{ "v3 2622x1207 effects:0.5=1.000,effects:1=2.000 " SPEED_GPU, 1, 1 },
		{ "v3 2622x1206 effects:0.5=1.000,effects:1=2.000 9 Apple A18", 1, 1 },	/* another GPU */
		{ SPEED_V2, 1, 1 },	/* the version before; a broken text; nothing */
		{ "v3 2622x1206 effects:0.5=1.000,effects:1= " SPEED_GPU, 1, 1 }, { "", 1, 1 } };

	for (int n = 0; n < (int)ARRLEN(rows) * WAYS; n++)
	{
		const int i = n / WAYS, way = n % WAYS, counts = rows[i].counts, fails = t_failures();

		SpeedWith(VIDGFX_PERFORMANCE, E_FULL, 0);	/* 9.1 ms of 8.3 */
		Cvar_Set(VIDGFX_SPEED_CVAR, rows[i].saved);
		SpeedGo(FOUR_ROUNDS, 8333, rows[i].stop, BETWEEN);
		OPT_REQUIRE(Optimize_Running() && plays == rows[i].stop);
		t_console_reset();
		switch (way)
		{
			case BY_KEY:
				Optimize_StopSpeed();
				break;
			case BY_CANCEL:
				Cmd_ExecuteString("optimize cancel");
				break;
			case BY_SERVER:
				Server("set r_metalfx_scale 0.34\n");
				break;
			case BY_SIZE:
				viddef.width = 1311;
				break;
			case BY_QUIT:
				Optimize_Shutdown(1);
				break;
		}
		Optimize_TickAt(now_us);
		T_EQ_INT(Optimize_Running(), 0);
		if (counts)
		{
			T_EQ_INT(SpeedKept().n, rows[i].stop);
			T_CHECK(fabs(SpeedMs(E_HALF, 0) - SpeedTime(E_HALF, FOUR_ROUNDS)) < 0.05);
			T_CHECK(SpeedMs(R_HALF, 0) < 0);
		}
		else
		{
			T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), rows[i].saved);
			SpeedUnchanged();
		}
		if (way != BY_QUIT)
		{
			T_EQ_INT(Optimize_SpeedLast()->timed, rows[i].stop);
			T_EQ_INT(Optimize_SpeedLast()->before, !counts);
			T_EQ_INT(strstr(t_console(), "that measurement still counts") != NULL, !counts);
		}
		/* 3/4 was timed in the second round and holds; its own, the full size, in the third */
		T_EQ_INT(changes, counts && way <= BY_CANCEL && rows[i].stop == 3);
		T_EQ_INT(Optimize_SpeedLast()->change, (way != BY_QUIT && changes) ? -1 : 0);
		if (t_failures() != fails)
		{
			printf("  row %d, way %d\n", i, way);
		}
		SpeedRestore();
	}
}

/* the size of the frame changes at each point of each round, as a window does it: the times never have a round of another
   size than theirs. What the first frame that counts has is the size of all of them, so one before it ends nothing. Later the
   measurement ends without the round that was on, and the preset in use stays, whatever was timed */
TEST(optimize_speed_the_size_of_the_frame_changes)
{
	enum { NARROW = 1311 };

	for (int k = 0; k < GFXROUNDS_MOST * POINTS * 2; k++)
	{
		const int r = k / 2 / POINTS + 1, point = k / 2 % POINTS, high = k % 2, fails = t_failures();
		const int first = r == 1 && point == IN_LOAD, over = r - 1 + (point == BETWEEN);
		gfxtimes_t kept;

		if ((point == IN_RESTART && r != GFXROUNDS_MOST) || (point == BETWEEN && r == GFXROUNDS_MOST))
		{
			continue;
		}
		SpeedWith(VIDGFX_PERFORMANCE, 8, 0);	/* Stock: a stop after any round that is over changes it, for the first look holds */
		SpeedGo(FOUR_ROUNDS, 8333, r, point);
		OPT_REQUIRE(Optimize_Running() && plays == r);
		*(high ? &viddef.height : &viddef.width) = high ? NARROW / 2 : NARROW;
		if (first)
		{
			SpeedGo(FOUR_ROUNDS, 8333, 2, IN_LOAD);
			OPT_REQUIRE(Optimize_Running());
			Optimize_StopSpeed();
			kept = SpeedKept();
			T_EQ_INT(kept.n, 1);
			T_EQ_INT(kept.w, high ? 2622 : NARROW);
			T_EQ_INT(kept.h, high ? NARROW / 2 : 1206);
			T_CHECK(fabs(SpeedMs(E_HALF, 0) - VidRules_GfxTime(E_HALF, FOUR_ROUNDS, kept.w, kept.h, 0)) < 0.05);
			T_EQ_INT(changes, 1);
		}
		else
		{
			/* the next look at it is a tick's, or a frame's */
			(k % 4 < 2 ? Optimize_TickAt : Optimize_FrameAt)(now_us);
			T_EQ_INT(Optimize_Running(), 0);
			T_EQ_INT(plays, r);
			kept = SpeedKept();
			T_EQ_INT(kept.n, over);
			T_CHECK(!over || (kept.w == 2622 && kept.h == 1206));
			for (int i = 0; i < over; i++)
			{
				T_CHECK(fabs(kept.t[i].ms - SpeedTime(kept.t[i].look, FOUR_ROUNDS)) < 0.05);
			}
			T_EQ_STR(Optimize_SpeedLast()->why, "the size of the picture changed");
			T_EQ_INT(Optimize_SpeedLast()->timed, over);
			T_EQ_INT(Optimize_SpeedLast()->cut, 1);
			T_EQ_INT(Optimize_SpeedLast()->change, 0);
			T_EQ_INT(changes, 0);
			SpeedUnchanged();
		}
		if (t_failures() != fails)
		{
			printf("  round %d, point %d, %s\n", r, point, high ? "height" : "width");
		}
		SpeedRestore();
	}
}

/* the same by a restart of the renderer that a round asks for, and starts in a mode that has waited. In the first round its
   frames are all of the new size, which the times have; in the last one the three before it have the old one */
TEST(optimize_speed_a_restart_changes_the_size)
{
	for (int last = 0; last < 2; last++)
	{
		gfxtimes_t kept;

		SpeedFresh(last ? "0" : "3", ca_active, false);
		restart_w = 1311;
		Cmd_ExecuteString("optimize speed");
		if (last)
		{
			SpeedGo(FOUR_ROUNDS, 8333, TO_THE_END, 0);
			T_EQ_INT(plays, GFXROUNDS_MOST);
			T_EQ_STR(Optimize_SpeedLast()->why, "the size of the picture changed");
		}
		else
		{
			SpeedGo(FOUR_ROUNDS, 8333, 2, IN_LOAD);
			OPT_REQUIRE(Optimize_Running());
			Optimize_StopSpeed();
		}
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(speed_restarts, 1);
		kept = SpeedKept();
		T_EQ_INT(kept.n, last ? GFXROUNDS_MOST - 1 : 1);
		T_EQ_INT(kept.w, last ? 2622 : 1311);
		T_CHECK(SpeedMs(R_HALF, 0) < 0);
		SpeedUnchanged();
		SpeedRestore();
	}
}

/* Quality with HDR, on a display that shows it as the measurement begins: its look is timed with HDR on, which only that round
   lends, and it is told so */
TEST(optimize_speed_times_quality_with_hdr)
{
	SpeedWith(VIDGFX_QUALITY, E_HALF, 1);
	SpeedGo(TWO_ROUNDS, 8333, 1, IN_ROUND);
	T_EQ_STR(Cvar_VariableString("r_hdr"), "0");
	use_hdr = 0;   /* the display changes: the rounds go on as they began */
	SpeedGo(TWO_ROUNDS, 8333, 2, IN_ROUND);
	OPT_REQUIRE(Optimize_Running() && plays == 2);
	T_EQ_STR(Cvar_VariableString("r_hdr"), "1");
	T_EQ_INT(looks[1], E_FULL);
	SpeedGo(TWO_ROUNDS, 8333, TO_THE_END, 0);
	T_CHECK(fabs(SpeedMs(E_FULL, 1) - VidRules_GfxTime(E_FULL, TWO_ROUNDS, 2622, 1206, 1)) < 0.05);
	T_CHECK(SpeedMs(E_FULL, 0) < 0);
	T_EQ_INT(change_look, E_FULL);
	SpeedRestore();
}

/* a preset picked while it measures is the one in use from then on: the next rounds are for it, and the change is its own */
TEST(optimize_speed_a_preset_picked_meanwhile)
{
	SpeedWith(VIDGFX_CUSTOM, -1, 0);
	SpeedGo(TWO_ROUNDS, 8333, 1, IN_ROUND);
	use_preset = VIDGFX_BALANCED;
	use_look = E_23;   /* 19.6 ms for 60 frames a second, which no other preset would have timed */
	SpeedGo(TWO_ROUNDS, 8333, 2, IN_WARM_UP);
	OPT_REQUIRE(Optimize_Running() && plays == 2);
	T_EQ_INT(looks[1], E_23);
	SpeedGo(TWO_ROUNDS, 8333, TO_THE_END, 0);
	T_EQ_INT(changes, 1);
	T_EQ_INT(change_look, E_HALF);
	T_EQ_INT(Optimize_SpeedLast()->change, -1);
	SpeedRestore();

	/* and picked in the last round: its look was timed before, and is too slow */
	SpeedWith(VIDGFX_CUSTOM, -1, 0);
	SpeedGo(TWO_ROUNDS, 8333, 2, IN_ROUND);
	OPT_REQUIRE(Optimize_Running() && plays == 2);
	use_preset = VIDGFX_PERFORMANCE;
	use_look = E_HALF;
	Optimize_StopSpeed();
	T_EQ_INT(changes, 1);
	T_EQ_INT(change_look, 8);
	SpeedRestore();
}

/* what ended it says whether the preset in use changes, whose own look was timed in the first round and is too slow: not where
   a server's or the demo's text may have, which would choose the moment, and not where another picture is shown by now. The
   times of the rounds that were over are kept in each case. The last two: a key, before the next tick could see either */
TEST(optimize_speed_what_ends_it_and_the_preset_in_use)
{
	enum { BY_KEY, BY_DEMO, BY_CLOCK, BY_SERVER, BY_TIMEDEMO, BY_VID_RESTART, BY_SIZE, SERVER_THEN_KEY, SIZE_THEN_KEY, WAYS };

	for (int way = 0; way < WAYS; way++)
	{
		const int fails = t_failures(), itself = way == BY_DEMO || way == BY_CLOCK, to = way <= BY_CLOCK;

		SpeedWith(VIDGFX_PERFORMANCE, E_HALF, 0);
		SpeedGo(TWO_ROUNDS, 8333, 2, IN_ROUND);
		OPT_REQUIRE(Optimize_Running() && plays == 2);
		switch (way)
		{
			case BY_KEY:
				Optimize_StopSpeed();
				break;
			case BY_DEMO:
				Optimize_DemoEnd();
				break;
			case BY_CLOCK:
				now_us += GFXROUNDS_ALL * 1000000LL;
				break;
			case BY_SERVER:
				Server("set r_metalfx_scale 0.34\n");
				break;
			case BY_TIMEDEMO:
				Cvar_Set("timedemo", "0");
				break;
			case BY_VID_RESTART:
				Cvar_Set("metal_presented", "90");
				Optimize_TickAt(now_us);
				Cvar_Set("metal_presented", "1");
				break;
			case BY_SIZE:
				viddef.width = 1311;
				break;
			case SERVER_THEN_KEY:
				Server("set r_metalfx_scale 0.34\n");
				T_EQ_INT(Optimize_StopSpeed(), 1);
				break;
			case SIZE_THEN_KEY:
				viddef.width = 1311;
				T_EQ_INT(Optimize_StopSpeed(), 1);
				break;
		}
		Optimize_TickAt(now_us);
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(SpeedKept().n, 1 + itself);
		T_EQ_INT(Optimize_SpeedLast()->timed, 1 + itself);
		T_EQ_INT(Optimize_SpeedLast()->cut, !itself);
		T_CHECK(Optimize_SpeedLast()->why[0]);
		T_EQ_INT(changes, to);
		T_EQ_INT(change_look, to ? 8 : -1);
		T_EQ_INT(Optimize_SpeedLast()->change, -to);
		if (!to)
		{
			SpeedUnchanged();
		}
		if (t_failures() != fails)
		{
			printf("  way %d\n", way);
		}
		SpeedRestore();
	}
}

/* a server's line that ends it itself, "menu_main" in the demo's text say, saves and changes nothing: it would own what is
   written. The same stop by the player's key does */
static void StopIt(void) { Optimize_StopSpeed(); }

TEST(optimize_speed_a_servers_line_keeps_nothing)
{
	Cmd_AddCommand("t_optstop", StopIt);
	for (int player = 0; player < 2; player++)
	{
		SpeedWith(VIDGFX_PERFORMANCE, E_HALF, 0);
		SpeedGo(TWO_ROUNDS, 8333, 1, BETWEEN);
		if (player)
		{
			Player("t_optstop\n");
		}
		else
		{
			Server("t_optstop\n");
		}
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(SpeedKept().n, player);
		T_EQ_INT(changes, player);
		T_EQ_INT(Optimize_SpeedLast()->timed, player);
		T_CHECK(!Cvar_ServerWrote(VIDGFX_SPEED_CVAR));
		SpeedRestore();
	}
	Cmd_RemoveCommand("t_optstop");
}

/* the end of the program keeps the times and changes no preset: nobody would see it happen */
TEST(optimize_speed_quit_changes_no_preset)
{
	SpeedWith(VIDGFX_PERFORMANCE, E_HALF, 0);
	SpeedGo(TWO_ROUNDS, 8333, 1, BETWEEN);
	Optimize_Shutdown(1);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(SpeedKept().n, 1);
	T_EQ_INT(changes, 0);
	SpeedUnchanged();
	SpeedRestore();
}

/* every way to stop it in the first round, and every refusal, changes nothing, a speed that was measured before included */
TEST(optimize_speed_stopped_changes_nothing)
{
	for (int way = 0; way < 6; way++)
	{
		SpeedFresh((way & 1) ? "3" : "1", ca_active, false);
		Cvar_Set(VIDGFX_SPEED_CVAR, SPEED_V2);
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
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), SPEED_V2);
		T_CHECK((way == 5) == !Optimize_SpeedLast()->why[0]);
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
	T_EQ_STR(Optimize_SpeedLast()->why, full);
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
		T_CHECK(Optimize_SpeedLast()->why[0]);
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

/* and none in the time of Ray traced, on a device that is a little too slow for it: no shorter time than it takes is saved, and
   Quality in use stays as it is */
TEST(optimize_speed_no_server_makes_ray_traced_faster)
{
	const float speed = 0.8f;	/* 29.4 ms for Ray traced at 1/2, which counts as 34.4 of 33.3, and 27.7 without some rays as 32.4 */

	for (int i = 0; i < (int)ARRLEN(traced_cvars) * 3; i++)
	{
		const int who = i % 3, fails = t_failures();	/* 0: nobody */
		const char *cvar = traced_cvars[i / 3];
		char zero[64];

		snprintf(zero, sizeof(zero), "set %s 0\n", cvar);
		SpeedFresh("0", ca_active, false);
		Cvar_Get(cvar, "1", CVAR_ARCHIVE);
		Optimize_SetPreset(InUse, Change);
		use_preset = VIDGFX_QUALITY;
		use_look = E_FULL;
		use_hdr = changes = 0;
		if (who == 1)
		{
			Server(zero);
			T_EQ_STR(Cvar_VariableString(cvar), "0");
		}
		Cmd_ExecuteString("optimize speed");
		OPT_REQUIRE(Optimize_Running());
		for (int round = 1; Optimize_Running() && round <= GFXROUNDS_MOST && looks[plays - 1] != R_HALF; round++)
		{
			SpeedGo(speed, 8333, round, IN_ROUND);
		}
		OPT_REQUIRE(Optimize_Running() && looks[plays - 1] == R_HALF);
		if (who == 2)
		{
			Server(zero);
		}
		SpeedGo(speed, 8333, TO_THE_END, 0);
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(changes, 0);
		if (who == 2)
		{
			T_CHECK(SpeedMs(R_HALF, 0) < 0);
			T_EQ_STR(Optimize_SpeedLast()->why, "a server's or the demo's text changed a setting");
		}
		else
		{
			T_CHECK(fabs(SpeedMs(R_HALF, 0) - SpeedTime(R_HALF, speed)) < 0.05);
		}
		T_EQ_STR(Cvar_VariableString(cvar), (who == 1) ? "0" : "1");	/* as it was before */
		SpeedRestore();
		if (t_failures() != fails)
		{
			printf("  %s, %d\n", cvar, who);
		}
	}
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
	{ "r_presentation", "held apart (Opt_HoldLight): at Stock or Enhanced as it is for an Enhanced look" },
	{ "r_md5 r_retexturing r_scale8bittextures r_validation r_nolerp_list r_lerp_list r_fixsurfsky gl1_intensity flushmap",
		"read as files load; the first two made no difference without Ray traced, where r_md5 was not measured" }, /* its rays hit other models */
	{ "r_mode r_customwidth r_customheight vid_fullscreen",
		"read as the renderer starts; a frame of another size ends the measurement (Opt_SizeChanged)" },
	{ "r_retro_filter r_retro_gamma", "Retro alone" },
	{ "r_rt_direct_exposure r_rt_direct_seed", "Ray traced has the same rays with any: the exposure comes after them, the seed picks the noise" },
	{ "r_2D_unfiltered r_videos_unfiltered metal_2d_sharp metal_colorspace metal_hud", "the 2D and the window" },
	{ "vid_gamma gl1_overbrightbits gl1_minlight r_modulate r_hdr_peak r_hdr_headroom", "colours, the same work, for Ray traced too" },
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
		"read as the renderer starts or opens its window, and r_msaa_samples not by Metal" },
	{ "vid_gl3_taken", "a mark, read once as the engine starts" },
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
		/* before a frame of it was drawn: nothing was timed, nothing is saved, and this is the reason that is kept */
		T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), "");
		T_EQ_STR(Optimize_SpeedLast()->why, "the demo ended");
		T_EQ_INT(Optimize_SpeedLast()->timed, 0);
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

/* what the screen says while it measures, and at no other time: the round, and under it how to stop it, "a tap" where the
   row's help line says it too. In each round and on each platform both lines fit where SCR_DrawOptimize draws them on the
   narrowest picture, 320 wide: letters of 8 from 8 on */
TEST(optimize_speed_says_how_to_stop_it)
{
	const vidplat_t built = VidRules_Platform();

	SpeedFresh("0", ca_active, false);
	T_CHECK(!M_OptimizeText(0) && !M_OptimizeText(1));
	Cmd_ExecuteString("optimize speed");
	OPT_REQUIRE(Optimize_Running());
	for (int r = 1; r <= GFXROUNDS_MOST; r++)
	{
		SpeedGo(FOUR_ROUNDS, 8333, r, IN_LOAD);
		OPT_REQUIRE(Optimize_Running() && plays == r);
		for (int p = 0; p < VIDPLAT_COUNT; p++)
		{
			VidRules_SetPlatform((vidplat_t)p);
			T_EQ_STR(M_OptimizeText(0), va("measuring, round %d of 4 at most", r));
			T_EQ_STR(M_OptimizeText(1), (p == VIDPLAT_MAC) ? "Esc or menu stops it" : "a tap or menu stops it");
			T_CHECK(!M_OptimizeText(2) && !M_OptimizeText(-1));
			for (int line = 0; line < 2; line++)
			{
				T_CHECK(8 + 8 * strlen(M_OptimizeText(line)) <= 320);
			}
		}
		VidRules_SetPlatform(built);
	}
	Optimize_StopSpeed();
	T_CHECK(!M_OptimizeText(0) && !M_OptimizeText(1));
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
	const double expected = VidRules_GfxTime(VIDGFX_SPEED_LOOK, 1, 2622, 1206, 0);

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
	T_CHECK(fabs(SpeedMs(E_HALF, 0) - 4 * expected) < 0.002);
	SpeedRestore();
}

/* a demo that goes on in another level: what was timed before it counts, and nothing of the level's load */
TEST(optimize_speed_ends_with_the_demos_first_level)
{
	const double expected = VidRules_GfxTime(VIDGFX_SPEED_LOOK, 1, 2622, 1206, 0);

	SpeedFresh("0", ca_active, false);
	Cmd_ExecuteString("optimize speed");
	SpeedFrames(59, 16667, 40 * expected);
	SpeedFrames(100, 16667, 4 * expected);
	OPT_REQUIRE(Optimize_Running() && plays == 1);
	cl_serverdata_count++;
	SpeedFrames(2, 16667, 400 * expected);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(plays, 1);   /* no round follows: the demo has no such level at its start */
	T_CHECK(fabs(SpeedMs(E_HALF, 0) - 4 * expected) < 0.002);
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
	SpeedFrames(150, 16667, 10);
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
enum { END_RESULT, END_CANCEL, END_RESET, END_ERROR, END_QUIT, END_QUIT_LATER, END_NUM };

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
	if (end == END_QUIT_LATER)
	{
		CfgFrames(200);   /* another round, with another look lent */
		T_EQ_INT(plays, 2);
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
	if (end == END_QUIT || end == END_QUIT_LATER)
	{
		Optimize_Shutdown(1);
	}
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(Cvar_VariableString(VIDGFX_SPEED_CVAR)[0] != 0, end == END_RESULT || end == END_QUIT_LATER);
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
