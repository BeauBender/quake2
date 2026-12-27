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
 * The game data folder a player chose on macOS (TASK361): which folder a
 * start uses, when it may ask for one, what is remembered and what is
 * refused. The window itself is in src/client/vid/vid.c, which needs SDL
 * and is not linked here; a test answers in its place. Every case that
 * starts the filesystem runs in a child, with its own home directory.
 *
 * =======================================================================
 */

#include <sys/stat.h>
#include <unistd.h>

#include "test.h"

#define DD_MAX_ANSWERS 4

/* What the player answers, in order; NULL is Cancel, dd_error an error of
   the window. */
static const char *dd_answers[DD_MAX_ANSWERS];
static const char dd_error[] = "<error>";
static int dd_asked;
static char dd_text[1024];  /* the first text */
static char dd_later[1024]; /* and the last one */

/* Whether the player opened the app with a double click. */
static qboolean dd_finder;

static qboolean
dd_opened(void)
{
	return dd_finder;
}

static dataDirAnswer_t
dd_ask(const char *text, char *dir, size_t len)
{
	const char *answer = (dd_asked < DD_MAX_ANSWERS) ? dd_answers[dd_asked] : NULL;

	if (dd_asked == 0)
	{
		Q_strlcpy(dd_text, text, sizeof(dd_text));
	}

	/* nothing is cut */
	T_CHECK(strlen(text) < sizeof(dd_text) - 1);
	Q_strlcpy(dd_later, text, sizeof(dd_later));
	dd_asked++;

	if (!answer)
	{
		return DATADIR_DECLINED;
	}

	if (answer == dd_error)
	{
		return DATADIR_FAILED;
	}

	Q_strlcpy(dir, answer, len);
	return DATADIR_CHOSEN;
}

/* A pak with one file, pics/colormap.pcx unless name says otherwise. */
static void
dd_pak(const char *relpath, const char *name, const char *data)
{
	byte buf[12 + 64 + 64];
	int len = strlen(data);
	int i;

	memset(buf, 0, sizeof(buf));
	memcpy(buf, "PACK", 4);
	memcpy(buf + 12, data, len);
	Q_strlcpy((char *)buf + 12 + len, name, 56);

	for (i = 0; i < 4; i++)
	{
		buf[4 + i] = ((12 + len) >> (8 * i)) & 255;
		buf[8 + i] = (64 >> (8 * i)) & 255;
		buf[12 + len + 56 + i] = (12 >> (8 * i)) & 255;
		buf[12 + len + 60 + i] = (len >> (8 * i)) & 255;
	}

	t_write_file(relpath, buf, 12 + len + 64);
}

/* <tmp>/<rel>, in one of a few buffers. */
static const char *
dd_path(const char *rel)
{
	static char out[8][MAX_OSPATH];
	static int n;

	n = (n + 1) % 8;
	Com_sprintf(out[n], sizeof(out[n]), "%s/%s", t_tmpdir(), rel);
	return out[n];
}

static qboolean
dd_exists(const char *path)
{
	struct stat sb;

	return stat(path, &sb) == 0;
}

/* The bytes of the remembered file, "<none>" without one. */
static const char *
dd_remembered(void)
{
	static char out[MAX_OSPATH * 2];
	char path[MAX_OSPATH];
	size_t n;
	FILE *f;

	Com_sprintf(path, sizeof(path), "%s%s", Sys_GetHomeDir(), DATADIR_FILE);
	f = fopen(path, "rb");

	if (!f)
	{
		return "<none>";
	}

	n = fread(out, 1, sizeof(out) - 1, f);
	out[n] = '\0';
	fclose(f);
	return out;
}

static void
dd_put(const void *data, size_t len)
{
	char path[MAX_OSPATH];
	FILE *f;

	Com_sprintf(path, sizeof(path), "%s%s", Sys_GetHomeDir(), DATADIR_FILE);
	f = fopen(path, "wb");
	T_CHECK(f != NULL);

	if (f)
	{
		fwrite(data, 1, len, f);
		fclose(f);
	}
}

/* A home of its own, <tmp>/dd/<name>, and no data in it. */
static void
dd_home(const char *name)
{
	char rel[MAX_QPATH * 2];

	Com_sprintf(rel, sizeof(rel), "dd/%s/.keep", name);
	t_write_file(rel, "", 0);
	Com_sprintf(rel, sizeof(rel), "dd/%s", name);
	setenv("HOME", dd_path(rel), 1);
	unsetenv("XDG_DATA_HOME");
	sys_sandbox_home = false;
	is_portable = false;
	Sys_ForgetHomeDir();
	T_CHECK(Sys_GetHomeDir() != NULL);

	/* the client's value; the suite runs as a dedicated server */
	Cvar_FullSet("dedicated", "0", CVAR_NOSET);
}

/* A start in the working directory cwd: the filesystem as FS_InitFilesystem
   leaves it, with -datadir given, or without one for NULL. */
static void
dd_start_in(const char *cwd, const char *given)
{
	FS_ShutdownFilesystem();
	T_CHECK(chdir(cwd) == 0);
	Q_strlcpy(datadir, given ? given : "", sizeof(datadir));
	FS_InitFilesystem();
	dd_asked = 0;
	dd_text[0] = '\0';
	memset(dd_answers, 0, sizeof(dd_answers));
}

/* The same in a working directory with no data. */
static void
dd_start(const char *given)
{
	t_write_file("dd/empty/.keep", "", 0);
	dd_start_in(dd_path("dd/empty"), given);
}

static const char *
dd_load(const char *name)
{
	static char out[256];
	void *buf;
	int len = FS_LoadFile(name, &buf);

	if (len < 0)
	{
		return "<missing>";
	}

	Com_sprintf(out, sizeof(out), "%.*s", len, (char *)buf);
	FS_FreeFile(buf);
	return out;
}

static void
dd_run(void (*fn)(void *))
{
	char out[8192];
	int status = t_expect_exit(fn, NULL, out, sizeof(out));

	if (status != 0)
	{
		t_fail(__FILE__, __LINE__, "child: status %d; it said:\n%s", status, out);
	}
}

/* ------------------------------------------------------------------ */

#ifdef __APPLE__
static void
new_account_child(void *arg)
{
	(void)arg;
	t_write_file("dd/new_account/.keep", "", 0);
	setenv("HOME", dd_path("dd/new_account"), 1);
	unsetenv("XDG_DATA_HOME");
	is_portable = false;
	sys_sandbox_home = false;
	Sys_ForgetHomeDir();
	T_CHECK(Sys_IsDir(Sys_GetHomeDir()));
	T_CHECK(FS_WriteDataDir("/q2"));
	T_EQ_STR(dd_remembered(), "/q2\n");
}

/* A home with nothing in it, as a new account's: the engine makes its
   directory there, where it ended before it could say a word. */
TEST(datadir_new_account)
{
	dd_run(new_account_child);
}
#endif

static void
file_child(void *arg)
{
	static const struct
	{
		const char *what;
		const char *data;
		size_t len;
	} bad[] = {
		{ "empty", "", 0 },
		{ "only a newline", "\n", 1 },
		{ "relative", "quake2\n", 7 },
		{ "relative, dots", "../quake2\n", 10 },
		{ "a home sign", "~/quake2\n", 9 },
		{ "two lines", "/a\n/b\n", 6 },
		{ "a carriage return", "/a\r\n", 4 },
		{ "a tab", "/a\tb\n", 5 },
		{ "an escape", "/a\x1b[2J\n", 7 },
		{ "a delete", "/a\x7f\n", 4 },
		{ "a zero byte", "/a\0b\n", 5 },
	};
	static char big[MAX_OSPATH + 64];
	char dir[MAX_OSPATH], small[8];
	size_t i;

	(void)arg;
	dd_home("file");

	/* nothing remembered */
	T_CHECK(!FS_ReadDataDir(dir, sizeof(dir)));

	/* what is written comes back, spaces, UTF-8 and all */
	T_CHECK(FS_WriteDataDir("/Volumes/My Games/Quake \xc3\xa9"));
	T_EQ_STR(dd_remembered(), "/Volumes/My Games/Quake \xc3\xa9\n");
	T_CHECK(FS_ReadDataDir(dir, sizeof(dir)));
	T_EQ_STR(dir, "/Volumes/My Games/Quake \xc3\xa9");

	/* a second choice replaces the first, longer one */
	T_CHECK(FS_WriteDataDir("/q2"));
	T_EQ_STR(dd_remembered(), "/q2\n");

	/* an editor that leaves the last newline out */
	dd_put("/q2/x", 5);
	T_CHECK(FS_ReadDataDir(dir, sizeof(dir)));
	T_EQ_STR(dir, "/q2/x");

	for (i = 0; i < ARRLEN(bad); i++)
	{
		dd_put(bad[i].data, bad[i].len);

		if (FS_ReadDataDir(dir, sizeof(dir)))
		{
			t_fail(__FILE__, __LINE__, "%s was taken, as \"%s\"", bad[i].what, dir);
		}
	}

	/* a buffer it does not fit in: refused, never cut */
	dd_put("/q2/abcd\n", 9);
	T_CHECK(!FS_ReadDataDir(small, sizeof(small)));
	dd_put("/q2/abc\n", 8);
	T_CHECK(FS_ReadDataDir(small, sizeof(small)));
	T_EQ_STR(small, "/q2/abc");

	/* the longest one that fits, one byte more, and far more */
	memset(big, 'a', sizeof(big));
	big[0] = '/';
	dd_put(big, MAX_OSPATH - 1);
	T_CHECK(FS_ReadDataDir(dir, sizeof(dir)));
	T_EQ_INT(strlen(dir), MAX_OSPATH - 1);
	dd_put(big, MAX_OSPATH);
	T_CHECK(!FS_ReadDataDir(dir, sizeof(dir)));
	dd_put(big, sizeof(big));
	T_CHECK(!FS_ReadDataDir(dir, sizeof(dir)));

	/* what could not be read back is not written */
	dd_put("/q2\n", 4);
	T_CHECK(!FS_WriteDataDir("q2"));
	T_CHECK(!FS_WriteDataDir(""));
	T_CHECK(!FS_WriteDataDir("/a\nb"));
	T_EQ_STR(dd_remembered(), "/q2\n");
}

TEST(datadir_file)
{
	dd_run(file_child);
}

/* A directory in the file's place: nothing read, nothing written, no end. */
static void
file_held_child(void *arg)
{
	char path[MAX_OSPATH], dir[MAX_OSPATH];

	(void)arg;
	dd_home("held");
	Com_sprintf(path, sizeof(path), "%s%s", Sys_GetHomeDir(), DATADIR_FILE);
	T_CHECK(mkdir(path, 0755) == 0);
	T_CHECK(!FS_ReadDataDir(dir, sizeof(dir)));
	T_CHECK(!FS_WriteDataDir("/q2"));
}

TEST(datadir_file_held_by_a_directory)
{
	dd_run(file_held_child);
}

/* ------------------------------------------------------------------ */

static void
remembered_child(void *arg)
{
	char gamedir[MAX_OSPATH];

	(void)arg;
	dd_home("remembered");
	dd_pak("dd/chosen/baseq2/pak0.pak", "pics/colormap.pcx", "chosen");
	t_write_file("dd/chosen/baseq2/both.txt", "chosen", 6);
	t_write_file("dd/chosen/xatrix/mod.txt", "mod", 3);
	T_CHECK(FS_WriteDataDir(dd_path("dd/chosen")));

	dd_start(NULL);
	Q_strlcpy(gamedir, FS_Gamedir(), sizeof(gamedir));
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");

	/* found with no window */
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "chosen");

	/* the home directory still wins, and it is where the engine writes */
	t_write_file("dd/empty/baseq2/both.txt", "datadir", 7);
	T_EQ_STR(dd_load("both.txt"), "datadir");
	T_EQ_STR(FS_Gamedir(), gamedir);
	T_CHECK(strncmp(FS_Gamedir(), Sys_GetHomeDir(), strlen(Sys_GetHomeDir())) == 0);

	/* a mod in the chosen folder is found, and written to the home; back
	   in baseq2 the engine writes to the home again */
	FS_BuildGameSpecificSearchPath("xatrix");
	T_EQ_STR(dd_load("mod.txt"), "mod");
	T_CHECK(strncmp(FS_Gamedir(), Sys_GetHomeDir(), strlen(Sys_GetHomeDir())) == 0);
	FS_BuildGameSpecificSearchPath("");
	T_EQ_STR(FS_Gamedir(), gamedir);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "chosen");

	/* and nothing was made in the chosen folder */
	T_CHECK(!dd_exists(dd_path("dd/chosen/baseq2/scrnshot")));
	T_CHECK(!dd_exists(dd_path("dd/chosen/xatrix/scrnshot")));
	T_CHECK(!dd_exists(dd_path("dd/chosen/baseq2/config.cfg")));
}

TEST(datadir_remembered_folder_is_used_last)
{
	dd_run(remembered_child);
}

/* A start that finds its data does not touch the remembered folder, not
   even for a file that only that folder has. */
static void
found_child(void *arg)
{
	(void)arg;
	dd_home("found");
	dd_pak("dd/chosen/baseq2/pak0.pak", "pics/colormap.pcx", "chosen");
	t_write_file("dd/chosen/baseq2/only.txt", "chosen", 6);
	dd_pak("dd/own/baseq2/pak0.pak", "pics/colormap.pcx", "own");
	T_CHECK(FS_WriteDataDir(dd_path("dd/chosen")));

	dd_start_in(dd_path("dd/own"), NULL);
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "own");
	T_EQ_STR(dd_load("only.txt"), "<missing>");

	dd_start(dd_path("dd/own"));
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "own");
	T_EQ_STR(dd_load("only.txt"), "<missing>");
}

TEST(datadir_found_data_wins)
{
	dd_run(found_child);
}

/* The starts that use no remembered folder and open no window. */
static void
left_out_child(void *arg)
{
	static char *one[] = { "quake2" };
	static char *more[] = { "quake2", "+set", "vid_fullscreen", "0" };

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("left_out");
	dd_pak("dd/chosen/baseq2/pak0.pak", "pics/colormap.pcx", "chosen");
	T_CHECK(FS_WriteDataDir(dd_path("dd/chosen")));

	/* the client as a dedicated server */
	dd_start(NULL);
	Cvar_FullSet("dedicated", "1", CVAR_NOSET);
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");
	Cvar_FullSet("dedicated", "0", CVAR_NOSET);

	/* -portable */
	is_portable = true;
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");
	is_portable = false;

	/* any argument: the remembered folder is used, a window is not */
	T_CHECK(FS_WriteDataDir(dd_path("dd/gone")));
	COM_InitArgv(4, more);
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");

	/* and the same start with none may ask */
	COM_InitArgv(1, one);
	T_CHECK(FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");
}

TEST(datadir_starts_left_out)
{
	dd_run(left_out_child);
}

/*
 * The whole decision, as FS_InitFilesystem calls it. A data directory on
 * the command line wins over a good remembered folder, also when it has no
 * data, and no window opens.
 */
static void
given_child(void *arg)
{
	static char *one[] = { "quake2" };

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("given");
	dd_pak("dd/chosen/baseq2/pak0.pak", "pics/colormap.pcx", "chosen");
	t_write_file("dd/nodata/readme.txt", "x", 1);
	T_CHECK(FS_WriteDataDir(dd_path("dd/chosen")));
	dd_finder = true;

	/* -datadir */
	dd_start(dd_path("dd/nodata"));
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 0);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");

	/* neither: the remembered folder is used */
	dd_start(NULL);
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 0);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "chosen");

	/* +set basedir */
	Cvar_FullSet("basedir", dd_path("dd/nodata"), CVAR_NOSET);
	dd_start(NULL);
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 0);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");
}

TEST(datadir_command_line_wins)
{
	dd_run(given_child);
}

/* A start with no data and no arguments. Only a double click opens the
   window, and only Quit or Cancel in it ends the engine there: arg is the
   player's answer. */
static void
no_data_child(void *arg)
{
	static char *one[] = { "quake2" };

	COM_InitArgv(1, one);
	dd_home("no_data");
	t_write_file("dd/nodata/readme.txt", "x", 1);

	/* a terminal or a script */
	dd_finder = false;
	dd_start(NULL);
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 0);
	printf("no data: went on without a window\n");

	/* a folder that is refused, and then the answer */
	dd_finder = true;
	dd_start(NULL);
	dd_answers[0] = dd_path("dd/nodata");
	dd_answers[1] = arg;
	printf("no data: asks\n");
	fflush(stdout);
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 2);
	T_EQ_STR(dd_remembered(), "<none>");
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");
	printf("no data: went on\n");
}

TEST(datadir_quit_ends_the_start)
{
	char out[8192];
	int status = t_expect_exit(no_data_child, NULL, out, sizeof(out));

	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "no data: went on without a window\n") != NULL);
	T_CHECK(strstr(out, "no data: asks\n") != NULL);
	T_CHECK(strstr(out, "is not in '") != NULL);
	T_CHECK(strstr(out, "no data: went on\n") == NULL);
}

/* An alert or a chooser that fails is no Quit: the start goes on, to the
   error that it ends in without a window. */
TEST(datadir_failed_window_is_no_quit)
{
	char out[8192];
	int status = t_expect_exit(no_data_child, (void *)dd_error, out, sizeof(out));

	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "no data: asks\n") != NULL);
	T_CHECK(strstr(out, "no data: went on\n") != NULL);
}

/* Each of dirs, remembered or chosen, is not usable: no end of the engine,
   nothing of it on the search path, and the start may ask. */
static void
dd_refused(const char *const *dirs)
{
	int i;

	for (i = 0; dirs[i]; i++)
	{
		T_CHECK(FS_WriteDataDir(dd_path(dirs[i])));
		dd_start(NULL);

		if (!FS_FindGameData())
		{
			t_fail(__FILE__, __LINE__, "%s: the start may not ask", dirs[i]);
		}

		T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");
		T_EQ_STR(dd_load("half.txt"), "<missing>");
		T_EQ_STR(dd_load("other.txt"), "<missing>");

		/* chosen in the window it is refused just the same, and what was
		   remembered stays */
		T_CHECK(FS_WriteDataDir("/before"));
		dd_answers[0] = dd_path(dirs[i]);
		T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_DECLINED);
		T_EQ_INT(dd_asked, 2);
		T_EQ_STR(dd_load("half.txt"), "<missing>");
		T_EQ_STR(dd_remembered(), "/before\n");
	}
}

static void
unusable_child(void *arg)
{
	static char *one[] = { "quake2" };
	static const char *dirs[] = {
		"dd/gone", "dd/nopak", "dd/pakdir", "dd/notdir", "dd/unreadable",
		"dd/notapak", "dd/shortpak", "dd/emptypak", "dd/otherpak", NULL
	};

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("unusable");

	/* loose files, and a pak1, but no pak0 */
	t_write_file("dd/nopak/baseq2/pics/colormap.pcx", "loose", 5);
	dd_pak("dd/nopak/baseq2/pak1.pak", "pics/colormap.pcx", "pak1");
	t_write_file("dd/pakdir/baseq2/pak0.pak/x", "", 0);
	t_write_file("dd/notdir", "x", 1);
	dd_pak("dd/unreadable/baseq2/pak0.pak", "pics/colormap.pcx", "unreadable");
	T_CHECK(chmod(dd_path("dd/unreadable/baseq2/pak0.pak"), 0) == 0);
	t_write_file("dd/notapak/baseq2/pak0.pak", "this is no pack file", 20);
	t_write_file("dd/shortpak/baseq2/pak0.pak", "PACK", 4);
	t_write_file("dd/emptypak/baseq2/pak0.pak", "PACK\0\0\0\0\0\0\0\0", 12);
	/* a good pak that is not the game's */
	dd_pak("dd/otherpak/baseq2/pak0.pak", "other.txt", "other");
	t_write_file("dd/notapak/baseq2/half.txt", "half", 4);
	t_write_file("dd/otherpak/baseq2/half.txt", "half", 4);

	dd_refused(dirs);
	chmod(dd_path("dd/unreadable/baseq2/pak0.pak"), 0644);
}

TEST(datadir_unusable_folder)
{
	dd_run(unusable_child);
}

/* The game's data is in the folder, and its pak0.pak is no pack file. */
static void
broken_pak0_child(void *arg)
{
	static char *one[] = { "quake2" };
	static const char *dirs[] = {
		"dd/junk_loose", "dd/short_loose", "dd/empty_loose", "dd/baddir_loose",
		"dd/junk_pak1", NULL
	};
	int i;

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("broken_pak0");
	t_write_file("dd/junk_loose/baseq2/pak0.pak", "this is no pack file", 20);
	t_write_file("dd/short_loose/baseq2/pak0.pak", "PACK", 4);
	t_write_file("dd/empty_loose/baseq2/pak0.pak", "PACK\0\0\0\0\0\0\0\0", 12);
	/* a directory of one file, past the end */
	t_write_file("dd/baddir_loose/baseq2/pak0.pak", "PACK\0\1\0\0\100\0\0\0", 12);

	for (i = 0; i < 4; i++)
	{
		t_write_file(va("%s/baseq2/pics/colormap.pcx", dirs[i]), "loose", 5);
	}

	t_write_file("dd/junk_pak1/baseq2/pak0.pak", "this is no pack file", 20);
	dd_pak("dd/junk_pak1/baseq2/pak1.pak", "pics/colormap.pcx", "pak1");
	dd_refused(dirs);
}

TEST(datadir_broken_pak0_beside_the_data)
{
	dd_run(broken_pak0_child);
}

/* A start that finds loose files and no pak at all has its data, wherever
   the files are: nothing is asked and the remembered folder is not used. */
static void
loose_child(void *arg)
{
	static char *one[] = { "quake2" };

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("loose");
	dd_pak("dd/chosen/baseq2/pak0.pak", "pics/colormap.pcx", "chosen");
	t_write_file("dd/chosen/baseq2/only.txt", "chosen", 6);
	t_write_file("dd/loose_data/baseq2/pics/colormap.pcx", "loose", 5);
	T_CHECK(FS_WriteDataDir(dd_path("dd/chosen")));
	dd_finder = true;

	/* the working directory */
	dd_start_in(dd_path("dd/loose_data"), NULL);
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 0);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "loose");
	T_EQ_STR(dd_load("only.txt"), "<missing>");

	/* -datadir */
	dd_start(dd_path("dd/loose_data"));
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 0);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "loose");
	T_EQ_STR(dd_load("only.txt"), "<missing>");

	/* the home directory */
	dd_start(NULL);
	T_CHECK(mkdir(va("%s/pics", FS_Gamedir()), 0755) == 0);
	T_CHECK(rename(dd_path("dd/loose_data/baseq2/pics/colormap.pcx"),
		va("%s/pics/colormap.pcx", FS_Gamedir())) == 0);
	FS_ChooseGameData(dd_opened, dd_ask);
	T_EQ_INT(dd_asked, 0);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "loose");
	T_EQ_STR(dd_load("only.txt"), "<missing>");
}

TEST(datadir_loose_files_need_no_pak)
{
	dd_run(loose_child);
}

/* A good pak0 beside a broken pak: the broken one is left out. At any other
   place a broken pak ends the engine, as before (fs_malformed_paks). */
static void
broken_neighbour_child(void *arg)
{
	(void)arg;
	dd_home("neighbour");
	dd_pak("dd/neighbour_data/baseq2/pak0.pak", "pics/colormap.pcx", "good");
	t_write_file("dd/neighbour_data/baseq2/pak1.pak", "junk", 4);
	T_CHECK(FS_WriteDataDir(dd_path("dd/neighbour_data")));
	dd_start(NULL);
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "good");
	printf("neighbour: went on\n");
	fflush(stdout);

	/* the same folder as -datadir */
	dd_start(dd_path("dd/neighbour_data"));
	printf("neighbour: not fatal\n");
}

TEST(datadir_broken_pak_beside_pak0)
{
	char out[8192];
	int status = t_expect_exit(broken_neighbour_child, NULL, out, sizeof(out));

	T_CHECK(status != 0);
	T_CHECK(strstr(out, "pak1.pak': it is too short.\n") != NULL);
	T_CHECK(strstr(out, "neighbour: went on") != NULL);
	T_CHECK(strstr(out, "neighbour: not fatal") == NULL);
}

/* ------------------------------------------------------------------ */

static void
ask_child(void *arg)
{
	char want[MAX_OSPATH + 8];

	(void)arg;
	dd_home("ask");
	dd_pak("dd/chosen/baseq2/pak0.pak", "pics/colormap.pcx", "chosen");
	t_write_file("dd/nodata/readme.txt", "x", 1);

	/* Cancel at once: nothing remembered */
	dd_start(NULL);
	T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_DECLINED);
	T_EQ_INT(dd_asked, 1);
	T_CHECK(strstr(dd_text, "pak0.pak") != NULL);
	T_CHECK(strstr(dd_text, "baseq2") != NULL);
	T_CHECK(strstr(dd_text, "iPhone") == NULL);
	T_CHECK(strstr(dd_text, " Choose a folder that holds only Quake II") != NULL);
	T_CHECK(!strncmp(dd_text, DISPLAYNAME " needs the game data", strlen(DISPLAYNAME " needs the game data")));
	T_EQ_STR(dd_remembered(), "<none>");

	/* a folder without data, the baseq2 folder itself, a relative name and
	   then Cancel: asked again with the same text (dd_ask compares it) */
	dd_start(NULL);
	dd_answers[0] = dd_path("dd/nodata");
	dd_answers[1] = dd_path("dd/chosen/baseq2");
	dd_answers[2] = "";
	T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_DECLINED);
	T_EQ_INT(dd_asked, 4);
	T_EQ_STR(dd_remembered(), "<none>");
	T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");

	/* refused once, then a good one: used now and by the next start */
	dd_start(NULL);
	dd_answers[0] = dd_path("dd/nodata");
	dd_answers[1] = dd_path("dd/chosen");
	T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_CHOSEN);
	T_EQ_INT(dd_asked, 2);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "chosen");
	Com_sprintf(want, sizeof(want), "%s\n", dd_path("dd/chosen"));
	T_EQ_STR(dd_remembered(), want);

	dd_start(NULL);
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "chosen");
	T_CHECK(!dd_exists(dd_path("dd/chosen/baseq2/scrnshot")));

	/* a link to the folder, and a good pak0 with the data loose beside it */
	dd_pak("dd/both/baseq2/pak0.pak", "other.txt", "other");
	t_write_file("dd/both/baseq2/pics/colormap.pcx", "both", 4);
	T_CHECK(symlink(dd_path("dd/both"), dd_path("dd/link")) == 0);
	T_CHECK(unlink(va("%s%s", Sys_GetHomeDir(), DATADIR_FILE)) == 0);
	dd_start(NULL);
	dd_answers[0] = dd_path("dd/link");
	T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_CHOSEN);
	T_EQ_INT(dd_asked, 1);
	T_EQ_STR(dd_load("pics/colormap.pcx"), "both");
}

TEST(datadir_ask)
{
	dd_run(ask_child);
}

/* A folder that cannot be used: the window says what is wrong with it and
   asks again, and the right one is taken after it (TASK394). */
static void
wrong_child(void *arg)
{
	static char *one[] = { "quake2" };
	static char longest[MAX_OSPATH], dir[MAX_OSPATH], right[MAX_OSPATH];
	/* dir without a slash in front: under the test's directory */
	const struct { const char *dir, *says, *not; } cases[] = {
		{ "dd/wrong", "The game data is not in this folder:\n", "one step up" },
		{ "dd/right/baseq2", "Choose the folder that it is in, one step up", "has no file" },
		{ "dd/broken", "The file baseq2/pak0.pak in this folder is damaged", "has no file" },
		{ "", "The path of that folder cannot be used", "this folder" },	/* VID_DataDirChosen's for one too long */
		{ "/a\nb", "The path of that folder cannot be used", "/a" },
		{ longest, "The game data is not in this folder:\n", "one step up" },
	};
	int i;

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("wrong");
	t_write_file("dd/wrong/readme.txt", "x", 1);
	t_write_file("dd/broken/baseq2/pak0.pak", "this is no pack file", 20);
	dd_pak("dd/right/baseq2/pak0.pak", "pics/colormap.pcx", "right");
	memset(longest, 'x', sizeof(longest) - 1);
	longest[0] = '/';

	for (i = 0; i < ARRLEN(cases); i++)
	{
		unlink(va("%s%s", Sys_GetHomeDir(), DATADIR_FILE));
		dd_start(NULL);
		Q_strlcpy(dir, (cases[i].dir[0] == 'd') ? dd_path(cases[i].dir) : cases[i].dir, sizeof(dir));
		Q_strlcpy(right, dd_path("dd/right"), sizeof(right));
		dd_answers[0] = dir;
		dd_answers[1] = right;
		T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_CHOSEN);
		T_EQ_INT(dd_asked, 2);

		if (!strstr(dd_later, cases[i].says) || strstr(dd_later, cases[i].not) ||
			(dir[0] && !strchr(dir, '\n') && !strstr(dd_later, dir) && !strstr(dd_later, "\n...xxx")) ||
			!strstr(dd_later, "Choose a folder that holds only Quake II"))
		{
			t_fail(__FILE__, __LINE__, "case %d says: %s", i, dd_later);
		}

		T_EQ_STR(dd_load("pics/colormap.pcx"), "right");
	}
}

TEST(datadir_wrong_folder_says_why)
{
	dd_run(wrong_child);
}

/* Of a long path the window shows the end, from a whole letter on: the system
   ends a program that shows half of one. */
static void
cut_child(void *arg)
{
	static char *one[] = { "quake2" };
	static const char letter[] = "\xf0\x9f\x90\xb8";	/* four bytes: the cut falls on each of them once */
	char dir[MAX_OSPATH];

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("cut");

	for (int after = 0; after < 4; after++)
	{
		const char *shown;

		Q_strlcpy(dir, "/", sizeof(dir));

		for (int i = 0; i < 100; i++)
		{
			Q_strlcat(dir, letter, sizeof(dir));
		}

		Q_strlcat(dir, &"xxx"[3 - after], sizeof(dir));

		dd_start(NULL);
		dd_answers[0] = dir;
		T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_DECLINED);
		shown = strstr(dd_later, "\n...");
		T_CHECK(shown != NULL && !strncmp(shown + 4, letter, 4));
	}
}

TEST(datadir_long_path_is_cut_at_a_letter)
{
	dd_run(cut_child);
}

/* The 2023 edition, known by the files in its folder, is refused: chosen now,
   or remembered from before. The folder it lies in is not (FIX542). */
static void
edition_child(void *arg)
{
	static char *one[] = { "quake2" };
	static const char *const signs[] = { "Q2Game.kpf", "baseq2/game_x64.dll" };
	char dir[MAX_OSPATH], classic[MAX_OSPATH], line[MAX_OSPATH + 2];

	(void)arg;
	COM_InitArgv(1, one);
	dd_home("edition");
	dd_pak("dd/steam/baseq2/pak0.pak", "pics/colormap.pcx", "classic");
	t_write_file("dd/steam/baseq2/gamex86.dll", "", 0);
	Q_strlcpy(classic, dd_path("dd/steam"), sizeof(classic));

	for (int i = 0; i < ARRLEN(signs); i++)
	{
		/* the second has another name than Steam's */
		const char *rel = i ? "dd/renamed" : "dd/steam/rerelease";

		dd_pak(va("%s/baseq2/pak0.pak", rel), "pics/colormap.pcx", "2023");
		t_write_file(va("%s/%s", rel, signs[i]), "", 0);
		Q_strlcpy(dir, dd_path(rel), sizeof(dir));

		/* chosen, or its folder baseq2: refused with the reason, and then the classic one */
		for (int inner = 0; inner < 2; inner++)
		{
			char chosen[MAX_OSPATH + 8];

			Com_sprintf(chosen, sizeof(chosen), "%s%s", dir, inner ? "/baseq2" : "");
			unlink(va("%s%s", Sys_GetHomeDir(), DATADIR_FILE));
			dd_start(NULL);
			dd_answers[0] = chosen;
			dd_answers[1] = classic;
			T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_CHOSEN);
			T_EQ_INT(dd_asked, 2);
			T_CHECK(strstr(dd_text, "2023") == NULL);
			T_CHECK(strstr(dd_later, "2023 edition") != NULL);
			T_CHECK(strstr(dd_later, chosen) != NULL);
			T_CHECK(strstr(dd_later, "Choose the folder of the original game") != NULL);
			T_CHECK(strstr(dd_later, "Choose a folder that holds only Quake II") != NULL);
			T_EQ_STR(dd_load("pics/colormap.pcx"), "classic");
		}

		/* remembered: asked for again, with the reason at once */
		Com_sprintf(line, sizeof(line), "%s\n", dir);
		dd_put(line, strlen(line));
		dd_start(NULL);
		T_CHECK(FS_FindGameData());
		T_EQ_STR(dd_load("pics/colormap.pcx"), "<missing>");
		dd_answers[0] = classic;
		T_EQ_INT(FS_AskGameData(dd_ask), DATADIR_CHOSEN);
		T_EQ_INT(dd_asked, 1);
		T_CHECK(strstr(dd_text, "2023 edition") != NULL);
		T_EQ_STR(dd_remembered(), va("%s\n", classic));
	}

	/* the classic folder remembered, also with a newer library in it */
	t_write_file("dd/steam/baseq2/game_x64.dll", "", 0);
	dd_start(NULL);
	T_CHECK(!FS_FindGameData());
	T_EQ_STR(dd_load("pics/colormap.pcx"), "classic");
}

/* A folder on the command line is used, whichever it is. */
static void
edition_typed_child(void *arg)
{
	dd_home("edition");
	dd_start(dd_path(arg));
	T_CHECK(!FS_FindGameData());
	T_CHECK(strcmp(dd_load("pics/colormap.pcx"), "<missing>") != 0);
}

TEST(datadir_2023_edition_is_refused)
{
	static char *typed[] = { "dd/steam/rerelease", "dd/renamed", "dd/steam" };

	dd_run(edition_child);

	/* and the console says it of the 2023 edition only */
	for (int i = 0; i < ARRLEN(typed); i++)
	{
		char out[8192];

		T_EQ_INT(t_expect_exit(edition_typed_child, typed[i], out, sizeof(out)), 0);
		T_EQ_INT(strstr(out, "The 2023 edition of Quake II is in") != NULL, i < 2);
	}
}

/* ------------------------------------------------------------------ */

/* A start with arguments and no window: from[0] is -datadir, from[1] a mod. */
static void
require_child(void *arg)
{
	const char **from = arg;

	dd_home("require");
	dd_start(from[0] ? dd_path(from[0]) : NULL);

	if (from[1])
	{
		FS_BuildGameSpecificSearchPath(from[1]);
	}

	FS_RequireGameData();
}

/* FIX543: without the data the error says what is missing; a mod with its
   own colormap and loose files start with no pak0.pak. */
TEST(datadir_missing_data_is_named)
{
	static const char *none[] = { NULL, NULL }, *empty[] = { "dd/hollow", NULL },
		*loose[] = { "dd/loose", NULL }, *mod[] = { "dd/hollow", "total" };
	const char **bad[] = { none, empty }, **good[] = { loose, mod };
	char out[8192];

	t_write_file("dd/hollow/baseq2/.keep", "", 0);
	t_write_file("dd/hollow/total/pics/colormap.pcx", "mod", 3);
	t_write_file("dd/loose/baseq2/pics/colormap.pcx", "loose", 5);

	for (int i = 0; i < ARRLEN(bad); i++)
	{
		T_EQ_INT(t_expect_exit(require_child, bad[i], out, sizeof(out)), 1);
		T_CHECK(strstr(out, "the file pak0.pak in a folder named baseq2") != NULL);
		T_CHECK(strstr(out, "-datadir /path") != NULL);
		T_CHECK(strstr(out, i ? "/dd/hollow\n" : "/dd/empty\n") != NULL);
	}

	for (int i = 0; i < ARRLEN(good); i++)
	{
		T_EQ_INT(t_expect_exit(require_child, good[i], out, sizeof(out)), 0);
	}

	/* a list too long is cut at a whole letter; one byte more in the name
	   puts the cut inside a letter in one of the two */
	for (int i = 0; i < 2; i++)
	{
		char dir[900];
		const char *from[] = { dir, NULL };

		Q_strlcpy(dir, i ? "dd/long" : "dd/longe", sizeof(dir));

		for (int j = 0; j < 400; j++)
		{
			Q_strlcat(dir, (j % 100) ? "\xc3\xa9" : "/\xc3\xa9", sizeof(dir));
		}

		t_write_file(va("%s/baseq2/.keep", dir), "", 0);
		T_EQ_INT(t_expect_exit(require_child, from, out, sizeof(out)), 1);
		T_CHECK(strstr(out, "...\n") != NULL && strstr(out, "\xc3...") == NULL);
	}
}

/* ------------------------------------------------------------------ */

/*
 * A server's lines, run as the client runs them. The worst start for the
 * file: the search path holds the directory the home directory is in, so
 * that the home directory can be a "game directory" of it.
 */
static void
server_child(void *arg)
{
	char home[MAX_OSPATH], parent[MAX_OSPATH], line[MAX_OSPATH];
	const char *names[] = {
		DATADIR_FILE, "DATADIR.PATH", "./" DATADIR_FILE, "/" DATADIR_FILE, NULL
	};
	char *slash;
	int i;

	(void)arg;
	dd_home("server");
	Q_strlcpy(home, Sys_GetHomeDir(), sizeof(home));
	home[strlen(home) - 1] = '\0';
	Q_strlcpy(parent, home, sizeof(parent));
	slash = strrchr(parent, '/');
	*slash = '\0'; /* slash + 1 is the home directory's name */

	/* a game directory cannot take the file's name before it is there */
	dd_start(parent);
	Com_sprintf(line, sizeof(line), "set game %s\n", DATADIR_FILE);
	Cbuf_AddServerText(line);
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("game"), "");
	T_EQ_STR(dd_remembered(), "<none>");

	dd_put("echo leaked\n", 12);
	T_EQ_STR(dd_remembered(), "echo leaked\n");

	/* the home directory as the game directory: its other files are found */
	Com_sprintf(line, sizeof(line), "%s/other.cfg", home);
	{
		FILE *f = fopen(line, "wb");

		T_CHECK(f != NULL);

		if (f)
		{
			fputs("echo other\n", f);
			fclose(f);
		}
	}

	Com_sprintf(line, sizeof(line), "set game %s\n", slash + 1);
	Cbuf_AddServerText(line);
	Cbuf_Execute();
	T_EQ_STR(dd_load("other.cfg"), "echo other\n");

	for (i = 0; names[i]; i++)
	{
		if (strcmp(dd_load(names[i]), "<missing>") != 0)
		{
			t_fail(__FILE__, __LINE__, "%s was read", names[i]);
		}

		Com_sprintf(line, sizeof(line), "exec %s\n", names[i]);
		Cbuf_AddServerText(line);
		Cbuf_Execute();
	}

	/* one directory further up, as "/" is for an app that was opened with
	   a double click: game "Users", exec "<name>/<home directory>/datadir.path".
	   Here that name is "Application Support", so it needs quotes. */
	Q_strlcpy(home, slash + 1, sizeof(home));
	slash = strrchr(parent, '/');
	*slash = '\0';
	FS_BuildGameSpecificSearchPath("");
	dd_start(parent);
	Com_sprintf(line, sizeof(line), "set game \"%s\"\n", slash + 1);
	Cbuf_AddServerText(line);
	Cbuf_Execute();
	Com_sprintf(line, sizeof(line), "%s/other.cfg", home);
	T_EQ_STR(dd_load(line), "echo other\n");
	Com_sprintf(line, sizeof(line), "%s/%s", home, DATADIR_FILE);
	T_EQ_STR(dd_load(line), "<missing>");

	T_EQ_STR(dd_remembered(), "echo leaked\n");
}

TEST(datadir_server_cannot_reach_the_file)
{
	char out[8192];
	int status = t_expect_exit(server_child, NULL, out, sizeof(out));

	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "leaked") == NULL);
	/* exec refuses it by its name's ending (FIX456); dd_load shows that no name leads to the file */
	T_CHECK(strstr(out, "exec: a server may only run a file whose name ends in .cfg.\n") != NULL);
	T_CHECK(!FS_GameDirValid(DATADIR_FILE));
	T_CHECK(!FS_GameDirValid("DataDir.Path"));
	T_CHECK(FS_GameDirValid("datadir"));
}
