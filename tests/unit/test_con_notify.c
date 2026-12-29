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
 * What the engine prints at PRINT_REPORT, a line that nobody asked for,
 * is in the console, on the terminal, in qconsole.log and in the answer to
 * rcon as any other line, and is not drawn over the game (FIX558,
 * src/common/clientserver.c, src/client/cl_console.c).
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"
#include "stub_client.h"

void cmds_Con_CheckResize(void);
void cmds_Con_DrawNotify(void);

extern cvar_t *con_notifytime, *logfile_active;

static char cn_rows[65536];

static void __attribute__((format(printf, 2, 3)))
cn_print(int level, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	Com_VPrintf(level, fmt, ap);
	va_end(ap);
}

/* the rows drawn over the game now, each without the spaces at its end and with a '|' after it */
static const char *
cn_drawn(void)
{
	static char out[sizeof(cn_rows)];
	char *row, *next, *end;

	cn_rows[0] = out[0] = '\0';
	stub_drawn = cn_rows;
	stub_drawn_size = sizeof(cn_rows);
	cmds_Con_DrawNotify();
	stub_drawn = NULL;

	for (row = cn_rows[0] ? cn_rows + 1 : NULL; row; row = next)
	{
		next = strchr(row, '\n');

		if (next)
		{
			*next++ = '\0';
		}

		for (end = row + strlen(row); (end > row) && (end[-1] == ' '); end--)
		{
		}

		*end = '\0';
		Q_strlcat(out, row, sizeof(out));
		Q_strlcat(out, "|", sizeof(out));
	}

	return out;
}

static const char *
cn_file(const char *name)
{
	static char text[65536];
	FILE *f = fopen(va("%s/%s", FS_Gamedir(), name), "r");

	text[f ? fread(text, 1, sizeof(text) - 1, f) : 0] = '\0';

	if (f)
	{
		fclose(f);
	}

	return text;
}

/* a client in a level, its console width characters wide, with no line in it yet */
static void
cn_start(int width)
{
	stub_client_connect();
	stub_client_cmds();
	Cvar_Set("r_consolescale", "1");
	viddef.width = (width + 2) * 8;
	viddef.height = 480;
	cmds_Con_CheckResize();
	T_EQ_INT(con.linewidth, width);
	cls.state = ca_active;
	cls.realtime = 5000;
	Com_EndRedirect(); /* the suite's own capture */
	stub_console_prints = true;
	T_EQ_STR(cn_drawn(), "");
}

#define CN_TEST(NAME) \
	static void NAME##_child(void *unused); \
	TEST(NAME) \
	{ \
		static char out[65536]; \
		T_EQ_INT(t_expect_exit(NAME##_child, NULL, out, sizeof(out)), 0); \
	} \
	static void NAME##_child(void *unused)

/* a report between two of the player's lines: the two are drawn, and all three are kept everywhere else */
CN_TEST(con_report_is_kept_and_not_drawn)
{
	const char *log, *dump;
	char cmd[] = "condump t_558";

	cn_start(78);
	logfile_active = Cvar_Get("logfile", "2", 0);
	Cvar_Set("logfile", "2");

	cn_print(PRINT_REPORT, "t_report alone\n");
	T_EQ_STR(cn_drawn(), "");

	cn_print(PRINT_ALL, "t_before\n");
	cn_print(PRINT_REPORT, "t_report %d\n", 558);
	cn_print(PRINT_ALL, "t_after\n");
	T_EQ_STR(cn_drawn(), "t_before|t_after|");

	log = cn_file("qconsole.log");
	T_CHECK(strstr(log, "t_report alone\nt_before\nt_report 558\nt_after\n") != NULL);

	Cmd_ExecuteString(cmd);
	dump = cn_file("t_558.txt");
	T_CHECK(strstr(dump, "t_report alone\nt_before\nt_report 558\nt_after\n") != NULL);

	/* and after con_notifytime no line is */
	cls.realtime += 3001;
	T_EQ_STR(cn_drawn(), "");
}

/* a report longer than the console is wide, of one word and of many, up to the 32 newest rows, which hold what is drawn */
CN_TEST(con_report_of_many_rows)
{
	static const int widths[] = { 38, 78, 254, MAXCMDLINE - 2 };
	char words[1200], word[1200];
	int i;

	T_EQ_INT(CON_TIMED_LINES, 5 + 25 + 2);

	for (i = 0; i < (int)sizeof(words) - 1; i++)
	{
		words[i] = (i % 7 == 6) ? ' ' : 'w';
		word[i] = 'x';
	}

	words[i] = word[i] = '\0';

	for (i = 0; i < ARRLEN(widths); i++)
	{
		cn_start(widths[i]);
		cn_print(PRINT_ALL, "t_one\nt_two\n");
		cn_print(PRINT_REPORT, "%.*s\n", 25 * 35, words); /* 25 rows of 38 characters */
		T_EQ_STR(cn_drawn(), "t_one|t_two|");
		cn_print(PRINT_REPORT, "%.*s\n", 38 + 5, word);
		T_EQ_STR(cn_drawn(), "t_one|t_two|");
		cn_print(PRINT_ALL, "t_three\n");
		T_EQ_STR(cn_drawn(), "t_one|t_two|t_three|");
		cn_print(PRINT_ALL, "t_four\nt_five\n");
		T_EQ_STR(cn_drawn(), "t_two|t_three|t_four|t_five|"); /* four of them, as without a report */
	}
}

/* a line that changes its level before its end: each part is a line of its own, drawn whole or not at all */
CN_TEST(con_report_shares_no_line)
{
	cn_start(38);
	cn_print(PRINT_ALL, "t_player ");
	cn_print(PRINT_REPORT, "t_goes on as a report that is longer than one row\n");
	T_EQ_STR(cn_drawn(), "t_player|");

	cn_start(38);
	cn_print(PRINT_REPORT, "t_report ");
	cn_print(PRINT_REPORT, "in two parts ");
	cn_print(PRINT_ALL, "t_goes on ");
	cn_print(PRINT_ALL, "as the player's\n");
	T_EQ_STR(cn_drawn(), "t_goes on as the player's|");
	T_CHECK(memmem(con.text, sizeof(con.text), "t_report in two parts ", 22) != NULL);

	/* a text that is empty changes nothing */
	cn_start(38);
	cn_print(PRINT_ALL, "t_one ");
	cn_print(PRINT_REPORT, "%s", "");
	cn_print(PRINT_ALL, "line\n");
	T_EQ_STR(cn_drawn(), "t_one line|");

	/* one over a line that ended with a return, as the map load prints them, and the player's over a report's */
	cn_start(38);
	cn_print(PRINT_ALL, "t_images\r");
	cn_print(PRINT_REPORT, "t_report\r");
	T_EQ_STR(cn_drawn(), "");
	cn_print(PRINT_ALL, "t_sky\r");
	T_EQ_STR(cn_drawn(), "t_sky|");
}

/* con_notifytime at each kind of value, with a report's line beside the player's */
CN_TEST(con_report_at_any_notifytime)
{
	static const struct { const char *value; int player; } c[] = {
		{ "3", 1 }, { "0", 1 }, { "-1", 0 }, { "1e30", 1 }, { "inf", 1 }, { "nan", 1 }, { "word", 1 }, { "", 1 },
	};
	int i;

	for (i = 0; i < ARRLEN(c); i++)
	{
		cn_start(78);
		Cvar_Set("con_notifytime", c[i].value);
		cn_print(PRINT_REPORT, "t_report\n");
		T_EQ_STR(cn_drawn(), "");
		cn_print(PRINT_ALL, "t_player\n");
		cn_print(PRINT_REPORT, "t_report\n");
		T_EQ_STR(cn_drawn(), c[i].player ? "t_player|" : "");
	}
}

/* rcon's answer has a report, and the console of the game that answers does not */
static char cn_answer[256];

static void
cn_flush(int target, char *buffer)
{
	(void)target;
	Q_strlcat(cn_answer, buffer, sizeof(cn_answer));
}

CN_TEST(con_report_in_rcons_answer)
{
	char buf[64];

	cn_start(78);
	Com_BeginRedirect(1, buf, sizeof(buf), cn_flush);
	cn_print(PRINT_ALL, "t_answer\n");
	cn_print(PRINT_REPORT, "t_report\n");
	Com_EndRedirect();
	T_EQ_STR(cn_answer, "t_answer\nt_report\n");
	T_EQ_STR(cn_drawn(), "");
	cn_print(PRINT_REPORT, "t_report\n");
	T_EQ_STR(cn_drawn(), "");
}
