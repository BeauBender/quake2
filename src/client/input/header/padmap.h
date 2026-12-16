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
 * (TASK333). Pure C, no SDL: sdl3.c says what is connected, keybind.c
 * writes the bindings, the unit tests check the tables.
 *
 * =======================================================================
 */

#ifndef CL_INPUT_PADMAP_H
#define CL_INPUT_PADMAP_H

/*
 * The default mapping, entry i: the key (a K_ gamepad key) and its
 * command, or 0 past the end. The sticks are not in it: they move and
 * look by joy_layout, and Start is Escape, the menu, in sdl3.c.
 */
int PadMap_Default(int i, int *key, const char **cmd);

/* The default command of a key, or NULL when the table has none. */
const char *PadMap_DefaultFor(int key);

/*
 * The keys the iOS touch overlay presses, the ones its first start binds:
 * *keys gets the list, in the order they are bound, and the count is
 * returned. Each has a row in the default mapping.
 */
int PadMap_TouchKeys(const int **keys);

/*
 * Whether no controller button is bound by the person: every gamepad key,
 * the _ALT ones included, is unbound (NULL or empty) or holds exactly its
 * own default command. bindings has K_LAST entries.
 */
int PadMap_Untouched(char *const *bindings);

/*
 * Whether the default mapping fills the unbound controller keys now:
 * joy_autobind is on (autobind), the controller opened is a physical one,
 * not the iOS touch pad (physical), and PadMap_Untouched holds.
 */
int PadMap_AutoWanted(int autobind, int physical, char *const *bindings);

/*
 * The name printed on key (a gamepad key, not an _ALT one) in the label
 * style (LBL_XBOX, LBL_PLAYSTATION, LBL_SWITCH), or NULL when the style
 * has none for it (LBL_SDL, the d-pad, the touchpad, the extra buttons):
 * then the SDL name is shown.
 */
const char *PadMap_StyleName(int key, int style);

/*
 * The label style in use. requested is joy_labels (-1 detects); pad
 * whether a controller is open, touch whether it is the iOS touch pad,
 * kind the style the controller was detected as (LBL_SDL when unknown).
 * An unknown physical controller is named as an Xbox one.
 */
int PadMap_LabelStyle(int requested, int pad, int touch, int kind);

#endif
