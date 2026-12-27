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
 * The skins of a model in the download step (FIX265): they are asked for
 * only when their names lie inside the file, which is not written to.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"

void Z_Stats_f(void);

extern int precache_check, precache_model_skin;
extern byte *precache_model;
extern char fs_gamedir[MAX_OSPATH];
extern cvar_t *allow_download, *allow_download_models, *allow_download_maps,
	*allow_download_players, *allow_download_sounds;

#define DLS_HEADER ((int)sizeof(dmdl_t))

/* what the model after the one of the test asks for */
#define DLS_NEXT "download models/fix265/next.pcx\n"

static byte dls_netbuf[MAX_MSGLEN];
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

/* goes on as after a finished download */
static void
dls_next(void)
{
	CL_DownloadAnswered();
	CL_RequestNextDownload();
}

/* what CL_Precache_f does with an argument, but for the spawncount, with
   nothing asked for before it */
static void
dls_precache(void)
{
	SZ_Clear(&cls.netchan.message);
	CL_DownloadAnswered();
	CL_StartPrecache();
	precache_model = 0;
	precache_model_skin = 0;
	CL_RequestNextDownload();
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

	for (i = 0; i < DLS_CVARS; i++)
	{
		Cvar_Get(dls_cvars[i], "", 0);

		if (!dls_saved)
		{
			Q_strlcpy(dls_values[i], Cvar_VariableString(dls_cvars[i]),
					sizeof(dls_values[i]));
		}
	}

	dls_saved = true;
	Cvar_Set("cl_nodownload_list", "");

	/* not left to the code under test: a model another test kept */
	if (precache_model)
	{
		FS_FreeFile(precache_model);
		precache_model = NULL;
	}

	/* nor the names it asked for, which dls_blocks would count */
	CL_StartPrecache();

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
	allow_download = Cvar_Get("allow_download", "1", 0);
	allow_download_models = Cvar_Get("allow_download_models", "1", 0);
	allow_download_maps = Cvar_Get("allow_download_maps", "0", 0);
	allow_download_players = Cvar_Get("allow_download_players", "0", 0);
	allow_download_sounds = Cvar_Get("allow_download_sounds", "0", 0);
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
	CL_StartPrecache();
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	precache_check = 0;
	precache_model_skin = 0;
	FS_BuildGameSpecificSearchPath("");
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

/* logs the requests, going on after each as after a finished download,
   up to "begin" */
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
		dls_next();
	}

	T_CHECK(precache_model == NULL);
	T_EQ_INT(precache_model_skin, 0);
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

/* the precache with the first len bytes of dls_file as the model asks for
   what, and then for what the next model names */
static void
dls_asks(int len, const char *what)
{
	dls_write("m", len);
	dls_precache();
	dls_play();
	T_EQ_STR(dls_log, va("%s%s", what, DLS_NEXT));
	CL_StartPrecache(); /* frees the names asked for, for dls_blocks */
}

TEST(download_skins_valid)
{
	dls_level("dlsvalid");
	dls_model(2, DLS_HEADER);
	dls_name(0, "models/fix265/b.pcx");
	dls_name(1, "models/fix265/a.pcx");
	dls_asks(DLS_HEADER + 2 * MAX_SKINNAME, "download models/fix265/b.pcx\n"
		"download models/fix265/a.pcx\n");

	/* the names are not where the header ends: one entry later */
	dls_model(2, DLS_HEADER + MAX_SKINNAME);
	dls_name(1, "models/fix265/c.pcx");
	dls_name(2, "models/fix265/d.pcx");
	dls_asks(DLS_HEADER + 3 * MAX_SKINNAME, "download models/fix265/c.pcx\n"
		"download models/fix265/d.pcx\n");
	dls_done();
}

/* a skin that is there is passed over, and the walk goes on */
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
	dls_model(0, 0x7fffffff);
	dls_asks(DLS_HEADER, "");
	dls_model(0, -1);
	dls_asks(DLS_HEADER, "");
	dls_done();
}

/* none of these asks for a skin, though the entries in the file have names */
TEST(download_skins_outside)
{
	static const struct
	{
		int count, ofs;
	} bad[] = {
		/* a count too large, by one and by far; the product wraps */
		{ 3, DLS_HEADER },
		{ 0x7fffffff, DLS_HEADER },
		{ 0x04000000, DLS_HEADER },
		{ 0x02000001, DLS_HEADER },
		/* an offset past the end, or so that the sum wraps */
		{ 1, DLS_HEADER + 2 * MAX_SKINNAME },
		{ 1, DLS_HEADER + 2 * MAX_SKINNAME + 1 },
		{ 1, 0x7fffffff },
		{ 1, 0x7fffffc0 },
		/* an entry that crosses the end */
		{ 1, DLS_HEADER + MAX_SKINNAME + 1 },
		{ 2, DLS_HEADER + 1 },
		/* negative values */
		{ -1, DLS_HEADER },
		{ (-0x7fffffff - 1), DLS_HEADER },
		{ 1, -1 },
		{ 1, -MAX_SKINNAME },
		{ 1, (-0x7fffffff - 1) },
		{ -1, -1 },
	};
	size_t i;

	dls_level("dlsout");

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		dls_model(bad[i].count, bad[i].ofs);
		dls_name(0, "models/fix265/a.pcx");
		dls_name(1, "models/fix265/b.pcx");
		dls_asks(DLS_HEADER + 2 * MAX_SKINNAME, "");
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
	int blocks;

	dls_level("dlsshort");
	blocks = dls_blocks();

	for (i = 0; i < sizeof(lens) / sizeof(lens[0]); i++)
	{
		dls_model(1, DLS_HEADER);
		dls_asks(lens[i], "");
		T_EQ_INT(dls_blocks(), blocks);
	}

	dls_done();
}

/* another identifier or version: freed, and the next model is read */
TEST(download_skins_not_a_model)
{
	int blocks;

	dls_level("dlsnot");
	blocks = dls_blocks();
	dls_model(1, DLS_HEADER);
	dls_name(0, "models/fix265/a.pcx");
	dls_file[0] = 'X';
	dls_asks(DLS_HEADER + MAX_SKINNAME, "");
	T_EQ_INT(dls_blocks(), blocks);
	dls_model(1, DLS_HEADER);
	dls_name(0, "models/fix265/a.pcx");
	dls_file[4] = ALIAS_VERSION + 1;
	dls_asks(DLS_HEADER + MAX_SKINNAME, "");
	T_EQ_INT(dls_blocks(), blocks);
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
	dls_next();
	T_EQ_STR(dls_request(), "download models/fix265/b.pcx");
	T_REQUIRE(precache_model != NULL);
	T_EQ_MEM(precache_model, dls_file, len);
	dls_next();
	dls_play();
	T_EQ_STR(dls_log, DLS_NEXT);
	dls_done();
}

/* a model kept while a skin downloads is freed by a new precache */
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
	T_EQ_STR(dls_request(), "download models/fix265/c.pcx");
	T_EQ_INT(dls_blocks(), blocks + 2); /* the model, and the name asked for */
	CL_StartPrecache();
	T_CHECK(precache_model == NULL);
	T_EQ_INT(dls_blocks(), blocks);
	dls_done();
}
