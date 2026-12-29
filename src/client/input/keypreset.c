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
 * The binding presets (TASK337): WASD with mouse look and classic
 * Quake II, as tables, and the plan, the apply and the undo of those and
 * of the controller's defaults. The classic table follows default.cfg as the engine
 * binds it (read with bindlist after +unbindall +exec default.cfg; the
 * probe is in docs/runbook/TASK337.md); that file is game data and is not
 * copied here. doc/020_installation.md shows both tables.
 *
 * =======================================================================
 */

#include "../header/client.h"
#include "header/keypreset.h"
#include "header/padmap.h"

struct row
{
	int key;
	const char *cmd;
};

static const struct row wasd_rows[] = {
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
};

static const struct row classic_rows[] = {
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

#define NUM(t) ((int)(sizeof(t) / sizeof((t)[0])))

static const struct row *
Rows(int preset, int *n)
{
	switch (preset)
	{
		case KEYPRESET_WASD:
			*n = NUM(wasd_rows);
			return wasd_rows;
		case KEYPRESET_CLASSIC:
			*n = NUM(classic_rows);
			return classic_rows;
		default:
			*n = 0;
			return NULL;
	}
}

int
KeyPreset_Count(int preset)
{
	int n;

	Rows(preset, &n);
	return n;
}

int
KeyPreset_Row(int preset, int i, int *key, const char **cmd)
{
	int n;
	const struct row *r = Rows(preset, &n);

	if (i < 0 || i >= n)
	{
		return 0;
	}

	*key = r[i].key;
	*cmd = r[i].cmd;
	return 1;
}

int
KeyPreset_InScope(int preset, int key)
{
	if (preset == KEYPRESET_PAD)
	{
		return key >= K_JOY_FIRST_BTN && key < K_LAST;
	}

	if (preset != KEYPRESET_WASD && preset != KEYPRESET_CLASSIC)
	{
		return 0;
	}

	return key >= 0 && key < K_JOY_FIRST_BTN && key != K_ESCAPE &&
		key != '`' && key != '~' && key != '^' && key != K_CONSOLE;
}

const char *
KeyPreset_Target(int preset, int key)
{
	int i, n;
	const struct row *r;

	if (preset == KEYPRESET_PAD)
	{
		return KeyPreset_InScope(preset, key) ? PadMap_DefaultFor(key) : NULL;
	}

	r = Rows(preset, &n);

	for (i = 0; i < n; i++)
	{
		if (r[i].key == key)
		{
			return r[i].cmd;
		}
	}

	return NULL;
}

/* The movement and look commands of the controls menu's Keys page
   (bindnames in menu/menu.c), the only ones a preset clears. The first
   WALK_CMDS of them walk, turn and look (WalksAs). */
#define WALK_CMDS 11

static const char *const move_cmds[] = {
	"+forward", "+back", "+left", "+right", "+moveleft", "+moveright",
	"+lookup", "+lookdown", "centerview", "+mlook", "+klook",
	"+speed", "+strafe", "+moveup", "+movedown"
};

/* Whether cmd is one of them and the preset gives it to a key. */
static qboolean
Moves(int preset, const char *cmd)
{
	const char *to;
	int i, key;

	for (i = 0; i < NUM(move_cmds) && strcmp(cmd, move_cmds[i]); i++)
	{
	}

	if (i == NUM(move_cmds))
	{
		return false;
	}

	for (key = 0; key < K_LAST; key++)
	{
		to = KeyPreset_Target(preset, key);

		if (to && !strcmp(to, cmd))
		{
			return true;
		}
	}

	return false;
}

/*
 * What the preset makes of key: its command, "" to clear it, or NULL when
 * the key stays as it is. A key the table names is taken back from a
 * server, which otherwise keeps running its own binding there.
 */
static const char *
Change(int preset, int key)
{
	const char *has = Key_PlayerBinding(key);
	const char *to = KeyPreset_Target(preset, key);

	if (to)
	{
		return strcmp(has, to) || Key_BindingIsServer(key) ? to : NULL;
	}

	/* the controller's _ALT layer and its paddles are the player's own */
	if (!KeyPreset_InScope(preset, key) || key >= K_JOY_FIRST_BTN_ALT ||
		(key >= K_PADDLE_RIGHT_1 && key <= K_PADDLE_LEFT_2))
	{
		return NULL;
	}

	return Moves(preset, has) ? "" : NULL;
}

int
KeyPreset_Plan(int preset, keyplan_t *plan)
{
	int key;

	if (Cbuf_ExecutingServerText())
	{
		return 0;
	}

	KeyPreset_FreePlan(plan);
	plan->preset = preset;

	for (key = 0; key < K_LAST; key++)
	{
		const char *to = Change(preset, key);

		if (to)
		{
			keychange_t *c = &plan->changes[plan->num++];

			c->key = key;
			c->to = to;
			Key_SaveBinding(key, &c->was);
		}
	}

	return plan->num;
}

int
KeyPreset_Apply(keyplan_t *plan)
{
	keychange_t *c;

	if (Cbuf_ExecutingServerText() || plan->applied)
	{
		return 0;
	}

	/* a binding of the player's that the plan does not list is not lost */
	for (c = plan->changes; c < plan->changes + plan->num; c++)
	{
		if (strcmp(Key_PlayerBinding(c->key), c->was.player ? c->was.player : ""))
		{
			return 0;
		}
	}

	for (c = plan->changes; c < plan->changes + plan->num; c++)
	{
		/* again: a server may have bound the key since the plan */
		Key_SaveBinding(c->key, &c->was);

		if (plan->preset == KEYPRESET_PAD && c->to[0])
		{
			Key_PadDefaultsWrite(&c->key, 1, PADDEF_RESTORE, false);
		}
		else
		{
			Key_SetBinding(c->key, c->to);
		}
	}

	plan->applied = plan->num > 0;
	return plan->num;
}

int
KeyPreset_Undo(keyplan_t *plan)
{
	const keychange_t *c;
	int n = 0;

	if (Cbuf_ExecutingServerText() || !plan->applied)
	{
		return 0;
	}

	for (c = plan->changes; c < plan->changes + plan->num; c++)
	{
		/* what the player's own text has bound since the apply stays */
		if (!strcmp(Key_PlayerBinding(c->key), c->to))
		{
			Key_RestoreBinding(c->key, &c->was);
			n++;
		}
	}

	KeyPreset_FreePlan(plan);
	return n;
}

/* Whether cmd walks, turns or looks. */
static qboolean
Walks(const char *cmd)
{
	int i;

	for (i = 0; i < WALK_CMDS && strcmp(cmd, move_cmds[i]); i++)
	{
	}

	return i < WALK_CMDS;
}

/*
 * TASK400: whether the player walks and looks with the keys of 1997, or with
 * what the preset makes of those: of the keyboard and the mouse, the keys
 * that walk, turn or look are these, all of them and no other. default.cfg
 * has one more, MOUSE3 for +forward, which the classic table leaves out. The
 * player's own bindings count, not a server's.
 */
static qboolean
WalksAs(int preset)
{
	int key;

	for (key = 0; key < K_JOY_FIRST_BTN; key++)
	{
		const char *has = Key_PlayerBinding(key);
		const char *old = KeyPreset_Target(KEYPRESET_CLASSIC, key);
		const char *to = KeyPreset_Target(preset, key);

		if (!to)
		{
			to = (old && !Moves(preset, old)) ? old : "";
		}

		if (strcmp(has, to) && (Walks(has) || Walks(to)) &&
			!(preset == KEYPRESET_CLASSIC && key == K_MOUSE3 && !strcmp(has, "+forward")))
		{
			return false;
		}
	}

	return true;
}

qboolean
KeyPreset_WalksClassic(void)
{
	return WalksAs(KEYPRESET_CLASSIC);
}

qboolean
KeyPreset_WalksWasd(void)
{
	return WalksAs(KEYPRESET_WASD);
}

/*
 * TASK400: the command bind_wasd, a line behind the config files at a first
 * start (Qcommon_LoadConfigs) and in the options menu's "reset to
 * defaults". It runs when the files have, however long a "wait" holds them
 * back. Other walking keys than those of 1997 are somebody's choice, and so
 * is a yq2.cfg. With "look" the mouse looks up and down as well: a config.cfg
 * that the old game wrote has freelook 0, its default. The registry refuses a
 * server's line (Key_Init).
 */
void
KeyPreset_BindWasd(void)
{
	static keyplan_t plan;

	if (KeyPreset_WalksClassic() && FS_LoadFile("yq2.cfg", NULL) < 0)
	{
		KeyPreset_Plan(KEYPRESET_WASD, &plan);
		KeyPreset_Apply(&plan);
		KeyPreset_FreePlan(&plan);

		if (!strcmp(Cmd_Argv(1), "look"))
		{
			Cvar_Set("freelook", "1");
		}
	}
}

void
KeyPreset_FreePlan(keyplan_t *plan)
{
	int i;

	for (i = 0; i < plan->num; i++)
	{
		Key_FreeSaved(&plan->changes[i].was);
	}

	memset(plan, 0, sizeof(*plan));
}
