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
 * The game's edict allocation (FIX437, holding FIX288): InitAllocations of
 * src/game/savegame/savegame.c, included whole, with a stand-in for the
 * engine's allocator that records the size and hands out nothing, so no
 * value of maxentities asks this test for memory. The rest of the file,
 * and the tables that name every function of the game, are left out of the
 * test binary by the linker (TEST_LDFLAGS).
 *
 * =======================================================================
 */

#include <limits.h>

#include "test.h"

/* the names the server and other test files define too */
#define gi alloc_gi
#define game alloc_game
#define maxclients alloc_maxclients
#define InitGame alloc_InitGame
#define ReadGame alloc_ReadGame
#define WriteGame alloc_WriteGame
#define ReadLevel alloc_ReadLevel
#define WriteLevel alloc_WriteLevel

#include "../../src/game/savegame/savegame.c"

game_import_t gi;
game_locals_t game;
game_export_t globals;
edict_t *g_edicts;
cvar_t *maxclients, *maxentities;

static cvar_t a_clients, a_entities;
static int a_asked[4], a_calls;         /* the sizes asked for */
static char a_set[64];                  /* the value written back */
static edict_t a_edict;

static void *
a_malloc(int size, int tag)
{
	T_EQ_INT(tag, TAG_GAME);

	if (a_calls < 4)
	{
		a_asked[a_calls] = size;
	}

	a_calls++;
	return &a_edict;
}

static cvar_t *
a_forceset(const char *name, const char *value)
{
	Com_sprintf(a_set, sizeof(a_set), "%s %s", name, value);
	return NULL;
}

TEST(game_alloc_bounds_maxentities)
{
	/* the cvar, the edicts allocated for one player, and the value
	   written back when it is not the one asked for */
	static const struct { float value; int edicts; const char *set; } cases[] = {
		{ 0, 2, "maxentities 2" },
		{ -5, 2, "maxentities 2" },
		{ 1024, 1024, "" },
		{ 32768, 32768, "" },
		{ 32769, 32768, "maxentities 32768" },
		{ 2147483520.0f, 32768, "maxentities 32768" },  /* the largest int a float holds */
#if defined(__aarch64__) && !defined(T_UBSAN)
		/* INT_MAX is 2^31 as a cvar's float. C leaves its conversion to
		   int undefined, which UBSan reports in InitAllocations; arm64
		   gives INT_MAX. */
		{ (float)INT_MAX, 32768, "maxentities 32768" },
#endif
	};
	size_t i;

	gi.TagMalloc = a_malloc;
	gi.cvar_forceset = a_forceset;
	maxclients = &a_clients;
	maxentities = &a_entities;
	a_clients.value = 1;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		const volatile float value = cases[i].value;    /* converted when it runs */

		a_entities.value = value;
		a_calls = 0;
		a_set[0] = '\0';
		InitAllocations();

		T_EQ_INT(a_calls, 2);           /* the edicts, then the clients */
		T_EQ_INT(a_asked[0], cases[i].edicts * (long long)sizeof(edict_t));
		T_EQ_INT(a_asked[1], sizeof(gclient_t));
		T_EQ_INT(game.maxentities, cases[i].edicts);
		T_EQ_INT(globals.max_edicts, cases[i].edicts);
		T_EQ_STR(a_set, cases[i].set);
	}
}
