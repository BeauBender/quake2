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
 * The scene's side of the dust in the air (r_rt_dust, TASK443): its
 * settings, and the specks of a view. Where they are is arithmetic
 * (common/mtl_dust_math.h); here the map says where none can be: in a
 * wall's solid and in water. Nothing of it is in the game module, on the
 * network or in a savegame: the time is the view's own.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_dust.h"

static cvar_t *r_rt_dust;
static cvar_t *r_rt_dust_strength;

void
RM_Dust_Init(void)
{
	r_rt_dust = ri.Cvar_Get("r_rt_dust", "0", 0);
	/* the strength is the owner's to name, and stands here alone (and in the cvar list) */
	r_rt_dust_strength = ri.Cvar_Get("r_rt_dust_strength", "1", 0);
}

/* mtl_dust_solid_t: no speck in a wall's solid, outside the map, or in water, slime or lava */
static int
dust_solid(const float *p, void *ctx)
{
	const vec3_t at = { p[0], p[1], p[2] };
	const mleaf_t *leaf = Mod_PointInLeaf(at, r_worldmodel->nodes);

	(void)ctx;
	return !leaf || (leaf->cluster == -1) || (leaf->contents & (CONTENTS_SOLID | MASK_WATER));
}

void
RM_Dust_View(const rm_view_t *view, mtl_rta_view_t *a)
{
	static mtl_dust_mote_t motes[MTL_DUST_MAX];
	mtl_dust_view_t d;
	float strength;
	unsigned n = 0;

	if (!r_rt_dust || (r_rt_dust->value == 0) || !r_worldmodel || !r_worldmodel->nodes)
	{
		rmb_dust_set_view(NULL, NULL, 0);
		return;
	}

	a->haze = MTL_DUST_HAZE;
	a->time = r_newrefdef.time;
	strength = mtl_dust_strength(r_rt_dust_strength->value);

	/* an eye under water sees none: what floats there is not dust, and the water's own look has it */
	if ((strength > 0.0f) && !(r_newrefdef.rdflags & RDF_UNDERWATER))
	{
		const float tx = tanf(r_newrefdef.fov_x * (float)M_PI / 360.0f), ty = tanf(r_newrefdef.fov_y * (float)M_PI / 360.0f);
		/* the cone about the view that holds its corners, and a little more for a speck's width */
		const float cosang = 1.0f / sqrtf(1.0f + tx * tx + ty * ty) - 0.04f;
		/* the picture: the view's rectangle in the frame, in pixels (the refdef's size is in points) */
		const int rows = RM_ViewOutRows();

		n = mtl_dust_list(r_newrefdef.vieworg, vpn, (cosang == cosang) ? cosang : -1.0f, r_newrefdef.time, dust_solid, NULL, motes, MTL_DUST_MAX);

		memset(&d, 0, sizeof(d));
		memcpy(d.mvp, view->mvp, sizeof(d.mvp));
		/* under a scaler the view is drawn smaller than the picture, and a speck keeps its share of the picture */
		d.height = (float)((rows > view->vp.h) ? rows : view->vp.h);
		d.scale = (float)view->vp.h / d.height;
		d.focal = 0.5f * d.height / ((ty > 0.01f) ? ty : 0.01f);
		d.time = r_newrefdef.time;
		/* times MTL_DUST_SHOW here: as a factor in the shader it is folded into the fades, into code the check of the library's math refuses */
		d.strength = strength * MTL_DUST_SHOW;
		d.count = n;
		d.cool = a->cool;
	}

	rmb_dust_set_view(n ? &d : NULL, motes, n);
}
