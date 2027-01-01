/*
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 * =======================================================================
 *
 * The arithmetic of ref_metal's bloom (TASK425, docs/runbook/TASK425.md)
 * that the fragment shaders (rm_fragment_bloom_first, _down, _up, _mix and
 * _mix_fetch in rm_shaders.metal), the backend (rmb_bloom_pass in
 * rmb_encode.m) and the host test (tests/metal/rm_bloom_test.c) share.
 *
 * What gives light in the view spreads into a soft halo: the light
 * surfaces of the map, the sky, the sprites, beams and particles of the
 * effects and the models that burn (mtl_glow_*). Only they are read: they
 * are drawn once more by themselves, on black, against the depth of what is
 * opaque in the view (R_DrawGlow in rm_effects.c), so a wall, a hand or a
 * crate adds nothing however brightly it is lit, and what hides a source
 * from the player hides it here. What is translucent and gives no light
 * (smoke, glass, water, the screen's blend) is drawn over them in the view's
 * order, black and with its own alpha: a source behind it is left in the
 * measure that it is still seen. The targets hold sRGB-encoded values (mtl_hdr_math.h), so every
 * sum is made in linear light:
 * - the share of a source's pixel that spreads is nothing for its dark
 *   parts (a lamp's frame, the smoke of an explosion) and all of a bright
 *   one (mtl_bloom_keep), taken of each pixel by itself and then averaged,
 *   never of an average of pixels: a small thing keeps its light wherever it
 *   stands among the blocks that are averaged, so its halo does not come
 *   and go as it moves;
 * - the shares are averaged into a pyramid of small pictures, the first a
 *   quarter of the view's width and height and each next one half of the
 *   one before (mtl_bloom_levels, mtl_bloom_side). The first is smoothed
 *   once over its own neighbours, into a second picture of its size, so
 *   that the shape of a narrow halo does not follow the 4 x 4 blocks either;
 * - the pictures are added back up, the smallest first, each with its
 *   weight (mtl_bloom_weight, mtl_bloom_step): a tight glow round the source
 *   and a wide faint one;
 * - the sum is limited, so that a large lamp close by does not drown what is
 *   beside it, and is given to the room a pixel has below white
 *   (mtl_bloom_part): the source itself, which is bright already, keeps its
 *   look, and the dark round it takes its colour. A pixel that gets no light
 *   keeps its very value, so a view with no source in it is byte for byte
 *   the view without the pass.
 * No history of an earlier frame is read: nothing can trail.
 * Plain C99 and Metal Shading Language alike.
 *
 * =======================================================================
 */

#ifndef MTL_BLOOM_MATH_H
#define MTL_BLOOM_MATH_H

#include "mtl_hdr_math.h"

/*
 * The share of a source's pixel that spreads, by its largest linear
 * component: none up to the foot (the byte 89 of 255), all of it from the
 * full value (the byte 188) on.
 */
#define MTL_BLOOM_FOOT 0.10f
#define MTL_BLOOM_FULL 0.50f
/* a pixel with no encoded component above this is under the foot for certain: the shader leaves it out without decoding it */
#define MTL_BLOOM_DIM 0.34f
/* a pixel counts as no more than this (the largest r_hdr_peak): one pixel that is not a number or huge floods nothing */
#define MTL_BLOOM_CAP 16.0f
/* what r_bloom 1 multiplies the halo with, and the largest r_bloom that counts */
#define MTL_BLOOM_STRENGTH 6.0f
#define MTL_BLOOM_STRENGTH_MAX 4.0f
/* what the halo's largest component comes near to and never reaches, in linear light: the limit of the sum */
#define MTL_BLOOM_TOP 0.6f
/* the first picture's share of the view (a quarter), the most pictures, and the shortest side a picture may have */
#define MTL_BLOOM_FIRST 4
#define MTL_BLOOM_LEVELS 7
#define MTL_BLOOM_MIN_SIDE 8
/* the bytes of a pixel of the pictures (RG11B10Float) */
#define MTL_BLOOM_PIXEL_BYTES 4

/* a linear value as the bloom counts it: not a number and below 0 are 0, above the cap the cap */
static inline float
mtl_bloom_cap(float l)
{
	return (l > 0.0f) ? ((l < MTL_BLOOM_CAP) ? l : MTL_BLOOM_CAP) : 0.0f;
}

/* the share of a source's pixel that spreads, m its largest linear component: 0 up to the foot, 1 from the full value, smooth between */
static inline float
mtl_bloom_keep(float m)
{
	float t;

	if (!(m > MTL_BLOOM_FOOT))
	{
		return 0.0f;
	}

	t = (m < MTL_BLOOM_FULL) ? ((m - MTL_BLOOM_FOOT) / (MTL_BLOOM_FULL - MTL_BLOOM_FOOT)) : 1.0f;
	return t * t * (3.0f - 2.0f * t);
}

/*
 * The green of a source's light r, g, b (linear) as it spreads. A yellow fades to olive over a dark wall, which the eye
 * takes for green, so a saturated yellow or orange spreads as the orange of a fire: its green falls to
 * MTL_BLOOM_WARM of itself. White, grey, blue, cyan, red and green are as they were, and so is what has more green
 * than red by a quarter; between them the share is smooth.
 */
#define MTL_BLOOM_WARM 0.35f

static inline float
mtl_bloom_warm(float r, float g, float b)
{
	const float low = (r < g) ? r : g;
	float pure, warm;

	if (!(low > 0.0f) || !(b < low))
	{
		return g;
	}

	pure = (b > 0.0f) ? (1.0f - b / low) : 1.0f;                     /* 1 for a colour with no blue, 0 for a grey */
	warm = (g > r) ? (1.0f - 4.0f * (g / r - 1.0f)) : 1.0f;     /* 1 down from as much red as green, 0 for a green */
	warm = (warm > 0.0f) ? warm : 0.0f;
	return g * (1.0f - (1.0f - MTL_BLOOM_WARM) * pure * pure * warm);
}

/* the number of pictures for a view of w x h pixels: as many as have MTL_BLOOM_MIN_SIDE pixels on their shorter side, 0 to MTL_BLOOM_LEVELS */
static inline int
mtl_bloom_levels(int w, int h)
{
	const int side = (w < h) ? w : h;
	int n = 0;

	while ((n < MTL_BLOOM_LEVELS) && (side / (MTL_BLOOM_FIRST << n) >= MTL_BLOOM_MIN_SIDE))
	{
		n++;
	}

	return n;
}

/* the width (or height) of picture level for a view side pixels wide (or high): side / (4 << level), rounded up */
static inline int
mtl_bloom_side(int side, int level)
{
	const int d = MTL_BLOOM_FIRST << level;

	return (side > 0) ? ((side + d - 1) / d) : 0;
}

/* the memory of the pictures of a view of w x h pixels, in bytes: the pyramid, and the first picture once more, before it is smoothed */
static inline unsigned
mtl_bloom_bytes(int w, int h)
{
	const int n = mtl_bloom_levels(w, h);
	unsigned b = n ? ((unsigned)mtl_bloom_side(w, 0) * (unsigned)mtl_bloom_side(h, 0) * MTL_BLOOM_PIXEL_BYTES) : 0;
	int l;

	for (l = 0; l < n; l++)
	{
		b += (unsigned)mtl_bloom_side(w, l) * (unsigned)mtl_bloom_side(h, l) * MTL_BLOOM_PIXEL_BYTES;
	}

	return b;
}

/*
 * The weight of picture level among levels of them, together 1. They are
 * counted from the smallest, whose pixels are an 8th to a 16th of the
 * view's height whatever the size of the view, so the halo has one look at
 * every size: the wide part is the three smallest pictures, the tight one
 * those above them. The first counts least: its pixels are the ones a halo
 * is seen to jump by as a small thing moves.
 */
static inline float
mtl_bloom_weight(int level, int levels)
{
	float sum = 0.0f, w = 0.0f;
	int l;

	for (l = 0; l < levels; l++)
	{
		const int k = levels - 1 - l;
		const float v = (l == 0) ? 0.3f : ((k == 0) ? 1.2f : ((k == 1) ? 1.6f : ((k == 2) ? 1.2f : 0.6f)));

		sum += v;
		w = (l == level) ? v : w;
	}

	return (sum > 0.0f) ? (w / sum) : 0.0f;
}

/* what the pass up into picture level multiplies the picture below it with: the ratio of their weights */
static inline float
mtl_bloom_step(int level, int levels)
{
	const float a = mtl_bloom_weight(level, levels);

	return (a > 0.0f) ? (mtl_bloom_weight(level + 1, levels) / a) : 0.0f;
}

/* the strength r_bloom's value stands for: 0 (off) for 0, less and not a number; the value, up to the limit, times the look's */
static inline float
mtl_bloom_strength(float cvar)
{
	return (cvar > 0.0f) ? (((cvar < MTL_BLOOM_STRENGTH_MAX) ? cvar : MTL_BLOOM_STRENGTH_MAX) * MTL_BLOOM_STRENGTH) : 0.0f;
}

/*
 * The part of the halo that a pixel takes: m the largest linear component
 * of the halo there, l that of the pixel. The halo is limited to
 * MTL_BLOOM_TOP, all three components alike, so it keeps its colour, and
 * fills no more than the room the pixel has below white.
 */
static inline float
mtl_bloom_part(float m, float l)
{
	const float room = (l > 0.0f) ? ((l < 1.0f) ? (1.0f - l) : 0.0f) : 1.0f;

	return (m > 0.0f) ? (room * MTL_BLOOM_TOP / (MTL_BLOOM_TOP + mtl_bloom_cap(m))) : 0.0f;
}

/*
 * One encoded channel c of the frame with the linear light b of the halo
 * added: c itself, exactly, when there is none (0, less, not a number);
 * otherwise the encoding of the sum, which the 8-bit target clamps at
 * white and the float16 target's tone map rolls off after it. Never
 * below c: a decode and encode of a value with next to no light added
 * can come out a hair under it, which the float16 target would read back
 * as one byte less.
 */
static inline float
mtl_bloom_mix(float c, float b)
{
	float r;

	if (!(b > 0.0f))
	{
		return c;
	}

	r = mtl_hdr_encode(mtl_hdr_safe(mtl_hdr_safe(mtl_hdr_linear(c)) + mtl_hdr_safe(b)));

	return (c > r) ? c : r;
}

/*
 * Whether a look has the bloom: Enhanced and Ray traced have it, Retro
 * never, and Stock when a ray-traced layer is wanted, which is how the
 * graphics presets write Enhanced (r_presentation 0 with the layers'
 * switches on, src/client/menu/vidrules.c). Stock with no such layer has
 * none, so its picture stays what it was.
 */
static inline int
mtl_bloom_look(int enhanced, int raytraced, int retro, int layer_wanted)
{
	return !retro && (enhanced || raytraced || layer_wanted);
}

/* whether a view gets it: r_bloom on (it is off by default, and no look or preset sets it), a look that has it, a view of the world (not the menu's player model) and no development view */
static inline int
mtl_bloom_runs(float cvar, int look, int noworld, int show)
{
	return (mtl_bloom_strength(cvar) > 0.0f) && look && !noworld && !show;
}

#ifndef __METAL_VERSION__

/*
 * What gives light, for R_DrawGlow. flags are the renderer's copies of the
 * game's: a surface's SURF_*, an entity's RF_*.
 *
 * A surface: the map says it (SURF_LIGHT: lamps, lit panels, lava), or it is
 * the sky. Never a translucent one.
 */
#define MTL_GLOW_SURF_LIGHT 0x1
#define MTL_GLOW_SURF_SKY 0x4
#define MTL_GLOW_SURF_TRANS 0x30

static inline int
mtl_glow_surface(int flags)
{
	return (flags & (MTL_GLOW_SURF_LIGHT | MTL_GLOW_SURF_SKY)) && !(flags & MTL_GLOW_SURF_TRANS);
}

/* what the sky's colours are multiplied with there, so that its brightest parts alone spread and a day does not haze */
#define MTL_GLOW_SKY 0.7f

#define MTL_GLOW_RF_WEAPON 0x4
#define MTL_GLOW_RF_FULLBRIGHT 0x8
#define MTL_GLOW_RF_DEPTHHACK 0x10
#define MTL_GLOW_RF_BEAM 0x80

/* what an entity is to the bloom: nothing, a source, or a cover (translucent and no source), which dims what is behind it */
#define MTL_GLOW_NONE 0
#define MTL_GLOW_SOURCE 1
#define MTL_GLOW_COVER 2

/*
 * An entity: a beam, a sprite (explosions, the BFG), a model the client
 * draws fullbright (explosions, flashes), and the shots that burn and the
 * burst a bolt leaves where it hits, whose models are lit like any other and
 * known by their name. Never the player's own weapon or the crosshair (drawn
 * over the view).
 */
static inline int
mtl_glow_entity(int flags, int sprite, const char *model)
{
	static const char *const shots[] =
	{
		"models/objects/laser/", "models/objects/blaser/", "models/objects/rocket/", "models/objects/explode/"
	};
	unsigned i, k;

	if (flags & (MTL_GLOW_RF_WEAPON | MTL_GLOW_RF_DEPTHHACK))
	{
		return 0;
	}

	if ((flags & (MTL_GLOW_RF_BEAM | MTL_GLOW_RF_FULLBRIGHT)) || sprite)
	{
		return 1;
	}

	for (i = 0; model && (i < sizeof(shots) / sizeof(shots[0])); i++)
	{
		for (k = 0; shots[i][k] && (model[k] == shots[i][k]); k++)
		{
		}

		if (!shots[i][k])
		{
			return 1;
		}
	}

	return 0;
}

/*
 * The alpha a cover is drawn with among the sources, for the alpha a it has in
 * the view. Drawn with its own, a pane of 0.66 would leave a white lamp under
 * the foot of the share, with no halo though it is seen. So where less than
 * MTL_BLOOM_CLEAR of a source's encoded value shows, it leaves of it from just
 * under the foot (nothing shows) up to that value: what then spreads of a white
 * source is about the light that shows of it, and little more at no alpha
 * (tests/metal/rm_bloom_test.c). An opaque one leaves nothing.
 */
#define MTL_BLOOM_CLEAR 0.735f   /* the encoded full value (MTL_BLOOM_FULL) */

static inline float
mtl_bloom_cover(float a)
{
	const float t = 1.0f - a;

	if (!(t > 0.0f))
	{
		return 1.0f;
	}

	return (t < MTL_BLOOM_CLEAR) ? (1.0f - MTL_BLOOM_DIM - t * (1.0f - MTL_BLOOM_DIM / MTL_BLOOM_CLEAR)) : a;
}

/* a particle, by its colour in the palette: every one but the greys of smoke and dust (0 to 0x0f) and the reds of blood (0xe8 to 0xef) */
static inline int
mtl_glow_particle(int color)
{
	return (color > 0x0f) && ((color & 0xf8) != 0xe8);
}

#endif

#endif
