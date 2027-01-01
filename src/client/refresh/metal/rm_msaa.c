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
 * r_msaa_samples (TASK360): how many samples a pixel of the 3D view has.
 * rm_msaa_samples is the whole rule, and rm_msaa_why its words; the two
 * functions below it say what holds of the start and of a view, and pass
 * its answer on to the back end (rmb_msaa.m). Tested on the host by
 * tests/metal/rm_msaa_test.c.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_gbufscene.h"
#include "header/rm_rtfx.h"
#include "header/rm_rtgate.h"

static cvar_t *r_msaa_samples;
static int msaa_samples;     /* since the renderer started, 0 without any */
static unsigned msaa_told;   /* the reasons that were said since then */

int
rm_msaa_samples(float asked, unsigned have, unsigned view, unsigned *why)
{
	int want, n;

	*why = 0;

	/* 1 is no multisampling; neither is a value that is no number */
	if (!(asked >= 2.0f))
	{
		return 0;
	}

	view &= RM_MSAA_VIEW;

	if (view)
	{
		*why = view & (0u - view);   /* the lowest bit: one reason is told */
		return 0;
	}

	want = (asked < 31.0f) ? (int)asked : 31;

	for (n = want; n >= 2; n--)
	{
		if (have & (1u << n))
		{
			*why = ((float)n == asked) ? 0 : RM_MSAA_LOWER;
			return n;
		}
	}

	*why = RM_MSAA_ABSENT;
	return 0;
}

const char *
rm_msaa_why(unsigned why)
{
	switch (why)
	{
		case RM_MSAA_FAILED:
			return "its pipelines or targets could not be made";
		case RM_MSAA_TRACED:
			return "the Ray traced look is on";
		case RM_MSAA_RETRO:
			return "the Retro look is on";
		case RM_MSAA_RT:
			return "a ray-traced layer is on";
		case RM_MSAA_GBUFFER:
			return "the G-buffer is drawn";
		case RM_MSAA_MOTION:
			return "a MetalFX scaler or r_rt_motion is on";
		case RM_MSAA_BLOOM:
			return "r_bloom is on";
		case RM_MSAA_HDR:
			return "r_hdr is on";
		case RM_MSAA_LOWER:
			return "the GPU lacks that count";
		case RM_MSAA_ABSENT:
			return "the GPU has no such count";
		default:
			return NULL;
	}
}

void
RM_MSAA_Init(void)
{
	unsigned why;

	r_msaa_samples = ri.Cvar_Get("r_msaa_samples", "0", CVAR_ARCHIVE);
	msaa_told = 0;
	msaa_samples = rm_msaa_samples(r_msaa_samples->value, rmb_msaa_counts(), 0, &why);

	if (why)
	{
		R_Printf(PRINT_ALL, "ref_metal: r_msaa_samples %g: %s, the 3D view has %d\n", r_msaa_samples->value,
				rm_msaa_why(why), msaa_samples);
	}

	if (msaa_samples)
	{
		rmb_msaa_open(msaa_samples);   /* a failure is rmb_msaa_failed's, for the first view */
	}
}

int
RM_MSAA_View(const refdef_t *fd, int path)
{
	unsigned view = 0, why;
	int samples;

	if (!msaa_samples)
	{
		return 0;
	}

	view |= (fd->rdflags & RDF_NOWORLDMODEL) ? RM_MSAA_MENU : 0;
	view |= rmb_msaa_failed() ? RM_MSAA_FAILED : 0;
	view |= (RM_PresentationMode() == RM_PRES_RTPRIMARY) ? RM_MSAA_TRACED : 0;
	view |= (RM_PresentationMode() == RM_PRES_RETRO) ? RM_MSAA_RETRO : 0;
	view |= rm_rtfx_wanted() ? RM_MSAA_RT : 0;
	view |= (path == RM_GB_PATH_GBUFFER) ? RM_MSAA_GBUFFER : 0;
	view |= (path == RM_GB_PATH_MOTION) ? RM_MSAA_MOTION : 0;
	view |= (R_BloomStrength(fd) > 0.0f) ? RM_MSAA_BLOOM : 0;
	view |= rmb_hdr_on() ? RM_MSAA_HDR : 0;
	samples = rm_msaa_samples((float)msaa_samples, 1u << msaa_samples, view, &why);

	if (rm_msaa_why(why) && !(msaa_told & why))
	{
		msaa_told |= why;
		R_Printf(PRINT_ALL, "ref_metal: r_msaa_samples is off for this view: %s\n", rm_msaa_why(why));
	}

	/* no memory for what the views of the world do not take */
	if (!samples && !(view & RM_MSAA_MENU))
	{
		rmb_msaa_drop();
	}

	return samples;
}
