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
 * TASK442: what a ray finds where it meets a model. The frame's table
 * (rmb_rt.m writes it, rm_rtscene.c says what stands in it) has a row for
 * each instance of the frame's structure, in the structure's order: where
 * its model's triangles have their places in the skin, which of the
 * frame's skins it wears, its light and how solid it is. mtl_rthit_at
 * reads it for a hit, and rm_rthit_color (Metal alone, at the end) makes
 * the colour: the skin's texel there times the light. The mirror on metal
 * (rm_rtdir.metal) and the water (rm_rtwater.metal) call that one
 * function. Plain C99 and Metal Shading Language alike; the host test is
 * tests/metal/rm_mirror_test.c.
 *
 * The table, in 32-bit words:
 *
 *   0  its rows
 *   1  all its words, these two counted
 *   2  the rows, MTL_RTHIT_ROW words each:
 *        0  where its model's triangles start, in words from the table's
 *           start; 0 for an instance it knows nothing of (the world, a
 *           door, a model without a skin)
 *        1  how many triangles
 *        2  its skin, a place below MTL_RTHIT_SKINS among the frame's
 *        3  its light: red in the low 16 bits, green above, each times
 *           MTL_RTHIT_LIGHT_ONE
 *        4  blue likewise in the low 16 bits; above, how solid it is,
 *           65535 for all of it
 *   then the triangles, MTL_RTHIT_TRI words each: a corner a word, its s
 *   in the low 16 bits and its t above, 0 to 65535 across the skin
 *
 * Nothing is read before its place is checked against the two counts, and
 * the counts against MTL_RTHIT_MAX_WORDS; a table of no rows (the setting
 * off) knows nothing of any hit.
 *
 * =======================================================================
 */

#ifndef MTL_RTHIT_MATH_H
#define MTL_RTHIT_MATH_H

#define MTL_RTHIT_SKINS 128u             /* the skins a frame's table can name */
#define MTL_RTHIT_HEAD 2u
#define MTL_RTHIT_ROW 5u
#define MTL_RTHIT_TRI 3u
#define MTL_RTHIT_MAX_WORDS (1u << 22)   /* the most a table can say it has: 16 MB */
#define MTL_RTHIT_LIGHT_ONE 256.0f       /* a light of 1 in its 16 bits: up to 255.99 */
#define MTL_RTHIT_SOLID 0.98f            /* from here on nothing behind a model counts */

#ifdef __METAL_VERSION__
#define MTL_RTHIT_WORDS device const uint *
#else
#define MTL_RTHIT_WORDS const unsigned *
#endif

/* a hit in the table: known 0 when the table says nothing of it, and then nothing else is set */
typedef struct
{
	int known;
	unsigned skin;   /* below MTL_RTHIT_SKINS */
	float s, t;      /* the place in the skin, 0 to 1 each */
	float r, g, b;   /* the light the texel is multiplied by */
	float a;         /* how solid: 1 all of it, below that what is behind shows through */
} mtl_rthit_at_t;

/* x between 0 and 1; 0 for one that is no number */
static inline float
mtl_rthit_01(float x)
{
	return (x > 0.0f) ? ((x < 1.0f) ? x : 1.0f) : 0.0f;
}

/* a corner's word: s and t held to the skin */
static inline unsigned
mtl_rthit_corner(float s, float t)
{
	return (unsigned)(mtl_rthit_01(s) * 65535.0f + 0.5f) | ((unsigned)(mtl_rthit_01(t) * 65535.0f + 0.5f) << 16);
}

/* a light's 16 bits */
static inline unsigned
mtl_rthit_light(float l)
{
	const float v = l * MTL_RTHIT_LIGHT_ONE + 0.5f;

	return (v > 0.0f) ? ((v < 65535.0f) ? (unsigned)v : 65535u) : 0u;
}

/*
 * The hit on primitive prim of instance inst, at the barycentric weights u
 * and v of its second and third corner (Metal's triangle_barycentric_coord).
 */
static inline mtl_rthit_at_t
mtl_rthit_at(MTL_RTHIT_WORDS w, unsigned inst, unsigned prim, float u, float v)
{
	mtl_rthit_at_t at;
	unsigned rows, words, row, st, ntris, skin, c0, c1, c2, rg, ba;
	float bu, bv, s0, t0;

	at.known = 0;
	at.skin = 0u;
	at.s = at.t = at.r = at.g = at.b = at.a = 0.0f;
	rows = w[0];
	words = w[1];

	if ((words < MTL_RTHIT_HEAD) || (words > MTL_RTHIT_MAX_WORDS) || (rows > (words - MTL_RTHIT_HEAD) / MTL_RTHIT_ROW) ||
		(inst >= rows))
	{
		return at;
	}

	row = MTL_RTHIT_HEAD + inst * MTL_RTHIT_ROW;
	st = w[row];
	ntris = w[row + 1u];
	skin = w[row + 2u];

	if ((st < MTL_RTHIT_HEAD + rows * MTL_RTHIT_ROW) || (st > words) || (ntris > (words - st) / MTL_RTHIT_TRI) ||
		(prim >= ntris) || (skin >= MTL_RTHIT_SKINS))
	{
		return at;
	}

	c0 = w[st + prim * MTL_RTHIT_TRI];
	c1 = w[st + prim * MTL_RTHIT_TRI + 1u];
	c2 = w[st + prim * MTL_RTHIT_TRI + 2u];
	rg = w[row + 3u];
	ba = w[row + 4u];

	/* weights that are no numbers or outside the triangle stay inside the skin: each corner is, and so is what lies between */
	bu = mtl_rthit_01(u);
	bv = mtl_rthit_01(v);
	s0 = (float)(c0 & 0xffffu);
	t0 = (float)(c0 >> 16);
	at.s = mtl_rthit_01((s0 + ((float)(c1 & 0xffffu) - s0) * bu + ((float)(c2 & 0xffffu) - s0) * bv) / 65535.0f);
	at.t = mtl_rthit_01((t0 + ((float)(c1 >> 16) - t0) * bu + ((float)(c2 >> 16) - t0) * bv) / 65535.0f);
	at.skin = skin;
	at.r = (float)(rg & 0xffffu) / MTL_RTHIT_LIGHT_ONE;
	at.g = (float)(rg >> 16) / MTL_RTHIT_LIGHT_ONE;
	at.b = (float)(ba & 0xffffu) / MTL_RTHIT_LIGHT_ONE;
	at.a = (float)(ba >> 16) / 65535.0f;
	at.known = 1;
	return at;
}

/*
 * The mip level a skin of width texels is read at, where what a pixel
 * covers at the hit is spread units wide: a model's skin is taken to go
 * around it once in about 64 units. 0 for a spread that is no number.
 */
static inline float
mtl_rthit_lod(float spread, float width)
{
	const float f = spread * width / 64.0f;

	if (!(f > 1.0f))
	{
		return 0.0f;
	}

#ifdef __METAL_VERSION__
	return (f >= 4096.0f) ? 12.0f : log2(f);
#else
	return (f >= 4096.0f) ? 12.0f : log2f(f);
#endif
}

#ifdef __METAL_VERSION__
/* the frame's skins, behind one buffer index: the textures' own ids, eight bytes each (rmb_rt_bind_hits) */
struct rm_rthit_skins
{
	array<texture2d<float>, MTL_RTHIT_SKINS> t [[id(0)]];
};

constexpr sampler rm_rthit_smp(filter::linear, mip_filter::linear, address::clamp_to_edge);

/*
 * The colour at a hit. It reads the frame's table (one buffer index) and
 * one skin of the frame's (a second buffer index, which holds all of them;
 * no texture index), and nothing else. True with c the skin's texel at the
 * hit times the model's light, and in c.a how solid the model is there;
 * false, c as it was, for a hit the table knows nothing of: a wall, a door,
 * a model without a row, anything while the setting is off. The caller then
 * does what it did before there was a table.
 *
 * inst and prim are the hit's instance_id and primitive_id, bc its
 * triangle_barycentric_coord, spread the width in units of what a pixel
 * covers there (for the skin's mip level).
 */
static bool
rm_rthit_color(device const uint *hits, constant rm_rthit_skins &skins, uint inst, uint prim, float2 bc, float spread,
		thread float4 &c)
{
	const mtl_rthit_at_t at = mtl_rthit_at(hits, inst, prim, bc.x, bc.y);

	if (!at.known)
	{
		return false;
	}

	const texture2d<float> skin = skins.t[at.skin];
	const float3 texel = skin.sample(rm_rthit_smp, float2(at.s, at.t),
			level(min(mtl_rthit_lod(spread, float(skin.get_width())), float(skin.get_num_mip_levels() - 1u)))).rgb;

	c = float4(texel * float3(at.r, at.g, at.b), at.a);
	return true;
}

/*
 * A ray's colour so far (acc.rgb) and what still gets through (acc.a, 1 at
 * its start), after a model at this hit: true when the table knew the hit.
 * Then the ray goes on behind it unless rm_rthit_done.
 */
static bool
rm_rthit_over(device const uint *hits, constant rm_rthit_skins &skins, uint inst, uint prim, float2 bc, float spread,
		thread float4 &acc)
{
	float4 c;

	if (!rm_rthit_color(hits, skins, inst, prim, bc, spread, c))
	{
		return false;
	}

	acc = float4(acc.rgb + acc.a * c.a * c.rgb, acc.a * (1.0f - c.a));
	return true;
}

/* nothing behind counts any more */
static bool
rm_rthit_done(float4 acc)
{
	return acc.a <= 1.0f - MTL_RTHIT_SOLID;
}
#endif /* __METAL_VERSION__ */

#endif
