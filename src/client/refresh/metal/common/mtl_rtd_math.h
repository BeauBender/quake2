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
 *
 * The weight rule of ref_metal's denoiser (RT7, TASK59 slice 2;
 * docs/plans/metal-raytracing-design.md, section 2) that the kernels
 * (rm_rtdenoise.metal) and the host test (tests/metal/rm_rtdenoise_test.c)
 * share: a 5 x 5 bilateral blur of the accumulated AO and sun, guided by
 * the distance from the eye and the normal, its strength scaled by the
 * pixel's sample count (full at 1 sample, none from 16). Plain C99 and
 * Metal Shading Language alike, as common/mtl_rtt_math.h; no pointer, so
 * no address space.
 *
 * =======================================================================
 */

#ifndef MTL_RTD_MATH_H
#define MTL_RTD_MATH_H

#include "mtl_shader_math.h"
#include "mtl_rtao_math.h"
#include "mtl_rtt_math.h"

/* the blur's reach: 2 pixels on each side, 5 x 5 */
#define MTL_RTD_RADIUS 2

/* the sample counts of the strength: full at MTL_RTD_COUNT_FULL, none from MTL_RTD_COUNT_NONE, linear between */
#define MTL_RTD_COUNT_FULL 1.0f
#define MTL_RTD_COUNT_NONE 16.0f

/*
 * The depth guide: a neighbour's distance from the eye may differ from
 * the pixel's by MTL_RTD_DEPTH_ABS units plus MTL_RTD_DEPTH_REL of the
 * pixel's distance (the temporal rule's tolerance, common/mtl_rtt_math.h,
 * without the eye's move); its weight falls linearly to 0 there.
 */
#define MTL_RTD_DEPTH_ABS 2.0f
#define MTL_RTD_DEPTH_REL 0.02f

/* the normal guide: a neighbour whose normal's cosine with the pixel's is at or below this weighs 0 */
#define MTL_RTD_NORMAL_MIN 0.9f

/* the denoiser's view (rm_rtd_view_t in the back ends, the kernels' mtl_rtd_view_t): 48 bytes */
typedef struct
{
	float dir[4];       /* the sun's direction, toward it (rm_rtsun_view_t's dir) */
	float sun[4];       /* the sun's term's colour and the light's limit (rm_rtsun_view_t's sun) */
	float floor_;       /* the AO's floor, r_rt_ao_min (rm_rtao_view_t's floor_) */
	float pad[3];
} mtl_rtd_view_t;

/*
 * FIX222: the count's range as bit patterns, as FIX212's guards
 * (common/mtl_rtt_math.h): MTL_RTD_COUNT_FULL and MTL_RTD_COUNT_NONE.
 * Every pattern from the first up to, not at, the second is a positive
 * number in [1, 16); a negative value has the sign bit and lies above
 * both, a NaN lies above +inf.
 */
#define MTL_RTD_BITS_FULL 0x3f800000u   /* MTL_RTD_COUNT_FULL, 1.0f */
#define MTL_RTD_BITS_NONE 0x41800000u   /* MTL_RTD_COUNT_NONE, 16.0f */

/*
 * 1 when a pixel of n samples (the history's weight) has a strength above
 * 0: n in [1, 16). An integer test of the pattern (see MTL_RTT_BITS), and
 * a NaN count is not counted: for every n it gives
 * (n >= 1.0f) && (n < 16.0f).
 */
static inline int
mtl_rtd_counted(float n)
{
	const unsigned u = MTL_RTT_BITS(n);

	return (u >= MTL_RTD_BITS_FULL) && (u < MTL_RTD_BITS_NONE);
}

/*
 * TASK420: the tiles of the denoiser. The accumulation ORs, for each tile
 * of MTL_RTD_TILE x MTL_RTD_TILE pixels, the bits of its pixels
 * (mtl_rtd_tile_bits) into one word; the denoiser reads the words. A
 * pixel with no sample (n below 1) has weight 0 in every filter
 * (mtl_rtd_weight) and is not filtered itself, so it has no bit. Of the
 * others: NOT0, its value is not +0; NOT1, it is not 1; WORK, the filter
 * runs on it (mtl_rtd_counted). The values are compared as patterns, so
 * -0 and a NaN are neither 0 nor 1.
 */
#define MTL_RTD_TILE 8u
#define MTL_RTD_TILE_NOT0 1u
#define MTL_RTD_TILE_NOT1 2u
#define MTL_RTD_TILE_WORK 4u

static inline unsigned
mtl_rtd_tile_bits(float v, float n)
{
	const unsigned u = MTL_RTT_BITS(v);
	unsigned b = 0u;

	if (!mtl_rtt_atleast1(n))
	{
		return 0u;
	}

	if (u != 0u)
	{
		b |= MTL_RTD_TILE_NOT0;
	}

	if (u != MTL_RTT_BITS_1)
	{
		b |= MTL_RTD_TILE_NOT1;
	}

	if (mtl_rtd_counted(n))
	{
		b |= MTL_RTD_TILE_WORK;
	}

	return b;
}

/*
 * 1 when a pixel of a tile with the word u holds a sample. Where none
 * does, every pixel of the tile was written with the count 0, and a later
 * view that would write the count 0 again to a pixel there may leave it:
 * a count of 0 rejects the history (mtl_rtt_reject) and has no weight
 * (mtl_rtd_weight), so nothing reads the rest of such a pixel.
 */
static inline int
mtl_rtd_tile_sampled(unsigned u)
{
	return (u & (MTL_RTD_TILE_NOT0 | MTL_RTD_TILE_NOT1)) != 0u;
}

/* the tiles across w pixels; the word of pixel (x, y)'s tile in a picture w wide */
static inline unsigned
mtl_rtd_tile_across(unsigned w)
{
	return (w + MTL_RTD_TILE - 1u) / MTL_RTD_TILE;
}

static inline unsigned
mtl_rtd_tile_at(unsigned x, unsigned y, unsigned w)
{
	return (y / MTL_RTD_TILE) * mtl_rtd_tile_across(w) + x / MTL_RTD_TILE;
}

/*
 * The words are MTL_RTD_TILE_SETS sets, one an accumulation in turn. c
 * counts the accumulations since every pixel of both histories was last
 * open to doubt: it is 0 for new histories, and again when anything but
 * the accumulation with the words writes one. now is the set the
 * accumulation c writes; was is that of the accumulation two before it,
 * which wrote the history this one writes; ok is 1 when there was one.
 */
#define MTL_RTD_TILE_SETS 3u

typedef struct
{
	unsigned now;
	unsigned was;
	unsigned ok;
} mtl_rtd_tile_sets_t;

static inline mtl_rtd_tile_sets_t
mtl_rtd_tile_sets(unsigned long c)
{
	mtl_rtd_tile_sets_t s;

	s.ok = (c >= 2u) ? 1u : 0u;
	s.now = (unsigned)(c % MTL_RTD_TILE_SETS);
	s.was = s.ok ? (unsigned)((c - 2u) % MTL_RTD_TILE_SETS) : s.now;
	return s;
}

/* 1 when the accumulation leaves a pixel's history as it is: not traced now, and no sample in its tile then (was, ok) */
static inline int
mtl_rtd_tile_leave(unsigned ok, int traced, unsigned was)
{
	return (ok != 0u) && !traced && !mtl_rtd_tile_sampled(was);
}

/* the words of the tiles that the filter's taps about (x, y) lie in, of a picture w x h: the reach is below a tile's side, so the corners' */
typedef struct
{
	unsigned t[4];
} mtl_rtd_tile_taps_t;

static inline mtl_rtd_tile_taps_t
mtl_rtd_tile_taps(unsigned x, unsigned y, unsigned w, unsigned h)
{
	const unsigned r = (unsigned)MTL_RTD_RADIUS;
	const unsigned x0 = (x > r) ? x - r : 0u, x1 = (x + r < w) ? x + r : w - 1u;
	const unsigned y0 = (y > r) ? y - r : 0u, y1 = (y + r < h) ? y + r : h - 1u;
	mtl_rtd_tile_taps_t a;

	a.t[0] = mtl_rtd_tile_at(x0, y0, w);
	a.t[1] = mtl_rtd_tile_at(x1, y0, w);
	a.t[2] = mtl_rtd_tile_at(x0, y1, w);
	a.t[3] = mtl_rtd_tile_at(x1, y1, w);
	return a;
}

/* 1 when no pixel of a tile with the word own is filtered: the denoiser writes nothing in it */
static inline int
mtl_rtd_tile_idle(unsigned own)
{
	return (own & MTL_RTD_TILE_WORK) == 0u;
}

/*
 * 1 when the filter of a pixel returns the pixel's own value, by the
 * words u of the tiles its taps lie in, ORed: every sample there is +0,
 * or every one is 1. Then each weighted tap adds w x v, the mean is
 * 0 / wsum = 0 or wsum / wsum = 1, and mtl_rtd_result gives
 * v + s x (v - v) = v, to the bit (tests/metal/rm_rtdenoise_test.c: the
 * rule against the filter).
 */
static inline int
mtl_rtd_tile_same(unsigned u)
{
	return (u & (MTL_RTD_TILE_NOT0 | MTL_RTD_TILE_NOT1)) != (MTL_RTD_TILE_NOT0 | MTL_RTD_TILE_NOT1);
}

/* the blur's strength for a pixel of n samples: 1 at 1, 0 from 16, linear between; 0 when no sample or not finite */
static inline float
mtl_rtd_strength(float n)
{
	if (!mtl_rtd_counted(n))
	{
		return 0.0f;
	}

	return (MTL_RTD_COUNT_NONE - n) / (MTL_RTD_COUNT_NONE - MTL_RTD_COUNT_FULL);
}

/* the spatial weight of the tap (dx, dy), -2 to 2 each: the binomial 1 4 6 4 1 in each axis, over 256; 0 outside */
static inline float
mtl_rtd_tap(int dx, int dy)
{
	const int ax = (dx < 0) ? -dx : dx, ay = (dy < 0) ? -dy : dy;
	const int kx = (ax == 0) ? 6 : (ax == 1) ? 4 : (ax == 2) ? 1 : 0;
	const int ky = (ay == 0) ? 6 : (ay == 1) ? 4 : (ay == 2) ? 1 : 0;

	return (float)(kx * ky) / 256.0f;
}

/* the depth guide: 1 at the pixel's distance d, falling to 0 at the tolerance and beyond; 0 when not finite */
static inline float
mtl_rtd_depth_w(float d, float dn)
{
	const float e = d - dn;
	const float tol = MTL_RTD_DEPTH_ABS + MTL_RTD_DEPTH_REL * d;
	const float w = 1.0f - ((e < 0.0f) ? -e : e) / tol;

	/* written so that a NaN fails */
	return (w > 0.0f) && (w <= 1.0f) ? w : 0.0f;
}

/* the normal guide for unit normals n and nn: 1 when they agree, 0 at a cosine of MTL_RTD_NORMAL_MIN or less */
static inline float
mtl_rtd_normal_w(mtl_rtao_v3_t n, mtl_rtao_v3_t nn)
{
	const float c = n.x * nn.x + n.y * nn.y + n.z * nn.z;
	const float w = (c - MTL_RTD_NORMAL_MIN) / (1.0f - MTL_RTD_NORMAL_MIN);

	/* written so that a NaN fails */
	if (!(w > 0.0f))
	{
		return 0.0f;
	}

	return (w < 1.0f) ? w : 1.0f;
}

/*
 * The weight of the neighbour at (dx, dy) from the pixel: d, n and m the
 * pixel's distance from the eye, normal and material id, dn, nn, mn and
 * cn the neighbour's and its sample count. 0 for a neighbour of another
 * material, with no sample, or across a depth or normal edge.
 */
static inline float
mtl_rtd_weight(int dx, int dy, float d, float dn, mtl_rtao_v3_t n, mtl_rtao_v3_t nn, unsigned m, unsigned mn,
		float cn)
{
	float w;

	if ((m != mn) || !mtl_rtt_atleast1(cn))
	{
		return 0.0f;
	}

	w = mtl_rtd_tap(dx, dy) * mtl_rtd_depth_w(d, dn) * mtl_rtd_normal_w(n, nn);

	/* written so that a NaN fails */
	return (w > 0.0f) ? w : 0.0f;
}

/* the blur's running sums */
typedef struct
{
	float sum;
	float wsum;
} mtl_rtd_acc_t;

static inline mtl_rtd_acc_t
mtl_rtd_acc(void)
{
	mtl_rtd_acc_t a;

	a.sum = 0.0f;
	a.wsum = 0.0f;
	return a;
}

/* a's sums with the value v at the weight w; a weight that is not above 0, or either not finite, adds nothing */
static inline mtl_rtd_acc_t
mtl_rtd_add(mtl_rtd_acc_t a, float w, float v)
{
	if (!(w > 0.0f) || !isfinite(w) || !isfinite(v))
	{
		return a;
	}

	a.sum += w * v;
	a.wsum += w;
	return a;
}

/*
 * The denoised value of a pixel whose accumulated value is v and sample
 * count n: v moved toward the weighted mean of a by the strength of n
 * (mtl_rtd_strength); v when nothing was added or the mean is not finite,
 * the mean itself when v is not finite and the strength above 0.
 */
static inline float
mtl_rtd_result(mtl_rtd_acc_t a, float v, float n)
{
	const float s = mtl_rtd_strength(n);
	float mean;

	if (!mtl_rtd_counted(n) || !(a.wsum > 0.0f))
	{
		return v;
	}

	mean = a.sum / a.wsum;

	if (!isfinite(mean))
	{
		return v;
	}

	if (!isfinite(v))
	{
		return mean;
	}

	return v + s * (mean - v);
}

/*
 * Slice 2b: the water reflections' blur (the design, section 2: "no
 * history, the warp moves every frame, and a 3 x 3 depth-guided blur").
 * No history, so no sample count: the strength is always full, and a
 * pixel's blurred value is the weighted mean of its 3 x 3 neighbours
 * that hold a reflection, guided by the same depth rule as the 5 x 5
 * blur (mtl_rtd_depth_w). It runs while r_rt_temporal is above 0.
 */
#define MTL_RTD_REFL_RADIUS 1

/*
 * The reflections' blur's view (rmb_rtwater.m fills it from the water's
 * view, rm_rtw_view_t): GL clip coordinates to world (column-major, as
 * its inv), the viewport at the render size and the eye. 96 bytes.
 */
typedef struct
{
	float inv[16];
	float vp[4];
	float eye[4];
} mtl_rtd_rview_t;

/* the spatial weight of the reflections' tap (dx, dy), -1 to 1 each: the binomial 1 2 1 in each axis, over 16; 0 outside */
static inline float
mtl_rtd_rtap(int dx, int dy)
{
	const int ax = (dx < 0) ? -dx : dx, ay = (dy < 0) ? -dy : dy;
	const int kx = (ax == 0) ? 2 : (ax == 1) ? 1 : 0;
	const int ky = (ay == 0) ? 2 : (ay == 1) ? 1 : 0;

	return (float)(kx * ky) / 16.0f;
}

/*
 * The weight of the reflection neighbour at (dx, dy) from the pixel: d
 * and dn the pixel's and the neighbour's distance from the eye, ok 0
 * when the neighbour holds no reflection to blur (the kernel's class
 * test). 0 for such a neighbour or across a depth edge.
 */
static inline float
mtl_rtd_rweight(int dx, int dy, float d, float dn, int ok)
{
	float w;

	if (!ok)
	{
		return 0.0f;
	}

	w = mtl_rtd_rtap(dx, dy) * mtl_rtd_depth_w(d, dn);

	/* written so that a NaN fails */
	return (w > 0.0f) ? w : 0.0f;
}

/* the blurred reflection channel of a pixel whose own value is v: the full-strength result (1 sample) of the sums */
static inline float
mtl_rtd_rresult(mtl_rtd_acc_t a, float v)
{
	return mtl_rtd_result(a, v, MTL_RTD_COUNT_FULL);
}

#endif /* MTL_RTD_MATH_H */
