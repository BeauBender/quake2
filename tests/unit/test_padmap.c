/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * The controller's default mapping and button names (TASK333,
 * src/client/input/padmap.c).
 *
 * - The table is the one doc/020_installation.md shows, row for row.
 * - Every action of the card is reached by a button: attack, jump,
 *   crouch, the weapons, the inventory, use; the menu is Start, which
 *   the table never binds. No key is in the table twice.
 * - The iOS touch defaults (PadMap_TouchKeys) are a part of the table,
 *   with the same commands, so an iPad that has them is "untouched".
 * - Every button zone of the touch controls presses one of those keys, so
 *   a first start leaves none of them dead (TASK359), with the inventory
 *   open as well (TASK364).
 * - "No controller button bound": every gamepad key, _ALT included, is
 *   unbound or holds its own default. One other binding, anywhere, and
 *   nothing is filled; joy_autobind off or the touch pad, and nothing is.
 * - The names: Xbox and PlayStation face buttons as printed, every
 *   button of the table named in every style, an unknown controller
 *   named as an Xbox one, the touch pad and no pad as before (SDL).
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/padmap.h"
#include "../../src/client/input/header/touch.h"

static int
T_Pm_Count(void)
{
	const char *cmd;
	int n = 0, key;

	while (PadMap_Default(n, &key, &cmd))
	{
		n++;
	}

	return n;
}

/* the key the table gives cmd to, or -1 */
static int
T_Pm_KeyOf(const char *cmd)
{
	const char *c;
	int i, key;

	for (i = 0; PadMap_Default(i, &key, &c); i++)
	{
		if (!strcmp(c, cmd))
		{
			return key;
		}
	}

	return -1;
}

TEST(padmap_every_action_is_reached)
{
	static const char *const actions[] = {
		"+attack",	/* attack */
		"+moveup",	/* jump */
		"+movedown",	/* crouch */
		"weapnext",	/* the weapons */
		"weapprev",
		"inven",	/* the inventory */
		"invnext",
		"invprev",
		"invuse"	/* use */
	};
	int i;

	for (i = 0; i < (int)(sizeof(actions) / sizeof(actions[0])); i++)
	{
		int key = T_Pm_KeyOf(actions[i]);

		T_CHECK(key >= K_JOY_FIRST_BTN && key < K_JOY_FIRST_BTN_ALT);
		T_CHECK(key != K_BTN_START);
	}
}

/*
 * The whole table, as doc/020_installation.md (Controllers) shows it: the
 * same 15 rows, each key with its command, and nothing more. Deleting,
 * adding or changing a row of pad_defaults fails here; a change that is
 * meant changes this list and the doc's table together.
 */
TEST(padmap_table_is_the_documented_one)
{
	static const struct
	{
		int key;
		const char *cmd;
	} doc[] = {
		{ K_TRIG_RIGHT, "+attack" },	/* RT, R2 */
		{ K_TRIG_LEFT, "+speed" },	/* LT, L2 */
		{ K_BTN_SOUTH, "+moveup" },	/* A, cross */
		{ K_BTN_EAST, "+movedown" },	/* B, circle */
		{ K_BTN_WEST, "invuse" },	/* X, square */
		{ K_BTN_NORTH, "weapnext" },	/* Y, triangle */
		{ K_SHOULDER_LEFT, "weapprev" },	/* LB, L1 */
		{ K_SHOULDER_RIGHT, "weapnext" },	/* RB, R1 */
		{ K_BTN_BACK, "inven" },	/* View, Create */
		{ K_DPAD_LEFT, "invprev" },
		{ K_DPAD_RIGHT, "invnext" },
		{ K_DPAD_UP, "cmd help" },
		{ K_DPAD_DOWN, "weaplast" },
		{ K_STICK_RIGHT, "centerview" },	/* RS (press), R3 */
		{ K_BTN_MISC1, "toggleconsole" }	/* Share, Mic */
	};
	const int n = (int)(sizeof(doc) / sizeof(doc[0]));
	int i;

	T_EQ_INT(n, 15);
	T_EQ_INT(T_Pm_Count(), n);

	for (i = 0; i < n; i++)
	{
		const char *cmd = PadMap_DefaultFor(doc[i].key);

		T_CHECK(cmd != NULL);

		if (cmd)
		{
			T_EQ_STR(cmd, doc[i].cmd);
		}
	}
}

TEST(padmap_no_key_twice_and_each_key_found)
{
	const char *cmd;
	int i, j, key, key2, n = T_Pm_Count();

	T_CHECK(n > 0);

	for (i = 0; PadMap_Default(i, &key, &cmd); i++)
	{
		T_CHECK(key >= K_JOY_FIRST_BTN && key < K_JOY_FIRST_BTN_ALT && key != K_BTN_START);
		T_CHECK(cmd[0] != 0);
		T_EQ_STR(PadMap_DefaultFor(key), cmd);

		for (j = i + 1; PadMap_Default(j, &key2, &cmd); j++)
		{
			T_CHECK(key2 != key);
		}
	}

	/* past either end: nothing, and the outputs left alone */
	key = -7;
	cmd = NULL;
	T_CHECK(!PadMap_Default(n, &key, &cmd));
	T_CHECK(!PadMap_Default(-1, &key, &cmd));
	T_CHECK(key == -7 && cmd == NULL);
	T_CHECK(PadMap_DefaultFor(K_BTN_START) == NULL);
	T_CHECK(PadMap_DefaultFor(K_BTN_SOUTH_ALT) == NULL);
	T_CHECK(PadMap_DefaultFor('a') == NULL);
}

TEST(padmap_holds_the_touch_defaults)
{
	const int *keys;
	int i, j, n = PadMap_TouchKeys(&keys);

	T_EQ_INT(n, 12);

	for (i = 0; i < n; i++)
	{
		T_CHECK(PadMap_DefaultFor(keys[i]) != NULL);

		for (j = 0; j < i; j++)
		{
			T_CHECK(keys[j] != keys[i]);
		}
	}
}

/* TASK342: moved from test_touch.c (touch_default_bindings_are_the_gamepad_set),
   the key names as their K_ codes, in the same order */
TEST(padmap_touch_defaults_are_the_gamepad_set)
{
	static const struct
	{
		int key;
		const char *cmd;
	} want[] = {
		{ K_TRIG_RIGHT, "+attack" },
		{ K_BTN_SOUTH, "+moveup" },
		{ K_BTN_EAST, "+movedown" },
		{ K_BTN_NORTH, "weapnext" },
		{ K_BTN_WEST, "invuse" },
		{ K_SHOULDER_LEFT, "weapprev" },
		{ K_SHOULDER_RIGHT, "weapnext" },
		{ K_BTN_BACK, "inven" },
		{ K_DPAD_LEFT, "invprev" },
		{ K_DPAD_RIGHT, "invnext" },
		{ K_DPAD_UP, "cmd help" },
		{ K_BTN_MISC1, "toggleconsole" }
	};
	const int *keys;
	int i, n = (int)(sizeof(want) / sizeof(want[0]));

	T_EQ_INT(PadMap_TouchKeys(&keys), n);

	for (i = 0; i < n; i++)
	{
		T_EQ_INT(keys[i], want[i].key);
		T_REQUIRE(PadMap_DefaultFor(keys[i]) != NULL);
		T_EQ_STR(PadMap_DefaultFor(keys[i]), want[i].cmd);
	}
}

/*
 * TASK359: with the keys the first start binds, every button zone of the
 * game does something: the key of the pad button it presses (sdl3.c hands
 * button b to the bindings as K_JOY_FIRST_BTN + b, and Start as Escape) is
 * one of them. The three zones that came last, with their keys by name, and
 * (TASK364) the two weapon buttons while the inventory is open.
 */
TEST(padmap_every_touch_zone_presses_a_key_the_first_start_binds)
{
	static const struct
	{
		int open;	/* the inventory */
		int zone;
		int key;
		const char *cmd;
	} added[] = {
		{ 0, TZ_INVEN, K_BTN_BACK, "inven" },
		{ 0, TZ_HELP, K_DPAD_UP, "cmd help" },
		{ 0, TZ_PREVWEAP, K_SHOULDER_LEFT, "weapprev" },
		{ 0, TZ_NEXTWEAP, K_BTN_NORTH, "weapnext" },
		{ 1, TZ_INVEN, K_BTN_BACK, "inven" },
		{ 1, TZ_USE, K_BTN_WEST, "invuse" },
		{ 1, TZ_PREVWEAP, K_DPAD_LEFT, "invprev" },
		{ 1, TZ_NEXTWEAP, K_DPAD_RIGHT, "invnext" }
	};
	const touch_rect_t safe = { 62, 0, 750, 382 };
	static touch_t t;
	const int *keys;
	int r, z, i, b, n = PadMap_TouchKeys(&keys);

	for (r = 2 * TZ_FIRE; r < 2 * TZ_COUNT; r++)
	{
		const int open = r % 2;
		int axes[TOUCH_NUM_AXES], key = -1, bound = 0;
		const touch_rect_t *at = &t.layout.zone[r / 2];
		uint32_t buttons;

		z = r / 2;
		memset(&t, 0, sizeof(t));
		Touch_SetLayout(&t, safe, 1.0f, 0);
		Touch_SetInven(&t, open);
		Touch_Down(&t, 1, at->x + at->w * 0.5f, at->y + at->h * 0.5f);
		Touch_Output(&t, axes, &buttons);

		for (b = 0; b < TOUCH_NUM_BUTTONS; b++)
		{
			if (buttons == 1u << b)
			{
				key = K_JOY_FIRST_BTN + b;
			}
		}

		if (axes[TOUCH_AXIS_RTRIG] == TOUCH_AXIS_MAX)
		{
			key = K_TRIG_RIGHT;
		}

		for (i = 0; i < n; i++)
		{
			bound |= keys[i] == key;
		}

		/* the menu button is Start, which is Escape and in no list */
		if (z == TZ_MENU)
		{
			T_EQ_INT(key, K_BTN_START);
			T_CHECK(!bound);
			continue;
		}

		if (!bound)
		{
			t_fail(__FILE__, __LINE__, "zone %d, inventory %d: presses key %d, which the first start leaves unbound",
				z, open, key);
		}

		for (i = 0; i < (int)(sizeof(added) / sizeof(added[0])); i++)
		{
			if (added[i].zone == z && added[i].open == open)
			{
				T_EQ_INT(key, added[i].key);
				T_EQ_STR(PadMap_DefaultFor(key), added[i].cmd);
			}
		}
	}
}

static char *t_binds[K_LAST];

static void
T_Pm_Clear(void)
{
	memset(t_binds, 0, sizeof(t_binds));
}

TEST(padmap_untouched_definition)
{
	const char *cmd;
	int i, key;

	/* nothing bound */
	T_Pm_Clear();
	T_CHECK(PadMap_Untouched(t_binds));

	/* the keyboard and the mouse do not count */
	t_binds['w'] = "+forward";
	t_binds[K_MOUSE1] = "+attack";
	T_CHECK(PadMap_Untouched(t_binds));

	/* an empty binding is no binding */
	t_binds[K_PADDLE_LEFT_2] = "";
	T_CHECK(PadMap_Untouched(t_binds));

	/* every default in place (as on an iPad with the touch defaults) */
	for (i = 0; PadMap_Default(i, &key, &cmd); i++)
	{
		t_binds[key] = (char *)cmd;
	}

	T_CHECK(PadMap_Untouched(t_binds));

	/* one default changed: the person's */
	t_binds[K_BTN_SOUTH] = "+attack";
	T_CHECK(!PadMap_Untouched(t_binds));

	/* a key the table leaves alone, bound: the person's */
	T_Pm_Clear();
	t_binds[K_PADDLE_LEFT_2] = "+moveup";
	T_CHECK(!PadMap_Untouched(t_binds));

	/* the first and the last gamepad key, and an _ALT one, count */
	T_Pm_Clear();
	t_binds[K_JOY_FIRST_BTN] = "echo mine";
	T_CHECK(!PadMap_Untouched(t_binds));
	T_Pm_Clear();
	t_binds[K_LAST - 1] = "+attack";
	T_CHECK(!PadMap_Untouched(t_binds));
	T_Pm_Clear();
	t_binds[K_BTN_SOUTH_ALT] = "+moveup";
	T_CHECK(!PadMap_Untouched(t_binds));
}

TEST(padmap_face_names_as_printed)
{
	static const char *const xbox[] = { "A", "B", "X", "Y" };
	static const char *const ps[] = { "CROSS", "CIRCLE", "SQUARE", "TRIANGLE" };
	static const int face[] = { K_BTN_SOUTH, K_BTN_EAST, K_BTN_WEST, K_BTN_NORTH };
	int i;

	for (i = 0; i < 4; i++)
	{
		T_EQ_STR(PadMap_StyleName(face[i], LBL_XBOX), xbox[i]);
		T_EQ_STR(PadMap_StyleName(face[i], LBL_PLAYSTATION), ps[i]);
		T_CHECK(PadMap_StyleName(face[i], LBL_SDL) == NULL);
	}

	T_EQ_STR(PadMap_StyleName(K_TRIG_RIGHT, LBL_XBOX), "RT");
	T_EQ_STR(PadMap_StyleName(K_TRIG_RIGHT, LBL_PLAYSTATION), "R2");
	T_EQ_STR(PadMap_StyleName(K_SHOULDER_LEFT, LBL_PLAYSTATION), "L1");
	T_EQ_STR(PadMap_StyleName(K_BTN_MISC1, LBL_XBOX), "SHARE");
	T_EQ_STR(PadMap_StyleName(K_BTN_SOUTH, LBL_SWITCH), "B");
}

TEST(padmap_names_cover_every_button)
{
	static const int styles[] = { LBL_XBOX, LBL_PLAYSTATION, LBL_SWITCH };
	const char *cmd, *name;
	int s, k, i, key;

	for (s = 0; s < 3; s++)
	{
		for (k = K_JOY_FIRST_BTN; k < K_JOY_FIRST_BTN_ALT; k++)
		{
			int sdl_only = (k >= K_DPAD_UP && k <= K_DPAD_RIGHT) || k == K_BTN_START ||
				(k >= K_TOUCHPAD && k <= K_BTN_MISC6);

			name = PadMap_StyleName(k, styles[s]);

			if (sdl_only)
			{
				/* the SDL name is shown (DP_UP and so on) */
				T_CHECK(name == NULL);
			}
			else
			{
				T_CHECK(name != NULL && name[0] != 0);
			}
		}

		/* every key of the table has a name in every style, or is the d-pad */
		for (i = 0; PadMap_Default(i, &key, &cmd); i++)
		{
			name = PadMap_StyleName(key, styles[s]);
			T_CHECK((name && name[0]) || (key >= K_DPAD_UP && key <= K_DPAD_RIGHT));
		}

		/* not a gamepad key, or an _ALT one: none */
		T_CHECK(PadMap_StyleName('a', styles[s]) == NULL);
		T_CHECK(PadMap_StyleName(K_BTN_SOUTH_ALT, styles[s]) == NULL);
	}

	/* a style out of range: none */
	T_CHECK(PadMap_StyleName(K_BTN_SOUTH, LBL_MAX_COUNT) == NULL);
	T_CHECK(PadMap_StyleName(K_BTN_SOUTH, -1) == NULL);
}

TEST(padmap_label_style)
{
	/* detected */
	T_EQ_INT(PadMap_LabelStyle(-1, 1, 0, LBL_PLAYSTATION), LBL_PLAYSTATION);
	T_EQ_INT(PadMap_LabelStyle(-1, 1, 0, LBL_XBOX), LBL_XBOX);
	T_EQ_INT(PadMap_LabelStyle(-1, 1, 0, LBL_SWITCH), LBL_SWITCH);
	/* unknown: Xbox */
	T_EQ_INT(PadMap_LabelStyle(-1, 1, 0, LBL_SDL), LBL_XBOX);
	/* no controller, or the touch pad: SDL, as before */
	T_EQ_INT(PadMap_LabelStyle(-1, 0, 0, LBL_SDL), LBL_SDL);
	T_EQ_INT(PadMap_LabelStyle(-1, 1, 1, LBL_SDL), LBL_SDL);
	/* chosen by the person, whatever is connected */
	T_EQ_INT(PadMap_LabelStyle(LBL_SDL, 1, 0, LBL_PLAYSTATION), LBL_SDL);
	T_EQ_INT(PadMap_LabelStyle(LBL_PLAYSTATION, 0, 0, LBL_SDL), LBL_PLAYSTATION);
	T_EQ_INT(PadMap_LabelStyle(LBL_SWITCH, 1, 1, LBL_XBOX), LBL_SWITCH);
	/* out of range: SDL */
	T_EQ_INT(PadMap_LabelStyle(LBL_MAX_COUNT, 1, 0, LBL_XBOX), LBL_SDL);
}
