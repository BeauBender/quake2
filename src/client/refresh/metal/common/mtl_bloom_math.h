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
 * What is much brighter than white paper in ordinary light spreads into a
 * soft halo. The frame target holds sRGB-encoded values (mtl_hdr_math.h),
 * so every sum here is made in linear light:
 * - the share of a pixel that is "bright" is what its largest linear
 *   component has above a threshold, with a quadratic knee below it, and
 *   exactly nothing under the knee's foot (mtl_bloom_keep);
 * - the share is taken of each pixel by itself and then averaged, never of
 *   an average of pixels: a small bright thing keeps its light wherever it
 *   stands among the blocks that are averaged, so its halo does not come
 *   and go as it moves;
 * - the shares are averaged into a pyramid of small pictures, the first a
 *   quarter of the view's width and height and each next one half of the
 *   one before (mtl_bloom_levels, mtl_bloom_side), so a frame of 5120 x 2880
 *   is read once and everything else works on 1280 x 720 and less. The
 *   first is smoothed once over its own neighbours, into a second picture
 *   of its size, so that the shape of a narrow halo does not follow the
 *   4 x 4 blocks either;
 * - the pictures are added back up, the smallest first, each with its
 *   weight (mtl_bloom_weight, mtl_bloom_step), and the sum is added to the
 *   frame's pixel in linear light (mtl_bloom_mix). A pixel that gets no
 *   light keeps its very value, so a view with nothing bright is byte for
 *   byte the view without the pass.
 * No history of an earlier frame is read: nothing can trail.
 * Plain C99 and Metal Shading Language alike.
 *
 * =======================================================================
 */

#ifndef MTL_BLOOM_MATH_H
#define MTL_BLOOM_MATH_H

#include "mtl_hdr_math.h"

/*
 * The threshold and the half width of its knee, on the largest linear
 * component of a pixel. The foot, 0.55, is the byte 196 of 255: Quake II's
 * walls in the light of their lightmaps stay under it, the cores of the
 * explosion sprites, the blaster's bolt, the lamp textures and the suns of
 * the skies are over it.
 */
#define MTL_BLOOM_THRESHOLD 0.70f
#define MTL_BLOOM_KNEE 0.15f
/* a pixel with no encoded component above this is under the foot for certain: the shader leaves it out without decoding it */
#define MTL_BLOOM_DIM 0.75f
/* a pixel counts as no more than this (the largest r_hdr_peak): one pixel that is not a number or huge floods nothing */
#define MTL_BLOOM_CAP 16.0f
/* what r_bloom 1 multiplies the halo with, and the largest r_bloom that counts */
#define MTL_BLOOM_STRENGTH 1.0f
#define MTL_BLOOM_STRENGTH_MAX 4.0f
/* the first picture's share of the view (a quarter), the most pictures, and the shortest side a picture may have */
#define MTL_BLOOM_FIRST 4
#define MTL_BLOOM_LEVELS 6
#define MTL_BLOOM_MIN_SIDE 8
/* the bytes of a pixel of the pictures (RG11B10Float) */
#define MTL_BLOOM_PIXEL_BYTES 4

/* a linear value as the bloom counts it: not a number and below 0 are 0, above the cap the cap */
static inline float
mtl_bloom_cap(float l)
{
	return (l > 0.0f) ? ((l < MTL_BLOOM_CAP) ? l : MTL_BLOOM_CAP) : 0.0f;
}

/*
 * The share of a pixel that spreads, m its largest linear component
 * (capped): 0 up to the foot, threshold - knee; (m - threshold) / m from
 * threshold + knee on; between them the parabola that meets both with
 * their slopes, (m - foot)^2 / (4 knee) / m. Below 1 always.
 */
static inline float
mtl_bloom_keep(float m)
{
	const float foot = MTL_BLOOM_THRESHOLD - MTL_BLOOM_KNEE;
	float s, e;

	if (!(m > foot))
	{
		return 0.0f;
	}

	m = mtl_bloom_cap(m);
	s = m - foot;
	e = (s < 2.0f * MTL_BLOOM_KNEE) ? (s * s / (4.0f * MTL_BLOOM_KNEE)) : (m - MTL_BLOOM_THRESHOLD);

	return e / m;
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
 * The weight of picture level among levels of them: the same for each, so
 * the narrow halo of the first and the wide one of the last count alike,
 * and together 1: a wide even field comes back as bright as its excess.
 */
static inline float
mtl_bloom_weight(int level, int levels)
{
	return ((level >= 0) && (level < levels)) ? (1.0f / (float)levels) : 0.0f;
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

#endif
