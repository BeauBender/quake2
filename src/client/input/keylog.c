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
 * The "Key:" lines of the log, see header/keylog.h (FIX580). Free of SDL so
 * that the unit tests link them, and client code: no renderer links this file.
 *
 * =======================================================================
 */

#include "../header/client.h"
#include "header/keylog.h"

/*
 * A console that is open, or that is the whole screen because there is no
 * connection (IsInConsole, cl_keyboard.c), a chat line, and the text field
 * under the cursor of a menu.
 */
qboolean
KeyLog_Typing(int dest, int state, qboolean field)
{
	return dest == key_console || dest == key_message || (dest == key_menu && field) ||
		(dest == key_game && (state == ca_disconnected || state == ca_connecting));
}

qboolean
KeyLog_MayName(keylog_t *l, int scancode, qboolean down, qboolean repeat, qboolean typing)
{
	qboolean may;

	if (scancode < 0 || scancode >= KEYLOG_KEYS)
	{
		return false;
	}

	may = !typing && ((down && !repeat) || l->named[scancode]);
	l->named[scancode] = down && may;
	return may;
}

/*
 * What became of a key. Of a binding the first word is enough, and the rest
 * may be a password; of a key that is not named it says too much itself.
 */
static void
KeyLog_Fate(char *out, size_t size, const keylog_event_t *e, qboolean named)
{
	const char *b = named && e->binding ? e->binding : "";
	const int n = (int)strcspn(b, " ;\t\n");

	switch (e->fate)
	{
		case KEYFATE_UNKNOWN:
			Com_sprintf(out, size, "the game knows no such key");
			break;
		case KEYFATE_COMMAND:
			Com_sprintf(out, size, "kept for the tap of the Command key, which is Esc");
			break;
		case KEYFATE_REPEAT:
			Com_sprintf(out, size, "dropped as a repeat, the game saw no release since the last press");
			break;
		case KEYFATE_ENGINE:
			Com_sprintf(out, size, "taken by the engine, Alt and Enter");
			break;
		case KEYFATE_TOGGLE:
			Com_sprintf(out, size, "taken as the console's key");
			break;
		case KEYFATE_ESCAPE:
			Com_sprintf(out, size, "taken as Esc");
			break;
		case KEYFATE_ENDS:
			Com_sprintf(out, size, "ends %.*s", n ? n : 15, n ? b : "what it started");
			break;
		case KEYFATE_ENDS_NOTHING:
			Com_sprintf(out, size, "a release that ends nothing");
			break;
		case KEYFATE_RUNS:
			Com_sprintf(out, size, "runs %.*s", n ? n : 19, n ? b : "what is bound to it");
			break;
		case KEYFATE_UNBOUND:
			Com_sprintf(out, size, "nothing is bound to it");
			break;
		case KEYFATE_TEXT:
			Com_sprintf(out, size, "%sleft to the character that it types%s", e->text ? "" : "lost, it was ",
					e->text ? "" : ", and text input is off");
			break;
		case KEYFATE_CHAT:
			Com_sprintf(out, size, "taken by the chat line");
			break;
		case KEYFATE_MENU:
			Com_sprintf(out, size, "taken by the menu");
			break;
		case KEYFATE_CONSOLE:
			Com_sprintf(out, size, "taken by the console");
			break;
		default:
			Com_sprintf(out, size, "not given to the game");
			break;
	}
}

void
KeyLog_EventLine(char *line, size_t size, keylog_t *l, const keylog_event_t *e)
{
	const qboolean named = KeyLog_MayName(l, e->scancode, e->down, e->repeat, e->typing);
	char key[128] = "a key", fate[192];

	if (named)
	{
		Com_sprintf(key, sizeof(key), "%s (scancode %d, key %d)", e->name[0] ? e->name : "no name",
				e->scancode, e->keycode);
	}

	KeyLog_Fate(fate, sizeof(fate), e, named);
	Com_sprintf(line, size, "Key: %s %s, keyboard %u%s: %s", e->down ? "down" : "up", key, e->keyboard,
			e->repeat ? ", SDL's repeat" : "", fate);
}

void
KeyLog_PressLine(char *line, size_t size, keylog_t *l, int phase, int scancode, const char *name,
		qboolean typing, const char *to)
{
	static const char *const phases[] = {"began", "ended", "cancelled"};
	char key[128] = "a key";

	if (KeyLog_MayName(l, scancode, phase == KEYPRESS_BEGAN, false, typing))
	{
		Com_sprintf(key, sizeof(key), "%s (key code %d)", name[0] ? name : "no name", scancode);
	}

	Com_sprintf(line, size, "Key: UIKit has a press of %s, %s, for %s", key, phases[phase], to);
}

void
KeyLog_BoardsLine(char *line, size_t size, const keylog_t *l, const keylog_boards_t *b)
{
	qboolean any = false;
	char part[128];
	int i;

	Com_sprintf(line, size, "Key: keyboards %s: SDL counts %d", b->when, b->count);

	if (b->there >= 0)
	{
		Com_sprintf(part, sizeof(part), ", GCKeyboard %d, SDL counts that one %d, its handler %d",
				b->there, b->known, b->handler);
		Q_strlcat(line, part, size);
	}

	Com_sprintf(part, sizeof(part), ", text input %d, held down:", b->text);
	Q_strlcat(line, part, size);

	for (i = 0; i < KEYLOG_KEYS; i++)
	{
		if (b->held[i])
		{
			Com_sprintf(part, sizeof(part), "%s %s", any ? "," : "",
					!b->typing && l->named[i] ? b->name(i) : "a key");
			Q_strlcat(line, part, size);
			any = true;
		}
	}

	if (!any)
	{
		Q_strlcat(line, " none", size);
	}
}
