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
 * - Both presets reach every command of the controls menu's Keys page
 *   with a key below K_JOY_FIRST_BTN, except the omissions the test
 *   lists with their reasons (classic: weapprev; WASD: turning and
 *   looking by key).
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
	/* The controls menu's Keys page: bindnames in src/client/menu/menu.c. */
	static const char *const core[] = {
		"+attack", "weapnext", "weapprev", "+forward", "+back", "+left",
		"+right", "+speed", "+moveleft", "+moveright", "+strafe",
		"+lookup", "+lookdown", "centerview", "+mlook", "+klook",
		"+moveup", "+movedown", "inven", "invuse", "invdrop", "invprev",
		"invnext", "cmd help"
	};
	/*
	 * The omissions, each with its reason (doc/020 and the runbook say
	 * the same): classic binds no previous-weapon key in the original
	 * default.cfg; WASD turns and looks with the mouse (free look is on
	 * by default), so it has no key for these.
	 */
	static const char *const classic_omits[] = { "weapprev" };
	static const char *const wasd_omits[] = {
		"+left", "+right", "+lookup", "+lookdown", "+mlook", "+klook",
		"+strafe"
	};
	int p, i, j;

	for (p = KEYPRESET_WASD; p <= KEYPRESET_CLASSIC; p++)
	{
		const char *const *omits = p == KEYPRESET_WASD ? wasd_omits :
			classic_omits;
		int nomits = p == KEYPRESET_WASD ?
			(int)(sizeof(wasd_omits) / sizeof(wasd_omits[0])) :
			(int)(sizeof(classic_omits) / sizeof(classic_omits[0]));

		for (i = 0; i < (int)(sizeof(core) / sizeof(core[0])); i++)
		{
			int key = T_Kp_KeyOf(p, core[i]);
			int omitted = 0;

			for (j = 0; j < nomits; j++)
			{
				omitted |= !strcmp(core[i], omits[j]);
			}

			if (omitted)
			{
				T_EQ_INT(key, -1);
				continue;
			}

			T_CHECK(key >= 0 && key < K_JOY_FIRST_BTN);
			T_CHECK(KeyPreset_InScope(p, key));
		}
	}

	T_CHECK(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+left") == K_LEFTARROW);
	T_CHECK(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+right") == K_RIGHTARROW);
	T_CHECK(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+forward") == K_UPARROW);
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+moveup"), K_SPACE);
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_CLASSIC, "+lookup"), 'a');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_CLASSIC, "cmd help"), K_F1);
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+forward"), 'w');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+moveleft"), 'a');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+back"), 's');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+moveright"), 'd');
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "+attack"), K_MOUSE1);
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "cmd help"), K_F1);
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "invdrop"), K_BACKSPACE);
	T_EQ_INT(T_Kp_KeyOf(KEYPRESET_WASD, "centerview"), 'x');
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
		{ ']', "invnext" },
		{ K_F1, "cmd help" },
		{ K_BACKSPACE, "invdrop" },
		{ 'x', "centerview" }
	}, classic[] = {
		{ K_UPARROW, "+forward" },
		{ K_DOWNARROW, "+back" },
		{ K_LEFTARROW, "+left" },
		{ K_RIGHTARROW, "+right" },
		{ ',', "+moveleft" },
		{ '.', "+moveright" },
		{ K_SPACE, "+moveup" },
		{ 'c', "+movedown" },
		{ 'a', "+lookup" },
		{ 'z', "+lookdown" },
		{ K_PGDN, "+lookup" },
		{ K_DEL, "+lookdown" },
		{ K_END, "centerview" },
		{ '\\', "+mlook" },
		{ K_INS, "+klook" },
		{ K_MOUSE1, "+attack" },
		{ K_CTRL, "+attack" },
		{ K_SHIFT, "+speed" },
		{ K_ALT, "+strafe" },
		{ '/', "weapnext" },
		{ K_TAB, "inven" },
		{ K_ENTER, "invuse" },
		{ K_BACKSPACE, "invdrop" },
		{ '[', "invprev" },
		{ ']', "invnext" },
		{ K_F1, "cmd help" }
	};
	int i;

	T_EQ_INT((int)(sizeof(wasd) / sizeof(wasd[0])), 18);
	T_EQ_INT((int)(sizeof(classic) / sizeof(classic[0])), 26);
	T_EQ_INT(KeyPreset_Count(KEYPRESET_WASD), 18);
	T_EQ_INT(KeyPreset_Count(KEYPRESET_CLASSIC), 26);

	for (i = 0; i < 18; i++)
	{
		const char *cmd;
		int key;

		T_CHECK(KeyPreset_Row(KEYPRESET_WASD, i, &key, &cmd));
		T_EQ_INT(key, wasd[i].key);
		T_EQ_STR(cmd, wasd[i].cmd);
	}

	for (i = 0; i < 26; i++)
	{
		const char *cmd;
		int key;

		T_CHECK(KeyPreset_Row(KEYPRESET_CLASSIC, i, &key, &cmd));
		T_EQ_INT(key, classic[i].key);
		T_EQ_STR(cmd, classic[i].cmd);
	}
}
