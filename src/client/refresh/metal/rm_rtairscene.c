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
 *
 * =======================================================================
 *
 * The scene's side of the light seen in the air (r_rt_air, TASK426): its
 * settings, when it runs (the looks Enhanced and Ray traced, a device with
 * ray tracing, a view with the world), and the view it is traced with.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_rt.h"
#include "header/rm_rtgate.h"
#include "header/rm_gbufscene.h"
#include "header/rm_gbuf.h"
#include "header/rm_rtfx.h"
#include "header/rm_rtdirscene.h"
#include "header/rm_rtair.h"
#include "header/rm_dust.h"
#include "common/mtl_bloom_math.h"
#include "common/mtl_mood_math.h"

static cvar_t *r_rt_air;
static cvar_t *r_rt_air_density;
static cvar_t *r_rt_air_strength;
static cvar_t *r_rt_air_reach;
static int air_device;      /* rmb_caps_t.raytracing */
static int air_opened;      /* rmb_rtair_open succeeded */
static int air_refused;     /* it failed in this context: not tried again */
static int air_active;      /* this frame's view has it */

void
RM_RTAir_Init(const rmb_caps_t *caps)
{
	r_rt_air = ri.Cvar_Get("r_rt_air", "0", 0);
	/* how thick and how bright: the strengths are the owner's to name, and stand here alone (and in the cvar list) */
	r_rt_air_density = ri.Cvar_Get("r_rt_air_density", "1.5", 0);
	r_rt_air_strength = ri.Cvar_Get("r_rt_air_strength", "2", 0);
	r_rt_air_reach = ri.Cvar_Get("r_rt_air_reach", "1024", 0);
	air_device = caps->raytracing != 0;
	air_opened = air_refused = air_active = 0;
	RM_Dust_Init();
}

void
RM_RTAir_Shutdown(void)
{
	if (air_opened)
	{
		rmb_rtair_close();
	}

	air_opened = air_active = 0;
}

/*
 * The looks of the bloom (mtl_bloom_look): Ray traced, and Enhanced however
 * it is written. The presets and the menu write it as r_presentation 0 with
 * the ray-traced layers' switches on, so the stock look has the air when
 * another effect is wanted. The walk leaves the air out: it stands in that
 * table, so rm_rtfx_wanted, and R_BloomLook with it, would ask this
 * function again and never end.
 */
int
RM_RTAir_Wanted(void)
{
	const int mode = RM_PresentationMode();

	return r_rt_air && mtl_bloom_look(mode == RM_PRES_ENHANCED, mode == RM_PRES_RTPRIMARY, mode == RM_PRES_RETRO,
			rm_rtfx_wanted_but(RM_RTFX_AIR)) &&
		rm_rt_wanted(RM_Effect(r_rt_air), air_device) && !air_refused;
}

int
RM_RTAir_Will(const refdef_t *fd)
{
	return RM_RTAir_Wanted() && (r_fullbright->value == 0) && fd && !(fd->rdflags & RDF_NOWORLDMODEL) &&
		r_worldmodel && r_worldmodel->world;
}

void
RM_RTAir_Frame(const refdef_t *fd, int scene_ready)
{
	air_active = 0;
	rmb_rtair_set_view(NULL, NULL, NULL, NULL);

	if (RM_RTAir_Will(fd) && scene_ready)
	{
		if (!air_opened)
		{
			char err[256];

			air_opened = rmb_rtair_open(err, sizeof(err));

			if (!air_opened)
			{
				air_refused = 1;
				R_Printf(PRINT_ALL, "ref_metal: rt air: %s; no light in the air\n", err);
			}
		}

		/* the lights are the direct light's: its own frame's, or lent where it does not trace */
		air_active = air_opened && (RM_RTDir_Active() || RM_RTDir_Lend());
	}

	if (air_opened && !RM_RTAir_Wanted())
	{
		rmb_rtair_close();
		air_opened = 0;
	}
}

int
RM_RTAir_Active(void)
{
	return air_active;
}

int
RM_RTAir_ShowOnly(void)
{
	return 0;
}

int
RM_RTAir_ShowAsked(void)
{
	return 0;
}

void
RM_RTAir_View(const rm_view_t *view)
{
	const float vp[4] = { (float)view->vp.x, (float)view->vp.y, (float)view->vp.w, (float)view->vp.h };
	mtl_rta_view_t a;

	if (!air_active)
	{
		return;
	}

	memset(&a, 0, sizeof(a));
	a.sigma = mtl_rta_sigma(r_rt_air_density->value);
	a.strength = mtl_rta_clamp(r_rt_air_strength->value, 0.0f, MTL_RTA_STRENGTH_MAX);
	a.reach = mtl_rta_clamp(r_rt_air_reach->value, MTL_RTA_REACH_MIN, MTL_RTA_REACH_MAX);
	a.cool = mtl_mood_cool(MTL_MOOD_AIR, R_MoodStrength());   /* TASK446 */

	/* TASK443: the dust in that air, and how uneven it makes it */
	RM_Dust_View(view, &a);

	if ((a.sigma > 0.0f) && (a.strength > 0.0f))
	{
		rmb_rtair_set_view(&a, view->mvp, vp, r_newrefdef.vieworg);
	}
}
