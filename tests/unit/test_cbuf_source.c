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
 * Text of a server or a demo and text of the player never make one line
 * (FIX461): Cbuf_Execute ends a line where the source of the bytes
 * changes. Before, a server's tail with one open quote turned round the
 * quotes of the player's next line, and what the player had written
 * behind a ';' inside quotes ran as a line of the player's own.
 *
 * t_cx prints who runs it and with which arguments, t_cx_po is
 * player-only, and the engine prints its own refusals, so the console
 * shows how the text was split and run.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/server/header/server.h"

extern sizebuf_t cmd_text;      /* src/common/cmdparser.c */
extern char defer_text_buf[];   /* src/common/cmdparser.c */
extern int cmd_wait;            /* src/common/cmdparser.c */

#define CX_REFUSAL "S<refused>"
#define CX_LONG 1500            /* more than the line Cbuf_Execute copies */

typedef struct
{
	qboolean server;
	const char *text;
} cx_text_t;

/* the two texts of a case, in the order they stand in the buffer */
static const cx_text_t *cx_first, *cx_second;

static void
T_Cx_f(void)
{
	Com_Printf("%c<%s>", Cbuf_ExecutingServerText() ? 'S' : 'P', Cmd_Args());
}

static void
T_CxPo_f(void)
{
	Com_Printf("%c<player-only>", Cbuf_ExecutingServerText() ? 'S' : 'P');
}

static void
cx_add(const cx_text_t *t)
{
	if (t->server)
	{
		Cbuf_AddServerText(t->text);
	}
	else
	{
		Cbuf_AddPlayerText(t->text);
	}
}

/* Puts the first text in front of what waits, as an alias, exec and vstr
   do. */
static void
T_CxInsert_f(void)
{
	Cbuf_InsertText((char *)cx_first->text);
}

/* Adds the server's text, as a command that a server's line runs does. */
static void
T_CxAdd_f(void)
{
	Cbuf_AddText(cx_first->server ? cx_first->text : cx_second->text);
}

/* Adds both and runs them inside its own line, as Qcommon_ExecConfigs
   does with the player's config files. */
static void
T_CxBoth_f(void)
{
	cx_add(cx_first);
	cx_add(cx_second);
	Cbuf_Execute();
}

static void
cx_setup(void)
{
	if (!Cmd_Exists("t_cx"))
	{
		Cmd_AddCommand("t_cx", T_Cx_f);
		Cmd_AddCommand("t_cx_insert", T_CxInsert_f);
		Cmd_AddCommand("t_cx_add", T_CxAdd_f);
		Cmd_AddCommand("t_cx_both", T_CxBoth_f);
		Cmd_AddPlayerCommand("t_cx_po", T_CxPo_f, CX_REFUSAL);
	}

	SZ_Clear(&cmd_text);
	defer_text_buf[0] = 0;
	cmd_wait = 0;
	t_console_reset();
}

/* The ways the two texts come to stand next to each other. */
static void
way_added(void)
{
	cx_add(cx_first);
	cx_add(cx_second);
}

static void
way_in_a_server_line(void)
{
	Cbuf_AddServerText("t_cx_both\n");
}

static void
way_inserted(void)
{
	cx_add(&(cx_text_t){ cx_first->server, "t_cx_insert\n" });
	cx_add(cx_second);
}

static void
way_rcon(void)
{
	char line[] = "t_cx_add";

	if (cx_first->server)
	{
		Cmd_ExecuteServerString(line);
		cx_add(cx_second);
	}
	else
	{
		cx_add(cx_first);
		Cmd_ExecuteServerString(line);
	}
}

static void
way_deferred(void)
{
	way_added();
	Cbuf_CopyToDefer();
	Cbuf_InsertFromDefer();
}

static void
way_deferred_in_front(void)
{
	cx_add(cx_first);
	Cbuf_CopyToDefer();
	cx_add(cx_second);
	Cbuf_InsertFromDefer();
}

static void
way_wait(void)
{
	cx_add(&(cx_text_t){ cx_first->server, "wait\n" });
	cx_add(cx_first);
	Cbuf_Execute();
	T_CHECK(cmd_text.cursize > 0); /* it waits */
	cx_add(cx_second);
	cmd_wait = 0; /* the frame is over */
}

static const struct
{
	const char *name;
	void (*queue)(void);
} ways[] = {
	{ "added", way_added },
	{ "in a server line", way_in_a_server_line },
	{ "inserted", way_inserted },
	{ "rcon", way_rcon },
	{ "deferred", way_deferred },
	{ "deferred in front", way_deferred_in_front },
	{ "wait", way_wait },
};

/* What a text prints when no other text is there. */
static void
cx_alone(const cx_text_t *t, char *out, size_t size)
{
	cx_setup();
	cx_add(t);
	Cbuf_Execute();
	Q_strlcat(out, t_console(), size);
}

/* Each of two texts prints next to the other what it prints alone, for
   both orders, every end and every way. */
TEST(cbuf_src_each_text_runs_as_if_alone)
{
	static char slong[CX_LONG + 8], plong[CX_LONG + 40];
	static char want[4 * CX_LONG];
	const char *server[] = {
		"t_cx a; t_cx_po\n",
		"t_cx a; t_cx_po",
		"t_cx a; t_cx \"b",
		"t_cx a; t_cx \"b\n",
		"t_cx a; //",
		slong,
	};
	const char *player[] = {
		"t_cx \"c; t_cx_po; d\" e\n",
		"t_cx_po; t_cx \"c; t_cx_po; d\" e",
		"t_cx f; t_cx \"c; t_cx_po; d",
		plong,
	};
	size_t s, p, w, order;

	/* both longer than one line may be, one of them without an end */
	memset(slong, 'l', CX_LONG);
	memcpy(slong, "t_cx \"", 6);
	memset(plong, 'l', CX_LONG);
	memcpy(plong, "t_cx ", 5);
	strcpy(plong + CX_LONG, "\"c; t_cx_po; d\"\n");

	for (s = 0; s < sizeof(server) / sizeof(server[0]); s++)
	{
		for (p = 0; p < sizeof(player) / sizeof(player[0]); p++)
		{
			for (order = 0; order < 2; order++)
			{
				const cx_text_t texts[2] = {
					{ true, server[s] }, { false, player[p] }
				};

				cx_first = &texts[order];
				cx_second = &texts[!order];
				want[0] = 0;
				cx_alone(cx_first, want, sizeof(want));
				cx_alone(cx_second, want, sizeof(want));

				for (w = 0; w < sizeof(ways) / sizeof(ways[0]); w++)
				{
					cx_setup();
					ways[w].queue();
					Cbuf_Execute();

					if (strcmp(t_console(), want) != 0)
					{
						t_fail(__FILE__, __LINE__,
							"%s: %.40s then %.40s: got %.200s, want %.200s",
							ways[w].name, cx_first->text, cx_second->text,
							t_console(), want);
					}
				}
			}
		}
	}
}

/* The fault as it was found: behind a server's open quote the middle of
   the player's quoted list ran as the player's own line, a player-only
   command and a cvar that a server may not set. */
TEST(cbuf_src_open_quote_keeps_the_players_line_whole)
{
	cx_setup();
	Cbuf_AddServerText("t_cx \"");
	Cbuf_AddText("t_cx \"say hi; t_cx_po; quit\"\n");
	Cbuf_Execute();
	T_EQ_STR(t_console(), "Line has unmatched quote, discarded.\n"
			"P<\"say hi; t_cx_po; quit\">");

	cx_setup();
	Cvar_Set("nextserver", "");
	Cbuf_AddServerText("t_cx \"");
	Cbuf_AddText("t_cx \"say hi; set nextserver t_cx; quit\"\n");
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("nextserver"), "");
	Cvar_Set("nextserver", "");

	/* a level name in the game's text, which passes FIX160's rule */
	cx_setup();
	Cbuf_AddServerText("t_cx \"");
	SV_GameAddCommandString("t_cx \"a;t_cx_po;b\"\n");
	Cbuf_Execute();
	T_EQ_STR(t_console(), "Line has unmatched quote, discarded.\n"
			"P<\"a;t_cx_po;b\">");
}

/* Pieces of one source are still one line. */
TEST(cbuf_src_pieces_of_one_source_make_one_line)
{
	cx_setup();
	Cbuf_AddServerText("t_cx \"a; ");
	Cbuf_AddServerText("t_cx_po");
	Cbuf_AddServerText("\" b");
	Cbuf_AddServerText("\n");
	Cbuf_Execute();
	T_EQ_STR(t_console(), "S<\"a; t_cx_po\" b>");

	/* as Key_Message adds what the player says */
	cx_setup();
	Cbuf_AddServerText("t_cx \"a\"\n");
	Cbuf_AddText("t_cx \"");
	Cbuf_AddText("c; t_cx_po");
	Cbuf_AddText("\"\n");
	Cbuf_Execute();
	T_EQ_STR(t_console(), "S<\"a\">P<\"c; t_cx_po\">");

	/* the body of an alias, in front of the rest of the line it is in */
	cx_setup();
	Cbuf_AddServerText("alias t_cx_al \"t_cx a; t_cx_po\"\n");
	Cbuf_AddText("t_cx_al; t_cx \"c; d\"\n");
	Cbuf_Execute();
	T_EQ_STR(t_console(), "S<a>" CX_REFUSAL "P<\"c; d\">");
}

/* The player's line between two pieces of a server's line: three lines,
   and the player's is the one that stays whole. */
TEST(cbuf_src_players_line_between_two_server_pieces)
{
	cx_setup();
	Cbuf_AddServerText("t_cx a");
	Cbuf_AddText("t_cx \"c; t_cx_po\"\n");
	Cbuf_AddServerText("t_cx b\n");
	Cbuf_Execute();
	T_EQ_STR(t_console(), "S<a>P<\"c; t_cx_po\">S<b>");
}

/* When the server's text between two pieces of the player's is dropped,
   they are what they would be if it had never come: one line if the
   first has no end, two if it has. */
TEST(cbuf_src_drop_leaves_the_players_text_as_it_was)
{
	cx_setup();
	Cbuf_AddText("t_cx \"c; ");
	Cbuf_AddServerText("t_cx \"a");
	Cbuf_AddText("t_cx_po\"\n");
	Cbuf_DropServerText();
	Cbuf_Execute();
	T_EQ_STR(t_console(), "P<\"c; t_cx_po\">");

	cx_setup();
	Cbuf_AddText("t_cx c\n");
	Cbuf_AddServerText("t_cx \"a");
	Cbuf_AddText("t_cx d\n");
	Cbuf_DropServerText();
	Cbuf_Execute();
	T_EQ_STR(t_console(), "P<c>P<d>");
}

/* A buffer that is full to its last byte, with the change of source in
   front of its last text: the end of a line takes no room there. */
TEST(cbuf_src_change_in_a_full_buffer)
{
	static char fill[32768];
	const cx_text_t text = { true, fill };
	char line[] = "t_cx_insert";
	int room;

	cx_setup();
	Cbuf_AddText("t_cx c");
	room = cmd_text.maxsize - cmd_text.cursize;
	memset(fill, 'l', room);
	memcpy(fill, "// \"", 4);
	cx_first = &text;
	Cmd_ExecuteServerString(line);
	T_EQ_INT(cmd_text.cursize, cmd_text.maxsize);
	Cbuf_Execute();
	T_EQ_STR(t_console(), "Line has unmatched quote, discarded.\nP<c>");
	T_EQ_INT(cmd_text.cursize, 0);
}

/* Prints its word and the whole mark of the line that it stands in */
static void
T_CxMark_f(void)
{
	const cbufline_t line = Cbuf_BeginKey();

	Cbuf_EndKey(line);
	Com_Printf("%s=%04x ", Cmd_Args(), line.source);
}

static void
T_CxQueue_f(void)
{
	Cbuf_AddText("t_cx_mark added\n");
	Cbuf_InsertText("t_cx_mark inserted\n");
}

/* Queues text with a mark that the test chooses */
static void
cx_queue(void (*queue)(const char *text), const char *text, cbufmark_t mark)
{
	const cbufline_t was = Cbuf_BeginKey();

	Cbuf_EndKey((cbufline_t){ mark, was.depth });
	queue(text);
	Cbuf_EndKey(was);
}

static void
cx_in_front(const char *text)
{
	Cbuf_InsertText((char *)text);
}

/* The bits of a mark that no flag has: what CBUF_OWNER and CBUF_FLAGS
   (src/common/cmdparser.c, not seen from here) leave free. Who gives one to a
   new flag takes it out here. */
#define CX_FREE_BITS 0xFC00

/* A mark has 16 bits (TASK379). The scenario runs once for each free bit, with
   that bit on every line that is queued. "front" is put in front of the lines
   added before it. All these are deferred, and put back in front of "new".
   "last" has an owner beside the bit.
   What a line queues, added or inserted, has the bit of that line. A server's
   line is dropped from between the others, and a wait leaves the rest for the
   next run. The body of an alias gets no such bit: Cbuf_SourceWith gives it an
   owner and the flags that it names. The text behind it keeps its own. */
TEST(cbuf_src_a_mark_keeps_its_high_bits)
{
	unsigned bit;

	for (bit = 1; bit <= 0x8000; bit <<= 1)
	{
		const cbufmark_t mark = (cbufmark_t)bit;
		char want[128];

		if (!(CX_FREE_BITS & bit))
		{
			continue;
		}

		cx_setup();

		if (!Cmd_Exists("t_cx_mark"))
		{
			Cmd_AddCommand("t_cx_mark", T_CxMark_f);
			Cmd_AddCommand("t_cx_queue", T_CxQueue_f);
		}

		Cbuf_AddPlayerText("alias cx_marked t_cx_mark body\n");
		Cbuf_Execute();
		t_console_reset();

		cx_queue(Cbuf_AddText, "t_cx_mark first; wait\n", mark);
		cx_queue(Cbuf_AddText, "t_cx_mark dropped\n", mark | TEXT_SERVER);
		cx_queue(Cbuf_AddText, "cx_marked\n", mark);
		cx_queue(Cbuf_AddText, "t_cx_queue\n", mark);
		Cbuf_DropServerText();
		cx_queue(Cbuf_AddText, "t_cx_mark last\n", mark | TEXT_LINE);
		cx_queue(cx_in_front, "t_cx_mark front\n", mark);
		Cbuf_CopyToDefer();
		cx_queue(Cbuf_AddText, "t_cx_mark new\n", mark);
		Cbuf_InsertFromDefer();

		Cbuf_Execute();
		snprintf(want, sizeof(want), "front=%04x first=%04x ", bit, bit);
		T_EQ_STR(t_console(), want);
		t_console_reset();
		cmd_wait = 0;
		Cbuf_Execute();
		snprintf(want, sizeof(want),
				"body=0000 inserted=%04x last=%04x new=%04x added=%04x ",
				bit, bit | TEXT_LINE, bit, bit);
		T_EQ_STR(t_console(), want);
		T_EQ_INT(cmd_text.cursize, 0);
	}
}
