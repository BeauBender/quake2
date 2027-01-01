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

/* the material of an image by its game path ("textures/e1u1/metal2_1.wal"), with any extension and in any case */
int rm_detail_material(const char *name);

/*
 * The detail picture of rusted metal, MTL_DETAIL_SIZE a side, RGBA, which
 * tiles: the colour's change (128 none, its mean exactly), the slope of the
 * height to the right and down (128 level, their means exactly), the height.
 * 0 without memory, and rgba is not written.
 */
int rm_detail_picture(unsigned char *rgba);

/*
 * The large shapes of a wall out of its own picture (RGBA, w x h, repeated):
 * the slope of its softened light and dark, in red and green as above, bright
 * counting as high. 0 without memory or texels, and out is not written.
 */
int rm_detail_shapes(const unsigned char *rgba, int w, int h, unsigned char *out);

/* a strength from a cvar: held to 0 to max, 0 for what is no number */
float rm_detail_strength(float v, float max);

/* rm_gbuf.metal's rm_detail, 32 bytes */
typedef struct
{
	float color, bump, shape;   /* the strengths */
	float tile[2];              /* the detail pictures on one of the wall's, across and down */
	int on;                     /* this draw's wall has detail */
	int pack;                   /* Ray traced: the tilt goes to the trace, no light is changed here */
	int lit;                    /* the lightmap holds the moving lights already */
} rm_detail_t;

#endif
