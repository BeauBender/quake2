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
 * - Both presets reach every command of the controls menu's Keys page
 *   with a key below K_JOY_FIRST_BTN, except the omissions the test
 *   lists with their reasons (classic: weapprev; WASD: turning and
 *   looking by key).
 * - No key is in a table twice, and every row is in scope.
 * - No row binds Escape, the grave, tilde or caret characters or
 *   K_CONSOLE, and a gamepad key is never in a keyboard table.
 * - The tables are the ones doc/020_installation.md shows, row for row.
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

void Z_Stats_f(void);           /* src/common/zone.c */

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

static const kp_row_t kp_wasd_over_stock[] = {
	{ K_SPACE, "+moveup" }, { '[', "invprev" }, { ']', "invnext" },
	{ 'a', "+moveleft" }, { 'c', "+movedown" }, { 'd', "+moveright" },
	{ 'e', "invuse" }, { 'f', "" }, { 'q', "weaplast" }, { 's', "+back" },
	{ 'w', "+forward" }, { 'x', "centerview" }, { K_MOUSE2, "" }
};

/* g (+right) stays: WASD gives +right to no key. The weapon keys, F1,
   quick save and load, Enter, o, p and Escape stay too. */
TEST(keypreset_plan_wasd_over_stock)
{
	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	kp_round_trip(KEYPRESET_WASD, kp_wasd_over_stock, KP_N(kp_wasd_over_stock));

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
	static const kp_row_t want[] = {
		{ K_SPACE, "+moveup" }, { ',', "+moveleft" }, { '.', "+moveright" },
		{ '/', "weapnext" }, { '[', "invprev" }, { '\\', "+mlook" },
		{ ']', "invnext" }, { 'a', "+lookup" }, { 'c', "+movedown" },
		{ 'd', "" }, { 'e', "" }, { 'f', "" }, { 'g', "" }, { 's', "" },
		{ 'z', "+lookdown" }, { K_UPARROW, "+forward" },
		{ K_DOWNARROW, "+back" }, { K_LEFTARROW, "+left" },
		{ K_RIGHTARROW, "+right" }, { K_ALT, "+strafe" },
		{ K_CTRL, "+attack" }, { K_INS, "+klook" }, { K_DEL, "+lookdown" },
		{ K_PGDN, "+lookup" }, { K_END, "centerview" }, { K_MOUSE2, "" }
	};

	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	kp_round_trip(KEYPRESET_CLASSIC, want, KP_N(want));
	kp_teardown();
}

/* The defaults over a used controller: the stale button is cleared, the
   custom one, the paddles and the _ALT layer stay, and so does every
   keyboard key, a movement one too. */
TEST(keypreset_plan_pad)
{
	static const kp_row_t want[] = {
		{ K_BTN_SOUTH, "+moveup" }, { K_BTN_EAST, "+movedown" },
		{ K_BTN_WEST, "invuse" }, { K_BTN_NORTH, "weapnext" },
		{ K_BTN_BACK, "inven" }, { K_STICK_LEFT, "" },
		{ K_STICK_RIGHT, "centerview" }, { K_SHOULDER_LEFT, "weapprev" },
		{ K_SHOULDER_RIGHT, "weapnext" }, { K_DPAD_UP, "cmd help" },
		{ K_DPAD_DOWN, "weaplast" }, { K_DPAD_LEFT, "invprev" },
		{ K_DPAD_RIGHT, "invnext" }, { K_BTN_MISC1, "toggleconsole" },
		{ K_TRIG_LEFT, "+speed" }
	};

	kp_setup();
	kp_bind_rows(kp_stock, KP_N(kp_stock));
	kp_bind_rows(kp_pad, KP_N(kp_pad));
	kp_round_trip(KEYPRESET_PAD, want, KP_N(want));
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
		Key_SetBinding(kp_wasd_over_stock[i].key, "say mine");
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
