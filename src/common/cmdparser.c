/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * This file implements the Quake II command processor. Every command
 * which is send via the command line at startup, via the console and
 * via rcon is processed here and send to the apropriate subsystem.
 *
 * =======================================================================
 */

#include <ctype.h>
#include <errno.h>

#include "header/common.h"

/* A mark (cbufmark_t) that is put into a byte loses its high flags without a
   word: in this file the compiler refuses that (TASK379). It cannot see a cast,
   a memset, or a length in bytes: Cbuf_SetMarks and Cbuf_MoveMarks count marks. */
#ifdef __clang__
#pragma clang diagnostic error "-Wimplicit-int-conversion"
#pragma clang diagnostic ignored "-Wshorten-64-to-32" /* it came along: lengths */
#endif

#define MAX_ALIAS_NAME 32

typedef struct cmd_function_s
{
	struct cmd_function_s *next;
	const char *name;
	xcommand_t function;
} cmd_function_t;

static cmd_function_t *cmd_functions; /* possible commands to execute */

typedef struct cmdalias_s
{
	struct cmdalias_s *next;
	char name[MAX_ALIAS_NAME];
	char *value;
	cbufmark_t source; /* whose line wrote value (FIX156): a TEXT_* */
	qboolean sent; /* value is a server's own words (FIX456) */
} cmdalias_t;

char retval[256];
cmdalias_t *cmd_alias;
int cmd_wait;
static int cmd_argc;
static char *cmd_argv[MAX_STRING_TOKENS];
static char *cmd_null_string = "";
static char cmd_args[MAX_STRING_CHARS];
sizebuf_t cmd_text;
byte cmd_text_buf[32768];
/* one more than cmd_text_buf for the terminator: Cbuf_InsertText can
   fill cmd_text_buf to the last byte (FIX148) */
char defer_text_buf[sizeof(cmd_text_buf) + 1];
YQ2_STATIC_ASSERT(sizeof(defer_text_buf) > sizeof(cmd_text_buf),
		"Cbuf_CopyToDefer writes a terminator at defer_text_buf[cmd_text.cursize]");

/*
 * Where each byte of cmd_text_buf and defer_text_buf came from (FIX113):
 * CBUF_SERVER for text a server sent with svc_stufftext, for text a
 * server line queues while it runs and for the body of an alias a server
 * line defined or a file a server sent, whoever runs it (FIX156, FIX514),
 * CBUF_PLAYER for everything else.
 * CBUF_GAME is a server's text as well, for every place that asks
 * (Cbuf_ExecutingServerText), but of the game that this program runs: what
 * its module sends the client that plays here, and an rcon command in it
 * (Cmd_ExecuteServerString, FIX435). Only the commands of
 * Cmd_AddLocalCommand tell it from the text of a server on another computer
 * or of a demo, which is CBUF_SERVER (FIX455).
 * CBUF_HELD is for the player's config files when they run again because
 * a server changed the game directory (Cbuf_AddConfigText, FIX454): the
 * player's text in every place that asks (FIX156), but for the player's
 * secrets, which Cmd_SecretRefused keeps out of it. What a held line
 * queues is held too.
 * CBUF_LINE, CBUF_SERVER and CBUF_BOTH are all a server's text in every
 * place that asks, and say whose the words are (FIX456). CBUF_SERVER: a
 * server's own. CBUF_LINE: the player's, in an alias, a key or a value that a
 * file of theirs made when a server had it run. CBUF_BOTH: of the two, as in
 * a line of the player's with a server's value.
 * CBUF_MADE is added to CBUF_LINE or CBUF_BOTH where a server's line made the
 * line run, with exec, vstr or the name of an alias (Cbuf_SourceWith), and
 * not the player, who types that name or presses the key. The words of such a
 * line do not go to a server, and no more do those of a held line
 * (Cmd_SendRefused).
 * Cbuf_DropServerText discards the server's bytes when the connection
 * they came from ends, so a command the server queued behind a
 * "disconnect" cannot run while the client is disconnected. The
 * player's bytes, held or not, are kept. Cbuf_Execute ends a line where
 * the source changes, so every line has one source (FIX461).
 *
 * CBUF_LOAD is added in the lines of a load of the player's config files
 * (Cbuf_AddConfigText), and what they queue has it too, but for what a server
 * on another computer made run: no file is sent there anyway. It says nothing
 * of whose the text is: an exec in such a line asks whether a server is why
 * the game directory is the one it reads from now (Cmd_Exec_f, FIX454).
 *
 * CBUF_LOAD_LINE is added to CBUF_LOAD, on text of CBUF_PLAYER or CBUF_HELD: the
 * line is one of the exec lines of the load itself, and not of a file (FIX516).
 * Such lines name no directory: when another load is queued, those of the one
 * before it go. The line runs without it (Cbuf_Execute).
 *
 * CBUF_CONFIG_END and CBUF_CONFIG_START are added to CBUF_PLAYER or
 * CBUF_HELD (FIX491). They say where in a load of the player's config.cfg
 * the byte stands, and nothing of whose it is: Cbuf_Execute takes them off
 * the line that it runs, so what that line queues has none.
 * The line end behind the player's config.cfg is CBUF_CONFIG_END
 * (Cmd_Exec_f). It is a line of its own for that reason, behind all that
 * the file's last line puts in front of it, and when it is reached the
 * file has been loaded. When a line of CBUF_CONFIG_START runs the file is
 * not loaded any more: it is of a load that puts the defaults in force, or
 * of another file (Cbuf_ForgetConfig). No text can bring such a byte along.
 *
 * CBUF_SLOT is added to the lines that a menu's page of saved games queues
 * (Cbuf_BeginSlots, FIX517). Such a line names a slot of the game directory in
 * use, whose games the page shows, and goes when the directory changes
 * (Cbuf_DropSlots). Cbuf_Execute takes it off the line that it runs.
 *
 * CBUF_STARTED is added to what a line queues while it runs (FIX507). It says
 * nothing of whose the text is: it is what is dropped when text that starts
 * itself again is stopped (Cbuf_MayStart). What still waits when the next run
 * of the buffer begins has it no more. As many lines of a load as waited before
 * the run have none (Cbuf_AddConfigText, FIX516).
 *
 * So a mark is one owner, CBUF_PLAYER to CBUF_BOTH, in the bits of
 * CBUF_OWNER, and the flags beside it, each with a bit of its own
 * (CBUF_FLAGS). A new flag goes into CBUF_FLAGS and into the sum of the
 * assertion below, which sees no other. The owner is a TEXT_* of common.h, but for CBUF_HELD.
 * Whoever compares owners takes the flags off first (Cbuf_LineOwner): the
 * higher of two is the one that may do less. The table is in
 * docs/runbook/FIX456.md.
 */
#define CBUF_PLAYER TEXT_PLAYER
#define CBUF_HELD 1
#define CBUF_GAME TEXT_GAME
#define CBUF_LINE TEXT_LINE
#define CBUF_SERVER TEXT_SERVER
#define CBUF_BOTH TEXT_BOTH
#define CBUF_OWNER 7
#define CBUF_MADE 8
#define CBUF_CONFIG_END 16
#define CBUF_CONFIG_START 32
#define CBUF_CONFIG (CBUF_CONFIG_END | CBUF_CONFIG_START)
#define CBUF_LOAD 64
#define CBUF_STARTED 128
#define CBUF_SLOT 256
#define CBUF_LOAD_LINE 512
#define CBUF_FLAGS (CBUF_MADE | CBUF_CONFIG | CBUF_LOAD | CBUF_STARTED | \
		CBUF_SLOT | CBUF_LOAD_LINE)

YQ2_STATIC_ASSERT(CBUF_PLAYER < CBUF_HELD && CBUF_HELD < CBUF_GAME &&
		CBUF_GAME < CBUF_LINE && CBUF_LINE < CBUF_SERVER,
		"the higher of two owners may do less");
YQ2_STATIC_ASSERT(CBUF_BOTH == (CBUF_LINE | CBUF_SERVER) &&
		(CBUF_GAME | CBUF_LINE) == CBUF_LINE && !(CBUF_LINE & CBUF_SERVER),
		"CBUF_LINE or CBUF_BOTH is added to an owner with |");
YQ2_STATIC_ASSERT(CBUF_BOTH <= CBUF_OWNER &&
		CBUF_OWNER + CBUF_MADE + CBUF_CONFIG_END + CBUF_CONFIG_START + CBUF_LOAD +
		CBUF_STARTED + CBUF_SLOT + CBUF_LOAD_LINE == (CBUF_OWNER | CBUF_FLAGS),
		"an owner holds no flag, and no two flags share a bit");
YQ2_STATIC_ASSERT(sizeof(cbufmark_t) == 2 &&
		(cbufmark_t)(CBUF_OWNER | CBUF_FLAGS) == (CBUF_OWNER | CBUF_FLAGS) &&
		(cbufmark_t)~(CBUF_OWNER | CBUF_FLAGS) != 0,
		"a mark has 16 bits, holds every flag, and has a free bit for one more");

/* one mark for each byte of the text */
static cbufmark_t cmd_text_src[sizeof(cmd_text_buf)];
static cbufmark_t defer_text_src[sizeof(defer_text_buf)];
static cbufmark_t cbuf_source = CBUF_PLAYER;

/* Cmd_SendRefused has said its line for the text that a server made run */
static qboolean cmd_unsent_told;

/* Whether a server is why the game directory is the one that it is: the
   last answer of Cbuf_ConfigBegins. */
static qboolean cbuf_dir_held;

/* Whose the line that runs is, without the flags of its mark */
static cbufmark_t
Cbuf_LineOwner(void)
{
	return cbuf_source & CBUF_OWNER;
}

/* How many Cmd_ExecuteString calls are running: a cvar write outside
   any of them is the engine's own, and keeps whose value it was
   (Cmd_ExecutingLine, FIX158). */
static int cmd_line_depth;

/*
 * How much text the lines of one run of the buffer may start, in bytes
 * (FIX507): a run is a Cbuf_Execute that is not called within another. Text
 * that starts itself again reaches it, whatever the way, and a config that
 * ends by itself hardly ever does: it is 32 times the whole buffer. A short text
 * counts as CBUF_START_LEAST, so one run starts 4096 texts at most, and a
 * short file as CBUF_START_FILE: it is looked for and read. A change of the
 * game directory counts as CBUF_START_GAME: it reads a lot, and the config
 * files run in a call of their own, on the stack. A server's, by its text or
 * by a message (FIX516), counts as CBUF_START_SERVERGAME. What a server wrote
 * or made run has a count of its own, for all runs of a frame (Cbuf_NewFrame),
 * so a server cannot use up the player's. The files of a directory whose name
 * waited for a level count as the player's alone, whoever starts the level: a
 * line of the player's, or of the game that runs here.
 *
 * That is a bound of text. A loop behind a slow command would take minutes to
 * reach it, so there is one of time too: when a count has CBUF_START_TIMED
 * texts, it may start more for CBUF_START_USEC. The first ones have no such
 * bound, as few texts are no loop, however slow they are.
 * The numbers are explained in docs/runbook/FIX507.md.
 */
#define CBUF_START_LIMIT 0x100000
#define CBUF_START_LEAST 256
#define CBUF_START_FILE 1024
#define CBUF_START_GAME 0x10000
#define CBUF_START_SERVERGAME 0x40000
#define CBUF_START_TIMED 16
#define CBUF_START_USEC 10000000

/* so many Cbuf_Execute calls run within one another; what is queued in the
   last one waits for the one before it */
#define CBUF_MAX_NESTED 32

static int cbuf_started[2]; /* the player's bytes in this run, a server's in this frame */
static int cbuf_texts[2];   /* their texts, up to CBUF_START_TIMED */
static long long cbuf_timed[2]; /* when the last of those was started */
static long long cbuf_ended; /* when the last run ended */
static int cbuf_nested;     /* how many Cbuf_Execute calls are running */

/* A load of the player's config files that a server is why of has a limit of its
   own (FIX516): not the player's text beside it, nor the rest of an older load,
   takes from it, or it from them, in the run in which it begins. The rest of a
   file behind a wait in it has the player's, with their text.
   cbuf_change_own is for the change of the game directory that comes now,
   cbuf_load_own for the load that waits, and cbuf_load_ran says that no line of
   the player's has begun behind one. cbuf_ends counts the ends of a connection
   in this frame, whose way back to the player's directory asks for one. */
static qboolean cbuf_change_own;
static qboolean cbuf_load_own;
static qboolean cbuf_load_ran;
static int cbuf_ends;

#ifdef YQ2_UNIT_TESTS
long long cbuf_test_usec; /* added to the clock, so that no test has to wait */
#endif

/* Set by Cmd_MacroExpandString when the line it expands takes a value
   a server line wrote: the line is then the server's (FIX158), of the
   highest CBUF_* among its values. The name is for a refusal
   (Cmd_NameServerValue): that of the first cvar with a server's own words, or
   if none has any, of the first that has this source. The highest owner has
   the server's bit if any of them has: no owner from TEXT_SERVER up to
   CBUF_OWNER is without it. */
static cbufmark_t cmd_macro_source;
static char cmd_macro_name[64];

/*
 * What Cmd_ServerDecides asks of the line that was expanded last (FIX512). A
 * server's value is one whose owner has the server's bit, TEXT_SERVER or
 * TEXT_BOTH. Only the bytes of a TEXT_SERVER value are the server's alone:
 * every other byte of the line that is no blank is somebody else's.
 */
#define LINE_SERVERS 1 /* the byte is the server's alone */
#define LINE_BEGINS 2  /* a server's value begins in front of the byte, an empty one too */

static const char *cmd_line; /* the line, valid while its command runs */
static size_t cmd_argv_end[2]; /* where its first two arguments end in it */
static byte cmd_line_marks[MAX_STRING_CHARS];
static qboolean cmd_line_other; /* holds a value of both, or a word that a server's $ took */

/*
 * Causes execution of the remainder of the command buffer to be delayed
 * until next frame.  This allows commands like: bind g "impulse 5 ;
 * +attack ; wait ; -attack ; impulse 2"
 */
static void
Cmd_Wait_f(void)
{
	cmd_wait = Sys_Milliseconds();
}

void
Cbuf_Init(void)
{
	SZ_Init(&cmd_text, cmd_text_buf, sizeof(cmd_text_buf));
}

/* What the player reads when a text is refused; the name of what did not
   run follows. What waits in the buffer is never given up for it. */
#define CBUF_NO_ROOM "No room in the command buffer, not run: "

/* names a refused text by the start of its first line */
static void
Cbuf_Refuse(const char *text)
{
	int len;

	len = (int)strcspn(text, "\r\n");

	Com_Printf(CBUF_NO_ROOM "%.*s\n", len > 100 ? 100 : len, text);
}

/* Marks the text of count bytes whose marks begin at src */
static void
Cbuf_SetMarks(cbufmark_t *src, cbufmark_t mark, size_t count)
{
	size_t i;

	for (i = 0; i < count; i++)
	{
		src[i] = mark;
	}
}

/* Copies count marks, also where the two places overlap */
static void
Cbuf_MoveMarks(cbufmark_t *to, const cbufmark_t *from, size_t count)
{
	memmove(to, from, count * sizeof(*to));
}

/* Removes the bytes that have all of flags and an owner from lowest to highest,
   keeping the order of the rest. Returns the new length. */
static int
Cbuf_Strip(byte *buf, cbufmark_t *src, int len, cbufmark_t flags,
		cbufmark_t lowest, cbufmark_t highest)
{
	int i, kept;

	kept = 0;

	for (i = 0; i < len; i++)
	{
		if ((src[i] & flags) != flags || (src[i] & CBUF_OWNER) < lowest ||
			(src[i] & CBUF_OWNER) > highest)
		{
			buf[kept] = buf[i];
			src[kept] = src[i];
			kept++;
		}
	}

	return kept;
}

/* The player's text was stopped: the run of the buffer ends, as at a wait */
static qboolean
Cbuf_RunEnds(void)
{
	return cbuf_started[0] > CBUF_START_LIMIT;
}

static long long
Cbuf_Clock(void)
{
#ifdef YQ2_UNIT_TESTS
	return Sys_Microseconds() + cbuf_test_usec;
#else
	return Sys_Microseconds();
#endif
}

/* Whether a count has started text for too long. A clock that goes back
   only gives it more time: the bound of text holds without one. */
static qboolean
Cbuf_TooSlow(qboolean server)
{
	const long long now = Cbuf_Clock();

	if (cbuf_texts[server] < CBUF_START_TIMED)
	{
		cbuf_texts[server]++;
		cbuf_timed[server] = now;
	}

	return now - cbuf_timed[server] > CBUF_START_USEC;
}

/*
 * Whether the line that runs may start text of len bytes, which gets the
 * mark cbuf_source. Everything that lets text run text asks this, and it is
 * what ends a text that starts itself again (FIX507): behind so many bytes,
 * or behind so many seconds. With the first no the console says which command
 * it was, cmd and arg, never the text itself.
 *
 * The player's text: what lines have queued in this run is dropped, and the
 * run ends. What waited before it stays and runs in the next run of the buffer,
 * which can be in the same frame, with a new count.
 * A server's: only a server's text is dropped, and nothing of a server's is
 * started for the rest of the frame. The run goes on: the player's config files
 * that a server had run again are not dropped, and they cannot begin the
 * same again in the next frame.
 */
static qboolean
Cbuf_MayStart(const char *cmd, const char *arg, size_t len)
{
	const qboolean server = (Cbuf_LineOwner() >= CBUF_GAME);
	int *started = &cbuf_started[server];

	if (!cbuf_nested || !cmd_line_depth)
	{
		return true; /* no line of the buffer runs */
	}

	if (*started > CBUF_START_LIMIT)
	{
		return false;
	}

	*started += Q_max((int)len, CBUF_START_LEAST);

	if (Cbuf_TooSlow(server))
	{
		*started = CBUF_START_LIMIT + 1;
	}

	if (*started <= CBUF_START_LIMIT)
	{
		return true;
	}

	Com_Printf("Stopped at \"%s%s%s\"%s: too much text started by other text in one frame. What it queued is dropped. A loop needs a \"wait\".\n",
			cmd, arg[0] ? " " : "", arg, server ? ", a server's" : "");

	if (!server)
	{
		/* what is dropped can be of a file that a config.cfg runs, whose
		   own end waited behind a wait and stays (FIX491) */
		Cbuf_ForgetConfig();
	}

	cmd_text.cursize = Cbuf_Strip(cmd_text.data, cmd_text_src,
			cmd_text.cursize, CBUF_STARTED, server ? CBUF_GAME : CBUF_PLAYER, CBUF_BOTH);

	return false;
}

/*
 * The same for a line that changes the game directory to dir. It is asked
 * before the change, so the directory that is in force stays. Its config files
 * have run up to the line that names dir: what still waits of them is dropped
 * with the player's other text.
 *
 * message: it is no line, but a server's message (FIX516). It takes from the
 * count of that server's text, and with a no the caller ends the connection
 * and says why.
 *
 * A server cannot have the player's files run again and again until the
 * player's count is used up: where its own count took something here, the load
 * of the files has a limit of its own.
 */
qboolean
Cbuf_MayChangeGame(const char *dir, qboolean message)
{
	const int before = cbuf_started[1];

	if (message)
	{
		if (before + CBUF_START_SERVERGAME > CBUF_START_LIMIT)
		{
			return false;
		}

		cbuf_started[1] += CBUF_START_SERVERGAME;
	}
	else if (!Cbuf_MayStart("game", dir, (Cbuf_LineOwner() >= CBUF_GAME) ?
			CBUF_START_SERVERGAME : CBUF_START_GAME))
	{
		return false;
	}

	cbuf_change_own = (cbuf_started[1] > before);

	return true;
}

/* The mark of the text that is queued now */
static cbufmark_t
Cbuf_QueuedAs(void)
{
	return cbuf_source | (cmd_line_depth ? CBUF_STARTED : 0);
}

/*
 * Whether len bytes can be added at the end of the buffer.
 */
qboolean
Cbuf_Fits(size_t len)
{
	return cmd_text.cursize + len < cmd_text.maxsize;
}

/*
 * Adds command text at the end of the buffer, all of it or nothing. A
 * line that is made of several pieces goes through Cbuf_AddLine: added
 * one by one, some of them could fit and others not.
 */
void
Cbuf_AddText(const char *text)
{
	size_t l;

	l = strlen(text);

	if (!Cbuf_Fits(l))
	{
		Cbuf_Refuse(text);
		return;
	}

	if (!Cbuf_MayStart(Cmd_Argv(0), "", l))
	{
		return;
	}

	Cbuf_SetMarks(cmd_text_src + cmd_text.cursize, Cbuf_QueuedAs(), l);
	SZ_Write(&cmd_text, text, strlen(text));
}

/*
 * Adds text and a line end, both or neither: without its line end the
 * text would be one line with whatever is added next (FIX487).
 */
void
Cbuf_AddLine(const char *text)
{
	if (!Cbuf_Fits(strlen(text) + 1))
	{
		Cbuf_Refuse(text);
		return;
	}

	Cbuf_AddText(text);
	Cbuf_AddText("\n");
}

/*
 * Cbuf_AddText for the engine's own commands behind a change that has
 * happened: they run also when the text whose line made the change is
 * stopped (Cbuf_MayStart).
 */
void
Cbuf_AddKeptText(const char *text)
{
	const int depth = cmd_line_depth;

	cmd_line_depth = 0;
	Cbuf_AddText(text);
	cmd_line_depth = depth;
}

/*
 * Adds text a server sent (svc_stufftext) at the end of the buffer.
 * Cbuf_DropServerText discards it when the connection ends.
 */
void
Cbuf_AddServerText(const char *text)
{
	cbufmark_t saved;

	saved = cbuf_source;
	cbuf_source = CBUF_SERVER;
	Cbuf_AddText(text);
	cbuf_source = saved;
}

/*
 * The CBUF_* of the text of the game that runs here, while another line
 * runs: the higher owner counts, and text that comes in a line which a server
 * made run is not sent either (FIX456).
 */
static cbufmark_t
Cbuf_SourceOfGame(void)
{
	return (cbuf_source & CBUF_MADE) | Q_max(Cbuf_LineOwner(), CBUF_GAME);
}

/*
 * The same for text of the game that this program runs (CBUF_GAME). In a
 * line of another server's it stays that server's.
 */
void
Cbuf_AddGameText(const char *text)
{
	cbufmark_t saved;

	saved = cbuf_source;
	cbuf_source = Cbuf_SourceOfGame();
	Cbuf_AddText(text);
	cbuf_source = saved;
}

/*
 * The CBUF_* of text that the running line names: a file, an alias, a key, a
 * cvar's value. owner is whose it is, a TEXT_*, and own says that it is a
 * server's own words. Where the player or the game here runs the line, the
 * higher of the two counts. Where a server made the line run, the text is a
 * server's own words, or it is marked CBUF_MADE (FIX456).
 */
static cbufmark_t
Cbuf_SourceWith(cbufmark_t owner, qboolean own)
{
	const cbufmark_t line = Cbuf_LineOwner();

	if (line < CBUF_SERVER && !(cbuf_source & CBUF_MADE) &&
		(line != CBUF_HELD || owner == TEXT_PLAYER))
	{
		return Q_max(line, owner) | (cbuf_source & CBUF_LOAD);
	}

	if (own)
	{
		return CBUF_SERVER;
	}

	if (!Cbuf_ExecutingLineForServer())
	{
		cmd_unsent_told = false;
	}

	return owner | CBUF_LINE | CBUF_MADE;
}

/*
 * Cbuf_AddLine for the binding of key, a server's text if a server bound
 * it, the one that whose says, a TEXT_*. A refusal names the key and not
 * the text, which can hold a password (FIX491).
 */
void
Cbuf_AddBindingLine(const char *text, int whose, const char *key)
{
	cbufmark_t saved;

	if (!Cbuf_Fits(strlen(text) + 1))
	{
		Com_Printf(CBUF_NO_ROOM "the binding of %s\n", key);
		return;
	}

	saved = cbuf_source;
	cbuf_source = Cbuf_SourceWith((cbufmark_t)whose, whose == TEXT_SERVER);
	Cbuf_AddLine(text);
	cbuf_source = saved;
}

/*
 * Adds the player's own text at the end of the buffer, marked as the
 * player's even while a server line runs: the settings optimizer's own
 * line (FIX436).
 */
void
Cbuf_AddPlayerText(const char *text)
{
	cbufmark_t saved;

	saved = cbuf_source;
	cbuf_source = CBUF_PLAYER;
	Cbuf_AddText(text);
	cbuf_source = saved;
}

/*
 * The game directory has changed, and a load of the player's config files
 * begins (Qcommon_ExecConfigs). True if a server is why (FIX454): its message
 * or line named the directory, or the player's own comes back after that
 * (Cvar_RestoreGame). Asked before the text that waits runs, which can end
 * the connection: no server names the directory then.
 * The answer holds for the directory until the next load begins, so what still
 * waits of an older load goes by it as well (Cmd_Exec_f).
 * 2 if this load has a limit of its own, too (cbuf_change_own).
 */
int
Cbuf_ConfigBegins(void)
{
	const qboolean own = cbuf_change_own;

	cbuf_change_own = false;
	cbuf_dir_held = Cbuf_LineOwner() != CBUF_PLAYER ||
		Cvar_ServerWrote("game");

	return cbuf_dir_held ? 1 + own : 0;
}

/*
 * Adds the exec of the player's config files at the end of the buffer
 * (Qcommon_ExecConfigs). It is the player's text, whichever line changed
 * the game directory (FIX156): the files are the player's, not the
 * server's bytes, so the binds in them stay the player's and config.cfg
 * saves them back unchanged. When a server is why they run, the text is
 * held (FIX454): held is what Cbuf_ConfigBegins said of this load.
 * start is for the lines of a load up to the exec of config.cfg, whenever
 * one of them runs (CBUF_CONFIG_START, FIX491), rest for the line behind it.
 * What still waits of an older load goes, but for the text of its files: its
 * lines would load the files of the same directory, the one that is in force
 * when they run, and this load does that behind them (FIX516). As many of its
 * last lines as waited before this run stay when the player's text is stopped,
 * as those would have: the files of the directory in force are loaded then. No
 * more of them, or files that name each other would begin again in each frame.
 * A load with a limit of its own takes nothing from the player's.
 */
void
Cbuf_AddConfigText(const char *start, const char *rest, int held)
{
	const int len = strlen(start) + strlen(rest);
	const int before = cmd_text.cursize;
	const int depth = cmd_line_depth;
	int i, stay;
	cbufmark_t saved;

	saved = cbuf_source;
	cbuf_source = CBUF_LOAD | (held ? CBUF_HELD : CBUF_PLAYER);
	cmd_unsent_told = false;

	if (held > 1 && !Cbuf_RunEnds())
	{
		/* not counted, but queued by the line that runs, if one does. Behind
		   a stop of the player's text it is refused as any other text */
		cbuf_source = Cbuf_QueuedAs();
		cmd_line_depth = 0;
	}

	cbuf_source |= CBUF_CONFIG_START;
	Cbuf_AddText(start);
	cbuf_source &= ~CBUF_CONFIG_START;
	Cbuf_AddText(rest);
	cmd_line_depth = depth;
	cbuf_source = saved;

	if (cmd_text.cursize != before + len)
	{
		return; /* stopped: what waited of an older load loads the files */
	}

	cbuf_load_own = (held > 1);

	for (i = 0, stay = 0; i < before; i++)
	{
		stay += (cmd_text.data[i] == '\n' && (cmd_text_src[i] & CBUF_LOAD_LINE) &&
			!(cmd_text_src[i] & CBUF_STARTED));
	}

	cmd_text.cursize = Cbuf_Strip(cmd_text.data, cmd_text_src,
			cmd_text.cursize, CBUF_LOAD_LINE, CBUF_PLAYER, CBUF_HELD);

	for (i = cmd_text.cursize - 1; i >= cmd_text.cursize - len; i--)
	{
		stay -= (cmd_text.data[i] == '\n');
		cmd_text_src[i] |= CBUF_LOAD_LINE;

		if (stay >= 0)
		{
			cmd_text_src[i] &= ~CBUF_STARTED;
		}
	}
}

/*
 * Cvar_Set from the engine, in a server's line too: the value is the
 * player's, but a server is why it is written now, so the config files
 * that the write may run are held (Cbuf_AddConfigText, FIX454), and have a
 * limit of their own (FIX516), but not without end in one frame: a loop of the
 * player's can go this way. Not so a value that waits for the next game: the
 * start of that has the files run (Cvar_GetLatchedVars).
 */
void
Cbuf_SetCvarHeld(const char *var_name, const char *value)
{
	cbufmark_t saved;

	saved = cbuf_source;
	cbuf_source = CBUF_HELD;
	/* one behind each change that a server has in a frame, and behind one of
	   a frame before */
	cbuf_change_own = (cbuf_ends++ <= CBUF_START_LIMIT / CBUF_START_SERVERGAME);
	Cvar_Set(var_name, value);
	cbuf_change_own = false;
	cbuf_source = saved;
}

/*
 * Discards every byte of server text still in the command buffer and
 * the defer buffer. Called when the connection the text came from ends
 * (CL_Disconnect). Text the player queued stays, in its order.
 *
 * It does not change the source of the line that runs now: a server
 * line that drops stays the server's for the rest of its run, so what
 * it does after the drop is still refused where a server's use is
 * (FIX153). The source is the player's again at the next line, which
 * Cbuf_Execute tags itself, or when the line ends in Com_Error
 * (Cbuf_ResetSource).
 */
void
Cbuf_DropServerText(void)
{
	int len;

	cmd_text.cursize = Cbuf_Strip(cmd_text.data, cmd_text_src,
			cmd_text.cursize, 0, CBUF_GAME, CBUF_BOTH);

	len = Cbuf_Strip((byte *)defer_text_buf, defer_text_src,
			strlen(defer_text_buf), 0, CBUF_GAME, CBUF_BOTH);
	defer_text_buf[len] = 0;
}

/* the lines of CBUF_SLOT become empty ones; true if there were some */
static qboolean
Cbuf_DropSlotsIn(byte *buf, cbufmark_t *src, size_t len)
{
	qboolean found = false;
	size_t i;

	for (i = 0; i < len; i++)
	{
		if (src[i] & CBUF_SLOT)
		{
			buf[i] = '\n';
			src[i] &= ~CBUF_SLOT;
			found = true;
		}
	}

	return found;
}

/*
 * The game directory has changed (FS_BuildGameSpecificSearchPath): what
 * waits to load or to save a game of the old one, by its slot, would do it
 * to another game now (FIX517).
 */
void
Cbuf_DropSlots(void)
{
	const qboolean waits = Cbuf_DropSlotsIn(cmd_text.data, cmd_text_src,
			cmd_text.cursize);
	const qboolean deferred = Cbuf_DropSlotsIn((byte *)defer_text_buf,
			defer_text_src, strlen(defer_text_buf));

	if (waits || deferred)
	{
		Com_Printf("The game directory has changed: no game loaded or saved from the menu.\n");
	}
}

static void
Cbuf_ForgetConfigIn(cbufmark_t *src, size_t len)
{
	size_t i;

	while (len > 0 && !(src[len - 1] & CBUF_CONFIG))
	{
		len--;
	}

	for (i = 0; i < len; i++)
	{
		if ((src[i] & CBUF_OWNER) < CBUF_GAME && !(src[i] & CBUF_SLOT))
		{
			/* held or not, as it was */
			src[i] = (src[i] & ~CBUF_CONFIG) | CBUF_CONFIG_START;
		}
	}
}

/*
 * The rest of a config.cfg that still waits is that of another file now:
 * the game directory changes, or the file is asked for again. Its end
 * says nothing, and a line of it that runs behind the end of the new one
 * changes what that one has set. So does what waits in front of a load's
 * exec lines: the rest of its default.cfg or yq2.cfg, behind a wait.
 */
void
Cbuf_ForgetConfig(void)
{
	Cbuf_ForgetConfigIn(cmd_text_src, cmd_text.cursize);
	Cbuf_ForgetConfigIn(defer_text_src, strlen(defer_text_buf));
}

/*
 * Called by Com_Error before its teardown and its longjmp: the error
 * ends the line that raised it, which never returns to Cbuf_Execute to
 * restore the source. Without it the teardown's text (the configs
 * CL_Disconnect execs) and the next frame's lines would be the
 * server's. The error ends every line that runs, so none is running
 * after it (Cmd_ExecutingLine), and no Cbuf_Execute is.
 */
void
Cbuf_ResetSource(void)
{
	/* the run ends here, too: its time is a server's up to now (FIX507) */
	if (cbuf_nested && cbuf_texts[1])
	{
		cbuf_ended = Cbuf_Clock();
	}

	cbuf_source = CBUF_PLAYER;
	cmd_line_depth = 0;
	cbuf_nested = 0;
}

/*
 * What the player does with a key is the player's, whatever line runs
 * then: the client reads the keyboard inside a server's "precache"
 * (CL_RegisterSounds), and a key runs in no line of anyone's (FIX457).
 * The text of a binding that a server wrote is queued as that server's
 * still (Key_AddBindingText): what the game that runs here bound may start
 * a level also while another server's line runs, and what another server
 * bound may not, whoever's line it is (FIX455). Between the two calls no
 * line runs, so a cvar that a menu only carries along keeps its owner
 * (Cvar_NoteWriter). The line that runs has its own source back after
 * Cbuf_EndKey, the very CBUF_* it had. An error in between ends that line
 * too, and Cbuf_ResetSource has set both.
 */
cbufline_t
Cbuf_BeginKey(void)
{
	const cbufline_t line = {cbuf_source, cmd_line_depth};

	cbuf_source = CBUF_PLAYER;
	cmd_line_depth = 0;

	return line;
}

void
Cbuf_EndKey(cbufline_t line)
{
	cbuf_source = line.source;
	cmd_line_depth = line.depth;
}

/*
 * What is queued from here to Cbuf_EndKey names a saved game by its slot in
 * the game directory in use, and does not run in another one (CBUF_SLOT).
 */
cbufline_t
Cbuf_BeginSlots(void)
{
	const cbufline_t line = {cbuf_source, cmd_line_depth};

	cbuf_source |= CBUF_SLOT;

	return line;
}

/*
 * True while Cmd_ExecuteString runs a line, from the buffer, EXEC_NOW
 * or any other caller (FIX158). A cvar write outside every line is the
 * engine's own: no text wrote the value, so it neither makes the value
 * the player's nor the server's (Cvar_NoteWriter).
 */
qboolean
Cmd_ExecutingLine(void)
{
	return cmd_line_depth > 0;
}

/*
 * True while Cbuf_Execute runs a line of the server's bytes (FIX151,
 * FIX461), or Cmd_ExecuteServerString its line (FIX435). A
 * command that refuses a server's use reads this, so it refuses such a
 * line whatever state the line finds: a level change, a killserver or a
 * demo ending before the line runs does not let it through.
 * It says which server's (FIX455), for a binding, a cvar and the commands
 * of Cmd_AddLocalCommand, and whether the words are its own (FIX456);
 * TEXT_PLAYER is 0.
 */
int
Cbuf_ExecutingServerText(void)
{
	return (Cbuf_LineOwner() == CBUF_HELD) ? TEXT_PLAYER : Cbuf_LineOwner();
}

qboolean
Cbuf_ExecutingLoad(void)
{
	return Cmd_ExecutingLine() && (cbuf_source & CBUF_LOAD);
}

/*
 * True while a line of the player's runs because of a server: out of a config
 * file that runs again (CBUF_HELD), or named by a server's line (CBUF_MADE).
 */
qboolean
Cbuf_ExecutingLineForServer(void)
{
	return Cbuf_LineOwner() == CBUF_HELD || (cbuf_source & CBUF_MADE);
}

/*
 * Puts text in front of what waits in the buffer. Returns false, with
 * the buffer as it was, when both do not fit (FIX487): the caller then
 * says what did not run.
 */
static qboolean
Cbuf_Insert(const char *text)
{
	size_t l;

	l = strlen(text);

	if (l > (size_t)(cmd_text.maxsize - cmd_text.cursize))
	{
		return false;
	}

	/* the text, and where each byte came from */
	memmove(cmd_text.data + l, cmd_text.data, cmd_text.cursize);
	Cbuf_MoveMarks(cmd_text_src + l, cmd_text_src, cmd_text.cursize);
	memcpy(cmd_text.data, text, l);
	Cbuf_SetMarks(cmd_text_src, Cbuf_QueuedAs(), l);
	cmd_text.cursize += l;

	return true;
}

/*
 * Adds command text immediately after the current command
 */
void
Cbuf_InsertText(char *text)
{
	if (Cbuf_MayStart(Cmd_Argv(0), "", strlen(text)) && !Cbuf_Insert(text))
	{
		Cbuf_Refuse(text);
	}
}

void
Cbuf_CopyToDefer(void)
{
	memcpy(defer_text_buf, cmd_text_buf, cmd_text.cursize);
	Cbuf_MoveMarks(defer_text_src, cmd_text_src, cmd_text.cursize);
	defer_text_buf[cmd_text.cursize] = 0;
	cmd_text.cursize = 0;
}

void
Cbuf_InsertFromDefer(void)
{
	if (Cbuf_Insert(defer_text_buf))
	{
		/* the deferred text keeps where it came from */
		Cbuf_MoveMarks(cmd_text_src, defer_text_src, strlen(defer_text_buf));
	}
	else
	{
		Com_Printf(CBUF_NO_ROOM "the commands that waited for the level change\n");
	}

	defer_text_buf[0] = 0;
}

void
Cbuf_ExecuteText(int exec_when, char *text)
{
	switch (exec_when)
	{
		case EXEC_NOW:
			Cmd_ExecuteString(text);
			break;
		case EXEC_INSERT:
			Cbuf_InsertText(text);
			break;
		case EXEC_APPEND:
			Cbuf_AddText(text);
			break;
		default:
			Com_Error(ERR_FATAL, "Cbuf_ExecuteText: bad exec_when");
	}
}

/*
 * A frame begins (Qcommon_Mainloop). A server's text has one count and one
 * time for all runs of the buffer in it (FIX507).
 */
void
Cbuf_NewFrame(void)
{
	cbuf_started[1] = 0;
	cbuf_texts[1] = 0;
	cbuf_ends = 0;
}

void
Cbuf_Execute(void)
{
	int i;
	char *text;
	char line[1024];
	int quotes;
	cbufmark_t saved, linesrc;
	qboolean load;

	if (cbuf_nested && (Cbuf_RunEnds() || cbuf_nested >= CBUF_MAX_NESTED))
	{
		return;
	}

	if(cmd_wait > 0)
	{
		// make sure that "wait" in scripts waits for ~16.66ms (1 frame at 60fps)
		// regardless of framerate
		if (Sys_Milliseconds() - cmd_wait <= 16)
		{
			return;
		}
		cmd_wait = 0;
	}

	if (!cbuf_nested)
	{
		/* a new run: what waits was started by none of its lines */
		cbuf_started[0] = 0;
		cbuf_texts[0] = 0;

		/* the time since the last run is not that of a server's text */
		if (cbuf_texts[1])
		{
			cbuf_timed[1] += Cbuf_Clock() - cbuf_ended;
		}

		for (i = 0; i < cmd_text.cursize; i++)
		{
			cmd_text_src[i] &= ~CBUF_STARTED;
		}
	}

	cbuf_nested++;

	while (cmd_text.cursize)
	{
		/* find a \n or ; line break, or the end of the text of this
		   source: a server's text and the player's never make one
		   line, so neither's quotes, comment or missing \n change how
		   the other's is read (FIX461) */
		text = (char *)cmd_text.data;
		linesrc = cmd_text_src[0];

		quotes = 0;

		for (i = 0; i < cmd_text.cursize; i++)
		{
			if (cmd_text_src[i] != linesrc)
			{
				break;
			}

			if (text[i] == '"')
			{
				quotes++;
			}

			if (!(quotes & 1) && (text[i] == ';'))
			{
				break; /* don't break if inside a quoted string */
			}

			if (text[i] == '\n')
			{
				break;
			}
		}

		if (i > sizeof(line) - 1)
		{
			memcpy(line, text, sizeof(line) - 1);
			line[sizeof(line) - 1] = 0;
		}
		else
		{
			memcpy(line, text, i);
			line[i] = 0;
		}

		/* delete the text from the command buffer and move remaining
		   commands down this is necessary because commands (exec,
		   alias) can insert data at the beginning of the text buffer */
		if (i == cmd_text.cursize)
		{
			cmd_text.cursize = 0;
		}
		else
		{
			/* the \n or ; goes with its line, the first byte of the
			   other source's text does not */
			if (cmd_text_src[i] == linesrc)
			{
				i++;
			}

			cmd_text.cursize -= i;
			memmove(text, text + i, cmd_text.cursize);
			Cbuf_MoveMarks(cmd_text_src, cmd_text_src + i, cmd_text.cursize);
		}

		if (linesrc & CBUF_CONFIG_END)
		{
			Qcommon_ConfigLoaded();
		}
		else if (linesrc & CBUF_CONFIG_START)
		{
			Qcommon_ConfigNotLoaded();
		}

		/* execute the command line. Its source is its own bytes', and
		   so is that of what it queues while it runs, in a
		   Cbuf_Execute nested inside a server line too: the player's
		   text there (queued before that line, or through
		   Cbuf_AddConfigText, as the configs a game directory change
		   execs) runs as the player's (FIX156). FIX113 had the nested
		   lines take the current source, which made the player's own
		   config files the server's there. */
		saved = cbuf_source;
		cbuf_source = linesrc & ~(CBUF_CONFIG | CBUF_SLOT | CBUF_STARTED |
				CBUF_LOAD_LINE);

		load = (linesrc & CBUF_LOAD_LINE) != 0;

		/* the time that a server's line takes is none of the player's
		   (FIX507): not for what comes behind it, and not for the
		   player's files that it has run again */
		if (Cbuf_LineOwner() >= CBUF_GAME)
		{
			cbuf_texts[0] = 0;
		}

		/* the first line of a load with a limit of its own (FIX516), and
		   the player's first line behind one */
		if (load && cbuf_load_own)
		{
			cbuf_load_own = false;
			cbuf_load_ran = true;
			cbuf_texts[0] = 0;
			cbuf_started[0] -= CBUF_START_LIMIT;
		}
		else if (cbuf_load_ran && Cbuf_LineOwner() == CBUF_PLAYER)
		{
			cbuf_load_ran = false;
			cbuf_texts[0] = 0;
		}

		Cmd_ExecuteString(line);
		cbuf_source = saved;

		if (cmd_wait > 0 || Cbuf_RunEnds())
		{
			/* skip out while text still remains in buffer,
			   leaving it for after we're done waiting */
			break;
		}
	}

	/* Com_Error, the one caller of Cbuf_ResetSource, does not come back here;
	   a test's line does */
	if (cbuf_nested > 0)
	{
		cbuf_nested--;
	}

	if (cbuf_texts[1])
	{
		cbuf_ended = Cbuf_Clock();
	}
}

/*
 * Adds command line parameters as script statements Commands lead with
 * a +, and continue until another +
 *
 * Set commands are added early, so they are guaranteed to be set before
 * the client and server initialize for the first time.
 *
 * Other commands are added late, after all initialization is complete.
 */
void
Cbuf_AddEarlyCommands(qboolean clear)
{
	int i;
	char *s;

	for (i = 0; i < COM_Argc(); i++)
	{
		s = COM_Argv(i);

		if (strcmp(s, "+set") != 0)
		{
			continue;
		}

		Cbuf_AddText(va("set %s %s\n", COM_Argv(i + 1), COM_Argv(i + 2)));

		if (clear)
		{
			COM_ClearArgv(i);
			COM_ClearArgv(i + 1);
			COM_ClearArgv(i + 2);
		}

		i += 2;
	}
}

/*
 * Adds command line parameters as script statements
 * Commands lead with a + and continue until another + or -
 * quake +developer 1 +map amlev1
 *
 * Returns true if any late commands were added, which
 * will keep the demoloop from immediately starting
 */
qboolean
Cbuf_AddLateCommands(void)
{
	int i, j;
	size_t s;
	char *text, c;
	int argc;
	qboolean has_args = false;

	/* build the combined string to parse from */
	s = 0;
	argc = COM_Argc();

	for (i = 1; i < argc; i++)
	{
		s += strlen(COM_Argv(i)) + 1;
	}

	if (!s)
	{
		return false;
	}

	text = Z_Malloc(s + 1);
	text[0] = 0;

	for (i = 1; i < argc; i++)
	{
		strcat(text, COM_Argv(i));

		if (i != argc - 1)
		{
			strcat(text, " ");
		}
	}

	/* pull out the commands */
	for (i = 0; i < s - 1; i++)
	{
		if (text[i] == '+')
		{
			i++;

			for (j = i; (text[j] != '+') && !(text[j] == '-' && text[j-1] == ' ') && (text[j] != 0); j++)
			{
			}

			c = text[j];
			text[j] = 0;

			Cbuf_AddLine(text + i);

			has_args = true;
			text[j] = c;
			i = j - 1;
		}
	}

	Z_Free(text);

	return has_args;
}

/* Behind a refusal: the cvar that made a line of the player's the
   server's, by name and never its value. Another value from the player
   gives the line back. */
static void
Cmd_NameServerValue(void)
{
	if (cmd_macro_source)
	{
		Com_Printf("The line counts as a server's: the value of %s counts as one.\n",
				cmd_macro_name);
	}
}

/*
 * True, with a line, if exec does not run a file of this name: one that does
 * not end in .cfg, named by a line with a server's own words in it (FIX456).
 * A server's words can be in any other file: the player's console dump and the
 * log, which hold what the console printed, and a download, which is all its
 * own. None of these is a .cfg. A name in the player's own words is not
 * refused, also where a server made the line run, nor one in the text of the
 * game that runs here.
 */
static qboolean
Cmd_ExecRefused(const char *name)
{
	const size_t len = strlen(name);

	if (!(Cbuf_ExecutingServerText() & TEXT_SERVER) ||
		(len >= 4 && !Q_strcasecmp(name + len - 4, ".cfg")))
	{
		return false;
	}

	Com_Printf("exec: a server may only run a file whose name ends in .cfg.\n");
	Cmd_NameServerValue();

	return true;
}

/*
 * Execute a script file
 */
static void
Cmd_Exec_f(void)
{
	char *f;
	int len;
	cbufmark_t saved;
	qboolean own, may, sent;

	if (Cmd_Argc() != 2)
	{
		Com_Printf("exec <filename> : execute a script file\n");
		return;
	}

	if (Cmd_ExecRefused(Cmd_Argv(1)))
	{
		return;
	}

	len = FS_LoadFile2(Cmd_Argv(1), (void **)&f, 2);

	if (!f)
	{
		Com_Printf("couldn't exec %s\n", Cmd_Argv(1));
		return;
	}

	/* A server's own words, whoever runs them (FIX514) */
	sent = file_from_server;

	saved = cbuf_source;

	/* A file that a load reads. The load can have waited since a time when
	   the directory was another one: where a server is why it changed, the
	   file is held, whatever the load was queued as (FIX454), and one that
	   the line names by a server's value or alias is one that a server made
	   run. */
	if ((cbuf_source & CBUF_LOAD) && cbuf_dir_held)
	{
		cbuf_source |= (Cbuf_LineOwner() < CBUF_GAME) ? CBUF_HELD : CBUF_MADE;
	}

	cbuf_source = Cbuf_SourceWith(sent ? TEXT_SERVER : TEXT_PLAYER, sent);
	/* a larger file finds no room: it is refused below, and does not use up
	   what the lines behind it may start */
	may = Cbuf_MayStart("exec", Cmd_Argv(1),
			Q_max(Q_min(len, cmd_text.maxsize), CBUF_START_FILE));

	if (may)
	{
		Com_Printf(sent ? "execing %s, which a server sent: its lines count as a server's.\n" :
				"execing %s.\n", Cmd_Argv(1));

		f[len] = '\n'; // make sure last line has a newline
		f[len+1] = '\0';

		/* A server's exec loads nothing of the player's: the binds and cvars
		   it sets are the server's, and are not saved. */
		own = !sent && !Cbuf_ExecutingServerText() && Qcommon_ConfigAsked(f);

		if (!Cbuf_Insert(f))
		{
			Com_Printf(CBUF_NO_ROOM "%s (none of its settings were loaded)\n",
					Cmd_Argv(1));
		}
		else if (own)
		{
			cmd_text_src[strlen(f) - 1] |= CBUF_CONFIG_END;
		}
	}

	cbuf_source = saved;

	FS_FreeFile(f);
}

/*
 * True, with a line, if a secret of the player's (Cvar_IsSecret) does
 * not go into the line that runs, nor out with it (rcon), and it is
 * discarded: a server's line, by its own bytes or by a value it
 * expanded, or a held one (CBUF_HELD, FIX454).
 */
static qboolean
Cmd_SecretRefused(void)
{
	if (cmd_macro_source || Cbuf_ExecutingServerText())
	{
		Com_Printf("A server's line may not hold the player's password, discarded.\n");
		Cmd_NameServerValue();
		return true;
	}

	if (Cbuf_LineOwner() == CBUF_HELD)
	{
		Com_Printf("Config files that run again because of a server may not use the player's password, discarded.\n");
		return true;
	}

	return false;
}

/*
 * True, with a line, if the words of the line that runs do not go into a
 * message to a server: they are the player's, and a server made the line run
 * (FIX456). Whatever sends words of its line asks this. what is the command
 * that was not sent. The line is printed once for a file, and once for the
 * config files that run again.
 */
qboolean
Cmd_SendRefused(const char *what)
{
	if (!Cbuf_ExecutingLineForServer())
	{
		return false;
	}

	if (!cmd_unsent_told)
	{
		cmd_unsent_told = true;
		Com_Printf("\"%s\" was not sent to the server: the line is yours, and a server made it run. Others with it are not named.\n",
				what);
	}

	return true;
}

/*
 * The mode for the Q_fopen of record and serverrecord: mode, "wb", which
 * replaces a file that is there, and with an "x" behind it in a line that
 * holds a server's text, which may not (FIX500). The open then makes
 * the file or fails (C11 7.21.5.3, O_EXCL), so the volume says which names are
 * the same, and a link counts as a file, also one to nothing. On Windows, no
 * target (record 0008), Microsoft documents the "x" of _wfopen from Visual
 * Studio 2015 on; the page for 2013 does not list it, so an older runtime may
 * not know it. errno is for Cmd_WriteFailed: Q_fopen may fail and set none.
 */
const char *
Cmd_WriteMode(const char *mode)
{
	errno = 0;
	return Cbuf_ExecutingServerText() ? va("%sx", mode) : mode;
}

/*
 * Says why that Q_fopen opened nothing. The command's argument is the name.
 */
void
Cmd_WriteFailed(void)
{
	if (errno == EEXIST)
	{
		Com_Printf("%s: %s is there already, and a server may not replace it. To replace it, type the command and the name yourself.\n",
				Cmd_Argv(0), Cmd_Argv(1));
		Cmd_NameServerValue();
	}
	else
	{
		Com_Printf("ERROR: couldn't open.\n");
	}
}

/*
 * Inserts the current value of a variable as command text
 *
 * A value a server line wrote is the server's (FIX158): it is queued
 * as server text whoever runs vstr, as an alias a server defined is
 * (FIX156), until the player's text writes the cvar again. The text
 * behind it keeps its own source.
 */
static void
Cmd_Vstr_f(void)
{
	const char	*v;
	cbufmark_t saved, owner;

	if (Cmd_Argc() != 2) {
		Com_Printf("vstr <variablename> : execute a variable command\n");
		return;
	}

	if (Cvar_IsSecret(Cmd_Argv(1)) && Cmd_SecretRefused())
	{
		return;
	}

	v = Cvar_VariableString(Cmd_Argv(1));

	saved = cbuf_source;
	owner = (cbufmark_t)Cvar_ServerWrote(Cmd_Argv(1));
	cbuf_source = Cbuf_SourceWith(owner, owner == TEXT_SERVER);

	if (Cbuf_MayStart("vstr", Cmd_Argv(1), strlen(v)) && !Cbuf_Insert(va("%s\n", v)))
	{
		Com_Printf(CBUF_NO_ROOM "vstr %s\n", Cmd_Argv(1));
	}

	cbuf_source = saved;
}

/*
 * Just prints the rest of the line to the console
 */
static void
Cmd_Echo_f(void)
{
	int i;

	for (i = 1; i < Cmd_Argc(); i++)
	{
		Com_Printf("%s ", Cmd_Argv(i));
	}

	Com_Printf("\n");
}

/*
 * Creates a new command that executes
 * a command string (possibly ; seperated)
 *
 * An alias a server line defines is the server's (FIX156): its body
 * runs as server text whenever it is expanded (Cmd_ExecuteString), so
 * the player's own use of the name, typed, bound or named by another
 * alias, does not run the server's body as the player's. It stays the
 * server's until the player's text defines it again. A server line
 * that writes the body the alias already has leaves its owner as it
 * was, so a server that runs the player's own configuration again does
 * not take over the player's aliases. But the game that runs here makes
 * another server's alias its own so (FIX455).
 * The body is a server's own words if its line wrote it, or one that wrote
 * the very same. What a file of the player's defines when a server has it
 * run is TEXT_LINE: a server's, but the words are the player's (FIX456).
 */
static void
Cmd_Alias_f(void)
{
	cmdalias_t *a;
	char cmd[1024];
	int i, c;
	char *s;
	cbufmark_t source;
	qboolean sent;

	if (Cmd_Argc() == 1)
	{
		Com_Printf("Current alias commands:\n");

		for (a = cmd_alias; a; a = a->next)
		{
			Com_Printf("%s : %s\n", a->name, a->value);
		}

		return;
	}

	s = Cmd_Argv(1);

	if (strlen(s) >= MAX_ALIAS_NAME)
	{
		Com_Printf("Alias name is too long\n");
		return;
	}

	/* if the alias already exists, reuse it */
	for (a = cmd_alias; a; a = a->next)
	{
		if (!strcmp(s, a->name))
		{
			break;
		}
	}

	if (!a)
	{
		a = Z_Malloc(sizeof(cmdalias_t));
		a->next = cmd_alias;
		cmd_alias = a;
	}

	strcpy(a->name, s);

	/* copy the rest of the command line */
	cmd[0] = 0; /* start out with a null string */
	c = Cmd_Argc();

	for (i = 2; i < c; i++)
	{
		Q_strlcat(cmd, Cmd_Argv(i), sizeof(cmd));

		if (i != (c - 1))
		{
			Q_strlcat(cmd, " ", sizeof(cmd));
		}
	}

	Q_strlcat(cmd, "\n", sizeof(cmd));

	/* the player's text makes it the player's; the server's makes it
	   the server's unless the body is the one already there */
	source = (cbufmark_t)Cbuf_ExecutingServerText();
	sent = (Cbuf_LineOwner() == CBUF_SERVER);

	if (a->value)
	{
		if (!strcmp(a->value, cmd))
		{
			source = Q_min(source, a->source);
			sent |= a->sent;
		}

		Z_Free(a->value);
	}

	a->value = CopyString(cmd);
	a->source = source;
	a->sent = sent;
}

int
Cmd_Argc(void)
{
	return cmd_argc;
}

char *
Cmd_Argv(int arg)
{
	if ((unsigned)arg >= cmd_argc)
	{
		return cmd_null_string;
	}

	return cmd_argv[arg];
}

/*
 * Returns a single string containing argv(1) to argv(argc()-1)
 */
char *
Cmd_Args(void)
{
	return cmd_args;
}

/* Whether line[i] to line[end] hold a character that is somebody else's. Any
   that is no blank counts, also one that the tokenizer takes for a blank (from
   0x80 up where char is signed, and those below ' '): between two arguments it
   goes out as it is (Cmd_Args). */
static qboolean
Cmd_HoldsOther(const char *line, size_t i, size_t end)
{
	for ( ; i < end; i++)
	{
		if (!strchr(" \t\r\n", line[i]) && !(cmd_line_marks[i] & LINE_SERVERS))
		{
			return true;
		}
	}

	return false;
}

/*
 * The value of a cvar goes into the line at line[i], for the $ and the name
 * that stand up to line[end]: len bytes, of the owner source. Moves the marks
 * with the text, and notes what the line cannot show later.
 */
static void
Cmd_MarkValue(const char *line, size_t i, size_t end, const char *value,
		size_t len, cbufmark_t source)
{
	const byte servers = cmd_line_marks[i] & LINE_SERVERS;
	byte begins = 0;
	size_t k;

	for (k = i; k < end; k++)
	{
		begins |= cmd_line_marks[k] & LINE_BEGINS;
	}

	/* a $ of the server's took a word for the name of a cvar: what comes of
	   it tells the server the word, since it has set cvars of such names */
	cmd_line_other |= servers && Cmd_HoldsOther(line, i, end);

	if (source & TEXT_SERVER)
	{
		begins = LINE_BEGINS;
		cmd_line_other |= (source != TEXT_SERVER) && value[strspn(value, " \t\r\n")];
	}

	memmove(cmd_line_marks + i + len, cmd_line_marks + end, strlen(line + end) + 1);
	memset(cmd_line_marks + i, servers | (source == TEXT_SERVER ? LINE_SERVERS : 0), len);
	cmd_line_marks[i] |= begins;
}

static char *
Cmd_MacroExpandString(char *text)
{
	size_t len, cur;
	int i, count;
	qboolean inquote, secret;
	char *scan;
	static char expanded[MAX_STRING_CHARS];
	char temporary[MAX_STRING_CHARS];
	const char *token;
	char *start;
	cbufmark_t source;

	inquote = false;
	secret = false;
	scan = text;

	len = strlen(scan);
	cur = len;

	if (len >= MAX_STRING_CHARS)
	{
		Com_Printf("Line exceeded %i chars, discarded.\n", MAX_STRING_CHARS);
		return NULL;
	}

	count = 0;

	for (i = 0; i < cur; i++)
	{
		size_t j;

		if (scan[i] == '"')
		{
			inquote ^= 1;
		}

		if (inquote)
		{
			continue; /* don't expand inside quotes */
		}

		if (scan[i] != '$')
		{
			continue;
		}

		/* scan out the complete macro */
		start = scan + i + 1;
		token = COM_Parse(&start);

		if (!start)
		{
			continue;
		}

		/* a value a server line wrote makes the line the server's
		   (FIX158), as a byte the server sent does */
		source = (cbufmark_t)Cvar_ServerWrote(token);

		if (source > cmd_macro_source)
		{
			if (!(cmd_macro_source & CBUF_SERVER))
			{
				Q_strlcpy(cmd_macro_name, token, sizeof(cmd_macro_name));
			}

			cmd_macro_source = source;
		}

		secret |= Cvar_IsSecret(token);
		token = (char *)Cvar_VariableString(token);

		j = strlen(token);
		len += j;

		if (len >= MAX_STRING_CHARS)
		{
			Com_Printf("Expanded line exceeded %i chars, discarded.\n",
					MAX_STRING_CHARS);
			return NULL;
		}

		Cmd_MarkValue(scan, i, start - scan, token, j, source);

		memcpy(temporary, scan, i);
		memcpy(temporary + i, token, j);
		strcpy(temporary + i + j, start);

		Q_strlcpy(expanded, temporary, sizeof(expanded));
		scan = expanded;
		cur = strlen(expanded);
		i--;

		if (++count == 100)
		{
			Com_Printf("Macro expansion loop, discarded.\n");
			return NULL;
		}
	}

	if (inquote)
	{
		Com_Printf("Line has unmatched quote, discarded.\n");
		return NULL;
	}

	/* asked of the whole line: what makes it the server's may stand
	   behind the secret (FIX454) */
	if (secret && Cmd_SecretRefused())
	{
		return NULL;
	}

	return scan;
}

/*
 * Parses the given string into command line tokens.
 * $Cvars will be expanded unless they are in a quoted token
 */
void
Cmd_TokenizeString(char *text, qboolean macroExpand)
{
	int i;
	const char *com_token;

	/* clear the args from the last string */
	for (i = 0; i < cmd_argc; i++)
	{
		Z_Free(cmd_argv[i]);
	}

	cmd_argc = 0;
	cmd_args[0] = 0;
	cmd_macro_source = CBUF_PLAYER;
	memset(cmd_line_marks, 0, sizeof(cmd_line_marks));
	cmd_line_other = false;

	/* macro expand the text */
	if (macroExpand)
	{
		text = Cmd_MacroExpandString(text);
	}

	if (!text)
	{
		return;
	}

	cmd_line = text;

	while (1)
	{
		/* skip whitespace up to a /n */
		while (*text && *text <= ' ' && *text != '\n')
		{
			text++;
		}

		if (*text == '\n')
		{
			/* a newline seperates commands in the buffer */
			text++;
			break;
		}

		if (!*text)
		{
			return;
		}

		/* set cmd_args to everything after the first arg */
		if (cmd_argc == 1)
		{
			int l;

			Q_strlcpy(cmd_args, text, sizeof(cmd_args));

			/* strip off any trailing whitespace */
			l = strlen(cmd_args) - 1;

			for ( ; l >= 0; l--)
			{
				if (cmd_args[l] <= ' ')
				{
					cmd_args[l] = 0;
				}

				else
				{
					break;
				}
			}
		}

		com_token = COM_Parse(&text);

		if (!text)
		{
			return;
		}

		if (cmd_argc < MAX_STRING_TOKENS)
		{
			cmd_argv[cmd_argc] = Z_Malloc(strlen(com_token) + 1);
			strcpy(cmd_argv[cmd_argc], com_token);

			if (cmd_argc < 2)
			{
				cmd_argv_end[cmd_argc] = text - cmd_line;
			}

			cmd_argc++;
		}
	}
}

/* links a command in: Cmd_AddCommand and Cmd_AddPlayerCommand */
static void
Cmd_AddFunction(const char *cmd_name, xcommand_t function)
{
	cmd_function_t *cmd;
	cmd_function_t **pos;

	/* fail if the command is a variable name */
	if (Cvar_VariableString(cmd_name)[0])
	{
		Cmd_RemoveCommand(cmd_name);
	}

	/* fail if the command already exists */
	for (cmd = cmd_functions; cmd; cmd = cmd->next)
	{
		if (!strcmp(cmd_name, cmd->name))
		{
			Com_Printf("Cmd_AddCommand: %s already defined\n", cmd_name);
			return;
		}
	}

	cmd = Z_Malloc(sizeof(cmd_function_t));
	cmd->name = cmd_name;
	cmd->function = function;

	/* link the command in */
	pos = &cmd_functions;
	while (*pos && strcmp((*pos)->name, cmd->name) < 0)
	{
		pos = &(*pos)->next;
	}
	cmd->next = *pos;
	*pos = cmd;
}

void
Cmd_AddCommand(const char *cmd_name, xcommand_t function)
{
	Cmd_AddFunction(cmd_name, function);
}

/*
 * The player-only registry (TASK284): the commands, and the first
 * arguments of a command, that a line holding a server's bytes may not
 * run, each with the line it prints instead. It is the one list of what
 * refuses server text; Cmd_ExecuteLine asks it before it runs a
 * command, so a command registered here needs no check of its own.
 * tests/check-player-only-commands.sh holds the registrations against
 * tests/baselines/player-only-commands.txt.
 */
typedef struct cmd_playeronly_s
{
	struct cmd_playeronly_s *next;
	char *name;
	char *arg1;          /* NULL: the whole command */
	qboolean local;      /* the text of the game that runs here may, too */
	char *refusal;
} cmd_playeronly_t;

static cmd_playeronly_t *cmd_playeronly;

static void
Cmd_AddPlayerOnly(const char *cmd_name, const char *arg1, qboolean local,
		const char *refusal)
{
	cmd_playeronly_t *p;

	for (p = cmd_playeronly; p; p = p->next)
	{
		if (!Q_strcasecmp(p->name, cmd_name) &&
			((!p->arg1 && !arg1) || (p->arg1 && arg1 && !Q_stricmp(p->arg1, arg1))))
		{
			Z_Free(p->refusal);
			p->local = local;
			p->refusal = CopyString(refusal);
			return;
		}
	}

	p = Z_Malloc(sizeof(*p));
	p->name = CopyString(cmd_name);
	p->arg1 = arg1 ? CopyString(arg1) : NULL;
	p->local = local;
	p->refusal = CopyString(refusal);
	p->next = cmd_playeronly;
	cmd_playeronly = p;
}

/* removes every entry for cmd_name, with Cmd_RemoveCommand */
static void
Cmd_RemovePlayerOnly(const char *cmd_name)
{
	cmd_playeronly_t *p, **back;

	back = &cmd_playeronly;

	while ((p = *back) != NULL)
	{
		if (!Q_strcasecmp(p->name, cmd_name))
		{
			*back = p->next;
			Z_Free(p->name);

			if (p->arg1)
			{
				Z_Free(p->arg1);
			}

			Z_Free(p->refusal);
			Z_Free(p);
			continue;
		}

		back = &p->next;
	}
}

/*
 * Registers a command that only the player's text may run: a line that
 * holds a server's bytes prints refusal instead (Cmd_ExecuteLine). The
 * name is marked whether or not the add links function, as with
 * Cmd_AddPlayerSubcommand, so it fails closed: when the name is already a
 * command, that command keeps its own function ("already defined" is
 * printed), but a server's line may no longer run it.
 */
void
Cmd_AddPlayerCommand(const char *cmd_name, xcommand_t function,
		const char *refusal)
{
	Cmd_AddFunction(cmd_name, function);
	Cmd_AddPlayerOnly(cmd_name, NULL, false, refusal);
}

/*
 * The same, but the text of the game that this program runs may use the
 * command too (CBUF_GAME): one that starts a level here, or loads or saves
 * a game. Its module asks for that in a text to the client that plays, and
 * an rcon command does. A server on another computer and a demo have no use
 * for it but to end the player's game or replace their saves (FIX455).
 */
void
Cmd_AddLocalCommand(const char *cmd_name, xcommand_t function,
		const char *refusal)
{
	Cmd_AddFunction(cmd_name, function);
	Cmd_AddPlayerOnly(cmd_name, NULL, true, refusal);
}

/*
 * The same for one first argument of cmd_name: the command's other uses stay
 * open to a server's line. The letter case of the argument does not count, by
 * the function that the game compares the words of sv with (FIX500), so a
 * handler that takes one spelling alone is refused in the others too. The
 * command itself is registered with Cmd_AddCommand; removing it removes this.
 */
void
Cmd_AddPlayerSubcommand(const char *cmd_name, const char *arg1,
		const char *refusal)
{
	Cmd_AddPlayerOnly(cmd_name, arg1, false, refusal);
}

/* the refusal for cmd_name with arg1, NULL if a line of owner's, a TEXT_* of
   a server's, may run it */
const char *
Cmd_PlayerOnlyRefusal(const char *cmd_name, const char *arg1, int owner)
{
	cmd_playeronly_t *p;

	for (p = cmd_playeronly; p; p = p->next)
	{
		if (Q_strcasecmp(p->name, cmd_name) || (p->local && owner == TEXT_GAME))
		{
			continue;
		}

		if (!p->arg1 || (arg1 && !Q_stricmp(p->arg1, arg1)))
		{
			return p->refusal;
		}
	}

	return NULL;
}

/*
 * Removing a command drops its player-only entries too
 * (Cmd_RemovePlayerOnly): the same name added again with Cmd_AddCommand
 * is open to a server's line, so a command that must stay refused is
 * added again with Cmd_AddPlayerCommand. A plain Cmd_AddCommand over a
 * player-only command leaves it refused, except when the name is also a
 * cvar: Cmd_AddFunction then removes the command, and with it the entries,
 * before it links the plain function.
 */
void
Cmd_RemoveCommand(const char *cmd_name)
{
	cmd_function_t *cmd, **back;

	back = &cmd_functions;

	while (1)
	{
		cmd = *back;

		if (!cmd)
		{
			Com_Printf("Cmd_RemoveCommand: %s not added\n", cmd_name);
			return;
		}

		if (!strcmp(cmd_name, cmd->name))
		{
			*back = cmd->next;
			Z_Free(cmd);
			Cmd_RemovePlayerOnly(cmd_name);
			return;
		}

		back = &cmd->next;
	}
}

qboolean
Cmd_Exists(const char *cmd_name)
{
	cmd_function_t *cmd;

	for (cmd = cmd_functions; cmd; cmd = cmd->next)
	{
		if (!strcmp(cmd_name, cmd->name))
		{
			return true;
		}
	}

	return false;
}

/*
 * The one rule for a name in a line of command text (FIX435): the download
 * filter, Tab and the menus ask it. A volume may give back other characters
 * than were written, so whoever makes the line asks about the name it read.
 */
size_t
Cmd_NameSpan(const char *name)
{
	size_t i;

	for (i = 0; name[i]; i++)
	{
		if (((unsigned char)name[i] < ' ') || (name[i] == ';') || (name[i] == '"'))
		{
			break;
		}
	}

	return i;
}

/* True if name is one word in a line: a server can define an alias or a
   cvar, or have a map downloaded, whose name is more than that, and Tab
   must not put it into the player's line (FIX435). A blank is what it is
   to Cmd_TokenizeString: with a signed char, from 0x80 up too. A '$' is
   refused as well: the line would run with a cvar's value there. */
qboolean
Cmd_NameIsWord(const char *name)
{
	const char *c;

	for (c = name; *c > ' ' && *c != '$'; c++)
	{
	}

	return !*c && !name[Cmd_NameSpan(name)];
}

/* True if text does nothing in a line that holds it, and nothing as a line of
   its own: no '$', no ';', quote or control character, and its first word is
   the name of no command, alias or cvar, nor one that a server's line may not
   use and that comes later: a map registers nextserver. A command of
   Cmd_AddLocalCommand is one, whoever may use it (FIX455). The words end where
   they end for COM_Parse (FIX443). */
qboolean
Cmd_TextIsPlain(const char *text)
{
	char word[MAX_TOKEN_CHARS];
	const cmd_function_t *cmd;
	const cmdalias_t *a;
	const cmd_playeronly_t *p;
	size_t len = 0;

	if (strchr(text, '$') || text[Cmd_NameSpan(text)])
	{
		return false;
	}

	while (*text && *text <= ' ')
	{
		text++;
	}

	while (text[len] > ' ')
	{
		len++;
	}

	if (len >= sizeof(word))
	{
		return false;
	}

	memcpy(word, text, len);
	word[len] = '\0';

	for (cmd = cmd_functions; cmd; cmd = cmd->next)
	{
		if (!Q_strcasecmp(word, cmd->name))
		{
			return false;
		}
	}

	for (a = cmd_alias; a; a = a->next)
	{
		if (!Q_strcasecmp(word, a->name))
		{
			return false;
		}
	}

	for (p = cmd_playeronly; p; p = p->next)
	{
		if (!Q_strcasecmp(word, p->name))
		{
			return false;
		}
	}

	return !Cvar_Exists(word) && !Cvar_IsPlayerOnly(word);
}

const char *
Cmd_CompleteCommand(const char *partial)
{
	cmd_function_t *cmd;
	size_t len;
	int i, o, p;
	cmdalias_t *a;
	cvar_t *cvar;
	const char **pmatch;

	len = strlen(partial);

	if (!len)
	{
		return NULL;
	}

	i = 0;

	/* check for exact match */
	for (cmd = cmd_functions; cmd; cmd = cmd->next)
	{
		if (!strcmp(partial, cmd->name))
		{
			return cmd->name;
		}

		i++;
	}

	for (a = cmd_alias; a; a = a->next)
	{
		if (!strcmp(partial, a->name))
		{
			return a->name;
		}

		i++;
	}

	for (cvar = cvar_vars; cvar; cvar = cvar->next)
	{
		if (!strcmp(partial, cvar->name))
		{
			return cvar->name;
		}

		i++;
	}

	if (!i)
	{
		return NULL;
	}

	pmatch = malloc(i * sizeof(char *));
	YQ2_COM_CHECK_OOM(pmatch, "malloc()", i * sizeof(char *))
	if (!pmatch)
	{
		/* unaware about YQ2_ATTR_NORETURN_FUNCPTR? */
		return NULL;
	}

	memset(pmatch, 0, i * sizeof(char *));

	i = 0;

	/* check for partial match */
	for (cmd = cmd_functions; cmd; cmd = cmd->next)
	{
		if (!strncmp(partial, cmd->name, len))
		{
			pmatch[i] = cmd->name;
			i++;
		}
	}

	for (a = cmd_alias; a; a = a->next)
	{
		if (!strncmp(partial, a->name, len) && Cmd_NameIsWord(a->name))
		{
			pmatch[i] = a->name;
			i++;
		}
	}

	for (cvar = cvar_vars; cvar; cvar = cvar->next)
	{
		if (!strncmp(partial, cvar->name, len) && Cmd_NameIsWord(cvar->name))
		{
			pmatch[i] = cvar->name;
			i++;
		}
	}

	if (i)
	{
		if (i == 1)
		{
			Q_strlcpy(retval, pmatch[0], sizeof(retval));
		}
		else
		{
			/* Sort it */
			qsort(pmatch, i, sizeof(pmatch[0]), Q_sort_strcomp);

			Com_Printf("\n\n");

			for (o = 0; o < i; o++)
			{
				Com_Printf("  %s\n", pmatch[o]);
			}

			/* the common part, as much of it as fits (FIX451). In a
			   sorted list what the first name shares with the last,
			   all names share. */
			for (p = 0; (p < (int)sizeof(retval) - 1) && pmatch[0][p] &&
				(pmatch[0][p] == pmatch[i - 1][p]); p++)
			{
				retval[p] = pmatch[0][p];
			}

			retval[p] = '\0';
		}

		/* remove list */
		free(pmatch);

		return retval;
	}

	/* remove list */
	free(pmatch);

	return NULL;
}

const char *
Cmd_CompleteMapCommand(const char *partial)
{
	strlist_t mapNames;

	mapNames = FS_ListFiles2("maps/*.bsp", 0, 0);

	if (mapNames.num)
	{
		size_t len;
		int i, j, k, nbMatches;
		char *mapName, *lastsep;
		const char **pmatch;
		qboolean partialFillContinue = true;

		len = strlen(partial);
		nbMatches = 0;
		memset(retval, 0, sizeof(retval));

		pmatch = malloc(mapNames.num * sizeof(char*));
		YQ2_COM_CHECK_OOM(pmatch, "malloc()", (mapNames.num + 1) * sizeof(char*))
		if (!pmatch)
		{
			/* unaware about YQ2_ATTR_NORETURN_FUNCPTR? */
			StrList_Free(&mapNames);
			return retval;
		}

		for (i = 0; i < mapNames.num; i++)
		{
			if ((lastsep = strrchr(mapNames.data[i], '/')))
			{
				mapName = lastsep + 1;
			}
			else
			{
				mapName = mapNames.data[i];
			}

			mapName = strtok(mapName, ".");

			/* check for exact match */
			if (!Q_strcasecmp(partial, mapName))
			{
				Q_strlcpy(retval, partial, sizeof(retval));
			}

			/* check for partial match */
			else if (!Q_strncasecmp(partial, mapName, len) && Cmd_NameIsWord(mapName))
			{
				pmatch[nbMatches] = mapName;
				nbMatches++;
			}
		}

		if (nbMatches == 1)
		{
			Q_strlcpy(retval, pmatch[0], sizeof(retval));
		}
		else if (nbMatches > 1)
		{
			Com_Printf("\n=================\n\n");

			/* Sort it */
			qsort(pmatch, nbMatches, sizeof(pmatch[0]), Q_sort_strcomp);
			size_t pmatchlen = strlen(pmatch[0]);

			for (j = 0; j < nbMatches; j++)
			{
				Com_Printf("%s\n", pmatch[j]);
			}

			//partial complete
			for (j = 0; j < pmatchlen; j++)
			{
				for (k = 1; k < nbMatches; k++)
				{
					if (j >= strlen(pmatch[k]) || tolower((unsigned char)pmatch[0][j]) != tolower((unsigned char)pmatch[k][j]))
					{
						partialFillContinue = false;
						break;
					}
				}

				if (partialFillContinue)
				{
					retval[j] = pmatch[0][j];
				}
				else
				{
					break;
				}
			}
		}

		free(pmatch);
		StrList_Free(&mapNames);
	}

	return retval;
}

qboolean
Cmd_IsComplete(const char *command)
{
	cmd_function_t *cmd;
	cmdalias_t *a;
	cvar_t *cvar;

	/* check for exact match */
	for (cmd = cmd_functions; cmd; cmd = cmd->next)
	{
		if (!strcmp(command, cmd->name))
		{
			return true;
		}
	}

	for (a = cmd_alias; a; a = a->next)
	{
		if (!strcmp(command, a->name))
		{
			return true;
		}
	}

	for (cvar = cvar_vars; cvar; cvar = cvar->next)
	{
		if (!strcmp(command, cvar->name))
		{
			return true;
		}
	}

	return false;
}

/*
 * The one question of FIX512, asked of the expanded line of the player's
 * before it runs, when a server's value stands in it: would the server choose
 * what is done with something of somebody else's, and learn it?
 *
 * Yes where a server's value begins in front of the first word, in it or at
 * its end, also an empty value, and anything in the line is somebody else's.
 * And yes in a line of alias or bind, wherever the value stands, if the text
 * behind the name holds anything of somebody else's: the text runs later,
 * when nothing tells the value from the words any more. A value of both
 * counts as that anywhere in such a line, in the name too. So does a name
 * that is not the server's alone with a value in front of it, in it or at its
 * end: the server would choose which word is the name. In quotes the $name
 * stays in the text, and the line that runs then is asked.
 */
static qboolean
Cmd_ServerDecides(const char *line)
{
	const size_t len = strlen(line);
	size_t i;

	for (i = 0; i <= cmd_argv_end[0]; i++)
	{
		if (cmd_line_marks[i] & LINE_BEGINS)
		{
			return cmd_line_other || Cmd_HoldsOther(line, 0, len);
		}
	}

	if (Q_strcasecmp(cmd_argv[0], "alias") && Q_strcasecmp(cmd_argv[0], "bind"))
	{
		return false;
	}

	/* a value in front of the name, in it or at its end, an empty one too:
	   what is not the server's alone would be the name */
	for ( ; cmd_argc > 1 && i <= cmd_argv_end[1]; i++)
	{
		if ((cmd_line_marks[i] & LINE_BEGINS) &&
			Cmd_HoldsOther(line, cmd_argv_end[0], cmd_argv_end[1]))
		{
			return true;
		}
	}

	return cmd_line_other ||
		Cmd_HoldsOther(line, (cmd_argc > 1) ? cmd_argv_end[1] : len, len);
}

/* ugly hack to suppress warnings from default.cfg in Key_Bind_f() */
qboolean doneWithDefaultCfg;

/*
 * A complete command line has been parsed, so try to execute it
 */
static void
Cmd_ExecuteLine(char *text)
{
	cmd_function_t *cmd;
	cmdalias_t *a;
	cbufmark_t saved;

	Cmd_TokenizeString(text, true);

	/* a line that expanded a value a server line wrote is the
	   server's for its run, and so is what it queues and writes
	   (FIX158). Cmd_ExecuteString restores the source after it. A
	   server's own line may take the value of any setting (FIX456). */
	if (cmd_macro_source && Cbuf_LineOwner() != CBUF_SERVER)
	{
		const cbufmark_t made = (Cbuf_LineOwner() == CBUF_HELD) ? CBUF_MADE : 0;
		const cbufmark_t owner = made ? CBUF_LINE : Cbuf_LineOwner();

		cbuf_source = (cbuf_source & ~CBUF_OWNER) | made |
			((cmd_macro_source & CBUF_SERVER) ? CBUF_BOTH : Q_max(owner, cmd_macro_source));
	}

	/* execute the command line */
	if (!Cmd_Argc())
	{
		return; /* no tokens */
	}

	if ((cmd_macro_source & CBUF_SERVER) && Cbuf_LineOwner() != CBUF_SERVER &&
		Cmd_ServerDecides(cmd_line))
	{
		Com_Printf("Not run: the value of %s counts as a server's, and it stands in this line's command, or beside other words in a line of alias or bind.\n",
				cmd_macro_name);
		return;
	}

	if(Cmd_Argc() > 1 && Q_strcasecmp(cmd_argv[0], "exec") == 0 && Q_strcasecmp(cmd_argv[1], "yq2.cfg") == 0)
	{
		/* exec yq2.cfg is done directly after exec default.cfg, see Qcommon_Init() */
		doneWithDefaultCfg = true;
	}

	/* check functions */
	for (cmd = cmd_functions; cmd; cmd = cmd->next)
	{
		if (!Q_strcasecmp(cmd_argv[0], cmd->name))
		{
			const int owner = Cbuf_ExecutingServerText();
			const char *refusal;

			/* the player-only registry: the one place a command
			   refuses a line that holds a server's bytes (TASK284) */
			if (owner != TEXT_PLAYER &&
				(refusal = Cmd_PlayerOnlyRefusal(cmd->name, Cmd_Argv(1), owner)) != NULL)
			{
				Com_Printf("%s", refusal);
				Cmd_NameServerValue();
				return;
			}

			/* rcon sends a secret of the player's: not from a held
			   line either (FIX454) */
			if (!strcmp(cmd->name, "rcon") && Cmd_SecretRefused())
			{
				return;
			}

			if (!cmd->function)
			{
				/* forward to server command */
				Cmd_ExecuteString(va("cmd %s", text));
			}
			else
			{
				cmd->function();
			}

			return;
		}
	}

	/* check alias */
	for (a = cmd_alias; a; a = a->next)
	{
		if (!Q_strcasecmp(cmd_argv[0], a->name))
		{
			/* a server's body is queued as the server's, whoever
			   names it; a player's as the line that names it, so a
			   server line that names it still queues server text
			   (FIX156). The text behind it keeps its own source. */
			saved = cbuf_source;
			cbuf_source = Cbuf_SourceWith(a->source, a->sent);

			if (Cbuf_MayStart(a->name, "", strlen(a->value)) && !Cbuf_Insert(a->value))
			{
				Com_Printf(CBUF_NO_ROOM "%s\n", a->name);
			}

			cbuf_source = saved;
			return;
		}
	}

	/* check cvars */
	if (Cvar_Command())
	{
		return;
	}

#ifndef DEDICATED_ONLY
	/* send it as a server command if we are connected */
	Cmd_ForwardToServer();
#endif
}

/*
 * Runs one line. It counts as running for Cmd_ExecutingLine, and the
 * source it starts with is the one it leaves (FIX158): a line that a
 * server's `$` value made the server's is so for its own run only.
 * Com_Error leaves through Cbuf_ResetSource instead.
 */
void
Cmd_ExecuteString(char *text)
{
	cbufmark_t saved;

	saved = cbuf_source;
	cmd_line_depth++;

	Cmd_ExecuteLine(text);

	if (cmd_line_depth > 0)
	{
		cmd_line_depth--;
	}

	cbuf_source = saved;
}

/*
 * Runs one line as a server's text, whatever runs around it (FIX435):
 * what rcon sends to a game the client program hosts. What the line
 * queues, defines and writes is the server's too, as with a line from
 * Cbuf_AddGameText: whoever sent it knows the password of the game that
 * runs here (FIX455). The line that comes next has its own source, also
 * when this one ends in Com_Error (Cbuf_ResetSource).
 */
void
Cmd_ExecuteServerString(char *text)
{
	cbufmark_t saved;

	saved = cbuf_source;
	cbuf_source = Cbuf_SourceOfGame();
	Cmd_ExecuteString(text);
	cbuf_source = saved;
}

static void
Cmd_List_f(void)
{
	cmd_function_t *cmd;
	int i;

	i = 0;

	for (cmd = cmd_functions; cmd; cmd = cmd->next, i++)
	{
		Com_Printf("%s\n", cmd->name);
	}

	Com_Printf("%i commands\n", i);
}

void
Cmd_Init(void)
{
	/* register our commands */
	Cmd_AddCommand("cmdlist", Cmd_List_f);
	Cmd_AddCommand("exec", Cmd_Exec_f);
	Cmd_AddCommand("vstr", Cmd_Vstr_f);
	Cmd_AddCommand("echo", Cmd_Echo_f);
	Cmd_AddCommand("alias", Cmd_Alias_f);
	Cmd_AddCommand("wait", Cmd_Wait_f);
}

void
Cmd_Shutdown(void)
{
	cmdalias_t *next;

	while (cmd_alias != NULL)
	{
		next = cmd_alias->next;
		Z_Free(cmd_alias->value);
		Z_Free(cmd_alias);
		cmd_alias = next;
	}
}
