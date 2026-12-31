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
 * The arithmetic of ref_metal's shot marks (TASK427) that the shader
 * (rm_marks.metal) and the unit test (tests/unit/test_rm_marks.c) share.
 * Plain C99 and Metal Shading Language alike, as
 * common/mtl_shader_math.h, which it needs first.
 *
 * =======================================================================
 */

#ifndef MTL_MARKS_MATH_H
#define MTL_MARKS_MATH_H

/*
 * What a mark's fragment gives the blend: the picture's texel t, its
 * alpha times the mark's share fade (0 to 1, held to it). The G-buffer's
 * albedo takes it as source alpha over the wall's texel, so the light of
 * the resolve falls on the mark as on the wall.
 */
static inline mtl_rgba_t
mtl_mark_color(mtl_rgba_t t, float fade)
{
	mtl_rgba_t c = t;
	float f = fade;

	if (!(f > 0.0f))
	{
		f = 0.0f;
	}

	if (f > 1.0f)
	{
		f = 1.0f;
	}

	c.a = t.a * f;
	return c;
}

/* one channel of the wall's albedo after that blend: the mark's colour by a, the wall's by the rest */
static inline float
mtl_mark_under(float wall, float mark, float a)
{
	return mark * a + wall * (1.0f - a);
}

/* a relief texel's red or green, 0 to 1, is the depth's slope along s or t: level at 128 of 255, times this */
#define MTL_MARK_RELIEF 7.0f
#define MTL_MARK_LEVEL (128.0f / 255.0f)
/* how far the picture shifts under a slanted view, in s and t (-1 to 1 across the mark), at the deepest place */
#define MTL_MARK_PARALLAX 0.06f
/* the darkest and the brightest a slope makes a mark's colour, times the level one */
#define MTL_MARK_SHADE_MIN 0.35f
#define MTL_MARK_SHADE_MAX 1.5f

/*
 * How bright a place of a mark is, 1 where it is level: sx and sy are
 * the slope of its depth along s and t (deeper along the axis is above
 * 0), lx and ly the way to the light along them (rm_marks.c: a unit
 * vector's two parts, the third is along the wall's normal and is held
 * above 0.3, so a ceiling is shaded as a wall the light grazes). The
 * surface there has the normal (sx, sy, 1): the side of a crater towards
 * the light slopes away from it and is dark, the far side is bright. In
 * the mark's own axes, which rm_marks.c turns with it, so the light
 * stays where it is in the map however the mark is turned. Held to
 * MTL_MARK_SHADE_MIN and MTL_MARK_SHADE_MAX; it multiplies the albedo,
 * so a dark room's mark stays dark.
 */
static inline float
mtl_mark_shade(float sx, float sy, float lx, float ly)
{
	float lz = 1.0f - lx * lx - ly * ly;
	float s;

	lz = (lz > 0.09f) ? MTL_SQRT(lz) : 0.3f;
	s = (sx * lx + sy * ly + lz) / (lz * MTL_SQRT(sx * sx + sy * sy + 1.0f));

	if (!(s > MTL_MARK_SHADE_MIN))
	{
		s = MTL_MARK_SHADE_MIN;
	}

	if (s > MTL_MARK_SHADE_MAX)
	{
		s = MTL_MARK_SHADE_MAX;
	}

	return s;
}

/*
 * How far the picture is read aside for a view along vx, vy, vz (from
 * the place to the eye, in the mark's axes, any length) at a place of
 * depth (0 to 1): along s when axis is 0, along t when it is 1. A place
 * that lies deep is seen farther from the eye's side. Nothing for a
 * view from behind; a grazing view shifts no more than one at 17
 * degrees.
 */
static inline float
mtl_mark_parallax(float vx, float vy, float vz, float depth, int axis)
{
	const float len = MTL_SQRT(vx * vx + vy * vy + vz * vz);
	float z;

	if (!(len > 0.0f) || !(vz > 0.0f))
	{
		return 0.0f;
	}

	z = vz / len;

	if (z < 0.3f)
	{
		z = 0.3f;
	}

	return -(axis ? vy : vx) / len / z * depth * MTL_MARK_PARALLAX;
}

#endif /* MTL_MARKS_MATH_H */
