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

/* the wall's brightest channel up to which it is a hole, and from which it is solid */
#define MTL_MARK_HOLE 0.04f
#define MTL_MARK_SOLID 0.11f

/*
 * How much of a mark a place of the wall takes, 0 to 1: r, g, b is the
 * wall's albedo there. A slot or a grille that the wall's picture paints
 * nearly black has no metal to tear, so it takes none, and the hole
 * stays a hole between the torn places beside it.
 */
static inline float
mtl_mark_solid(float r, float g, float b)
{
	const float m = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
	const float x = (m - MTL_MARK_HOLE) / (MTL_MARK_SOLID - MTL_MARK_HOLE);

	if (!(x > 0.0f))
	{
		return 0.0f;
	}

	return (x < 1.0f) ? x * x * (3.0f - 2.0f * x) : 1.0f;
}

/* how much of a mark's colour is the wall's own, and the brightness of a mark at which that part is the wall unchanged */
#define MTL_MARK_WALL 0.6f
#define MTL_MARK_EVEN 0.3f
/* this much more, at the most, for a wall that is nearly black */
#define MTL_MARK_LEAST 0.005f

/*
 * One channel of a mark over the wall's: mark is the picture's, bright
 * the picture's brightness (its three channels' mean), wall the wall's
 * albedo. Most of it is the wall, lighter where the mark is bright and
 * darker where it is dark, so its colour and its coarse grain go on
 * through the mark. Bare metal in good light is held to lighter times
 * the wall (rm_mark_lighter: 1.35 for a mark on the bare wall, 1 for one
 * over another, which makes nothing lighter), or a dark wall would
 * show white spots, and to 1.
 */
static inline float
mtl_mark_tone(float mark, float bright, float wall, float lighter)
{
	const float most = wall * lighter + MTL_MARK_LEAST * 2.0f * (lighter - 1.0f);
	float c = mark * (1.0f - MTL_MARK_WALL) + wall * (bright / MTL_MARK_EVEN) * MTL_MARK_WALL;

	c = (c < most) ? c : most;
	return (c < 1.0f) ? c : 1.0f;
}

/* the texels of a mark's picture along a map unit that are kept: a wall's own picture has one */
#define MTL_MARK_DENSITY 1.5f

/*
 * How many of the picture's texels are read as one where it has density
 * of them along a map unit, 1 at the least: so many that no more than
 * MTL_MARK_DENSITY are left, so that a small mark is about as soft as
 * the wall it is on. A large mark's texels are as coarse already.
 */
static inline float
mtl_mark_soft(float density)
{
	return (density > MTL_MARK_DENSITY) ? density / MTL_MARK_DENSITY : 1.0f;
}

#endif /* MTL_MARKS_MATH_H */
