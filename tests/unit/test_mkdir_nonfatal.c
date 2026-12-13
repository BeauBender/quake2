/*
 * Copyright (C) 2026 Yamagi Quake II contributors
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
 * condump and record (cl_console.c, cl_main.c) are not linked into the
 * suite; tests/check-create-path-callers.sh holds them to FS_CreatePathTry.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/vidrules.h"

void CL_ParseDownload(void);
void CL_DownloadFileName(char *dest, int destlen, char *fn);

static byte netbuf[MAX_MSGLEN];
static byte svbuf[64];

static void
reset_client(void)
{
	memset(&cls, 0, sizeof(cls));
	SZ_Init(&cls.netchan.message, netbuf, sizeof(netbuf));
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
	survived(status, out, "Failed to open");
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
	char out[4096];
	int status;

	/* a real save to load, with save/current a file: the copy cannot be made */
	FS_BuildGameSpecificSearchPath("t_299");
	Sys_Remove(va("%s/save", FS_Gamedir()));
	make_file(va("%s/save/t299s/server.ssv", FS_Gamedir()));
	make_file(va("%s/save/current", FS_Gamedir()));

	status = t_expect_exit(loadgame_child, NULL, out, sizeof(out));
	survived(status, out, "Couldn't make the savegame");

	Sys_Remove(va("%s/save/current", FS_Gamedir()));
	Sys_Remove(va("%s/save/t299s/server.ssv", FS_Gamedir()));
	Sys_Remove(va("%s/save/t299s", FS_Gamedir()));
	Sys_Remove(va("%s/save", FS_Gamedir()));
	FS_BuildGameSpecificSearchPath("");
}
