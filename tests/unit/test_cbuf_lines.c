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
 * A full command buffer takes a line whole or not at all, and never ends
 * the game (FIX487).
 *
 * Every case fills the buffer with text of a server, so that a chosen
 * number of bytes stays free, for each number from none to more than the
 * line needs. A server's `wait` keeps the text there. Then a caller
 * queues its line, and the player's next line comes when there is room
 * again. t_cl prints who runs it and with which arguments, t_cl_po is
 * player-only, and both stand inside quotes or in a chat message only: a
 * line that lost a piece shows as another line, or as t_cl_po's run.
 *
 * cl_keyboard.c is included whole, so that the console, the chat and the
 * keys are the real ones. Its functions that stub_client_full.c stubs
 * get another name, and this file is built with -fcommon (Makefile), so
 * its variables are the ones of the other stubs.
 *
 * =======================================================================
 */

#include "test.h"
#include "stub_client.h"

#define Key_Event kbd_Key_Event
#define Char_Event kbd_Char_Event
#define Key_KeynumToString kbd_Key_KeynumToString
#define Key_ReadConsoleHistory kbd_Key_ReadConsoleHistory
#define Key_WriteConsoleHistory kbd_Key_WriteConsoleHistory
#define Key_WriteBindings kbd_Key_WriteBindings
#define M_Keydown kbd_M_Keydown   /* the real one is in test_menu_saved.c */

#include "../../src/client/cl_keyboard.c"

extern sizebuf_t cmd_text;      /* src/common/cmdparser.c */
extern char defer_text_buf[];   /* src/common/cmdparser.c */
extern int cmd_wait;            /* src/common/cmdparser.c */

/* of src/server, whose header does not go with the client's */
void SV_Nextserver(void);
void SV_GameAddCommandString(const char *text);

#define UNREACHED t_fail(__FILE__, __LINE__, "%s is an empty stub and was called", __func__)

/* what cl_keyboard.c calls and nothing else in the suite defines */
int abort_cinematic;
qboolean joy_altselector_pressed;
qboolean touch_in_use;
gamepad_labels_t joy_current_lbls;
void (*kbd_menu_key)(int key);   /* a test with real menus (test_menu_press.c) has menu.c's here */
void M_Keydown(int key) { if (kbd_menu_key) { kbd_menu_key(key); } else { UNREACHED; } }

#define MSG_FULL "No room in the command buffer, not run: "
#define QUOTED "\"c; t_cl_po; d\""
#define NEXT "t_cl \"n; t_cl_po; m\""

/* what ran, in order */
static char ran[8192];

/* of a button's command only the key number, not the time behind it */
static void
T_Cl_f(void)
{
	const char *name = Cmd_Argv(0);

	Q_strlcat(ran, va("%c[%s%s%s]", Cbuf_ExecutingServerText() ? 'S' : 'P',
			name, Cmd_Argc() > 1 ? " " : "",
			(*name == '+' || *name == '-') ? Cmd_Argv(1) : Cmd_Args()), sizeof(ran));
}

static void
ln_command(const char *name)
{
	Cmd_RemoveCommand(name);
	Cmd_AddCommand(name, T_Cl_f);
}

/* the front of a server's text, put before what waits (ln_fill) */
static char front[40000];

static void
T_ClFront_f(void)
{
	Cbuf_InsertText(front);
}

static void
ln_setup(void)
{
	ln_command("t_cl");
	ln_command("+t_cl");
	ln_command("-t_cl");
	ln_command("say");
	ln_command("say_team");
	Cmd_RemoveCommand("t_cl_front");
	Cmd_AddCommand("t_cl_front", T_ClFront_f);
	Cmd_RemoveCommand("t_cl_po");
	Cmd_AddPlayerCommand("t_cl_po", T_Cl_f, "refused");
	SZ_Clear(&cmd_text);
	defer_text_buf[0] = 0;
	cmd_wait = 0;
}

/* Fills the buffer with a server's text so that room bytes stay free:
   a line that runs, a comment, a wait, and a line that has to be there
   still when the wait is over. In two steps, because Cbuf_AddText never
   fills the last byte. */
#define FILL_TAIL "\nwait\nt_cl last\n"

static void
ln_fill(int room)
{
	char cmd[] = "t_cl_front";
	int len = cmd_text.maxsize - room - cmd_text.cursize - (int)strlen(FILL_TAIL);

	Cbuf_AddServerText(FILL_TAIL);
	memset(front, 'x', len);
	memcpy(front, "t_cl first\n//", 13);
	front[len] = '\0';
	Cmd_ExecuteServerString(cmd);
	T_EQ_INT(cmd_text.maxsize - cmd_text.cursize, room);
}

/* Runs what waits, over the end of every wait. */
static void
ln_run(void)
{
	do
	{
		cmd_wait = 0;
		Cbuf_Execute();
	}
	while (cmd_text.cursize > 0);

	cmd_wait = 0;
}

/* the lines of the console that say that something was not run */
static int
ln_refusals(void)
{
	const char *p = t_console();
	int n = 0;

	while ((p = strstr(p, MSG_FULL)) != NULL)
	{
		n++;
		p++;
	}

	return n;
}

/* The callers: each queues one line, as the engine does. */
static void
by_console(const char *text)
{
	Q_strlcpy(key_lines[edit_line], text, MAXCMDLINE);
	Key_Console(K_ENTER);
}

static void
by_chat(const char *text)
{
	chat_team = false;
	Q_strlcpy(chat_buffer, text, sizeof(chat_buffer));
	Key_Message(K_ENTER);
}

static void
by_team_chat(const char *text)
{
	chat_team = true;
	Q_strlcpy(chat_buffer, text, sizeof(chat_buffer));
	Key_Message(K_ENTER);
}

static void
by_key(const char *text)
{
	Key_SetBinding('g', (char *)text);
	kbd_Key_Event('g', true, true);
	keydown['g'] = false;
	key_repeats['g'] = 0;
}

static void
T_ClBind_f(void)
{
	Key_SetBinding('h', "t_cl " QUOTED);
}

static void
by_server_key(const char *text)
{
	/* static: Cmd_AddCommand keeps the pointer */
	static char cmd[] = "t_cl_bind";

	Cmd_RemoveCommand(cmd);
	Cmd_AddCommand(cmd, T_ClBind_f);
	Cmd_ExecuteServerString(cmd);
	T_CHECK(Key_BindingIsServer('h'));
	kbd_Key_Event('h', true, true);
	keydown['h'] = false;
	key_repeats['h'] = 0;
}

static void
by_key_release(const char *text)
{
	Key_SetBinding('g', (char *)text);
	keydown['g'] = true;
	kbd_Key_Event('g', false, true);
}

static void
by_cmd_packet(const char *text)
{
	netadr_t loopback;

	memset(&loopback, 0, sizeof(loopback));
	loopback.type = NA_LOOPBACK;
	Netchan_OutOfBandPrint(NS_SERVER, loopback, "cmd\n%s", text);
	CL_ReadPackets();
}

static void
by_nextserver(const char *text)
{
	Cvar_Set("nextserver", (char *)text);
	SV_Nextserver();
}

static void
by_command_line(const char *text)
{
	static char arg[256];
	static char *argv[] = { "yq2test", arg };

	Com_sprintf(arg, sizeof(arg), "+%s", text);
	COM_InitArgv(2, argv);
	Cbuf_AddLateCommands();
}

static void
by_game(const char *text)
{
	SV_GameAddCommandString(va("%s\n", text));
}

static const struct
{
	const char *name;
	void (*queue)(const char *text);
	const char *text;
	const char *line; /* what goes into the buffer, without its line end */
	char source;      /* whose text it is: 'P' or 'S' */
	int time;         /* bytes that the time behind the line can take */
	const char *said; /* what the message names in place of the text */
	qboolean first;   /* it goes in front of what waits (FIX486) */
} callers[] = {
	{ "console", by_console, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "console, slash", by_console, "/t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "chat", by_chat, "c; t_cl_po; d", "say " QUOTED, 'P' },
	{ "chat that is a command", by_chat, "t_cl_po", "say \"t_cl_po\"", 'P' },
	{ "chat of one letter", by_chat, "x", "say \"x\"", 'P' },
	{ "team chat", by_team_chat, "c; t_cl_po; d", "say_team " QUOTED, 'P' },
	{ "team chat that is a command", by_team_chat, "t_cl_po", "say_team \"t_cl_po\"", 'P' },
	{ "key", by_key, "t_cl " QUOTED, "t_cl " QUOTED, 'P', 0, "the binding of g" },
	{ "key of a server", by_server_key, NULL, "t_cl " QUOTED, 'S', 0, "the binding of h" },
	{ "button", by_key, "+t_cl", "+t_cl 103", 'P', 11, "the binding of g" },
	{ "button released", by_key_release, "+t_cl", "-t_cl 103", 'P', 11, "the binding of g" },
	{ "cmd packet", by_cmd_packet, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "nextserver", by_nextserver, "t_cl " QUOTED, "t_cl " QUOTED, 'P', 0, NULL, true },
	{ "command line", by_command_line, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "game", by_game, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
};

/* One caller at every amount of room: its line runs as it does alone, or
   nothing of it does and the console says so once. What waited runs, and
   so does the next line, as it does alone. */
static void
callers_child(void *arg)
{
	const int c = *(const int *)arg;
	const int need = (int)strlen(callers[c].line) + 1;
	const int rooms = need + callers[c].time + 8;
	static byte inbuf[MAX_MSGLEN];
	char want[1024];
	int room, badrun = 0, badsaid = 0, badname = 0;

	t_console_rearm();
	NET_Config(false);
	SZ_Init(&net_message, inbuf, sizeof(inbuf));
	stub_client_cvars();
	cls.state = ca_active;
	cls.key_dest = key_game;

	for (room = 0; room < rooms; room++)
	{
		qboolean fits;
		int refusals;

		ln_setup();
		ln_fill(room);
		t_console_reset();
		callers[c].queue(callers[c].text);
		refusals = ln_refusals();

		/* a binding can hold a password: only its key is named (FIX491) */
		if (refusals && callers[c].said &&
			strcmp(strstr(t_console(), MSG_FULL), va(MSG_FULL "%s\n", callers[c].said)) && !badname++)
		{
			t_fail(__FILE__, __LINE__, "%s, %d bytes free: the console names %s, want %s",
				callers[c].name, room, t_console(), callers[c].said);
		}

		/* only a text in front of the others can take the last byte */
		fits = (room + callers[c].first > need) && (room > need + callers[c].time || !refusals);

		ran[0] = '\0';
		Cbuf_Execute();              /* up to the wait */
		T_CHECK(cmd_text.cursize > 0);

		if (callers[c].source == 'S')
		{
			Cbuf_AddServerText(NEXT "\n");
		}
		else
		{
			by_console(NEXT);
		}

		ln_run();

		Com_sprintf(want, sizeof(want), "%c[%s]", callers[c].source, callers[c].line);

		if (!fits)
		{
			want[0] = '\0';
		}

		if (callers[c].first)
		{
			Q_strlcat(want, "S[t_cl first]S[t_cl last]", sizeof(want));
		}
		else
		{
			char line[sizeof(want)];

			Q_strlcpy(line, want, sizeof(line));
			Com_sprintf(want, sizeof(want), "S[t_cl first]S[t_cl last]%s", line);
		}

		Q_strlcat(want, va("%c[%s]", callers[c].source, NEXT), sizeof(want));

		if (strcmp(ran, want) && !badrun++)
		{
			t_fail(__FILE__, __LINE__, "%s, %d bytes free: ran %s, want %s",
				callers[c].name, room, ran, want);
		}

		if (refusals != !fits && !badsaid++)
		{
			t_fail(__FILE__, __LINE__, "%s, %d bytes free: %d messages, want %d",
				callers[c].name, room, refusals, !fits);
		}
	}

	if (badrun || badsaid)
	{
		t_fail(__FILE__, __LINE__, "%s: other text ran at %d and the messages are wrong at %d of %d amounts of room",
			callers[c].name, badrun, badsaid, rooms);
	}
}

static void
ln_child(void (*fn)(void *), void *arg, const char *name)
{
	char out[8192];
	int status = t_expect_exit(fn, arg, out, sizeof(out));

	if (status != 0)
	{
		printf("%s", out);
		t_fail(__FILE__, __LINE__, "%s: exit status %d", name, status);
	}
}

TEST(cbuf_lines_whole_or_not_at_all)
{
	int i;

	for (i = 0; i < (int)(sizeof(callers) / sizeof(callers[0])); i++)
	{
		ln_child(callers_child, &i, callers[i].name);
	}
}

/* What puts a text in front of what waits: the text, with its line end. */
#define PAD "ppppppppppppppppppppppppppppppppppppppppppppppppp"
#define BODY "t_cl a; t_cl b; //" PAD

static void
T_ClInsert_f(void)
{
	Cbuf_InsertText(BODY "\n");
}

static const struct
{
	const char *name;
	const char *line; /* the player's line that does it */
	const char *said; /* what the message names when it does not fit */
} inserts[] = {
	{ "alias", "t_cl_al\n", "t_cl_al\n" },
	{ "vstr", "vstr t_cl_var\n", "vstr t_cl_var\n" },
	{ "exec", "exec t_cl.cfg\n", "t_cl.cfg (none of its settings were loaded)\n" },
	{ "insert", "t_cl_ins\n", BODY "\n" },
};

/* One of them at every amount of room: its text runs in front of what
   waits, or nothing of it does and the console names it once. What waits
   runs both times, and the engine goes on. */
static void
inserts_child(void *arg)
{
	const int c = *(const int *)arg;
	const int grows = (int)strlen(BODY "\n") - (int)strlen(inserts[c].line);
	char kept[128];
	int room;

	t_console_rearm();
	t_write_file("data/baseq2/t_cl.cfg", BODY, strlen(BODY));
	Cvar_Set("t_cl_var", BODY);
	Cmd_AddCommand("t_cl_ins", T_ClInsert_f);
	Cbuf_AddText("alias t_cl_al \"" BODY "\"\n");
	Cbuf_Execute();
	Com_sprintf(kept, sizeof(kept), "%st_cl kept\n", inserts[c].line);

	for (room = 0; room < grows + 8; room++)
	{
		const qboolean fits = room >= grows;

		ln_setup();
		ln_fill(room + (int)strlen(kept));
		Cbuf_InsertText(kept);
		T_EQ_INT(cmd_text.maxsize - cmd_text.cursize, room);
		t_console_reset();
		ran[0] = '\0';
		ln_run();
		T_EQ_STR(ran, fits ? "P[t_cl a]P[t_cl b]P[t_cl kept]S[t_cl first]S[t_cl last]" :
			"P[t_cl kept]S[t_cl first]S[t_cl last]");
		T_EQ_INT(ln_refusals(), !fits);

		if (!fits)
		{
			T_CONSOLE_HAS(va(MSG_FULL "%s", inserts[c].said));
		}
	}
}

TEST(cbuf_insert_that_does_not_fit_keeps_what_waits)
{
	int i;

	for (i = 0; i < (int)(sizeof(inserts) / sizeof(inserts[0])); i++)
	{
		ln_child(inserts_child, &i, inserts[i].name);
	}
}

/* The largest file that exec takes: with its line end it fills an empty
   buffer. One byte more is refused by name, and the next line runs. */
static void
exec_child(void *arg)
{
	static char file[40000];
	int over;

	t_console_rearm();
	memset(file, 'x', sizeof(file));
	memcpy(file, "t_cl a\n//", 9);

	for (over = 0; over < 2; over++)
	{
		ln_setup();
		t_write_file("data/baseq2/t_cl.cfg", file, cmd_text.maxsize - 1 + over);
		t_console_reset();
		ran[0] = '\0';
		Cbuf_AddText("exec t_cl.cfg\n");
		ln_run();
		by_console("t_cl b");
		ln_run();
		T_EQ_STR(ran, over ? "P[t_cl b]" : "P[t_cl a]P[t_cl b]");
		T_EQ_INT(ln_refusals(), over);
	}

	T_CONSOLE_HAS(MSG_FULL "t_cl.cfg (none of its settings were loaded)\n");
}

TEST(cbuf_exec_of_a_file_as_large_as_the_buffer)
{
	ln_child(exec_child, NULL, "exec");
}

/* What a level change puts aside comes back in front of what was queued
   since. A full buffer comes back whole. When both do not fit, what was
   queued since stays and the console says once that the rest did not run. */
static void
defer_child(void *arg)
{
	int over;

	t_console_rearm();
	ln_setup();
	ln_fill(0);
	t_console_reset();
	ran[0] = '\0';
	Cbuf_CopyToDefer();
	Cbuf_InsertFromDefer();
	T_EQ_INT(cmd_text.cursize, cmd_text.maxsize);
	T_EQ_STR(defer_text_buf, "");
	ln_run();
	T_EQ_STR(ran, "S[t_cl first]S[t_cl last]");
	T_EQ_INT(ln_refusals(), 0);

	for (over = -8; over < 8; over++)
	{
		ln_setup();
		Cbuf_AddText("t_cl old\n");
		ln_fill((int)strlen("t_cl new\n") - over);
		Cbuf_CopyToDefer();
		Cbuf_AddText("t_cl new\n");
		t_console_reset();
		ran[0] = '\0';
		Cbuf_InsertFromDefer();
		T_EQ_STR(defer_text_buf, "");
		ln_run();
		T_EQ_STR(ran, over > 0 ? "P[t_cl new]" :
			"S[t_cl first]P[t_cl old]S[t_cl last]P[t_cl new]");
		T_EQ_INT(ln_refusals(), over > 0);
	}

	T_CONSOLE_HAS(MSG_FULL "the commands that waited for the level change\n");
}

TEST(cbuf_defer_in_a_full_buffer)
{
	ln_child(defer_child, NULL, "defer");
}

/* TASK381: each key and each character notes its time, which the view behind a menu waits for (FIX533) */
static void
input_time_child(void *arg)
{
	ln_setup();
	cls.state = ca_active;
	cls.key_dest = key_game;
	cls.realtime = 5000;
	cls.input_time = 0;
	kbd_Char_Event('a');
	T_EQ_INT(cls.input_time, 5000);
	cls.realtime = 6000;
	kbd_Key_Event('a', true, false);
	T_EQ_INT(cls.input_time, 6000);
	cls.realtime = 7000;
	kbd_Key_Event('a', false, false);
	T_EQ_INT(cls.input_time, 7000);
}

TEST(key_notes_the_time_of_the_last_input)
{
	ln_child(input_time_child, NULL, "input time");
}

/* FIX580: what Key_Event says it did with a key, by what it did */
static int
fate_of(int key, qboolean down, qboolean special)
{
	key_fate.what = KEYFATE_NONE;
	kbd_Key_Event(key, down, special);
	return key_fate.what;
}

static void
key_fate_menu(int key)
{
}

static void
key_fate_child(void *arg)
{
	ln_setup();
	kbd_menu_key = key_fate_menu;
	Key_MarkAllUp();
	Key_SetBinding('w', "+forward");
	Key_SetBinding('e', "invuse");
	Key_SetBinding('u', NULL);

	/* the game */
	cls.state = ca_active;
	cls.key_dest = key_game;
	T_EQ_INT(fate_of('w', true, false), KEYFATE_RUNS);
	T_EQ_INT(key_fate.key, 'w');
	T_EQ_INT(fate_of('w', true, false), KEYFATE_REPEAT);
	T_EQ_INT(fate_of('w', false, false), KEYFATE_ENDS);
	T_EQ_INT(fate_of('e', true, false), KEYFATE_RUNS);
	T_EQ_INT(fate_of('e', false, false), KEYFATE_ENDS_NOTHING);
	T_EQ_INT(fate_of('u', true, false), KEYFATE_UNBOUND);
	T_EQ_INT(fate_of('u', false, false), KEYFATE_ENDS_NOTHING);

	/* a release that was lost: the next press is none, the one after it is */
	T_EQ_INT(fate_of('w', true, false), KEYFATE_RUNS);
	T_EQ_INT(fate_of('w', true, false), KEYFATE_REPEAT);
	T_EQ_INT(fate_of('w', false, false), KEYFATE_ENDS);
	T_EQ_INT(fate_of('w', true, false), KEYFATE_RUNS);
	T_EQ_INT(fate_of('w', false, false), KEYFATE_ENDS);

	/* the menu, its key bindings page too: a letter is the menu's as a cursor key is, and once */
	cls.key_dest = key_menu;
	T_EQ_INT(fate_of('w', true, false), KEYFATE_MENU);
	T_EQ_INT(fate_of('w', true, false), KEYFATE_REPEAT);
	T_EQ_INT(fate_of('w', false, false), KEYFATE_ENDS);
	T_EQ_INT(fate_of(K_UPARROW, true, true), KEYFATE_MENU);
	T_EQ_INT(fate_of(K_UPARROW, false, true), KEYFATE_ENDS_NOTHING);
	T_EQ_INT(fate_of(K_ESCAPE, true, true), KEYFATE_ESCAPE);
	T_EQ_INT(fate_of(K_ESCAPE, false, true), KEYFATE_ESCAPE);

	/* the chat and the console */
	cls.key_dest = key_message;
	T_EQ_INT(fate_of('w', true, false), KEYFATE_TEXT);
	T_EQ_INT(fate_of('w', false, false), KEYFATE_ENDS);
	T_EQ_INT(fate_of(K_BACKSPACE, true, true), KEYFATE_CHAT);
	T_EQ_INT(fate_of(K_BACKSPACE, false, true), KEYFATE_ENDS_NOTHING);
	cls.key_dest = key_console;
	consolekeys[K_BACKSPACE] = true;   /* as Key_Init has it */
	T_EQ_INT(fate_of(K_BACKSPACE, true, true), KEYFATE_CONSOLE);
	T_EQ_INT(fate_of(K_BACKSPACE, false, true), KEYFATE_ENDS_NOTHING);
}

TEST(key_event_says_what_it_did_with_the_key)
{
	ln_child(key_fate_child, NULL, "key fate");
}
