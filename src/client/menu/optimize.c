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
 * "optimize speed" (TASK374), the row "measure speed" of the video page: one
 * short play of the benchmark (timedemo 1 on optimize_demo) in one known look
 * (VIDGFX_SPEED_LOOK), at most OPT_SPEED_MOST seconds, whose result is the
 * speed of the GPU in VIDGFX_SPEED_CVAR and nothing else. It takes the
 * renderer's own reading of the GPU's time (metal_gpu_busy), no frame rate,
 * and the cvars it sets are borrowed (Cvar_Borrow), so config.cfg keeps the
 * player's while it runs. The search for settings that this file was written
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
#include "header/optimize.h"

/* src/server/sv_init.c: what demomap calls */
void SV_Map(qboolean attractloop, char *levelstring, qboolean loadgame, qboolean isautosave);

#define OPTIMIZE_DEMO_DEFAULT "demo1.dm2"
#define OPT_MAXDEMO 64

/* optimize_state while the speed is measured: the renderer writes metal_gpu_busy by it (rm_main.c). 0 is none; 1 and 2
   were the search's */
#define OPT_STATE_NONE 0
#define OPT_STATE_SPEED 3

/* optimize speed: the seconds it may take, those after which it stops, which leaves the rest to one frame or a load
   that is on then and to the way back; and the frames or seconds left out at the start, and the frames timed */
#define OPT_SPEED_MOST 15
#define OPT_SPEED_STOP 13
#define OPT_SPEED_WARM_FRAMES 60
#define OPT_SPEED_WARM 3
#define OPT_SPEED_FRAMES 300

static void (*opt_play)(const char *demo);
static int (*opt_exists)(const char *demo);
static long long (*opt_clock)(void);

static int opt_state;            /* OPT_STATE_* */
static int opt_in_play;          /* inside the play call: a disconnect there is the game the benchmark ends */
static char opt_demo[OPT_MAXDEMO];
static long long opt_run_start;
static int opt_nframes;          /* the demo's frames so far */
static int opt_played;           /* cl_serverdata_count at the play: a frame that still has it is the old game's */
static int opt_serverdata;       /* cl_serverdata_count of the frames counted */
static float opt_pres_last;      /* metal_presented when last read: it only goes back when the renderer restarts */
static void (*opt_speed_show)(void);
static int opt_speed_next;       /* Optimize_SpeedFromMenu: the next optimize speed is the menu's */
static int opt_speed_shows;      /* the menu asked for it: its page opens again at the end */
static int opt_show_due;         /* it ended: on the next tick */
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

/* cl_screen.c draws it; NULL while nothing is measured */
const char *
M_OptimizeText(void)
{
	if (!Optimize_Running())
	{
		return NULL;
	}
	/* a tap where there may be no key, as the help line of "measure speed" says it (videomenu.c) */
	return (VidRules_Platform() == VIDPLAT_MAC) ? "measuring speed: Esc or menu stops it" :
		"measuring speed: a tap or menu stops it";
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
		{ "gl1_waterwarp", "1.0" }, { "r_water_ripple", "0" }, { "r_bloom", "0" }, { "gl3_colorlight", "1" }, { "gl_zfix", "0" }, { "r_shadows", "0" }, { "gl1_stencilshadow", "0" }, { "metal_lightmap_filter", "0" }, { "r_marks", "0" }, { "r_detail", "0" },
		{ "r_detail_color", "1" }, { "r_detail_bump", "1" }, { "r_detail_shape", "1" }, { "r_detail_scale", "1" }, { "r_detail_shine", "1" },
		{ "r_rt_air", "0" }, { "r_rt_mood", "0" }, { "r_rt_mood_strength", "0.75" },
		{ "r_screens", "0" },
		{ "r_screens_sharp", "0" },
		{ "r_material", "0" },   /* TASK451: a wall's shine by its class is a read of its texture more a pixel; the looks' times are without it */
		{ "r_rt_mirror_models", "0" },   /* TASK442: the models' table for the water's mirror, built each frame with r_rt_water on, as here */
		{ "r_rt_windows", "0" },   /* TASK462: a window's mirror is a ray a pixel of glass in the water's pass; the looks' times are without it */
		{ "r_rt_gloss", "0" },   /* TASK430: metal that answers the lamps is up to nine rays more a pixel of a polished class; the looks' times are without it */
		{ "gl_texturemode", "GL_LINEAR_MIPMAP_NEAREST" }, { "r_gunfov", "80" }, { "hand", "0" },
		{ "gl1_particle_min_size", "2" }, { "gl1_particle_max_size", "40" }, { "gl1_particle_size", "40" },
		{ "gl1_particle_att_a", "0.01" }, { "gl1_particle_att_b", "0.0" }, { "gl1_particle_att_c", "0.01" },
		{ "gl1_particle_square", "0" }, { "gl1_pointparameters", "1" }, { "metal_particle_cap", "0" }, { "r_particle_fade", "0" }, { "r_particle_soft", "0" }, { "r_refract", "0" }, { "r_2d_brightness", "1" },
		{ "r_md5_glow", "0" },   /* the glow pictures add a draw a model (TASK424); the looks' times are without them */
		{ "r_skin_detail", "0" },   /* the railgun's detail adds reads to each of its pixels (TASK437); likewise */
		{ "r_burst", "0" },   /* the fire in an explosion's place marches through a volume for each of its pixels (TASK457); likewise */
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

/* the checks of every client frame, in every connection state: 0 when they ended the measurement */
static int
Opt_Check(long long us)
{
	float pres;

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
	/* CL_FixCvarCheats resets it while the configstrings say maxclients is above 1 (a multiplayer
	   demo, or a local multiplayer game the benchmark ends), and a demo's own text may set it */
	if (Cvar_VariableValue("timedemo") != 1.0f)
	{
		Opt_SpeedEnd("timedemo is not 1 (the cheat check resets it in a multiplayer game or demo, or the demo's text set it)");
		return 0;
	}
	/* the renderer's count of presented frames starts again from 0 at a vid_restart. One before the run's first
	   counted frame is none of its frames: the menu's pages may ask for it as they close (videomenu.c) */
	pres = Cvar_VariableValue("metal_presented");
	if (pres < opt_pres_last && opt_nframes)
	{
		Opt_SpeedEnd("the renderer changed (a vid_restart in the run)");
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
		Opt_SpeedEnd("an error inside the play (the console has it), so no demo started");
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
	   (Opt_Speed) and nowhere else. A frame that has the count of the play is of the game the run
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
		Opt_SpeedLook(0);
		RTPreset_SetState(&opt_speed_side);
		Cvar_GiveBack("timedemo");
		Opt_SetState(OPT_STATE_NONE);
		return;
	}
	opt_speed_drawn = Cvar_VariableValue("r_presentation");	/* the renderer starts with it now */
	if (opt_speed_restarts && !opt_speed_took)
	{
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
	opt_nframes = 0;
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
	opt_played = cl_serverdata_count;
	/* a disconnect inside this call is the game the benchmark ends (SV_InitGame's CL_Drop). An
	   ERR_DROP here jumps out of the call with the flag set; the next Optimize_TickAt ends it then. */
	opt_in_play = 1;
	SV_DemoEndReset();
	(opt_play ? opt_play : Opt_EnginePlay)(opt_demo);
	opt_in_play = 0;
}

int
Optimize_StopSpeed(void)
{
	if (!Optimize_Running())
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

	if (!strcmp(verb, "speed") && Cmd_Argc() == 2)
	{
		Opt_Speed();
	}
	else if (!strcmp(verb, "cancel") && Cmd_Argc() == 2)
	{
		if (Optimize_Running())
		{
			Opt_SpeedEnd("cancelled");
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
	opt_speed_why[0] = '\0';

	if (!added)
	{
		Cmd_AddPlayerCommand("optimize", Optimize_f, OPTIMIZE_SERVER_REFUSAL);
		added = true;
	}
}
