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

qboolean
KeyLog_Typing(int dest, int state, qboolean field)
{
	return false;
}

qboolean
KeyLog_MayName(keylog_t *l, int scancode, qboolean down, qboolean repeat, qboolean typing)
{
	return true;
}

void
KeyLog_EventLine(char *line, size_t size, keylog_t *l, const keylog_event_t *e)
{
	line[0] = '\0';
}

void
KeyLog_PressLine(char *line, size_t size, keylog_t *l, int phase, int scancode, const char *name,
		qboolean typing, const char *to)
{
	line[0] = '\0';
}

void
KeyLog_BoardsLine(char *line, size_t size, const keylog_t *l, const keylog_boards_t *b)
{
	line[0] = '\0';
}
