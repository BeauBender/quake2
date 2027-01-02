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
 * The arithmetic of a wall's detail up close (TASK432), which the shaders
 * (rm_gbuf.metal, rm_rtdir_detail.metal) and the tests
 * (tests/unit/test_rm_detail.c, tests/metal/rm_rtdir_test.c) share. C99 and Metal alike, as
 * common/mtl_shader_math.h, which it needs first.
 *
 * =======================================================================
 */

#ifndef MTL_DETAIL_MATH_H
#define MTL_DETAIL_MATH_H

#define MTL_DETAIL_SIZE 512         /* the detail picture's side */
#define MTL_DETAIL_DENSITY 8.0f     /* its texels for each of the wall's, at r_detail_scale 1 */

/* the light of a bump over the light of the flat wall stays between these */
#define MTL_DETAIL_RATIO_MIN 0.35f
#define MTL_DETAIL_RATIO_MAX 1.9f

/* a lightmap has no direction: its slope over its light, times this many units, is the light's slant, at most the second */
#define MTL_DETAIL_REACH 64.0f
#define MTL_DETAIL_SLANT 0.8f

/*
 * A note for all of it: (x * a + b) * c, with constants, is written out as
 * x * (a * c) + b * c. Relaxed math joins the first by itself, and the Metal
 * compiler then marks the result as never a NaN (tests/check-ref-metal.sh
 * refuses that).
 */

/* a byte of the pictures (0 to 1 as the sampler gives it) as a number round 0: 128 is 0 */
static inline float
mtl_detail_signed(float v)
{
	return v * (255.0f / 127.0f) - 128.0f / 127.0f;
}

/* what the wall's colour is multiplied by: 1 where the picture is level, strength k */
static inline float
mtl_detail_color(float v, float k)
{
	const float f = 1.0f + (v * (127.5f / 127.0f) - 64.0f / 127.0f) * k;   /* half of mtl_detail_signed */

	return (f > 0.0f) ? f : 0.0f;
}

static inline float
mtl_detail_step(float a, float b, float x)
{
	const float t = mtl_clamp01((x - a) / (b - a));

	return t * t * (3.0f - 2.0f * t);
}

/* an integer's hash (the finalizer of MurmurHash3, public domain) */
static inline unsigned
mtl_detail_hash(unsigned h)
{
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return h;
}

/*
 * A panel's own number: which repeat of the wall's picture it is, and which
 * wall: its direction (each axis -8 to 8) and how far along that it stands.
 */
static inline unsigned
mtl_detail_panel(int u, int v, int nx, int ny, int nz, int dist)
{
	unsigned h = mtl_detail_hash((unsigned)u + 0x9e3779b9u);

	h = mtl_detail_hash(h ^ ((unsigned)v + 0x7f4a7c15u));
	h = mtl_detail_hash(h ^ (unsigned)((nx + 8) + (ny + 8) * 32 + (nz + 8) * 1024));
	return mtl_detail_hash(h ^ (unsigned)dist);
}

/*
 * A direction n in the world, back in the space of the model that the draw
 * turned: one axis of it, by that axis's column c of the turn. The turn is a
 * rotation alone, so its columns are the axes as they stand in the world.
 */
static inline float
mtl_detail_back(float cx, float cy, float cz, float nx, float ny, float nz)
{
	return cx * nx + cy * ny + cz * nz;
}

/*
 * The panel of a face with the direction x, y, z that stands dist along it,
 * both in the model's own space, so that a door keeps its panels as it
 * turns. Only along an axis is the distance sure to be the same whole number
 * all over the face, and only there does it count.
 */
static inline unsigned
mtl_detail_face(int u, int v, float x, float y, float z, float dist)
{
	const float ax = (x < 0.0f) ? -x : x, ay = (y < 0.0f) ? -y : y, az = (z < 0.0f) ? -z : z;
	const int straight = (ax > 0.9999f) || (ay > 0.9999f) || (az > 0.9999f);

	return mtl_detail_panel(u, v, (int)MTL_FLOOR(x * 8.0f + 0.5f), (int)MTL_FLOOR(y * 8.0f + 0.5f),
			(int)MTL_FLOOR(z * 8.0f + 0.5f), straight ? (int)MTL_FLOOR(dist + 0.5f) : 0);
}

/* the i-th number of a panel, 0 to 1 */
static inline float
mtl_detail_rand(unsigned panel, unsigned i)
{
	return (float)(mtl_detail_hash(panel + i * 0x9e3779b9u) >> 16) * (1.0f / 65535.0f);
}

/*
 * How rusty a place is, in the second picture's blue: 0 to 1 and a noise
 * that frays it. Rust is where it is above a half; a panel's own share moves
 * that: 0.3 nearly clean, -0.3 mostly rust. wide: over what it changes.
 */
#define MTL_DETAIL_FIELD(f) (((f) + 0.5f) * 0.5f)
#define MTL_DETAIL_FIELD_BACK(v) ((v) * 2.0f - 0.5f)
#define MTL_DETAIL_FIELD_SLOPE 4.0f    /* its slope, a texel, is kept times this */

static inline float
mtl_detail_rust(float f, float share, float wide)
{
	return mtl_detail_step(0.5f + share - wide, 0.5f + share + wide, f);
}

/*
 * TASK429: a rivet's head, forged by hand and worn since. Each rivet has its
 * own number, from its panel's and its place in the row, and all that is its
 * own comes from that: so it stays as it is on a wall and on a door.
 */
static inline unsigned
mtl_detail_rivet_own(unsigned panel, int i)
{
	return mtl_detail_hash(panel ^ ((unsigned)i * 0x27d4eb2du + 77u));
}

/* its state, by the first of its numbers, 0 to 1: each share ends at its line */
#define MTL_DETAIL_RIVET_GONE 0.04f     /* gone: the hole is left */
#define MTL_DETAIL_RIVET_FLAT 0.09f     /* worn flat: a low stub */
#define MTL_DETAIL_RIVET_RUSTY 0.30f    /* rusted over */
#define MTL_DETAIL_RIVET_WORN 0.50f     /* rubbed bright; the others are as they were forged */

#define MTL_DETAIL_RIVET_IS_GONE 0
#define MTL_DETAIL_RIVET_IS_FLAT 1
#define MTL_DETAIL_RIVET_IS_RUSTY 2
#define MTL_DETAIL_RIVET_IS_WORN 3
#define MTL_DETAIL_RIVET_IS_FORGED 4

static inline int
mtl_detail_rivet_state(unsigned own)
{
	const float s = mtl_detail_rand(own, 0);

	return (s < MTL_DETAIL_RIVET_GONE) ? MTL_DETAIL_RIVET_IS_GONE : (s < MTL_DETAIL_RIVET_FLAT) ? MTL_DETAIL_RIVET_IS_FLAT :
		(s < MTL_DETAIL_RIVET_RUSTY) ? MTL_DETAIL_RIVET_IS_RUSTY : (s < MTL_DETAIL_RIVET_WORN) ? MTL_DETAIL_RIVET_IS_WORN :
		MTL_DETAIL_RIVET_IS_FORGED;
}

#define MTL_DETAIL_RIVET_OUT 0.1f      /* the outline is no further than this from the circle, of the radius */
#define MTL_DETAIL_RIVET_STEEP 2.5f    /* and no lean of a head is more than this along x or y */
#define MTL_DETAIL_RIVET_MARKS 3       /* the hammer's marks on one */

typedef struct
{
	int state;
	float size;               /* its radius in units: 1.6, and 0.86 to 1.16 of that */
	float high;               /* the lean of its side at the foot, where it is steepest */
	float crown;              /* where the flat crown ends, of the way from the middle to the outline */
	float oval, lobes;        /* how far the outline leaves the circle, of the radius: twice round, and three times */
	float turn, turn3;        /* and where: an angle each */
	float chip, chip_turn;    /* a piece broken off: how far from the middle the break is, of the radius (4: none), and on which side */
	float lean_x, lean_y;     /* driven askew: the lean of the whole head */
} mtl_detail_rivet_t;

static inline mtl_detail_rivet_t
mtl_detail_rivet(unsigned own)
{
	mtl_detail_rivet_t r;
	int flat;

	r.state = mtl_detail_rivet_state(own);
	flat = r.state == MTL_DETAIL_RIVET_IS_FLAT;
	r.size = 1.38f + 0.48f * mtl_detail_rand(own, 4);
	r.high = flat ? 0.2f + 0.14f * mtl_detail_rand(own, 5) : 0.55f + 0.35f * mtl_detail_rand(own, 5);
	r.crown = flat ? 0.7f + 0.12f * mtl_detail_rand(own, 10) : 0.22f + 0.26f * mtl_detail_rand(own, 10);
	r.oval = 0.025f + 0.04f * mtl_detail_rand(own, 11);
	r.lobes = 0.034f * mtl_detail_rand(own, 12);
	r.turn = 6.2831853f * mtl_detail_rand(own, 13);
	r.turn3 = 6.2831853f * mtl_detail_rand(own, 14);
	r.chip = (!flat && (mtl_detail_rand(own, 15) < 0.13f)) ? 0.5f + 0.3f * mtl_detail_rand(own, 16) : 4.0f;
	r.chip_turn = 6.2831853f * mtl_detail_rand(own, 17);
	r.lean_x = 0.36f * mtl_detail_rand(own, 6) - 0.18f;
	r.lean_y = 0.36f * mtl_detail_rand(own, 7) - 0.18f;
	return r;
}

/* the outline's distance from the middle towards ux, uy (a unit), of the radius */
static inline float
mtl_detail_rivet_edge(mtl_detail_rivet_t r, float ux, float uy)
{
	const float a = ux * MTL_SIN(r.turn + 1.5707963f) + uy * MTL_SIN(r.turn);
	const float b = ux * MTL_SIN(r.turn3 + 1.5707963f) + uy * MTL_SIN(r.turn3);

	return 1.0f + r.oval * (2.0f * a * a - 1.0f) + r.lobes * (4.0f * b * b - 3.0f) * b;
}

/*
 * The lean of the head's side, outward, at way (0 its middle, 1 its
 * outline): a fifth of the foot's over the crown, then a shoulder that is
 * steepest at the foot. Summed over the way it is the head's height, of the
 * radius: two fifths at most, where TASK432's part of a ball had over a half.
 */
static inline float
mtl_detail_rivet_side(mtl_detail_rivet_t r, float way)
{
	const float t = mtl_clamp01((way - r.crown) / (1.0f - r.crown));

	return r.high * (0.2f * mtl_clamp01(way / r.crown) + t * (0.28f + 0.52f * t));
}

typedef struct
{
	float in;        /* how much of the place is the head: 1 on it, 0 off it */
	float way;       /* how far out the place is: 0 its middle, 1 its edge, more beyond */
	float sx, sy;    /* the head's lean there, outward along x and y */
	float crown;     /* how much of the place is the crown */
	float cut;       /* and how much the break of a chipped one */
} mtl_detail_head_t;

/*
 * The head at x, y from its middle, in radii. soft: half the width over
 * which its edge goes from on to off. A place far off, or one that is no
 * number, is off the head.
 */
static inline mtl_detail_head_t
mtl_detail_rivet_head(mtl_detail_rivet_t r, unsigned own, float x, float y, float soft)
{
	const float e = (soft > 0.02f) ? ((soft < 0.5f) ? soft : 0.5f) : 0.02f;
	const float d2 = x * x + y * y;
	const float marks = (r.state == MTL_DETAIL_RIVET_IS_FLAT) ? 0.35f : 1.0f;
	mtl_detail_head_t h;
	float d, k, ux, uy, bx, by, rad, over, m;
	int i;

	h.in = h.sx = h.sy = h.crown = h.cut = 0.0f;
	h.way = 8.0f;

	if (!(d2 < 64.0f))
	{
		return h;
	}

	d = MTL_SQRT(d2);
	k = (d > 1.0e-6f) ? 1.0f / d : 0.0f;
	ux = (d > 1.0e-6f) ? x * k : 1.0f;
	uy = y * k;
	rad = d / mtl_detail_rivet_edge(r, ux, uy);
	/* the break is a ragged line across the head: beyond it (over above 0) the piece is gone */
	bx = MTL_SIN(r.chip_turn + 1.5707963f);
	by = MTL_SIN(r.chip_turn);
	over = y * bx - x * by;
	over = x * bx + y * by - r.chip + 0.06f * MTL_SIN(5.0f * over + r.turn) + 0.04f * MTL_SIN(11.0f * over + r.turn3);
	h.way = (rad > 1.0f + over) ? rad : 1.0f + over;
	h.in = 1.0f - mtl_detail_step(1.0f - e, 1.0f + e, h.way);
	h.crown = 1.0f - mtl_detail_step(0.6f * r.crown, r.crown + 0.3f * (1.0f - r.crown), rad);
	h.cut = mtl_detail_step(-0.22f, -0.05f, over);
	m = mtl_detail_rivet_side(r, rad);
	/* the dome, and at the break a steep face that looks the way the piece went */
	h.sx = ux * m + h.cut * (1.4f * bx - ux * m) + r.lean_x;
	h.sy = uy * m + h.cut * (1.4f * by - uy * m) + r.lean_y;

	/*
	 * the hammer's marks: shallow flats, each leaning its own way, longer
	 * across its lean than along it and with no edge, so that none is a ring
	 */
	for (i = 0; i < MTL_DETAIL_RIVET_MARKS; i++)
	{
		const float mx = x + 0.45f - 0.9f * mtl_detail_rand(own, 20u + (unsigned)i);
		const float my = y + 0.45f - 0.9f * mtl_detail_rand(own, 23u + (unsigned)i);
		const float w = 0.35f + 0.3f * mtl_detail_rand(own, 26u + (unsigned)i);
		const float tx = 0.56f * mtl_detail_rand(own, 29u + (unsigned)i) - 0.28f;
		const float ty = 0.56f * mtl_detail_rand(own, 32u + (unsigned)i) - 0.28f;
		const float along = mx * tx + my * ty;
		const float f = marks * (1.0f - mtl_detail_step(0.15f * w, w, MTL_SQRT(mx * mx + my * my + 30.0f * along * along)));

		h.sx += f * tx;
		h.sy += f * ty;
	}

	return h;
}

/* how much is left of a detail whose texel is 1 / texels of a pixel: all up to 1, nothing from 4 on */
static inline float
mtl_detail_fade(float texels)
{
	const float f = 4.0f / 3.0f - texels * (1.0f / 3.0f);

	return (f > 0.0f) ? ((f < 1.0f) ? f : 1.0f) : 0.0f;
}

/* the strength at a place, 0.5 to 1.5, by the height v of the same picture read far larger: it hides the repeat */
static inline float
mtl_detail_patch(float v)
{
	return 0.5f + mtl_clamp01(v);
}

/*
 * The light of a bump over that of the flat wall, from the two cosines to
 * the light. Exactly 1 where they are equal; a light behind the wall (flat
 * not above 0) or a cosine that is no number changes nothing.
 */
static inline float
mtl_detail_ratio(float flat_nl, float bent_nl)
{
	const float r = 1.0f + (bent_nl - flat_nl) / flat_nl;

	if (!(flat_nl > 0.0f) || !(r > -1.0e9f))
	{
		return 1.0f;
	}

	return (r < MTL_DETAIL_RATIO_MIN) ? MTL_DETAIL_RATIO_MIN : (r > MTL_DETAIL_RATIO_MAX) ? MTL_DETAIL_RATIO_MAX : r;
}

/* the factor of a light's slant along the wall: len = lightmap's slope / its light, a unit */
static inline float
mtl_detail_slant(float len)
{
	const float s = len * MTL_DETAIL_REACH;

	return !(s > 0.0f) ? 0.0f : (s > MTL_DETAIL_SLANT) ? MTL_DETAIL_SLANT : s;
}

/*
 * TASK430: how a place shines, from its polish: 0 rust, 1 bare metal. A
 * highlight's width (the spread of a mirror ray too), how bright its middle
 * is against the dull light of the same lamp, and its fall from the middle:
 * nh is the cosine of the bump and the half-way direction. At most 1.
 */
static inline float
mtl_detail_rough(float polish)
{
	return 0.75f - 0.5f * mtl_clamp01(polish);
}

/* dull is how much of the faint shine that rust has too is there: mtl_detail_dull */
static inline float
mtl_detail_gain(float polish, float dull)
{
	const float p = mtl_clamp01(polish);

	return 0.15f * dull + 5.0f * p * p;
}

/*
 * The faint shine by the distance: whole until the polish has half faded
 * (fade, which is mtl_detail_fade's), then less, and none where nothing of
 * the detail's shapes is left. The wall is then the stock picture.
 */
static inline float
mtl_detail_dull(float fade)
{
	return mtl_clamp01(2.0f * fade);
}

/*
 * Ray traced: whether a pixel packs nothing and so is a wall without detail
 * to the trace. A polish of 0 alone is near rust as well, which shines
 * faintly. By chance (scatter, 0 to less than 1) for a share 1 - dull of the
 * pixels without polish: none close up, all far away.
 */
static inline int
mtl_detail_plain(int level, float dull, float scatter)
{
	return (level == 0) && !(scatter < dull);
}

static inline float
mtl_detail_gloss(float nh, float polish)
{
	const float a = mtl_detail_rough(polish), a2 = a * a * a * a, c = mtl_clamp01(nh);
	const float g = a2 / (c * c * (a2 - 1.0f) + 1.0f);

	return g * g;
}

/*
 * Ray traced: one axis of a bump's tilt (the tangent, -1 to 1) in the alpha
 * of a G-buffer attachment of 8 bits, with one bit of the place's polish
 * (TASK430), which has two of them in its two alphas. 4 to 253 of 255, 128
 * and 129 level. 0 and 255 are what a wall without detail has there.
 */
static inline float
mtl_detail_pack(float t, int bit)
{
	const float v = (t > -1.0f) ? ((t < 1.0f) ? t : 1.0f) : -1.0f;

	return (128.0f + 2.0f * MTL_FLOOR(v * 62.0f + 0.5f) + (bit ? 1.0f : 0.0f)) / 255.0f;
}

static inline int
mtl_detail_packed(float a)
{
	const float c = a * 255.0f;

	return (c > 0.5f) && (c < 254.5f);
}

static inline float
mtl_detail_unpack(float a)
{
	return MTL_FLOOR(a * 127.5f + 0.25f) / 62.0f - 64.0f / 62.0f;
}

/* a direction: Metal's own with its own arithmetic, so that the tilt is the same there to the last bit as written out */
#ifdef __METAL_VERSION__
typedef float3 mtl_detail_v3;

#define MTL_DETAIL_V3(x, y, z) float3((x), (y), (z))
#define MTL_DETAIL_DOT(a, b) dot((a), (b))
#define MTL_DETAIL_CROSS(a, b) cross((a), (b))
#define MTL_DETAIL_UNIT(a) normalize(a)
#define MTL_DETAIL_LEAN(n, s, a, t, b) ((n) + (s) * (a) + (t) * (b))
#else
typedef struct
{
	float x, y, z;
} mtl_detail_v3;

static inline mtl_detail_v3
mtl_detail_v3_of(float x, float y, float z)
{
	mtl_detail_v3 v;

	v.x = x;
	v.y = y;
	v.z = z;
	return v;
}

static inline float
mtl_detail_dot_of(mtl_detail_v3 a, mtl_detail_v3 b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline mtl_detail_v3
mtl_detail_unit_of(mtl_detail_v3 a)
{
	const float k = 1.0f / MTL_SQRT(mtl_detail_dot_of(a, a));

	return mtl_detail_v3_of(a.x * k, a.y * k, a.z * k);
}

#define MTL_DETAIL_V3(x, y, z) mtl_detail_v3_of((x), (y), (z))
#define MTL_DETAIL_DOT(a, b) mtl_detail_dot_of((a), (b))
#define MTL_DETAIL_CROSS(a, b) \
	mtl_detail_v3_of((a).y * (b).z - (a).z * (b).y, (a).z * (b).x - (a).x * (b).z, (a).x * (b).y - (a).y * (b).x)
#define MTL_DETAIL_UNIT(a) mtl_detail_unit_of(a)
#define MTL_DETAIL_LEAN(n, s, a, t, b) mtl_detail_v3_of((n).x + (s) * (a).x + (t) * (b).x, \
	(n).y + (s) * (a).y + (t) * (b).y, (n).z + (s) * (a).z + (t) * (b).z)
#endif

/*
 * The first of the two axes along a wall of direction n (a unit) for which a
 * tilt is packed: across the way up, or across x where the wall itself looks
 * up or down. The second is n cross the first. The raster packs along them
 * and the trace reads along them, in the world.
 */
static inline mtl_detail_v3
mtl_detail_axis(mtl_detail_v3 n)
{
	const mtl_detail_v3 up = ((n.z < 0.9f) && (n.z > -0.9f)) ? MTL_DETAIL_V3(0.0f, 0.0f, 1.0f) : MTL_DETAIL_V3(1.0f, 0.0f, 0.0f);

	return MTL_DETAIL_UNIT(MTL_DETAIL_CROSS(up, n));
}

/*
 * TASK430: what the trace is told in the shine's place when no wall of the view packed a tilt: the lightmap's alpha is
 * then the map's own, and no code. mtl_detail_told: whether the two alphas are codes.
 */
#define MTL_DETAIL_UNTOLD -1.0f

static inline int
mtl_detail_told(float shine)
{
	return shine >= 0.0f;
}

/* the tilt of the bump b (a unit) on the wall n along one of its axes: what mtl_detail_pack takes */
static inline float
mtl_detail_tilt(mtl_detail_v3 n, mtl_detail_v3 b, int second)
{
	const mtl_detail_v3 first = mtl_detail_axis(n), a = second ? MTL_DETAIL_CROSS(n, first) : first;
	const float up = MTL_DETAIL_DOT(b, n);

	return MTL_DETAIL_DOT(b, a) / ((up > 0.1f) ? up : 0.1f);
}

/* and back: the bump on the wall n from the two alphas, n itself where there is none */
static inline mtl_detail_v3
mtl_detail_untilt(mtl_detail_v3 n, float first, float second)
{
	const mtl_detail_v3 a = mtl_detail_axis(n), b = MTL_DETAIL_CROSS(n, a);

	return mtl_detail_packed(second) ?
		MTL_DETAIL_UNIT(MTL_DETAIL_LEAN(n, mtl_detail_unpack(first), a, mtl_detail_unpack(second), b)) : n;
}

/* the bit beside it */
static inline int
mtl_detail_bit(float a)
{
	const float c = MTL_FLOOR(a * 255.0f + 0.5f);

	return c - 2.0f * MTL_FLOOR(c * 0.5f) > 0.5f;
}

#endif
