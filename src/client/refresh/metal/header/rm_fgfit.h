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
 * The sizes of frame generation (TASK416, r_metalfx_interp) and the fit
 * of the view's depth and motion to them. Pure: no Metal, no engine.
 * rm_shaders.metal's rm_fragment_fg_fit holds the same struct and the
 * same block (rm_fg_fit_block); tests/metal/rmb_fgfit_probe.m holds the
 * shader to this file, tests/metal/rm_fgpace_test.c walks the sizes.
 *
 * THE RULE: the depth and the motion MTLFXFrameInterpolator is given are
 * never larger than the picture it interpolates. Measured (TASK416, a
 * pattern that moves 8 to 320 pixels a frame, the true picture half way
 * known): with depth and motion of the picture's size, or of 1/2 or 3/4
 * of it, the motion in pixels of their own size and motionVectorScale 1,
 * the output is the true picture at every speed; with depth and motion
 * 1.5 or 2 times the picture's size it is wrong at every speed and at
 * every motionVectorScale tried (0.5, 2/3, 1, 2), and reads like a guess
 * made without the motion: torn walls and ragged edges in a turn. The
 * descriptor takes the larger size without an error.
 *
 * So a view whose depth and motion are larger than the interpolated
 * picture (a look without a scaler, where they are the frame's size and
 * the picture is half of it; a scaler at more than 0.5) has both brought
 * to the picture's size first: each pixel takes the depth and the motion
 * of ONE source pixel of the block it covers, the one nearest to the
 * camera, so a thin or near thing keeps its own motion and a depth never
 * goes with another pixel's motion, and the motion is scaled to pixels of
 * the new size. Depth and motion that are no larger go in as they are.
 *
 * =======================================================================
 */

#ifndef RM_FGFIT_H
#define RM_FGFIT_H

#define RM_FG_FIT_SPAN 3   /* a block reaches at most this many pixels past its first, each way */

/* rm_fragment_fg_fit's constants (rm_shaders.metal's rm_fg_fit_t: float2, float2, int2, int2) */
typedef struct
{
	float ratio[2];   /* the source's size over the target's */
	float scale[2];   /* the target's size over the source's: the motion in pixels of the target */
	int last[2];      /* the source's last pixel */
	int span[2];      /* RM_FG_FIT_SPAN; 0: the block's first pixel alone, plain nearest */
} rm_fg_fit_t;

/* the interpolated picture of a frame of fw x fh: half of it each way, rounded up */
static inline void
rm_fg_picture(int fw, int fh, int *pw, int *ph)
{
	*pw = (fw + 1) / 2;
	*ph = (fh + 1) / 2;
}

/* the rule: 1 when depth and motion of iw x ih may go to an interpolator of a pw x ph picture as they are */
static inline int
rm_fg_fits(int iw, int ih, int pw, int ph)
{
	return (iw > 0) && (ih > 0) && (iw <= pw) && (ih <= ph);
}

/* the size of the depth and motion the interpolator is made for and given: the view's, or the picture's when those are larger */
static inline void
rm_fg_input(int iw, int ih, int pw, int ph, int *w, int *h)
{
	const int fits = rm_fg_fits(iw, ih, pw, ph);

	*w = fits ? iw : pw;
	*h = fits ? ih : ph;
}

static inline void
rm_fg_fit(int iw, int ih, int pw, int ph, rm_fg_fit_t *u)
{
	u->ratio[0] = (float)iw / (float)pw;
	u->ratio[1] = (float)ih / (float)ph;
	u->scale[0] = (float)pw / (float)iw;
	u->scale[1] = (float)ph / (float)ih;
	u->last[0] = iw - 1;
	u->last[1] = ih - 1;
	u->span[0] = u->span[1] = RM_FG_FIT_SPAN;
}

/* along one axis: the source pixels first..last that target pixel q covers (the shader's lines, in C) */
static inline void
rm_fg_fit_block(int q, float ratio, int last_px, int span, int *first, int *last)
{
	int a = (int)((float)q * ratio), b = (int)ceilf((float)(q + 1) * ratio) - 1;

	a = (a < last_px) ? a : last_px;
	b = (b > a) ? b : a;
	b = (b < a + span) ? b : a + span;
	b = (b < last_px) ? b : last_px;
	*first = a;
	*last = b;
}

#endif /* RM_FGFIT_H */
