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
 * `load current` (FIX271): SV_Loadgame_f ends in
 * SV_CopySaveGame(<slot>, "current"), so for the slot `current` the source
 * and the destination are one directory. The copy wiped the destination
 * first, which deleted the save it was about to read. SV_Loadgame_f itself
 * is not run here, since it reads the file, which needs a real save; the
 * call it makes is.
 *
 * =======================================================================
 */

#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"

static void
lc_path(char *out, size_t n, const char *rel)
{
	snprintf(out, n, "%s/%s", FS_Gamedir(), rel);
}

static void
lc_write(const char *rel, const char *text)
{
	char path[MAX_OSPATH];
	FILE *f;

	lc_path(path, sizeof(path), rel);
	FS_CreatePath(path);
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fputs(text, f);
	fclose(f);
}

static int
lc_exists(const char *rel)
{
	char path[MAX_OSPATH];
	struct stat st;

	lc_path(path, sizeof(path), rel);
	return stat(path, &st) == 0;
}

/* `load current` and `load Current`. SV_Loadgame_f copies a slot only when
   save/<slot>/server.ssv exists, so the `Current` leg runs only where it
   does: a volume that ignores case (the macOS default), where it names the
   same directory. On a case-sensitive volume `Current` is no slot, the real
   command never reaches the copy, and the leg is skipped. Either way
   save/current/server.ssv stays. Mutant: the same-slot check removed from
   SV_CopySaveGame (SV_WipeSavegame(dst) deletes the source first). */
TEST(sv_load_current_keeps_the_save)
{
	char a[] = "current", b[] = "Current", dst[] = "current";

	lc_write("save/current/server.ssv", "server\n");
	lc_write("save/current/game.ssv", "game\n");

	T_CHECK(SV_CopySaveGame(a, dst));
	T_CHECK(lc_exists("save/current/server.ssv"));
	T_CHECK(lc_exists("save/current/game.ssv"));

	if (lc_exists("save/Current/server.ssv"))
	{
		T_CHECK(SV_CopySaveGame(b, dst));
		T_CHECK(lc_exists("save/current/server.ssv"));
		T_CHECK(lc_exists("save/current/game.ssv"));
	}
}
