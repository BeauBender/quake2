/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * Below them, what a savegame's server.ssv may set (FIX273, FIX103,
 * FIX287): the map command, which reaches the same SV_Map, and the
 * CVAR_LATCH cvars. Then a save that is cut or odd (FIX434): its .sv2, its
 * server.ssv as the menus ask for it, and its player count.
 *
 * And whose text may start a level, load or save (FIX455): the player's and
 * that of the game that runs here, not that of a server on another computer
 * and not a demo's.
 *
 * Each case runs in a forked child, which keeps the server state and any
 * mounted pak to itself.
 *
 * =======================================================================
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE     /* RTLD_NEXT */
#endif

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/input.h"
#include "../../src/client/menu/header/vidrules.h"
/* both headers name a client_state_t, of which this file uses client.h's */
#define client_state_t sv_client_state_t
#include "../../src/server/header/server.h"
#undef client_state_t

/* A game module that spawns nothing and saves a word: a file that it does
   not write is a save that is not made (FIX554). */
static void
sd_spawn(const char *mapname, char *entities, const char *spawnpoint)
{
}

static void
sd_void(void)
{
}

static void
sd_file(const char *filename)
{
}

static void
sd_write_level(const char *filename)
{
	FILE *f = fopen(filename, "wb");

	T_CHECK(f != NULL);

	if (f)
	{
		fputs("game\n", f);
		fclose(f);
	}
}

static void
sd_write_game(const char *filename, qboolean autosave)
{
	sd_write_level(filename);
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
	fake.WriteLevel = sd_write_level;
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

/* That file with this text. One that cannot be made fails the test, which
   goes on. */
static void
sd_write(const char *rel, const char *text)
{
	char path[MAX_OSPATH];
	FILE *f;

	sd_path(path, sizeof(path), rel);
	FS_CreatePath(path);
	f = fopen(path, "wb");
	T_CHECK(f != NULL);

	if (!f)
	{
		return;
	}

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

/* a file's bytes, -1 for no file */
static int
sd_size(const char *rel)
{
	char path[MAX_OSPATH];
	struct stat st;

	sd_path(path, sizeof(path), rel);

	return (stat(path, &st) == 0) ? (int)st.st_size : -1;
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
   (4096 bytes, of which the map without ents takes under 1024); returns its
   size. It is open where the axis is positive and solid elsewhere.
   test_savegame.c builds its map here too. */
int t272_build_map(byte *buf, const char *ents, int axis);
extern int t272_contents;

int t272_contents; /* what the open part is full of, water say */

int
t272_build_map(byte *buf, const char *ents, int axis)
{
	dheader_t *h = (dheader_t *)buf;
	dplane_t plane;
	dnode_t node;
	texinfo_t tex;
	dleaf_t leafs[3]; /* the last one for the engine, which wants an empty one */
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

	plane.normal[axis] = 1;
	plane.type = axis;
	node.children[0] = -2;
	node.children[1] = -1;
	Q_strlcpy(tex.texture, "e1u1/floor1_1", sizeof(tex.texture));
	leafs[0].contents = CONTENTS_SOLID;
	leafs[0].cluster = -1;
	leafs[0].numleafbrushes = 1;
	leafs[1].cluster = 0;
	leafs[1].contents = t272_contents;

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

	LUMP(LUMP_ENTITIES, ents, (int)strlen(ents) + 1);
	LUMP(LUMP_PLANES, &plane, (int)sizeof(plane));
	LUMP(LUMP_NODES, &node, (int)sizeof(node));
	LUMP(LUMP_TEXINFO, &tex, (int)sizeof(tex));
	LUMP(LUMP_LEAFS, leafs, (int)sizeof(leafs[0]) * (t272_contents ? 3 : 2));
	LUMP(LUMP_LEAFBRUSHES, &leafbrush, (int)sizeof(leafbrush));
	LUMP(LUMP_MODELS, models, (int)sizeof(models));
	LUMP(LUMP_BRUSHES, &brush, (int)sizeof(brush));
	LUMP(LUMP_BRUSHSIDES, &side, (int)sizeof(side));
	LUMP(LUMP_AREAS, &area, (int)sizeof(area));

#undef LUMP

	return ofs;
}

/* The clients' message buffers, as a connection sets them up, so that the
   game can print to its players. For test_savegame.c, which cannot include
   server.h beside the game's local.h. */
void t272_client_buffer(void);

void
t272_client_buffer(void)
{
	netadr_t adr = {0};
	int i;

	for (i = 0; i < maxclients->value; i++)
	{
		client_t *cl = &svs.clients[i];

		Netchan_Setup(NS_SERVER, &cl->netchan, adr, 0);
		SZ_Init(&cl->datagram, cl->datagram_buf, sizeof(cl->datagram_buf));
		cl->datagram.allowoverflow = true;
	}
}

/* That map at data/baseq2/<rel>. */
static void
t272_write_map(const char *rel)
{
	static byte buf[4096];
	char path[MAX_OSPATH];
	int len = t272_build_map(buf, T272_ENTS, 0);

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
	int len = t272_build_map(buf + 12, T272_ENTS, 0);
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
   t272dir/m`; leaving it, its state is not saved, for there is no
   directory save/current/t272dir, and the console says so. Mutant:
   SV_GameMap_f refusing any name with a '/' (an over-broad refusal; the
   map never comes up). */
TEST(sv_gamemap_subdir_map_kept)
{
	char out[8192];

	t272_write_map("maps/t272dir/m.bsp");
	sd_run(t272_subdir_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "The state of level t272dir/m is not saved") != NULL);
	T_CHECK(strstr(out, "was not kept") == NULL);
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

/*
 * server.ssv (FIX273, FIX103, FIX287). `load <slot>` runs whole here:
 * SV_InitGame loads a game module, so dlopen of <gamedir>/game.dylib
 * answers with this binary, whose GetGameAPI is the fake game above.
 */

#ifdef __APPLE__
#define T273_LIB "game.dylib"
#else
#define T273_LIB "game.so"
#endif

/* the path dlopen answers with this binary, in a child only; that and
   the game are test_gamelib.c's too */
char t273_lib[MAX_OSPATH];

__attribute__((visibility("default"))) void *
dlopen(const char *path, int mode)
{
	static void *(*real)(const char *, int);

	if (!real)
	{
		*(void **)&real = dlsym(RTLD_NEXT, "dlopen");
	}

	return real((path && t273_lib[0] && !strcmp(path, t273_lib)) ? NULL : path, mode);
}

game_export_t *t273_ge;

__attribute__((visibility("default"))) void *GetGameAPI(const void *import);

static game_import_t t454_gi; /* what the engine gave the module */

void *
GetGameAPI(const void *import)
{
	t454_gi = *(const game_import_t *)import;
	return t273_ge;
}

/* InitGame of a mod: skill as the stock game has it, a latched cvar of
   its own, the same as an info cvar, and one that is not latched. */
static void
t273_init(void)
{
	printf("t273 init\n");
	Cvar_Get("skill", "1", CVAR_LATCH);
	Cvar_Get("t273late", "1", CVAR_LATCH);
	Cvar_Get("t273info", "def", CVAR_LATCH | CVAR_SERVERINFO);
	Cvar_Get("t273plain", "0", 0);
}

/* A latched cvar the game registers as late as in the map's spawn. */
static void
t273_spawn(const char *mapname, char *entities, const char *spawnpoint)
{
	Cvar_Get("t273spawn", "1", CVAR_LATCH);
	printf("t273 spawn %s at \"%s\"\n", mapname, spawnpoint);
}

/* A server on a level, with that game and a live player. */
static void
t273_server(void)
{
	static edict_t edicts[MAX_CLIENTS + 1];
	static gclient_t gc;

	t272_server();
	memset(edicts, 0, sizeof(edicts));
	memset(&gc, 0, sizeof(gc));
	gc.ps.stats[STAT_HEALTH] = 100;
	edicts[1].client = &gc;
	ge->edicts = edicts;
	ge->num_edicts = MAX_CLIENTS + 1;
	ge->max_edicts = MAX_CLIENTS + 1;
	ge->apiversion = GAME_API_VERSION;
	ge->Init = t273_init;
	ge->SpawnEntities = t273_spawn;
	t273_ge = ge;
	sd_path(t273_lib, sizeof(t273_lib), T273_LIB);
}

static void
t273_print(const char *name)
{
	printf("t273 %s \"%s\"\n", name, Cvar_VariableString(name));
}

/* `load <slot>`, then the end of the cinematic, if one came up. */
static void
t273_load_child(void *arg)
{
	t273_server();
	Cvar_Set("nextserver", ""); /* both exist since the first SV_Map */
	Cvar_Set("nextdemo", "");
	Cvar_Get("t273known", "old", CVAR_LATCH);
	Cvar_Get("t273secret", "mine", 0);
	t272_exec(va("load %s", (const char *)arg));
	printf("t273 state %d\n", (int)Com_ServerState());
	t273_print("nextserver");

	if (Com_ServerState() == ss_cinematic)
	{
		SV_Nextserver();

		if (YQ2_SETJMP(abortframe) == 0)
		{
			Cbuf_Execute();
		}

		t_rearm_abortframe();
	}

	/* a value left of a refused load would be taken here */
	Cvar_Get("t273known", "old", CVAR_LATCH);
	t273_print("t273mark");
	t273_print("t273known");
	t273_print("t273secret");
	t273_print("t273plain");
	t273_print("t273info");
	t273_print("t273late");
	printf("t273 end\n");
}

static void
t273_run(void (*fn)(void *), void *arg, char *out, size_t n)
{
	sd_write(T273_LIB, "x");
	sd_run(fn, arg, out, n);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T273_LIB)) == 0);
	T_CHECK(strstr(out, "t273 end") != NULL);
}

#define T273_HAS(TEXT) \
	do { if (!strstr(out, (TEXT))) { \
		t_fail(__FILE__, __LINE__, "no \"%s\" in:\n%s", (TEXT), out); } } while (0)

#define T273_LACKS(TEXT) \
	do { if (strstr(out, (TEXT))) { \
		t_fail(__FILE__, __LINE__, "\"%s\" in:\n%s", (TEXT), out); } } while (0)

/* A field of size bytes: text and NULs, or no NUL at all if text is NULL. */
static void
t273_field(FILE *f, const char *text, size_t size)
{
	char field[256];

	memset(field, text ? 0 : 'a', sizeof(field));

	if (text)
	{
		Q_strlcpy(field, text, sizeof(field));
	}

	fwrite(field, 1, size, f);
}

/* save/<slot>/server.ssv as SV_WriteServerFile lays it out, with n
   fields (name, value, name, ...) after the map command, then cut bytes
   off its end. */
static void
t273_write_ssv(const char *slot, const char *mapcmd,
		const char *const *fields, int n, int cut)
{
	char path[MAX_OSPATH];
	FILE *f;
	int i;

	sd_write(va("save/%s/game.ssv", slot), "game\n");
	sd_path(path, sizeof(path), va("save/%s/server.ssv", slot));
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	t273_field(f, "t273", 32);
	t273_field(f, mapcmd, MAX_SAVE_TOKEN_CHARS);

	for (i = 0; i < n; i++)
	{
		t273_field(f, fields[i], (i & 1) ? 128 : LATCH_CVAR_SAVELENGTH);
	}

	fflush(f);
	T_EQ_INT(ftruncate(fileno(f), ftell(f) - cut), 0);
	fclose(f);
}

static const char *const t273_chains[] = {
	"t273a.cin+t273b.pcx\";set t273mark 1;\"",
	"t273a.cin+t273b.pcx\nset t273mark 1\n",
};

/* A server.ssv the engine never writes: a map command, a cvar's name or
   its value with no NUL in its bytes, a file cut inside a field, and
   (FIX434) a cvar with no name, no map command, or one that SV_Map
   refuses. The menus show it as damaged. The load is refused with a
   message, the running game stays up, no cvar is set (t273known, a good
   record, comes first) and save/current is not replaced. Red before
   under ASAN: the map command overruns svs.mapcmd, and Cvar_ForceSet
   reads past the name and the value; the rows of FIX434 end the running
   game. Mutants: a check of SV_ReadServerFile removed (but for the two
   that another one covers) or a rule of SV_LevelNameRefusal; the values
   kept before the file is checked. */
TEST(sv_load_damaged_server_file_refused)
{
	static const char *const recs[] = {"t273known", "new", "t273late", NULL};
	static const char *const noname[] = {"t273known", "new", NULL, "7"};
	static const char *const good[] = {"t273known", "new", "t273late", "7"};
	static const char *const zeros[] = {"t273known", "new", "", ""};
	const struct
	{
		const char *mapcmd;
		const char *const *fields;
		int n, cut;
	} cases[] = {
		{NULL, good, 4, 0},
		{"t273a.pcx", recs, 4, 0},
		{"t273a.pcx", noname, 4, 0},
		{"t273a.pcx", good, 4, 1},
		{"t273a.pcx", good, 3, 1},
		{"t273a.pcx", good, 3, 0},
		{"t273a.pcx", good, 0, 1},
		{"t273a.pcx", zeros, 4, 0},
		{"", good, 4, 0},
		{"*", good, 4, 0},
		{"$spot", good, 4, 0},
		{"+t273a.pcx", good, 4, 0},
		{"../t273", good, 4, 0},
		{t273_chains[0], good, 4, 0},
		{t273_chains[1], good, 4, 0},
		{"t434-a-name-of-64-characters-is-one-more-than-a-level-can-ha.pcx", good, 4, 0},
	};
	char out[16384], slot[] = "t273bad", comment[SAVE_COMMENT_CHARS];
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		sd_write("save/current/t273mine.sav", "level\n");
		t273_write_ssv(slot, cases[i].mapcmd, cases[i].fields, cases[i].n,
			cases[i].cut);
		T_EQ_INT(SV_SaveSlotState(slot, comment), SAVE_DAMAGED);
		t273_run(t273_load_child, slot, out, sizeof(out));
		T273_HAS("server.ssv is damaged");
		T273_HAS(va("t273 state %d\n", (int)ss_game));
		T273_HAS("t273 t273known \"old\"");
		T273_LACKS("t273 init");
		T_EQ_INT(sd_kind("save/current/t273mine.sav"), 'f');
	}
}

/* SV_Map itself, on a running server. */
static void
t273_map_child(void *arg)
{
	t273_server();
	Cvar_Set("nextserver", "t273 kept");

	if (YQ2_SETJMP(abortframe) == 0)
	{
		SV_Map(false, arg, false, false);
	}

	t_rearm_abortframe();
	t273_print("nextserver");
	printf("t273 end\n");
}

/* A `+` chain whose rest has a quote or a line break, from a savegame
   and into SV_Map: refused, and no second command runs. Red before: the
   cinematic comes up, and at its end t273mark is 1. Mutants: the quote,
   then the line break, dropped from SV_LevelNameRefusal. */
TEST(sv_chain_queues_only_the_next_map)
{
	char out[16384], slot[] = "t273chain";
	int i;

	for (i = 0; i < 2; i++)
	{
		t273_write_ssv(slot, t273_chains[i], NULL, 0, 0);
		t273_run(t273_load_child, slot, out, sizeof(out));
		T273_HAS("server.ssv is damaged");
		T273_HAS("t273 t273mark \"\"");

		t273_run(t273_map_child, (void *)t273_chains[i], out, sizeof(out));
		T273_HAS("refused a level name with a quote or a line break");
		T273_HAS("t273 nextserver \"t273 kept\"");
	}
}

static void
t273_goes_on_child(void *arg)
{
	t273_server();
	t272_exec(va("gamemap \"%s\"", (const char *)arg));
	T_EQ_INT(Com_ServerState(), ss_cinematic);
	SV_Nextserver();

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_Execute();
	}

	t_rearm_abortframe();
	T_EQ_INT(Com_ServerState(), ss_pic);
	printf("t273 end\n");
}

/* At the end of the cinematic a valid chain goes on to its next map, at
   the spawnpoint it names, with the end-of-unit `*` on either part.
   Green before, by design. Mutant: SV_Map stores no next map. */
TEST(sv_chain_goes_on_to_the_next_map)
{
	char out[16384];

	t273_run(t273_goes_on_child, "*t273a.cin+t273b.pcx$spot", out, sizeof(out));
	T273_HAS("t273 spawn t273b.pcx at \"spot\"");
	t273_run(t273_goes_on_child, "t273a.cin+*t273b.pcx", out, sizeof(out));
	T273_HAS("t273 spawn t273b.pcx at \"\"");
}

/* What a crafted server.ssv names besides latched cvars: a registered
   cvar without CVAR_LATCH, one the game registers so later, `nextserver`
   and `nextdemo`, which hold text that runs as the player's, and a
   latched info cvar's value that no info string may hold. None is set,
   and the console names each; the good records around them are. Red
   before: all are set, and t273mark is 1 at the end of the cinematic.
   Mutants: Cvar_SavedApply takes every registered cvar; Cvar_Get takes
   the value without CVAR_LATCH; Cvar_SavedTake writes past Cvar_SetVar. */
TEST(sv_load_sets_only_latched_cvars)
{
	static const char *const recs[] = {
		"t273known", "new",
		"t273secret", "theirs",
		"t273plain", "16",
		"nextdemo", "set t273mark 1",
		"nextserver", "set t273mark 2",
		"t273info", "a;b",
		"t273late", "6",
		"t273late", "7",
	};
	char out[16384], slot[] = "t273set";

	t273_write_ssv(slot, "t273a.cin", recs, 16, 0);
	t273_run(t273_load_child, slot, out, sizeof(out));
	T273_HAS(va("t273 state %d\n", (int)ss_cinematic));
	T273_HAS("t273 t273known \"new\"");
	T273_HAS("t273 t273secret \"mine\"");
	T273_HAS("t273 t273plain \"0\"");
	T273_HAS("t273 nextserver \"\"");
	T273_HAS("t273 t273mark \"\"");
	T273_HAS("t273 t273info \"def\"");
	T273_HAS("t273 t273late \"7\"");
	T273_HAS("server.ssv: t273secret is not set: no latched cvar");
	T273_HAS("server.ssv: t273plain is not set: no latched cvar");
	T273_HAS("server.ssv: nextdemo is not set: no latched cvar");
	T273_HAS("server.ssv: nextserver is not set: no latched cvar");
	T273_LACKS("server.ssv: t273late");
}

/* `load` of a save with a value for t273client, which this game never
   registers; then arg; then its registration as a latched cvar, as a
   mod's ClientBegin makes it on a fresh engine. */
static void
t273_wait_child(void *arg)
{
	t273_server();

	if (!Cmd_Exists("disconnect"))
	{
		Cmd_AddCommand("disconnect", CL_Disconnect_f);
	}

	t272_exec("load t273wait");
	t272_exec(arg);
	Cvar_Get("t273client", "1", CVAR_LATCH);
	t273_print("t273client");
	printf("t273 end\n");
}

/* A value whose cvar is not registered when the load returns waits as
   long as the loaded game runs, over a level change and the refused load
   of a damaged save too, and no longer: the next game, however it comes
   up, does not get it. Red before: the next game has the 5. Mutants: the
   values dropped at the end of SV_Loadgame_f (first three rows), or before
   it checks the file (the next two); the drop removed from SV_Map ("map"),
   from SV_Loadgame_f ("load t273ok"), from SV_Shutdown (the last
   three). */
TEST(sv_load_value_waits_for_its_game_only)
{
	static const char *const recs[] = {"t273client", "5"};
	static const struct
	{
		const char *cmd, *value;
	} next[] = {
		{"gamemap t273c.pcx", "5"},
		{"load t273cut", "5"},
		{"load t273ref", "5"},  /* SV_Map would refuse it */
		{"map t273b.pcx", "1"},
		{"load t273ok", "1"},
		{"killserver", "1"},
		{"disconnect", "1"},
	};
	char out[16384];
	size_t i;

	t273_write_ssv("t273wait", "t273b.pcx", recs, 2, 0);
	t273_write_ssv("t273cut", "t273b.pcx", recs, 2, 1);
	t273_write_ssv("t273ok", "t273b.pcx", NULL, 0, 0);
	t273_write_ssv("t273ref", "../t273", recs, 2, 0);

	for (i = 0; i < sizeof(next) / sizeof(next[0]); i++)
	{
		t273_run(t273_wait_child, (void *)next[i].cmd, out, sizeof(out));
		T273_HAS("server.ssv: t273client is not set: no latched cvar has that name yet.");
		T273_HAS(va("t273 t273client \"%s\"", next[i].value));
	}
}

/* A game over, `game` changed while it ran, then arg: the new game starts
   with the other mod, whose autoexec.cfg runs then. */
static void
t453_child(void *arg)
{
	t273_server();
	t272_exec("set game t453mod");
	t272_exec("killserver");
	T_EQ_STR(Cvar_VariableString("game"), "");
	t272_exec(arg);
	T_EQ_STR(Cvar_VariableString("game"), "t453mod");
	T_EQ_STR(Cvar_VariableString("t453ran"), "t453ot.dm2");
	printf("t453 state %d name %s\n", (int)Com_ServerState(), sv.name);
	t273_print("nextserver");
	printf("t273 end\n");
}

/* The name that starts is the one SV_Map checked, though the mod's configs
   run commands before the game is up (FIX453). Red before under ASAN=1:
   demomap's name is the command's own argument, which the first command of
   the configs frees; map and gamemap pass a copy and are green before, by
   design. Mutant: the copy made after SV_InitGame, as before. */
TEST(sv_map_keeps_the_checked_name)
{
	static const struct
	{
		const char *cmd, *name, *next;
		int state;
	} cases[] = {
		{"demomap t453up.dm2", "t453up.dm2", "", ss_demo},
		{"demomap t453up.dm2+t273b.pcx", "t453up.dm2", "gamemap \"t273b.pcx\"", ss_demo},
		{"map t453up.pcx", "t453up.pcx", "", ss_pic},
		{"gamemap t453up.cin+t273b.pcx", "t453up.cin", "gamemap \"t273b.pcx\"", ss_cinematic},
	};
	static const char cfg[] = "set t453ran t453no.dm2\nset t453ran t453ot.dm2\n";
	char out[16384];
	size_t i;

	t_write_file("data/t453mod/autoexec.cfg", cfg, strlen(cfg));

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		t273_run(t453_child, (void *)cases[i].cmd, out, sizeof(out));
		T273_HAS(va("t453 state %d name %s\n", cases[i].state, cases[i].name));
		T273_HAS(va("t273 nextserver \"%s\"", cases[i].next));
	}
}

/* Takes a cvar out of the list: a fresh engine has not registered it. */
static void
t273_forget(const char *name)
{
	cvar_t **v;

	for (v = &cvar_vars; *v; v = &(*v)->next)
	{
		if (!strcmp((*v)->name, name))
		{
			*v = (*v)->next;
			return;
		}
	}
}

/* The engine's own `save`, then `load` of it. arg: "same" the session
   that saved; "fresh" a fresh engine, where SV_Init has registered skill
   without CVAR_LATCH and nothing the game registers exists; "config" one
   whose config.cfg set the mod's cvars before the game registers them;
   "coop" and "deathmatch" a dedicated server that has run such a game
   since. */
static void
t273_genuine_child(void *arg)
{
	const char *how = arg;
	char longval[127];

	memset(longval, 'v', sizeof(longval) - 1);
	longval[sizeof(longval) - 1] = '\0';

	t273_server();
	Cvar_ForceSet("singleplayer", "1");
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("coop", "0");
	t273_init();
	Cvar_Get("t273spawn", "1", CVAR_LATCH);
	Cvar_Get("t273client", "1", CVAR_LATCH);
	Cvar_ForceSet("skill", "3");
	Cvar_ForceSet("t273late", longval);
	Cvar_ForceSet("t273info", "");
	Cvar_ForceSet("t273spawn", "5");
	Cvar_ForceSet("t273client", "6");
	Q_strlcpy(svs.mapcmd, "*t273b.pcx$spot", sizeof(svs.mapcmd));
	sd_write("save/current/t273mine.sav", "level\n");
	t272_exec("save t273rt");

	Cvar_ForceSet("skill", "0");
	Cvar_ForceSet("t273late", "x");
	Cvar_ForceSet("t273info", "y");
	Cvar_ForceSet("t273spawn", "0");
	Cvar_ForceSet("t273client", "0");

	if (!strcmp(how, "fresh") || !strcmp(how, "config"))
	{
		Cvar_FullSet("skill", "1", 0);
		t273_forget("t273late");
		t273_forget("t273info");
		t273_forget("t273spawn");
		t273_forget("t273client");
	}

	if (!strcmp(how, "config"))
	{
		t272_exec("set t273late 9 a");
		t272_exec("set t273spawn 9");
	}

	if (!strcmp(how, "coop") || !strcmp(how, "deathmatch"))
	{
		Cvar_FullSet("dedicated", "1", CVAR_NOSET);
		Cvar_ForceSet(how, "1");
		SV_InitGame(false);
		T_CHECK(svs.gamemode != GAMEMODE_SP);
	}

	t272_exec("load t273rt");
	printf("t273 state %d mode %d\n", (int)Com_ServerState(), (int)svs.gamemode);
	T_CHECK(strcmp(svs.mapcmd, "*t273b.pcx$spot") == 0);
	T_CHECK(strcmp(Cvar_VariableString("t273late"), longval) == 0);
	T_CHECK(strcmp(sv.name, "t273b.pcx") == 0);
	/* the file does not say whose they were (FIX454) */
	T_CHECK(Cvar_ServerWrote("t273late"));
	T_CHECK(Cvar_ServerWrote("skill"));
	t273_print("skill");
	t273_print("t273info");
	t273_print("t273spawn");
	Cvar_Get("t273client", "1", CVAR_LATCH);  /* a mod's ClientBegin */
	t273_print("t273client");
	printf("t273 end\n");
}

/* Every latched value comes back, the game's own and the longest the
   writer writes included. Mutants: Cvar_Get does not take the value
   ("fresh", "config"); Cvar_SavedApply does not ("same"); the values
   dropped before SV_Map, or by SV_InitGame's SV_Shutdown (t273spawn), or
   after it (t273client); Cvar_SavedReport names a value twice;
   SV_ChooseGamemode takes CVAR_LATCH off singleplayer ("coop",
   "deathmatch": the load starts a deathmatch).
   Before the change the values came back too; only the line is new. */
TEST(sv_load_genuine_save_restores_latched)
{
	static const char *const how[] = {"same", "fresh", "config", "coop",
		"deathmatch"};
	char out[16384], *line;
	int i;

	for (i = 0; i < 5; i++)
	{
		t273_run(t273_genuine_child, (void *)how[i], out, sizeof(out));
		T273_HAS(va("t273 state %d mode %d\n", (int)ss_pic, (int)GAMEMODE_SP));
		T273_HAS("t273 skill \"3\"");
		T273_HAS("t273 t273info \"\"");
		T273_HAS("t273 t273spawn \"5\"");
		T273_HAS("t273 t273client \"6\"");

		/* a line for a value that waits, once, and for no other */
		line = strstr(out, "server.ssv: ");
		T_EQ_INT(line != NULL, (i == 1) || (i == 2));
		T_CHECK(!line || (!strncmp(line + 12, "t273client ", 11) &&
			!strstr(line + 12, "server.ssv: ")));
	}
}

/*
 * What the game module writes into a cvar (FIX454). The text of a level, a
 * file that a server may have sent, is in it: the stock game sets sv_gravity
 * from one.
 */
static const char *t454_name, *t454_value;
static qboolean t454_force;

static const cvar_t *
t454_var(const char *name)
{
	const cvar_t *v = cvar_vars;

	while (v && strcmp(v->name, name))
	{
		v = v->next;
	}

	return v;
}

static void
T_454Write_f(void)
{
	cvar_t *var = (t454_force ? t454_gi.cvar_forceset : t454_gi.cvar_set)(t454_name, t454_value);

	T_REQUIRE(var != NULL);
	T_EQ_STR(var->name, t454_name);
	T_CHECK(var == t454_var(t454_name));
}

static int t454_lines;

static void
T_454Line_f(void)
{
	t454_lines++;
}

static void
t454_line(void (*add)(const char *), const char *text)
{
	add(text);
	Cbuf_Execute();
}

static void
t454_module_child(void *arg)
{
	static const struct
	{
		const char *value;
		qboolean server;
	} rows[] = {
		{ "800", false }, { "-0.500000", false }, { "0", false }, { "", false },
		{ "t_text", true }, { "1 t_text x", true }, { "800 ", true }, { "8 00", true },
		{ "nan(t)", true }, { "inf", true }, { "-", true }, { "1.2.3", true },
	};
	int i, line;

	t273_server();
	SV_InitGameProgs();
	Cmd_AddCommand("t454", T_454Write_f);
	Cmd_AddCommand("t454line", T_454Line_f);
	Cvar_Get("sv_gravity", "800", 0);
	Cvar_Get("t454latch", "1", CVAR_LATCH);
	Cvar_Get("t454noset", "1", CVAR_NOSET);
	t454_line(Cbuf_AddText, "set rcon_password t_word\n");

	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])) * 2; i++)
	{
		t454_name = "sv_gravity";
		t454_value = rows[i / 2].value;
		t454_force = i & 1;

		for (line = 0; line < 3; line++)
		{
			t454_line(Cbuf_AddText, "set sv_gravity before\n");

			if (line == 0)
			{
				T_454Write_f();
			}
			else
			{
				t454_line(line == 1 ? Cbuf_AddText : Cbuf_AddServerText, "t454\n");
			}

			T_EQ_STR(Cvar_VariableString("sv_gravity"), t454_value);

			/* a number is of the line that runs, as before, and a text
			   of the game that runs here, except in a line of another
			   server's (FIX455) */
			if (Cvar_ServerWrote("sv_gravity") != ((line == 2) ? TEXT_SERVER :
					rows[i / 2].server ? TEXT_GAME : TEXT_PLAYER))
			{
				t_fail(__FILE__, __LINE__, "\"%s\", force %d, line %d: whose it is", t454_value, t454_force, line);
			}

			/* so no line with such a text holds the password */
			t454_lines = 0;
			t454_line(Cbuf_AddText, "t454line $rcon_password $sv_gravity\n");
			T_EQ_INT(t454_lines, !(rows[i / 2].server || line == 2));
		}
	}

	/* latched, the text waits, and cvar_forceset writes it at once */
	t454_name = "t454latch";
	t454_value = "t_text";

	for (i = 0; i < 2; i++)
	{
		Cvar_ForceSet("t454latch", "1");
		t454_line(Cbuf_AddText, "set t454latch 2\n");
		t454_force = i;
		t454_line(Cbuf_AddText, "t454\n");
		T_EQ_STR(Cvar_VariableString("t454latch"), i ? "t_text" : "1");
		Cvar_GetLatchedVars();
		T_EQ_STR(Cvar_VariableString("t454latch"), "t_text");
		T_CHECK(Cvar_ServerWrote("t454latch"));
		t454_line(Cbuf_AddText, "set t454latch 3\n");
		Cvar_GetLatchedVars();
		T_CHECK(!Cvar_ServerWrote("t454latch"));
	}

	/* a cvar that the text creates: its default is a server's as well */
	t454_name = "t454new";
	t454_line(Cbuf_AddText, "t454\n");
	T_CHECK(Cvar_ServerWrote("t454new"));
	t454_line(Cbuf_AddText, "set t454new 1\n");
	T_CHECK(!Cvar_ServerWrote("t454new"));
	t454_line(Cbuf_AddText, "reset t454new\n");
	T_EQ_STR(Cvar_VariableString("t454new"), "t_text");
	T_CHECK(Cvar_ServerWrote("t454new"));

	/* a refused text is nobody's, and the next write is not a server's */
	t454_name = "t454noset";
	t454_force = false;
	t454_line(Cbuf_AddText, "t454\nset t454next 1\n");
	T_EQ_STR(Cvar_VariableString("t454noset"), "1");
	T_CHECK(!Cvar_ServerWrote("t454noset"));
	T_CHECK(!Cvar_ServerWrote("t454next"));
	printf("t273 end\n");
}

/* Text that the module sets counts as a server's, whichever line runs, and a
   number as before. The import table is the engine's own. */
TEST(sv_module_text_counts_as_a_servers)
{
	char out[16384];

	t273_run(t454_module_child, NULL, out, sizeof(out));
}

/*
 * Whose text may touch the player's saved games and presets (FIX455). A text
 * comes in as the client reads it, in an svc_stufftext, and reaches a command
 * in each of the ways below. The files hold a text that no command writes.
 */
extern sizebuf_t cmd_text;     /* src/common/cmdparser.c */
void CL_CheckForResend(void);  /* src/client/cl_network.c */

static const char *const t455_files[] = {
	"save/current/server.ssv", "save/current/game.ssv",
	"save/current/t455old.sav", "save/current/t455old.sv2",
	"save/save0/server.ssv", "save/save0/game.ssv",
	"save/save0/t455old.sav", "save/save0/t455old.sv2",
	"save/save1/server.ssv", "save/save1/game.ssv",
	"save/save1/t455old.sav", "save/save1/t455old.sv2",
	"presets/rt-mine.cfg", "presets/rt-before-optimize.cfg",
};

#define T455_FILES ((int)(sizeof(t455_files) / sizeof(t455_files[0])))

/* The player's files as they were made. save1 can be loaded. */
static void
t455_make_files(void)
{
	int i;

	for (i = 0; i < T455_FILES; i++)
	{
		sd_write(t455_files[i], va("the player's %s\n", t455_files[i]));
	}

	t273_write_ssv("save1", "t455c.pcx", NULL, 0, 0);
	unlink(va("%s/save/current/t272ok.sv2", FS_Gamedir()));
	unlink(va("%s/save/current/t272ok.sav", FS_Gamedir()));
}

/* The first of the player's files that is not as it was made, or NULL. */
static const char *
t455_lost(void)
{
	char want[512], got[512], path[MAX_OSPATH];
	size_t n;
	FILE *f;
	int i;

	for (i = 0; i < T455_FILES; i++)
	{
		memset(want, 0, sizeof(want));
		memset(got, 0, sizeof(got));
		sd_path(path, sizeof(path), t455_files[i]);
		f = fopen(path, "rb");

		if (!f)
		{
			return t455_files[i];
		}

		n = fread(got, 1, sizeof(got) - 1, f);
		fclose(f);

		if (!strcmp(t455_files[i], "save/save1/server.ssv"))
		{
			/* the comment, the map command and no cvar */
			if ((n != 32 + MAX_SAVE_TOKEN_CHARS) || strcmp(got, "t273"))
			{
				return t455_files[i];
			}

			continue;
		}

		snprintf(want, sizeof(want), !strcmp(t455_files[i], "save/save1/game.ssv") ?
				"game\n" : "the player's %s\n", t455_files[i]);

		if (strcmp(got, want))
		{
			return t455_files[i];
		}
	}

	return NULL;
}

/* The command buffer, as a frame runs it: an ERR_DROP ends only the line. */
static void
t455_frame(void)
{
	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_Execute();
	}

	t_rearm_abortframe();
}

/* The server that the client is connected to sends text. */
static void
t455_sent(const char *text)
{
	static byte buf[2048];

	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteByte(&net_message, svc_stufftext);
	MSG_WriteString(&net_message, (char *)text);
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
}

static void
t455_player(const char *text)
{
	Cbuf_AddText(text);
	t455_frame();
}

/* bind, which is in cl_keyboard.c */
static void
T_455Bind_f(void)
{
	Key_SetBinding(Cmd_Argv(1)[0], Cmd_Argv(2));
}

static void
t455_key(int key)
{
	Key_AddBindingText(key, va("%s\n", keybindings[key]));
	t455_frame();
}

typedef enum
{
	T455_NONE,     /* connected to a server on another computer */
	T455_DEMO,     /* a demo plays here */
	T455_GAME      /* a game of the player's runs here */
} t455_here_t;

/* What runs here, and a client that is connected to it, or else to a server
   on another computer. */
static void
t455_state(t455_here_t here)
{
	static const int states[] = { ss_dead, ss_demo, ss_game };

	SV_Shutdown("", false);

	if (here != T455_NONE)
	{
		t273_server();
	}

	sv.state = states[here];
	Com_SetServerState(sv.state);
	stub_client_connect();
	cls.netchan.remote_address.type = (here == T455_NONE) ? NA_IP : NA_LOOPBACK;
	SZ_Clear(&cmd_text);
}

/* The ways in which text that a server sent reaches a command. In the first
   three the text runs where it comes in; the others the player uses, now or
   once a game of their own runs. */
enum
{
	T455_LINE, T455_FILE, T455_PLAYERS_ALIAS,
	T455_ALIAS, T455_KEY, T455_VSTR, T455_VALUE, T455_WAYS,
	/* and two that only the player has */
	T455_CONFIG = T455_WAYS, T455_MENU, T455_PLAYER_WAYS
};

static const char *const t455_ways[] = {
	"a line", "a file", "the player's alias", "an alias", "a key", "vstr", "$",
	"autoexec.cfg", "a menu"
};

static void
t455_give(int way, const char *cmd)
{
	char word[64];

	Q_strlcpy(word, cmd, sizeof(word));
	*strchr(word, ' ') = 0;

	switch (way)
	{
		case T455_LINE:
			t455_sent(va("%s\n", cmd));
			break;
		case T455_FILE:
			sd_write("t455.cfg", va("%s\n", cmd));
			t455_sent("exec t455.cfg\n");
			break;
		case T455_PLAYERS_ALIAS:
			t455_player(va("alias t455p \"%s\"\n", cmd));
			t455_sent("t455p\n");
			break;
		case T455_ALIAS:
			t455_sent(va("alias t455a \"%s\"\n", cmd));
			break;
		case T455_KEY:
			t455_sent(va("bind x \"%s\"\n", cmd));
			break;
		case T455_VSTR:
			t455_sent(va("set t455v \"\"\nset t455v \"%s\"\n", cmd));
			break;
		default:
			t455_sent(va("set t455w \"\"\nset t455w \"%s\"\n", cmd + strlen(word) + 1));
			break;
	}

	t455_frame();
}

static void
t455_use(int way, const char *cmd)
{
	char word[64];

	Q_strlcpy(word, cmd, sizeof(word));
	*strchr(word, ' ') = 0;

	switch (way)
	{
		case T455_ALIAS:
			t455_player("t455a\n");
			break;
		case T455_KEY:
			t455_key('x');
			break;
		case T455_VSTR:
			t455_player("vstr t455v\n");
			break;
		case T455_VALUE:
			t455_player(va("%s $t455w\n", word));
			break;
		default:
			break;
	}
}

/* What the game that came up does later: a cinematic ends, and the queue of
   the player's own goes on; the level ends, and the module says so. */
static void
t455_go_on(void)
{
	SV_Nextserver();
	t455_frame();

	if (Com_ServerState() == ss_game)
	{
		t454_gi.AddCommandString("gamemap \"t455c.pcx\"\n");
		t455_frame();
	}
}

/* Every open command that can write below save/ or presets/, by itself or by
   what it starts. The save directory's own name for a file of condump's has
   its .txt behind it, and record stays below demos/. */
static const char *const t455_cmds[] = {
	"map t272ok", "map t455c.pcx", "map *t272ok",
	"gamemap t272ok", "gamemap *t272ok", "gamemap t455c.pcx",
	"demomap t455a.cin", "demomap t272ok",
	"load save1", "load current", "save save1", "save t455new",
	"rt_preset save mine", "rt_preset save before-optimize",
	"condump save/save1/server.ssv", "condump presets/rt-mine.cfg",
	"record ../save/save1/server",
};

#define T455_CMDS ((int)(sizeof(t455_cmds) / sizeof(t455_cmds[0])))

static int t455_who;  /* whose line the last t455who was in, or -1 */

static void
T_455Who_f(void)
{
	t455_who = Cbuf_ExecutingServerText();
}

/* A key pressed while the line runs, whatever it is bound to. */
static void
T_455Press_f(void)
{
	Key_AddBindingText('x', "t455who\n");
}

/* What SV_InitGame does first in the client program, and not in this one. */
static void
T_455Drop_f(void)
{
	CL_Drop();
}

static void
t455_start(void)
{
	t273_server();
	stub_client_local();
	stub_client_cmds();
	RTPreset_Init();
	Cmd_AddCommand("bind", T_455Bind_f);
	Cmd_AddCommand("t455who", T_455Who_f);
	Cmd_AddCommand("t455drop", T_455Drop_f);
	Cmd_AddCommand("t455press", T_455Press_f);
	/* the client program: only it keeps an autosave */
	Cvar_FullSet("dedicated", "0", CVAR_NOSET);
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("coop", "0");
	Cvar_ForceSet("singleplayer", "1");
}

static void
t455_foreign_child(void *arg)
{
	/* where the text comes in, and where the player uses what it left */
	static const struct
	{
		t455_here_t in, used;
		const char *what;
	} when[] = {
		{ T455_NONE, T455_NONE, "of a server on another computer" },
		{ T455_DEMO, T455_DEMO, "of a demo" },
		{ T455_NONE, T455_GAME, "of a server on another computer, in the player's game," },
		{ T455_DEMO, T455_GAME, "of a demo, in the player's game," },
	};
	int w, c, way, before;
	const char *lost;

	t455_start();

	for (w = 0; w < (int)(sizeof(when) / sizeof(when[0])); w++)
	{
		for (c = 0; c < T455_CMDS; c++)
		{
			for (way = (when[w].used == when[w].in) ? 0 : T455_ALIAS; way < T455_WAYS; way++)
			{
				t455_make_files();
				t455_state(when[w].in);
				/* left over from a game of the player's */
				Cvar_Set("nextserver", "gamemap \"t455c.pcx\"");
				before = Com_ServerState();
				t455_give(way, t455_cmds[c]);

				if (when[w].used != when[w].in)
				{
					t455_state(when[w].used);
					before = Com_ServerState();
				}

				t455_use(way, t455_cmds[c]);

				if (Com_ServerState() != before)
				{
					t455_go_on();
				}

				if ((lost = t455_lost()) != NULL)
				{
					t_fail(__FILE__, __LINE__, "%s: \"%s\" by %s %s changed it",
						lost, t455_cmds[c], t455_ways[way], when[w].what);
				}
			}
		}
	}

	printf("t273 end\n");
}

/* Text of a server on another computer, or of a demo, changes none of the
   player's saved games and presets, by any open command and in any way that
   it reaches one, also when the player's own game runs by then. */
TEST(sv_foreign_text_keeps_saves_and_presets)
{
	const unsigned saved = t_child_timeout;
	static char out[1 << 20];

	t272_write_map("maps/t272ok.bsp");
	/* hundreds of cases in one child: ten seconds are short on a busy machine */
	t_child_timeout = 60;
	t273_run(t455_foreign_child, NULL, out, sizeof(out));
	t_child_timeout = saved;
}

/* The player's own text, in the same ways and in the two more. */
static void
t455_own(int way, const char *cmd)
{
	const char *arg = strchr(cmd, ' ') + 1;

	switch (way)
	{
		case T455_LINE:
			t455_player(va("%s\n", cmd));
			break;
		case T455_FILE:
			sd_write("t455.cfg", va("%s\n", cmd));
			t455_player("exec t455.cfg\n");
			break;
		case T455_KEY:
			t455_player(va("bind x \"%s\"\n", cmd));
			break;
		case T455_CONFIG:
			/* what runs the player's files at the start, and again when
			   the game directory changes. This is the second: at the
			   start they run before SV_Init and CL_Init register these
			   commands. */
			sd_write("autoexec.cfg", va("%s\n", cmd));

			if (YQ2_SETJMP(abortframe) == 0)
			{
				Qcommon_ExecConfigs(false);
			}

			t_rearm_abortframe();
			T_CHECK(unlink(va("%s/autoexec.cfg", FS_Gamedir())) == 0);
			break;
		case T455_MENU:
			/* the call of the menus that load, save, start a server and
			   save a preset (LoadGameCallback, SaveGameCallback,
			   StartServerActionFunc, TuneCommand). It comes from a key,
			   outside every line, between what a server sends. */
			t455_sent("set t455q 1\n");
			t455_frame();
			Cbuf_AddText(va("%s\n", cmd));
			t455_sent("set t455q 2\n");
			t455_frame();
			break;
		default:
			t455_player(va("alias t455a \"%s\"\nset t455v \"\"\nset t455v \"%s\"\nset t455w \"\"\nset t455w \"%s\"\n",
				cmd, cmd, arg));

			if (way == T455_PLAYERS_ALIAS)
			{
				t455_player("t455a\n");
			}

			break;
	}

	t455_use(way, cmd);
}

typedef struct
{
	const char *cvar;       /* the mode's, as the menus and the player set it */
	int gamemode, clients;  /* what a game started so has */
} t455_mode_t;

static void
t455_set_mode(const char *cvar)
{
	static const char *const cvars[] = { "singleplayer", "coop", "deathmatch" };
	int i;

	for (i = 0; i < 3; i++)
	{
		Cvar_ForceSet(cvars[i], strcmp(cvars[i], cvar) ? "0" : "1");
	}
}

/* The player hosts a game of that mode on t272ok, or is connected to a
   server on another computer. */
static void
t455_host(const t455_mode_t *mode, t455_here_t here)
{
	t455_state(here);
	t455_set_mode(mode->cvar);

	if (here == T455_GAME)
	{
		t455_player("map t272ok\n");
		T_EQ_INT(Com_ServerState(), ss_game);
		T_EQ_INT(svs.gamemode, mode->gamemode);
	}

	t455_make_files();
}

/* The text of the game that runs here, and the player's own: each command
   does what it did. */
static void
t455_own_child(void *arg)
{
	static const struct
	{
		const char *cmd, *file; /* the file that is new after it */
		int state;              /* or -1: what it was */
	} rows[] = {
		{ "map t272ok", "save/save0/server.ssv", ss_game },
		{ "map t455a.cin", "save/save0/server.ssv", ss_cinematic },
		{ "gamemap t272ok", "save/save0/server.ssv", ss_game },
		{ "gamemap *t455c.pcx", "save/save0/server.ssv", ss_pic },
		{ "load save1", "save/current/server.ssv", ss_pic },
		{ "save save1", "save/save1/server.ssv", ss_game },
		{ "rt_preset save mine", "presets/rt-mine.cfg", -1 },
	};
	const t455_mode_t *mode = arg;
	int i, way, who, before;
	const char *lost;
	FILE *f;
	char path[MAX_OSPATH], text[64];

	t455_start();

	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		const qboolean save = !strcmp(rows[i].cmd, "save save1");

		/* the text of the game, then the player's. A preset is saved
		   from the player's only. */
		for (who = (rows[i].state < 0); who < 2; who++)
		{
			for (way = 0; way < (who ? T455_PLAYER_WAYS : T455_WAYS); way++)
			{
				/* a menu and a config file start a game from anywhere,
				   and save needs one */
				t455_host(mode, (way >= T455_WAYS && !save) ? T455_NONE : T455_GAME);
				before = Com_ServerState();

				if (who == 0)
				{
					t455_give(way, rows[i].cmd);
					t455_use(way, rows[i].cmd);
				}
				else
				{
					t455_own(way, rows[i].cmd);
				}

				lost = t455_lost();
				T_EQ_INT(Com_ServerState(), (rows[i].state < 0) ? before : rows[i].state);

				if (Com_ServerState())
				{
					T_EQ_INT(svs.gamemode, mode->gamemode);
					T_EQ_INT(maxclients->value, mode->clients);
				}

				/* the game's own rule, not the registry's: see the line
				   that the parent looks for */
				if (save && (mode->gamemode == GAMEMODE_DM))
				{
					T_EQ_STR(lost ? lost : "", "");
					continue;
				}

				sd_path(path, sizeof(path), rows[i].file);
				memset(text, 0, sizeof(text));
				f = fopen(path, "rb");
				T_CHECK(f != NULL);

				if (f)
				{
					T_CHECK(fread(text, 1, sizeof(text) - 1, f) > 0);
					fclose(f);
				}

				if (!lost || !strncmp(text, "the player's", 12) ||
					(save && !strcmp(text, "t273")))
				{
					t_fail(__FILE__, __LINE__, "%s: \"%s\" by %s of %s did not write %s",
						mode->cvar, rows[i].cmd, t455_ways[way],
						who ? "the player's" : "the game's", rows[i].file);
				}

				if (!save)
				{
					continue;
				}

				/* that save, loaded in the same way over a game of another
				   mode, brings its own mode back */
				t455_set_mode((mode->gamemode == GAMEMODE_SP) ? "coop" : "singleplayer");

				if (who == 0)
				{
					t455_give(way, "load save1");
					t455_use(way, "load save1");
				}
				else
				{
					t455_own(way, "load save1");
				}

				T_EQ_INT(Com_ServerState(), ss_game);
				T_EQ_STR(sv.name, "t272ok");
				T_EQ_INT(svs.gamemode, mode->gamemode);
				T_EQ_INT(maxclients->value, mode->clients);
			}
		}
	}

	/* the module's own level change, as at the end of a level */
	t455_host(mode, T455_GAME);
	t454_gi.AddCommandString("gamemap \"t455c.pcx\"\n");
	t455_frame();
	T_EQ_INT(Com_ServerState(), ss_pic);
	T_EQ_INT(svs.gamemode, mode->gamemode);
	printf("t273 end\n");
}

/* A game that the player started works as before, single player, coop and
   deathmatch, and so does what its module asks for in a text to the client.
   In deathmatch no game is saved: that is SV_Savegame_f's rule, and it
   is what refuses there. */
TEST(sv_own_text_still_plays_and_saves)
{
	static const t455_mode_t modes[] = {
		{ "singleplayer", GAMEMODE_SP, 1 },
		{ "coop", GAMEMODE_COOP, 4 },
		{ "deathmatch", GAMEMODE_DM, 8 },
	};
	const unsigned saved = t_child_timeout;
	static char out[1 << 20];
	int i;

	t272_write_map("maps/t272ok.bsp");
	/* as above: each case starts a game, or two */
	t_child_timeout = 60;

	for (i = 0; i < 3; i++)
	{
		t273_run(t455_own_child, (void *)&modes[i], out, sizeof(out));
		T_CHECK(!strstr(out, "refused from the text of"));
		T_EQ_INT(strstr(out, "Can't savegame in a deathmatch") != NULL,
			modes[i].gamemode == GAMEMODE_DM);
	}

	t_child_timeout = saved;
}

/* What a server on another computer sends for a level change (SV_Map, then
   sv_user.c) and for a new connection. Each command is the client's own, and
   the row says what it does. */
static void
t455_joined_child(void *arg)
{
	static const struct
	{
		const char *text;
		int before, after;   /* the client's state */
		const char *answer;  /* what the client then sends */
	} rows[] = {
		{ "changing\n", ca_active, ca_connected, "" },
		{ "reconnect\n", ca_connected, ca_connected, "new" },
		{ "reconnect\n", ca_active, ca_connecting, "" },
		{ "cmd configstrings 7 0\n", ca_connected, ca_connected, "configstrings 7 0" },
		{ "precache 7\n", ca_connected, ca_connected, "begin 7\n" },
	};
	unsigned checksum;
	int i;

	t455_start();
	Cvar_Set("allow_download", "0"); /* no file is asked for first */

	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		const sizebuf_t *sent = &cls.netchan.message;

		t455_state(T455_NONE);
		cls.state = rows[i].before;
		Q_strlcpy(cls.servername, "192.0.2.1", sizeof(cls.servername));
		Q_strlcpy(cl.configstrings[CS_MODELS + 1], "maps/t272ok.bsp", sizeof(cl.configstrings[0]));
		CM_LoadMap(cl.configstrings[CS_MODELS + 1], true, &checksum);
		Com_sprintf(cl.configstrings[CS_MAPCHECKSUM], sizeof(cl.configstrings[0]), "%i", checksum);

		t455_sent(rows[i].text);
		t455_frame();

		if ((cls.state != rows[i].after) ||
			strcmp((sent->cursize > 1) ? (char *)sent->data + 1 : "", rows[i].answer) ||
			((sent->cursize > 1) && (sent->data[0] != clc_stringcmd)))
		{
			t_fail(__FILE__, __LINE__, "row %d, %s: state %d, want %d; sent \"%s\"", i, rows[i].text,
				cls.state, rows[i].after, (sent->cursize > 1) ? (char *)sent->data + 1 : "");
		}
	}

	printf("t273 end\n");
}

/* A client that joined a server follows it to the next level, and connects
   to it anew. */
TEST(sv_joined_client_follows_its_server)
{
	char out[16384];

	t272_write_map("maps/t272ok.bsp");
	t273_run(t455_joined_child, NULL, out, sizeof(out));
}

/* The state says whose text comes in, the game's ends with it, a value keeps the owner that may do
   less while one waits latched, and what the module writes into a cvar is
   its game's: a level change of a mod's that goes through one works. */
static void
t455_owner_child(void *arg)
{
	int i;

	t455_start();

	for (i = ss_dead; i <= ss_pic; i++)
	{
		Com_SetServerState(i);
		T_EQ_INT(SV_RunsGame(), (i != ss_dead) && (i != ss_demo));
	}

	t455_make_files();
	Cvar_Get("t455l", "1", CVAR_LATCH);
	t455_state(T455_NONE);
	t455_sent("set t455l 2\nset t455n 2\n");
	t455_frame();
	T_EQ_INT(Cvar_ServerWrote("t455l"), TEXT_SERVER);
	t455_state(T455_GAME);
	SV_InitGameProgs();
	t455_sent("set t455l 3\nset t455n 3\n");
	t455_frame();
	T_EQ_INT(Cvar_ServerWrote("t455l"), TEXT_BOTH); /* 2, and 3 waits */
	T_EQ_INT(Cvar_ServerWrote("t455n"), TEXT_GAME);

	/* a reset to a default that a server's line made does not know which
	   server's, and takes the one that may do less */
	t455_sent("set t455r 1\n");
	t455_frame();
	T_EQ_INT(Cvar_ServerWrote("t455r"), TEXT_GAME);
	t455_player("set t455r 2\nreset t455r\n");
	T_EQ_STR(Cvar_VariableString("t455r"), "1");
	T_EQ_INT(Cvar_ServerWrote("t455r"), TEXT_BOTH);

	/* it ends with the game, as any server's text does */
	t455_sent("set t455d 1\n");
	Cbuf_DropServerText();
	t455_frame();
	T_EQ_STR(Cvar_VariableString("t455d"), "");

	t454_gi.cvar_set("t455m", "");
	t454_gi.cvar_set("t455m", "gamemap \"*t455c.pcx\"");
	T_EQ_INT(Cvar_ServerWrote("t455m"), TEXT_GAME);
	t455_sent("vstr t455m\n");
	t455_frame();
	T_EQ_INT(Com_ServerState(), ss_pic);
	printf("t273 end\n");
}

TEST(sv_text_says_which_server_wrote_it)
{
	char out[16384];

	t273_run(t455_owner_child, NULL, out, sizeof(out));
}

/* A cvar that another server's line created has that server's text as its
   default. A reset in the text of the game that runs here puts it back, and
   it is that server's all the same, whoever had written the cvar in between
   and whatever the player then does with it. */
static void
t455_reset_child(void *arg)
{
	static const int between[] = { TEXT_SERVER, TEXT_PLAYER, TEXT_GAME };
	static const char text[] = "gamemap t455c.pcx; t455who";
	const char *lost;
	char name[16];
	int i;

	t455_start();

	for (i = 0; i < 6; i++)
	{
		Com_sprintf(name, sizeof(name), "t455o%d", i);
		t455_make_files();
		t455_state(T455_NONE);
		t455_sent(va("set %s \"%s\"\nset %s 2\n", name, text, name));
		t455_frame();
		t455_state(T455_GAME);

		if (between[i / 2] == TEXT_PLAYER)
		{
			t455_player(va("set %s 3\n", name));
		}
		else if (between[i / 2] == TEXT_GAME)
		{
			t455_sent(va("set %s 3\n", name));
			t455_frame();
		}

		T_EQ_INT(Cvar_ServerWrote(name), between[i / 2]);
		t455_sent((i & 1) ? "resetall\n" : va("reset %s\n", name));
		t455_frame();
		T_EQ_STR(Cvar_VariableString(name), text);
		T_EQ_INT(Cvar_ServerWrote(name), TEXT_SERVER);

		t455_who = -1;
		t455_player(va("vstr %s\n", name));
		T_EQ_INT(t455_who, TEXT_SERVER);
		T_EQ_INT(Com_ServerState(), ss_game);

		if ((lost = t455_lost()) != NULL)
		{
			t_fail(__FILE__, __LINE__, "row %d: %s is not the player's any more", i, lost);
		}

		/* the player's own value is the player's */
		t455_player(va("set %s 4\n", name));
		T_EQ_INT(Cvar_ServerWrote(name), TEXT_PLAYER);
	}

	printf("t273 end\n");
}

TEST(sv_games_reset_keeps_another_servers_text)
{
	static char out[1 << 16];

	t273_run(t455_reset_child, NULL, out, sizeof(out));
}

/* What the game here wrote, the player's line: the game's. With anything of
   another server's in it, before or behind, it is that server's, with words of
   the player's (TEXT_BOTH, FIX456). Two texts in the buffer are two lines, each
   with its own owner, with no line end between them too (FIX461). */
static void
t455_strictest_child(void *arg)
{
	static const struct
	{
		const char *line;
		int who;
	} rows[] = {
		{ "t455who $t455gn\n", TEXT_GAME },
		{ "t455who $t455gn $t455sn\n", TEXT_BOTH },
		{ "t455who $t455sn $t455gn\n", TEXT_BOTH },
	};
	static const char *const used[] = { "t455ga\n", "vstr t455gv\n", "gamemap $t455gn\n" };
	int i;

	t455_start();
	t455_state(T455_GAME);
	t455_sent("alias t455ga \"gamemap *t455c.pcx\"\nset t455gv \"gamemap *t455c.pcx\"\nset t455gn *t455c.pcx\n");
	t455_frame();

	/* another server's line does no more by what the game left */
	for (i = 0; i < 3; i++)
	{
		t455_state(T455_NONE);
		t455_sent(used[i]);
		t455_frame();
		T_EQ_INT(Com_ServerState(), ss_dead);
	}

	t455_sent("set t455sn 1\n");
	t455_frame();

	for (i = 0; i < 3; i++)
	{
		t455_who = -1;
		t455_player(rows[i].line);
		T_EQ_INT(t455_who, rows[i].who);
	}

	for (i = 0; i < 2; i++)
	{
		t455_who = -1;
		(i ? Cbuf_AddServerText : Cbuf_AddGameText)("t455who \"");
		(i ? Cbuf_AddGameText : Cbuf_AddServerText)("t455none\n");
		t455_frame();
		T_EQ_INT(t455_who, -1); /* the quote is open, the line is discarded */
		(i ? Cbuf_AddServerText : Cbuf_AddGameText)("t455who ");
		(i ? Cbuf_AddGameText : Cbuf_AddServerText)("t455none\n");
		t455_frame();
		T_EQ_INT(t455_who, i ? TEXT_SERVER : TEXT_GAME);
		(i ? Cbuf_AddServerText : Cbuf_AddGameText)("t455none ");
		(i ? Cbuf_AddGameText : Cbuf_AddServerText)("t455who\n");
		t455_frame();
		T_EQ_INT(t455_who, i ? TEXT_GAME : TEXT_SERVER);
	}

	printf("t455 refused\n");
	t455_player("map t272ok $t455gn $t455sn\n");

	/* and the player's line does what the game left */
	t455_state(T455_GAME);
	t455_player("t455ga\n");
	T_EQ_INT(Com_ServerState(), ss_pic);

	/* a key that the game bound, pressed in another server's line */
	t455_sent("bind x t455who\n");
	t455_frame();
	t455_key('x');
	T_EQ_INT(t455_who, TEXT_GAME);
	t455_state(T455_NONE);
	t455_sent("t455press\n");
	t455_frame();
	T_EQ_INT(t455_who, TEXT_LINE); /* not that server's own words (FIX456), nor a line that may start a level */
	t455_sent("set t455sw t455who\n");
	t455_frame();
	t455_player("bind x $t455sw\n"); /* of both: the player's line, the server's value as the text (FIX512) */
	t455_sent("t455press\n");
	t455_frame();
	T_EQ_INT(t455_who, TEXT_BOTH);

	/* the same body from the game here: the alias is the game's, and it
	   stays so when another server sends it again */
	t455_state(T455_NONE);
	t455_sent("alias t455sa t455who\n");
	t455_frame();
	t455_player("t455sa\n");
	T_EQ_INT(t455_who, TEXT_SERVER);
	t455_state(T455_GAME);
	t455_sent("alias t455sa t455who\n");
	t455_frame();
	t455_player("t455sa\n");
	T_EQ_INT(t455_who, TEXT_GAME);
	t455_state(T455_NONE);
	t455_sent("alias t455sa t455who\n");
	t455_frame();
	t455_player("t455sa\n");
	T_EQ_INT(t455_who, TEXT_GAME);
	printf("t273 end\n");
}

TEST(sv_line_belongs_to_the_strictest_owner_in_it)
{
	char out[16384];
	const char *refused;

	t273_run(t455_strictest_child, NULL, out, sizeof(out));

	/* the refusal names the cvar that it is for */
	refused = strstr(out, "t455 refused");
	T_REQUIRE(refused != NULL);
	T_CHECK(strstr(refused, "the value of t455sn counts as one.") != NULL);
	T_CHECK(strstr(refused, "the value of t455gn") == NULL);
}

/* A key that the client reads inside a line, as inside a server's precache
   (FIX457): it queues its binding, or a line as the console and the menus
   do. The line goes on after it, and t455_who says as whose. */
static const char *t455_typed; /* the line, or NULL for the binding */

static void
t455_pressed(int key)
{
	if (t455_typed)
	{
		Cbuf_AddText(va("%s\n", t455_typed));
	}
	else
	{
		Key_AddBindingText(key, va("%s\n", keybindings[key]));
	}
}

static void
T_455Load_f(void)
{
	stub_key_does = t455_pressed;
	IN_KeyEvent('x', true, false);
	stub_key_does = NULL;
	t455_who = Cbuf_ExecutingServerText();
}

static void
t455_key_child(void *arg)
{
	static const struct
	{
		int wrote;        /* who wrote the binding, or the alias */
		const char *text; /* how: with the command in it, or NULL for a line at the console */
		qboolean runs;
		const char *what;
	} rows[] = {
		{ TEXT_PLAYER, "bind x \"%s\"\n", true, "the player's key" },
		{ TEXT_PLAYER, NULL, true, "a line of the console or a menu" },
		{ TEXT_GAME, "bind x \"%s\"\n", true, "a key that the running game bound" },
		{ TEXT_GAME, "alias t455a \"%s\"\n", true, "the running game's alias" },
		{ TEXT_SERVER, "bind x \"%s\"\n", false, "a key that another server bound" },
		{ TEXT_SERVER, "alias t455a \"%s\"\n", false, "another server's alias" },
	};
	static const char *const lines[] = { "another server's", "a demo's", "the running game's" };
	int here, i;

	t455_start();
	Cmd_AddCommand("t455load", T_455Load_f);
	stub_pins_run = 0;

	for (here = T455_NONE; here <= T455_GAME; here++)
	{
		/* save needs a game that runs here, and map starts one */
		const char *cmd = (here == T455_GAME) ? "save save1" : "map t272ok";

		for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
		{
			/* the player's own key, for an alias, until someone binds it */
			t455_player("alias t455a t455none\nbind x t455a\n");
			t455_typed = rows[i].text ? NULL : cmd;

			if (rows[i].text && (rows[i].wrote == TEXT_PLAYER))
			{
				t455_player(va(rows[i].text, cmd));
			}
			else if (rows[i].text)
			{
				t455_state((rows[i].wrote == TEXT_GAME) ? T455_GAME : T455_NONE);
				t455_sent(va(rows[i].text, cmd));
				t455_frame();
			}

			t455_state(here);

			if (here == T455_GAME)
			{
				t455_player("map t272ok\n");
			}

			t455_make_files();
			t455_who = -1;
			t455_sent("t455load\n");
			t455_frame();
			T_EQ_INT(t455_who, (here == T455_GAME) ? TEXT_GAME : TEXT_SERVER);

			if ((t455_lost() != NULL) != rows[i].runs)
			{
				t_fail(__FILE__, __LINE__, "\"%s\" by %s, read during %s line, %s", cmd, rows[i].what,
					lines[here], rows[i].runs ? "did not run" : "ran");
			}
		}
	}

	printf("t273 end\n");
}

/* A key that is read while a server's line runs does what its own text may:
   the player's, and that of the game that runs here, start a level and save
   a game, and another server's does not. The line keeps its own owner. */
TEST(sv_key_during_a_servers_line_keeps_its_own_owner)
{
	static char out[1 << 16];

	t272_write_map("maps/t272ok.bsp");
	t273_run(t455_key_child, NULL, out, sizeof(out));
}

/* One message of the server that the client is connected to: text, the connect
   message, a frame, and text. */
static void
t455_message(char *first, const char *dir, const char *text)
{
	static byte buf[2048];

	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteByte(&net_message, svc_stufftext);
	MSG_WriteString(&net_message, first);
	MSG_WriteByte(&net_message, svc_serverdata);
	MSG_WriteLong(&net_message, PROTOCOL_VERSION);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteString(&net_message, dir);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteString(&net_message, "level");
	MSG_WriteByte(&net_message, svc_frame);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteLong(&net_message, -1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, svc_playerinfo);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteLong(&net_message, 0);
	MSG_WriteByte(&net_message, svc_packetentities);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteByte(&net_message, svc_stufftext);
	MSG_WriteString(&net_message, text);
	MSG_BeginReading(&net_message);
	t455_who = -1;

	if (YQ2_SETJMP(abortframe) == 0)
	{
		CL_ParseServerMessage();
	}

	t_rearm_abortframe();
	t455_frame();
}

/* The level that the player started is up, and no other. */
static void
t455_plays(int line, const char *level)
{
	if (strcmp(sv.name, level) || !SV_RunsGame())
	{
		t_fail(__FILE__, line, "level \"%s\", state %d, want %s", sv.name,
			Com_ServerState(), level);
	}
}

/* The player's own line runs while a message of a server on another computer
   is read, from the buffer or from a config file of the directory that the
   message names, and starts a game here. */
static void
t455_mid_server_child(void *arg)
{
	static const char start[] = "t455drop\nmap t272ok\n";
	int i;

	t455_start();
	t_write_file("data/t455srv/autoexec.cfg", start, strlen(start));

	for (i = 0; i < 2; i++)
	{
		t455_state(T455_NONE);
		Q_strlcpy(cls.servername, "192.0.2.1", sizeof(cls.servername));

		if (i == 0)
		{
			Cbuf_AddText(start);
		}

		t455_message("", i ? "t455srv" : "", "t455who\ngamemap t455c.pcx\n");
		t455_plays(__LINE__, "t272ok");
		T_EQ_INT(t455_who, -1);

		/* CL_ReadPackets drops what still comes in, and the client
		   joins the game here */
		T_EQ_INT(cls.state, ca_disconnected);
		CL_CheckForResend();
		T_EQ_INT(cls.state, ca_connecting);
		T_EQ_STR(cls.servername, "localhost");
	}

	/* a game here, and a client that went back to that server: where the
	   message comes from says whose it is */
	t455_state(T455_NONE);
	Q_strlcpy(cls.servername, "192.0.2.1", sizeof(cls.servername));
	t455_player("t455drop\nmap t455c.pcx\nreconnect\n");
	T_EQ_INT(cls.state, ca_connecting);
	T_EQ_STR(cls.servername, "192.0.2.1");
	cls.state = ca_connected;
	t455_sent("t455who\ngamemap t272ok\n");
	t455_frame();
	T_EQ_INT(t455_who, TEXT_SERVER);
	t455_plays(__LINE__, "t455c.pcx");
	printf("t273 end\n");
}

TEST(sv_server_message_keeps_its_owner_when_a_game_starts)
{
	char out[16384];

	t272_write_map("maps/t272ok.bsp");
	t273_run(t455_mid_server_child, NULL, out, sizeof(out));
}

/* The same in a message of a demo. No connection ends there, but the message
   does (FIX486). The next one is the game's. A demo whose own text ends its
   server leaves nothing either: no text, and no game directory. */
static void
t455_mid_demo_child(void *arg)
{
	t455_start();
	t455_state(T455_DEMO);
	Cbuf_AddText("gamemap t272ok\n");
	t455_message("", "", "t455who\ngamemap t455c.pcx\n");
	T_EQ_INT(t455_who, -1);
	t455_plays(__LINE__, "t272ok");
	t455_sent("t455who\n");
	t455_frame();
	T_EQ_INT(t455_who, TEXT_GAME);

	t455_state(T455_DEMO);
	t455_message("killserver\n", "t455srv", "t455who\n");
	T_EQ_INT(Com_ServerState(), ss_dead);
	T_EQ_INT(t455_who, -1);
	T_EQ_STR(Cvar_VariableString("game"), "");
	printf("t273 end\n");
}

TEST(sv_demo_message_keeps_its_owner_when_a_game_starts)
{
	char out[16384];

	t272_write_map("maps/t272ok.bsp");
	t273_run(t455_mid_demo_child, NULL, out, sizeof(out));
}

/* A demo plays here, and the client went back to a server on another computer.
   The player's line starts a game while that server's message is read: the
   message is not the demo's, so it is read on (FIX486). */
static void
t486_remote_child(void *arg)
{
	t455_start();
	t455_state(T455_NONE);
	Q_strlcpy(cls.servername, "192.0.2.1", sizeof(cls.servername));
	t455_player("t455drop\ndemomap t455d.dm2\nreconnect\n");
	T_EQ_INT(Com_ServerState(), ss_demo);
	T_EQ_INT(cls.state, ca_connecting);
	T_EQ_STR(cls.servername, "192.0.2.1");
	cls.state = ca_connected;
	Cbuf_AddText("map t272ok\n");
	t455_message("", "", "t455who\n");
	t455_plays(__LINE__, "t272ok");
	T_EQ_INT(t455_who, TEXT_SERVER);
	printf("t273 end\n");
}

TEST(sv_remote_message_is_read_on_when_a_demo_here_ends)
{
	char out[16384];

	t272_write_map("maps/t272ok.bsp");
	t273_run(t486_remote_child, NULL, out, sizeof(out));
}

/* The player leaves a demo for a level: the client, which reads what comes
   next as the text of a game that runs here, gets no more of the demo. */
static void
t455_demo_left_child(void *arg)
{
	static const byte chunk[] = {
		13, 0, 0, 0, svc_stufftext, 't', '4', '5', '5', 's', 'e', 'n', 't', '0', '1', '\n', 0
	};
	static byte buf[MAX_MSGLEN];
	char path[MAX_OSPATH];
	netadr_t from;
	sizebuf_t msg;
	FILE *f;

	t455_start();
	t455_state(T455_DEMO);
	sd_write("demos/t455.dm2", "");
	sd_path(path, sizeof(path), "demos/t455.dm2");
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	T_EQ_INT(fwrite(chunk, 1, sizeof(chunk), f), sizeof(chunk));
	fclose(f);
	FS_FOpenFile("demos/t455.dm2", &sv.demofile, false);
	T_REQUIRE(sv.demofile != 0);
	memset(&from, 0, sizeof(from));
	from.type = NA_LOOPBACK;
	svs.clients[0].state = cs_connected;
	Netchan_Setup(NS_SERVER, &svs.clients[0].netchan, from, 0);

	t455_player("gamemap t272ok\n");
	T_EQ_INT(Com_ServerState(), ss_game);
	SZ_Init(&msg, buf, sizeof(buf));

	while (NET_GetPacket(NS_CLIENT, &from, &msg))
	{
		T_CHECK(memmem(msg.data, msg.cursize, "t455sent", 8) == NULL);
	}

	printf("t273 end\n");
}

TEST(sv_level_after_a_demo_sends_no_more_of_it)
{
	char out[16384];

	t272_write_map("maps/t272ok.bsp");
	t273_run(t455_demo_left_child, NULL, out, sizeof(out));
}

/*
 * A savegame does not change the game directory (FIX479): a load reads the
 * files of the one in use, so the name in the save has nothing to add to it.
 * Over one that a server named there is no load
 * (sv_load_on_a_server_reads_one_directory).
 */
typedef struct
{
	const char *own;     /* the player's game directory */
	const char *waits;   /* one that waits for the next game, or NULL */
	const char *saved;   /* the one in the save */
} t479_row_t;

/* The setting and the directory in use are both dir's. */
static void
t479_in_use(int line, const char *dir)
{
	const char *name = strrchr(FS_Gamedir(), '/') + 1;

	if (strcmp(Cvar_VariableString("game"), dir) ||
		strcmp(name, dir[0] ? dir : BASEDIRNAME))
	{
		t_fail(__FILE__, line, "game \"%s\", directory %s, want \"%s\"",
			Cvar_VariableString("game"), name, dir);
	}
}

static void
t479_child(void *arg)
{
	const t479_row_t *r = arg;
	const char *fields[4] = { "game", r->saved, "skill", "2" };

	t455_start();
	SV_Shutdown("", false);
	Com_SetServerState(ss_dead);
	t455_player(va("game \"%s\"\n", r->own));
	Q_strlcpy(userGivenGame, r->own, sizeof(userGivenGame));

	t479_in_use(__LINE__, r->own);
	t273_write_ssv("t479", "t273b.pcx", fields, 4, 0);

	if (r->waits)
	{
		Com_SetServerState(ss_game);
		Cvar_Set("game", r->waits);
		t479_in_use(__LINE__, r->own);
	}

	t272_exec("load t479");
	T_EQ_INT(Com_ServerState(), ss_pic);
	T_EQ_STR(Cvar_VariableString("skill"), "2");
	t479_in_use(__LINE__, r->own);

	/* the player's own is in use when it all ends */
	SV_Shutdown("", false);
	Com_SetServerState(ss_dead);
	CL_Disconnect();
	t455_frame();
	t479_in_use(__LINE__, r->own);
	printf("t273 end\n");
}

TEST(sv_load_keeps_the_game_directory)
{
	static const t479_row_t rows[] = {
		{ "t479own", NULL, "t479own" },
		{ "", NULL, "" },
		{ "t479own", NULL, "t479old" },
		{ "t479own", NULL, "" },
		{ "", NULL, "t479old" },
		{ "t479own", "t479late", "t479own" },
		{ "t479own", "t479late", "t479old" },
	};
	char out[16384];
	int i;

	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		t273_run(t479_child, (void *)&rows[i], out, sizeof(out));
	}
}

/*
 * A load while the client is connected (FIX482). server.ssv and the copy in
 * save/current come out of the directory in use. Then SV_InitGame ends the
 * connection, which brings the player's own directory back, and game.ssv is
 * read there.
 */
typedef struct
{
	const char *own;     /* the player's game directory, as they typed it */
	const char *server;  /* the one a server named, or NULL */
	const char *set;     /* one that the player's `set` put over it, or NULL */
	t455_here_t here;    /* T455_GAME: what the client is connected to runs here */
	qboolean apart;      /* no connection */
	int way;
	qboolean refused;
} t482_row_t;

static char t482_read[64];  /* the game.ssv that the module read */
static qboolean t482_ran;   /* a game ran here before the load */

static void
t482_init(void)
{
	/* SV_InitGame's own call in the client program, and not in this one */
	if (!t482_ran)
	{
		CL_Drop();
	}

	t273_init();
}

static void
t482_text(const char *path, char *text, size_t n)
{
	FILE *f = fopen(path, "rb");

	memset(text, 0, n);
	T_CHECK(f != NULL);

	if (f)
	{
		T_CHECK(fread(text, 1, n - 1, f) > 0);
		fclose(f);
	}
}

static void
t482_read_game(const char *filename)
{
	t482_text(filename, t482_read, sizeof(t482_read));
}

/* save1 of the directory in use, whose two halves name it, and another game in save/current */
static void
t482_make_saves(void)
{
	const char *fields[2] = { "game", Cvar_VariableString("game") };
	const char *dir = strrchr(FS_Gamedir(), '/') + 1;
	char level[64];

	snprintf(level, sizeof(level), "%s.pcx", dir);
	t273_write_ssv("save1", level, fields, 2, 0);
	sd_write("save/save1/game.ssv", dir);
	sd_write("save/current/server.ssv", "current");
	sd_write("save/current/game.ssv", "current");
	sd_write("save/current/t482.sav", "current");
}

static void
t482_kept(int line)
{
	static const char *const files[] = {
		"save/current/server.ssv", "save/current/game.ssv", "save/current/t482.sav"
	};
	char path[MAX_OSPATH], text[64];
	int i;

	for (i = 0; i < 3; i++)
	{
		sd_path(path, sizeof(path), files[i]);
		t482_text(path, text, sizeof(text));

		if (strcmp(text, "current"))
		{
			t_fail(__FILE__, line, "%s of %s is not as it was", files[i], FS_Gamedir());
		}
	}
}

/* The game that came up is dir's save, the whole of it. */
static void
t482_loaded(int line, const char *dir)
{
	const char *want = dir[0] ? dir : BASEDIRNAME;

	if (Com_ServerState() != ss_pic || strcmp(sv.name, va("%s.pcx", want)) || strcmp(t482_read, want))
	{
		t_fail(__FILE__, line, "state %d, server.ssv of \"%s\", game.ssv of \"%s\", want both of \"%s\"",
			(int)Com_ServerState(), sv.name, t482_read, want);
	}
}

static void
t482_child(void *arg)
{
	const t482_row_t *r = arg;
	const char *own = strcmp(r->own, BASEDIRNAME) ? r->own : "";
	const char *in_use = r->server ? r->server : r->set ? r->set : own;
	char lib[sizeof(t273_lib)];

	t455_start();
	Q_strlcpy(lib, t273_lib, sizeof(lib));
	SV_Shutdown("", false);
	Com_SetServerState(ss_dead);
	t455_player(va("game \"%s\"\n", in_use));
	t482_make_saves();
	t455_player(va("game \"%s\"\n", r->own));
	t482_make_saves();

	if (r->set)
	{
		t455_player(va("set game \"%s\"\n", r->set));
	}

	t455_state(r->here);
	Q_strlcpy(t273_lib, lib, sizeof(t273_lib)); /* in baseq2, whatever directory is in use */
	t273_ge->Init = t482_init;
	t273_ge->ReadGame = t482_read_game;

	if (r->apart)
	{
		CL_Disconnect();
		t455_player(va("set game \"%s\"\n", in_use));
	}

	if (r->server)
	{
		Cvar_SetByServer("game", r->server);
	}

	t479_in_use(__LINE__, in_use);
	t482_ran = svs.initialized;
	t455_own(r->way, "load save1");

	if (!r->refused)
	{
		t482_loaded(__LINE__, in_use);
		printf("t273 end\n");
		return;
	}

	/* the connection, the directory and the files are as they were */
	if (Com_ServerState() != ss_dead)
	{
		t482_loaded(__LINE__, in_use);
	}

	T_EQ_INT(Com_ServerState(), ss_dead);
	T_CHECK(stub_client_connected());
	t479_in_use(__LINE__, in_use);
	t482_kept(__LINE__);
	CL_Disconnect();
	t455_frame();
	t479_in_use(__LINE__, own);
	t482_kept(__LINE__);

	/* and now it is the player's own */
	t455_own(r->way, "load save1");
	t482_loaded(__LINE__, own);
	t479_in_use(__LINE__, own);
	printf("t273 end\n");
}

TEST(sv_load_on_a_server_reads_one_directory)
{
	static const t482_row_t rows[] = {
		/* own, server, set, here, apart, way, refused */
		{ "t482own", "t482srv", NULL, T455_NONE, false, T455_LINE, true },
		{ "", "t482srv", NULL, T455_NONE, false, T455_MENU, true },
		{ "t482own", "", NULL, T455_NONE, false, T455_KEY, true },
		/* `set` does not make it the directory that comes back */
		{ "t482own", NULL, "t482set", T455_NONE, false, T455_LINE, true },
		/* the end of the connection changes nothing, or there is none, or the load ends none */
		{ "t482own", NULL, NULL, T455_NONE, false, T455_LINE, false },
		{ "", NULL, NULL, T455_NONE, false, T455_MENU, false },
		{ BASEDIRNAME, NULL, NULL, T455_NONE, false, T455_LINE, false },
		{ "t482own", NULL, "t482set", T455_NONE, true, T455_LINE, false },
		{ "t482own", NULL, "t482set", T455_GAME, false, T455_MENU, false },
	};
	char out[16384];
	int i;

	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		t273_run(t482_child, (void *)&rows[i], out, sizeof(out));

		if ((strstr(out, "Not loaded: ") != NULL) != rows[i].refused)
		{
			t_fail(__FILE__, __LINE__, "row %d: %s", i, rows[i].refused ? "no refusal is said" : "a refusal");
		}
	}
}

/*
 * A game that the player starts where that changes the game directory: the
 * end of the connection to a server that had named it, or a `game` that waits
 * for the next game. The new game writes and reads save/current of the
 * directory it runs in, and finds nothing of an older game there (FIX482).
 */
typedef struct
{
	const char *own;
	const char *server;  /* the one a server named, or NULL */
	const char *waits;   /* the player's game runs, and this one waits, or NULL */
	const char *cmd;
	int way;
	int reads;           /* old levels that the game reads */
	qboolean kept;       /* the old game of the directory it runs in stays */
} t482_start_t;

static const char *const t482_old[] = {
	"save/current/server.ssv", "save/current/game.ssv", "save/current/t272ok.sav", "save/current/t272ok.sv2",
	"save/current/t482next.sav", "save/current/t482next.sv2"
};

/* its autosave, and a game that the player saved */
static const char *const t482_slots[] = {
	"save/save0/server.ssv", "save/save0/t272ok.sav", "save/save1/server.ssv", "save/save1/game.ssv"
};

/* a sum over the names and the bytes of every file of save/ in the directory in use */
static unsigned
t482_files(void)
{
	static const char *const slots[] = { "", "current", "save0", "save1" };
	unsigned sum = 0;
	size_t i;

	for (i = 0; i < ARRLEN(slots); i++)
	{
		char path[MAX_OSPATH];
		DIR *d = opendir(va("%s/save/%s", FS_Gamedir(), slots[i]));
		struct dirent *e;

		while (d && (e = readdir(d)) != NULL)
		{
			unsigned h = 2166136261u + (unsigned)i;
			const char *c;
			FILE *f;
			int b;

			if (e->d_name[0] == '.' || !strncmp(e->d_name, "save", 4) || !strcmp(e->d_name, "current"))
			{
				continue;
			}

			for (c = e->d_name; *c; c++)
			{
				h = (h ^ (byte)*c) * 16777619u;
			}

			snprintf(path, sizeof(path), "%s/save/%s/%s", FS_Gamedir(), slots[i], e->d_name);
			f = fopen(path, "rb");
			T_REQUIRE(f != NULL);

			while ((b = fgetc(f)) != EOF)
			{
				h = (h ^ (unsigned)b) * 16777619u;
			}

			fclose(f);
			sum += h;
		}

		if (d)
		{
			closedir(d);
		}
	}

	return sum;
}

/* an old game in save/current, of two levels that the engine can read */
static void
t482_make_old(void)
{
	static const byte zero[sizeof(sv.configstrings) + MAX_MAP_AREAPORTALS * sizeof(qboolean)];
	char path[MAX_OSPATH];
	size_t i;

	for (i = 0; i < ARRLEN(t482_old); i++)
	{
		sd_write(t482_old[i], "old");

		if (strstr(t482_old[i], ".sv2"))
		{
			FILE *f;

			sd_path(path, sizeof(path), t482_old[i]);
			f = fopen(path, "wb");
			T_REQUIRE(f != NULL);
			T_CHECK(fwrite(zero, 1, sizeof(zero), f) == sizeof(zero));
			fclose(f);
		}
	}

	for (i = 0; i < ARRLEN(t482_slots); i++)
	{
		sd_write(t482_slots[i], "slot");
	}
}

/* whether the files of the old game's levels are in slot of the directory */
static void
t482_old_levels(int line, const char *slot, qboolean there)
{
	size_t i;

	for (i = 2; i < ARRLEN(t482_old); i++)
	{
		const char *rel = va("save/%s/%s", slot, strrchr(t482_old[i], '/') + 1);

		if ((sd_kind(rel) == 'f') != there)
		{
			t_fail(__FILE__, line, "%s of %s is %s", rel, FS_Gamedir(), there ? "gone" : "there");
		}
	}
}

/* the game's own files are there, and of the old one's what r says */
static void
t482_new_game(const t482_start_t *r)
{
	t482_old_levels(__LINE__, "current", r->kept);

	if (strncmp(r->cmd, "demomap", 7))
	{
		T_EQ_INT(sd_kind("save/current/server.ssv"), 'f');
		T_EQ_INT(sd_kind("save/save0/server.ssv"), 'f');
		T_EQ_INT(sd_size("save/current/game.ssv"), 5); /* the new game's, not "old" */
	}

	if (!r->kept)
	{
		t482_old_levels(__LINE__, "save0", false);
	}
}

static void
t482_start_child(void *arg)
{
	const t482_start_t *r = arg;
	const char *in_use = r->server ? r->server : r->own;
	const char *runs = r->waits ? r->waits : (strcmp(r->own, "t482goes") ? r->own : "t482third");
	char lib[sizeof(t273_lib)];
	unsigned files;

	t455_start();
	Q_strlcpy(lib, t273_lib, sizeof(lib));
	SV_Shutdown("", false);
	Com_SetServerState(ss_dead);
	t455_player(va("game \"%s\"\n", in_use));
	t482_make_old();
	files = t482_files();
	t455_player(va("game \"%s\"\n", runs));

	if (!strcmp(runs, "t482file"))
	{
		sd_write("save", "a file");
	}
	else if (strcmp(runs, "t482new"))
	{
		t482_make_old();
	}

	t455_player(va("game \"%s\"\n", r->own));
	Q_strlcpy(userGivenGame, r->own, sizeof(userGivenGame));

	t455_state(r->waits ? T455_GAME : T455_NONE);
	Q_strlcpy(t273_lib, lib, sizeof(t273_lib));
	t273_ge->Init = t482_init;
	t273_ge->ReadLevel = t272_read_level;
	t272_reads = 0;
	Cvar_Set("sv_noreload", "0");

	if (r->server)
	{
		Cvar_SetByServer("game", r->server);
	}

	if (r->waits)
	{
		t455_player(va("game \"%s\"\n", r->waits));
	}

	t479_in_use(__LINE__, in_use);
	t482_ran = svs.initialized;
	t455_own(r->way, r->cmd);

	/* the game came up in its directory, and its autosave is there */
	T_EQ_INT(Com_ServerState(), strstr(r->cmd, ".pcx") ? ss_pic : (strstr(r->cmd, ".cin") ? ss_cinematic : ss_game));
	t479_in_use(__LINE__, runs);
	T_EQ_INT(t272_reads, r->reads);

	if (!strcmp(runs, "t482file"))
	{
		T_EQ_INT(sd_kind("save"), 'f');
	}
	else
	{
		t482_new_game(r);
	}

	if (r->server || r->waits)
	{
		/* the directory that was in use before is as it was */
		SV_Shutdown("", false);
		Com_SetServerState(ss_dead);
		t455_player(va("game \"%s\"\n", in_use));
		T_CHECK(t482_files() == files);
	}

	printf("t273 end\n");
}

TEST(sv_a_new_game_finds_no_old_level)
{
	static const t482_start_t rows[] = {
		/* own, server, waits, cmd, way, reads, kept */
		{ "t482mine", "t482theirs", NULL, "map t272ok", T455_LINE, 0, false },
		{ "", "t482theirs", NULL, "map t272ok", T455_MENU, 0, false },
		{ "t482mine", "", NULL, "map t272ok", T455_KEY, 0, false },
		{ "t482mine", "t482theirs", NULL, "gamemap *t272ok", T455_LINE, 0, false },
		{ "t482mine", "t482theirs", NULL, "gamemap t272ok", T455_LINE, 0, false },
		{ "t482mine", "t482theirs", NULL, "map t482.pcx", T455_LINE, 0, false },
		{ "t482mine", NULL, "t482late", "map t272ok", T455_LINE, 0, false },
		/* no game was ever played in the player's own */
		{ "t482new", "t482theirs", NULL, "map t272ok", T455_LINE, 0, false },
		/* and there none can be saved: `save` is a file */
		{ "t482file", "t482theirs", NULL, "map t272ok", T455_LINE, 0, false },
		/* its config files lead on to a third directory */
		{ "t482goes", "t482theirs", NULL, "gamemap t272ok", T455_LINE, 0, false },
		/* a film or a picture that is not there counts as a start: only the client reads its file */
		{ "t482mine", "t482theirs", NULL, "map t482wrong.cin", T455_LINE, 0, false },
		{ "t482mine", "t482theirs", NULL, "map t482wrong.pcx", T455_LINE, 0, false },
		{ "t482mine", "t482theirs", NULL, "map t482x.cin+t482there", T455_LINE, 0, false },
		/* a picture or a demo that loops is no game */
		{ "t482mine", "t482theirs", NULL, "demomap t482.pcx", T455_LINE, 0, true },
		/* the directory stays: as ever */
		{ "t482mine", NULL, NULL, "map t272ok", T455_LINE, 0, false },
		{ "t482mine", NULL, NULL, "gamemap *t272ok", T455_LINE, 0, false },
		{ "t482mine", NULL, NULL, "gamemap t272ok", T455_LINE, 1, true },
	};
	char out[16384];
	size_t i;

	t272_write_map("maps/t272ok.bsp");
	t_write_file("data/t482goes/autoexec.cfg", "game t482third\n", 15);
	t_write_file("data/baseq2/pics/t482.pcx", "", 0);

	for (i = 0; i < ARRLEN(rows); i++)
	{
		t273_run(t482_start_child, (void *)&rows[i], out, sizeof(out));
		T_CHECK((strstr(out, "Cannot make the save directory") != NULL) == !strcmp(rows[i].own, "t482file"));
	}
}

/*
 * A `map` or `gamemap` of a level or a demo that starts no game changes no
 * file, neither of the directory in use nor of the one that the start brings:
 * the level is looked for in the first, and is not in the second (FIX482).
 */
typedef struct
{
	const char *server;  /* the directory that a server named, or NULL */
	const char *demo;    /* the one that the demo that plays named, which waits, or NULL */
	const char *cmd;
	int way;
	const char *says;
} t482_none_t;

static void
t482_spawn(const char *mapname, char *entities, const char *spawnpoint)
{
	if (!strcmp(mapname, "t482bad"))
	{
		Com_Error(ERR_DROP, "t482: no such entity");
	}
}

static void
t482_none_child(void *arg)
{
	static const char *const dirs[] = { "t482theirs", "t482mine" };
	const t482_none_t *r = arg;
	char lib[sizeof(t273_lib)];
	unsigned files[2];
	int i;

	t455_start();
	Q_strlcpy(lib, t273_lib, sizeof(lib));
	SV_Shutdown("", false);
	Com_SetServerState(ss_dead);

	for (i = 0; i < 2; i++)
	{
		t455_player(va("game \"%s\"\n", dirs[i]));
		t482_make_old();
		files[i] = t482_files();
	}

	Q_strlcpy(userGivenGame, dirs[1], sizeof(userGivenGame));
	t455_state(r->demo ? T455_DEMO : T455_NONE);
	Q_strlcpy(t273_lib, lib, sizeof(t273_lib));
	t273_ge->Init = t482_init;
	t273_ge->SpawnEntities = t482_spawn;
	Cvar_Set("sv_noreload", "0");

	if (r->server || r->demo)
	{
		Cvar_SetByServer("game", r->server ? r->server : r->demo);
	}

	t479_in_use(__LINE__, r->server ? r->server : dirs[1]);
	t482_ran = svs.initialized;
	t455_own(r->way, r->cmd);
	T_EQ_INT(Com_ServerState(), ss_dead);

	/* the player's first: it ends a `game` that still waits */
	for (i = 1; i >= 0; i--)
	{
		SV_Shutdown("", false);
		t455_player(va("game \"%s\"\n", dirs[i]));
		t479_in_use(__LINE__, dirs[i]);

		if (t482_files() != files[i])
		{
			t_fail(__FILE__, __LINE__, "%s: the files of %s changed", r->cmd, dirs[i]);
		}
	}

	printf("t273 end\n");
}

TEST(sv_a_map_that_starts_no_game_changes_no_file)
{
	static const char cant[] = "Couldn't load maps/";
	static const t482_none_t rows[] = {
		/* server, demo, cmd, way, says; t482there is in the server's directory alone, t482here in the player's */
		{ "t482theirs", NULL, "map t482there", T455_LINE, cant },
		{ "t482theirs", NULL, "map t482there", T455_KEY, cant },
		{ "t482theirs", NULL, "gamemap t482there", T455_LINE, cant },
		{ "t482theirs", NULL, "gamemap *t482there$x", T455_LINE, cant },
		{ "t482theirs", NULL, "gamemap t482wrong", T455_LINE, cant },
		{ "t482theirs", NULL, "map t482here", T455_LINE, "Can't find maps/" },
		{ NULL, "t482theirs", "map t482here", T455_LINE, cant },
		{ NULL, "t482theirs", "gamemap *t482wrong", T455_LINE, cant },
		/* the game refuses the level, or the engine the name */
		{ "t482theirs", NULL, "map t482bad", T455_LINE, "t482: no such entity" },
		{ "t482theirs", NULL, "map ../t482.pcx", T455_LINE, "it has a .. component" },
		{ "t482theirs", NULL, "map t482wrong.dm2", T455_LINE, "Couldn't open demos/" },
		{ "t482theirs", NULL, "gamemap t482wrong.dm2", T455_LINE, "Couldn't open demos/" },
		/* the directory stays */
		{ NULL, NULL, "gamemap *t482wrong", T455_LINE, cant },
		{ NULL, NULL, "gamemap t482wrong", T455_LINE, cant },
		{ NULL, NULL, "map t482wrong.dm2", T455_LINE, "Couldn't open demos/" },
	};
	static byte map[4096];
	const int len = t272_build_map(map, T272_ENTS, 0);
	char out[16384];
	size_t i;

	t272_write_map("maps/t482bad.bsp");
	t_write_file("data/t482theirs/maps/t482there.bsp", map, len);
	t_write_file("data/t482mine/maps/t482here.bsp", map, len);

	for (i = 0; i < ARRLEN(rows); i++)
	{
		t273_run(t482_none_child, (void *)&rows[i], out, sizeof(out));

		if (!strstr(out, rows[i].says))
		{
			t_fail(__FILE__, __LINE__, "%s: no \"%s\"", rows[i].cmd, rows[i].says);
		}
	}
}

/*
 * A level that the player starts comes up at any moment of a demo (FIX486).
 * The client and the server of this program talk over the loopback here, in
 * the order of Qcommon_Frame and CL_Frame, while the stock demo loop plays.
 */
extern int cmd_wait;           /* src/common/cmdparser.c */
extern char defer_text_buf[];
extern cvar_t *cl_timeout;
extern cvar_t *zombietime;
void CL_ReadPackets(void);     /* src/client/cl_network.c */

#define T486_FRAMES 16  /* two demos of the loop, and the start of the next */
#define T486_DEMOMAP "{\n\"classname\" \"worldspawm\"\n}\n"  /* T272_ENTS but a letter */

/* When in a frame the player's line comes. The frame's first run of the
   buffer is before the server's part of it, and the second is the client's,
   behind the messages that it reads and the keys. */
typedef enum
{
	T486_FIRST,     /* the first run has it: what waited has waited enough */
	T486_WAITING,   /* it waits behind the first run, for the second */
	T486_KEY,       /* a key, the console or a menu, in the second run */
	T486_MOMENTS
} t486_when_t;

typedef struct
{
	const char *line;
	qboolean menu;  /* the menus' "new game" ends the connection first */
} t486_line_t;

static const t486_line_t t486_lines[] = {
	{ "map t272ok\n", false },
	{ "gamemap t272ok\n", false },
	{ "load save1\n", false },
	{ "newgame\n", false },
	{ "loading ; killserver ; wait ; newgame\n", true },
};

static qboolean
t486_connect(edict_t *ent, char *userinfo)
{
	return true;
}

static void
t486_userinfo(edict_t *ent, char *userinfo)
{
}

static void
t486_ent(edict_t *ent)
{
}

static void
t486_think(edict_t *ent, usercmd_t *cmd)
{
}

/* One message of a demo file, or its end marker. */
static void
t486_chunk(FILE *f, const sizebuf_t *msg)
{
	int n = LittleLong(msg ? msg->cursize : -1);

	T_EQ_INT(fwrite(&n, 1, 4, f), 4);

	if (msg)
	{
		T_EQ_INT(fwrite(msg->data, 1, msg->cursize, f), msg->cursize);
	}
}

/* A demo of a level that is not the player's: the connect message, as
   CL_Record_f writes it but for the first text, and two frames. */
static void
t486_write_demo(const char *rel)
{
	byte buf[MAX_MSGLEN];
	char path[MAX_OSPATH];
	sizebuf_t msg;
	FILE *f;
	int i;

	sd_write(rel, "");
	sd_path(path, sizeof(path), rel);
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	SZ_Init(&msg, buf, sizeof(buf));
	MSG_WriteByte(&msg, svc_stufftext); /* no recorded one starts so */
	MSG_WriteString(&msg, "t455who\n");
	MSG_WriteByte(&msg, svc_serverdata);
	MSG_WriteLong(&msg, PROTOCOL_VERSION);
	MSG_WriteLong(&msg, 0x10000 + 1);
	MSG_WriteByte(&msg, 1);
	MSG_WriteString(&msg, "");
	MSG_WriteShort(&msg, 0);
	MSG_WriteString(&msg, "a demo's level");
	MSG_WriteByte(&msg, svc_configstring);
	MSG_WriteShort(&msg, CS_MODELS + 1);
	MSG_WriteString(&msg, "maps/t486demo.bsp");
	MSG_WriteByte(&msg, svc_stufftext);
	MSG_WriteString(&msg, "precache\n");
	t486_chunk(f, &msg);

	for (i = 1; i < 3; i++)
	{
		SZ_Clear(&msg);
		MSG_WriteByte(&msg, svc_frame);
		MSG_WriteLong(&msg, i);
		MSG_WriteLong(&msg, -1);
		MSG_WriteByte(&msg, 0);
		MSG_WriteByte(&msg, 0);
		MSG_WriteByte(&msg, svc_playerinfo);
		MSG_WriteShort(&msg, 0);
		MSG_WriteLong(&msg, 0);
		MSG_WriteByte(&msg, svc_packetentities);
		MSG_WriteShort(&msg, 0);
		MSG_WriteByte(&msg, svc_stufftext);
		MSG_WriteString(&msg, "t455who\n");
		t486_chunk(f, &msg);
	}

	t486_chunk(f, NULL);
	fclose(f);
}

static const t486_line_t *t486_line; /* what the player has yet to give */

static void
t486_give(void)
{
	if (t486_line->menu && (cls.state != ca_disconnected))
	{
		CL_Disconnect(); /* StartGame, in menu.c */
	}

	Cbuf_AddText(t486_line->line);
	t486_line = NULL;
}

static const char *t486_asks; /* who has yet to ask for the end of a demo */
static void t486_requests(void);

/* One frame of the program, in which the player's line comes at that moment.
   If an error ends the frame first, the line comes in the next. */
static void
t486_frame(t486_when_t when)
{
	if (cmd_wait > 0)
	{
		cmd_wait = Sys_Milliseconds() - 17; /* a frame is a "wait" long */
	}

	if (YQ2_SETJMP(abortframe) == 0)
	{
		if (t486_line && (when == T486_FIRST))
		{
			t486_give();
		}

		Cbuf_Execute();

		if (t486_line && (when == T486_WAITING))
		{
			t486_give();
		}

		t486_requests(); /* the server's frame reads the clients first */
		SV_Frame(100000);
		/* the 3 s that a client waits before it asks again for a
		   connection are over in every frame */
		cls.realtime = Sys_Milliseconds();
		cls.connect_time = cls.realtime - 3000;

		CL_ReadPackets();

		if (t486_line && (when == T486_KEY))
		{
			t486_give();
		}

		Cbuf_Execute();

		/* CL_SendCmd, without the moves, and without the second that
		   a client with nothing to say waits */
		if (cls.state >= ca_connected)
		{
			if (cl.playernum == -1)
			{
				/* a cinematic, over at once: SCR_FinishCinematic */
				MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
				MSG_WriteString(&cls.netchan.message, va("nextserver %i\n", cl.servercount));
				cl.playernum = 0;
			}

			Netchan_Transmit(&cls.netchan, 0, NULL);
		}

		CL_CheckForResend();
	}
	else
	{
		CL_Drop(); /* Com_Error in the client program */
	}

	t_rearm_abortframe();
}

/* The program as it starts, and what plays there. */
static void
t486_start(const char *plays)
{
	netadr_t from;
	byte buf[MAX_MSGLEN];
	sizebuf_t msg;

	t486_line = NULL;
	SV_Shutdown("", false);
	stub_client_connect();
	cls.state = ca_disconnected;
	cl_timeout = Cvar_Get("t486timeout", "120", 0);
	zombietime = Cvar_Get("t486zombie", "0", 0); /* nor the 2 s of the server */
	Cvar_Set("allow_download", "0"); /* no file is asked for first */
	SZ_Init(&msg, buf, sizeof(buf));

	while (NET_GetPacket(NS_CLIENT, &from, &msg) || NET_GetPacket(NS_SERVER, &from, &msg))
	{
	}

	SZ_Clear(&cmd_text);
	defer_text_buf[0] = 0;
	cmd_wait = 0;
	Cvar_Set("nextserver", "");
	t273_write_ssv("save1", "t272ok", NULL, 0, 0);
	Cbuf_AddText(va("%s\n", plays));
}

/* The player's level, and the demo's: the same but for a letter. */
static void
t486_write_maps(void)
{
	static byte map[4096];
	int len = t272_build_map(map, T486_DEMOMAP, 0);

	t272_write_map("maps/t272ok.bsp");
	t272_write_map("maps/t486next.bsp");
	t_write_file("data/baseq2/maps/t486demo.bsp", map, len);
}

/* The program with a client and the demos, before t486_start. */
static void
t486_setup(void)
{
	t455_start();
	ge->ClientConnect = t486_connect;
	ge->ClientUserinfoChanged = t486_userinfo;
	ge->ClientBegin = t486_ent;
	ge->ClientCommand = t486_ent;
	ge->ClientDisconnect = t486_ent;
	ge->ClientThink = t486_think;
	t486_write_demo("demos/t486a.dm2");
	t486_write_demo("demos/t486b.dm2");
	Cbuf_AddText("alias d1 \"demomap t486a.dm2 ; set nextserver d2\"\n"
		"alias d2 \"demomap t486b.dm2 ; set nextserver d1\"\n"
		"alias newgame \"map *t455a.cin+t272ok\"\n");
	t455_frame();
}

/* The demo loop, a demo with no next one, whose end stops the server, a
   level, whose connect message can be interrupted as well, and a cinematic
   with a demo or a level behind it. */
static const char *const t486_plays[] = {
	"d1", "demomap t486a.dm2", "map t272ok",
	"demomap t455a.cin ; set nextserver d2", "map *t455a.cin+t486next"
};

#define T486_PLAYS ((int)(sizeof(t486_plays) / sizeof(t486_plays[0])))

/* The line comes at one moment of what plays. In the end the level is up,
   behind its cinematic for a new game, and the client is in it, and at no time
   was the demo's map or text its own. */
static void
t486_moment(const t486_line_t *l, const char *plays, int frame, t486_when_t when)
{
	const char *wrong = "";
	int i;

	t486_start(plays);

	for (i = 0; i < frame; i++)
	{
		t486_frame(when);
	}

	t486_line = l;

	for (i = 0; i < T486_FRAMES; i++)
	{
		t455_who = -1;
		t486_frame(when);

		if (t455_who == TEXT_GAME)
		{
			wrong = ", a demo's text is the game's";
		}

		if ((Com_ServerState() == ss_game) && !strcmp(CM_EntityString(), T486_DEMOMAP))
		{
			wrong = ", the collision map is the demo's";
		}
	}

	if ((Com_ServerState() != ss_game) || strcmp(sv.name, "t272ok") || *wrong ||
		(cl.servercount != svs.spawncount) || (svs.clients[0].state != cs_spawned))
	{
		t_fail(__FILE__, __LINE__, "%.7s in \"%s\", frame %d, moment %d: level \"%s\", state %d, client %d%s%s",
			l->line, plays, frame, when, sv.name, Com_ServerState(),
			cls.state, (cl.servercount != svs.spawncount) ? ", not joined" : "", wrong);
	}
}

static void
t486_level_child(void *arg)
{
	t486_when_t when;
	int i, frame;

	t486_setup();

	for (i = 0; i < T486_PLAYS; i++)
	{
		for (when = 0; when < T486_MOMENTS; when++)
		{
			for (frame = 0; frame < T486_FRAMES; frame++)
			{
				t486_moment(arg, t486_plays[i], frame, when);
			}
		}
	}

	printf("t273 end\n");
}

TEST(sv_level_comes_up_at_any_moment_of_a_demo)
{
	const unsigned saved = t_child_timeout;
	static char out[1 << 21];
	int i;

	t486_write_maps();

	/* each child plays 240 cases: ten seconds are short on a busy machine */
	t_child_timeout = 60;

	for (i = 0; i < (int)(sizeof(t486_lines) / sizeof(t486_lines[0])); i++)
	{
		t273_run(t486_level_child, (void *)&t486_lines[i], out, sizeof(out));
	}

	t_child_timeout = saved;
}

/* The player's lines fill the buffer, so that the line of the next server does
   not fit in front of them. It is lost, as it was behind them, and the level
   still comes up. */
static void
t486_full_child(void *arg)
{
	static char text[32768];
	const t486_line_t full = { text, false };
	int i, frame;

	memset(text, ' ', sizeof(text) - 1);
	memcpy(text, "gamemap t272ok\n", 15);
	t486_setup();

	for (i = 0; i < T486_PLAYS; i++)
	{
		for (frame = 0; frame < T486_FRAMES; frame++)
		{
			t486_moment(&full, t486_plays[i], frame, T486_WAITING);
		}
	}

	printf("t273 end\n");
}

TEST(sv_level_comes_up_from_a_full_buffer)
{
	static char out[1 << 21];

	t486_write_maps();
	t273_run(t486_full_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "No room in the command buffer, not run: ") != NULL);
}

/* What a demo does that nobody interrupts, frame by frame: which one plays,
   the client's state, "m" once the client has the demo's map, and "s" where a
   text of the demo's ran as such. */
static void
t486_alone_child(void *arg)
{
	static const char *const want[] = {
		"a2.. a3.. a3ms a4ms a4ms b4.. b4.. b3.. b3ms b4ms b4ms a4.. a4.. a3.. a3ms a4ms ",
		"a2.. a3.. a3ms a4ms a4ms -4m. -1m. -1m. -1m. -1m. -1m. -1m. -1m. -1m. -1m. -1m. ",
	};
	char got[T486_FRAMES * 5 + 1];
	int i, frame;

	t486_setup();

	for (i = 0; i < 2; i++)
	{
		t486_start(t486_plays[i]);

		for (frame = 0; frame < T486_FRAMES; frame++)
		{
			t455_who = -1;
			t486_frame(T486_FIRST);
			snprintf(got + frame * 5, 6, "%c%d%c%c ", sv.name[0] ? sv.name[4] : '-', cls.state,
				strcmp(CM_EntityString(), T486_DEMOMAP) ? '.' : 'm', (t455_who < 0) ? '.' : (t455_who == TEXT_SERVER) ? 's' : '!');
		}

		T_EQ_STR(got, want[i]);
	}

	printf("t273 end\n");
}

TEST(sv_demo_that_nobody_interrupts_plays_as_before)
{
	char out[16384];

	t486_write_maps();
	t273_run(t486_alone_child, NULL, out, sizeof(out));
}

/* The last message of a server, twice to each client, byte for byte, and what
   is in net_message then stays there. */
static void
t486_final_child(void *arg)
{
	static const struct
	{
		qboolean reconnect;
		const char *bytes;
		int len;
	} rows[] = {
		{ true, "\x0a\x02t486 bye\n\0\x08", 13 },
		{ false, "\x0a\x02t486 bye\n\0\x07", 13 },
	};
	byte buf[MAX_MSGLEN];
	netadr_t from;
	sizebuf_t msg;
	int i, n;

	t455_start();

	for (i = 0; i < 2; i++)
	{
		t486_start("");
		t273_server();
		svs.num_client_entities = UPDATE_BACKUP * 64; /* one client */
		memset(&from, 0, sizeof(from));
		from.type = NA_LOOPBACK;
		svs.clients[0].state = cs_connected;
		Netchan_Setup(NS_SERVER, &svs.clients[0].netchan, from, 0);
		SZ_Init(&net_message, net_message_buffer, MAX_MSGLEN);
		MSG_WriteString(&net_message, "under read");
		SV_FinalMessage("t486 bye\n", rows[i].reconnect);
		T_EQ_INT(net_message.cursize, 11);
		T_EQ_STR((char *)net_message.data, "under read");
		SZ_Init(&msg, buf, sizeof(buf));

		for (n = 0; NET_GetPacket(NS_CLIENT, &from, &msg); n++)
		{
			T_EQ_INT(msg.cursize, 8 + rows[i].len);
			T_CHECK(!memcmp(msg.data + 8, rows[i].bytes, rows[i].len));
		}

		T_EQ_INT(n, 2);
	}

	printf("t273 end\n");
}

TEST(sv_final_message_leaves_the_one_under_read)
{
	char out[16384];

	t273_run(t486_final_child, NULL, out, sizeof(out));
}

/*
 * The end of a cinematic, a picture or a demo counts once (FIX486). In a game of
 * several players each client may ask for it, and the count that the server
 * wants to see is one that a changed client can guess.
 */
#define T486_DEMOFRAMES 5 /* of the server: the last one reads the end marker */
#define T486_DEMOOPENS 1  /* the frame that opens the file, behind the requests, and reads its first message */

static int t486_progress, t486_games;

/* a new game has no progress, and its save holds what there is */
static void
t486_init(void)
{
	t273_init();
	t486_progress = 0;
	t486_games++;
}

static void
t486_write_game(const char *filename, qboolean autosave)
{
	FILE *f = fopen(filename, "wb");

	T_CHECK(f != NULL);

	if (f)
	{
		fprintf(f, "progress %d\n", t486_progress);
		fclose(f);
	}
}

/* The request of client i, 0 for the host's own, as the server reads it: not
   while a demo's file is open (SV_ReadPackets). A client that is not there yet
   comes for it, and leaves. */
static void
t486_ask(int i, int count)
{
	client_t *cl = &svs.clients[i];
	const int was = cl->state;
	byte buf[64];

	SZ_Init(&net_message, buf, sizeof(buf));
	MSG_WriteByte(&net_message, clc_stringcmd);
	MSG_WriteString(&net_message, va("nextserver %i\n", count));
	MSG_BeginReading(&net_message);
	cl->state = cs_connected;

	if (!(sv.demofile && (sv.state == ss_demo)))
	{
		SV_ExecuteClientMessage(cl);
	}

	cl->state = was;
	SZ_Init(&net_message, net_message_buffer, MAX_MSGLEN);
}

static void
t486_saved(int line, const char *rel)
{
	char path[MAX_OSPATH], got[64] = "";
	FILE *f;

	sd_path(path, sizeof(path), rel);
	f = fopen(path, "rb");

	if (f)
	{
		got[fread(got, 1, sizeof(got) - 1, f)] = '\0';
		fclose(f);
	}

	if (strcmp(got, "progress 7\n"))
	{
		t_fail(__FILE__, line, "%s has \"%s\"", rel, got);
	}
}

/* Those who ask at one stage, one behind the other, each with the count that
   is right if the one before counted. */
static void
t486_ask_all(const char *who)
{
	int count;

	for (count = svs.spawncount; *who; who++, count++)
	{
		t486_ask(*who - '0', count);
	}
}

static void
t486_requests(void)
{
	const char *who = t486_asks;

	if (who)
	{
		t486_asks = NULL;
		t486_ask_all(who);
	}
}

/* A coop game with progress goes on to what "next" names. The players of
   "asks" want the end of each cinematic and picture there before the buffer
   runs, and that of a demo in its server's frame "at". "end" is how the
   server saw a demo's file end. */
static void
t486_stage(const char *next, const char *asks, int at, int end)
{
	int i, demo = 0;

	t486_games = 0;
	SV_DemoEndReset();
	t486_start("map t272ok");

	for (i = 0; i < T486_FRAMES; i++)
	{
		t486_frame(T486_FIRST);
	}

	T_EQ_INT(svs.gamemode, GAMEMODE_COOP);
	T_EQ_INT(svs.clients[0].state, cs_spawned);
	T_EQ_INT(t486_games, 1);
	t486_progress = 7;
	Cbuf_AddText(va("%s\n", next));

	for (i = 0; i < T486_FRAMES; i++)
	{
		t486_frame(T486_FIRST);

		if ((Com_ServerState() == ss_cinematic) || (Com_ServerState() == ss_pic))
		{
			t486_ask_all(asks);
		}
		else if ((Com_ServerState() == ss_demo) && (demo++ == at))
		{
			t486_asks = asks;
		}
	}

	T_EQ_INT(SV_DemoEnd(), end);

	if (strcmp(sv.name, "t486next") || (Com_ServerState() != ss_game) ||
		(t486_games != 1) || (t486_progress != 7) ||
		(svs.clients[0].state != cs_spawned) || (cl.servercount != svs.spawncount))
	{
		t_fail(__FILE__, __LINE__, "%s, asked by \"%s\", frame %d: level \"%s\", state %d, game %d, progress %d",
			next, asks, at, sv.name, Com_ServerState(), t486_games, t486_progress);
	}

	t486_saved(__LINE__, "save/current/game.ssv");
	t486_saved(__LINE__, "save/save0/game.ssv");
}

static void
t486_once_child(void *arg)
{
	const byte end[4] = { 255, 255, 255, 255 };
	/* what the host's level goes on to */
	static const char *const next[] = {
		"gamemap *t455a.cin+t486next",
		"gamemap *t455c.pcx+t486next",
		"gamemap *t455a.cin+*t455a.cin+t486next", /* two ends */
	};
	/* who asks at each of them, one behind the other */
	static const char *const asks[] = { "0", "1", "11", "111", "01", "10" };
	int n, a, at;

	/* the sockets of a game for several players: here only, any port */
	Cvar_FullSet("ip", "127.0.0.1", CVAR_NOSET);
	Cvar_FullSet("port", "-1", CVAR_NOSET);

	t486_setup();
	t_write_file("data/baseq2/demos/t486end.dm2", end, sizeof(end));
	ge->Init = t486_init;
	ge->WriteGame = t486_write_game;
	t455_set_mode("coop");
	Cvar_ForceSet("maxclients", "2");

	for (a = 0; a < (int)(sizeof(asks) / sizeof(asks[0])); a++)
	{
		for (n = 0; n < (int)(sizeof(next) / sizeof(next[0])); n++)
		{
			t486_stage(next[n], asks[a], 0, DEMOEND_NONE);
		}

		/* a request in each frame of a demo: one that comes behind the opening of its file is not read, and the demo
		   plays to its end */
		for (at = 0; at < T486_DEMOFRAMES; at++)
		{
			t486_stage("gamemap t486a.dm2+t486next", asks[a], at, (at > T486_DEMOOPENS) ? DEMOEND_MARKER : DEMOEND_NONE);
		}

		/* and in both frames of one that holds its end marker alone: the frame that opens the file reads the request
		   first, and then the end */
		for (at = 0; at <= T486_DEMOOPENS; at++)
		{
			t486_stage("gamemap t486end.dm2+t486next", asks[a], at, (at == T486_DEMOOPENS) ? DEMOEND_MARKER : DEMOEND_NONE);
		}
	}

	printf("t273 end\n");
}

TEST(sv_cinematic_ends_once_for_all_players)
{
	static char out[1 << 21];

	t486_write_maps();
	t273_run(t486_once_child, NULL, out, sizeof(out));
}

/*
 * A cut or odd save never ends the engine (FIX434).
 */

/* a level name whose save/current/<name>.sv2 is longer than MAX_QPATH */
#define T434_LVL "t434lvl-as-long-as-a-level-name-can-be-xxxxxxxxxxxxxxx"

static void
t434_read_level(const char *filename)
{
	printf("t434 level %s \"%s\"\n", filename, sv.configstrings[CS_LIGHTS]);
}

/* the engine's own save of a level, whose .sav the fake game does not write */
static void
t434_save_child(void *arg)
{
	t273_server();
	Cvar_ForceSet("singleplayer", "1");
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("coop", "0");
	Q_strlcpy(sv.name, T434_LVL, sizeof(sv.name));
	Q_strlcpy(sv.configstrings[CS_LIGHTS], "t434cs", sizeof(sv.configstrings[0]));
	Q_strlcpy(svs.mapcmd, T434_LVL, sizeof(svs.mapcmd));
	sd_write("save/current/" T434_LVL ".sav", "level\n");
	t272_exec("save t434ok");
	printf("t273 end\n");
}

/* The open descriptors that are not sockets: a load opens each server socket
   that is not open yet, as when another process had the port. */
static int
t434_open_files(void)
{
	DIR *d = opendir("/dev/fd");
	struct dirent *e;
	struct stat st;
	int n = 0;

	T_CHECK(d != NULL);

	if (!d)
	{
		return -1;
	}

	while ((e = readdir(d)) != NULL)
	{
		if ((e->d_name[0] != '.') && (fstat(atoi(e->d_name), &st) == 0) &&
			!S_ISSOCK(st.st_mode))
		{
			n++;
		}
	}

	closedir(d);
	return n;
}

/* `load t434cut`, then a load of the whole save */
static void
t434_load_child(void *arg)
{
	int before;

	t273_server();
	t273_ge->ReadLevel = t434_read_level;
	NET_Config(true); /* its sockets stay open */
	before = t434_open_files();
	t272_exec("load t434cut");
	printf("t434 state %d\n", (int)Com_ServerState());
	T_EQ_INT(t434_open_files(), before);
	t272_exec("load t434ok");
	printf("t434 then %d\n", (int)Com_ServerState());
	printf("t273 end\n");
}

/* A level's .sv2 cut at the start, inside the configstrings, at their end,
   inside the portal states or one byte before the end, or not there beside
   its .sav: the load is refused with a line, no server runs, no file is
   left open and the whole save then loads. Uncut (the last row) it loads.
   Red before: the .sv2 of its 54-character level is not opened and a
   server runs; with a short name each cut ends the child with 1, "FS_Read:
   0 bytes read"; with the .sv2 missing, a server runs. Mutants: short
   portal states taken; whole ones refused; the file not closed; a missing
   one passed over. */
TEST(sv_load_cut_level_file_drops)
{
	const off_t strings = sizeof(sv.configstrings);
	char out[16384], ok[] = "t434ok", cut[] = "t434cut", path[MAX_OSPATH];
	char comment[SAVE_COMMENT_CHARS];
	struct stat st;
	size_t i;

	/* the save writes over a damaged one */
	t272_write_map("maps/" T434_LVL ".bsp");
	t273_write_ssv(ok, T434_LVL, NULL, 0, 1);
	T_EQ_INT(SV_SaveSlotState(ok, comment), SAVE_DAMAGED);
	t273_run(t434_save_child, NULL, out, sizeof(out));
	T_EQ_INT(SV_SaveSlotState(ok, comment), SAVE_GOOD);

	sd_path(path, sizeof(path), "save/t434ok/" T434_LVL ".sv2");
	T_REQUIRE((stat(path, &st) == 0) && (st.st_size > strings));
	sd_path(path, sizeof(path), "save/t434cut/" T434_LVL ".sv2");

	/* -1: the file is removed */
	const off_t sizes[] = {-1, 0, strings / 2, strings, strings + 1,
		st.st_size - 1, st.st_size};

	for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
	{
		const int whole = sizes[i] == st.st_size;

		T_CHECK(SV_CopySaveGame(ok, cut));
		T_EQ_INT((sizes[i] < 0) ? unlink(path) : truncate(path, sizes[i]), 0);
		t273_run(t434_load_child, NULL, out, sizeof(out));
		T_EQ_INT(strstr(out, "Can't load the level: ") == NULL, whole);
		T_EQ_INT(strstr(out, ".sv2 is missing") != NULL, sizes[i] < 0);
		T273_HAS(va("t434 state %d\n", whole ? (int)ss_game : (int)ss_dead));
		T273_HAS("t434 level " T434_LVL ".sav \"t434cs\"");
		T273_HAS(va("t434 then %d\n", (int)ss_game));
	}
}

/* what maxclients becomes in the game of a save that names it, and in any
   other game: a new one, or that of a save that does not name it */
static const struct
{
	const char *value;
	int coopsave, coop, dmsave, dm;
} t434_counts[] = {
	{"3.5", 3, 3, 3, 3},
	{"2.999", 2, 2, 2, 2},
	{"1.5", 1, 4, 1, 8},
	{"0.5", 4, 4, 8, 8},
	{"-1", 4, 4, 8, 8},
	{"-1.5", 4, 4, 8, 8},
	{"nan", 4, 4, 8, 8},
	{"inf", 4, 4, 256, 256},
	{"-inf", 4, 4, 8, 8},
	{"1e9", 4, 4, 256, 256},
	{"255.5", 4, 4, 255, 255},
	{"256.5", 4, 4, 256, 256},
	{"", 4, 4, 8, 8},
	{"word", 4, 4, 8, 8},
	{"1", 1, 4, 1, 8},
};

/* The server that is up: its clients are allocated, counted by its loops
   and shown to players as the same whole number, want. */
static void
t434_same(const char *value, int want)
{
	int i, loops = 0;

	for (i = 0; i < maxclients->value; i++)
	{
		loops++;
	}

	if ((loops != want) || (maxclients->value != want) ||
		(Z_BlockSize(svs.clients) != want * sizeof(client_t)) ||
		(svs.num_client_entities != want * UPDATE_BACKUP * 64) ||
		strcmp(Cvar_VariableString("maxclients"), va("%i", want)))
	{
		t_fail(__FILE__, __LINE__, "maxclients \"%s\": %d in the loops, %g clients allocated, \"%s\" shown, not %d",
			value, loops, (double)Z_BlockSize(svs.clients) / sizeof(client_t),
			Cvar_VariableString("maxclients"), want);
	}
}

/* arg: 'c' for coop or 'd' for a deathmatch, then where the value comes
   from: 's' a save (the slots the parent wrote), 'c' the console while a
   server runs, 'l' the command line, before SV_Init registers the cvar,
   'n' the console, for the load of a save that names no maxclients */
static void
t434_count_child(void *arg)
{
	const char *how = arg;
	const int dm = how[0] == 'd', save = how[1] == 's';
	int i;

	t273_server();
	Cvar_ForceSet("coop", dm ? "0" : "1");
	Cvar_ForceSet("deathmatch", dm ? "1" : "0");
	Cvar_ForceSet("singleplayer", "0");

	for (i = 0; i < (int)(sizeof(t434_counts) / sizeof(t434_counts[0])); i++)
	{
		if (save)
		{
			t272_exec(va("load t434n%d", i));
		}
		else
		{
			if (how[1] == 'l')
			{
				SV_Shutdown("", false);
				t273_forget("maxclients");
			}

			t272_exec(va("set maxclients \"%s\"", t434_counts[i].value));
			maxclients = Cvar_Get("maxclients", "1", CVAR_SERVERINFO | CVAR_LATCH);
			t272_exec((how[1] == 'n') ? "load t434nomax" : "map t434a.pcx");
		}

		t434_same(t434_counts[i].value, dm ?
			(save ? t434_counts[i].dmsave : t434_counts[i].dm) :
			(save ? t434_counts[i].coopsave : t434_counts[i].coop));
	}

	/* every whole number stays, up to the limit of the game */
	for (i = 2; (how[1] == 'c') && (i <= (dm ? MAX_CLIENTS : 4)); i++)
	{
		t272_exec(va("set maxclients %d", i));
		t272_exec("map t434a.pcx");
		t434_same("a whole number", i);
	}

	printf("t273 end\n");
}

/* Red before: 3.5 allocates 3.5 clients and the loops reach a fourth, and
   nan ends the engine. Mutants: the value not made whole; made whole after
   the limits are applied (1.5 becomes 1); rounded to the nearest (3.5 is 4);
   nan left as it is; what is below 1 made 1 (0.5 from a save); 1 taken
   from a save that does not name it, or raised in one that does. */
TEST(sv_maxclients_is_one_whole_number)
{
	static const char *const how[] = {"cs", "cc", "cl", "cn", "ds", "dc", "dl", "dn"};
	static char out[1 << 20];
	size_t i;

	for (i = 0; i < sizeof(t434_counts) / sizeof(t434_counts[0]); i++)
	{
		const char *const recs[] = {"maxclients", t434_counts[i].value};
		char slot[16];

		snprintf(slot, sizeof(slot), "t434n%d", (int)i);
		t273_write_ssv(slot, "t434a.pcx", recs, 2, 0);
	}

	t273_write_ssv("t434nomax", "t434a.pcx", NULL, 0, 0);

	for (i = 0; i < sizeof(how) / sizeof(how[0]); i++)
	{
		t273_run(t434_count_child, (void *)how[i], out, sizeof(out));
	}
}

/* a game that saves a byte for each client it has, as the stock game a
   client, and has to find as many again */
static void
t434_write_game(const char *filename, qboolean autosave)
{
	FILE *f = fopen(filename, "wb");

	T_CHECK(f != NULL);

	if (!f)
	{
		return;
	}

	fprintf(f, "%.*s", (int)maxclients->value, "cccc");
	fclose(f);
}

static void
t434_read_game(const char *filename)
{
	struct stat st;
	const int none = stat(filename, &st);

	T_CHECK(!none);

	if (none)
	{
		return;
	}

	printf("t434 read %d of %d\n", (int)maxclients->value, (int)st.st_size);
}

/* A coop game of arg players that the engine saves, loads, saves again and
   loads again. 1.5 is what an older engine left in the cvar of its game. */
static void
t434_coop_child(void *arg)
{
	int i, fd, type, sockets = 0;
	socklen_t len = sizeof(type);

	t273_server();
	t273_ge->WriteGame = t434_write_game;
	t273_ge->ReadGame = t434_read_game;
	Cvar_ForceSet("coop", "1");
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("singleplayer", "0");
	Cvar_ForceSet("maxclients", arg);
	t272_exec("map " T434_LVL);
	Cvar_ForceSet("maxclients", arg);

	for (i = 0; i < 2; i++)
	{
		t272_exec("save t434coop");
		Cvar_ForceSet("maxclients", "3");
		t272_exec("load t434coop");
		T_EQ_INT(Com_ServerState(), ss_game);
		T_EQ_INT(svs.gamemode, GAMEMODE_COOP);
		t434_same(arg, atoi(arg));
	}

	/* players can still join */
	for (fd = 3; fd < 64; fd++)
	{
		sockets += !getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &len) && (type == SOCK_DGRAM);
	}

	T_CHECK(sockets > 0);
	printf("t273 end\n");
}

/* The engine's own saves of coop games load with the clients they hold, one
   for the 1.5 of an older engine, and so do the saves of the loaded games.
   Red before: the game reads 4 clients where there is 1. Mutants: 1 raised
   to 4 for a save too; only a fraction kept at 1 (the second save); the
   network closed for one client. */
TEST(sv_load_coop_save_keeps_its_clients)
{
	static const char *const players[] = {"2", "3", "4", "1.5"};
	char out[16384], want[32], *line;
	size_t i;

	t272_write_map("maps/" T434_LVL ".bsp");

	for (i = 0; i < sizeof(players) / sizeof(players[0]); i++)
	{
		const int n = atoi(players[i]);

		snprintf(want, sizeof(want), "t434 read %d of %d\n", n, n);
		t273_run(t434_coop_child, (void *)players[i], out, sizeof(out));
		line = strstr(out, want);
		T_CHECK(line && strstr(line + 1, want));
	}
}

static void
t434_nocount_child(void *arg)
{
	t273_server();
	Cvar_Get("coop", "0", CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_ForceSet("coop", "0");
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("singleplayer", "1");
	Cvar_ForceSet("maxclients", "1");
	t272_exec("load t434nocnt");
	T_EQ_INT(svs.gamemode, GAMEMODE_COOP);
	t434_same("(not in the save)", 4);
	printf("t273 end\n");
}

/* A coop save that names no maxclients, or a value that the cvar refuses,
   has the 4 clients of a new game in a program that was in single player.
   Red before: it had the 1 of the program. Mutants: 1 taken from any save;
   from any save that names maxclients. */
TEST(sv_load_coop_save_without_maxclients)
{
	static const char *const recs[] = {"coop", "1", "singleplayer", "0", "maxclients", "4;"};
	char out[16384];
	int n;

	for (n = 4; n <= 6; n += 2)
	{
		t273_write_ssv("t434nocnt", "t434a.pcx", recs, n, 0);
		t273_run(t434_nocount_child, NULL, out, sizeof(out));
	}
}

/* The autosave that a listen server writes at each gamemap, in a deathmatch
   of one client: 1.5 is what an older engine left in the cvar of its game. */
static void
t434_dm_child(void *arg)
{
	int i;

	t273_server();
	t273_ge->WriteGame = t434_write_game;
	t273_ge->ReadGame = t434_read_game;
	Cvar_FullSet("dedicated", "0", CVAR_NOSET);
	Cvar_ForceSet("coop", "0");
	Cvar_ForceSet("deathmatch", "1");
	Cvar_ForceSet("singleplayer", "0");
	t272_exec("map t434a.pcx");
	Cvar_ForceSet("maxclients", "1.5");

	for (i = 0; i < 2; i++)
	{
		t272_exec("gamemap t434a.pcx");
		t272_exec("set maxclients 3");
		t272_exec("load save0");
		T_EQ_INT(svs.gamemode, GAMEMODE_DM);
		t434_same("1.5", 1);
	}

	t272_exec("map t434a.pcx");
	t434_same("a new game", 8);
	printf("t273 end\n");
}

/* That autosave loads with the one client it holds, and so does the autosave
   of the loaded game; the next new game has 8. Red before: the game reads 8
   clients where there is 1. Mutant: 1 raised to 8 for a save too. */
TEST(sv_load_deathmatch_autosave_keeps_its_client)
{
	static const char want[] = "t434 read 1 of 1\n";
	char out[16384], *line;

	t273_run(t434_dm_child, NULL, out, sizeof(out));
	line = strstr(out, want);
	T_CHECK(line && strstr(line + 1, want));
}

static void
t434_nested_child(void *arg)
{
	t273_server();
	Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
	Cvar_Set("game", "t434mod");
	t272_exec("load t434a");
	printf("t434 mapcmd %.20s\nt273 end\n", svs.mapcmd);
}

/* A `load` starts the level of the file it checked, whatever slot a command
   reads while the game starts. Red before: the refused file's map ran.
   Mutant: the map command read from serverfile once the game has started. */
TEST(sv_load_keeps_its_map_command)
{
	char out[16384], path[MAX_OSPATH];

	/* a refused slot, and a config that loads it when the game changes */
	FS_BuildGameSpecificSearchPath("t434mod");
	t273_write_ssv("t434b", "other.pcx", NULL, 0, 1);
	sd_write("autoexec.cfg", "load t434b\n");
	sd_path(path, sizeof(path), "autoexec.cfg");
	FS_BuildGameSpecificSearchPath("");
	t273_write_ssv("t434a", "wanted.pcx", NULL, 0, 0);
	t273_run(t434_nested_child, NULL, out, sizeof(out));
	T273_HAS("t434 mapcmd wanted.pcx");

	/* the mod's directory lasts for the whole run, and a later change to
	   t434mod would run this file */
	T_EQ_INT(unlink(path), 0);
}

/* What the menus ask of a slot: no server.ssv is empty; a file cut at the
   start, inside each field or one byte before the end, one with no NUL in
   its comment, and one byte of a next record are damaged, as `load` finds
   them; a whole one gives its comment as it is. Each form of map command
   that a game stores is good, and so are 1023 cvars, but not 1024. Nothing
   is printed and no value is kept. Mutants: a cut record taken; the
   comment's NUL not asked for; no limit; a space, a byte outside ASCII or
   63 characters refused in the map command. */
TEST(sv_save_slot_state)
{
	static const char *const recs[] = {"t434client", "5"};
	const int whole = SAVE_COMMENT_CHARS + MAX_SAVE_TOKEN_CHARS +
		LATCH_CVAR_SAVELENGTH + 128;
	const int cuts[] = {0, 1, 128, 129, 128 + LATCH_CVAR_SAVELENGTH - 1,
		whole - SAVE_COMMENT_CHARS, whole - SAVE_COMMENT_CHARS + 1, whole};
	static const char *const maps[] = {"base1", "*base1", "base2$base1",
		"eou1_.cin+*bunk1$start", "victory.pcx", "demo1.dm2", "my map",
		"gel\303\244nde", "dir/a..b",
		"t434-a-name-of-63-characters-is-the-longest-a-level-can-hav.pcx"};
	static const char *many[2 * 1024];
	char comment[SAVE_COMMENT_CHARS], path[MAX_OSPATH];
	size_t i;
	FILE *f;

	memset(comment, 'x', sizeof(comment));
	T_EQ_INT(SV_SaveSlotState("t434none", comment), SAVE_EMPTY);
	T_EQ_STR(comment, "<empty>");

	for (i = 0; i < sizeof(cuts) / sizeof(cuts[0]); i++)
	{
		t273_write_ssv("t434slot", "t434a.pcx", recs, 2, cuts[i]);
		memset(comment, 'x', sizeof(comment));
		T_EQ_INT(SV_SaveSlotState("t434slot", comment), i ? SAVE_DAMAGED : SAVE_GOOD);
		T_EQ_STR(comment, i ? "<damaged>" : "t273");
	}

	/* the longest comment, then the same bytes with no NUL after them */
	t273_write_ssv("t434slot", "t434a.pcx", recs, 2, 0);
	sd_path(path, sizeof(path), "save/t434slot/server.ssv");
	f = fopen(path, "r+b");
	T_REQUIRE(f != NULL);
	fputs("ENTERING 2345678901234567890123", f);
	fclose(f);
	T_EQ_INT(SV_SaveSlotState("t434slot", comment), SAVE_GOOD);
	T_EQ_STR(comment, "ENTERING 2345678901234567890123");
	f = fopen(path, "r+b");
	T_REQUIRE(f != NULL);
	fputs("ENTERING 23456789012345678901234", f);
	fclose(f);
	T_EQ_INT(SV_SaveSlotState("t434slot", comment), SAVE_DAMAGED);

	for (i = 0; i < sizeof(maps) / sizeof(maps[0]); i++)
	{
		t273_write_ssv("t434slot", maps[i], recs, 2, 0);
		T_EQ_INT(SV_SaveSlotState("t434slot", comment), SAVE_GOOD);
	}

	for (i = 0; i < 2 * 1024; i++)
	{
		many[i] = "x";
	}

	t273_write_ssv("t434slot", "t434a.pcx", many, 2 * 1023, 0);
	T_EQ_INT(SV_SaveSlotState("t434slot", comment), SAVE_GOOD);
	t273_write_ssv("t434slot", "t434a.pcx", many, 2 * 1024, 0);
	T_EQ_INT(SV_SaveSlotState("t434slot", comment), SAVE_DAMAGED);

	T_CHECK(strstr(t_console(), "damaged") == NULL);
	T_EQ_STR(Cvar_Get("t434client", "1", CVAR_LATCH)->string, "1");
}

/*
 * A game directory whose name waits for the next level (FIX507). The start of
 * a level takes it (Cvar_GetLatchedVars), and the config files run within
 * that. No line changes the directory there, so what counts is the text of
 * the load alone, and the time: files that name each other's directory and
 * start a level each end after seconds too.
 */
extern long long cbuf_test_usec; /* src/common/cmdparser.c */
extern qboolean no_paks;         /* test_config_kept.c */

static int t507_loads, t507_typed, t507_cap = 100;
static qboolean t507_no_clock; /* it stands still, however busy the computer is */

static void
T507_Load_f(void)
{
	if (t507_no_clock)
	{
		cbuf_test_usec = -Sys_Microseconds();
		t_console_reset(); /* hundreds of loads say a lot */
	}
	else
	{
		cbuf_test_usec += 1000000;
	}

	if (++t507_loads > t507_cap)
	{
		printf("not stopped after %d loads\n", t507_cap);
		fflush(stdout);
		_exit(7);
	}
}

static void
T507_Typed_f(void)
{
	t507_typed++;
}

static void
t507_setup(void)
{
	t273_server();
	no_paks = true;
	Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
	Cmd_AddCommand("t507_load", T507_Load_f);
	Cmd_AddCommand("t507_typed", T507_Typed_f);
}

/* arg: whether a server on another computer names the first directory (FIX516) */
static void
t507_child(void *arg)
{
	static const char files[] = "t507_load\nmap t507.pcx\nset game t507%c\nmap t507.pcx\n";
	const char *text;

	t507_setup();
	text = va(files, 'b');
	t_write_file("data/t507a/autoexec.cfg", text, strlen(text));
	text = va(files, 'a');
	t_write_file("data/t507b/autoexec.cfg", text, strlen(text));

	if (*(const qboolean *)arg)
	{
		Com_SetServerState(0); /* no game runs here yet */
		Cbuf_AddServerText("game t507a\n");
	}
	else
	{
		Cbuf_AddText("map t507.pcx\nset game t507a\nmap t507.pcx\n");
	}

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_Execute();
		Cbuf_AddText("t507_typed\n");
		Cbuf_Execute();
	}

	t_rearm_abortframe();
	printf("t507 loads %d, typed %d\nt273 end\n", t507_loads, t507_typed);
}

/* A command that queues an alias, as a game module's can */
static void
T507_Next_f(void)
{
	Cbuf_AddText("t507_w\n");
}

/* The player's loop, which names directories by a server's values: the files are
   loaded because of a server, and take turns with the player's lines. */
static void
t516_values_child(void *unused)
{
	static const char load[] = "t507_load\n";

	t507_setup();
	Cmd_AddCommand("t507_next", T507_Next_f);
	t_write_file("data/t507a/autoexec.cfg", load, strlen(load));
	t_write_file("data/t507b/autoexec.cfg", load, strlen(load));
	Cbuf_AddServerText("set t_va t507a\nset t_vb t507b\n");
	Cbuf_AddText("alias t507_w \"map t507.pcx;set game $t_va;map t507.pcx;"
		"map t507.pcx;set game $t_vb;map t507.pcx;t507_next\"\nt507_w\n");

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_Execute();
		Cbuf_AddText("t507_typed\n");
		Cbuf_Execute();
	}

	t_rearm_abortframe();
	printf("t507 loads %d, typed %d\nt273 end\n", t507_loads, t507_typed);
}

/* CL_Connect_f, without the network */
static void
T516_Connect_f(void)
{
	if (Com_ServerState())
	{
		SV_Shutdown("Server quit\n", false);
	}

	CL_Disconnect();
	cls.state = ca_connecting;
}

/* A loop of the player's with the end of a connection in each round: a level
   start takes the name of a server's value, which no count of a server's has,
   and the way back to the player's own directory loads its files. *arg: who
   repeats it, a command that queues it (0), the files of that directory (1),
   or the alias itself (2). */
static void
t516_ends_child(void *arg)
{
	static const char load[] = "t507_load\n";
	static const char round[] =
		"map t507.pcx;set game $t_va;map t507.pcx;t516_connect;t516_connect";
	const int way = *(const int *)arg;
	const char *text;

	t507_setup();
	stub_client_connect();
	Com_SetServerState(0);
	Cmd_AddCommand("t507_next", T507_Next_f);
	Cmd_AddCommand("t516_connect", T516_Connect_f);
	t_write_file("data/t507a/autoexec.cfg", load, strlen(load));
	text = va("%s%s\n", load, (way == 1) ? round : "");
	t_write_file("data/t507h/autoexec.cfg", text, strlen(text));
	Cbuf_AddServerText("set t_va t507a\n");
	Cbuf_AddText(va("alias t507_w \"%s%s\"\ngame t507h\n", round,
		(way == 0) ? ";t507_next" : ";t507_w"));

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_Execute();
		Cbuf_AddText((way == 1) ? "" : "t507_w\n");
		Cbuf_Execute();
		Cbuf_AddText("t507_typed\n");
		Cbuf_Execute();
	}

	t_rearm_abortframe();
	printf("t507 loads %d, typed %d\nt273 end\n", t507_loads, t507_typed);
}

TEST(sv_level_starts_that_change_the_directory_end)
{
	static const qboolean server[] = {false, true};
	static const int ends[] = {0, 1, 2};
	int way;

	for (way = 0; way < 6; way++)
	{
		static char out[1 << 21];
		const char *said;
		int loads = 0;

		if (way < 2)
		{
			t273_run(t507_child, (void *)&server[way], out, sizeof(out));
		}
		else if (way > 2)
		{
			t273_run(t516_ends_child, (void *)&ends[way - 3], out, sizeof(out));
		}
		else
		{
			t273_run(t516_values_child, NULL, out, sizeof(out));
		}

		T273_HAS("too much text started by other text in one frame");
		T273_HAS(", typed 1\n");
		said = strstr(out, "t507 loads ");
		T_CHECK(said && sscanf(said, "t507 loads %d", &loads) == 1);
		/* an alias that names itself stands in front of the files that wait */
		T_CHECK(loads >= ((way == 5) ? 1 : 2) && loads < 40);
	}
}

static void
t507_shows_child(void *arg)
{
	t507_setup();
	Cbuf_AddText(va("alias t507_l \"t507_load;%s;t507_l\"\nt507_l\n", (const char *)arg));

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_Execute();
		Cbuf_AddText("t507_typed\n");
		Cbuf_Execute();
	}

	t_rearm_abortframe();
	printf("t507 loads %d, typed %d\nt273 end\n", t507_loads, t507_typed);
}

/* An alias that starts a picture, a demo or a cinematic and names itself:
   nothing waits for those, so it ends in the frame. */
TEST(sv_level_starts_of_pictures_demos_and_cinematics_end)
{
	static const char *const starts[] = {
		"map t507.pcx", "map t507.cin", "map t507.dm2", "demomap t507.dm2",
		"demomap t507.cin", "gamemap t507.cin", "gamemap t507.dm2", "gamemap t507.pcx"
	};
	const byte end[4] = { 255, 255, 255, 255 };
	char out[1 << 16];
	size_t i;

	/* one that is not there ends the `map` with an error (FIX482) */
	t_write_file("data/baseq2/demos/t507.dm2", end, sizeof(end));

	for (i = 0; i < ARRLEN(starts); i++)
	{
		const char *said;
		int loads = 0;

		t273_run(t507_shows_child, (void *)starts[i], out, sizeof(out));
		T273_HAS("too much text started by other text in one frame");
		T273_HAS(", typed 1\n");
		said = strstr(out, "t507 loads ");
		T_CHECK(said && sscanf(said, "t507 loads %d", &loads) == 1);
		T_CHECK(loads > 1 && loads < 40);
	}
}

/* The game of t273_server, without its lines: this one starts often. */
static void
t507_init(void)
{
	Cvar_Get("skill", "1", CVAR_LATCH);
}

static void
t507_spawn(const char *mapname, char *entities, const char *spawnpoint)
{
}

static void
t507_loop_child(void *unused)
{
	static const char load[] = "t507_load\n";

	t507_setup();
	ge->Init = t507_init;
	ge->SpawnEntities = t507_spawn;
	Cmd_AddCommand("t507_next", T507_Next_f);
	t_console_rearm();
	t507_no_clock = true;
	t507_cap = 3000;
	t_write_file("data/t507a/autoexec.cfg", load, strlen(load));
	t_write_file("data/t507b/autoexec.cfg", load, strlen(load));

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_AddText("map t507.pcx\n");
		Cbuf_Execute();
		Cbuf_AddGameText("alias t507_w \"map t507.pcx;set game t507b;map t507.pcx;"
			"map t507.pcx;set game t507a;map t507.pcx;t507_next\"\nt507_w\n");
		Cbuf_Execute();
		printf("t507 waits %d\n", cmd_text.cursize);
		Cbuf_AddText("t507_typed\n");
		Cbuf_Execute();
	}

	t_rearm_abortframe();
	printf("%s\nt507 loads %d, typed %d\nt273 end\n", t_console(), t507_loads, t507_typed);
}

/* The same loop in the text of the game that runs here, which may start a
   level: the bound of text ends it, without any clock. */
TEST(sv_level_starts_of_the_running_games_text_end)
{
	const unsigned saved = t_child_timeout;
	char out[1 << 16];
	const char *said;
	int loads = 0;

	t_child_timeout = 60;
	t273_run(t507_loop_child, NULL, out, sizeof(out));
	t_child_timeout = saved;
	T273_HAS("Stopped at \"");
	T273_HAS("too much text started by other text in one frame");
	T273_HAS("t507 waits 0\n");
	T273_HAS(", typed 1\n");
	said = strstr(out, "t507 loads ");
	T_CHECK(said && sscanf(said, "t507 loads %d", &loads) == 1);
	T_CHECK(loads > 100 && loads < 1000);
}

static void
t507_levels_child(void *arg)
{
	const qboolean game = *(const qboolean *)arg;
	int i;

	t507_setup();
	Cbuf_AddText("alias t507_l \"t507_load;map t272ok;t507_l\"\n");
	Cbuf_Execute();

	if (game)
	{
		Cbuf_AddGameText("t507_l\n");
	}
	else
	{
		Cbuf_AddText("t507_l\n");
	}

	/* a second for each start, and more of them than one frame has seconds */
	for (i = 1; i <= 40 && YQ2_SETJMP(abortframe) == 0; i++)
	{
		Cbuf_NewFrame();
		Cbuf_Execute();
		T_EQ_INT(cmd_text.cursize, 0);
		T_EQ_INT(t507_loads, i);
		T_EQ_INT(Com_ServerState(), ss_game);
		Cbuf_InsertFromDefer(); /* the level runs: SV_Begin_f */
	}

	t_rearm_abortframe();
	T_CHECK(cmd_text.cursize > 0);
	printf("t507 levels %d\nt273 end\n", t507_loads);
}

/* A loop that starts a level (a .bsp) in each round gives up the frame: it
   goes on, one round for each start. */
TEST(sv_level_loop_goes_on)
{
	static char out[1 << 16];
	qboolean game;

	t272_write_map("maps/t272ok.bsp");

	for (game = false; game <= true; game++)
	{
		t273_run(t507_levels_child, &game, out, sizeof(out));
		T273_HAS("t507 levels 40\n");
		T273_LACKS("too much text");
	}
}

/*
 * An rcon whose command ends or changes the level (FIX502), as a packet that
 * SV_Frame reads, with another packet behind it. What its sender gets and what
 * the console then shows make up what the console shows when the same words are
 * typed there, the player is told, and the same runs afterwards. The sender is
 * on the network, or on the loopback as the host's own client is.
 */
extern int ip_sockets[2];      /* src/backends/unix/network.c */

typedef enum { T502_TYPED, T502_NET, T502_LOOP } t502_from_t;

/* where the output is; an error's text is in both places, and in the last case
   the console has only what the sender has not */
typedef enum { T502_SENDER, T502_CONSOLE, T502_ERROR, T502_BOTH } t502_whose_t;

static const struct
{
	const char *cmd[2];    /* each in a packet of its own */
	const char *mode;
	qboolean hosted;       /* by a client program */
	int state;             /* what runs then, */
	qboolean open;         /* its sockets */
	const char *told;      /* and what the player gets */
	int replies;
	t502_whose_t net, loop;
} t502_rows[] = {
	{ { "killserver" }, "deathmatch", false, ss_dead, false, "Server was killed.", 1, T502_SENDER, T502_SENDER },
	{ { "killserver" }, "coop", true, ss_dead, false, "Server was killed.", 1, T502_SENDER, T502_SENDER },
	{ { "t502two" }, "deathmatch", false, ss_dead, false, "Server was killed.", 1, T502_CONSOLE, T502_CONSOLE },
	{ { "quit" }, "deathmatch", false, ss_dead, true, "Server quit", 0, T502_CONSOLE, T502_CONSOLE },
	{ { "set game t502end", "map t272ok" }, "deathmatch", false, ss_dead, true, "Server restarted", 1, T502_BOTH, T502_BOTH },
	{ { "connect 127.0.0.1" }, "coop", true, ss_dead, true, "Server quit", 1, T502_SENDER, T502_SENDER },
	{ { "gamemap ../t502" }, "deathmatch", false, ss_dead, true, "Server crashed", 1, T502_ERROR, T502_ERROR },
	{ { "map t272ok" }, "deathmatch", false, ss_game, true, "Server restarted", 1, T502_SENDER, T502_SENDER },
	{ { "map t502none" }, "deathmatch", false, ss_game, true, NULL, 1, T502_SENDER, T502_SENDER },
	{ { "gamemap t455c.pcx" }, "deathmatch", false, ss_pic, true, "reconnect", 1, T502_SENDER, T502_SENDER },
	{ { "demomap t455a.cin" }, "deathmatch", false, ss_cinematic, true, "reconnect", 1, T502_SENDER, T502_SENDER },
	{ { "load save1" }, "coop", false, ss_game, true, "Server restarted", 1, T502_SENDER, T502_SENDER },
	{ { "set game t502mod", "map t272ok" }, "deathmatch", false, ss_game, true, "Server restarted", 2, T502_SENDER, T502_SENDER },
	/* one player's game has no sockets, and the host's own client needs none */
	{ { "set coop 0", "map t272ok" }, "coop", true, ss_game, false, "Server restarted", 2, T502_BOTH, T502_SENDER },
};

static int t502_row, t502_replies;
static int t502_sock; /* the player's, and the sender's on the network */
static t502_from_t t502_from;
static qboolean t502_told, t502_reported;
static char t502_reply[8192];

/* what the stock game says there, too */
static void
t502_shutdown(void)
{
	Com_Printf("t_shutdown\n");
}

static void
t502_frame(void)
{
	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_Execute();
		SV_Frame(100000);
	}

	t_rearm_abortframe();
}

/* Reads what has come: on the network it is all there when a packet of the
   test's to itself is. */
static void
t502_receive(void)
{
	const char *told = t502_rows[t502_row].told;
	struct sockaddr_in self;
	socklen_t len = sizeof(self);
	byte buf[MAX_MSGLEN];
	qboolean end = false;
	netadr_t from;
	sizebuf_t msg;

	t502_reply[0] = '\0';
	t502_replies = 0;
	t502_told = false;
	SZ_Init(&msg, buf, sizeof(buf));
	getsockname(t502_sock, (struct sockaddr *)&self, &len);
	sendto(t502_sock, "end", 3, 0, (struct sockaddr *)&self, len);

	while (!end || NET_GetPacket(NS_CLIENT, &from, &msg))
	{
		if (!end)
		{
			msg.cursize = recv(t502_sock, buf, sizeof(buf), 0);
			T_REQUIRE(msg.cursize > 0);
			end = (msg.cursize == 3);
		}

		if ((msg.cursize >= 10) && !memcmp(buf, "\xff\xff\xff\xffprint\n", 10))
		{
			t502_replies++;
			Q_strlcat(t502_reply, va("%.*s", msg.cursize - 10, buf + 10), sizeof(t502_reply));
		}
		else if (told && memmem(buf, msg.cursize, told, strlen(told)))
		{
			t502_told = true;
		}
	}
}

static void
t502_send(t502_from_t from, const char *data, int len)
{
	struct sockaddr_in server;
	socklen_t size = sizeof(server);
	netadr_t loop = {0};

	if (from == T502_LOOP)
	{
		NET_SendPacket(NS_CLIENT, len, (void *)data, loop);
		return;
	}

	getsockname(ip_sockets[NS_SERVER], (struct sockaddr *)&server, &size);
	T_EQ_INT(sendto(t502_sock, data, len, 0, (struct sockaddr *)&server, size), len);
}

/* Runs at the end of the program, too: quit. */
static void
t502_report(void)
{
	if (!t502_reported)
	{
		t502_reported = true;
		t502_receive();
		printf("t502 reply\n%st502 state %d %d %d %d\n", t502_reply, Com_ServerState(),
			ip_sockets[NS_SERVER] != 0, t502_told, t502_replies);
	}
}

static void
t502_child(void *arg)
{
	const struct timeval wait = { 5, 0 };
	struct sockaddr_in here = {0};
	socklen_t len = sizeof(here);
	netadr_t player = {0};
	const char *cmd;
	int i;

	t486_setup();
	ge->Shutdown = t502_shutdown;
	ge->Init = sd_void;
	ge->SpawnEntities = sd_spawn;
	Cvar_FullSet("ip", "127.0.0.1", CVAR_NOSET);
	Cvar_FullSet("port", "-1", CVAR_NOSET); /* any */
	Cvar_FullSet("dedicated", t502_rows[t502_row].hosted ? "0" : "1", CVAR_NOSET);
	Cvar_ForceSet("maxclients", "2");
	Cvar_Set("timedemo", "1"); /* a frame does not wait, and runs the game */
	Cvar_Set("rcon_password", "t_word");
	t455_set_mode(t502_rows[t502_row].mode);
	t486_start("alias t502two \"echo one;killserver;echo two\"\nmap t272ok");
	t502_frame();

	t502_sock = socket(AF_INET, SOCK_DGRAM, 0);
	here.sin_family = AF_INET;
	here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	T_EQ_INT(bind(t502_sock, (struct sockaddr *)&here, sizeof(here)), 0);
	getsockname(t502_sock, (struct sockaddr *)&here, &len);
	setsockopt(t502_sock, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));

	player.type = NA_IP;
	memcpy(player.ip, &here.sin_addr, sizeof(here.sin_addr));
	player.port = here.sin_port;
	Netchan_Setup(NS_SERVER, &svs.clients[0].netchan, player, 1);
	svs.clients[0].state = cs_connected;
	atexit(t502_report);
	printf("t502 begin\n");

	for (i = 0; (i < 2) && (cmd = t502_rows[t502_row].cmd[i]) != NULL; i++)
	{
		if (t502_from == T502_TYPED)
		{
			Cbuf_AddText(va("%s\n", cmd));
			continue;
		}

		cmd = va("\xff\xff\xff\xffrcon t_word %s", cmd);
		t502_send(t502_from, cmd, strlen(cmd));
	}

	if (t502_from != T502_TYPED)
	{
		t502_send(t502_from, "\0\0\0\0\0\0\0\0\0\0", 10); /* of no player */
		t502_receive(); /* nothing yet, but now the server has them */
	}

	t502_frame();
	t502_frame();
	t502_report();

	/* a map starts a level, and the rcon to it is answered */
	t455_set_mode("coop");
	t272_exec("map t272ok");
	T_EQ_INT(Com_ServerState(), ss_game);
	t502_send(T502_NET, "\xff\xff\xff\xffrcon t_word echo t_again", 28);
	t502_receive();
	t502_frame();
	t502_receive();
	T_EQ_STR(t502_reply, "t_again \n");
}

/* What is between two marks of the output, without two lines that a typed
   command has not: who sent the rcon, and that its text, a server's in a
   client program, does not write nextserver and nextdemo. */
static void
t502_part(char *part, size_t size, const char *out, const char *from, const char *till)
{
	const char *at = strstr(out, from), *end = strstr(out, till);
	size_t len;

	part[0] = '\0';

	for (at = at ? at + strlen(from) : end; at < end; at += len)
	{
		len = strcspn(at, "\n") + 1;

		if (strncmp(at, "Rcon from ", 10) && strncmp(at, "nextserver may", 14) &&
			strncmp(at, "nextdemo may", 12))
		{
			Q_strlcat(part, va("%.*s", (int)len, at), size);
		}
	}
}

TEST(sv_rcon_that_ends_or_changes_the_level)
{
	static char out[65536], typed[8192], console[8192], reply[8192], all[16384];
	int status;

	t486_write_maps();
	t_write_file("data/t502mod/autoexec.cfg", "echo t_mod\n", 11);
	t_write_file("data/t502end/autoexec.cfg", "echo t_mod\nquit\n", 16);

	for (t502_row = 0; t502_row < (int)(sizeof(t502_rows) / sizeof(t502_rows[0])); t502_row++)
	{
		for (t502_from = T502_TYPED; t502_from <= T502_LOOP; t502_from++)
		{
			const t502_whose_t whose = (t502_from == T502_NET) ? t502_rows[t502_row].net : t502_rows[t502_row].loop;

			sd_write(T273_LIB, "x");
			status = t_expect_exit(t502_child, NULL, out, sizeof(out));
			t502_part(console, sizeof(console), out, "t502 begin\n", "t502 reply\n");
			t502_part(reply, sizeof(reply), out, "t502 reply\n", "t502 state ");

			if (t502_from == T502_TYPED)
			{
				strcpy(typed, console);
			}

			snprintf(all, sizeof(all), "%s%s", (whose == T502_ERROR) ? "" : reply, console);

			if ((status != 0) || strcmp(all, typed) || !strstr(out, va("t502 state %d %d %d %d\n",
					t502_rows[t502_row].state, t502_rows[t502_row].open, t502_rows[t502_row].told != NULL,
					(t502_from == T502_TYPED) ? 0 : t502_rows[t502_row].replies)) ||
				((t502_from != T502_TYPED) && ((!reply[0] != (whose == T502_CONSOLE)) ||
					(!console[0] != (whose == T502_SENDER)))))
			{
				t_fail(__FILE__, __LINE__, "\"%s\" from %d, typed there it prints\n%sin:\n%s",
					t502_rows[t502_row].cmd[0], t502_from, typed, out);
			}
		}
	}
}
