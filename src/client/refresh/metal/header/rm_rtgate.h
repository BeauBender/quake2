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
 * The pure part of ref_metal's hardware gate for ray tracing (RT8,
 * TASK60; docs/plans/metal-raytracing-design.md, section 4): the path a
 * device takes from what it reports, the table that classifies every
 * r_rt_* cvar as an effect switch or a setting, the per-frame step that
 * puts the effect switches back to 0 on a device without ray tracing,
 * and the report lines. rm_rtgate.c, held by tests/metal/rm_rtgate_test.c;
 * no Metal, no engine state. rm_main.c calls it at RI_Init (start-up and
 * vid_restart) and at RI_BeginFrame.
 *
 * =======================================================================
 */

#ifndef REF_METAL_RTGATE_H
#define REF_METAL_RTGATE_H

#include <stddef.h>

/* The ray-tracing path of a device. */
#define RM_RTG_NONE    0   /* no ray tracing: every effect switch reads 0 */
#define RM_RTG_COMPUTE 1   /* apple6 and up with supportsRaytracing: the compute passes (TASK24) */
#define RM_RTG_RENDER  2   /* apple9 with supportsRaytracing and supportsRaytracingFromRender (TASK25) */

/* Why the path is none (RM_RTG_WHY_OK when it is not). */
#define RM_RTG_WHY_OK       0
#define RM_RTG_WHY_NOFAMILY 1   /* the device reports no Apple GPU family */
#define RM_RTG_WHY_NORT     2   /* the device reports no supportsRaytracing */
#define RM_RTG_WHY_FAMILY   3   /* supportsRaytracing below apple6 */

/* The first Apple family of each path. */
#define RM_RTG_COMPUTE_FAMILY 6
#define RM_RTG_RENDER_FAMILY  9

typedef struct
{
	int path;     /* RM_RTG_NONE, RM_RTG_COMPUTE or RM_RTG_RENDER */
	int why;      /* RM_RTG_WHY_*: RM_RTG_WHY_OK unless the path is none */
	int family;   /* the highest Apple family reported (1 to 11), 0 for none */
} rm_rtg_t;

/*
 * The decision. families holds bit n - 1 for each Apple family n from 1 to
 * 11 the device supports (rmb_caps_t.families; other bits are not read);
 * raytracing and raytracing_render are supportsRaytracing and
 * supportsRaytracingFromRender, any value but 0 for yes. The family is
 * the highest one reported. The path is RM_RTG_RENDER from apple9 with
 * both flags, RM_RTG_COMPUTE from apple6 with supportsRaytracing (apple9
 * without supportsRaytracingFromRender included), else RM_RTG_NONE, whose
 * reason is checked in this order: no family, no supportsRaytracing (a
 * device that reports supportsRaytracingFromRender alone has no
 * structures to trace), a family below apple6.
 */
rm_rtg_t rm_rtg_decide(unsigned families, int raytracing, int raytracing_render);

/* 1 when the path traces rays (the scenes' device flag), 0 for none. */
int rm_rtg_traces(const rm_rtg_t *g);

/*
 * TASK61 slice 1: where a view's dlight-shadow queries run. The
 * development cvar r_rt_stage (asked; default 0) asks for the render
 * stage: the queries in the lighting resolve's fragment shader, at the
 * resolve's size, in place of the compute dispatch before it. They run
 * there (RM_RTG_STAGE_RENDER, why RM_RTG_STAGE_WHY_OK) only when asked is
 * 1 or more, the gate's path is RM_RTG_RENDER, the shadows trace at a
 * divisor the render stage has a pass for (div, mtl_rtup_div of
 * r_rt_shadows_scale, is 1 to MTL_RTAO_DIV_MAX: slice 3, option E, where
 * below 1 the queries run in a fragment pass of their own at the effect
 * size, rm_rtg_stage_in_resolve) and no development view is shown (show
 * 0); else in the compute dispatch (RM_RTG_STAGE_COMPUTE), the first of
 * those that fails in *why (which may be NULL), in that order. A value of
 * asked that is not finite is 0. Slice 4: RT7 no longer sends the shadows
 * to the compute dispatch: on the render stage there is no history
 * reprojection for them (design section 4), so r_rt_temporal reads 0 for
 * the shadows there (rm_rtg_stage_hist).
 */
#define RM_RTG_STAGE_COMPUTE 0
#define RM_RTG_STAGE_RENDER  1

#define RM_RTG_STAGE_WHY_OK       0
#define RM_RTG_STAGE_WHY_OFF      1   /* r_rt_stage below 1 (the default) */
#define RM_RTG_STAGE_WHY_DEVICE   2   /* the gate's path is not render-stage */
#define RM_RTG_STAGE_WHY_SCALE    3   /* a divisor outside 1 to MTL_RTAO_DIV_MAX (slice 3; before it, any but 1) */
#define RM_RTG_STAGE_WHY_TEMPORAL 4   /* RT7 accumulates the AO or the sun: its denoiser and history are the compute pass's (slice 4: not the shadows') */
#define RM_RTG_STAGE_WHY_SHOW     5   /* r_rt_shadows_show: the compute pass's classes */
#define RM_RTG_STAGE_WHY_PIPE     6   /* the back end could not make the render-stage resolve */
#define RM_RTG_STAGE_WHY_CLOSED   7   /* slice 2: the back end's pass is not open */
#define RM_RTG_STAGE_WHY_DENOISE  8   /* slice 2, the AO: its denoiser runs on the compute pass's whole image */
#define RM_RTG_STAGE_WHY_SUN      9   /* slice 2, the AO: r_rt_sun's pass, on either stage, adds to the AO's light */
#define RM_RTG_STAGE_WHY_SHADOWS 10   /* slice 2, the AO: the shadows' compute resolve reads the AO's light */
#define RM_RTG_STAGE_WHY_PASS    11   /* slice 3: the back end could not make the pass at the effect size */

int rm_rtg_stage(float asked, int path, unsigned div, int show, int *why);

/*
 * TASK61 slice 4: 1 when a view's shadows, at stage (rm_rtg_stage_taken's
 * answer), keep RT7's history: r_rt_temporal is above 0 (acc not 0) and
 * the queries are not on the render stage. On the render stage the
 * shadows read r_rt_temporal as 0 (design section 4: no history
 * reprojection for them there); the scene then gives the back end no
 * temporal view, which releases the histories, and the view's line says
 * so (rm_rtg_stage_rt7_format).
 */
int rm_rtg_stage_hist(int stage, int acc);

/*
 * TASK61 slice 2: where a view's AO queries run, the shadows' rule for the
 * request, the device and the scale (div, rm_rtao_div of r_rt_ao_scale),
 * then the AO's own conditions: its denoiser does not run (dn 0), RT7
 * does not accumulate it (acc 0), r_rt_ao_show is 0 (show), the sun does
 * not trace this frame (sun 0: its pass, TASK25's on the render stage
 * too, adds its term to the light the AO makes, before the resolve) and the shadows' queries are not on the compute
 * path this view (rts 0: their compute resolve reads the AO's light);
 * the shadows on the render stage take the AO into their own resolve. The
 * first that fails in *why (which may be NULL), in that order. Slice 3:
 * the sun and the shadows only at divisor 1, where the AO's light is made
 * in the resolve; below it the AO's pass at the effect size feeds the
 * stock upsample, which writes the light texture before either reads it.
 */
int rm_rtg_stage_ao(float asked, int path, unsigned div, int dn, int acc, int show, int sun, int rts, int *why);

/*
 * TASK25: where a view's water reflections run their queries, the shadows'
 * rule for the request, the device and the scale (div, mtl_rtup_div of
 * r_rt_water_scale) and no condition of its own: the first that fails in
 * *why (which may be NULL). The render stage is a fragment pass at the
 * effect size at every divisor, 1 included: the trace reads the resolved
 * picture at any pixel, so it runs after the lighting resolve. The blur of
 * r_rt_temporal, the upsample and r_rt_water_show read the trace's
 * textures, which the pass writes as the kernels do, so none of them
 * keeps the compute dispatch.
 */
int rm_rtg_stage_water(float asked, int path, unsigned div, int *why);

/*
 * TASK25 slice 2: where a view's sun rays run their queries, the shadows'
 * rule for the request, the device and the scale (div, mtl_rtup_div of
 * r_rt_sun_scale), then the sun's one condition: RT7 does not accumulate
 * it (acc 0: the history, and the denoiser that runs only on it, are the
 * compute pass's). The first that fails in *why (which may be NULL), in
 * that order. The render stage is a fragment pass before the lighting
 * resolve at every divisor, 1 included, that writes the textures the
 * kernel writes: the class (which r_rt_sun_show draws, so that view is no
 * condition) and the light the resolve reads, or below divisor 1 the
 * reduced size's two, which the stock upsample reads. The AO and the
 * shadows are no condition either: the AO's light is made before the pass
 * reads it (rm_rtg_stage_ao), and the shadows add theirs after it.
 */
int rm_rtg_stage_sun(float asked, int path, unsigned div, int acc, int *why);

/*
 * The back end's answers (rmb_rts_set_stage, rmb_rtao_set_stage,
 * rmb_rtsun_set_stage, rmb_rtw_set_stage): it took
 * the render stage (RM_RTG_STAGE_READY_YES); its resolve's pipeline could
 * not be made (RM_RTG_STAGE_READY_NO, said on stderr, and the answer when
 * the render stage was not asked for); its pass is not open
 * (RM_RTG_STAGE_READY_CLOSED); slice 3: below scale 1, the fragment pass
 * at the effect size could not be made (RM_RTG_STAGE_READY_PASS, said on
 * stderr).
 */
#define RM_RTG_STAGE_READY_NO     0
#define RM_RTG_STAGE_READY_YES    1
#define RM_RTG_STAGE_READY_CLOSED 2
#define RM_RTG_STAGE_READY_PASS   3

/*
 * RM_RTS_Stage's answer for a view that traces no shadows (the shadows
 * off, no dynamic light in it, or a view that cannot be traced).
 */
#define RM_RTG_STAGE_NONE (-1)

/*
 * The stage the back end took: stage is the rule's answer and ready the
 * back end's. RM_RTG_STAGE_RENDER only when both say so; when the rule
 * asked for it and the back end did not take it, the compute dispatch
 * with *why (which may be NULL) RM_RTG_STAGE_WHY_CLOSED for a closed pass,
 * RM_RTG_STAGE_WHY_PASS for the pass at the effect size (slice 3) and
 * RM_RTG_STAGE_WHY_PIPE for any other answer; else stage, with *why
 * left as it is. The view's line is made from this answer, so it says
 * what ran, not what was asked.
 */
int rm_rtg_stage_taken(int stage, int ready, int *why);

/*
 * FIX362: 1 when a view's line is printed, asked once the view is resolved
 * (an effect's _Drawn, rm_rtfx_drawn): its key is not the one said last,
 * and on the render stage the pass also drew (drew, rmb_rts_drew_rs and its
 * like: the back end sets it beside the draw). A pass that was taken and
 * could not be encoded prints no render line, whatever ran in its place.
 */
int rm_rtg_stage_due(int stage, int drew, int key, int said);

/*
 * The line printed when a view's stage, its reason or (slice 3) whether
 * its divisor div is above 1 changes from the last view's (never at
 * start-up with r_rt_stage 0), from rm_rtg_stage_taken's answer:
 *   ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve
 *   ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size
 *   ref_metal: rt shadows: compute dispatch (r_rt_stage 0)
 *   ref_metal: rt shadows: compute dispatch (r_rt_stage 1: <reason>)
 * the second for the render stage at a divisor above 1. 1 when it fits,
 * else 0 and buf empty (len 0: 0).
 */
int rm_rtg_stage_format(int stage, int why, unsigned div, char *buf, size_t len);

/*
 * TASK61 slice 4: the shadows' line as the scene says it, rm_rtg_stage_format's
 * with, on the render stage while r_rt_temporal is above 0 (rt7 not 0), the
 * history it does not use:
 *   ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve; r_rt_temporal reads 0 for the shadows (no history on the render stage)
 * rm_rtg_stage_rt7_key is rm_rtg_stage_key's, and 512 more where that
 * ending is said, so the line is said again when r_rt_temporal goes from 0
 * to above it on the render stage, or back.
 */
int rm_rtg_stage_rt7_format(int stage, int why, unsigned div, int rt7, char *buf, size_t len);
int rm_rtg_stage_rt7_key(int stage, int why, unsigned div, int rt7);

/*
 * TASK61 slice 2: the AO's line, as rm_rtg_stage_format's with "rt ao" for
 * "rt shadows" and the AO's reasons (r_rt_ao_scale, r_rt_ao_show).
 */
int rm_rtg_stage_ao_format(int stage, int why, unsigned div, char *buf, size_t len);

/*
 * TASK25: the water's line, as rm_rtg_stage_format's with "rt water" and
 * r_rt_water_scale; its render line is the pass's at every divisor, so it
 * takes none (and its key, rm_rtg_stage_key, is given divisor 1).
 */
int rm_rtg_stage_water_format(int stage, int why, char *buf, size_t len);

/* TASK25 slice 2: the sun's line, as the water's, with "rt sun" and r_rt_sun_scale */
int rm_rtg_stage_sun_format(int stage, int why, char *buf, size_t len);

/*
 * TASK61 slice 3: the key a view's line is said again by when it changes
 * (each scene keeps the last view's): stage * 16 + why, and 256 more for
 * the render line at a divisor above 1, the one line the divisor changes.
 * The default's key, RM_RTG_STAGE_COMPUTE * 16 + RM_RTG_STAGE_WHY_OFF, is
 * the same at every divisor, so the default says nothing at start-up.
 */
int rm_rtg_stage_key(int stage, int why, unsigned div);

/*
 * TASK61 slice 3: 1 when a view's shadows, at stage (RM_RTS_Stage) and
 * divisor div, run their queries in the lighting resolve: the render stage
 * at divisor 1. Below it their pass at the effect size feeds the stock
 * upsample, and the compute path's resolve draws them, reading the AO's
 * light texture; the AO's rule then takes them as the compute resolve,
 * and the AO joins only a resolve this answers 1 for.
 */
int rm_rtg_stage_in_resolve(int stage, unsigned div);

/* The text of a reason, "" for RM_RTG_WHY_OK and for an unknown one. */
const char *rm_rtg_why_text(int why);

/*
 * The report line, printed at start-up and at vid_restart:
 *   ref_metal: ray tracing: compute path (apple7, supportsRaytracing)
 *   ref_metal: ray tracing: compute path (apple9, supportsRaytracing; render-stage available: r_rt_stage 1 for the shadows, the AO, the sun and the water)
 *   ref_metal: ray tracing: none (apple5: <reason>); the ray-tracing effects read 0
 *   ref_metal: ray tracing: none (<reason>); the ray-tracing effects read 0
 * the second for RM_RTG_RENDER, where the compute passes run by default too and the
 * development cvar r_rt_stage 1 moves the dlight shadows' and the AO's queries into the lighting
 * resolve (TASK61 slices 1 and 2, rm_rtg_stage and rm_rtg_stage_ao), the sun's to a fragment pass
 * before it and the water's to one after it (TASK25, rm_rtg_stage_sun and rm_rtg_stage_water); the last for no family. 1 when it fits, else 0 and buf
 * empty (len 0: 0).
 */
int rm_rtg_format(const rm_rtg_t *g, char *buf, size_t len);

/*
 * The line for one effect switch put back to 0:
 *   ref_metal: <name> reads 0: no ray tracing on this device (<reason>)
 * 1 when it fits, else 0 and buf empty (len 0: 0).
 */
int rm_rtg_reset_format(const char *name, const rm_rtg_t *g, char *buf, size_t len);

/*
 * TASK126 slice 6: the line printed beside rm_rtg_format's where the
 * device traces no rays (RM_RTG_NONE), since an effect scale
 * (r_rt_shadows_scale, r_rt_sun_scale, r_rt_ao_scale, r_rt_water_scale)
 * is a setting the gate leaves alone and does nothing there:
 *   ref_metal: ray tracing: none on this device: the effect scales do nothing
 * 1 when the line is due and fits; 0 with buf empty where the device
 * traces (no line) or it does not fit (len 0: 0, nothing written).
 */
int rm_rtg_scales_format(const rm_rtg_t *g, char *buf, size_t len);

/*
 * The table of the r_rt_* cvars (rm_rtgate.c gives the reason of each
 * row): every name a Cvar_Get of src/client/refresh/metal creates, each an
 * effect switch (1: forced to 0 without ray tracing; its default is "0")
 * or a setting (0: left as it is). tests/check-ref-metal.sh fails when an
 * r_rt_ name created there is not in it, and when a row names no such cvar.
 * rm_rtg_ncvars counts the rows; rm_rtg_cvar gives row i's name and
 * whether it is an effect, NULL for i out of 0 to ncvars - 1;
 * rm_rtg_find the row of a name, -1 for none.
 */
int rm_rtg_ncvars(void);
const char *rm_rtg_cvar(int i, int *effect);
int rm_rtg_find(const char *name);

/* The name of the k-th effect switch of the table, in its order; NULL for k below 0 or past the last. */
const char *rm_rtg_effect(int k);

/* The effect switches the step can hold (the table has fewer). */
#define RM_RTG_MAX_EFFECTS 16

/* What the step remembers from one frame to the next: each switch's value. */
typedef struct
{
	float seen[RM_RTG_MAX_EFFECTS];
} rm_rtg_state_t;

/* What one step says to do: the switches to set to 0, and those to name in a line. */
typedef struct
{
	int nreset;
	int reset[RM_RTG_MAX_EFFECTS];
	int nsay;
	int say[RM_RTG_MAX_EFFECTS];
} rm_rtg_out_t;

/* Every value seen 0 (start-up and vid_restart). */
void rm_rtg_state_reset(rm_rtg_state_t *s);

/*
 * One step, before a frame draws, over the n effect switches (n clamped
 * to 0 to RM_RTG_MAX_EFFECTS) whose values are v[0] to v[n - 1]. With path
 * RM_RTG_NONE, each switch whose value is not 0 (a value that is not a
 * finite number included) is listed in reset, in order, and also in say
 * when its value is not the one seen at the last step: a line per change,
 * not per frame, even when a reset does not take. With any other path
 * nothing is listed. Every value is then remembered as seen; every index
 * listed is below n. Returns out->nreset.
 */
int rm_rtg_step(int path, const float *v, int n, rm_rtg_state_t *s, rm_rtg_out_t *out);

/*
 * The presentation modes (TASK183, docs/plans/presentation-modes.md),
 * selected by the archived integer r_presentation at start-up and at
 * vid_restart. A mode is an overlay: rm_pres_value gives the value the
 * renderer uses for a cvar in place of the user's, and no cvar is
 * written, so the user's own values come back when the mode is 0 again.
 * The values (RM_PRES_STOCK to RM_PRES_RTPRIMARY) are never renumbered
 * (config.cfg stores them). They and each mode's table of overlaid cvars
 * are in common/rm_pres_table.h (TASK237), which the client's video menu
 * reads too, so the menu shows what the renderer runs.
 */
#include "../common/rm_pres_table.h"

#define RM_PRES_WHY_OK 0
#define RM_PRES_WHY_NORT 1      /* the mode needs ray tracing; the path is none */
#define RM_PRES_WHY_NOTBUILT 2  /* a mode of a later slice, or a value that is no mode */

/*
 * The mode the renderer runs for the requested value (r_presentation, a
 * fraction truncated) on a device whose gate gave path: the value itself
 * when this build has the mode and the device runs it (a mode that
 * rm_pres_needs_rt only where path is not RM_RTG_NONE), else stock, with
 * the reason in *why (which may be NULL).
 */
int rm_pres_decide(float requested, int path, int *why);

/*
 * The value the renderer uses for the cvar name whose user value is user:
 * the mode's own value for a cvar the mode decides (a row of its table in
 * common/rm_pres_table.h), else user. Stock decides none. Enhanced reads
 * r_rt_shadows, r_rt_sun, r_rt_ao and r_rt_water as 1, and leaves every
 * other setting the user's. Retro (TASK184; TASK197, plan call P8) decides
 * six cvars: it reads r_rt_shadows, r_rt_sun, r_rt_ao, r_rt_water,
 * r_rt_gunshadow and r_metalfx as 0, so no ray-traced layer or scaler runs
 * under its post-process. RT-primary (TASK188) reads r_rt_direct and
 * r_rt_water as 1, r_rt_shadows, r_rt_sun and r_rt_ao as 0, and r_metalfx
 * as 2 (rm_pres_fx refines that row).
 */
float rm_pres_value(int mode, const char *name, float user);

/*
 * TASK190 slice 3: the r_metalfx the renderer reads under mode, user
 * being the cvar's value (after the A/B side): rm_pres_value's, except
 * under RT-primary. There it reads 0 (off) on a device without the
 * temporal scaler (temporal 0) and while a development view is shown
 * (show not 0), which is drawn unscaled; else the row's 2, the temporal
 * scaler, where the view's internal size is below its output (below not
 * 0: rm_fx_scale under 1), and user at the output's own size, so the mode
 * runs no scaler of its own there (the plan's sections 2.2 and 6). The
 * menu's copy of this rule is VidRules_MetalFXDecided
 * (tests/metal/rm_pres_menu_test.c holds the two in step).
 */
float rm_pres_fx(int mode, float user, int temporal, int show, int below);

/*
 * TASK190 slice 3: RT-primary's scaler line, printed after rm_pres_format's
 * at start-up and at vid_restart: the temporal scaler it reads, or off with
 * the reason where the device has none. 0, with buf empty, for any other
 * mode or a line that does not fit.
 */
int rm_pres_fx_format(int mode, int temporal, char *buf, size_t len);

/* the mode's name in the menu and the report lines; "" for none */
const char *rm_pres_name(int mode);

/*
 * The report line at start-up and at vid_restart: the mode in use, and,
 * when it is not the one requested, the value requested and why. 1 when
 * it fits in buf, else 0 with buf empty.
 */
int rm_pres_format(float requested, int mode, int why, char *buf, size_t len);

/*
 * The A/B toggle of the tuning harness (TASK195): r_rt_ab, which the
 * client's rt_ab writes, is empty for A (the user's values) or
 * "<label>|name=value;name=value;..." for B. It is an overlay as the
 * presentation is: rm_ab_value copies the B value of the cvar name into
 * out and returns 1 when spec is a B side that holds it, else 0 (the
 * user's value stands); no cvar is written. rm_ab_format is the report
 * line when the side changes ("ref_metal: A/B: A: your settings", or the
 * label and how many settings it holds); 1 when it fits in buf.
 */
int rm_ab_value(const char *spec, const char *name, char *out, size_t len);
int rm_ab_format(const char *spec, char *buf, size_t len);

/*
 * Whether an overlay supplies the value of the cvar name, as RM_Effect
 * reads it: the presentation mode decides it (rm_pres_value) or the B side
 * ab_spec holds it (rm_ab_value, a value of up to RM_AB_MAXVALUE - 1
 * characters). 0: the value read is the user's own.
 */
#define RM_AB_MAXVALUE 64
int rm_effect_overlaid(int pres_mode, const char *ab_spec, const char *name);

#endif
