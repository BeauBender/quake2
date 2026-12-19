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
 * =======================================================================
 *
 * Host test of the ray-traced light's limit (TASK196, HD6): the decision
 * (rm_hdr_light_max, rm_hdr_light_format in rm_pure.c) and every clamp of
 * the shared headers that takes it, from a trace's light to the resolve.
 * At the stock path's limit, exactly 1, each result is the one the limit
 * above it gives held to 1, bit for bit, over a sweep; at r_hdr 1's a
 * value above 1 comes out as it went in, infinity is the limit, and a
 * value that is not a number and a negative one are 0 at both. Built and
 * run by tests/check-ref-metal.sh, which also builds it against a mutant
 * of each clamp that it must fail.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rmb.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_gbuf_math.h"
#include "../../src/client/refresh/metal/common/mtl_rts_math.h"
#include "../../src/client/refresh/metal/common/mtl_rtsun_math.h"
#include "../../src/client/refresh/metal/common/mtl_rtdir_math.h"
#include "../../src/client/refresh/metal/common/mtl_rtsky_math.h"
#include "../../src/client/refresh/metal/common/mtl_rtmt_math.h"
#include "../../src/client/refresh/metal/common/mtl_rtpd_math.h"

/* src/common/shared/shared.c, linked for rm_pure.c, prints through the engine */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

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

/* the two limits, from the decision */
static float sdr, hdr;

static mtl_rgba_t
rgba(float r, float g, float b, float a)
{
	mtl_rgba_t c;

	c.r = r;
	c.g = g;
	c.b = b;
	c.a = a;
	return c;
}

static mtl_rtp_rgba_t
prgba(float r, float g, float b, float a)
{
	mtl_rtp_rgba_t c;

	c.r = r;
	c.g = g;
	c.b = b;
	c.a = a;
	return c;
}

/* bit for bit */
static int
same(float a, float b)
{
	return memcmp(&a, &b, sizeof(a)) == 0;
}

static float
held(float v)
{
	return (v < 1.0f) ? v : 1.0f;
}

/* the stock path: a limit of exactly 1 and the 16-bit store; the float16 path: a finite limit above 1 and its store */
static void
test_decision(void)
{
	CHECK(same(rm_hdr_light_max(0), 1.0f));
	CHECK(isfinite(rm_hdr_light_max(1)) && (rm_hdr_light_max(1) > 1.0f));
	CHECK(same(rm_hdr_light_max(1), RM_HDR_LIGHT_MAX));
	CHECK(rm_hdr_light_max(1) < 65504.0f);   /* float16 holds it */
	CHECK(rm_hdr_light_format(0) == RM_FMT_RGBA16);
	CHECK(rm_hdr_light_format(1) == RM_FMT_RGBA16F);
	CHECK((RM_FMT_RGBA16 == 110) && (RM_FMT_RGBA16F == 115));
	/* the view's format and its light's change together */
	CHECK(rm_hdr_format(1) == rm_hdr_light_format(1));
}

static void
test_clamp(void)
{
	CHECK(same(mtl_light_clamp(0.25f, sdr), 0.25f) && same(mtl_light_clamp(0.25f, hdr), 0.25f));
	CHECK(same(mtl_light_clamp(3.0f, sdr), 1.0f) && same(mtl_light_clamp(3.0f, hdr), 3.0f));
	CHECK(same(mtl_light_clamp(INFINITY, sdr), 1.0f) && same(mtl_light_clamp(INFINITY, hdr), hdr));
	CHECK(same(mtl_light_clamp(NAN, sdr), 0.0f) && same(mtl_light_clamp(NAN, hdr), 0.0f));
	CHECK(same(mtl_light_clamp(-2.0f, sdr), 0.0f) && same(mtl_light_clamp(-INFINITY, hdr), 0.0f));
}

/* the sun's term over the light (the trace, the denoiser, the accumulation and the upsample all call it) */
static void
test_sun(void)
{
	mtl_rgba_t c;

	c = mtl_rtsun_light(rgba(0.5f, 0.5f, 0.5f, 1), 1, MTL_RTSUN_C_LIT, 1, 1, 1.5f, 0.75f, 0.25f, hdr);
	CHECK(same(c.r, 2.0f) && same(c.g, 1.25f) && same(c.b, 0.75f) && same(c.a, 1.0f));
	c = mtl_rtsun_light(rgba(0.5f, 0.5f, 0.5f, 1), 1, MTL_RTSUN_C_LIT, 1, 1, 1.5f, 0.75f, 0.25f, sdr);
	CHECK(same(c.r, 1.0f) && same(c.g, 1.0f) && same(c.b, 0.75f));
	c = mtl_rtsun_light(rgba(0.5f, 0.5f, 0.5f, 1), 1, MTL_RTSUN_C_LIT, 1, 1, INFINITY, NAN, 1000, hdr);
	CHECK(same(c.r, hdr) && same(c.g, 0.0f) && same(c.b, hdr));
}

/* RT-primary's light: the exposed direct light, and the sky, the sun and the bounce added to it */
static void
test_dir(void)
{
	mtl_rgba_t c;

	c = mtl_rtdir_light(1.0f, 0.5f, 0.125f, 3, hdr);
	CHECK(same(c.r, 3.0f) && same(c.g, 1.5f) && same(c.b, 0.375f) && same(c.a, 1.0f));
	c = mtl_rtdir_light(1.0f, 0.5f, 0.125f, 3, sdr);
	CHECK(same(c.r, 1.0f) && same(c.g, 1.0f) && same(c.b, 0.375f));
	c = mtl_rtdir_light(INFINITY, NAN, -1, 1, hdr);
	CHECK(same(c.r, hdr) && same(c.g, 0.0f) && same(c.b, 0.0f));

	c = mtl_rtsky_light(rgba(1.5f, 0.5f, 0.25f, 1), 1.0f, 0.75f, 0.25f, 0, hdr);
	CHECK(same(c.r, 2.5f) && same(c.g, 1.25f) && same(c.b, 0.5f));
	c = mtl_rtsky_light(rgba(1.5f, 0.5f, 0.25f, 1), 1.0f, 0.75f, 0.25f, 0, sdr);
	CHECK(same(c.r, 1.0f) && same(c.g, 1.0f) && same(c.b, 0.5f));
	c = mtl_rtsky_light(rgba(1.5f, 0.5f, 0.25f, 1), INFINITY, NAN, -2, 0, hdr);
	CHECK(same(c.r, hdr) && same(c.g, 0.0f) && same(c.b, 0.0f));
}

/* the temporal accumulation: a light above 1 is blended, and its history is a history; past the limit it is neither */
static void
test_temporal(void)
{
	const mtl_rtp_rgba_t h = prgba(3.0f, 2.0f, 1.5f, 4.0f);
	mtl_rtm_v3_t l;
	mtl_rtp_px_t p;

	CHECK(mtl_rtp_light_ok(3.0f, hdr) && !mtl_rtp_light_ok(3.0f, sdr));
	CHECK(mtl_rtp_light_ok(hdr, hdr) && !mtl_rtp_light_ok(hdr * 1.001f, hdr));
	CHECK(mtl_rtp_light_ok(1.0f, sdr) && !mtl_rtp_light_ok(1.0000001f, sdr));
	CHECK(!mtl_rtp_light_ok(INFINITY, hdr) && !mtl_rtp_light_ok(NAN, hdr) && !mtl_rtp_light_ok(-1.0f, hdr));

	CHECK(same(mtl_rtp_clamp(3.0f, hdr), 3.0f) && same(mtl_rtp_clamp(3.0f, sdr), 1.0f));
	CHECK(same(mtl_rtp_clamp(INFINITY, hdr), hdr) && same(mtl_rtp_clamp(INFINITY, sdr), 1.0f));
	CHECK(same(mtl_rtp_clamp(NAN, hdr), 0.0f) && same(mtl_rtp_clamp(-3.0f, hdr), 0.0f));

	/* each channel of the history is judged */
	CHECK(mtl_rtp_reject(0u, 1, 1, 1, 0, 1u, 1u, h, hdr) == 0u);
	CHECK(mtl_rtp_reject(0u, 1, 1, 1, 0, 1u, 1u, h, sdr) == MTL_RTP_REJ_BAD);
	CHECK(mtl_rtp_reject(0u, 1, 1, 1, 0, 1u, 1u, prgba(hdr * 2, 0, 0, 4), hdr) == MTL_RTP_REJ_BAD);
	CHECK(mtl_rtp_reject(0u, 1, 1, 1, 0, 1u, 1u, prgba(0, hdr * 2, 0, 4), hdr) == MTL_RTP_REJ_BAD);
	CHECK(mtl_rtp_reject(0u, 1, 1, 1, 0, 1u, 1u, prgba(0, 0, hdr * 2, 4), hdr) == MTL_RTP_REJ_BAD);

	p = mtl_rtp_pixel(1, 0u, prgba(3, 2, 1.5f, 1), h, 0.25f, hdr);
	CHECK(same(p.out.r, 3.0f) && same(p.out.g, 2.0f) && same(p.out.b, 1.5f) && same(p.hist.r, 3.0f));
	p = mtl_rtp_pixel(1, MTL_RTP_REJ_BAD, prgba(3, 2, 1.5f, 1), h, 0.25f, sdr);
	CHECK(same(p.out.r, 1.0f) && same(p.out.g, 1.0f) && same(p.out.b, 1.0f));

	l.x = 3.0f;
	l.y = 2.0f;
	l.z = 1.5f;
	p = mtl_rtmt_pixel(0u, l, h, 0.25f, hdr);
	CHECK(same(p.out.r, 3.0f) && same(p.out.g, 2.0f) && same(p.out.b, 1.5f));
	p = mtl_rtmt_pixel(MTL_RTP_REJ_BAD, l, h, 0.25f, sdr);
	CHECK(same(p.out.r, 1.0f) && same(p.out.g, 1.0f) && same(p.out.b, 1.0f));
}

/* RT-primary's filter */
static void
test_filter(void)
{
	const mtl_rtao_v3_t up = { 0.0f, 0.0f, 1.0f };
	const mtl_rtp_rgba_t h = prgba(3.0f, 2.0f, 1.5f, 1.0f);
	const float w = mtl_rtpd_weight(0, 0, 100, 100, up, up, MTL_GB_MAT_WORLD, MTL_GB_MAT_WORLD, 1.0f, 1.0f);
	mtl_rtpd_acc_t s = mtl_rtpd_acc();
	mtl_rtp_rgba_t r;

	s = mtl_rtpd_add(s, w, h);
	r = mtl_rtpd_result(s, h, 1, hdr);
	CHECK((fabsf(r.r - 3) < 1e-5f) && (fabsf(r.g - 2) < 1e-5f) && (fabsf(r.b - 1.5f) < 1e-5f) && same(r.a, 1));
	r = mtl_rtpd_result(s, h, 1, sdr);
	CHECK(same(r.r, 1.0f) && same(r.g, 1.0f) && same(r.b, 1.0f));
}

/* a dynamic light over a light above 1 keeps it, where the stock store scales it down to 1; the alpha at most 1 at both */
static void
test_dlight(void)
{
	mtl_rgba_t c;

	c = mtl_rts_light(rgba(3, 1.5f, 0.5f, 1), 255, 0, 0, hdr);
	CHECK(same(c.r, 4.0f) && same(c.g, 1.5f) && same(c.b, 0.5f) && same(c.a, 1.0f));
	c = mtl_rts_light(rgba(3, 1.5f, 0.5f, 1), 255, 0, 0, sdr);
	CHECK(same(c.r, 1.0f) && same(c.g, 0.375f) && same(c.b, 0.125f) && same(c.a, 1.0f));
	c = mtl_rts_light(rgba(hdr, hdr / 2, 0, 1), 255 * hdr, 0, 0, hdr);
	CHECK(same(c.r, hdr) && same(c.g, hdr / 4));
}

/* the resolve: every environment, every lightmapped material; the stock function where the light is the raster's */
static void
test_resolve(void)
{
	const mtl_rgba_t a = rgba(0.5f, 0.75f, 1.0f, 1), l = rgba(3.0f, 2.0f, 0.25f, 1);
	mtl_rgba_t c, s;

	c = mtl_gb_resolve(a, l, MTL_GB_MAT_WORLD, MTL_LM_COMBINE, 2, hdr);
	CHECK(same(c.r, 3.0f) && same(c.g, 3.0f) && same(c.b, 0.5f));
	c = mtl_gb_resolve(a, l, MTL_GB_MAT_WORLD, MTL_LM_COMBINE, 2, sdr);
	CHECK(same(c.r, 1.0f) && same(c.g, 1.0f) && same(c.b, 0.5f));
	c = mtl_gb_resolve(a, rgba(0.5f, 0.5f, 1.5f, 1), MTL_GB_MAT_WORLD, MTL_LM_COMBINE, 2, hdr);
	CHECK(same(c.r, 0.5f) && same(c.b, 3.0f));
	c = mtl_gb_resolve(a, l, MTL_GB_MAT_WORLD, MTL_LM_COMBINE, 2, sdr);
	s = mtl_world_lm(a, l, MTL_LM_COMBINE, 2);
	CHECK(!memcmp(&c, &s, sizeof(c)));   /* the forward pass's clamp stays at 1 */
	c = mtl_gb_resolve(a, rgba(1000, INFINITY, NAN, 1), MTL_GB_MAT_WORLD, MTL_LM_COMBINE, 2, hdr);
	CHECK(same(c.r, hdr) && same(c.g, hdr) && same(c.b, 0.0f));
	c = mtl_gb_resolve(a, l, MTL_GB_MAT_WORLD, MTL_LM_MODULATE, 1, hdr);
	CHECK(same(c.r, 1.5f) && same(c.g, 1.5f) && same(c.b, 0.25f));
}

/* at the limit 1 each function gives what the limit above 1 gives, held to 1, bit for bit */
static void
test_sweep(void)
{
	const mtl_rtao_v3_t up = { 0.0f, 0.0f, 1.0f };
	const float w = mtl_rtpd_weight(0, 0, 100, 100, up, up, MTL_GB_MAT_WORLD, MTL_GB_MAT_WORLD, 1.0f, 1.0f);
	int i, j, sun = 1, dir = 1, sky = 1, clamp = 1, ok = 1, filter = 1, dl = 1, res = 1;

	for (i = 0; i <= 512; i++)
	{
		for (j = 0; j <= 128; j++)
		{
			const float x = (float)i / 255.0f, y = (float)j / 64.0f;
			const mtl_rgba_t b = rgba(held(x), held(y), held(x * y), 1);
			const mtl_rtp_rgba_t h = prgba(x, y, x * y, 1);
			mtl_rgba_t p, q;
			mtl_rtpd_acc_t s = mtl_rtpd_acc();
			mtl_rtp_rgba_t u, v;

			p = mtl_rtsun_light(b, 1, MTL_RTSUN_C_LIT, 0.7f, 0.9f, y, x, y, sdr);
			q = mtl_rtsun_light(b, 1, MTL_RTSUN_C_LIT, 0.7f, 0.9f, y, x, y, hdr);
			sun &= same(p.r, held(q.r)) && same(p.g, held(q.g)) && same(p.b, held(q.b)) && same(p.a, q.a);
			p = mtl_rtdir_light(x, y, x * y, 1.3f, sdr);
			q = mtl_rtdir_light(x, y, x * y, 1.3f, hdr);
			dir &= same(p.r, held(q.r)) && same(p.g, held(q.g)) && same(p.b, held(q.b)) && same(p.a, q.a);
			p = mtl_rtsky_light(b, y, x, x * y, j & 1, sdr);
			q = mtl_rtsky_light(b, y, x, x * y, j & 1, hdr);
			sky &= same(p.r, held(q.r)) && same(p.g, held(q.g)) && same(p.b, held(q.b)) && same(p.a, q.a);
			clamp &= same(mtl_rtp_clamp(x * y, sdr), held(mtl_rtp_clamp(x * y, hdr)));
			ok &= mtl_rtp_light_ok(x * y, sdr) == (x * y <= 1.0f);
			s = mtl_rtpd_add(s, w, h);
			u = mtl_rtpd_result(s, h, 1, sdr);
			v = mtl_rtpd_result(s, h, 1, hdr);
			filter &= same(u.r, held(v.r)) && same(u.g, held(v.g)) && same(u.b, held(v.b));
			p = mtl_rts_light(b, y * 100, 0, x * 100, sdr);
			dl &= (p.r <= 1.0f) && (p.g <= 1.0f) && (p.b <= 1.0f) && (p.a <= 1.0f);
			p = mtl_gb_resolve(b, b, MTL_GB_MAT_WORLD, MTL_LM_COMBINE, 4, sdr);
			q = mtl_gb_resolve(b, b, MTL_GB_MAT_WORLD, MTL_LM_COMBINE, 4, hdr);
			res &= same(p.r, held(q.r)) && same(p.g, held(q.g)) && same(p.b, held(q.b)) && same(p.a, q.a);
			q = mtl_world_lm(b, b, MTL_LM_COMBINE, 4);
			res &= !memcmp(&p, &q, sizeof(p));
		}
	}

	CHECK(sun);
	CHECK(dir);
	CHECK(sky);
	CHECK(clamp);
	CHECK(ok);
	CHECK(filter);
	CHECK(dl);
	CHECK(res);
}

/* a traced model pixel's tag, an alpha of k/255, read back out of a float16 store */
static void
test_tag(void)
{
	unsigned k;
	int all = 1;

	for (k = 0; k < 256; k++)
	{
		const __fp16 h = (__fp16)((float)k / 255.0f);

		all &= (unsigned)((float)h * 255.0f + 0.5f) == k;
	}

	CHECK(all);
}

int
main(void)
{
	sdr = rm_hdr_light_max(0);
	hdr = rm_hdr_light_max(1);
	test_decision();
	test_clamp();
	test_sun();
	test_dir();
	test_temporal();
	test_filter();
	test_dlight();
	test_resolve();
	test_sweep();
	test_tag();
	printf("rm_hdrlight_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
