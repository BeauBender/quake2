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
 * The end of a level (FIX274). The game's own EndDMLevel and ExitLevel
 * (src/game/g_main.c, included whole) queue `gamemap "<name>"` with a
 * name out of a cvar, a map or a savegame, through the engine's
 * SV_GameAddCommandString, and Cbuf_Execute runs what was queued. At most
 * that one gamemap may run. Each case runs in a forked child, where
 * gamemap only prints its argument.
 *
 * =======================================================================
 */

#include "test.h"

/* sv_game.c; its header does not go with the game's */
void SV_GameAddCommandString(const char *text);

/* The program has these functions already. The variables it has already
   are not defined twice: the Makefile builds this file with -fcommon. */
#define Com_Printf t274_Com_Printf
#define GetGameAPI t274_GetGameAPI
#define Sys_Error t274_Sys_Error
#define Sys_GetRandomBytes t274_Sys_GetRandomBytes
#include "../../src/game/g_main.c"
#undef Com_Printf
#undef GetGameAPI
#undef Sys_Error
#undef Sys_GetRandomBytes

/* what g_main.c calls in the game's other files */
int debristhisframe, gibsthisframe;

void AI_SetSightClient(void) {}
void ClientBegin(edict_t *ent) {}
void ClientBeginServerFrame(edict_t *ent) {}
void ClientCommand(edict_t *ent) {}
qboolean ClientConnect(edict_t *ent, char *userinfo) { return false; }
void ClientDisconnect(edict_t *ent) {}
void ClientEndServerFrame(edict_t *ent) {}
void ClientThink(edict_t *ent, usercmd_t *cmd) {}
void ClientUserinfoChanged(edict_t *ent, char *userinfo) {}
qboolean G_BoundMotion(edict_t *ent) { return false; }
void G_RunEntity(edict_t *ent) {}
void InitGame(void) {}
void M_CheckGround(edict_t *ent) {}
void ReadGame(const char *filename) {}
void ReadLevel(const char *filename) {}
void SpawnEntities(const char *mapname, char *entities, const char *spawnpoint) {}
void WriteGame(const char *filename, qboolean autosave) {}
void WriteLevel(const char *filename) {}

edict_t *
G_Find(edict_t *from, int fieldofs, const char *match)
{
	return NULL;
}

edict_t *
G_Spawn(void)
{
	static edict_t ent;

	return &ent;
}

/* the line of player/hud.c that ExitLevel depends on */
void
BeginIntermission(const edict_t *targ)
{
	level.changemap = targ->map;
}

static void
t274_gamemap(void)
{
	printf("t274 gamemap %s\n", Cmd_Argv(1));
}

static void
t274_probe(void)
{
	printf("t274 probe\n");
}

static void
t274_echo(void)
{
	printf("t274 echo %s\n", Cmd_Argv(1));
}

typedef struct
{
	const char *maplist; /* sv_maplist, for the end of a deathmatch on q2dm2 */
	const char *map;     /* or the level.changemap of a map or a savegame */
	const char *next;    /* what someone else queues after the game */
} t274_level_t;

static void
t274_child(void *arg)
{
	static cvar_t flags, clients;
	const t274_level_t *l = arg;

	Cmd_RemoveCommand("gamemap");
	Cmd_AddCommand("gamemap", t274_gamemap);
	Cmd_AddCommand("t274_probe", t274_probe);
	Cmd_AddCommand("t274_echo", t274_echo);
	gi.AddCommandString = SV_GameAddCommandString;
	dmflags = &flags;
	maxclients = &clients;

	if (l->maplist)
	{
		sv_maplist = Cvar_Set("sv_maplist", l->maplist);
		strcpy(level.mapname, "q2dm2");
		EndDMLevel();
	}
	else
	{
		level.changemap = l->map;
	}

	ExitLevel();
	Cbuf_AddText(l->next ? l->next : "");
	Cbuf_Execute();
	printf("t274 end\n");
}

static void
t274_run(const t274_level_t *l, char *out, size_t n)
{
	T_EQ_INT(t_expect_exit(t274_child, (void *)l, out, n), 0);
	T_CHECK(strstr(out, "t274 end") != NULL);
}

/* An entry of the map list with a quote and a `;`: the game splits the
   list at spaces, commas and line ends only, and queues `gamemap
   "q";t274_probe;""`. Nothing of it runs. Held already by FIX160's rule.
   Mutant: SV_GameAddCommandString is Cbuf_AddText alone. */
TEST(gamemap_from_sv_maplist_adds_no_command)
{
	const t274_level_t l = {"q2dm2,q\";t274_probe;\""};
	char out[8192];

	t274_run(&l, out, sizeof(out));
	T_CHECK(strstr(out, "refused command text") != NULL);
	T_CHECK(strstr(out, "t274 gamemap") == NULL);
	T_CHECK(strstr(out, "t274 probe") == NULL);
}

/* The same in level.changemap, which a level .sav or the map key of a
   target_changelevel gives, and a line break there. Held already by
   FIX160's rule. Mutants: the same; the line break allowed. */
TEST(gamemap_from_changemap_adds_no_command)
{
	const t274_level_t l[] = {
		{NULL, "base2\";t274_probe;\""},
		{NULL, "base2\nt274_probe\n"},
	};
	char out[8192];
	int i;

	for (i = 0; i < 2; i++)
	{
		t274_run(&l[i], out, sizeof(out));
		T_CHECK(strstr(out, "refused command text") != NULL);
		T_CHECK(strstr(out, "t274 gamemap") == NULL);
		T_CHECK(strstr(out, "t274 probe") == NULL);
	}
}

/* A level.changemap of 250 characters: ExitLevel's 256 bytes end inside
   the name, so its text has one quote and no line end. The text queued
   next was read on from there, its own quotes turned round, and the `;`
   inside them started t274_probe. The same with a name that holds two
   quotes, three with the one before it. Red before: the probe runs.
   Mutants: an unmatched quote allowed; only a single quote refused (the
   second name). */
TEST(gamemap_cut_name_leaves_the_next_text_whole)
{
	const char *starts[] = {"", "x\" \""};
	char out[8192], name[251];
	const t274_level_t l = {NULL, name, "t274_echo \"a;t274_probe;b\"\n"};
	int i;

	for (i = 0; i < 2; i++)
	{
		memset(name, 'a', sizeof(name) - 1);
		name[sizeof(name) - 1] = 0;
		memcpy(name, starts[i], strlen(starts[i]));
		t274_run(&l, out, sizeof(out));
		T_CHECK(strstr(out, "refused command text with an unmatched quote") != NULL);
		T_CHECK(strstr(out, "t274 probe") == NULL);
		T_CHECK(strstr(out, "t274 echo a;t274_probe;b\n") != NULL);
	}
}

/* What valid games send goes through as it is: the next entry of a map
   list, the first one after the last, a spawnpoint, a chain, the
   end-of-unit `*` and the longest name that gamemap takes. Green before,
   by design. Mutants: any quote refused; `$`, `+` or `*` refused; a text
   of 64 characters or more refused. */
TEST(gamemap_valid_names_go_through)
{
	const struct
	{
		t274_level_t level;
		const char *map;
	} cases[] = {
		{{"q2dm1 q2dm2,q2dm3"}, "q2dm3"},
		{{"q2dm1,q2dm2"}, "q2dm1"},
		{{NULL, "base2$base1"}, "base2$base1"},
		{{NULL, "eou1_.cin+*bunk1$start"}, "eou1_.cin+*bunk1$start"},
		{{NULL, "victory.pcx"}, "victory.pcx"},
		{{NULL, "a-name-of-63-characters-is-the-longest-one-that-gamemap-accepts"},
			"a-name-of-63-characters-is-the-longest-one-that-gamemap-accepts"},
	};
	char out[8192];
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		t274_run(&cases[i].level, out, sizeof(out));
		T_CHECK(strstr(out, va("t274 gamemap %s\n", cases[i].map)) != NULL);
		T_CHECK(strstr(out, "refused") == NULL);
	}
}
