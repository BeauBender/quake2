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
 * =======================================================================
 *
 * A wall's detail up close (TASK432): which textures have one, the
 * pictures it is made of, and what the draws are told. The pure part is
 * rm_detail.c (the C library alone), held by tests/unit/test_rm_detail.c;
 * the view's part is rm_detailscene.c, the back end's rmb_gbuf.m and
 * rmb_rtdir.m.
 *
 * =======================================================================
 */

#ifndef RM_DETAIL_H
#define RM_DETAIL_H

#include "../common/mtl_shader_math.h"
#include "../common/mtl_detail_math.h"

/* the materials; 0 is a texture without detail */
#define RM_DETAIL_NONE 0
#define RM_DETAIL_RUST 1
#define RM_DETAIL_METAL 2    /* of no texture alone: rusted walls where they are bare */

/* the material of an image by its game path ("textures/e1u1/metal2_1.wal"), with any extension and in any case */
int rm_detail_material(const char *name);

/*
 * The picture of a material, MTL_DETAIL_SIZE a side, RGBA, which tiles: the
 * colour's change (128 none, its mean exactly), the slope of the height to
 * the right and down (128 level, their means exactly), the height. Rust is
 * crusted, with a few shallow pits; RM_DETAIL_METAL, the plate under it, is
 * smooth, with fine lines and scratches. 0 without memory, and rgba is not
 * written.
 */
int rm_detail_picture(int material, unsigned char *rgba);

/*
 * What a listed wall has of its own, from its picture (RGBA, w x h texels,
 * repeated) and its row in the table, MTL_DETAIL_DENSITY texels a unit: the
 * slopes of its rivets, its seams and the border of rust and metal (red and
 * green, as above), where it is metal, rust or a rivet (blue: 0, 128, 255), and what
 * its colour is multiplied by, mtl_detail_shape's byte (alpha). The caller
 * frees it. NULL without memory, or for a wall that is not listed.
 */
unsigned char *rm_detail_shapes(const char *name, const unsigned char *rgba, int w, int h, int *ow, int *oh);

/* a strength from a cvar: held to 0 to max, 0 for what is no number */
float rm_detail_strength(float v, float max);

/* rm_gbuf.metal's rm_detail, 36 bytes */
typedef struct
{
	float color, bump, shape;   /* the strengths */
	float tile[2];              /* the detail pictures on one of the wall's, across and down */
	int on;                     /* this draw's wall has detail */
	int pack;                   /* Ray traced: the tilt goes to the trace, no light is changed here */
	int lit;                    /* the lightmap holds the moving lights already */
	float shine;                /* TASK430: the strength of the highlights */
} rm_detail_t;

#endif
