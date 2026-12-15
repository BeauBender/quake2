/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * =======================================================================
 *
 * The keyboard presets' tables (TASK337, src/client/input/keypreset.c).
 *
 * - Both presets reach every core action with a key below
 *   K_JOY_FIRST_BTN; classic also turns (+left, +right), WASD also has
 *   w a s d and MOUSE1.
 * - No key is in a table twice, and every row is in scope.
 * - No row binds Escape, the grave, tilde or caret characters or
 *   K_CONSOLE, and a gamepad key is never in a keyboard table.
 * - The tables are the ones doc/020_installation.md shows, row for row.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/keypreset.h"

static int
T_Kp_KeyOf(int preset, const char *cmd)
{
	const char *c;
	int i, key;

	for (i = 0; KeyPreset_Row(preset, i, &key, &c); i++)
	{
		if (!strcmp(c, cmd))
		{
			return key;
		}
	}

	return -1;
}

TEST(keypreset_every_action_is_reached)
{
	static const char *const core[] = {
		"+forward", "+back", "+moveleft", "+moveright",
		"+moveup", "+movedown", "+attack", "+speed",
		"weapnext", "inven", "invuse", "invprev", "invnext"
	};
	int p, i;

	for (p = KEYPRESET_WASD; p <= KEYPRESET_CLASSIC; p++)
	{
		for (i = 0; i < (int)(sizeof(core) / sizeof(core[0])); i++)
		{
			int key = T_Kp_KeyOf(p, core[i]);

			T_CHECK(key >= 0 && key < K_JOY_FIRST_BTN);
			T_CHECK(KeyPreset_InScope(p, key));
		}
	}

	T_CHECK(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+left") == K_LEFTARROW);
	T_CHECK(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+right") == K_RIGHTARROW);
	T_CHECK(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+forward") == K_UPARROW);
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+forward"), 'w');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+moveleft"), 'a');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+back"), 's');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+moveright"), 'd');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+attack"), K_MOUSE1);
}

TEST(keypreset_no_key_twice)
{
	int p;

	for (p = KEYPRESET_WASD; p <= KEYPRESET_CLASSIC; p++)
	{
		const char *cmd, *cmd2;
		int i, j, key, key2, n = KeyPreset_Count(p);

		T_CHECK(n > 0);

		for (i = 0; KeyPreset_Row(p, i, &key, &cmd); i++)
		{
			T_CHECK(cmd[0] != 0);
			T_EQ_STR(KeyPreset_Target(p, key), cmd);

			for (j = i + 1; KeyPreset_Row(p, j, &key2, &cmd2); j++)
			{
				T_CHECK(key2 != key);
			}
		}

		T_EQ_INT(i, n);

		/* past either end: nothing, and the outputs left alone */
		key = -7;
		cmd = NULL;
		T_CHECK(!KeyPreset_Row(p, n, &key, &cmd));
		T_CHECK(!KeyPreset_Row(p, -1, &key, &cmd));
		T_CHECK(key == -7 && cmd == NULL);
	}

	/* any other id has no rows */
	T_EQ_INT(KeyPreset_Count(KEYPRESET_PAD), 0);
	T_EQ_INT(KeyPreset_Count(-1), 0);
}

TEST(keypreset_never_binds_refused_keys)
{
	static const int refused[] = { K_ESCAPE, '`', '~', '^', K_CONSOLE };
	const char *cmd;
	int p, i, key;

	for (p = KEYPRESET_WASD; p <= KEYPRESET_CLASSIC; p++)
	{
		for (i = 0; KeyPreset_Row(p, i, &key, &cmd); i++)
		{
			int r;

			T_CHECK(KeyPreset_InScope(p, key));
			T_CHECK(key > 0 && key < K_JOY_FIRST_BTN);

			for (r = 0; r < (int)(sizeof(refused) / sizeof(refused[0])); r++)
			{
				T_CHECK(key != refused[r]);
			}
		}

		for (i = 0; i < (int)(sizeof(refused) / sizeof(refused[0])); i++)
		{
			T_CHECK(!KeyPreset_InScope(p, refused[i]));
			T_CHECK(KeyPreset_Target(p, refused[i]) == NULL);
		}

		/* the scope: below the gamepad keys, and not a pad key or -1 */
		T_CHECK(KeyPreset_InScope(p, K_TAB));
		T_CHECK(KeyPreset_InScope(p, K_CONSOLE - 1));
		T_CHECK(!KeyPreset_InScope(p, K_JOY_FIRST_BTN));
		T_CHECK(!KeyPreset_InScope(p, K_BTN_SOUTH_ALT));
		T_CHECK(!KeyPreset_InScope(p, -1));
		T_CHECK(KeyPreset_Target(p, K_BTN_SOUTH) == NULL);
	}

	/* the controller's scope: the pad keys, the _ALT ones too, no more */
	T_CHECK(KeyPreset_InScope(KEYPRESET_PAD, K_JOY_FIRST_BTN));
	T_CHECK(KeyPreset_InScope(KEYPRESET_PAD, K_TRIG_RIGHT_ALT));
	T_CHECK(!KeyPreset_InScope(KEYPRESET_PAD, K_LAST));
	T_CHECK(!KeyPreset_InScope(KEYPRESET_PAD, K_CONSOLE));
	T_CHECK(!KeyPreset_InScope(KEYPRESET_PAD, 'w'));
	T_CHECK(!KeyPreset_InScope(-1, 'w'));
	T_EQ_STR(KeyPreset_Target(KEYPRESET_PAD, K_BTN_SOUTH), "+moveup");
	T_CHECK(KeyPreset_Target(KEYPRESET_PAD, K_BTN_START) == NULL);
	T_CHECK(KeyPreset_Target(KEYPRESET_PAD, K_BTN_SOUTH_ALT) == NULL);
}

/*
 * Both tables, as doc/020_installation.md (Keyboard) shows them: the same
 * rows in the same order, each key with its command, and nothing more.
 * A change that is meant changes this list and the doc's tables together.
 */
TEST(keypreset_tables_are_the_documented_ones)
{
	static const struct
	{
		int key;
		const char *cmd;
	} wasd[] = {
		{ 'w', "+forward" },
		{ 's', "+back" },
		{ 'a', "+moveleft" },
		{ 'd', "+moveright" },
		{ K_SPACE, "+moveup" },
		{ 'c', "+movedown" },
		{ K_MOUSE1, "+attack" },
		{ K_SHIFT, "+speed" },
		{ K_MWHEELUP, "weapnext" },
		{ K_MWHEELDOWN, "weapprev" },
		{ 'q', "weaplast" },
		{ 'e', "invuse" },
		{ K_TAB, "inven" },
		{ '[', "invprev" },
		{ ']', "invnext" }
	}, classic[] = {
		{ K_UPARROW, "+forward" },
		{ K_DOWNARROW, "+back" },
		{ K_LEFTARROW, "+left" },
		{ K_RIGHTARROW, "+right" },
		{ ',', "+moveleft" },
		{ '.', "+moveright" },
		{ 'a', "+moveup" },
		{ 'c', "+movedown" },
		{ K_CTRL, "+attack" },
		{ K_SHIFT, "+speed" },
		{ K_ALT, "+strafe" },
		{ '/', "weapnext" },
		{ K_TAB, "inven" },
		{ K_ENTER, "invuse" },
		{ '[', "invprev" },
		{ ']', "invnext" }
	};
	int i;

	T_EQ_INT((int)(sizeof(wasd) / sizeof(wasd[0])), 15);
	T_EQ_INT((int)(sizeof(classic) / sizeof(classic[0])), 16);
	T_EQ_INT(KeyPreset_Count(KEYPRESET_WASD), 15);
	T_EQ_INT(KeyPreset_Count(KEYPRESET_CLASSIC), 16);

	for (i = 0; i < 15; i++)
	{
		const char *cmd;
		int key;

		T_CHECK(KeyPreset_Row(KEYPRESET_WASD, i, &key, &cmd));
		T_EQ_INT(key, wasd[i].key);
		T_EQ_STR(cmd, wasd[i].cmd);
	}

	for (i = 0; i < 16; i++)
	{
		const char *cmd;
		int key;

		T_CHECK(KeyPreset_Row(KEYPRESET_CLASSIC, i, &key, &cmd));
		T_EQ_INT(key, classic[i].key);
		T_EQ_STR(cmd, classic[i].cmd);
	}
}
