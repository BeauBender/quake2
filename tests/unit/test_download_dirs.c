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
 * A download's directory step and open (FIX262, src/client/cl_download.c).
 *
 * CL_ParseDownload makes the temporary file's directories with
 * FS_CreatePathTry (TASK299), which refuses where FS_CreatePath ended
 * the client. These tests hold what is left: the refusal says that the
 * directory could not be made; a refused download leaves no directory
 * made for it; a textures/ that is a link to a directory keeps working;
 * and in the sky and texture stages a download whose file cannot be
 * opened is not asked for again without end.
 *
 * =======================================================================
 */

#include <sys/resource.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#include "test.h"
#include "../../src/client/header/client.h"

void CL_ParseDownload(void);
void CL_DownloadFileName(char *dest, int destlen, char *fn);

extern int precache_check;
extern int precache_tex;
extern cvar_t *allow_download;
extern cvar_t *allow_download_maps;

/* as in cl_download.c */
#define F262_ENV_CNT (CS_PLAYERSKINS + MAX_CLIENTS * 5)
#define F262_TEXTURE_CNT (F262_ENV_CNT + 13)

static byte f262net[MAX_MSGLEN];
static byte f262sv[64];

/* the write directory is <tmp>/data/baseq2: a test before may have left
   a mod active, whose directory is under build/ */
static void
f262_base(void)
{
	char base[MAX_OSPATH];

	Com_sprintf(base, sizeof(base), "%s/data/baseq2", t_tmpdir());

	if (strcmp(FS_Gamedir(), base) != 0)
	{
		FS_BuildGameSpecificSearchPath("");
	}

	T_REQUIRE(strcmp(FS_Gamedir(), base) == 0);
}

static void
f262_reset(const char *name, const char *tmpname)
{
	f262_base();
	memset(&cls, 0, sizeof(cls));
	SZ_Init(&cls.netchan.message, f262net, sizeof(f262net));
	cl_nodownload_list = Cvar_Get("cl_nodownload_list", "", 0);
	Cvar_Set("cl_nodownload_list", "");
	Q_strlcpy(cls.downloadname, name, sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, tmpname, sizeof(cls.downloadtempname));
}

/* one svc_download payload, as CL_ParseServerMessage leaves it */
static void
f262_send(int size, int percent, const char *data)
{
	SZ_Init(&net_message, f262sv, sizeof(f262sv));
	MSG_WriteShort(&net_message, size);
	MSG_WriteByte(&net_message, percent);
	SZ_Write(&net_message, data, size > 0 ? size : 0);
	MSG_BeginReading(&net_message);
}

/* <gamedir>/rel */
static const char *
f262_path(const char *rel)
{
	static char path[MAX_OSPATH];

	f262_base();
	Com_sprintf(path, sizeof(path), "%s/%s", FS_Gamedir(), rel);
	return path;
}

static qboolean
f262_exists(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0;
}

/* The happy path: the directories are made and the file is there. */
TEST(download_dir_happy_path)
{
	f262_reset("f262h/a/b/x.pcx", "f262h/a/b/x.tmp");
	f262_send(3, 100, "abc");
	t_console_reset();
	CL_ParseDownload();

	T_CHECK(cls.download == NULL);
	T_CHECK(f262_exists(f262_path("f262h/a/b/x.pcx")));
	T_CHECK(!f262_exists(f262_path("f262h/a/b/x.tmp")));
	T_CHECK(!strstr(t_console(), "Failed"));

	/* the upscale tests count the images in the write directory */
	Sys_Remove(f262_path("f262h/a/b/x.pcx"));
	rmdir(f262_path("f262h/a/b"));
	rmdir(f262_path("f262h/a"));
	rmdir(f262_path("f262h"));
}

/* A file where a directory goes: refused, saying so, and nothing made. */
TEST(download_dir_file_at_component)
{
	t_write_file("data/baseq2/f262f", "x", 1);
	f262_reset("f262f/a/x.pcx", "f262f/a/x.tmp");
	f262_send(3, 100, "abc");
	t_console_reset();
	CL_ParseDownload();

	T_CHECK(cls.download == NULL);
	T_CONSOLE_HAS("Could not make the directory for f262f/a/x.tmp");
	T_EQ_INT(net_message.readcount, net_message.cursize);
}

/* A directory that cannot be written: refused, saying so, nothing made
   below it. */
TEST(download_dir_unwritable)
{
	const char *ro = f262_path("f262ro");
	char rodir[MAX_OSPATH];

	Q_strlcpy(rodir, ro, sizeof(rodir));
	mkdir(rodir, 0755);
	T_REQUIRE(chmod(rodir, 0555) == 0);

	f262_reset("f262ro/a/x.pcx", "f262ro/a/x.tmp");
	f262_send(3, 100, "abc");
	t_console_reset();
	CL_ParseDownload();

	T_CHECK(cls.download == NULL);
	T_CONSOLE_HAS("Could not make the directory for f262ro/a/x.tmp");
	T_CHECK(!f262_exists(f262_path("f262ro/a")));

	chmod(rodir, 0755);
}

/* Runs a download of name whose open fails after its directories were
   made: the process has no file descriptor left (EMFILE), which mkdir and
   rmdir do not need. */
static void
f262_download_no_fd(const char *name, const char *tmpname)
{
	struct rlimit old, low;
	int fds[64];
	int n = 0;
	int fd;

	f262_reset(name, tmpname);
	f262_send(3, 100, "abc");
	t_console_reset();

	if (getrlimit(RLIMIT_NOFILE, &old) != 0)
	{
		T_CHECK(!"getrlimit");
		return;
	}

	low = old;
	low.rlim_cur = 64;

	if (setrlimit(RLIMIT_NOFILE, &low) != 0)
	{
		T_CHECK(!"setrlimit");
		return;
	}

	while (n < 64 && (fd = open("/dev/null", O_RDONLY)) >= 0)
	{
		fds[n++] = fd;
	}

	CL_ParseDownload();

	while (n > 0)
	{
		close(fds[--n]);
	}

	setrlimit(RLIMIT_NOFILE, &old);
}

/* A download refused after its directories were made leaves none of them,
   and keeps those that were there. */
TEST(download_dir_refused_leaves_none)
{
	char made[MAX_OSPATH];

	Q_strlcpy(made, f262_path("f262k"), sizeof(made));
	mkdir(made, 0755);

	f262_download_no_fd("f262k/new/deeper/x.pcx", "f262k/new/deeper/x.tmp");

	T_CHECK(cls.download == NULL);
	T_CONSOLE_HAS("Failed to open f262k/new/deeper/x.tmp");
	T_CHECK(!f262_exists(f262_path("f262k/new")));
	T_CHECK(f262_exists(f262_path("f262k")));
}

/* textures/ a link to a directory elsewhere: downloads land in the link's
   target, and a refused one removes what it made there, never the link. */
TEST(download_dir_linked_textures)
{
	char target[MAX_OSPATH];
	char link[MAX_OSPATH];
	char landed[MAX_OSPATH];
	struct stat st;

	Com_sprintf(target, sizeof(target), "%s/f262target", t_tmpdir());
	mkdir(target, 0755);
	Q_strlcpy(link, f262_path("textures"), sizeof(link));
	rmdir(link); /* an empty real one another test left */

	if (lstat(link, &st) != 0)
	{
		T_REQUIRE(symlink(target, link) == 0);
	}

	T_REQUIRE(lstat(link, &st) == 0);

	if (!S_ISLNK(st.st_mode))
	{
		/* another test made a real textures/; this one needs the link */
		t_fail(__FILE__, __LINE__, "textures/ is not a link");
		return;
	}

	f262_reset("textures/f262l/x.wal", "textures/f262l/x.tmp");
	f262_send(3, 100, "abc");
	t_console_reset();
	CL_ParseDownload();

	T_CHECK(cls.download == NULL);
	Com_sprintf(landed, sizeof(landed), "%s/f262l/x.wal", target);
	T_CHECK(f262_exists(landed));
	T_CHECK(!strstr(t_console(), "Failed"));

	f262_download_no_fd("textures/f262r/a/x.wal", "textures/f262r/a/x.tmp");
	T_CONSOLE_HAS("Failed to open textures/f262r/a/x.tmp");
	Com_sprintf(landed, sizeof(landed), "%s/f262r", target);
	T_CHECK(!f262_exists(landed));
	T_REQUIRE(lstat(link, &st) == 0);
	T_CHECK(S_ISLNK(st.st_mode));

	unlink(link);
}

/* The smallest map CM_LoadMap takes, with one texinfo; returns its name. */
static const char *
f262_write_map(const char *texture, unsigned *checksum)
{
	static byte buf[2048];
	static char name[MAX_QPATH];
	static int serial;
	char rel[MAX_OSPATH];
	const char *ents = "{\n\"classname\" \"worldspawn\"\n}\n";
	dheader_t *h = (dheader_t *)buf;
	dplane_t plane;
	dnode_t node;
	texinfo_t tex;
	dleaf_t leafs[2];
	unsigned short leafbrush = 0;
	dmodel_t model;
	dbrush_t brush;
	dbrushside_t side;
	darea_t area;
	int ofs = sizeof(dheader_t);

	memset(buf, 0, sizeof(buf));
	memset(&plane, 0, sizeof(plane));
	memset(&node, 0, sizeof(node));
	memset(&tex, 0, sizeof(tex));
	memset(leafs, 0, sizeof(leafs));
	memset(&model, 0, sizeof(model));
	memset(&brush, 0, sizeof(brush));
	memset(&side, 0, sizeof(side));
	memset(&area, 0, sizeof(area));

	plane.normal[0] = 1;
	plane.type = PLANE_X;
	node.children[0] = -2;
	node.children[1] = -1;
	Q_strlcpy(tex.texture, texture, sizeof(tex.texture));
	leafs[0].contents = CONTENTS_SOLID;
	leafs[0].cluster = -1;
	leafs[0].numleafbrushes = 1;
	leafs[1].cluster = 0;
	VectorSet(model.mins, -64, -64, -64);
	VectorSet(model.maxs, 64, 64, 64);
	brush.numsides = 1;
	brush.contents = CONTENTS_SOLID;

	h->ident = IDBSPHEADER;
	h->version = BSPVERSION;

#define LUMP(N, PTR, LEN) \
	do { \
		h->lumps[N].fileofs = ofs; \
		h->lumps[N].filelen = (LEN); \
		memcpy(buf + ofs, (PTR), (LEN)); \
		ofs += ((LEN) + 3) & ~3; \
	} while (0)

	LUMP(LUMP_ENTITIES, ents, (int)strlen(ents) + 1);
	LUMP(LUMP_PLANES, &plane, (int)sizeof(plane));
	LUMP(LUMP_NODES, &node, (int)sizeof(node));
	LUMP(LUMP_TEXINFO, &tex, (int)sizeof(tex));
	LUMP(LUMP_LEAFS, leafs, (int)sizeof(leafs));
	LUMP(LUMP_LEAFBRUSHES, &leafbrush, (int)sizeof(leafbrush));
	LUMP(LUMP_MODELS, &model, (int)sizeof(model));
	LUMP(LUMP_BRUSHES, &brush, (int)sizeof(brush));
	LUMP(LUMP_BRUSHSIDES, &side, (int)sizeof(side));
	LUMP(LUMP_AREAS, &area, (int)sizeof(area));

#undef LUMP

	Com_sprintf(name, sizeof(name), "maps/t_f262_%d.bsp", serial++);
	Com_sprintf(rel, sizeof(rel), "data/baseq2/%s", name);
	t_write_file(rel, buf, ofs);
	CM_LoadMap(name, true, checksum);
	return name;
}

/* The last request the client wrote, "" for none; "begin" when it is
   done with the map. */
static const char *
f262_request(void)
{
	static char out[MAX_OSPATH];
	const char *s;

	out[0] = '\0';

	if (cls.netchan.message.cursize > 0)
	{
		MSG_BeginReading(&cls.netchan.message);

		while (cls.netchan.message.readcount < cls.netchan.message.cursize &&
			MSG_ReadByte(&cls.netchan.message) == clc_stringcmd)
		{
			s = MSG_ReadString(&cls.netchan.message);
			Q_strlcpy(out, s, sizeof(out));
		}
	}

	SZ_Clear(&cls.netchan.message);
	return out;
}

/* The sky and texture stages with one file that cannot be opened (a
   directory stands at its temporary name): every other file arrives,
   that one is asked for once, and the client says begin. Without a
   bound on the requests, the stage asks for the same file again and
   again. */
static void
f262_stages(const char *sky, const char *texture, const char *blocked)
{
	unsigned checksum = 0;
	char names[64][MAX_OSPATH];
	const char *req;
	char path[MAX_OSPATH];
	int asked = 0;
	int i, j;
	qboolean begun = false;

	f262_base();
	memset(&cl, 0, sizeof(cl));
	allow_download = Cvar_Get("allow_download", "1", 0);
	allow_download_maps = Cvar_Get("allow_download_maps", "1", 0);
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_maps", "1");

	Q_strlcpy(cl.configstrings[CS_MODELS + 1], f262_write_map(texture, &checksum),
		sizeof(cl.configstrings[0]));
	Com_sprintf(cl.configstrings[CS_MAPCHECKSUM], sizeof(cl.configstrings[0]),
		"%i", (int)checksum);
	Q_strlcpy(cl.configstrings[CS_SKY], sky, sizeof(cl.configstrings[0]));

	Q_strlcpy(path, f262_path(blocked), sizeof(path));
	FS_CreatePath(path);
	mkdir(path, 0755);

	f262_reset("", "");
	cls.state = ca_connected;
	precache_check = F262_ENV_CNT + 1;
	CL_RequestNextDownload();

	for (i = 0; i < 40; i++)
	{
		req = f262_request();

		if (!strncmp(req, "begin", 5))
		{
			begun = true;
			break;
		}

		T_REQUIRE(!strncmp(req, "download ", 9));

		for (j = 0; j < asked; j++)
		{
			if (!strcmp(names[j], req + 9))
			{
				t_fail(__FILE__, __LINE__, "asked for %s again", req + 9);
				goto out;
			}
		}

		Q_strlcpy(names[asked++], req + 9, sizeof(names[0]));
		f262_send(3, 100, "abc");
		CL_ParseDownload();
	}

out:
	T_CHECK(begun);
	cls.state = ca_disconnected;
	rmdir(path);

	/* what arrived goes again: the upscale tests count the images in
	   the write directory */
	for (j = 0; j < asked; j++)
	{
		Sys_Remove(f262_path(names[j]));
	}

	rmdir(f262_path("env"));

	/* textures/ goes again, for download_dir_linked_textures */
	Com_sprintf(path, sizeof(path), "textures/%s.wal", texture);
	Sys_Remove(f262_path(path));
	Com_sprintf(path, sizeof(path), "textures/%s", texture);
	*strrchr(path, '/') = '\0';
	rmdir(f262_path(path));
	rmdir(f262_path("textures"));
}

TEST(download_dir_sky_stage_no_endless_retry)
{
	f262_stages("f262s", "f262s/wall", "env/f262sbk.tmp");
}

TEST(download_dir_texture_stage_no_endless_retry)
{
	f262_stages("f262t", "f262t/wall", "textures/f262t/wall.tmp");
}

/* A download refused while in a game (a player's "download", or one a
   server sends unasked) leaves the sky and texture stages of the next
   map as they are: that map still asks for its sky. */
TEST(download_dir_refusal_in_game_next_map)
{
	unsigned checksum = 0;
	const char *req;

	t_write_file("data/baseq2/f262m", "x", 1);
	f262_base();
	memset(&cl, 0, sizeof(cl));
	allow_download = Cvar_Get("allow_download", "1", 0);
	allow_download_maps = Cvar_Get("allow_download_maps", "1", 0);
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_maps", "1");
	Q_strlcpy(cl.configstrings[CS_MODELS + 1], f262_write_map("f262m/wall", &checksum),
		sizeof(cl.configstrings[0]));
	Com_sprintf(cl.configstrings[CS_MAPCHECKSUM], sizeof(cl.configstrings[0]),
		"%i", (int)checksum);
	Q_strlcpy(cl.configstrings[CS_SKY], "f262m", sizeof(cl.configstrings[0]));

	/* f262m is a file: the directory cannot be made, the download is
	   refused */
	f262_reset("f262m/a/x.pcx", "f262m/a/x.tmp");
	cls.state = ca_active;
	precache_check = F262_TEXTURE_CNT + 999;
	f262_send(3, 100, "abc");
	CL_ParseDownload();

	/* the next map */
	f262_reset("", "");
	cls.state = ca_connected;
	precache_check = CS_MODELS;
	CL_RequestNextDownload();
	req = f262_request();
	T_CHECK(!strncmp(req, "download env/f262m", 18));

	cls.state = ca_disconnected;
	Sys_Remove(f262_path("f262m"));
}

/* The same for a file the server says twice it does not have, while in
   a game: the next precache (CL_Precache_f) starts its sky and texture
   stages afresh. */
TEST(download_dir_missing_in_game_next_map)
{
	unsigned checksum = 0;
	const char *req;

	f262_base();
	memset(&cl, 0, sizeof(cl));
	allow_download = Cvar_Get("allow_download", "1", 0);
	allow_download_maps = Cvar_Get("allow_download_maps", "1", 0);
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_maps", "1");
	Q_strlcpy(cl.configstrings[CS_MODELS + 1], f262_write_map("f262n/wall", &checksum),
		sizeof(cl.configstrings[0]));
	Com_sprintf(cl.configstrings[CS_MAPCHECKSUM], sizeof(cl.configstrings[0]),
		"%i", (int)checksum);
	Q_strlcpy(cl.configstrings[CS_SKY], "f262n", sizeof(cl.configstrings[0]));

	/* the second "does not have it" skips the file, whatever the first
	   left */
	f262_reset("f262n/x.pcx", "f262n/x.tmp");
	cls.state = ca_active;
	precache_check = F262_TEXTURE_CNT + 999;
	f262_send(-1, 0, "");
	CL_ParseDownload();
	f262_send(-1, 0, "");
	CL_ParseDownload();

	/* the next map */
	f262_reset("", "");
	cls.state = ca_connected;
	CL_StartPrecache();
	CL_RequestNextDownload();
	req = f262_request();
	T_CHECK(!strncmp(req, "download env/f262n", 18));

	/* a chunk clears the second try for the tests after this one; with
	   no name it opens nothing */
	f262_reset("", "");
	cls.state = ca_disconnected;
	f262_send(3, 100, "abc");
	CL_ParseDownload();
}
