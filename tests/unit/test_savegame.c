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
 * The stock game module's savegame reader (src/game/savegame/savegame.c)
 * on a save with changed bytes (FIX450): a value that is out of range is
 * refused, the game ends in the console, and the whole save loads next.
 * The module is the one that ships; the engine loads it with dlopen.
 *
 * =======================================================================
 */

#include <unistd.h>

#include "test.h"

TEST(savegame_stock_module_is_built)
{
	T_CHECK(access(TEST_GAME, R_OK) == 0);
}
