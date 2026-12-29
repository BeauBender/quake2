/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * =======================================================================
 *
 * TASK299: no caller a player or a server can reach ends the engine on a
 * directory it cannot make. Sys_Mkdir ends in Com_Error(ERR_FATAL); a
 * regular file where a directory belongs (a download can leave one) made
 * it fire. Each case runs the caller in a forked child (t_expect_exit)
 * with a file where the directory goes and wants the child to come back
 * with status 0 and the caller's own message, where the fatal error
 * would be status 1 and "Couldn't create dir".
 *
 * condump and record run as shipped through stub_client_cmds.c (TASK301).
 * So does the rule on a new directory with a '.' in its name (FIX264).
 *
 * =======================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/vidrules.h"
/* both headers have a client_state_t */
#define client_state_t server_client_state_t
#include "../../src/server/header/server.h"
#undef client_state_t

void CL_ParseDownload(void);
void CL_DownloadFileName(char *dest, int destlen, char *fn);

static byte netbuf[MAX_MSGLEN];
static byte svbuf[64];

static void
reset_client(void)
{
	memset(&cls, 0, sizeof(cls));
	SZ_Init(&cls.netchan.message, netbuf, sizeof(netbuf));
	Q_strlcpy(cls.downloaddir, FS_Gamedir(), sizeof(cls.downloaddir));
}

/* a regular file at path, its parent directories made */
static void
make_file(const char *path)
{
	FILE *f;

	FS_CreatePath(path);
	f = fopen(path, "w");
	T_REQUIRE(f != NULL);
	fputs("x", f);
	fclose(f);
}

static int
is_file(const char *path)
{
	struct stat st;

	return (stat(path, &st) == 0) && S_ISREG(st.st_mode);
}

static int
is_dir(const char *path)
{
	struct stat st;

	return (stat(path, &st) == 0) && S_ISDIR(st.st_mode);
}

/* the child's outcome: it came back, and said what the caller says */
static void
survived(int status, const char *out, const char *said)
{
	if (status != 0)
	{
		printf("%s", out);
	}

	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "Couldn't create dir") == NULL);

	if (said && !strstr(out, said))
	{
		t_fail(__FILE__, __LINE__, "child lacks \"%s\"; it said:\n%s", said, out);
	}
}

/* ---- FS_CreatePathTry ---- */

TEST(mkdir_try_reports_a_file_in_the_way)
{
	char path[MAX_OSPATH];
	char out[4096];

	Com_sprintf(path, sizeof(path), "%s/t299try/a", t_tmpdir());
	make_file(path);
	Com_sprintf(path, sizeof(path), "%s/t299try/a/b/file", t_tmpdir());

	t_console_reset();
	T_EQ_INT(FS_CreatePathTry(path), false);
	T_CHECK(!is_dir(va("%s/t299try/a/b", t_tmpdir())));
	(void)out;

	/* a good path, then the same again, and the refused ones */
	Com_sprintf(path, sizeof(path), "%s/t299try/ok/x/file", t_tmpdir());
	T_EQ_INT(FS_CreatePathTry(path), true);
	T_CHECK(is_dir(va("%s/t299try/ok/x", t_tmpdir())));
	T_EQ_INT(FS_CreatePathTry(path), true);
	T_EQ_INT(FS_CreatePathTry(va("%s/t299try/../x/file", t_tmpdir())), false);
	T_EQ_INT(FS_CreatePathTry(NULL), false);
	T_EQ_INT(FS_CreatePathTry(""), true);
	T_EQ_INT(FS_CreatePathTry("x"), true);
}

TEST(mkdir_try_refuses_only_a_dotdot_segment)
{
	T_EQ_INT(FS_CreatePathTry("a/../b/"), false);
	T_EQ_INT(FS_CreatePathTry("../b/"), false);
	T_EQ_INT(FS_CreatePathTry("a/.."), false);
	T_EQ_INT(FS_CreatePathTry(va("%s/t299dots/a..b/c/", t_tmpdir())), true);
	T_CHECK(is_dir(va("%s/t299dots/a..b/c", t_tmpdir())));
	T_EQ_INT(FS_CreatePathTry(va("%s/t299dots/x/Quake II..v8/y/", t_tmpdir())), true);
	T_CHECK(is_dir(va("%s/t299dots/x/Quake II..v8/y", t_tmpdir())));
}

/* ---- one table of names through every creator (TASK326) ---- */

static void
create_child(void *arg)
{
	FS_CreatePath(arg);
}

/* 'o' made, 'r' refused with the warning, 'f' failed; FS_CreatePath fails
   with the fatal error, so it runs in a child */
static int
create_verdict(char *path)
{
	char out[4 * MAX_OSPATH];
	int status = t_expect_exit(create_child, path, out, sizeof(out));

	if (status != 0)
	{
		T_CHECK(strstr(out, "Couldn't create dir") != NULL);
		return 'f';
	}

	return strstr(out, "refusing to create relative path") ? 'r' : 'o';
}

static int
try_verdict(const char *path)
{
	t_console_reset();

	if (FS_CreatePathTry(path))
	{
		return 'o';
	}

	return strstr(t_console(), "refusing to create relative path") ? 'r' : 'f';
}

TEST(mkdir_names_have_one_verdict)
{
	/* both: FS_CreatePath and FS_CreatePathTry. checked: FS_CreatePathChecked,
	   which answers true or false and whose names are FS_SafeRelativeName
	   with a file name at the end, so it takes fewer. dir: what a made
	   path leaves. */
	static const struct
	{
		const char *name;
		int both, checked;
		const char *dir;
	} names[] = {
		{"..", 'r', 'f', NULL},
		{"../x/f", 'r', 'f', NULL},
		{"a/../b/f", 'r', 'f', NULL},
		{"a/..", 'r', 'f', NULL},
		{"a\\..\\b/f", 'r', 'f', NULL},
		{"a..b/f", 'o', 'f', "a..b"},
		{"..a/f", 'o', 'f', "..a"},
		{"a../f", 'o', 'f', "a.."},
		{"a/b..c", 'o', 'f', "a"},
		{"./f", 'o', 'f', NULL},
		{"/a/f", 'o', 'f', "a"},
		{"a//b/f", 'o', 'f', "a/b"},
		{"a/b/", 'o', 'f', "a/b"},
		{"", 'o', 'f', NULL},
		{"file/f", 'f', 'f', NULL},
		{"file/a/f", 'f', 'f', NULL},
		{"a/b/f", 'o', 'o', "a/b"},
		{"f", 'o', 'o', NULL},
	};
	static const char *const bare[] = {"..", "a..b", "./", "", "x", "/"};
	char path[MAX_OSPATH + 1], base[MAX_OSPATH];
	size_t i, len;
	int c, got, want;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		for (c = 0; c < 3; c++)
		{
			/* a directory of its own, so that each starts from nothing */
			snprintf(base, sizeof(base), "%s/t326/%d/%d", t_tmpdir(), c, (int)i);
			t_write_file(va("t326/%d/%d/file", c, (int)i), "x", 1);
			snprintf(path, sizeof(path), "%s/%s", base, names[i].name);
			want = (c == 2) ? names[i].checked : names[i].both;
			got = (c == 0) ? create_verdict(path) : (c == 1) ? try_verdict(path) :
				FS_CreatePathChecked(path, strlen(base), NULL) ? 'o' : 'f';

			if (got != want)
			{
				t_fail(__FILE__, __LINE__, "creator %d, \"%s\": '%c', wanted '%c'",
					c, names[i].name, got, want);
			}

			if (names[i].dir && (want == 'o'))
			{
				T_CHECK(is_dir(va("%s/%s", base, names[i].dir)));
			}

			T_CHECK(want == 'o' || !is_dir(va("%s/a", base)));
		}
	}

	/* whole paths, the first two creators: none of these makes anything */
	for (i = 0; i < sizeof(bare) / sizeof(bare[0]); i++)
	{
		Q_strlcpy(path, bare[i], sizeof(path));
		want = i ? 'o' : 'r';
		T_EQ_INT(create_verdict(path), want);
		T_EQ_INT(try_verdict(path), want);
	}

	/* the longest path that fits, and one byte more: refused, not cut */
	for (len = MAX_OSPATH - 1; len <= MAX_OSPATH; len++)
	{
		want = (len < MAX_OSPATH) ? 'o' : 'f';

		for (c = 0; c < 3; c++)
		{
			snprintf(base, sizeof(base), "%s/t326/%d/%d", t_tmpdir(), c, (int)len);
			t_write_file(va("t326/%d/%d/file", c, (int)len), "x", 1);
			memset(path, 'n', len);
			path[len] = '\0';
			got = snprintf(path, sizeof(path), "%s/a/", base);
			path[got] = 'n';
			got = (c == 0) ? create_verdict(path) : (c == 1) ? try_verdict(path) :
				FS_CreatePathChecked(path, strlen(base), NULL) ? 'o' : 'f';
			T_EQ_INT(got, want);
			T_EQ_INT(is_dir(va("%s/a", base)), want == 'o');
		}
	}
}

/* ---- downloads ---- */

static void
download_child(void *arg)
{
	char name[MAX_OSPATH];

	(void)arg;
	reset_client();
	Q_strlcpy(cls.downloadname, "players/t299dl/skin.pcx", sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, "players/t299dl/skin.tmp", sizeof(cls.downloadtempname));
	CL_DownloadFileName(name, sizeof(name), cls.downloadtempname);

	SZ_Init(&net_message, svbuf, sizeof(svbuf));
	MSG_WriteShort(&net_message, 3);
	MSG_WriteByte(&net_message, 100);
	SZ_Write(&net_message, "abc", 3);
	MSG_BeginReading(&net_message);

	CL_ParseDownload();
	T_CHECK(cls.download == NULL);
}

TEST(mkdir_download_directory_held_by_a_file)
{
	char path[MAX_OSPATH];
	char out[4096];
	int status;

	reset_client();
	Q_strlcpy(cls.downloadtempname, "players/t299dl", sizeof(cls.downloadtempname));
	CL_DownloadFileName(path, sizeof(path), cls.downloadtempname);
	Sys_Remove(path);
	make_file(path);

	status = t_expect_exit(download_child, NULL, out, sizeof(out));
	survived(status, out, "Could not make the directory for players/t299dl/skin.tmp");
	Sys_Remove(path);
}

/* ---- rt_preset save ---- */

static char preset_dir[MAX_OSPATH];

static void
preset_child(void *arg)
{
	(void)arg;
	RTPreset_SetDir(preset_dir);
	T_EQ_INT(RTPreset_Save("t299"), 0);
	RTPreset_SetDir(NULL);
}

TEST(mkdir_rtpreset_directory_held_by_a_file)
{
	char path[MAX_OSPATH];
	char out[4096];
	int status;

	Com_sprintf(preset_dir, sizeof(preset_dir), "%s/t299rt", t_tmpdir());
	Com_sprintf(path, sizeof(path), "%s/presets", preset_dir);
	make_file(path);

	status = t_expect_exit(preset_child, NULL, out, sizeof(out));
	survived(status, out, "cannot write");
	Sys_Remove(path);
}

/* ---- gamemap and loadgame: the save directory ---- */

static char save_path[MAX_OSPATH];

static void
gamemap_child(void *arg)
{
	char cmd[] = "gamemap t_299.pcx";

	(void)arg;
	Cmd_ExecuteString(cmd);
}

static void
loadgame_child(void *arg)
{
	char cmd[] = "load t299s";

	(void)arg;
	Cmd_ExecuteString(cmd);
	T_CHECK(!is_dir(va("%s/save/current", FS_Gamedir())));
}

/* a game directory of its own, with the file where "save" goes */
static void
save_held_by_a_file(void)
{
	FS_BuildGameSpecificSearchPath("t_299");
	Com_sprintf(save_path, sizeof(save_path), "%s/save", FS_Gamedir());
	Sys_Remove(save_path);
	make_file(save_path);
}

static void
save_released(void)
{
	Sys_Remove(save_path);
	FS_BuildGameSpecificSearchPath("");
}

TEST(mkdir_gamemap_save_held_by_a_file)
{
	char out[4096];
	int status;

	save_held_by_a_file();
	status = t_expect_exit(gamemap_child, NULL, out, sizeof(out));
	survived(status, out, "gamemap: cannot make");
	save_released();
}

TEST(mkdir_loadgame_save_held_by_a_file)
{
	char out[4096], ssv[32 + 128] = "";
	int status;
	FILE *f;

	/* a real save to load, with save/current a file: the copy cannot be made */
	FS_BuildGameSpecificSearchPath("t_299");
	Sys_Remove(va("%s/save", FS_Gamedir()));
	make_file(va("%s/save/t299s/server.ssv", FS_Gamedir()));
	/* its comment and map command, ended by NULs, and no cvars */
	strcpy(ssv + 32, "base1");
	f = fopen(va("%s/save/t299s/server.ssv", FS_Gamedir()), "wb");
	T_REQUIRE(f != NULL);
	fwrite(ssv, 1, sizeof(ssv), f);
	fclose(f);
	make_file(va("%s/save/current", FS_Gamedir()));

	status = t_expect_exit(loadgame_child, NULL, out, sizeof(out));
	survived(status, out, "The game was not loaded: save/current: File exists.");

	Sys_Remove(va("%s/save/current", FS_Gamedir()));
	Sys_Remove(va("%s/save/t299s/server.ssv", FS_Gamedir()));
	Sys_Remove(va("%s/save/t299s", FS_Gamedir()));
	Sys_Remove(va("%s/save", FS_Gamedir()));
	FS_BuildGameSpecificSearchPath("");
}

/* ---- condump and record ---- */

/* a client in a level, with two lines in its console */
static void
clientcmd_start(void)
{
	char text[] = "t301 one\nt301 two\n";

	stub_client_connect();
	stub_client_cmds();
	cls.state = ca_active;
	cl.servercount = 301;
	cl.playernum = 2;
	cl_numentities = 0;
	Q_strlcpy(cl.gamedir, "t301", sizeof(cl.gamedir));
	Con_Print(text);
}

/* runs the command there */
static void
clientcmd_child(void *arg)
{
	char stop[] = "stop";

	clientcmd_start();
	Cmd_ExecuteString(arg);
	Cmd_ExecuteString(stop);
}

/* Runs the command, which writes dir/file in the game directory: first with
   a regular file called dir, then with nothing there. The second run
   leaves a file that starts with want. */
static void
clientcmd_case(char *cmd, const char *dir, const char *file, const void *want, size_t len)
{
	char path[MAX_OSPATH], name[MAX_OSPATH];
	char out[4096];
	char got[64] = "";
	FILE *f;
	int status;

	FS_BuildGameSpecificSearchPath("t_301");
	Com_sprintf(path, sizeof(path), "%s/%s", FS_Gamedir(), dir);
	Com_sprintf(name, sizeof(name), "%s/%s", path, file);
	Sys_Remove(name);
	Sys_Remove(path);

	make_file(path);
	status = t_expect_exit(clientcmd_child, cmd, out, sizeof(out));
	survived(status, out, "ERROR: couldn't make the directory.");
	survived(status, out, "Not recording a demo.");

	/* the file in the way is as it was, so there is nothing below it */
	f = fopen(path, "rb");
	T_REQUIRE(f != NULL);
	T_EQ_INT(fread(got, 1, sizeof(got), f), 1);
	T_EQ_INT(got[0], 'x');
	fclose(f);
	Sys_Remove(path);

	status = t_expect_exit(clientcmd_child, cmd, out, sizeof(out));
	survived(status, out, name);
	T_CHECK(strstr(out, "ERROR") == NULL);

	f = fopen(name, "rb");
	T_REQUIRE(f != NULL);
	T_CHECK(fread(got, 1, sizeof(got), f) >= len);
	T_EQ_MEM(got, want, len);
	fclose(f);

	Sys_Remove(name);
	Sys_Remove(path);
	FS_BuildGameSpecificSearchPath("");
}

TEST(mkdir_condump_directory_held_by_a_file)
{
	char cmd[] = "condump t301/dump";
	static const char want[] = "t301 one\nt301 two\n";

	clientcmd_case(cmd, "t301", "dump.txt", want, sizeof(want) - 1);
}

TEST(mkdir_record_directory_held_by_a_file)
{
	char cmd[] = "record t301";
	/* the length of the one block, then the serverdata: the protocol,
	   0x10000 + 301, an attract loop, the game directory, the player, no
	   level name; then the precache command */
	static const byte want[] = {
		29, 0, 0, 0,
		svc_serverdata, PROTOCOL_VERSION, 0, 0, 0, 0x2d, 1, 1, 0, 1,
		't', '3', '0', '1', 0, 2, 0, 0,
		svc_stufftext, 'p', 'r', 'e', 'c', 'a', 'c', 'h', 'e', '\n', 0
	};

	clientcmd_case(cmd, "demos", "t301.dm2", want, sizeof(want));
}

/* ---- a new directory with a '.' in its name (FIX264) ---- */

/* The write directory's own name has a '.', which the rule passes over. */
#define DOT_GAME "t_264.mod"

typedef struct
{
	const char *cmd;
	int server; /* run it as a server's text, not from the console: 1 for
	               one on another computer, 2 for the game here (FIX455) */
} dot_run_t;

static void
dot_writelevel(const char *filename)
{
	make_file(filename);
}

static void
dot_writegame(const char *filename, qboolean autosave)
{
	(void)autosave;
	make_file(filename);
}

#define DOT_LOADED "dotdir: the load ends the running game"

/* A load ends the running game when it has copied and read the save, and
   then starts the save's, for which there is no library here: far enough. */
static void
dot_shutdown(void)
{
	printf(DOT_LOADED "\n");
	fflush(stdout);
	exit(0);
}

/* runs the command in a level, one of a local game, which save asks for */
static void
dot_child(void *arg)
{
	static game_export_t fake;
	const dot_run_t *run = arg;
	char stop[] = "stop";

	clientcmd_start();
	RTPreset_Init();
	fake.WriteGame = dot_writegame;
	fake.WriteLevel = dot_writelevel;
	fake.Shutdown = dot_shutdown;
	ge = &fake;
	svs.clients = NULL;
	svs.initialized = true;
	maxclients = Cvar_FullSet("maxclients", "4", 0);
	Cvar_FullSet("deathmatch", "0", 0);
	Q_strlcpy(sv.name, "t264", sizeof(sv.name));
	/* what `map` leaves: a save without a level's name is damaged (FIX434) */
	Q_strlcpy(svs.mapcmd, "t264", sizeof(svs.mapcmd));
	sv.state = ss_game;

	if (run->server == 2)
	{
		Cbuf_AddGameText(va("%s\n", run->cmd));
	}
	else if (run->server)
	{
		Cbuf_AddServerText(va("%s\n", run->cmd));
	}
	else
	{
		Cbuf_AddText(va("%s\n", run->cmd));
	}

	Cbuf_Execute();
	Cmd_ExecuteString(stop);
}

/* removes a path below the write directory, what else is in its directory,
   and its directories */
static void
dot_clear(const char *rel)
{
	char path[MAX_OSPATH];
	size_t base = strlen(FS_Gamedir());

	Com_sprintf(path, sizeof(path), "%s/%s", FS_Gamedir(), rel);
	*strrchr(path, '/') = '\0';
	T_REQUIRE(strlen(path) > base);
	Sys_RemoveDir(path);

	while (strlen(path) > base)
	{
		remove(path);
		*strrchr(path, '/') = '\0';
	}
}

/* Runs cmd from the console and, but for condump, which is the player's alone
   (FIX511), as a server's text. It writes file (all
   names are below the write directory), in the directory refused, whose
   name has a '.'. While that is not there: a message that names it, and
   nothing is made, not even top, the first directory of the name. Once it
   is there: as ever. */
static void
dot_case(const char *cmd, const char *top, const char *refused, const char *file)
{
	dot_run_t run = {cmd, 0};
	char out[4096];
	int status;

	FS_BuildGameSpecificSearchPath(DOT_GAME);

	for ( ; run.server < (strncmp(cmd, "condump", 7) ? 2 : 1); run.server++)
	{
		dot_clear(file);
		status = t_expect_exit(dot_child, &run, out, sizeof(out));
		survived(status, out, va("there is no directory %s/%s, ", FS_Gamedir(), refused));
		T_CHECK(!is_dir(va("%s/%s", FS_Gamedir(), top)));

		FS_CreatePath(va("%s/%s", FS_Gamedir(), file));
		T_REQUIRE(is_dir(va("%s/%s", FS_Gamedir(), refused)));
		status = t_expect_exit(dot_child, &run, out, sizeof(out));
		survived(status, out, NULL);
		T_CHECK(strstr(out, "there is no directory") == NULL);
		T_CHECK(is_file(va("%s/%s", FS_Gamedir(), file)));
		dot_clear(file);
	}

	FS_BuildGameSpecificSearchPath("");
}

/* runs cmd, which makes the directories of file and writes it as ever */
static void
dot_plain(const char *cmd, const char *file)
{
	dot_run_t run = {cmd, strncmp(cmd, "condump", 7) != 0};
	char out[4096];
	int status;

	FS_BuildGameSpecificSearchPath(DOT_GAME);
	dot_clear(file);
	status = t_expect_exit(dot_child, &run, out, sizeof(out));
	survived(status, out, NULL);
	T_CHECK(strstr(out, "there is no directory") == NULL);
	T_CHECK(is_file(va("%s/%s", FS_Gamedir(), file)));
	dot_clear(file);
	FS_BuildGameSpecificSearchPath("");
}

TEST(dotdir_condump)
{
	dot_case("condump t264/game.dylib/x", "t264", "t264/game.dylib",
		"t264/game.dylib/x.txt");
	dot_case("condump game.dylib/t264/x", "game.dylib", "game.dylib",
		"game.dylib/t264/x.txt");
	dot_plain("condump t264/a/x.y", "t264/a/x.y.txt");
}

TEST(dotdir_record)
{
	dot_case("record t264/a.b/x", "demos", "demos/t264/a.b",
		"demos/t264/a.b/x.dm2");
	dot_plain("record t264/x.y", "demos/t264/x.y.dm2");
}

/* what the commands do not ask: another path than one below the write
   directory, one that does not fit, a write directory that is gone */
TEST(dotdir_other_paths)
{
	static char path[MAX_OSPATH + 8];
	int len;

	FS_BuildGameSpecificSearchPath(DOT_GAME);
	T_EQ_INT(FS_CreatePathTryNamed(NULL, NULL), false);
	T_EQ_INT(FS_CreatePathTryNamed("t264/x", NULL), false);
	T_EQ_INT(FS_CreatePathTryNamed(FS_Gamedir(), NULL), false);
	snprintf(path, sizeof(path), "%s/a/x", FS_Gamedir());
	path[strlen(FS_Gamedir()) - 1] = '2';
	T_EQ_INT(FS_CreatePathTryNamed(path, NULL), false);
	T_EQ_INT(FS_CreatePathTryNamed(va("%s2/a/x", FS_Gamedir()), NULL), false);
	T_CHECK(!is_dir(va("%s2", FS_Gamedir())));
	Sys_Remove(va("%s2/a", FS_Gamedir()));
	Sys_Remove(va("%s2", FS_Gamedir()));

	len = snprintf(path, sizeof(path), "%s/t264/", FS_Gamedir());
	memset(path + len, 'n', MAX_OSPATH - len);
	T_EQ_INT(FS_CreatePathTryNamed(path, NULL), false);
	path[MAX_OSPATH - 1] = '\0';
	T_CHECK(!is_dir(va("%s/t264", FS_Gamedir())));

	/* the write directory has gone: made again, '.' or not, as ever */
	Sys_Remove(va("%s/scrnshot", FS_Gamedir()));
	Sys_Remove(FS_Gamedir());
	T_REQUIRE(!is_dir(FS_Gamedir()));
	T_EQ_INT(FS_CreatePathTryNamed(path, NULL), true);
	T_CHECK(is_dir(va("%s/t264", FS_Gamedir())));
	dot_clear("t264/x");
	FS_BuildGameSpecificSearchPath("");
}

/* No new slot has a '.' in its name (FIX1), so `save` makes no such directory
   either. One that an earlier version made loads. From the console and as the
   text of the game here: another server's may do neither (FIX455). */
TEST(dotdir_save)
{
	dot_run_t run = {NULL, 0};
	char out[4096], made[MAX_OSPATH];
	int status;

	FS_BuildGameSpecificSearchPath(DOT_GAME);
	Com_sprintf(made, sizeof(made), "%s/save/t264", FS_Gamedir());

	for ( ; run.server < 4; run.server += 2)
	{
		dot_clear("save/t264.d/server.ssv");
		/* what a map leaves */
		make_file(va("%s/save/current/t264.sav", FS_Gamedir()));

		run.cmd = "save t264.d";
		status = t_expect_exit(dot_child, &run, out, sizeof(out));
		survived(status, out, "Not saved: a save's name has only ");
		T_CHECK(strstr(out, "Saving game") == NULL);
		T_CHECK(!is_dir(va("%s/save/t264.d", FS_Gamedir())));

		run.cmd = "save t264";
		status = t_expect_exit(dot_child, &run, out, sizeof(out));
		survived(status, out, "Done.");
		T_REQUIRE(rename(made, va("%s.d", made)) == 0);

		dot_clear("save/current/server.ssv");
		run.cmd = "load t264.d";
		status = t_expect_exit(dot_child, &run, out, sizeof(out));
		survived(status, out, DOT_LOADED);
		T_CHECK(is_file(va("%s/save/current/server.ssv", FS_Gamedir())));
		T_CHECK(is_file(va("%s/save/current/t264.sav", FS_Gamedir())));
	}

	dot_clear("save/t264.d/server.ssv");
	dot_clear("save/current/server.ssv");
	FS_BuildGameSpecificSearchPath("");
}

/* The name of a preset takes neither a '/' nor a '.', so rt_preset save,
   the optimizer's saves and the menus' make no directory but presets/. No
   server's text may use rt_preset save (FIX455). */
TEST(dotdir_presets_take_no_directory)
{
	static const char *const names[] = {
		"game.dylib/x", "a/x", "a.b", "a\\b.c/x"
	};
	char cmd[64];
	dot_run_t run = {cmd, 0};
	char out[4096];
	size_t i;
	int status;

	FS_BuildGameSpecificSearchPath(DOT_GAME);
	Sys_Remove(va("%s/presets", FS_Gamedir()));
	T_REQUIRE(!is_dir(va("%s/presets", FS_Gamedir())));

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		snprintf(cmd, sizeof(cmd), "rt_preset save \"%s\"", names[i]);
		status = t_expect_exit(dot_child, &run, out, sizeof(out));
		survived(status, out, "rt_preset save: refused: ");

		/* what the menus and the optimizer call */
		T_EQ_INT(RTPreset_Save(names[i]), 0);
		T_EQ_INT(RTPreset_SaveSet(names[i], NULL, NULL, 0), 0);
		T_CHECK(!is_dir(va("%s/presets", FS_Gamedir())));
	}

	FS_BuildGameSpecificSearchPath("");
}

/* ---- the game directory after start-up (FIX266) ---- */

/* A regular file in the binary's directory, named as the suite's binary. With
   -portable that directory is the write root, and a game of this name is
   <bindir>/yq2test, which cannot be made. */
#define T_BINARY_NAME "yq2test"

/* A file in the write root of the suite */
#define T_FILE_NAME "t_266file"

static void
gamedir_child(void *arg)
{
	(void)arg;
	FS_BuildGameSpecificSearchPath(T_FILE_NAME);
	printf("gamedir: went on, writing to %s, gamedir cvar %s\n",
		FS_Gamedir(), Cvar_VariableString("gamedir"));
}

/* A server sets game to the name of a file in the write root: the
   switch is reported and the engine goes on. The game stays in force,
   and FS_Gamedir() is still <root>/<game>, where nothing can be written:
   each writer there reports its own failure. */
TEST(mkdir_gamedir_held_by_a_file_after_startup)
{
	char out[4096];
	char file[MAX_OSPATH];
	char want[MAX_OSPATH + 64];
	int status;

	t_write_file("data/" T_FILE_NAME, "x", 1);
	Com_sprintf(file, sizeof(file), "%s/data/%s", t_tmpdir(), T_FILE_NAME);

	status = t_expect_exit(gamedir_child, NULL, out, sizeof(out));
	survived(status, out, "Couldn't make the game directory ");
	Com_sprintf(want, sizeof(want), "writing to %s, gamedir cvar %s\n",
		file, T_FILE_NAME);

	if (!strstr(out, want))
	{
		t_fail(__FILE__, __LINE__, "child lacks \"%s\"; it said:\n%s", want, out);
	}

	T_CHECK(is_file(file));
	remove(file);
}

static void
startup_child(void *arg)
{
	(void)arg;
	T_CHECK(is_file(va("%s%s", Sys_GetBinaryDir(), T_BINARY_NAME)));
	FS_ShutdownFilesystem();
	Cvar_FullSet("game", T_BINARY_NAME, CVAR_LATCH | CVAR_SERVERINFO);
	FS_InitFilesystem();
	printf("startup: went on\n");
}

/* At start-up (+set game x) the same name still ends the engine. */
TEST(mkdir_gamedir_held_by_a_file_at_startup_fatal)
{
	char out[4096];
	int status;

	status = t_expect_exit(startup_child, NULL, out, sizeof(out));
	T_CHECK(status != 0);
	T_CHECK(strstr(out, "Couldn't create dir") != NULL);
	T_CHECK(strstr(out, "startup: went on") == NULL);
}

/* The engine's files of a fixed name in that root (the console history,
   a renderer library) with a directory in their place, as a game of that
   name would leave it: Q_fopen opens it for neither reading nor writing,
   Sys_IsFile (VID_HasRenderer) says no and dlopen fails with a message. */
TEST(mkdir_fixed_name_held_by_a_directory)
{
	char path[MAX_OSPATH];
	void *handle = NULL;

	t_write_file("f266/console_history.txt/x", "", 0);
	t_write_file("f266/ref_mylib.dylib/x", "", 0);

	Com_sprintf(path, sizeof(path), "%s/f266/console_history.txt", t_tmpdir());
	T_REQUIRE(is_dir(path));
	T_CHECK(Q_fopen(path, "r") == NULL);
	T_CHECK(Q_fopen(path, "w") == NULL);

	Com_sprintf(path, sizeof(path), "%s/f266/ref_mylib.dylib", t_tmpdir());
	T_REQUIRE(is_dir(path));
	T_CHECK(!Sys_IsFile(path));
	t_console_reset();
	T_CHECK(Sys_LoadLibrary(path, "GetRefAPI", &handle) == NULL);
	T_CHECK(handle == NULL);
	T_CONSOLE_HAS("Sys_LoadLibrary failed");
}
