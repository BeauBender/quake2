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
 * Below them, what a savegame's server.ssv may set (FIX273, FIX103,
 * FIX287): the map command, which reaches the same SV_Map, and the
 * CVAR_LATCH cvars. Then a save that is cut or odd (FIX434): its .sv2, its
 * server.ssv as the menus ask for it, and its player count.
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
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"

void CL_Disconnect_f(void);  /* cl_network.c */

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

/* called in a child too, so no T_REQUIRE */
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

int
t272_build_map(byte *buf, const char *ents, int axis)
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

	plane.normal[axis] = 1;
	plane.type = axis;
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

	LUMP(LUMP_ENTITIES, ents, (int)strlen(ents) + 1);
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
		Netchan_Setup(NS_SERVER, &svs.clients[i].netchan, adr, 0);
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

			/* a number is of the line that runs, as before */
			if (Cvar_ServerWrote("sv_gravity") != (rows[i / 2].server || line == 2))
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
