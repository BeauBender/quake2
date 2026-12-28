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
 * What the engine writes into a setting by itself (TASK379, record 0021):
 * the limit of a number, the start of the music again. Nobody chose such a
 * value, so it changes no owner, and the player's own value stays, in every
 * kind of line. The functions are cut out of the client's files, which need
 * SDL (Makefile).
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"

extern sizebuf_t cmd_text;	/* cmdparser.c */
extern cvar_t *qport;	/* netchan.c */

/* what the functions read, of sdl.c and ogg.c */
#define s_volume ew_volume
static cvar_t *s_volume, *ogg_enabled, *ogg_shuffle;
static ogg_status_t ogg_status;
static int snd_scaletable[32][256];
static int ogg_numsamples;
static struct { qboolean saved; int curfile; int numsamples; } ogg_saved_state;

/* and of glimp_sdl3.c, frame.c and menu.c */
#define vid_displayindex ew_displayindex
#define num_displays ew_displays
#define vid_maxfps ew_vid_maxfps
#define cl_maxfps ew_cl_maxfps
#define hand ew_hand
static cvar_t *vid_displayindex, *vid_maxfps, *cl_maxfps, *hand;
static const int num_displays = 2;

static char ew_played[32];
static int ew_sought;

static void
ew_play_track(const char *track, qboolean cdtrack, qboolean immediate)
{
	Q_strlcpy(ew_played, va("%s %d %d", track, cdtrack, immediate), sizeof(ew_played));
	ogg_status = PLAY;
}

#define OGG_PlayTrack ew_play_track
#define OGG_RecoverState ew_recover_state
#define stb_vorbis_seek_frame(file, frame) (ew_sought = (frame))
#include "engine_writes.inc"

/* two parts of Qcommon_Frame */
static void
ew_frame(void)
{
#include "frame_limits.inc"
}

/* a part of PlayerConfig_MenuInit */
static void
ew_player_page(void)
{
#include "hand_limit.inc"
}

typedef struct
{
	const char *cvar;
	const char *past;	/* a value that the engine limits, */
	const char *limit;	/* and to what */
	const char *own;	/* another one of the player's, which is in order */
	void (*run)(void);
} ew_limit_t;

static const ew_limit_t ew_limits[] = {
	{ "viewsize", "110", "100", "90", SCR_CalcVrect },
	{ "viewsize", "30", "40", "90", SCR_CalcVrect },
	{ "viewsize", "none", "40", "90", SCR_CalcVrect },
	{ "scr_conspeed", "0.01", "0.1", "5", SCR_RunConsole },
	{ "s_volume", "3", "2", "0.5", SDL_UpdateScaletable },
	{ "s_volume", "-1", "0", "0.5", SDL_UpdateScaletable },
	{ "vid_maxfps", "2000", "999", "60", ew_frame },
	{ "vid_maxfps", "0", "999", "60", ew_frame },
	{ "cl_maxfps", "300", "250", "60", ew_frame },
	{ "vid_displayindex", "2", "0", "1", ClampDisplayIndexCvar },
	{ "vid_displayindex", "-1", "0", "1", ClampDisplayIndexCvar },
	{ "hand", "3", "0", "1", ew_player_page },
	{ "hand", "-1", "0", "1", ew_player_page },
};

static void (*ew_now)(void);

static void
EwRun_f(void)
{
	ew_now();
}

/* a line of the player's, or of a server's */
static void
ew_line(qboolean server, const char *text)
{
	SZ_Clear(&cmd_text);
	(server ? Cbuf_AddServerText : Cbuf_AddText)(text);
	Cbuf_Execute();
	SZ_Clear(&cmd_text);
}

/* the player's, whatever was there */
static void
ew_own(const char *name, const char *value)
{
	ew_line(false, va("set %s \"%s0\"\nset %s \"%s\"\n", name, value, name, value));
}

enum { EW_NO_LINE, EW_PLAYERS_LINE, EW_SERVERS_LINE, EW_LINES };
static const char *const ew_line_names[] = { "no line", "the player's line", "a server's line" };

static void
ew_run(void (*run)(void), int line)
{
	ew_now = run;

	if (line == EW_NO_LINE)
	{
		run();
	}
	else
	{
		ew_line(line == EW_SERVERS_LINE, "t_ew_run\n");
	}
}

/* what config.cfg holds for name if the game writes it now, "no line" without one */
static const char *
ew_saved(const char *name)
{
	static char value[64];
	char path[512], line[1100], start[64];
	FILE *f;

	snprintf(path, sizeof(path), "%s/engine_writes.cfg", t_tmpdir());
	unlink(path);
	Cvar_WriteVariables(path);
	f = fopen(path, "r");
	T_REQUIRE(f != NULL);
	Q_strlcpy(value, "no line", sizeof(value));
	snprintf(start, sizeof(start), "set %s \"", name);

	while (fgets(line, sizeof(line), f))
	{
		if (!strncmp(line, start, strlen(start)))
		{
			const char *at = line + strlen(start);

			Q_strlcpy(value, at, Q_min(strcspn(at, "\"") + 1, sizeof(value)));
		}
	}

	fclose(f);
	unlink(path);
	return value;
}

/* the value, whose it is, the player's own one under it, and what config.cfg holds */
static void
ew_check(const char *what, const char *name, const char *value, qboolean servers, const char *own)
{
	char want[256], got[256];

	snprintf(want, sizeof(want), "%s, %s, own \"%s\", saved %s", value, servers ? "a server's" : "the player's", own,
		!(Cvar_FindVar(name)->flags & CVAR_ARCHIVE) || servers ? "no line" : value);
	snprintf(got, sizeof(got), "%s, %s, own \"%s\", saved %s", Cvar_VariableString(name),
		Cvar_ServerWrote(name) ? "a server's" : "the player's", Cvar_ServerReplaced(name), ew_saved(name));

	if (strcmp(got, want))
	{
		t_fail(__FILE__, __LINE__, "%s, %s: got %s; want %s", name, what, got, want);
	}
}

static void
ew_setup(void)
{
	stub_client_cvars();
	scr_viewsize = Cvar_Get("viewsize", "100", CVAR_ARCHIVE);
	s_volume = Cvar_Get("s_volume", "0.7", CVAR_ARCHIVE);
	ogg_enabled = Cvar_Get("ogg_enable", "1", CVAR_ARCHIVE);
	ogg_shuffle = Cvar_Get("ogg_shuffle", "0", CVAR_ARCHIVE);
	vid_displayindex = Cvar_Get("vid_displayindex", "0", CVAR_ARCHIVE);
	vid_maxfps = Cvar_Get("vid_maxfps", "300", CVAR_ARCHIVE);
	cl_maxfps = Cvar_Get("cl_maxfps", "-1", CVAR_ARCHIVE);
	hand = Cvar_Get("hand", "0", CVAR_USERINFO | CVAR_ARCHIVE);
	Cmd_AddCommand("t_ew_run", EwRun_f);
}

/* a number that is out of its range is limited: the player's is still theirs and saved, a server's is still the server's
   and not saved, and the player's own one under it is not lost. Whichever line runs while the engine does that */
TEST(engine_a_limit_changes_no_owner)
{
	const viddef_t def = viddef;
	const vrect_t rect = scr_vrect;

	ew_setup();

	for (size_t i = 0; i < ARRLEN(ew_limits); i++)
	{
		const ew_limit_t *l = &ew_limits[i];

		for (int line = 0; line < EW_LINES; line++)
		{
			ew_own(l->cvar, l->past);
			ew_run(l->run, line);
			ew_check(va("the player's %s in %s", l->past, ew_line_names[line]), l->cvar, l->limit, false, "");

			ew_own(l->cvar, l->own);
			ew_line(true, va("set %s %s\n", l->cvar, l->past));
			ew_run(l->run, line);
			ew_check(va("a server's %s in %s", l->past, ew_line_names[line]), l->cvar, l->limit, true, l->own);

			/* the limit is no answer to the player, so it is not the server's old number that comes back */
			ew_own(l->cvar, l->own);
			ew_line(true, va("set %s %s\n", l->cvar, l->limit));
			ew_line(false, va("set %s %s\n", l->cvar, l->past));
			ew_run(l->run, line);
			ew_check(va("the player's %s over a server's %s in %s", l->past, l->limit, ew_line_names[line]),
				l->cvar, l->limit, false, "");
		}

		ew_line(false, va("reset %s\n", l->cvar));
	}

	Cmd_RemoveCommand("t_ew_run");
	viddef = def;
	scr_vrect = rect;
}

/* the sound starts again: the track that played goes on, and the shuffle setting is not touched, in any of its spellings */
TEST(engine_a_sound_restart_leaves_the_shuffle_setting)
{
	static const char *const values[] = { "0", "1", "3", "2.5" };

	ew_setup();
	ew_own("ogg_enable", "1");
	ogg_saved_state.saved = true;
	ogg_saved_state.curfile = 7;
	ogg_saved_state.numsamples = 4711;

	for (size_t i = 0; i < ARRLEN(values); i++)
	{
		const char *v = values[i];

		for (int line = 0; line < EW_LINES; line++)
		{
			ew_own("ogg_shuffle", v);
			ew_played[0] = '\0';
			ogg_status = STOP;
			ew_sought = 0;
			ew_run(ew_recover_state, line);
			ew_check(va("the player's %s in %s", v, ew_line_names[line]), "ogg_shuffle", v, false, "");
			T_EQ_STR(ew_played, "7 0 1");	/* at once, so nothing is shuffled (OGG_PlayTrack) */
			T_EQ_INT(ew_sought, 4711);
			T_EQ_INT(ogg_numsamples, 4711);

			ew_own("ogg_shuffle", "4");
			ew_line(true, va("set ogg_shuffle %s\n", v));
			ew_run(ew_recover_state, line);
			ew_check(va("a server's %s in %s", v, ew_line_names[line]), "ogg_shuffle", v, true, "4");
		}
	}

	ew_line(false, "reset ogg_shuffle\n");
	Cmd_RemoveCommand("t_ew_run");
}

/* the settings that a multiplayer game fixes and that the game module saves */
static const struct { const char *name, *fixed, *own, *next; } ew_lent[] = {
	{ "g_footsteps", "1", "0", "2" },
	{ "g_machinegun_norecoil", "0", "1", "2" },
	{ "g_swap_speed", "1", "4", "6" },
};

/* how a multiplayer game ends for the client */
enum { EW_DISCONNECTED, EW_ALONE, EW_NO_ADDRESS, EW_ENDS };

static void
ew_join(const char *clients)
{
	cls.state = ca_active;
	Q_strlcpy(cl.configstrings[CS_MAXCLIENTS], clients, sizeof(cl.configstrings[0]));
	stub_client_cheats();
}

static void
ew_leave(int end)
{
	if (end == EW_DISCONNECTED)
	{
		CL_Disconnect();
		return;
	}

	/* a game for one starts here, or the address was no good (CL_CheckForResend) */
	cls.state = (end == EW_ALONE) ? ca_active : ca_disconnected;
	Q_strlcpy(cl.configstrings[CS_MAXCLIENTS], (end == EW_ALONE) ? "1" : "", sizeof(cl.configstrings[0]));
	stub_client_cheats();
}

static void
ew_lent_check(const char *what, const char *name, const char *value, const char *saved)
{
	if (strcmp(Cvar_VariableString(name), value) || strcmp(ew_saved(name), saved))
	{
		t_fail(__FILE__, __LINE__, "%s, %s: got %s, saved %s; want %s, saved %s", name, what,
			Cvar_VariableString(name), ew_saved(name), value, saved);
	}
}

static void
EwVisit(void *arg)
{
	const int end = *(const int *)arg;

	stub_client_cvars();

	/* the end of a game sends a goodbye; no test before may have set the channel up */
	if (!qport)
	{
		Netchan_Init();
	}

	for (size_t i = 0; i < ARRLEN(ew_lent); i++)
	{
		const char *name = ew_lent[i].name, *fixed = ew_lent[i].fixed, *own = ew_lent[i].own, *next = ew_lent[i].next;

		Cvar_Get(name, fixed, CVAR_ARCHIVE);	/* as the game module does */
		ew_own(name, own);
		ew_join("8");
		ew_lent_check("in the game", name, fixed, own);

		/* a server's line changes nothing, and nothing of the player's */
		ew_line(true, va("set %s 7\n", name));
		stub_client_cheats();
		ew_lent_check("after a server's line", name, fixed, own);

		/* on the way to the next level nothing is known of it */
		cl.configstrings[CS_MAXCLIENTS][0] = '\0';
		stub_client_cheats();
		ew_lent_check("between two levels", name, fixed, own);
		ew_join("8");

		ew_leave(end);
		ew_check("after the game", name, own, false, "");

		/* what the player asks for in the game they have after it */
		ew_join("8");
		ew_line(false, va("set %s %s\n", name, next));
		stub_client_cheats();
		ew_lent_check("a new one of the player's", name, fixed, next);
		ew_leave(end);
		ew_check("the new one after the game", name, next, false, "");

		/* a server's value from before is as it was, with the player's own one under it */
		ew_own(name, own);
		ew_line(true, va("set %s %s\n", name, next));
		ew_join("8");
		ew_lent_check("over a server's", name, fixed, "no line");
		ew_leave(end);
		ew_check("a server's after the game", name, next, true, own);

		/* in a program that has loaded no game module: config.cfg has set the player's, and nobody has said that it is saved */
		ew_own(name, own);
		Cvar_FindVar(name)->flags = 0;
		stub_client_cheats_anew();
		ew_join("8");
		ew_lent_check("without the game module", name, fixed, own);
		ew_leave(end);
		ew_check("without the game module, after the game", name, own, false, "");
	}

	/* a toggle counts from the own 0, not from the lent 1 (FIX549) */
	Cvar_Get("g_footsteps", "1", CVAR_ARCHIVE);
	ew_own("g_footsteps", "0");
	ew_join("8");
	ew_line(false, "toggle g_footsteps\n");
	ew_lent_check("after a toggle", "g_footsteps", "1", "1");
	ew_leave(end);
	ew_check("the toggled one after the game", "g_footsteps", "1", false, "");

	/* the others are the engine's or are not saved: they stay as the game left them */
	Cvar_Get("cl_kickangles", "1", 0);
	ew_line(false, "set cl_kickangles 0\n");
	ew_join("8");
	ew_leave(end);
	T_EQ_STR(Cvar_VariableString("cl_kickangles"), "1");
}

/* a visit to a multiplayer game does not cost the player their own footsteps, recoil and weapon speed: config.cfg has them
   all along, and they are in force again after it, however it ends */
TEST(engine_a_multiplayer_game_gives_the_players_values_back)
{
	static char out[65536];

	for (int end = 0; end < EW_ENDS; end++)
	{
		if (t_expect_exit(EwVisit, &end, out, sizeof(out)))
		{
			t_fail(__FILE__, __LINE__, "end %d: %.2000s", end, out);
		}
	}
}

/* FIX549: the limits of the view size hold for one that waits too, a frame later, or the next step back would do nothing */
TEST(engine_writes_limit_the_view_size_that_waits)
{
	static const struct { const char *own, *there, *back, *want; } rows[] = {
		{ "90", "sizeup\n", "sizedown\n", "90" }, { "50", "sizedown\n", "sizeup\n", "50" },
		{ "60", "\n", "\n", "100" },	/* a server's 200, over the own 60 */
	};
	const vrect_t rect = scr_vrect;
	char old[64];

	ew_setup();
	Q_strlcpy(old, Cvar_VariableString("viewsize"), sizeof(old));

	for (int n = 0; n < (int)ARRLEN(rows) * 2; n++)
	{
		const int servers = n / 2 == 2;

		Cvar_SetByPlayer("viewsize", rows[n / 2].own);
		ew_line(true, servers ? "set viewsize 200\n" : "\n");
		if (n & 1)
		{
			Cvar_Borrow("viewsize", "100");
		}
		for (int k = 0; k < 4; k++)
		{
			Cbuf_AddText((k < 3) ? rows[n / 2].there : rows[n / 2].back);
			Cbuf_Execute();
			SCR_CalcVrect();
		}
		T_EQ_STR(Cvar_AfterLoan("viewsize", NULL, NULL), rows[n / 2].want);
		Cvar_GiveBack("viewsize");
		T_EQ_STR(Cvar_VariableString("viewsize"), rows[n / 2].want);
		T_EQ_INT(Cvar_ServerWrote("viewsize"), servers ? TEXT_SERVER : TEXT_PLAYER);
		T_EQ_STR(Cvar_OwnString("viewsize"), servers ? rows[n / 2].own : rows[n / 2].want);
	}
	Cvar_SetByPlayer("viewsize", old);
	scr_vrect = rect;
	Cmd_RemoveCommand("t_ew_run");
}
