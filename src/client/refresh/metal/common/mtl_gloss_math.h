/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * TASK430: floors and metal that answer the room's lamps (r_rt_gloss), in
 * Ray traced: the arithmetic that the shader (rm_rtgloss.h, in
 * rm_rtdir.metal's detail unit), the scene's side (rm_gloss.c) and the host
 * test share. Pure: a header for C and for the Metal Shading Language. It
 * goes after common/mtl_shader_math.h and common/mtl_material_math.h.
 *
 * What is shiny is TASK451's: a wall's class by its name. Here a face of a
 * class that is polished enough takes, from the map's table of its
 * triangles, its class's own polish (a slow number: the same over a whole
 * plate) and shows three things with it: each lamp as a long soft streak
 * toward the eye, the room as a dim blur from a few rays about the mirror
 * direction, and, on a floor near a liquid, a pipe or under a grating, damp
 * patches that are darker and mirror more. Water and glass are not here
 * (TASK439's).
 *
 * =======================================================================
 */

#ifndef MTL_GLOSS_MATH_H
#define MTL_GLOSS_MATH_H

/* r_rt_gloss as it is used: 0 to MTL_GLOSS_MOST, and 0 for what is no number */
#define MTL_GLOSS_MOST 2.0f

static inline float
mtl_gloss_strength(float v)
{
	return !(v > 0.0f) ? 0.0f : ((v < MTL_GLOSS_MOST) ? v : MTL_GLOSS_MOST);
}

/*
 * The map's table (rm_gloss_map): 32-bit words. Word 0 is the number of
 * triangles it has a word for, word 1 the number of damp places, then
 * MTL_GLOSS_SPOTS places of four words each (the bits of four floats: a
 * point and how far it reaches), then a word a triangle: its class's polish
 * in the low byte, how blurred its mirror is in the next, and
 * MTL_GLOSS_FLOOR where it is a floor that may be damp.
 */
#define MTL_GLOSS_SPOTS 128u
#define MTL_GLOSS_HEAD (2u + 4u * MTL_GLOSS_SPOTS)
#define MTL_GLOSS_FLOOR 0x10000u

static inline unsigned
mtl_gloss_byte(float v)
{
	return !(v > 0.0f) ? 0u : ((v >= 1.0f) ? 255u : (unsigned)(v * 255.0f + 0.5f));
}

static inline unsigned
mtl_gloss_word(float polish, float blur, int floor)
{
	return mtl_gloss_byte(polish) | (mtl_gloss_byte(blur) << 8) | (floor ? MTL_GLOSS_FLOOR : 0u);
}

static inline float
mtl_gloss_word_polish(unsigned w)
{
	return (float)(w & 255u) * (1.0f / 255.0f);
}

static inline float
mtl_gloss_word_blur(unsigned w)
{
	return (float)((w >> 8) & 255u) * (1.0f / 255.0f);
}

static inline int
mtl_gloss_word_floor(unsigned w)
{
	return (w & MTL_GLOSS_FLOOR) != 0u;
}

/*
 * The step of polish from which a face sends mirror rays, and the polish at
 * which it mirrors as much as its slant lets it. The polish is the class's
 * own, TASK451's middle: bare metal 0.58, pipes 0.6, grates 0.47, a worn
 * floor 0.45 and painted metal 0.32 are past the step; concrete (0.14) is
 * not, and rock, flesh, wood and a wall of no class have none. So these
 * send none, unless a floor of concrete is damp.
 */
#define MTL_GLOSS_STEP 0.25f
#define MTL_GLOSS_FULL 0.6f

/* how much of a mirror a face is by its polish, 0 at the step to 1, with a slope at both ends */
static inline float
mtl_gloss_smooth(float polish)
{
	const float t = mtl_clamp01((polish - MTL_GLOSS_STEP) * (1.0f / (MTL_GLOSS_FULL - MTL_GLOSS_STEP)));

	return t * t * (3.0f - 2.0f * t);
}

/*
 * How blurred a class's mirror is, as the width of its facets' lean (the
 * alpha of a rough mirror): from its polish, MTL_GLOSS_BLUR_DULL at the
 * step down to MTL_GLOSS_BLUR_FINE at 1. Old steel and a trodden floor
 * show a lamp as a streak and the room as a blur, never a picture.
 */
#define MTL_GLOSS_BLUR_DULL 0.15f
#define MTL_GLOSS_BLUR_FINE 0.04f
#define MTL_GLOSS_BLUR_WET 0.045f

static inline float
mtl_gloss_blur(float polish)
{
	const float t = mtl_clamp01((polish - MTL_GLOSS_STEP) * (1.0f / (1.0f - MTL_GLOSS_STEP)));

	return MTL_GLOSS_BLUR_DULL + (MTL_GLOSS_BLUR_FINE - MTL_GLOSS_BLUR_DULL) * t;
}

/*
 * The texture's part: a gentle change on the class's polish and no more.
 * own is how light the place's picture is against its face's mean (1: as
 * the mean), stained how far its colour is a stain's (rust, moss:
 * mtl_material_stained). A light place shines a little more, a dark one
 * (a seam, a groove) a little less, a stained one down to
 * MTL_GLOSS_STAINED of it: between MTL_GLOSS_LEAST and MTL_GLOSS_LIGHTEST
 * times the class's, whatever a single texel is.
 */
#define MTL_GLOSS_LEAST 0.45f
#define MTL_GLOSS_LIGHTEST 1.2f
#define MTL_GLOSS_STAINED 0.55f

static inline float
mtl_gloss_worn(float own, float stained)
{
	const float o = !(own > 0.5f) ? 0.5f : ((own < 1.5f) ? own : 1.5f);
	const float f = (0.6f + 0.4f * o) * (1.0f - (1.0f - MTL_GLOSS_STAINED) * mtl_clamp01(stained));

	return (f < MTL_GLOSS_LEAST) ? MTL_GLOSS_LEAST : ((f > MTL_GLOSS_LIGHTEST) ? MTL_GLOSS_LIGHTEST : f);
}

/*
 * A floor is trodden smooth and a wall is not: what a face that stands
 * keeps of its share, by its normal's z (up): all of it from
 * MTL_GLOSS_LIES on, a floor, and MTL_GLOSS_WALL for a wall and a ceiling.
 * So a small ledge beside a floor has less than the floor, never more.
 */
#define MTL_GLOSS_LIES 0.7f
#define MTL_GLOSS_WALL 0.55f

static inline float
mtl_gloss_stands(float up)
{
	return (up > MTL_GLOSS_LIES) ? 1.0f : MTL_GLOSS_WALL;
}

/*
 * By the slant: next to nothing looked at straight (MTL_GLOSS_FRONT), all
 * of it looked along. nv is the cosine of the face's direction and the way
 * to the eye. By the square of how far the eye is from straight, so that
 * the floor at one's feet is dull and the far end of a hall is not. What
 * is no number counts as straight.
 */
#define MTL_GLOSS_FRONT 0.04f

static inline float
mtl_gloss_slant(float nv)
{
	const float s = 1.0f - mtl_clamp01(nv);

	return (s > 0.0f) ? MTL_GLOSS_FRONT + (1.0f - MTL_GLOSS_FRONT) * (s * s) : MTL_GLOSS_FRONT;
}

/*
 * The share of what stands in its mirror direction that a place shows: the
 * setting, the polish (the class's, or a damp place's), the texture's part
 * (worn, mtl_gloss_worn) and the slant, MTL_GLOSS_SHARE_MOST at most. It
 * loses as much of its dull light (mtl_gloss_keep).
 */
#define MTL_GLOSS_SHARE_MOST 0.85f

static inline float
mtl_gloss_share(float strength, float polish, float worn, float nv)
{
	const float f = mtl_gloss_strength(strength) * mtl_gloss_smooth(polish) * worn * mtl_gloss_slant(nv);

	return !(f > 0.0f) ? 0.0f : ((f < MTL_GLOSS_SHARE_MOST) ? f : MTL_GLOSS_SHARE_MOST);
}

/* a place with less than this share sends no ray and has no streak: it is the picture it was */
#define MTL_GLOSS_SHARE_LEAST 0.004f

static inline int
mtl_gloss_sends(float share)
{
	return share > MTL_GLOSS_SHARE_LEAST;
}

/*
 * A place's light is multiplied by its own picture afterwards, as all its
 * light is, so the mirror's light is divided by how light the face's
 * picture is on the whole (mean, 0 to 1: the face's mean colour, one number
 * for a plate): the streak is as bright on dark steel as on light, and the
 * plate's seams and stains still show in it. A black face takes
 * MTL_GLOSS_DARK, and what is no number too.
 */
#define MTL_GLOSS_DARK 0.08f

static inline float
mtl_gloss_lift(float mean)
{
	return 1.0f / ((mean > MTL_GLOSS_DARK) ? mean : MTL_GLOSS_DARK);
}

/*
 * A lamp's streak, as a rough mirror returns a small light: over the
 * lamp's dull light at the place, the share of the facets that stand
 * half-way between the lamp and the eye (nh, the cosine of the face's
 * direction and that half-way direction: all of them at 1, falling with
 * the blur, whose square it is divided by: a finer mirror has a smaller
 * and a brighter streak), and more as the lamp and the eye are low over
 * the face (nl and nv): the lamp's dull light has the lamp's slant in it,
 * and what a mirror returns has not. On a floor that is looked along, that
 * is a long streak toward the eye. MTL_GLOSS_LOW at most for the slants;
 * 0 for a lamp behind the face and for what is no number.
 */
#define MTL_GLOSS_LOW 8.0f

static inline float
mtl_gloss_streak(float nh, float nl, float nv, float blur)
{
	const float a2 = blur * blur, c = mtl_clamp01(nh);
	const float g = a2 / (c * c * (a2 - 1.0f) + 1.0f);
	const float low = 4.0f * mtl_clamp01(nl) * mtl_clamp01(nv);
	const float k = (low * MTL_GLOSS_LOW > 1.0f) ? 1.0f / low : MTL_GLOSS_LOW;

	return ((g > 0.0f) && (nl > 0.0f) && (a2 > 0.0f)) ? g * g * k / a2 : 0.0f;
}

/* what the streak is multiplied by besides the place's share and the lift: old steel is no chrome */
#define MTL_GLOSS_LAMP 1.25f

/*
 * A lamp's streak ends where its light does, and softly: 1 where the lamp
 * gives the face at least MTL_GLOSS_FADE steps of the lightmap before the
 * slants (steps: that light in steps), 0 at one step, where an emissive
 * face's range ends (MTL_RTDIR_EMIT_CUT). Without it the streak of a far
 * lamp would end in a line.
 */
#define MTL_GLOSS_FADE 6.0f

static inline float
mtl_gloss_fade(float steps)
{
	return (steps > 1.0f) ? mtl_clamp01((steps - 1.0f) * (1.0f / (MTL_GLOSS_FADE - 1.0f))) : 0.0f;
}

/* a lamp whose streak is fainter here than this, in the light's units, gets no ray: the picture cannot show it */
#define MTL_GLOSS_FAINT (1.0f / 255.0f)

/* the lamps that a place traces a ray to for their streaks, at most */
#define MTL_GLOSS_LAMPS 4

/*
 * The room in the mirror: MTL_GLOSS_RAYS rays a place, each about the
 * mirror direction of a facet that leans from the face by the blur and a
 * number w in [0, 1) (the tangent of its angle; MTL_GLOSS_LEAN at most: a
 * ray that left the mirror direction further would find a lamp once in
 * many frames, which is a spark).
 */
#define MTL_GLOSS_RAYS 4
#define MTL_GLOSS_LEAN 0.5f

static inline float
mtl_gloss_lean(float blur, float w)
{
	const float u = mtl_clamp01(w), t = blur * MTL_SQRT(u / (1.0f - ((u < 0.96f) ? u : 0.96f)));

	return (t < MTL_GLOSS_LEAN) ? t : MTL_GLOSS_LEAN;
}

/*
 * The most that one ray brings back, by its strongest channel, in the
 * light's units before the head room: what stands in the mirror is
 * MTL_GLOSS_TOP and no more, which holds what one ray of a few can change
 * and keeps its colour. The factor for all three channels; 1 for what is
 * below, and for what is no number 0.
 */
#define MTL_GLOSS_TOP 0.75f

static inline float
mtl_gloss_hold(float most, float head)
{
	const float top = MTL_GLOSS_TOP * head;

	return !(most > 0.0f) ? 0.0f : ((most > top) ? top / most : 1.0f);
}

/*
 * What a place keeps of its dull light: what it mirrors, it does not
 * scatter, and a damp place is darker besides. share is mtl_gloss_share's,
 * damp 0 to 1.
 */
#define MTL_GLOSS_TAKES 0.6f
#define MTL_GLOSS_DAMP_DARK 0.3f

static inline float
mtl_gloss_keep(float share, float damp)
{
	const float s = (share > 0.0f) ? ((share < MTL_GLOSS_SHARE_MOST) ? share : MTL_GLOSS_SHARE_MOST) : 0.0f;

	const float d = (damp > 0.0f) ? ((damp < 1.0f) ? damp : 1.0f) : 0.0f;

	return (1.0f - MTL_GLOSS_TAKES * s) * (1.0f - MTL_GLOSS_DAMP_DARK * d);
}

/*
 * The room that the mirror's light has at a place whose strongest channel
 * is dull: to MTL_GLOSS_CEIL of the top that a traced value may reach, so
 * that no streak is a white blot, whatever the view's brightness.
 */
#define MTL_GLOSS_CEIL 0.7f

static inline float
mtl_gloss_room(float top, float dull)
{
	return MTL_GLOSS_CEIL * top - dull;
}

/*
 * The mirror's light joins the place's: add on top of dull, and the sum
 * comes to that room softly and never past it, as a whole, so that it
 * keeps its colour. The factor for add's three channels, from its
 * strongest (most) and the room (mtl_gloss_room).
 */
static inline float
mtl_gloss_fit(float most, float room)
{
	return (!(most > 0.0f) || !(room > 0.0f)) ? 0.0f : room / (room + most);
}

/*
 * Damp places. A number in [0, 1) for a cell of the world's floor plan, the
 * same in C and in the shader: whole numbers alone.
 */
static inline float
mtl_gloss_cell(int x, int y)
{
	unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;

	h = (h ^ (h >> 13)) * 1274126177u;
	h ^= h >> 16;
	return (float)(h & 0xffffffu) * (1.0f / 16777216.0f);
}

/* the slow pattern at a point of the floor plan, 0 to 1: the cells' numbers, blended with a slope at each cell's edge */
static inline float
mtl_gloss_pattern(float x, float y)
{
	const float fx = MTL_FLOOR(x), fy = MTL_FLOOR(y);
	const float tx = x - fx, ty = y - fy;
	const float sx = tx * tx * (3.0f - 2.0f * tx), sy = ty * ty * (3.0f - 2.0f * ty);
	const int ix = (int)fx, iy = (int)fy;
	const float a = mtl_gloss_cell(ix, iy), b = mtl_gloss_cell(ix + 1, iy);
	const float c = mtl_gloss_cell(ix, iy + 1), d = mtl_gloss_cell(ix + 1, iy + 1);

	return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
}

/*
 * How damp the floor is at the world point (x, y), given how near it is to
 * a damp place of the map (near: 1 at it, 0 at the end of its reach and
 * beyond): patches of MTL_GLOSS_PATCH units and smaller ones in them, two
 * to four metres, wet in the middle and drier toward a soft edge, more of
 * them the nearer. 0 where the map has no damp place in reach.
 */
#define MTL_GLOSS_PATCH 150.0f
#define MTL_GLOSS_PATCH_FINE 47.0f

static inline float
mtl_gloss_damp(float x, float y, float near)
{
	const float n = 0.7f * mtl_gloss_pattern(x * (1.0f / MTL_GLOSS_PATCH), y * (1.0f / MTL_GLOSS_PATCH)) +
		0.3f * mtl_gloss_pattern(x * (1.0f / MTL_GLOSS_PATCH_FINE) + 19.0f, y * (1.0f / MTL_GLOSS_PATCH_FINE) - 7.0f);
	const float t = mtl_clamp01((n * MTL_SQRT(mtl_clamp01(near)) - 0.36f) * (1.0f / 0.2f));

	return (near > 0.0f) ? t * t * (3.0f - 2.0f * t) : 0.0f;
}

/* how near a point at dist from a damp place of the given reach is to it */
static inline float
mtl_gloss_near(float dist, float reach)
{
	return ((reach > 0.0f) && (dist < reach)) ? 1.0f - dist / reach : 0.0f;
}

/* a damp place's polish and blur: the class's toward a film of water's */
#define MTL_GLOSS_WET 0.95f

static inline float
mtl_gloss_wet_polish(float polish, float damp)
{
	return polish + (MTL_GLOSS_WET - polish) * mtl_clamp01(damp);
}

static inline float
mtl_gloss_wet_blur(float blur, float damp)
{
	return blur + (MTL_GLOSS_BLUR_WET - blur) * mtl_clamp01(damp);
}

#endif
