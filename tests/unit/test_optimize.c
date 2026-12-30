/*
 * The settings optimizer's command (TASK203, src/client/menu/optimize.c;
 * docs/plans/settings-optimizer.md, section 5) on the real cvar, command
 * and preset code, with the demo playback replaced: a run publishes each
 * candidate as the B side and writes no tuning cvar, saves the result as
 * a preset and makes it B; cancel and each failure put back the B side
 * and A/B state; the demo name is refused as a download path is.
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
#include "../../src/client/menu/header/optsearch.h"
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
static const char *fast_when = "r_rt_ao=0;";
static long long now_us = 1000000;
static char before[32][64];
static int demo_end;           /* what SV_DemoEnd says of the demo that just ended */
static int err_in_play;        /* Play raises an error, as SV_Map's ERR_DROP does */
static int frame_in_play;      /* Play draws one frame of the old game first, as SV_Map's loading plaque does */
static jmp_buf err_jump;

static int
DemoEnd(void)
{
	return demo_end;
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
	demo_end = DEMOEND_NONE;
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
	Cvar_Get("r_hdr_headroom", "2", 0);
	Cvar_Get("timedemo", "0", 0);
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_metalfx_scale", "0.75");
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		snprintf(before[i], sizeof(before[i]), "%s", Cvar_VariableString(VidRules_PresetCvar(i, NULL)));
	}
	RTPreset_SetDir(t_tmpdir());
	Optimize_SetHooks(Play, Exists);
	Optimize_SetClock(Clock);
	Optimize_SetDemoEnd(DemoEnd);
	Optimize_Init();   /* the cvars at their defaults on the fresh table; the command once */
	plays = 0;
	demo_exists = 1;
	drop_in_play = 0;
	err_in_play = 0;
	frame_in_play = 0;
	demo_end = DEMOEND_NONE;
	fast_when = "r_rt_ao=0;";
}

static void
Restore(void)
{
	const rtpreset_state_t a = { 0 };

	/* the tests after this file start with no run and on A */
	if (Optimize_Running())
	{
		Cmd_ExecuteString("optimize cancel");
	}
	RTPreset_SetState(&a);
	Optimize_SetHooks(NULL, NULL);
	Optimize_SetClock(NULL);
	Optimize_SetDemoEnd(NULL);
	/* the result a failure saved under the default name: the tests after this one start without it */
	{
		char path[MAX_OSPATH];

		snprintf(path, sizeof(path), "%s/presets/rt-optimized.cfg", t_tmpdir());
		remove(path);
	}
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
CheckNoTuningCvarWritten(void)
{
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		T_EQ_STR(Cvar_VariableString(VidRules_PresetCvar(i, NULL)), before[i]);
	}
}

/* n frames of a demo still playing, each client frame ticked as CL_Frame does; fast when B holds fast_when */
static void
Frames(int n)
{
	const int fast = strstr(Cvar_VariableString("r_rt_ab"), fast_when) != NULL;

	for (int i = 0; i < n; i++)
	{
		now_us += fast ? 10000 : 30000;
		Optimize_TickAt(now_us);
		Optimize_FrameAt(now_us);
		CheckNoTuningCvarWritten();
	}
}

/* plays one demo of n frames to its end */
static void
Demo(int n)
{
	Frames(n);
	demo_end = DEMOEND_MARKER;   /* it reached its end marker */
	Optimize_DemoEnd();
	Cbuf_Execute();
}

static int
FileExists(const char *name)
{
	char path[MAX_OSPATH];
	FILE *f;

	snprintf(path, sizeof(path), "%s/presets/rt-%s.cfg", t_tmpdir(), name);
	if (!(f = fopen(path, "r")))
	{
		return 0;
	}
	fclose(f);
	return 1;
}

TEST(optimize_run_writes_no_tuning_cvar)
{
	int guard = 0;

	Fresh();
	Cvar_Set("optimize_rounds", "6");
	Cvar_Set("optimize_warmup", "0");
	drop_in_play = 1;   /* a game on: the play ends it first */
	Cmd_ExecuteString("optimize run best");
	drop_in_play = 0;
	T_CONSOLE_HAS("ends the current game");
	OPT_REQUIRE(plays == 1);
	T_EQ_STR(played, "demo1.dm2");
	T_EQ_STR(Cvar_VariableString("optimize_state"), "2");   /* the probe */
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: preset optimize|", 19) == 0);
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
	T_CHECK(FileExists("before-optimize"));
	CheckNoTuningCvarWritten();

	/* the disconnect inside the play was the game the benchmark ended */
	T_EQ_INT(Optimize_Running(), 1);

	while (Optimize_Running() && guard++ < 20)
	{
		Demo(100);
	}
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(guard <= 9);   /* the probe, your settings and at most six trials */
	T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
	T_EQ_STR(Cvar_VariableString("timedemo"), "0");
	T_CHECK(FileExists("best"));
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: preset best|", 15) == 0);
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_ao=0;") != NULL);
	T_CONSOLE_HAS("result:");
	CheckNoTuningCvarWritten();

	/* report prints it again; undo puts back the B side from before the run */
	Cmd_ExecuteString("optimize report");
	T_CONSOLE_HAS("result:");
	Cmd_ExecuteString("optimize undo");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	CheckNoTuningCvarWritten();
	Restore();
}

TEST(optimize_cancel_restores_b_side)
{
	Fresh();
	RTPreset_AB();   /* B: stock, before the run */
	OPT_REQUIRE(strncmp(Cvar_VariableString("r_rt_ab"), "B: stock|", 9) == 0);
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(Optimize_Running(), 1);
	Demo(100);   /* the probe */
	T_EQ_STR(Cvar_VariableString("optimize_state"), "1");
	Cmd_ExecuteString("optimize cancel");
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: stock|", 9) == 0);
	T_EQ_STR(RTPreset_Side(), "B: stock");
	T_EQ_STR(Cvar_VariableString("timedemo"), "0");
	CheckNoTuningCvarWritten();
	RTPreset_AB();
	Restore();
}

TEST(optimize_failed_trial_restores_b_side)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	Demo(100);    /* the probe */
	Demo(100);    /* your settings (TASK338) */
	Demo(10);     /* a disconnect before the demo's end */
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("before the demo's end");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
	CheckNoTuningCvarWritten();

	/* the renderer changed */
	Cmd_ExecuteString("optimize run");
	Demo(100);
	Demo(100);   /* your settings (TASK338) */
	Cvar_Set("vid_renderer", "mylib");
	Demo(100);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("the renderer changed");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	CheckNoTuningCvarWritten();

	/* the time cap */
	Cvar_Set("vid_renderer", "metal");
	Cvar_Set("optimize_seconds", "10");
	Cmd_ExecuteString("optimize run");
	Demo(400);    /* 12 s of frames: past the cap */
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("the time cap");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	CheckNoTuningCvarWritten();
	Restore();
}

/* a demo that brings no frame (its map not installed, or not a demo): the run fails, it does not wait */
TEST(optimize_demo_without_frames_fails)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	OPT_REQUIRE(Optimize_Running());
	Optimize_DemoEnd();   /* the demo failed before its first frame */
	Optimize_DemoEnd();
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("no frame drawn");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_STR(Cvar_VariableString("timedemo"), "0");
	CheckNoTuningCvarWritten();

	/* a trial's demo that draws none fails the same way, with the best so far reported */
	t_console_reset();
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	Demo(100);   /* trial 1 */
	OPT_REQUIRE(Optimize_Running());
	Optimize_DemoEnd();
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("no frame drawn");
	T_CONSOLE_HAS("closest:");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	Restore();
}

/* an error inside the play call (SV_Map's ERR_DROP, "failed to load game DLL") jumps out of it: the next tick
   fails the run with its own reason, B, the A/B state and timedemo back, and not at the time cap (TASK207) */
TEST(optimize_error_in_play_fails_at_next_tick)
{
	Fresh();
	err_in_play = 1;
	if (!setjmp(err_jump))
	{
		Cmd_ExecuteString("optimize run");
		T_REQUIRE(0);   /* Play jumps out */
	}
	Cbuf_ResetSource();   /* as Com_Error does: the line that ran is over, for the tests after this one too (FIX443) */
	/* Com_Error's CL_Drop: a disconnect inside the unfinished play call, with no frame drawn */
	Optimize_DemoEnd();
	OPT_REQUIRE(Optimize_Running());
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("an error inside the play");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_STR(Cvar_VariableString("timedemo"), "0");
	CheckNoTuningCvarWritten();
	Restore();
}

/* the same error after the loading plaque drew a frame of the old game inside the call: CL_Drop's disconnect does
   not take that frame as the probe (TASK207) */
TEST(optimize_error_in_play_after_a_frame)
{
	Fresh();
	err_in_play = frame_in_play = 1;
	if (!setjmp(err_jump))
	{
		Cmd_ExecuteString("optimize run");
		T_REQUIRE(0);   /* Play jumps out */
	}
	Cbuf_ResetSource();   /* as Com_Error does */
	demo_end = DEMOEND_MARKER;   /* whatever the demo before it left */
	Optimize_DemoEnd();
	OPT_REQUIRE(Optimize_Running());
	T_EQ_STR(Cvar_VariableString("optimize_state"), "2");
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("an error inside the play");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_STR(Cvar_VariableString("timedemo"), "0");
	Restore();
}

/* a frame with the count of the game the run began in */
static void
OldFrameAt(long long us)
{
	cl_serverdata_count--;
	Optimize_FrameAt(us);
	cl_serverdata_count++;
}

/* a frame of the old game, drawn before the demo's own serverdata, is not in the probe's count (TASK207) */
TEST(optimize_old_game_frames_not_counted)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	OPT_REQUIRE(Optimize_Running());
	for (int i = 0; i < 20; i++)
	{
		now_us += 30000;
		OldFrameAt(now_us);   /* the game the run began in */
	}
	Demo(100);   /* the probe: 100 frames of the demo */
	Demo(100);   /* your settings (TASK338) */
	Demo(100);   /* a trial of 100: against a probe of 120 it would look cut short */
	T_EQ_INT(Optimize_Running(), 1);
	Restore();
}

/* only a frame of the old game was drawn, inside the play (the loading plaque's), and none of the demo: the run
   fails, it does not take that frame as the whole probe (TASK207) */
TEST(optimize_probe_of_old_frames_only)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	now_us += 30000;
	OldFrameAt(now_us);   /* the old game's, and no frame of the demo */
	demo_end = DEMOEND_MARKER;
	Optimize_DemoEnd();
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("no frame drawn");
	Restore();
}

/* a run started from the menu while a demo plays: the plaque draws one frame of the old game inside the play, and the
   probe is the demo's own frames, those after its last serverdata when it has several (TASK207) */
TEST(optimize_menu_start_counts_the_demos_last_segment)
{
	Fresh();
	frame_in_play = 1;
	Cmd_ExecuteString("optimize run");
	frame_in_play = 0;   /* a trial's play starts disconnected: no plaque */
	Frames(50);
	cl_serverdata_count++;   /* recorded across a level change */
	Demo(100);   /* the probe: 100, not 150 */
	Demo(100);
	T_EQ_INT(Optimize_Running(), 1);
	Demo(80);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("before the demo's end");
	Restore();
}

/* a demo cut short is no probe and no trial: stopped in the probe, the play of your settings (TASK338), the first
   trial or a later one, by a disconnect or by the file's end, the run fails with its reason, B, the A/B state and
   timedemo back (TASK207, TASK255) */
TEST(optimize_stop_in_probe_or_trial_restores)
{
	static const struct
	{
		int end;
		const char *why;
	} cut[] = {
		{ DEMOEND_NONE, "stopped: a disconnect came before the demo's end" },
		{ DEMOEND_CUT, "stopped: the demo file ended before its end marker" },
	};

	for (int c = 0; c < 2; c++)
	{
		for (int done = 0; done < 4; done++)
		{
			Fresh();
			RTPreset_AB();   /* B: stock, before the run */
			OPT_REQUIRE(!strcmp(RTPreset_Side(), "B: stock"));
			t_console_reset();
			Cmd_ExecuteString("optimize run");
			for (int i = 0; i < done; i++)
			{
				Demo(100);
			}
			OPT_REQUIRE(Optimize_Running());
			T_EQ_STR(Cvar_VariableString("optimize_state"), done ? "1" : "2");
			Frames(100);
			demo_end = cut[c].end;
			Optimize_DemoEnd();
			T_EQ_INT(Optimize_Running(), 0);
			T_CONSOLE_HAS(cut[c].why);
			T_EQ_INT(plays, done + 1);
			T_EQ_STR(RTPreset_Side(), "B: stock");
			T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: stock|", 9) == 0);
			T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
			T_EQ_STR(Cvar_VariableString("timedemo"), "0");
			CheckNoTuningCvarWritten();
			RTPreset_AB();
			Restore();
		}
	}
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

/* each play forgets how the demo before it ended, on the server's own SV_DemoEnd: a disconnect in the probe or in a
   trial is not read as that demo's end marker (TASK207) */
TEST(optimize_play_resets_the_servers_demo_end)
{
	for (int done = 0; done < 2; done++)
	{
		Fresh();
		Optimize_SetDemoEnd(NULL);   /* the engine's */
		t_console_reset();
		ServerDemoToMarker();        /* the attract loop's demo, before the run */
		Cmd_ExecuteString("optimize run");
		if (done)
		{
			Frames(100);
			ServerDemoToMarker();    /* the probe ends at its marker */
			Optimize_DemoEnd();
			Cbuf_Execute();
			OPT_REQUIRE(plays == 2);
		}
		OPT_REQUIRE(Optimize_Running());
		T_EQ_INT(SV_DemoEnd(), DEMOEND_NONE);
		Frames(100);
		Optimize_DemoEnd();          /* a disconnect: the server says nothing */
		T_EQ_INT(Optimize_Running(), 0);
		T_CONSOLE_HAS("stopped: a disconnect came before the demo's end");
		Restore();
	}
}

/* a trial shorter than optimize_warmup still reports a present rate: both measurements use the capped warm-up (TASK207) */
TEST(optimize_short_trial_reports_presented)
{
	Fresh();
	fast_when = "";   /* every frame 10 ms: 100 frames are 1 s, inside the 2 s warm-up */
	Cvar_Get("metal_presented", "0", 0);
	Cvar_Set("metal_presented", "0");
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	for (int i = 1; i <= 100; i++)
	{
		Cvar_Set("metal_presented", va("%d", i));
		Frames(1);
	}
	demo_end = DEMOEND_MARKER;
	Optimize_DemoEnd();
	Cbuf_Execute();
	T_CONSOLE_HAS("trial 1:");
	{
		/* the trial's line: your settings' (TASK338) played with no present count */
		const char *t1 = strstr(t_console(), "trial 1:");
		const char *eol = t1 ? strchr(t1, '\n') : NULL;
		const char *zero = t1 ? strstr(t1, "presented 0.0 fps") : NULL;

		T_CHECK(t1 && (!zero || (eol && zero > eol)));
	}
	Restore();
}

/* a trial between 1x and 2x the warm-up: the present rate's window starts at the frame the statistics' does (TASK207) */
TEST(optimize_present_window_matches_stats)
{
	Fresh();
	fast_when = "";   /* every frame 10 ms: 250 frames are 2.5 s, warm-up 2 s capped to 1.25 s */
	Cvar_Get("metal_presented", "0", 0);
	Cvar_Set("metal_presented", "0");
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	/* frames 0..249. The capped window starts at frame 124 (the first past 1.25 s is 125) and ends at 249.
	   metal_presented rises by 3 a frame over frames 125 to 200 and by 1 a frame elsewhere: the capped window
	   reads (76 * 3 + 49) / 1.25 s = 221.6 fps; one that began at the uncapped 2 s (frame 201) would read 100.0 */
	for (int i = 0, p = 0; i < 250; i++)
	{
		p += (i >= 125 && i <= 200) ? 3 : 1;
		Cvar_Set("metal_presented", va("%d", p));
		Frames(1);
	}
	demo_end = DEMOEND_MARKER;
	Optimize_DemoEnd();
	Cbuf_Execute();
	T_CONSOLE_HAS("presented 221.6 fps");
	Restore();
}

/* a trial's demo that ended before its end marker is no full trial, whatever its frame count (TASK207) */
TEST(optimize_cut_short_demo_fails)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	Frames(100);
	demo_end = DEMOEND_CUT;   /* the file ended before the marker */
	Optimize_DemoEnd();
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("end marker");

	t_console_reset();
	Cmd_ExecuteString("optimize run");
	Demo(100);
	Demo(100);   /* your settings (TASK338) */
	Frames(100);
	demo_end = DEMOEND_NONE;   /* a player disconnect, or the demo's own text */
	Optimize_DemoEnd();
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("before the demo's end");
	Restore();
}

/* a trial shorter than the warm-up (a fast configuration: found by the real run, TASK207) is measured, not failed */
TEST(optimize_trial_shorter_than_warmup)
{
	Fresh();
	fast_when = "";   /* every candidate is fast: 100 frames of 10 ms, 1 s, against the default 2 s warm-up */
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	Demo(100);   /* trial 1 */
	T_CONSOLE_HAS("trial 1:");
	T_EQ_INT(strstr(t_console(), "no frame was left") != NULL, 0);
	Restore();
}

/* a failure after a trial reports the best so far: its line, its limit and what it gave up */
TEST(optimize_failure_reports_best_so_far)
{
	Fresh();
	Cvar_Set("optimize_warmup", "0");
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	Demo(100);   /* trial 1, slow: misses */
	Demo(100);   /* trial 2 */
	Demo(100);   /* trial 3: none has met the target */
	OPT_REQUIRE(Optimize_Running());
	Demo(10);    /* a disconnect before the demo's end */
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("before the demo's end");
	T_CONSOLE_HAS("closest: 30.0 ms against 16.7 ms (trial ");
	T_CONSOLE_HAS("limit: the run stopped before the search ended: a disconnect");
	T_CONSOLE_HAS("stopped before the search ended: a disconnect came before the demo's end");
	t_console_reset();
	Cmd_ExecuteString("optimize report");
	T_CONSOLE_HAS("closest:");
	T_CONSOLE_HAS("stopped before the search ended");
	CheckNoTuningCvarWritten();
	Restore();
}

/* the time cap counts from the command and is checked on every client frame, with no frame drawn */
TEST(optimize_time_cap_without_frames)
{
	Fresh();
	Cvar_Set("optimize_seconds", "10");
	Cmd_ExecuteString("optimize run");
	OPT_REQUIRE(Optimize_Running());
	Optimize_TickAt(now_us + 9000000);
	T_EQ_INT(Optimize_Running(), 1);
	Optimize_TickAt(now_us + 11000000);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("the time cap");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_STR(Cvar_VariableString("timedemo"), "0");
	T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
	CheckNoTuningCvarWritten();
	Restore();
}

/* the player's timedemo waits for the end of the run, and each line that sets one not in force says so (FIX483) */
TEST(optimize_timedemo_line_is_answered)
{
	static char *const lines[] = {"timedemo 0", "set timedemo 0", "set timedemo 0 a", "reset timedemo",
		"toggle timedemo", "toggle timedemo", "timedemo 1", "timedemo 2", "timedemo 2"};
	static const char says[] = "111101011";	/* a toggle counts from the own 0, and the 1 that it chooses is in force (FIX549) */

	Fresh();   /* timedemo 0, the default: the first four change no value */
	Cmd_ExecuteString("optimize run");
	for (int i = 0; i < (int)ARRLEN(lines); i++)
	{
		t_console_reset();
		Cmd_ExecuteString(lines[i]);
		if (!strstr(t_console(), "timedemo is in use") != (says[i] == '0'))
		{
			t_fail(__FILE__, __LINE__, "%s, in a run, prints: \"%s\"", lines[i], t_console());
		}
	}
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
	Cmd_ExecuteString("optimize cancel");
	T_EQ_STR(Cvar_VariableString("timedemo"), "2");
	Restore();
}

/* timedemo reset while a run is on (CL_FixCvarCheats in multiplayer, or the demo's text): the run fails */
TEST(optimize_timedemo_reset_fails)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	Cvar_Set("timedemo", "0");   /* before the probe's first frame */
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("timedemo is not 1");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");

	t_console_reset();
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	Demo(100);   /* trial 1 */
	Frames(40);  /* trial 2, playing */
	OPT_REQUIRE(Optimize_Running());
	Cvar_Set("timedemo", "0");
	Frames(1);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("timedemo is not 1");
	T_CONSOLE_HAS("stopped before the search ended: timedemo is not 1");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_STR(Cvar_VariableString("timedemo"), "0");
	CheckNoTuningCvarWritten();
	Restore();
}

/* a vid_restart mid-run: the renderer's presented count goes back, and the trial fails */
TEST(optimize_vid_restart_fails)
{
	Fresh();
	Cvar_Get("metal_presented", "0", 0);
	Cvar_Set("metal_presented", "5000");   /* a stale count from a renderer before this run */
	Cmd_ExecuteString("optimize run");
	Cvar_Set("metal_presented", "300");    /* the renderer's real count: not a restart */
	Demo(100);
	Demo(100);   /* your settings (TASK338) */
	OPT_REQUIRE(Optimize_Running());
	Cvar_Set("metal_presented", "420");
	Frames(20);  /* trial 1, playing */
	T_EQ_INT(Optimize_Running(), 1);
	Cvar_Set("metal_presented", "2");      /* the renderer started again */
	Frames(1);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("the renderer changed");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	CheckNoTuningCvarWritten();
	Restore();
}

/* a restart before the run's first counted frame (the menu's pages restart the renderer as they close, TASK335) is
   none of its frames; the old renderer has drawn the loading plaque by then. Between two plays it still fails. */
TEST(optimize_restart_before_the_first_frame)
{
	Fresh();
	Cvar_Get("metal_presented", "0", 0);
	Cmd_ExecuteString("optimize run");
	Cvar_Set("metal_presented", "4000");   /* the loading plaque's frame, by the old renderer */
	Optimize_TickAt(now_us);
	Cvar_Set("metal_presented", "1");      /* the new one's first */
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	Demo(100);
	T_EQ_INT(Optimize_Running(), 1);
	Cvar_Set("metal_presented", "0");      /* the play of your settings, before its first frame */
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("the renderer changed");
	Restore();
}

/* the demo removed between trials: the next play is refused and the run fails */
TEST(optimize_demo_removed_between_trials)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	OPT_REQUIRE(plays == 1);
	demo_exists = 0;
	Demo(100);   /* the probe ends and queues the first trial */
	T_EQ_INT(plays, 1);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("demos/demo1.dm2 is missing");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	Restore();
}

/* a timedemo draws about the probe's count: a few frames fewer is not a disconnect (N4) */
TEST(optimize_frame_count_tolerance)
{
	Fresh();
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe */
	Demo(95);
	T_EQ_INT(Optimize_Running(), 1);
	Demo(85);
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("before the demo's end");
	Restore();
}

/* the probe's cost hints as ref_metal writes them (rm_rt_cost_format): the switches go dearest first */
TEST(optimize_reads_cost_hints)
{
	Fresh();
	Cvar_Set("optimize_rank", "rt");
	Cvar_Set("optimize_warmup", "0");
	fast_when = "r_rt_sun=0;";
	Cmd_ExecuteString("optimize run");
	Cvar_Get("metal_rt_cost", "", 0);
	Cvar_Set("metal_rt_cost", "shadows=0.100 sun=5.000 ao=0.200 water=0.300");
	for (int guard = 0; Optimize_Running() && guard < 20; guard++)
	{
		Demo(100);
	}
	T_EQ_INT(Optimize_Running(), 0);
	T_CONSOLE_HAS("result:");
	T_CONSOLE_HAS("the probe's cost hints: shadows=0.100 sun=5.000 ao=0.200 water=0.300");
	/* sun, the dearest by the hints, is given up first; without them ao goes first */
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_sun=0;") != NULL);
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_ao=1;") != NULL);
	CheckNoTuningCvarWritten();
	Restore();
}

/* hints out of range are not used, and the console says so */
TEST(optimize_refuses_cost_hints_out_of_range)
{
	Fresh();
	Cvar_Set("optimize_rank", "rt");
	Cvar_Set("optimize_warmup", "0");
	Cmd_ExecuteString("optimize run");
	Cvar_Get("metal_rt_cost", "", 0);
	Cvar_Set("metal_rt_cost", "shadows=0.100 sun=-5.000 ao=0.200 water=0.300");
	Demo(100);
	T_CONSOLE_HAS("the probe gave no cost hints");
	Cmd_ExecuteString("optimize cancel");
	Restore();
}

TEST(optimize_refuses)
{
	static const char *const bad[] = {
		"../demo1.dm2", "/abs.dm2", ".hidden.dm2", "c:demo.dm2", "a\\b.dm2", "demo1.dm2;quit",
		"demo1.dm2\nquit", "demo 1.dm2", "demo1.dm2\"", "demo1.so", "", "demo1"
	};

	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		if (!Optimize_DemoError(bad[i]))
		{
			t_fail(__FILE__, __LINE__, "the demo \"%s\" is accepted", bad[i]);
		}
	}
	T_CHECK(Optimize_DemoError("demo1.dm2") == NULL);
	T_CHECK(Optimize_DemoError("sub/demo2.dm2") == NULL);

	Fresh();
	Cvar_Set("optimize_demo", "../x.dm2");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	T_CONSOLE_HAS("refused");
	Cvar_Set("optimize_demo", "demo1.dm2");

	demo_exists = 0;
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	T_CONSOLE_HAS("missing");
	demo_exists = 1;

	Cvar_Set("optimize_rank", "rt rt");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	Cvar_Set("optimize_rank", "rt");
	Cvar_Set("optimize_target", "fast");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	Cvar_Set("optimize_target", "60");
	Cmd_ExecuteString("optimize run ../escape");
	T_EQ_INT(plays, 0);

	/* the undo copy's name is not a result's (N3) */
	t_console_reset();
	Cmd_ExecuteString("optimize run before-optimize");
	T_EQ_INT(plays, 0);
	T_CONSOLE_HAS("optimize undo puts back");
	Cmd_ExecuteString("optimize run Before-Optimize");
	T_EQ_INT(plays, 0);

	/* not a number: refused before the clamp (N4) */
	Cvar_Set("optimize_rounds", "nan");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	Cvar_Set("optimize_rounds", "10");
	Cvar_Set("optimize_seconds", "inf");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	Cvar_Set("optimize_seconds", "300");
	Cvar_Set("optimize_warmup", "nan");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	Cvar_Set("optimize_warmup", "2");

	Cvar_Set("vid_renderer", "mylib");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	T_CONSOLE_HAS("the optimizer turns the Metal renderer's settings");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_INT(Optimize_Running(), 0);

	/* TASK335: the renderer that runs decides, not an archived name (a static build keeps it) */
	Q_strlcpy(vid_loaded_renderer, "mylib", sizeof(vid_loaded_renderer));
	Cvar_Set("vid_renderer", "metal");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 0);
	Q_strlcpy(vid_loaded_renderer, "metal", sizeof(vid_loaded_renderer));
	Cvar_Set("vid_renderer", "vk");
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(plays, 1);
	T_EQ_INT(Optimize_Running(), 1);
	Demo(100);
	T_EQ_INT(Optimize_Running(), 1);
	Cmd_ExecuteString("optimize cancel");
	vid_loaded_renderer[0] = '\0';
	Cvar_Set("vid_renderer", "metal");

	/* optimize_state is the client's: the console may not set it */
	Cmd_ExecuteString("set optimize_state 1");
	T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
	CheckNoTuningCvarWritten();
	Restore();
}

/*
 * TASK332: the result screen. A run from the menu shows it on the next tick after it ends, never inside the
 * disconnect; a run from the console does not. Leaving it any way but keep puts back the state before the run.
 */
static int shows;

static void
Show(void)
{
	shows++;
}

/* a whole run of fast trials to its result */
static void
RunToEnd(void)
{
	int guard = 0;

	Cvar_Set("optimize_rounds", "6");
	Cvar_Set("optimize_warmup", "0");
	Cmd_ExecuteString("optimize run best");
	while (Optimize_Running() && guard++ < 20)
	{
		Demo(100);
	}
}

TEST(optimize_menu_run_shows_its_result)
{
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	const rtpreset_state_t stock = { 1 };
	char l[8][VIDOPTRES_LINELEN];
	int n;

	Fresh();
	shows = 0;
	Optimize_SetShow(Show);
	T_EQ_INT(Optimize_View(&in, b, a), 0);
	T_EQ_INT(in.outcome, VIDOPTRES_NONE);

	/* a console run: no screen */
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 0);

	/* the menu's run: the screen on the next tick, once; while it runs, the trial and the cap */
	RTPreset_SetState(&stock);   /* B: stock in use before the run */
	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run best");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	Frames(5);
	n = Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_RUNNING);
	T_EQ_INT(in.trial, 1);
	T_EQ_INT(in.rounds, 6);
	T_EQ_INT(shows, 0);
	while (Optimize_Running())
	{
		Demo(100);
	}
	T_EQ_INT(shows, 0);   /* not inside the disconnect, which closes every menu */
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 1);
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 1);

	/* what it shows: met, the start and the result, the rows it changes, the result in use */
	n = Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_MET);
	T_CHECK(in.start_ms > in.result_ms && in.result_ms > 0);
	T_EQ_INT(in.side, 1);
	T_EQ_INT(n, VidRules_PresetNum());
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 8), in.nchanges);
	T_CHECK(in.nchanges >= 1);
	T_EQ_STR(l[0], "ambient occlusion: on -> off");

	/* flip and back: the state before the run, no tuning cvar written */
	T_EQ_INT(Optimize_Choose(OPTCHOICE_FLIP), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	Optimize_View(&in, b, a);
	T_EQ_INT(in.side, 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: stock|", 9) == 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 0);   /* once */
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 0);   /* nothing on B to keep */
	CheckNoTuningCvarWritten();

	/* opened again: the result on B again; keep writes it and puts B back */
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: preset best|", 15) == 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: stock|", 9) == 0);
	Optimize_View(&in, b, a);
	T_EQ_INT(in.kept, 1);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 0);   /* kept: not put on B again */
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 0);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");

	Cvar_Set("r_rt_ao", "1");
	Optimize_SetShow(NULL);
	Restore();
}

/* FIX449: Ray traced runs its own scaler in a smaller view, so a result of a smaller view, kept, leaves the player's r_metalfx */
TEST(optimize_ray_traced_keeps_your_scaler)
{
	int guard = 0;

	Fresh();
	Cvar_Get("r_presentation", "0", 0);
	Cvar_Set("r_presentation", "3");
	Cvar_Set("r_metalfx", "3");
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		snprintf(before[i], sizeof(before[i]), "%s", Cvar_VariableString(VidRules_PresetCvar(i, NULL)));
	}
	fast_when = "r_metalfx_scale=0.34;";
	Cvar_Set("optimize_rank", "upscale resolution");
	Cvar_Set("optimize_rounds", "10");
	Cvar_Set("optimize_warmup", "0");
	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run best");
	while (Optimize_Running() && guard++ < 20)
	{
		Demo(100);
	}
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
	T_EQ_STR(Cvar_VariableString("r_metalfx"), "3");
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.34");
	Restore();
}

/* a fit turns the size of the view alone, step by step as a run with that one word in the player's rank does, and leaves
   the rank as it is, also one that no run takes. The next run is an ordinary one, also after a fit that was refused (TASK379) */
TEST(optimize_a_fit_leaves_the_rank_alone)
{
	char steps[2][4096] = { "", "" };

	Fresh();
	fast_when = "r_metalfx_scale=0.34;";
	Cvar_Set("optimize_rounds", "10");
	Cvar_Set("optimize_warmup", "0");
	for (int fit = 0; fit < 2; fit++)
	{
		const char *rank = fit ? "no rank" : "resolution";

		Cvar_Set("optimize_rank", rank);
		(fit ? Optimize_FitFromMenu : Optimize_FromMenu)();
		Cmd_ExecuteString("optimize run fitted");
		OPT_REQUIRE(Optimize_Running());
		for (int guard = 0; Optimize_Running() && guard < 20; guard++)
		{
			Q_strlcat(steps[fit], va("%s|", Cvar_VariableString("r_rt_ab")), sizeof(steps[fit]));
			T_EQ_STR(Cvar_VariableString("optimize_rank"), rank);
			Demo(100);
		}
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
	}
	T_CHECK(strstr(steps[0], "r_metalfx_scale=1;") && strstr(steps[0], "r_metalfx_scale=0.75;"));
	T_EQ_STR(steps[1], steps[0]);

	for (int refused = 0; refused < 2; refused++)
	{
		Optimize_FitFromMenu();
		demo_exists = !refused;
		Cmd_ExecuteString("optimize run fitted");
		T_EQ_INT(Optimize_Running(), !refused);
		Cmd_ExecuteString("optimize cancel");
		demo_exists = 1;
		t_console_reset();
		Cmd_ExecuteString("optimize run");
		T_EQ_INT(Optimize_Running(), 0);
		T_CONSOLE_HAS("optimize run: refused: optimize_rank: ");
	}

	/* and the menu's other run after a fit that never ran */
	Optimize_FitFromMenu();
	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run");
	T_EQ_INT(Optimize_Running(), 0);
	Restore();
}

/* FIX474: the run reads what decides the weapon's shadow and the scaler: the player's cvars, and the demo's map for its sky */
TEST(optimize_reads_what_decides_the_weapon_and_the_scaler)
{
	/* the player's AO is on (Fresh): the denoised scaler runs whatever r_metalfx is */
	Fresh();
	Cvar_Get("r_rt_denoiser", "1", 0);
	Cvar_Set("r_rt_denoiser", "2");
	Cvar_Set("optimize_rank", "upscale");
	Cvar_Set("optimize_warmup", "0");
	Cmd_ExecuteString("optimize run");
	OPT_REQUIRE(Optimize_Running());
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_metalfx=0;") != NULL);
	Cmd_ExecuteString("optimize cancel");

	/* the sun alone, on a map that the probe finds without sky, is no effect: upscale's first step is tried */
	Cvar_Set("r_rt_ao", "0");
	Cvar_Set("r_rt_sun", "1");
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		snprintf(before[i], sizeof(before[i]), "%s", Cvar_VariableString(VidRules_PresetCvar(i, NULL)));
	}
	Cvar_Get("r_rt_sun_sky", "1", 0);
	for (int sky = 1; sky >= 0; sky--)
	{
		Cvar_Set("r_rt_sun_sky", "1");
		Cmd_ExecuteString("optimize run");
		Cvar_Set("r_rt_sun_sky", sky ? "1" : "0");
		Demo(100);   /* the probe */
		Demo(100);   /* the player's settings */
		OPT_REQUIRE(Optimize_Running());
		T_EQ_INT(strstr(Cvar_VariableString("r_rt_ab"), "r_metalfx=2;") != NULL, !sky);
		Cmd_ExecuteString("optimize cancel");
	}

	/* Ray traced with the models traced leaves the weapon out of the scene, so its shadow is no step */
	Cvar_Get("r_presentation", "0", 0);
	Cvar_Set("r_presentation", "3");
	Cvar_Get("r_rt_direct_models", "1", 0);
	Cvar_Set("optimize_rank", "rt");
	for (int models = 0; models < 2; models++)
	{
		Cvar_Set("r_rt_direct_models", models ? "1" : "0");
		Cmd_ExecuteString("optimize run");
		OPT_REQUIRE(Optimize_Running());
		T_EQ_INT(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_gunshadow=1;") != NULL, !models);
		Cmd_ExecuteString("optimize cancel");
	}
	Restore();
}

TEST(optimize_menu_run_failed_or_cancelled_shows_why)
{
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];

	Fresh();
	shows = 0;
	Optimize_SetShow(Show);

	/* cancelled from the menu */
	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run");
	Demo(100);
	Cmd_ExecuteString("optimize cancel");
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 1);
	T_EQ_INT(Optimize_View(&in, b, a), 0);
	T_EQ_INT(in.outcome, VIDOPTRES_CANCELLED);
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 0);

	/* failed: the reason in plain words */
	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run");
	demo_exists = 0;
	Demo(100);   /* the probe; the next play finds the demo gone */
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 2);
	Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_FAILED);
	T_EQ_STR(in.why, "the demo demos/demo1.dm2 is missing");

	/* refused before it started: the same screen, the refusal's reason */
	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run");
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 3);
	Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_FAILED);
	T_EQ_STR(in.why, "the demo demos/demo1.dm2 is missing");
	T_CONSOLE_HAS("optimize run: refused: the demo demos/demo1.dm2 is missing");

	/* the mark is for one run: a console run after it shows nothing */
	demo_exists = 1;
	Cmd_ExecuteString("optimize run");
	Cmd_ExecuteString("optimize cancel");
	Optimize_TickAt(now_us);
	T_EQ_INT(shows, 3);
	CheckNoTuningCvarWritten();
	Optimize_SetShow(NULL);
	Restore();
}

/* B held a preset of the result's own name before the run: go back once, and then the result is off B */
TEST(optimize_back_once_with_the_same_name_on_b)
{
	rtpreset_state_t same = { 1 };

	Fresh();
	snprintf(same.bname, sizeof(same.bname), "best");
	RTPreset_SetState(&same);
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_FLIP), 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);   /* and opened again, it is put back on B */
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
	CheckNoTuningCvarWritten();
	Restore();
}

/* whether cvar is one the optimizer turns (OptSearch_CvarName) */
static int
Turned(const char *cvar)
{
	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		if (!strcmp(OptSearch_CvarName(cv), cvar))
		{
			return 1;
		}
	}
	return 0;
}

/* whether a line of the change list names label */
static int
Listed(const char *label)
{
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	char l[RTPRESET_MAXROWS][VIDOPTRES_LINELEN];
	vidoptres_in_t in;
	const int n = Optimize_View(&in, b, a);
	const int c = VidRules_OptimizeChanges(b, a, n, l, RTPRESET_MAXROWS);

	for (int i = 0; i < c && i < RTPRESET_MAXROWS; i++)
	{
		if (!strncmp(l[i], label, strlen(label)))
		{
			return 1;
		}
	}
	return 0;
}

/*
 * TASK332 review: keep after a later review applies what flip showed as after and the change list names, the
 * result's own rows, and leaves a row the player changed since the run as it is now.
 */
TEST(optimize_keep_after_review_leaves_a_later_change)
{
	Fresh();
	OPT_REQUIRE(!Turned("r_rt_temporal"));
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);

	/* after the run: a row the optimizer does not turn, and one it does, set by the player */
	Cvar_Set("r_rt_temporal", "0.5");
	Cvar_Set("r_rt_ao", "0");
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_temporal=0.5;") != NULL);
	/* the list compares with the settings now: AO is off on both sides */
	T_EQ_INT(Listed("ambient occlusion"), 0);
	T_EQ_INT(Listed("accumulate"), 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_temporal"), "0.5");
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");

	Cvar_Set("r_rt_temporal", "0.9");
	Cvar_Set("r_rt_ao", "1");
	Restore();
}

/* true if the file that Cvar_WriteVariables writes has a line for cvar */
static int
Saved(const char *cvar)
{
	char path[512], line[256], want[64];
	FILE *f;
	int found = 0;

	snprintf(path, sizeof(path), "%s/optsaved.cfg", t_tmpdir());
	t_write_variables(path);
	f = fopen(path, "r");
	snprintf(want, sizeof(want), "set %s \"", cvar);

	while (f && fgets(line, sizeof(line), f))
	{
		found |= !strncmp(line, want, strlen(want));
	}

	if (f)
	{
		fclose(f);
		remove(path);
	}
	return found;
}

static void
LoadKept(void)
{
	T_EQ_INT(RTPreset_Load("keptfix443"), 1);
}

/*
 * FIX443: "keep" is the player's choice. The rows it changes are saved, also over a server's value; a server's value
 * in a row that the result leaves alone is not, there or through the preset that "save" makes of the result.
 */
TEST(optimize_keep_and_save_over_a_servers_values)
{
	const char *names[RTPRESET_MAXROWS], *vals[RTPRESET_MAXROWS];
	rtpreset_state_t st;
	int n = 0;

	Fresh();
	OPT_REQUIRE(!Turned("r_rt_temporal"));

	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		if (!strcmp(VidRules_PresetCvar(i, NULL), "r_rt_temporal"))
		{
			snprintf(before[i], sizeof(before[i]), "0.777");
		}
	}

	Cvar_Set("r_rt_ao", "0");
	Cmd_ExecuteServerString("set r_rt_ao 1");
	Cmd_ExecuteServerString("set r_rt_temporal 0.777");
	OPT_REQUIRE(!Saved("r_rt_ao") && !Saved("r_rt_temporal"));
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN) || Optimize_Choose(OPTCHOICE_FLIP), 1);

	/* as the page's "save result as preset" does */
	RTPreset_GetState(&st);

	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		names[n] = VidRules_PresetCvar(i, NULL);
		T_CHECK(!strstr(st.bvals[i], "0.777"));
		vals[n++] = st.bvals[i];
	}

	T_EQ_INT(RTPreset_SaveSet("keptfix443", names, vals, n), 1);

	/* nothing kept yet: the server's values are the server's */
	T_CHECK(!Saved("r_rt_ao") && !Saved("r_rt_temporal"));
	Optimize_Choose(OPTCHOICE_BACK);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");
	T_CHECK(Saved("r_rt_ao"));
	T_EQ_STR(Cvar_VariableString("r_rt_temporal"), "0.777");
	T_CHECK(!Saved("r_rt_temporal"));

	/* the preset, loaded by the player: every value it writes is its own */
	Cmd_AddCommand("t_opt_load", LoadKept);
	Cmd_ExecuteString("t_opt_load");
	Cmd_RemoveCommand("t_opt_load");
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");
	T_CHECK(strcmp(Cvar_VariableString("r_rt_temporal"), "0.777") != 0);
	T_CHECK(Saved("r_rt_temporal"));
	{
		char path[MAX_OSPATH];

		snprintf(path, sizeof(path), "%s/presets/rt-keptfix443.cfg", t_tmpdir());
		remove(path);
	}
	Restore();
}

/* the player's values of every row of a set, in one text */
static void
Rows(char *out, size_t size)
{
	out[0] = '\0';
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		Q_strlcat(out, va("%s ", Cvar_VariableString(VidRules_PresetCvar(i, NULL))), (int)size);
	}
}

/*
 * TASK391: "accept" on the optimizer's page is gone; it was rt_preset load of the result, live while that was on B. "keep the
 * result" writes the same, however the run was started and whatever was done with its page between. n: 0 the page opened
 * after a run from the console, 1 left and opened again, 2 the same after a run from the menu, 3 left, and a run refused
 * since, whose reason was shown, 4 the same after the console's run with the page never opened
 */
TEST(optimize_keep_does_what_accept_did)
{
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	char yours[1024], accepted[1024], kept[1024];
	int guard;

	for (int n = 0; n < 5; n++)
	{
		Fresh();
		Rows(yours, sizeof(yours));
		if (n == 2)
		{
			Optimize_FromMenu();
		}
		Cmd_ExecuteString("optimize run best");
		for (guard = 0; Optimize_Running() && guard < 40; guard++)
		{
			Demo(100);
		}
		OPT_REQUIRE(!Optimize_Running());

		/* what accept did, and undone */
		T_EQ_INT(RTPreset_Load("best"), 1);
		Rows(accepted, sizeof(accepted));
		T_CHECK(strcmp(yours, accepted));
		T_EQ_INT(RTPreset_Load("before-optimize"), 1);
		Rows(kept, sizeof(kept));
		T_EQ_STR(kept, yours);

		if (n < 4)
		{
			T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
		}
		if (n == 1 || n == 2 || n == 3)
		{
			T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
			Rows(kept, sizeof(kept));
			T_EQ_STR(kept, yours);
		}
		if (n >= 3)
		{
			demo_exists = 0;
			Optimize_FromMenu();
			Cmd_ExecuteString("optimize run other");
			demo_exists = 1;
			Optimize_View(&in, b, a);
			T_EQ_INT(in.outcome, VIDOPTRES_FAILED);
			T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 0);
			Optimize_Choose(OPTCHOICE_BACK);	/* its page is closed */
		}
		if (n)
		{
			T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
		}
		Optimize_View(&in, b, a);
		T_EQ_INT(in.outcome, VIDOPTRES_MET);
		T_CHECK(in.nchanges > 0 && !in.kept);
		T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
		Rows(kept, sizeof(kept));
		T_EQ_STR(kept, accepted);

		/* accept could be pressed again once it was undone, while the result was on B; so can keep */
		Optimize_View(&in, b, a);
		T_EQ_INT(in.kept, 1);
		T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 0);
		T_EQ_INT(RTPreset_Load("before-optimize"), 1);
		T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
		Optimize_View(&in, b, a);
		T_CHECK(in.nchanges > 0 && !in.kept);
		T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
		Rows(kept, sizeof(kept));
		T_EQ_STR(kept, accepted);
		T_EQ_INT(RTPreset_Load("before-optimize"), 1);
		Restore();
	}
}

/*
 * FIX541: the player's own value lies under a server's in one setting of a set, each in turn, and in all of them, as the
 * optimizer runs. "keep the result", and then the load of before-optimize that the manual promises as the way back: the
 * own values are in force, are the player's, and are saved. What a server wrote is in none of the two sets.
 */
TEST(optimize_undo_brings_back_the_own_value_under_a_servers)
{
	static const char *const sets[] = { "before-optimize", "best" };
	char own[RTPRESET_MAXROWS][RTPRESET_MAXVALUE];

	for (int k = 0; k <= VidRules_PresetNum(); k++)
	{
		const int fails = t_failures();

		Fresh();
		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			Q_strlcpy(own[i], before[i], sizeof(own[i]));
			if (k == i || k == VidRules_PresetNum())
			{
				Cmd_ExecuteServerString(va("set %s 0.777", VidRules_PresetCvar(i, NULL)));
				T_CHECK(Cvar_ServerWrote(VidRules_PresetCvar(i, NULL)));
				snprintf(before[i], sizeof(before[i]), "0.777");	/* what the run leaves in force */
			}
		}
		RunToEnd();
		OPT_REQUIRE(!Optimize_Running());
		T_CHECK(Optimize_Choose(OPTCHOICE_OPEN) || Optimize_Choose(OPTCHOICE_FLIP));
		T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
		T_EQ_INT(RTPreset_Load("before-optimize"), 1);
		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			const char *const cv = VidRules_PresetCvar(i, NULL);

			if (strcmp(Cvar_VariableString(cv), own[i]) || Cvar_ServerWrote(cv) || !Saved(cv))
			{
				t_fail(__FILE__, __LINE__, "%s is %s, writer %d, saved %d; the player's own is %s", cv,
					Cvar_VariableString(cv), Cvar_ServerWrote(cv), Saved(cv), own[i]);
			}
		}
		for (size_t s = 0; s < ARRLEN(sets); s++)
		{
			char path[MAX_OSPATH], line[256];
			FILE *f;

			snprintf(path, sizeof(path), "%s/presets/rt-%s.cfg", t_tmpdir(), sets[s]);
			f = fopen(path, "r");
			T_CHECK(f != NULL);
			while (f && fgets(line, sizeof(line), f))
			{
				T_CHECK(!strstr(line, "0.777"));
			}
			if (f)
			{
				fclose(f);
			}
		}
		if (t_failures() != fails)
		{
			printf("  a server's value in row %d of %d\n", k, VidRules_PresetNum());
		}
		Restore();
	}
}

/* TASK391: a run from the console leaves its result on B, and the player changes a setting before the page is opened: it
   compares with the setting as it is now, so "keep" is there where accept was, and the side that shows stays */
TEST(optimize_keep_after_the_consoles_run_and_a_change)
{
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];

	Fresh();
	Cvar_Set("r_rt_ao", "0");
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		snprintf(before[i], sizeof(before[i]), "%s", Cvar_VariableString(VidRules_PresetCvar(i, NULL)));
	}
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_MET);
	T_EQ_INT(Listed("ambient occlusion"), 0);
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_rt_temporal", "0.5");
	RTPreset_AB();	/* the player looks at A */
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
	Optimize_View(&in, b, a);
	T_EQ_INT(in.side, 0);
	T_CHECK(in.nchanges > 0);
	T_EQ_INT(Listed("ambient occlusion"), 1);
	T_EQ_INT(Listed("accumulate"), 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");
	T_EQ_STR(Cvar_VariableString("r_rt_temporal"), "0.5");
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_rt_temporal", "0.9");
	Restore();
}

/* TASK391: "save the result" writes the result under another name also when its page was left, which takes it off B: the
   same lines as the run's own set, but for the first, which has the name and the time */
TEST(optimize_save_the_result_after_its_page)
{
	static const char *const sets[] = { "best", "mine" };
	char path[MAX_OSPATH], line[256], text[2][4096] = { "", "" };

	Fresh();
	T_EQ_INT(Optimize_HasResult(), 0);
	T_EQ_INT(Optimize_SaveResult("mine"), 0);
	Cmd_ExecuteString("optimize run best");
	T_EQ_INT(Optimize_HasResult(), 0);
	for (int guard = 0; Optimize_Running() && guard < 40; guard++)
	{
		Demo(100);
	}
	OPT_REQUIRE(!Optimize_Running());
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
	T_EQ_INT(Optimize_HasResult(), 1);
	T_EQ_INT(Optimize_SaveResult("mine"), 1);
	T_EQ_INT(Optimize_SaveResult("a/b"), 0);
	for (int i = 0; i < 2; i++)
	{
		FILE *f;

		snprintf(path, sizeof(path), "%s/presets/rt-%s.cfg", t_tmpdir(), sets[i]);
		f = fopen(path, "r");
		OPT_REQUIRE(f != NULL);
		while (fgets(line, sizeof(line), f))
		{
			Q_strlcat(text[i], strncmp(line, "//", 2) ? line : "", sizeof(text[i]));
		}
		fclose(f);
		remove(path);
	}
	T_CHECK(strstr(text[0], "set r_rt_ao \"0\"\n") != NULL);
	T_EQ_STR(text[1], text[0]);
	CheckNoTuningCvarWritten();
	Restore();
}

/* "keep" where a server has written the very number of the result already: the player chose it too (FIX443) */
TEST(optimize_keep_of_a_servers_own_number)
{
	Fresh();
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
	Cmd_ExecuteServerString("set r_rt_ao 0");
	T_CHECK(!Saved("r_rt_ao"));
	T_EQ_INT(Optimize_Choose(OPTCHOICE_OPEN), 1);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");
	T_CHECK(Saved("r_rt_ao"));

	Cvar_Set("r_rt_ao", "1");
	Restore();
}

/* FIX510: every row of the presets that the search reads as the player's (Opt_Settings), with a value that is not its
   default, "0" for each */
static const struct
{
	const char *cvar, *value;
} searched[] = {
	{ "r_metalfx", "2" },
	{ "r_metalfx_scale", "1" },
	{ "r_rt_shadows", "1" },
	{ "r_rt_sun", "1" },
	{ "r_rt_ao", "1" },
	{ "r_rt_water", "1" },
	{ "r_hdr", "1" },
};

static const char *const searched_ranks[] = {
	"resolution", "upscale", "denoise", "hdr", "rt", "rt resolution hdr upscale denoise presentation"
};

/* those rows at their defaults, the player's, whoever wrote them last */
static void
SearchedReset(void)
{
	for (int i = 0; i < (int)ARRLEN(searched); i++)
	{
		Cvar_SetByPlayer(searched[i].cvar, "0");
	}
}

/* what Frames holds the tuning cvars to: as they are now */
static void
KeepBefore(void)
{
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		snprintf(before[i], sizeof(before[i]), "%s", Cvar_VariableString(VidRules_PresetCvar(i, NULL)));
	}
}

/* the look that the renderer draws in SearchedRun: whatever r_metalfx is, Retro (2) has no scaler and no smaller view,
   and Ray traced (3) has its own scaler */
static int searched_look;

/*
 * A run in which no trial meets the target, as text: the B side of each play after the probe's, and the report. line,
 * when not NULL, is the player's, one command or more, run while the probe plays (no va() text, which the run uses). A
 * trial of a smaller view has a scaler on the B side, where the look leaves it that, or it is drawn at full size.
 */
static void
SearchedRun(const char *rank, const char *line, char *log, size_t len)
{
	size_t at = 0;
	int guard = 0;

	KeepBefore();
	fast_when = "no candidate is fast";
	Cvar_Set("optimize_warmup", "0");
	Cvar_Set("optimize_rank", rank);
	Cmd_ExecuteString("optimize run");
	T_EQ_STR(Cvar_VariableString("optimize_state"), "2");

	if (line)
	{
		Cbuf_AddPlayerText(line);
		Cbuf_AddPlayerText("\n");
		Cbuf_Execute();
		KeepBefore();
	}

	Demo(20);   /* the probe */

	while (Optimize_Running() && guard++ < 20 && at < len)
	{
		const char *b = Cvar_VariableString("r_rt_ab");
		const char *scale = strstr(b, "r_metalfx_scale=");
		const float v = scale ? (float)atof(strchr(scale, '=') + 1) : 0;

		if (guard > 1 && searched_look < 2 && strstr(rank, "resolution") && v < 1 && strstr(b, "r_metalfx=0;"))
		{
			t_fail(__FILE__, __LINE__, "rank %s: no scaler draws the smaller view of %s", rank, b);
		}

		at += (size_t)snprintf(log + at, len - at, "%s\n", b);
		Demo(20);
	}

	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(guard > 1);   /* the player's settings and a trial at least */
	t_console_reset();
	Cmd_ExecuteString("optimize report");
	at += (at < len) ? (size_t)snprintf(log + at, len - at, "%s", t_console()) : 0;
	T_CHECK(at < len);
	t_console_reset();
	T_EQ_INT(Optimize_Choose(OPTCHOICE_BACK), 1);
}

/*
 * FIX510: the search counts on what the B side draws. That side holds the default of a row that a server wrote, or whose
 * value a preset may not hold (RTPreset_RowValue): the run over such a row is the run over its default, each play after
 * the probe's and each line of the report.
 */
TEST(optimize_searches_what_the_b_side_draws)
{
	static char want[32768], got[32768];

	Fresh();

	for (int r = 0; r < (int)ARRLEN(searched_ranks); r++)
	{
		SearchedReset();
		SearchedRun(searched_ranks[r], NULL, want, sizeof(want));

		for (int i = 0; i < 2 * (int)ARRLEN(searched); i++)
		{
			const char *cvar = searched[i / 2].cvar;
			const char *value = searched[i / 2].value;

			SearchedReset();

			if (i & 1)
			{
				Cvar_SetByPlayer(cvar, va("%s;", value));
			}
			else
			{
				Cmd_ExecuteServerString(va("set %s %s", cvar, value));
			}

			OPT_REQUIRE(Cvar_VariableValue(cvar) == (float)atof(value));
			SearchedRun(searched_ranks[r], NULL, got, sizeof(got));

			if (strcmp(got, want))
			{
				t_fail(__FILE__, __LINE__, "rank %s, %s %s %s: the run is not the one over the default:\n%s\nwant:\n%s",
					searched_ranks[r], cvar, value, (i & 1) ? "with a ';'" : "of a server's", got, want);
			}
		}
	}

	SearchedReset();
	Restore();
}

/*
 * FIX510: the game that the benchmark ends may have been the server's, and the player's config files, which run again
 * then, put the player's own values back while the probe plays: the search takes these, as the trials do.
 */
TEST(optimize_searches_the_values_back_after_the_probe)
{
	static char want[32768], got[32768];

	Fresh();

	for (int r = 0; r < (int)ARRLEN(searched_ranks); r++)
	{
		for (int i = 0; i < (int)ARRLEN(searched); i++)
		{
			const char *line = va("set %s %s", searched[i].cvar, searched[i].value);
			char own[64];

			Q_strlcpy(own, line, sizeof(own));
			SearchedReset();
			Cmd_ExecuteString(own);
			SearchedRun(searched_ranks[r], NULL, want, sizeof(want));
			SearchedReset();
			Cmd_ExecuteServerString(va("set %s 0.5", searched[i].cvar));
			OPT_REQUIRE(Cvar_ServerWrote(searched[i].cvar));
			SearchedRun(searched_ranks[r], own, got, sizeof(got));

			if (strcmp(got, want))
			{
				t_fail(__FILE__, __LINE__, "rank %s, %s: the run is not the one over the player's value:\n%s\nwant:\n%s",
					searched_ranks[r], own, got, want);
			}
		}
	}

	SearchedReset();
	Restore();
}

static void
RendererRestart(void)
{
	Optimize_Shutdown(0);   /* CL_JobsEnd, right before the renderer starts again */
}

/*
 * FIX510: the renderer takes r_presentation as it starts, so one that is written while the probe plays is not drawn, and
 * the run is the one over the look before it. Where the renderer started again after that write, as it does after the
 * player's config files, the run is the one over the new look, whatever is written later.
 */
TEST(optimize_searches_the_look_that_is_drawn)
{
	static char stock[32768], other[32768], got[32768];
	char line[128];

	Fresh();
	Cvar_Get("r_presentation", "0", 0);
	Cmd_AddCommand("t_opt_restart", RendererRestart);

	for (int r = 0; r < (int)ARRLEN(searched_ranks); r++)
	{
		for (int look = 1; look < 4; look++)
		{
			SearchedReset();
			Cvar_Set("r_presentation", "0");
			SearchedRun(searched_ranks[r], NULL, stock, sizeof(stock));
			snprintf(line, sizeof(line), "set r_presentation %d", look);
			SearchedRun(searched_ranks[r], line, got, sizeof(got));
			T_EQ_STR(got, stock);
			searched_look = look;
			Cvar_Set("r_presentation", va("%d", look));
			SearchedRun(searched_ranks[r], NULL, other, sizeof(other));
			Cvar_Set("r_presentation", "0");
			snprintf(line, sizeof(line), "set r_presentation %d; t_opt_restart; set r_presentation 0", look);
			SearchedRun(searched_ranks[r], line, got, sizeof(got));
			T_EQ_STR(got, other);
			searched_look = 0;
		}
	}

	/* the last rank, all of them, under Ray traced is another run than under Stock */
	T_CHECK(strcmp(stock, other) != 0);
	Cmd_RemoveCommand("t_opt_restart");
	Cvar_Set("r_presentation", "0");
	SearchedReset();
	Restore();
}

/*
 * FIX510: the renderer writes what the device and the display can do into three cvars, and a line can write over
 * them with no frame after it that puts them back: the search keeps the answers that the run started with. A server's
 * or a demo's writes none of them (TASK193, FIX534), so before the run, too, it says nothing of the device.
 */
TEST(optimize_searches_with_the_renderers_answers)
{
	static const struct
	{
		const char *cvar, *own, *text;
	} answers[] = {
		{ "r_rt_available", "1", "0" },
		{ "r_metalfx_modes", "15", "1" },
		{ "r_hdr_headroom", "2", "1" },
	};
	static char want[32768], got[32768];
	char line[128];

	Fresh();

	for (int r = 0; r < (int)ARRLEN(searched_ranks); r++)
	{
		SearchedReset();
		SearchedRun(searched_ranks[r], NULL, want, sizeof(want));

		for (int i = 0; i < (int)ARRLEN(answers); i++)
		{
			snprintf(line, sizeof(line), "set %s %s", answers[i].cvar, answers[i].text);
			SearchedRun(searched_ranks[r], line, got, sizeof(got));
			T_EQ_STR(Cvar_VariableString(answers[i].cvar), answers[i].text);
			T_EQ_STR(got, want);
			Cvar_Set(answers[i].cvar, answers[i].own);

			Cmd_ExecuteServerString(line);
			SearchedRun(searched_ranks[r], NULL, got, sizeof(got));
			T_EQ_STR(got, want);
			Cvar_Set(answers[i].cvar, answers[i].own);
		}
	}

	SearchedReset();
	Restore();
}

/* TASK332 review: a value a preset may not hold is no change: before is the default there, as on B */
TEST(optimize_rows_before_read_as_b_reads_them)
{
	int row = -1;

	Fresh();
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		if (!strcmp(VidRules_PresetCvar(i, NULL), "r_rt_temporal"))
		{
			row = i;
		}
	}
	OPT_REQUIRE(row >= 0 && !Turned("r_rt_temporal"));
	Cvar_Set("r_rt_temporal", "0;5");
	snprintf(before[row], sizeof(before[row]), "0;5");
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	T_EQ_INT(Listed("accumulate"), 0);
	T_EQ_INT(Optimize_Choose(OPTCHOICE_KEEP), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_temporal"), "0;5");

	Cvar_Set("r_rt_temporal", "0.9");
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_metalfx_scale", "0.75");
	Restore();
}

/* TASK332 review: only the menu's run puts its screen over the main menu, whose close at the end goes back */
TEST(optimize_menu_running_is_the_menus_run)
{
	Fresh();
	T_EQ_INT(Optimize_MenuRunning(), 0);
	Cmd_ExecuteString("optimize run");
	OPT_REQUIRE(Optimize_Running());
	T_EQ_INT(Optimize_MenuRunning(), 0);
	Cmd_ExecuteString("optimize cancel");

	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run");
	OPT_REQUIRE(Optimize_Running());
	T_EQ_INT(Optimize_MenuRunning(), 1);
	Cmd_ExecuteString("optimize cancel");
	T_EQ_INT(Optimize_MenuRunning(), 0);
	Restore();
}

/* TASK332 review: a failed run that had trials saved the closest result as a preset; the screen names it */
TEST(optimize_failed_run_names_the_saved_preset)
{
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];

	Fresh();
	fast_when = "no candidate is fast";   /* none meets the target: the run goes on past two trials */
	Optimize_FromMenu();
	Cmd_ExecuteString("optimize run best");
	Demo(100);   /* the probe */
	Demo(100);   /* your settings (TASK338) */
	Demo(100);   /* the first trial, not met */
	OPT_REQUIRE(Optimize_Running());
	demo_exists = 0;
	Demo(100);   /* the second; the next play finds the demo gone */
	OPT_REQUIRE(!Optimize_Running());
	Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_FAILED);
	T_CHECK(in.saved && !strcmp(in.saved, "best"));

	/* cancelled: nothing saved */
	demo_exists = 1;
	Cmd_ExecuteString("optimize run best2");
	Demo(100);
	Demo(100);
	Cmd_ExecuteString("optimize cancel");
	Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_CANCELLED);
	T_CHECK(in.saved == NULL);
	Restore();
}

/*
 * TASK338: after the probe the run times your settings (side A, put on B with no candidate) with the same demo and
 * measure as a trial; optimize_state stays 1, and the play is no trial: optimize_rounds 1 still times one. Its
 * statistic is "before" on the result screen, and the console and the report name it.
 */
TEST(optimize_times_your_settings_after_the_probe)
{
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];

	Fresh();
	Cvar_Set("optimize_rounds", "1");
	Cvar_Set("optimize_warmup", "0");
	t_console_reset();
	Cmd_ExecuteString("optimize run best");
	Demo(100);   /* the probe */
	OPT_REQUIRE(Optimize_Running() && plays == 2);
	T_EQ_STR(Cvar_VariableString("optimize_state"), "1");
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: preset optimize|", 19) == 0);
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_ao=1;") != NULL);
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_metalfx_scale=0.75;") != NULL);
	Optimize_View(&in, b, a);
	T_EQ_INT(in.outcome, VIDOPTRES_RUNNING);
	T_EQ_INT(in.yours, 1);
	T_EQ_INT(in.trial, 0);

	Demo(100);   /* your settings */
	T_CONSOLE_HAS("optimize: your settings: stat 30.0 ms, mean 30.0 ms, p95 30.0 ms");
	OPT_REQUIRE(Optimize_Running() && plays == 3);
	Optimize_View(&in, b, a);
	T_EQ_INT(in.yours, 0);
	T_EQ_INT(in.trial, 1);

	Demo(100);   /* the one trial */
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(plays, 3);
	Optimize_View(&in, b, a);
	T_CHECK(in.start_ms > 29.9f && in.start_ms < 30.1f);
	CheckNoTuningCvarWritten();

	t_console_reset();
	Cmd_ExecuteString("optimize report");
	T_CONSOLE_HAS("your settings: stat 30.0 ms");
	T_CONSOLE_HAS(": misses");
	Restore();
}

/* TASK338: your settings meet the target (the search's rule): the screen says so, no change recommended, the cursor
   on "go back", keep live */
TEST(optimize_your_settings_meet_the_target)
{
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];

	Fresh();
	Cvar_Set("optimize_target", "30");   /* 33.3 ms: your settings' 30 ms meet it */
	t_console_reset();
	RunToEnd();
	OPT_REQUIRE(!Optimize_Running());
	T_CONSOLE_HAS("your settings: stat 30.0 ms");
	Optimize_View(&in, b, a);
	T_CHECK(in.start_ms > 29.9f && in.start_ms <= in.target_ms);
	memset(l, 0, sizeof(l));
	T_EQ_INT(VidRules_OptimizeText(&in, l), 4);
	T_EQ_STR(l[1], "before: 30.0 ms (33 fps): meets it");
	T_CHECK(!strncmp(l[3], "no change advised", 17));
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_BACK);
	T_CHECK(in.nchanges > 0);
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 1);
	Restore();
}

/* TASK338: a play of your settings that fails is handled as a failed probe: no trial, B and the A/B state back */
TEST(optimize_your_settings_failure_restores_b)
{
	static const int ends[] = { DEMOEND_NONE, DEMOEND_CUT, DEMOEND_MARKER };
	vidoptres_in_t in;
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];

	for (int c = 0; c < 3; c++)
	{
		Fresh();
		RTPreset_AB();   /* B: stock, before the run */
		t_console_reset();
		Cmd_ExecuteString("optimize run");
		Demo(100);   /* the probe */
		OPT_REQUIRE(Optimize_Running() && plays == 2);
		Optimize_View(&in, b, a);
		T_EQ_INT(in.yours, 1);
		Frames((c == 2) ? 85 : 100);   /* the last: at its end marker, but well under the probe's frames */
		demo_end = ends[c];
		Optimize_DemoEnd();
		T_EQ_INT(Optimize_Running(), 0);
		T_CONSOLE_HAS((c == 1) ? "end marker" : "before the demo's end");
		T_EQ_INT(strstr(t_console(), "your settings: stat") != NULL, 0);
		T_EQ_INT(strstr(t_console(), "closest:") != NULL, 0);
		T_EQ_INT(plays, 2);
		T_EQ_STR(RTPreset_Side(), "B: stock");
		T_EQ_STR(Cvar_VariableString("optimize_state"), "0");
		T_EQ_STR(Cvar_VariableString("timedemo"), "0");
		CheckNoTuningCvarWritten();
		RTPreset_AB();
		Restore();
	}
}

/* TASK338: the search's time cap counts the play of your settings, as it counts the probe's */
TEST(optimize_time_cap_counts_your_settings)
{
	long long start;

	Fresh();
	Cvar_Set("optimize_seconds", "10");
	Cvar_Set("optimize_warmup", "0");
	t_console_reset();
	start = now_us;
	Cmd_ExecuteString("optimize run");
	Demo(100);   /* the probe: 2.97 s from its first frame to its last */
	Demo(200);   /* your settings: 5.97 s */
	OPT_REQUIRE(Optimize_Running() && plays == 3);
	now_us = start;   /* the clock held back: only the search's own count can end the run */
	Demo(100);   /* trial 1: 2.97 s, 11.91 s in all */
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(plays, 3);
	T_CONSOLE_HAS("trial 1:");
	T_EQ_INT(strstr(t_console(), "trial 2:") != NULL, 0);
	T_CONSOLE_HAS("the time cap ended the search");
	Restore();
}

/*
 * FIX436: only the player's text runs the command. A server's line, a demo's
 * included, is refused by the player-only registry (Cmd_ExecuteLine), so none
 * of it reaches Optimize_f, whatever the first argument.
 */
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

/* what a line must leave as it was, in one string */
static const char *
Watched(void)
{
	static char s[2048];
	char path[MAX_OSPATH], text[64] = "";
	FILE *f;

	snprintf(path, sizeof(path), "%s/presets/rt-mine.cfg", t_tmpdir());
	if ((f = fopen(path, "r")))
	{
		text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
		fclose(f);
	}
	snprintf(s, sizeof(s), "plays %d, state %s, timedemo %s, side %s, B \"%s\", mine \"%s\", before-optimize %d", plays,
		Cvar_VariableString("optimize_state"), Cvar_VariableString("timedemo"), RTPreset_Side(),
		Cvar_VariableString("r_rt_ab"), text, FileExists("before-optimize"));
	return s;
}

static void
RemovePreset(const char *name)
{
	char path[MAX_OSPATH];

	snprintf(path, sizeof(path), "%s/presets/rt-%s.cfg", t_tmpdir(), name);
	remove(path);
}

/* as Key_Bind_f binds (cl_keyboard.c is in the suite under other names only, in test_cbuf_lines.c), and as
   Qcommon_ExecConfigs queues autoexec.cfg */
static void
Bind_f(void)
{
	Key_SetBinding('p', "optimize run mine");
}

static void
Game_f(void)
{
	Cbuf_AddPlayerText("exec autoexec.cfg\n");
}

/* every form of a server's line is refused and changes nothing: with no run, in one, and after one */
TEST(optimize_refused_from_a_server)
{
	static const char *const lines[] = {
		"optimize run mine\n", "optimize run\n", "optimize cancel\n", "optimize undo\n", "optimize report\n",
		"optimize _play\n", "optimize\n", "OPTIMIZE run mine\n", "optimize other\n"
	};
	char kept[2048];

	Fresh();
	Cvar_Set("optimize_warmup", "0");
	RemovePreset("before-optimize");
	t_write_file("presets/rt-mine.cfg", "the player's own", 16);

	for (int at = 0; at < 3; at++)
	{
		if (at == 1)
		{
			Player("optimize run best\n");
			OPT_REQUIRE(plays == 1);
			Frames(100);
			demo_end = DEMOEND_MARKER;
			Optimize_DemoEnd();   /* the next play is queued, so a _play now would start it */
		}
		else if (at == 2)
		{
			for (int guard = 0; Optimize_Running() && guard < 20; guard++)
			{
				Demo(100);
			}
			OPT_REQUIRE(FileExists("best"));
		}
		snprintf(kept, sizeof(kept), "%s", Watched());
		for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++)
		{
			char line[64];

			/* run at once, as rcon's is, so that what the command queued itself still waits */
			snprintf(line, sizeof(line), "%s", lines[i]);
			t_console_reset();
			Cmd_ExecuteServerString(line);
			if (strcmp(t_console(), OPTIMIZE_SERVER_REFUSAL) || strcmp(Watched(), kept))
			{
				t_fail(__FILE__, __LINE__, "a server's \"%s\" at %d: %s\nwas: %s\nconsole: %s", lines[i], at, Watched(), kept,
					t_console());
			}
		}
		if (at == 1)
		{
			Cbuf_Execute();
			OPT_REQUIRE(plays == 2);   /* the queued play was the command's own and still runs */
		}
	}
	T_CHECK(strncmp(Cvar_VariableString("r_rt_ab"), "B: preset best|", 15) == 0);
	Player("optimize undo\n");   /* the player's puts the B side back */
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	RemovePreset("mine");
	Restore();
}

/* text a server left for later is the server's when the player's line or key runs it */
TEST(optimize_refused_from_a_servers_alias_key_and_value)
{
	Fresh();
	RemovePreset("before-optimize");
	Server("alias t_opt \"optimize run mine\"\n");
	Player("t_opt\n");
	Server("set t_optv \"optimize run mine\"\n");
	Player("vstr t_optv\n");
	Cbuf_AddServerText("t_optbind\n");
	Cmd_AddCommand("t_optbind", Bind_f);
	Cbuf_Execute();
	Key_AddBindingText('p', keybindings['p']);
	Cbuf_Execute();
	T_EQ_INT(plays, 0);
	T_EQ_INT(FileExists("before-optimize"), 0);
	T_EQ_INT(FileExists("mine"), 0);
	T_CONSOLE_HAS(OPTIMIZE_SERVER_REFUSAL);
	Cmd_RemoveCommand("t_optbind");
	Key_FreeBindings();
	Restore();
}

/* the player's own ways: the console, an alias, a key, autoexec.cfg (also when a server's line changed the game,
   Qcommon_ExecConfigs) and the menu's line */
TEST(optimize_runs_from_the_player)
{
	static const char cfg[] = "optimize run mine\n";

	for (int way = 0; way < 6; way++)
	{
		Fresh();
		RemovePreset("before-optimize");
		t_console_reset();
		switch (way)
		{
			case 0:
				Player("optimize run mine\n");
				break;
			case 1:
				Player("alias t_opt \"optimize run mine\"\n");
				Player("t_opt\n");
				break;
			case 2:
				Key_SetBinding('p', "optimize run mine");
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
				Optimize_FromMenu();
				Player("optimize run mine\n");
				T_EQ_INT(Optimize_MenuRunning(), 1);
				break;
		}
		if (plays != 1 || !Optimize_Running() || !FileExists("before-optimize"))
		{
			t_fail(__FILE__, __LINE__, "way %d: %s\nconsole: %s", way, Watched(), t_console());
		}
		Player("optimize cancel\n");
		T_EQ_INT(Optimize_Running(), 0);
		T_CONSOLE_HAS("stopped: cancelled");
		Restore();
	}
}

/* a whole run with a demo whose text names the command, and one of whose lines ends the connection (connect calls
   CL_Disconnect): what the command queues for itself is not that line's, so the run goes on to its result */
TEST(optimize_run_with_a_demos_text)
{
	int guard = 0;

	Fresh();
	Cvar_Set("optimize_warmup", "0");
	RemovePreset("mine");
	Cmd_AddCommand("t_optend", Optimize_DemoEnd);
	Player("optimize run best\n");
	while (Optimize_Running() && guard++ < 20)
	{
		Frames(50);
		Server("echo t_demo; optimize cancel; optimize run mine; optimize _play\n");
		T_CONSOLE_HAS("t_demo");
		T_CONSOLE_HAS(OPTIMIZE_SERVER_REFUSAL);
		Frames(50);
		demo_end = DEMOEND_MARKER;
		if (guard & 1)
		{
			Cbuf_AddServerText("t_optend\n");
		}
		else
		{
			Optimize_DemoEnd();
		}
		Cbuf_Execute();
		OPT_REQUIRE(!Optimize_Running() || plays == guard + 1);
	}
	T_EQ_INT(Optimize_Running(), 0);
	T_CHECK(FileExists("best"));
	T_EQ_INT(FileExists("mine"), 0);
	T_CONSOLE_HAS("optimize: B is preset best");
	Cmd_RemoveCommand("t_optend");
	Restore();
}

/* the run puts timedemo back with its owner: a server's value stays the server's after the player's run, and the
   player's own stays the player's, whether the run ends in the player's line, in none or in a server's, and also when a
   server's line has written timedemo during the run (FIX454) */
TEST(optimize_timedemo_put_back_keeps_its_owner)
{
	for (int way = 0; way < 12; way++)
	{
		const int server = way & 1, over = way & 2, end = way / 4;

		Fresh();
		Cmd_AddCommand("t_optend", Optimize_DemoEnd);
		if (server)
		{
			Server("set timedemo \"a b\"\n");
		}
		else
		{
			Player("set timedemo \"a b\"\n");
		}
		Player("optimize run mine\n");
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
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_STR(Cvar_VariableString("timedemo"), "a b");
		if (Cvar_ServerWrote("timedemo") != (server ? TEXT_SERVER : TEXT_PLAYER))
		{
			t_fail(__FILE__, __LINE__, "way %d: timedemo is %s", way, server ? "the player's" : "a server's");
		}
		Cmd_RemoveCommand("t_optend");
		Player("set timedemo 0\n");   /* the mark goes with the player's write */
		Restore();
	}
}

/* ---- config.cfg and a run (FIX483): forked children, on the real CL_Disconnect and CL_WriteConfiguration ---- */

void CL_Disconnect(void);
void CL_Drop(void);
qboolean CL_WriteConfiguration(void);

/* how a run ends */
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
		CfgCheck(__LINE__, "the game the run starts from ended");
	}
	stub_client_connect();
	Play(demo);
}

/* a play to its end marker, with the renderer's two writes in it */
static void
CfgDemo(void)
{
	Cvar_Set("metal_presented", va("%d", 500 + plays));
	Cvar_Set("metal_rt_cost", "shadows=0.1 sun=5 ao=0.2 water=0.3");
	Frames(100);
	demo_end = DEMOEND_MARKER;
	CL_Disconnect();
	CfgCheck(__LINE__, "a play ended");
	Cbuf_Execute();
}

/* a line of the player's or the server's */
static void
CfgLine(const char *text, int server)
{
	(server ? Cbuf_AddServerText : Cbuf_AddText)(text);
	Cbuf_Execute();
}

/* connected, with every cvar of the table archived and the player's values in those a run writes; a server's
   timedemo over the player's when one is given */
static void
CfgStart(const char *servers)
{
	Fresh();
	RTPreset_Init();
	Optimize_SetHooks(CfgPlay, Exists);
	Cvar_Set("optimize_rounds", "2");
	Cvar_Set("optimize_warmup", "0");
	stub_whole_client = 1;
	stub_client_connect();
	CfgLine("set timedemo 0 a\nset metal_presented 7 a\nset metal_rt_cost mine a\nset r_rt_ab mine a\n", 0);
	for (cvar_t *v = cvar_vars; v; v = v->next)
	{
		v->flags |= CVAR_ARCHIVE;
	}
	CfgLine(servers ? va("timedemo %s\n", servers) : "", 1);
	CL_WriteConfiguration();
	Q_strlcpy(cfg_ref, CfgRead(), sizeof(cfg_ref));
}

/* a run from the player's line to its end, config.cfg read at each write */
static void
CfgRun(int end)
{
	err_in_play = (end == END_ERROR);
	if (!setjmp(err_jump))
	{
		CfgLine("optimize run\n", 0);
	}
	T_CHECK(Optimize_Running());
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
	if (end == END_ERROR)
	{
		CL_Drop();   /* Com_Error's */
		CfgCheck(__LINE__, "an error in the play");
	}
	for (int i = 0; i < ((end == END_RESULT) ? 9 : (end == END_ERROR) ? 0 : 1) && Optimize_Running(); i++)
	{
		CfgDemo();
	}
	if (end == END_CANCEL)
	{
		Cmd_ExecuteString("optimize cancel");
	}
	else if (end == END_RESET)
	{
		Cvar_Set("timedemo", "0");   /* CL_FixCvarCheats, which no line runs */
	}
	Optimize_Shutdown(end == END_QUIT);
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	CL_WriteConfiguration();
	CfgCheck(__LINE__, "the run is over");
}

/* every end; servers, over each of two values of a server's timedemo (no server's line starts a run, FIX436) */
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
		Restore();
	}
	remove(va("%s/config.cfg", FS_Gamedir()));
}

/* config.cfg, whenever it is written in a run and after it, is the one from before the run */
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
	CfgLine("optimize run\n", 0);
	CfgLine("timedemo 5\n", 0);   /* no change: still the server's */
	CfgDemo();

	/* the player's lines, archived: in the next config.cfg, set at the end, and the run goes on */
	CfgLine("timedemo 2\n", 0);
	Q_strlcat(cfg_ref, "set timedemo \"2\"\n", sizeof(cfg_ref));
	digit = cfg_ref + strlen(cfg_ref) - 3;
	CfgDemo();
	Cvar_Get("timedemo", "0", 0)->flags = 0;
	CfgLine("set timedemo 3 a\n", 0);
	*digit = '3';
	CfgDemo();

	/* a change of game writes config.cfg and runs the new directory's, the same file here */
	FS_BuildGameSpecificSearchPath("");
	CfgCheck(__LINE__, "the game directory changed");
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");

	/* a server's line ends the run, and neither the file nor the cvar keeps its value */
	CfgLine("timedemo 0\n", 1);
	CL_WriteConfiguration();
	CfgCheck(__LINE__, "a server's line in the run");
	Optimize_TickAt(now_us);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_STR(Cvar_VariableString("timedemo"), "3");
	T_CHECK(!Cvar_ServerWrote("timedemo"));
	Restore();
	remove(va("%s/config.cfg", FS_Gamedir()));
}

TEST(optimize_config_lines_in_a_run)
{
	char out[65536];

	T_EQ_INT(t_expect_exit(CfgLinesChild, NULL, out, sizeof(out)), 0);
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
	const double expected = VidRules_GfxTime(VIDGFX_SPEED_LOOK, 1, 2622, 1206, 0);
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
	SpeedFrames(1000, 200000, 200);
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
		T_EQ_INT(Optimize_MenuRunning(), 0);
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

	/* not during a run, which goes on */
	Cmd_ExecuteString("optimize run mine");
	Cmd_ExecuteString("optimize speed");
	T_EQ_STR(Cvar_VariableString("optimize_state"), "2");
	T_CONSOLE_HAS("a run is on");
	T_EQ_INT(Optimize_StopSpeed(), 0);
	Cmd_ExecuteString("optimize cancel");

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
	{ "r_2D_unfiltered r_videos_unfiltered metal_2d_sharp metal_colorspace metal_hud", "the 2D and the window" },
	{ "vid_gamma gl1_overbrightbits gl1_minlight r_modulate r_hdr_peak r_hdr_headroom", "colours, the same work" },
	{ "r_lerpmodels r_farsee r_lightlevel r_rt_ao_seed", "the same picture's work: a blend, the far plane, a number, a seed" },
	{ "r_rt_sun_sky metal_view_size metal_rate_start", "the renderer's own answers, and where its rate report starts" },
	{ "metal_rt_cost metal_presented metal_gpu_busy", "its counts: a server's line that writes one ends the run" },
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
		SpeedRestore();
	}
}
