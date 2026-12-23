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
 * Text of the console that starts itself again ends with one line, and the
 * game goes on (FIX507). The ways are in docs/runbook/FIX507.md.
 *
 * Each case runs in a child with a time limit. A loop is counted by its own
 * text (t_round), and the child gives up behind a number of rounds that no
 * limit allows: without a limit the test is red at once, and neither the
 * suite nor the stack of the computer has to end the loop.
 *
 * =======================================================================
 */

#include <stdarg.h>
#include <unistd.h>

#include "test.h"

extern sizebuf_t cmd_text;             /* src/common/cmdparser.c */
extern int cmd_wait;                   /* src/common/cmdparser.c */
extern char userGivenGame[MAX_QPATH];  /* src/common/frame.c */

#define STOPPED "Stopped at \""

/* what one run of the buffer may start, and how deep (cmdparser.c) */
#define STARTS 4096
#define GAMES 15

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
T_Round_f(void)
{
	char *here = __builtin_frame_address(0);

	if (stack_top > here && (size_t)(stack_top - here) > stack_used)
	{
		stack_used = stack_top - here;
	}

	if (++rounds > round_cap)
	{
		printf("not stopped after %d rounds, %d KB of stack\n", round_cap, (int)(stack_used >> 10));
		fflush(stdout);
		_exit(7);
	}
}

/* t_mark <n> */
static void
T_Mark_f(void)
{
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
	Com_SetServerState(0);
	Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
	Cmd_AddCommand("t_round", T_Round_f);
	Cmd_AddCommand("t_mark", T_Mark_f);
	Cmd_AddCommand("t_add", T_Add_f);
	Cmd_AddCommand("t_addtwice", T_AddTwice_f);
	Cmd_AddCommand("t_insert", T_Insert_f);
	Cmd_AddCommand("t_key", T_Key_f);
	Cmd_AddCommand("t_drop", T_Drop_f);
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
	const char *wait;   /* stands before the call of the other one */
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

	rw_setup(rw_changes_game(l) ? 400 : STARTS + 1);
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
		T_EQ_INT(rw_said(STOPPED), 1);
		T_CHECK(rounds > 1);
	}

	T_EQ_INT(marks[1], 1);
	rw_next_command_runs();

	if (getenv("RW_PRINT"))
	{
		const char *said = strstr(t_console(), STOPPED);

		fprintf(stderr, "%-18s %-18s %d %d rounds %4d stack %4d KB frames %d: %.60s\n", way_name[l->way[0]],
			way_name[l->way[1]], l->twice, l->owner, rounds, (int)(stack_used >> 10), frames, said ? said : "-\n");
	}
}

static void
rw_every_loop(int owner)
{
	loop_t l = {{0}, false, "", owner};
	int twice;

	for (twice = 0; twice < 2; twice++)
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
TEST(runaway_of_the_player_ends) { rw_every_loop(TEXT_PLAYER); }
TEST(runaway_of_a_server_ends) { rw_every_loop(TEXT_SERVER); }
TEST(runaway_of_the_game_that_runs_here_ends) { rw_every_loop(TEXT_GAME); }
