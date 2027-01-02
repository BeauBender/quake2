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
 * One press of a key in a menu is one answer, whether the character that it
 * types comes or not (FIX580): with text input on, as on macOS, SDL sends
 * the key and then the character, and with it off, as on iPhone, iPad, Apple
 * TV and Vision Pro in a menu, the key alone. The real menu.c
 * (test_menu_saved.c) behind the real Key_Event and Char_Event
 * (test_cbuf_lines.c), each case with the character and without. The
 * answers of the pages of saves are in test_menu_slots.c.
 *
 * =======================================================================
 */

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/qmenu.h"

void tm_Init(void);   /* menu.c's, in test_menu_saved.c */
void Key_Init(void);  /* this and the next four: cl_keyboard.c's, in test_cbuf_lines.c */
void kbd_Key_Event(int key, qboolean down, qboolean special);
void kbd_Char_Event(int key);
extern void (*kbd_menu_key)(int key);
extern char key_lines[NUM_KEY_LINES][MAXCMDLINE];
extern int edit_line;
extern qboolean stub_key_names;
extern int cmd_wait;  /* src/common/cmdparser.c */
void M_ShowMessage(const char *text);

static qboolean mp_text;   /* text input is on: the character comes too */

static void
mp_line(const char *text)
{
	Cbuf_AddText(text);
	cmd_wait = 0;
	Cbuf_Execute();
}

/* As sdl3.c hands them on: a printable key is not special, and its number is the one without Shift */
static void
mp_down(int key, int ch)
{
	kbd_Key_Event(key, true, key < 32 || key > 126);

	if (mp_text && ch)
	{
		kbd_Char_Event(ch);
	}
}

static void
mp_up(int key)
{
	kbd_Key_Event(key, false, key < 32 || key > 126);
	mp_line("");
}

static void
mp_press(int key, int ch)
{
	mp_down(key, ch);
	mp_up(key);
}

static void
mp_open(const char *page)
{
	M_ForceMenuOff();
	Key_MarkAllUp();
	mp_line(va("%s\n", page));
	T_REQUIRE(M_GetActiveMenu() != NULL);
	T_EQ_INT(cls.key_dest, key_menu);
}

static void
mp_unbind(void)
{
	for (int k = 0; k < K_LAST; k++)
	{
		Key_SetBinding(k, "");
	}
}

/* the keys of command, as a line of their numbers */
static const char *
mp_keys(const char *command)
{
	static char out[256];

	out[0] = 0;

	for (int k = 0; k < K_LAST; k++)
	{
		if (keybindings[k] && !strcmp(keybindings[k], command))
		{
			Q_strlcat(out, va("%d ", k), sizeof(out));
		}
	}

	return out;
}

static void
mp_begin(void)
{
	tm_Init();
	stub_client_cvars();
	Key_Init();
	stub_key_names = true;
	kbd_menu_key = M_Keydown;
	cls.state = ca_active;
	cls.key_dest = key_game;
	mp_unbind();
}

/* fn with the character and without, each in a program of its own; fn ends it with 7 */
static void
mp_both(void (*fn)(void *))
{
	static char out[1 << 16];

	for (int text = 0; text < 2; text++)
	{
		int status;

		mp_text = text;
		status = t_expect_exit(fn, NULL, out, sizeof(out));

		if (status != 7)
		{
			printf("%s", out);
			t_fail(__FILE__, __LINE__, "text input %s: exit status %d", text ? "on" : "off", status);
		}
	}
}

/* the rule: the key answers a menu, and the character is for a text, whatever SDL sends of the two */
TEST(menu_press_the_key_answers_and_the_character_is_for_a_text)
{
	T_CHECK(Key_IsTheAnswer(key_menu, false));
	T_CHECK(!Key_IsTheAnswer(key_menu, true));
	T_CHECK(!Key_IsTheAnswer(key_game, false));
	T_CHECK(!Key_IsTheAnswer(key_console, false));
	T_CHECK(!Key_IsTheAnswer(key_message, false));
}

/* a page that waits for a key takes the key that the game gets for the press when it is played */
static void
mp_bind_child(void *arg)
{
	static const struct { const char *page, *command; } pages[] = {
		{"menu_keys", "+attack"}, {"menu_multiplayer_keys", "score"}
	};
	static const struct { int key, ch; } keys[] = {
		{'w', 'w'}, {'w', 'W'},          /* Shift or Caps Lock is on */
		{'1', '1'}, {'1', '&'}, {'1', '!'}, {'0', ')'}, /* the top row of a US keyboard and of an AZERTY */
		{';', ';'}, {'"', '"'}, {'\'', '\''}, {'\\', '\\'}, {'/', '/'}, {'-', '_'}, {'$', '$'},
		{K_SPACE, ' '},
		{K_KP_END, '1'},                 /* the number pad types, and its key is special */
		{K_SC_SEMICOLON, 0}, {K_SC_LEFTBRACKET, 0}, /* a key with an accent, whose character is none of the game's */
		{K_UPARROW, 0}, {K_SHIFT, 0}, {K_TAB, 0}, {K_ENTER, 0}, {K_BACKSPACE, 0}, {K_DEL, 0}, {K_MOUSE2, 0}
	};

	mp_begin();

	for (int p = 0; p < (int)ARRLEN(pages); p++)
	{
		for (int i = 0; i < (int)ARRLEN(keys); i++)
		{
			char want[32];

			mp_unbind();
			mp_open(pages[p].page);
			mp_press(K_ENTER, 0);
			mp_press(keys[i].key, keys[i].ch);
			snprintf(want, sizeof(want), "%d ", keys[i].key);
			T_EQ_STR(mp_keys(pages[p].command), want);

			/* that was the answer: the next key is none */
			mp_press('x', 'x');
			T_EQ_STR(mp_keys(pages[p].command), want);
			T_EQ_INT(M_GetActiveMenu()->cursor, 0);
		}
	}

	exit(7);
}

TEST(menu_press_a_page_that_waits_binds_the_key_of_the_game)
{
	mp_both(mp_bind_child);
}

/* what "bind" refuses ends the wait, leaves the old keys and is said on the page; Esc says nothing */
static void
mp_refused(const char *page, const char *command)
{
	static const int keys[] = {'^', '~', '`', K_ESCAPE};
	const char *bar;

	for (int i = 0; i < (int)ARRLEN(keys); i++)
	{
		mp_unbind();
		Key_SetBinding('g', command);
		Key_SetBinding('h', command);
		mp_open(page);
		bar = M_GetActiveMenu()->statusbar;
		mp_press(K_ENTER, 0);
		mp_press(keys[i], keys[i] == K_ESCAPE ? 0 : keys[i]);
		T_REQUIRE(M_GetActiveMenu() != NULL);
		T_EQ_STR(mp_keys(command), va("%d %d ", 'g', 'h'));
		T_EQ_INT(strstr(M_GetActiveMenu()->statusbar, "cannot be bound") != NULL, keys[i] != K_ESCAPE);
		mp_press('x', 'x');
		T_EQ_STR(mp_keys(command), va("%d %d ", 'g', 'h'));

		/* the next question and its answer take the word away */
		mp_press(K_ENTER, 0);
		mp_press('x', 'x');
		T_EQ_STR(mp_keys(command), va("%d ", 'x'));
		T_EQ_STR(M_GetActiveMenu()->statusbar, bar);
	}
}

static void
mp_refused_child(void *arg)
{
	mp_begin();
	mp_refused("menu_keys", "+attack");
	mp_refused("menu_multiplayer_keys", "score");

	/* a page for the controller's buttons takes no key, and waits no longer */
	mp_unbind();
	mp_open("menu_buttons");
	M_GetActiveMenu()->cursor = 1;
	mp_press(K_ENTER, 0);
	mp_press('w', 'w');
	mp_press(K_BTN_WEST, 0);

	for (int k = 0; k < K_LAST; k++)
	{
		T_EQ_STR(keybindings[k], "");
	}

	exit(7);
}

TEST(menu_press_a_key_that_cannot_be_bound_is_said)
{
	mp_both(mp_refused_child);
}

/* a key held: one wait, one answer, whatever repeats */
static void
mp_held_child(void *arg)
{
	static const struct { int key, ch; } keys[] = {{'w', 'w'}, {K_BACKSPACE, 0}, {K_PGDN, 0}, {K_SPACE, ' '}};

	mp_begin();

	for (int i = 0; i < (int)ARRLEN(keys); i++)
	{
		mp_unbind();
		mp_open("menu_keys");

		for (int n = 0; n < 5; n++)
		{
			mp_down(K_ENTER, 0);
			mp_line("");
			T_EQ_STR(mp_keys("+attack"), "");
		}

		mp_up(K_ENTER);

		for (int n = 0; n < 5; n++)
		{
			mp_down(keys[i].key, keys[i].ch);
			mp_line("");
			T_EQ_STR(mp_keys("+attack"), va("%d ", keys[i].key));
		}

		mp_up(keys[i].key);
		T_EQ_STR(mp_keys("+attack"), va("%d ", keys[i].key));
	}

	exit(7);
}

TEST(menu_press_a_held_key_is_one_answer)
{
	mp_both(mp_held_child);
}

static const char *
mp_field(void)
{
	return ((const menufield_s *)M_GetActiveMenu()->items[0])->buffer;
}

/* "n" on the page that asks whether to quit, over a page whose cursor is on a text field, over the console and over a
   chat: it goes back, and its character lands nowhere, now, later or again while the key is held */
static void
mp_no_child(void *arg)
{
	static const int answers[][2] = {{'n', 'n'}, {'n', 'N'}};
	menuframework_s *page;

	mp_begin();

	for (int i = 0; i < 2; i++)
	{
		mp_open("menu_addressbook");
		page = M_GetActiveMenu();
		T_CHECK(M_TextFieldActive());
		mp_press(K_BACKSPACE, 0);
		mp_press('a', 'a');
		T_EQ_STR(mp_field(), mp_text ? "a" : "");

		mp_line("menu_quit\n");
		T_CHECK(M_GetActiveMenu() != page);
		mp_down(answers[i][0], answers[i][1]);
		T_CHECK(M_GetActiveMenu() == page);
		mp_line("");    /* a frame */
		mp_down(answers[i][0], answers[i][1]);

		if (mp_text)
		{
			kbd_Char_Event(answers[i][1]);
		}

		mp_up(answers[i][0]);
		T_CHECK(M_GetActiveMenu() == page);
		T_EQ_STR(mp_field(), mp_text ? "a" : "");

		/* the next press is the field's, also of the same key, and also where no character came for that one */
		mp_down(answers[i][0], 0);
		kbd_Char_Event(answers[i][1]);
		mp_up(answers[i][0]);
		mp_down('b', 0);
		kbd_Char_Event('b');
		kbd_Char_Event('b');
		mp_up('b');
		T_EQ_STR(mp_field(), va("%s%cbb", mp_text ? "a" : "", answers[i][1]));
		mp_press(K_BACKSPACE, 0);
		mp_press(K_BACKSPACE, 0);
		mp_press(K_BACKSPACE, 0);
		mp_press(K_BACKSPACE, 0);
	}

	/* with no connection the console is behind the menu */
	cls.state = ca_disconnected;
	mp_open("menu_quit");
	key_lines[edit_line][0] = 0;
	mp_down('n', 'n');
	T_CHECK(M_GetActiveMenu() == NULL);
	mp_down('n', 'n');
	mp_up('n');
	T_EQ_STR(key_lines[edit_line], "");
	mp_down('m', 0);
	kbd_Char_Event('m');
	T_EQ_STR(key_lines[edit_line], "m");
	exit(7);
}

TEST(menu_press_the_character_of_an_answer_lands_nowhere)
{
	mp_both(mp_no_child);
}

static void
mp_yes_child(void *arg)
{
	mp_begin();
	cls.state = ca_disconnected;
	mp_open("menu_quit");
	mp_press('x', 'x');    /* no answer */
	T_REQUIRE(M_GetActiveMenu() != NULL);
	T_EQ_INT(cls.key_dest, key_menu);
	mp_down('y', 'y');   /* it does not come back: Sys_Quit ends the program with 0 */
	exit(7);
}

TEST(menu_press_y_quits)
{
	static char out[1 << 16];

	for (int text = 0; text < 2; text++)
	{
		mp_text = text;
		T_EQ_INT(t_expect_exit(mp_yes_child, NULL, out, sizeof(out)), 0);
		T_CHECK(strstr(out, "shutting down") != NULL);
	}
}

/* what a press leaves behind: nothing where its release was lost, where another key goes down while it is held, and
   where the release of a controller's button has another number, that of its alternate layer */
static void
mp_after_child(void *arg)
{
	mp_begin();

	/* the focus went while the answer was held, and its release with it */
	mp_open("menu_quit");
	mp_down('n', 'n');
	Key_MarkAllUp();
	mp_open("menu_keys");
	mp_press(K_ENTER, 0);
	mp_press('n', 'n');
	T_EQ_STR(mp_keys("+attack"), va("%d ", 'n'));

	/* two keys at once on the page behind: the first is the answer, the second is typed */
	mp_open("menu_addressbook");
	mp_line("menu_quit\n");
	mp_down('n', 'n');
	mp_down('b', 0);
	kbd_Char_Event('b');
	mp_down('n', 0);    /* and the first repeats */
	kbd_Char_Event('n');
	mp_up('b');
	mp_up('n');
	T_EQ_STR(mp_field(), "b");

	/* Esc held closes the menu, and is no Esc of the game */
	mp_open("menu_keys");
	mp_down(K_ESCAPE, 0);
	T_CHECK(M_GetActiveMenu() == NULL);
	stub_keys.menus = 0;
	mp_down(K_ESCAPE, 0);
	mp_up(K_ESCAPE);
	T_EQ_INT(stub_keys.menus, 0);
	mp_press(K_ESCAPE, 0);
	T_EQ_INT(stub_keys.menus, 1);

	/* the button goes up while the alternate layer is on */
	mp_open("menu_quit");
	Key_SetBinding(K_BTN_EAST, "set t_mp_pad 1");
	mp_down(K_BTN_EAST, 0);
	T_CHECK(M_GetActiveMenu() == NULL);
	joy_altselector_pressed = true;
	mp_up(K_BTN_EAST);
	joy_altselector_pressed = false;
	mp_press(K_BTN_EAST, 0);
	T_EQ_STR(Cvar_VariableString("t_mp_pad"), "1");
	exit(7);
}

TEST(menu_press_leaves_nothing_behind)
{
	mp_both(mp_after_child);
}

/* any key closes a message, and does nothing else: on a page with a text field too */
static void
mp_message_child(void *arg)
{
	static const char *const pages[] = {"menu_keys", "menu_addressbook"};

	mp_begin();

	for (int i = 0; i < 2; i++)
	{
		menuframework_s *page;

		mp_open(pages[i]);
		page = M_GetActiveMenu();

		if (M_TextFieldActive())
		{
			mp_text = true;    /* iOS has it on there */
		}

		M_ShowMessage("a message");
		T_CHECK(M_BoxOpen());
		mp_press('w', 'w');
		T_CHECK(!M_BoxOpen());
		T_CHECK(M_GetActiveMenu() == page);

		if (M_TextFieldActive())
		{
			T_EQ_STR(mp_field(), "");
			mp_press('w', 'w');
			T_EQ_STR(mp_field(), "w");
		}
	}

	exit(7);
}

TEST(menu_press_any_key_closes_a_message)
{
	mp_both(mp_message_child);
}

/* a key that opens a menu from the game, held: its character answers nothing there */
static void
mp_opens_child(void *arg)
{
	mp_begin();
	M_ForceMenuOff();
	Key_SetBinding('y', "menu_quit");
	mp_down('y', 'y');
	T_CHECK(M_GetActiveMenu() == NULL);
	mp_line("");
	T_CHECK(M_GetActiveMenu() != NULL);
	mp_down('y', 'y');
	mp_down('y', 'y');
	mp_up('y');
	T_CHECK(M_GetActiveMenu() != NULL);
	exit(7);
}

TEST(menu_press_the_key_that_opens_a_menu_answers_nothing)
{
	mp_both(mp_opens_child);
}

/* the chat and the game as they were: the key runs its command, the character is the text's */
static void
mp_rest_child(void *arg)
{
	mp_begin();
	M_ForceMenuOff();
	Key_SetBinding('w', "set t_mp 1");
	mp_press('w', 'w');
	T_EQ_STR(Cvar_VariableString("t_mp"), "1");
	Cvar_Set("t_mp", "0");
	cls.key_dest = key_message;
	chat_buffer[0] = 0;
	chat_bufferlen = chat_cursorpos = 0;
	mp_press('w', 'w');
	mp_press('w', 'W');
	T_EQ_STR(chat_buffer, mp_text ? "wW" : "");
	T_EQ_STR(Cvar_VariableString("t_mp"), "0");
	exit(7);
}

TEST(menu_press_the_game_and_the_chat_are_as_they_were)
{
	mp_both(mp_rest_child);
}
