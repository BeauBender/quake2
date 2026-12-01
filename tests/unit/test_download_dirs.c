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
 * The directories of a download (FIX262): CL_ParseDownload makes those of
 * a name the server chose. One that cannot be made refuses the download,
 * leaves nothing behind, and the next download and the precache go on.
 *
 * =======================================================================
 */

#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/client/header/client.h"

void CL_ParseDownload(void);

/* cl_parse.c's and collision.c's */
extern int precache_check, precache_tex, precache_model_skin;
extern byte *precache_model;
extern int numtexinfo;
extern mapsurface_t map_surfaces[];

/* filesystem.c's write directory */
extern char fs_gamedir[MAX_OSPATH];

#define DLD_REFUSED "its directory could not be made"

static byte dld_netbuf[MAX_MSGLEN], dld_svbuf[64];

/* the write directory is dir below the scratch directory */
static void
dld_game(const char *dir)
{
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	SZ_Init(&cls.netchan.message, dld_netbuf, sizeof(dld_netbuf));
	cl_nodownload_list = Cvar_Get("cl_nodownload_list", "", 0);
	Cvar_Set("cl_nodownload_list", "");
	snprintf(fs_gamedir, MAX_OSPATH, "%s/%s", t_tmpdir(), dir);
}

static void
dld_done(void)
{
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	precache_check = 0;
	FS_BuildGameSpecificSearchPath("");
}

/* what is at name in the write directory: 'd', 'l', 'f', or '-' */
static int
dld_kind(const char *name)
{
	struct stat st;

	if (lstat(va("%s/%s", FS_Gamedir(), name), &st) != 0)
	{
		return '-';
	}

	return S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : 'f';
}

static void
dld_file(const char *name)
{
	FILE *f = fopen(va("%s/%s", FS_Gamedir(), name), "wb");

	T_REQUIRE(f != NULL);
	fclose(f);
}

/* the server's one answer to a request: the whole file, "abc" */
static void
dld_answer(void)
{
	SZ_Init(&net_message, dld_svbuf, sizeof(dld_svbuf));
	MSG_WriteShort(&net_message, 3);
	MSG_WriteByte(&net_message, 100);
	SZ_Write(&net_message, "abc", 3);
	MSG_BeginReading(&net_message);
	CL_ParseDownload();
	T_EQ_INT(net_message.readcount, net_message.cursize);
	T_CHECK(cls.download == NULL);
}

static void
dld_run(const char *name)
{
	char fn[MAX_OSPATH];

	Q_strlcpy(fn, name, sizeof(fn));
	SZ_Clear(&cls.netchan.message);
	t_console_reset();
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_answer();
}

/* refused with one line, and the next download is written */
static void
dld_refused(const char *name)
{
	const char *at;

	dld_run(name);
	at = strstr(t_console(), DLD_REFUSED);
	T_CHECK(at != NULL);

	if (at)
	{
		T_CHECK(strstr(at + 1, DLD_REFUSED) == NULL);
		T_CHECK(strstr(t_console(), "Failed to open") == NULL);
		at = strchr(at, '\n');
		T_CHECK(at && !at[1]);
	}

	dld_run("sound/fix262/next.wav");
	T_EQ_INT(dld_kind("sound/fix262/next.wav"), 'f');
	T_EQ_INT(dld_kind("sound/fix262/next.tmp"), '-');
}

TEST(download_dirs_file_refused)
{
	t_write_file("dldfile/textures/f", "keep", 4);
	dld_game("dldfile");
	dld_refused("textures/f/a.wal");
	dld_refused("textures/f/b/a.wal");
	T_EQ_INT(dld_kind("textures/f"), 'f');
	dld_done();
}

TEST(download_dirs_unwritable_refused)
{
	t_write_file("dldro/textures/.keep", "", 0);
	dld_game("dldro");
	T_EQ_INT(chmod(va("%s/textures", FS_Gamedir()), 0555), 0);

	/* a user no mode bit stops (root): nothing to show */
	if (access(va("%s/textures", FS_Gamedir()), W_OK) != 0)
	{
		dld_refused("textures/a/a.wal");
		T_EQ_INT(dld_kind("textures/a"), '-');
	}

	T_EQ_INT(chmod(va("%s/textures", FS_Gamedir()), 0755), 0);
	dld_done();
}

TEST(download_dirs_dangling_link_refused)
{
	struct stat st;

	t_write_file("dlddang/.keep", "", 0);
	dld_game("dlddang");
	T_EQ_INT(symlink("../dlddang_none", va("%s/textures", FS_Gamedir())), 0);
	dld_refused("textures/a/a.wal");
	T_EQ_INT(dld_kind("textures"), 'l');
	T_CHECK(lstat(va("%s/dlddang_none", t_tmpdir()), &st) != 0);
	dld_done();
}

/* a link to a file is a file */
TEST(download_dirs_link_to_file_refused)
{
	t_write_file("dldlf/f", "keep", 4);
	dld_game("dldlf");
	T_EQ_INT(symlink("f", va("%s/textures", FS_Gamedir())), 0);
	dld_refused("textures/a.wal");
	T_EQ_INT(dld_kind("textures"), 'l');
	dld_done();
}

/* a player's linked textures/: downloads land in it, new directories too */
TEST(download_dirs_link_to_dir_works)
{
	t_write_file("dldlink/.keep", "", 0);
	t_write_file("dldlink_out/.keep", "", 0);
	dld_game("dldlink");
	T_EQ_INT(symlink("../dldlink_out", va("%s/textures", FS_Gamedir())), 0);
	dld_run("textures/a.wal");
	dld_run("textures/n/m/b.wal");
	T_EQ_INT(dld_kind("textures"), 'l');
	T_EQ_INT(dld_kind("../dldlink_out/a.wal"), 'f');
	T_EQ_INT(dld_kind("../dldlink_out/n/m/b.wal"), 'f');
	dld_done();
}

/* the write directory, and the one it is in, are not there yet */
TEST(download_dirs_write_directory_made)
{
	dld_game("dldnone/.yq2/mod");
	dld_run("textures/a/a.wal");
	T_EQ_INT(dld_kind("textures/a/a.wal"), 'f');
	dld_done();
}

/* the write directory itself is a link to a directory */
TEST(download_dirs_write_directory_link_works)
{
	t_write_file("dldbase_out/.keep", "", 0);
	T_EQ_INT(symlink("dldbase_out", va("%s/dldbase", t_tmpdir())), 0);
	dld_game("dldbase");
	dld_run("textures/a/a.wal");
	T_EQ_INT(dld_kind("textures/a/a.wal"), 'f');
	dld_done();
}

/* or cannot be made: a file is where the one it is in goes */
TEST(download_dirs_write_directory_file_refused)
{
	t_write_file("dldbasef", "", 0);
	dld_game("dldbasef/mod");
	dld_run("textures/a/a.wal");
	T_CONSOLE_HAS(DLD_REFUSED);
	dld_done();
}

/* names the old step took and the checked maker does not: they stay */
TEST(download_dirs_odd_names_work)
{
	t_write_file("dldodd/textures/.keep", "", 0);
	dld_game("dldodd");
	dld_run("textures//b//b.wal");
	T_EQ_INT(dld_kind("textures/b/b.wal"), 'f');
	dld_run("textures/b\\c/c.wal");
	T_EQ_INT(dld_kind("textures/b/c/c.wal"), 'f');

	/* a ".." in the player's own write directory */
	dld_game("dldodd/../dldodd");
	dld_run("textures/a.wal");
	T_EQ_INT(dld_kind("textures/a.wal"), 'f');
	dld_done();
}

/* a write directory that is not there, below a "..", is made by no one */
TEST(download_dirs_dotdot_refused)
{
	t_write_file("dlddot/.keep", "", 0);
	dld_game("dlddot/../dlddot_none");
	dld_run("textures/a/a.wal");
	dld_game("dlddot_none");
	T_EQ_INT(dld_kind("."), '-');
	dld_done();
}

/* what was made before the directory step failed is gone */
TEST(download_dirs_refusal_leaves_nothing)
{
	char name[600], longname[301];

	memset(longname, 'n', sizeof(longname) - 1);
	longname[sizeof(longname) - 1] = '\0';
	t_write_file("dldundo/textures/.keep", "", 0);
	dld_game("dldundo");
	snprintf(name, sizeof(name), "textures/a/b/%s/a.wal", longname);
	dld_refused(name);
	T_EQ_INT(dld_kind("textures/a"), '-');
	T_EQ_INT(dld_kind("textures"), 'd');
	dld_done();
}

/* and when the open after it fails; the "//" must not stop the undo */
TEST(download_dirs_open_failure_leaves_nothing)
{
	char name[600], longname[301];

	memset(longname, 'n', sizeof(longname) - 1);
	longname[sizeof(longname) - 1] = '\0';
	t_write_file("dldopen/textures/.keep", "", 0);
	dld_game("dldopen");
	snprintf(name, sizeof(name), "textures/c/e//d/%s.wal", longname);
	dld_run(name);
	T_CONSOLE_HAS("Failed to open");
	T_EQ_INT(dld_kind("textures/c"), '-');
	T_EQ_INT(dld_kind("textures"), 'd');

	/* and the write directory, when this download made it */
	dld_game("dldopen_new/mod");
	snprintf(name, sizeof(name), "textures/c/%s.wal", longname);
	dld_run(name);
	dld_game("dldopen_new");
	T_EQ_INT(dld_kind("."), '-');
	dld_done();
}

/* ---- the precache: every file is asked for once, then "begin" ---- */

/* the next request of the client, or "" */
static const char *
dld_request(void)
{
	static char req[MAX_STRING_CHARS];

	req[0] = '\0';
	MSG_BeginReading(&cls.netchan.message);

	if (MSG_ReadByte(&cls.netchan.message) == clc_stringcmd)
	{
		Q_strlcpy(req, MSG_ReadString(&cls.netchan.message), sizeof(req));
	}

	SZ_Clear(&cls.netchan.message);

	return req;
}

/* a level with one model, six skies in two formats and two textures,
   each of them below a file where its directory goes */
static void
dld_level(const char *dir)
{
	unsigned checksum;

	t_write_file(va("%s/.keep", dir), "", 0);
	dld_game(dir);
	dld_file("models");
	dld_file("env");
	dld_file("textures");
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_maps", "1");
	Cvar_Set("allow_download_models", "1");
	Cvar_Set("allow_download_players", "1");
	Cvar_Set("allow_download_sounds", "1");
	cls.state = ca_connected;
	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix262/a.md2");
	strcpy(cl.configstrings[CS_SKY], "fix262/");

	/* no map: the checksum is then the last loaded one's */
	CM_LoadMap("", true, &checksum);
	CM_LoadMap("", true, &checksum);
	snprintf(cl.configstrings[CS_MAPCHECKSUM], MAX_QPATH, "%i", (int)checksum);
	numtexinfo = 2;
	strcpy(map_surfaces[0].rname, "fix262/a");
	strcpy(map_surfaces[1].rname, "fix262/b");
}

static void
dld_precache(void)
{
	precache_check = CS_MODELS;
	precache_model = NULL;
	precache_model_skin = 0;
	SZ_Clear(&cls.netchan.message);
	CL_RequestNextDownload();
}

/* answers the requests; returns how many there were before "begin", or
   a negative number when it does not come */
static int
dld_play(char *last, size_t lastlen)
{
	int n;

	for (n = 0; n < 40; n++)
	{
		const char *req = dld_request();

		if (!strncmp(req, "begin ", 6))
		{
			return n;
		}

		if (strncmp(req, "download ", 9) != 0)
		{
			return -2;
		}

		Q_strlcpy(last, req, lastlen);
		dld_answer();
	}

	return -1;
}

TEST(download_dirs_precache_finishes)
{
	char last[MAX_OSPATH] = "";

	dld_level("dldpre");
	dld_precache();
	T_EQ_INT(dld_play(last, sizeof(last)), 15);
	T_EQ_STR(last, "download textures/fix262/b.wal");
	T_EQ_INT(dld_kind("models"), 'f');
	T_EQ_INT(dld_kind("env"), 'f');
	T_EQ_INT(dld_kind("textures"), 'f');
	numtexinfo = 0;
	dld_done();
}

/* a precache that ends in the middle does not shorten the next one */
TEST(download_dirs_precache_starts_over)
{
	char last[MAX_OSPATH] = "";
	int i;

	dld_level("dldpre2");
	dld_precache();

	for (i = 0; i < 3; i++)
	{
		T_CHECK(!strncmp(dld_request(), "download ", 9));
		dld_answer();
	}

	dld_precache();
	T_EQ_INT(dld_play(last, sizeof(last)), 15);
	T_EQ_STR(last, "download textures/fix262/b.wal");
	numtexinfo = 0;
	dld_done();
}
