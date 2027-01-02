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
 * The mood of the Ray traced look (r_rt_mood, TASK446,
 * docs/runbook/TASK446.md): what a lamp or a fire does not reach is cold,
 * low in colour and dark, and still read as shapes. Shared by the pass
 * over the finished view (rm_fragment_mood in rm_shaders.metal), the light
 * of the Ray traced look (rm_rtdirscene.c, rm_rtlive.metal, rm_rtair.metal,
 * rm_mesh.c) and the host test (tests/metal/rm_mood_test.c); plain C that
 * the Metal shading language compiles too.
 *
 * Two parts, both only while r_rt_mood is on in the Ray traced look:
 * - the light: the sky's light, the sun's, the light that walls give back
 *   and a model's lose warmth (mtl_mood_light), each by its own share, and
 *   the brightness that follows the view is held near the map's own, so a
 *   dark room stays dark (the MTL_MOOD_ADAPT_ numbers);
 * - the pass over the finished view, each pixel by itself
 *   (mtl_mood_grade): a weakly coloured pixel goes toward its grey, more in
 *   the dark; the dark's grey is the eye's at night, when red falls and
 *   blue-green stays, and is tinted cold; and the dark rises a little
 *   faster from black, so that a shape in it is read. A strongly coloured
 *   pixel keeps itself (mtl_mood_keep): a red lamp, blood, a display, and
 *   of the walls' own browns and oranges what is as bright as a lamp, a
 *   flame or lava.
 * Nothing is read but the pixel or the colour itself: no history, no
 * neighbour, so nothing can trail or flicker that did not before.
 *
 * =======================================================================
 */

#ifndef MTL_MOOD_MATH_H
#define MTL_MOOD_MATH_H

#ifndef __METAL_VERSION__
#include <math.h>
#endif

/* how far a weakly coloured pixel goes to its grey where the view is bright, and where it is dark */
#define MTL_MOOD_FADE_LIT 0.3f
#define MTL_MOOD_FADE_DARK 0.6f

/* (max - min) / max of a pixel: weakly coloured up to the first, keeping itself from the second on */
#define MTL_MOOD_SAT_LO 0.45f
#define MTL_MOOD_SAT_HI 0.8f

/* max - min: too little colour to keep up to the first, enough from the second on */
#define MTL_MOOD_CHROMA_LO 0.12f
#define MTL_MOOD_CHROMA_HI 0.35f

/* the same for the walls' own colours, brown and orange: a wall up to the first; from the second on a lamp, a flame or lava */
#define MTL_MOOD_BROWN_LO 0.55f
#define MTL_MOOD_BROWN_HI 0.8f

/* the brightness from which nothing counts as dark */
#define MTL_MOOD_DARK_END 0.25f

/* how far the dark is weighed as the eye weighs it at night */
#define MTL_MOOD_NIGHT 0.6f

/* the colour of the dark's grey, blue-green, of about the brightness 1 */
#define MTL_MOOD_COLD_R 0.72f
#define MTL_MOOD_COLD_G 1.064f
#define MTL_MOOD_COLD_B 1.2f

/* how much steeper than 1 the dark's brightness rises from black */
#define MTL_MOOD_LIFT 2.0f

/* the share of its warmth that the light loses: the sky's, the sun's, the sun's in the air, what walls give back, a model's */
#define MTL_MOOD_SKY 0.8f
#define MTL_MOOD_SUN 0.7f
#define MTL_MOOD_AIR 0.8f
#define MTL_MOOD_BACK 0.85f
#define MTL_MOOD_MODEL 0.35f

/* the least light that a model drawn with the stock light has (mtl_mood_model) */
#define MTL_MOOD_MODEL_FLOOR 0.1f

/*
 * Of the light that walls give back (r_rt_live), what is left where it is
 * strong, and the brightness (its luma, after r_rt_live_scale) under which
 * nearly all of it is left: see mtl_mood_back.
 */
#define MTL_MOOD_LIVE 0.12f
#define MTL_MOOD_LIVE_KNEE 0.25f

/*
 * A model goes by the walls' rule (FIX585): the light of a lamp, the sun
 * and the sky is its own, a shot's and an explosion's is as strong as
 * without the mood, and only the room's light, what walls give back, goes
 * down and turns cold.
 *
 * A traced model has the two apart. Under r_rt_live its bounce first takes
 * the share MTL_MOOD_MODEL_LIFT of the scale that the walls' returned light
 * has over the stock bounce (r_rt_live_scale), which lifts the walls and
 * did not lift a model; then the walls' strength and cold (mtl_mood_room).
 * Without r_rt_live the walls lose nothing, and a traced model loses
 * nothing.
 *
 * A model drawn with the stock light has one light for the room and its
 * lamps, the lightmap's under it: of that MTL_MOOD_MODEL_DIM is left
 * (mtl_mood_model), and what the moving lights add to it is added whole
 * (mtl_mood_model_lit).
 */
#define MTL_MOOD_MODEL_DIM 0.45f
#define MTL_MOOD_MODEL_LIFT 1.0f

/* r_rt_mood_strength's default: three quarters of the mood */
#define MTL_MOOD_STRENGTH 0.75f

/*
 * A moving light under r_rt_live (an explosion, a muzzle flash): what is
 * left of its strength, and of the reach that r_rt_live_reach adds to it.
 * A fire stays warm and small: an explosion lights the place where it is
 * and not the whole of a vault.
 */
#define MTL_MOOD_FLASH 0.5f
#define MTL_MOOD_FLASH_REACH 0.3f

/*
 * The brightness that follows the light in view (r_rt_adapt,
 * mtl_rtexp_goal) with the mood: the mean light it aims at, well under
 * the middle; how far it goes there; and its limits, a third of a stop
 * down and two thirds of one up, so that a dark room is not lifted into day. The
 * contrast is the setting's default.
 */
#define MTL_MOOD_ADAPT_GOAL 0.32f
#define MTL_MOOD_ADAPT_AMOUNT 0.35f
#define MTL_MOOD_ADAPT_MIN 0.8f
#define MTL_MOOD_ADAPT_MAX 1.6f
#define MTL_MOOD_ADAPT_CONTRAST 1.2f

typedef struct
{
	float r, g, b;
} mtl_mood_rgb_t;

/* 0 up to lo, 1 from hi on, smooth between; 0 for a value that is not a number */
static inline float
mtl_mood_step(float lo, float hi, float v)
{
	float t;

	if (!(v > lo))
	{
		return 0.0f;
	}

	if (!(v < hi))
	{
		return 1.0f;
	}

	t = (v - lo) / (hi - lo);
	return t * t * (3.0f - 2.0f * t);
}

/* the brightness of a colour as the eye has it by day */
static inline float
mtl_mood_luma(float r, float g, float b)
{
	return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

/* and by night: red counts for little, blue-green for most */
static inline float
mtl_mood_night(float r, float g, float b)
{
	return 0.06f * r + 0.58f * g + 0.36f * b;
}

/*
 * How much a colour is of the family of the walls, the browns and oranges
 * between red and yellow: 1 there, 0 for red itself, for yellow and for
 * every other colour.
 */
static inline float
mtl_mood_brown(float r, float g, float b)
{
	float t;

	if (!((r > g) && (g > b)))
	{
		return 0.0f;
	}

	t = (g - b) / (r - b);
	return mtl_mood_step(0.25f, 0.4f, t) * (1.0f - mtl_mood_step(0.78f, 0.96f, t));
}

/*
 * How much of itself a pixel keeps, 0 to 1: a strongly coloured one (a red
 * lamp, blood, a display) all of it, a weakly coloured one (a grey floor,
 * skin in the dark) none; and of the walls' own colours only what is as
 * bright as a lamp, a flame or lava, so that an orange wall in orange light
 * is still a wall.
 */
static inline float
mtl_mood_keep(float r, float g, float b)
{
	const float mx = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
	const float mn = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
	float w;

	if (!(mx > 0.0f))
	{
		return 0.0f;
	}

	w = mtl_mood_brown(r, g, b);
	return mtl_mood_step(MTL_MOOD_SAT_LO, MTL_MOOD_SAT_HI, (mx - mn) / mx) *
		mtl_mood_step(MTL_MOOD_CHROMA_LO + (MTL_MOOD_BROWN_LO - MTL_MOOD_CHROMA_LO) * w,
				MTL_MOOD_CHROMA_HI + (MTL_MOOD_BROWN_HI - MTL_MOOD_CHROMA_HI) * w, mx - mn);
}

/* the brightness n of the dark's grey, lifted: black stays black, what is bright stays as it is, and no value falls */
static inline float
mtl_mood_lift(float n)
{
	float q = 1.0f - ((n < 1.0f) ? n : 1.0f);

	q *= q;
	q *= q;
	q *= q;
	return n + MTL_MOOD_LIFT * n * q * q;
}

/*
 * The mood's strength from its two settings: 0 where the mood is off, and
 * r_rt_mood_strength held to 0..1 where it is on. No number is 0.
 */
static inline float
mtl_mood_strength(int on, float v)
{
	if (!on || !(v > 0.0f))
	{
		return 0.0f;
	}

	return (v < 1.0f) ? v : 1.0f;
}

/* a number of the picture without the mood, and with all of it, at the strength s */
static inline float
mtl_mood_mix(float without, float with, float s)
{
	return without + (with - without) * s;
}

/*
 * The share of its warmth that a light loses at the strength s, where it
 * loses k at 1: most of it early, since the cold is the light's more than
 * the walls' lost colour (0.94 of k at three quarters).
 */
static inline float
mtl_mood_cool(float k, float s)
{
	return k * s * (2.0f - s);
}

/*
 * Of the light that a wall gives back, what is left where its brightness is
 * y: the share where it is strong, nearly all of it where it is weaker than
 * the knee. So a strong glow goes, and a corner that only such light
 * reaches keeps walls that can be read. Never more than all of it.
 */
static inline float
mtl_mood_back(float y, float share, float knee)
{
	const float p = (y > 0.0f) ? y : 0.0f;

	if (!(knee > 0.0f))
	{
		return share;
	}

	return share + (1.0f - share) * knee / (p + knee);
}

#ifndef __METAL_VERSION__
/*
 * Of a light's strength, what is left at the mood's strength s, where
 * `full` is left at 1: by stops, so that half the mood takes half the
 * stops. The host's alone.
 */
static inline float
mtl_mood_share(float full, float s)
{
	return (full > 0.0f) ? powf(full, s) : 0.0f;
}
#endif

/*
 * A pixel of the view with the mood at the strength s (0 gives the pixel
 * back, 1 is all of it). What does not keep its colour (mtl_mood_keep)
 * takes the brightness that the dark's weighing and the lift give it, with
 * its own colour; loses a part of that colour, more in the dark; and is
 * tinted cold in the dark, as a cold light would tint it.
 */
static inline mtl_mood_rgb_t
mtl_mood_grade(float r, float g, float b, float s)
{
	const float y = mtl_mood_luma(r, g, b);
	const float dark = 1.0f - mtl_mood_step(0.0f, MTL_MOOD_DARK_END, y);
	const float w = s * (1.0f - mtl_mood_keep(r, g, b));
	const float fade = MTL_MOOD_FADE_LIT + (MTL_MOOD_FADE_DARK - MTL_MOOD_FADE_LIT) * dark;
	const float n = mtl_mood_lift(y + (mtl_mood_night(r, g, b) - y) * MTL_MOOD_NIGHT * dark);
	float up = (y > 0.0f) ? n / y : 0.0f;
	mtl_mood_rgb_t o;

	/* never more than the lift gives a grey: a dark blue is not made a light */
	if (!(up < 1.0f + MTL_MOOD_LIFT))
	{
		up = 1.0f + MTL_MOOD_LIFT;
	}

	o.r = r + ((r * up + (n - r * up) * fade) * (1.0f + (MTL_MOOD_COLD_R - 1.0f) * dark) - r) * w;
	o.g = g + ((g * up + (n - g * up) * fade) * (1.0f + (MTL_MOOD_COLD_G - 1.0f) * dark) - g) * w;
	o.b = b + ((b * up + (n - b * up) * fade) * (1.0f + (MTL_MOOD_COLD_B - 1.0f) * dark) - b) * w;
	return o;
}

static inline mtl_mood_rgb_t
mtl_mood_light(float r, float g, float b, float k)
{
	const float y = mtl_mood_luma(r, g, b);
	mtl_mood_rgb_t o;

	o.r = r + (y * 0.86f - r) * k;
	o.g = g + (y * 1.0245f - g) * k;
	o.b = b + (y * 1.17f - b) * k;
	return o;
}

/*
 * What walls give back to a traced model (FIX585), by the walls' rule
 * (rm_rtlive.metal): at lift times its strength, the scale that the walls'
 * returned light has; of that what mtl_mood_back leaves, all of the weak
 * and the share of the strong; and the share cool of its warmth out.
 */
static inline mtl_mood_rgb_t
mtl_mood_room(float r, float g, float b, float lift, float share, float cool)
{
	const float k = lift * mtl_mood_back(mtl_mood_luma(r, g, b) * lift, share, MTL_MOOD_LIVE_KNEE);

	return mtl_mood_light(r * k, g * k, b * k, cool);
}

/*
 * A model's light with the mood: the light of the room where it stands,
 * which is what a model has where no lamp reaches it. It loses warmth as
 * the other lights do (MTL_MOOD_MODEL), is a little stronger than the
 * room's (MTL_MOOD_MODEL_GAIN) and never less than a cold floor
 * (MTL_MOOD_MODEL_FLOOR): the walls of a dark room are darker with the
 * mood, and a monster before them is still seen as a shape.
 */
static inline mtl_mood_rgb_t
mtl_mood_model(float r, float g, float b, float s)
{
	mtl_mood_rgb_t o = mtl_mood_light(r, g, b, mtl_mood_cool(MTL_MOOD_MODEL, s));
	const float gain = 1.0f + (MTL_MOOD_MODEL_DIM - 1.0f) * s, least = MTL_MOOD_MODEL_FLOOR * s;
	float y;

	o.r *= gain;
	o.g *= gain;
	o.b *= gain;
	y = mtl_mood_luma(o.r, o.g, o.b);

	if (!(y >= least))
	{
		const float add = least - ((y > 0.0f) ? y : 0.0f);

		o.r += add * 0.86f;
		o.g += add * 1.0245f;
		o.b += add * 1.17f;
	}

	return o;
}

/*
 * The stock light of a model with the mood (FIX585): the room's part
 * (r, g, b: the lightmap's under it) as mtl_mood_model has it, and what
 * the moving lights add (fr, fg, fb: a shot, an explosion, a bolt) whole.
 * A part that is under nothing or no number adds nothing.
 */
static inline mtl_mood_rgb_t
mtl_mood_model_lit(float r, float g, float b, float fr, float fg, float fb, float s)
{
	mtl_mood_rgb_t o = mtl_mood_model(r, g, b, s);

	o.r += (fr > 0.0f) ? fr : 0.0f;
	o.g += (fg > 0.0f) ? fg : 0.0f;
	o.b += (fb > 0.0f) ? fb : 0.0f;
	return o;
}

#ifndef __METAL_VERSION__
/* a traced model's numbers of a view (rm_rtm_params_t): see mtl_mood_traced */
typedef struct
{
	float lift;    /* what the bounce is multiplied with before the walls' rule */
	float share;   /* of strong returned light, what is left (mtl_mood_back) */
	float cool;    /* the share of its warmth that the returned light loses; 0: the bounce is left as it is */
	float flash;   /* a moving light's strength on a model over its strength on a wall */
} mtl_mood_traced_t;

/*
 * A traced model's numbers (FIX585) at the mood's strength s, where the
 * walls' returned light has `scale` times the stock bounce's strength
 * (r_rt_live_scale; 0 or less: no r_rt_live). Without the mood or without
 * r_rt_live: 1, 1, 0, 1, with which the model's light is not touched. With
 * both: the walls' share and cold, the lift by the strength, and a moving
 * light as much stronger as the walls' is weaker (MTL_MOOD_FLASH). The
 * host's alone.
 */
static inline mtl_mood_traced_t
mtl_mood_traced(float s, float scale)
{
	mtl_mood_traced_t o = {1.0f, 1.0f, 0.0f, 1.0f};

	if ((s > 0.0f) && (scale > 0.0f))
	{
		o.lift = (scale > 1.0f) ? mtl_mood_mix(1.0f, 1.0f + (scale - 1.0f) * MTL_MOOD_MODEL_LIFT, s) : 1.0f;
		o.share = mtl_mood_share(MTL_MOOD_LIVE, s);
		o.cool = mtl_mood_cool(MTL_MOOD_BACK, s);
		o.flash = 1.0f / mtl_mood_share(MTL_MOOD_FLASH, s);
	}

	return o;
}
#endif

#endif
