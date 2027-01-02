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
 * The blurred mirror of the room on worn metal and floors (r_rt_gloss,
 * TASK430), in Ray traced alone. It has no row in the effect table and no
 * pass: it is a part of the direct light's detail unit (rm_rtdir.metal
 * with rm_rtgloss.h), which sends its ray, and it is nothing without
 * TASK451's classes, which say what is shiny. The scene's side is
 * rm_gloss.c, the arithmetic common/mtl_gloss_math.h.
 *
 * =======================================================================
 */

#ifndef RM_GLOSS_H
#define RM_GLOSS_H

#include "../common/mtl_shader_math.h"
#include "../common/mtl_material_math.h"
#include "../common/mtl_gloss_math.h"

/* what the kernel is told (rm_rtgloss_u in rm_rtgloss.h), 16 bytes */
typedef struct
{
	float strength;   /* r_rt_gloss as it is used; 0: off */
	float alone;      /* above 0 while r_material is off and the mirror on: the polish is packed for the mirror alone */
	float head;       /* what the view's light is traced at (TASK433), 1 without head room */
	float packed;     /* the strength the walls packed their polish with */
} rm_gloss_t;

#ifdef RM_LOCAL_H
void RM_Gloss_Init(void);

/*
 * The strength that this view's walls pack their polish with
 * (rm_material_wall's), given r_material's as it is used: that one while it
 * is on, 1 while only the mirror is, 0 for neither. Asked by the walls'
 * side (rm_detailscene.c) for each view, before the view's light is set.
 */
float RM_Gloss_Packs(float material);

/* the mirror of the view that is set next: head is what its light is traced at, 1 without head room */
void RM_Gloss_View(float head);
#endif

/* the mirror of the next traced view (copied); NULL or a strength of 0 for none */
void rmb_rtdir_set_gloss(const rm_gloss_t *g);

#endif /* RM_GLOSS_H */
