/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
#include "../../src/client/refresh/metal/rm_metalfx.c"   /* the renderer's fallback and write-back, pure */
#include "../../src/client/menu/header/vidrules.h"

#define NREFS 2
static const char *refs[NREFS] = { "metal", "mylib" };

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
	T_EQ_INT(VidRules_Renderer("mylib"), VIDREF_UNKNOWN);
	T_EQ_INT(VidRules_Renderer("soft"), VIDREF_UNKNOWN);
	T_EQ_INT(VidRules_Renderer("mylib"), VIDREF_UNKNOWN);
	T_EQ_INT(VidRules_Renderer(""), VIDREF_UNKNOWN);
	T_EQ_INT(VidRules_Renderer(NULL), VIDREF_UNKNOWN);
}

/* TASK335, TASK382: an old configuration's vid_renderer vk, gl4, gl3 or gl1 is a renderer the
   menu does not know, the same as any other unknown name: every item is
   greyed with a reason and names no cvar, so the menu writes none of the
   old renderers' cvars. */
TEST(vidrules_old_renderer_names_are_unknown)
{
	static const char *old[] = { "vk", "gl4", "VK", "gl3", "gl1", "GL1", "mylib", NULL };

	for (int r = 0; old[r]; r++)
	{
		T_EQ_INT(VidRules_Renderer(old[r]), VIDREF_UNKNOWN);
		for (int i = 0; i < VIDITEM_COUNT; i++)
		{
			const vidrule_t v = VidRules_Item((viditem_t)i, old[r], 31, 1);
			const vidrule_t u = VidRules_Item((viditem_t)i, "mylib", 31, 1);

			T_EQ_INT(v.enabled, u.enabled);
			T_CHECK((v.text == NULL) == (u.text == NULL));
			T_CHECK(!v.text || !strcmp(v.text, u.text));
			T_EQ_INT(v.enabled, 0);
			T_CHECK(VidRules_Cvar((viditem_t)i, old[r]) == NULL);
		}
	}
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
			T_EQ_INT(on(VIDITEM_DENOISER, refs[r], m, 1), 0);
			T_EQ_STR(why(VIDITEM_MFX_SCALER, refs[r], m, 1), "Metal renderer only");
			T_EQ_STR(why(VIDITEM_MFX_SCALE, refs[r], m, 1), "Metal renderer only");
			T_EQ_STR(why(VIDITEM_DENOISER, refs[r], m, 1), "Metal renderer only");
		}
	}
}

TEST(vidrules_metal_scaler_follows_the_mask)
{
	/* 1: off only; 3: spatial; 7: and temporal; 15: and denoised; 31: and the interpolator */
	T_EQ_INT(on(VIDITEM_MFX_SCALER, "metal", 1, 0), 0);
	T_EQ_STR(why(VIDITEM_MFX_SCALER, "metal", 1, 0), "this GPU has no MetalFX");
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
	T_EQ_STR(why(VIDITEM_MFX_SCALE, "metal", 7, 0), "MetalFX is off");
	T_EQ_INT(on(VIDITEM_MFX_SCALE, "metal", 7, 1), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALE, "metal", 7, 3), 1);
	T_EQ_INT(on(VIDITEM_MFX_SCALE, "metal", 1, 1), 0);
	T_EQ_STR(why(VIDITEM_MFX_SCALE, "metal", 1, 1), "this GPU has no MetalFX");
	T_EQ_STR(why(VIDITEM_MFX_SCALE, "metal", 1, 0), "this GPU has no MetalFX");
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
	/* Retro keeps its own rule, the menu under a library of the player's own has no denoiser */
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 2.0f, 15, 0.0f, 0, 2.0f, 1, &w), 0);
	T_EQ_STR(w, "Retro does this itself");
	T_EQ_INT(VidRules_MetalFXDecidedDn("mylib", 1, 1.0f, 15, 0.0f, 0, 2.0f, 1, NULL), -1);

	/* the accumulation: only the bilateral denoiser runs it, and 2 runs as bilateral without the denoised scaler */
	T_CHECK(!VidRules_DenoiserAccumOverridden("metal", 15, 1.0f, &w) && w == NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 15, 0.0f, &w) && w && strstr(w, "off") != NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 7, 0.0f, &w) && w && strstr(w, "off") != NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 15, 2.0f, &w) && w && strstr(w, "MetalFX") != NULL);
	T_CHECK(VidRules_DenoiserAccumOverridden("metal", 15, INFINITY, NULL));
	T_CHECK(!VidRules_DenoiserAccumOverridden("mylib", 15, 2.0f, &w) && w == NULL);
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
		T_CHECK(VidRules_RTEffective(k, "metal", 1, 0.0f, 1.0f) && VidRules_RTEffective(k, "mylib", 1, 0.0f, -1.0f));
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

/*
 * FIX416: the sun counts as running only on a map with sky (RM_RTSun_SkyOk, which the renderer publishes as
 * r_rt_sun_sky). On a map without sky, with only the sun switched on, no effect runs: the menu must not count one,
 * nor the sun's view as asked.
 */
TEST(vidrules_the_sun_needs_a_map_with_sky)
{
	const float sun_only[VIDTUNE_ACCUM_ROWS] = { 0.0f, 1.0f, 0.0f, 0.0f };
	const float shadows[VIDTUNE_ACCUM_ROWS] = { 1.0f, 1.0f, 0.0f, 0.0f };

	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "", sun_only, NULL, 1));
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "", sun_only, NULL, 0));
	/* another effect on keeps the answer, with or without sky */
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "", shadows, NULL, 0));
	/* the sun's view */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_SUN, "metal", 1, 0.0f, "", 1.0f, 1.0f, 1));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SUN, "metal", 1, 0.0f, "", 1.0f, 1.0f, 0));
	/* the sky says nothing of the other views */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "metal", 1, 0.0f, "", 1.0f, 1.0f, 0));
	/* a reason line for the B side: unchanged by the sky of a map where the effects were off already */
	T_CHECK(!VidRules_EffectsOffByAB("metal", 1, 0.0f, "x|r_rt_sun=0;", sun_only, 0));
}

/* TASK266: whether any development view is asked, the five views' switches sw and _show values show */
static int
views_asked(int available, float pres, const char *ab, const float *sw, const float *show)
{
	int asked = 0;

	for (int v = 0; v < VIDRT_NUM_VIEWS; v++)
	{
		asked = asked || VidRules_ViewAsked(v, "metal", available, pres, ab, sw[v], show[v], 1);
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
		VidRules_EffectsWanted("metal", 1, 0.0f, "", sw, NULL, 1), &w), 3);
	T_REQUIRE(w != NULL);
	T_CHECK(strstr(w, "denoiser") != NULL);
	/* with AO on, its view is asked and the scaler is the player's */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "", 1.0f, 1.0f, 1));
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, 15, 0.0f, 1, 2.0f, 1, NULL), -1);

	/* the view's own value as rm_*_show reads it: a finite value above 0 truncated to a view number, so from 1 up */
	T_CHECK(VidRules_ShowRead(1.0f) && VidRules_ShowRead(1.5f) && VidRules_ShowRead(7.0f) && VidRules_ShowRead(1e30f));
	T_CHECK(!VidRules_ShowRead(0.0f) && !VidRules_ShowRead(0.5f) && !VidRules_ShowRead(-1.0f) && !VidRules_ShowRead(NAN));
	T_CHECK(!VidRules_ShowRead(INFINITY) && !VidRules_ShowRead(-INFINITY));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "", 1.0f, -1.0f, 1));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "", 1.0f, NAN, 1));
	/* the effect's switch read as rm_rt_wanted: not finite is off, and nothing without ray tracing */
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "metal", 1, 0.0f, "", INFINITY, 1.0f, 1));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "metal", 0, 0.0f, "", 1.0f, 1.0f, 1));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "mylib", 1, 0.0f, "", 1.0f, 1.0f, 1));
	/* the presentation's row: Enhanced reads the sun on, Ray traced its shadows off */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_SUN, "metal", 1, 1.0f, "", 0.0f, 1.0f, 1));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_SHADOWS, "metal", 1, 3.0f, "", 1.0f, 1.0f, 1));
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_WATER, "metal", 1, 3.0f, "", 0.0f, 1.0f, 1));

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
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "", shadows, &over, 1) && !over);
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=0;", shadows, &over, 1) && !over);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, 15, 0.0f, 0, 2.0f,
		VidRules_EffectsWanted("metal", 1, 0.0f, "", shadows, NULL, 1), NULL), 3);
	T_EQ_INT(VidRules_MetalFXDecidedDn("metal", 1, 0.0f, 15, 0.0f, 0, 2.0f,
		VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=0;", shadows, NULL, 1), NULL), -1);
	/* A: nothing on; B reads AO on */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "", none, NULL, 1));
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_ao=1;", none, NULL, 1));
	T_CHECK(VidRules_RTWantedAB(2, "metal", 1, 0.0f, "x|r_rt_ao=1;", 0.0f));
	T_CHECK(!VidRules_RTWantedAB(2, "metal", 1, 0.0f, "", 0.0f));
	/* B's value not finite reads off, as the renderer's rm_rt_wanted */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=inf;", shadows, NULL, 1));
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_shadows=nan;", shadows, NULL, 1));
	/* a B side that names no switch, or another one, leaves the user's */
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_ao_range=64;", shadows, NULL, 1));
	T_CHECK(VidRules_EffectsWanted("metal", 1, 0.0f, "x|r_rt_sun=0;", shadows, NULL, 1));
	/* the presentation reads after the B side: Retro reads AO off over B's 1, and greys the row as its own */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 2.0f, "x|r_rt_ao=1;", none, &over, 1) && over);
	T_CHECK(VidRules_EffectsWanted("metal", 1, 1.0f, "x|r_rt_shadows=0;", none, &over, 1) && !over);
	/* a debug view by the B side: AO's view asked only while B leaves AO on */
	T_CHECK(VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "x|r_rt_ao=1;", 0.0f, 1.0f, 1));
	T_CHECK(!VidRules_ViewAsked(VIDRT_VIEW_AO, "metal", 1, 0.0f, "x|r_rt_ao=0;", 1.0f, 1.0f, 1));

	/* the accumulation's "an effect is on": switches that are not finite are off, as the wanted test */
	T_CHECK(!VidRules_EffectsWanted("metal", 1, 0.0f, "", odd, &over, 1) && !over);
}

/*
 * TASK266 rework: when the B side alone reads every effect off, the accumulation's row says so, not "turn on shadows,
 * sun, AO or water first"; the user's own switches off, the presentation's or no ray tracing keep their reasons.
 */
TEST(vidrules_the_accumulation_row_names_the_ab_side_that_reads_the_effects_off)
{
	const float shadows[VIDTUNE_ACCUM_ROWS] = { 1.0f, 0.0f, 0.0f, 0.0f };
	const float none[VIDTUNE_ACCUM_ROWS] = { 0.0f, 0.0f, 0.0f, 0.0f };

	T_EQ_STR(VidRules_EffectsOffByAB("metal", 1, 0.0f, "x|r_rt_shadows=0;", shadows, 1),
		"off in B of the A/B comparison");
	T_EQ_STR(VidRules_EffectsOffByAB("metal", 1, 0.0f, "x|r_rt_shadows=nan;", shadows, 1),
		"off in B of the A/B comparison");
	/* the B side leaves an effect on, or there is none */
	T_CHECK(!VidRules_EffectsOffByAB("metal", 1, 0.0f, "", shadows, 1));
	T_CHECK(!VidRules_EffectsOffByAB("metal", 1, 0.0f, NULL, shadows, 1));
	T_CHECK(!VidRules_EffectsOffByAB("metal", 1, 0.0f, "x|r_rt_sun=0;", shadows, 1));
	/* off by the user's own switches, by the presentation (Retro) or with no ray tracing: not the B side's */
	T_CHECK(!VidRules_EffectsOffByAB("metal", 1, 0.0f, "x|r_rt_shadows=0;", none, 1));
	T_CHECK(!VidRules_EffectsOffByAB("metal", 1, 2.0f, "x|r_rt_shadows=0;", shadows, 1));
	T_CHECK(!VidRules_EffectsOffByAB("metal", 0, 0.0f, "x|r_rt_shadows=0;", shadows, 1));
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
				T_EQ_INT(VidRules_EffectsWanted("metal", 1, pres[p], "", sw, &over, 1), on_before);
				T_EQ_INT(over, over_before);
				T_EQ_INT(VidRules_EffectsWanted("metal", 1, pres[p], NULL, sw, NULL, 1), wanted_before);
				T_CHECK(!views_asked(1, pres[p], "", sw, noshow));
			}
		}
	}
}

/* TASK388: "off" and "bilateral" are the player's on every GPU, so the row is live wherever ray tracing is on; the third
   value is marked in the list where the GPU lacks it (tests/menu/videomenu_test.c) */
TEST(vidrules_denoiser_follows_ray_tracing)
{
	static const int plats[] = { VIDPLAT_MAC, VIDPLAT_VISIONOS };

	for (int p = 0; p < 2; p++)
	{
		VidRules_SetPlatform(plats[p]);
		for (int m = 0; m <= VIDMFX_ALL; m++)
		{
			T_EQ_INT(on(VIDITEM_DENOISER, "metal", m, 1), 1);
			T_EQ_STR(why(VIDITEM_DENOISER, "metal", m, 1), "cleans the grain of the traced light");
			T_EQ_INT(on(VIDITEM_DENOISER, "metal", m, 0), 0);
			T_EQ_STR(why(VIDITEM_DENOISER, "metal", m, 0), "ray tracing is off");
			for (int r = 1; r < NREFS; r++)
			{
				T_EQ_INT(on(VIDITEM_DENOISER, refs[r], m, 1), 0);
				T_EQ_STR(why(VIDITEM_DENOISER, refs[r], m, 1), "Metal renderer only");
			}
		}
	}
	VidRules_SetPlatform(VIDPLAT_MAC);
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

TEST(vidrules_water_hits_as_the_renderer_reads_them)
{
	/* 1 from 1 up */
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
	T_EQ_INT(on(VIDITEM_INTENSITY, "metal", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_OVERBRIGHT, "metal", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_MINLIGHT, "metal", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_FILTER, "metal", 1, 0), 1);
	T_EQ_INT(on(VIDITEM_COLORLIGHT, "metal", 1, 0), 1);

	T_EQ_INT(on(VIDITEM_MINLIGHT, "mylib", 1, 0), 0);
	T_EQ_STR(why(VIDITEM_MINLIGHT, "mylib", 1, 0), "Metal renderer only");
	T_EQ_INT(on(VIDITEM_COLORLIGHT, "mylib", 1, 0), 0);
	T_EQ_STR(why(VIDITEM_COLORLIGHT, "mylib", 1, 0), "Metal renderer only");

	T_EQ_INT(on(VIDITEM_INTENSITY, "mylib", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_OVERBRIGHT, "mylib", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_FILTER, "mylib", 1, 0), 0);

	T_EQ_INT(on(VIDITEM_INTENSITY, "mylib", 1, 0), 0);
	T_EQ_INT(on(VIDITEM_FILTER, "mylib", 1, 0), 0);
}

TEST(vidrules_unknown_item_is_greyed)
{
	T_EQ_INT(on(VIDITEM_COUNT, "metal", 31, 1), 0);
	T_EQ_INT(on((viditem_t)-1, "metal", 31, 1), 0);
	T_EQ_INT(on((viditem_t)100, "mylib", 31, 1), 0);
	T_CHECK(VidRules_Cvar(VIDITEM_COUNT, "metal") == NULL);
	T_CHECK(VidRules_Cvar((viditem_t)-1, "metal") == NULL);
}

TEST(vidrules_cvar_names)
{
	T_EQ_STR(VidRules_Cvar(VIDITEM_INTENSITY, "metal"), "gl1_intensity");
	T_CHECK(VidRules_Cvar(VIDITEM_INTENSITY, "mylib") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_INTENSITY, "mylib") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_OVERBRIGHT, "metal"), "gl1_overbrightbits");
	T_CHECK(VidRules_Cvar(VIDITEM_OVERBRIGHT, "mylib") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_MINLIGHT, "metal"), "gl1_minlight");
	T_EQ_STR(VidRules_Cvar(VIDITEM_COLORLIGHT, "metal"), "gl3_colorlight");
	T_CHECK(VidRules_Cvar(VIDITEM_COLORLIGHT, "mylib") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_FILTER, "metal"), "gl_texturemode");
	T_CHECK(VidRules_Cvar(VIDITEM_FILTER, "mylib") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_FILTER, "mylib") == NULL);
	T_EQ_STR(VidRules_Cvar(VIDITEM_MFX_SCALER, "metal"), "r_metalfx");
	T_EQ_STR(VidRules_Cvar(VIDITEM_MFX_SCALE, "metal"), "r_metalfx_scale");
	T_EQ_STR(VidRules_Cvar(VIDITEM_DENOISER, "metal"), "r_rt_denoiser");
	T_CHECK(VidRules_Cvar(VIDITEM_MFX_SCALER, "mylib") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_MFX_SCALE, "mylib") == NULL);
	T_CHECK(VidRules_Cvar(VIDITEM_DENOISER, NULL) == NULL);
}

/* a renderer item with a cvar under a renderer is enabled there, one without is greyed */
TEST(vidrules_cvar_and_enabled_agree_for_renderer_items)
{
	for (int r = 0; r < NREFS; r++)
	{
		for (int i = VIDITEM_INTENSITY; i <= VIDITEM_COLORLIGHT; i++)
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
 * TASK384: what each platform has. Mac, iPhone and iPad, Apple TV, Vision
 * Pro; tests/menu/menuwalk.h opens every page as each of them.
 */
TEST(vidrules_what_each_platform_has)
{
	static const char *const has[PLATITEM_COUNT] = {
		[PLATITEM_QUIT] = "1000", [PLATITEM_SCREEN] = "1000", [PLATITEM_TOUCH] = "0100",
		[PLATITEM_ADDRESSBOOK] = "1101", [PLATITEM_FILESCALERS] = "1000", [PLATITEM_HDR] = "1100",
		[PLATITEM_TEMPORAL] = "1110", [PLATITEM_EMPTYBAR] = "1011"
	};
	const vidplat_t built = VidRules_Platform();

	T_EQ_INT(built, VIDPLAT_MAC);	/* the suite runs on no other */
	for (int p = 0; p < VIDPLAT_COUNT; p++)
	{
		VidRules_SetPlatform((vidplat_t)p);
		T_EQ_INT(VidRules_Platform(), p);
		for (int i = 0; i < PLATITEM_COUNT; i++)
		{
			T_EQ_INT(VidRules_PlatformHas((vidplat_t)p, (platitem_t)i), has[i][p] == '1');
			T_EQ_INT(VidRules_Has((platitem_t)i), has[i][p] == '1');
			T_EQ_INT(VidRules_Row((platitem_t)i, 10), (has[i][p] == '1') ? 10 : 0);
		}
	}
	VidRules_SetPlatform(built);
	T_EQ_INT(VidRules_PlatformHas((vidplat_t)-1, PLATITEM_QUIT), 0);
	T_EQ_INT(VidRules_PlatformHas(VIDPLAT_COUNT, PLATITEM_QUIT), 0);
	T_EQ_INT(VidRules_PlatformHas(VIDPLAT_MAC, (platitem_t)-1), 0);
	T_EQ_INT(VidRules_PlatformHas(VIDPLAT_MAC, PLATITEM_COUNT), 0);
}

/* The ray-tracing screen (TASK194): its rows, their greying and reasons. */
TEST(vidrules_rt_screen_rules)
{
	const int n = VidRules_RTNum();
	int switches = 0;

	T_EQ_INT(n, 12);
	T_CHECK(VidRules_RTControl(-1) == NULL);
	T_CHECK(VidRules_RTControl(n) == NULL);


	for (int i = -1; i < n; i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);

		/* every row greyed, with the reason, off metal and without ray tracing */
		T_EQ_STR(VidRules_RTItem(i, "mylib", 1, 1).text, "needs the Metal renderer");
		T_CHECK(!VidRules_RTItem(i, "metal", 0, 1).enabled);
		T_EQ_STR(VidRules_RTItem(i, "metal", 0, 1).text, "this device traces no rays");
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

	t_write_variables(path);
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
	static const char *const names[VIDPRES_COUNT] = { "off", "effects", "Retro", "all light" };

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
		T_CHECK(VidRules_PresentationMode(VIDPRES_STOCK, "metal", avail, VIDMFX_ALL).enabled);
		T_CHECK(VidRules_PresentationMode(-1, "metal", avail, VIDMFX_ALL).enabled);
		/* TASK186: and Retro, which asks for no ray tracing and no scaler */
		for (int mask = 0; mask <= VIDMFX_ALL; mask++)
		{
			T_CHECK(VidRules_PresentationMode(VIDPRES_RETRO, "metal", avail, mask).enabled);
			T_EQ_STR(VidRules_PresentationMode(VIDPRES_RETRO, "metal", avail, mask).text, "the game as a 3dfx card of 1999 drew it");
		}

		/* off Metal every mode but stock, and the item, are greyed with the one reason */
		for (int r = 1; r < NREFS; r++)
		{
			T_CHECK(!VidRules_PresentationMode(-1, refs[r], avail, VIDMFX_ALL).enabled);
			T_EQ_STR(VidRules_PresentationMode(-1, refs[r], avail, VIDMFX_ALL).text, "ref_metal only");
			for (int m = 0; m < VIDPRES_COUNT; m++)
			{
				T_CHECK(!VidRules_PresentationMode(m, refs[r], avail, VIDMFX_ALL).enabled);
				T_EQ_STR(VidRules_PresentationMode(m, refs[r], avail, VIDMFX_ALL).text, "ref_metal only");
			}
		}
	}

	/* enhanced traces rays: live where the device does, greyed where it does not */
	T_CHECK(VidRules_PresentationMode(VIDPRES_ENHANCED, "metal", 1, VIDMFX_ALL).enabled);
	T_CHECK(!VidRules_PresentationMode(VIDPRES_ENHANCED, "metal", 0, VIDMFX_ALL).enabled);
	T_EQ_STR(VidRules_PresentationMode(VIDPRES_ENHANCED, "metal", 0, VIDMFX_ALL).text, "needs ray tracing");

	/* TASK193: Ray traced can be chosen where the device traces rays and has the temporal scaler; a mask not
	   published yet (0) greys nothing; no other mode asks for a scaler */
	for (int mask = 0; mask <= VIDMFX_ALL; mask++)
	{
		const vidrule_t r = VidRules_PresentationMode(VIDPRES_RTPRIMARY, "metal", 1, mask);
		const int want = !mask || (mask & VIDMFX_TEMPORAL);

		T_EQ_INT(r.enabled != 0, want != 0);
		T_CHECK(r.text && ((strcmp(r.text, "needs the MetalFX temporal scaler") == 0) == !want));
		T_CHECK(!VidRules_PresentationMode(VIDPRES_RTPRIMARY, "metal", 0, mask).enabled);
		T_EQ_STR(VidRules_PresentationMode(VIDPRES_RTPRIMARY, "metal", 0, mask).text, "needs ray tracing");
		T_CHECK(VidRules_PresentationMode(VIDPRES_STOCK, "metal", 0, mask).enabled);
		T_CHECK(VidRules_PresentationMode(VIDPRES_ENHANCED, "metal", 1, mask).enabled);
	}

	/* every greyed rule has a reason, and an unknown mode is greyed */
	for (int m = -1; m <= VIDPRES_COUNT; m++)
	{
		for (int r = 0; r < NREFS; r++)
		{
			vidrule_t v = VidRules_PresentationMode(m, refs[r], 1, VIDMFX_ALL);

			T_CHECK(v.enabled || (v.text && v.text[0]));
		}
	}
	T_CHECK(!VidRules_PresentationMode(VIDPRES_COUNT, "metal", 1, VIDMFX_ALL).enabled);
	T_CHECK(!VidRules_PresentationMode(-2, "metal", 1, VIDMFX_ALL).enabled);

	T_EQ_INT(VidRules_PresentationIndex(0), 0);
	T_EQ_INT(VidRules_PresentationIndex(1), 1);
	T_EQ_INT(VidRules_PresentationIndex(1.9f), 1);
	T_EQ_INT(VidRules_PresentationIndex(3), 3);
	T_EQ_INT(VidRules_PresentationIndex(4), 0);
	T_EQ_INT(VidRules_PresentationIndex(-1), 0);
	T_EQ_INT(VidRules_PresentationIndex(NAN), 0);
	T_EQ_INT(VidRules_PresentationIndex(INFINITY), 0);
}

/*
 * TASK388: the one choice of ray tracing: what each r_presentation and each setting of the five switches reads as, on a
 * device that traces rays, on one that does not and under a library of the player's own.
 */
TEST(vidrules_light_of_every_setting)
{
	for (int set = 0; set < 32; set++)
	{
		float sw[VIDRT_SWITCHES];
		/* bit i is switch i: shadows, sun, ambient occlusion and water without the gun shadow are "effects" */
		const int want = !set ? VIDLIGHT_OFF : (set == 15) ? VIDLIGHT_EFFECTS : VIDLIGHT_SOME;

		for (int i = 0; i < VIDRT_SWITCHES; i++)
		{
			sw[i] = (float)((set >> i) & 1);
		}
		T_EQ_INT(VidRules_Light("metal", 1, 0, sw), want);
		/* the four are Enhanced's, whatever they hold; the gun shadow is the player's */
		T_EQ_INT(VidRules_Light("metal", 1, 1, sw), (set & 16) ? VIDLIGHT_SOME : VIDLIGHT_EFFECTS);
		T_EQ_INT(VidRules_Light("metal", 1, 2, sw), VIDLIGHT_RETRO);
		T_EQ_INT(VidRules_Light("metal", 1, 3, sw), VIDLIGHT_ALL);
		T_EQ_INT(VidRules_Light("metal", 1, NAN, sw), want);	/* no mode */
		T_EQ_INT(VidRules_Light("metal", 1, 7, sw), want);
		for (int p = 0; p < 4; p++)
		{
			T_EQ_INT(VidRules_Light("metal", 0, (float)p, sw), (p == 2) ? VIDLIGHT_RETRO : VIDLIGHT_OFF);
			T_EQ_INT(VidRules_Light("mylib", 1, (float)p, sw), VIDLIGHT_OFF);
		}
	}
}

/* what a choice writes reads back as that choice, over whatever was there; the ones that cannot be chosen write nothing */
TEST(vidrules_light_writes_what_it_reads)
{
	static const int can[] = { VIDLIGHT_RETRO, VIDLIGHT_OFF, VIDLIGHT_EFFECTS, VIDLIGHT_ALL };

	for (int k = 0; k < (int)(sizeof(can) / sizeof(can[0])); k++)
	{
		for (int pres = 0; pres < 4; pres++)
		{
			for (int set = 0; set < 32; set++)
			{
				float sw[VIDRT_SWITCHES];
				const char *v = VidRules_LightValue(can[k], "r_presentation");

				T_REQUIRE(v != NULL);
				for (int i = 0; i < VIDRT_SWITCHES; i++)
				{
					const char *w = VidRules_LightValue(can[k], VidRules_RTControl(i)->cvar);

					/* these two leave the switches: they are there afterwards */
					T_EQ_INT(w == NULL, can[k] == VIDLIGHT_ALL || can[k] == VIDLIGHT_RETRO);
					sw[i] = w ? (float)atof(w) : (float)((set >> i) & 1);
				}
				T_EQ_INT(VidRules_Light("metal", 1, (float)atof(v), sw), can[k]);
				T_EQ_INT(VidRules_Light("metal", 0, (float)atof(v), sw), (can[k] == VIDLIGHT_RETRO) ? can[k] : VIDLIGHT_OFF);
			}
		}
	}
	for (int l = -1; l <= VIDLIGHT_COUNT; l++)
	{
		if (l < 0 || l == VIDLIGHT_SOME || l == VIDLIGHT_COUNT)
		{
			T_CHECK(!VidRules_LightValue(l, "r_presentation") && !VidRules_LightValue(l, "r_rt_sun"));
			T_CHECK(!VidRules_LightListed(l));
		}
		T_CHECK(!VidRules_LightValue(l, "r_rt_sunfloor") && !VidRules_LightValue(l, "r_metalfx"));
	}
}

/* which can be chosen, and the reason of the others; the names and the lines fit (docs/menus/STRUCTURE.md) */
TEST(vidrules_light_rules)
{
	static const char *const names[VIDLIGHT_COUNT] = { "Retro", "off", "some effects", "effects", "all light" };

	for (int l = 0; l < VIDLIGHT_COUNT; l++)
	{
		const vidrule_t r = VidRules_LightRule(l, "metal", 1, VIDMFX_ALL);

		T_EQ_STR(VidRules_LightName(l), names[l]);
		T_CHECK(strlen(names[l]) <= 19 && r.text && strlen(r.text) <= 40);
		T_EQ_INT(r.enabled != 0, l != VIDLIGHT_SOME);
		T_EQ_STR(VidRules_LightRule(l, "mylib", 1, VIDMFX_ALL).text, "needs the Metal renderer");
		T_CHECK(!VidRules_LightRule(l, "mylib", 1, 0).enabled);

		/* TASK186: without ray tracing there are the two looks that need none */
		if (l == VIDLIGHT_RETRO || l == VIDLIGHT_OFF)
		{
			T_CHECK(VidRules_LightRule(l, "metal", 0, 0).enabled && VidRules_LightRule(l, "metal", 0, VIDMFX_ALL).enabled);
			T_EQ_STR(VidRules_LightRule(l, "metal", 0, VIDMFX_ALL).text, r.text);
		}
		else
		{
			T_CHECK(!VidRules_LightRule(l, "metal", 0, VIDMFX_ALL).enabled);
			T_EQ_STR(VidRules_LightRule(l, "metal", 0, VIDMFX_ALL).text, "this device traces no rays");
		}
	}
	T_CHECK(!VidRules_LightName(-1) && !VidRules_LightName(VIDLIGHT_COUNT));
	T_CHECK(VidRules_LightRule(-1, "metal", 1, 0).enabled && !VidRules_LightRule(VIDLIGHT_COUNT, "metal", 1, 0).enabled);
	T_CHECK(VidRules_LightRule(-1, "metal", 0, 0).enabled && !VidRules_LightRule(-1, "mylib", 0, 0).enabled);
	T_EQ_STR(VidRules_LightRule(-1, "metal", 1, 0).text, "Retro, off, effects or all light traced");
	T_EQ_STR(VidRules_LightRule(VIDLIGHT_RETRO, "metal", 1, 0).text, "the game as a 3dfx card of 1999 drew it");
	for (int mask = 0; mask <= VIDMFX_ALL; mask++)
	{
		const vidrule_t r = VidRules_LightRule(VIDLIGHT_ALL, "metal", 1, mask);
		const int want = !mask || (mask & VIDMFX_TEMPORAL);

		T_EQ_INT(r.enabled != 0, want != 0);
		T_EQ_STR(r.text, want ? "traced light in place of the light maps" : "needs the MetalFX temporal scaler");
		T_CHECK(VidRules_LightRule(VIDLIGHT_EFFECTS, "metal", 1, mask).enabled);
	}
	/* a Vision Pro never has the temporal scaler: "all light" is not in its list; Retro is in the list of every platform */
	VidRules_SetPlatform(VIDPLAT_VISIONOS);
	T_CHECK(!VidRules_LightListed(VIDLIGHT_ALL) && VidRules_LightListed(VIDLIGHT_EFFECTS));
	for (int p = 0; p < VIDPLAT_COUNT; p++)
	{
		VidRules_SetPlatform((vidplat_t)p);
		T_CHECK(VidRules_LightListed(VIDLIGHT_RETRO) && VidRules_LightListed(VIDLIGHT_OFF));
	}
	VidRules_SetPlatform(VIDPLAT_MAC);
	T_CHECK(VidRules_LightListed(VIDLIGHT_ALL));
}

/* TASK388: each row of the two tables has one place, or none: the pages of the plan, in its order. The denoiser is the
   sixth of "Ray tracing", and in no table, for a saved set does not hold it */
TEST(vidrules_rows_are_on_the_pages_of_the_plan)
{
	static const struct { int at; const char *labels[VIDAT_ROWS + 1]; } pages[] = {
		{ VIDAT_RT, { NULL, "shadows", "sun", "ambient occlusion", "water reflections", "gun shadow", NULL, "AO rays",
			"AO size", "reflection source", "accumulate" } },
		{ VIDAT_AMOUNTS, { NULL, "sun height", "sun direction", "sun floor", "sun scale", "AO range", "AO minimum",
			"reflection amount", "water ripple" } },
		{ VIDAT_ADVANCED, { NULL, "debug view", "flat light" } },
	};
	int placed = 0;

	for (int p = 0; p < 3; p++)
	{
		for (int n = 0; n <= VIDAT_ROWS; n++)
		{
			int found = 0;

			for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
			{
				const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) :
					VidRules_TuneControl(i - VidRules_RTNum());

				if (c->at != pages[p].at + n)
				{
					continue;
				}
				found++;
				placed++;
				T_REQUIRE(pages[p].labels[n] != NULL);
				T_EQ_STR(c->label, pages[p].labels[n]);
				T_CHECK(strlen(c->label) <= 18 && c->help && strlen(c->help) <= 40);
				for (int k = 0; c->choices && c->choices[k]; k++)
				{
					T_CHECK(strlen(c->choices[k]) <= 19);
				}
			}
			T_EQ_INT(found, pages[p].labels[n] != NULL);
		}
	}
	for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) : VidRules_TuneControl(i - VidRules_RTNum());

		placed += c->at == VIDAT_ELSEWHERE;
		T_CHECK(c->at != VIDAT_ELSEWHERE || !strncmp(c->cvar, "r_metalfx", 9) || !strncmp(c->cvar, "r_hdr", 5));
	}
	T_EQ_INT(placed, VidRules_RTNum() + VidRules_TuneNum());	/* and no other place */
}

/* a row that the presentation decides says so by the name of the choice; what stays the player's (TASK197, TASK59) */
TEST(vidrules_rows_that_the_presentation_decides)
{
	T_EQ_STR(VidRules_DecidedText(3), "all light does this itself");
	T_EQ_STR(VidRules_DecidedText(2), "Retro does this itself");
	T_EQ_STR(VidRules_RTRow(0, "metal", 1, 2, 0).text, "Retro does this itself");
	/* an old configuration's Enhanced greys no switch: moving one makes the four the player's */
	for (int i = 0; i < VidRules_RTNum(); i++)
	{
		T_CHECK(VidRules_RTRow(i, "metal", 1, 1, 1).enabled);
	}
	T_CHECK(VidRules_RTOverridden(4, "metal", 0, 2) && !VidRules_RTOverridden(4, "metal", 1, 1));
	T_CHECK(!VidRules_RTOverridden(5, "metal", 1, 2) && !VidRules_RTOverridden(0, "mylib", 1, 2));
	T_CHECK(!VidRules_RTEffective(0, "metal", 1, 2, 1.0f) && VidRules_RTEffective(0, "metal", 1, 1, 0.0f));
	T_REQUIRE(tune_row("r_metalfx") >= 0 && tune_row("r_rt_flatlight") >= 0 && tune_row("r_rt_temporal") >= 0);
	T_CHECK(VidRules_TuneOverridden(tune_row("r_metalfx"), "metal", 1, 2) &&
		!VidRules_TuneOverridden(tune_row("r_metalfx"), "metal", 1, 1));
	T_CHECK(!VidRules_TuneOverridden(tune_row("r_rt_flatlight"), "metal", 1, 2));   /* flat light stays the user's */
	/* TASK59 slice 2b: Retro reads the effects the accumulation acts on off, so its row is the mode's */
	T_CHECK(VidRules_TuneOverridden(tune_row("r_rt_temporal"), "metal", 1, 2) &&
		!VidRules_TuneOverridden(tune_row("r_rt_temporal"), "metal", 1, 1));
}

/*
 * TASK188 slice 2: under Ray traced (RT-primary) the Ray tracing screen
 * greys the four switches the mode's overlay decides (rm_rtgate.c's
 * pres_rtprimary: shadows, sun and AO read 0, water 1) "all light does
 * this itself", showing the value in use, and the sliders of the effects
 * it reads off; the gun shadow and the water's sliders stay the user's.
 * Only on Metal, and only where the device traces rays (the renderer runs
 * the mode there on a GPU without the temporal scaler too, where its menu
 * item is greyed).
 */
TEST(vidrules_rt_screen_under_rtprimary)
{
	const float rtp = (float)VIDPRES_RTPRIMARY;
	int i;

	for (i = 0; i < 4; i++)
	{
		T_CHECK(VidRules_RTOverridden(i, "metal", 1, rtp));
		T_CHECK(!VidRules_RTOverridden(i, "metal", 0, rtp));
		T_CHECK(!VidRules_RTOverridden(i, "mylib", 1, rtp));
		T_EQ_STR(VidRules_RTRow(i, "metal", 1, rtp, 0.0f).text, "all light does this itself");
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
			T_CHECK(!r.enabled && r.text && !strcmp(r.text, "all light does this itself"));
		}
		T_CHECK(VidRules_RTRow(i, "metal", 1, 0.0f, 1.0f).enabled);
	}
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
	t_write_variables(path);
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
hdr(int item, const char *ref, vidplat_t plat, float headroom, float pres, float on)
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
			T_EQ_INT(hdr(item, refs[r], VIDPLAT_MAC, 16.0f, 0, 1).enabled, 0);
			T_EQ_STR(hdr(item, refs[r], VIDPLAT_MAC, 16.0f, 0, 1).text, "HDR is a Metal renderer feature");
		}
		T_EQ_STR(hdr(item, NULL, VIDPLAT_MAC, 16.0f, 0, 1).text, "HDR is a Metal renderer feature");

		/* Apple TV and visionOS: greyed whatever they read (call H7) */
		T_EQ_INT(hdr(item, "metal", VIDPLAT_TVOS, 16.0f, 0, 1).enabled, 0);
		T_EQ_STR(hdr(item, "metal", VIDPLAT_TVOS, 16.0f, 0, 1).text, "no HDR on this platform");
		T_EQ_INT(hdr(item, "metal", VIDPLAT_VISIONOS, 16.0f, 0, 1).enabled, 0);
		T_EQ_STR(hdr(item, "metal", VIDPLAT_VISIONOS, 16.0f, 0, 1).text, "no HDR on this platform");
		T_EQ_INT(hdr(item, "metal", (vidplat_t)99, 16.0f, 0, 1).enabled, 0);

		/* Retro overrides HDR on a display with headroom (call H5) */
		T_EQ_INT(hdr(item, "metal", VIDPLAT_MAC, 16.0f, VIDPRES_RETRO, 1).enabled, 0);
		T_EQ_STR(hdr(item, "metal", VIDPLAT_MAC, 16.0f, VIDPRES_RETRO, 1).text, "Retro is a 16-bit SDR look");
		T_EQ_STR(hdr(item, "metal", VIDPLAT_IOS, 0.0f, 2.5f, 1).text, "Retro is a 16-bit SDR look");

		/* no reading, and a display with no extended range */
		for (int p = VIDPLAT_MAC; p <= VIDPLAT_IOS; p++)
		{
			T_EQ_INT(hdr(item, "metal", p, -1.0f, 0, 1).enabled, 0);
			T_EQ_STR(hdr(item, "metal", p, -1.0f, 0, 1).text, "the display's headroom is unavailable");
			T_EQ_STR(hdr(item, "metal", p, nan_, 0, 1).text, "the display's headroom is unavailable");
			T_EQ_STR(hdr(item, "metal", p, INFINITY, 0, 1).text, "the display's headroom is unavailable");
			T_EQ_INT(hdr(item, "metal", p, 1.0f, 0, 1).enabled, 0);
			T_EQ_STR(hdr(item, "metal", p, 1.0f, 0, 1).text, "this display has no HDR");
			T_EQ_STR(hdr(item, "metal", p, 0.0f, 0, 1).text, "this display has no HDR");
			T_EQ_STR(hdr(item, "metal", p, 1.0f, VIDPRES_ENHANCED, 0).text, "this display has no HDR");
			/* live with headroom, under every presentation but Retro */
			T_EQ_INT(hdr(item, "metal", p, 1.5f, 0, 1).enabled, 1);
			T_EQ_INT(hdr(item, "metal", p, 16.0f, VIDPRES_ENHANCED, 1).enabled, 1);
			T_EQ_INT(hdr(item, "metal", p, 16.0f, VIDPRES_RTPRIMARY, 1).enabled, 1);
			T_CHECK(hdr(item, "metal", p, 16.0f, 0, 1).text != NULL);
		}
	}

	/* the switch is live with headroom whatever r_hdr is; the peak only while r_hdr is 1 */
	T_EQ_INT(hdr(VIDHDR_ITEM_ON, "metal", VIDPLAT_MAC, 4.0f, 0, 0).enabled, 1);
	T_EQ_INT(hdr(VIDHDR_ITEM_PEAK, "metal", VIDPLAT_MAC, 4.0f, 0, 0).enabled, 0);
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDPLAT_MAC, 4.0f, 0, 0).text, "HDR is off");
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDPLAT_MAC, 4.0f, 0, 2).text, "HDR is off");
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDPLAT_MAC, 4.0f, 0, nan_).text, "HDR is off");
	/* with r_hdr 0 on a display with no range, the display's reason, not "HDR is off" */
	T_EQ_STR(hdr(VIDHDR_ITEM_PEAK, "metal", VIDPLAT_MAC, 1.0f, 0, 0).text, "this display has no HDR");

	T_EQ_INT(hdr(2, "metal", VIDPLAT_MAC, 16.0f, 0, 1).enabled, 0);
	T_EQ_INT(hdr(-1, "metal", VIDPLAT_MAC, 16.0f, 0, 1).enabled, 0);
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
		T_EQ_INT(c->flags, CVAR_ARCHIVE);
		T_EQ_STR(c->def, (VidRules_HdrItem(c->cvar) == VIDHDR_ITEM_ON) ? "0" : "4");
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
	T_EQ_STR(opt(VIDOPT_DENOISE, "metal", &in).text, "no denoised scaler on this device");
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
	T_EQ_STR(opt(VIDOPT_RT, "metal", &in).text, "no ray tracing on this device");
	T_EQ_INT(opt(VIDOPT_DENOISE, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_DENOISE, "metal", &in).text, "no ray tracing on this device");
	T_EQ_INT(opt(VIDOPT_UPSCALE, "metal", &in).enabled, 1);

	/* HDR and the presentation say VidRules_Hdr's and PresentationMode's own reasons */
	in = opt_caps();
	in.hdr_why = "the display's headroom is unavailable";
	in.pres_why = "needs the MetalFX temporal scaler";
	T_EQ_INT(opt(VIDOPT_HDR, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_HDR, "metal", &in).text, "the display's headroom is unavailable");
	T_EQ_INT(opt(VIDOPT_PRESENTATION, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_PRESENTATION, "metal", &in).text, "needs the MetalFX temporal scaler");
}

TEST(vidrules_optimize_other_renderers_grey_everything)
{
	const char *others[] = { "mylib", "", NULL };

	for (int r = 0; others[r]; r++)
	{
		vidopt_in_t in = opt_caps();

		in.have_result = 1;
		for (int i = 0; i < VIDOPT_COUNT; i++)
		{
			T_EQ_INT(opt(i, others[r], &in).enabled, 0);
			T_EQ_STR(opt(i, others[r], &in).text, "the optimizer needs the Metal renderer");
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
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_SAVE; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 0);
		T_EQ_STR(opt(i, "metal", &in).text, "no result yet: run the optimizer first");
	}

	/* a result: see and save live */
	in.have_result = 1;
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_SAVE; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 1);
	}

	/* a run: run greyed, cancel live */
	in.running = 1;
	T_EQ_INT(opt(VIDOPT_RUN, "metal", &in).enabled, 0);
	T_EQ_STR(opt(VIDOPT_RUN, "metal", &in).text, "a run is on");
	T_EQ_INT(opt(VIDOPT_CANCEL, "metal", &in).enabled, 1);

	/* a run is on: the result's items act on a trial candidate, so they are greyed with the run's reason, never hidden */
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_SAVE; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 0);
		T_CHECK(strstr(opt(i, "metal", &in).text, "a run is on") != NULL);
	}
	in.have_result = 0;
	for (int i = VIDOPT_REVIEW; i <= VIDOPT_SAVE; i++)
	{
		T_EQ_INT(opt(i, "metal", &in).enabled, 0);
		T_CHECK(strstr(opt(i, "metal", &in).text, "a run is on") != NULL);
	}

	/* a target or a name that does not parse greys what uses it, with its own reason */
	in = opt_caps();
	in.target_err = "a frame rate (60) or a frame time (12ms)";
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
	T_EQ_INT(opt(VIDOPT_REVIEW, "metal", &in).enabled, 1);   /* to see it needs no name */
	T_EQ_INT(opt(VIDOPT_NAME, "metal", &in).enabled, 1);
}

TEST(vidrules_optimize_no_item_is_hidden)
{
	const char *refs_[] = { "metal", "mylib", "", NULL };
	const int masks[] = { 0, VIDMFX_OFF, VIDMFX_ALL, VIDMFX_OFF | VIDMFX_SPATIAL };
	const vidopt_in_t zero = { 0 };

	T_EQ_INT(VidRules_OptimizeNum(), VIDOPT_COUNT);
	T_EQ_INT(VIDOPT_COUNT, 12);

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

/*
 * TASK332: the optimizer's result screen. Its lines for each outcome, the
 * rows a result changes with their menu names, and its four items.
 */
static vidoptres_in_t
res_in(int outcome)
{
	vidoptres_in_t in;

	memset(&in, 0, sizeof(in));
	in.outcome = outcome;
	in.target_ms = 1000.0f / 60.0f;
	in.stat = 95;
	in.start_ms = 25.0f;
	in.result_ms = 12.5f;
	in.nchanges = 2;
	in.side = 1;
	in.rounds = 10;
	return in;
}

static int
res_text(const vidoptres_in_t *in, char lines[VIDOPTRES_LINES][VIDOPTRES_LINELEN])
{
	memset(lines, 0, VIDOPTRES_LINES * VIDOPTRES_LINELEN);
	return VidRules_OptimizeText(in, lines);
}

TEST(vidrules_optimize_result_text_met)
{
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];
	vidoptres_in_t in = res_in(VIDOPTRES_MET);

	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[0], "target 60 fps (16.7 ms, p95): met");
	T_EQ_STR(l[1], "before: 25.0 ms (40 fps)");
	T_EQ_STR(l[2], "result: 12.5 ms (80 fps)");
	T_EQ_STR(l[3], "changes 2 settings; in use: the result");

	in.side = 0;
	in.nchanges = 1;
	in.stat = 0;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[0], "target 60 fps (16.7 ms, mean): met");
	T_EQ_STR(l[3], "changes 1 setting; in use: yours");

	/* kept: the player's settings are the result now */
	in.kept = 1;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[3], "kept; undo: load set before-optimize");

	/* your settings not timed: that line is left out */
	in = res_in(VIDOPTRES_MET);
	in.start_ms = 0;
	T_EQ_INT(res_text(&in, l), 3);
	T_EQ_STR(l[1], "result: 12.5 ms (80 fps)");
}

TEST(vidrules_optimize_result_text_not_met)
{
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];
	vidoptres_in_t in = res_in(VIDOPTRES_NOTMET);

	in.result_ms = 20.0f;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[0], "target 60 fps (16.7 ms, p95): not met");
	T_EQ_STR(l[2], "closest: 20.0 ms (50 fps)");
}

TEST(vidrules_optimize_result_text_nothing_to_change)
{
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];
	vidoptres_in_t in = res_in(VIDOPTRES_MET);

	in.nchanges = 0;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[3], "nothing to change: it is your settings");
}

TEST(vidrules_optimize_result_text_failed_and_cancelled)
{
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];
	vidoptres_in_t in = res_in(VIDOPTRES_FAILED);

	in.why = "the demo demos/demo1.dm2 is missing";
	T_EQ_INT(res_text(&in, l), 3);
	T_EQ_STR(l[0], "the run failed:");
	T_EQ_STR(l[1], "the demo demos/demo1.dm2 is missing");
	T_EQ_STR(l[2], "your settings are as they were");

	/* a long reason is wrapped at a space, nothing lost */
	in.why = "timedemo is not 1 (the cheat check resets it in a multiplayer game or demo, or the demo's text set it)";
	T_EQ_INT(res_text(&in, l), 5);
	T_EQ_STR(l[1], "timedemo is not 1 (the cheat check");
	T_EQ_STR(l[2], "resets it in a multiplayer game or demo,");
	T_EQ_STR(l[3], "or the demo's text set it)");
	T_EQ_STR(l[4], "your settings are as they were");

	/* no reason given */
	in.why = NULL;
	T_EQ_INT(res_text(&in, l), 2);
	T_EQ_STR(l[1], "your settings are as they were");

	in = res_in(VIDOPTRES_CANCELLED);
	T_EQ_INT(res_text(&in, l), 2);
	T_EQ_STR(l[0], "the run was cancelled");
	T_EQ_STR(l[1], "your settings are as they were");

	in = res_in(VIDOPTRES_NONE);
	T_EQ_INT(res_text(&in, l), 1);
	T_EQ_STR(l[0], "no run has ended yet");
}

TEST(vidrules_optimize_result_text_running)
{
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];
	vidoptres_in_t in = res_in(VIDOPTRES_RUNNING);

	T_EQ_INT(res_text(&in, l), 2);
	T_EQ_STR(l[0], "test run, yours, then up to 10 trials");
	T_EQ_STR(l[1], "to stop it: Esc, then cancel the run");
	/* TASK338: your settings, timed after the probe; as many lines as a trial, which pays the same for them */
	in.yours = 1;
	T_EQ_INT(res_text(&in, l), 2);
	T_EQ_STR(l[0], "your settings, then at most 10 trials");
	T_EQ_STR(l[1], "to stop it: Esc, then cancel the run");
	in.yours = 0;
	in.trial = 3;
	T_EQ_INT(res_text(&in, l), 2);
	T_EQ_STR(l[0], "optimizer: trial 3 of at most 10");
}

/*
 * TASK338: "before" is your settings, timed after the probe. When they meet the target (the search's own rule,
 * the statistic at most the target), the screen says so, recommends no change and the cursor goes to "go back";
 * keep stays live.
 */
TEST(vidrules_optimize_result_your_settings_meet_the_target)
{
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];
	vidoptres_in_t in = res_in(VIDOPTRES_MET);

	in.target_ms = 12.0f;
	in.result_ms = 10.0f;

	/* equal meets */
	in.start_ms = 12.0f;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[1], "before: 12.0 ms (83 fps): meets it");
	T_EQ_STR(l[3], "no change advised; in use: the result");
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 1);
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_BACK);
	in.side = 0;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[3], "no change advised; in use: yours");

	/* a hundredth over misses */
	in.start_ms = 12.01f;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[1], "before: 12.0 ms (83 fps)");
	T_EQ_STR(l[3], "changes 2 settings; in use: yours");
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_KEEP);

	/* not timed: no claim */
	in.start_ms = 0;
	T_EQ_INT(res_text(&in, l), 3);
	T_EQ_STR(l[2], "changes 2 settings; in use: yours");
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_KEEP);

	/* not met by the result: your settings still meet it, and the screen still says so */
	in = res_in(VIDOPTRES_NOTMET);
	in.target_ms = 12.0f;
	in.start_ms = 11.0f;
	in.result_ms = 13.0f;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[1], "before: 11.0 ms (91 fps): meets it");
	T_EQ_STR(l[3], "no change advised; in use: the result");
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_BACK);

	/* after a keep: the time was of the settings before it; nothing left to recommend */
	in.kept = 1;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[1], "before: 11.0 ms (91 fps): meets it");
	T_EQ_STR(l[3], "kept; undo: load set before-optimize");
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_BACK);

	/* nothing to change */
	in.kept = 0;
	in.nchanges = 0;
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[3], "nothing to change: it is your settings");
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_BACK);
}

/* TASK338: the cursor's first item is the first live one elsewhere */
TEST(vidrules_optimize_result_cursor)
{
	vidoptres_in_t in = res_in(VIDOPTRES_MET);

	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_KEEP);
	in = res_in(VIDOPTRES_RUNNING);
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_CANCEL);
	in.start_ms = 1.0f;   /* a run on: no result, no recommendation */
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_CANCEL);
	in = res_in(VIDOPTRES_FAILED);
	in.start_ms = 1.0f;
	T_EQ_INT(VidRules_OptimizeCursor(&in), VIDOPTRES_BACK);
	T_EQ_INT(VidRules_OptimizeCursor(NULL), VIDOPTRES_BACK);
}

/* TASK338: the menu says, before the start, that the run adds one more play, as long as one trial */
TEST(vidrules_optimize_run_states_the_added_play)
{
	vidopt_in_t in = opt_caps();

	T_EQ_STR(opt(VIDOPT_RUN, "metal", &in).text, "ends the game; times your settings first");
	T_EQ_STR(VIDOPT_ARMED, "ENDS the game: select again to start");
	T_CHECK(strlen(VIDOPT_ARMED) <= VIDRULE_MAXTEXT);
	T_CHECK(strlen(opt(VIDOPT_RUN, "metal", &in).text) <= 76);
}

static int
row_of(const char *cvar)
{
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		if (!strcmp(VidRules_PresetCvar(i, NULL), cvar))
		{
			return i;
		}
	}
	return -1;
}

TEST(vidrules_optimize_result_changes)
{
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	char l[4][VIDOPTRES_LINELEN];
	const int n = VidRules_PresetNum();
	const int ao = row_of("r_rt_ao"), fx = row_of("r_metalfx"), scale = row_of("r_metalfx_scale");
	const int aos = row_of("r_rt_ao_scale"), rays = row_of("r_rt_ao_rays");

	T_REQUIRE(n <= RTPRESET_MAXROWS && ao >= 0 && fx >= 0 && scale >= 0 && aos >= 0 && rays >= 0);
	for (int i = 0; i < n; i++)
	{
		b[i] = a[i] = "1";
	}

	/* nothing differs; the same number written another way is no change */
	b[scale] = "0.5";
	a[scale] = "0.50";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 4), 0);

	/* a switch, a choice row and a value, each with its menu name, in row order */
	a[ao] = "0";
	b[fx] = "0";
	a[fx] = "2";
	a[scale] = "0.75";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 4), 3);
	T_EQ_STR(l[0], "ambient occlusion: on -> off");
	T_EQ_STR(l[1], "MetalFX scaler: off -> temporal");
	T_EQ_STR(l[2], "3D resolution: 1/2 -> 3/4");

	/* the AO scale and rays rows name their steps as their menus do */
	b[aos] = "1";
	a[aos] = "0.33";
	b[rays] = "2";
	a[rays] = "1";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 4), 5);
	T_EQ_STR(l[0], "ambient occlusion: on -> off");
	T_EQ_STR(l[1], "AO size: full -> 1/3");
	T_EQ_STR(l[2], "AO rays: 2 rays -> 1 ray");

	/* counted past max, written up to it; text that is no number compares as text */
	l[1][0] = '\0';
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 1), 5);
	T_EQ_STR(l[1], "");
	a[ao] = "1";
	b[scale] = "x";
	a[scale] = "x";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 4), 3);
	a[scale] = "y";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 4), 4);
	T_EQ_STR(l[3], "3D resolution: x -> y");
}

TEST(vidrules_optimize_result_choices)
{
	vidoptres_in_t in = res_in(VIDOPTRES_MET);

	T_EQ_STR(VidRules_OptimizeChoiceLabel(VIDOPTRES_KEEP), "keep the result");
	T_EQ_STR(VidRules_OptimizeChoiceLabel(VIDOPTRES_FLIP), "flip before / after");
	T_EQ_STR(VidRules_OptimizeChoiceLabel(VIDOPTRES_CANCEL), "cancel the run");
	T_EQ_STR(VidRules_OptimizeChoiceLabel(VIDOPTRES_BACK), "go back");
	T_CHECK(VidRules_OptimizeChoiceLabel(VIDOPTRES_NCHOICES) == NULL);
	T_CHECK(VidRules_OptimizeChoiceLabel(-1) == NULL);

	/* a result to choose on: keep, flip and back live, cancel not */
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 1);
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_FLIP, &in).enabled, 1);
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_BACK, &in).enabled, 1);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_BACK, &in).text, "puts back the settings before the run");
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_CANCEL, &in).enabled, 0);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_CANCEL, &in).text, "no run is on");
	in.outcome = VIDOPTRES_NOTMET;
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 1);

	/* nothing to change: nothing to keep or flip */
	in.nchanges = 0;
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 0);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_FLIP, &in).text, "nothing to change");

	/* kept: done; back only closes */
	in = res_in(VIDOPTRES_MET);
	in.kept = 1;
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 0);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).text, "kept; undo: load set before-optimize");
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_FLIP, &in).enabled, 0);
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_BACK, &in).enabled, 1);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_BACK, &in).text, "closes this screen");

	/* failed, cancelled or none: nothing to keep */
	for (int o = VIDOPTRES_NONE; o <= VIDOPTRES_CANCELLED; o++)
	{
		if (o == VIDOPTRES_FAILED || o == VIDOPTRES_CANCELLED || o == VIDOPTRES_NONE)
		{
			in = res_in(o);
			T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 0);
			T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).text, "no result to keep");
			T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_FLIP, &in).enabled, 0);
			T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_BACK, &in).enabled, 1);
		}
	}

	/* a run on: cancel live, keep and flip greyed */
	in = res_in(VIDOPTRES_RUNNING);
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_CANCEL, &in).enabled, 1);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_CANCEL, &in).text, "stops the run; nothing changes");
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).enabled, 0);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_KEEP, &in).text, "a run is on");
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_BACK, &in).enabled, 1);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_BACK, &in).text, "back to the run");

	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_NCHOICES, &in).enabled, 0);
	in = res_in(VIDOPTRES_MET);
	T_EQ_STR(VidRules_OptimizeChoice(VIDOPTRES_NCHOICES, &in).text, "not an item of this screen");
	T_EQ_STR(VidRules_OptimizeChoice(-1, &in).text, "not an item of this screen");
	T_EQ_INT(VidRules_OptimizeChoice(VIDOPTRES_KEEP, NULL).enabled, 0);
}

/* TASK332: review opens the last run's result screen, also once its result is off B (a run ended, failed or cancelled) */
TEST(vidrules_optimize_review_opens_the_last_result)
{
	vidopt_in_t in = opt_caps();

	in.have_ended = 1;
	T_EQ_INT(opt(VIDOPT_REVIEW, "metal", &in).enabled, 1);
	T_EQ_STR(opt(VIDOPT_REVIEW, "metal", &in).text, "what the last run found; keep it there");
	T_EQ_INT(opt(VIDOPT_SAVE, "metal", &in).enabled, 0);   /* there is no result to save */
	in.running = 1;
	T_EQ_INT(opt(VIDOPT_REVIEW, "metal", &in).enabled, 0);
}

/* TASK332: a choice row's value past its steps is shown as it is */
TEST(vidrules_optimize_result_change_past_the_steps)
{
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	char l[2][VIDOPTRES_LINELEN];
	const int n = VidRules_PresetNum();
	const int fx = row_of("r_metalfx");

	T_REQUIRE(n <= RTPRESET_MAXROWS && fx >= 0);
	for (int i = 0; i < n; i++)
	{
		b[i] = a[i] = "1";
	}
	b[fx] = "4";
	a[fx] = "-1";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 2), 1);
	T_EQ_STR(l[0], "MetalFX scaler: 4 -> -1");
}

/* TASK332 review: the MetalFX rows read as the Video options menu names them; a scale off its steps as a number */
TEST(vidrules_optimize_result_video_menu_names)
{
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	char l[2][VIDOPTRES_LINELEN];
	const int n = VidRules_PresetNum();
	const int fx = row_of("r_metalfx"), scale = row_of("r_metalfx_scale");

	T_REQUIRE(n <= RTPRESET_MAXROWS && fx >= 0 && scale >= 0);
	for (int i = 0; i < n; i++)
	{
		b[i] = a[i] = "1";
	}
	b[fx] = "3";
	b[scale] = "0";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 2), 2);
	T_EQ_STR(l[0], "MetalFX scaler: denoised -> spatial");
	T_EQ_STR(l[1], "3D resolution: auto -> full");
	b[scale] = "0.6";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 2), 2);
	T_EQ_STR(l[1], "3D resolution: 0.60 -> full");
	for (int i = 0; i < VidRules_NumScales(); i++)
	{
		T_CHECK(VidRules_ScaleName(i) != NULL);
	}
	T_CHECK(VidRules_ScaleName(VidRules_NumScales()) == NULL);
	T_EQ_STR(VidRules_ScalerName(3), "denoised");
	T_CHECK(VidRules_ScalerName(4) == NULL);
}

/* TASK332 review: a value too large for an int is shown as it is, not converted (undefined) */
TEST(vidrules_optimize_result_huge_value)
{
	const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
	char l[2][VIDOPTRES_LINELEN];
	const int n = VidRules_PresetNum();
	const int rays = row_of("r_rt_ao_rays");

	T_REQUIRE(n <= RTPRESET_MAXROWS && rays >= 0);
	for (int i = 0; i < n; i++)
	{
		b[i] = a[i] = "1";
	}
	b[rays] = "1e30";
	a[rays] = "-1e30";
	T_EQ_INT(VidRules_OptimizeChanges(b, a, n, l, 2), 1);
	T_EQ_STR(l[0], "AO rays: 1e30 -> -1e30");
}

/* TASK332 review: a failed run that saved its closest result says so, with the preset's name */
TEST(vidrules_optimize_result_text_failed_saved)
{
	char l[VIDOPTRES_LINES][VIDOPTRES_LINELEN];
	vidoptres_in_t in = res_in(VIDOPTRES_FAILED);

	in.why = "the time cap ended it";
	in.saved = "optimized";
	T_EQ_INT(res_text(&in, l), 4);
	T_EQ_STR(l[1], "the time cap ended it");
	T_EQ_STR(l[2], "the closest is saved as set optimized");
	T_EQ_STR(l[3], "your settings are as they were");
}

/* TASK354: the graphics presets. The row of cvar, -1 when the table has none */
static int
gfx_row(const char *cvar)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		if (!strcmp(VidRules_GfxRow(i)->cvar, cvar))
		{
			return i;
		}
	}
	return -1;
}

/* a row of a table in a document: the first text in backticks of each cell, "" for none */
#define GFX_DOCROWS 32
#define GFX_DOCCELLS 5
typedef struct
{
	char cell[GFX_DOCCELLS][32];
	int restart;
} gfx_docrow_t;

/* the text between the first two backticks of the cell that starts at s, "" for none; the next cell, or NULL */
static const char *
gfx_doc_cell(const char *s, char *out, size_t len)
{
	const char *end = strchr(s, '|');
	const char *a = strchr(s, '`');
	const char *b = a ? strchr(a + 1, '`') : NULL;

	out[0] = '\0';
	if (end && b && b < end)
	{
		snprintf(out, len, "%.*s", (int)(b - a - 1), a + 1);
	}
	return end ? end + 1 : NULL;
}

/* the tables with that heading row in the document at path; the rows of the last one */
static int
gfx_doc_tables(const char *path, const char *heading, gfx_docrow_t *rows, int *n)
{
	char line[1024];
	int tables = 0, in = 0;
	FILE *f = fopen(path, "r");

	T_CHECK(f != NULL);
	*n = 0;
	while (f && fgets(line, sizeof(line), f))
	{
		const char *s = line + strspn(line, " ");

		if (strstr(s, heading))
		{
			tables++;
			in = 1;
			*n = 0;
		}
		else if (*s != '|')
		{
			in = 0;
		}
		else if (in && !strstr(s, "| --- |") && *n < GFX_DOCROWS)
		{
			gfx_docrow_t *r = &rows[(*n)++];
			const char *c = s + 1;

			r->restart = strstr(s, "` (restart) |") != NULL;
			for (int k = 0; k < GFX_DOCCELLS; k++)
			{
				r->cell[k][0] = '\0';
				c = c ? gfx_doc_cell(c, r->cell[k], sizeof(r->cell[k])) : NULL;
			}
		}
	}
	if (f)
	{
		fclose(f);
	}
	return tables;
}

static int
gfx_num_looks(void)
{
	int n = 0;

	while (VidRules_GfxLook(n))
	{
		n++;
	}
	return n;
}

/* the document holds the looks, in their order, and what every preset sets, each table once, and they are the code's */
TEST(vidrules_gfx_presets_are_the_documented_table)
{
	static gfx_docrow_t want[GFX_DOCROWS];
	const int looks = gfx_num_looks();
	int n = 0, effects = 0;

	T_EQ_INT(gfx_doc_tables("doc/040_cvarlist.md",
			"| The 3D view | `r_presentation` (restart) | `r_metalfx` | `r_metalfx_scale` |", want, &n), 1);
	T_EQ_INT(n, looks);
	for (int k = 0; k < n; k++)
	{
		T_EQ_STR(VidRules_GfxValue(k, gfx_row("r_presentation"), VIDMFX_ALL, 0), want[k].cell[1]);
		T_EQ_STR(VidRules_GfxValue(k, gfx_row("r_metalfx"), VIDMFX_ALL, 0), want[k].cell[2]);
		T_EQ_STR(VidRules_GfxValue(k, gfx_row("r_metalfx_scale"), VIDMFX_ALL, 0), want[k].cell[3]);
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *v = VidRules_GfxValue(k, i, VIDMFX_ALL, 0);

			/* the gun shadow is off in every preset (below) */
			if (VidRules_GfxRow(i)->effect && i != gfx_row("r_rt_gunshadow"))
			{
				T_EQ_STR(v ? v : "", want[k].cell[4]);
				effects++;
			}
		}
	}
	T_EQ_INT(effects, 4 * looks);

	T_EQ_INT(gfx_doc_tables("doc/040_cvarlist.md", "| Setting | Every preset |", want, &n), 1);
	T_EQ_INT(n, VidRules_GfxNum() - 8);	/* the look's three and four switches, and r_hdr, the preset's */
	for (int k = 0; k < n; k++)
	{
		const int i = gfx_row(want[k].cell[0]);

		T_REQUIRE(i >= 0);
		T_EQ_INT(VidRules_GfxRow(i)->restart, want[k].restart);
		for (int l = 0; l < looks; l++)
		{
			const char *v = VidRules_GfxValue(l, i, VIDMFX_ALL, 0);

			/* Stock leaves the denoiser alone */
			T_EQ_STR(v ? v : "", (!strcmp(want[k].cell[0], "r_rt_denoiser") && l == looks - 1) ? "" : want[k].cell[1]);
		}
	}

	T_EQ_INT(gfx_doc_tables("doc/040_cvarlist.md", "| Preset | `r_hdr` where the display can show it | elsewhere |", want, &n), 1);
	T_EQ_INT(n, VIDGFX_COUNT);
	for (int p = 0; p < n; p++)
	{
		T_EQ_STR(want[p].cell[0], VidRules_GfxName(p));
		T_EQ_STR(want[p].cell[1], (p == VIDGFX_QUALITY) ? "1" : "0");
		T_EQ_STR(want[p].cell[2], "0");
	}
	T_CHECK(!VidRules_GfxRow(gfx_row("r_hdr"))->restart);
	T_CHECK(VidRules_GfxRow(gfx_row("r_presentation"))->restart);
	T_CHECK(!VidRules_GfxRow(gfx_row("r_metalfx"))->restart && !VidRules_GfxRow(gfx_row("r_metalfx_scale"))->restart);
	T_CHECK(VidRules_GfxRow(-1) == NULL && VidRules_GfxRow(VidRules_GfxNum()) == NULL);
	T_CHECK(VidRules_GfxLook(-1) == NULL);
	T_CHECK(VidRules_GfxValue(-1, gfx_row("r_md5"), VIDMFX_ALL, 0) == NULL);
	T_CHECK(VidRules_GfxValue(looks, gfx_row("r_md5"), VIDMFX_ALL, 0) == NULL);
	T_EQ_STR(VidRules_GfxName(VIDGFX_PERFORMANCE), "Performance");
	T_EQ_STR(VidRules_GfxName(VIDGFX_BALANCED), "Balanced");
	T_EQ_STR(VidRules_GfxName(VIDGFX_QUALITY), "Quality");
	T_EQ_STR(VidRules_GfxName(VIDGFX_CUSTOM), "Custom");
	T_CHECK(VidRules_GfxName(VIDGFX_CUSTOM + 1) == NULL);
}

/* TASK374: the list goes from the best look to the plainest: Ray traced, Enhanced, Stock, and in each the larger drawn
   size first, with a scaler only below the full one; the last look is Stock at full size */
TEST(vidrules_gfx_looks_are_in_order)
{
	static const int rank[] = { 0, 1, -1, 2 };	/* by r_presentation; Retro is no preset's */
	const int looks = gfx_num_looks();

	for (int l = 0; l < looks; l++)
	{
		const vidgfx_look_t *k = VidRules_GfxLook(l), *up = VidRules_GfxLook(l - 1);
		const int now = rank[atoi(k->presentation)];

		T_CHECK(now >= 0);
		T_EQ_INT(k->metalfx, atof(k->scale) < 1 ? 2 : 0);
		T_CHECK(atof(k->scale) >= 0.5 && atof(k->scale) <= 1);
		T_CHECK(k->fixed >= 0 && k->fixed < k->ms);
		T_CHECK(k->guess >= k->fixed && k->guess < k->ms && k->hdr > 0);
		if (up)
		{
			const int was = rank[atoi(up->presentation)];

			T_CHECK(now < was || (now == was && atof(k->scale) < atof(up->scale) && k->ms < up->ms));
		}
	}
	T_EQ_STR(VidRules_GfxLook(looks - 1)->presentation, "0");
	T_EQ_STR(VidRules_GfxLook(looks - 1)->scale, "1");
}

/* look l as "<presentation> <scale>" */
static const char *
gfx_look_text(int l)
{
	static char text[32];

	snprintf(text, sizeof(text), "%s %s", VidRules_GfxLook(l)->presentation, VidRules_GfxLook(l)->scale);
	return text;
}

/* the look of preset p on that GPU, at an output of w x h: by a speed, and by the table's own */
static int
gfx_fit_at(const char *gpu, float speed, int p, int w, int h)
{
	return VidRules_GfxFit(p, speed, VidRules_GfxTraced(gpu), w, h, 1, VIDMFX_ALL);
}

static int
gfx_fit(const char *gpu, int p, int w, int h)
{
	return gfx_fit_at(gpu, VidRules_GfxSpeed(gpu), p, w, h);
}

/* TASK404: r_gpu on an iPad Pro with M4 and on an iPhone 15 Pro Max: the name has " GPU" at its end there, which a Mac's
   has not */
#define GFX_IPAD_GPU "9 Apple M4 GPU"
#define GFX_IPHONE_GPU "9 Apple A17 Pro GPU"

/* TASK374: the numbers as they stand: the M6 at two sizes, a GPU that is not measured, the M1 Max (TASK401), and the two
   devices of TASK404, the first row of each of the three at the size where it was measured */
TEST(vidrules_gfx_fits_the_measured_gpu)
{
	static const struct { const char *gpu; int w, h; const char *look[VIDGFX_COUNT]; } rows[] = {
		{ "11 Apple M6", 5120, 2880, { "0 1", "1 0.5", "1 1" } },
		{ "11 Apple M6", 2560, 1440, { "1 1", "1 1", "3 0.5" } },
		{ "11 Another", 5120, 2880, { "0 1", "0 1", "0 1" } },
		{ "11 Another", 2560, 1440, { "0 1", "0 1", "1 0.5" } },
		{ "11 Another", 1920, 1080, { "0 1", "0 1", "1 0.75" } },
		{ "8 Another", 2560, 1440, { "0 1", "0 1", "0 1" } },
		{ "7 Apple M1 Max", 3456, 2234, { "0 1", "1 0.5", "1 1" } },
		{ "7 Apple M1 Max", 5120, 2880, { "0 1", "0 1", "0 1" } },
		{ "7 Apple M1 Max", 3840, 2160, { "0 1", "0 1", "1 0.75" } },
		{ "7 Apple M1 Max", 2560, 1440, { "1 0.5", "1 1", "1 1" } },
		{ "7 Apple M1 Max", 1920, 1080, { "1 0.75", "1 1", "1 1" } },
		{ "7 Apple M1 Max", 1280, 720, { "1 1", "1 1", "3 0.5" } },
		{ GFX_IPAD_GPU, 2384, 1610, { "0 1", "1 0.6667", "1 1" } },	/* 11 inches */
		{ GFX_IPAD_GPU, 2716, 2006, { "0 1", "1 0.5", "1 1" } },	/* 13 inches */
		{ GFX_IPAD_GPU, 2752, 2064, { "0 1", "1 0.5", "1 0.75" } },	/* and its whole panel */
		{ GFX_IPHONE_GPU, 2442, 1230, { "0 1", "0 1", "0 1" } },	/* iPhone 15 Pro Max */
		{ GFX_IPHONE_GPU, 2202, 1119, { "0 1", "0 1", "1 0.5" } },	/* iPhone 15 Pro */
	};

	for (int k = 0; k < (int)(sizeof(rows) / sizeof(rows[0])); k++)
	{
		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			T_EQ_STR(gfx_look_text(gfx_fit(rows[k].gpu, p, rows[k].w, rows[k].h)), rows[k].look[p]);
		}
	}
	/* the frame is not made yet: the size that was measured */
	T_EQ_INT(VidRules_GfxFit(VIDGFX_QUALITY, 1, 1, 0, 0, 1, VIDMFX_ALL),
		VidRules_GfxFit(VIDGFX_QUALITY, 1, 1, VIDGFX_REF_W, VIDGFX_REF_H, 1, VIDMFX_ALL));
	T_EQ_INT(VidRules_GfxTarget(VIDGFX_PERFORMANCE), 120);
	T_EQ_INT(VidRules_GfxTarget(VIDGFX_BALANCED), 60);
	T_EQ_INT(VidRules_GfxTarget(VIDGFX_QUALITY), 30);

	/* the name whole, and no GPU faster for being unknown; a guess is below 0 (FIX536) */
	T_CHECK(VidRules_GfxSpeed("11 Apple M6") == 1.0f);
	T_CHECK(VidRules_GfxSpeed("11 Apple M6 Pro") == VidRules_GfxSpeed("9 Another"));
	T_CHECK(VidRules_GfxSpeed("7 Apple M1") == VidRules_GfxSpeed("8 Another") &&
		VidRules_GfxSpeed("7 Apple M1 Ultra") == VidRules_GfxSpeed("8 Another"));
	/* the iPad's M4 and a Mac's do not take each other's row (TASK404) */
	T_CHECK(VidRules_GfxSpeed(GFX_IPAD_GPU) > 0.0f && !VidRules_GfxGuessed(GFX_IPAD_GPU));
	T_CHECK(VidRules_GfxSpeed("9 Apple M4") == VidRules_GfxSpeed("9 Another") && VidRules_GfxGuessed("9 Apple M4"));
	T_CHECK(VidRules_GfxTraced("9 Apple M4") == 1.0f && VidRules_GfxTraced(GFX_IPAD_GPU) < 1.0f);
	T_CHECK(VidRules_GfxSpeed("9 Another") > -1.0f && VidRules_GfxSpeed("8 Another") > VidRules_GfxSpeed("9 Another"));
	T_CHECK(VidRules_GfxSpeed("") == VidRules_GfxSpeed("8 Another") && VidRules_GfxSpeed("") < 0.0f);
	T_CHECK(VidRules_GfxSpeed(NULL) == VidRules_GfxSpeed("") && VidRules_GfxSpeed("11") == VidRules_GfxSpeed("9 x"));
}

/*
 * FIX536: what was measured on an Apple M6, full screen, demo1.dm2, the
 * median of three runs (docs/runbook/TASK374.md): the frames a second of
 * each look at the two sizes, 0 where nobody has measured, and with HDR at
 * the large one; and the GPU's time for a frame in "optimize speed".
 * The code's own copy is gfx_looks in vidrules.c.
 */
#define GFX_SMALL_W 2560
#define GFX_SMALL_H 1440
static const struct { const char *look; double large, small, hdr; } gfx_m6[] = {
	{ "3 1", 2.5, 0, 0 },
	{ "3 0.75", 4.4, 17.4, 0 },
	{ "3 0.6667", 5.5, 0, 0 },
	{ "3 0.5", 9.6, 36.8, 0 },
	{ "1 1", 34.0, 131.8, 31.7 },
	{ "1 0.75", 39.6, 0, 34.4 },
	{ "1 0.6667", 46, 0, 0 },
	{ "1 0.5", 65, 0, 0 },
	{ "0 1", 1525, 0, 0 },
};
static const struct { int w, h; double ms; } gfx_m6_speed[] = {
	{ 5120, 2880, 15.23 }, { 5120, 2880, 15.04 }, { 5120, 2880, 14.96 },
	{ 5120, 2880, 14.95 }, { 5120, 2880, 15.01 }, { 5120, 2880, 15.53 },	/* the commit before */
	{ GFX_SMALL_W, GFX_SMALL_H, 3.77 },
};

/* FIX536: the speed that "optimize speed" works out on an M6 is about 1 at a small output as at a large one */
TEST(vidrules_gfx_speed_of_the_m6_is_one_at_both_sizes)
{
	for (int k = 0; k < (int)(sizeof(gfx_m6_speed) / sizeof(gfx_m6_speed[0])); k++)
	{
		const double v = VidRules_GfxMeasured(300, 300 * gfx_m6_speed[k].ms, gfx_m6_speed[k].w, gfx_m6_speed[k].h);

		if (!(v > 0.85 && v < 1.2))
		{
			t_fail(__FILE__, __LINE__, "%dx%d, %.2f ms: a speed of %.2f", gfx_m6_speed[k].w, gfx_m6_speed[k].h, gfx_m6_speed[k].ms, v);
		}
	}
}

/* FIX536: the look of each preset on an M6, at both sizes, without a measured speed and with each that was measured at
   that size, has a measured rate that meets the target; Quality with HDR on, where that was measured */
TEST(vidrules_gfx_presets_hold_their_rate_on_the_m6)
{
	for (int k = 0; k < 2 * (int)(sizeof(gfx_m6_speed) / sizeof(gfx_m6_speed[0])); k++)
	{
		const int w = gfx_m6_speed[k / 2].w, h = gfx_m6_speed[k / 2].h, large = w == VIDGFX_REF_W;
		const float speed = (k & 1) ? (float)VidRules_GfxMeasured(300, 300 * gfx_m6_speed[k / 2].ms, w, h) :
			VidRules_GfxSpeed("11 Apple M6");

		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			const int look = VidRules_GfxFit(p, speed, 1, w, h, 1, VIDMFX_ALL);
			double fps;

			T_EQ_STR(gfx_look_text(look), gfx_m6[look].look);
			/* a smaller output is never the slower one, so the large one's rate holds where there is no other */
			fps = (large && p == VIDGFX_QUALITY) ? gfx_m6[look].hdr :
				(large || gfx_m6[look].small <= 0) ? gfx_m6[look].large : gfx_m6[look].small;
			if (fps < VidRules_GfxTarget(p))
			{
				t_fail(__FILE__, __LINE__, "%s at %dx%d, speed %.2f: look %s has %.1f fps for %d", VidRules_GfxName(p), w, h, speed,
					gfx_look_text(look), fps, VidRules_GfxTarget(p));
			}
		}
	}
}

/* FIX536: the times that the fit goes by are the measured ones, at both sizes and with HDR, within 1 percent (0.7 for
   Stock, whose time has two digits) */
TEST(vidrules_gfx_times_are_the_measured_ones)
{
	T_EQ_INT(gfx_num_looks(), sizeof(gfx_m6) / sizeof(gfx_m6[0]));
	for (int l = 0; l < gfx_num_looks(); l++)
	{
		const struct { double fps; int w, h, hdr; } at[] = { { gfx_m6[l].large, VIDGFX_REF_W, VIDGFX_REF_H, 0 },
			{ gfx_m6[l].small, GFX_SMALL_W, GFX_SMALL_H, 0 }, { gfx_m6[l].hdr, VIDGFX_REF_W, VIDGFX_REF_H, 1 } };

		for (int k = 0; k < 3; k++)
		{
			const double ms = VidRules_GfxTime(l, 1, at[k].w, at[k].h, at[k].hdr);

			if (at[k].fps > 0 && fabs(ms * at[k].fps / 1000 - 1) > 0.01)
			{
				t_fail(__FILE__, __LINE__, "look %s at %dx%d, hdr %d: %.2f ms expected, %.2f measured", gfx_m6[l].look, at[k].w,
					at[k].h, at[k].hdr, ms, 1000 / at[k].fps);
			}
		}
	}
}

/*
 * What was measured on the other GPUs that have a row, full screen, HDR off:
 * the frames a second of the looks of the list, and of one Ray traced look
 * at the share of the width that it was drawn at. An Apple M1 Max, the median
 * of three runs (docs/runbook/TASK401.md); an iPad Pro with M4 and an iPhone
 * 15 Pro Max, one run each (docs/runbook/TASK404.md). Stock ran at the
 * display's own rate on those two, which says nothing of the GPU, so it is
 * left out. cool is Enhanced at 1/2 in the first minutes, which is what
 * "measure speed" times: the iPhone had 35.1 of 58.9 left after twenty.
 */
typedef struct
{
	const char *gpu;
	int w, h, timed;
	struct { const char *look; double fps; } looks[5];
	double scale, traced, cool;
} gfx_timed_t;
static const gfx_timed_t gfx_m1 = { "7 Apple M1 Max", 3456, 2234, 5,
	{ { "1 1", 33.4 }, { "1 0.75", 45.1 }, { "1 0.6667", 54.0 }, { "1 0.5", 81.4 }, { "0 1", 3406 } }, 0.34, 12.7, 81.4 };
static const gfx_timed_t gfx_ipad = { GFX_IPAD_GPU, 2384, 1610, 4,
	{ { "1 1", 46.6 }, { "1 0.75", 59.8 }, { "1 0.6667", 71.8 }, { "1 0.5", 103.9 } }, 0.5, 13.3, 104.2 };
static const gfx_timed_t gfx_iphone = { GFX_IPHONE_GPU, 2442, 1230, 4,
	{ { "1 1", 18.2 }, { "1 0.75", 18.5 }, { "1 0.6667", 24.8 }, { "1 0.5", 35.1 } }, 0.5, 5.5, 58.9 };

/* the speed that the presets go by after "measure speed" on that device, still cool */
static float
gfx_kept(const gfx_timed_t *t)
{
	char text[VIDGFX_SPEED_LEN];

	T_CHECK(VidRules_GfxSpeedText(VidRules_GfxMeasured(300, 300 * 1000 / t->cool, t->w, t->h), t->gpu, text, sizeof(text)));
	return (float)VidRules_GfxSpeedKept(text, t->gpu);
}

/* no look that was timed on t is taken for faster than it was */
static void
gfx_no_look_is_taken_for_faster(const gfx_timed_t *t)
{
	const float speed = VidRules_GfxSpeed(t->gpu);
	int timed = 0;

	T_REQUIRE(speed > 0);	/* measured, no guess */
	for (int n = 0; n < gfx_num_looks() * t->timed; n++)
	{
		const int l = n / t->timed, k = n % t->timed;
		const double ms = VidRules_GfxTime(l, speed, t->w, t->h, 0);

		if (strcmp(gfx_look_text(l), t->looks[k].look))
		{
			continue;
		}
		timed++;
		if (ms < 1000 / t->looks[k].fps)
		{
			t_fail(__FILE__, __LINE__, "%s, look %s: %.2f ms expected, %.2f measured", t->gpu, t->looks[k].look, ms,
				1000 / t->looks[k].fps);
		}
	}
	T_EQ_INT(timed, t->timed);
}

/* at the size where t was timed each preset has, by that speed, a look that was timed and holds the target, Quality with the
   table's own allowance for HDR, which was not measured there; or Stock, the last answer. Returns how many are not Stock */
static int
gfx_presets_hold_their_rate(const gfx_timed_t *t, float speed)
{
	int held = 0;

	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		const int l = gfx_fit_at(t->gpu, speed, p, t->w, t->h);
		const double hdr = (p != VIDGFX_QUALITY) ? 0 :
			VidRules_GfxTime(l, speed, t->w, t->h, 1) - VidRules_GfxTime(l, speed, t->w, t->h, 0);
		double fps = 0;

		if (l == gfx_num_looks() - 1)
		{
			continue;
		}
		for (int k = 0; k < t->timed; k++)
		{
			fps = strcmp(gfx_look_text(l), t->looks[k].look) ? fps : t->looks[k].fps;
		}
		held++;
		if (!(fps > 0) || 1000 / fps + hdr > 1000.0 / VidRules_GfxTarget(p))
		{
			t_fail(__FILE__, __LINE__, "%s on %s, speed %.3f: look %s has %.1f fps, and %.1f ms for HDR", VidRules_GfxName(p), t->gpu,
				speed, gfx_look_text(l), fps, hdr);
		}
	}
	return held;
}

/* where a preset has a Ray traced look on t, the one Ray traced look that was timed there says that it holds the target:
   that time for the pixels that the look draws, times slower, with the table's own allowance for HDR. At every 1024 pixels
   up to 7680x4320, by the table's speed and by the one after "measure speed" */
static void
gfx_ray_traced_holds_its_rate(const gfx_timed_t *t, double slower)
{
	const double pixel = slower * 1000 / t->traced / (t->scale * t->scale * t->w * t->h);
	const float speeds[] = { VidRules_GfxSpeed(t->gpu), gfx_kept(t) };
	int traced = 0, slow = 0;

	for (int n = 0; n < 2 * VIDGFX_COUNT * (7680 * 4320 / 1024); n++)
	{
		const float speed = speeds[n % 2];
		const int p = n / 2 % VIDGFX_COUNT, w = 1024, h = n / 2 / VIDGFX_COUNT + 1;
		const int l = gfx_fit_at(t->gpu, speed, p, w, h);
		const vidgfx_look_t *k = VidRules_GfxLook(l);
		const double hdr = (p != VIDGFX_QUALITY) ? 0 : VidRules_GfxTime(l, speed, w, h, 1) - VidRules_GfxTime(l, speed, w, h, 0);

		if (atoi(k->presentation) != VIDPRES_RTPRIMARY)
		{
			continue;
		}
		traced++;
		if (pixel * atof(k->scale) * atof(k->scale) * w * h + hdr > 1000.0 / VidRules_GfxTarget(p) && !slow++)
		{
			t_fail(__FILE__, __LINE__, "%s on %s at %d pixels, speed %.3f: look %s takes %.1f ms", VidRules_GfxName(p), t->gpu, w * h,
				speed, gfx_look_text(l), pixel * atof(k->scale) * atof(k->scale) * w * h + hdr);
		}
	}
	T_EQ_INT(slow, 0);
	T_CHECK(traced > 0);
}

/* TASK401: the presets on the M1 Max against what was measured there; Stock too, which ran without display sync */
TEST(vidrules_gfx_presets_hold_their_rate_on_the_m1_max)
{
	gfx_no_look_is_taken_for_faster(&gfx_m1);
	T_EQ_INT(gfx_presets_hold_their_rate(&gfx_m1, VidRules_GfxSpeed(gfx_m1.gpu)), 2);
	T_EQ_STR(gfx_look_text(gfx_fit(gfx_m1.gpu, VIDGFX_PERFORMANCE, gfx_m1.w, gfx_m1.h)), gfx_m1.looks[4].look);
	T_CHECK(gfx_m1.looks[4].fps >= VidRules_GfxTarget(VIDGFX_PERFORMANCE));
}

TEST(vidrules_gfx_ray_traced_holds_its_rate_on_the_m1_max)
{
	gfx_ray_traced_holds_its_rate(&gfx_m1, 1);
}

/* TASK404: the iPad Pro with M4: Balanced and Quality have an Enhanced look, and each holds its rate */
TEST(vidrules_gfx_presets_hold_their_rate_on_the_ipad)
{
	gfx_no_look_is_taken_for_faster(&gfx_ipad);
	T_EQ_INT(gfx_presets_hold_their_rate(&gfx_ipad, VidRules_GfxSpeed(gfx_ipad.gpu)), 2);
	gfx_ray_traced_holds_its_rate(&gfx_ipad, 1);
	/* it kept its speed, so one that "measure speed" took counts whole */
	T_CHECK(gfx_kept(&gfx_ipad) > VidRules_GfxSpeed(gfx_ipad.gpu));
}

/* TASK404: the iPhone, warm: no preset has a look that was measured below its target, by the table and by a speed that was
   measured while the phone was cool, which alone would give Quality one of 24.8 frames a second. A lower speed counts as it
   is. The Ray traced look was not timed warm: it is taken to lose what Enhanced at 1/2 lost */
TEST(vidrules_gfx_presets_hold_their_rate_on_the_warm_iphone)
{
	const gfx_timed_t *t = &gfx_iphone;
	const float speed = VidRules_GfxSpeed(t->gpu), kept = gfx_kept(t);
	const float cool = (float)VidRules_GfxMeasured(300, 300 * 1000 / t->cool, t->w, t->h);

	gfx_no_look_is_taken_for_faster(t);
	T_EQ_STR(gfx_look_text(gfx_fit_at(t->gpu, cool, VIDGFX_QUALITY, t->w, t->h)), "1 0.6667");
	T_CHECK(kept == speed);
	T_EQ_INT(gfx_presets_hold_their_rate(t, speed), 0);
	T_EQ_INT(gfx_presets_hold_their_rate(t, kept), 0);
	T_CHECK(VidRules_GfxSpeedKept("0.090000 v2 " GFX_IPHONE_GPU, GFX_IPHONE_GPU) == 0.09);
	gfx_ray_traced_holds_its_rate(t, t->cool / t->looks[3].fps);
}

/* the sizes that the fit is held at */
static const int gfx_sizes[][2] = { { 1, 1 }, { 320, 240 }, { 1280, 720 }, { 1920, 1080 }, { 1098, 2334 }, { 2560, 1440 },
	{ 3840, 2160 }, { 5120, 2880 }, { 6016, 3384 }, { 7680, 4320 }, { 32767, 32767 } };

/* FIX536: on a GPU whose speed is a guess no preset has a heavier look than it had by the table of TASK374, which is
   kept here as it was, at any size */
TEST(vidrules_gfx_a_guess_gives_no_heavier_look_than_before)
{
	static const double was[][2] = { { 400.0, 6.6 }, { 227.3, 6.6 }, { 181.8, 6.6 }, { 104.2, 6.6 }, { 39.4, 7.4 },
		{ 25.4, 7.4 }, { 21.7, 7.4 }, { 15.4, 7.4 }, { 0.48, 0.0 } };
	static const struct { const char *gpu; double speed; } gpus[] = { { "9 Another", 1.0 / 3 }, { "11 Another", 1.0 / 3 },
		{ "8 Another", 4.0 / 27 }, { "", 4.0 / 27 } };
	enum { LISTED = sizeof(gfx_sizes) / sizeof(gfx_sizes[0]) };

	/* the sizes of the list, then every 2048 pixels up to the reference, above which both have Stock: only the number of
	   pixels counts */
	for (int n = 0; n < (LISTED + VIDGFX_REF_W * VIDGFX_REF_H / 2048) * VIDGFX_COUNT * 4; n++)
	{
		const int z = n / 4 / VIDGFX_COUNT, p = n / 4 % VIDGFX_COUNT, g = n % 4;
		const int w = (z < LISTED) ? gfx_sizes[z][0] : 2048;
		const int h = (z < LISTED) ? gfx_sizes[z][1] : z - LISTED + 1;
		const double share = (double)w * h / ((double)VIDGFX_REF_W * VIDGFX_REF_H);
		int old = 0, now;

		while (old < 8 && (was[old][1] + (was[old][0] - was[old][1]) * share) / gpus[g].speed > 1000.0 / VidRules_GfxTarget(p))
		{
			old++;
		}
		now = gfx_fit(gpus[g].gpu, p, w, h);
		if (now < old)
		{
			t_fail(__FILE__, __LINE__, "%s at %dx%d on \"%s\": %s is heavier than %s", VidRules_GfxName(p), w, h, gpus[g].gpu,
				gfx_m6[now].look, gfx_m6[old].look);
		}
	}
}

/* TASK401, TASK404: a GPU that has no row of its own keeps the looks that it had before the M1 Max, the iPad's M4 and the
   A17 Pro got theirs: a smaller chip of the same family, a Mac's M4 and other chips of a phone or an iPad too. So do the M6
   and the M1 Max. The index of the look at each size of gfx_sizes, three presets to a size; the last two rows are the two
   devices' own, to be read beside GFX_FROM_9, which they had */
#define GFX_FROM_9 "880 880 884 885 886 887 888 888 888 888 888"
#define GFX_BELOW_9 "888 888 888 888 888 888 888 888 888 888 888"
TEST(vidrules_gfx_other_gpus_keep_their_looks)
{
	static const struct { const char *gpu, *looks; } rows[] = {
		{ "11 Apple M6", "000 000 310 431 443 443 854 874 887 888 888" },
		{ "10 Another", GFX_FROM_9 }, { "9 Another", GFX_FROM_9 }, { "8 Another", GFX_BELOW_9 }, { "7 Another", GFX_BELOW_9 },
		{ "8 Apple M2 Max", GFX_BELOW_9 }, { "7 Apple M1 Ultra", GFX_BELOW_9 }, { "7 Apple M1 Pro", GFX_BELOW_9 },
		{ "7 Apple M1", GFX_BELOW_9 }, { "7 Apple M1 Max", "000 100 443 544 644 744 885 888 888 888 888" },
		{ "9 Apple M4", GFX_FROM_9 }, { "9 Apple M4 Pro", GFX_FROM_9 }, { "9 Apple M4 Max", GFX_FROM_9 },
		{ "9 Apple M3 GPU", GFX_FROM_9 }, { "10 Apple M5 GPU", GFX_FROM_9 }, { "9 Apple A17 Pro", GFX_FROM_9 },
		{ "9 Apple A18 GPU", GFX_FROM_9 }, { "9 Apple A18 Pro GPU", GFX_FROM_9 }, { "10 Apple A19 Pro GPU", GFX_FROM_9 },
		{ GFX_IPAD_GPU, "000 100 443 744 744 864 887 888 888 888 888" }, { GFX_IPHONE_GPU, "410 441 864 887 888 888 888 888 888 888 888" },
	};
	enum { SIZES = sizeof(gfx_sizes) / sizeof(gfx_sizes[0]) };

	for (int k = 0; k < (int)(sizeof(rows) / sizeof(rows[0])); k++)
	{
		char got[SIZES * (VIDGFX_COUNT + 1) + 1] = "";

		for (int n = 0; n < SIZES * VIDGFX_COUNT; n++)
		{
			const int z = n / VIDGFX_COUNT, p = n % VIDGFX_COUNT;

			snprintf(got + strlen(got), sizeof(got) - strlen(got), "%s%d", (n && !p) ? " " : "",
				gfx_fit(rows[k].gpu, p, gfx_sizes[z][0], gfx_sizes[z][1]));
		}
		T_EQ_STR(got, rows[k].looks);
	}
}

/* TASK374: over every device, speed, size and preset: a look that the device runs, within the target or the last one,
   with no better one that is; more pixels, a slower GPU or a higher target never give a better look */
TEST(vidrules_gfx_fit_is_monotone)
{
	static const float speeds[] = { 0.0f, 0.001f, 4.0f / 27.0f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f, 8.0f, 16.0f,
		64.0f };
	const int (*const sizes)[2] = gfx_sizes;
	enum { SPEEDS = sizeof(speeds) / sizeof(speeds[0]), SIZES = sizeof(gfx_sizes) / sizeof(gfx_sizes[0]) };
	const int looks = gfx_num_looks(), fx = gfx_row("r_metalfx");
	unsigned seen = 0;

	for (int d = 0; d < 2 * (VIDMFX_ALL + 1); d++)
	{
		const int avail = d & 1, mask = d >> 1;
		static int fit[SPEEDS][SIZES][VIDGFX_COUNT];

		for (int n = 0; n < SPEEDS * SIZES * VIDGFX_COUNT; n++)
		{
			const int p = n % VIDGFX_COUNT, z = n / VIDGFX_COUNT % SIZES, v = n / VIDGFX_COUNT / SIZES;
			const double most = 1000.0 / VidRules_GfxTarget(p);
			const int l = fit[v][z][p] = VidRules_GfxFit(p, speeds[v], 1, sizes[z][0], sizes[z][1], avail, mask);

			T_REQUIRE(l >= 0 && l < looks);
			seen |= 1u << l;
			/* Quality with HDR's time counted (FIX536) */
			T_CHECK(l == looks - 1 || VidRules_GfxTime(l, speeds[v], sizes[z][0], sizes[z][1], p == VIDGFX_QUALITY) <= most);
			for (int k = 0; k <= l; k++)
			{
				const int runs = VidRules_PresentationMode(atoi(VidRules_GfxLook(k)->presentation), "metal", avail, mask).enabled &&
					(atof(VidRules_GfxLook(k)->scale) == 1 || atoi(VidRules_GfxValue(k, fx, mask, 0)));

				T_CHECK((k == l) ? runs : !runs ||
					VidRules_GfxTime(k, speeds[v], sizes[z][0], sizes[z][1], p == VIDGFX_QUALITY) > most);
			}
			/* the presets go from the highest target down */
			T_CHECK(p == 0 || VidRules_GfxTarget(p) < VidRules_GfxTarget(p - 1));
			T_CHECK(p == 0 || l <= fit[v][z][p - 1]);
			T_CHECK(z == 0 || (double)sizes[z][0] * sizes[z][1] < (double)sizes[z - 1][0] * sizes[z - 1][1] ||
				l >= fit[v][z - 1][p]);
			T_CHECK(v == 0 || l <= fit[v - 1][z][p]);
		}
	}
	T_EQ_INT(seen, (1 << looks) - 1);	/* no look is there for nothing */
}

/* the item's note names the target, and what the device lacks for a better look; nothing is greyed but off Metal */
TEST(vidrules_gfx_note_names_the_target)
{
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		char number[8];

		snprintf(number, sizeof(number), "%d f", VidRules_GfxTarget(p));
		for (int avail = 0; avail <= 1; avail++)
		{
			for (int mask = 0; mask <= VIDMFX_ALL; mask++)
			{
				const vidrule_t r = VidRules_GfxPreset(p, "metal", avail, mask);

				T_REQUIRE(r.enabled && r.text != NULL);
				T_CHECK(strstr(r.text, number) != NULL);
				T_EQ_INT(strstr(r.text, "no ray tracing") != NULL, !avail);
				T_EQ_INT(strstr(r.text, "no temporal scaler") != NULL, avail && mask && !(mask & VIDMFX_TEMPORAL));
				/* the menu adds when it is written, and 320 columns hold 40 letters */
				T_CHECK(strlen(r.text) + strlen("; on leaving") <= 40);
			}
		}
	}
	T_CHECK(VidRules_GfxPreset(-1, "metal", 0, VIDMFX_ALL).enabled);
	T_CHECK(VidRules_GfxPreset(-1, "metal", 1, VIDMFX_ALL).enabled);
	T_CHECK(!VidRules_GfxPreset(-1, "mylib", 1, VIDMFX_ALL).enabled);
	T_CHECK(!VidRules_GfxPreset(VIDGFX_BALANCED, "mylib", 1, VIDMFX_ALL).enabled);
}

/* the cvars holding a look's values hold it, on every GPU after the renderer's own fallback and write-back
   (rm_metalfx.c, FIX439), and no other look; one changed setting holds none */
TEST(vidrules_gfx_holds_one_look)
{
	const int looks = gfx_num_looks(), fx = gfx_row("r_metalfx");
	const char *vals[VIDGFX_ROWS];
	char buf[VIDGFX_ROWS][VIDGFX_VALUELEN];

	T_REQUIRE(VidRules_GfxNum() == VIDGFX_ROWS);
	for (int l = 0; l < looks; l++)
	{
		for (unsigned has = 0; has <= RM_FX_HAS_ALL; has++)
		{
			const int mask = has ? (int)(has | RM_FX_HAS(RM_FX_OFF)) : 0;	/* 0: not published yet */
			float asked;
			int got;

			for (int i = 0; i < VIDGFX_ROWS; i++)
			{
				const char *v = VidRules_GfxValue(l, i, mask, 0);

				/* the engine writes a whole number plainly and a fraction as %f */
				snprintf(buf[i], sizeof(buf[i]), "%s", v ? v : "7");
				if (v && strchr(v, '.'))
				{
					snprintf(buf[i], sizeof(buf[i]), "%f", atof(v));
				}
				vals[i] = buf[i];
			}
			asked = (float)atof(vals[fx]);
			got = rm_fx_supported(rm_fx_mode_of(asked), has);
			if (mask && rm_fx_writeback(asked, got, 0, NULL))
			{
				snprintf(buf[fx], sizeof(buf[fx]), "%d", got);
			}
			for (int k = 0; k < looks; k++)
			{
				T_EQ_INT(VidRules_GfxHolds(vals, k, 1, mask, 0), k == l);
			}
			for (int i = 0; i < VIDGFX_ROWS; i++)
			{
				char was[VIDGFX_VALUELEN];

				if (VidRules_GfxValue(l, i, mask, 0))
				{
					snprintf(was, sizeof(was), "%s", buf[i]);
					snprintf(buf[i], sizeof(buf[i]), "%s", (VidRules_GfxRow(i)->restart && VidRules_GfxRow(i)->value) ? "0" : "0.25");
					T_CHECK(!VidRules_GfxHolds(vals, l, 1, mask, 0));
					snprintf(buf[i], sizeof(buf[i]), "%s", was);
				}
			}
		}
	}
	T_CHECK(!VidRules_GfxHolds(vals, -1, 1, VIDMFX_ALL, 0) && !VidRules_GfxHolds(vals, looks, 1, VIDMFX_ALL, 0));
}

/* TASK385: what a preset has to do with each value, for each look with its values and with one of them changed */
TEST(vidrules_gfx_marks_what_the_preset_chose)
{
	const int looks = gfx_num_looks(), pres = gfx_row("r_presentation");
	const char *vals[VIDGFX_ROWS];
	int left = 0, decided = 0;

	for (int l = 0; l < looks; l++)
	{
		const int light = atoi(VidRules_GfxLook(l)->presentation);

		for (int older = 0; older < ((light == VIDPRES_ENHANCED) ? 2 : 1); older++)
		{
			/* r_presentation 1 of an older build: the switches that it reads as on may hold anything */
			for (int i = 0; i < VIDGFX_ROWS; i++)
			{
				const char *v = VidRules_GfxHeld(l, i, VIDMFX_ALL, VIDGFX_HDR_ANY, older ? "1" : "0");

				vals[i] = v ? v : "7";
			}
			T_EQ_STR(vals[pres], older ? "1" : (light == VIDPRES_ENHANCED) ? "0" : VidRules_GfxLook(l)->presentation);
			T_CHECK(VidRules_GfxHolds(vals, l, 1, VIDMFX_ALL, VIDGFX_HDR_ANY));
			for (int i = 0; i < VIDGFX_ROWS; i++)
			{
				const vidgfx_row_t *r = VidRules_GfxRow(i);
				const char *was = vals[i];
				const int mark = VidRules_GfxMark(vals, l, i, 1, VIDMFX_ALL, VIDGFX_HDR_ANY);
				const int own = strcmp(was, "7") != 0;	/* the look sets it */

				/* a switch that the light in force decides is the preset's, whatever the cvar has */
				T_EQ_INT(mark, own || r->effect);
				left += !mark;
				decided += mark && !own;
				/* a switch is on with any number but 0 (r_md5, r_retexturing) */
				if (r->value && r->restart)
				{
					vals[i] = "2";
					T_EQ_INT(VidRules_GfxMark(vals, l, i, 1, VIDMFX_ALL, VIDGFX_HDR_ANY), 1);
				}
				vals[i] = (r->value && r->restart) ? "0" : "0.25";
				T_EQ_INT(VidRules_GfxMark(vals, l, i, 1, VIDMFX_ALL, VIDGFX_HDR_ANY), own ? -1 : mark);
				T_EQ_INT(VidRules_GfxHolds(vals, l, 1, VIDMFX_ALL, VIDGFX_HDR_ANY), !own);
				/* on a device that traces no rays a switch shows nothing */
				T_EQ_INT(VidRules_GfxMark(vals, l, i, 0, VIDMFX_ALL, VIDGFX_HDR_ANY), !own ? mark : r->effect ? 0 : -1);
				vals[i] = was;
			}
		}
	}
	/* r_hdr as Quality left it in each, and the denoiser with Stock; four switches with each Ray traced and each older one */
	T_EQ_INT(left, looks + 4 + 1);
	T_EQ_INT(decided, 4 * (4 + 4));
	T_EQ_INT(VidRules_GfxMark(vals, 0, -1, 1, VIDMFX_ALL, 0), 0);
	T_EQ_INT(VidRules_GfxMark(vals, -1, 0, 1, VIDMFX_ALL, 0), 0);
}

/* TASK385: the line that names what was changed, each setting once, whatever cvars it has; 40 characters */
TEST(vidrules_gfx_but_for_names_the_change)
{
	char text[64];

	for (int m = 0; m < 1 << VIDGFX_ROWS; m++)
	{
		int marks[VIDGFX_ROWS], n = 0, got;

		for (int i = 0; i < VIDGFX_ROWS; i++)
		{
			int first = 1;

			marks[i] = ((m >> i) & 1) ? -1 : i % 2;
			for (int k = 0; k < i; k++)
			{
				first &= !((m >> k) & 1) || strcmp(VidRules_GfxRow(k)->label, VidRules_GfxRow(i)->label);
			}
			n += ((m >> i) & 1) && first;
		}
		snprintf(text, sizeof(text), "as it was");
		got = VidRules_GfxButFor(m % VIDGFX_COUNT, marks, text, sizeof(text));
		if (got != n || strlen(text) > VIDRULE_MAXTEXT || (m == 0) != !strcmp(text, "as it was") ||
			(n > 1) != (strstr(text, " settings") != NULL))
		{
			T_EQ_INT(got, n);
			T_EQ_STR(text, "(the line)");
			return;
		}
		if (m && !(m & (m - 1)))
		{
			char want[64];
			int i = 0;

			while (!((m >> i) & 1))
			{
				i++;
			}
			snprintf(want, sizeof(want), "%s but for: %s", VidRules_GfxName(m % VIDGFX_COUNT), VidRules_GfxRow(i)->label);
			T_EQ_STR(text, want);
		}
	}
}

/* TASK374: the save's first word names the preset and the look; an older build's names the preset alone */
TEST(vidrules_gfx_applied_word_round_trips)
{
	const int looks = gfx_num_looks();
	char word[VIDGFX_WORDLEN], text[128];
	int look, hdr;

	for (int n = 0; n < looks * VIDGFX_COUNT; n++)
	{
		/* FIX534: with HDR turned on; Quality alone does that, so in another preset's word it is none */
		T_REQUIRE(VidRules_GfxWord(n % VIDGFX_COUNT, n / VIDGFX_COUNT, 1, word, sizeof(word)));
		snprintf(text, sizeof(text), "%s r_hdr=0", word);
		T_EQ_INT(VidRules_GfxApplied(text, &look, &hdr), (n % VIDGFX_COUNT == VIDGFX_QUALITY) ? VIDGFX_QUALITY : -1);
		T_EQ_INT(look, (n % VIDGFX_COUNT == VIDGFX_QUALITY) ? n / VIDGFX_COUNT : -1);
		T_EQ_INT(hdr, n % VIDGFX_COUNT == VIDGFX_QUALITY);

		T_REQUIRE(VidRules_GfxWord(n % VIDGFX_COUNT, n / VIDGFX_COUNT, 0, word, sizeof(word)));
		T_CHECK(strchr(word, ' ') == NULL);
		snprintf(text, sizeof(text), "%s r_hdr=1", word);
		T_EQ_INT(VidRules_GfxApplied(word, &look, &hdr), n % VIDGFX_COUNT);
		T_EQ_INT(look, n / VIDGFX_COUNT);
		T_EQ_INT(VidRules_GfxApplied(text, &look, &hdr), n % VIDGFX_COUNT);
		T_EQ_INT(look, n / VIDGFX_COUNT);
		T_EQ_INT(hdr, 0);
		T_CHECK(!VidRules_GfxOlder(word) && !VidRules_GfxOlder(text));

		/* TASK385: the word of a build before it, with r_presentation's number, reads the same, and is told apart */
		snprintf(text, sizeof(text), "preset=%d:%s:%s%s r_hdr=1", n % VIDGFX_COUNT, VidRules_GfxLook(n / VIDGFX_COUNT)->presentation,
			VidRules_GfxLook(n / VIDGFX_COUNT)->scale, (n % VIDGFX_COUNT == VIDGFX_QUALITY) ? ":hdr" : "");
		T_EQ_INT(VidRules_GfxApplied(text, &look, &hdr), n % VIDGFX_COUNT);
		T_EQ_INT(look, n / VIDGFX_COUNT);
		T_EQ_INT(hdr, n % VIDGFX_COUNT == VIDGFX_QUALITY);
		T_CHECK(VidRules_GfxOlder(text));
	}
	T_CHECK(VidRules_GfxOlder("preset=2 r_hdr=1") && VidRules_GfxOlder("preset=2") && VidRules_GfxOlder("r_hdr=1"));
	T_CHECK(!VidRules_GfxOlder("") && !VidRules_GfxOlder(NULL));
	T_EQ_INT(VidRules_GfxApplied("preset=2 r_hdr=1", &look, &hdr), 2);
	T_EQ_INT(look, -1);
	T_EQ_INT(VidRules_GfxApplied("preset=1:1:0.4", &look, &hdr), -1);	/* no look of the list */
	T_EQ_INT(VidRules_GfxApplied(NULL, &look, &hdr), -1);
	T_EQ_INT(look, -1);
	T_EQ_INT(VidRules_GfxApplied("preset=2:1:0.5:hdrx", &look, &hdr), -1);
	T_EQ_INT(hdr, 0);
	T_CHECK(!VidRules_GfxWord(0, looks, 0, word, sizeof(word)) && !VidRules_GfxWord(0, 0, 0, word, 8));
}

/* FIX534: what r_hdr has to be for a preset to be in force, and that HDR runs in every look (Retro has none) */
TEST(vidrules_gfx_hdr_counts_where_it_shows)
{
	const char *vals[VIDGFX_ROWS];

	for (int n = 0; n < VIDGFX_COUNT * 4; n++)
	{
		const int p = n / 4, on = (n >> 1) & 1, display = n & 1;

		T_EQ_INT(VidRules_GfxHdr(p, on, display), (p != VIDGFX_QUALITY) ? 0 : (on && display) ? 1 : VIDGFX_HDR_ANY);
	}
	for (int l = 0; l < gfx_num_looks(); l++)
	{
		T_CHECK(VidRules_Hdr(VIDHDR_ITEM_ON, "metal", VIDPLAT_IOS, 2, (float)atof(VidRules_GfxLook(l)->presentation), 0).enabled);
		T_CHECK(VidRules_GfxValue(l, gfx_row("r_hdr"), VIDMFX_ALL, VIDGFX_HDR_ANY) == NULL);
		for (int on = 0; on < 2; on++)
		{
			T_EQ_STR(VidRules_GfxValue(l, gfx_row("r_hdr"), VIDMFX_ALL, on), on ? "1" : "0");
			for (int i = 0; i < VIDGFX_ROWS; i++)
			{
				const char *v = VidRules_GfxValue(l, i, VIDMFX_ALL, on);

				vals[i] = v ? v : "7";
			}
			T_CHECK(VidRules_GfxHolds(vals, l, 1, VIDMFX_ALL, on) && !VidRules_GfxHolds(vals, l, 1, VIDMFX_ALL, !on));
			T_CHECK(VidRules_GfxHolds(vals, l, 1, VIDMFX_ALL, VIDGFX_HDR_ANY));
		}
	}
}

/* the player's own values round-trip; a row the text lacks, or a value that is no number, reads none */
TEST(vidrules_gfx_saved_values_round_trip)
{
	const char *vals[16];
	char text[512], out[VIDGFX_VALUELEN];

	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		vals[i] = (i % 2) ? "1" : "0.5";
	}
	vals[gfx_row("r_md5")] = "";   /* not registered: kept as no value */
	T_REQUIRE(VidRules_GfxSaveText(vals, text, sizeof(text)));
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		if (i == gfx_row("r_md5"))
		{
			T_CHECK(!VidRules_GfxSavedValue(text, i, out, sizeof(out)));
			continue;
		}
		T_REQUIRE(VidRules_GfxSavedValue(text, i, out, sizeof(out)));
		T_EQ_FLT((float)atof(out), (float)atof(vals[i]));
	}
	T_CHECK(!VidRules_GfxSaveText(vals, text, 8));
	T_CHECK(!VidRules_GfxSavedValue("", 0, out, sizeof(out)));
	T_CHECK(!VidRules_GfxSavedValue(NULL, 0, out, sizeof(out)));
	T_CHECK(!VidRules_GfxSavedValue("r_presentation=3;rcon_password=x", gfx_row("r_presentation"), out, sizeof(out)));
	T_CHECK(!VidRules_GfxSavedValue("r_presentation=abc", gfx_row("r_presentation"), out, sizeof(out)));
	T_CHECK(!VidRules_GfxSavedValue("xr_presentation=3", gfx_row("r_presentation"), out, sizeof(out)));
	T_REQUIRE(VidRules_GfxSavedValue("r_hdr=1 r_presentation=3", gfx_row("r_presentation"), out, sizeof(out)));
	T_EQ_STR(out, "3");
	T_CHECK(!VidRules_GfxSavedValue("r_presentation=3", VidRules_GfxNum(), out, sizeof(out)));
}

/* TASK374: the speed out of the GPU's time for the frames of the measured look, or no result */
TEST(vidrules_gfx_speed_of_a_measurement)
{
	const vidgfx_look_t *l = VidRules_GfxLook(VIDGFX_SPEED_LOOK);
	const double ms = VidRules_GfxTime(VIDGFX_SPEED_LOOK, 1, VIDGFX_REF_W, VIDGFX_REF_H, 0);

	T_CHECK(l && !strcmp(l->presentation, "1") && !strcmp(l->scale, "0.5") && l->metalfx == 2);
	/* the table's own time is the table's own speed, at any size */
	T_CHECK(fabs(VidRules_GfxMeasured(300, 300 * ms, VIDGFX_REF_W, VIDGFX_REF_H) - 1.0) < 1e-9);
	T_CHECK(fabs(VidRules_GfxMeasured(20, 20 * VidRules_GfxTime(VIDGFX_SPEED_LOOK, 0.25f, 1206, 2622, 0), 1206, 2622) - 0.25) < 1e-9);
	/* the fewest frames, and the slowest and the fastest that count */
	T_CHECK(VidRules_GfxMeasured(VIDGFX_SPEED_FRAMES - 1, 19 * ms, VIDGFX_REF_W, VIDGFX_REF_H) == 0.0);
	T_CHECK(VidRules_GfxMeasured(0, 1, VIDGFX_REF_W, VIDGFX_REF_H) == 0.0);
	T_CHECK(VidRules_GfxMeasured(100, 100 * ms * 63.9, VIDGFX_REF_W, VIDGFX_REF_H) > 0.0);
	T_CHECK(VidRules_GfxMeasured(100, 100 * ms * 64.1, VIDGFX_REF_W, VIDGFX_REF_H) == 0.0);
	T_CHECK(VidRules_GfxMeasured(100, 100 * ms / 63.9, VIDGFX_REF_W, VIDGFX_REF_H) > 0.0);
	T_CHECK(VidRules_GfxMeasured(100, 100 * ms / 64.1, VIDGFX_REF_W, VIDGFX_REF_H) == 0.0);
	T_CHECK(VidRules_GfxMeasured(~0ul, 1, 32767, 32767) == 0.0);
	T_CHECK(VidRules_GfxMeasured(100, 0, 100, 100) == 0.0 && VidRules_GfxMeasured(100, -1, 100, 100) == 0.0);
	T_CHECK(VidRules_GfxMeasured(100, NAN, 100, 100) == 0.0 && VidRules_GfxMeasured(100, INFINITY, 100, 100) == 0.0);
	T_CHECK(VidRules_GfxMeasured(100, 100, 0, 100) == 0.0 && VidRules_GfxMeasured(100, 100, 100, -1) == 0.0);
}

/* TASK374: the measured speed as it is kept: this GPU's alone, and a number that a GPU can have */
TEST(vidrules_gfx_speed_is_kept_for_its_gpu)
{
	static const char *const none[] = { "", " ", "0.5", "0.5 ", "0.5 v2", "0.5 v2 ", " 0.5 v2 9 Apple A19",
		"0.5  v2 9 Apple A19", "0.5 v2  9 Apple A19", "0.5 v2 9 Apple A19 ", "0.5 v2 9 Apple A19 Pro", "0.5 v2 9 Apple A1",
		"0.5 v2 8 Apple A19", "-0.5 v2 9 Apple A19", "+0.5 v2 9 Apple A19", "nan v2 9 Apple A19", "inf v2 9 Apple A19",
		"0x1 v2 9 Apple A19", "1e0 v2 9 Apple A19", "0 v2 9 Apple A19", "0.0156 v2 9 Apple A19", "64.1 v2 9 Apple A19",
		"1.2.3 v2 9 Apple A19", ". v2 9 Apple A19", "99999999999999999999999999 v2 9 Apple A19",
		"0.50000000000000000 v2 9 Apple A19", "v2 9 Apple A19",
		/* FIX536: an older build's, and another mark */
		"0.432100 9 Apple A19", "0.5 v1 9 Apple A19", "0.5 v3 9 Apple A19", "0.5 v29 Apple A19", "0.5 V2 9 Apple A19" };
	const char *gpu = "9 Apple A19";
	char text[VIDGFX_SPEED_LEN], small[8], big[300];

	T_CHECK(VidRules_GfxSpeedText(0.4321, gpu, text, sizeof(text)));
	T_EQ_STR(text, "0.432100 v2 9 Apple A19");
	T_CHECK(fabs(VidRules_GfxSpeedKept(text, gpu) - 0.4321) < 1e-9);
	T_CHECK(VidRules_GfxSpeedKept("64 v2 9 Apple A19", gpu) == 64.0 &&
		VidRules_GfxSpeedKept("0.015625 v2 9 Apple A19", gpu) > 0.0);
	for (int i = 0; i < (int)(sizeof(none) / sizeof(none[0])); i++)
	{
		T_CHECK(VidRules_GfxSpeedKept(none[i], gpu) == 0.0);
	}
	/* each speed that a measurement gives is read back, the smallest and the largest too */
	for (int i = 0; i <= 1000; i++)
	{
		T_CHECK(VidRules_GfxSpeedText(1.0 / 64 + i * 1e-7, gpu, text, sizeof(text)) && VidRules_GfxSpeedKept(text, gpu) > 0.0);
		T_CHECK(VidRules_GfxSpeedText(64.0 - i * 1e-7, gpu, text, sizeof(text)) && VidRules_GfxSpeedKept(text, gpu) > 0.0);
	}
	T_CHECK(VidRules_GfxSpeedKept(NULL, gpu) == 0.0 && VidRules_GfxSpeedKept(text, NULL) == 0.0);
	T_CHECK(VidRules_GfxSpeedKept("0.5 v2 ", "") == 0.0);
	T_CHECK(!VidRules_GfxSpeedText(0.5, "", text, sizeof(text)) && !VidRules_GfxSpeedText(0.5, NULL, text, sizeof(text)));
	T_CHECK(!VidRules_GfxSpeedText(0.5, "9 a\"b", text, sizeof(text)) && !VidRules_GfxSpeedText(0.5, "9 a\nb", text, sizeof(text)));
	T_CHECK(!VidRules_GfxSpeedText(NAN, gpu, text, sizeof(text)) && !VidRules_GfxSpeedText(0, gpu, text, sizeof(text)));
	T_CHECK(!VidRules_GfxSpeedText(65, gpu, text, sizeof(text)) && !VidRules_GfxSpeedText(0.5, gpu, small, sizeof(small)));
	memset(big, 'x', sizeof(big) - 1);
	big[sizeof(big) - 1] = '\0';
	T_CHECK(!VidRules_GfxSpeedText(0.5, big, text, sizeof(text)));

	T_EQ_INT(VidRules_GfxGuessed("11 Apple M6"), 0);
	T_EQ_INT(VidRules_GfxGuessed("11 Apple M6 Pro"), 1);
	T_EQ_INT(VidRules_GfxGuessed(""), 1);
}

/* FIX536: a speed that was kept by the table of before, 2.49 for an M6 at 2560x1440, is put aside: the presets go by what
   is known of the GPU without it, and by the next measurement */
TEST(vidrules_gfx_a_speed_of_the_old_table_is_put_aside)
{
	const char *old = "2.490000 11 Apple M6", *gpu = "11 Apple M6";
	const vidgfx_look_t *l = VidRules_GfxLook(VIDGFX_SPEED_LOOK);
	char text[VIDGFX_SPEED_LEN];

	T_CHECK(VidRules_GfxSpeedKept(old, gpu) == 0.0);
	T_CHECK(VidRules_GfxSpeedText(VidRules_GfxMeasured(300, 300 * 3.77, GFX_SMALL_W, GFX_SMALL_H), gpu, text, sizeof(text)));
	T_CHECK(fabs(VidRules_GfxSpeedKept(text, gpu) - 1.02) < 0.01);
	/* the mark stands for these two numbers: when one changes, so does the mark, here and in the documents */
	T_EQ_STR(VIDGFX_SPEED_MARK, "v2");
	T_CHECK(l->ms == 15.4 && l->fixed == 0.0);
}

/* TASK374: which preset has the look of another */
TEST(vidrules_gfx_presets_that_share_a_look)
{
	static const struct { int looks[VIDGFX_COUNT], twin[VIDGFX_COUNT]; } rows[] = {
		{ { 8, 7, 5 }, { -1, -1, -1 } }, { { 8, 8, 6 }, { 1, 0, -1 } }, { { 8, 4, 4 }, { -1, 2, 1 } },
		{ { 8, 8, 8 }, { 1, 2, 1 } }, { { 0, 0, 0 }, { 1, 2, 1 } },
	};

	for (int k = 0; k < (int)(sizeof(rows) / sizeof(rows[0])); k++)
	{
		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			T_EQ_INT(VidRules_GfxTwin(p, rows[k].looks), rows[k].twin[p]);
		}
	}
	T_EQ_INT(VidRules_GfxTwin(-1, rows[4].looks), -1);
	T_EQ_INT(VidRules_GfxTwin(VIDGFX_CUSTOM, rows[4].looks), -1);
}

/* TASK374: how far a measurement on an M6 may be off before a preset there is another look (docs/runbook/TASK374.md) */
TEST(vidrules_gfx_speed_error_the_presets_bear)
{
	static const struct { int w, h; float low, high; } rows[] = { { 5120, 2880, 0.95f, 1.30f }, { 2560, 1440, 0.91f, 1.42f } };

	for (int k = 0; k < 2; k++)
	{
		const int w = rows[k].w, h = rows[k].h;
		int moved_low = 0, moved_high = 0;

		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			const int look = VidRules_GfxFit(p, 1, 1, w, h, 1, VIDMFX_ALL);

			T_EQ_INT(VidRules_GfxFit(p, rows[k].low, 1, w, h, 1, VIDMFX_ALL), look);
			T_EQ_INT(VidRules_GfxFit(p, rows[k].high, 1, w, h, 1, VIDMFX_ALL), look);
			moved_low |= VidRules_GfxFit(p, rows[k].low - 0.02f, 1, w, h, 1, VIDMFX_ALL) != look;
			moved_high |= VidRules_GfxFit(p, rows[k].high + 0.02f, 1, w, h, 1, VIDMFX_ALL) != look;
		}
		T_CHECK(moved_low && moved_high);
	}
}
