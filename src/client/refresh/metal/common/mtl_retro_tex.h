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
 * The pure part of ref_metal's Retro texture upload and its low-resolution
 * 3D view (TASK185, PM3; docs/plans/presentation-modes.md, sections 5.2):
 * the texels of an image quantized to RGB565 (opaque) or ARGB4444 (with
 * alpha) with the 4 x 4 ordered dither of mtl_retro_math.h and kept in 8
 * bits a channel (the existing BGRA8 textures hold them), the sides as
 * powers of two of at most 256 with id's resampling (TASK186), the
 * sampler's filter name and the 3D view's scale for 480 lines.
 * Plain C99, no engine state; tests/metal/rm_retro_tex_test.c runs it.
 *
 * =======================================================================
 */

#ifndef MTL_RETRO_TEX_H
#define MTL_RETRO_TEX_H

#include <stddef.h>

#include "mtl_retro_math.h"

/* the board's texture limit, a side in texels */
#define MTL_RETRO_TEX_CAP 256

/* the 3D view's height in lines (the window's aspect is kept) */
#define MTL_RETRO_LINES 480

/* gl_texturemode's value under Retro: bilinear magnification, the nearest mip level (R_TextureMode's table) */
#define MTL_RETRO_TEXMODE "GL_LINEAR_MIPMAP_NEAREST"

/*
 * The texels px (w by h, 4 bytes each, alpha last) quantized in place.
 * Opaque images (alpha 0) go to RGB565: 5, 6 and 5 bits. Images with alpha
 * go to ARGB4444: 4 bits each, the alpha too, so 0 and 255 stay as they
 * are. The dither rank is the texel's (x, y) in the image.
 */
static inline void
mtl_retro_tex_quantize(unsigned char *px, int w, int h, int alpha)
{
	int x, y;

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			unsigned char *p = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
			const unsigned r = mtl_retro_bayer((unsigned)x, (unsigned)y);

			p[0] = (unsigned char)mtl_retro_quant(p[0], alpha ? 4u : 5u, r);
			p[1] = (unsigned char)mtl_retro_quant(p[1], alpha ? 4u : 6u, r);
			p[2] = (unsigned char)mtl_retro_quant(p[2], alpha ? 4u : 5u, r);

			if (alpha)
			{
				p[3] = (unsigned char)mtl_retro_quant(p[3], 4u, r);
			}
		}
	}
}

/*
 * The side id's renderer uploads for a side of n texels (GL_Upload32 of its
 * gl_image.c): the power of two at or above n, with down (an image with mip
 * levels, gl_round_down 1) the one below it when n is none, at most 256.
 */
static inline int
mtl_retro_side(int n, int down)
{
	int s = 1;

	while ((s < n) && (s < 2 * MTL_RETRO_TEX_CAP))
	{
		s <<= 1;
	}

	if (down && (s > n))
	{
		s >>= 1;
	}

	return (s > MTL_RETRO_TEX_CAP) ? MTL_RETRO_TEX_CAP : s;
}

/*
 * in (w by h, 4 bytes a texel) resampled into out (ow by oh) as id's
 * renderer does (GL_ResampleTexture of its gl_image.c): each texel is the
 * average, rounded down, of the four at a quarter and three quarters of its
 * width and height in the image, whatever the ratio of the two sizes.
 */
static inline void
mtl_retro_resample(const unsigned char *in, int w, int h, unsigned char *out, int ow, int oh)
{
	const size_t step = ((size_t)w << 16) / (size_t)ow;
	int x, y, c;

	for (y = 0; y < oh; y++)
	{
		const unsigned char *r1 = in + (size_t)w * (size_t)((y + 0.25) * h / oh) * 4;
		const unsigned char *r2 = in + (size_t)w * (size_t)((y + 0.75) * h / oh) * 4;

		for (x = 0; x < ow; x++, out += 4)
		{
			const size_t x1 = (((step >> 2) + (size_t)x * step) >> 16) * 4;
			const size_t x2 = ((3 * (step >> 2) + (size_t)x * step) >> 16) * 4;

			for (c = 0; c < 4; c++)
			{
				out[c] = (unsigned char)((r1[x1 + c] + r1[x2 + c] + r2[x1 + c] + r2[x2 + c]) >> 2);
			}
		}
	}
}

/*
 * The fraction of the target's height the 3D view is drawn at: 480 lines
 * over fh, 1 (no scaling) for a target of 480 lines or fewer. The width
 * follows by the same fraction, the window's aspect.
 */
static inline float
mtl_retro_view_scale(int fh)
{
	return (fh > MTL_RETRO_LINES) ? (float)MTL_RETRO_LINES / (float)fh : 1.0f;
}

#endif
