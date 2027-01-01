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
 * How much of the one light a place of a mark gets, 1 where it is level
 * and 0 or less where it is turned away: sx and sy are
 * the slope of its depth along s and t (deeper along the axis is above
 * 0), lx and ly the way to the light along them (rm_marks.c: a unit
 * vector's two parts, the third is along the wall's normal and is held
 * above 0.3, so a ceiling is shaded as a wall the light grazes). The
 * surface there has the normal (sx, sy, 1): the side of a crater towards
 * the light slopes away from it and is dark, the far side is bright. In
 * the mark's own axes, which rm_marks.c turns with it, so the light
 * stays where it is in the map however the mark is turned.
 */
static inline float
mtl_mark_lit(float sx, float sy, float lx, float ly)
{
	float lz = 1.0f - lx * lx - ly * ly;

	lz = (lz > 0.09f) ? MTL_SQRT(lz) : 0.3f;
	return (sx * lx + sy * ly + lz) / (lz * MTL_SQRT(sx * sx + sy * sy + 1.0f));
}

/* mtl_mark_lit held to its limits: the shade of a blaster's, a railgun's, a rocket's and a grenade's mark */
static inline float
mtl_mark_shade(float sx, float sy, float lx, float ly)
{
	float s = mtl_mark_lit(sx, sy, lx, ly);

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

/* TASK436, a bullet's dent in armour plate: MTL_MARK_AMBIENT of a wall's light comes from all sides, so a dent's
   shadow keeps that share; its lit side gets MTL_MARK_DENT_LIT times the one light at the most, 1.5 times the wall;
   MTL_MARK_BURNT is what the burnt edge takes away */
#define MTL_MARK_AMBIENT 0.5f
#define MTL_MARK_DENT_LIT 2.0f
#define MTL_MARK_BURNT 0.45f

/* what a dent's colour is multiplied by: lit is mtl_mark_lit there, burnt how much of the burnt edge it is (0 to 1),
   dent how much of the dent is left (1: fresh; rm_marks_wear). 0.5 to 1.5 by the form, 0.275 at the least; worn away, 1 */
static inline float
mtl_mark_dent(float lit, float burnt, float dent)
{
	const float l = (lit > 0.0f) ? ((lit < MTL_MARK_DENT_LIT) ? lit : MTL_MARK_DENT_LIT) : 0.0f;

	return (1.0f + (1.0f - MTL_MARK_AMBIENT) * (l - 1.0f) * dent) * (1.0f - MTL_MARK_BURNT * burnt * dent);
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

/* one channel of a dent's bare metal: mark is the picture's grey, wall the wall's channel, mean the mean of its three.
   As bright as mtl_mark_tone makes a grey wall of that mean, and grey but for MTL_MARK_PAINT of the wall's colour */
#define MTL_MARK_PAINT 0.35f

static inline float
mtl_mark_bare(float mark, float wall, float mean, float lighter)
{
	const float g = mtl_mark_tone(mark, mark, mean, lighter);

	return g * (1.0f - MTL_MARK_PAINT) + g * MTL_MARK_PAINT * wall / ((mean > 1.0e-4f) ? mean : 1.0e-4f);
}

/* one channel of the wall under a dent: bare metal by the picture's alpha a, and all of it, paint and metal, shaded
   by the dent's form (mtl_mark_dent). solid is mtl_mark_solid: a hole stays a hole */
static inline float
mtl_mark_dented(float wall, float bare, float a, float form, float solid)
{
	return (wall + (bare - wall) * a * solid) * (1.0f + (form - 1.0f) * solid);
}

/*
 * TASK436, a dent on a wall that shows its material (r_detail, TASK432).
 * Such a wall's albedo holds its rust, its scratches and, in Enhanced, the
 * light of its bumps and its highlights; a dent that takes its bare metal
 * from the pixel (mtl_mark_bare) keeps all of them and is lost among them.
 * So there the bare metal is the wall's own, one colour for the whole dent
 * (rm_detail's tone for the plate), MTL_MARK_FRESH times it for being fresh
 * (the wall's own clean edges have 1.65, its deep scratches 1.9),
 * with the picture's grit: mark is the picture's grey, MTL_MARK_GREY where
 * no layer of it covers, metal one channel of the plate's colour.
 */
#define MTL_MARK_FRESH 1.5f
#define MTL_MARK_GREY (100.0f / 255.0f)

static inline float
mtl_mark_metal(float mark, float metal)
{
	const float c = metal * MTL_MARK_FRESH * mark / MTL_MARK_GREY;

	return (c < 1.0f) ? c : 1.0f;
}

/*
 * Ray traced keeps the tilt of such a wall's bumps and its polish in two
 * alphas, which the trace lights it by (mtl_detail_pack). 1 where a dent
 * makes them level and dull, so that the wall's bumps and its highlight end
 * at the dent: a is how much of the place is the dent's bare metal (the
 * picture's alpha, times mtl_mark_inside and the mark's fade), dent what
 * mtl_mark_dent takes, metal the sum of the plate's three channels, 0 for a
 * wall without detail.
 */
#define MTL_MARK_FLAT (128.0f / 255.0f)   /* the alpha that is level and of the least polish: mtl_detail_pack(0, 0) */

static inline int
mtl_mark_levels(float a, float dent, float metal)
{
	return (dent > 0.0f) && (metal > 0.0f) && (a > 0.5f);
}

/* how much of a dent shows at a place of its tile, fx and fy 0 to 1 across it: nothing in the outer sixteenth, all
   from an eighth on. A dent's fragment writes its whole square, and at its border a coarser level mixes the next tile in */
static inline float
mtl_mark_inside(float fx, float fy)
{
	const float ex = (fx < 0.5f) ? fx : 1.0f - fx, ey = (fy < 0.5f) ? fy : 1.0f - fy;
	const float e = ((ex < ey) ? ex : ey) * 16.0f - 1.0f;

	return (e > 0.0f) ? ((e < 1.0f) ? e : 1.0f) : 0.0f;
}

/* the texels of a mark's picture along a map unit that are kept: a wall's own picture has one. A dent keeps more,
   or its lip, a fifth of a unit wide, is lost (TASK436) */
#define MTL_MARK_DENSITY 1.5f
#define MTL_MARK_DENT_DENSITY 2.5f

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
