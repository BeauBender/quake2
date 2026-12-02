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
 * The gamemap a game queues at the end of a level runs as one command,
 * whatever the level name holds (FIX274). The game's own EndDMLevel and
 * ExitLevel (src/game/g_main.c, run by test_gamemap_game.c) build the
 * text and hand it to the engine's import, SV_GameAddCommandString;
 * Cbuf_Execute then runs what was queued. Each case runs in a forked
 * child, where the gamemap command is a probe that prints its argument.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/server/header/server.h"

/* test_gamemap_game.c */
void t274_game_exit(const char *maplist, const char *mapname,
		const char *changemap, void (*add)(const char *),
		cvar_t *(*cvar)(const char *, const char *, int));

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

/* What a case gives the child: the map list and the current level for
   EndDMLevel, or a level.changemap as a level .sav restores it; and text
   queued after the game's, as anyone may queue it in the same frame. */
typedef struct
{
	const char *maplist;
	const char *mapname;
	const char *changemap;
	const char *after;
} t274_case_t;

static void
t274_child(void *arg)
{
	const t274_case_t *c = arg;

	Cmd_RemoveCommand("gamemap");
	Cmd_AddCommand("gamemap", t274_gamemap);
	Cmd_AddCommand("t274_probe", t274_probe);
	Cmd_AddCommand("t274_echo", t274_echo);

	if (c->maplist)
	{
		/* as a server.ssv record sets it before the game loads */
		Cvar_ForceSet("sv_maplist", (char *)c->maplist);
	}

	t274_game_exit(c->maplist, c->mapname, c->changemap,
			SV_GameAddCommandString, Cvar_Get);

	if (c->after)
	{
		Cbuf_AddText(c->after);
	}

	Cbuf_Execute();
	printf("t274 done\n");
}

static void
t274_run(const t274_case_t *c, char *out, size_t n)
{
	int status = t_expect_exit(t274_child, (void *)c, out, n);

	if (status != 0)
	{
		printf("%s", out);
	}

	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "t274 done") != NULL);
}

/* The route the FIX273 review proved: a map list entry
   `q";t274_probe;"`, which EndDMLevel's split keeps whole, and ExitLevel
   queues as `gamemap "q";t274_probe;""`. Refused whole: neither the
   gamemap nor the probe runs. Green on the base (FIX160's rule).
   Mutant: SV_GameAddCommandString is a bare Cbuf_AddText (the probe
   runs). */
TEST(gamemap_sv_maplist_route_runs_one_command)
{
	char out[8192];
	t274_case_t c = {"q2dm1 q\";t274_probe;\"", "q2dm1", NULL, NULL};

	t274_run(&c, out, sizeof(out));
	T_CHECK(strstr(out, "refused command text") != NULL);
	T_CHECK(strstr(out, "t274 probe") == NULL);
	T_CHECK(strstr(out, "t274 gamemap") == NULL);
}

/* level.changemap as a crafted level .sav restores it (or an entity map
   field): a quote and ';', and a line break. Each is refused whole.
   Green on the base (FIX160's rule). Mutant: as above. */
TEST(gamemap_changemap_quote_runs_one_command)
{
	char out[8192];
	t274_case_t q = {NULL, NULL, "base2\";t274_probe;\"", NULL};
	t274_case_t n = {NULL, NULL, "base2\nt274_probe\n", NULL};

	t274_run(&q, out, sizeof(out));
	T_CHECK(strstr(out, "refused command text") != NULL);
	T_CHECK(strstr(out, "t274 probe") == NULL);
	T_CHECK(strstr(out, "t274 gamemap") == NULL);

	t274_run(&n, out, sizeof(out));
	T_CHECK(strstr(out, "refused command text") != NULL);
	T_CHECK(strstr(out, "t274 probe") == NULL);
	T_CHECK(strstr(out, "t274 gamemap") == NULL);
}

/* A level.changemap of 250 bytes: ExitLevel's 256-byte buffer cuts the
   text after `gamemap "<246 bytes>`, so it has one quote and no line
   end. Queued, it joined the next text queued, `t274_echo
   "a;t274_probe;b"`, with its quotes flipped: the ';' inside them split
   the line and t274_probe ran. Now the game's text is refused (an odd
   count of quotes) and the next text runs as it was written. Red on the
   base (the probe runs). Mutant: the odd-quote clause dropped from
   SV_GameAddCommandString. */
TEST(gamemap_cut_changemap_leaves_next_text_whole)
{
	char out[8192], name[251];
	t274_case_t c = {NULL, NULL, name, "t274_echo \"a;t274_probe;b\"\n"};

	memset(name, 'a', sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';
	t274_run(&c, out, sizeof(out));
	T_CHECK(strstr(out, "refused command text") != NULL);
	T_CHECK(strstr(out, "t274 probe") == NULL);
	T_CHECK(strstr(out, "t274 echo a;t274_probe;b") != NULL);
}

/* Valid names keep working: the next entry of a DM map list (space and
   comma separated), a `$` spawn point, a `+` chain and a `*` prefix each
   queue one gamemap with the name unchanged. Green on the base by
   design. Mutant: SV_GameAddCommandString refusing any text with a
   quote (an over-broad rule; no gamemap runs). */
TEST(gamemap_valid_names_kept)
{
	char out[8192];
	t274_case_t dm = {"q2dm1,q2dm2 q2dm3", "q2dm2", NULL, NULL};
	const char *names[] = {"base2$spawn", "victory.pcx+base1", "*base1",
		"tram.cin+jail_e3$start"};
	int i;

	t274_run(&dm, out, sizeof(out));
	T_CHECK(strstr(out, "t274 gamemap q2dm3\n") != NULL);
	T_CHECK(strstr(out, "refused") == NULL);

	for (i = 0; i < 4; i++)
	{
		t274_case_t c = {NULL, NULL, names[i], NULL};

		t274_run(&c, out, sizeof(out));
		T_CHECK(strstr(out, va("t274 gamemap %s\n", names[i])) != NULL);
		T_CHECK(strstr(out, "refused") == NULL);
	}
}
