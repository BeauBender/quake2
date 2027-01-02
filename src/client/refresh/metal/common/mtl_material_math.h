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
 * TASK451: how a wall shines by its class: the arithmetic that the
 * shaders (rm_gbuf.metal, rm_rtdir.metal) and the host tests share. Pure:
 * a header for C and for the Metal Shading Language. It goes after
 * common/mtl_shader_math.h, which it needs first.
 *
 * =======================================================================
 */

#ifndef MTL_MATERIAL_MATH_H
#define MTL_MATERIAL_MATH_H

/*
 * A wall by its class is level: it packs no tilt, and its polish has the
 * eight bits of the albedo's alpha for itself, 255 steps, so that none has
 * to be scattered over the pixels and none shows. The light's alpha says
 * that it is one, and how wide its class's highlights are, by the three
 * codes that no tilt has: mtl_detail_pack gives 4 to 253, and 0 and 255 are
 * a wall with nothing.
 */
#define MTL_MATERIAL_WIDE 0      /* a rough face: concrete, a trodden floor */
#define MTL_MATERIAL_MIDDLE 1    /* plates, paint, grates */
#define MTL_MATERIAL_NARROW 2    /* drawn and turned metal: pipes */

static inline float
mtl_material_code(int width)
{
	return (float)(1 + ((width > 0) ? ((width < 2) ? width : 2) : 0)) * (1.0f / 255.0f);
}

/* the width that the light's alpha names, -1 where it names none */
static inline int
mtl_material_width(float a)
{
	const float c = a * 255.0f;

	return ((c > 0.5f) && (c < 3.5f)) ? (int)(c + 0.5f) - 1 : -1;
}

/* the polish as the attachment keeps it, and back */
static inline float
mtl_material_pack(float polish)
{
	return MTL_FLOOR(mtl_clamp01(polish) * 255.0f + 0.5f) * (1.0f / 255.0f);
}

static inline float
mtl_material_unpack(float a)
{
	return mtl_clamp01(a);
}

/*
 * How worn a place is, by its own picture: its texel's light against the
 * blurred level of the same picture. 1 rubbed bright, as edges and scuffed
 * places are painted; -1 grimed dark, as dirt, grooves and a grate's holes
 * are; 0 as its surroundings. A picture that is black there has no worn
 * place, and what is no number counts as dirt.
 */
#define MTL_MATERIAL_CONTRAST 1.2f   /* a texel 83 % lighter than its surroundings is worn through */

static inline float
mtl_material_wear(float lum, float level)
{
	const float w = (lum - level) / ((level > 0.02f) ? level : 0.02f) * MTL_MATERIAL_CONTRAST;

	return !(w > -1.0f) ? -1.0f : (w > 1.0f) ? 1.0f : w;
}

/*
 * The wear with a slope at its two ends and no edge: -1, 0 and 1 stay, and
 * next to -1 and 1 it hardly changes. With it, and with the texel read a
 * little blurred (MTL_MATERIAL_SOFT, a level of its picture), a worn place
 * has no outline: hard-edged ones read as chalk on the plate.
 */
#define MTL_MATERIAL_SOFT 0.6f

static inline float
mtl_material_ease(float wear)
{
	const float w = !(wear > -1.0f) ? -1.0f : (wear > 1.0f) ? 1.0f : wear;

	return w * (1.5f - 0.5f * (w * w));
}

/*
 * How much of the blurred texel the wear is read from, by how many texels a
 * pixel spans along its longer side: all of it while a texel covers two
 * pixels or more, none from one pixel down. There the texel is filtered for
 * its distance already, and a read at a fixed level of the picture would
 * flicker as the eye moves.
 */
static inline float
mtl_material_blurs(float texels)
{
	return !(texels > 0.5f) ? 1.0f : mtl_clamp01(2.0f - 2.0f * texels);
}

/*
 * What is left of a texel's polish so that its highlight has the metal's
 * own colour: the light's highlight is multiplied by the picture, so a texel
 * lighter than its surroundings (own and level, the strongest channel of
 * each) would shine by that much more, towards white. share 1 takes all of
 * that away, and the highlight is the texel's colour as bright as its
 * surroundings; 0 leaves it, as paint shines. A texel no lighter keeps all.
 * The strength goes by the square of the polish (mtl_material_gain), hence
 * the root.
 */
static inline float
mtl_material_even(float own, float level, float share)
{
	const float s = mtl_clamp01(share);

	if (!(own > level) || !(level >= 0.0f))
	{
		return 1.0f;
	}

	return MTL_SQRT(1.0f - s * (1.0f - level / own));
}

/*
 * How stained a texel is by its colour, 0 to 1: steel is grey, and what has
 * a colour on it is rust, moss or slime. By how much of its strongest
 * channel its weakest lacks: the game's steel is a little brown all over
 * and lacks up to MTL_MATERIAL_GREY of it; at MTL_MATERIAL_STAIN it is
 * stained through. Black is not stained.
 */
#define MTL_MATERIAL_GREY 0.2f
#define MTL_MATERIAL_STAIN 0.45f

static inline float
mtl_material_stained(float r, float g, float b)
{
	const float most = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
	const float least = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);

	return mtl_clamp01((most - least) / (most + 0.004f) * (1.0f / (MTL_MATERIAL_STAIN - MTL_MATERIAL_GREY)) -
			MTL_MATERIAL_GREY / (MTL_MATERIAL_STAIN - MTL_MATERIAL_GREY));
}

/*
 * A place's polish, 0 to 1: its class's middle, moved by the spread as the
 * place is worn, and less by the share of it that a stain takes on this
 * class (dulls). A class whose middle and spread are 0 has none anywhere.
 */
static inline float
mtl_material_polish(float mid, float spread, float dulls, float wear, float stained)
{
	return mtl_clamp01(mid + spread * wear) * (1.0f - mtl_clamp01(dulls) * mtl_clamp01(stained));
}

/*
 * How much of it is left at a distance, in units from the eye: all up to
 * MTL_MATERIAL_NEAR, none from MTL_MATERIAL_FAR on, where the wall is the
 * stock picture. A highlight that never faded would make every far wall
 * lighter (TASK432's lesson).
 */
#define MTL_MATERIAL_NEAR 600.0f
#define MTL_MATERIAL_FAR 1200.0f

static inline float
mtl_material_far(float dist)
{
	const float f = MTL_MATERIAL_FAR / (MTL_MATERIAL_FAR - MTL_MATERIAL_NEAR) - dist * (1.0f / (MTL_MATERIAL_FAR - MTL_MATERIAL_NEAR));

	return (f > 0.0f) ? ((f < 1.0f) ? f : 1.0f) : 0.0f;
}

/*
 * The trace's side. A highlight's strength by the polish, over the dull
 * light of the same lamp: none at 0, so that dirt beside a worn edge is
 * dull.
 */
#define MTL_MATERIAL_GAIN 6.0f

static inline float
mtl_material_gain(float polish)
{
	const float p = mtl_clamp01(polish);

	return MTL_MATERIAL_GAIN * p * p;
}

/*
 * A face that is looked along shines more than one that is looked at: what
 * the strength is multiplied by, from the cosine of the face's direction
 * and the way to the eye. 1 straight on, 1 + MTL_MATERIAL_SLANT along it,
 * and 1 for what is no number.
 */
#define MTL_MATERIAL_SLANT 1.0f

static inline float
mtl_material_slant(float nv)
{
	const float s = 1.0f - mtl_clamp01(nv);

	return (s > 0.0f) ? 1.0f + MTL_MATERIAL_SLANT * (s * s * s) : 1.0f;
}

/*
 * And its width: a place's roughness, by its class's width and less as it
 * is polished; wide on a rough face and narrow on a smooth one. Given as
 * the polish that has this roughness with mtl_detail_rough, which is what
 * mtl_detail_gloss takes.
 */
static inline float
mtl_material_rough(int width, float polish)
{
	return ((width >= MTL_MATERIAL_NARROW) ? 0.48f : (width == MTL_MATERIAL_MIDDLE) ? 0.62f : 0.75f) - 0.22f * mtl_clamp01(polish);
}

static inline float
mtl_material_as_polish(int width, float polish)
{
	return 1.5f - 2.0f * mtl_material_rough(width, polish);
}

/*
 * What a polished place keeps of its lamps' dull light: metal that shines
 * is darker beside its highlight, and the room is no lighter for the shine.
 * A worn edge keeps as much as the plate round it, from
 * MTL_MATERIAL_DARKEST on: it was painted light, and stays so.
 */
#define MTL_MATERIAL_DARKER 0.35f
#define MTL_MATERIAL_DARKEST 0.5f

static inline float
mtl_material_keep(float polish)
{
	const float p = mtl_clamp01(polish);

	return 1.0f - MTL_MATERIAL_DARKER * ((p < MTL_MATERIAL_DARKEST) ? p : MTL_MATERIAL_DARKEST);
}

/*
 * The most light that a highlight of a class brings a place to, in the
 * light attachment's units: below what the picture shows without HDR (1),
 * and with HDR no more. Old steel has no spark, and a worn place that
 * went to white looked like chalk.
 */
#define MTL_MATERIAL_TOP 0.8f

static inline float
mtl_material_top(int classed, float lim)
{
	return (classed && (lim > MTL_MATERIAL_TOP)) ? MTL_MATERIAL_TOP : lim;
}

/*
 * Whether a place sends a mirror ray (TASK430). A wall with detail of its
 * own has the steps 0 to 3 of polish and sends one from
 * MTL_MATERIAL_MIRROR_STEP on, the first above none. A wall by its class is
 * worn and never smooth, whatever its polish: it sends none, so the classes
 * add no ray to a frame. (r_rt_gloss, off by default, sends its own from a
 * class's smooth places: mtl_gloss_sends in common/mtl_gloss_math.h.)
 */
#define MTL_MATERIAL_MIRROR_STEP 1

static inline int
mtl_material_mirrors(int classed, float polish)
{
	return !classed && (polish * 3.0f > (float)MTL_MATERIAL_MIRROR_STEP - 0.5f);
}

#endif
