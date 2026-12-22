/*
 * FIX293: the touch overlay and ref_metal share one safe-area rule. The overlay
 * (src/client/input/touch.c: Touch_ToViddef) is drawn over the zone a finger
 * hits; the frame is put into the window by the renderer (rm_pure.c:
 * rm_safe_insets, rm_present_region_in). One host binary built by
 * tests/check-ref-metal.sh links both real files: over a table of windows,
 * densities, safe rectangles and frame sizes (the frame is not always the
 * safe rectangle: it lags a rotation or a resize), every corner of a zone
 * must land at the frame position of the window pixel the renderer shows
 * there.
 *
 * Each side is given its inputs in the form its call site takes them (TASK309,
 * AR-11), not one shared set:
 *  - the renderer (rm_sdl.c: RI_GetSafeInsets) gets SDL_GetWindowSafeArea's
 *    integer SDL_Rect, cast to float, with the density and the size in pixels;
 *    when the window or the rectangle is not there, it takes no inset;
 *  - the overlay (input/sdl3.c: IN_TouchSync, then Touch_ToViddef) gets the
 *    same integer rectangle, all 0 when SDL has none, and Touch_SafeRect,
 *    which IN_TouchSync calls, turns an empty one into the whole window as
 *    pw / density by ph / density, which the renderer meets with no inset.
 *    The window in whole points, (int)(pw / density), is its other argument:
 *    in the "probe" rows it times the density falls short of the size in
 *    pixels (FIX399).
 */

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "../../input/header/touch.h"

/* the one engine symbol shared.c, which rm_pure.c links, leaves out */
void
Com_Printf(const char *fmt, ...)
{
	(void)fmt;
}

static int checks, failures;

#define CHECK(cond, ...) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__); \
			printf("\n"); \
		} \
	} while (0)

typedef struct
{
	const char *name;
	int pw, ph;
	float density;
	int has_safe;		/* SDL_GetWindowSafeArea gave a rectangle (else it failed) */
	int sx, sy, sw, sh;	/* the safe rectangle, whole points, as SDL_Rect holds it */
	int tw, th;		/* the frame */
	float corner[4];	/* the corner-aware insets, points; 0 without one */
} win_t;

static const win_t wins[] = {
	/* AR-01's probe: 2000x1000 at density 2, safe (50, 0, 900, 500) */
	{ "AR-01, frame = safe", 2000, 1000, 2.0f, 1, 50, 0, 900, 500, 1800, 1000 },
	{ "AR-01, frame 1600x900", 2000, 1000, 2.0f, 1, 50, 0, 900, 500, 1600, 900 },
	{ "AR-01, frame 2000x1000", 2000, 1000, 2.0f, 1, 50, 0, 900, 500, 2000, 1000 },
	/* the iPhone 15 Pro Max landscape and a frame that lags to the window */
	{ "iPhone 15 Pro Max", 2796, 1290, 3.0f, 1, 59, 0, 814, 410, 2442, 1110 },
	{ "iPhone 15 Pro Max, frame = window", 2796, 1290, 3.0f, 1, 59, 0, 814, 410, 2796, 1290 },
	{ "iPhone 15 Pro Max, small frame", 2796, 1290, 3.0f, 1, 59, 0, 814, 410, 800, 600 },
	{ "iPhone Duo portrait, top inset", 1398, 2034, 3.0f, 1, 0, 11, 394, 560, 1182, 1932 },
	/* no inset, and densities that round */
	{ "no inset, density 1", 1024, 768, 1.0f, 1, 0, 0, 1024, 768, 1024, 768 },
	{ "no inset, frame smaller", 1024, 768, 1.0f, 1, 0, 0, 1024, 768, 640, 480 },
	{ "density 2.5, odd edges", 1001, 703, 2.5f, 1, 20, 3, 360, 270, 700, 500 },
	/* corner-aware insets (FIX421): viddef is the rectangle they leave */
	{ "iPhone Duo inner, corners", 2853, 2007, 3.0f, 1, 0, 0, 951, 635, 2757, 1857, { 16, 0, 16, 34 } },
	{ "iPhone Duo outer, corners", 2034, 1398, 3.0f, 1, 84, 0, 594, 432, 1728, 1242, { 84, 0, 17.33f, 34 } },
	{ "iPad Pro 11-inch, corners and window controls", 2420, 1668, 2.0f, 1, 0, 10, 1210, 804, 2384, 1608, { 66, 10, 9, 20 } },
	{ "iPad (9th generation), window controls alone", 2160, 1620, 2.0f, 1, 0, 10, 1080, 780, 2160, 1560, { 66, 10, 0, 20 } },
	/* a bad rectangle: the renderer uses no inset, the overlay the whole window */
	{ "empty safe rectangle", 1024, 768, 1.0f, 1, 0, 0, 0, 0, 1024, 768 },
	/* SDL gave no rectangle: the same, and a frame that lags */
	{ "no safe rectangle", 2000, 1000, 2.0f, 0, 0, 0, 0, 0, 1800, 1000 },
	{ "no safe rectangle, small frame", 1024, 768, 1.0f, 0, 0, 0, 0, 0, 640, 480 },
	/* FIX399: a height that is no whole number of points, none and empty */
	{ "probe: ph != h*density", 1000, 701, 2.5f, 0, 0, 0, 0, 0, 700, 500 },
	{ "probe: ph != h*density, empty rectangle", 1000, 701, 2.5f, 1, 0, 0, 0, 0, 700, 500 },
	{ "probe: portrait, no rectangle", 701, 1000, 2.5f, 0, 0, 0, 0, 0, 500, 700 }
};

static const float zones[][4] = {
	{ 0, 0, 100, 50 }, { 12.5f, 7.25f, 80, 120 }, { 300, 120.5f, 33.3f, 33.3f }, { 700, 300, 150, 90 }
};

/*
 * FIX421: the one rule for the corner-aware insets of iPhone and iPad
 * (rm_safe_area_corners). c is left, top, right, bottom in points.
 */
static int
corners(int w, int h, rm_safe_rect_t safe, float l, float t, float r, float b, int x, int y, int rw, int rh)
{
	const float c[4] = { l, t, r, b };

	rm_safe_area_corners(w, h, &safe, c);
	return (safe.x == x) && (safe.y == y) && (safe.w == rw) && (safe.h == rh);
}

static void
test_corners(void)
{
	const rm_safe_rect_t duo = { 0, 0, 951, 635 }, phone = { 62, 0, 750, 382 };
	const rm_safe_rect_t outer = { 84, 0, 594, 432 }, pad = { 0, 10, 1210, 804 };
	const rm_safe_rect_t pad9 = { 0, 10, 1080, 780 };
	rm_safe_rect_t r = phone;

	/* no corner value: the rectangle as SDL gives it */
	rm_safe_area_corners(874, 402, &r, NULL);
	CHECK(!memcmp(&r, &phone, sizeof(r)), "no corner value changed the rectangle");
	CHECK(corners(874, 402, phone, 0, 0, 0, 0, 62, 0, 750, 382), "corner values of 0");
	CHECK(corners(874, 402, phone, 62, 0, 62, 20, 62, 0, 750, 382), "the same corner values");

	/* larger: each side on its own, a part of a point rounded up as SDL rounds */
	CHECK(corners(951, 669, duo, 0, 18.2f, 0, 40, 0, 19, 951, 610), "larger above and below");

	/* a side moved in for its corners: as far in from the top and the bottom too, or the rectangle's corner stays in the curve */
	CHECK(corners(951, 669, duo, 16, 0, 16, 34, 16, 16, 919, 619), "the inner display of the iPhone Duo");
	CHECK(corners(678, 466, outer, 84, 0, 17.33f, 34, 84, 18, 576, 414), "the outer display: the right side alone");
	CHECK(corners(951, 669, duo, 7, 0, 0, 0, 0, 0, 951, 635), "larger on the left alone: no corner asks for it");
	CHECK(corners(678, 466, (rm_safe_rect_t){ 0, 0, 594, 432 }, 17.33f, 0, 84, 34, 18, 18, 576, 414), "the outer display turned: the left side alone");
	CHECK(corners(951, 669, duo, 40, 0, 40, 34, 40, 40, 871, 589), "the bottom too, when its inset is the smaller");
	/* the iPad's window controls move one side further than its corner asks: the smaller side counts, for both */
	CHECK(corners(1210, 834, pad, 66, 10, 9, 20, 9, 10, 1192, 804), "the window controls of an iPad");
	CHECK(corners(1210, 834, pad, 14, 10, 66, 20, 14, 14, 1182, 800), "the window controls on the right and a larger corner");
	/* on an iPad with square corners only the controls' side is moved, and nothing needs the room */
	CHECK(corners(1080, 810, pad9, 66, 10, 0, 20, 0, 10, 1080, 780), "the window controls of an iPad with square corners");
	CHECK(corners(1080, 810, pad9, 0, 10, 66, 20, 0, 10, 1080, 780), "the same with the controls on the right");

	/* smaller, or below 0: never less than the ordinary safe area */
	CHECK(corners(874, 402, phone, 10, -5, 61.5f, 3, 62, 0, 750, 382), "smaller corner values");

	/* not finite: that side keeps its inset, the others are taken */
	CHECK(corners(951, 669, duo, NAN, 12, INFINITY, -INFINITY, 0, 12, 951, 623), "values that are not finite");

	/* values that leave nothing, or wrap an int, leave the rectangle alone */
	CHECK(corners(951, 669, duo, 500, 0, 500, 0, 0, 0, 951, 635), "nothing left across");
	CHECK(corners(951, 669, duo, 0, 400, 0, 400, 0, 0, 951, 635), "nothing left down");
	CHECK(corners(951, 669, duo, 1e30f, 0, 1e30f, 0, 0, 0, 951, 635), "a value past an int");
	CHECK(corners(0, 0, duo, 30, 0, 30, 0, 0, 0, 951, 635), "no window");
}

/* the 2D rectangle of a target it does not fit, or of nothing, is the whole target (rm_2d_rect) */
static void
test_2d_rect(void)
{
	static const rm_inset_t bad[] = {
		{ 60, 0, 60, 0 }, { 0, 50, 0, 30 }, { 100, 0, 0, 0 }, { -1, 0, 0, 0 }, { 0, 0, 0, -4 }, { INT_MAX, 0, INT_MAX, 0 }
	};
	const rm_inset_t good = { 10, 4, 20, 6 };
	rm_viewport_t v;
	size_t i;

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		rm_2d_rect(100, 80, &bad[i], &v);
		CHECK(v.x == 0 && v.y == 0 && v.w == 100 && v.h == 80 && v.znear == 0 && v.zfar == 1,
			"2D rectangle %d is %g %g %gx%g", (int)i, v.x, v.y, v.w, v.h);
	}

	rm_2d_rect(100, 80, &good, &v);
	CHECK(v.x == 10 && v.y == 4 && v.w == 70 && v.h == 70, "a 2D rectangle that fits is %g %g %gx%g", v.x, v.y, v.w, v.h);
}

/*
 * FIX399: no rectangle, or an empty one, at any density: up to the largest
 * frame the renderer takes (RMB_MAX_TEXTURE_SIDE) the overlay takes no inset,
 * as the renderer does. The frame is the window, so an inset of one pixel
 * moves the control.
 */
static void
test_no_rectangle(void)
{
	static const touch_rect_t none = { 0, 0, 0, 0 }, zone = { 0, 0, 1, 1 };
	int n, k, bad = 0;

	for (n = 1; n <= RMB_MAX_TEXTURE_SIDE; n++)
	{
		for (k = 0; k <= 64; k++)
		{
			const float dens = 1.0f + (float)k * 0.0471f;
			const int m = n / 2 + 1; /* another height, so a swapped or a wrong side shows */
			const touch_rect_t s2 = Touch_SafeRect(none, dens, n, m, (int)((float)n / dens), (int)((float)m / dens));
			const touch_rect_t safe = Touch_SafeRect(none, dens, n, n, (int)((float)n / dens), (int)((float)n / dens));
			const touch_rect_t d = Touch_ToViddef(zone, safe, dens, n, n, n, n);

			bad += (d.x != 0) || (d.y != 0) || (d.w != dens) || (d.h != dens);
			bad += (s2.x != 0) || (s2.y != 0) || (int)(s2.w * dens + 0.5f) != n || (int)(s2.h * dens + 0.5f) != m;
		}
	}

	CHECK(!bad, "no safe rectangle: %d sizes and densities take an inset", bad);

	/* no density to divide by: the window in whole points */
	{
		const touch_rect_t s0 = Touch_SafeRect(none, 0.0f, 1000, 701, 400, 280);

		CHECK(s0.x == 0 && s0.y == 0 && s0.w == 400 && s0.h == 280,
			"density 0 gives %g %g %gx%g", s0.x, s0.y, s0.w, s0.h);
	}

	/* a rectangle with one side empty is empty: the whole window, either way */
	for (k = 0; k < 2; k++)
	{
		const touch_rect_t one = { 10, 20, k ? 100.0f : 0.0f, k ? 0.0f : 100.0f };
		const touch_rect_t s1 = Touch_SafeRect(one, 2.0f, 1000, 700, 400, 280);

		CHECK(s1.x == 0 && s1.y == 0 && s1.w == 500 && s1.h == 350,
			"a rectangle with one side empty gives %g %g %gx%g", s1.x, s1.y, s1.w, s1.h);
	}
}

int
main(void)
{
	size_t i, z;

	test_corners();
	test_2d_rect();
	test_no_rectangle();

	for (i = 0; i < sizeof(wins) / sizeof(wins[0]); i++)
	{
		const win_t *W = &wins[i];
		rm_inset_t in;
		rm_present_t p;
		touch_rect_t safe;
		const float dens = W->density;

		/* the overlay's rectangle (IN_TouchSync): SDL's, all 0 when it has none, through Touch_SafeRect */
		memset(&safe, 0, sizeof(safe));

		if (W->has_safe)
		{
			safe.x = (float)W->sx;
			safe.y = (float)W->sy;
			safe.w = (float)W->sw;
			safe.h = (float)W->sh;
		}

		safe = Touch_SafeRect(safe, dens, W->pw, W->ph, (int)((float)W->pw / dens), (int)((float)W->ph / dens));

		/* the renderer (RI_GetSafeInsets): the insets of SDL's integer rectangle cast to float, none when there is none or it is refused */
		memset(&in, 0, sizeof(in));

		if (W->has_safe)
		{
			rm_safe_insets((float)W->sx, (float)W->sy, (float)W->sw, (float)W->sh, W->density, W->pw, W->ph, &in);
		}

		/* FIX421: both take the rectangle of the one rule */
		if (W->corner[0] + W->corner[1] + W->corner[2] + W->corner[3] > 0)
		{
			rm_safe_rect_t pt = { (int)W->sx, (int)W->sy, (int)W->sw, (int)W->sh };

			rm_safe_area_corners((int)(W->pw / dens), (int)(W->ph / dens), &pt, W->corner);
			safe.x = pt.x;
			safe.y = pt.y;
			safe.w = pt.w;
			safe.h = pt.h;
			CHECK(pt.w * dens == W->tw && pt.h * dens == W->th, "%s: the rectangle is %dx%d points", W->name, pt.w, pt.h);

			/* the renderer: the insets rm_sdl.c takes of that rectangle */
			memset(&in, 0, sizeof(in));
			rm_safe_insets(safe.x, safe.y, safe.w, safe.h, W->density, W->pw, W->ph, &in);
		}

		CHECK(rm_present_region_in(W->tw, W->th, W->pw, W->ph, &in, &p), "%s: no present region", W->name);

		/* iPhone and iPad (TASK352): with viddef the safe rectangle the frame is the window, and viddef is drawn at the same place */
		{
			rm_layout_t l;
			rm_viewport_t v;

			memset(&l, 0, sizeof(l));
			CHECK(rm_frame_layout(W->tw, W->th, W->pw, W->ph, &in, 1, &l), "%s: no frame", W->name);

			/* the frame is the window with no inset left for the present: viddef is drawn at its place in it */
			if ((l.w == W->pw) && (l.h == W->ph) && !(l.present.left || l.present.top || l.present.right || l.present.bottom))
			{
				rm_2d_rect(l.w, l.h, &l.place, &v);
				CHECK((v.x == p.dst_x) && (v.y == p.dst_y - p.src_y) && (v.w == W->tw) && (v.h == W->th),
					"%s: viddef drawn at %g %g, shown at %d %d", W->name, v.x, v.y, p.dst_x, p.dst_y - p.src_y);
			}
		}

		for (z = 0; z < sizeof(zones) / sizeof(zones[0]); z++)
		{
			touch_rect_t r, d;
			float wx, wy, wr, wb;

			r.x = zones[z][0];
			r.y = zones[z][1];
			r.w = zones[z][2];
			r.h = zones[z][3];
			d = Touch_ToViddef(r, safe, dens, W->pw, W->ph, W->tw, W->th);

			/* the window pixel of each corner, then where the present puts that pixel in the frame */
			wx = r.x * dens;
			wy = r.y * dens;
			wr = (r.x + r.w) * dens;
			wb = (r.y + r.h) * dens;

			CHECK(fabsf(d.x - (wx - (float)p.dst_x)) < 0.01f, "%s zone %d left: drawn %.2f, shown %.2f",
				W->name, (int)z, d.x, wx - (float)p.dst_x);
			CHECK(fabsf(d.y - (wy - (float)(p.dst_y - p.src_y))) < 0.01f, "%s zone %d top: drawn %.2f, shown %.2f",
				W->name, (int)z, d.y, wy - (float)(p.dst_y - p.src_y));
			CHECK(fabsf(d.x + d.w - (wr - (float)p.dst_x)) < 0.01f, "%s zone %d right: drawn %.2f, shown %.2f",
				W->name, (int)z, d.x + d.w, wr - (float)p.dst_x);
			CHECK(fabsf(d.y + d.h - (wb - (float)(p.dst_y - p.src_y))) < 0.01f, "%s zone %d bottom: drawn %.2f, shown %.2f",
				W->name, (int)z, d.y + d.h, wb - (float)(p.dst_y - p.src_y));
		}
	}

	printf("rm_safe_area_parity_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
