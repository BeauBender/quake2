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
void CL_ForgetDownloads(void);
void Z_Stats_f(void);

/* cl_parse.c's and collision.c's */
extern int precache_check, precache_tex, precache_model_skin;
extern byte *precache_model;
extern int numtexinfo;
extern mapsurface_t map_surfaces[];

/* filesystem.c's write directory */
extern char fs_gamedir[MAX_OSPATH];

#define DLD_REFUSED "its directory could not be made"
#define DLE_RENAME "failed to rename.\n"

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

	/* the write directory is not searched: it would not be asked for twice */
	CL_ForgetDownloads();
	dld_run("sound/fix262/next.wav");
	T_EQ_INT(dld_kind("sound/fix262/next.wav"), 'f');
	T_EQ_INT(dld_kind("sound/fix262/next.wav.tmp"), '-');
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

static void
dld_allow(void)
{
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_maps", "1");
	Cvar_Set("allow_download_models", "1");
	Cvar_Set("allow_download_players", "1");
	Cvar_Set("allow_download_sounds", "1");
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
	dld_allow();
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

/* ---- the end of a download (FIX263) ---- */

/* the server's answer to a request, size bytes of "abcdef" or -1 */
static void
dld_chunk(int size, int percent)
{
	SZ_Init(&net_message, dld_svbuf, sizeof(dld_svbuf));
	MSG_WriteShort(&net_message, size);
	MSG_WriteByte(&net_message, percent);

	if (size > 0)
	{
		SZ_Write(&net_message, "abcdef", size);
	}

	MSG_BeginReading(&net_message);
	CL_ParseDownload();
	T_EQ_INT(net_message.readcount, net_message.cursize);
}

static int
dld_count(const char *text, const char *what)
{
	int n = 0;

	while ((text = strstr(text, what)) != NULL)
	{
		text += strlen(what);
		n++;
	}

	return n;
}

/* a name whose last component is too long for a file: so is its temporary
   name, the whole name plus ".tmp" (FIX268), and the open is refused */
static char *
dld_longname(const char *start)
{
	static char name[600];
	size_t len = strlen(start);

	memset(name, 'n', sizeof(name));
	memcpy(name, start, len);
	strcpy(name + len + 300, ".wal");

	return name;
}

/* a directory where the final name goes: the check for a file there does
   not open it (Q_fopen takes regular files only), and the rename onto it
   fails. Before FIX268 a last component too long for a file made the rename
   alone fail; the temporary name is now that name plus ".tmp", next to it,
   so the open fails first and this is the trigger. The directory the
   download is in is there before it starts */
static void
dle_trap(const char *name)
{
	FS_CreatePath(va("%s/%s/x", FS_Gamedir(), name));
	T_EQ_INT(dld_kind(name), 'd');
}

TEST(download_end_rename_failure)
{
	const char *at;

	t_write_file("dleren/textures/a/b/.keep", "", 0);
	dld_game("dleren");
	dle_trap("textures/a/b/x.wal");
	dld_run("textures/a/b/x.wal");
	at = strstr(t_console(), "failed to rename.\n");
	T_CHECK(at && !at[strlen("failed to rename.\n")]);
	T_EQ_INT(dld_count(t_console(), "failed to rename."), 1);
	T_EQ_INT(dld_kind("textures/a/b/x.wal.tmp"), '-');
	T_EQ_INT(dld_kind("textures/a/b/x.wal"), 'd');
	T_EQ_INT(dld_kind("textures/a/b"), 'd');

	dld_run("sound/fix263/next.wav");
	T_EQ_INT(dld_kind("sound/fix263/next.wav"), 'f');
	dld_done();
}

/* more than one chunk, and a resumed download */
TEST(download_end_rename_failure_chunks)
{
	char fn[] = "textures/k/b/x.wal";

	t_write_file("dlechunk/textures/k/b/.keep", "", 0);
	dld_game("dlechunk");
	dle_trap("textures/k/b/x.wal");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_chunk(3, 50);
	T_EQ_INT(dld_kind("textures/k/b/x.wal.tmp"), 'f');
	t_console_reset();
	dld_chunk(3, 100);
	T_CHECK(cls.download == NULL);
	T_EQ_INT(dld_count(t_console(), DLE_RENAME), 1);
	T_EQ_INT(dld_kind("textures/k/b/x.wal.tmp"), '-');
	T_EQ_INT(dld_kind("textures/k/b"), 'd');

	t_write_file("dlechunk/textures/r/x.wal.tmp", "ab", 2);
	dle_trap("textures/r/x.wal");
	dld_run("textures/r/x.wal");
	T_CONSOLE_HAS("Resuming");
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/r/x.wal.tmp"), '-');
	T_EQ_INT(dld_kind("textures/r"), 'd');
	dld_done();
}

/* the names changed under the download: the new one's file stays */
TEST(download_end_removes_its_own)
{
	char fn[] = "textures/a/a.wal";

	t_write_file("dleown/textures/b/b.wal.tmp", "keep", 4);
	dld_game("dleown");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_chunk(3, 50);
	Cmd_TokenizeString("download textures/b/b.wal", false);
	CL_Download_f();
	T_EQ_STR(cls.downloadtempname, "textures/b/b.wal.tmp");
	dld_chunk(3, 100);
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/b/b.wal.tmp"), 'f');
	T_EQ_INT(dld_kind("textures/a"), '-');

	/* resumed, and its own final name is there at the end */
	t_write_file("dleown/textures/c/c.wal.tmp", "ab", 2);
	t_write_file("dleown/textures/d/d.wal.tmp", "keep", 4);
	strcpy(fn, "textures/c/c.wal");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_file("textures/c/c.wal");
	Q_strlcpy(cls.downloadname, "textures/d/d.wal", sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, "textures/d/d.wal.tmp", sizeof(cls.downloadtempname));
	dld_chunk(3, 100);
	T_CONSOLE_HAS("textures/c/c.wal already exists");
	T_EQ_INT(dld_kind("textures/d/d.wal.tmp"), 'f');
	T_EQ_INT(dld_kind("textures/c/c.wal.tmp"), '-');
	dld_done();
}

/* a download that was interrupted goes on where it was */
TEST(download_end_resume_works)
{
	char fn[] = "textures/a/a.wal", got[16] = "";
	FILE *f;

	t_write_file("dleres/.keep", "", 0);
	dld_game("dleres");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_chunk(3, 50);
	T_REQUIRE(cls.download != NULL);

	/* as CL_Disconnect and svc_reconnect do */
	fclose(cls.download);
	cls.download = NULL;
	T_EQ_INT(dld_kind("textures/a/a.wal.tmp"), 'f');

	/* another download's rename fails in between */
	dle_trap("textures/a/x.wal");
	dld_run("textures/a/x.wal");
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/a/a.wal.tmp"), 'f');

	SZ_Clear(&cls.netchan.message);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	MSG_BeginReading(&cls.netchan.message);
	MSG_ReadByte(&cls.netchan.message);
	T_EQ_STR(MSG_ReadString(&cls.netchan.message), "download textures/a/a.wal 3");
	dld_chunk(2, 100);
	f = fopen(va("%s/textures/a/a.wal", FS_Gamedir()), "rb");
	T_REQUIRE(f != NULL);
	T_EQ_INT((int)fread(got, 1, sizeof(got) - 1, f), 5);
	T_EQ_STR(got, "abcab");
	fclose(f);
	dld_done();
}

/* installed, with no refusal and no failed rename, and neither its
   temporary name nor the one before FIX268 (cut at the first '.') is left */
static void
dle_installed(const char *name, const char *oldtemp)
{
	char temp[MAX_OSPATH];

	snprintf(temp, sizeof(temp), "%s.tmp", name);
	dld_run(name);
	T_EQ_INT(dld_count(t_console(), DLE_RENAME), 0);
	T_EQ_INT(dld_count(t_console(), DLD_REFUSED), 0);
	T_EQ_INT(dld_kind(name), 'f');
	T_EQ_INT(dld_kind(temp), '-');
	T_EQ_INT(dld_kind(oldtemp), '-');
}

/* a '.' in a directory's name: the temporary name is next to the final
   one, not cut at that '.' (FIX268). A final directory that is there
   works, a link to one too */
TEST(download_end_final_directory_there)
{
	t_write_file("dlefin/textures/a.d/b/.keep", "", 0);
	t_write_file("dlefin/textures/plain/.keep", "", 0);
	t_write_file("dlefin_out/.keep", "", 0);
	dld_game("dlefin");
	dld_run("textures/plain/c.wal");
	T_EQ_INT(dld_kind("textures/plain/c.wal"), 'f');
	T_EQ_INT(dld_kind("textures/plain/c.wal.tmp"), '-');
	dld_run("textures/a.d/c.wal");
	T_EQ_INT(dld_kind("textures/a.d/c.wal"), 'f');
	dld_run("textures/a.d/b/c.wal");
	T_EQ_INT(dld_kind("textures/a.d/b/c.wal"), 'f');
	T_EQ_INT(dld_kind("textures/a.d/b/c.wal.tmp"), '-');
	T_EQ_INT(dld_kind("textures/a.tmp"), '-');

	T_EQ_INT(symlink("../../dlefin_out", va("%s/textures/l.d", FS_Gamedir())), 0);
	dld_run("textures/l.d/c.wal");
	T_EQ_INT(dld_kind("textures/l.d"), 'l');
	T_EQ_INT(dld_kind("../dlefin_out/c.wal"), 'f');
	T_EQ_INT(dld_kind("../dlefin_out/c.wal.tmp"), '-');
	T_EQ_INT(dld_kind("textures/l.tmp"), '-');
	dld_done();
}

/* one that is not there: the temporary name is in it (FIX268), so the
   checked maker makes it, unless its name has a '.', which is refused and
   nothing made (FIX268 review: a server must not make game.dylib/ or
   config.cfg/). Below one with a '.' that is there, a plain one is made; a
   file or a dangling link where it goes is refused by that maker. Before
   FIX268 the temporary name ended at the '.', in another directory, and the
   rename failed. A final directory that went away under the download is
   download_end_shared_directory */
TEST(download_end_final_directory_absent)
{
	t_write_file("dleabs/textures/e.d/.keep", "", 0);
	t_write_file("dleabs_out/.keep", "", 0);
	dld_game("dleabs");
	dld_refused("d.d/a.wal");
	T_EQ_INT(dld_kind("d.d"), '-');
	T_EQ_INT(dld_kind("d.tmp"), '-');
	dld_refused("d.d/b/a.wal");
	T_EQ_INT(dld_kind("d.d"), '-');
	dld_refused("made/below/d.d/a.wal");
	T_EQ_INT(dld_kind("made"), '-');
	T_EQ_INT(dld_kind("made/below/d.tmp"), '-');

	/* below one that is there, without and with a '.' */
	dle_installed("textures/e.d/g/a.wal", "textures/e.tmp");
	dld_refused("textures/e.d/f.d/a.wal");
	T_EQ_INT(dld_kind("textures/e.d/f.d"), '-');
	dld_refused("textures/e.d/h/f.d/a.wal");
	T_EQ_INT(dld_kind("textures/e.d/h"), '-');
	T_EQ_INT(dld_kind("textures/e.d"), 'd');

	/* below a link to a directory: made where it leads, as for any name */
	T_EQ_INT(symlink("../../dleabs_out", va("%s/textures/l.d", FS_Gamedir())), 0);
	dld_run("textures/l.d/n/a.wal");
	T_EQ_INT(dld_kind("textures/l.d"), 'l');
	T_EQ_INT(dld_kind("../dleabs_out/n/a.wal"), 'f');
	T_EQ_INT(dld_kind("../dleabs_out/n/a.wal.tmp"), '-');
	T_EQ_INT(dld_kind("textures/l.tmp"), '-');

	/* a file and a dangling link where it goes */
	dld_file("textures/f.d");
	dld_refused("textures/f.d/a.wal");
	T_EQ_INT(dld_kind("textures/f.d"), 'f');
	T_EQ_INT(dld_kind("textures/f.tmp"), '-');
	T_EQ_INT(symlink("../../dleabs_none", va("%s/textures/g.d", FS_Gamedir())), 0);
	dld_refused("textures/g.d/a.wal");
	T_EQ_INT(dld_kind("textures/g.d"), 'l');
	T_EQ_INT(dld_kind("textures/g.tmp"), '-');
	dld_game("dleabs_none");
	T_EQ_INT(dld_kind("."), '-');
	dld_done();
}

/* a directory named like a file the engine opens, made by a server's
   download (FIX268 review): game.dylib/ would make Sys_GetGameAPI fail
   every time, config.cfg/ stop the config being written, pak9.pak/ sit
   where paks are mounted. Each is refused with one line and nothing is
   made. Mutant: the '.' rule in FS_MakeDirs removed */
TEST(download_dirs_dotted_refused)
{
	t_write_file("dlddot/.keep", "", 0);
	dld_game("dlddot");
	dld_refused("game.dylib/x.wal");
	T_EQ_INT(dld_kind("game.dylib"), '-');
	dld_refused("config.cfg/x.wal");
	T_EQ_INT(dld_kind("config.cfg"), '-');
	dld_refused("pak9.pak/x.wal");
	T_EQ_INT(dld_kind("pak9.pak"), '-');
	dld_done();
}

/* one with a '.' that is there is used, as before FIX268 (an installed
   players/male.v2/, say). Mutant: the rule refusing a dotted name whether
   or not it is there */
TEST(download_dirs_dotted_there_works)
{
	t_write_file("dlddotok/players/male.v2/.keep", "", 0);
	dld_game("dlddotok");
	dle_installed("players/male.v2/x.wal", "players/male.tmp");
	dld_done();
}

/* both names share their directories (FIX268: whatever the name), so the
   final one is absent only when it went away under the download: it is not
   made again, and a file there instead is the same failure */
TEST(download_end_shared_directory)
{
	char fn[] = "textures/a/a.wal";
	int i;

	t_write_file("dleshare/textures/.keep", "", 0);
	dld_game("dleshare");

	for (i = 0; i < 2; i++)
	{
		CL_ForgetDownloads();
		T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
		dld_chunk(3, 50);
		T_EQ_INT(unlink(va("%s/textures/a/a.wal.tmp", FS_Gamedir())), 0);
		T_EQ_INT(rmdir(va("%s/textures/a", FS_Gamedir())), 0);

		if (i)
		{
			dld_file("textures/a");
		}

		t_console_reset();
		dld_chunk(3, 100);
		T_EQ_INT(dld_count(t_console(), DLE_RENAME), 1);
		T_EQ_INT(dld_count(t_console(), DLD_REFUSED), 0);
		T_EQ_INT(dld_kind("textures/a"), i ? 'f' : '-');
		T_EQ_INT(dld_kind("textures"), 'd');
		T_EQ_INT(CL_CheckOrDownloadFile(fn), true);
	}

	dld_done();
}

/* ---- the precache when downloads end badly ---- */

static char dle_log[8192];

/* a level of count textures (fix262/a, b, ...) that a search finds the
   downloads of; with missing, the answer before its first was a "-1" */
static void
dle_level(const char *name, int count, int missing)
{
	char path[MAX_OSPATH], dir[MAX_QPATH];
	int i;

	/* name can be va()'s */
	Q_strlcpy(dir, name, sizeof(dir));
	snprintf(path, sizeof(path), "data/%s", dir);
	dld_level(path);
	cls.state = ca_disconnected;
	unlink(va("%s/models", FS_Gamedir()));
	unlink(va("%s/env", FS_Gamedir()));
	unlink(va("%s/textures", FS_Gamedir()));
	FS_BuildGameSpecificSearchPath(dir);

	/* that ran a config another test may have written */
	dld_allow();
	snprintf(fs_gamedir, MAX_OSPATH, "%s/%s", t_tmpdir(), path);
	dld_run("sound/fix263/a.wav");
	T_CHECK(FS_FileExists("sound/fix263/a.wav"));

	if (missing)
	{
		dld_chunk(-1, 0);
	}

	for (i = 0; i < count; i++)
	{
		snprintf(map_surfaces[i].rname, sizeof(map_surfaces[i].rname),
			"fix262/%c", 'a' + i);
	}

	numtexinfo = count;
	cls.state = ca_connected;

	/* as the last level's texture stage left it */
	precache_tex = numtexinfo;
}

/* answers the requests that start with what, or all, with size and logs
   them; true when what is followed by another download, all by "begin" */
static int
dle_play(const char *what, int size)
{
	int n;

	dle_log[0] = '\0';

	for (n = 0; n < 80; n++)
	{
		int at = cls.netchan.message.cursize;
		const char *req = dld_request();

		if (!strncmp(req, "begin ", 6))
		{
			return !what;
		}

		if (strncmp(req, "download ", 9) != 0)
		{
			return 0;
		}

		if (what && strncmp(req, what, strlen(what)) != 0)
		{
			/* not answered yet */
			cls.netchan.message.cursize = at;
			return 1;
		}

		Q_strlcat(dle_log, req, sizeof(dle_log));
		Q_strlcat(dle_log, "\n", sizeof(dle_log));
		dld_chunk(size, size < 0 ? 0 : 100);
	}

	return 0;
}

static void
dle_skies_asked(void)
{
	static const char *suf[6] = {"rt", "bk", "lf", "ft", "up", "dn"};
	int i;

	for (i = 0; i < 12; i++)
	{
		T_CHECK(strstr(dle_log, va("download env/fix262/%s.%s\n", suf[i / 2],
			(i & 1) ? "pcx" : "tga")) != NULL);
	}
}

static void
dle_textures_asked(void)
{
	int i;

	for (i = 0; i < numtexinfo; i++)
	{
		T_CHECK(strstr(dle_log, va("download textures/%s.wal\n",
			map_surfaces[i].rname)) != NULL);
	}
}

static void
dle_end(void)
{
	numtexinfo = 0;
	dld_done();
}

/* "-1" to everything: every sky and texture is still asked for; a texture
   that is named twice is not asked for twice */
TEST(download_end_missing_drops_nothing)
{
	int i;

	for (i = 0; i < 2; i++)
	{
		dle_level(va("dlemiss%i", i), 5, i);
		strcpy(map_surfaces[2].rname, "fix262/a");
		strcpy(map_surfaces[3].rname, "fix262/b");
		dld_precache();
		T_CHECK(dle_play(NULL, -1));
		dle_skies_asked();
		dle_textures_asked();
		T_EQ_INT(dld_count(dle_log, "textures/fix262/a.wal"), 1);
		T_EQ_INT(dld_count(dle_log, "textures/fix262/b.wal"), 1);

		/* at most one is asked for twice: the stage starts over once */
		T_CHECK(dld_count(dle_log, "\n") <= 1 + 12 + 1 + 3);

		/* and in the next precache all of them are */
		dld_precache();
		T_CHECK(dle_play(NULL, -1));
		dle_skies_asked();
		dle_textures_asked();
		dle_end();
	}
}

/* only the textures are missing: the stage starts over once or not at all,
   and goes on after the second "-1" */
TEST(download_end_missing_texture_stage)
{
	int i;

	for (i = 0; i < 2; i++)
	{
		dle_level(va("dletex%i", i), 4, 0);
		dld_precache();
		T_CHECK(dle_play("download models/", 3));
		T_CHECK(dle_play("download env/", 3));
		dle_skies_asked();

		if (i)
		{
			dld_chunk(-1, 0);
		}

		T_CHECK(dle_play(NULL, -1));
		dle_textures_asked();
		T_CHECK(dld_count(dle_log, "\n") <= 5);
		dle_end();
	}
}

/* a refusal has set the flag, then "-1" to every texture */
TEST(download_end_missing_after_refusal)
{
	dle_level("dleref", 4, 0);
	dld_file("env");
	dld_precache();
	T_CHECK(dle_play("download models/", 3));
	T_CHECK(dle_play("download env/", 3));
	dle_skies_asked();
	T_CHECK(dle_play(NULL, -1));
	T_EQ_STR(dle_log,
		"download textures/fix262/a.wal\ndownload textures/fix262/b.wal\n"
		"download textures/fix262/c.wal\ndownload textures/fix262/d.wal\n");
	dle_end();
}

/* "-1" before the sky stage neither skips it nor a file of its own */
TEST(download_end_missing_before_sky)
{
	int i;

	for (i = 0; i < 2; i++)
	{
		dle_level(va("dleearly%i", i), 2, i);
		strcpy(cl.configstrings[CS_MODELS + 3], "models/fix263/b.md2");
		strcpy(cl.configstrings[CS_SOUNDS + 1], "fix263/b.wav");
		strcpy(cl.configstrings[CS_SOUNDS + 2], "fix263/c.wav");
		strcpy(cl.configstrings[CS_SOUNDS + 3], "fix263/d.wav");
		dld_precache();
		T_CHECK(dle_play("download models/", -1));
		T_EQ_INT(dld_count(dle_log, "\n"), 2);
		T_CHECK(dle_play("download sound/", -1));
		T_EQ_INT(dld_count(dle_log, "\n"), 3);
		T_CHECK(dle_play(NULL, 3));
		dle_skies_asked();
		dle_textures_asked();
		dle_end();
	}
}

/* the last file of the last player slot is asked for at ENV_CNT: neither
   "-1" to it nor its refusal skips the sky and texture stages */
static void
dle_last_skin(const char *dir, int missing, int size)
{
	dle_level(dir, 2, missing);
	strcpy(cl.configstrings[CS_PLAYERSKINS + MAX_CLIENTS - 1], "x\\fix263/skin");

	if (size > 0)
	{
		dld_file("players");
	}

	dld_precache();
	T_CHECK(dle_play("download models/", size));
	t_console_reset();
	T_CHECK(dle_play("download players/", size));
	T_EQ_INT(dld_count(dle_log, "\n"), 5);
	T_CHECK(strstr(dle_log, "download players/fix263/skin_i.pcx\n") != NULL);
	T_EQ_INT(dld_count(t_console(), DLD_REFUSED), size > 0 ? 5 : 0);
	T_CHECK(dle_play(NULL, 3));
	dle_skies_asked();
	dle_textures_asked();
	dle_end();
}

TEST(download_end_last_skin_refused)
{
	dle_last_skin("dleskin", 0, 3);
}

TEST(download_end_last_skin_missing)
{
	dle_last_skin("dleskin0", 0, -1);
	dle_last_skin("dleskin1", 1, -1);
}

/* a rename that fails, in three stages: the file is asked for once,
   wherever in this precache it is named again */
TEST(download_end_rename_failure_once)
{
	static const char *bad[3] = {"models/fix262/a.md2",
		"env/fix262/rt.tga", "textures/fix262/a.wal"};
	int i, shown;

	dle_level("dleonce", 4, 0);

	/* a directory that cannot be opened is where the file goes */
	for (i = 0; i < 3; i++)
	{
		FS_CreatePath(va("%s/%s/x", FS_Gamedir(), bad[i]));
		T_EQ_INT(chmod(va("%s/%s", FS_Gamedir(), bad[i]), 0), 0);
	}

	/* a user no mode bit stops (root): nothing to show */
	shown = access(va("%s/%s", FS_Gamedir(), bad[0]), R_OK) != 0;
	strcpy(cl.configstrings[CS_MODELS + 3], "models/fix262/a.md2");
	strcpy(map_surfaces[2].rname, "fix262/a");

	if (shown)
	{
		t_console_reset();
		dld_precache();
		T_CHECK(dle_play(NULL, 3));
		dle_skies_asked();
		dle_textures_asked();
		T_EQ_INT(dld_count(dle_log, "\n"), 1 + 12 + 3);
		T_EQ_INT(dld_count(t_console(), "failed to rename."), 3);
		T_EQ_INT(dld_kind("textures/fix262/a.wal.tmp"), '-');
		T_EQ_INT(dld_kind("textures/fix262/d.wal"), 'f');

		/* the next precache asks again, and so does the one after a
		   precache that was left in the middle */
		for (i = 0; i < 2; i++)
		{
			dld_precache();
			T_EQ_STR(dld_request(), "download models/fix262/a.md2");
			dld_chunk(3, 100);
			T_EQ_STR(dld_request(), "download env/fix262/rt.tga");
		}
	}

	for (i = 0; i < 3; i++)
	{
		chmod(va("%s/%s", FS_Gamedir(), bad[i]), 0755);
	}

	dle_end();
}

/* a final directory with a '.' in its name that is a file, absent, or
   there, in the same stages. The temporary name is in it (FIX268): the
   file and the absent one are refused by the checked maker (the absent one
   for its '.', FIX268 review) and each name asked for once; the one that is
   there gets every file, a sky's .tga and .pcx side by side (before FIX268
   every name below f.d/ was written to f.tmp, in the directory above, and
   the rename failed) */
TEST(download_end_final_refused_once)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		int ok = (i == 2);

		dle_level(va("dlefref%i", i), 3, 0);

		if (!i)
		{
			t_write_file("data/dlefref0/textures/f.d", "", 0);
			t_write_file("data/dlefref0/env/f.d", "", 0);
		}
		else if (ok)
		{
			t_write_file("data/dlefref2/textures/f.d/.keep", "", 0);
			t_write_file("data/dlefref2/env/f.d/.keep", "", 0);
		}

		strcpy(cl.configstrings[CS_SKY], "f.d/");
		strcpy(map_surfaces[0].rname, "f.d/a");
		strcpy(map_surfaces[2].rname, "f.d/a");
		t_console_reset();
		dld_precache();
		T_CHECK(dle_play(NULL, 3));
		T_EQ_INT(dld_count(dle_log, "download env/f.d/"), 12);
		T_EQ_INT(dld_count(dle_log, "download textures/f.d/a.wal"), 1);
		T_EQ_INT(dld_count(dle_log, "download textures/fix262/b.wal"), 1);
		T_EQ_INT(dld_count(t_console(), DLE_RENAME), 0);
		T_EQ_INT(dld_count(t_console(), DLD_REFUSED), ok ? 0 : 13);
		T_EQ_INT(dld_kind("textures/f.tmp"), '-');
		T_EQ_INT(dld_kind("textures/f.d"), ok ? 'd' : i ? '-' : 'f');
		T_EQ_INT(dld_kind("textures/f.d/a.wal"), ok ? 'f' : '-');
		T_EQ_INT(dld_kind("env/f.tmp"), '-');
		T_EQ_INT(dld_kind("env/f.d"), ok ? 'd' : i ? '-' : 'f');
		T_EQ_INT(dld_kind("env/f.d/rt.tga"), ok ? 'f' : '-');
		T_EQ_INT(dld_kind("env/f.d/rt.pcx"), ok ? 'f' : '-');
		T_EQ_INT(dld_kind("textures/fix262/b.wal"), 'f');
		dle_end();
	}
}

/* what one precache remembered ends with its "begin" */
TEST(download_end_begin_forgets)
{
	dle_level("dlebegin", 2, 0);
	dld_precache();
	T_EQ_INT(CL_CheckOrDownloadFile(dld_longname("textures/fix263/x.")), false);
	SZ_Clear(&cls.netchan.message);
	dld_chunk(3, 100);
	T_EQ_INT(CL_CheckOrDownloadFile(dld_longname("textures/fix263/x.")), true);
	T_CHECK(dle_play(NULL, 3));
	T_EQ_INT(CL_CheckOrDownloadFile(dld_longname("textures/fix263/x.")), false);
	dle_end();
}

/* a server that answers "-1" unasked, without end, is remembered once */
TEST(download_end_given_up_once)
{
	char stats[256] = "";
	int i;

	dle_level("dlegive", 2, 0);
	dld_precache();
	T_CHECK(dle_play("download models/", 3));
	T_CHECK(dle_play("download env/", 3));
	dld_chunk(-1, 0);

	/* not in a precache any more */
	cls.state = ca_active;

	for (i = 0; i < 20; i++)
	{
		dld_chunk(-1, 0);

		if (i == 3)
		{
			t_console_reset();
			Z_Stats_f();
			Q_strlcpy(stats, t_console(), sizeof(stats));
		}
	}

	t_console_reset();
	Z_Stats_f();
	T_EQ_STR(t_console(), stats);
	dle_end();
}

/* ---- what the review of FIX263 found ---- */

/* names the engine cannot look up (MAX_QPATH): written or there already,
   each is asked for once */
TEST(download_end_long_sky_once)
{
	char first[MAX_QPATH * 2];
	int i;

	for (i = 0; i < 2; i++)
	{
		dle_level(va("dlesky%i", i), 1, 0);
		memset(cl.configstrings[CS_SKY], 's', MAX_QPATH - 1);
		cl.configstrings[CS_SKY][MAX_QPATH - 1] = '\0';
		snprintf(first, sizeof(first), "env/%srt.tga", cl.configstrings[CS_SKY]);

		if (i)
		{
			FS_CreatePath(va("%s/env/x", FS_Gamedir()));
			dld_file(first);
		}

		t_console_reset();
		dld_precache();
		T_CHECK(dle_play(NULL, 3));
		T_EQ_INT(dld_count(dle_log, "download env/"), 12);
		T_EQ_INT(dld_count(t_console(), "already exists"), i ? 1 : 0);
		T_EQ_INT(dld_kind(first), 'f');
		dle_textures_asked();
		dle_end();
	}
}

/* answers every request with a chunk and a "-1", but the one for served
   (if any) whole at its try'th time; the requests before "begin" */
static int
dle_chunk_missing(const char *served, int try)
{
	int n, asked = 0;

	for (n = 0; n < 400; n++)
	{
		const char *req = dld_request();

		if (!strncmp(req, "begin ", 6))
		{
			return n;
		}

		if (strncmp(req, "download ", 9) != 0)
		{
			return 1000;
		}

		/* without the offset of a resumed one */
		Q_strlcat(dle_log, va("%.*s\n", (int)(9 + strcspn(req + 9, " ")), req),
			sizeof(dle_log));

		if (served && strstr(req, served) && (++asked == try))
		{
			dld_chunk(1, 100);
			continue;
		}

		dld_chunk(1, 50);
		T_EQ_STR(dld_request(), "nextdl");
		dld_chunk(-1, 0);
	}

	return 2000;
}

/* a partial chunk, then "-1", to everything: it ends, all are asked for */
TEST(download_end_chunk_then_missing)
{
	dle_level("dlecm", 3, 0);
	dld_precache();
	dle_log[0] = '\0';
	T_CHECK(dle_chunk_missing(NULL, 0) <= 2 + (12 + 3) * 8);
	dle_skies_asked();
	dle_textures_asked();
	dle_end();

	/* and a texture that comes after some of those is fetched */
	dle_level("dlecm2", 3, 0);
	dld_precache();
	dle_log[0] = '\0';
	T_CHECK(dle_chunk_missing("textures/fix262/b.wal", 8) <= 2 + (12 + 3) * 8);
	T_EQ_INT(dld_kind("textures/fix262/b.wal"), 'f');
	dle_end();
}

/* a name that is not asked for leaves the names of the one that is */
TEST(download_end_names_together)
{
	char bad[] = "textures/f/a.wal", good[] = "textures/a/a.wal";
	char *name;
	size_t room;

	t_write_file("dlenames/textures/f", "", 0);
	dld_game("dlenames");
	dld_run(bad);
	T_EQ_INT(CL_CheckOrDownloadFile(good), false);
	dld_chunk(3, 50);
	T_EQ_INT(CL_CheckOrDownloadFile(bad), true);
	T_EQ_STR(cls.downloadname, good);
	T_EQ_STR(cls.downloadtempname, "textures/a/a.wal.tmp");

	/* too long for a path */
	room = MAX_OSPATH - strlen(FS_Gamedir());
	name = malloc(room + 64);
	T_REQUIRE(name != NULL);
	memset(name, 'n', room + 63);
	memcpy(name, "textures/", 9);
	name[room] = '\0';
	T_EQ_INT(CL_CheckOrDownloadFile(name), true);
	T_CONSOLE_HAS("too long");
	T_EQ_STR(cls.downloadname, good);
	T_EQ_STR(cls.downloadtempname, "textures/a/a.wal.tmp");
	free(name);
	dld_chunk(3, 100);
	T_EQ_INT(dld_kind("textures/a/a.wal"), 'f');
	dld_done();
}

/* the player's command, too: a token's length is bounded, so the write
   directory is what is long */
TEST(download_end_names_together_command)
{
	char dir[MAX_OSPATH];

	dld_game("dlenamesc");
	Q_strlcpy(dir, FS_Gamedir(), sizeof(dir));
	Q_strlcpy(cls.downloadname, "textures/a/a.wal", sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, "textures/a/a.wal.tmp", sizeof(cls.downloadtempname));
	memset(fs_gamedir, 'g', MAX_OSPATH - 8);
	fs_gamedir[MAX_OSPATH - 8] = '\0';
	Cmd_TokenizeString("download textures/b/b.wal", false);
	CL_Download_f();
	T_CONSOLE_HAS("too long");
	T_EQ_STR(cls.downloadname, "textures/a/a.wal");
	T_EQ_STR(cls.downloadtempname, "textures/a/a.wal.tmp");
	Q_strlcpy(fs_gamedir, dir, MAX_OSPATH);
	dld_done();
}

/* asks for name and takes one chunk of it */
static void
dle_begin(const char *name)
{
	char fn[MAX_OSPATH];

	Q_strlcpy(fn, name, sizeof(fn));
	SZ_Clear(&cls.netchan.message);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_chunk(1, 50);
	T_REQUIRE(cls.download != NULL);
}

/* the names in cls changed: what is remembered is the one that failed */
static void
dle_remembers(const char *start, int size)
{
	char fn[MAX_OSPATH], other[] = "textures/b/b.wal";

	Q_strlcpy(fn, start, sizeof(fn));
	Cmd_TokenizeString(va("download %s", other), false);
	CL_Download_f();
	dld_chunk(size, 100);
	T_CHECK(cls.download == NULL);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), true);
	T_EQ_INT(CL_CheckOrDownloadFile(other), false);
}

TEST(download_end_remembers_its_own)
{
	/* the names changed: each download is refused at its end */
	t_write_file("dlemine/textures/r/r.wal.tmp", "ab", 2);
	dld_game("dlemine");
	dle_begin("textures/a/a.wal");
	dle_remembers("textures/a/a.wal", 1);
	dle_begin("textures/r/r.wal");
	dle_remembers("textures/r/r.wal", 1);

	/* a "-1", when the stage no longer starts over */
	precache_check = CS_PLAYERSKINS + MAX_CLIENTS * 5 + 1;
	strcpy(cls.downloadname, "textures/z/z.wal");
	dld_chunk(-1, 0);
	dld_chunk(-1, 0);
	T_REQUIRE(cls.download == NULL);
	dle_begin("textures/c/c.wal");
	dle_remembers("textures/c/c.wal", -1);
	dld_done();
}

/* the file that is installed is the one the handle was opened for: not
   another name's temporary file, nor in another write directory */
TEST(download_end_installs_its_own)
{
	t_write_file("dleinst/textures/b/b.wal.tmp", "part", 4);
	t_write_file("dleinst2/textures/c/c.wal.tmp", "part", 4);
	dld_game("dleinst");
	dle_begin("textures/a/a.wal");
	Cmd_TokenizeString("download textures/b/b.wal", false);
	CL_Download_f();
	dld_chunk(1, 100);
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/b/b.wal"), '-');
	T_EQ_INT(dld_kind("textures/b/b.wal.tmp"), 'f');
	T_EQ_INT(dld_kind("textures/a"), '-');

	/* the write directory changed */
	dle_begin("textures/c/c.wal");
	snprintf(fs_gamedir, MAX_OSPATH, "%s/dleinst2", t_tmpdir());
	dld_chunk(1, 100);
	T_EQ_INT(dld_kind("textures/c/c.wal"), '-');
	T_EQ_INT(dld_kind("textures/c/c.wal.tmp"), 'f');
	dld_game("dleinst");
	T_EQ_INT(dld_kind("textures/c/c.wal"), 'f');
	T_EQ_INT(dld_kind("textures/c/c.wal.tmp"), '-');
	dld_done();
}

/* after "begin", before the first frame: a "-1" and the end of the
   player's own download ask for nothing and send no second "begin"; a new
   precache does */
TEST(download_end_after_begin)
{
	int i;

	dle_level("dleafter", 2, 0);
	dld_precache();
	T_CHECK(dle_play(NULL, -1));

	Cmd_TokenizeString("download textures/fix263/t.wal", false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "download textures/fix263/t.wal");
	dld_chunk(3, 50);
	T_EQ_STR(dld_request(), "nextdl");
	dld_chunk(3, 100);
	T_EQ_STR(dld_request(), "");
	T_EQ_INT(dld_kind("textures/fix263/t.wal"), 'f');

	for (i = 0; i < 4; i++)
	{
		dld_chunk(-1, 0);
		T_EQ_STR(dld_request(), "");
	}

	/* without downloads the stages are skipped, and what the "-1" answers
	   left is not cleared first: it ends at its "begin" too */
	Cvar_Set("allow_download", "0");
	dld_precache();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dld_chunk(-1, 0);
	T_EQ_STR(dld_request(), "");

	/* a map change */
	dld_allow();
	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix263/next.md2");
	dld_precache();
	T_EQ_STR(dld_request(), "download models/fix263/next.md2");
	dle_end();
}

/* the flag set by two "-1" answers to a name that is not the one the stages
   asked for (the player's own download): the texture stage goes on after
   the texture it asked for, it does not start over and ask for it again */
TEST(download_end_no_restart_after_flag)
{
	int i;

	dle_level("dlenorestart", 3, 0);
	dld_precache();
	T_CHECK(dle_play("download models/", 3));
	T_CHECK(dle_play("download env/", 3));
	T_EQ_STR(dld_request(), "download textures/fix262/a.wal");

	for (i = 0; i < 2; i++)
	{
		Cmd_TokenizeString("download textures/fix263/own.wal", false);
		CL_Download_f();
		T_EQ_STR(dld_request(), "download textures/fix263/own.wal");
		dld_chunk(-1, 0);

		if (!i)
		{
			/* the first "-1" starts the stage over: its texture again */
			T_EQ_STR(dld_request(), "download textures/fix262/a.wal");
		}
	}

	T_EQ_STR(dld_request(), "download textures/fix262/b.wal");
	dle_end();
}

/* a refusal at the open is remembered: named twice, asked for once */
TEST(download_end_open_refused_once)
{
	dle_level("dleopen1", 3, 0);
	dld_file("textures");
	strcpy(map_surfaces[2].rname, "fix262/a");
	dld_precache();
	T_CHECK(dle_play(NULL, 3));
	T_EQ_INT(dld_count(dle_log, "textures/fix262/a.wal"), 1);
	T_EQ_INT(dld_count(dle_log, "textures/fix262/b.wal"), 1);
	dle_end();
}

/* the list has an end: there nothing more is asked for, one line says so,
   and the precache goes on to "begin"; the next one asks again */
TEST(download_end_list_full)
{
	char fn[MAX_OSPATH], stats[256] = "";
	int i;

	dle_level("dlefull", 2, 0);
	dld_precache();
	dld_request();
	precache_check = CS_PLAYERSKINS + MAX_CLIENTS * 5 + 1;
	cls.state = ca_active;
	t_console_reset();

	for (i = 0; i < 40000; i++)
	{
		snprintf(cls.downloadname, sizeof(cls.downloadname), "%i.wal", i);
		dld_chunk(-1, 0);

		if (strstr(t_console(), "asking for no more"))
		{
			break;
		}

		t_console_reset();
	}

	/* what one precache can name fits */
	T_CHECK(i >= MAX_MAP_TEXINFO);
	T_CHECK(i < 40000);
	t_console_reset();
	Z_Stats_f();
	Q_strlcpy(stats, t_console(), sizeof(stats));
	strcpy(cls.downloadname, "another.wal");
	t_console_reset();
	dld_chunk(-1, 0);
	T_EQ_INT(dld_count(t_console(), "asking for no more"), 0);

	/* and the list did not grow */
	t_console_reset();
	Z_Stats_f();
	T_EQ_STR(t_console(), stats);

	/* none is forgotten, and no new one is asked for */
	strcpy(fn, "textures/x/0.wal");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), true);
	T_EQ_STR(cls.downloadname, "another.wal");
	cls.state = ca_connected;
	SZ_Clear(&cls.netchan.message);
	CL_RequestNextDownload();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dld_precache();
	T_EQ_STR(dld_request(), "download models/fix262/a.md2");
	dle_end();
}

/* the list is empty at the start of each test, whichever is first */
static void
dle_independent(void)
{
	t_write_file("dleind/textures/f", "", 0);
	dld_game("dleind");
	dld_run("textures/f/a.wal");
	T_CONSOLE_HAS(DLD_REFUSED);
	dld_done();
}

TEST(download_end_independent_a)
{
	dle_independent();
}

TEST(download_end_independent_b)
{
	dle_independent();
}

/* ---- the temporary name is the whole name plus ".tmp" (FIX268) ---- */

/* the bytes of name in the write directory, or "-" */
static const char *
dlt_read(const char *name)
{
	static char got[16];
	FILE *f = fopen(va("%s/%s", FS_Gamedir(), name), "rb");
	size_t n;

	if (!f)
	{
		return "-";
	}

	n = fread(got, 1, sizeof(got) - 1, f);
	got[n] = '\0';
	fclose(f);

	return got;
}

/* first is begun and interrupted, then second is asked for: it starts at
   its own beginning and is installed, first's partial file is untouched,
   and first then goes on where it was */
static void
dlt_apart(const char *dir, const char *first, const char *second)
{
	char fn[MAX_OSPATH], temp[MAX_OSPATH], want[MAX_OSPATH + 16];

	t_write_file(va("%s/.keep", dir), "", 0);
	dld_game(dir);
	snprintf(temp, sizeof(temp), "%s.tmp", first);
	dle_begin(first);

	/* as CL_Disconnect and svc_reconnect do */
	fclose(cls.download);
	cls.download = NULL;
	T_EQ_STR(dlt_read(temp), "a");

	Q_strlcpy(fn, second, sizeof(fn));
	SZ_Clear(&cls.netchan.message);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	snprintf(want, sizeof(want), "download %s", second);
	T_EQ_STR(dld_request(), want);
	dld_answer();
	T_EQ_STR(dlt_read(second), "abc");
	T_EQ_STR(dlt_read(temp), "a");

	Q_strlcpy(fn, first, sizeof(fn));
	SZ_Clear(&cls.netchan.message);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	snprintf(want, sizeof(want), "download %s 1", first);
	T_EQ_STR(dld_request(), want);
	dld_chunk(2, 100);
	T_CHECK(cls.download == NULL);
	T_EQ_STR(dlt_read(first), "aab");
	T_EQ_STR(dlt_read(temp), "-");
	dld_done();
}

/* (a) two names in a directory with a '.' in its name. Mutant: the
   temporary name built with COM_StripExtension again (both are
   textures/a.tmp, and the second resumes the first's byte) */
TEST(download_temp_dotted_directory)
{
	/* there before: a missing one with a '.' is not made (FIX268 review) */
	t_write_file("dltdot/textures/a.b/.keep", "", 0);
	dlt_apart("dltdot", "textures/a.b/x.wal", "textures/a.b/y.wal");
}

/* (b) a sky's two formats, which the sky stage asks for one after the
   other. Mutant: the name cut at the first '.' of its last component
   (both are env/s_bk.tmp) */
TEST(download_temp_sky_formats)
{
	dlt_apart("dltsky", "env/s_bk.tga", "env/s_bk.pcx");
}

/* (c) two names that differ after a second '.'. Mutant: as for (b),
   both are maps/a.tmp */
TEST(download_temp_second_dot)
{
	dlt_apart("dltbsp", "maps/a.b.bsp", "maps/a.c.bsp");
}

/* (d) a partial file of the name is resumed at its length, and what comes
   is added to it. Mutant: the name looked for on resume is not the one
   the download is written to, or the "r+b" open becomes "wb" */
TEST(download_temp_resumes_own)
{
	char fn[] = "textures/r/r.wal";

	t_write_file("dltres/textures/r/r.wal.tmp", "ab", 2);
	dld_game("dltres");
	t_console_reset();
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	T_CONSOLE_HAS("Resuming");
	T_EQ_STR(cls.downloadtempname, "textures/r/r.wal.tmp");
	T_EQ_STR(dld_request(), "download textures/r/r.wal 2");
	dld_chunk(3, 100);
	T_CHECK(cls.download == NULL);
	T_EQ_STR(dlt_read("textures/r/r.wal"), "ababc");
	T_EQ_STR(dlt_read("textures/r/r.wal.tmp"), "-");
	dld_done();
}

/* (e) a partial file left under the name of the scheme before FIX268 is
   neither resumed nor removed: the download starts at its beginning.
   Mutant: the old name tried when the new one is not there */
TEST(download_temp_old_name_left)
{
	char fn[] = "textures/o/o.wal";

	t_write_file("dltold/textures/o/o.tmp", "zz", 2);
	dld_game("dltold");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	T_EQ_STR(dld_request(), "download textures/o/o.wal");
	dld_chunk(3, 100);
	T_CHECK(cls.download == NULL);
	T_EQ_STR(dlt_read("textures/o/o.wal"), "abc");
	T_EQ_STR(dlt_read("textures/o/o.tmp"), "zz");
	dld_done();
}

/* (f) a name that fits where its temporary name does not (the four bytes
   of ".tmp") is refused as too long, nothing is asked for, and the names
   of the download in progress are kept. Mutant: the result of the
   Q_strlcat in CL_DownloadTempName ignored. That mutant is equivalent at
   both callers: CL_DownloadFileName refuses the cut name too, since it is
   MAX_OSPATH - 1 bytes and the write directory goes before it. This pins
   what the player sees, not the check */
TEST(download_temp_too_long)
{
	static char name[MAX_OSPATH];
	int len;

	for (len = MAX_OSPATH - 4; len < MAX_OSPATH; len++)
	{
		dld_game("dltlong");
		Q_strlcpy(cls.downloadname, "textures/a/a.wal", sizeof(cls.downloadname));
		Q_strlcpy(cls.downloadtempname, "textures/a/a.wal.tmp", sizeof(cls.downloadtempname));
		memset(name, 'n', len);
		memcpy(name, "textures/", 9);
		name[len] = '\0';
		t_console_reset();
		T_EQ_INT(CL_CheckOrDownloadFile(name), true);
		T_CONSOLE_HAS("too long");
		T_EQ_INT(cls.netchan.message.cursize, 0);
		T_EQ_INT(cls.downloadnumber, 0);
		T_EQ_STR(cls.downloadname, "textures/a/a.wal");
		T_EQ_STR(cls.downloadtempname, "textures/a/a.wal.tmp");
	}

	dld_done();
}

/* (g) the server is asked for the final name, never the temporary one:
   the protocol is unchanged. Mutant: the request built from the
   temporary name */
TEST(download_temp_request_names_final)
{
	char fn[] = "maps/g.b.bsp";

	dld_game("dltreq");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	T_EQ_STR(dld_request(), "download maps/g.b.bsp");
	T_EQ_STR(cls.downloadname, "maps/g.b.bsp");
	T_EQ_STR(cls.downloadtempname, "maps/g.b.bsp.tmp");

	Cmd_TokenizeString("download sound/g.c/h.wav", false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "download sound/g.c/h.wav");
	T_EQ_STR(cls.downloadname, "sound/g.c/h.wav");
	T_EQ_STR(cls.downloadtempname, "sound/g.c/h.wav.tmp");
	dld_done();
}
