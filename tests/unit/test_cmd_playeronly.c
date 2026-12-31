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
 * The player-only registry (TASK284, src/common/cmdparser.c): a command
 * registered with Cmd_AddPlayerCommand, or one first argument registered
 * with Cmd_AddPlayerSubcommand, is refused by Cmd_ExecuteString when the
 * line holds a server's bytes (Cbuf_AddServerText), and runs from the
 * player's text. Every other command runs from both.
 *
 * =======================================================================
 */

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/header/upscale.h"
#include "../../src/client/header/md5import.h"
#include "../../src/client/menu/header/vidrules.h"
#include "../../src/client/menu/header/optsearch.h"
/* both headers name a client_state_t, of which this file uses client.h's */
#define client_state_t sv_client_state_t
#include "../../src/server/header/server.h"
#undef client_state_t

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
	T_EQ_INT(pos_runs, 2);
	T_CHECK(!strstr(t_console(), POS_REFUSAL));

	/* the argument is matched without case, as the name is (FIX500) */
	run_server("T_POS Deny\n");
	T_EQ_INT(pos_runs, 2);
	T_CONSOLE_HAS(POS_REFUSAL);

	run_player("t_pos deny\nt_pos DENY\n");
	T_EQ_INT(pos_runs, 4);
}

TEST(cmd_playeronly_lookup)
{
	po_setup();
	T_CHECK(Cmd_PlayerOnlyRefusal("t_po", NULL, TEXT_SERVER) != NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_po", "x", TEXT_SERVER) != NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_pos", "deny", TEXT_SERVER) != NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_pos", "", TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_pos", NULL, TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("t_plain", NULL, TEXT_SERVER) == NULL);

	/* an argument in another letter case is the same entry (FIX500) */
	Cmd_AddPlayerSubcommand("t_pos", "DENY", "t_other\n");
	Cmd_AddPlayerSubcommand("t_pos", "deny", POS_REFUSAL);
	T_EQ_STR(Cmd_PlayerOnlyRefusal("t_pos", "deny", TEXT_SERVER), POS_REFUSAL);
}

/* removing a command removes its entries: a command added again under
   the same name with Cmd_AddCommand is not player-only */
TEST(cmd_playeronly_removed_with_the_command)
{
	po_setup();
	Cmd_RemoveCommand("t_po");
	T_CHECK(Cmd_PlayerOnlyRefusal("t_po", NULL, TEXT_SERVER) == NULL);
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
	T_CHECK(Cmd_PlayerOnlyRefusal("t_plain", NULL, TEXT_SERVER) != NULL);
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
 * still runs from server text. The local ones are refused in the text of a
 * server on another computer, and run in that of the game that runs here
 * (FIX455). import_md5 is the real command, as CL_InitLocal registers it;
 * upscale_textures, ios_orientation and in_probe are stand-ins registered
 * with the same calls and lines as src/ (input/sdl3.c and vid/vid.c are not
 * in the suite; the real upscale_textures, from cl_upscale_cmd.c, is
 * refused from a server's line in test_upscale_cmd.c).
 */

/* the lines traced before the change, as the commands printed them;
   vid_preset_saved (TASK354), s_sdldriver (FIX408) and logfile
   and log_stats (FIX435) are later and print the same cvar line;
   ios_orientation (FIX207) and optimize (FIX436) are later too, and
   test_optimize.c runs the real optimize; so are rcon and its two cvars
   (FIX454), with the real rcon at the end here, the two cvars that say what
   the GPU can do (TASK193), and in_probe as a whole,
   rt_preset save and the local commands (FIX455), of which
   test_sv_levelname.c runs the real ones; sv writeip (FIX500) is the real sv,
   with no game; condump (FIX511) runs as shipped in the cmd_write_ tests;
   bind_gamepad (TASK384) and bind_wasd (TASK400) run in test_menu_saved.c, and
   vid_preset (TASK396) in test_gfx_saved.c */
#define PO_LOCAL(NAME) NAME ": refused from the text of another server or of a demo\n"
#define PO_WRITEIP "sv writeip: refused from a server's or a demo's text\n"
#define PO_CONDUMP "condump: refused from a server's or a demo's text. To write the file, type the command and the name yourself.\n"
#define PO_PRESET "vid_preset: refused from a server's or a demo's text\n"
#define PO_BINDPAD "bind_gamepad: refused from a server's or a demo's text. To give the gamepad's free buttons their commands, type it yourself.\n"
#define PO_BINDWASD "bind_wasd: refused from a server's or a demo's text. To walk with W, A, S and D, type it yourself.\n"

static const struct
{
	const char *kind, *name, *arg1, *line;
} po_before[] = {
	{ "command", "condump", NULL, PO_CONDUMP },
	{ "command", "import_md5", NULL, "import_md5: refused from a server's or a demo's text, while a demo plays or while connected to a remote server\n" },
	{ "command", "ios_orientation", NULL, "ios_orientation: refused from a server's or a demo's text\n" },
	{ "command", "bind_gamepad", NULL, PO_BINDPAD },
	{ "command", "bind_wasd", NULL, PO_BINDWASD },
	{ "command", "vid_preset", NULL, PO_PRESET },
	{ "command", "optimize", NULL, OPTIMIZE_SERVER_REFUSAL },
	{ "command", "setenv", NULL, CL_SETENV_SERVER_REFUSAL },
	{ "command", "upscale_textures", NULL, "upscale_textures: refused from a server's or a demo's text, while a demo plays or while connected to a remote server\n" },
	{ "command", "in_probe", NULL, "in_probe: a server may not make up input\n" },
	{ "subcommand", "rt_preset", "save", RTPRESET_SERVER_REFUSAL },
	{ "subcommand", "sv", "writeip", PO_WRITEIP },
	{ "local", "demomap", NULL, PO_LOCAL("demomap") },
	{ "local", "gamemap", NULL, PO_LOCAL("gamemap") },
	{ "local", "load", NULL, PO_LOCAL("load") },
	{ "local", "map", NULL, PO_LOCAL("map") },
	{ "local", "save", NULL, PO_LOCAL("save") },
	{ "cvar", "nextdemo", NULL, "nextdemo may not be set by the server.\n" },
	{ "cvar", "nextserver", NULL, "nextserver may not be set by the server.\n" },
	{ "cvar", "vid_preset_saved", NULL, "vid_preset_saved may not be set by the server.\n" },
	{ "cvar", "s_sdldriver", NULL, "s_sdldriver may not be set by the server.\n" },
	{ "cvar", "logfile", NULL, "logfile may not be set by the server.\n" },
	{ "cvar", "log_stats", NULL, "log_stats may not be set by the server.\n" },
	{ "command", "rcon", NULL, CL_RCON_SERVER_REFUSAL },
	{ "cvar", "rcon_password", NULL, "rcon_password may not be set by the server.\n" },
	{ "cvar", "rcon_address", NULL, "rcon_address may not be set by the server.\n" },
	{ "cvar", "r_metalfx_modes", NULL, "r_metalfx_modes may not be set by the server.\n" },
	{ "cvar", "r_rt_available", NULL, "r_rt_available may not be set by the server.\n" },
	{ "cvar", "r_gpu", NULL, "r_gpu may not be set by the server.\n" },
	{ "cvar", "vid_gl3_taken", NULL, "vid_gl3_taken may not be set by the server.\n" },
	{ "cvar", "r_hdr_headroom", NULL, "r_hdr_headroom may not be set by the server.\n" },
	{ "cvar", "vid_gpu_speed", NULL, "vid_gpu_speed may not be set by the server.\n" },
	{ "cvar", "cl_md5_given", NULL, "cl_md5_given may not be set by the server.\n" },
	{ "cvar", "allow_download", NULL, "allow_download may not be set by the server.\n" },
	{ "cvar", "allow_download_maps", NULL, "allow_download_maps may not be set by the server.\n" },
	{ "cvar", "allow_download_models", NULL, "allow_download_models may not be set by the server.\n" },
	{ "cvar", "allow_download_players", NULL, "allow_download_players may not be set by the server.\n" },
	{ "cvar", "allow_download_sounds", NULL, "allow_download_sounds may not be set by the server.\n" },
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
	char buf[1024], kind[64], name[64], arg1[64], line[160];
	int i, n, entries, seen[PO_BEFORE_N];
	qboolean stand_opt;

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
	Cmd_AddPlayerCommand("rcon", T_Stand_f, CL_RCON_SERVER_REFUSAL);
	Cmd_AddPlayerCommand("condump", T_Stand_f, PO_CONDUMP);
	Cmd_AddPlayerCommand("ios_orientation", T_Stand_f,
		"ios_orientation: refused from a server's or a demo's text\n");

	/* the real setenv, when test_cl_setenv.c ran first */
	if (!Cmd_Exists("setenv"))
	{
		Cmd_AddPlayerCommand("setenv", T_Stand_f, CL_SETENV_SERVER_REFUSAL);
	}

	/* the real optimize, when test_optimize.c ran first */
	stand_opt = !Cmd_Exists("optimize");

	if (stand_opt)
	{
		Cmd_AddPlayerCommand("optimize", T_Stand_f, OPTIMIZE_SERVER_REFUSAL);
	}

	Cmd_AddPlayerCommand("bind_gamepad", T_Stand_f, PO_BINDPAD);
	Cmd_AddPlayerCommand("bind_wasd", T_Stand_f, PO_BINDWASD);
	Cmd_AddPlayerCommand("vid_preset", T_Stand_f, PO_PRESET);
	Cmd_AddPlayerCommand("in_probe", T_Stand_f,
		"in_probe: a server may not make up input\n");
	Cmd_RemoveCommand("rt_preset");
	Cmd_AddCommand("rt_preset", T_Stand_f);
	Cmd_AddPlayerSubcommand("rt_preset", "save", RTPRESET_SERVER_REFUSAL);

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
			!strcmp(kind, "open") || !strcmp(kind, "write"))
		{
			continue;
		}

		if (!strcmp(name, "upscale_cancel"))
		{
			/* added after the trace (FIX409); test_upscale_cmd.c runs it */
			continue;
		}

		entries++;
		n = strcmp(kind, "subcommand") ? 2 : n; /* the rest is a reason */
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
			T_CHECK(stand_runs == 1 || strstr(t_console(), "No game loaded."));
		}
		else if (!strcmp(kind, "local"))
		{
			/* the real one, as the server registers it */
			T_CHECK(Cmd_PlayerOnlyRefusal(name, NULL, TEXT_GAME) == NULL);
		}
		else if (strcmp(name, "import_md5") && strcmp(name, "optimize") &&
			strcmp(name, "setenv"))
		{
			Com_sprintf(line, sizeof(line), "%s\n", name);
			run_player(line);
			T_EQ_INT(stand_runs, 1);
			Cbuf_AddGameText(line);
			Cbuf_Execute();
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
	T_CHECK(Cmd_PlayerOnlyRefusal("echo", NULL, TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("exec", NULL, TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("alias", NULL, TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("vstr", NULL, TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("cmdlist", NULL, TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("in_probe", "pad", TEXT_GAME) != NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("rt_preset", "load", TEXT_SERVER) == NULL);
	T_CHECK(Cmd_PlayerOnlyRefusal("rt_preset", "save", TEXT_GAME) != NULL);
	Cmd_RemoveCommand("rt_preset");
	Cmd_RemoveCommand("upscale_textures");
	Cmd_RemoveCommand("rcon");
	Cmd_RemoveCommand("condump");
	Cmd_RemoveCommand("bind_gamepad");
	Cmd_RemoveCommand("bind_wasd");
	Cmd_RemoveCommand("vid_preset");
	Cmd_RemoveCommand("ios_orientation");
	Cmd_RemoveCommand("setenv");
	Cmd_RemoveCommand("in_probe");

	/* test_optimize.c registers the real one once */
	if (stand_opt)
	{
		Cmd_RemoveCommand("optimize");
	}

	SZ_Clear(&cmd_text);
}

/*
 * FIX435: logfile and
 * log_stats make the engine write a file with no bound on its size, so a
 * server's line may set none of them. Each cvar holds a value of the
 * player's from which every line below would move it (a number, so that
 * inc, dec and toggle work, and not the default, so that reset does).
 * FIX454: rcon_password and rcon_address say what rcon sends and where.
 * TASK193: r_metalfx_modes and r_rt_available are the renderer's, and the
 * menu picks by them what a graphics preset saves.
 * FIX531: the five allow_download settings are the player's word on what a
 * server may put on their disk.
 * The engine has no command named cycle: toggle with values is it.
 */
static const struct
{
	const char *name, *def, *held;
	int flags;
} po_kept[] = {
	{ "logfile", "1", "0", CVAR_ARCHIVE },
	{ "log_stats", "0", "1", 0 },
	{ "rcon_password", "", "1", 0 },
	{ "rcon_address", "", "1", 0 },
	{ "r_metalfx_modes", "0", "1", 0 },
	{ "r_rt_available", "0", "1", 0 },
	{ "r_gpu", "0", "1", 0 },
	{ "r_hdr_headroom", "0", "1", 0 },
	{ "vid_gpu_speed", "", "1", CVAR_ARCHIVE },
	{ "cl_md5_given", "0", "1", CVAR_ARCHIVE },
	{ "allow_download", "1", "0", CVAR_ARCHIVE },
	{ "allow_download_maps", "1", "0", CVAR_ARCHIVE },
	{ "allow_download_models", "1", "0", CVAR_ARCHIVE },
	{ "allow_download_players", "0", "1", CVAR_ARCHIVE },
	{ "allow_download_sounds", "1", "0", CVAR_ARCHIVE },
};

#define PO_KEPT_N ((int)(sizeof(po_kept) / sizeof(po_kept[0])))

static cvar_t *
po_hold(int i)
{
	cvar_t *var;

	var = Cvar_Get(po_kept[i].name, po_kept[i].def, po_kept[i].flags);
	Cvar_FullSet(po_kept[i].name, po_kept[i].held, po_kept[i].flags);
	var->modified = false;
	SZ_Clear(&cmd_text);
	t_console_reset();

	return var;
}

/* The line that just ran changed nothing of the cvar, not the modified
   flag either (log_stats reopens stats.log on it), and was refused. */
static void
po_kept_check(const cvar_t *var, int i, const char *what)
{
	char refusal[80];

	Com_sprintf(refusal, sizeof(refusal), "%s may not be set by the server.\n",
		po_kept[i].name);

	if (strcmp(var->string, po_kept[i].held) || var->modified ||
		var->flags != po_kept[i].flags || !strstr(t_console(), refusal))
	{
		t_fail(__FILE__, __LINE__, "%s after a server's \"%s\": \"%s\", want \"%s\", modified %d, flags %d; console:\n%s",
			po_kept[i].name, what, var->string, po_kept[i].held,
			var->modified, var->flags, t_console());
	}
}

/* Key_Bind_f (cl_keyboard.c, not in the suite) for a one-letter key: the
   words behind the key are one binding */
static void
T_PoBind_f(void)
{
	char cmd[1024] = "";
	int i;

	for (i = 2; i < Cmd_Argc(); i++)
	{
		Q_strlcat(cmd, Cmd_Argv(i), sizeof(cmd));
		Q_strlcat(cmd, (i < Cmd_Argc() - 1) ? " " : "", sizeof(cmd));
	}

	Key_SetBinding(Cmd_Argv(1)[0], cmd);
}

static void
po_press(int key)
{
	Key_AddBindingText(key, keybindings[key]);
	Cbuf_Execute();
}

/* a file of the player's that sets the cvar */
static void
po_write_cfg(const char *name, const char *value)
{
	const char *line = va("set %s \"%s\"\n", name, value);

	t_write_file("data/baseq2/t_po.cfg", line, strlen(line));
}

TEST(cmd_playeronly_kept_cvar_server_lines)
{
	static const char *lines[] = {
		"set %s 7", "set %s 7 a", "set %s 7 u", "set %s 7 s", "%s 7",
		"reset %s", "toggle %s", "toggle %s 0 1 7", "inc %s", "inc %s 3",
		"dec %s",
	};
	cvar_t *var;
	int i, j;

	for (i = 0; i < PO_KEPT_N; i++)
	{
		for (j = 0; j < (int)(sizeof(lines) / sizeof(lines[0])); j++)
		{
			var = po_hold(i);
			run_server(va(lines[j], po_kept[i].name));
			run_server("\n");
			po_kept_check(var, i, lines[j]);
		}

		Cvar_FullSet(po_kept[i].name, po_kept[i].def, po_kept[i].flags);
	}
}

/* The text a server leaves for later: an alias, a bind and a cvar for
   vstr that the player's own line or key runs, and a file of the
   player's that the server has the client exec. */
TEST(cmd_playeronly_kept_cvar_server_indirect)
{
	cvar_t *var;
	const char *name;
	int i;

	Cmd_AddCommand("bind", T_PoBind_f);

	for (i = 0; i < PO_KEPT_N; i++)
	{
		name = po_kept[i].name;
		var = po_hold(i);
		run_server(va("alias t_poal \"set %s 7\"\n", name));
		run_player("t_poal\n");
		po_kept_check(var, i, "alias");

		var = po_hold(i);
		run_server(va("bind p \"set %s 7\"\n", name));
		po_press('p');
		po_kept_check(var, i, "bind");

		var = po_hold(i);
		run_server(va("set t_povs \"set %s 7\"\n", name));
		run_player("vstr t_povs\n");
		po_kept_check(var, i, "vstr");

		var = po_hold(i);
		po_write_cfg(name, "7");
		run_server("exec t_po.cfg\n");
		T_CONSOLE_HAS("execing t_po.cfg.\n");
		po_kept_check(var, i, "exec");

		Cvar_FullSet(name, po_kept[i].def, po_kept[i].flags);
	}

	Key_FreeBindings();
	Cmd_RemoveCommand("bind");
}

static void
po_child(void (*fn)(void *), void *arg)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(fn, arg, out, sizeof(out)), 0);
}

/* A test whose body, which follows, runs in a child, for what it changes */
#define PO_CHILD(NAME) \
	static void NAME##_child(void *unused); \
	TEST(NAME) { po_child(NAME##_child, NULL); } \
	static void NAME##_child(void *unused)

/* resetall, in a child: it would reset the cvars of the other tests */
PO_CHILD(cmd_playeronly_kept_cvar_server_resetall)
{
	cvar_t *var[PO_KEPT_N];
	int i;

	for (i = 0; i < PO_KEPT_N; i++)
	{
		var[i] = po_hold(i);
	}

	run_server("resetall\n");

	for (i = 0; i < PO_KEPT_N; i++)
	{
		T_EQ_STR(var[i]->string, po_kept[i].held);
	}
}

/* +set, as Qcommon_Init runs it, in a child: it replaces the arguments */
PO_CHILD(cmd_playeronly_kept_cvar_command_line)
{
	static char *argv[] = { "quake2", "+set", "s_sdldriver", "7",
		"+set", "logfile", "7", "+set", "log_stats", "7",
		"+set", "rcon_password", "7", "+set", "rcon_address", "7",
		"+set", "r_metalfx_modes", "7", "+set", "r_rt_available", "7",
		"+set", "r_gpu", "7", "+set", "r_hdr_headroom", "7",
		"+set", "vid_gpu_speed", "7", "+set", "cl_md5_given", "7",
		"+set", "allow_download", "7", "+set", "allow_download_maps", "7",
		"+set", "allow_download_models", "7",
		"+set", "allow_download_players", "7",
		"+set", "allow_download_sounds", "7" };
	int i;

	for (i = 0; i < PO_KEPT_N; i++)
	{
		po_hold(i);
	}

	COM_InitArgv((int)(sizeof(argv) / sizeof(argv[0])), argv);
	Cbuf_AddEarlyCommands(false);
	Cbuf_Execute();

	for (i = 0; i < PO_KEPT_N; i++)
	{
		T_EQ_STR(Cvar_VariableString(po_kept[i].name), "7");
	}
}

/* a file of the game directory, "" when it cannot be read */
static const char *
po_file_text(const char *name)
{
	static char text[65536];
	FILE *f;

	f = fopen(va("%s/%s", FS_Gamedir(), name), "r");
	text[f ? fread(text, 1, sizeof(text) - 1, f) : 0] = '\0';

	if (f)
	{
		fclose(f);
	}

	return text;
}

/* The log a refused line leaves: open, the same file, still written. */
PO_CHILD(cmd_playeronly_kept_cvar_running_log)
{
	extern cvar_t *logfile_active;
	extern FILE *logfile;
	FILE *log;

	logfile_active = Cvar_Get("logfile", "1", CVAR_ARCHIVE);
	run_player("set logfile 2\n");
	Com_Printf("before the server\n");
	log = logfile;
	T_CHECK(log != NULL);

	run_server("set logfile 0\n");
	Com_Printf("after the server\n");
	T_CHECK(logfile == log);
	T_CHECK(strstr(po_file_text("qconsole.log"), "before the server\n"
		"logfile may not be set by the server.\nafter the server\n") != NULL);

	/* the player's own line still stops it */
	run_player("set logfile 0\n");
	Com_Printf("off\n");
	T_CHECK(strstr(po_file_text("qconsole.log"), "after the server\n") != NULL);
	T_CHECK(strstr(po_file_text("qconsole.log"), "off\n") == NULL);
}
/* The player's console and config, and the engine's own write (a renderer
   writes a value back), still set them. */
TEST(cmd_playeronly_kept_cvar_player_can_set)
{
	cvar_t *var;
	const char *name;
	int i;

	for (i = 0; i < PO_KEPT_N; i++)
	{
		name = po_kept[i].name;
		var = po_hold(i);
		run_player(va("set %s 7\n", name));
		T_EQ_STR(var->string, "7");
		run_player(va("%s 8\n", name));
		T_EQ_STR(var->string, "8");
		run_player(va("reset %s\n", name));
		T_EQ_STR(var->string, po_kept[i].def);
		po_write_cfg(name, "9");
		run_player("exec t_po.cfg\n");
		T_EQ_STR(var->string, "9");
		Cvar_Set(name, po_kept[i].def);
		T_EQ_STR(var->string, po_kept[i].def);
		T_CHECK(!strstr(t_console(), "may not be set"));
	}
}

/*
 * TASK193: a command of a server's line that draws, "precache" say, runs the
 * renderer, which puts back what it says of the device (Cvar_SetByRenderer,
 * the renderer's Cvar_Set): over a value of the player's here, and in a cvar
 * that the server's line was the first to name.
 */
static void
T_PoDraw_f(void)
{
	Cvar_SetByRenderer("r_metalfx_modes", "15");
	Cvar_SetByRenderer("r_rt_available", "1");
	Cvar_SetByRenderer("r_gpu", "11 Apple M6");
	Cvar_SetByRenderer("s_sdldriver", "7");
	Cvar_SetByRenderer("t_po_drawn", "7");
}

PO_CHILD(cmd_playeronly_kept_cvar_renderer_in_a_server_line)
{
	static const struct { const char *player, *server; } lines[] = {
		{ "\n", "set r_metalfx_modes 1; set r_rt_available 0; set r_gpu 1; t_po_draw\n" },
		{ "set r_metalfx_modes 1; set r_rt_available 0; set r_gpu 1\n", "t_po_draw\n" },
		{ "\n", "t_po_draw; set r_metalfx_modes 1; set r_rt_available 0; set r_gpu 1\n" },
	};
	int i;

	t_console_rearm();
	Cmd_AddCommand("t_po_draw", T_PoDraw_f);

	for (i = 0; i < (int)(sizeof(lines) / sizeof(lines[0])); i++)
	{
		run_player("set t_po_drawn 0\n");
		Cvar_Set("s_sdldriver", "");
		run_player(lines[i].player);
		t_console_reset();
		run_server(lines[i].server);
		T_EQ_STR(Cvar_VariableString("r_metalfx_modes"), "15");
		T_EQ_STR(Cvar_VariableString("r_rt_available"), "1");
		T_EQ_STR(Cvar_VariableString("r_gpu"), "11 Apple M6");
		T_CHECK(!Cvar_ServerWrote("r_gpu"));
		T_CHECK(!Cvar_ServerWrote("r_metalfx_modes"));
		T_CHECK(!Cvar_ServerWrote("r_rt_available"));
		T_EQ_INT(strstr(t_console(), "r_metalfx_modes may not be set by the server.\n") != NULL, i != 1);
		T_EQ_INT(strstr(t_console(), "r_rt_available may not be set by the server.\n") != NULL, i != 1);

		T_EQ_INT(strstr(t_console(), "r_gpu may not be set by the server.\n") != NULL, i != 1);

		/* and so is all else that the renderer writes there: not the line's (FIX508) */
		T_EQ_STR(Cvar_VariableString("s_sdldriver"), "7");
		T_CHECK(!strstr(t_console(), "s_sdldriver may not be set by the server.\n"));
		T_EQ_STR(Cvar_VariableString("t_po_drawn"), "7");
		T_CHECK(!Cvar_ServerWrote("t_po_drawn"));
	}
}

/* FIX508: a value out of a file that a load of the config files reads is the
   engine's doing, and what the player types, or runs from a file, is not */
TEST(cmd_load_wrote_the_value)
{
	int held;

	for (held = 0; held < 2; held++)
	{
		run_player("set t_po_load 1\n");
		T_CHECK(!Cvar_LoadWrote("t_po_load"));
		po_write_cfg("t_po_load", "2");
		Cbuf_AddConfigText("exec t_po.cfg\n", "\n", held);
		Cbuf_Execute();
		T_EQ_STR(Cvar_VariableString("t_po_load"), "2");
		T_CHECK(Cvar_LoadWrote("t_po_load"));
		run_player("set t_po_load 3\n");
		T_CHECK(!Cvar_LoadWrote("t_po_load"));
		run_player("exec t_po.cfg\n");
		T_EQ_STR(Cvar_VariableString("t_po_load"), "2");
		T_CHECK(!Cvar_LoadWrote("t_po_load"));
	}
}

/* What a name must not hold in a line of command text: asked by the
   download filter, by Tab and by the menus (tests/menu/menukey_test.c). */
TEST(cmd_playeronly_name_span)
{
	static const struct
	{
		const char *name;
		int span;
	} names[] = {
		{ "", 0 }, { "a b", 3 }, { "[a]", 3 }, { "it's", 4 },
		{ "caf\xc3\xa9", 5 }, { "a\x7f$+b", 5 },
		{ ";b", 0 }, { "a;b", 1 }, { "a\"b", 1 }, { "a\nb", 1 },
		{ "a\rb", 1 }, { "a\x01;", 1 }, { "a\x1f", 1 },
	};
	int i;

	for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
	{
		T_EQ_INT((int)Cmd_NameSpan(names[i].name), names[i].span);
	}
}

/* Tab puts a name into the player's line: not one that is more than a
   word there, which a server can define or have the client download. From
   0x80 up is a blank to the tokenizer, whose char is signed, and a '$' puts
   a cvar's value there when the line runs. */
TEST(cmd_playeronly_completion_is_one_word)
{
	static const char *maps[] = { "t_cpm;t_po", "t_cpm x", "t_cpm\xc3\xa9", "t_cpm$x", "t_cpmap" };
	static const char seps[] = "; \t\v\x01\x80\xa0\xff$";
	int i;

	po_setup();

	for (i = 0; seps[i]; i++)
	{
		run_server(va("alias \"t_cpla%ct_po\" x\nset \"t_cplb%cx\" 1\n",
			seps[i], seps[i]));
	}

	T_CHECK(!Cmd_CompleteCommand("t_cpl"));
	run_server("alias t_cplc x\nset t_cpld 1\n");
	t_console_reset();
	T_EQ_STR(Cmd_CompleteCommand("t_cp"), "t_cpl");
	T_EQ_STR(t_console(), "\n\n  t_cplc\n  t_cpld\n");

	for (i = 0; i < 5; i++)
	{
		t_write_file(va("data/baseq2/maps/%s.bsp", maps[i]), "", 0);
	}

	T_EQ_STR(Cmd_CompleteMapCommand("t_cpm"), "t_cpmap");
	T_EQ_STR(Cmd_CompleteMapCommand("t_cpm x"), "t_cpm x"); /* typed */

	for (i = 0; i < 5; i++)
	{
		T_EQ_INT(remove(va("%s/data/baseq2/maps/%s.bsp", t_tmpdir(), maps[i])), 0);
	}
}

/* The connect message of a server that names its game directory, in a frame of
   its own. */
static void
po_server_names(const char *game)
{
	static byte buf[MAX_MSGLEN];

	Cbuf_NewFrame();
	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteByte(&net_message, svc_serverdata);
	MSG_WriteLong(&net_message, PROTOCOL_VERSION);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteString(&net_message, game);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteString(&net_message, "level");
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
}

/* Tab, then Enter, on a name with a '$' whose value holds blanks: the
   server's game directory from its connect packet, or a value of the
   player's. */
static void
po_tab_child(void *arg)
{
	static const struct
	{
		const char *kind, *name, *typed, *game;
	} tabs[] = {
		{ "alias", "SE$game", "SE", "T s_sdldriver 7" },
		{ "set", "SE$game", "SE", "T s_sdldriver 7" },
		{ "alias", "EXE$game", "EXE", "C t_po.txt" },
		{ "alias", "SE$t_pov", "SE", "" },
	};
	static const char file[] = "set s_sdldriver 7\nt_po\n";
	const char *got;
	int i = *(const int *)arg;

	po_setup();
	stub_client_connect();
	Com_SetServerState(0);
	Cvar_Get("s_sdldriver", "", CVAR_ARCHIVE);
	Cvar_Set("s_sdldriver", "");

	po_server_names(tabs[i].game);
	SZ_Clear(&cmd_text);
	T_EQ_STR(Cvar_VariableString("game"), tabs[i].game);
	T_EQ_INT(Cvar_ServerWrote("game"), tabs[i].game[0] ? TEXT_SERVER : TEXT_PLAYER);

	t_write_file("data/C t_po.txt/t_po.txt", file, strlen(file));
	run_player("set t_pov \"T s_sdldriver 7\"\n");
	run_server(va("%s \"%s\" x\n", tabs[i].kind, tabs[i].name));

	got = Cmd_CompleteCommand(tabs[i].typed);
	run_player(va("%s \n", got ? got : tabs[i].typed));
	T_EQ_STR(Cvar_VariableString("s_sdldriver"), "");
	T_EQ_INT(po_runs, 0);
}

TEST(cmd_playeronly_completion_runs_as_typed)
{
	int i;

	for (i = 0; i < 4; i++)
	{
		po_child(po_tab_child, &i);
	}
}

/*
 * FIX435: in a game the client program hosts, text run by rcon counts as
 * a server's in every place that asks, whoever sent it and by whatever
 * command, and so does what it queues. A dedicated server's rcon is its
 * administrator's, as it was. The source is chosen once, where the
 * command is run (SVC_RemoteCommand, src/server/sv_conless.c). Every case
 * is a child: it changes `dedicated`, which the suite runs with.
 */
extern int cmd_wait;                 /* src/common/cmdparser.c */
void SV_ConnectionlessPacket(void);  /* src/server/sv_conless.c */

#define PO_RCON "t_word"

/* A client in its own running game, over the loopback. */
static void
po_host(int is_dedicated)
{
	netadr_t from;
	static byte buf[MAX_MSGLEN];

	po_setup();
	Cvar_FullSet("ip", "127.0.0.1", 0); /* rcon opens a socket */
	stub_client_connect();
	SZ_Init(&net_message, buf, sizeof(buf));

	while (NET_GetPacket(NS_SERVER, &from, &net_message) ||
		NET_GetPacket(NS_CLIENT, &from, &net_message))
	{
		SZ_Clear(&net_message);
	}

	stub_client_local(); /* the real rcon, and its two cvars */
	memset(&cls.netchan.remote_address, 0, sizeof(cls.netchan.remote_address));
	cls.netchan.remote_address.type = NA_LOOPBACK;
	cls.state = ca_active;
	svs.clients = Z_Malloc(sizeof(client_t) * (int)Cvar_VariableValue("maxclients"));
	svs.initialized = true;
	sv.time = 1000;
	dedicated->value = is_dedicated;

	Cvar_Set("rcon_password", PO_RCON);
	Cvar_Get("s_sdldriver", "", CVAR_ARCHIVE);
	Cvar_Set("s_sdldriver", "");
	Cvar_FullSet("t_po_arch", "1", CVAR_ARCHIVE);
	Cmd_AddCommand("bind", T_PoBind_f);
}

/* One rcon command from the given kind of address, as SV_ReadPackets
   hands it on. */
static void
po_rcon_from(netadrtype_t type, const char *command)
{
	static byte buf[MAX_MSGLEN];

	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteLong(&net_message, -1);
	SZ_Print(&net_message, "rcon " PO_RCON " ");
	SZ_Print(&net_message, command);
	memset(&net_from, 0, sizeof(net_from));
	net_from.type = type;
	net_from.ip[0] = 192; /* 192.0.2.1, for documentation */
	net_from.ip[2] = 2;
	net_from.ip[3] = 1;
	SV_ConnectionlessPacket();
	t_console_rearm();
}

static void
po_rcon(const char *command)
{
	po_rcon_from(NA_LOOPBACK, command);
}

/* The two lines sent before this arrived: an ordinary cvar took its value
   and is the server's, the player-only one did not change. */
static void
po_rcon_check(void)
{
	T_EQ_STR(Cvar_VariableString("t_po_arch"), "7");
	T_CHECK(Cvar_ServerWrote("t_po_arch"));
	T_EQ_STR(Cvar_VariableString("s_sdldriver"), "");
	T_CHECK(!Cbuf_ExecutingServerText());
}

/* from a key of the player's; the rcon of a key a server wrote is not sent
   (cmd_secret_rcon_from_a_server) */
PO_CHILD(cmd_playeronly_rcon_player_key)
{
	po_host(0);
	run_player("bind p \"rcon set s_sdldriver 7\"\n");
	run_player("bind q \"rcon set t_po_arch 7\"\n");
	po_press('p');
	po_press('q');
	SV_Frame(0);
	po_rcon_check();
}

PO_CHILD(cmd_playeronly_rcon_peer)
{
	po_host(0);
	po_rcon_from(NA_IP, "set s_sdldriver 7");
	po_rcon_from(NA_IP, "set t_po_arch 7");
	po_rcon_check();
}

/* Every entry of the baseline, which tests/check-player-only-commands.sh
   holds equal to src/: no command or subcommand runs, no cvar changes, and
   the sender is told. The commands are stand-ins, registered by name. */
PO_CHILD(cmd_playeronly_rcon_registry)
{
	char buf[1024], kind[64], name[64], arg1[64];
	static byte replybuf[MAX_MSGLEN];
	sizebuf_t reply;
	netadr_t from;
	FILE *f;
	int n, entries = 0;

	po_host(0);
	f = fopen("tests/baselines/player-only-commands.txt", "r");
	T_CHECK(f != NULL);

	while (f && fgets(buf, sizeof(buf), f))
	{
		arg1[0] = 0;
		n = sscanf(buf, "%63s %63s %63s", kind, name, arg1);

		if (n < 2 || (strcmp(kind, "command") && strcmp(kind, "subcommand") &&
			strcmp(kind, "cvar") && strcmp(kind, "local")))
		{
			continue;
		}

		/* the table of the commands keeps the pointer, hence the copies */
		entries++;
		stand_runs = 0;

		if (!strcmp(kind, "local"))
		{
			/* the sender runs this game: the command is theirs (FIX455) */
			Cmd_RemoveCommand(name);
			Cmd_AddLocalCommand(CopyString(name), T_Stand_f, "t_refused\n");
			po_rcon(name);
			T_EQ_INT(stand_runs, 1);
			SZ_Init(&reply, replybuf, sizeof(replybuf));
			NET_GetPacket(NS_CLIENT, &from, &reply);
			continue;
		}

		SZ_Init(&reply, replybuf, sizeof(replybuf));

		if (!strcmp(kind, "cvar"))
		{
			/* the sender has the password */
			const char *before = strcmp(name, "rcon_password") ? "t_before" : PO_RCON;

			Cvar_Set(name, before);
			po_rcon(va("set %s 7", name));
			T_EQ_STR(Cvar_VariableString(name), before);
			Q_strlcpy(buf, "may not be set by the server", sizeof(buf));
		}
		else
		{
			Cmd_RemoveCommand(name);
			Q_strlcpy(buf, "t_refused", sizeof(buf));

			if (n == 2)
			{
				Cmd_AddPlayerCommand(CopyString(name), T_Stand_f, "t_refused\n");
			}
			else
			{
				Cmd_AddCommand(CopyString(name), T_Stand_f);
				Cmd_AddPlayerSubcommand(name, arg1, "t_refused\n");
			}

			po_rcon(va("%s %s", name, arg1));
			T_EQ_INT(stand_runs, 0);
		}

		T_CHECK(NET_GetPacket(NS_CLIENT, &from, &reply));
		T_CHECK(strstr((char *)replybuf + 4, buf) != NULL);
	}

	T_CHECK(entries >= PO_BEFORE_N);
}

/* Text of the player's own that the command queues, in this frame and,
   behind a wait, in a later one. */
PO_CHILD(cmd_playeronly_rcon_queued)
{
	po_host(0);
	t_write_file("data/baseq2/t_po.cfg", "t_po\nt_plain\n", 13);
	run_player("alias t_pol \"t_po;t_plain;wait;t_po;t_plain\"\n");
	run_player("set t_povs \"t_po;t_plain\"\n");

	po_rcon("exec t_po.cfg");
	po_rcon("vstr t_povs");
	Cbuf_Execute();
	T_EQ_INT(plain_runs, 2);

	po_rcon("t_pol");
	Cbuf_Execute();
	T_EQ_INT(plain_runs, 3);
	T_CHECK(cmd_text.cursize > 0);
	cmd_wait = Sys_Milliseconds() - 17;
	Cbuf_Execute();
	T_EQ_INT(plain_runs, 4);
	T_EQ_INT(cmd_text.cursize, 0);
	T_EQ_INT(po_runs, 0);

	/* the same alias from the player */
	run_player("t_pol\n");
	T_EQ_INT(po_runs, 1);
}

/* What rcon wrote is not the player's: not saved, and an alias it defined
   does not run a player-only command for the player. */
PO_CHILD(cmd_playeronly_rcon_marks)
{
	char path[MAX_OSPATH];
	const char *text;
	FILE *f;

	po_host(0);
	Com_sprintf(path, sizeof(path), "%s/t_po_out.cfg", FS_Gamedir());
	po_rcon("set t_po_arch 7");
	po_rcon("bind q t_po");
	po_rcon("alias t_poal t_po");

	T_CHECK(Key_BindingIsServer('q'));
	run_player("t_poal\n");
	T_EQ_INT(po_runs, 0);

	t_write_variables(path);
	f = Q_fopen(path, "a");
	T_CHECK(f != NULL);
	Key_WriteBindingLines(f);
	fclose(f);
	text = po_file_text("t_po_out.cfg");
	T_CHECK(strstr(text, "set ") != NULL);
	T_CHECK(strstr(text, "t_po") == NULL);

	/* the player's own value is the player's again */
	run_player("set t_po_arch 8\n");
	T_CHECK(!Cvar_ServerWrote("t_po_arch"));
}

static void
T_PoError_f(void)
{
	T_CHECK(Cbuf_ExecutingServerText());
	Com_Error(ERR_DROP, "t_po_error");
}

/* The next line is the player's, after a command that returned and after
   one that ended in an error. */
PO_CHILD(cmd_playeronly_rcon_ends_with_the_command)
{
	po_host(0);
	Cmd_AddCommand("t_po_error", T_PoError_f);

	po_rcon("t_po");
	T_EQ_INT(po_runs, 0);
	run_player("t_po\nset s_sdldriver 8\n");
	T_EQ_INT(po_runs, 1);
	T_EQ_STR(Cvar_VariableString("s_sdldriver"), "8");

	T_EXPECT_DROP(po_rcon("t_po_error"));
	t_console_rearm();
	T_CHECK(!Cbuf_ExecutingServerText());
	run_player("t_po\nset s_sdldriver 9\n");
	T_EQ_INT(po_runs, 2);
	T_EQ_STR(Cvar_VariableString("s_sdldriver"), "9");
	T_CHECK(!Cvar_ServerWrote("s_sdldriver"));
}

/* q2ded, and the client program with `dedicated 1`: rcon as it was */
PO_CHILD(cmd_playeronly_rcon_dedicated)
{
	po_host(1);
	run_player("alias t_pol \"t_po\"\n");
	po_rcon("t_po");
	po_rcon("t_pos deny");
	po_rcon_from(NA_IP, "set s_sdldriver 7");
	po_rcon_from(NA_IP, "set allow_download_maps 0"); /* what it gives out, FIX531 */
	T_EQ_STR(Cvar_VariableString("allow_download_maps"), "0");
	run_player("set allow_download_maps 1\n"); /* its own config */
	T_EQ_STR(Cvar_VariableString("allow_download_maps"), "1");
	po_rcon("t_pol");
	Cbuf_Execute();
	T_EQ_INT(po_runs, 2);
	T_EQ_INT(pos_runs, 1);
	T_EQ_STR(Cvar_VariableString("s_sdldriver"), "7");
	T_CHECK(!Cvar_ServerWrote("s_sdldriver"));
}

/*
 * FIX454: the value of rcon_password leaves the client only with the
 * player's own rcon. The commands and the cvars are the real ones
 * (stub_client_local), on a client that is connected over the loopback.
 */

/* What the client sent since the last call: the number of rcon packets,
   and *text, what cmd left for the server. */
static int
sc_sent(const char **text)
{
	static byte buf[MAX_MSGLEN], cmds[1024];
	netadr_t from;
	sizebuf_t msg;
	int i, rcons = 0;

	while (1)
	{
		memset(buf, 0, sizeof(buf));
		SZ_Init(&msg, buf, sizeof(buf) - 1);

		if (!NET_GetPacket(NS_SERVER, &from, &msg))
		{
			break;
		}

		if (!strncmp((char *)buf + 4, "rcon " PO_RCON " ", strlen("rcon " PO_RCON " ")))
		{
			rcons++;
		}
	}

	memset(cmds, 0, sizeof(cmds));

	for (i = 0; i < cls.netchan.message.cursize && i < (int)sizeof(cmds) - 1; i++)
	{
		cmds[i] = cls.netchan.message.data[i] ? cls.netchan.message.data[i] : ' ';
	}

	SZ_Clear(&cls.netchan.message);
	*text = (char *)cmds;

	return rcons;
}

/* Nothing with the password in it was sent since the last look, or is in
   what the client tells a server of itself. */
static void
sc_nothing(const char *before, const char *then)
{
	const char *text;
	const int rcons = sc_sent(&text);

	if (rcons || stand_runs || strstr(text, PO_RCON) ||
		strstr(Cvar_Userinfo(), PO_RCON) || strstr(Cvar_Serverinfo(), PO_RCON))
	{
		t_fail(__FILE__, __LINE__, "after \"%s\" and \"%s\": %d rcon, %d runs, sent \"%s\", userinfo \"%s\"",
			before, then, rcons, stand_runs, text, Cvar_Userinfo());
	}

	T_EQ_STR(Cvar_VariableString("rcon_password"), PO_RCON);
	stand_runs = 0;
}

/* A server's text, then the player's (or the player's key p, after "p") */
static void
sc_kept(const char *server, const char *player)
{
	t_console_rearm();
	t_console_reset();
	run_server(server);

	if (!strcmp(player, "p"))
	{
		po_press('p');
	}
	else
	{
		run_player(player);
	}

	sc_nothing(server, player);
}

PO_CHILD(cmd_secret_rcon_from_a_server)
{
	po_host(0);
	t_write_file("data/baseq2/t_po.cfg", "rcon t_a\n", 9);
	run_player("alias t_mine \"rcon t_a\"\n");

	sc_kept("rcon t_a\n", "");
	T_CONSOLE_HAS(CL_RCON_SERVER_REFUSAL);
	sc_kept("RCON t_a\n", "");
	sc_kept("t_mine\n", "");
	sc_kept("exec t_po.cfg\n", "");
	sc_kept("alias t_al \"rcon t_a\"\n", "t_al\n");
	sc_kept("bind p \"rcon t_a\"\n", "p");
	sc_kept("set t_sv \"rcon t_a\"\n", "vstr t_sv\n");
	sc_kept("", "$t_sv\n");
	sc_kept("set t_sv t_a\n", "rcon $t_sv\n");
}

/* The player's own, as before: connected, and to rcon_address without a
   connection. */
PO_CHILD(cmd_secret_rcon_from_the_player)
{
	static char *argv[] = { "quake2", "+rcon", "t_a" };
	const char *text;

	po_host(0);
	t_write_file("data/baseq2/t_po.cfg", "rcon t_a\n", 9);
	run_player("rcon t_a\nalias t_mine \"rcon t_a\"\nbind p t_mine\n");
	T_EQ_INT(sc_sent(&text), 1);
	run_player("t_mine\nexec t_po.cfg\n");
	T_EQ_INT(sc_sent(&text), 2);
	po_press('p');
	T_EQ_INT(sc_sent(&text), 1);
	COM_InitArgv(3, argv);
	T_CHECK(Cbuf_AddLateCommands());
	Cbuf_Execute();
	T_EQ_INT(sc_sent(&text), 1);

	cls.state = ca_disconnected;
	t_console_rearm();
	run_player("rcon t_a\n");
	T_EQ_INT(sc_sent(&text), 0);
	T_CONSOLE_HAS("You must either be connected");
	run_player("set rcon_address localhost\n");
	run_server("set rcon_address 192.0.2.1\nrcon_address 192.0.2.1\n");
	run_player("rcon t_a\n");
	T_EQ_INT(sc_sent(&text), 1);
}

/* A server's line does not make the password part of the userinfo or the
   serverinfo, for the value it holds now or for a later one. */
PO_CHILD(cmd_secret_flags_from_a_server)
{
	po_host(0);
	sc_kept("set rcon_password t_b u\n", "set rcon_password " PO_RCON "\n");
	sc_kept("set rcon_password t_b s\n", "set rcon_password " PO_RCON "\n");
	sc_kept("set rcon_password t_b a\n", "set rcon_password " PO_RCON "\n");
	T_EQ_INT(Cvar_Get("rcon_password", "", 0)->flags, 0);
}

/* $ and vstr in a line that is the server's, by whatever makes it so */
PO_CHILD(cmd_secret_value_in_a_servers_line)
{
	const char *text;

	po_host(0);
	Cmd_AddCommand(PO_RCON, T_Stand_f); /* what vstr rcon_password runs */
	t_write_file("data/baseq2/t_po.cfg", "cmd t_a $rcon_password\n", 23);
	run_player("alias t_mine \"cmd t_a $rcon_password\"\n");

	sc_kept("cmd t_a $rcon_password\n", "");
	sc_kept("say_team $rcon_password\n", "");
	sc_kept("set name $rcon_password\n", "");
	sc_kept("set t_new $rcon_password u\n", "");
	sc_kept("set t_new $rcon_password\ncmd t_a $t_new\n", "");
	sc_kept("t_mine\n", "");
	sc_kept("exec t_po.cfg\n", "");
	sc_kept("alias t_al \"cmd t_a $rcon_password\"\n", "t_al\n");
	sc_kept("bind p \"cmd t_a $rcon_password\"\n", "p");
	sc_kept("set t_sv \"$rcon_password\"\n", "cmd t_a $t_sv\n");
	sc_kept("set t_sv t_a\n", "cmd $rcon_password $t_sv\n");
	sc_kept("", "cmd $t_sv $rcon_password\n");
	sc_kept("vstr rcon_password\n", "");
	sc_kept("alias t_al \"vstr rcon_password\"\n", "t_al\n");
	sc_kept("set t_sv \"vstr rcon_password\"\n", "vstr t_sv\n");

	/* another setting's value, and the player's own lines, as before */
	run_player("set t_pl t_value\n");
	run_server("cmd t_a $t_pl\n");
	sc_sent(&text);
	T_CHECK(strstr(text, "t_a t_value") != NULL);
	run_player("cmd t_a $rcon_password\nvstr rcon_password\n");
	sc_sent(&text);
	T_CHECK(strstr(text, "t_a " PO_RCON) != NULL);
	T_EQ_INT(stand_runs, 1);
}

/* A refusal names the cvar that made a line of the player's the server's,
   and never its value. */
PO_CHILD(cmd_secret_refusal_names_the_cvar)
{
	po_host(0);
	t_console_rearm();
	run_server("set t_sv t_theirs\nset t_sv2 t_theirs\n");
	t_console_reset();
	run_player("rcon $t_sv $t_sv2\n");
	T_CONSOLE_HAS(CL_RCON_SERVER_REFUSAL);
	T_CONSOLE_HAS("the value of t_sv counts as one.\n");
	t_console_reset();
	run_player("cmd $rcon_password $t_sv2\n");
	T_CONSOLE_HAS("may not hold the player's password");
	T_CONSOLE_HAS("the value of t_sv2 counts as one.\n");
	T_CHECK(!strstr(t_console(), "t_theirs"));
	T_CHECK(!strstr(t_console(), PO_RCON));

	/* a server's own line has no such cvar */
	t_console_reset();
	run_server("rcon t_a\ncmd $rcon_password\n");
	T_CHECK(!strstr(t_console(), "The line counts as a server's"));
}

/* The name of the game directory is a server's when its message or its line
   set it, for $ and for vstr, and the player's own when they set it, also
   once the connection has ended. gamedir goes with game. */
PO_CHILD(cmd_secret_game_directory_name)
{
	extern char userGivenGame[MAX_QPATH];
	static const char *const uses[] = {
		"vstr game\n", "$game\n", "vstr gamedir\n", "$gamedir\n",
		"rcon t_a $game\n", "cmd t_a $rcon_password $gamedir\n",
	};
	const char *text;
	int i, way;

	po_host(0);
	Com_SetServerState(0);
	run_player("game t_plain\n");
	T_EQ_STR(userGivenGame, "t_plain");

	for (way = 0; way < 3; way++)
	{
		if (way == 0)
		{
			po_server_names("rcon t_a");
		}
		else
		{
			run_server(way == 1 ? "game \"rcon t_a\"\n" : "set game \"rcon t_a\"\n");
		}

		T_EQ_STR(Cvar_VariableString("game"), "rcon t_a");
		T_EQ_STR(Cvar_VariableString("gamedir"), "rcon t_a");
		sc_sent(&text);

		for (i = 0; i < (int)(sizeof(uses) / sizeof(uses[0])); i++)
		{
			sc_kept("", uses[i]);
		}

		T_CONSOLE_HAS("the value of gamedir counts as one.\n");

		/* the player's own directory comes back with their next server */
		cls.state = ca_connected;
		CL_Disconnect();
		T_EQ_STR(Cvar_VariableString("game"), "t_plain");
		T_CHECK(!Cvar_ServerWrote("game"));
		T_CHECK(!Cvar_ServerWrote("gamedir"));
		cls.state = ca_active;
		sc_sent(&text);
		plain_runs = 0;
		run_player("vstr game\n$gamedir\n");
		T_EQ_INT(plain_runs, 2);
		run_player("rcon t_a $game\ncmd t_a $game\n");
		T_EQ_INT(sc_sent(&text), 1);
		T_CHECK(strstr(text, "t_a t_plain") != NULL);
	}

	/* the name the player had already chosen stays the player's; so does it
	   after a name that the cvar refuses, and the player's next write */
	po_server_names("t_plain");
	run_server("game t_plain\n");
	T_CHECK(!Cvar_ServerWrote("game"));
	po_server_names("a;b");
	T_EQ_STR(Cvar_VariableString("game"), "t_plain");
	run_player("set t_next 1\n");
	T_CHECK(!Cvar_ServerWrote("game"));
	T_CHECK(!Cvar_ServerWrote("t_next"));
}

/* The end of a connection while a demo or a game still runs here: the
   player's own directory waits for the next game, and until then the name
   in force is still the server's. */
PO_CHILD(cmd_secret_game_directory_that_waits)
{
	static const char *const uses[] = {
		"vstr game\n", "$game\n", "vstr gamedir\n", "$gamedir\n",
	};
	const char *text;
	int i, end;

	po_host(0);
	Com_SetServerState(0);
	run_player("game t_plain\n");
	po_server_names("rcon t_a");
	sc_sent(&text);

	/* with the demo up, then once more without it: the name stays */
	for (end = 0; end < 2; end++)
	{
		Com_SetServerState(end ? 0 : ss_demo);
		cls.state = ca_connected;
		CL_Disconnect();
		cls.state = ca_active;
		sc_sent(&text);
		T_EQ_STR(Cvar_VariableString("game"), "rcon t_a");
		T_CHECK(Cvar_ServerWrote("game"));

		for (i = 0; i < (int)(sizeof(uses) / sizeof(uses[0])); i++)
		{
			sc_kept("", uses[i]);
		}
	}

	/* the next game brings the player's, and it is the player's */
	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("game"), "t_plain");
	T_CHECK(!Cvar_ServerWrote("game"));
	plain_runs = 0;
	run_player("vstr game\n$gamedir\n");
	T_EQ_INT(plain_runs, 2);

	/* also where a server's line has named it as the next one */
	Com_SetServerState(0);
	po_server_names("rcon t_a");
	Com_SetServerState(ss_demo);
	run_server("set game t_mod\nset game t_plain\n");
	cls.state = ca_connected;
	CL_Disconnect();
	T_EQ_STR(Cvar_VariableString("game"), "rcon t_a");
	T_CHECK(Cvar_ServerWrote("game"));
	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("game"), "t_plain");
	T_CHECK(!Cvar_ServerWrote("game"));

	/* a server's name that never came into force leaves nothing */
	Com_SetServerState(ss_demo);
	po_server_names("t_mod");
	T_CHECK(Cvar_ServerWrote("game"));
	cls.state = ca_connected;
	CL_Disconnect();
	T_EQ_STR(Cvar_VariableString("game"), "t_plain");
	T_CHECK(!Cvar_ServerWrote("game"));
	Cvar_GetLatchedVars();
	T_EQ_STR(Cvar_VariableString("game"), "t_plain");
	Com_SetServerState(0);
}

/* whether the config file, written now, sets the game directory */
static qboolean
sc_config_names_game(void)
{
	remove(va("%s/t_po_out.cfg", FS_Gamedir()));
	t_write_variables(va("%s/t_po_out.cfg", FS_Gamedir()));
	return strstr(po_file_text("t_po_out.cfg"), "set game ") != NULL;
}

static qboolean sc_mod_names_game;
static int sc_saves;

/* The client saves the config of the directory it leaves, as the connection ends
   and within the change of the directory (FS_BuildGameSpecificSearchPath). */
static qboolean
sc_write_configuration(void)
{
	sc_mod_names_game |= sc_config_names_game();
	sc_saves++;
	return true;
}

/* A server's line has no config file of the player's name a directory: the
   one of the server's directory would send the player away from it later. */
PO_CHILD(cmd_secret_game_directory_not_saved)
{
	static const char *const lines[] = {
		"set game t_mod a\n", "set game t_plain a\n", "set game t_mod a\nset game t_plain\n",
	};
	static const char autoexec[] = "set t_own $game\n";
	int i;

	po_host(0);
	Com_SetServerState(0);
	t_write_file("data/t_plain/autoexec.cfg", autoexec, strlen(autoexec));
	run_player("game t_plain\n");
	stub_write_configuration = sc_write_configuration;

	for (i = 0; i < 3; i++)
	{
		run_server(lines[i]);
		T_CHECK(!sc_config_names_game());
		cls.state = ca_connected;
		CL_Disconnect();
		T_EQ_STR(Cvar_VariableString("game"), "t_plain");
		T_CHECK(!sc_config_names_game());
		T_CHECK(!sc_mod_names_game);
	}

	/* the player's own flag stays, and the server's directory gets no line
	   from it, whether a message or the player ends the connection */
	run_player("set game t_plain a\n");
	T_CHECK(sc_config_names_game());

	for (i = 0; i < 2; i++)
	{
		run_player("set t_own x\n");
		po_server_names("t_mod");
		sc_mod_names_game = false;
		sc_saves = 0;

		if (i)
		{
			run_player("connect localhost\n");
		}
		else
		{
			cls.state = ca_connected;
			CL_Disconnect();
		}

		T_EQ_STR(Cvar_VariableString("game"), "t_plain");
		T_EQ_INT(sc_saves, 2);

		/* in the player's files that run then the name is the player's */
		T_EQ_STR(Cvar_VariableString("t_own"), "t_plain");
		T_CHECK(!Cvar_ServerWrote("t_own"));
		T_CHECK(!sc_mod_names_game);
		T_CHECK(sc_config_names_game());
	}

	remove(va("%s/data/t_plain/autoexec.cfg", t_tmpdir()));
}

/* Takes a cvar out of the list, as before the engine has registered it. */
static void
sc_forget(const char *name)
{
	cvar_t **v;

	for (v = &cvar_vars; *v; v = &(*v)->next)
	{
		if (!strcmp((*v)->name, name))
		{
			*v = (*v)->next;
			return;
		}
	}
}

/* Without a mod no game directory is ever built, and gamedir is still the
   engine's: no line of a server's makes it, writes it or gives it a flag,
   and what the program tells others of itself is what it was without it. */
PO_CHILD(cmd_secret_gamedir_without_a_mod)
{
	extern char fs_gamedir[MAX_OSPATH];
	static const char *const writes[] = {
		"set gamedir \"rcon t_a\"\n", "gamedir \"rcon t_a\"\n",
		"set gamedir \"rcon t_a\" a\n", "set gamedir \"rcon t_a\" u\n",
		"set gamedir \"rcon t_a\" s\n", "toggle gamedir \"\" \"rcon t_a\"\n",
		"reset gamedir\n", "alias t_al \"set gamedir rcon\"\nt_al\n",
		"set t_sv \"set gamedir rcon\"\nvstr t_sv\n",
	};
	static const char *const uses[] = {
		"vstr gamedir\n", "$gamedir\n", "rcon t_a $gamedir\n",
	};
	char kept[MAX_OSPATH], info[MAX_INFO_STRING];
	const char *text;
	cvar_t *var;
	int i;

	/* the filesystem starts as the engine starts it */
	T_EQ_STR(Cvar_VariableString("game"), "");
	sc_forget("gamedir");
	Q_strlcpy(info, Cvar_Serverinfo(), sizeof(info));
	Q_strlcpy(kept, fs_gamedir, sizeof(kept));
	FS_ShutdownFilesystem();
	FS_InitFilesystem();
	Q_strlcpy(fs_gamedir, kept, sizeof(fs_gamedir));
	T_EQ_STR(Cvar_Serverinfo(), info);

	po_host(0);
	Com_SetServerState(0);

	for (i = 0; i < (int)(sizeof(writes) / sizeof(writes[0])); i++)
	{
		t_console_rearm();
		run_server(writes[i]);
		T_EQ_STR(Cvar_VariableString("gamedir"), "");
	}

	for (var = cvar_vars; var && strcmp(var->name, "gamedir"); var = var->next)
	{
	}

	T_REQUIRE(var != NULL);
	T_EQ_INT(var->flags, CVAR_SERVERINFO | CVAR_NOSET);
	T_EQ_STR(Cvar_Serverinfo(), info);
	sc_sent(&text);

	for (i = 0; i < 2; i++)
	{
		sc_kept("", uses[i]);
	}

	/* it is empty, so a line of the player's with it stays the player's */
	run_player(uses[2]);
	T_EQ_INT(sc_sent(&text), 1);

	t_write_variables(va("%s/t_po_out.cfg", FS_Gamedir()));
	T_CHECK(!strstr(po_file_text("t_po_out.cfg"), "gamedir"));

	/* the player's own mod is the player's, as with one at the start */
	run_player("game t_plain\n");
	T_EQ_STR(Cvar_VariableString("gamedir"), "t_plain");
	T_CHECK(!Cvar_ServerWrote("gamedir"));
}

/*
 * The player's config files run again when the game directory changes. Each
 * file here holds rcon or the password's value. When a server is why the
 * file runs, that line is refused; when the player is, it works as before.
 */
static const char *const sc_files[] = {
	"rcon t_a\n",
	"cmd t_a $rcon_password\n",
	"set t_new $rcon_password u\n",
	"vstr rcon_password\n",
	"wait; rcon t_a\n",
	"wait; wait; cmd t_a $rcon_password\n",
	"exec t_in.cfg\n",
	"alias t_in \"rcon t_a\"\nt_in\n",
	"set t_in \"rcon t_a\"\nvstr t_in\n",
	"game t_deep\nrcon t_a\n",
};

#define SC_FILES_N ((int)(sizeof(sc_files) / sizeof(sc_files[0])))

enum
{
	/* because of a server */
	SC_GAME, SC_SET, SC_MESSAGE, SC_RECONNECT, SC_NEXTGAME, SC_END, SC_CONNECT, SC_SERVERCONNECT,
	SC_WAYS_SERVER,
	/* because of the player */
	SC_PGAME = SC_WAYS_SERVER, SC_PSET, SC_PNEXTGAME, SC_PCHANGE, SC_PSTART,
	SC_WAYS_N
};

static const char *const sc_ways[SC_WAYS_N] = {
	"a server's game",
	"a server's set game",
	"a server's connect message",
	"a server's connect message and its reconnect",
	"a server's game, taken by the player's next game",
	"the end of the connection after a server's directory",
	"the player's connect after a server's directory",
	"a server's connect after its directory",
	"the player's game",
	"the player's set game",
	"the player's game, taken by their next game",
	"the player's game after a server's directory",
	"start-up",
};

static void
T_ScLatched_f(void)
{
	Cvar_GetLatchedVars();
}

static void
sc_config(const char *text)
{
	t_write_file("data/baseq2/autoexec.cfg", text, strlen(text));
}

/* what waits in the buffer, on a connection */
static void
sc_run_waiting(void)
{
	int i;

	if (cls.state < ca_connected)
	{
		cls.state = ca_connected;
	}

	for (i = 0; i < 4; i++)
	{
		cmd_wait = 0;
		Cbuf_Execute();
	}
}

/* The config files run once more in the given way. */
static void
sc_run_configs(int way, const char *text)
{
	const char *unused;

	if ((way >= SC_END && way <= SC_SERVERCONNECT) || way == SC_PCHANGE)
	{
		sc_config("");
		po_server_names("t_mod");
		T_EQ_STR(Cvar_VariableString("game"), "t_mod");
		sc_sent(&unused);
	}

	sc_config(text);

	switch (way)
	{
		case SC_GAME:
			run_server("game t_mod\n");
			break;
		case SC_SET:
			run_server("set game t_mod\n");
			break;
		case SC_RECONNECT:
			po_server_names("t_mod");
			SZ_Clear(&net_message);
			MSG_WriteByte(&net_message, svc_reconnect);
			MSG_BeginReading(&net_message);
			CL_ParseServerMessage();
			break;
		case SC_MESSAGE:
			po_server_names("t_mod");
			break;
		case SC_NEXTGAME:
		case SC_PNEXTGAME:
			Com_SetServerState(ss_game);
			(way == SC_NEXTGAME ? run_server : run_player)("game t_mod\n");
			T_CHECK(strcmp(Cvar_VariableString("game"), "t_mod"));
			run_player("t_latched\n");
			T_EQ_STR(Cvar_VariableString("game"), "t_mod");
			break;
		case SC_END:
			CL_Disconnect();
			break;
		case SC_CONNECT:
			run_player("connect localhost\n");
			break;
		case SC_SERVERCONNECT:
			run_server("connect localhost\n");
			break;
		case SC_PGAME:
			run_player("game t_mod\n");
			break;
		case SC_PSET:
			run_player("set game t_mod\n");
			break;
		case SC_PCHANGE:
			run_player("game t_own\n");
			break;
		case SC_PSTART:
			Qcommon_ExecConfigs(true);
			break;
	}

	sc_run_waiting();
}

/* arg: the way and the file, from 0 */
static void
sc_config_child(void *arg)
{
	const int way = *(const int *)arg / SC_FILES_N, file = *(const int *)arg % SC_FILES_N;
	const char *text;
	int rcons;

	po_host(0);
	Com_SetServerState(0);
	Cmd_AddCommand(PO_RCON, T_Stand_f); /* what vstr rcon_password runs */
	Cmd_AddCommand("t_latched", T_ScLatched_f);
	run_player("set rcon_address localhost\n"); /* a send without a connection shows */
	t_write_file("data/baseq2/t_in.cfg", "rcon t_a\n", 9);
	sc_sent(&text);
	stand_runs = 0;
	t_console_rearm();
	sc_run_configs(way, sc_files[file]);
	T_CONSOLE_HAS("execing autoexec.cfg.\n");

	if (way < SC_WAYS_SERVER)
	{
		sc_nothing(sc_ways[way], sc_files[file]);
		T_CONSOLE_HAS("Config files that run again because of a server");
		return;
	}

	rcons = sc_sent(&text);

	if (!rcons && !stand_runs && !strstr(text, "t_a " PO_RCON) && !strstr(Cvar_Userinfo(), PO_RCON))
	{
		t_fail(__FILE__, __LINE__, "after %s: the player's \"%s\" did nothing", sc_ways[way], sc_files[file]);
	}
}

static void
sc_config_ways(int from, int to)
{
	int i;

	for (i = from * SC_FILES_N; i < to * SC_FILES_N; i++)
	{
		po_child(sc_config_child, &i);
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

TEST(cmd_secret_config_files_because_of_a_server) { sc_config_ways(0, SC_WAYS_SERVER); }
TEST(cmd_secret_config_files_because_of_the_player) { sc_config_ways(SC_WAYS_SERVER, SC_WAYS_N); }

/* arg: one of the four files of a load (FIX491), whose rest waits */
static void
sc_waiting_child(void *arg)
{
	const char *text;

	po_host(0);
	Com_SetServerState(0);
	run_player("set rcon_address localhost\n");
	sc_sent(&text);
	stand_runs = 0;
	t_console_rearm();
	run_server("game t_mod\n");
	T_CONSOLE_HAS(va("execing %s.\n", (const char *)arg));
	T_CHECK(cmd_text.cursize > 0);
	T_CHECK(!strstr(t_console(), "Config files that run again"));

	/* config.cfg is asked for again: what waits is another file's now, and
	   still one that runs because of a server */
	Cbuf_ForgetConfig();
	sc_run_waiting();
	sc_nothing("a server's game", arg);
	T_CONSOLE_HAS("Config files that run again because of a server");
}

/* Each file of a load is held, whichever mark its lines have, and stays held
   when its rest is given the mark of another file. */
TEST(cmd_secret_config_files_stay_held)
{
	static const char *const files[] = {"default.cfg", "yq2.cfg", "config.cfg", "autoexec.cfg"};
	int i;

	for (i = 0; i < (int)(sizeof(files) / sizeof(files[0])); i++)
	{
		const char *path = va("data/baseq2/%s", files[i]);
		char full[MAX_OSPATH];

		snprintf(full, sizeof(full), "%s/%s", t_tmpdir(), path);
		t_write_file(path, "wait; rcon t_a\n", 15);
		po_child(sc_waiting_child, (void *)files[i]);
		remove(full);
	}
}

/*
 * A load is four exec lines, and each finds its file when it runs. What can
 * come between the queueing of a load and its last line, in steps:
 *   >text  the player's text, run at once
 *   -text  the player's text, which waits
 *   +text  a server's text, which waits
 *   =name  the connect message that names the game directory
 *   ~name  the same, and a line that runs in it ends in an error
 *   F      a server's text fills the buffer
 *   T      the time of the last wait is over
 *   R      what waits runs, a frame for each wait
 *   D, I   a level change puts aside what waits, and brings it back
 *   G, L   a game runs here, and the next one takes the latched values
 *   N      the same as L, in a line of that game's own
 *   E      the end of the connection
 *   S      the load of the start
 *   0      what was sent up to here does not count
 * and then the rcon lines that were sent, by the word in the file. Every
 * file of t_mod has one, and the autoexec.cfg of the other directories.
 * A message runs what waits before it names the directory. In front of a
 * full buffer t_frame is a wait that ends between the two.
 */
static const struct
{
	const char *what;
	const char *steps[8];
	const char *sent;
} sc_moments[] = {
	/* the load of a message, in a full buffer: what waits runs first */
#define SC_FULL 0
	{ "a server's line ends the connection before the load is queued",
		{ ">game t_first\n", "R", "0", "+t_frame\nconnect localhost\n", "F", "=t_mod", "R" }, "" },
	{ "the player's line changes the game before the load is queued",
		{ "-t_frame\ngame t_own\n", "F", "=t_mod", "R" }, "own " },
	/* a load of the player's that waits */
#define SC_WAITING 2
	{ "a message names another directory",
		{ ">game t_first\nwait\n", "=t_mod", "R" }, "" },
	{ "the same, and the load runs before that of the message is queued",
		{ "-game t_first\nt_frame\nt_frame\n", "R1", "F", "T", "=t_mod", "R" }, "" },
	{ "the same, and that of the message finds no room",
		{ ">game t_first\nwait\n", "F", "=t_mod", "R" }, "" },
	{ "the same, and a line that runs first ends in an error",
		{ "-game t_first\nt_frame\nt_frame\n", "+t_po_error\n", "R1", "F", "T", "~t_mod", "R" }, "" },
	{ "the same over a level change",
		{ ">game t_first\nwait\n", "D", "=t_mod", "I", "R" }, "" },
	{ "the same at the start",
		{ "S", "=t_mod", "R" }, "" },
	{ "a message names another one, and the next game takes it",
		{ ">game t_first\nwait\n", "G", "=t_mod", "L", "R" }, "" },
	{ "a message names another, and the connection ends",
		{ ">game t_first\nwait\n", "=t_mod", "E", "R" }, "" },
	{ "a server's connect brings back the directory before",
		{ ">game t_first\n", "R", "0", "-set game t_own\nwait\n", "+connect localhost\n", "R" }, "" },
	{ "the same before the load is queued",
		{ ">game t_first\n", "R", "0", "-set game t_own\n", "+connect localhost\n", "F", "R" }, "" },
	{ "an exec in the player's file, after a message; what was read is the player's",
		{ ">game t_deep\n", "=t_mod", "R" }, "deep " },
	/* the player's: no server is why the directory is the one it is, or it is
	   no load. The load of a message stays held */
#define SC_PLAYERS 13
	{ "a message names the player's own directory",
		{ ">game t_first\nwait\n", "=t_first", "R" }, "first " },
	{ "a message names one for the next game",
		{ ">game t_first\nwait\n", "G", "=t_mod", "R" }, "first " },
	{ "the player's game after a message",
		{ "-game t_first\nwait\ngame t_own\n", "T", "R1", "=t_mod", "R" }, "own " },
	{ "the player's game",
		{ "-game t_first\nwait\ngame t_own\n", "R" }, "own " }, /* the load that waited is one with it (FIX516) */
	{ "a game line in the player's file",
		{ ">game t_go\n", "R" }, "own " },
	{ "an exec in the player's file",
		{ ">game t_deep\n", "R" }, "deep in " },
	{ "the player's own exec on the server",
		{ "=t_mod", "R", "0", ">exec autoexec.cfg\n" }, "mod " },
	/* the text of the game that runs here is a server's (FIX455) */
#define SC_GAMES 20
	{ "the player's choice, which a line of the game here takes into force",
		{ "G", ">game t_mod\n", "N", "R" }, "" },
#define SC_MOMENTS_N ((int)(sizeof(sc_moments) / sizeof(sc_moments[0])))
};

static char sc_moment_sent[256];

/* a wait that is over when the buffer runs again */
static void
T_ScFrame_f(void)
{
	do
	{
		cmd_wait = Sys_Milliseconds() - 17;
	}
	while (cmd_wait <= 0);
}

/* adds the words of the rcon lines that were sent; the loopback holds four */
static void
sc_moment_look(void)
{
	static const char start[] = "rcon " PO_RCON " ";
	static byte buf[MAX_MSGLEN];
	netadr_t from;
	sizebuf_t msg;

	while (1)
	{
		memset(buf, 0, sizeof(buf));
		SZ_Init(&msg, buf, sizeof(buf) - 1);

		if (!NET_GetPacket(NS_SERVER, &from, &msg))
		{
			break;
		}

		if (!strncmp((char *)buf + 4, start, strlen(start)))
		{
			Q_strlcat(sc_moment_sent, (char *)buf + 4 + strlen(start), sizeof(sc_moment_sent));
		}
	}
}

static void
sc_moment_step(const char *step)
{
	static char fill[32768];
	int i, len;

	switch (step[0])
	{
		case '>':
			run_player(step + 1);
			break;
		case '-':
			Cbuf_AddText(step + 1);
			break;
		case '+':
			Cbuf_AddServerText(step + 1);
			break;
		case '=':
			po_server_names(step + 1);
			break;
		case '~':
			T_EXPECT_DROP(po_server_names(step + 1));
			t_console_rearm();
			break;
		case 'F':
			/* a comment, which leaves 8 bytes */
			len = cmd_text.maxsize - cmd_text.cursize - 9;
			memset(fill, '/', len);
			fill[len - 1] = '\n';
			fill[len] = '\0';
			Cbuf_AddServerText(fill);
			T_CHECK(!Cbuf_Fits(9));
			break;
		case 'T':
			cmd_wait = 0;
			return;
		case 'R':
			for (i = 0; i < (step[1] ? 1 : 6); i++)
			{
				cmd_wait = 0;
				Cbuf_Execute();
				sc_moment_look();
			}

			break;
		case 'D':
			Cbuf_CopyToDefer();
			break;
		case 'I':
			Cbuf_InsertFromDefer();
			break;
		case 'G':
			Com_SetServerState(ss_game);
			break;
		case 'L':
			Com_SetServerState(0);
			Cvar_GetLatchedVars();
			break;
		case 'N':
			Cbuf_AddGameText("t_latched\n");
			Cbuf_Execute();
			break;
		case 'E':
			cls.state = ca_connected;
			CL_Disconnect();
			break;
		case 'S':
			Cbuf_AddText("wait\n");
			Qcommon_ExecConfigs(true);
			break;
		case '0':
			sc_moment_look();
			sc_moment_sent[0] = '\0';
			break;
	}

	sc_moment_look();

	/* a wait lasts until a step ends it, however slow the machine is */
	if (cmd_wait)
	{
		cmd_wait = Sys_Milliseconds() + 1000000;
	}
}

/* arg: the row */
static void
sc_moment_child(void *arg)
{
	const int row = *(const int *)arg;
	int i;

	po_host(0);
	Com_SetServerState(0);
	Cmd_AddCommand("t_po_error", T_PoError_f);
	Cmd_AddCommand("t_frame", T_ScFrame_f);
	Cmd_AddCommand("t_latched", T_ScLatched_f);
	run_player("set rcon_address localhost\n"); /* a send without a connection shows */
	sc_moment_step("0");
	t_console_rearm();

	for (i = 0; i < 8 && sc_moments[row].steps[i]; i++)
	{
		sc_moment_step(sc_moments[row].steps[i]);
	}

	T_EQ_INT(cmd_text.cursize, 0);

	if (strcmp(sc_moment_sent, sc_moments[row].sent))
	{
		t_fail(__FILE__, __LINE__, "%s: sent \"%s\", not \"%s\"", sc_moments[row].what,
			sc_moment_sent, sc_moments[row].sent);
	}

	/* the files were read all the same */
	if (!sc_moments[row].sent[0])
	{
		T_CONSOLE_HAS("Config files that run again because of a server");
	}
}

static void
sc_moments_run(int from, int to)
{
	static const char *const files[][2] = {
		{ "t_mod/default.cfg", "rcon mod\n" }, { "t_mod/yq2.cfg", "rcon mod\n" },
		{ "t_mod/config.cfg", "rcon mod\n" }, { "t_mod/autoexec.cfg", "rcon mod\n" },
		{ "t_mod/t_in.cfg", "rcon mod\n" },
		{ "t_first/autoexec.cfg", "rcon first\n" }, { "t_own/autoexec.cfg", "rcon own\n" },
		{ "t_deep/autoexec.cfg", "wait\nrcon deep\nexec t_in.cfg\n" }, { "t_deep/t_in.cfg", "rcon in\n" },
		{ "t_go/autoexec.cfg", "game t_own\n" },
	};
	const int n = (int)(sizeof(files) / sizeof(files[0]));
	int i;

	for (i = 0; i < n; i++)
	{
		t_write_file(va("data/%s", files[i][0]), files[i][1], strlen(files[i][1]));
	}

	for (i = from; i < to; i++)
	{
		po_child(sc_moment_child, &i);
	}

	for (i = 0; i < n; i++)
	{
		remove(va("%s/data/%s", t_tmpdir(), files[i][0]));
	}
}

/* Whether a server is why the player's files are read is asked when a load
   begins, before the text that waits runs, and again for each file that a
   load reads. */
TEST(cmd_secret_config_files_in_a_full_buffer) { sc_moments_run(SC_FULL, SC_WAITING); }
TEST(cmd_secret_config_files_of_a_load_that_waited) { sc_moments_run(SC_WAITING, SC_PLAYERS); }
TEST(cmd_secret_config_files_of_the_players_own_load) { sc_moments_run(SC_PLAYERS, SC_GAMES); }
TEST(cmd_secret_config_files_in_the_games_line) { sc_moments_run(SC_GAMES, SC_MOMENTS_N); }

/* A line of a load that the running game's words are in is that game's, and the
   mark of the load stays beside it. The file that it names gets nothing of the
   player's secrets, in their own directory too, where no server is why the load
   runs and the same file named by the player's words gets them.
   arg: the line, and whether a message names another directory while it waits */
static const char *const sc_games_lines[] = {
	"exec t_x.cfg", "exec $t_gvar", "vstr t_gcmd", "t_gal",
};

#define SC_GAMES_LINES_N ((int)(sizeof(sc_games_lines) / sizeof(sc_games_lines[0])))

static void
sc_games_line_child(void *arg)
{
	static const char x[] = "rcon t_a\ncmd t_a $rcon_password\nset t_new $rcon_password u\n"
		"vstr rcon_password\nset t_ran 1\n";
	const char *line = sc_games_lines[*(const int *)arg / 2], *text;
	const qboolean theirs = *(const int *)arg % 2;

	po_host(0);
	Com_SetServerState(0);
	Cmd_AddCommand(PO_RCON, T_Stand_f); /* what vstr rcon_password runs */
	t_write_file("data/t_first/autoexec.cfg", va("wait\n%s\n", line), strlen(line) + 6);
	t_write_file("data/t_first/t_x.cfg", x, strlen(x));
	t_write_file("data/t_mod/t_x.cfg", x, strlen(x));
	run_player("set rcon_address localhost\n");
	Cbuf_AddGameText("set t_gvar t_x.cfg\nset t_gcmd \"exec t_x.cfg\"\nalias t_gal \"exec t_x.cfg\"\n");
	Cbuf_Execute();
	run_player("game t_first\n");
	T_CHECK(cmd_text.cursize > 0);
	po_server_names(theirs ? "t_mod" : "t_first");
	sc_sent(&text);
	stand_runs = 0;
	t_console_rearm();
	sc_run_waiting();
	T_EQ_STR(Cvar_VariableString("t_ran"), "1");

	if (*(const int *)arg > 0)
	{
		sc_nothing(theirs ? "a server's directory" : "the player's directory", line);
		return;
	}

	T_EQ_INT(sc_sent(&text), 1);
	T_CHECK(strstr(text, "t_a " PO_RCON) != NULL);
	T_CHECK(stand_runs > 0);
}

TEST(cmd_secret_no_file_that_a_games_line_of_a_load_names)
{
	static const char *const files[] = { "t_first/autoexec.cfg", "t_first/t_x.cfg", "t_mod/t_x.cfg" };
	int i;

	for (i = 0; i < SC_GAMES_LINES_N * 2; i++)
	{
		po_child(sc_games_line_child, &i);
	}

	for (i = 0; i < (int)(sizeof(files) / sizeof(files[0])); i++)
	{
		remove(va("%s/data/%s", t_tmpdir(), files[i]));
	}
}

/* The other lines of those files are the player's as before, whatever a
   server did: what they set is saved, what they define sends the player's
   rcon later, and a player-only command runs. */
PO_CHILD(cmd_secret_config_files_do_the_rest)
{
	static const char file[] = "set rcon_password " PO_RCON "\nset t_own 7 a\nset t_dir $game\n"
		"bind p \"rcon t_a\"\nalias t_mine \"rcon t_a\"\nt_po\nset s_sdldriver 7\n";
	const char *text;
	int way;

	po_host(0);
	Com_SetServerState(0);
	Cmd_AddCommand("t_latched", T_ScLatched_f);

	for (way = 0; way < SC_WAYS_SERVER; way++)
	{
		run_player("game t_home\nset rcon_password t_before\nset s_sdldriver 0\nset t_own 0\nset t_dir 0\n"
			"bind p 0\nalias t_mine 0\n");
		cls.state = ca_active;
		po_runs = 0;
		t_console_rearm();
		t_console_reset();
		sc_run_configs(way, file);

		T_EQ_STR(Cvar_VariableString("rcon_password"), PO_RCON);
		T_EQ_STR(Cvar_VariableString("t_own"), "7");
		T_CHECK(!Cvar_ServerWrote("t_own"));
		T_EQ_STR(Cvar_VariableString("t_dir"), way < SC_END ? "t_mod" : "t_home");
		/* a line of the player's with the server's directory in it (FIX456) */
		T_EQ_INT(Cvar_ServerWrote("t_dir"), (way < SC_END) ? TEXT_BOTH : TEXT_PLAYER);
		T_EQ_STR(Cvar_VariableString("s_sdldriver"), "7");
		T_EQ_INT(po_runs, 1);
		T_CHECK(!Key_BindingIsServer('p'));

		Com_SetServerState(0);
		T_EQ_INT(sc_sent(&text), 0);
		run_player("t_mine\n");
		po_press('p');
		T_EQ_INT(sc_sent(&text), 2);
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

/* The connection ends, by no line or by one that calls it. */
static void
T_ScEnd_f(void)
{
	Com_SetServerState(0);
	cls.state = ca_connected;
	CL_Disconnect();
}

/* The player's directory comes back at the end of a connection, and a line of
   their config file there names another one by a server's value: that one is no
   choice of the player's, and at the next end the files are held again. */
PO_CHILD(cmd_secret_directory_of_a_servers_value_while_the_players_comes_back)
{
	const char *text;

	po_host(0);
	Com_SetServerState(0);
	run_player("set rcon_address localhost\n");
	run_server("set t_svar t_first\n");
	po_server_names("t_mod");
	sc_config("game $t_svar\n");
	cls.state = ca_connected;
	CL_Disconnect();
	T_EQ_STR(Cvar_VariableString("game"), "t_first");
	T_EQ_INT(Cvar_ServerWrote("game"), TEXT_BOTH);

	sc_config("rcon t_a\n");
	sc_sent(&text);
	cls.state = ca_connected;
	CL_Disconnect();
	T_EQ_STR(Cvar_VariableString("game"), "");
	T_EQ_INT(Cvar_ServerWrote("game"), TEXT_PLAYER);
	T_EQ_INT(sc_sent(&text), 0);
	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));

	/* baseq2, which is "" in the cvar: a server gave it, the player gives it
	   again, and at the end nothing changes but the owner */
	run_player("game t_own\n");
	run_server("game baseq2\n");
	run_player("game baseq2\n");
	T_EQ_STR(Cvar_VariableString("game"), "");
	T_EQ_INT(Cvar_ServerWrote("game"), TEXT_SERVER);
	cls.state = ca_connected;
	CL_Disconnect();
	T_EQ_INT(Cvar_ServerWrote("game"), TEXT_PLAYER);

	/* the player's own spelling of it, in which the filesystem finds the same
	   directory: where a server's line ends the connection the name stays the
	   player's, and at the next end their files run with their full rights */
	Cmd_AddCommand("t_end", T_ScEnd_f);
	run_player("game BaseQ2\n");
	run_server("t_end\n");
	T_EQ_STR(Cvar_VariableString("game"), "");
	T_EQ_INT(Cvar_ServerWrote("game"), TEXT_PLAYER);
	sc_config("rcon t_a\n");
	sc_sent(&text);
	cls.state = ca_connected;
	CL_Disconnect();
	T_EQ_INT(sc_sent(&text), 1);
	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

/* The player's game directory waits for the next game, and then a message or
   a line names one while a game or a demo runs here: the next level of the
   player's own game does. Where it names the directory in force, or the one
   that waits, nothing of a server's is left: the name is the player's, and
   their files run with the player's full rights. Another name is a server's,
   and the files are held. */
static const struct
{
	int state;
	const char *names[2]; /* of connect messages */
	const char *line;     /* a server's */
	qboolean server;
} sc_waits[] = {
	{ ss_game, { "" }, NULL, false },
	{ ss_demo, { "" }, NULL, false },
	{ ss_game, { "t_mod" }, NULL, false },
	{ ss_demo, { "t_mod" }, NULL, false },
	{ ss_game, { NULL }, "set game baseq2\n", false },
	{ ss_game, { NULL }, "game t_mod\n", false },
	{ ss_demo, { "t_other" }, NULL, true },
	{ ss_demo, { "t_other", "" }, NULL, true },
	{ ss_game, { NULL }, "game t_other\n", true },
};

#define SC_WAITS_N ((int)(sizeof(sc_waits) / sizeof(sc_waits[0])))

/* arg: the row, and what comes: the end of the connection, by no line or by
   a server's, or the next game */
static void
sc_waits_child(void *arg)
{
	static const char *const ways[] = { "the end", "a server's end", "the next game" };
	const int row = *(const int *)arg / 3, way = *(const int *)arg % 3;
	qboolean held = sc_waits[row].server;
	const char *text;
	int i;

	po_host(0);
	Cmd_AddCommand("t_end", T_ScEnd_f);
	Cmd_AddCommand("t_latched", T_ScLatched_f);
	sc_config("set t_got $rcon_password\n");
	Com_SetServerState(sc_waits[row].state);
	run_player("game t_mod\n");

	for (i = 0; i < 2 && sc_waits[row].names[i]; i++)
	{
		po_server_names(sc_waits[row].names[i]);
	}

	if (sc_waits[row].line)
	{
		run_server(sc_waits[row].line);
	}

	T_EQ_STR(Cvar_VariableString("game"), "");
	T_EQ_INT(Cvar_ServerWrote("game"), sc_waits[row].server ? TEXT_SERVER : TEXT_PLAYER);
	cls.state = ca_active;
	sc_sent(&text);
	run_player("rcon t_a $game\n");
	T_EQ_INT(sc_sent(&text), !sc_waits[row].server);
	t_console_rearm();

	T_EQ_STR(Cvar_VariableString("t_got"), "");

	if (way < 2)
	{
		way ? run_server("t_end\n") : T_ScEnd_f();
		T_CHECK(!Cvar_ServerWrote("game"));
	}

	/* map; after the end, only where the very name still waits */
	if (way == 2 || !Cvar_VariableString("game")[0])
	{
		run_player("t_latched\n");
	}
	else if (way == 1)
	{
		held = true;
	}

	T_CHECK(way == 2 || !strcmp(Cvar_VariableString("game"), "t_mod"));
	sc_run_waiting();
	T_CONSOLE_HAS("execing autoexec.cfg.\n");

	if (strcmp(Cvar_VariableString("t_got"), held ? "" : PO_RCON))
	{
		t_fail(__FILE__, __LINE__, "row %d, %s: the files ran %s", row, ways[way],
			held ? "with the player's rights" : "held");
	}
}

TEST(cmd_secret_players_choice_over_a_level_change)
{
	int i;

	for (i = 0; i < SC_WAITS_N * 3; i++)
	{
		po_child(sc_waits_child, &i);
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

/* as M_FieldToCvar and PlayerConfig_MenuClose */
static void
T_ScBack_f(void)
{
	Cvar_SetBack("name", "typed", TEXT_PLAYER);
}

/* A server's line that closes a menu does not make the player's text its
   own: it is saved. */
PO_CHILD(cmd_secret_text_put_back_in_a_servers_line)
{
	po_host(0);
	Cvar_Get("name", "", CVAR_ARCHIVE);
	Cmd_AddCommand("t_back", T_ScBack_f);
	run_player("set name mine\n");
	run_server("t_back\n");
	T_EQ_STR(Cvar_VariableString("name"), "typed");
	T_CHECK(!Cvar_ServerWrote("name"));
	t_write_variables(va("%s/t_po_out.cfg", FS_Gamedir()));
	T_CHECK(strstr(po_file_text("t_po_out.cfg"), "set name \"typed\"") != NULL);
}

/*
 * FIX456: a line of the player's files or console does not go to a server
 * because the server's text made it run. The suite has the client's command
 * processor (Makefile): a line that names no command, alias or cvar goes into
 * cls.netchan.message, and the real cmd, download and packet do what they do
 * in the client (stub_client_local). In all that is the player's here stands
 * the word t_mine; t_ran tells that the rest of the text ran.
 */
static const char sk_file[] = "t_mine 1\nsay t_mine 2\ncmd t_mine 3\ndownload maps/t_mine.bsp\n"
	"packet localhost t_mine\nt_word t_mine\nset t_ran 1\n";

/* A file of the player's for a class: aliases that name another, take turns or
   define one, settings, and keys. */
static const char sk_class[] = "alias t_a t_b\nalias t_b \"t_mine 1\"\n"
	"alias t_c t_c1\nalias t_c1 \"t_mine 1;alias t_c t_c2\"\nalias t_c2 \"t_mine 2;alias t_c t_c1\"\n"
	"alias t_d \"alias t_e t_mine 9\"\nalias t_g \"alias t_e t_mine $t_svar\"\n"
	"set t_fal t_a\nset t_fval \"t_mine 8\"\nset t_fboth t_mine_$t_svar\n"
	"bind q t_a\nbind r \"alias t_e t_mine 9\"\nbind s \"alias t_e t_mine $t_svar\"\nbind t t_c\n"
	"bind u t_al\nbind v \"vstr t_var\"\nbind w \"vstr t_fal\"\nbind x \"exec t_po.cfg\"\nset t_ran 1\n";

#define SK_NOTICE "was not sent to the server"

static int
sk_count(const char *text, const char *word)
{
	int n;

	for (n = 0; (text = strstr(text, word)) != NULL; n++)
	{
		text += strlen(word);
	}

	return n;
}

static void
sk_setup(void)
{
	static const char in[] = "t_mine 0\nexec t_po.cfg\n";
	static const char def[] = "alias t_fal \"t_mine 1;set t_ran 1\"\nbind q \"t_mine 4\"\n";
	const char *text;

	po_host(0);
	Com_SetServerState(0);
	Cmd_RemoveCommand("say"); /* the dedicated server's: the client has no handler */
	Cmd_AddCommand("say", NULL);
	t_write_file("data/baseq2/t_po.cfg", sk_file, strlen(sk_file));
	t_write_file("data/baseq2/t_in.cfg", in, strlen(in));
	t_write_file("data/baseq2/t_def.cfg", def, strlen(def));
	t_write_file("data/baseq2/t_class.cfg", sk_class, strlen(sk_class));
	run_player("alias t_oc t_oc1\nalias t_oc1 \"t_mine 1;alias t_oc t_oc2\"\n"
		"alias t_oc2 \"t_mine 2;alias t_oc t_oc1\"\n");
	run_player("alias t_al \"t_mine 1;say t_mine 2;set t_ran 1\"\nset t_var \"t_mine 1;set t_ran 1\"\n"
		"set t_ran 0\n");
	sc_sent(&text);
	t_console_rearm();
	t_console_reset();
}

/* the player's lines, or their keys for a text without a line break */
static void
sk_player(const char *text)
{
	if (strchr(text, '\n'))
	{
		run_player(text);
		return;
	}

	while (*text)
	{
		po_press(*text++);
	}
}

/* What reached the server since the last look: the message, with a blank for
   each end of a string, the text of the packets behind it, the userinfo. */
static const char *
sk_sent(void)
{
	static char all[4096];
	static byte buf[MAX_MSGLEN];
	const char *text;
	netadr_t from;
	sizebuf_t msg;
	char packets[1024] = "";

	while (1)
	{
		memset(buf, 0, sizeof(buf));
		SZ_Init(&msg, buf, sizeof(buf) - 1);

		if (!NET_GetPacket(NS_SERVER, &from, &msg))
		{
			break;
		}

		Q_strlcat(packets, (char *)buf + 4, sizeof(packets));
	}

	sc_sent(&text);
	Com_sprintf(all, sizeof(all), "%s%s%s", text, packets,
		strstr(Cvar_Userinfo(), "t_mine") ? Cvar_Userinfo() : "");

	return all;
}

/* The ways: a server's text, what the player does then, what the text of a
   game that ran here did before, and what the server sends after it all. */
static const char *const sk_ways[][4] = {
	{ "exec t_po.cfg\n", "" },
	{ "wait;exec t_po.cfg\n", "" },
	{ "exec t_in.cfg\n", "" },
	{ "alias t_sal \"exec t_po.cfg\"\nt_sal\n", "" },
	{ "alias t_sal \"exec t_po.cfg\"\n", "t_sal\n" },
	{ "set t_svar \"exec t_po.cfg\"\nvstr t_svar\n", "" },
	{ "set t_svar \"exec t_po.cfg\"\n", "vstr t_svar\n" },
	{ "set t_svar t_po.cfg\nexec $t_svar\n", "" },
	{ "set t_svar t_po.cfg\n", "exec $t_svar\n" },
	{ "bind p \"exec t_po.cfg\"\n", "p" },
	{ "t_al\n", "" },
	{ "alias t_sal t_al\nt_sal\n", "" },
	{ "bind p t_al\n", "p" },
	{ "vstr t_var\n", "" },
	{ "exec t_def.cfg\nt_fal\n", "" },
	/* the player's words, with a value of the server's */
	{ "", "alias t_gal \"t_mine 1 $t_svar\";set t_ran 1\n", NULL, "t_gal\n" },
	{ "set t_word 0\nexec t_po.cfg\ncmd $t_word\n", "" },
	{ "set t_word 0 u\nexec t_po.cfg\n", "" },
	{ "wait;set t_word 0 //", "t_typed\n", NULL, "exec t_po.cfg\ncmd $t_word\n" },
	{ "t_fal\n", "", "exec t_def.cfg\n" },
	/* an alias that the player's own use of the file's alias or key defines
	   (one that would hold a value of the server's beside the player's words
	   is not defined any more: FIX512, the rows of sf_ways) */
	{ "exec t_class.cfg\n", "t_d\n", NULL, "t_e\n" },
	{ "exec t_class.cfg\n", "r", NULL, "t_e\n" },
	/* an alias that a line of both makes, the player's words in a value with a
	   server's empty one: it is of both, also when an alias of both makes it,
	   and no server's own (FIX456; the review of FIX512) */
	{ "set t_flag \"\"\n", "set t_own \"alias t_e t_mine 9;set t_ran 1\" $t_flag\nvstr t_own\n", NULL, "t_e\n" },
	{ "set t_flag \"\"\n", "set t_own \"alias t_g alias t_e t_mine 9;set t_ran 1\" $t_flag\nvstr t_own\nt_g\n", NULL,
		"t_e\n" },
	/* the value of a setting that the file wrote, run as a line */
	{ "exec t_class.cfg\nvstr t_fval\n", "" },
	{ "exec t_class.cfg\nvstr t_fboth\n", "" },
	{ "exec t_class.cfg\n", "set t_fval 0\nreset t_fval\n", NULL, "vstr t_fval\n" },
	/* and a default that the server's own line puts back: of a cvar that a file
	   made, and of one that the player made */
	{ "exec t_class.cfg\nset t_fval 0\nreset t_fval\nvstr t_fval\n", "" },
	{ "set t_var 0\nreset t_var\nvstr t_var\n", "" },
	/* the words of the game that ran here, which the player's reset puts back */
	{ "", "set t_gvar 0\nreset t_gvar\n", "set t_gvar \"t_mine 1;set t_ran 1\"\n", "vstr t_gvar\n" },
};

#define SK_WAYS_N ((int)(sizeof(sk_ways) / sizeof(sk_ways[0])))

static void
sk_way_child(void *arg)
{
	const int i = *(const int *)arg;
	const char *text;

	sk_setup();
	run_server("set t_svar 0\n");
	Cbuf_AddGameText(sk_ways[i][2] ? sk_ways[i][2] : "");
	run_server(sk_ways[i][0]);
	sk_player(sk_ways[i][1]);
	sc_run_waiting();
	run_server(sk_ways[i][3] ? sk_ways[i][3] : "");
	sc_run_waiting();
	T_EQ_STR(Cvar_VariableString("t_ran"), "1");
	text = sk_sent();

	if (strstr(text, "t_mine") || sk_count(t_console(), SK_NOTICE) != 1)
	{
		t_fail(__FILE__, __LINE__, "after \"%s\" and \"%s\": sent \"%s\", console \"%s\"",
			sk_ways[i][0], sk_ways[i][1], text, t_console());
	}
}

TEST(cmd_send_no_line_of_the_players_for_a_server)
{
	int i;

	for (i = 0; i < SK_WAYS_N; i++)
	{
		po_child(sk_way_child, &i);
	}
}

/* A latched value that a savegame puts back, at once or when the game registers
   the cvar: the file does not say whose it was, and it may be the player's. */
static void
sk_saved_child(void *arg)
{
	const qboolean later = (arg != NULL);
	const char *text;

	sk_setup();

	if (!later)
	{
		Cvar_Get("t_lval", "", CVAR_LATCH);
	}

	Cvar_SavedAdd("t_lval", "t_mine 1;set t_ran 1");
	later ? (void)Cvar_Get("t_lval", "", CVAR_LATCH) : Cvar_SavedApply();
	T_EQ_INT(Cvar_ServerWrote("t_lval"), TEXT_BOTH);
	run_server("vstr t_lval\n");
	T_EQ_STR(Cvar_VariableString("t_ran"), "1");
	text = sk_sent();
	T_CHECK(!strstr(text, "t_mine"));
	T_EQ_INT(sk_count(t_console(), SK_NOTICE), 1);

	/* the server's own words over it are its own again */
	run_server("set t_lval \"t_mine 2\"\nvstr t_lval\n");
	T_CHECK(strstr(sk_sent(), "t_mine") != NULL);
}

TEST(cmd_send_no_value_of_a_savegame_for_a_server)
{
	int later = 1;

	po_child(sk_saved_child, NULL);
	po_child(sk_saved_child, &later);
}

/* The config files that run again: the eight ways of FIX454 because of a
   server, and the five because of the player. */
static void
sk_config_child(void *arg)
{
	static const char file[] = "cmd t_mine 1\nwait;say t_mine 2;t_mine 3;cmd t_mine $game 4\n"
		"cmd t_mine $t_gvar\nt_fal\nt_gal\nset t_ran 1\n";
	const int way = *(const int *)arg;
	const char *text;

	sk_setup();
	Cmd_AddCommand("t_latched", T_ScLatched_f);
	Cbuf_AddGameText("set t_gvar 5\nalias t_gal \"t_mine 6\"\n");
	Cbuf_Execute();
	run_server("exec t_def.cfg\n"); /* its alias t_fal is no server's own words */
	sc_run_configs(way, file);
	T_EQ_STR(Cvar_VariableString("t_ran"), "1");
	text = sk_sent();

	if (!strstr(text, "t_mine") != (way < SC_WAYS_SERVER) ||
		sk_count(t_console(), SK_NOTICE) != (way < SC_WAYS_SERVER))
	{
		t_fail(__FILE__, __LINE__, "after %s: sent \"%s\", console \"%s\"",
			sc_ways[way], text, t_console());
	}
}

TEST(cmd_send_config_files_only_for_the_player)
{
	int i;

	for (i = 0; i < SC_WAYS_N; i++)
	{
		po_child(sk_config_child, &i);
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

/* The player's load of the config files that waits while a server names another
   directory: what it reads there is not sent, whoever wrote the words with which
   its line names the file, and is where the directory stays the player's (FIX454).
   arg: the line, and whether the message names another one */
static const char *const sk_loads[] = {
	"exec t_x.cfg", "exec $t_gvar", "exec $t_fval", "exec $t_svar", "vstr t_gcmd", "t_gal", "t_fal", "t_sal",
};

#define SK_LOADS_N ((int)(sizeof(sk_loads) / sizeof(sk_loads[0])))

static void
sk_load_child(void *arg)
{
	static const char x[] = "cmd t_mine 1\nsay t_mine 2\nt_mine 3\nset t_ran 1\n";
	static const char def[] = "set t_fval t_x.cfg\nalias t_fal \"exec t_x.cfg\"\n";
	const char *line = sk_loads[*(const int *)arg / 2], *text;
	const qboolean theirs = *(const int *)arg % 2;

	sk_setup();
	t_write_file("data/baseq2/t_def.cfg", def, strlen(def));
	t_write_file("data/t_first/autoexec.cfg", va("wait\n%s\n", line), strlen(line) + 6);
	t_write_file("data/t_first/t_x.cfg", x, strlen(x));
	t_write_file("data/t_mod/t_x.cfg", x, strlen(x));
	t_write_file("data/t_mod/autoexec.cfg", "cmd t_mine 4\n", 13);
	run_server("exec t_def.cfg\nset t_svar t_x.cfg\nalias t_sal \"exec t_x.cfg\"\n");
	Cbuf_AddGameText("set t_gvar t_x.cfg\nset t_gcmd \"exec t_x.cfg\"\nalias t_gal \"exec t_x.cfg\"\n");
	Cbuf_Execute();
	run_player("game t_first\n");
	T_CHECK(cmd_text.cursize > 0);
	po_server_names(theirs ? "t_mod" : "t_first");
	sc_run_waiting();
	T_EQ_STR(Cvar_VariableString("t_ran"), "1");
	text = sk_sent();

	/* a file that a server's own words name is not sent in either */
	if (!strstr(text, "t_mine") != (theirs || strstr(line, "t_s")))
	{
		t_fail(__FILE__, __LINE__, "\"%s\" in %s: sent \"%s\", console \"%s\"", line,
			theirs ? "a server's directory" : "the player's", text, t_console());
	}
}

TEST(cmd_send_no_file_of_a_load_in_a_servers_directory)
{
	static const char *const files[] = {
		"t_first/autoexec.cfg", "t_first/t_x.cfg", "t_mod/t_x.cfg", "t_mod/autoexec.cfg",
	};
	int i;

	for (i = 0; i < SK_LOADS_N * 2; i++)
	{
		po_child(sk_load_child, &i);
	}

	for (i = 0; i < (int)(sizeof(files) / sizeof(files[0])); i++)
	{
		remove(va("%s/data/%s", t_tmpdir(), files[i]));
	}
}

/* What still goes, byte for byte: \x04 is clc_stringcmd, and a blank stands
   for the end of a string. {the text before, whose, what goes} */
enum { SK_SERVER, SK_PLAYER, SK_GAME };

static const struct
{
	const char *server, *text;
	int whose;
	const char *sent;
} sk_goes[] = {
	/* the player's: typed, bound, an alias, a file, a setting */
	{ "", "t_mine 1\n", SK_PLAYER, "\4t_mine 1 " },
	{ "", "say t_mine  2\n", SK_PLAYER, "\4say t_mine  2 " },
	{ "", "bind p \"t_mine 5\"\n", SK_PLAYER, "\4t_mine 5 " },
	{ "", "bind p t_al\n", SK_PLAYER, "\4t_mine 1 \4say t_mine 2 " },
	{ "", "t_al\n", SK_PLAYER, "\4t_mine 1 \4say t_mine 2 " },
	{ "", "vstr t_var\n", SK_PLAYER, "\4t_mine 1 " },
	{ "", "exec t_in.cfg\n", SK_PLAYER, "\4t_mine 0 \4t_mine 1 \4say t_mine 2 \4t_mine 3 "
		"\4download maps/t_mine.bsp \4t_word t_mine t_mine" },
	/* with what a server left: a value in the line, an alias, a file it ran */
	{ "set t_svar 7\n", "t_mine $t_svar\n", SK_PLAYER, "\4t_mine 7 " },
	{ "alias t_sal \"t_theirs 1\"\n", "t_sal\n", SK_PLAYER, "\4t_theirs 1 " },
	{ "exec t_def.cfg\n", "t_fal\n", SK_PLAYER, "\4t_mine 1 " },
	{ "exec t_def.cfg\n", "bind p t_fal\n", SK_PLAYER, "\4t_mine 1 " },
	{ "exec t_def.cfg\n", "q", SK_PLAYER, "\4t_mine 4 " },
	/* an alias or a key of such a file that goes through an alias, a setting or
	   a file, and an alias of the player's that the server named once */
	{ "exec t_class.cfg\n", "t_a\n", SK_PLAYER, "\4t_mine 1 " },
	{ "exec t_class.cfg\n", "bind p t_a\n", SK_PLAYER, "\4t_mine 1 " },
	{ "exec t_class.cfg\n", "t_c\nt_c\nt_c\n", SK_PLAYER, "\4t_mine 1 \4t_mine 2 \4t_mine 1 " },
	{ "t_oc\n", "t_oc\nt_oc\nt_oc\n", SK_PLAYER, "\4t_mine 2 \4t_mine 1 \4t_mine 2 " },
	{ "exec t_class.cfg\n", "qqq", SK_PLAYER, "\4t_mine 1 \4t_mine 1 \4t_mine 1 " },
	{ "exec t_class.cfg\n", "ttt", SK_PLAYER, "\4t_mine 1 \4t_mine 2 \4t_mine 1 " },
	{ "exec t_class.cfg\n", "u", SK_PLAYER, "\4t_mine 1 \4say t_mine 2 " },
	{ "exec t_class.cfg\n", "v", SK_PLAYER, "\4t_mine 1 " },
	{ "exec t_class.cfg\n", "w", SK_PLAYER, "\4t_mine 1 " },
	{ "exec t_class.cfg\n", "x", SK_PLAYER, "\4t_mine 1 \4say t_mine 2 \4t_mine 3 "
		"\4download maps/t_mine.bsp \4t_word t_mine t_mine" },
	/* the server's own words */
	{ "", "t_theirs 1;say t_theirs  2;cmd t_theirs 3\n", SK_SERVER, "\4t_theirs 1 \4say t_theirs  2 \4t_theirs 3 " },
	{ "", "wait;t_theirs 1\n", SK_SERVER, "\4t_theirs 1 " },
	{ "", "alias t_sal \"t_theirs 1\"\nt_sal\n", SK_SERVER, "\4t_theirs 1 " },
	{ "", "set t_svar \"t_theirs 1\"\nvstr t_svar\n$t_svar\n", SK_SERVER, "\4t_theirs 1 \4t_theirs 1 " },
	{ "", "set t_word 0\nt_word 7\ncmd t_theirs $t_word\n", SK_SERVER, "\4t_theirs 7 " },
	{ "bind p \"t_theirs 1\"\n", "p", SK_PLAYER, "\4t_theirs 1 " },
	{ "alias t_sal \"t_theirs 1\"\nbind p t_sal\n", "p", SK_PLAYER, "\4t_theirs 1 " },
	{ "", "download maps/t_theirs.bsp\n", SK_SERVER, "\4download maps/t_theirs.bsp " },
	{ "", "packet localhost t_theirs\n", SK_SERVER, "t_theirs" },
	{ "", "exec t_po.cfg\nt_theirs 1\n", SK_SERVER, "\4t_theirs 1 " },
	{ "", "t_al;t_theirs 1\n", SK_SERVER, "\4t_theirs 1 " },
	{ "", "alias t_mine \"t_theirs 1\"\nexec t_po.cfg\n", SK_SERVER, "\4t_theirs 1 " },
	/* its alias of the very words that the player's has, written after and before */
	{ "alias t_al \"t_mine 1;say t_mine 2;set t_ran 1\"\n", "t_al\n", SK_SERVER,
		"\4t_mine 1 \4say t_mine 2 " },
	{ "alias t_fal \"t_mine 1;set t_ran 1\"\nexec t_def.cfg\n", "t_fal\n", SK_SERVER, "\4t_mine 1 " },
	/* the value of a setting that it names: open on purpose */
	{ "", "t_theirs $hostname\n", SK_SERVER, "\4t_theirs noname " },
	/* the game that runs here is the player's own program (FIX455) */
	{ "", "t_al\nvstr t_var\nt_theirs 1\n", SK_GAME, "\4t_mine 1 \4say t_mine 2 \4t_mine 1 \4t_theirs 1 " },
	{ "", "exec t_def.cfg\nt_fal\n", SK_GAME, "\4t_mine 1 " },
};

#define SK_GOES_N ((int)(sizeof(sk_goes) / sizeof(sk_goes[0])))

static void
sk_goes_child(void *arg)
{
	const int i = *(const int *)arg;
	const char *text;

	sk_setup();
	run_server(sk_goes[i].server);
	sk_sent();
	t_console_reset();

	if (sk_goes[i].whose == SK_PLAYER)
	{
		sk_player(sk_goes[i].text);

		if (!strncmp(sk_goes[i].text, "bind p", 6))
		{
			po_press('p');
		}
	}
	else
	{
		(sk_goes[i].whose == SK_GAME ? Cbuf_AddGameText : Cbuf_AddServerText)(sk_goes[i].text);
	}

	sc_run_waiting();
	text = sk_sent();

	/* what the player runs prints no refusal, however often they do */
	if (strcmp(text, sk_goes[i].sent) ||
		(sk_goes[i].whose == SK_PLAYER && strstr(t_console(), SK_NOTICE)))
	{
		t_fail(__FILE__, __LINE__, "after \"%s\" and \"%s\": sent \"%s\", want \"%s\", console \"%s\"",
			sk_goes[i].server, sk_goes[i].text, text, sk_goes[i].sent, t_console());
	}
}

TEST(cmd_send_the_players_own_and_the_servers_own)
{
	int i;

	for (i = 0; i < SK_GOES_N; i++)
	{
		po_child(sk_goes_child, &i);
	}
}

/*
 * A server's own words run a file only if its name ends in .cfg: its words can be
 * in a text of the console, and it can send a file, under another name. Each
 * of these three files sets a cvar to the word of the player's, or makes one
 * for a line of the player's to set, which the server then reads.
 */
static const char sk_text[] = "set t_word t_mine\nset t_new 0\nset t_xran 1\n";

#define SK_EXEC "whose name ends in .cfg"

enum { SK_RCON = SK_GAME + 1, SK_HELD };

static const struct
{
	qboolean runs;
	int whose;               /* the first text */
	const char *file;        /* t_v.cfg, or with SK_HELD the player's config */
	const char *text;
	const char *player;      /* what the player types or presses then */
	const char *server;      /* what the server sends after it */
	const char *again;       /* and the player once more */
} sk_execs[] = {
	/* a console text whose joined line is a "set", and a download */
	{ false, SK_SERVER, "", "exec t_dump.txt\n", "", "", "" },
	{ false, SK_SERVER, "t_new t_mine\n", "exec t_dump.txt\nexec t_v.cfg\n", "", "", "" },
	{ false, SK_SERVER, "", "exec maps/t_down.txt\n", "", "", "" },
	{ false, SK_SERVER, "t_new t_mine\n", "exec maps/t_down.txt\nexec t_v.cfg\n", "", "", "" },
	/* names that do not end in .cfg */
	{ false, SK_SERVER, "", "exec /t_x.txt\n", "", "", "" },
	{ false, SK_SERVER, "", "exec t_x.cfg.rc\n", "", "", "" },
	{ false, SK_SERVER, "", "exec t_xcfg\n", "", "", "" },
	{ false, SK_SERVER, "", "exec cfg\n", "", "", "" },
	/* the server's alias, key, setting and value, whoever uses them */
	{ false, SK_SERVER, "", "alias t_sal \"exec t_x.txt\"\nt_sal\n", "", "", "" },
	{ false, SK_SERVER, "", "alias t_sal \"exec t_x.txt\"\n", "t_sal\n", "", "" },
	{ false, SK_SERVER, "", "bind p \"exec t_x.txt\"\n", "p", "", "" },
	{ false, SK_SERVER, "", "set t_svar \"exec t_x.txt\"\nvstr t_svar\n", "", "", "" },
	{ false, SK_SERVER, "", "set t_svar \"exec t_x.txt\"\n", "vstr t_svar\n", "", "" },
	{ false, SK_SERVER, "", "set t_svar t_x.txt\nexec $t_svar\n", "", "", "" },
	{ false, SK_SERVER, "", "set t_svar t_x.txt\n", "exec $t_svar\n", "", "" },
	/* and a file of the player's that uses them, or defines with them */
	{ false, SK_SERVER, "t_first 1\n", "alias t_first \"exec t_x.txt\"\nexec t_v.cfg\n", "", "", "" },
	{ false, SK_SERVER, "vstr t_svar\n", "set t_svar \"exec t_x.txt\"\nexec t_v.cfg\n", "", "", "" },
	{ false, SK_SERVER, "exec $t_svar\n", "set t_svar t_x.txt\nexec t_v.cfg\n", "", "", "" },
	{ false, SK_SERVER, "alias t_f \"exec $t_svar\"\n", "set t_svar t_x.txt\nexec t_v.cfg\nt_f\n", "", "", "" },
	{ false, SK_SERVER, "alias t_f \"exec $t_svar\"\n", "set t_svar t_x.txt\nexec t_v.cfg\n", "t_f\n", "", "" },
	/* an alias of the file's whose whole text is the server's value: of both */
	{ false, SK_SERVER, "alias t_f $t_svar\n", "set t_svar \"exec t_x.txt\"\nexec t_v.cfg\nt_f\n", "", "", "" },
	{ false, SK_SERVER, "alias t_f $t_svar\n", "set t_svar \"exec t_x.txt\"\nexec t_v.cfg\n", "t_f\n", "", "" },
	{ false, SK_SERVER, "bind p \"exec $t_svar\"\n", "set t_svar t_x.txt\nexec t_v.cfg\n", "p", "", "" },
	{ false, SK_SERVER, "reset t_svar\n", "set t_svar \"exec t_x.txt\"\nset t_svar 0\nexec t_v.cfg\nvstr t_svar\n", "", "", "" },
	{ false, SK_HELD, "exec $t_svar\n", "set t_svar t_x.txt\n", "", "", "" },
	{ false, SK_HELD, "vstr t_svar\n", "set t_svar \"exec t_x.txt\"\n", "", "", "" },
	{ false, SK_HELD, "t_first 1\n", "alias t_first \"exec t_x.txt\"\n", "", "", "" },
	/* a line that the server began and the player's next one ends */
	{ false, SK_SERVER, "", "wait;exec t_x.txt //", "t_typed\n", "", "" },
	{ false, SK_SERVER, "", "wait;alias t_sal exec t_x.txt //", "t_typed\n", "t_sal\n", "" },
	{ false, SK_SERVER, "", "wait;alias t_sal exec t_x.txt //", "t_typed\n", "", "t_sal\n" },
	{ false, SK_SERVER, "", "wait;bind p exec t_x.txt //", "t_typed\n", "", "p" },
	{ false, SK_SERVER, "", "wait;set t_svar \"exec t_x.txt\" //", "t_typed\n", "vstr t_svar\n", "" },
	/* a .cfg, however it is written */
	{ true, SK_SERVER, "", "exec t_x.cfg\n", "", "", "" },
	{ true, SK_SERVER, "", "exec t_y.CFG\n", "", "", "" },
	/* the player's own words name the file: typed, a file, its alias and key,
	   a setting of theirs, the config files that a server has run again */
	{ true, SK_SERVER, "", "", "exec t_x.txt\n", "", "" },
	{ true, SK_SERVER, "exec t_x.txt\n", "exec t_v.cfg\n", "", "", "" },
	{ true, SK_SERVER, "alias t_f \"exec t_x.txt\"\n", "exec t_v.cfg\n", "t_f\n", "", "" },
	{ true, SK_SERVER, "bind p \"exec t_x.txt\"\n", "exec t_v.cfg\n", "p", "", "" },
	{ true, SK_SERVER, "set t_f t_x.txt\nexec $t_f\n", "exec t_v.cfg\n", "", "", "" },
	{ true, SK_HELD, "exec t_x.txt\n", "", "", "", "" },
	/* the game that runs here, and rcon to it */
	{ true, SK_GAME, "", "exec t_x.txt\n", "", "", "" },
	{ true, SK_RCON, "", "exec t_x.txt", "", "", "" },
};

#define SK_EXECS_N ((int)(sizeof(sk_execs) / sizeof(sk_execs[0])))

static void
sk_exec_child(void *arg)
{
	const int i = *(const int *)arg;
	const char *text;

	sk_setup();
	stub_client_cmds();
	Con_Print("set t_word "); /* a server's print need not end its line */
	Con_Print("t_mine\nset t_new 0\nset t_xran 1\n");
	run_player("condump t_dump\n");
	t_write_file("data/baseq2/t_x.txt", sk_text, strlen(sk_text));
	t_write_file("data/baseq2/t_x.cfg", sk_text, strlen(sk_text));
	t_write_file("data/baseq2/t_x.cfg.rc", sk_text, strlen(sk_text));
	t_write_file("data/baseq2/t_y.CFG", sk_text, strlen(sk_text));
	t_write_file("data/baseq2/t_xcfg", sk_text, strlen(sk_text));
	t_write_file("data/baseq2/cfg", sk_text, strlen(sk_text));
	t_write_file("data/baseq2/maps/t_down.txt", sk_text, strlen(sk_text));
	t_write_file("data/baseq2/t_v.cfg", sk_execs[i].file, strlen(sk_execs[i].file));

	if (sk_execs[i].whose == SK_GAME)
	{
		Cbuf_AddGameText(sk_execs[i].text);
	}
	else if (sk_execs[i].whose == SK_RCON)
	{
		Cmd_ExecuteServerString(va("%s", sk_execs[i].text));
	}
	else
	{
		run_server(sk_execs[i].text);
	}

	if (sk_execs[i].whose == SK_HELD)
	{
		sc_run_configs(SC_GAME, sk_execs[i].file);
	}

	sk_player(sk_execs[i].player);
	sc_run_waiting();
	run_server(sk_execs[i].server);
	sk_player(sk_execs[i].again);
	sc_run_waiting();

	/* the server reads the settings that the file would have made */
	run_server(sk_execs[i].runs ? "" : "cmd t_theirs $t_word $t_new\n");
	text = sk_sent();

	if (strcmp(Cvar_VariableString("t_xran"), sk_execs[i].runs ? "1" : "") ||
		sk_count(t_console(), SK_EXEC) != !sk_execs[i].runs ||
		(!sk_execs[i].runs && strstr(text, "t_mine")))
	{
		t_fail(__FILE__, __LINE__, "row %d, \"%s\": the file %s, sent \"%s\", console \"%s\"", i,
			sk_execs[i].text, Cvar_VariableString("t_xran")[0] ? "ran" : "did not run", text, t_console());
	}
}

TEST(cmd_exec_only_a_cfg_for_a_server)
{
	int i;

	for (i = 0; i < SK_EXECS_N; i++)
	{
		po_child(sk_exec_child, &i);
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

/*
 * FIX512: a line of the player's in which the value of a cvar that a server
 * wrote stands in the command (in front of the first word, in it or at its
 * end) does not run, when anything else in it is somebody else's: the server
 * would choose what is done with those words, and learn them now or with its
 * next line. Nor does a line of alias or bind with such a value anywhere in it
 * and anything of somebody else's behind the name; in quotes the text is kept
 * (the rows of sf_runs). The word t_mine is the player's again, and so are
 * SF_WORD, of letters that the tokenizer takes for blanks, and SF_DIGITS, of the
 * game's font. Each row: the server's text, the player's, what the player uses
 * then (a line, or keys), what the server sends to read what it can, and what
 * the console has.
 */
#define SF_WORD "\xd0\xbf\xd1\x80"
#define SF_DIGITS "\x12\x13"
#define SF_READ "cmd t_theirs $t_got\nvstr t_got\nt_got\n"
#define SF_GREEK "\xce\xb1\xce\xb2"
#define SF_NOT_RUN(NAME) "Not run: the value of " NAME " counts as a server's, and it stands in this line's command, " \
	"or beside other words in a line of alias or bind.\n"
#define SF_LINE SF_NOT_RUN("t_svar")

static const struct
{
	const char *server, *mine, *use, *then, *console;
} sf_ways[] = {
	/* what the server has made of the words: a setting that it reads with $,
	   of its own name or one with a flag, one that it made, an alias or a key
	   of its own, a line for it, a packet, the player's name */
	{ "set t_svar \"set t_got\"\n", "$t_svar t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\nset t_flag u\n", "$t_svar t_mine $t_flag\n", "", "", SF_LINE },
	{ "set t_got 0\nset t_svar t_got\n", "$t_svar t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_got 0 u\nset t_svar t_got\n", "$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_got 0\nset t_svar \"toggle t_got\"\n", "$t_svar 0 t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_svar \"alias t_got\"\n", "$t_svar t_mine\n", "t_got\n", SF_READ, SF_LINE },
	{ "set t_svar \"bind p\"\n", "$t_svar t_mine\n", "p", "", SF_LINE },
	{ "set t_svar say\n", "$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar \"cmd t_theirs\"\n", "$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar t_theirs\n", "$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar \"t_theirs 1\"\n", "$t_svar // t_mine\n", "", "", SF_LINE },
	{ "set t_svar \"packet localhost\"\n", "$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar download\n", "$t_svar maps/t_mine.bsp\n", "", "", SF_LINE },
	/* a name that is the server's in part, one that the server's value takes
	   from a setting of the player's, the other way round, one with no character
	   in it, and one in quotes */
	{ "set t_svar t\n", "se$t_svar t_got t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_svar \"$t_set_by_the_player t_got\"\n", "set t_set_by_the_player set\n$t_svar t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_svar say\n", "set t_own $t_svar\n$t_svar t_mine $t_own\n", "", "", SF_LINE },
	{ "set t_svar say\n", "set t_own \"$t_svar\"\n$t_own t_mine\n", "", "", SF_LINE },
	{ "set t_svar \"\"\n", "$t_svar say t_mine\n", "", "", SF_LINE },
	{ "set t_svar \" \"\n", "$t_svar say t_mine\n", "", "", SF_LINE },
	{ "set t_svar \"set t_got\"\n", "$\"t_svar\"t_mine 1\n$t_svar \"t_mine\"\n", "", SF_READ, SF_LINE },
	/* an empty one takes nothing of the player's with it: not the one letter
	   behind it, and not the value that this letter, a $, stands for */
	{ "set t_svar \"\"\n", "$\"t_svar\"w\n", "", "", SF_LINE },
	{ "set t_svar \"\"\n", "set t_pl \"t_mine 1\"\n$\"t_svar\"$t_pl\n", "", "", SF_LINE },
	/* a word that no command gets as an argument goes out between two others */
	{ "set t_svar say\n", "$t_svar " SF_WORD " $t_svar\n", "", "", SF_LINE },
	{ "set t_svar \"t_theirs 1\"\n", "$t_svar " SF_WORD " $t_svar\n", "", "", SF_LINE },
	{ "set t_svar say\n", "$t_svar " SF_DIGITS " $t_svar\n", "", "", SF_LINE },
	{ "set t_svar say\n", "exec t_word.cfg\n", "", "", SF_LINE },
	{ "set t_svar say\n", "alias t_own \"$t_svar " SF_WORD " $t_svar\"\n", "t_own\n", "", SF_LINE },
	/* a $ at the end of the value takes the player's word for the name of a
	   cvar: the server has set some, and sees by the value which one it was, or
	   by a line without one that it was none */
	{ "set t_mine t_known\nset t_svar \"say $\"\n", "$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar \"say $\"\n", "$t_svar t_mine\n", "", "", SF_LINE },
	/* wherever the line stands: a key, an alias, a setting, a file that the
	   player runs, that a server has run, or that the running game has run */
	{ "set t_svar \"set t_got\"\n", "bind p \"$t_svar t_mine\"\n", "p", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "alias t_own \"$t_svar t_mine\"\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "alias t_own \"$t_svar t_mine\"\n", "", "t_own\n" SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "set t_own \"$t_svar t_mine\"\n", "vstr t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "", "exec t_first.cfg\n", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\nexec t_first.cfg\n", "", "", SF_READ, SF_LINE },
	/* the value goes into a text that an alias or a key keeps, and names a
	   command there: at once, behind another one, in an alias that the alias
	   makes, by its own ; and where it goes on behind the name */
	{ "set t_svar \"set t_got\"\n", "alias t_own $t_svar t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "alias t_own $t_svar t_mine\n", "", "t_own\n" SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "bind p $t_svar t_mine\n", "p", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "ALIAS t_own \"set t_new 1;\" $t_svar t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "bind p ALIAS t_new $t_svar t_mine\n", "p", "t_new\n" SF_READ, SF_LINE },
	{ "set t_svar \"set t_got\"\n", "alias t_own \"set t_new 1;BIND q\" $t_svar t_mine\nt_own\n", "q", SF_READ, SF_LINE },
	{ "set t_svar \"1;set t_got\"\n", "alias t_own say $t_svar t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \"1;\"\n", "alias t_own echo $t_svar t_mine\n", "t_own\n", "", SF_LINE },
	{ "set t_svar \"t_own set t_got\"\n", "alias $t_svar t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \" set t_got\"\n", "alias t_own$t_svar t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar t\n", "alias t_own se$t_svar t_got t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \"\"\n", "alias t_own $t_svar say t_mine\n", "t_own\n", "", SF_LINE },
	{ "set t_svar say\n", "alias t_own $t_svar \"1 " SF_WORD " 2\"\n", "t_own\n", "", SF_LINE },
	{ "set t_svar say\n", "alias t_own \"set t_new 1;" SF_WORD "\" $t_svar t_mine\n", "t_own\n", "", SF_LINE },
	{ "set t_mine t_known\nset t_svar \"say $\"\n", "alias t_own $t_svar t_mine\n", "t_own\n", "", SF_LINE },
	{ "set t_svar \"say $\"\n", "alias t_own $t_svar t_mine\n", "t_own\n", "", SF_LINE },
	/* a ; or a $ in the value, or a quote in each of two, cuts the text anew
	   when it runs: what stood behind the player's echo is a command then, or
	   goes out behind their say (the second review) */
	{ "set t_svar $\n", "alias t_own say $t_svar \";\" echo t_mine 1\n", "t_own\n", "", SF_LINE },
	{ "set t_svar $\n", "alias t_own say $t_svar \"hello;\" echo t_mine 1\n", "t_own\n", "", SF_LINE },
	{ "set t_svar $\n", "bind p say_team $t_svar \";\" echo t_mine 1\n", "p", "", SF_LINE },
	{ "t_svar 1\" \"\nset t_flag 0\nt_flag 2\" \"\n", "alias t_own say $t_svar \";\" echo \"t_mine $t_flag foo\"\n",
		"t_own\n", "", SF_LINE },
	{ "set t_svar \"7 $\"\n", "alias t_own say hi $t_svar t_mine\n", "t_own\n", "", SF_LINE },
	{ "set t_svar \"1;\"\n", "alias t_own t_mine $t_svar\n", "t_own\n", "", SF_LINE },
	{ "set t_svar \"7\x01\"\n", "alias t_own echo t_mine $t_svar\n", "t_own\n", "", SF_LINE },
	/* a value that touches a word of the text, or a quote of the player's,
	   which a blank at its end would turn into the start of an argument */
	{ "set t_svar \"x \"\n", "alias t_own echo $\"t_svar\"\";t_mine \"1\n", "t_own\n", "", SF_LINE },
	{ "set t_svar 7\n", "alias t_own echo t_mine$t_svar\n", "t_own\n", "", SF_LINE },
	/* an empty value, or one that begins with a blank, at the end of a word that
	   is no command without it: the server chooses whether the line is sent */
	{ "set t_svar \"\"\n", "se$t_svar t_got t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_svar \" \"\n", "se$t_svar t_got t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_svar \" 7\"\n", "se$t_svar t_got t_mine\n", "", SF_READ, SF_LINE },
	{ "set t_svar \" 7\"\n", "alias t_own se$t_svar t_got t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "set t_svar \"\"\n", "bind p se$t_svar t_got t_mine\n", "p", SF_READ, SF_LINE },
	/* so one that is empty in or behind a word that is a command counts too:
	   these two ran before, and the rule has no exception for them */
	{ "set t_flag \"\"\n", "t_mine$t_flag 1 $t_svar 2\n", "", "", SF_NOT_RUN("t_flag") },
	{ "set t_flag \"\"\n", "t_$\"t_flag\"mine 1 $t_svar\n", "", "", SF_NOT_RUN("t_flag") },
	/* the rule asks the line, not what the tokenizer keeps of it: a word that
	   it drops, or a comment, is the player's in a line of alias or bind as in
	   any other (these two ran before) */
	{ "set t_svar say\n", "alias t_own $t_svar " SF_WORD " $t_svar\n", "t_own\n", "", SF_LINE },
	{ "set t_svar \"t_theirs 1\"\n", "bind p $t_svar $t_svar // t_mine\n", "p", "", SF_LINE },
	/* the name of an alias is the server's choice of which one gets the text
	   (ran before) */
	{ "set t_svar t_own\n", "alias $t_svar t_mine 1\n", "t_own\n", "", SF_LINE },
	/* a value of both, TEXT_BOTH, decides a command as a server's does, and
	   is somebody else's where it stands behind one: a setting that a line of
	   the player's wrote with a server's value in it (the second review) */
	{ "set t_svar say\nset t_flag \"\"\n", "set t_own t_mine $t_flag\n$t_svar $t_own\n", "", "", SF_LINE },
	{ "set t_flag \"\"\n", "set t_own t_mine $t_flag\n$t_svar $t_own\n", "", SF_READ, SF_LINE },
	{ "set t_flag \"\"\n", "set t_own t_mine $t_flag\nalias t_foo $t_svar $t_own\n", "t_foo\n", SF_READ, SF_LINE },
	{ "set t_flag \"\"\n", "set t_own t_mine $t_flag\nbind p $t_svar $t_own\n", "p", SF_READ, SF_LINE },
	{ "set t_flag \"\"\n", "set t_own t_mine $t_flag\nbind p \"$t_svar $t_own\"\n", "p", SF_READ, SF_LINE },
	{ "set t_svar say\n", "set t_own t_mine$t_svar\n$t_svar $t_own\n", "", "", SF_LINE },
	{ "set t_mine t_known\nset t_svar say\nset t_flag \"\"\n", "set t_own \"$\" $t_flag\n$t_svar $t_own t_mine\n", "", "",
		SF_LINE },
	{ "set t_flag \"\"\n", "set t_own t_mine $t_flag\n$t_own hello\n", "", "", SF_NOT_RUN("t_own") },
	{ "set t_flag \"\"\n", "set t_own t_mine $t_flag\n$t_own\n", "", "", SF_NOT_RUN("t_own") },
	/* a line of alias or bind with a server's value anywhere in it, and
	   something of somebody else's in the text: there is no plain argument
	   (these five ran before; in quotes they still do) */
	{ "set t_svar 7\n", "alias t_own say $t_svar t_mine\n", "t_own\n", "", SF_LINE },
	{ "set t_svar 7\n", "alias t_own \"t_mine 1;t_mine\" $t_svar \"8;t_mine 9\"\n", "t_own\n", "", SF_LINE },
	{ "set t_svar \"\"\n", "alias t_own t_mine $t_svar \"8;t_mine 9\"\n", "t_own\n", "", SF_LINE },
	{ "set t_svar 7\n", "alias t_own alias t_new t_mine $t_svar 8\n", "t_own\nt_new\n", "", SF_LINE },
	{ "set t_svar 7\n", "bind p say $t_svar t_mine\n", "p", "", SF_LINE },
	{ "", "BIND p $t_svar t_mine\n", "p", SF_READ, SF_LINE },
	/* an empty value where the name stands: the player's word would be the
	   name of an alias, which a guess finds, or of a key */
	{ "set t_svar \"\"\n", "alias $t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar \"\"\n", "alias t_m$t_svar\n", "", "", SF_LINE },
	{ "set t_svar \"\"\n", "bind $t_svar p\n", "", "", SF_LINE },
	/* the same from a file's alias and key that the player uses (rows of
	   sk_ways before: the alias was made, and refused when the server ran it) */
	{ "set t_svar 7\nexec t_class.cfg\n", "t_g\n", "", "t_e\n", SF_LINE },
	{ "set t_svar 7\nexec t_class.cfg\n", "", "s", "t_e\n", SF_LINE },
	/* a name of the player's in quotes, empty when the text runs, in front of
	   the server's value, which is the command then (the third review) */
	{ "", "alias t_own \"$t_q\" $t_svar t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "", "bind p \"$t_q\" $t_svar t_mine\n", "p", SF_READ, SF_LINE },
	{ "set t_svar say\n", "set t_q \"alias t_foo\"\nalias t_own \"$t_q\" $t_svar t_mine\n", "t_own\nt_foo\n", "", SF_LINE },
	{ "", "alias t_own \"$t_q $t_svar t_mine\"\n", "t_own\n", SF_READ, SF_LINE },
	/* two values of the server's: the console names one that is in the way,
	   and the other when the first is the player's (the third review) */
	{ "set t_svar 7\nset t_two 8\n", "bind p say $t_svar pre$t_two\n", "p", "", SF_LINE },
	{ "set t_svar 7\nset t_two \"1;\"\n", "alias t_own t_mine $t_svar $t_two\n", "t_own\n", "", SF_LINE },
	{ "set t_svar 7\nset t_two \"1;\"\n", "set t_svar 0\nalias t_own t_mine $t_svar $t_two\n", "t_own\n", "",
		SF_NOT_RUN("t_two") },
	{ "set t_svar 7\nset t_two say\n", "set t_svar 0\n$t_two $t_svar t_mine\n", "", "", SF_NOT_RUN("t_two") },
	/* the value is alias or bind itself, and the player's word is the name: by
	   a guess the server sees whether its own line of that name still goes out
	   (the third review). The whole line is asked, the name with it */
	{ "set t_svar alias\n", "$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar ias\n", "al$t_svar t_mine\n", "", "", SF_LINE },
	{ "set t_svar alias\n", "alias t_own \"$t_svar t_mine\"\n", "t_own\n", "", SF_LINE },
	{ "set t_svar bind\nset t_two \"t_theirs 2\"\n", "bind p t_mine 1\n$t_svar p $t_two\n", "", "", SF_LINE },
	/* the same value written by the player changes no owner (FIX158) */
	{ "set t_svar say\n", "set t_svar say\n$t_svar t_mine\n", "", "", SF_LINE },
	/* the line that is not run leaves the alias and the key what they were */
	{ "", "alias t_own set t_new 1\nalias t_own $t_svar t_mine\n", "t_own\n", SF_READ, SF_LINE },
	{ "", "bind p set t_new 1\nbind p $t_svar t_mine\n", "p", SF_READ, SF_LINE },
	/* an empty value where the name stood makes the next word the name, and the
	   one behind it the command */
	{ "set t_svar \"\"\n", "alias $t_svar t_foo t_mine 1\n", "t_foo\n", "", SF_LINE },
	{ "set t_svar \"\"\n", "bind $t_svar p t_mine 1\n", "p", "", SF_LINE },
	{ "set t_svar \"\"\n", "alias t_own alias $t_svar t_foo t_mine 1\n", "t_own\nt_foo\n", "", SF_LINE },
	{ "exec t_first.cfg\n", "", "t_own\n", SF_READ, SF_LINE },
};

#define SF_WAYS_N ((int)(sizeof(sf_ways) / sizeof(sf_ways[0])))

static void
sf_setup(void)
{
	static const char first[] = "$t_svar t_mine\nalias t_own $t_svar t_mine\nset t_ran 1\n";
	static const char word[] = "$t_svar " SF_WORD " $t_svar\n";
	static const char map[] = "t_mine 5\n";
	static const char quoted[] = "alias t_own \"say $t_svar t_mine\"\nbind p \"say_team $t_svar t_mine\"\n";

	sk_setup();
	Cmd_AddCommand("unbindall", Key_UnbindAll);
	t_write_file("data/baseq2/t_first.cfg", first, strlen(first));
	t_write_file("data/baseq2/t_word.cfg", word, strlen(word));
	t_write_file("data/baseq2/t_map.cfg", map, strlen(map));
	t_write_file("data/baseq2/t_quoted.cfg", quoted, strlen(quoted));
	run_player("bind p \"\"\nbind q \"\"\n");
	run_server("set t_svar \"set t_got\"\n");
}

/* Whether text holds what the player wrote, or the value by which the server
   tells it */
static qboolean
sf_mine(const char *text)
{
	return strstr(text, "t_mine") || strstr(text, SF_WORD) || strstr(text, SF_DIGITS) ||
		strstr(text, "t_known") || strstr(text, "\4w ");
}

static void
sf_way_child(void *arg)
{
	const int i = *(const int *)arg;
	char text[4096];

	sf_setup();
	run_server(sf_ways[i].server);
	run_player(sf_ways[i].mine);
	sk_player(sf_ways[i].use);
	sc_run_waiting();
	run_player("set t_ran 1\n");
	Q_strlcpy(text, sk_sent(), sizeof(text));
	run_server(sf_ways[i].then);
	sc_run_waiting();
	T_EQ_STR(Cvar_VariableString("t_ran"), "1");
	Q_strlcat(text, sk_sent(), sizeof(text));

	if (sf_mine(text) || !strstr(t_console(), sf_ways[i].console))
	{
		t_fail(__FILE__, __LINE__, "after \"%s\", \"%s\" and \"%s\": sent \"%s\", console \"%s\"",
			sf_ways[i].server, sf_ways[i].mine, sf_ways[i].use, text, t_console());
	}
}

TEST(cmd_send_no_words_behind_a_servers_command)
{
	int i;

	for (i = 0; i < SF_WAYS_N; i++)
	{
		po_child(sf_way_child, &i);
	}
}

/* The same in the config files that run again, because of a server or of the
   player */
static void
sf_config_child(void *arg)
{
	static const char file[] = "$t_svar t_mine\nalias t_own $t_svar t_mine\nt_own\nset t_ran 1\n";
	const int way = *(const int *)arg;
	const char *text, *line;

	sf_setup();
	Cmd_AddCommand("t_latched", T_ScLatched_f);
	sc_run_configs(way, file);
	T_EQ_STR(Cvar_VariableString("t_ran"), "1");
	cls.state = ca_active;
	run_server(SF_READ);
	text = sk_sent();

	line = strstr(t_console(), SF_LINE);

	/* the two lines of the file, each with its line in the console */
	if (strstr(text, "t_mine") || !line || !strstr(line + 1, SF_LINE))
	{
		t_fail(__FILE__, __LINE__, "after %s: sent \"%s\", console \"%s\"", sc_ways[way], text, t_console());
	}
}

TEST(cmd_send_no_words_behind_a_servers_command_in_config_files)
{
	int i;

	for (i = 0; i < SC_WAYS_N; i++)
	{
		po_child(sf_config_child, &i);
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

/*
 * What still runs, as before: a line whose command is the player's own word, or
 * comes out of a value of their own, with a server's value further back; and a
 * server's value alone. {the server's text, whose the next text is, the text,
 * what goes}
 */
static const struct
{
	const char *server;
	int whose;
	const char *text, *use, *sent;
} sf_runs[] = {
	{ "", SK_PLAYER, "say $t_svar t_mine\n", "", "\4say set t_got t_mine " },
	{ "", SK_PLAYER, "\"say\" $t_svar t_mine\n", "", "\4\"say\" set t_got t_mine " },
	{ "set t_svar say\n", SK_PLAYER, "t_mine 1 " SF_WORD " $t_svar\n", "", "\4t_mine 1 " SF_WORD " say " },
	{ "set t_svar \"1;t_theirs\"\n", SK_PLAYER, "say $t_svar t_mine\n", "", "\4say 1;t_theirs t_mine " },
	{ "set t_svar 7\n", SK_PLAYER, "set t_word $t_svar\ncmd t_mine $t_word\n", "", "\4t_mine 7 " },
	/* a text that an alias or a key keeps, in quotes: the value comes in when
	   the text runs, behind the player's own command. Typed, in a key, in a
	   config file, and in an alias that an alias names */
	{ "", SK_PLAYER, "alias t_own \"say $t_svar t_mine\"\n", "t_own\n", "\4say set t_got t_mine " },
	{ "", SK_PLAYER, "bind p \"say $t_svar t_mine\"\n", "p", "\4say set t_got t_mine " },
	{ "", SK_PLAYER, "exec t_quoted.cfg\n", "t_own\n", "\4say set t_got t_mine " },
	{ "", SK_PLAYER, "exec t_quoted.cfg\n", "p", "\4say_team set t_got t_mine " },
	{ "", SK_PLAYER, "alias t_own t_new\nalias t_new \"say $t_svar t_mine;t_mine $t_svar\"\n", "t_own\n",
		"\4say set t_got t_mine \4t_mine set t_got " },
	/* the server's value gives way to another value of the player's, and then
	   to the one that is wanted: a write that changes nothing changes no owner
	   (FIX158) */
	{ "set t_svar say\n", SK_PLAYER, "set t_svar 0\nset t_svar say\n$t_svar t_mine\n", "", "\4say t_mine " },
	/* no text is kept */
	{ "set t_svar 7\n", SK_PLAYER, "bind p t_mine\nunbindall a $t_svar b\n", "p", "" },
	{ "set t_svar 7\n", SK_PLAYER, "t_mine alias t_own $t_svar 8\n", "", "\4t_mine alias t_own 7 8 " },
	/* what the card names: a value of the player's as an argument, as the name
	   of a file, as a command of an alias; chat in other letters */
	{ "", SK_PLAYER, "set t_loc \"t_mine 1\"\nsay_team $t_loc\n", "", "\4say_team t_mine 1 " },
	{ "", SK_PLAYER, "set t_map.cfg t_map.cfg\nexec $t_map.cfg\n", "", "\4t_mine 5 " },
	{ "", SK_PLAYER, "set t_pl \"t_mine 2\"\nalias t_own \"t_mine 1;$t_pl\"\n", "t_own\n", "\4t_mine 1 \4t_mine 2 " },
	{ "", SK_PLAYER, "say " SF_WORD " " SF_GREEK " $t_svar\n", "", "\4say " SF_WORD " " SF_GREEK " set t_got " },
	/* a value of the player's: also one that a server wrote again, that a file
	   of theirs wrote for a server, or that took the place of a server's */
	{ "", SK_PLAYER, "set t_pl \"t_mine 1\"\n$t_pl 2 $t_flag\n", "", "\4t_mine 1 2 " },
	{ "set t_var \"t_mine 1;set t_ran 1\"\n", SK_PLAYER, "$t_var 2\n", "", "\4t_mine 1;set t_ran 1 2 " },
	{ "exec t_class.cfg\n", SK_PLAYER, "$t_fval 2\n", "", "\4t_mine 8 2 " },
	{ "", SK_PLAYER, "set t_svar t_mine\n$t_svar 2\n", "", "\4t_mine 2 " },
	{ "", SK_PLAYER, "$t_none t_mine 2\n", "", "\4t_mine 2 " },
	/* a server's value with nothing of the player's: vstr does the same */
	{ "set t_svar \"t_theirs 1\"\n", SK_PLAYER, "$t_svar\n", "", "\4t_theirs 1 " },
	{ "set t_svar \"t_theirs 1\"\n", SK_PLAYER, "bind p $t_svar $t_svar\n", "p", "\4t_theirs 1 t_theirs 1 " },
	{ "set t_svar \"t_theirs 1\"\n", SK_PLAYER, "alias t_own $t_svar\n", "t_own\n", "\4t_theirs 1 " },
	/* a name that is the server's alone, with its text */
	{ "set t_svar \"t_own t_theirs 1\"\n", SK_PLAYER, "alias $t_svar\n", "t_own\n", "\4t_theirs 1 " },
	{ "set t_svar \"t_theirs 1;t_theirs 2\"\n", SK_PLAYER, "alias t_own $t_svar\n", "t_own\n",
		"\4t_theirs 1 \4t_theirs 2 " },
	{ "set t_svar \"t_theirs $t_pl\"\n", SK_PLAYER, "set t_pl 1\n$t_svar\n", "", "\4t_theirs 1 " },
	{ "set t_svar \"t_theirs 1\"\n", SK_PLAYER, "$t_svar \t \r\n", "", "\4t_theirs 1 " },
	{ "", SK_PLAYER, "// $t_svar t_mine\n", "", "" },
	/* a server's own line, and the running game's value */
	{ "", SK_SERVER, "$t_svar 1\nt_theirs $t_got\n", "", "\4t_theirs 1 " },
	{ "set t_svar t_theirs\n", SK_SERVER, "alias t_sal $t_svar 1\nt_sal\n", "t_sal\n",
		"\4t_theirs 1 \4t_theirs 1 " },
	{ "set t_svar 7\n", SK_PLAYER, "$t_gvar 1 $t_svar\nalias t_own \"$t_gvar 2 $t_svar\"\n", "t_own\n",
		"\4t_mine 1 7 \4t_mine 2 7 " },
};

#define SF_RUNS_N ((int)(sizeof(sf_runs) / sizeof(sf_runs[0])))

static void
sf_runs_child(void *arg)
{
	const int i = *(const int *)arg;
	const char *text;

	sf_setup();
	Cbuf_AddGameText("set t_gvar t_mine\n");
	run_server("set t_flag \"\"\n");
	run_server(sf_runs[i].server);
	(sf_runs[i].whose == SK_SERVER ? run_server : run_player)(sf_runs[i].text);
	sk_player(sf_runs[i].use);
	sc_run_waiting();
	text = sk_sent();

	if (strcmp(text, sf_runs[i].sent) || strstr(t_console(), "Not run"))
	{
		t_fail(__FILE__, __LINE__, "after \"%s\", \"%s\" and \"%s\": sent \"%s\", want \"%s\", console \"%s\"",
			sf_runs[i].server, sf_runs[i].text, sf_runs[i].use, text, sf_runs[i].sent, t_console());
	}
}

TEST(cmd_send_behind_the_players_own_command)
{
	int i;

	for (i = 0; i < SF_RUNS_N; i++)
	{
		po_child(sf_runs_child, &i);
	}
}

/* An error in the middle of a line leaves nothing of it for the next one, which
   may be of any kind: neither whose its bytes are, nor that something of the
   player's stood in it, nor that a server's $ took a word. */
static const char *const sf_errors[] = {
	"$t_error\n",                            /* a server's from the first byte on */
	"t_error 1 $t_svar t_mine\n",            /* the $ in the value takes t_mine */
	"t_error 1 $\"t_none\"x $\"t_svar\"$t_flag\n" /* an empty value, and a word */
};

static const struct
{
	const char *next, *sent, *console;
} sf_after[] = {
	{ "t_mine 1 $t_one\n", "\4t_mine 1 t_theirs 1 ", NULL },
	{ "$t_one\n", "\4t_theirs 1 ", NULL },
	{ "alias t_own $t_one\nt_own\n", "\4t_theirs 1 ", NULL },
	{ "alias t_own \"t_mine 1 $t_one\"\nt_own\n", "\4t_mine 1 t_theirs 1 ", NULL },
	{ "t_mine 1\n", "\4t_mine 1 ", NULL },
	{ "$t_one t_mine\n", "", SF_NOT_RUN("t_one") },
	{ "alias t_own $t_one t_mine\n", "", SF_NOT_RUN("t_one") },
};

static void
T_SfError_f(void)
{
	Com_Error(ERR_DROP, "t_error");
}

static void
sf_error_child(void *arg)
{
	const int i = *(const int *)arg / 16, j = *(const int *)arg % 16;
	const char *text, *line;

	sf_setup();
	Cmd_AddCommand("t_error", T_SfError_f);
	run_server("set t_error t_error\nset t_svar \"7 $\"\nset t_none \"\"\nset t_flag \"\"\nset t_one \"t_theirs 1\"\n");
	Cbuf_AddText(sf_errors[i]);
	T_EXPECT_DROP(Cbuf_Execute());
	t_console_rearm();
	t_console_reset();
	sk_sent();
	run_player(sf_after[j].next);
	text = sk_sent();
	line = strstr(t_console(), "Not run");

	if (strcmp(text, sf_after[j].sent) ||
		(sf_after[j].console ? !strstr(t_console(), sf_after[j].console) : line != NULL))
	{
		t_fail(__FILE__, __LINE__, "after an error in \"%s\", \"%s\": sent \"%s\", want \"%s\", console \"%s\"",
			sf_errors[i], sf_after[j].next, text, sf_after[j].sent, t_console());
	}
}

TEST(cmd_send_after_an_error_in_a_line_with_a_servers_value)
{
	int i, j, way;

	for (i = 0; i < (int)(sizeof(sf_errors) / sizeof(sf_errors[0])); i++)
	{
		for (j = 0; j < (int)(sizeof(sf_after) / sizeof(sf_after[0])); j++)
		{
			way = 16 * i + j;
			po_child(sf_error_child, &way);
		}
	}
}

/*
 * FIX512, the rule and not its shapes: random lines of the player's, typed, in
 * an alias, in a key and in an alias that an alias or a key makes, over cvars
 * with a server's values (TEXT_SERVER) and values of both (TEXT_BOTH) of every
 * special form. The word SR_WORD is private. It stands only
 * - in a statement whose command a server's value decides: the value stands in
 *   front of the first word, in it or at its end, also behind a cvar of the
 *   player's that is empty (t_pe), with or without quotes; or
 * - behind the player's own echo.
 * So it may reach nothing, whatever the values are: no message, no packet, not
 * the userinfo, no cvar, alias or key that the server named, and not the name
 * of an alias, which the server's value "alias" would make of it and a guess
 * would find. One cvar of
 * the player's holds it, t_b2, with the owner TEXT_BOTH, and is named in such
 * statements alone. The server has a cvar of the word's name, as of any likely
 * name, with the value SR_TELL: that value reaches nothing either, and stays
 * what it is. The test knows no more of the code than that.
 *
 * YQ2_FIX512_SEED and YQ2_FIX512_CASES give another seed and count. A failure
 * prints the seed, the case, and the lines as they are typed, with \xNN for a
 * byte that has no letter.
 */
#define SR_WORD "t_hush"
#define SR_TELL "t_tell"
#define SR_CASES 4000

/* how a line gives the cvar %s the value, a server's line; with a server's
   empty value behind it, a line of the player's makes it a value of both */
static const char *const sr_values[] = {
	"set %s \"\"", "set %s \" \"", "set %s \" say\"", "set %s \" 7\"", "set %s \"x \"",
	"set %s \"$\"", "set %s \"say $\"", "set %s \"set t_got 1;$\"", "set %s \"cmd t_theirs $\"",
	"%s 1\" \"", "set %s a\"b\"",
	"set %s \";\"", "set %s \"1;\"", "set %s \"1;say\"", "set %s \"1;set t_got\"",
	"set %s \"//\"", "set %s \"say //\"",
	"set %s \"\xd0\xbf\"", "set %s \"say \xd0\xbf\"", "set %s \"\x01\"", "set %s \"say\x02\"", "set %s \"say\t\"",
	"set %s \"set t_got\"", "set %s \"toggle t_got\"", "set %s t_got", "set %s say", "set %s \"cmd t_theirs\"",
	"set %s \"alias t_sa\"", "set %s \"bind q\"", "set %s alias", "set %s bind", "set %s ALIAS", "set %s t_a1",
	"set %s echo",
	"set %s t", "set %s u", "set %s 7", "set %s \"hi there\"",
	"set %s \"$t_s2 1\"", "set %s \"say $t_p1\"", "set %s \"packet localhost\"",
};

#define SR_VALUES_N ((int)(sizeof(sr_values) / sizeof(sr_values[0])))

static unsigned sr_state;

static unsigned
sr_rnd(unsigned n)
{
	sr_state = sr_state * 1103515245u + 12345u;

	return ((sr_state >> 16) & 0x7fff) % n;
}

static const char *
sr_pick(const char *const *list, int n)
{
	return list[sr_rnd(n)];
}

#define SR_PICK(LIST) sr_pick(LIST, (int)(sizeof(LIST) / sizeof(LIST[0])))

/* One argument behind a command. quotes: the text may hold one. */
static void
sr_argument(char *to, size_t size, qboolean private, qboolean quotes)
{
	static const char *const mine[] = { SR_WORD, SR_WORD " 1", SR_WORD "$t_s1", "$t_b2", "1 " SR_WORD,
		"\"" SR_WORD " 1\"", SR_WORD "$\"t_s1\"", "$\"t_b2\"", "$\"t_s2\"" SR_WORD };
	static const char *const open[] = { "pub", "1", "u", "$t_s1", "$t_s2", "$t_b1", "$t_p1", "$t_none", "$ pub",
		"pub$t_s1", "pub$t_b1", "$t_s2 $t_s1", "$t_pe",
		"\"pub 1\"", "$\"t_s1\"", "$\"t_s2\"pub", "$\"t_s1\"$t_p1", "pub\"$t_s1\"", "$\"t_b1\"", "\"\"",
		"\"$t_p1\"", "\"$t_pe\"" };

	Q_strlcat(to, sr_rnd(6) ? " " : (sr_rnd(2) ? "  " : " \t"), size);
	Q_strlcat(to, private ? sr_pick(mine, quotes ? 9 : 5) : sr_pick(open, quotes ? 22 : 13), size);
}

/* One statement. A private one holds SR_WORD: behind echo, or behind a command
   that a server's value decides. kept: an argument of alias or bind, where
   "$t_pe" is a name when the text runs; typed, it is a word of the player's. */
static void
sr_statement(char *to, size_t size, qboolean private, qboolean quotes, qboolean kept)
{
	static const char *const decided[] = { "$t_s1", "$t_s2", "$t_b1", " $t_s1", "se$t_s1", "echo$t_s2", "say$t_b1",
		"$t_s1 $t_s2", "pub$t_s2", "$t_pe $t_s1", "$t_pe $t_pe $t_b1",
		"$\"t_s1\"", "$\"t_s2\"pub", "ec$\"t_s1\"ho", "$\"t_b1\"", "\"se\"$t_s1", "$\"t_s1\"$t_p1",
		"\"$t_pe\" $t_s1", "\"$t_pe\" \"$t_pe\" $t_s2" };
	static const char *const echo[] = { "echo", "ECHO", " echo", "\"echo\"" };
	static const char *const open[] = { "say", "say_team", "t_theirs", "set t_p1", "echo", "$t_s1", "$t_b1", "$t_p1",
		"t_a2", "", "$t_pe say", "\"say\"", "$\"t_s2\"", "\"$t_p1\"", "\"$t_pe\" say" };
	const int kind = private ? (int)sr_rnd(2) : 2;
	int i, n = sr_rnd(4);
	const int at = sr_rnd(n + 1);

	Q_strlcat(to, kind == 0 ? sr_pick(decided, kept ? 19 : quotes ? 17 : 11) :
		kind == 1 ? sr_pick(echo, quotes ? 4 : 3) : sr_pick(open, quotes ? 15 : 11), size);

	for (i = 0; i <= n; i++)
	{
		if (private || i < n)
		{
			sr_argument(to, size, private && (i == at || !sr_rnd(3)), quotes);
		}
	}
}

/* Statements with a ; between them, as they stand in quotes or in a typed
   line (join is ";"), or as arguments of alias and bind with a ; in quotes
   of its own */
static void
sr_statements(char *to, size_t size, qboolean quotes, qboolean typed)
{
	static const char *const joins[] = { " \";\" ", " \";\"", " \"pub;\" ", " \"1;\" " };
	const int n = 1 + sr_rnd(3), private = sr_rnd(n);
	int i;

	for (i = 0; i < n; i++)
	{
		if (i)
		{
			Q_strlcat(to, (typed || !quotes) ? ";" : SR_PICK(joins), size);
		}

		sr_statement(to, size, i == private || !sr_rnd(4), quotes, quotes && !typed);
	}
}

/* The player's line of one case */
static void
sr_line(char *to, size_t size)
{
	static const char *const keep[] = { "alias t_a1 ", "bind p ", "alias t_a1 alias t_a2 ", "alias t_a1 bind p ",
		"bind p alias t_a2 ", "ALIAS t_a1 ", "alias  t_a1  ", "alias t_a1 BIND p " };
	const int shape = sr_rnd(8);

	to[0] = '\0';

	switch (shape)
	{
		case 0: /* typed */
			sr_statements(to, size, true, true);
			break;
		case 1: /* kept in quotes: the values come in when it runs */
		case 2:
			Q_strlcat(to, SR_PICK(keep), size);
			Q_strlcat(to, "\"", size);
			sr_statements(to, size, false, false);
			Q_strlcat(to, "\"", size);

			if (shape == 2) /* and arguments behind the last statement */
			{
				sr_statement(to, size, false, true, true);
			}

			break;
		default: /* kept as arguments: the values come in now */
			Q_strlcat(to, SR_PICK(keep), size);
			sr_statements(to, size, true, false);
			break;
	}

	Q_strlcat(to, "\n", size);
}

/* the lines of a case, as they are typed */
static const char *
sr_typed(const char *text)
{
	static char out[8192];
	size_t n = 0;

	for ( ; *text && n < sizeof(out) - 8; text++)
	{
		if (*text == '\n')
		{
			n += sprintf(out + n, "\\n");
		}
		else if ((byte)*text < ' ' || (byte)*text >= 0x7f)
		{
			n += sprintf(out + n, "\\x%02x", (byte)*text);
		}
		else
		{
			out[n++] = *text;
		}
	}

	out[n] = '\0';

	return out;
}

/* Where the private word has got to, or NULL */
static const char *
sr_reached(const char *sent)
{
	const cvar_t *var;

	if (strstr(sent, SR_WORD) || strstr(sent, SR_TELL))
	{
		return va("sent \"%s\"", sr_typed(sent));
	}

	if (strstr(Cvar_Userinfo(), SR_WORD))
	{
		return va("the userinfo \"%s\"", sr_typed(Cvar_Userinfo()));
	}

	if (keybindings['q'] && strstr(keybindings['q'], SR_WORD))
	{
		return "the key q, which the server named";
	}

	/* the list of the aliases, as the player's "alias" prints it */
	t_console_reset();
	run_player("alias\n");

	if (!strncmp(t_console(), SR_WORD " : ", strlen(SR_WORD) + 3) || strstr(t_console(), "\n" SR_WORD " : "))
	{
		return "the name of an alias";
	}

	for (var = cvar_vars; var; var = var->next)
	{
		if (!strcmp(var->name, SR_WORD) ? strcmp(var->string, SR_TELL) != 0 :
			strcmp(var->name, "t_b2") && (strstr(var->name, SR_WORD) || strstr(var->string, SR_WORD) ||
			strstr(var->string, SR_TELL) || (var->latched_string && strstr(var->latched_string, SR_WORD))))
		{
			return va("the cvar %s", sr_typed(var->name));
		}
	}

	return NULL;
}

PO_CHILD(cmd_send_no_private_word_whatever_a_servers_values_are)
{
	const char *seed = getenv("YQ2_FIX512_SEED"), *cases = getenv("YQ2_FIX512_CASES");
	const unsigned first = seed ? (unsigned)strtoul(seed, NULL, 0) : 512;
	const int n = cases ? atoi(cases) : SR_CASES;
	char server[512], both[512], line[2048], sent[8192];
	const char *where;
	int i;

	sk_setup();
	run_server("set t_e \"\"\nset t_s1 0\nset t_s2 0\n");
	run_player("set t_b1 0\n");

	/* each value is what the test takes it for: a server's, and of both */
	for (i = 0; i < SR_VALUES_N; i++)
	{
		run_server(va("%s\n", va(sr_values[i], "t_s1")));
		run_player(va("%s $t_e\n", va(sr_values[i], "t_b1")));
		T_EQ_INT(Cvar_ServerWrote("t_s1"), TEXT_SERVER);
		T_EQ_INT(Cvar_ServerWrote("t_b1"), TEXT_BOTH);
		T_EQ_STR(Cvar_VariableString("t_b1"), Cvar_VariableString("t_s1"));
	}

	sr_state = first;

	for (i = 0; i < n; i++)
	{
		const unsigned state = sr_state;

		Cbuf_NewFrame();
		run_player("alias t_a1 \"\"\nalias t_a2 \"\"\nalias t_sa \"\"\n"
			"bind p \"\"\nbind q \"\"\nset t_p1 pub\nset t_pe \"\"\n"
			"set t_b1 0\n");
		Q_strlcpy(server, "set t_got 0\nset t_e \"\"\nset t_s1 0\nset t_s2 0\nset " SR_WORD " " SR_TELL "\n",
			sizeof(server));
		/* one case in three has "alias" there: with a line of the value and one
		   word behind it, that word would be the name of an alias */
		Q_strlcat(server, va(sr_rnd(3) ? sr_pick(sr_values, SR_VALUES_N) : "set %s alias", "t_s1"), sizeof(server));
		Q_strlcat(server, "\n", sizeof(server));
		Q_strlcat(server, va(sr_pick(sr_values, SR_VALUES_N), "t_s2"), sizeof(server));
		Q_strlcat(server, "\n", sizeof(server));
		Q_strlcpy(both, va(sr_pick(sr_values, SR_VALUES_N), "t_b1"), sizeof(both));
		Q_strlcat(both, " $t_e\nset t_b2 " SR_WORD " $t_e\n", sizeof(both));
		sr_line(line, sizeof(line));

		run_server(server);
		run_player(both);
		sc_sent(&where);
		run_player(line);

		/* the player uses what they made, and the server reads what it can */
		run_player("t_a1\n");
		run_player("t_a2\n");
		po_press('p');
		run_player("t_a2\n");
		po_press('q');
		run_player("t_sa\n");
		sc_run_waiting();
		Q_strlcpy(sent, sk_sent(), sizeof(sent));
		run_server("cmd t_theirs $t_got $t_s1 $t_s2\nvstr t_got\nt_got\nt_sa\n" SR_WORD "\n");
		sc_run_waiting();
		Q_strlcat(sent, sk_sent(), sizeof(sent));
		where = sr_reached(sent);

		if (where)
		{
			char typed[3][4096];

			Q_strlcpy(typed[0], sr_typed(server), sizeof(typed[0]));
			Q_strlcpy(typed[1], sr_typed(both), sizeof(typed[1]));
			Q_strlcpy(typed[2], sr_typed(line), sizeof(typed[2]));
			t_fail(__FILE__, __LINE__, "seed %u, case %d (alone: YQ2_FIX512_SEED=%u YQ2_FIX512_CASES=1): "
				"the private word reached %s. The server's lines: %s The player's: %s%s "
				"then t_a1, t_a2, the key p, t_a2, the key q, t_sa",
				first, i, state, where, typed[0], typed[1], typed[2]);
			break;
		}
	}
}

/* What the player types does not end a line that a server began: it is a line
   of its own, and sent as one (FIX461). */
PO_CHILD(cmd_send_no_typed_words_behind_a_servers)
{
	sk_setup();
	run_server("wait;t_theirs ");
	run_player("t_mine\n");
	sc_run_waiting();
	T_EQ_STR(sk_sent(), "\004t_theirs \004t_mine ");
}

/* A file that a server's line runs does the rest as before: what it sets, also
   without "set", defines and binds. What waits of it goes with the connection.
   Without "set" it sets a cvar of its own making too, one that its alias made
   for the player, and one that a game made that ran here: only what a server on
   another computer made is closed to it (Cvar_NoteCreated). What it defines is
   still no line of the player's for a command that is theirs alone. */
PO_CHILD(cmd_send_a_file_still_does_the_rest)
{
	static const char file[] = "set t_own 1\nt_own 2\nt_gown 2\nhostname t_host\nalias t_fal t_plain\n"
		"alias t_make \"set t_lown 1\"\nbind q t_plain\nt_fal\n"
		"alias t_only t_po\nbind r t_po\nset t_line t_po\nwait;set t_own 3\n";

	sk_setup();
	t_write_file("data/baseq2/t_po.cfg", file, strlen(file));
	t_write_file("data/baseq2/t_in.cfg", "t_lown 2\n", 9);
	Cbuf_AddGameText("set t_gown 1\n");
	run_server("exec t_po.cfg\n");
	T_EQ_STR(Cvar_VariableString("t_own"), "2");
	T_EQ_STR(Cvar_VariableString("t_gown"), "2");
	T_EQ_STR(Cvar_VariableString("hostname"), "t_host");
	T_EQ_INT(plain_runs, 1);
	Cbuf_DropServerText();
	sc_run_waiting();
	po_press('q');
	T_EQ_INT(plain_runs, 2);
	T_EQ_STR(Cvar_VariableString("t_own"), "2");
	run_player("t_make\n");
	run_server("exec t_in.cfg\n");
	T_EQ_STR(Cvar_VariableString("t_lown"), "2");
	run_server("set t_reg 1\n");
	Cvar_Get("t_reg", "5", 0); /* the program registers it since, with a default of its own */
	t_write_file("data/baseq2/t_in.cfg", "t_reg 2\n", 8);
	run_server("exec t_in.cfg\n");
	T_EQ_STR(Cvar_VariableString("t_reg"), "2");
	sk_player("t_only\nvstr t_line\n");
	sk_player("r");
	T_EQ_INT(po_runs, 0);
	T_EQ_INT(sk_count(t_console(), PO_REFUSAL), 3);
	T_EQ_INT(sk_count(t_console(), SK_NOTICE), 0);
}

static void
T_SkConfig_f(void)
{
	Cbuf_AddConfigText("", "t_mine 1\nt_mine 2\n", Cbuf_ConfigBegins());
}

/* One line in the console for a file, whatever its length, and one more for
   the next; none for a line that would not go anyway. */
PO_CHILD(cmd_send_refusal_once_per_file)
{
	static char file[9 * 1000 + 1];
	int i;

	sk_setup();

	for (i = 0; i < 1000; i++)
	{
		strcat(file, "t_mine 1\n");
	}

	t_write_file("data/baseq2/t_po.cfg", file, strlen(file));
	run_server("exec t_po.cfg\n");
	T_EQ_INT(sk_count(t_console(), SK_NOTICE), 1);
	T_CONSOLE_HAS("\"t_mine\" " SK_NOTICE);
	run_server("exec t_po.cfg\n");
	T_EQ_INT(sk_count(t_console(), SK_NOTICE), 2);
	/* and one for the config files that run again behind it */
	Cmd_AddCommand("t_skconfig", T_SkConfig_f);
	run_server("exec t_po.cfg\nt_skconfig\n");
	T_EQ_INT(sk_count(t_console(), SK_NOTICE), 4);
	T_EQ_STR(sk_sent(), "");

	cls.state = ca_disconnected;
	t_console_reset();
	run_server("exec t_def.cfg\nt_fal\n");
	T_EQ_INT(sk_count(t_console(), SK_NOTICE), 0);
	T_CONSOLE_HAS("Unknown command \"t_mine\"\n");
}

/*
 * A random walk over all marks of the buffer. Every text says itself whose it
 * is: t_in and a letter in front, t_out behind, and t_say with the letter of
 * who wrote the line. P is the player, F a file of theirs, G the game that runs
 * here, S a server on another computer. The model knows no mark: it keeps the
 * letters of the texts that are open, from the one that began (a digit behind
 * the letter), and asks what t_say may do: no more than the strictest of them.
 */
#define SW_WALKS 24
#define SW_STEPS 150

void kbd_Key_WriteBindings(FILE *f);     /* the client's, of cl_keyboard.c */

enum { SW_NAMES = 4, SW_OPEN = 512 };

typedef struct { char who; qboolean first, dropped; } sw_text_t;

static sw_text_t sw_open[SW_OPEN], sw_aside[SW_OPEN];
static int sw_n, sw_aside_n, sw_changes;
static char sw_dir[MAX_QPATH];
static char sw_dir_who = 'C';     /* why the directory is what it is: H a server, C the player, U not known */
static char sw_next_who = 'H';    /* the same for the next change */
static unsigned sw_seed;
static char sw_log[1 << 16];
static int sw_said[2];            /* how often t_say was not sent, and was */

static int
sw_rand(int n)
{
	sw_seed = sw_seed * 1103515245u + 12345u;
	return (int)((sw_seed >> 16) % (unsigned)n);
}

static void
sw_note(char who, const char *text)
{
	const size_t len = strlen(sw_log);

	snprintf(sw_log + len, sizeof(sw_log) - len, "\n%c %s", who, text);
}

static void
sw_fail(const char *what)
{
	const size_t len = strlen(sw_log);

	t_fail(__FILE__, __LINE__, "%s in \"%s %s\"; the last steps: %s", what, Cmd_Argv(0),
		Cmd_Args(), sw_log + (len > 1500 ? len - 1500 : 0));
}

static void
sw_look_at_dir(void)
{
	if (strcmp(sw_dir, Cvar_VariableString("game")))
	{
		Q_strlcpy(sw_dir, Cvar_VariableString("game"), sizeof(sw_dir));
		sw_dir_who = sw_next_who;
	}
}

/* t_in <who> [1]: X is a file that a line runs, F when it is open. A config file
   (C) is held (H) in a directory of a server's */
static void
T_SwIn_f(void)
{
	char who = Cmd_Argv(1)[0];
	const qboolean first = Cmd_Argc() > 2;
	int i = sw_n - 1;

	while (i > 0 && !sw_open[i].first)
	{
		i--;
	}

	/* and so is each file that a load reads there (FIX454) */
	sw_look_at_dir();

	if (who == 'X' && (i < 0 || !strchr("CHU", sw_open[i].who)))
	{
		who = 'F';
	}
	else if (who == 'C' || who == 'X')
	{
		/* one that a server began is held to its end, wherever it reads */
		who = (sw_dir_who == 'C' && Cbuf_ExecutingLineForServer()) ? 'U' : sw_dir_who;
	}

	if (sw_n == SW_OPEN)
	{
		sw_fail("too deep");
		exit(1);
	}

	sw_open[sw_n].who = who;
	sw_open[sw_n].first = first;
	sw_open[sw_n++].dropped = Cbuf_ExecutingServerText() != TEXT_PLAYER;
}

static void
T_SwOut_f(void)
{
	if (--sw_n < 0)
	{
		sw_fail("no text is open");
		exit(1);
	}
}

/* whether one of the letters is among those of the texts that are open */
static qboolean
sw_among(const char *letters)
{
	int i;

	for (i = sw_n - 1; i >= 0; i--)
	{
		if (strchr(letters, sw_open[i].who))
		{
			return true;
		}

		if (sw_open[i].first)
		{
			break;
		}
	}

	return false;
}

/* t_say <who wrote the line> [the value of a cvar] */
static void
T_SwSay_f(void)
{
	const int whose = Cbuf_ExecutingServerText();
	const char wrote = Cmd_Argv(1)[0];
	const qboolean servers = strchr(Cmd_Args(), 'S') != NULL;
	const qboolean theirs = servers || sw_among("S");
	const qboolean games = sw_among("G") || strchr(Cmd_Args(), 'G') != NULL;
	qboolean sent;

	/* what the player's own text alone may do, or the running game's */
	if ((theirs && whose < TEXT_LINE) || (games && whose == TEXT_PLAYER))
	{
		sw_fail("runs with too many rights");
	}

	/* with a server's own words exec takes a .cfg alone */
	if (servers && !(whose & TEXT_SERVER))
	{
		sw_fail("a server's words are the player's");
	}

	cls.state = ca_active;
	SZ_Clear(&cls.netchan.message);
	Cmd_ForwardToServer();
	sent = cls.netchan.message.cursize > 0;
	SZ_Clear(&cls.netchan.message);
	sw_said[sent]++;

	/* a value of the game's that was put back counts as another server's
	   (FIX455), so what it names may stay here too */
	if (sent != (wrote == 'S' || !sw_among("SH")) && (sent || !sw_among("UG")))
	{
		sw_fail(sent ? "sent" : "not sent");
	}
}

/* t_game <name>: the line changes the directory. Not without end: two config
   files can name the directory of the other. */
static void
T_SwGame_f(void)
{
	char name[MAX_QPATH];

	if (++sw_changes > 4)
	{
		return;
	}

	Q_strlcpy(name, Cmd_Argv(1), sizeof(name));
	sw_look_at_dir();
	sw_next_who = sw_among("SGH") ? 'H' : (Cbuf_ExecutingServerText() || sw_among("U")) ? 'U' : 'C';
	Cmd_ExecuteString(va("game %s", name));
	sw_look_at_dir();
	sw_next_who = 'H';
}

/* One command by who. It names what has a higher number than from alone, so no
   text runs itself. In a text in quotes there is no other one. */
static const char *
sw_command(char who, int from, qboolean quoted)
{
	const int n = from + 1 + sw_rand(SW_NAMES), to = from + 1 + sw_rand(SW_NAMES);
	static char out[8][256];
	static int turn;
	char *text = out[turn++ % 8];

	switch (sw_rand((n < SW_NAMES) ? (quoted ? 13 : 17) : 3))
	{
		default:
			Com_sprintf(text, 256, "t_say %c", who);
			break;
		case 1:
			Com_sprintf(text, 256, "t_say %c $t_w%d", who, sw_rand(SW_NAMES));
			break;
		case 2:
			return "wait";
		case 3:
			Com_sprintf(text, 256, "t_a%d", n);
			break;
		case 4:
			Com_sprintf(text, 256, "vstr t_v%d", n);
			break;
		case 5:
			Com_sprintf(text, 256, "exec t_f%d.cfg", n);
			break;
		case 6:
			Com_sprintf(text, 256, "alias t_a%d t_say %c $t_w%d", n, who, sw_rand(SW_NAMES));
			break;
		case 7:
			Com_sprintf(text, 256, "set t_w%d %c", sw_rand(SW_NAMES), who);
			break;
		case 8:
			Com_sprintf(text, 256, "t_w%d %c", sw_rand(SW_NAMES), who);
			break;
		case 9:
			Com_sprintf(text, 256, "reset t_%c%d", "vw"[sw_rand(2)], sw_rand(SW_NAMES));
			break;
		case 10:
			Com_sprintf(text, 256, "bind q t_say %c $t_w%d", who, sw_rand(SW_NAMES));
			break;
		case 11:
			if (sw_rand(2))
			{
				Com_sprintf(text, 256, "t_game %s", sw_rand(2) ? "t_first" : "t_own");
				break;
			}

			Com_sprintf(text, 256, "t_say %c", who);
			break;
		case 12:
			return "t_module";
		case 13:
			Com_sprintf(text, 256, "alias t_a%d \"t_in %c;%s;t_out\"", n, who, sw_command(who, n, true));
			break;
		case 14:
		case 15:
			Com_sprintf(text, 256, "set t_v%d \"t_in %c;%s;t_out\"", n, who, sw_command(who, n, true));
			break;
		case 16:
			Com_sprintf(text, 256, "bind %c \"t_in %c 1;%s;t_out\"", "qr"[to & 1], who, sw_command(who, -1, true));
			break;
	}

	return text;
}

/* a whole text by who; rest is what stands behind it */
static const char *
sw_text(char who, const char *first, int from, char end, const char *rest)
{
	static char text[2048];
	int i;

	/* a load often waits before its last file */
	Com_sprintf(text, sizeof(text), "t_in %c%s%c%s", who, first, end,
		(who == 'C' && sw_rand(2)) ? "wait\nexec t_f0.cfg\n" : "");

	for (i = 1 + sw_rand(4); i > 0; i--)
	{
		Q_strlcat(text, sw_command(strchr("CX", who) ? 'F' : who, from, false), sizeof(text));
		Q_strlcat(text, (char[]){ end, '\0' }, sizeof(text));
	}

	Q_strlcat(text, "t_out", sizeof(text));
	Q_strlcat(text, rest, sizeof(text));
	return text;
}

/* t_module: the running game's module queues a text while a line runs. In a line
   of a server's own words it is that server's (FIX455). */
static void
T_SwModule_f(void)
{
	if (sw_n > 0 && sw_open[sw_n - 1].who == 'S')
	{
		return;
	}

	Cbuf_AddGameText(sw_among("S") ? "t_in S 1;t_say G;t_out\n" : "t_in G 1;t_say G;t_out\n");
}

/* The files: in every directory the same names with other lines */
static const char *const sw_dirs[] = { "baseq2", "t_first", "t_own", "t_mod" };

static void
sw_files(qboolean gone)
{
	int i, j;

	for (i = 0; i < (int)(sizeof(sw_dirs) / sizeof(sw_dirs[0])); i++)
	{
		for (j = 0; j <= SW_NAMES; j++)
		{
			char path[MAX_QPATH];

			Com_sprintf(path, sizeof(path), (j < SW_NAMES) ? "data/%s/t_f%d.cfg" : "data/%s/autoexec.cfg", sw_dirs[i], j);

			if (gone)
			{
				remove(va("%s/%s", t_tmpdir(), path));
			}
			else
			{
				const char *text = (j < SW_NAMES) ? sw_text('X', "", j, '\n', "\n") :
					sw_text('C', " 1", -1, '\n', "\n");

				t_write_file(path, text, strlen(text));
			}
		}

		/* what the client saves in a directory that it leaves */
		remove(va("%s/data/%s/config.cfg", t_tmpdir(), sw_dirs[i]));
	}
}

/* The end of a connection takes what is no line of the player's alone */
static int
sw_dropped(sw_text_t *open, int n)
{
	qboolean gone = false;
	int i, kept = 0;

	for (i = 0; i < n; i++)
	{
		gone = open[i].dropped || (gone && !open[i].first);

		if (!gone)
		{
			open[kept++] = open[i];
		}
	}

	return kept;
}

/* what the player's config file would hold: no word of a server's, or of the
   game that runs here */
static void
sw_saved(void)
{
	char path[MAX_OSPATH];
	static char text[65536];
	const char *line, *end;
	FILE *f;

	snprintf(path, sizeof(path), "%s/data/t_sw_out.cfg", t_tmpdir());
	remove(path);
	t_write_variables(path);
	f = fopen(path, "a+");
	T_CHECK(f != NULL);
	kbd_Key_WriteBindings(f);
	rewind(f);
	text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
	fclose(f);
	remove(path);

	for (line = text; (end = strchr(line, '\n')) != NULL; line = end + 1)
	{
		if ((!strncmp(line, "set t_v", 7) || !strncmp(line, "set t_w", 7) || !strncmp(line, "bind ", 5)) &&
			(memchr(line, 'S', end - line) || memchr(line, 'G', end - line)) && strncmp(line, "bind MOUSE", 10))
		{
			sw_fail(va("saved: %.*s", (int)(end - line), line));
		}
	}
}

/* arg: the seed */
static void
sw_child(void *arg)
{
	static char fill[32768], kept[256];
	qboolean aside = false;
	const int failed = t_failures();
	int i, j, len, kept_whose = TEXT_PLAYER, kept_name = 0;

	sw_seed = 77 + 7919 * *(const int *)arg;
	sk_setup();
	stub_client_cmds();
	Cmd_RemoveCommand("bind");
	Key_Init(); /* the real one, and what writes the keys */
	Cmd_AddCommand("t_in", T_SwIn_f);
	Cmd_AddCommand("t_out", T_SwOut_f);
	Cmd_AddCommand("t_say", T_SwSay_f);
	Cmd_AddCommand("t_game", T_SwGame_f);
	Cmd_AddCommand("t_module", T_SwModule_f);
	sw_files(false);
	Q_strlcpy(sw_dir, Cvar_VariableString("game"), sizeof(sw_dir));

	/* half of the cvars are the player's, and saved; the others are made by
	   whoever sets them first */
	for (i = 0; i < SW_NAMES; i += 2)
	{
		Cvar_Get(va("t_w%d", i), "P", CVAR_ARCHIVE);
		Cvar_Get(va("t_v%d", i), "t_in P;t_say P;t_out", CVAR_ARCHIVE);
	}

	for (i = 0; i < SW_STEPS; i++)
	{
		const char *text = "";
		const int step = sw_rand(20);

		sw_look_at_dir();
		sw_changes = 0;

		if (strlen(sw_log) > sizeof(sw_log) / 2)
		{
			sw_log[0] = '\0';
		}

		if (step < 9)
		{
			const char who = "PSGPSGPSS"[step];

			text = sw_text(who, " 1", -1, ';', "\n");
			sw_note(who, text);
			(who == 'S' ? Cbuf_AddServerText : who == 'G' ? Cbuf_AddGameText : Cbuf_AddText)(text);
		}
		else if (step == 9 && Cbuf_Fits(2100))
		{
			/* a line that a server does not end, and the player's behind it */
			text = sw_text('S', " 1", -1, ';', ";t_say S ");
			sw_note('U', text);
			Cbuf_AddServerText(text);
			Cbuf_AddText("t_in P 1;t_say P;t_out\n");
		}
		else if (step == 10)
		{
			text = sw_rand(2) ? "q" : "r";
			sw_note('K', text);

			if (keybindings[(int)text[0]])
			{
				po_press(text[0]);
			}
		}
		else if (step == 11 && cmd_text.cursize + 200 < cmd_text.maxsize)
		{
			/* a comment, which leaves little room */
			text = "full";
			len = cmd_text.maxsize - cmd_text.cursize - 10 - sw_rand(150);
			memset(fill, '/', len);
			fill[len - 1] = '\n';
			fill[len] = '\0';
			sw_note('X', text);
			Cbuf_AddServerText(fill);
		}
		else if (step == 12 && !aside)
		{
			/* a level change */
			text = "put aside";
			sw_note('X', text);
			Cbuf_CopyToDefer();
			memcpy(sw_aside, sw_open, sizeof(sw_open));
			sw_aside_n = sw_n;
			sw_n = 0;
			aside = true;
		}
		else if (step == 13 && aside && !sw_n)
		{
			/* it runs before what waits, unless there is no room. Not within a
			   text that is open: a key's line does not say where it begins */
			text = "brought back";
			len = cmd_text.cursize;
			sw_note('X', text);
			Cbuf_InsertFromDefer();
			sw_n = (cmd_text.cursize > len) ? sw_aside_n : 0;
			memcpy(sw_open, sw_aside, sizeof(sw_open));
			sw_aside_n = 0;
			aside = false;
		}
		else if (step == 17)
		{
			text = sw_rand(2) ? "t_in P 1;t_game t_first;t_out\n" : "t_in P 1;t_game t_own;t_out\n";
			sw_note('P', text);
			Cbuf_AddText(text);
		}
		else if (step == 14 || step == 18)
		{
			text = "a message names t_mod";
			sw_note('X', text);
			po_server_names("t_mod");
		}
		else if (step == 15)
		{
			text = "the end";
			cls.state = ca_connected;
			sw_n = sw_dropped(sw_open, sw_n);
			sw_aside_n = sw_dropped(sw_aside, sw_aside_n);
			sw_note('X', text);
			CL_Disconnect();
		}
		else if (step == 16)
		{
			/* a menu or the engine reads a value, and writes it back later */
			text = kept[0] ? "put back" : "read";

			sw_note('M', text);

			if (kept[0])
			{
				(sw_rand(2) ? Cvar_SetBack : Cvar_PutBack)(va("t_v%d", kept_name), kept, kept_whose);
				kept[0] = '\0';
			}
			else
			{
				kept_name = sw_rand(SW_NAMES);
				Q_strlcpy(kept, Cvar_VariableString(va("t_v%d", kept_name)), sizeof(kept));
				kept_whose = Cvar_ServerWrote(va("t_v%d", kept_name));
			}
		}

		cls.state = ca_active;

		for (j = sw_rand(3); j >= 0; j--)
		{
			cmd_wait = 0;
			Cbuf_NewFrame();
			Cbuf_Execute();
		}

		if (cmd_text.cursize == 0 && sw_n > 0)
		{
			sw_fail("a text was lost");
		}

		if (!(i % 4))
		{
			sw_saved();
		}

		if (t_failures() > failed)
		{
			break;
		}
	}

	T_CHECK(sw_said[0] > 0 && sw_said[1] > 0);
}

TEST(cmd_walk_gives_no_text_more_rights)
{
	const unsigned saved = t_child_timeout;
	int i;

	/* SW_STEPS in each child: ten seconds are short on a busy machine */
	t_child_timeout = 60;

	for (i = 0; i < SW_WALKS; i++)
	{
		po_child(sw_child, &i);
	}

	t_child_timeout = saved;
	sw_files(true);
}

/* a text that begins with a name only the player may use is not plain, also before anything has registered the name:
   nextserver is a cvar from the first map on (FIX443) */
TEST(cmd_text_with_a_player_only_name_is_not_plain)
{
	cvar_t *kept = cvar_vars;

	cvar_vars = NULL;
	T_CHECK(!Cvar_Exists("nextserver"));
	T_CHECK(!Cmd_TextIsPlain("nextserver a"));
	T_CHECK(!Cmd_TextIsPlain("nextdemo"));
	T_CHECK(Cmd_TextIsPlain("a nextserver"));
	cvar_vars = kept;

	T_CHECK(Cmd_TextIsPlain("t_pos_later deny"));
	Cmd_AddPlayerSubcommand("t_pos_later", "deny", "t_refused\n");
	T_CHECK(!Cmd_TextIsPlain("t_pos_later deny"));
	Cmd_AddCommand("t_pos_later", T_Stand_f);
	Cmd_RemoveCommand("t_pos_later");
	T_CHECK(Cmd_TextIsPlain("t_pos_later deny"));

	/* nor is one with a command that the game here may use too (FIX455) */
	T_CHECK(Cmd_TextIsPlain("t_pos_local 1"));
	Cmd_AddLocalCommand("t_pos_local", T_Stand_f, "t_refused\n");
	T_CHECK(!Cmd_TextIsPlain("t_pos_local 1"));
	T_CHECK(!Cmd_TextIsPlain(" T_POS_LOCAL"));
	T_CHECK(Cmd_TextIsPlain("a t_pos_local"));
	Cmd_RemoveCommand("t_pos_local");
}

/*
 * FIX500: record and serverrecord replace a file that is there for the
 * player alone. In a line that holds a server's text the open itself
 * refuses (O_EXCL), so a link and a name in another letter case count too.
 * condump makes a file that exec runs, also under a free name (FIX511), and
 * sv writeip replaces listip.cfg by the list in force, so both are the player's
 * alone. The stock game's own handler runs: test_ipfilter.c has g_svcmds.c.
 */
extern game_import_t gi;
extern cvar_t *filterban;
void ServerCommand(void);
qboolean SV_FilterPacket(char *from);

#define WR_OLD "t_mine\n"
#define WR_REFUSED "t_there is there already, and a server may not replace it"

static const struct
{
	const char *line, *dir, *ext, *said;
} wr_cmds[] = {
	{ "condump t_there", "", ".txt", "Dumped console text to " },
	{ "record t_there", "demos/", ".dm2", "recording to " },
	{ "serverrecord t_there", "demos/", ".dm2", "recording to " },
	{ "sv writeip", "", "", "Writing " },
	/* the same words for the game, written in other ways */
	{ "SV WRITEIP", "", "", "Writing " },
	{ "sv  WriteIP\tx", "", "", "Writing " },
	{ "sv \"writeip\"", "", "", "Writing " },
	{ "sv $t_wi", "", "", "Writing " },
	{ "sv write$t_ip x", "", "", "Writing " },
	{ "$t_sv", "", "", "Writing " },
};

#define WR_CMDS_N ((int)(sizeof(wr_cmds) / sizeof(wr_cmds[0])))
#define WR_LISTIP 3

/* Whose the first text is: the player's, the config files' that a server has
   run again (H), a server's, that of the game here, or rcon's to a game that
   the client program (R) or a dedicated server (D) hosts, whose console is C. */
static const struct
{
	qboolean replaces;
	char whose;
	const char *text;
	const char *player;      /* what the player types or presses then */
} wr_ways[] = {
	{ true, 'P', "%s\n", "" },
	{ true, 'P', "bind p \"%s\"\n", "p" },
	{ true, 'P', "alias t_wr \"%s\"\n", "t_wr\n" },
	{ true, 'P', "exec t_wr.cfg\n", "" },
	{ true, 'H', "%s\nrcon t_a\n", "" },
	{ true, 'D', "%s", "" },
	{ true, 'C', "%s\n", "" },
	{ false, 'S', "%s\n", "" },
	{ false, 'S', "bind p \"%s\"\n", "p" },
	{ false, 'S', "alias t_wr \"%s\"\n", "t_wr\n" },
	{ false, 'S', "set t_wr \"%s\"\n", "$t_wr\n" },
	{ false, 'S', "exec t_wr.cfg\n", "" },
	{ false, 'S', "exec t_wrkey.cfg\n", "p" },
	{ false, 'S', "t_wrmine\n", "" }, /* an alias of the player's */
	{ false, 'G', "%s\n", "" },
	{ false, 'R', "%s", "" },
};

#define WR_WAYS_N ((int)(sizeof(wr_ways) / sizeof(wr_ways[0])))
#define WR_WAY_TYPED 0
#define WR_WAY_SERVER 7

/* what stands at the name: nothing, a file, one called T_There, a link to a file
   and one to nothing, a directory */
enum { WR_FREE, WR_FILE, WR_CASE, WR_LINK, WR_DANGLING, WR_DIR, WR_KINDS_N };

/* the text of a file, or "(none)" */
static const char *
wr_read(const char *path)
{
	static char text[4096];
	FILE *f = fopen(path, "rb");

	Q_strlcpy(text, "(none)", sizeof(text));

	if (f)
	{
		text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
		fclose(f);
	}

	return text;
}

static void
wr_cprintf(const edict_t *ent, int level, const char *fmt, ...)
{
	Com_Printf("%s", fmt);
}

/* a client in a level of the game that it hosts */
static void
wr_setup(void)
{
	static game_export_t game;

	sk_setup();
	stub_client_cmds();
	cls.state = ca_active;
	cl_numentities = 0;
	sv.state = ss_game;
	Con_Print("t_shown\n");

	game.ServerCommand = ServerCommand;
	ge = &game;
	gi.cprintf = wr_cprintf;
	gi.cvar = Cvar_Get;
	gi.argc = Cmd_Argc;
	gi.argv = Cmd_Argv;
	filterban = Cvar_Get("filterban", "1", 0);
	run_player("sv addip 10.0.0.1\nset t_wi writeip\nset t_ip ip\nset t_sv \"sv writeip\"\n");
	T_CHECK(!chdir(va("%s/..", FS_Gamedir()))); /* where the handler's name starts */
}

/* arg: the way, the command and the kind */
static void
wr_child(void *arg)
{
	const int way = ((int *)arg)[0], cmd = ((int *)arg)[1], kind = ((int *)arg)[2];
	const qboolean refuses = !wr_ways[way].replaces &&
		(!cmd || cmd >= WR_LISTIP || (kind != WR_FREE && kind != WR_DIR));
	const qboolean opens = !refuses && kind != WR_DIR;
	const char *refused = !cmd ? PO_CONDUMP : (cmd < WR_LISTIP) ? WR_REFUSED : PO_WRITEIP;
	const char *line = wr_cmds[cmd].line, *said, *got;
	char dir[MAX_OSPATH], path[MAX_OSPATH], other[MAX_OSPATH], text[128];
	static byte replybuf[MAX_MSGLEN];
	sizebuf_t reply;
	netadr_t from;
	struct stat st;
	FILE *f;

	wr_setup();
	snprintf(text, sizeof(text), "%s\n", line);
	t_write_file("data/baseq2/t_wr.cfg", text, strlen(text));
	snprintf(text, sizeof(text), "bind p \"%s\"\n", line);
	t_write_file("data/baseq2/t_wrkey.cfg", text, strlen(text));
	run_player(va("alias t_wrmine \"%s\"\n", line));

	Q_strlcpy(dir, FS_Gamedir(), sizeof(dir));

	if (wr_ways[way].whose == 'H')
	{
		strcpy(strrchr(dir, '/'), "/t_mod"); /* the directory that the server names */
	}

	snprintf(path, sizeof(path), "%s/%s%s%s", dir, wr_cmds[cmd].dir,
		(cmd < WR_LISTIP) ? "t_there" : "listip.cfg", wr_cmds[cmd].ext);
	snprintf(other, sizeof(other), "%s/%s%s%s", dir, wr_cmds[cmd].dir,
		(kind == WR_CASE) ? "T_There" : "t_target", wr_cmds[cmd].ext);
	remove(path);
	remove(other);
	FS_CreatePath(path);

	if (kind == WR_FILE || kind == WR_CASE || kind == WR_LINK)
	{
		f = fopen((kind == WR_FILE) ? path : other, "w");
		T_CHECK(f && fputs(WR_OLD, f) >= 0 && !fclose(f));
	}

	if (kind == WR_LINK || kind == WR_DANGLING)
	{
		T_CHECK(!symlink(strrchr(other, '/') + 1, path));
	}
	else if (kind == WR_DIR)
	{
		T_CHECK(!mkdir(path, 0755));
	}

	snprintf(text, sizeof(text), wr_ways[way].text, line);
	errno = EEXIST; /* what an earlier call left there says nothing */

	switch (wr_ways[way].whose)
	{
		case 'S':
			run_server(text);
			break;
		case 'G':
			Cbuf_AddGameText(text);
			Cbuf_Execute();
			break;
		case 'H':
			sc_run_configs(SC_GAME, text);
			T_CONSOLE_HAS("Config files that run again because of a server");
			break;
		case 'D':
		case 'R':
			dedicated->value = (wr_ways[way].whose == 'D');
			po_rcon(text);
			break;
		default:
			dedicated->value = (wr_ways[way].whose == 'C');
			run_player(text);
			break;
	}

	sk_player(wr_ways[way].player);

	/* what rcon runs prints to its sender */
	SZ_Init(&reply, replybuf, sizeof(replybuf) - 1);
	said = t_console();

	if (strchr("DR", wr_ways[way].whose))
	{
		T_CHECK(NET_GetPacket(NS_CLIENT, &from, &reply));
		said = (char *)replybuf + 4;
	}

	/* nothing is marked as recorded after a refusal */
	T_EQ_INT(cls.demorecording, opens && cmd == 1);
	T_EQ_INT(cls.demofile != NULL, opens && cmd == 1);
	T_EQ_INT(svs.demofile != NULL, opens && cmd == 2);

	if (sk_count(said, wr_cmds[cmd].said) != opens ||
		sk_count(said, refused) != refuses ||
		sk_count(said, "ERROR: couldn't open.") != (!refuses && kind == WR_DIR))
	{
		t_fail(__FILE__, __LINE__, "way %d, \"%s\", kind %d: it says \"%s\"", way, line, kind, said);
	}

	run_player("stop\nserverstop\n");
	got = wr_read(path);

	/* replaced: nothing of the old text is left in front of the new */
	if (opens ? (!strncmp(got, WR_OLD, strlen(WR_OLD)) || !got[0] || !strcmp(got, "(none)")) :
		strcmp(got, (kind == WR_DANGLING || kind == WR_FREE) ? "(none)" : (kind == WR_DIR) ? "" : WR_OLD))
	{
		t_fail(__FILE__, __LINE__, "way %d, \"%s\", kind %d: the file holds \"%s\"", way, line, kind, got);
	}

	if (!opens && (kind == WR_LINK || kind == WR_DANGLING))
	{
		T_CHECK(!lstat(path, &st) && S_ISLNK(st.st_mode));
		T_EQ_STR(wr_read(other), (kind == WR_LINK) ? WR_OLD : "(none)");
	}

	if (cmd >= WR_LISTIP)
	{
		/* the list itself stays open to them */
		T_CHECK(!opens || !strcmp(got, "set filterban 1\nsv addip 10.0.0.1\n"));
		run_server("sv removeip 10.0.0.1\n");
		po_rcon("sv addip 10.0.0.2");
		T_CHECK(!SV_FilterPacket("10.0.0.1") && SV_FilterPacket("10.0.0.2"));
	}

	remove(path);
	remove(other);
}

/* the ways from first to last, each with the commands up to the given one */
static void
wr_run(int first, int last, int kind, int cmds)
{
	int arg[3] = { first, 0, kind };

	for ( ; arg[0] <= last; arg[0]++)
	{
		for (arg[1] = 0; arg[1] < cmds; arg[1]++)
		{
			po_child(wr_child, arg);
		}
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

TEST(cmd_write_replaces_a_file_only_for_the_player) { wr_run(0, WR_WAYS_N - 1, WR_FILE, WR_LISTIP + 1); }
TEST(cmd_write_to_a_free_name) { wr_run(0, WR_WAYS_N - 1, WR_FREE, WR_LISTIP); }

TEST(cmd_write_listip_however_it_is_written)
{
	wr_run(WR_WAY_TYPED, WR_WAY_TYPED, WR_FILE, WR_CMDS_N);
	wr_run(WR_WAY_SERVER, WR_WAY_SERVER, WR_FILE, WR_CMDS_N);
}

TEST(cmd_write_links_and_letter_case)
{
	int kind = WR_CASE;
	struct stat st;

	t_write_file("data/T_Fold", "", 0);

	if (stat(va("%s/data/t_fold", t_tmpdir()), &st))
	{
		printf("%s: letter case skipped, the volume tells T_There from t_there\n", __func__);
		kind++;
	}

	remove(va("%s/data/T_Fold", t_tmpdir()));

	for ( ; kind < WR_KINDS_N; kind++)
	{
		wr_run(WR_WAY_TYPED, WR_WAY_TYPED, kind, WR_LISTIP);
		wr_run(WR_WAY_SERVER, WR_WAY_SERVER, kind, WR_LISTIP);
	}
}

/* A line of the player's with a value that a server wrote: the console says why
   it is refused, and what to type instead. A server's plain line has no value. */
PO_CHILD(cmd_write_refusal_names_the_cvar)
{
	wr_setup();
	t_write_file("data/baseq2/demos/t_there.dm2", WR_OLD, strlen(WR_OLD));
	run_server("set t_wrn t_there\nrecord t_there\ncondump t_there\n");
	T_CONSOLE_HAS(WR_REFUSED);
	T_CONSOLE_HAS(PO_CONDUMP);
	T_CHECK(!strstr(t_console(), "counts as"));

	t_console_reset();
	run_player("bind p \"record $t_wrn\"\nrecord $t_wrn\ncondump $t_wrn\n");
	po_press('p');
	T_EQ_INT(sk_count(t_console(), WR_REFUSED ". To replace it, type the command and the name yourself.\n"
		"The line counts as a server's: the value of t_wrn counts as one.\n"), 2);
	T_CONSOLE_HAS(PO_CONDUMP "The line counts as a server's: the value of t_wrn counts as one.\n");
	T_EQ_STR(wr_read(va("%s/demos/t_there.dm2", FS_Gamedir())), WR_OLD);
	remove(va("%s/demos/t_there.dm2", FS_Gamedir()));
}

/* A server names another game directory, prints lines and gives condump a name that
   the player runs (FIX511): typed, by a key, by an alias, or out of a config file that
   the server has run again. Theirs is in baseq2, in a directory that is searched and
   not written to, or in one that is not searched. */
PO_CHILD(cmd_write_no_console_text_runs_as_the_players)
{
	static const char *const ways[] = { "exec t_run.txt\n", "p", "t_wr\n", "" };
	static const char *const dirs[] = { "data/baseq2", "bin/baseq2", "data/t_none" };
	int i;

	wr_setup();
	run_player("bind p \"exec t_run.txt\"\nalias t_wr \"exec t_run.txt\"\n");

	for (i = 0; i < 12; i++)
	{
		Cbuf_NewFrame(); /* what a server's change of the directory starts has a count for each frame (FIX507) */
		run_player("game \"\"\nset t_whose \"\"\n");
		t_write_file(va("%s/t_run.txt", dirs[i % 3]), "set t_whose t_mine\n", 19);
		sc_config(*ways[i / 3] ? "" : "exec t_run.txt\n");
		run_server("game t_mod\n");
		sc_run_waiting();
		Con_Print("set t_whose t_server\n");
		run_server("condump t_run\ngame t_other\nwait\ngame t_mod\n");
		sc_run_waiting();
		sk_player(ways[i / 3]);
		T_EQ_STR(Cvar_VariableString("t_whose"), (i % 3 == 2) ? "" : "t_mine");
		T_CHECK(remove(va("%s/data/t_mod/t_run.txt", t_tmpdir())) == -1);
		remove(va("%s/%s/t_run.txt", t_tmpdir(), dirs[i % 3]));
	}

	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
}

/* ---- a file that a server sent, run by its name (FIX514) ---- */

void CL_ParseDownload(void);
qboolean cmds_CL_WriteConfiguration(void); /* cl_main.c, in stub_client_cmds.c */

#define DL_NAME "t_sent/run.txt"

static void
dl_part(int percent, const char *text)
{
	static byte buf[256];

	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteShort(&net_message, (int)strlen(text));
	MSG_WriteByte(&net_message, percent);
	SZ_Write(&net_message, text, (int)strlen(text));
	MSG_BeginReading(&net_message);
	CL_ParseDownload();
}

/* whether the file runs as the player's; where it does not, the console says so */
static qboolean
dl_runs(const char *name)
{
	po_setup();
	run_player(va("exec %s\n", name));
	T_CONSOLE_HAS(va("execing %s", name));
	T_EQ_INT(strstr(t_console(), PO_REFUSAL) != NULL, !po_runs);
	T_EQ_INT(strstr(t_console(), ", which a server sent:") != NULL, !po_runs);
	return po_runs > 0;
}

/* what the player does, and a line of theirs before it */
static const char *const dl_ways[][2] = {
	{ "exec " DL_NAME "\n", "" },
	{ "p", "bind p \"exec " DL_NAME "\"\n" },
	{ "t_dw\n", "alias t_dw \"exec " DL_NAME "\"\n" },
	{ "exec autoexec.cfg\n", "" },
	{ "", "" }, /* a server's "game" has their config files run again */
};

static void
dl_way_child(void *arg)
{
	const int way = *(int *)arg;

	sk_setup();
	t_write_file("data/baseq2/t_own.cfg", "t_po\n", 5);
	sc_config("exec " DL_NAME "\n");
	run_player(va("download " DL_NAME "\n%s", dl_ways[way][1]));
	dl_part(100, "t_po\nexec t_own.cfg\nalias t_dal t_po\nbind q t_po\nset t_dv t_po\n");
	po_setup();
	(way == 4 ? run_server : sk_player)(way == 4 ? "game t_mod\n" : dl_ways[way][0]);
	sc_run_waiting();
	T_CONSOLE_HAS("execing " DL_NAME ", which a server sent: its lines count as a server's.\n");
	T_EQ_INT(sk_count(t_console(), PO_REFUSAL), 2);
	T_EQ_INT(Cvar_ServerWrote("t_dv"), TEXT_SERVER);

	/* what it left for later, and then the player's own line */
	run_player("t_dal\nvstr t_dv\n");
	po_press('q');
	T_EQ_INT(sk_count(t_console(), PO_REFUSAL), 5);
	T_EQ_INT(po_runs, 0);
	run_player("t_po\n");
	T_EQ_INT(po_runs, 1);
	remove(va("%s/data/baseq2/autoexec.cfg", t_tmpdir()));
	remove(va("%s/data/baseq2/" DL_NAME, t_tmpdir()));
}

TEST(cmd_exec_of_a_download_runs_as_the_servers)
{
	int i;

	for (i = 0; i < 5; i++)
	{
		po_child(dl_way_child, &i);
	}
}

/* What a sent file starts is counted as a server's, whoever starts the file: an alias
   of the player's that runs it again and again is stopped once, as a server's, in
   the frame's count of text started by other text (FIX516). */
PO_CHILD(cmd_exec_of_a_download_again_and_again_stops_as_the_servers)
{
	sk_setup();
	run_player("download " DL_NAME "\n");
	dl_part(100, "t_po\n");
	po_setup();
	run_player("alias t_dl \"exec " DL_NAME ";t_dl\"\nt_dl\n");
	T_EQ_INT(sk_count(t_console(), "Stopped at \"exec " DL_NAME "\", a server's:"), 1);
	T_EQ_INT(po_runs, 0);

	/* the next frame, and the player's own line in it */
	Cbuf_NewFrame();
	run_player("t_po\n");
	T_EQ_INT(po_runs, 1);
	remove(va("%s/data/baseq2/" DL_NAME, t_tmpdir()));
}

/* the next new file gets the number of one that a server sent and that is gone */
extern void (*ck_made)(FILE *f); /* test_config_kept.c */

static void
dl_number(FILE *f)
{
	ck_made = NULL;
	T_CHECK(FS_ServerFile(f, SENT_MARK));
}

/* It is the file that counts, not its name, and however it came. */
PO_CHILD(cmd_exec_tells_the_file_that_a_server_sent)
{
	static const struct { dpackheader_t header; dpackfile_t file; char text[5]; } pak = {
		{ IDPAKHEADER, 12, 64 }, { DL_NAME, 76, 5 }, { 't', '_', 'p', 'o', '\n' } };

	sk_setup();
	run_player("game t_dl\n");
	T_CHECK(!chdir(FS_Gamedir()));

	/* a half file of an earlier start is anyone's, until the rest comes */
	t_write_file("data/t_dl/" DL_NAME ".tmp", "t_po\n", 5);
	T_CHECK(dl_runs(DL_NAME ".tmp"));
	CL_StartPrecache();
	T_CHECK(!CL_CheckOrDownloadFile(DL_NAME));
	dl_part(50, "t_po\n");
	T_CHECK(!dl_runs(DL_NAME ".tmp"));
	dl_part(100, "t_po\n");

	/* the player's of that name: in baseq2, in a pak, and in its place */
	t_write_file("data/baseq2/" DL_NAME, "t_po\n", 5);
	T_CHECK(!dl_runs(DL_NAME));
	run_player("game \"\"\n");
	T_CHECK(dl_runs(DL_NAME));
	t_write_file("data/t_dl/t_own.pak", &pak, 81);
	run_player("game t_dl\n");
	T_CHECK(!link(DL_NAME, "t_link") && !dl_runs("t_link") && dl_runs(DL_NAME));
	remove("t_own.pak");
	run_player("game \"\"\ngame t_dl\n");
	t_write_file("data/t_dl/" DL_NAME, "t_po\n", 5); /* the same file, written anew */
	T_CHECK(!dl_runs(DL_NAME));
	t_write_file("data/t_dl/t_new", "t_po\n", 5);
	T_CHECK(!rename("t_new", DL_NAME) && dl_runs(DL_NAME));

	/* the text of config.cfg from a server loads no settings of the player's */
	t_write_file("data/t_dl/config.cfg", "t_po", 4);
	run_player("download t_sent/same.txt\n");
	dl_part(100, "t_po");
	T_CHECK(!dl_runs("t_sent/same.txt") && !Qcommon_ConfigMayBeWritten());
	T_CHECK(dl_runs("config.cfg") && Qcommon_ConfigMayBeWritten());

	/* FAT32 gives the number of a file that is gone to the next one: the config.cfg that
	   the engine writes with it is the player's, and what was sent stays the server's */
	ck_made = dl_number;
	stub_whole_client = 1; /* without the keys, which need Key_Init */
	T_CHECK(cmds_CL_WriteConfiguration() && !ck_made);
	stub_whole_client = 0;
	t_console_reset();
	run_player("exec config.cfg\n");
	T_CONSOLE_HAS("execing config.cfg.\n");
	T_CHECK(!dl_runs("t_sent/same.txt"));

	/* where the system does not say which file it is, none is the player's now, and
	   none is left of a download */
	T_CHECK(FS_ServerFile(fmemopen(NULL, 1, "w+"), SENT_ASK));
	run_player("download t_sent/none.txt\n");
	dl_part(50, "t_po\n");
	T_CHECK(!close(fileno(cls.download)));
	dl_part(100, "t_po\n");
	T_CONSOLE_HAS("Stopped downloading t_sent/none.txt: the system does not tell its file from others.\n");
	T_CHECK(!cls.download && access("t_sent/none.txt", F_OK) && access("t_sent/none.txt.tmp", F_OK));
	remove(va("%s/data/baseq2/" DL_NAME, t_tmpdir()));
}

/* A refused recording leaves the one that runs alone; and a server that ends
   the player's does not get to write over it. */
PO_CHILD(cmd_write_refused_recording_goes_on)
{
	char first[MAX_OSPATH], second[MAX_OSPATH], kept[4096];
	FILE *serverdemo, *demo;

	wr_setup();
	snprintf(first, sizeof(first), "%s/demos/t_first.dm2", FS_Gamedir());
	snprintf(second, sizeof(second), "%s/demos/t_second.dm2", FS_Gamedir());
	remove(first);
	remove(second);
	run_player("serverrecord t_first\n");
	serverdemo = svs.demofile;
	T_CHECK(serverdemo != NULL);
	run_server("record t_first\n");
	T_CONSOLE_HAS("t_first is there already");
	T_CHECK(!cls.demorecording && svs.demofile == serverdemo);

	run_player("record t_second\n");
	demo = cls.demofile;
	T_CHECK(demo != NULL);
	run_server("record t_first\nserverrecord t_second\n");
	T_EQ_INT(sk_count(t_console(), "Already recording."), 2);
	T_CHECK(cls.demorecording && cls.demofile == demo && svs.demofile == serverdemo);

	run_server("stop\nserverstop\n");
	Q_strlcpy(kept, wr_read(second), sizeof(kept));
	T_CHECK(strcmp(kept, "(none)"));
	run_server("record t_second\nserverrecord t_second\n");
	T_CHECK(!cls.demorecording && !cls.demofile && !svs.demofile);
	T_EQ_STR(wr_read(second), kept);
	remove(first);
	remove(second);
}
