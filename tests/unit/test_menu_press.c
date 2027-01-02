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
extern char *bindnames[][2], *multiplayer_key_bindnames[][2], *controller_bindnames[][2], *controller_alt_bindnames[][2];   /* menu.c */
void keys_first_start(const char *home);   /* this and the next: test_config_kept.c */
void keys_next_start(void);
void M_ShowMessage(const char *text);

static qboolean mp_text;   /* text input is on: the character comes too */
qboolean IN_TextInputOn(void) { return mp_text; }   /* sdl3.c's */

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

/* every key of the number pad that types */
static const struct { int key, ch; } mp_pad[] = {
	{K_KP_INS, '0'}, {K_KP_END, '1'}, {K_KP_DOWNARROW, '2'}, {K_KP_PGDN, '3'}, {K_KP_LEFTARROW, '4'}, {K_KP_5, '5'},
	{K_KP_RIGHTARROW, '6'}, {K_KP_HOME, '7'}, {K_KP_UPARROW, '8'}, {K_KP_PGUP, '9'}, {K_KP_DEL, '.'}, {K_KP_SLASH, '/'},
	{K_KP_STAR, '*'}, {K_KP_MINUS, '-'}, {K_KP_PLUS, '+'}, {K_KP_EQUALS, '='}
};

/* what a key of the number pad and of the rest types, 0 for none */
static int
mp_types(int key)
{
	for (int i = 0; i < (int)ARRLEN(mp_pad); i++)
	{
		if (mp_pad[i].key == key)
		{
			return mp_pad[i].ch;
		}
	}

	return (key >= 32 && key <= 126) ? key : 0;
}

/* what "bind" refuses ends the wait, leaves the old keys and is said on the page; Esc says nothing */
static void
mp_refused(const char *page, const char *command)
{
	static const int keys[] = {'^', '~', '`', K_CONSOLE, K_ESCAPE};
	const char *bar;

	for (int i = 0; i < (int)ARRLEN(keys); i++)
	{
		mp_unbind();
		Key_SetBinding('g', command);
		Key_SetBinding('h', command);
		mp_open(page);
		bar = M_GetActiveMenu()->statusbar;
		mp_press(K_ENTER, 0);
		mp_press(keys[i], mp_types(keys[i]));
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

/* ---- every action of every page (part 2) ---- */

typedef struct
{
	const char *open;
	char *(*binds)[2];
	int first;                 /* the item of the first action */
	int enter, clear;
	int from, to;              /* the keys that the page takes */
} mp_page_t;

static const mp_page_t mp_pages[] = {
	{"menu_keys", bindnames, 0, K_ENTER, K_BACKSPACE, 1, K_JOY_FIRST_BTN},
	{"menu_multiplayer_keys", multiplayer_key_bindnames, 0, K_ENTER, K_DEL, 1, K_LAST},
	{"menu_buttons", controller_bindnames, 1, K_BTN_SOUTH, K_BTN_NORTH, K_JOY_FIRST_BTN, K_JOY_FIRST_BTN_ALT},
	{"menu_altbuttons", controller_alt_bindnames, 1, K_BTN_SOUTH, K_BTN_NORTH, K_JOY_FIRST_BTN_ALT, K_LAST},
};

/* Whether the player has such a key. The ones left out: what "bind" refuses and Esc (menu_press_a_key_that_cannot_be_bound_is_said),
   a capital letter, which no key is (test_key_layouts.c), and a number that no key has: it has no name either. Start of a
   controller is Esc, and its two numbers have none. */
static qboolean
mp_is_key(int key)
{
	const char *name = Key_KeynumToString(key);

	return name[0] && name[0] != '<' && !(key >= 'A' && key <= 'Z') && key != '^' && key != '~' && key != '`' && key != K_ESCAPE;
}

/* a key goes down or up; one of a controller's second set is the button with the one for the set held */
static void
mp_move(int key, qboolean down)
{
	joy_altselector_pressed = key >= K_JOY_FIRST_BTN_ALT;

	if (joy_altselector_pressed)
	{
		key -= K_JOY_FIRST_BTN_ALT - K_JOY_FIRST_BTN;
	}

	if (down)
	{
		mp_down(key, mp_types(key));
		mp_line("");
	}
	else
	{
		mp_up(key);
	}

	joy_altselector_pressed = false;
}

static void
mp_tap(int key)
{
	mp_move(key, true);
	mp_move(key, false);
}

static char mp_ran[1024];

/* of a button's command the number of the key, and not the time behind it */
static void
mp_record(void)
{
	const char *name = Cmd_Argv(0);
	const qboolean button = *name == '+' || *name == '-';

	Q_strlcat(mp_ran, va("[%s%s%s]", name, Cmd_Argc() > 1 ? " " : "", button ? Cmd_Argv(1) : Cmd_Args()), sizeof(mp_ran));
}

static void
mp_take(const char *name)
{
	Cmd_RemoveCommand(name);
	Cmd_AddCommand(strdup(name), mp_record);
}

/* the actions of the page, whose commands only say from now on that they ran */
static int
mp_actions(const mp_page_t *p)
{
	int n;

	mp_open(p->open);
	n = M_GetActiveMenu()->nitems - p->first;

	for (int a = 0; a < n; a++)
	{
		char name[MAX_TOKEN_CHARS];
		const menuaction_s *item = (const menuaction_s *)M_GetActiveMenu()->items[p->first + a];

		T_EQ_STR(item->generic.name, p->binds[a][1]);
		Q_strlcpy(name, p->binds[a][0], sizeof(name));
		name[strcspn(name, " ")] = 0;
		mp_take(name);

		if (*name == '+')
		{
			*name = '-';
			mp_take(name);
		}
	}

	return n;
}

/* one action: a key that did something else is bound to it, cleared, and bound again */
static void
mp_bind_twice(const mp_page_t *p, int action, int key)
{
	const char *const command = p->binds[action][0];

	Key_SetBinding(key, "t_mp_before");
	mp_open(p->open);
	M_GetActiveMenu()->cursor = p->first + action;
	mp_tap(p->enter);
	mp_tap(key);
	T_EQ_STR(mp_keys(command), va("%d ", key));
	T_EQ_STR(mp_keys("t_mp_before"), "");
	mp_tap(p->clear);
	T_EQ_STR(mp_keys(command), "");
	mp_tap(p->enter);

	/* the page for the second set takes the button without the one for the set held, too */
	if (p->from == K_JOY_FIRST_BTN_ALT)
	{
		mp_press(key - (K_JOY_FIRST_BTN_ALT - K_JOY_FIRST_BTN), 0);
	}
	else
	{
		mp_tap(key);
	}

	T_EQ_STR(mp_keys(command), va("%d ", key));
	T_EQ_STR(Key_PlayerBinding(key), command);
}

/* and in the game: one press, one release */
static void
mp_play(const mp_page_t *p, int action, int key)
{
	const char *const command = p->binds[action][0];

	T_EQ_STR(mp_keys(command), va("%d ", key));
	mp_ran[0] = 0;
	mp_move(key, true);
	T_EQ_STR(mp_ran, command[0] == '+' ? va("[%s %d]", command, key) : va("[%s]", command));
	mp_ran[0] = 0;
	mp_move(key, false);
	T_EQ_STR(mp_ran, command[0] == '+' ? va("[-%s %d]", command + 1, key) : "");
}

static void
mp_walk_child(void *arg)
{
	const mp_page_t *p = arg;
	static int keys[K_LAST];
	int nkeys = 0, n;

	keys_first_start("mp");
	tm_Init();
	kbd_menu_key = M_Keydown;
	n = mp_actions(p);
	T_CHECK(n > 0);

	for (int k = p->from; k < p->to; k++)
	{
		if (mp_is_key(k))
		{
			keys[nkeys++] = k;
		}
	}

	T_CHECK(nkeys >= n);

	/* every action in each round, with other keys, until each key had its turn */
	for (int at = 0; at < nkeys; at += n)
	{
		mp_unbind();

		for (int a = 0; a < n; a++)
		{
			mp_bind_twice(p, a, keys[(at + a) % nkeys]);
		}

		M_ForceMenuOff();
		keys_next_start();
		T_CHECK(M_GetActiveMenu() == NULL);
		cls.state = ca_active;
		cls.key_dest = key_game;

		for (int a = 0; a < n; a++)
		{
			mp_play(p, a, keys[(at + a) % nkeys]);
		}
	}

	exit(7);
}

TEST(menu_press_every_action_of_every_page)
{
	static char out[1 << 16];

	/* every number of the enum has a name that config.cfg can hold, but for the key that opens the console */
	stub_key_names = true;

	for (int k = K_BACKSPACE; k < K_JOY_FIRST_BTN; k++)
	{
		T_EQ_INT(mp_is_key(k), k != K_CONSOLE);
	}

	stub_key_names = false;

	for (int i = 0; i < 2 * (int)ARRLEN(mp_pages); i++)
	{
		int status;

		mp_text = i & 1;
		status = t_expect_exit(mp_walk_child, (void *)&mp_pages[i / 2], out, sizeof(out));

		if (status != 7)
		{
			printf("%.4000s", out);
			t_fail(__FILE__, __LINE__, "%s, text input %s: exit status %d", mp_pages[i / 2].open, mp_text ? "on" : "off", status);
		}
	}
}

/* an action has two keys: the page draws both, a second one is added, and a third takes the place of the two */
static void
mp_two_child(void *arg)
{
	char drawn[8192] = "";

	mp_begin();
	viddef.width = 640;
	viddef.height = 480;

	for (int i = 0; i < 2; i++)
	{
		const mp_page_t *p = &mp_pages[i];
		const char *const command = p->binds[0][0];

		mp_unbind();
		mp_open(p->open);
		mp_tap(K_ENTER);
		mp_tap('h');
		mp_tap(K_ENTER);
		mp_tap('g');
		T_EQ_STR(mp_keys(command), va("%d %d ", 'g', 'h'));
		stub_drawn = drawn;
		stub_drawn_size = sizeof(drawn);
		drawn[0] = 0;
		M_GetActiveMenu()->draw(M_GetActiveMenu());
		stub_drawn = NULL;
		T_CHECK(strstr(drawn, "gorh") != NULL);

		mp_tap(K_ENTER);
		mp_tap('j');
		T_EQ_STR(mp_keys(command), va("%d ", 'j'));

		/* the same key again is one key */
		mp_tap(K_ENTER);
		mp_tap('j');
		T_EQ_STR(mp_keys(command), va("%d ", 'j'));
	}

	exit(7);
}

TEST(menu_press_an_action_has_two_keys)
{
	mp_both(mp_two_child);
}

/* F1 to F12 run what they are bound to over a menu, but where a page waits for a key they are the answer. So is the key
   under Esc, which opens the console else: it cannot be bound, and the page says so. */
static void
mp_wanted_child(void *arg)
{
	mp_begin();

	for (int i = 0; i < (int)ARRLEN(mp_pages); i++)
	{
		const mp_page_t *p = &mp_pages[i];
		const char *const command = p->binds[1][0];
		const qboolean pad = p->from == K_JOY_FIRST_BTN || p->from == K_JOY_FIRST_BTN_ALT;
		menuframework_s *page;

		for (int key = K_F1; key <= K_F12; key++)
		{
			mp_unbind();
			Key_SetBinding(key, "set t_mp_f 1");
			Cvar_Set("t_mp_f", "0");
			mp_open(p->open);
			page = M_GetActiveMenu();
			page->cursor = p->first + 1;
			mp_tap(p->enter);
			mp_tap(key);
			T_EQ_STR(Cvar_VariableString("t_mp_f"), "0");
			T_EQ_STR(mp_keys(command), pad ? "" : va("%d ", key));

			/* that was the answer */
			Key_SetBinding(key, "set t_mp_f 1");
			mp_tap(key);
			T_EQ_STR(Cvar_VariableString("t_mp_f"), "1");
			T_CHECK(M_GetActiveMenu() == page);
		}

		mp_unbind();
		mp_open(p->open);
		page = M_GetActiveMenu();
		page->cursor = p->first + 1;
		mp_tap(p->enter);
		kbd_Key_Event(K_CONSOLE, true, true);
		kbd_Key_Event(K_CONSOLE, false, true);
		T_EQ_INT(cls.key_dest, key_menu);
		T_REQUIRE(M_GetActiveMenu() == page);
		T_EQ_INT(strstr(page->statusbar, "cannot be bound") != NULL, !pad);

		for (int k = 0; k < K_LAST; k++)
		{
			T_EQ_STR(keybindings[k] ? keybindings[k] : "", "");
		}

		kbd_Key_Event(K_CONSOLE, true, true);
		kbd_Key_Event(K_CONSOLE, false, true);
		T_EQ_INT(cls.key_dest, key_console);
	}

	exit(7);
}

TEST(menu_press_a_page_that_waits_has_every_key)
{
	mp_both(mp_wanted_child);
}

/* ---- keys held, and what comes in another order ---- */

static void
mp_held_out_child(void *arg)
{
	mp_begin();

	/* Esc held on a text field closes the menu, and does not open the main menu */
	mp_open("menu_addressbook");
	T_CHECK(M_TextFieldActive());
	mp_down(K_ESCAPE, 0);
	T_CHECK(M_GetActiveMenu() == NULL);
	stub_keys.menus = 0;
	mp_down(K_ESCAPE, 0);
	mp_down(K_ESCAPE, 0);
	T_EQ_INT(stub_keys.menus, 0);
	mp_up(K_ESCAPE);
	mp_press(K_ESCAPE, 0);
	T_EQ_INT(stub_keys.menus, 1);

	/* Backspace held there clears the text */
	mp_open("menu_addressbook");
	kbd_Key_Event('a', true, false);
	kbd_Char_Event('a');
	kbd_Char_Event('a');
	kbd_Char_Event('a');
	mp_up('a');

	for (int i = 0; i < 4; i++)
	{
		mp_down(K_BACKSPACE, 0);
	}

	mp_up(K_BACKSPACE);
	T_EQ_STR(((const menufield_s *)M_GetActiveMenu()->items[0])->buffer, "");

	/* a key that opens a page closes it too, and held it does not open it again */
	M_ForceMenuOff();
	Key_SetBinding(K_F5, "menu_keys");
	mp_press(K_F5, 0);
	T_REQUIRE(M_GetActiveMenu() != NULL);

	for (int n = 0; n < 4; n++)
	{
		mp_down(K_F5, 0);
		mp_line("");
		T_CHECK(M_GetActiveMenu() == NULL);
	}

	mp_up(K_F5);
	mp_press(K_F5, 0);
	T_CHECK(M_GetActiveMenu() != NULL);
	Key_SetBinding(K_F5, "");

	/* a modifier that is down when a menu closes changes no key behind it, as ever */
	mp_down(K_SHIFT, 0);
	M_ForceMenuOff();
	stub_keys.menus = 0;
	mp_press(K_ESCAPE, 0);
	T_EQ_INT(stub_keys.menus, 1);
	T_EQ_INT(cls.key_dest, key_game);
	mp_up(K_SHIFT);

	/* the key of the console held, from the menu, the game and the console, and Shift with Esc */
	for (int i = 0; i < 4; i++)
	{
		const int key = (i & 1) ? K_ESCAPE : K_CONSOLE;
		const int to = (i & 2) ? key_console : key_game;

		mp_open("menu_keys");

		if (to == key_console)
		{
			M_ForceMenuOff();
		}
		else
		{
			cls.key_dest = key_console;
		}

		stub_keys.menus = 0;

		if (key == K_ESCAPE)
		{
			mp_down(K_SHIFT, 0);
		}

		for (int n = 0; n < 4; n++)
		{
			mp_down(key, 0);
			T_EQ_INT(cls.key_dest, to);
		}

		mp_up(key);
		mp_up(K_SHIFT);
		T_EQ_INT(stub_keys.menus, 0);
		mp_press(K_CONSOLE, 0);
		T_EQ_INT(cls.key_dest, to == key_console ? key_game : key_console);
	}

	exit(7);
}

TEST(menu_press_a_held_key_does_not_come_back)
{
	mp_both(mp_held_out_child);
}

/* a message over a page whose cursor is on a text field: each key closes it and types nothing, in the order of a Mac
   and in the one of the on-screen keyboard of iOS, which lets the key go before it sends the character; and so for "n"
   on the page that asks whether to quit */
static void
mp_over_field_child(void *arg)
{
	static const int keys[] = {'w', '1', K_SPACE, K_ENTER, K_KP_ENTER, K_KP_NUMLOCK};

	mp_begin();

	for (int i = 0; i < 2 * (int)(ARRLEN(keys) + ARRLEN(mp_pad)); i++)
	{
		const int n = i / 2 - (int)ARRLEN(keys);
		const int key = n < 0 ? keys[i / 2] : mp_pad[n].key;
		menuframework_s *page;

		mp_open("menu_addressbook");
		page = M_GetActiveMenu();
		M_ShowMessage("a message");

		if (i & 1)
		{
			mp_press(key, 0);

			if (mp_text && mp_types(key))
			{
				kbd_Char_Event(mp_types(key));
			}
		}
		else
		{
			mp_press(key, mp_types(key));
		}

		T_CHECK(!M_BoxOpen());
		T_CHECK(M_GetActiveMenu() == page);
		T_EQ_STR(mp_field(), "");
	}

	mp_open("menu_addressbook");
	mp_line("menu_quit\n");
	mp_press('n', 0);
	kbd_Char_Event('n');
	T_CHECK(M_TextFieldActive());
	T_EQ_STR(mp_field(), "");

	/* the next key is typed, in that order too, and so is what comes later with no key, as a dictated word */
	mp_press('m', 0);
	kbd_Char_Event('m');
	T_EQ_STR(mp_field(), "m");
	mp_line("menu_quit\n");
	mp_press('n', 'n');
	T_EQ_STR(mp_field(), "m");
	cls.realtime += 16;
	kbd_Char_Event('d');
	T_EQ_STR(mp_field(), "md");
	exit(7);
}

TEST(menu_press_over_a_text_field_types_nothing)
{
	mp_both(mp_over_field_child);
}

/* a number typed on the number pad: with text input its keys type and do nothing else, without it they move the cursor */
static void
mp_numpad_child(void *arg)
{
	char typed[ARRLEN(mp_pad) + 1] = "";
	menuframework_s *page;

	mp_begin();
	mp_open("menu_addressbook");
	page = M_GetActiveMenu();

	if (mp_text)
	{
		for (int i = 0; i < (int)ARRLEN(mp_pad); i++)
		{
			mp_press(mp_pad[i].key, mp_pad[i].ch);
			typed[i] = mp_pad[i].ch;
			T_EQ_STR(mp_field(), typed);
			T_CHECK(M_GetActiveMenu() == page);
			T_EQ_INT(page->cursor, 0);
		}

		mp_press(K_LEFTARROW, 0);
		mp_press(K_BACKSPACE, 0);
		typed[ARRLEN(mp_pad) - 2] = typed[ARRLEN(mp_pad) - 1];
		typed[ARRLEN(mp_pad) - 1] = 0;
		T_EQ_STR(mp_field(), typed);
	}
	else
	{
		const menufield_s *f = (const menufield_s *)page->items[0];

		kbd_Key_Event('a', true, false);
		kbd_Char_Event('a');
		kbd_Char_Event('b');
		mp_up('a');
		mp_press(K_KP_LEFTARROW, 0);
		T_EQ_INT(f->cursor, 1);
		mp_press(K_KP_DEL, 0);
		T_EQ_STR(mp_field(), "a");
		mp_press(K_KP_DOWNARROW, 0);
		T_EQ_INT(page->cursor, 1);
	}

	exit(7);
}

TEST(menu_press_the_number_pad_types_or_moves)
{
	mp_both(mp_numpad_child);
}

static int mp_released;

/* what a press does may read the events: "reset to defaults" runs the lines that wait, and a level's start is one */
static void
mp_reads_release(int key)
{
	M_Keydown(key);

	if (mp_released)
	{
		mp_released = 0;
		kbd_Key_Event(key, false, true);
	}
}

static void
mp_released_child(void *arg)
{
	mp_begin();
	kbd_menu_key = mp_reads_release;
	mp_open("menu_keys");
	mp_released = 1;
	mp_down(K_ENTER, 0);
	mp_press(K_ENTER, 0);
	T_EQ_STR(mp_keys("+attack"), va("%d ", K_ENTER));
	exit(7);
}

TEST(menu_press_released_meanwhile_is_over)
{
	mp_both(mp_released_child);
}

/* a key that is down when a level ends and a demo of the attract loop plays: its release ends its action. A press
   there is Esc, which opens the menu, and no action. */
static void
mp_attract_child(void *arg)
{
	mp_begin();
	mp_take("+attack");
	mp_take("-attack");
	Key_SetBinding('w', "+attack");
	mp_ran[0] = 0;
	mp_down('w', 'w');
	mp_line("");
	T_EQ_STR(mp_ran, va("[+attack %d]", 'w'));
	cl.attractloop = true;
	mp_ran[0] = 0;
	mp_up('w');
	T_EQ_STR(mp_ran, va("[-attack %d]", 'w'));

	stub_keys.menus = 0;
	mp_ran[0] = 0;
	mp_down('w', 'w');
	mp_line("");
	T_EQ_INT(stub_keys.menus, 1);
	T_EQ_STR(mp_ran, "");
	mp_press(K_ESCAPE, 0);
	T_EQ_INT(stub_keys.menus, 2);
	exit(7);
}

TEST(menu_press_a_key_let_go_in_the_attract_loop_ends_its_action)
{
	mp_both(mp_attract_child);
}
