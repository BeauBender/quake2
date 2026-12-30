/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * =======================================================================
 *
 * The settings optimizer's command (TASK203; docs/plans/settings-optimizer.md,
 * section 5): optimize run|cancel|report|undo and the optimize_* cvars. A
 * run plays the benchmark (timedemo 1 on optimize_demo) once as the
 * probe, once with the player's own settings (side A put on B with no
 * candidate, TASK338: the result screen's "before") and once per trial,
 * each with its candidate published as the B side (rtpreset.c), and hands
 * each trial's frame times to the search (optsearch.c). At the end it
 * saves the result as a preset and makes it the B side. It never writes
 * a tuning cvar: the player's settings (A) stay as they are, and
 * accepting is the player's own rt_preset load.
 *
 * A run the menu started ends on the result screen (TASK332): the end,
 * a failure or a refusal is recorded (Opt_End) and the screen is shown on
 * the next client frame, Optimize_TickAt, since the disconnect that ends
 * the benchmark closes every menu. Optimize_Choose is the screen's keep,
 * flip and go back; only keep writes a setting.
 *
 * "optimize speed" (TASK374) is a thin mode of it: one short play of the
 * same demo in one known look (VIDGFX_SPEED_LOOK), at most OPT_SPEED_MOST
 * seconds, whose result is the speed of the GPU in VIDGFX_SPEED_CVAR and
 * nothing else. It takes the renderer's own reading of the GPU's time
 * (metal_gpu_busy), no frame rate, and the cvars it sets are borrowed
 * (Cvar_Borrow), so config.cfg keeps the player's while it runs.
 *
 * The command is the player's alone (Cmd_AddPlayerCommand, FIX436): a line
 * with a server's bytes in it, the demo's own text included, is refused.
 *
 * optimize_demo and optimize_rank are untrusted (a server may set client
 * cvars): the demo name is checked as a download path is and goes to the
 * playback as an argument, never into a console line.
 *
 * =======================================================================
 */

#include <math.h>

#include "../header/client.h"
#include "header/vidrules.h"
#include "header/optimize.h"
#include "header/optsearch.h"

/* src/server/sv_init.c: what demomap calls */
void SV_Map(qboolean attractloop, char *levelstring, qboolean loadgame, qboolean isautosave);

#define OPTIMIZE_DEMO_DEFAULT "demo1.dm2"
#define OPT_MAXDEMO 64
#define OPT_FRAMES 8192          /* demo1.dm2 draws 689; frames past this are not counted */
#define OPT_LABEL "optimize"     /* the B side's name during a trial */
#define OPT_BEFORE "before-optimize"

enum
{
	OPT_STATE_NONE,
	OPT_STATE_TRIAL,
	OPT_STATE_PROBE,
	OPT_STATE_SPEED
};

/* optimize speed: the seconds it may take, those after which it stops, which leaves the rest to one frame or a load
   that is on then and to the way back; and the frames or seconds left out at the start, and the frames timed */
#define OPT_SPEED_MOST 15
#define OPT_SPEED_STOP 13
#define OPT_SPEED_WARM_FRAMES 60
#define OPT_SPEED_WARM 3
#define OPT_SPEED_FRAMES 300

static cvar_t *optimize_rank, *optimize_target, *optimize_stat, *optimize_rounds, *optimize_seconds,
	*optimize_warmup, *optimize_demo;

static void (*opt_play)(const char *demo);
static int (*opt_exists)(const char *demo);
static long long (*opt_clock)(void);
static int (*opt_demoend)(void);

static optsearch_t opt_s;
static optinput_t opt_in;
static optcand_t opt_cand;
static int opt_state;            /* OPT_STATE_*: OPT_STATE_NONE is no run */
static int opt_pending;          /* a play is queued for "optimize _play" */
static int opt_in_play;          /* inside the play call: a disconnect there is the game the benchmark ends */
static int opt_have_report;
static char opt_demo[OPT_MAXDEMO];
static char opt_name[VIDPRESET_MAXNAME + 1];
static char opt_result[VIDPRESET_MAXNAME + 1];   /* the preset a finished run published, "" until one has */
static float opt_warmup;
static float opt_headroom;       /* r_hdr_headroom as the run started, -1 for none */
static long long opt_run_start;
static long long opt_frames[OPT_FRAMES];
static int opt_nframes;
static int opt_probe_frames;
static int opt_played;           /* cl_serverdata_count at the play: a frame that still has it is the old game's */
static int opt_serverdata;       /* cl_serverdata_count of the frames counted */
static float opt_pres[OPT_FRAMES];   /* metal_presented at each counted frame */
static float opt_pres_last;      /* metal_presented when last read: it only goes back when the renderer restarts */
static rtpreset_state_t opt_saved;   /* the B side and A/B state before the run */
static int opt_have_saved;
/* TASK332: what the result screen shows */
static void (*opt_show)(void);
static int opt_menu_next;        /* Optimize_FromMenu: the next optimize run is the menu's */
static int opt_fit_next;         /* Optimize_FitFromMenu: and it turns the size of the view alone */
static int opt_menu_run;         /* the run on is the menu's */
static int opt_show_due;         /* the menu's run ended: the screen opens on the next tick */
static int opt_outcome;          /* VIDOPTRES_*, of the last run */
static char opt_why[160];        /* why it failed */
static char opt_failsave[VIDPRESET_MAXNAME + 1];   /* a failed run: the preset its closest result was saved as */
static float opt_start_ms, opt_result_ms;
/* TASK338: the play of the player's settings, after the probe and before the first trial (optimize_state 1) */
static int opt_yours;            /* it is playing */
static int opt_have_yours;       /* opt_yours_m is its measure, this run */
static optmeasure_t opt_yours_m;
static float opt_target_ms;      /* the last run's target and statistic: a refused run's inputs do not replace them */
static int opt_stat;
static int opt_onb;              /* the result was put on B and not taken off by a choice */
static int opt_kept;
static int opt_refused_over;     /* the outcome that a refused run's reason stands before, VIDOPTRES_NONE for none */
static int opt_rows;
static char opt_rowa[RTPRESET_MAXROWS][RTPRESET_MAXVALUE];   /* the preset rows before the run (A) */
static char opt_rowb[RTPRESET_MAXROWS][RTPRESET_MAXVALUE];   /* and in the result */

/* optimize speed */
static void (*opt_speed_show)(void);
static int opt_speed_next;       /* Optimize_SpeedFromMenu: the next optimize speed is the menu's */
static int opt_speed_shows;      /* the menu asked for it: its page opens again at the end */
static int opt_speed_over;       /* the demo or its first part ended: the next tick takes what was timed */
static int opt_speed_restarts;   /* it had to restart the renderer for the look, and does so again on the way back */
static float opt_speed_drawn;    /* the r_presentation that the renderer started with; NAN: not known */
static int opt_speed_asked;      /* the first of them has been asked for */
static int opt_speed_waits;      /* that second restart has not come yet */
static int opt_speed_ends;       /* no demo loop was on: its demo ends with it */
static int opt_speed_lent;       /* Cvar_LentWrites as it began: with another count its look, or the time, is a server's */
static long long opt_speed_limit;
static long long opt_speed_restart;  /* when the first restart began, 0 once its time is known */
static long long opt_speed_took;     /* that time, which the one on the way back takes again */
static long long opt_speed_first;    /* the time of the first frame counted */
static unsigned long opt_speed_n[2]; /* the renderer's frames and the GPU's ms, at the end of the warm-up and now */
static double opt_speed_ms[2];
static rtpreset_state_t opt_speed_side;
static char opt_speed_why[OPTSPEED_WHYLEN];   /* why the last one gave no speed, "" when it did or none ran */

static void
Opt_SetState(int state)
{
	opt_state = state;
	Cvar_ForceSet("optimize_state", va("%d", state));
}

const char *
Optimize_DemoError(const char *demo)
{
	const size_t len = demo ? strlen(demo) : 0;

	if (!len)
	{
		return "no demo is named";
	}
	if (len >= OPT_MAXDEMO)
	{
		return "the demo's name is too long";
	}
	if (strstr(demo, "..") || demo[0] == '.' || demo[0] == '/' || strchr(demo, ':') || strchr(demo, '\\'))
	{
		return "the demo's name may not hold \"..\", ':' or '\\', or start with '.' or '/'";
	}
	for (const char *p = demo; *p; p++)
	{
		const unsigned char c = (unsigned char)*p;

		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
			c == '_' || c == '-' || c == '.' || c == '/'))
		{
			return "the demo's name holds a character other than letters, digits, '_', '-', '.' and '/'";
		}
	}
	if (len < 5 || strcmp(demo + len - 4, ".dm2"))
	{
		return "the demo is not a .dm2";
	}
	return NULL;
}

static void
Opt_EnginePlay(const char *demo)
{
	char name[OPT_MAXDEMO];

	Q_strlcpy(name, demo, sizeof(name));
	SV_Map(true, name, false, false);
}

static int
Opt_EngineExists(const char *demo)
{
	char path[OPT_MAXDEMO + 8];

	snprintf(path, sizeof(path), "demos/%s", demo);
	return FS_LoadFile(path, NULL) > 0;
}

void
Optimize_SetHooks(void (*play)(const char *demo), int (*exists)(const char *demo))
{
	opt_play = play;
	opt_exists = exists;
}

void
Optimize_SetClock(long long (*now)(void))
{
	opt_clock = now;
}

void
Optimize_SetDemoEnd(int (*end)(void))
{
	opt_demoend = end;
}

static long long
Opt_Now(void)
{
	return opt_clock ? opt_clock() : Sys_Microseconds();
}

static int
Opt_Exists(const char *demo)
{
	return (opt_exists ? opt_exists : Opt_EngineExists)(demo);
}

int
Optimize_Running(void)
{
	return opt_state != OPT_STATE_NONE;
}

int
Optimize_MenuRunning(void)
{
	return Optimize_Running() && opt_menu_run;
}

/* the last run that started ended with a result, on B or not */
int
Optimize_HasResult(void)
{
	return !Optimize_Running() && opt_result[0] != '\0';
}

/* the candidate's cvars as a set for rtpreset.c */
static int
Opt_Set(const optcand_t *c, const char *names[OPT_NCV], char vals[OPT_NCV][16])
{
	int n = 0;

	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		if (c->set[cv])
		{
			names[n] = OptSearch_CvarName(cv);
			snprintf(vals[n], sizeof(vals[n]), "%g", (double)c->val[cv]);
			n++;
		}
	}
	return n;
}

static int
Opt_Publish(const char *label, const optcand_t *c)
{
	const char *names[OPT_NCV];
	const char *vp[OPT_NCV];
	char vals[OPT_NCV][16];
	const int n = Opt_Set(c, names, vals);

	for (int i = 0; i < n; i++)
	{
		vp[i] = vals[i];
	}
	return RTPreset_PublishSet(label, names, vp, n);
}

static int
Opt_Save(const char *name, const optcand_t *c)
{
	const char *names[OPT_NCV];
	const char *vp[OPT_NCV];
	char vals[OPT_NCV][16];
	const int n = Opt_Set(c, names, vals);

	for (int i = 0; i < n; i++)
	{
		vp[i] = vals[i];
	}
	return RTPreset_SaveSet(name, names, vp, n);
}

/* the player's settings' line, as a trial's */
static const char *
Opt_YoursLine(void)
{
	return va("your settings: stat %.1f ms, mean %.1f ms, p95 %.1f ms, presented %.1f fps: %s",
		(double)opt_yours_m.stat_ms, (double)opt_yours_m.mean_ms, (double)opt_yours_m.p95_ms,
		(double)opt_yours_m.presented_fps, OptSearch_Meets(opt_yours_m.stat_ms, opt_target_ms) ? "meets" : "misses");
}

static void
Opt_PrintReport(void)
{
	if (opt_have_yours)
	{
		Com_Printf("%s\n", Opt_YoursLine());
	}
	for (int i = 0; i < OptSearch_NumLines(&opt_s); i++)
	{
		Com_Printf("%s\n", OptSearch_Line(&opt_s, i));
	}
}

/* the last run ended with a result that the screen can show */
static int
Opt_Ended(void)
{
	return opt_result[0] && (opt_outcome == VIDOPTRES_MET || opt_outcome == VIDOPTRES_NOTMET);
}

/* how the run ended, for the screen; the menu's run shows it on the next tick */
static void
Opt_End(int outcome, const char *why)
{
	opt_outcome = outcome;
	Q_strlcpy(opt_why, why ? why : "", sizeof(opt_why));
	opt_show_due = opt_menu_run;
	opt_menu_run = 0;
}

/* the run is over: timedemo back, the state 0 */
static void
Opt_Stop(void)
{
	Cvar_GiveBack("timedemo");
	opt_pending = 0;
	opt_yours = 0;
	Opt_SetState(OPT_STATE_NONE);
}

/* the result saved as preset opt_name and made the B side; 0 when there is none */
static int
Opt_SaveResult(void)
{
	const optcand_t *r;
	int met = 0;

	if (!(r = OptSearch_Result(&opt_s, &met)))
	{
		return 0;
	}
	if (!Opt_Save(opt_name, r))
	{
		return 0;
	}
	Com_Printf("optimize: the %s is saved as preset %s\n", met ? "result" : "closest result", opt_name);
	return 1;
}

/* the look that the speed is measured in, whatever the player's settings are and whatever a server wrote: every tuning
   setting at its default, and over that what the presets write for the look, the ray tracing switches too, a view of
   the whole window shown without waiting for the display, and all else that a frame's cost hangs on, as the engine
   starts with it. A server's line that changes one of them in the run ends it (Opt_Check).
   NULL past the last; r_presentation is Opt_SpeedLook's. What Metal or the client reads and is not here is in
   speed_free of tests/unit/test_optimize.c, with the reason */
const char *
Optimize_SpeedCvar(int i, const char **value)
{
	static const char *const own[][2] = { { "r_vsync", "0" }, { "viewsize", "100" },
		/* the effects' sizes, the debug views and the passes that nothing but a cvar asks for */
		{ "r_rt_shadows_scale", "1" }, { "r_rt_sun_scale", "1" }, { "r_rt_water_scale", "1" },
		{ "r_rt_shadows_show", "0" }, { "r_rt_sun_show", "0" }, { "r_rt_ao_show", "0" }, { "r_rt_water_show", "0" },
		{ "r_rt_gbuffer_show", "0" }, { "r_rt_direct_show", "0" }, { "r_rt_direct", "0" }, { "r_rt_stage", "0" },
		{ "r_rt_gbuffer", "0" }, { "r_rt_gbuffer_scale", "1" }, { "r_rt_motion", "0" }, { "r_rt_motion_test", "0" },
		{ "r_rt_jitter_x", "0" }, { "r_rt_jitter_y", "0" }, { "r_rt_temporal_reference", "0" },
		{ "r_rt_stats", "0" }, { "metal_stats", "0" }, { "r_metalfx_interp", "0" },
		/* what is drawn of the scene */
		{ "r_norefresh", "0" }, { "r_drawworld", "1" }, { "r_drawentities", "1" }, { "r_fullbright", "0" },
		{ "r_lightmap", "0" }, { "r_novis", "0" }, { "r_lockpvs", "0" }, { "r_cull", "1" }, { "r_clear", "0" },
		{ "gl_znear", "4" }, { "gl_polyblend", "1" }, { "gl1_dynamic", "1" }, { "r_pixel_dlights", "0" }, { "gl1_flashblend", "0" },
		{ "gl1_waterwarp", "1.0" }, { "r_water_ripple", "0" }, { "gl3_colorlight", "1" }, { "gl_zfix", "0" }, { "r_shadows", "0" }, { "gl1_stencilshadow", "0" }, { "metal_lightmap_filter", "0" },
		{ "gl_texturemode", "GL_LINEAR_MIPMAP_NEAREST" }, { "r_gunfov", "80" }, { "hand", "0" },
		{ "gl1_particle_min_size", "2" }, { "gl1_particle_max_size", "40" }, { "gl1_particle_size", "40" },
		{ "gl1_particle_att_a", "0.01" }, { "gl1_particle_att_b", "0.0" }, { "gl1_particle_att_c", "0.01" },
		{ "gl1_particle_square", "0" }, { "gl1_pointparameters", "1" }, { "metal_particle_cap", "0" }, { "r_particle_fade", "0" }, { "r_2d_brightness", "1" },
		/* and what the client gives the renderer, at the demo's pace */
		{ "cl_entities", "1" }, { "cl_lights", "1" }, { "cl_particles", "1" }, { "cl_blend", "1" }, { "cl_gun", "2" },
		{ "cl_testentities", "0" }, { "cl_testlights", "0" }, { "cl_testparticles", "0" }, { "cl_testblend", "0" },
		{ "horplus", "1" }, { "paused", "0" }, { "timescale", "1" }, { "fixedtime", "0" },
		{ "crosshair_3d", "0" }, { "crosshair_3d_glow", "0" }, { "netgraph", "0" }, { "timegraph", "0" },
		{ "debuggraph", "0" } };

	if (i < ARRLEN(own))
	{
		*value = own[i][1];
		return own[i][0];
	}
	i -= ARRLEN(own);
	if (i < VidRules_GfxNum())
	{
		/* the files that take a restart (r_md5, r_retexturing) are the player's: they cost nothing that shows;
		   HDR is off, as in the times of the looks (FIX534) */
		*value = VidRules_GfxRow(i)->restart ? NULL : VidRules_GfxValue(VIDGFX_SPEED_LOOK, i,
			VidRules_ModeMask(Cvar_VariableValue("r_metalfx_modes")), 0);
		return VidRules_GfxRow(i)->cvar;
	}
	return VidRules_PresetCvar(i - VidRules_GfxNum(), value);
}

/* the look on (1), or the player's settings back (0). A borrowed cvar is not borrowed twice, so the first value stands */
static void
Opt_SpeedLook(int on)
{
	const char *cvar, *value;

	for (int i = 0; (cvar = Optimize_SpeedCvar(i, &value)); i++)
	{
		if (!on)
		{
			Cvar_GiveBack(cvar);
		}
		else if (value && strcmp(cvar, "r_presentation"))
		{
			Cvar_Borrow(cvar, value);
		}
	}
	if (on)
	{
		/* Stock with the four effects on draws what Enhanced does, so neither needs a restart; the others do. Held
		   in all of them: the demo's text may write it and ask for a restart */
		const cvar_t *pres = Cvar_FindVar("r_presentation");

		opt_speed_restarts = pres && (pres->modified || (pres->value != 0 && pres->value != 1));
		opt_speed_drawn = !pres ? 0 : pres->modified ? NAN : pres->value;
		if (pres)
		{
			Cvar_Borrow("r_presentation", opt_speed_restarts ? "1" : pres->string);
		}
	}
	else
	{
		/* the renderer runs another one than comes back: the look's, or a preset was chosen meanwhile (FIX544) */
		cvar_t *pres;

		Cvar_GiveBack("r_presentation");
		pres = Cvar_FindVar("r_presentation");
		opt_speed_restarts = pres && pres->value != opt_speed_drawn;
		if (pres)
		{
			pres->modified = opt_speed_restarts;	/* the next measurement asks it */
		}
	}
}

/* the measurement is over: the player's settings back, and a speed out of what was timed; with why, none */
static void
Opt_SpeedEnd(const char *why)
{
	const double ms = opt_speed_ms[1] - opt_speed_ms[0];
	const unsigned long n = opt_speed_n[1] - opt_speed_n[0];
	const float speed = VidRules_GfxMeasured(n, ms, viddef.width, viddef.height);
	char text[VIDGFX_SPEED_LEN];

	/* the reason may be va()'s buffer, which the calls below reuse */
	Q_strlcpy(opt_speed_why, why ? why : "", sizeof(opt_speed_why));
	Opt_SpeedLook(0);
	RTPreset_SetState(&opt_speed_side);
	Cvar_GiveBack("timedemo");
	opt_pending = 0;
	Opt_SetState(OPT_STATE_NONE);
	if (!why)
	{
		if (VidRules_GfxSpeedText(speed, Cvar_VariableString("r_gpu"), text, sizeof(text)))
		{
			Cvar_Set(VIDGFX_SPEED_CVAR, text);
			Com_Printf("optimize speed: %lu frames at %.2f ms of the GPU's time, %dx%d: %.2f times an Apple M6\n", n,
				ms / n, viddef.width, viddef.height, speed);
		}
		else
		{
			Q_strlcpy(opt_speed_why, "too few frames in the time", sizeof(opt_speed_why));
		}
	}
	if (opt_speed_why[0])
	{
		Com_Printf("optimize speed: no result, nothing changed: %s\n", opt_speed_why);
	}
	/* on the next frame, outside whatever called this. The restart first: an error ends the line of the other */
	if (opt_speed_restarts)
	{
		opt_speed_waits = 1;
		Cbuf_AddPlayerText("vid_restart\n");
	}
	/* the demo's own connection, not one, or a game, that the player began since */
	if (opt_speed_ends && cls.state != ca_disconnected && Com_ServerState() && !SV_RunsGame())
	{
		Cbuf_AddPlayerText("disconnect\n");
	}
	opt_show_due = opt_speed_shows;
}

static int Opt_Check(long long us);

/* a frame of the demo was drawn */
static void
Opt_SpeedFrame(long long us)
{
	unsigned long n;
	double ms;

	if (opt_nframes++ == 0)
	{
		opt_speed_first = us;
		if (opt_speed_restarts && !opt_speed_ends)
		{
			/* the demo loop goes on, so the restart on the way back loads its level again */
			opt_speed_limit -= us - opt_run_start - opt_speed_took;
			if (!Opt_Check(us))
			{
				return;
			}
		}
	}
	if (sscanf(Cvar_VariableString("metal_gpu_busy"), "%lu %lf", &n, &ms) != 2)
	{
		return;
	}
	opt_speed_n[1] = n;
	opt_speed_ms[1] = ms;
	if (opt_nframes <= OPT_SPEED_WARM_FRAMES && us - opt_speed_first < OPT_SPEED_WARM * 1000000LL)
	{
		opt_speed_n[0] = n;
		opt_speed_ms[0] = ms;
	}
	else if (n - opt_speed_n[0] >= OPT_SPEED_FRAMES)
	{
		Opt_SpeedEnd(NULL);
	}
}

/* cancel or a failure: the B side and A/B state put back, never a candidate left on B */
static void
Opt_Fail(const char *reason)
{
	char why[160];

	if (opt_state == OPT_STATE_SPEED)
	{
		Opt_SpeedEnd(reason);
		return;
	}
	/* the reason may be va()'s buffer, which the calls below reuse */
	Q_strlcpy(why, reason, sizeof(why));
	Com_Printf("optimize: stopped: %s\n", why);
	RTPreset_SetState(&opt_saved);
	if (opt_s.ntrials > 0)
	{
		/* the best so far, its limit and what it gave up (plan 5.3) */
		OptSearch_Stop(&opt_s, why);
		Opt_PrintReport();
		opt_have_report = 1;
		if (strcmp(why, "cancelled") && Opt_SaveResult())
		{
			Q_strlcpy(opt_failsave, opt_name, sizeof(opt_failsave));
		}
	}
	Com_Printf("optimize: the B side is as it was: %s\n", RTPreset_Side());
	Opt_Stop();
	Opt_End(strcmp(why, "cancelled") ? VIDOPTRES_FAILED : VIDOPTRES_CANCELLED, why);
}

/* the rows of A, as RTPreset_PublishSet reads them, and of the result on B, just published: at the run's end and
   at each OPEN, so the list compares with the settings as they are when it is shown */
static void
Opt_KeepRows(void)
{
	rtpreset_state_t st;

	RTPreset_GetState(&st);
	opt_rows = 0;
	for (int i = 0; i < VidRules_PresetNum() && i < RTPRESET_MAXROWS; i++)
	{
		Q_strlcpy(opt_rowa[i], RTPreset_RowValue(i), sizeof(opt_rowa[i]));
		Q_strlcpy(opt_rowb[i], st.bvals[i], sizeof(opt_rowb[i]));
		opt_rows++;
	}
}

static void
Opt_Finish(void)
{
	const optcand_t *r;
	int met = 0;

	Opt_PrintReport();
	opt_have_report = 1;
	r = OptSearch_Result(&opt_s, &met);
	if (r && Opt_SaveResult() && Opt_Publish(opt_name, r))
	{
		Q_strlcpy(opt_result, opt_name, sizeof(opt_result));
		Com_Printf("optimize: B is preset %s; rt_ab flips; rt_preset load %s keeps it\n", opt_name, opt_name);
		opt_onb = 1;
		Opt_KeepRows();
		opt_start_ms = opt_have_yours ? opt_yours_m.stat_ms : 0;
		opt_result_ms = opt_s.meas[r - opt_s.trial].stat_ms;
		Opt_Stop();
		Opt_End(met ? VIDOPTRES_MET : VIDOPTRES_NOTMET, NULL);
		return;
	}
	RTPreset_SetState(&opt_saved);
	Opt_Stop();
	Opt_End(VIDOPTRES_FAILED, r ? "the result could not be saved as a set (the console says why)" :
		"no trial was measured");
}

static void Opt_PlayQueued(void);

/* plays the benchmark with candidate c on the B side: now from the console, else on the next command buffer run */
static void
Opt_Begin(int state, const optcand_t *c, int now)
{
	opt_cand = *c;
	if (!Opt_Publish(OPT_LABEL, c))
	{
		Opt_Fail("the candidate could not be published");
		return;
	}
	Opt_SetState(state);
	opt_pending = 1;
	if (now)
	{
		Opt_PlayQueued();
		return;
	}
	/* a constant line: the demo's name is never in it. It is the command's own, so the player's also when a
	   line of the demo's text ended the connection (its connect after the demo's end marker). */
	Cbuf_AddPlayerText("optimize _play\n");
}

static void
Opt_PlayQueued(void)
{
	if (!opt_pending || !Optimize_Running())
	{
		return;
	}
	opt_pending = 0;
	/* existence is checked again before each play: the demo may be removed between trials */
	if (!Opt_Exists(opt_demo))
	{
		Opt_Fail(va("the demo demos/%s is missing", opt_demo));
		return;
	}
	opt_nframes = 0;
	opt_played = cl_serverdata_count;
	/* a disconnect inside this call is the game the benchmark ends (SV_InitGame's CL_Drop). An
	   ERR_DROP here jumps out of the call with the flag set; the next Optimize_TickAt fails the run then. */
	opt_in_play = 1;
	SV_DemoEndReset();
	(opt_play ? opt_play : Opt_EnginePlay)(opt_demo);
	opt_in_play = 0;
}

/* the checks of every client frame, in every connection state: 0 when they stopped the run */
static int
Opt_Check(long long us)
{
	float pres;

	if (opt_state == OPT_STATE_SPEED)
	{
		if (Cvar_LentWrites() != opt_speed_lent)
		{
			Opt_SpeedEnd("a server's or the demo's text changed a setting");
			return 0;
		}
		if (opt_speed_restarts && !opt_speed_asked && cl_serverdata_count != opt_played)
		{
			/* not before the client has left the old level: the renderer would load that one again, over the
			   collision model that the play has replaced */
			opt_speed_asked = 1;
			Cmd_ExecuteString("vid_restart");
		}
		if (opt_speed_restart)
		{
			opt_speed_took = us - opt_speed_restart;
			opt_speed_limit -= opt_speed_took;
			opt_speed_restart = 0;
		}
		/* the demo's end, or the time: what was timed counts, where it is enough */
		if (opt_speed_over || us - opt_run_start >= opt_speed_limit)
		{
			Opt_SpeedEnd(NULL);
			return 0;
		}
	}
	else if (us - opt_run_start > (long long)(opt_in.seconds * 1000000.0f))
	{
		Opt_Fail("the time cap ended it");
		return 0;
	}
	/* CL_FixCvarCheats resets it while the configstrings say maxclients is above 1 (a multiplayer
	   demo, or a local multiplayer game the benchmark ends), and a demo's own text may set it */
	if (Cvar_VariableValue("timedemo") != 1.0f)
	{
		Opt_Fail("timedemo is not 1 (the cheat check resets it in a multiplayer game or demo, or the demo's text set it)");
		return 0;
	}
	/* the renderer's count of presented frames starts again from 0 at a vid_restart. One before the run's first
	   counted frame is none of its frames: the menu's pages may ask for it as they close (videomenu.c) */
	pres = Cvar_VariableValue("metal_presented");
	if (pres < opt_pres_last && (opt_nframes || opt_probe_frames))
	{
		Opt_Fail("the renderer changed (a vid_restart in the run)");
		return 0;
	}
	opt_pres_last = pres;
	return 1;
}

void
Optimize_TickAt(long long us)
{
	if (!Optimize_Running())
	{
		/* the page of a measurement is not opened before the restart that follows it, which would close it */
		if (opt_show_due && !opt_speed_waits)
		{
			void (*const show)(void) = opt_speed_shows ? opt_speed_show : opt_show;

			opt_show_due = opt_speed_shows = 0;
			if (show)
			{
				show();
			}
		}
		return;
	}
	/* CL_Frame never runs inside the play call: a flag still set is an error that jumped out of it
	   (SV_Map's ERR_DROP), and no demo is coming */
	if (opt_in_play)
	{
		opt_in_play = 0;
		Opt_Fail("an error inside the play (the console has it), so no demo started");
		return;
	}
	Opt_Check(us);
}

void
Optimize_Tick(void)
{
	if (Optimize_Running() || opt_show_due)
	{
		Optimize_TickAt(Opt_Now());
	}
}

void
Optimize_FrameAt(long long us)
{
	if (!Optimize_Running() || !Opt_Check(us))
	{
		return;
	}
	/* cl_serverdata_count, the serverdata messages parsed, and not cl.servercount, which a demo takes
	   from its file and which the attract loop's demo may share. It is read here and at the play
	   (Opt_PlayQueued) and nowhere else. A frame that has the count of the play is of the game the run
	   began in (the loading plaque draws one inside the play). */
	if (cl_serverdata_count == opt_played)
	{
		return;
	}
	/* a demo with several serverdata messages is timed on its last segment */
	if (cl_serverdata_count != opt_serverdata)
	{
		opt_serverdata = cl_serverdata_count;
		if (opt_state == OPT_STATE_SPEED && opt_nframes)
		{
			opt_speed_over = 1;   /* another level, with its load: the first part is what was timed */
			return;
		}
		opt_nframes = 0;
	}
	if (opt_state == OPT_STATE_SPEED)
	{
		Opt_SpeedFrame(us);
		return;
	}
	if (opt_nframes < OPT_FRAMES)
	{
		opt_pres[opt_nframes] = Cvar_VariableValue("metal_presented");
		opt_frames[opt_nframes++] = us;
	}
}

void
Optimize_Frame(void)
{
	if (Optimize_Running())
	{
		Optimize_FrameAt(Opt_Now());
	}
}

/* FIX510: the value of preset row cvar on the B side where a candidate does not set it (RTPreset_RowValue): the default
   of one that a server wrote. The search counts on it, so on what a trial draws */
static float
Opt_RowValue(const char *cvar)
{
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		if (!strcmp(VidRules_PresetCvar(i, NULL), cvar))
		{
			return (float)atof(RTPreset_RowValue(i));
		}
	}
	return Cvar_VariableValue(cvar);   /* no row: the B side has the cvar itself */
}

/* the look that the trials are drawn with, and what it leaves of HDR: r_presentation as the renderer took it, which reads
   it as it starts and not again */
static void
Opt_Look(void)
{
	vidrule_t hdr;

	opt_in.presentation = (int)Cvar_VariableValue("r_presentation");
	hdr = VidRules_Hdr(VIDHDR_ITEM_ON, "metal", VidRules_Platform(), opt_headroom, (float)opt_in.presentation,
		Opt_RowValue("r_hdr"));
	opt_in.hdr_why = hdr.enabled ? NULL : hdr.text;
}

void
Optimize_Shutdown(int quit)
{
	if (!quit)
	{
		opt_speed_waits = 0;
	}
	if (!Optimize_Running())
	{
		return;
	}
	if (opt_state == OPT_STATE_SPEED)
	{
		if (quit)
		{
			Opt_SpeedLook(0);
			RTPreset_SetState(&opt_speed_side);
			Opt_Stop();
		}
		else
		{
			opt_speed_drawn = Cvar_VariableValue("r_presentation");	/* the renderer starts with it now */
			if (opt_speed_restarts && !opt_speed_took)
			{
				opt_speed_restart = Opt_Now();
			}
		}
		return;
	}
	if (!quit)
	{
		Opt_Look();   /* the renderer starts again with the settings as they are now (FIX510) */
		return;
	}
	RTPreset_SetState(&opt_saved);
	Opt_Stop();
}

/* the probe's cost hints, metal_rt_cost "shadows=<ms> sun=<ms> ao=<ms> water=<ms>" */
static void
Opt_ReadHints(void)
{
	float h[4];

	opt_in.have_hints = 0;
	if (sscanf(Cvar_VariableString("metal_rt_cost"), "shadows=%f sun=%f ao=%f water=%f", &h[0], &h[1], &h[2],
		&h[3]) == 4)
	{
		for (int i = 0; i < 4; i++)
		{
			if (!isfinite(h[i]) || h[i] < 0 || h[i] > 1000)
			{
				Com_Printf("optimize: the probe gave no cost hints\n");
				return;
			}
			opt_in.hint_ms[i] = h[i];
		}
		opt_in.have_hints = 1;
		Com_Printf("optimize: the probe's cost hints: %s\n", Cvar_VariableString("metal_rt_cost"));
	}
	else
	{
		Com_Printf("optimize: the probe gave no cost hints\n");
	}
}

/* a timed play's measure, a trial's or the player's settings' (TASK338), from the frames counted: 0 when it
   failed the run */
static int
Opt_Measure(optmeasure_t *m)
{
	float warm;
	const long long t_end = opt_frames[opt_nframes - 1];

	/* a timedemo of the same demo draws about the probe's count; well short of it is a disconnect */
	if ((long long)opt_nframes * 10 < (long long)opt_probe_frames * 9)
	{
		Opt_Fail("a disconnect came before the demo's end");
		return 0;
	}
	/* a fast configuration can finish the demo inside the warm-up (a real run drew 689 frames in 0.1 s
	   against 2 s): the warm-up leaves out at most the first half of the play */
	{
		const float half = 0.5f * (float)(t_end - opt_frames[0]) / 1000000.0f;

		warm = (opt_warmup < half) ? opt_warmup : half;
	}
	if (!OptSearch_Stats(opt_frames, opt_nframes, warm, opt_in.stat, m))
	{
		Opt_Fail("no frame was left after the warm-up");
		return 0;
	}
	/* the present rate covers the frame times OptSearch_Stats kept: from the frame before the first one
	   past the same warm-up to the last */
	m->presented_fps = 0;
	{
		const long long skip = (long long)(warm * 1000000.0f);
		int j = 1;

		while (j < opt_nframes && opt_frames[j] - opt_frames[0] <= skip)
		{
			j++;
		}
		if (j < opt_nframes && opt_frames[opt_nframes - 1] > opt_frames[j - 1])
		{
			const float pres = opt_pres[opt_nframes - 1] - opt_pres[j - 1];

			if (pres > 0)
			{
				m->presented_fps = pres / ((float)(opt_frames[opt_nframes - 1] - opt_frames[j - 1]) / 1000000.0f);
			}
		}
	}
	return 1;
}

/* the settings that the search counts on, as the trials draw them: the ones that the renderer reads at each frame */
static void
Opt_Settings(void)
{
	opt_in.player_metalfx = OptSearch_PlayerScaler(Opt_RowValue("r_metalfx"));
	opt_in.player_scale = Opt_RowValue("r_metalfx_scale");
	for (int i = 0; i < 4; i++)
	{
		opt_in.player_rt[i] = Opt_RowValue(OptSearch_CvarName(OPT_CV_SHADOWS + i));
	}
	/* no preset rows: the renderer reads these two as they are, on the B side too */
	opt_in.direct_models = Cvar_VariableValue("r_rt_direct_models");
	opt_in.denoiser = Cvar_VariableValue("r_rt_denoiser");
}

void
Optimize_DemoEnd(void)
{
	optmeasure_t m;
	optcand_t next;
	const long long t_end = opt_nframes ? opt_frames[opt_nframes - 1] : 0;

	/* inside the play call it is the game the benchmark ended */
	if (!Optimize_Running() || opt_pending || opt_in_play)
	{
		return;
	}
	if (opt_state == OPT_STATE_SPEED)
	{
		opt_speed_over = 1;   /* the next tick ends it: this may run in the demo's own text, which may write no result */
		return;
	}
	if (!opt_nframes)
	{
		/* the play ended with no frame drawn: its map is not installed, or it is not a demo the client can play */
		Opt_Fail("the demo ended with no frame drawn (its map may be missing, or it is not a playable demo)");
		return;
	}
	if (VidRules_Renderer(VID_RunningRenderer()) != VIDREF_METAL)
	{
		Opt_Fail("the renderer changed");
		return;
	}

	/* only a demo that reached its end marker is a probe or a trial (SV_DemoCompleted sets it, SV_DemoEnd
	   tells); a disconnect or the demo's own text leaves none, and a file that ended early says so */
	{
		const int end = (opt_demoend ? opt_demoend : SV_DemoEnd)();

		if (end == DEMOEND_CUT)
		{
			Opt_Fail("the demo file ended before its end marker");
			return;
		}
		if (end != DEMOEND_MARKER)
		{
			Opt_Fail("a disconnect came before the demo's end");
			return;
		}
	}

	if (opt_state == OPT_STATE_PROBE)
	{
		const optcand_t none = { { 0 } };

		opt_probe_frames = opt_nframes;
		Opt_ReadHints();
		/* the play ended the game: where a server had named its directory, the player's config files have run since,
		   and the player's own values are back (FIX510) */
		Opt_Settings();
		/* the renderer's answer for the map it drew last, the demo's */
		opt_in.sun_sky = !Cvar_VariableString("r_rt_sun_sky")[0] || (Cvar_VariableValue("r_rt_sun_sky") != 0);
		opt_in.probe_seconds = (float)(t_end - opt_frames[0]) / 1000000.0f;
		/* the player's settings next: side A on B, as no candidate publishes it (TASK338) */
		opt_yours = 1;
		Opt_Begin(OPT_STATE_TRIAL, &none, 0);
		return;
	}

	if (!Opt_Measure(&m))
	{
		return;
	}
	if (opt_yours)
	{
		/* no trial: the search counts its time with the probe's, before the first trial */
		opt_yours = 0;
		opt_yours_m = m;
		opt_have_yours = 1;
		Com_Printf("optimize: %s\n", Opt_YoursLine());
		opt_in.probe_seconds += m.seconds;
		OptSearch_Init(&opt_s, &opt_in);
	}
	else
	{
		OptSearch_Record(&opt_s, &m);
	}
	if (!OptSearch_Next(&opt_s, &next))
	{
		Opt_Finish();
		return;
	}
	Opt_Begin(OPT_STATE_TRIAL, &next, 0);
}

/* the player's inputs, but for the rank in a fit; NULL, else the reason when one does not parse */
static const char *
Opt_Inputs(int fit)
{
	static char why[200];
	char err[160];
	const char *headroom = Cvar_VariableString("r_hdr_headroom");

	memset(&opt_in, 0, sizeof(opt_in));
	if (!OptSearch_ParseRank(fit ? "resolution" : optimize_rank->string, opt_in.rank, &opt_in.nrank, err, sizeof(err)))
	{
		snprintf(why, sizeof(why), "optimize_rank: %s", err);
		return why;
	}
	if (!OptSearch_ParseTarget(optimize_target->string, &opt_in.target_ms))
	{
		return "optimize_target is a frame rate (60) or a frame time (12ms)";
	}
	if (!OptSearch_ParseStat(optimize_stat->string, &opt_in.stat))
	{
		return "optimize_stat is mean or p50 to p99";
	}
	/* the renderer's own answers, for the device and the display. They are read here alone: a line of the
	   player's can leave another value there, with no frame after it that puts the answer back. A demo's cannot, nor a
	   server's: they are player-only (cvar_playeronly) */
	opt_in.rt_available = Cvar_VariableValue("r_rt_available") != 0;
	opt_in.metalfx_modes = (int)Cvar_VariableValue("r_metalfx_modes");
	opt_headroom = headroom[0] ? (float)atof(headroom) : -1.0f;
	Opt_Look();
	Opt_Settings();
	opt_in.sun_sky = 1;   /* the probe's map says (Optimize_DemoEnd) */
	/* atof takes "nan" and "inf", which Q_clamp passes on */
	if (!isfinite(optimize_rounds->value) || !isfinite(optimize_seconds->value) || !isfinite(optimize_warmup->value))
	{
		return "optimize_rounds, optimize_seconds and optimize_warmup are numbers";
	}
	opt_in.rounds = (int)Q_clamp(optimize_rounds->value, 1, OPT_MAXROUNDS);
	opt_in.seconds = (float)Q_clamp(optimize_seconds->value, 10, 3600);
	opt_warmup = (float)Q_clamp(optimize_warmup->value, 0, 30);
	return NULL;
}

/* a run refused before it started; the menu's shows the reason on its screen */
static void
Opt_Refuse(int menu, const char *reason)
{
	char why[200];

	/* the reason may be va()'s buffer */
	Q_strlcpy(why, reason, sizeof(why));
	Com_Printf("optimize run: refused: %s\n", why);
	if (menu)
	{
		opt_menu_run = 1;
		/* the screen says why, once: a result from before is there again when it is closed (TASK391) */
		if (Opt_Ended())
		{
			opt_refused_over = opt_outcome;
		}
		Opt_End(VIDOPTRES_FAILED, why);
	}
}

static void
Opt_Run(const char *name)
{
	const int menu = opt_menu_next, fit = opt_fit_next;
	const char *why;
	optcand_t first;

	opt_menu_next = opt_fit_next = 0;
	if (Optimize_Running())
	{
		Com_Printf("optimize run: refused: a run is on (optimize cancel stops it)\n");
		return;
	}
	opt_failsave[0] = '\0';
	if (VidRules_Renderer(VID_RunningRenderer()) != VIDREF_METAL)
	{
		Opt_Refuse(menu, "the optimizer turns the Metal renderer's settings");
		return;
	}
	if ((why = VidRules_PresetNameError(name)))
	{
		Opt_Refuse(menu, why);
		return;
	}
	if (!Q_stricmp(name, OPT_BEFORE))
	{
		Opt_Refuse(menu, OPT_BEFORE " is the copy optimize undo puts back");
		return;
	}
	if ((why = Optimize_DemoError(optimize_demo->string)))
	{
		Opt_Refuse(menu, va("optimize_demo: %s", why));
		return;
	}
	if (!Opt_Exists(optimize_demo->string))
	{
		Opt_Refuse(menu, va("the demo demos/%s is missing", optimize_demo->string));
		return;
	}
	if ((why = Opt_Inputs(fit)))
	{
		Opt_Refuse(menu, why);
		return;
	}

	Q_strlcpy(opt_demo, optimize_demo->string, sizeof(opt_demo));
	Q_strlcpy(opt_name, name, sizeof(opt_name));
	opt_result[0] = '\0';
	opt_refused_over = VIDOPTRES_NONE;
	opt_menu_run = menu;
	opt_show_due = 0;
	opt_outcome = VIDOPTRES_RUNNING;
	opt_why[0] = '\0';
	opt_onb = opt_kept = opt_rows = 0;
	opt_start_ms = opt_result_ms = 0;
	opt_yours = opt_have_yours = 0;
	opt_target_ms = opt_in.target_ms;
	opt_stat = opt_in.stat;
	Com_Printf("optimize: the benchmark plays demos/%s and ends the current game; after the probe, one more play, "
		"as long as one trial, times your settings\n", opt_demo);

	RTPreset_GetState(&opt_saved);
	opt_have_saved = 1;
	RTPreset_Save(OPT_BEFORE);
	Cvar_Borrow("timedemo", "1");   /* config.cfg keeps the player's, whenever it is written (FIX483) */
	opt_have_report = 0;
	opt_probe_frames = 0;
	opt_run_start = Opt_Now();   /* the time cap counts from here, whether or not a frame is drawn */
	opt_in_play = 0;
	/* the renderer writes its count while a run is on; from 0 here, so a stale value cannot look like a restart */
	Cvar_Set("metal_presented", "0");
	opt_pres_last = 0;
	Cvar_Set("metal_rt_cost", "");   /* the probe's renderer writes it again; a stale one is not read */

	/* the probe: the first candidate, untimed */
	OptSearch_Init(&opt_s, &opt_in);
	if (!OptSearch_Next(&opt_s, &first))
	{
		Opt_Fail("the search gave no candidate");
		return;
	}
	Opt_Begin(OPT_STATE_PROBE, &first, 1);
}

/* the demo for the speed: the player's, not one that a server's line named */
static const char *
Opt_SpeedDemo(void)
{
	const char *own = Cvar_ServerReplaced("optimize_demo");

	return !Cvar_ServerWrote("optimize_demo") ? Cvar_VariableString("optimize_demo") : own[0] ? own : OPTIMIZE_DEMO_DEFAULT;
}

/* why the speed cannot be measured, NULL when it can. The menu greys its item by it */
const char *
Optimize_SpeedRefusal(void)
{
	const char *why;

	if (VidRules_Renderer(VID_RunningRenderer()) != VIDREF_METAL)
	{
		return "needs the Metal renderer";
	}
	if (!Cvar_VariableValue("r_rt_available"))
	{
		return "no ray tracing: one look for all three";
	}
	if (!((int)Cvar_VariableValue("r_metalfx_modes") & VIDMFX_TEMPORAL))
	{
		return "no temporal scaler on this device";
	}
	if (Optimize_Running())
	{
		return "a run is on";
	}
	why = Optimize_DemoError(Opt_SpeedDemo());
	/* the default is a recording of the full game; the free demo has another one, q2demo1.dm2 (FIX568) */
	return why ? "optimize_demo names no demo" : Opt_Exists(Opt_SpeedDemo()) ? NULL :
		strcmp(Opt_SpeedDemo(), OPTIMIZE_DEMO_DEFAULT) ? "the demo of optimize_demo is missing" :
		"needs the full game, not the free demo";
}

int
Optimize_EndsGame(void)
{
	return cls.state != ca_disconnected && !cl.attractloop;
}

static void
Opt_Speed(void)
{
	const rtpreset_state_t a = { 0 };
	const char *why = Optimize_SpeedRefusal(), *next = Cvar_VariableString("nextserver");

	opt_speed_shows = opt_speed_next;
	opt_speed_next = 0;
	if (why)
	{
		Com_Printf("optimize speed: refused: %s\n", why);
		if (!Optimize_Running())
		{
			Q_strlcpy(opt_speed_why, why, sizeof(opt_speed_why));
			opt_show_due = opt_speed_shows;
		}
		return;
	}
	Q_strlcpy(opt_demo, Opt_SpeedDemo(), sizeof(opt_demo));
	Com_Printf("optimize speed: plays demos/%s for at most %d seconds; Escape stops it\n", opt_demo, OPT_SPEED_MOST);
	opt_run_start = Opt_Now();
	opt_speed_limit = OPT_SPEED_STOP * 1000000LL;
	opt_speed_over = opt_speed_waits = opt_speed_asked = opt_show_due = 0;
	opt_speed_restart = opt_speed_took = 0;
	memset(opt_speed_n, 0, sizeof(opt_speed_n));
	memset(opt_speed_ms, 0, sizeof(opt_speed_ms));
	opt_probe_frames = opt_in_play = 0;
	opt_serverdata = cl_serverdata_count;
	opt_speed_ends = cls.state == ca_disconnected || !cl.attractloop;
	if (!opt_speed_ends && next[0] && !Cvar_VariableString("nextdemo")[0])
	{
		/* the demo loop goes on behind the page where this demo leaves it (SV_Map takes nextdemo for nextserver) */
		Cvar_Set("nextdemo", next);
	}
	RTPreset_GetState(&opt_speed_side);
	RTPreset_SetState(&a);
	Opt_SpeedLook(1);
	Cvar_Borrow("timedemo", "1");
	Cvar_Set("metal_presented", "0");
	Cvar_Set("metal_gpu_busy", "");
	opt_pres_last = 0;
	opt_speed_lent = Cvar_LentWrites();
	Opt_SetState(OPT_STATE_SPEED);
	opt_pending = 1;
	Opt_PlayQueued();
}

int
Optimize_StopSpeed(void)
{
	if (opt_state != OPT_STATE_SPEED)
	{
		return 0;
	}
	Opt_SpeedEnd("stopped");
	return 1;
}

const char *
Optimize_SpeedWhy(void)
{
	return opt_speed_why;
}

void
Optimize_SetSpeedShow(void (*show)(void))
{
	opt_speed_show = show;
}

void
Optimize_SpeedFromMenu(void)
{
	opt_speed_next = 1;
}

static void
Optimize_f(void)
{
	const char *verb = Cmd_Argv(1);

	if (!strcmp(verb, "run") && Cmd_Argc() <= 3)
	{
		Opt_Run((Cmd_Argc() == 3) ? Cmd_Argv(2) : "optimized");
	}
	else if (!strcmp(verb, "speed") && Cmd_Argc() == 2)
	{
		Opt_Speed();
	}
	else if (!strcmp(verb, "cancel") && Cmd_Argc() == 2)
	{
		if (Optimize_Running())
		{
			Opt_Fail("cancelled");
		}
		else
		{
			Com_Printf("optimize cancel: no run is on\n");
		}
	}
	else if (!strcmp(verb, "report") && Cmd_Argc() == 2)
	{
		if (opt_have_report)
		{
			Opt_PrintReport();
		}
		else
		{
			Com_Printf("optimize report: no run has ended\n");
		}
	}
	else if (!strcmp(verb, "undo") && Cmd_Argc() == 2)
	{
		if (Optimize_Running() || !opt_have_saved)
		{
			Com_Printf("optimize undo: refused: %s\n", Optimize_Running() ? "a run is on" : "no run to undo");
			return;
		}
		RTPreset_SetState(&opt_saved);
		Com_Printf("optimize undo: %s; rt_preset load " OPT_BEFORE " puts back an accept\n", RTPreset_Side());
	}
	else if (!strcmp(verb, "_play") && Cmd_Argc() == 2)
	{
		Opt_PlayQueued();
	}
	else
	{
		Com_Printf("usage: optimize run [name] | speed | cancel | report | undo\n");
	}
}

void
Optimize_Init(void)
{
	static qboolean added;

	optimize_rank = Cvar_Get("optimize_rank", OPTIMIZE_RANK_DEFAULT, OPTIMIZE_RANK_FLAGS);
	optimize_target = Cvar_Get("optimize_target", OPTIMIZE_TARGET_DEFAULT, OPTIMIZE_TARGET_FLAGS);
	optimize_stat = Cvar_Get("optimize_stat", "p95", CVAR_ARCHIVE);
	optimize_rounds = Cvar_Get("optimize_rounds", "10", CVAR_ARCHIVE);
	optimize_seconds = Cvar_Get("optimize_seconds", "300", CVAR_ARCHIVE);
	optimize_warmup = Cvar_Get("optimize_warmup", "2", CVAR_ARCHIVE);
	optimize_demo = Cvar_Get("optimize_demo", OPTIMIZE_DEMO_DEFAULT, CVAR_ARCHIVE);
	/* the client's: the console may not set it */
	Cvar_Get("optimize_state", OPTIMIZE_STATE_DEFAULT, OPTIMIZE_STATE_FLAGS);
	Opt_SetState(OPT_STATE_NONE);
	/* a run's reports, no settings: never saved, whoever archives one (FIX483) */
	Cvar_Borrow("optimize_state", NULL);
	Cvar_Borrow("metal_presented", NULL);
	Cvar_Borrow("metal_rt_cost", NULL);
	Cvar_Borrow("metal_gpu_busy", NULL);
	opt_speed_next = opt_speed_shows = opt_speed_over = opt_speed_restarts = opt_speed_waits = 0;
	opt_speed_why[0] = '\0';
	opt_pending = 0;
	opt_have_saved = 0;
	opt_result[0] = '\0';
	opt_menu_next = opt_fit_next = opt_menu_run = opt_show_due = 0;
	opt_outcome = opt_refused_over = VIDOPTRES_NONE;
	opt_why[0] = '\0';
	opt_failsave[0] = '\0';
	opt_onb = opt_kept = opt_rows = 0;

	if (!added)
	{
		Cmd_AddPlayerCommand("optimize", Optimize_f, OPTIMIZE_SERVER_REFUSAL);
		added = true;
	}
}

void
Optimize_FromMenu(void)
{
	opt_menu_next = 1;
	opt_fit_next = 0;
}

void
Optimize_FitFromMenu(void)
{
	opt_menu_next = opt_fit_next = 1;
}

void
Optimize_SetShow(void (*show)(void))
{
	opt_show = show;
}

/* writes the rows candidate c sets (RTPreset_LoadSet) */
static int
Opt_Keep(const optcand_t *c)
{
	const char *names[OPT_NCV];
	const char *vp[OPT_NCV];
	char vals[OPT_NCV][16];
	const int n = Opt_Set(c, names, vals);

	for (int i = 0; i < n; i++)
	{
		vp[i] = vals[i];
	}
	return RTPreset_LoadSet(opt_result, names, vp, n);
}

/* the result is on B as the run or OPEN put it there */
static int
Opt_OnB(void)
{
	rtpreset_state_t st;

	RTPreset_GetState(&st);
	return opt_onb && opt_result[0] && !strcmp(st.bname, opt_result);
}

/* the player's settings are candidate c's */
static int
Opt_InForce(const optcand_t *c)
{
	const char *names[OPT_NCV];
	char vals[OPT_NCV][16];
	const int n = Opt_Set(c, names, vals);

	for (int i = 0; i < n; i++)
	{
		if (fabsf(Cvar_VariableValue(names[i]) - (float)atof(vals[i])) >= 1e-4f)
		{
			return 0;
		}
	}
	return 1;
}

int
Optimize_SaveResult(const char *name)
{
	const optcand_t *r;
	int met;

	return Optimize_HasResult() && (r = OptSearch_Result(&opt_s, &met)) && Opt_Save(name, r);
}

int
Optimize_View(vidoptres_in_t *in, const char *before[RTPRESET_MAXROWS], const char *after[RTPRESET_MAXROWS])
{
	rtpreset_state_t st;

	memset(in, 0, sizeof(*in));
	in->outcome = Optimize_Running() ? VIDOPTRES_RUNNING : opt_outcome;
	in->target_ms = opt_target_ms;
	in->stat = opt_stat;
	in->start_ms = opt_start_ms;
	in->result_ms = opt_result_ms;
	in->kept = opt_kept;
	in->yours = Optimize_Running() && opt_yours;
	in->trial = (opt_state == OPT_STATE_TRIAL && !opt_yours) ? opt_s.ntrials + 1 : 0;
	in->rounds = opt_in.rounds;
	in->why = opt_why[0] ? opt_why : NULL;
	in->saved = opt_failsave[0] ? opt_failsave : NULL;   /* set only by a failure, cleared at each run */
	RTPreset_GetState(&st);
	in->side = st.side && Opt_OnB();
	if (in->outcome != VIDOPTRES_MET && in->outcome != VIDOPTRES_NOTMET)
	{
		return 0;
	}
	for (int i = 0; i < opt_rows; i++)
	{
		before[i] = opt_rowa[i];
		after[i] = opt_rowb[i];
	}
	in->nchanges = VidRules_OptimizeChanges(before, after, opt_rows, NULL, 0);
	return opt_rows;
}

int
Optimize_Choose(int choice)
{
	const optcand_t *r;
	rtpreset_state_t st;
	int met, onb;

	if (choice == OPTCHOICE_BACK && opt_refused_over != VIDOPTRES_NONE)
	{
		opt_outcome = opt_refused_over;
		opt_refused_over = VIDOPTRES_NONE;
		opt_why[0] = '\0';
		return 0;
	}
	if (Optimize_Running() || !Opt_Ended())
	{
		return 0;
	}
	if (choice == OPTCHOICE_OPEN)
	{
		/* not over a keep: A holds the result then. But one that was undone since, or changed, can be kept again */
		if (!(r = OptSearch_Result(&opt_s, &met)) || (opt_kept && Opt_InForce(r)))
		{
			return 0;
		}
		/* on B already after a run from the console: made anew all the same, for the player may have changed a setting
		   since. The side that shows stays */
		onb = Opt_OnB();
		RTPreset_GetState(&st);
		if (!Opt_Publish(opt_result, r))
		{
			return 0;
		}
		if (onb && !st.side)
		{
			RTPreset_GetState(&st);
			st.side = 0;
			RTPreset_SetState(&st);
		}
		opt_onb = 1;
		opt_kept = 0;
		Opt_KeepRows();   /* the player may have changed a setting since the run */
		return 1;
	}
	if (!Opt_OnB())
	{
		return 0;
	}
	switch (choice)
	{
		case OPTCHOICE_FLIP:
			RTPreset_AB();
			return 1;
		case OPTCHOICE_KEEP:
			/* the player's choice: the result's own rows, as B shows them, written (rt_preset load of the
			   result, but every other row left as it is now, which may differ from the file), then B as
			   before the run */
			if (!(r = OptSearch_Result(&opt_s, &met)) || !Opt_Keep(r))
			{
				return 0;
			}
			opt_kept = 1;
			break;
		case OPTCHOICE_BACK:
			break;
		default:
			return 0;
	}
	RTPreset_SetState(&opt_saved);
	opt_onb = 0;
	return 1;
}
