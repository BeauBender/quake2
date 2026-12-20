/*
 * TASK352: on iPhone and iPad the world fills the window and the 2D layer
 * stays in the safe rectangle (rm_pure.c: rm_frame_layout, rm_2d_rect,
 * rm_view_ext, rm_view_rect, rm_proj_extend, rm_extend_planes). The view is
 * gone on into the insets, not resized: a point that was drawn on a pixel
 * of the safe rectangle stays on that pixel of the window. Built and run by
 * tests/check-ref-metal.sh, which also runs it against mutants of rm_pure.c.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "common/mtl_matrix.h"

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
		if (!(cond) && (++failures <= 40)) \
		{ \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__); \
			printf("\n"); \
		} \
	} while (0)

typedef struct
{
	const char *name;
	int dw, dh;        /* the window, pixels */
	rm_inset_t in;     /* left, top, right, bottom */
	int sw, sh;        /* the safe rectangle */
} win_t;

static const win_t wins[] = {
	{ "Duo inner", 2853, 2007, { 0, 0, 0, 102 }, 2853, 1905 },
	{ "Duo outer", 2034, 1398, { 252, 0, 0, 102 }, 1782, 1296 },
	{ "iPhone", 2622, 1206, { 186, 0, 186, 60 }, 2250, 1146 },
	{ "every side its own", 2000, 1000, { 100, 40, 60, 80 }, 1840, 880 },   /* no device: it tells the four signs apart */
	{ "no inset", 1920, 1080, { 0, 0, 0, 0 }, 1920, 1080 }
};
#define NWINS ((int)(sizeof(wins) / sizeof(wins[0])))

static const rm_inset_t none;

static int
same_inset(const rm_inset_t *a, const rm_inset_t *b)
{
	return memcmp(a, b, sizeof(*a)) == 0;
}

static int
is_rect(const rm_viewport_t *v, double x, double y, double w, double h)
{
	return (v->x == x) && (v->y == y) && (v->w == w) && (v->h == h) && (v->znear == 0) && (v->zfar == 1);
}

/* the frame, the 2D rectangle and the view's rectangle */
static void
test_rectangles(const win_t *W)
{
	rm_layout_t l;
	rm_viewport_t v;
	const int x = W->sw / 10, y = W->sh / 10, w = W->sw * 8 / 10, h = W->sh * 8 / 10;

	CHECK(rm_frame_layout(W->sw, W->sh, W->dw, W->dh, &W->in, 1, &l), "%s: no frame", W->name);
	CHECK(l.w == W->dw && l.h == W->dh, "%s: the frame is %dx%d", W->name, l.w, l.h);
	CHECK(same_inset(&l.place, &W->in) && same_inset(&l.present, &none), "%s: viddef's place or the present's", W->name);

	rm_2d_rect(W->dw, W->dh, &W->in, &v);
	CHECK(is_rect(&v, W->in.left, W->in.top, W->sw, W->sh), "%s: 2D at %g %g %gx%g", W->name, v.x, v.y, v.w, v.h);
	rm_2d_rect(W->dw, W->dh, &none, &v);
	CHECK(is_rect(&v, 0, 0, W->dw, W->dh), "%s: the fade at %g %g %gx%g", W->name, v.x, v.y, v.w, v.h);

	rm_view_rect(0, 0, W->sw, W->sh, W->sw, W->sh, &W->in, 0, W->dh, &v);
	CHECK(is_rect(&v, 0, 0, W->dw, W->dh), "%s: the world at %g %g %gx%g", W->name, v.x, v.y, v.w, v.h);

	/* viewsize 80, and a view without a world, whole or not: at their own place, not gone on */
	rm_view_rect(x, y, w, h, W->sw, W->sh, &W->in, 0, W->dh, &v);
	CHECK(is_rect(&v, W->in.left + x, W->in.top + y, w, h), "%s: viewsize 80 at %g %g %gx%g", W->name, v.x, v.y, v.w, v.h);
	rm_view_rect(0, 0, W->sw, W->sh, W->sw, W->sh, &W->in, RM_RDF_NOWORLDMODEL, W->dh, &v);
	CHECK(is_rect(&v, W->in.left, W->in.top, W->sw, W->sh), "%s: no world at %g %g %gx%g", W->name, v.x, v.y, v.w, v.h);

	/* tvOS and visionOS (no extend), and a viddef that is not the safe rectangle: the frame is viddef, presented into it */
	CHECK(rm_frame_layout(W->sw, W->sh, W->dw, W->dh, &W->in, 0, &l) && l.w == W->sw && l.h == W->sh &&
		same_inset(&l.place, &none) && same_inset(&l.present, &W->in), "%s: without extend", W->name);
	CHECK(rm_frame_layout(W->sw - 8, W->sh, W->dw, W->dh, &W->in, 1, &l) && l.w == W->sw - 8 && l.h == W->sh &&
		same_inset(&l.place, &none) && same_inset(&l.present, &W->in), "%s: another viddef", W->name);
	CHECK(!rm_frame_layout(0, 0, 0, 0, &none, 1, &l) && l.w == 0 && l.h == 0, "%s: no window", W->name);
}

/* m times the eye-space point p, as a pixel of vp */
static void
pixel(const float *m, const double *p, const rm_viewport_t *vp, double *px, double *py)
{
	double c[4];
	int i;

	for (i = 0; i < 4; i++)
	{
		c[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
	}

	*px = vp->x + (c[0] / c[3] + 1) * 0.5 * vp->w;
	*py = vp->y + (1 - c[1] / c[3]) * 0.5 * vp->h;
}

/* the projections of a frame: the view's (hand -1) and the weapon's, dry and under water */
static void
projection(const win_t *W, int hand, int water, float *m)
{
	if (hand < 0)
	{
		CHECK(rm_projection(m, 73.74f, W->sw, W->sh, 4, 0, water, 2.5f, 1), "no projection");
	}
	else
	{
		CHECK(rm_weapon_projection(m, 73.74f, 80, (float)hand, W->sw, W->sh, 4, 0, water, 2.5f, 1), "no projection");
	}
}

/* a point on a pixel of the safe rectangle stays on that pixel of the window */
static void
test_pixels_stay(const win_t *W)
{
	static const double depth[] = { 5, 100, 4000 };
	rm_viewport_t was, now;
	int hand, water, ix, iy, d;

	rm_2d_rect(W->dw, W->dh, &W->in, &was);   /* the safe rectangle, where today's frame is presented */
	was.x = W->in.left;
	was.y = W->in.top;
	was.w = W->sw;
	was.h = W->sh;
	memset(&now, 0, sizeof(now));
	now.w = W->dw;
	now.h = W->dh;

	for (hand = -1; hand < 3; hand++)
	{
		for (water = 0; water < 2; water++)
		{
			float m[16], e[16];

			projection(W, hand, water, m);
			memcpy(e, m, sizeof(e));
			rm_proj_extend(e, W->sw, W->sh, &W->in);
			CHECK((memcmp(e, m, sizeof(e)) == 0) == same_inset(&W->in, &none), "%s: hand %d water %d: the projection %s",
				W->name, hand, water, same_inset(&W->in, &none) ? "changed with no inset" : "is not gone on");

			/* the view's is glFrustum with each side moved out in proportion to its inset */
			if (hand < 0)
			{
				const double xm = 4 / m[0], ym = 4 / m[5];
				float f[16];
				int i;

				CHECK(mtl_mat_frustum(f, -xm - 2 * xm * W->in.left / W->sw, xm + 2 * xm * W->in.right / W->sw,
					-ym - 2 * ym * W->in.bottom / W->sh, ym + 2 * ym * W->in.top / W->sh, 4, 4096), "no frustum");

				for (i = 0; i < 16; i++)
				{
					CHECK(fabs(e[i] - f[i]) <= 1e-6 * (1 + fabs(f[i])), "%s: m[%d] %g, the frustum's %g", W->name, i, e[i], f[i]);
				}
			}

			for (d = 0; d < 3; d++)
			{
				for (ix = -2; ix <= 2; ix++)
				{
					for (iy = -2; iy <= 2; iy++)
					{
						const double p[3] = { ix * 0.5 * depth[d] / m[0], iy * 0.5 * depth[d] / m[5], -depth[d] };
						double x0, y0, x1, y1;

						pixel(m, p, &was, &x0, &y0);
						pixel(e, p, &now, &x1, &y1);
						CHECK(fabs(x1 - x0) < 0.01 && fabs(y1 - y0) < 0.01,
							"%s: hand %d water %d depth %g: pixel %.3f %.3f is now %.3f %.3f",
							W->name, hand, water, depth[d], x0, y0, x1, y1);
					}
				}
			}
		}
	}
}

/* how far inside the four planes the point of window pixel px, py at depth d is */
static double
inside(const win_t *W, const float *world, const float *proj, const float *org, float n[4][3], const float *dist,
		double px, double py, double d)
{
	const double ex = ((px - W->in.left) / W->sw * 2 - 1) * d / proj[0];
	const double ey = (1 - (py - W->in.top) / W->sh * 2) * d / proj[5];
	double least = 1e30;
	int f, i;

	for (f = 0; f < 4; f++)
	{
		double s = -dist[f];

		/* the view's axes are the rows of the world matrix's rotation */
		for (i = 0; i < 3; i++)
		{
			s += n[f][i] * (org[i] + world[i * 4] * ex + world[i * 4 + 1] * ey - world[i * 4 + 2] * d);
		}

		least = (s < least) ? s : least;
	}

	return least / d;
}

/* every pixel of the window is inside the culling planes, a pixel outside it is not */
static void
test_planes(const win_t *W)
{
	static const float angles[3] = { 10, 30, -5 }, org[3] = { 1000, -200, 48 };
	float world[16], proj[16], ext[16], mvp[16], n[4][3], dist[4], was[4][3];
	int water, i, j, made;

	rm_view_matrix(world, angles, org);

	for (water = 0; water < 2; water++)
	{
		projection(W, -1, water, proj);
		memcpy(ext, proj, sizeof(ext));
		rm_proj_extend(ext, W->sw, W->sh, &W->in);
		mtl_mat_mul(mvp, ext, world);
		memset(n, 0x5a, sizeof(n));
		memset(dist, 0x5a, sizeof(dist));
		memcpy(was, n, sizeof(was));
		made = rm_extend_planes(mvp, org, &W->in, n, dist);

		if (same_inset(&W->in, &none))
		{
			CHECK(!made && !memcmp(was, n, sizeof(was)) && !memcmp(was, dist, sizeof(dist)), "no inset: the planes were written");
			continue;
		}

		CHECK(made, "%s: no planes", W->name);

		for (i = 0; made && (i < 4); i++)
		{
			CHECK(fabs(n[i][0] * n[i][0] + n[i][1] * n[i][1] + n[i][2] * n[i][2] - 1) < 1e-5, "%s: plane %d", W->name, i);
		}

		for (i = 0; made && (i <= 4); i++)
		{
			for (j = 0; j <= 4; j++)
			{
				const double s = inside(W, world, proj, org, n, dist, 1 + (W->dw - 2) * i / 4.0, 1 + (W->dh - 2) * j / 4.0, 500);

				CHECK(s > 0, "%s: water %d: window pixel %d/4 %d/4 is culled (%g)", W->name, water, i, j, s);
			}
		}

		for (i = 0; made && (i < 4); i++)
		{
			static const int out[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
			const double s = inside(W, world, proj, org, n, dist, W->dw * (0.5 + 0.51 * out[i][0]),
					W->dh * (0.5 + 0.51 * out[i][1]), 500);

			CHECK(s < 0, "%s: water %d: a point outside the window, side %d, is kept (%g)", W->name, water, i, s);
		}
	}
}

int
main(void)
{
	int i;

	for (i = 0; i < NWINS; i++)
	{
		test_rectangles(&wins[i]);
		test_pixels_stay(&wins[i]);
		test_planes(&wins[i]);
	}

	printf("rm_full_view_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
