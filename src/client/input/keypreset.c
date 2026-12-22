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
 * The keyboard presets (TASK337): WASD with mouse look and classic
 * Quake II, as tables. The classic one follows default.cfg as the engine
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

int
KeyPreset_Plan(int preset, keyplan_t *plan)
{
	return 0;
}

int
KeyPreset_Apply(keyplan_t *plan)
{
	return 0;
}

int
KeyPreset_Undo(keyplan_t *plan)
{
	return 0;
}

void
KeyPreset_FreePlan(keyplan_t *plan)
{
}
