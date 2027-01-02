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
 * The input gate (FIX48, src/client/input/ingate.c): what the window
 * system delivers reaches Key_Event and Char_Event, the entry points of
 * the console, the menu and the key bindings, unless a pin run is on.
 *
 * - With no pin run, every key (escape, which opens the menu; the console
 *   key; a key bound to quit), every mouse button and every character
 *   reaches the client exactly as given, in order, and the analog input
 *   is open.
 * - In a pin run (CL_PinsRun, the command-line latch) nothing reaches
 *   either entry point and the analog input is closed, so a person at
 *   the keyboard cannot open the menu, pause the demo or quit.
 *
 * - A push of the left stick in a menu moves its cursor, and in a pin run
 *   it does not (FIX580; the rest of it is in test_key_layouts.c).
 *
 * - The touch pad's Menu button (TASK335) with the touch controls off opens
 *   the menu, whatever layout the server keeps up, and ends an intermission;
 *   with them on it is Esc.
 *
 * Not proven here: the SDL glue (sdl3.c sends every key and character
 * through IN_KeyEvent and IN_CharEvent and asks IN_InputOpen in IN_Move
 * and on a focus change), see the FIX48 runbook.
 *
 * =======================================================================
 */

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/qmenu.h"
#include "../../src/client/input/header/input.h"

static void
t_deliver(void)
{
	memset(&stub_keys, 0, sizeof(stub_keys));
	IN_KeyEvent(K_ESCAPE, true, true);
	IN_KeyEvent(K_ESCAPE, false, true);
	IN_KeyEvent(K_CONSOLE, true, true);
	IN_KeyEvent('q', true, false);	/* bound to quit, say */
	IN_KeyEvent(K_MOUSE1, true, true);
	IN_KeyEvent(K_MWHEELUP, true, true);
	IN_CharEvent('a');
}

TEST(ingate_without_a_pin_run_every_event_reaches_the_client)
{
	stub_pins_run = 0;
	t_deliver();

	T_CHECK(IN_InputOpen());
	T_EQ_INT(stub_keys.n, 6);
	T_EQ_INT(stub_keys.key[0], K_ESCAPE);
	T_EQ_INT(stub_keys.down[0], 1);
	T_EQ_INT(stub_keys.key[1], K_ESCAPE);
	T_EQ_INT(stub_keys.down[1], 0);
	T_EQ_INT(stub_keys.key[2], K_CONSOLE);
	T_EQ_INT(stub_keys.key[3], 'q');
	T_EQ_INT(stub_keys.key[4], K_MOUSE1);
	T_EQ_INT(stub_keys.key[5], K_MWHEELUP);
	T_EQ_INT(stub_keys.chars, 1);
	T_EQ_INT(stub_keys.last_char, 'a');
}

TEST(ingate_in_a_pin_run_no_event_reaches_the_client)
{
	stub_pins_run = 1;
	t_deliver();

	T_CHECK(!IN_InputOpen());
	T_EQ_INT(stub_keys.n, 0);
	T_EQ_INT(stub_keys.chars, 0);

	/* the latch is read on every event: off again, open again */
	stub_pins_run = 0;
	t_deliver();
	T_CHECK(IN_InputOpen());
	T_EQ_INT(stub_keys.n, 6);
	T_EQ_INT(stub_keys.chars, 1);
}

void tm_Init(void);	/* menu.c's, in test_menu_saved.c */

static void
t_stick_child(void *arg)
{
	menuframework_s *page;

	tm_Init();
	cls.state = ca_active;
	cls.key_dest = key_game;
	M_ForceMenuOff();
	Cbuf_AddText("menu_keys\n");
	Cbuf_Execute();
	page = M_GetActiveMenu();
	T_REQUIRE(page != NULL);
	T_EQ_INT(page->cursor, 0);

	stub_pins_run = 1;
	IN_MenuKey(K_DOWNARROW);
	T_EQ_INT(page->cursor, 0);
	stub_pins_run = 0;
	IN_MenuKey(K_DOWNARROW);
	T_EQ_INT(page->cursor, 1);

	/* and only the menu gets it */
	cls.key_dest = key_console;
	IN_MenuKey(K_DOWNARROW);
	T_EQ_INT(page->cursor, 1);
	exit(7);
}

TEST(ingate_the_stick_is_a_menus_key)
{
	static char out[1 << 16];

	T_EQ_INT(t_expect_exit(t_stick_child, NULL, out, sizeof(out)), 7);
}

/* One press and release of the touch pad's Menu button; whether it counted as any key while it was down. */
static int
t_menu_button(qboolean on)
{
	int any;

	memset(&stub_keys, 0, sizeof(stub_keys));
	IN_TouchMenuKey(on, true);
	any = anykeydown;
	IN_TouchMenuKey(on, false);
	T_EQ_INT(anykeydown, 0);
	return any;
}

/* The last t_menu_button was a press and a release of Esc, and opened no menu itself. */
static int
t_was_esc(void)
{
	return stub_keys.n == 2 && stub_keys.key[0] == K_ESCAPE && stub_keys.down[0] &&
		stub_keys.key[1] == K_ESCAPE && !stub_keys.down[1] && !stub_keys.menus;
}

static void
t_in_game(int layouts)
{
	stub_pins_run = 0;
	anykeydown = 0;
	cls.key_dest = key_game;
	cls.disable_screen = 0;
	cl.frame.playerstate.stats[STAT_LAYOUTS] = 0;
	t_menu_button(false);	/* forgets a layout of an earlier test */
	cl.frame.playerstate.stats[STAT_LAYOUTS] = layouts;
}

TEST(ingate_touch_off_the_menu_opens_under_a_layout_that_never_goes)
{
	int i;

	t_in_game(1);

	/* a deathmatch intermission: Esc and any key, then the menu, and so on for as long as it is up */
	for (i = 0; i < 3; i++)
	{
		T_EQ_INT(t_menu_button(false), 1);
		T_CHECK(t_was_esc());
		T_EQ_INT(t_menu_button(false), 0);
		T_EQ_INT(stub_keys.menus, 1);
		T_CHECK(!stub_keys.down[0]);	/* no press of Esc, which would close the menu */
	}

	/* a map change sets the count to 0 while the button is down (CL_Changing_f) */
	IN_TouchMenuKey(false, true);
	T_EQ_INT(anykeydown, 1);
	anykeydown = 0;
	IN_TouchMenuKey(false, false);
	T_EQ_INT(anykeydown, 0);
	t_in_game(0);
}

TEST(ingate_touch_off_the_menu_button_is_esc_where_esc_opens_the_menu)
{
	/* a scoreboard closes on the first press; the second is Esc, and the next scoreboard starts afresh */
	t_in_game(1);
	t_menu_button(false);
	cl.frame.playerstate.stats[STAT_LAYOUTS] = 0;
	T_EQ_INT(t_menu_button(false), 0);
	T_CHECK(t_was_esc());
	cl.frame.playerstate.stats[STAT_LAYOUTS] = 2;
	t_menu_button(false);
	T_CHECK(t_was_esc());

	/* the screen is held for loading, and a menu is up: Esc each time, layout or not */
	t_in_game(1);
	cls.disable_screen = 1;
	t_menu_button(false);
	T_EQ_INT(t_menu_button(false), 0);
	T_CHECK(t_was_esc());
	cls.disable_screen = 0;
	cls.key_dest = key_menu;
	t_menu_button(false);
	T_EQ_INT(t_menu_button(false), 0);
	T_CHECK(t_was_esc());
	t_in_game(0);
}

TEST(ingate_touch_on_the_menu_button_is_esc)
{
	int i;

	t_in_game(1);

	for (i = 0; i < 3; i++)
	{
		T_EQ_INT(t_menu_button(true), 0);
		T_CHECK(t_was_esc());
	}

	/* switched on after a first press: the next is Esc still */
	t_menu_button(false);
	T_EQ_INT(t_menu_button(true), 0);
	T_CHECK(t_was_esc());
	t_in_game(0);
}

TEST(ingate_in_a_pin_run_the_menu_button_is_dropped)
{
	int i;

	t_in_game(1);
	stub_pins_run = 1;

	for (i = 0; i < 3; i++)
	{
		T_EQ_INT(t_menu_button(false), 0);
		T_EQ_INT(stub_keys.n, 0);
		T_EQ_INT(stub_keys.menus, 0);
	}

	t_in_game(0);
}

/*
 * FIX457: a key that is read while a server's line runs is the player's. The client reads the keyboard between
 * two sounds of a server's "precache" (CL_RegisterSounds, IN_Update); t_ig_load stands in for that line. What
 * Key_Event does with the key is ig_key: it queues the binding (keybind.c's own function), a line typed at the
 * console, or writes a setting as a menu item does.
 */
static enum { IG_BINDING, IG_CONSOLE, IG_MENU, IG_ERROR } ig_does;
static int ig_ran, ig_char;
static const char *ig_typed;

static void IgOnly_f(void) { ig_ran++; }
static void IgBind_f(void) { Key_SetBinding('g', Cmd_Argv(1)); }   /* "bind", which cl_keyboard.c has */

static void
ig_key(int key)
{
	switch (ig_does)
	{
		case IG_BINDING:
			Key_AddBindingText(key, keybindings[key]);
			Key_AddBindingText(key, "\n");
			break;
		case IG_CONSOLE:
			Cbuf_AddText(ig_typed);
			break;
		case IG_MENU:
			Cvar_SetByPlayer("t_ig_menu", "2");
			Cvar_Set("t_ig_carried", "2");
			break;
		case IG_ERROR:
			Com_Error(ERR_DROP, "in a key");
	}
}

/* the line that loads: the keyboard is read, and then the line goes on as whose it was */
static void
IgLoad_f(void)
{
	stub_key_does = ig_key;

	if (ig_char)
	{
		IN_CharEvent('g');
	}
	else
	{
		IN_KeyEvent('g', true, false);
	}

	stub_key_does = NULL;
	Cvar_Set("t_ig_after", ig_char ? "2" : "3");
}

static void
ig_line(qboolean server, const char *text)
{
	(server ? Cbuf_AddServerText : Cbuf_AddText)(text);
	Cbuf_Execute();
}

static void
ig_setup(void)
{
	stub_pins_run = 0;
	ig_ran = 0;

	if (!Cmd_Exists("t_ig_load"))
	{
		Cmd_AddCommand("t_ig_load", IgLoad_f);
		Cmd_AddCommand("t_ig_bind", IgBind_f);
		Cmd_AddPlayerCommand("t_ig_only", IgOnly_f, "t_ig_only: refused.\n");
	}

	Cvar_Get("t_ig_menu", "0", CVAR_ARCHIVE);
	Cvar_Get("t_ig_carried", "0", CVAR_ARCHIVE);
	Cvar_Get("t_ig_after", "0", CVAR_ARCHIVE);
	ig_line(false, "t_ig_bind; alias t_ig_alias; set t_ig_menu 0; set t_ig_carried 0; set t_ig_after 0\n");
}

TEST(ingate_a_key_during_a_servers_line_is_the_players)
{
	for (ig_char = 0; ig_char < 2; ig_char++)
	{
		/* a binding: a command that is for the player only runs */
		ig_setup();
		ig_does = IG_BINDING;
		Key_SetBinding('g', "t_ig_only");
		ig_line(true, "t_ig_load\n");
		T_EQ_INT(ig_ran, 1);

		/* the rest of the line that loads is that server's still */
		T_EQ_INT(Cvar_ServerWrote("t_ig_after"), TEXT_SERVER);

		/* a line typed at the console */
		ig_setup();
		ig_does = IG_CONSOLE;
		ig_typed = "t_ig_only\n";
		ig_line(true, "t_ig_load\n");
		T_EQ_INT(ig_ran, 1);

		/* a menu item: what the player chose is theirs, and what the item only carries along is not */
		ig_setup();
		ig_does = IG_MENU;
		ig_line(true, "set t_ig_menu 1\n");
		ig_line(true, "set t_ig_carried 1\n");
		ig_line(true, "t_ig_load\n");
		T_EQ_STR(Cvar_VariableString("t_ig_menu"), "2");
		T_CHECK(!Cvar_ServerWrote("t_ig_menu"));
		T_CHECK(Cvar_ServerWrote("t_ig_carried"));
	}

	ig_char = 0;
}

/* what a server wrote is the server's, also when the player's key uses it then */
TEST(ingate_a_key_during_a_servers_line_leaves_the_servers_text)
{
	/* a binding of a server's */
	ig_setup();
	ig_does = IG_BINDING;
	ig_line(true, "t_ig_bind t_ig_only\n");
	ig_line(true, "t_ig_load\n");
	T_EQ_INT(ig_ran, 0);
	Key_ClearForPlayer('g');

	/* an alias and a value of a server's, in the player's binding */
	ig_setup();
	ig_line(true, "alias t_ig_alias t_ig_only\n");
	Key_SetBinding('g', "t_ig_alias");
	ig_line(true, "t_ig_load\n");
	T_EQ_INT(ig_ran, 0);

	ig_setup();
	ig_line(true, "set t_ig_carried t_ig_only\n");
	Key_SetBinding('g', "vstr t_ig_carried");
	ig_line(true, "t_ig_load\n");
	T_EQ_INT(ig_ran, 0);
	Key_SetBinding('g', "$t_ig_carried");
	ig_line(true, "t_ig_load\n");
	T_EQ_INT(ig_ran, 0);

	/* an error in what the key does ends the server's line too: the next line is the player's, one of its own */
	ig_setup();
	ig_does = IG_ERROR;
	T_EXPECT_DROP(ig_line(true, "t_ig_load\n"));
	stub_key_does = NULL;
	T_CHECK(!Cbuf_ExecutingServerText() && !Cmd_ExecutingLine());
	ig_line(false, "t_ig_only\n");
	T_EQ_INT(ig_ran, 1);
	ig_line(true, "t_ig_only\n");
	T_EQ_INT(ig_ran, 1);
	ig_line(false, "t_ig_bind; alias t_ig_alias\n");
}

/* The menu that the touch pad's button opens under a layout is the player's, also when a server's line, one that
   loads, reads the pad: as the server's it would take no key at first (FIX523). */
static void
IgMenu_f(void)
{
	T_EQ_INT(t_menu_button(false), 1);
	T_EQ_INT(t_menu_button(false), 0);
	T_EQ_INT(stub_keys.menus, 1);
	T_EQ_INT(stub_keys.menu_whose, TEXT_PLAYER);
	T_EQ_INT(Cbuf_ExecutingServerText(), TEXT_SERVER);
	ig_ran++;
}

TEST(ingate_the_menu_buttons_menu_is_the_players)
{
	ig_setup();
	Cmd_AddCommand("t_ig_menu_button", IgMenu_f);
	t_in_game(1);
	ig_line(true, "t_ig_menu_button\n");
	T_EQ_INT(ig_ran, 1);
	Cmd_RemoveCommand("t_ig_menu_button");
	t_in_game(0);
}
