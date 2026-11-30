/*
 * TASK260: the value readers the menu mirrors, against the renderer's, in one
 * host binary built by tests/check-ref-metal.sh: src/client/menu/vidrules.c
 * (VidRules_DenoiserIndex, VidRules_WaterOn, VidRules_WaterHitsIndex,
 * VidRules_AOScaleIndex, VidRules_AORaysIndex, VidRules_HdrInForce) over
 * rm_metalfx.c (rm_dn_of), rm_rtwater.c (rm_rtw_on, rm_rtw_hits),
 * rm_rtao.c (rm_rtao_div, rm_rtao_rays) and rm_pure.c (rm_hdr_mode).
 *
 * Each cvar value of the sweep, the ones that are not finite among them, must
 * read the same on both sides: after `set r_rt_denoiser inf` the menu must
 * show what the renderer draws.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "header/rm_metalfx.h"
#include "header/rm_rtao.h"
#include "header/rm_rtwater.h"
#include "header/rmb.h"
#include "header/vidrules.h"

/* the one engine symbol shared.c, which rm_pure.c and vidrules.c link, leaves out */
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

int
main(void)
{
	const float sweep[] = { 0.0f, 1.0f, 1.5f, 2.0f, 7.0f, 1e30f, INFINITY, -INFINITY, NAN, -1.0f, 0.5f, 3.0f };

	for (size_t i = 0; i < sizeof(sweep) / sizeof(sweep[0]); i++)
	{
		const float v = sweep[i];

		CHECK(rm_dn_of(v) == VidRules_DenoiserIndex(v), "r_rt_denoiser %g: renderer %d, menu %d", v, rm_dn_of(v),
			VidRules_DenoiserIndex(v));
		CHECK(rm_rtw_on(v, 1, 1) == VidRules_WaterOn(v), "r_rt_water %g: renderer %d, menu %d", v,
			rm_rtw_on(v, 1, 1), VidRules_WaterOn(v));
		CHECK(rm_rtw_hits(v) == VidRules_WaterHitsIndex(v), "r_rt_water_hits %g: renderer %d, menu %d", v,
			rm_rtw_hits(v), VidRules_WaterHitsIndex(v));
		CHECK(rm_rtao_div(v) == VidRules_AOScaleIndex(v) + 1, "r_rt_ao_scale %g: renderer divisor %d, menu row %d", v,
			rm_rtao_div(v), VidRules_AOScaleIndex(v));
		CHECK(rm_rtao_rays(v) == VidRules_AORaysIndex(v) + 1, "r_rt_ao_rays %g: renderer rays %d, menu row %d", v,
			rm_rtao_rays(v), VidRules_AORaysIndex(v));
		CHECK(rm_hdr_mode(v) == VidRules_HdrInForce(v, 0.0f), "r_hdr %g: renderer %d, menu %d", v, rm_hdr_mode(v),
			VidRules_HdrInForce(v, 0.0f));
	}

	printf("rm_reader_parity_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
