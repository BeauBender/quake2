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
 * The client's "begin" (SV_Begin_f in src/server/sv_user.c), reached
 * through the public SV_ExecuteUserCommand with a fake client and a fake
 * game (FIX28 H7): a connected client with the current spawn count
 * begins exactly once; a client that has already begun is refused, and
 * the game's ClientBegin is not run again.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/server/header/server.h"

static byte msgbuf[MAX_MSGLEN];
static client_t clients[2];
static edict_t edicts[4];
static game_export_t fake_ge;
static int begins;

static client_t *saved_clients;
static game_export_t *saved_ge;
static client_t *saved_sv_client;
static int saved_spawncount;

static void
fake_client_begin(edict_t *ent)
{
	begins++;
}

static void
setup(void)
{
	saved_clients = svs.clients;
	saved_ge = ge;
	saved_sv_client = sv_client;
	saved_spawncount = svs.spawncount;

	memset(clients, 0, sizeof(clients));
	memset(&fake_ge, 0, sizeof(fake_ge));
	fake_ge.edicts = edicts;
	fake_ge.edict_size = sizeof(edicts[0]);
	fake_ge.ClientBegin = fake_client_begin;
	ge = &fake_ge;
	svs.clients = clients;
	svs.spawncount = 77;
	sv_client = &clients[0];
	SZ_Init(&sv_client->netchan.message, msgbuf, sizeof(msgbuf));
	begins = 0;
}

static void
teardown(void)
{
	svs.clients = saved_clients;
	ge = saved_ge;
	sv_client = saved_sv_client;
	svs.spawncount = saved_spawncount;
}

static void
run(const char *cmd)
{
	char buf[64];

	Q_strlcpy(buf, cmd, sizeof(buf));
	t_console_reset();
	SV_ExecuteUserCommand(buf);
}

/* The stock sequence: connected, then begin with the spawn count. */
TEST(sv_begin_once_from_connected)
{
	setup();

	sv_client->state = cs_connected;
	run("begin 77");
	T_EQ_INT(begins, 1);
	T_EQ_INT(sv_client->state, cs_spawned);

	teardown();
}

/* A second begin while spawned is refused: the game's ClientBegin runs
   once, and the client stays spawned. */
TEST(sv_begin_while_spawned_refused)
{
	setup();

	sv_client->state = cs_connected;
	run("begin 77");
	T_EQ_INT(begins, 1);

	run("begin 77");
	T_EQ_INT(begins, 1);
	T_EQ_INT(sv_client->state, cs_spawned);
	T_CONSOLE_HAS("already spawned");

	teardown();
}

/* A begin before the client is connected (a free or zombie slot) is
   refused too. */
TEST(sv_begin_while_not_connected_refused)
{
	setup();

	sv_client->state = cs_zombie;
	run("begin 77");
	T_EQ_INT(begins, 0);
	T_EQ_INT(sv_client->state, cs_zombie);

	teardown();
}

/* After a map change the server puts the spawned client back to
   connected (SV_SpawnServer): the next begin with the new spawn count
   begins it again, once. */
TEST(sv_begin_again_after_map_change)
{
	setup();

	sv_client->state = cs_connected;
	run("begin 77");
	T_EQ_INT(begins, 1);

	svs.spawncount = 78;
	sv_client->state = cs_connected;
	run("begin 78");
	T_EQ_INT(begins, 2);
	T_EQ_INT(sv_client->state, cs_spawned);

	teardown();
}
