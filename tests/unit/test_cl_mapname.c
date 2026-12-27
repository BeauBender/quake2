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
 * The map's name CL_PrepRefresh hands to the renderer (FIX463,
 * CL_MapName in src/client/cl_parse.c): the server's configstring
 * without "maps/" and ".bsp", which a shorter string made a write in
 * front of the array.
 *
 * =======================================================================
 */

#include <string.h>

#include "test.h"
#include "../../src/client/header/client.h"

#define GUARD 16
#define FILL 0x5A

/*
 * Runs CL_MapName on a buffer of size bytes between two guards, and
 * checks that it answers with expect, or, for a NULL expect, refuses and
 * writes nothing. The guards see the byte written in front of the buffer
 * also without ASan.
 */
static void
check(const char *configstring, size_t size, const char *expect)
{
	unsigned char arena[GUARD + MAX_QPATH + GUARD];
	unsigned char fill[sizeof(arena)];
	char *out = (char *)arena + GUARD;
	qboolean ok;

	memset(arena, FILL, sizeof(arena));
	memset(fill, FILL, sizeof(fill));

	ok = CL_MapName(configstring, out, size);

	if (!expect)
	{
		if (ok || memcmp(arena, fill, sizeof(arena)))
		{
			t_fail(__FILE__, __LINE__, "'%s' (size %zu) not refused untouched",
				configstring, size);
		}

		return;
	}

	if (!ok || strcmp(out, expect) || memcmp(arena, fill, GUARD) ||
		memcmp(arena + GUARD + size, fill, sizeof(arena) - GUARD - size))
	{
		t_fail(__FILE__, __LINE__, "'%s' (size %zu) did not give '%s'",
			configstring, size, expect);
	}
}

/*
 * Every length from 1 to 10: neither part, the prefix, the suffix and
 * both. Only "maps/a.bsp" is a map's name. Each string is copied to the
 * end of its own array, so that ASan sees a read past it.
 *
 * Kills: the length bound lowered by one ("maps/.bsp" accepted), the
 * prefix test dropped, the suffix test dropped.
 */
TEST(cl_mapname_lengths_1_to_10)
{
	int len;

	for (len = 1; len <= 10; len++)
	{
		char plain[11], prefix[11], suffix[11], both[11];

		memset(plain, 'a', len);
		plain[len] = '\0';
		check(plain, MAX_QPATH, NULL);

		/* "maps/aaaaa", and for a short one a piece of "maps/" */
		memcpy(prefix, plain, len + 1);
		memcpy(prefix, "maps/", len < 5 ? len : 5);
		check(prefix, MAX_QPATH, NULL);

		/* "aaaaaa.bsp", and for a short one the end of ".bsp" */
		memcpy(suffix, plain, len + 1);
		memcpy(suffix + (len < 4 ? 0 : len - 4), &".bsp"[len < 4 ? 4 - len : 0],
			len < 4 ? len : 4);
		check(suffix, MAX_QPATH, NULL);

		if (len >= 9)
		{
			memcpy(both, prefix, len + 1);
			memcpy(both + len - 4, ".bsp", 4);
			check(both, MAX_QPATH, len == 10 ? "a" : NULL);
		}
	}
}

/*
 * The names of the card. What is accepted is cut as before: what follows
 * the fifth byte, without the last four.
 *
 * Kills: a case-sensitive prefix or suffix test, the leading slash not
 * skipped, or skipped when the name is cut ("x" for "/x"), more than one
 * slash skipped, and a name that names no map let through.
 */
TEST(cl_mapname_listed)
{
	check("", MAX_QPATH, NULL);
	check("a", MAX_QPATH, NULL);
	check("maps/", MAX_QPATH, NULL);
	check("maps/.bsp", MAX_QPATH, NULL);
	check("maps/x", MAX_QPATH, NULL);
	check("x.bsp", MAX_QPATH, NULL);
	check("/maps/.bsp", MAX_QPATH, NULL);
	check("//maps/x.bsp", MAX_QPATH, NULL);
	check("./maps/x.bsp", MAX_QPATH, NULL);
	check("maps\\x.bsp", MAX_QPATH, NULL);
	check("abcdex.bsp", MAX_QPATH, NULL);
	check("maps/x.ent", MAX_QPATH, NULL);
	check("maps/x.bsp2", MAX_QPATH, NULL);

	check("maps/x.bsp", MAX_QPATH, "x");
	check("maps/x.BSP", MAX_QPATH, "x");
	check("MAPS/x.bsp", MAX_QPATH, "x");
	check("Maps/Base1.Bsp", MAX_QPATH, "Base1");
	check("/maps/x.bsp", MAX_QPATH, "/x");
	check("maps/a/b.bsp", MAX_QPATH, "a/b");
	check("maps/base1.bsp", MAX_QPATH, "base1");
}

/*
 * The longest configstring, 63 characters, and a buffer that just holds
 * its name or is one byte short of it.
 *
 * Kills: the size test dropped, or off by one.
 */
TEST(cl_mapname_longest)
{
	char name[MAX_QPATH], expect[MAX_QPATH];

	memset(expect, 'a', 54);
	expect[54] = '\0';
	Com_sprintf(name, sizeof(name), "maps/%s.bsp", expect);
	T_CHECK(strlen(name) == MAX_QPATH - 1);

	check(name, MAX_QPATH, expect);
	check(name, 55, expect);
	check(name, 54, NULL);
	check("maps/x.bsp", 0, NULL);
}
