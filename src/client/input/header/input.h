/*
 * Copyright (C) 1997-2001 Id Software, Inc.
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * Header file for the generic input backend.
 *
 * =======================================================================
 */

#ifndef GEN_INPUT_H
#define GEN_INPUT_H

#include "../../../common/header/shared.h"
#include "touch.h"

/*
 * Saves the time of the last input event.
 */
extern int sys_frame_time;

/*
 * Initializes the input backend
 */
void IN_Init(void);

/*
 * Move handling
 */
void IN_Move(usercmd_t *cmd);

/*
 * Shuts the backend down
 */
void IN_Shutdown(void);

/*
 * Updates the state of the input queue
 */
void IN_Update(void);

/*
 * Removes all pending events from SDLs queue.
 */
void In_FlushQueue(void);

/*
 * The input gate (FIX48, ingate.c): false in a pin run, where every
 * key, button, character and analog movement the window system delivers
 * is dropped; true otherwise. IN_KeyEvent and IN_CharEvent pass an event
 * to Key_Event and Char_Event only while it is true.
 */
qboolean IN_InputOpen(void);

/*
 * What is connected now, for the rows of the menus that do nothing without
 * it (TASK384); asked at every use, so what comes and goes is seen. None in
 * a pin run. The touch sticks of the game (iPhone and iPad) reach the engine
 * as a gamepad does: its look speed, its layout and its buttons are theirs.
 */
#define INDEV_KEYBOARD 1
#define INDEV_MOUSE 2
#define INDEV_GAMEPAD 4
#define INDEV_TOUCHSTICKS 8
#define INDEV_RUMBLE 16	/* the gamepad has a motor */
#define INDEV_GYRO 32	/* and a gyro with an acceleration sensor beside it: the game takes neither alone */
#define INDEV_GYRO_ALONE 64	/* a gyro, and no acceleration sensor */
int IN_Devices(void);

void IN_KeyEvent(int key, qboolean down, qboolean special);
void IN_CharEvent(int key);

/*
 * A push of a controller's left stick in a menu: key is the cursor key that
 * it stands for there, and the menu alone gets it. No key goes down, for the
 * stick comes back where no menu may be, and the keyboard has the same key,
 * held or pressed then (FIX580). A page that waits for a key to bind gets
 * none: in the game the stick is no key. Dropped in a pin run.
 */
void IN_MenuKey(int key);

/*
 * The touch pad's Menu button (TASK335): Esc. With the touch controls off
 * (on 0) it is all a finger has in the game, so while a layout is up, which
 * Esc puts away and the server may keep, every second press opens the menu,
 * and the one before it is Esc and counts as any key, which ends an
 * intermission.
 */
void IN_TouchMenuKey(qboolean on, qboolean down);

/*
 * The touch overlay (TASK151): what to draw now, at most max entries, each
 * rectangle in viddef pixels over the zone a finger hits (FIX210), and a
 * scale for them, 1. 0 when the touch controls are off or hidden
 * (Touch_Shown: a physical gamepad or a hardware keyboard is connected).
 */
int IN_TouchOverlay(touch_draw_t *list, int max, float *pixels_per_point);

/*
 * The touch layer, for the menu: its layout, with the window's safe rectangle,
 * in points, in which the menus lie (FIX458), and the keys of the pad, and
 * whether they are hidden (FIX505). Read now, or as the last finger or frame
 * read it. All 0 until the touch controls are attached.
 */
const touch_t *IN_TouchState(qboolean now);

/* Clipboard get/set */

/* Copy clipboard to buffer of size n */
void IN_GetClipboardText(char *out, size_t n);

/* Copy text to clipboard */
int IN_SetClipboardText(const char *s);

#endif
