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
 * The player-only registry (TASK284, src/common/cmdparser.c): a command
 * registered with Cmd_AddPlayerCommand, or one first argument registered
 * with Cmd_AddPlayerSubcommand, is refused by Cmd_ExecuteString when the
 * line holds a server's bytes (Cbuf_AddServerText), and runs from the
 * player's text. Every other command runs from both.
 *
 * =======================================================================
 */

#include <stdio.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/header/upscale.h"
#include "../../src/client/header/md5import.h"

extern sizebuf_t cmd_text;     /* src/common/cmdparser.c */
extern char defer_text_buf[];   /* src/common/cmdparser.c */

#define PO_REFUSAL "t_po: a server may not run this\n"
#define POS_REFUSAL "t_pos: a server may not deny\n"

static int po_runs;
static int plain_runs;
static int pos_runs;

static void
T_Po_f(void)
{
	po_runs++;
}

static void
T_Plain_f(void)
{
	plain_runs++;
}

static void
T_Pos_f(void)
{
	pos_runs++;
}

static void
po_setup(void)
{
	if (!Cmd_Exists("t_po"))
	{
		Cmd_AddPlayerCommand("t_po", T_Po_f, PO_REFUSAL);
	}

	if (!Cmd_Exists("t_plain"))
	{
		Cmd_AddCommand("t_plain", T_Plain_f);
	}

	if (!Cmd_Exists("t_pos"))
	{
		Cmd_AddCommand("t_pos", T_Pos_f);
		Cmd_AddPlayerSubcommand("t_pos", "deny", POS_REFUSAL);
	}

	SZ_Clear(&cmd_text);
	defer_text_buf[0] = 0;
	po_runs = 0;
	plain_runs = 0;
	pos_runs = 0;
	t_console_reset();
}

static void
run_server(const char *text)
{
	Cbuf_AddServerText(text);
	Cbuf_Execute();
}

static void
run_player(const char *text)
{
	Cbuf_AddText(text);
	Cbuf_Execute();
}

TEST(cmd_playeronly_refused_from_server_text)
{
	po_setup();
	run_server("t_po\n");
	T_EQ_INT(po_runs, 0);
	T_CONSOLE_HAS(PO_REFUSAL);
}

TEST(cmd_playeronly_runs_from_player_text)
{
	po_setup();
	run_player("t_po\n");
	T_EQ_INT(po_runs, 1);
	T_CHECK(!strstr(t_console(), PO_REFUSAL));
}

/* the name is matched as the command is, without case */
TEST(cmd_playeronly_refused_whatever_the_case)
{
	po_setup();
	run_server("T_PO\n");
	T_EQ_INT(po_runs, 0);
	T_CONSOLE_HAS(PO_REFUSAL);
}

TEST(cmd_plain_runs_from_server_and_player_text)
{
	po_setup();
	run_server("t_plain\n");
	T_EQ_INT(plain_runs, 1);
	run_player("t_plain\n");
	T_EQ_INT(plain_runs, 2);
}

/* a server line refused, the player's line after it runs */
TEST(cmd_playeronly_mixed_lines)
{
	po_setup();
	run_server("t_po; t_plain\n");
	run_player("t_po\n");
	T_EQ_INT(po_runs, 1);
	T_EQ_INT(plain_runs, 1);
}

/* an alias a server defined is the server's whoever runs it (FIX156) */
TEST(cmd_playeronly_refused_through_a_server_alias)
{
	po_setup();
	run_server("alias t_po_alias t_po\n");
	run_player("t_po_alias\n");
	T_EQ_INT(po_runs, 0);
	T_CONSOLE_HAS(PO_REFUSAL);
}

TEST(cmd_playeronly_subcommand)
{
	po_setup();
	run_server("t_pos deny\n");
	T_EQ_INT(pos_runs, 0);
	T_CONSOLE_HAS(POS_REFUSAL);

	t_console_reset();
	run_server("t_pos other\n");
	run_server("t_pos\n");
	run_server("t_pos DENY\n");   /* the argument is compared exactly */
	T_EQ_INT(pos_runs, 3);
	T_CHECK(!strstr(t_console(), POS_REFUSAL));

	run_player("t_pos deny\n");
	T_EQ_INT(pos_runs, 4);
}

TEST(cmd_playeronly_lookup)
{
	po_setup();
	T_CHECK(Cmd_PlayerOnlyRefusal("t_po", NULL) != NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_po", "x") != NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_pos", "deny") != NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_pos", "") == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_pos", NULL) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_plain", NULL) == NULL);
}

/* removing a command removes its entries: a command added again under
   the same name with Cmd_AddCommand is not player-only */
TEST(cmd_playeronly_removed_with_the_command)
{
	po_setup();
	Cmd_RemoveCommand("t_po");
	T_CHECK(Cmd_PlayerOnlyRefusal("t_po", NULL) == NULL);
	Cmd_AddCommand("t_po", T_Po_f);
	SZ_Clear(&cmd_text);
	run_server("t_po\n");
	T_EQ_INT(po_runs, 1);
	Cmd_RemoveCommand("t_po");
}

/* an add that is refused still marks the name, as
   Cmd_AddPlayerSubcommand does: a name that is already a plain command
   keeps its own function, which a server's line may no longer run and
   the player's still runs; and a plain add over a player-only command
   leaves it refused (unless the name is also a cvar: then
   Cmd_AddFunction removes the command, and with it the entry, first) */
TEST(cmd_playeronly_refused_add_still_marks)
{
	po_setup();
	Cmd_AddPlayerCommand("t_plain", T_Po_f, PO_REFUSAL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_plain", NULL) != NULL);
	run_server("t_plain\n");
	T_EQ_INT(plain_runs, 0);
	T_EQ_INT(po_runs, 0);
	T_CONSOLE_HAS(PO_REFUSAL);
	run_player("t_plain\n");
	T_EQ_INT(plain_runs, 1);
	T_EQ_INT(po_runs, 0);

	t_console_reset();
	Cmd_AddCommand("t_po", T_Plain_f);
	run_server("t_po\n");
	T_EQ_INT(po_runs, 0);
	T_EQ_INT(plain_runs, 1);
	T_CONSOLE_HAS(PO_REFUSAL);

	/* po_setup adds it back plain for the tests that follow */
	Cmd_RemoveCommand("t_plain");
}

/*
 * The equality proof (TASK284): every entry of the baseline,
 * tests/baselines/player-only-commands.txt, which
 * tests/check-player-only-commands.sh holds equal to the registrations in
 * src/, is refused from server text with the line it printed before the
 * registry (docs/runbook/TASK284.md), and a sample of other commands
 * still runs from server text. import_md5 is the real command, as
 * CL_InitLocal registers it; upscale_textures, ios_orientation and in_probe
 * are stand-ins registered with the same calls and lines as src/
 * (input/sdl3.c and vid/vid.c are not in the suite; the real upscale_textures, from cl_upscale_cmd.c, is
 * refused from a server's line in test_upscale_cmd.c).
 */

/* the lines traced before the change, as the commands printed them;
   vid_preset_saved (TASK354) and s_sdldriver (FIX408) are later and print
   the same cvar line, and ios_orientation (FIX207) is later too */
static const struct
{
	const char *kind, *name, *arg1, *line;
} po_before[] = {
	{ "command", "import_md5", NULL, "import_md5: refused from a server's or a demo's text, while a demo plays or while connected to a remote server\n" },
	{ "command", "ios_orientation", NULL, "ios_orientation: refused from a server's or a demo's text\n" },
	{ "command", "setenv", NULL, CL_SETENV_SERVER_REFUSAL },
	{ "command", "upscale_textures", NULL, "upscale_textures: refused from a server's or a demo's text, while a demo plays or while connected to a remote server\n" },
	{ "subcommand", "in_probe", "script", "in_probe: a server may not start a script\n" },
	{ "cvar", "nextdemo", NULL, "nextdemo may not be set by the server.\n" },
	{ "cvar", "nextserver", NULL, "nextserver may not be set by the server.\n" },
	{ "cvar", "vid_preset_saved", NULL, "vid_preset_saved may not be set by the server.\n" },
	{ "cvar", "s_sdldriver", NULL, "s_sdldriver may not be set by the server.\n" },
};

#define PO_BEFORE_N ((int)(sizeof(po_before) / sizeof(po_before[0])))

static int stand_runs;

static void
T_Stand_f(void)
{
	stand_runs++;
}

static int
po_find(const char *kind, const char *name, const char *arg1)
{
	int i;

	for (i = 0; i < PO_BEFORE_N; i++)
	{
		if (!strcmp(po_before[i].kind, kind) && !strcmp(po_before[i].name, name) &&
			(!po_before[i].arg1 == !arg1) &&
			(!arg1 || !strcmp(po_before[i].arg1, arg1)))
		{
			return i;
		}
	}

	return -1;
}

TEST(cmd_playeronly_baseline_equals_before)
{
	FILE *f;
	char buf[256], kind[64], name[64], arg1[64], line[160];
	int i, n, entries, seen[PO_BEFORE_N];

	po_setup();
	memset(seen, 0, sizeof(seen));
	stub_client_cvars();
	cls.state = ca_disconnected;
	cl.attractloop = false;

	/* registered as src/ registers them */
	if (!Cmd_Exists("import_md5"))
	{
		Cmd_AddPlayerCommand("import_md5", CL_MD5Import_f,
			MD5IMPORT_SERVER_REFUSAL);
	}

	Cmd_AddPlayerCommand("upscale_textures", T_Stand_f, UPSCALE_SERVER_REFUSAL);
	Cmd_AddPlayerCommand("ios_orientation", T_Stand_f,
		"ios_orientation: refused from a server's or a demo's text\n");

	/* the real setenv, when test_cl_setenv.c ran first */
	if (!Cmd_Exists("setenv"))
	{
		Cmd_AddPlayerCommand("setenv", T_Stand_f, CL_SETENV_SERVER_REFUSAL);
	}

	Cmd_AddCommand("in_probe", T_Stand_f);
	Cmd_AddPlayerSubcommand("in_probe", "script",
		"in_probe: a server may not start a script\n");

	f = fopen("tests/baselines/player-only-commands.txt", "r");
	T_CHECK(f != NULL);

	if (!f)
	{
		return;
	}

	entries = 0;

	while (fgets(buf, sizeof(buf), f))
	{
		arg1[0] = 0;
		n = sscanf(buf, "%63s %63s %63s", kind, name, arg1);

		if (n < 2 || kind[0] == '#' || !strcmp(kind, "reader") ||
			!strcmp(kind, "open"))
		{
			continue;
		}

		if (!strcmp(name, "upscale_cancel"))
		{
			/* added after the trace (FIX409); test_upscale_cmd.c runs it */
			continue;
		}

		entries++;
		i = po_find(kind, name, n == 3 ? arg1 : NULL);

		if (i < 0)
		{
			t_fail(__FILE__, __LINE__, "a baseline entry with no traced line: %s", buf);
			continue;
		}

		seen[i]++;
		SZ_Clear(&cmd_text);
		t_console_reset();
		stand_runs = 0;

		if (!strcmp(kind, "cvar"))
		{
			Cvar_Set(name, "t_before");
			Com_sprintf(line, sizeof(line), "set %s t_server\n", name);
			run_server(line);
			T_CONSOLE_HAS(po_before[i].line);
			T_EQ_STR(Cvar_VariableString(name), "t_before");

			Com_sprintf(line, sizeof(line), "%s t_server\n", name);
			run_server(line);
			T_EQ_STR(Cvar_VariableString(name), "t_before");

			Com_sprintf(line, sizeof(line), "set %s t_player\n", name);
			run_player(line);
			T_EQ_STR(Cvar_VariableString(name), "t_player");
			Cvar_Set(name, "");
			continue;
		}

		Com_sprintf(line, sizeof(line), "%s %s\n", name,
			n == 3 ? arg1 : "/nonexistent/pak0.pak");
		run_server(line);
		T_CONSOLE_HAS(po_before[i].line);
		T_EQ_INT(stand_runs, 0);
		T_CHECK(!strstr(t_console(), "usage:"));
		T_CHECK(!strstr(t_console(), "cannot be opened"));

		if (n == 3)
		{
			/* the command's other uses stay open to a server */
			Com_sprintf(line, sizeof(line), "%s t_other\n", name);
			run_server(line);
			T_EQ_INT(stand_runs, 1);
		}
		else if (strcmp(name, "import_md5") && strcmp(name, "setenv"))
		{
			Com_sprintf(line, sizeof(line), "%s\n", name);
			run_player(line);
			T_EQ_INT(stand_runs, 1);
		}
	}

	fclose(f);

	/* every traced refusal is in the baseline once, and nothing else is */
	T_EQ_INT(entries, PO_BEFORE_N);

	for (i = 0; i < PO_BEFORE_N; i++)
	{
		T_EQ_INT(seen[i], 1);
	}

	/* a sample of the other commands runs from server text */
	SZ_Clear(&cmd_text);
	t_console_reset();
	run_server("echo t_echo_ran\n");
	T_CONSOLE_HAS("t_echo_ran");
	run_server("set t_po_cvar t_set_ran\n");
	T_EQ_STR(Cvar_VariableString("t_po_cvar"), "t_set_ran");
	run_server("alias t_po_al \"set t_po_cvar t_alias_ran\"\nt_po_al\n");
	T_EQ_STR(Cvar_VariableString("t_po_cvar"), "t_alias_ran");
	run_server("set t_po_v \"set t_po_cvar t_vstr_ran\"\nvstr t_po_v\n");
	T_EQ_STR(Cvar_VariableString("t_po_cvar"), "t_vstr_ran");
	run_server("t_plain\n");
	T_EQ_INT(plain_runs, 1);
	T_CHECK(Cmd_PlayerOnlyRefusal("echo", NULL) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("exec", NULL) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("alias", NULL) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("vstr", NULL) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("cmdlist", NULL) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("in_probe", "pad") == NULL);

	Cmd_RemoveCommand("upscale_textures");
	Cmd_RemoveCommand("ios_orientation");
	Cmd_RemoveCommand("setenv");
	Cmd_RemoveCommand("in_probe");
	SZ_Clear(&cmd_text);
}
