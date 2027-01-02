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
 *
 * The scene's side of the blurred mirror on worn metal and floors
 * (r_rt_gloss, TASK430): its setting, and what the direct light's kernel
 * is told for a view. Nothing of it is in the game module, on the network
 * or in a savegame.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_gloss.h"

static cvar_t *r_rt_gloss;
static float gloss_material;   /* r_material's strength for the view whose walls asked last */

void
RM_Gloss_Init(void)
{
	/* the strength is the owner's to slide, 0 to MTL_GLOSS_MOST; off by default and in no preset */
	r_rt_gloss = ri.Cvar_Get("r_rt_gloss", "0", 0);
}

float
RM_Gloss_Packs(float material)
{
	gloss_material = (material > 0.0f) ? material : 0.0f;
	return mtl_gloss_packs(gloss_material, r_rt_gloss ? mtl_gloss_strength(r_rt_gloss->value) : 0.0f);
}

void
RM_Gloss_View(float head)
{
	rm_gloss_t g;

	g.strength = r_rt_gloss ? mtl_gloss_strength(r_rt_gloss->value) : 0.0f;
	g.alone = ((g.strength > 0.0f) && !(gloss_material > 0.0f)) ? 1.0f : 0.0f;
	g.head = (head > 0.0f) ? head : 1.0f;
	g.packed = mtl_gloss_packs(gloss_material, g.strength);
	rmb_rtdir_set_gloss(&g);
}
