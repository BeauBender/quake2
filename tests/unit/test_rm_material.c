/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * TASK451: a wall's class by its texture's name,
 * src/client/refresh/metal/rm_material.c.
 *
 * =======================================================================
 */

#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_material.h"

TEST(rm_material_knows_a_wall_by_its_name)
{
	T_CHECK(rm_material_class("textures/e1u1/metal3_5.wal") == RM_MATERIAL_BARE);
	T_CHECK(rm_material_class("textures/e1u1/rocks19_1.wal") == RM_MATERIAL_ROCK);
	T_CHECK(rm_material_class("textures/mod/no_such_name.wal") == RM_MATERIAL_UNKNOWN);
	T_CHECK(rm_material_class(NULL) == RM_MATERIAL_UNKNOWN);
}
