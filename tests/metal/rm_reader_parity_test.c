/*
 * TASK260, FIX247: the value readers the menu mirrors, against the renderer's, in one
 * host binary built by tests/check-ref-metal.sh: src/client/menu/vidrules.c
 * (VidRules_ScalerIndex, VidRules_DenoiserIndex, VidRules_WaterOn, VidRules_WaterHitsIndex,
 * VidRules_AOScaleIndex, VidRules_AORaysIndex, VidRules_HdrInForce) over
 * rm_metalfx.c (rm_fx_mode_of, rm_dn_of), rm_rtwater.c (rm_rtw_on, rm_rtw_hits),
 * rm_rtao.c (rm_rtao_div, rm_rtao_rays) and rm_pure.c (rm_hdr_mode; rm_hud_mode
 * against VidRules_PerfIndex's Metal HUD, TASK334).
 * The review of TASK260 adds the denoiser's overlays and the effects' wanted
 * test: VidRules_DenoiserAccumOverridden against rm_dn_temporal over
 * rm_dn_run, VidRules_MetalFXDecidedDn's denoised scaler against
 * rm_dn_metalfx, each on a GPU with and without the denoised scaler, and
 * VidRules_RTEffectWanted, VidRules_RTEffective and VidRules_RTWanted against rm_rt_wanted (rm_rt.c)
 * on a device with and without ray tracing.
 *
 * Each cvar value of the sweep, the ones that are not finite among them, must
 * read the same on both sides: after `set r_rt_denoiser inf` the menu must
 * show what the renderer draws.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "common/rm_ao_reader.h"
#include "header/rm_metalfx.h"
#include "header/rm_rt.h"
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
	/* the menu's mode mask and the renderer's has: the same bit per scaler, without and with the denoised one */
	const int masks[] = { VIDMFX_OFF | VIDMFX_SPATIAL | VIDMFX_TEMPORAL, VIDMFX_ALL & ~VIDMFX_INTERP, 0 };

	CHECK((VIDMFX_OFF == RM_FX_HAS(RM_FX_OFF)) && (VIDMFX_SPATIAL == RM_FX_HAS(RM_FX_SPATIAL)) &&
		(VIDMFX_TEMPORAL == RM_FX_HAS(RM_FX_TEMPORAL)) && (VIDMFX_DENOISED == RM_FX_HAS(RM_FX_DENOISED)),
		"the menu's VIDMFX_ bits are the renderer's RM_FX_HAS ones");

	{
		/* FIX260: the six values the card names, on both sides */
		const float ao_in[] = { NAN, INFINITY, -INFINITY, 0.0f, 1.0f, 2.0f };
		const int ao_out[] = { 0, 0, 0, 0, 1, 1 };

		for (size_t i = 0; i < sizeof(ao_in) / sizeof(ao_in[0]); i++)
		{
			CHECK(rm_rtao_on(ao_in[i], 1, 0) == ao_out[i] && rm_ao_read(ao_in[i]) == ao_out[i],
				"r_rt_ao %g: want %d, renderer %d, menu %d", ao_in[i], ao_out[i], rm_rtao_on(ao_in[i], 1, 0),
				rm_ao_read(ao_in[i]));
		}
	}

	for (size_t i = 0; i < sizeof(sweep) / sizeof(sweep[0]); i++)
	{
		const float v = sweep[i];
		const int gun = VIDTUNE_ACCUM_ROWS; /* the row after the four switches that rm_rt_wanted reads */

		CHECK(rm_fx_mode_of(v) == VidRules_ScalerIndex(v), "r_metalfx %g: renderer %d, menu %d", v, rm_fx_mode_of(v),
			VidRules_ScalerIndex(v));
		CHECK(rm_dn_of(v) == VidRules_DenoiserIndex(v), "r_rt_denoiser %g: renderer %d, menu %d", v, rm_dn_of(v),
			VidRules_DenoiserIndex(v));
		CHECK(rm_rtao_on(v, 1, 0) == rm_ao_read(v), "r_rt_ao %g: renderer %d, menu %d", v, rm_rtao_on(v, 1, 0),
			rm_ao_read(v));
		CHECK(rm_rtao_on(v, 1, 0) == rm_rt_wanted(v, 1), "r_rt_ao %g: rm_rtao_on %d, rm_rt_wanted %d", v,
			rm_rtao_on(v, 1, 0), rm_rt_wanted(v, 1));
		CHECK(rm_rtao_on(v, 0, 0) == 0, "r_rt_ao %g: on a device without ray tracing, %d", v, rm_rtao_on(v, 0, 0));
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
		CHECK(rm_hud_mode(v) == (VidRules_PerfIndex(0.0f, v) == VIDPERF_HUD), "metal_hud %g: renderer %d", v, rm_hud_mode(v));

		/* the denoiser's overlays, as RM_Effect (rm_main.c) runs them, the user's scaler and accumulation 0 and 1 */
		for (size_t m = 0; m < sizeof(masks) / sizeof(masks[0]); m++)
		{
			const int dn = rm_dn_run(v, (unsigned)masks[m]);
			const int renderer_over = (rm_dn_temporal(dn, 1.0f) == 0.0f);
			const int menu_over = VidRules_DenoiserAccumOverridden("metal", masks[m], v, NULL);

			/* one line names both readers: tests/check-ref-metal.sh (segment 10.27) pairs them there */
			CHECK((rm_dn_temporal(dn, 1.0f) == 0.0f) == (VidRules_DenoiserAccumOverridden("metal", masks[m], v, NULL) != 0), "r_rt_denoiser %g, modes %d: renderer accumulation %s, menu %s", v,
				masks[m], renderer_over ? "off" : "the user's", menu_over ? "greyed" : "the user's");

			for (int wanted = 0; wanted <= 1; wanted++)
			{
				const int renderer_dnfx = (rm_dn_metalfx(dn, wanted, 0.0f) == (float)RM_FX_DENOISED);
				const int menu_dnfx = (VidRules_MetalFXDecidedDn("metal", 1, 0.0f, masks[m], 0.0f, 0, v, wanted,
					NULL) == 3);

				CHECK((rm_dn_metalfx(dn, wanted, 0.0f) == (float)RM_FX_DENOISED) == (VidRules_MetalFXDecidedDn("metal", 1, 0.0f, masks[m], 0.0f, 0, v, wanted, NULL) == 3) && renderer_dnfx == menu_dnfx, "r_rt_denoiser %g, modes %d, wanted %d: renderer scaler %s, menu %s",
					v, masks[m], wanted, renderer_dnfx ? "denoised" : "the user's", menu_dnfx ? "denoised" : "the user's");
			}
		}

		/* an effect is wanted (the denoised scaler's condition), on a device with and without ray tracing */
		for (int rt = 0; rt <= 1; rt++)
		{
			CHECK(rm_rt_wanted(v, rt) == VidRules_RTEffectWanted(v, rt), "an effect at %g, ray tracing %d: renderer "
				"wanted %d, menu %d", v, rt, rm_rt_wanted(v, rt), VidRules_RTEffectWanted(v, rt));
			for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
			{
				/* FIX247: the switch as the menu shows it, the user's value being the one in force */
				CHECK(rm_rt_wanted(v, 1) == VidRules_RTEffective(k, "metal", rt, 0.0f, v), "%s %g: renderer "
					"wanted %d, menu shows %d", VidRules_RTControl(k)->cvar, v, rm_rt_wanted(v, 1),
					VidRules_RTEffective(k, "metal", rt, 0.0f, v));
				/* under Stock, which decides no switch, so the renderer's value is the cvar's */
				CHECK(rm_rt_wanted(v, rt) == VidRules_RTWanted(k, "metal", rt, 0.0f, v), "%s %g, ray tracing %d: "
					"renderer wanted %d, menu %d", VidRules_RTControl(k)->cvar, v, rt, rm_rt_wanted(v, rt),
					VidRules_RTWanted(k, "metal", rt, 0.0f, v));
			}
		}

		/* FIX247 round 2: the gun shadow is read raw by the renderer, RM_Effect(r_rt_gunshadow) != 0 in rm_rtscene.c
		   (tests/check-ref-metal.sh holds that line), so a value that is not finite is on there */
		CHECK(strcmp(VidRules_RTControl(gun)->cvar, "r_rt_gunshadow") == 0, "row %d is not the gun shadow", gun);
		CHECK((v != 0.0f) == (VidRules_RTEffective(gun, "metal", 1, 0.0f, v) != 0), "r_rt_gunshadow %g: "
			"renderer %d, menu shows %d", v, v != 0.0f, VidRules_RTEffective(gun, "metal", 1, 0.0f, v));
	}

	printf("rm_reader_parity_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
