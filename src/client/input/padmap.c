/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The controller's default mapping and button names (TASK333): a stub
 * for the failing tests.
 *
 * =======================================================================
 */

#include <stddef.h>
#include "../header/client.h"
#include "header/padmap.h"

int
PadMap_Default(int i, int *key, const char **cmd)
{
	return 0;
}

const char *
PadMap_DefaultFor(int key)
{
	return NULL;
}

int
PadMap_Untouched(char *const *bindings)
{
	return 0;
}

int
PadMap_AutoWanted(int autobind, int physical, char *const *bindings)
{
	return 0;
}

const char *
PadMap_StyleName(int key, int style)
{
	return NULL;
}

int
PadMap_LabelStyle(int requested, int pad, int touch, int kind)
{
	return LBL_SDL;
}
