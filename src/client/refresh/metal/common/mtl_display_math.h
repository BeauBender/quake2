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
 * The display of a screen, sharp (TASK452): how much of its larger
 * picture a pixel of the frame shows, and the raster of the display. One
 * text for rm_gbuf.metal and for the host test
 * (tests/unit/test_rm_displays.c); after common/mtl_shader_math.h.
 *
 * All of it goes by two numbers: how many texels of the game's own picture
 * a pixel covers, and how wide the thing is that the larger picture draws
 * there, which that picture says itself. A sign is a sign while its stroke
 * is wider than a pixel and a half, and the bar that the game has for it
 * from there on. From afar nothing of this file is in the pixel: it is the
 * game's picture, as without r_screens_sharp, so nothing can flicker there
 * that did not.
 *
 * =======================================================================
 */

#ifndef MTL_DISPLAY_MATH_H
#define MTL_DISPLAY_MATH_H

/*
 * What is drawn is width of a texel wide (the larger picture's alpha: a
 * sign's stroke, 1 for an outline, 0 for the frame round the glass). The
 * larger picture alone where that is MTL_DISPLAY_STROKE + MTL_DISPLAY_HAND
 * pixels or more, the game's own alone under MTL_DISPLAY_STROKE -
 * MTL_DISPLAY_HAND: the hand-over is short, so a sign and the bar that
 * stands for it are not seen together. No pixel that covers
 * MTL_DISPLAY_FAR texels has any of the larger picture, whatever is drawn.
 */
#define MTL_DISPLAY_STROKE 1.5f
#define MTL_DISPLAY_HAND 0.25f
#define MTL_DISPLAY_FAR 0.8f

/* the least width that a pixel under the glass says (RM_DISPLAY_CODE of 255): under it, the pixel is part frame */
#define MTL_DISPLAY_LEAST 0.25f

/* the raster: lines a texel, how much darker a line is than what is between two, and in texels a pixel of the view where it is all there (a line six pixels high) and gone (three) */
#define MTL_DISPLAY_LINES 4.0f
#define MTL_DISPLAY_RASTER 0.3f
#define MTL_DISPLAY_RASTER_ALL 0.0416667f
#define MTL_DISPLAY_RASTER_NONE 0.0833333f

static inline float
mtl_display_step(float lo, float hi, float x)
{
	float t = (x - lo) / (hi - lo);

	if (!(t > 0.0f))
	{
		return 0.0f;
	}

	t = (t > 1.0f) ? 1.0f : t;
	return t * t * (3.0f - 2.0f * t);
}

/* how much of the larger picture a pixel shows that covers texels of the game's, where what is drawn is width wide */
static inline float
mtl_display_sharp(float texels, float width)
{
	const float lo = (MTL_DISPLAY_STROKE - MTL_DISPLAY_HAND) * texels, hi = (MTL_DISPLAY_STROKE + MTL_DISPLAY_HAND) * texels;
	float t;

	if (!(width > lo) || !(texels < MTL_DISPLAY_FAR))
	{
		return 0.0f;
	}

	if (!(width < hi))
	{
		return 1.0f;
	}

	t = (width - lo) / (hi - lo);
	return t * t * (3.0f - 2.0f * t);
}

/* how much of a pixel of the larger picture is glass, by the width it says */
static inline float
mtl_display_glass(float width)
{
	return (width < MTL_DISPLAY_LEAST) ? width / MTL_DISPLAY_LEAST : 1.0f;
}

/*
 * The texels that a pixel of the frame covers, of those that a pixel of the
 * view covers: view is the view's pixels for each of the frame's, 0.5 where
 * a scaler makes the frame twice the view's size out of views that are
 * drawn a part of a pixel apart. Anything but a part of 1 is 1.
 */
static inline float
mtl_display_frame(float texels, float view)
{
	return texels * (((view > 0.0f) && (view < 1.0f)) ? view : 1.0f);
}

/*
 * What a pixel v texels down the picture keeps of its light under the
 * raster: all of it on a line, MTL_DISPLAY_RASTER less between two, and
 * all of it everywhere once a line is too small to be seen.
 */
/* the raster at v texels down the picture, for a pixel of the view that covers texels: less on a line and as much more between two, so it takes no light */
static inline float
mtl_display_raster(float v, float texels)
{
	const float depth = (texels > 0.0f) ? MTL_DISPLAY_RASTER * mtl_display_step(-MTL_DISPLAY_RASTER_NONE, -MTL_DISPLAY_RASTER_ALL, -texels) : 0.0f;

	return 1.0f - depth * 0.5f * MTL_SIN(6.2831853f * v * MTL_DISPLAY_LINES);
}

#endif
