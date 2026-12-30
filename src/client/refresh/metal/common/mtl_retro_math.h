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
 * The per-pixel arithmetic of ref_metal's Retro post-process (TASK184,
 * PM2; docs/plans/presentation-modes.md, section 5.1) that the fragment
 * shaders (rm_fragment_retro_fetch, _quant, _box and _end in
 * rm_shaders.metal, TASK201, TASK186) and the host test
 * (tests/metal/rm_rtgate_test.c) share: the 4 x 4 ordered (Bayer) threshold of a pixel, a channel of 8 bits
 * quantized to 5 or 6 bits with it (RGB565, as a 16-bit frame buffer
 * stored it), the byte read back from the filter's scratch target, the
 * two boards' output filter with its threshold (TASK186) and the gamma
 * curve's exponent. Integer arithmetic on 8-bit values, so the shader and
 * the test give the same bytes. Plain C99 and Metal Shading Language alike.
 *
 * =======================================================================
 */

#ifndef MTL_RETRO_MATH_H
#define MTL_RETRO_MATH_H

/* the gamma curves r_retro_gamma selects: none, then two exponents (mtl_retro_gamma) */
#define MTL_RETRO_CURVES 3

/* the board whose output filter r_retro_filter selects (mtl_retro_board) */
#define MTL_RETRO_NO_FILTER 0
#define MTL_RETRO_VOODOO3 1
#define MTL_RETRO_VOODOO2 2

/*
 * The alpha that the passes over a view leave (TASK186): its pixels are
 * quantized and filtered, and the pass at the frame's end gives them the
 * curve alone. A draw of the 2D layer over one leaves more (its own alpha
 * squared, or 1), and the last pass takes that pixel through all of it. A
 * draw too faint to leave 1 of 255 changes the colour by 4 % at most.
 */
#define MTL_RETRO_DONE 0.0f

/* what the passes give their shaders (buffer 0): the rectangle in pixels, the board and, for the last pass, the curve's exponent */
typedef struct
{
	int x, y, w, h;
	int board;
	float expo;
} mtl_retro_args_t;

/*
 * The 4 x 4 Bayer rank, 0 to 15, of the pixel (x, y): the bits of x ^ y
 * and y interleaved and reversed, so row 0 reads 0 8 2 10, row 1 12 4 14
 * 6, row 2 3 11 1 9 and row 3 15 7 13 5.
 */
static inline unsigned
mtl_retro_bayer(unsigned x, unsigned y)
{
	unsigned a = (x ^ y) & 3u, b = y & 3u;

	return ((a & 1u) << 3) | ((b & 1u) << 2) | ((a >> 1) << 1) | (b >> 1);
}

/*
 * The 8-bit channel c quantized to bits (5 or 6) with the Bayer rank r
 * as its threshold, floor(c / 255 * L + (r + 0.5) / 16) for L = 2^bits -
 * 1, and widened back to 8 bits, the level's nearest byte.
 */
static inline unsigned
mtl_retro_quant(unsigned c, unsigned bits, unsigned r)
{
	unsigned l = (1u << bits) - 1u;
	unsigned k = (32u * (c > 255u ? 255u : c) * l + (2u * (r & 15u) + 1u) * 255u) / (32u * 255u);

	return (k * 255u + l / 2u) / l;
}

/* the average of four quantized bytes, rounded */
static inline unsigned
mtl_retro_box(unsigned a, unsigned b, unsigned c, unsigned d)
{
	return (a + b + c + d + 2u) / 4u;
}

/* r_retro_filter's value as a board: 0 no filter, 2 the Voodoo2, any other the Voodoo3 */
static inline int
mtl_retro_board(float v)
{
	return (v == 0.0f) ? MTL_RETRO_NO_FILTER : (v == 2.0f) ? MTL_RETRO_VOODOO2 : MTL_RETRO_VOODOO3;
}

/*
 * Where the neighbour k (0 to 2) of the output filter is, right of the
 * pixel and below it: the Voodoo3's 2 x 2 has the right, the lower and the
 * lower right one. The Voodoo2's 4 x 1 has the next three to the right:
 * no source gives that board's kernel, and this is the Banshee's 4 x 1 as
 * its specification describes the edges (docs/runbook/TASK186.md).
 */
static inline unsigned
mtl_retro_tap_x(int board, int k)
{
	return (board == MTL_RETRO_VOODOO2) ? (unsigned)k + 1u : (k == 1) ? 0u : 1u;
}

static inline unsigned
mtl_retro_tap_y(int board, int k)
{
	return ((board == MTL_RETRO_VOODOO2) || (k == 0)) ? 0u : 1u;
}

/* the threshold of channel ch (0 red, 1 green, 2 blue) that 3dfx's drivers set: 16/8/16 on the Voodoo3, 8/4/8 on the Voodoo2 */
static inline unsigned
mtl_retro_delta(int board, int ch)
{
	const unsigned d = (board == MTL_RETRO_VOODOO2) ? 8u : 16u;

	return (ch == 1) ? d / 2u : d;
}

/*
 * The channel ch of a neighbour n as the filter reads it: the pixel's own
 * when the two differ by more than the threshold. Both are compared as the
 * 16-bit frame buffer has them, 5 or 6 bits with zeros below, so a level is
 * 8 or 4 and a threshold two levels (Voodoo3) or one (Voodoo2) wherever
 * they lie; the widened bytes are 8 or 9 apart, 4 or 5.
 */
static inline unsigned
mtl_retro_tap(int board, int ch, unsigned own, unsigned n)
{
	const unsigned zeros = (ch == 1) ? 2u : 3u;
	const unsigned a = (own >> zeros) << zeros, b = (n >> zeros) << zeros;

	return (((a > b) ? a - b : b - a) > mtl_retro_delta(board, ch)) ? own : n;
}

/* the output filter of channel ch: the pixel's quantized byte and its three neighbours' */
static inline unsigned
mtl_retro_filter(int board, int ch, unsigned own, unsigned a, unsigned b, unsigned c)
{
	return mtl_retro_box(own, mtl_retro_tap(board, ch, own, a), mtl_retro_tap(board, ch, own, b),
			mtl_retro_tap(board, ch, own, c));
}

/*
 * TASK201: the byte of a channel read back as its 0 to 1 value v, the
 * nearest of v * 255 with v clamped. The filter's first pass stores each
 * quantized byte k as k / 255 in a target of the frame's format and its
 * second pass reads it back with this, so k comes back exact.
 */
static inline unsigned
mtl_retro_byte(float v)
{
	const float s = (v < 0.0f) ? 0.0f : (v > 1.0f) ? 1.0f : v;

	return (unsigned)(s * 255.0f + 0.5f);
}

/* the exponent the curve applies to a byte's 0 to 1 value: 1 for none (0) and a curve out of range */
static inline float
mtl_retro_gamma(int curve)
{
	return (curve == 1) ? (1.0f / 1.15f) : (curve == 2) ? (1.0f / 1.3f) : 1.0f;
}

/* the exponent of the frame's last pass: the curve's with vid_gamma (above 0), which Retro keeps out of its textures (TASK186) */
static inline float
mtl_retro_expo(int curve, float gamma)
{
	return mtl_retro_gamma(curve) / gamma;
}

#endif
