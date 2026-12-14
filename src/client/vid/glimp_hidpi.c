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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * The high pixel density decisions of the SDL window code
 * (glimp_sdl3.c), free of SDL so that the unit tests link them. The
 * client decides viddef with GLimp_DrawableInPixels(). The software
 * renderer, gl1 (both its OpenGL and its Metal shim build) and metal link
 * this file too and size their frame with the same function, on the same
 * inputs: SWimp_DrawableInPixels() in sw_main.c, SetMode_impl() in
 * gl1_main.c and rm_main.c (tests/check-mode-size.sh keeps the three
 * calls equal). gl3 alone does not link it and keeps its own copy of the
 * rule in its SetMode code. All of them take the fullscreen input from
 * the vid_fullscreen cvar, which GLimp_InitGraphics() keeps at the value
 * the window is made with, so each decides on the same value as the
 * client.
 *
 * =======================================================================
 */

#include "header/vid.h"

/*
 * True when the window is to be made with SDL_WINDOW_HIGH_PIXEL_DENSITY:
 * vid_highdpiaware is not 0 and the video driver is one whose windows
 * then have the display's pixels. Those are wayland, cocoa (macOS) and
 * uikit (iOS, iPadOS, tvOS and visionOS): without the flag SDL's Cocoa
 * and UIKit Metal views keep a drawable of the window's size in points.
 * A driver SDL could not name (NULL) is none of them.
 */
qboolean
GLimp_HighDPIWanted(float highdpiaware, const char *driver)
{
	if ((highdpiaware == 0) || !driver)
	{
		return false;
	}

	return (strcmp(driver, "wayland") == 0) || (strcmp(driver, "cocoa") == 0) ||
		(strcmp(driver, "uikit") == 0);
}

/*
 * True when the client takes the renderer's drawable size, the window's
 * pixels, for viddef; false when it takes the mode's size. A window made
 * without the flag has its size in points, and the drawable SDL reports
 * for it may be too small (window decorations), so the mode's size is
 * used. A fullscreen window (vid_fullscreen 2) fills the screen, so its
 * pixels are taken only when the native size was asked for (r_mode -2);
 * any other mode keeps its own size there. fullscreen is the value the
 * window is made with: the value passed to GLimp_InitGraphics(), or 0
 * once it fell back to a window on its own. GLimp_InitGraphics() writes
 * that value into the vid_fullscreen cvar before the renderer makes its
 * context, so the renderers, which read the cvar, decide on it too.
 */
qboolean
GLimp_DrawableInPixels(qboolean highdpi, int fullscreen, float r_mode)
{
	if (!highdpi)
	{
		return false;
	}

	return (fullscreen != 2) || (r_mode == -2);
}

/*
 * True when the screen the window sits on is not the one the video was
 * made for (TASK147): an iOS window is always the whole screen, and what
 * can change under it is its pixel size and the safe rectangle in
 * points, which a rotation to the other landscape moves. The two are
 * GLIMP_SCREEN_INTS values each: the width and height in pixels, then
 * the safe rectangle's x, y, width and height. A missing record is a
 * change: the video is made again rather than left on a screen nobody
 * measured. A measurement with an empty drawable, or none, also reads as
 * a change here; GLimp_ScreenAction is what leaves such a window alone.
 */
qboolean
GLimp_ScreenChanged(const int *made, const int *now)
{
	int i;

	if (!made || !now || (now[0] <= 0) || (now[1] <= 0))
	{
		return true;
	}

	for (i = 0; i < GLIMP_SCREEN_INTS; i++)
	{
		if (made[i] != now[i])
		{
			return true;
		}
	}

	return false;
}

/*
 * TASK172: an orientation name (any case) as GLIMP_ORIENT_* bits; 0 for a
 * name that is none of them. The ios_orientation command takes it.
 */
int
GLimp_OrientationBits(const char *name)
{
	static const struct
	{
		const char *name;
		int bits;
	} names[] = {
		{ "portrait", GLIMP_ORIENT_PORTRAIT },
		{ "portraitupsidedown", GLIMP_ORIENT_UPSIDEDOWN },
		{ "landscapeleft", GLIMP_ORIENT_LANDSCAPELEFT },
		{ "landscaperight", GLIMP_ORIENT_LANDSCAPERIGHT },
		{ "landscape", GLIMP_ORIENT_LANDSCAPELEFT | GLIMP_ORIENT_LANDSCAPERIGHT },
		{ "all", GLIMP_ORIENT_PORTRAIT | GLIMP_ORIENT_UPSIDEDOWN | GLIMP_ORIENT_LANDSCAPELEFT | GLIMP_ORIENT_LANDSCAPERIGHT }
	};
	size_t i;

	if (!name)
	{
		return 0;
	}

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		if (Q_stricmp(name, names[i].name) == 0)
		{
			return names[i].bits;
		}
	}

	return 0;
}

/*
 * What GLimp_ScreenEvent does when SDL says the safe area or the pixel
 * size moved (TASK172). made is the record of the screen the video follows,
 * now the screen as measured, dw and dh the drawable the renderer gives
 * (0 when it gives none). IGNORE: the window has no pixels (hidden in the
 * middle of a change, taken when it has a size again), or it is the screen
 * already noted (the next event of the same change). RESTART: the screen
 * changed and the renderer gives no drawable, so only a vid_restart can
 * follow it (TASK147). LIVE: the screen changed and the renderer's drawable
 * is the new size, which viddef takes with no restart.
 */
int
GLimp_ScreenAction(const int *made, const int *now, int dw, int dh)
{
	if (!now || (now[0] <= 0) || (now[1] <= 0) || !GLimp_ScreenChanged(made, now))
	{
		return GLIMP_SCREEN_IGNORE;
	}

	if ((dw <= 0) || (dh <= 0))
	{
		return GLIMP_SCREEN_RESTART;
	}

	return GLIMP_SCREEN_LIVE;
}

/*
 * The screen's own size, whatever the configuration says (TASK147). The
 * video driver of an iPhone or iPad (uikit) has one screen the window
 * always fills, so the mode list and the windowed or fullscreen choice do
 * not apply: a default.cfg that sets r_mode 4 and vid_fullscreen 1 still
 * gives the whole screen. For that driver *fullscreen becomes 2 (a
 * fullscreen window) and *r_mode -2 (the native size), and true is
 * returned; any other driver, or none, is left alone and gives false.
 */
qboolean
GLimp_OwnScreenOnly(const char *driver, int *fullscreen, float *r_mode)
{
	if (!driver || !fullscreen || !r_mode || (strcmp(driver, "uikit") != 0))
	{
		return false;
	}

	*fullscreen = 2;
	*r_mode = -2;
	return true;
}

/*
 * FIX76: whether to ask SDL to turn relative mouse mode on or off. An
 * iPhone or iPad (uikit) with no mouse connected has nothing to grab: SDL
 * refuses, so turning it on is not asked there. Turning it off is always
 * asked (a mouse may have been taken away while it was on), and so is
 * everything on any other driver.
 */
qboolean
GLimp_RelativeMouseWanted(const char *driver, qboolean have_mouse, qboolean grab)
{
	if (grab && !have_mouse && driver && (strcmp(driver, "uikit") == 0))
	{
		return false;
	}

	return true;
}

/*
 * FIX76: true when the failure of a relative mouse request is to be
 * printed: the first of a run of failures. *reported remembers that it
 * was; a success clears it. The request is made every frame, so without
 * this the log would take a line per frame.
 */
qboolean
GLimp_RelativeMouseReport(qboolean ok, qboolean *reported)
{
	if (!reported)
	{
		return false;
	}

	if (ok)
	{
		*reported = false;
		return false;
	}

	if (*reported)
	{
		return false;
	}

	*reported = true;
	return true;
}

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
