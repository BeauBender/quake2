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
 *
 * FIX264: what Sys_GetGameAPI takes as the game library. Each case starts
 * a local game (SV_InitGameProgs) in a forked child, with something of the
 * library's name in the write directory and a library that loads further
 * down the search path. No library is built: this file has a dlopen of its
 * own, which answers one path with the test binary, whose GetGameAPI is
 * below.
 *
 * =======================================================================
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"

#ifdef __APPLE__
#define GL_LIB "game.dylib"
#else
#define GL_LIB "game.so"
#endif

/* the game, whose directory in the binary's directory is the write
   directory (the suite runs as with -portable) */
#define GL_GAME "t_264"

/* the path dlopen answers with this binary */
static char gl_good[MAX_OSPATH];

/* the engine's calls reach this one: a binary's own comes first */
__attribute__((visibility("default"))) void *
dlopen(const char *path, int mode)
{
	static void *(*real)(const char *, int);

	if (!real)
	{
		*(void **)&real = dlsym(RTLD_NEXT, "dlopen");
	}

	return real((path && gl_good[0] && !strcmp(path, gl_good)) ? NULL : path, mode);
}

static void
gl_init(void)
{
	printf("gamelib: started\n");
}

__attribute__((visibility("default"))) void *GetGameAPI(const void *import);

void *
GetGameAPI(const void *import)
{
	static game_export_t api;

	(void)import;
	api.apiversion = GAME_API_VERSION;
	api.Init = gl_init;

	return &api;
}

static void
gl_child(void *arg)
{
	(void)arg;
	FS_BuildGameSpecificSearchPath(GL_GAME);
	SV_InitGameProgs();
}

static char gl_out[16384];

/* starts the game; the library at good loads */
static int
gl_start(const char *good)
{
	int code;

	Q_strlcpy(gl_good, good, sizeof(gl_good));
	code = t_expect_exit(gl_child, NULL, gl_out, sizeof(gl_out));
	gl_good[0] = '\0';

	return code;
}

static int
gl_count(const char *text)
{
	const char *at = gl_out;
	int n = 0;

	while ((at = strstr(at, text)) != NULL)
	{
		at += strlen(text);
		n++;
	}

	return n;
}

/* the candidate in the write directory, and one in baseq2 behind it */
static char gl_dir[MAX_OSPATH], gl_first[MAX_OSPATH], gl_behind[MAX_OSPATH];

static void
gl_setup(void)
{
	Com_sprintf(gl_dir, sizeof(gl_dir), "%s" GL_GAME, Sys_GetBinaryDir());
	Com_sprintf(gl_first, sizeof(gl_first), "%s/" GL_LIB, gl_dir);
	Com_sprintf(gl_behind, sizeof(gl_behind), "%s/data/baseq2/" GL_LIB, t_tmpdir());
	mkdir(gl_dir, 0755);
	Sys_Remove(gl_first);
	T_REQUIRE(access(gl_first, F_OK) != 0);
	t_write_file("data/baseq2/" GL_LIB, "x", 1);
}

static void
gl_done(void)
{
	Sys_Remove(gl_first);
	Sys_Remove(gl_behind);
}

/* The thing at gl_first is passed over with one message and the library
   behind it starts. The forked child has a time bound (test.h), which a
   wait on a fifo runs into. */
static void
gl_passed_over(const char *what)
{
	int code = gl_start(gl_behind);

	if ((code != 0) || (gl_count("gamelib: started") != 1) ||
		(gl_count("not a regular file") != 1) || !strstr(gl_out, gl_first))
	{
		t_fail(__FILE__, __LINE__, "%s: exit %d, wanted one message and the start; it said:\n%s",
			what, code, gl_out);
	}

	Sys_Remove(gl_first);
}

TEST(gamelib_directory_passed_over)
{
	gl_setup();
	T_REQUIRE(mkdir(gl_first, 0755) == 0);
	gl_passed_over("a directory");

	T_REQUIRE(symlink(t_tmpdir(), gl_first) == 0);
	gl_passed_over("a link to a directory");

	/* nothing behind it: the error there always was */
	T_REQUIRE(mkdir(gl_first, 0755) == 0);
	Sys_Remove(gl_behind);
	T_EQ_INT(gl_start("none"), 3);
	T_EQ_INT(gl_count("failed to load game DLL"), 1);
	gl_done();
}

TEST(gamelib_fifo_passed_over)
{
	gl_setup();
	T_REQUIRE(mkfifo(gl_first, 0644) == 0);
	gl_passed_over("a fifo");
	gl_done();
}

TEST(gamelib_socket_and_device_passed_over)
{
	struct sockaddr_un addr;
	int back, s;

	gl_setup();
	T_REQUIRE(symlink("/dev/null", gl_first) == 0);
	gl_passed_over("a device");

	/* the whole path is too long for sun_path */
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	Q_strlcpy(addr.sun_path, GL_LIB, sizeof(addr.sun_path));
	T_REQUIRE((back = open(".", O_RDONLY)) >= 0);
	T_REQUIRE((s = socket(AF_UNIX, SOCK_STREAM, 0)) >= 0);
	T_REQUIRE(chdir(gl_dir) == 0);
	T_CHECK(bind(s, (struct sockaddr *)&addr, sizeof(addr)) == 0);
	T_REQUIRE(fchdir(back) == 0);
	close(back);
	gl_passed_over("a socket");
	close(s);
	gl_done();
}

TEST(gamelib_file_and_link_taken)
{
	char lib[MAX_OSPATH];
	FILE *f;

	gl_setup();
	T_REQUIRE((f = fopen(gl_first, "w")) != NULL);
	fclose(f);
	T_EQ_INT(gl_start(gl_first), 0);
	T_EQ_INT(gl_count("gamelib: started"), 1);
	Sys_Remove(gl_first);

	/* a link to a file is one */
	t_write_file("gl264/lib", "x", 1);
	Com_sprintf(lib, sizeof(lib), "%s/gl264/lib", t_tmpdir());
	T_REQUIRE(symlink(lib, gl_first) == 0);
	T_EQ_INT(gl_start(gl_first), 0);
	T_EQ_INT(gl_count("gamelib: started"), 1);
	Sys_Remove(gl_first);

	/* a link to nothing is no library: on without a word, as before */
	T_REQUIRE(symlink("none", gl_first) == 0);
	T_EQ_INT(gl_start(gl_behind), 0);
	T_EQ_INT(gl_count("gamelib: started"), 1);
	T_EQ_INT(gl_count("not a regular file"), 0);
	gl_done();
}

/* a mod's own library that does not load is an error, never another
   directory's game */
TEST(gamelib_broken_library_stops)
{
	FILE *f;

	gl_setup();
	T_REQUIRE((f = fopen(gl_first, "w")) != NULL);
	fputs("no library", f);
	fclose(f);
	T_EQ_INT(gl_start(gl_behind), 3);
	T_CHECK(strstr(gl_out, gl_first) != NULL);
	T_EQ_INT(gl_count("failed to load game DLL"), 1);
	T_EQ_INT(gl_count("gamelib: started"), 0);
	gl_done();
}
