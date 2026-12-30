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
 * The binding presets (TASK337, src/client/input/keypreset.c): the
 * tables, then the plan, the apply and the undo.
 *
 * - That both reach every command of the controls menu's Keys page is in
 *   test_menu_saved.c, which has the menu's own list (TASK345).
 * - No key is in a table twice, and every row is in scope.
 * - No row binds Escape, the grave, tilde or caret characters or
 *   K_CONSOLE, and a gamepad key is never in a keyboard table.
 * - The tables, and the controller's default mapping (padmap.c), are the
 *   ones doc/020_installation.md shows, row for row: the test reads the
 *   manual, and holds no copy of a table (TASK345).
 * - A plan lists every change of a preset and nothing else, from the
 *   player's own bindings; the apply writes it; the undo puts back all
 *   three slots of every key (in effect, the player's, the owner).
 *
 * =======================================================================
 */

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/input.h"
#include "../../src/client/input/header/keypreset.h"
#include "../../src/client/input/header/padmap.h"

void Z_Stats_f(void);           /* src/common/zone.c */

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
 * The three tables of doc/020_installation.md: the default mapping of a
 * controller, and the two keyboard presets. Each is read from the manual
 * and compared with the source, both ways: a row that is changed, dropped,
 * added or moved on either side fails. The manual's words for an action
 * are its own, and the source has none to compare them with.
 */
#define KP_MANUAL "doc/020_installation.md"
#define KP_MANUAL_ROWS 64

typedef struct
{
	int line;
	char cell[4][64];
} kp_manual_t;

/* The keys that the manual calls by another name than the character or,
   on a controller, the name printed on the button. */
static const struct
{
	const char *name;
	int key;
} kp_key_names[] = {
	{ "Space", K_SPACE }, { "Tab", K_TAB }, { "Enter", K_ENTER },
	{ "Backspace", K_BACKSPACE }, { "Shift", K_SHIFT }, { "Ctrl", K_CTRL },
	{ "Alt", K_ALT }, { "Insert", K_INS }, { "Delete", K_DEL },
	{ "Page Down", K_PGDN }, { "Page Up", K_PGUP }, { "Home", K_HOME },
	{ "End", K_END }, { "F1", K_F1 }, { "up arrow", K_UPARROW },
	{ "down arrow", K_DOWNARROW }, { "left arrow", K_LEFTARROW },
	{ "right arrow", K_RIGHTARROW }, { "Mouse 1", K_MOUSE1 },
	{ "Mouse 2", K_MOUSE2 }, { "Mouse 3", K_MOUSE3 },
	{ "wheel up", K_MWHEELUP }, { "wheel down", K_MWHEELDOWN },
	{ "d-pad up", K_DPAD_UP }, { "d-pad down", K_DPAD_DOWN },
	{ "d-pad left", K_DPAD_LEFT }, { "d-pad right", K_DPAD_RIGHT },
	{ "RS (press)", K_STICK_RIGHT }
};

/* The key of a cell, or -1. style is the controller's (LBL_XBOX,
   LBL_PLAYSTATION), or -1 for a keyboard table. */
static int
kp_manual_key(const char *cell, int style)
{
	size_t i;
	int k;

	for (i = 0; i < sizeof(kp_key_names) / sizeof(kp_key_names[0]); i++)
	{
		if (!strcmp(cell, kp_key_names[i].name))
		{
			return kp_key_names[i].key;
		}
	}

	if (style < 0)
	{
		return cell[0] == '`' && cell[1] && cell[2] == '`' && !cell[3] ? cell[1] : -1;
	}

	for (k = K_JOY_FIRST_BTN; k < K_JOY_FIRST_BTN_ALT; k++)
	{
		const char *name = PadMap_StyleName(k, style);

		if (name && !Q_stricmp(cell, name))
		{
			return k;
		}
	}

	return -1;
}

/* The rows between the line that starts with from and the next one that
   starts with to. The first two are the header, which must be head, and
   the line under it; every other line that starts with a "|" is a row. */
static int
kp_manual_rows(const char *from, const char *to, const char *head, int ncells, kp_manual_t *rows)
{
	char line[1024];
	int num = 0, seen = 0, n = 0, c;
	qboolean in = false, ended = false;
	FILE *f = fopen(KP_MANUAL, "r");

	T_REQUIRE(f != NULL);

	while (!ended && fgets(line, sizeof(line), f))
	{
		char *at = line + strspn(line, " \t");

		num++;
		line[strcspn(line, "\r\n")] = 0;

		if (!in)
		{
			in = !strncmp(line, from, strlen(from));
			continue;
		}

		ended = !strncmp(line, to, strlen(to));

		if (ended || *at != '|')
		{
			continue;
		}

		if (++seen == 1)
		{
			T_EQ_STR(at, head);
		}

		if (seen <= 2)
		{
			continue;
		}

		if (n >= KP_MANUAL_ROWS)
		{
			fclose(f);
		}

		T_REQUIRE(n < KP_MANUAL_ROWS);
		memset(&rows[n], 0, sizeof(rows[n]));
		rows[n].line = num;

		for (c = 0; c < ncells && *at == '|'; c++)
		{
			size_t len;

			at += 1 + strspn(at + 1, " ");
			len = strcspn(at, "|");
			Q_strlcpy(rows[n].cell[c], at, Q_min(len + 1, sizeof(rows[n].cell[c])));
			at += len;

			for (len = strlen(rows[n].cell[c]); len && rows[n].cell[c][len - 1] == ' '; )
			{
				rows[n].cell[c][--len] = 0;
			}
		}

		if (c != ncells || strcmp(at, "|"))
		{
			t_fail(__FILE__, __LINE__, "%s:%d: not a row of %d cells", KP_MANUAL, num, ncells);
		}

		n++;
	}

	fclose(f);
	T_CHECK(in && ended);
	return n;
}

/* The manual's table against the preset's, or KEYPRESET_PAD's: padmap.c. */
static void
kp_manual_check(int preset, const char *from, const char *to)
{
	static kp_manual_t rows[KP_MANUAL_ROWS];
	const qboolean pad = preset == KEYPRESET_PAD;
	const int n = kp_manual_rows(from, to, pad ? "| button (Xbox) | PlayStation | command | action |" :
		"| key | command | action |", pad ? 4 : 3, rows);
	int i;

	T_CHECK(n > 0);

	for (i = 0; ; i++)
	{
		const char *cmd = NULL, *shown;
		char want[64];
		int key = -1;
		const qboolean has = pad ? PadMap_Default(i, &key, &cmd) : KeyPreset_Row(preset, i, &key, &cmd);

		if (i >= n && !has)
		{
			break;
		}

		if (i >= n)
		{
			t_fail(__FILE__, __LINE__, "%s, \"%s\": no row %d, which the source has: key %d, %s",
				KP_MANUAL, from, i + 1, key, cmd);
			continue;
		}

		if (!has)
		{
			t_fail(__FILE__, __LINE__, "%s:%d: row %d, \"%s\", is not in the source",
				KP_MANUAL, rows[i].line, i + 1, rows[i].cell[0]);
			continue;
		}

		if (kp_manual_key(rows[i].cell[0], pad ? LBL_XBOX : -1) != key ||
			(pad && kp_manual_key(rows[i].cell[1], LBL_PLAYSTATION) != key))
		{
			t_fail(__FILE__, __LINE__, "%s:%d: \"%s\"%s%s is not key %d, which row %d of the source has",
				KP_MANUAL, rows[i].line, rows[i].cell[0], pad ? " or " : "",
				pad ? rows[i].cell[1] : "", key, i + 1);
		}

		shown = rows[i].cell[pad ? 2 : 1];
		snprintf(want, sizeof(want), "`%s`", cmd);

		if (strcmp(shown, want))
		{
			t_fail(__FILE__, __LINE__, "%s:%d: \"%s\" has %s, the source %s",
				KP_MANUAL, rows[i].line, rows[i].cell[0], shown, want);
		}

		T_CHECK(rows[i].cell[pad ? 3 : 2][0] != 0);
	}
}

TEST(keypreset_tables_are_the_manuals)
{
	kp_manual_check(KEYPRESET_WASD, "WASD with mouse look:", "Classic Quake II, the keys");
	kp_manual_check(KEYPRESET_CLASSIC, "Classic Quake II, the keys", "## ");
}

TEST(keypreset_pad_table_is_the_manuals)
{
	kp_manual_check(KEYPRESET_PAD, "## Controllers", "## ");
}

/*
 * The plan, the apply and the undo. The bindings are the real
 * src/client/keybind.c; a server's come from server text run through the
 * real command buffer. cl_keyboard.c's Key_WriteBindings is not linked:
 * the bind lines it writes are Key_WriteBindingLines's, checked here.
 */
typedef struct
{
	int key;
	const char *cmd;
} kp_row_t;

#define KP_N(r) ((int)(sizeof(r) / sizeof((r)[0])))

static keyplan_t kp_plan;	/* zeroed, as a plan starts */

/* stuff/yq2.cfg's bindings, and Escape's from default.cfg */
static const kp_row_t kp_stock[] = {
	{ '1', "use Blaster" }, { '2', "use Shotgun" },
	{ '3', "use Super Shotgun" }, { '4', "use Machinegun" },
	{ '5', "use Chaingun" }, { '6', "use Grenade Launcher" },
	{ '7', "use Rocket Launcher" }, { '8', "use HyperBlaster" },
	{ '9', "use Railgun" }, { '0', "use BFG10K" },
	{ K_MOUSE1, "+attack" }, { 'd', "+back" }, { 'e', "+forward" },
	{ 's', "+moveleft" }, { 'a', "+left" }, { 'f', "+moveright" },
	{ 'g', "+right" }, { K_TAB, "inven" }, { K_ENTER, "invuse" },
	{ 'o', "invprev" }, { 'p', "invnext" }, { K_BACKSPACE, "invdrop" },
	{ K_MWHEELDOWN, "weapprev" }, { K_MWHEELUP, "weapnext" },
	{ 'q', "use quad damage" }, { 'w', "use power shield" },
	{ K_SHIFT, "+speed" }, { K_SPACE, "+movedown" },
	{ K_MOUSE2, "+moveup" }, { K_PAUSE, "pause" }, { K_F1, "cmd help" },
	{ K_F5, "echo Quick Saving...; wait; save quick" },
	{ K_F9, "echo Quick Loading...; wait; load quick" },
	{ K_F12, "screenshot" }, { 't', "messagemode" },
	{ K_ESCAPE, "togglemenu" }
};

/* A controller with one stale button, a custom one, a paddle and the
   _ALT layer in use. */
static const kp_row_t kp_pad[] = {
	{ K_TRIG_RIGHT, "+attack" }, { K_BTN_SOUTH, "+movedown" },
	{ K_STICK_LEFT, "+moveup" }, { K_BTN_MISC2, "use Railgun" },
	{ K_PADDLE_RIGHT_1, "+moveup" }, { K_PADDLE_LEFT_2, "+speed" },
	{ K_BTN_SOUTH_ALT, "+moveup" }, { K_TRIG_RIGHT_ALT, "centerview" },
	{ K_SHOULDER_LEFT, "+joyaltselector" }
};

static void
T_Kp_Bind_f(void)
{
	Key_SetBinding(atoi(Cmd_Argv(1)), Cmd_Argv(2));
}

/* The three under server text: nothing happens. */
static void
T_Kp_Run_f(void)
{
	T_CHECK(Cbuf_ExecutingServerText());
	T_EQ_INT(KeyPreset_Plan(atoi(Cmd_Argv(1)), &kp_plan), 0);
	T_EQ_INT(KeyPreset_Apply(&kp_plan), 0);
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 0);
}

static void
kp_server_line(const char *text)
{
	Cbuf_AddServerText(text);
	Cbuf_Execute();
}

static void
kp_server_bind(int key, const char *body)
{
	char line[256];

	snprintf(line, sizeof(line), "t_kp_bind %d \"%s\"\n", key, body);
	kp_server_line(line);
}

static void
kp_bind_rows(const kp_row_t *rows, int n)
{
	int i;

	for (i = 0; i < n; i++)
	{
		Key_SetBinding(rows[i].key, rows[i].cmd);
	}
}

static void
kp_setup(void)
{
	Cmd_AddCommand("t_kp_bind", T_Kp_Bind_f);
	Cmd_AddCommand("t_kp_run", T_Kp_Run_f);
	Cmd_AddCommand("unbindall", Key_UnbindAll);
	Key_FreeBindings();
	KeyPreset_FreePlan(&kp_plan);
}

static void
kp_teardown(void)
{
	KeyPreset_FreePlan(&kp_plan);
	T_CHECK(kp_plan.num == 0 && kp_plan.changes[0].was.player == NULL);
	Key_FreeBindings();
	Cmd_RemoveCommand("t_kp_bind");
	Cmd_RemoveCommand("t_kp_run");
	Cmd_RemoveCommand("unbindall");
}

static const char *
kp_text(const char *s)
{
	return s ? s : "";
}

/* What the plan makes of key ("" a clear), or NULL when it is not listed. */
static const char *
kp_to(int key)
{
	int i;

	for (i = 0; i < kp_plan.num; i++)
	{
		if (kp_plan.changes[i].key == key)
		{
			return kp_plan.changes[i].to;
		}
	}

	return NULL;
}

/* The bind lines config.cfg would get now. */
static void
kp_written(char *out, size_t len)
{
	char path[MAX_OSPATH];
	size_t n;
	FILE *f;

	snprintf(path, sizeof(path), "%s/t_kp_written.cfg", t_tmpdir());
	f = fopen(path, "w+");
	T_REQUIRE(f != NULL);
	Key_WriteBindingLines(f);
	rewind(f);
	n = fread(out, 1, len - 1, f);
	out[n] = 0;
	fclose(f);
}

static keysaved_t kp_before[K_LAST];

/* Saves all three slots of every key, or frees what was saved. */
static void
kp_snap(qboolean save)
{
	int k;

	for (k = 0; k < K_LAST; k++)
	{
		Key_SaveBinding(save ? k : -1, &kp_before[k]);
	}
}

/* Every slot of every key is as saved: NULL is not "". */
static void
kp_check_snap(void)
{
	keysaved_t now = { 0 };
	int k;

	for (k = 0; k < K_LAST; k++)
	{
		const keysaved_t *b = &kp_before[k];

		Key_SaveBinding(k, &now);
		T_EQ_STR(kp_text(now.inuse), kp_text(b->inuse));
		T_EQ_STR(kp_text(now.player), kp_text(b->player));
		T_CHECK(!now.inuse == !b->inuse && !now.player == !b->player);
		T_EQ_INT(now.server, b->server);
	}

	Key_FreeSaved(&now);
}

static void
kp_zone(char *out, size_t len)
{
	t_console_reset();
	Z_Stats_f();
	T_CONSOLE_HAS(" blocks");
	Q_strlcpy(out, t_console(), len);
}

/*
 * Plans preset, checks that the plan is rows (in key order, each with the
 * binding the player had), applies it, and checks every key: a listed one
 * holds its new binding as the player's in all three slots, any other is
 * as it was. Then the undo gives back every slot and config.cfg's lines,
 * once, and the zone has the bytes and blocks it had.
 */
static void
kp_round_trip(int preset, const kp_row_t *rows, int n)
{
	char cfg[8192], cfg2[8192], zone[256], zone2[256];
	int i, k;

	kp_snap(true);
	KeyPreset_FreePlan(&kp_plan);
	kp_written(cfg, sizeof(cfg));
	kp_zone(zone, sizeof(zone));

	KeyPreset_Plan(KEYPRESET_CLASSIC, &kp_plan);
	T_EQ_INT(KeyPreset_Plan(preset, &kp_plan), n);
	T_REQUIRE(kp_plan.num == n);
	kp_check_snap();

	for (i = 0; i < n; i++)
	{
		T_EQ_INT(kp_plan.changes[i].key, rows[i].key);
		T_EQ_STR(kp_plan.changes[i].to, rows[i].cmd);
		T_EQ_STR(kp_text(kp_plan.changes[i].was.player),
			kp_text(kp_before[rows[i].key].player));
	}

	T_EQ_INT(KeyPreset_Apply(&kp_plan), n);

	for (k = 0; k < K_LAST; k++)
	{
		const char *to = kp_to(k);

		T_EQ_STR(kp_text(keybindings[k]), to ? to : kp_text(kp_before[k].inuse));
		T_EQ_STR(Key_PlayerBinding(k), to ? to : kp_text(kp_before[k].player));
		T_EQ_INT(Key_BindingIsServer(k), to ? false : kp_before[k].server);
	}

	T_EQ_INT(KeyPreset_Undo(&kp_plan), n);
	kp_check_snap();
	kp_written(cfg2, sizeof(cfg2));
	T_EQ_STR(cfg2, cfg);

	/* a second undo has nothing to put back */
	Key_SetBinding('w', "say after");
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 0);
	T_EQ_STR(keybindings['w'], "say after");
	Key_RestoreBinding('w', &kp_before['w']);

	KeyPreset_FreePlan(&kp_plan);
	kp_zone(zone2, sizeof(zone2));
	T_EQ_STR(zone2, zone);
	kp_snap(false);
}

/*
 * The plan that preset makes of the bindings there are now, in key order:
 * the rows of its table that the player does not have already, and the
 * keys of cleared, each to "".
 */
static int
kp_want(int preset, const int *cleared, int num, kp_row_t *rows)
{
	int i, k, n = 0;

	for (k = 0; k < K_LAST; k++)
	{
		const char *to = KeyPreset_Target(preset, k);

		for (i = 0; i < num && !to; i++)
		{
			to = cleared[i] == k ? "" : NULL;
		}

		if (to && strcmp(to, Key_PlayerBinding(k)))
		{
			rows[n].key = k;
			rows[n++].cmd = to;
		}
	}

	return n;
}

static const int kp_wasd_clears[] = { 'f', K_MOUSE2 };

/* g (+right) stays: WASD gives +right to no key. The weapon keys, F1,
   quick save and load, Enter, o, p and Escape stay too. */
TEST(keypreset_plan_wasd_over_stock)
{
	kp_row_t want[K_LAST];

	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	T_REQUIRE(kp_want(KEYPRESET_WASD, kp_wasd_clears, KP_N(kp_wasd_clears), want) == 13);
	kp_round_trip(KEYPRESET_WASD, want, 13);

	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	T_EQ_STR(keybindings['1'], "use Blaster");
	T_EQ_STR(keybindings['0'], "use BFG10K");
	T_EQ_STR(keybindings[K_F1], "cmd help");
	T_EQ_STR(keybindings[K_F5], "echo Quick Saving...; wait; save quick");
	T_EQ_STR(keybindings[K_F9], "echo Quick Loading...; wait; load quick");
	T_EQ_STR(keybindings['g'], "+right");
	T_EQ_STR(keybindings[K_ESCAPE], "togglemenu");

	/* the bindings are the preset's now: an empty plan, nothing to apply
	   and nothing to undo */
	T_EQ_INT(KeyPreset_Plan(KEYPRESET_WASD, &kp_plan), 0);
	T_EQ_INT(KeyPreset_Apply(&kp_plan), 0);
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 0);
	T_EQ_STR(keybindings['w'], "+forward");
	kp_teardown();
}

/* Classic gives +left and +right to the arrows, so a's becomes +lookup
   and g is cleared. */
TEST(keypreset_plan_classic_over_stock)
{
	static const int cleared[] = { 'd', 'e', 'f', 'g', 's', K_MOUSE2 };
	kp_row_t want[K_LAST];

	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	T_REQUIRE(kp_want(KEYPRESET_CLASSIC, cleared, KP_N(cleared), want) == 26);
	kp_round_trip(KEYPRESET_CLASSIC, want, 26);
	kp_teardown();
}

/* The defaults over a used controller: the stale button is cleared, the
   custom one, the paddles and the _ALT layer stay, and so does every
   keyboard key, a movement one too. */
TEST(keypreset_plan_pad)
{
	static const int cleared[] = { K_STICK_LEFT };
	kp_row_t want[K_LAST];

	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	kp_bind_rows(kp_pad, KP_N(kp_pad));
	T_REQUIRE(kp_want(KEYPRESET_PAD, cleared, KP_N(cleared), want) == 15);
	kp_round_trip(KEYPRESET_PAD, want, 15);
	kp_teardown();
}

/* On empty bindings a preset is its whole table, two keys on one command
   (classic's +attack and +lookup) included; planned again it is empty. */
TEST(keypreset_plan_empty_and_equal)
{
	int p, k;

	for (p = KEYPRESET_WASD; p <= KEYPRESET_PAD; p++)
	{
		int n = p == KEYPRESET_PAD ? 15 : KeyPreset_Count(p);

		kp_setup();
		T_EQ_INT(KeyPreset_Plan(p, &kp_plan), n);
		T_EQ_INT(KeyPreset_Apply(&kp_plan), n);

		for (k = 0; k < K_LAST; k++)
		{
			T_EQ_STR(Key_PlayerBinding(k), kp_text(KeyPreset_Target(p, k)));
		}

		T_EQ_INT(KeyPreset_Plan(p, &kp_plan), 0);
		kp_teardown();
	}

	/* no such preset */
	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	T_EQ_INT(KeyPreset_Plan(-1, &kp_plan), 0);
	kp_teardown();
}

/*
 * Classic gives a key to each of the 15 movement and look commands of the
 * Keys page: every further key on one of them is cleared, however many. A
 * further key on another command classic binds is not, nor one whose
 * binding only starts with the command, nor one out of scope.
 */
TEST(keypreset_plan_clears_only_stale_keys)
{
	static const char *const cmds[] = {
		"+forward", "+back", "+left", "+right", "+speed", "+moveleft",
		"+moveright", "+strafe", "+lookup", "+lookdown", "centerview",
		"+mlook", "+klook", "+moveup", "+movedown", "+forward",
		"+attack", "weapnext", "inven", "invuse", "invdrop", "invprev",
		"invnext", "cmd help", "+forward; say go"
	};
	int i;

	kp_setup();
	Key_SetBinding('`', "+forward");
	Key_SetBinding(K_BTN_SOUTH, "+forward");

	for (i = 0; i < KP_N(cmds); i++)
	{
		Key_SetBinding(K_SC_A + i, cmds[i]);
	}

	T_EQ_INT(KeyPreset_Plan(KEYPRESET_CLASSIC, &kp_plan), 26 + 16);

	for (i = 0; i < KP_N(cmds); i++)
	{
		const char *to = kp_to(K_SC_A + i);

		T_CHECK(i < 16 ? to && !to[0] : !to);
	}

	kp_teardown();
}

/*
 * A key the preset sets and a server owns: the change shows the player's
 * own binding, the key becomes the player's with the preset's command,
 * config.cfg saves that and nothing of the server's, and the undo gives
 * the server's binding back as the server's. That holds for a key whose
 * saved binding is the preset's already: a press runs the server's.
 */
TEST(keypreset_server_key_set)
{
	static const kp_row_t want[] = {
		{ 'w', "+forward" }, { 'x', "centerview" }, { K_MOUSE1, "+attack" }
	};
	char out[8192];

	kp_setup();
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	Key_SetBinding('w', "use power shield");
	Key_SetBinding('x', "");
	kp_server_bind('w', "say server");
	kp_server_bind('x', "say server");
	kp_server_bind(K_MOUSE1, "say server");
	T_CHECK(Key_BindingIsServer('w') && Key_BindingIsServer(K_MOUSE1));

	kp_round_trip(KEYPRESET_WASD, want, KP_N(want));
	T_EQ_STR(keybindings['w'], "say server");
	T_CHECK(Key_BindingIsServer('w'));

	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	kp_written(out, sizeof(out));
	T_CHECK(strstr(out, "bind w \"+forward\"\n") != NULL);
	T_CHECK(strstr(out, "bind x \"centerview\"\n") != NULL);
	T_CHECK(strstr(out, "say server") == NULL);
	kp_teardown();
}

static void
kp_key_applies(int key)
{
	(void)key;
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
}

static void
kp_Key_f(void)
{
	IN_KeyEvent(K_ENTER, true, true);
}

/* A menu applies the preset on a key that the client reads while a
   server's line runs: the player's, as at any other time (FIX457). */
TEST(keypreset_applied_during_a_servers_line)
{
	char out[8192];

	kp_setup();
	kp_server_bind('w', "say server");
	Cmd_AddCommand("t_kp_key", kp_Key_f);
	stub_key_does = kp_key_applies;
	kp_server_line("t_kp_key\n");
	stub_key_does = NULL;
	Cmd_RemoveCommand("t_kp_key");
	T_EQ_STR(keybindings['w'], "+forward");
	T_CHECK(!Key_BindingIsServer('w'));
	kp_written(out, sizeof(out));
	T_CHECK(strstr(out, "bind w \"+forward\"\n") != NULL);
	T_CHECK(strstr(out, "say server") == NULL);
	kp_teardown();
}

/* After a server's unbindall no key of the player's works: the preset
   gives back every key it names, and the others stay the server's. The
   player's texts are the same before and after, yet a second apply does
   nothing, so the undo still has the server's binding. */
TEST(keypreset_server_unbindall)
{
	kp_setup();
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	Key_SetBinding('1', "use Blaster");
	kp_server_line("unbindall\n");

	T_EQ_INT(KeyPreset_Plan(KEYPRESET_WASD, &kp_plan), 18);
	KeyPreset_Apply(&kp_plan);
	T_EQ_STR(keybindings['w'], "+forward");
	T_EQ_STR(keybindings['1'], "");
	T_EQ_STR(Key_PlayerBinding('1'), "use Blaster");

	T_EQ_INT(KeyPreset_Apply(&kp_plan), 0);
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 18);
	T_EQ_STR(keybindings['w'], "");
	T_CHECK(Key_BindingIsServer('w'));
	kp_teardown();
}

/*
 * A key the server owns and the table does not name. The player's saved
 * binding is stale: it is listed and cleared, and the key is unbound, as
 * the plan says. The player saved nothing stale: what the server bound is
 * not the player's to judge, a movement command too, and the key stays
 * the server's; no server text reaches config.cfg.
 */
TEST(keypreset_server_key_clear)
{
	static const kp_row_t want[] = { { K_UPARROW, "" } };
	char out[8192];

	kp_setup();
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	Key_SetBinding(K_UPARROW, "+forward");
	Key_SetBinding('k', "kill");
	kp_server_bind(K_UPARROW, "say server");
	kp_server_bind('i', "+forward");
	kp_server_bind('k', "+back");

	kp_round_trip(KEYPRESET_WASD, want, KP_N(want));

	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	T_CHECK(Key_BindingIsServer('i') && Key_BindingIsServer('k'));
	kp_written(out, sizeof(out));
	T_CHECK(strstr(out, "UPARROW") == NULL && strstr(out, "say server") == NULL);
	T_CHECK(strstr(out, "bind i ") == NULL);
	T_CHECK(strstr(out, "bind k \"kill\"\n") != NULL);
	kp_teardown();
}

/* A plan the player's bindings have moved on from is not written: it
   would lose a binding it never listed. A server's write is no reason. */
TEST(keypreset_apply_refuses_an_old_plan)
{
	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	Key_SetBinding('x', "say mine");
	T_EQ_INT(KeyPreset_Apply(&kp_plan), 0);
	T_EQ_STR(keybindings['x'], "say mine");
	T_EQ_STR(keybindings['w'], "use power shield");
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 0);

	Key_SetBinding('x', "");
	kp_server_bind('w', "say server");
	T_EQ_INT(KeyPreset_Apply(&kp_plan), 13);

	/* applied already: a second apply would forget what there was */
	T_EQ_INT(KeyPreset_Apply(&kp_plan), 0);
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 13);
	T_EQ_STR(keybindings['w'], "say server");
	T_CHECK(Key_BindingIsServer('w'));
	T_EQ_STR(Key_PlayerBinding('w'), "use power shield");
	kp_teardown();
}

/* Under server text: no plan, no apply of one there is, no undo. */
TEST(keypreset_nothing_under_server_text)
{
	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));

	kp_server_line("t_kp_run 0\n");
	T_EQ_INT(kp_plan.num, 0);

	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	kp_snap(true);
	kp_server_line("t_kp_run 0\n");
	T_EQ_INT(kp_plan.num, 13);
	kp_check_snap();

	T_EQ_INT(KeyPreset_Apply(&kp_plan), 13);
	kp_server_line("t_kp_run 1\n");
	T_EQ_STR(keybindings['w'], "+forward");
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 13);
	kp_check_snap();
	kp_snap(false);
	kp_teardown();
}

/* A key the player bound after the apply stays; the undo returns how many
   others it put back, none when every key was bound since. Either way the
   plan is empty after it and its texts are freed. */
TEST(keypreset_undo_keeps_a_later_binding)
{
	char zone[256], zone2[256];
	int i;

	kp_setup();
	kp_zone(zone, sizeof(zone));
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	T_EQ_INT(KeyPreset_Apply(&kp_plan), 13);
	Key_SetBinding('x', "say mine");
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 12);
	T_EQ_STR(Key_PlayerBinding('x'), "say mine");

	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	T_EQ_INT(KeyPreset_Apply(&kp_plan), 13);

	for (i = 0; i < 13; i++)
	{
		Key_SetBinding(kp_plan.changes[i].key, "say mine");
	}

	T_EQ_INT(KeyPreset_Undo(&kp_plan), 0);
	T_EQ_STR(Key_PlayerBinding('w'), "say mine");
	T_CHECK(!kp_plan.applied && kp_plan.num == 0);
	Key_FreeBindings();
	kp_zone(zone2, sizeof(zone2));
	T_EQ_STR(zone2, zone);
	kp_teardown();
}

/* What Qcommon_ExecConfigs does inside a server's `game` line; 119 is w. */
static void
T_Kp_Game_f(void)
{
	T_CHECK(Cbuf_ExecutingServerText());
	Cbuf_AddPlayerText("unbindall; t_kp_bind 119 modgun");
	Cbuf_Execute();
}

/* The new directory's binding stays, in config.cfg too. The two keys the
   preset cleared are unbound there as well, so those are put back. */
TEST(keypreset_undo_keeps_a_new_directorys_binding)
{
	char out[8192];

	kp_setup();
	Cmd_AddCommand("t_kp_game", T_Kp_Game_f);
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	kp_server_line("t_kp_game");
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 2);
	T_EQ_STR(Key_PlayerBinding('w'), "modgun");
	kp_written(out, sizeof(out));
	T_CHECK(strstr(out, "bind w \"modgun\"\n") != NULL);
	Cmd_RemoveCommand("t_kp_game");
	kp_teardown();
}

/* A server's own write after the apply stops nothing: a set key, a cleared
   one and one a server owned before get their three slots back. */
TEST(keypreset_undo_after_a_server_write)
{
	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	kp_server_bind('q', "say before");
	kp_snap(true);
	KeyPreset_Plan(KEYPRESET_WASD, &kp_plan);
	KeyPreset_Apply(&kp_plan);
	kp_server_bind('w', "say server");
	kp_server_bind('f', "say server");
	kp_server_bind('q', "say server");
	T_EQ_INT(KeyPreset_Undo(&kp_plan), 13);
	kp_check_snap();
	kp_snap(false);
	kp_teardown();
}

/* The keys that are bound now are what walks() asks for: with each key of the keyboard and the mouse bound to each command in turn. */
static void
kp_walks(const char *name, qboolean (*walks)(void), qboolean mouse3)
{
	static const char *const walk[] = {"+forward", "+back", "+left", "+right", "+moveleft", "+moveright",
		"+lookup", "+lookdown", "centerview", "+mlook", "+klook"};
	static const char *const other[] = {"", "+moveup", "+movedown", "+speed", "+strafe", "+attack", "use Railgun", "+forward; wave 1"};
	int w, key;

	T_CHECK(walks());

	for (key = 0; key < K_LAST; key++)
	{
		char cmd[64];
		qboolean one = false;

		Q_strlcpy(cmd, Key_PlayerBinding(key), sizeof(cmd));

		for (w = 0; w < KP_N(walk); w++)
		{
			one |= !strcmp(cmd, walk[w]);
			Key_SetBinding(key, walk[w]);

			if (walks() != (!strcmp(cmd, walk[w]) || key >= K_JOY_FIRST_BTN || (mouse3 && key == K_MOUSE3 && !w)))
			{
				t_fail(__FILE__, __LINE__, "%s: key %d with %s", name, key, walk[w]);
			}
		}

		for (w = 0; w < KP_N(other); w++)
		{
			Key_SetBinding(key, other[w]);

			if (walks() != !one)
			{
				t_fail(__FILE__, __LINE__, "%s: key %d with \"%s\"", name, key, other[w]);
			}
		}

		Key_SetBinding(key, cmd);
	}
}

/*
 * TASK400: "walks with the keys of 1997" is the classic table and the
 * MOUSE3 of default.cfg, and "with those of a first start" what the layout
 * "WASD and mouse" makes of them. Each key of the keyboard and the mouse,
 * bound to each command that walks, turns or looks where these have another
 * one, and each such key of theirs without its command, is somebody's own
 * choice. A jump, a run, a weapon, a gamepad's button and what a server
 * binds are none, and neither is a line with more than one command.
 */
TEST(keypreset_walks_with_the_keys_of_1997)
{
	const char *cmd;
	int i, key;

	Key_FreeBindings();
	T_CHECK(!KeyPreset_WalksClassic() && !KeyPreset_WalksWasd());

	for (i = 0; KeyPreset_Row(KEYPRESET_WASD, i, &key, &cmd); i++)
	{
		Key_SetBinding(key, cmd);
	}

	/* the layout alone, without the keys of 1997 that it leaves */
	T_CHECK(!KeyPreset_WalksClassic() && !KeyPreset_WalksWasd());
	Key_FreeBindings();

	for (i = 0; KeyPreset_Row(KEYPRESET_CLASSIC, i, &key, &cmd); i++)
	{
		Key_SetBinding(key, cmd);
	}

	kp_walks("1997", KeyPreset_WalksClassic, true);
	T_CHECK(!KeyPreset_WalksWasd());
	Key_SetBinding(K_MOUSE3, "+forward");
	KeyPreset_BindWasd();
	kp_walks("a first start", KeyPreset_WalksWasd, false);
	T_CHECK(!KeyPreset_WalksClassic());
	Key_FreeBindings();

	for (i = 0; KeyPreset_Row(KEYPRESET_CLASSIC, i, &key, &cmd); i++)
	{
		Key_SetBinding(key, cmd);
	}

	Cmd_AddCommand("t_kp_bind", T_Kp_Bind_f);
	kp_server_bind('w', "+forward");
	T_CHECK(KeyPreset_WalksClassic());
	Cmd_RemoveCommand("t_kp_bind");
	Key_FreeBindings();
}
