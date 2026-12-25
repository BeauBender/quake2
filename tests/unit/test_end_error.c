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
 * An error while a connection ends does not end the program (FIX518), nor does
 * it make the engine forget that `game` is a setting to save (FIX529). A server
 * that names other directories does not either (FIX530).
 *
 * The real Com_Error, with the real CL_Drop behind it (stub_error_drop), the
 * real way back to the player's game directory, and the real config files.
 * Each test runs in a child with a home directory of its own. What the child
 * prints comes back to the test: the console, or the end of the program.
 *
 * =======================================================================
 */

#include <ctype.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"

extern sizebuf_t cmd_text;             /* src/common/cmdparser.c */
extern int cmd_wait;                   /* src/common/cmdparser.c */
extern char datadir[MAX_OSPATH];       /* src/common/filesystem.c */
extern qboolean no_paks;               /* test_config_kept.c */

void CL_Connect_f(void);               /* src/client/cl_network.c */
void Key_Init(void);                   /* cl_keyboard.c, in test_cbuf_lines.c */
qboolean cmds_CL_WriteConfiguration(void); /* cl_main.c, in stub_client_cmds.c */

#define FIRST "t_first: the server is gone"
#define SECOND "t_second"
#define FRAMES 60 /* more than any of these tests needs */

/* the lines that the engine runs for a load, and where one can go wrong */
static const char *const files[] = {
	"default.cfg", "yq2.cfg", "config.cfg", "autoexec.cfg"
};

typedef struct
{
	int code;           /* of the first error */
	int file;           /* the file with the error in it, 4: each of them */
	const char *line;   /* the line that raises it */
	const char *full;   /* no room in the buffer for the load, and this line waits first */
	const char *theirs; /* what the server's text made before */
} ee_case_t;

static int seconds;
static int plays;
static int held;

static void
T_Second_f(void)
{
	seconds++;
	Com_Error(ERR_DROP, SECOND " %d", seconds);
}

static void
T_Fatal_f(void)
{
	Com_Error(ERR_FATAL, "t_fatal");
}

static void
T_Plays_f(void)
{
	plays++;
}

/* A line of a load that a server is why of (FIX454) */
static void
T_Held_f(void)
{
	held += Cbuf_ExecutingLineForServer();
}

static const char *
ee_path(const char *game, const char *file)
{
	static char path[MAX_OSPATH];

	Com_sprintf(path, sizeof(path), "%s%s/%s", Sys_GetHomeDir(), game, file);
	return path;
}

static void
ee_put(const char *game, const char *file, const char *text)
{
	const char *path = ee_path(game, file);
	FILE *f;

	FS_CreatePath(path);
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fputs(text, f);
	fclose(f);
}

/* Whether the player's config.cfg is what they had */
static qboolean
ee_holds(const char *text)
{
	char is[4096];
	FILE *f = fopen(ee_path("t_mine", "config.cfg"), "rb");
	size_t n;

	T_REQUIRE(f != NULL);
	n = fread(is, 1, sizeof(is) - 1, f);
	is[n] = '\0';
	fclose(f);
	return !strcmp(is, text);
}

static qboolean
ee_error_in(int code)
{
	if (YQ2_SETJMP(abortframe) == 0)
	{
		Com_Error(code, FIRST "\n");
	}

	t_rearm_abortframe();
	return true;
}

/* What Qcommon_Frame does with the command buffer; true if no error ended it */
static qboolean
ee_frame(void)
{
	qboolean whole = false;

	if (cmd_wait > 0)
	{
		cmd_wait = Sys_Milliseconds() - 17;
	}

	Cbuf_NewFrame();

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Qcommon_ExecDueConfigs();
		Cbuf_Execute();
		whole = true;
	}

	t_rearm_abortframe();
	return whole;
}

static void
ee_frames(void)
{
	int n = 0;

	while ((!ee_frame() || cmd_text.cursize) && n < FRAMES)
	{
		n++;
	}

	T_CHECK(n < FRAMES);
}

/* The player has t_mine, and a server has named t_theirs. */
static void
ee_connect(const char *config)
{
	static char home[MAX_OSPATH];
	int i;

	no_paks = true; /* a change of the directory would look for hundreds */
	t_write_file("ee/.local/share/.keep", "", 0);
	t_write_file("ee/data/baseq2/.keep", "", 0);
	Com_sprintf(home, sizeof(home), "%s/ee", t_tmpdir());
	setenv("HOME", home, 1);
	unsetenv("XDG_DATA_HOME");
	is_portable = false;
	Sys_ForgetHomeDir();
	FS_ShutdownFilesystem();
	Com_sprintf(datadir, sizeof(datadir), "%s/data", home);
	FS_InitFilesystem();
	stub_client_cvars();
	Com_SetServerState(0);
	Key_Init();
	Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
	Cmd_AddCommand("t_second", T_Second_f);
	Cmd_AddCommand("t_fatal", T_Fatal_f);
	Cmd_AddCommand("t_plays", T_Plays_f);
	Cmd_AddCommand("t_held", T_Held_f);
	Cmd_AddCommand("disconnect", CL_Disconnect_f);

	for (i = 0; i < 4; i++)
	{
		ee_put("t_mine", files[i], "");
		ee_put("t_theirs", files[i], "");
		remove(ee_path(BASEDIRNAME, files[i])); /* another child's */
		Cvar_Get(va("t_set%d", i), "none", 0);
	}

	Cvar_Get("t_kept", "0", CVAR_ARCHIVE);
	ee_put("t_mine", "config.cfg", config);
	ee_put("t_theirs", "config.cfg", "set t_kept theirs\n");
	Cbuf_AddText("game t_mine\n");
	Cbuf_Execute();
	stub_client_connect();
	stub_write_configuration = cmds_CL_WriteConfiguration;
	stub_error_ends_connection = true;
	T_CHECK(Cvar_SetByServer("game", "t_theirs"));
	T_EQ_STR(Cvar_VariableString("t_kept"), "theirs");
}

/* Each file sets a value of its own in front of the line and one behind it. */
static void
ee_files(const ee_case_t *c, char *config, size_t size)
{
	char text[1024];
	int i;

	for (i = 0; i < 4; i++)
	{
		const qboolean here = (c->file == i || c->file == 4);

		Com_sprintf(text, sizeof(text), "set t_set%d half\nt_held\n%s\nset t_set%d mine\n%s", i,
			here ? c->line : "", i, i == 2 ? "set t_kept mine\n" : "");
		ee_put("t_mine", files[i], text);

		if (i == 2)
		{
			Q_strlcpy(config, text, size);
		}
	}
}

static void
ee_end_child(void *arg)
{
	const ee_case_t *c = arg;
	char config[1024];
	int i;

	ee_connect("set t_kept mine\n");
	ee_files(c, config, sizeof(config));

	if (c->theirs)
	{
		Cbuf_AddServerText(c->theirs);
		Cbuf_Execute();
		/* and one that waits as the connection ends */
		Cbuf_AddServerText("t_plays\n");
	}

	if (c->full)
	{
		/* one short line of the player's behind another, to the last byte
		   that does not hold the load, and one of them has an error */
		Cbuf_AddText(c->full);

		while (Cbuf_Fits(8))
		{
			Cbuf_AddText("echo a\n");
		}
	}

	T_CHECK(ee_error_in(c->code));
	T_EQ_INT(cls.state, ca_disconnected);
	T_EQ_STR(Cvar_VariableString("game"), "t_mine");
	T_CHECK(!Cvar_ServerWrote("game"));
	/* the program may end here or in any later frame */
	cmds_CL_WriteConfiguration();
	T_CHECK(ee_holds(config));
	(void)ee_frame();
	cmds_CL_WriteConfiguration();
	T_CHECK(ee_holds(config) || !strcmp(Cvar_VariableString("t_kept"), "mine"));
	ee_frames();

	for (i = 0; i < 4; i++)
	{
		T_EQ_STR(Cvar_VariableString(va("t_set%d", i)), "mine");
	}

	T_EQ_STR(Cvar_VariableString("t_kept"), "mine");
	T_EQ_STR(Cvar_VariableString("game"), "t_mine");
	T_EQ_INT(cls.state, ca_disconnected);
	T_EQ_INT(plays, 0);
	T_EQ_INT(held, 4);
	/* the settings are the file's again, so it may be written */
	T_CHECK(cmds_CL_WriteConfiguration());
	T_CHECK(!ee_holds(config));
	printf("errors behind the first: %d\n", seconds);
}

/* Runs a case: the program goes on, the first message comes first, once, and
   the second is there too. */
static void
ee_run(const ee_case_t *c, const char *second)
{
	static char out[1 << 17];
	const int status = t_expect_exit(ee_end_child, (void *)c, out, sizeof(out));
	const char *first = strstr(out, FIRST);
	const char *then = strstr(out, second);

	if (status != 0 || !first || !then || then < first || strstr(first + 1, FIRST))
	{
		const size_t len = strlen(out);

		t_fail(__FILE__, __LINE__, "error %d, \"%s\" in %s%s: exit status %d: %s", c->code, c->line,
			c->file < 4 ? files[c->file] : "each file", c->full ? ", full buffer" : "", status,
			out + (len > 300 ? len - 300 : 0));
	}
}

/* An error in each file, and in all of them, behind each of the two codes that
   end a connection. */
TEST(end_of_connection_with_an_error_in_the_players_files)
{
	static const int codes[] = {ERR_DROP, ERR_DISCONNECT};
	ee_case_t c = {0, 0, "t_second", NULL, NULL};
	int i;

	for (i = 0; i < 2; i++)
	{
		c.code = codes[i];

		for (c.file = 0; c.file <= 4; c.file++)
		{
			ee_run(&c, "ERROR: " SECOND " 1");
		}
	}
}

/* The player's own `disconnect`, and one behind a wait */
TEST(end_of_connection_with_a_disconnect_in_the_players_files)
{
	ee_case_t c = {ERR_DROP, 2, "disconnect", NULL, NULL};

	ee_run(&c, "ERROR: Disconnected from server");
	c.line = "wait\ndisconnect\nwait";
	ee_run(&c, "ERROR: Disconnected from server");
}

/* The player's files name what the server's text left behind */
TEST(end_of_connection_with_an_alias_of_the_servers_in_the_players_files)
{
	const ee_case_t c = {ERR_DROP, 2, "t_name", NULL, "alias t_name t_second\n"};

	ee_run(&c, "ERROR: " SECOND " 1");
}

/* What waits has to run before there is room for the load, and has an error */
TEST(end_of_connection_with_an_error_and_a_full_buffer)
{
	ee_case_t c = {ERR_DROP, 4, "t_second", "t_second\n", NULL};

	ee_run(&c, "ERROR: " SECOND " 1");
	c.full = "wait\nwait\nt_second\n";
	ee_run(&c, "ERROR: " SECOND " 1");
}

/* The load has a limit of its own beside what waits of the player's (FIX516),
   in the next frame too: neither is cut short. */
static void
ee_long_child(void *arg)
{
	enum { LINES = 3500 };
	static char text[LINES * 4 + 1];
	int i;

	for (i = 0; i < LINES; i++)
	{
		memcpy(text + i * 4, "t_n\n", 5);
	}

	ee_connect("");
	ee_put("t_mine", "config.cfg", text);
	Cbuf_AddText("alias t_n t_plays\n");
	Cbuf_Execute();
	Cbuf_AddText(text);
	T_CHECK(ee_error_in(ERR_DROP));
	T_CHECK(ee_frame());
	T_EQ_INT(plays, 2 * LINES);
}

TEST(end_of_connection_with_long_files)
{
	static char out[1 << 16];

	T_EQ_INT(t_expect_exit(ee_long_child, NULL, out, sizeof(out)), 0);
}

/* Files that connect and leave again in each load: a server is not why, and
   every frame ends. */
static void
ee_again_child(void *arg)
{
	int i;

	ee_connect("");
	ee_put("t_mine", "config.cfg", "connect 127.0.0.1\nset game t_theirs\ndisconnect\n");
	Cmd_AddCommand("connect", CL_Connect_f);
	T_CHECK(ee_error_in(ERR_DROP));

	for (i = 0; i < FRAMES; i++)
	{
		(void)ee_frame();
	}

	T_CHECK(ee_error_in(ERR_DROP));
	T_EQ_STR(Cvar_VariableString("game"), "t_mine");
}

TEST(end_of_connection_again_and_again)
{
	static char out[1 << 18];

	T_EQ_INT(t_expect_exit(ee_again_child, NULL, out, sizeof(out)), 0);
}

/* The program ends as before: for a second error at another moment, with the
   first message, and for an error that ends it on purpose. */
static void
ee_reply(int target, char *buffer)
{
	Com_Error(ERR_DROP, SECOND);
}

static void
ee_other_child(void *arg)
{
	static char buffer[1000];

	ee_connect("");

	if (*(const int *)arg == 0)
	{
		/* the reply to the command whose error it is */
		Com_BeginRedirect(1, buffer, sizeof(buffer), ee_reply);
		(void)ee_error_in(ERR_DROP);
	}
	else if (*(const int *)arg == 1)
	{
		(void)ee_error_in(ERR_FATAL);
	}
	else
	{
		ee_put("t_mine", "config.cfg", "t_fatal\n");
		(void)ee_error_in(ERR_DROP);
		(void)ee_frame();
	}

	printf("goes on\n");
}

TEST(an_error_at_another_moment_ends_the_program)
{
	static const char *const says[] = {
		"recursive error after: " FIRST, "Error: " FIRST, "Error: t_fatal"
	};
	static char out[1 << 16];
	int i;

	for (i = 0; i < 3; i++)
	{
		T_EQ_INT(t_expect_exit(ee_other_child, &i, out, sizeof(out)), 1);

		if (!strstr(out, says[i]) || strstr(out, "goes on"))
		{
			t_fail(__FILE__, __LINE__, "%s: %s", says[i], out);
		}
	}
}

/* The player had the engine save `game` (FIX529). */
typedef struct
{
	const char *mine;   /* the player's directory, "" for the base game */
	int end;            /* 0: connect to another server, 1: disconnect, 2: timeout */
	int file;           /* the file with the error in it, 4: each of them, 5: none */
	const char *line;   /* the line in front of the error */
	const char *is;     /* the directory in use at the end */
} ee_saved_t;

/* The text of a config file, "" if there is none */
static const char *
ee_text(const char *game, const char *file)
{
	static char text[8192];
	FILE *f = fopen(ee_path(game, file), "rb");
	size_t n = 0;

	if (f)
	{
		n = fread(text, 1, sizeof(text) - 1, f);
		fclose(f);
	}

	text[n] = '\0';
	return text;
}

/* Runs what waits, as a frame does; true if an error ended it */
static qboolean
ee_line_ends(const char *line)
{
	Cbuf_AddText(line);
	return !ee_frame();
}

static qboolean
ee_timeout(void)
{
	qboolean ended = true;

	Cvar_Get("cl_timeout", "120", 0);
	cls.realtime = cls.netchan.last_received + 121 * 1000;
	cl.timeoutcount = 5;
	Cbuf_NewFrame();

	if (YQ2_SETJMP(abortframe) == 0)
	{
		CL_ReadPackets();
		ended = false;
	}

	t_rearm_abortframe();
	return ended;
}

static void
ee_saved_child(void *arg)
{
	const ee_saved_t *c = arg;
	const char *dir = c->mine[0] ? c->mine : BASEDIRNAME;
	const cvar_t *game;
	qboolean ended;
	int i;

	ee_connect("");
	Cmd_AddCommand("connect", CL_Connect_f);
	Cbuf_AddText(va("game \"%s\"\nset game \"%s\" a\n", c->mine, c->mine));
	Cbuf_Execute();
	T_CHECK(Cvar_SetByServer("game", "t_theirs"));
	Cbuf_AddServerText("alias t_name set game t_else\n");
	Cbuf_Execute();
	game = Cvar_Get("game", "", 0);

	T_REQUIRE(game->flags & CVAR_ARCHIVE);

	for (i = 0; i < 4; i++)
	{
		ee_put(dir, files[i], va("%s%s\n", i == 3 ? c->line : "",
			(c->file == i || c->file == 4) ? "t_second" : "t_plays"));
	}

	ended = (c->end == 0) ? ee_line_ends("connect 127.0.0.1\n") :
		(c->end == 1) ? ee_line_ends("disconnect\n") : ee_timeout();
	T_EQ_INT(ended, c->end == 1 || c->file < 5);

	/* the directory that is left was saved, with no way to the player's */
	T_CHECK(strstr(ee_text("t_theirs", "config.cfg"), "generated by") != NULL);
	T_CHECK(strstr(ee_text("t_theirs", "config.cfg"), "set game") == NULL);

	ee_frames();
	T_CHECK(seconds == (c->file < 4 ? 1 : c->file == 4 ? 4 : 0));
	T_EQ_STR(game->string, c->is);
	T_EQ_INT(Cvar_ServerWrote("game") != TEXT_PLAYER, strcmp(c->is, c->mine) != 0);
	T_CHECK(game->flags & CVAR_ARCHIVE);

	/* and in the file: the player's name, never one of a server's */
	T_CHECK(cmds_CL_WriteConfiguration());
	T_EQ_INT(strstr(ee_text(c->is[0] ? c->is : BASEDIRNAME, "config.cfg"),
		va("set game \"%s\"\n", c->mine)) != NULL, !strcmp(c->is, c->mine));
	T_CHECK(strstr(ee_text(c->is[0] ? c->is : BASEDIRNAME, "config.cfg"), "t_else\"") == NULL);
	T_CHECK(strstr(ee_text("t_theirs", "config.cfg"), "set game") == NULL);
}

static void
ee_saved_run(const ee_saved_t *c)
{
	static const char *const ends[] = {"connect", "disconnect", "timeout"};
	static char out[1 << 17];
	const int status = t_expect_exit(ee_saved_child, (void *)c, out, sizeof(out));

	if (status != 0)
	{
		const size_t len = strlen(out);

		t_fail(__FILE__, __LINE__, "\"%s\", %s, error in %s: exit status %d: %s", c->mine,
			ends[c->end], c->file < 4 ? files[c->file] : c->file == 4 ? "each file" : "no file",
			status, out + (len > 300 ? len - 300 : 0));
	}
}

/* Each way that a connection ends, with an error in each file, in all of them
   and in none: the name of the player's directory is still one that is saved,
   and theirs. */
TEST(end_of_connection_keeps_game_a_saved_setting)
{
	static const char *const mine[] = {"t_mine", ""};
	ee_saved_t c = {NULL, 0, 0, "", NULL};
	int i;

	for (i = 0; i < 2; i++)
	{
		c.mine = c.is = mine[i];

		for (c.end = 0; c.end < 3; c.end++)
		{
			for (c.file = 0; c.file <= 5; c.file++)
			{
				ee_saved_run(&c);
			}
		}
	}
}

/* A line of the server's, which the player's autoexec.cfg runs by its name,
   names another directory: that one is a server's with the error behind it and
   without, and is not saved. */
TEST(end_of_connection_saves_no_game_of_a_servers)
{
	ee_saved_t c = {"t_mine", 0, 3, "t_name\n", "t_else"};

	for (c.end = 0; c.end < 3; c.end++)
	{
		c.file = 3;
		ee_saved_run(&c);
		c.file = 5;
		ee_saved_run(&c);
	}
}

/* A line of the files that goes to the base game takes the flag, as it does when
   it is typed; behind the end of a connection the flag is there still. */
static void
ee_base_child(void *arg)
{
	ee_connect("");
	Cbuf_AddText("game t_mine\nset game t_mine a\n");
	Cbuf_Execute();
	T_CHECK(Cvar_SetByServer("game", "t_theirs"));
	ee_put("t_mine", "autoexec.cfg", "game \"\"\n");
	T_CHECK(!ee_timeout());
	ee_frames();
	T_EQ_STR(Cvar_VariableString("game"), "");
	T_CHECK(!Cvar_ServerWrote("game"));
	T_CHECK(Cvar_Get("game", "", 0)->flags & CVAR_ARCHIVE);
}

TEST(end_of_connection_keeps_the_flag_over_the_base_game)
{
	static char out[1 << 16];

	T_EQ_INT(t_expect_exit(ee_base_child, NULL, out, sizeof(out)), 0);
}

/* The player's own `set game <mod> a`, with an error in a file of that mod */
static void
ee_set_child(void *arg)
{
	const cvar_t *game;
	int i;

	ee_connect("");

	for (i = 0; i < 4; i++)
	{
		ee_put("t_new", files[i], "");
	}

	Cbuf_AddText("disconnect\n");
	ee_frames();
	game = Cvar_Get("game", "", 0);
	T_CHECK(!(game->flags & CVAR_ARCHIVE));
	ee_put("t_new", files[*(const int *)arg], "t_second\n");
	T_CHECK(ee_line_ends("set game t_new a\n"));
	ee_frames();
	T_EQ_INT(seconds, 1);
	T_EQ_STR(game->string, "t_new");
	T_CHECK(game->flags & CVAR_ARCHIVE);
	/* the directory that is left has no line of it */
	T_CHECK(strstr(ee_text("t_mine", "config.cfg"), "generated by") != NULL);
	T_CHECK(strstr(ee_text("t_mine", "config.cfg"), "set game") == NULL);
	/* a name that is refused behind it leaves no flag for the next one */
	Cvar_FullSet("game", "t_new", CVAR_LATCH | CVAR_SERVERINFO);
	Cbuf_AddText("set game ../x a\ngame t_mine\n");
	ee_frames();
	T_EQ_STR(game->string, "t_mine");
	T_CHECK(!(game->flags & CVAR_ARCHIVE));
}

TEST(set_game_with_an_error_in_its_files_is_saved)
{
	static char out[1 << 16];
	int i;

	for (i = 0; i < 4; i++)
	{
		if (t_expect_exit(ee_set_child, &i, out, sizeof(out)) != 0)
		{
			t_fail(__FILE__, __LINE__, "error in %s: %s", files[i], out);
		}
	}
}

#define EE_NAMES 10

/* A server puts directories in use, one behind the other (FIX530). */
typedef struct
{
	const char *mine;     /* the player's directory, "" for the base game */
	const char *flag;     /* " a" if the player has it saved, or "" */
	const char *names[EE_NAMES]; /* what the server names, up to NULL */
	const char *typed;    /* the player's line behind that, or NULL */
	const char *theirs;   /* the player's config.cfg in t_theirs, or NULL */
	int end;              /* as above, 3: an error */
	const char *is;       /* the directory in use at the end */
	qboolean saved;       /* and whether it is saved */
	const char *start;    /* the player's config.cfg in baseq2, or NULL */
} ee_moves_t;

/* No config file of a directory holds a line that names one. */
static void
ee_no_line_names_a_directory(const char *mine)
{
	static const char *const dirs[] = {"t_mine", "t_theirs", "t_else", BASEDIRNAME};
	int i;

	for (i = 0; i < 4; i++)
	{
		/* the player's own directory may name itself */
		const char *text = strstr(ee_text(dirs[i], "config.cfg"), "set game \"");

		T_CHECK(!text || (!strcmp(dirs[i], mine[0] ? mine : BASEDIRNAME) &&
			!strncmp(text, va("set game \"%s\"\n", mine), strlen(mine) + 12)));
	}
}

static void
ee_moves_child(void *arg)
{
	const ee_moves_t *c = arg;
	const cvar_t *game;
	int i;

	ee_connect("");
	Cmd_AddCommand("connect", CL_Connect_f);
	Cbuf_AddText(va("game \"%s\"\n", c->mine));

	if (c->flag[0])
	{
		Cbuf_AddText(va("set game \"%s\"%s\n", c->mine, c->flag));
	}

	ee_frames();
	game = Cvar_Get("game", "", 0);
	T_EQ_STR(game->string, c->mine);
	T_EQ_INT((game->flags & CVAR_ARCHIVE) != 0, c->flag[0] != '\0');

	for (i = 0; i < 4; i++)
	{
		remove(ee_path(BASEDIRNAME, files[i]));
	}

	if (c->theirs)
	{
		ee_put("t_theirs", "config.cfg", c->theirs);
	}

	if (c->start)
	{
		ee_put(BASEDIRNAME, "config.cfg", c->start);
	}

	for (i = 0; i < EE_NAMES && c->names[i]; i++)
	{
		/* by its message and by its line */
		if (i & 1)
		{
			Cbuf_AddServerText(va("set game \"%s\" a\n", c->names[i]));
		}
		else
		{
			Cbuf_NewFrame();
			T_CHECK(Cvar_SetByServer("game", c->names[i]));
		}

		ee_frames();

		if (!c->theirs && !c->start)
		{
			T_EQ_STR(game->string, c->names[i]);
			(void)cmds_CL_WriteConfiguration();
			ee_no_line_names_a_directory(c->mine);
		}
	}

	if (c->typed)
	{
		Cbuf_AddText(c->typed);
		ee_frames();
	}

	T_EQ_INT(cls.state, ca_connected);
	(void)((c->end == 0) ? ee_line_ends("connect 127.0.0.1\n") :
		(c->end == 1) ? ee_line_ends("disconnect\n") :
		(c->end == 2) ? ee_timeout() : ee_error_in(ERR_DROP));
	ee_frames();
	T_EQ_STR(game->string, c->is);
	T_CHECK(!Cvar_ServerWrote("game"));
	T_EQ_INT((game->flags & CVAR_ARCHIVE) != 0, c->saved);
	T_CHECK(cmds_CL_WriteConfiguration());
	T_EQ_INT(strstr(ee_text(c->is[0] ? c->is : BASEDIRNAME, "config.cfg"),
		va("set game \"%s\"\n", c->is)) != NULL, c->saved);

	/* what the next start reads first */
	T_CHECK(!c->start || strstr(ee_text(BASEDIRNAME, "config.cfg"), c->start));

	/* the server of the next connection is a server still, also where it names
	   the player's own directory */
	stub_client_connect();
	Cbuf_NewFrame();
	T_CHECK(Cvar_SetByServer("game", "t_else"));
	T_CHECK(Cvar_ServerWrote("game"));
	T_CHECK(Cvar_SetByServer("game", c->is));
	T_CHECK(Cvar_ServerWrote("game"));
	T_CHECK(ee_error_in(ERR_DROP));
	ee_frames();
	T_EQ_STR(game->string, c->is);
	T_CHECK(!Cvar_ServerWrote("game"));
	T_EQ_INT((game->flags & CVAR_ARCHIVE) != 0, c->saved);
}

/* each way that a connection ends */
static void
ee_moves_run(ee_moves_t c)
{
	static const char *const ends[] = {"connect", "disconnect", "timeout", "error"};
	static char out[1 << 17];

	for (c.end = 0; c.end < 4; c.end++)
	{
		if (t_expect_exit(ee_moves_child, &c, out, sizeof(out)) != 0)
		{
			const size_t len = strlen(out);

			t_fail(__FILE__, __LINE__, "\"%s\"%s, the server names \"%s\" first, %s: %s", c.mine,
				c.flag, c.names[0], ends[c.end], out + (len > 300 ? len - 300 : 0));
		}
	}
}

/* The base game, another directory, the player's own, and several in a row: the
   name is the player's again, saved if it was and not if it was not. */
TEST(end_of_connection_saves_game_whatever_a_server_named)
{
	static const char *const mine[] = {"t_mine", ""};
	static const char *const names[][EE_NAMES] = {
		{""}, {"t_theirs"}, {"", "t_mine"}, {"t_theirs", ""}, {"", "t_theirs"},
		{"", "t_theirs", "", "t_mine"}, {"t_theirs", "", "t_else", ""},
		{"t_theirs", "", "t_else", "t_mine", "", "t_theirs", "t_mine", "", "t_else", ""}
	};
	int i, k;

	for (i = 0; i < 4; i++)
	{
		for (k = 0; k < (int)(sizeof(names) / sizeof(names[0])); k++)
		{
			ee_moves_t c = {mine[i & 1], (i & 2) ? "" : " a", {NULL}, NULL, NULL, 0,
				mine[i & 1], !(i & 2)};

			memcpy(c.names, names[k], sizeof(c.names));

			/* nothing changes where the server names what is in use */
			if (strcmp(c.names[0], c.mine))
			{
				ee_moves_run(c);
			}
		}
	}
}

/* The player's config.cfg in the server's directory goes to the base game: a
   server is why it runs. */
TEST(end_of_connection_saves_game_over_a_file_of_the_servers_directory)
{
	const ee_moves_t c = {"t_mine", " a", {"t_theirs"}, NULL, "set game \"\"\n", 0, "t_mine", true};

	ee_moves_run(c);
}

/* The player's config.cfg in baseq2, which the next start reads first, names the
   mod. */
TEST(end_of_connection_saves_game_that_the_next_start_reads)
{
	const ee_moves_t c = {"t_mine", " a", {""}, NULL, NULL, 0, "t_mine", true,
		"set game \"t_mine\"\n"};

	ee_moves_run(c);
}

/* The player types a line that goes to the base game: it takes the flag, over a
   directory of a server's and over the base game that a server put in use. */
TEST(game_typed_for_the_base_game_takes_the_flag_over_a_servers)
{
	const ee_moves_t cases[] = {
		{"t_mine", " a", {"t_theirs"}, "game \"\"\n", NULL, 0, "", false},
		{"t_mine", " a", {""}, "game \"\"\n", NULL, 0, "", false},
		{"t_mine", " a", {"", "t_theirs"}, "game \"\"\n", NULL, 0, "", false},
		{"t_mine", " a", {"t_theirs"}, "set game \"\"\n", NULL, 0, "t_mine", false},
		{"t_mine", " a", {""}, "game ../x\n", NULL, 0, "t_mine", true}
	};
	int i;

	for (i = 0; i < 5; i++)
	{
		ee_moves_run(cases[i]);
	}
}

/* The player's `game ""` is one change more than a frame has: it is refused, and
   takes nothing. */
static void
ee_refused_child(void *arg)
{
	const cvar_t *game;
	int i;

	ee_connect("");
	Cbuf_AddText("game t_mine\nset game t_mine a\n");
	ee_frames();
	game = Cvar_Get("game", "", 0);
	T_CHECK(Cvar_SetByServer("game", ""));
	ee_frames();

	for (i = 0; i < 15; i++)
	{
		Cbuf_AddText((i & 1) ? "game t_else\n" : "game t_mine\n");
	}

	Cbuf_AddText("game \"\"\n");
	ee_frames();
	T_EQ_STR(game->string, "t_mine");
	T_CHECK(!(game->flags & CVAR_ARCHIVE));
	T_CHECK(ee_line_ends("disconnect\n"));
	ee_frames();
	T_EQ_STR(game->string, "t_mine");
	T_CHECK(game->flags & CVAR_ARCHIVE);
}

TEST(game_refused_by_the_limit_of_a_frame_takes_no_flag)
{
	static char out[1 << 17];

	T_EQ_INT(t_expect_exit(ee_refused_child, NULL, out, sizeof(out)), 0);
}

/* The flag comes back once. The player's file takes it behind a `disconnect`, and
   the end of the next connection does not give it. */
static void
ee_once_child(void *arg)
{
	const cvar_t *game;

	ee_connect("");
	Cbuf_AddText("game t_mine\nset game t_mine a\n");
	ee_frames();
	game = Cvar_Get("game", "", 0);
	T_CHECK(Cvar_SetByServer("game", "t_theirs"));
	ee_put("t_mine", "autoexec.cfg", "set game \"\"\n");
	T_CHECK(ee_line_ends("disconnect\n"));
	T_CHECK(game->flags & CVAR_ARCHIVE);
	ee_frames();
	T_EQ_STR(game->string, "");
	T_CHECK(!(game->flags & CVAR_ARCHIVE));
	/* its config.cfg has the line too, from when it was left */
	ee_put("t_mine", "autoexec.cfg", "");
	ee_put("t_mine", "config.cfg", "");
	stub_client_connect();
	Cbuf_NewFrame();
	T_CHECK(Cvar_SetByServer("game", "t_theirs"));
	T_CHECK(ee_line_ends("disconnect\n"));
	ee_frames();
	T_EQ_STR(game->string, "t_mine");
	T_CHECK(!(game->flags & CVAR_ARCHIVE));
}

TEST(end_of_connection_gives_the_flag_of_game_back_once)
{
	static char out[1 << 16];

	T_EQ_INT(t_expect_exit(ee_once_child, NULL, out, sizeof(out)), 0);
}

/* A game runs here as the connection ends: the player's name waits for the next
   one, and is saved from then on. */
static void
ee_latched_child(void *arg)
{
	const char *mine = arg;
	const cvar_t *game;

	ee_connect("");
	Cbuf_AddText(va("game \"%s\"\nset game \"%s\" a\n", mine, mine));
	ee_frames();
	game = Cvar_Get("game", "", 0);
	T_CHECK(Cvar_SetByServer("game", "t_theirs"));
	Com_SetServerState(2);
	Cvar_RestoreGame();
	T_EQ_STR(game->string, "t_theirs");
	T_CHECK(Cvar_ServerWrote("game"));
	Com_SetServerState(0);
	Cvar_GetLatchedVars();
	T_EQ_STR(game->string, mine);
	T_CHECK(!Cvar_ServerWrote("game"));
	T_CHECK(game->flags & CVAR_ARCHIVE);
	T_CHECK(strstr(ee_text("t_theirs", "config.cfg"), "set game") == NULL);
}

TEST(end_of_connection_saves_a_game_that_waits)
{
	static char out[1 << 16];

	T_EQ_INT(t_expect_exit(ee_latched_child, "t_mine", out, sizeof(out)), 0);
	T_EQ_INT(t_expect_exit(ee_latched_child, "", out, sizeof(out)), 0);
}

/* The player types a line while a game runs here, over a server's directory: it
   waits for the next game, and does then what it does at once elsewhere. */
typedef struct
{
	const char *mine;   /* the player's directory, saved */
	const char *theirs; /* the server's */
	qboolean ended;     /* the connection has ended: the player's name waits */
	const char *typed;
	const char *next;   /* the directory of the next game */
	qboolean saved;
	const char *is;     /* and the one behind the end of a connection */
	qboolean is_saved;
} ee_waits_t;

static void
ee_waits_child(void *arg)
{
	const ee_waits_t *c = arg;
	const cvar_t *game;

	ee_connect("");
	Cbuf_AddText(va("game \"%s\"\nset game \"%s\" a\n", c->mine, c->mine));
	ee_frames();
	game = Cvar_Get("game", "", 0);
	T_CHECK(Cvar_SetByServer("game", c->theirs));
	ee_frames();
	remove(ee_path("t_else", "config.cfg")); /* another case's */
	remove(ee_path(BASEDIRNAME, "config.cfg"));
	Com_SetServerState(2);

	if (c->ended)
	{
		Cvar_RestoreGame();
	}

	Cbuf_AddText(c->typed);
	ee_frames();
	T_EQ_STR(game->string, c->theirs);
	T_CHECK(Cvar_ServerWrote("game"));
	Com_SetServerState(0);
	Cvar_GetLatchedVars();
	ee_frames();
	T_EQ_STR(game->string, c->next);
	T_CHECK(!Cvar_ServerWrote("game"));
	T_EQ_INT((game->flags & CVAR_ARCHIVE) != 0, c->saved);
	T_CHECK(cmds_CL_WriteConfiguration());
	T_EQ_INT(strstr(ee_text(c->next[0] ? c->next : BASEDIRNAME, "config.cfg"),
		va("set game \"%s\"\n", c->next)) != NULL, c->saved);
	/* `game ""` writes its own line there, also where no game runs */
	T_CHECK(!strncmp(c->typed, "game", 4) ||
		strstr(ee_text("t_theirs", "config.cfg"), "set game") == NULL);
	T_CHECK(ee_line_ends("disconnect\n"));
	ee_frames();
	T_EQ_STR(game->string, c->is);
	T_EQ_INT((game->flags & CVAR_ARCHIVE) != 0, c->is_saved);
}

TEST(game_typed_while_a_game_runs_goes_before_the_flag_of_a_restored_name)
{
	static const ee_waits_t cases[] = {
		{"t_mine", "t_theirs", false, "set game \"\"\n", "", false, "t_mine", false},
		{"t_mine", "t_theirs", false, "game \"\"\n", "", false, "", false},
		{"t_mine", "t_theirs", false, "set game t_else\n", "t_else", true, "t_mine", true},
		{"t_mine", "", false, "set game t_else\n", "t_else", false, "t_mine", true},
		/* the player's own directory is the one that the line names */
		{"", "t_theirs", false, "set game \"\"\n", "", false, "", false},
		/* over the name that the end of a connection left waiting */
		{"t_mine", "t_theirs", true, "set game \"\"\n", "", false, "t_mine", false},
		{"t_mine", "", true, "set game t_else\n", "t_else", true, "t_mine", true},
		/* the same name: the line changes nothing */
		{"t_mine", "t_theirs", true, "set game t_mine\n", "t_mine", true, "t_mine", true},
		{"", "t_theirs", true, "set game \"\"\n", "", true, "", true}
	};
	static char out[1 << 16];
	int i;

	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
	{
		if (t_expect_exit(ee_waits_child, (void *)&cases[i], out, sizeof(out)) != 0)
		{
			const size_t len = strlen(out);

			t_fail(__FILE__, __LINE__, "case %d: %s", i, out + (len > 300 ? len - 300 : 0));
		}
	}
}

/* The client's frame is no part of the suite, so its call is read as text: the
   load is the first thing behind the jump point of an error. */
TEST(end_of_connection_load_is_first_in_the_frame)
{
	static const char *const want = "static void Qcommon_Frame(int usec) {";
	static const char *const call =
		"if (YQ2_SETJMP(abortframe)) { return; } Qcommon_ExecDueConfigs();";
	static char text[1 << 17];
	FILE *f = fopen("src/common/frame.c", "r");
	const char *at, *runs;
	size_t n = 0;
	int c, last = ' ';

	T_REQUIRE(f != NULL);

	/* each white space as one blank */
	while ((c = getc(f)) != EOF && n < sizeof(text) - 1)
	{
		c = isspace(c) ? ' ' : c;

		if (c != ' ' || last != ' ')
		{
			text[n++] = c;
		}

		last = c;
	}

	T_CHECK(feof(f));
	fclose(f);
	text[n] = '\0';
	at = strstr(text, want);
	T_REQUIRE(at != NULL);
	runs = strstr(at, call);
	T_REQUIRE(runs != NULL);
	T_CHECK(runs < strstr(at, "Cbuf_Execute();"));
}
