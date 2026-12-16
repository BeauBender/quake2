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
 * The controller's default mapping and the names printed on its buttons
 * (TASK333). The name tables came here from cl_keyboard.c unchanged, so
 * that the unit tests link them.
 *
 * =======================================================================
 */

#include "../header/client.h"
#include "header/padmap.h"

/*
 * The default mapping, the only table of the controller's default
 * bindings (TASK342): the autobind writes all of it, the iOS first start
 * the keys of pad_touch_keys.
 */
static const struct
{
	int key;
	const char *cmd;
} pad_defaults[] = {
	{ K_TRIG_RIGHT, "+attack" },
	{ K_TRIG_LEFT, "+speed" },
	{ K_BTN_SOUTH, "+moveup" },
	{ K_BTN_EAST, "+movedown" },
	{ K_BTN_WEST, "invuse" },
	{ K_BTN_NORTH, "weapnext" },
	{ K_SHOULDER_LEFT, "weapprev" },
	{ K_SHOULDER_RIGHT, "weapnext" },
	{ K_BTN_BACK, "inven" },
	{ K_DPAD_LEFT, "invprev" },
	{ K_DPAD_RIGHT, "invnext" },
	{ K_DPAD_UP, "cmd help" },
	{ K_DPAD_DOWN, "weaplast" },
	{ K_STICK_RIGHT, "centerview" },
	{ K_BTN_MISC1, "toggleconsole" }
};

#define PAD_NUM_DEFAULTS ((int)(sizeof(pad_defaults) / sizeof(pad_defaults[0])))

/*
 * The keys the iOS touch overlay presses, a filter over pad_defaults in
 * the order the iOS first start binds them (TASK150, TASK342).
 */
static const int pad_touch_keys[] = {
	K_TRIG_RIGHT,
	K_BTN_SOUTH,
	K_BTN_EAST,
	K_BTN_NORTH,
	K_BTN_WEST,
	K_SHOULDER_LEFT,
	K_SHOULDER_RIGHT,
	K_BTN_BACK,
	K_BTN_MISC1
};

/* SOUTH to SHOULDER_RIGHT, in each style but SDL */
static const char *gpbtns_face[] =
{
	/* Xbox */
	"A",
	"B",
	"X",
	"Y",
	"VIEW",	/* BACK */
	"XBOX",
	"",	/* MENU / START */
	"LS",
	"RS",
	"LB",
	"RB",
	/* Playstation */
	"CROSS",
	"CIRCLE",
	"SQUARE",
	"TRIANGLE",
	"CREATE",	/* SELECT */
	"PS",
	"",	/* OPTIONS / START */
	"L3",
	"R3",
	"L1",
	"R1",
	/* Nintendo Switch */
	"B",
	"A",
	"Y",
	"X",
	"-",
	"HOME",
	"",	/* "+" */
	"L stick",
	"R stick",
	"L btn",
	"R btn",
};

/* MISC1 and the four paddles */
static const char *gpbtns_paddles[] =
{
	/* Xbox */
	"SHARE",
	"P1",
	"P3",
	"P2",
	"P4",
	/* Playstation */
	"MIC",
	"RB",
	"LB",
	"Right Fn",
	"Left Fn",
	/* Switch */
	"CAPTURE",
	"Right SR",
	"Left SL",
	"Right SL",
	"Left SR" /* JoyCon btn positions suck */
};

static const char *gpbtns_triggers[] =
{
	/* Xbox */
	"LT",
	"RT",
	/* Playstation */
	"L2",
	"R2",
	/* Switch */
	"ZL",
	"ZR"
};

int
PadMap_Default(int i, int *key, const char **cmd)
{
	if (i < 0 || i >= PAD_NUM_DEFAULTS)
	{
		return 0;
	}

	*key = pad_defaults[i].key;
	*cmd = pad_defaults[i].cmd;
	return 1;
}

const char *
PadMap_DefaultFor(int key)
{
	int i;

	for (i = 0; i < PAD_NUM_DEFAULTS; i++)
	{
		if (pad_defaults[i].key == key)
		{
			return pad_defaults[i].cmd;
		}
	}

	return NULL;
}

int
PadMap_TouchKeys(const int **keys)
{
	*keys = pad_touch_keys;
	return (int)(sizeof(pad_touch_keys) / sizeof(pad_touch_keys[0]));
}

int
PadMap_Untouched(char *const *bindings)
{
	int k;

	for (k = K_JOY_FIRST_BTN; k < K_LAST; k++)
	{
		const char *def;

		if (!bindings[k] || !bindings[k][0])
		{
			continue;
		}

		def = PadMap_DefaultFor(k);

		if (!def || strcmp(def, bindings[k]))
		{
			return 0;
		}
	}

	return 1;
}

int
PadMap_AutoWanted(int autobind, int physical, char *const *bindings)
{
	return autobind && physical && PadMap_Untouched(bindings);
}

const char *
PadMap_StyleName(int key, int style)
{
	const char *name = NULL;
	int s = style - LBL_XBOX;

	if (style < LBL_XBOX || style >= LBL_MAX_COUNT)
	{
		return NULL;
	}

	if (key >= K_BTN_SOUTH && key < K_DPAD_UP)	/* face & shoulder buttons */
	{
		name = gpbtns_face[s * (K_DPAD_UP - K_BTN_SOUTH) + key - K_BTN_SOUTH];
	}
	else if (key >= K_TRIG_LEFT && key < K_JOY_FIRST_BTN_ALT)	/* triggers */
	{
		name = gpbtns_triggers[s * (K_JOY_FIRST_BTN_ALT - K_TRIG_LEFT) + key - K_TRIG_LEFT];
	}
	else if (key >= K_BTN_MISC1 && key < K_TOUCHPAD)	/* paddles & misc1 */
	{
		name = gpbtns_paddles[s * (K_TOUCHPAD - K_BTN_MISC1) + key - K_BTN_MISC1];
	}

	return (name && name[0]) ? name : NULL;
}

int
PadMap_LabelStyle(int requested, int pad, int touch, int kind)
{
	if (requested >= LBL_SDL)
	{
		return requested < LBL_MAX_COUNT ? requested : LBL_SDL;
	}

	if (!pad || touch)
	{
		return LBL_SDL;
	}

	return (kind > LBL_SDL && kind < LBL_MAX_COUNT) ? kind : LBL_XBOX;
}
