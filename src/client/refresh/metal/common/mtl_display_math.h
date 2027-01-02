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
 * picture a pixel of the view shows, which of that picture's sizes, and
 * the raster of the display. One text for rm_gbuf.metal and for the host
 * test (tests/unit/test_rm_displays.c); after common/mtl_shader_math.h.
 *
 * All of it goes by one number: how many texels of the game's own picture
 * a pixel of the view covers, the longer way. From afar that is many, and
 * then nothing of this file is in the pixel: it is the game's picture, as
 * without r_screens_sharp, so nothing can flicker there that did not.
 *
 * =======================================================================
 */

#ifndef MTL_DISPLAY_MATH_H
#define MTL_DISPLAY_MATH_H

/* the larger picture alone up to MTL_DISPLAY_NEAR texels a pixel, the game's own alone from MTL_DISPLAY_FAR */
#define MTL_DISPLAY_NEAR 0.25f
#define MTL_DISPLAY_FAR 0.5f

/* the raster: MTL_DISPLAY_LINES lines a texel, MTL_DISPLAY_RASTER darker between two of them */
#define MTL_DISPLAY_LINES 4.0f
#define MTL_DISPLAY_RASTER 0.3f
/* all of it while a line is MTL_DISPLAY_RASTER_ALL pixels high, none under MTL_DISPLAY_RASTER_NONE: it never beats with the view's pixels */
#define MTL_DISPLAY_RASTER_ALL 6.0f
#define MTL_DISPLAY_RASTER_NONE 3.0f

/* 0 to 1, smooth, for x from lo to hi; 0 for what is no number */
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

/* the share of the larger picture in a pixel that covers that many texels */
static inline float
mtl_display_sharp(float texels)
{
	return 1.0f - mtl_display_step(MTL_DISPLAY_NEAR, MTL_DISPLAY_FAR, texels);
}

/*
 * Which of the larger picture's sizes the pixel reads, 0 the whole one and
 * each next one half of it: the one whose pixels are as large as the
 * view's, for a picture of scale pixels a texel. Never under 0.
 */
static inline float
mtl_display_level(float texels, float scale)
{
	const float px = texels * scale;
	float level = 0.0f, size = 1.0f;

	/* the logarithm of base two, by halves: the same on the host and in the shader to the last bit */
	while ((px > size * 2.0f) && (level < 12.0f))
	{
		size *= 2.0f;
		level += 1.0f;
	}

	return (px > size) ? level + (px - size) / size : level;
}

/*
 * What a pixel v texels down the picture keeps of its light under the
 * raster: all of it on a line, MTL_DISPLAY_RASTER less between two, and
 * all of it everywhere once a line is too small to be seen.
 */
static inline float
mtl_display_raster(float v, float texels)
{
	const float high = 1.0f / (texels * MTL_DISPLAY_LINES);   /* a line's height in the view's pixels */
	const float depth = (texels > 0.0f) ? MTL_DISPLAY_RASTER * mtl_display_step(MTL_DISPLAY_RASTER_NONE, MTL_DISPLAY_RASTER_ALL, high) : 0.0f;

	return 1.0f - depth * (0.5f + 0.5f * MTL_SIN(6.2831853f * v * MTL_DISPLAY_LINES));
}

#endif
