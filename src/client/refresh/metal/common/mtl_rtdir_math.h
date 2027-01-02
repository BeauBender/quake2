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
 * The per-pixel arithmetic of the RT-primary presentation's direct light
 * (TASK188, PM6 of docs/plans/presentation-modes.md, section 4.1), shared
 * by rm_rtdir.metal and the host test (tests/metal/rm_rtdir_test.c): a
 * map light's contribution at a surface point (qrad3's linear falloff and
 * spotlight cone), what a shadow ray does at a face, the quantized
 * samples of the exposure fit and the light the resolve reads. Plain C
 * that the Metal shading language compiles too; after
 * mtl_shader_math.h (its mtl_rgba_t).
 *
 * The light a world pixel gets here never reads the lightmap at that
 * pixel (the plan's section 6, item 5): mtl_rtdir_light takes no
 * lightmap argument. The lightmap enters only the exposure fit's frame
 * sums (mtl_rtdir_q), never a pixel's own light; the kernel's text is
 * held to that by tests/metal/rm_rtdir_test.c (kernel_broken).
 *
 * =======================================================================
 */

#ifndef MTL_RTDIR_MATH_H
#define MTL_RTDIR_MATH_H

#include "mtl_rtt_math.h"   /* MTL_RTT_BITS */
#include "mtl_rtao_math.h"  /* mtl_rtao_v3_t, MTL_RTAO_COS */

/* qrad3's: a surface is lit by a light only where N.L is above 0.001 (GatherSampleLight) */
#define MTL_RTDIR_MIN_DOT 0.001f

/* a point light's cone: every direction is inside it (the spot test always passes) */
#define MTL_RTDIR_NOSPOT (-2.0f)

/*
 * TASK188 slice 2: an emissive face (SURF_LIGHT), qrad3's emit_surface,
 * is marked by this in place of the cone's cosine; its direction is then
 * the face's normal.
 */
#define MTL_RTDIR_EMITTER (-3.0f)

/*
 * An emissive face lights a point while its contribution before the two
 * cosines, intensity / dist^2, is at least this (qrad3's units, one step
 * of a lightmap byte): qrad3's inverse-square falloff never ends, so this
 * is the face's range, sqrt(intensity / MTL_RTDIR_EMIT_CUT).
 */
#define MTL_RTDIR_EMIT_CUT 1.0f

/* qrad3's units to the lightmap's: a lightmap byte of 255 reads 1 */
#define MTL_RTDIR_UNIT (1.0f / 255.0f)

/* the water and translucent faces a shadow ray passes; one more, or any other face, shadows */
#define MTL_RTDIR_LAYERS 4

/* what a shadow ray does at a face (mtl_rtdir_at) */
#define MTL_RTDIR_AT_PASS 1u      /* water or a translucent face: the ray goes on */
#define MTL_RTDIR_AT_SHADOW 2u    /* any other face (the sky, an alias model among them) */

/*
 * TASK188 slice 3b: the material a shadow ray toward a dynamic light
 * reads at an alias model that carries that light (rm_rts_carried, a
 * rocket's light inside it, a muzzle flash's): it passes, as in RT3,
 * but within the same MTL_RTDIR_LAYERS as water and translucent faces
 * (mtl_rtdir_at), so the ray stays at MTL_RTDIR_LAYERS + 1
 * intersections. RT3 counts a carrier's crossings apart from water's,
 * and past its own budget lets the ray through; here a ray that
 * crosses the carrier and water or translucent faces more than
 * MTL_RTDIR_LAYERS times in all is shadowed (TASK188 slice 3c).
 */
#define MTL_RTDIR_MAT_CARRIER 0xfeu

/*
 * TASK188 slice 3b: the refdef's dynamic lights a pixel takes, at most
 * (MAX_DLIGHTS of ref.h, the renderer's checked copy, R_TakeDlights): each
 * one in range with one shadow ray, so the dynamic lights add at most
 * MTL_RTDIR_MAX_DLIGHTS rays a pixel to the map's MTL_RTDIR_MAX_RAYS,
 * however many the frame holds.
 */
#define MTL_RTDIR_MAX_DLIGHTS 32

/*
 * TASK188 slice 3b: an emissive face's own light (qrad3's "the texture
 * itself should still be full bright"), per map triangle in one word:
 * MTL_RTDIR_SELF_ON and three channels of 10 bits, each the face's patch
 * light in the lightmap's units (a byte of 255 reads 255) rounded and at
 * most MTL_RTDIR_SELF_MAX. 0 for a triangle that is not an emissive face.
 */
#define MTL_RTDIR_SELF_ON 0x40000000u
#define MTL_RTDIR_SELF_MAX 1023.0f

/*
 * TASK447: the sun's width across in degrees (r_rt_sun_soft), at most.
 * Past this a shadow has no edge left that the eye could follow.
 */
#define MTL_RTDIR_SUN_WIDTH_MAX 12.0f

/*
 * TASK447: the rays of a pixel to a sun that has a width. With one ray a
 * frame the accumulation's last ten frames left grain in a soft edge; four
 * that lie apart do not.
 */
#define MTL_RTDIR_SUN_RAYS 4

/*
 * TASK447: the direction of a sun ray toward a point of the sun's disc.
 * l is the unit vector toward its middle, spread the tangent of half its
 * width, u (around) and w (out from the middle) two numbers in [0, 1),
 * evenly over the disc (the root). A thing between shades a part of the
 * disc at most: the shadow is sharp at its foot, and its edge is as wide
 * as the disc seen from there, 2 x spread for a unit of distance. With
 * spread 0 the vector is l itself, its bits unchanged.
 */
static inline mtl_rtao_v3_t
mtl_rtdir_sun_dir(mtl_rtao_v3_t l, float spread, float u, float w)
{
	float r, a, b, k, c, s;
	mtl_rtao_v3_t d;

	if (!(spread > 0.0f))
	{
		return l;
	}

	r = spread * MTL_SQRT(w);
	c = r * MTL_RTAO_COS(6.2831853f * u);
	s = r * MTL_RTAO_SIN(6.2831853f * u);

	/* two unit vectors across l (Duff's frame, which has no seam where l is steep) */
	k = (l.z >= 0.0f) ? 1.0f : -1.0f;
	a = -1.0f / (k + l.z);
	b = l.x * l.y * a;
	d = mtl_rtao_v3(l.x + c * (1.0f + k * l.x * l.x * a) + s * b,
			l.y + c * k * b + s * (k + l.y * l.y * a),
			l.z - c * k * l.x - s * l.y);
	r = 1.0f / MTL_SQRT(1.0f + r * r);
	return mtl_rtao_v3(d.x * r, d.y * r, d.z * r);
}

/*
 * TASK447: ray k of MTL_RTDIR_SUN_RAYS: the disc is cut into as many rings
 * of one area, a ray in each, a golden angle on from the last one, so that
 * the rays of a pixel never crowd on one side of the sun.
 */
static inline mtl_rtao_v3_t
mtl_rtdir_sun_ray(mtl_rtao_v3_t l, float spread, int k, float u, float w)
{
	return mtl_rtdir_sun_dir(l, spread, u + 0.38196601f * (float)k, ((float)k + w) / (float)MTL_RTDIR_SUN_RAYS);
}

/* the exposure fit's samples: a pixel's channel mean, at most MTL_RTDIR_QMAX, in steps of 1 / MTL_RTDIR_QSCALE */
#define MTL_RTDIR_QMAX 16.0f
#define MTL_RTDIR_QSCALE 64.0f

/* the fit samples every MTL_RTDIR_FIT_STEP-th pixel a row and a column, so its 32-bit sums cannot wrap below 8K */
#define MTL_RTDIR_FIT_STEP 4u

/*
 * The lights a pixel sums, at most (TASK188 slices 1 and 3): the first
 * MTL_RTDIR_MAX_TRACED of its candidates, strongest first, whose shadow
 * ray reaches it.
 */
#define MTL_RTDIR_MAX_TRACED 16

/*
 * The shadow rays a pixel traces, at most (TASK188 slice 3): of the lights
 * in range, the MTL_RTDIR_MAX_RAYS strongest are the pixel's candidates
 * (mtl_rtdir_keep), each ray of at most MTL_RTDIR_LAYERS + 1
 * intersections, whatever the map holds.
 */
#define MTL_RTDIR_MAX_RAYS 32

/* a pixel's candidates (mtl_rtdir_keep): n of them, their indices in the light buffer and their contributions */
typedef struct
{
	unsigned n;
	unsigned capped;                    /* 1 once a light in range found the set full */
	unsigned i[MTL_RTDIR_MAX_RAYS];
	float s[MTL_RTDIR_MAX_RAYS];
} mtl_rtdir_keep_t;

/*
 * A pixel's candidates where the functions below change them: in place
 * (TASK414). Passed and returned by value, the 264 bytes were copied for
 * every light in range, which cost more than the lights' loop and the
 * shadow rays together. A kernel's are in its thread's own memory.
 */
#ifdef __METAL_VERSION__
#define MTL_RTDIR_KEEP_P thread mtl_rtdir_keep_t *
#else
#define MTL_RTDIR_KEEP_P mtl_rtdir_keep_t *
#endif

/*
 * The light of index i and contribution s added to k: appended while
 * fewer than MTL_RTDIR_MAX_RAYS are kept, else in the place of the weakest
 * kept one when s is stronger (the first weakest on a tie; an equal light
 * does not replace it), and capped set either way.
 */
static inline void
mtl_rtdir_keep(MTL_RTDIR_KEEP_P k, unsigned i, float s)
{
	unsigned j, w = 0;

	if (k->n < MTL_RTDIR_MAX_RAYS)
	{
		k->i[k->n] = i;
		k->s[k->n] = s;
		k->n++;
		return;
	}

	k->capped = 1;

	for (j = 1; j < MTL_RTDIR_MAX_RAYS; j++)
	{
		if (k->s[j] < k->s[w])
		{
			w = j;
		}
	}

	if (s > k->s[w])
	{
		k->i[w] = i;
		k->s[w] = s;
	}
}

/*
 * k's candidates ranked in place, strongest first: the larger contribution first,
 * the earlier light in the buffer first on a tie, so the order is the same
 * whatever order the lights were kept in. The kernel traces them in it.
 */
static inline void
mtl_rtdir_keep_rank(MTL_RTDIR_KEEP_P k)
{
	unsigned a, b;

	for (a = 1; a < k->n; a++)
	{
		for (b = a; (b > 0) && ((k->s[b - 1] < k->s[b]) || ((k->s[b - 1] == k->s[b]) && (k->i[b - 1] > k->i[b]))); b--)
		{
			const unsigned ti = k->i[b];
			const float ts = k->s[b];

			k->i[b] = k->i[b - 1];
			k->s[b] = k->s[b - 1];
			k->i[b - 1] = ti;
			k->s[b - 1] = ts;
		}
	}
}

/*
 * The kernel's walk over the ranked candidates: 1 while candidate j is to
 * be traced, that is while j is a candidate (below n, and below
 * MTL_RTDIR_MAX_RAYS whatever n says) and fewer than MTL_RTDIR_MAX_TRACED
 * of those before it reached the pixel (seen). So a pixel traces at most
 * MTL_RTDIR_MAX_RAYS shadow rays and sums at most MTL_RTDIR_MAX_TRACED
 * lights, the strongest of its candidates whose ray reaches it.
 */
static inline int
mtl_rtdir_walk(unsigned j, unsigned n, unsigned seen)
{
	return ((j < n) && (j < MTL_RTDIR_MAX_RAYS) && (seen < MTL_RTDIR_MAX_TRACED)) ? 1 : 0;
}

/* a walk's state where the functions below change it, as MTL_RTDIR_KEEP_P */
#ifdef __METAL_VERSION__
#define MTL_RTDIR_WALK_P thread mtl_rtdir_walk_t *
#else
#define MTL_RTDIR_WALK_P mtl_rtdir_walk_t *
#endif

/* 1 for a number, 0 for an infinity and for a value that is not a number, from the bits alone (relaxed math folds x == x) */
static inline int
mtl_rtdir_finite(float f)
{
	return ((MTL_RTT_BITS(f) & ~MTL_RTT_SIGN) < MTL_RTT_BITS_INF) ? 1 : 0;
}

/*
 * TASK419: the most a light can add to a channel, for a contribution of 1:
 * the largest of its colour times its style's three values (r_modulate is
 * in them, rm_rtdir_styles). The kernel keeps a light by its contribution
 * times this, its strength: the light it is written with, before the
 * exposure. 0 for a light that is switched off, which is no candidate.
 */
static inline float
mtl_rtdir_top(float r, float g, float b)
{
	const float m = (r > g) ? r : g, t = (m > b) ? m : b;

	return (t > 0.0f) ? t : 0.0f;
}

/*
 * TASK419, light that the picture cannot show gets no ray. A pixel is
 * written with its lights' strengths times the exposure, in steps of
 * 1 / 255 (MTL_RTDIR_UNIT, mtl_rtdir_light). The limit of what may be left
 * out of it is MTL_RTDIR_REST_STEP steps and MTL_RTDIR_REST_SHARE of the
 * light found so far (the mean of the three channels), and
 * MTL_RTDIR_REST_MOST steps at most: below the more than 8 steps at which
 * the pins count a pixel as different (scripts/pins/framediff.c).
 */
#define MTL_RTDIR_REST_STEP 2.0f
#define MTL_RTDIR_REST_SHARE 0.1f
#define MTL_RTDIR_REST_MOST 7.0f

/*
 * How much of candidate j of k (ranked) is written where found is the
 * light found before it: 1 while what is left is as large as the limit, 0
 * from half of the limit down, and in a line between the two. What is
 * left is the strength of j and of every candidate after it, whether a
 * ray would reach it or not, and a part of each one before it that is
 * less than twice as strong as j: all of it at j's strength, nothing at
 * twice. That part is there for two candidates that change places from
 * one pixel to the next: both have the same weight where they are equally
 * strong, so the light has no step there.
 *
 * What is left never grows with j and the limit never falls, so after the
 * first 0 every weight is 0 and the walk can end. And the strongest
 * candidate that is not written whole has all the others of them after
 * it, so what they lose together is less than the limit was there. 1 when
 * a sum is not a number or without end: such a pixel is walked to its
 * bounds.
 */
static inline float
mtl_rtdir_weight(MTL_RTDIR_KEEP_P k, unsigned j, float found, float exposure)
{
	const float share = MTL_RTDIR_REST_SHARE * (found * exposure), s = k->s[j];
	float most = MTL_RTDIR_REST_STEP + share, left = 0.0f, w;
	unsigned i;

	if (!mtl_rtdir_finite(share))
	{
		return 1.0f;
	}

	most = (most < MTL_RTDIR_REST_MOST) ? most : MTL_RTDIR_REST_MOST;

	for (i = j; (i < k->n) && (i < MTL_RTDIR_MAX_RAYS) && (left < most); i++)
	{
		left += k->s[i] * exposure;
	}

	for (i = j; (i > 0) && (left < most) && (k->s[i - 1] < 2.0f * s); i--)
	{
		left += k->s[i - 1] * (2.0f - k->s[i - 1] / s) * exposure;
	}

	if (!mtl_rtdir_finite(left))
	{
		return 1.0f;
	}

	w = 2.0f * (left / most) - 1.0f;
	return (w < 1.0f) ? ((w > 0.0f) ? w : 0.0f) : 1.0f;
}

/* the walk's state: the lights whose ray reached the pixel, whether the weights ended it, and the light found */
typedef struct
{
	unsigned seen;
	unsigned cut;
	float found;
} mtl_rtdir_walk_t;

/* the state before the first candidate */
static inline mtl_rtdir_walk_t
mtl_rtdir_begin(void)
{
	mtl_rtdir_walk_t w;

	w.seen = 0;
	w.cut = 0;
	w.found = 0.0f;
	return w;
}

/* a candidate whose ray reached the pixel, with the light it is written with (r, g, b, before the exposure) */
static inline void
mtl_rtdir_found(MTL_RTDIR_WALK_P w, float r, float g, float b)
{
	w->seen++;
	w->found += (r + g + b) / 3.0f;
}

/*
 * 1 for a pixel past the bound: more lights in range than its
 * MTL_RTDIR_MAX_RAYS candidates (capped, the set's), and fewer than
 * MTL_RTDIR_MAX_TRACED of these reached it, so a weaker light left out
 * might have been seen. A pixel that found its MTL_RTDIR_MAX_TRACED is
 * not capped, however many lights were in range, and neither is one whose
 * walk the weights ended before its bounds (cut).
 */
static inline unsigned
mtl_rtdir_capped(unsigned capped, mtl_rtdir_walk_t w)
{
	return (capped && !w.cut && (w.seen < MTL_RTDIR_MAX_TRACED)) ? 1u : 0u;
}

/*
 * The contribution of one light at a surface point, before its colour
 * and style, in qrad3's units (GatherSampleLight, emit_point and
 * emit_spotlight): (intensity - dist) x ndotl, where ndotl is N.L of the
 * unit normal and the unit vector toward the light, spotdot is minus
 * the dot of that vector and the spotlight's direction, and stopdot is
 * the cosine of its cone (MTL_RTDIR_NOSPOT for a point light). 0 when
 * ndotl is at most MTL_RTDIR_MIN_DOT, when spotdot is at most stopdot
 * (outside the cone), when the light is out of range (dist at least
 * intensity), and for any value that is not a number.
 */
static inline float
mtl_rtdir_scale(float intensity, float dist, float ndotl, float spotdot, float stopdot)
{
	float s;

	if (!(ndotl > MTL_RTDIR_MIN_DOT) || !(spotdot > stopdot))
	{
		return 0.0f;
	}

	s = (intensity - dist) * ndotl;
	return (s > 0.0f) ? s : 0.0f;
}

/*
 * The contribution of an emissive face (qrad3's emit_surface in
 * GatherSampleLight): intensity / dist^2 x ndotl x facedot, facedot being
 * minus the dot of the unit vector toward the light and the face's
 * normal (the point is in front of the face). 0 when either cosine is at
 * most MTL_RTDIR_MIN_DOT, when the point is out of the face's range
 * (intensity / dist^2 below MTL_RTDIR_EMIT_CUT), and for any value that
 * is not a number. A distance under 1 unit counts as 1 (qrad3's), so the
 * result is finite.
 */
static inline float
mtl_rtdir_emit_scale(float intensity, float dist, float ndotl, float facedot)
{
	float s;

	if (!(ndotl > MTL_RTDIR_MIN_DOT) || !(facedot > MTL_RTDIR_MIN_DOT) || !(dist > 0.0f) ||
		!(dist * dist * MTL_RTDIR_EMIT_CUT <= intensity))
	{
		return 0.0f;
	}

	/* qrad3 takes a distance under 1 unit as 1, which also keeps the quotient finite */
	if (dist < 1.0f)
	{
		dist = 1.0f;
	}

	s = intensity / (dist * dist) * ndotl * facedot;
	return (s > 0.0f) ? s : 0.0f;
}

/*
 * The cheap test before the cosines: 1 when a light of the buffer
 * (intensity, its spot word stopdot) can reach a point dist away. A point
 * or spot light's linear falloff ends at its intensity; an emissive
 * face's range is sqrt(intensity / MTL_RTDIR_EMIT_CUT).
 */
static inline int
mtl_rtdir_reach(float intensity, float dist, float stopdot)
{
	if (!(dist > 0.0f))
	{
		return 0;
	}

	if (stopdot == MTL_RTDIR_EMITTER)
	{
		return (dist * dist * MTL_RTDIR_EMIT_CUT <= intensity) ? 1 : 0;
	}

	return (dist < intensity) ? 1 : 0;
}

/*
 * TASK414, the lights by world cell (rm_rtdir_grid_build): a buffer of
 * 32-bit words. Words 0 to 2 are the grid's origin and word 3 the
 * reciprocal of a cell's edge, all four the bits of a float; words 4 to 6
 * the cells along x, y and z. From word MTL_RTDIR_GRID_HEAD on, one word
 * a cell and two more: cell c's lights are the words from the value at
 * MTL_RTDIR_GRID_HEAD + c up to the one at MTL_RTDIR_GRID_HEAD + c + 1,
 * each the index of a light in the light buffer, ascending, so a pixel
 * meets its lights in the buffer's order. The cell after the last
 * (mtl_rtdir_grid_cell's answer for a point outside the grid) lists every
 * light.
 */
#define MTL_RTDIR_GRID_HEAD 8u

/*
 * The cell at (ix, iy, iz) of a grid of nx x ny x nz cells; nx * ny * nz,
 * the cell of every light, when one of the three is not below its count.
 * In integers alone: no math mode of the shader compiler can fold it.
 */
static inline unsigned
mtl_rtdir_grid_index(unsigned ix, unsigned iy, unsigned iz, unsigned nx, unsigned ny, unsigned nz)
{
	if ((ix >= nx) || (iy >= ny) || (iz >= nz))
	{
		return nx * ny * nz;
	}

	return ix + nx * (iy + ny * iz);
}

/*
 * The cell of the point (px, py, pz) in a grid of origin (ox, oy, oz),
 * reciprocal edge inv and nx x ny x nz cells; nx * ny * nz, the cell of
 * every light, for a point outside it or one that is not a number. The
 * float test says so first; mtl_rtdir_grid_index holds the converted
 * words again, so the answer is at most nx * ny * nz whatever a compiler
 * that assumes no NaN (-fmetal-math-mode=fast) makes of that test.
 */
static inline unsigned
mtl_rtdir_grid_cell(float px, float py, float pz, float ox, float oy, float oz, float inv, unsigned nx, unsigned ny,
		unsigned nz)
{
	const float fx = (px - ox) * inv, fy = (py - oy) * inv, fz = (pz - oz) * inv;

	if (!(fx >= 0.0f) || !(fx < (float)nx) || !(fy >= 0.0f) || !(fy < (float)ny) || !(fz >= 0.0f) || !(fz < (float)nz))
	{
		return nx * ny * nz;
	}

	return mtl_rtdir_grid_index((unsigned)fx, (unsigned)fy, (unsigned)fz, nx, ny, nz);
}

/*
 * A light of the buffer at a point: mtl_rtdir_emit_scale for an emissive
 * face (stopdot MTL_RTDIR_EMITTER, spotdot then minus the dot of the
 * direction and the face's normal), else mtl_rtdir_scale.
 */
static inline float
mtl_rtdir_contrib(float intensity, float dist, float ndotl, float spotdot, float stopdot)
{
	if (stopdot == MTL_RTDIR_EMITTER)
	{
		return mtl_rtdir_emit_scale(intensity, dist, ndotl, spotdot);
	}

	return mtl_rtdir_scale(intensity, dist, ndotl, spotdot, stopdot);
}

/*
 * What a shadow ray toward a light does at a face of material id mat (the
 * G-buffer's, rm_rt_materials'; 0xff for an alias model): water (3) and
 * translucent faces (5) let it through, everything else shadows it, the
 * sky (4) too, which is a solid face between a point and a light. At the
 * layer-th intersection (0 the nearest), a face it would pass past the
 * first MTL_RTDIR_LAYERS shadows, so a ray asks for at most
 * MTL_RTDIR_LAYERS + 1 intersections. A ray that meets nothing before the
 * light reaches it (the kernel).
 */
static inline unsigned
mtl_rtdir_at(unsigned mat, int layer)
{
	if (((mat == 3u) || (mat == 5u) || (mat == MTL_RTDIR_MAT_CARRIER)) && (layer < MTL_RTDIR_LAYERS))
	{
		return MTL_RTDIR_AT_PASS;
	}

	return MTL_RTDIR_AT_SHADOW;
}

/*
 * TASK188 slice 3b, a dynamic light at a surface point, per unit of its
 * colour, in the lightmap's units (a byte of 255 reads 255): gl1's rule
 * (R_AddDynamicLights, rm_lm_dlight), as RT3 measures it where a
 * surface's own texture axes are not known (mtl_rts_add of mtl_rts_reach,
 * the compiler's base axes at scale 1): frad, the intensity less the
 * distance to the point's plane, is at least DLIGHT_CUTOFF, and the
 * in-plane distance fdist below frad - DLIGHT_CUTOFF; then frad - fdist,
 * else 0. p the point, n its unit normal toward the front, o the light.
 * A light behind the plane adds nothing (gl1 marks the front only). No
 * N.L: gl1's dynamic light has none. Needs common/mtl_rts_math.h first.
 */
static inline float
mtl_rtdir_dlight_add(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, float intensity)
{
	return mtl_rts_add(mtl_rts_reach(p, n, o, intensity));
}

/* the kernel's walk over the frame's dynamic lights: 1 while light i is to be tried, below n and MTL_RTDIR_MAX_DLIGHTS */
static inline int
mtl_rtdir_dlight_walk(unsigned i, unsigned n)
{
	return ((i < n) && (i < MTL_RTDIR_MAX_DLIGHTS)) ? 1 : 0;
}

/*
 * The bit a dynamic light's shadow ray passes at an alias instance whose
 * carried lights (rmb_rt_frame's second instance word) hold it: 1 << i,
 * and 0 past MTL_RTDIR_MAX_DLIGHTS. A map light's ray takes 0 and passes
 * no model.
 */
static inline unsigned
mtl_rtdir_dlight_bit(unsigned i)
{
	return (i < MTL_RTDIR_MAX_DLIGHTS) ? (1u << i) : 0u;
}

/* one channel of an emissive face's own light, rounded and held to 0 .. MTL_RTDIR_SELF_MAX; 0 for a value that is not a number */
static inline unsigned
mtl_rtdir_self_q(float v)
{
	if (!(v > 0.0f))
	{
		return 0u;
	}

	v = (v < MTL_RTDIR_SELF_MAX) ? v : MTL_RTDIR_SELF_MAX;
	return (unsigned)(v + 0.5f);
}

/* an emissive face's own light (r, g, b in the lightmap's units) in its per-triangle word */
static inline unsigned
mtl_rtdir_self_pack(float r, float g, float b)
{
	float m = (r > g) ? r : g;

	m = (m > b) ? m : b;

	/* TASK433: brighter than a word holds, all three go down together, so that an orange lamp stays orange */
	if ((m > MTL_RTDIR_SELF_MAX) && (m < 1.0e30f))
	{
		const float k = MTL_RTDIR_SELF_MAX / m;

		r *= k;
		g *= k;
		b *= k;
	}

	return MTL_RTDIR_SELF_ON | (mtl_rtdir_self_q(r) << 20) | (mtl_rtdir_self_q(g) << 10) | mtl_rtdir_self_q(b);
}

/*
 * A triangle's own light from its word, in the lightmap's units: 0 in
 * each channel for a word without MTL_RTDIR_SELF_ON (not an emissive
 * face); alpha 1 for an emissive face, else 0.
 */
static inline mtl_rgba_t
mtl_rtdir_self(unsigned w)
{
	mtl_rgba_t c;
	const int on = (w & MTL_RTDIR_SELF_ON) != 0u;

	c.r = on ? (float)((w >> 20) & 1023u) : 0.0f;
	c.g = on ? (float)((w >> 10) & 1023u) : 0.0f;
	c.b = on ? (float)(w & 1023u) : 0.0f;
	c.a = on ? 1.0f : 0.0f;
	return c;
}

/*
 * A sample of the exposure fit: the mean of the three channels, 0 for a
 * value that is not a number or below 0, at most MTL_RTDIR_QMAX, times
 * MTL_RTDIR_QSCALE and rounded; so a sample is at most 1024 and a frame's
 * sum is exact in any order (integer adds).
 */
static inline unsigned
mtl_rtdir_q(float r, float g, float b)
{
	float m = (r + g + b) / 3.0f;

	if (!(m > 0.0f))
	{
		return 0u;
	}

	m = (m < MTL_RTDIR_QMAX) ? m : MTL_RTDIR_QMAX;
	return (unsigned)(m * MTL_RTDIR_QSCALE + 0.5f);
}

/*
 * The light the resolve reads at a world pixel: the direct light raw (in
 * the lightmap's units, the sum over the lights the pixel sees) times the
 * exposure, its strongest channel at most lim (HD6: 1, the 16-bit store's,
 * on the stock path; mtl_light_hold) and 0 for a value that is not a number; alpha 1. No lightmap argument:
 * the pixel's light is the traced light alone.
 */
static inline mtl_rgba_t
mtl_rtdir_light(float r, float g, float b, float exposure, float lim)
{
	mtl_rgba_t c;

	c.r = r * exposure;
	c.g = g * exposure;
	c.b = b * exposure;
	c.a = 1.0f;
	return mtl_light_hold(c, lim);
}

/*
 * TASK450 (r_rt_glass): the glass of a monitor as a mirror. From the front
 * it gives back MTL_RTDIR_GLASS_FRONT of the light that falls on it, a
 * twentieth, as a pane of glass does; at a slant more, by the fifth power
 * of how far the view leans (cosv is the cosine of the view and the glass's
 * normal), and all of it along the glass. strength is the setting: 1 is
 * that glass, 2 mirrors twice as much, never more than all. Nothing for a
 * view from behind, for a strength not above 0 and for what is no number.
 */
#define MTL_RTDIR_GLASS_FRONT 0.05f

/*
 * A wall in the glass: the mirror's ray finds the face's mean colour, which
 * is the mean of its picture's file, and the picture is drawn twice as
 * bright as its file (gl1_intensity 2, as the screens' own numbers take it:
 * mtl_gb_screen_lit).
 */
#define MTL_RTDIR_GLASS_WALL 2.0f

static inline float
mtl_rtdir_glass(float cosv, float strength)
{
	float lean, part;

	if (!(cosv > 0.0f) || !(strength > 0.0f))
	{
		return 0.0f;
	}

	lean = (cosv < 1.0f) ? (1.0f - cosv) : 0.0f;
	part = (MTL_RTDIR_GLASS_FRONT + (1.0f - MTL_RTDIR_GLASS_FRONT) * lean * lean * lean * lean * lean) * strength;
	return (part < 1.0f) ? part : 1.0f;
}

/*
 * One channel of what the trace writes for a pixel of the glass: the
 * channel c of the colour that the mirror's ray found, whose largest
 * channel is top, of which the glass gives back part. A colour here is an
 * amount of light, as everywhere in the engine (a wall's is its picture
 * times the light on it), and a pixel of the glass adds what it mirrors as
 * the root of light (mtl_gb_glass): so the mirrored colour is the root of
 * part times the light. A white thing from the front comes back as a
 * little over a fifth; a dim room keeps more of itself, as the eye that
 * looks into a black pane makes out what is dark there; and nothing comes
 * back brighter than it is, which no mirror does. The hue is the thing's:
 * every channel by the same factor. top is held to MTL_RTDIR_GLASS_TOP,
 * which a lamp in the glass may reach; 0 for what is no number.
 */
#define MTL_RTDIR_GLASS_TOP 2.0f

static inline float
mtl_rtdir_glass_light(float c, float top, float part)
{
	if (!(c > 0.0f) || !(top > 0.0f) || !(part > 0.0f))
	{
		return 0.0f;
	}

	if (top > MTL_RTDIR_GLASS_TOP)
	{
		c *= MTL_RTDIR_GLASS_TOP / top;
		top = MTL_RTDIR_GLASS_TOP;
	}

	c = (c < top) ? c : top;
	return (part >= top) ? c : c * MTL_SQRT(part / top);
}

/*
 * A model in the glass stands in the traced picture's light, which its row
 * in the frame's table does not have: that is the stock light, the
 * lightmap's under its feet (stock, one channel of it). traced is the
 * direct light that the trace finds where the ray met the model, as the
 * picture shows light, 0 to 1; room is what the room gives back there,
 * which the direct light lacks: MTL_RTDIR_GLASS_ROOM of the stock light's
 * grey (mtl_rtdir_glass_grey), the share that the returned light has in a
 * lit room, without the lightmap's warmth. The two together are never
 * less than MTL_RTDIR_GLASS_LEAST: the monitors stand in dark corners, where
 * a figure that is looked at is next to black, and a player is to find
 * themselves and a monster in the glass at first glance. That is no light
 * of the room's: it is the glass's own rule, and the page of TASK450 says
 * so. The factor that the model's colour in the glass is multiplied by: the
 * light wanted over the light it has, and 1 where nothing can be said (no
 * stock light, or a light that is no number).
 */
#define MTL_RTDIR_GLASS_ROOM 0.3f
#define MTL_RTDIR_GLASS_LEAST 0.5f
#define MTL_RTDIR_GLASS_BEFORE 8.0f   /* units before the model that its light is traced from */

static inline float
mtl_rtdir_glass_grey(float r, float g, float b)
{
	return MTL_RTDIR_GLASS_ROOM * (0.3f * r + 0.59f * g + 0.11f * b);
}

/* a row whose light is the model's own (a blast, a shell, a fullbright one: white or more) is not lit anew */
static inline int
mtl_rtdir_glass_lit(float r, float g, float b)
{
	return (r < 0.99f) || (g < 0.99f) || (b < 0.99f);
}

/*
 * The part that a model in the glass comes back with: MTL_RTDIR_GLASS_MODEL
 * times the room's, never more than all of it. At the setting 1 the room
 * has a twentieth from the front, which keeps a wall dim and the display's
 * black black, and a model comes back whole: as bright as it is, no more.
 * A larger part for everything (2, 3, 4 times) made the figures next to no
 * clearer, since a dim thing comes back whole from a fifth on, and laid a
 * stronger flat cast over the glass at a slant.
 */
#define MTL_RTDIR_GLASS_MODEL 20.0f

static inline float
mtl_rtdir_glass_model(float part)
{
	if (!(part > 0.0f))
	{
		return 0.0f;
	}

	part *= MTL_RTDIR_GLASS_MODEL;
	return (part < 1.0f) ? part : 1.0f;
}

static inline float
mtl_rtdir_glass_relit(float stock, float traced, float room)
{
	float want = traced + room;

	if (!(stock > 0.0f) || !(want >= 0.0f))
	{
		return 1.0f;
	}

	want = (want > MTL_RTDIR_GLASS_LEAST) ? want : MTL_RTDIR_GLASS_LEAST;
	want = (want < 1.0f) ? want : 1.0f;
	return want / ((stock > 1.0f / 256.0f) ? stock : (1.0f / 256.0f));
}

/*
 * TASK459: a model in metal, in a polished or wet floor (r_rt_mirror_models)
 * stands in the light that a model's pixel has in the room (rm_rtm_trace):
 * the traced light of its place, all of it, and gl1's floor for a model
 * under it (mtl_rtm_shade: a tenth in each channel where none is above a
 * tenth), with no least light of the mirror's own, which is the glass's
 * rule alone. stock is one channel of the light in the model's row, traced
 * the same channel of the traced light and top the largest of its three,
 * both as a stored light counts (1 is full). The factor for the model's
 * colour, and 1 where nothing can be said.
 */
#define MTL_RTDIR_MIRROR_FLOOR 0.1f

#define MTL_RTDIR_MIRROR_MOST 8.0f   /* a traced light that is no light of a room's is held to this */

static inline float
mtl_rtdir_mirror_relit(float stock, float traced, float top)
{
	float want;

	if (!(stock > 0.0f) || !(traced >= 0.0f) || !(top >= traced))
	{
		return 1.0f;
	}

	want = (top > MTL_RTDIR_MIRROR_FLOOR) ? traced : MTL_RTDIR_MIRROR_FLOOR;
	want = (want < MTL_RTDIR_MIRROR_MOST) ? want : MTL_RTDIR_MIRROR_MOST;
	stock = (stock > 1.0f / 256.0f) ? stock : (1.0f / 256.0f);
	return want / stock;
}

/*
 * What the room returns to a model in the water's mirror, where the one
 * light a model (below) has the direct light alone: a fifth of the stock
 * light's grey. The glass of a monitor takes three tenths. Measured in a
 * still pool of base1 (docs/runbook/TASK459.md): with three tenths a
 * soldier in a dark corner was 1.4 to 1.7 times as bright in the pool as
 * looked at, with a fifth 1.3 to 1.45 times; one under a lamp 0.9 to 1.1
 * and 0.8 to 0.9. The darker of the two was taken. The second round: lit
 * is the largest number of the model's direct light; where that is under
 * the floor of a tenth the room returns as much less, and nothing to a
 * model that no lamp reaches, which then stands at the floor, as one
 * that is looked at in the dark does. The stock light of a dark corner
 * was too bright for its room, and the image a quarter to a half so.
 */
#define MTL_RTDIR_MIRROR_ROOM 0.2f

static inline float
mtl_rtdir_mirror_room(float r, float g, float b, float lit)
{
	const float part = (lit >= MTL_RTDIR_MIRROR_FLOOR) ? 1.0f : ((lit > 0.0f) ? lit / MTL_RTDIR_MIRROR_FLOOR : 0.0f);

	return MTL_RTDIR_MIRROR_ROOM * (0.3f * r + 0.59f * g + 0.11f * b) * part;
}

/*
 * TASK459: one light for each model of the frame (rm_rtdir_relight), for a
 * mirror whose pass has no lights to trace: the water's. A table of words:
 * MTL_RELIT_HEAD of them (the frame's number, how many models), then
 * MTL_RELIT_STRIDE floats a model, at the index of its instance. From the
 * scene: its middle and how far its sides are from it, sideways and up and
 * down (0: no model there). From the kernel: the direct light on each of
 * its six sides (+x -x +y -y +z -z; red, green, blue), as a stored light
 * counts, and 1 once they are written.
 */
#define MTL_RELIT_HEAD 2u
#define MTL_RELIT_STRIDE 24u
#define MTL_RELIT_REACH 3u
#define MTL_RELIT_LIGHT 5u
#define MTL_RELIT_DONE 23u
#define MTL_RELIT_SIDES 6u

/* where model inst's floats start in a table whose head says frame have and n models, read for frame want; 0: it has none */
static inline unsigned
mtl_relit_at(unsigned have, unsigned n, unsigned want, unsigned inst)
{
	return ((have == want) && (inst < n)) ? MTL_RELIT_HEAD + inst * MTL_RELIT_STRIDE : 0u;
}

/* how much of side a's light a face that looks along the unit vector (x, y, z) has: the square of its part along that side; the six are 1 together */
static inline float
mtl_relit_side(unsigned a, float x, float y, float z)
{
	const float c = (a < 2u) ? x : ((a < 4u) ? y : z);
	const float s = (a & 1u) ? -c : c;

	return (s > 0.0f) ? s * s : 0.0f;
}

#endif
