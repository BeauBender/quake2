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
 * - The draw (R_DrawAliasModel): RM_MD5_Skin is the image of the MD2's
 *   skin index si (the first when the md5 directory lacks it).
 *   RM_MD5_Emit writes the vertices and indices rm_alias_emit would, from
 *   the frame and old frame (bounded by the MD2's count) lerped by the
 *   move, frontv and backv of rm_alias_lerp_setup at a scale of 1 and a
 *   translate of 0: the vertex count, or -1. RM_MD5_Extra writes the
 *   G-buffer's data of those nv vertices, after RM_MD5_Emit: the previous
 *   frame's positions (the matched entity's frames lerped by its own
 *   move, frontv and backv when prev, else this frame's) and the normals
 *   of RM_MD5_Emit's two frames lerped by backlerp; 1 when written.
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5DRAW_H_
#define SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5DRAW_H_

#include "local.h"
#include "rm_gbuf.h"

struct rm_md5_s;

extern cvar_t *r_md5;

void RM_MD5_Load(model_t *mod);
void RM_MD5_Free(struct rm_md5_s *md5);
void RM_MD5_Register(struct rm_md5_s *md5);
const image_t *RM_MD5_Skin(const struct rm_md5_s *md5, int si);
long RM_MD5_Emit(const struct rm_md5_s *md5, int frame, int oldframe, int shell, const float *move, const float *frontv,
		const float *backv, int row, const float *shadelight, int shell_rgb, const byte *minlight, const byte *gamma,
		byte alpha, rm_avert_t *out, long vcap, unsigned short *idx, long icap, long *nidx);
int RM_MD5_Extra(const struct rm_md5_s *md5, int prev, int pframe, int poframe, int shell, const float *pmove,
		const float *pfrontv, const float *pbackv, float backlerp, long nv, rm_gb_avx_t *out);

#endif
