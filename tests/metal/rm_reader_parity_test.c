/*
 * TASK260, FIX247: the value readers the menu mirrors, against the renderer's, in one
 * host binary built by tests/check-ref-metal.sh: src/client/menu/vidrules.c
 * (VidRules_ScalerIndex, VidRules_DenoiserIndex, VidRules_WaterOn, VidRules_WaterHitsIndex,
 * VidRules_AOScaleIndex, VidRules_AORaysIndex, VidRules_HdrInForce) over
 * rm_metalfx.c (rm_fx_mode_of, rm_dn_of), rm_rtwater.c (rm_rtw_on, rm_rtw_hits),
 * rm_rtao.c (rm_rtao_div, rm_rtao_rays) and rm_pure.c (rm_hdr_mode).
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
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "common/rm_ab_value.h"
#include "common/rm_ao_reader.h"
#include "common/rm_pres_table.h"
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

/*
 * FIX270: r_rt_ao as the renderer runs it, the value rm_rtaoscene.c hands rm_rtao_on: RM_Effect (rm_main.c) takes
 * the B side of r_rt_ab over the user's value (rm_ab_value, which is common/rm_ab_value.h's rm_ab_lookup:
 * rm_rtgate_test.c holds the two equal), then rm_pres_value (rm_rtgate.c: the mode's row, else that value), for the
 * mode in force (rm_pres_decide: a mode that needs ray tracing is Stock on a device without it). This host binary
 * links neither rm_main.c nor rm_rtgate.c, so tests/check-ref-metal.sh (segment 10.26) pins each of those lines.
 */
static float
effect_ao(int mode, const char *ab, float user)
{
	char b[RM_AB_MAXVALUE];
	float v;

	if (ab && ab[0] && rm_ab_lookup(ab, "r_rt_ao", b, sizeof(b)))
	{
		user = (float)strtod(b, NULL);
	}
	return rm_pres_row(mode, "r_rt_ao", &v) ? v : user;
}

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

	{
		/*
		 * FIX270: the menu's AO lists (VidRules_AOOn, which videomenu.c greys them by) against the renderer's AO
		 * (rm_rtao_on of effect_ao), every value of the sweep under every presentation and B side, on a device with
		 * and without ray tracing. tests/check-ref-metal.sh's reader-parity mutants maoraw (VidRules_AOOn reads the
		 * user's value, the menu before FIX270) and maoab (its A/B step dropped) fail here: "x|r_rt_ao=0;" over a
		 * user's 1 under Stock (both), and Retro's or Ray traced's row over a user's 1 (maoraw).
		 */
		const float ao_sweep[] = { 0.0f, 1.0f, 2.0f, -1.0f, 0.5f, 1e30f, INFINITY, -INFINITY, NAN };
		const char *ab_sides[] = {
			"",                                    /* A: the user's values */
			"x|r_rt_ao=0;",                        /* B reads AO off */
			"x|r_rt_ao=1;",                        /* B reads AO on */
			"x|r_rt_ao=nan;",                      /* B's value not finite: off on both sides */
			"x|r_rt_ao=inf;",
			"x|r_rt_ao=;",                         /* an empty value: strtod reads 0 */
			"x|r_rt_ao_range=64;",                 /* a B side without r_rt_ao: the user's stands */
			"B: y|r_rt_ao_range=32;r_rt_ao=2;",    /* r_rt_ao after a longer name that begins like it */
			"x|r_rt_ao=0",                         /* no ';': not a B side the harness wrote, the user's stands */
			"x r_rt_ao=0;",                        /* no '|': the same */
		};

		for (size_t i = 0; i < sizeof(ao_sweep) / sizeof(ao_sweep[0]); i++)
		{
			const float v = ao_sweep[i];

			for (int mode = 0; mode < RM_PRES_COUNT; mode++)
			{
				for (size_t a = 0; a < sizeof(ab_sides) / sizeof(ab_sides[0]); a++)
				{
					const char *ab = ab_sides[a];
					char b[RM_AB_MAXVALUE];
					const int over = rm_ab_lookup(ab, "r_rt_ao", b, sizeof(b)) || rm_pres_row(mode, "r_rt_ao", NULL);
					/* on a device without ray tracing the renderer runs Stock in place of a mode that needs it */
					const int nort_mode = rm_pres_needs_rt(mode) ? RM_PRES_STOCK : mode;
					const char *why = "unset";

					CHECK(rm_rtao_on(effect_ao(mode, ab, v), 1, 0) == VidRules_AOOn("metal", 1, (float)mode, ab, v, &why), "r_rt_ao %g, presentation %d, r_rt_ab \"%s\": renderer %d, menu %d", v, mode, ab,
						rm_rtao_on(effect_ao(mode, ab, v), 1, 0), VidRules_AOOn("metal", 1, (float)mode, ab, v, NULL));
					/* the reason line: only for AO off, and only when an overlay holds r_rt_ao */
					CHECK((why == NULL) == (VidRules_AOOn("metal", 1, (float)mode, ab, v, NULL) || !over),
						"r_rt_ao %g, presentation %d, r_rt_ab \"%s\": reason %s", v, mode, ab, why ? why : "(none)");
					/* without ray tracing the menu reads the mode in force, as rm_pres_decide picks it */
					CHECK(rm_ao_read(effect_ao(nort_mode, ab, v)) == VidRules_AOOn("metal", 0, (float)mode, ab, v, NULL),
						"r_rt_ao %g, presentation %d, r_rt_ab \"%s\", no ray tracing: renderer's value %g, menu %d", v,
						mode, ab, effect_ao(nort_mode, ab, v), VidRules_AOOn("metal", 0, (float)mode, ab, v, NULL));
				}
			}
			/* r_rt_ab empty and Stock: the menu's decision is the one before FIX270, the user's value read alone */
			CHECK(VidRules_AOOn("metal", 1, 0.0f, "", v, NULL) == rm_ao_read(v), "r_rt_ao %g under Stock, A: menu %d, "
				"the user's value %d", v, VidRules_AOOn("metal", 1, 0.0f, "", v, NULL), rm_ao_read(v));
		}
		/* the cases the mutants turn: the B side and the presentation over a user's 1 */
		CHECK(!VidRules_AOOn("metal", 1, 0.0f, "x|r_rt_ao=0;", 1.0f, NULL), "A/B 0 over the user's 1: AO on in the menu");
		CHECK(VidRules_AOOn("metal", 1, 0.0f, "x|r_rt_ao=1;", 0.0f, NULL), "A/B 1 over the user's 0: AO off in the menu");
		CHECK(!VidRules_AOOn("metal", 1, (float)RM_PRES_RETRO, "", 1.0f, NULL), "Retro over the user's 1: AO on in the menu");
		CHECK(VidRules_AOOn("metal", 1, (float)RM_PRES_ENHANCED, "x|r_rt_ao=0;", 0.0f, NULL),
			"Enhanced over A/B 0: AO off in the menu (the presentation reads after the B side)");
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
