/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * The display of a screen, sharp (TASK452), the pure part:
 * header/rm_detail.h says what each function does. The C library alone.
 *
 * =======================================================================
 */

#include <string.h>

#include "header/rm_detail.h"

int
rm_display_size(int row, int *w, int *h)
{
	const rm_screen_t *s = rm_screen(row);

	if (!s)
	{
		*w = *h = 0;
		return 0;
	}

	*w = s->w * RM_DISPLAY_SCALE;
	*h = s->h * RM_DISPLAY_SCALE;
	return 1;
}
