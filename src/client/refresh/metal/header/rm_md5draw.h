/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 *   saying why, from the model and the filelen bytes of its file as they
 *   were read, which say whether it is the original game's (FIX575); RM_MD5_Free frees it (Mod_Free); RM_MD5_Register finds
 *   its skins again for this registration (RI_RegisterModel), and its glow pictures once (TASK424).
 * - A view (RI_RenderFrame) starts with RM_MD5_View: the skinned frames of
 *   the views before it may go (rm_md5cache.h), and no entity is refused.
 * - RM_MD5_Pick is the one decision of what an entity is drawn from, for
 *   the ray-traced scene and the raster alike: its model's MD5 with its
 *   skin's image in *skin, or NULL for the MD2 (no MD5, a custom skin, no
 *   image, no room in the frame ring, or RM_MD5_Scene could not take it in
 *   this view). The first call of a view asks the ring for every draw of
 *   the entity and of the shells around it, which are drawn from what it
 *   is, and holds the room. RM_MD5_Release gives back the model's part, or
 *   the shadow's, just before rmb_draw_alias takes it, whatever it draws.
 *   RM_MD5_ViewEnd, once the view's entities are drawn, gives back what is
 *   left: the room of those out of sight.
 * - RM_MD5_Factors are the frames (bounded by the MD2's num_frames) and
 *   the factors of rm_alias_lerp_setup at a scale of 1 and a translate of
 *   0, from an entity's values.
 * - RM_MD5_Scene, before the raster, puts the positions RM_MD5_Emit draws
 *   into the traced frame's vertices (rmb_rt_skin_take) for the instance l
 *   of the back end's model mid, and grows the box to hold them, so a light
 *   inside either shape is carried. 0, l as it was, when mid is 0 or the
 *   frames or the vertices find no room: the instance stays the MD2's, and
 *   RM_MD5_Pick gives the raster the MD2 too.
 * - The draw (R_DrawAliasModel): RM_MD5_Emit writes the vertices and
 *   indices rm_alias_emit would: the vertex count, or -1. RM_MD5_Extra writes the G-buffer's data of those nv
 *   vertices, after RM_MD5_Emit: the previous frame's positions (the
 *   matched entity's, or this frame's when p is NULL or its frames are
 *   refused) and the normals of RM_MD5_Emit's two frames lerped by
 *   backlerp; 1 when written.
 * - RM_MD5_Drawn, right after the back end took a model's draw of those
 *   vertices, prints one line at the first for each loaded model: what a
 *   pin scenario names, for a load says nothing of the draw. RM_MD5_Map, at
 *   a map's load, lets its first draw without ring room print one (FIX362).
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5DRAW_H_
#define SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5DRAW_H_

#include "local.h"
#include "rm_gbuf.h"
#include "rm_rt.h"

struct rm_md5_s;

typedef struct
{
	int frame, oldframe;
	float move[3], frontv[3], backv[3];
} rm_md5_factors_t;

extern cvar_t *r_md5;
extern cvar_t *r_md5_glow;

void RM_MD5_Load(model_t *mod, const void *file, int filelen);
void RM_MD5_Free(struct rm_md5_s *md5);
void RM_MD5_Register(const model_t *mod);
void RM_MD5_Map(void);
void RM_MD5_Drawn(const model_t *mod);
void RM_MD5_View(const refdef_t *fd);
void RM_MD5_ViewEnd(void);
const struct rm_md5_s *RM_MD5_Pick(const entity_t *e, const model_t *mod, const image_t **skin);
const unsigned short *RM_MD5_Triangles(const struct rm_md5_s *md5, long *nverts, long *ntris);
const float (*RM_MD5_UVs(const struct rm_md5_s *md5))[2];   /* TASK442: the place in the skin of each of those vertices */
void RM_MD5_Release(const entity_t *e, int shadow);
/* TASK424: the glow picture of the skin image RM_MD5_Pick gave, or NULL; the ring's bytes of its draw (the model's vertices and indices) */
const image_t *RM_MD5_Glow(const struct rm_md5_s *md5, const image_t *skin);
size_t RM_MD5_GlowBytes(const struct rm_md5_s *md5);
int RM_MD5_HasGlow(const struct rm_md5_s *md5);   /* 1 when a skin of it has one */
void RM_MD5_Factors(int flags, int frame, int oldframe, const float *origin, const float *oldorigin,
		const float *angles, float backlerp, int num_frames, rm_md5_factors_t *l);
int RM_MD5_Scene(const entity_t *e, const struct rm_md5_s *md5, int mid, rmb_rt_lerp_t *l, float *mins, float *maxs);
long RM_MD5_Emit(const struct rm_md5_s *md5, const rm_md5_factors_t *l, int shell, int row, const float *shadelight,
		int shell_rgb, const byte *minlight, const byte *gamma, byte alpha, rm_avert_t *out, long vcap,
		unsigned short *idx, long icap, long *nidx);
int RM_MD5_Extra(const struct rm_md5_s *md5, const rm_md5_factors_t *p, int shell, float backlerp, long nv,
		rm_gb_avx_t *out);

/* prints the metal_stats line of the skinned frames since the last call, when print and there were any */
void RM_MD5_Stats(int print);

#endif
