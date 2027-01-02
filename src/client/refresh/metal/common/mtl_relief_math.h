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

/* a lean of the shape, units of height for a unit along the wall, is kept in a byte as this part of it: no more than it is kept */
#define MTL_RELIEF_STEEP 3.0f

/* the picture of the shape read this many levels up is the height round a place: 16 of its texels, two units */
#define MTL_RELIEF_ROUND 4.0f

/* the looks into the wall along the eye's line, close up */
#define MTL_RELIEF_STEPS 16

/* how much light a place has by its shape alone */
typedef struct
{
	float light;    /* what its colour is multiplied by */
	float edge;     /* 0 to 1: it stands over what is round it: rubbed */
	float pit;      /* 0 to 1: it lies under that: dirt and rust stay there */
} mtl_relief_shade_t;

/*
 * deep: how far behind the wall's face the place is, in units. over: how
 * much higher it is than what is round it, less where it is lower. down: how
 * fast the height grows downwards there: such a place looks up.
 */
static inline mtl_relief_shade_t
mtl_relief_shade(float deep, float over, float down)
{
	const float d = (deep > 0.0f) ? deep : 0.0f;
	const float up = (down > -1.0f) ? ((down < 1.0f) ? down : 1.0f) : -1.0f;
	mtl_relief_shade_t s;

	s.edge = mtl_clamp01(2.2f * over - 0.15f);
	s.pit = mtl_clamp01(-1.3f * over);
	s.light = (1.0f + 0.16f * up) * (1.0f - 0.6f * s.pit) / (1.0f + 0.45f * d * d);
	return s;
}

/* where the eye's line is at a depth: the way along the wall for each unit of depth, no longer than four. facing: the cosine to the wall's direction */
static inline float
mtl_relief_slant(float facing)
{
	return (facing > 0.25f) ? 1.0f / facing : 4.0f;
}

#endif
