/*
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
 * The input gate (FIX48). Every key, mouse button, wheel step, gamepad
 * button and character the window system delivers reaches the client
 * through IN_KeyEvent and IN_CharEvent, a push of the left stick in a menu
 * through IN_MenuKey, and the analog input (mouse motion, sticks, gyro)
 * through IN_Move, which asks IN_InputOpen. SDL-free, so the unit tests
 * drive it.
 *
 * =======================================================================
 */

#include "../header/client.h"
#include "header/input.h"

/*
 * True when input from the window system reaches the client: always,
 * except in a pin run (CL_PinsRun, latched from the command line by
 * CL_PinsLatch, never a cvar). In a pin run the keys and characters are
 * dropped here, IN_Move moves nothing, and the window-system events of
 * sdl3.c that pause the game, print or restart the video (the writes of
 * "paused" on focus lost, focus gained and the window shown; a gamepad
 * removed or added, a battery report, on iOS a safe-area or pixel-size
 * change) do none of it. tests/check-input-gate.sh keeps exactly those
 * gated, with the IN_Move gate and the two wrappers. It does not guard
 * what stays open, which changes no frame (docs/runbook/FIX48.md):
 * SDL_EVENT_QUIT, Key_MarkAllUp on a focus change, the sound muted on
 * focus loss, the "ogg toggle" of a focus or shown event, a window
 * moved, and on iOS the prints of IN_AppEventWatch.
 */
qboolean
IN_InputOpen(void)
{
	return !CL_PinsRun();
}

/* Key_Event, when input is open; dropped otherwise. The key is the player's, whatever line runs (FIX457). */
void
IN_KeyEvent(int key, qboolean down, qboolean special)
{
	if (IN_InputOpen())
	{
		const cbufline_t line = Cbuf_BeginKey();

		Key_Event(key, down, special);
		Cbuf_EndKey(line);
	}
}

/* a push of a controller's stick in a menu, see input.h */
void
IN_MenuKey(int key)
{
	if (IN_InputOpen() && cls.key_dest == key_menu && !M_KeyWanted())
	{
		const cbufline_t line = Cbuf_BeginKey();	/* the player's, as a key is */

		cls.input_time = cls.realtime;
		M_Keydown(key);
		Cbuf_EndKey(line);
	}
}

/* the touch pad's Menu button, see input.h */
void
IN_TouchMenuKey(qboolean on, qboolean down)
{
	static qboolean asked;	/* the last press found a layout and left it to Esc */
	static qboolean any;	/* the press now down counts as any key */
	qboolean layout;

	if (!IN_InputOpen())
	{
		return;
	}

	if (!down)
	{
		/* a map change sets the count to 0 in between */
		if (any && anykeydown > 0)
		{
			anykeydown--;
		}

		any = false;
		IN_KeyEvent(K_ESCAPE, false, true);
		return;
	}

	layout = !on && cls.key_dest == key_game && !cls.disable_screen &&
		cl.frame.playerstate.stats[STAT_LAYOUTS];

	if (layout && asked)
	{
		const cbufline_t line = Cbuf_BeginKey();	/* the player's, as a key is */

		asked = false;
		M_Menu_Main_f();
		Cbuf_EndKey(line);
		return;
	}

	asked = layout;

	if (layout)
	{
		any = true;
		anykeydown++;
	}

	IN_KeyEvent(K_ESCAPE, true, true);
}

/* Char_Event, when input is open; dropped otherwise. The key is the player's, as IN_KeyEvent's is. */
void
IN_CharEvent(int key)
{
	if (IN_InputOpen())
	{
		const cbufline_t line = Cbuf_BeginKey();

		Char_Event(key);
		Cbuf_EndKey(line);
	}
}
