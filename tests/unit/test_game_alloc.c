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
 * The game's edict allocation (FIX437, holding FIX288): InitAllocations of
 * src/game/savegame/savegame.c, included whole, with a stand-in for the
 * engine's allocator that records the size and hands out nothing, so no
 * value of maxentities asks this test for memory. The rest of the file,
 * and the tables that name every function of the game, are left out of the
 * test binary by the linker (TEST_LDFLAGS). And its writes: one that fails
 * leaves no file (FIX554).
 *
 * =======================================================================
 */

#include <math.h>
#include <unistd.h>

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

/* One InitAllocations: what it allocates, keeps and writes back. */
static void
a_run(float clients, float entities, int want_clients, int want_edicts,
		const char *set)
{
	const volatile float c = clients, e = entities; /* converted when it runs */

	a_clients.value = c;
	a_entities.value = e;
	a_calls = 0;
	a_set[0] = '\0';
	InitAllocations();

	T_EQ_INT(a_calls, 2);           /* the edicts, then the clients */
	T_EQ_INT(a_asked[0], want_edicts * (long long)sizeof(edict_t));
	T_EQ_INT(a_asked[1], want_clients * (long long)sizeof(gclient_t));
	T_EQ_INT(game.maxentities, want_edicts);
	T_EQ_INT(globals.max_edicts, want_edicts);
	T_EQ_INT(game.maxclients, want_clients);
	T_EQ_INT(globals.num_edicts, want_clients + 1);
	T_EQ_STR(a_set, set);
}

static void
a_setup(void)
{
	gi.TagMalloc = a_malloc;
	gi.cvar_forceset = a_forceset;
	maxclients = &a_clients;
	maxentities = &a_entities;
}

TEST(game_alloc_bounds_maxentities)
{
	/* the cvar, the edicts allocated for one player, and the value
	   written back when it is not the one asked for */
	static const struct { float value; int edicts; const char *set; } cases[] = {
		{ NAN, 2, "maxentities 2" },
		{ -INFINITY, 2, "maxentities 2" },
		{ -1e30f, 2, "maxentities 2" },
		{ -2147483648.0f, 2, "maxentities 2" },
		{ -5, 2, "maxentities 2" },
		{ -0.5f, 2, "maxentities 2" },
		{ 0, 2, "maxentities 2" },
		{ 1.5f, 2, "maxentities 2" },
		{ 2, 2, "" },
		{ 1024, 1024, "" },
		{ 1024.75f, 1024, "" },
		{ 32768, 32768, "" },
		{ 32768.5f, 32768, "maxentities 32768" },
		{ 32769, 32768, "maxentities 32768" },
		{ 2147483520.0f, 32768, "maxentities 32768" },  /* the largest int a float holds */
		{ 2147483648.0f, 32768, "maxentities 32768" },  /* INT_MAX as a cvar's float */
		{ 1e30f, 32768, "maxentities 32768" },
		{ INFINITY, 32768, "maxentities 32768" },
	};
	size_t i;

	a_setup();

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		a_run(1, cases[i].value, 1, cases[i].edicts, cases[i].set);
	}
}

/* The same for maxclients, with 1024 entities: the clients and the world
   fit into the entities. */
TEST(game_alloc_bounds_maxclients)
{
	a_setup();

	a_run(NAN, 1024, 1, 1024, "maxclients 1");
	a_run(-INFINITY, 1024, 1, 1024, "maxclients 1");
	a_run(0.5f, 1024, 1, 1024, "maxclients 1");
	a_run(1, 1024, 1, 1024, "");
	a_run(3.5f, 1024, 3, 1024, "");
	a_run(256, 1024, 256, 1024, "");
	a_run(32767, 32768, 32767, 32768, "");
	/* a_set keeps the last value written back */
	a_run(32768, 32768, 32767, 32768, "maxclients 32767");
	a_run(2147483648.0f, 32768, 32767, 32768, "maxclients 32767");
	a_run(INFINITY, 32768, 32767, 32768, "maxclients 32767");
}

#ifdef __APPLE__ /* funopen */
static int a_writes;
static char a_said[256];

static int
a_full_once(void *cookie, const char *buf, int n)
{
	if (a_writes++ == 0)
	{
		errno = ENOSPC;
		return -1;
	}

	return n;
}

static void
a_dprintf(const char *fmt, ...)
{
	va_list args;

	va_start(args, fmt);
	vsnprintf(a_said, sizeof(a_said), fmt, args);
	va_end(args);
}

/* The disk is full for one write alone, and the close finds nothing wrong: the
   file is cut all the same, so nothing more goes into it and it does not stay
   (FIX554). Mutant: EndWrite asks only the close. */
TEST(game_write_that_fails_once_is_no_file)
{
	char path[MAX_OSPATH];
	FILE *f = funopen(NULL, NULL, a_full_once, NULL, NULL);

	T_REQUIRE(f != NULL);
	setvbuf(f, NULL, _IONBF, 0);
	gi.dprintf = a_dprintf;
	snprintf(path, sizeof(path), "%s/a.sav", t_tmpdir());
	t_write_file("a.sav", "cut", 3);
	T_EQ_INT(access(path, F_OK), 0);
	sg_fwrite("a", 1, f);
	sg_fwrite("b", 1, f);
	EndWrite(f, path);
	T_EQ_INT(a_writes, 1);
	T_CHECK(access(path, F_OK) != 0);
	T_CHECK(strstr(a_said, "Couldn't write ") && strstr(a_said, ": No space left on device\n"));
}
#endif
