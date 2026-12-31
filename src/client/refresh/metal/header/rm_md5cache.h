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
 * The cache of skinned MD5 frames (TASK270 slice 2): what one animation
 * frame of one model skins to, kept for every reader of a view (the
 * ray-traced scene, the raster, a shell, a shadow, the G-buffer's motion)
 * and for the views after it. A skinned frame depends on the model and the
 * frame alone, so that is the key: an entity's origin, angles and lerp
 * come after it.
 *
 * Three bounds, for a file at every cap: RM_MD5C_SLOTS frames and
 * RM_MD5C_BYTES bytes held, and RM_MD5C_WORK of skinning started in one
 * view. A frame asked for in a view is held until the next one
 * (rm_md5c_view), so what the ray-traced scene took the raster finds, and
 * a pointer stays good for the view. When a bound is reached and only
 * such frames are left, the answer is no, nothing is evicted and nothing
 * skinned: the caller draws the MD2.
 *
 * It needs the C library alone (tests/unit/test_rm_md5cache.c).
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5CACHE_H_
#define SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5CACHE_H_

#include <stddef.h>

/* four frames an entity (its two, and the two of the view before) for the 128 of a refdef */
#define RM_MD5C_SLOTS 512
/*
 * 64 MB and no longer 16: with every edge in four parts (r_md5_round,
 * TASK415) a frame of a soldier is 250 KB and of the largest model 660
 * KB, and a view of a dozen models held 15 MB with three parts
 */
#define RM_MD5C_BYTES ((size_t)64 << 20)

/*
 * rm_md5_work's units (a vertex, a weight or a triangle each): seven
 * frames of a model at every cap, 294,912 each, times the sixteen a
 * rounder model has
 */
#define RM_MD5C_WORK (32ul << 20)

typedef struct
{
	const void *model;      /* NULL: the slot is free */
	int frame;
	unsigned long view;     /* the last view that asked for it */
	size_t bytes;
	float *data;
} rm_md5c_slot_t;

typedef struct
{
	rm_md5c_slot_t slot[RM_MD5C_SLOTS];
	unsigned long view;
	size_t bytes;           /* held by the slots */
	unsigned long work;     /* of this view's skinning */
	/* the totals of the metal_stats line */
	unsigned long reused, skinned, evicted, refused;
	unsigned long busiest;  /* the most work of one view */
	size_t peak;            /* the most bytes held */
} rm_md5_cache_t;

typedef enum
{
	RM_MD5C_FULL = 0,       /* a bound is reached: *data is NULL, nothing changed */
	RM_MD5C_HIT,            /* *data holds the frame */
	RM_MD5C_MISS            /* *data is room for it, which the caller fills, or gives back by rm_md5c_forget */
} rm_md5c_t;

/* A new view: no frame is held by a view before it, and the work starts at 0. */
void rm_md5c_view(rm_md5_cache_t *c);

/* Frame frame of model in this view, of bytes bytes and work units of skinning. */
rm_md5c_t rm_md5c_get(rm_md5_cache_t *c, const void *model, int frame, size_t bytes, unsigned long work, float **data);

/* Frees the slot of data (a frame that could not be skinned). */
void rm_md5c_forget(rm_md5_cache_t *c, const float *data);

/*
 * The metal_stats line of the totals and of the ray-traced scene's
 * entities that have an MD5 (traced from it, or from their MD2 for want of
 * room), and of the entities the frame ring had no room for (noroom),
 * without a newline, and the totals start again. 1 when it fits in len; 0,
 * with buf empty, when it does not or there is nothing to tell.
 */
int rm_md5c_format(rm_md5_cache_t *c, unsigned long traced, unsigned long traced_md2, unsigned long noroom, char *buf,
		size_t len);

/* Frees every frame of a model that goes away; its address may be another model's next. */
void rm_md5c_drop(rm_md5_cache_t *c, const void *model);

#endif
