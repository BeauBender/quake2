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
 * The f263_ part (FIX263, FIX268) holds that a precache asks for each
 * name once, whatever ends its download, and drops none, and that no two
 * names share a temporary file.
 *
 * =======================================================================
 */

#include <sys/resource.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"

void CL_ParseDownload(void);
void CL_DownloadFileName(char *dest, int destlen, char *fn);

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

/* removes the names of a list, their temporary files and directories */
static void
f263_clear(const char *list)
{
	char name[MAX_OSPATH];

	while (*list)
	{
		list = f263_next(list, name);
		remove(f262_path(name));
		remove(f262_path(va("%s.tmp", name)));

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
		fclose(cls.download);
		cls.download = NULL;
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
