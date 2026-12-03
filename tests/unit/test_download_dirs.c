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
#include <fcntl.h>
#include <unistd.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "stub_client.h"

void CL_ParseDownload(void);
void CL_ForgetDownloads(void);
void CL_DownloadClear(void);
void CL_CheckDownloadWait(void);
void CL_CheckForResend(void);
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
	/* a new connection: nothing asked on the last one is in flight */
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	CL_DownloadClear();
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

/* What a Netchan_Transmit that moves cls.netchan.message out does to the
   channel's state (src/common/netchan.c: reliable_sequence flips), then a
   packet from the server that acknowledges it, read through
   CL_ParseServerMessage as CL_ReadPackets reads every accepted packet
   (FIX276). The message itself is left for the caller to empty. */
static void
dld_transmit(void)
{
	static byte ack[8];

	if (!cls.netchan.message.cursize)
	{
		return;
	}

	cls.netchan.outgoing_sequence++;
	cls.netchan.reliable_sequence ^= 1;
	cls.netchan.last_reliable_sequence = cls.netchan.outgoing_sequence;

	stub_client_cvars();
	SZ_Init(&net_message, ack, sizeof(ack));
	MSG_WriteByte(&net_message, svc_nop);
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
}

/* the next request of the client, or ""; it is sent */
static const char *
dld_request(void)
{
	static char req[MAX_STRING_CHARS];

	req[0] = '\0';
	dld_transmit();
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

/* on a new connection: a request these tests leave unanswered is not in
   flight (a precache during one, see FIX267 below) */
static void
dld_precache(void)
{
	CL_DownloadClear();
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

	/* the fourth is in flight: the precache waits for its answer, and
	   then starts over (FIX267) */
	T_CHECK(!strncmp(dld_request(), "download ", 9));
	CL_ResetPrecacheCheck();
	CL_RequestNextDownload();
	T_EQ_STR(dld_request(), "");
	dld_answer();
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

/* a name whose last component is too long for a file; its temporary name
   ends at the first '.' */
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

TEST(download_end_rename_failure)
{
	const char *at;

	t_write_file("dleren/textures/.keep", "", 0);
	dld_game("dleren");
	dld_run(dld_longname("textures/a/b/x."));
	at = strstr(t_console(), "failed to rename.\n");
	T_CHECK(at && !at[strlen("failed to rename.\n")]);
	T_EQ_INT(dld_count(t_console(), "failed to rename."), 1);
	T_EQ_INT(dld_kind("textures/a/b/x.tmp"), '-');
	T_EQ_INT(dld_kind("textures/a"), '-');
	T_EQ_INT(dld_kind("textures"), 'd');

	dld_run("sound/fix263/next.wav");
	T_EQ_INT(dld_kind("sound/fix263/next.wav"), 'f');
	dld_done();
}

/* more than one chunk, and a resumed download, which made no directory */
TEST(download_end_rename_failure_chunks)
{
	t_write_file("dlechunk/textures/.keep", "", 0);
	dld_game("dlechunk");
	T_EQ_INT(CL_CheckOrDownloadFile(dld_longname("textures/k/b/x.")), false);
	dld_chunk(3, 50);
	T_EQ_INT(dld_kind("textures/k/b/x.tmp"), 'f');
	dld_chunk(3, 100);
	T_CHECK(cls.download == NULL);
	T_EQ_INT(dld_kind("textures/k"), '-');

	t_write_file("dlechunk/textures/r/x.tmp", "ab", 2);
	dld_run(dld_longname("textures/r/x."));
	T_CONSOLE_HAS("Resuming");
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/r/x.tmp"), '-');
	T_EQ_INT(dld_kind("textures/r"), 'd');
	dld_done();
}

/* the names changed under the download: the new one's file stays */
TEST(download_end_removes_its_own)
{
	char fn[] = "textures/a/a.wal";

	t_write_file("dleown/textures/b/b.tmp", "keep", 4);
	dld_game("dleown");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_chunk(3, 50);

	/* as a typed download did before FIX267 refused one in flight */
	Q_strlcpy(cls.downloadname, dld_longname("textures/b/b."), sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, "textures/b/b.tmp", sizeof(cls.downloadtempname));
	dld_chunk(3, 100);
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/b/b.tmp"), 'f');
	T_EQ_INT(dld_kind("textures/a"), '-');

	/* resumed, and its own final name is there at the end */
	t_write_file("dleown/textures/c/c.tmp", "ab", 2);
	t_write_file("dleown/textures/d/d.tmp", "keep", 4);
	strcpy(fn, "textures/c/c.wal");
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_file("textures/c/c.wal");
	Q_strlcpy(cls.downloadname, "textures/d/d.wal", sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, "textures/d/d.tmp", sizeof(cls.downloadtempname));
	dld_chunk(3, 100);
	T_CONSOLE_HAS("textures/c/c.wal already exists");
	T_EQ_INT(dld_kind("textures/d/d.tmp"), 'f');
	T_EQ_INT(dld_kind("textures/c/c.tmp"), '-');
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
	CL_DownloadClear();
	T_EQ_INT(dld_kind("textures/a/a.tmp"), 'f');

	/* another download's rename fails in between */
	dld_run(dld_longname("textures/a/x."));
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/a/a.tmp"), 'f');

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

/* refused with one line, its temporary file gone, not asked for again,
   and the next download is written */
static void
dle_refused(const char *name, const char *temp)
{
	char fn[MAX_OSPATH];
	const char *at;

	dld_run(name);
	T_EQ_INT(dld_count(t_console(), DLE_RENAME), 1);
	T_EQ_INT(dld_count(t_console(), DLD_REFUSED), 0);
	at = strstr(t_console(), DLE_RENAME);
	T_CHECK(at && !at[strlen(DLE_RENAME)]);
	T_EQ_INT(dld_kind(temp), '-');
	Q_strlcpy(fn, name, sizeof(fn));
	T_EQ_INT(CL_CheckOrDownloadFile(fn), true);

	/* for the next call too: not there, and not remembered */
	dld_run("sound/fix263/next.wav");
	T_EQ_INT(dld_kind("sound/fix263/next.wav"), 'f');
	T_EQ_INT(unlink(va("%s/sound/fix263/next.wav", FS_Gamedir())), 0);
	CL_ForgetDownloads();
}

/* a '.' in a directory's name: the temporary name ends there. A final
   directory that is there works, a link to one too */
TEST(download_end_final_directory_there)
{
	t_write_file("dlefin/textures/a.d/b/.keep", "", 0);
	t_write_file("dlefin/textures/plain/.keep", "", 0);
	t_write_file("dlefin_out/.keep", "", 0);
	dld_game("dlefin");
	dld_run("textures/plain/c.wal");
	T_EQ_INT(dld_kind("textures/plain/c.wal"), 'f');
	T_EQ_INT(dld_kind("textures/plain/c.tmp"), '-');
	dld_run("textures/a.d/c.wal");
	T_EQ_INT(dld_kind("textures/a.d/c.wal"), 'f');
	dld_run("textures/a.d/b/c.wal");
	T_EQ_INT(dld_kind("textures/a.d/b/c.wal"), 'f');
	T_EQ_INT(dld_kind("textures/a.tmp"), '-');

	T_EQ_INT(symlink("../../dlefin_out", va("%s/textures/l.d", FS_Gamedir())), 0);
	dld_run("textures/l.d/c.wal");
	T_EQ_INT(dld_kind("textures/l.d"), 'l');
	T_EQ_INT(dld_kind("../dlefin_out/c.wal"), 'f');
	T_EQ_INT(dld_kind("textures/l.tmp"), '-');
	dld_done();
}

/* one that is not there is not made, whatever its name: the download is
   refused, and the directories made for its temporary file are gone */
TEST(download_end_final_directory_absent)
{
	t_write_file("dleabs/textures/e.d/.keep", "", 0);
	t_write_file("dleabs_out/.keep", "", 0);
	dld_game("dleabs");
	dle_refused("d.d/a.wal", "d.tmp");
	T_EQ_INT(dld_kind("d.d"), '-');
	dle_refused("d.d/b/a.wal", "d.tmp");
	T_EQ_INT(dld_kind("d.d"), '-');
	dle_refused("made/below/d.d/a.wal", "made/below/d.tmp");
	T_EQ_INT(dld_kind("made"), '-');

	/* below one that is there, without and with a '.' */
	dle_refused("textures/e.d/g/a.wal", "textures/e.tmp");
	T_EQ_INT(dld_kind("textures/e.d/g"), '-');
	dle_refused("textures/e.d/f.d/a.wal", "textures/e.tmp");
	T_EQ_INT(dld_kind("textures/e.d/f.d"), '-');
	dle_refused("textures/e.d/g/f.d/a.wal", "textures/e.tmp");
	T_EQ_INT(dld_kind("textures/e.d/g"), '-');
	T_EQ_INT(dld_kind("textures/e.d"), 'd');

	/* below a link to a directory: nothing is made where it leads */
	T_EQ_INT(symlink("../../dleabs_out", va("%s/textures/l.d", FS_Gamedir())), 0);
	dle_refused("textures/l.d/n/a.wal", "textures/l.tmp");
	T_EQ_INT(dld_kind("../dleabs_out/n"), '-');

	/* a file and a dangling link where it goes */
	dld_file("textures/f.d");
	dle_refused("textures/f.d/a.wal", "textures/f.tmp");
	T_EQ_INT(dld_kind("textures/f.d"), 'f');
	T_EQ_INT(symlink("../../dleabs_none", va("%s/textures/g.d", FS_Gamedir())), 0);
	dle_refused("textures/g.d/a.wal", "textures/g.tmp");
	T_EQ_INT(dld_kind("textures/g.d"), 'l');
	dld_game("dleabs_none");
	T_EQ_INT(dld_kind("."), '-');
	dld_done();
}

/* without a '.' both names share their directories, so the final one is
   absent only when it went away under the download: it is not made again,
   and a file there instead is the same failure */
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
		T_EQ_INT(unlink(va("%s/textures/a/a.tmp", FS_Gamedir())), 0);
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
		T_EQ_INT(dld_kind("textures/fix262/a.tmp"), '-');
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

/* a final directory that is a file, or absent, in the same stages */
TEST(download_end_final_refused_once)
{
	int i;

	for (i = 0; i < 2; i++)
	{
		dle_level(va("dlefref%i", i), 3, 0);

		if (!i)
		{
			t_write_file("data/dlefref0/textures/f.d", "", 0);
			t_write_file("data/dlefref0/env/f.d", "", 0);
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
		T_EQ_INT(dld_count(t_console(), DLE_RENAME), 13);
		T_EQ_INT(dld_count(t_console(), DLD_REFUSED), 0);
		T_EQ_INT(dld_kind("textures/f.tmp"), '-');
		T_EQ_INT(dld_kind("textures/f.d"), i ? '-' : 'f');
		T_EQ_INT(dld_kind("env/f.tmp"), '-');
		T_EQ_INT(dld_kind("env"), i ? '-' : 'd');
		T_EQ_INT(dld_kind("textures/fix262/b.wal"), 'f');
		dle_end();
	}
}

/* what one precache remembered ends with its "begin" */
TEST(download_end_begin_forgets)
{
	dle_level("dlebegin", 2, 0);
	dld_precache();

	/* its request is not answered: as on a new connection */
	{
		/* CL_DownloadClear ends the stage (FIX286): this test is about
		   the stage going on to "begin", so it is put back */
		int stage = precache_check;

		CL_DownloadClear();
		precache_check = stage;
	}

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
	T_EQ_STR(cls.downloadtempname, "textures/a/a.tmp");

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
	T_EQ_STR(cls.downloadtempname, "textures/a/a.tmp");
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
	Q_strlcpy(cls.downloadtempname, "textures/a/a.tmp", sizeof(cls.downloadtempname));
	memset(fs_gamedir, 'g', MAX_OSPATH - 8);
	fs_gamedir[MAX_OSPATH - 8] = '\0';
	Cmd_TokenizeString("download textures/b/b.wal", false);
	CL_Download_f();
	T_CONSOLE_HAS("too long");
	T_EQ_STR(cls.downloadname, "textures/a/a.wal");
	T_EQ_STR(cls.downloadtempname, "textures/a/a.tmp");
	Q_strlcpy(fs_gamedir, dir, MAX_OSPATH);
	dld_done();
}

/* asks for name and takes one chunk of it */
static void
dle_begin(const char *name)
{
	char fn[MAX_OSPATH];

	/* what the last one asked is not answered: as on a new connection */
	Q_strlcpy(fn, name, sizeof(fn));
	SZ_Clear(&cls.netchan.message);
	CL_DownloadClear();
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
	t_write_file("dlemine/textures/r/r.tmp", "ab", 2);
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
	t_write_file("dleinst/textures/b/b.tmp", "part", 4);
	t_write_file("dleinst2/textures/c/c.tmp", "part", 4);
	dld_game("dleinst");
	dle_begin("textures/a/a.wal");

	/* as a typed download did before FIX267 refused one in flight */
	Q_strlcpy(cls.downloadname, "textures/b/b.wal", sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, "textures/b/b.tmp", sizeof(cls.downloadtempname));
	dld_chunk(1, 100);
	T_CONSOLE_HAS("failed to rename.");
	T_EQ_INT(dld_kind("textures/b/b.wal"), '-');
	T_EQ_INT(dld_kind("textures/b/b.tmp"), 'f');
	T_EQ_INT(dld_kind("textures/a"), '-');

	/* the write directory changed */
	dle_begin("textures/c/c.wal");
	snprintf(fs_gamedir, MAX_OSPATH, "%s/dleinst2", t_tmpdir());
	dld_chunk(1, 100);
	T_EQ_INT(dld_kind("textures/c/c.wal"), '-');
	T_EQ_INT(dld_kind("textures/c/c.tmp"), 'f');
	dld_game("dleinst");
	T_EQ_INT(dld_kind("textures/c/c.wal"), 'f');
	T_EQ_INT(dld_kind("textures/c/c.tmp"), '-');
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

/* the player's own download, typed while the stage's texture is asked for,
   is refused (FIX267: its "-1" could not be told from the texture's), so
   both "-1" answers are the texture's: the stage starts over once, then
   goes on after the texture it asked for */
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
		t_console_reset();
		Cmd_TokenizeString("download textures/fix263/own.wal", false);
		CL_Download_f();
		T_EQ_STR(dld_request(), "");
		T_CONSOLE_HAS("is still downloading");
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

/* ---- a precache during a download (FIX267) ---- */

/* the descriptors this process has open */
static int
dlw_fds(void)
{
	int fd, n = 0;

	for (fd = 0; fd < 1024; fd++)
	{
		if (fcntl(fd, F_GETFD) != -1)
		{
			n++;
		}
	}

	return n;
}

/* what CL_Precache_f does */
static void
dlw_precache(void)
{
	SZ_Clear(&cls.netchan.message);
	CL_ResetPrecacheCheck();
	CL_RequestNextDownload();
}

/* asks for name, and takes chunks of three bytes of it */
static void
dlw_start(const char *name, int chunks)
{
	char fn[MAX_OSPATH];
	int i;

	Q_strlcpy(fn, name, sizeof(fn));
	SZ_Clear(&cls.netchan.message);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	T_EQ_STR(dld_request(), va("download %s", name));

	for (i = 0; i < chunks; i++)
	{
		dld_chunk(3, 50);
		T_EQ_STR(dld_request(), "nextdl");
	}
}

/* what is in name in the write directory */
static const char *
dlw_read(const char *name)
{
	static char got[64];
	FILE *f = fopen(va("%s/%s", FS_Gamedir(), name), "rb");
	size_t n = 0;

	if (!f)
	{
		return "(none)";
	}

	n = fread(got, 1, sizeof(got) - 1, f);
	fclose(f);
	got[n] = '\0';

	return got;
}

#define DLW_A "sound/fix267/a.wav"
#define DLW_MODEL "models/fix262/a.md2"

static void
dlw_done(void)
{
	dle_end();
}

/* nothing new asked for: "begin" at once, and the download goes on */
TEST(download_wait_nothing_new)
{
	static const char *suf[6] = {"rt", "bk", "lf", "ft", "up", "dn"};
	int fds, i;

	dle_level("dlwnone", 0, 0);
	cl.configstrings[CS_MODELS + 2][0] = '\0';

	for (i = 0; i < 12; i++)
	{
		t_write_file(va("data/dlwnone/env/fix262/%s.%s", suf[i / 2],
			(i & 1) ? "pcx" : "tga"), "", 0);
	}

	fds = dlw_fds();
	dlw_start(DLW_A, 1);
	dlw_precache();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dld_chunk(3, 100);
	T_EQ_STR(dld_request(), "");
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	T_EQ_INT(dlw_fds(), fds);
	dlw_done();
}

/* a new name: asked for when the download has ended under its own name */
TEST(download_wait_new_name)
{
	int fds;

	dle_level("dlwnew", 0, 0);
	fds = dlw_fds();
	dlw_start(DLW_A, 1);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_MODEL), "abc");
	T_EQ_INT(dlw_fds(), fds);
	dlw_done();
}

/* asked for and not yet answered: the answer is the first file's */
TEST(download_wait_new_name_unopened)
{
	dle_level("dlwunop", 0, 0);
	dlw_start(DLW_A, 0);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abc");
	T_EQ_STR(dlw_read(DLW_MODEL), "(none)");
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();
}

/* a new name with a half file: it is resumed after, with its own data */
TEST(download_wait_new_name_with_temp)
{
	char fn[] = DLW_MODEL;
	int fds;

	dle_level("dlwtemp", 0, 0);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dld_chunk(2, 50);
	T_REQUIRE(cls.download != NULL);

	/* as CL_Disconnect does */
	fclose(cls.download);
	cls.download = NULL;
	CL_DownloadClear();

	fds = dlw_fds();
	dlw_start(DLW_A, 1);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	T_EQ_INT(dlw_fds(), fds + 1);
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	T_EQ_STR(dld_request(), "download " DLW_MODEL " 2");
	dld_chunk(1, 100);
	T_EQ_STR(dlw_read(DLW_MODEL), "aba");
	T_EQ_INT(dlw_fds(), fds);
	dlw_done();
}

/* the same name: one handle, its bytes once, and not asked for again */
TEST(download_wait_same_name)
{
	int fds;

	dle_level("dlwsame", 0, 0);
	fds = dlw_fds();
	dld_precache();
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dld_chunk(3, 50);
	T_EQ_STR(dld_request(), "nextdl");
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	T_EQ_INT(dlw_fds(), fds + 1);
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_MODEL), "abcabc");
	T_CHECK(strstr(dld_request(), DLW_MODEL) == NULL);
	T_EQ_INT(dlw_fds(), fds);
	dlw_done();
}

/* the player's own download, not yet opened, then opened */
TEST(download_wait_typed)
{
	dle_level("dlwtyped", 0, 0);
	SZ_Clear(&cls.netchan.message);
	Cmd_TokenizeString("download sound/fix267/x.wav", false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "download sound/fix267/x.wav");
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 50);
	T_EQ_STR(dld_request(), "nextdl");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read("sound/fix267/x.wav"), "abcabc");
	T_EQ_STR(dlw_read(DLW_MODEL), "(none)");
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();
}

/* allow_download 0: nothing is asked for, "begin" at once */
TEST(download_wait_not_allowed)
{
	dle_level("dlwnot", 0, 0);
	dlw_start(DLW_A, 1);
	Cvar_Set("allow_download", "0");
	dlw_precache();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	T_EQ_STR(dld_request(), "");
	dld_allow();
	dlw_done();
}

/* the server has not got it, or its directory cannot be made: that ends
   it too */
TEST(download_wait_other_ends)
{
	dle_level("dlwend", 0, 0);
	dlw_start(DLW_A, 0);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dld_chunk(-1, 0);
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();

	dle_level("dlwend2", 0, 0);
	dld_file("sound/fix267");
	dlw_start(DLW_A, 0);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 100);
	T_CONSOLE_HAS(DLD_REFUSED);
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();
}

/* a disconnect ends what was in flight; the half file resumes */
TEST(download_wait_disconnect)
{
	char fn[] = DLW_A;
	int i;

	for (i = 0; i < 2; i++)
	{
		dle_level(va("dlwdisc%i", i), 0, 0);
		dlw_start(DLW_A, 1);

		/* as CL_Disconnect does, CL_ClearState among it */
		fclose(cls.download);
		cls.download = NULL;
		CL_DownloadClear();

		if (!i)
		{
			dlw_precache();
			T_EQ_STR(dld_request(), "download " DLW_MODEL);
		}
		else
		{
			SZ_Clear(&cls.netchan.message);
			T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
			T_EQ_STR(dld_request(), "download " DLW_A " 3");
			dld_chunk(2, 100);
			T_EQ_STR(dlw_read(DLW_A), "abcab");
		}

		dlw_done();
	}

	/* one asked for and not answered, and a precache that waits */
	dle_level("dlwdisc2", 0, 0);
	dlw_start(DLW_A, 0);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	CL_DownloadClear();
	dlw_precache();
	T_EQ_STR(dld_request(), "download " DLW_MODEL);

	/* that one's end goes on to the next file: the old wait is gone, it
	   does not start the precache over */
	dld_chunk(-1, 0);
	T_EQ_STR(dld_request(), "download env/fix262/rt.tga");
	dlw_done();
}

/* no answer for DOWNLOAD_WAIT_MS: the file is closed as it is, and the
   precache goes on; each answer starts the wait again */
TEST(download_wait_bound)
{
	int fds;

	dle_level("dlwbound", 0, 0);
	fds = dlw_fds();
	cls.realtime = 1000;
	dlw_start(DLW_A, 1);
	cls.realtime = 5000;
	dlw_precache();
	cls.realtime = 10999;
	CL_CheckDownloadWait();
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 50);
	T_EQ_STR(dld_request(), "nextdl");
	cls.realtime = 20998;
	CL_CheckDownloadWait();
	T_EQ_STR(dld_request(), "");
	T_REQUIRE(cls.download != NULL);
	t_console_reset();
	cls.realtime = 20999;
	CL_CheckDownloadWait();
	T_CONSOLE_HAS("No answer for " DLW_A ", no more downloads on this connection.\n");
	T_CHECK(cls.download == NULL);
	T_EQ_INT(dlw_fds(), fds);
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dlw_done();

	/* without a precache that waits, a download is not bounded */
	dle_level("dlwbound2", 0, 0);
	dlw_start(DLW_A, 1);
	cls.realtime = 60000;
	CL_CheckDownloadWait();
	T_CHECK(cls.download != NULL);
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	dlw_done();
}

/* the review's case (FIX267 round 1): a late chunk of the download the
   bound gave up on is dropped, and is the head of no file; nothing more is
   asked for, A's half file is kept and resumes on the next connection */
TEST(download_wait_review_late)
{
	char fn[] = DLW_A;
	int fds;

	dle_level("dlwlate", 0, 0);
	fds = dlw_fds();
	cls.realtime = 1000;
	dlw_start(DLW_A, 1);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 11000;
	CL_CheckDownloadWait();
	T_CHECK(cls.download == NULL);
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dld_chunk(3, 50);   /* A's late chunk */
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 100);  /* what a request would have got */
	T_EQ_STR(dld_request(), "");
	dld_chunk(-1, 0);   /* a late -1 */
	T_EQ_STR(dld_request(), "");
	T_EQ_STR(dlw_read(DLW_MODEL), "(none)");
	T_EQ_STR(dlw_read(DLW_A), "(none)");
	T_EQ_STR(dlw_read("sound/fix267/a.tmp"), "abc");
	T_EQ_INT(dlw_fds(), fds);

	/* a typed download is refused too */
	t_console_reset();
	Cmd_TokenizeString("download sound/fix267/x.wav", false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "");
	T_CONSOLE_HAS("the server stopped answering a download");

	/* the next connection resumes A from its half file */
	CL_DownloadClear();
	SZ_Clear(&cls.netchan.message);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	T_EQ_STR(dld_request(), "download " DLW_A " 3");
	dld_chunk(2, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcab");
	dlw_done();
}

/* N1 (FIX267 round 1): a second precache that needs nothing sends "begin";
   the end of the download the first one waited for sends no second one */
TEST(download_wait_begin_once)
{
	static const char *suf[6] = {"rt", "bk", "lf", "ft", "up", "dn"};
	int i;

	dle_level("dlwonce", 0, 0);
	dlw_start(DLW_A, 1);
	dlw_precache();
	T_EQ_STR(dld_request(), "");

	/* the second precache finds all it needs */
	cl.configstrings[CS_MODELS + 2][0] = '\0';

	for (i = 0; i < 12; i++)
	{
		t_write_file(va("data/dlwonce/env/fix262/%s.%s", suf[i / 2],
			(i & 1) ? "pcx" : "tga"), "", 0);
	}

	dlw_precache();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	T_EQ_STR(dld_request(), "");
	dlw_done();
}

/* Review round 2 (FIX267): the player's download while one is in flight is
   refused, the same name too; the one in flight ends under its own name */
static void
dlw_typed_refused(const char *name)
{
	char want[MAX_OSPATH];

	Q_strlcpy(want, cls.downloadname, sizeof(want));
	SZ_Clear(&cls.netchan.message);
	t_console_reset();
	Cmd_TokenizeString(va("download %s", name), false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "");
	T_CONSOLE_HAS("is still downloading");
	T_EQ_STR(cls.downloadname, want);
}

/* asked for, not yet answered: the answer is A's, not B's */
TEST(download_wait_typed_asked)
{
	dle_level("dlwtasked", 0, 0);
	dlw_start(DLW_A, 0);
	dlw_typed_refused("sound/fix267/b.wav");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abc");
	T_EQ_STR(dlw_read("sound/fix267/b.wav"), "(none)");
	T_EQ_STR(dlw_read("sound/fix267/b.tmp"), "(none)");
	dlw_done();
}

/* its handle open: B is not asked for, A is installed whole */
TEST(download_wait_typed_open)
{
	int fds;

	dle_level("dlwtopen", 0, 0);
	fds = dlw_fds();
	dlw_start(DLW_A, 1);
	dlw_typed_refused("sound/fix267/b.wav");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	T_EQ_STR(dlw_read("sound/fix267/b.wav"), "(none)");
	T_EQ_INT(dlw_fds(), fds);
	dlw_done();
}

/* the same name: refused, its bytes go in once, one handle */
TEST(download_wait_typed_same)
{
	int fds;

	dle_level("dlwtsame", 0, 0);
	fds = dlw_fds();
	dlw_start(DLW_A, 1);
	dlw_typed_refused(DLW_A);
	T_EQ_INT(dlw_fds(), fds + 1);
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	T_EQ_INT(dlw_fds(), fds);
	dlw_done();
}

/* nothing in flight: asked for at once, as before */
TEST(download_wait_typed_idle)
{
	dle_level("dlwtidle", 0, 0);
	SZ_Clear(&cls.netchan.message);
	t_console_reset();
	Cmd_TokenizeString("download sound/fix267/b.wav", false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "download sound/fix267/b.wav");
	T_CHECK(strstr(t_console(), "Refusing") == NULL);
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read("sound/fix267/b.wav"), "abc");
	dlw_done();
}

/* after the download in flight ended, by its last chunk or by a "-1", the
   player's download is asked for (no precache: its end asks for nothing) */
TEST(download_wait_typed_after)
{
	dld_game("dlwtafter");
	dlw_start(DLW_A, 1);
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abcabc");
	SZ_Clear(&cls.netchan.message);
	Cmd_TokenizeString("download sound/fix267/b.wav", false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "download sound/fix267/b.wav");
	dld_chunk(-1, 0);
	SZ_Clear(&cls.netchan.message);
	Cmd_TokenizeString("download sound/fix267/c.wav", false);
	CL_Download_f();
	T_EQ_STR(dld_request(), "download sound/fix267/c.wav");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read("sound/fix267/c.wav"), "abc");
	dlw_done();
}

/* a "-1" on the last connection and one on this one are not two in a row:
   the second file is not given up for good */
TEST(download_wait_second_try_cleared)
{
	char y[] = "textures/y/y.wal";

	/* two in a row on one connection: given up */
	dld_game("dlwtry");
	precache_check = CS_PLAYERSKINS + MAX_CLIENTS * 5 + 1;
	strcpy(cls.downloadname, "textures/z/z.wal");
	dld_chunk(-1, 0);
	strcpy(cls.downloadname, y);
	dld_chunk(-1, 0);
	T_EQ_INT(CL_CheckOrDownloadFile(y), true);

	/* one on each connection: asked for again */
	CL_ForgetDownloads();
	dld_game("dlwtry");
	precache_check = CS_PLAYERSKINS + MAX_CLIENTS * 5 + 1;
	strcpy(cls.downloadname, "textures/z/z.wal");
	dld_chunk(-1, 0);
	CL_DownloadClear();
	strcpy(cls.downloadname, y);
	dld_chunk(-1, 0);
	T_EQ_INT(CL_CheckOrDownloadFile(y), false);
	T_EQ_STR(dld_request(), "download textures/y/y.wal");
	dld_done();
}

/* ---- an answer owed from before a serverdata (FIX276) ---- */

static byte dlo_buf[256];

/* the serverdata of a reconnect, through CL_ParseServerMessage; then what
   its CL_ClearState does, a stub in these tests: the message is emptied
   and CL_DownloadClear is called */
static void
dlo_serverdata(void)
{
	char game[MAX_OSPATH];

	stub_client_cvars();
	Q_strlcpy(game, fs_gamedir, sizeof(game));
	SZ_Init(&net_message, dlo_buf, sizeof(dlo_buf));
	MSG_WriteByte(&net_message, svc_serverdata);
	MSG_WriteLong(&net_message, PROTOCOL_VERSION);
	MSG_WriteLong(&net_message, 2);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteString(&net_message, "");
	MSG_WriteShort(&net_message, 0);
	MSG_WriteString(&net_message, "level");
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
	T_EQ_INT(cls.state, ca_connected);
	T_EQ_STR(fs_gamedir, game);

	/* the order of CL_ClearState in src/client/cl_main.c */
	SZ_Clear(&cls.netchan.message);
	CL_DownloadClear();
}

/* the card's window: A asked and sent, the serverdata, a precache that
   would ask for B, then A's first chunk. It is A's, under A's name */
TEST(download_owed_precache)
{
	dle_level("dlowed", 0, 0);
	dlw_start(DLW_A, 0);
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abc");
	T_EQ_STR(dlw_read(DLW_MODEL), "(none)");
	T_EQ_STR(dlw_read("models/fix262/a.tmp"), "(none)");
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_MODEL), "abc");
	dlw_done();
}

/* a typed or stuffed download after the serverdata is refused while the
   answer is owed; a "-1" for A ends it */
TEST(download_owed_typed)
{
	dle_level("dlowtyped", 0, 0);
	dlw_start(DLW_A, 0);
	dlo_serverdata();
	dlw_typed_refused("sound/fix267/b.wav");
	dlw_precache();
	dld_chunk(-1, 0);
	T_EQ_STR(dlw_read("sound/fix267/b.wav"), "(none)");
	T_EQ_STR(dlw_read("sound/fix267/b.tmp"), "(none)");

	/* A has ended: a download is asked for again (the request after the -1
	   comes from the new precache dlw_precache started), and it is not B */
	{
		const char *req = dld_request();

		T_CHECK(!strncmp(req, "download ", 9));
		T_CHECK(strstr(req, "fix267/b") == NULL);
	}

	dlw_done();
}

/* a request the serverdata erased unsent owes nothing: the precache asks
   at once */
TEST(download_owed_unsent)
{
	char fn[] = DLW_A;

	dle_level("dlowunsent", 0, 0);
	SZ_Clear(&cls.netchan.message);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();

	/* sent, and a longer command written after it, unsent: it is owed */
	dle_level("dlowunsent2", 0, 0);
	dlw_start(DLW_A, 0);
	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, "configstrings 2 0 and some more text");
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dlw_done();
}

/* a disconnect owes nothing: the next connection asks at once */
TEST(download_owed_disconnect)
{
	dle_level("dlowdisc", 0, 0);
	dlw_start(DLW_A, 0);
	CL_DownloadClear();
	dlw_precache();
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();
}

/* an owed answer that never comes: the bound counts from the serverdata */
TEST(download_owed_bound)
{
	dle_level("dlowbound", 0, 0);
	cls.realtime = 1000;
	dlw_start(DLW_A, 0);
	cls.realtime = 9000;
	dlo_serverdata();
	dlw_precache();
	cls.realtime = 18999;
	CL_CheckDownloadWait();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 19000;
	CL_CheckDownloadWait();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dlw_done();
}

/* a second serverdata, with no answer between, does not extend the wait:
   it ends 10 s after the first (FIX285) */
TEST(download_owed_bound_two_serverdata)
{
	dle_level("dlowbound2", 0, 0);
	cls.realtime = 1000;
	dlw_start(DLW_A, 0);
	cls.realtime = 9000;
	dlo_serverdata();
	dlw_precache();
	cls.realtime = 14000;
	dlo_serverdata();
	dlw_precache();
	cls.realtime = 18999;
	CL_CheckDownloadWait();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 19000;
	CL_CheckDownloadWait();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dlw_done();
}

/* an answer heard between two serverdata ends the carry: the second
   serverdata restarts the bound (review I1) */
TEST(download_rev_answer_between)
{
	dle_level("dlrevab", 0, 0);
	cls.realtime = 1000;
	dlw_start(DLW_A, 0);
	cls.realtime = 2000;
	dlo_serverdata();
	dlw_precache();
	cls.realtime = 3000;
	dld_chunk(3, 50);
	T_EQ_STR(dld_request(), "nextdl");
	cls.realtime = 12500;
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 13000;
	CL_CheckDownloadWait();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 22500;
	CL_CheckDownloadWait();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dlw_done();
}

/* a precache cut off mid-stage, a serverdata, and the download in flight
   ends before the new precache: nothing is asked for on the old stage
   (FIX286). The stage is what CL_ResetPrecacheCheck left, the configstrings
   are the old ones: the end of A would ask for the model next */
TEST(download_stale_stage_serverdata)
{
	dle_level("dlstale", 0, 0);
	dlw_start(DLW_A, 0);
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dlo_serverdata();
	dld_chunk(3, 100);
	T_EQ_STR(dlw_read(DLW_A), "abc");
	T_EQ_STR(dld_request(), "");

	/* the new connection's precache starts from the top */
	dlw_precache();
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();
}

/* a new ask after a carried answer ended starts a new carry (review I2) */
TEST(download_rev_new_ask_resets_carry)
{
	dle_level("dlrevna", 0, 0);
	cls.realtime = 1000;
	dlw_start(DLW_A, 0);
	cls.realtime = 2000;
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 3000;
	dld_chunk(3, 100);
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	cls.realtime = 12000;
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 21999;
	CL_CheckDownloadWait();
	T_EQ_STR(dld_request(), "");
	cls.realtime = 22000;
	CL_CheckDownloadWait();
	T_CHECK(!strncmp(dld_request(), "begin ", 6));
	dlw_done();
}

/* a download typed while disconnected owes nothing: the next connection's
   Netchan_Setup erases it unsent (review B1) */
TEST(download_owed_reviewer_connect)
{
	char fn[] = DLW_A;

	dle_level("dlowrevconn", 0, 0);
	cls.state = ca_disconnected;
	Netchan_Setup(NS_CLIENT, &cls.netchan, cls.netchan.remote_address, 0);
	Cmd_TokenizeString(va("download %s", fn), false);
	CL_Download_f();
	Netchan_Setup(NS_CLIENT, &cls.netchan, cls.netchan.remote_address, 0);
	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, "new");
	cls.state = ca_connected;
	T_EQ_STR(dld_request(), "new");
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	dlw_done();
}

/* a request asked while connected and erased unsent by the netchan reset
   of a client_connect owes nothing, whatever the new channel has sent */
TEST(download_owed_reconnect)
{
	static byte sinkbuf[MAX_MSGLEN];
	char fn[] = DLW_A;
	sizebuf_t sink;
	netadr_t from, loopback;

	dle_level("dlowreconn", 0, 0);
	cls.state = ca_connected;
	Netchan_Setup(NS_CLIENT, &cls.netchan, cls.netchan.remote_address, 0);
	T_EQ_INT(CL_CheckOrDownloadFile(fn), false);

	/* a client_connect from the server it connects to, through the
	   real CL_ReadPackets */
	stub_client_cvars();
	NET_Config(false);
	SZ_Init(&sink, sinkbuf, sizeof(sinkbuf));

	while (NET_GetPacket(NS_SERVER, &from, &sink) ||
		   NET_GetPacket(NS_CLIENT, &from, &sink))
	{
		SZ_Clear(&sink);
	}

	memset(&loopback, 0, sizeof(loopback));
	loopback.type = NA_LOOPBACK;
	cls.state = ca_connecting;
	Q_strlcpy(cls.servername, "localhost", sizeof(cls.servername));
	cls.connect_time = -99999;
	CL_CheckForResend();

	while (NET_GetPacket(NS_SERVER, &from, &sink))
	{
		SZ_Clear(&sink);
	}

	SZ_Init(&net_message, dlo_buf, sizeof(dlo_buf));
	Netchan_OutOfBandPrint(NS_SERVER, loopback, "%s", "client_connect");
	CL_ReadPackets();
	T_EQ_INT(cls.state, ca_connected);
	T_EQ_STR(dld_request(), "new");
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "download " DLW_MODEL);
	cls.servername[0] = '\0';
	dlw_done();
}

/* sent, then the same bytes written again at the same place (a forwarded
   "cmd download" of the same name): it was sent, and is owed (review N1) */
TEST(download_owed_resent_bytes)
{
	dle_level("dlowresent", 0, 0);
	dlw_start(DLW_A, 0);
	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, "download " DLW_A);
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dlw_done();
}

/* sent, acknowledged, and another message sent after it: the channel's
   reliable_sequence is back where it was at the ask, and it is still owed */
TEST(download_owed_sent_twice)
{
	dle_level("dlowtwice", 0, 0);
	dlw_start(DLW_A, 0);
	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, "configstrings 2 0");
	T_EQ_STR(dld_request(), "configstrings 2 0");
	dlo_serverdata();
	dlw_precache();
	T_EQ_STR(dld_request(), "");
	dlw_done();
}
