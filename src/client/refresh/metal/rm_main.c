/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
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
 * ref_metal: GetRefAPI, the cvars, Init and Shutdown, and the frame
 * (docs/plans/ref-metal-native.md). The frame is cleared and presented
 * and the 3D and 2D passes are opened (N1); the view is set up and the
 * world drawn as gl1's R_RenderView does, with the screen blend as the 3D
 * pass's last draw (N4, section 19); the entities (N7, section 22) with
 * the sprites, beams and null models, the flash blobs and the stencil
 * clear of the shadows (N8, section 23). Entry points not implemented yet are
 * valid no-ops that count their calls. R_SetMode and SetMode_impl are
 * from gl1_main.c, without the MSAA retry: a window has nothing to do with
 * the samples here, which are the 3D pass's own (rm_msaa.c, TASK360).
 *
 * =======================================================================
 */

#include <TargetConditionals.h>

#include "header/local.h"
#include "header/rm_rt.h"
#include "header/rm_rtscene.h"
#include "header/rm_rtfx.h"
#include "header/rm_rtaoscene.h"
#include "header/rm_gbufscene.h"
#include "header/rm_fxscene.h"
#include "header/rm_hold.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtmodel.h"
#include "header/rm_rtmodelscene.h"
#include "header/rm_md5draw.h"
#include "header/rm_skin.h"
#include "header/rm_gloss.h"
#include "common/mtl_matrix.h"
#include "common/mtl_iq_math.h"   /* TASK110 slice 3a: the region view's forward codes */
#include "common/mtl_rate.h"
#include "common/mtl_retro_math.h"
#include "common/mtl_hdr_math.h"
#include "common/mtl_bloom_math.h"
#include "common/mtl_mood_math.h"   /* TASK446: the mood's strength */
#include "common/mtl_refract_math.h"   /* TASK439 */
#include <time.h>

refimport_t ri;

cvar_t *r_clear;
cvar_t *r_mode;
cvar_t *r_customwidth;
cvar_t *r_customheight;
cvar_t *r_norefresh;
cvar_t *r_vsync;
cvar_t *vid_fullscreen;
cvar_t *metal_stats;
/* optimize_state (the client's, read only here) and metal_presented, the frames presented while the speed is measured */
static cvar_t *rm_optimize_state, *metal_presented;
static cvar_t *metal_gpu_busy;     /* TASK374: "<frames> <ms>", the GPU's own time for the frames drawn, while optimize_state is 3 */
static cvar_t *metal_view_size;    /* TASK375: read only, the sizes of the world view, for the video menu */
static cvar_t *metal_rate_start;   /* seconds after the first frame ended at which the presented-rate window begins (TASK161) */
static mtl_rate_t rm_rate;
static double rm_rate_start;       /* metal_rate_start, read once in RI_Init, as the shim reads it (TASK161) */
static unsigned long rm_rate_frames;   /* the frames count at the last sample: a frame skipped is not a sample */
cvar_t *metal_lightmap_filter;
cvar_t *gl_texturemode;
cvar_t *gl_anisotropic;
cvar_t *gl_nolerp_list;
cvar_t *r_lerp_list;
cvar_t *r_2D_unfiltered;
cvar_t *r_videos_unfiltered;
cvar_t *r_scale8bittextures;
cvar_t *metal_colorspace;
cvar_t *metal_hud;   /* TASK334: Apple's Metal performance HUD, 1 on */
cvar_t *metal_2d_sharp;
cvar_t *r_retexturing;
cvar_t *r_validation;
cvar_t *vid_gamma;
cvar_t *r_drawworld;
cvar_t *r_novis;
cvar_t *r_lockpvs;
cvar_t *r_cull;
cvar_t *r_fullbright;
cvar_t *r_fixsurfsky;
cvar_t *r_farsee;
cvar_t *gl_znear;
cvar_t *gl_polyblend;
cvar_t *r_2d_brightness;
cvar_t *gl1_waterwarp;
cvar_t *r_water_ripple;
static cvar_t *r_bloom;   /* TASK425 */
static cvar_t *r_rt_mood; /* TASK446 */
static cvar_t *r_rt_mood_strength;
cvar_t *r_modulate;
cvar_t *gl1_minlight;
cvar_t *gl3_colorlight;
cvar_t *gl_zfix;
cvar_t *gl1_overbrightbits;
cvar_t *gl_lightmap;
cvar_t *gl1_dynamic;
cvar_t *r_pixel_dlights;
cvar_t *gl1_flashblend;
cvar_t *r_lightlevel;
cvar_t *r_drawentities;
cvar_t *r_lerpmodels;
cvar_t *gl_lefthand;
cvar_t *r_gunfov;
cvar_t *gl_shadows;
cvar_t *gl1_stencilshadow;
cvar_t *gl1_particle_min_size;
cvar_t *gl1_particle_max_size;
cvar_t *gl1_particle_size;
cvar_t *gl1_particle_att_a;
cvar_t *gl1_particle_att_b;
cvar_t *gl1_particle_att_c;
cvar_t *gl1_particle_square;
cvar_t *metal_particle_cap;
cvar_t *gl1_pointparameters;
cvar_t *r_particle_fade;
cvar_t *r_particle_soft;
cvar_t *r_refract;
cvar_t *r_burst;

unsigned long rm_noop_calls;

/* the entities of the current view not drawn, by class (metal_stats) */
static unsigned long skip_sprite, skip_beam, skip_null, skip_btrans, skip_ent;

/* the view of the current frame (R_SetupGL) */
static rm_view_t r_view;
static rm_viewport_t r_view_out;   /* its rectangle in the frame, which RM_GB_Begin draws smaller (TASK375) */
rm_inset_t rm_place;

/*
 * FIX533: the view behind an open menu (header/rm_hold.h). rm_hold_fd is
 * the view the kept picture was drawn for, with its place in the frame.
 */
static rm_hold_t rm_hold;
static refdef_t rm_hold_fd;
static rm_inset_t rm_hold_place;

static qboolean rm_opened;
static int rm_prev_mode = 4;

/*
 * The hardware gate of ray tracing (RT8, TASK60; header/rm_rtgate.h): the
 * device's path, decided in RI_Init, and the effect switches of the table,
 * which RM_RTG_Frame puts back to 0 before each frame on a device without
 * ray tracing. The decisions are rm_rtgate.c's (host-tested); this glue
 * reads the cvars and sets them.
 */
static rm_rtg_t rm_rtg;
static rm_rtg_state_t rm_rtg_state;
static cvar_t *rm_rtg_effects[RM_RTG_MAX_EFFECTS];
static int rm_rtg_neffects;
/* whether the gate has a path, for the menu's ray-tracing screen (TASK194); read only */
static cvar_t *r_rt_available;
/*
 * The presentation mode (TASK183, docs/plans/presentation-modes.md):
 * r_presentation read at RI_Init (start-up and vid_restart) into the mode
 * this device runs. The mode is an overlay (RM_Effect): it writes no cvar.
 */
static cvar_t *r_presentation;
static int rm_presentation = RM_PRES_STOCK;
/* Retro's post-process (TASK184, PM2; the plan's section 5.1): its output filter and its gamma curve */
static cvar_t *r_retro_filter;
static cvar_t *r_retro_gamma;

/* TASK195: the tuning harness's B side, "" for A (the client's rt_ab writes it) */
static cvar_t *r_rt_ab;

/*
 * TASK190 slice 3: RT-primary's scaler row (rm_pres_fx). Whether the
 * device has the MetalFX temporal scaler and its GPU families (for the
 * default internal size), read with the presentation at start-up and at
 * vid_restart; whether the view being drawn has its internal size below
 * its output, set at the start of each view (RM_PresBelow). A development
 * view (rm_rtfx_show_asked, the effect table's) is drawn unscaled (the
 * card's default 2).
 */
static int rm_pres_temporal;
static unsigned rm_pres_families;
static int rm_pres_below;
static cvar_t *r_metalfx_scale_ref;
static cvar_t *scr_viewsize_ref;   /* FIX245: the client's viewsize, read only (RM_PresFirstView) */

int
RM_PresentationMode(void)
{
	return rm_presentation;
}

const char *
RM_EffectString(const cvar_t *cv)
{
	static char b[RM_AB_MAXVALUE];

	if (r_rt_ab && r_rt_ab->string[0] && rm_ab_value(r_rt_ab->string, cv->name, b, sizeof(b)))
	{
		return b;
	}

	return cv->string;
}

int
RM_EffectOverlaid(const cvar_t *cv)
{
	return rm_effect_overlaid(rm_presentation, r_rt_ab ? r_rt_ab->string : NULL, cv->name);
}

float
RM_Effect(const cvar_t *cv)
{
	char b[RM_AB_MAXVALUE];
	float user = cv->value;

	if (r_rt_ab && r_rt_ab->string[0] && rm_ab_value(r_rt_ab->string, cv->name, b, sizeof(b)))
	{
		user = (float)strtod(b, NULL);
	}

	if (!strcmp(cv->name, "r_metalfx"))
	{
		/* TASK113: r_rt_denoiser 2 reads it as the denoised scaler while an effect is wanted (a development view is unscaled) */
		return rm_dn_metalfx(RM_FX_Denoiser(), rm_rtfx_wanted() && !rm_rtfx_show_asked(),
				rm_pres_fx(rm_presentation, user, rm_pres_temporal, rm_rtfx_show_asked(), rm_pres_below));
	}

	/* TASK113: the accumulation and the bilateral pass are RT7's, which only r_rt_denoiser 1 runs */
	if (!strcmp(cv->name, "r_rt_temporal"))
	{
		return rm_dn_temporal(RM_FX_Denoiser(), rm_pres_value(rm_presentation, cv->name, user));
	}

	return rm_pres_value(rm_presentation, cv->name, user);
}

/*
 * r_hdr (TASK196, HD2 and HD3; docs/plans/hdr-output.md): the float16
 * frame target, drawn as stock, tone-mapped to the peak in force at the
 * end of the 3D view and decoded to extended linear sRGB at the present.
 * Live: read each frame, applied between frames. -1 until the first
 * frame applies it. r_hdr_peak: the peak, held to the display's headroom
 * each frame (mtl_hdr_peak).
 */
static cvar_t *r_hdr, *r_hdr_peak;
/* HD5: the display's potential headroom as read (rmb_hdr_headroom), for the menu's greying; -1 for no reading */
static cvar_t *r_hdr_headroom;
static int rm_hdr_applied = -1;

/* metal_hdr_probe: frames since the ask, 0 when none is pending (a drawable is read within RM_HDR_PROBE_FRAMES) */
#define RM_HDR_PROBE_FRAMES 60
static int rm_hdr_probe_wait;

/* metal_hdr_info: the layer's format, colour space and EDR property, the headroom and the peak in force (read only) */
static void
R_HdrInfo_f(void)
{
	char line[256];
	float now, potential;

	if (rmb_hdr_info(line, sizeof(line)))
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}

	rmb_hdr_headroom(&now, &potential);

	if (rm_hdr_peak_line(r_hdr_peak->value, now, line, sizeof(line)))
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}
}

/* metal_hdr_probe <x> <y>: one pixel of the next drawable presented, printed when it is read */
static void
R_HdrProbe_f(void)
{
	int x, y;

	/* each coordinate held to [0, INT_MAX] (rm_hdr_probe_args), so an ask from here never cancels */
	if ((ri.Cmd_Argc() != 3) || !rm_hdr_probe_args(ri.Cmd_Argv(1), ri.Cmd_Argv(2), &x, &y))
	{
		R_Printf(PRINT_ALL, "usage: metal_hdr_probe <x> <y>: one pixel of the drawable, from its top left "
				"(whole numbers, held to the drawable's size)\n");
		return;
	}

	rmb_hdr_probe_ask(x, y);
	rm_hdr_probe_wait = 1;
}

/* the probe's answer, once its drawable is read, or that none was presented to read */
static void
R_HdrProbeFrame(void)
{
	unsigned char px[8];
	char line[256];
	int fmt, x, y;

	if (!rm_hdr_probe_wait)
	{
		return;
	}

	if (rmb_hdr_probe_take(&fmt, &x, &y, px))
	{
		rm_hdr_probe_wait = 0;

		if (rm_hdr_probe_format(fmt, x, y, px, line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}
	}
	else if (++rm_hdr_probe_wait > RM_HDR_PROBE_FRAMES)
	{
		rm_hdr_probe_wait = 0;
		rmb_hdr_probe_ask(-1, -1);
		R_Printf(PRINT_ALL, "ref_metal: hdr: probe: no drawable was presented in %d frames "
				"(the display may be off or asleep, or the window hidden); nothing read\n", RM_HDR_PROBE_FRAMES);
	}
}

/* the renderer's shutdown: a probe still waiting for its drawable is cancelled, with one line, not timed out later */
void
RM_HdrProbeCancel(void)
{
	if (rm_hdr_probe_cancel(&rm_hdr_probe_wait))
	{
		R_Printf(PRINT_ALL, "ref_metal: hdr: probe cancelled (the renderer was shut down)\n");
	}
}

/*
 * r_hdr_headroom (HD5): the potential headroom, which decides the menu's
 * greying of the HDR items, written when its value differs (Cvar_Set ignores
 * an equal string; the window may move to another display); -1 while there
 * is no reading.
 */
static void
R_HdrHeadroomReport(float potential)
{
	const float v = rm_hdr_headroom_value(potential);
	char buf[32];

	if (r_hdr_headroom && (r_hdr_headroom->value != v || !r_hdr_headroom->string[0]) &&
			rm_hdr_headroom_text(potential, buf, sizeof(buf)))
	{
		ri.Cvar_Set("r_hdr_headroom", buf);
	}
}

/* r_hdr and the presentation (Retro runs the stock formats) into the layer, between frames */
static void
R_HdrFrame(void)
{
	/* Retro holds r_hdr 1 off; a failed float16 pipeline (rmb_hdr_fail) holds it off until the next renderer start (vid_restart) */
	/* through the tuning harness's B side (RM_Effect, TASK195; HD5), which is empty outside an A/B */
	const int asked = rm_hdr_mode(RM_Effect(r_hdr));
	const float peak = RM_Effect(r_hdr_peak);
	const int retro = asked && (rm_presentation == RM_PRES_RETRO);
	const int active = rm_hdr_active(asked, rm_presentation == RM_PRES_RETRO) && !rmb_hdr_failed();
	const int live = rm_hdr_applied >= 0;
	/* r_hdr_peak's change, taken every frame, so a value set before the first frame is not reported */
	const int peak_changed = r_hdr_peak->modified;
	float now, potential;
	int level;
	char line[256];
	static int retro_said;

	r_hdr_peak->modified = false;
	R_HdrProbeFrame();

	/* the peak in force this frame: r_hdr_peak held to [1, 16] and to the headroom now */
	rmb_hdr_headroom(&now, &potential);
	rmb_hdr_peak_set(mtl_hdr_peak(peak, now));
	R_HdrHeadroomReport(potential);

	/* the player is told where r_hdr 1 does not show: no range on the display, or a pipeline that failed */
	level = (active ? rm_hdr_range(now, potential) : !asked) ? PRINT_REPORT : PRINT_ALL;

	/*
	 * said on a live change only: neither a stock run nor a start with
	 * r_hdr 1 prints, so no notify line lands in a recorded frame. The
	 * Retro line is said once per r_hdr 1 under Retro; it changes nothing
	 * on the layer, so it sits before the early return.
	 */
	if (!retro)
	{
		retro_said = 0;
	}
	else if (!retro_said)
	{
		retro_said = 1;

		if (live)
		{
			R_Printf(PRINT_ALL, "ref_metal: hdr: off: Retro is a 16-bit SDR look\n");
		}
	}

	if (active == rm_hdr_applied)
	{
		/* the report again on a live r_hdr_peak change while the float16 path is on */
		if (active && live && peak_changed && rm_hdr_report(1, peak, now, potential, line, sizeof(line)))
		{
			R_Printf(level, "%s\n", line);
		}

		return;
	}

	rmb_hdr_set(active);

#if defined(__APPLE__) && TARGET_OS_IPHONE
	/* FIX259: one line, on a live change only, when the layer goes into EDR on iOS (the device log shows the format, colour space and headroom) */
	if (live && active && rmb_hdr_on() && rmb_hdr_info(line, sizeof(line)))
	{
		R_Printf(PRINT_REPORT, "%s\n", line);
	}
#endif

	/* on a live change only, and "off" only from on (a Retro hold says its own line above) */
	if (live && (active || (rm_hdr_applied > 0)) && rm_hdr_report(active, peak, now, potential, line, sizeof(line)))
	{
		R_Printf(level, "%s\n", line);
	}

	rm_hdr_applied = active;
}

/* gl1's clear colour for r_clear 1 */
static const float rm_clear_color[4] = { 1.0f, 0.0f, 0.5f, 0.5f };

static void
R_Register(void)
{
	r_clear = ri.Cvar_Get("r_clear", "0", 0);
	r_mode = ri.Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	r_customwidth = ri.Cvar_Get("r_customwidth", "1024", CVAR_ARCHIVE);
	r_customheight = ri.Cvar_Get("r_customheight", "768", CVAR_ARCHIVE);
	r_norefresh = ri.Cvar_Get("r_norefresh", "0", 0);
	r_vsync = ri.Cvar_Get("r_vsync", "1", CVAR_ARCHIVE);
	vid_fullscreen = ri.Cvar_Get("vid_fullscreen", "0", CVAR_ARCHIVE);
	metal_stats = ri.Cvar_Get("metal_stats", "0", 0);
	/* "optimize speed": its state, the client's; and the frames presented, written only while it measures */
	rm_optimize_state = ri.Cvar_Get("optimize_state", "0", 0);
	metal_presented = ri.Cvar_Get("metal_presented", "0", 0);
	metal_gpu_busy = ri.Cvar_Get("metal_gpu_busy", "", 0);
	metal_view_size = ri.Cvar_Get("metal_view_size", "", 0);
	metal_rate_start = ri.Cvar_Get("metal_rate_start", "1", 0);
	r_presentation = ri.Cvar_Get("r_presentation", "0", CVAR_ARCHIVE);
	/* TASK186: the Voodoo3's filter and gamma, as the captures of that board show them */
	r_retro_filter = ri.Cvar_Get("r_retro_filter", "1", CVAR_ARCHIVE);
	r_retro_gamma = ri.Cvar_Get("r_retro_gamma", "2", CVAR_ARCHIVE);
	r_rt_ab = ri.Cvar_Get("r_rt_ab", "", 0);
	r_metalfx_scale_ref = ri.Cvar_Get("r_metalfx_scale", "0", CVAR_ARCHIVE);
	scr_viewsize_ref = ri.Cvar_Get("viewsize", "100", CVAR_ARCHIVE);   /* as the client registers it (cl_screen.c) */
	r_rt_ab->modified = false;   /* the report line is for a flip, not for the start */
	metal_lightmap_filter = ri.Cvar_Get("metal_lightmap_filter", "0", CVAR_ARCHIVE);

	/* gl1's, by gl1's names and defaults (gl1_main.c, R_Register) */
	gl_texturemode = ri.Cvar_Get("gl_texturemode", "GL_LINEAR_MIPMAP_NEAREST", CVAR_ARCHIVE);
	gl_anisotropic = ri.Cvar_Get("r_anisotropic", "0", CVAR_ARCHIVE);
	vid_gamma = ri.Cvar_Get("vid_gamma", "1.2", CVAR_ARCHIVE);
	r_retexturing = ri.Cvar_Get("r_retexturing", "1", CVAR_ARCHIVE);
	r_validation = ri.Cvar_Get("r_validation", "0", CVAR_ARCHIVE);
	gl_nolerp_list = ri.Cvar_Get("r_nolerp_list", "pics/conchars.pcx pics/ch1.pcx pics/ch2.pcx pics/ch3.pcx", CVAR_ARCHIVE);
	r_lerp_list = ri.Cvar_Get("r_lerp_list", "", CVAR_ARCHIVE);
	r_2D_unfiltered = ri.Cvar_Get("r_2D_unfiltered", "0", CVAR_ARCHIVE);
	r_videos_unfiltered = ri.Cvar_Get("r_videos_unfiltered", "0", CVAR_ARCHIVE);
	r_scale8bittextures = ri.Cvar_Get("r_scale8bittextures", "0", CVAR_ARCHIVE);
	metal_2d_sharp = ri.Cvar_Get("metal_2d_sharp", "0", CVAR_ARCHIVE);
	metal_colorspace = ri.Cvar_Get("metal_colorspace", "0", CVAR_ARCHIVE);
	rmb_colorspace_set(rm_colorspace_mode(metal_colorspace->value));   /* applied when the layer is attached */
	metal_colorspace->modified = false;
	metal_hud = ri.Cvar_Get("metal_hud", "0", CVAR_ARCHIVE);
	rmb_hud_set(rm_hud_mode(metal_hud->value));   /* applied when the layer is attached */
	metal_hud->modified = false;
	r_hdr = ri.Cvar_Get("r_hdr", "0", CVAR_ARCHIVE);
	r_hdr_peak = ri.Cvar_Get("r_hdr_peak", "4", CVAR_ARCHIVE);
	r_hdr_headroom = ri.Cvar_Get("r_hdr_headroom", "-1", 0);
	r_farsee = ri.Cvar_Get("r_farsee", "0", CVAR_LATCH | CVAR_ARCHIVE);
	r_fullbright = ri.Cvar_Get("r_fullbright", "0", 0);
	r_drawworld = ri.Cvar_Get("r_drawworld", "1", 0);
	r_novis = ri.Cvar_Get("r_novis", "0", 0);
	r_cull = ri.Cvar_Get("r_cull", "1", 0);
	gl_polyblend = ri.Cvar_Get("gl_polyblend", "1", 0);
	r_2d_brightness = ri.Cvar_Get("r_2d_brightness", "1", CVAR_ARCHIVE);
	r_fixsurfsky = ri.Cvar_Get("r_fixsurfsky", "0", CVAR_ARCHIVE);
	gl_znear = ri.Cvar_Get("gl_znear", "4", CVAR_ARCHIVE);
	r_lockpvs = ri.Cvar_Get("r_lockpvs", "0", 0);
	gl1_waterwarp = ri.Cvar_Get("gl1_waterwarp", "1.0", CVAR_ARCHIVE);
	r_water_ripple = ri.Cvar_Get("r_water_ripple", "1", CVAR_ARCHIVE);
	r_bloom = ri.Cvar_Get("r_bloom", "0", CVAR_ARCHIVE);
	r_rt_mood = ri.Cvar_Get("r_rt_mood", "0", CVAR_ARCHIVE);
	r_rt_mood_strength = ri.Cvar_Get("r_rt_mood_strength", "0.75", CVAR_ARCHIVE);
	r_lightlevel = ri.Cvar_Get("r_lightlevel", "0", 0);
	gl1_overbrightbits = ri.Cvar_Get("gl1_overbrightbits", "0", CVAR_ARCHIVE);
	r_modulate = ri.Cvar_Get("r_modulate", "1", CVAR_ARCHIVE);
	gl_lightmap = ri.Cvar_Get("r_lightmap", "0", 0);
	gl1_dynamic = ri.Cvar_Get("gl1_dynamic", "1", 0);
	r_pixel_dlights = ri.Cvar_Get("r_pixel_dlights", "1", CVAR_ARCHIVE);
	gl1_flashblend = ri.Cvar_Get("gl1_flashblend", "0", 0);
	gl1_minlight = ri.Cvar_Get("gl1_minlight", "0", CVAR_ARCHIVE);
	gl3_colorlight = ri.Cvar_Get("gl3_colorlight", "1", CVAR_ARCHIVE);   /* gl3's, by its name (TASK382) */
	gl_zfix = ri.Cvar_Get("gl_zfix", "0", 0);
	r_drawentities = ri.Cvar_Get("r_drawentities", "1", 0);
	r_lerpmodels = ri.Cvar_Get("r_lerpmodels", "1", 0);
	r_md5 = ri.Cvar_Get("r_md5", "0", CVAR_ARCHIVE);   /* read at model load (TASK270) */
	r_md5_glow = ri.Cvar_Get("r_md5_glow", "0", CVAR_ARCHIVE);   /* off; the pictures at a registration, the draw each frame (TASK424) */
	r_skin_detail = ri.Cvar_Get("r_skin_detail", "0", CVAR_ARCHIVE);   /* off; the pictures at a skin's load, the strength each frame (TASK437) */
	gl_lefthand = ri.Cvar_Get("hand", "0", CVAR_USERINFO | CVAR_ARCHIVE);
	r_gunfov = ri.Cvar_Get("r_gunfov", "80", CVAR_ARCHIVE);
	gl_shadows = ri.Cvar_Get("r_shadows", "0", CVAR_ARCHIVE);
	gl1_stencilshadow = ri.Cvar_Get("gl1_stencilshadow", "0", CVAR_ARCHIVE);
	gl1_particle_min_size = ri.Cvar_Get("gl1_particle_min_size", "2", CVAR_ARCHIVE);
	gl1_particle_max_size = ri.Cvar_Get("gl1_particle_max_size", "40", CVAR_ARCHIVE);
	gl1_particle_size = ri.Cvar_Get("gl1_particle_size", "40", CVAR_ARCHIVE);
	gl1_particle_att_a = ri.Cvar_Get("gl1_particle_att_a", "0.01", CVAR_ARCHIVE);
	gl1_particle_att_b = ri.Cvar_Get("gl1_particle_att_b", "0.0", CVAR_ARCHIVE);
	gl1_particle_att_c = ri.Cvar_Get("gl1_particle_att_c", "0.01", CVAR_ARCHIVE);
	gl1_particle_square = ri.Cvar_Get("gl1_particle_square", "0", CVAR_ARCHIVE);
	metal_particle_cap = ri.Cvar_Get("metal_particle_cap", "0", CVAR_ARCHIVE);
	gl1_pointparameters = ri.Cvar_Get("gl1_pointparameters", "1", CVAR_ARCHIVE);
	r_particle_fade = ri.Cvar_Get("r_particle_fade", "1.2", CVAR_ARCHIVE);
	r_particle_soft = ri.Cvar_Get("r_particle_soft", "0", CVAR_ARCHIVE);
	r_refract = ri.Cvar_Get("r_refract", "0", CVAR_ARCHIVE);
	r_burst = ri.Cvar_Get("r_burst", "0", CVAR_ARCHIVE);   /* off: the explosions' models; read each frame (docs/runbook/TASK457.md) */

	ri.Cmd_AddCommand("screenshot", R_ScreenShot);
	ri.Cmd_AddCommand("imagelist", R_ImageList_f);
	ri.Cmd_AddCommand("modellist", Mod_Modellist_f);
	ri.Cmd_AddCommand("metal_hdr_info", R_HdrInfo_f);
	ri.Cmd_AddCommand("metal_hdr_probe", R_HdrProbe_f);
}

/* from gl1_main.c */
static qboolean
SetMode_impl(int *pwidth, int *pheight, int mode, int fullscreen)
{
	R_Printf(PRINT_ALL, "Setting mode %d:", mode);

	if ((mode >= 0) && !ri.Vid_GetModeInfo(pwidth, pheight, mode))
	{
		R_Printf(PRINT_ALL, " invalid mode\n");
		return false;
	}

	if ((mode == -2) && !ri.GLimp_GetDesktopMode(pwidth, pheight))
	{
		R_Printf(PRINT_ALL, " can't detect mode\n");
		return false;
	}

	R_Printf(PRINT_ALL, " %dx%d (vid_fullscreen %i)\n", *pwidth, *pheight, fullscreen);

	if (!ri.GLimp_InitGraphics(fullscreen, pwidth, pheight))
	{
		return false;
	}

	/* The drawable size where the client takes it for viddef: the
	   client's rule, GLimp_DrawableInPixels() (glimp_hidpi.c, linked
	   in), on the inputs the client and soft give it. vid_fullscreen
	   holds the value the window was just made with: GLimp_InitGraphics()
	   writes the value passed into it (0 in the fallback below, 2 for a
	   cvar of 2.5), and 0 when it fell back to a window on its own.
	   tests/check-mode-size.sh keeps this call equal to soft's. */
	if (GLimp_DrawableInPixels(IsHighDPIaware, (int)vid_fullscreen->value, r_mode->value))
	{
		RI_GetDrawableSize(pwidth, pheight);
	}

	return true;
}

static qboolean
R_SetMode(void)
{
	int fullscreen = (int)vid_fullscreen->value;

	vid.width = r_customwidth->value;
	vid.height = r_customheight->value;

	if (SetMode_impl(&vid.width, &vid.height, r_mode->value, fullscreen))
	{
		rm_prev_mode = (r_mode->value == -1) ? 4 : (int)r_mode->value;
		return true;
	}

	if (r_mode->value == rm_prev_mode)
	{
		return false;
	}

	ri.Cvar_SetValue("r_mode", rm_prev_mode);
	r_mode->modified = false;

	if (!SetMode_impl(&vid.width, &vid.height, rm_prev_mode, 0))
	{
		R_Printf(PRINT_ALL, "ref_metal::R_SetMode() - could not revert to safe mode\n");
		return false;
	}

	return true;
}

static void
RM_Close(void)
{
	rmb_stats_t s;
	rm_ledger_t l;
	char line[RM_STATS_LINE];

	if (!rm_opened)
	{
		return;
	}

	rmb_close(&s, &l);
	s.noop_calls = rm_noop_calls;
	rm_opened = false;

	if (metal_stats && metal_stats->value && rm_stats_format(&s, &l, line, sizeof(line)))
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}

	/* the frames of an open menu, and the scenes drawn for them (FIX533) */
	if (metal_stats && metal_stats->value && rm_hold.scenes)
	{
		R_Printf(PRINT_ALL, "ref_metal: menu: %lu scenes drawn, %lu frames without one\n",
			rm_hold.scenes, rm_hold.shows);
	}

	memset(&rm_hold, 0, sizeof(rm_hold));

	RM_MD5_Stats(metal_stats && metal_stats->value);   /* the skinned MD5 frames (TASK270), when there were any */

	/* the presented rate over a window (TASK161), beside the totals */
	if (metal_stats && metal_stats->value && rm_rate.seen &&
		mtl_rate_format("ref_metal: metal_rate:", &rm_rate, rm_rate_start, s.present_held,
			s.no_drawable, line, sizeof(line)))
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}

	rm_ledger_format(&l, line, sizeof(line));
	R_Printf(PRINT_ALL, "%s\n", line);
}

/* gl1's RI_BeginFrame clears these six together once R_TextureMode ran */
static void
RM_ClearTextureModeFlags(void)
{
	gl_texturemode->modified = false;
	gl_anisotropic->modified = false;
	gl_nolerp_list->modified = false;
	r_lerp_list->modified = false;
	r_2D_unfiltered->modified = false;
	r_videos_unfiltered->modified = false;
}

/*
 * The gate's step before a frame draws (and once at RI_Init): the effect
 * switches it lists are named in a line, then set to 0. Without ray
 * tracing a switch set at the console reads 0 again before the next frame.
 */
static void
RM_RTG_Frame(void)
{
	float v[RM_RTG_MAX_EFFECTS];
	rm_rtg_out_t o;
	char line[256];
	int k;

	/* r_rt_available is the renderer's: a value written to it is put back */
	if (r_rt_available && r_rt_available->modified)
	{
		ri.Cvar_Set("r_rt_available", rm_rtg_traces(&rm_rtg) ? "1" : "0");
		r_rt_available->modified = false;
	}

	for (k = 0; k < rm_rtg_neffects; k++)
	{
		v[k] = rm_rtg_effects[k]->value;
	}

	rm_rtg_step(rm_rtg.path, v, rm_rtg_neffects, &rm_rtg_state, &o);

	for (k = 0; k < o.nsay; k++)
	{
		rm_rtg_reset_format(rm_rtg_effects[o.say[k]]->name, &rm_rtg, line, sizeof(line));
		R_Printf(PRINT_ALL, "%s\n", line);
	}

	for (k = 0; k < o.nreset; k++)
	{
		ri.Cvar_Set(rm_rtg_effects[o.reset[k]]->name, "0");
	}
}

/* the table's effect switches, which the scenes' Init created; each reads 0 from here on where the path is none */
static void
RM_RTG_Init(void)
{
	const char *name;
	int k;

	for (k = 0; (k < RM_RTG_MAX_EFFECTS) && ((name = rm_rtg_effect(k)) != NULL); k++)
	{
		rm_rtg_effects[k] = ri.Cvar_Get(name, "0", 0);   /* an effect switch defaults to 0 (rm_rtgate_test --names) */
	}

	rm_rtg_neffects = k;
	r_rt_available = ri.Cvar_Get("r_rt_available", "0", 0);
	r_rt_available->modified = true;   /* set by the frame step below */
	rm_rtg_state_reset(&rm_rtg_state);
	RM_RTG_Frame();
}

/* why the renderer does not start, "" while nothing failed */
static char rm_why[256];

void
RM_Why(const char *step, const char *why)
{
	Q_strlcpy(rm_why, why, sizeof(rm_why));
	R_Printf(PRINT_ALL, "%s: %s\n", step, why);
}

static qboolean
RI_Init(void)
{
	rmb_caps_t caps, rtcaps;
	char err[256], families[64], line[256];
	int families_whole;

	R_Printf(PRINT_ALL, "Refresh: " REF_VERSION "\n");
	R_Printf(PRINT_ALL, "Client: " APPVERSION "\n\n");

	Swap_Init();   /* LittleShort and the rest, which the loaders in files/ call (gl1_main.c) */
	R_Register();
	rm_noop_calls = 0;

	/* before the first command buffer: its completion handler is this image's code */
	if (!RM_KeepMapped())
	{
		R_Printf(PRINT_ALL, "ref_metal: cannot keep the module mapped (RTLD_NODELETE)\n");
	}

	if (!rmb_open(&caps, err, sizeof(err)))
	{
		RM_Why("ref_metal", err);
		return false;
	}

	rm_opened = true;
	mtl_rate_reset(&rm_rate);
	rm_rate_start = metal_rate_start->value;
	rm_rate_frames = 0;

	/* the capability report, once per context */
	/* a list the buffer cut short ends in "..." and is said so: never a cut name taken for a whole one (FIX251) */
	families_whole = rm_caps_family_report(caps.families, families, sizeof(families));
	R_Printf(PRINT_ALL, "Metal device: %s\n", caps.device);
	R_Printf(PRINT_ALL, "Metal supportsFamily (apple%d to apple%d): %s\n", RMB_FAMILY_FLOOR, RMB_FAMILY_LAST, families);
	if (!families_whole)
	{
		R_Printf(PRINT_ALL, "ref_metal: the GPU family list was cut short\n");
	}
	R_Printf(PRINT_ALL, "Metal supportsRaytracing: %s, supportsRaytracingFromRender: %s\n",
			caps.raytracing ? "yes" : "no", caps.raytracing_render ? "yes" : "no");

	/* the ray-tracing path (RT8, TASK60): one line, at start-up and at vid_restart */
	rm_rtg = rm_rtg_decide(caps.families, caps.raytracing, caps.raytracing_render);
	rm_rtg_format(&rm_rtg, line, sizeof(line));
	R_Printf(PRINT_ALL, "%s\n", line);

	/* TASK126 slice 6: where the device traces no rays, the effect scales do nothing, and the line says so */
	if (rm_rtg_scales_format(&rm_rtg, line, sizeof(line)))
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}

	/* the presentation mode (TASK183): one line beside the gate's, the mode in use */
	{
		int why;

		rm_presentation = rm_pres_decide(r_presentation->value, rm_rtg.path, &why);
		rm_pres_format(r_presentation->value, rm_presentation, why, line, sizeof(line));
		R_Printf(PRINT_ALL, "%s\n", line);

		/* TASK190 slice 3: RT-primary's scaler, the temporal one, or off where the device has none */
		rm_pres_temporal = (rmb_fx_support() & RM_FX_HAS(RM_FX_TEMPORAL)) != 0;
		rm_pres_families = caps.families;
		rm_pres_below = 0;

		if (rm_pres_fx_format(rm_presentation, rm_pres_temporal, line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}

		/* TASK185: no Retro view pass left from before a vid_restart (the image stays mapped); RI_RenderFrame sets it per frame */
		rmb_gbuf_set_retro(0, MTL_RETRO_NO_FILTER, 1.0f);
	}

	if (!rm_caps_floor_ok(caps.families))
	{
#if defined(TARGET_OS_SIMULATOR) && TARGET_OS_SIMULATOR
		/* the iOS, tvOS and visionOS simulators report no Apple GPU
		   family; the floor is the device's, checked on the device */
		R_Printf(PRINT_ALL, "ref_metal: the device floor (apple%d) is not checked in the simulator\n",
				RMB_FAMILY_FLOOR);
#else
		/* the whole line in one literal: the pins look for it in the source (fallback_may, scripts/pins.sh) */
		snprintf(line, sizeof(line), "ref_metal: the Metal device supports no Apple GPU family from apple%d on; ref_metal needs one",
				RMB_FAMILY_FLOOR);
		RM_Why("ref_metal", line + strlen("ref_metal: "));
		RM_Close();
		return false;
#endif
	}

	if (!R_SetMode())
	{
		R_Printf(PRINT_ALL, "ref_metal::%s - could not R_SetMode()\n", __func__);
		RI_ShutdownContext();
		RM_Close();
		return false;
	}

	RM_MSAA_Init();   /* r_msaa_samples and the 3D pass's pipelines for it (TASK360) */
	R_InitParticles();    /* gl1's R_SetDefaultState: the point state, gl1_pointparameters taken */
	R_InitImages();   /* runs R_TextureMode: the flags RI_BeginFrame tests start clear */
	RM_ClearTextureModeFlags();
	R_InitLight();    /* gl1's minlight table, which gl1 makes in R_InitImages */
	Mod_Init();
	R_InitBuiltinTextures();
	RM_InitDraw();
	rtcaps = caps;
	rtcaps.raytracing = rm_rtg_traces(&rm_rtg);   /* the scenes trace only where the gate has a path (TASK60) */
	RM_RT_Init(&rtcaps); /* the r_rt_* cvars (TASK53); builds nothing */
	RM_GB_Init();        /* the G-buffer's development cvars (TASK54) */
	RM_Detail_Init();    /* r_detail and its strengths (TASK432); makes nothing */
	RM_Gloss_Init();     /* r_rt_gloss (TASK430); makes nothing */
	RM_Marks_Init();     /* r_marks and the command r_mark (TASK427) */
	RM_FX_Init(&caps);   /* the MetalFX cvars and what the device supports (TASK111); makes no scaler */
	RM_RTG_Init();       /* the effect switches read 0 where there is no ray tracing (TASK60) */

	ri.Vid_MenuInit();
	return true;
}

/* The engine takes the last line of a start that fails for the message to the player (VID_LoadRenderer, TASK382) */
static qboolean
RI_Starts(void)
{
	rm_why[0] = '\0';

	if (RI_Init())
	{
		return true;
	}

	R_Printf(PRINT_ALL, "Metal did not start: %s\n", rm_why[0] ? rm_why : "no window for it could be made");
	return false;
}

static void
RI_Shutdown(void)
{
	RM_RT_Shutdown();   /* the ray-tracing objects, before the models and the device */
	ri.Cmd_RemoveCommand("screenshot");
	ri.Cmd_RemoveCommand("imagelist");
	ri.Cmd_RemoveCommand("modellist");
	ri.Cmd_RemoveCommand("metal_hdr_info");
	ri.Cmd_RemoveCommand("metal_hdr_probe");
	RM_Marks_Shutdown();   /* r_mark and the marks' picture (TASK427) */
	R_BurstShutdown();     /* r_burst's pipeline */
	Mod_FreeAll();
	RM_ShutdownDraw();
	RM_Detail_Shutdown();
	R_ShutdownImages();
	RI_ShutdownContext();
	RM_Close();
}

static void
RI_BeginFrame(float camera_separation)
{
	int dw = 0, dh = 0;
	rm_layout_t l;

	(void)camera_separation;   /* no stereo in ref_metal */

	/* without ray tracing an effect switch set since the last frame reads 0 before this one (TASK60) */
	RM_RTG_Frame();

	/* TASK195: a line each time rt_ab flips the side the scenes read */
	if (r_rt_ab && r_rt_ab->modified)
	{
		char line[160];

		r_rt_ab->modified = false;
		if (rm_ab_format(r_rt_ab->string, line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}
	}

	/* the layer's displaySyncEnabled, read back by IsVSyncActive (gl1 sets the swap interval) */
	if (r_vsync->modified)
	{
		r_vsync->modified = false;
		rmb_set_vsync(r_vsync->value != 0);
		R_Printf(PRINT_DEVELOPER, "ref_metal: displaySyncEnabled %s\n", rmb_vsync() ? "on" : "off");
	}

	/* metal_colorspace (TASK121): the layer's colour space, between frames */
	if (metal_colorspace->modified)
	{
		metal_colorspace->modified = false;
		rmb_colorspace_set(rm_colorspace_mode(metal_colorspace->value));
	}

	/* metal_hud (TASK334): the layer's developerHUDProperties, between frames */
	if (metal_hud->modified)
	{
		metal_hud->modified = false;
		rmb_hud_set(rm_hud_mode(metal_hud->value));
	}

	/* r_hdr (TASK196): the layer and, at this frame, the colour targets and pipelines */
	R_HdrFrame();

	/* gl1's RI_BeginFrame: vid_gamma takes effect in R_InitImages, so through vid_restart */
	if (vid_gamma->modified)
	{
		vid_gamma->modified = false;
	}

	/*
	 * gl1's RI_BeginFrame: the sampler table follows the mode, and each
	 * image's sampler the lists and r_2D_unfiltered, between frames (gl1
	 * also tests r_videos_unfiltered, which RDraw_StretchRaw reads per call)
	 */
	if (gl_texturemode->modified || gl_anisotropic->modified
		|| gl_nolerp_list->modified || r_lerp_list->modified
		|| r_2D_unfiltered->modified || r_videos_unfiltered->modified)
	{
		R_TextureMode(gl_texturemode->string);
		RM_ClearTextureModeFlags();
	}

	/* gl1's RI_BeginFrame: gl1_overbrightbits is 0, 1, 2 or 4 */
	if (gl1_overbrightbits->modified)
	{
		ri.Cvar_SetValue("gl1_overbrightbits", rm_overbright(gl1_overbrightbits->value));
		gl1_overbrightbits->modified = false;
	}

	if (gl3_colorlight->modified)
	{
		gl3_colorlight->modified = false;
		R_LightColorChanged();
	}

	/* gl1's RI_BeginFrame: GL_POINT_SMOOTH, or the particle texture without point parameters */
	if (gl1_particle_square->modified)
	{
		R_ParticleSquare();
		gl1_particle_square->modified = false;
	}

	/*
	 * gl1's R_Clear, the last step of its RI_BeginFrame: the colour clear
	 * with r_clear, for every frame, with or without a 3D view. Without
	 * r_clear gl1 clears no colour, so the frame starts on what the
	 * buffer holds, which GL leaves undefined; here it starts black, as
	 * on the shim (the reference), which clears its first pass of a
	 * frame to black (TASK87: the cracks of the world show it).
	 */
#if defined(__APPLE__) && TARGET_OS_IPHONE
	/*
	 * TASK172: the window follows the screen (a rotation, a fold or an
	 * unfold of an iPhone Duo) with no vid_restart. viddef is the safe
	 * rectangle of the window now, the size the client's viddef took
	 * from RI_GetDrawableSize too (GLimp_ScreenEvent), and
	 * rmb_frame_begin remakes the targets and the drawable for it. A
	 * window with no pixels keeps the last size.
	 */
	{
		int sw, sh;

		RI_GetDrawableSize(&sw, &sh);

		if ((sw > 0) && (sh > 0) && ((sw != vid.width) || (sh != vid.height)))
		{
			vid.width = sw;
			vid.height = sh;
		}
	}
#endif

	rmb_2d_bright_set(rm_2d_bright(r_2d_brightness->value, rm_2d_gamma));

	/* the mode's size, as gl1 draws and reads it; the window's pixels for the drawable (FIX45) */
	{
		/*
		 * On iPhone and iPad the frame is the window's pixels and viddef lies in its safe rectangle (TASK352);
		 * on tvOS and visionOS the frame is viddef, presented into the rectangle; no inset elsewhere
		 */
#if defined(__APPLE__) && TARGET_OS_IOS && !TARGET_OS_TV && !TARGET_OS_VISION
		const int extend = 1;
#else
		const int extend = 0;
#endif
		rm_inset_t in;

		RI_GetLayer(&dw, &dh, &in);
		rm_frame_layout(vid.width, vid.height, dw, dh, &in, extend, &l);
		rm_place = l.place;
		rmb_present_inset_set(&l.present);
		rmb_2d_place_set(&l.place);
	}
	rmb_frame_begin(l.w, l.h, dw, dh, r_clear->value ? rm_clear_color : NULL);
}

/* from gl1_main.c */
static void
R_SetupFrame(void)
{
	mleaf_t *leaf;

	r_framecount++;

	/* build the transformation matrix for the given view angles */
	VectorCopy(r_newrefdef.vieworg, r_origin);

	AngleVectors(r_newrefdef.viewangles, vpn, vright, vup);

	/* current viewcluster */
	if (!(r_newrefdef.rdflags & RDF_NOWORLDMODEL))
	{
		if (!r_worldmodel)
		{
			ri.Sys_Error(ERR_DROP, "%s: bad world model", __func__);
			return;
		}

		r_oldviewcluster = r_viewcluster;
		r_oldviewcluster2 = r_viewcluster2;
		leaf = Mod_PointInLeaf(r_origin, r_worldmodel->nodes);
		r_viewcluster = r_viewcluster2 = leaf->cluster;

		/* check above and below so crossing solid water doesn't draw wrong */
		if (!leaf->contents)
		{
			/* look down a bit */
			vec3_t temp;

			VectorCopy(r_origin, temp);
			temp[2] -= 16;
			leaf = Mod_PointInLeaf(temp, r_worldmodel->nodes);

			if (!(leaf->contents & CONTENTS_SOLID) && (leaf->cluster != r_viewcluster2))
			{
				r_viewcluster2 = leaf->cluster;
			}
		}
		else
		{
			/* look up a bit */
			vec3_t temp;

			VectorCopy(r_origin, temp);
			temp[2] += 16;
			leaf = Mod_PointInLeaf(temp, r_worldmodel->nodes);

			if (!(leaf->contents & CONTENTS_SOLID) && (leaf->cluster != r_viewcluster2))
			{
				r_viewcluster2 = leaf->cluster;
			}
		}
	}

}

/*
 * gl1's clear of the RDF_NOWORLDMODEL rectangle (the player model of the
 * menu, R_SetupFrame): the colour 0.3 grey inside the view, drawn as one
 * quad over the viewport without a depth test; the 3D pass cleared the
 * depth when it opened (rmb_pass_3d) and nothing drew before the view.
 */
static void
R_ClearNoWorld(void)
{
	static const float quad[] = {
		-1, -1, 0,
		1, -1, 0,
		1, 1, 0,
		-1, 1, 0
	};
	static const float grey[4] = { 0.3f, 0.3f, 0.3f, 1.0f };
	float id[16];

	if (!(r_newrefdef.rdflags & RDF_NOWORLDMODEL))
	{
		return;
	}

	mtl_mat_identity(id);
	rmb_draw_color(quad, 4, grey, id, &r_view.vp, 0);
}

void
RM_EntitySkips(rmb_stats_t *s)
{
	s->sprite_skips = skip_sprite;
	s->beam_skips = skip_beam;
	s->null_skips = skip_null;
	s->bmodel_trans_skips = skip_btrans;
	s->ent_skips = skip_ent;
}

/*
 * one entity of the list, in the pass whose depth writes are
 * *depth_write: a beam gl1 draws ends with glDepthMask(GL_TRUE), so the
 * translucent entities after it write depth (gl1's state, kept)
 */
void
R_DrawEntity(const entity_t *currententity, int *depth_write)
{
	const model_t *currentmodel = currententity->model;

	if (currententity->flags & RF_BEAM)
	{
		int drawn;

		if (!R_DrawBeam(currententity, &r_view, &drawn))
		{
			skip_beam++;
		}

		if (drawn)
		{
			*depth_write = 1;
		}

		return;
	}

	if (!currentmodel)
	{
		if (!R_DrawNullModel(currententity, &r_view, *depth_write))
		{
			skip_null++;
		}

		return;
	}

	switch (currentmodel->type)
	{
		case mod_alias:
			if (!R_DrawAliasModel(currententity, currentmodel, &r_view, *depth_write))
			{
				skip_ent++;
			}

			break;
		case mod_brush:
			if (!R_DrawBrushModel(currententity, currentmodel, &r_view, *depth_write))
			{
				if (currententity->flags & RF_TRANSLUCENT)
				{
					skip_btrans++;
				}
				else
				{
					skip_ent++;
				}
			}

			break;
		case mod_sprite:
			if (!R_DrawSpriteModel(currententity, currentmodel, &r_view, *depth_write))
			{
				skip_sprite++;
			}

			break;
		default:
			ri.Sys_Error(ERR_DROP, "Bad modeltype");
			break;
	}
}

/*
 * from gl1_main.c: the opaque entities, then the translucent ones without
 * depth writes (gl1's glDepthMask(GL_FALSE)) until a beam turns them on
 * again, each in list order
 */
static void
R_DrawEntitiesOnList(void)
{
	const int n = r_drawentities->value ? rm_entity_count(r_newrefdef.num_entities) : 0;
	int i, depth_write;

	/* draw non-transparent first */
	for (i = 0; i < n; i++)
	{
		if (!(r_newrefdef.entities[i].flags & RF_TRANSLUCENT))
		{
			depth_write = 1;
			R_DrawEntity(&r_newrefdef.entities[i], &depth_write);
		}
	}

	R_GlowKeep();

	/* draw transparent entities; we could sort these if it ever becomes a problem... */
	depth_write = 0;

	for (i = 0; i < n; i++)
	{
		if (r_newrefdef.entities[i].flags & RF_TRANSLUCENT)
		{
			R_DrawEntity(&r_newrefdef.entities[i], &depth_write);
		}
	}
}

/*
 * from gl1_main.c, R_SetupGL and R_SetPerspective: the viewport, the
 * projection and the modelview as the shim computes them (common/
 * mtl_matrix.c), and their product as the shim's draws take it
 * (mgl_mat_mul(projection, modelview)). Culling of GL's front faces with
 * r_cull, depth LEQUAL (gl1's R_Clear), no blending: the back end's 3D
 * draws.
 */
static void
R_SetupGL(void)
{
	int tw = 0, th = 0;

	rmb_target_size(&tw, &th);
	rm_view_rect(r_newrefdef.x, r_newrefdef.y, r_newrefdef.width, r_newrefdef.height,
			vid.width, vid.height, &rm_place, r_newrefdef.rdflags, th, &r_view.vp);
	rm_view_ext(r_newrefdef.x, r_newrefdef.y, r_newrefdef.width, r_newrefdef.height,
			vid.width, vid.height, &rm_place, r_newrefdef.rdflags, &r_view.ext);
	r_view_out = r_view.vp;

	if (!rm_projection(r_view.proj, r_newrefdef.fov_y, r_newrefdef.width, r_newrefdef.height,
			gl_znear->value, r_farsee->value != 0, (r_newrefdef.rdflags & RDF_UNDERWATER) != 0,
			r_newrefdef.time, RM_Effect(r_water_ripple) ? 0.0f : gl1_waterwarp->value))
	{
		mtl_mat_identity(r_view.proj);   /* glFrustum refused: the identity glLoadIdentity left */
	}

	rm_proj_extend(r_view.proj, r_newrefdef.width, r_newrefdef.height, &r_view.ext);
	rm_view_matrix(r_view.world, r_newrefdef.viewangles, r_newrefdef.vieworg);
	mtl_mat_mul(r_view.mvp, r_view.proj, r_view.world);
	r_view.cull = r_cull->value != 0;
}

/*
 * TASK190 slice 3: whether this view's internal size under the temporal
 * scaler is below its output, as RM_FX_Begin sizes it (rm_fx_scale of the
 * view's rectangle, R_SetupGL's), before anything reads r_metalfx for it:
 * RT-primary runs its scaler only then (rm_pres_fx). The menu's player
 * model (RDF_NOWORLDMODEL), a second view drawn over the world in the
 * same frame, takes the forward path and is never scaled: it keeps the
 * world view's value, since one that changed between the two views would
 * free and remake the scaler every frame.
 */
static void
RM_PresBelow(const refdef_t *fd)
{
	int tw = 0, th = 0;
	rm_viewport_t vp;

	if (fd->rdflags & RDF_NOWORLDMODEL)
	{
		return;
	}

	rmb_target_size(&tw, &th);
	rm_view_rect(fd->x, fd->y, fd->width, fd->height, vid.width, vid.height, &rm_place, fd->rdflags, th, &vp);
	rm_pres_below = rm_fx_scale(RM_Effect(r_metalfx_scale_ref), rm_fx_default_rows(rm_pres_families), (int)vp.h,
			rmb_fx_max_ratio(RM_FX_TEMPORAL)) < 1.0f;
}

/*
 * FIX245: what the first world view of a map just loaded reads for fx
 * (r_metalfx), and its rectangle in out, asked at the end of the map's
 * registration, where RM_FX_MapLoaded makes that view's scaler. The view
 * is the client's full-screen one (SCR_CalcVrect at viewsize 100), and
 * its "below" state is set by RM_PresBelow itself, on that refdef, so
 * RT-primary reads its temporal scaler here as the view will, and not
 * the user's value that the state of an earlier view or of the
 * renderer's start gives. The state is put back before returning: the
 * view sets its own, and no frame drawn before it (the loading plaque, a
 * cinematic, a menu) reads this one. 0, with nothing written, where the
 * view cannot be told from here: before the first frame (no target yet),
 * with viewsize below 100 (the client's rectangle, not the renderer's to
 * compute), and when the next frame switches r_hdr's float16 path
 * (R_HdrFrame), which a scaler made now, in this frame's format, would
 * not survive.
 */
int
RM_PresFirstView(const cvar_t *fx, rm_viewport_t *out, float *v)
{
	const int was = rm_pres_below;
	int tw = 0, th = 0;
	refdef_t fd;

	rmb_target_size(&tw, &th);

	if ((tw < 1) || (th < 1) || ((int)scr_viewsize_ref->value < 100) ||
		((rm_hdr_active(rm_hdr_mode(RM_Effect(r_hdr)), rm_presentation == RM_PRES_RETRO) && !rmb_hdr_failed()) !=
		rm_hdr_applied))
	{
		return 0;
	}

	memset(&fd, 0, sizeof(fd));
	fd.width = vid.width;
	fd.height = vid.height;
	rm_view_rect(fd.x, fd.y, fd.width, fd.height, vid.width, vid.height, &rm_place, fd.rdflags, th, out);
	RM_PresBelow(&fd);
	*v = RM_Effect(fx);
	rm_pres_below = was;
	return 1;
}

/* from gl1_main.c: the screen blend, the 3D pass's last draw (design section 11) */
void
R_PolyBlend(void)
{
	static const float vtx[] = {
		10, 100, 100,
		10, -100, 100,
		10, -100, -100,
		10, 100, -100
	};
	float rgba[4], mv[16], mvp[16];

	if (!rm_polyblend(r_newrefdef.blend, rm_sw_gamma, gl_polyblend->value, rgba))
	{
		return;
	}

	rm_blend_matrix(mv);
	mtl_mat_mul(mvp, r_view.proj, mv);
	rmb_draw_color(vtx, 4, rgba, mvp, &r_view.vp, r_cull->value != 0);
}

/* the blend of a G-buffer view: over the frame after MetalFX's denoiser when that scales the view (FIX584), else R_PolyBlend's draw */
static void
R_BlendView(void)
{
	float rgba[4];

	if (!rm_polyblend(r_newrefdef.blend, rm_sw_gamma, gl_polyblend->value, rgba) || !rmb_fx_blend_late(rgba))
	{
		R_PolyBlend();
	}
}

/* the culling planes of a view that goes on into the insets (TASK352); R_SetFrustum's stay for any other */
static void
R_ExtendFrustum(void)
{
	float normal[4][3], dist[4];
	int i;

	if (!rm_extend_planes(r_view.mvp, r_origin, &r_view.ext, normal, dist))
	{
		return;
	}

	for (i = 0; i < 4; i++)
	{
		VectorCopy(normal[i], frustum[i].normal);
		frustum[i].dist = dist[i];
		frustum[i].signbits = (normal[i][0] < 0) | ((normal[i][1] < 0) << 1) | ((normal[i][2] < 0) << 2);
	}
}

/*
 * from gl1_main.c, R_RenderView up to its draws. The dynamic lights are
 * the renderer's checked copy from here on (R_TakeDlights)
 */
static void
R_RenderViewSetup(refdef_t *fd)
{
	r_newrefdef = *fd;
	R_TakeDlights();

	if (!r_worldmodel && !(r_newrefdef.rdflags & RDF_NOWORLDMODEL))
	{
		ri.Sys_Error(ERR_DROP, "%s: NULL worldmodel", __func__);
	}

	RM_WorldSkipsClear();
	skip_sprite = skip_beam = skip_null = skip_btrans = skip_ent = 0;
	R_PushDlights();
	R_SetupFrame();
	R_SetFrustum(vup, vpn, vright, r_origin, r_newrefdef.fov_x, r_newrefdef.fov_y, frustum);
	R_SetupGL();
	R_ExtendFrustum();
}

_Static_assert((MTL_GLOW_SURF_LIGHT == SURF_LIGHT) && (MTL_GLOW_SURF_SKY == SURF_SKY) &&
	(MTL_GLOW_SURF_TRANS == (SURF_TRANS33 | SURF_TRANS66)), "the bloom's surface flags");
_Static_assert((MTL_GLOW_RF_WEAPON == RF_WEAPONMODEL) && (MTL_GLOW_RF_FULLBRIGHT == RF_FULLBRIGHT) &&
	(MTL_GLOW_RF_DEPTHHACK == RF_DEPTHHACK) && (MTL_GLOW_RF_BEAM == RF_BEAM), "the bloom's entity flags");

int
R_BloomLook(void)
{
	return mtl_bloom_look(rm_presentation == RM_PRES_ENHANCED, rm_presentation == RM_PRES_RTPRIMARY,
			rm_presentation == RM_PRES_RETRO, rm_rtfx_wanted());
}

/* the bloom's strength for the view fd, 0 without it (TASK425; R_Bloom has the rule's words) */
float
R_BloomStrength(const refdef_t *fd)
{
	const float value = RM_Effect(r_bloom);

	return mtl_bloom_runs(value, R_BloomLook(), (fd->rdflags & RDF_NOWORLDMODEL) != 0,
			rm_rtfx_show_asked() || RM_GB_Show()) ? mtl_bloom_strength(value) : 0.0f;
}

/* from gl1_main.c, R_RenderView's draws */
static void
R_RenderViewDraw(void)
{
	R_ClearNoWorld();

	if (!(r_newrefdef.rdflags & RDF_NOWORLDMODEL))
	{
		R_MarkLeaves(); /* done here so we know if we're in water */
		R_DrawWorld(&r_view);
	}

	R_DrawEntitiesOnList();

	/* gl1_flashblend's blobs, then the particles (N9), with or without a world (as gl1) */
	R_RenderDlights(&r_view);
	R_DrawParticles(&r_view);

	if (!(r_newrefdef.rdflags & RDF_NOWORLDMODEL))
	{
		R_DrawAlphaSurfaces(&r_view);
	}

	R_PolyBlend();
	R_DrawGlow(&r_view);
}

static void
R_RenderView(refdef_t *fd)
{
	R_RenderViewSetup(fd);
	R_RenderViewDraw();
}

/*
 * The passes of a GBUFFER view that draw an entity (RT2, TASK54;
 * rm_gb_entity_split): the raster the opaque alias and brush models but
 * the view weapon, a beam and a shell, the forward pass over the resolved
 * image every other one and the shadows of the raster's alias models.
 */
static int
R_EntitySplit(const entity_t *e)
{
	const model_t *m = e->model;
	int kind = RM_GB_KIND_NONE;

	if (m)
	{
		kind = (m->type == mod_alias) ? RM_GB_KIND_ALIAS : (m->type == mod_brush) ? RM_GB_KIND_BRUSH : RM_GB_KIND_OTHER;
	}

	/* r_burst: the fire that stands in for an explosion's model is the forward pass's */
	if (R_BurstTakes(e))
	{
		return RM_GB_ENT_FORWARD;
	}

	/* TASK191 slice 2: under RT-primary's traced models, the models that keep gl1's light go forward */
	if (RM_TracedModels())
	{
		return rm_rtm_entity_split(e->flags, kind, gl_shadows->value, r_newrefdef.rdflags, 1);
	}

	return rm_gb_entity_split(e->flags, kind, gl_shadows->value);
}

/*
 * R_DrawEntitiesOnList split at the resolve: raster 1 draws the raster's
 * entities (an alias model without its shadow), raster 0 the forward
 * pass's: the other opaque ones and the shadows of the raster's alias
 * models, then the translucent ones as R_DrawEntitiesOnList, each in
 * list order. The stock order holds within each pass only: every
 * rastered model is drawn before any draw of the forward pass, so a beam
 * or a stencil shadow comes after all of them.
 */
static void
R_DrawEntitiesSplit(int raster)
{
	const int n = r_drawentities->value ? rm_entity_count(r_newrefdef.num_entities) : 0;
	int i, depth_write;

	for (i = 0; i < n; i++)
	{
		const entity_t *e = &r_newrefdef.entities[i];
		int split;

		if (e->flags & RF_TRANSLUCENT)
		{
			continue;
		}

		depth_write = 1;
		split = R_EntitySplit(e);

		if (raster ? (split & RM_GB_ENT_RASTER) : (split & RM_GB_ENT_FORWARD))
		{
			rmb_gbuf_set_forward(raster ? MTL_IQ_FWD_NONE : rm_gb_fwd_entity(e->flags));   /* TASK110 slice 3a */
			R_AliasPassMode(raster ? RM_ALIAS_MODEL : RM_ALIAS_ALL);
			R_DrawEntity(e, &depth_write);
		}
		else if (!raster && ((split & RM_GB_ENT_SHADOW) || R_AliasGlows(e)))
		{
			/* the shadow of a rastered alias model, and over the resolved image its glow (TASK424) */
			rmb_gbuf_set_forward(MTL_IQ_FWD_NONE);
			R_AliasPassMode(RM_ALIAS_SHADOW);
			R_DrawEntity(e, &depth_write);
		}
	}

	R_AliasPassMode(RM_ALIAS_ALL);

	if (raster)
	{
		return;
	}

	R_GlowKeep();
	depth_write = 0;

	for (i = 0; i < n; i++)
	{
		if (r_newrefdef.entities[i].flags & RF_TRANSLUCENT)
		{
			rmb_gbuf_set_forward(rm_gb_fwd_entity(r_newrefdef.entities[i].flags));   /* TASK110 slice 3a */
			R_DrawEntity(&r_newrefdef.entities[i], &depth_write);
		}
	}
}

/*
 * r_refract (TASK439, docs/runbook/TASK439.md), 0 by default: before the
 * translucent surfaces of a GBUFFER view's forward pass. In the looks
 * Enhanced and Ray traced, and in a view that has such a surface, the back
 * end copies the picture and its depth, and rm_surf.c's faces then bend
 * what is behind them (R_RefractFaces). Off, and in Stock and Retro,
 * nothing is copied and every draw is the stock one.
 */
void
R_RefractView(const rm_view_t *view)
{
	rm_refract_view_t v;

	/* the picture is copied only for a view that has a see-through face */
	if (!r_refract || !mtl_rfr_on(R_BloomLook(), RM_Effect(r_refract)) || !R_RefractFaces(1))
	{
		(void)R_RefractFaces(0);
		return;
	}

	memset(&v, 0, sizeof(v));

	if (!mtl_mat_invert(view->mvp, v.inv))
	{
		(void)R_RefractFaces(0);
		return;
	}

	memcpy(v.mvp, view->mvp, sizeof(v.mvp));
	v.eye[0] = r_origin[0];
	v.eye[1] = r_origin[1];
	v.eye[2] = r_origin[2];
	v.eye[3] = r_newrefdef.time;
	v.rect[0] = (float)view->vp.x;
	v.rect[1] = (float)view->vp.y;
	v.rect[2] = (float)view->vp.w;
	v.rect[3] = (float)view->vp.h;
	v.set[1] = (r_newrefdef.rdflags & RDF_UNDERWATER) ? 1.0f : 0.0f;
	v.set[2] = (RM_PresentationMode() == RM_PRES_RTPRIMARY) ? 1.0f : 0.0f;
	(void)R_RefractFaces(rmb_gbuf_set_refract(&v));
}

/*
 * A world view on the MOTION or GBUFFER path (RT2, TASK54; design
 * section 3): the G-buffer raster of the world and the raster's
 * entities, the lighting resolve, then the forward pass of the other
 * entities, the flash blobs, the particles, the translucent surfaces and
 * the screen blend over the resolved image; MOTION draws the stock view
 * into a pass with the motion attachment. Where the view cannot be
 * opened it is the stock one.
 */
static void
R_RenderViewGB(refdef_t *fd, int stencil)
{
	R_RenderViewSetup(fd);

	if (!RM_GB_Begin(&r_view, stencil, r_clear->value ? rm_clear_color : NULL))
	{
		r_dlight_term = true;   /* the stock view: gl1's dynamic lights in the lightmaps (RT3) */
		rmb_pass_3d(stencil);
		R_RenderViewDraw();
		return;
	}

	if (RM_GB_Path() == RM_GB_PATH_MOTION)
	{
		R_RenderViewDraw();
		RM_GB_End();
		return;
	}

	/*
	 * Each ray-traced effect's view, in the table's order (rm_rtfx.c,
	 * TASK179): RT3's shadow rays and lights, traced at the resolve (with
	 * them the dynamic lights leave the lightmaps), RT5's AO rays and RT4's
	 * sun rays, traced there after them, RT6's reflections, after it;
	 * RT7's one step for every effect's history, at the first that asks
	 */
	RM_RTT_BeginView();
	rm_rtfx_view(&r_view);
	R_MarkLeaves();
	R_DrawWorld(&r_view);
	R_DrawEntitiesSplit(1);
	RM_Marks_Draw(&r_view, fd);   /* TASK427: the shot marks, into the albedo before it is lit */
	R_SoftView(&r_view);   /* TASK428 */
	R_BurstView(&r_view);  /* r_burst */
	RM_GB_Resolve();
	rm_rtfx_drawn();        /* the effects' passes are encoded: what drew is known (FIX362) */
	r_dlight_term = true;   /* nothing after the resolve is resolved: a lightmap built from here keeps gl1's term */

	/* an effect's development view (r_rt_shadows_show, r_rt_ao_show, ...) draws its pass alone, the forward pass left out */
	if (!rm_rtfx_show_only())
	{
		R_DrawEntitiesSplit(0);
		R_BurstFlush(&r_view, 0);   /* r_burst: the bursts behind a see-through face, from far to near (TASK457) */
		/* TASK110 slice 3a: the region view's marks; the translucent surfaces set theirs, the screen blend none */
		rmb_gbuf_set_forward(MTL_IQ_FWD_OTHER);
		R_RenderDlights(&r_view);
		R_DrawParticles(&r_view);
		R_RefractView(&r_view);   /* TASK439 */
		R_DrawAlphaSurfaces(&r_view);
		R_BurstFlush(&r_view, 1);   /* r_burst: and those on the eye's side of them */
		rmb_gbuf_set_forward(MTL_IQ_FWD_NONE);
		R_BlendView();
		R_DrawGlow(&r_view);
	}

	RM_GB_End();
}

/* the exponent of Retro's pass: r_retro_gamma's curve (a value out of range is none) and vid_gamma as the renderer's start read it */
static float
R_RetroExpo(void)
{
	const float curve = r_retro_gamma->value;

	return mtl_retro_expo(((curve >= 0.0f) && (curve < (float)MTL_RETRO_CURVES)) ? (int)curve : 0, rm_2d_gamma);
}

/*
 * TASK184 (PM2): under Retro, the post-process over the rectangle of the
 * view fd just drawn, after the world, the models and the blend and
 * before the 2D layer, whose first draw opens a pass of its own
 * (rmb_draw_2d). Stock never calls it.
 */
static void
R_RetroFinish(const refdef_t *fd)
{
	rm_viewport_t vp;
	int tw = 0, th = 0;

	/* TASK185: a view drawn at 480 lines ran the pass at its own size, before its blit; the frame's copy would quantize it twice */
	if (rmb_gbuf_retro_done())
	{
		return;
	}

	rmb_target_size(&tw, &th);
	rm_view_rect(fd->x, fd->y, fd->width, fd->height, vid.width, vid.height, &rm_place, fd->rdflags, th, &vp);
	rmb_retro_pass((int)vp.x, (int)vp.y, (int)vp.w, (int)vp.h, mtl_retro_board(r_retro_filter->value), R_RetroExpo());
}

/*
 * r_water_ripple (TASK382): the picture ripples under water, as in the
 * OpenGL 3.2 renderer, over the rectangle of the view fd just drawn and
 * before the passes on the finished view and the 2D layer.
 */
static void
R_WaterRipple(const refdef_t *fd)
{
	rm_viewport_t vp;
	int tw = 0, th = 0;

	rmb_target_size(&tw, &th);
	rm_view_rect(fd->x, fd->y, fd->width, fd->height, vid.width, vid.height, &rm_place, fd->rdflags, th, &vp);
	rmb_ripple_pass((int)vp.x, (int)vp.y, (int)vp.w, (int)vp.h, fd->time);
}

/*
 * r_bloom (TASK425; common/mtl_bloom_math.h, docs/runbook/TASK425.md),
 * off by default and set by no look or preset: with it on, in the looks
 * that have it, what gives light in the view fd just drawn (R_DrawGlow)
 * spreads into a halo, over the view's rectangle at the output size. Its
 * seat is after the view and its scaling, after the ripple under water and
 * before the tone map, which so rolls off the sum, and before the 2D layer,
 * which stays as sharp as it is drawn. Never for the menu's player model
 * (RDF_NOWORLDMODEL) or under a development view.
 */
static void
R_Bloom(const refdef_t *fd)
{
	const float strength = R_BloomStrength(fd);
	rm_viewport_t vp;
	int tw = 0, th = 0;

	if (!(strength > 0.0f))
	{
		if (!(fd->rdflags & RDF_NOWORLDMODEL))
		{
			rmb_bloom_drop();
		}

		return;
	}

	rmb_target_size(&tw, &th);
	rm_view_rect(fd->x, fd->y, fd->width, fd->height, vid.width, vid.height, &rm_place, fd->rdflags, th, &vp);
	rmb_bloom_pass((int)vp.x, (int)vp.y, (int)vp.w, (int)vp.h, strength);
}

/* TASK446: how much of its mood the Ray traced look has, 0 to 1: 0 in every other look, whatever r_rt_mood says */
float
R_MoodStrength(void)
{
	return mtl_mood_strength((rm_presentation == RM_PRES_RTPRIMARY) && (RM_Effect(r_rt_mood) > 0.0f),
			RM_Effect(r_rt_mood_strength));
}

/*
 * r_rt_mood (TASK446; common/mtl_mood_math.h, docs/runbook/TASK446.md),
 * off by default: the pass over the view fd just drawn, after the bloom
 * and before the tone map and the 2D layer, which so keeps its colours.
 * Never for the menu's player model or under a development view.
 */
static void
R_Mood(const refdef_t *fd)
{
	const float s = R_MoodStrength();
	rm_viewport_t vp;
	int tw = 0, th = 0;

	if (!(s > 0.0f) || (fd->rdflags & RDF_NOWORLDMODEL) || rm_rtfx_show_asked() || RM_GB_Show())
	{
		return;
	}

	rmb_target_size(&tw, &th);
	rm_view_rect(fd->x, fd->y, fd->width, fd->height, vid.width, vid.height, &rm_place, fd->rdflags, th, &vp);
	rmb_mood_pass((int)vp.x, (int)vp.y, (int)vp.w, (int)vp.h, s);
}

/*
 * TASK196 (HD3): under r_hdr 1, the tone map over the rectangle of the
 * view fd just drawn, at the Retro pass's seat (R_RetroFinish): after the
 * view and its scaling, before the 2D layer, so the HUD and the console
 * stay at SDR white. Retro and the float16 path never run together.
 * Each pixel is mapped once a frame although a frame can hold two views
 * (the player model of the menu, RDF_NOWORLDMODEL, over the world): that
 * view repaints its whole rectangle opaque first (R_ClearNoWorld, over
 * r_view.vp, which is this rectangle), so what the world's map wrote
 * there is gone before the second map runs. The shoulder is not
 * idempotent above white; a view that did not repaint its rectangle
 * would need its own scheme (the host test walks the order; tests/
 * check-ref-metal.sh holds the source order). timerefresh (cl_screen.c)
 * renders up to 128 world views in one frame: a pixel no surface covers
 * (noclip into the void) is mapped once per view there. It is a
 * benchmark, not a frame to look at.
 */
static void
R_HdrToneMap(const refdef_t *fd)
{
	rm_viewport_t vp;
	int tw = 0, th = 0;

	rmb_target_size(&tw, &th);
	rm_view_rect(fd->x, fd->y, fd->width, fd->height, vid.width, vid.height, &rm_place, fd->rdflags, th, &vp);
	rmb_tonemap_pass((int)vp.x, (int)vp.y, (int)vp.w, (int)vp.h);
}

/*
 * TASK375: metal_view_size, the size the world view was drawn at (in) and
 * the one it is shown at (out), for the video menu, which is drawn over it
 * in the same frame. What anything else wrote there is written over.
 */
static void
R_ViewSize(const rm_viewport_t *in, const rm_viewport_t *out)
{
	char text[64];

	snprintf(text, sizeof(text), "%dx%d %dx%d", (int)in->w, (int)in->h, (int)out->w, (int)out->h);

	if (metal_view_size && strcmp(metal_view_size->string, text))
	{
		ri.Cvar_Set("metal_view_size", text);
	}
}

/* TASK443: the rows of the world view's rectangle in the frame, in pixels, whatever size a scaler draws it at */
int
RM_ViewOutRows(void)
{
	return (int)r_view_out.h;
}

_Static_assert(RM_HOLD_SETTLE == RM_FX_JITTER_PHASES, "a still view waits for one round of the scaler's jitter");

/* what a view of the world with the client's marks does, a RM_HOLD_*; the kept picture is in the frame after RM_HOLD_SHOW */
static int
R_HoldBegin(const refdef_t *fd, int marks)
{
	const rm_hold_in_t in = {
		.menu = (marks & RDF_MENU) != 0,
		.renew = (marks & RDF_MENU_NEW) != 0,
		.wait = (marks & RDF_MENU_WAIT) != 0,
		.drawing = rmb_frame_drawing(),
		.have = rmb_keep_held() && !memcmp(&rm_hold_place, &rm_place, sizeof(rm_place)) &&
			(rm_hold_fd.x == fd->x) && (rm_hold_fd.y == fd->y) &&
			(rm_hold_fd.width == fd->width) && (rm_hold_fd.height == fd->height),
		.busy = rmb_keep_busy()
	};
	int reset, what;

	what = rm_hold_step(&rm_hold, &in, &reset);

	if (reset)
	{
		RM_GB_Reset();
		RM_FX_Reset();
	}

	if (what == RM_HOLD_SHOW)
	{
		rmb_keep_show();
		RM_FX_Still(1);
	}
	else if ((what == RM_HOLD_LIVE) && in.drawing)
	{
		rmb_keep_drop();
	}

	return what;
}

/* the scene of a RM_HOLD_DRAW is drawn: its picture is kept */
static void
R_HoldEnd(const refdef_t *fd)
{
	rm_hold_fd = *fd;
	rm_hold_place = rm_place;
	rm_hold_drew(&rm_hold, rmb_keep_take(), RM_FX_Settles());
}

static void
RI_RenderFrame(refdef_t *fd)
{
	refdef_t view = *fd;
	int hold = RM_HOLD_LIVE;
	int path;

	RM_Flush2D();   /* menu rendering when needed */

	if (r_norefresh->value)
	{
		return;
	}

	/* the client's marks are for here alone (FIX533) */
	view.rdflags &= ~RDF_MENU_MARKS;

	if (!(fd->rdflags & RDF_NOWORLDMODEL) && ((hold = R_HoldBegin(fd, fd->rdflags)) == RM_HOLD_SHOW))
	{
		return;
	}

	fd = &view;
	RM_RT_BodyTake(&view);   /* TASK448: the player's own body leaves the list here; the traced scene alone takes it back */

	RM_PresBelow(fd);
	RM_MD5_View(fd);   /* before the scene and the raster ask what each entity is drawn from (TASK270) */

	/* the acceleration structures of the view, before the raster (design section 3, step 1; TASK53) */
	RM_RT_Frame(fd);

	/*
	 * Whether this frame traces each ray-traced effect, in the table's
	 * order (rm_rtfx.c, TASK179): RT3's shadows (gl1's dynamic-light term
	 * leaves the lightmaps when it does), RT5's ambient occlusion, RT4's
	 * sun and sky shadow (never on a map under 2 % sky), RT6's water
	 * reflections
	 */
	rm_rtfx_frame(fd, RM_RT_SceneReady());

	/*
	 * Retro's pass is made at the view's own lines when it has them
	 * (TASK185), with this frame's settings. Set on every frame, off in
	 * every other mode: the renderer stays mapped across vid_restart, so
	 * a Retro session's setting would otherwise outlive it.
	 */
	rmb_gbuf_set_retro(rm_presentation == RM_PRES_RETRO, mtl_retro_board(r_retro_filter->value), R_RetroExpo());

	/*
	 * Colour loaded, so 2D drawn before a view (the player-config menu)
	 * stays. Depth to 1, and stencil to 1 with stencil shadows, else 0:
	 * gl1 clears them in R_Clear, at the start of the frame (the stencil
	 * with r_shadows and gl1_stencilshadow, the context having 8 stencil
	 * bits), and no 2D draw writes depth or stencil before the view, so a
	 * clear here gives the same.
	 */
	path = RM_GB_Choose(fd);
	R_PixelLightsView(path != RM_GB_PATH_GBUFFER);
	rmb_msaa_next(RM_MSAA_View(fd, path));

	if (path != RM_GB_PATH_FORWARD)
	{
		R_RenderViewGB(fd, (gl_shadows->value && gl1_stencilshadow->value) ? 1 : 0);
		R_SetLightLevel();
	}
	else
	{
		rmb_pass_3d((gl_shadows->value && gl1_stencilshadow->value) ? 1 : 0);
		R_RenderView(fd);
		R_SetLightLevel();
	}

	RM_MD5_ViewEnd();

	if (!(fd->rdflags & RDF_NOWORLDMODEL))
	{
		R_ViewSize(&r_view.vp, &r_view_out);
	}

	/* gl1_waterwarp 0 is a player who wants no such effect, whichever of the two it is */
	if (RM_Effect(r_water_ripple) && gl1_waterwarp->value &&
		((fd->rdflags & (RDF_UNDERWATER | RDF_NOWORLDMODEL)) == RDF_UNDERWATER))
	{
		R_WaterRipple(fd);
	}

	R_Bloom(fd);
	R_Mood(fd);

	if (rm_presentation == RM_PRES_RETRO)
	{
		R_RetroFinish(fd);
	}
	else if (rmb_hdr_on())
	{
		R_HdrToneMap(fd);
	}

	if (hold == RM_HOLD_DRAW)
	{
		R_HoldEnd(fd);
	}
}

static qboolean
RI_EndWorldRenderpass(void)
{
	rmb_pass_2d();
	return true;
}

static void
RI_EndFrame(void)
{
	RM_Flush2D();   /* to draw buffered 2D text */

	/* no view of the world in this frame: the kept one is of a game that is over, or of another level (FIX533) */
	if (rm_hold_frame_end(&rm_hold))
	{
		rmb_keep_drop();
	}

	RM_FX_EndFrame();
	rmb_frame_end();

	/* with metal_stats on, each frame ended is a sample of the presented-rate window (TASK161) */
	if (metal_stats && metal_stats->value)
	{
		unsigned long frames, no_drawable;

		/* only the two counts the rate needs are read; a frame skipped did not count, and is not a sample */
		rmb_rate_counts(&frames, &no_drawable);

		if (frames != rm_rate_frames)
		{
			rm_rate_frames = frames;
			mtl_rate_frame(&rm_rate, clock_gettime_nsec_np(CLOCK_UPTIME_RAW), frames - no_drawable,
				rm_rate_start);
		}
	}

	/* while the speed is measured, the frames presented since the renderer started; never otherwise */
	if (rm_optimize_state && rm_optimize_state->value && metal_presented)
	{
		unsigned long frames, no_drawable;
		char text[32];

		rmb_rate_counts(&frames, &no_drawable);
		snprintf(text, sizeof(text), "%lu", frames - no_drawable);
		ri.Cvar_Set("metal_presented", text);
	}

	/* the speed of the GPU is measured (TASK374): its own time for the frames drawn; never otherwise */
	rmb_busy_set(rm_optimize_state && metal_gpu_busy && (rm_optimize_state->value == 3));

	if (rmb_busy_on())
	{
		unsigned long frames;
		double ms;
		char text[64];

		rmb_busy_read(&frames, &ms);
		snprintf(text, sizeof(text), "%lu %.3f", frames, ms);
		ri.Cvar_Set("metal_gpu_busy", text);
	}
}

/* from gl1_image.c */
static struct image_s *
RI_RegisterSkin(const char *name)
{
	return R_FindImage(name, it_skin);
}


Q2_DLL_EXPORTED refexport_t
GetRefAPI(refimport_t imp)
{
	refexport_t re = {0};

	ri = imp;

	re.api_version = API_VERSION;
	re.framework_version = RI_GetSDLVersion();

	re.Init = RI_Starts;
	re.Shutdown = RI_Shutdown;
	re.PrepareForWindow = RI_PrepareForWindow;
	re.InitContext = RI_InitContext;
	re.GetDrawableSize = RI_GetDrawableSize;
	re.ShutdownContext = RI_ShutdownContext;
	re.IsVSyncActive = RI_IsVSyncActive;
	re.BeginRegistration = RI_BeginRegistration;
	re.RegisterModel = RI_RegisterModel;
	re.RegisterSkin = RI_RegisterSkin;
	re.SetSky = RM_SetSky;
	re.EndRegistration = RI_EndRegistration;
	re.RenderFrame = RI_RenderFrame;
	re.DrawFindPic = RDraw_FindPic;
	re.DrawGetPicSize = RDraw_GetPicSize;
	re.DrawPicScaled = RDraw_PicScaled;
	re.DrawPicScaledCol = RDraw_PicScaledCol;
	re.DrawStretchPic = RDraw_StretchPic;
	re.DrawCharScaled = RDraw_CharScaled;
	re.DrawTileClear = RDraw_TileClear;
	re.DrawFill = RDraw_Fill;
	re.DrawFadeScreen = RDraw_FadeScreen;
	re.DrawStretchRaw = RDraw_StretchRaw;
	re.SetPalette = RI_SetPalette;
	re.BeginFrame = RI_BeginFrame;
	re.EndWorldRenderpass = RI_EndWorldRenderpass;
	re.EndFrame = RI_EndFrame;

	/* the new renderer restart API, as gl1 */
	ri.Vid_RequestRestart(RESTART_NO);

	return re;
}
