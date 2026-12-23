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
 * The one safe-area rule (FIX293), which ref_metal (rm_pure.c: rm_safe_insets,
 * rm_present_region_in, used by rm_sdl.c and the back end) and the touch
 * overlay (src/client/input/touch.c: Touch_ToViddef) both follow: the insets
 * in pixels from SDL's safe rectangle, each edge rounded to the nearest pixel
 * and kept in the window, and the present, which puts the frame 1:1 on the
 * bottom-left corner of the rectangle and copies only the overlap. On iPhone and
 * iPad the frame is the window, and viddef lies at that place in it (TASK352,
 * rm_frame_layout). On iPhone and iPad SDL's rectangle is first moved in to the
 * insets that keep clear of the rounded corners (rm_safe_area_corners, FIX421;
 * rm_safe_window.h reads them). Header-only:
 * static inline code compiled into each module on its own, so neither links a
 * symbol of the other and no module API changes. No Metal, no SDL, no engine
 * state. tests/metal/rm_safe_area_parity_test.c links both callers and holds
 * them to the same placement.
 *
 * The overlay following it is right only over a picture ref_metal placed
 * (TASK309, AR-12): the builds that reach Touch_ToViddef, iOS and visionOS,
 * come from the Makefile's iOS block, which sets override STATIC_RENDERER :=
 * metal. No build error checks it; tests/check-ios.sh expects ref_metal's
 * object. With another renderer there, the rules may differ.
 *
 * =======================================================================
 */

#ifndef RM_SAFE_AREA_H
#define RM_SAFE_AREA_H

#include <math.h>
#include <string.h>

/*
 * The rows and the column of a present blit (rm_present_region): the
 * columns start at 0 in the frame; in the drawable at dst_x, the safe
 * rectangle's left edge (0 without an inset).
 */
typedef struct
{
	int src_y, dst_y;   /* the first row read from the frame, written in the drawable */
	int dst_x;
	int w, h;
} rm_present_t;

/* The pixels of the drawable outside its safe rectangle (iOS: the corners, the sensor housing, the home indicator), per side. */
typedef struct
{
	int left, top, right, bottom;
} rm_inset_t;

/* A safe rectangle of a window, in whole points, as SDL_GetWindowSafeArea gives it. */
typedef struct
{
	int x, y, w, h;
} rm_safe_rect_t;

/*
 * Moves the sides of safe, in a window of w by h points, in to the
 * corner-aware insets corner (left, top, right, bottom in points, FIX421): the
 * larger of the two on each side, a part of a point rounded up as SDL rounds.
 * corner clears the corners from the sides only, for content with a margin of
 * its own above and below. This content has none, so when a side was moved in,
 * the top and the bottom go in as far: then the rectangle's corner lies on the
 * diagonal of the curve. How far is the smaller of the two sides, whichever was
 * moved: iPadOS moves one for its window controls, further than its corner asks
 * and on a display with square corners too, which would put the HUD and the
 * crosshair out of the middle. A value that is not finite is none. Without
 * corner, or when nothing would be left, safe stays as it is.
 */
static inline void
rm_safe_area_corners(int w, int h, rm_safe_rect_t *safe, const float *corner)
{
	const int was[4] = { safe->x, safe->y, w - safe->x - safe->w, h - safe->y - safe->h };
	float in[4], side;
	int i;

	for (i = 0; i < 4; i++)
	{
		in[i] = (float)was[i];

		if (corner && isfinite(corner[i]) && (corner[i] > in[i]))
		{
			in[i] = ceilf(corner[i]);
		}
	}

	side = ((in[0] > (float)was[0]) || (in[2] > (float)was[2])) ? fminf(in[0], in[2]) : 0;
	in[0] = fmaxf(side, (float)was[0]);
	in[2] = fmaxf(side, (float)was[2]);
	in[1] = fmaxf(in[1], side);
	in[3] = fmaxf(in[3], side);

	if (!corner || (in[0] + in[2] >= (float)w) || (in[1] + in[3] >= (float)h))
	{
		return;
	}

	safe->x = (int)in[0];
	safe->y = (int)in[1];
	safe->w = w - (int)in[0] - (int)in[2];
	safe->h = h - (int)in[1] - (int)in[3];
}

/* v in points to the nearest pixel; 0 when v is not finite or is not above 0, the side when it is not below it */
static inline int
rm_edge_px(float v, float density, int side)
{
	float px = v * density;

	if (!(px > 0.0f))
	{
		return 0;
	}

	if (!(px < (float)side))
	{
		return side;
	}

	return (int)(px + 0.5f);
}

/* rm_safe_insets (rmb.h) */
static inline int
rm_safe_area_insets(float x, float y, float w, float h, float density, int pw, int ph, rm_inset_t *out)
{
	int l, t, r, b;

	memset(out, 0, sizeof(*out));

	if (!(density > 0.0f) || (pw <= 0) || (ph <= 0) || !(w > 0.0f) || !(h > 0.0f))
	{
		return 0;
	}

	l = rm_edge_px(x, density, pw);
	t = rm_edge_px(y, density, ph);
	r = pw - rm_edge_px(x + w, density, pw);
	b = ph - rm_edge_px(y + h, density, ph);

	if ((r < 0) || (b < 0) || (l + r >= pw) || (t + b >= ph))
	{
		return 0;
	}

	out->left = l;
	out->top = t;
	out->right = r;
	out->bottom = b;
	return 1;
}

/* rm_present_region_in (rmb.h) */
static inline int
rm_safe_area_region(int tw, int th, int dw, int dh, const rm_inset_t *in, rm_present_t *out)
{
	long sw, sh;

	memset(out, 0, sizeof(*out));

	if ((tw <= 0) || (th <= 0) || (dw <= 0) || (dh <= 0) || !in)
	{
		return 0;
	}

	if ((in->left < 0) || (in->top < 0) || (in->right < 0) || (in->bottom < 0))
	{
		return 0;
	}

	/* the safe rectangle, each side measured from the drawable's edge; the sums in long, so they cannot wrap */
	sw = (long)dw - in->left - in->right;
	sh = (long)dh - in->top - in->bottom;

	if ((sw <= 0) || (sh <= 0))
	{
		return 0;
	}

	out->w = (tw < sw) ? tw : (int)sw;
	out->h = (th < sh) ? th : (int)sh;
	/* the bottom rows of both: GL's origin is the framebuffer's bottom-left corner, here the rectangle's */
	out->src_y = th - out->h;
	out->dst_x = in->left;
	out->dst_y = in->top + (int)sh - out->h;
	return 1;
}

#endif
