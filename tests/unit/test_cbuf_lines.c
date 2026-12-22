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
gamepad_labels_t joy_current_lbls;
void M_Keydown(int key) { UNREACHED; }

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
	char cmd[] = "t_cl_bind";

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
} callers[] = {
	{ "console", by_console, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "console, slash", by_console, "/t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "chat", by_chat, "c; t_cl_po; d", "say " QUOTED, 'P' },
	{ "chat that is a command", by_chat, "t_cl_po", "say \"t_cl_po\"", 'P' },
	{ "chat of one letter", by_chat, "x", "say \"x\"", 'P' },
	{ "team chat", by_team_chat, "c; t_cl_po; d", "say_team " QUOTED, 'P' },
	{ "team chat that is a command", by_team_chat, "t_cl_po", "say_team \"t_cl_po\"", 'P' },
	{ "key", by_key, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "key of a server", by_server_key, NULL, "t_cl " QUOTED, 'S' },
	{ "button", by_key, "+t_cl", "+t_cl 103", 'P', 11 },
	{ "button released", by_key_release, "+t_cl", "-t_cl 103", 'P', 11 },
	{ "cmd packet", by_cmd_packet, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
	{ "nextserver", by_nextserver, "t_cl " QUOTED, "t_cl " QUOTED, 'P' },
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
	int room, bad = 0;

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
		fits = (room > need) && (room > need + callers[c].time || !refusals);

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

		Q_strlcpy(want, "S[t_cl first]S[t_cl last]", sizeof(want));

		if (fits)
		{
			Q_strlcat(want, va("%c[%s]", callers[c].source, callers[c].line), sizeof(want));
		}

		Q_strlcat(want, va("%c[%s]", callers[c].source, NEXT), sizeof(want));

		if ((strcmp(ran, want) || refusals != !fits) && !bad++)
		{
			t_fail(__FILE__, __LINE__, "%s, %d bytes free: ran %s, want %s; %d refusals",
				callers[c].name, room, ran, want, refusals);
		}
	}

	if (bad)
	{
		t_fail(__FILE__, __LINE__, "%s: wrong at %d of %d amounts of room",
			callers[c].name, bad, rooms);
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
