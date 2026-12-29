/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * =======================================================================
 *
 * TASK299: a map command that cannot make the save directory (a regular
 * file where "save" goes) must leave the running game as it was. SV_Map_f
 * used to set ss_dead and wipe the current savegame before SV_GameMap_f
 * refused, so the old level kept running while the server reported
 * ss_dead (save, serverrecord and the broadcasts then refused). The same
 * file holds the serverrecord and save cases (a file where "demos" or
 * "save/<slot>" goes). Each runs in a forked child like
 * test_mkdir_nonfatal.c; it is a file of its own because server.h and
 * client.h cannot be included together.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"

static void
map_child(void *arg)
{
	char cmd[] = "map t_299r.pcx";

	(void)arg;
	sv.state = ss_game;
	Cmd_ExecuteString(cmd);
	printf("state=%d\n", (int)sv.state);
}

TEST(map_save_held_by_a_file_keeps_the_game)
{
	char out[4096];
	char want[32];
	char path[MAX_OSPATH];
	FILE *f;
	int status;

	FS_BuildGameSpecificSearchPath("t_299r");
	Com_sprintf(path, sizeof(path), "%s/save", FS_Gamedir());
	Sys_Remove(path);
	FS_CreatePath(path);
	f = fopen(path, "w");
	T_REQUIRE(f != NULL);
	fclose(f);

	status = t_expect_exit(map_child, NULL, out, sizeof(out));

	if (status != 0)
	{
		printf("%s", out);
	}

	T_EQ_INT(status, 0);

	if (!strstr(out, "map: cannot make the save directory"))
	{
		t_fail(__FILE__, __LINE__, "child lacks the message; it said:\n%s", out);
	}

	snprintf(want, sizeof(want), "state=%d", (int)ss_game);

	if (!strstr(out, want))
	{
		t_fail(__FILE__, __LINE__, "the game state changed; child said:\n%s", out);
	}

	Sys_Remove(path);
	FS_BuildGameSpecificSearchPath("");
}

extern char fs_gamedir[MAX_OSPATH];

TEST(map_with_dots_in_the_write_dir_makes_the_save_dir)
{
	char out[4096];
	char old[MAX_OSPATH];
	char path[MAX_OSPATH];
	struct stat st;
	int status;

	Q_strlcpy(old, fs_gamedir, sizeof(old));
	Com_sprintf(path, sizeof(path), "%s/t299dots/Quake II..v8/baseq2", t_tmpdir());
	FS_CreatePath(va("%s/x", path));
	Q_strlcpy(fs_gamedir, path, sizeof(fs_gamedir));

	status = t_expect_exit(map_child, NULL, out, sizeof(out));
	/* past the save directory the map goes on to load the game, which has no
	   module in this suite and ends the child; the status is not the point */
	(void)status;

	if (strstr(out, "map: cannot make the save directory") ||
		strstr(out, "refusing to create"))
	{
		t_fail(__FILE__, __LINE__, "child refused a dotted dir; it said:\n%s", out);
	}

	Com_sprintf(path, sizeof(path), "%s/save", fs_gamedir);
	T_CHECK(stat(path, &st) == 0 && S_ISDIR(st.st_mode));
	Q_strlcpy(fs_gamedir, old, sizeof(fs_gamedir));
}

static void
record_child(void *arg)
{
	char cmd[] = "serverrecord t_299d";

	(void)arg;
	sv.state = ss_game;
	Cmd_ExecuteString(cmd);
	printf("alive\n");
}

TEST(serverrecord_demos_held_by_a_file_keeps_running)
{
	char out[4096];
	char path[MAX_OSPATH];
	FILE *f;
	int status;

	FS_BuildGameSpecificSearchPath("t_299d");
	Com_sprintf(path, sizeof(path), "%s/demos", FS_Gamedir());
	Sys_Remove(path);
	FS_CreatePath(path);
	f = fopen(path, "w");
	T_REQUIRE(f != NULL);
	fclose(f);

	status = t_expect_exit(record_child, NULL, out, sizeof(out));

	if (status != 0)
	{
		printf("%s", out);
	}

	T_EQ_INT(status, 0);

	if (!strstr(out, "ERROR: couldn't make the directory."))
	{
		t_fail(__FILE__, __LINE__, "child lacks the message; it said:\n%s", out);
	}

	if (strstr(out, "Couldn't create dir"))
	{
		t_fail(__FILE__, __LINE__, "the fatal path ran; child said:\n%s", out);
	}

	if (!strstr(out, "alive"))
	{
		t_fail(__FILE__, __LINE__, "child did not carry on:\n%s", out);
	}

	Sys_Remove(path);
	FS_BuildGameSpecificSearchPath("");
}

static void
save_level(const char *filename)
{
	FILE *f = fopen(filename, "wb");

	T_REQUIRE(f != NULL);
	fclose(f);
}

static void
save_game(const char *filename, qboolean autosave)
{
	(void)autosave;
	save_level(filename);
}

static void
save_child(void *arg)
{
	char cmd[] = "save t_299s";
	static game_export_t fake;

	(void)arg;
	/* the engine writes the game state through the game module */
	memset(&fake, 0, sizeof(fake));
	fake.WriteGame = save_game;
	fake.WriteLevel = save_level;
	ge = &fake;
	/* more than one client: the single player health check is skipped */
	maxclients = Cvar_FullSet("maxclients", "2", CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_FullSet("deathmatch", "0", CVAR_SERVERINFO | CVAR_LATCH);
	sv.state = ss_game;
	Cmd_ExecuteString(cmd);
	printf("alive\n");
}

TEST(save_slot_held_by_a_file_keeps_running)
{
	char out[4096];
	char path[MAX_OSPATH];
	FILE *f;
	int status;

	FS_BuildGameSpecificSearchPath("t_299s");
	Com_sprintf(path, sizeof(path), "%s/save/t_299s", FS_Gamedir());
	Sys_Remove(path);
	FS_CreatePath(path);
	f = fopen(path, "w");
	T_REQUIRE(f != NULL);
	fclose(f);

	status = t_expect_exit(save_child, NULL, out, sizeof(out));

	if (status != 0)
	{
		printf("%s", out);
	}

	T_EQ_INT(status, 0);

	if (!strstr(out, "The save was not made: save/t_299s: File exists."))
	{
		t_fail(__FILE__, __LINE__, "child lacks the message; it said:\n%s", out);
	}

	if (strstr(out, "Couldn't create dir"))
	{
		t_fail(__FILE__, __LINE__, "the fatal path ran; child said:\n%s", out);
	}

	if (!strstr(out, "alive"))
	{
		t_fail(__FILE__, __LINE__, "child did not carry on:\n%s", out);
	}

	Sys_Remove(path);
	FS_BuildGameSpecificSearchPath("");
}
