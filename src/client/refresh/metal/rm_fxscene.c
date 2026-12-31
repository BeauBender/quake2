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
 * The engine side of ref_metal's MetalFX scalers (TASK111; header/
 * rm_fxscene.h). The cvars are read when they change: a mode the device
 * lacks is written back as the best one below it, with a line. Only the
 * world view drives the scaler's history and its reset: a view without
 * the world (the player-setup model) takes the forward path and touches
 * nothing here, and a change of fov is not a reset (the motion vectors
 * carry it).
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "header/local.h"
#include "header/rm_fxscene.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtaoscene.h"
#include "header/rm_rtfx.h"
#include "header/rm_rtsunscene.h"
#include "header/rm_rtscene.h"

/* a metal_stats line every this many scaled views, and on each that resets */
#define RM_FX_STATS_EVERY 60

static cvar_t *r_metalfx;
static cvar_t *r_metalfx_scale;
static cvar_t *r_metalfx_interp;
static cvar_t *r_metalfx_modes;
static cvar_t *r_gpu;           /* TASK374: the GPU's family and name, for the menu's presets */
static char fx_gpu[160];
static cvar_t *r_rt_stats_ref;  /* TASK109: the reset line of both histories */
static cvar_t *r_rt_denoiser;   /* TASK113: the denoiser of the ray-traced effects */
static int dn_said = -1;        /* the denoiser last said, as 1 + dn (the fallback line), -1 for none */
static unsigned long dn_views;  /* the views that counted for the denoiser line */
static int dn_last = -1;        /* the denoiser of the last line, a line whenever it changes */

static unsigned fx_has;         /* RM_FX_HAS bits of the device */
static unsigned fx_families;
static int fx_mode;             /* the mode the world views run */
static int fx_rt = -1;          /* TASK113: whether an effect was wanted when fx_mode was read, -1 before the first */
static int fx_owed;             /* FIX370: the mode whose "runs without a ray-traced effect" line is not said yet, or off */
static int fx_ran;              /* the mode the last view ran: fx_mode, the temporal one when no effect traced */
static float fx_read;           /* TASK195: r_metalfx as last read (RM_Effect), to see a flip of rt_ab */
static int fx_interp;
static rm_fx_state_t fx_state;  /* the history's last view, the jitter's index, this frame's view */

/* the view being drawn */
static int fx_view;
static unsigned fx_resets;
static rm_fx_size_t fx_size;
static unsigned long fx_views;
static int fx_still;            /* FIX533: this frame shows the view kept for an open menu (RM_FX_Still) */

static void RM_FX_Read(void);

static void
RM_FX_Say(int ok, const char *line)
{
	if (ok)
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}
}

void
RM_FX_Init(const rmb_caps_t *caps)
{
	char v[16], line[256];

	r_metalfx = ri.Cvar_Get("r_metalfx", "0", CVAR_ARCHIVE);
	r_metalfx_scale = ri.Cvar_Get("r_metalfx_scale", "0", CVAR_ARCHIVE);
	r_metalfx_interp = ri.Cvar_Get("r_metalfx_interp", "0", CVAR_ARCHIVE);
	r_metalfx_modes = ri.Cvar_Get("r_metalfx_modes", "1", 0);
	r_gpu = ri.Cvar_Get("r_gpu", "", 0);
	r_rt_stats_ref = ri.Cvar_Get("r_rt_stats", "0", 0);
	r_rt_denoiser = ri.Cvar_Get("r_rt_denoiser", "1", CVAR_ARCHIVE);

	fx_has = rmb_fx_support();
	fx_families = caps->families;
	snprintf(v, sizeof(v), "%u", (fx_has & RM_FX_HAS_ALL) | RM_FX_HAS(RM_FX_OFF));
	ri.Cvar_Set("r_metalfx_modes", v);
	r_metalfx_modes->modified = false;
	rm_fx_gpu_format(fx_families, caps->device, fx_gpu, sizeof(fx_gpu));
	ri.Cvar_Set("r_gpu", fx_gpu);
	r_gpu->modified = false;
	RM_FX_Say(rm_fx_support_format(fx_has, line, sizeof(line)), line);

	dn_said = dn_last = -1;
	dn_views = 0;
	fx_mode = RM_FX_OFF;
	fx_rt = -1;
	fx_owed = RM_FX_OFF;
	fx_ran = RM_FX_OFF;
	fx_interp = 0;
	fx_view = 0;
	fx_views = 0;
	RM_FX_Reset();

	/*
	 * read now, so a fallback's line comes with the renderer's own, before a
	 * map clears the notify lines. FIX370: but the line that depends on the
	 * map (RM_FX_EffectWaits) comes with the map's first view.
	 */
	r_metalfx->modified = true;
	r_metalfx_interp->modified = true;
	RM_FX_Read();
}

/*
 * TASK113: the denoiser that runs, r_rt_denoiser read through RM_Effect
 * (the A/B harness's B side included) as the menu reads it, MetalFX as
 * bilateral without the denoised scaler, with one line when it is. RM_Effect
 * overlays r_rt_temporal and r_metalfx with it; no cvar is written.
 */
int
RM_FX_Denoiser(void)
{
	const float v = r_rt_denoiser ? RM_Effect(r_rt_denoiser) : 1.0f;
	const int asked = rm_dn_of(v), dn = rm_dn_run(v, fx_has);
	char line[256];

	if (asked != dn)
	{
		if (dn_said != 1 + asked)
		{
			dn_said = 1 + asked;
			RM_FX_Say(rm_dn_fallback_format(line, sizeof(line)), line);
		}
	}
	else
	{
		dn_said = -1;
	}

	return dn;
}

void
RM_FX_Reset(void)
{
	rm_fx_state_reset(&fx_state);
	/* RT7's history resets on the same events as the scaler's (design section 2, the "Reset" row) */
	RM_RTT_Reset();
}

/* the back end's note, when it has one (a scaler that cannot be made, targets that do not fit) */
static void
RM_FX_Notes(void)
{
	char line[256];
	rm_fx_size_t s;
	int mode;
	const int note = rmb_fx_note(&mode, &s);

	RM_FX_Say(rm_fx_note_format(note, mode, &s, line, sizeof(line)), line);
}

/* TASK113: a ray-traced effect is wanted and no development view is on (RM_Effect's overlay of r_rt_denoiser 2 counts the same) */
static int
RM_FX_EffectOn(void)
{
	return rm_rtfx_wanted() && !rm_rtfx_show_asked();
}

/* FIX370: no map is loaded, and only the map can say whether the ray-traced sun runs: whether an effect is on is not known */
static int
RM_FX_EffectWaits(void)
{
	return RM_RTSun_Waits() && !rm_rtfx_show_asked();
}

/* r_metalfx and r_metalfx_interp as the device allows, written back with a line when they are not */
static void
RM_FX_Read(void)
{
	char line[256], v[16];
	int due;

	if (!r_metalfx || !r_metalfx_interp)
	{
		return;
	}

	/* r_metalfx_modes and r_gpu are the renderer's: a value written to one is put back */
	if (r_metalfx_modes->modified)
	{
		snprintf(v, sizeof(v), "%u", (fx_has & RM_FX_HAS_ALL) | RM_FX_HAS(RM_FX_OFF));
		ri.Cvar_Set("r_metalfx_modes", v);
		r_metalfx_modes->modified = false;
	}

	if (r_gpu->modified)
	{
		ri.Cvar_Set("r_gpu", fx_gpu);
		r_gpu->modified = false;
	}

	/* TASK195: the tuning harness's B side may change the value read without a write; TASK113: an effect turned on or off */
	if (r_metalfx->modified || !rm_fx_same(RM_Effect(r_metalfx), fx_read) || (RM_FX_EffectOn() != fx_rt))
	{
		const float asked_v = RM_Effect(r_metalfx);
		const int asked = rm_fx_mode_of(asked_v), got = rm_fx_supported(asked, fx_has);
		const int overlaid = RM_EffectOverlaid(r_metalfx);

		r_metalfx->modified = false;

		/* the user's own value is set back (a NaN to 0); an overlaid one is only read as got */
		if (rm_fx_writeback(asked_v, got, overlaid, &fx_read))
		{
			ri.Cvar_SetValue("r_metalfx", (float)got);
			r_metalfx->modified = false;
		}

		if ((float)got != asked_v)
		{
			RM_FX_Say((got != asked) && rm_fx_fallback_format("r_metalfx", asked, got,
					"is not supported on this device, it reads", line, sizeof(line)), line);
		}

		/* TASK113: the denoised scaler runs while an effect is wanted, else as the temporal one; none for off */
		fx_rt = RM_FX_EffectOn();
		fx_mode = rm_fx_view_mode(asked_v, fx_has, fx_rt);

		if (fx_mode == RM_FX_OFF)
		{
			rmb_fx_prepare(RM_FX_OFF, NULL, 0, 0, 0);   /* turned off: the scaler is freed */
		}

		fx_owed = rm_fx_line_owed(got, fx_mode);
	}

	due = rm_fx_line_due(&fx_owed, RM_FX_EffectWaits());
	RM_FX_Say((due != RM_FX_OFF) && rm_fx_fallback_format("r_metalfx", due, fx_mode,
			"runs without a ray-traced effect as", line, sizeof(line)), line);

	if (r_metalfx_interp->modified)
	{
		const float asked_v = r_metalfx_interp->value;
		const int asked = isfinite(asked_v) && (asked_v != 0.0f);

		r_metalfx_interp->modified = false;

		/* frame generation (TASK416) where the device has the interpolator: elsewhere it reads 0 */
		fx_interp = rm_fx_interp(asked_v, fx_has);

		if ((float)fx_interp != asked_v)
		{
			RM_FX_Say(asked && rm_fx_fallback_format("r_metalfx_interp", asked, fx_interp,
					"is not supported on this device, it reads", line, sizeof(line)), line);
			ri.Cvar_SetValue("r_metalfx_interp", (float)fx_interp);
			r_metalfx_interp->modified = false;
		}
	}
}

/*
 * TASK416: r_metalfx_interp is on and display sync is. With display sync
 * off a frame does not present its own drawable (rmb_device.m, FIX51) and
 * only every second one is shown (FIX570), so nothing is generated; one
 * line says so each time that begins.
 */
int
RM_FX_Generates(void)
{
	static int said;
	const int sync = rmb_vsync();

	RM_FX_Read();

	if (!fx_interp || sync)
	{
		said = 0;
		return fx_interp;
	}

	RM_FX_Say(!said, "ref_metal: r_metalfx_interp 1 generates no picture while display sync is off (r_vsync 0)");
	said = 1;
	return 0;
}

int
RM_FX_WantsMotion(void)
{
	RM_FX_Read();
	return rm_fx_wants_motion(fx_mode, fx_interp);
}

/* the sizes of the scaler of mode run for a world view at out (frame pixels), r_metalfx_scale's; 0 for none */
static int
RM_FX_Sizes(const rm_viewport_t *out, int run, rm_fx_size_t *s)
{
	const float scale = rm_fx_scale(RM_Effect(r_metalfx_scale), rm_fx_default_rows(fx_families), (int)out->h,
			rmb_fx_max_ratio(run));

	return rm_fx_sizes(out, scale, s);
}

/*
 * FIX234: the scaler a full-screen world view runs, made at the end of a
 * map's registration, behind the loading plaque, and not in the map's
 * first view. Making one costs CPU time that grows with its output: about
 * 100 to 140 ms for the temporal scaler at 5120x2880, which was the first
 * view's frame time, and the first frame of a timedemo. Not when the
 * back end holds one of the kind that view runs: it survives a map
 * change, and the view judges its size, as before. A held one of another
 * kind the view would free (FIX519: the maps differ in what an effect
 * needs), so it is freed here and the view's made: never two at once.
 * The mode and the sizes are RM_FX_Begin's, read without
 * RM_FX_Read, so no cvar of the scaler's is written here (the sun's
 * r_rt_sun_sky may be: RM_Effect(r_metalfx) asks RM_RTSun_SkyOk); the
 * view's own RM_FX_Read still runs. RM_Effect(r_metalfx) also reads
 * RM_FX_Denoiser, whose fallback line (r_rt_denoiser asking for a
 * denoiser the device lacks) can print here; it prints at most once while
 * that value is asked (dn_said), so the first view does not print it
 * again. The first view finds the scaler of
 * its mode and sizes and keeps it: its history resets for the map load
 * (RM_FX_Reset), as it did. A view of another mode or size makes its own
 * there, as before. FIX245: r_metalfx and the rectangle are read as that
 * first view will have them (RM_PresFirstView, rm_main.c), so RT-primary's
 * own scaler is the one made, and nothing is made where the view cannot
 * be told from here (docs/runbook/FIX245.md lists the cases). FIX519:
 * whether that view traces an effect, so runs the denoised scaler and not
 * the temporal one, is what each effect's own test says of a view of the
 * world (rm_rtfx_will) once the map's structures stand; nothing in it
 * depends on what is in sight (docs/runbook/FIX519.md has the table).
 */
void
RM_FX_MapLoaded(void)
{
	static const refdef_t view;   /* a view of the world, all that rm_rtfx_will reads of one */
	rm_viewport_t out;
	rm_fx_size_t s;
	float v;
	int rt, run;

	if (!r_metalfx || (RM_PresentationMode() == RM_PRES_RETRO))
	{
		return;
	}

	/* FIX245: r_metalfx and the rectangle as the map's first view will have them; nothing where it cannot be told */
	if (!RM_PresFirstView(r_metalfx, &out, &v))
	{
		return;
	}

	rt = RM_FX_EffectOn();
	run = rm_fx_run(rm_fx_view_mode(v, fx_has, rt), RM_RT_MapLoaded() && rm_rtfx_will(&view), fx_has);

	/* off is the view's to free; a scaler of this kind held from an earlier map is kept for the view to judge */
	if ((run == RM_FX_OFF) || (run == rmb_fx_held()))
	{
		return;
	}

	if (RM_FX_Sizes(&out, run, &s))
	{
		rmb_fx_prepare(run, &s, 0.0f, 0.0f, 1);
	}

	rmb_fx_unready();   /* made, not prepared: the view prepares it with its own jitter */
}

int
RM_FX_Begin(const rm_viewport_t *out, const float *vieworg, int *rw, int *rh, rm_viewport_t *in, float *jitter)
{
	rm_fx_size_t s;
	unsigned reset;
	float org[3];
	int run;

	fx_view = 0;
	rmb_fx_unready();   /* nothing left prepared from an earlier view, whatever this one does */

	/* Retro (TASK185): the 3D view's size is Retro's 480 lines and the blit enlarges it; no MetalFX */
	if (RM_PresentationMode() == RM_PRES_RETRO)
	{
		return 0;
	}

	RM_FX_Read();
	rmb_fx_set_timing(metal_stats && metal_stats->value);

	if (fx_mode == RM_FX_OFF)
	{
		rmb_fx_prepare(RM_FX_OFF, NULL, 0, 0, 0);   /* frees a scaler left from a mode turned off */
		return 0;
	}

	/* TASK113: the denoised scaler needs the G-buffer's normals and albedo, which only a view with an effect traced has */
	run = rm_fx_run(fx_mode, rm_rtfx_active(), fx_has);
	fx_ran = run;

	if (!RM_FX_Sizes(out, run, &s))
	{
		return 0;
	}

	VectorCopy(vieworg, org);
	/* TASK109: an effect turned on under the scaler resets it (RM_FX_RESET_EFFECT) */
	reset = rm_fx_step(&fx_state, run, &s, org, rm_rtfx_active(), RM_FX_CUT_DIST, &jitter[0], &jitter[1]);

	if (!rmb_fx_prepare(run, &s, jitter[0], jitter[1], reset != 0))
	{
		RM_FX_Notes();
		jitter[0] = jitter[1] = 0.0f;
		return 0;
	}

	*rw = s.iw;
	*rh = s.ih;
	rm_fx_input_viewport(out, &s, in);
	fx_view = 1;
	fx_resets = reset;
	fx_size = s;
	return 1;
}

void
RM_FX_End(void)
{
	char line[256];
	/* TASK109: taken on every view, so RT7's reasons never reach a later one */
	const unsigned rtt = RM_RTT_TakeReasons();

	RM_FX_Notes();   /* the seam may have refused the view's targets */

	/* r_rt_stats 1: a scaled world view that resets either history names both sets of reasons */
	if (rm_fx_reset_says(fx_view, r_rt_stats_ref ? r_rt_stats_ref->value : 0.0f, fx_view ? fx_resets : 0, rtt))
	{
		RM_FX_Say(rm_fx_reset_line_format(fx_resets, rtt, line, sizeof(line)), line);
	}

	/* TASK113, metal_stats: the denoiser that ran, while an effect is wanted, on the scaler's cadence */
	if (metal_stats && metal_stats->value && rm_rtfx_wanted())
	{
		const int dn = RM_FX_Denoiser();

		if ((dn != dn_last) || (metal_stats->value >= 2) || ((dn_views % RM_FX_STATS_EVERY) == 0))
		{
			RM_FX_Say(rm_dn_stats_format(dn, fx_view ? fx_ran : RM_FX_OFF, line, sizeof(line)), line);
		}

		dn_last = dn;
		dn_views++;
	}

	if (!fx_view)
	{
		return;
	}

	fx_view = 0;

	/* metal_stats 1: on a view that resets and on every RM_FX_STATS_EVERY-th; 2 and above: on every one */
	if (metal_stats && metal_stats->value &&
		(fx_resets || (metal_stats->value >= 2) || ((fx_views % RM_FX_STATS_EVERY) == 0)))
	{
		RM_FX_Say(rm_fx_stats_format(fx_ran, &fx_size, fx_resets, rmb_fx_gpu_ms(), line, sizeof(line)), line);
	}

	fx_views++;
}

void
RM_FX_Still(int on)
{
	fx_still = on;
}

int
RM_FX_Settles(void)
{
	return (RM_PresentationMode() != RM_PRES_RETRO) &&
		(RM_FX_WantsMotion() || (RM_RTT_On() && rm_rtfx_active()));
}

void
RM_FX_EndFrame(void)
{
	/* FIX533: nor is one that shows the kept view: the picture behind the menu goes on settling where it was */
	if (fx_still)
	{
		fx_still = 0;
		return;
	}

	/*
	 * FIX521: a skipped frame is not one that drew no world view: the scaler's last view and the G-buffer's previous
	 * one (rm_gbufscene.c) both stay the last that was drawn, so the next view's motion fits the scaler's history
	 */
	if (rmb_frame_drawing())
	{
		rm_fx_frame_end(&fx_state);
	}

	RM_RTT_EndFrame();
}
