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
 * Server side of downloads (SV_BeginDownload_f and SV_NextDownload_f in
 * src/server/sv_user.c), reached through the public
 * SV_ExecuteUserCommand with a fake client: a negative resume offset is
 * refused, and the read position stays inside the loaded file. Run under
 * ASAN, an out-of-bounds read of the file buffer fails the test.
 *
 * =======================================================================
 */

#include <limits.h>

#include "test.h"
#include "../../src/server/header/server.h"

#define DL_NAME "models/t66/blob.bin"
#define DL_SIZE 3000

static byte msgbuf[MAX_MSGLEN];
static client_t clients[2];
static edict_t edicts[4];
static game_export_t fake_ge;

static client_t *saved_clients;
static game_export_t *saved_ge;
static client_t *saved_sv_client;

static void
setup(void)
{
	static byte blob[DL_SIZE];
	size_t i;

	for (i = 0; i < sizeof(blob); i++)
	{
		blob[i] = (byte)(i * 7 + 1);
	}

	t_write_file("data/baseq2/" DL_NAME, blob, sizeof(blob));

	saved_clients = svs.clients;
	saved_ge = ge;
	saved_sv_client = sv_client;

	memset(clients, 0, sizeof(clients));
	memset(&fake_ge, 0, sizeof(fake_ge));
	fake_ge.edicts = edicts;
	fake_ge.edict_size = sizeof(edicts[0]);
	ge = &fake_ge;
	svs.clients = clients;
	sv_client = &clients[0];
	SZ_Init(&sv_client->netchan.message, msgbuf, sizeof(msgbuf));
}

static void
teardown(void)
{
	if (clients[0].download)
	{
		FS_FreeFile(clients[0].download);
		clients[0].download = NULL;
	}

	svs.clients = saved_clients;
	ge = saved_ge;
	sv_client = saved_sv_client;
}

static void
run(const char *cmd)
{
	char buf[MAX_OSPATH + 32];

	SZ_Clear(&sv_client->netchan.message);
	Q_strlcpy(buf, cmd, sizeof(buf));
	SV_ExecuteUserCommand(buf);
}

/* The message is "svc_download, -1, 0": the way a download is refused. */
static void
expect_refusal(void)
{
	sizebuf_t *m = &sv_client->netchan.message;

	T_EQ_INT(m->cursize, 4);

	if (m->cursize == 4)
	{
		MSG_BeginReading(m);
		T_EQ_INT(MSG_ReadByte(m), svc_download);
		T_EQ_INT(MSG_ReadShort(m), -1);
		T_EQ_INT(MSG_ReadByte(m), 0);
	}

	T_CHECK(sv_client->download == NULL);
}

/* The message is a chunk of size bytes copied from the file at pos. */
static void
expect_chunk(int pos, int size)
{
	sizebuf_t *m = &sv_client->netchan.message;

	T_EQ_INT(m->cursize, 4 + size);

	if (m->cursize == 4 + size)
	{
		int i;
		int bad = 0;

		MSG_BeginReading(m);
		T_EQ_INT(MSG_ReadByte(m), svc_download);
		T_EQ_INT(MSG_ReadShort(m), size);
		MSG_ReadByte(m);

		for (i = 0; i < size; i++)
		{
			if (m->data[4 + i] != (byte)((pos + i) * 7 + 1))
			{
				bad++;
			}
		}

		T_EQ_INT(bad, 0);
	}
}

/* Offset at the accepted boundary: zero, and exactly the file size. */
TEST(sv_download_offset_at_limits)
{
	setup();

	run("download " DL_NAME);
	expect_chunk(0, 1024);
	T_EQ_INT(sv_client->downloadcount, 1024);

	run("download " DL_NAME " 2000");
	expect_chunk(2000, 1000);

	/* An offset equal to the size is a finished file: one empty chunk. */
	run("download " DL_NAME " 3000");
	expect_chunk(3000, 0);
	T_CHECK(sv_client->download == NULL);

	/* One past the size is clamped to the size, not read from. */
	run("download " DL_NAME " 3001");
	expect_chunk(3000, 0);
	run("download " DL_NAME " 2147483647");
	expect_chunk(3000, 0);

	teardown();
}

/* Offsets just below zero are refused like any bad download. */
TEST(sv_download_negative_offset_refused)
{
	setup();

	run("download " DL_NAME " -1");
	expect_refusal();
	run("download " DL_NAME " -1024");
	expect_refusal();
	run("download " DL_NAME " -2147483648");
	expect_refusal();

	/* The next request still works. */
	run("download " DL_NAME);
	expect_chunk(0, 1024);

	teardown();
}

/* The read position of a running download, at and past its limits. */
TEST(sv_download_next_position_in_range)
{
	setup();

	run("download " DL_NAME);
	T_REQUIRE(sv_client->download != NULL);

	/* Last valid positions: one byte before the end, then the end. */
	sv_client->downloadcount = 2999;
	run("nextdl");
	expect_chunk(2999, 1);
	T_CHECK(sv_client->download == NULL);

	run("download " DL_NAME);
	T_REQUIRE(sv_client->download != NULL);
	sv_client->downloadcount = DL_SIZE;
	run("nextdl");
	expect_chunk(DL_SIZE, 0);
	T_CHECK(sv_client->download == NULL);

	/* One past the end: refused and the file is released. */
	run("download " DL_NAME);
	T_REQUIRE(sv_client->download != NULL);
	sv_client->downloadcount = DL_SIZE + 1;
	run("nextdl");
	expect_refusal();

	/* Below zero: refused too. */
	run("download " DL_NAME);
	T_REQUIRE(sv_client->download != NULL);
	sv_client->downloadcount = -1;
	run("nextdl");
	expect_refusal();

	run("download " DL_NAME);
	T_REQUIRE(sv_client->download != NULL);
	sv_client->downloadcount = INT_MIN;
	run("nextdl");
	expect_refusal();

	teardown();
}

/* A negative offset is refused before anything is loaded: a download
   that is already running is left alone. */
TEST(sv_download_negative_offset_leaves_running_download)
{
	byte *running;

	setup();

	run("download " DL_NAME);
	T_REQUIRE(sv_client->download != NULL);
	running = sv_client->download;

	run("download " DL_NAME " -1");
	T_EQ_INT(sv_client->netchan.message.cursize, 4);
	T_CHECK(sv_client->download == running);
	T_EQ_INT(sv_client->downloadcount, 1024);
	T_EQ_INT(sv_client->downloadsize, DL_SIZE);

	teardown();
}

/* A resume offset outside the range of an int is refused, not narrowed
   into it first (FIX28): 2^32 used to become 0 and 1 - 2^32 to become 1,
   both then taken as offsets in the file. */
TEST(sv_download_offset_outside_int_refused)
{
	setup();

	run("download " DL_NAME " 4294967296");
	expect_refusal();
	run("download " DL_NAME " 4294967297");
	expect_refusal();
	run("download " DL_NAME " -4294967295");
	expect_refusal();
	run("download " DL_NAME " 2147483648");
	expect_refusal();
	run("download " DL_NAME " 99999999999999999999999");
	expect_refusal();

	/* The largest int is still clamped to the size. */
	run("download " DL_NAME " 2147483647");
	expect_chunk(DL_SIZE, 0);

	teardown();
}

/* The progress byte of a file too large for count * 100 in an int
   (FIX28): the last chunk of a 22,000,000-byte file is 100 percent, a
   chunk at the half 50. */
#define BIG_NAME "models/t66/big.bin"
#define BIG_SIZE 22000000

TEST(sv_download_percent_of_large_file)
{
	byte *big;
	sizebuf_t *m;

	setup();

	big = calloc(1, BIG_SIZE);
	T_REQUIRE(big != NULL);
	t_write_file("data/baseq2/" BIG_NAME, big, BIG_SIZE);
	free(big);

	m = &sv_client->netchan.message;

	run("download " BIG_NAME " 21999000");
	T_EQ_INT(m->cursize, 4 + 1000);
	MSG_BeginReading(m);
	T_EQ_INT(MSG_ReadByte(m), svc_download);
	T_EQ_INT(MSG_ReadShort(m), 1000);
	T_EQ_INT(MSG_ReadByte(m), 100);

	run("download " BIG_NAME " 10998976");
	MSG_BeginReading(m);
	T_EQ_INT(MSG_ReadByte(m), svc_download);
	T_EQ_INT(MSG_ReadShort(m), 1024);
	T_EQ_INT(MSG_ReadByte(m), 50);

	teardown();
}

/* What a server gives out goes by its own five settings, whatever a client
   that asks has set (FIX531): each kind by its own, and all by the first. */
TEST(sv_download_own_settings)
{
	static const char *cvars[] = { "allow_download", "allow_download_maps",
		"allow_download_models", "allow_download_players",
		"allow_download_sounds" };
	static const char *names[] = { "pics/f531.pcx", "maps/f531.bsp",
		"models/f531.md2", "players/f531.pcx", "sound/f531.wav" };
	char was[5][16];
	int off, i;

	setup();

	for (i = 0; i < 5; i++)
	{
		Q_strlcpy(was[i], Cvar_VariableString(cvars[i]), sizeof(was[i]));
		t_write_file(va("data/baseq2/%s", names[i]), "\x01\x08\x0f", 3);
	}

	for (off = -1; off < 5; off++)
	{
		for (i = 0; i < 5; i++)
		{
			Cvar_Set(cvars[i], (i == off) ? "0" : "1");
		}

		for (i = 0; i < 5; i++)
		{
			run(va("download %s", names[i]));

			if (off == 0 || off == i)
			{
				expect_refusal();
			}
			else
			{
				expect_chunk(0, 3);
			}
		}
	}

	for (i = 0; i < 5; i++)
	{
		Cvar_Set(cvars[i], was[i]);
		remove(va("%s/data/baseq2/%s", t_tmpdir(), names[i]));
	}

	teardown();
}
