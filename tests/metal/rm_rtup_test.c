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
 * Host test of the joint bilateral upsample of a ray-traced effect
 * (option E, RT13, TASK126 slice 1): common/mtl_rtup_math.h. An effect
 * scale's divisor; a scale of 1 is the identity (the sizes, the source
 * pixel, the weights and the value, with no fallback counted whatever the
 * pixel holds); a traced pixel across a depth step, across a material-id
 * change, across a crease or with no sample gets no weight; where none
 * matches, the one nearest in depth is taken and counted, and where none
 * has a sample the neutral value; the water's fallback to a tap of the
 * pixel's own material only (mtl_rtup_own, slice 5); and a small image
 * upsampled as a kernel would, with a depth step and a thin line no
 * traced pixel lies on. Built
 * and run by tests/check-ref-metal.sh, which also builds it against
 * mutants of the header that it must fail.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_rtup_math.h"

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

static int
near(float a, float b)
{
	return fabsf(a - b) <= 1e-5f;
}

static const mtl_rtao_v3_t up = { 0.0f, 0.0f, 1.0f };
static const mtl_rtao_v3_t side = { 1.0f, 0.0f, 0.0f };

/* a world pixel at distance d facing up, its four taps on its own surface with equal bilinear weights */
static mtl_rtup_in_t
flat(float d)
{
	mtl_rtup_in_t in;
	int i;

	memset(&in, 0, sizeof(in));
	in.d = d;
	in.n = up;
	in.m = 1u;

	for (i = 0; i < MTL_RTUP_TAPS; i++)
	{
		in.b[i] = 0.25f;
		in.dn[i] = d;
		in.nn[i] = up;
		in.mn[i] = 1u;
		in.ok[i] = 1;
	}

	return in;
}

static float
wsum(mtl_rtup_out_t o)
{
	return o.w[0] + o.w[1] + o.w[2] + o.w[3];
}

/* the scale as a divisor: the nearest of 1, 2 and 3 to its inverse; a bad value is 1, the design default */
static void
test_div(void)
{
	CHECK(mtl_rtup_div(1.0f) == 1u);
	CHECK(mtl_rtup_div(0.67f) == 1u);
	CHECK(mtl_rtup_div(0.5f) == 2u);
	CHECK(mtl_rtup_div(0.4f) == 2u);
	CHECK(mtl_rtup_div(0.39f) == 3u);
	CHECK(mtl_rtup_div(0.33f) == 3u);
	CHECK(mtl_rtup_div(0.1f) == 3u);
	CHECK(mtl_rtup_div(2.0f) == 1u);
	CHECK(mtl_rtup_div(0.0f) == 1u);
	CHECK(mtl_rtup_div(-0.5f) == 1u);
	CHECK(mtl_rtup_div(NAN) == 1u);
	CHECK(mtl_rtup_div(INFINITY) == 1u);
	CHECK(mtl_rtup_div(-INFINITY) == 1u);
}

/* a scale of 1: the traced size is the drawn size, each pixel its own source, its own sample whole, nothing counted */
static void
test_identity(void)
{
	mtl_rtup_in_t in;
	mtl_rtup_out_t o;
	unsigned x;

	CHECK(mtl_rtup_size(640u, 1u) == 640u);
	CHECK(mtl_rtup_size(1u, 1u) == 1u);

	for (x = 0; x < 9u; x++)
	{
		CHECK(mtl_rtup_src(x, 1u, 9u) == x);
	}

	/* a plain pixel */
	o = mtl_rtup_weights(flat(100.0f), 1u);
	CHECK((o.w[0] == 1.0f) && (o.w[1] == 0.0f) && (o.w[2] == 0.0f) && (o.w[3] == 0.0f));
	CHECK(!o.fallback && !o.empty);
	CHECK(mtl_rtup_value(o, 0.3125f, 0.9f, 0.1f, 0.7f, 1.0f) == 0.3125f);
	CHECK(mtl_rtup_value(o, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f) == 0.0f);

	/* a pixel with no normal, which no tap would match below 1: still itself, no fallback */
	in = flat(100.0f);
	in.n = mtl_rtao_v3(0.0f, 0.0f, 0.0f);
	o = mtl_rtup_weights(in, 1u);
	CHECK((o.w[0] == 1.0f) && !o.fallback && !o.empty);

	/* a pixel the effect wrote its neutral value at (no sample): itself, not empty */
	in = flat(100.0f);
	in.ok[0] = 0;
	o = mtl_rtup_weights(in, 1u);
	CHECK((o.w[0] == 1.0f) && !o.fallback && !o.empty);
	CHECK(mtl_rtup_value(o, 0.75f, 0.0f, 0.0f, 0.0f, 1.0f) == 0.75f);

	/* the same pixel below 1 is not the identity: its plain taps share the weight */
	o = mtl_rtup_weights(flat(100.0f), 2u);
	CHECK(near(o.w[0], 0.25f) && near(o.w[3], 0.25f) && !o.fallback);
}

/* a tap across a depth step weighs nothing; one within RT7's tolerance (2 + 0.02 of the distance) weighs */
static void
test_depth(void)
{
	mtl_rtup_in_t in = flat(100.0f);
	mtl_rtup_out_t o;

	in.dn[2] = 100.0f + 4.5f;
	CHECK(mtl_rtup_tap_w(in, 2) == 0.0f);
	in.dn[2] = 100.0f - 4.5f;
	CHECK(mtl_rtup_tap_w(in, 2) == 0.0f);
	in.dn[2] = 300.0f;
	CHECK(mtl_rtup_tap_w(in, 2) == 0.0f);
	in.dn[2] = 101.0f;
	CHECK(mtl_rtup_tap_w(in, 2) > 0.0f);
	CHECK(mtl_rtup_tap_w(in, 2) < mtl_rtup_tap_w(in, 0));
	CHECK(near(mtl_rtup_tap_w(in, 0), 0.25f));

	in.dn[2] = 300.0f;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.w[2] == 0.0f);
	CHECK(near(o.w[0], 1.0f / 3.0f) && near(wsum(o), 1.0f) && !o.fallback);
	CHECK(near(mtl_rtup_value(o, 0.2f, 0.2f, 0.9f, 0.2f, 1.0f), 0.2f));
}

/* a tap of another material id weighs nothing, at the pixel's own depth and normal */
static void
test_material(void)
{
	mtl_rtup_in_t in = flat(100.0f);
	mtl_rtup_out_t o;

	in.mn[1] = 2u;
	CHECK(mtl_rtup_tap_w(in, 1) == 0.0f);
	in.mn[1] = 3u;
	CHECK(mtl_rtup_tap_w(in, 1) == 0.0f);
	in.mn[1] = 0u;
	CHECK(mtl_rtup_tap_w(in, 1) == 0.0f);

	in.mn[1] = 2u;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.w[1] == 0.0f && near(wsum(o), 1.0f) && !o.fallback);
	CHECK(near(mtl_rtup_value(o, 0.5f, 0.0f, 0.5f, 0.5f, 1.0f), 0.5f));

	/* the pixel's own material other than the world's matches its own kind */
	in = flat(100.0f);
	in.m = 2u;
	CHECK(mtl_rtup_tap_w(in, 0) == 0.0f);
	in.mn[0] = 2u;
	CHECK(mtl_rtup_tap_w(in, 0) > 0.0f);
}

/* a tap across a crease, with no sample, or with no bilinear weight weighs nothing */
static void
test_other(void)
{
	mtl_rtup_in_t in = flat(100.0f);

	in.nn[3] = side;
	CHECK(mtl_rtup_tap_w(in, 3) == 0.0f);
	in.nn[3] = mtl_rtao_v3(0.0f, 0.3f, 0.954f);
	CHECK(mtl_rtup_tap_w(in, 3) > 0.0f);

	in = flat(100.0f);
	in.ok[3] = 0;
	CHECK(mtl_rtup_tap_w(in, 3) == 0.0f);

	in = flat(100.0f);
	in.b[3] = 0.0f;
	CHECK(mtl_rtup_tap_w(in, 3) == 0.0f);
	in.dn[3] = NAN;
	in.b[3] = 0.25f;
	CHECK(mtl_rtup_tap_w(in, 3) == 0.0f);
}

/* no tap matches: the one with a sample nearest the pixel in depth, whole, counted; none with a sample: empty */
static void
test_fallback(void)
{
	mtl_rtup_in_t in = flat(380.0f);
	mtl_rtup_out_t o;

	/* a thin model pixel (material 2) over world taps: no match, tap 2 the nearest in depth */
	in.m = 2u;
	in.dn[0] = 100.0f;
	in.dn[1] = 120.0f;
	in.dn[2] = 400.0f;
	in.dn[3] = 410.0f;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.fallback && !o.empty);
	CHECK((o.w[2] == 1.0f) && (o.w[0] == 0.0f) && (o.w[1] == 0.0f) && (o.w[3] == 0.0f));
	CHECK(mtl_rtup_value(o, 0.2f, 0.2f, 0.9f, 0.8f, 1.0f) == 0.9f);

	/* nearer from below counts as well; a nearer tap with no sample is passed over */
	in.dn[1] = 375.0f;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.fallback && (o.w[1] == 1.0f));
	in.ok[1] = 0;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.fallback && (o.w[2] == 1.0f) && (o.w[1] == 0.0f));

	/* equals: the first */
	in = flat(380.0f);
	in.m = 2u;
	in.dn[0] = 500.0f;
	in.dn[1] = 400.0f;
	in.dn[2] = 360.0f;
	in.dn[3] = 400.0f;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.fallback && (o.w[1] == 1.0f));

	/* a silhouette: the pixel's own material, every tap across the depth step */
	in = flat(100.0f);
	in.dn[0] = in.dn[1] = 400.0f;
	in.dn[2] = in.dn[3] = 420.0f;
	o = mtl_rtup_weights(in, 3u);
	CHECK(o.fallback && (o.w[0] == 1.0f));

	/* a match is no fallback */
	o = mtl_rtup_weights(flat(100.0f), 2u);
	CHECK(!o.fallback && !o.empty);

	/* no tap with a sample (sky about it): empty, the neutral value, no fallback counted */
	in = flat(100.0f);
	in.m = 2u;
	in.ok[0] = in.ok[1] = in.ok[2] = in.ok[3] = 0;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.empty && !o.fallback && (wsum(o) == 0.0f));
	CHECK(mtl_rtup_value(o, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f) == 1.0f);
}

/*
 * mtl_rtup_own (the water, slice 5): a fallback only to a tap of the pixel's
 * own material. A pillar pixel (material 2) beside water traced over a floor
 * (material 1): the plain rule falls back to the floor tap nearest in depth;
 * with mtl_rtup_own no tap is the pillar's, so the pixel is empty, the
 * neutral value, not counted. A tap of its own material is still taken.
 */
static void
test_own(void)
{
	mtl_rtup_in_t in = flat(380.0f);
	mtl_rtup_out_t o;
	int i;

	in.m = 2u;
	in.dn[0] = 100.0f;
	in.dn[1] = 120.0f;
	in.dn[2] = 400.0f;
	in.dn[3] = 410.0f;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.fallback && (o.w[2] == 1.0f));
	o = mtl_rtup_weights(mtl_rtup_own(in), 2u);
	CHECK(o.empty && !o.fallback && (wsum(o) == 0.0f));
	CHECK(mtl_rtup_value(o, 0.2f, 0.2f, 0.9f, 0.8f, 0.0f) == 0.0f);

	/* tap 3 the pillar's, across the depth step: the fallback, whole, and counted */
	in.mn[3] = 2u;
	o = mtl_rtup_weights(mtl_rtup_own(in), 2u);
	CHECK(o.fallback && !o.empty && (o.w[3] == 1.0f) && (o.w[2] == 0.0f));

	/* only the samples change: the taps of the pixel's own material keep theirs, and the weights are the rule's */
	in = mtl_rtup_own(in);
	CHECK(!in.ok[0] && !in.ok[1] && !in.ok[2] && in.ok[3]);
	in = flat(100.0f);
	in.mn[1] = 2u;

	for (i = 0; i < MTL_RTUP_TAPS; i++)
	{
		CHECK(mtl_rtup_tap_w(mtl_rtup_own(in), i) == mtl_rtup_tap_w(in, i));
	}

	o = mtl_rtup_weights(mtl_rtup_own(in), 2u);
	CHECK(!o.fallback && !o.empty && near(o.w[0], 1.0f / 3.0f) && (o.w[1] == 0.0f));
}

/* each tap's bilinear weight follows its axis: tap 1 (the next in x) the x fraction, tap 2 (the next in y) the y fraction */
static void
test_bilinear(void)
{
	mtl_rtup_in_t in;
	mtl_rtao_pair_t qx = { 0u, 1u, 0.5f }, qy = { 0u, 0u, 0.0f };

	memset(&in, 0, sizeof(in));
	in = mtl_rtup_bilinear(in, qx, qy);
	CHECK(in.b[0] == 0.5f && in.b[1] == 0.5f && in.b[2] == 0.0f && in.b[3] == 0.0f);

	qx.f = 0.0f;
	qy.lo1 = 1u;
	qy.f = 0.25f;
	in = mtl_rtup_bilinear(in, qx, qy);
	CHECK(in.b[0] == 0.75f && in.b[1] == 0.0f && in.b[2] == 0.25f && in.b[3] == 0.0f);

	qx.f = 0.5f;
	qy.f = 0.5f;
	in = mtl_rtup_bilinear(in, qx, qy);
	CHECK(in.b[0] == 0.25f && in.b[1] == 0.25f && in.b[2] == 0.25f && in.b[3] == 0.25f);
}

/* a pixel depth that is not finite is empty, the neutral value, even where every tap has a sample */
static void
test_nonfinite(void)
{
	mtl_rtup_in_t in = flat(100.0f);
	mtl_rtup_out_t o;

	in.d = INFINITY;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.empty && !o.fallback && (wsum(o) == 0.0f));

	in.d = NAN;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.empty && !o.fallback && (wsum(o) == 0.0f));
}

/*
 * An 8 x 8 view at divisor 2, upsampled as a kernel would: a near wall
 * (depth 100, value 0.2) in columns 0 to 2, a far one (depth 400, value
 * 0.9) in 4 to 7, both the world's, and a thin model line (material 2,
 * depth 380) in column 3, on which no traced pixel lies. Each wall keeps
 * its own value up to the step; the line takes the far wall's, the traced
 * pixels nearest it in depth, and is the only fallback.
 */
#define IMG 8

static void
test_image(void)
{
	float depth[IMG][IMG], val[IMG][IMG];
	unsigned mat[IMG][IMG];
	const unsigned d = 2u, n = mtl_rtup_size(IMG, d);
	int fallbacks = 0, x, y, ok = 1, line = 1;

	CHECK(n == 4u);

	for (y = 0; y < IMG; y++)
	{
		for (x = 0; x < IMG; x++)
		{
			depth[y][x] = (x < 3) ? 100.0f : (x == 3) ? 380.0f : 400.0f;
			mat[y][x] = (x == 3) ? 2u : 1u;
			val[y][x] = (x < 3) ? 0.2f : (x == 3) ? 0.5f : 0.9f;
		}
	}

	for (y = 0; y < IMG; y++)
	{
		for (x = 0; x < IMG; x++)
		{
			const mtl_rtao_pair_t qx = mtl_rtao_up_pair((unsigned)x, d, n);
			const mtl_rtao_pair_t qy = mtl_rtao_up_pair((unsigned)y, d, n);
			const unsigned tx[4] = { qx.lo0, qx.lo1, qx.lo0, qx.lo1 };
			const unsigned ty[4] = { qy.lo0, qy.lo0, qy.lo1, qy.lo1 };
			float v[4];
			mtl_rtup_in_t in;
			mtl_rtup_out_t o;
			float r;
			int i;

			memset(&in, 0, sizeof(in));
			in.d = depth[y][x];
			in.n = up;
			in.m = mat[y][x];
			in = mtl_rtup_bilinear(in, qx, qy);

			for (i = 0; i < 4; i++)
			{
				const unsigned sx = mtl_rtup_src(tx[i], d, IMG), sy = mtl_rtup_src(ty[i], d, IMG);

				in.dn[i] = depth[sy][sx];
				in.nn[i] = up;
				in.mn[i] = mat[sy][sx];
				in.ok[i] = 1;
				v[i] = val[sy][sx];
			}

			o = mtl_rtup_weights(in, d);
			r = mtl_rtup_value(o, v[0], v[1], v[2], v[3], 1.0f);
			fallbacks += o.fallback;

			if (x < 3)
			{
				ok = ok && near(r, 0.2f) && !o.fallback;
			}
			else if (x > 3)
			{
				ok = ok && near(r, 0.9f) && !o.fallback;
			}
			else
			{
				line = line && near(r, 0.9f) && o.fallback;
			}
		}
	}

	CHECK(ok);
	CHECK(line);
	CHECK(fallbacks == IMG);
}

/*
 * RT7's reprojection at the effect size (slice 2): the render-size motion
 * vector over the divisor, in traced pixels; at divisor 1, RT7's own.
 */
static void
test_reproject(void)
{
	mtl_rtt_px_t a, b;

	/* divisor 1: mtl_rtt_reproject itself */
	a = mtl_rtup_reproject(5, 7, 2.25f, -3.5f, 1u, 16, 16);
	b = mtl_rtt_reproject(5, 7, 2.25f, -3.5f, 16, 16);
	CHECK(a.ok && b.ok && (a.x == b.x) && (a.y == b.y));
	a = mtl_rtup_reproject(15, 0, 1.0f, 0.0f, 1u, 16, 16);
	CHECK(!a.ok);

	/* divisor 2, a 4 x 4 traced size: (4, -2) render pixels are (2, -1) traced ones */
	a = mtl_rtup_reproject(1, 1, 4.0f, -2.0f, 2u, 4, 4);
	CHECK(a.ok && (a.x == 3) && (a.y == 0));

	/* divisor 3: (-3, 3) render pixels are one traced pixel each way */
	a = mtl_rtup_reproject(2, 2, -3.0f, 3.0f, 3u, 4, 4);
	CHECK(a.ok && (a.x == 1) && (a.y == 3));

	/* a move within the traced pixel keeps it */
	a = mtl_rtup_reproject(2, 2, 0.9f, -0.9f, 2u, 4, 4);
	CHECK(a.ok && (a.x == 2) && (a.y == 2));

	/* off the traced size, and a vector that is not finite */
	a = mtl_rtup_reproject(3, 0, 2.0f, 0.0f, 2u, 4, 4);
	CHECK(!a.ok);
	a = mtl_rtup_reproject(1, 1, NAN, 0.0f, 2u, 4, 4);
	CHECK(!a.ok);
}

/*
 * Slice 4, the dlight shadows: one light's visibility under the weights.
 * A tap weighs for a light only when its packed set holds that light; the
 * weights of the taps that hold it are taken over their own sum; a light
 * that no weighted tap traced takes visibility 1, the stock dlight, and
 * that is a fallback.
 */
static void
test_light(void)
{
	mtl_rtup_in_t in = flat(100.0f);
	mtl_rtup_out_t o = mtl_rtup_weights(in, 2u);
	mtl_rtup_light_t l;

	/* every tap traced the light: the weighted mean, no fallback */
	l = mtl_rtup_light(o, 1, 1, 1, 1, 1.0f, 0.0f, 1.0f, 0.0f);
	CHECK(near(l.vis, 0.5f) && !l.fallback);

	/* taps 1 and 3 alone hold it: their weights over their own sum, the others' values unread */
	l = mtl_rtup_light(o, 0, 1, 0, 1, NAN, 0.25f, NAN, 0.75f);
	CHECK(near(l.vis, 0.5f) && !l.fallback);
	l = mtl_rtup_light(o, 0, 0, 1, 0, 1.0f, 1.0f, 0.0f, 1.0f);
	CHECK(near(l.vis, 0.0f) && !l.fallback);

	/* a NaN weight is no weight: it passes no tap's test, so the sum stays finite and the others hold */
	{
		mtl_rtup_out_t on = o;

		on.w[0] = NAN;
		l = mtl_rtup_light(on, 1, 1, 0, 0, 0.0f, 1.0f, 0.0f, 0.0f);
		CHECK(near(l.vis, 1.0f) && !l.fallback);
		on.w[1] = NAN;
		l = mtl_rtup_light(on, 1, 1, 0, 0, 0.0f, 1.0f, 0.0f, 0.0f);
		CHECK((l.vis == 1.0f) && l.fallback);
	}

	/* unequal weights among the holders */
	in.b[0] = 0.5625f;
	in.b[1] = in.b[2] = 0.1875f;
	in.b[3] = 0.0625f;
	o = mtl_rtup_weights(in, 2u);
	l = mtl_rtup_light(o, 1, 0, 0, 1, 1.0f, 0.0f, 0.0f, 0.0f);
	CHECK(near(l.vis, 0.9f) && !l.fallback);

	/* no tap holds it: visibility 1, a fallback */
	l = mtl_rtup_light(o, 0, 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f);
	CHECK((l.vis == 1.0f) && l.fallback);

	/* the one tap that holds it is across a depth step, so it has no weight: visibility 1, a fallback */
	in = flat(100.0f);
	in.dn[2] = 400.0f;
	o = mtl_rtup_weights(in, 2u);
	CHECK((o.w[2] == 0.0f) && !o.fallback);
	l = mtl_rtup_light(o, 0, 0, 1, 0, 1.0f, 1.0f, 0.0f, 1.0f);
	CHECK((l.vis == 1.0f) && l.fallback);

	/* the rule's own fallback tap (the nearest in depth) serves the light when it holds it, and not otherwise */
	in = flat(100.0f);
	in.dn[0] = in.dn[1] = in.dn[3] = 400.0f;
	in.dn[2] = 300.0f;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.fallback && (o.w[2] == 1.0f));
	l = mtl_rtup_light(o, 1, 1, 1, 1, 1.0f, 1.0f, 0.25f, 1.0f);
	CHECK(near(l.vis, 0.25f) && !l.fallback);
	l = mtl_rtup_light(o, 1, 1, 0, 1, 0.0f, 0.0f, 0.0f, 0.0f);
	CHECK((l.vis == 1.0f) && l.fallback);

	/* no tap has a sample: visibility 1, a fallback, whatever the sets say */
	in = flat(100.0f);
	in.ok[0] = in.ok[1] = in.ok[2] = in.ok[3] = 0;
	o = mtl_rtup_weights(in, 2u);
	CHECK(o.empty);
	l = mtl_rtup_light(o, 1, 1, 1, 1, 0.0f, 0.0f, 0.0f, 0.0f);
	CHECK((l.vis == 1.0f) && l.fallback);

	/* a scale of 1: the pixel's own sample, which holds its own lights */
	o = mtl_rtup_weights(flat(100.0f), 1u);
	l = mtl_rtup_light(o, 1, 0, 0, 0, 0.375f, 0.0f, 0.0f, 0.0f);
	CHECK((l.vis == 0.375f) && !l.fallback);
}

/*
 * TASK417: the history between four traced pixels. The place and the
 * weights; the nearest pixel alone for a view that stands still; and why:
 * an edge that moves 0.3 traced pixels a view, accumulated for 60 views
 * from the nearest pixel, stands 2 traced pixels and more behind the
 * picture, and less than 1/2 when it is taken between two.
 */
static void
test_hist(void)
{
	const float bad[] = { 2.0e6f, -2.1e6f, NAN, -NAN, INFINITY, -INFINITY, 1.0e30f, -1.0e30f };
	mtl_rtup_hist_t b;
	mtl_rtt_px_t r;
	float sum;
	int i, pass, frame, x;

	b = mtl_rtup_hist(5, 7, 0.0f, 0.0f, 2u);
	CHECK(!b.on && (b.x == 5) && (b.y == 7) && (b.fx == 0.0f) && (b.fy == 0.0f));
	b = mtl_rtup_hist(5, 7, 0.1f, -0.1f, 2u);                 /* 0.05 traced pixels: still the pixel's own */
	CHECK(!b.on);
	b = mtl_rtup_hist(5, 7, 4.0f, -2.0f, 2u);                 /* whole traced pixels: the pixel there alone */
	CHECK(!b.on && (b.x == 7) && (b.y == 6));
	r = mtl_rtup_reproject(5, 7, 4.0f, -2.0f, 2u, 16, 16);
	CHECK(r.ok && ((int)r.x == b.x) && ((int)r.y == b.y));
	b = mtl_rtup_hist(5, 7, 1.0f, 0.0f, 2u);                  /* half a traced pixel to the right */
	CHECK(b.on && (b.x == 5) && (b.y == 7) && (b.fx == 0.5f) && (b.fy == 0.0f));
	CHECK((mtl_rtup_hist_w(b, 0) == 0.5f) && (mtl_rtup_hist_w(b, 1) == 0.5f) && (mtl_rtup_hist_w(b, 2) == 0.0f) &&
		(mtl_rtup_hist_w(b, 3) == 0.0f));
	b = mtl_rtup_hist(5, 7, -0.5f, 1.5f, 2u);                 /* a quarter left, three quarters down */
	CHECK(b.on && (b.x == 4) && (b.y == 7) && (b.fx == 0.75f) && (b.fy == 0.75f));
	sum = 0.0f;

	for (i = 0; i < 4; i++)
	{
		sum += mtl_rtup_hist_w(b, i);
	}

	CHECK(near(sum, 1.0f));
	CHECK(mtl_rtup_hist_w(b, 3) == 0.5625f);
	b = mtl_rtup_hist(5, 7, 1.0f, 0.0f, 1u);                  /* divisor 1: a whole pixel */
	CHECK(!b.on && (b.x == 6));
	b = mtl_rtup_hist(0, 0, -3.0f, 0.0f, 3u);                 /* off the left side: the taps' own range test refuses it */
	CHECK(!b.on && (b.x == -1));

	/*
	 * a vector that is not finite, or too long for the casts, on either
	 * axis: the whole answer is 0, so nothing of the vector is left in it
	 * (without the guard on is 0 for a NaN too, but the place is a NaN)
	 */
	for (i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++)
	{
		b = mtl_rtup_hist(5, 7, bad[i], 0.0f, 2u);
		CHECK(!b.on && (b.x == 0) && (b.y == 0) && (b.fx == 0.0f) && (b.fy == 0.0f));
		b = mtl_rtup_hist(5, 7, 0.0f, bad[i], 2u);
		CHECK(!b.on && (b.x == 0) && (b.y == 0) && (b.fx == 0.0f) && (b.fy == 0.0f));
	}

	/* the longest that is taken: a point short of 1.0e6 traced pixels, on both sides of 0 */
	b = mtl_rtup_hist(0, 0, 999999.5f, -999999.5f, 1u);
	CHECK(b.on && (b.x == 999999) && (b.y == -1000000) && (b.fx == 0.5f) && (b.fy == 0.5f));

	/* the tap with the most weight is RT7's nearest pixel */
	for (i = 0; i < 400; i++)
	{
		const float mx = (float)((i * 37) % 101) * 0.13f - 6.0f, my = (float)((i * 53) % 89) * 0.17f - 7.0f;
		int best = 0, k;

		b = mtl_rtup_hist(20, 20, mx, my, 2u);
		r = mtl_rtup_reproject(20, 20, mx, my, 2u, 64, 64);

		/* halfway between two pixels neither is the nearer */
		if ((fabsf(b.fx - 0.5f) < 1.0e-3f) || (fabsf(b.fy - 0.5f) < 1.0e-3f))
		{
			continue;
		}

		for (k = 1; k < 4; k++)
		{
			if (mtl_rtup_hist_w(b, k) > mtl_rtup_hist_w(b, best))
			{
				best = k;
			}
		}

		CHECK(r.ok && ((int)r.x == b.x + (best & 1)) && ((int)r.y == b.y + ((best >> 1) & 1)));
	}

	/* the edge: 1 left of it and 0 right, moving right 0.3 traced pixels a view; pass 0 the nearest, pass 1 between */
	for (pass = 0; pass < 2; pass++)
	{
		float hist[64], next[64], edge = 20.0f, at = 0.0f;

		for (x = 0; x < 64; x++)
		{
			hist[x] = ((float)x + 0.5f < edge) ? 1.0f : 0.0f;
		}

		for (frame = 0; frame < 60; frame++)
		{
			edge += 0.3f;

			for (x = 0; x < 64; x++)
			{
				const float cur = ((float)x + 0.5f < edge) ? 1.0f : 0.0f;
				float h;

				/* where the pixel was: 0.3 to the left, 0.6 render pixels at divisor 2 */
				b = mtl_rtup_hist((unsigned)x, 0, -0.6f, 0.0f, 2u);
				r = mtl_rtup_reproject((unsigned)x, 0, -0.6f, 0.0f, 2u, 64, 1);
				h = r.ok ? hist[r.x] : cur;

				if (pass && b.on && (b.x >= 0) && (b.x + 1 < 64))
				{
					h = mtl_rtup_hist_w(b, 0) * hist[b.x] + mtl_rtup_hist_w(b, 1) * hist[b.x + 1];
				}

				next[x] = 0.9f * h + 0.1f * cur;
			}

			memcpy(hist, next, sizeof(hist));
		}

		/* where the accumulated edge stands: the sum of the row is the place of a step from 1 to 0 */
		for (x = 0; x < 64; x++)
		{
			at += hist[x];
		}

		CHECK(pass ? (edge - at < 0.5f) : (edge - at > 2.0f));
		CHECK(edge - at > -0.5f);
		printf("rm_rtup_test: an edge at 0.3 traced pixels a view, 60 views, the history %s: %.2f traced pixels behind\n",
				pass ? "between two pixels" : "from the nearest pixel", (double)(edge - at));
	}
}

/*
 * TASK417: the surface the history keeps. The material comes back; two
 * normals of one material differ; a float holds every value.
 */
static void
test_surface(void)
{
	const unsigned wall = mtl_rtup_surface(1u, 1.0f, 0.5f, 0.5f), side = mtl_rtup_surface(1u, 0.5f, 1.0f, 0.5f);
	const unsigned most = mtl_rtup_surface(255u, 1.0f, 1.0f, 1.0f);

	CHECK(wall != side);
	CHECK((mtl_rtup_surface_mat(wall) == 1u) && (mtl_rtup_surface_mat(side) == 1u) && (mtl_rtup_surface_mat(most) == 255u));
	CHECK(mtl_rtup_surface(1u, 1.0f, 0.5f, 0.5f) == wall);
	CHECK(mtl_rtup_surface(2u, 1.0f, 0.5f, 0.5f) != wall);
	CHECK(mtl_rtup_surface(0u, 0.0f, 0.0f, 0.0f) == 0u);
	CHECK(most == 0x7fffffu);
	CHECK((unsigned)(float)most == most);
	CHECK((unsigned)(float)wall == wall);
	CHECK(mtl_rtup_surface(1u, NAN, 2.0f, -1.0f) == (1u | (31u << 13)));
	CHECK(mtl_rtup_surface(0x101u, 0.0f, 0.0f, 0.0f) == 1u);

	/* the layout that tests/metal/rm_rtdenoise_test.c writes out: 8 bits, then 5 a part, the first part lowest */
	CHECK(mtl_rtup_surface(1u, 16.0f / 31.0f, 16.0f / 31.0f, 1.0f) == (1u | (16u << 8) | (16u << 13) | (31u << 18)));

	/* a step of the stored normal that the G-buffer can hold apart, 1/16, is another surface */
	CHECK(mtl_rtup_surface(1u, 0.5f, 0.5f, 0.5f) != mtl_rtup_surface(1u, 0.5625f, 0.5f, 0.5f));
}

int
main(void)
{
	test_hist();
	test_surface();
	test_div();
	test_identity();
	test_depth();
	test_material();
	test_other();
	test_fallback();
	test_own();
	test_bilinear();
	test_nonfinite();
	test_image();
	test_reproject();
	test_light();
	printf("rm_rtup_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
