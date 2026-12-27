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
 * Text of the console that starts itself again ends with one line, and the
 * game goes on (FIX507). The ways are in docs/runbook/FIX507.md.
 *
 * Each case runs in a child with a time limit. A loop is counted by its own
 * text (t_round), and the child gives up behind a number of rounds that no
 * limit allows, or at half of the main thread's stack: without a limit the
 * test is red at once, and neither the suite nor a full stack has to end
 * the loop.
 *
 * =======================================================================
 */

#include <stdarg.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"

extern sizebuf_t cmd_text;             /* src/common/cmdparser.c */
extern int cmd_wait;                   /* src/common/cmdparser.c */
extern qboolean no_paks;               /* test_config_kept.c */
extern char userGivenGame[MAX_QPATH];  /* src/common/frame.c */
extern long long cbuf_test_usec;       /* src/common/cmdparser.c */

#define STOPPED "Stopped at \""
#define NO_ROOM "No room in the command buffer, not run: "

/* what one run of the buffer may start, and how deep (cmdparser.c) */
#define STARTS 4096
#define FILES 1024
#define GAMES 15
#define SERVER_GAMES 4
#define SERVER_GAME_STARTS (STARTS / SERVER_GAMES) /* one is as many texts */
#define TIMED 16         /* so many texts have all the time they need */
#define SLOW_ROUNDS (TIMED + 3) /* of three seconds each: ten are the limit */

#define MARKS 8

/* va() has one buffer, and what a test puts together comes out of several */
#define TXT(...) txt_printf(__VA_ARGS__)

static char *
txt_printf(const char *fmt, ...)
{
	static char text[8][40000];
	static int turn;
	char *t = text[turn++ % 8];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(t, sizeof(text[0]), fmt, ap);
	va_end(ap);

	return t;
}

static int rounds, round_cap;
static char *stack_top;
static size_t stack_used;
static int marks[MARKS];

static void
rw_gives_up(int after)
{
	printf("not stopped after %d rounds, %d KB of stack\n", after, (int)(stack_used >> 10));
	fflush(stdout);
	_exit(7);
}

/* A loop runs t_round or t_mark in each round, so this ends one that would
   fill the stack. */
static void
rw_look_at_stack(void)
{
	char *here = __builtin_frame_address(0);

	if (stack_top > here && (size_t)(stack_top - here) > stack_used)
	{
		stack_used = stack_top - here;
	}

	if (stack_used > (4 << 20))
	{
		rw_gives_up(rounds);
	}
}

static void
T_Round_f(void)
{
	rw_look_at_stack();

	if (++rounds > round_cap)
	{
		rw_gives_up(round_cap);
	}
}

/* t_mark <n> */
static void
T_Mark_f(void)
{
	rw_look_at_stack();
	marks[(int)strtol(Cmd_Argv(1), NULL, 10) % MARKS]++;
}

/* A command that queues itself, as "toggleconsole" does with an alias d1
   that runs it, or a command of a game module's. */
static void
T_Add_f(void)
{
	T_Round_f();
	Cbuf_AddText("t_add\n");
}

static void
T_AddTwice_f(void)
{
	T_Round_f();
	Cbuf_AddText("t_addtwice\n");
	Cbuf_AddText("t_addtwice\n");
}

static void
T_Insert_f(void)
{
	T_Round_f();
	Cbuf_InsertText("t_insert\n");
}

/* The player types a line while another one runs. */
static void
T_Key_f(void)
{
	const cbufline_t line = Cbuf_BeginKey();

	Cbuf_AddLine("t_mark 4");
	Cbuf_EndKey(line);
}

/* t_slow <ms>: a command that takes so long. No test waits for it. */
static void
T_Slow_f(void)
{
	cbuf_test_usec += strtol(Cmd_Argv(1), NULL, 10) * 1000LL;
}

static void
T_Real_f(void)
{
	usleep(1000);
}

static void
T_Drop_f(void)
{
	Com_Error(ERR_DROP, "t_drop");
}

static void
rw_forget(void)
{
	SZ_Clear(&cmd_text);
	cmd_wait = 0;
	rounds = 0;
	stack_used = 0;
	memset(marks, 0, sizeof(marks));
	t_console_reset();
}

static void
rw_setup(int cap)
{
	t_console_rearm();
	no_paks = true; /* a change of the directory would look for hundreds */
	Com_SetServerState(0);
	Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
	Cmd_AddCommand("t_round", T_Round_f);
	Cmd_AddCommand("t_mark", T_Mark_f);
	Cmd_AddCommand("t_add", T_Add_f);
	Cmd_AddCommand("t_addtwice", T_AddTwice_f);
	Cmd_AddCommand("t_insert", T_Insert_f);
	Cmd_AddCommand("t_key", T_Key_f);
	Cmd_AddCommand("t_drop", T_Drop_f);
	Cmd_AddCommand("t_slow", T_Slow_f);
	stack_top = __builtin_frame_address(0);
	round_cap = cap;
	rw_forget();
}

static void
rw_child(void (*fn)(void *), void *arg, const char *name)
{
	static char out[1 << 16];
	const int status = t_expect_exit(fn, arg, out, sizeof(out));

	if (status != 0)
	{
		const size_t len = strlen(out);

		t_fail(__FILE__, __LINE__, "%s: exit status %d: %s", name, status,
			out + (len > 300 ? len - 300 : 0));
	}
}

/* A test whose body, which follows, runs in a child */
#define RW_CHILD(NAME) \
	static void NAME##_child(void *unused); \
	TEST(NAME) { rw_child(NAME##_child, NULL, #NAME); } \
	static void NAME##_child(void *unused)

static void
rw_add(const char *text, qboolean server)
{
	if (server)
	{
		Cbuf_AddServerText(text);
	}
	else
	{
		Cbuf_AddText(text);
	}
}

/* The next frame: a wait of the last one is over. */
static void
rw_frame(void)
{
	if (cmd_wait > 0)
	{
		cmd_wait = Sys_Milliseconds() - 17;
	}

	Cbuf_NewFrame();
	Cbuf_Execute();
}

/* Runs frames until nothing waits; how many. */
static int
rw_to_end(int most)
{
	int n = 0;

	while (cmd_text.cursize && n < most)
	{
		rw_frame();
		n++;
	}

	T_EQ_INT(cmd_text.cursize, 0);
	return n;
}

static int
rw_said(const char *what)
{
	const char *p = t_console();
	int n = 0;

	while ((p = strstr(p, what)) != NULL)
	{
		n++;
		p += strlen(what);
	}

	return n;
}

static void
rw_run(const char *text, qboolean server)
{
	rw_add(text, server);
	rw_to_end(1);
}

static void
rw_file(const char *name, const char *text)
{
	t_write_file(TXT("data/%s", name), text, strlen(text));
}

/* What the player types next runs: a command, and one that is an alias. */
static void
rw_next_command_runs(void)
{
	marks[2] = marks[3] = 0;
	Cbuf_AddText("t_mark 2\n");
	rw_frame();
	T_EQ_INT(marks[2], 1);
	Cbuf_AddText("alias t_typed \"t_mark 3\"\nt_typed\n");
	rw_frame();
	T_EQ_INT(marks[3], 1);
	T_EQ_INT(cmd_text.cursize, 0);
}

/* ------------------------------------------------------------------ */

/* The ways in which text runs other text */
enum { ALIAS, VSTR, MACRO, EXEC, GAME, WAYS };

static const char *const way_name[WAYS] = {
	"an alias", "vstr", "a $ value", "exec", "the game directory"
};

typedef struct
{
	int way[2];         /* the first runs the second, and that the first */
	qboolean twice;     /* and each of them the other one twice */
	const char *wait;   /* stands before the call of the other one: a wait,
	                       or a slow command */
	int owner;          /* whose the text is that starts it: a TEXT_* */
} loop_t;

/* The text that runs number k of the loop. one: it is one command. To name
   the directory that is there changes nothing, so there are two of them. */
static const char *
rw_call(int way, int k, qboolean one)
{
	switch (way)
	{
		case ALIAS: return TXT("t_a%d", k);
		case VSTR: return TXT("vstr t_v%d", k);
		case MACRO: return TXT("$t_m%d", k);
		case EXEC: return TXT("exec t_x%d.cfg", k);
		default: return TXT(one ? "t_go%d" : "game t_ga%d;game t_gb%d", k, k);
	}
}

static void
rw_define(int way, int k, const char *body, qboolean server)
{
	switch (way)
	{
		case ALIAS: rw_run(TXT("alias t_a%d \"%s\"\n", k, body), server); break;
		case VSTR: rw_run(TXT("set t_v%d \"%s\"\n", k, body), server); break;
		case MACRO: rw_run(TXT("set t_m%d \"%s\"\n", k, body), server); break;
		case EXEC: rw_file(TXT("baseq2/t_x%d.cfg", k), TXT("%s\n", body)); break;
		default:
			rw_run(TXT("alias t_go%d \"game t_ga%d;game t_gb%d\"\n", k, k, k), server);
			rw_file(TXT("t_ga%d/autoexec.cfg", k), TXT("%s\n", body));
			rw_file(TXT("t_gb%d/autoexec.cfg", k), TXT("%s\n", body));
			break;
	}
}

static void
rw_define_loop(const loop_t *l)
{
	char body[256];
	int k;

	for (k = 0; k < 2; k++)
	{
		const int next = l->way[1 - k];

		if (l->way[k] == MACRO)
		{
			/* one command, there is no line end in a value */
			Q_strlcpy(body, rw_call(next, 1 - k, true), sizeof(body));
		}
		else
		{
			Com_sprintf(body, sizeof(body), "t_round;%s%s", l->wait, rw_call(next, 1 - k, false));

			if (l->twice)
			{
				Q_strlcat(body, ";", sizeof(body));
				Q_strlcat(body, rw_call(next, 1 - k, false), sizeof(body));
			}
		}

		rw_define(l->way[k], k, body, l->owner != TEXT_PLAYER);
	}
}

static qboolean
rw_changes_game(const loop_t *l)
{
	return l->way[0] == GAME || l->way[1] == GAME;
}

/* The text that starts the loop, of the player or of a server */
static void
rw_start(const loop_t *l)
{
	const char *text = TXT("%s\n", rw_call(l->way[0], 0, false));

	if (l->owner == TEXT_GAME)
	{
		Cbuf_AddGameText(text);
	}
	else
	{
		rw_add(text, l->owner != TEXT_PLAYER);
	}
}

static void
rw_loop_child(void *arg)
{
	const loop_t *l = arg;
	int frames;

	rw_setup((rw_changes_game(l) || l->wait[0]) ? 100 : STARTS);
	rw_define_loop(l);
	rw_forget();
	rw_start(l);
	Cbuf_AddText("t_mark 1\n"); /* the player's, behind it */
	frames = rw_to_end(3);
	T_CHECK(frames <= 2);

	if (l->way[0] == MACRO && l->way[1] == MACRO)
	{
		/* this one had its own end before */
		T_EQ_INT(rw_said("Macro expansion loop, discarded."), 1);
		T_EQ_INT(rw_said(STOPPED), 0);
	}
	else
	{
		/* one line for the player's text and one for a server's: those
		   that need no text of a server's to go on can have both */
		const int theirs = rw_said("a server's");
		const int own = rw_said(STOPPED) - theirs;

		T_CHECK(theirs <= 1 && own <= 1 && theirs + own >= 1);
		T_CHECK(l->owner != TEXT_PLAYER || !theirs);
		T_CHECK(rounds > 1);
		/* each of the two counts ends its own part of a slow loop */
		T_CHECK(!l->wait[0] || rounds <= (theirs + own) * (SLOW_ROUNDS + 1));
	}

	T_EQ_INT(marks[1], 1);
	rw_next_command_runs();
}

static void
rw_every_loop(int owner, const char *slow)
{
	loop_t l = {{0}, false, slow, owner};
	int twice;

	for (twice = 0; twice < (slow[0] ? 1 : 2); twice++)
	{
		l.twice = twice;

		for (l.way[0] = 0; l.way[0] < WAYS; l.way[0]++)
		{
			for (l.way[1] = 0; l.way[1] < WAYS; l.way[1]++)
			{
				rw_child(rw_loop_child, &l, TXT("%s and %s%s", way_name[l.way[0]],
					way_name[l.way[1]], twice ? ", twice" : ""));
			}
		}
	}
}

/* Each way with itself and with each other one, both ways round */
TEST(runaway_of_the_player_ends) { rw_every_loop(TEXT_PLAYER, ""); }
TEST(runaway_of_a_server_ends) { rw_every_loop(TEXT_SERVER, ""); }
TEST(runaway_of_the_game_that_runs_here_ends) { rw_every_loop(TEXT_GAME, ""); }

/* The same behind a slow command: it ends after seconds, not after 4096 of
   those commands. */
TEST(runaway_of_slow_text_of_the_player_ends) { rw_every_loop(TEXT_PLAYER, "t_slow 3000;"); }
TEST(runaway_of_slow_text_of_a_server_ends) { rw_every_loop(TEXT_SERVER, "t_slow 3000;"); }

/* A command that queues its own name, behind what waits or in front of it */
static void
rw_queues_itself_child(void *arg)
{
	int server;

	rw_setup(STARTS + 1);

	for (server = 0; server < 2; server++)
	{
		rw_forget();
		rw_add(arg, server);
		Cbuf_AddText("t_mark 1\n");
		rw_to_end(2);
		T_EQ_INT(rw_said(STOPPED), 1);
		T_EQ_INT(marks[1], 1);
		rw_next_command_runs();
	}
}

TEST(runaway_of_a_command_that_queues_itself_ends)
{
	rw_child(rw_queues_itself_child, "t_add\n", "at the end");
	rw_child(rw_queues_itself_child, "t_addtwice\n", "at the end, twice");
	rw_child(rw_queues_itself_child, "t_insert\n", "in front");
}

/* ------------------------------------------------------------------ */

/* A loop with a wait is the player's to have: it runs once a frame, in each
   spelling, for ever, also behind a slow command. No count goes from one
   frame into the next one, neither of texts nor of time: the loops of a
   second count start more than the limit in all. */
static void
rw_wait_child(void *arg)
{
	const loop_t *l = arg;
	const int each = rw_changes_game(l) ? 4 : 2; /* the most rounds of one frame */
	int i, before;

	rw_setup(1 << 30);
	rw_define_loop(l);
	rw_forget();
	rw_start(l);

	for (i = 0; i < (rw_changes_game(l) ? 40 : 200); i++)
	{
		if (i == 5)
		{
			Cbuf_AddLine("t_mark 2");
		}

		before = rounds;
		rw_frame();
		T_CHECK(rounds > before && rounds <= before + each);
		T_CHECK(cmd_text.cursize > 0);
	}

	T_EQ_INT(rw_said(STOPPED), 0);
	/* What is typed meanwhile has no turn: the loop is in front of it in each
	   frame. The config files of a directory are queued behind it. */
	T_EQ_INT(marks[2], rw_changes_game(l));
}

TEST(runaway_with_a_wait_goes_on)
{
	static const int owners[] = {TEXT_PLAYER, TEXT_SERVER};
	loop_t l = {{0}, false, "t_slow 1000;wait;", 0};
	int i;

	for (i = 0; i < 2; i++)
	{
		l.owner = owners[i];

		for (l.way[0] = 0; l.way[0] < WAYS; l.way[0]++)
		{
			for (l.way[1] = 0; l.way[1] < WAYS; l.way[1]++)
			{
				if (l.way[0] != MACRO || l.way[1] != MACRO)
				{
					rw_child(rw_wait_child, &l, TXT("%s and %s, %d", way_name[l.way[0]],
						way_name[l.way[1]], l.owner));
				}
			}
		}
	}
}

/* What the player types has no turn while an alias names itself behind a wait,
   also where it changes the game directory: its next round goes in front. It
   has one where the loop goes on in the config files of the directory. */
RW_CHILD(runaway_with_a_wait_and_typed_text)
{
	static const char *const loops[] = {
		"alias t_l \"t_round;game a;wait;game b;wait;t_l\"\nt_l\n",
		"alias t_l \"t_round;game a;game b;wait;t_l\"\nt_l\n",
		"alias t_l \"wait;t_round;game a;game b;t_l\"\nt_l\n",
		"game a\n"
	};
	int i, frame;

	for (i = 0; i < 4; i++)
	{
		rw_setup(1 << 30);
		rw_file("a/autoexec.cfg", (i == 3) ? "t_round\nwait\ngame b\n" : "");
		rw_file("b/autoexec.cfg", (i == 3) ? "t_round\nwait\ngame a\n" : "");
		rw_run("game \"\"\n", false);
		Cbuf_AddText(loops[i]);
		Cbuf_AddText("t_mark 7\n");

		for (frame = 0; frame < 50; frame++)
		{
			rw_frame();
		}

		T_EQ_INT(marks[7], i == 3);
		T_CHECK(rounds >= 25); /* and the loop goes on */
		T_CHECK(cmd_text.cursize > 0);
		T_EQ_INT(rw_said(STOPPED), 0);
	}
}

/* 3000 aliases in each frame, and a wait */
RW_CHILD(runaway_count_is_of_one_frame)
{
	char body[MAX_STRING_CHARS] = "";
	int i;

	rw_setup(1 << 30);
	rw_run("alias t_r t_round\n", false);

	for (i = 0; i < 100; i++)
	{
		Q_strlcat(body, "t_r;", sizeof(body));
	}

	rw_run(TXT("alias t_h \"%s\"\n", body), false);
	body[0] = '\0';

	for (i = 0; i < 30; i++)
	{
		Q_strlcat(body, "t_h;", sizeof(body));
	}

	rw_run(TXT("alias t_loop \"%swait;t_loop\"\n", body), false);
	rw_forget();
	Cbuf_AddText("t_loop\n");

	for (i = 1; i <= 10; i++)
	{
		rw_frame();
		T_EQ_INT(rounds, i * 3000);
	}

	T_EQ_INT(rw_said(STOPPED), 0);
}

/* One message of the server that the client is connected to: n times the text,
   which is stuffed, and the connect message, which runs the buffer. */
static void
rw_message(const char *text, int n)
{
	static byte buf[MAX_MSGLEN];
	int i;

	SZ_Init(&net_message, buf, sizeof(buf));

	for (i = 0; i < n; i++)
	{
		MSG_WriteByte(&net_message, svc_stufftext);
		MSG_WriteString(&net_message, text);
		MSG_WriteByte(&net_message, svc_serverdata);
		MSG_WriteLong(&net_message, PROTOCOL_VERSION);
		MSG_WriteLong(&net_message, 1);
		MSG_WriteByte(&net_message, 0);
		MSG_WriteString(&net_message, "");
		MSG_WriteShort(&net_message, 0);
		MSG_WriteString(&net_message, "l");
	}

	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
	T_EQ_INT(cmd_text.cursize, 0);
}

/* A server can have the buffer run more than once in a frame. What it starts
   there is counted together, and so is its time; what the engine does between
   two runs is not the server's. The player's text has a count in each run. */
RW_CHILD(runaway_of_a_server_is_counted_over_a_frame)
{
	char text[256] = "";
	int server, i;

	rw_setup(1 << 30);
	stub_client_connect();
	rw_run("alias t t_round\nalias t_a0 \"t_round;t_a0\"\nalias t_sl \"t_round;t_slow 3000;t_sl\"\n", true);

	/* 40 loops in one message */
	rw_forget();
	Cbuf_NewFrame();
	rw_message("t_a0\n", 40);
	T_EQ_INT(rounds, STARTS);
	T_EQ_INT(rw_said(STOPPED), 1);
	T_EQ_INT(rw_said("a server's"), 1);

	/* the next frame has a new count */
	rw_forget();
	rw_run("t_a0\n", true);
	T_EQ_INT(rounds, STARTS);
	rw_next_command_runs();

	/* and slow ones, with new time in the next frame */
	for (i = 0; i < 2; i++)
	{
		rw_forget();
		Cbuf_NewFrame();
		rw_message("t_sl\n", 40);
		T_CHECK(rounds > TIMED && rounds <= SLOW_ROUNDS + 1);
		T_EQ_INT(rw_said(STOPPED), 1);
	}

	/* the work of a server that has no loop is not cut, however long it takes
	   (15 texts and 100 seconds) */
	rw_forget();
	Cbuf_NewFrame();
	rw_message("t\nt\nt_slow 20000\nt\n", 5);
	T_EQ_INT(rounds, 15);
	T_EQ_INT(rw_said(STOPPED), 0);

	/* 16 texts, a minute between two runs, and one more; then six seconds in
	   each of two runs are too many */
	for (i = 0; i < TIMED; i++)
	{
		Q_strlcat(text, "t\n", sizeof(text));
	}

	rw_forget();
	rw_run(text, true);
	cbuf_test_usec += 60000000;
	Cbuf_AddServerText("t\nt_slow 6000\n");
	Cbuf_Execute();
	T_EQ_INT(rounds, TIMED + 1);
	Cbuf_AddServerText("t\nt_slow 6000\nt\n");
	Cbuf_Execute();
	T_EQ_INT(rounds, TIMED + 2);
	T_EQ_INT(rw_said(STOPPED), 1);

	/* 2100 texts in each of two runs */
	for (server = 0; server < 2; server++)
	{
		rw_run("alias t t_round\n", server);
		rw_forget();
		Cbuf_NewFrame();

		for (i = 0; i < 2 * 2100; i++)
		{
			rw_add("t\n", server);

			if (i % 2100 == 2099)
			{
				Cbuf_Execute();
			}
		}

		T_EQ_INT(rounds, server ? STARTS : 2 * 2100);
		T_EQ_INT(rw_said(STOPPED), server);
	}
}

/* 3000 texts of a server's in each of three frames of the main loop, which the
   client and the dedicated server share. The engine starts anew for that. */
static void
T_Begin_f(void)
{
	const cbufline_t line = Cbuf_BeginKey(); /* as a message brings it, in no line */
	int i;

	Cbuf_AddServerText("alias t t_round\n");

	for (i = 1; i <= 3 * 3000; i++)
	{
		Cbuf_AddServerText((i % 3000) ? "t\n" : "t\nwait\n");
	}

	Cbuf_AddServerText("t_end\n");
	Cbuf_EndKey(line);
}

static void
T_End_f(void)
{
	T_EQ_INT(rounds, 3 * 3000);
	exit(0);
}

static void
rw_main_loop_child(void *unused)
{
	static char *argv[] = {"yq2test", "+t_begin"};

	rw_setup(1 << 30);
	Cmd_AddCommand("t_begin", T_Begin_f);
	Cmd_AddCommand("t_end", T_End_f);
	Qcommon_Init(2, argv);
}

TEST(runaway_count_of_a_server_is_new_in_each_frame)
{
	rw_child(rw_main_loop_child, NULL, "the main loop");
}

/* ------------------------------------------------------------------ */

/* The largest number of texts that one run starts, and one more */
RW_CHILD(runaway_limit_of_texts)
{
	static char text[4 * (STARTS + 1) + 64];
	int more, server, i;

	rw_setup(1 << 30);

	for (server = 0; server < 2; server++)
	{
		for (more = 0; more < 2; more++)
		{
			rw_run("alias t t_round\n", server);
			rw_forget();
			text[0] = '\0';

			for (i = 0; i < STARTS + more; i++)
			{
				strcpy(text + 2 * i, "t\n");
			}

			strcat(text, "t_mark 1\n");
			rw_add(text, server);
			rw_to_end(1 + (more && !server));
			T_EQ_INT(rounds, STARTS);
			T_EQ_INT(rw_said(STOPPED), more);
			T_EQ_INT(marks[1], 1);
		}
	}

	/* a file of one line */
	rw_file("baseq2/t.cfg", "t_round\n");

	for (more = 0; more < 2; more++)
	{
		rw_forget();
		text[0] = '\0';

		for (i = 0; i < FILES + more; i++)
		{
			strcpy(text + 11 * i, "exec t.cfg\n");
		}

		Cbuf_AddText(text);
		rw_to_end(1);
		T_EQ_INT(rounds, FILES);
		T_EQ_INT(rw_said(STOPPED), more);
	}
}

/* The same by length: as many bytes as the limit has, and one file more */
RW_CHILD(runaway_limit_of_bytes)
{
	static char file[16384 + 1];
	int more, i;

	rw_setup(1 << 30);
	memset(file, 'x', sizeof(file) - 1);
	memcpy(file, "t_round\n//", 10);
	rw_file("baseq2/t_big.cfg", file);

	for (more = 0; more < 2; more++)
	{
		rw_forget();

		for (i = 0; i < 64 + more; i++)
		{
			Cbuf_AddText("exec t_big.cfg\n");
		}

		rw_to_end(1);
		T_EQ_INT(rounds, 64);
		T_EQ_INT(rw_said(STOPPED), more);
	}
}

/* t_long, t_lins: queue themselves, 512 bytes long, at the end and in front */
static void
T_Long_f(void)
{
	T_Round_f();
	Cbuf_AddText(TXT("t_long %504s\n", ""));
}

static void
T_LongInsert_f(void)
{
	T_Round_f();
	Cbuf_InsertText(TXT("t_lins %504s\n", ""));
}

/* The length counts of every text, not of a file's alone: of an alias, of a
   value and of what a command queues (512 bytes each, 2048 of them). */
RW_CHILD(runaway_limit_of_bytes_of_every_text)
{
	static const char *const calls[] = {"t_big\n", "vstr t_bigv\n"};
	static const char *const own[] = {"t_long\n", "t_lins\n"};
	int way, more, i;

	rw_setup(1 << 30);
	Cmd_AddCommand("t_long", T_Long_f);
	Cmd_AddCommand("t_lins", T_LongInsert_f);
	rw_run(TXT("alias t_big \"t_round %503s\"\nset t_bigv \"t_round %504s\"\n", "", ""), false);

	for (way = 0; way < 2; way++)
	{
		for (more = 0; more < 2; more++)
		{
			rw_forget();

			for (i = 0; i < 2048 + more; i++)
			{
				Cbuf_AddText(calls[way]);
			}

			rw_to_end(1);
			T_EQ_INT(rounds, 2048);
			T_EQ_INT(rw_said(STOPPED), more);
		}
	}

	for (way = 0; way < 2; way++)
	{
		rw_forget();
		rw_run(own[way], false);
		T_EQ_INT(rounds, 2049);
		T_EQ_INT(rw_said(STOPPED), 1);
	}
}

/* The largest number of game directories that name the next one, one more,
   and what the deepest of them takes of the stack */
static void
rw_games_child(void *arg)
{
	const int n = *(const int *)arg;
	int i;

	rw_setup(100);

	for (i = 1; i <= n; i++)
	{
		rw_file(TXT("t_n%d/autoexec.cfg", i), (i < n) ? TXT("t_round\ngame t_n%d\nt_mark 1\n", i + 1) : "t_round\n");
	}

	Cbuf_AddText("game t_n1\nt_mark 5\n");
	rw_to_end(2);
	T_EQ_INT(marks[5], 1);
	T_EQ_STR(Cvar_VariableString("game"), TXT("t_n%d", Q_min(n, GAMES)));
	T_EQ_INT(rounds, Q_min(n, GAMES));
	T_EQ_INT(rw_said(STOPPED), n > GAMES);
	/* the lines behind the names are run, or dropped with the rest */
	T_EQ_INT(marks[1], Q_min(n, GAMES) - 1);
	rw_next_command_runs();
}

TEST(runaway_limit_of_game_directories)
{
	int n;

	for (n = GAMES - 1; n <= GAMES + 2; n++)
	{
		rw_child(rw_games_child, &n, TXT("%d directories", n));
	}
}

/* A name that was refused takes no effect later. The player's own directory
   is the last one that was not, also when a connection ends. */
RW_CHILD(runaway_refused_directory_is_not_the_players)
{
	const cvar_t *game;
	int i;

	rw_setup(100);
	game = Cvar_Get("game", "", 0);

	/* a chain, one longer than the limit */
	for (i = 1; i <= GAMES + 1; i++)
	{
		rw_file(TXT("t_n%d/autoexec.cfg", i), TXT("t_round\ngame t_n%d\n", i + 1));
	}

	rw_run("game t_n1\n", false);
	T_EQ_INT(rw_said(STOPPED), 1);
	T_EQ_STR(userGivenGame, "t_n15");
	Cvar_RestoreGame();
	T_EQ_STR(game->string, "t_n15");
	T_EQ_INT(rounds, GAMES);

	/* two that name each other: the loop does not begin again */
	rw_file("t_p1/autoexec.cfg", "t_round\ngame t_p2\n");
	rw_file("t_p2/autoexec.cfg", "t_round\ngame t_p1\n");
	rw_forget();
	rw_run("game t_p1\n", false);
	T_EQ_STR(userGivenGame, "t_p1");
	Cvar_RestoreGame();
	T_EQ_STR(game->string, "t_p1");
	T_EQ_INT(rounds, GAMES);
	T_EQ_INT(rw_said(STOPPED), 1);

	/* nor does it leave a flag, which would put a name in config.cfg that
	   the player did not ask to keep */
	rw_file("t_n15/autoexec.cfg", "set game t_n16 a\n");
	rw_forget();
	rw_run("game t_n1\n", false);
	T_EQ_INT(rw_said(STOPPED), 1);
	T_EQ_STR(game->string, "t_n15");
	T_CHECK(!(game->flags & CVAR_ARCHIVE));
	rw_forget();
	rw_run("set game t_kept a\n", false);
	T_EQ_STR(game->string, "t_kept");
	T_CHECK(game->flags & CVAR_ARCHIVE);
	T_CHECK(game->flags & CVAR_LATCH);
}

/* The player names the directory that a server has put in force: it is theirs
   from then on, though nothing changes. */
RW_CHILD(runaway_the_same_directory_is_the_players)
{
	rw_setup(100);
	rw_run("game t_mine\n", false);
	rw_run("game t_same\n", true);
	T_EQ_STR(userGivenGame, "t_mine");
	rw_run("game t_same\n", false);
	T_EQ_STR(userGivenGame, "t_same");
	rw_run("set game t_same a\n", false);
	T_CHECK(Cvar_Get("game", "", 0)->flags & CVAR_ARCHIVE);
}

/* A cvar that waits for the next game, as the game directory does, reads no
   files when it changes: it does not count as a directory. */
RW_CHILD(runaway_not_any_latched_cvar)
{
	int i;

	rw_setup(1 << 30);
	Cvar_Get("t_latch", "", CVAR_LATCH);

	for (i = 0; i < 40; i++)
	{
		Cbuf_AddText(TXT("set t_latch %d\n", i));
	}

	rw_to_end(1);
	T_EQ_STR(Cvar_VariableString("t_latch"), "39");
	T_EQ_INT(rw_said(STOPPED), 0);
}

/* Whatever the config files and a server do in one run, half of the smallest
   stack that the engine runs on (1 MB) holds it, with the sanitizers too:
   loops of the player's files that a server starts as often as it may. The
   Cbuf_Execute calls within one another are 32 at most, each no larger than
   the first. */
RW_CHILD(runaway_takes_little_stack)
{
	loop_t l = {{GAME, GAME}, false, "", TEXT_SERVER};
	size_t one;
	int i;

	rw_setup(1000);
	rw_file("t_rwone/autoexec.cfg", "t_round\n");
	Cbuf_AddText("game t_rwone\n");
	rw_to_end(1);
	one = stack_used;
	T_CHECK(one > 1024);
	rw_define_loop(&l);
	rw_forget();

	for (i = 0; i < 40; i++)
	{
		Cbuf_AddServerText("game t_ga0\ngame t_gb1\n");
	}

	rw_to_end(2);
	T_CHECK(rounds > 12); /* two changes of the directory in each */
	T_CHECK(stack_used < 32 * one);
	T_CHECK(stack_used > 16 * one); /* and no far lower number of calls */
	T_CHECK(stack_used < (512 << 10));
	rw_next_command_runs();
}

/* ------------------------------------------------------------------ */

/* Long configs that end by themselves run whole, in one frame. */
RW_CHILD(runaway_not_a_long_config)
{
	static char text[32000];
	int i, j, len;

	rw_setup(1 << 30);

	/* 4000 lines */
	for (i = 0, len = 0; i < 4000; i++)
	{
		len += snprintf(text + len, sizeof(text) - len, "t_round\n");
	}

	rw_file("baseq2/t_lines.cfg", text);
	rw_run("exec t_lines.cfg\n", false);
	T_EQ_INT(rounds, 4000);

	/* 900 aliases made and called, each by itself, and as one chain */
	for (i = 0, len = 0; i < 900; i++)
	{
		len += snprintf(text + len, sizeof(text) - len, "alias t_q%d t_round\nt_q%d\n", i, i);
	}

	rw_file("baseq2/t_many.cfg", text);
	rw_forget();
	rw_run("exec t_many.cfg\n", false);
	T_EQ_INT(rounds, 900);

	for (i = 0, len = 0; i < 900; i++)
	{
		len += snprintf(text + len, sizeof(text) - len, "alias t_q%d t_q%d\n", i, i + 1);
	}

	snprintf(text + len, sizeof(text) - len, "alias t_q900 t_mark 1\nt_q0\nt_mark 5\n");
	rw_file("baseq2/t_chain.cfg", text);
	rw_forget();
	rw_run("exec t_chain.cfg\n", false);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(marks[5], 1);

	/* ten files, each with 500 lines and the next one in the middle */
	for (i = 0; i < 10; i++)
	{
		for (j = 0, len = 0; j < 500; j++)
		{
			len += snprintf(text + len, sizeof(text) - len, "%s\n",
				(j == 250 && i < 9) ? TXT("exec t_deep%d.cfg", i + 1) : "t_round");
		}

		rw_file(TXT("baseq2/t_deep%d.cfg", i), text);
	}

	rw_forget();
	rw_run("exec t_deep0.cfg\nt_mark 1\n", false);
	T_EQ_INT(rounds, 5000 - 9);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(rw_said(STOPPED), 0);
}

/* A file that does not fit does not run, and that is all: what stands behind
   it runs, however large the file is. */
RW_CHILD(runaway_not_a_file_without_room)
{
	static const struct { int len, times; } files[] = {{1100000, 1}, {300000, 4}};
	static char text[1100000 + 1];
	int i, j;

	rw_setup(1 << 30);
	memset(text, 'x', sizeof(text) - 1);

	for (i = 0; i < 2; i++)
	{
		text[files[i].len] = '\0';
		rw_file("baseq2/t_huge.cfg", text);
		rw_forget();
		Cbuf_AddText("t_mark 1\n");

		for (j = 0; j < files[i].times; j++)
		{
			Cbuf_AddText("exec t_huge.cfg\n");
		}

		Cbuf_AddText("t_mark 5\n");
		rw_to_end(1);
		T_EQ_INT(marks[1], 1);
		T_EQ_INT(marks[5], 1);
		T_EQ_INT(rw_said(NO_ROOM "t_huge.cfg"), files[i].times);
		T_EQ_INT(rw_said(STOPPED), 0);
		text[files[i].len] = 'x';
	}

	/* and in front of the player's settings */
	text[sizeof(text) - 1] = '\0';
	rw_file("baseq2/t_huge.cfg", text);
	rw_file("t_rwbig/yq2.cfg", "exec t_huge.cfg\nt_mark 6\n");
	rw_file("t_rwbig/config.cfg", "t_mark 1\n");
	rw_file("t_rwbig/autoexec.cfg", "t_mark 5\n");
	rw_forget();
	rw_run("game t_rwbig\n", false);
	T_EQ_INT(marks[6], 1);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(marks[5], 1);
	T_EQ_INT(rw_said(NO_ROOM "t_huge.cfg"), 1);
	T_EQ_INT(rw_said(STOPPED), 0);
}

/* A slow computer cuts no config short that ends by itself: up to 16 texts
   may take as long as they need, and any number of them ten seconds. */
RW_CHILD(runaway_not_a_slow_config)
{
	int server, i;

	rw_setup(1 << 30);
	rw_file("baseq2/t_minute.cfg", "t_round\nt_slow 60000\n");

	for (i = 1; i <= GAMES; i++)
	{
		rw_file(TXT("t_s%d/autoexec.cfg", i), TXT("t_round\nt_slow 600\n%s t_s%d\n",
			(i < GAMES) ? "game" : "echo", i + 1));
	}

	for (server = 0; server < 2; server++)
	{
		rw_run("alias t_m \"t_round;t_slow 60000\"\nalias t \"t_round;t_slow 2\"\n", server);

		/* 16 of a minute each, and what stands behind the last one */
		rw_forget();
		rw_add("t_m\nexec t_minute.cfg\nt_m\nt_m\nt_m\nt_m\nt_m\nt_m\n"
			"t_m\nt_m\nt_m\nt_m\nt_m\nt_m\nt_m\nt_m\nt_mark 1\n", server);
		rw_to_end(1);
		T_EQ_INT(rounds, TIMED);
		T_EQ_INT(marks[1], 1);
		T_EQ_INT(rw_said(STOPPED), 0);

		/* 4000 in eight seconds */
		rw_forget();

		for (i = 0; i < 4000; i++)
		{
			rw_add("t\n", server);
		}

		rw_to_end(1);
		T_EQ_INT(rounds, 4000);
		T_EQ_INT(rw_said(STOPPED), 0);
	}

	/* as many directories as there can be, in nine seconds */
	rw_forget();
	rw_run("game t_s1\n", false);
	T_EQ_INT(rounds, GAMES);
	T_EQ_INT(rw_said(STOPPED), 0);
}

/* The bound of time, and the clock: the real one counts, one that goes back
   stops nothing, and the loop behind it still ends. */
RW_CHILD(runaway_limit_of_time)
{
	static const int slow[] = {9000, 11000};
	char text[256] = "";
	int more, server, i;

	rw_setup(1 << 30);

	for (i = 0; i < TIMED; i++)
	{
		Q_strlcat(text, "t\n", sizeof(text));
	}

	for (server = 0; server < 2; server++)
	{
		rw_run("alias t t_round\nalias t_back \"t_round;t_slow -1000\"\n"
			"alias t_loop \"t_round;t_slow -1000;t_loop\"\n", server);

		for (more = 0; more < 2; more++)
		{
			rw_forget();
			rw_add(text, server);
			rw_add(TXT("t_slow %d\nt\n", slow[more]), server);
			rw_to_end(1);
			T_EQ_INT(rounds, TIMED + !more);
			T_EQ_INT(rw_said(STOPPED), more);
		}

		rw_forget();
		rw_add(text, server);

		for (i = 0; i < 1000; i++)
		{
			rw_add("t_back\n", server);
		}

		rw_to_end(1);
		T_EQ_INT(rounds, TIMED + 1000);
		T_EQ_INT(rw_said(STOPPED), 0);
		rw_forget();
		rw_run("t_loop\n", server);
		T_EQ_INT(rounds, STARTS);
		T_EQ_INT(rw_said(STOPPED), 1);
	}

	/* the last 50 ms of the ten seconds pass by themselves */
	Cmd_AddCommand("t_real", T_Real_f);
	rw_run("alias t_loop \"t_round;t_real;t_loop\"\n", false);
	rw_forget();
	Cbuf_AddText(text);
	Cbuf_AddText("t_slow 9950\nt_loop\n");
	rw_to_end(1);
	T_CHECK(rounds > TIMED && rounds <= TIMED + 51);
	T_EQ_INT(rw_said(STOPPED), 1);
}

/* The player's text does not pay for the time of a server's: not of its loop,
   not of a slow line, nor of the player's files that it had run again. */
RW_CHILD(runaway_time_of_a_server_is_not_the_players)
{
	char text[256] = "";
	int i;

	rw_setup(1 << 30);
	rw_run("alias t t_round\nalias t_own \"t_theirs;t_slow 3000;t_own\"\n", false);
	rw_run("alias t_srv \"t_slow 3000;t_srv\"\nalias t_theirs t_round\n", true);

	for (i = 0; i < TIMED + 4; i++)
	{
		Q_strlcat(text, "t\n", sizeof(text));
	}

	rw_forget();
	Cbuf_AddText(text);
	Cbuf_AddServerText("t_srv\n");
	Cbuf_AddText("t\nt_mark 1\n");
	Cbuf_AddServerText("t_slow 60000\n");
	Cbuf_AddText("t\nt_mark 5\n");
	rw_to_end(1);
	T_EQ_INT(rounds, TIMED + 4 + 2);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(marks[5], 1);
	T_EQ_INT(rw_said(STOPPED), 1);
	T_EQ_INT(rw_said("a server's"), 1);

	/* nine seconds of the player's, again nine of what stands behind the
	   server's line, which runs in front of the files, and nine of those */
	rw_file("t_rwslow/autoexec.cfg", TXT("%st_slow 9000\nt\nt_mark 6\n", text));
	rw_forget();
	Cbuf_AddText(text);
	Cbuf_AddText("t_slow 9000\n");
	Cbuf_AddServerText("game t_rwslow\n");
	Cbuf_AddText("t_slow 9000\nt\nt_mark 1\n");
	rw_to_end(1);
	T_EQ_STR(Cvar_VariableString("game"), "t_rwslow");
	T_EQ_INT(marks[6], 1);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(rounds, 2 * (TIMED + 4 + 1));
	T_EQ_INT(rw_said(STOPPED), 0);

	/* and yet the player's loop that names a server's alias in each round
	   ends: first the alias is refused, then the loop */
	rw_forget();
	rw_run("t_own\n", false);
	T_CHECK(rounds > TIMED && rounds <= SLOW_ROUNDS + 1);
	T_EQ_INT(rw_said(STOPPED), 2);
	T_EQ_INT(rw_said("a server's"), 1);

	/* and so does one with a server's value in each round: no text of a
	   server's is started there, and the line is the player's */
	rw_run("set t_value \"echo t\"\n", true);
	rw_run("alias t_own \"t_round;$t_value;t_slow 3000;t_own\"\n", false);
	rw_forget();
	rw_run("t_own\n", false);
	T_CHECK(rounds > TIMED && rounds <= SLOW_ROUNDS + 1);
	T_EQ_INT(rw_said(STOPPED), 1);
	T_EQ_INT(rw_said("a server's"), 0);
}

/* A server's value that the player's vstr runs counts as the server's text. */
RW_CHILD(runaway_a_servers_value_by_vstr_is_the_servers)
{
	rw_setup(1 << 30);
	rw_run("set t_theirv t_round\n", true);
	rw_run("alias t_own \"vstr t_theirv;t_slow 3000;t_own\"\n", false);
	rw_forget();
	rw_run("t_own\n", false);
	T_EQ_INT(rw_said(STOPPED), 2);
	T_EQ_INT(rw_said("a server's"), 1);
}

/* ------------------------------------------------------------------ */

/* The config files of a directory: a lot of aliases, and a mark at the end */
static void
rw_player_files(const char *dir, int calls)
{
	static char text[32000];
	int i, len = 0;

	for (i = 0; i < calls; i++)
	{
		len += snprintf(text + len, sizeof(text) - len, "t_mine\n");
	}

	snprintf(text + len, sizeof(text) - len, "t_mark 1\n");
	rw_file(TXT("%s/config.cfg", dir), text);
	rw_file(TXT("%s/autoexec.cfg", dir), "t_mark 6\n");
}

/* A server uses up what it may start, by text that ends by itself, and then
   makes the player's config files run. None of their lines is missing. */
RW_CHILD(runaway_count_of_a_server_is_not_the_players)
{
	static char text[2 * STARTS + 64];
	int over, i;

	rw_setup(1 << 30);
	rw_run("alias t_mine t_round\n", false);
	rw_player_files("t_rwown", 3500);
	rw_player_files("t_rwtwo", 3500);

	/* the limit takes the change of the directory into account */
	for (over = 0; over < 2; over++)
	{
		rw_run("game t_rwtwo\n", false);
		rw_run("alias t t_mark 7\n", true);
		rw_forget();
		text[0] = '\0';

		for (i = 0; i < STARTS - SERVER_GAME_STARTS + over; i++)
		{
			strcpy(text + 2 * i, "t\n");
		}

		Cbuf_AddServerText(text);
		Cbuf_AddServerText("game t_rwown\nt\nt\n");
		rw_to_end(1);
		T_EQ_STR(Cvar_VariableString("game"), over ? "t_rwtwo" : "t_rwown");
		T_EQ_INT(rounds, over ? 0 : 3500);
		T_EQ_INT(marks[1], !over);
		T_EQ_INT(marks[6], !over);
		T_EQ_INT(rw_said(STOPPED), 1);
		T_EQ_INT(rw_said("a server's"), 1);
	}

	/* the directory changed as often as a server may, and more: the files
	   of the last one that was not refused have run whole, once (FIX516) */
	for (over = 0; over < 40; over += 13)
	{
		rw_run("game t_rwtwo\n", false);
		rw_forget();

		for (i = 0; i < SERVER_GAMES + over; i++)
		{
			Cbuf_AddServerText((i & 1) ? "game t_rwtwo\n" : "game t_rwown\n");
		}

		rw_to_end(1);
		T_EQ_STR(Cvar_VariableString("game"), "t_rwtwo");
		T_EQ_INT(marks[1], 1);
		T_EQ_INT(marks[6], 1);
		T_EQ_INT(rounds, 3500);
		T_EQ_INT(rw_said(STOPPED), over > 0);
	}
}

/* A word of the player's config files that a server made an alias of: the
   loop ends in the frame, and every other line of the files has run. */
RW_CHILD(runaway_of_a_server_leaves_the_players_files)
{
	static const char *const bodies[] = {
		"t_round;t_word", "t_round;t_word;t_word", "t_round;game t_wrd;game t_wre",
		"exec t_part.cfg;t_word", "t_round;game t_wrd;game t_wre;t_word", NULL
	};
	int i;

	rw_setup(1 << 30);
	rw_file("t_wrd/autoexec.cfg", "t_word\nt_mark 1\nt_word\nt_mark 5\nt_word\nt_mark 6\n");
	rw_file("t_wre/autoexec.cfg", "t_word\nt_mark 1\nt_word\nt_mark 5\nt_word\nt_mark 6\n");
	rw_file("baseq2/t_part.cfg", "t_round\nt_round\n");

	for (i = 0; bodies[i]; i++)
	{
		rw_run("alias t_word t_round\ngame t_wre\n", false);
		rw_run(TXT("alias t_word \"%s\"\n", bodies[i]), true);
		rw_forget();
		round_cap = strstr(bodies[i], "game") ? 500 : STARTS;
		Cbuf_AddServerText("game t_wrd\n");
		rw_to_end(1);
		T_EQ_INT(rw_said(STOPPED), 1);
		T_EQ_INT(rw_said("a server's"), 1);
		T_CHECK(marks[1] >= 1);
		T_EQ_INT(marks[5], marks[1]);
		T_EQ_INT(marks[6], marks[1]);
		rw_next_command_runs();
	}
}

static int ran_u, ran_v;

static void
T_U_f(void)
{
	ran_u++;
}

static void
T_V_f(void)
{
	ran_v++;
}

/* What is dropped is what the stopped text queued. What waited before it,
   what the player types meanwhile, and the engine's own commands behind a
   change of the directory run. */
RW_CHILD(runaway_drops_only_what_it_queued)
{
	int server;

	rw_setup(1 << 30);
	Cvar_ForceSet("dedicated", "0");
	Cmd_AddCommand("vid_restart", T_Round_f);
	Cmd_AddCommand("snd_restart", T_Round_f);
	Cmd_AddCommand("u", T_U_f);
	Cmd_AddCommand("v", T_V_f);
	rw_file("t_drp/autoexec.cfg", "t_mark 6\n");

	for (server = 0; server < 2; server++)
	{
		rw_run("game t_drq\n", false);
		/* short, so that all it queues has room */
		rw_run("alias t \"u;t;v\"\nalias t_g \"game t_drp\"\n", server);
		rw_forget();
		ran_u = ran_v = 0;
		rw_add("t_key\nt_g\nt\nt_mark 1\n", server);
		Cbuf_AddText("t_mark 5\n");
		rw_to_end(2);
		T_EQ_INT(rw_said(STOPPED), 1);
		/* t_g and the change of the directory count too, and in the
		   player's count so do the two texts that load the config files */
		T_EQ_INT(ran_u, STARTS - (server ? SERVER_GAME_STARTS : 256 + 2) - 1);
		T_EQ_INT(ran_v, 0);
		T_EQ_INT(marks[1], 1);
		T_EQ_INT(marks[4], 1);
		T_EQ_INT(marks[5], 1);
		T_EQ_INT(rounds, 2);
		/* the config files that waited are text that a line queued: they
		   go with the player's own loop, and stay with a server's */
		T_EQ_INT(marks[6], server);
	}

}

/* The rest of a file that a wait stopped in the frame before waits as well
   as any other text: a loop that starts in this frame has not queued it. */
RW_CHILD(runaway_keeps_what_a_wait_left)
{
	rw_setup(1 << 30);
	rw_file("baseq2/t_rest.cfg", "wait\nt_a0\nt_mark 1\n");
	rw_run("alias t_a0 \"t_round;t_a0\"\n", false);
	rw_forget();
	Cbuf_AddText("exec t_rest.cfg\n");
	rw_to_end(3);
	T_EQ_INT(rw_said(STOPPED), 1);
	T_EQ_INT(rounds, STARTS);
	T_EQ_INT(marks[1], 1);
}

/* A command that runs the buffer twice, as a change of the game directory
   can, and goes on: the player types, and the engine leaves a server. */
static void
T_Nest_f(void)
{
	Cbuf_InsertText("t_a0\n");
	Cbuf_Execute();
	Cbuf_Execute();
	T_Key_f();
	Cvar_RestoreGame();
}

RW_CHILD(runaway_stopped_within_a_command)
{
	rw_setup(1 << 30);
	Cmd_AddCommand("t_nest", T_Nest_f);
	rw_run("game t_rwmine\nalias t_a0 \"t_round;t_a0\"\nalias t_ok \"t_mark 1\"\n", false);
	rw_run("game t_rwtheirs\n", true);
	rw_forget();
	Cbuf_AddText("t_nest\nt_ok\n");
	rw_frame();
	T_EQ_INT(rw_said(STOPPED), 1);
	/* what stands behind the command waits for the next frame */
	T_EQ_INT(marks[1] + marks[4], 0);
	T_EQ_STR(Cvar_VariableString("game"), "t_rwmine");

	/* outside of the buffer's lines the count of that run says nothing */
	Cvar_Set("game", "t_rwother");
	T_EQ_STR(Cvar_VariableString("game"), "t_rwother");
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(marks[4], 1);
	rw_run("t_a0\n", false);
	marks[1] = 0;
	Cmd_ExecuteString("t_ok");
	rw_frame();
	T_EQ_INT(marks[1], 1);
}

/* An error ends the lines that run, and the Cbuf_Execute calls with them. */
RW_CHILD(runaway_count_after_an_error)
{
	int i;
	const int n = GAMES;

	rw_setup(1 << 30);
	rw_file("t_err/autoexec.cfg", "t_drop\n");

	for (i = 0; i < 40; i++)
	{
		rw_run("game \"\"\n", false);
		Cbuf_AddText("game t_err\n");
		T_EXPECT_DROP(Cbuf_Execute());
		t_console_rearm();
		rw_to_end(2);
	}

	rw_forget();
	rw_next_command_runs();
	rw_games_child((void *)&n);
}

/* An error ends a run too: the time since an older run is not given to a
   server's text that runs as the connection ends. The minute between a run and
   an error that comes in none is not the server's. */
static void
rw_error_child(void *arg)
{
	const qboolean between = *(const int *)arg;
	int i;

	rw_setup(1 << 30);
	stub_client_connect();
	Cvar_Get("t_rwvar", "3", 0);
	Cmd_AddCommand("disconnect", CL_Disconnect_f);
	rw_file("t_rwhome/autoexec.cfg", "t_rwvar 3\nt_mark 6\n");
	rw_file("t_rwsrv/autoexec.cfg", "t_mark 5\n");
	rw_run("game t_rwhome\n", false);
	rw_run("alias t t_mark 7\nalias t_rwvar \"t_round;t_slow 3000;t_rwvar\"\ngame t_rwsrv\n", true);
	cbuf_test_usec += 3600000000LL;
	rw_forget();
	Cbuf_NewFrame();

	for (i = 0; i < TIMED; i++)
	{
		Cbuf_AddServerText("t\n");
	}

	if (between)
	{
		Cbuf_Execute();
		cbuf_test_usec += 60000000;
		T_EXPECT_DROP(CL_Disconnect_f());
	}
	else
	{
		Cbuf_AddServerText("disconnect\n");
		T_EXPECT_DROP(Cbuf_Execute());
	}

	t_console_rearm();
	CL_Drop();
	T_EQ_INT(marks[7], TIMED);
	T_CHECK(rounds > 1 && rounds <= SLOW_ROUNDS + 1);
	T_EQ_INT(marks[6], 1);
}

TEST(runaway_time_after_an_error)
{
	int between;

	for (between = 0; between < 2; between++)
	{
		rw_child(rw_error_child, &between, between ? "between two runs" : "in a run");
	}
}

/* A line that ends every line that runs, as Com_Error does, and comes back:
   the count of the calls does not go below zero, and the next runs have
   their bound. */
RW_CHILD(runaway_count_after_a_reset)
{
	int i;

	rw_setup(STARTS + 1);
	Cmd_AddCommand("t_reset", Cbuf_ResetSource);
	rw_run("alias t_a0 \"t_round;t_a0\"\n", false);

	for (i = 0; i < 2; i++)
	{
		rw_run("t_reset\n", false);
		rw_forget();
		rw_run("t_a0\n", false);
		T_EQ_INT(rounds, STARTS);
		T_EQ_INT(rw_said(STOPPED), 1);
		rw_next_command_runs();
	}
}

/* ------------------------------------------------------------------ */

/* A server's messages that name a game directory (FIX516). They take from the
   count that its text has, and each of them loads the player's files. */

#define TOO_OFTEN "Server changed the game directory too often in one frame, last to "

/* Loads of the files of a directory: t_mark <n> in the autoexec.cfg */
static void
rw_dir(const char *dir, int mark)
{
	rw_file(TXT("%s/yq2.cfg", dir), ""); /* an older test's is gone */
	rw_file(TXT("%s/config.cfg", dir), TXT("set t_from %s\n", dir));
	rw_file(TXT("%s/autoexec.cfg", dir), TXT("t_round\nt_mark %d\n", mark));
}

static void
rw_dirs_setup(void)
{
	rw_setup(1 << 30);
	stub_client_connect();
	Cvar_Get("t_from", "", 0);
	rw_dir("a", 1);
	rw_dir("b", 5);
	rw_dir("t_mine", 6);
	rw_run("game t_mine\n", false);
	rw_forget();
	Cbuf_NewFrame();
}

/* The player's own directory is in force, and its files have run once */
static void
rw_is_home(void)
{
	T_EQ_STR(Cvar_VariableString("game"), "t_mine");
	T_EQ_STR(Cvar_VariableString("t_from"), "t_mine");
	T_EQ_INT(marks[6], 1);
	T_CHECK(!Cvar_ServerWrote("game"));
}

static void
rw_begin_message(void)
{
	static byte buf[MAX_MSGLEN];

	SZ_Init(&net_message, buf, sizeof(buf));
}

/* Adds a connect message that names dir, if there is room */
static qboolean
rw_name(const char *dir)
{
	if (net_message.cursize + 14 + (int)strlen(dir) > net_message.maxsize)
	{
		return false;
	}

	MSG_WriteByte(&net_message, svc_serverdata);
	MSG_WriteLong(&net_message, PROTOCOL_VERSION);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteString(&net_message, dir);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteString(&net_message, "");
	return true;
}

static void
rw_parse(void)
{
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
}

/* The connection ends, as Com_Error ends it in the client */
static void
rw_parse_drops(const char *last)
{
	T_EXPECT_DROP(rw_parse());
	T_EQ_INT(rw_said(TXT(TOO_OFTEN "%s\n", last)), 1);
	T_EQ_INT(rw_said(STOPPED), 0);
	t_console_rearm();
	CL_Drop();
	T_EQ_INT(cls.state, ca_disconnected);
}

/* The largest message there is, full of names that take turns */
RW_CHILD(server_names_directories_in_a_full_message)
{
	int n = 0;

	rw_dirs_setup();
	rw_begin_message();

	while (rw_name((n & 1) ? "b" : "a"))
	{
		n++;
	}

	T_EQ_INT(n, MAX_MSGLEN / 15);
	T_CHECK(net_message.maxsize - net_message.cursize < 15);
	rw_parse_drops("a");
	T_EQ_INT(marks[1] + marks[5], SERVER_GAMES);
	T_EQ_INT(rounds, SERVER_GAMES + 1);
	rw_is_home();
	rw_next_command_runs();
}

/* Up to the limit the last name is in force, with its files loaded once for
   each; one more ends the connection. The next frame begins anew. */
RW_CHILD(server_names_directories_up_to_the_limit)
{
	int n, i, frame;

	for (n = 1; n <= SERVER_GAMES + 1; n++)
	{
		const char *last = (n & 1) ? "a" : "b";

		rw_dirs_setup();
		rw_begin_message();

		for (i = 0; i < n; i++)
		{
			rw_name((i & 1) ? "b" : "a");
		}

		if (n > SERVER_GAMES)
		{
			rw_parse_drops(last);
			T_EQ_INT(rounds, SERVER_GAMES + 1);
			rw_is_home();
			continue;
		}

		rw_parse();
		T_EQ_STR(Cvar_VariableString("game"), last);
		T_EQ_STR(Cvar_VariableString("t_from"), last);
		T_EQ_STR(cl.gamedir, last);
		T_EQ_INT(rounds, n);
		T_EQ_INT(cls.state, ca_connected);
		T_EQ_INT(rw_said(TOO_OFTEN) + rw_said(STOPPED), 0);
	}

	/* four in each of ten frames */
	rw_dirs_setup();

	for (frame = 1; frame <= 10; frame++)
	{
		Cbuf_NewFrame();
		rw_begin_message();

		for (i = 0; i < SERVER_GAMES; i++)
		{
			rw_name((i & 1) ? "b" : "a");
		}

		rw_parse();
		T_EQ_INT(rounds, frame * SERVER_GAMES);
	}

	T_EQ_INT(rw_said(TOO_OFTEN) + rw_said(STOPPED), 0);
}

/* Messages and text have one count, in each order of the two; and so has the
   other text that a server's text starts. */
RW_CHILD(server_names_directories_by_message_and_by_text)
{
	int order, i;

	for (order = 0; order < 1 << (SERVER_GAMES + 1); order++)
	{
		rw_dirs_setup();

		for (i = 0; i < SERVER_GAMES + 1; i++)
		{
			const char *dir = (i & 1) ? "b" : "a";

			if (!(order & (1 << i)))
			{
				Cbuf_AddServerText(TXT("game %s\n", dir));
				Cbuf_Execute();
				T_EQ_INT(rw_said(STOPPED "game a\", a server's"), i == SERVER_GAMES);
				T_EQ_STR(Cvar_VariableString("game"), (i == SERVER_GAMES) ? "b" : dir);
				continue;
			}

			rw_begin_message();
			rw_name(dir);

			if (i == SERVER_GAMES)
			{
				rw_parse_drops(dir);
				rw_is_home();
				continue;
			}

			rw_parse();
			T_EQ_STR(Cvar_VariableString("game"), dir);
		}

		T_EQ_INT(marks[1] + marks[5], SERVER_GAMES);
	}

	/* one text of an alias, and there is room for one directory less */
	rw_dirs_setup();
	rw_run("alias t t_round\nt\n", true);
	rw_begin_message();

	for (i = 0; i < SERVER_GAMES; i++)
	{
		rw_name((i & 1) ? "b" : "a");
	}

	rw_parse_drops("b");
	T_EQ_INT(marks[1] + marks[5], SERVER_GAMES - 1);
}

/* What changes nothing is not counted: the name that is in force, one that
   waits because a demo or a game runs here, and one that is refused. */
RW_CHILD(server_names_that_change_no_directory)
{
	static const char *const names[][2] = {{"a", "a"}, {"", "baseq2"}, {"x;y", "x\"y"}, {"a", "b"}};
	int i, n;

	for (i = 0; i < 4; i++)
	{
		rw_dirs_setup();
		rw_begin_message();
		Com_SetServerState((i == 3) ? 4 : 0); /* ss_demo */

		if (i == 1)
		{
			rw_run("game \"\"\n", false);
			Cbuf_NewFrame();
		}

		for (n = 0; rw_name(names[i][n & 1]); n++)
		{
		}

		T_CHECK(n > 3 * SERVER_GAMES);
		rw_parse();
		T_EQ_INT(cls.state, ca_connected);
		T_EQ_INT(rounds, i == 0);
		T_EQ_INT(rw_said(TOO_OFTEN), 0);
		T_EQ_STR(Cvar_VariableString("game"), (i == 0) ? "a" : (i == 1) ? "" : "t_mine");
		T_EQ_INT(rw_said("invalid info cvar value"), (i == 2) ? n : 0);
	}

	Com_SetServerState(0);
}

/* All that a server and the player do on the way in and out, in one frame: a
   server with a mod, a new level there, another server with another mod, the
   way back. The settings are those of the directory each time. */
RW_CHILD(server_names_a_directory_as_ever)
{
	static const char *const dirs[] = {"a", "a", "b", ""};
	int i;

	rw_dirs_setup();

	for (i = 0; i < 4; i++)
	{
		if (i >= 2)
		{
			CL_Disconnect();
			T_EQ_STR(Cvar_VariableString("game"), "t_mine");
			T_EQ_STR(Cvar_VariableString("t_from"), "t_mine");
			cls.state = ca_connected;
		}

		rw_begin_message();
		rw_name(dirs[i]);
		rw_parse();
		T_EQ_STR(Cvar_VariableString("game"), dirs[i][0] ? dirs[i] : "t_mine");
		T_EQ_STR(Cvar_VariableString("t_from"), dirs[i][0] ? dirs[i] : "t_mine");
	}

	CL_Disconnect();
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(marks[5], 1);
	T_EQ_INT(marks[6], 2);
	T_EQ_STR(userGivenGame, "t_mine");
	T_EQ_INT(rw_said(TOO_OFTEN) + rw_said(STOPPED), 0);
}

/* The player's settings behind the end: long files of theirs load whole, and
   the config.cfg that the engine writes as the connection ends, and at home
   later, hold what they held. */
qboolean cmds_CL_WriteConfiguration(void); /* cl_main.c, in stub_client_cmds.c */

/* Not while the server names directories: each change would write the long
   file of the one that is left anew, and a short one would load next. */
static qboolean
rw_write_at_the_end(void)
{
	return cls.state != ca_disconnected || cmds_CL_WriteConfiguration();
}

RW_CHILD(server_names_directories_and_the_settings_stay)
{
	static const char *const dirs[] = {"a", "b", "t_mine"};
	static char text[32000];
	int i, j, len;

	stub_whole_client = 1;
	stub_write_configuration = rw_write_at_the_end;
	rw_dirs_setup();
	rw_run("game \"\"\nalias t t_round\n", false);

	for (i = 0; i < 3; i++)
	{
		for (j = 0, len = 0; j < 3500; j++)
		{
			len += snprintf(text + len, sizeof(text) - len, "t\n");
		}

		snprintf(text + len, sizeof(text) - len, "set t_from %s a\n", dirs[i]);
		rw_file(TXT("%s/config.cfg", dirs[i]), text);
	}

	rw_run("game t_mine\n", false);
	T_EQ_STR(Cvar_VariableString("t_from"), "t_mine");
	rw_forget();
	Cbuf_NewFrame();
	rw_begin_message();

	while (rw_name((net_message.cursize / 15 & 1) ? "b" : "a"))
	{
	}

	rw_parse_drops("a");
	rw_is_home();
	T_EQ_INT(rounds, (SERVER_GAMES + 1) * 3501);
	T_CHECK(cmds_CL_WriteConfiguration());
	rw_run("game \"\"\n", false);
	rounds = 0;

	for (i = 0; i < 3; i++)
	{
		rw_run(TXT("set t_from none\ngame %s\n", dirs[i]), false);
		T_EQ_STR(Cvar_VariableString("t_from"), dirs[i]);
		/* the engine wrote the last one that was in force, and the player's */
		T_EQ_INT(rounds, (i == 0) ? 3501 : 1);
		rounds = 0;
	}

	T_EQ_INT(rw_said("holds settings that this session has not loaded"), 0);
}

/* 17 texts within six seconds: whole alone, and too many beside another one */
static const char *
rw_slow_text(int mark)
{
	char text[256] = "";
	int i;

	for (i = 0; i < TIMED; i++)
	{
		Q_strlcat(text, "t\n", sizeof(text));
	}

	return TXT("%st_slow 6000\nt\nt_mark %d\n", text, mark);
}

/* A wait that is not over while the message is read */
static void
rw_wait_lasts(void)
{
	T_CHECK(cmd_wait > 0);
	cmd_wait = Sys_Milliseconds() + 60000;
}

static void
rw_wait_begins(void)
{
	Cbuf_AddText("wait\n");
	rw_frame();
	rw_wait_lasts();
}

/* Config files of the player's that run whole when they are loaded alone do so
   when a server has them loaded, slow ones too, and so does the player's text
   beside them. */
RW_CHILD(server_has_slow_config_files_loaded)
{
	int i, waits;

	rw_dirs_setup();
	rw_run("alias t t_round\n", false);
	rw_file("a/autoexec.cfg", rw_slow_text(1));
	rw_file("b/autoexec.cfg", rw_slow_text(5));
	rw_file("t_mine/autoexec.cfg", rw_slow_text(6));

	/* as many changes as a server's lines may make, and in as many frames:
	   the files of the last directory are loaded once */
	for (waits = 0; waits < 2; waits++)
	{
		rw_run("game t_mine\n", false);
		rw_forget();

		for (i = 0; i < SERVER_GAMES; i++)
		{
			Cbuf_AddServerText(TXT("game %s\n%s", (i & 1) ? "b" : "a", waits ? "wait\n" : ""));
		}

		rw_to_end(waits ? SERVER_GAMES + 1 : 1);
		T_EQ_STR(Cvar_VariableString("t_from"), "b");
		T_EQ_INT(marks[1], 0);
		T_EQ_INT(marks[5], 1);
		T_EQ_INT(rw_said(STOPPED), 0);
	}

	/* the player's text in front of the files, and behind them: they wait for
	   the next frame there */
	for (waits = 0; waits < 2; waits++)
	{
		rw_run("game t_mine\n", false);
		rw_forget();
		Cbuf_AddServerText("game a\n");

		if (waits)
		{
			Cbuf_AddText("wait\n");
			rw_frame();
		}

		Cbuf_AddText(rw_slow_text(7));
		rw_to_end(1);
		T_EQ_INT(marks[1], 1);
		T_EQ_INT(marks[7], 1);
		T_EQ_INT(rw_said(STOPPED), 0);
	}

	/* the same with a message, behind the rest of a file that waits */
	rw_file("a/autoexec.cfg", TXT("wait\n%s", rw_slow_text(1)));
	rw_run("game t_mine\n", false);
	rw_forget();
	Cbuf_AddServerText("game a\n");
	rw_frame();
	rw_wait_lasts();
	rw_begin_message();
	rw_name("b");
	rw_parse();
	T_EQ_INT(marks[1] + marks[5], 0);
	rw_to_end(1);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(marks[5], 1);
	T_EQ_INT(rw_said(STOPPED), 0);

	/* and as the connection ends */
	rw_forget();
	Cbuf_AddServerText("game a\n");
	rw_frame();
	rw_wait_lasts();
	CL_Disconnect();
	T_EQ_INT(marks[1] + marks[6], 0);
	rw_to_end(1);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(marks[6], 1);
	T_EQ_INT(rw_said(STOPPED), 0);
}

/* A connection ends within a line, as in CL_Connect_f */
static void
T_Leave_f(void)
{
	cls.state = ca_connecting;
	CL_Disconnect();
}

static void
T_Latched_f(void)
{
	Cvar_GetLatchedVars();
}

/* t_state <n>: of the game that runs here; any but 0 has a directory wait */
static void
T_State_f(void)
{
	Com_SetServerState(strtol(Cmd_Argv(1), NULL, 10));
}

static const char *leave_steps[2 * (SERVER_GAMES + 2)];
static int leave_step;

/* Queues the next step: behind the files that are loaded now */
static void
T_Step_f(void)
{
	if (leave_step < (int)ARRLEN(leave_steps) && leave_steps[leave_step])
	{
		Cbuf_AddText(leave_steps[leave_step++]);
	}
}

/* The way back to the player's directory has such a limit behind each change that
   a server has in a frame, and behind one of a frame before: slow text of the
   player's stands in front of each, in one run. One more counts as the player's
   text, as a loop can go that way. */
RW_CHILD(server_has_files_loaded_at_each_end_of_a_connection)
{
	const char *leave;
	int ends, i;

	for (ends = SERVER_GAMES + 1; ends <= SERVER_GAMES + 2; ends++)
	{
		rw_dirs_setup();
		Cmd_AddCommand("t_leave", T_Leave_f);
		Cmd_AddCommand("t_latched", T_Latched_f);
		Cmd_AddCommand("t_state", T_State_f);
		Cmd_AddCommand("t_step", T_Step_f);
		rw_file("t_mine/autoexec.cfg", rw_slow_text(6));
		rw_run("alias t t_round\n", false);
		rw_run("set t_va a\nset t_vb b\ngame a\n", true);
		leave = TXT("%st_leave\nt_step\n", rw_slow_text(7));

		for (i = 0; i < SERVER_GAMES + 2; i++)
		{
			leave_steps[2 * i] = (i >= ends) ? NULL : leave;
			leave_steps[2 * i + 1] = (i + 1 >= ends) ? NULL :
				(i == SERVER_GAMES) ? "t_state 2\ngame $t_va\nt_state 0\nt_latched\nt_step\n" :
				(i & 1) ? "game $t_va\nt_step\n" : "game $t_vb\nt_step\n";
		}

		rw_forget();
		leave_step = 0;
		Cbuf_AddText("t_step\n");
		rw_to_end(1);
		T_EQ_STR(Cvar_VariableString("game"), "t_mine");
		T_EQ_INT(marks[7], ends);
		T_EQ_INT(marks[6], SERVER_GAMES + 1);
		T_EQ_INT(rw_said(STOPPED), ends - (SERVER_GAMES + 1));
	}
}

/* A load that waits since an older run is replaced by a newer one, and the
   player's text behind that is stopped: the directory in force has its files
   loaded all the same, as a load waited before this run began. */
RW_CHILD(runaway_leaves_the_load_that_waited)
{
	static const struct
	{
		const char *yq2;   /* a/yq2.cfg. If it is empty, a message names a */
		const char *typed; /* in the run before that */
		int aliases;       /* so many texts in front of a "game b" behind it */
		const char *game;  /* in force at the end, with its files loaded */
	} rows[] = {
		{ "wait\nt_loop\n", "game a\n", 0, "a" },
		{ "wait\ngame b\nt_loop\n", "game a\n", 0, "b" },
		{ "", "wait\ngame b\nt_loop\n", 0, "b" },
		{ "", "wait\nt_leave\nt_loop\n", 0, "t_mine" },
		/* two runs with a loop in each */
		{ "", "wait\nt_loop\ngame b\nt_loop\n", 0, "b" },
		/* the stop comes as the first and as the last line of the load is queued */
		{ "wait\n", "game a\n", STARTS - STARTS / 16, "b" },
		{ "wait\n", "game a\n", STARTS - STARTS / 16 - 1, "b" },
	};
	size_t r;
	int i;

	for (r = 0; r < ARRLEN(rows); r++)
	{
		const char *game = rows[r].game;

		rw_dirs_setup();
		Cmd_AddCommand("t_leave", T_Leave_f);
		rw_file("a/yq2.cfg", rows[r].yq2);
		rw_run("set t_from none\nalias t_loop t_loop\nalias t t_round\n", false);
		rw_forget();
		Cbuf_AddText(rows[r].typed);
		rw_frame();
		rw_wait_lasts();

		if (!rows[r].yq2[0])
		{
			rw_begin_message();
			rw_name("a");
			rw_parse();
		}

		if (rows[r].aliases)
		{
			Cbuf_InsertText("game b\n");
		}

		for (i = 0; i < rows[r].aliases; i++)
		{
			Cbuf_InsertText("t\n");
		}

		T_EQ_STR(Cvar_VariableString("t_from"), "none");
		rw_to_end(6);
		T_CHECK(rw_said(STOPPED) == 1 + (r == 4));
		T_EQ_STR(Cvar_VariableString("game"), game);
		T_EQ_STR(Cvar_VariableString("t_from"), game);
		T_EQ_INT(marks[1], !strcmp(game, "a"));
		T_EQ_INT(marks[5], !strcmp(game, "b"));
		T_EQ_INT(marks[6], !strcmp(game, "t_mine"));
		rw_next_command_runs();
	}
}

/* Files that name each other's directory, while such a load waits: what stays of
   it is no more than what waited, so the loop is not there again in each frame. */
RW_CHILD(runaway_does_not_begin_again_with_the_load_that_waited)
{
	static const char *const files[] = {"default.cfg", "yq2.cfg", "config.cfg", "autoexec.cfg"};
	int which, i;

	for (which = 1; which < 1 << ARRLEN(files); which++)
	{
		rw_dirs_setup();
		rw_wait_begins();

		for (i = 0; i < (int)ARRLEN(files); i++)
		{
			const qboolean names = (which & (1 << i)) != 0;

			rw_file(TXT("a/%s", files[i]), names ? "t_round\ngame b\n" : "");
			rw_file(TXT("b/%s", files[i]), names ? "t_round\ngame a\n" : "");
		}

		rw_begin_message();
		rw_name("a");
		rw_parse();
		rounds = 0;
		rw_to_end(ARRLEN(files) + 1);
		T_CHECK(rounds > GAMES);
		T_CHECK(rw_said(STOPPED) >= 1 && rw_said(STOPPED) <= (int)ARRLEN(files) + 1);
		rw_file("a/default.cfg", "");
		rw_file("b/default.cfg", "");
		rw_next_command_runs();
	}
}

/* The same for the count of texts: 3500 aliases of the player's wait, and 3500
   are in the files that a message, a server's line and the end of the
   connection have loaded. */
RW_CHILD(server_has_long_config_files_loaded)
{
	static char text[2 * 3500 + 64];
	int i, way;

	rw_dirs_setup();
	rw_run("alias t_mine t_round\nalias t t_round\n", false);
	rw_player_files("a", 3500);
	rw_player_files("t_mine", 3500);

	for (i = 0; i < 3500; i++)
	{
		strcpy(text + 2 * i, "t\n");
	}

	strcat(text, "t_mark 5\n");

	for (way = 0; way < 4; way++)
	{
		rw_run((way != 2) ? "game t_mine\n" : "game a\n", way == 2);
		rw_forget();

		if (way == 1)
		{
			Cbuf_AddServerText("game a\n");
		}

		Cbuf_AddText((way == 3) ? "wait\nt_drop\n" : "wait\n");
		Cbuf_AddText(text);
		rw_frame();
		rw_wait_lasts();

		if (way == 0 || way == 3)
		{
			rw_begin_message();
			rw_name("a");
			rw_parse();
		}
		else if (way == 2)
		{
			CL_Disconnect();
		}

		T_EQ_INT(rounds, 0);

		if (way == 3)
		{
			T_EXPECT_DROP(rw_frame()); /* the load waits over an error, too */
		}

		rw_to_end(1);
		T_EQ_STR(Cvar_VariableString("game"), (way != 2) ? "a" : "t_mine");
		T_EQ_INT(rounds, 2 * 3500);
		T_EQ_INT(marks[5], 1);
		T_EQ_INT(marks[1], 1);
		T_EQ_INT(marks[6], 1);
		T_EQ_INT(rw_said(STOPPED), 0);
	}
}

/* Such files have a limit more, and not one for each line of the load. Files
   whose directory waited for the next game have the player's alone, also when a
   connection has ended in front of it. */
RW_CHILD(server_has_too_long_config_files_loaded)
{
	static char text[2 * 16000 + 1];
	int i;

	rw_dirs_setup();
	Cmd_AddCommand("t_latched", T_Latched_f);
	rw_run("alias t t_round\n", false);

	for (i = 0; i < 16000; i++)
	{
		strcpy(text + 2 * i, "t\n");
	}

	rw_file("a/autoexec.cfg", text);
	rw_file("t_mine/autoexec.cfg", text);

	/* the player starts that game, or the one that runs here does */
	for (i = 0; i < 2; i++)
	{
		cls.state = ca_connected;
		rw_forget();
		Cbuf_AddServerText("game a\n");
		rw_to_end(1);
		T_CHECK(rounds >= STARTS && rounds <= 2 * STARTS);
		T_EQ_INT(rw_said(STOPPED), 1);

		Com_SetServerState(2); /* ss_game: any nonzero state latches */
		CL_Disconnect();
		Com_SetServerState(0);
		T_EQ_STR(Cvar_VariableString("game"), "a");
		rw_forget();
		(i ? Cbuf_AddGameText : Cbuf_AddText)("t_latched\n");
		rw_to_end(1);
		T_EQ_STR(Cvar_VariableString("game"), "t_mine");
		T_CHECK(rounds > STARTS / 2 && rounds < STARTS);
		T_EQ_INT(rw_said(STOPPED), 1);
	}
}

/* The player's text has started as much as it may, and no more, in front of a
   server's change of the directory: the files run whole. */
RW_CHILD(server_has_files_loaded_behind_the_players_last_text)
{
	int i;

	rw_dirs_setup();
	rw_run("alias t t_round\n", false);
	rw_forget();

	for (i = 0; i < STARTS; i++)
	{
		Cbuf_AddText("t\n");
	}

	Cbuf_AddServerText("game a\n");
	rw_to_end(1);
	T_EQ_INT(rounds, STARTS + 1);
	T_EQ_INT(marks[1], 1);
	T_EQ_INT(rw_said(STOPPED), 0);
}

/* A loop of the player's in the files of two directories, in front of which a
   server's alias names the other one: the load that waits is dropped with the
   loop, as what else lines have queued, and does not begin it in each frame. */
RW_CHILD(server_has_files_loaded_in_a_players_loop)
{
	rw_dirs_setup();
	rw_run("alias t_loop t_loop\n", false);
	rw_run("alias t_to_a \"game a\"\nalias t_to_b \"game b\"\n", true);
	rw_file("a/autoexec.cfg", "t_round\nt_to_b\nt_loop\n");
	rw_file("b/autoexec.cfg", "t_round\nt_to_a\nt_loop\n");
	rw_forget();
	Cbuf_AddServerText("game a\n");
	rw_to_end(1);
	T_EQ_INT(rounds, 1);
	T_EQ_INT(rw_said(STOPPED), 1);
	rw_next_command_runs();
}

/* t_queues: a command that queues a line; t_whose says whose that line is */
static void
T_Queues_f(void)
{
	Cbuf_AddText("wait\nt_whose\n");
}

static void
T_Whose_f(void)
{
	T_Mark_f();
	marks[3] += Cbuf_ExecutingLineForServer() && Cbuf_ExecutingServerText();
}

/* What a line of the player's files queues with a server's value in it is no
   line of the load itself: it stays when another load comes, and it is still
   one that a server made run, which is not sent to it. */
RW_CHILD(server_names_a_directory_and_a_line_with_its_value_waits)
{
	rw_dirs_setup();
	Cmd_AddCommand("t_queues", T_Queues_f);
	Cmd_AddCommand("t_whose", T_Whose_f);
	rw_run("set t_theirs x\n", true);
	rw_file("a/autoexec.cfg", "t_queues $t_theirs\n");
	rw_forget();
	Cbuf_AddServerText("game a\n");
	rw_frame();
	rw_wait_lasts();
	rw_begin_message();
	rw_name("b");
	rw_parse();
	rw_to_end(1);
	T_EQ_INT(marks[0], 1);
	T_EQ_INT(marks[3], 1);
	T_EQ_INT(marks[5], 1);
}

/* Only the load that waits is replaced by the next one: what the player typed
   and what a file still has to say behind a wait runs, each once. */
RW_CHILD(server_names_a_directory_while_files_wait)
{
	rw_dirs_setup();
	rw_file("a/yq2.cfg", "t_mark 2\nwait\nt_mark 3\n");
	Cbuf_AddServerText("game a\n");
	rw_frame();
	Cbuf_AddText("t_mark 7\n");
	rw_wait_lasts();
	rw_begin_message();
	rw_name("b");
	rw_parse();
	rw_to_end(1);
	T_EQ_INT(marks[2], 1);
	T_EQ_INT(marks[3], 1);
	T_EQ_INT(marks[7], 1);
	T_EQ_INT(marks[1], 0);
	T_EQ_INT(marks[5], 1);
	T_EQ_STR(Cvar_VariableString("t_from"), "b");
}

/* A saved game that is chosen on the menu's page while files wait (FIX517): the
   key's line runs once in the directory that was in use then, also behind a
   change that is refused and behind a stop, and not in another one. It is no
   line of the load beside it, which another load replaces or a stop leaves. */
static void
rw_choose_slot(void)
{
	const cbufline_t key = Cbuf_BeginKey();
	const cbufline_t slots = Cbuf_BeginSlots();

	Cbuf_AddLine("t_mark 4");
	Cbuf_EndKey(slots);
	Cbuf_EndKey(key);
}

RW_CHILD(server_names_directories_and_a_saved_game_is_chosen)
{
	static const struct
	{
		const char *names[SERVER_GAMES + 1]; /* by messages in front of the key */
		const char *line, *message; /* behind it, by a server's line or message */
		qboolean loop;              /* and a loop of the player's */
		const char *game;           /* in force at the end */
		int runs;                   /* the key's line */
	} rows[] = {
		{{"a", "b", "a"}, "b", NULL, false, "b", 0},
		{{"a", "b", "a", "b"}, "a", NULL, false, "b", 1},
		{{"a", "b", "a", "b"}, NULL, "a", false, "t_mine", 0},
		{{"a", "t_mine", "a", "t_mine"}, NULL, "a", false, "t_mine", 1},
		{{"a"}, NULL, NULL, true, "a", 1},
		{{"a"}, NULL, "b", true, "b", 0},
	};
	int r, i;

	for (r = 0; r < (int)ARRLEN(rows); r++)
	{
		const int *loads = &marks[!strcmp(rows[r].game, "a") ? 1 :
			!strcmp(rows[r].game, "b") ? 5 : 6];

		rw_dirs_setup();
		rw_run("alias t_loop t_loop\n", false);

		if (rows[r].loop)
		{
			rw_wait_begins(); /* the load waits when the key comes */
		}

		rw_begin_message();

		for (i = 0; rows[r].names[i]; i++)
		{
			rw_name(rows[r].names[i]);
		}

		rw_parse();

		if (rows[r].line)
		{
			Cbuf_AddServerText(TXT("game %s\n", rows[r].line));
		}

		rw_choose_slot();
		marks[1] = marks[5] = marks[6] = 0;

		if (rows[r].message)
		{
			/* the message runs what waits first, if it may (CL_ParseServerMessage) */
			cmd_wait = Sys_Milliseconds() + 60000;
			rw_begin_message();
			rw_name(rows[r].message);

			if (rows[r].loop)
			{
				rw_parse();
			}
			else
			{
				rw_parse_drops(rows[r].message);
			}
		}

		if (rows[r].loop)
		{
			Cbuf_InsertText("t_loop\n");
			rw_frame();
			T_EQ_INT(rw_said(STOPPED), 1);
			T_EQ_INT(marks[4], 0);
		}

		cmd_wait = 0;
		Cbuf_Execute(); /* in the same frame */
		T_EQ_INT(cmd_text.cursize, 0);
		T_EQ_STR(Cvar_VariableString("game"), rows[r].game);
		T_EQ_INT(marks[4], rows[r].runs);
		T_EQ_INT(rw_said("no game loaded or saved from the menu"), !rows[r].runs);
		T_EQ_INT(*loads, (r == 1 || r == 3) ? 0 : 1);
		T_EQ_INT(marks[1] + marks[5] + marks[6], *loads);
		rw_next_command_runs();
	}
}

/* The text of the game that runs here is a server's in this too: a slow line
   of it takes none of the player's time, and its loop is dropped. */
RW_CHILD(runaway_of_the_running_game_as_a_servers)
{
	int i;

	rw_setup(1 << 30);
	Cmd_AddCommand("u", T_U_f);
	Cmd_AddCommand("v", T_V_f);
	rw_run("alias t t_round\n", false);
	rw_forget();

	for (i = 0; i < TIMED; i++)
	{
		Cbuf_AddText("t\n");
	}

	Cbuf_AddGameText("t_slow 60000\n");
	Cbuf_AddText("t\nt_mark 5\n");
	rw_to_end(1);
	T_EQ_INT(rounds, TIMED + 1);
	T_EQ_INT(marks[5], 1);
	T_EQ_INT(rw_said(STOPPED), 0);

	Cbuf_AddGameText("alias t_g \"u;t_g;v\"\n");
	rw_to_end(1);
	rw_forget();
	ran_u = ran_v = 0;
	Cbuf_AddGameText("t_g\n");
	rw_to_end(1);
	T_EQ_INT(ran_u, STARTS);
	T_EQ_INT(ran_v, 0);
	T_EQ_INT(rw_said("a server's"), 1);
}

/* ------------------------------------------------------------------ */

#define WALKS 5 /* in one child */

static unsigned walk_seed;

static int
rw_rand(int n)
{
	walk_seed = walk_seed * 1103515245u + 12345u;
	return (int)((walk_seed >> 16) & 0x7fff) % n;
}

/* Any text that runs any other: every name has a text of up to four lines
   that run names. Whatever it is, it ends within a frame for each line that
   waited, and the next command runs. */
static void
rw_walk_child(void *arg)
{
	const int from = *(const int *)arg;
	int walk, way, k, i;

	rw_setup(1 << 30);

	for (walk = from; walk < from + WALKS; walk++)
	{
		walk_seed = walk * 7919 + 1;

		for (way = 0; way < WAYS; way++)
		{
			for (k = 0; k < 2; k++)
			{
				char body[512] = "t_mark 7";
				const int n = 1 + rw_rand(4);

				if (way == MACRO)
				{
					Q_strlcpy(body, rw_call(rw_rand(WAYS), rw_rand(2), true), sizeof(body));
				}

				for (i = 0; i < n && way != MACRO; i++)
				{
					Q_strlcat(body, ";", sizeof(body));
					Q_strlcat(body, rw_call(rw_rand(WAYS), rw_rand(2), false), sizeof(body));
					/* a change of the directory runs what waits here first */
					Q_strlcat(body, ";t_mark 7", sizeof(body));
				}

				rw_define(way, k, body, rw_rand(2));
			}
		}

		rw_forget();

		for (i = 0; i < 4; i++)
		{
			const char *text = TXT("%s\n", rw_call(rw_rand(WAYS), rw_rand(2), false));

			switch (rw_rand(3))
			{
				case 0: Cbuf_AddText(text); break;
				case 1: Cbuf_AddGameText(text); break;
				default: Cbuf_AddServerText(text); break;
			}
		}

		/* a change of the directory is two commands */
		rw_to_end(9);
		T_CHECK(stack_used < (2 << 20));
		rw_next_command_runs();
	}
}

TEST(runaway_random_text_ends)
{
	const unsigned saved = t_child_timeout;
	int from;

	t_child_timeout = 60;

	for (from = 0; from < 60; from += WALKS)
	{
		rw_child(rw_walk_child, &from, TXT("from walk %d", from));
	}

	t_child_timeout = saved;
}
