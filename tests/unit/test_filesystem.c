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
 * The virtual filesystem (src/common/filesystem.c): .pak directory
 * parsing on synthetic paks this file writes into the scratch data
 * directory, search-path order between paks and loose files, name
 * normalisation in FS_FOpenFile, and the paths FS_CreatePath and the
 * game directory switch refuse.
 *
 * Malformed paks the loader refuses end the process with
 * Com_Error(ERR_FATAL), so they run in a forked child (t_expect_exit).
 * Directory entries whose offset or size lie outside the pak, a
 * directory beyond the end of the file and a bad entry count are
 * skipped with a console line; fs_pak_bounds and fs_pak_bound_functions
 * cover them (FIX22, #120).
 *
 * =======================================================================
 */

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"

typedef struct
{
	const char *name;
	const char *data;
} pakentry_t;

static void
put_le32(byte *p, int v)
{
	p[0] = v & 255;
	p[1] = (v >> 8) & 255;
	p[2] = (v >> 16) & 255;
	p[3] = (v >> 24) & 255;
}

/*
 * Writes a pak: 12 byte header (ident, dirofs, dirlen), file data, then
 * the directory of 64 byte entries (56 byte name, filepos, filelen).
 */
static void
write_pak(const char *relpath, const pakentry_t *e, int n)
{
	byte *buf;
	int i, size = 12, ofs = 12, dirofs;

	for (i = 0; i < n; i++)
	{
		size += strlen(e[i].data) + 64;
	}

	buf = calloc(1, size);

	for (i = 0; i < n; i++)
	{
		int len = strlen(e[i].data);

		memcpy(buf + ofs, e[i].data, len);
		ofs += len;
	}

	dirofs = ofs;
	ofs = 12;

	for (i = 0; i < n; i++)
	{
		byte *d = buf + dirofs + i * 64;
		int len = strlen(e[i].data);

		Q_strlcpy((char *)d, e[i].name, 56);
		put_le32(d + 56, ofs);
		put_le32(d + 60, len);
		ofs += len;
	}

	memcpy(buf, "PACK", 4);
	put_le32(buf + 4, dirofs);
	put_le32(buf + 8, n * 64);

	t_write_file(relpath, buf, size);
	free(buf);
}

/* A mod is a directory that holds a pak: a directory named like one, which
   a server's condump could make, is none (FIX435). */
TEST(fs_list_mods_counts_pak_files_only)
{
	strlist_t mods;

	t_write_file("data/t_moddir/a.pak/x.txt", "", 0);
	t_write_file("data/t_modfile/a.pak/x.txt", "", 0);
	t_write_file("data/t_modfile/b.pak", "", 0);
	mods = FS_ListMods();
	T_CHECK(StrList_Contains(&mods, "t_modfile"));
	T_CHECK(!StrList_Contains(&mods, "t_moddir"));
	StrList_Free(&mods);
}

/* A mod whose game library is for another system only (FIX542). */
TEST(fs_mod_needs_library)
{
	static const char ours[] = GAMELIBNAME;
	const char *const other = strcmp(ours, "game.so") ? "game.so" : "game.dylib";
	const struct { const char *files[2]; qboolean needs; } cases[] = {
		{ { "a.pak" }, false },	/* data alone */
		{ { "gamex86.dll" }, true },
		{ { "GAMEX86.DLL" }, true },
		{ { "game_x64.dll" }, true },
		{ { "kmq2gamex86.dll" }, true },
		{ { "gamei386.so" }, true },
		{ { other }, true },
		{ { ours }, false },
		{ { "gamex86.dll", ours }, false },
		{ { "gamex86.dll/x.txt" }, false },	/* a directory */
		{ { "gamex86.dll", va("%s/x.txt", ours) }, true },
		{ { "gamex86.txt", "endgame.dll" }, false },
	};

	for (int i = 0; i < ARRLEN(cases); i++)
	{
		char mod[32], path[MAX_QPATH];

		Com_sprintf(mod, sizeof(mod), "t_lib%d", i);

		for (int j = 0; j < 2 && cases[i].files[j]; j++)
		{
			Com_sprintf(path, sizeof(path), "data/%s/%s", mod, cases[i].files[j]);
			t_write_file(path, "", 0);
		}

		if (FS_ModNeedsLibrary(mod) != cases[i].needs)
		{
			t_fail(__FILE__, __LINE__, "case %d, %s", i, cases[i].files[0]);
		}
	}

	/* the base game's library is the program's own, whatever lies there */
	t_write_file("data/" BASEDIRNAME "/gamex86.dll", "", 0);
	T_CHECK(!FS_ModNeedsLibrary(BASEDIRNAME));
	unlink(va("%s/data/" BASEDIRNAME "/gamex86.dll", t_tmpdir()));
	T_CHECK(!FS_ModNeedsLibrary("t_nothing_there"));
}

/* Another system's library in the directory that is searched first, and this
   system's in a later one: the engine loads that one. */
static void
library_elsewhere_child(void *arg)
{
	(void)arg;
	t_write_file("libcd/t_libelse/gamex86.dll", "", 0);
	FS_ShutdownFilesystem();
	Cvar_ForceSet("cddir", va("%s/libcd", t_tmpdir()));
	FS_InitFilesystem();
	T_CHECK(FS_ModNeedsLibrary("t_libelse"));

	t_write_file("data/t_libelse/" GAMELIBNAME, "", 0);
	T_CHECK(!FS_ModNeedsLibrary("t_libelse"));
}

TEST(fs_mod_library_in_another_directory)
{
	char out[8192];

	if (t_expect_exit(library_elsewhere_child, NULL, out, sizeof(out)) != 0)
	{
		t_fail(__FILE__, __LINE__, "%s", out);
	}
}

/* Loads a file through the VFS as a C string ("<missing>" if absent). */
static const char *
load(const char *name)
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

TEST(fs_pak_directory)
{
	static const pakentry_t pak0[] = {
		{ "maps/one.txt", "one-from-pak0" },
		{ "Sub/Mixed.TXT", "mixed" },
		{ "shadowed.txt", "pak0" },
		{ "empty.txt", "" },
	};
	static const pakentry_t pak1[] = {
		{ "shadowed.txt", "pak1" },
	};
	static const pakentry_t extra[] = {
		{ "extra.txt", "from-extra" },
		{ "shadowed.txt", "extra" },
	};
	t_text_t pin = {0};
	const char *path;
	int count = 0;

	write_pak("data/t_pakmod/pak0.pak", pak0, 4);
	write_pak("data/t_pakmod/pak1.pak", pak1, 1);
	write_pak("data/t_pakmod/extra.pak", extra, 2);
	t_write_file("data/t_pakmod/loose.txt", "loose", 5);
	t_write_file("data/t_pakmod/shadowed.txt", "loose", 5);

	t_console_reset();
	FS_BuildGameSpecificSearchPath("t_pakmod");
	T_CONSOLE_HAS("t_pakmod/pak0.pak' (4 files).");
	T_CONSOLE_HAS("t_pakmod/pak1.pak' (1 files).");
	T_CONSOLE_HAS("t_pakmod/extra.pak' (2 files).");
	T_EQ_STR(Cvar_VariableString("gamedir"), "t_pakmod");

	t_text_printf(&pin, "maps/one.txt      = %s\n", load("maps/one.txt"));
	/* Pak lookups ignore case. */
	t_text_printf(&pin, "sub/mixed.txt     = %s\n", load("sub/mixed.txt"));
	t_text_printf(&pin, "SUB/MIXED.txt     = %s\n", load("SUB/MIXED.txt"));
	t_text_printf(&pin, "empty.txt         = [%s]\n", load("empty.txt"));
	t_text_printf(&pin, "loose.txt         = %s\n", load("loose.txt"));
	/* Search order for one name in pak0, pak1, extra.pak and a loose
	   file in the same directory: the other paks are searched first,
	   then the numbered paks from high to low, then loose files. */
	t_text_printf(&pin, "shadowed.txt      = %s\n", load("shadowed.txt"));
	t_text_printf(&pin, "extra.txt         = %s\n", load("extra.txt"));
	t_text_printf(&pin, "missing.txt       = %s\n", load("missing.txt"));
	/* Name normalisation in FS_FOpenFile. */
	t_text_printf(&pin, "./maps/one.txt    = %s\n", load("./maps/one.txt"));
	t_text_printf(&pin, "maps/./one.txt    = %s\n", load("maps/./one.txt"));
	t_text_printf(&pin, "maps//one.txt     = %s\n", load("maps//one.txt"));
	t_text_printf(&pin, "/maps/one.txt     = %s\n", load("/maps/one.txt"));
	/* The generic baseq2 search path stays behind the mod. */
	t_write_file("data/baseq2/t_base_only.txt", "base", 4);
	t_text_printf(&pin, "t_base_only.txt   = %s\n", load("t_base_only.txt"));

	/* FS_NextPath walks the directories (not the paks), mod first. */
	for (path = FS_NextPath(NULL); path; path = FS_NextPath(path))
	{
		if (strstr(path, t_tmpdir()) == path)
		{
			t_text_printf(&pin, "path %d: <tmp>%s\n", count, path + strlen(t_tmpdir()));
		}

		count++;
	}

	t_pin("fs-pak-directory", pin.data);
	t_text_free(&pin);

	/* Back to baseq2: the mod's files are gone. */
	FS_BuildGameSpecificSearchPath("");
	T_EQ_STR(load("maps/one.txt"), "<missing>");
	T_EQ_STR(load("t_base_only.txt"), "base");
	T_EQ_STR(Cvar_VariableString("gamedir"), "");
}

TEST(fs_read_handles)
{
	static const pakentry_t pak0[] = {
		{ "data.bin", "0123456789" },
	};
	fileHandle_t f;
	char buf[16];
	int len;

	write_pak("data/t_readmod/pak0.pak", pak0, 1);
	FS_BuildGameSpecificSearchPath("t_readmod");

	len = FS_FOpenFile("data.bin", &f, false);
	T_EQ_INT(len, 10);
	T_REQUIRE(f != 0);
	memset(buf, 0, sizeof(buf));
	T_EQ_INT(FS_Read(buf, 4, f), 4);
	T_EQ_STR(buf, "0123");
	T_EQ_INT(FS_Read(buf, 6, f), 6);
	T_EQ_STR(buf, "456789");
	FS_FCloseFile(f);

	/* gamedir_only looks into no pak, that of fs_gamedir neither. */
	T_EQ_INT(FS_FOpenFile("data.bin", &f, true), -1);
	T_EQ_INT(f, 0);

	T_EQ_INT(FS_FOpenFile("nothere.bin", &f, false), -1);
	T_EQ_INT(f, 0);

	FS_BuildGameSpecificSearchPath("");
}

/* ---- FS_CreatePathChecked (FIX257): a failure is an answer, never a
   quit, and leaves none of the directories the call made ---- */

/* another process that gets in between the engine's look at a name and its
   mkdir: the test binary's own mkdir, which the engine's objects link to,
   makes something at race_path first, so the kernel's EEXIST is real */
static char race_path[MAX_OSPATH];
static int race_kind; /* 'd', 'l' (a link to race_target) or 'f' */
static char race_target[MAX_OSPATH];
static int race_hits;

/* test_save_whole.c's: each mkdir calls it first, and fails if it says no */
qboolean (*t_mkdir_hook)(const char *path);

int
mkdir(const char *path, mode_t mode)
{
	if (t_mkdir_hook && !t_mkdir_hook(path))
	{
		return -1;
	}

	if (race_path[0] && !strcmp(path, race_path))
	{
		int fd;

		race_hits++;

		switch (race_kind)
		{
			case 'd':
				(void)mkdirat(AT_FDCWD, path, mode);
				break;

			case 'l':
				(void)symlink(race_target, path);
				break;

			default:
				fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);

				if (fd >= 0)
				{
					close(fd);
				}

				break;
		}
	}

	return mkdirat(AT_FDCWD, path, mode);
}

/* base/rel, base a directory under the scratch directory */
static qboolean
checked_make(const char *base, const char *rel, size_t *there)
{
	char path[MAX_OSPATH];

	snprintf(path, sizeof(path), "%s/%s/%s", t_tmpdir(), base, rel);

	return FS_CreatePathChecked(path, strlen(t_tmpdir()) + 1 + strlen(base),
		there);
}

static int
checked_kind(const char *base, const char *rel)
{
	struct stat st;

	if (lstat(va("%s/%s/%s", t_tmpdir(), base, rel), &st) != 0)
	{
		return '-';
	}

	return S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : 'f';
}

static void
checked_undo(const char *base, const char *rel, size_t there)
{
	char path[MAX_OSPATH];

	snprintf(path, sizeof(path), "%s/%s/%s", t_tmpdir(), base, rel);
	FS_RemoveCreatedPath(path, there);
}

TEST(fs_checked_path_made)
{
	size_t there = 0;

	t_write_file("chkok/old/.keep", "", 0);
	T_EQ_INT(checked_make("chkok", "old/a/b/file", &there), true);
	T_EQ_INT(checked_kind("chkok", "old/a/b"), 'd');
	T_EQ_INT(checked_kind("chkok", "old/a/b/file"), '-');
	T_EQ_INT((int)there, (int)(strlen(t_tmpdir()) + strlen("/chkok/old")));

	/* the undo takes what was made and no more */
	checked_undo("chkok", "old/a/b/file", there);
	T_EQ_INT(checked_kind("chkok", "old/a"), '-');
	T_EQ_INT(checked_kind("chkok", "old"), 'd');

	/* and nothing that holds a file */
	T_EQ_INT(checked_make("chkok", "n/m/file", &there), true);
	t_write_file("chkok/n/kept", "", 0);
	checked_undo("chkok", "n/m/file", there);
	T_EQ_INT(checked_kind("chkok", "n/m"), '-');
	T_EQ_INT(checked_kind("chkok", "n/kept"), 'f');

	/* an empty directory that was there before the call stays */
	T_EQ_INT(mkdir(va("%s/chkok/empty", t_tmpdir()), 0755), 0);
	T_EQ_INT(checked_make("chkok", "empty/file", &there), true);
	checked_undo("chkok", "empty/file", there);
	T_EQ_INT(checked_kind("chkok", "empty"), 'd');

	/* a file of the base itself, and no count asked for */
	T_EQ_INT(checked_make("chkok", "file", &there), true);
	T_EQ_INT(checked_make("chkok", "file", NULL), true);
}

TEST(fs_checked_path_file_fails)
{
	t_write_file("chkfile/a/b", "x", 1);
	T_EQ_INT(checked_make("chkfile", "a/b/file", NULL), false);
	T_EQ_INT(checked_make("chkfile", "a/b/c/file", NULL), false);
	T_EQ_INT(checked_kind("chkfile", "a/b"), 'f');

	/* the base is a file, or is not there */
	T_EQ_INT(checked_make("chkfile/a/b", "c/file", NULL), false);
	T_EQ_INT(checked_make("chkfile/none", "c/file", NULL), false);
	T_EQ_INT(checked_kind("chkfile", "none"), '-');
}

TEST(fs_checked_path_dangling_link_fails)
{
	t_write_file("chkdang/.keep", "", 0);
	T_EQ_INT(symlink("../chkdang_none", va("%s/chkdang/link", t_tmpdir())), 0);
	T_EQ_INT(checked_make("chkdang", "link/a/file", NULL), false);
	T_EQ_INT(checked_kind("chkdang", "link"), 'l');
	T_EQ_INT(checked_kind(".", "chkdang_none"), '-');
}

TEST(fs_checked_path_link_to_dir_fails)
{
	t_write_file("chklink/.keep", "", 0);
	t_write_file("chklink_out/.keep", "", 0);
	T_EQ_INT(symlink("../chklink_out", va("%s/chklink/dir", t_tmpdir())), 0);
	T_EQ_INT(checked_make("chklink", "dir/file", NULL), false);
	T_EQ_INT(checked_make("chklink", "dir/a/file", NULL), false);
	T_EQ_INT(checked_kind("chklink_out", "a"), '-');

	/* the base is the caller's own and may be one */
	T_EQ_INT(checked_make("chklink/dir", "a/file", NULL), true);
	T_EQ_INT(checked_kind("chklink_out", "a"), 'd');
}

TEST(fs_checked_path_long_name_fails)
{
	char rel[400], longname[301];
	char *path;

	t_write_file("chklong/old/.keep", "", 0);
	memset(longname, 'n', sizeof(longname) - 1);
	longname[sizeof(longname) - 1] = '\0';
	snprintf(rel, sizeof(rel), "old/a/b/%s/file", longname);
	T_EQ_INT(checked_make("chklong", rel, NULL), false);

	/* a and b, made before it failed, are gone */
	T_EQ_INT(checked_kind("chklong", "old"), 'd');
	T_EQ_INT(checked_kind("chklong", "old/a"), '-');

	/* longer than MAX_OSPATH: refused, not cut */
	path = malloc(MAX_OSPATH + 64);
	T_REQUIRE(path != NULL);
	memset(path, 'n', MAX_OSPATH + 63);
	path[MAX_OSPATH + 63] = '\0';
	snprintf(rel, sizeof(rel), "%s/chklong/cut/", t_tmpdir());
	memcpy(path, rel, strlen(rel));
	T_EQ_INT(FS_CreatePathChecked(path,
		strlen(t_tmpdir()) + strlen("/chklong"), NULL), false);
	T_EQ_INT(checked_kind("chklong", "cut"), '-');
	free(path);
}

TEST(fs_checked_path_unwritable_fails)
{
	char dir[MAX_OSPATH];

	t_write_file("chkro/a/.keep", "", 0);
	snprintf(dir, sizeof(dir), "%s/chkro/a", t_tmpdir());
	T_EQ_INT(chmod(dir, 0555), 0);

	/* a user no mode bit stops (root): nothing to show */
	if (access(dir, W_OK) != 0)
	{
		T_EQ_INT(checked_make("chkro", "a/b/file", NULL), false);
		T_EQ_INT(checked_kind("chkro", "a/b"), '-');
	}

	/* the suite's scratch directory is removed after the run */
	T_EQ_INT(chmod(dir, 0755), 0);
}

/* a component appears between the lstat and the mkdir */
static qboolean
checked_raced(int kind, const char *at, const char *rel, size_t *there)
{
	qboolean made;

	snprintf(race_path, sizeof(race_path), "%s/chkrace/%s", t_tmpdir(), at);
	race_kind = kind;
	race_hits = 0;
	made = checked_make("chkrace", rel, there);
	race_path[0] = '\0';
	T_EQ_INT(race_hits, 1);

	return made;
}

TEST(fs_checked_path_raced_dir_is_there)
{
	char rel[400], longname[301];
	size_t there = 0;

	t_write_file("chkrace/.keep", "", 0);

	/* someone else's directory: success, and only what is below it is
	   this call's to remove */
	T_EQ_INT(checked_raced('d', "d/a", "d/a/b/file", &there), true);
	T_EQ_INT(checked_kind("chkrace", "d/a/b"), 'd');
	T_EQ_INT((int)there, (int)(strlen(t_tmpdir()) + strlen("/chkrace/d/a")));
	checked_undo("chkrace", "d/a/b/file", there);
	T_EQ_INT(checked_kind("chkrace", "d/a/b"), '-');
	T_EQ_INT(checked_kind("chkrace", "d/a"), 'd');

	/* it stays when a later component fails too */
	memset(longname, 'n', sizeof(longname) - 1);
	longname[sizeof(longname) - 1] = '\0';
	snprintf(rel, sizeof(rel), "e/a/b/%s/file", longname);
	T_EQ_INT(checked_raced('d', "e/a", rel, NULL), false);
	T_EQ_INT(checked_kind("chkrace", "e/a/b"), '-');
	T_EQ_INT(checked_kind("chkrace", "e/a"), 'd');
}

TEST(fs_checked_path_raced_other_fails)
{
	t_write_file("chkrace/.keep", "", 0);
	snprintf(race_target, sizeof(race_target), "%s/chkrace_out", t_tmpdir());
	t_write_file("chkrace_out/.keep", "", 0);

	/* a link to a directory is not a directory itself */
	T_EQ_INT(checked_raced('l', "l/a", "l/a/b/file", NULL), false);
	T_EQ_INT(checked_kind("chkrace", "l/a"), 'l');
	T_EQ_INT(checked_kind("chkrace_out", "b"), '-');
	T_EQ_INT(checked_raced('f', "f/a", "f/a/file", NULL), false);
	T_EQ_INT(checked_kind("chkrace", "f/a"), 'f');
}

TEST(fs_checked_path_bad_names)
{
	static const char *const bad[] = {
		"a/../b/file", "../file", "..", ".hid/file", "a//b/file", "/a/file",
		"a/./b/file", "", "a/", "a/.", ".",
	};
	const char *path;
	size_t i;

	t_write_file("chkbad/.keep", "", 0);

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		T_EQ_INT(checked_make("chkbad", bad[i], NULL), false);
	}

	T_EQ_INT(checked_kind("chkbad", "a"), '-');

	/* a base that does not end at a '/' of the path */
	path = va("%s/chkbad/a/file", t_tmpdir());
	T_EQ_INT(FS_CreatePathChecked(path, 0, NULL), false);
	T_EQ_INT(FS_CreatePathChecked(path, strlen(t_tmpdir()) + 3, NULL), false);
	T_EQ_INT(FS_CreatePathChecked(path, strlen(path), NULL), false);
	T_EQ_INT(FS_CreatePathChecked(path, strlen(path) + 9, NULL), false);
	T_EQ_INT(FS_CreatePathChecked(NULL, 1, NULL), false);
	T_EQ_INT(checked_kind("chkbad", "a"), '-');
}

TEST(fs_refused_paths)
{
	char path[MAX_OSPATH];

	/* FS_CreatePath refuses a ".." component. */
	Com_sprintf(path, sizeof(path), "%s/a/../b/file", t_tmpdir());
	t_console_reset();
	FS_CreatePath(path);
	T_CONSOLE_HAS("WARNING: refusing to create relative path");

	/* FIX161 r3: an empty path and a one character path return at once
	   (the scan used to read past the terminator). */
	t_console_reset();
	FS_CreatePath("");
	FS_CreatePath("x");
	T_EQ_INT((int)strlen(t_console()), 0);

	/* ...and creates every directory of a good one. */
	Com_sprintf(path, sizeof(path), "%s/made/x/y/file", t_tmpdir());
	FS_CreatePath(path);
	t_write_file("made/x/y/file", "ok", 2);

	/* The game directory must be a single name. */
	t_console_reset();
	FS_BuildGameSpecificSearchPath("../escape");
	T_CONSOLE_HAS("Gamedir should be a single filename, not a path.");
	FS_BuildGameSpecificSearchPath("a/b");
	FS_BuildGameSpecificSearchPath("a\\b");
	FS_BuildGameSpecificSearchPath(".");
	T_EQ_STR(Cvar_VariableString("gamedir"), "");

	/* FS_FOpenFile refuses names longer than MAX_OSPATH - 1. */
	{
		char longname[MAX_OSPATH + 8];
		fileHandle_t f;

		memset(longname, 'n', sizeof(longname) - 1);
		longname[sizeof(longname) - 1] = '\0';
		t_console_reset();
		T_EQ_INT(FS_FOpenFile(longname, &f, false), -1);
		T_CONSOLE_HAS("used unexpectly long name");
	}
}

/*
 * FS_FOpenFile never opens a path outside its search paths (FIX170): a
 * name with a ".." component is refused as if missing, after the
 * clean-up of "./", "//" and a leading "/", but for one below models/,
 * which only the paks are searched for (FIX565, the test after this
 * one). Names that only contain two dots stay valid. cl_cin.c is not
 * linked into the suite, so the
 * cinematic path (SCR_PlayCinematic -> "video/%s") is tested through
 * FS_FOpenFile directly.
 */
TEST(fs_name_escape)
{
	static const char *refused[] = {
		"../x", "a/../../x", ".//../x", "a\\..\\x", "a/..", "..",
	};
	static const char *valid[] = {
		"a/b.txt", "a..b.txt", "..foo/x.txt",
	};
	fileHandle_t f;
	size_t i;

	FS_BuildGameSpecificSearchPath("");
	/* data/x is one level above the data/baseq2 search directory. */
	t_write_file("data/x", "outside", 7);
	t_write_file("data/baseq2/x", "inside", 6);
	t_write_file("data/baseq2/a/b.txt", "b", 1);
	t_write_file("data/baseq2/a..b.txt", "c", 1);
	t_write_file("data/baseq2/..foo/x.txt", "d", 1);

	for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
	{
		f = 1;
		T_EQ_INT(FS_FOpenFile(refused[i], &f, false), -1);
		T_EQ_INT(f, 0);
	}

	/* 64 bytes: handle->name holds 63, so without the length check the
	   name is truncated to the 63-byte file that exists and that one
	   is opened instead. A 63-byte name is still fine. (Q_fopen refuses
	   directories, so the "<60 a>/..x" shape cannot open anything
	   either way; the length check is the defence in depth.) */
	t_write_file("data/baseq2/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", "l", 1);
	f = 1;
	T_EQ_INT(FS_FOpenFile("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbx", &f, false), -1);
	T_EQ_INT(f, 0);
	T_EQ_INT(FS_FOpenFile("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", &f, false), 1);
	FS_FCloseFile(f);

	for (i = 0; i < sizeof(valid) / sizeof(valid[0]); i++)
	{
		T_EQ_INT(FS_FOpenFile(valid[i], &f, false), 1);
		FS_FCloseFile(f);
	}
}

/*
 * A name below models/ with a ".." part opens the pak entry of exactly that
 * name, and no file outside the paks (FIX565): the game's own pak names the
 * tank commander's skins so. Such a name anywhere else is refused, a pak
 * entry or not.
 */
TEST(fs_name_escape_models_in_a_pak)
{
	static const pakentry_t pak0[] = {
		{ "models/a/../b/skin.pcx", "from-pak" },
		{ "models/a/../../deep.pcx", "deep-pak" },
		{ "maps/../x", "maps" },
		{ "../x", "up" },
		{ "modelsx/../x", "modelsx" },
	};
	static const char *const found[][2] = {
		{ "models/a/../b/skin.pcx", "from-pak" },
		/* letter case as in any lookup in a pak, and the clean-up */
		{ "MODELS/a/../B/skin.pcx", "from-pak" },
		{ ".//models//a/./../b/skin.pcx", "from-pak" },
		/* the entry's name, whatever it would mean on a disk */
		{ "models/a/../../deep.pcx", "deep-pak" },
	};
	/* a file is there for each of them, on the disk */
	static const char *const loose[] = {
		"models/a/../b/loose.pcx", "MODELS/A/../B/loose.pcx", "models/../x", "models/../../x",
		"models/a/../../../x", ".//models/../../x", "models/a/..\\x",
	};
	/* refused before the paks are searched */
	static const char *const elsewhere[] = {
		"maps/../x", "../x", "modelsx/../x", "../models/a/../b/skin.pcx", "models\\..\\x",
	};
	fileHandle_t f;
	size_t i;

	write_pak("data/t_escmod/pak0.pak", pak0, sizeof(pak0) / sizeof(pak0[0]));
	/* one level above the search directories, and in both of them */
	t_write_file("data/x", "outside", 7);
	t_write_file("data/baseq2/x", "loose", 5);
	t_write_file("data/baseq2/models/a/there", "", 0);
	t_write_file("data/baseq2/models/b/skin.pcx", "loose", 5);
	t_write_file("data/baseq2/models/b/loose.pcx", "loose", 5);
	t_write_file("data/t_escmod/x", "loose", 5);
	t_write_file("data/t_escmod/maps/there", "", 0);
	t_write_file("data/t_escmod/modelsx/there", "", 0);
	t_write_file("data/t_escmod/models/a/there", "", 0);
	t_write_file("data/t_escmod/models/a/..\\x", "loose", 5);
	t_write_file("data/t_escmod/models/b/skin.pcx", "loose", 5);
	t_write_file("data/t_escmod/models/b/loose.pcx", "loose", 5);
	FS_BuildGameSpecificSearchPath("t_escmod");

	for (i = 0; i < sizeof(found) / sizeof(found[0]); i++)
	{
		T_EQ_STR(load(found[i][0]), found[i][1]);
	}

	/* the files are there and open by their plain names */
	T_EQ_STR(load("models/b/loose.pcx"), "loose");
	T_EQ_STR(load("x"), "loose");

	for (i = 0; i < sizeof(loose) / sizeof(loose[0]); i++)
	{
		f = 1;
		T_EQ_INT(FS_FOpenFile(loose[i], &f, false), -1);
		T_EQ_INT(f, 0);
		T_EQ_INT(FS_FOpenFile(loose[i], &f, true), -1);
	}

	Cvar_Set("developer", "1");

	for (i = 0; i < sizeof(elsewhere) / sizeof(elsewhere[0]); i++)
	{
		t_console_reset();
		f = 1;
		T_EQ_INT(FS_FOpenFile(elsewhere[i], &f, false), -1);
		T_EQ_INT(f, 0);
		T_CONSOLE_HAS("refusing name with '..' component: ");
	}

	Cvar_Set("developer", "0");

	/* without the pak the same name opens nothing, though the file that it
	   would mean on a disk is there */
	FS_BuildGameSpecificSearchPath("");
	T_EQ_STR(load("models/b/skin.pcx"), "loose");
	T_EQ_INT(FS_LoadFile("models/a/../b/skin.pcx", NULL), -1);

	/* the tests of upscale_textures count the skins in baseq2 */
	remove(va("%s/data/baseq2/models/b/skin.pcx", t_tmpdir()));
	remove(va("%s/data/baseq2/models/b/loose.pcx", t_tmpdir()));
}

/*
 * dir and exec in a server's line name nothing outside the search paths
 * (FIX456): the file t_outside.cfg stands one level above baseq2. A name
 * that begins with a '/' and one with a ':' stay below it, and what dir
 * lists there it lists as before.
 */
TEST(fs_dir_and_exec_stay_in_the_search_paths)
{
	static const char *const outside[] = {
		"../*", "../t_out*", "sub/../../*", "./../*", ".//../*", "/../*",
		"..\\*", "sub\\..\\..\\*", "../data/t_*", "..//*", "/data/t_*", ":t_*",
	};
	static const char *const inside[] = {
		"", "*", "*.cfg", "t_in*", "/t_in*", "./t_in*", "sub/*", "sub//t_in*", "..sub/*", "t_in..x*",
	};
	size_t i;

	FS_BuildGameSpecificSearchPath("");
	t_write_file("data/t_outside.cfg", "echo t_ran\n", 11);
	t_write_file("data/baseq2/t_inside.cfg", "", 0);
	t_write_file("data/baseq2/t_in..x", "", 0);
	t_write_file("data/baseq2/sub/t_inside", "", 0);
	t_write_file("data/baseq2/..sub/t_inside", "", 0);

	for (i = 0; i < sizeof(outside) / sizeof(outside[0]); i++)
	{
		t_console_reset();
		Cbuf_AddServerText(va("dir \"%s\"\n", outside[i]));
		Cbuf_Execute();

		if (strstr(t_console(), "t_outside"))
		{
			t_fail(__FILE__, __LINE__, "dir %s: \"%s\"", outside[i], t_console());
		}
	}

	for (i = 0; i < sizeof(inside) / sizeof(inside[0]); i++)
	{
		t_console_reset();
		Cbuf_AddServerText(va("dir %s\n", inside[i]));
		Cbuf_Execute();
		T_CONSOLE_HAS("\nt_in");
	}

	t_console_reset();
	Cbuf_AddServerText("exec ../t_outside.cfg\nexec sub/../../t_outside.cfg\nexec /../t_outside.cfg\n"
		"exec \"..\\t_outside.cfg\"\n");
	Cbuf_Execute();
	T_CHECK(!strstr(t_console(), "t_ran"));
	T_CHECK(!strstr(t_console(), "execing"));
	remove(va("%s/data/t_outside.cfg", t_tmpdir()));
}

/*
 * The CD track is joined onto "<path>/music/" by OGG_PlayTrack with
 * Q_fopen, past FS_FOpenFile. ogg.c is not linked into the suite, so
 * the check is the helper FS_TrackNameValid, which ogg.c calls first.
 */
TEST(fs_track_name)
{
	static const char *refused[] = {
		"../../x", "a/b", "a\\b", ".", "..", "", "../x", "x/..",
	};
	size_t i;

	for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
	{
		T_CHECK(!FS_TrackNameValid(refused[i]));
	}

	T_CHECK(!FS_TrackNameValid(NULL));
	T_CHECK(FS_TrackNameValid("track02"));
	T_CHECK(FS_TrackNameValid("02"));
	T_CHECK(FS_TrackNameValid("a..b.ogg"));
}

/* Children for the malformed paks: each switches to a mod whose pak0
   is broken, which ends the process. */
static void
switch_mod(void *arg)
{
	FS_BuildGameSpecificSearchPath((const char *)arg);
	printf("yq2test-child: mod %s loaded\n", (const char *)arg);
}

TEST(fs_malformed_paks)
{
	static const pakentry_t one[] = { { "a.txt", "a" } };
	byte hdr[12];
	char out[8192];
	t_text_t pin = {0};

	/* Not a pak at all. */
	t_write_file("data/t_bad_ident/pak0.pak", "NOTAPAK.....", 12);

	/* A directory with zero entries. */
	memcpy(hdr, "PACK", 4);
	put_le32(hdr + 4, 12);
	put_le32(hdr + 8, 0);
	t_write_file("data/t_bad_empty/pak0.pak", hdr, 12);

	/* A directory shorter than one entry. */
	put_le32(hdr + 8, 63);
	t_write_file("data/t_bad_short/pak0.pak", hdr, 12);

	/* Negative directory length and offset. */
	put_le32(hdr + 8, -64);
	t_write_file("data/t_bad_neglen/pak0.pak", hdr, 12);
	put_le32(hdr + 4, -1);
	put_le32(hdr + 8, 64);
	t_write_file("data/t_bad_negofs/pak0.pak", hdr, 12);

	/* A good one, as the control. */
	write_pak("data/t_good/pak0.pak", one, 1);

	{
		static const char *mods[] = {
			"t_bad_ident", "t_bad_empty", "t_bad_short",
			"t_bad_neglen", "t_bad_negofs", "t_good"
		};
		size_t i;

		for (i = 0; i < sizeof(mods) / sizeof(mods[0]); i++)
		{
			int status = t_expect_exit(switch_mod, (void *)mods[i], out, sizeof(out));
			const char *err = strstr(out, "Error: ");
			const char *ok = strstr(out, "yq2test-child: ");

			t_text_printf(&pin, "%-13s exit %d: ", mods[i], status);

			if (err)
			{
				/* "Error: FS_LoadPAK: '<tmp>/data/<mod>/pak0.pak' ..." */
				const char *tmp = strstr(err, t_tmpdir());

				if (tmp)
				{
					t_text_printf(&pin, "%.*s<tmp>%.*s\n", (int)(tmp - err), err,
						(int)strcspn(tmp + strlen(t_tmpdir()), "\n"), tmp + strlen(t_tmpdir()));
				}
				else
				{
					t_text_printf(&pin, "%.*s\n", (int)strcspn(err, "\n"), err);
				}
			}
			else if (ok)
			{
				t_text_printf(&pin, "%.*s\n", (int)strcspn(ok, "\n"), ok);
			}
			else
			{
				t_text_printf(&pin, "no message\n");
			}
		}
	}

	t_pin("fs-malformed-paks", pin.data);
	t_text_free(&pin);
}

/*
 * Writes a pak byte for byte: size bytes of 'x', a header claiming a
 * directory at hofs of hlen bytes, and n identical directory entries
 * placed at dirpos. The header and the placement are independent so a
 * test can make them disagree with the file.
 */
static void
write_raw_pak(const char *relpath, int size, int dirpos, int hofs, int hlen,
	const char *name, int fpos, int flen, int n)
{
	byte *buf = malloc(size);
	int i;

	memset(buf, 'x', size);
	memcpy(buf, "PACK", 4);
	put_le32(buf + 4, hofs);
	put_le32(buf + 8, hlen);

	for (i = 0; i < n; i++)
	{
		byte *d = buf + dirpos + i * 64;

		memset(d, 0, 64);
		memcpy(d, name, strlen(name) < 56 ? strlen(name) : 56);
		put_le32(d + 56, fpos);
		put_le32(d + 60, flen);
	}

	t_write_file(relpath, buf, size);
	free(buf);
}

/* Number of open descriptors of this process. */
static int
open_fds(void)
{
	DIR *d = opendir("/dev/fd");
	int n = 0;

	T_REQUIRE(d != NULL);

	while (readdir(d))
	{
		n++;
	}

	closedir(d);
	return n;
}

/* Loads <mod>/pak0.pak; true when the pak was added. */
static qboolean
pak_accepted(const char *mod)
{
	t_console_reset();
	FS_BuildGameSpecificSearchPath(mod);
	return strstr(t_console(), "Added packfile") != NULL;
}

/*
 * What the pak loader bounds: the directory against the size of the
 * file (which bounds the entry count), and each entry against the size
 * of the pack.
 * A pak that fails one of these is skipped with a console line and its
 * handle closed. A short header and an empty directory still end the
 * process, as before.
 */
TEST(fs_pak_bounds)
{
	static const char *fatal_mods[] = { "t_pb_only_ident", "t_pb_dirlen0" };
	char out[8192];
	int base, i;
	byte hdr[12];

	/* Layout A: header, 8 data bytes, one directory entry at the end
	   of the file (size 84). */
	write_raw_pak("data/t_pb_good/pak0.pak", 84, 20, 20, 64, "a.txt", 12, 8, 1);
	T_CHECK(pak_accepted("t_pb_good"));
	T_EQ_STR(load("a.txt"), "xxxxxxxx");

	/* The directory ends exactly at the end of the file (the good
	   one), and one byte past it. */
	write_raw_pak("data/t_pb_dir_past/pak0.pak", 84, 20, 21, 64, "a.txt", 12, 8, 1);
	T_CHECK(!pak_accepted("t_pb_dir_past"));
	T_EQ_STR(load("a.txt"), "<missing>");

	/* A directory length that is not a whole number of entries, with
	   room in the file for it. */
	write_raw_pak("data/t_pb_dir_odd/pak0.pak", 85, 20, 20, 65, "a.txt", 12, 8, 1);
	T_CHECK(!pak_accepted("t_pb_dir_odd"));

	/* The entry-count limit and one past it: both load, the second with
	   the warning it always had. */
	write_raw_pak("data/t_pb_count_max/pak0.pak", 12 + 64 * MAX_FILES_IN_PACK,
		12, 12, 64 * MAX_FILES_IN_PACK, "f", 12, 0, MAX_FILES_IN_PACK);
	T_CHECK(pak_accepted("t_pb_count_max"));
	write_raw_pak("data/t_pb_count_over/pak0.pak", 12 + 64 * (MAX_FILES_IN_PACK + 1),
		12, 12, 64 * (MAX_FILES_IN_PACK + 1), "f", 12, 0, MAX_FILES_IN_PACK + 1);
	T_CHECK(pak_accepted("t_pb_count_over"));
	T_CONSOLE_HAS("has 4097 > 4096 files");

	/* Layout B: header, directory, 8 data bytes at the end (size 84).
	   An entry ending exactly at the end of the pack, and one byte
	   past it, by offset and by size. */
	write_raw_pak("data/t_pb_ent_end/pak0.pak", 84, 12, 12, 64, "a.txt", 76, 8, 1);
	T_CHECK(pak_accepted("t_pb_ent_end"));
	T_EQ_STR(load("a.txt"), "xxxxxxxx");
	write_raw_pak("data/t_pb_ent_ofs/pak0.pak", 84, 12, 12, 64, "a.txt", 77, 8, 1);
	T_CHECK(!pak_accepted("t_pb_ent_ofs"));
	write_raw_pak("data/t_pb_ent_len/pak0.pak", 84, 12, 12, 64, "a.txt", 76, 9, 1);
	T_CHECK(!pak_accepted("t_pb_ent_len"));

	/* Negative size and negative offset. */
	write_raw_pak("data/t_pb_ent_negsize/pak0.pak", 84, 12, 12, 64, "a.txt", 76, -1, 1);
	T_CHECK(!pak_accepted("t_pb_ent_negsize"));
	write_raw_pak("data/t_pb_ent_negofs/pak0.pak", 84, 12, 12, 64, "a.txt", -1, 8, 1);
	T_CHECK(!pak_accepted("t_pb_ent_negofs"));

	/* A name that fills its 56-byte field with no terminator. */
	write_raw_pak("data/t_pb_name/pak0.pak", 84, 12, 12, 64,
		"nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn", 76, 8, 1);
	T_CHECK(!pak_accepted("t_pb_name"));

	/* Every entry is checked, not only the first: two entries, the
	   first in bounds, the last ending one byte past the pack (140). */
	{
		byte two[140];

		memset(two, 'x', sizeof(two));
		memcpy(two, "PACK", 4);
		put_le32(two + 4, 12);
		put_le32(two + 8, 128);
		memset(two + 12, 0, 128);
		memcpy(two + 12, "a.txt", 5);
		put_le32(two + 12 + 56, 132);
		put_le32(two + 12 + 60, 8);
		memcpy(two + 76, "b.txt", 5);
		put_le32(two + 76 + 56, 133);
		put_le32(two + 76 + 60, 8);
		t_write_file("data/t_pb_ent_last/pak0.pak", two, sizeof(two));
		T_CHECK(!pak_accepted("t_pb_ent_last"));

		/* the same pak with the last entry ending exactly at 140 */
		put_le32(two + 76 + 56, 132);
		t_write_file("data/t_pb_ent_last_ok/pak0.pak", two, sizeof(two));
		T_CHECK(pak_accepted("t_pb_ent_last_ok"));
	}

	/* No descriptor stays open for a refused pak: the count after a
	   switch to a mod with refused paks equals the count after a
	   switch to a mod with none. */
	t_write_file("data/t_pb_nopak/readme.txt", "x", 1);
	FS_BuildGameSpecificSearchPath("t_pb_nopak");
	base = open_fds();
	for (i = 0; i < 40; i++)
	{
		FS_BuildGameSpecificSearchPath("t_pb_dir_past");
		FS_BuildGameSpecificSearchPath("t_pb_ent_len");
	}
	FS_BuildGameSpecificSearchPath("t_pb_nopak");
	T_EQ_INT(open_fds(), base);

	/* A header with only the identifier, and a directory of length 0,
	   end the process with the "too short" error. */
	t_write_file("data/t_pb_only_ident/pak0.pak", "PACK", 4);
	memcpy(hdr, "PACK", 4);
	put_le32(hdr + 4, 12);
	put_le32(hdr + 8, 0);
	t_write_file("data/t_pb_dirlen0/pak0.pak", hdr, 12);

	for (i = 0; i < 2; i++)
	{
		int status = t_expect_exit(switch_mod, (void *)fatal_mods[i], out, sizeof(out));

		T_CHECK(status != 0);
		T_CHECK(strstr(out, "is too short") != NULL);
	}
}

/* The pure bounds the loader decides with (src/common/filesystem.c). */
qboolean FS_PakDirectoryInBounds(long long packSize, int dirofs, int dirlen);
qboolean FS_PakEntryInBounds(long long packSize, int offset, int size);
qboolean FS_PakNameTerminated(const char *name, size_t fieldSize);

TEST(fs_pak_bound_functions)
{
	char name[56];

	/* Directory: ends exactly at the end, one past, one before. */
	T_CHECK(FS_PakDirectoryInBounds(84, 20, 64));
	T_CHECK(!FS_PakDirectoryInBounds(84, 21, 64));
	T_CHECK(FS_PakDirectoryInBounds(85, 20, 64));
	/* Offset at the end of the file with nothing after it, and past it. */
	T_CHECK(!FS_PakDirectoryInBounds(84, 84, 64));
	T_CHECK(!FS_PakDirectoryInBounds(84, 85, 64));
	/* Length: zero, negative, not a multiple of the entry size. */
	T_CHECK(!FS_PakDirectoryInBounds(1000, 12, 0));
	T_CHECK(!FS_PakDirectoryInBounds(1000, 12, -64));
	T_CHECK(!FS_PakDirectoryInBounds(1000, 12, 63));
	T_CHECK(!FS_PakDirectoryInBounds(1000, 12, 65));
	T_CHECK(!FS_PakDirectoryInBounds(1000, -1, 64));
	/* Offset 0 is a legal value. */
	T_CHECK(FS_PakDirectoryInBounds(64, 0, 64));
	T_CHECK(!FS_PakDirectoryInBounds(-1, 0, 64));
	/* No count limit beyond the file size, and an offset plus length that
	   would wrap an int. */
	T_CHECK(FS_PakDirectoryInBounds(1 << 20, 12, 64 * MAX_FILES_IN_PACK));
	T_CHECK(FS_PakDirectoryInBounds(1 << 20, 12, 64 * (MAX_FILES_IN_PACK + 1)));
	T_CHECK(!FS_PakDirectoryInBounds(0x7fffffffLL, 0x7fffffc0, 64 * 4097));
	T_CHECK(!FS_PakDirectoryInBounds(0x7fffffffLL, 0x7fffffff, 64));

	/* Entry: ends exactly at the end, one past, by offset and length. */
	T_CHECK(FS_PakEntryInBounds(84, 76, 8));
	T_CHECK(!FS_PakEntryInBounds(84, 77, 8));
	T_CHECK(!FS_PakEntryInBounds(84, 76, 9));
	T_CHECK(FS_PakEntryInBounds(84, 84, 0));
	T_CHECK(!FS_PakEntryInBounds(84, 85, 0));
	T_CHECK(FS_PakEntryInBounds(84, 0, 0));
	T_CHECK(!FS_PakEntryInBounds(84, -1, 8));
	T_CHECK(!FS_PakEntryInBounds(84, 76, -1));
	T_CHECK(!FS_PakEntryInBounds(-1, 0, 0));
	T_CHECK(!FS_PakEntryInBounds(0x7fffffffLL, 0x7fffffff, 1));
	T_CHECK(FS_PakEntryInBounds(0x7fffffffLL, 0x7ffffffe, 1));

	/* Name: terminator in the last byte, and none. */
	memset(name, 'n', sizeof(name));
	T_CHECK(!FS_PakNameTerminated(name, sizeof(name)));
	name[sizeof(name) - 1] = '\0';
	T_CHECK(FS_PakNameTerminated(name, sizeof(name)));
	name[0] = '\0';
	T_CHECK(FS_PakNameTerminated(name, sizeof(name)));
}

/*
 * The sandbox home directory (iOS: <HOME>/Documents/). The composing
 * helper has no platform condition and runs here; the home directory
 * the engine uses is switched with sys_sandbox_home.
 */
TEST(fs_sandbox_home_dir)
{
	char out[MAX_OSPATH];
	char home[MAX_OSPATH];
	char tight[MAX_OSPATH];
	/* "/Documents/" is 11 bytes and the terminator one more */
	size_t longest = MAX_OSPATH - 1 - 11;

	T_CHECK(Sys_SandboxHomeDir("/c/x", out, sizeof(out)));
	T_EQ_STR(out, "/c/x/Documents/");

	memset(out, 'x', sizeof(out));
	T_CHECK(!Sys_SandboxHomeDir("", out, sizeof(out)));
	T_EQ_STR(out, "");
	memset(out, 'x', sizeof(out));
	T_CHECK(!Sys_SandboxHomeDir(NULL, out, sizeof(out)));
	T_EQ_STR(out, "");
	T_CHECK(!Sys_SandboxHomeDir("/c/x", NULL, sizeof(out)));
	T_CHECK(!Sys_SandboxHomeDir("/c/x", out, 0));

	/* The longest HOME that fits, and one byte more. */
	memset(home, 'h', sizeof(home));
	home[0] = '/';
	home[longest] = '\0';
	T_CHECK(Sys_SandboxHomeDir(home, out, sizeof(out)));
	T_EQ_INT((int)strlen(out), MAX_OSPATH - 1);
	T_CHECK(strcmp(out + longest, "/Documents/") == 0);
	home[longest] = 'h';
	home[longest + 1] = '\0';
	memset(out, 'x', sizeof(out));
	T_CHECK(!Sys_SandboxHomeDir(home, out, sizeof(out)));
	T_EQ_STR(out, "");

	/* The same bound for a short buffer: "/c/x/Documents/" is 15 bytes. */
	T_CHECK(Sys_SandboxHomeDir("/c/x", tight, 16));
	T_CHECK(!Sys_SandboxHomeDir("/c/x", tight, 15));
}

/*
 * Fills Sys_GetHomeDir's cache in this process, as an earlier caller
 * would, with the home <tmp>/<name> in the given mode, and puts HOME
 * and the mode back.
 */
static void
fill_home_cache(const char *name, qboolean sandbox)
{
	char path[MAX_OSPATH], oldhome[MAX_OSPATH];
	const char *env = getenv("HOME");
	const char *xenv = getenv("XDG_DATA_HOME");
	char oldxdg[MAX_OSPATH];

	snprintf(oldhome, sizeof(oldhome), "%s", env ? env : "");
	snprintf(oldxdg, sizeof(oldxdg), "%s", xenv ? xenv : "");
	Sys_ForgetHomeDir();
	snprintf(path, sizeof(path), "%s/%s", t_tmpdir(), name);
	mkdir(path, 0755);
	snprintf(path, sizeof(path), "%s/%s", t_tmpdir(), name);
	setenv("HOME", path, 1);
	unsetenv("XDG_DATA_HOME");
	sys_sandbox_home = sandbox;
	T_CHECK(Sys_GetHomeDir() != NULL);
	sys_sandbox_home = false;

	if (env)
	{
		setenv("HOME", oldhome, 1);
	}
	else
	{
		unsetenv("HOME");
	}

	if (xenv)
	{
		setenv("XDG_DATA_HOME", oldxdg, 1);
	}
	else
	{
		unsetenv("XDG_DATA_HOME");
	}
}

static void
sandbox_child(void *arg)
{
	char path[MAX_OSPATH];
	FILE *f;
	void *buf;

	(void)arg;
	snprintf(path, sizeof(path), "%s/sandbox", t_tmpdir());
	setenv("HOME", path, 1);
	Sys_ForgetHomeDir();

	/* Start over with the home directory in the search path. */
	FS_ShutdownFilesystem();
	is_portable = false;
	sys_sandbox_home = true;
	FS_InitFilesystem();

	T_CHECK(FS_LoadFile("pics/colormap.pcx", &buf) > 0);
	FS_FreeFile(buf);

	snprintf(path, sizeof(path), "%s/sandbox/Documents/baseq2", t_tmpdir());
	T_EQ_STR(FS_Gamedir(), path);

	/* Nothing is written but under the test's own tree. */
	snprintf(path, sizeof(path), "%s/", t_tmpdir());
	T_CHECK(strncmp(FS_Gamedir(), path, strlen(path)) == 0);

	if (strncmp(FS_Gamedir(), path, strlen(path)) != 0)
	{
		return;
	}

	/* What the engine writes lands next to the paks. */
	snprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());
	FS_CreatePath(path);
	f = Q_fopen(path, "w");
	T_CHECK(f != NULL);

	if (f)
	{
		fputs("seta x 1\n", f);
		fclose(f);
	}

	printf("home=%s\n", Sys_GetHomeDir());
}

TEST(fs_sandbox_documents)
{
	static const pakentry_t pak0[] = {
		{ "pics/colormap.pcx", "colormap" },
	};
	char out[1024], path[MAX_OSPATH];
	struct stat sb;
	int status;

	write_pak("sandbox/Documents/baseq2/pak0.pak", pak0, 1);

	/* An earlier caller has filled Sys_GetHomeDir's cache with another
	   home in the same mode: the child clears it (Sys_ForgetHomeDir). */
	fill_home_cache("prefill", true);

	status = t_expect_exit(sandbox_child, NULL, out, sizeof(out));
	T_EQ_INT(status, 0);

	snprintf(path, sizeof(path), "home=%s/sandbox/Documents/\n", t_tmpdir());
	T_CHECK(strstr(out, path) != NULL);

	snprintf(path, sizeof(path), "%s/sandbox/Documents/baseq2/config.cfg", t_tmpdir());
	T_CHECK(stat(path, &sb) == 0 && sb.st_size == 9);

	/* The parent process never left the macOS rules. */
	T_CHECK(!sys_sandbox_home);
}

static void
plain_home_child(void *arg)
{
	char home[MAX_OSPATH], docs[MAX_OSPATH];
	const char *dir;
	struct stat sb;

	(void)arg;
	snprintf(home, sizeof(home), "%s/plainhome", t_tmpdir());
	mkdir(home, 0755);
	setenv("HOME", home, 1);

	/* Another Quake II's folders are there, and XDG_DATA_HOME is set. */
	t_write_file("plainhome/.yq2/.keep", "", 0);
	t_write_file("plainhome/.local/share/YamagiQ2/.keep", "", 0);
	setenv("XDG_DATA_HOME", va("%s/.local/share", home), 1);
	sys_sandbox_home = false;
	Sys_ForgetHomeDir();

	/* The macOS rules: one folder under HOME, never Documents. */
	dir = Sys_GetHomeDir();
	T_CHECK(dir != NULL);

	if (dir == NULL)
	{
		return;
	}

	snprintf(docs, sizeof(docs), "%s/", home);
	T_CHECK(strncmp(dir, docs, strlen(docs)) == 0);
	T_EQ_STR(dir + strlen(docs), T_HOME_FOLDER "/");
	T_CHECK(dir[strlen(dir) - 1] == '/');
	T_CHECK(stat(dir, &sb) == 0 && S_ISDIR(sb.st_mode));
	printf("plain=%s\n", dir);
}

/*
 * The non-sandbox branch of Sys_GetHomeDir (the macOS rules): the home
 * directory is under HOME and is not Documents, nor where another Quake II
 * keeps its files.
 */
TEST(fs_plain_home_dir)
{
	char out[1024], want[MAX_OSPATH];
	int status;

	/* The cache holds the same home in the sandbox mode: the child clears it. */
	fill_home_cache("plainhome", true);
	status = t_expect_exit(plain_home_child, NULL, out, sizeof(out));
	T_EQ_INT(status, 0);
	snprintf(want, sizeof(want), "plain=%s/plainhome/", t_tmpdir());
	T_CHECK(strstr(out, want) != NULL);
	T_CHECK(strstr(out, "/Documents") == NULL);
}

static void
home_change_child(void *arg)
{
	char first[MAX_OSPATH], h[MAX_OSPATH];
	const char *d;
	int i;

	(void)arg;

	for (i = 1; i <= 2; i++)
	{
		snprintf(h, sizeof(h), "%s/hc%d", t_tmpdir(), i);
		mkdir(h, 0755);
	}

	snprintf(h, sizeof(h), "%s/hc1", t_tmpdir());
	setenv("HOME", h, 1);
	unsetenv("XDG_DATA_HOME");
	sys_sandbox_home = false;
	Sys_ForgetHomeDir();
	d = Sys_GetHomeDir();
	T_CHECK(d != NULL);

	if (d == NULL)
	{
		return;
	}

	snprintf(first, sizeof(first), "%s", d);

	/* The console's "setenv HOME <dir>", which a server can send. */
	snprintf(h, sizeof(h), "%s/hc2", t_tmpdir());
	setenv("HOME", h, 1);
	d = Sys_GetHomeDir();
	T_CHECK(d != NULL && strcmp(first, d) == 0);

	/* The other mode does not move it either. */
	sys_sandbox_home = true;
	d = Sys_GetHomeDir();
	T_CHECK(d != NULL && strcmp(first, d) == 0);
}

/*
 * The home directory is built once: a later change of HOME (the
 * "setenv" console command) leaves it where it was.
 */
TEST(fs_home_dir_ignores_later_home)
{
	char out[2048];
	int status = t_expect_exit(home_change_child, NULL, out, sizeof(out));

	T_EQ_INT(status, 0);
}

TEST(fs_missing_data_message)
{
	char out[2048], wrong[MAX_OSPATH], dir[MAX_OSPATH];
	static const pakentry_t pak0[] = {
		{ "pics/colormap.pcx", "c" },
	};

	/* The iOS text; the macOS one is in test_datadir.c. */
	sys_sandbox_home = true;

	/* Nothing in the directory, and no directory at all. */
	snprintf(dir, sizeof(dir), "%s/msg_none", t_tmpdir());
	t_write_file("msg_none/.keep", "", 0);
	Sys_MissingDataMessage(dir, out, sizeof(out));
	T_CHECK(strstr(out, "pak0.pak") != NULL);
	T_CHECK(strstr(out, "Files > On My iPhone (or iPad) > Quake II > baseq2") != NULL);
	T_CHECK(strstr(out, "renamed") == NULL);
	T_CHECK(!Sys_PakCaseMismatch(dir, wrong, sizeof(wrong)));
	T_CHECK(!Sys_PakCaseMismatch("/nonexistent/t_dir", wrong, sizeof(wrong)));

	/* No home directory (VID_CheckGameData's fallback): the plain message.
	   This cannot fail if the NULL guard in vid.c is reverted: vid.c is
	   not linked into the suite (it needs SDL). What it holds is the
	   message function's own NULL handling, which the guard relies on. */
	T_CHECK(!Sys_PakCaseMismatch(NULL, wrong, sizeof(wrong)));
	Sys_MissingDataMessage(NULL, out, sizeof(out));
	T_CHECK(strstr(out, "pak0.pak") != NULL);
	T_CHECK(strstr(out, "renamed") == NULL);

	/* A pak in the wrong case and no correct one. */
	snprintf(dir, sizeof(dir), "%s/msg_upper", t_tmpdir());
	t_write_file("msg_upper/PAK0.PAK", "x", 1);
	t_write_file("msg_upper/readme.txt", "x", 1);
	T_CHECK(Sys_PakCaseMismatch(dir, wrong, sizeof(wrong)));
	T_EQ_STR(wrong, "PAK0.PAK");
	Sys_MissingDataMessage(dir, out, sizeof(out));
	T_CHECK(strstr(out, "PAK0.PAK must be renamed") != NULL);

	/* Mixed case and a two digit number count; a letter for a number
	   and a longer number do not. */
	snprintf(dir, sizeof(dir), "%s/msg_mixed", t_tmpdir());
	t_write_file("msg_mixed/Pak12.pak", "x", 1);
	T_CHECK(Sys_PakCaseMismatch(dir, wrong, sizeof(wrong)));
	T_EQ_STR(wrong, "Pak12.pak");
	snprintf(dir, sizeof(dir), "%s/msg_other", t_tmpdir());
	t_write_file("msg_other/PAKX.PAK", "x", 1);
	t_write_file("msg_other/PAK123.PAK", "x", 1);
	t_write_file("msg_other/PAK.PAK", "x", 1);
	T_CHECK(!Sys_PakCaseMismatch(dir, wrong, sizeof(wrong)));

	/* A correct pak0.pak is not reported. */
	write_pak("msg_ok/pak0.pak", pak0, 1);
	snprintf(dir, sizeof(dir), "%s/msg_ok", t_tmpdir());
	T_CHECK(!Sys_PakCaseMismatch(dir, wrong, sizeof(wrong)));
	T_EQ_STR(wrong, "");

	sys_sandbox_home = false;
}

/*
 * condump and record build "<gamedir>/<arg>.ext" from a console
 * argument. FS_SafeRelativeName is the gate in front of both (FIX154).
 * The control half shows what the unchecked construction did: a ".."
 * argument opened a file outside the game directory, since FS_CreatePath
 * refuses ".." but Q_fopen does not.
 */
TEST(fs_safe_relative_name)
{
	char gamedir[MAX_OSPATH];
	char path[MAX_OSPATH];
	FILE *f;

	T_CHECK(FS_SafeRelativeName("dump"));
	T_CHECK(FS_SafeRelativeName("sub/dump"));
	T_CHECK(FS_SafeRelativeName("my.demo"));
	T_CHECK(!FS_SafeRelativeName(""));
	T_CHECK(!FS_SafeRelativeName(".."));
	T_CHECK(!FS_SafeRelativeName("../x"));
	T_CHECK(!FS_SafeRelativeName("a/../x"));
	T_CHECK(!FS_SafeRelativeName("a..b"));
	T_CHECK(!FS_SafeRelativeName("/etc/x"));
	T_CHECK(!FS_SafeRelativeName(".hidden"));
	T_CHECK(!FS_SafeRelativeName("c:x"));
	T_CHECK(!FS_SafeRelativeName("a\\b"));

	/* Control: the unchecked construction escapes the game directory. */
	Com_sprintf(gamedir, sizeof(gamedir), "%s/fix154/game", t_tmpdir());
	FS_CreatePath(va("%s/x", gamedir));
	t_write_file("fix154/game/keep", "k", 1);
	Com_sprintf(path, sizeof(path), "%s/%s.txt", gamedir, "../escaped");
	f = Q_fopen(path, "w");
	T_CHECK(f != NULL);
	if (f)
	{
		fclose(f);
	}
	Com_sprintf(path, sizeof(path), "%s/fix154/escaped.txt", t_tmpdir());
	T_CHECK(access(path, F_OK) == 0);
}

/* The kind of a file goes by the directory in which FS_FOpenFile looks for
   it (FIX537). */
TEST(fs_download_kind)
{
	static const struct
	{
		const char *name;
		dlkind_t kind;
	} table[] = {
		{ "maps/a.bsp", DL_MAP },
		{ "env/a.tga", DL_MAPART },
		{ "textures/a.wal", DL_MAPART },
		{ "models/a.md2", DL_MODEL },
		{ "sprites/a.sp2", DL_MODEL },
		{ "players/a.pcx", DL_PLAYER },
		{ "sound/a.wav", DL_SOUND },
		{ "pics/a.pcx", DL_OTHER },
		{ "MAPS/a.bsp", DL_MAP },
		{ "/maps/a.bsp", DL_MAP },
		{ "./maps/a.bsp", DL_MAP },
		{ ".//./maps//a.bsp", DL_MAP },
		{ "maps", DL_MAP },
		{ "ma\xc3\xa9/a.bsp", DL_UNSURE },
		{ "pics/\xc3\xa9.pcx", DL_OTHER },
		{ "map/a.bsp", DL_OTHER },
		{ "mapss/a.bsp", DL_OTHER },
		{ ".maps/a.bsp", DL_OTHER },
		{ "a/maps/a.bsp", DL_OTHER },
		{ "", DL_OTHER },
		{ ".", DL_OTHER },
		{ "/", DL_OTHER },
	};
	size_t i;

	for (i = 0; i < ARRLEN(table); i++)
	{
		dlkind_t kind = FS_DownloadKind(table[i].name);

		if (kind != table[i].kind)
		{
			t_fail(__FILE__, __LINE__, "\"%s\": kind %d, want %d",
				table[i].name, (int)kind, (int)table[i].kind);
		}
	}
}
