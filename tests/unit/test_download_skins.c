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
 * The skins of a model in the download step (FIX265): they are asked for
 * only when their names lie inside the file, which is not written to. And
 * a precache while a download is open.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"

void CL_ParseDownload(void);
void CL_Download_f(void);
void CL_ForgetDownloads(void);
void Z_Stats_f(void);

extern int precache_check, precache_model_skin;
extern byte *precache_model;
extern int numtexinfo;
extern char fs_gamedir[MAX_OSPATH];

#define DLS_HEADER ((int)sizeof(dmdl_t))
#define DLS_OUTSIDE "its skin names are outside of the file"

/* what the model after the one of the test asks for */
#define DLS_NEXT "download models/fix265/next.pcx\n"

static byte dls_netbuf[MAX_MSGLEN], dls_svbuf[64];
static byte dls_file[DLS_HEADER + 4 * MAX_SKINNAME];
static char dls_log[4096];
static char dls_dir[MAX_QPATH];

static const char *dls_cvars[] = { "allow_download", "allow_download_models",
	"allow_download_maps", "allow_download_players", "allow_download_sounds",
	"cl_nodownload_list" };
#define DLS_CVARS (sizeof(dls_cvars) / sizeof(dls_cvars[0]))

/* what the cvars were before the first level that dls_done did not end */
static char dls_values[DLS_CVARS][MAX_QPATH];
static qboolean dls_saved;

/* a model of count skins in dls_file, none named yet */
static void
dls_model(int count, int ofs)
{
	dmdl_t header;

	memset(dls_file, 0, sizeof(dls_file));
	memset(&header, 0, sizeof(header));
	header.ident = LittleLong(IDALIASHEADER);
	header.version = LittleLong(ALIAS_VERSION);
	header.num_skins = LittleLong(count);
	header.ofs_skins = LittleLong(ofs);
	memcpy(dls_file, &header, sizeof(header));
}

static void
dls_name(int i, const char *name)
{
	strcpy((char *)dls_file + DLS_HEADER + i * MAX_SKINNAME, name);
}

/* len bytes of dls_file are the model name.md2 */
static void
dls_write(const char *name, int len)
{
	t_write_file(va("data/%s/models/fix265/%s.md2", dls_dir, name), dls_file, len);
}

static void
dls_level(const char *dir)
{
	unsigned checksum;
	size_t i;

	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	SZ_Init(&cls.netchan.message, dls_netbuf, sizeof(dls_netbuf));
	cl_nodownload_list = Cvar_Get("cl_nodownload_list", "", 0);

	for (i = 0; !dls_saved && (i < DLS_CVARS); i++)
	{
		Q_strlcpy(dls_values[i], Cvar_VariableString(dls_cvars[i]),
				sizeof(dls_values[i]));
	}

	dls_saved = true;
	Cvar_Set("cl_nodownload_list", "");

	/* not left to the code under test: a model another test kept */
	if (precache_model)
	{
		FS_FreeFile(precache_model);
		precache_model = NULL;
	}

	CL_ResetPrecacheCheck();
	Q_strlcpy(dls_dir, dir, sizeof(dls_dir));
	dls_model(1, DLS_HEADER);
	dls_name(0, "models/fix265/next.pcx");
	dls_write("next", DLS_HEADER + MAX_SKINNAME);
	FS_BuildGameSpecificSearchPath(dls_dir);
	snprintf(fs_gamedir, MAX_OSPATH, "%s/data/%s", t_tmpdir(), dls_dir);

	/* after that ran a config; the models are all that is asked for */
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_models", "1");
	Cvar_Set("allow_download_maps", "0");
	Cvar_Set("allow_download_players", "0");
	Cvar_Set("allow_download_sounds", "0");
	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/m.md2");
	strcpy(cl.configstrings[CS_MODELS + 3], "models/fix265/next.md2");
	CM_LoadMap("", true, &checksum);
	CM_LoadMap("", true, &checksum);
	snprintf(cl.configstrings[CS_MAPCHECKSUM], MAX_QPATH, "%i", (int)checksum);
	cls.state = ca_connected;
	t_console_reset();
}

static void
dls_done(void)
{
	size_t i;

	for (i = 0; dls_saved && (i < DLS_CVARS); i++)
	{
		Cvar_Set(dls_cvars[i], dls_values[i]);
	}

	dls_saved = false;
	CL_ResetPrecacheCheck();
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	precache_check = 0;
	numtexinfo = 0;
	FS_BuildGameSpecificSearchPath("");
}

static void
dls_precache(void)
{
	SZ_Clear(&cls.netchan.message);
	CL_ResetPrecacheCheck();
	CL_RequestNextDownload();
}

/* the server's answer, size bytes of "abcdef" or -1 */
static void
dls_chunk(int size, int percent)
{
	SZ_Init(&net_message, dls_svbuf, sizeof(dls_svbuf));
	MSG_WriteShort(&net_message, size);
	MSG_WriteByte(&net_message, percent);

	if (size > 0)
	{
		SZ_Write(&net_message, "abcdef", size);
	}

	MSG_BeginReading(&net_message);
	CL_ParseDownload();
}

static const char *
dls_request(void)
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

/* logs the requests and answers each with "-1", up to "begin" */
static void
dls_play(void)
{
	int n;

	dls_log[0] = '\0';

	for (n = 0; n < 40; n++)
	{
		const char *req = dls_request();

		if (strncmp(req, "download ", 9) != 0)
		{
			T_CHECK(!strncmp(req, "begin ", 6));
			break;
		}

		Q_strlcat(dls_log, req, sizeof(dls_log));
		Q_strlcat(dls_log, "\n", sizeof(dls_log));
		dls_chunk(-1, 0);
	}

	T_CHECK(precache_model == NULL);
	T_EQ_INT(precache_model_skin, 0);
}

/* the precache with the first len bytes of dls_file as the model asks for
   what, and then for what the next model names */
static void
dls_asks(int len, const char *what)
{
	dls_write("m", len);
	t_console_reset();
	dls_precache();
	dls_play();
	T_EQ_STR(dls_log, va("%s%s", what, DLS_NEXT));
}

TEST(download_skins_valid)
{
	dls_level("dlsvalid");
	dls_model(2, DLS_HEADER);
	dls_name(0, "models/fix265/b.pcx");
	dls_name(1, "models/fix265/a.pcx");
	dls_asks(DLS_HEADER + 2 * MAX_SKINNAME, "download models/fix265/b.pcx\n"
		"download models/fix265/a.pcx\n");
	T_CHECK(strstr(t_console(), DLS_OUTSIDE) == NULL);

	/* the names are not where the header ends: one entry later */
	dls_model(2, DLS_HEADER + MAX_SKINNAME);
	dls_name(1, "models/fix265/c.pcx");
	dls_name(2, "models/fix265/d.pcx");
	dls_asks(DLS_HEADER + 4 * MAX_SKINNAME, "download models/fix265/c.pcx\n"
		"download models/fix265/d.pcx\n");
	dls_done();
}

/* a skin that is there is not asked for */
TEST(download_skins_present)
{
	dls_level("dlspresent");
	dls_model(2, DLS_HEADER);
	dls_name(0, "models/fix265/have.pcx");
	dls_name(1, "models/fix265/not.pcx");
	t_write_file("data/dlspresent/models/fix265/have.pcx", "a", 1);
	dls_asks(DLS_HEADER + 2 * MAX_SKINNAME, "download models/fix265/not.pcx\n");
	dls_done();
}

/* the longest name an entry holds */
TEST(download_skins_longest)
{
	char name[MAX_SKINNAME], what[MAX_STRING_CHARS];

	memset(name, 'n', sizeof(name));
	memcpy(name, "models/", 7);
	name[MAX_SKINNAME - 1] = '\0';
	dls_level("dlslongest");
	dls_model(1, DLS_HEADER);
	dls_name(0, name);
	snprintf(what, sizeof(what), "download %s\n", name);
	dls_asks(DLS_HEADER + MAX_SKINNAME, what);
	dls_done();
}

TEST(download_skins_zero_count)
{
	dls_level("dlszero");
	dls_model(0, DLS_HEADER);
	dls_asks(DLS_HEADER, "");
	T_CHECK(strstr(t_console(), DLS_OUTSIDE) == NULL);

	/* no name is outside, wherever they would be */
	dls_model(0, DLS_HEADER + 1);
	dls_asks(DLS_HEADER, "");
	T_CHECK(strstr(t_console(), DLS_OUTSIDE) == NULL);
	dls_model(0, 0x7fffffff);
	dls_asks(DLS_HEADER, "");
	T_CHECK(strstr(t_console(), DLS_OUTSIDE) == NULL);
	dls_model(0, -1);
	dls_asks(DLS_HEADER, "");
	T_CHECK(strstr(t_console(), DLS_OUTSIDE) == NULL);
	dls_done();
}

/* none of these asks for a skin, though the entries in the file have names */
TEST(download_skins_outside)
{
	static const struct
	{
		int count, ofs, entries;
	} bad[] = {
		/* a count too large, by one and by far; the product wraps */
		{ 3, DLS_HEADER, 2 },
		{ 0x7fffffff, DLS_HEADER, 2 },
		{ 0x04000000, DLS_HEADER, 2 },
		{ 0x02000001, DLS_HEADER, 2 },
		/* an offset past the end, or so that the sum wraps */
		{ 1, DLS_HEADER + 2 * MAX_SKINNAME, 2 },
		{ 1, DLS_HEADER + 2 * MAX_SKINNAME + 1, 2 },
		{ 1, 0x7fffffff, 2 },
		{ 1, 0x7fffffc0, 2 },
		/* an entry that crosses the end */
		{ 1, DLS_HEADER + MAX_SKINNAME + 1, 2 },
		{ 2, DLS_HEADER + 1, 2 },
		/* negative values */
		{ -1, DLS_HEADER, 2 },
		{ (-0x7fffffff - 1), DLS_HEADER, 2 },
		{ 1, -1, 2 },
		{ 1, -MAX_SKINNAME, 2 },
		{ 1, (-0x7fffffff - 1), 2 },
		{ -1, -1, 2 },
	};
	size_t i;

	dls_level("dlsout");

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		dls_model(bad[i].count, bad[i].ofs);
		dls_name(0, "models/fix265/a.pcx");
		dls_name(1, "models/fix265/b.pcx");
		dls_asks(DLS_HEADER + bad[i].entries * MAX_SKINNAME, "");
		T_CONSOLE_HAS(DLS_OUTSIDE);
	}

	dls_done();
}

/* every entry is whole but for the last byte of the last */
TEST(download_skins_one_byte_short)
{
	dls_level("dlsshort1");
	dls_model(2, DLS_HEADER);
	dls_name(0, "models/fix265/a.pcx");
	dls_name(1, "models/fix265/b.pcx");
	dls_asks(DLS_HEADER + 2 * MAX_SKINNAME - 1, "");
	dls_done();
}

/* an entry without a terminator is not used, the others are */
TEST(download_skins_unterminated)
{
	dls_level("dlsunterm");
	dls_model(3, DLS_HEADER);
	dls_name(0, "models/fix265/a.pcx");
	memset(dls_file + DLS_HEADER + MAX_SKINNAME, 'x', MAX_SKINNAME);
	memcpy(dls_file + DLS_HEADER + MAX_SKINNAME, "models/", 7);
	dls_name(2, "models/fix265/b.pcx");
	dls_asks(DLS_HEADER + 3 * MAX_SKINNAME, "download models/fix265/a.pcx\n"
		"download models/fix265/b.pcx\n");

	/* the last, at the end of the file: the byte after it is no terminator */
	dls_model(1, DLS_HEADER);
	memset(dls_file + DLS_HEADER, 'x', MAX_SKINNAME);
	memcpy(dls_file + DLS_HEADER, "models/", 7);
	dls_asks(DLS_HEADER + MAX_SKINNAME, "");
	dls_done();
}

/* a file shorter than the header, whatever of it is there */
TEST(download_skins_short_file)
{
	static const int lens[] = { 1, 3, 4, 7, 8, 24, 48, DLS_HEADER - 1 };
	size_t i;

	dls_level("dlsshort");

	for (i = 0; i < sizeof(lens) / sizeof(lens[0]); i++)
	{
		dls_model(1, DLS_HEADER);
		dls_asks(lens[i], "");
	}

	dls_done();
}

/* another identifier or version: the next model is read, not this one */
TEST(download_skins_not_a_model)
{
	dls_level("dlsnot");
	dls_model(1, DLS_HEADER);
	dls_name(0, "models/fix265/a.pcx");
	dls_file[0] = 'X';
	dls_asks(DLS_HEADER + MAX_SKINNAME, "");
	dls_model(1, DLS_HEADER);
	dls_name(0, "models/fix265/a.pcx");
	dls_file[4] = ALIAS_VERSION + 1;
	dls_asks(DLS_HEADER + MAX_SKINNAME, "");
	dls_done();
}

/* the name is normalised in a copy */
TEST(download_skins_file_not_written)
{
	const int len = DLS_HEADER + 2 * MAX_SKINNAME;

	dls_level("dlsconst");
	dls_model(2, DLS_HEADER);
	dls_name(0, "models\\fix265\\a.pcx");
	dls_name(1, "models\\fix265\\b.pcx");
	dls_write("m", len);
	dls_precache();
	T_EQ_STR(dls_request(), "download models/fix265/a.pcx");
	T_REQUIRE(precache_model != NULL);
	T_EQ_MEM(precache_model, dls_file, len);
	dls_chunk(-1, 0);
	T_EQ_STR(dls_request(), "download models/fix265/b.pcx");
	T_REQUIRE(precache_model != NULL);
	T_EQ_MEM(precache_model, dls_file, len);
	dls_chunk(-1, 0);
	T_EQ_STR(dls_request(), "download models/fix265/next.pcx");
	dls_chunk(-1, 0);
	dls_play();
	T_EQ_STR(dls_log, "");
	dls_done();
}

static int
dls_blocks(void)
{
	long long bytes = 0, blocks = -1;

	t_console_reset();
	Z_Stats_f();
	T_EQ_INT(sscanf(t_console(), "%lld bytes in %lld blocks", &bytes, &blocks), 2);

	return (int)blocks;
}

/* a model kept for its other skins is freed by a new precache, and when
   its name in the list changes */
TEST(download_skins_model_freed)
{
	int blocks;

	dls_level("dlsfree");
	dls_model(2, DLS_HEADER);
	dls_name(0, "models/fix265/a.pcx");
	dls_name(1, "models/fix265/b.pcx");
	dls_write("m", DLS_HEADER + 2 * MAX_SKINNAME);
	blocks = dls_blocks();
	dls_precache();
	T_CHECK(precache_model != NULL);
	T_EQ_STR(dls_request(), "download models/fix265/a.pcx");

	/* another file is there now: its names are asked for, not the old */
	dls_name(0, "models/fix265/c.pcx");
	dls_name(1, "models/fix265/d.pcx");
	dls_write("m", DLS_HEADER + 2 * MAX_SKINNAME);
	dls_precache();
	T_CHECK(precache_model != NULL);
	T_EQ_STR(dls_request(), "download models/fix265/c.pcx");
	T_EQ_INT(dls_blocks(), blocks + 1);

	/* an inline model is there now, and the next is not mistaken for it */
	strcpy(cl.configstrings[CS_MODELS + 2], "*1");
	dls_request();
	dls_chunk(-1, 0);
	dls_play();
	T_EQ_STR(dls_log, DLS_NEXT);
	T_EQ_INT(dls_blocks(), blocks);

	/* the list ends there */
	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/m.md2");
	dls_precache();
	T_CHECK(precache_model != NULL);
	cl.configstrings[CS_MODELS + 2][0] = '\0';
	dls_request();
	dls_chunk(-1, 0);
	dls_play();
	T_EQ_STR(dls_log, "");
	T_EQ_INT(dls_blocks(), blocks);

	/* the hook between two tests */
	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/m.md2");
	dls_precache();
	T_CHECK(precache_model != NULL);
	CL_ForgetDownloads();
	T_CHECK(precache_model == NULL);
	T_EQ_INT(dls_blocks(), blocks);
	dls_done();
}

static void
dls_holds(const char *name, const char *what)
{
	char data[16] = "";
	FILE *f = fopen(va("%s/models/fix265/%s", FS_Gamedir(), name), "rb");

	T_REQUIRE(f != NULL);
	fread(data, 1, sizeof(data) - 1, f);
	fclose(f);
	T_EQ_STR(data, what);
}

/* a precache while a download is open: the file is closed, what is asked
   for next is not written to it, and it is resumed later */
TEST(download_skins_precache_during_download)
{
	dls_level("dlspair");
	cl.configstrings[CS_MODELS + 3][0] = '\0';
	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/x.md2");
	dls_precache();
	T_EQ_STR(dls_request(), "download models/fix265/x.md2");
	dls_chunk(3, 50);
	T_REQUIRE(cls.download != NULL);

	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/y.md2");
	dls_precache();
	T_CHECK(cls.download == NULL);
	T_EQ_STR(dls_request(), "download models/fix265/y.md2");
	dls_holds("x.tmp", "abc");
	dls_chunk(2, 100);
	T_CHECK(cls.download == NULL);
	dls_holds("y.md2", "ab");
	dls_holds("x.tmp", "abc");

	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/x.md2");
	dls_precache();
	T_EQ_STR(dls_request(), "download models/fix265/x.md2 3");
	T_REQUIRE(cls.download != NULL);

	/* again, with its file there: one handle, on the one name */
	dls_precache();
	T_EQ_STR(dls_request(), "download models/fix265/x.md2 3");
	T_REQUIRE(cls.download != NULL);
	dls_chunk(2, 100);
	T_CHECK(cls.download == NULL);
	dls_holds("x.md2", "abcab");
	dls_done();
}

static qboolean
dls_there(const char *name)
{
	FILE *f = fopen(va("%s/models/fix265/%s", FS_Gamedir(), name), "rb");

	if (f)
	{
		fclose(f);
	}

	return f != NULL;
}

/* an answer to the download the precache closed changes nothing */
static void
dls_late(int size, int percent)
{
	SZ_Clear(&cls.netchan.message);
	t_console_reset();
	dls_chunk(size, percent);
	T_EQ_INT(net_message.readcount, net_message.cursize);
	T_EQ_INT(cls.netchan.message.cursize, 0);
	T_EQ_STR(t_console(), "");
	T_CHECK(cls.download == NULL);
	dls_holds("m.tmp", "abc");
	T_CHECK(!dls_there("m.md2"));
}

/* m.md2 is half there when a precache asks for nothing */
static void
dls_dropped(const char *dir, int why)
{
	dls_level(dir);
	cl.configstrings[CS_MODELS + 3][0] = '\0';
	dls_precache();
	T_EQ_STR(dls_request(), "download models/fix265/m.md2");
	dls_chunk(3, 50);
	T_REQUIRE(cls.download != NULL);

	switch (why)
	{
		case 0:
			cl.configstrings[CS_MODELS + 2][0] = '\0';
			break;
		case 1:
			Cvar_Set("allow_download", "0");
			break;
		default:
			cls.state = ca_active;
			break;
	}

	dls_precache();
	T_CHECK(cls.download == NULL);

	if (cls.state == ca_active)
	{
		T_EQ_STR(dls_request(), "");
	}
	else
	{
		T_CHECK(!strncmp(dls_request(), "begin ", 6));
	}

	dls_holds("m.tmp", "abc");
}

/* a precache that asks for nothing leaves no file open, and what the
   server still sends of the download is skipped */
TEST(download_skins_precache_asks_nothing)
{
	static const char *dirs[] = { "dlsnone0", "dlsnone1", "dlsnone2" };
	int i;

	for (i = 0; i < 3; i++)
	{
		dls_dropped(dirs[i], i);
		dls_late(2, 60);
		dls_late(0, 60);
		dls_late(-1, 0);
		dls_late(-1, 0);
		dls_late(2, 100);

		/* a second precache with nothing open does not end it */
		dls_precache();
		dls_late(2, 60);

		/* asked for again, it is resumed */
		strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/m.md2");
		Cvar_Set("allow_download", "1");
		cls.state = ca_connected;
		dls_precache();
		T_EQ_STR(dls_request(), "download models/fix265/m.md2 3");
		dls_chunk(2, 100);
		dls_holds("m.md2", "abcab");
		T_CHECK(!dls_there("m.tmp"));
	}

	dls_done();
}

/* a new name without a half file, and the command, end the skipping */
TEST(download_skins_precache_then_request)
{
	dls_dropped("dlsthen0", 0);
	dls_late(2, 60);
	strcpy(cl.configstrings[CS_MODELS + 2], "models/fix265/n.md2");
	dls_precache();
	T_EQ_STR(dls_request(), "download models/fix265/n.md2");
	dls_chunk(2, 100);
	T_CHECK(dls_there("n.md2"));
	dls_holds("m.tmp", "abc");

	dls_dropped("dlsthen1", 0);
	dls_late(2, 60);
	Cmd_TokenizeString("download models/fix265/d.md2", false);
	CL_Download_f();
	T_EQ_STR(dls_request(), "download models/fix265/d.md2");
	dls_chunk(2, 100);
	T_CHECK(dls_there("d.md2"));
	dls_holds("m.tmp", "abc");

	/* the hook between two tests ends it */
	dls_dropped("dlsthen2", 0);
	dls_late(2, 60);
	CL_ForgetDownloads();
	dls_chunk(-1, 0);
	T_CONSOLE_HAS("Server does not have this file");
	dls_done();
}
