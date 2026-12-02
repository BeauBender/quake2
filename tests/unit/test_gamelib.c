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
 * Which file Sys_GetGameAPI (src/backends/unix/system.c) takes for the
 * game library (FIX264): only a regular file or a link to one, and no
 * next path after a library that fails to load. The suite has no game
 * library: dlopen is the test binary's own, which answers one path with
 * this binary, and the GetGameAPI found there is the one below. Each
 * start runs in a forked child, where fs_gamedir is the write directory.
 *
 * =======================================================================
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"

#ifdef __APPLE__
#define GL_LIB "game.dylib"
#else
#define GL_LIB "game.so"
#endif

/* filesystem.c's write directory */
extern char fs_gamedir[MAX_OSPATH];

/* the path dlopen answers with this binary */
static char gl_good[MAX_OSPATH];

/* what the engine's dlopen calls reach: a binary's own comes first */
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

/* A game for another file's tests (test_sv_savedirs.c, FIX273): with
   t_gamelib_serve, dlopen answers path with this binary and GetGameAPI
   returns ge, so that SV_InitGame loads it. NULL and NULL stop that. */
static game_export_t *gl_export;

void t_gamelib_serve(const char *path, game_export_t *ge);

void
t_gamelib_serve(const char *path, game_export_t *ge)
{
	Q_strlcpy(gl_good, path ? path : "", sizeof(gl_good));
	gl_export = ge;
}

void *
GetGameAPI(const void *import)
{
	static game_export_t api;

	(void)import;

	if (gl_export)
	{
		return gl_export;
	}
	api.apiversion = GAME_API_VERSION;
	api.Init = gl_init;

	return &api;
}

static void
gl_child(void *arg)
{
	snprintf(fs_gamedir, MAX_OSPATH, "%s/%s", t_tmpdir(), (const char *)arg);
	SV_InitGameProgs();
}

static char gl_out[16384];

/* starts a local game with dir as the write directory; the library that
   loads is rel. One in data/baseq2 is further down the search path. */
static int
gl_start(const char *dir, const char *rel)
{
	int code;

	snprintf(gl_good, sizeof(gl_good), "%s/%s", t_tmpdir(), rel);
	code = t_expect_exit(gl_child, (void *)dir, gl_out, sizeof(gl_out));
	gl_good[0] = '\0';

	return code;
}

#define GL_SAYS(TEXT) T_CHECK(strstr(gl_out, (TEXT)) != NULL)
#define GL_SAYS_NOT(TEXT) T_CHECK(strstr(gl_out, (TEXT)) == NULL)

static void
gl_rm_fallback(void)
{
	unlink(va("%s/data/baseq2/" GL_LIB, t_tmpdir()));
}

TEST(gamelib_directory_skipped)
{
	t_write_file("gldir/" GL_LIB "/.keep", "", 0);
	t_write_file("data/baseq2/" GL_LIB, "x", 1);
	T_EQ_INT(gl_start("gldir", "data/baseq2/" GL_LIB), 0);
	GL_SAYS("gamelib: started");
	GL_SAYS("not a regular file");

	/* a link to a directory is one */
	t_write_file("gldirl/.keep", "", 0);
	T_EQ_INT(symlink("../gldir", va("%s/gldirl/" GL_LIB, t_tmpdir())), 0);
	T_EQ_INT(gl_start("gldirl", "data/baseq2/" GL_LIB), 0);
	GL_SAYS("gamelib: started");

	/* and nothing further down: the error there always was */
	gl_rm_fallback();
	T_EQ_INT(gl_start("gldir", "none"), 3);
	GL_SAYS("failed to load game DLL");
	GL_SAYS_NOT("gamelib: started");
}

/* fopen would wait for a writer */
TEST(gamelib_fifo_skipped)
{
	t_write_file("glfifo/.keep", "", 0);
	T_EQ_INT(mkfifo(va("%s/glfifo/" GL_LIB, t_tmpdir()), 0644), 0);
	t_write_file("data/baseq2/" GL_LIB, "x", 1);
	T_EQ_INT(gl_start("glfifo", "data/baseq2/" GL_LIB), 0);
	GL_SAYS("gamelib: started");
	gl_rm_fallback();
}

TEST(gamelib_file_and_link_taken)
{
	t_write_file("glfile/" GL_LIB, "x", 1);
	T_EQ_INT(gl_start("glfile", "glfile/" GL_LIB), 0);
	GL_SAYS("gamelib: started");
	GL_SAYS_NOT("not a regular file");

	t_write_file("gllink/lib", "x", 1);
	T_EQ_INT(symlink("lib", va("%s/gllink/" GL_LIB, t_tmpdir())), 0);
	T_EQ_INT(gl_start("gllink", "gllink/" GL_LIB), 0);
	GL_SAYS("gamelib: started");

	/* a dangling link: on without a word, as before */
	t_write_file("gldang/.keep", "", 0);
	T_EQ_INT(symlink("none", va("%s/gldang/" GL_LIB, t_tmpdir())), 0);
	t_write_file("data/baseq2/" GL_LIB, "x", 1);
	T_EQ_INT(gl_start("gldang", "data/baseq2/" GL_LIB), 0);
	GL_SAYS("gamelib: started");
	GL_SAYS_NOT("not a regular file");
	gl_rm_fallback();
}

/* a mod's own library that does not load: an error, never another
   directory's game */
TEST(gamelib_broken_library_stops)
{
	t_write_file("glbad/" GL_LIB, "no library", 10);
	t_write_file("data/baseq2/" GL_LIB, "x", 1);
	T_EQ_INT(gl_start("glbad", "data/baseq2/" GL_LIB), 3);
	GL_SAYS("glbad/" GL_LIB);
	GL_SAYS("failed to load game DLL");
	GL_SAYS_NOT("gamelib: started");
	gl_rm_fallback();
}
