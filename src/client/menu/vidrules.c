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
 * What the video menu shows for each renderer, see header/vidrules.h.
 *
 * =======================================================================
 */

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <math.h>
#include <stdlib.h>

#include "../../common/header/common.h"
#include "header/vidrules.h"
#include "header/optsearch.h"
#include "../refresh/metal/common/rm_ab_value.h"
#include "../refresh/metal/common/rm_ao_reader.h"
#include "../refresh/metal/common/rm_dn_reader.h"
#include "../refresh/metal/common/rm_fx_fallback.h"
#include "../refresh/metal/common/rm_fx_reader.h"
#include "../refresh/metal/common/rm_pres_table.h"
#include "../refresh/metal/common/rm_show_reader.h"

#define ARRSIZE(a) ((int)(sizeof(a) / sizeof((a)[0])))

vidref_t
VidRules_Renderer(const char *name)
{
	if (!name)
	{
		return VIDREF_UNKNOWN;
	}
	if (Q_stricmp(name, "metal") == 0)
	{
		return VIDREF_METAL;
	}
	return VIDREF_UNKNOWN;
}

/*
 * What each platform has (TASK384): one row for each item, value or line of
 * the menus that not every platform has. "There" is a fact of the platform,
 * never of this device: an item that is there and does not work on this
 * device is greyed with its reason by the rules below.
 */
static const unsigned char platform_items[PLATITEM_COUNT][VIDPLAT_COUNT] = {
	/*                           Mac  iOS  tvOS visionOS */
	[PLATITEM_QUIT] =          { 1,   0,   0,   0 },	/* an app is closed from the system's app switcher */
	[PLATITEM_SCREEN] =        { 1,   0,   0,   0 },	/* the picture is always the whole screen, in step with it */
	[PLATITEM_TOUCH] =         { 0,   1,   0,   0 },	/* Touch_Supported (touch.c) */
	[PLATITEM_ADDRESSBOOK] =   { 1,   1,   0,   1 },	/* tvOS has no keyboard to type an address with (TASK23) */
	[PLATITEM_FILESCALERS] =   { 1,   0,   0,   0 },	/* cl_upscale_metalfx.m and cl_upscale_vt.m are built for the Mac */
	[PLATITEM_HDR] =           { 1,   1,   0,   0 },	/* the renderer reads no headroom on the other two */
	[PLATITEM_TEMPORAL] =      { 1,   1,   1,   0 },	/* MetalFX has the spatial scaler alone on visionOS */
	[PLATITEM_EMPTYBAR] =      { 1,   0,   1,   1 },	/* iOS: a black line over the dimmed world (FIX421) */
};

#if defined(__APPLE__) && TARGET_OS_TV
#define PLATFORM_BUILT VIDPLAT_TVOS
#elif defined(__APPLE__) && TARGET_OS_VISION
#define PLATFORM_BUILT VIDPLAT_VISIONOS
#elif defined(__APPLE__) && TARGET_OS_IPHONE
#define PLATFORM_BUILT VIDPLAT_IOS
#else
#define PLATFORM_BUILT VIDPLAT_MAC
#endif

static vidplat_t platform = PLATFORM_BUILT;

vidplat_t
VidRules_Platform(void)
{
	return platform;
}

void
VidRules_SetPlatform(vidplat_t plat)
{
	platform = plat;
}

int
VidRules_PlatformHas(vidplat_t plat, platitem_t item)
{
	return ((int)plat >= 0) && (plat < VIDPLAT_COUNT) && ((int)item >= 0) && (item < PLATITEM_COUNT) &&
		platform_items[item][plat];
}

int
VidRules_Has(platitem_t item)
{
	return VidRules_PlatformHas(platform, item);
}

int
VidRules_Row(platitem_t item, int height)
{
	return VidRules_Has(item) ? height : 0;
}

int
VidRules_ScalerModeAvailable(int modemask, int mode)
{
	switch (mode)
	{
		case 0:
			return 1;
		case 1:
			return (modemask & VIDMFX_SPATIAL) != 0;
		case 2:
			return (modemask & VIDMFX_TEMPORAL) != 0;
		case 3:
			return (modemask & VIDMFX_DENOISED) != 0;
		default:
			return 0;
	}
}

int
VidRules_ScalerStep(int modemask, int prev, int cur)
{
	int dir;

	if (prev < 0 || prev > 3)
	{
		prev = 0;
	}
	if (VidRules_ScalerModeAvailable(modemask, cur))
	{
		return cur;
	}

	dir = (cur > prev) ? 1 : -1;
	for (int i = cur + dir; i >= 0 && i <= 3; i += dir)
	{
		if (VidRules_ScalerModeAvailable(modemask, i))
		{
			return i;
		}
	}

	return prev;
}

static int
HasAnyScaler(int modemask)
{
	return (modemask & (VIDMFX_SPATIAL | VIDMFX_TEMPORAL | VIDMFX_DENOISED)) != 0;
}

const char *
VidRules_Cvar(viditem_t item, const char *renderer)
{
	const int metal = (VidRules_Renderer(renderer) == VIDREF_METAL);

	switch (item)
	{
		case VIDITEM_INTENSITY:
			return metal ? "gl1_intensity" : NULL;
		case VIDITEM_OVERBRIGHT:
			return metal ? "gl1_overbrightbits" : NULL;
		case VIDITEM_MINLIGHT:
			return metal ? "gl1_minlight" : NULL;
		case VIDITEM_COLORLIGHT:
			return metal ? "gl3_colorlight" : NULL;
		case VIDITEM_FILTER:
			return metal ? "gl_texturemode" : NULL;
		case VIDITEM_MFX_SCALER:
			return metal ? "r_metalfx" : NULL;
		case VIDITEM_MFX_SCALE:
			return metal ? "r_metalfx_scale" : NULL;
		case VIDITEM_DENOISER:
			return metal ? "r_rt_denoiser" : NULL;
		case VIDITEM_COLORSPACE:
			return metal ? "metal_colorspace" : NULL;
		default:
			return NULL;
	}
}

/*
 * What a renderer reads only as it starts, and which: the gamma and the
 * intensity table that the textures are uploaded with (R_InitImages) and
 * the light table (R_InitLight); the presentation (rm_main.c's RI_Init); and
 * whether the finer models and textures are drawn, which is read as each file
 * is loaded, so a level in play keeps what it has until then. r_retexturing is
 * the one that a library of the player's own reads too, as the game's cinematics do.
 */
#define REFBIT(r) (1u << (r))
static const struct { const char *cvar; unsigned refs; } leave_rows[VIDLEAVE_NUM] = {
	{ "vid_gamma", REFBIT(VIDREF_METAL) },
	{ "gl1_intensity", REFBIT(VIDREF_METAL) },
	{ "gl1_minlight", REFBIT(VIDREF_METAL) },
	{ "r_presentation", REFBIT(VIDREF_METAL) },
	{ "r_md5", REFBIT(VIDREF_METAL) },
	{ "r_retexturing", REFBIT(VIDREF_METAL) | REFBIT(VIDREF_UNKNOWN) },
};

const char *
VidRules_LeaveCvar(int i)
{
	return (i >= 0 && i < VIDLEAVE_NUM) ? leave_rows[i].cvar : NULL;
}

/* what may leave no picture to go on with */
const char *
VidRules_ScreenCvar(int i)
{
	static const char *const screen[VIDSCREEN_NUM] = { "vid_renderer", "r_mode", "vid_fullscreen" };

	return (i >= 0 && i < VIDSCREEN_NUM) ? screen[i] : NULL;
}

vidapply_t
VidRules_Applies(const char *cvar, const char *renderer)
{
	for (int i = 0; cvar && i < VIDSCREEN_NUM; i++)
	{
		if (!strcmp(cvar, VidRules_ScreenCvar(i)))
		{
			return VIDAPPLY_APPLY;
		}
	}
	for (int i = 0; cvar && i < VIDLEAVE_NUM; i++)
	{
		if (!strcmp(cvar, leave_rows[i].cvar) && (leave_rows[i].refs & REFBIT(VidRules_Renderer(renderer))))
		{
			return VIDAPPLY_LEAVE;
		}
	}
	return VIDAPPLY_NOW;
}

const char *
VidRules_AppliesText(const char *cvar, const char *renderer)
{
	switch (VidRules_Applies(cvar, renderer))
	{
		case VIDAPPLY_APPLY:
			return "applies on apply";
		case VIDAPPLY_LEAVE:
			return "the renderer restarts when you leave";
		default:
			return "applies at once";
	}
}

vidrule_t
VidRules_Item(viditem_t item, const char *renderer, int modemask, int scaler)
{
	const vidref_t ref = VidRules_Renderer(renderer);
	const vidrule_t ok = { 1, VidRules_AppliesText(VidRules_Cvar(item, renderer), renderer) };

	switch (item)
	{
		case VIDITEM_INTENSITY:
		case VIDITEM_OVERBRIGHT:
			if (ref == VIDREF_METAL)
			{
				return ok;
			}
			return (vidrule_t){ 0, "not used by this renderer" };

		case VIDITEM_MINLIGHT:
		case VIDITEM_COLORLIGHT:
			if (ref == VIDREF_METAL)
			{
				return ok;
			}
			return (vidrule_t){ 0, "Metal renderer only" };

		case VIDITEM_FILTER:
			if (ref == VIDREF_METAL)
			{
				return ok;
			}
			return (vidrule_t){ 0, "not available in this renderer" };

		case VIDITEM_MFX_SCALER:
			if (ref != VIDREF_METAL)
			{
				return (vidrule_t){ 0, "Metal renderer only" };
			}
			if (!HasAnyScaler(modemask))
			{
				return (vidrule_t){ 0, "this GPU has no MetalFX" };
			}
			return ok;

		case VIDITEM_MFX_SCALE:
			if (ref != VIDREF_METAL)
			{
				return (vidrule_t){ 0, "Metal renderer only" };
			}
			if (!HasAnyScaler(modemask))
			{
				return (vidrule_t){ 0, "this GPU has no MetalFX" };
			}
			if (scaler == 0)
			{
				return (vidrule_t){ 0, "MetalFX is off" };
			}
			return ok;

		case VIDITEM_DENOISER:
			if (ref != VIDREF_METAL)
			{
				return (vidrule_t){ 0, "Metal renderer only" };
			}
			/* scaler: whether ray tracing is on. A GPU without the denoised scaler marks "MetalFX" in the list
			   (TASK388): "off" and "bilateral" are the player's there too */
			return scaler ? (vidrule_t){ 1, "cleans the grain of the traced light" } :
				(vidrule_t){ 0, "ray tracing is off" };

		case VIDITEM_COLORSPACE:
			if (ref != VIDREF_METAL)
			{
				return (vidrule_t){ 0, "Metal renderer only" };
			}
			/* scaler: whether r_hdr 1 is in force, which sets the layer's colour space (HD5) */
			if (scaler)
			{
				return (vidrule_t){ 0, "set by HDR" };
			}
			return ok;

		default:
			return (vidrule_t){ 0, "unknown item" };
	}
}

/* auto, then 1/3, 1/2, 2/3, 3/4 and the full size of the view */
static const float scale_values[] = { 0.0f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 0.75f, 1.0f };

int
VidRules_NumScales(void)
{
	return ARRSIZE(scale_values);
}

float
VidRules_ScaleValue(int index)
{
	if (index < 0 || index >= ARRSIZE(scale_values))
	{
		return 0.0f;
	}
	return scale_values[index];
}

int
VidRules_ScaleIndex(float value)
{
	if (!(value == value) || value < 0.0f)
	{
		return 0;
	}

	for (int i = 0; i < ARRSIZE(scale_values); i++)
	{
		if (fabsf(value - scale_values[i]) < 0.005f)
		{
			return i;
		}
	}

	return ARRSIZE(scale_values);
}

/* the Video options menu's names of the scale steps (scale_values) and of the scalers */
static const char *const scale_names[] = { "auto", "1/3", "1/2", "2/3", "3/4", "full" };
static const char *const scaler_names[] = { "off", "spatial", "temporal", "denoised" };

_Static_assert(ARRSIZE(scale_names) == ARRSIZE(scale_values), "a scale step without its name");

const char *
VidRules_ScaleName(int index)
{
	return (index >= 0 && index < ARRSIZE(scale_names)) ? scale_names[index] : NULL;
}

const char *
VidRules_ScalerName(int index)
{
	return (index >= 0 && index < ARRSIZE(scaler_names)) ? scaler_names[index] : NULL;
}

int
VidRules_ModeMask(float value)
{
	if (!(value >= 0.0f && value <= (float)VIDMFX_ALL))
	{
		return 0;
	}

	return (int)value;
}

int
VidRules_ScalerRuns(int scaler, int modemask)
{
	return rm_fx_fallback(scaler, (unsigned)modemask);
}

/* mirror: rm_fx_mode_of */
int
VidRules_ScalerIndex(float value)
{
	/* the renderer's reader, one copy (common/rm_fx_reader.h) */
	return rm_fx_read(value);
}

/* mirror: rm_dn_of */
int
VidRules_DenoiserIndex(float value)
{
	/* the renderer's reader, one copy (common/rm_dn_reader.h) */
	return rm_dn_read(value);
}

/* mirror: rm_rtw_hits */
int
VidRules_WaterHitsIndex(float value)
{
	/* as rm_rtw_hits */
	return isfinite(value) && (value >= 1.0f);
}

/* full, 1/2 and 1/3 of the view, the divisors 1 to 3 of rm_rtao_div */
static const float ao_scale_values[] = { 1.0f, 0.5f, 1.0f / 3.0f };

int
VidRules_NumAOScales(void)
{
	return ARRSIZE(ao_scale_values);
}

float
VidRules_AOScaleValue(int index)
{
	if (index < 0 || index >= ARRSIZE(ao_scale_values))
	{
		return 0.5f;
	}
	return ao_scale_values[index];
}

/* mirror: rm_rtao_div */
int
VidRules_AOScaleIndex(float value)
{
	float d;

	/* as rm_rtao_div: a value that is not finite or not above 0 is the default */
	if (!isfinite(value) || !(value > 0.0f))
	{
		return 1;
	}

	/* the nearest divisor to 1 / value; 1.5 goes up to 2 and 2.5 down to 2 */
	d = 1.0f / value;

	if (d < 1.5f)
	{
		return 0;
	}

	return (d <= 2.5f) ? 1 : 2;
}

/* mirror: rm_rtao_rays */
int
VidRules_AORaysIndex(float value)
{
	/* as rm_rtao_rays: a value that is not finite is the default, 2 */
	if (!isfinite(value))
	{
		return 1;
	}

	return (value < 1.5f) ? 0 : 1;
}

/*
 * The ray-tracing screen's controls (TASK194). The defaults are ref_metal's
 * (the scenes' Cvar_Get); the sliders cover the ranges doc/040_cvarlist.md
 * gives, r_rt_ao_range only its useful part (the cvar takes 1 to 8192).
 * r_rt_ao_scale takes three sizes the renderer tells apart (full, 1/2,
 * 1/3), so it is a choice row (VidRules_AOScaleIndex and Value map it),
 * not a slider; its min, max and step are only the range of the cvar.
 */
enum { RT_SHADOWS, RT_SUN, RT_AO, RT_WATER, RT_GUNSHADOW };

static const char *const rt_ao_scale_names[] = { "full", "1/2", "1/3", NULL };

/* the cvar first in each row: tests/check-cvar-docs.sh reads it as the row's name. The order is that of a saved set
   (VidRules_PresetCvar), whatever the places are */
static const vidrt_control_t rt_controls[] = {
	{ "r_rt_shadows", "shadows", "0", CVAR_ARCHIVE, -1, 0, 0, 0, NULL, NULL, 0, VIDAT_RT + 1,
		"the dynamic lights cast shadows" },
	{ "r_rt_sun", "sun", "0", CVAR_ARCHIVE, -1, 0, 0, 0, NULL, NULL, 0, VIDAT_RT + 2, "sunlight on what the sky can see" },
	{ "r_rt_ao", "ambient occlusion", "0", CVAR_ARCHIVE, -1, 0, 0, 0, NULL, NULL, 0, VIDAT_RT + 3,
		"corners and gaps are darker" },
	{ "r_rt_water", "water reflections", "0", CVAR_ARCHIVE, -1, 0, 0, 0, NULL, NULL, 0, VIDAT_RT + 4,
		"the water mirrors the room" },
	{ "r_rt_gunshadow", "gun shadow", "0", CVAR_ARCHIVE, -1, 0, 0, 0, NULL, NULL, 0, VIDAT_RT + 5,
		"your weapon casts traced shadows" },
	{ "r_rt_sunfloor", "sun floor", "0.5", CVAR_ARCHIVE, RT_SUN, 0.0f, 1.0f, 0.05f, "%.2f", NULL, 0, VIDAT_AMOUNTS + 3,
		"the sun adds light only below this" },
	{ "r_rt_sunscale", "sun scale", "0.35", CVAR_ARCHIVE, RT_SUN, 0.0f, 4.0f, 0.05f, "%.2f", NULL, 0, VIDAT_AMOUNTS + 4,
		"how strong the sunlight is" },
	{ "r_rt_ao_range", "AO range", "128", CVAR_ARCHIVE, RT_AO, 16.0f, 1024.0f, 16.0f, "%.0f", NULL, 0, VIDAT_AMOUNTS + 5,
		"how far a corner darkens, in map units" },
	{ "r_rt_ao_min", "AO minimum", "0.4", CVAR_ARCHIVE, RT_AO, 0.0f, 1.0f, 0.05f, "%.2f", NULL, 0, VIDAT_AMOUNTS + 6,
		"how dark a corner may get" },
	{ "r_rt_ao_scale", "AO size", "0.5", CVAR_ARCHIVE, RT_AO, 0.25f, 1.0f, 0.25f, "%.2f", rt_ao_scale_names, 0, VIDAT_RT + 8,
		"full: sharper, more GPU time" },
	{ "r_rt_water_reflect", "reflection amount", "0.5", CVAR_ARCHIVE, RT_WATER, 0.0f, 1.0f, 0.05f, "%.2f", NULL, 0,
		VIDAT_AMOUNTS + 7, "how much the water mirrors" },
	{ "r_rt_water_normal", "water ripple", "0.08", CVAR_ARCHIVE, RT_WATER, 0.0f, 1.0f, 0.02f, "%.2f", NULL, 0,
		VIDAT_AMOUNTS + 8, "how much waves bend the mirror" },
};

int
VidRules_RTNum(void)
{
	return ARRSIZE(rt_controls);
}

const vidrt_control_t *
VidRules_RTControl(int i)
{
	if (i < 0 || i >= ARRSIZE(rt_controls))
	{
		return NULL;
	}
	return &rt_controls[i];
}

/* TASK204: the settings optimizer's screen */
static const char *const opt_labels[VIDOPT_COUNT] = {
	"3D resolution", "ray tracing", "HDR", "scaler", "denoised scaler", "all light",
	"target", "set name", "run", "cancel", "see the result", "save the result"
};

int
VidRules_OptimizeNum(void)
{
	return VIDOPT_COUNT;
}

const char *
VidRules_OptimizeLabel(int item)
{
	return (item >= 0 && item < VIDOPT_COUNT) ? opt_labels[item] : NULL;
}

vidrule_t
VidRules_Optimize(vidopt_t item, const char *renderer, const vidopt_in_t *in)
{
	const vidrule_t none = { 0, "no result yet: run the optimizer first" };
	const vidrule_t busy = { 0, "a run is on: wait for it, or cancel it" };

	if (item < 0 || item >= VIDOPT_COUNT || !in)
	{
		return (vidrule_t){ 0, "not an optimizer item" };
	}
	if (VidRules_Renderer(renderer) != VIDREF_METAL)
	{
		return (vidrule_t){ 0, "the optimizer needs the Metal renderer" };
	}

	switch (item)
	{
		case VIDOPT_RESOLUTION:
			return (in->modemask & (VIDMFX_SPATIAL | VIDMFX_TEMPORAL | VIDMFX_DENOISED)) ?
				(vidrule_t){ 1, "the 3D view's size under a scaler" } :
				(vidrule_t){ 0, "no MetalFX scaler on this device" };
		case VIDOPT_RT:
			return in->rt_available ? (vidrule_t){ 1, "the ray-traced effects and their costs" } :
				(vidrule_t){ 0, "no ray tracing on this device" };
		case VIDOPT_HDR:
			return in->hdr_why ? (vidrule_t){ 0, in->hdr_why } : (vidrule_t){ 1, "HDR on or off (r_hdr)" };
		case VIDOPT_UPSCALE:
			return (in->modemask & (VIDMFX_SPATIAL | VIDMFX_TEMPORAL)) ?
				(vidrule_t){ 1, "MetalFX upscalers (r_metalfx 1 and 2)" } :
				(vidrule_t){ 0, "no MetalFX upscaler on this device" };
		case VIDOPT_DENOISE:
			if (!in->rt_available)
			{
				return (vidrule_t){ 0, "no ray tracing on this device" };
			}
			return (in->modemask & VIDMFX_DENOISED) ?
				(vidrule_t){ 1, "MetalFX denoised scaler (r_metalfx 3)" } :
				(vidrule_t){ 0, "no denoised scaler on this device" };
		case VIDOPT_PRESENTATION:
			return in->pres_why ? (vidrule_t){ 0, in->pres_why } :
				(vidrule_t){ 1, "reported only: a run never changes it" };
		case VIDOPT_TARGET:
			return (vidrule_t){ 1, "a frame rate (60) or a frame time (12ms)" };
		case VIDOPT_NAME:
			return (vidrule_t){ 1, "letters, digits, '_' and '-'" };
		case VIDOPT_RUN:
			if (in->running)
			{
				return (vidrule_t){ 0, "a run is on" };
			}
			if (in->target_err)
			{
				return (vidrule_t){ 0, in->target_err };
			}
			if (in->name_err)
			{
				return (vidrule_t){ 0, in->name_err };
			}
			return (vidrule_t){ 1, "ends the game; times your settings first" };
		case VIDOPT_CANCEL:
			return in->running ? (vidrule_t){ 1, "stops the run and changes nothing" } :
				(vidrule_t){ 0, "no run is on" };
		case VIDOPT_REVIEW:
			if (in->running)
			{
				return busy;
			}
			return (in->have_result || in->have_ended) ? (vidrule_t){ 1, "what the last run found; keep it there" } : none;
		case VIDOPT_SAVE:
			if (in->running)
			{
				return busy;
			}
			if (!in->have_result)
			{
				return none;
			}
			return in->name_err ? (vidrule_t){ 0, in->name_err } :
				(vidrule_t){ 1, "saves the result; your settings stay" };
		default:
			break;
	}
	return (vidrule_t){ 0, "not an optimizer item" };
}

int
VidRules_OptimizeMove(int rank[VIDOPT_NPRI], int *n, int pri, int to)
{
	int k = 0;

	if (pri < 0 || pri >= VIDOPT_NPRI || to < 0 || to > VIDOPT_NPRI || *n < 0 || *n > VIDOPT_NPRI)
	{
		return 0;
	}

	/* out of the ranked ones, the others in order */
	for (int i = 0; i < *n; i++)
	{
		if (rank[i] != pri)
		{
			rank[k++] = rank[i];
		}
	}
	*n = k;
	if (to == VIDOPT_NPRI)
	{
		return 1;
	}
	if (to > k)
	{
		to = k;
	}
	for (int i = k; i > to; i--)
	{
		rank[i] = rank[i - 1];
	}
	rank[to] = pri;
	*n = k + 1;
	return 1;
}

/* the switches' labels, for "turn on <effect> first" */
static const char *const turn_on[] = {
	"turn on shadows first",
	"turn on sun first",
	"turn on ambient occlusion first",
	"turn on water reflections first",
	"turn on gun shadow first"
};

vidrule_t
VidRules_RTItem(int i, const char *renderer, int available, int effect_on)
{
	const vidrt_control_t *c = VidRules_RTControl(i);

	if (!c && i != -1)
	{
		return (vidrule_t){ 0, "unknown item" };
	}
	if (VidRules_Renderer(renderer) != VIDREF_METAL)
	{
		return (vidrule_t){ 0, "needs the Metal renderer" };
	}
	if (!available)
	{
		return (vidrule_t){ 0, "this device traces no rays" };
	}
	if (!c)
	{
		return (vidrule_t){ 1, "these rows and the amounts; asks first" };
	}
	if (c->effect >= 0 && !effect_on)
	{
		return (vidrule_t){ 0, (c->effect < ARRSIZE(turn_on)) ? turn_on[c->effect] : "turn on its effect first" };
	}
	return (vidrule_t){ 1, c->help };
}

/*
 * TASK237: whether the presentation pres (VidRules_PresentationIndex's,
 * which is r_presentation's value) is the one the renderer runs, as its
 * rm_pres_decide has it: on Metal, and for a mode that needs ray tracing
 * (rm_pres_needs_rt: Enhanced and Ray traced) only where the device
 * traces rays. Retro runs on every device. The menu greys Ray traced where
 * there is no temporal scaler, but the console sets it and the renderer runs
 * it (decision 0014), so this is not VidRules_PresentationMode's rule.
 */
static int
PresInForce(int pres, const char *renderer, int available)
{
	return (VidRules_Renderer(renderer) == VIDREF_METAL) && (available || !rm_pres_needs_rt(pres));
}

/* what the presentation in use decides itself says so by the name that the list of ray tracing has for it */
const char *
VidRules_DecidedText(float presentation)
{
	static const char *const by[VIDPRES_COUNT] = {
		"set by another setting", "effects does this itself", "Retro does this itself", "all light does this itself"
	};

	return by[VidRules_PresentationIndex(presentation)];
}

/* TASK188: whether Ray traced (RT-primary) is run */
static int
RTPrimaryInForce(const char *renderer, int available, float presentation)
{
	const int pres = VidRules_PresentationIndex(presentation);

	return (pres == VIDPRES_RTPRIMARY) && PresInForce(pres, renderer, available);
}

/* TASK241: whether the presentation in use decides the cvar name, and the value it reads it as in *value (when not NULL) */
static int
PresRow(const char *name, const char *renderer, int available, float presentation, float *value)
{
	const int pres = VidRules_PresentationIndex(presentation);

	return PresInForce(pres, renderer, available) && rm_pres_row(pres, name, value);
}

/*
 * TASK183, TASK237: whether the presentation in use decides row i, and
 * the value it reads it as in *value: a row of the mode's table in
 * common/rm_pres_table.h, the renderer's own (Enhanced: shadows, sun,
 * ambient occlusion and water on; Retro, TASK197: those four and the gun
 * shadow off; Ray traced: shadows, sun and AO off, the water on).
 */
static int
PresDecides(int i, const char *renderer, int available, float presentation, float *value)
{
	const vidrt_control_t *c = VidRules_RTControl(i);

	return c && PresRow(c->cvar, renderer, available, presentation, value);
}

/* TASK241: whether the presentation in use reads switch i off, so that nothing set on the switch's own rows counts */
static int
PresReadsOff(int i, const char *renderer, int available, float presentation)
{
	float v;

	return PresDecides(i, renderer, available, presentation, &v) && (v == 0.0f);
}

int
VidRules_RTOverridden(int i, const char *renderer, int available, float presentation)
{
	return PresDecides(i, renderer, available, presentation, NULL);
}

/*
 * The value of a switch as the renderer runs it: the mode's when it decides it, else the cvar's,
 * read as the renderer reads it: the four effect switches as rm_rt_wanted does (a value that is not finite is off),
 * the gun shadow raw (FIX247).
 */
/* mirror: rm_rt_wanted */
int
VidRules_RTEffective(int i, const char *renderer, int available, float presentation, float user)
{
	float v;

	if (PresDecides(i, renderer, available, presentation, &v))
	{
		return v != 0.0f;
	}
	/* the four effect switches reach the renderer through rm_rt_wanted; the gun shadow is read raw, != 0 */
	return (i < VIDTUNE_ACCUM_ROWS) ? VidRules_RTEffectWanted(user, 1) : (user != 0.0f);
}

/*
 * FIX270: whether ambient occlusion runs, as the renderer reads r_rt_ao: RM_Effect (rm_main.c) takes the B side of
 * the A/B harness (ab_spec, r_rt_ab, through common/rm_ab_value.h) over the user's value, the presentation's row
 * (common/rm_pres_table.h) over both, and rm_rtao_on (rm_rtao.c) reads the result through rm_ao_read. *why, when not
 * NULL, gets the reason line of the overlay that reads AO off, else NULL (AO on, or off by the user's own value).
 */
/* mirror: rm_rtao_on */
int
VidRules_AOOn(const char *renderer, int available, float presentation, const char *ab_spec, float user,
	const char **why)
{
	char b[RM_AB_MAXVALUE];
	float v = user;
	const char *by = NULL;
	int on;

	if (ab_spec && ab_spec[0] && rm_ab_lookup(ab_spec, "r_rt_ao", b, sizeof(b)))
	{
		v = (float)strtod(b, NULL);
		by = "off: set by the A/B side (r_rt_ab)";
	}
	if (PresDecides(RT_AO, renderer, available, presentation, &v))
	{
		by = VidRules_DecidedText(presentation);
	}
	on = rm_ao_read(v);
	if (why)
	{
		*why = on ? NULL : by;
	}
	return on;
}

/* TASK197: whether Retro is run */
static int
RTRetroInForce(const char *renderer, float presentation)
{
	const int pres = VidRules_PresentationIndex(presentation);

	return (pres == VIDPRES_RETRO) && PresInForce(pres, renderer, 0);
}

vidrule_t
VidRules_RTRow(int i, const char *renderer, int available, float presentation, float effect_user)
{
	const vidrt_control_t *c = VidRules_RTControl(i);
	int on = 1;

	if (c && c->effect >= 0)
	{
		on = VidRules_RTEffective(c->effect, renderer, available, presentation, effect_user);
	}
	/* TASK388: under Enhanced a switch is live: moving one writes them all as switches, and the stock light */
	if (VidRules_Renderer(renderer) == VIDREF_METAL && available &&
		((VidRules_RTOverridden(i, renderer, available, presentation) &&
		!(c->effect < 0 && VidRules_PresentationIndex(presentation) == VIDPRES_ENHANCED)) ||
		(c && PresReadsOff(c->effect, renderer, available, presentation))))
	{
		return (vidrule_t){ 0, VidRules_DecidedText(presentation) };
	}
	return VidRules_RTItem(i, renderer, available, on);
}

/* TASK197: whether Retro reads r_metalfx as 0, so the MetalFX scaler and scale items are not the user's to set */
int
VidRules_MetalFXOverridden(const char *renderer, float presentation)
{
	return RTRetroInForce(renderer, presentation);
}

/*
 * TASK190 slice 3: a copy of rm_rtgate.c's rm_pres_fx for the menu
 * (tests/metal/rm_pres_menu_test.c holds the two in step). It stays a
 * copy after TASK237: the rule reads the device's scalers and the view's
 * size and debug view, which the menu sees otherwise than the renderer,
 * not only the table both read.
 * Ray traced's row is the temporal scaler where the view is scaled down;
 * the menu does not see the window's height, so the default scale (0, or
 * any value that is not a finite one from 1 up) counts as scaled down.
 * A debug view of an effect the mode runs is drawn unscaled, as the
 * renderer's rm_rtfx_show_asked has it, so the row reads off then.
 */
static int DebugViewEffect(int v);

/*
 * TASK266: the scaler the presentation reads, show_asked being whether a
 * development view is asked as the renderer's rm_rtfx_show_asked has it
 * (rm_pres_fx takes the same flag); VidRules_MetalFXDecided and
 * VidRules_MetalFXDecidedDn each work it out their own way.
 */
static int
MetalFXDecidedAsked(const char *renderer, int available, float presentation, int modemask, float scale,
	int show_asked, const char **why)
{
	const char *w = NULL;
	float row;
	int v = -1;

	/* Retro runs no scaler, with a row for it in the table or without (RM_FX_Begin, rm_fxscene.c; FIX474) */
	if (RTRetroInForce(renderer, presentation))
	{
		v = 0;
		w = VidRules_DecidedText(presentation);
	}
	else if (RTPrimaryInForce(renderer, available, presentation))
	{
		if (!(modemask & VIDMFX_TEMPORAL))
		{
			v = 0;
			w = "off: no temporal scaler on this GPU";
		}
		else if (show_asked)
		{
			v = 0;
			w = "off: the debug view is drawn unscaled";
		}
		else if (!rm_fx_full(scale))
		{
			v = 2;
			w = "all light uses temporal";
		}
	}
	/* TASK241: any other mode's is its table's row, as rm_pres_fx reads it */
	else if (PresRow("r_metalfx", renderer, available, presentation, &row))
	{
		v = (int)row;
		w = VidRules_DecidedText(presentation);
	}

	if (why)
	{
		*why = w;
	}
	return v;
}

/*
 * TASK241: the scaler that the presentation reads whatever the view's size, -1 where the user's counts at one size:
 * asked at the window's own size, on a GPU with every scaler and with no view, where Ray traced leaves it the user's
 */
static int
ScalerAlways(const char *renderer, int available, float presentation)
{
	return MetalFXDecidedAsked(renderer, available, presentation, VIDMFX_ALL, 1.0f, 0, NULL);
}

/*
 * TASK197, TASK241: whether the presentation in use decides tuning row i. No mode's rows are named here: the mode's
 * table (common/rm_pres_table.h) has the row's cvar, or reads off all that the row acts on, which is its effect's
 * switch, the accumulation's four or the scale's scaler. The scaler's own row goes by its rule above.
 */
int
VidRules_TuneOverridden(int i, const char *renderer, int available, float presentation)
{
	const vidrt_control_t *c = VidRules_TuneControl(i);
	int off = 1;

	if (!c)
	{
		return 0;
	}
	if (!strcmp(c->cvar, "r_metalfx"))
	{
		return ScalerAlways(renderer, available, presentation) >= 0;
	}
	if (PresRow(c->cvar, renderer, available, presentation, NULL))
	{
		return 1;
	}
	if (!strcmp(c->cvar, "r_metalfx_scale"))
	{
		return ScalerAlways(renderer, available, presentation) == 0;
	}
	if (c->effect == VIDTUNE_EFFECT_ACCUM)
	{
		for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
		{
			off = off && PresReadsOff(k, renderer, available, presentation);
		}
		return off;
	}
	return PresReadsOff(c->effect, renderer, available, presentation);
}

int
VidRules_MetalFXDecided(const char *renderer, int available, float presentation, int modemask, float scale,
	int debugview, const char **why)
{
	const int e = DebugViewEffect(debugview);

	/* the tuning screen's view debugview, its effect's switch on: asked where the mode runs that effect */
	return MetalFXDecidedAsked(renderer, available, presentation, modemask, scale,
		(e >= 0) && VidRules_RTEffective(e, renderer, available, presentation, 1.0f), why);
}

/*
 * TASK260: what the denoiser overlays, as RM_Effect (rm_main.c) reads it.
 * At r_rt_denoiser 2 (MetalFX) r_metalfx reads as 3, the denoised scaler,
 * while an effect is wanted and no development view is drawn (the view is
 * unscaled) and the GPU has the denoised scaler (modemask); Retro reads
 * every effect off first, so it keeps its own rule.
 */
/* mirror: rm_dn_metalfx */
int
VidRules_MetalFXDecidedDn(const char *renderer, int available, float presentation, int modemask, float scale,
	int show_asked, float denoiser, int wanted, const char **why)
{
	if (VidRules_Renderer(renderer) == VIDREF_METAL && !RTRetroInForce(renderer, presentation) &&
		(VidRules_DenoiserIndex(denoiser) == 2) && (modemask & VIDMFX_DENOISED) && wanted && !show_asked)
	{
		if (why)
		{
			*why = "set by the denoiser";
		}
		return 3;
	}

	return MetalFXDecidedAsked(renderer, available, presentation, modemask, scale, show_asked, why);
}

/*
 * TASK260: whether the denoiser reads r_rt_temporal as 0, the accumulation
 * RT7 runs only under the bilateral denoiser (rm_dn_temporal), and 2 runs
 * as bilateral on a GPU without the denoised scaler (rm_dn_run). *why,
 * when not NULL, gets the reason the row shows.
 */
/* mirror: rm_dn_temporal */
int
VidRules_DenoiserAccumOverridden(const char *renderer, int modemask, float denoiser, const char **why)
{
	const int dn = VidRules_DenoiserIndex(denoiser);
	const int over = (VidRules_Renderer(renderer) == VIDREF_METAL) &&
		((dn == 0) || ((dn == 2) && (modemask & VIDMFX_DENOISED)));

	if (why)
	{
		*why = !over ? NULL : (dn == 0) ? "off: the denoiser is off" : "off: the denoiser is MetalFX";
	}
	return over;
}

/* TASK260: whether an effect switch of value v asks for the traced structures, as rm_rt_wanted (rm_rt.c) */
/* mirror: rm_rt_wanted */
int
VidRules_RTEffectWanted(float v, int available)
{
	if (!available || !isfinite(v))
	{
		return 0;
	}

	return v != 0.0f;
}

/* TASK260: whether switch i, as the renderer runs it (the mode's value where it decides it), is wanted */
/* mirror: rm_rt_wanted */
int
VidRules_RTWanted(int i, const char *renderer, int available, float presentation, float user)
{
	return VidRules_RTWantedAB(i, renderer, available, presentation, NULL, user);
}

/*
 * TASK266: the value of the cvar name as RM_Effect (rm_main.c) reads it for a switch: the B side of r_rt_ab
 * (ab_spec, through common/rm_ab_value.h) over the user's value, then the row of the presentation in force
 * (common/rm_pres_table.h) over both; VidRules_AOOn's steps.
 */
static float
EffectValue(const char *name, const char *renderer, int available, float presentation, const char *ab_spec,
	float user)
{
	char b[RM_AB_MAXVALUE];
	float v = user, row;

	if (ab_spec && ab_spec[0] && rm_ab_lookup(ab_spec, name, b, sizeof(b)))
	{
		v = (float)strtod(b, NULL);
	}
	if (PresRow(name, renderer, available, presentation, &row))
	{
		v = row;
	}
	return v;
}

/* TASK266: VidRules_RTWanted with the B side of r_rt_ab (ab_spec) read first, as RM_Effect does */
/* mirror: rm_rt_wanted */
int
VidRules_RTWantedAB(int i, const char *renderer, int available, float presentation, const char *ab_spec, float user)
{
	const vidrt_control_t *c = VidRules_RTControl(i);

	return c && VidRules_RTEffectWanted(EffectValue(c->cvar, renderer, available, presentation, ab_spec, user),
		available);
}

/*
 * TASK266: rm_rtfx_wanted (rm_rtfx.c) over the four effect switches, sw[k] the user's value of switch k; *over (when
 * not NULL) is 1 when none is wanted and the presentation reads one of them off. The direct light's row is left out:
 * only Ray traced runs it, and Ray traced reads the water on, which wants the structures already. FIX416: the sun's
 * sky test (RM_RTSun_SkyOk) is a property of the map: sun_sky is the renderer's answer for the map in view, the
 * read-only cvar r_rt_sun_sky (1 where no map is loaded or the renderer has not said), and a sun on a map without sky
 * is no effect running.
 */
int
VidRules_EffectsWanted(const char *renderer, int available, float presentation, const char *ab_spec, const float *sw,
	int *over, int sun_sky)
{
	int on = 0, off = 0;

	for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
	{
		const int wk = VidRules_RTWantedAB(k, renderer, available, presentation, ab_spec, sw[k]);

		on = on || (wk && (sun_sky || strcmp(VidRules_RTControl(k)->cvar, "r_rt_sun")));
		off = off || (!wk && VidRules_RTOverridden(k, renderer, available, presentation));
	}
	if (over)
	{
		*over = off && !on;
	}
	return on;
}

/*
 * TASK266: the accumulation row's reason when the B side of r_rt_ab (ab_spec) alone reads every effect off: one is
 * wanted without it and none with it (VidRules_EffectsWanted both ways); else NULL, and the row keeps its own reason
 */
const char *
VidRules_EffectsOffByAB(const char *renderer, int available, float presentation, const char *ab_spec, const float *sw,
	int sun_sky)
{
	if (ab_spec && ab_spec[0] && !VidRules_EffectsWanted(renderer, available, presentation, ab_spec, sw, NULL, sun_sky) &&
		VidRules_EffectsWanted(renderer, available, presentation, NULL, sw, NULL, sun_sky))
	{
		return "off in B of the A/B comparison";
	}
	return NULL;
}

/*
 * TASK266: the development views the renderer counts in rm_rtfx_show_asked (rm_rtfx.c), each the _show cvar of a row
 * of its effect table, with the switch whose effect it shows: the tuning screen's four effect views and the direct
 * light's (r_rt_direct_show, Ray traced's). The G-buffer's view is no row of the table.
 */
static const char *const view_cvars[VIDRT_NUM_VIEWS] = {
	"r_rt_shadows_show", "r_rt_sun_show", "r_rt_ao_show", "r_rt_water_show", "r_rt_direct_show"
};
static const char *const view_switches[VIDRT_NUM_VIEWS] = {
	"r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_direct"
};

const char *
VidRules_ViewCvar(int view)
{
	return ((view >= 0) && (view < VIDRT_NUM_VIEWS)) ? view_cvars[view] : NULL;
}

const char *
VidRules_ViewSwitch(int view)
{
	return ((view >= 0) && (view < VIDRT_NUM_VIEWS)) ? view_switches[view] : NULL;
}

/*
 * TASK266: whether a _show cvar of value v asks for its view, as rm_rts_show and its siblings read it: a finite
 * value above 0, truncated to a view number, so one from 1 up (0.5 reads as view 0, the picture)
 */
/* mirror: rm_rts_show */
int
VidRules_ShowRead(float v)
{
	/* the renderer's reader, one copy (common/rm_show_reader.h) */
	return rm_show_read(v, 1);
}

/*
 * TASK266: whether view (VIDRT_VIEW_*) is asked as the renderer's <effect>_ShowAsked has it: its cvar's value show
 * read as asked and its effect wanted, the switch (sw, the user's value) read through the A/B side and the
 * presentation; the direct light's only under Ray traced in force (RM_RTDir_Wanted). FIX416: the sun's also needs a
 * map with sky (RM_RTSun_SkyOk), sun_sky as VidRules_EffectsWanted's.
 */
int
VidRules_ViewAsked(int view, const char *renderer, int available, float presentation, const char *ab_spec, float sw,
	float show, int sun_sky)
{
	const char *name = VidRules_ViewSwitch(view);

	if (!name || (VidRules_Renderer(renderer) != VIDREF_METAL) || !VidRules_ShowRead(show))
	{
		return 0;
	}
	if (((view == VIDRT_VIEW_DIRECT) && !RTPrimaryInForce(renderer, available, presentation)) ||
		((view == VIDRT_VIEW_SUN) && !sun_sky))
	{
		return 0;
	}
	return VidRules_RTEffectWanted(EffectValue(name, renderer, available, presentation, ab_spec, sw), available);
}

/* TASK183: the names in the order of r_presentation's values, never renumbered */
static const char *const pres_names[VIDPRES_COUNT + 1] = { "off", "effects", "Retro", "all light", NULL };

static const vidrt_control_t pres_control = {
	"r_presentation", "ray tracing", "0", CVAR_ARCHIVE, -1, 0, 0, 0, NULL, pres_names
};

const vidrt_control_t *
VidRules_Presentation(void)
{
	return &pres_control;
}

int
VidRules_PresentationIndex(float value)
{
	if (!isfinite(value) || value < 0.0f || value >= (float)VIDPRES_COUNT)
	{
		return VIDPRES_STOCK;
	}
	return (int)value;
}

/* TASK388: the one choice of ray tracing (vidrules.h) */
static const struct { const char *name, *help; } lights[VIDLIGHT_COUNT] = {
	{ "Retro", "the game as a 3dfx card of 1999 drew it" },
	{ "off", "the light of 1997" },
	{ "some effects", "set one by one on its page" },
	{ "effects", "shadows, sun, dark corners and water" },
	{ "all light", "traced light in place of the light maps" }
};

vidrule_t
VidRules_PresentationMode(int mode, const char *renderer, int available, int modemask)
{
	if (mode < -1 || mode >= VIDPRES_COUNT)
	{
		return (vidrule_t){ 0, "unknown mode" };
	}
	if (VidRules_Renderer(renderer) != VIDREF_METAL)
	{
		return (vidrule_t){ 0, "ref_metal only" };
	}
	if (mode == -1)
	{
		return (vidrule_t){ 1, VidRules_AppliesText("r_presentation", renderer) };
	}
	if (mode == VIDPRES_RETRO)
	{
		return (vidrule_t){ 1, lights[VIDLIGHT_RETRO].help };
	}
	if ((mode == VIDPRES_ENHANCED || mode == VIDPRES_RTPRIMARY) && !available)
	{
		return (vidrule_t){ 0, "needs ray tracing" };
	}
	if (mode == VIDPRES_RTPRIMARY)
	{
		/* a mask of 0 is not published yet: a published one holds VIDMFX_OFF */
		if (modemask && !(modemask & VIDMFX_TEMPORAL))
		{
			return (vidrule_t){ 0, "needs the MetalFX temporal scaler" };
		}
		return (vidrule_t){ 1, "traced light in place of the lightmap" };
	}
	if (mode == VIDPRES_ENHANCED)
	{
		return (vidrule_t){ 1, "the light of 1997 and traced effects" };
	}
	return (vidrule_t){ 1, "the original look; your own settings" };
}

_Static_assert(RT_GUNSHADOW + 1 == VIDRT_SWITCHES, "the switches are the first rows of rt_controls");

const char *
VidRules_LightName(int light)
{
	return (light >= 0 && light < VIDLIGHT_COUNT) ? lights[light].name : NULL;
}

/* all light draws with the temporal scaler, which not every platform has */
int
VidRules_LightListed(int light)
{
	return light == VIDLIGHT_RETRO || light == VIDLIGHT_OFF || light == VIDLIGHT_EFFECTS ||
		(light == VIDLIGHT_ALL && VidRules_Has(PLATITEM_TEMPORAL));
}

const char *
VidRules_LightValue(int light, const char *cvar)
{
	float v = 0.0f;

	if (light < 0 || light == VIDLIGHT_SOME || light >= VIDLIGHT_COUNT)
	{
		return NULL;
	}
	if (!strcmp(cvar, "r_presentation"))
	{
		return (light == VIDLIGHT_ALL) ? "3" : (light == VIDLIGHT_RETRO) ? "2" : "0";
	}
	for (int i = 0; light != VIDLIGHT_ALL && light != VIDLIGHT_RETRO && i < VIDRT_SWITCHES; i++)
	{
		if (!strcmp(cvar, rt_controls[i].cvar))
		{
			/* the effects are what Enhanced turns on (common/rm_pres_table.h), as a preset writes them (VidRules_GfxValue) */
			return (light == VIDLIGHT_EFFECTS && rm_pres_row(VIDPRES_ENHANCED, cvar, &v) && v != 0.0f) ? "1" : "0";
		}
	}
	return NULL;
}

int
VidRules_Light(const char *renderer, int available, float presentation, const float sw[VIDRT_SWITCHES])
{
	const int pres = VidRules_PresentationIndex(presentation);
	int off = 1, effects = 1;

	if (pres == VIDPRES_RETRO && PresInForce(pres, renderer, available))
	{
		return VIDLIGHT_RETRO;
	}
	if (VidRules_Renderer(renderer) != VIDREF_METAL || !available)
	{
		return VIDLIGHT_OFF;
	}
	if (pres == VIDPRES_RTPRIMARY)
	{
		return VIDLIGHT_ALL;
	}
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		const int on = VidRules_RTEffective(i, renderer, available, presentation, sw[i]);

		off = off && !on;
		effects = effects && on == atoi(VidRules_LightValue(VIDLIGHT_EFFECTS, rt_controls[i].cvar));
	}
	return off ? VIDLIGHT_OFF : effects ? VIDLIGHT_EFFECTS : VIDLIGHT_SOME;
}

vidrule_t
VidRules_LightRule(int light, const char *renderer, int available, int modemask)
{
	if (VidRules_Renderer(renderer) != VIDREF_METAL)
	{
		return (vidrule_t){ 0, "needs the Metal renderer" };
	}
	if (!available && light > VIDLIGHT_OFF && light < VIDLIGHT_COUNT)
	{
		return (vidrule_t){ 0, "this device traces no rays" };
	}
	if (light == VIDLIGHT_ALL)
	{
		const vidrule_t mode = VidRules_PresentationMode(VIDPRES_RTPRIMARY, renderer, available, modemask);

		if (!mode.enabled)
		{
			return mode;
		}
	}
	if (light < 0 || light >= VIDLIGHT_COUNT)
	{
		return (vidrule_t){ light == -1, "Retro, off, effects or all light traced" };
	}
	return (vidrule_t){ VidRules_LightListed(light), lights[light].help };
}

/*
 * The tuning screen (TASK195). The defaults are ref_metal's (the scenes'
 * Cvar_Get); the debug view's row names r_rt_shadows_show, the first of
 * the views VidRules_DebugView lists.
 */
static const char *const tune_rays_names[] = { "1 ray", "2 rays", NULL };
static const char *const tune_hits_names[] = { "picture only", "map surfaces", NULL };
static const char *const tune_fx_names[] = { "none", "spatial", "temporal", "denoised", NULL };
static const char *const hdr_names[] = { "off", "on", NULL };
static const char *const tune_debug_names[] = { "none", "shadows", "sun", "AO", "water", "G-buffer", NULL };
static const char *const tune_debug_cvars[] = {
	NULL, "r_rt_shadows_show", "r_rt_sun_show", "r_rt_ao_show", "r_rt_water_show", "r_rt_gbuffer_show"
};
/* the effect (rt_controls' row) each debug view shows, -1 for none: the G-buffer's is no effect's */
static const int tune_debug_effects[] = { -1, RT_SHADOWS, RT_SUN, RT_AO, RT_WATER, -1 };

_Static_assert(ARRSIZE(tune_debug_effects) == ARRSIZE(tune_debug_cvars), "a debug view without its effect");

static int
DebugViewEffect(int v)
{
	return ((v > 0) && (v < ARRSIZE(tune_debug_effects))) ? tune_debug_effects[v] : -1;
}

/* the cvar first in each row: tests/check-cvar-docs.sh reads it as the row's name. A row that no page of these shows
   (VIDAT_ELSEWHERE) stays: a saved set holds it, and the A/B side compares it */
static const vidrt_control_t rt_tune[] = {
	{ "r_rt_sun_angles", "sun height", "55 45", CVAR_ARCHIVE, RT_SUN, 0.0f, 90.0f, 5.0f, "%.0f", NULL, 1, VIDAT_AMOUNTS + 1,
		"0 on the horizon, 90 overhead" },
	{ "r_rt_sun_angles", "sun direction", "55 45", CVAR_ARCHIVE, RT_SUN, 0.0f, 355.0f, 5.0f, "%.0f", NULL, 2,
		VIDAT_AMOUNTS + 2, "degrees round the map" },
	{ "r_rt_ao_rays", "AO rays", "2", CVAR_ARCHIVE, RT_AO, 1.0f, 2.0f, 1.0f, NULL, tune_rays_names, 0, VIDAT_RT + 7,
		"2 rays: less grain, more GPU time" },
	{ "r_rt_water_hits", "reflection source", "1", CVAR_ARCHIVE, RT_WATER, 0.0f, 1.0f, 1.0f, NULL, tune_hits_names, 0,
		VIDAT_RT + 9, "map surfaces costs more GPU time" },
	/* TASK59 slice 2b: RT7's accumulation (and the denoise and the reflections' blur it runs), 0 off;
	   up to the renderer's RM_RTT_ALPHA_MAX (0.98), in steps that hold the default 0.9 */
	{ "r_rt_temporal", "accumulate", "0.9", CVAR_ARCHIVE, VIDTUNE_EFFECT_ACCUM, 0.0f, 0.98f, 0.02f, "%.2f", NULL, 0,
		VIDAT_RT + 10, "blends the last frames' rays; 0 off" },
	{ "r_rt_flatlight", "flat light", "0", 0, -1, 0.0f, 1.0f, 0.05f, "%.2f", NULL, 0, VIDAT_ADVANCED + 2,
		"grey in place of the lightmaps" },
	{ "r_metalfx", "scaler", "0", CVAR_ARCHIVE, -1, 0.0f, 3.0f, 1.0f, NULL, tune_fx_names, 0, VIDAT_ELSEWHERE, NULL },
	{ "r_rt_shadows_show", "debug view", "0", 0, -1, 0.0f, 5.0f, 1.0f, NULL, tune_debug_names, VIDTUNE_PART_DEBUG,
		VIDAT_ADVANCED + 1, "one effect alone, while it is on" },
	/* TASK196 (HD5) */
	{ "r_hdr", "HDR", "0", CVAR_ARCHIVE, -1, 0.0f, 1.0f, 1.0f, NULL, hdr_names, 0, VIDAT_ELSEWHERE, NULL },
	{ "r_hdr_peak", "HDR peak", "4", CVAR_ARCHIVE, -1, VIDHDR_PEAK_MIN, VIDHDR_PEAK_MAX, VIDHDR_PEAK_STEP, "%.1f", NULL, 0,
		VIDAT_ELSEWHERE, NULL },
	/* TASK203: the 3D view's size under a scaler (the settings optimizer turns it) */
	{ "r_metalfx_scale", "3D resolution", "0", CVAR_ARCHIVE, -1, 0.0f, 1.0f, 0.05f, "%.2f", NULL, 0, VIDAT_ELSEWHERE, NULL },
};

int
VidRules_TuneNum(void)
{
	return ARRSIZE(rt_tune);
}

const vidrt_control_t *
VidRules_TuneControl(int i)
{
	if (i < 0 || i >= ARRSIZE(rt_tune))
	{
		return NULL;
	}
	return &rt_tune[i];
}

vidrule_t
VidRules_TuneItem(int i, const char *renderer, int available, int effect_on)
{
	const vidrt_control_t *c = VidRules_TuneControl(i);

	if (!c)
	{
		return (vidrule_t){ 0, "unknown item" };
	}
	if (VidRules_Renderer(renderer) != VIDREF_METAL)
	{
		return (vidrule_t){ 0, "needs the Metal renderer" };
	}
	if (!available)
	{
		return (vidrule_t){ 0, "this device traces no rays" };
	}
	if (c->effect >= 0 && !effect_on)
	{
		return (vidrule_t){ 0, (c->effect < ARRSIZE(turn_on)) ? turn_on[c->effect] : "turn on its effect first" };
	}
	if (c->effect == VIDTUNE_EFFECT_ACCUM && !effect_on)
	{
		return (vidrule_t){ 0, "turn on shadows, sun, AO or water first" };
	}
	return (vidrule_t){ 1, c->help };
}

int
VidRules_NumDebugViews(void)
{
	return ARRSIZE(tune_debug_cvars);
}

const char *
VidRules_DebugView(int v)
{
	if (v <= 0 || v >= ARRSIZE(tune_debug_cvars))
	{
		return NULL;
	}
	return tune_debug_cvars[v];
}

/* row i of the preset's cvars: the ray-tracing screen's rows, then the tuning rows that are values */
static const vidrt_control_t *
PresetRow(int i)
{
	int k = i - VidRules_RTNum();

	if (i < 0)
	{
		return NULL;
	}
	if (k < 0)
	{
		return VidRules_RTControl(i);
	}
	for (int j = 0; j < ARRSIZE(rt_tune); j++)
	{
		if (rt_tune[j].part == 2 || rt_tune[j].part == VIDTUNE_PART_DEBUG)
		{
			continue;
		}
		if (k-- == 0)
		{
			return &rt_tune[j];
		}
	}
	return NULL;
}

int
VidRules_PresetNum(void)
{
	int n = 0;

	while (PresetRow(n))
	{
		n++;
	}
	return n;
}

const char *
VidRules_PresetCvar(int i, const char **def)
{
	const vidrt_control_t *c = PresetRow(i);

	if (!c)
	{
		return NULL;
	}
	if (def)
	{
		*def = c->def;
	}
	return c->cvar;
}

int
VidRules_IsPresetCvar(const char *name)
{
	for (int i = 0; name && PresetRow(i); i++)
	{
		if (!strcmp(PresetRow(i)->cvar, name))
		{
			return 1;
		}
	}
	return 0;
}

const char *
VidRules_PresetNameError(const char *name)
{
	size_t len;

	if (!name || !name[0])
	{
		return "the name is empty";
	}
	len = strlen(name);
	if (len > VIDPRESET_MAXNAME)
	{
		return "the name is longer than 32 characters";
	}
	if (strstr(name, ".."))
	{
		return "the name holds \"..\"";
	}
	if (strchr(name, '/') || strchr(name, '\\'))
	{
		return "the name holds a slash";
	}
	if (name[0] == '.')
	{
		return "the name starts with a dot";
	}
	for (size_t i = 0; i < len; i++)
	{
		const char ch = name[i];

		if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
				ch == '_' || ch == '-'))
		{
			return "only letters, digits, '_' and '-'";
		}
	}
	return NULL;
}

/* TASK196 (HD5): the HDR items (vidrules.h) */
int
VidRules_HdrItem(const char *cvar)
{
	if (!cvar)
	{
		return -1;
	}
	if (!strcmp(cvar, "r_hdr"))
	{
		return VIDHDR_ITEM_ON;
	}
	if (!strcmp(cvar, "r_hdr_peak"))
	{
		return VIDHDR_ITEM_PEAK;
	}
	return -1;
}

/* mirror: rm_hdr_mode */
int
VidRules_HdrInForce(float hdr, float presentation)
{
	/* as rm_hdr_mode reads r_hdr: 1 is on, anything else off; Retro holds it off */
	return (hdr == 1.0f) && (VidRules_PresentationIndex(presentation) != VIDPRES_RETRO);
}

vidrule_t
VidRules_Hdr(int item, const char *renderer, vidplat_t plat, float headroom, float presentation, float hdr)
{
	if (item != VIDHDR_ITEM_ON && item != VIDHDR_ITEM_PEAK)
	{
		return (vidrule_t){ 0, "unknown item" };
	}
	if (VidRules_Renderer(renderer) != VIDREF_METAL)
	{
		return (vidrule_t){ 0, "HDR is a Metal renderer feature" };
	}
	if (!VidRules_PlatformHas(plat, PLATITEM_HDR))
	{
		return (vidrule_t){ 0, "no HDR on this platform" };	/* no menu has the item there */
	}
	if (VidRules_PresentationIndex(presentation) == VIDPRES_RETRO)
	{
		return (vidrule_t){ 0, "Retro is a 16-bit SDR look" };
	}
	if (!isfinite(headroom) || headroom < 0.0f)
	{
		return (vidrule_t){ 0, "the display's headroom is unavailable" };
	}
	if (!(headroom > 1.0f))
	{
		return (vidrule_t){ 0, "this display has no HDR" };
	}
	if (item == VIDHDR_ITEM_PEAK)
	{
		if (hdr != 1.0f)
		{
			return (vidrule_t){ 0, "HDR is off" };
		}
		return (vidrule_t){ 1, "held to the display's headroom" };
	}
	return (vidrule_t){ 1, "brighter than white, where it can" };
}

/* TASK332: the optimizer's result screen */
static const char *const optres_labels[VIDOPTRES_NCHOICES] = {
	"keep the result", "flip before / after", "cancel the run", "go back"
};

/* TASK338: the player's settings, timed before the first trial, meet the target by the search's rule (optsearch.c's
   Pass, stat <= target); none timed claims nothing */
static int
OptResYoursMeet(const vidoptres_in_t *in)
{
	return in->start_ms > 0 && OptSearch_Meets(in->start_ms, in->target_ms);
}

/* text from line *n on, wrapped at the last space that fits; *n is the next line after */
static void
OptResLine(char lines[VIDOPTRES_LINES][VIDOPTRES_LINELEN], int *n, const char *text)
{
	while (*n < VIDOPTRES_LINES && text && *text)
	{
		size_t len = strlen(text);

		if (len >= VIDOPTRES_LINELEN)
		{
			len = VIDOPTRES_LINELEN - 1;
			while (len > 0 && text[len] != ' ')
			{
				len--;
			}
			if (!len)
			{
				len = VIDOPTRES_LINELEN - 1;
			}
		}
		memcpy(lines[*n], text, len);
		lines[*n][len] = '\0';
		(*n)++;
		text += len;
		while (*text == ' ')
		{
			text++;
		}
	}
}

int
VidRules_OptimizeText(const vidoptres_in_t *in, char lines[VIDOPTRES_LINES][VIDOPTRES_LINELEN])
{
	char buf[160], stat[8];
	int n = 0;

	switch (in ? in->outcome : VIDOPTRES_NONE)
	{
		case VIDOPTRES_RUNNING:
			/* as many lines in the play of the player's settings as in a trial, which pays the same for them */
			if (in->trial > 0)
			{
				snprintf(buf, sizeof(buf), "optimizer: trial %d of at most %d", in->trial, in->rounds);
			}
			else if (in->yours)
			{
				snprintf(buf, sizeof(buf), "your settings, then at most %d trials", in->rounds);
			}
			else
			{
				snprintf(buf, sizeof(buf), "test run, yours, then up to %d trials",
					in->rounds);
			}
			OptResLine(lines, &n, buf);
			OptResLine(lines, &n, "to stop it: Esc, then cancel the run");
			return n;
		case VIDOPTRES_MET:
		case VIDOPTRES_NOTMET:
			if (in->stat > 0)
			{
				snprintf(stat, sizeof(stat), "p%d", in->stat);
			}
			else
			{
				snprintf(stat, sizeof(stat), "mean");
			}
			snprintf(buf, sizeof(buf), "target %.0f fps (%.1f ms, %s): %s", 1000.0f / in->target_ms, in->target_ms,
				stat, (in->outcome == VIDOPTRES_MET) ? "met" : "not met");
			OptResLine(lines, &n, buf);
			if (in->start_ms > 0)
			{
				snprintf(buf, sizeof(buf), "before: %.1f ms (%.0f fps)%s", in->start_ms,
					1000.0f / in->start_ms, OptResYoursMeet(in) ? ": meets it" : "");
				OptResLine(lines, &n, buf);
			}
			snprintf(buf, sizeof(buf), "%s: %.1f ms (%.0f fps)", (in->outcome == VIDOPTRES_MET) ? "result" : "closest", in->result_ms,
				(in->result_ms > 0) ? 1000.0f / in->result_ms : 0.0f);
			OptResLine(lines, &n, buf);
			if (in->kept)
			{
				OptResLine(lines, &n, "kept; undo: load set before-optimize");
			}
			else if (!in->nchanges)
			{
				OptResLine(lines, &n, "nothing to change: it is your settings");
			}
			else if (OptResYoursMeet(in))
			{
				snprintf(buf, sizeof(buf), "no change advised; in use: %s",
					in->side ? "the result" : "yours");
				OptResLine(lines, &n, buf);
			}
			else
			{
				snprintf(buf, sizeof(buf), "changes %d setting%s; in use: %s", in->nchanges,
					(in->nchanges == 1) ? "" : "s", in->side ? "the result" : "yours");
				OptResLine(lines, &n, buf);
			}
			return n;
		case VIDOPTRES_FAILED:
			OptResLine(lines, &n, "the run failed:");
			OptResLine(lines, &n, in->why);
			if (in->saved)
			{
				snprintf(buf, sizeof(buf), "the closest is saved as set %s", in->saved);
				OptResLine(lines, &n, buf);
			}
			OptResLine(lines, &n, "your settings are as they were");
			return n;
		case VIDOPTRES_CANCELLED:
			OptResLine(lines, &n, "the run was cancelled");
			OptResLine(lines, &n, "your settings are as they were");
			return n;
		default:
			OptResLine(lines, &n, "no run has ended yet");
			return n;
	}
}

/* a value read as a number, 0 when it is not one */
static int
OptResNumber(const char *v, float *f)
{
	char *end;

	if (!v || !v[0])
	{
		return 0;
	}
	*f = strtof(v, &end);
	return *end == '\0' && isfinite(*f);
}

/* a row's menu label; the scaler with MetalFX in its name, which its own page has in the title */
static const char *
OptResLabel(const vidrt_control_t *c)
{
	/* "reflection source: map surfaces -> picture only" is longer than the 40 letters of a small screen's line */
	if (c && !strcmp(c->cvar, "r_rt_water_hits"))
	{
		return "reflection";
	}
	return !strcmp(c->cvar, "r_metalfx") ? "MetalFX scaler" : c->label;
}

/* a row's value as its menu shows it: on/off for a switch, the step's name for a choice, else its format; the
   MetalFX in the names of the scaler and the scale, as in a row's label */
static void
OptResValue(const vidrt_control_t *c, const char *v, char *buf, size_t len)
{
	float f;
	int count = 0;

	if (!OptResNumber(v, &f))
	{
		snprintf(buf, len, "%s", v ? v : "");
		return;
	}
	if (!strcmp(c->cvar, "r_metalfx_scale") && VidRules_ScaleIndex(f) < VidRules_NumScales())
	{
		snprintf(buf, len, "%s", VidRules_ScaleName(VidRules_ScaleIndex(f)));
		return;
	}
	if (c->choices)
	{
		int i = -1;

		while (c->choices[count])
		{
			count++;
		}
		/* the AO scale's steps are sizes (VidRules_AOScaleIndex); every other choice counts from its minimum */
		if (!strcmp(c->cvar, "r_rt_ao_scale"))
		{
			i = VidRules_AOScaleIndex(f);
		}
		else if (f > c->min - 1.0f && f < c->min + (float)count)
		{
			/* range-checked first: a float out of int's range (a server may set 1e30) is undefined to convert */
			i = (int)floorf(f - c->min + 0.5f);
		}
		if (i >= 0 && i < count)
		{
			const char *name = !strcmp(c->cvar, "r_metalfx") ? VidRules_ScalerName(i) : NULL;

			snprintf(buf, len, "%s", name ? name : c->choices[i]);
			return;
		}
	}
	else if (c->effect < 0 && c->max == 0)
	{
		snprintf(buf, len, "%s", (f != 0) ? "on" : "off");
		return;
	}
	else if (c->format)
	{
		snprintf(buf, len, c->format, f);
		return;
	}
	snprintf(buf, len, "%s", v);
}

int
VidRules_OptimizeChanges(const char *const *before, const char *const *after, int n,
	char lines[][VIDOPTRES_LINELEN], int max)
{
	int count = 0;

	for (int i = 0; i < n; i++)
	{
		const vidrt_control_t *c = PresetRow(i);
		char b[RTPRESET_MAXVALUE], a[RTPRESET_MAXVALUE];
		float fb, fa;

		if (!c || !before[i] || !after[i])
		{
			continue;
		}
		if ((OptResNumber(before[i], &fb) && OptResNumber(after[i], &fa)) ? (fabsf(fb - fa) < 1e-4f) :
			!strcmp(before[i], after[i]))
		{
			continue;
		}
		if (count < max)
		{
			OptResValue(c, before[i], b, sizeof(b));
			OptResValue(c, after[i], a, sizeof(a));
			snprintf(lines[count], VIDOPTRES_LINELEN, "%s: %s -> %s", OptResLabel(c), b, a);
		}
		count++;
	}
	return count;
}

const char *
VidRules_OptimizeChoiceLabel(int choice)
{
	return (choice >= 0 && choice < VIDOPTRES_NCHOICES) ? optres_labels[choice] : NULL;
}

vidrule_t
VidRules_OptimizeChoice(int choice, const vidoptres_in_t *in)
{
	const int result = in && (in->outcome == VIDOPTRES_MET || in->outcome == VIDOPTRES_NOTMET);

	if (!in || choice < 0 || choice >= VIDOPTRES_NCHOICES)
	{
		return (vidrule_t){ 0, "not an item of this screen" };
	}
	switch (choice)
	{
		case VIDOPTRES_CANCEL:
			return (in->outcome == VIDOPTRES_RUNNING) ? (vidrule_t){ 1, "stops the run; nothing changes" } :
				(vidrule_t){ 0, "no run is on" };
		case VIDOPTRES_BACK:
			if (in->outcome == VIDOPTRES_RUNNING)
			{
				return (vidrule_t){ 1, "back to the run" };
			}
			return (result && !in->kept) ? (vidrule_t){ 1, "puts back the settings before the run" } :
				(vidrule_t){ 1, "closes this screen" };
		default:
			break;
	}
	/* keep and flip */
	if (in->outcome == VIDOPTRES_RUNNING)
	{
		return (vidrule_t){ 0, "a run is on" };
	}
	if (!result)
	{
		return (vidrule_t){ 0, "no result to keep" };
	}
	if (in->kept)
	{
		return (vidrule_t){ 0, "kept; undo: load set before-optimize" };
	}
	if (!in->nchanges)
	{
		return (vidrule_t){ 0, "nothing to change" };
	}
	return (choice == VIDOPTRES_KEEP) ? (vidrule_t){ 1, "makes the result your settings" } :
		(vidrule_t){ 1, "only shows your settings or the result" };
}

int
VidRules_OptimizeCursor(const vidoptres_in_t *in)
{
	/* TASK338: no change recommended, so not on keep */
	if (in && (in->outcome == VIDOPTRES_MET || in->outcome == VIDOPTRES_NOTMET) && OptResYoursMeet(in))
	{
		return VIDOPTRES_BACK;
	}
	for (int i = 0; i < VIDOPTRES_NCHOICES; i++)
	{
		if (VidRules_OptimizeChoice(i, in).enabled)
		{
			return i;
		}
	}
	return VIDOPTRES_BACK;
}

/*
 * The graphics presets (TASK354, TASK374, vidrules.h): the cvars a preset
 * sets. A value here is every preset's: upscaled textures (r_retexturing
 * loads the PNGs upscale_textures writes, where they are), MD5 models and
 * anisotropy 16 cost nothing that shows (docs/runbook/TASK374.md). NULL:
 * the look's own (gfx_looks), and for r_hdr Quality's on a display that can
 * show it (FIX534). The five ray tracing switches are the last rows: a save
 * of a build before TASK385 has none of them.
 */
static const vidgfx_row_t gfx_rows[VIDGFX_ROWS] = {
	/* cvar               restart  value  label            effect */
	{ "r_presentation",   1,     NULL,  "ray tracing",   0 },
	{ "r_metalfx",        0,     NULL,  "MetalFX",       0 },
	{ "r_metalfx_scale",  0,     NULL,  "MetalFX",       0 },
	{ "r_rt_denoiser",    0,     NULL,  "denoiser",      0 },
	{ "r_anisotropic",    0,     "16",  "anisotropy",    0 },
	{ "r_md5",            1,     "1",   "fine models",   0 },
	{ "r_retexturing",    1,     "1",   "fine textures", 0 },
	{ "r_hdr",            0,     NULL,  "HDR",           0 },
	{ "r_rt_shadows",     0,     NULL,  "ray tracing",   1 },
	{ "r_rt_sun",         0,     NULL,  "ray tracing",   1 },
	{ "r_rt_ao",          0,     NULL,  "ray tracing",   1 },
	{ "r_rt_water",       0,     NULL,  "ray tracing",   1 },
	{ "r_rt_gunshadow",   0,     NULL,  "ray tracing",   1 },
};
#define GFX_PRES 0	/* r_presentation's row */

/*
 * The looks, the best first, and the time of a frame of each, all measured
 * on one Apple M6, the GPU of speed 1: ms is the time at VIDGFX_REF_W x
 * VIDGFX_REF_H, fixed the part of it that does not shrink with the output,
 * and hdr what r_hdr 1 adds to ms. Every number that was measured for the
 * presets is here; docs/runbook/TASK374.md has the rates and their source.
 *
 * fixed is worked out from the times at two outputs, small at a quarter of
 * the pixels of large: (4 * small - large) / 3 (FIX536). A row marked "no
 * small" has no time at the smaller output, and takes the largest fixed of
 * its presentation: a longer time, so the cautious side.
 *
 * guess stands for fixed on a GPU whose speed is a guess (below). No such
 * GPU was timed at any size, so it keeps the larger part that the line
 * through two render scales at one output once gave, and at full size as
 * much more as keeps a guess from a heavier look than it gave before ms
 * went from 39.4 to 29.4 there.
 *
 * hdr is measured for Enhanced at full size and at 3/4; the others have the
 * cost of the one that is like them, with a scaler or without.
 *
 * The order, and that no look is drawn below 1/2 of the output's width, is
 * a judgement, for which no frames were compared; the owner's to change.
 *
 * The presentation is the light of a look, by r_presentation's values. "1",
 * Enhanced, is written as r_presentation 0 with the four switches that it
 * reads as on (VidRules_GfxValue): the renderer draws the same for both
 * (common/rm_pres_table.h), so the times hold.
 */
static const vidgfx_look_t gfx_looks[] = {
	/* presentation, scaler, scale, ms, fixed, guess, hdr */
	{ "3", 0, "1",      400.0, 1.5, 6.6, 2.1 },	/* no small; ms with the temporal scaler on, which the look leaves off */
	{ "3", 2, "0.75",   227.3, 0.9, 6.6, 3.8 },
	{ "3", 2, "0.6667", 181.8, 1.5, 6.6, 3.8 },	/* no small */
	{ "3", 2, "0.5",    104.2, 1.5, 6.6, 3.8 },
	{ "1", 0, "1",       29.4, 0.3, 8.5, 2.1 },
	{ "1", 2, "0.75",    25.3, 0.3, 7.4, 3.8 },	/* no small */
	{ "1", 2, "0.6667",  21.7, 0.3, 7.4, 3.8 },	/* no small */
	{ "1", 2, "0.5",     15.4, 0.0, 7.4, 3.8 },	/* fixed by the GPU's time in "optimize speed" */
	{ "0", 0, "1",       0.66, 0.0, 0.0, 2.1 },	/* no small; it is the last answer whatever its time */
};

/*
 * The speed of a GPU, as a share of the M6's, by r_gpu: its Apple family
 * and its name. The M6 is measured, and the M1 Max (TASK401), at 3456x2234
 * with HDR off: Enhanced had 0.52 of the M6's speed there at full size and
 * more below it, 0.66 at 1/2. One number stands for all of them, a little
 * under the smallest. It is that chip's alone: a smaller one of its family,
 * an M1 or an M1 Pro, has fewer GPU cores and was not measured. The M1 Max
 * itself is sold with 24 or 32 of them under one name (TASK401.md, "Limits").
 *
 * The M4 of an iPad Pro and the A17 Pro of an iPhone 15 Pro Max (TASK404)
 * were timed the same way, at 2384x1610 and 2442x1230, one run each. Their
 * names end in " GPU" there; a Mac's M4 has none, was not measured, and
 * keeps the guess. The iPad's Enhanced looks had 0.367 to 0.422 of the M6's
 * speed, the iPhone's 0.0998 at 3/4, and at 1/2 0.185 in the first minutes
 * and 0.110 after twenty.
 *
 * traced is what a Ray traced look keeps of that speed, or of the one that
 * was measured on the device. The M1 Max has no ray tracing in hardware: the
 * one such look that was timed on it, at 0.34 of the width, had 0.34 of the
 * M6's speed, about half of what Enhanced had at 1/2. With one number for
 * both Quality took Ray traced at 1/2 at 1920x1080, too slow for 30. The
 * iPad had 0.375 with Ray traced at 1/2, 0.9 of what Enhanced had there, and
 * the number is a little under that. The iPhone had 0.123, but nobody timed it
 * warm: 0.6 of that, what Enhanced at 1/2 kept, is 0.074, and the number is a
 * little under the share of it in 0.099.
 *
 * warms is 1 for a GPU that slows down as the device warms up: a speed that
 * "measure speed" took there in seconds counts for no more than the row's.
 *
 * The last two are guesses, meant to be cautious: a third of the M6's from
 * family 9 on, and below that as much less as the renderer's own default
 * height has fewer pixels there (rm_fx_default_rows: 720 lines, not 1080).
 */
static const struct { const char *name; int family; float speed, traced; int warms; } gfx_speeds[] = {
	{ "Apple M6", 0, 1.0f, 1.0f, 0 },
	{ "Apple M1 Max", 0, 0.51f, 0.5f, 0 },
	{ "Apple M4 GPU", 0, 0.36f, 0.85f, 0 },
	{ "Apple A17 Pro GPU", 0, 0.099f, 0.7f, 1 },
	{ NULL, 9, 1.0f / 3.0f, 1.0f, 0 },	/* not measured */
	{ NULL, 0, 4.0f / 27.0f, 1.0f, 0 },	/* not measured */
};

static const int gfx_targets[VIDGFX_COUNT] = { 120, 60, 30 };

int
VidRules_GfxNum(void)
{
	return ARRSIZE(gfx_rows);
}

const vidgfx_row_t *
VidRules_GfxRow(int i)
{
	return (i < 0 || i >= ARRSIZE(gfx_rows)) ? NULL : &gfx_rows[i];
}

const char *
VidRules_GfxName(int p)
{
	static const char *names[] = { "Performance", "Balanced", "Quality", "Custom" };

	return (p < 0 || p > VIDGFX_CUSTOM) ? NULL : names[p];
}

int
VidRules_GfxTarget(int p)
{
	return (p < 0 || p >= VIDGFX_COUNT) ? 0 : gfx_targets[p];
}

const vidgfx_look_t *
VidRules_GfxLook(int look)
{
	return (look < 0 || look >= ARRSIZE(gfx_looks)) ? NULL : &gfx_looks[look];
}

/* the row of gfx_speeds for r_gpu, the last one for a GPU that is not known */
static int
GfxSpeedRow(const char *gpu)
{
	const int family = gpu ? atoi(gpu) : 0;
	const char *name = gpu ? strchr(gpu, ' ') : NULL;

	for (int i = 0; i < ARRSIZE(gfx_speeds) - 1; i++)
	{
		if (gfx_speeds[i].name ? (name && !strcmp(name + 1, gfx_speeds[i].name)) : family >= gfx_speeds[i].family)
		{
			return i;
		}
	}
	return ARRSIZE(gfx_speeds) - 1;
}

float
VidRules_GfxSpeed(const char *gpu)
{
	const float speed = gfx_speeds[GfxSpeedRow(gpu)].speed;

	return VidRules_GfxGuessed(gpu) ? -speed : speed;
}

float
VidRules_GfxTraced(const char *gpu)
{
	return gfx_speeds[GfxSpeedRow(gpu)].traced;
}

int
VidRules_GfxGuessed(const char *gpu)
{
	return gfx_speeds[GfxSpeedRow(gpu)].name == NULL;
}

double
VidRules_GfxTime(int look, float speed, int w, int h, int hdr)
{
	const vidgfx_look_t *l = VidRules_GfxLook(look);
	const double share = (w > 0 && h > 0) ? (double)w * h / ((double)VIDGFX_REF_W * VIDGFX_REF_H) : 1.0;
	double fixed;

	if (!l || !(fabsf(speed) > 0.0f))	/* a NaN too */
	{
		return HUGE_VAL;
	}
	fixed = (speed < 0.0f) ? l->guess : l->fixed;
	return (fixed + (l->ms - fixed + (hdr ? l->hdr : 0.0)) * share) / fabsf(speed);
}

/* capability, never speed (decision 0014): the presentation's own item offers it, and a smaller view has a scaler; a
   mask of 0 is not known */
static int
GfxRuns(const vidgfx_look_t *l, int available, int modemask)
{
	return VidRules_PresentationMode(atoi(l->presentation), "metal", available, modemask).enabled &&
		(!l->metalfx || !modemask || rm_fx_fallback(l->metalfx, (unsigned)modemask));
}

int
VidRules_GfxFit(int p, float speed, float traced, int w, int h, int available, int modemask)
{
	const double most = 1000.0 / ((p < 0 || p >= VIDGFX_COUNT) ? gfx_targets[0] : gfx_targets[p]);
	int look = 0;

	while (look < ARRSIZE(gfx_looks) - 1 && (!GfxRuns(&gfx_looks[look], available, modemask) ||
		VidRules_GfxTime(look, (atoi(gfx_looks[look].presentation) == VIDPRES_RTPRIMARY) ? speed * traced : speed, w, h,
			p == VIDGFX_QUALITY) > most))
	{
		look++;
	}
	return look;
}

int
VidRules_GfxHdr(int p, int on, int display)
{
	return (p != VIDGFX_QUALITY) ? 0 : (on && display) ? 1 : VIDGFX_HDR_ANY;
}

const char *
VidRules_GfxValue(int look, int i, int modemask, int hdr)
{
	static const char *const modes[] = { "0", "1", "2", "3" };
	const vidgfx_row_t *r = VidRules_GfxRow(i);
	const vidgfx_look_t *l = VidRules_GfxLook(look);

	if (!r || !l || r->value)
	{
		return (r && l) ? r->value : NULL;
	}
	if (!strcmp(r->cvar, "r_presentation"))
	{
		return (atoi(l->presentation) == VIDPRES_ENHANCED) ? modes[VIDPRES_STOCK] : l->presentation;
	}
	if (r->effect)
	{
		const int pres = atoi(l->presentation);
		float v;

		/* Enhanced is what its table turns on, written; a switch that Ray traced decides itself is the player's */
		return !rm_pres_row(pres, r->cvar, &v) ? modes[0] : (pres == VIDPRES_ENHANCED) ? modes[v != 0.0f] : NULL;
	}
	if (!strcmp(r->cvar, "r_metalfx"))
	{
		/* the scaler this GPU runs for the one asked (FIX439): the renderer writes nothing back */
		return modes[modemask ? rm_fx_fallback(l->metalfx, (unsigned)modemask) : l->metalfx];
	}
	if (!strcmp(r->cvar, "r_metalfx_scale"))
	{
		return l->scale;
	}
	if (!strcmp(r->cvar, "r_hdr"))
	{
		return (hdr == VIDGFX_HDR_ANY) ? NULL : modes[hdr != 0];
	}
	/* the denoiser: Stock draws no ray-traced effect, so it is the player's */
	return strcmp(l->presentation, "0") ? "1" : NULL;
}

/* a cvar's text as a number: 0 and no number for "" or trailing text */
static int
GfxNumber(const char *s, double *v)
{
	char *end;

	if (!s || !*s)
	{
		return 0;
	}
	*v = strtod(s, &end);
	return (*end == '\0') && isfinite(*v);
}

/* the same number, or the same text where it is none */
int
VidRules_GfxSame(const char *have, const char *want)
{
	double a, b;

	return (have && want && *have && !strcmp(have, want)) ||
		(GfxNumber(have, &a) && GfxNumber(want, &b) && fabs(a - b) <= 1e-4);
}

int
VidRules_GfxMeans(int i, const char *have, const char *want)
{
	const vidgfx_row_t *r = VidRules_GfxRow(i);
	double a, b;

	/* r_md5 and r_retexturing: any number but 0 is on, as their readers and their rows have it */
	return VidRules_GfxSame(have, want) || (r && r->value && r->restart &&
		GfxNumber(have, &a) && GfxNumber(want, &b) && (a != 0.0) == (b != 0.0));
}

const char *
VidRules_GfxHeld(int look, int i, int modemask, int hdr, const char *pres)
{
	const vidgfx_row_t *r = VidRules_GfxRow(i);
	const vidgfx_look_t *l = VidRules_GfxLook(look);

	if (r && l && atoi(l->presentation) == VIDPRES_ENHANCED && VidRules_GfxSame(pres, l->presentation))
	{
		if (i == GFX_PRES)
		{
			return l->presentation;
		}
		if (rm_pres_row(VIDPRES_ENHANCED, r->cvar, NULL))
		{
			return NULL;
		}
	}
	return VidRules_GfxValue(look, i, modemask, hdr);
}

int
VidRules_GfxMark(const char *const *values, int look, int i, int available, int modemask, int hdr)
{
	const vidgfx_row_t *r = VidRules_GfxRow(i);
	const vidgfx_look_t *l = VidRules_GfxLook(look);
	const char *want;

	if (!r || !l)
	{
		return 0;
	}
	want = VidRules_GfxHeld(look, i, modemask, hdr, values[GFX_PRES]);
	if (!want)
	{
		/* a switch that the look's presentation decides is the preset's as long as that is in force */
		return r->effect && VidRules_GfxSame(values[GFX_PRES], l->presentation) &&
			rm_pres_row(atoi(l->presentation), r->cvar, NULL);
	}
	return VidRules_GfxMeans(i, values[i], want) ? 1 : (r->effect && !available) ? 0 : -1;
}

int
VidRules_GfxHolds(const char *const *values, int look, int available, int modemask, int hdr)
{
	for (int i = 0; i < ARRSIZE(gfx_rows); i++)
	{
		if (VidRules_GfxMark(values, look, i, available, modemask, hdr) < 0)
		{
			return 0;
		}
	}
	return VidRules_GfxLook(look) != NULL;
}

int
VidRules_GfxButFor(int p, const int *marks, char *out, size_t len)
{
	const char *first = NULL;
	int n = 0;

	for (int i = 0; i < ARRSIZE(gfx_rows); i++)
	{
		int seen = marks[i] >= 0;

		for (int k = 0; k < i; k++)
		{
			seen |= marks[k] < 0 && !strcmp(gfx_rows[k].label, gfx_rows[i].label);
		}
		if (!seen)
		{
			first = first ? first : gfx_rows[i].label;
			n++;
		}
	}
	if (!n || !VidRules_GfxName(p))
	{
		return 0;
	}
	if (n == 1)
	{
		snprintf(out, len, "%s but for: %s", VidRules_GfxName(p), first);
	}
	else
	{
		snprintf(out, len, "%s but for %d settings", VidRules_GfxName(p), n);
	}
	return n;
}

vidrule_t
VidRules_GfxPreset(int p, const char *renderer, int available, int modemask)
{
	static const char *const notes[3][VIDGFX_COUNT] = {
		{ "aims at 120 frames a second", "aims at 60 frames a second", "aims at 30 frames a second" },
		{ "120 fps, no ray tracing", "60 fps, no ray tracing", "30 fps, no ray tracing" },
		{ "120 fps, no temporal scaler", "60 fps, no temporal scaler", "30 fps, no temporal scaler" },
	};

	if (p < -1 || p > VIDGFX_CUSTOM)
	{
		return (vidrule_t){ 0, "unknown preset" };
	}
	if (VidRules_Renderer(renderer) != VIDREF_METAL)
	{
		return (vidrule_t){ 0, "presets are Metal renderer settings" };
	}
	if (p == -1)
	{
		return (vidrule_t){ 1, "sets several settings as you leave" };
	}
	if (p == VIDGFX_CUSTOM)
	{
		return (vidrule_t){ 1, "your own settings" };
	}
	/* what the device lacks for the better looks */
	return (vidrule_t){ 1, notes[!available ? 1 : (modemask && !(modemask & VIDMFX_TEMPORAL)) ? 2 : 0][p] };
}

/* the first word of the save; that of a build before the switches were in the table has r_presentation's number */
static int
GfxWordOf(int p, int look, int hdr, int older, char *out, size_t len)
{
	static const char *const lights[VIDPRES_COUNT] = { "off", "effects", "retro", "all" };
	const vidgfx_look_t *l = VidRules_GfxLook(look);
	const int n = l ? snprintf(out, len, VIDGFX_WORD "%d:%s:%s%s", p, older ? l->presentation : lights[atoi(l->presentation)],
		l->scale, hdr ? ":hdr" : "") : -1;

	return n > 0 && (size_t)n < len;
}

int
VidRules_GfxWord(int p, int look, int hdr, char *out, size_t len)
{
	return GfxWordOf(p, look, hdr, 0, out, len);
}

/* VidRules_GfxApplied for the words of this build, or of an older one */
static int
GfxReadWord(const char *saved, int *look, int *hdr, int older)
{
	const size_t n = strlen(VIDGFX_WORD), len = saved ? strcspn(saved, " ") : 0;
	int p;

	*look = -1;
	*hdr = 0;
	if (len <= n || strncmp(saved, VIDGFX_WORD, n) || saved[n] < '0' || saved[n] >= '0' + VIDGFX_COUNT)
	{
		return -1;
	}
	p = saved[n] - '0';
	if (len == n + 1)
	{
		return older ? p : -1;	/* with no look: only an older build's */
	}
	/* each look, and for Quality each with HDR turned on */
	for (int k = 0; k < ARRSIZE(gfx_looks) * ((p == VIDGFX_QUALITY) ? 2 : 1); k++)
	{
		const int l = k % ARRSIZE(gfx_looks), on = k / ARRSIZE(gfx_looks);
		char word[VIDGFX_WORDLEN];

		if (GfxWordOf(p, l, on, older, word, sizeof(word)) && strlen(word) == len && !strncmp(saved, word, len))
		{
			*look = l;
			*hdr = on;
			return p;
		}
	}
	return -1;
}

int
VidRules_GfxApplied(const char *saved, int *look, int *hdr)
{
	const int p = GfxReadWord(saved, look, hdr, 0);

	return (p >= 0) ? p : GfxReadWord(saved, look, hdr, 1);
}

int
VidRules_GfxOlder(const char *saved)
{
	int look, hdr;

	return saved && saved[0] && GfxReadWord(saved, &look, &hdr, 0) < 0;
}

int
VidRules_GfxSaveText(const char *const *values, char *out, size_t len)
{
	size_t used = 0;

	if (!out || !len)
	{
		return 0;
	}
	out[0] = '\0';
	for (int i = 0; i < ARRSIZE(gfx_rows); i++)
	{
		double v;
		int n;

		if (!GfxNumber(values[i], &v))
		{
			continue;   /* no value (not registered): nothing to bring back */
		}
		n = snprintf(out + used, len - used, "%s%s=%s", used ? " " : "", gfx_rows[i].cvar, values[i]);
		if (n < 0 || (size_t)n >= len - used)
		{
			out[0] = '\0';
			return 0;
		}
		used += (size_t)n;
	}
	return 1;
}

int
VidRules_GfxSavedValue(const char *saved, int i, char *out, size_t len)
{
	const vidgfx_row_t *r = VidRules_GfxRow(i);
	const size_t nl = r ? strlen(r->cvar) : 0;
	const char *s = saved;

	if (!r || !s || !out || !len)
	{
		return 0;
	}
	while (*s)
	{
		const char *end = strchr(s, ' ');
		const size_t wl = end ? (size_t)(end - s) : strlen(s);

		if (wl > nl + 1 && !strncmp(s, r->cvar, nl) && s[nl] == '=' && wl - nl - 1 < len &&
			wl - nl - 1 < VIDGFX_VALUELEN)
		{
			char v[VIDGFX_VALUELEN];
			double d;

			memcpy(v, s + nl + 1, wl - nl - 1);
			v[wl - nl - 1] = '\0';
			if (!GfxNumber(v, &d))
			{
				return 0;
			}
			memcpy(out, v, wl - nl);
			return 1;
		}
		s += wl;
		while (*s == ' ')
		{
			s++;
		}
	}
	return 0;
}

/* a speed that a GPU can have; not true of a NaN */
static int
GfxSpeedSane(double speed)
{
	return speed >= 1.0 / VIDGFX_SPEED_MOST && speed <= VIDGFX_SPEED_MOST;
}

double
VidRules_GfxMeasured(unsigned long frames, double busy_ms, int w, int h)
{
	double speed;

	if (frames < VIDGFX_SPEED_FRAMES || !(busy_ms > 0.0) || w <= 0 || h <= 0)
	{
		return 0.0;
	}
	speed = VidRules_GfxTime(VIDGFX_SPEED_LOOK, 1.0f, w, h, 0) * (double)frames / busy_ms;
	return GfxSpeedSane(speed) ? speed : 0.0;
}

int
VidRules_GfxSpeedText(double speed, const char *gpu, char *out, size_t len)
{
	int n;

	if (!GfxSpeedSane(speed) || !gpu || !*gpu)
	{
		return 0;
	}
	for (const char *c = gpu; *c; c++)
	{
		/* what the line of config.cfg cannot hold */
		if (*c == '"' || (unsigned char)*c < ' ')
		{
			return 0;
		}
	}
	/* six digits: 1/64 is written whole, so all that is sane stays so */
	n = snprintf(out, len, "%.6f " VIDGFX_SPEED_MARK " %s", speed, gpu);
	return n > 0 && (size_t)n < len;
}

double
VidRules_GfxSpeedKept(const char *text, const char *gpu)
{
	static const char mark[] = " " VIDGFX_SPEED_MARK " ";
	const size_t n = text ? strspn(text, "0123456789.") : 0;
	const int row = GfxSpeedRow(gpu);
	char num[VIDGFX_VALUELEN];
	double v;

	if (!n || n >= sizeof(num) || strncmp(text + n, mark, sizeof(mark) - 1) || !gpu || !*gpu ||
		strcmp(text + n + sizeof(mark) - 1, gpu))
	{
		return 0.0;
	}
	memcpy(num, text, n);
	num[n] = '\0';
	if (!GfxNumber(num, &v) || !GfxSpeedSane(v))
	{
		return 0.0;
	}
	return (gfx_speeds[row].warms && v > gfx_speeds[row].speed) ? gfx_speeds[row].speed : v;
}

int
VidRules_GfxTwin(int p, const int looks[VIDGFX_COUNT])
{
	/* the nearest: the one above, then the one below, then the rest */
	const int order[] = { p + 1, p - 1, p + 2, p - 2 };

	for (int i = 0; p >= 0 && p < VIDGFX_COUNT && i < ARRSIZE(order); i++)
	{
		if (order[i] >= 0 && order[i] < VIDGFX_COUNT && looks[order[i]] == looks[p])
		{
			return order[i];
		}
	}
	return -1;
}
