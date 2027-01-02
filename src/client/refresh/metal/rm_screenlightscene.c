/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * =======================================================================
 *
 * The light that the game's screens give the room before them (TASK455):
 * the scene's side of header/rm_screenlight.h. The screens of a map are
 * found once, when the direct light takes the map's lights
 * (rm_rtdirscene.c) with r_rt_screens on, and their lights go after the
 * map's own in the same buffer, where the exposure's fit, the light in the
 * air and the returned light do not read them. What a view changes is the
 * table of styles alone.
 *
 * A screen gives light only where it is drawn as one: with r_screens on, in
 * Ray traced, the original game's picture on a wall of the world that is not
 * see-through. A wall that the map itself marks as a light (SURF_LIGHT) is
 * one already and is left out.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_detail.h"
#include "header/rm_screenlight.h"

static cvar_t *r_rt_screens;
#define SCREENLIGHT_MOST 4.0f   /* the strength, at most */

/* the chains of pictures that the map's screens show; a screen that stands still is a chain of one */
#define SCREENLIGHT_CHAINS 64

static struct
{
	const image_t *image;   /* its picture on the face */
	int style, n;
	float glow[RM_SCREENLIGHT_FRAMES][3];
} chains[SCREENLIGHT_CHAINS];
static int nchains;

void
RM_ScreenLight_Init(void)
{
	r_rt_screens = ri.Cvar_Get("r_rt_screens", "0", 0);
	nchains = 0;
}

int
RM_ScreenLight_On(void)
{
	return r_rt_screens && (rm_detail_strength(RM_Effect(r_rt_screens), SCREENLIGHT_MOST) > 0.0f) && RM_Screens_On();
}

/* the chain of a face's picture, made when it is new, with the screen's row in *row; -1 for no screen, a dark one and one chain too many */
static int
RM_ScreenLight_Chain(const mtexinfo_t *tex, const rm_rtdir_light_t *l, long have, int *row)
{
	const mtexinfo_t *t = tex;
	int i, lit = 0;
	const int n = (tex->next && (tex->numframes > 0)) ? tex->numframes : 1;

	if (n > RM_SCREENLIGHT_FRAMES)
	{
		return -1;
	}

	/* the glass is at the same place in every picture of a chain */
	for (i = 0, *row = -1; (i < n) && t && (*row < 0); i++, t = t->next)
	{
		*row = RM_Screens_Glow(t->image, NULL);
	}

	if (*row < 0)
	{
		return -1;
	}

	for (i = 0; i < nchains; i++)
	{
		if (chains[i].image == tex->image)
		{
			return (chains[i].style > 0) ? i : -1;
		}
	}

	if (nchains >= SCREENLIGHT_CHAINS)
	{
		return -1;
	}

	memset(&chains[nchains], 0, sizeof(chains[nchains]));
	chains[nchains].image = tex->image;
	chains[nchains].n = n;

	for (i = 0, t = tex; (i < n) && t; i++, t = t->next)
	{
		lit |= (RM_Screens_Glow(t->image, chains[nchains].glow[i]) >= 0) && (chains[nchains].glow[i][0] +
			chains[nchains].glow[i][1] + chains[nchains].glow[i][2] > 0.0f);
	}

	/* a style that no light of the map has, and no chain before this one */
	for (i = nchains - 1; (i >= 0) && (chains[i].style <= 0); i--)
	{
	}

	chains[nchains].style = lit ? rm_screenlight_style(l, have, (i >= 0) ? chains[i].style : RM_RTL_STYLES) : 0;
	return (chains[nchains++].style > 0) ? nchains - 1 : -1;
}

long
RM_ScreenLight_Gather(const model_t *wm, rm_rtdir_light_t *l, long have, long cap)
{
	long first = 0, num = wm->numsurfaces, i, n = 0;

	nchains = 0;
	cap = (cap - have < RM_SCREENLIGHT_MAX) ? cap - have : RM_SCREENLIGHT_MAX;

	if (wm->numsubmodels > 0)
	{
		first = wm->submodels[0].firstmodelsurface;
		num = wm->submodels[0].nummodelsurfaces;
	}

	for (i = (first > 0) ? first : 0; (i < first + num) && (i < wm->numsurfaces); i++)
	{
		const mtexinfo_t *tex = wm->surfaces[i].texinfo;
		rm_rtdir_face_t f;
		int row, c;

		if (!tex || (tex->flags & (SURF_LIGHT | SURF_SKY | SURF_WARP | SURF_TRANS33 | SURF_TRANS66 | SURF_NODRAW)))
		{
			continue;
		}

		c = RM_ScreenLight_Chain(tex, l, have, &row);

		if ((c >= 0) && RM_RTDir_Face((void *)wm, i, &f))
		{
			n += rm_screenlight_face(&f, tex->vecs, row, chains[c].style, l + have + n, cap - n);
		}
	}

	return n;
}

void
RM_ScreenLight_Styles(float *styles, float exposure)
{
	const float k = (exposure > 0.0f) ? rm_detail_strength(RM_Effect(r_rt_screens), SCREENLIGHT_MOST) / exposure : 0.0f;
	int i, j;

	for (i = 0; i < nchains; i++)
	{
		float c[3];

		if (chains[i].style <= 0)
		{
			continue;
		}

		rm_screenlight_mix((const float (*)[3])chains[i].glow, chains[i].n, r_newrefdef.time, c);

		for (j = 0; j < 3; j++)
		{
			styles[3 * chains[i].style + j] = c[j] * k;
		}
	}
}
