/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The view behind an open menu (FIX533). The client marks a view that a
 * menu covers (RDF_MENU and the two marks beside it, shared.h). The
 * renderer keeps a copy of the picture of such a view, as it is before
 * any 2D is drawn, and shows the copy in the frames after it. This is
 * the decision, frame by frame, without Metal: tests/unit/
 * test_menu_hold.c and tests/metal/rm_fxskip_test.c run it.
 *
 * =======================================================================
 */

#ifndef RM_HOLD_H
#define RM_HOLD_H

/*
 * Scenes drawn until a picture made anew has settled, where a scaler or a
 * denoiser takes its picture out of several: one round of the jitter
 * (RM_FX_JITTER_PHASES). One is enough where nothing does.
 */
#define RM_HOLD_SETTLE 32

/* what a view does */
#define RM_HOLD_LIVE 0          /* no menu: drawn as ever */
#define RM_HOLD_DRAW 1          /* a menu: the scene is drawn, and its picture kept */
#define RM_HOLD_SHOW 2          /* a menu: the kept picture, no scene */

typedef struct
{
	int on;                 /* the last view had a menu over it */
	int live;               /* the last frame drew a view with no menu over it */
	int viewed;             /* this frame has a view of the world */
	int owe;                /* scenes still to draw */
	int renew;              /* the next of them starts the histories again */
	int kept;               /* the last scene's picture was kept */
	int stale;              /* the histories are of a picture that stood still behind a menu */
	int shown;              /* this frame shows the kept picture */
	unsigned long scenes;   /* drawn under a menu */
	unsigned long shows;    /* frames of a menu without a scene */
} rm_hold_t;

/* a view of the world, of a frame that can be drawn (drawing) or that the renderer skips */
typedef struct
{
	int menu;               /* RDF_MENU */
	int renew;              /* RDF_MENU_NEW: the picture is to be made anew */
	int wait;               /* RDF_MENU_WAIT: a key or a finger was just there */
	int drawing;
	int have;               /* there is a kept picture, of this size, place and format */
	int busy;               /* the GPU still draws a scene that was kept */
} rm_hold_in_t;

/*
 * The view's RM_HOLD_*. *reset is 1 when the scaler's and the denoiser's
 * histories start again before the scene is drawn. With no kept picture
 * the scene is drawn whatever waits: there is nothing else to show. A
 * skipped frame draws nothing, and what it was asked is not forgotten.
 */
int rm_hold_step(rm_hold_t *h, const rm_hold_in_t *in, int *reset);

/* after a scene of RM_HOLD_DRAW: whether its picture was kept, and whether a scaler or a denoiser takes it out of several */
void rm_hold_drew(rm_hold_t *h, int kept, int several);

/* at the end of each frame: 1 when it had no view of the world, so that a kept picture is of no use any more */
int rm_hold_frame_end(rm_hold_t *h);

#endif /* RM_HOLD_H */
