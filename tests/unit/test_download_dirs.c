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
 * The f263_ part (FIX263, FIX268) holds that a precache asks for each
 * name once, whatever ends its download, and drops none, and that no two
 * names share a temporary file.
 *
 * The f267_ part (FIX267) holds that no two requests are out at once, so
 * that each answer goes to the name it was asked for: what a precache, a
 * typed download, a serverdata or the end of the connection does while a
 * download is under way.
 *
 * =======================================================================
 */

#include <sys/resource.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "level_server.h"
#include "../../src/client/header/client.h"

void CL_ParseDownload(void);
void CL_DownloadFileName(char *dest, int destlen, char *fn);

extern char fs_gamedir[MAX_OSPATH];
extern int precache_check;
extern int precache_model_skin;
extern cvar_t *allow_download;
extern cvar_t *allow_download_maps;
extern cvar_t *allow_download_models;
extern cvar_t *allow_download_players;
extern cvar_t *allow_download_sounds;

/* as in cl_download.c */
#define F262_ENV_CNT (CS_PLAYERSKINS + MAX_CLIENTS * 5)
#define F262_TEXTURE_CNT (F262_ENV_CNT + 13)

static byte f262net[MAX_MSGLEN];
static byte f262sv[MAX_MSGLEN];

/* the write directory is <tmp>/data/baseq2: a test before may have left
   a mod active */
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
	Q_strlcpy(cls.downloaddir, FS_Gamedir(), sizeof(cls.downloaddir));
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

	/* a "." or nothing between two '/' names no directory (FIX267) */
	f262_download_no_fd("f262k/new/./x.pcx", "f262k/new/./x.tmp");
	T_CHECK(!f262_exists(f262_path("f262k/new")));
	f262_download_no_fd("f262k/./new/mid//deeper/./x.pcx",
		"f262k/./new/mid//deeper/./x.tmp");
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

/* The smallest map CM_LoadMap takes, with one texinfo for each texture;
   returns its name. */
static const char *
f263_write_map(const char *const *textures, int count, unsigned *checksum)
{
	static byte buf[2048 + MAX_MAP_TEXINFO * sizeof(texinfo_t)];
	static texinfo_t tex[MAX_MAP_TEXINFO];
	static char name[MAX_QPATH];
	static int serial;
	char rel[MAX_OSPATH];
	const char *ents = "{\n\"classname\" \"worldspawn\"\n}\n";
	dheader_t *h = (dheader_t *)buf;
	dplane_t plane;
	dnode_t node;
	dleaf_t leafs[2];
	unsigned short leafbrush = 0;
	dmodel_t model;
	dbrush_t brush;
	dbrushside_t side;
	darea_t area;
	int ofs = sizeof(dheader_t);
	int i;

	memset(buf, 0, sizeof(buf));
	memset(&plane, 0, sizeof(plane));
	memset(&node, 0, sizeof(node));
	memset(tex, 0, sizeof(tex));
	memset(leafs, 0, sizeof(leafs));
	memset(&model, 0, sizeof(model));
	memset(&brush, 0, sizeof(brush));
	memset(&side, 0, sizeof(side));
	memset(&area, 0, sizeof(area));

	plane.normal[0] = 1;
	plane.type = PLANE_X;
	node.children[0] = -2;
	node.children[1] = -1;

	for (i = 0; i < count; i++)
	{
		Q_strlcpy(tex[i].texture, textures[i], sizeof(tex[i].texture));
	}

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
	LUMP(LUMP_TEXINFO, tex, count * (int)sizeof(tex[0]));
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

static const char *
f262_write_map(const char *texture, unsigned *checksum)
{
	return f263_write_map(&texture, 1, checksum);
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
	f262_stages("f262s", "f262s/wall", "env/f262sbk.tga.tmp");
}

TEST(download_dir_texture_stage_no_endless_retry)
{
	f262_stages("f262t", "f262t/wall", "textures/f262t/wall.wal.tmp");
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
	cls.state = ca_disconnected;
}

/* ---- each name once, and a temporary file of its own (FIX263, FIX268) ---- */

/* how a download ends */
enum
{
	F263_ARRIVES,
	F263_MISSING,   /* the server does not have it */
	F263_HALF,      /* nor the rest of it, after a chunk */
	F263_DIRECTORY, /* a file stands where its directory goes */
	F263_OPEN,      /* a directory where its temporary file goes */
	F263_RENAME,    /* a directory where it goes itself */
	F263_ENDINGS
};

/* what f263_level's precache asks for, in the order of the stages */
static const char f263_names[] =
	"models/f263x/m.md2\n"
	"sound/f263x/s.wav\n"
	"pics/f263x/p.pcx\n"
	"players/f263x/tris.md2\n"
	"players/f263x/weapon.md2\n"
	"players/f263x/weapon.pcx\n"
	"players/f263x/k.pcx\n"
	"players/f263x/k_i.pcx\n"
	"env/f263x/srt.tga\n" "env/f263x/srt.pcx\n"
	"env/f263x/sbk.tga\n" "env/f263x/sbk.pcx\n"
	"env/f263x/slf.tga\n" "env/f263x/slf.pcx\n"
	"env/f263x/sft.tga\n" "env/f263x/sft.pcx\n"
	"env/f263x/sup.tga\n" "env/f263x/sup.pcx\n"
	"env/f263x/sdn.tga\n" "env/f263x/sdn.pcx\n"
	"textures/f263x/t.wal\n"
	"textures/f263x/u.wal\n";

/* copies the first name of a list, one a line; returns the rest */
static const char *
f263_next(const char *list, char *name)
{
	size_t len = strcspn(list, "\n");

	memcpy(name, list, len);
	name[len] = '\0';
	return list + len + 1;
}

/* a precache of the map with these textures and nothing else */
static void
f263_connect(const char *sky, const char *const *textures, int count)
{
	unsigned checksum = 0;

	f262_base();
	memset(&cl, 0, sizeof(cl));
	allow_download = Cvar_Get("allow_download", "1", 0);
	allow_download_maps = Cvar_Get("allow_download_maps", "1", 0);
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_maps", "1");
	Q_strlcpy(cl.configstrings[CS_MODELS + 1], f263_write_map(textures, count, &checksum),
		sizeof(cl.configstrings[0]));
	Com_sprintf(cl.configstrings[CS_MAPCHECKSUM], sizeof(cl.configstrings[0]),
		"%i", (int)checksum);
	Q_strlcpy(cl.configstrings[CS_SKY], sky, sizeof(cl.configstrings[0]));

	f262_reset("", "");
	cls.state = ca_connected;
}

/* what CL_Precache_f does with an argument, but for the spawncount */
static void
f263_precache(void)
{
	CL_StartPrecache();
	precache_model_skin = 0;
	CL_RequestNextDownload();
}

/* Ends every download as how, up to begin. Each name of want is asked for
   once, in that order. */
static void
f263_play(int how, const char *want)
{
	t_text_t got = {0};
	const char *req = "";
	int n;

	for (n = 0; n < 64; n++)
	{
		req = f262_request();

		if (strncmp(req, "download ", 9) != 0)
		{
			break;
		}

		t_text_printf(&got, "%s\n", req + 9);

		if (how == F263_HALF)
		{
			f262_send(3, 50, "abc");
			CL_ParseDownload();
		}

		if ((how == F263_HALF) || (how == F263_MISSING))
		{
			f262_send(-1, 0, "");
		}
		else
		{
			f262_send(3, 100, "abc");
		}

		CL_ParseDownload();
	}

	if (strncmp(req, "begin ", 6) || strcmp(got.data ? got.data : "", want))
	{
		t_fail(__FILE__, __LINE__, "ending %d, last \"%s\", asked for\n%swant\n%s",
			how, req, got.data ? got.data : "", want);
	}

	t_text_free(&got);
}

/* removes the names of a list, their temporary files (the old name too, so
   that a red test leaves nothing) and directories */
static void
f263_clear(const char *list)
{
	char name[MAX_OSPATH], old[MAX_OSPATH];

	while (*list)
	{
		list = f263_next(list, name);
		remove(f262_path(name));
		remove(f262_path(va("%s.tmp", name)));
		COM_StripExtension(name, old);
		remove(f262_path(va("%s.tmp", old)));

		while (strrchr(name, '/'))
		{
			*strrchr(name, '/') = '\0';
			remove(f262_path(name));
		}
	}
}

/* A level that names each thing twice, of which none is there; with last,
   only the skin of the last player slot, the sky and the textures. Its
   precache, each download ending as how. */
static void
f263_level(int how, qboolean last)
{
	static const char *textures[] = {"f263x/t", "f263x/t", "f263x/u", "f263x/t"};
	const char *want = last ? strstr(f263_names, "players/") : f263_names;
	const char *list, *said;
	char name[MAX_OSPATH];
	char players[8], models[8], sounds[8];
	int i, count;

	f263_clear(f263_names);

	/* what is in the way */
	for (list = want; *list && (how >= F263_DIRECTORY); )
	{
		list = f263_next(list, name);

		if (how == F263_DIRECTORY)
		{
			*strrchr(name, '/') = '\0';
			t_write_file(va("data/baseq2/%s", name), "x", 1);
			continue;
		}

		Q_strlcat(name, (how == F263_OPEN) ? ".tmp" : "", sizeof(name));
		FS_CreatePath(f262_path(name));
		T_REQUIRE(mkdir(f262_path(name), 0755) == 0);
	}

	f263_connect("f263x/s", textures, 4);
	allow_download_players = Cvar_Get("allow_download_players", "0", 0);
	allow_download_models = Cvar_Get("allow_download_models", "1", 0);
	allow_download_sounds = Cvar_Get("allow_download_sounds", "1", 0);
	Q_strlcpy(players, allow_download_players->string, sizeof(players));
	Q_strlcpy(models, allow_download_models->string, sizeof(models));
	Q_strlcpy(sounds, allow_download_sounds->string, sizeof(sounds));
	Cvar_Set("allow_download_players", "1");
	Cvar_Set("allow_download_models", "1");
	Cvar_Set("allow_download_sounds", "1");
	strcpy(cl.configstrings[CS_PLAYERSKINS + MAX_CLIENTS - 1], "n\\f263x/k");

	for (i = 0; !last && (i < 2); i++)
	{
		strcpy(cl.configstrings[CS_PLAYERSKINS + i], "n\\f263x/k");
		strcpy(cl.configstrings[CS_MODELS + 2 + i], "models/f263x/m.md2");
		strcpy(cl.configstrings[CS_SOUNDS + 1 + i], "f263x/s.wav");
		strcpy(cl.configstrings[CS_IMAGES + 1 + i], "f263x/p");
	}

	t_console_reset();
	f263_precache();
	f263_play(how, want);

	for (list = want, count = 0; *list; count++)
	{
		list = f263_next(list, name);
		T_EQ_INT(f262_exists(f262_path(name)), (how == F263_ARRIVES) || (how == F263_RENAME));
		T_EQ_INT(f262_exists(f262_path(va("%s.tmp", name))), (how == F263_HALF) || (how == F263_OPEN));
	}

	for (said = t_console(); (said = strstr(said, "failed to rename")) != NULL; said++)
	{
		count--;
	}

	T_CHECK((count == 0) == (how == F263_RENAME));

	cls.state = ca_disconnected;
	f263_clear(f263_names);
	Cvar_Set("allow_download_players", players);
	Cvar_Set("allow_download_models", models);
	Cvar_Set("allow_download_sounds", sounds);
}

/* Whatever ends the downloads, each name is asked for once, in every stage,
   and no other is dropped for it. A failed rename is said once and leaves
   no temporary file. */
TEST(download_asked_once)
{
	int how;

	for (how = 0; how < F263_ENDINGS; how++)
	{
		f263_level(how, false);
	}
}

/* The last slot's last file takes the index to the end of the stages before
   the sky: the sky and the textures are asked for all the same. */
TEST(download_last_player_slot)
{
	int how;

	for (how = 0; how < F263_ENDINGS; how++)
	{
		f263_level(how, true);
	}
}

/* the names of the sky, one a line */
static void
f263_sky(t_text_t *list, const char *sky)
{
	static const char *suf[] = {"rt", "bk", "lf", "ft", "up", "dn"};
	int i;

	for (i = 0; i < 6; i++)
	{
		t_text_printf(list, "env/%s%s.tga\nenv/%s%s.pcx\n", sky, suf[i], sky, suf[i]);
	}
}

/* The most textures a map can have, and the server has none of them: every
   one is asked for, once. */
TEST(download_every_texture_missing)
{
	static char names[MAX_MAP_TEXINFO][32];
	static const char *textures[MAX_MAP_TEXINFO];
	int i;

	for (i = 0; i < MAX_MAP_TEXINFO; i++)
	{
		Com_sprintf(names[i], sizeof(names[i]), "f263y/%d", i);
		textures[i] = names[i];
	}

	f263_connect("f263y", textures, MAX_MAP_TEXINFO);
	f263_precache();

	/* the sky first */
	for (i = -12; i < MAX_MAP_TEXINFO; i++)
	{
		const char *req = f262_request();

		if (strcmp(req, va("download textures/f263y/%d.wal", i)) &&
			((i >= 0) || strncmp(req, "download env/f263y", 18)))
		{
			t_fail(__FILE__, __LINE__, "request %d is \"%s\"", i, req);
			break;
		}

		f262_send(-1, 0, "");
		CL_ParseDownload();
	}

	T_CHECK(!strncmp(f262_request(), "begin ", 6));
	cls.state = ca_disconnected;
}

/* The server did not have a file in the game before: the precache command
   starts with nothing left of it, and so does the one after it, which asks
   for the same names again. */
TEST(download_precache_starts_clean)
{
	static const char *textures[] = {"f263p/a", "f263p/b"};
	t_text_t want = {0};
	int i;

	f263_sky(&want, "f263p");
	t_text_printf(&want, "textures/f263p/a.wal\ntextures/f263p/b.wal\n");
	f263_connect("f263p", textures, 2);

	cls.state = ca_active;
	precache_check = F262_TEXTURE_CNT + 999;
	f262_send(-1, 0, "");
	CL_ParseDownload();
	cls.state = ca_connected;

	stub_client_precache();

	for (i = 0; i < 2; i++)
	{
		char cmd[] = "precache 1";

		Cmd_ExecuteString(cmd);
		f263_play(F263_MISSING, want.data);
	}

	Cmd_RemoveCommand("precache");
	cls.state = ca_disconnected;
	t_text_free(&want);
}

/* A name of MAX_QPATH or more is never found again once it is there: it is
   asked for once all the same. */
TEST(download_long_name_asked_once)
{
	static const char *textures[] = {"f263q/t"};
	char sky[MAX_QPATH];
	t_text_t want = {0};

	memset(sky, 'q', sizeof(sky) - 1);
	sky[sizeof(sky) - 1] = '\0';
	f263_sky(&want, sky);
	t_text_printf(&want, "textures/f263q/t.wal\n");
	f263_clear(want.data);
	f263_connect(sky, textures, 1);
	f263_precache();
	f263_play(F263_ARRIVES, want.data);
	cls.state = ca_disconnected;
	f263_clear(want.data);
	t_text_free(&want);
}

/* asks for a name in a new precache; the request is the name and offset */
static void
f263_ask(const char *name, const char *offset)
{
	CL_StartPrecache();
	T_CHECK(!CL_CheckOrDownloadFile(name));
	T_EQ_STR(f262_request(), va("download %s%s", name, offset));
}

static void
f263_holds(const char *name, const char *want)
{
	char got[16] = "";
	FILE *f = fopen(f262_path(name), "rb");

	if (f)
	{
		got[fread(got, 1, sizeof(got) - 1, f)] = '\0';
		fclose(f);
	}

	if (strcmp(got, want))
	{
		t_fail(__FILE__, __LINE__, "%s holds \"%s\", want \"%s\"", name, got, want);
	}
}

/* Pairs of names that are the same up to a '.', which had one temporary
   file: the second starts at its beginning, and the half file of the first
   is resumed for the first alone. A file under the old temporary name is
   for neither, and stays. */
TEST(download_temp_files_apart)
{
	static const char *pairs[][3] = {
		{"textures/f263.d/x.wal", "textures/f263.d/y.wal", "textures/f263.tmp"},
		{"env/f263_rt.tga", "env/f263_rt.pcx", "env/f263_rt.tmp"},
		{"maps/f263.a.bsp", "maps/f263.b.bsp", "maps/f263.tmp"},
	};
	size_t i;

	for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
	{
		const char *a = pairs[i][0], *b = pairs[i][1], *old = pairs[i][2];
		char both[2 * MAX_QPATH];

		f262_reset("", "");
		FS_CreatePath(f262_path(a));
		t_write_file(va("data/baseq2/%s", old), "old", 3);

		/* the connection ends in the middle of the first */
		f263_ask(a, "");
		f262_send(2, 50, "xx");
		CL_ParseDownload();
		T_REQUIRE(cls.download != NULL);
		CL_StopDownload();
		CL_DownloadAnswered();
		f262_request();

		f263_ask(b, "");
		f262_send(3, 100, "yyy");
		CL_ParseDownload();
		f263_holds(b, "yyy");

		f263_ask(a, " 2");
		f262_send(2, 100, "XX");
		CL_ParseDownload();
		f263_holds(a, "xxXX");
		f263_holds(old, "old");

		remove(f262_path(old));
		Com_sprintf(both, sizeof(both), "%s\n%s\n", a, b);
		f263_clear(both);
	}
}

/* A name that fits below the write directory only without the ".tmp" is
   refused: nothing is asked for, and the names in cls stay. */
TEST(download_temp_name_fits)
{
	static byte net[2 * MAX_OSPATH];
	static char name[MAX_OSPATH];
	const int fits = MAX_OSPATH - (int)strlen(f262_path("")) - (int)sizeof(".tmp");
	int len;

	f262_reset("", "");
	SZ_Init(&cls.netchan.message, net, sizeof(net));
	CL_StartPrecache();

	for (len = fits; len <= fits + 5; len++)
	{
		memset(name, 'n', len);
		name[len] = '\0';
		memcpy(name, "maps/", 5);
		memcpy(name + len - 4, ".bsp", 4);
		SZ_Clear(&cls.netchan.message);
		t_console_reset();
		T_EQ_INT(CL_CheckOrDownloadFile(name), len > fits);
		T_EQ_INT(cls.netchan.message.cursize == 0, len > fits);
		T_EQ_INT(strlen(cls.downloadname), fits);
		T_EQ_INT(strlen(cls.downloadtempname), fits + 4);
		T_CHECK((strstr(t_console(), "a name that is too long") != NULL) == (len > fits));
	}
}

/* The temporary file is in the directory of its name, which no download
   makes when it is new and has a '.' in its own name (FIX264): it could stand
   where the engine looks for a file. One that is there is used, and a "."
   between two '/' is no directory's name. */
TEST(download_new_dotted_directory)
{
	f262_reset("", "");
	f263_clear("f263n/g.dylib/x.md2\ntextures/f263n.wal\n");

	f263_ask("f263n/g.dylib/x.md2", "");
	f262_send(3, 100, "abc");
	t_console_reset();
	CL_ParseDownload();
	T_CONSOLE_HAS("Could not make the directory for f263n/g.dylib/x.md2.tmp");
	T_CHECK(!f262_exists(f262_path("f263n")));

	FS_CreatePath(f262_path("f263n/g.dylib/x"));
	f263_ask("f263n/g.dylib/x.md2", "");
	f262_send(3, 100, "abc");
	CL_ParseDownload();
	f263_holds("f263n/g.dylib/x.md2", "abc");

	T_REQUIRE(!f262_exists(f262_path("textures")));
	f263_ask("textures/./f263n.wal", "");
	f262_send(3, 100, "abc");
	CL_ParseDownload();
	f263_holds("textures/f263n.wal", "abc");

	f263_clear("f263n/g.dylib/x.md2\ntextures/f263n.wal\n");
}

/* ---- one request at a time (FIX267) ---- */

void CL_CheckForResend(void);
void CL_Download_f(void);

#define F267_A "sound/f267/a.wav"
#define F267_B "sound/f267/b.wav"
#define F267_NAMES F267_A "\n" F267_B "\n"

static char f267_sounds[8], f267_maps[8];

static int
f267_open_files(void)
{
	int fd, n = 0;

	for (fd = 0; fd < 256; fd++)
	{
		n += fcntl(fd, F_GETFD) != -1;
	}

	return n;
}

/* A level that needs these sounds and nothing else. */
static void
f267_level(const char *first, const char *second)
{
	unsigned checksum;

	memset(cl.configstrings, 0, sizeof(cl.configstrings));
	CM_LoadMap("", true, &checksum);
	Com_sprintf(cl.configstrings[CS_MAPCHECKSUM], sizeof(cl.configstrings[0]),
		"%i", (int)checksum);
	strcpy(cl.configstrings[CS_SOUNDS + 1], first);
	strcpy(cl.configstrings[CS_SOUNDS + 2], second);
}

/* connected, with none of the files there, nothing asked for and the real
   precache command */
static void
f267_start(void)
{
	f262_base();
	f263_clear(F267_NAMES);
	stub_client_connect();
	SZ_Init(&cls.netchan.message, f262net, sizeof(f262net));
	cl_nodownload_list = Cvar_Get("cl_nodownload_list", "", 0);
	Cvar_Set("cl_nodownload_list", "");
	allow_download = Cvar_Get("allow_download", "1", 0);
	allow_download_maps = Cvar_Get("allow_download_maps", "1", 0);
	allow_download_sounds = Cvar_Get("allow_download_sounds", "1", 0);
	Q_strlcpy(f267_maps, allow_download_maps->string, sizeof(f267_maps));
	Q_strlcpy(f267_sounds, allow_download_sounds->string, sizeof(f267_sounds));
	Cvar_Set("allow_download", "1");
	Cvar_Set("allow_download_maps", "0");
	Cvar_Set("allow_download_sounds", "1");
	precache_check = 0;
	cls.realtime = 50000;
	stub_client_precache();
	t_console_reset();
	f267_level("", "");
}

static void
f267_end(void)
{
	if (cls.download)
	{
		fclose(cls.download);
		cls.download = NULL;
	}

	CL_StartPrecache();
	precache_check = 0;
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	stub_clear_state = NULL;
	Cmd_RemoveCommand("precache");
	Cvar_Set("allow_download_maps", f267_maps);
	Cvar_Set("allow_download_sounds", f267_sounds);
	f263_clear(F267_NAMES);
}

/* every request since the last call, a '|' after each: they are sent */
static const char *
f267_requests(void)
{
	static char out[512];
	char *nl;

	out[0] = '\0';
	MSG_BeginReading(&cls.netchan.message);

	while (MSG_ReadByte(&cls.netchan.message) == clc_stringcmd)
	{
		Q_strlcat(out, MSG_ReadString(&cls.netchan.message), sizeof(out));
		Q_strlcat(out, "|", sizeof(out));
	}

	SZ_Clear(&cls.netchan.message);
	CL_DownloadSent();

	/* "begin" ends its line */
	while ((nl = strchr(out, '\n')) != NULL)
	{
		memmove(nl, nl + 1, strlen(nl));
	}

	return out;
}

static void
f267_precache(void)
{
	char cmd[] = "precache 7";

	Cmd_ExecuteString(cmd);
}

/* what a player types, and a server can stuff */
static void
f267_type(const char *name)
{
	Cmd_TokenizeString(va("download %s", name), false);
	CL_Download_f();
}

static void
f267_answer(int percent, const char *data)
{
	f262_send(percent < 0 ? -1 : (int)strlen(data), percent < 0 ? 0 : percent, data);
	CL_ParseDownload();
}

/* a svc_serverdata, through the real CL_ClearState; with before, the chunk
   the server put in front of it */
static void
f267_serverdata(const char *before)
{
	static byte buf[256];

	stub_clear_state = stub_client_clear_state;
	SZ_Init(&net_message, buf, sizeof(buf));

	if (before)
	{
		MSG_WriteByte(&net_message, svc_download);
		MSG_WriteShort(&net_message, (int)strlen(before));
		MSG_WriteByte(&net_message, 50);
		SZ_Write(&net_message, before, (int)strlen(before));
	}

	MSG_WriteByte(&net_message, svc_serverdata);
	MSG_WriteLong(&net_message, PROTOCOL_VERSION);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteString(&net_message, "");
	MSG_WriteShort(&net_message, 0);
	MSG_WriteString(&net_message, "f267");
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
	T_EQ_INT(cls.state, ca_connected);
}

/* the frames up to ms after now, with nothing from the server */
static void
f267_frames(int ms)
{
	cls.realtime += ms;
	cls.netchan.last_received = cls.realtime;
	NET_Config(false);
	CL_ReadPackets();
}

/* Row "nothing new": the precache says begin at once, once, and the download
   goes on. */
TEST(download_wait_nothing_new)
{
	f267_start();
	f267_type(F267_A);
	f267_answer(50, "abc");
	T_EQ_STR(f267_requests(), "download " F267_A "|nextdl|");

	f267_precache();
	T_EQ_STR(f267_requests(), "begin 7|");
	f267_answer(70, "def");
	T_EQ_STR(f267_requests(), "nextdl|");
	f267_answer(100, "ghi");
	T_EQ_STR(f267_requests(), "");
	f263_holds(F267_A, "abcdefghi");
	f267_end();
}

/* The same where the player asks for no files. */
TEST(download_wait_not_allowed)
{
	f267_start();
	f267_type(F267_A);
	f267_answer(50, "abc");
	f267_requests();
	f267_level("f267/b.wav", "");
	Cvar_Set("allow_download", "0");
	f267_precache();
	Cvar_Set("allow_download", "1");
	T_EQ_STR(f267_requests(), "begin 7|");
	f267_answer(100, "def");
	T_EQ_STR(f267_requests(), "");
	f263_holds(F267_A, "abcdef");
	f267_end();
}

/* Row "a demo": its precache has no argument and asks for nothing. */
TEST(download_wait_demo)
{
	char cmd[] = "precache";

	f267_start();
	f267_type(F267_A);
	f267_answer(50, "abc");
	f267_requests();
	f267_level("f267/b.wav", "");
	Cmd_ExecuteString(cmd);
	T_EQ_STR(f267_requests(), "");
	f267_answer(100, "def");
	T_EQ_STR(f267_requests(), "");
	f263_holds(F267_A, "abcdef");
	f267_end();
}

/* An answer that is cut off in its header reads as -1, "the server does not
   have this file" (FIX1). It ends the connection before it counts as the
   answer: the request is still out, the file open, what is held is held, the
   precache is where it was, and nothing is asked for. Mutants: the check
   taken out, put behind CL_DownloadAnswered or behind the look at -1. */
TEST(download_cut_header)
{
	/* the size, the percentage, and how many of their 3 bytes came */
	static const int cut[][3] = {{-1, 0, 0}, {-1, 0, 1}, {-1, 0, 2}, {3, 50, 2}};
	static client_static_t was;
	static client_state_t level;
	static byte buf[8];
	size_t i;

	for (i = 0; i < sizeof(cut) / sizeof(cut[0]); i++)
	{
		int stage;

		f267_start();
		f267_level("f267/a.wav", "f267/b.wav");
		f267_precache();
		f267_answer(50, "abc");
		T_EQ_STR(f267_requests(), "download " F267_A "|nextdl|");
		T_REQUIRE((cls.download != NULL) && cls.downloadout && precache_check);
		strcpy(cl.held_request, "configstrings 7 0");

		SZ_Init(&net_message, buf, sizeof(buf));
		MSG_WriteByte(&net_message, svc_download);
		MSG_WriteShort(&net_message, cut[i][0]);
		MSG_WriteByte(&net_message, cut[i][1]);
		net_message.cursize = 1 + cut[i][2];
		MSG_BeginReading(&net_message);

		memcpy(&was, &cls, sizeof(was));
		memcpy(&level, &cl, sizeof(level));
		stage = precache_check;
		T_EXPECT_DROP(CL_ParseServerMessage());

		if (memcmp(&was, &cls, sizeof(was)) || memcmp(&level, &cl, sizeof(level)) ||
			(precache_check != stage) || !strstr(t_console(), "truncated download header"))
		{
			t_fail(__FILE__, __LINE__, "size %d, %d of 3 bytes: the request is %s, the file %s, "
				"precache_check %d, was %d, sent \"%s\", console:\n%s", cut[i][0], cut[i][2],
				cls.downloadout ? "out" : "answered", cls.download ? "open" : "closed",
				precache_check, stage, f267_requests(), t_console());
		}

		f267_end();
	}
}

/* Row "a new name": it is asked for when the answer that is out has come,
   which goes to its own file; that one stays a half file, and is resumed
   when a precache asks for it. */
TEST(download_wait_new_name)
{
	int files;

	f267_start();
	files = f267_open_files();
	f267_type(F267_A);
	f267_answer(50, "abc");
	f267_requests();
	f267_level("f267/b.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "");
	T_EQ_STR(cls.downloadname, F267_A);

	f267_answer(70, "def");
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	T_CONSOLE_HAS("Stopped downloading " F267_A);
	f267_answer(100, "xyz");
	T_EQ_STR(f267_requests(), "begin 7|");
	f263_holds(F267_B, "xyz");
	f263_holds(F267_A, "");
	f263_holds(F267_A ".tmp", "abcdef");

	f267_level("f267/a.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "download " F267_A " 6|");
	f267_answer(100, "ghi");
	T_EQ_STR(f267_requests(), "begin 7|");
	f263_holds(F267_A, "abcdefghi");
	T_EQ_INT(f267_open_files(), files);
	f267_end();
}

/* The answer that is out ends the download: it is installed, or it is not
   there. Either way the precache goes on. */
TEST(download_wait_new_name_at_the_end)
{
	int missing;

	for (missing = 0; missing < 2; missing++)
	{
		f267_start();
		f267_type(F267_A);
		f267_answer(50, "abc");
		f267_requests();
		f267_level("f267/b.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "");
		f267_answer(missing ? -1 : 100, "def");
		T_EQ_STR(f267_requests(), "download " F267_B "|");
		f267_answer(100, "xyz");
		T_EQ_STR(f267_requests(), "begin 7|");
		f263_holds(F267_A, missing ? "" : "abcdef");
		f263_holds(F267_B, "xyz");
		f267_end();
	}
}

/* The same before the first answer, when no file is open yet; with a half
   file of the new name, which is resumed as it was. */
TEST(download_wait_new_name_unopened)
{
	int half;

	for (half = 0; half < 2; half++)
	{
		int files;

		f267_start();
		files = f267_open_files();

		if (half)
		{
			t_write_file("data/baseq2/" F267_B ".tmp", "xy", 2);
		}

		f267_level("f267/a.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "download " F267_A "|");

		/* the next level's */
		f267_level("f267/b.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "");
		T_EQ_INT(f267_open_files(), files);

		f267_answer(50, "abc");
		T_EQ_STR(f267_requests(), half ? "download " F267_B " 2|" : "download " F267_B "|");
		f267_answer(100, half ? "z" : "xyz");
		T_EQ_STR(f267_requests(), "begin 7|");
		f263_holds(F267_B, "xyz");
		f263_holds(F267_A ".tmp", "abc");
		T_EQ_INT(f267_open_files(), files);
		f267_end();
	}
}

/* Row "the same name": it is resumed after the answer that is out. */
TEST(download_wait_same_name)
{
	int files;

	f267_start();
	files = f267_open_files();
	f267_level("f267/a.wav", "f267/b.wav");
	f267_precache();
	f267_answer(50, "abc");
	T_EQ_STR(f267_requests(), "download " F267_A "|nextdl|");
	f267_precache();
	T_EQ_STR(f267_requests(), "");
	f267_answer(70, "def");
	T_EQ_STR(f267_requests(), "download " F267_A " 6|");
	f267_answer(100, "ghi");
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f267_answer(100, "xyz");
	T_EQ_STR(f267_requests(), "begin 7|");
	f263_holds(F267_A, "abcdefghi");
	f263_holds(F267_B, "xyz");
	T_EQ_INT(f267_open_files(), files);
	f267_end();
}

/* A precache that waits is forgotten by the next one. */
TEST(download_wait_begin_once)
{
	f267_start();
	f267_type(F267_A);
	f267_answer(50, "abc");
	f267_level("f267/b.wav", "");
	f267_requests();
	f267_precache();
	strcpy(cl.configstrings[CS_SOUNDS + 1], "");
	f267_precache();
	T_EQ_STR(f267_requests(), "begin 7|");
	f267_answer(70, "def");
	T_EQ_STR(f267_requests(), "nextdl|");
	f267_answer(100, "ghi");
	T_EQ_STR(f267_requests(), "");
	f263_holds(F267_A, "abcdefghi");
	f267_end();
}

/*
 * FIX531: a setting that is off holds for a server's "download" line too,
 * and which setting a name falls under is one rule for every request that
 * the player did not type.
 */
static const char *const f531_cvars[] = { "allow_download",
	"allow_download_maps", "allow_download_models",
	"allow_download_players", "allow_download_sounds" };

#define F531_CVARS ((int)(sizeof(f531_cvars) / sizeof(f531_cvars[0])))

/* a name, and which of f531_cvars it falls under, 0 for none but the first */
static const struct
{
	const char *name;
	int kind;
} f531_names[] = {
	{ "maps/f531.bsp", 1 },
	{ "env/f531rt.tga", 1 },
	{ "textures/f531/a.wal", 1 },
	{ "MAPS/f531.bsp", 1 },
	{ "models/f531/tris.md2", 2 },
	{ "sprites/f531.sp2", 2 },
	{ "players/f531/tris.md2", 3 },
	{ "Players/f531/skin.pcx", 3 },
	{ "sound/f531/a.wav", 4 },
	{ "sOund/f531/a.wav", 4 },
	{ "sound\\f531/a.wav", 4 },
	{ "pics/f531.pcx", 0 },
	{ "mapsf/f531.bsp", 0 },
	{ "video/f531.cin", 0 },
};

#define F531_NAMES ((int)(sizeof(f531_names) / sizeof(f531_names[0])))

static char f531_was[F531_CVARS][16];

static void
f531_start(void)
{
	int i;

	for (i = 0; i < F531_CVARS; i++)
	{
		Q_strlcpy(f531_was[i], Cvar_VariableString(f531_cvars[i]), sizeof(f531_was[i]));
	}

	f267_start();
	allow_download_models = Cvar_Get("allow_download_models", "1", 0);
	allow_download_players = Cvar_Get("allow_download_players", "0", 0);
	Cmd_AddCommand("download", CL_Download_f);
}

static void
f531_end(void)
{
	int i;

	Cmd_RemoveCommand("download");
	f267_end();

	for (i = 0; i < F531_CVARS; i++)
	{
		Cvar_Set(f531_cvars[i], f531_was[i]);
	}
}

/* all on but one, -1 for none */
static void
f531_off(int off)
{
	int i;

	for (i = 0; i < F531_CVARS; i++)
	{
		Cvar_Set(f531_cvars[i], (i == off) ? "0" : "1");
	}
}

/* a new connection, with nothing asked for */
static void
f531_connected(void)
{
	CL_DownloadConnected();
	SZ_Clear(&cls.netchan.message);
	t_console_reset();
}

static void
f531_line(qboolean server, const char *line)
{
	if (server)
	{
		Cbuf_AddServerText(line);
	}
	else
	{
		Cbuf_AddText(line);
	}

	Cbuf_Execute();
}

/* No setting off, then each one alone, against every kind of name. The server sends the file whatever was asked for. */
TEST(download_off_server_line)
{
	int off, n, server;

	f531_start();

	for (off = -1; off < F531_CVARS; off++)
	{
		for (n = 0; n < F531_NAMES; n++)
		{
			for (server = 0; server < 2; server++)
			{
				const char *name = f531_names[n].name;
				qboolean refused = server && ((off == 0) ||
					(off > 0 && off == f531_names[n].kind));

				f531_off(off);
				remove(f262_path(name));
				f531_connected();
				f531_line(server, va("download %s\n", name));

				if (strcmp(f267_requests(), refused ? "" : va("download %s|", name)))
				{
					t_fail(__FILE__, __LINE__, "%s, off: %s, a line of %s: refused %d",
						name, off < 0 ? "none" : f531_cvars[off],
						server ? "a server's" : "the player's", !refused);
				}

				f267_answer(100, "abc");
				f263_holds(name, refused ? "" : "abc");
				remove(f262_path(name));
			}
		}
	}

	f531_end();
}

/* removes the file, and its directories when nothing else is in them */
static void
f537_remove(const char *name)
{
	char rel[MAX_QPATH];
	char *slash;

	remove(f262_path(name));
	Q_strlcpy(rel, name, sizeof(rel));

	while ((slash = strrchr(rel, '/')) != NULL)
	{
		*slash = '\0';
		rmdir(f262_path(rel));
	}
}

/* A file is of one kind for both sides (FIX537): whatever is off, the client
   does not ask for it where a server would not give it out, and the other way
   round. The names have every directory with a kind and some with none. */
TEST(download_kind_same_on_both_sides)
{
	static const char *const more[] = { "ENV/f531rt.tga", "Textures/f531/a.wal",
		"models//f531/tris.md2", "Sprites/f531.sp2", "players/./f531/tris.md2",
		"demos/f531.dm2", "music/f531.ogg", "scripts/f531.txt" };
	int off, n;

	f531_start();

	for (off = -1; off < F531_CVARS; off++)
	{
		for (n = 0; n < F531_NAMES + (int)(sizeof(more) / sizeof(more[0])); n++)
		{
			const char *name = (n < F531_NAMES) ? f531_names[n].name : more[n - F531_NAMES];
			int asks, gives;

			if (strchr(name, '\\'))
			{
				continue; /* a server gives out no such name */
			}

			f531_off(off);
			remove(f262_path(name));
			f531_connected();
			f531_line(true, va("download %s\n", name));
			asks = f267_requests()[0] != '\0';
			f267_answer(-1, "");

			t_write_file(va("data/baseq2/%s", name), "abc", 3);
			gives = ls_gives(name);
			f537_remove(name);

			if (asks != gives || (off < 0 && !gives))
			{
				t_fail(__FILE__, __LINE__, "%s, off: %s: the client asks %d, the server gives %d",
					name, off < 0 ? "none" : f531_cvars[off], asks, gives);
			}
		}
	}

	f531_end();
}

/* A flood of such lines, and through an alias of the server's: one line in
   the console, which names the setting, and one more on the next connection. */
TEST(download_off_server_flood)
{
	const char *p;
	int i, lines = 0;

	f531_start();
	f531_off(1);
	f531_connected();
	f531_line(true, "alias t_f531 \"download maps/f531.bsp\"\n");

	for (i = 0; i < 300; i++)
	{
		f531_line(true, "download maps/f531.bsp\ndownload \"maps/a;b\"\nt_f531\n");
		f531_line(false, "t_f531\n");
	}

	T_EQ_STR(f267_requests(), "");
	T_CONSOLE_HAS("allow_download_maps is off: the server asked for a file and was refused.");

	for (p = t_console(); (p = strchr(p, '\n')) != NULL; p++)
	{
		lines++;
	}

	T_EQ_INT(lines, 1);

	f531_connected();
	f531_off(0);
	f531_line(true, "download sound/f531/a.wav\n");
	T_CONSOLE_HAS("allow_download is off: the server asked for a file and was refused.");
	f531_line(false, "unalias t_f531\n");
	f531_end();
}

/* The precache of the level asks for these and is over, when the server has
   none of them. */
static void
f531_asks(const char *want)
{
	char got[512] = "";
	int j;

	f267_precache();

	for (j = 0; j < 40 && !strstr(got, "begin"); j++)
	{
		const char *req = f267_requests();

		/* the sky, and what a map of another test left, come
		   behind the lists */
		if (strncmp(req, "download env/", 13) &&
			strncmp(req, "download textures/", 18))
		{
			Q_strlcat(got, req, sizeof(got));
		}

		if (cls.downloadout)
		{
			f267_answer(-1, "");
		}
	}

	T_EQ_STR(got, want);
}

/* The lists of a level: a name of another kind in the list of the models goes
   by its own setting too. A players/ name there goes by the one for models, as
   it did: with the settings as they come it would be missing. */
TEST(download_off_level_lists)
{
	static const struct
	{
		int off;
		const char *want;
	} rows[] = {
		{ -1, "download sound/f531/m.wav|download maps/f531.bsp|download players/f531/flag.md2|download models/f531/m.md2|begin 7|" },
		{ 0, "begin 7|" },
		{ 1, "download sound/f531/m.wav|download players/f531/flag.md2|download models/f531/m.md2|begin 7|" },
		{ 2, "begin 7|" },
		{ 3, "download sound/f531/m.wav|download maps/f531.bsp|download players/f531/flag.md2|download models/f531/m.md2|begin 7|" },
		{ 4, "download maps/f531.bsp|download players/f531/flag.md2|download models/f531/m.md2|begin 7|" },
	};
	int i;

	f531_start();

	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		f531_connected();
		cls.state = ca_connected;
		f267_level("", "");
		strcpy(cl.configstrings[CS_MODELS + 2], "sound/f531/m.wav");
		strcpy(cl.configstrings[CS_MODELS + 3], "maps/f531.bsp");
		strcpy(cl.configstrings[CS_MODELS + 4], "players/f531/flag.md2");
		strcpy(cl.configstrings[CS_MODELS + 5], "models/f531/m.md2");
		f531_off(rows[i].off);
		f531_asks(rows[i].want);
	}

	f531_end();
}

/* The players/ skins of the models in the list, which are on the disk: they go
   by the setting for models as the models do, whichever directory the model is
   of. */
TEST(download_off_model_skins)
{
#define F531_SKINS "download players/f531/a.pcx|download players/f531/b.pcx|begin 7|"
	static const char *const want[F531_CVARS + 1] = {
		F531_SKINS, "begin 7|", F531_SKINS, "begin 7|", F531_SKINS, F531_SKINS };
	static const char *const models[] = { "models/f531/m.md2", "players/f531/flag.md2" };
	struct { dmdl_t header; char skin[MAX_SKINNAME]; } model = {
		{IDALIASHEADER, ALIAS_VERSION}, "players/f531/a.pcx"};
	int i, off;

	f531_start();
	model.header.num_skins = 1;
	model.header.ofs_skins = sizeof(dmdl_t);

	for (i = 0; i < 2; i++)
	{
		model.skin[13] = 'a' + i;
		t_write_file(va("data/baseq2/%s", models[i]), &model, sizeof(model));
	}

	for (off = -1; off < F531_CVARS; off++)
	{
		f531_connected();
		cls.state = ca_connected;
		f267_level("", "");
		strcpy(cl.configstrings[CS_MODELS + 2], models[0]);
		strcpy(cl.configstrings[CS_MODELS + 3], models[1]);
		f531_off(off);
		f531_asks(want[off + 1]);
	}

	remove(f262_path(models[0]));
	remove(f262_path(models[1]));
	f531_end();
}

/* A setting that is turned off while a file comes: the file comes whole, and
   the next one is refused. */
TEST(download_off_while_it_runs)
{
	int off;

	f531_start();

	for (off = 0; off < F531_CVARS; off += 4)
	{
		f531_off(-1);
		f531_connected();
		f263_clear(F267_NAMES);
		f531_line(true, "download " F267_A "\n");
		f267_answer(50, "abc");
		f531_off(off);
		f267_answer(100, "def");
		T_EQ_STR(f267_requests(), "download " F267_A "|nextdl|");
		f263_holds(F267_A, "abcdef");
		f531_line(true, "download " F267_B "\n");
		T_EQ_STR(f267_requests(), "");
	}

	f531_end();
}

/* Row "a typed download": refused while an answer is out, before the first
   one, after it, and for the same name. What is under way ends as it would,
   and then it can be asked for. */
TEST(download_wait_typed)
{
	int files;

	f267_start();
	files = f267_open_files();
	f267_level("f267/a.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "download " F267_A "|");
	f267_type(F267_B);
	T_CONSOLE_HAS("Refusing to download " F267_B ": the download before it has not ended.");
	f267_answer(50, "abc");
	T_EQ_STR(f267_requests(), "nextdl|");
	f267_type(F267_B);
	f267_type(F267_A);
	T_EQ_STR(f267_requests(), "");
	T_EQ_STR(cls.downloadname, F267_A);
	T_EQ_STR(cls.downloadtempname, F267_A ".tmp");
	f267_answer(100, "def");
	T_EQ_STR(f267_requests(), "begin 7|");
	f263_holds(F267_A, "abcdef");
	f263_holds(F267_B, "");

	f267_type(F267_B);
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f267_answer(100, "xyz");
	f263_holds(F267_B, "xyz");

	/* an answer to nothing opens no file and asks for no more */
	f267_answer(50, "123");
	T_EQ_STR(f267_requests(), "");
	T_CHECK(cls.download == NULL);
	T_EQ_INT(f267_open_files(), files);
	f267_end();
}

/* Whichever file of a precache is asked for when the player types a download,
   that file is there at the end of the same precache, and so is each other:
   all are asked for once, in their order. */
TEST(download_wait_displaced)
{
	static const char *textures[] = {"f267d/a", "f267d/b"};
	const char typed[] = "f267d/typed.md2";
	char models[8], name[MAX_OSPATH];
	t_text_t names = {0};
	const char *list;
	int at, n, count;

	t_text_printf(&names, "models/f267d/a.md2\nmodels/f267d/b.md2\n"
		"sound/f267d/a.wav\nsound/f267d/b.wav\n");
	f263_sky(&names, "f267d/s");
	t_text_printf(&names, "textures/f267d/a.wal\ntextures/f267d/b.wal\n");

	for (at = 0, count = 1; at < count; at++)
	{
		f267_start();
		f263_clear(names.data);
		f263_connect("f267d/s", textures, 2);
		allow_download_models = Cvar_Get("allow_download_models", "1", 0);
		Q_strlcpy(models, allow_download_models->string, sizeof(models));
		Cvar_Set("allow_download_models", "1");
		strcpy(cl.configstrings[CS_MODELS + 2], "models/f267d/a.md2");
		strcpy(cl.configstrings[CS_MODELS + 3], "models/f267d/b.md2");
		strcpy(cl.configstrings[CS_SOUNDS + 1], "f267d/a.wav");
		strcpy(cl.configstrings[CS_SOUNDS + 2], "f267d/b.wav");
		f267_precache();

		for (list = names.data, n = 0; *list; n++)
		{
			list = f263_next(list, name);
			T_EQ_STR(f267_requests(), va("download %s|", name));

			if (n == at)
			{
				f267_type(typed);
				T_EQ_STR(f267_requests(), "");
			}

			f267_answer(100, "abc");
		}

		T_EQ_STR(f267_requests(), "begin 7|");
		count = n;

		for (list = names.data; *list; )
		{
			list = f263_next(list, name);
			f263_holds(name, "abc");
		}

		T_CHECK(!f262_exists(f262_path(typed)));
		Cvar_Set("allow_download_models", models);
		remove(f262_path(typed));
		remove(f262_path("f267d"));
		f263_clear(names.data);
		f267_end();
	}

	T_EQ_INT(count, 18);
	t_text_free(&names);
}

/* the client_connect of a new connection, over the loopback */
static void
f267_client_connect(void)
{
	static byte buf[MAX_MSGLEN];
	sizebuf_t sink;
	netadr_t from;

	NET_Config(false);
	SZ_Init(&net_message, buf, sizeof(buf));
	Q_strlcpy(cls.servername, "localhost", sizeof(cls.servername));
	cls.state = ca_connecting;
	cls.connect_time = -99999;
	CL_CheckForResend();
	SZ_Init(&sink, f262net, sizeof(f262net));

	while (NET_GetPacket(NS_SERVER, &from, &sink))
	{
		SZ_Clear(&sink);
	}

	memset(&from, 0, sizeof(from));
	from.type = NA_LOOPBACK;
	Netchan_OutOfBandPrint(NS_SERVER, from, "client_connect");
	CL_ReadPackets();
	T_EQ_INT(cls.state, ca_connected);
	T_EQ_STR(f267_requests(), "new|");
}

/* Row "a disconnect": the half file stays and is resumed on the next
   connection, on which nothing is out: not what the last one left, nor what
   was typed between the two. */
TEST(download_wait_disconnect)
{
	int typed, files;

	for (typed = 0; typed < 3; typed++)
	{
		f267_start();
		files = f267_open_files();
		f267_type(F267_A);
		f267_answer(50, "abc");

		if (typed == 2)
		{
			f267_answer(-1, ""); /* nothing is out: the name typed below is taken */
		}
		else
		{
			f267_level("f267/b.wav", "");
			f267_precache();
		}

		stub_clear_state = stub_client_clear_state;
		CL_Disconnect();
		f262_base();
		T_EQ_INT(cls.state, ca_disconnected);
		T_CHECK(cls.download == NULL);
		T_EQ_INT(f267_open_files(), files);

		if (typed)
		{
			f267_type(F267_B);
		}

		f267_client_connect();
		f267_answer(50, "123");
		T_EQ_STR(f267_requests(), "");
		T_EQ_INT(f267_open_files(), files);
		f267_level("f267/a.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "download " F267_A " 3|");
		f267_answer(100, "def");
		T_EQ_STR(f267_requests(), "begin 7|");
		f263_holds(F267_A, "abcdef");
		T_EQ_INT(f267_open_files(), files);
		f267_end();
	}
}

/* a svc_reconnect, with a chunk behind it in the same message */
static void
f267_svc_reconnect(const char *behind)
{
	static byte buf[64];

	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteByte(&net_message, svc_reconnect);

	if (behind)
	{
		MSG_WriteByte(&net_message, svc_download);
		MSG_WriteShort(&net_message, (int)strlen(behind));
		MSG_WriteByte(&net_message, 70);
		SZ_Write(&net_message, behind, (int)strlen(behind));
	}

	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
	T_EQ_INT(cls.state, ca_connecting);
	T_CHECK(cls.download == NULL);
}

/* Row "a reconnect": the same for the svc_reconnect of a server that ends,
   with an answer behind it in the same message, or with a precache that waits:
   that ends with its connection, and asks for nothing on the next. */
TEST(download_wait_reconnect)
{
	int late, files;

	for (late = 0; late < 2; late++)
	{
		f267_start();
		files = f267_open_files();
		f267_type(F267_A);
		f267_answer(50, "abc");

		if (!late)
		{
			f267_level("f267/b.wav", "");
			f267_precache();
		}

		f267_svc_reconnect(late ? "def" : NULL);
		T_EQ_INT(f267_open_files(), files);
		f263_holds(F267_A ".tmp", "abc");
		t_console_reset();
		f267_frames(10000);
		f267_client_connect();
		f267_frames(10000);
		T_EQ_STR(f267_requests(), "");
		T_CHECK(!strstr(t_console(), "does not answer"));

		f267_level("f267/a.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "download " F267_A " 3|");
		f267_answer(100, "def");
		f263_holds(F267_A, "abcdef");
		T_EQ_INT(f267_open_files(), files);
		f267_end();
	}
}

/* A request sent before a serverdata (CL_Reconnect_f sends "new" while no
   file is open) is answered after it, and after the new precache where the
   server does not wait for the client in between: the answer goes to its own
   name. */
TEST(download_wait_serverdata)
{
	int opened;

	for (opened = 0; opened < 2; opened++)
	{
		int files;

		f267_start();
		files = f267_open_files();
		f267_type(F267_A);
		f267_requests();

		if (opened)
		{
			f267_answer(30, "123");
			f267_requests();
		}

		f267_serverdata(NULL);
		f267_level("f267/b.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "");
		f267_answer(50, "abc");
		T_EQ_STR(f267_requests(), "download " F267_B "|");
		f267_answer(100, "xyz");
		T_EQ_STR(f267_requests(), "begin 7|");
		f263_holds(F267_B, "xyz");
		f263_holds(F267_A ".tmp", opened ? "123abc" : "abc");
		T_EQ_INT(f267_open_files(), files);
		f267_end();
	}
}

/* The chunk and the serverdata in one message: the request for the next chunk
   goes with the rest of what the client had to say, and the download with it.
   What was sent is still answered. The queue is good again in both cases, also
   if it had overflowed. */
TEST(download_wait_serverdata_takes_back)
{
	int sent;

	for (sent = 0; sent < 2; sent++)
	{
		int files;

		f267_start();
		files = f267_open_files();
		f267_type(F267_A);
		f267_requests();
		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		MSG_WriteString(&cls.netchan.message, "begin 6");
		cls.netchan.message.overflowed = true;
		f267_serverdata(sent ? NULL : "abc");
		T_CHECK(!cls.netchan.message.overflowed);
		T_EQ_STR(f267_requests(), "");
		T_EQ_INT(f267_open_files(), files);
		T_CHECK(sent == !strstr(t_console(), "Stopped downloading " F267_A
			": the files of this level go first."));
		f267_level("f267/b.wav", "");
		f267_precache();

		if (sent)
		{
			T_EQ_STR(f267_requests(), "");
			f267_answer(50, "abc");
		}

		T_EQ_STR(f267_requests(), "download " F267_B "|");
		f263_holds(F267_A ".tmp", "abc");
		f267_answer(100, "xyz");
		f263_holds(F267_B, "xyz");
		f267_end();
	}
}

/* From the serverdata to the precache the client asks for no file: not for the
   next chunk of one, nor for one that is typed. */
TEST(download_wait_serverdata_asks_nothing)
{
	f267_start();
	f267_type(F267_A);
	f267_requests();
	f267_serverdata(NULL);
	t_console_reset();
	f267_type(F267_B);
	T_CONSOLE_HAS("Refusing to download " F267_B ": the level is not there yet.");
	f267_answer(50, "abc");
	T_CONSOLE_HAS("Stopped downloading " F267_A);
	f267_type(F267_B);
	T_EQ_STR(f267_requests(), "");
	T_CHECK(cls.download == NULL);
	f267_level("", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "begin 7|");
	f267_type(F267_B);
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f267_answer(50, "xyz");
	T_EQ_STR(f267_requests(), "nextdl|");
	f267_end();
}

void CL_Changing_f(void);
void CL_ForwardToServer_f(void);
void CL_Reconnect_f(void);

static void
f267_forward(const char *request)
{
	Cmd_TokenizeString(va("cmd %s", request), false);
	CL_ForwardToServer_f();
}

/* The first request for the level's strings waits for the answer that is out,
   10 seconds at most. No other request does, and none does with nothing out or
   once the precache came. A request that has no answer by the precache never
   gets one, so what the level needs is asked for. */
TEST(download_wait_strings)
{
	int answered;

	for (answered = 0; answered < 2; answered++)
	{
		f267_start();
		f267_serverdata(NULL);
		f267_forward("configstrings 1 0");
		T_EQ_STR(f267_requests(), "configstrings 1 0|");
		f267_level("", "");
		f267_precache();
		f267_type(F267_A);
		f267_requests();
		f267_forward("configstrings 1 0");
		T_EQ_STR(f267_requests(), "configstrings 1 0|");

		f267_serverdata(NULL);
		f267_forward("baselines 1 0");
		T_EQ_STR(f267_requests(), "baselines 1 0|");
		f267_forward("configstrings 1 0");
		T_EQ_STR(f267_requests(), "");
		f267_forward("configstrings 1 5");
		T_EQ_STR(f267_requests(), "configstrings 1 5|");
		f267_frames(9999);
		T_EQ_STR(f267_requests(), "");
		t_console_reset();

		if (answered)
		{
			f267_answer(50, "abc");
		}
		else
		{
			f267_frames(1);
			T_CONSOLE_HAS("The server does not answer for a download. Going on without it.");
		}

		T_EQ_STR(f267_requests(), "configstrings 1 0|");
		f267_answer(-1, "");
		T_EQ_STR(f267_requests(), "");
		f267_end();
	}

	/* a server that sends a frame of the game before its precache: the 10
	   seconds bound the hold for a player who is in, too */
	f267_start();
	f267_type(F267_A);
	f267_requests();
	f267_serverdata(NULL);
	f267_forward("configstrings 1 0");
	T_EQ_STR(f267_requests(), "");
	cls.state = ca_active;
	f267_frames(10000);
	T_EQ_STR(f267_requests(), "configstrings 1 0|");
	f267_end();

	f267_start();
	f267_type(F267_A);
	f267_requests();
	f267_frames(10000);
	f267_serverdata(NULL);
	f267_forward("configstrings 1 0");
	T_EQ_STR(f267_requests(), "configstrings 1 0|");
	f267_level("f267/b.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	T_EQ_STR(cls.downloadname, F267_B);
	f267_answer(100, "xyz");
	T_EQ_STR(f267_requests(), "begin 7|");
	f263_holds(F267_B, "xyz");
	f267_type(F267_A);
	T_EQ_STR(f267_requests(), "download " F267_A "|");
	f267_end();
}

/* A download of the level before ends between the serverdata and the new
   precache: the stage it was asked for in asks for nothing more. */
TEST(download_wait_serverdata_ends_stage)
{
	int missing;

	for (missing = 0; missing < 2; missing++)
	{
		f267_start();
		f267_level("f267/a.wav", "f267/b.wav");
		f267_precache();
		T_EQ_STR(f267_requests(), "download " F267_A "|");
		f267_serverdata(NULL);
		f267_answer(missing ? -1 : 100, "abc");
		T_EQ_STR(f267_requests(), "");

		f267_level("f267/b.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "download " F267_B "|");
		f267_answer(100, "xyz");
		T_EQ_STR(f267_requests(), "begin 7|");
		f267_end();
	}
}

/* Row "no answer", with no serverdata after the request: the precache goes on
   without its files after 10 seconds, and so do those after it. The answer is not taken for another's when it
   does come, and then the client asks again. */
TEST(download_wait_silent)
{
	int files;

	f267_start();
	files = f267_open_files();
	f267_type(F267_A);
	f267_frames(4000);
	f267_answer(50, "abc");
	f267_requests();
	f267_level("f267/b.wav", "");
	f267_precache();
	f267_frames(9999);
	T_EQ_STR(f267_requests(), "");
	t_console_reset();
	f267_frames(1);
	T_EQ_STR(f267_requests(), "begin 7|");
	T_CONSOLE_HAS("The server does not answer for a download. Going on without it.");
	T_EQ_INT(f267_open_files(), files);
	t_console_reset();
	f267_frames(20000);
	T_EQ_STR(f267_requests(), "");
	T_EQ_STR(t_console(), "");

	/* nothing more is asked for, by a second precache of the level neither */
	f267_type(F267_A);
	T_EQ_STR(f267_requests(), "");
	f267_precache();
	T_EQ_STR(f267_requests(), "begin 7|");

	/* until the answer comes */
	f267_answer(70, "def");
	T_EQ_STR(f267_requests(), "");
	T_EQ_INT(f267_open_files(), files);
	f263_holds(F267_A ".tmp", "abc");
	f263_holds(F267_B ".tmp", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f267_answer(100, "xyz");
	f263_holds(F267_B, "xyz");
	f267_end();
}

/* The answer is read in the frame in which the 10 seconds are over: it came
   in time. */
TEST(download_wait_answer_in_time)
{
	static byte in[MAX_MSGLEN];
	byte packet[] = {1, 0, 0, 0, 0, 0, 0, 0, svc_download, 3, 0, 100, 'd', 'e', 'f'};

	f267_start();
	f267_type(F267_A);
	f267_answer(50, "abc");
	f267_requests();
	f267_level("f267/b.wav", "");
	f267_precache();
	f267_requests();
	memset(&cls.netchan.remote_address, 0, sizeof(cls.netchan.remote_address));
	cls.netchan.remote_address.type = NA_LOOPBACK;
	SZ_Init(&net_message, in, sizeof(in));
	NET_SendPacket(NS_SERVER, sizeof(packet), packet, cls.netchan.remote_address);
	f267_frames(10000);
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f263_holds(F267_A, "abcdef");
	f267_end();
}

/* A typed download after one that is never answered: refused, and after 10
   seconds with what helps: "reconnect", and "changing", end that one. */
TEST(download_wait_silent_reconnect)
{
	int opened;

	for (opened = 0; opened < 2; opened++)
	{
		f267_start();
		stub_clear_state = stub_client_clear_state;
		Q_strlcpy(cls.servername, "localhost", sizeof(cls.servername));
		f267_type(F267_A);

		if (opened)
		{
			f267_answer(50, "abc");
		}

		f267_requests();
		cls.state = ca_active;
		f267_frames(9999);
		t_console_reset();
		f267_type(F267_B);
		T_CONSOLE_HAS("Refusing to download " F267_B ": the download before it has not ended.");

		f267_frames(1);
		t_console_reset();
		f267_type(F267_B);
		T_CONSOLE_HAS("Refusing to download " F267_B ": the server has not answered for "
			"the download before it. \"reconnect\" ends that one.");
		T_EQ_STR(f267_requests(), "");
		CL_Changing_f();
		T_EQ_INT(cls.state, ca_connected);
		cls.state = ca_active;
		CL_Reconnect_f();
		f262_base();
		T_EQ_INT(cls.state, ca_connecting);
		f267_client_connect();
		f267_type(F267_B);
		T_EQ_STR(f267_requests(), "download " F267_B "|");
		f263_holds(F267_A ".tmp", opened ? "abc" : "");
		f267_end();
	}
}

/* "changing" and "reconnect" are left out while a file comes in for a precache
   that runs or is due, which asks for the level itself when it is done. In
   every other state they run: nothing else would ask. */
TEST(download_wait_level_commands)
{
	int due;

	/* a download the player typed, in the game and after "changing" */
	f267_start();
	Q_strlcpy(cls.servername, "localhost", sizeof(cls.servername));
	f267_type(F267_A);
	f267_answer(50, "abc");
	T_CHECK(cls.download != NULL);
	cls.state = ca_active;
	CL_Changing_f();
	T_EQ_INT(cls.state, ca_connected);
	T_CONSOLE_HAS("Changing map...");
	CL_Reconnect_f();
	T_EQ_STR(f267_requests(), "download " F267_A "|nextdl|new|");
	f267_end();

	/* a file of the level, or one from before with the level due */
	for (due = 0; due < 2; due++)
	{
		f267_start();

		if (due)
		{
			f267_type(F267_A);
			f267_answer(50, "abc");
			f267_requests();
			f267_serverdata(NULL);
		}
		else
		{
			f267_level("f267/a.wav", "");
			f267_precache();
			f267_answer(50, "abc");
		}

		T_CHECK(cls.download != NULL);
		f267_requests();
		t_console_reset();
		CL_Changing_f();
		CL_Reconnect_f();
		T_EQ_STR(f267_requests(), "");
		T_CHECK(!strstr(t_console(), "Changing map..."));

		/* the precache, or the strings before it, ask with the number of
		   the level before, and the server answers with the new one */
		if (due)
		{
			f267_forward("configstrings 1 0");
			f267_answer(50, "def");
			T_EQ_STR(f267_requests(), "configstrings 1 0|");
		}
		else
		{
			f267_answer(100, "def");
			T_EQ_STR(f267_requests(), "begin 7|");
		}

		f267_end();
	}

	/* no file is open: the level is asked for at once, as it always was */
	f267_start();
	f267_serverdata(NULL);
	CL_Reconnect_f();
	T_EQ_STR(f267_requests(), "new|");
	f267_end();

	/* a precache that will not go on: the player is in the game */
	f267_start();
	f267_level("f267/a.wav", "");
	f267_precache();
	f267_answer(50, "abc");
	cls.state = ca_active;
	CL_Changing_f();
	T_EQ_INT(cls.state, ca_connected);
	T_CONSOLE_HAS("Changing map...");
	f267_end();

	/* or its server has not answered for 10 seconds */
	f267_start();
	f267_level("f267/a.wav", "");
	f267_precache();
	f267_answer(50, "abc");
	f267_requests();
	f267_frames(9999);
	CL_Changing_f();
	CL_Reconnect_f();
	T_EQ_STR(f267_requests(), "");
	T_CHECK(!strstr(t_console(), "Changing map..."));
	f267_frames(1);
	CL_Changing_f();
	T_CONSOLE_HAS("Changing map...");
	CL_Reconnect_f();
	T_EQ_STR(f267_requests(), "new|");
	f267_end();
}

/* Not closed, and written down as it is (the runbook's seventh costly row): the
   server has the client ask for the strings, and sends its precache before it
   has answered what was asked before them. The request is given up after 10
   seconds, the precache takes it for one that gets no answer, and the answer
   that comes after all goes into the file asked for then. An answer names no
   request, so no rule of the client's can tell the two apart. */
TEST(download_wait_late_answer_behind_the_precache)
{
	f267_start();
	f267_type(F267_A);
	f267_answer(50, "abc");
	f267_requests();
	f267_serverdata(NULL);
	f267_forward("configstrings 1 0");
	f267_frames(10000);
	T_EQ_STR(f267_requests(), "configstrings 1 0|");
	f267_level("f267/b.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f267_answer(100, "def"); /* A's last chunk */
	f263_holds(F267_B, "def");
	f263_holds(F267_A ".tmp", "abc");
	f267_end();
}

/* one frame after ms of sleep, which sends and reads no packet */
static void
f267_sleep(int ms)
{
	float saved = dedicated->value;

	curtime = cls.realtime + ms;
	dedicated->value = 0;
	userinfo_modified = false;
	cls.forcePacket = false; /* a packet would need the input's cvars */
	CL_Frame(0, 0, 2000000000, false, false);
	dedicated->value = saved;
	cls.netchan.last_received = cls.realtime; /* it took the real clock's */
}

/* The time the machine was asleep is not the server's: the answer still has 10
   seconds, as the connection has its timeout. */
TEST(download_wait_sleep)
{
	f267_start();
	f267_type(F267_A);
	f267_level("f267/b.wav", "");
	f267_precache();
	f267_requests();
	f267_sleep(3600000);
	f267_frames(9999);
	T_EQ_STR(f267_requests(), "");
	f267_frames(1);
	T_EQ_STR(f267_requests(), "begin 7|");
	f267_end();
}

/* A file that cannot be opened ends the download: what the server sends after
   it is dropped, and not tried again. */
TEST(download_wait_refused_open)
{
	f267_start();
	FS_CreatePath(f262_path(F267_A));
	T_REQUIRE(mkdir(f262_path(F267_A ".tmp"), 0755) == 0);
	f267_type(F267_A);
	f267_requests();
	t_console_reset();
	f267_answer(50, "abc");
	T_CONSOLE_HAS(F267_A);
	t_console_reset();
	f267_answer(50, "def");
	T_EQ_STR(t_console(), "");
	T_EQ_INT(net_message.readcount, net_message.cursize);
	T_EQ_STR(f267_requests(), "");
	T_REQUIRE(rmdir(f262_path(F267_A ".tmp")) == 0);
	f267_end();
}

/* An answer after the 10 seconds goes nowhere, but a precache that waits for
   it goes on. */
TEST(download_wait_late_after_sleep)
{
	f267_start();
	f267_type(F267_A);
	f267_level("f267/b.wav", "");
	f267_precache();
	f267_frames(10000);
	T_EQ_STR(f267_requests(), "download " F267_A "|begin 7|");
	f267_sleep(3600000);
	f267_precache();
	T_EQ_INT(cl.precache_waits, 1);
	f267_answer(50, "abc");
	f267_frames(60000);
	f267_frames(60000);
	T_EQ_INT(cl.precache_waits, 0);
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f267_end();
}

/* A typed download that is refused leaves no name for an answer to nothing. */
TEST(download_wait_refused_keeps_no_name)
{
	f267_start();
	cl.precache_due = true;
	f267_type(F267_A);
	T_EQ_INT(cls.downloadout, 0);
	T_EQ_STR(cls.downloadname, "");
	cl.precache_due = false;
	T_EQ_STR(f267_requests(), "");
	f267_answer(50, "abc");
	T_EQ_INT(cls.download != NULL, 0);
	T_EQ_STR(f267_requests(), "");
	f267_end();
}

/* What was given up in the exchange, or was silent before it, is not waited for
   by its precache, also when a long frame came between the two. */
TEST(download_wait_given_up_before_sleep)
{
	int before;

	for (before = 0; before < 2; before++)
	{
		f267_start();
		f267_type(F267_A);
		f267_requests();
		f267_frames(before ? 10000 : 0);
		f267_serverdata(NULL);
		f267_forward("configstrings 1 0");
		f267_frames(before ? 0 : 10000);
		T_CONSOLE_HAS("The server does not answer for a download. Going on without it.");
		t_console_reset();
		T_EQ_STR(f267_requests(), "configstrings 1 0|");
		f267_forward("configstrings 1 5");
		T_EQ_STR(f267_requests(), "configstrings 1 5|");
		T_EQ_STR(t_console(), "");
		f267_sleep(20000);
		f267_level("f267/b.wav", "");
		f267_precache();
		T_EQ_STR(f267_requests(), "download " F267_B "|");
		f267_end();
	}
}

/* A server that sends its precache without the exchange may not have read the
   request yet: that one is not dropped, however late, and its answer goes into
   no other file. A command that is held when such a precache comes goes out with
   the answer. */
TEST(download_wait_no_exchange)
{
	f267_start();
	f267_type(F267_A);
	f267_requests();
	f267_frames(10000);
	f267_serverdata(NULL);
	f267_level("f267/b.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "begin 7|");
	f267_answer(50, "abc");
	T_EQ_STR(f267_requests(), "nextdl|");
	f267_precache();
	f267_answer(70, "def");
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f263_holds(F267_A ".tmp", "abcdef");
	f267_end();

	f267_start();
	f267_type(F267_A);
	f267_requests();
	f267_serverdata(NULL);
	f267_forward("configstrings 1 0");
	f267_level("f267/b.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "");
	f267_answer(50, "abc");
	T_EQ_STR(f267_requests(), "configstrings 1 0|download " F267_B "|");
	f263_holds(F267_A ".tmp", "abc");

	/* it went out behind that precache, so the next one drops nothing */
	f267_precache();
	T_EQ_STR(f267_requests(), "");
	f267_answer(100, "xyz");
	f263_holds(F267_B, "xyz");
	f267_end();
}

/* A precache with no argument ends the exchange of the strings too. A request
   that is made after it is not taken for one from before the strings by the
   next precache. */
TEST(download_wait_precache_without_argument)
{
	char cmd[] = "precache";
	int files;

	f267_start();
	files = f267_open_files();
	f267_serverdata(NULL);
	f267_forward("configstrings 1 0");
	Cmd_ExecuteString(cmd);
	f267_type(F267_A);
	f267_answer(50, "abc");
	T_EQ_STR(f267_requests(), "configstrings 1 0|download " F267_A "|nextdl|");
	f267_level("f267/b.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "");
	T_EQ_INT(f267_open_files(), files + 1);
	f267_answer(100, "def");
	f263_holds(F267_A, "abcdef");
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	T_EQ_INT(f267_open_files(), files);
	f267_answer(100, "xyz");
	f263_holds(F267_B, "xyz");
	f267_end();
}

/* Once the request from before the serverdata is answered, the next one is not
   from before it: it is waited for like any other. */
TEST(download_wait_old_is_answered)
{
	f267_start();
	f267_type(F267_A);
	f267_requests();
	f267_serverdata(NULL);
	f267_answer(100, "abc");
	f267_level("f267/b.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "download " F267_B "|");
	f267_frames(10000);
	f267_level("f267/c.wav", "");
	f267_precache();
	T_EQ_STR(f267_requests(), "begin 7|");
	f267_answer(100, "xyz");
	f263_holds(F267_B, "xyz");
	T_CHECK(!f262_exists(f262_path("sound/f267/c.wav")));
	f267_end();
}

/* svc_reconnect leaves cl as it was: a precache that ran or waited, a command
   that was held and a level that was due are over with their connection. */
TEST(download_wait_reconnect_forgets)
{
	int due;

	for (due = 0; due < 2; due++)
	{
		f267_start();
		f267_type(F267_A);
		f267_requests();

		if (due)
		{
			f267_serverdata(NULL);
			f267_forward("configstrings 1 0");
		}
		else
		{
			f267_level("f267/b.wav", "");
			f267_precache();
		}

		T_EQ_STR(f267_requests(), "");
		f267_svc_reconnect(NULL);
		f267_client_connect();
		f267_answer(50, "abc");
		T_EQ_STR(f267_requests(), "");
		f267_type(F267_A);
		T_EQ_STR(f267_requests(), "download " F267_A "|");
		f267_answer(50, "abc");
		T_EQ_STR(f267_requests(), "nextdl|");
		f267_end();
	}
}

/* A server that has the player enter while the precache waits: that is over,
   and the typed download goes on to its end. */
TEST(download_wait_entered)
{
	f267_start();
	f267_type(F267_A);
	f267_level("f267/b.wav", "");
	f267_precache();
	f267_requests();
	cls.state = ca_active;
	f267_answer(50, "abc");
	T_EQ_INT(cl.precache_waits, 0);
	f267_type(F267_A);
	f267_requests();
	f267_answer(50, "def");
	T_EQ_STR(f267_requests(), "nextdl|");
	CL_StopDownload();
	cls.state = ca_connected;
	f267_answer(50, "ghi");
	T_EQ_STR(f267_requests(), "");
	f267_end();
}

/* No precache waits: a silent server ends nothing. */
TEST(download_wait_silent_typed)
{
	f267_start();
	f267_type(F267_A);
	f267_answer(50, "abc");
	f267_requests();
	f267_frames(60000);
	f267_answer(100, "def");
	f263_holds(F267_A, "abcdef");
	f267_end();
}

/* The game directory changes before the first part, which is the whole file or
   half of it, or between two: the download ends, a half file of the same name in
   the other directory is not taken for it, and the next one, which goes there,
   works (FIX514). */
static void
f267_game_change(void *arg)
{
	const int way = *(int *)arg / 2;
	char line[] = "game f267mod";
	const char *said;

	f267_start();
	t_write_file("data/f267mod/" F267_A ".tmp", "old", 3);
	f267_type(F267_A);

	if (way == 2)
	{
		f267_answer(50, "abc");
	}

	f267_requests();
	(*(int *)arg & 1 ? Cmd_ExecuteServerString : Cmd_ExecuteString)(line);
	T_EQ_STR(FS_Gamedir(), va("%s/data/f267mod", t_tmpdir()));

	if (way == 1) /* a level names its file before the answer comes */
	{
		f267_level("f267/b.wav", "");
		f267_precache();
	}

	t_console_rearm();
	t_console_reset();
	f267_answer(way == 1 ? 50 : 100, "def");
	said = strstr(t_console(), "Stopped downloading " F267_A ": the game directory changed.\n");
	T_CHECK(said && !strstr(said + 1, "Stopped") && !cls.download);
	T_EQ_STR(f267_requests(), way == 1 ? "download " F267_B "|" : "");

	if (way != 1)
	{
		f267_type(F267_B);
	}

	f267_answer(100, "next");
	f263_holds("../f267mod/" F267_B, "next");
	f263_holds("../f267mod/" F267_A ".tmp", "old");
	f263_holds("../f267mod/" F267_A, "");
	f263_holds(F267_A ".tmp", way == 2 ? "abc" : "");
	f263_holds(F267_A, "");
	f263_clear(F267_NAMES "../f267mod/" F267_A "\n../f267mod/" F267_B "\n");
}

/* Each ending that a precache asks for comes and is used (FIX514): it reads the
   map for the texture and the model for the skin, and the others are found where
   the loaders look. */
static void
f514_endings(void *unused)
{
	static const char *textures[] = {"f514/t"};
	struct { dmdl_t header; char skin[MAX_SKINNAME]; } model = {
		{IDALIASHEADER, ALIAS_VERSION}, "models/f514/skin.pcx"};
	char seen[MAX_OSPATH] = "", *map;
	unsigned checksum;
	t_text_t asked = {0};
	const char *name;
	int maplen;

	f263_connect("f514", textures, 1);
	maplen = FS_LoadFile(cl.configstrings[CS_MODELS + 1], (void **)&map);
	remove(f262_path(cl.configstrings[CS_MODELS + 1]));
	CM_LoadMap("", true, &checksum); /* the one that was read is forgotten */
	model.header.num_skins = 1;
	model.header.ofs_skins = sizeof(dmdl_t);
	allow_download_players = allow_download_models = allow_download_sounds = allow_download;
	strcpy(cl.configstrings[CS_MODELS + 2], "models/f514/m.md2");
	strcpy(cl.configstrings[CS_MODELS + 3], "sprites/f514.sp2");
	strcpy(cl.configstrings[CS_SOUNDS + 1], "f514.wav");
	strcpy(cl.configstrings[CS_IMAGES + 1], "f514");
	strcpy(cl.configstrings[CS_PLAYERSKINS], "n\\f514/k");
	f263_precache();

	while (!strncmp(name = f262_request(), "download ", 9) && asked.len < 4096)
	{
		const char *ext = strrchr(name += 9, '.');
		const qboolean bsp = !strcmp(ext, ".bsp"), md2 = !strcmp(ext, ".md2");
		const char *data = bsp ? map : md2 ? (char *)&model : name;
		const int len = bsp ? maplen : md2 ? (int)sizeof(model) : (int)strlen(name);
		void *got;

		t_text_printf(&asked, "%s\n", name);
		Q_strlcat(seen, strstr(seen, ext) ? "" : ext, sizeof(seen));
		f262_send(len, 100, data);
		CL_ParseDownload();
		T_REQUIRE(FS_LoadFile(name, &got) == len);
		T_EQ_MEM(got, data, len);
	}

	T_CHECK(!strncmp(name, "begin ", 6));
	T_EQ_STR(seen, ".bsp.md2.pcx.sp2.wav.tga.wal");
	T_CHECK(strstr(asked.data, "models/f514/skin.pcx\n") && strstr(asked.data, "textures/f514/t.wal\n"));
	f263_clear(asked.data);
}

TEST(download_wait_game_change)
{
	char out[4096];
	int i;

	for (i = 0; i < 6; i++)
	{
		T_EQ_INT(t_expect_exit(f267_game_change, &i, out, sizeof(out)), 0);
	}
}

TEST(download_each_ending_is_used)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(f514_endings, NULL, out, sizeof(out)), 0);
}

/* The three files of the server below, 12 bytes each, sent 3 at a time. */
static const char *f267_files[][2] = {
	{F267_A, "abcdefghijkl"},
	{F267_B, "ABCDEFGHIJKL"},
	{"sound/f267/c.wav", "0123456789:;"},
};

/* A server that answers each request once, in order, but when the test says
   so; one in 12 it does not answer, one in 16 it has no file for, unless it is
   good. twice sends one answer in 8 again, so that a file can have more than
   its 12 bytes, and does not wait for the client before its precache. */
typedef struct
{
	int file, at; /* what it sends, -1 for nothing */
	int queue[64][2], head, tail; /* the answers on their way */
	qboolean exchange; /* a new connection or a serverdata, and no precache after it */
	qboolean strings; /* the client asked for the level's */
	qboolean slow; /* the answers stay on their way */
	int requests, begins;
	unsigned seed;
	qboolean twice, good;
} f267_server_t;

static int
f267_random(f267_server_t *sv, int n)
{
	sv->seed = sv->seed * 1103515245u + 12345u;
	return (int)((sv->seed >> 16) % (unsigned)n);
}

static void
f267_queue(f267_server_t *sv, int file, int at)
{
	int again = sv->twice && !f267_random(sv, 8);

	do
	{
		T_REQUIRE(sv->tail < 64);
		sv->queue[sv->tail][0] = file;
		sv->queue[sv->tail++][1] = at;
	}
	while (again--);
}

/* takes what the client asked for */
static void
f267_serve(f267_server_t *sv)
{
	char all[512], name[MAX_OSPATH], *req;
	int i;

	Q_strlcpy(all, f267_requests(), sizeof(all));

	for (req = strtok(all, "|"); req; req = strtok(NULL, "|"))
	{
		int at = 0;

		if (sscanf(req, "download %127s %d", name, &at) >= 1)
		{
			sv->file = -1;

			for (i = 0; i < 3; i++)
			{
				sv->file = !strcmp(name, f267_files[i][0]) ? i : sv->file;
			}

			T_REQUIRE(sv->file >= 0);
			sv->at = Q_min(at, 12);
		}
		else if (strcmp(req, "nextdl"))
		{
			sv->begins += !strncmp(req, "begin ", 6);
			sv->strings |= !strncmp(req, "configstrings ", 14);
			continue;
		}

		sv->requests++;

		if ((sv->file < 0) || (!sv->good && !f267_random(sv, 12)))
		{
			continue;
		}

		if (!sv->good && !f267_random(sv, 16))
		{
			f267_queue(sv, -1, 0);
			sv->file = -1;
			continue;
		}

		f267_queue(sv, sv->file, sv->at);
		sv->at += 3;
		sv->file = (sv->at >= 12) ? -1 : sv->file;
	}
}

/* what is there of a file is the beginning of that file, and all of it once
   it has its name */
static void
f267_whole(int step)
{
	int i, temp;

	for (i = 0; i < 6; i++)
	{
		const char *want = f267_files[i / 2][1];
		char got[32];
		size_t len;
		FILE *f;

		temp = i & 1;
		f = fopen(f262_path(va("%s%s", f267_files[i / 2][0], temp ? ".tmp" : "")), "rb");

		if (!f)
		{
			continue;
		}

		len = fread(got, 1, sizeof(got), f);
		fclose(f);

		if ((len > 12) || memcmp(got, want, len) || (!temp && (len != 12)))
		{
			t_fail(__FILE__, __LINE__, "step %d: %s%s holds \"%.*s\"", step,
				f267_files[i / 2][0], temp ? ".tmp" : "", (int)len, got);
		}
	}
}

/* the next answer reaches the client */
static void
f267_deliver(f267_server_t *sv)
{
	char data[4] = "";
	int i, at;

	if (sv->head < sv->tail)
	{
		at = sv->queue[sv->head][1];
		i = sv->queue[sv->head++][0];
		Q_strlcpy(data, (i < 0) ? "" : f267_files[i][1] + at, sizeof(data));
		f267_answer((i < 0) ? -1 : Q_min(at + 3, 12) * 100 / 12, data);
	}

	if (sv->head == sv->tail)
	{
		sv->head = sv->tail = 0;
	}
}

/* A name is there only while its request is out, and a file is open only with
   its name. A precache that runs has a request out, its own or the one it waits
   for, and so has a command that is held. The strings count as asked for only
   until the precache, since no request is made in that time. */
static void
f267_rules(int step, int what)
{
	const char *broken = NULL;

	if (!cls.downloadout && cls.downloadname[0])
	{
		broken = "a name without a request";
	}
	else if (cls.download && !cls.downloadname[0])
	{
		broken = "a file without a name";
	}
	else if (!cls.downloadout && (cl.precache_waits || cl.held_request[0] ||
			 (precache_check && (cls.state == ca_connected))))
	{
		broken = "a wait that nothing ends";
	}
	else if (cl.strings_asked && !cl.precache_due)
	{
		broken = "strings asked for with no level due";
	}

	if (broken)
	{
		t_fail(__FILE__, __LINE__, "step %d (%d): %s", step, what, broken);
	}
}

/* the server's side of a new connection */
static void
f267_connected(f267_server_t *sv)
{
	f267_client_connect();
	sv->file = -1;
	sv->head = sv->tail = 0;
	sv->exchange = true;
	sv->strings = false;
}

/* a serverdata; without the exchange the precache waits for nothing */
static void
f267_new_level(f267_server_t *sv, qboolean exchange)
{
	f267_serverdata(NULL);

	if (exchange)
	{
		f267_forward("configstrings 1 0");
	}

	sv->exchange = exchange;
	sv->strings = false;
}

/* Whatever came before, the next level is entered, with its files, when the
   server answers from now on. */
static void
f267_gets_in(f267_server_t *sv, int step)
{
	int begins = sv->begins, n;

	sv->good = true;
	sv->slow = false;
	Cvar_Set("allow_download", "1");
	rmdir(f262_path("sound/f267/c.wav.tmp"));
	f267_new_level(sv, true);

	for (n = 0; (n < 64) && (sv->begins == begins) && !t_failures(); n++)
	{
		f267_serve(sv);

		if (sv->exchange && sv->strings && (sv->head == sv->tail))
		{
			if (f267_random(sv, 2))
			{
				f267_sleep(20000);
			}

			sv->exchange = false;
			f267_level("f267/a.wav", "f267/c.wav");
			f267_precache();
		}
		else if (sv->head < sv->tail)
		{
			f267_deliver(sv);
		}
		else
		{
			f267_frames(1000);
		}

		f267_rules(step, -1);
	}

	if ((sv->begins == begins) || !f262_exists(f262_path(F267_A)) ||
		!f262_exists(f262_path("sound/f267/c.wav")))
	{
		t_fail(__FILE__, __LINE__, "step %d: the player does not get in", step);
	}

	sv->good = false;
}

/* Precaches, typed downloads, level changes and new connections of every kind,
   a sleep, a file that cannot be opened, answers that come, come late, never,
   twice or to nothing, in any order: one file is open at most, no file has
   another's data, an answer brings one request at most, nothing waits for what
   does not come, and the player gets in. */
TEST(download_wait_any_order)
{
	int twice;

	for (twice = 0; twice < 2; twice++)
	{
		f267_server_t sv = {-1};
		int step, files, whole = 0, bounds = 0;

		f267_start();
		files = f267_open_files();
		stub_clear_state = stub_client_clear_state;
		sv.seed = 267;
		sv.twice = twice;

		for (step = 0; (step < 8000) && !t_failures(); step++)
		{
			int what = f267_random(&sv, 64), before = sv.requests, i;

			if ((what < 32) && sv.slow)
			{
				/* no answer: a precache, a typed download, a level or time */
				what = 34 + f267_random(&sv, 19);
			}

			if (what < 32)
			{
				f267_deliver(&sv);
			}
			else if (what < 34)
			{
				sv.slow = !sv.slow;
			}
			else if (what < 42)
			{
				/* behind the exchange, and so behind the answers */
				if (twice || !sv.exchange || (sv.strings && (sv.head == sv.tail)))
				{
					char demo[] = "precache";

					sv.exchange = false;
					f267_level(f267_random(&sv, 2) ? "f267/a.wav" : "f267/b.wav",
						f267_random(&sv, 2) ? "f267/c.wav" : "");

					if (f267_random(&sv, 4))
					{
						f267_precache();
					}
					else
					{
						Cmd_ExecuteString(demo);
					}
				}
			}
			else if (what < 46)
			{
				f267_type(f267_files[f267_random(&sv, 3)][0]);
			}
			else if (what < 48)
			{
				f267_new_level(&sv, f267_random(&sv, 4));
			}
			else if (what < 51)
			{
				f267_frames(6000);
			}
			else if (what < 52)
			{
				f267_sleep(20000);
			}
			else if (what < 53)
			{
				bounds += cl.precache_waits || cl.held_request[0];
				f267_frames(10000);

				if ((cls.state == ca_connected) && (cl.precache_waits || cl.held_request[0]))
				{
					t_fail(__FILE__, __LINE__, "step %d: waits on", step);
				}
			}
			else if (what < 54)
			{
				/* it is needed again */
				i = f267_random(&sv, 3);
				whole += !remove(f262_path(f267_files[i][0]));
			}
			else if (what < 56)
			{
				/* an answer to nothing */
				if (!cls.downloadout && (sv.head == sv.tail))
				{
					f267_answer(50, "???");
				}
			}
			else if (what < 57)
			{
				/* the player is in; twice has that at any time */
				if (twice || (!precache_check && !cl.precache_due))
				{
					cls.state = ca_active;
				}
			}
			else if (what < 58)
			{
				CL_Changing_f();
			}
			else if (what < 59)
			{
				CL_Reconnect_f();

				if (cls.state == ca_connecting)
				{
					f262_base();
					f267_connected(&sv);
				}
			}
			else if (what < 60)
			{
				/* c cannot be opened, or can again */
				if (rmdir(f262_path("sound/f267/c.wav.tmp")))
				{
					mkdir(f262_path("sound/f267/c.wav.tmp"), 0755);
				}
			}
			else if (what < 61)
			{
				Cvar_Set("allow_download", f267_random(&sv, 4) ? "1" : "0");
			}
			else if (what < 62)
			{
				f267_svc_reconnect(f267_random(&sv, 2) ? "???" : NULL);
				f267_connected(&sv);
			}
			else if ((what < 63) && !f267_random(&sv, 2))
			{
				CL_Disconnect();
				f262_base();
				f267_connected(&sv);
			}
			else if (!f267_random(&sv, 8))
			{
				f267_gets_in(&sv, step);
				before = sv.requests;
			}

			f267_rules(step, what);
			f267_serve(&sv);
			T_CHECK(sv.requests - before <= 1);

			if (cls.download)
			{
				fflush(cls.download);
			}

			T_EQ_INT(f267_open_files(), files + (cls.download != NULL));

			if (!twice)
			{
				f267_whole(step);
			}

			t_console_reset();
		}

		if (!t_failures())
		{
			f267_gets_in(&sv, step);
		}

		/* it did go on */
		T_CHECK(sv.requests > 300);
		T_CHECK(sv.begins > 300);
		T_CHECK(whole > 50);
		T_CHECK(bounds > 5);
		f267_end();
		rmdir(f262_path("sound/f267/c.wav.tmp"));
		f263_clear("sound/f267/c.wav\n");
	}
}

/* ---- a download and the strings of a level, from the real server (FIX267) ---- */

extern cvar_t *cl_timeout;

/* a client in a game on that server */
static void
f267_join(int optimize)
{
	static byte in[MAX_MSGLEN];
	netadr_t from;
	int i;

	f267_start();
	stub_clear_state = stub_client_clear_state;
	SZ_Init(&net_message, in, sizeof(in));

	while (NET_GetPacket(NS_SERVER, &from, &net_message) ||
			NET_GetPacket(NS_CLIENT, &from, &net_message))
	{
	}

	NET_Config(false);
	memset(&from, 0, sizeof(from));
	from.type = NA_LOOPBACK;
	cls.quakePort = 0;
	Netchan_Setup(NS_CLIENT, &cls.netchan, from, 0);
	cls.state = ca_active;
	CL_InitInput();
	cl_timeout->value = 120;
	userinfo_modified = false;
	Cmd_AddCommand("cmd", CL_ForwardToServer_f);
	Cmd_AddCommand("changing", CL_Changing_f);
	Cmd_AddCommand("reconnect", CL_Reconnect_f);

	for (i = 0; i < MAX_EDICTS; i++)
	{
		memset(CL_AllocEntity(i), 0, sizeof(centity_t));
	}

	cl_entities = NULL;
	ls_start(optimize);
}

static void
f267_leave(void)
{
	ls_stop();
	Cmd_RemoveCommand("cmd");
	Cmd_RemoveCommand("changing");
	Cmd_RemoveCommand("reconnect");
	cl_timeout->value = 0;
	f267_end();
}

static void
f267_tick(int ms)
{
	cls.realtime += ms;
	curtime = cls.realtime;
}

/* the client's half of a frame that reads, and the one that sends */
static void
f267_read(void)
{
	f267_tick(20);
	CL_ReadPackets();
	Cbuf_Execute();
}

static void
f267_send(void)
{
	f267_tick(20);
	CL_SendCmd();
}

/* the client has what the server has for this level */
static void
f267_has_level(const char *what)
{
	int i, lost = 0, first = -1;

	for (i = 0; i < MAX_CONFIGSTRINGS; i++)
	{
		if (strcmp(cl.configstrings[i], ls_string(i)))
		{
			first = lost++ ? first : i;
		}
	}

	if (lost)
	{
		t_fail(__FILE__, __LINE__, "%s: %d configstrings lost, first %d, status bar \"%s\"",
			what, lost, first, cl.configstrings[CS_STATUSBAR]);
	}

	for (i = 1, lost = 0; ls_baseline(i); i++)
	{
		const entity_state_t *want = ls_baseline(i), *got = &CL_AllocEntity(i)->baseline;

		lost += (got->modelindex != want->modelindex) || (got->skinnum != want->skinnum) ||
			(got->origin[0] != want->origin[0]);
	}

	if (lost || (i < 100))
	{
		t_fail(__FILE__, __LINE__, "%s: %d of %d baselines lost", what, lost, i);
	}
}

/* what there is of a server's file is its beginning, and all of it once it
   has its name; how long it is */
static int
f267_length(int file, const char *suffix)
{
	static byte got[70000];
	int len, i;
	FILE *f;

	if (cls.download)
	{
		fflush(cls.download);
	}

	f = fopen(f262_path(va("%s%s", ls_names[file], suffix)), "rb");

	if (!f)
	{
		return -1;
	}

	len = (int)fread(got, 1, sizeof(got), f);
	fclose(f);

	for (i = 0; (i < len) && (i < ls_sizes[file]) && (got[i] == ls_byte(file, i)); i++)
	{
	}

	if ((i < len) || (!*suffix && (len != ls_sizes[file])))
	{
		t_fail(__FILE__, __LINE__, "%s%s: %d bytes, right up to %d", ls_names[file],
			suffix, len, i);
	}

	return len;
}

/* frames without a loss, until the client has begun the level; open is
   whether the server had a file open when the precache asked for its own */
static int
f267_play(int *open, const char *what)
{
	int n;

	for (n = 0, *open = -1; (n < 400) && !ls_begun(); n++)
	{
		f267_read();

		if (precache_check && (*open < 0))
		{
			*open = ls_has_open();
			f267_has_level(what);
		}

		f267_send();
		ls_read();
		ls_send();
	}

	return n;
}

/* A packet from the game takes the request along, unless the one before is not
   acknowledged: then it is still in the queue, and goes with it. */
TEST(download_wait_serverdata_packet)
{
	int left;

	for (left = 0; left < 2; left++)
	{
		f267_join(7);

		if (left)
		{
			MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
			MSG_WriteString(&cls.netchan.message, "wave 1");
			f267_send();
		}

		f267_type(ls_names[0]);
		f267_send();
		T_EQ_INT(cls.netchan.message.cursize > 0, left);
		f267_serverdata(NULL);
		T_EQ_STR(cls.downloadname, left ? "" : ls_names[0]);
		f267_leave();
	}
}

static void
f267_lose(netsrc_t side)
{
	netadr_t from;

	T_CHECK(NET_GetPacket(side, &from, &net_message));
}

/* The first chunk, "new" and the serverdata are each lost once, and sent again
   a second later. So "nextdl" is sent by itself, before the serverdata is read,
   and the server has the chunk in its queue when it reads what comes next. */
static void
f267_losses(void)
{
	int n;

	ls_send(); /* the chunk */
	f267_lose(NS_CLIENT);
	f267_tick(1001);
	ls_send();
	f267_read();
	f267_send(); /* "new" */
	f267_lose(NS_SERVER);

	for (n = 0; (n < 4) && !cls.download; n++)
	{
		f267_tick(1001);
		f267_send();
		ls_read();
		f267_tick(1001);
		ls_send();
		f267_read();
	}

	T_CHECK(cls.download != NULL);
	f267_send();
	ls_read();
	ls_send(); /* the serverdata */
	f267_lose(NS_CLIENT);
	f267_tick(1001);
	ls_send();
	f267_read();
	f267_send(); /* "nextdl" */
	ls_read();
	ls_send();
}

/* A level change with no download under way (0), with the request and "new" in
   one packet (1), with the first chunk read before "new" is sent, so that
   "new" and "nextdl" are in one (2), with losses (3), or with a request that
   the server never answers: the eighth command of a packet (4). */
static void
f267_change(int optimize, int order)
{
	/* the half that stays, and the frames of 40 ms more than without a
	   download: an answer, two resends after a second, 10 seconds */
	static const int half[] = {-1, 1024, 2048, 2048, -1};
	static const int more[] = {0, 0, 1, 60, 253};
	static int frames;
	char name[64];
	int files, open, n;

	Com_sprintf(name, sizeof(name), "sv_optimize_mp_loadtime %d, order %d", optimize, order);
	f267_join(optimize);
	files = f267_open_files();
	ls_level();
	ls_send();

	for (n = 0; (n < 7) && (order == 4); n++)
	{
		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		MSG_WriteString(&cls.netchan.message, "wave 1");
	}

	if (order)
	{
		f267_type(ls_names[0]);
	}

	if (order > 1)
	{
		f267_send();
		f267_read();
		f267_send();
		ls_read();
	}

	if (order == 2)
	{
		ls_send();
	}
	else if (order == 3)
	{
		f267_losses();
	}

	n = f267_play(&open, name);
	T_CHECK(ls_begun());
	frames = order ? frames : n;
	T_CHECK(n <= frames + more[order]);
	T_EQ_INT(f267_open_files(), files);
	T_EQ_INT(f267_length(1, ""), ls_sizes[1]);
	T_EQ_INT(f267_length(0, ".tmp"), half[order]);
	T_CHECK((half[order] < 0) == !strstr(t_console(), va("Stopped downloading %s: "
		"the files of this level go first.", ls_names[0])));
	T_CHECK((order != 4) == !strstr(t_console(), "The server does not answer for a download."));

	/* the server still had that file open when the level's was asked for;
	   asked for again, it comes from its start */
	T_EQ_INT(open, half[order] > 0);
	f267_type(ls_names[0]);

	for (n = 0; (n < 100) && (f267_length(0, "") < 0); n++)
	{
		f267_send();
		ls_read();
		ls_send();
		f267_read();
	}

	T_EQ_INT(f267_length(0, ""), ls_sizes[0]);
	f267_leave();
}

static void
f267_strings(int order)
{
	static const int optimizes[] = {7, 0};
	int i;

	for (i = 0; i < 2; i++)
	{
		f267_change(optimizes[i], 0);
		f267_change(optimizes[i], order);
	}
}

/* Every string and baseline of a level arrives, in as many frames as with no
   download but for those of the wait, and what the level needs is there. */
TEST(download_level_one_packet)
{
	f267_strings(1);
}

TEST(download_level_chunk_first)
{
	f267_strings(2);
}

TEST(download_level_losses)
{
	f267_strings(3);
}

TEST(download_level_never_answered)
{
	f267_strings(4);
}

/* The server says "changing", loads the map and says "reconnect" (SV_Map). A
   download typed in between is read after the load, so its first chunk and
   "reconnect" come in one packet (apart); or both commands come in one, to a
   player who is in the game, with the file open or not. No precache runs
   that would ask for the level when the file ends, so the commands are not
   left out: the player gets in, and the half file stays. */
TEST(download_level_changing_before_the_load)
{
	int apart, opened, open, len;

	for (apart = 0; apart < 2; apart++)
	{
		for (opened = 0; opened < 2; opened++)
		{
			f267_join(0);
			ls_level();
			ls_send();
			f267_play(&open, "first");
			f267_read();
			f267_send();
			ls_read();
			cls.state = ca_active; /* the first frame of the level */
			remove(f262_path(ls_names[1]));
			f267_type(ls_names[0]);
			f267_send(); /* on its way */

			if (opened)
			{
				ls_read();
				ls_send();
				f267_read();
				T_CHECK(cls.download != NULL);
				f267_send();
				ls_read(); /* or the server sends no more */
			}

			if (apart)
			{
				ls_changing();
				ls_send();
				f267_read();
				T_EQ_INT(cls.state, ca_connected);
			}

			ls_level();
			ls_read(); /* the request, after the load */
			f267_play(&open, "second");
			T_CHECK(ls_begun());
			T_EQ_INT(f267_length(1, ""), ls_sizes[1]);
			len = f267_length(0, ".tmp");
			T_CHECK((len > 0) && (len < ls_sizes[0]));

			/* typed again, it comes from its start */
			f267_type(ls_names[0]);

			for (len = 0; (len < 100) && (f267_length(0, "") < 0); len++)
			{
				f267_send();
				ls_read();
				ls_send();
				f267_read();
			}

			T_EQ_INT(f267_length(0, ""), ls_sizes[0]);
			f267_leave();
		}
	}
}

/* Reads, sends and losses on both sides, level changes, typed downloads and
   sleeps in any order, "changing" with "reconnect" or before it, also while a
   file of the level comes in, but for a second change while the client asks
   for the level's strings: two such exchanges at once can be too much for the
   server's queue, download or not. Whenever the client begins a level it has all of it, and no
   file has another's data. */
TEST(download_level_any_order)
{
	f267_server_t dice = {0};
	int optimize, step, begun, held = 0, levels = 0, whole = 0, kept = 0;
	netadr_t from;

	dice.seed = 267;

	for (optimize = 7; optimize >= 0; optimize -= 7)
	{
		f267_join(optimize);

		for (step = 0, begun = 1; (step < 150000) && !t_failures(); step++)
		{
			int what = f267_random(&dice, 256), file;

			if (what < 60)
			{
				f267_read();
			}
			else if (what < 120)
			{
				f267_send();
			}
			else if (what < 180)
			{
				ls_read();
			}
			else if (what < 240)
			{
				ls_send();
			}
			else if (what < 244)
			{
				NET_GetPacket((what & 1) ? NS_SERVER : NS_CLIENT, &from, &net_message);
			}
			else if (what < 247)
			{
				/* two that the server has, and one that it has not */
				f267_type((what < 246) ? ls_names[what & 1] : LS_DIR "/none.wav");
			}
			else if (what < 248)
			{
				f267_sleep(20000);
			}
			else if (!begun && !(precache_check && cls.download))
			{
				/* the client asks for the level, and has no file of it open */
			}
			else if (what & 1)
			{
				/* the map loads, and the client may read this first */
				ls_changing();
			}
			else if (!f267_random(&dice, 4))
			{
				/* also while a file of the level comes in: the commands are
				   left out, and the precache asks for the new level */
				kept += CL_DownloadKeepsLevel();
				ls_level();
			}

			/* whatever it was doing when the level changed, it asks for it */
			if (ls_ignored())
			{
				t_fail(__FILE__, __LINE__, "sv_optimize_mp_loadtime %d, step %d: "
					"the client does not ask for the level", optimize, step);
			}

			held += cl.held_request[0] != 0;
			f267_rules(step, what);

			if (ls_begun() && !begun)
			{
				f267_has_level(va("sv_optimize_mp_loadtime %d, step %d", optimize, step));
				levels++;

				for (file = 0; file < LS_FILES; file++)
				{
					f267_length(file, ".tmp");
					whole += (f267_length(file, "") > 0);
					remove(f262_path(ls_names[file]));
				}
			}

			begun = ls_begun();
			t_console_reset();
		}

		f267_leave();
	}

	/* it did go on */
	T_CHECK(levels > 100);
	T_CHECK(whole > 100);
	T_CHECK(held > 10);
	T_CHECK(kept > 10);
}
