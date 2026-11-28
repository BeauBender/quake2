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
 * Host test of the image-quality program's renderer outputs (TASK110
 * slice 3a, docs/runbook/TASK110.md): the region view's class of a pixel
 * and the forward pass's marks (common/mtl_iq_math.h, rm_gbuf.c), the
 * linear depth view's code (common/mtl_iq_math.h) and RT7's converged
 * reference (rm_rttemporal.c with common/mtl_rtt_math.h's blend). Each
 * failed check prints "FAIL <case>" first, so tests/check-ref-metal.sh
 * can tell which case refused a mutant.
 *
 * =======================================================================
 */

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_gbuf.h"
#include "../../src/client/refresh/metal/header/rm_rttemporal.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_iq_math.h"

/* src/common/shared/shared.c, linked for rm_pure.c, prints through the engine */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

static int checks, failures;
static const char *case_name = "none";

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s\n", case_name); \
			printf("  %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* the region of a pixel from the material id alone: the raster's ids 1 to 4, nothing for any other */
static void
test_region_material(void)
{
	case_name = "region-material";
	CHECK(mtl_iq_region(MTL_GB_MAT_NONE, 0) == MTL_IQ_REGION_NONE);
	CHECK(mtl_iq_region(MTL_GB_MAT_WORLD, 0) == MTL_IQ_REGION_WORLD);
	CHECK(mtl_iq_region(MTL_GB_MAT_ALIAS, 0) == MTL_IQ_REGION_ALIAS);
	CHECK(mtl_iq_region(MTL_GB_MAT_WATER, 0) == MTL_IQ_REGION_WATER);
	CHECK(mtl_iq_region(MTL_GB_MAT_SKY, 0) == MTL_IQ_REGION_SKY);
	CHECK(mtl_iq_region(MTL_GB_MAT_TRANS, 0) == MTL_IQ_REGION_NONE);
	CHECK(mtl_iq_region(200, 0) == MTL_IQ_REGION_NONE);
	CHECK(MTL_IQ_REGION_WORLD == MTL_GB_MAT_WORLD && MTL_IQ_REGION_SKY == MTL_GB_MAT_SKY);
}

/* the stencil's low bits are the shadows' (gl1's test of bit 1 and its increment): they mark no region */
static void
test_region_low_bits(void)
{
	case_name = "region-low-bits";
	CHECK(mtl_iq_region(MTL_GB_MAT_WORLD, 1) == MTL_IQ_REGION_WORLD);
	CHECK(mtl_iq_region(MTL_GB_MAT_WORLD, 2) == MTL_IQ_REGION_WORLD);
	CHECK(mtl_iq_region(MTL_GB_MAT_ALIAS, 0x0f) == MTL_IQ_REGION_ALIAS);
	CHECK(mtl_iq_region(MTL_GB_MAT_NONE, 0x0f) == MTL_IQ_REGION_NONE);
}

/* a forward mark wins over the material id under it */
static void
test_region_forward(void)
{
	case_name = "region-forward";
	CHECK(mtl_iq_region(MTL_GB_MAT_WORLD, MTL_IQ_FWD_OTHER << MTL_IQ_FWD_SHIFT) == MTL_IQ_REGION_FORWARD);
	CHECK(mtl_iq_region(MTL_GB_MAT_NONE, MTL_IQ_FWD_OTHER << MTL_IQ_FWD_SHIFT) == MTL_IQ_REGION_FORWARD);
	CHECK(mtl_iq_region(MTL_GB_MAT_SKY, (MTL_IQ_FWD_OTHER << MTL_IQ_FWD_SHIFT) | 1) == MTL_IQ_REGION_FORWARD);
	CHECK(mtl_iq_region(MTL_GB_MAT_WORLD, 0x40) == MTL_IQ_REGION_WORLD);   /* no code 4: the material's */

	case_name = "region-weapon";
	CHECK(mtl_iq_region(MTL_GB_MAT_ALIAS, MTL_IQ_FWD_WEAPON << MTL_IQ_FWD_SHIFT) == MTL_IQ_REGION_WEAPON);
	CHECK(mtl_iq_region(MTL_GB_MAT_WORLD, (MTL_IQ_FWD_WEAPON << MTL_IQ_FWD_SHIFT) | 2) == MTL_IQ_REGION_WEAPON);

	case_name = "region-water";
	CHECK(mtl_iq_region(MTL_GB_MAT_WORLD, MTL_IQ_FWD_WATER << MTL_IQ_FWD_SHIFT) == MTL_IQ_REGION_WATER);
	CHECK(mtl_iq_region(MTL_GB_MAT_NONE, (MTL_IQ_FWD_WATER << MTL_IQ_FWD_SHIFT) | 1) == MTL_IQ_REGION_WATER);
}

/* each region's level is its id times 40, the material view's step, so imgq --matmask reads either view */
static void
test_region_level(void)
{
	unsigned r;

	case_name = "region-level";

	for (r = 0; r <= MTL_IQ_REGION_WEAPON; r++)
	{
		CHECK(mtl_iq_level(r) == r * 40u);
		CHECK(mtl_iq_level(r) <= 255u);
	}

	CHECK(mtl_iq_level(MTL_IQ_REGION_FORWARD) == 200u);
	CHECK(mtl_iq_level(MTL_IQ_REGION_WEAPON) == 240u);
	CHECK(mtl_iq_level(7) == 0u);
}

/* which draws mark the stencil: the forward pass of a GBUFFER view in the region view, the shadows never */
static void
test_region_ref(void)
{
	const int g = RM_GB_PATH_GBUFFER, f = RMB_GB_PASS_MOTION, s = RM_GB_SHOW_REGION;

	case_name = "region-ref";
	CHECK(rm_gb_region_ref(s, g, f, 0, MTL_IQ_FWD_OTHER) == 0x10u);
	CHECK(rm_gb_region_ref(s, g, f, 0, MTL_IQ_FWD_WEAPON) == 0x20u);
	CHECK(rm_gb_region_ref(s, g, f, 0, MTL_IQ_FWD_WATER) == 0x30u);

	case_name = "region-ref-show";
	CHECK(rm_gb_region_ref(0, g, f, 0, MTL_IQ_FWD_OTHER) == 0u);
	CHECK(rm_gb_region_ref(3, g, f, 0, MTL_IQ_FWD_OTHER) == 0u);
	CHECK(rm_gb_region_ref(RM_GB_SHOW_LINDEPTH, g, f, 0, MTL_IQ_FWD_OTHER) == 0u);

	case_name = "region-ref-path";
	CHECK(rm_gb_region_ref(s, RM_GB_PATH_MOTION, f, 0, MTL_IQ_FWD_OTHER) == 0u);
	CHECK(rm_gb_region_ref(s, RM_GB_PATH_FORWARD, f, 0, MTL_IQ_FWD_OTHER) == 0u);

	case_name = "region-ref-pass";
	CHECK(rm_gb_region_ref(s, g, RMB_GB_PASS_RASTER, 0, MTL_IQ_FWD_OTHER) == 0u);
	CHECK(rm_gb_region_ref(s, g, RMB_GB_PASS_NONE, 0, MTL_IQ_FWD_OTHER) == 0u);
	CHECK(rm_gb_region_ref(s, g, RMB_GB_PASS_OTHER, 0, MTL_IQ_FWD_OTHER) == 0u);

	case_name = "region-ref-shadow";
	CHECK(rm_gb_region_ref(s, g, f, 1, MTL_IQ_FWD_OTHER) == 0u);
	CHECK(rm_gb_region_ref(s, g, f, 1, MTL_IQ_FWD_WEAPON) == 0u);

	case_name = "region-ref-code";
	CHECK(rm_gb_region_ref(s, g, f, 0, MTL_IQ_FWD_NONE) == 0u);
	CHECK(rm_gb_region_ref(s, g, f, 0, 4) == 0u);
	CHECK(rm_gb_region_ref(s, g, f, 0, 16) == 0u);
}

/* the forward pass's code of an entity and of a translucent surface */
static void
test_region_codes(void)
{
	case_name = "fwd-entity";
	CHECK(rm_gb_fwd_entity(RM_RF_WEAPONMODEL) == MTL_IQ_FWD_WEAPON);
	CHECK(rm_gb_fwd_entity(RM_RF_WEAPONMODEL | RM_RF_TRANSLUCENT) == MTL_IQ_FWD_WEAPON);
	CHECK(rm_gb_fwd_entity(RM_RF_TRANSLUCENT) == MTL_IQ_FWD_OTHER);
	CHECK(rm_gb_fwd_entity(RM_RF_BEAM) == MTL_IQ_FWD_OTHER);
	CHECK(rm_gb_fwd_entity(0) == MTL_IQ_FWD_OTHER);

	case_name = "fwd-surface";
	CHECK(rm_gb_fwd_surface(1) == MTL_IQ_FWD_WATER);
	CHECK(rm_gb_fwd_surface(0x10) == MTL_IQ_FWD_WATER);
	CHECK(rm_gb_fwd_surface(0) == MTL_IQ_FWD_OTHER);
}

/* r_rt_gbuffer_show takes the two new views */
static void
test_show(void)
{
	case_name = "show";
	CHECK(RM_GB_SHOW_REGION == 7 && RM_GB_SHOW_LINDEPTH == 8 && RM_GB_SHOW_MAX == 8);
	CHECK(rm_gb_show(7) == RM_GB_SHOW_REGION);
	CHECK(rm_gb_show(8.5f) == RM_GB_SHOW_LINDEPTH);
	CHECK(rm_gb_show(9) == RM_GB_SHOW_MAX);
	CHECK(rm_gb_show(6) == 6);
}

/* glFrustum's depth row for znear n, zfar f, and the window depth of a point lin units in front */
static void
frustum_ab(double n, double f, float *a, float *b)
{
	*a = (float)(-(f + n) / (f - n));
	*b = (float)(-2.0 * f * n / (f - n));
}

static float
window_depth(double lin, float a, float b)
{
	return (float)((((double)a * -lin + (double)b) / lin + 1.0) * 0.5);
}

static int
near_code(unsigned c, double lin)
{
	const double want = lin * MTL_IQ_DEPTH_UNIT;

	return fabs((double)c - want) <= 1.0;
}

/* the linear distance in 1/16 units from the depth buffer's value, through the projection's depth row */
static void
test_depth(void)
{
	float a, b;

	frustum_ab(4.0, 4096.0, &a, &b);

	case_name = "depth-linear";
	CHECK(near_code(mtl_iq_depth_code(window_depth(100.0, a, b), a, b), 100.0));
	CHECK(near_code(mtl_iq_depth_code(window_depth(37.25, a, b), a, b), 37.25));
	CHECK(near_code(mtl_iq_depth_code(window_depth(1000.0, a, b), a, b), 1000.0));
	CHECK(near_code(mtl_iq_depth_code(0.0f, a, b), 4.0));               /* the near plane */
	CHECK(mtl_iq_depth_code(window_depth(100.0, a, b), a, b) != mtl_iq_depth_code(window_depth(101.0, a, b), a, b));
	/* d 0.5 is GL's z 0, so the distance is b / a exactly: 1600 sixteenths, and 1600.5 rounded up */
	CHECK(mtl_iq_depth_code(0.5f, -1.0f, -100.0f) == 1600u);
	CHECK(mtl_iq_depth_code(0.5f, -1.0f, -100.03125f) == 1601u);
	CHECK(mtl_iq_depth_code(0.5f, -1.0f, -100.0234375f) == 1600u);

	case_name = "depth-ratio";
	{
		const unsigned c1 = mtl_iq_depth_code(window_depth(200.0, a, b), a, b);
		const unsigned c2 = mtl_iq_depth_code(window_depth(400.0, a, b), a, b);

		CHECK(c1 > 0 && fabs((double)c2 / (double)c1 - 2.0) < 0.01);
	}

	case_name = "depth-none";
	CHECK(mtl_iq_depth_code(1.0f, a, b) == MTL_IQ_DEPTH_NONE);
	CHECK(mtl_iq_depth_code(1.5f, a, b) == MTL_IQ_DEPTH_NONE);
	CHECK(mtl_iq_depth_code(INFINITY, a, b) == MTL_IQ_DEPTH_NONE);
	CHECK(mtl_iq_depth_code(NAN, a, b) == MTL_IQ_DEPTH_NONE);
	CHECK(mtl_iq_depth_code(-0.25f, a, b) == MTL_IQ_DEPTH_NONE);

	case_name = "depth-max";
	CHECK(mtl_iq_depth_code(0.5f, -1.0f, -1e9f) == MTL_IQ_DEPTH_MAX);
	CHECK(mtl_iq_depth_code(0.5f, -1.0f, 1.0f) == MTL_IQ_DEPTH_NONE);  /* lin = 1 / -1: a negative distance */
	CHECK(mtl_iq_depth_code(0.5f, 0.0f, 1.0f) == MTL_IQ_DEPTH_NONE);   /* lin = 1 / 0: no finite distance */

	case_name = "depth-bytes";
	CHECK(mtl_iq_depth_byte(0x123456u, 0) == 0x12u);
	CHECK(mtl_iq_depth_byte(0x123456u, 1) == 0x34u);
	CHECK(mtl_iq_depth_byte(0x123456u, 2) == 0x56u);
	CHECK(mtl_iq_depth_byte(MTL_IQ_DEPTH_NONE, 0) == 255u && mtl_iq_depth_byte(MTL_IQ_DEPTH_NONE, 2) == 255u);

	case_name = "depth-decode";
	CHECK(mtl_iq_depth_units(1600u) == 100.0);
	CHECK(mtl_iq_depth_units(mtl_iq_depth_code(window_depth(250.0, a, b), a, b)) > 249.9);
	CHECK(mtl_iq_depth_units(mtl_iq_depth_code(window_depth(250.0, a, b), a, b)) < 250.1);
}

/* r_rt_temporal_reference: on for a finite value above 0 */
static void
test_reference(void)
{
	case_name = "ref-on";
	CHECK(rm_rtt_reference(1.0f));
	CHECK(rm_rtt_reference(0.5f));
	CHECK(!rm_rtt_reference(0.0f));
	CHECK(!rm_rtt_reference(-1.0f));
	CHECK(!rm_rtt_reference(NAN));
	CHECK(!rm_rtt_reference(INFINITY));

	case_name = "ref-alpha";
	CHECK(rm_rtt_alpha_ref(0.9f, 0.0f) == 0.9f);
	CHECK(rm_rtt_alpha_ref(5.0f, 0.0f) == RM_RTT_ALPHA_MAX);
	CHECK(rm_rtt_alpha_ref(0.0f, 0.0f) == 0.0f);
	CHECK(rm_rtt_alpha_ref(0.9f, NAN) == 0.9f);
	CHECK(rm_rtt_alpha_ref(0.9f, 1.0f) == RM_RTT_ALPHA_REF);
	CHECK(rm_rtt_alpha_ref(0.0f, 1.0f) == 0.0f);   /* r_rt_temporal 0 stays off */
	CHECK(rm_rtt_alpha_ref(-1.0f, 1.0f) == 0.0f);
	CHECK(rm_rtt_alpha_ref(0.01f, 1.0f) == RM_RTT_ALPHA_REF);
	CHECK(RM_RTT_ALPHA_REF == 1.0f);

	case_name = "ref-view";
	{
		rm_rtt_view_t v = rm_rtt_view_ref(0.9f, 1.0f, RM_RTT_RESET_CUT, 3.0f);

		CHECK(v.alpha == 1.0f && v.reset == RM_RTT_RESET_CUT && v.move == 3.0f);
		v = rm_rtt_view_ref(0.9f, 0.0f, 0, 2.0f);
		CHECK(v.alpha == 0.9f && v.reset == 0 && v.move == 2.0f);
		v = rm_rtt_view_ref(1.0f, 0.0f, 0, 0.0f);
		CHECK(v.alpha == RM_RTT_ALPHA_MAX);
	}

	case_name = "ref-denoise";
	CHECK(rm_rtt_denoise(0.0f));
	CHECK(rm_rtt_denoise(NAN));
	CHECK(!rm_rtt_denoise(1.0f));
}

/* the history after n samples x[0..n-1], blended as the kernels do with alpha */
static float
accumulate(const float *x, int n, float alpha)
{
	float h = 0.0f, c = 0.0f;
	int i;

	for (i = 0; i < n; i++)
	{
		const unsigned rej = (i == 0) ? MTL_RTT_REJ_RESET : 0u;

		h = mtl_rtt_blend(rej, x[i], h, c, alpha);
		c = mtl_rtt_count(rej, c);
	}

	return h;
}

/* at the reference's alpha the history is the plain mean of its samples; at 0.98 it is not */
static void
test_running_mean(void)
{
	float x[64], mean = 0.0f;
	int i;

	for (i = 0; i < 64; i++)
	{
		x[i] = (i % 3 == 0) ? 1.0f : (i % 3 == 1) ? 0.25f : 0.0f;
		mean += x[i];
	}

	mean /= 64.0f;

	case_name = "ref-mean";
	CHECK(fabsf(accumulate(x, 64, rm_rtt_alpha_ref(0.9f, 1.0f)) - mean) < 1e-5f);
	CHECK(fabsf(accumulate(x, 2, rm_rtt_alpha_ref(0.9f, 1.0f)) - 0.625f) < 1e-6f);
	CHECK(fabsf(accumulate(x, 64, rm_rtt_alpha_ref(5.0f, 0.0f)) - mean) > 1e-3f);
}

int
main(void)
{
	test_region_material();
	test_region_low_bits();
	test_region_forward();
	test_region_level();
	test_region_ref();
	test_region_codes();
	test_show();
	test_depth();
	test_reference();
	test_running_mean();

	printf("rm_iqout_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
