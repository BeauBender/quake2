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
 * The directories the server's commands make (FIX269): gamemap (and map,
 * which ends in it) makes save/current, serverrecord makes demos, and
 * SV_CopySaveGame (save, load and the autosave) makes save/<slot>. Each
 * used the fatal FS_CreatePath, so a file standing where the directory
 * goes, which a server can leave there through a download, ended the
 * engine. Now each reports it and goes on: gamemap changes the level
 * without saving the one just left, serverrecord records nothing, and
 * load stops before it reads or starts anything.
 *
 * A save slot keeps the '.' it may have: `save my.game` works today.
 *
 * Each case runs in a forked child, since on the base the command ends
 * the process, and the blocking file is put in place and taken away
 * again by the parent, so that the other tests find save/ as before.
 * The tests do not read SV_CopySaveGame's result directly, so that the
 * file builds on the base too (it returned void there); the load test
 * shows that the result is used.
 *
 * =======================================================================
 */

#include <errno.h>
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

/* A regular file where the directory <rel> goes; what was there is moved
   aside until sd_unblock. */
static qboolean sd_moved;

static void
sd_block(const char *rel)
{
	char path[MAX_OSPATH], aside[MAX_OSPATH];

	sd_path(path, sizeof(path), rel);
	snprintf(aside, sizeof(aside), "%s.t269aside", path);
	sd_moved = (rename(path, aside) == 0);
	T_REQUIRE(sd_moved || (errno == ENOENT));
	sd_write(rel, "not a directory\n");
	T_REQUIRE(sd_kind(rel) == 'f');
}

static void
sd_unblock(const char *rel)
{
	char path[MAX_OSPATH], aside[MAX_OSPATH];

	sd_path(path, sizeof(path), rel);
	snprintf(aside, sizeof(aside), "%s.t269aside", path);
	T_CHECK(unlink(path) == 0);

	if (sd_moved)
	{
		T_CHECK(rename(aside, path) == 0);
	}

	sd_moved = false;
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

static void
gamemap_child(void *arg)
{
	char cmd[] = "gamemap t269_gamemap.pcx";

	sd_server();
	Cmd_ExecuteString(cmd);
	T_EQ_INT(Com_ServerState(), ss_pic);  /* the level changed */
}

/* A file at save/current: gamemap reports it and changes the level
   unsaved. Mutant: FS_CreatePath(va("%s/save/current/", ...)) back in
   SV_GameMap_f (the child ends in Com_Error(ERR_FATAL)). */
TEST(sv_gamemap_dir_blocked_not_fatal)
{
	char out[8192];

	sd_block("save/current");
	sd_run(gamemap_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "gamemap: couldn't make the directory") != NULL);
	T_CHECK(strstr(out, "gamemap: the level just left is not saved.") != NULL);
	T_EQ_INT(sd_kind("save/current"), 'f');
	sd_unblock("save/current");
}

static void
copysave_child(void *arg)
{
	char src[] = "t269src", *dst = arg;

	/* the result is not read here; see the header */
	SV_CopySaveGame(src, dst);
}

/* A file at save/<slot>: the copy is refused and reported. Mutant:
   FS_CreatePath(name2) back in SV_CopySaveGame (the child ends in
   Com_Error(ERR_FATAL)). */
TEST(sv_copysave_dir_blocked_not_fatal)
{
	char out[8192], slot[] = "t269slotx";

	sd_write("save/t269src/server.ssv", "server\n");
	sd_block("save/t269slotx");
	sd_run(copysave_child, slot, out, sizeof(out));
	T_CHECK(strstr(out, "savegame: couldn't make the directory") != NULL);
	T_EQ_INT(sd_kind("save/t269slotx"), 'f');
	sd_unblock("save/t269slotx");
}

/* A dotted slot is made and filled, as on the base. Green on the base by
   design: it keeps `save my.game` working. Mutant: the slot held to the
   no-dot rule (the base of FS_CreateCommandPath in SV_CopySaveGame cut
   back to <gamedir>/save, so that save/<slot> is a directory below it). */
TEST(sv_copysave_dotted_slot_kept)
{
	char out[8192], slot[] = "t269.my.game";

	sd_write("save/t269src/server.ssv", "server\n");
	sd_write("save/t269src/game.ssv", "game\n");
	sd_run(copysave_child, slot, out, sizeof(out));
	T_EQ_INT(sd_kind("save/t269.my.game"), 'd');
	T_EQ_INT(sd_kind("save/t269.my.game/server.ssv"), 'f');
	T_EQ_INT(sd_kind("save/t269.my.game/game.ssv"), 'f');
}

static void
load_child(void *arg)
{
	char cmd[] = "load t269s1";

	sd_server();
	Q_strlcpy(svs.mapcmd, "t269_load.pcx", sizeof(svs.mapcmd));
	Cmd_ExecuteString(cmd);

	/* neither read the server file nor went to its map */
	T_EQ_INT(sv.state, ss_game);
	T_EQ_INT(Com_ServerState(), ss_game);
}

/* A valid save/t269s1, but a file at save/current: load stops after the
   failed copy. Mutant: SV_Loadgame_f ignores SV_CopySaveGame's result
   (SV_ReadServerFile and SV_Map run, and the server goes to ss_pic). */
TEST(sv_load_stops_when_copy_fails)
{
	char out[8192];

	sd_write("save/t269s1/server.ssv", "server\n");
	sd_block("save/current");
	sd_run(load_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "savegame: couldn't make the directory") != NULL);
	T_EQ_INT(sd_kind("save/current"), 'f');
	sd_unblock("save/current");
}

static void
record_child(void *arg)
{
	char cmd[] = "serverrecord t269rec";

	sd_server();
	Cmd_ExecuteString(cmd);
	T_CHECK(svs.demofile == NULL);
}

/* A file named demos: serverrecord reports it and records nothing, and
   says "recording to" only once the directory is there. Mutant:
   FS_CreatePath(name) back in SV_ServerRecord_f (the child ends in
   Com_Error(ERR_FATAL)). */
TEST(sv_serverrecord_dir_blocked_not_fatal)
{
	char out[8192];

	sd_block("demos");
	sd_run(record_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "serverrecord: couldn't make the directory") != NULL);
	T_CHECK(strstr(out, "recording to") == NULL);
	T_EQ_INT(sd_kind("demos"), 'f');
	sd_unblock("demos");
}

static void
save0_child(void *arg)
{
	char cmd[] = "gamemap t269_gamemap.pcx";

	sd_server();
	dedicated->value = 0;  /* the autosave runs in a client only */
	Cmd_ExecuteString(cmd);
}

/* An older autosave in save/save0 and a file at save/current: gamemap
   changes the level but leaves save0 as it was. On the previous head the
   autosave ran anyway, and SV_CopySaveGame wiped save0 before it found
   no source to copy (B1). Two guards close it, each caught here:
   - the autosave skipped when save/current is not made (the `saves`
     test in SV_GameMap_f): mutant `if (!dedicated->value)` again; the
     copy then runs and prints its refusal, which this test refuses;
   - SV_CopySaveGame checks its source before the wipe: with both
     mutants (the `saves` test and the source check removed), save0 is
     wiped and its server.ssv is gone. */
TEST(sv_gamemap_blocked_keeps_save0)
{
	char out[8192];

	sd_write("save/save0/server.ssv", "older autosave\n");
	sd_block("save/current");
	sd_run(save0_child, NULL, out, sizeof(out));
	T_EQ_INT(sd_kind("save/save0/server.ssv"), (int)'f');
	T_CHECK(strstr(out, "savegame: couldn't open") == NULL);
	sd_unblock("save/current");
}

static void
saveslot_child(void *arg)
{
	static gclient_t gc;
	char cmd[] = "save t269q";

	sd_server();
	memset(&gc, 0, sizeof(gc));
	gc.ps.stats[STAT_HEALTH] = 100;
	CL_EDICT(&svs.clients[0])->client = &gc;
	Cmd_ExecuteString(cmd);
}

/* An existing slot save/t269q and a file at save/current: nothing could
   be written into save/current, so `save t269q` says the game was not
   saved and leaves the slot as it was. On the previous head the slot was
   wiped, nothing was copied and "Done." was printed (I1). Mutant: the
   source check in SV_CopySaveGame moved after SV_WipeSavegame(dst) (the
   slot's server.ssv is gone). */
TEST(sv_save_blocked_current_keeps_slot)
{
	char out[8192];

	sd_write("save/t269q/server.ssv", "older save\n");
	sd_block("save/current");
	sd_run(saveslot_child, NULL, out, sizeof(out));
	T_EQ_INT(sd_kind("save/t269q/server.ssv"), (int)'f');
	T_CHECK(strstr(out, "The game was not saved.") != NULL);
	T_CHECK(strstr(out, "Done.") == NULL);
	sd_unblock("save/current");
}

/*
 * The map name and the level files (FIX272). SV_WriteLevelFile and
 * SV_ReadLevelFile join sv.name onto <gamedir>/save/current with no
 * check of their own. sv.name is the map, gamemap or demomap argument
 * (after SV_Map strips "+", "$" and a leading "*"), so a name with a
 * ".." component would leave save/current. It cannot get there: the
 * level files are written only for a level spawned as ss_game, whose
 * BSP is maps/<name>.bsp loaded through FS_FOpenFile, which refuses a
 * ".." component (the spawn ends in ERR_DROP); `map` skips its own
 * existence check for any name with a '.', but sets ss_dead first, so it
 * writes no level and ends at the same BSP load; a picture, cinematic or
 * demo level, which
 * loads no BSP, is never written, while its read is refused by the
 * same FS_FOpenFile on save/current/<name>.sv2. These tests pin that.
 */

#define T272_ENTS "{\n\"classname\" \"worldspawn\"\n}\n"

/* The smallest loadable map (as in test_cl_demoprep.c), at
   data/baseq2/<rel>. */
static void
t272_write_map(const char *rel)
{
	static byte buf[4096];
	char path[MAX_OSPATH];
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

	memset(buf, 0, sizeof(buf));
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

	snprintf(path, sizeof(path), "data/baseq2/%s", rel);
	t_write_file(path, buf, ofs);
}

static int t272_reads;  /* calls of the game's ReadLevel */

static void
t272_read_level(const char *filename)
{
	t272_reads++;
}

static void
t272_gamemap_child(void *arg)
{
	char cmd[MAX_QPATH + 16], next[] = "gamemap t272_next.pcx";

	sd_server();
	/* the drop's SV_Shutdown frees the client list */
	svs.clients = Z_Malloc(sizeof(client_t));
	memset(svs.clients, 0, sizeof(client_t));
	Q_strlcpy(sv.name, "t272prev", sizeof(sv.name));
	snprintf(cmd, sizeof(cmd), "gamemap %s", (const char *)arg);

	/* the level is refused: its BSP does not load */
	T_EXPECT_DROP(Cmd_ExecuteString(cmd));
	T_CHECK(Com_ServerState() != ss_game);

	/* whatever level is now up is left for another: it is saved, if at
	   all, inside save/current */
	sd_server();
	Cmd_ExecuteString(next);
}

/* `gamemap ../t272esc` with a loadable map at <gamedir>/t272esc.bsp
   (that is, maps/../t272esc.bsp): the spawn ends in ERR_DROP, so the
   next gamemap writes no save/t272esc.sv2 outside save/current. Mutant:
   the FS_NameEscapes refusal in FS_FOpenFile removed (the level spawns
   as ss_game, and save/t272esc.sv2 is written). */
TEST(sv_gamemap_dotdot_name_writes_no_level_outside)
{
	char out[8192], name[] = "../t272esc";

	/* maps/ must be there for the OS to resolve maps/.. at all */
	t272_write_map("maps/t272ok.bsp");
	t272_write_map("t272esc.bsp");
	sd_run(t272_gamemap_child, name, out, sizeof(out));
	T_CHECK(strstr(out, "Couldn't load maps/../t272esc.bsp") != NULL);
	T_EQ_INT(sd_kind("save/t272esc.sv2"), '-');
	T_EQ_INT(sd_kind("save/t272esc.sav"), '-');
}

static void
t272_pic_child(void *arg)
{
	char cmd[] = "gamemap ../t272pic.pcx";

	sd_server();
	ge->ReadLevel = t272_read_level;
	t272_reads = 0;
	Cvar_Set("sv_noreload", "0");
	Cvar_Set("deathmatch", "0");
	Cmd_ExecuteString(cmd);
	T_EQ_INT(Com_ServerState(), ss_pic);  /* a picture loads no BSP */
	T_EQ_INT(t272_reads, 0);
}

/* A picture level named ../t272pic.pcx, with level files at
   save/t272pic.pcx.sav and .sv2 (outside save/current): the level comes
   up, the .sv2 read is refused by FS_FOpenFile and the game reads no
   level. Mutant: the FS_NameEscapes refusal in FS_FOpenFile removed (the
   game's ReadLevel is called with ../t272pic.pcx.sav). */
TEST(sv_pic_dotdot_name_reads_no_level_outside)
{
	char out[8192];

	sd_write("save/t272pic.pcx.sav", "level\n");
	sd_write("save/t272pic.pcx.sv2", "level\n");
	sd_run(t272_pic_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "Failed to open save/current/../t272pic.pcx.sv2") != NULL);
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
