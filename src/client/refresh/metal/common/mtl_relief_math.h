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
 * The worked shape of a wall (TASK429, second part): the arithmetic that the
 * picture made of it (rm_relief.c) and the shader that shows it (rm_gbuf.metal)
 * share. C and Metal alike; after common/mtl_shader_math.h and
 * common/mtl_detail_math.h, which it needs first.
 *
 * =======================================================================
 */

#ifndef MTL_RELIEF_MATH_H
#define MTL_RELIEF_MATH_H

/* rm_detail_t's on for a wall with a worked shape; 1 is a plate with rivets, MTL_GB_SCREEN a screen */
#define MTL_RELIEF_ON 3

/* rm_detail_t's worn[4] for a wall that runs on without a seam is 1, and for one of stone this: no steel shows on its edges and nothing of it shines */
#define MTL_RELIEF_STONE 2
#define MTL_RELIEF_OPEN 0.3f   /* and a fold in it is no hole: it is as dark as one that is this part of it deep */

/* a lean of the shape, units of height for a unit along the wall, is kept in a byte as this part of it: no more than it is kept */
#define MTL_RELIEF_STEEP 3.0f

/* the picture of the shape read this many levels up is the height round a place: 16 of its texels, two units */
#define MTL_RELIEF_ROUND 4.0f
#define MTL_RELIEF_EDGE 2.5f    /* and close round it, two thirds of a unit, which tells an edge from the middle of a bar */

/* the looks into the wall along the eye's line, close up */
#define MTL_RELIEF_STEPS 24
#define MTL_RELIEF_HALVES 5   /* and then between the last two of them */

/* how much light a place has by its shape alone */
typedef struct
{
	float light;    /* what its colour is multiplied by */
	float edge;     /* 0 to 1: it stands over what is round it: rubbed */
	float pit;      /* 0 to 1: it lies under that: dirt and rust stay there */
} mtl_relief_shade_t;

/*
 * deep: how far behind the wall's face the place is, in units. over: how
 * much higher it is than what is round it, less where it is lower, and edge
 * the same close round it. down: how fast the height grows downwards there:
 * such a place looks up.
 */
static inline mtl_relief_shade_t
mtl_relief_shade(float deep, float over, float edge, float down)
{
	const float d = (deep > 0.0f) ? deep : 0.0f;
	const float up = (down > -1.0f) ? ((down < 1.0f) ? down : 1.0f) : -1.0f;
	mtl_relief_shade_t s;

	s.edge = mtl_clamp01(3.5f * edge - 0.2f);
	s.pit = mtl_clamp01(-1.3f * over);
	/* what is as deep as a hole is as dark as one */
	s.light = (1.0f + 0.16f * up) * (1.0f - 0.6f * s.pit) * (1.0f - mtl_detail_step(1.6f, 3.4f, d)) / (1.0f + 0.7f * d * d);
	return s;
}

/* how much of a place is moss, by its colour: as green as it is red, or greener, and with little blue, which grey steel has as well. 0 to 1 */
static inline float
mtl_relief_moss(float r, float g, float b)
{
	const float all = (r > 0.004f) ? r : 0.004f;

	return mtl_detail_step(0.86f, 0.98f, g / all) * mtl_detail_step(0.2f, 0.45f, 1.0f - b / all);
}

/* where the eye's line is at a depth: the way along the wall for each unit of depth, no longer than four. facing: the cosine to the wall's direction */
static inline float
mtl_relief_slant(float facing)
{
	return (facing > 0.25f) ? 1.0f / facing : 4.0f;
}

#endif
