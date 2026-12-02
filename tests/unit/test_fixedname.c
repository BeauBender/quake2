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
 * FIX266: the game cvar makes <root>/<game>/ where the root also holds
 * files the engine opens by a fixed name (the console history, the
 * gamepad mappings). Their callers ask FS_NotRegularFile first, which
 * reports and refuses anything that is there but is not a regular file;
 * the callers (cl_keyboard.c, input/sdl3.c) are not in the suite, so the
 * helper is tested here. And a game directory that cannot be made after start-up
 * is a message, not the end of the engine; at start-up it still is.
 *
 * =======================================================================
 */

#include <sys/stat.h>
#include <unistd.h>

#include "test.h"

/* The suite's binary, a regular file in the binary's directory: with
   -portable (the suite's setting) a game of that name is
   <bindir>/yq2test, which cannot be made. */
#define T_BINARY_NAME "yq2test"

static const char *
fx_path(const char *rel)
{
	static char path[MAX_OSPATH];

	snprintf(path, sizeof(path), "%s/%s", t_tmpdir(), rel);
	return path;
}

static qboolean
fx_is_dir(const char *rel)
{
	struct stat st;

	return (stat(fx_path(rel), &st) == 0) && S_ISDIR(st.st_mode);
}

/* A directory named like the file: reported, and left as it is. */
TEST(fixed_file_directory_skipped)
{
	t_write_file("fixdir/history.txt/.keep", "", 0);

	t_console_reset();
	T_CHECK(FS_NotRegularFile("t_fix", fx_path("fixdir/history.txt")));
	T_CONSOLE_HAS("t_fix: skipping ");
	T_CONSOLE_HAS("fixdir/history.txt, it is not a regular file.");
	T_CHECK(fx_is_dir("fixdir/history.txt"));
}

/* A fifo too; stat does not open it, so nothing waits on a writer. */
TEST(fixed_file_fifo_skipped)
{
	t_write_file("fixfifo/.keep", "", 0);
	T_REQUIRE(mkfifo(fx_path("fixfifo/history.txt"), 0600) == 0);

	t_console_reset();
	T_CHECK(FS_NotRegularFile("t_fix", fx_path("fixfifo/history.txt")));
	T_CONSOLE_HAS("fixfifo/history.txt, it is not a regular file.");
}

/* A regular file, a link to one and a missing name are not reported:
   the caller opens or makes them as before. */
TEST(fixed_file_regular_taken)
{
	t_write_file("fixreg/history.txt", "abc", 3);
	T_REQUIRE(symlink("history.txt", fx_path("fixreg/link.txt")) == 0);
	T_REQUIRE(symlink("none.txt", fx_path("fixreg/dangling.txt")) == 0);

	t_console_reset();
	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/history.txt")));
	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/link.txt")));
	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/none.txt")));
	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/dangling.txt")));
	T_EQ_STR(t_console(), "");
}

static void
unmakeable_child(void *arg)
{
	(void)arg;
	Cvar_Set("game", T_BINARY_NAME);
	T_EQ_STR(Cvar_VariableString("game"), T_BINARY_NAME);

	/* and back */
	Cvar_Set("game", "");
	T_EQ_STR(Cvar_VariableString("game"), "");
	printf("unmakeable: went on\n");
}

/* After start-up, a game whose directory cannot be made (a file of that
   name is there, as the executable or a renderer library is in the
   binary's directory) is a message, and the engine goes on. */
TEST(gamedir_unmakeable_reported)
{
	char out[4096];
	char bin[MAX_OSPATH];
	struct stat st;
	int status;

	snprintf(bin, sizeof(bin), "%s%s", Sys_GetBinaryDir(), T_BINARY_NAME);
	T_REQUIRE(stat(bin, &st) == 0 && S_ISREG(st.st_mode));

	status = t_expect_exit(unmakeable_child, NULL, out, sizeof(out));
	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "unmakeable: went on") != NULL);
	/* the child's console goes to its output */
	T_CHECK(strstr(out, "Couldn't make the game directory ") != NULL);
	T_CHECK(strstr(out, "/" T_BINARY_NAME ": a file of that name is there") != NULL);
	T_CHECK(strstr(out, "Couldn't create dir") == NULL);
}

static void
homefile_child(void *arg)
{
	char home[MAX_OSPATH], away[MAX_OSPATH + 8];
	size_t len;

	(void)arg;
	/* HOME is the test's own tree; nothing here touches the real one.
	   The child exits, so no global needs restoring in the parent. */
	snprintf(home, sizeof(home), "%s", fx_path("f266home"));
	t_write_file("f266home/.local/share/.keep", "", 0);
	setenv("HOME", home, 1);
	unsetenv("XDG_DATA_HOME");
	Sys_ForgetHomeDir();

	FS_ShutdownFilesystem();
	is_portable = false;
	FS_InitFilesystem();

	snprintf(home, sizeof(home), "%s", Sys_GetHomeDir());
	snprintf(away, sizeof(away), "%s/", t_tmpdir());
	T_REQUIRE(strncmp(home, away, strlen(away)) == 0);

	/* The home directory (a raw path with create) is replaced by a
	   regular file of its name. */
	len = strlen(home);

	if (len > 1 && home[len - 1] == '/')
	{
		home[len - 1] = '\0';
	}

	snprintf(away, sizeof(away), "%s.away", home);
	T_REQUIRE(rename(home, away) == 0);
	t_write_file(home + strlen(t_tmpdir()) + 1, "x", 1);

	Cvar_Set("game", "f266x");
	printf("homefile: went on\n");
}

/* After start-up, FS_AddDirToSearchPath does not make the game
   directory's parents either (FS_CreatePath ends the engine): with the
   home directory gone and a file in its place, the game switch reports
   and goes on. Kills the mutant that drops `&& !fs_started` there. */
TEST(gamedir_home_is_file_reported)
{
	char out[4096];
	int status;

	status = t_expect_exit(homefile_child, NULL, out, sizeof(out));
	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "homefile: went on") != NULL);
	T_CHECK(strstr(out, "Couldn't make the game directory ") != NULL);
	T_CHECK(strstr(out, "Couldn't create dir") == NULL);
}

static void
startup_child(void *arg)
{
	(void)arg;
	FS_ShutdownFilesystem();
	Cvar_FullSet("game", T_BINARY_NAME, CVAR_LATCH | CVAR_SERVERINFO);
	FS_InitFilesystem();
	printf("startup: went on\n");
}

/* At start-up (+set game x) it still ends the engine, as before. */
TEST(gamedir_unmakeable_at_startup_fatal)
{
	char out[4096];
	int status;

	status = t_expect_exit(startup_child, NULL, out, sizeof(out));
	T_CHECK(status != 0);
	T_CHECK(strstr(out, "Couldn't create dir") != NULL);
	T_CHECK(strstr(out, "startup: went on") == NULL);
}
