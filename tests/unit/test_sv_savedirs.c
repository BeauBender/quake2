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

static void t273_write_ssv(const char *slot, const char *mapcmd, size_t len,
		const char **recs);

/* A valid save/t269s1, but a file at save/current: load stops after the
   failed copy. Mutant: SV_Loadgame_f ignores SV_CopySaveGame's result
   (SV_ReadServerFile and SV_Map run, and the server goes to ss_pic).
   The slot's server.ssv is a whole one since FIX274: load checks it
   before the copy. */
TEST(sv_load_stops_when_copy_fails)
{
	char out[8192];

	t273_write_ssv("t269s1", "t269_load.pcx", strlen("t269_load.pcx"), NULL);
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
 * check of their own. sv.name is the map, gamemap, demomap or load
 * argument (after SV_Map strips "+", "$" and a leading "*"). The BSP
 * load did not guard it: SV_SpawnServer builds maps/<name>.bsp with
 * Com_sprintf into a MAX_QPATH configstring, which truncates, while
 * sv.name keeps the whole name, so a ".." past the cut was checked by
 * nothing. SV_Map now refuses a ".." component and a name too long for
 * its buffer, and SV_SpawnServer refuses a name whose file names do not
 * fit; each refusal is an ERR_DROP before the level changes, as a map
 * that does not load. These tests pin that on files and messages.
 */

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
   Mutant: the ".." refusal in SV_Map and the FS_NameEscapes refusal in
   FS_FOpenFile both removed (either alone keeps it green; with both
   gone the level is ss_game and save/t272esc.sv2 is written). */
TEST(sv_gamemap_dotdot_name_writes_no_level_outside)
{
	char out[8192], name[] = "../t272esc";

	/* maps/ must be there for the OS to resolve maps/.. at all */
	t272_write_map("maps/t272ok.bsp");
	t272_write_map("t272esc.bsp");
	sd_run(t272_gamemap_child, name, out, sizeof(out));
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
   no level, and the files are as they were. Mutant: the ".." refusal in
   SV_Map and the FS_NameEscapes refusal in FS_FOpenFile both removed
   (the game's ReadLevel is called with ../t272pic.pcx.sav). */
TEST(sv_pic_dotdot_name_reads_no_level_outside)
{
	char out[8192];

	sd_write("save/t272pic.pcx.sav", "level\n");
	sd_write("save/t272pic.pcx.sv2", "level\n");
	sd_run(t272_pic_child, NULL, out, sizeof(out));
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
   TMPDIR=/tmp). Now SV_Map refuses the name. Measured: MAX_OSPATH is
   4096 here, so a long TMPDIR does not stop the old write; with the
   ".." refusal in SV_Map and the maps/<name>.bsp check in SV_SpawnServer
   both removed, the message check and the sd_kind check are both red
   under a TMPDIR of /tmp and under the default one. With only the
   SV_Map refusal removed, SV_SpawnServer's maps/<name>.bsp check still
   refuses this name (63 characters), no file is written, and only the
   message check goes red. A gamedir of about 940 characters or more
   would stop the old write on macOS (PATH_MAX 1024), where only the
   message check would pin this test. Mutant: the ".." refusal in SV_Map
   removed. */
TEST(sv_demomap_truncated_dotdot_name_refused)
{
	char out[8192];

	t272_write_pak("pak-t272.pak", "maps/.");
	sd_run(t272_probe_child, NULL, out, sizeof(out));
	T_CHECK(unlink(va("%s/data/baseq2/pak-t272.pak", t_tmpdir())) == 0);
	T_CHECK(strstr(out, "it has a .. component") != NULL);
	T_EQ_INT(sd_kind(".sv2"), '-');
}

static void
t272_long_child(void *arg)
{
	char cmd[300];

	memset(cmd, 0, sizeof(cmd));
	strcpy(cmd, "demomap ");
	memset(cmd + 8, 'a', 200);
	strcpy(cmd + 208, ".pcx");
	t272_server();
	t272_exec(cmd);
	T_CHECK(Com_ServerState() != ss_pic);
}

/* `demomap <204 characters>` (demomap passes its argument unbounded):
   refused, no crash. Mutant: the length check in SV_Map removed (the
   strcpy into level[MAX_QPATH] overflows; ASAN ends the child). */
TEST(sv_demomap_long_name_refused)
{
	char out[8192];

	sd_run(t272_long_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "refused a level name of 204 characters: too long") != NULL);
}

static void
t272_trunc_child(void *arg)
{
	char name[64];

	/* 55 characters: maps/<name>.bsp is 64, one past MAX_QPATH - 1 */
	memset(name, 'a', 55);
	memcpy(name, "t272dir/", 8);
	name[55] = 0;
	t272_server();
	t272_exec(va("demomap %s", name));
	T_CHECK(Com_ServerState() != ss_game);
}

/* A game level name of 55 characters, no "..": maps/<name>.bsp does not
   fit MAX_QPATH, and the truncated maps/<name>.bs exists as a loose
   file. It is refused instead of loading the truncated name. Mutant: the
   maps/<name>.bsp length check in SV_SpawnServer removed (the truncated
   file loads and the level is ss_game). */
TEST(sv_demomap_truncated_bsp_name_refused)
{
	char out[8192], rel[80];

	memset(rel, 'a', sizeof(rel));
	memcpy(rel, "maps/t272dir/", 13);
	strcpy(rel + 5 + 55, ".bs");
	t272_write_map(rel);
	sd_run(t272_trunc_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "maps/<name>.bsp does not fit") != NULL);
}

extern char fs_gamedir[MAX_OSPATH];

static void
t272_longgamedir_child(void *arg)
{
	/* the refusal comes before any file is touched, so the directory
	   need not exist: only its length matters */
	memset(fs_gamedir, 'g', MAX_OSPATH - 1);
	fs_gamedir[0] = '/';
	fs_gamedir[MAX_OSPATH - 1] = '\0';
	t272_server();
	t272_exec("demomap t272_long.pcx");
	T_CHECK(Com_ServerState() != ss_pic);
}

/* A level whose <gamedir>/save/current/<name>.sv2 does not fit
   MAX_OSPATH is refused in SV_SpawnServer. A real gamedir that long is
   not reachable here, so the child sets fs_gamedir to a MAX_OSPATH - 1
   character string (a forked child, as every test here; the engine's
   limit is not changed). Mutant: the level-file length check in
   SV_SpawnServer removed (the message is not printed). */
TEST(sv_levelfile_names_that_do_not_fit_refused)
{
	char out[8192];

	sd_run(t272_longgamedir_child, NULL, out, sizeof(out));
	T_CHECK(strstr(out, "its level file names do not fit") != NULL);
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
 * The savegame's server.ssv and the map chain (FIX273). SV_ReadServerFile
 * read its fixed-size fields (a 32-byte comment, a 128-byte mapcmd, and
 * CVAR_LATCH records of a LATCH_CVAR_SAVELENGTH name and a 128-byte
 * value) and used each as a string with nothing to end it: a field with
 * no NUL in its bytes was read past its buffer (the mapcmd by strcpy
 * into svs.mapcmd, a record by Cvar_ForceSet). It now refuses such a
 * file before it sets anything, and the load stops before SV_Map. SV_Map
 * queued the "+" remainder as `gamemap "<remainder>"`, so a quote or a
 * line break in a savegame's mapcmd queued a second command for the end
 * of a cinematic; it now refuses both.
 */

/* save/<slot>/server.ssv: the comment, mapcmd (len bytes, NUL-padded to
   MAX_SAVE_TOKEN_CHARS), and the records in recs (name, value pairs,
   NULL-ended; a value of NULL is 128 'b' with no NUL). */
static void
t273_write_ssv(const char *slot, const char *mapcmd, size_t len,
		const char **recs)
{
	char path[MAX_OSPATH], comment[32], field[MAX_SAVE_TOKEN_CHARS];
	char name[LATCH_CVAR_SAVELENGTH], value[128];
	FILE *f;

	sd_write(va("save/%s/game.ssv", slot), "game\n");
	sd_path(path, sizeof(path), va("save/%s/server.ssv", slot));
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	memset(comment, 0, sizeof(comment));
	Q_strlcpy(comment, "t273", sizeof(comment));
	fwrite(comment, 1, sizeof(comment), f);
	memset(field, 0, sizeof(field));
	memcpy(field, mapcmd, len);
	fwrite(field, 1, sizeof(field), f);

	for ( ; recs && recs[0]; recs += 2)
	{
		memset(name, 0, sizeof(name));
		memset(value, 0, sizeof(value));
		Q_strlcpy(name, recs[0], sizeof(name));

		if (recs[1])
		{
			Q_strlcpy(value, recs[1], sizeof(value));
		}
		else
		{
			memset(value, 'b', sizeof(value));
		}

		fwrite(name, 1, sizeof(name), f);
		fwrite(value, 1, sizeof(value), f);
	}

	fclose(f);
}

#ifdef __APPLE__
#define T273_LIB "game.dylib"
#else
#define T273_LIB "game.so"
#endif

void t_gamelib_serve(const char *path, game_export_t *ge);

/* how many times the loaded game's Init ran: SV_InitGame calls it */
static int t273_inits;

static void
t273_init(void)
{
	t273_inits++;
}

/* `load <slot>` on a running game, then the end of a cinematic, if one
   came up, and the queued text run. The load's SV_InitGame loads the
   game of sd_server, through test_gamelib.c's dlopen and GetGameAPI,
   from <gamedir>/game.dylib (a placeholder; t273_run makes it). */
static void
t273_load_child(void *arg)
{
	static edict_t edicts[MAX_CLIENTS + 1];
	char lib[MAX_OSPATH];

	t272_server();

	/* SV_InitGame numbers an edict per client, up to MAX_CLIENTS of a
	   deathmatch server */
	memset(edicts, 0, sizeof(edicts));
	ge->edicts = edicts;
	ge->num_edicts = MAX_CLIENTS + 1;
	ge->max_edicts = MAX_CLIENTS + 1;
	ge->apiversion = GAME_API_VERSION;
	ge->Init = t273_init;
	sd_path(lib, sizeof(lib), T273_LIB);
	t_gamelib_serve(lib, ge);
	t272_exec(va("load %s", (const char *)arg));
	printf("t273 state %d\n", (int)Com_ServerState());

	if (Com_ServerState() == ss_cinematic)
	{
		SV_Nextserver();
		printf("t273 queued\n");

		if (YQ2_SETJMP(abortframe) == 0)
		{
			Cbuf_Execute();
		}

		t_rearm_abortframe();
	}

	printf("t273 mark \"%s\"\n", Cvar_VariableString("t273mark"));
	printf("t273 keep \"%s\"\n", Cvar_VariableString("t273keep"));
	printf("t273 init %d\n", t273_inits);
}

/* Runs t273_load_child on slot with the placeholder library in place,
   and takes it away again, so that test_gamelib.c finds none there. */
static void
t273_run(char *slot, char *out, size_t n)
{
	sd_write(T273_LIB, "x");
	sd_run(t273_load_child, slot, out, n);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T273_LIB)) == 0);
}

/* A mapcmd of 128 bytes with no NUL: refused, the running game is left
   as it is, and nothing is read past the field (ASAN). Red on the base:
   ASAN ends the child in the strcpy into svs.mapcmd. Mutant: the NUL
   check in SV_ReadServerField removed (the Q_strlcpy into svs.mapcmd
   reads past mapcmd; ASAN ends the child). */
TEST(sv_load_unterminated_mapcmd_refused)
{
	char out[8192], slot[] = "t273long", cmd[MAX_SAVE_TOKEN_CHARS];

	memset(cmd, 'a', sizeof(cmd));
	t273_write_ssv(slot, cmd, sizeof(cmd), NULL);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its map field has no end") != NULL);
	T_CHECK(strstr(out, va("t273 state %d", (int)ss_game)) != NULL);
}

/* A valid record (t273mark 1), then one whose value has no NUL: refused,
   and the valid record before it is not set either. Red on the base:
   ASAN ends the child in Cvar_ForceSet. Mutant: the checking pass in
   SV_ReadServerFile removed (only the applying pass runs, so t273mark
   is set before the bad record is seen). */
TEST(sv_load_unterminated_cvar_refused_sets_nothing)
{
	char out[8192], slot[] = "t273cvar";
	const char *recs[] = {"t273mark", "1", "t273bad", NULL, NULL};

	t273_write_ssv(slot, "t273ok.pcx", strlen("t273ok.pcx"), recs);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its cvar value field has no end") != NULL);
	T_CHECK(strstr(out, va("t273 state %d", (int)ss_game)) != NULL);
	T_CHECK(strstr(out, "t273 mark \"\"") != NULL);
}

/* A mapcmd `<cinematic>+<pic>";set t273mark 1;"`: the load is refused,
   and no command is queued. Red on the base: the cinematic comes up,
   and at its end `set t273mark 1` runs. The reader refuses it now
   (sv_load_quote_in_mapcmd_sets_nothing); SV_Map's own refusal is
   pinned by sv_map_quote_or_line_break_refused. Mutant: both the
   reader's mapcmd check and the quote in SV_Map's refusal dropped. */
TEST(sv_load_quote_in_chain_queues_nothing)
{
	char out[8192], slot[] = "t273q";
	const char *cmd = "t273a.cin+t273b.pcx\";set t273mark 1;\"";

	t273_write_ssv(slot, cmd, strlen(cmd), NULL);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its map has a quote or a line break") != NULL);
	T_CHECK(strstr(out, "t273 queued") == NULL);
	T_CHECK(strstr(out, "t273 mark \"\"") != NULL);
}

/* The same with line breaks and no quote:
   `<cinematic>+<pic>\nset t273mark 1\n`. Cbuf_Execute ends a line at a
   line break inside quotes too, so the queued text is three lines; the
   first and last have an unmatched quote and are discarded, the middle
   one is clean. Red on the base (the middle line runs). Mutant: both
   the reader's mapcmd check and the line break in SV_Map's refusal
   dropped. */
TEST(sv_load_line_break_in_chain_queues_nothing)
{
	char out[8192], slot[] = "t273n";
	const char *cmd = "t273a.cin+t273b.pcx\nset t273mark 1\n";

	t273_write_ssv(slot, cmd, strlen(cmd), NULL);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its map has a quote or a line break") != NULL);
	T_CHECK(strstr(out, "t273 queued") == NULL);
	T_CHECK(strstr(out, "t273 mark \"\"") != NULL);
}

/* SV_Map's own refusal of a quote and of a line break in a level name,
   on the route a savegame no longer reaches it by: a direct call, as
   gamemap and demomap make it. Red on the base (the cinematic comes up
   and nextserver holds the queued text). Mutants: the quote dropped
   from it ("\"\n" to "\n"), and the line break dropped from it ("\"\n"
   to "\""). */
static void
t273_map_child(void *arg)
{
	static char level[MAX_SAVE_TOKEN_CHARS];

	t272_server();
	Q_strlcpy(level, (const char *)arg, sizeof(level));

	if (YQ2_SETJMP(abortframe) == 0)
	{
		SV_Map(false, level, false, false);
	}

	t_rearm_abortframe();
	printf("t273 state %d\n", (int)Com_ServerState());
	printf("t273 next \"%s\"\n", Cvar_VariableString("nextserver"));
}

TEST(sv_map_quote_or_line_break_refused)
{
	char out[8192];
	const char *bad[] = {
		"t273a.cin+t273b.pcx\";set t273mark 1;\"",
		"t273a.cin+t273b.pcx\nset t273mark 1\n",
	};
	int i;

	for (i = 0; i < 2; i++)
	{
		sd_run(t273_map_child, (void *)bad[i], out, sizeof(out));
		T_CHECK(strstr(out, "refused a level name with a quote or a line break") != NULL);
		T_CHECK(strstr(out, "t273 next \"\"") != NULL);
	}
}

/* A mapcmd with a quote and a record before it: refused by the reader's
   checking pass, so the record is not set and SV_InitGame does not run
   (the game's Init is not called). With SV_Map's refusal alone the
   record is set and SV_InitGame runs before SV_Map refuses the name.
   Mutant: the mapcmd check dropped from SV_ScanServerFile. */
TEST(sv_load_quote_in_mapcmd_sets_nothing)
{
	char out[8192], slot[] = "t273qk";
	const char *cmd = "t273a.cin+t273b.pcx\";set t273mark 1;\"";
	const char *recs[] = {"t273keep", "7", NULL};

	t273_write_ssv(slot, cmd, strlen(cmd), recs);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its map has a quote or a line break") != NULL);
	T_CHECK(strstr(out, va("t273 state %d", (int)ss_game)) != NULL);
	T_CHECK(strstr(out, "t273 keep \"\"") != NULL);
	T_CHECK(strstr(out, "t273 init 0") != NULL);
}

/* FIX273 security review I1: a record `nextdemo` = `set t273mark 1` and
   the mapcmd t273a.cin. Before, SV_Map copied nextdemo into nextserver,
   and the end of the cinematic ran `set t273mark 1` as the player's
   text (the review's proof test, here inverted). Now the record is
   refused, nothing is set and the cinematic never comes up. Mutant:
   nextserver and nextdemo dropped from Cvar_SavegameRefusal. */
TEST(sv_rev_nextdemo_record_refused)
{
	char out[8192], slot[] = "t273rev";
	const char *recs[] = {"nextdemo", "set t273mark 1", NULL};

	t273_write_ssv(slot, "t273a.cin", strlen("t273a.cin"), recs);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its cvar nextdemo holds console text") != NULL);
	T_CHECK(strstr(out, "t273 queued") == NULL);
	T_CHECK(strstr(out, "t273 mark \"\"") != NULL);
	T_CHECK(strstr(out, "t273 init 0") != NULL);
}

/* The same for a record `nextserver` = `set t273mark 1` (FIX274, from
   the FIX273 review). Green on the base. Mutant: Cvar_SavegameRefusal
   refusing nextdemo alone. */
TEST(sv_rev_nextserver_record_refused)
{
	char out[8192], slot[] = "t274rev";
	const char *recs[] = {"nextserver", "set t273mark 1", NULL};

	t273_write_ssv(slot, "t273a.cin", strlen("t273a.cin"), recs);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its cvar nextserver holds console text") != NULL);
	T_CHECK(strstr(out, "t273 queued") == NULL);
	T_CHECK(strstr(out, "t273 mark \"\"") != NULL);
	T_CHECK(strstr(out, "t273 init 0") != NULL);
}

/* A slot whose server.ssv is refused leaves save/current as it was:
   load used to copy the slot over save/current first and read the file
   there, so the slot's level files (here t274evil.sav) were left in
   save/current for the running game, and save/current's own were wiped
   (FIX274, from the FIX273 review). Red on the base (t274keep.sav is
   gone and t274evil.sav is there). Mutant: the check of the slot's
   server.ssv before SV_CopySaveGame dropped from SV_Loadgame_f. */
TEST(sv_load_refused_slot_leaves_current)
{
	char out[8192], slot[] = "t274bad";
	const char *recs[] = {"nextserver", "set t273mark 1", NULL};

	t273_write_ssv("current", "t273ok.pcx", strlen("t273ok.pcx"), NULL);
	sd_write("save/current/t274keep.sav", "keep\n");
	t273_write_ssv(slot, "t273ok.pcx", strlen("t273ok.pcx"), recs);
	sd_write("save/t274bad/t274evil.sav", "evil\n");
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "its cvar nextserver holds console text") != NULL);
	T_CHECK(strstr(out, va("t273 state %d", (int)ss_game)) != NULL);
	T_EQ_INT(sd_kind("save/current/t274keep.sav"), 'f');
	T_EQ_INT(sd_kind("save/current/t274evil.sav"), '-');
	unlink(va("%s/save/current/t274keep.sav", FS_Gamedir()));
}

/* A record naming no cvar that exists yet (as a game module's latched
   cvar before the module is loaded) still loads and is set, as before,
   twice over. Mutant: Cvar_SavegameRefusal refusing an unknown name. */
TEST(sv_load_unknown_cvar_record_kept)
{
	char out[8192], slot[] = "t273uk";
	const char *recs[] = {"t273keep", "6", "t273keep", "7", NULL};

	t273_write_ssv(slot, "t273ok.pcx", strlen("t273ok.pcx"), recs);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "refused") == NULL);
	T_CHECK(strstr(out, "t273 keep \"7\"") != NULL);
	T_CHECK(strstr(out, "t273 init 1") != NULL);
}

/* A valid save, a cinematic with a "*" prefix, a "+" chain and a record:
   it loads as on the base, the record is set, and the end of the
   cinematic queues only the next gamemap. Green on the base by design.
   Mutant: SV_Map refusing a "+" (an over-broad refusal; the cinematic
   never comes up). */
TEST(sv_load_valid_chain_kept)
{
	char out[8192], slot[] = "t273v";
	const char *cmd = "*t273a.cin+t273b.pcx";
	const char *recs[] = {"t273keep", "7", NULL};

	t273_write_ssv(slot, cmd, strlen(cmd), recs);
	t273_run(slot, out, sizeof(out));
	T_CHECK(strstr(out, "refused") == NULL);
	T_CHECK(strstr(out, va("t273 state %d", (int)ss_cinematic)) != NULL);
	T_CHECK(strstr(out, "t273 queued") != NULL);
	T_CHECK(strstr(out, "t273 keep \"7\"") != NULL);
	T_CHECK(strstr(out, "t273 mark \"\"") != NULL);
}

/* The writer's own file loads back unchanged: format compatibility of
   the FIX273 reader with SV_WriteServerFile. A running server, `save`
   (SV_WriteServerFile writes server.ssv), the cvars and the mapcmd
   changed, then `load` of the same slot. Pinned: every CVAR_LATCH cvar
   comes back as it was saved, at the writer's maxima (a 30-character
   name and a 126-character value, the longest SV_WriteServerFile
   writes), an empty value and `skill 3`, and svs.mapcmd and nextserver
   are the saved chain's. A reader that refuses or misreads a field the
   writer produces fails here. With arg non-NULL the load runs as in a
   fresh process (`q2ded +loadgame <slot>`, or any load before a map has
   run): skill is registered unlatched, as SV_Init registers it, since
   only the game adds CVAR_LATCH, when it loads. */
static void
t273_roundtrip_child(void *arg)
{
	static edict_t edicts[MAX_CLIENTS + 1];
	static gclient_t gc;
	char lib[MAX_OSPATH];
	char longname[31], longval[127];

	t272_server();

	/* SV_WriteServerFile saves the game only with a live player */
	memset(edicts, 0, sizeof(edicts));
	memset(&gc, 0, sizeof(gc));
	gc.ps.stats[STAT_HEALTH] = 100;
	edicts[1].client = &gc;
	ge->edicts = edicts;
	ge->num_edicts = MAX_CLIENTS + 1;
	ge->max_edicts = MAX_CLIENTS + 1;
	ge->apiversion = GAME_API_VERSION;
	ge->Init = sd_void;

	memset(longname, 0, sizeof(longname));
	memset(longname, 'n', sizeof(longname) - 1);
	memset(longval, 0, sizeof(longval));
	memset(longval, 'v', sizeof(longval) - 1);
	Cvar_FullSet("skill", "3", CVAR_LATCH);
	Cvar_FullSet("coop", "0", CVAR_LATCH);
	Cvar_FullSet(longname, longval, CVAR_LATCH);
	Cvar_FullSet("t273empty", "", CVAR_LATCH);
	Q_strlcpy(svs.mapcmd, "*t273a.cin$sp+t273b.pcx", sizeof(svs.mapcmd));

	/* save/current must exist for the save to copy it into the slot */
	sd_write("save/current/placeholder", "x");
	t272_exec("save t273rt");

	if (arg)
	{
		/* as SV_Init leaves it: Cvar_Get("skill", "1", 0) */
		Cvar_FullSet("skill", "1", 0);
	}
	else
	{
		Cvar_ForceSet("skill", "0");
	}

	Cvar_ForceSet(longname, "x");
	Cvar_ForceSet("t273empty", "y");
	Q_strlcpy(svs.mapcmd, "other", sizeof(svs.mapcmd));

	sd_path(lib, sizeof(lib), T273_LIB);
	t_gamelib_serve(lib, ge);
	t272_exec("load t273rt");
	printf("rt state %d\n", (int)Com_ServerState());
	printf("rt skill \"%s\"\n", Cvar_VariableString("skill"));
	printf("rt long %d\n", !strcmp(Cvar_VariableString(longname), longval));
	printf("rt empty \"%s\"\n", Cvar_VariableString("t273empty"));
	printf("rt mapcmd \"%s\"\n", svs.mapcmd);
	printf("rt next \"%s\"\n", Cvar_VariableString("nextserver"));
}

TEST(sv_load_writer_save_round_trips)
{
	char out[16384];

	sd_write(T273_LIB, "x");
	sd_run(t273_roundtrip_child, NULL, out, sizeof(out));
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T273_LIB)) == 0);
	T_CHECK(strstr(out, "refused") == NULL);
	T_CHECK(strstr(out, va("rt state %d", (int)ss_cinematic)) != NULL);
	T_CHECK(strstr(out, "rt skill \"3\"") != NULL);
	T_CHECK(strstr(out, "rt long 1") != NULL);
	T_CHECK(strstr(out, "rt empty \"\"") != NULL);
	T_CHECK(strstr(out, "rt mapcmd \"*t273a.cin$sp+t273b.pcx\"") != NULL);
	T_CHECK(strstr(out, "rt next \"gamemap \"t273b.pcx\"\"") != NULL);
}

/* FIX273 round-2 review N1: a genuine save loaded in a fresh process,
   where skill exists unlatched until the game loads, is not refused and
   skill comes back as saved. Red on fdb315b6 ("its cvar skill is not a
   latched cvar"). Mutant: Cvar_SavegameRefusal refusing an existing
   cvar without CVAR_LATCH again. */
TEST(sv_load_genuine_save_fresh_process)
{
	char out[16384], fresh[] = "fresh";

	sd_write(T273_LIB, "x");
	sd_run(t273_roundtrip_child, fresh, out, sizeof(out));
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T273_LIB)) == 0);
	T_CHECK(strstr(out, "refused") == NULL);
	T_CHECK(strstr(out, va("rt state %d", (int)ss_cinematic)) != NULL);
	T_CHECK(strstr(out, "rt skill \"3\"") != NULL);
	T_CHECK(strstr(out, "rt long 1") != NULL);
	T_CHECK(strstr(out, "rt mapcmd \"*t273a.cin$sp+t273b.pcx\"") != NULL);
}
