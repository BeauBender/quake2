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
 * So there the bare metal is the wall's own (rm_detail's tone for the
 * plate), MTL_MARK_FRESH times it (1.5 at first: a flat light patch, like
 * cut paper; now the plate's own brightness, and the wall's brushed metal
 * shows through it, mtl_mark_brushed),
 * with the picture's grit: mark is the picture's grey, MTL_MARK_GREY where
 * no layer of it covers, metal one channel of the plate's colour.
 */
#define MTL_MARK_FRESH 1.0f
#define MTL_MARK_GREY (100.0f / 255.0f)

static inline float
mtl_mark_metal(float mark, float metal)
{
	const float c = metal * MTL_MARK_FRESH * mark / MTL_MARK_GREY;

	return (c < 1.0f) ? c : 1.0f;
}

/*
 * TASK436, the look of a dent on such a wall: the plate bends, and its rust
 * and its streaks stay on it. Four things make it, and the plain wall's
 * dent has none of them:
 *  - the light and dark of the bowl's slope, MTL_MARK_BEND times as strong
 *    as on a plain wall (mtl_mark_bend), because this wall's own relief is
 *    eight times a plain wall's;
 *  - the wall's own fine relief in the bowl, its highlights and the shadows
 *    of its bumps, held to MTL_MARK_CALM of what it is (mtl_mark_calm);
 *  - bare plate only where the bullet touched, the deepest third of the bowl
 *    or less, with a broken edge (mtl_mark_scraped), and on a graze a narrow
 *    scratch with a thin dark edge (mtl_mark_scratch);
 *  - the place never darker than MTL_MARK_PLATE_DARK times the plate nor
 *    lighter than MTL_MARK_PLATE_LIGHT times it, unless the wall was
 *    (mtl_mark_held), however many dents lie on one another.
 */
#define MTL_MARK_BEND 2.2f
#define MTL_MARK_BEND_MIN 0.3f
#define MTL_MARK_BEND_MAX 2.0f
#define MTL_MARK_BEND_GRAZE 0.35f    /* a graze bends the plate this much of a dent */
#define MTL_MARK_BEND_TRACED 0.5f    /* and where the trace lights the bowl by its tilt, this much is painted */

/* what a place of the bowl is multiplied by: lit is mtl_mark_lit there, dent what is left of the dent, gain
   MTL_MARK_BEND or a share of it. 1 where the place is level or the dent worn away */
static inline float
mtl_mark_bend(float lit, float dent, float gain)
{
	const float l = (lit > 0.0f) ? ((lit < MTL_MARK_DENT_LIT) ? lit : MTL_MARK_DENT_LIT) : 0.0f;
	const float f = 1.0f + (l - 1.0f) * gain * dent * (1.0f - MTL_MARK_AMBIENT);

	return (f > MTL_MARK_BEND_MIN) ? ((f < MTL_MARK_BEND_MAX) ? f : MTL_MARK_BEND_MAX) : MTL_MARK_BEND_MIN;
}

#define MTL_MARK_CALM (1.0f / 3.0f)
#define MTL_MARK_BAND 1.3f   /* as far from the plate's brightness, times or divided, nothing is calmed */

/* how much a place of the wall is rust, 0 to 1, by how much redder than the plate it is: the wall's red and blue
   and the sum of its three channels, then the plate's */
static inline float
mtl_mark_rusty(float wr, float wb, float ws, float pr, float pb, float ps)
{
	const float w = (wr - wb) / ((ws > 3.0e-4f) ? ws : 3.0e-4f), p = (pr - pb) / ((ps > 3.0e-4f) ? ps : 3.0e-4f);
	const float x = (w - p - 0.06f) * 8.0f;

	return (x > 0.0f) ? ((x < 1.0f) ? x : 1.0f) : 0.0f;
}

/*
 * What the wall's colour in a bowl is multiplied by: lum is its brightness
 * there and ref the plate's (both as sums of three channels), rusty
 * mtl_mark_rusty, in how much of the place is the bowl. Within
 * MTL_MARK_BAND of the plate's brightness it stays; what is lighter, a
 * highlight or a clean scratch, and what is darker, a bump's shadow, keeps
 * MTL_MARK_CALM of the rest. Rust is dark by its colour and a hole by
 * having no metal: neither is made lighter.
 */
static inline float
mtl_mark_calm(float lum, float ref, float rusty, float in)
{
	const float r = (ref > 3.0e-4f) ? ref : 3.0e-4f, x = ((lum > 3.0e-4f) ? lum : 3.0e-4f) / r;
	const float lo = 1.0f / MTL_MARK_BAND;
	float y = x;

	if (x > MTL_MARK_BAND)
	{
		y = x - (x - MTL_MARK_BAND) * (1.0f - MTL_MARK_CALM);
	}
	else if (x < lo)
	{
		const float h = (x - 0.12f) * 5.0f, metal = (h > 0.0f) ? ((h < 1.0f) ? h : 1.0f) : 0.0f;

		y = x + (lo - x) * metal * (1.0f - rusty) * (1.0f - MTL_MARK_CALM);
	}

	return 1.0f + (y / x - 1.0f) * in;
}

/* 0 to 1 at a point of the plane's grid, and between the points: what breaks an edge */
static inline float
mtl_mark_hash(float x, float y)
{
	const float h = MTL_SIN(x * 127.1f + y * 311.7f) * 43758.5453f;

	return h - MTL_FLOOR(h);
}

static inline float
mtl_mark_grain(float x, float y)
{
	const float ix = MTL_FLOOR(x), iy = MTL_FLOOR(y), fx = x - ix, fy = y - iy;
	const float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
	const float a = mtl_mark_hash(ix, iy), b = mtl_mark_hash(ix + 1.0f, iy);
	const float c = mtl_mark_hash(ix, iy + 1.0f), d = mtl_mark_hash(ix + 1.0f, iy + 1.0f);

	return a + (b - a) * sx + (c - a + (a - b - c + d) * sx) * sy;
}

/* the share of a bowl's depth from which the plate is scraped bare, how far the grain moves that, and the depth of
   the picture's bowls (rm_marks.c's mark_dent: 0.34 a bullet's, 0.3 a pellet's) */
#define MTL_MARK_CORE 0.78f
#define MTL_MARK_RAGGED 0.4f
#define MTL_MARK_DEEP 0.32f

/* the grain that breaks the scraped middle's edge, 0 to 1, at u, v of the tile (-1 to 1) for a mark of the number seed */
static inline float
mtl_mark_ragged(float u, float v, float seed)
{
	return mtl_mark_grain(u * 7.0f + seed, v * 7.0f - seed) * 0.65f + mtl_mark_grain(u * 17.0f - seed, v * 17.0f + seed) * 0.35f;
}

/* above 0 where the bullet scraped the plate bare: depth is the picture's (0 to 1), n the grain there (0 to 1).
   The depth falls from the middle by the square of the way to the rim, so at the grain's mean it is the bowl's
   inner quarter by area, and a third at the most */
static inline float
mtl_mark_scraped(float depth, float n)
{
	return depth * (1.0f / MTL_MARK_DEEP) - MTL_MARK_CORE + (n - 0.5f) * MTL_MARK_RAGGED;
}

/* how far x, y is from the stroke along the unit dx, dy, which begins from and ends to away from 0, 0 */
static inline float
mtl_mark_stroke(float x, float y, float dx, float dy, float from, float to)
{
	const float along = x * dx + y * dy, t = (along > from) ? ((along < to) ? along : to) : from;
	const float ex = x - t * dx, ey = y - t * dy;

	return MTL_SQRT(ex * ex + ey * ey);
}

#define MTL_MARK_HAIR 0.009f    /* half the width of a scratch beside a dent, of the tile's half */
#define MTL_MARK_EDGE 0.4f      /* what the dark edge of a graze's scratch takes away */
#define MTL_MARK_EDGE_WIDE 0.024f

/* a graze (rm_marks.c's picture: the shot flew along +u, from -0.7 to 0.3): how far u, v (-1 to 1 over the tile)
   is outside its scratch, below 0 inside. Thin where the bullet touched down, three times as wide where it left */
static inline float
mtl_mark_scratch(float u, float v, float n)
{
	const float r = u + 0.7f, run = (r > 0.0f) ? ((r < 1.0f) ? r : 1.0f) : 0.0f;
	const float along = (u < -0.7f) ? -0.7f - u : ((u > 0.34f) ? u - 0.34f : 0.0f);

	return MTL_SQRT(v * v + along * along) - (0.018f + 0.035f * run + (n - 0.5f) * 0.016f);
}

/* the narrow highlight of scraped metal: 1 where the light meets the bowl's slope at one angle, 0 a little beside */
#define MTL_MARK_GLINT 1.1f

static inline float
mtl_mark_glint(float lit)
{
	const float x = 1.0f - ((lit > 1.2f) ? lit - 1.2f : 1.2f - lit) * (1.0f / 0.09f);

	return (x > 0.0f) ? x : 0.0f;
}

/*
 * The scraped middle is the wall's own brushed metal without its rust and
 * its dark film: y is the wall's brightness there, times the plate's (after
 * mtl_mark_calm), rusty mtl_mark_rusty. What is lighter than the plate, a
 * scratch or the light on the brushing, shows as it is; what is darker, the
 * film, by MTL_MARK_FILM of it; and rust not at all. Times the plate.
 */
#define MTL_MARK_FILM 0.5f

static inline float
mtl_mark_brushed(float y, float rusty)
{
	const float m = (y < 1.0f) ? 1.0f - (1.0f - y) * MTL_MARK_FILM : y;

	return m + (1.0f - m) * rusty;
}

/*
 * How much of a place is scraped bare, 0 to 1, across an edge that breaks
 * up instead of being cut: d is how far inside the edge the place is (below
 * 0 outside) and band one texel of the wall's detail, in one measure; n a
 * grain of that texel's size there (0 to 1). All of it from
 * (1 + MTL_MARK_BREAK) / 2 bands inside, none as far outside: 2.6 texels
 * in which the grain decides.
 */
#define MTL_MARK_BREAK 1.6f

static inline float
mtl_mark_broken(float d, float band, float n)
{
	const float x = 0.5f + d / ((band > 1.0e-6f) ? band : 1.0e-6f) + (n - 0.5f) * MTL_MARK_BREAK;

	return (x > 0.0f) ? ((x < 1.0f) ? x : 1.0f) : 0.0f;
}

#define MTL_MARK_PLATE_DARK 0.2f
#define MTL_MARK_PLATE_LIGHT 2.1f

/* what holds a dented place between the darkest and the lightest: lum is its brightness, was the wall's before the
   dent, ref the plate's, all as sums of three channels. A place that was darker or lighter than the bounds keeps its own */
static inline float
mtl_mark_held(float lum, float was, float ref)
{
	const float d = ref * MTL_MARK_PLATE_DARK, l = ref * MTL_MARK_PLATE_LIGHT;
	const float lo = (was < d) ? was : d, hi = (was > l) ? was : l;
	const float to = (lum > lo) ? ((lum < hi) ? lum : hi) : lo;

	return to / ((lum > 3.0e-5f) ? lum : 3.0e-5f);
}

/*
 * A place of a dent on a wall with detail: wall is the wall's albedo
 * there, plate the wall's bare metal, grey the picture's grey; calm is how
 * much of the place is the bowl, core how much of it is scraped bare, edge
 * how much the dark edge of a graze's scratch, bend mtl_mark_bend, glint
 * the highlight of the bare metal, most the most the wall's brushing makes
 * the scraped metal lighter than the plate, times (MTL_MARK_BRUSH; 1 where
 * the trace lights it, whose lamp would make a white patch of more).
 */
#define MTL_MARK_BRUSH 4.0f
#define MTL_MARK_BRUSH_TRACED 1.0f

static inline mtl_rgba_t
mtl_mark_plated(mtl_rgba_t wall, mtl_rgba_t plate, float grey, float calm, float core, float edge, float bend, float glint, float most)
{
	mtl_rgba_t c;
	const float ws = wall.r + wall.g + wall.b, ps = plate.r + plate.g + plate.b;
	const float rusty = mtl_mark_rusty(wall.r, wall.b, ws, plate.r, plate.b, ps);
	const float k = mtl_mark_calm(ws, ps, rusty, calm);
	/* the scraped metal: the wall's own brushing in the plate's colour, with its highlight */
	const float own = mtl_mark_brushed(ws * k / ((ps > 3.0e-4f) ? ps : 3.0e-4f), rusty);
	const float shine = ((own < most) ? own : most) * (1.0f + glint * MTL_MARK_GLINT);
	const float shade = bend * (1.0f - edge * MTL_MARK_EDGE);
	float h;

	c.r = (wall.r * k + (mtl_mark_metal(grey, plate.r) * shine - wall.r * k) * core) * shade;
	c.g = (wall.g * k + (mtl_mark_metal(grey, plate.g) * shine - wall.g * k) * core) * shade;
	c.b = (wall.b * k + (mtl_mark_metal(grey, plate.b) * shine - wall.b * k) * core) * shade;
	h = mtl_mark_held(c.r + c.g + c.b, ws, ps);
	c.r = (c.r * h < 1.0f) ? c.r * h : 1.0f;
	c.g = (c.g * h < 1.0f) ? c.g * h : 1.0f;
	c.b = (c.b * h < 1.0f) ? c.b * h : 1.0f;
	c.a = 1.0f;
	return c;
}

/*
 * The wall with detail under its dent d (mtl_mark_plated): inside is
 * mtl_mark_inside. A hole of the wall's picture stays a hole there too
 * (mtl_mark_solid), as under a dent on a plain wall: the gap between two
 * slats of a grate (TASK429) has no plate that a bullet could scrape.
 */
static inline mtl_rgba_t
mtl_mark_laid(mtl_rgba_t wall, mtl_rgba_t d, float inside)
{
	const float a = inside * mtl_mark_solid(wall.r, wall.g, wall.b);
	mtl_rgba_t c;

	c.r = wall.r + (d.r - wall.r) * a;
	c.g = wall.g + (d.g - wall.g) * a;
	c.b = wall.b + (d.b - wall.b) * a;
	c.a = 1.0f;
	return c;
}

/*
 * Ray traced keeps the tilt of such a wall's bumps and its polish in two
 * alphas, which the trace lights it by (mtl_detail_pack), along two axes of
 * the world (mtl_detail_axis). The bowl's own tilt along the first or the
 * second of them: sx and sy are the slope of its depth along the picture's
 * axes, c and s the first axis along the picture's right and up
 * (rm_marks_emit; up is the normal cross right, so the second axis is
 * -s, c there).
 */
#define MTL_MARK_TILT 2.0f
#define MTL_MARK_TRACED 1.125f   /* the picture's grey for the scraped middle where the trace lights it: 1.125 times the plate; more, and its lamp makes a white patch */

static inline float
mtl_mark_tilt(float sx, float sy, float c, float s, int second)
{
	return (second ? sy * c - sx * s : sx * c + sy * s) * MTL_MARK_TILT;
}

/* the tilt that a dent leaves: own is the wall's there, bowl the dent's, calm how much of the place is the bowl
   (the wall's own bumps keep MTL_MARK_CALM of their tilt in it), w how much of the place the mark covers */
static inline float
mtl_mark_tilted(float own, float bowl, float calm, float w)
{
	return own + (bowl - own * calm * (1.0f - MTL_MARK_CALM)) * w;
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

/*
 * TASK449: a mark on a screen's glass (MTL_GB_MAT_GLASS, r_screens 1 in
 * Ray traced). The pixel there is the display's own light, which no light
 * of the room is multiplied into, so bare metal or a burn's glow would
 * shine by itself. The glass cracks instead, and the display goes out
 * behind it: a star of MTL_MARK_CRACKS cracks from the middle of the tile,
 * each at its own angle and of its own length up to reach (of the tile's
 * half; a bullet's are short and fine, a blast's run to the tile's edge),
 * and between them near the middle the dead spot, a star with a point
 * along each crack, which is no dot.
 */
#define MTL_MARK_CRACKS 7
#define MTL_MARK_CRACK_REACH 0.9f    /* a bullet's, of the tile's half */
#define MTL_MARK_CRACK_WIDE 0.007f   /* half a crack's width, of the tile's half */
#define MTL_MARK_STAR 0.36f          /* how far the dead spot's points reach along the cracks, of the tile's half */
#define MTL_MARK_STAR_CORE 0.08f     /* and half a point's width at the middle */
#define MTL_MARK_CRACK_PALE 6.5f     /* a crack's broken edge: so many times the glass that nothing lights */
#define MTL_MARK_GLASS_SOOT 0.6f     /* what a blast's soot takes of the display's light at the most */

/* how far x, y (-1 to 1 over the tile) is from the nearest crack of the mark with the number seed */
static inline float
mtl_mark_crack(float x, float y, float seed, float reach)
{
	float d = 4.0f;
	int i;

	for (i = 0; i < MTL_MARK_CRACKS; i++)
	{
		const float a = 6.2832f * ((float)i + 0.7f * mtl_mark_hash(seed, 10.0f + (float)i)) / (float)MTL_MARK_CRACKS;
		const float to = reach * (0.45f + 0.55f * mtl_mark_hash(seed, 20.0f + (float)i));
		const float s = mtl_mark_stroke(x, y, MTL_SIN(a + 1.5708f), MTL_SIN(a), 0.0f, to);

		d = (s < d) ? s : d;
	}

	return d;
}

/* above 0 in the dead spot: d is mtl_mark_crack there, r the way from the middle; size 1 a bullet's */
static inline float
mtl_mark_star(float d, float r, float size)
{
	return MTL_MARK_STAR_CORE * size * (1.0f - r / (MTL_MARK_STAR * size)) - d;
}

/*
 * The glass's pixel under such a mark: wall is the pixel, glass the glass
 * that nothing lights (mtl_gb_screen's), dead how much of the place is the
 * dead spot, crack how much a crack, soot a blast's burn there. The
 * display only loses light: it is out in the dead spot and dimmed under
 * soot. A crack is its broken edge, MTL_MARK_CRACK_PALE times the unlit
 * glass: darker than any lit part of a display, and just seen on black
 * glass, where a darker place could not be.
 */
static inline mtl_rgba_t
mtl_mark_glass(mtl_rgba_t wall, mtl_rgba_t glass, float dead, float crack, float soot)
{
	const float keep = (1.0f - dead) * (1.0f - MTL_MARK_GLASS_SOOT * soot);
	const float r = glass.r + (wall.r - glass.r) * keep, g = glass.g + (wall.g - glass.g) * keep, b = glass.b + (wall.b - glass.b) * keep;
	mtl_rgba_t c;

	c.r = (r < wall.r) ? r : wall.r;
	c.g = (g < wall.g) ? g : wall.g;
	c.b = (b < wall.b) ? b : wall.b;
	c.r += (glass.r * MTL_MARK_CRACK_PALE - c.r) * crack;
	c.g += (glass.g * MTL_MARK_CRACK_PALE - c.g) * crack;
	c.b += (glass.b * MTL_MARK_CRACK_PALE - c.b) * crack;
	c.a = 1.0f;
	return c;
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
