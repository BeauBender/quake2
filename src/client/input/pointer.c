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
 * The pointer's rules of the SDL input and window code (input/sdl3.c,
 * vid/glimp_sdl3.c): the grab, the log of the lock, the look without one
 * and the mouse buttons. Free of SDL so that the unit tests link them, and
 * client code: no renderer links this file.
 *
 * =======================================================================
 */

#include "../header/client.h"

/*
 * Whether the mouse is to be grabbed: always with in_grab 1, in the game
 * alone with 2 and 3 (windowed_mouse is 0 in a menu and the console), and
 * in fullscreen always, except with 3. FIX374: an iPhone or iPad has no
 * other value than fullscreen 2 (GLimp_OwnScreenOnly), so nobody chose it
 * and it does not count: the pointer of a trackpad is free in a menu, as in
 * a window on macOS.
 */
qboolean
GLimp_GrabWanted(qboolean own_screen, float fullscreen, float in_grab, float windowed_mouse)
{
	if (in_grab == 3)
	{
		return windowed_mouse != 0;
	}

	return (fullscreen && !own_screen) || in_grab == 1 || (in_grab == 2 && windowed_mouse);
}

/*
 * FIX374: true when one of the GLIMP_POINTER_INTS values is another than in
 * the line logged last, and keeps them. Asked every frame.
 */
qboolean
GLimp_PointerChanged(int *last, const int *now)
{
	if (memcmp(last, now, GLIMP_POINTER_INTS * sizeof(*now)) == 0)
	{
		return false;
	}

	memcpy(last, now, GLIMP_POINTER_INTS * sizeof(*now));
	return true;
}

/*
 * FIX374: what the view of an iPad turns by while the mouse is grabbed and
 * the system does not lock the pointer (unlocked). SDL drops the pointer's
 * motion events then, but still keeps its place, x and y. Asked every
 * frame: true when *dx, *dy, the way the pointer went, is to be added to
 * the view. Once the mouse sends differences as events (delta, one came in
 * this frame) these turn the view alone, so nothing counts twice, until the
 * pointer moved GLIMP_LOOK_STALE times without one: a late event of a lock
 * just lost, or a mouse that is gone, does not stop the view. The first
 * move of the pointer is left out, because the place before it may be one
 * that SDL added up from differences.
 */
qboolean
GLimp_LookMove(glimp_look_t *l, qboolean unlocked, qboolean delta, float x, float y, float *dx, float *dy)
{
	const float mx = x - l->x, my = y - l->y;
	const qboolean moved = mx || my;

	*dx = *dy = 0;
	l->x = x;
	l->y = y;

	if (!unlocked)
	{
		l->source = GLIMP_LOOK_EVENTS;
	}
	else if (l->source == GLIMP_LOOK_EVENTS)
	{
		l->source = GLIMP_LOOK_WAIT;
	}
	else if (delta)
	{
		l->source = GLIMP_LOOK_DELTAS;
		l->stale = 0;
	}
	else if (moved && l->source == GLIMP_LOOK_PLACES)
	{
		*dx = mx;
		*dy = my;
		return true;
	}
	else if (moved && (l->source == GLIMP_LOOK_WAIT || ++l->stale >= GLIMP_LOOK_STALE))
	{
		l->source = GLIMP_LOOK_PLACES;
	}

	return false;
}

/*
 * FIX374: true when the engine is to be told that a mouse button went down
 * or up. *held has a bit for each button it was told is down, so a button
 * let go because the mouse went away is let go once, and its own release,
 * should it come later, is dropped.
 */
qboolean
GLimp_ButtonChanged(unsigned *held, int button, qboolean down)
{
	const unsigned bit = 1u << button;

	if (((*held & bit) != 0) == (down != 0))
	{
		return false;
	}

	*held ^= bit;
	return true;
}
