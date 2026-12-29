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
 * The binding presets of the controls menu (TASK337): WASD with mouse
 * look, classic Quake II and the controller's defaults. The keyboard
 * tables, and a preset as a plan (the list of its changes, for the menu
 * to show), its apply and its undo. Pure C, no SDL. Include client.h
 * first: it has K_LAST and keysaved_t.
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
 * The keys a preset may set or clear: keyboard and mouse keys below
 * K_JOY_FIRST_BTN except Escape, the grave, tilde and caret characters
 * and K_CONSOLE (the keys that open the console and the menu); for
 * KEYPRESET_PAD the gamepad keys, the _ALT ones too. That is the scope,
 * not what a plan changes: the default table names no _ALT key and no
 * paddle, and KeyPreset_Plan clears neither, so it leaves them alone.
 */
int KeyPreset_InScope(int preset, int key);

/*
 * The command the preset gives key, or NULL when the preset does not set
 * this key (a key its table does not name, or a key out of scope). NULL
 * does not mean "leave unbound": which other keys a preset clears is
 * KeyPreset_Plan's rule.
 */
const char *KeyPreset_Target(int preset, int key);

/*
 * One change a preset makes. was.player is the binding the player has
 * (NULL or "" for none), to the one after it ("" clears the key). The two
 * are the same text when the player has the preset's binding but a server
 * bound the key over it (was.server): the change gives the key back.
 */
typedef struct
{
	int key;
	const char *to;
	keysaved_t was;
} keychange_t;

/* A preset's changes, in key order. The caller's; it starts zeroed. */
typedef struct
{
	int preset;
	int num;
	qboolean applied;	/* KeyPreset_Undo has something to put back */
	keychange_t changes[K_LAST];
} keyplan_t;

/*
 * Fills plan (freeing what it held, an undo too) with every change the
 * preset makes, and returns their number: the keys its table names that
 * are not the player's with that command already, and the keys it clears.
 * It clears a key in scope that its table does not name only when the
 * player bound it to a movement or look command of the Keys page that the
 * preset gives to another key; for KEYPRESET_PAD never an _ALT key or a
 * paddle. It reads the player's own bindings, not a server's.
 *
 * KeyPreset_Apply writes the plan as the player's bindings and returns
 * the number of keys, 0 when nothing was written: it needs a plan that is
 * not applied and whose keys still have the player's bindings it lists
 * (plan again if not).
 *
 * KeyPreset_Undo puts the keys of an applied plan back as they were, the
 * owner too, frees the plan and returns how many it put back. It skips a
 * key whose player's binding is no longer the text the apply wrote: the
 * player, or a new game directory's config.cfg, bound it since. What a
 * server bound since is no reason to skip. The test is of the text alone:
 * a key bound since to the same text, by hand or by another directory's
 * config.cfg, is put back too. So the caller drops the plan when the game
 * directory changes (the menu does, KeyPresets_Undoable in menu.c).
 *
 * Under server text the three do nothing and return 0.
 */
int KeyPreset_Plan(int preset, keyplan_t *plan);
int KeyPreset_Apply(keyplan_t *plan);
int KeyPreset_Undo(keyplan_t *plan);

/* Frees what plan holds and zeroes it. */
void KeyPreset_FreePlan(keyplan_t *plan);

/* Whether the player walks and looks with the keys of 1997, or with what KEYPRESET_WASD makes of them. */
qboolean KeyPreset_WalksClassic(void);
qboolean KeyPreset_WalksWasd(void);

/* The command bind_wasd [look]: with the keys of 1997, and without a yq2.cfg, applies KEYPRESET_WASD. */
void KeyPreset_BindWasd(void);

#endif
