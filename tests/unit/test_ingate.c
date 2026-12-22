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
