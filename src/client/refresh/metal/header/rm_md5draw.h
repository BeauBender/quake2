/*
 * Copyright (C) 2026 Yamagi Quake II contributors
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
 * rm_md5.c (TASK270): an alias model's MD5 beside its MD2, with r_md5 1
 * when the model loads.
 *
 * - RM_MD5_Load sets mod->md5, or leaves it NULL with one console line
 *   saying why; RM_MD5_Free frees it (Mod_Free); RM_MD5_Register finds
 *   its skins again for this registration (RI_RegisterModel).
 * - A view (RI_RenderFrame) starts with RM_MD5_View: the skinned frames of
 *   the views before it may go (rm_md5cache.h), and no entity is refused.
 * - RM_MD5_Pick is the one decision of what an entity is drawn from, for
 *   the ray-traced scene and the raster alike: its model's MD5 with its
 *   skin's image in *skin, or NULL for the MD2 (no MD5, a custom skin, no
 *   image, or RM_MD5_Refuse said so in this view). The scene asks first;
 *   when it cannot take the MD5 it refuses the entity, and the raster
 *   draws the MD2 whose hull the rays meet. RM_MD5_Traced counts one it
 *   took.
 * - RM_MD5_Factors are the frames (bounded by the MD2's num_frames) and
 *   the factors of rm_alias_lerp_setup at a scale of 1 and a translate of
 *   0, from an entity's values. RM_MD5_Lerp writes the nverts positions
 *   they give, for the scene and the raster alike, so both hold the same
 *   bytes; 0 when a frame is refused. A shell is pushed out. RM_MD5_Hold
 *   skins the two frames alone: after a 1, RM_MD5_Lerp and RM_MD5_Emit of
 *   those frames are not refused in this view.
 * - The draw (R_DrawAliasModel): RM_MD5_Emit writes the vertices and
 *   indices rm_alias_emit would from RM_MD5_Lerp's positions: the vertex
 *   count, or -1. RM_MD5_Extra writes the G-buffer's data of those nv
 *   vertices, after RM_MD5_Emit: the previous frame's positions (the
 *   matched entity's, or this frame's when p is NULL or its frames are
 *   refused) and the normals of RM_MD5_Emit's two frames lerped by
 *   backlerp; 1 when written.
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5DRAW_H_
#define SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5DRAW_H_

#include "local.h"
#include "rm_gbuf.h"

struct rm_md5_s;

typedef struct
{
	int frame, oldframe;
	float move[3], frontv[3], backv[3];
} rm_md5_factors_t;

extern cvar_t *r_md5;

void RM_MD5_Load(model_t *mod);
void RM_MD5_Free(struct rm_md5_s *md5);
void RM_MD5_Register(struct rm_md5_s *md5);
void RM_MD5_View(const refdef_t *fd);
const struct rm_md5_s *RM_MD5_Pick(const entity_t *e, const model_t *mod, const image_t **skin);
void RM_MD5_Refuse(const entity_t *e);
void RM_MD5_Traced(void);
const unsigned short *RM_MD5_Triangles(const struct rm_md5_s *md5, long *nverts, long *ntris);
void RM_MD5_Factors(int flags, int frame, int oldframe, const float *origin, const float *oldorigin,
		const float *angles, float backlerp, int num_frames, rm_md5_factors_t *l);
int RM_MD5_Hold(const struct rm_md5_s *md5, const rm_md5_factors_t *l);
int RM_MD5_Lerp(const struct rm_md5_s *md5, const rm_md5_factors_t *l, int shell, float (*out)[4]);
long RM_MD5_Emit(const struct rm_md5_s *md5, const rm_md5_factors_t *l, int shell, int row, const float *shadelight,
		int shell_rgb, const byte *minlight, const byte *gamma, byte alpha, rm_avert_t *out, long vcap,
		unsigned short *idx, long icap, long *nidx);
int RM_MD5_Extra(const struct rm_md5_s *md5, const rm_md5_factors_t *p, int shell, float backlerp, long nv,
		rm_gb_avx_t *out);

/* prints the metal_stats line of the skinned frames since the last call, when print and there were any */
void RM_MD5_Stats(int print);

#endif
