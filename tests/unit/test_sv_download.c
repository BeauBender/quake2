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
 * Server side of downloads (SV_BeginDownload_f and SV_NextDownload_f in
 * src/server/sv_user.c), reached through the public
 * SV_ExecuteUserCommand with a fake client: a negative resume offset is
 * refused, and the read position stays inside the loaded file. Run under
 * ASAN, an out-of-bounds read of the file buffer fails the test. What the
 * allow_download settings keep a server from giving out is here too (FIX531,
 * FIX537).
 *
 * =======================================================================
 */

#include <ctype.h>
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

/*
 * FIX537: a setting that is off holds for every request that the file lookup
 * would answer with a file of its kind, from a pak and from a loose file. The
 * number is the place of the kind's setting in f537_cvars, 0 for none but the
 * first.
 */
static const char *const f537_cvars[] = { "allow_download",
	"allow_download_maps", "allow_download_models",
	"allow_download_players", "allow_download_sounds" };

#define F537_CVARS ((int)(sizeof(f537_cvars) / sizeof(f537_cvars[0])))

static const struct
{
	const char *name;
	int kind;
} f537_names[] = {
	{ "maps/f537.bsp", 1 },
	{ "env/f537rt.tga", 1 },
	{ "textures/f537/a.wal", 1 },
	{ "models/f537/tris.md2", 2 },
	{ "sprites/f537.sp2", 2 },
	{ "players/f537/skin.pcx", 3 },
	{ "sound/f537/a.wav", 4 },
	{ "pics/f537.pcx", 0 },
	{ "mapsf/f537.bsp", 0 },
};

#define F537_NAMES ((int)(sizeof(f537_names) / sizeof(f537_names[0])))
#define F537_DATA "\x01\x08\x0f" /* as expect_chunk has them */

static char f537_was[F537_CVARS][16];

/* The forms of a name that are asked for. The file is found by each of the
   first F537_PLAIN on every volume, and by the last on some; NULL when the
   name has no such form. */
#define F537_PLAIN 5
#define F537_SPELLINGS 6

static const char *
f537_spelling(const char *name, int way)
{
	static char out[MAX_QPATH];
	const char *rest = strchr(name, '/');
	int len = (int)(rest - name);
	const char *s;
	int i;

	Q_strlcpy(out, name, sizeof(out));

	switch (way)
	{
		case 1:
			out[0] = toupper((unsigned char)out[0]);
			break;
		case 2:
			for (i = 0; i < len; i++)
			{
				out[i] = toupper((unsigned char)out[i]);
			}

			break;
		case 3:
			Com_sprintf(out, sizeof(out), "%.*s/%s", len, name, rest);
			break;
		case 4:
			Com_sprintf(out, sizeof(out), "%.*s/.%s", len, name, rest);
			break;
		case 5:
			s = memchr(name, 's', len);

			if (!s)
			{
				return NULL;
			}

			Com_sprintf(out, sizeof(out), "%.*s\xc5\xbf%s", (int)(s - name),
				name, s + 1);
			break;
		default:
			break;
	}

	return out;
}

/* a pak with a file of each name, F537_NAMES at most */
static void
f537_write_pak_of(const char *relpath, const char *const *names, int count)
{
	static byte buf[12 + F537_NAMES * 3 + F537_NAMES * 64];
	int head[3] = { 0, LittleLong(12 + count * 3), LittleLong(count * 64) };
	int i;

	memset(buf, 0, sizeof(buf));
	memcpy(buf, head, sizeof(head));
	memcpy(buf, "PACK", 4);

	for (i = 0; i < count; i++)
	{
		byte *entry = buf + 12 + count * 3 + i * 64;
		int at[2] = { LittleLong(12 + i * 3), LittleLong(3) };

		memcpy(buf + 12 + i * 3, F537_DATA, 3);
		Q_strlcpy((char *)entry, names[i], 56);
		memcpy(entry + 56, at, sizeof(at));
	}

	t_write_file(relpath, buf, 12 + count * (3 + 64));
}

/* a pak with every one of f537_names */
static void
f537_write_pak(const char *relpath)
{
	const char *names[F537_NAMES];
	int i;

	for (i = 0; i < F537_NAMES; i++)
	{
		names[i] = f537_names[i].name;
	}

	f537_write_pak_of(relpath, names, F537_NAMES);
}

/* all on but one, -1 for none */
static void
f537_off(int off)
{
	int i;

	for (i = 0; i < F537_CVARS; i++)
	{
		Cvar_Set(f537_cvars[i], (i == off) ? "0" : "1");
	}
}

static void
f537_start(const char *mod)
{
	int i;

	setup();

	for (i = 0; i < F537_CVARS; i++)
	{
		Q_strlcpy(f537_was[i], Cvar_VariableString(f537_cvars[i]), sizeof(f537_was[i]));
	}

	FS_BuildGameSpecificSearchPath(mod);
	f537_off(-1);
}

static void
f537_end(void)
{
	int i;

	for (i = 0; i < F537_CVARS; i++)
	{
		Cvar_Set(f537_cvars[i], f537_was[i]);
	}

	FS_BuildGameSpecificSearchPath("");
	teardown();
}

/* Asks for the file, and holds the answer to be it or the refusal. */
static void
f537_ask(const char *name, qboolean refused, const char *when)
{
	const sizebuf_t *m = &sv_client->netchan.message;
	const byte *want = (const byte *)(refused ? "\xff\xff\x00" : "\x03\x00\x64" F537_DATA);
	int len = refused ? 3 : 6;

	/* in quotes, so that every name arrives whole */
	run(va("download \"%s\"", name));

	if ((m->cursize != len + 1) || (m->data[0] != svc_download) ||
		memcmp(m->data + 1, want, len) || sv_client->download)
	{
		t_fail(__FILE__, __LINE__, "%s, %s: not %s", name, when,
			refused ? "refused" : "given out");
	}
}

/* Each kind with no setting off, then with each one off. */
static void
f537_every_kind(const char *mod, const char *where)
{
	char when[64];
	int off, n, way;

	f537_start(mod);

	for (off = -1; off < F537_CVARS; off++)
	{
		for (n = 0; n < F537_NAMES; n++)
		{
			for (way = 0; way < F537_SPELLINGS; way++)
			{
				const char *name = f537_spelling(f537_names[n].name, way);
				qboolean found, refused;

				if (!name)
				{
					continue;
				}

				found = FS_LoadFile(name, NULL) == 3;
				T_CHECK(found || way >= F537_PLAIN);

				/* the last form counts as every kind */
				refused = !found || (off == 0) || (off > 0 &&
					(off == f537_names[n].kind || way >= F537_PLAIN));

				f537_off(off);
				Com_sprintf(when, sizeof(when), "%s, off: %s", where,
					off < 0 ? "none" : f537_cvars[off]);
				f537_ask(name, refused, when);
			}
		}
	}

	f537_end();
}

TEST(sv_download_off_every_kind_in_a_pak)
{
	f537_write_pak("data/t_f537pak/f537.pak");
	f537_every_kind("t_f537pak", "from a pak");
}

TEST(sv_download_off_every_kind_loose)
{
	int i;

	for (i = 0; i < F537_NAMES; i++)
	{
		t_write_file(va("data/t_f537loose/%s", f537_names[i].name), F537_DATA, 3);
	}

	f537_every_kind("t_f537loose", "a loose file");
}

/* A protected pak, one with a number, gives out no map with all settings on,
   and every other file. */
TEST(sv_download_no_map_of_a_protected_pak)
{
	int n, way;

	f537_write_pak("data/t_f537prot/pak0.pak");
	f537_start("t_f537prot");

	for (n = 0; n < F537_NAMES; n++)
	{
		for (way = 0; way < F537_PLAIN; way++)
		{
			f537_ask(f537_spelling(f537_names[n].name, way),
				!strcmp(f537_names[n].name, "maps/f537.bsp"), "from a protected pak");
		}
	}

	f537_end();
}

/* The refusals that no setting decides: with all settings on, and the files
   there. */
TEST(sv_download_refused_whatever_the_settings)
{
	static const char *const names[] = { "./maps/f537.bsp", "/maps/f537.bsp",
		".//maps/f537.bsp", "maps/../maps/f537.bsp", "maps/a\\f537.bsp",
		"maps/a:f537.bsp", "f537.txt" };
	int i;

	t_write_file("data/t_f537other/maps/f537.bsp", F537_DATA, 3);
	t_write_file("data/t_f537other/maps/a\\f537.bsp", F537_DATA, 3);
	t_write_file("data/t_f537other/maps/a:f537.bsp", F537_DATA, 3);
	t_write_file("data/t_f537other/f537.txt", F537_DATA, 3);
	f537_start("t_f537other");
	f537_ask("maps/f537.bsp", false, "all on");

	for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
	{
		f537_ask(names[i], true, "all on");
	}

	f537_end();
}

static const char *const f539_names[] = { "save/save1/server.ssv",
	"save/save1/game.ssv", "save/current/f539.sav", "save/quick/f539.sv2",
	"save/f539.wav" };

/* each of them refused in every form, with one setting off, -1 for none */
static void
f539_refused(int off, const char *when)
{
	int n, way;

	for (n = 0; n < (int)ARRLEN(f539_names); n++)
	{
		for (way = 0; way < F537_SPELLINGS; way++)
		{
			const char *name = f537_spelling(f539_names[n], way);

			T_CHECK(FS_LoadFile(name, NULL) == 3 || way >= F537_PLAIN);
			f537_off(off);
			f537_ask(name, true, when);
		}
	}
}

/* The operator's savegames are given out in no form of the name, whatever is
   off (FIX539), from a pak and as loose files. The directories beside them,
   which only look like that one, are given out as before. */
TEST(sv_download_no_savegame)
{
	/* what HFS+ and exFAT leave out of a name, which other volumes do not */
	static const char *const odd[] = { "s\xe2\x80\x8d" "ave/f539.wav",
		"save\xe2\x80\x8f/f539.wav", "\xef\xbb\xbf" "SAVE/f539.wav",
		"\xc5\xbf" "a\xe2\x80\xac" "ve/f539.wav" };
	static const char *const others[] = { "saves/f539.wav", "sav/f539.wav",
		"ave/f539.wav", "f539/save/a.wav", "caf\xc3\xa9/f539.wav",
		"\xc3\xa9/f539.wav" };
	char when[64];
	int off, n;

	f537_write_pak_of("data/t_f539pak/f539.pak", f539_names, ARRLEN(f539_names));
	f537_start("t_f539pak");

	for (off = -1; off < F537_CVARS; off++)
	{
		Com_sprintf(when, sizeof(when), "in a pak, off: %s",
			off < 0 ? "none" : f537_cvars[off]);
		f539_refused(off, when);
	}

	f537_end();

	for (n = 0; n < (int)ARRLEN(f539_names); n++)
	{
		t_write_file(va("data/t_f539/%s", f539_names[n]), F537_DATA, 3);
	}

	for (n = 0; n < (int)ARRLEN(odd); n++)
	{
		t_write_file(va("data/t_f539/%s", odd[n]), F537_DATA, 3);
	}

	for (n = 0; n < (int)ARRLEN(others); n++)
	{
		t_write_file(va("data/t_f539/%s", others[n]), F537_DATA, 3);
	}

	f537_start("t_f539");

	for (off = -1; off < F537_CVARS; off++)
	{
		Com_sprintf(when, sizeof(when), "a loose file, off: %s",
			off < 0 ? "none" : f537_cvars[off]);
		f539_refused(off, when);

		for (n = 0; n < (int)ARRLEN(odd); n++)
		{
			T_EQ_INT(FS_LoadFile(odd[n], NULL), 3);
			f537_ask(odd[n], true, when);
		}
	}

	f537_off(-1);

	for (n = 0; n < (int)ARRLEN(others); n++)
	{
		f537_ask(others[n], false, "all on");
	}

	f537_end();
}
