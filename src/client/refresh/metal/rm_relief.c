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
 * The worked shape of a wall (TASK429, second part), see header/rm_relief.h.
 * The numbers are places in the original game's textures, read off by hand:
 * where a bar begins, how wide a hole is. Nothing of the pictures is here.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "common/mtl_shader_math.h"
#include "common/mtl_detail_math.h"
#include "common/mtl_relief_math.h"
#include "header/rm_relief.h"

#ifdef __APPLE__
#include <dispatch/dispatch.h>   /* of the system: a wall's rows are shared over the cores */
#endif

/*
 * No place is made lighter than this for what the shapes beside it take, or a
 * hole would have a pale ring. Then all of the picture is, by one number for
 * each colour, so that the wall is as light as the game's: its bars are
 * lighter as its gaps are darker. That number is no more than RM_RELIEF_LIFT.
 */
#define RM_RELIEF_MORE 1.0f
#define RM_RELIEF_LIFT 1.8f
#define RM_RELIEF_DIRT 0.3f    /* what the dirt in a corner takes, which the shader puts there */

/* and how much of the light a place loses to what stands round it, of all that those hide */
#define RM_RELIEF_SHADOW 0.75f

#define DENSITY ((int)MTL_DETAIL_DENSITY)

/*
 * A louvred grate in a frame, between two rails; above and below them the
 * open slots, half of each in this repeat of the picture and half in the next.
 */
static const rm_relief_shape_t ggrat4_2[] = {
	{ RM_RELIEF_FLAT, -2.0f, -7.5f, 130.0f, 5.5f, -0.7f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },      /* the slotted strip lies a little back */
	{ RM_RELIEF_FLAT, 1.9f, -3.2f, 4.1f, 3.2f, -4.0f, 0.0f, 0.35f, 20, 1, 6.4f, 0.0f },       /* the slots */
	{ RM_RELIEF_FLAT, -2.0f, 8.6f, 130.0f, 10.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },      /* the gap under the upper rail */
	{ RM_RELIEF_RIB, -2.0f, 5.4f, 130.0f, 8.8f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 120.4f, 130.0f, 122.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },   /* and under the lower one */
	{ RM_RELIEF_RIB, -2.0f, 117.3f, 130.0f, 120.5f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -0.5f, 9.0f, 0.5f, 120.0f, -0.9f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },       /* the seam to the next panel */
	{ RM_RELIEF_FLAT, 4.6f, 23.8f, 123.2f, 111.4f, 0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },      /* the frame */
	{ RM_RELIEF_FLAT, 8.0f, 27.6f, 119.6f, 108.4f, -2.6f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },     /* what is behind the slats */
	{ RM_RELIEF_SLAT, 8.2f, 31.6f, 119.4f, 35.3f, 0.2f, -1.7f, 0.5f, 1, 15, 0.0f, 5.0f },
	{ RM_RELIEF_SLAT, 8.2f, 27.0f, 119.4f, 30.3f, 0.2f, -1.4f, 0.5f, 1, 1, 0.0f, 0.0f },
};

/* the same wall with thick round bars, far apart, in place of the slats, and moss on them */
static const rm_relief_shape_t ggrat4_1[] = {
	{ RM_RELIEF_FLAT, -2.0f, -7.5f, 130.0f, 5.5f, -0.7f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 1.9f, -3.2f, 4.1f, 3.2f, -4.0f, 0.0f, 0.35f, 20, 1, 6.4f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 8.6f, 130.0f, 10.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, -2.0f, 5.4f, 130.0f, 8.8f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 120.4f, 130.0f, 122.6f, -1.2f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, -2.0f, 117.3f, 130.0f, 120.5f, 1.0f, 0.1f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -0.5f, 9.0f, 0.5f, 120.0f, -0.9f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 4.6f, 24.2f, 123.4f, 111.0f, 0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 8.4f, 28.4f, 119.4f, 108.4f, -2.8f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 8.6f, 31.7f, 119.2f, 35.3f, 0.4f, -1.2f, 0.3f, 1, 13, 0.0f, 6.0f },
};

/* two sunk plates between two strips with a row of holes in each */
static const rm_relief_shape_t grate2_5[] = {
	{ RM_RELIEF_FLAT, 11.2f, -2.0f, 53.4f, 66.0f, -0.9f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },       /* the plates */
	{ RM_RELIEF_FLAT, 11.2f, -1.5f, 53.4f, -0.3f, -1.9f, 0.0f, 0.4f, 1, 2, 0.0f, 32.0f },      /* the gap over each */
	{ RM_RELIEF_RIB, 11.2f, -0.2f, 53.4f, 1.5f, -0.3f, -0.9f, 0.3f, 1, 2, 0.0f, 32.0f },       /* and its upper edge, turned out */
	{ RM_RELIEF_FLAT, -0.6f, -2.0f, 0.5f, 66.0f, -1.0f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },        /* the seam to the next strip */
	{ RM_RELIEF_RIB, 0.9f, -2.0f, 3.6f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 59.8f, -2.0f, 63.2f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 9.0f, -2.0f, 11.3f, 66.0f, 0.5f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 53.3f, -2.0f, 55.6f, 66.0f, 0.5f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 5.9f, 1.8f, 8.2f, 4.2f, -4.0f, 0.0f, 0.35f, 1, 10, 0.0f, 6.45f },
	{ RM_RELIEF_FLAT, 56.3f, 1.8f, 58.7f, 4.2f, -4.0f, 0.0f, 0.35f, 1, 10, 0.0f, 6.45f },
};

/* the plate under and over the two grates, whose slots are half in this picture and half in theirs: the strip and the slots are as there */
static const rm_relief_shape_t grate2_2[] = {
	{ RM_RELIEF_FLAT, -2.0f, -7.5f, 66.0f, 5.5f, -0.7f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 1.9f, -3.2f, 4.1f, 3.2f, -4.0f, 0.0f, 0.35f, 10, 1, 6.4f, 0.0f },
	{ RM_RELIEF_FLAT, 2.0f, 11.6f, 62.4f, 55.4f, 0.5f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },         /* a low rim */
	{ RM_RELIEF_FLAT, 4.2f, 13.6f, 60.6f, 53.6f, -0.5f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },        /* and the plate in it */
};

/* floor3_1 and floor1_6: plates on a point, with a groove between them */
static const rm_relief_shape_t diamonds[] = {
	{ RM_RELIEF_NET, 8.4f, 0.4f, 1.15f, 0.0f, -0.6f, 0.0f, 0.5f, 1, 1, 16.0f, 16.0f },
};

/* metal2_2 and metl5b_1: a large plate with eight bolts, which the table of rm_detail.c has */
static const rm_relief_shape_t bolted[] = {
	{ RM_RELIEF_FLAT, -0.6f, -2.0f, 0.5f, 130.0f, -0.7f, 0.0f, 0.7f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, -0.6f, 130.0f, 0.5f, -0.7f, 0.0f, 0.7f, 1, 1, 0.0f, 0.0f },
};

/* ten bars between two rails, and nothing but dark behind them */
static const rm_relief_shape_t grate1_4[] = {
	{ RM_RELIEF_FLAT, -0.6f, -2.0f, 0.6f, 66.0f, -1.0f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },        /* the seam to the next one */
	{ RM_RELIEF_RIB, 0.9f, -2.0f, 3.8f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 60.9f, -2.0f, 63.7f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 6.0f, -2.0f, 58.8f, 66.0f, -4.0f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 5.8f, 4.0f, 59.0f, 7.9f, 0.3f, -1.1f, 0.3f, 1, 10, 0.0f, 6.45f },
};

/* the same bars in a wider frame, and half of a row of short ones at either side: the other half is over the picture's edge */
static const rm_relief_shape_t grate1_2[] = {
	{ RM_RELIEF_FLAT, 54.8f, -2.0f, 56.4f, 66.0f, -0.8f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 11.4f, -2.0f, 13.6f, 66.0f, 0.6f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 50.7f, -2.0f, 52.8f, 66.0f, 0.6f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 13.8f, -2.0f, 50.6f, 66.0f, -4.0f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 13.6f, 4.0f, 50.8f, 7.9f, 0.3f, -1.1f, 0.3f, 1, 10, 0.0f, 6.45f },
	{ RM_RELIEF_FLAT, -2.9f, 1.6f, 2.9f, 4.0f, -4.0f, 0.0f, 0.35f, 1, 10, 0.0f, 6.45f },
};

/* two plates, each with five upright slots that have a rim */
static const rm_relief_shape_t grate1_1[] = {
	{ RM_RELIEF_FLAT, -0.6f, -2.0f, 0.6f, 66.0f, -1.0f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 0.9f, -2.0f, 3.8f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 60.9f, -2.0f, 63.6f, 66.0f, 0.6f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 4.2f, 0.2f, 60.4f, 2.4f, 0.45f, 0.0f, 0.3f, 1, 2, 0.0f, 32.0f },          /* the lip of each plate, and the gap under it */
	{ RM_RELIEF_FLAT, 4.2f, 2.9f, 60.4f, 3.7f, -0.45f, 0.0f, 0.4f, 1, 2, 0.0f, 32.0f },
	{ RM_RELIEF_FLAT, 4.2f, 31.2f, 60.4f, 32.0f, -0.9f, 0.0f, 0.4f, 1, 2, 0.0f, 32.0f },
	{ RM_RELIEF_FLAT, 9.9f, 8.5f, 15.1f, 21.6f, 0.45f, 0.0f, 0.5f, 5, 2, 10.0f, 32.0f },
	{ RM_RELIEF_FLAT, 10.9f, 9.5f, 14.1f, 20.3f, -4.0f, 0.0f, 0.4f, 5, 2, 10.0f, 32.0f },
};

/* a plate with two rows of short slots, and at either side half of another row; it lies as a floor too */
static const rm_relief_shape_t grate2_7[] = {
	{ RM_RELIEF_RIB, 12.7f, -2.0f, 16.0f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 48.7f, -2.0f, 52.0f, 66.0f, 0.7f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 52.0f, -2.0f, 53.2f, 66.0f, -0.9f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 20.0f, 5.9f, 30.0f, 9.0f, -4.0f, 0.0f, 0.4f, 2, 8, 16.0f, 8.0f },
	{ RM_RELIEF_FLAT, -2.9f, 1.6f, 2.9f, 4.0f, -4.0f, 0.0f, 0.35f, 1, 10, 0.0f, 6.45f },
};

/* a floor one can look through: four gratings, each of six bars across over two along, and nothing under them */
static const rm_relief_shape_t grnx2_7[] = {
	{ RM_RELIEF_FLAT, -0.8f, -2.0f, 0.7f, 66.0f, -1.2f, 0.0f, 0.4f, 2, 1, 32.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, -0.8f, 66.0f, 0.7f, -1.2f, 0.0f, 0.4f, 1, 2, 0.0f, 32.0f },
	{ RM_RELIEF_FLAT, 2.9f, 2.9f, 30.1f, 29.3f, -4.0f, 0.0f, 0.4f, 2, 2, 32.0f, 32.0f },
	{ RM_RELIEF_RIB, 10.9f, 2.8f, 13.1f, 29.4f, -0.2f, -1.3f, 0.3f, 2, 2, 32.0f, 32.0f },
	{ RM_RELIEF_RIB, 20.9f, 2.8f, 23.1f, 29.4f, -0.2f, -1.3f, 0.3f, 2, 2, 32.0f, 32.0f },
	{ RM_RELIEF_RIB, 2.8f, 4.8f, 30.2f, 7.1f, 0.3f, -0.7f, 0.3f, 2, 6, 32.0f, 4.0f },
	{ RM_RELIEF_RIB, 2.8f, 36.8f, 30.2f, 39.1f, 0.3f, -0.7f, 0.3f, 2, 6, 32.0f, 4.0f },
};

/* a wall with four hollows, deepest at the top, where a hand or a cable goes in, each with a worn rim */
static const rm_relief_shape_t green3_3[] = {
	{ RM_RELIEF_FLAT, 12.7f, 6.0f, 51.5f, 26.2f, 0.5f, 0.0f, 0.6f, 1, 4, 0.0f, 32.0f },
	{ RM_RELIEF_SLAT, 14.9f, 8.3f, 49.6f, 24.2f, -0.1f, -1.7f, 0.5f, 1, 4, 0.0f, 32.0f },
};

/* four plates, each hung over the next, between two rails; the slots at either side are halves, as those of grate2_7 */
static const rm_relief_shape_t blum12_1[] = {
	{ RM_RELIEF_FLAT, 9.2f, -0.5f, 118.8f, 3.7f, 0.9f, 0.0f, 0.5f, 1, 4, 0.0f, 32.0f },
	{ RM_RELIEF_FLAT, 9.2f, 3.8f, 118.8f, 5.9f, -1.3f, 0.0f, 0.4f, 1, 4, 0.0f, 32.0f },
	{ RM_RELIEF_RIB, 9.3f, -2.0f, 11.7f, 130.0f, 0.6f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 116.3f, -2.0f, 118.7f, 130.0f, 0.6f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 7.2f, -2.0f, 9.2f, 130.0f, -1.5f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 118.8f, -2.0f, 120.8f, 130.0f, -1.5f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 3.7f, -2.0f, 7.2f, 130.0f, 0.9f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 120.8f, -2.0f, 124.3f, 130.0f, 0.9f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.2f, 1.6f, 2.2f, 4.2f, -4.0f, 0.0f, 0.35f, 1, 20, 0.0f, 6.4f },
};

/* a stained sheet that goes in under a beam and comes out to a sill */
static const rm_relief_shape_t blume6_2[] = {
	{ RM_RELIEF_SLAT, -2.0f, 7.6f, 130.0f, 25.0f, 0.25f, -1.3f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 117.9f, 130.0f, 119.6f, -1.0f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 119.6f, 130.0f, 126.0f, 0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 126.6f, 130.0f, 128.0f, -0.8f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, 0.2f, 130.0f, 7.5f, 0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
};

/* metal3_2 and, without the last three, metal3_3: a plate in a low frame, and the seam over its middle */
static const rm_relief_shape_t framed[] = {
	{ RM_RELIEF_FLAT, 0.0f, 0.0f, 64.0f, 64.0f, 0.4f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 3.6f, 2.6f, 60.0f, 60.9f, 0.0f, 0.0f, 0.7f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -0.6f, -2.0f, 0.6f, 66.0f, -0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, -2.0f, -1.0f, 66.0f, 0.2f, -0.8f, 0.0f, 0.5f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 3.0f, 28.4f, 61.0f, 31.0f, 0.5f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_RIB, 3.0f, 31.9f, 61.0f, 34.0f, 0.5f, 0.0f, 0.3f, 1, 1, 0.0f, 0.0f },
	{ RM_RELIEF_FLAT, 0.0f, 30.8f, 64.0f, 32.0f, -0.9f, 0.0f, 0.4f, 1, 1, 0.0f, 0.0f },
};

#define SHAPES(a) a, (int)(sizeof(a) / sizeof(a[0]))

static const rm_relief_t reliefs[RM_RELIEF_COUNT] = {
	/* shapes, deep, high, bend, plate, whole, rivet, collar, painted, folds, mossy */
	{ NULL, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(ggrat4_2), 4.0f, 1.0f, 0.5f, 0.0f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(ggrat4_1), 4.0f, 1.0f, 0.5f, 0.0f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 1 },
	{ SHAPES(grate2_5), 4.0f, 0.8f, 0.0f, 1.0f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(grate2_2), 4.0f, 0.8f, 0.0f, 1.0f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(diamonds), 1.0f, 0.4f, 0.0f, 0.0f, 1, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(bolted), 1.5f, 0.8f, 0.0f, 1.0f, 0, 1.7f, 4.1f, 0.6f, 0.0f, 0 },
	{ NULL, 0, 0.8f, 0.8f, 0.0f, 0.0f, 1, 1.0f, 0.0f, 0.5f, 0.0f, 0 },
	{ SHAPES(bolted), 1.5f, 1.0f, 0.0f, 0.4f, 0, 1.7f, 4.1f, 0.9f, 0.0f, 0 },
	{ SHAPES(grate1_4), 4.0f, 0.9f, 0.4f, 0.0f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(grate1_2), 4.0f, 0.9f, 0.4f, 0.0f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(grate1_1), 4.0f, 0.9f, 0.0f, 0.6f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(grate2_7), 4.0f, 0.9f, 0.0f, 0.6f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(grnx2_7), 4.0f, 0.5f, 0.0f, 0.0f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(green3_3), 2.0f, 0.8f, 0.0f, 0.6f, 0, 1.0f, 0.0f, 0.3f, 0.0f, 0 },
	{ SHAPES(blum12_1), 4.0f, 1.1f, 0.0f, 0.8f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ SHAPES(blume6_2), 1.6f, 1.0f, 0.0f, 1.0f, 0, 1.0f, 0.0f, 0.3f, 0.0f, 1 },
	{ SHAPES(framed), 1.5f, 0.7f, 0.0f, 0.6f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ framed, 4, 1.5f, 0.7f, 0.0f, 0.6f, 0, 1.0f, 0.0f, 0.0f, 0.0f, 0 },
	{ NULL, 0, 3.6f, 0.1f, 0.0f, 0.0f, MTL_RELIEF_STONE, 1.0f, 0.0f, 0.35f, 2.4f, 0 },
};

const rm_relief_t *
rm_relief(int row)
{
	return ((row > RM_RELIEF_NONE) && (row < RM_RELIEF_COUNT)) ? &reliefs[row] : NULL;
}

int rm_relief_run;

typedef struct
{
	void *arg;
	void (*fn)(void *arg, int from, int to);
	int n, run;
} relief_rows_t;

#ifdef __APPLE__
static void
relief_rows_part(void *arg, size_t part)
{
	const relief_rows_t *r = arg;
	const int from = (int)part * r->run, to = (from + r->run < r->n) ? from + r->run : r->n;

	r->fn(r->arg, from, to);
}
#endif

void
rm_relief_rows(int n, int run, void *arg, void (*fn)(void *arg, int from, int to))
{
	const relief_rows_t r = { arg, fn, n, (rm_relief_run > 0) ? rm_relief_run : run };

#ifdef __APPLE__
	if ((rm_relief_run >= 0) && (r.run > 0) && (n > r.run))
	{
		dispatch_apply_f((size_t)((n + r.run - 1) / r.run), dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0),
				(void *)&r, relief_rows_part);
		return;
	}
#endif

	if (r.n > 0)
	{
		fn(arg, 0, n);
	}
}

static float
relief_rand(unsigned seed, unsigned i)
{
	return (float)(mtl_detail_hash(mtl_detail_hash(i * 0x27d4eb2du ^ seed) + seed) & 0xffffu) / 65535.0f;
}

/* smooth noise, -1 to 1, one number each step units; it repeats with the wall, whose sides step has to divide */
static float
relief_noise(float u, float v, int w, int h, int step, unsigned seed)
{
	const int nx = w / step, ny = h / step;
	const float fx = u / (float)step, fy = v / (float)step;
	const int ix = (int)floorf(fx), iy = (int)floorf(fy);
	float tx = fx - (float)ix, ty = fy - (float)iy, n[4];
	int k;

	for (k = 0; k < 4; k++)
	{
		const int x = ((ix + (k & 1)) % nx + nx) % nx, y = ((iy + (k >> 1)) % ny + ny) % ny;

		n[k] = relief_rand(seed, (unsigned)(y * nx + x));
	}

	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);
	n[0] += tx * (n[1] - n[0]);
	n[2] += tx * (n[3] - n[2]);
	return 2.0f * (n[0] + ty * (n[2] - n[0])) - 1.0f;
}

/*
 * The numbers of n smooth noises over one wall, each relief_rand of every
 * place of its grid, made once: a wall asks for each of them at every texel,
 * and the two sums behind one took most of a wall's time. NULL without memory.
 */
static float *
relief_grids(int w, int h, const int *step, const unsigned *seed, int n, const float **grid)
{
	size_t all = 0;
	float *v;
	int i, k;

	for (i = 0; i < n; i++)
	{
		all += (size_t)(w / step[i]) * (size_t)(h / step[i]);
	}

	v = malloc(all * sizeof(*v));

	for (i = 0, all = 0; v && (i < n); i++)
	{
		const int count = (w / step[i]) * (h / step[i]);

		grid[i] = v + all;

		for (k = 0; k < count; k++)
		{
			v[all + (size_t)k] = relief_rand(seed[i], (unsigned)k);
		}

		all += (size_t)count;
	}

	return v;
}

/* relief_noise by one of those grids: the same number */
static float
relief_grid(const float *grid, float u, float v, int w, int h, int step)
{
	const int nx = w / step, ny = h / step;
	const float fx = u / (float)step, fy = v / (float)step;
	const int ix = (int)floorf(fx), iy = (int)floorf(fy);
	const int x0 = (ix % nx + nx) % nx, x1 = ((ix + 1) % nx + nx) % nx, y0 = ((iy % ny + ny) % ny) * nx, y1 = (((iy + 1) % ny + ny) % ny) * nx;
	float tx = fx - (float)ix, ty = fy - (float)iy, n[4];

	n[0] = grid[y0 + x0];
	n[1] = grid[y0 + x1];
	n[2] = grid[y1 + x0];
	n[3] = grid[y1 + x1];
	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);
	n[0] += tx * (n[1] - n[0]);
	n[2] += tx * (n[3] - n[2]);
	return 2.0f * (n[0] + ty * (n[2] - n[0])) - 1.0f;
}

/* the height that one shape gives a place x, y from its rectangle's corner; in: how much of the place it has */
static float
relief_shape(const rm_relief_shape_t *s, float x, float y, float *in)
{
	const float w = s->x1 - s->x0, h = s->y1 - s->y0;
	const float ex = (x < w - x) ? x : w - x, ey = (y < h - y) ? y : h - y, e = (ex < ey) ? ex : ey;

	*in = mtl_detail_step(-0.5f * s->soft, 0.5f * s->soft, e);

	if (s->kind == RM_RELIEF_RIB)
	{
		const float across = (w > h) ? 2.0f * y / h - 1.0f : 2.0f * x / w - 1.0f, a = 1.0f - across * across;

		return s->low + (s->h - s->low) * sqrtf((a > 0.0f) ? a : 0.0f);
	}

	if (s->kind == RM_RELIEF_SLAT)
	{
		const float t = mtl_clamp01(y / h), lip = mtl_clamp01((t - 0.72f) / 0.28f);

		/* it leans out, and its lower edge is turned over */
		return s->low + (s->h - s->low) * (t * 1.1f - 0.1f * t * t) - 0.25f * lip * lip;
	}

	return s->h;
}

/* the net of grooves over the whole wall: both its sides are a whole number of dx long */
typedef struct
{
	const rm_relief_shape_t *s;
	int w, h;
	const float *warp;
	float *z;
} relief_net_t;

static void
relief_net_rows(void *arg, int from, int to)
{
	const relief_net_t *t = arg;
	const rm_relief_shape_t *s = t->s;
	const float *warp = t->warp;
	float *z = t->z;
	const int w = t->w, h = t->h, W = w * DENSITY, across = w / (int)s->dx, down = h / (int)s->dx;
	int i;

	for (i = from * W; i < to * W; i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2], v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2 + 1];
		const float a = (u + v - s->x0) / s->dx, b = (u - v - s->y0) / s->dx, fa = a - floorf(a), fb = b - floorf(b);
		/* from the nearest groove's middle, across it */
		const float from = ((fabsf(fa - 0.5f) > fabsf(fb - 0.5f)) ? 0.5f - fabsf(fa - 0.5f) : 0.5f - fabsf(fb - 0.5f)) * s->dx * 0.7071f;
		/* trodden down and filled with dirt here, as deep as it was made there */
		const float left = 0.65f + 0.35f * relief_noise(u, v, w, h, 8, 13u) + 0.15f * relief_noise(u, v, w, h, 2, 17u);
		const float in = mtl_clamp01(left) * (1.0f - mtl_detail_step(0.5f * (s->x1 - s->soft), 0.5f * (s->x1 + s->soft), from));
		/* the plate between four of them, by its middle: the same one over the wall's edges */
		const float ca = s->x0 + (floorf(a) + 0.5f) * s->dx, cb = s->y0 + (floorf(b) + 0.5f) * s->dx;
		const float mu = 0.5f * (ca + cb), mv = 0.5f * (ca - cb);
		const int ix = (int)floorf(2.0f * mu / s->dx + 0.25f), iy = (int)floorf(2.0f * mv / s->dx + 0.25f);
		const unsigned own = mtl_detail_hash((unsigned)(((iy % (2 * down)) + 2 * down) % (2 * down) * 256 + ((ix % (2 * across)) + 2 * across) % (2 * across)) + 977u);
		const float plate = 0.14f * (mtl_detail_rand(own, 0) - 0.5f) + 0.05f * (mtl_detail_rand(own, 1) - 0.5f) * (u - mu) +
			0.05f * (mtl_detail_rand(own, 2) - 0.5f) * (v - mv);

		z[i] += plate + in * (s->h - plate - z[i]);
	}
}

static void
relief_net(const rm_relief_shape_t *s, int w, int h, const float *warp, float *z)
{
	relief_net_t t = { s, w, h, warp, z };

	rm_relief_rows(h * DENSITY, RM_RELIEF_RUN, &t, relief_net_rows);
}

/* a cubic B-spline of a picture that repeats: a smooth height from its few texels */
static float
relief_spline(const float *v, int w, int h, float x, float y)
{
	const int ix = (int)floorf(x), iy = (int)floorf(y);
	float wx[4] = { 0.0f }, wy[4] = { 0.0f }, sum = 0.0f;
	int px[4], py[4], i, k;

	for (k = 0; k < 2; k++)
	{
		const float t = k ? y - (float)iy : x - (float)ix, s = 1.0f - t;
		float *o = k ? wy : wx;

		o[0] = s * s * s / 6.0f;
		o[1] = (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
		o[2] = (3.0f * s * s * s - 6.0f * s * s + 4.0f) / 6.0f;
		o[3] = t * t * t / 6.0f;
	}

	for (i = 0; i < 4; i++)
	{
		px[i] = ((ix - 1 + i) % w + w) % w;
		py[i] = (((iy - 1 + i) % h + h) % h) * w;
	}

	for (i = 0; i < 16; i++)
	{
		sum += wx[i & 3] * wy[i >> 2] * v[py[i >> 2] + px[i & 3]];
	}

	return sum;
}

/* from a to the nearest repeat of b */
static float
relief_apart(float a, float b, float period)
{
	const float d = a - b;

	return d - period * floorf(d / period + 0.5f);
}

/* how much of a place is a painted rivet or the shadow under one */
static float
relief_rivet(const rm_relief_wall_t *wall, float u, float v)
{
	float most = 0.0f;
	int i;

	for (i = 0; i < wall->nrivets; i++)
	{
		const float x = relief_apart(u, wall->rivets[i * 2], (float)wall->w) / wall->rivet;
		const float y = relief_apart(v, wall->rivets[i * 2 + 1] + 0.25f * wall->rivet, (float)wall->h) / wall->rivet;
		const float in = 1.0f - mtl_detail_step(1.5f, 1.8f, sqrtf(x * x + y * y));

		most = (in > most) ? in : most;
	}

	return most;
}

/* one shape, one of its repeats at px, py, put over the heights z; warp: where each place of the wall is moved to */
static void
relief_put(const rm_relief_shape_t *s, int w, int h, float px, float py, float more, const float *warp, float *z)
{
	const int W = w * DENSITY, H = h * DENSITY;
	const float round = 0.5f * s->soft + 0.35f;   /* the edge, and how far a place is moved */
	const float worn = (s->h < -3.0f) ? 0.45f : 1.0f;   /* the side of a deep hole goes down so steeply that a little of it is teeth */
	const int x0 = (int)floorf((px - round) * MTL_DETAIL_DENSITY), x1 = (int)ceilf((px + s->x1 - s->x0 + round) * MTL_DETAIL_DENSITY);
	const int y0 = (int)floorf((py - round) * MTL_DETAIL_DENSITY), y1 = (int)ceilf((py + s->y1 - s->y0 + round) * MTL_DETAIL_DENSITY);
	int x, y;

	for (y = y0; y < y1; y++)
	{
		for (x = x0; x < x1; x++)
		{
			/* the picture repeats: what goes over its edge is there on the other side */
			const int at = ((y % H + H) % H) * W + (x % W + W) % W;
			float in;
			const float to = relief_shape(s, ((float)x + 0.5f) / MTL_DETAIL_DENSITY + worn * warp[at * 2] - px,
					((float)y + 0.5f) / MTL_DETAIL_DENSITY + worn * warp[at * 2 + 1] - py, &in);

			if (in > 0.0f)
			{
				z[at] += in * (to + more - z[at]);
			}
		}
	}
}

#define RELIEF_REACH 30   /* the widest blur */

/* room for relief_blur's row, in numbers: a line's sums, and the line with what is beside its two ends */
#define RELIEF_ROW(w, h) (2 * (((w) > (h)) ? (w) : (h)) + 2 * RELIEF_REACH)

/*
 * n numbers a place of a picture that repeats, blurred over reach texels
 * each way, RELIEF_REACH at the most, in place; row is RELIEF_ROW of room.
 * Each sum takes its parts in the order from -reach to reach; a line is
 * laid out once with its ends beside it, so that all its sums take a part
 * at a time and no place is looked for by a division.
 */
static void
relief_blur(float *v, int n, int w, int h, int reach, float *row)
{
	const float all = 1.0f / (float)((reach + 1) * (reach + 1));
	int pass, i, j, k, a;

	for (pass = 0; pass < 2; pass++)
	{
		const int len = pass ? h : w, lines = pass ? w : h, step = (pass ? w : 1) * n, next = pass ? 1 : w;
		float *restrict sum = row, *restrict line = row + len;

		for (i = 0; i < lines; i++)
		{
			for (k = 0; k < n; k++)
			{
				float *at = &v[(i * next) * n + k];

				for (j = -reach; j < len + reach; j++)
				{
					line[j + reach] = at[((j % len + len) % len) * step];
				}

				for (j = 0; j < len; j++)
				{
					sum[j] = 0.0f;
				}

				for (a = -reach; a <= reach; a++)
				{
					const float part = (float)(reach + 1 - abs(a));
					const float *restrict from = &line[a + reach];

					for (j = 0; j < len; j++)
					{
						sum[j] += from[j] * part * all;
					}
				}

				for (j = 0; j < len; j++)
				{
					at[j * step] = sum[j];
				}
			}
		}
	}
}

/*
 * What the picture's own light and dark says of a wall's shape, added to the
 * heights z, high at the most: a light place stands out and a dark one lies
 * back, each against the light wide texels round it, both blurred over fine.
 * Not under a painted rivet.
 */
typedef struct
{
	const float *light, *warp;
	int w, h, W;
	float *z;
} relief_painted_t;

static void
relief_painted_rows(void *arg, int from, int to)
{
	const relief_painted_t *t = arg;
	const float *light = t->light, *warp = t->warp;
	float *z = t->z;
	const int w = t->w, h = t->h, W = t->W;
	int i;

	for (i = from * W; i < to * W; i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY + 1.6f * warp[i * 2], v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY + 1.6f * warp[i * 2 + 1];

		z[i] += relief_spline(light, w, h, u * 2.0f - 0.5f, v * 2.0f - 0.5f);
	}
}

static int
relief_painted(float high, int fine, int wide, const rm_relief_wall_t *wall, const float *warp, float *z)
{
	const int w = wall->w * 2, h = wall->h * 2, n = w * h, W = wall->w * DENSITY;
	float *light = malloc(((size_t)n * 2 + (size_t)RELIEF_ROW(w, h)) * sizeof(*light)), *round;
	relief_painted_t t = { light, warp, w, h, W, z };
	int i;

	if (!light)
	{
		return 0;
	}

	round = light + n;

	for (i = 0; i < n; i++)
	{
		float c[3];

		wall->color(wall->arg, ((float)(i % w) + 0.5f) * 0.5f, ((float)(i / w) + 0.5f) * 0.5f, c);
		light[i] = round[i] = 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2];
	}

	relief_blur(round, 1, w, h, wide, light + n * 2);
	relief_blur(light, 1, w, h, fine, light + n * 2);

	for (i = 0; i < n; i++)
	{
		const float v = 2.2f * (light[i] / ((round[i] > 0.01f) ? round[i] : 0.01f) - 1.0f);

		light[i] = high * ((v < -1.0f) ? -1.0f : (v > 1.0f) ? 1.0f : v) *
			(1.0f - relief_rivet(wall, ((float)(i % w) + 0.5f) * 0.5f, ((float)(i / w) + 0.5f) * 0.5f));
	}

	rm_relief_rows(wall->h * DENSITY, RM_RELIEF_RUN, &t, relief_painted_rows);
	free(light);
	return 1;
}

/*
 * Stone breaks along flat faces. Each place belongs to the nearest of some
 * points, one in each cell of step units, and lies in that point's own
 * plane, which leans its own way: where two planes meet is a broken edge.
 * low: the height of a place in the picture's own large folds, read at the
 * point, so that what is light there is a face that stands out. cell: the
 * four numbers of each cell's point, relief_rand of the seed that is the
 * faces' own, made once for the wall.
 */
static float
relief_face(const float *low, const float *cell, int w, int h, int step, float lean, float u, float v)
{
	const int nx = w / step, ny = h / step, cx = (int)floorf(u / (float)step), cy = (int)floorf(v / (float)step);
	float near = 1e9f, z = 0.0f;
	int xs[3], ys[3], i;

	for (i = 0; i < 3; i++)
	{
		xs[i] = ((cx + i - 1) % nx + nx) % nx;
		ys[i] = (((cy + i - 1) % ny + ny) % ny) * nx;
	}

	for (i = 0; i < 9; i++)
	{
		const int x = cx + i % 3 - 1, y = cy + i / 3 - 1;
		const float *own = &cell[(ys[i / 3] + xs[i % 3]) * 4];
		const float du = u - ((float)x + own[0]) * (float)step;
		const float dv = v - ((float)y + own[1]) * (float)step;
		/* they are longer than they are wide, and lie aslant */
		const float a = 1.2f * du + 0.5f * dv, b = 0.75f * dv - 0.35f * du, far = a * a + b * b;

		if (far < near)
		{
			const int px = (((int)floorf((u - du) * 2.0f)) % (w * 2) + w * 2) % (w * 2), py = (((int)floorf((v - dv) * 2.0f)) % (h * 2) + h * 2) % (h * 2);

			near = far;
			z = low[py * w * 2 + px] + lean * (2.0f * own[2] - 1.0f) * du +
				lean * (2.0f * own[3] - 1.0f) * dv;
		}
	}

	return z;
}

typedef struct
{
	const rm_relief_t *r;
	const float *low, *grid[4], *cell[2];
	int w, h;
	float *z;
} relief_stone_t;

static void
relief_stone_rows(void *arg, int from, int to)
{
	const relief_stone_t *t = arg;
	const rm_relief_t *r = t->r;
	const float *low = t->low;
	float *z = t->z;
	const int w = t->w, h = t->h, W = w * DENSITY;
	int i;

	for (i = from * W; i < to * W; i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY, v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY;
		/* no edge is straight */
		const float a = u + 0.9f * relief_grid(t->grid[0], u, v, w, h, 4) + 0.35f * relief_grid(t->grid[1], u, v, w, h, 1);
		const float b = v + 0.9f * relief_grid(t->grid[2], u, v, w, h, 4) + 0.35f * relief_grid(t->grid[3], u, v, w, h, 1);

		z[i] = 0.25f * z[i] + 0.6f * relief_face(low, t->cell[0], w, h, 16, 0.26f, a, b) + 0.25f * relief_face(low, t->cell[1], w, h, 8, 0.24f, a, b) - 0.7f * r->folds;
	}
}

/* a wall of stone: large faces, smaller ones broken out of them, and the cracks of its picture. All of it lies behind the wall's own face, where the eye's line goes */
static int
relief_stone(const rm_relief_t *r, const rm_relief_wall_t *wall, const float *warp, float *z)
{
	static const int step[4] = { 4, 1, 4, 1 };
	static const unsigned seed[4] = { 29u, 31u, 37u, 39u };
	const int w = wall->w, h = wall->h, W = w * DENSITY, lw = w * 2, lh = h * 2;
	const int large = (w / 16) * (h / 16) * 4, small = (w / 8) * (h / 8) * 4;
	float *low = malloc(((size_t)lw * (size_t)lh + (size_t)(large + small)) * sizeof(*low));
	relief_stone_t t = { r, low, { NULL, NULL, NULL, NULL }, { NULL, NULL }, w, h, z };
	float *grids = relief_grids(w, h, step, seed, 4, t.grid);
	int i;

	if (!low || !grids || !relief_painted(r->folds, 6, 30, wall, warp, z))
	{
		free(low);
		free(grids);
		return 0;
	}

	for (i = 0; i < lw * lh; i++)
	{
		low[i] = z[((i / lw) * (DENSITY / 2)) * W + (i % lw) * (DENSITY / 2)];
	}

	/* the numbers of each face's cell, the large ones and the small */
	t.cell[0] = low + lw * lh;
	t.cell[1] = t.cell[0] + large;

	for (i = 0; i < large; i++)
	{
		low[lw * lh + i] = relief_rand(51u, (unsigned)i);
	}

	for (i = 0; i < small; i++)
	{
		low[lw * lh + large + i] = relief_rand(53u, (unsigned)i);
	}

	rm_relief_rows(h * DENSITY, RM_RELIEF_RUN, &t, relief_stone_rows);
	free(low);
	free(grids);
	return relief_painted(r->painted, 1, 9, wall, warp, z);
}

/* the ring under each large bolt: a plate of its own, with a worn edge, which a bolt that is gone leaves behind */
typedef struct
{
	const rm_relief_t *r;
	const rm_relief_wall_t *wall;
	const float *warp;
	float *z;
} relief_collars_t;

static void
relief_collars_rows(void *arg, int from, int to)
{
	const relief_collars_t *t = arg;
	const rm_relief_t *r = t->r;
	const rm_relief_wall_t *wall = t->wall;
	const float *warp = t->warp;
	float *z = t->z;
	const int W = wall->w * DENSITY;
	int i, k;

	for (i = from * W; i < to * W; i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2], v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY + warp[i * 2 + 1];

		for (k = 0; k < wall->nrivets; k++)
		{
			const float x = relief_apart(u, wall->rivets[k * 2], (float)wall->w), y = relief_apart(v, wall->rivets[k * 2 + 1], (float)wall->h);
			const float far = sqrtf(x * x + y * y);

			if (far < r->collar + 0.7f)
			{
				/* a gap pressed into the plate round it, and the ring, higher on one side: it was never straight */
				const float in = 1.0f - mtl_detail_step(r->collar - 0.45f, r->collar + 0.05f, far);
				const float gap = (1.0f - in) * (1.0f - mtl_detail_step(r->collar, r->collar + 0.7f, far));
				const float turn = (float)k * 2.4f, tip = 0.07f * (x * cosf(turn) + y * sinf(turn)) / r->collar;

				z[i] += in * (0.42f + 2.0f * tip - 0.6f * z[i]) - 0.25f * gap;
			}
		}
	}
}

static void
relief_collars(const rm_relief_t *r, const rm_relief_wall_t *wall, const float *warp, float *z)
{
	relief_collars_t t = { r, wall, warp, z };

	if (r->collar > 0.0f)
	{
		rm_relief_rows(wall->h * DENSITY, RM_RELIEF_RUN, &t, relief_collars_rows);
	}
}

typedef struct
{
	const float *grid[4];
	int w, h;
	float *warp;
} relief_warp_t;

/* worn edges: each place is moved a little, by lumps of a unit and of four */
static void
relief_warp_rows(void *arg, int from, int to)
{
	const relief_warp_t *t = arg;
	float *warp = t->warp;
	const int w = t->w, h = t->h, W = w * DENSITY;
	int i;

	for (i = from * W; i < to * W; i++)
	{
		const float u = ((float)(i % W) + 0.5f) / MTL_DETAIL_DENSITY, v = ((float)(i / W) + 0.5f) / MTL_DETAIL_DENSITY;

		warp[i * 2] = 0.05f * relief_grid(t->grid[0], u, v, w, h, 1) + 0.16f * relief_grid(t->grid[1], u, v, w, h, 4);
		warp[i * 2 + 1] = 0.05f * relief_grid(t->grid[2], u, v, w, h, 1) + 0.16f * relief_grid(t->grid[3], u, v, w, h, 4);
	}
}

float *
rm_relief_heights(const rm_relief_t *r, const rm_relief_wall_t *wall)
{
	const int w = wall->w, h = wall->h, W = w * DENSITY, n = W * h * DENSITY;
	static const int step[4] = { 1, 4, 1, 4 };
	static const unsigned seed[4] = { 3u, 5u, 7u, 11u };
	float *z = calloc((size_t)n, sizeof(*z)), *warp = malloc((size_t)n * 2 * sizeof(*warp));
	relief_warp_t t = { { NULL, NULL, NULL, NULL }, w, h, warp };
	float *grids = relief_grids(w, h, step, seed, 4, t.grid);
	const int moved = warp && grids;
	int i, nx, ny;

	if (moved)
	{
		rm_relief_rows(h * DENSITY, RM_RELIEF_RUN, &t, relief_warp_rows);
	}

	free(grids);

	if (!z || !moved || ((r->painted > 0.0f) && !((r->folds > 0.0f) ? relief_stone(r, wall, warp, z) : relief_painted(r->painted, 1, 9, wall, warp, z))))
	{
		free(z);
		free(warp);
		return NULL;
	}

	for (i = 0; i < r->nshapes; i++)
	{
		const rm_relief_shape_t *s = &r->shapes[i];
		const int row = (s->nx > 1) || (s->ny > 1);

		if (s->kind == RM_RELIEF_NET)
		{
			relief_net(s, w, h, warp, z);
			continue;
		}

		for (ny = 0; ny < s->ny; ny++)
		{
			for (nx = 0; nx < s->nx; nx++)
			{
				/* each of a row of them is a little out of its place, and not as far out as the next */
				const unsigned own = mtl_detail_hash((unsigned)(i * 4096 + ny * 64 + nx));
				const float dx = (s->nx > 1) ? 0.3f * (mtl_detail_rand(own, 0) - 0.5f) : 0.0f;
				const float dy = (s->ny > 1) ? 0.3f * (mtl_detail_rand(own, 1) - 0.5f) : 0.0f;

				relief_put(s, w, h, s->x0 + (float)nx * s->dx + dx, s->y0 + (float)ny * s->dy + dy,
						row ? 0.3f * (mtl_detail_rand(own, 2) - 0.5f) : 0.0f, warp, z);
			}
		}
	}

	relief_collars(r, wall, warp, z);

	for (i = 0; i < n; i++)
	{
		z[i] = (z[i] < -r->deep) ? -r->deep : (z[i] > r->high) ? r->high : z[i];
	}

	free(warp);
	return z;
}

/* the lean of the heights at a texel, to the right and down, in units a unit */
static void
relief_lean(const float *z, int W, int H, int x, int y, float *right, float *down)
{
	*right = (z[y * W + (x + 1) % W] - z[y * W + (x + W - 1) % W]) * 0.5f * MTL_DETAIL_DENSITY;
	*down = (z[((y + 1) % H) * W + x] - z[((y + H - 1) % H) * W + x]) * 0.5f * MTL_DETAIL_DENSITY;
}

/*
 * How much of the light comes to a place past what stands round it, 0 to 1:
 * the foot of a bar and the gap under it have less. z: the mean heights, two a
 * unit. Most lamps are over the player's head, so what stands above counts twice.
 */
static float
relief_open(const float *z, int W, int H, int x, int y)
{
	static const int way[8][2] = { { 0, -1 }, { 1, -1 }, { -1, -1 }, { 1, 0 }, { -1, 0 }, { 1, 1 }, { -1, 1 }, { 0, 1 } };
	static const float part[8] = { 2.0f, 2.0f, 2.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.5f };
	float sum = 0.0f, all = 0.0f;
	int i, k;

	for (i = 0; i < 8; i++)
	{
		const float step = (way[i][0] && way[i][1]) ? 0.7071f : 0.5f;
		float most = 0.0f;

		for (k = 1; k <= 7; k++)
		{
			const float up = z[((y + k * way[i][1] + H) % H) * W + (x + k * way[i][0] + W) % W] - z[y * W + x];
			const float rise = up / ((float)k * step);

			most = (rise > most) ? rise : most;
		}

		sum += part[i] * (1.0f - most / sqrtf(1.0f + most * most));
		all += part[i];
	}

	return sum / all;
}

/* what the rows of rm_relief_plain read and write: each row its own places */
typedef struct
{
	const rm_relief_t *r;
	const rm_relief_wall_t *wall;
	const float *heights;
	float *own, *far, *round, *shade, *want, *have, *open;
} relief_plain_t;

/* the picture's colour, how level the wall is there, and the mean height */
static void
relief_plain_own(void *arg, int from, int to)
{
	const relief_plain_t *t = arg;
	const rm_relief_t *r = t->r;
	const rm_relief_wall_t *wall = t->wall;
	const float *heights = t->heights;
	float *own = t->own, *far = t->far, *round = t->round, *want = t->want;
	const int w = wall->w, h = wall->h, W = w * 2, k = DENSITY / 2;
	int i, x, y, c;

	for (i = from * W; i < to * W; i++)
	{
		const int x0 = (i % W) * k, y0 = (i / W) * k;
		float level = 0.0f, mean = 0.0f, fall = 0.0f, lends;
		int moss = 0;

		wall->color(wall->arg, ((float)(i % W) + 0.5f) * 0.5f, ((float)(i / W) + 0.5f) * 0.5f, &own[i * 4]);

		for (y = 0; y < k; y++)
		{
			for (x = 0; x < k; x++)
			{
				float right, down;

				relief_lean(heights, w * DENSITY, h * DENSITY, x0 + x, y0 + y, &right, &down);
				fall -= down / (float)(k * k);
				level += (right * right + down * down < 0.1f) ? 1.0f : 0.0f;
				mean += heights[(y0 + y) * w * DENSITY + x0 + x];
			}
		}

		round[i] = mean / (float)(k * k);
		level *= 1.0f / (float)(k * k);
		/* a hole's floor is not the wall's colour, and of a shape that the picture itself says all is */
		level = (r->painted > 0.0f) ? 1.0f : level * mtl_clamp01(2.4f + round[i]);

		/* moss is where the wet stays: on the lower half of a bar and in the corners, and there not everywhere */
		if (r->mossy && (mtl_relief_moss(own[i * 4], own[i * 4 + 1], own[i * 4 + 2]) > 0.1f))
		{
			const float wet = 0.5f * relief_noise((float)(i % W) * 0.5f, (float)(i / W) * 0.5f, w, h, 8, 41u) + 0.3f * relief_noise((float)(i % W) * 0.5f, (float)(i / W) * 0.5f, w, h, 2, 43u);

			moss = fall > 0.2f - wet;
			level = 0.0f;
		}
		own[i * 4 + 3] = 0.002f + 0.998f * level * (1.0f - relief_rivet(wall, ((float)(i % W) + 0.5f) * 0.5f, ((float)(i / W) + 0.5f) * 0.5f));

		/* moss that stays keeps its colour and gives none of it to a place beside it */
		lends = own[i * 4 + 3];
		own[i * 4 + 3] = moss ? 1.0f : lends;

		for (c = 0; c < 3; c++)
		{
			far[i * 4 + c] = own[i * 4 + c] * lends;
			want[i * 3 + c] = own[i * 4 + c];
		}

		far[i * 4 + 3] = lends;
	}
}

static void
relief_plain_open(void *arg, int from, int to)
{
	const relief_plain_t *t = arg;
	const int W = t->wall->w * 2, H = t->wall->h * 2;
	int i;

	for (i = from * W; i < to * W; i++)
	{
		t->open[i] = relief_open(t->round, W, H, i % W, i / W);
	}
}

/* the shade of each place, and its colour with what the places beside it lend it */
static void
relief_plain_shade(void *arg, int from, int to)
{
	const relief_plain_t *t = arg;
	const rm_relief_t *r = t->r;
	const float *heights = t->heights, *far = t->far, *round = t->round, *open = t->open;
	float *own = t->own, *shade = t->shade, *have = t->have;
	const int w = t->wall->w, h = t->wall->h, W = w * 2, k = DENSITY / 2;
	int i, x, y, c;

	for (i = from * W; i < to * W; i++)
	{
		const int x0 = (i % W) * k, y0 = (i / W) * k;

		shade[i] = 0.0f;

		for (y = 0; y < k; y++)
		{
			for (x = 0; x < k; x++)
			{
				const float z = heights[(y0 + y) * w * DENSITY + x0 + x];
				mtl_relief_shade_t s;
				float right, down;

				relief_lean(heights, w * DENSITY, h * DENSITY, x0 + x, y0 + y, &right, &down);
				s = mtl_relief_shade((r->whole == MTL_RELIEF_STONE) ? -z * MTL_RELIEF_OPEN : -z, z - round[i], 0.0f, down);
				shade[i] += s.light * ((r->whole == MTL_RELIEF_STONE) ? 1.0f : 1.0f - RM_RELIEF_DIRT * s.pit) / (float)(k * k);
			}
		}

		if (r->painted > 0.0f)
		{
			/* its painted light and dark is a shape now: a part of it goes */
			const float a = own[i * 4] + own[i * 4 + 1] + own[i * 4 + 2], b = (far[i * 4] + far[i * 4 + 1] + far[i * 4 + 2]) / far[i * 4 + 3];
			const float f = sqrtf(sqrtf((b + 0.02f) / (a + 0.02f))), even = (f < 0.75f) ? 0.75f : (f > 1.35f) ? 1.35f : f;

			for (c = 0; c < 3; c++)
			{
				own[i * 4 + c] *= even;
			}
		}

		for (c = 0; c < 3; c++)
		{
			own[i * 4 + c] = own[i * 4 + 3] * own[i * 4 + c] + (1.0f - own[i * 4 + 3]) * far[i * 4 + c] / far[i * 4 + 3];
			own[i * 4 + c] *= 1.0f - RM_RELIEF_SHADOW * (1.0f - open[i]);
			have[i * 3 + c] = own[i * 4 + c] * shade[i];
		}
	}
}

int
rm_relief_plain(const rm_relief_t *r, const rm_relief_wall_t *wall, const float *heights, unsigned char *plain)
{
	const int w = wall->w, h = wall->h, W = w * 2, H = h * 2, n = W * H;
	float *room = malloc(((size_t)n * 17 + (size_t)RELIEF_ROW(W, H)) * sizeof(*room));
	float *own, *far, *round, *shade, *want, *have, *open, *row;
	float game[3] = { 0.0f, 0.0f, 0.0f }, made[3] = { 0.0f, 0.0f, 0.0f };
	relief_plain_t t;
	int i, c;

	if (!room)
	{
		return 0;
	}

	own = room;
	far = room + n * 4;
	round = room + n * 8;
	shade = room + n * 9;
	want = room + n * 10;
	have = room + n * 13;
	open = room + n * 16;
	row = room + n * 17;
	t = (relief_plain_t){ r, wall, heights, own, far, round, shade, want, have, open };

	rm_relief_rows(H, RM_RELIEF_RUN, &t, relief_plain_own);

	/* the sum of the game's picture, place after place */
	for (i = 0; i < n; i++)
	{
		for (c = 0; c < 3; c++)
		{
			game[c] += want[i * 3 + c];
		}
	}

	relief_blur(far, 4, W, H, (wall->nrivets > 0) ? 16 : 7, row);

	rm_relief_rows(H, RM_RELIEF_RUN, &t, relief_plain_open);

	relief_blur(round, 1, W, H, 3, row);

	rm_relief_rows(H, RM_RELIEF_RUN, &t, relief_plain_shade);

	relief_blur(want, 3, W, H, 14, row);
	relief_blur(have, 3, W, H, 14, row);

	for (i = 0; i < n; i++)
	{
		const float a = want[i * 3] + want[i * 3 + 1] + want[i * 3 + 2], b = have[i * 3] + have[i * 3 + 1] + have[i * 3 + 2];
		const float f = (b > 0.001f) ? a / b : 1.0f, more = (f < 0.7f) ? 0.7f : (f > RM_RELIEF_MORE) ? RM_RELIEF_MORE : f;

		for (c = 0; c < 3; c++)
		{
			own[i * 4 + c] *= more;
			made[c] += own[i * 4 + c] * shade[i];
		}
	}

	for (c = 0; c < 3; c++)
	{
		const float f = (made[c] > 0.001f) ? game[c] / made[c] : 1.0f, lift = (f < 0.8f) ? 0.8f : (f > RM_RELIEF_LIFT) ? RM_RELIEF_LIFT : f;

		for (i = 0; i < n; i++)
		{
			plain[i * 4 + c] = (unsigned char)(255.0f * mtl_clamp01(own[i * 4 + c] * lift) + 0.5f);
		}
	}

	free(room);
	return 1;
}

static unsigned char
relief_byte(float v)
{
	return (unsigned char)(128.5f + 127.0f * ((v < -1.0f) ? -1.0f : (v > 1.0f) ? 1.0f : v));
}

typedef struct
{
	const rm_relief_t *r;
	int w, h;
	const float *heights;
	unsigned char *shapes;
} relief_shapes_t;

static void
relief_shapes_rows(void *arg, int from, int to)
{
	const relief_shapes_t *s = arg;
	const rm_relief_t *r = s->r;
	const float *heights = s->heights;
	unsigned char *shapes = s->shapes;
	const int W = s->w * DENSITY, H = s->h * DENSITY;
	int x, y;

	for (y = from; y < to; y++)
	{
		for (x = 0; x < W; x++)
		{
			unsigned char *t = &shapes[(y * W + x) * 4];
			float right, down;

			relief_lean(heights, W, H, x, y, &right, &down);
			t[0] = relief_byte(right / MTL_RELIEF_STEEP);
			t[1] = relief_byte(down / MTL_RELIEF_STEEP);
			t[3] = (unsigned char)(255.0f * mtl_clamp01((heights[y * W + x] + r->deep) / (r->deep + r->high)) + 0.5f);
		}
	}
}

void
rm_relief_shapes(const rm_relief_t *r, int w, int h, const float *heights, unsigned char *shapes)
{
	relief_shapes_t s = { r, w, h, heights, shapes };

	rm_relief_rows(h * DENSITY, RM_RELIEF_RUN, &s, relief_shapes_rows);
}
