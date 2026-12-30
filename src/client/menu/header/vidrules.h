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
 * What the video menu shows for each renderer (TASK112): which items
 * apply, the reason of those that do not, and the cvar each one sets.
 * Pure functions of the renderer's name, the mask of the MetalFX modes
 * the GPU has (r_metalfx_modes) and the scaler chosen in the menu, so
 * that the unit tests run them. An item that does not apply is greyed
 * with its reason, never hidden. The mask is advisory: the renderer
 * stays the authority on what it runs.
 *
 * =======================================================================
 */

#ifndef CL_MENU_VIDRULES_H
#define CL_MENU_VIDRULES_H

#include <stddef.h>   /* size_t, so the header stands alone (the parity tests copy it) */

typedef enum
{
	VIDREF_UNKNOWN,
	VIDREF_METAL
} vidref_t;

/* The renderer-specific items of the video menu. */
typedef enum
{
	VIDITEM_INTENSITY,
	VIDITEM_OVERBRIGHT,
	VIDITEM_MINLIGHT,
	VIDITEM_COLORLIGHT,
	VIDITEM_FILTER,
	VIDITEM_MFX_SCALER,
	VIDITEM_MFX_SCALE,
	VIDITEM_DENOISER,
	VIDITEM_COLORSPACE, /* TASK121: the Metal layer's colour space, metal_colorspace */
	VIDITEM_COUNT
} viditem_t;

/* The bits of r_metalfx_modes. */
#define VIDMFX_OFF     1
#define VIDMFX_SPATIAL 2
#define VIDMFX_TEMPORAL 4
#define VIDMFX_DENOISED 8
#define VIDMFX_INTERP  16
#define VIDMFX_ALL     31

typedef struct
{
	int enabled;
	/* the reason when the item is greyed, a note about it (or NULL) when not; one line */
	const char *text;
} vidrule_t;

#define VIDRULE_MAXTEXT 40	/* the letters of a line at the bottom of the smallest panel, 320 units wide */
#define VIDRULE_MAXNAME 18	/* of a name left of the cursor, */
#define VIDRULE_MAXVALUE 19	/* and of a value right of it */

/*
 * The platforms the menus are drawn for (TASK384). The menus ask here, and
 * nowhere else, what the platform has: an item it does not have is not
 * added to its page and leaves no gap (VidRules_Row). One that it has and
 * this device cannot do is greyed, with the reason as its help line.
 */
typedef enum
{
	VIDPLAT_MAC,	/* and every other desktop */
	VIDPLAT_IOS,	/* iPhone and iPad */
	VIDPLAT_TVOS,
	VIDPLAT_VISIONOS,
	VIDPLAT_COUNT
} vidplat_t;

/* the items, values and lines of the menus that not every platform has */
typedef enum
{
	PLATITEM_QUIT,	/* the main menu's quit */
	PLATITEM_SCREEN,	/* video mode, fullscreen, vertical sync and the "apply" they wait for */
	PLATITEM_TOUCH,	/* touch controls, their size, left-handed */
	PLATITEM_ADDRESSBOOK,	/* the address book, typed */
	PLATITEM_FILESCALERS,	/* MetalFX and VideoToolbox as makers of texture files */
	PLATITEM_HDR,	/* HDR and its peak, and HDR as a thing the optimizer ranks */
	PLATITEM_TEMPORAL,	/* the scalers "temporal" and "denoised", the denoiser "MetalFX", and "denoising" as a rank */
	PLATITEM_EMPTYBAR,	/* the black bar where no help line is */
	PLATITEM_COUNT
} platitem_t;

vidplat_t VidRules_Platform(void);	/* the platform of the build, or what a test has set */
void VidRules_SetPlatform(vidplat_t plat);	/* for the tests: nothing in the game calls it */
int VidRules_PlatformHas(vidplat_t plat, platitem_t item);	/* 0 for one that is not known */
int VidRules_Has(platitem_t item);	/* on VidRules_Platform's */
int VidRules_Row(platitem_t item, int height);	/* the height of the item's row: 0 where it is not there */

vidref_t VidRules_Renderer(const char *name);

/* enabled and the reason or note of an item; an unknown item is greyed.
   scaler is the MetalFX scaler's index for the MetalFX items, for
   VIDITEM_COLORSPACE whether r_hdr 1 is in force (VidRules_HdrInForce), and
   for VIDITEM_DENOISER whether ray tracing is on (VidRules_Light). */
vidrule_t VidRules_Item(viditem_t item, const char *renderer, int modemask, int scaler);

/* the cvar an item sets under this renderer, NULL when it sets none */
const char *VidRules_Cvar(viditem_t item, const char *renderer);

/*
 * TASK335 slice D: how a change that the player makes in the menu to a cvar
 * applies. This is the one place that decides it: the items, their texts,
 * the audit table and the cvar list say what it says (docs/menus/AUDIT.md,
 * doc/040_cvarlist.md; tests/menu/videomenu_test.c compares them).
 * NOW: the renderer takes the change in its frame. LEAVE: it reads the
 * value only as it starts, so it restarts by itself when the player leaves
 * the page. APPLY: the change may leave an unusable screen, so it waits for
 * "apply", and is undone unless the player then says yes. VidRules_LeaveCvar
 * gives the cvars that are LEAVE under some renderer, NULL past the last.
 */
typedef enum
{
	VIDAPPLY_NOW,
	VIDAPPLY_LEAVE,
	VIDAPPLY_APPLY
} vidapply_t;

#define VIDLEAVE_NUM 6
/* the cvars that are APPLY, by number */
enum { VIDSCREEN_RENDERER, VIDSCREEN_MODE, VIDSCREEN_FULLSCREEN, VIDSCREEN_NUM };

vidapply_t VidRules_Applies(const char *cvar, const char *renderer);
/* the item's status line that says it, at most 40 characters */
const char *VidRules_AppliesText(const char *cvar, const char *renderer);
const char *VidRules_LeaveCvar(int i);
const char *VidRules_ScreenCvar(int i);

/* whether the GPU has scaler mode 0 (off) to 3 (denoised) */
int VidRules_ScalerModeAvailable(int modemask, int mode);

/* The scaler list was moved from index prev to index cur: cur when the GPU
   has that mode, else the next mode the GPU has in the direction of the move,
   else prev. Never a mode the GPU lacks, never out of 0 to 3. */
int VidRules_ScalerStep(int modemask, int prev, int cur);

/* the internal scale steps: index 0 is auto (the cvar's 0); returns the
   index nearest a cvar value, or VidRules_NumScales() for none within reach (custom) */
int VidRules_NumScales(void);
float VidRules_ScaleValue(int index);
int VidRules_ScaleIndex(float value);
/* TASK332: the names the Video options menu gives the scale steps (auto to full) and the scalers (off to
   denoised); NULL past the last */
const char *VidRules_ScaleName(int index);
const char *VidRules_ScalerName(int index);

/* What the menu reads from cvars, as the index it shows. r_metalfx_modes as
   a mask (a value that is not one, or not finite, is no mode; a fraction is
   truncated); r_metalfx as a scaler index 0 to 3 (a fraction is truncated,
   above 3 is 3, below 1 or not finite is 0); r_rt_denoiser as 0 to 2 in the same way. */
int VidRules_ModeMask(float value);
int VidRules_ScalerIndex(float value);

/* the scaler that runs for that one (VidRules_ScalerIndex) on a GPU with modemask: a mode that it lacks falls back; 0 for
   none */
int VidRules_ScalerRuns(int scaler, int modemask);
int VidRules_DenoiserIndex(float value);

/* TASK158: r_rt_water_hits as the renderer reads it, 1 (world space) from 1
   up, 0 (screen space) below 1 or not finite. */
int VidRules_WaterHitsIndex(float value);

/* The ray-traced AO's items (TASK157), read as the renderer reads the cvars:
   r_rt_ao_scale as index 0 (full), 1 (1/2) or 2 (1/3), the nearest to
   1 / value (1.5 goes to 2, 2.5 to 2), the default 1/2 for 0, below 0, or
   not finite, and the value of each index (1/2 for one out of range);
   r_rt_ao_rays as index 0 (1 ray) or 1 (2 rays), the nearest, 2 rays when not
   finite. */
int VidRules_NumAOScales(void);
float VidRules_AOScaleValue(int index);
int VidRules_AOScaleIndex(float value);
int VidRules_AORaysIndex(float value);

/*
 * The ray-tracing screen (TASK194): its controls, one row each, in the
 * order the screen shows them. A switch (effect -1) turns a pass on or
 * off; a slider tunes one and needs the switch at row effect on. flags is
 * what the menu registers the cvar with: CVAR_ARCHIVE, so a value set
 * here is saved with the configuration (tests/unit/test_vidrules.c
 * proves the round trip). def is the renderer's own default.
 */
typedef struct
{
	const char *cvar;
	const char *label;
	const char *def;
	int flags;
	int effect;         /* -1 for a switch, else the row of its switch */
	float min, max, step;   /* a slider's range and step; 0 for a switch */
	const char *format;     /* a slider's value as printed */
	const char *const *choices;   /* NULL, or the names of a choice row's steps (a spin control, not a slider) */
	int part;           /* TASK195: 0 the whole value, 1 or 2 its first or second word, 3 the debug view */
	int at;             /* TASK388: its place, VIDAT_RT, VIDAT_AMOUNTS or VIDAT_ADVANCED and the number of the row there from 1
						   up; VIDAT_ELSEWHERE: the setting's one row is on another page, and this one is kept for the
						   saved sets and the A/B side */
	const char *help;   /* the line of the row where nothing greys it */
} vidrt_control_t;

/* the three pages that show rows of rt_controls and rt_tune: "Ray tracing", its "amounts...", and "Video: advanced" */
#define VIDAT_ELSEWHERE 0
#define VIDAT_RT 100
#define VIDAT_AMOUNTS 200
#define VIDAT_ADVANCED 300
#define VIDAT_ROWS 16   /* a place is one of 1 to this */

int VidRules_RTNum(void);
/* row i, NULL out of range */
const vidrt_control_t *VidRules_RTControl(int i);

/*
 * Row i of the screen, and its "reset to defaults" for i == -1:
 * available is whether the device traces rays (r_rt_available, which
 * ref_metal sets at start), effect_on whether the row's switch is on
 * (ignored for a switch and the reset). Greyed with the reason when the
 * renderer is not metal, when the device has no ray tracing, and for a
 * slider while its effect is off.
 */
vidrule_t VidRules_RTItem(int i, const char *renderer, int available, int effect_on);

/*
 * The presentation item of the video menu (TASK183,
 * docs/plans/presentation-modes.md): r_presentation, one archived
 * integer whose values are never renumbered. VidRules_Presentation is the
 * menu's row: cvar, label, default, flags and the names of the modes
 * by the menu's words, in the order of their values: off (Stock), effects
 * (Enhanced), Retro and all light (Ray traced).
 */
#define VIDPRES_STOCK 0
#define VIDPRES_ENHANCED 1
#define VIDPRES_RETRO 2
#define VIDPRES_RTPRIMARY 3
#define VIDPRES_COUNT 4

const vidrt_control_t *VidRules_Presentation(void);

/* r_presentation as the menu's index: a fraction truncated, 0 (stock) for one that is no mode or not finite */
int VidRules_PresentationIndex(float value);

/*
 * Whether mode can be chosen, and the reason when not; mode -1 is the
 * item itself. Every mode is shown; one that does not apply is greyed
 * with its reason: off Metal "ref_metal only"; Enhanced and Ray traced
 * "needs ray tracing" where the device has none (available,
 * r_rt_available 0); Ray traced "needs the MetalFX temporal scaler" on a
 * GPU without it (modemask, VidRules_ModeMask's; 0 is a mask not
 * published yet, which greys nothing). Retro needs neither. An unknown mode is greyed. The
 * presets (VidRules_GfxFit) and the optimizer's presentation row
 * (vidopt_in_t's pres_why) ask this rule too.
 */
vidrule_t VidRules_PresentationMode(int mode, const char *renderer, int available, int modemask);

/*
 * The ray-tracing screen's switches under the presentation in use (the
 * plan's section 2.3). VidRules_RTOverridden: whether the mode decides
 * row i (Enhanced: shadows, sun, ambient occlusion, water), read from the
 * renderer's own table (src/client/refresh/metal/common/rm_pres_table.h,
 * TASK237) where the renderer runs the mode.
 * VidRules_RTEffective: the switch as the renderer runs it, the mode's
 * value not 0 when the mode decides it, else user (the cvar's value) not
 * 0. tests/metal/rm_pres_parity_test.c holds both to the renderer's
 * rm_pres_value. The VIDPRES_ values are the renderer's RM_PRES_ ones.
 * VidRules_RTRow is
 * VidRules_RTItem under the mode: a switch the mode decides is greyed
 * (VidRules_DecidedText), a slider is live while its effect is on as
 * run, effect_user being the cvar of its switch. Mode 0 is VidRules_RTItem.
 * TASK188: Ray traced (RT-primary), wherever the device traces rays on
 * Metal, decides the same four switches (shadows, sun and AO off, the
 * water on); RTRow greys them and the sliders of the three it reads off
 * with VidRules_DecidedText, and leaves the gun shadow and the water's
 * sliders the user's. TASK388: RTRow greys no switch under Enhanced: the
 * menu writes that one as switches when one of them is moved.
 */
int VidRules_RTOverridden(int i, const char *renderer, int available, float presentation);
/*
 * Under Retro (TASK197, plan call P8) the mode reads the five switches
 * (the four effects and the gun shadow) and r_metalfx as off, whatever
 * the device: RTOverridden is true for the switches, RTEffective gives 0,
 * RTRow greys the switches and their tuning rows with VidRules_DecidedText.
 * VidRules_TuneOverridden is the same for row i of the tuning screen:
 * under Retro the scaler, its scale, the accumulation and the rows of an
 * effect; under Ray traced the rows of the sun and of ambient occlusion;
 * under modes 0 and 1 none. TASK241: RTRow and TuneOverridden name no
 * mode's rows: a row is the mode's where its table has the row's cvar, or
 * reads off what the row acts on.
 */
int VidRules_TuneOverridden(int i, const char *renderer, int available, float presentation);

/* TASK197: whether Retro reads r_metalfx as 0, so the main menu's MetalFX scaler and scale items are greyed, with VidRules_DecidedText */
int VidRules_MetalFXOverridden(const char *renderer, float presentation);

/*
 * TASK190 slice 3: the r_metalfx the presentation reads in place of the
 * user's, as ref_metal's overlay does (rm_pres_fx), or -1 when the user's
 * value stands. Retro reads 0 on Metal, whatever the device. Ray traced,
 * where it runs (Metal, ray tracing available), reads 0 on a GPU without
 * the temporal scaler (modemask, VidRules_ModeMask's, lacks
 * VIDMFX_TEMPORAL), else 2, the temporal scaler, while the view is scaled
 * down (r_metalfx_scale, scale, not a finite value from 1 up: the menu
 * counts the default as scaled down); at a scale of 1 or more the user's.
 * Ray traced also reads 0 while the tuning screen's debug view debugview
 * (VidRules_DebugView's numbering, 0 for none) is one the mode draws, the
 * view of an effect it runs (the water's): the renderer draws a
 * development view unscaled (rm_rtfx_show_asked).
 * *why, when not NULL, gets the scaler item's reason line for a decided
 * value, else NULL.
 */
int VidRules_MetalFXDecided(const char *renderer, int available, float presentation, int modemask, float scale,
	int debugview, const char **why);
int VidRules_RTEffective(int i, const char *renderer, int available, float presentation, float user);
/*
 * FIX270: whether ambient occlusion runs, as ref_metal reads r_rt_ao
 * (RM_Effect, then rm_rtao_on): the B side of r_rt_ab (ab_spec) over the
 * user's value user, the presentation's row over both, read through
 * common/rm_ao_reader.h. *why (when not NULL): the reason line of the
 * overlay that reads AO off, else NULL (AO on, or off by the user's value).
 */
int VidRules_AOOn(const char *renderer, int available, float presentation, const char *ab_spec, float user,
	const char **why);
/*
 * TASK260: VidRules_MetalFXDecided with the denoiser's overlay on top
 * (rm_main.c's RM_Effect): at r_rt_denoiser 2 the scaler reads 3, the
 * denoised scaler, while an effect is wanted (wanted: VidRules_EffectsWanted,
 * as rm_rtfx_wanted) and no development view is asked (show_asked: one of
 * VidRules_ViewAsked's, as rm_rtfx_show_asked; TASK266), on a GPU with it
 * (VIDMFX_DENOISED in modemask).
 * VidRules_DenoiserAccumOverridden: the accumulation (r_rt_temporal) reads
 * 0 where the denoiser that runs is not bilateral, as rm_dn_run and
 * rm_dn_temporal (rm_metalfx.c) have it: at r_rt_denoiser 0, and at 2 on a
 * GPU with the denoised scaler (modemask; without it 2 runs as 1); *why
 * gets the reason.
 * VidRules_RTEffectWanted: whether an effect switch of value v, as the
 * renderer runs it, asks for the traced structures, as rm_rt_wanted
 * (rm_rt.c): only where the device traces rays (available) and only a
 * finite value other than 0. VidRules_RTWanted: the same for switch i
 * (the first VIDTUNE_ACCUM_ROWS rows), the mode's value where it decides
 * it, else user; the menu's "an effect is wanted".
 */
int VidRules_MetalFXDecidedDn(const char *renderer, int available, float presentation, int modemask, float scale,
	int show_asked, float denoiser, int wanted, const char **why);
int VidRules_DenoiserAccumOverridden(const char *renderer, int modemask, float denoiser, const char **why);
int VidRules_RTEffectWanted(float v, int available);
int VidRules_RTWanted(int i, const char *renderer, int available, float presentation, float user);

/*
 * TASK266: the menu's reads of the effect switches and the development
 * views, as RM_Effect (rm_main.c) and the effect table (rm_rtfx.c) read
 * them, for the scaler's and the accumulation's greying.
 * VidRules_RTWantedAB: VidRules_RTWanted with the B side of r_rt_ab
 * (ab_spec, NULL or "" for none) over the user's value and the
 * presentation's row over both. VidRules_EffectsWanted: whether one of
 * the four effect switches (sw[0] to sw[VIDTUNE_ACCUM_ROWS - 1], the
 * user's values) is wanted, as rm_rtfx_wanted; *over (when not NULL) 1
 * when none is and the presentation reads one off.
 * VidRules_EffectsOffByAB: the accumulation row's reason when the B side
 * alone reads every effect off (one wanted without it), else NULL.
 * The views: VIDRT_NUM_VIEWS of them, each with its _show cvar
 * (VidRules_ViewCvar) and the switch of its effect (VidRules_ViewSwitch).
 * VidRules_ShowRead: whether a _show value asks for its view (a finite
 * value from 1 up, as rm_rts_show and its siblings, which truncate it to
 * a view number). VidRules_ViewAsked:
 * whether view is asked as rm_rtfx_show_asked counts it: its _show value
 * show asks and its effect is wanted (sw read as VidRules_RTWantedAB
 * reads it); the direct light's only under Ray traced in force. FIX416:
 * the sun also needs a map with sky (RM_RTSun_SkyOk); sun_sky of
 * VidRules_EffectsWanted, VidRules_EffectsOffByAB and VidRules_ViewAsked
 * is the renderer's answer for the map in view (the read-only cvar
 * r_rt_sun_sky), 1 where there is none.
 * VidRules_MetalFXDecidedDn's show_asked is 1 when one of the views is
 * asked; the denoised scaler then reads the player's, and Ray traced's
 * scaler off.
 */
#define VIDRT_NUM_VIEWS 5
enum { VIDRT_VIEW_SHADOWS, VIDRT_VIEW_SUN, VIDRT_VIEW_AO, VIDRT_VIEW_WATER, VIDRT_VIEW_DIRECT };
int VidRules_RTWantedAB(int i, const char *renderer, int available, float presentation, const char *ab_spec, float user);
int VidRules_EffectsWanted(const char *renderer, int available, float presentation, const char *ab_spec, const float *sw,
	int *over, int sun_sky);
const char *VidRules_EffectsOffByAB(const char *renderer, int available, float presentation, const char *ab_spec,
	const float *sw, int sun_sky);
const char *VidRules_ViewCvar(int view);
const char *VidRules_ViewSwitch(int view);
int VidRules_ShowRead(float v);
int VidRules_ViewAsked(int view, const char *renderer, int available, float presentation, const char *ab_spec, float sw,
	float show, int sun_sky);
vidrule_t VidRules_RTRow(int i, const char *renderer, int available, float presentation, float effect_user);

/* the reason of a row that the presentation in use decides itself: "all light does this itself" */
const char *VidRules_DecidedText(float presentation);

/*
 * The one choice of ray tracing (TASK388, docs/menus/STRUCTURE.md): what
 * r_presentation and the five switches (the first VIDRT_SWITCHES rows of the
 * ray-tracing screen) are together, in the order of the list. "Effects" is
 * the four switches of Enhanced over the stock light, written as switches; an
 * r_presentation 1, which older builds wrote, reads the same. VidRules_Light
 * is what the renderer runs of sw, the switches' cvars: VIDLIGHT_SOME where
 * they are neither "off" nor "effects", VIDLIGHT_OFF where the device traces
 * no rays, unless Retro is in force. VidRules_LightListed: the ones that can be chosen on the platform;
 * another one is in the list only while it is in force, but for the player's
 * own "some effects", which the menu keeps (videomenu.c). VidRules_LightRule:
 * whether one can be chosen on this GPU and its line, -1 for the row itself:
 * Retro and "off" can on a device that traces no rays too (TASK186).
 * VidRules_LightValue: what choosing it writes to cvar, NULL for nothing.
 */
typedef enum
{
	VIDLIGHT_RETRO,
	VIDLIGHT_OFF,
	VIDLIGHT_SOME,
	VIDLIGHT_EFFECTS,
	VIDLIGHT_ALL,
	VIDLIGHT_COUNT
} vidlight_t;

#define VIDRT_SWITCHES 5

int VidRules_Light(const char *renderer, int available, float presentation, const float sw[VIDRT_SWITCHES]);
const char *VidRules_LightName(int light);
int VidRules_LightListed(int light);
vidrule_t VidRules_LightRule(int light, const char *renderer, int available, int modemask);
const char *VidRules_LightValue(int light, const char *cvar);

/*
 * The other settings of the ray tracing pages (TASK195): every r_rt_*
 * setting that changes the look and is not in rt_controls, and the scaler,
 * its scale and HDR, which have their rows on other pages (VIDAT_ELSEWHERE)
 * and are here for what a saved set holds. A row with part 1 or 2 is one
 * number of a pair (r_rt_sun_angles: pitch, yaw), min to max by step; part 3
 * is the debug view, one *_show cvar at 1 at a time (VidRules_DebugView). A
 * choice row's step i is the value min + i * step. VidRules_TuneItem greys a
 * row with its reason (effect_on as for VidRules_RTItem).
 */
#define VIDTUNE_PART_DEBUG 3

/*
 * TASK59 slice 2b: the effect of the r_rt_temporal row (accumulate), which
 * acts on four effects, not one: it is on while any of shadows, sun,
 * ambient occlusion and water (the first VIDTUNE_ACCUM_ROWS rows of
 * rt_controls) runs, and greyed with its reason while none does.
 */
#define VIDTUNE_EFFECT_ACCUM -2
#define VIDTUNE_ACCUM_ROWS 4

int VidRules_TuneNum(void);
const vidrt_control_t *VidRules_TuneControl(int i);
vidrule_t VidRules_TuneItem(int i, const char *renderer, int available, int effect_on);
/* the cvar of debug view v (1 to VidRules_NumDebugViews() - 1), NULL for 0 (none) or out of range */
int VidRules_NumDebugViews(void);
const char *VidRules_DebugView(int v);

/*
 * The tuning cvars a preset holds and the A/B toggle swaps (TASK195):
 * every row of rt_controls and every row of rt_tune that is not the debug
 * view, each cvar once, with its default, whichever page has its row.
 */
int VidRules_PresetNum(void);
const char *VidRules_PresetCvar(int i, const char **def);
/* 1 when name is one of them */
int VidRules_IsPresetCvar(const char *name);

/*
 * A preset's name (rt_preset): NULL when it may name a file, else why
 * not. Refused: empty, longer than VIDPRESET_MAXNAME, "..", '/', '\', a
 * leading '.', and any character outside [A-Za-z0-9_-].
 */
#define VIDPRESET_MAXNAME 32
const char *VidRules_PresetNameError(const char *name);

/*
 * rtpreset.c's commands (TASK195): rt_preset save|load|ab|list and rt_ab.
 * Save and the loads check the name themselves (VidRules_PresetNameError)
 * and return 0 when refused or when the file cannot be written or read.
 * Load writes the tuning cvars and nothing else; LoadAB and AB write none
 * of them, only r_rt_ab, the B side the renderer overlays. RTPreset_Side
 * is the side showing: "A: your settings", "B: stock" or "B: preset <name>".
 */
/*
 * The HDR items (TASK196, HD5; docs/plans/hdr-output.md, sections 3 and
 * 4): "HDR" (r_hdr) and "HDR peak" (r_hdr_peak), on the renderer's page
 * of the video menu after the colour space, and on the tuning screen,
 * whose presets and A/B hold them. Not there on an Apple TV and a Vision
 * Pro (PLATITEM_HDR), where the game reads no headroom; elsewhere always
 * shown, and VidRules_Hdr greys an item with its reason, in this order:
 * another renderer ("HDR is a Metal renderer feature"), Retro ("Retro is
 * a 16-bit SDR look"), no headroom reading ("the display's headroom is unavailable"),
 * a potential headroom of 1.0 or less ("this display reports no extended
 * range"), and for the peak, r_hdr not 1 ("HDR is off"). headroom is
 * r_hdr_headroom, the display's potential headroom as ref_metal reads it,
 * below 0 or not finite for no reading; hdr is r_hdr, presentation
 * r_presentation. The console still takes either cvar where the item is
 * greyed (plan section 3).
 */
#define VIDHDR_ITEM_ON 0
#define VIDHDR_ITEM_PEAK 1
#define VIDHDR_PEAK_MIN 1.0f
#define VIDHDR_PEAK_MAX 16.0f
#define VIDHDR_PEAK_STEP 0.5f

vidrule_t VidRules_Hdr(int item, const char *renderer, vidplat_t plat, float headroom,
	float presentation, float hdr);
/* VIDHDR_ITEM_ON for "r_hdr", VIDHDR_ITEM_PEAK for "r_hdr_peak", -1 for any other name */
int VidRules_HdrItem(const char *cvar);
/* whether r_hdr 1 is in force as the renderer runs it: hdr exactly 1 and the presentation not Retro;
   VIDITEM_COLORSPACE takes it as its scaler argument and is greyed "set by HDR" when it is */
int VidRules_HdrInForce(float hdr, float presentation);

/* what a line with a server's bytes prints in place of rt_preset save (FIX455; Cmd_AddPlayerSubcommand) */
#define RTPRESET_SERVER_REFUSAL "rt_preset save: refused from a server's or a demo's text\n"
void RTPreset_Init(void);
int RTPreset_Save(const char *name);
int RTPreset_Load(const char *name);
int RTPreset_LoadAB(const char *name);
void RTPreset_AB(void);
const char *RTPreset_Side(void);
void RTPreset_SetDir(const char *dir);   /* the tests: NULL is <writedir> */

/*
 * The settings optimizer's entry points (TASK203). PublishSet makes the
 * given set (n cvars, each a preset row, with values a preset may hold)
 * the B side, labelled as the preset label, every other row at its value
 * now, and shows B; it writes no tuning cvar, only r_rt_ab. SaveSet saves
 * the tuning cvars with the given set over them as preset name, through
 * the checks of RTPreset_Save, and writes no cvar: 1 saved, 2 saved over
 * a preset of that name, 0 refused. A refusal leaves everything as it
 * was. GetState and SetState keep and put back the B side and A/B state.
 */
#define RTPRESET_MAXROWS 32
#define RTPRESET_MAXVALUE 64
typedef struct
{
	int side;
	char bname[VIDPRESET_MAXNAME + 1];
	char bvals[RTPRESET_MAXROWS][RTPRESET_MAXVALUE];
} rtpreset_state_t;

/*
 * The settings optimizer's screen (TASK204; docs/plans/settings-optimizer.md),
 * behind "Video: advanced". Twelve items, always shown, each live or greyed
 * with its reason, never hidden (the house rule above, and the item count
 * is the same whatever runs and whatever it can do). The first six are the
 * priorities, numbered as optsearch.h's optpri_t (videomenu.c asserts it);
 * a priority's row is a choice of its place in optimize_rank, 1st to 6th,
 * or "off" (not turned).
 *
 * The rule reads only what vidopt_in_t gives it: the capabilities
 * (rt_available is r_rt_available, modemask is VidRules_ModeMask of
 * r_metalfx_modes, hdr_why is NULL where VidRules_Hdr enables "HDR" and its
 * reason else, pres_why likewise NULL where the presentation in use can be
 * chosen and VidRules_PresentationMode's reason else), target_err and
 * name_err (NULL when the target and the preset name parse, else why not),
 * running (Optimize_Running), have_result (Optimize_HasResult: the last
 * run that started found one, on B or not) and have_ended (TASK332: a run
 * has ended, so "see the result" opens its result screen).
 * Another renderer greys every item with "the optimizer turns the Metal
 * renderer's settings". Run is greyed while a run is on and by a bad
 * target or name; cancel while none is on; "see the result" and "save the
 * result" while a run is on ("a run is on"); save until a result exists,
 * and see until a run has ended (any end: met, not met, failed, cancelled
 * or refused, TASK332); save also by a bad name.
 */
typedef enum
{
	VIDOPT_RESOLUTION,
	VIDOPT_RT,
	VIDOPT_HDR,
	VIDOPT_UPSCALE,
	VIDOPT_DENOISE,
	VIDOPT_PRESENTATION,
	VIDOPT_TARGET,
	VIDOPT_NAME,
	VIDOPT_RUN,
	VIDOPT_CANCEL,
	VIDOPT_REVIEW,
	VIDOPT_SAVE,
	VIDOPT_COUNT
} vidopt_t;

#define VIDOPT_NPRI 6   /* the priorities: the first VIDOPT_NPRI items */

/* the warning after the first select of "run" and of "fit 3D resolution" (videomenu.c), at most VIDRULE_MAXTEXT letters:
   what ends, and what to press. That a run times the player's own settings too (TASK338) is in the help line of "run" */
#define VIDOPT_ARMED "ENDS the game: select again to start"

typedef struct
{
	int rt_available;
	int modemask;
	const char *hdr_why;
	const char *pres_why;
	const char *target_err;
	const char *name_err;
	int running;
	int have_result;
	int have_ended;   /* TASK332: a run has ended (or was refused), so its result screen has something to show */
} vidopt_in_t;

int VidRules_OptimizeNum(void);
/* the item's label, NULL out of range */
const char *VidRules_OptimizeLabel(int item);
vidrule_t VidRules_Optimize(vidopt_t item, const char *renderer, const vidopt_in_t *in);
/*
 * Moves priority pri to place to of the ranked ones (rank[0..*n-1], highest
 * first), or out of them for to == VIDOPT_NPRI ("off"); a place past the
 * ranked ones is the end, the others keep their order. 0 and nothing
 * changed for a priority out of 0 to VIDOPT_NPRI - 1 or a place out of 0
 * to VIDOPT_NPRI.
 */
int VidRules_OptimizeMove(int rank[VIDOPT_NPRI], int *n, int pri, int to);

int RTPreset_PublishSet(const char *label, const char *const *names, const char *const *vals, int n);
/* TASK332: rt_preset load of preset name, but only the given set's rows (the optimizer's keep: what B showed of
   them); the other rows stay as they are. 0, with a line, when the set is refused */
int RTPreset_LoadSet(const char *name, const char *const *names, const char *const *vals, int n);
/* row i of the player's settings as the B side starts it: its value, or its default for one that is unset, that a
   preset may not hold or that a server wrote (FIX454) */
const char *RTPreset_RowValue(int i);
int RTPreset_SaveSet(const char *name, const char *const *names, const char *const *vals, int n);
void RTPreset_GetState(rtpreset_state_t *st);
void RTPreset_SetState(const rtpreset_state_t *st);

/*
 * The optimizer's result screen (TASK332; docs/plans/settings-optimizer.md,
 * section 5.4). Pure: VidRules_OptimizeText gives its lines from what the
 * last run left (vidoptres_in_t), VidRules_OptimizeChanges the rows the
 * result changes, each "<menu name>: <before> -> <after>", and
 * VidRules_OptimizeChoice greys its four items with their reasons.
 * start_ms is the statistic of the player's own settings (side A, timed
 * after the probe and before the first trial, TASK338), result_ms the
 * result's; <= 0 is none. side is 1 while the result (B) is in use, kept
 * 1 once "keep" made it the player's settings, yours 1 while the player's
 * settings play, trial the trial playing (0 in the probe and while yours
 * is 1) and rounds the most timed trials. VidRules_OptimizeCursor is the
 * item the screen opens on: "go back" when the player's settings meet the
 * target (start_ms at most target_ms, the search's rule), else the first
 * live one.
 */
typedef enum
{
	VIDOPTRES_NONE,
	VIDOPTRES_RUNNING,
	VIDOPTRES_MET,
	VIDOPTRES_NOTMET,
	VIDOPTRES_FAILED,
	VIDOPTRES_CANCELLED
} vidoptres_outcome_t;

typedef enum
{
	VIDOPTRES_KEEP,
	VIDOPTRES_FLIP,
	VIDOPTRES_CANCEL,
	VIDOPTRES_BACK,
	VIDOPTRES_NCHOICES
} vidoptres_choice_t;

#define VIDOPTRES_LINES 8
#define VIDOPTRES_LINELEN (VIDRULE_MAXTEXT + 1)

typedef struct
{
	int outcome;
	float target_ms;
	int stat;
	float start_ms;
	float result_ms;
	int nchanges;
	int side;
	int kept;
	int trial;
	int yours;
	int rounds;
	const char *why;
	const char *saved;   /* a failed run: the preset its closest result was saved as, NULL for none */
} vidoptres_in_t;

/* the lines, at most VIDOPTRES_LINES; returns how many */
int VidRules_OptimizeText(const vidoptres_in_t *in, char lines[VIDOPTRES_LINES][VIDOPTRES_LINELEN]);
/* the n preset rows whose after differs from before (as numbers where both are, else as text): all of them
   counted, the first max written */
int VidRules_OptimizeChanges(const char *const *before, const char *const *after, int n,
	char lines[][VIDOPTRES_LINELEN], int max);
const char *VidRules_OptimizeChoiceLabel(int choice);
vidrule_t VidRules_OptimizeChoice(int choice, const vidoptres_in_t *in);
int VidRules_OptimizeCursor(const vidoptres_in_t *in);

/*
 * optimize.c's side of the screen. Optimize_FromMenu marks the next
 * optimize run as the menu's: its end, or its refusal, calls the show hook
 * on the next Optimize_Tick (never inside the disconnect that ends the
 * benchmark, which closes every menu). Optimize_View fills in and the
 * preset rows before the run and in the result (n rows, 0 when no run has
 * ended with a result). Optimize_Choose acts on the result: OPEN puts it
 * on B again and compares it with the player's settings as they are now,
 * also where a kept one is no longer what they are (TASK391), KEEP writes the result's own rows as B shows them
 * (RTPreset_LoadSet; every other row stays as it is), FLIP is rt_ab, BACK
 * puts back the B side and A/B state from before the run; each only while
 * the result is on B. 1 when it did something.
 * Optimize_FitFromMenu is Optimize_FromMenu for a run that turns the size of
 * the view alone, whatever optimize_rank says, which stays as it is (TASK379).
 */
enum
{
	OPTCHOICE_OPEN,
	OPTCHOICE_KEEP,
	OPTCHOICE_FLIP,
	OPTCHOICE_BACK
};

void Optimize_FromMenu(void);
void Optimize_FitFromMenu(void);
/* rtpreset.c wrote cvar out of a set or a result: with the video page open it is the player's choice, as a row's is
   (videomenu.c, MineNote) */
void VID_MenuSetWritten(const char *cvar);
/*
 * "optimize speed" (TASK374), the measurement behind VIDGFX_SPEED_CVAR.
 * Optimize_SpeedRefusal: why it cannot run now, in a status line's 40
 * characters, NULL when it can. Optimize_EndsGame: it would end a game.
 * Optimize_SpeedFromMenu and Optimize_SetSpeedShow: as Optimize_FromMenu and
 * Optimize_SetShow. Optimize_StopSpeed: 1 when one was on, which it ended
 * without a result. Optimize_SpeedWhy: why the last gave none, else "".
 */
#define OPTSPEED_WHYLEN 160
const char *Optimize_SpeedRefusal(void);
int Optimize_EndsGame(void);
void Optimize_SpeedFromMenu(void);
void Optimize_SetSpeedShow(void (*show)(void));
int Optimize_StopSpeed(void);
/* the settings that the measurement lends, by number, and what it gives each; NULL past the last, *value NULL: not lent */
const char *Optimize_SpeedCvar(int i, const char **value);
const char *Optimize_SpeedWhy(void);
void Optimize_SetShow(void (*show)(void));
int Optimize_View(vidoptres_in_t *in, const char *before[RTPRESET_MAXROWS], const char *after[RTPRESET_MAXROWS]);
int Optimize_Choose(int choice);

/*
 * The graphics presets (TASK354, TASK374): Performance, Balanced and
 * Quality, the first item of the video menu. A preset is a target, 120, 60
 * and 30 frames a second (the owner's rule, 2026-12-24), and its values are
 * a look's: the best one of the ordered list in vidrules.c that is expected
 * to hold the target on this GPU at this output size. A look is given by its
 * index in the list, 0 the best.
 *
 * VidRules_GfxFit: the look for preset p on a GPU of that speed
 * (VidRules_GfxSpeed's for r_gpu, "<Apple family> <name>"; 1 is an Apple
 * M6; a Ray traced look has traced times that, VidRules_GfxTraced's for
 * r_gpu), at an output of w x h pixels (the size the times were measured at
 * when it is not known), on this device (available, r_rt_available;
 * modemask, VidRules_ModeMask's, 0 when not published yet). It never fails:
 * the last look, Stock at full size, is the last answer. Quality's look has
 * the time for HDR too, on every display: the preset turns HDR on where it
 * shows, and so keeps its look when the display changes. VidRules_GfxTime is
 * the time expected of a look's frame, in ms, with HDR's cost for hdr 1.
 * A speed below 0 is a guess (VidRules_GfxSpeed's, for a GPU that is not
 * measured): that of the number without its sign, with a larger part of the
 * time that a smaller output does not take off.
 *
 * VidRules_GfxValue: what a look writes to row i, NULL where it leaves the
 * cvar alone; hdr is what r_hdr is to be, 0, 1 or VIDGFX_HDR_ANY. A look
 * with the traced effects over the stock light is r_presentation 0 and the
 * four switches on, not r_presentation 1. r_metalfx is the scaler the GPU runs for the look's
 * (common/rm_fx_fallback.h, the renderer's own fallback), so the renderer
 * writes nothing back and the look still matches (FIX439). restart is 1 for
 * a cvar the Metal renderer, the only one with presets, takes whole only at
 * vid_restart: it reads it as it starts, or as it loads each model or image.
 * VidRules_GfxHeld: the value that row i has where the look is in force, NULL
 * for any: GfxValue's, but that r_presentation (pres is its text) may have
 * the 1 of an older build, which reads the four switches as on itself.
 * VidRules_GfxMark: what the preset with that look has to do with row i:
 * 1 it chose the value that is there (the "*" of docs/menus/STRUCTURE.md),
 * -1 the value is another one now, 0 it leaves the row alone. A switch that
 * Ray traced decides is the preset's; one that differs on a device that
 * traces no rays shows nothing, and is no change.
 * VidRules_GfxHolds: whether the cvars hold a look (values[i] is row i's
 * cvar as a string; numbers compared as numbers) with that hdr, any with
 * VIDGFX_HDR_ANY: no row is at -1. VidRules_GfxButFor: the line for preset p
 * where some are, "Quality but for: HDR", with the number of settings, as
 * the player knows them (label), in place of a name for more than one;
 * returns that number, and writes nothing for 0. VidRules_GfxHdr: the hdr that preset p is in force with
 * (FIX534), where on says that it turned HDR on when it was applied, and
 * display that the display here can show it. Quality asks for r_hdr 1 where
 * both are so, and for nothing else: a value that shows nothing here, or
 * that Quality left alone, does not make it Custom. The other presets keep
 * HDR off. VidRules_GfxPreset: the
 * item's rule for preset -1, else the note of preset p, its target (greyed
 * only off Metal).
 *
 * The player's own values, kept before a preset is first applied, are
 * one string (vid_preset_saved), "<cvar>=<value>" per row, space
 * separated, after the word of the preset applied last (videomenu.c),
 * "preset=<p>:<off, effects or all>:<r_metalfx_scale>": with the look that was
 * chosen, so that another output size does not make it Custom, and ":hdr"
 * after it where Quality turned HDR on.
 * VidRules_GfxWord writes the word; VidRules_GfxApplied reads the preset, -1
 * for no such word, the look, -1 for a word without one, and hdr, 1 for one
 * with ":hdr". It reads the words of older builds too: "preset=<p>" alone,
 * and one with r_presentation's number for the look's light.
 * VidRules_GfxOlder: 1 for a save that has no word of this build's: its
 * presets wrote none of the five switches, so those are the player's still.
 * VidRules_GfxSaveText writes the values; VidRules_GfxSavedValue reads
 * row i's value back, 0 when the text holds none for it or holds one that
 * is not a number (a server cannot set the cvar, but the read-back
 * takes numbers only, and only for the table's cvars, all the same).
 */
#define VIDGFX_PERFORMANCE 0
#define VIDGFX_BALANCED 1
#define VIDGFX_QUALITY 2
#define VIDGFX_CUSTOM 3
#define VIDGFX_COUNT 3          /* the presets; VIDGFX_CUSTOM is the menu's fourth entry */
#define VIDGFX_SAVED_CVAR "vid_preset_saved"
#define VIDGFX_WORD "preset="
#define VIDGFX_WORDLEN 32
#define VIDGFX_VALUELEN 16
#define VIDGFX_ROWS 13          /* the table's */
#define VIDGFX_HDR_ANY -1       /* whatever r_hdr holds */
#define VIDGFX_REF_W 5120       /* the output the times were measured at */
#define VIDGFX_REF_H 2880

typedef struct
{
	const char *cvar;
	int restart;
	const char *value;      /* every look's; NULL: the look's own */
	const char *label;      /* the setting that it is a part of, for a line of the menu */
	int effect;             /* one of the five ray tracing switches */
} vidgfx_row_t;

typedef struct
{
	const char *presentation;       /* its light, by r_presentation's values; what is written: VidRules_GfxValue */
	int metalfx;            /* the scaler asked for; 0 at full size */
	const char *scale;
	double ms;              /* a frame at VIDGFX_REF_W x VIDGFX_REF_H on an Apple M6 */
	double fixed, guess;    /* the part of ms that does not shrink with the output; and where the speed is a guess */
	double hdr;             /* what r_hdr 1 adds to ms */
} vidgfx_look_t;

int VidRules_GfxNum(void);
const vidgfx_row_t *VidRules_GfxRow(int i);
/* "Performance" to "Custom" for 0 to VIDGFX_CUSTOM, NULL past it */
const char *VidRules_GfxName(int p);
/* the frames a second preset p aims at */
int VidRules_GfxTarget(int p);
/* NULL past the last */
const vidgfx_look_t *VidRules_GfxLook(int look);
float VidRules_GfxSpeed(const char *gpu);
float VidRules_GfxTraced(const char *gpu);
double VidRules_GfxTime(int look, float speed, int w, int h, int hdr);
int VidRules_GfxFit(int p, float speed, float traced, int w, int h, int available, int modemask);
int VidRules_GfxHdr(int p, int on, int display);
const char *VidRules_GfxValue(int look, int i, int modemask, int hdr);
const char *VidRules_GfxHeld(int look, int i, int modemask, int hdr, const char *pres);
/* the one answer to "is this text that value" (FIX541), for the marks and for what the page writes: GfxSame, the same
   number (none with letters after it) or the same text; GfxMeans, row i's as well where any number that is on will do */
int VidRules_GfxSame(const char *have, const char *want);
int VidRules_GfxMeans(int i, const char *have, const char *want);
int VidRules_GfxMark(const char *const *values, int look, int i, int available, int modemask, int hdr);
int VidRules_GfxHolds(const char *const *values, int look, int available, int modemask, int hdr);
int VidRules_GfxButFor(int p, const int *marks, char *out, size_t len);
vidrule_t VidRules_GfxPreset(int p, const char *renderer, int available, int modemask);
int VidRules_GfxWord(int p, int look, int hdr, char *out, size_t len);
int VidRules_GfxApplied(const char *saved, int *look, int *hdr);
int VidRules_GfxOlder(const char *saved);
/* 1 and the text written; 0, nothing written, when it does not fit len */
int VidRules_GfxSaveText(const char *const *values, char *out, size_t len);
int VidRules_GfxSavedValue(const char *saved, int i, char *out, size_t len);

/*
 * The speed measured on this device (TASK374, optimize.c's "optimize
 * speed"): how long the GPU was busy for a frame of one look, against the
 * time that the table expects of it at that size.
 *
 * VidRules_GfxMeasured: the speed out of frames drawn in busy_ms of the GPU's
 * time at w x h, 0 for no result: under VIDGFX_SPEED_FRAMES of them, or a
 * speed outside 1/VIDGFX_SPEED_MOST to VIDGFX_SPEED_MOST.
 * VidRules_GfxSpeedText and VidRules_GfxSpeedKept: the text of
 * VIDGFX_SPEED_CVAR, "<speed> v2 <r_gpu>", written (0 where it cannot be
 * kept) and read: 0 for a text that is broken, absurd or another GPU's, or
 * that has another mark. The mark, VIDGFX_SPEED_MARK, names the times that
 * the speed was worked out from: a text of before FIX536 has none, and its
 * speed is up to 2.5 times too high at a small output. It has no size in
 * it, so it cannot be worked out anew. Count the mark up whenever ms or
 * fixed of VIDGFX_SPEED_LOOK changes. GfxSpeedKept gives no more than the
 * table's own speed for a GPU that slows down as it warms up (TASK404): the
 * measurement takes seconds, and would be the cool device's.
 * VidRules_GfxGuessed: 1 when VidRules_GfxSpeed has no measured time for gpu.
 * VidRules_GfxTwin: another preset that has preset p's look, -1 for none;
 * looks holds the look of each.
 */
#define VIDGFX_SPEED_CVAR "vid_gpu_speed"
#define VIDGFX_SPEED_MARK "v2"
#define VIDGFX_SPEED_LOOK 7     /* Enhanced at 1/2: per pixel work, all four traced effects and the scaler */
#define VIDGFX_SPEED_FRAMES 20
#define VIDGFX_SPEED_MOST 64
#define VIDGFX_SPEED_LEN 128

double VidRules_GfxMeasured(unsigned long frames, double busy_ms, int w, int h);
int VidRules_GfxSpeedText(double speed, const char *gpu, char *out, size_t len);
double VidRules_GfxSpeedKept(const char *text, const char *gpu);
int VidRules_GfxGuessed(const char *gpu);
int VidRules_GfxTwin(int p, const int looks[VIDGFX_COUNT]);

#endif
