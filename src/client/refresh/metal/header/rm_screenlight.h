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
 * The light that the game's screens give the room before them (TASK455,
 * r_rt_screens), for the lights of the Ray traced look (rm_rtdir.h). A
 * screen of rm_screens.c is a pane of glass in a wall's picture, once for
 * each time the picture repeats on a face. Each pane becomes a few lights
 * just before it, of two kinds: some with a very short reach for its own
 * frame, since a flat surface never lights the wall that it is part of, and
 * a wider one for the floor and whoever stands there.
 *
 * How bright a screen is, and in what colour, is the mean of its display.
 * It goes through the table of the lightstyles, in a style that no light of
 * the map has, so it can change with the picture of a chain that runs or
 * blinks. The functions here are plain C and know no engine; the scene's
 * side is rm_screenlightscene.c.
 *
 * =======================================================================
 */

#ifndef RM_SCREENLIGHT_H
#define RM_SCREENLIGHT_H

#include "rm_rtdir.h"

/* the lights of all screens of a map, at most; what the buffer has left after the map's own can be less */
#define RM_SCREENLIGHT_MAX 512

/* the kinds of light of a pane: for its frame, and for the floor before it */
#define RM_SCREENLIGHT_KINDS 2

/* the pictures of one chain, at most: a longer one gives no light */
#define RM_SCREENLIGHT_FRAMES 16

/*
 * The mean light of the glass of row (rm_screens.c) in out[3], from its .wal's
 * first picture (texels, in the colours of palette) as bright as it is drawn:
 * the display of mtl_gb_screen and nothing for dark glass. 0, and black, for a
 * row that there is not and for a picture whose display is dark.
 */
int rm_screenlight_glow(int row, const unsigned char *texels, const unsigned *palette, float *out);

/*
 * The lights of the panes of row on the face f, whose picture lies on it by
 * vecs (a texinfo's: s and t in texels), at most cap of them, each in the
 * given style. What of a pane is not on the face is left out. Returns how
 * many; 0 for a face or for vecs that are no such thing.
 */
long rm_screenlight_face(const rm_rtdir_face_t *f, const float vecs[2][4], int row, int style, rm_rtdir_light_t *out,
		long cap);

/* the highest style below below that none of the n lights has, never 0; -1 when there is none */
int rm_screenlight_style(const rm_rtdir_light_t *l, long n, int below);

/*
 * A chain's light at time (the refdef's, in seconds) from its n pictures'
 * (rm_screenlight_glow), in out[3]: the picture that is drawn then, two a
 * second, reached in RM_SCREENLIGHT_FADE seconds from the one before, so that
 * a sign that blinks fades and the room never jumps.
 */
#define RM_SCREENLIGHT_FADE 0.25f
void rm_screenlight_mix(const float (*glow)[3], int n, float time, float *out);

#ifdef RM_LOCAL_H
/* rm_screenlightscene.c: the cvar; the screens' lights of the world wm after the have lights that l holds, at most cap in all: how many were added */
void RM_ScreenLight_Init(void);
long RM_ScreenLight_Gather(const model_t *wm, rm_rtdir_light_t *l, long have, long cap);
/* whether the screens light the view being made, and what they give it in the table of styles, for a light that is shown at exposure */
int RM_ScreenLight_On(void);
void RM_ScreenLight_Styles(float *styles, float exposure);
/* rm_rtdirscene.c's: the polygon of a face of the world ctx (a model_t), an rm_rtdir_face_fn */
int RM_RTDir_Face(void *ctx, long face, rm_rtdir_face_t *out);
#endif

#endif
