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
 * The keyboard presets of the controls menu (TASK337): WASD with mouse
 * look, and classic Quake II. Only the tables and their accessors; the
 * plan, the apply and the undo come later. Pure C, no SDL.
 *
 * =======================================================================
 */

#ifndef CL_INPUT_KEYPRESET_H
#define CL_INPUT_KEYPRESET_H

enum
{
	KEYPRESET_WASD,
	KEYPRESET_CLASSIC,
	KEYPRESET_PAD	/* the controller's defaults: PadMap_DefaultFor */
};

/* The rows of a keyboard preset, or 0 for any other id. */
int KeyPreset_Count(int preset);

/* Row i: the key and its command, or 0 past the end (outputs untouched). */
int KeyPreset_Row(int preset, int i, int *key, const char **cmd);

/*
 * The keys a preset may change or clear (the clearing rule is slice 2's,
 * the card's amended Plan): keyboard and mouse keys below
 * K_JOY_FIRST_BTN except Escape, the grave, tilde and caret characters
 * and K_CONSOLE (the keys that open the console and the menu); for
 * KEYPRESET_PAD the gamepad keys, the _ALT ones too.
 */
int KeyPreset_InScope(int preset, int key);

/*
 * The command the preset gives key, or NULL when the preset does not set
 * this key (a key its table does not name, or a key out of scope). NULL
 * does not mean "leave unbound": a preset keeps every binding it does not
 * set, and which other keys it clears is slice 2's rule.
 */
const char *KeyPreset_Target(int preset, int key);

#endif
