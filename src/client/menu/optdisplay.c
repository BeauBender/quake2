/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The settings optimizer's in-run text as the client's screen code asks
 * for it (TASK343): a client-side query over the menu's rules, so that
 * cl_screen.c includes none of the menu's headers.
 *
 * =======================================================================
 */

#include "../../common/header/common.h"
#include "../header/client.h"
#include "header/vidrules.h"
#include "header/optsearch.h"

/* the client header repeats the sizes of the rules header: keep them one */
_Static_assert(M_OPTIMIZE_LINES == VIDOPTRES_LINES && M_OPTIMIZE_LINELEN == VIDOPTRES_LINELEN,
		"M_OPTIMIZE_LINES and M_OPTIMIZE_LINELEN must equal VIDOPTRES_LINES and VIDOPTRES_LINELEN");

int
M_OptimizeText(char lines[M_OPTIMIZE_LINES][M_OPTIMIZE_LINELEN])
{
	const char *before[RTPRESET_MAXROWS], *after[RTPRESET_MAXROWS];
	vidoptres_in_t in;

	if (!Optimize_Running())
	{
		return 0;
	}
	Optimize_View(&in, before, after);
	return VidRules_OptimizeText(&in, lines);
}
