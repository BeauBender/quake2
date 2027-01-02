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
 * Water and glass bend what is behind them (r_refract, TASK439,
 * docs/runbook/TASK439.md): the arithmetic that the two fragment
 * functions of the see-through faces (rm_shaders.metal, rm_rtwater.metal),
 * the renderer and tests/metal/rm_refract_test.c share. Where behind a
 * surface a pixel looks is a rule of the surface's tilt, the depth behind
 * it and the view: Snell's bend of the view's direction, times the depth
 * up to a limit; and a place that lies in front of the surface is never
 * taken. Plain C99 and Metal Shading Language alike in its first part; the
 * second part is Metal alone, the one walk both fragment functions make.
 *
 * =======================================================================
 */

#ifndef MTL_REFRACT_MATH_H
#define MTL_REFRACT_MATH_H

#include "mtl_shader_math.h"   /* MTL_SQRT */
#include "mtl_rtt_math.h"      /* mtl_rtt_finite: a test for a number that relaxed math keeps */

#ifdef __METAL_VERSION__
#define MTL_RFR_SIN sin
#define MTL_RFR_EXP exp
#else
#include <math.h>
#define MTL_RFR_SIN sinf
#define MTL_RFR_EXP expf
#endif

/* what a see-through draw is (rmb_dyn_t.refract) */
#define MTL_RFR_NONE 0
#define MTL_RFR_GLASS 1    /* a pane: a fixed thickness, its own plane */
#define MTL_RFR_WATER 2    /* water: as deep as what lies behind it, tilted by its own warp */
#define MTL_RFR_FLOW 3     /* water whose picture flows: the tilt flows with it */
#define MTL_RFR_KINDS 4

/* the ratio of the two sides' indices of refraction, the eye's side over the far side */
#define MTL_RFR_ETA_WATER 0.75f
#define MTL_RFR_ETA_GLASS 0.6667f

/* a pane's thickness in units */
#define MTL_RFR_PANE 10.0f

/* the depth behind a surface, in units, past which the shift grows no more */
#define MTL_RFR_REACH 56.0f

/* the most a pixel looks aside, as a share of the view's height */
#define MTL_RFR_SCREEN 0.06f

/*
 * the strip along each border of the view in which the bend fades to nothing, as so many times the most it looks
 * aside: the picture is drawn 1 / (1 - 1.5 / this) times as wide there at most
 */
#define MTL_RFR_BORDER 6.0f

/* how far the water's own warp tilts its surface; and what the second, finer wave adds to the first */
#define MTL_RFR_TILT 0.11f
#define MTL_RFR_FINE 0.45f

/* the tilt alone, as a length in units, that moves the picture where the eye is under the water */
#define MTL_RFR_BELOW 22.0f

/* a place counts as behind the surface from this many units behind its plane */
#define MTL_RFR_EDGE 0.5f

/* the depth in units at which water has taken 63 % of the way to its deepest */
#define MTL_RFR_DEEP 190.0f

/*
 * The share of its own colour that water has over what is behind it: at
 * the surface this much of the face's alpha, so the rim of a pool is
 * clear; in the deepest water this share; and how dark its colour is there
 */
#define MTL_RFR_CLEAR 0.45f
#define MTL_RFR_FULL 0.9f
#define MTL_RFR_DARK 0.35f

/* what water mirrors seen from straight above, whatever it mirrors */
#define MTL_RFR_F0 0.12f

/*
 * What shines is seen from every angle: where what is mirrored is as light
 * as MTL_RFR_SHINE_HI or lighter the mirror's share is never less than
 * MTL_RFR_SHINE, and that floor falls to MTL_RFR_F0 at MTL_RFR_SHINE_LO
 */
#define MTL_RFR_SHINE 0.26f
#define MTL_RFR_SHINE_LO 0.15f
#define MTL_RFR_SHINE_HI 0.5f

/* how far the waves move the mirror's picture: the tilt times this many units */
#define MTL_RFR_GLINT 16.0f

/* the depth under the surface, in units, from which the bend is whole: above it it fades to nothing at the rim */
#define MTL_RFR_SHALLOW 12.0f

/* the face's own colour keeps its stock share and light where it is this light and lighter: the foam of the water's picture */
#define MTL_RFR_FOAM_LO 0.2f
#define MTL_RFR_FOAM_HI 0.5f

/* the units a second that a flowing picture moves (rm_flow_scroll: 64 texels in 2 seconds) */
#define MTL_RFR_FLOW_SPEED 32.0f

typedef struct
{
	float x, y, z;
} mtl_rfr_v3_t;

static inline mtl_rfr_v3_t
mtl_rfr_v3(float x, float y, float z)
{
	mtl_rfr_v3_t v;

	v.x = x;
	v.y = y;
	v.z = z;
	return v;
}

static inline float
mtl_rfr_dot(mtl_rfr_v3_t a, mtl_rfr_v3_t b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

/* a + s b */
static inline mtl_rfr_v3_t
mtl_rfr_mad(mtl_rfr_v3_t a, float s, mtl_rfr_v3_t b)
{
	return mtl_rfr_v3(a.x + s * b.x, a.y + s * b.y, a.z + s * b.z);
}

/* 1 when every part of v is a number with an end */
static inline int
mtl_rfr_ok(mtl_rfr_v3_t v)
{
	return mtl_rtt_finite(v.x) && mtl_rtt_finite(v.y) && mtl_rtt_finite(v.z);
}

/* v at unit length; v itself when it has none */
static inline mtl_rfr_v3_t
mtl_rfr_unit(mtl_rfr_v3_t v)
{
	const float l = MTL_SQRT(mtl_rfr_dot(v, v));

	return (l > 0.0f) ? mtl_rfr_v3(v.x / l, v.y / l, v.z / l) : v;
}

/*
 * r_refract as the renderer takes it: on with a number other than 0, and
 * only where look is set, which is Ray traced, and Enhanced however it is
 * written (R_BloomLook's answer).
 */
static inline int
mtl_rfr_on(int look, float value)
{
	return look && mtl_rtt_finite(value) && (value != 0.0f);
}

/*
 * Snell's bend: what the refracted direction differs by from the unit
 * direction i of the view (eye to surface), at a surface of unit normal n
 * that faces the eye (i . n < 0), for eta, the ratio of the indices. None,
 * (0, 0, 0), straight through the surface (i = -n); none too where the
 * surface faces away, where all the light is thrown back (past the
 * critical angle, eta above 1), and for a value that is not a number.
 */
static inline mtl_rfr_v3_t
mtl_rfr_bend(mtl_rfr_v3_t i, mtl_rfr_v3_t n, float eta)
{
	const float c = -mtl_rfr_dot(i, n);
	const float k = 1.0f - eta * eta * (1.0f - c * c);
	mtl_rfr_v3_t r;

	if (!mtl_rfr_ok(i) || !mtl_rfr_ok(n) || !mtl_rtt_finite(eta) || !(eta > 0.0f) || !(c > 0.0f) || !(k > 0.0f))
	{
		return mtl_rfr_v3(0.0f, 0.0f, 0.0f);
	}

	r = mtl_rfr_mad(mtl_rfr_v3(eta * i.x, eta * i.y, eta * i.z), eta * c - MTL_SQRT(k), n);
	return mtl_rfr_v3(r.x - i.x, r.y - i.y, r.z - i.z);
}

/* the depth behind the surface that the shift counts: depth up to limit, and 0 for none, a negative one or no number */
static inline float
mtl_rfr_reach(float depth, float limit)
{
	if (!(depth > 0.0f) || !(limit > 0.0f))
	{
		return 0.0f;
	}

	return (depth < limit) ? depth : limit;
}

/*
 * The rule: how far aside of the place straight behind the surface a
 * pixel looks, in the units of the world: the bend times the depth behind
 * the surface, which stops growing at limit. Water is as deep as what lies
 * behind it; a pane of glass has a fixed thickness for its depth.
 */
static inline mtl_rfr_v3_t
mtl_rfr_shift(mtl_rfr_v3_t i, mtl_rfr_v3_t n, float eta, float depth, float limit)
{
	const mtl_rfr_v3_t b = mtl_rfr_bend(i, n, eta);
	const float r = mtl_rfr_reach(depth, limit);

	return mtl_rfr_v3(b.x * r, b.y * r, b.z * r);
}

/*
 * Whether the shifted place is taken. side is how far what the picture
 * shows there lies in front of the surface's plane, in units (below 0:
 * behind it). Only a place behind the surface is taken; for one in front
 * (a railing before a pool, a monster that stands in it, the weapon in the
 * hand) and for no number the pixel keeps the place straight behind it.
 */
static inline int
mtl_rfr_take(float side)
{
	return side < -MTL_RFR_EDGE;
}

/* v held to 0..1; no number is 0 */
static inline float
mtl_rfr_01(float v)
{
	return !(v > 0.0f) ? 0.0f : ((v < 1.0f) ? v : 1.0f);
}

/*
 * How much of the bend a pixel at at has along one axis of the view, lo to
 * hi: nothing in the first and the last row, all of it from width inside
 * them on, and between the two it rises softly. So the picture looks no
 * further than its border and is not cut off there, where every row that
 * wants to look past the last one would show that one.
 */
static inline float
mtl_rfr_border(float at, float lo, float hi, float width)
{
	const float k = mtl_rfr_01(((at - lo < hi - at) ? at - lo : hi - at) / width);

	return k * k * (3.0f - 2.0f * k);
}

/*
 * A pixel coordinate of the shifted place: within most of at, and less
 * toward the view's borders lo and hi (mtl_rfr_border), which it never
 * passes, since MTL_RFR_BORDER is above 1.125; at itself for no number.
 */
static inline float
mtl_rfr_pixel(float at, float to, float most, float lo, float hi)
{
	float d = to - at;

	if (!mtl_rtt_finite(d) || !mtl_rtt_finite(at))
	{
		return at;
	}

	d = (d > most) ? most : ((d < -most) ? -most : d);
	return at + d * mtl_rfr_border(at, lo, hi, MTL_RFR_BORDER * most);
}

/*
 * The water's own warp at a place, -1 to 1: gl1's turbulence is the sine
 * of an eighth of the coordinate across plus the time (its table is
 * that sine times 8), and a second, finer wave that is not in step with
 * it, so that the floor of a pool does not swing like a flag.
 */
static inline float
mtl_rfr_wave(float across, float along, float time)
{
	return (MTL_RFR_SIN(across * 0.125f + time) +
		MTL_RFR_FINE * MTL_RFR_SIN(across * 0.29f + along * 0.17f - time * 1.7f)) / (1.0f + MTL_RFR_FINE);
}

/* the flat unit normal n tilted by amp along the two unit directions s and t of its plane, ps along s and pt along t */
static inline mtl_rfr_v3_t
mtl_rfr_tilt(mtl_rfr_v3_t n, mtl_rfr_v3_t s, mtl_rfr_v3_t t, float ps, float pt, float amp)
{
	if (!(amp > 0.0f) || !mtl_rtt_finite(ps) || !mtl_rtt_finite(pt))
	{
		return n;
	}

	return mtl_rfr_unit(mtl_rfr_mad(mtl_rfr_mad(n, amp * ps, s), amp * pt, t));
}

/* how much of the way to its deepest water of this depth before the place has gone: 0 at the surface, towards 1 */
static inline float
mtl_rfr_absorb(float depth)
{
	if (!(depth > 0.0f))
	{
		return 0.0f;
	}

	return 1.0f - MTL_RFR_EXP(-depth / MTL_RFR_DEEP);
}

/*
 * The share of the water's own colour over what is behind it: a part of
 * the face's alpha at the surface (MTL_RFR_CLEAR), more with the depth,
 * MTL_RFR_FULL in the deepest; a face that has more than that keeps it.
 */
static inline float
mtl_rfr_alpha(float alpha, float absorb)
{
	const float a = alpha * MTL_RFR_CLEAR;

	return (alpha < MTL_RFR_FULL) ? a + (MTL_RFR_FULL - a) * absorb : alpha;
}

/* how bright the water's own colour is: as the face has it at the surface, dark in the depth */
static inline float
mtl_rfr_dim(float absorb)
{
	return 1.0f - (1.0f - MTL_RFR_DARK) * absorb;
}

/* how light a colour is, 0 to 1 */
static inline float
mtl_rfr_luma(float r, float g, float b)
{
	return mtl_rfr_01(0.299f * r + 0.587f * g + 0.114f * b);
}

/*
 * How much of the bend is left by the depth under the surface: nothing at
 * the rim, all of it from MTL_RFR_SHALLOW units down, smooth between. So
 * the place where shallow water meets a wall does not tear.
 */
static inline float
mtl_rfr_shallow(float under)
{
	const float k = mtl_rfr_01(under / MTL_RFR_SHALLOW);

	return k * k * (3.0f - 2.0f * k);
}

/*
 * How much of its stock share and light the face's own colour keeps by
 * how light it is: the foam of the water's picture all, 1, the dark
 * water between it none, 0.
 */
static inline float
mtl_rfr_foam(float luma)
{
	return mtl_rfr_01((luma - MTL_RFR_FOAM_LO) / (MTL_RFR_FOAM_HI - MTL_RFR_FOAM_LO));
}

/*
 * How much of its stock face the water keeps by the angle: none seen from
 * above, where the rim of a pool is clear and the depth is dark, all of it
 * at a slant, where water shows its own face, its foam and what it mirrors
 * as the stock water does. cosi as mtl_rfr_mirror's; 1 less the cosine is
 * MTL_RFR_VEIL_LO where the stock face begins and MTL_RFR_VEIL_HI where it
 * is whole. No number keeps none.
 */
#define MTL_RFR_VEIL_LO 0.1f
#define MTL_RFR_VEIL_HI 0.5f

static inline float
mtl_rfr_veil(float cosi)
{
	const float k = mtl_rfr_01((1.0f - mtl_rfr_01(cosi) - MTL_RFR_VEIL_LO) / (MTL_RFR_VEIL_HI - MTL_RFR_VEIL_LO));

	return !(cosi >= 0.0f) ? ((cosi < 0.0f) ? 1.0f : 0.0f) : k * k * (3.0f - 2.0f * k);
}

/*
 * The share of the pixel that the water's own face takes, seen from above
 * the surface: by the depth (mtl_rfr_alpha), its foam never less than the
 * stock share alpha, and at a slant (veil 1) the stock share itself
 */
static inline float
mtl_rfr_share(float alpha, float absorb, float foam, float veil)
{
	const float thin = mtl_rfr_alpha(alpha, absorb);
	const float own = thin + (((alpha > thin) ? alpha : thin) - thin) * foam;

	return own + (alpha - own) * veil;
}

/* and the light of its own colour: what the depth leaves it (mtl_rfr_dim), all of it for its foam and at a slant */
static inline float
mtl_rfr_light(float absorb, float foam, float veil)
{
	const float dim = mtl_rfr_dim(absorb);
	const float own = dim + (1.0f - dim) * foam;

	return own + (1.0f - own) * veil;
}

/*
 * The mirror's share where what is mirrored is as light as luma: the
 * share by the angle, and never less than the floor that its light asks
 * for, so that a lamp or a lit sign stands in the water seen from
 * straight above too.
 */
static inline float
mtl_rfr_glint(float share, float luma)
{
	const float k = mtl_rfr_01((luma - MTL_RFR_SHINE_LO) / (MTL_RFR_SHINE_HI - MTL_RFR_SHINE_LO));
	const float low = MTL_RFR_F0 + (MTL_RFR_SHINE - MTL_RFR_F0) * k;

	return !(share > low) ? low : ((share < 1.0f) ? share : 1.0f);
}

/*
 * How much water mirrors by the angle: cosi is the cosine between the
 * view and the surface's normal, 1 from straight above, where it mirrors
 * little (MTL_RFR_F0) and the bottom is seen, 0 along the surface, where it
 * mirrors all. Schlick's curve with the third power in place of the
 * fifth: the lamps of a room show on its pool from the other side of it,
 * not only at its far rim. No number mirrors nothing.
 */
static inline float
mtl_rfr_mirror(float cosi)
{
	float m;

	if (!(cosi >= 0.0f))
	{
		return (cosi < 0.0f) ? 1.0f : 0.0f;
	}

	m = (cosi < 1.0f) ? 1.0f - cosi : 0.0f;
	return MTL_RFR_F0 + (1.0f - MTL_RFR_F0) * m * m * m;
}

#ifdef __METAL_VERSION__

/* rm_refract_view_t (header/rmb.h): what a view's see-through faces read, and in set[0] the draw's kind */
struct mtl_rfr_view
{
	float4x4 inv;      /* GL clip coordinates to the world */
	float4x4 mvp;      /* the world to GL clip coordinates */
	float4 eye;        /* the eye; w: the time in seconds */
	float4 rect;       /* the view's rectangle in the target's pixels: x, y, width, height */
	float4 set;        /* x: MTL_RFR_GLASS, _WATER or _FLOW; y: 1 with the eye under water; z: 1 where water mirrors by the angle */
};

static_assert(sizeof(mtl_rfr_view) == 176, "rm_refract_view_t's 176 bytes");

/*
 * What a see-through fragment shows: the colour to write, the cosine of
 * the view on its tilted surface, and the pixel that the waves move the
 * mirror's picture to (the fragment's own for glass and from below)
 */
struct mtl_rfr_seen
{
	float3 rgb;
	float cosi;
	float2 mirror;
};

/* the place in the world of pixel px at depth d of the view */
static inline float3
mtl_rfr_world(constant mtl_rfr_view &v, float2 px, float d)
{
	const float4 w = v.inv * float4((px.x - v.rect.x) / v.rect.z * 2.0f - 1.0f,
			1.0f - (px.y - v.rect.y) / v.rect.w * 2.0f, 2.0f * d - 1.0f, 1.0f);

	return w.xyz / w.w;
}

/* the pixel of the view that shows the place w of the world */
static inline float2
mtl_rfr_at(constant mtl_rfr_view &v, float3 w)
{
	const float4 c = v.mvp * float4(w, 1.0f);

	return float2(v.rect.x + (c.x / c.w * 0.5f + 0.5f) * v.rect.z, v.rect.y + (0.5f - c.y / c.w * 0.5f) * v.rect.w);
}

static inline mtl_rfr_v3_t
mtl_rfr_c(float3 v)
{
	return mtl_rfr_v3(v.x, v.y, v.z);
}

static inline float3
mtl_rfr_m(mtl_rfr_v3_t v)
{
	return float3(v.x, v.y, v.z);
}

/*
 * The one walk of a see-through fragment at frag (its [[position]]) whose
 * stock colour is c (the texel times the colour, alpha the face's): where
 * behind the surface the pixel looks (mtl_rfr_shift), whether that place
 * is taken (mtl_rfr_take), and the colour over it. dst is the picture as
 * it stands at the pixel, which holds the see-through faces behind this
 * one; scene and zcopy are the picture and its depth from before any of
 * them. What the bend changes in scene is added to dst, so a face behind
 * this one stays in the picture, and a fragment that shifts nothing is the
 * stock blend of c over dst.
 */
static inline mtl_rfr_seen
mtl_rfr_look(constant mtl_rfr_view &v, float4 frag, float4 c, float3 dst, texture2d<float> scene, depth2d<float> zcopy)
{
	constexpr sampler lin(coord::pixel, address::clamp_to_edge, filter::linear);
	const int kind = int(v.set.x);
	const bool water = (kind == MTL_RFR_WATER) || (kind == MTL_RFR_FLOW);
	const bool below = v.set.y > 0.5f;
	const float2 lo = v.rect.xy + 0.5f, hi = v.rect.xy + v.rect.zw - 0.5f;
	const float3 w = mtl_rfr_world(v, frag.xy, frag.z);
	const float3 i = normalize(w - v.eye.xyz);
	const float3 s0 = mtl_rfr_world(v, frag.xy, zcopy.read(uint2(frag.xy)));
	float3 ng = normalize(cross(dfdx(w), dfdy(w)));
	float3 n, d, at = s0;
	float2 q = frag.xy;
	float depth = distance(s0, w);
	mtl_rfr_seen o;

	ng = (dot(ng, i) > 0.0f) ? -ng : ng;
	n = ng;

	if (water)
	{
		/* the two directions of the plane that the warp runs along: the world's axes that lie nearest in it */
		const float3 a = abs(ng);
		const float3 sa = ((a.x > a.y) && (a.x > a.z)) ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
		const float3 ta = ((a.z >= a.x) && (a.z >= a.y)) ? float3(0.0f, -1.0f, 0.0f) : float3(0.0f, 0.0f, -1.0f);
		const float3 s = normalize(sa - dot(sa, ng) * ng), t = normalize(ta - dot(ta, ng) * ng);
		const float flow = (kind == MTL_RFR_FLOW) ? MTL_RFR_FLOW_SPEED * v.eye.w : 0.0f;
		const float os = dot(w, sa) - flow, ot = dot(w, ta);

		/* at a slant the waves bend less: far water, where many of them fall into few pixels, lies calm and does not fray */
		n = mtl_rfr_m(mtl_rfr_tilt(mtl_rfr_c(ng), mtl_rfr_c(s), mtl_rfr_c(t), mtl_rfr_wave(ot, os, v.eye.w),
				mtl_rfr_wave(os, ot, v.eye.w), MTL_RFR_TILT * mtl_rfr_01(-dot(i, ng))));
	}

	if (water && below)
	{
		/* from below the tilt alone moves what is above the water: no bend of the still surface, which past the critical angle has none */
		d = (ng - n) * mtl_rfr_reach(MTL_RFR_BELOW, MTL_RFR_REACH);
	}
	else
	{
		d = mtl_rfr_m(mtl_rfr_shift(mtl_rfr_c(i), mtl_rfr_c(n), water ? MTL_RFR_ETA_WATER : MTL_RFR_ETA_GLASS,
				water ? depth : MTL_RFR_PANE, MTL_RFR_REACH));

		if (water)
		{
			/* where the water is shallow the bend fades to nothing: the rim, and a stream's end at a wall */
			d *= mtl_rfr_shallow(-dot(s0 - w, ng));
		}
	}

	if (dot(d, d) > 0.0f)
	{
		const float2 to = frag.xy + (mtl_rfr_at(v, s0 + d) - mtl_rfr_at(v, s0));
		const float most = MTL_RFR_SCREEN * v.rect.w;
		const float2 p = float2(mtl_rfr_pixel(frag.x, to.x, most, lo.x, hi.x), mtl_rfr_pixel(frag.y, to.y, most, lo.y, hi.y));
		/* the nearest of the four pixels that the picture is read from there: none of them may lie in front */
		const float4 z4 = zcopy.gather(lin, p);
		const float3 x = mtl_rfr_world(v, p, min(min(z4.x, z4.y), min(z4.z, z4.w)));

		if (mtl_rfr_take(dot(ng, x - w)))
		{
			q = p;
			at = x;
		}
	}

	{
		/* what the bend changes in the picture from before the see-through faces, added to the picture as it stands */
		const float3 bent = (q.x == frag.x) && (q.y == frag.y) ? dst :
				max(dst + scene.sample(lin, q).rgb - scene.read(uint2(frag.xy)).rgb, 0.0f);
		/* water takes light and colour away with its depth; seen from below, and glass, keep the face's alpha */
		/*
		 * the depth of the straight view, not of the bent one: what the depth takes lies still while the picture moves
		 * under it, and the line between shallow and deep water does not fray
		 */
		const float ab = (water && !below) ? mtl_rfr_absorb(depth) : 0.0f;
		/* the foam of the water's picture keeps the share and the light that the stock water gives it, and so does all of the face at a slant */
		const float foam = mtl_rfr_foam(mtl_rfr_luma(c.r, c.g, c.b));
		const float veil = mtl_rfr_veil(-dot(i, ng));
		const float al = (water && !below) ? mtl_rfr_share(c.a, ab, foam, veil) : c.a;
		const float li = (water && !below) ? mtl_rfr_light(ab, foam, veil) : 1.0f;

		o.rgb = c.rgb * (li * al) + bent * (1.0f - al);
		o.cosi = -dot(i, n);
		o.mirror = frag.xy;

		if (water && !below)
		{
			/* the waves move the mirror's picture too */
			const float2 to = frag.xy + (mtl_rfr_at(v, w + (n - ng) * MTL_RFR_GLINT) - mtl_rfr_at(v, w));
			const float most = MTL_RFR_SCREEN * v.rect.w;

			o.mirror = float2(mtl_rfr_pixel(frag.x, to.x, most, lo.x, hi.x), mtl_rfr_pixel(frag.y, to.y, most, lo.y, hi.y));
		}
	}

	return o;
}

#endif

#endif
