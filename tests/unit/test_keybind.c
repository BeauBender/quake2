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
 * A binding a server line wrote runs as the server's text, and a server
 * write never removes or replaces, in what config.cfg saves, a binding
 * the player's own text wrote (FIX156). The real src/client/keybind.c:
 * Key_SetBinding, the press queueing Key_AddBindingText that Key_Event
 * calls, unbindall (Key_UnbindAll) and the bind lines of config.cfg
 * (Key_WriteBindingLines, which Key_WriteBindings calls after its
 * unbindall line). The lines run through the real Cbuf_Execute and
 * exec; `bind` and `unbind` are stand-ins for cl_keyboard.c's
 * Key_Bind_f and Key_Unbind_f (not linked: SDL and the key name table),
 * which parse a single-character key the same way and call the same
 * Key_SetBinding.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/padmap.h"

extern sizebuf_t cmd_text;      /* src/common/cmdparser.c */
extern char defer_text_buf[];   /* src/common/cmdparser.c */
void Z_Stats_f(void);           /* src/common/zone.c */

static int probe_runs;   /* the probe ran */
static int probe_server; /* as the server's text */

static void
T_Kb_Probe_f(void)
{
	probe_runs++;

	if (Cbuf_ExecutingServerText())
	{
		probe_server++;
	}
}

/* Key_Bind_f for a single-character key: the rest of the line is the
   body, its arguments joined by a space. */
static void
T_Kb_Bind_f(void)
{
	char cmd[1024];
	const char *k;
	int i, c = Cmd_Argc();

	if (c < 3)
	{
		return;
	}

	k = Cmd_Argv(1);
	cmd[0] = 0;

	for (i = 2; i < c; i++)
	{
		Q_strlcat(cmd, Cmd_Argv(i), sizeof(cmd));

		if (i != (c - 1))
		{
			Q_strlcat(cmd, " ", sizeof(cmd));
		}
	}

	Key_SetBinding(k[0] && !k[1] ? (unsigned char)k[0] : -1, cmd);
}

/* Key_Unbind_f for a single-character key: it mirrors the real command
   after the key-name lookup and calls the same Key_ClearForPlayer;
   `make client` builds the real call. */
static void
T_Kb_Unbind_f(void)
{
	const char *k = Cmd_Argv(1);

	Key_ClearForPlayer(k[0] && !k[1] ? (unsigned char)k[0] : -1);
}

/* Key_SetBinding with a raw key number, as `bind "<0x80>" x` reached it
   when Key_StringToKeynum returned a signed char (-128 on arm64). */
static void
T_Kb_BindNum_f(void)
{
	Key_SetBinding(atoi(Cmd_Argv(1)), Cmd_Argv(2));
}

static void
kb_setup(void)
{
	Cmd_AddCommand("bind", T_Kb_Bind_f);
	Cmd_AddCommand("unbind", T_Kb_Unbind_f);
	Cmd_AddCommand("unbindall", Key_UnbindAll);
	Cmd_AddCommand("t_kb_bindnum", T_Kb_BindNum_f);
	Cmd_AddCommand("t_kb_probe", T_Kb_Probe_f);

	SZ_Clear(&cmd_text);
	defer_text_buf[0] = 0;
	Key_FreeBindings();
	probe_runs = 0;
	probe_server = 0;
}

static void
kb_teardown(void)
{
	Key_FreeBindings();
	SZ_Clear(&cmd_text);
	Cmd_RemoveCommand("bind");
	Cmd_RemoveCommand("unbind");
	Cmd_RemoveCommand("unbindall");
	Cmd_RemoveCommand("t_kb_bindnum");
	Cmd_RemoveCommand("t_kb_probe");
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

/* Key_Event's press of a key whose binding is not a +command. */
static void
kb_press(int key)
{
	if (keybindings[key] && keybindings[key][0])
	{
		Key_AddBindingText(key, keybindings[key]);
		Key_AddBindingText(key, "\n");
	}

	Cbuf_Execute();
}

/* How many keys a press would queue as the server's text. */
static int
kb_server_keys(void)
{
	int i, n = 0;

	for (i = 0; i < K_LAST; i++)
	{
		if (Key_BindingIsServer(i))
		{
			n++;
		}
	}

	return n;
}

/* The bind lines config.cfg would get now. */
static void
kb_written(char *out, size_t len)
{
	char path[MAX_OSPATH];
	size_t n;
	FILE *f;

	out[0] = 0;
	snprintf(path, sizeof(path), "%s/t_kb_written.cfg", t_tmpdir());
	f = fopen(path, "w+");
	T_REQUIRE(f != NULL);

	Key_WriteBindingLines(f);
	rewind(f);
	n = fread(out, 1, len - 1, f);
	out[n] = 0;
	fclose(f);
}

/* The player's own keys: typed, as default.cfg and config.cfg run them. */
static const char player_binds[] =
	"bind w \"t_kb_probe\"\n"
	"bind a \"+moveleft\"\n"
	"bind m \"say hello world\"\n"
	"unbind x\n";

/*
 * A server line runs the player's own config.cfg, as `exec config.cfg`
 * does, alone or after default.cfg (the order Qcommon_ExecConfigs
 * uses; a server line's `game <dir>` runs them as the player's text
 * since round 3, keybind_server_game_dir_keeps_dir_config). unbindall
 * first, with cfg_unbindall 1 (the default) or none with 0; then every
 * bind line. Every key stays the player's and what config.cfg saves is
 * what it saved before.
 */
static void
kb_server_runs_config(qboolean unbindall, qboolean defaults_first)
{
	static const char defaults[] =
		"unbindall\n"
		"bind w \"+forward\"\n"
		"bind x \"+back\"\n"
		"bind k \"kill\"\n";
	char before[4096], after[4096], config[4200];

	kb_setup();

	player_line(defaults);
	player_line(player_binds);
	kb_written(before, sizeof(before));
	T_CHECK(strstr(before, "bind w \"t_kb_probe\"\n") != NULL);

	snprintf(config, sizeof(config), "%s%s", unbindall ? "unbindall\n" : "", before);
	t_write_file("data/baseq2/t_kb_config.cfg", config, strlen(config));
	t_write_file("data/baseq2/t_kb_default.cfg", defaults, strlen(defaults));

	if (defaults_first)
	{
		server_line("exec t_kb_default.cfg\nexec t_kb_config.cfg\n");
	}
	else
	{
		server_line("exec t_kb_config.cfg\n");
	}

	if (defaults_first && !unbindall)
	{
		/* x: the player unbound it, default.cfg binds it, and a
		   config.cfg written with cfg_unbindall 0 cannot unbind it
		   again; it keeps default.cfg's binding as the server's, and
		   config.cfg still saves the player's (none) */
		T_EQ_INT(kb_server_keys(), 1);
		T_CHECK(Key_BindingIsServer('x'));
		T_EQ_STR(keybindings['x'], "+back");
	}
	else
	{
		T_EQ_INT(kb_server_keys(), 0);
	}

	kb_written(after, sizeof(after));
	T_EQ_STR(after, before);

	kb_press('w');
	T_EQ_INT(probe_runs, 1);
	T_EQ_INT(probe_server, 0);

	kb_teardown();
}

TEST(keybind_server_exec_config_unbindall_keeps_player_keys)
{
	kb_server_runs_config(true, false);
}

TEST(keybind_server_exec_config_keeps_player_keys)
{
	kb_server_runs_config(false, false);
}

TEST(keybind_server_exec_default_then_config_keeps_player_keys)
{
	kb_server_runs_config(true, true);
	kb_server_runs_config(false, true);
}

/*
 * A server line `game <dir>` on a remote client, where <dir> has a
 * config.cfg of its own that the player saved there earlier
 * (correctness round 2, B1). The directory change runs that file as the
 * player's text (Qcommon_ExecConfigs), so its binds are the player's and
 * the next write leaves it as it was: not the old directory's binds.
 */
TEST(keybind_server_game_dir_keeps_dir_config)
{
	static const char modcfg[] = "unbindall\nbind w \"+forward\"\n";
	char before[4096], after[4096];

	kb_setup();
	player_line(player_binds);
	kb_written(before, sizeof(before));
	T_CHECK(strstr(before, "bind w \"t_kb_probe\"\n") != NULL);

	t_write_file("data/t_kbmod/config.cfg", modcfg, strlen(modcfg));
	server_line("game t_kbmod\n");

	T_EQ_INT(kb_server_keys(), 0);
	T_EQ_STR(keybindings['w'], "+forward");
	kb_written(after, sizeof(after));
	T_EQ_STR(after, "bind w \"+forward\"\n");

	player_line("game \"\"\n");
	kb_teardown();
}

/* A server binds over a player's key: the press runs as the server's
   text, and config.cfg still saves the player's binding. */
TEST(keybind_server_bind_over_player_key)
{
	char before[4096], after[4096];

	kb_setup();

	player_line(player_binds);
	kb_written(before, sizeof(before));

	server_line("bind w \"t_kb_probe;t_kb_probe\"\n");
	T_EQ_STR(keybindings['w'], "t_kb_probe;t_kb_probe");
	T_CHECK(Key_BindingIsServer('w'));
	T_EQ_INT(kb_server_keys(), 1);

	kb_press('w');
	T_EQ_INT(probe_runs, 2);
	T_EQ_INT(probe_server, 2);

	kb_written(after, sizeof(after));
	T_EQ_STR(after, before);

	/* a server's unbind, or unbindall, removes nothing config.cfg saves */
	server_line("unbind a\nunbindall\n");
	kb_written(after, sizeof(after));
	T_EQ_STR(after, before);

	kb_teardown();
}

/* A server that writes the player's own binding back gives the key back
   to the player. */
TEST(keybind_server_writes_player_body_back)
{
	kb_setup();

	player_line(player_binds);
	server_line("bind w \"kill\"\n");
	T_CHECK(Key_BindingIsServer('w'));

	server_line("bind w \"t_kb_probe\"\n");
	T_CHECK(!Key_BindingIsServer('w'));

	kb_press('w');
	T_EQ_INT(probe_runs, 1);
	T_EQ_INT(probe_server, 0);

	kb_teardown();
}

/* The player rebinds a key after a server bound it: the key is the
   player's, and config.cfg saves the new binding. */
TEST(keybind_player_rebind_after_server_bind)
{
	char out[4096];

	kb_setup();

	player_line("bind w \"+forward\"\n");
	server_line("bind w \"kill\"\n");
	player_line("bind w \"t_kb_probe\"\n");

	T_CHECK(!Key_BindingIsServer('w'));
	T_EQ_INT(kb_server_keys(), 0);

	kb_press('w');
	T_EQ_INT(probe_runs, 1);
	T_EQ_INT(probe_server, 0);

	kb_written(out, sizeof(out));
	T_EQ_STR(out, "bind w \"t_kb_probe\"\n");

	kb_teardown();
}

/* The player's unbind and unbindall clear what config.cfg saves too, so
   a server's bind afterwards stays the server's and is not saved. */
TEST(keybind_player_unbind_clears_saved)
{
	char out[4096];

	kb_setup();

	player_line("bind w \"t_kb_probe\"\nbind a \"+moveleft\"\n");
	player_line("unbind w\n");
	kb_written(out, sizeof(out));
	T_EQ_STR(out, "bind a \"+moveleft\"\n");

	player_line("unbindall\n");
	kb_written(out, sizeof(out));
	T_EQ_STR(out, "");

	server_line("bind w \"t_kb_probe\"\n");
	T_CHECK(Key_BindingIsServer('w'));
	kb_written(out, sizeof(out));
	T_EQ_STR(out, "");

	kb_teardown();
}

/*
 * Every line the bind writer emits, run back through Cbuf_Execute,
 * runs exactly one bind with the same key and body (FIX166). A body
 * with a quote or a line break would end its own quoted string and
 * run the rest as a second command at the next start: the writer
 * skips it and says so.
 */
TEST(keybind_written_lines_round_trip)
{
	char out[4096];

	kb_setup();

	Key_SetBinding('h', "a\"b;t_kb_probe\"c");
	Key_SetBinding('q', "x\" ; t_kb_probe ; \"y");
	Key_SetBinding('n', "x\nt_kb_probe");
	Key_SetBinding('r', "x\rt_kb_probe");
	Key_SetBinding('f', "+forward");
	Key_SetBinding('s', "say a;b");
	Key_SetBinding('p', "t_kb_probe");

	t_console_reset();
	kb_written(out, sizeof(out));

	Key_FreeBindings();
	probe_runs = 0;
	player_line(out);

	/* reading the lines back runs no command but bind */
	T_EQ_INT(probe_runs, 0);
	T_EQ_STR(keybindings['f'], "+forward");
	T_EQ_STR(keybindings['s'], "say a;b");
	T_EQ_STR(keybindings['p'], "t_kb_probe");
	T_CHECK(keybindings['h'] == NULL || !keybindings['h'][0]);
	T_CHECK(keybindings['q'] == NULL || !keybindings['q'][0]);
	T_CHECK(keybindings['n'] == NULL || !keybindings['n'][0]);
	T_CHECK(keybindings['r'] == NULL || !keybindings['r'][0]);

	T_CONSOLE_HAS("Not saving bind for h: its body holds a quote or a line break.");
	T_CONSOLE_HAS("Not saving bind for q: its body holds a quote or a line break.");
	T_CONSOLE_HAS("Not saving bind for n: its body holds a quote or a line break.");
	T_CONSOLE_HAS("Not saving bind for r: its body holds a quote or a line break.");

	kb_teardown();
}

/* Key numbers outside keybindings[], from a server's or the player's
   line: refused, nothing allocated, nothing queued. In a child, since
   the unchecked index wrote outside the arrays. */
static void
kb_zone_totals(void)
{
	char same[] = "t_kb_zone same";

	/* the tokenizer's own allocations, the same both times */
	Cmd_TokenizeString(same, false);
	Z_Stats_f();
}

static void
kb_bad_keynums_child(void *arg)
{
	char line[64];

	(void)arg;

	kb_setup();
	player_line(player_binds);

	kb_zone_totals();
	server_line("t_kb_bindnum -128 x\n");
	server_line("t_kb_bindnum -1 x\n");
	snprintf(line, sizeof(line), "t_kb_bindnum %d x\n", K_LAST);
	server_line(line);
	player_line("t_kb_bindnum -2 x\n");
	snprintf(line, sizeof(line), "t_kb_bindnum %d x\n", K_LAST + 100);
	player_line(line);

	Key_AddBindingText(-128, "t_kb_probe\n");
	Key_AddBindingText(K_LAST, "t_kb_probe\n");
	Cbuf_Execute();
	kb_zone_totals();

	T_CHECK(probe_runs == 0);
	T_CHECK(kb_server_keys() == 0);

	kb_teardown();
}

TEST(keybind_bad_keynum_refused)
{
	char out[8192];
	const char *first, *second;
	int status;

	status = t_expect_exit(kb_bad_keynums_child, NULL, out, sizeof(out));
	T_EQ_INT(status, 0);

	/* the zone's totals before and after are the same line */
	first = strstr(out, " blocks\n");
	second = first ? strstr(first + 1, " blocks\n") : NULL;
	T_REQUIRE(first != NULL && second != NULL);

	while (first > out && first[-1] != '\n')
	{
		first--;
	}

	{
		const char *s = second;
		size_t n = strcspn(first, "\n");

		while (s > out && s[-1] != '\n')
		{
			s--;
		}

		if (strncmp(first, s, n) != 0 || s[n] != '\n')
		{
			t_fail(__FILE__, __LINE__, "a refused key number allocated:\n%s", out);
		}
	}
}

/* The Keys menu clears a key the server owns: the player saw the
   server's command and removed it, so the key goes back to the
   player's saved binding, and config.cfg keeps it. */
TEST(keybind_menu_clear_restores_player_body)
{
	char out[4096];

	kb_setup();

	player_line("bind a \"+moveleft\"\n");
	server_line("bind a \"+attack\"\n");
	T_CHECK(Key_BindingIsServer('a'));

	Key_ClearForPlayer('a');
	T_EQ_STR(keybindings['a'], "+moveleft");
	T_CHECK(!Key_BindingIsServer('a'));

	kb_written(out, sizeof(out));
	T_EQ_STR(out, "bind a \"+moveleft\"\n");

	kb_teardown();
}

/* A key the player owns clears to nothing, as before. */
TEST(keybind_menu_clear_player_key)
{
	char out[4096];

	kb_setup();

	player_line("bind a \"+moveleft\"\n");
	Key_ClearForPlayer('a');
	T_EQ_STR(keybindings['a'], "");
	T_CHECK(!Key_BindingIsServer('a'));

	kb_written(out, sizeof(out));
	T_EQ_STR(out, "");

	kb_teardown();
}

/* A server's key where the player saved nothing clears to nothing. */
TEST(keybind_menu_clear_server_key_no_player_body)
{
	kb_setup();

	server_line("bind a \"+attack\"\n");
	T_CHECK(Key_BindingIsServer('a'));

	Key_ClearForPlayer('a');
	T_EQ_STR(keybindings['a'], "");
	T_CHECK(!Key_BindingIsServer('a'));

	/* a key outside the tables is ignored */
	Key_ClearForPlayer(-1);
	Key_ClearForPlayer(K_LAST);

	kb_teardown();
}

/* The console's unbind on a key a server owns gives the key back to the
   player's saved body (FIX167), as the Keys menu does. */
TEST(keybind_console_unbind_restores_player_body)
{
	char out[4096];

	kb_setup();

	player_line("bind a \"+moveleft\"\n");
	server_line("bind a \"+attack\"\n");
	T_CHECK(Key_BindingIsServer('a'));

	player_line("unbind a\n");
	T_EQ_STR(keybindings['a'], "+moveleft");
	T_CHECK(!Key_BindingIsServer('a'));

	kb_written(out, sizeof(out));
	T_EQ_STR(out, "bind a \"+moveleft\"\n");

	kb_teardown();
}

/* A key the player owns clears to nothing. */
TEST(keybind_console_unbind_player_key)
{
	kb_setup();

	player_line("bind a \"+moveleft\"\n");
	player_line("unbind a\n");
	T_EQ_STR(keybindings['a'] ? keybindings['a'] : "", "");
	T_CHECK(!Key_BindingIsServer('a'));

	kb_teardown();
}

/*
 * FIX383: the controller autobind (Key_PadDefaultsFill, which
 * cl_keyboard.c's Key_PadAutoBind calls outside server text) judges and
 * fills the player's own bindings, what config.cfg saves: a server's
 * unbindall, which empties only the bindings in effect, never makes it
 * write the defaults over the player's pad keys. It skips a key the
 * server owns, does nothing under server text, and turns joy_autobind
 * off once a physical controller has been judged, whatever the verdict.
 */
static void
T_Kb_PadFill_f(void)
{
	Key_PadDefaultsFill(true);
}

static void
kb_pad_setup(void)
{
	kb_setup();
	Cmd_AddCommand("t_kb_padfill", T_Kb_PadFill_f);
	Cvar_Get("joy_autobind", "1", CVAR_ARCHIVE);
	Cvar_Set("joy_autobind", "1");
}

static void
kb_pad_teardown(void)
{
	Cmd_RemoveCommand("t_kb_padfill");
	Cvar_Set("joy_autobind", "1");
	kb_teardown();
}

/* How many keys of the default mapping hold their default as the
   player's own binding; *total gets the size of the mapping. */
static int
kb_pad_defaults(int *total)
{
	const char *cmd;
	int i, k, n = 0;

	for (i = 0; PadMap_Default(i, &k, &cmd); i++)
	{
		if (keybindings[k] && !strcmp(keybindings[k], cmd) && !Key_BindingIsServer(k))
		{
			n++;
		}
	}

	*total = i;
	return n;
}

/* A line binding key number k to body, as the player's or the server's. */
static void
kb_pad_bind(qboolean server, int k, const char *body)
{
	char line[256];

	snprintf(line, sizeof(line), "t_kb_bindnum %d \"%s\"\n", k, body);

	if (server)
	{
		server_line(line);
	}
	else
	{
		player_line(line);
	}
}

/* The player bound a pad key; a server's unbindall emptied the
   bindings in effect; the controller opens: config.cfg keeps what it
   saved, and joy_autobind is off. */
TEST(keybind_pad_autobind_after_server_unbindall_keeps_player)
{
	char before[4096], after[4096];
	const char *cmd;
	int k;

	kb_pad_setup();
	T_REQUIRE(PadMap_Default(0, &k, &cmd));

	player_line(player_binds);
	kb_pad_bind(false, k, "t_kb_probe");
	kb_written(before, sizeof(before));
	T_CHECK(strstr(before, "\"t_kb_probe\"\n") != NULL);

	server_line("unbindall\n");
	Key_PadDefaultsFill(true);

	kb_written(after, sizeof(after));
	T_EQ_STR(after, before);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "0");

	kb_pad_teardown();
}

/* No pad binding: every default, as the player's, and joy_autobind off.
   The touch pad (not physical) fills nothing and leaves it on; with
   joy_autobind off nothing is filled either. */
TEST(keybind_pad_autobind_fresh_gets_defaults)
{
	int total, n;

	kb_pad_setup();

	Key_PadDefaultsFill(false);
	T_EQ_INT(kb_pad_defaults(&total), 0);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "1");

	Cvar_Set("joy_autobind", "0");
	Key_PadDefaultsFill(true);
	T_EQ_INT(kb_pad_defaults(&total), 0);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "0");
	Cvar_Set("joy_autobind", "1");

	Key_PadDefaultsFill(true);
	n = kb_pad_defaults(&total);
	T_EQ_INT(total, 15);
	T_EQ_INT(n, total);
	T_EQ_INT(kb_server_keys(), 0);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "0");

	kb_pad_teardown();
}

/* One pad binding of the player's own: it stays, no default is
   filled, and joy_autobind is off all the same. */
TEST(keybind_pad_autobind_own_binding_refused)
{
	char before[4096], after[4096];
	const char *cmd;
	int k, total;

	kb_pad_setup();
	T_REQUIRE(PadMap_Default(0, &k, &cmd));

	kb_pad_bind(false, k, "t_kb_probe");
	kb_written(before, sizeof(before));

	Key_PadDefaultsFill(true);

	kb_written(after, sizeof(after));
	T_EQ_STR(after, before);
	T_EQ_STR(keybindings[k], "t_kb_probe");
	T_EQ_INT(kb_pad_defaults(&total), 0);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "0");

	kb_pad_teardown();
}

/* A key the server bound on an otherwise empty pad: the defaults fill
   the rest, and that key keeps the server's binding, as the server's. */
TEST(keybind_pad_autobind_skips_server_key)
{
	char out[4096], line[256];
	const char *cmd;
	int k, total;

	kb_pad_setup();
	T_REQUIRE(PadMap_Default(0, &k, &cmd));

	kb_pad_bind(true, k, "say hi");
	T_CHECK(Key_BindingIsServer(k));

	Key_PadDefaultsFill(true);

	T_EQ_STR(keybindings[k], "say hi");
	T_CHECK(Key_BindingIsServer(k));
	T_EQ_INT(kb_pad_defaults(&total), total - 1);

	snprintf(line, sizeof(line), "bind %s \"%s\"\n", Key_KeynumToString(k), cmd);
	kb_written(out, sizeof(out));
	T_CHECK(strstr(out, line) == NULL);
	T_CHECK(strstr(out, "say hi") == NULL);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "0");

	kb_pad_teardown();
}

/* The player has a pad key at its default and a server unbound it: the
   autobind keeps the server's unbinding (a key left unbound in effect is
   not the same as one the player left unbound), and fills the rest. */
TEST(keybind_pad_autobind_keeps_server_unbind_of_default)
{
	kb_pad_setup();
	kb_pad_bind(false, K_BTN_SOUTH, "+moveup");
	kb_pad_bind(true, K_BTN_SOUTH, "");
	T_EQ_STR(keybindings[K_BTN_SOUTH] ? keybindings[K_BTN_SOUTH] : "", "");
	Key_PadDefaultsFill(true);
	T_EQ_STR(keybindings[K_BTN_SOUTH] ? keybindings[K_BTN_SOUTH] : "", "");
	T_CHECK(Key_BindingIsServer(K_BTN_SOUTH));
	T_EQ_STR(keybindings[K_TRIG_RIGHT], "+attack");
	kb_pad_teardown();
}

/* The line of joy_autobind that config.cfg would have, "" for none. */
static void
kb_pad_saved(char *out, size_t len)
{
	char path[MAX_OSPATH], line[1024];
	FILE *f;

	out[0] = 0;
	snprintf(path, sizeof(path), "%s/t_kb_cvars.cfg", t_tmpdir());
	remove(path);
	Cvar_WriteVariables(path);
	f = fopen(path, "r");
	T_REQUIRE(f != NULL);

	while (fgets(line, sizeof(line), f))
	{
		if (!strncmp(line, "set joy_autobind ", 17))
		{
			Q_strlcpy(out, line, len);
		}
	}

	fclose(f);
}

/* TASK379: the pad was filled once and the player emptied a button. A
   server's 1 fills it no second time, and the player's 0 is saved. */
TEST(keybind_pad_autobind_own_zero_holds_under_a_servers_one)
{
	char saved[64], line[64];
	const char *cmd;
	int k, total;

	kb_pad_setup();
	T_REQUIRE(PadMap_Default(0, &k, &cmd));
	player_line("set joy_autobind 1\n");
	Key_PadDefaultsFill(true);
	T_EQ_INT(kb_pad_defaults(&total), total);
	kb_pad_saved(saved, sizeof(saved));
	T_EQ_STR(saved, "set joy_autobind \"0\"\n");

	snprintf(line, sizeof(line), "t_kb_bindnum %d \"\"\n", k);
	player_line(line);
	T_EQ_INT(kb_pad_defaults(&total), total - 1);

	server_line("set joy_autobind 1\n");
	T_CHECK(Cvar_ServerWrote("joy_autobind"));

	/* the touch pad is no reason to write */
	Key_PadDefaultsFill(false);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "1");

	Key_PadDefaultsFill(true);
	T_EQ_INT(kb_pad_defaults(&total), total - 1);
	T_CHECK(!Cvar_ServerWrote("joy_autobind"));
	kb_pad_saved(saved, sizeof(saved));
	T_EQ_STR(saved, "set joy_autobind \"0\"\n");

	kb_pad_teardown();
}

/* The other way round: no number of a server's keeps the defaults from a
   player who never had them, and the 0 after the fill is the player's. */
TEST(keybind_pad_autobind_own_one_fills_under_a_servers)
{
	static const char *const servers[] = {"0", "5"};
	char saved[64];
	int i, total;

	for (i = 0; i < 2; i++)
	{
		kb_pad_setup();
		player_line("set joy_autobind 1\n");
		server_line(va("set joy_autobind %s\n", servers[i]));
		T_CHECK(Cvar_ServerWrote("joy_autobind"));

		Key_PadDefaultsFill(true);
		T_EQ_INT(kb_pad_defaults(&total), total);
		T_CHECK(!Cvar_ServerWrote("joy_autobind"));
		kb_pad_saved(saved, sizeof(saved));
		T_EQ_STR(saved, "set joy_autobind \"0\"\n");
		kb_pad_teardown();
	}
}

/* Without a server an own number that means 0 stays as the player wrote it. */
TEST(keybind_pad_autobind_off_is_not_rewritten)
{
	int total;

	kb_pad_setup();
	player_line("set joy_autobind 0.0\n");
	Key_PadDefaultsFill(true);
	T_EQ_INT(kb_pad_defaults(&total), 0);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "0.0");
	kb_pad_teardown();
}

/* Called from a server's line, the fill does nothing. */
TEST(keybind_pad_autobind_not_under_server_text)
{
	char out[4096];
	int total;

	kb_pad_setup();

	server_line("t_kb_padfill\n");

	T_EQ_INT(kb_pad_defaults(&total), 0);
	T_EQ_INT(kb_server_keys(), 0);
	kb_written(out, sizeof(out));
	T_EQ_STR(out, "");
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "1");

	kb_pad_teardown();
}

/*
 * TASK342: each trigger of the controller's default bindings writes the
 * same rows, whatever writes them. On an empty binding table the
 * autobind writes the whole mapping and the iOS first start the touch
 * overlay's twelve keys, each key its default command as the player's
 * own; a key bound before is kept. The iOS first start is
 * Key_PadDefaultsFirstStart, which cl_keyboard.c's Key_DefaultPadBinds
 * calls on that platform after each run of the configuration files,
 * always with the same flag (TASK350).
 */
typedef enum { KB_NONE, KB_TOUCH, KB_ALL } kb_rows_t;

/* The default command of key in those rows of padmap.c, or NULL. */
static const char *
kb_default(kb_rows_t rows, int key)
{
	const int *keys;
	int i, n = PadMap_TouchKeys(&keys);

	for (i = 0; i < n && keys[i] != key; i++)
	{
	}

	return rows == KB_ALL || (rows == KB_TOUCH && i < n) ? PadMap_DefaultFor(key) : NULL;
}

/*
 * Every key against rows: a row's key holds its command as the player's
 * own, the key kept (or -1) holds kept, every other key is unbound.
 */
static void
kb_expect_rows(kb_rows_t rows, int kept, const char *kept_body)
{
	int k;

	for (k = 0; k < K_LAST; k++)
	{
		const char *want = k == kept ? kept_body : kb_default(rows, k);

		if (want)
		{
			T_REQUIRE(keybindings[k] != NULL);
			T_EQ_STR(keybindings[k], want);
		}
		else
		{
			T_EQ_STR(keybindings[k] ? keybindings[k] : "", "");
		}

		if (k != kept)
		{
			T_CHECK(!Key_BindingIsServer(k));
		}
	}
}

/* A start of its own: a new flag, and the first run of the configs. */
static void
kb_first_start(void)
{
	qboolean done = false;

	Key_PadDefaultsFirstStart(&done);
}

/* A config.cfg of that text in the game directory dir, or none (NULL). */
static void
kb_config(const char *dir, const char *text)
{
	char path[MAX_OSPATH];

	if (text)
	{
		snprintf(path, sizeof(path), "data/%s/config.cfg", dir);
		t_write_file(path, text, strlen(text));
	}
	else
	{
		snprintf(path, sizeof(path), "%s/data/%s/config.cfg", t_tmpdir(), dir);
		remove(path);
	}
}

TEST(keybind_pad_defaults_autobind_rows)
{
	kb_pad_setup();

	Key_PadDefaultsFill(true);
	kb_expect_rows(KB_ALL, -1, NULL);
	T_EQ_STR(Cvar_VariableString("joy_autobind"), "0");

	kb_pad_teardown();
}

/* A key the server bound is kept; the rest are the same rows. */
TEST(keybind_pad_defaults_autobind_keeps_bound_key)
{
	kb_pad_setup();

	kb_pad_bind(true, K_BTN_SOUTH, "say hi");
	Key_PadDefaultsFill(true);
	kb_expect_rows(KB_ALL, K_BTN_SOUTH, "say hi");
	T_CHECK(Key_BindingIsServer(K_BTN_SOUTH));

	kb_pad_teardown();
}

TEST(keybind_pad_defaults_first_start_rows)
{
	T_REQUIRE(FS_LoadFile("config.cfg", NULL) < 0);
	kb_setup();

	kb_first_start();
	kb_expect_rows(KB_TOUCH, -1, NULL);

	kb_teardown();
}

/* A key bound before is kept, its binding and its owner. */
TEST(keybind_pad_defaults_first_start_keeps_bound_key)
{
	kb_setup();

	kb_pad_bind(false, K_BTN_SOUTH, "t_kb_probe");
	kb_first_start();
	kb_expect_rows(KB_TOUCH, K_BTN_SOUTH, "t_kb_probe");
	T_CHECK(!Key_BindingIsServer(K_BTN_SOUTH));

	/* one of the two that move the selection in the inventory (TASK364) */
	Key_FreeBindings();
	kb_pad_bind(false, K_DPAD_LEFT, "t_kb_probe");
	kb_first_start();
	kb_expect_rows(KB_TOUCH, K_DPAD_LEFT, "t_kb_probe");

	Key_FreeBindings();
	kb_pad_bind(true, K_BTN_EAST, "say hi");
	kb_first_start();
	kb_expect_rows(KB_TOUCH, K_BTN_EAST, "say hi");
	T_CHECK(Key_BindingIsServer(K_BTN_EAST));

	kb_teardown();
}

/* A start with a config.cfg, even an empty one, binds nothing: the player
   left the keys unbound. The file counts wherever the game would read it:
   in baseq2, or in the directory of the mod that runs. */
TEST(keybind_pad_defaults_first_start_config_binds_nothing)
{
	kb_setup();

	kb_config("baseq2", "unbindall\n");
	kb_first_start();
	kb_config("baseq2", NULL);
	kb_expect_rows(KB_NONE, -1, NULL);

	kb_config("t_kbstart", "");
	player_line("game t_kbstart\n");
	kb_first_start();
	kb_config("t_kbstart", NULL);
	kb_expect_rows(KB_NONE, -1, NULL);

	/* the same mod without the file */
	kb_first_start();
	kb_expect_rows(KB_TOUCH, -1, NULL);

	player_line("game \"\"\n");
	kb_teardown();
}

/* The configs run again later in the same start (a game directory
   change): a key the player or a server unbound since then stays so. */
TEST(keybind_pad_defaults_first_start_runs_once)
{
	qboolean done = false;

	kb_setup();

	Key_PadDefaultsFirstStart(&done);
	T_EQ_STR(Key_PlayerBinding(K_BTN_SOUTH), "+moveup");
	T_EQ_STR(Key_PlayerBinding(K_BTN_EAST), "+movedown");

	kb_pad_bind(true, K_BTN_SOUTH, "");
	Key_ClearForPlayer(K_BTN_EAST);
	Key_PadDefaultsFirstStart(&done);
	T_EQ_STR(keybindings[K_BTN_SOUTH], "");
	T_CHECK(Key_BindingIsServer(K_BTN_SOUTH));
	T_EQ_STR(Key_PlayerBinding(K_BTN_SOUTH), "+moveup");
	T_EQ_STR(keybindings[K_BTN_EAST], "");

	/* the next start has its own flag */
	kb_first_start();
	T_EQ_STR(keybindings[K_BTN_EAST], "+movedown");

	kb_teardown();
}

/* A start that bound nothing, for its config.cfg, was the first start all
   the same: a game directory without one binds nothing later. */
TEST(keybind_pad_defaults_first_start_config_runs_once)
{
	qboolean done = false;

	kb_setup();

	kb_config("baseq2", "unbindall\n");
	Key_PadDefaultsFirstStart(&done);
	kb_config("baseq2", NULL);
	Key_PadDefaultsFirstStart(&done);
	kb_expect_rows(KB_NONE, -1, NULL);

	kb_teardown();
}

/*
 * TASK337: a key's three slots saved and put back: the binding in effect,
 * the player's own (what config.cfg saves) and the owner. A key never
 * bound (NULL, which Key_Event tells from "") is never bound again.
 */
TEST(keybind_save_and_restore_a_key)
{
	keysaved_t saved = { 0 }, none = { 0 };
	char out[4096];

	kb_setup();
	Key_SaveBinding('w', &none);
	T_CHECK(none.inuse == NULL && none.player == NULL && !none.server);
	T_EQ_STR(Key_PlayerBinding('w'), "");

	player_line("bind w \"t_kb_probe\"\n");
	server_line("bind w \"say hi\"\n");
	T_EQ_STR(Key_PlayerBinding('w'), "t_kb_probe");
	Key_SaveBinding('w', &saved);
	T_EQ_STR(saved.inuse, "say hi");
	T_EQ_STR(saved.player, "t_kb_probe");
	T_CHECK(saved.server);

	player_line("bind w \"+forward\"\n");
	T_EQ_STR(saved.inuse, "say hi");
	Key_RestoreBinding('w', &saved);
	T_EQ_STR(keybindings['w'], "say hi");
	T_CHECK(Key_BindingIsServer('w'));
	kb_written(out, sizeof(out));
	T_EQ_STR(out, "bind w \"t_kb_probe\"\n");

	Key_RestoreBinding('w', &none);
	T_CHECK(keybindings['w'] == NULL && !Key_BindingIsServer('w'));
	T_EQ_STR(Key_PlayerBinding('w'), "");

	/* a key outside the tables has none, and puts nothing anywhere */
	Key_SaveBinding(K_LAST, &saved);
	T_CHECK(saved.inuse == NULL && saved.player == NULL && !saved.server);
	Key_RestoreBinding(-1, &saved);
	Key_RestoreBinding(K_LAST, &saved);
	T_EQ_STR(Key_PlayerBinding(-1), "");
	T_EQ_STR(Key_PlayerBinding(K_LAST), "");

	Key_SaveBinding('w', &saved);
	Key_FreeSaved(&saved);
	T_CHECK(saved.inuse == NULL && saved.player == NULL && !saved.server);
	kb_teardown();
}

/* PADDEF_RESTORE, which the player asked for: a key given gets its
   default over the player's binding and a server's, a key with no default
   and a key not given stay. */
TEST(keybind_pad_defaults_restore)
{
	static const int keys[] = { K_BTN_SOUTH, K_BTN_EAST, K_PADDLE_RIGHT_1 };

	kb_setup();
	kb_pad_bind(false, K_BTN_SOUTH, "t_kb_probe");
	kb_pad_bind(true, K_BTN_EAST, "say hi");
	kb_pad_bind(false, K_PADDLE_RIGHT_1, "t_kb_probe");
	kb_pad_bind(false, K_BTN_WEST, "t_kb_probe");

	Key_PadDefaultsWrite(keys, 3, PADDEF_RESTORE, true);
	T_EQ_STR(Key_PlayerBinding(K_BTN_SOUTH), "+moveup");
	T_EQ_STR(keybindings[K_BTN_EAST], "+movedown");
	T_CHECK(!Key_BindingIsServer(K_BTN_EAST));
	T_EQ_STR(keybindings[K_PADDLE_RIGHT_1], "t_kb_probe");
	T_EQ_STR(keybindings[K_BTN_WEST], "t_kb_probe");
	kb_teardown();
}
