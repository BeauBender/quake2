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

/*
 * The class of an image by its game path ("textures/e1u1/metal3_5.wal"),
 * with any extension and in any case: that of the longest family of the
 * table that its name begins with, where the name goes on with no letter
 * (a family that ends in a digit: with no digit either). "metal" is the
 * family of metal3_5 and not of metals_1. A "+0" before the name, which
 * the game's animated pictures have, does not count.
 */
int rm_material_class(const char *name);

/* a class's name for the log */
const char *rm_material_name(int klass);

/*
 * How a class shines: the middle polish, how far a worn or a grimed place
 * leaves it, and the share of the polish that a stain takes: rust, moss
 * (mtl_material_polish). The first two are 0 for a class that never shines
 * and for what is no class.
 */
typedef struct
{
	float mid, spread, stain;
	int width;               /* of its highlights: MTL_MATERIAL_WIDE, _MIDDLE or _NARROW */
	float tint;   /* how far a highlight takes the texel's own colour and not its lightness: metal 0.65, paint 0 (mtl_material_even) */
} rm_material_shine_t;

const rm_material_shine_t *rm_material_shine(int klass);

/*
 * The mip of a picture, upload texels across for units of the wall, whose
 * texel covers RM_MATERIAL_BLUR units: the blurred level that a texel is
 * held against. 0 for a picture that is too small to have one.
 */
#define RM_MATERIAL_BLUR 8

float rm_material_level(int upload, int units);

/*
 * What the draw of a wall without detail of its own is told (rm_detail_t's
 * worn): the three numbers of its class, the first two times strength (0
 * to RM_MATERIAL_MOST), the blurred level, and the class's width. All 0, a wall that stays
 * dull, for a class that never shines, a strength that is none or no
 * number, and a picture without a size.
 */
#define RM_MATERIAL_MOST 2.0f

void rm_material_wall(const char *name, int units_w, int units_h, int upload_w, int upload_h, float strength, float *worn);

#endif
