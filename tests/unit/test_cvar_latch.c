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
 * Where a console command or a save file writes a cvar (FIX103): the
 * four-argument "set" keeps CVAR_LATCH and checks an info value as the
 * three-argument form does, and SV_ReadLatchedCvars, the read loop of
 * server.ssv, skips a name whose registered cvar is not CVAR_LATCH.
 * The save files are built here, in the record format
 * SV_WriteServerFile writes: LATCH_CVAR_SAVELENGTH bytes of name, then
 * 128 bytes of value. No game data.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/server/header/server.h"

#define LS_REL "data/baseq2/save/current/server.ssv"

static const char *
run(const char *script)
{
	t_console_reset();
	Cbuf_AddText(script);
	Cbuf_Execute();
	return t_console();
}

TEST(set_flag_keeps_latch)
{
	static const char *forms[] = { "a", "u", "s" };
	static const int bits[] = { CVAR_ARCHIVE, CVAR_USERINFO, CVAR_SERVERINFO };
	char line[64];
	cvar_t *v;
	int i;

	for (i = 0; i < 3; i++)
	{
		char name[32];

		snprintf(name, sizeof(name), "t_ls_latch%d", i);
		v = Cvar_Get(name, "d", CVAR_LATCH);
		T_REQUIRE(v != NULL);

		/* a server runs: a latched write waits for the next game */
		Com_SetServerState(ss_game);
		snprintf(line, sizeof(line), "set %s v %s\n", name, forms[i]);
		run(line);
		Com_SetServerState(0);

		T_EQ_STR(v->string, "d");
		T_REQUIRE(v->latched_string != NULL);
		T_EQ_STR(v->latched_string, "v");
		T_CHECK(v->flags & CVAR_LATCH);
		T_CHECK(v->flags & bits[i]);
		T_CONSOLE_HAS("will be changed for next game.");

		Cvar_GetLatchedVars();
		T_EQ_STR(v->string, "v");

		/* serverinfo and userinfo are shared state: later tests read it */
		v->flags &= ~(CVAR_USERINFO | CVAR_SERVERINFO);
	}
}

TEST(set_flag_info_value_checked)
{
	static const char *forms[] = { "u", "s" };
	static const char *bad[] = { "a\\b", "a;b" };
	char line[64];
	cvar_t *v;
	int i, j;

	for (i = 0; i < 2; i++)
	{
		for (j = 0; j < 2; j++)
		{
			char name[32];

			snprintf(name, sizeof(name), "t_ls_info%d%d", i, j);
			v = Cvar_Get(name, "ok", CVAR_ARCHIVE);
			T_REQUIRE(v != NULL);

			snprintf(line, sizeof(line), "set %s \"%s\" %s\n", name,
					bad[j], forms[i]);
			run(line);

			T_EQ_STR(v->string, "ok");
			T_CONSOLE_HAS("invalid info cvar value");
			T_CHECK(!(v->flags & (CVAR_USERINFO | CVAR_SERVERINFO)));
		}
	}

	/* a latched cvar is checked too, and keeps its value */
	v = Cvar_Get("t_ls_infolatch", "ok", CVAR_LATCH);
	run("set t_ls_infolatch \"a\\b\" u\n");
	T_EQ_STR(v->string, "ok");
	T_CONSOLE_HAS("invalid info cvar value");

	/* an info value with none of the bytes still goes through */
	v = Cvar_Get("t_ls_infook", "ok", 0);
	run("set t_ls_infook fine u\n");
	T_EQ_STR(v->string, "fine");
	T_CHECK(v->flags & CVAR_USERINFO);
	v->flags &= ~CVAR_USERINFO;
}

/* A latched info cvar refuses a value that is not a valid info value,
   whatever flag the command names, and the flag is not added either. */
TEST(set_flag_refused_latched_info_keeps_flags)
{
	static const char *forms[] = { "a", "u", "s" };
	char line[64];
	cvar_t *v;
	int before, i;

	v = Cvar_Get("t_ls_rinfo", "ok", CVAR_LATCH | CVAR_SERVERINFO);
	T_REQUIRE(v != NULL);
	before = v->flags;

	for (i = 0; i < 3; i++)
	{
		snprintf(line, sizeof(line), "set t_ls_rinfo \"a\\b\" %s\n",
				forms[i]);
		run(line);

		T_EQ_STR(v->string, "ok");
		T_CHECK(v->latched_string == NULL);
		T_CONSOLE_HAS("invalid info cvar value");
		T_EQ_INT(v->flags, before);
		v->flags = before;
	}

	/* serverinfo is shared state: later tests read it */
	v->flags &= ~CVAR_SERVERINFO;
}

/* One record of server.ssv, as SV_WriteServerFile writes it. */
static size_t
ls_record(unsigned char *buf, const char *name, const char *value)
{
	memset(buf, 0, LATCH_CVAR_SAVELENGTH + 128);
	strcpy((char *)buf, name);
	strcpy((char *)buf + LATCH_CVAR_SAVELENGTH, value);
	return LATCH_CVAR_SAVELENGTH + 128;
}

/* Writes the records to server.ssv under the scratch game directory and
   reads them with the engine's own loop. */
static void
ls_load(const char *const *names, const char *const *values, int n)
{
	unsigned char file[8 * (LATCH_CVAR_SAVELENGTH + 128)];
	size_t len = 0;
	fileHandle_t f;
	int i;

	T_REQUIRE(n <= 8);

	for (i = 0; i < n; i++)
	{
		len += ls_record(file + len, names[i], values[i]);
	}

	t_write_file(LS_REL, file, len);
	FS_FOpenFile("save/current/server.ssv", &f, true);
	T_REQUIRE(f != 0);
	t_console_reset();
	SV_ReadLatchedCvars(f);
	FS_FCloseFile(f);
}

TEST(ssv_skips_unlatched_cvars)
{
	cvar_t *plain = Cvar_Get("t_ls_plain", "keep", 0);
	cvar_t *noset = Cvar_Get("t_ls_noset", "keep", CVAR_NOSET);
	cvar_t *lat = Cvar_Get("t_ls_lat", "keep", CVAR_LATCH);
	const char *names[] = { "t_ls_plain", "t_ls_noset", "t_ls_lat" };
	const char *values[] = { "hit", "hit", "loaded" };

	ls_load(names, values, 3);

	T_EQ_STR(plain->string, "keep");
	T_EQ_STR(noset->string, "keep");
	T_CONSOLE_HAS("server.ssv: skipped t_ls_plain, not a latched cvar.");
	T_CONSOLE_HAS("server.ssv: skipped t_ls_noset, not a latched cvar.");

	/* the record after the skipped ones is still read */
	T_EQ_STR(lat->string, "loaded");
}

TEST(ssv_round_trip_latched_values)
{
	cvar_t *a = Cvar_Get("t_ls_rta", "1", CVAR_LATCH);
	cvar_t *b = Cvar_Get("t_ls_rtb", "x y", CVAR_LATCH);
	const char *names[] = { "t_ls_rta", "t_ls_rtb", "t_ls_rtnew" };
	const char *values[] = { "1", "x y", "7" };
	cvar_t *created;

	/* the values a save wrote, then other values in the cvars */
	Cvar_ForceSet("t_ls_rta", "9");
	Cvar_ForceSet("t_ls_rtb", "other");

	ls_load(names, values, 3);

	T_EQ_STR(a->string, "1");
	T_EQ_STR(b->string, "x y");
	T_CHECK(a->flags & CVAR_LATCH);
	T_CHECK(b->flags & CVAR_LATCH);
	T_CHECK(strstr(t_console(), "skipped") == NULL);

	/* a name nobody has registered yet (the game registers skill
	   after the file is read) is set, and a later registration adds
	   the latch flag */
	T_EQ_STR(Cvar_VariableString("t_ls_rtnew"), "7");
	created = Cvar_Get("t_ls_rtnew", "0", CVAR_LATCH);
	T_EQ_STR(created->string, "7");
	T_CHECK(created->flags & CVAR_LATCH);
}

/*
 * FIX287: a name server.ssv creates (nobody has registered it yet) keeps
 * the save's value only if it is registered with CVAR_LATCH, and only a
 * value Cvar_InfoValidate accepts if it is registered as an info cvar.
 */
TEST(ssv_created_unlatched_drops_value)
{
	const char *names[] = { "t_ls_cr_plain", "t_ls_cr_user" };
	const char *values[] = { "16", "hit" };
	cvar_t *plain, *user;

	ls_load(names, values, 2);
	T_EQ_STR(Cvar_VariableString("t_ls_cr_plain"), "16");

	/* the game registers them later without CVAR_LATCH */
	plain = Cvar_Get("t_ls_cr_plain", "0", 0);
	user = Cvar_Get("t_ls_cr_user", "def", CVAR_USERINFO);

	T_REQUIRE(plain != NULL);
	T_REQUIRE(user != NULL);
	T_EQ_STR(plain->string, "0");
	T_EQ_FLT(plain->value, 0.0f);
	T_EQ_STR(user->string, "def");

	/* a later registration of the same name is the plain kind */
	Cvar_ForceSet("t_ls_cr_plain", "5");
	plain = Cvar_Get("t_ls_cr_plain", "0", 0);
	T_EQ_STR(plain->string, "5");

	user->flags &= ~CVAR_USERINFO;
}

TEST(ssv_created_info_value_reset)
{
	static const char *bad[] = { "a\\b", "a;b", "a\"b" };
	int i;

	for (i = 0; i < 3; i++)
	{
		char name[32];
		const char *names[1];
		const char *values[1];
		cvar_t *v;

		snprintf(name, sizeof(name), "t_ls_cr_info%d", i);
		names[0] = name;
		values[0] = bad[i];
		ls_load(names, values, 1);

		/* latched, so only the info check can drop the value */
		v = Cvar_Get(name, "def", CVAR_SERVERINFO | CVAR_LATCH);
		T_REQUIRE(v != NULL);
		T_EQ_STR(v->string, "def");
		T_CHECK(v->flags & CVAR_SERVERINFO);

		/* serverinfo is shared state: later tests read it */
		v->flags &= ~CVAR_SERVERINFO;
	}
}

TEST(ssv_created_latched_keeps_value)
{
	const char *names[] = { "t_ls_cr_lat", "t_ls_cr_latinfo" };
	const char *values[] = { "3", "baseq2 x" };
	cvar_t *lat, *info;

	ls_load(names, values, 2);

	/* as the game registers skill, gamename and gamedate */
	lat = Cvar_Get("t_ls_cr_lat", "1", CVAR_LATCH);
	info = Cvar_Get("t_ls_cr_latinfo", "def", CVAR_SERVERINFO | CVAR_LATCH);

	T_REQUIRE(lat != NULL);
	T_REQUIRE(info != NULL);
	T_EQ_STR(lat->string, "3");
	T_EQ_STR(info->string, "baseq2 x");
	T_CHECK(strstr(t_console(), "skipped") == NULL);

	info->flags &= ~CVAR_SERVERINFO;
}

/*
 * A save written by the current engine on a fresh one: SV_Init has run
 * (main.c), the game module has not, and the save holds skill. The
 * game's CVAR_LATCH registration of skill keeps the save's value.
 */
TEST(ssv_fresh_engine_restores_skill)
{
	const char *names[] = { "skill" };
	const char *values[] = { "3" };
	cvar_t *skill = Cvar_Get("skill", "1", 0);
	int flags = skill->flags;
	char was[32];

	snprintf(was, sizeof(was), "%s", skill->string);
	Cvar_ForceSet("skill", "1");

	ls_load(names, values, 1);
	T_CHECK(strstr(t_console(), "skipped") == NULL);

	skill = Cvar_Get("skill", "1", CVAR_LATCH);
	T_EQ_STR(skill->string, "3");

	skill->flags = flags;
	Cvar_ForceSet("skill", was);
}

/*
 * A name that was registered before the load is not one the save
 * created: a later Cvar_Get of it, latched or not, keeps the value as
 * it always did.
 */
TEST(ssv_registered_name_not_remembered)
{
	cvar_t *v = Cvar_Get("t_ls_cr_known", "d", CVAR_LATCH);
	const char *names[] = { "t_ls_cr_known" };
	const char *values[] = { "4" };

	ls_load(names, values, 1);
	T_EQ_STR(v->string, "4");

	v = Cvar_Get("t_ls_cr_known", "d", 0);
	T_EQ_STR(v->string, "4");
}
