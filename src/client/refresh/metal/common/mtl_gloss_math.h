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
 * TASK430: the blurred mirror of the room on worn metal and floors
 * (r_rt_gloss), in Ray traced: the arithmetic that the shader
 * (rm_rtgloss.h, in rm_rtdir.metal's detail unit), the scene's side
 * (rm_gloss.c) and the host test share. Pure: a header for C and for the
 * Metal Shading Language. It goes after common/mtl_shader_math.h and
 * common/mtl_material_math.h, which it needs first.
 *
 * What is shiny is TASK451's: a wall's class by its name and the polish of
 * each texel, in the albedo's alpha. Here the smooth ones of them send one
 * ray a pixel in the eye's mirror direction, spread by the roughness, and
 * take a share of what stands there. Water and glass are not here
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
 * The strength that the walls pack their polish with (rm_material_wall's):
 * r_material's own while it is on; else 1 while the mirror is on, which
 * needs the polish and none of r_material's highlights; else 0, nothing.
 */
static inline float
mtl_gloss_packs(float material, float gloss)
{
	return (material > 0.0f) ? material : ((gloss > 0.0f) ? 1.0f : 0.0f);
}

/*
 * A place's polish as the mirror reads it, from the albedo's alpha (worn)
 * and the strength it was packed with: the polish of r_material 1, so that
 * the mirror is the same room whatever that setting's strength is. (Above
 * 1 the packed polish ends at 1, and the mirror's at 1 / packed.)
 */
static inline float
mtl_gloss_polish(float worn, float packed)
{
	return (packed > 0.0f) ? mtl_clamp01(mtl_clamp01(worn) / packed) : 0.0f;
}

/*
 * The step of polish from which a place sends a mirror ray, and the polish
 * at which it mirrors as much as its slant lets it. Rock, flesh, wood and a
 * wall of no class have no polish; concrete ends at 0.24; a stain (rust,
 * moss) takes most of a plate's; paint is at 0.32 and reaches the step
 * only where it is worn. So these send none or next to none.
 */
#define MTL_GLOSS_STEP 0.3f
#define MTL_GLOSS_FULL 0.8f

/* whether a place sends one: a wall by its class (width 0 and up, mtl_material_width), the setting on, its polish past the step */
static inline int
mtl_gloss_sends(int width, float polish, float strength)
{
	return (width >= 0) && (strength > 0.0f) && (polish > MTL_GLOSS_STEP);
}

/* how much of a mirror a place is by its polish, 0 at the step to 1, with a slope at both ends: no outline round a worn place */
static inline float
mtl_gloss_smooth(float polish)
{
	const float t = mtl_clamp01((polish - MTL_GLOSS_STEP) * (1.0f / (MTL_GLOSS_FULL - MTL_GLOSS_STEP)));

	return t * t * (3.0f - 2.0f * t);
}

/*
 * And by the slant: next to nothing looked at straight (MTL_GLOSS_FRONT),
 * all of it looked along. nv is the cosine of the face's direction and the
 * way to the eye. A floor is no ice rink: the third power, so that the
 * floor at one's feet is dull and the far end of a hall is not. What is no
 * number counts as straight.
 */
#define MTL_GLOSS_FRONT 0.03f

static inline float
mtl_gloss_slant(float nv)
{
	const float s = 1.0f - mtl_clamp01(nv);

	return (s > 0.0f) ? MTL_GLOSS_FRONT + (1.0f - MTL_GLOSS_FRONT) * (s * s * s) : MTL_GLOSS_FRONT;
}

/*
 * The share of what the ray sees that a place adds to its light: the
 * setting, the polish and the slant, times MTL_GLOSS_GAIN. The light is
 * multiplied by the wall's own picture afterwards, as all its light is, so
 * dirt, paint and rust in the picture darken the mirror too.
 */
#define MTL_GLOSS_GAIN 1.6f

static inline float
mtl_gloss_share(float strength, float polish, float nv)
{
	return MTL_GLOSS_GAIN * mtl_gloss_strength(strength) * mtl_gloss_smooth(polish) * mtl_gloss_slant(nv);
}

/*
 * How rough the mirror is: the class's highlight width and the polish
 * (mtl_material_rough), never smoother than MTL_GLOSS_ROUGH: old steel and
 * a trodden floor show a lamp as a soft smear and no picture of it.
 */
#define MTL_GLOSS_ROUGH 0.34f

static inline float
mtl_gloss_rough(int width, float polish)
{
	const float r = mtl_material_rough(width, polish);

	return (r > MTL_GLOSS_ROUGH) ? r : MTL_GLOSS_ROUGH;
}

/*
 * How far a facet leans from the face for a ray, as the tangent of its
 * angle: from the roughness and a number w in [0, 1). The square of the
 * roughness at most, and MTL_GLOSS_LEAN at most: a ray that left the
 * mirror direction further would find a lamp once in many frames, which is
 * a spark.
 */
#define MTL_GLOSS_LEAN 0.32f

static inline float
mtl_gloss_lean(float rough, float w)
{
	const float a = rough * rough;

	return ((a < MTL_GLOSS_LEAN) ? a : MTL_GLOSS_LEAN) * MTL_SQRT(mtl_clamp01(w));
}

/*
 * The most that a ray brings back, by its strongest channel, in the
 * light's units before the head room: a lamp in the mirror is MTL_GLOSS_TOP
 * and no more, which holds what one ray of many can change (a spark) and
 * keeps its colour. The factor for all three channels; 1 for what is
 * below, and for what is no number 0.
 */
#define MTL_GLOSS_TOP 1.25f

static inline float
mtl_gloss_hold(float most, float head)
{
	const float top = MTL_GLOSS_TOP * head;

	return !(most > 0.0f) ? 0.0f : ((most > top) ? top / most : 1.0f);
}

/*
 * What a place keeps of its dull light for what it mirrors: the room is
 * no lighter for the mirror, which adds light where a lamp stands in it
 * and takes some where none does. share is mtl_gloss_share's.
 */
#define MTL_GLOSS_TAKES 0.3f
#define MTL_GLOSS_TAKES_MOST 0.45f

static inline float
mtl_gloss_keep(float share)
{
	const float t = MTL_GLOSS_TAKES * ((share > 0.0f) ? share : 0.0f);

	return 1.0f - ((t < MTL_GLOSS_TAKES_MOST) ? t : MTL_GLOSS_TAKES_MOST);
}

#endif
