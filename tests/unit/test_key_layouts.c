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
 * The keys of other keyboards than the US one (FIX580): the two cases of
 * IN_Update in sdl3.c that read a key and a character, cut out of it
 * (Makefile), before the real Key_Event, Char_Event and menus. Each row is
 * what SDL sends for a key, with the character behind it, as on a Mac, and
 * without. The key is bound on the page, also with Shift and with Caps Lock
 * on, and the same key does the action in the game.
 *
 * What SDL sends: an event has the key's place (scancode) and what it types
 * without Shift or Caps Lock (SDL_GetKeyFromScancode with key_event). On a
 * keyboard whose letters are not Latin it sends the US keyboard's for each
 * place (SDL_GetCurrentKeymap, "latin_letters", on by default), and on iOS
 * for every keyboard. What the keys of each layout type is what macOS's
 * UCKeyTranslate says for it.
 *
 * And the axes of a controller, cut out in the same way: the left stick is a
 * cursor key in a menu and no key in the game.
 *
 * =======================================================================
 */

#include <SDL3/SDL.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/qmenu.h"
#include "../../src/client/input/header/input.h"

void tm_Init(void);   /* menu.c's, in test_menu_saved.c */
void Key_Init(void);  /* this and the next three: cl_keyboard.c's, in test_cbuf_lines.c */
void kbd_Key_Event(int key, qboolean down, qboolean special);
void kbd_Char_Event(int key);
extern void (*kbd_menu_key)(int key);
extern qboolean stub_key_names;
extern int cmd_wait;  /* src/common/cmdparser.c */

#define IN_KeyEvent kbd_Key_Event
#define IN_CharEvent kbd_Char_Event
static int consoleKeyCode;   /* IN_Update's own, as the next five */
static qboolean left_trigger, right_trigger, left_stick[4];
static int trig_thresh = 6553;
static SDL_JoystickID touch_joy_id;
static int joystick_left_x, joystick_left_y, joystick_right_x, joystick_right_y;

#include "key_translate.inc"

static void
kl_event(SDL_Event event)
{
	switch (event.type)
	{
#include "key_events.inc"
		default:
			break;
	}
}

typedef struct
{
	const char *layout, *printed;
	SDL_Scancode scancode;
	SDL_Keycode keycode;
	const char *text, *shifted;  /* what it types, and with Shift */
	int key;                     /* the key of the game */
	const char *name;            /* as the page and config.cfg have it */
} kl_row_t;

static const kl_row_t kl_rows[] = {
	{"US", "W", SDL_SCANCODE_W, 'w', "w", "W", 'w', "w"},
	{"US", ";", SDL_SCANCODE_SEMICOLON, ';', ";", ":", ';', "SEMICOLON"},
	{"US", "'", SDL_SCANCODE_APOSTROPHE, '\'', "'", "\"", '\'', "QUOTE"},
	{"US", "\\", SDL_SCANCODE_BACKSLASH, '\\', "\\", "|", '\\', "\\"},
	{"US", "number pad 4", SDL_SCANCODE_KP_4, SDLK_KP_4, "4", "4", K_KP_LEFTARROW, "KP_LEFTARROW"},
	{"US", "number pad .", SDL_SCANCODE_KP_PERIOD, SDLK_KP_PERIOD, ".", ".", K_KP_DEL, "KP_DEL"},
	{"US", "number pad Enter", SDL_SCANCODE_KP_ENTER, SDLK_KP_ENTER, "", "", K_KP_ENTER, "KP_ENTER"},
	{"French", "1", SDL_SCANCODE_1, '1', "&", "1", '1', "1"},
	{"French", "2, e with an accent", SDL_SCANCODE_2, '2', "\xc3\xa9", "2", '2', "2"},
	{"French", "A, at the place of Q", SDL_SCANCODE_Q, 'a', "a", "A", 'a', "a"},
	{"French", "Z, at the place of W", SDL_SCANCODE_W, 'z', "z", "Z", 'z', "z"},
	{"French", "M", SDL_SCANCODE_SEMICOLON, 'm', "m", "M", 'm', "m"},
	{"French", "u with an accent", SDL_SCANCODE_APOSTROPHE, 0xf9, "\xc3\xb9", "%", K_SC_APOSTROPHE, "SC_APOSTROPHE"},
	{"French", "$", SDL_SCANCODE_RIGHTBRACKET, '$', "$", "*", '$', "DOLLAR"},
	{"French", "<", SDL_SCANCODE_NONUSBACKSLASH, '<', "<", ">", '<', "<"},
	{"German", "Z, at the place of Y", SDL_SCANCODE_Y, 'z', "z", "Z", 'z', "z"},
	{"German", "sharp s", SDL_SCANCODE_MINUS, 0xdf, "\xc3\x9f", "?", K_SC_MINUS, "SC_MINUS"},
	{"German", "u umlaut", SDL_SCANCODE_LEFTBRACKET, 0xfc, "\xc3\xbc", "\xc3\x9c", K_SC_LEFTBRACKET, "SC_LEFTBRACKET"},
	{"German", "#", SDL_SCANCODE_BACKSLASH, '#', "#", "'", '#', "#"},
	{"German, text input off", "a dead acute accent", SDL_SCANCODE_EQUALS, 0xb4, "", "", K_SC_EQUALS, "SC_EQUALS"},
	{"Spanish", "n with a tilde", SDL_SCANCODE_SEMICOLON, 0xf1, "\xc3\xb1", "\xc3\x91", K_SC_SEMICOLON, "SC_SEMICOLON"},
	{"Russian", "the letter at W", SDL_SCANCODE_W, 'w', "\xd1\x86", "\xd0\xa6", 'w', "w"},
	{"Greek", "the sign at Q", SDL_SCANCODE_Q, 'q', ";", ":", 'q', "q"},
	{"Brazilian", "' under Esc", SDL_SCANCODE_GRAVE, '\'', "'", "\"", '\'', "QUOTE"},
};

static qboolean kl_text;   /* text input is on: the character comes too */

static void
kl_key(SDL_Scancode scancode, SDL_Keycode keycode, const char *text, SDL_Keymod mod, qboolean down)
{
	SDL_Event event = {0};

	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.scancode = scancode;
	event.key.key = keycode;
	event.key.mod = mod;
	event.key.down = down;
	kl_event(event);

	if (down && kl_text && *text)
	{
		memset(&event, 0, sizeof(event));
		event.type = SDL_EVENT_TEXT_INPUT;
		event.text.text = text;
		kl_event(event);
	}

	cmd_wait = 0;
	Cbuf_Execute();
}

static void
kl_press(SDL_Scancode scancode, SDL_Keycode keycode, const char *text, SDL_Keymod mod)
{
	kl_key(scancode, keycode, text, mod, true);
	kl_key(scancode, keycode, text, mod, false);
}

static void
kl_open(const char *page)
{
	M_ForceMenuOff();

	for (int k = 0; k < K_LAST; k++)
	{
		Key_SetBinding(k, "");
	}

	Cbuf_AddText(page);
	cmd_wait = 0;
	Cbuf_Execute();
	T_REQUIRE(M_GetActiveMenu() != NULL);
}

static char kl_ran[256];

static void
kl_record(void)
{
	Q_strlcat(kl_ran, va("[%s %s]", Cmd_Argv(0), Cmd_Argv(1)), sizeof(kl_ran));
}

static void
kl_begin(void)
{
	tm_Init();
	stub_client_cvars();
	Key_Init();
	stub_key_names = true;
	kbd_menu_key = M_Keydown;
	cls.state = ca_active;
	cls.key_dest = key_game;
	Cmd_RemoveCommand("+attack");
	Cmd_RemoveCommand("-attack");
	Cmd_AddCommand("+attack", kl_record);
	Cmd_AddCommand("-attack", kl_record);
}

static void
kl_both(void (*fn)(void *))
{
	static char out[1 << 16];

	for (int text = 0; text < 2; text++)
	{
		int status;

		kl_text = text;
		status = t_expect_exit(fn, NULL, out, sizeof(out));

		if (status != 7)
		{
			printf("%.4000s", out);
			t_fail(__FILE__, __LINE__, "text input %s: exit status %d", text ? "on" : "off", status);
		}
	}
}

static void
kl_rows_child(void *arg)
{
	static const SDL_Keymod mods[] = {SDL_KMOD_NONE, SDL_KMOD_LSHIFT, SDL_KMOD_CAPS};

	kl_begin();

	for (int i = 0; i < (int)ARRLEN(kl_rows); i++)
	{
		const kl_row_t *r = &kl_rows[i];

		for (int m = 0; m < (int)ARRLEN(mods); m++)
		{
			const char *text = mods[m] ? r->shifted : r->text;
			const qboolean shift = mods[m] == SDL_KMOD_LSHIFT;

			kl_open("menu_keys\n");

			/* held since before the page waits */
			if (shift)
			{
				kl_key(SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, "", mods[m], true);
			}

			kl_press(SDL_SCANCODE_RETURN, SDLK_RETURN, "", mods[m]);
			kl_press(r->scancode, r->keycode, text, mods[m]);

			for (int k = 0; k < K_LAST; k++)
			{
				if (strcmp(keybindings[k], (k == r->key) ? "+attack" : ""))
				{
					t_fail(__FILE__, __LINE__, "%s, %s, modifiers %d: key %d has \"%s\"", r->layout, r->printed, mods[m], k, keybindings[k]);
				}
			}

			T_EQ_STR(Key_KeynumToString(r->key), r->name);
			M_ForceMenuOff();
			kl_ran[0] = 0;
			kl_key(r->scancode, r->keycode, text, mods[m], true);
			kl_key(r->scancode, r->keycode, text, mods[m], false);
			T_EQ_STR(kl_ran, va("[+attack %d][-attack %d]", r->key, r->key));

			if (shift)
			{
				kl_key(SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, "", SDL_KMOD_NONE, false);
			}
		}
	}

	exit(7);
}

TEST(layouts_the_key_that_is_bound_is_the_key_of_the_game)
{
	kl_both(kl_rows_child);
}

/* Shift or Caps Lock pressed while the page waits is the answer itself */
static void
kl_modifiers_child(void *arg)
{
	kl_begin();
	kl_open("menu_keys\n");
	kl_press(SDL_SCANCODE_RETURN, SDLK_RETURN, "", SDL_KMOD_NONE);
	kl_key(SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, "", SDL_KMOD_LSHIFT, true);
	kl_press(SDL_SCANCODE_W, 'w', "W", SDL_KMOD_LSHIFT);
	kl_key(SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, "", SDL_KMOD_NONE, false);
	T_EQ_STR(keybindings[K_SHIFT], "+attack");
	T_EQ_STR(keybindings['w'], "");
	kl_press(SDL_SCANCODE_RETURN, SDLK_RETURN, "", SDL_KMOD_NONE);
	kl_press(SDL_SCANCODE_CAPSLOCK, SDLK_CAPSLOCK, "", SDL_KMOD_CAPS);
	T_EQ_STR(keybindings[K_CAPSLOCK], "+attack");
	exit(7);
}

TEST(layouts_a_modifier_alone_is_a_key)
{
	kl_both(kl_modifiers_child);
}

/* The key under Esc is none for an action on most keyboards, and the page says so. It opens the console. Its release is
   read with Shift too, or the next press would count as held. */
static void
kl_console_child(void *arg)
{
	static const struct { SDL_Keycode keycode; const char *text; } keys[] = {
		{'`', "`"}, {'^', "^"}, {0xa7, "\xc2\xa7"}, {'@', "@"}, {'>', ">"}, {0xba, "\xc2\xba"}
	};

	kl_begin();

	for (int i = 0; i < (int)ARRLEN(keys); i++)
	{
		const menuframework_s *page;

		kl_open("menu_keys\n");
		page = M_GetActiveMenu();
		kl_press(SDL_SCANCODE_RETURN, SDLK_RETURN, "", SDL_KMOD_NONE);
		kl_press(SDL_SCANCODE_GRAVE, keys[i].keycode, keys[i].text, SDL_KMOD_NONE);
		T_REQUIRE(M_GetActiveMenu() == page);
		T_CHECK(strstr(page->statusbar, "cannot be bound") != NULL);

		/* with Caps Lock on too, and so for a key that the game does not know */
		for (int n = 0; n < 2; n++)
		{
			kl_press(SDL_SCANCODE_RETURN, SDLK_RETURN, "", SDL_KMOD_NONE);
			T_CHECK(strstr(page->statusbar, "cannot be bound") == NULL);
			kl_press(n ? SDL_SCANCODE_F19 : SDL_SCANCODE_GRAVE, n ? SDLK_F19 : keys[i].keycode, n ? "" : "~", SDL_KMOD_CAPS);
			T_REQUIRE(M_GetActiveMenu() == page);
			T_CHECK(strstr(page->statusbar, "cannot be bound") != NULL);
		}

		M_ForceMenuOff();

		/* with a modifier it opens nothing */
		kl_press(SDL_SCANCODE_GRAVE, keys[i].keycode, "~", SDL_KMOD_LSHIFT);
		T_EQ_INT(cls.key_dest, key_game);
		kl_key(SDL_SCANCODE_GRAVE, keys[i].keycode, keys[i].text, SDL_KMOD_NONE, true);
		T_EQ_INT(cls.key_dest, key_console);
		kl_key(SDL_SCANCODE_GRAVE, keys[i].keycode, keys[i].text, SDL_KMOD_LSHIFT, false);
		kl_press(SDL_SCANCODE_GRAVE, keys[i].keycode, keys[i].text, SDL_KMOD_NONE);
		T_EQ_INT(cls.key_dest, key_game);
	}

	exit(7);
}

TEST(layouts_the_key_under_esc)
{
	kl_both(kl_console_child);
}

/* a word that comes at once, as iOS completes one, is typed whole, but for what is not ASCII */
static char kl_word[] = "caf\xc3\xa9.example";

/* SDL may free the text as soon as a character of it has done something */
static void
kl_word_goes(int key)
{
	M_Keydown(key);
	memset(kl_word, 'x', sizeof(kl_word) - 1);
}

static void
kl_word_child(void *arg)
{
	SDL_Event event = {0};

	kl_begin();
	kl_open("menu_addressbook\n");
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = kl_word;
	kbd_menu_key = kl_word_goes;
	kl_event(event);
	T_EQ_STR(((const menufield_s *)M_GetActiveMenu()->items[0])->buffer, "caf.example");
	exit(7);
}

TEST(layouts_a_word_is_typed_whole)
{
	kl_both(kl_word_child);
}

/* ---- the left stick, the triggers and the D-pad of a controller ---- */

static void
kl_axis(int axis, int value)
{
	SDL_Event event = {0};

	event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
	event.gaxis.which = 7;
	event.gaxis.axis = axis;
	event.gaxis.value = value;
	kl_event(event);
	cmd_wait = 0;
	Cbuf_Execute();
}

static const struct
{
	int axis, value;
	SDL_Scancode scancode;
	SDL_Keycode keycode;
	int key, step;
} kl_ways[] = {
	{SDL_GAMEPAD_AXIS_LEFTY, -30000, SDL_SCANCODE_UP, SDLK_UP, K_UPARROW, -1},
	{SDL_GAMEPAD_AXIS_LEFTY, 30000, SDL_SCANCODE_DOWN, SDLK_DOWN, K_DOWNARROW, 1},
	{SDL_GAMEPAD_AXIS_LEFTX, -30000, SDL_SCANCODE_LEFT, SDLK_LEFT, K_LEFTARROW, 0},
	{SDL_GAMEPAD_AXIS_LEFTX, 30000, SDL_SCANCODE_RIGHT, SDLK_RIGHT, K_RIGHTARROW, 0},
};

static void
kl_cursor_key(int w, qboolean down)
{
	kl_key(kl_ways[w].scancode, kl_ways[w].keycode, "", SDL_KMOD_NONE, down);
}

/* The stick is pushed when the menu closes, and comes back in the game, the console or the chat, or not at all: the
   keyboard's cursor key loses no press and gets none, also when it is held through all of it. */
static void
kl_stick_child(void *arg)
{
	static const int dests[] = {key_game, key_console, key_message};

	kl_begin();

	for (int i = 0; i < 4 * (int)(ARRLEN(kl_ways) * ARRLEN(dests)); i++)
	{
		const int w = i / 4 % ARRLEN(kl_ways), dest = dests[i / 4 / ARRLEN(kl_ways)], key = kl_ways[w].key;
		const qboolean back = i & 1, held = (i & 2) != 0;
		menuframework_s *page;

		kl_open("menu_keys\n");
		M_ForceMenuOff();
		Key_SetBinding(key, "+attack");
		kl_ran[0] = 0;

		if (held)
		{
			kl_cursor_key(w, true);
			T_EQ_STR(kl_ran, va("[+attack %d]", key));
		}

		Cbuf_AddText("menu_keys\n");
		Cbuf_Execute();
		page = M_GetActiveMenu();
		T_REQUIRE(page != NULL);
		page->cursor = 3;

		/* each push is one step, and the way back none */
		kl_axis(kl_ways[w].axis, kl_ways[w].value);
		T_EQ_INT(page->cursor, 3 + kl_ways[w].step);
		kl_axis(kl_ways[w].axis, kl_ways[w].value / 2);
		kl_axis(kl_ways[w].axis, kl_ways[w].value);
		T_EQ_INT(page->cursor, 3 + 2 * kl_ways[w].step);
		kl_press(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE, "", SDL_KMOD_NONE);
		T_EQ_INT(cls.key_dest, key_game);
		cls.key_dest = dest;

		if (back)
		{
			kl_axis(kl_ways[w].axis, kl_ways[w].value / 3);
			kl_axis(kl_ways[w].axis, 0);
		}

		cls.key_dest = key_game;

		if (held)
		{
			kl_cursor_key(w, true);   /* repeats */
			T_EQ_STR(kl_ran, va("[+attack %d]", key));
			kl_cursor_key(w, false);
			T_EQ_STR(kl_ran, va("[+attack %d][-attack %d]", key, key));
		}

		kl_ran[0] = 0;
		kl_cursor_key(w, true);
		kl_cursor_key(w, false);
		T_EQ_STR(kl_ran, va("[+attack %d][-attack %d]", key, key));
		kl_axis(kl_ways[w].axis, 0);

		/* and the next push in a menu counts */
		Cbuf_AddText("menu_keys\n");
		Cbuf_Execute();
		T_REQUIRE((page = M_GetActiveMenu()) != NULL);
		page->cursor = 3;
		kl_axis(kl_ways[w].axis, kl_ways[w].value);
		T_EQ_INT(page->cursor, 3 + kl_ways[w].step);
		kl_axis(kl_ways[w].axis, 0);
	}

	exit(7);
}

TEST(stick_in_a_menu_holds_no_key)
{
	kl_both(kl_stick_child);
}

/* A page that waits for a key: the stick is none in the game, so it is no answer, and the page waits on. */
static void
kl_stick_waits_child(void *arg)
{
	static const struct { const char *page; int first, answer, bound; } pages[] = {
		{"menu_keys\n", 0, 'w', 'w'},
		{"menu_multiplayer_keys\n", 0, 'w', 'w'},
		{"menu_buttons\n", 1, K_BTN_WEST, K_BTN_WEST},
		{"menu_altbuttons\n", 1, K_BTN_WEST, K_BTN_WEST_ALT},
	};

	kl_begin();

	for (int i = 0; i < (int)ARRLEN(pages); i++)
	{
		menuframework_s *page;

		kl_open(pages[i].page);
		page = M_GetActiveMenu();
		page->cursor = pages[i].first;
		kl_press(SDL_SCANCODE_RETURN, SDLK_RETURN, "", SDL_KMOD_NONE);
		T_REQUIRE(M_KeyWanted());

		for (int w = 0; w < (int)ARRLEN(kl_ways); w++)
		{
			kl_axis(kl_ways[w].axis, kl_ways[w].value);
			kl_axis(kl_ways[w].axis, 0);
			T_CHECK(M_KeyWanted());
			T_EQ_INT(page->cursor, pages[i].first);
			T_EQ_STR(keybindings[kl_ways[w].key], "");
		}

		kbd_Key_Event(pages[i].answer, true, true);
		kbd_Key_Event(pages[i].answer, false, true);
		cmd_wait = 0;
		Cbuf_Execute();
		T_CHECK(!M_KeyWanted());
		T_CHECK(keybindings[pages[i].bound][0] != 0);
	}

	exit(7);
}

TEST(stick_on_a_page_that_waits_is_no_answer)
{
	kl_both(kl_stick_waits_child);
}

/* A trigger and the D-pad are keys in the game too, and let go wherever they are let go: one pull is one press. */
static void
kl_trigger_child(void *arg)
{
	static const int dests[] = {key_game, key_console, key_message};

	kl_begin();

	for (int i = 0; i < 2 * (int)ARRLEN(dests); i++)
	{
		const int key = (i & 1) ? K_DPAD_UP : K_TRIG_RIGHT;

		for (int n = 0; n < 2; n++)
		{
			if (n == 0)
			{
				kl_open("menu_keys\n");
				Key_SetBinding(key, "+attack");
			}

			kl_ran[0] = 0;

			if (i & 1)
			{
				kbd_Key_Event(key, true, true);
			}
			else
			{
				kl_axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 30000);
			}

			cmd_wait = 0;
			Cbuf_Execute();

			if (n == 0)
			{
				kl_press(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE, "", SDL_KMOD_NONE);
				T_EQ_INT(cls.key_dest, key_game);
				cls.key_dest = dests[i / 2];
			}

			if (i & 1)
			{
				kbd_Key_Event(key, false, true);
			}
			else
			{
				kl_axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
			}

			cls.key_dest = key_game;
			cmd_wait = 0;
			Cbuf_Execute();
			T_EQ_STR(kl_ran, n ? va("[+attack %d][-attack %d]", key, key) : va("[-attack %d]", key));
		}
	}

	exit(7);
}

TEST(stick_a_trigger_pulled_in_a_menu_is_pulled_again)
{
	kl_both(kl_trigger_child);
}
