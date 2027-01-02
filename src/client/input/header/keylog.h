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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * The "Key:" lines of the log (FIX580, developer 1): what a press of a key
 * was, how far it came and what became of it. The rules and the words are in
 * input/keylog.c, free of SDL; input/sdl3.c and input/keypress.m, which is
 * iOS alone, fill them in.
 *
 * =======================================================================
 */

#ifndef CL_INPUT_KEYLOG_H
#define CL_INPUT_KEYLOG_H

#include "../../../common/header/shared.h"

/* SDL's scancodes, which are UIKit's too: the HID usages */
#define KEYLOG_KEYS 512

/* room for a line */
#define KEYLOG_LINE 512

/* The keys that are down and may be named; one for each way that presses come. */
typedef struct
{
	unsigned char named[KEYLOG_KEYS];
} keylog_t;

/* A key event of SDL, after the game had it. */
typedef struct
{
	qboolean down, repeat;
	qboolean typing;	/* KeyLog_Typing, before the game had it */
	qboolean text;	/* SDL's text input is on */
	int scancode, keycode;
	unsigned keyboard;	/* SDL's number of it, 0 for none */
	const char *name;	/* of the scancode */
	int fate;	/* KEYFATE_..., keyboard.h */
	const char *binding;	/* of the key, or NULL */
} keylog_event_t;

/* The keyboards at a moment; there, known and handler are iOS's alone, -1 elsewhere. */
typedef struct
{
	const char *when;
	int count;	/* that SDL counts */
	int there;	/* GCKeyboard.coalescedKeyboard */
	int known;	/* SDL counts that one */
	int handler;	/* it has a keyChangedHandler */
	qboolean text, typing;
	const unsigned char *held;	/* KEYLOG_KEYS of them: SDL has the key down */
	const char *(*name)(int scancode);
} keylog_boards_t;

/* UIKit's phases of a press */
enum { KEYPRESS_BEGAN, KEYPRESS_ENDED, KEYPRESS_CANCELLED };

/* Whether keys are text now, which the log must not show: dest and state are cls's, field is M_TextFieldActive. */
qboolean KeyLog_Typing(int dest, int state, qboolean field);

/*
 * Whether this press or release may be named. It may when it went down while
 * nothing was typed, and nothing is typed now. Keeps l, so asked once for each.
 */
qboolean KeyLog_MayName(keylog_t *l, int scancode, qboolean down, qboolean repeat, qboolean typing);

/* The three lines, without a line end. The first two ask KeyLog_MayName. */
void KeyLog_EventLine(char *line, size_t size, keylog_t *l, const keylog_event_t *e);
void KeyLog_PressLine(char *line, size_t size, keylog_t *l, int phase, int scancode, const char *name,
		qboolean typing, const char *to);
void KeyLog_BoardsLine(char *line, size_t size, const keylog_t *l, const keylog_boards_t *b);

/* sdl3.c, for keypress.m: UIKit has a press for to, a class of it; scancode -1 is no key of a keyboard. */
void IN_KeyPress(int phase, int scancode, const char *to);

/* keypress.m, iOS only: what GameController says of the keyboards; *id is the number SDL gives the one it has. */
void IN_KeyboardState(int *there, int *handler, unsigned *id);

#endif
