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

#include "test.h"

extern sizebuf_t cmd_text;      /* src/common/cmdparser.c */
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
