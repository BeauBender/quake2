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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * The "Key:" lines of the log (FIX580, src/client/input/keylog.c): what a
 * line says, and that it names no key while something is typed. What
 * Key_Event did with a key is tested with the real one in test_cbuf_lines.c.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/keylog.h"

#define W 26	/* SDL_SCANCODE_W */

static keylog_event_t
t_w(qboolean down, int fate)
{
	keylog_event_t e = {0};

	e.down = down;
	e.scancode = W;
	e.keycode = 'w';
	e.keyboard = 7;
	e.name = "W";
	e.fate = fate;
	e.binding = "+forward";
	return e;
}

TEST(keylog_typing_is_the_console_a_chat_line_and_a_menus_text_field)
{
	T_CHECK(!KeyLog_Typing(key_game, ca_active, false));
	T_CHECK(KeyLog_Typing(key_console, ca_active, false));
	T_CHECK(KeyLog_Typing(key_message, ca_active, false));
	T_CHECK(!KeyLog_Typing(key_menu, ca_active, false));
	T_CHECK(KeyLog_Typing(key_menu, ca_active, true));
	T_CHECK(!KeyLog_Typing(key_menu, ca_disconnected, false));

	/* the console is the whole screen then, and takes the keys */
	T_CHECK(KeyLog_Typing(key_game, ca_disconnected, false));
	T_CHECK(KeyLog_Typing(key_game, ca_connecting, false));

	/* the cursor of a menu that is not open counts for nothing */
	T_CHECK(!KeyLog_Typing(key_game, ca_active, true));
}

TEST(keylog_names_a_key_only_from_a_press_outside_a_text_to_its_release)
{
	static keylog_t l;

	memset(&l, 0, sizeof(l));
	T_CHECK(KeyLog_MayName(&l, W, true, false, false));
	T_CHECK(KeyLog_MayName(&l, W, true, true, false));
	T_CHECK(KeyLog_MayName(&l, W, false, false, false));

	/* typed: the press, and a release and a repeat that come after the text was sent */
	T_CHECK(!KeyLog_MayName(&l, W, true, false, true));
	T_CHECK(!KeyLog_MayName(&l, W, true, true, false));
	T_CHECK(!KeyLog_MayName(&l, W, false, false, false));

	/* down before the text was open, up in it */
	T_CHECK(KeyLog_MayName(&l, W, true, false, false));
	T_CHECK(!KeyLog_MayName(&l, W, false, false, true));

	/* and it may again */
	T_CHECK(KeyLog_MayName(&l, W, true, false, false));

	/* a release whose press was not seen, and no number of a key */
	T_CHECK(!KeyLog_MayName(&l, W + 1, false, false, false));
	T_CHECK(!KeyLog_MayName(&l, -1, true, false, false));
	T_CHECK(!KeyLog_MayName(&l, KEYLOG_KEYS, true, false, false));
}

/* one press of W for each of the causes that FIX580 asks for */
TEST(keylog_line_of_an_event_says_what_became_of_it)
{
	static keylog_t l;
	char line[KEYLOG_LINE];
	keylog_event_t e;

	memset(&l, 0, sizeof(l));
	e = t_w(true, KEYFATE_TEXT);
	KeyLog_EventLine(line, sizeof(line), &l, &e);
	T_EQ_STR(line, "Key: down W (scancode 26, key 119), keyboard 7: lost, it was left to the character that it types, "
			"and text input is off");

	e.text = true;
	e.repeat = true;
	KeyLog_EventLine(line, sizeof(line), &l, &e);
	T_EQ_STR(line, "Key: down W (scancode 26, key 119), keyboard 7, SDL's repeat: left to the character that it types");

	e = t_w(true, KEYFATE_REPEAT);
	KeyLog_EventLine(line, sizeof(line), &l, &e);
	T_EQ_STR(line, "Key: down W (scancode 26, key 119), keyboard 7: dropped as a repeat, the game saw no release since "
			"the last press");

	e = t_w(true, KEYFATE_RUNS);
	KeyLog_EventLine(line, sizeof(line), &l, &e);
	T_EQ_STR(line, "Key: down W (scancode 26, key 119), keyboard 7: runs +forward");

	e = t_w(false, KEYFATE_ENDS);
	KeyLog_EventLine(line, sizeof(line), &l, &e);
	T_EQ_STR(line, "Key: up W (scancode 26, key 119), keyboard 7: ends +forward");

	/* of a binding the first word alone: the rest may be a password */
	e = t_w(true, KEYFATE_RUNS);
	e.binding = "rcon_password hunter2";
	KeyLog_EventLine(line, sizeof(line), &l, &e);
	T_CHECK(strstr(line, ": runs rcon_password") != NULL);
	T_CHECK(strstr(line, "hunter2") == NULL);

	/* a number SDL has no name for */
	e.name = "";
	KeyLog_EventLine(line, sizeof(line), &l, &e);
	T_CHECK(strstr(line, "Key: down no name (scancode 26,") == line);
}

/* each fate has its own words, and with text typed none of its lines tells the key */
TEST(keylog_line_names_no_key_while_something_is_typed)
{
	static keylog_t l;
	char line[KEYLOG_LINE], seen[KEYFATE_COUNT][KEYLOG_LINE];
	int fate, down, i;

	memset(&l, 0, sizeof(l));

	for (fate = 0; fate < KEYFATE_COUNT; fate++)
	{
		for (down = 1; down >= 0; down--)
		{
			keylog_event_t e = t_w(down, fate);

			e.typing = true;
			KeyLog_EventLine(line, sizeof(line), &l, &e);
			T_CHECK(strncmp(line, down ? "Key: down a key, " : "Key: up a key, ", down ? 17 : 15) == 0);
			T_CHECK(strstr(line, "W") == NULL);
			T_CHECK(strstr(line, "26") == NULL);
			T_CHECK(strstr(line, "119") == NULL);
			T_CHECK(strstr(line, "forward") == NULL);
		}

		T_CHECK(strlen(strchr(line + 4, ':')) > 2);
		strcpy(seen[fate], line);

		for (i = 0; i < fate; i++)
		{
			T_CHECK(strcmp(seen[i], line) != 0);
		}
	}
}

TEST(keylog_line_of_a_press_names_no_key_while_something_is_typed)
{
	static keylog_t l;
	char line[KEYLOG_LINE];

	memset(&l, 0, sizeof(l));
	KeyLog_PressLine(line, sizeof(line), &l, KEYPRESS_BEGAN, W, "W", false, "SDL_uikitview");
	T_EQ_STR(line, "Key: UIKit has a press of W (key code 26), began, for SDL_uikitview");
	KeyLog_PressLine(line, sizeof(line), &l, KEYPRESS_CANCELLED, W, "W", false, "SDL_uikitview");
	T_EQ_STR(line, "Key: UIKit has a press of W (key code 26), cancelled, for SDL_uikitview");
	KeyLog_PressLine(line, sizeof(line), &l, KEYPRESS_BEGAN, W, "W", true, "UITextField");
	T_EQ_STR(line, "Key: UIKit has a press of a key, began, for UITextField");
	KeyLog_PressLine(line, sizeof(line), &l, KEYPRESS_ENDED, W, "W", false, "SDL_uikitview");
	T_EQ_STR(line, "Key: UIKit has a press of a key, ended, for SDL_uikitview");
}

static const char *
t_name(int scancode)
{
	return scancode == W ? "W" : "A";
}

TEST(keylog_line_of_the_keyboards)
{
	static keylog_t l;
	static unsigned char held[KEYLOG_KEYS];
	char line[KEYLOG_LINE];
	keylog_boards_t b = {"at the start", 1, 1, 1, 0, false, false, held, t_name};

	memset(&l, 0, sizeof(l));
	memset(held, 0, sizeof(held));
	KeyLog_BoardsLine(line, sizeof(line), &l, &b);
	T_EQ_STR(line, "Key: keyboards at the start: SDL counts 1, GCKeyboard 1, SDL counts that one 1, its handler 0, "
			"text input 0, held down: none");

	/* W went down in the game, A while something was typed */
	held[W] = held[4] = 1;
	KeyLog_MayName(&l, W, true, false, false);
	KeyLog_MayName(&l, 4, true, false, true);
	b.there = b.known = b.handler = -1;
	KeyLog_BoardsLine(line, sizeof(line), &l, &b);
	T_EQ_STR(line, "Key: keyboards at the start: SDL counts 1, text input 0, held down: a key, W");
	b.typing = true;
	KeyLog_BoardsLine(line, sizeof(line), &l, &b);
	T_EQ_STR(line, "Key: keyboards at the start: SDL counts 1, text input 0, held down: a key, a key");

	/* every key at once: the line ends where its room does */
	memset(held, 1, sizeof(held));
	KeyLog_BoardsLine(line, sizeof(line), &l, &b);
	T_CHECK(strlen(line) < sizeof(line));
}
