/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * What the video menu shows for each renderer (TASK112,
 * src/client/menu/vidrules.c): which items are greyed and why, the cvar
 * each sets, the MetalFX mode mask and the internal scale steps.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/header/common.h"
#include "test.h"
#include "../../src/client/menu/header/vidrules.h"

#define NREFS 7
static const char *refs[NREFS] = { "metal", "gl1", "gl3", "gl4", "vk", "soft", "mylib" };

static int
on(viditem_t item, const char *ref, int mask, int scaler)
{
	return VidRules_Item(item, ref, mask, scaler).enabled;
}

static const char *
why(viditem_t item, const char *ref, int mask, int scaler)
{
	return VidRules_Item(item, ref, mask, scaler).text;
}

/* the tuning row of cvar, -1 when there is none: a check names its row, never an index a new row shifts */
static int
tune_row(const char *cvar)
{
	for (int i = 0; i < VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = VidRules_TuneControl(i);

		if (c && !strcmp(c->cvar, cvar))
		{
			return i;
		}
	}
	return -1;
}

TEST(vidrules_renderer_names)
{
	T_EQ_INT(VidRules_Renderer("metal"), VIDREF_METAL);
	T_EQ_INT(VidRules_Renderer("gl1"), VIDREF_GL1);
	T_EQ_INT(VidRules_Renderer("gl3"), VIDREF_GL3);
	T_EQ_INT(VidRules_Renderer("gl4"), VIDREF_GL4);
	T_EQ_INT(VidRules_Renderer("vk"), VIDREF_VK);
	T_EQ_INT(VidRules_Renderer("soft"), VIDREF_SOFT);
	T_EQ_INT(VidRules_Renderer("SOFT"), VIDREF_SOFT);
	T_EQ_INT(VidRules_Renderer("softx"), VIDREF_UNKNOWN);
	T_EQ_INT(VidRules_Renderer("mylib"), VIDREF_UNKNOWN);
	T_EQ_INT(VidRules_Renderer(""), VIDREF_UNKNOWN);
	T_EQ_INT(VidRules_Renderer(NULL), VIDREF_UNKNOWN);
}

/* every greyed item has a one-line reason that fits the status bar */
TEST(vidrules_every_greyed_item_has_a_reason)
{
	static const int masks[] = { 0, 1, 3, 7, 15, 31 };

	for (int r = 0; r < NREFS; r++)
	{
		for (int m = 0; m < 6; m++)
		{
			for (int s = 0; s < 4; s++)
			{
				for (int i = 0; i < VIDITEM_COUNT; i++)
				{
					vidrule_t v = VidRules_Item((viditem_t)i, refs[r], masks[m], s);

					if (!v.enabled)
					{
						T_REQUIRE(v.text != NULL);
						T_CHECK(strlen(v.text) > 0);
						T_CHECK(strlen(v.text) <= 40);
						T_CHECK(strchr(v.text, '\n') == NULL);
					}
				}
			}
		}
	}
}

TEST(vidrules_non_metal_renderers_grey_the_metal_items)
{
	for (int r = 1; r < NREFS; r++)
	{
		for (int m = 1; m <= 31; m += 2)
		{
			T_EQ_INT(on(VIDITEM_MFX_SCALER, refs[r], m, 1), 0);
			T_EQ_INT(on(VIDITEM_MFX_SCALE, refs[r], m, 1), 0);
			T_EQ_INT(on(VIDITEM_MFX_INTERP, refs[r], m, 1), 0);
			T_EQ_INT(on(VIDITEM_DENOISER, refs[r], m, 1), 0);
			T_EQ_STR(why(VIDITEM_MFX_SCALER, refs[r], m, 1), "Metal renderer only");
			T_EQ_STR(why(VIDITEM_MFX_SCALE, refs[r], m, 1), "Metal renderer only");
			T_EQ_STR(why(VIDITEM_MFX_INTERP, refs[r], m, 1), "Metal renderer only");
			T_EQ_STR(why(VIDITEM_DENOISER, refs[r], m, 1), "Metal renderer only");
		}
	}
}

TEST(vidrules_metal_scaler_follows_the_mask)
{
	/* 1: off only; 3: spatial; 7: and temporal; 15: and denoised; 31: and the interpolator */
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 1, 0), 0);
	T_EQ_STR(why(VIDITEM_MFX_SCALER, "metal", 1, 0), "not supported on this GPU");
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 0, 0), 0);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 3, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 7, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 15, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 31, 0), 1);
	/* each scaler bit alone is a scaler; the interpolator is not */
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 2, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 4, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 8, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 16, 0), 0);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 17, 0), 0);
	/* bits above the mask are not modes */
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 32, 0), 0);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 34, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", -1, 0), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", -2147483647 - 1, 0), 0);
}

TEST(vidrules_scaler_modes_available)
{
	static const int masks[] = { 1, 3, 7, 15, 31 };
	static const int expect[5][4] = {
		{ 1, 0, 0, 0 },
		{ 1, 1, 0, 0 },
		{ 1, 1, 1, 0 },
		{ 1, 1, 1, 1 },
		{ 1, 1, 1, 1 }
	};

	for (int m = 0; m < 5; m++)
	{
		for (int mode = 0; mode < 4; mode++)
		{
			T_EQ_INT(VidRules_ScalerModeAvailable(masks[m], mode), expect[m][mode]);
		}
	}

	/* a gap in the mask is a gap in the modes; off is always there; others never */
	T_EQ_INT(VidRules_ScalerModeAvailable(0, 0), 1);
	T_EQ_INT(VidRules_ScalerModeAvailable(8, 1), 0);
	T_EQ_INT(VidRules_ScalerModeAvailable(8, 2), 0);
	T_EQ_INT(VidRules_ScalerModeAvailable(8, 3), 1);
	T_EQ_INT(VidRules_ScalerModeAvailable(6, 1), 1);
	T_EQ_INT(VidRules_ScalerModeAvailable(6, 2), 1);
	T_EQ_INT(VidRules_ScalerModeAvailable(6, 3), 0);
	T_EQ_INT(VidRules_ScalerModeAvailable(31, 4), 0);
	T_EQ_INT(VidRules_ScalerModeAvailable(31, -1), 0);
}

TEST(vidrules_metal_scale_needs_a_scaler)
{
	T_EQ_INT(on(VIDITEM_MFX_SCALE, "metal", 7, 0), 0);
	T_EQ_STR(why(VIDITEM_MFX_SCALE, "metal", 7, 0), "needs a scaler");
	T_EQ_INT(on(VIDITEM_MFX_SCALE, "metal", 7, 1), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALE, "metal", 7, 3), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALE, "metal", 1, 1), 0);
	T_EQ_STR(why(VIDITEM_MFX_SCALE, "metal", 1, 1), "not supported on this GPU");
	T_EQ_STR(why(VIDITEM_MFX_SCALE, "metal", 1, 0), "not supported on this GPU");
}

TEST(vidrules_metal_frame_generation_is_greyed_whatever_bit_16_says)
{
	/* the renderer does not build it yet: bit 16 does not enable it */
	for (int m = 0; m <= 31; m++)
	{
		for (int sc = 0; sc <= 3; sc++)
		{
			T_EQ_INT(on(VIDITEM_MFX_INTERP, "metal", m, sc), 0);
			T_CHECK(strstr(why(VIDITEM_MFX_INTERP, "metal", m, sc), "not built yet") != NULL);
			T_CHECK(strstr(why(VIDITEM_MFX_INTERP, "metal", m, sc), "input delay") != NULL);
		}
	}
}

/*
 * TASK260: what the denoiser overlays on the scaler and the accumulation
 * (RM_Effect reads r_metalfx as 3 at r_rt_denoiser 2 while an effect is
 * wanted, r_rt_temporal as 0 at 0 and 2): the rows are greyed with a
 * reason, never hidden.
 */
TEST(vidrules_denoiser_overrides_the_scaler_and_the_accumulation)
{
	const char *w = NULL;

	/* the scaler: 3 at denoiser 2 with an effect wanted, on a GPU with the denoised scaler */
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 15, 0.0f, 0, 2.0f, 1, &w), 3);
	T_REQUIRE(w != NULL);
	T_CHECK(strstr(w, "denoiser") != NULL);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 15, 0.0f, 0, 2.0f, 1, NULL), 3);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 3.0f, 15, 0.5f, 0, 7.0f, 1, NULL), 3);   /* over RT-primary's temporal */
	/* the other values of the denoiser, no effect wanted, no denoised scaler, a debug view: the user's (-1) */
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 15, 0.0f, 0, 1.0f, 1, &w), -1);
	T_CHECK(w == NULL);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 15, 0.0f, 0, 0.0f, 1, NULL), -1);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 15, 0.0f, 0, INFINITY, 1, NULL), -1);   /* off, as the renderer */
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 15, 0.0f, 0, 2.0f, 0, NULL), -1);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 7, 0.0f, 0, 2.0f, 1, NULL), -1);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 1.0f, 15, 0.0f, 1, 2.0f, 1, NULL), -1);   /* a view asked (TASK266) */
	/* Retro keeps its own rule, a gl1 menu has no denoiser */
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 2.0f, 15, 0.0f, 0, 2.0f, 1, &w), 0);
	T_CHECK(strstr(w, "presentation") != NULL);
	T_EQ_INT(VidRules_MetalFXDecidedDn("gl1", 1, 1.0f, 15, 0.0f, 0, 2.0f, 1, NULL), -1);

	/* the accumulation: only the bilateral denoiser runs it, and 2 runs as bilateral without the denoised scaler */
	T_CHECK(!VidRules_DenoiserAccumOverridden("metal", 15, 1.0f, &w) && w == NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 15, 0.0f, &w) && w && strstr(w, "off") != NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 7, 0.0f, &w) && w && strstr(w, "off") != NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 15, 2.0f, &w) && w && strstr(w, "MetalFX") != NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 15, INFINITY, NULL));
	T_CHECK(!VidRules_DenoiserAccumOverridden("gl1", 15, 2.0f, &w) && w == NULL);
	/* TASK260 review B1: denoiser 2 on a GPU without the denoised scaler runs the bilateral pass and the accumulation */
	w = "";
	T_CHECK(!VidRules_DenoiserAccumOverridden("metal", 7, 2.0f, &w) && w == NULL);
	T_CHECK(!VidRules_DenoiserAccumOverridden("metal", 0, 7.0f, NULL));
}

/*
 * TASK260 review I1: an effect is wanted as rm_rt_wanted has it, only on a
 * device with ray tracing and only for a finite value other than 0, so a
 * switch at inf or nan wants nothing and leaves the scaler the player's.
 */
TEST(vidrules_an_effect_is_wanted_as_the_renderer_has_it)
{
	T_CHECK(VidRules_RTEffectWanted(1.0f, 1));
	T_CHECK(VidRules_RTEffectWanted(-1.0f, 1));
	T_CHECK(!VidRules_RTEffectWanted(0.0f, 1));
	T_CHECK(!VidRules_RTEffectWanted(INFINITY, 1));
	T_CHECK(!VidRules_RTEffectWanted(-INFINITY, 1));
	T_CHECK(!VidRules_RTEffectWanted(NAN, 1));
	T_CHECK(!VidRules_RTEffectWanted(1.0f, 0));

	/* each of the four switches, under Stock (the user's value) and Ray traced (the mode's water) */
	for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
	{
		T_CHECK(VidRules_RTWanted(k, "metal", 1, 0.0f, 1.0f));
		T_CHECK(!VidRules_RTWanted(k, "metal", 1, 0.0f, INFINITY));
		T_CHECK(!VidRules_RTWanted(k, "metal", 1, 0.0f, NAN));
		T_CHECK(!VidRules_RTWanted(k, "metal", 0, 0.0f, 1.0f));

		/* FIX247: the switch the menu shows reads a value that is not finite as off, as rm_rt_wanted */
		T_CHECK(!VidRules_RTEffective(k, "metal", 1, 0.0f, INFINITY));
		T_CHECK(!VidRules_RTEffective(k, "metal", 1, 0.0f, -INFINITY));
		T_CHECK(!VidRules_RTEffective(k, "metal", 1, 0.0f, NAN));
		T_CHECK(VidRules_RTEffective(k, "metal", 1, 0.0f, 1.0f) && VidRules_RTEffective(k, "gl1", 1, 0.0f, -1.0f));
	}
	/* the gun shadow (row 4) is not read through rm_rt_wanted: rm_rtscene.c tests RM_Effect(r_rt_gunshadow) != 0 raw,
	   so a value that is not finite is on there, and the menu shows it as the renderer runs it (FIX247 round 2) */
	T_CHECK(VidRules_RTEffective(4, "metal", 1, 0.0f, NAN));
	T_CHECK(VidRules_RTEffective(4, "metal", 1, 0.0f, INFINITY));
	T_CHECK(VidRules_RTEffective(4, "metal", 1, 0.0f, -INFINITY));
	T_CHECK(VidRules_RTEffective(4, "metal", 1, 0.0f, 1.0f) && !VidRules_RTEffective(4, "metal", 1, 0.0f, 0.0f));
	T_CHECK(VidRules_RTWanted(3, "metal", 1, 3.0f, 0.0f));
	T_CHECK(!VidRules_RTWanted(0, "metal", 1, 3.0f, 1.0f));
}

/* TASK266: whether any development view is asked, the five views' switches sw and _show values show */
static int
views_asked(int available, float pres, const char *ab, const float *sw, const float *show)
{
	int asked = 0;

	for (int v = 0; v < VIDRT_NUM_VIEWS; v++)
	{
		asked = asked || VidRules_ViewAsked(v, "metal", available, pres, ab, sw[v], show[v]);
	}
	return asked;
}

/*
 * TASK266: a debug view counts as asked (the scaler is not the denoised one, Ray traced's reads off) only while its
 * effect is wanted, as the renderer's <effect>_ShowAsked has it, the direct light's view under Ray traced included.
 */
TEST(vidrules_a_debug_view_counts_only_while_its_effect_is_wanted)
{
	/* the card's case: r_rt_shadows 1, r_rt_ao 0, r_rt_ao_show 1, r_rt_denoiser 2, Stock, the denoised scaler */
	const float sw[VIDRT_NUM_VIEWS] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	const float ao_show[VIDRT_NUM_VIEWS] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
	const float direct_show[VIDRT_NUM_VIEWS] = { 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
	const char *w = NULL;

	T_EQ_STR(VidRules_ViewCvar(VIDRT_VIEW_AO), "r_rt_ao_show");
	T_EQ_STR(VidRules_ViewSwitch(VIDRT_VIEW_AO), "r_rt_ao");
	T_EQ_STR(VidRules_ViewCvar(VIDRT_VIEW_DIRECT), "r_rt_direct_show");
	T_EQ_STR(VidRules_ViewSwitch(VIDRT_VIEW_DIRECT), "r_rt_direct");
	T_CHECK(VidRules_ViewCvar(VIDRT_NUM_VIEWS) == NULL && VidRules_ViewSwitch(-1) == NULL);

	T_CHECK(!views_asked(1, 0.0f, "", sw, ao_show));
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, 15, 0.0f, views_asked(1, 0.0f, "", sw, ao_show), 2.0f,
		VidRules_EffectsWanted("metal", 1, 0.0f, "", sw, NULL), &w), 3);
	T_REQUIRE(w != NULL);
	T_CHECK(strstr(w, "denoiser") != NULL);
	/* with AO on, its view is asked and the scaler is the player's */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "", 1.0f, 1.0f));
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, 15, 0.0f, 1, 2.0f, 1, NULL), -1);

	/* the view's own value as rm_*_show reads it: a finite value above 0 truncated to a view number, so from 1 up */
	T_CHECK(VidRules_ShowRead(1.0f) && VidRules_ShowRead(1.5f) && VidRules_ShowRead(7.0f) && VidRules_ShowRead(1e30f));
	T_CHECK(!VidRules_ShowRead(0.0f) && !VidRules_ShowRead(0.5f) && !VidRules_ShowRead(-1.0f) && !VidRules_ShowRead(NAN));
	T_CHECK(!VidRules_ShowRead(INFINITY) && !VidRules_ShowRead(-INFINITY));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "", 1.0f, -1.0f));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "", 1.0f, NAN));
	/* the effect's switch read as rm_rt_wanted: not finite is off, and nothing without ray tracing */
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "metal", 1, 0.0f, "", INFINITY, 1.0f));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "metal", 0, 0.0f, "", 1.0f, 1.0f));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "gl1", 1, 0.0f, "", 1.0f, 1.0f));
	/* the presentation's row: Enhanced reads the sun on, Ray traced its shadows off */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_SUN, "metal", 1, 1.0f, "", 0.0f, 1.0f));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "metal", 1, 3.0f, "", 1.0f, 1.0f));
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_WATER, "metal", 1, 3.0f, "", 0.0f, 1.0f));

	/* the direct light's view: only under Ray traced in force (which reads r_rt_direct 1) */
	T_CHECK(views_asked(1, 3.0f, "", sw, direct_show));
	T_CHECK(!views_asked(1, 0.0f, "", sw, direct_show));
	T_CHECK(!views_asked(1, 1.0f, "", sw, direct_show));
	T_CHECK(!views_asked(0, 3.0f, "", sw, direct_show));
	/* under Ray traced with it asked: no denoised scaler, and the mode's temporal scaler off */
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 3.0f, 15, 0.0f, 1, 2.0f, 1, &w), 0);
	T_CHECK(w && strstr(w, "unscaled") != NULL);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 3.0f, 15, 0.0f, 1, 1.0f, 1, NULL), 0);
	/* without it, the denoised scaler at 2 and the mode's temporal one at 1 */
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 3.0f, 15, 0.0f, 0, 2.0f, 1, NULL), 3);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 3.0f, 15, 0.0f, 0, 1.0f, 1, NULL), 2);
}

/*
 * TASK266: the effect switches through the B side of r_rt_ab, as RM_Effect reads them: the scaler's denoised value
 * and the accumulation's row follow the side the renderer runs, both sides of each A/B pair.
 */
TEST(vidrules_the_ab_side_decides_the_effects_as_the_renderer_reads_them)
{
	const float shadows[VIDTUNE_ACCUM_ROWS] = { 1.0f, 0.0f, 0.0f, 0.0f };
	const float none[VIDTUNE_ACCUM_ROWS] = { 0.0f, 0.0f, 0.0f, 0.0f };
	const float odd[VIDTUNE_ACCUM_ROWS] = { INFINITY, NAN, -INFINITY, 0.0f };
	int over = -1;

	/* A: the user's shadows on; B reads them off */
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "", shadows, &over) && !over);
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=0;", shadows, &over) && !over);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, 15, 0.0f, 0, 2.0f,
		VidRules_EffectsWanted("metal", 1, 0.0f, "", shadows, NULL), NULL), 3);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, 15, 0.0f, 0, 2.0f,
		VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=0;", shadows, NULL), NULL), -1);
	/* A: nothing on; B reads AO on */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "", none, NULL));
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_ao=1;", none, NULL));
	T_CHECK(VidRules_RTWantedAB(2, "metal", 1, 0.0f, "x|r_rt_ao=1;", 0.0f));
	T_CHECK(!VidRules_RTWantedAB(2, "metal", 1, 0.0f, "", 0.0f));
	/* B's value not finite reads off, as the renderer's rm_rt_wanted */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=inf;", shadows, NULL));
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=nan;", shadows, NULL));
	/* a B side that names no switch, or another one, leaves the user's */
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_ao_range=64;", shadows, NULL));
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_sun=0;", shadows, NULL));
	/* the presentation reads after the B side: Retro reads AO off over B's 1, and greys the row as its own */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 2.0f, "x|r_rt_ao=1;", none, &over) && over);
	T_CHECK(VidRules_EffectsWanted("metal", 1, 1.0f, "x|r_rt_shadows=0;", none, &over) && !over);
	/* a debug view by the B side: AO's view asked only while B leaves AO on */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "x|r_rt_ao=1;", 0.0f, 1.0f));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "x|r_rt_ao=0;", 1.0f, 1.0f));

	/* the accumulation's "an effect is on": switches that are not finite are off, as the wanted test */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "", odd, &over) && !over);
}

/*
 * TASK266: without r_rt_ab and with no debug view, the answers are the ones before: the accumulation's row on as any
 * switch reads on (VidRules_RTEffective, the menu's rule before), greyed by the presentation where it reads one off and
 * none on, the scaler's wanted as VidRules_RTWanted's, and no view asked.
 */
TEST(vidrules_without_ab_and_views_the_effects_read_as_before)
{
	const float vals[] = { 0.0f, 1.0f, -1.0f, 0.5f, INFINITY, NAN };
	const float pres[] = { 0.0f, 1.0f, 2.0f, 3.0f, 2.9f, NAN };
	const float noshow[VIDRT_NUM_VIEWS] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

	for (size_t p = 0; p < sizeof(pres) / sizeof(pres[0]); p++)
	{
		for (size_t a = 0; a < sizeof(vals) / sizeof(vals[0]); a++)
		{
			for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
			{
				float sw[VIDRT_NUM_VIEWS] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
				int on_before = 0, over_before = 0, wanted_before = 0, over = -1;

				sw[k] = vals[a];
				for (int j = 0; j < VIDTUNE_ACCUM_ROWS; j++)
				{
					const int sj = VidRules_RTEffective(j, "metal", 1, pres[p], sw[j]);

					on_before = on_before || sj;
					over_before = over_before || (!sj && VidRules_RTOverridden(j, "metal", 1, pres[p]));
					wanted_before = wanted_before || VidRules_RTWanted(j, "metal", 1, pres[p], sw[j]);
				}
				over_before = over_before && !on_before;
				T_EQ_INT(VidRules_EffectsWanted("metal", 1, pres[p], "", sw, &over), on_before);
				T_EQ_INT(over, over_before);
				T_EQ_INT(VidRules_EffectsWanted("metal", 1, pres[p], NULL, sw, NULL), wanted_before);
				T_CHECK(!views_asked(1, pres[p], "", sw, noshow));
			}
		}
	}
}

TEST(vidrules_denoiser_follows_ray_tracing_and_the_denoised_scaler)
{
	static const int masks[] = { 1, 3, 7, 15, 31 };

	for (int m = 0; m < 5; m++)
	{
		const int denoised = (masks[m] & VIDMFX_DENOISED) != 0;

		/* the Metal renderer on a device with ray tracing (scaler is r_rt_available here) and the denoised scaler */
		T_EQ_INT(on(VIDITEM_DENOISER, "metal", masks[m], 1), denoised);
		T_EQ_STR(why(VIDITEM_DENOISER, "metal", masks[m], 1),
				denoised ? "applies on apply" : "needs the MetalFX denoised scaler");

		/* without ray tracing the reason is the true one, whatever the scaler */
		T_EQ_INT(on(VIDITEM_DENOISER, "metal", masks[m], 0), 0);
		T_EQ_STR(why(VIDITEM_DENOISER, "metal", masks[m], 0), "needs ray tracing");

		for (int r = 1; r < NREFS; r++)
		{
			T_EQ_INT(on(VIDITEM_DENOISER, refs[r], masks[m], 1), 0);
			T_EQ_STR(why(VIDITEM_DENOISER, refs[r], masks[m], 0), "Metal renderer only");
			T_EQ_STR(why(VIDITEM_DENOISER, refs[r], masks[m], 1), "Metal renderer only");
		}
	}
}

/* TASK121: the Metal layer's colour space: Metal only, then always available */
TEST(vidrules_colorspace_is_metal_only)
{
	static const int masks[] = { 0, 1, 3, 7, 15, 31 };

	for (int m = 0; m < 6; m++)
	{
		for (int s = 0; s < 4; s++)
		{
			for (int r = 1; r < NREFS; r++)
			{
				T_EQ_INT(on(VIDITEM_COLORSPACE, refs[r], masks[m], s), 0);
				T_EQ_STR(why(VIDITEM_COLORSPACE, refs[r], masks[m], s), "Metal renderer only");
				T_CHECK(VidRules_Cvar(VIDITEM_COLORSPACE, refs[r]) == NULL);
			}

			/* TASK196 (HD5): the argument is whether r_hdr 1 is in force, which sets the colour space */
			T_EQ_INT(on(VIDITEM_COLORSPACE, "metal", masks[m], s), s == 0);
			if (s)
			{
				T_EQ_STR(why(VIDITEM_COLORSPACE, "metal", masks[m], s), "set by HDR");
			}
		}
	}

	T_EQ_STR(VidRules_Cvar(VIDITEM_COLORSPACE, "metal"), "metal_colorspace");
	T_CHECK(VidRules_Cvar(VIDITEM_COLORSPACE, NULL) == NULL);
}

/*
 * TASK158: the water reflections' hit shading (r_rt_water_hits). Metal
 * only; greyed with its reason while r_rt_water is off (the scaler
 * argument carries whether it is on), whatever the MetalFX modes.
 */
TEST(vidrules_water_hits_needs_metal_and_the_water)
{
	static const int masks[] = { 0, 1, 3, 7, 15, 31 };

	for (int m = 0; m < 6; m++)
	{
		for (int r = 1; r < NREFS; r++)
		{
			T_EQ_INT(on(VIDITEM_RTW_HITS, refs[r], masks[m], 1), 0);
			T_EQ_STR(why(VIDITEM_RTW_HITS, refs[r], masks[m], 1), "Metal renderer only");
			T_CHECK(VidRules_Cvar(VIDITEM_RTW_HITS, refs[r]) == NULL);
		}

		T_EQ_INT(on(VIDITEM_RTW_HITS, "metal", masks[m], 0), 0);
		T_EQ_STR(why(VIDITEM_RTW_HITS, "metal", masks[m], 0), "needs r_rt_water 1");
		T_EQ_INT(on(VIDITEM_RTW_HITS, "metal", masks[m], 1), 1);
		T_EQ_STR(why(VIDITEM_RTW_HITS, "metal", masks[m], 1), "world space costs more GPU time");
	}

	T_EQ_STR(VidRules_Cvar(VIDITEM_RTW_HITS, "metal"), "r_rt_water_hits");
	T_CHECK(VidRules_Cvar(VIDITEM_RTW_HITS, NULL) == NULL);

	/* the cvars as the renderer reads them: r_rt_water on when finite and not 0, the hits 1 from 1 up */
	T_EQ_INT(VidRules_WaterOn(1.0f), 1);
	T_EQ_INT(VidRules_WaterOn(-1.0f), 1);
	T_EQ_INT(VidRules_WaterOn(0.0f), 0);
	T_EQ_INT(VidRules_WaterOn(0.0f / 0.0f), 0);
	T_EQ_INT(VidRules_WaterOn(1.0f / 0.0f), 0);
	T_EQ_INT(VidRules_WaterHitsIndex(0.0f), 0);
	T_EQ_INT(VidRules_WaterHitsIndex(0.9f), 0);
	T_EQ_INT(VidRules_WaterHitsIndex(1.0f), 1);
	T_EQ_INT(VidRules_WaterHitsIndex(7.0f), 1);
	T_EQ_INT(VidRules_WaterHitsIndex(-1.0f), 0);
	T_EQ_INT(VidRules_WaterHitsIndex(0.0f / 0.0f), 0);
	T_EQ_INT(VidRules_WaterHitsIndex(1.0f / 0.0f), 0);
}

TEST(vidrules_renderer_specific_settings)
{
	/* gl1 and metal share gl1's settings */
	for (int r = 0; r < 2; r++)
	{
		T_EQ_INT(on(VIDITEM_INTENSITY, refs[r], 1, 0), 1);
		T_EQ_INT(on(VIDITEM_OVERBRIGHT, refs[r], 1, 0), 1);
		T_EQ_INT(on(VIDITEM_MINLIGHT, refs[r], 1, 0), 1);
		T_EQ_INT(on(VIDITEM_COLORLIGHT, refs[r], 1, 0), 0);
		T_EQ_INT(on(VIDITEM_BLOOM, refs[r], 1, 0), 0);
		T_EQ_INT(on(VIDITEM_DYNLIGHT, refs[r], 1, 0), 0);
		T_EQ_INT(on(VIDITEM_FILTER, refs[r], 1, 0), 1);
	}

	T_EQ_INT(on(VIDITEM_INTENSITY, "gl3", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_MINLIGHT, "gl3", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_COLORLIGHT, "gl3", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_BLOOM, "gl3", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_FILTER, "gl3", 1, 0), 1);

	T_EQ_INT(on(VIDITEM_COLORLIGHT, "gl4", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_BLOOM, "gl4", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_MINLIGHT, "gl4", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_FILTER, "gl4", 1, 0), 0);

	T_EQ_INT(on(VIDITEM_DYNLIGHT, "vk", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_COLORLIGHT, "vk", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_INTENSITY, "vk", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_OVERBRIGHT, "vk", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_FILTER, "vk", 1, 0), 0);

	T_EQ_INT(on(VIDITEM_INTENSITY, "soft", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_OVERBRIGHT, "soft", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_FILTER, "soft", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_MSAA, "soft", 1, 0), 1);

	T_EQ_INT(on(VIDITEM_INTENSITY, "mylib", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_FILTER, "mylib", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_MSAA, "mylib", 1, 0), 1);

	T_EQ_INT(on(VIDITEM_MSAA, "gl1", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_MSAA, "metal", 31, 0), 0);
	T_EQ_STR(why(VIDITEM_MSAA, "metal", 31, 0), "no multisampling in the Metal renderer");
}

TEST(vidrules_unknown_item_is_greyed)
{
	T_EQ_INT(on(VIDITEM_COUNT, "metal", 31, 1), 0);
	T_EQ_INT(on((viditem_t)-1, "metal", 31, 1), 0);
	T_EQ_INT(on((viditem_t)100, "gl1", 31, 1), 0);
	T_CHECK(VidRules_Cvar(VIDITEM_COUNT, "metal") == NULL);
	T_CHECK(VidRules_Cvar((viditem_t)-1, "metal") == NULL);
}

TEST(vidrules_cvar_names)
{
	T_EQ_STR(VidRules_Cvar(VIDITEM_INTENSITY, "gl1"), "gl1_intensity");
	T_EQ_STR(VidRules_Cvar(VIDITEM_INTENSITY, "metal"), "gl1_intensity");
	T_EQ_STR(VidRules_Cvar(VIDITEM_INTENSITY, "gl3"), "gl3_intensity");
	T_EQ_STR(VidRules_Cvar(VIDITEM_INTENSITY, "gl4"), "gl4_intensity");
	T_EQ_STR(VidRules_Cvar(VIDITEM_INTENSITY, "vk"), "vk_intensity");
	T_CHECK(VidRules_Cvar(VIDITEM_INTENSITY, "soft") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_INTENSITY, "mylib") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_OVERBRIGHT, "gl1"), "gl1_overbrightbits");
	T_EQ_STR(VidRules_Cvar(VIDITEM_OVERBRIGHT, "metal"), "gl1_overbrightbits");
	T_EQ_STR(VidRules_Cvar(VIDITEM_OVERBRIGHT, "gl3"), "gl3_overbrightbits");
	T_EQ_STR(VidRules_Cvar(VIDITEM_OVERBRIGHT, "gl4"), "gl4_overbrightbits");
	T_EQ_STR(VidRules_Cvar(VIDITEM_OVERBRIGHT, "vk"), "vk_overbrightbits");
	T_CHECK(VidRules_Cvar(VIDITEM_OVERBRIGHT, "soft") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_MINLIGHT, "metal"), "gl1_minlight");
	T_EQ_STR(VidRules_Cvar(VIDITEM_MINLIGHT, "gl1"), "gl1_minlight");
	T_CHECK(VidRules_Cvar(VIDITEM_MINLIGHT, "gl3") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_COLORLIGHT, "gl3"), "gl3_colorlight");
	T_EQ_STR(VidRules_Cvar(VIDITEM_COLORLIGHT, "gl4"), "gl4_colorlight");
	T_CHECK(VidRules_Cvar(VIDITEM_COLORLIGHT, "gl1") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_BLOOM, "gl4"), "r_bloom");
	T_CHECK(VidRules_Cvar(VIDITEM_BLOOM, "gl3") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_DYNLIGHT, "vk"), "vk_dynamic");
	T_CHECK(VidRules_Cvar(VIDITEM_DYNLIGHT, "gl1") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_MSAA, "gl1"), "r_msaa_samples");
	T_EQ_STR(VidRules_Cvar(VIDITEM_MSAA, "soft"), "r_msaa_samples");
	T_CHECK(VidRules_Cvar(VIDITEM_MSAA, "metal") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_FILTER, "gl1"), "gl_texturemode");
	T_EQ_STR(VidRules_Cvar(VIDITEM_FILTER, "metal"), "gl_texturemode");
	T_EQ_STR(VidRules_Cvar(VIDITEM_FILTER, "gl3"), "gl_texturemode");
	T_EQ_STR(VidRules_Cvar(VIDITEM_FILTER, "soft"), "sw_texture_filtering");
	T_CHECK(VidRules_Cvar(VIDITEM_FILTER, "vk") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_MFX_SCALER, "metal"), "r_metalfx");
	T_EQ_STR(VidRules_Cvar(VIDITEM_MFX_SCALE, "metal"), "r_metalfx_scale");
	T_EQ_STR(VidRules_Cvar(VIDITEM_MFX_INTERP, "metal"), "r_metalfx_interp");
	T_EQ_STR(VidRules_Cvar(VIDITEM_DENOISER, "metal"), "r_rt_denoiser");
	T_CHECK(VidRules_Cvar(VIDITEM_MFX_SCALER, "gl1") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_MFX_SCALE, "soft") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_MFX_INTERP, "mylib") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_DENOISER, NULL) == NULL);
}

/* a renderer item with a cvar under a renderer is enabled there, one without is greyed */
TEST(vidrules_cvar_and_enabled_agree_for_renderer_items)
{
	for (int r = 0; r < NREFS; r++)
	{
		for (int i = VIDITEM_INTENSITY; i <= VIDITEM_DYNLIGHT; i++)
		{
			T_EQ_INT(on((viditem_t)i, refs[r], 31, 1),
				VidRules_Cvar((viditem_t)i, refs[r]) != NULL);
		}
		T_EQ_INT(on(VIDITEM_FILTER, refs[r], 31, 1),
			VidRules_Cvar(VIDITEM_FILTER, refs[r]) != NULL);
	}
}

TEST(vidrules_scale_steps)
{
	T_EQ_INT(VidRules_NumScales(), 6);
	T_EQ_FLT(VidRules_ScaleValue(0), 0.0f);
	T_EQ_FLT(VidRules_ScaleValue(1), 1.0f / 3.0f);
	T_EQ_FLT(VidRules_ScaleValue(2), 0.5f);
	T_EQ_FLT(VidRules_ScaleValue(3), 2.0f / 3.0f);
	T_EQ_FLT(VidRules_ScaleValue(4), 0.75f);
	T_EQ_FLT(VidRules_ScaleValue(5), 1.0f);
	T_EQ_FLT(VidRules_ScaleValue(6), 0.0f);
	T_EQ_FLT(VidRules_ScaleValue(-1), 0.0f);

	for (int i = 0; i < 6; i++)
	{
		T_EQ_INT(VidRules_ScaleIndex(VidRules_ScaleValue(i)), i);
	}
	T_EQ_INT(VidRules_ScaleIndex(0.5f), 2);
	T_EQ_INT(VidRules_ScaleIndex(0.504f), 2);
	T_EQ_INT(VidRules_ScaleIndex(0.51f), 6);
	T_EQ_INT(VidRules_ScaleIndex(0.4f), 6);
	T_EQ_INT(VidRules_ScaleIndex(0.33f), 1);
	T_EQ_INT(VidRules_ScaleIndex(2.0f), 6);
	T_EQ_INT(VidRules_ScaleIndex(-0.5f), 0);
	T_EQ_INT(VidRules_ScaleIndex(0.0f / 0.0f), 0);
}

/* a step over a mode the GPU lacks lands on the next one it has, else stays */
TEST(vidrules_scaler_step_skips_missing_modes)
{
	/* mask 3: off, spatial */
	T_EQ_INT(VidRules_ScalerStep(3, 0, 1), 1);
	T_EQ_INT(VidRules_ScalerStep(3, 1, 2), 1);
	T_EQ_INT(VidRules_ScalerStep(3, 1, 0), 0);
	/* mask 15: all */
	T_EQ_INT(VidRules_ScalerStep(15, 2, 3), 3);
	T_EQ_INT(VidRules_ScalerStep(15, 2, 1), 1);
	/* mask 9: off, denoised: spatial and temporal are skipped both ways */
	T_EQ_INT(VidRules_ScalerStep(9, 0, 1), 3);
	T_EQ_INT(VidRules_ScalerStep(9, 3, 2), 0);
	/* mask 1: only off */
	T_EQ_INT(VidRules_ScalerStep(1, 0, 1), 0);
	/* a previous value the GPU lacks (set by hand) still moves to a real one */
	T_EQ_INT(VidRules_ScalerStep(3, 2, 1), 1);
	T_EQ_INT(VidRules_ScalerStep(3, 2, 3), 2);
	/* no move at all from a mode the GPU lacks: down to the nearest it has */
	T_EQ_INT(VidRules_ScalerStep(3, 2, 2), 1);
	T_EQ_INT(VidRules_ScalerStep(1, 3, 3), 0);
	/* out of range */
	T_EQ_INT(VidRules_ScalerStep(15, 1, 4), 1);
	T_EQ_INT(VidRules_ScalerStep(15, 1, -1), 1);
	T_EQ_INT(VidRules_ScalerStep(15, 9, 2), 2);
	T_EQ_INT(VidRules_ScalerStep(15, -3, 9), 0);
	T_EQ_INT(VidRules_ScalerStep(3, 9, 2), 0);
	T_EQ_INT(VidRules_ScalerStep(1, 9, 1), 0);
	T_EQ_INT(VidRules_ScalerStep(1, -3, 1), 0);
	T_EQ_INT(VidRules_ScalerStep(3, 1, 7), 1);
	T_EQ_INT(VidRules_ScalerStep(3, 1, -7), 1);
}

TEST(vidrules_cvar_values_to_indexes)
{
	/* r_metalfx_modes: a mask, else no mode */
	T_EQ_INT(VidRules_ModeMask(0.0f), 0);
	T_EQ_INT(VidRules_ModeMask(1.0f), 1);
	T_EQ_INT(VidRules_ModeMask(3.0f), 3);
	T_EQ_INT(VidRules_ModeMask(31.0f), 31);
	T_EQ_INT(VidRules_ModeMask(3.9f), 3);
	T_EQ_INT(VidRules_ModeMask(32.0f), 0);
	T_EQ_INT(VidRules_ModeMask(-1.0f), 0);
	T_EQ_INT(VidRules_ModeMask(1e30f), 0);
	T_EQ_INT(VidRules_ModeMask(0.0f / 0.0f), 0);

	/* r_metalfx */
	T_EQ_INT(VidRules_ScalerIndex(0.0f), 0);
	T_EQ_INT(VidRules_ScalerIndex(0.9f), 0);
	T_EQ_INT(VidRules_ScalerIndex(1.0f), 1);
	T_EQ_INT(VidRules_ScalerIndex(1.9f), 1);
	T_EQ_INT(VidRules_ScalerIndex(2.0f), 2);
	T_EQ_INT(VidRules_ScalerIndex(2.9f), 2);
	T_EQ_INT(VidRules_ScalerIndex(3.0f), 3);
	T_EQ_INT(VidRules_ScalerIndex(7.0f), 3);
	T_EQ_INT(VidRules_ScalerIndex(1e30f), 3);
	T_EQ_INT(VidRules_ScalerIndex(-2.0f), 0);
	T_EQ_INT(VidRules_ScalerIndex(0.0f / 0.0f), 0);
	T_EQ_INT(VidRules_ScalerIndex(INFINITY), 0);
	T_EQ_INT(VidRules_ScalerIndex(-INFINITY), 0);

	/* r_rt_denoiser */
	T_EQ_INT(VidRules_DenoiserIndex(0.0f), 0);
	T_EQ_INT(VidRules_DenoiserIndex(0.9f), 0);
	T_EQ_INT(VidRules_DenoiserIndex(1.0f), 1);
	T_EQ_INT(VidRules_DenoiserIndex(1.9f), 1);
	T_EQ_INT(VidRules_DenoiserIndex(2.0f), 2);
	T_EQ_INT(VidRules_DenoiserIndex(9.0f), 2);
	T_EQ_INT(VidRules_DenoiserIndex(-1.0f), 0);
	T_EQ_INT(VidRules_DenoiserIndex(0.0f / 0.0f), 0);
	/* TASK260: a value that is not finite is off, as the renderer reads it (rm_dn_of) */
	T_EQ_INT(VidRules_DenoiserIndex(INFINITY), 0);
	T_EQ_INT(VidRules_DenoiserIndex(-INFINITY), 0);
}

/*
 * TASK157: the ray-traced AO's trace size and rays. Always shown; greyed
 * on every renderer but Metal, and on Metal while r_rt_ao is off (the
 * fourth argument is whether it is on for these two items).
 */
TEST(vidrules_ao_items_follow_the_renderer_and_r_rt_ao)
{
	static const viditem_t items[] = { VIDITEM_AO_SCALE, VIDITEM_AO_RAYS };

	for (int i = 0; i < 2; i++)
	{
		for (int r = 1; r < NREFS; r++)
		{
			T_EQ_INT(on(items[i], refs[r], 31, 1), 0);
			T_EQ_STR(why(items[i], refs[r], 31, 1), "Metal renderer only");
		}

		for (int m = 0; m <= 31; m++)
		{
			T_EQ_INT(on(items[i], "metal", m, 0), 0);
			T_EQ_STR(why(items[i], "metal", m, 0), "needs r_rt_ao 1");
			T_EQ_INT(on(items[i], "metal", m, 1), 1);
			T_EQ_STR(why(items[i], "metal", m, 1), "applies on apply");
		}
	}

	T_EQ_STR(VidRules_Cvar(VIDITEM_AO_SCALE, "metal"), "r_rt_ao_scale");
	T_EQ_STR(VidRules_Cvar(VIDITEM_AO_RAYS, "metal"), "r_rt_ao_rays");
	T_CHECK(VidRules_Cvar(VIDITEM_AO_SCALE, "gl1") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_AO_RAYS, "soft") == NULL);
}

/* the choices as the renderer reads the cvars (rm_rtao_div, rm_rtao_rays) */
TEST(vidrules_ao_settings)
{
	/* r_rt_ao_scale: full, 1/2, 1/3 */
	T_EQ_INT(VidRules_NumAOScales(), 3);
	T_EQ_INT(VidRules_AOScaleIndex(1.0f), 0);
	T_EQ_INT(VidRules_AOScaleIndex(0.8f), 0);
	T_EQ_INT(VidRules_AOScaleIndex(4.0f), 0);
	T_EQ_INT(VidRules_AOScaleIndex(0.5f), 1);
	T_EQ_INT(VidRules_AOScaleIndex(0.41f), 1);
	T_EQ_INT(VidRules_AOScaleIndex(0.39f), 2);
	T_EQ_INT(VidRules_AOScaleIndex(1.0f / 3.0f), 2);
	T_EQ_INT(VidRules_AOScaleIndex(0.01f), 2);
	T_EQ_INT(VidRules_AOScaleIndex(0.0f), 1);          /* the default, 1/2 */
	T_EQ_INT(VidRules_AOScaleIndex(-1.0f), 1);
	T_EQ_INT(VidRules_AOScaleIndex(0.0f / 0.0f), 1);
	T_CHECK(VidRules_AOScaleValue(0) == 1.0f);
	T_CHECK(VidRules_AOScaleValue(1) == 0.5f);
	T_CHECK(VidRules_AOScaleValue(2) > 0.333f && VidRules_AOScaleValue(2) < 0.334f);
	T_CHECK(VidRules_AOScaleValue(-1) == 0.5f);
	T_CHECK(VidRules_AOScaleValue(3) == 0.5f);

	for (int i = 0; i < VidRules_NumAOScales(); i++)
	{
		T_EQ_INT(VidRules_AOScaleIndex(VidRules_AOScaleValue(i)), i);
	}

	/* r_rt_ao_rays: 1 or 2 */
	T_EQ_INT(VidRules_AORaysIndex(1.0f), 0);
	T_EQ_INT(VidRules_AORaysIndex(2.0f), 1);
	T_EQ_INT(VidRules_AORaysIndex(1.4f), 0);
	T_EQ_INT(VidRules_AORaysIndex(1.6f), 1);
	T_EQ_INT(VidRules_AORaysIndex(0.0f), 0);
	T_EQ_INT(VidRules_AORaysIndex(9.0f), 1);
	T_EQ_INT(VidRules_AORaysIndex(0.0f / 0.0f), 1);    /* the default, 2 */

	/* the values the renderer reads as not finite or huge (rm_rtao_div and
	   rm_rtao_rays): not finite is the default, a huge finite one is read
	   as the value it is (a divisor 1, and 2 rays) */
	T_EQ_INT(VidRules_AOScaleIndex(-INFINITY), 1);
	T_EQ_INT(VidRules_AOScaleIndex(INFINITY), 1);
	T_EQ_INT(VidRules_AOScaleIndex(NAN), 1);
	T_EQ_INT(VidRules_AOScaleIndex(1e30f), 0);
	T_EQ_INT(VidRules_AOScaleIndex(3.0e38f), 0);
	T_EQ_INT(VidRules_AORaysIndex(-INFINITY), 1);
	T_EQ_INT(VidRules_AORaysIndex(INFINITY), 1);
	T_EQ_INT(VidRules_AORaysIndex(NAN), 1);
	T_EQ_INT(VidRules_AORaysIndex(1e30f), 1);

	/* the rounding of 1 / value: 1.5 goes up to divisor 2, 2.5 down to 2 */
	T_EQ_INT(VidRules_AOScaleIndex(1.0f / 1.5f), 1);
	T_EQ_INT(VidRules_AOScaleIndex(1.0f / 2.5f), 1);
}

/*
 * TASK147: the items of the video menu that a screen of its own does not
 * have. On iOS the window is the whole screen at its own size: the mode,
 * fullscreen, the display, vertical sync and the renderer are greyed with
 * their reasons, never hidden; on the desktop every one keeps its state.
 */
TEST(vidrules_screen_items_on_ios_are_greyed_with_a_reason)
{
	static const char *const reason[VIDSCR_COUNT] = {
		"the screen's own size",    /* mode */
		"always the whole screen",  /* fullscreen */
		"one screen",               /* display */
		"always on",                /* vsync */
		"metal is linked in"        /* renderer */
	};

	for (int i = 0; i < VIDSCR_COUNT; i++)
	{
		vidrule_t v = VidRules_Screen(VIDPLAT_IOS, (vidscr_t)i);

		T_EQ_INT(v.enabled, 0);
		T_REQUIRE(v.text != NULL);
		T_CHECK(strcmp(v.text, reason[i]) == 0);
		T_CHECK(strlen(v.text) <= 40);
	}
}

TEST(vidrules_screen_items_on_the_desktop_keep_their_state)
{
	for (int i = 0; i < VIDSCR_COUNT; i++)
	{
		vidrule_t v = VidRules_Screen(VIDPLAT_DESKTOP, (vidscr_t)i);

		T_EQ_INT(v.enabled, 1);
		T_CHECK(v.text == NULL);
	}
}

TEST(vidrules_screen_unknown_inputs_are_greyed)
{
	vidrule_t v = VidRules_Screen(VIDPLAT_IOS, VIDSCR_COUNT);

	T_EQ_INT(v.enabled, 0);
	T_REQUIRE(v.text != NULL);
	v = VidRules_Screen(VIDPLAT_DESKTOP, VIDSCR_COUNT);
	T_EQ_INT(v.enabled, 0);
	T_REQUIRE(v.text != NULL);
	v = VidRules_Screen(VIDPLAT_DESKTOP, (vidscr_t)-1);
	T_EQ_INT(v.enabled, 0);
	v = VidRules_Screen((vidplat_t)99, VIDSCR_MODE);
	T_EQ_INT(v.enabled, 0);
	T_REQUIRE(v.text != NULL);
}

/* The ray-tracing screen (TASK194): its rows, their greying and reasons. */
TEST(vidrules_rt_screen_rules)
{
	const int n = VidRules_RTNum();
	int switches = 0;

	T_EQ_INT(n, 12);
	T_CHECK(VidRules_RTControl(-1) == NULL);
	T_CHECK(VidRules_RTControl(n) == NULL);

	T_CHECK(VidRules_RTEntry("metal").enabled);
	T_CHECK(!VidRules_RTEntry("gl1").enabled);
	T_EQ_STR(VidRules_RTEntry("gl3").text, "needs the Metal renderer");
	T_CHECK(!VidRules_RTEntry(NULL).enabled);

	for (int i = -1; i < n; i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);

		/* every row greyed, with the reason, off metal and without ray tracing */
		T_EQ_STR(VidRules_RTItem(i, "soft", 1, 1).text, "needs the Metal renderer");
		T_CHECK(!VidRules_RTItem(i, "metal", 0, 1).enabled);
		T_EQ_STR(VidRules_RTItem(i, "metal", 0, 1).text, "ray tracing is not available on this device");
		T_CHECK(VidRules_RTItem(i, "metal", 1, 1).enabled);

		if (!c)
		{
			continue;
		}

		T_CHECK(c->cvar && !strncmp(c->cvar, "r_rt_", 5));
		T_CHECK(c->label && c->def);

		if (c->effect < 0)
		{
			switches++;
			T_EQ_STR(c->def, "0");
			T_CHECK(VidRules_RTItem(i, "metal", 1, 0).enabled);   /* a switch is never greyed for itself */
		}
		else
		{
			const vidrt_control_t *e = VidRules_RTControl(c->effect);
			char want[64];

			T_REQUIRE(e != NULL && e->effect == -1);
			T_CHECK(c->min < c->max && c->step > 0 && c->format);
			T_CHECK(atof(c->def) >= c->min && atof(c->def) <= c->max);
			T_CHECK(!VidRules_RTItem(i, "metal", 1, 0).enabled);
			snprintf(want, sizeof(want), "turn on %s first", e->label);
			T_EQ_STR(VidRules_RTItem(i, "metal", 1, 0).text, want);
		}
	}

	T_EQ_INT(switches, 5);
	T_CHECK(!VidRules_RTItem(n, "metal", 1, 1).enabled);
}

static void
free_cvars(cvar_t *var)
{
	while (var)
	{
		cvar_t *next = var->next;

		Z_Free(var->name);
		Z_Free(var->string);
		Z_Free(var->default_string);
		if (var->latched_string)
		{
			Z_Free(var->latched_string);
		}
		Z_Free(var);
		var = next;
	}
}

/*
 * Every control's cvar survives a restart (TASK194): registered and set as
 * the menu does, written as the engine writes config.cfg
 * (Cvar_WriteVariables), and read back on a fresh cvar table as the engine
 * reads it (the file's lines through the command buffer, then the menu's
 * and the renderer's Cvar_Get). A row without CVAR_ARCHIVE is not written
 * and reads back its default.
 */
TEST(vidrules_rt_controls_persist)
{
	cvar_t *const saved = cvar_vars;
	char path[MAX_OSPATH], want[32][64], *text = NULL;
	const int n = VidRules_RTNum();
	FILE *f;
	long len;

	T_REQUIRE(n <= 32);
	snprintf(path, sizeof(path), "%s/rt-config.cfg", t_tmpdir());
	remove(path);

	cvar_vars = NULL;   /* a fresh table: this start */

	for (int i = 0; i < n; i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);
		cvar_t *v = Cvar_Get(c->cvar, c->def, c->flags);

		T_CHECK(c->flags & CVAR_ARCHIVE);

		if (c->effect < 0)
		{
			Cvar_SetValue(c->cvar, 1);   /* the switch's callback */
		}
		else
		{
			float x = v->value + c->step;   /* one step right, as Slider_DoSlide */

			Cvar_SetValue(c->cvar, (x > c->max) ? c->max : x);
		}

		snprintf(want[i], sizeof(want[i]), "%s", v->string);
		T_CHECK(strcmp(want[i], c->def) != 0);
	}

	Cvar_WriteVariables(path);
	free_cvars(cvar_vars);
	cvar_vars = NULL;   /* a fresh table: the next start */

	f = fopen(path, "rb");
	T_CHECK(f != NULL);
	if (f)
	{
		fseek(f, 0, SEEK_END);
		len = ftell(f);
		fseek(f, 0, SEEK_SET);
		text = calloc(1, len + 2);
		if (text && (len >= 0) && (fread(text, 1, len, f) == (size_t)len))
		{
			Cbuf_AddText(text);
			Cbuf_Execute();
		}
		fclose(f);
		free(text);
	}

	for (int i = 0; i < n; i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);
		cvar_t *v = Cvar_Get(c->cvar, c->def, c->flags);

		T_CHECK(v != NULL);
		if (v)
		{
			T_EQ_STR(v->string, want[i]);
		}
	}

	free_cvars(cvar_vars);
	cvar_vars = saved;
}

/* TASK183: every mode is shown, each greyed with its reason where it does not apply */
TEST(vidrules_presentation_modes)
{
	const vidrt_control_t *p = VidRules_Presentation();
	static const char *const names[VIDPRES_COUNT] = { "Stock", "Enhanced", "Retro", "Ray traced" };

	T_REQUIRE(p != NULL);
	T_EQ_STR(p->cvar, "r_presentation");
	T_EQ_STR(p->def, "0");
	T_CHECK(p->flags & CVAR_ARCHIVE);
	for (int m = 0; m < VIDPRES_COUNT; m++)
	{
		T_REQUIRE(p->choices[m] != NULL);
		T_EQ_STR(p->choices[m], names[m]);
	}
	T_CHECK(p->choices[VIDPRES_COUNT] == NULL);

	for (int avail = 0; avail < 2; avail++)
	{
		/* stock always; the item itself on Metal */
		T_CHECK(VidRules_PresentationMode(VIDPRES_STOCK, "metal", avail).enabled);
		T_CHECK(VidRules_PresentationMode(-1, "metal", avail).enabled);
		/* the later slices' modes wait for the owner's review, whatever the device */
		T_CHECK(!VidRules_PresentationMode(VIDPRES_RETRO, "metal", avail).enabled);
		T_EQ_STR(VidRules_PresentationMode(VIDPRES_RETRO, "metal", avail).text, "awaiting review");
		T_CHECK(!VidRules_PresentationMode(VIDPRES_RTPRIMARY, "metal", avail).enabled);

		/* off Metal every mode but stock, and the item, are greyed with the one reason */
		for (int r = 1; r < NREFS; r++)
		{
			T_CHECK(!VidRules_PresentationMode(-1, refs[r], avail).enabled);
			T_EQ_STR(VidRules_PresentationMode(-1, refs[r], avail).text, "ref_metal only");
			for (int m = 0; m < VIDPRES_COUNT; m++)
			{
				T_CHECK(!VidRules_PresentationMode(m, refs[r], avail).enabled);
				T_EQ_STR(VidRules_PresentationMode(m, refs[r], avail).text, "ref_metal only");
			}
		}
	}

	/* enhanced traces rays: live where the device does, greyed where it does not */
	T_CHECK(VidRules_PresentationMode(VIDPRES_ENHANCED, "metal", 1).enabled);
	T_CHECK(!VidRules_PresentationMode(VIDPRES_ENHANCED, "metal", 0).enabled);
	T_EQ_STR(VidRules_PresentationMode(VIDPRES_ENHANCED, "metal", 0).text, "needs ray tracing");
	T_EQ_STR(VidRules_PresentationMode(VIDPRES_RTPRIMARY, "metal", 0).text, "needs ray tracing");
	T_EQ_STR(VidRules_PresentationMode(VIDPRES_RTPRIMARY, "metal", 1).text, "awaiting review");

	/* every greyed rule has a reason, and an unknown mode is greyed */
	for (int m = -1; m <= VIDPRES_COUNT; m++)
	{
		for (int r = 0; r < NREFS; r++)
		{
			vidrule_t v = VidRules_PresentationMode(m, refs[r], 1);

			T_CHECK(v.enabled || (v.text && v.text[0]));
		}
	}
	T_CHECK(!VidRules_PresentationMode(VIDPRES_COUNT, "metal", 1).enabled);
	T_CHECK(!VidRules_PresentationMode(-2, "metal", 1).enabled);

	T_EQ_INT(VidRules_PresentationIndex(0), 0);
	T_EQ_INT(VidRules_PresentationIndex(1), 1);
	T_EQ_INT(VidRules_PresentationIndex(1.9f), 1);
	T_EQ_INT(VidRules_PresentationIndex(3), 3);
	T_EQ_INT(VidRules_PresentationIndex(4), 0);
	T_EQ_INT(VidRules_PresentationIndex(-1), 0);
	T_EQ_INT(VidRules_PresentationIndex(NAN), 0);
	T_EQ_INT(VidRules_PresentationIndex(INFINITY), 0);
}

/* TASK183: under a mode that decides the switches, the ray-tracing screen says so */
TEST(vidrules_rt_status_names_the_presentation)
{
	const char *stock = VidRules_RTStatus("metal", 1, 0);
	const char *enh = VidRules_RTStatus("metal", 1, 1);

	T_REQUIRE(stock && enh);
	T_CHECK(strstr(stock, "Enhanced") == NULL);
	T_CHECK(strstr(enh, "Enhanced") != NULL && strstr(enh, "overrides") != NULL);
	/* where enhanced does not run, it overrides nothing */
	T_CHECK(strstr(VidRules_RTStatus("metal", 0, 1), "overrides") == NULL);
	T_CHECK(strstr(VidRules_RTStatus("gl1", 1, 1), "overrides") == NULL);
	T_CHECK(strstr(VidRules_RTStatus("metal", 1, 2), "overrides") == NULL);
	T_CHECK(strstr(VidRules_RTStatus("metal", 1, NAN), "overrides") == NULL);
	/* TASK197: Retro says what it reads off, on any device, and only on Metal */
	T_CHECK(strstr(VidRules_RTStatus("metal", 0, 2), "Retro") != NULL);
	T_CHECK(strstr(VidRules_RTStatus("gl1", 1, 2), "Retro") == NULL);
	T_CHECK(VidRules_RTOverridden(4, "metal", 0, 2) && !VidRules_RTOverridden(4, "metal", 1, 1));
	T_CHECK(!VidRules_RTOverridden(5, "metal", 1, 2) && !VidRules_RTOverridden(0, "gl1", 1, 2));
	T_CHECK(!VidRules_RTEffective(0, "metal", 1, 2, 1.0f) && VidRules_RTEffective(0, "metal", 1, 1, 0.0f));
	T_REQUIRE(tune_row("r_metalfx") >= 0 && tune_row("r_rt_flatlight") >= 0 && tune_row("r_rt_temporal") >= 0);
	/* every row fits the screen (vidrules.c also asserts it at compile time) */
	T_CHECK(VidRules_TuneNum() <= VIDTUNE_MAX_ROWS);
	T_CHECK(VidRules_TuneOverridden(tune_row("r_metalfx"), "metal", 2) &&
		!VidRules_TuneOverridden(tune_row("r_metalfx"), "metal", 1));
	T_CHECK(!VidRules_TuneOverridden(tune_row("r_rt_flatlight"), "metal", 2));   /* flat light stays the user's */
	/* TASK59 slice 2b: Retro reads the effects the accumulation acts on off, so its row is the mode's */
	T_CHECK(VidRules_TuneOverridden(tune_row("r_rt_temporal"), "metal", 2) &&
		!VidRules_TuneOverridden(tune_row("r_rt_temporal"), "metal", 1));
}

/*
 * TASK188 slice 2: under Ray traced (RT-primary) the Ray tracing screen
 * greys the four switches the mode's overlay decides (rm_rtgate.c's
 * pres_rtprimary: shadows, sun and AO read 0, water 1) "set by the
 * presentation", showing the value in use, and the sliders of the effects
 * it reads off; the gun shadow and the water's sliders stay the user's.
 * Only on Metal, and only where the device traces rays (the renderer runs
 * the mode there although its menu item is greyed "awaiting review").
 */
TEST(vidrules_rt_screen_under_rtprimary)
{
	const float rtp = (float)VIDPRES_RTPRIMARY;
	int i;

	for (i = 0; i < 4; i++)
	{
		T_CHECK(VidRules_RTOverridden(i, "metal", 1, rtp));
		T_CHECK(!VidRules_RTOverridden(i, "metal", 0, rtp));
		T_CHECK(!VidRules_RTOverridden(i, "gl1", 1, rtp));
		T_EQ_STR(VidRules_RTRow(i, "metal", 1, rtp, 0.0f).text, "set by the presentation");
		T_CHECK(!VidRules_RTRow(i, "metal", 1, rtp, 0.0f).enabled);
	}
	T_CHECK(!VidRules_RTOverridden(4, "metal", 1, rtp));   /* the gun shadow stays the user's */
	T_CHECK(VidRules_RTRow(4, "metal", 1, rtp, 0.0f).enabled);

	/* the values in use: shadows, sun and AO off whatever the user set, the water on */
	T_CHECK(!VidRules_RTEffective(0, "metal", 1, rtp, 1.0f));
	T_CHECK(!VidRules_RTEffective(1, "metal", 1, rtp, 1.0f));
	T_CHECK(!VidRules_RTEffective(2, "metal", 1, rtp, 1.0f));
	T_CHECK(VidRules_RTEffective(3, "metal", 1, rtp, 0.0f));
	T_CHECK(VidRules_RTEffective(4, "metal", 1, rtp, 1.0f) && !VidRules_RTEffective(4, "metal", 1, rtp, 0.0f));
	/* no ray tracing: the mode is not run, the user's values stand */
	T_CHECK(VidRules_RTEffective(0, "metal", 0, rtp, 1.0f));

	/* the sliders: those of an effect read off are the mode's, the water's live */
	for (i = 5; i < VidRules_RTNum(); i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);
		const vidrule_t r = VidRules_RTRow(i, "metal", 1, rtp, 1.0f);

		T_REQUIRE(c && (c->effect >= 0));
		if (c->effect == 3)
		{
			T_CHECK(r.enabled);
		}
		else
		{
			T_CHECK(!r.enabled && r.text && !strcmp(r.text, "set by the presentation"));
		}
		T_CHECK(VidRules_RTRow(i, "metal", 1, 0.0f, 1.0f).enabled);
	}

	/* the status bar names the mode where it runs */
	T_CHECK(strstr(VidRules_RTStatus("metal", 1, rtp), "Ray traced") != NULL);
	T_CHECK(strstr(VidRules_RTStatus("metal", 0, rtp), "Ray traced") == NULL);
	T_CHECK(strstr(VidRules_RTStatus("gl1", 1, rtp), "Ray traced") == NULL);
}

/* TASK183: r_presentation survives a restart, written and read back as config.cfg is */
TEST(vidrules_presentation_persists)
{
	cvar_t *const saved = cvar_vars;
	const vidrt_control_t *p = VidRules_Presentation();
	char path[MAX_OSPATH], *text = NULL;
	FILE *f;
	long len;

	snprintf(path, sizeof(path), "%s/pres-config.cfg", t_tmpdir());
	remove(path);

	cvar_vars = NULL;   /* a fresh table: this start */
	Cvar_Get(p->cvar, p->def, p->flags);
	Cvar_Get("r_rt_ao", "0", CVAR_ARCHIVE);
	Cvar_SetValue("r_rt_ao", 0);        /* the user's own switch, off */
	Cvar_SetValue(p->cvar, VIDPRES_ENHANCED);   /* the menu's Apply */
	Cvar_WriteVariables(path);
	free_cvars(cvar_vars);
	cvar_vars = NULL;   /* a fresh table: the next start */

	f = fopen(path, "rb");
	T_REQUIRE(f != NULL);
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	text = calloc(1, len + 2);
	if (text && (len >= 0) && (fread(text, 1, len, f) == (size_t)len))
	{
		Cbuf_AddText(text);
		Cbuf_Execute();
	}
	fclose(f);
	free(text);

	T_EQ_STR(Cvar_Get(p->cvar, p->def, p->flags)->string, "1");
	/* the mode wrote no other cvar: the user's switch reads back as the user left it */
	T_EQ_STR(Cvar_Get("r_rt_ao", "0", CVAR_ARCHIVE)->string, "0");

	free_cvars(cvar_vars);
	cvar_vars = saved;
}

/* TASK196 (HD5): the HDR items, each reason in the plan's order (docs/plans/hdr-output.md, sections 3 and 4) */
static vidrule_t
hdr(int item, const char *ref, vidhdrplat_t plat, float headroom, float pres, float on)
{
	return VidRules_Hdr(item, ref, plat, headroom, pres, on);
}

TEST(vidrules_hdr_greying_and_reasons)
{
	const float nan_ = strtof("nan", NULL);

	for (int item = VIDHDR_ITEM_ON; item <= VIDHDR_ITEM_PEAK; item++)
	{
		/* every other renderer, whatever the display */
		for (int r = 1; r < NREFS; r++)
		{
			T_EQ_INT(hdr(item, refs[r], VIDHDR_MAC, 16.0f, 0, 1).enabled, 0);
			T_EQ_STR(hdr(item, refs[r], VIDHDR_MAC, 16.0f, 0, 1).text, "HDR is a Metal renderer feature");
		}
		T_EQ_STR(hdr(item, NULL, VIDHDR_MAC, 16.0f, 0, 1).text, "HDR is a Metal renderer feature");

		/* Apple TV and visionOS: greyed whatever they read (call H7) */
		T_EQ_INT(hdr(item, "metal", VIDHDR_TVOS, 16.0f, 0, 1).enabled, 0);
		T_EQ_STR(hdr(item, "metal", VIDHDR_TVOS, 16.0f, 0, 1).text, "not built for Apple TV yet");
		T_EQ_INT(hdr(item, "metal", VIDHDR_VISIONOS, 16.0f, 0, 1).enabled, 0);
		T_EQ_STR(hdr(item, "metal", VIDHDR_VISIONOS, 16.0f, 0, 1).text, "no headroom reading on visionOS");
		T_EQ_INT(hdr(item, "metal", (vidhdrplat_t)99, 16.0f, 0, 1).enabled, 0);

		/* Retro overrides HDR on a display with headroom (call H5) */
		T_EQ_INT(hdr(item, "metal", VIDHDR_MAC, 16.0f, VIDPRES_RETRO, 1).enabled, 0);
		T_EQ_STR(hdr(item, "metal", VIDHDR_MAC, 16.0f, VIDPRES_RETRO, 1).text, "Retro is a 16-bit SDR look");
		T_EQ_STR(hdr(item, "metal", VIDHDR_IOS, 0.0f, 2.5f, 1).text, "Retro is a 16-bit SDR look");

		/* no reading, and a display with no extended range */
		for (int p = VIDHDR_MAC; p <= VIDHDR_IOS; p++)
		{
			T_EQ_INT(hdr(item, "metal", p, -1.0f, 0, 1).enabled, 0);
			T_EQ_STR(hdr(item, "metal", p, -1.0f, 0, 1).text, "the display's headroom is unavailable");
			T_EQ_STR(hdr(item, "metal", p, nan_, 0, 1).text, "the display's headroom is unavailable");
			T_EQ_STR(hdr(item, "metal", p, INFINITY, 0, 1).text, "the display's headroom is unavailable");
			T_EQ_INT(hdr(item, "metal", p, 1.0f, 0, 1).enabled, 0);
			T_EQ_STR(hdr(item, "metal", p, 1.0f, 0, 1).text, "this display reports no extended range");
			T_EQ_STR(hdr(item, "metal", p, 0.0f, 0, 1).text, "this display reports no extended range");
			T_EQ_STR(hdr(item, "metal", p, 1.0f, VIDPRES_ENHANCED, 0).text, "this display reports no extended range");
			/* live with headroom, under every presentation but Retro */
			T_EQ_INT(hdr(item, "metal", p, 1.5f, 0, 1).enabled, 1);
			T_EQ_INT(hdr(item, "metal", p, 16.0f, VIDPRES_ENHANCED, 1).enabled, 1);
			T_EQ_INT(hdr(item, "metal", p, 16.0f, VIDPRES_RTPRIMARY, 1).enabled, 1);
			T_CHECK(hdr(item, "metal", p, 16.0f, 0, 1).text != NULL);
		}
	}

	/* the switch is live with headroom whatever r_hdr is; the peak only while r_hdr is 1 */
	T_EQ_INT(hdr(VIDHDR_ITEM_ON, "metal", VIDHDR_MAC, 4.0f, 0, 0).enabled, 1);
	T_EQ_INT(hdr(VIDHDR_ITEM_PEAK, "metal", VIDHDR_MAC, 4.0f, 0, 0).enabled, 0);
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDHDR_MAC, 4.0f, 0, 0).text, "HDR is off");
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDHDR_MAC, 4.0f, 0, 2).text, "HDR is off");
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDHDR_MAC, 4.0f, 0, nan_).text, "HDR is off");
	/* with r_hdr 0 on a display with no range, the display's reason, not "HDR is off" */
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDHDR_MAC, 1.0f, 0, 0).text, "this display reports no extended range");

	T_EQ_INT(hdr(2, "metal", VIDHDR_MAC, 16.0f, 0, 1).enabled, 0);
	T_EQ_INT(hdr(-1, "metal", VIDHDR_MAC, 16.0f, 0, 1).enabled, 0);
}

TEST(vidrules_hdr_items_in_tuning_and_presets)
{
	int found = 0;

	T_EQ_INT(VidRules_HdrItem("r_hdr"), VIDHDR_ITEM_ON);
	T_EQ_INT(VidRules_HdrItem("r_hdr_peak"), VIDHDR_ITEM_PEAK);
	T_EQ_INT(VidRules_HdrItem("r_hdr_headroom"), -1);
	T_EQ_INT(VidRules_HdrItem(NULL), -1);

	/* both rows on the tuning screen, live (no restart), with the renderer's defaults */
	for (int i = 0; i < VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = VidRules_TuneControl(i);

		if (VidRules_HdrItem(c->cvar) < 0)
		{
			continue;
		}
		found++;
		T_EQ_INT(c->restart, 0);
		T_EQ_INT(c->flags, CVAR_ARCHIVE);
		T_EQ_STR(c->def, (VidRules_HdrItem(c->cvar) == VIDHDR_ITEM_ON) ? "0" : "4");
		/* the tuning rules alone have no headroom reading: greyed with the reason, off Metal the HDR one */
		T_EQ_INT(VidRules_TuneItem(i, "metal", 1, 1).enabled, 0);
		T_EQ_STR(VidRules_TuneItem(i, "metal", 1, 1).text, "the display's headroom is unavailable");
		T_EQ_STR(VidRules_TuneItem(i, "soft", 1, 1).text, "HDR is a Metal renderer feature");
	}
	T_EQ_INT(found, 2);

	/* in the presets and the A/B */
	T_CHECK(VidRules_IsPresetCvar("r_hdr"));
	T_CHECK(VidRules_IsPresetCvar("r_hdr_peak"));
	T_CHECK(!VidRules_IsPresetCvar("r_hdr_headroom"));

	/* in force as the renderer runs it */
	T_EQ_INT(VidRules_HdrInForce(1, 0), 1);
	T_EQ_INT(VidRules_HdrInForce(1, VIDPRES_ENHANCED), 1);
	T_EQ_INT(VidRules_HdrInForce(1, VIDPRES_RETRO), 0);
	T_EQ_INT(VidRules_HdrInForce(0, 0), 0);
	T_EQ_INT(VidRules_HdrInForce(2, 0), 0);
	T_EQ_INT(VidRules_HdrInForce(0.5f, 0), 0);
}

/*
 * TASK204: the settings optimizer's screen (docs/plans/settings-optimizer.md).
 * Fourteen items, always shown; each is live or greyed with its reason.
 */
static vidopt_in_t
opt_caps(void)
{
	vidopt_in_t in;

	memset(&in, 0, sizeof(in));
	in.rt_available = 1;
	in.modemask = VIDMFX_ALL;
	return in;
}

static vidrule_t
opt(int item, const char *ref, const vidopt_in_t *in)
{
	return VidRules_Optimize((vidopt_t)item, ref, in);
}

TEST(vidrules_optimize_priorities_grey_by_capability)
{
	vidopt_in_t in = opt_caps();

	/* every capability there: all six live */
	for (int i = VIDOPT_RESOLUTION; i <= VIDOPT_PRESENTATION; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 1);
	}

	/* no scaler at all: resolution, upscale and denoise greyed with the scaler's reason */
	in.modemask = VIDMFX_OFF;
	T_EQ_INT(opt(VIDOPT_RESOLUTION, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_RESOLUTION, "metal", &in).text, "no MetalFX scaler on this device");
	T_EQ_INT(opt(VIDOPT_UPSCALE, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_UPSCALE, "metal", &in).text, "no MetalFX upscaler on this device");
	T_EQ_INT(opt(VIDOPT_DENOISE, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_DENOISE, "metal", &in).text, "no MetalFX denoised scaler on this device");
	T_EQ_INT(opt(VIDOPT_RT, "metal", &in).enabled, 1);

	/* the spatial one alone: resolution and upscale live, denoise not */
	in.modemask = VIDMFX_OFF | VIDMFX_SPATIAL;
	T_EQ_INT(opt(VIDOPT_RESOLUTION, "metal", &in).enabled, 1);
	T_EQ_INT(opt(VIDOPT_UPSCALE, "metal", &in).enabled, 1);
	T_EQ_INT(opt(VIDOPT_DENOISE, "metal", &in).enabled, 0);

	/* the denoised one alone: resolution and denoise live, upscale not */
	in.modemask = VIDMFX_OFF | VIDMFX_DENOISED;
	T_EQ_INT(opt(VIDOPT_RESOLUTION, "metal", &in).enabled, 1);
	T_EQ_INT(opt(VIDOPT_UPSCALE, "metal", &in).enabled, 0);
	T_EQ_INT(opt(VIDOPT_DENOISE, "metal", &in).enabled, 1);

	/* no ray tracing: rt greyed, and denoise with it (the denoised scaler needs it) */
	in = opt_caps();
	in.rt_available = 0;
	T_EQ_INT(opt(VIDOPT_RT, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_RT, "metal", &in).text, "ray tracing is not available on this device");
	T_EQ_INT(opt(VIDOPT_DENOISE, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_DENOISE, "metal", &in).text, "ray tracing is not available on this device");
	T_EQ_INT(opt(VIDOPT_UPSCALE, "metal", &in).enabled, 1);

	/* HDR and the presentation say VidRules_Hdr's and PresentationMode's own reasons */
	in = opt_caps();
	in.hdr_why = "the display's headroom is unavailable";
	in.pres_why = "awaiting review";
	T_EQ_INT(opt(VIDOPT_HDR, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_HDR, "metal", &in).text, "the display's headroom is unavailable");
	T_EQ_INT(opt(VIDOPT_PRESENTATION, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_PRESENTATION, "metal", &in).text, "awaiting review");
}

TEST(vidrules_optimize_other_renderers_grey_everything)
{
	const char *others[] = { "gl1", "gl3", "gl4", "vk", "soft", "mylib", "", NULL };

	for (int r = 0; others[r]; r++)
	{
		vidopt_in_t in = opt_caps();

		in.have_result = 1;
		for (int i = 0; i < VIDOPT_COUNT; i++)
		{
			T_EQ_INT(opt(i, others[r], &in).enabled, 0);
			T_EQ_STR(opt(i, others[r], &in).text, "the optimizer turns the Metal renderer's settings");
		}
	}
}

TEST(vidrules_optimize_run_cancel_and_result_items)
{
	vidopt_in_t in = opt_caps();

	/* no run, no result: run live, cancel greyed, the result's items greyed */
	T_EQ_INT(opt(VIDOPT_RUN, "metal", &in).enabled, 1);
	T_EQ_INT(opt(VIDOPT_CANCEL, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_CANCEL, "metal", &in).text, "no run is on");
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_ACCEPT; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 0);
		T_EQ_STR(opt(i, "metal", &in).text, "no result yet: run the optimizer first");
	}

	/* a result: review, flip, save and accept live */
	in.have_result = 1;
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_ACCEPT; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 1);
	}

	/* a run: run greyed, cancel live */
	in.running = 1;
	T_EQ_INT(opt(VIDOPT_RUN, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_RUN, "metal", &in).text, "a run is on");
	T_EQ_INT(opt(VIDOPT_CANCEL, "metal", &in).enabled, 1);

	/* a run is on: the result's items act on a trial candidate, so they are greyed with the run's reason, never hidden */
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_ACCEPT; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 0);
		T_CHECK(strstr(opt(i, "metal", &in).text, "a run is on") != NULL);
	}
	in.have_result = 0;
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_ACCEPT; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 0);
		T_CHECK(strstr(opt(i, "metal", &in).text, "a run is on") != NULL);
	}

	/* a target or a name that does not parse greys what uses it, with its own reason */
	in = opt_caps();
	in.target_err = "the target is a frame rate (60) or a frame time (12ms)";
	T_EQ_INT(opt(VIDOPT_RUN, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_RUN, "metal", &in).text, in.target_err);
	T_EQ_INT(opt(VIDOPT_TARGET, "metal", &in).enabled, 1);   /* the field stays live: it is how it is fixed */
	in = opt_caps();
	in.have_result = 1;
	in.name_err = "empty";
	T_EQ_INT(opt(VIDOPT_RUN, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_RUN, "metal", &in).text, "empty");
	T_EQ_INT(opt(VIDOPT_SAVE, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_SAVE, "metal", &in).text, "empty");
	T_EQ_INT(opt(VIDOPT_REVIEW, "metal", &in).enabled, 1);   /* review, flip and accept need no name */
	T_EQ_INT(opt(VIDOPT_FLIP, "metal", &in).enabled, 1);
	T_EQ_INT(opt(VIDOPT_ACCEPT, "metal", &in).enabled, 1);
	T_EQ_INT(opt(VIDOPT_NAME, "metal", &in).enabled, 1);
}

TEST(vidrules_optimize_no_item_is_hidden)
{
	const char *refs_[] = { "metal", "gl1", "gl3", "soft", "mylib", "", NULL };
	const int masks[] = { 0, VIDMFX_OFF, VIDMFX_ALL, VIDMFX_OFF | VIDMFX_SPATIAL };
	const vidopt_in_t zero = { 0 };

	T_EQ_INT(VidRules_OptimizeNum(), VIDOPT_COUNT);
	T_EQ_INT(VIDOPT_COUNT, 14);

	for (int r = 0; refs_[r]; r++)
	{
		for (int m = 0; m < 4; m++)
		{
			for (int bits = 0; bits < 64; bits++)
			{
				vidopt_in_t in = opt_caps();

				in.modemask = masks[m];
				in.rt_available = bits & 1;
				in.running = (bits >> 1) & 1;
				in.have_result = (bits >> 2) & 1;
				in.hdr_why = ((bits >> 3) & 1) ? "no range" : NULL;
				in.pres_why = ((bits >> 4) & 1) ? "awaiting review" : NULL;
				in.name_err = ((bits >> 5) & 1) ? "empty" : NULL;

				for (int i = 0; i < VIDOPT_COUNT; i++)
				{
					const vidrule_t rule = opt(i, refs_[r], &in);

					/* the item has a label, and a greyed one a reason: never silently absent */
					T_CHECK(VidRules_OptimizeLabel(i) != NULL);
					T_CHECK(VidRules_OptimizeLabel(i)[0] != '\0');
					T_CHECK(rule.enabled || (rule.text && rule.text[0]));
				}
			}
		}
	}

	/* an item out of range is no item: greyed with a reason, labelled NULL */
	T_EQ_INT(opt(VIDOPT_COUNT, "metal", &zero).enabled, 0);
	T_CHECK(VidRules_OptimizeLabel(VIDOPT_COUNT) == NULL);
	T_CHECK(VidRules_OptimizeLabel(-1) == NULL);
}

TEST(vidrules_optimize_rank_move)
{
	int rank[VIDOPT_NPRI] = { 0, 1, 2, 3, 4, 5 };
	int n = 6;

	/* last to first */
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, 5, 0), 1);
	T_EQ_INT(n, 6);
	T_EQ_INT(rank[0], 5);
	T_EQ_INT(rank[1], 0);
	T_EQ_INT(rank[5], 4);

	/* off: left out, the rest keep their order */
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, 0, VIDOPT_NPRI), 1);
	T_EQ_INT(n, 5);
	T_EQ_INT(rank[0], 5);
	T_EQ_INT(rank[1], 1);
	T_EQ_INT(rank[4], 4);

	/* a left-out one back in at a place; a place past the ranked ones is the end */
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, 0, 2), 1);
	T_EQ_INT(n, 6);
	T_EQ_INT(rank[2], 0);
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, 5, 5), 1);
	T_EQ_INT(n, 6);
	T_EQ_INT(rank[5], 5);

	/* a priority out of range, or a place out of 0 to VIDOPT_NPRI, changes nothing */
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, 6, 0), 0);
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, 1, VIDOPT_NPRI + 1), 0);
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, -1, 0), 0);
	T_EQ_INT(VidRules_OptimizeMove(rank, &n, 1, -1), 0);
	T_EQ_INT(n, 6);
}
