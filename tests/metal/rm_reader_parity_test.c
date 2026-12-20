/*
 * TASK260, FIX247: the value readers the menu mirrors, against the renderer's, in one
 * host binary built by tests/check-ref-metal.sh: src/client/menu/vidrules.c
 * (VidRules_ScalerIndex, VidRules_DenoiserIndex, VidRules_WaterOn, VidRules_WaterHitsIndex,
 * VidRules_AOScaleIndex, VidRules_AORaysIndex, VidRules_HdrInForce) over
 * rm_metalfx.c (rm_fx_mode_of, rm_dn_of), rm_rtwater.c (rm_rtw_on, rm_rtw_hits),
 * rm_rtao.c (rm_rtao_div, rm_rtao_rays) and rm_pure.c (rm_hdr_mode; rm_hud_mode
 * against PerfDisplay_Index's Metal HUD, TASK334).
 * The review of TASK260 adds the denoiser's overlays and the effects' wanted
 * test: VidRules_DenoiserAccumOverridden against rm_dn_temporal over
 * rm_dn_run, VidRules_MetalFXDecidedDn's denoised scaler against
 * rm_dn_metalfx, each on a GPU with and without the denoised scaler, and
 * VidRules_RTEffectWanted, VidRules_RTEffective and VidRules_RTWanted against rm_rt_wanted (rm_rt.c)
 * on a device with and without ray tracing.
 * TASK266 adds the development views and the B side of r_rt_ab:
 * VidRules_ViewAsked against each effect's _ShowAsked (rm_rtshadow.c,
 * rm_rtsun.c, rm_rtao.c, rm_rtwater.c and rm_rtdir.c for the views'
 * readers, rm_rt.c's rm_rt_wanted and rm_rtsun_wanted for their effects),
 * VidRules_EffectsWanted and VidRules_RTWantedAB against rm_rtfx_wanted's
 * switches read through RM_Effect's path (effect_value).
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
#include "header/rm_rtdir.h"
#include "header/rm_rtshadow.h"
#include "header/rm_rtsun.h"
#include "header/rm_rtwater.h"
#include "header/rmb.h"
#include "header/vidrules.h"
#include "header/perfdisplay.h"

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

/* TASK266: effect_ao for any switch name, RM_Effect's path: the B side of r_rt_ab over the user's value, the row over both */
static float
effect_value(int mode, const char *ab, const char *name, float user)
{
	char b[RM_AB_MAXVALUE];
	float v;

	if (ab && ab[0] && rm_ab_lookup(ab, name, b, sizeof(b)))
	{
		user = (float)strtod(b, NULL);
	}
	return rm_pres_row(mode, name, &v) ? v : user;
}

/* the mode the renderer runs for presentation mode (rm_pres_decide): Stock in place of a mode that needs ray tracing */
static int
mode_in_force(int mode, int rt)
{
	return (rm_pres_needs_rt(mode) && !rt) ? RM_PRES_STOCK : mode;
}

/*
 * TASK266: the switches of the renderer's effect table (rm_rtfx.c) that have a development view, in the menu's
 * VIDRT_VIEW_ order, and each one's <effect>_ShowAsked: <effect>_Wanted (rm_rt_wanted of RM_Effect(switch); the sun's
 * also rm_rtsun_wanted with the map's sky test, taken as passed: the menu's input is r_rt_sun_sky (FIX416), swept here; the direct light's only
 * under Ray traced in force) and the view's reader of its _show cvar. tests/check-ref-metal.sh (segment 10.26, viewpin)
 * holds the scenes' lines this copies.
 */
static const char *const view_switch[VIDRT_NUM_VIEWS] = { "r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_direct" };

static int
renderer_view_asked(int view, int mode, int rt, const char *ab, float sw, float show, int sky)
{
	const int m = mode_in_force(mode, rt);
	const float e = effect_value(m, ab, view_switch[view], sw);

	switch (view)
	{
		case VIDRT_VIEW_SHADOWS:
			return rm_rt_wanted(e, rt) && rm_rts_show(show);
		case VIDRT_VIEW_SUN:
			return rm_rt_wanted(e, rt) && rm_rtsun_wanted(e, rt, sky) && rm_rtsun_show(show);
		case VIDRT_VIEW_AO:
			return rm_rt_wanted(e, rt) && rm_rtao_show(show);
		case VIDRT_VIEW_WATER:
			return rm_rt_wanted(e, rt) && rm_rtw_show(show);
		case VIDRT_VIEW_DIRECT:
			return (m == RM_PRES_RTPRIMARY) && rm_rt_wanted(e, rt) && rm_rtdir_show(show);
		default:
			return 0;
	}
}

/* TASK266: rm_rtfx_wanted over the four effect switches sw (the direct light's: see VidRules_EffectsWanted) */
static int
renderer_wanted(int mode, int rt, const char *ab, const float *sw, int sky)
{
	const int m = mode_in_force(mode, rt);
	int on = 0;

	for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
	{
		const float e = effect_value(m, ab, view_switch[k], sw[k]);

		on = on || (rm_rt_wanted(e, rt) && ((k != VIDRT_VIEW_SUN) || rm_rtsun_wanted(e, rt, sky)));
	}
	return on;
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

	{
		/*
		 * TASK266: the development views (VidRules_ViewAsked against the renderer's <effect>_ShowAsked, which
		 * rm_rtfx_show_asked ORs), each view's reader, and the effects wanted (VidRules_EffectsWanted and
		 * VidRules_RTWantedAB against rm_rtfx_wanted), every switch value, _show value, presentation and B side, on a
		 * device with and without ray tracing. tests/check-ref-metal.sh's mutants mviewwant (the menu counts a view
		 * by its cvar alone, the menu before TASK266), mviewdirect (the direct light's view under every mode) and
		 * mviewab (the switches without the B side) fail here.
		 */
		const float sws[] = { 0.0f, 1.0f, -1.0f, 1e30f, INFINITY, NAN };
		const float shows[] = { 0.0f, 1.0f, 2.0f, 0.5f, 9.0f, -1.0f, 1e30f, INFINITY, -INFINITY, NAN };

		for (int view = 0; view < VIDRT_NUM_VIEWS; view++)
		{
			const char *name = view_switch[view];
			char ab_sides[5][64];

			CHECK(VidRules_ViewSwitch(view) && !strcmp(VidRules_ViewSwitch(view), name), "view %d: the menu's switch "
				"%s, the renderer's %s", view, VidRules_ViewSwitch(view) ? VidRules_ViewSwitch(view) : "(none)", name);
			CHECK(VidRules_ViewCvar(view) && !strncmp(VidRules_ViewCvar(view), name, strlen(name)) &&
				!strcmp(VidRules_ViewCvar(view) + strlen(name), "_show"), "view %d: cvar %s", view,
				VidRules_ViewCvar(view) ? VidRules_ViewCvar(view) : "(none)");
			if (view < VIDTUNE_ACCUM_ROWS)
			{
				CHECK(!strcmp(VidRules_RTControl(view)->cvar, name), "switch row %d is %s, not %s", view,
					VidRules_RTControl(view)->cvar, name);
			}
			snprintf(ab_sides[0], sizeof(ab_sides[0]), "%s", "");
			snprintf(ab_sides[1], sizeof(ab_sides[1]), "x|%s=0;", name);
			snprintf(ab_sides[2], sizeof(ab_sides[2]), "x|%s=1;", name);
			snprintf(ab_sides[3], sizeof(ab_sides[3]), "x|%s=nan;", name);
			snprintf(ab_sides[4], sizeof(ab_sides[4]), "x|%s_scale=1;", name);

			for (size_t s = 0; s < sizeof(sws) / sizeof(sws[0]); s++)
			{
				for (size_t h = 0; h < sizeof(shows) / sizeof(shows[0]); h++)
				{
					for (int mode = 0; mode < RM_PRES_COUNT; mode++)
					{
						for (int rt = 0; rt <= 1; rt++)
						{
							for (int a = 0; a < 5; a++)
							{
								const char *ab = ab_sides[a];
								const float sw = sws[s], show = shows[h];

								for (int sky = 0; sky <= 1; sky++)
								{
									CHECK(renderer_view_asked(view, mode, rt, ab, sw, show, sky) == VidRules_ViewAsked(view, "metal", rt, (float)mode, ab, sw, show, sky),
										"view %s, %s %g, show %g, presentation %d, ray tracing %d, r_rt_ab \"%s\", sky %d: renderer %d, "
										"menu %d", VidRules_ViewCvar(view), name, sw, show, mode, rt, ab, sky,
										renderer_view_asked(view, mode, rt, ab, sw, show, sky),
										VidRules_ViewAsked(view, "metal", rt, (float)mode, ab, sw, show, sky));
								}
							}
						}
					}
				}
			}
		}

		/* the denoised scaler with a view asked or not, an effect wanted: RM_Effect's wanted && !show_asked */
		for (int asked = 0; asked <= 1; asked++)
		{
			CHECK((rm_dn_metalfx(rm_dn_run(2.0f, (unsigned)VIDMFX_ALL), 1 && !asked, 0.0f) == (float)RM_FX_DENOISED) ==
				(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, VIDMFX_ALL, 0.0f, asked, 2.0f, 1, NULL) == 3),
				"a view asked %d: the renderer's denoised scaler and the menu's differ", asked);
		}

		/* the views' readers, one by one: rm_rts_show and its siblings read the same values as one */
		for (size_t h = 0; h < sizeof(shows) / sizeof(shows[0]); h++)
		{
			const float s = shows[h];

			CHECK((rm_rts_show(s) != 0) == VidRules_ShowRead(s), "r_rt_shadows_show %g: renderer %d, menu %d", s,
				rm_rts_show(s), VidRules_ShowRead(s));
			CHECK((rm_rtsun_show(s) != 0) == VidRules_ShowRead(s), "r_rt_sun_show %g", s);
			CHECK((rm_rtao_show(s) != 0) == VidRules_ShowRead(s), "r_rt_ao_show %g", s);
			CHECK((rm_rtw_show(s) != 0) == VidRules_ShowRead(s), "r_rt_water_show %g", s);
			CHECK((rm_rtdir_show(s) != 0) == VidRules_ShowRead(s), "r_rt_direct_show %g", s);
		}

		/* the effects wanted: one switch at a time over the others at 0, and all four at one value */
		for (size_t s = 0; s < sizeof(sws) / sizeof(sws[0]); s++)
		{
			for (int k = -1; k < VIDTUNE_ACCUM_ROWS; k++)
			{
				float sw[VIDTUNE_ACCUM_ROWS] = { 0.0f, 0.0f, 0.0f, 0.0f };
				const char *abs_[] = { "", "x|r_rt_shadows=0;", "x|r_rt_ao=1;", "x|r_rt_sun=inf;r_rt_water=2;",
					"x|r_rt_shadows=0;r_rt_sun=0;r_rt_ao=0;r_rt_water=0;" };

				for (int j = 0; j < VIDTUNE_ACCUM_ROWS; j++)
				{
					sw[j] = ((k < 0) || (j == k)) ? sws[s] : 0.0f;
				}
				for (int mode = 0; mode < RM_PRES_COUNT; mode++)
				{
					for (int rt = 0; rt <= 1; rt++)
					{
						for (size_t a = 0; a < sizeof(abs_) / sizeof(abs_[0]); a++)
						{
							const int m = mode_in_force(mode, rt);

							for (int sky = 0; sky <= 1; sky++)
							{
								CHECK(renderer_wanted(mode, rt, abs_[a], sw, sky) == VidRules_EffectsWanted("metal", rt, (float)mode, abs_[a], sw, NULL, sky),
									"switches %g %g %g %g, presentation %d, ray tracing %d, r_rt_ab \"%s\", sky %d: renderer %d, "
									"menu %d", sw[0], sw[1], sw[2], sw[3], mode, rt, abs_[a], sky, renderer_wanted(mode, rt,
									abs_[a], sw, sky), VidRules_EffectsWanted("metal", rt, (float)mode, abs_[a], sw, NULL, sky));
							}
							for (int j = 0; j < VIDTUNE_ACCUM_ROWS; j++)
							{
								CHECK(rm_rt_wanted(effect_value(m, abs_[a], view_switch[j], sw[j]), rt) == VidRules_RTWantedAB(j, "metal", rt, (float)mode, abs_[a], sw[j]),
									"%s %g, presentation %d, ray tracing %d, r_rt_ab \"%s\": renderer %d, menu %d",
									view_switch[j], sw[j], mode, rt, abs_[a],
									rm_rt_wanted(effect_value(m, abs_[a], view_switch[j], sw[j]), rt),
									VidRules_RTWantedAB(j, "metal", rt, (float)mode, abs_[a], sw[j]));
							}
						}
					}
				}
			}
		}

		/* the card's cases: the AO's view with AO off, the direct light's view under Ray traced, the B side */
		CHECK(!VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "", 0.0f, 1.0f, 1),
			"r_rt_ao 0, r_rt_ao_show 1, Stock: the menu counts the view the renderer does not");
		CHECK(VidRules_ViewAsked(VIDRT_VIEW_DIRECT, "metal", 1, (float)RM_PRES_RTPRIMARY, "", 0.0f, 1.0f, 1),
			"r_rt_direct_show 1 under Ray traced: the menu does not count the view the renderer does");
		CHECK(!VidRules_ViewAsked(VIDRT_VIEW_DIRECT, "metal", 1, (float)RM_PRES_STOCK, "", 1.0f, 1.0f, 1),
			"r_rt_direct_show 1 under Stock: the menu counts a view the renderer never draws there");
		CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=0;", (const float[]){ 1.0f, 0.0f, 0.0f, 0.0f },
			NULL, 1), "A/B 0 over the user's shadows 1: the menu wants an effect the renderer does not");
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
		CHECK(rm_hud_mode(v) == (PerfDisplay_Index(0.0f, v) == VIDPERF_HUD), "metal_hud %g: renderer %d", v, rm_hud_mode(v));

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
