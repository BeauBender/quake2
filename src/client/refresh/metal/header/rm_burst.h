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
 * r_burst (docs/runbook/TASK457.md), 0 by default: in the looks Enhanced and
 * Ray traced the explosions of rockets, grenades, barrels and dying
 * machines are fire and smoke made by arithmetic, in the place of the
 * game's model, which is a few balls of 264 faces. The place, the size,
 * the moment and the life stay the model's: each frame's box is read and
 * an ellipsoid stands in it. Stock and Retro never change, and with 0 no
 * draw differs.
 *
 * The rules are here (rm_burstpure.c, no engine in it, so the host test
 * links it alone); rm_burst.c is the scene's side, rmb_burst.m the back
 * end's, rm_burst.metal the shaders, common/mtl_burst_math.h their
 * arithmetic.
 *
 * =======================================================================
 */

#ifndef RM_BURST_H
#define RM_BURST_H

#include "rmb.h"

/* the depth the burst's box is drawn at: where the view weapon's range ends (rm_alias_depth), so the weapon hides it and the level never does */
#define RM_BURST_DEPTH 0.3

/* a frame's box larger than this on a side is no burst of the game's: the model is drawn as it is */
#define RM_BURST_MAX_HALF 1024.0f

/* the most corners and indices of a burst's draw: five faces of its box are seen from outside, six from inside */
#define RM_BURST_VERTS 24
#define RM_BURST_INDICES 36

/* what the fragment function reads (rm_burst.metal's rm_burst_u) */
typedef struct
{
	float m0[4], m1[4], m2[4];   /* the rows that take a place from the burst's middle into its ellipsoid, whose rim is at 1 */
	float eye[4];                /* the eye from the middle; [3]: the age in seconds */
	float fwd[4];                /* the view's direction; [3]: the life in seconds */
	float light[4];              /* the light of the room at the burst; [3]: how strong the fire's light is */
	float a, b;                  /* the projection's depth row */
	float col;                   /* how much the burst is a column (mtl_burst_column) */
	unsigned seed;
} rm_burst_u_t;

/* a burst in the world */
typedef struct
{
	float centre[3];
	float axis[3][3];            /* the model's forward, left and up, each of length 1 */
	float half[3];               /* half the ellipsoid's size along each */
	float age, life;             /* seconds */
	unsigned seed;
} rm_burst_t;

/* the setting in a look that has it (R_BloomLook's: Enhanced, Ray traced, and Stock with a ray-traced layer on); no number is off */
int rm_burst_on(int look, float value);

/* 1 for the models of the game's explosions, by name */
int rm_burst_model(const char *name);

/*
 * 1 for an entity the fire stands in for: one of those models as the
 * client draws an explosion (fullbright, not the view weapon, no shell,
 * no beam, no skin of its own).
 */
int rm_burst_takes(int flags, int has_skin, const char *name);

/*
 * The run of frames that frame f belongs to among n frames, whose names
 * are the 16 bytes at names + i * stride: the frames around it whose name
 * is the same up to its trailing digits (explode1 .. explode15). *index
 * is f's place in the run from 0, *count the run's length. 0 when f is
 * outside or the run is a single frame.
 */
int rm_burst_run(const unsigned char *names, long stride, int n, int f, int *index, int *count);

/*
 * The burst of an entity: the boxes of its frame and old frame (scale and
 * translate as the model file has them, 255 steps of scale from
 * translate), mixed by backlerp, around origin with the axes of its
 * angles; age and life in frames of 0.1 s. 0 when a value is no number or
 * the box is larger than RM_BURST_MAX_HALF.
 */
int rm_burst_shape(const float *scale, const float *translate, const float *oldscale, const float *oldtranslate,
		float backlerp, const float *origin, const float (*axis)[3], float frames, float run, rm_burst_t *out);

/* a number for a burst that stays for its life and differs between two bursts: from its place and its turn */
unsigned rm_burst_seed(const float *origin, float yaw);

/*
 * The faces of the burst's box that look away from the eye (all six when
 * the eye is inside), each pixel of the box covered once: up to
 * RM_BURST_VERTS corners, whose color is the corner's place from the
 * middle, and *ni indices. Returns the corners, 0 for none.
 */
int rm_burst_box(const rm_burst_t *b, const float *eye, rm_avert_t *v, unsigned short *idx, int *ni);

/* what the fragment function reads for b seen from eye along fwd, in a room of this light, the fire's light strength times */
void rm_burst_uniform(const rm_burst_t *b, const float *eye, const float *fwd, const float *light, float strength,
		rm_burst_u_t *u);

/* ---- rmb_burst.m ---- */

/* 1 while the pass that is open can draw a burst: the forward pass of a G-buffer view that has the level's depth, with the pipeline built */
int rmb_burst_ready(void);

/* the values of the burst's draws that come next (rmb_draw_alias with burst set) */
void rmb_burst_set(const rm_burst_u_t *u);

/* what rmb_alias_draw_t's burst says: the fire and the smoke, or the depth of the burst's opaque part for what is drawn after it */
#define RM_BURST_DRAW_FIRE 1
#define RM_BURST_DRAW_DEPTH 2

/* frees the pipeline (the renderer's restart) */
void rmb_burst_close(void);

#endif
