/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * The level name and the files it names (FIX272). A map, gamemap or
 * demomap name ends in SV_Map, which copied it into level[MAX_QPATH]
 * unbounded (demomap passes its argument straight in), and becomes
 * sv.name, which SV_WriteLevelFile and SV_CheckForSavegame join onto
 * <gamedir>/save/current with no check of their own. SV_Map now refuses
 * a name too long for its buffer and one with a ".." component, with a
 * message, before the level changes. A server reaches all three commands
 * through svc_stufftext on a listen client.
 *
 * Each case runs in a forked child, which keeps the server state and any
 * mounted pak to itself.
 *
 * =======================================================================
 */


#include <errno.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"

/* A game module that spawns nothing and saves nothing. */
static void
sd_spawn(const char *mapname, char *entities, const char *spawnpoint)
{
}

static void
sd_void(void)
{
}

static void
sd_write_game(const char *filename, qboolean autosave)
{
}

static void
sd_file(const char *filename)
{
}

static void
sd_server(void)
{
	static client_t clients[1];
	static edict_t edicts[2];
	static game_export_t fake;

	memset(clients, 0, sizeof(clients));
	memset(edicts, 0, sizeof(edicts));
	memset(&fake, 0, sizeof(fake));
	fake.SpawnEntities = sd_spawn;
	fake.RunFrame = sd_void;
	fake.Shutdown = sd_void;
	fake.WriteGame = sd_write_game;
	fake.ReadGame = sd_file;
	fake.WriteLevel = sd_file;
	fake.ReadLevel = sd_file;
	fake.edicts = edicts;
	fake.edict_size = sizeof(edict_t);
	fake.num_edicts = 2;
	fake.max_edicts = 2;
	ge = &fake;

	Cvar_FullSet("maxclients", "1", CVAR_SERVERINFO | CVAR_LATCH);
	svs.clients = clients;
	svs.initialized = true;
	svs.demofile = NULL;
	sv.state = ss_game;
	sv.attractloop = false;
	Com_SetServerState(ss_game);
	SZ_Init(&sv.multicast, sv.multicast_buf, sizeof(sv.multicast_buf));
}

/* <gamedir>/<rel> */
static void
sd_path(char *out, size_t n, const char *rel)
{
	snprintf(out, n, "%s/%s", FS_Gamedir(), rel);
}

static void
sd_write(const char *rel, const char *text)
{
	char path[MAX_OSPATH];
	FILE *f;

	sd_path(path, sizeof(path), rel);
	FS_CreatePath(path);
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fputs(text, f);
	fclose(f);
}

/* 'f' for a regular file, 'd' for a directory, '-' for nothing */
static int
sd_kind(const char *rel)
{
	char path[MAX_OSPATH];
	struct stat st;

	sd_path(path, sizeof(path), rel);

	if (stat(path, &st) != 0)
	{
		return '-';
	}

	return S_ISDIR(st.st_mode) ? 'd' : (S_ISREG(st.st_mode) ? 'f' : '?');
}

/* Runs fn in a child; it must end normally. Its output is in out. */
static void
sd_run(void (*fn)(void *), void *arg, char *out, size_t n)
{
	int status = t_expect_exit(fn, arg, out, n);

	if (status != 0)
	{
		printf("%s", out);
	}

	T_EQ_INT(status, 0);
}

#define T272_ENTS "{\n\"classname\" \"worldspawn\"\n}\n"

/* The smallest loadable map (as in test_cl_demoprep.c), built into buf
   (4096 bytes); returns its size. */
static int
t272_build_map(byte *buf)
{
	dheader_t *h = (dheader_t *)buf;
	dplane_t plane;
	dnode_t node;
	texinfo_t tex;
	dleaf_t leafs[2];
	unsigned short leafbrush = 0;
	dmodel_t models[2];
	dbrush_t brush;
	dbrushside_t side;
	darea_t area;
	int ofs = sizeof(dheader_t);
	int i;

	memset(buf, 0, 4096);
	memset(&plane, 0, sizeof(plane));
	memset(&node, 0, sizeof(node));
	memset(&tex, 0, sizeof(tex));
	memset(leafs, 0, sizeof(leafs));
	memset(models, 0, sizeof(models));
	memset(&brush, 0, sizeof(brush));
	memset(&side, 0, sizeof(side));
	memset(&area, 0, sizeof(area));

	plane.normal[0] = 1;
	plane.type = PLANE_X;
	node.children[0] = -2;
	node.children[1] = -1;
	Q_strlcpy(tex.texture, "e1u1/floor1_1", sizeof(tex.texture));
	leafs[0].contents = CONTENTS_SOLID;
	leafs[0].cluster = -1;
	leafs[0].numleafbrushes = 1;
	leafs[1].cluster = 0;

	for (i = 0; i < 2; i++)
	{
		VectorSet(models[i].mins, -64, -64, -64);
		VectorSet(models[i].maxs, 64, 64, 64);
	}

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

	LUMP(LUMP_ENTITIES, T272_ENTS, (int)strlen(T272_ENTS) + 1);
	LUMP(LUMP_PLANES, &plane, (int)sizeof(plane));
	LUMP(LUMP_NODES, &node, (int)sizeof(node));
	LUMP(LUMP_TEXINFO, &tex, (int)sizeof(tex));
	LUMP(LUMP_LEAFS, leafs, (int)sizeof(leafs));
	LUMP(LUMP_LEAFBRUSHES, &leafbrush, (int)sizeof(leafbrush));
	LUMP(LUMP_MODELS, models, (int)sizeof(models));
	LUMP(LUMP_BRUSHES, &brush, (int)sizeof(brush));
	LUMP(LUMP_BRUSHSIDES, &side, (int)sizeof(side));
	LUMP(LUMP_AREAS, &area, (int)sizeof(area));

#undef LUMP

	return ofs;
}

/* That map at data/baseq2/<rel>. */
static void
t272_write_map(const char *rel)
{
	static byte buf[4096];
	char path[MAX_OSPATH];
	int len = t272_build_map(buf);

	snprintf(path, sizeof(path), "data/baseq2/%s", rel);
	t_write_file(path, buf, len);
}

static int t272_reads;  /* calls of the game's ReadLevel */

static void
t272_read_level(const char *filename)
{
	t272_reads++;
}

/* Runs one command; a Com_Error(ERR_DROP) from it ends only the command,
   as in Qcommon_Frame. Its message is in the child's output. */
static void
t272_exec(const char *cmd)
{
	static char line[1024];

	Q_strlcpy(line, cmd, sizeof(line));

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cmd_ExecuteString(line);
	}

	t_rearm_abortframe();
}

/* A server up on a level; the drop's SV_Shutdown frees the client list,
   so it is allocated. */
static void
t272_server(void)
{
	sd_server();
	svs.clients = Z_Malloc(sizeof(client_t));
	memset(svs.clients, 0, sizeof(client_t));
	Q_strlcpy(sv.name, "t272prev", sizeof(sv.name));
}

static void
t272_gamemap_child(void *arg)
{
	t272_server();
	t272_exec(va("gamemap %s", (const char *)arg));
	T_CHECK(Com_ServerState() != ss_game);

	/* whatever level is now up is left for another: it is saved, if at
	   all, inside save/current (a level that came up keeps its name) */
	if (Com_ServerState() != ss_game)
	{
		t272_server();
	}

	t272_exec("gamemap t272_next.pcx");
}

/* `gamemap ../t272esc` with a loadable map at <gamedir>/t272esc.bsp
   (that is, maps/../t272esc.bsp): the level does not come up, and the
   next gamemap writes no save/t272esc.sv2 or .sav outside save/current.
   SV_Map refuses the name with its message. Mutant: the ".." refusal in
   SV_Map removed (no message; FS_FOpenFile's own ".." refusal still
   stops the load, so the files stay unwritten). */
TEST(sv_gamemap_dotdot_name_writes_no_level_outside)
{
	char out[8192], name[] = "../t272esc";

	/* maps/ must be there for the OS to resolve maps/.. at all */
	t272_write_map("maps/t272ok.bsp");
	t272_write_map("t272esc.bsp");
	sd_run(t272_gamemap_child, name, out, sizeof(out));
	T_CHECK(strstr(out, "it has a .. component") != NULL);
	T_EQ_INT(sd_kind("save/t272esc.sv2"), '-');
	T_EQ_INT(sd_kind("save/t272esc.sav"), '-');
}

static void
t272_pic_child(void *arg)
{
	t272_server();
	ge->ReadLevel = t272_read_level;
	t272_reads = 0;
	Cvar_Set("sv_noreload", "0");
	Cvar_Set("deathmatch", "0");
	t272_exec("gamemap ../t272pic.pcx");
	T_EQ_INT(t272_reads, 0);
}

/* A picture level named ../t272pic.pcx, with level files at
   save/t272pic.pcx.sav and .sv2 (outside save/current): the game reads
   no level, and the files are as they were. The picture level is not
   checked against any file, so only SV_Map's refusal keeps the level
   from coming up as ../t272pic.pcx. Mutant: the ".." refusal in SV_Map
   removed (no message; the level comes up and SV_CheckForSavegame opens
   save/current/../t272pic.pcx.sav). */
TEST(sv_pic_dotdot_name_reads_no_level_outside)
{
	char out[8192];

	sd_write("save/t272pic.pcx.sav", "level\n");
	sd_write("save/t272pic.pcx.sv2", "level\n");
	sd_run(t272_pic_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "it has a .. component") != NULL);
	T_EQ_INT(sd_kind("save/t272pic.pcx.sv2"), 'f');
	T_EQ_INT(sd_kind("save/t272pic.pcx.sav"), 'f');
}

/* A pak at data/baseq2/<rel> with one entry, name, holding a map. */
static void
t272_write_pak(const char *rel, const char *name)
{
	static byte buf[12 + 4096 + 64];
	int len = t272_build_map(buf + 12);
	byte *d = buf + 12 + len;
	char path[MAX_OSPATH];
	int v[3], i;

	v[0] = IDPAKHEADER;
	v[1] = 12 + len;
	v[2] = 64;
	memset(d, 0, 64);
	Q_strlcpy((char *)d, name, 56);

	for (i = 0; i < 4; i++)
	{
		d[56 + i] = (12 >> (8 * i)) & 255;
		d[60 + i] = (len >> (8 * i)) & 255;
		buf[i] = (v[0] >> (8 * i)) & 255;
		buf[4 + i] = (v[1] >> (8 * i)) & 255;
		buf[8 + i] = (v[2] >> (8 * i)) & 255;
	}

	snprintf(path, sizeof(path), "data/baseq2/%s", rel);
	t_write_file(path, buf, 12 + len + 64);
}

static void
t272_probe_child(void *arg)
{
	char name[64], path[MAX_OSPATH];
	struct stat st;

	/* mounts the pak, in this child only, as a download is */
	T_CHECK(FS_AddPAKFromGamedir("pak-t272.pak"));

	/* 57 slashes, then ../../: 63 characters, as long as a level name
	   can be */
	memset(name, '/', 57);
	strcpy(name + 57, "../../");

	t272_server();
	t272_exec(va("demomap \"%s\"", name));
	T_CHECK(Com_ServerState() != ss_game);

	if (Com_ServerState() != ss_game)
	{
		t272_server();
	}

	t272_exec("gamemap t272_next.pcx");
	snprintf(path, sizeof(path), "%s/.sv2", FS_Gamedir());
	T_CHECK(stat(path, &st) != 0);
}

/* The review's probe. A pak entry maps/. holds a map; `demomap
   "<57 x '/'>../../"` built maps/<name>.bsp truncated to maps/<57 x
   '/'>. (MAX_QPATH), which FS_FOpenFile reads as maps/. and loads, so
   the level came up as ss_game with that sv.name, and the next gamemap
   wrote the level file to <gamedir>/.sv2, outside save/current (when the
   gamedir is short enough for the whole path to fit MAX_OSPATH, as with
   TMPDIR=/tmp). Now SV_Map refuses the name. Mutant: the ".." refusal in
   SV_Map removed (the message is not printed; with a short gamedir the
   file is written). */
TEST(sv_demomap_truncated_dotdot_name_refused)
{
	char out[8192];

	t272_write_pak("pak-t272.pak", "maps/.");
	sd_run(t272_probe_child, NULL, out, sizeof(out));
	T_CHECK(unlink(va("%s/data/baseq2/pak-t272.pak", t_tmpdir())) == 0);
	T_CHECK(strstr(out, "it has a .. component") != NULL);
	T_EQ_INT(sd_kind(".sv2"), '-');
}

/* "<command> <name>", the name n characters of 'a' ending in ".pcx" */
static void
t272_long_child(void *arg)
{
	const char *const *c = arg;
	char name[300];
	int n = atoi(c[1]);

	memset(name, 'a', n - 4);
	strcpy(name + n - 4, ".pcx");
	t272_server();
	t272_exec(va("%s %s", c[0], name));
	T_CHECK(Com_ServerState() != ss_pic);
}

/* A name of MAX_QPATH (64) characters or more through map, gamemap and
   demomap: refused with a message, no overflow (run it under ASAN=1).
   map and gamemap were bounded before FIX272 by SV_GameMap_f's own
   check; demomap passed its argument straight to SV_Map, whose strcpy
   into level[MAX_QPATH] overflowed. Mutant: the length check in SV_Map
   removed (the demomap cases overflow; ASAN ends the child, and without
   ASAN the message is missing). */
TEST(sv_long_level_name_refused)
{
	static const char *const cases[][2] = {
		{"map", "204"}, {"gamemap", "204"}, {"demomap", "204"},
		{"demomap", "64"}
	};
	char out[8192];
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		sd_run(t272_long_child, (void *)cases[i], out, sizeof(out));

		if (!strstr(out, "too long"))
		{
			t_fail(__FILE__, __LINE__, "%s of %s characters: no refusal; the child said:\n%s",
				cases[i][0], cases[i][1], out);
		}
	}
}

static void
t272_subdir_child(void *arg)
{
	char cmd[] = "gamemap t272dir/m", next[] = "gamemap t272_next.pcx";

	sd_server();
	Q_strlcpy(sv.name, "t272prev", sizeof(sv.name));
	Cmd_ExecuteString(cmd);
	T_EQ_INT(Com_ServerState(), ss_game);
	T_CHECK(strcmp(sv.name, "t272dir/m") == 0);
	Cmd_ExecuteString(next);
}

/* A map in a subdirectory, maps/t272dir/m.bsp, comes up as `gamemap
   t272dir/m`, as on the base; leaving it, its level file is tried at
   save/current/t272dir/m.sv2, inside save/current. Today that directory
   is not made, so the level is not saved (reported). Green on the base
   by design. Mutant: SV_GameMap_f refusing any name with a '/' (an
   over-broad refusal; the map never comes up). */
TEST(sv_gamemap_subdir_map_kept)
{
	char out[8192];

	t272_write_map("maps/t272dir/m.bsp");
	sd_run(t272_subdir_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "save/current/t272dir/m.sv2") != NULL);
	T_EQ_INT(sd_kind("save/t272dir"), '-');
}

static void
t272_valid_child(void *arg)
{
	t272_server();
	t272_exec("gamemap t272ok$spot+t272_next.pcx");
	T_EQ_INT(Com_ServerState(), ss_game);
	T_CHECK(strcmp(sv.name, "t272ok") == 0);
	t272_server();
	t272_exec("gamemap *t272ok");
	T_EQ_INT(Com_ServerState(), ss_game);
	t272_server();
	t272_exec("gamemap t272_a..b.pcx");
	T_EQ_INT(Com_ServerState(), ss_pic);
	t272_server();
	t272_exec("demomap t272_x.cin");
	t272_server();
	t272_exec("demomap t272_x.dm2");
}

/* The names that keep working: a "$" spawnpoint with a "+" chain, the
   "*" prefix, a picture name with a ".." inside a component, and a
   cinematic and a demo name (missing here, so they may fail to load, but
   the name check refuses neither). Mutant: SV_Map refusing any ".."
   substring (the picture level never comes up). */
TEST(sv_valid_level_names_kept)
{
	char out[8192];

	t272_write_map("maps/t272ok.bsp");
	sd_run(t272_valid_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "refused") == NULL);
}
