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

#include <unistd.h>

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

/*
 * FIX559: the console's width changes while its newest line has no end yet.
 * The position in the line stays where the line is still that long, and is
 * the start of a new line where it is not, so what is printed next goes into
 * the console's text.
 */

/* the console width characters wide at a scale of 1; 0: a window too small for any, as before the video starts */
static void
cn_width(int width)
{
	viddef.width = width ? (width + 2) * 8 : 0;
	cmds_Con_CheckResize();
}

/* Whether the change left what it has to of was, the console before it: the lines, cut where they are too long, and the position. */
static int
cn_resized(const console_t *was, int width)
{
	const int cols = width ? width : 38; /* the console clears itself and takes 38 */
	const int kept = !width ? 0 : (was->linewidth < cols) ? was->linewidth : cols;
	const int x = (was->x < cols) ? was->x : 0;
	int i, same = 1;

	if (was->linewidth == width) /* no change: the console is what it was */
	{
		return !memcmp(&con, was, sizeof(con));
	}

	if ((con.linewidth == cols) && (con.totallines == CON_TEXTSIZE / cols) &&
		(con.current == con.totallines - 1) && (con.display == con.current) && (con.x == x))
	{
		for (i = 0; same && (i < con.totallines) && (i < was->totallines); i++)
		{
			same = !memcmp(con.text + (con.current - i) * cols,
				was->text + ((was->current - i) % was->totallines) * was->linewidth, kept);
		}

		if (same)
		{
			return 1;
		}
	}

	t_fail(__FILE__, __LINE__, "from %d to %d characters with %d in the line: position %d of %d in line %d of %d",
		was->linewidth, width, was->x, con.x, con.linewidth, con.current, con.totallines);
	return 0;
}

/*
 * Each width there is, from the widest console with an unfinished line of each
 * length. The console has that line alone here, which is what makes a million
 * changes quick enough; the next test has a full one.
 */
CN_TEST(con_resize_to_each_width_at_each_length)
{
	static console_t was;
	char text[] = "w";
	int len, width, tried = 0;

	alarm(60); /* the child's limit: two seconds of work here, more under a sanitizer */
	cn_start(MAXCMDLINE - 2);
	con.totallines = 1;
	con.current = con.display = 0;
	Con_Print(text);

	for (len = 1; len < MAXCMDLINE - 2; len++)
	{
		T_REQUIRE((con.x == len) && (con.current == 1));
		was = con;

		for (width = 0; width <= MAXCMDLINE - 2; width++, tried++)
		{
			con = was;
			cn_width(width);
			T_REQUIRE(cn_resized(&was, width));
		}

		con = was;
		Con_Print(text);
	}

	T_EQ_INT(tried, 1021 * 1023);
}

/* the lines of the console from line first on, without their spaces */
static const char *
cn_text(int first)
{
	static char out[8192];
	int i, x, n = 0;

	for (i = first; i <= con.current; i++)
	{
		for (x = 0; (x < con.linewidth) && (n < (int)sizeof(out) - 1); x++)
		{
			const char c = con.text[(i % con.totallines) * con.linewidth + x];

			if (c != ' ')
			{
				out[n++] = c;
			}
		}
	}

	out[n] = '\0';
	return out;
}

/*
 * A full console in windows from no size at all to a very large one, at the
 * smallest and the largest scale of each, from each to each: after the change
 * an unfinished line goes on with a word longer than any line, a short one, a
 * line end and a return, and each character of them is in the text.
 */
CN_TEST(con_resize_goes_on_with_the_line)
{
	static const struct { int w, h; const char *scale; int cols; } c[] = {
		{ 0, 0, "1", 0 }, { -640, -480, "1", 0 }, { 23, 480, "1", 0 }, { 24, 480, "1", 1 }, { 32, 480, "-1", 2 },
		{ 320, 240, "1e30", 38 }, { 640, 480, "1", 78 }, { 640, 480, "1e30", 38 }, { 1280, 960, "-1", 78 },
		{ 1280, 960, "0", 158 }, { 1280, 960, "nan", 158 }, { 1280, 960, "inf", 158 }, { 1280, 960, "1.5", 104 },
		{ 8184, 6138, "1", 1021 }, { 8192, 6144, "1", 1022 }, { 8192, 6144, "1e30", 38 }, { 1 << 24, 1 << 24, "1", 1022 },
	};
	static char word[MAXCMDLINE + 100];
	static char *const on[] = { word, "t_on", "\nt_on", "\rt_on" };
	static console_t full, was;
	static char want[2 * sizeof(word)];
	int from, to, i, l, first, cols;

	memset(word, 'L', sizeof(word) - 1);
	cn_start(38);

	for (from = 0; from < ARRLEN(c); from++)
	{
		viddef.width = c[from].w;
		viddef.height = c[from].h;
		Cvar_Set("r_consolescale", (char *)c[from].scale);
		cmds_Con_CheckResize();

		for (i = 0; i < 8200; i++) /* more lines than the console holds, at any width */
		{
			Con_Print(va("%d\n", 1000 + i));
		}

		full = con;

		for (to = 0; to < ARRLEN(c); to++)
		{
			cols = c[to].cols ? c[to].cols : 38;
			const int lens[] = { 1, cols - 1, cols, cols + 1, full.linewidth - 1 };

			for (l = 0; l < ARRLEN(lens); l++)
			{
				if ((lens[l] < 1) || (lens[l] >= full.linewidth))
				{
					continue;
				}

				con = full;

				for (i = 0; i < lens[l]; i++)
				{
					Con_Print("w");
				}

				was = con;

				for (i = 0; i < ARRLEN(on); i++)
				{
					con = was;
					viddef.width = c[to].w;
					viddef.height = c[to].h;
					Cvar_Set("r_consolescale", (char *)c[to].scale);
					cmds_Con_CheckResize();
					T_REQUIRE(cn_resized(&was, c[to].cols));
					first = con.current;

					/* what is left of the line, but where the return takes it away */
					Q_strlcpy(want, cn_text(first), sizeof(want));
					want[((on[i][0] == '\r') && con.x) ? 0 : strlen(want)] = '\0';
					Q_strlcat(want, on[i] + (on[i][0] < ' '), sizeof(want));

					Con_Print(on[i]);
					T_EQ_STR(cn_text(first), want);
					T_REQUIRE((con.linewidth == cols) && (con.totallines == CON_TEXTSIZE / cols) &&
						(con.x >= 0) && (con.x < cols) && (con.display == con.current) && !con.ormask);
				}
			}
		}
	}
}

/* the chat line in windows from no width to one with room for it: its own text is drawn, from some character of it on */
CN_TEST(con_chat_in_a_narrow_window)
{
	const char *drawn, *want;
	int width;

	cn_start(78);
	cls.key_dest = key_message;
	memset(chat_buffer, 'x', MAXCMDLINE - 1); /* what a longer text left behind the end of this one */
	Q_strlcpy(chat_buffer, "t_chat", MAXCMDLINE);
	chat_bufferlen = strlen(chat_buffer);

	for (width = 0; width <= 200; width++)
	{
		viddef.width = width;

		for (chat_team = false; chat_team <= true; chat_team++)
		{
			const char *const say = chat_team ? "say_team:" : "say:";
			const int room = (width >> 3) - (chat_team ? 12 : 6);

			want = va("%s%s\v|", say, chat_buffer + (((room < 0) || (room > 6)) ? 0 : 6 - room));
			drawn = cn_drawn();
			T_EQ_STR(drawn, want);
		}
	}
}

/*
 * FIX561: the chat line in the size that its letters are drawn at. What fits
 * beside the prefix and the cursor is drawn whole from the prefix on; of a
 * longer text it is the end, as many letters as there is room for. The room
 * is to a hundredth of a pixel, the rounding of a scale such as 2.4.
 */
CN_TEST(con_chat_end_is_in_the_window)
{
	static const char *const scales[] = { "1", "4", "2.4", "-1", "1e30" };
	static const float at_2560[] = { 1, 4, 2.4f, 4, 6 };
	static char text[MAXCMDLINE], want[MAXCMDLINE + 16];
	int width, i, k, l, sizes = 0;

	cn_start(78);
	cls.key_dest = key_message;

	for (i = 0; i < MAXCMDLINE - 1; i++)
	{
		text[i] = 'a' + i % 23;
	}

	for (i = 0; i < ARRLEN(scales); i++)
	{
		Cvar_Set("r_consolescale", (char *)scales[i]);

		for (width = 0; width <= 5120; width += (width < 1000) ? 1 : 40)
		{
			viddef.width = width;
			viddef.height = width * 9 / 16;

			const float scale = SCR_GetConsoleScale();
			const double letter = 8.0 * scale;

			sizes += (width == 2560) && (scale == at_2560[i]);

			for (chat_team = false; chat_team <= true; chat_team++)
			{
				const char *const say = chat_team ? "say_team:" : "say:";
				const int first = chat_team ? 11 : 5; /* the first letter's place, in letters */
				const int room = (int)(width / letter) - first - 1;
				const int lens[] = { 0, 1, room - 1, room, room + 1, room + 2, MAXCMDLINE - 1 };

				for (l = 0; l < ARRLEN(lens); l++)
				{
					const char *drawn;
					int shown;

					if ((lens[l] < 0) || (room < 0)) /* no room for the cursor: con_chat_in_a_narrow_window */
					{
						continue;
					}

					Q_strlcpy(chat_buffer, text, lens[l] + 1);
					chat_bufferlen = lens[l];
					drawn = cn_drawn();
					shown = (int)(strlen(drawn) - strlen(say)) - 2;
					T_REQUIRE((shown >= 0) && (shown <= lens[l]));
					Com_sprintf(want, sizeof(want), "%s%s\v|", say, chat_buffer + lens[l] - shown);
					T_EQ_STR(drawn, want);

					/* the letters and the cursor behind them, each in its place */
					for (k = 0; k <= shown; k++)
					{
						T_EQ_INT(stub_drawn_x[(int)strlen(say) + k], (int)((first + k) * 8 * scale));
					}

					T_CHECK((first + shown + 1) * letter < width + 0.01); /* in the window */
					T_CHECK((shown == lens[l]) || ((first + shown + 2) * letter > width - 0.01)); /* and no room left */
					T_REQUIRE(!t_failures());
				}
			}
		}
	}

	T_EQ_INT(sizes, ARRLEN(scales));
}
