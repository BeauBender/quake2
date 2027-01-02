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
 * TASK451: what a wall is made of, by its texture's name, and how that
 * shines. The pure part is rm_material.c (the C library alone), held by
 * tests/unit/test_rm_material.c; the arithmetic that the shaders share is
 * common/mtl_material_math.h.
 *
 * =======================================================================
 */

#ifndef RM_MATERIAL_H
#define RM_MATERIAL_H

/* the classes; 0 is a texture that no family of the table names, dull as ever */
enum
{
	RM_MATERIAL_UNKNOWN,
	RM_MATERIAL_BARE,        /* bare metal */
	RM_MATERIAL_PAINT,       /* painted metal */
	RM_MATERIAL_PIPE,
	RM_MATERIAL_GRATE,
	RM_MATERIAL_FLOOR,       /* a worn floor */
	RM_MATERIAL_CONCRETE,
	RM_MATERIAL_ROCK,        /* these three never shine */
	RM_MATERIAL_FLESH,
	RM_MATERIAL_WOOD,
	RM_MATERIAL_CLASSES
};

/* the class of an image by its game path ("textures/e1u1/metal3_5.wal"), with any extension and in any case */
int rm_material_class(const char *name);

/* a class's name for the log */
const char *rm_material_name(int klass);

#endif
