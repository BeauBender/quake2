/*
 * Copyright (C) 2026 Yamagi Quake II contributors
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
 * ss_dead (save, serverrecord and the broadcasts then refused). The case
 * runs in a forked child like test_mkdir_nonfatal.c; it is a file of its
 * own because server.h and client.h cannot be included together.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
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
