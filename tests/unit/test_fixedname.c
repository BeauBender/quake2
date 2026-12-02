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
 * gamepad mappings). Those are opened through FS_NotRegularFile and
 * FS_OpenFixedFile, which take only a regular file; the callers
 * (cl_keyboard.c, input/sdl3.c) are not in the suite, so the helpers are
 * tested here. And a game directory that cannot be made after start-up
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

/* A directory named like the file: skipped with a message, for reading
   and for writing, and left as it is. */
TEST(fixed_file_directory_skipped)
{
	FILE *f;

	t_write_file("fixdir/history.txt/.keep", "", 0);

	t_console_reset();
	T_CHECK(FS_NotRegularFile("t_fix", fx_path("fixdir/history.txt")));
	T_CONSOLE_HAS("t_fix: skipping ");
	T_CONSOLE_HAS("fixdir/history.txt, it is not a regular file.");

	t_console_reset();
	f = FS_OpenFixedFile("t_fix", fx_path("fixdir/history.txt"), "r");
	T_CHECK(f == NULL);
	T_CONSOLE_HAS("it is not a regular file.");

	if (f)
	{
		fclose(f);
	}

	t_console_reset();
	f = FS_OpenFixedFile("t_fix", fx_path("fixdir/history.txt"), "w");
	T_CHECK(f == NULL);
	T_CONSOLE_HAS("it is not a regular file.");

	if (f)
	{
		fclose(f);
	}

	T_CHECK(fx_is_dir("fixdir/history.txt"));
}

static void
fifo_child(void *arg)
{
	FILE *f;

	(void)arg;
	t_console_reset();
	f = FS_OpenFixedFile("t_fix", fx_path("fixfifo/history.txt"), "r");
	T_CHECK(f == NULL);
	printf("fifo: returned\n");
}

/* A fifo is skipped, not waited on: the open of one with no writer
   blocks, so the child would time out. */
TEST(fixed_file_fifo_skipped)
{
	char out[2048];
	unsigned old = t_child_timeout;
	int status;

	t_write_file("fixfifo/.keep", "", 0);
	T_REQUIRE(mkfifo(fx_path("fixfifo/history.txt"), 0600) == 0);

	t_child_timeout = 5;
	status = t_expect_exit(fifo_child, NULL, out, sizeof(out));
	t_child_timeout = old;

	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "fifo: returned") != NULL);
	/* the child's console goes to its output */
	T_CHECK(strstr(out, "fixfifo/history.txt, it is not a regular file.") != NULL);
}

/* A regular file and a link to one are taken, silently; a missing name
   is NULL for reading and made for writing, silently. */
TEST(fixed_file_regular_taken)
{
	char got[8] = { 0 };
	FILE *f;

	t_write_file("fixreg/history.txt", "abc", 3);
	T_REQUIRE(symlink("history.txt", fx_path("fixreg/link.txt")) == 0);

	t_console_reset();
	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/history.txt")));
	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/link.txt")));
	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/none.txt")));

	f = FS_OpenFixedFile("t_fix", fx_path("fixreg/link.txt"), "r");
	T_CHECK(f != NULL);

	if (f)
	{
		T_EQ_INT((int)fread(got, 1, sizeof(got), f), 3);
		T_EQ_MEM(got, "abc", 3);
		fclose(f);
	}

	T_CHECK(FS_OpenFixedFile("t_fix", fx_path("fixreg/none.txt"), "r") == NULL);

	f = FS_OpenFixedFile("t_fix", fx_path("fixreg/new.txt"), "w");
	T_CHECK(f != NULL);

	if (f)
	{
		fputs("x\n", f);
		fclose(f);
	}

	T_CHECK(!FS_NotRegularFile("t_fix", fx_path("fixreg/new.txt")));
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
