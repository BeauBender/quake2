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
 */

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
	float sx, sy, sw, sh;	/* the safe rectangle, points */
	int tw, th;		/* the frame */
} win_t;

static const win_t wins[] = {
	/* AR-01's probe: 2000x1000 at density 2, safe (50, 0, 900, 500) */
	{ "AR-01, frame = safe", 2000, 1000, 2.0f, 50, 0, 900, 500, 1800, 1000 },
	{ "AR-01, frame 1600x900", 2000, 1000, 2.0f, 50, 0, 900, 500, 1600, 900 },
	{ "AR-01, frame 2000x1000", 2000, 1000, 2.0f, 50, 0, 900, 500, 2000, 1000 },
	/* the iPhone 15 Pro Max landscape and a frame that lags to the window */
	{ "iPhone 15 Pro Max", 2796, 1290, 3.0f, 59, 0, 814, 410, 2442, 1110 },
	{ "iPhone 15 Pro Max, frame = window", 2796, 1290, 3.0f, 59, 0, 814, 410, 2796, 1290 },
	{ "iPhone 15 Pro Max, small frame", 2796, 1290, 3.0f, 59, 0, 814, 410, 800, 600 },
	{ "iPhone Duo portrait, top inset", 1398, 2034, 3.0f, 0, 11.333f, 394, 560, 1182, 1932 },
	/* no inset, and densities that round */
	{ "no inset, density 1", 1024, 768, 1.0f, 0, 0, 1024, 768, 1024, 768 },
	{ "no inset, frame smaller", 1024, 768, 1.0f, 0, 0, 1024, 768, 640, 480 },
	{ "density 2.5, odd edges", 1001, 703, 2.5f, 20.25f, 3.3f, 360, 270.1f, 700, 500 },
	/* a bad rectangle: the renderer uses no inset */
	{ "empty safe rectangle", 1024, 768, 1.0f, 0, 0, 0, 0, 1024, 768 }
};

static const float zones[][4] = {
	{ 0, 0, 100, 50 }, { 12.5f, 7.25f, 80, 120 }, { 300, 120.5f, 33.3f, 33.3f }, { 700, 300, 150, 90 }
};

int
main(void)
{
	size_t i, z;

	for (i = 0; i < sizeof(wins) / sizeof(wins[0]); i++)
	{
		const win_t *W = &wins[i];
		rm_inset_t in;
		rm_present_t p;
		touch_rect_t safe;
		const float dens = W->density;

		safe.x = W->sx;
		safe.y = W->sy;
		safe.w = W->sw;
		safe.h = W->sh;

		/* the renderer: the insets rm_sdl.c takes (none when refused), then the present */
		rm_safe_insets(W->sx, W->sy, W->sw, W->sh, W->density, W->pw, W->ph, &in);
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
