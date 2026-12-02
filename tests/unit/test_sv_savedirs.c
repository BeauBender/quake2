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
samecopy_child(void *arg)
{
	char *slot = arg, name[] = "current";

	/* `load <slot>` ends in SV_CopySaveGame(<slot>, "current") */
	T_CHECK(SV_CopySaveGame(slot, name));
}

/* `load current` and `load CURRENT` copy a slot onto itself where the
   volume folds case: the files stay for SV_ReadServerFile. Where it does
   not, CURRENT is another slot (absent here) and the copy reports and
   stops, leaving save/current alone. SV_Loadgame_f itself is not run: it
   reads the file, which needs a real save. Mutants: the same-slot check
   removed from SV_CopySaveGame (the source is wiped as the destination
   and server.ssv is gone); the identity check replaced by strcmp (the
   case variant wipes save/current on a folding volume). */
TEST(sv_copysave_same_slot_keeps_the_save)
{
	char out[8192], a[] = "current", b[] = "CURRENT", probe[MAX_OSPATH];
	struct stat st;

	sd_write("save/current/server.ssv", "server\n");
	sd_write("save/current/game.ssv", "game\n");
	sd_run(samecopy_child, a, out, sizeof(out));
	T_EQ_INT(sd_kind("save/current/server.ssv"), (int)'f');
	T_EQ_INT(sd_kind("save/current/game.ssv"), (int)'f');

	/* does this volume fold case? */
	sd_path(probe, sizeof(probe), "save/CURRENT");

	if (stat(probe, &st) == 0)
	{
		sd_run(samecopy_child, b, out, sizeof(out));
	}
	else
	{
		(void)t_expect_exit(samecopy_child, b, out, sizeof(out));
	}

	T_EQ_INT(sd_kind("save/current/server.ssv"), (int)'f');
	T_EQ_INT(sd_kind("save/current/game.ssv"), (int)'f');
}

static void
copy2_child(void *arg)
{
	char **names = arg;

	T_CHECK(SV_CopySaveGame(names[0], names[1]));
}

static char *
slurp(const char *rel, char *buf, size_t n)
{
	char path[MAX_OSPATH];
	FILE *f;
	size_t l;

	sd_path(path, sizeof(path), rel);
	buf[0] = 0;
	f = fopen(path, "rb");

	if (f)
	{
		l = fread(buf, 1, n - 1, f);
		buf[l] = 0;
		fclose(f);
	}

	return buf;
}

/* Two different slots still copy: b gets a's files. Mutant: the identity
   check answering true for any two existing slots (a guard that is too
   broad) leaves b as it was. */
TEST(sv_copysave_distinct_slots_still_copy)
{
	char out[8192], buf[64], a[] = "t271a", b[] = "t271b";
	char *names[2] = { a, b };

	sd_write("save/t271a/server.ssv", "from a\n");
	sd_write("save/t271a/game.ssv", "game a\n");
	sd_write("save/t271b/server.ssv", "old b\n");
	sd_run(copy2_child, names, out, sizeof(out));
	T_CHECK(strcmp(slurp("save/t271b/server.ssv", buf, sizeof(buf)),
				"from a\n") == 0);
	T_CHECK(strcmp(slurp("save/t271a/server.ssv", buf, sizeof(buf)),
				"from a\n") == 0);
}

/* A link to a slot is that slot: copying it onto its target keeps the
   target. Mutants: the identity check replaced by Q_stricmp, and by
   strcmp (the names differ, save/current is wiped, server.ssv is gone). */
TEST(sv_copysave_symlink_is_same_slot)
{
	char out[8192], l[] = "t271l", c[] = "current", link[MAX_OSPATH];
	char *names[2] = { l, c };

	sd_write("save/current/server.ssv", "server\n");
	sd_write("save/current/game.ssv", "game\n");
	sd_path(link, sizeof(link), "save/t271l");
	unlink(link);
	T_REQUIRE(symlink("current", link) == 0);
	sd_run(copy2_child, names, out, sizeof(out));
	T_EQ_INT(sd_kind("save/current/server.ssv"), (int)'f');
	T_EQ_INT(sd_kind("save/current/game.ssv"), (int)'f');
	unlink(link);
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
