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
	float m0[4], m1[4], m2[4];   /* the rows that take a place from the burst's middle into its ellipsoid, whose rim is at 1; TASK461: m0[3] rm_burst_t's hit, m1[3] its tint */
	float eye[4];                /* the eye from the middle; [3]: the age in seconds */
	float fwd[4];                /* the view's direction; [3]: the life in seconds */
	float light[4];              /* the light of the room at the burst; [3]: how strong the fire's light is */
	float a, b;                  /* the projection's depth row */
	float col;                   /* how much the burst is a column (mtl_burst_column) */
	unsigned seed;
} rm_burst_u_t;

/* what rm_burst_model says of a name, and rm_burst_takes of an entity: an explosion's fire, or the light of a bolt's hit (TASK461) */
#define RM_BURST_FIRE 1
#define RM_BURST_HIT 2
#define RM_BURST_FLASH 3   /* TASK461: the game's flash, a white ball of a tenth of a second (CL_SmokeAndFlash) */

/* rm_burst_t's hit: the light lies on the face that was hit, or no face was hit and it faces the eye */
#define RM_BURST_HIT_FACE 1
#define RM_BURST_HIT_FREE 2

/* a burst in the world */
typedef struct
{
	float centre[3];
	float axis[3][3];            /* the model's forward, left and up, each of length 1 */
	float half[3];               /* half the ellipsoid's size along each */
	float age, life;             /* seconds */
	unsigned seed;
	int hit;                     /* TASK461: 0 an explosion's fire; RM_BURST_HIT_FACE, RM_BURST_HIT_FREE: a bolt's hit, whose axis 2 is the face's normal */
	int tint;                    /* a hit's colour: 0 the blaster's, 1 green, 2 blue (the skin the game gives its ball) */
} rm_burst_t;

/* the setting in a look that has it (R_BloomLook's: Enhanced, Ray traced, and Stock with a ray-traced layer on); no number is off */
int rm_burst_on(int look, float value);

/* RM_BURST_FIRE for the models of the game's explosions, RM_BURST_HIT for the ball of a bolt's hit, by name; 0 for any other */
int rm_burst_model(const char *name);

/*
 * 1 for the game's own file of such a model: its name, its size and the
 * sum of its bytes (rm_md5_sum, 64-bit FNV-1a) are in the list. A mod's
 * file under the same name is not, and keeps its picture.
 */
typedef struct
{
	const char *name;
	long size;
	unsigned long long sum;
} rm_burst_file_t;

extern const rm_burst_file_t rm_burst_files[];   /* the list, ended by a row without a name */
int rm_burst_file(const char *name, long size, unsigned long long sum);

/*
 * Not 0 for an entity the fire stands in for: one of those models, the game's
 * own file of it (own, rm_burst_file's word when the model was read), as
 * the client draws an explosion (fullbright, not the view weapon, no
 * shell, no beam, no skin of its own). RM_BURST_HIT for the ball of a
 * bolt's hit, which the client draws lit by the room for the blaster and
 * at full brightness for the addons' bolts: either.
 */
int rm_burst_takes(int flags, int has_skin, const char *name, int own);

/*
 * TASK461: the direction a hit's ball was given, from its angles as the
 * client makes them of the event's direction (a pitch of acos(z), a yaw of
 * atan2(y, x), in degrees): 1 and dir, of length 1. 0 for the first
 * direction of the protocol's table, which the game writes where the bolt
 * met no plane, and for no number.
 */
int rm_burst_hit_dir(float pitch, float yaw, float *dir);

/*
 * The burst of a bolt's hit at origin: its light lies on the face whose
 * normal is normal (towards the side that was hit; kind RM_BURST_HIT_FACE)
 * or, where no face was hit, faces the eye, which is along normal
 * (RM_BURST_HIT_FREE). skin is the ball's skin number, frames its age in
 * frames of 0.1 s. 0 for a value that is no number and a normal without a
 * length.
 */
int rm_burst_hit(const float *origin, const float *normal, int kind, int skin, float frames, rm_burst_t *out);

/*
 * TASK461: the game's flash at origin, frames of its run old, as a bolt's
 * hit without a face (RM_BURST_HIT_FREE) that faces normal: the model
 * lives a tenth of a second and the ball of a hit three, so the light
 * runs its course three times as fast; its colour is the flash's own
 * (tint 3, a yellow white). 0 as rm_burst_hit.
 */
int rm_burst_flash(const float *origin, const float *normal, float frames, rm_burst_t *out);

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

/* the most bursts of a view that are drawn in one order; one more is drawn where the list has it, as it was */
#define RM_BURST_MAX 64

/*
 * The order the bursts of a view are drawn in: order[0 .. n-1] are the
 * places 0 .. n-1 from the farthest to the nearest by dist (each burst's
 * distance from the eye, or its square), so that a nearer burst is
 * painted over a farther one. Two at one distance keep the list's order;
 * a distance that is no number counts as the farthest. Returns n, 0 for
 * none or more than RM_BURST_MAX.
 */
int rm_burst_order(const float *dist, int n, int *order);

/*
 * Whether the straight way from one place to another goes through a flat
 * face: a convex polygon of n corners, three floats each at verts + i *
 * stride bytes (a see-through face of the level, water or glass). 1 only
 * when the two places are on different sides of its plane and the way
 * meets the plane within the polygon; 0 for fewer than three corners, a
 * face without an area and a value that is no number.
 */
int rm_burst_crossed(const float *from, const float *to, const void *verts, long stride, int n);

/*
 * When a burst is drawn among the see-through faces of its view, which
 * are drawn after every model: RM_BURST_BEHIND, before them, when the way
 * from the eye to its middle goes through one of them (crossed, the
 * count of such faces), so that the face is painted over it as over
 * everything behind it; RM_BURST_BEFORE, after them, when it does not:
 * the burst stands on the eye's side, and a face behind it is not painted
 * over its thin rim.
 */
#define RM_BURST_BEHIND 0
#define RM_BURST_BEFORE 1
int rm_burst_side(int crossed);

/*
 * Under MetalFX's denoiser (docs/runbook/TASK457.md, "The scalers"): the
 * denoiser is given the wall's colour, normal and depth at a burst's
 * pixels, since the fire is in no G-buffer, and makes the wall's lines
 * of the fire and keeps its smoke. So a burst on the eye's side of the
 * see-through faces is not drawn into the small view then: it waits for
 * the scaler and is drawn over the picture at its own size
 * (rmb_burst_fx_late), as TASK443's specks are. rm_burst_when is the turn
 * of a burst of side under a scaler that is the denoiser (denoised) or is
 * not: its side, or RM_BURST_LATE. A burst behind a see-through face
 * keeps its turn in the view: after the scaler the face could no longer
 * be painted over it.
 */
#define RM_BURST_LATE 2
int rm_burst_when(int side, int denoised);

/* what the fragment function reads for b seen from eye along fwd, in a room of this light, the fire's light strength times */
void rm_burst_uniform(const rm_burst_t *b, const float *eye, const float *fwd, const float *light, float strength,
		rm_burst_u_t *u);

/* ---- rmb_burst.m ---- */

/* 1 while the pass that is open can draw a burst: the forward pass of a G-buffer view that has the level's depth, with the pipeline built */
int rmb_burst_ready(void);

/* the values of the burst's draws that come next (rmb_draw_alias with burst set) */
void rmb_burst_set(const rm_burst_u_t *u);

/*
 * TASK459: what the passes that walk a mirrored ray are handed besides the frame's table of its models (rm_mirror_u
 * in rm_rtmirror.h): whether r_rt_mirror_models is on, so that a mirrored model stands in the room's light.
 */
#define RM_BURST_MIRRORED 4

typedef struct
{
	unsigned n;                  /* how many of u are bursts of the view */
	unsigned models;             /* 1: r_rt_mirror_models is on */
	unsigned frame;              /* the frame's number, as the table of the models' new light has it (the pass fills it in) */
	unsigned relit;              /* 1: that table is bound (the pass fills it in) */
	rm_burst_u_t u[RM_BURST_MIRRORED];
} rm_mirror_u_t;

_Static_assert(sizeof(rm_mirror_u_t) == 464, "rm_mirror_u's 464 bytes in rm_rtmirror.h");

/* ---- rmb_rtdir.m ---- */

/*
 * The places of the frame's n instances where the light of a mirrored model is traced once a frame (rm_rtdir_relight,
 * common/mtl_rtdir_math.h's table): five floats each, the middle and the two reaches; NULL or 0: none.
 */
void rmb_rtdir_relit(const float *places, int n);

#ifdef __OBJC__
/* that table of frame fno at buffer index at of ce; 0 when there is none, and the kernel is told so */
int rmb_rtdir_relit_bind(id<MTLComputeCommandEncoder> ce, unsigned long fno, int at);
#endif

/* ---- rmb_rtwater.m ---- */

/* the list for the water's pass of the view that comes next */
void rmb_rtw_mirror(const rm_mirror_u_t *l);

/* what rmb_alias_draw_t's burst says: the fire and the smoke, or the depth of the burst's opaque part for what is drawn after it */
#define RM_BURST_DRAW_FIRE 1
#define RM_BURST_DRAW_DEPTH 2

/* forgets the bursts that wait for the scaler: each view begins with it, so none is left from a view whose scaler did not run */
void rmb_burst_late_drop(void);

/*
 * Keeps a burst for after the scaler (rm_burst_when's RM_BURST_LATE): its
 * values u, the ni corners of its box's faces (idx into v), the view's
 * matrix mvp and rectangle vp (x, y, width, height), the screen's blend
 * (rgba, NULL for none). 0 where it cannot be drawn there, no pipeline
 * or no room: the caller draws it in the view, as without the denoiser.
 */
int rmb_burst_late_keep(const rm_burst_u_t *u, const rm_avert_t *v, const unsigned short *idx, int ni, const float *mvp,
		const float *vp, const float *blend);

#ifdef __OBJC__
/*
 * The bursts that were kept, over the frame, whose rectangle rect the
 * scaler has just written, hidden by the small view's depth; (jx, jy) the
 * scaler's jitter. From far to near, as they were kept. Nothing when none
 * wait.
 */
void rmb_burst_fx_late(id<MTLTexture> frame, id<MTLTexture> depth, const float *rect, float jx, float jy);
#endif

/* frees the pipeline (the renderer's restart) */
void rmb_burst_close(void);

#endif
