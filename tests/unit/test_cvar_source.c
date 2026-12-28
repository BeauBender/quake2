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
 * A cvar value a server line wrote is the server's (FIX158): `vstr` of
 * it queues it as server text, and a line that expands it with `$`
 * runs as the server's, until the player's text writes the cvar again.
 * Without this, a server stufftexts `set x "<gated command>"` and the
 * player's own `vstr x`, or a line with `$x`, runs the value as the
 * player's, past every command that reads Cbuf_ExecutingServerText()
 * (FIX151). It is FIX156's rule for aliases and binds, for cvars.
 *
 * The probe is FIX151's, as in test_alias_source.c: the real upscale
 * gate, CL_UpscaleAllowed, on the local server with demo byte 0 and the
 * server showing a cinematic, where only the line's source can refuse
 * it. The probe is registered player-only as upscale_textures is
 * (Cmd_AddPlayerCommand, TASK284), so a server's line is refused before
 * the gate: a run is a call or a refusal, and only a call is let
 * through. Every case drives the real Cvar_Set_f, Cvar_Command, Cmd_Vstr_f,
 * Cmd_MacroExpandString and Cbuf_Execute.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/server/header/server.h"
#include "../../src/client/header/upscale.h"
#include "../../src/client/menu/header/vidrules.h"

extern sizebuf_t cmd_text;      /* src/common/cmdparser.c */
extern char defer_text_buf[];   /* src/common/cmdparser.c */

#define CS_REFUSAL "t_cs_probe: refused from a server's text\n"

static int probe_runs;    /* the probe was called */
static int probe_allowed; /* and the gate let it through */
static int saved_state;

/* Stands in for upscale_textures. */
static void
T_CsProbe_f(void)
{
	probe_runs++;

	if (CL_UpscaleAllowed(1, 1, 0))
	{
		probe_allowed++;
	}
}

static void
cs_setup(void)
{
	if (!Cmd_Exists("t_cs_probe"))
	{
		Cmd_AddPlayerCommand("t_cs_probe", T_CsProbe_f, CS_REFUSAL);
	}

	SZ_Clear(&cmd_text);
	defer_text_buf[0] = 0;
	probe_runs = 0;
	probe_allowed = 0;
	t_console_reset();

	/* a cinematic: the server state alone refuses nothing */
	saved_state = Com_ServerState();
	Com_SetServerState(ss_cinematic);
}

static void
cs_teardown(void)
{
	Com_SetServerState(saved_state);
	SZ_Clear(&cmd_text);
}

/* How often the probe's line ran: the probe called, or refused by the
   player-only registry, which prints CS_REFUSAL instead. */
static int
cs_runs(void)
{
	const char *s;
	int n;

	n = probe_runs;

	for (s = t_console(); (s = strstr(s, CS_REFUSAL)) != NULL; s++)
	{
		n++;
	}

	return n;
}

/* A line the server sent, run to the end. */
static void
server_line(const char *text)
{
	Cbuf_AddServerText(text);
	Cbuf_Execute();
}

/* A line the player typed, run to the end. */
static void
player_line(const char *text)
{
	Cbuf_AddText(text);
	Cbuf_Execute();
}

/* The server sets a cvar, the player's `vstr` runs it: the value is
   the server's. */
TEST(cvar_server_set_vstr_runs_as_server)
{
	cs_setup();

	server_line("set t_cs1 \"t_cs_probe\"\n");
	player_line("vstr t_cs1\n");

	T_EQ_INT(cs_runs(), 1);    /* the value ran */
	T_EQ_INT(probe_allowed, 0); /* as the server's */

	cs_teardown();
}

/* The same through `$` expansion: the command itself, or only an
   argument of it, from the server's value makes the line the
   server's. */
TEST(cvar_server_set_macro_runs_as_server)
{
	cs_setup();

	server_line("set t_cs2 \"t_cs_probe\"\n");
	player_line("$t_cs2\n");

	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);

	server_line("set t_cs2a \"1\"\n");
	player_line("t_cs_probe $t_cs2a\n");

	T_EQ_INT(cs_runs(), 2);
	T_EQ_INT(probe_allowed, 0);

	cs_teardown();
}

/* A value the player set runs as the player's, through both. */
TEST(cvar_player_set_runs_as_player)
{
	cs_setup();

	player_line("set t_cs3 \"t_cs_probe\"\n");
	player_line("vstr t_cs3\n");
	player_line("$t_cs3\n");

	T_EQ_INT(cs_runs(), 2);
	T_EQ_INT(probe_allowed, 2);

	cs_teardown();
}

/* Cvar_ServerReplaced (FIX444): the value before the first of the server's lines, whichever way they write it. */
TEST(cvar_server_replaced_is_the_value_before_its_first_line)
{
	cs_setup();
	Com_SetServerState(ss_dead);

	T_EQ_STR(Cvar_ServerReplaced("t_cs_none"), "");
	player_line("set t_cs_r 1\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "");
	server_line("set t_cs_r 1\n");           /* changes nothing */
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "");
	server_line("set t_cs_r 2\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "1");
	server_line("set t_cs_r 3\nset t_cs_r 4 a\ntoggle t_cs_r 5 6\nt_cs_r 7\nset t_cs_r 1\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "1");

	/* the player's value again, and the next line of the server's */
	player_line("set t_cs_r 8\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "");
	server_line("set t_cs_r 9 a\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "8");
	Cvar_SetByPlayer("t_cs_r", "9");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "");
	server_line("inc t_cs_r\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "9");

	/* the engine's write, a menu's say: what the next line replaces is not the value kept */
	Cvar_Set("t_cs_r", "11");
	T_CHECK(Cvar_ServerWrote("t_cs_r"));
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "");
	server_line("set t_cs_r 9\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "");
	player_line("set t_cs_r 8\n");
	server_line("set t_cs_r 9\n");
	Cvar_Set("t_cs_r", "9");                 /* changes nothing */
	T_EQ_STR(Cvar_ServerReplaced("t_cs_r"), "8");

	/* one that the server creates replaces nothing, also after the player's reset to its value */
	server_line("set t_cs_new 5\nset t_cs_new2 5 a\n");
	T_CHECK(Cvar_ServerWrote("t_cs_new") && Cvar_ServerWrote("t_cs_new2"));
	T_EQ_STR(Cvar_ServerReplaced("t_cs_new"), "");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_new2"), "");
	player_line("set t_cs_new 6\nreset t_cs_new\n");
	T_CHECK(Cvar_ServerWrote("t_cs_new"));
	T_EQ_STR(Cvar_ServerReplaced("t_cs_new"), "");

	/* a latched one: the value it held, or the one that waited */
	Cvar_Get("t_cs_l", "0", CVAR_LATCH);
	server_line("set t_cs_l 1\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_l"), "0");
	player_line("set t_cs_l 2\n");
	Com_SetServerState(ss_cinematic);
	player_line("set t_cs_l 3\n");
	server_line("set t_cs_l 4\n");
	T_EQ_STR(Cvar_VariableString("t_cs_l"), "2");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_l"), "3");

	cs_teardown();
}

/* Cvar_SetByPlayer, the menu's write (FIX426): the value is the
   player's from C too, outside any line, the server's own value
   included. A write that leaves the server's value in the cvar, because
   it is refused or waits latched, leaves it the server's. */
TEST(cvar_set_by_player_takes_only_its_own_value)
{
	cs_setup();
	Com_SetServerState(ss_dead);   /* so the latched cvar takes the server's value */

	server_line("set t_cs_menu 1\n");
	Cvar_SetByPlayer("t_cs_menu", "1");
	T_CHECK(!Cvar_ServerWrote("t_cs_menu"));

	Cvar_Get("t_cs_latch", "0", CVAR_LATCH);
	Cvar_Get("t_cs_info", "0", CVAR_USERINFO);
	server_line("set t_cs_latch 5\nset t_cs_info 5\n");
	T_CHECK(Cvar_ServerWrote("t_cs_latch"));
	T_CHECK(Cvar_ServerWrote("t_cs_info"));

	Com_SetServerState(ss_cinematic);
	Cvar_SetByPlayer("t_cs_latch", "6");
	T_EQ_STR(Cvar_VariableString("t_cs_latch"), "5");
	T_CHECK(Cvar_ServerWrote("t_cs_latch"));

	Cvar_SetByPlayer("t_cs_info", "a\\b");
	T_EQ_STR(Cvar_VariableString("t_cs_info"), "5");
	T_CHECK(Cvar_ServerWrote("t_cs_info"));

	Cvar_SetByPlayer("t_cs_info", "6");
	T_CHECK(!Cvar_ServerWrote("t_cs_info"));

	cs_teardown();
}

static void
T_CsByPlayer_f(void)
{
	Cvar_SetByPlayer("t_cs_menu", Cmd_Argv(1));
}

/* In a line the line's owner has the value: a server's stays the
   server's, the same value and another. */
TEST(cvar_set_by_player_in_a_line)
{
	cs_setup();

	if (!Cmd_Exists("t_cs_by_player"))
	{
		Cmd_AddCommand("t_cs_by_player", T_CsByPlayer_f);
	}

	server_line("set t_cs_menu 1\n");
	server_line("t_cs_by_player 1\n");
	T_CHECK(Cvar_ServerWrote("t_cs_menu"));
	server_line("t_cs_by_player 2\n");
	T_EQ_STR(Cvar_VariableString("t_cs_menu"), "2");
	T_CHECK(Cvar_ServerWrote("t_cs_menu"));
	player_line("t_cs_by_player 2\n");
	T_CHECK(!Cvar_ServerWrote("t_cs_menu"));

	cs_teardown();
}

/* The player writes the server's cvar again, with `set` or with the
   bare `name value` form: it is the player's. A server line that
   writes the value it already has leaves it the player's; one that
   writes another makes it the server's again. */
TEST(cvar_player_redefines_server_cvar)
{
	cs_setup();

	server_line("set t_cs4 \"t_cs_probe\"\n");
	player_line("vstr t_cs4\n");
	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);

	/* another value, now the player's (the same value would change no
	   owner) */
	player_line("set t_cs4 \"t_cs_probe 2\"\n");
	player_line("vstr t_cs4\n");
	player_line("$t_cs4\n");
	T_EQ_INT(cs_runs(), 3);
	T_EQ_INT(probe_allowed, 2);

	/* the server writes the same value: still the player's */
	server_line("set t_cs4 \"t_cs_probe 2\"\n");
	player_line("vstr t_cs4\n");
	T_EQ_INT(cs_runs(), 4);
	T_EQ_INT(probe_allowed, 3);

	/* the server writes another value: the server's */
	server_line("set t_cs4 \"t_cs_probe 1\"\n");
	player_line("vstr t_cs4\n");
	T_EQ_INT(cs_runs(), 5);
	T_EQ_INT(probe_allowed, 3);

	/* the bare form, from the player */
	player_line("t_cs4 t_cs_probe\n");
	player_line("vstr t_cs4\n");
	T_EQ_INT(cs_runs(), 6);
	T_EQ_INT(probe_allowed, 4);

	cs_teardown();
}

/* A cvar the player's line sets from the server's value is the
   server's too: the line that wrote it was. */
TEST(cvar_copied_from_server_value)
{
	cs_setup();

	server_line("set t_cs5 \"t_cs_probe\"\n");
	player_line("set t_cs5b $t_cs5\n");
	player_line("vstr t_cs5b\n");

	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);

	cs_teardown();
}

/* A write from the engine's own code, outside any line, keeps the
   mark: no text wrote the value, so nothing makes it the player's. */
TEST(cvar_engine_write_keeps_mark)
{
	cs_setup();

	server_line("set t_cs6 \"t_cs_probe\"\n");
	Cvar_Set("t_cs6", "t_cs_probe 1");
	player_line("vstr t_cs6\n");

	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);

	/* and the player's write still takes it */
	player_line("set t_cs6 \"t_cs_probe\"\n");
	player_line("vstr t_cs6\n");

	T_EQ_INT(cs_runs(), 2);
	T_EQ_INT(probe_allowed, 1);

	cs_teardown();
}

/* The server's `$` value makes only its own line the server's: the
   player's text after it, on the same buffer and the next, stays the
   player's. */
TEST(cvar_macro_leaves_player_text_after_it)
{
	cs_setup();

	server_line("set t_cs7 \"t_cs_probe\"\n");
	player_line("$t_cs7; t_cs_probe\nt_cs_probe\n");

	T_EQ_INT(cs_runs(), 3);
	T_EQ_INT(probe_allowed, 2);

	/* and `vstr`: the text queued behind the value keeps its source */
	player_line("vstr t_cs7; t_cs_probe\n");

	T_EQ_INT(cs_runs(), 5);
	T_EQ_INT(probe_allowed, 3);

	cs_teardown();
}

/* A player's write of the value a server's cvar already holds does not
   take it: the player takes a value back by writing another one. */
TEST(cvar_player_same_value_keeps_server)
{
	cs_setup();

	server_line("set t_cs8 \"t_cs_probe\"\n");
	player_line("set t_cs8 \"t_cs_probe\"\n");
	player_line("vstr t_cs8\n");
	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);
	T_CHECK(Cvar_ServerWrote("t_cs8"));

	cs_teardown();
}

/* `set <x> <v> a` is a write too: the same value from the server leaves
   the player's cvar the player's, another takes it over. */
TEST(cvar_rv_flagged_same_value_keeps_player)
{
	cs_setup();
	player_line("set t_cs9 \"t_cs_probe\" a\n");
	server_line("set t_cs9 \"t_cs_probe\" a\n");
	player_line("vstr t_cs9\n");
	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 1);
	server_line("set t_cs9 \"t_cs_probe 1\" a\n");
	player_line("vstr t_cs9\n");
	T_EQ_INT(cs_runs(), 2);
	T_EQ_INT(probe_allowed, 1);
	cs_teardown();
}

/* A line run outside Cbuf_Execute (EXEC_NOW) that raises the source
   with `$` gives it back when it ends. */
TEST(cvar_rv_exec_now_raise_ends_with_line)
{
	cs_setup();
	server_line("set t_cs10 \"1\"\n");
	Cbuf_ExecuteText(EXEC_NOW, "t_cs_probe $t_cs10");
	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);
	T_CHECK(!Cbuf_ExecutingServerText());
	Cbuf_ExecuteText(EXEC_NOW, "t_cs_probe");
	T_EQ_INT(cs_runs(), 2);
	T_EQ_INT(probe_allowed, 1);
	Cbuf_ResetSource();
	cs_teardown();
}

static void
T_CsRaise_f(void)
{
	Com_Error(ERR_DROP, "t_cs_raise");
}

/* Com_Error ends the line it was raised in: an engine write after it is
   outside any line and keeps the mark. */
TEST(cvar_com_error_ends_line_count)
{
	cs_setup();
	if (!Cmd_Exists("t_cs_raise"))
	{
		Cmd_AddCommand("t_cs_raise", T_CsRaise_f);
	}

	server_line("set t_cs11 \"t_cs_probe\"\n");
	Cbuf_AddServerText("t_cs_raise\n");
	T_EXPECT_DROP(Cbuf_Execute());
	T_EQ_INT(Cmd_ExecutingLine(), 0);

	Cvar_Set("t_cs11", "t_cs_probe 1");
	T_CHECK(Cvar_ServerWrote("t_cs11"));
	player_line("vstr t_cs11\n");
	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);
	cs_teardown();
}

/* The server's own config.cfg round trip: a game directory change
   writes config.cfg and runs it as the player's text. The replay
   writes the value the cvar holds, so it cannot take the cvar. */
TEST(cvar_zrv_game_dir_round_trip)
{
	char path[MAX_OSPATH];
	FILE *f;

	cs_setup();
	server_line("set t_cs12 \"t_cs_probe\" a\n");
	player_line("vstr t_cs12\n");
	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);
	T_CHECK(Cvar_ServerWrote("t_cs12"));

	/* what CL_WriteConfiguration writes */
	Com_sprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());
	f = Q_fopen(path, "w");
	T_REQUIRE(f != NULL);
	fprintf(f, "// generated by quake, do not modify\n");
	fclose(f);
	Cvar_WriteVariables(path);

	/* a remote client: no local server, `game` applies at once */
	Com_SetServerState(ss_dead);
	server_line("game t_cs_mod\n");
	Com_SetServerState(ss_cinematic);

	player_line("vstr t_cs12\n");
	T_EQ_INT(cs_runs(), 2);
	T_CHECK(Cvar_ServerWrote("t_cs12"));
	T_EQ_INT(probe_allowed, 0);

	Com_SetServerState(ss_dead);
	player_line("game \"\"\n");
	cs_teardown();
}

/* The two-game-change route: the server's value reaches a config.cfg,
   the server changes it, and a later `game` replays the stale file.
   The writer never saves a marked cvar, so no file can carry it. */
TEST(cvar_zrv_two_game_change_route)
{
	char path[MAX_OSPATH];
	FILE *f;

	cs_setup();
	server_line("set t_cs13 \"t_cs_probe\" a\n");
	T_CHECK(Cvar_ServerWrote("t_cs13"));

	Com_sprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());
	f = Q_fopen(path, "w");
	T_REQUIRE(f != NULL);
	fprintf(f, "// generated by quake, do not modify\n");
	fclose(f);
	Cvar_WriteVariables(path);

	Com_SetServerState(ss_dead);
	server_line("game t_cs_mod\n");
	server_line("set t_cs13 \"echo harmless\" a\n");
	server_line("game \"\"\n");
	Com_SetServerState(ss_cinematic);

	T_CHECK(Cvar_ServerWrote("t_cs13"));
	player_line("vstr t_cs13\n");
	T_EQ_INT(cs_runs(), 0);
	T_EQ_INT(probe_allowed, 0);

	Com_SetServerState(ss_dead);
	player_line("game \"\"\n");
	cs_teardown();
}

static int
file_has(const char *path, const char *needle)
{
	char buf[8192];
	size_t n;
	FILE *f;

	f = Q_fopen(path, "r");
	T_REQUIRE(f != NULL);
	n = fread(buf, 1, sizeof(buf) - 1, f);
	buf[n] = 0;
	fclose(f);

	return strstr(buf, needle) != NULL;
}

/* The writer: no cvar a server wrote is in the file. */
TEST(cvar_zrv_writer_skips_marked)
{
	char path[MAX_OSPATH];
	FILE *f;

	cs_setup();
	server_line("set t_cs14 \"srv_val\" a\n");
	player_line("set t_cs15 \"plr_val\" a\n");
	T_CHECK(Cvar_ServerWrote("t_cs14"));
	T_CHECK(!Cvar_ServerWrote("t_cs15"));

	Com_sprintf(path, sizeof(path), "%s/config_w.cfg", FS_Gamedir());
	f = Q_fopen(path, "w");
	T_REQUIRE(f != NULL);
	fclose(f);
	Cvar_WriteVariables(path);
	T_CHECK(!file_has(path, "set t_cs14 "));
	T_CHECK(file_has(path, "set t_cs15 \"plr_val\""));

	/* the player writes a different value: it is theirs, and saved */
	player_line("set t_cs14 \"mine\" a\n");
	T_CHECK(!Cvar_ServerWrote("t_cs14"));
	f = Q_fopen(path, "w");
	T_REQUIRE(f != NULL);
	fclose(f);
	Cvar_WriteVariables(path);
	T_CHECK(file_has(path, "set t_cs14 \"mine\""));

	cs_teardown();
}

/* Writes the cvar file, empty first. */
static void
write_cfg(const char *path)
{
	FILE *f = Q_fopen(path, "w");

	T_REQUIRE(f != NULL);
	fclose(f);
	Cvar_WriteVariables(path);
}

/* FIX168 round 2: a server write marks the cvar and the file omits it,
   whatever the player held before (the skip is FIX158's). The player's
   own later write is saved. */
TEST(cvar_fix168_file_omits_marked_until_player_writes)
{
	char path[MAX_OSPATH];

	cs_setup();
	player_line("set t_cs20 \"P\" a\n");
	server_line("set t_cs20 \"V\"\n");
	server_line("set t_cs21 \"V2\" a\n");
	T_CHECK(Cvar_ServerWrote("t_cs20"));
	T_EQ_STR(Cvar_VariableString("t_cs20"), "V");

	Com_sprintf(path, sizeof(path), "%s/config_k.cfg", FS_Gamedir());
	write_cfg(path);
	T_CHECK(!file_has(path, "set t_cs20 "));
	T_CHECK(!file_has(path, "set t_cs21 "));
	T_CHECK(!file_has(path, "\"P\""));

	player_line("set t_cs20 \"Q\"\n");
	write_cfg(path);
	T_CHECK(file_has(path, "set t_cs20 \"Q\""));

	cs_teardown();
}

/* Security round 1, B1: a value the engine copied from the network may
   hold a newline. A server write after it must not get that value into
   config.cfg, where it would split into the player's lines. */
TEST(cvar_rvsec_engine_then_server_newline_not_written)
{
	char path[MAX_OSPATH];
	cvar_t *v;

	cs_setup();
	v = Cvar_Get("t_rvs_g", "", CVAR_LATCH | CVAR_SERVERINFO);
	Com_SetServerState(ss_dead);
	Cvar_Set("t_rvs_g", "x\nt_cs_probe\nx"); /* outside a line, as CL_ParseServerData does */
	Com_SetServerState(ss_cinematic);
	T_CHECK(!Cvar_ServerWrote("t_rvs_g"));
	server_line("set t_rvs_g y a\n");
	T_CHECK(Cvar_ServerWrote("t_rvs_g"));

	Com_sprintf(path, sizeof(path), "%s/config_rvs.cfg", FS_Gamedir());
	write_cfg(path);
	T_CHECK(!file_has(path, "\nt_cs_probe\n"));
	probe_runs = 0;
	probe_allowed = 0;
	t_console_reset();
	player_line("exec config_rvs.cfg\n");
	T_EQ_INT(probe_allowed, 0);
	T_EQ_INT(cs_runs(), 0);
	v->flags = CVAR_LATCH;  /* later tests print the serverinfo */
	cs_teardown();
}

/* Security round 1, I1: a latched cvar the server wrote while no local
   server ran, then the player's latched write, then the server again:
   the live value is the server's and is not in the file. */
TEST(cvar_rvsec_latched_server_value_not_written)
{
	char path[MAX_OSPATH];

	cs_setup();
	Cvar_Get("t_rvs_l", "A", CVAR_LATCH | CVAR_ARCHIVE);
	Com_SetServerState(ss_dead);
	server_line("set t_rvs_l \"S1\"\n");
	Com_SetServerState(ss_cinematic);
	player_line("set t_rvs_l \"P\"\n");
	server_line("set t_rvs_l \"S2\"\n");

	Com_sprintf(path, sizeof(path), "%s/config_rvl.cfg", FS_Gamedir());
	write_cfg(path);
	T_CHECK(!file_has(path, "set t_rvs_l \"S1\""));
	T_CHECK(!file_has(path, "set t_rvs_l \"S2\""));
	cs_teardown();
}

/* A latched cvar's value stays the server's until the player's new one is
   in force (FIX454): the player's vstr and $ of it run as the server's while
   the new one waits, and as the player's once the cvar has it. */
TEST(cvar_latched_live_value_keeps_its_owner)
{
	cs_setup();
	Cvar_Get("t_cs_live", "", CVAR_LATCH);
	Com_SetServerState(ss_dead);
	server_line("set t_cs_live t_cs_probe\n");
	Com_SetServerState(ss_cinematic);
	player_line("set t_cs_live \"t_cs_probe 2\"\n");
	T_EQ_STR(Cvar_VariableString("t_cs_live"), "t_cs_probe");
	T_CHECK(Cvar_ServerWrote("t_cs_live"));
	player_line("vstr t_cs_live\n$t_cs_live\n");
	T_EQ_INT(cs_runs(), 2);
	T_EQ_INT(probe_allowed, 0);

	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("t_cs_live"), "t_cs_probe 2");
	T_CHECK(!Cvar_ServerWrote("t_cs_live"));
	player_line("vstr t_cs_live\n$t_cs_live\n");
	T_EQ_INT(probe_allowed, 2);

	/* a server that writes over the player's waiting value owns it, also
	   with the live one, where that is its own; the player's live one stays
	   the player's */
	Com_SetServerState(ss_dead);
	server_line("set t_cs_live A\n");
	Com_SetServerState(ss_cinematic);
	player_line("set t_cs_live B\n");
	server_line("set t_cs_live C\n");
	T_EQ_STR(Cvar_ServerReplaced("t_cs_live"), "B"); /* what the player lost, not what A was written over */
	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("t_cs_live"), "C");
	T_CHECK(Cvar_ServerWrote("t_cs_live"));
	player_line("set t_cs_live B\n");
	server_line("set t_cs_live C\n");
	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("t_cs_live"), "C");
	T_CHECK(Cvar_ServerWrote("t_cs_live"));
	player_line("set t_cs_live B\n");
	Cvar_GetLatchedVars();
	player_line("set t_cs_live A\n");
	server_line("set t_cs_live B\n");
	T_CHECK(!Cvar_ServerWrote("t_cs_live"));
	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("t_cs_live"), "B");
	T_CHECK(!Cvar_ServerWrote("t_cs_live"));
	cs_teardown();
}

static void
T_CsModule_f(void)
{
	Cvar_SetByGame("t_cs_lent", "t_cs_probe", false);
}

/* FIX454 on FIX483: a text that the game module writes counts as a server's
   while the engine has borrowed the cvar too. It is the cvar's then, as a
   server's line is, and does not wait as the player's. */
TEST(cvar_borrowed_takes_no_module_text_as_the_players)
{
	cs_setup();
	Cvar_Get("t_cs_lent", "0", CVAR_ARCHIVE);
	player_line("set t_cs_lent 2\n");
	Cvar_Borrow("t_cs_lent", "1");
	Cmd_AddCommand("t_cs_module", T_CsModule_f);
	player_line("t_cs_module\n");
	T_EQ_STR(Cvar_VariableString("t_cs_lent"), "t_cs_probe");
	T_CHECK(Cvar_ServerWrote("t_cs_lent"));
	Cvar_GiveBack("t_cs_lent");
	T_EQ_STR(Cvar_VariableString("t_cs_lent"), "2");
	T_CHECK(!Cvar_ServerWrote("t_cs_lent"));
	Cmd_RemoveCommand("t_cs_module");
	cs_teardown();
}

/* FIX455: the mark says which server's text it was. A borrowed value goes back
   with that; what a menu puts back counts as another server's, but as none of
   its own words (FIX456). */
TEST(cvar_put_back_says_which_server)
{
	cs_setup();
	Cvar_Get("t_cs_which", "0", 0);
	Cbuf_AddGameText("set t_cs_which A\n");
	Cbuf_Execute();
	T_EQ_INT(Cvar_ServerWrote("t_cs_which"), TEXT_GAME);
	Cvar_Borrow("t_cs_which", "1");
	Cvar_GiveBack("t_cs_which");
	T_EQ_STR(Cvar_VariableString("t_cs_which"), "A");
	T_EQ_INT(Cvar_ServerWrote("t_cs_which"), TEXT_GAME);

	Cvar_PutBack("t_cs_which", "A", TEXT_GAME);
	T_EQ_INT(Cvar_ServerWrote("t_cs_which"), TEXT_BOTH);
	Cvar_PutBack("t_cs_which", "A", TEXT_PLAYER);
	T_EQ_INT(Cvar_ServerWrote("t_cs_which"), TEXT_PLAYER);
	Cvar_PutBack("t_cs_which", "B", TEXT_SERVER);
	T_EQ_INT(Cvar_ServerWrote("t_cs_which"), TEXT_SERVER);
	/* the player's words in it stay theirs (FIX456) */
	Cvar_PutBack("t_cs_which", "A", TEXT_LINE);
	T_EQ_INT(Cvar_ServerWrote("t_cs_which"), TEXT_LINE);
	Cvar_PutBack("t_cs_which", "B", TEXT_BOTH);
	T_EQ_INT(Cvar_ServerWrote("t_cs_which"), TEXT_BOTH);
	cs_teardown();
}

/* FIX456: one mark for the value in force and the one that waits latched. If one
   is a server's own words and the other the player's, out of a file of theirs that
   a server had run, it says both, whichever came first. */
TEST(cvar_two_values_have_one_mark)
{
	int i;

	cs_setup();
	t_write_file("data/baseq2/t_cs_two.cfg", "set t_cs_two mine\n", 18);
	Cvar_Get("t_cs_two", "", CVAR_LATCH);
	Cvar_Get("t_cs_two_g", "", CVAR_LATCH);

	for (i = 0; i < 2; i++)
	{
		Com_SetServerState(ss_dead);
		player_line("set t_cs_two \"\"\n");
		T_EQ_INT(Cvar_ServerWrote("t_cs_two"), TEXT_PLAYER);
		server_line(i ? "set t_cs_two theirs\n" : "exec t_cs_two.cfg\n");
		T_EQ_INT(Cvar_ServerWrote("t_cs_two"), i ? TEXT_SERVER : TEXT_LINE);
		Com_SetServerState(ss_cinematic);
		server_line(i ? "exec t_cs_two.cfg\n" : "set t_cs_two theirs\n");
		T_EQ_STR(Cvar_VariableString("t_cs_two"), i ? "theirs" : "mine");
		T_EQ_INT(Cvar_ServerWrote("t_cs_two"), TEXT_BOTH);
	}

	/* the default, which no server made, put back by a server's line over its
	   own value that is in force */
	Com_SetServerState(ss_dead);
	server_line("set t_cs_two theirs\n");
	Com_SetServerState(ss_cinematic);
	server_line("reset t_cs_two\n");
	T_EQ_STR(Cvar_VariableString("t_cs_two"), "theirs");
	T_EQ_INT(Cvar_ServerWrote("t_cs_two"), TEXT_BOTH);
	Com_SetServerState(ss_dead);
	Cvar_GetLatchedVars();
	server_line("set t_cs_two theirs\nreset t_cs_two\n");
	T_EQ_INT(Cvar_ServerWrote("t_cs_two"), TEXT_LINE);

	/* the game's that runs here and another server's: that server's (FIX455),
	   but not its own words alone */
	Com_SetServerState(ss_dead);
	server_line("set t_cs_two_g theirs\n");
	Com_SetServerState(ss_cinematic);
	Cbuf_AddGameText("set t_cs_two_g game\n");
	Cbuf_Execute();
	T_EQ_INT(Cvar_ServerWrote("t_cs_two_g"), TEXT_BOTH);
	Com_SetServerState(ss_dead);
	cs_teardown();
}

/* The owner after a reset, where a value of the player's or of the running
   game's is the other one of two (FIX456). */
TEST(cvar_reset_in_the_running_games_line)
{
	cs_setup();
	Cvar_Get("t_cs_gdef", "0", 0);
	Cbuf_AddGameText("set t_cs_gdef 1\nreset t_cs_gdef\n");
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("t_cs_gdef"), "0");
	T_EQ_INT(Cvar_ServerWrote("t_cs_gdef"), TEXT_GAME);

	/* a server's default waits over the player's own value: the server's */
	Com_SetServerState(ss_dead);
	server_line("set t_cs_sdef 0\n");
	Cvar_Get("t_cs_sdef", "0", CVAR_LATCH);
	player_line("set t_cs_sdef mine\n");
	Com_SetServerState(ss_cinematic);
	player_line("reset t_cs_sdef\n");
	T_EQ_STR(Cvar_VariableString("t_cs_sdef"), "mine");
	T_EQ_INT(Cvar_ServerWrote("t_cs_sdef"), TEXT_SERVER);
	Com_SetServerState(ss_dead);
	cs_teardown();
}

/* A module's text over the player's that waits, the very one that is in force
   and the player's: nothing of the module's is left, as with a server's line. */
TEST(cvar_module_text_over_a_waiting_one)
{
	cs_setup();
	Cvar_Get("t_cs_wait", "", CVAR_LATCH);
	Com_SetServerState(ss_dead);
	player_line("set t_cs_wait A\n");
	Com_SetServerState(ss_cinematic);
	player_line("set t_cs_wait B\n");
	Cvar_SetByGame("t_cs_wait", "A", false);
	T_EQ_INT(Cvar_ServerWrote("t_cs_wait"), TEXT_PLAYER);
	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("t_cs_wait"), "A");
	T_EQ_INT(Cvar_ServerWrote("t_cs_wait"), TEXT_PLAYER);
	player_line("set t_cs_wait B\n");
	Cvar_SetByGame("t_cs_wait", "C", false);
	T_EQ_INT(Cvar_ServerWrote("t_cs_wait"), TEXT_GAME);
	cs_teardown();
}

static int cs_back_server; /* a TEXT_* */

/* The engine's writes, in the line of whoever types these. */
static void
T_CsApply_f(void)
{
	Cvar_SavedApply();
}

static void
T_CsSetBack_f(void)
{
	Cvar_SetBack("t_cs_back", "t_cs_probe", cs_back_server);
}

/* FIX454: a savegame does not say whose a latched value was, and it may
   have been a server's: one that a load changes counts as a server's, and
   as the player's words too (FIX456), at once or when the game registers the
   cvar, whether the player's line or the menu loads. One that is what the
   cvar holds changes no owner. */
TEST(cvar_saved_value_counts_as_a_servers)
{
	char path[MAX_OSPATH];
	int i;

	cs_setup();
	Com_SetServerState(ss_dead);
	Cmd_AddCommand("t_cs_apply", T_CsApply_f);
	Cvar_Get("t_cs_sv", "", CVAR_LATCH | CVAR_ARCHIVE);
	Com_sprintf(path, sizeof(path), "%s/config_sv.cfg", FS_Gamedir());

	for (i = 0; i < 2; i++)
	{
		player_line("set t_cs_sv own\n");
		T_CHECK(!Cvar_ServerWrote("t_cs_sv"));
		Cvar_SavedAdd("t_cs_sv", "own");
		i ? Cvar_SavedApply() : player_line("t_cs_apply\n");
		T_CHECK(!Cvar_ServerWrote("t_cs_sv"));

		Cvar_SavedAdd("t_cs_sv", "t_cs_probe");
		i ? Cvar_SavedApply() : player_line("t_cs_apply\n");
		T_EQ_STR(Cvar_VariableString("t_cs_sv"), "t_cs_probe");
		T_EQ_INT(Cvar_ServerWrote("t_cs_sv"), TEXT_BOTH);
		probe_allowed = 0;
		player_line("vstr t_cs_sv\n$t_cs_sv\n");
		T_EQ_INT(probe_allowed, 0);
		remove(path);
		write_cfg(path);
		T_CHECK(!file_has(path, "t_cs_sv"));
	}

	/* registered only after the load, as a game's own cvar is */
	Cvar_SavedAdd("t_cs_sv2", "t_cs_probe");
	Cvar_Get("t_cs_sv2", "1", CVAR_LATCH);
	T_EQ_STR(Cvar_VariableString("t_cs_sv2"), "t_cs_probe");
	T_CHECK(Cvar_ServerWrote("t_cs_sv2"));

	/* a refused value is nobody's, and the next write is not a server's */
	Cvar_Get("t_cs_sv3", "1", CVAR_LATCH | CVAR_SERVERINFO);
	Cvar_SavedAdd("t_cs_sv3", "a;b");
	Cvar_SavedApply();
	player_line("set t_cs_sv3 2\n");
	T_EQ_STR(Cvar_VariableString("t_cs_sv3"), "2");
	T_CHECK(!Cvar_ServerWrote("t_cs_sv3"));
	Cvar_FullSet("t_cs_sv3", "", 0); /* out of the server info again */

	Cvar_SavedDrop();
	player_line("set t_cs_sv own\n");
	Cmd_RemoveCommand("t_cs_apply");
	cs_teardown();
}

/* FIX454: a value that the engine read out of a cvar and writes back later
   has the owner that it had when it was read, whatever was written between
   and whichever line runs: the player's, none, or a server's. Only where the
   cvar holds that very text already does its owner stay. */
TEST(cvar_set_back_keeps_the_owner)
{
	static const struct
	{
		int by_server;               /* whose the text was when it was read */
		const char *server, *player; /* written since, in this order */
		int server_after;
	} rows[] = {
		{ TEXT_PLAYER, NULL, NULL, TEXT_PLAYER },
		{ TEXT_PLAYER, NULL, "set t_cs_back own\n", TEXT_PLAYER },
		{ TEXT_PLAYER, "set t_cs_back theirs\n", NULL, TEXT_PLAYER },
		{ TEXT_SERVER, NULL, NULL, TEXT_SERVER },
		{ TEXT_SERVER, NULL, "set t_cs_back own\n", TEXT_SERVER },
		{ TEXT_SERVER, "set t_cs_back theirs\n", NULL, TEXT_SERVER },
		/* the game's that runs here counts as another server's (FIX455), but as
		   none of its own words, and the player's in a value stay theirs (FIX456) */
		{ TEXT_GAME, NULL, NULL, TEXT_BOTH },
		{ TEXT_LINE, NULL, "set t_cs_back own\n", TEXT_LINE },
		{ TEXT_LINE, "set t_cs_back theirs\n", NULL, TEXT_LINE },
		{ TEXT_BOTH, "set t_cs_back theirs\n", NULL, TEXT_BOTH },
		/* the cvar holds the text already: whoever wrote it last has it */
		{ TEXT_PLAYER, "set t_cs_back t_cs_probe\n", NULL, TEXT_SERVER },
		{ TEXT_SERVER, NULL, "set t_cs_back own\nset t_cs_back t_cs_probe\n", TEXT_PLAYER },
	};
	int i, line;

	cs_setup();
	Cmd_AddCommand("t_cs_setback", T_CsSetBack_f);

	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		for (line = 0; line < 3; line++)
		{
			player_line("set t_cs_back before\n");

			if (rows[i].by_server)
			{
				server_line("set t_cs_back read\n");
			}

			T_EQ_INT(Cvar_ServerWrote("t_cs_back"), rows[i].by_server ? TEXT_SERVER : TEXT_PLAYER);
			cs_back_server = rows[i].by_server;

			if (rows[i].server)
			{
				server_line(rows[i].server);
			}

			if (rows[i].player)
			{
				player_line(rows[i].player);
			}

			switch (line)
			{
				case 0:
					T_CsSetBack_f();
					break;
				case 1:
					player_line("t_cs_setback\n");
					break;
				case 2:
					server_line("t_cs_setback\n");
					break;
			}

			T_EQ_STR(Cvar_VariableString("t_cs_back"), "t_cs_probe");

			if (Cvar_ServerWrote("t_cs_back") != rows[i].server_after)
			{
				t_fail(__FILE__, __LINE__, "row %d, line %d: the owner is %d, want %d", i, line,
					Cvar_ServerWrote("t_cs_back"), rows[i].server_after);
			}

			/* the write is over: the next one is its own line's */
			player_line("set t_cs_next 1\nset t_cs_next 2\n");
			T_CHECK(!Cvar_ServerWrote("t_cs_next"));
			server_line("set t_cs_next 3\n");
			T_CHECK(Cvar_ServerWrote("t_cs_next"));
		}
	}

	/* also where the cvar refused it, whosever the text was */
	Cvar_Get("t_cs_info", "1", CVAR_SERVERINFO);
	Cvar_SetBack("t_cs_info", "a;b", TEXT_PLAYER);
	server_line("set t_cs_next 4\n");
	T_CHECK(Cvar_ServerWrote("t_cs_next"));
	Cvar_SetBack("t_cs_info", "a;b", TEXT_SERVER);
	player_line("set t_cs_next 5\n");
	T_CHECK(!Cvar_ServerWrote("t_cs_next"));
	T_EQ_STR(Cvar_VariableString("t_cs_info"), "1");
	Cvar_FullSet("t_cs_info", "", 0); /* out of the server info again */

	Cmd_RemoveCommand("t_cs_setback");
	cs_teardown();
}

/* Security round 1, I2: a server's archive flag does not make the
   client save a value the player set on a cvar that was not archived. */
TEST(cvar_rvsec_server_archive_flag_not_written)
{
	char path[MAX_OSPATH];

	cs_setup();
	Cvar_Get("t_rvs_pw", "", 0);
	player_line("set t_rvs_pw secretpw\n");
	server_line("set t_rvs_pw x a\n");

	Com_sprintf(path, sizeof(path), "%s/config_rvp.cfg", FS_Gamedir());
	write_cfg(path);
	T_CHECK(!file_has(path, "secretpw"));
	cs_teardown();
}

/* FIX178: a cvar the server wrote with a value that is also unsafe to
   write back (a quote) is skipped by the server-written guard first, so
   Cvar_WriteVariables never prints "Not saving cvar <name>" and so never
   names a server-chosen cvar. Swapping the two guards turns this red. */
TEST(cvar_fix178_server_unsafe_value_not_named)
{
	char path[MAX_OSPATH];

	cs_setup();
	/* the server creates it archived; the tokenizer has no escape, so
	   the quote comes from the engine's own write, which keeps the mark */
	server_line("set t_f178 ok a\n");
	T_CHECK(Cvar_ServerWrote("t_f178"));
	Cvar_Set("t_f178", "a\"b");
	T_CHECK(strchr(Cvar_VariableString("t_f178"), '"') != NULL);
	T_CHECK(Cvar_ServerWrote("t_f178"));

	Com_sprintf(path, sizeof(path), "%s/config_f178.cfg", FS_Gamedir());
	t_console_reset();
	write_cfg(path);
	T_CHECK(strstr(t_console(), "Not saving cvar t_f178") == NULL);
	T_CHECK(!file_has(path, "t_f178"));
	cs_teardown();
}

/* Puts the suite's cvar table, the preset directory and the scratch
   cvar back, and removes the file the test wrote. The player's write
   first clears the mark the table's cvar may still hold. */
static void
rtsave_restore(cvar_t *saved, const char *path)
{
	cvar_t *v;

	player_line("set r_rt_ao \"9\"\n");
	v = cvar_vars;
	RTPreset_SetDir(NULL);
	cvar_vars = saved;
	remove(path);

	while (v)
	{
		cvar_t *next = v->next;

		Z_Free(v->name);
		Z_Free(v->string);
		Z_Free(v->default_string);
		Z_Free(v->latched_string);
		Z_Free(v);
		v = next;
	}

	cs_teardown();
}

/* T_REQUIRE leaves the test: the suite's state is put back first */
#define RTSAVE_REQUIRE(COND) \
	do { if (!(COND)) { rtsave_restore(saved, path); T_REQUIRE(COND); } } while (0)

/* FIX168 step 4: the RT preset save writes no value a server wrote,
   and writes the player's own, also the one under a server's (FIX541). */
TEST(cvar_fix168_rt_preset_save_skips_marked)
{
	char path[MAX_OSPATH], text[4096];
	cvar_t *saved = cvar_vars;
	size_t got;
	FILE *f;

	cs_setup();
	snprintf(path, sizeof(path), "%s/presets/rt-srv.cfg", t_tmpdir());
	cvar_vars = NULL;
	Cvar_Get("r_rt_ao", "1", CVAR_ARCHIVE);
	RTPreset_SetDir(t_tmpdir());
	server_line("set r_rt_ao \"2\"\n");
	T_CHECK(Cvar_ServerWrote("r_rt_ao"));

	T_EQ_INT(RTPreset_Save("srv"), 1);
	f = fopen(path, "r");
	RTSAVE_REQUIRE(f != NULL);
	got = fread(text, 1, sizeof(text) - 1, f);
	fclose(f);
	text[got] = '\0';
	T_CHECK(strstr(text, "set r_rt_ao \"1\"") != NULL);
	T_CHECK(strstr(text, "\"2\"") == NULL);

	/* the player's own write is saved */
	player_line("set r_rt_ao \"3\"\n");
	T_EQ_INT(RTPreset_Save("srv"), 1);
	f = fopen(path, "r");
	RTSAVE_REQUIRE(f != NULL);
	got = fread(text, 1, sizeof(text) - 1, f);
	fclose(f);
	text[got] = '\0';
	T_CHECK(strstr(text, "set r_rt_ao \"3\"") != NULL);

	rtsave_restore(saved, path);
}

/* a value that is put back and refused changes nothing: the own value under
   the server's that is in force stays the one that was there (TASK379) */
TEST(cvar_put_back_refused_keeps_the_own_value)
{
	const cvar_own_t wrong = { "wrong", true };

	cs_setup();
	Cvar_Get("t_f541", "a", CVAR_USERINFO);
	player_line("set t_f541 mine\n");
	server_line("set t_f541 theirs\n");
	Cvar_PutBackWhole("t_f541", "no;value", TEXT_SERVER, &wrong);
	T_EQ_STR(Cvar_VariableString("t_f541"), "theirs");
	T_EQ_STR(Cvar_ServerReplaced("t_f541"), "mine");

	/* and one that took brings its own value */
	Cvar_PutBackWhole("t_f541", "before", TEXT_SERVER, &wrong);
	T_EQ_STR(Cvar_ServerReplaced("t_f541"), "wrong");
	player_line("set t_f541 a\n");
	cs_teardown();
}

/* FIX168 step 2: a reset to a default a server line created leaves
   the cvar the server's. `reset` on the named cvar, not `resetall`: a
   resetall would reset every cvar of the shared test process. */
TEST(cvar_fix168_reset_to_server_default_stays_marked)
{
	char path[MAX_OSPATH];

	cs_setup();
	server_line("set t_cs22 \"t_cs_probe\" a\n");
	player_line("set t_cs22 \"W\"\n");
	T_CHECK(!Cvar_ServerWrote("t_cs22"));
	player_line("reset t_cs22\n");
	T_EQ_STR(Cvar_VariableString("t_cs22"), "t_cs_probe");
	T_CHECK(Cvar_ServerWrote("t_cs22"));
	player_line("vstr t_cs22\n");
	T_EQ_INT(cs_runs(), 1);
	T_EQ_INT(probe_allowed, 0);

	Com_sprintf(path, sizeof(path), "%s/config_r.cfg", FS_Gamedir());
	write_cfg(path);
	T_CHECK(!file_has(path, "t_cs_probe"));

	/* the player writes a different value, then resets again */
	player_line("set t_cs22 \"W\"\n");
	T_CHECK(!Cvar_ServerWrote("t_cs22"));
	player_line("reset t_cs22\n");
	T_CHECK(Cvar_ServerWrote("t_cs22"));

	cs_teardown();
}

/* TASK379: so it is where the engine uses the cvar for a while: the default that a server's line created waits as the
   server's, and one that the engine registered as the player's */
TEST(cvar_reset_of_a_lent_one_keeps_the_defaults_owner)
{
	static const char *const lent[] = { "lent", "theirs" };	/* also where the default itself is the lent value */
	char path[MAX_OSPATH];

	cs_setup();
	Com_sprintf(path, sizeof(path), "%s/config_l.cfg", FS_Gamedir());

	for (int i = 0; i < 2 * 2 * 2; i++)
	{
		const qboolean registered = i & 1, games = (i & 4) != 0;
		const char *name = va("t_cs_lr%d", i);
		char cv[16];

		Q_strlcpy(cv, name, sizeof(cv));
		(games ? Cbuf_AddGameText : Cbuf_AddServerText)(va("set %s theirs a\n", cv));
		Cbuf_Execute();
		if (registered)
		{
			Cvar_Get(cv, "engines", CVAR_ARCHIVE);
		}
		player_line(va("set %s mine\n", cv));
		Cvar_Borrow(cv, lent[i / 2 % 2]);
		player_line(va("reset %s\n", cv));
		T_EQ_STR(Cvar_VariableString(cv), lent[i / 2 % 2]);

		for (int back = 0; back < 2; back++)
		{
			write_cfg(path);
			T_CHECK(!file_has(path, "theirs"));
			T_CHECK(file_has(path, va("set %s \"engines\"", cv)) == registered);
			if (!back)
			{
				Cvar_GiveBack(cv);
			}
		}
		T_EQ_STR(Cvar_VariableString(cv), registered ? "engines" : "theirs");
		T_EQ_INT(Cvar_ServerWrote(cv), registered ? TEXT_PLAYER : games ? TEXT_BOTH : TEXT_SERVER);
		T_EQ_STR(Cvar_ServerReplaced(cv), "");
		player_line(va("set %s done\n", cv));
	}

	/* a reset that changes nothing changes no owner: the player had typed that very value */
	server_line("set t_cs_lr9 theirs a\n");
	player_line("set t_cs_lr9 mine\nset t_cs_lr9 theirs\n");
	Cvar_Borrow("t_cs_lr9", "lent");
	player_line("reset t_cs_lr9\n");
	Cvar_GiveBack("t_cs_lr9");
	T_EQ_INT(Cvar_ServerWrote("t_cs_lr9"), TEXT_PLAYER);
	cs_teardown();
}

/* TASK379: a server's line takes no flag from a cvar that the player or the engine gave it, above all not "saved"
   (F1 to F3 of the page of TASK379). It adds one, as ever */
TEST(cvar_a_servers_line_takes_no_flag_away)
{
	static const struct { const char *line; int flag; } rows[] = {
		{"set %s 3 a\n", CVAR_ARCHIVE}, {"set %s 3 u\n", CVAR_USERINFO}, {"set %s 3 s\n", CVAR_SERVERINFO},
	};
	char path[MAX_OSPATH];

	cs_setup();
	Com_sprintf(path, sizeof(path), "%s/config_f.cfg", FS_Gamedir());

	/* whose flag it is: the player's or the engine's; the line: another server's or the running game's */
	for (int i = 0; i < 2 * 2 * 3 * 3; i++)
	{
		const int own = rows[i / 4 % 3].flag, added = rows[i / 12].flag;
		cvar_t *var;
		char cv[16];

		Com_sprintf(cv, sizeof(cv), "t_cs_fl%d", i);

		if (i & 1)
		{
			Cvar_Get(cv, "7", own);
		}
		else
		{
			player_line(va(rows[i / 4 % 3].line, cv));
		}

		player_line(va("set %s 3\n", cv));
		var = Cvar_FindVar(cv);
		T_REQUIRE(var && var->flags == own);

		/* F1: the very value of the player's stays theirs, and is saved */
		(i & 2 ? Cbuf_AddGameText : Cbuf_AddServerText)(va(rows[i / 12].line, cv));
		Cbuf_Execute();
		T_EQ_INT(var->flags, own | added);
		T_EQ_INT(Cvar_ServerWrote(cv), TEXT_PLAYER);
		write_cfg(path);
		T_CHECK(file_has(path, va("set %s \"3\"", cv)) == (((own | added) & CVAR_ARCHIVE) != 0));

		/* a second flag takes the first one away as little */
		server_line(va("set %s 5 u\n", cv));
		T_EQ_INT(var->flags, own | added | CVAR_USERINFO);

		/* F2: the player's next value is saved */
		player_line(va("set %s 4\n", cv));
		write_cfg(path);
		T_CHECK(file_has(path, va("set %s \"4\"", cv)) == (((own | added) & CVAR_ARCHIVE) != 0));

		/* the player's own line puts its flag in the place of all, as ever */
		player_line(va("set %s 4 u\n", cv));
		T_EQ_INT(var->flags, CVAR_USERINFO);
		var->flags = 0;	/* no later test sends it */
	}

	cs_teardown();
}

/* a cvar that only a server knows has the flag of that server's last line, until the player or the engine gives it one */
TEST(cvar_a_servers_own_cvar_changes_its_flag)
{
	cvar_t *var;

	cs_setup();
	server_line("set t_cs_fs 1 u\n");
	T_REQUIRE((var = Cvar_FindVar("t_cs_fs")) != NULL);
	T_EQ_INT(var->flags, CVAR_USERINFO);
	server_line("set t_cs_fs 2 s\n");
	T_EQ_INT(var->flags, CVAR_SERVERINFO);

	/* the engine registers it, also with the flag that it has */
	Cvar_Get("t_cs_fs", "0", CVAR_SERVERINFO);
	server_line("set t_cs_fs 3 u\nset t_cs_fs 4 a\n");
	T_EQ_INT(var->flags, CVAR_SERVERINFO | CVAR_ARCHIVE);
	var->flags = 0;

	/* the player gives one to another server's cvar */
	server_line("set t_cs_fp 1\nset t_cs_fp 1 s\n");
	player_line("set t_cs_fp 1 a\n");
	server_line("set t_cs_fp 2 u\nset t_cs_fp 2 s\n");
	T_REQUIRE((var = Cvar_FindVar("t_cs_fp")) != NULL);
	T_EQ_INT(var->flags, CVAR_ARCHIVE | CVAR_SERVERINFO);
	var->flags = 0;
	cs_teardown();
}

/* TASK379: a value that a menu writes and that waits is the player's once the cvar takes it, as a typed one is
   (H3, H6), also where a server's line had made the very same one wait. A server's write after it is the server's */
TEST(cvar_a_menus_value_that_waits_becomes_the_players)
{
	char path[MAX_OSPATH];

	cs_setup();
	Com_sprintf(path, sizeof(path), "%s/config_w.cfg", FS_Gamedir());

	/* typed or chosen; the server's 5 in force or waiting; then nothing, or a server's 8 */
	for (int i = 0; i < 2 * 2 * 2 * 2; i++)
	{
		const qboolean menu = i & 1, waits = (i & 2) != 0, after = (i & 4) != 0;
		const char *chosen = (i & 8) ? "5" : "6";
		char cv[16];

		if ((i & 8) && (!menu || !waits))
		{
			continue;	/* the same value typed changes no owner, and in force it does not wait */
		}

		Com_sprintf(cv, sizeof(cv), "t_cs_w%d", i);
		Com_SetServerState(ss_dead);
		Cvar_Get(cv, "7", CVAR_LATCH | CVAR_ARCHIVE);
		player_line(va("set %s 3\n", cv));
		Com_SetServerState(waits ? ss_cinematic : ss_dead);
		server_line(va("set %s 5\n", cv));
		Com_SetServerState(ss_cinematic);

		if (menu)
		{
			Cvar_SetByPlayer(cv, chosen);
		}
		else
		{
			player_line(va("set %s %s\n", cv, chosen));
		}

		/* until then the old one is in force, with its owner */
		T_EQ_STR(Cvar_VariableString(cv), waits ? "3" : "5");
		T_EQ_INT(Cvar_ServerWrote(cv), TEXT_SERVER);
		T_EQ_STR(Cvar_ServerReplaced(cv), "3");

		if (after)
		{
			server_line(va("set %s 8\n", cv));
		}

		Cvar_GetLatchedVars();
		T_EQ_STR(Cvar_VariableString(cv), after ? "8" : chosen);
		T_EQ_INT(Cvar_ServerWrote(cv), after ? TEXT_SERVER : TEXT_PLAYER);
		write_cfg(path);
		T_CHECK(file_has(path, va("set %s \"%s\"", cv, chosen)) == !after);
		T_CHECK(!file_has(path, va("set %s \"8\"", cv)));
		Cvar_FindVar(cv)->flags = 0;
	}

	cs_teardown();
}

/* FIX168 round 2, correctness I1: a server line created the cvar before
   the engine registered it. Cvar_Get replaced the default, so a reset
   to it is the player's own default and not the server's. */
TEST(cvar_rv168_stale_server_default)
{
	char path[MAX_OSPATH];

	cs_setup();
	server_line("set t_cs30 \"S\"\n");
	Cvar_Get("t_cs30", "E", CVAR_ARCHIVE);
	player_line("set t_cs30 \"W\"\n");
	T_CHECK(!Cvar_ServerWrote("t_cs30"));
	player_line("reset t_cs30\n");
	T_EQ_STR(Cvar_VariableString("t_cs30"), "E");
	T_CHECK(!Cvar_ServerWrote("t_cs30"));

	Com_sprintf(path, sizeof(path), "%s/config_z.cfg", FS_Gamedir());
	write_cfg(path);
	T_CHECK(file_has(path, "set t_cs30 \"E\""));
	cs_teardown();
}

/* FIX483: a cvar that is borrowed already stays as it is, so the value
   that waits is the player's and not the first borrower's. */
TEST(cvar_borrow_twice_keeps_the_players_value)
{
	const cvar_t *v = Cvar_Get("t_cs40", "mine", 0);

	Cvar_Borrow("t_cs40", "first");
	Cvar_Borrow("t_cs40", "second");
	T_EQ_STR(v->string, "first");
	Cvar_GiveBack("t_cs40");
	T_EQ_STR(v->string, "mine");
}

/* TASK374: the player's value that a server's took the place of is still known once a borrowed cvar is given back */
TEST(cvar_borrowed_keeps_what_the_server_replaced)
{
	char path[512], text[1024];

	for (int line = 0; line < 2; line++)
	{
		Cvar_Get("t_cs_back", "80", CVAR_ARCHIVE);
		Cbuf_AddText("set t_cs_back 81\nset t_cs_back 80\n");
		Cbuf_Execute();
		Cbuf_AddServerText("set t_cs_back 30\n");
		Cbuf_Execute();
		T_EQ_STR(Cvar_ServerReplaced("t_cs_back"), "80");
		Cvar_Borrow("t_cs_back", "100");
		if (line)
		{
			Cbuf_AddText("set t_cs_back 60\n");
			Cbuf_Execute();
		}
		Cvar_GiveBack("t_cs_back");
		T_EQ_STR(Cvar_VariableString("t_cs_back"), line ? "60" : "30");
		T_CHECK((Cvar_ServerWrote("t_cs_back") == 0) == (line == 1));
		T_EQ_STR(Cvar_ServerReplaced("t_cs_back"), line ? "" : "80");
	}

	/* and that config.cfg has it, where the engine derived the value from a server's (Cvar_SetFrom) */
	Cvar_Get("t_cs_from", "1", CVAR_ARCHIVE);
	Cvar_Get("t_cs_derived", "mine", CVAR_ARCHIVE);
	Cbuf_AddServerText("set t_cs_from 2\n");
	Cbuf_Execute();
	Cvar_SetFrom("t_cs_derived", "theirs", "t_cs_from");
	snprintf(path, sizeof(path), "%s/t_cs_derived.cfg", t_tmpdir());
	for (int lent = 0; lent < 3; lent++)
	{
		FILE *f;
		int found = 0;

		if (lent == 1)
		{
			Cvar_Borrow("t_cs_derived", "lent");
		}
		else if (lent == 2)
		{
			Cvar_GiveBack("t_cs_derived");
			T_EQ_STR(Cvar_VariableString("t_cs_derived"), "theirs");
		}
		remove(path);
		Cvar_WriteVariables(path);
		T_REQUIRE((f = fopen(path, "r")) != NULL);
		while (fgets(text, sizeof(text), f))
		{
			found |= !strcmp(text, "set t_cs_derived \"mine\"\n");
		}
		fclose(f);
		T_CHECK(found);
	}
}

/* FIX548: the player's choice over a value that the engine derived from a server's is taken back while the cvar is lent (a
   preset whose restart fails, say): the own value under it is in config.cfg again, during the loan and after it */
TEST(cvar_put_back_in_a_loan_keeps_what_is_saved)
{
	char path[512];
	cvar_own_t own;
	int whose;

	cs_setup();
	Cvar_Get("t_cs_lfrom", "1", CVAR_ARCHIVE);
	Cvar_Get("t_cs_lown", "mine", CVAR_ARCHIVE);
	Cbuf_AddServerText("set t_cs_lfrom 2\n");
	Cbuf_Execute();
	Cvar_SetFrom("t_cs_lown", "theirs", "t_cs_lfrom");
	T_EQ_STR(Cvar_AfterLoan("t_cs_lown", &whose, &own), "theirs");
	T_CHECK(own.saved);
	Cvar_SetByPlayer("t_cs_lown", "first");
	Cvar_Borrow("t_cs_lown", "lent");
	Cvar_SetByPlayer("t_cs_lown", "chosen");
	T_EQ_STR(Cvar_VariableString("t_cs_lown"), "lent");
	T_EQ_STR(Cvar_OwnString("t_cs_lown"), "chosen");
	Cvar_PutBackAfterLoan("t_cs_lown", "theirs", whose, &own);
	for (int over = 0; over < 2; over++)
	{
		if (over)
		{
			Cvar_GiveBack("t_cs_lown");
			T_EQ_STR(Cvar_VariableString("t_cs_lown"), "theirs");
		}
		Com_sprintf(path, sizeof(path), "%s/config_l.cfg", FS_Gamedir());
		remove(path);
		Cvar_WriteVariables(path);
		T_CHECK(file_has(path, "set t_cs_lown \"mine\""));
	}
	remove(path);
	cs_teardown();
}

/* FIX548: a choice that Cvar_SetVar would refuse is refused at once while the cvar is lent, and does not wait: what waited stays */
TEST(cvar_refused_choice_in_a_loan_does_not_wait)
{
	cs_setup();
	for (int waits = 0; waits < 2; waits++)
	{
		const char *want = waits ? "good" : "mine";

		Cvar_Get("t_cs_linfo", "mine", CVAR_USERINFO);
		Cvar_Borrow("t_cs_linfo", "lent");
		if (waits)
		{
			Cvar_SetByPlayer("t_cs_linfo", "good");
		}
		Cvar_SetByPlayer("t_cs_linfo", "a;b\"c");
		T_EQ_STR(Cvar_VariableString("t_cs_linfo"), "lent");
		T_EQ_STR(Cvar_AfterLoan("t_cs_linfo", NULL, NULL), want);
		Cvar_GiveBack("t_cs_linfo");
		T_EQ_STR(Cvar_VariableString("t_cs_linfo"), want);
	}
	cs_teardown();
}
