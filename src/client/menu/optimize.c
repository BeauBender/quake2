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
 * "optimize speed" (TASK374, TASK411), the row "measure speed" of the video
 * page: a few short rounds, each a play of the benchmark (timedemo 1 on
 * optimize_demo) in one look that a graphics preset may use. gfxrounds.c says
 * which look is next and what its time means; this file plays the rounds,
 * holds them to the limits of gfxrounds.h by the clock, and keeps the times in
 * VIDGFX_SPEED_CVAR. A measurement that ends early keeps the rounds that were
 * over. It takes the renderer's own reading of the GPU's time
 * (metal_gpu_busy), no frame rate.
 *
 * The cvars that it sets are borrowed (Cvar_Borrow) from its start to its end,
 * whatever ends it (Opt_GiveBack), so config.cfg keeps the player's while it
 * runs. Only after that the preset in use may get another look, by the menu
 * (Optimize_SetPreset). The search for settings that this file was written
 * for, and the word "optimize" is from, is gone (TASK410).
 *
 * The command is the player's alone (Cmd_AddPlayerCommand, FIX436): a line
 * with a server's bytes in it, the demo's own text included, is refused.
 *
 * optimize_demo is untrusted (a server may set client cvars): the demo name
 * is checked as a download path is and goes to the playback as an argument,
 * never into a console line.
 *
 * =======================================================================
 */

#include <math.h>

#include "../header/client.h"
#include "header/vidrules.h"
#include "header/gfxrounds.h"
#include "header/optimize.h"

/* src/server/sv_init.c: what demomap calls */
void SV_Map(qboolean attractloop, char *levelstring, qboolean loadgame, qboolean isautosave);

#define OPTIMIZE_DEMO_DEFAULT "demo1.dm2"
#define OPT_MAXDEMO 64

/* optimize_state while the speed is measured: the renderer writes metal_gpu_busy by it (rm_main.c). 0 is none; 1 and 2
   were the search's */
#define OPT_STATE_NONE 0
#define OPT_STATE_SPEED 3

/* the first frames of a round, or seconds, which are not timed: the level's files are read in them */
#define OPT_SPEED_WARM_FRAMES 60
#define OPT_SPEED_WARM 2

/* a look that holds the slowest preset's 30 frames a second is timed in full before the round's time is up */
_Static_assert(OPT_SPEED_WARM_FRAMES + GFXROUNDS_FRAMES <= 30 * GFXROUNDS_SECS,
		"GFXROUNDS_SECS is too short for GFXROUNDS_FRAMES at 30 frames a second");
_Static_assert(OPT_SPEED_WARM < GFXROUNDS_SECS, "a round must be longer than what is left out of it");

static void (*opt_play)(const char *demo);
static int (*opt_exists)(const char *demo);
static long long (*opt_clock)(void);

static int opt_state;            /* OPT_STATE_* */
static int opt_in_play;          /* inside the play call: a disconnect there is the game the benchmark ends */
static char opt_demo[OPT_MAXDEMO];
static long long opt_run_start;
static long long opt_round_start;  /* of the round's play: its load begins */
static long long opt_load;       /* the longest load so far, without a restart of the renderer */
static int opt_nframes;          /* the demo's frames so far, in this round */
static int opt_played;           /* cl_serverdata_count at the play: a frame that still has it is the old game's */
static int opt_serverdata;       /* cl_serverdata_count of the frames counted */
static float opt_pres_last;      /* metal_presented when last read: it only goes back when the renderer restarts */
static void (*opt_speed_show)(void);
static int opt_speed_next;       /* Optimize_SpeedFromMenu: the next optimize speed is the menu's */
static int opt_speed_shows;      /* the menu asked for it: its page opens again at the end */
static int opt_show_due;         /* it ended: on the next tick */
static int opt_speed_over;       /* the demo or its first part ended: the next tick takes what was timed */
static int opt_speed_restarts;   /* the round has to restart the renderer for its look; at the end: so has the way back */
static float opt_speed_drawn;    /* the r_presentation that the renderer started with; NAN: not known */
static enum { ASK_NONE, ASK_ASKED, ASK_CAME } opt_speed_asked;   /* the round's restart */
static int opt_speed_waits;      /* the restart after the measurement has not come yet */
static int opt_speed_ends;       /* no demo loop was on: its demo ends with it */
static int opt_speed_lent;       /* Cvar_LentWrites as it began: with another count its look, or the time, is a server's */
static long long opt_speed_restart;  /* when the round's restart began, 0 once its time is known */
static long long opt_speed_took;     /* the time of the last restart, which the one on the way back takes again */
static long long opt_speed_first;    /* the time of the round's first frame */
static unsigned long opt_speed_n[2]; /* the renderer's frames and the GPU's ms, at the end of the warm-up and now */
static double opt_speed_ms[2];
static rtpreset_state_t opt_speed_side;
static optspeed_t opt_speed_last;    /* how the last one ended */
static char opt_gpu[VIDGFX_SPEED_LEN];
static gfxrounds_t opt_rounds;   /* what GfxRounds_* is asked with: what is in use, and what is left */
static gfxtimes_t opt_times;     /* what the rounds of this measurement read */
static int opt_look = VIDGFX_SPEED_LOOK, opt_hdr;   /* the round's look; outside a measurement the first one's */
static int opt_due;              /* that round has not begun: the next tick plays it */

/* how a measurement ends: by itself, as nothing was left to time, or the time or the demo was over; it was stopped; or it was,
   and the preset in use stays as it is, for what is shown now is not what was timed, or a server's or the demo's text may have
   chosen the moment */
typedef enum { OPT_END_DONE, OPT_END_STOPPED, OPT_END_PRESET_STAYS } optend_t;
static void (*opt_in_use)(int *preset, int *look, int *hdr);
static void (*opt_change)(int preset, int was, int look);

static void
Opt_SetState(int state)
{
	opt_state = state;
	Cvar_ForceSet("optimize_state", va("%d", state));
}

int
Optimize_DemoOk(const char *demo)
{
	const size_t len = strlen(demo);

	if (len < 5 || len >= OPT_MAXDEMO || strcmp(demo + len - 4, ".dm2") || strstr(demo, "..") || demo[0] == '.' ||
		demo[0] == '/')
	{
		return 0;
	}
	for (const char *p = demo; *p; p++)
	{
		if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr("_-./", *p)))
		{
			return 0;
		}
	}
	return 1;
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

/* cl_screen.c draws the lines; NULL while nothing is measured, and past the last */
const char *
M_OptimizeText(int line)
{
	static char text[48];

	if (!Optimize_Running() || line < 0 || line > 1)
	{
		return NULL;
	}
	if (line)
	{
		/* a tap where there may be no key, as the help line of "measure speed" says it (videomenu.c) */
		return (VidRules_Platform() == VIDPLAT_MAC) ? "Esc or menu stops it" : "a tap or menu stops it";
	}
	snprintf(text, sizeof(text), "measuring, round %d of %d at most", GFXROUNDS_MOST - opt_rounds.rounds + 1, GFXROUNDS_MOST);
	return text;
}

/* what the round's look writes to row i of the presets' settings, NULL where that stays as it is: the files that take a
   restart (r_md5, r_retexturing) are the player's, and r_presentation is Opt_HoldLight's. The files are not held either, for a
   preset that is picked meanwhile restarts the renderer with what it writes to them. So a change of one on the way does not end
   the measurement, and what r_md5 costs Ray traced was not measured */
static const char *
Opt_LookValue(int i)
{
	return VidRules_GfxRow(i)->restart ? NULL : VidRules_GfxValue(opt_look, i,
		VidRules_ModeMask(Cvar_VariableValue("r_metalfx_modes")), opt_hdr);
}

/* what is measured with, whatever the player's settings are and whatever a server wrote: every tuning
   setting at its default, and over that what the presets write for the round's look, the ray tracing switches too, a view of
   the whole window shown without waiting for the display, and all else that a frame's cost hangs on, as the engine
   starts with it. A server's line that changes one of them in the run ends it (Opt_Check).
   NULL past the last; r_presentation is Opt_HoldLight's. What Metal or the client reads and is not here is in
   speed_free of tests/unit/test_optimize.c, with the reason */
const char *
Optimize_SpeedCvar(int i, const char **value)
{
	static const char *const own[][2] = { { "r_vsync", "0" }, { "viewsize", "100" },
		/* the effects' sizes, the debug views and the passes that nothing but a cvar asks for */
		{ "r_rt_shadows_scale", "1" }, { "r_rt_sun_scale", "1" }, { "r_rt_water_scale", "1" },
		{ "r_rt_shadows_show", "0" }, { "r_rt_sun_show", "0" }, { "r_rt_ao_show", "0" }, { "r_rt_water_show", "0" },
		{ "r_rt_gbuffer_show", "0" }, { "r_rt_direct_show", "0" }, { "r_rt_direct", "0" }, { "r_rt_stage", "0" },
		/* what Ray traced traces */
		{ "r_rt_direct_sky", "1" }, { "r_rt_direct_bounce", "1" }, { "r_rt_direct_models", "1" },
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
		*value = Opt_LookValue(i);
		return VidRules_GfxRow(i)->cvar;
	}
	return VidRules_PresetCvar(i - VidRules_GfxNum(), value);
}

/* r_presentation, held in every round, for the demo's text may write it and ask for a restart. Stock with the four effects
   on draws what Enhanced does, so where the renderer runs either of them an Enhanced look needs no restart, and the text is
   held as it is. Another light does need one. A preset that is picked meanwhile asks by the cvar's mark whether the renderer
   runs what is in force (GfxNeeds), and the loan's own writes are no such change */
static void
Opt_HoldLight(void)
{
	cvar_t *pres = Cvar_FindVar("r_presentation");
	const char *want = VidRules_GfxLook(opt_look)->presentation;
	const float light = (float)atof(want);
	char held[VIDGFX_VALUELEN];

	opt_speed_restarts = pres && opt_speed_drawn != light &&
		!(light == VIDPRES_ENHANCED && opt_speed_drawn == VIDPRES_STOCK);
	if (pres)
	{
		Q_strlcpy(held, opt_speed_restarts ? want : pres->string, sizeof(held));
		Cvar_GiveBack("r_presentation");	/* one that is borrowed already is not borrowed twice */
		Cvar_Borrow("r_presentation", held);
		pres->modified = opt_speed_restarts;
	}
}

/* all that is measured with, for the first round. A borrowed cvar is not borrowed twice, so the first value stands */
static void
Opt_Lend(void)
{
	const cvar_t *pres = Cvar_FindVar("r_presentation");
	const char *cvar, *value;

	for (int i = 0; (cvar = Optimize_SpeedCvar(i, &value)); i++)
	{
		if (value && strcmp(cvar, "r_presentation"))
		{
			Cvar_Borrow(cvar, value);
		}
	}
	opt_speed_drawn = !pres ? 0 : pres->modified ? NAN : pres->value;
	Opt_HoldLight();
}

/* the look of a later round: what it has other than the one before goes back and is lent anew in one go, so the player's
   own value, the one that is saved, is the same at any moment, and one that they chose meanwhile waits on */
static void
Opt_LendNext(void)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cvar = VidRules_GfxRow(i)->cvar, *value = Opt_LookValue(i);

		if (value && strcmp(Cvar_VariableString(cvar), value))
		{
			Cvar_GiveBack(cvar);
			Cvar_Borrow(cvar, value);
		}
	}
	Opt_HoldLight();
}

/* the one way back, whatever ends it: the player's settings, and no measurement is on */
static void
Opt_GiveBack(void)
{
	const char *cvar, *value;

	for (int i = 0; (cvar = Optimize_SpeedCvar(i, &value)); i++)
	{
		Cvar_GiveBack(cvar);
	}
	Cvar_GiveBack("r_presentation");
	RTPreset_SetState(&opt_speed_side);
	Cvar_GiveBack("timedemo");
	Opt_SetState(OPT_STATE_NONE);
	opt_look = VIDGFX_SPEED_LOOK;
	opt_hdr = opt_due = 0;
}

/* the preset in use with its look, as the menu knows them. Whether the display shows HDR is asked as it begins, for all of
   the rounds */
static void
Opt_InUse(void)
{
	int hdr = 0;

	opt_rounds.preset = VIDGFX_CUSTOM;
	opt_rounds.look = -1;
	if (opt_in_use)
	{
		opt_in_use(&opt_rounds.preset, &opt_rounds.look, &hdr);
	}
	if (opt_rounds.rounds == GFXROUNDS_MOST)
	{
		opt_rounds.hdr = hdr;
	}
}

/* the microseconds left of GFXROUNDS_ALL, less those of the way back: where the renderer runs another light than the
   player's, the one that they chose meanwhile too, it restarts once more, and a demo loop loads its level again */
static long long
Opt_Left(long long us)
{
	const float own = (float)atof(Cvar_AfterLoan("r_presentation", NULL, NULL));
	const long long back = (opt_speed_drawn == own) ? 0 : opt_speed_took + (opt_speed_ends ? 0 : opt_load);

	return GFXROUNDS_ALL * 1000000LL - (us - opt_run_start) - back;
}

/* the look to time next, -1 for none */
static int
Opt_Next(long long us, int *hdr)
{
	Opt_InUse();
	opt_rounds.secs = Opt_Left(us) / 1000000.0;
	opt_rounds.load = opt_load / 1000000.0;
	return GfxRounds_Next(&opt_rounds, &opt_times, hdr);
}

/* the times of the rounds that are over, saved in place of those from before: how many looks were timed, 0 for none, which leaves
   what was saved. What is saved is of one measurement alone. One that was cut leaves what was saved too where that has more
   looks of this GPU at this size (opt_speed_last.before). A round that read nothing says nothing, here and in what follows.
   Never in a server's line, which would own what is written. One that has ended it by what it changed is over by now
   (Opt_Check), and the times are kept: they are of the rounds before it */
static int
Opt_Keep(int cut)
{
	gfxtimes_t old;
	char text[GFXTIMES_LEN];
	int n = 0;

	for (int i = 0; i < opt_times.n; i++)
	{
		if (opt_times.t[i].ms > 0.0)
		{
			opt_times.t[n++] = opt_times.t[i];
		}
	}
	opt_times.n = n;
	if (!n || Cbuf_ExecutingServerText())
	{
		return 0;
	}
	if (cut && GfxRounds_Read(Cvar_VariableString(VIDGFX_SPEED_CVAR), opt_gpu, &old) && old.w == opt_times.w &&
		old.h == opt_times.h && old.n > n)
	{
		opt_speed_last.before = 1;
		return n;
	}
	if (!GfxRounds_Text(&opt_times, opt_gpu, text, sizeof(text)))
	{
		return 0;
	}
	Cvar_Set(VIDGFX_SPEED_CVAR, text);
	return n;
}

/* the preset in use gets the look that the times ask for, which were just saved, if any (GfxRounds_Change) */
static void
Opt_ChangePreset(void)
{
	const int look = GfxRounds_Change(&opt_rounds, &opt_times);

	if (look < 0 || !opt_change)
	{
		return;
	}
	opt_speed_last.preset = opt_rounds.preset;
	opt_speed_last.change = (look < opt_rounds.look) ? 1 : -1;
	Com_Printf("optimize speed: %s has another look now, %s\n", VidRules_GfxName(opt_rounds.preset),
		(look < opt_rounds.look) ? "a better one that was timed and holds its rate" : "a lighter one: its own is too slow");
	opt_change(opt_rounds.preset, opt_rounds.look, look);
}

/* the frame has another size than the times: a window was folded, turned or resized, or the renderer started again in a mode
   that had waited for it */
static int
Opt_SizeChanged(void)
{
	return (opt_times.n || opt_nframes) && (viddef.width != opt_times.w || viddef.height != opt_times.h);
}

/* the measurement is over: the player's settings back, and what the rounds that are over timed is kept (Opt_Keep); why it ended
   before it was done, NULL when no round was to come any more. A key may end it before the next tick has seen another
   size, or a server's write: the preset in use stays then too */
static void
Opt_SpeedEnd(optend_t how, const char *why)
{
	const int asked = opt_speed_asked == ASK_ASKED;
	const int stays = how == OPT_END_PRESET_STAYS || Opt_SizeChanged() || Cvar_LentWrites() != opt_speed_lent;
	cvar_t *pres;

	opt_speed_last = (optspeed_t){ .cut = how != OPT_END_DONE, .preset = VIDGFX_CUSTOM };
	Q_strlcpy(opt_speed_last.why, why ? why : "", sizeof(opt_speed_last.why));
	Opt_GiveBack();
	/* the player may have picked another one meanwhile. Before the times are saved, for a preset of an older version's save,
	   which names no look, is known by what the times of until now give */
	Opt_InUse();
	opt_speed_last.timed = Opt_Keep(opt_speed_last.cut);
	if (opt_speed_last.before)
	{
		Com_Printf("optimize speed: %s; %d timed, fewer than the last time: that measurement still counts, nothing changed\n",
			opt_speed_last.why, opt_speed_last.timed);
	}
	else if (opt_speed_last.timed)
	{
		Com_Printf("optimize speed: %s%s%d %s timed\n", opt_speed_last.why, why ? "; what was timed counts: " : "",
			opt_speed_last.timed, (opt_speed_last.timed == 1) ? "look" : "looks");
		if (VidRules_GfxWarm(opt_gpu) > 1.0)
		{
			/* the rounds' lines have the times as they were read, by which a look may seem to hold that is given up */
			Com_Printf("optimize speed: each of these times counts %.1f times for the presets, for a device with this chip may "
				"become warm and slower\n", VidRules_GfxWarm(opt_gpu));
		}
		if (!stays)
		{
			opt_rounds.rounds = opt_speed_last.cut ? opt_rounds.rounds : 0;	/* no turn is to come */
			Opt_ChangePreset();
		}
	}
	else
	{
		if (!why)
		{
			Q_strlcpy(opt_speed_last.why, "too few frames in the time", sizeof(opt_speed_last.why));
		}
		Com_Printf("optimize speed: no result, nothing changed: %s\n", opt_speed_last.why);
	}
	/* the renderer runs another light than is in force now: the last round's, or a preset was chosen meanwhile (FIX544), or
	   the one in use has changed */
	pres = Cvar_FindVar("r_presentation");
	opt_speed_restarts = pres && pres->value != opt_speed_drawn;
	if (pres)
	{
		pres->modified = opt_speed_restarts;	/* the next measurement asks it */
	}
	/* on the next frame, outside whatever called this. The restart first: an error ends the line of the other. The one that
	   a round has asked for, and that has not come, is that restart: it starts with what is in force now */
	opt_speed_waits = asked || opt_speed_restarts;
	if (opt_speed_restarts && !asked)
	{
		Cbuf_AddPlayerText("vid_restart\n");
	}
	/* the demo's own connection, not one, or a game, that the player began since */
	if (opt_speed_ends && cls.state != ca_disconnected && Com_ServerState() && !SV_RunsGame())
	{
		Cbuf_AddPlayerText("disconnect\n");
	}
	opt_show_due = opt_speed_shows;
}

/* the round is over: what it read, and the look of the next one, which the next tick plays. With why no other follows, and how
   is the measurement's end. A round that has not begun reads nothing */
static void
Opt_RoundEnd(long long us, optend_t how, const char *why)
{
	const unsigned long n = opt_speed_n[1] - opt_speed_n[0];
	int look = -1, hdr = 0;

	if (!opt_due)
	{
		const double ms = GfxRounds_Time(&opt_times, opt_look, opt_hdr, n, opt_speed_ms[1] - opt_speed_ms[0]);
		char word[VIDGFX_WORDLEN];

		GfxRounds_Add(&opt_times, opt_look, opt_hdr, ms);
		Com_Printf("optimize speed: round %d, %s: %lu frames, %s\n", GFXROUNDS_MOST - opt_rounds.rounds + 1,
			GfxRounds_Word(opt_look, opt_hdr, word), n,
			(ms > 0.0) ? va("%.2f ms each of the GPU's time, %dx%d", ms, opt_times.w, opt_times.h) : "not timed");
		opt_rounds.rounds--;
	}
	if (!why)
	{
		look = Opt_Next(us, &hdr);
	}
	if (look < 0)
	{
		Opt_SpeedEnd(how, why);
		return;
	}
	opt_look = look;
	opt_hdr = hdr;
	opt_due = 1;
}

/* the round's look, and the play of the demo from its start */
static void
Opt_PlayRound(long long us)
{
	const char *next = Cvar_VariableString("nextserver");

	opt_due = 0;
	if (opt_rounds.rounds < GFXROUNDS_MOST)
	{
		Opt_LendNext();
	}
	if (!opt_speed_ends && next[0] && !Cvar_VariableString("nextdemo")[0])
	{
		/* the demo loop goes on behind the page where this demo leaves it (SV_Map takes nextdemo for nextserver) */
		Cvar_Set("nextdemo", next);
	}
	Cvar_Set("metal_presented", "0");
	Cvar_Set("metal_gpu_busy", "");
	opt_pres_last = 0;
	opt_speed_asked = ASK_NONE;
	opt_speed_restart = 0;
	memset(opt_speed_n, 0, sizeof(opt_speed_n));
	memset(opt_speed_ms, 0, sizeof(opt_speed_ms));
	opt_nframes = 0;
	opt_round_start = us;
	opt_serverdata = opt_played = cl_serverdata_count;
	/* a disconnect inside this call is the game the benchmark ends (SV_InitGame's CL_Drop). An
	   ERR_DROP here jumps out of the call with the flag set; the next Optimize_TickAt ends it then. */
	opt_in_play = 1;
	SV_DemoEndReset();
	(opt_play ? opt_play : Opt_EnginePlay)(opt_demo);
	opt_in_play = 0;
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
		const long long load = us - opt_round_start - ((opt_speed_asked == ASK_CAME) ? opt_speed_took : 0);

		if (!opt_times.n)
		{
			/* the size of all the times is that of the first frame that counts: the load before it may have changed it */
			opt_times.w = opt_rounds.w = viddef.width;
			opt_times.h = opt_rounds.h = viddef.height;
		}
		opt_speed_first = us;
		opt_load = Q_max(opt_load, load);
		if (!Opt_Check(us))	/* the way back may be longer by that load */
		{
			return;
		}
	}
	if (sscanf(Cvar_VariableString("metal_gpu_busy"), "%lu %lf", &n, &ms) != 2)
	{
		return;
	}
	opt_speed_n[1] = n;
	opt_speed_ms[1] = ms;
	/* the renderer counts on from round to round: this one's count begins at a reading of its own, however late that is */
	if (!opt_speed_n[0] || (opt_nframes <= OPT_SPEED_WARM_FRAMES && us - opt_speed_first < OPT_SPEED_WARM * 1000000LL))
	{
		opt_speed_n[0] = n;
		opt_speed_ms[0] = ms;
	}
	else if (n - opt_speed_n[0] >= GFXROUNDS_FRAMES)
	{
		Opt_RoundEnd(us, OPT_END_DONE, NULL);
	}
}

/* the checks of every client frame, in every connection state: 0 when they ended the round, or the measurement */
static int
Opt_Check(long long us)
{
	float pres;

	if (Cvar_LentWrites() != opt_speed_lent)
	{
		Opt_SpeedEnd(OPT_END_PRESET_STAYS, "a server's or the demo's text changed a setting");
		return 0;
	}
	/* before all that would read the round: its frames are of the two sizes. The rounds that are over have theirs */
	if (Opt_SizeChanged())
	{
		Opt_SpeedEnd(OPT_END_PRESET_STAYS, "the size of the picture changed");
		return 0;
	}
	if (opt_speed_restarts && opt_speed_asked == ASK_NONE && !opt_due && cl_serverdata_count != opt_played)
	{
		/* not before the client has left the old level: the renderer would load that one again, over the
		   collision model that the play has replaced */
		opt_speed_asked = ASK_ASKED;
		Cmd_ExecuteString("vid_restart");
	}
	if (opt_speed_restart)
	{
		opt_speed_took = us - opt_speed_restart;
		opt_speed_restart = 0;
	}
	/* the demo's end, or the time, in a load too: what this round has timed counts, where it is enough, and it is the last */
	if (opt_speed_over || Opt_Left(us) <= 0)
	{
		Opt_RoundEnd(us, OPT_END_DONE, opt_speed_over ? "the demo ended" : "the time is up");
		return 0;
	}
	/* a game that the player began between two rounds is not written over by the next one's demo */
	if (opt_due && SV_RunsGame())
	{
		Opt_RoundEnd(us, OPT_END_STOPPED, "a game was started");
		return 0;
	}
	/* CL_FixCvarCheats resets it while the configstrings say maxclients is above 1 (a multiplayer
	   demo, or a local multiplayer game the benchmark ends), and a demo's own text may set it */
	if (Cvar_VariableValue("timedemo") != 1.0f)
	{
		Opt_SpeedEnd(OPT_END_PRESET_STAYS,
			"timedemo is not 1 (the cheat check resets it in a multiplayer game or demo, or the demo's text set it)");
		return 0;
	}
	/* the renderer's count of presented frames starts again from 0 at a vid_restart. One before the run's first
	   counted frame is none of its frames: the menu's pages may ask for it as they close (videomenu.c). Who asked for
	   this one is not known */
	pres = Cvar_VariableValue("metal_presented");
	if (pres < opt_pres_last && opt_nframes)
	{
		Opt_SpeedEnd(OPT_END_PRESET_STAYS, "the renderer changed (a vid_restart in the run)");
		return 0;
	}
	opt_pres_last = pres;
	if (opt_nframes && !opt_due && us - opt_speed_first >= GFXROUNDS_SECS * 1000000LL)
	{
		Opt_RoundEnd(us, OPT_END_DONE, NULL);
		return 0;
	}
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
			opt_show_due = opt_speed_shows = 0;
			if (opt_speed_show)
			{
				opt_speed_show();
			}
		}
		return;
	}
	/* CL_Frame never runs inside the play call: a flag still set is an error that jumped out of it
	   (SV_Map's ERR_DROP), and no demo is coming */
	if (opt_in_play)
	{
		opt_in_play = 0;
		Opt_SpeedEnd(OPT_END_STOPPED, "an error inside the play (the console has it), so no demo started");
		return;
	}
	/* a round is played here, where CL_Frame has just run the console's lines, as demomap in one of them would be */
	Opt_Check(us);
	if (opt_due)
	{
		Opt_PlayRound(us);
	}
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
	if (!Optimize_Running() || !Opt_Check(us) || opt_due)
	{
		return;
	}
	/* cl_serverdata_count, the serverdata messages parsed, and not cl.servercount, which a demo takes
	   from its file and which the attract loop's demo may share. It is read here and at the play
	   (Opt_PlayRound) and nowhere else. A frame that has the count of the play is of the game the run
	   began in (the loading plaque draws one inside the play). */
	if (cl_serverdata_count == opt_played)
	{
		return;
	}
	if (cl_serverdata_count != opt_serverdata)
	{
		opt_serverdata = cl_serverdata_count;
		if (opt_nframes)
		{
			opt_speed_over = 1;   /* another level, with its load: the first part is what was timed */
			return;
		}
	}
	Opt_SpeedFrame(us);
}

void
Optimize_Frame(void)
{
	if (Optimize_Running())
	{
		Optimize_FrameAt(Opt_Now());
	}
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
	if (quit)
	{
		/* config.cfg is written next: the player's settings, and the times of the rounds that are over, as after a stop */
		Opt_GiveBack();
		Opt_Keep(1);
		return;
	}
	opt_speed_drawn = Cvar_VariableValue("r_presentation");	/* the renderer starts with it now */
	if (opt_speed_asked == ASK_ASKED)
	{
		opt_speed_asked = ASK_CAME;
		opt_speed_restart = Opt_Now();
	}
}

void
Optimize_DemoEnd(void)
{
	/* inside the play call it is the game the benchmark ended */
	if (Optimize_Running() && !opt_in_play)
	{
		opt_speed_over = 1;   /* the next tick ends it: this may run in the demo's own text, which may write no result */
	}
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
	const char *demo = Opt_SpeedDemo();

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
	/* the default is a recording of the full game; the free demo has another one, q2demo1.dm2 (FIX568) */
	return !Optimize_DemoOk(demo) ? "optimize_demo names no demo" : Opt_Exists(demo) ? NULL :
		strcmp(demo, OPTIMIZE_DEMO_DEFAULT) ? "the demo of optimize_demo is missing" :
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
	const char *why = Optimize_SpeedRefusal();

	opt_speed_shows = opt_speed_next;
	opt_speed_next = 0;
	if (why)
	{
		Com_Printf("optimize speed: refused: %s\n", why);
		if (!Optimize_Running())
		{
			opt_speed_last = (optspeed_t){ .preset = VIDGFX_CUSTOM };
			Q_strlcpy(opt_speed_last.why, why, sizeof(opt_speed_last.why));
			opt_show_due = opt_speed_shows;
		}
		return;
	}
	Q_strlcpy(opt_demo, Opt_SpeedDemo(), sizeof(opt_demo));
	Com_Printf("optimize speed: plays demos/%s up to %d times, %d seconds at most\n", opt_demo,
		GFXROUNDS_MOST, GFXROUNDS_ALL);
	opt_run_start = Opt_Now();
	opt_speed_over = opt_speed_waits = opt_show_due = 0;
	opt_speed_took = opt_load = 0;
	opt_speed_ends = cls.state == ca_disconnected || !cl.attractloop;
	Q_strlcpy(opt_gpu, Cvar_VariableString("r_gpu"), sizeof(opt_gpu));
	opt_times = (gfxtimes_t){ .w = viddef.width, .h = viddef.height };
	opt_rounds = (gfxrounds_t){ .w = viddef.width, .h = viddef.height, .gpu = opt_gpu, .rounds = GFXROUNDS_MOST,
		.runs = GfxRounds_Runs(1, VidRules_ModeMask(Cvar_VariableValue("r_metalfx_modes"))) };
	opt_look = Opt_Next(opt_run_start, &opt_hdr);
	if (opt_look < 0)
	{
		opt_look = VIDGFX_SPEED_LOOK;	/* not where Optimize_SpeedRefusal finds a scaler */
	}
	RTPreset_GetState(&opt_speed_side);
	RTPreset_SetState(&a);
	Opt_Lend();
	Cvar_Borrow("timedemo", "1");
	opt_speed_lent = Cvar_LentWrites();
	Opt_SetState(OPT_STATE_SPEED);
	Opt_PlayRound(opt_run_start);
}

int
Optimize_StopSpeed(void)
{
	if (!Optimize_Running())
	{
		return 0;
	}
	Opt_SpeedEnd(OPT_END_STOPPED, "stopped");
	return 1;
}

const optspeed_t *
Optimize_SpeedLast(void)
{
	return &opt_speed_last;
}

void
Optimize_SetPreset(void (*in_use)(int *preset, int *look, int *hdr), void (*change)(int preset, int was, int look))
{
	opt_in_use = in_use;
	opt_change = change;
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

	if (!strcmp(verb, "speed") && Cmd_Argc() == 2)
	{
		Opt_Speed();
	}
	else if (!strcmp(verb, "cancel") && Cmd_Argc() == 2)
	{
		if (Optimize_Running())
		{
			Opt_SpeedEnd(OPT_END_STOPPED, "cancelled");
		}
		else
		{
			Com_Printf("optimize cancel: no run is on\n");
		}
	}
	else
	{
		Com_Printf("usage: optimize speed | cancel (the search for settings is gone: use vid_preset)\n");
	}
}

void
Optimize_Init(void)
{
	static qboolean added;

	Cvar_Get("optimize_demo", OPTIMIZE_DEMO_DEFAULT, CVAR_ARCHIVE);
	/* the client's: the console may not set it */
	Cvar_Get("optimize_state", "0", CVAR_NOSET);
	Opt_SetState(OPT_STATE_NONE);
	/* reports, no settings: never saved, whoever archives one (FIX483) */
	Cvar_Borrow("optimize_state", NULL);
	Cvar_Borrow("metal_presented", NULL);
	Cvar_Borrow("metal_gpu_busy", NULL);
	opt_speed_next = opt_speed_shows = opt_show_due = opt_speed_over = opt_speed_restarts = opt_speed_waits = 0;
	opt_speed_last = (optspeed_t){ .preset = VIDGFX_CUSTOM };

	if (!added)
	{
		Cmd_AddPlayerCommand("optimize", Optimize_f, OPTIMIZE_SERVER_REFUSAL);
		added = true;
	}
}
