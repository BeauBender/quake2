/*
 * Copyright (C) 1997-2001 Id Software, Inc.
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * API between client and renderer.
 *
 * =======================================================================
 */

#ifndef CL_VID_H
#define CL_VID_H

#include "../../../common/header/common.h"

/* The renderer of the game (TASK382). vid_renderer can name a library of the
   player's own beside the program, but for a static build, which has this one. */
#define VID_DEFAULT_RENDERER "metal"

// FIXME: Remove it, it's unused.
typedef struct vrect_s {
	int				x,y,width,height;
} vrect_t;

// Hold the video state.
typedef struct {
	int height;
	int width;
} viddef_t;

// Global video state.
extern viddef_t viddef;

// Generic stuff.
qboolean VID_HasRenderer(const char *renderer);
void	VID_Init(void);
void	VID_Shutdown(void);
void	VID_CheckChanges(void);
void	VID_Restart_f(void);	/* the renderer starts again at the next frame: vid_restart, and the video menu */

/* pins_replay: a renderer-API trace fed to the loaded renderer */
qboolean VID_OpenReplay(const char *path);
int VID_ReplayFrame(void);
void VID_CloseReplay(void);

void	VID_MenuInit(void);
/* a renderer was loaded, after its Init: what the video menu waited for (TASK335) */
void	VID_MenuRestarted(void);
void	VID_MenuTick(void);
void	VID_MenuHoldScreen(qboolean hold);
void	VID_MenuDraw(void);
const char *VID_MenuKey(int);

// Stuff provided by platform backend.
extern float glimp_refreshRate;

const char **GLimp_GetDisplayIndices(void);
int GLimp_GetWindowDisplayIndex(void);
int GLimp_GetNumVideoDisplays(void);
qboolean GLimp_Init(void);
void GLimp_Shutdown(void);
qboolean GLimp_InitGraphics(int fullscreen, int *pwidth, int *pheight);
void GLimp_ShutdownGraphics(void);
void GLimp_GrabInput(qboolean grab);
float GLimp_GetRefreshRate(void);
qboolean GLimp_GetDesktopMode(int *pwidth, int *pheight);
/* the pixels at the top of the screen that the camera of a Mac covers, for the menus (FIX578) */
int GLimp_TopInset(void);
int GLimp_GetFrameworkVersion(void);

/* The high pixel density decisions of the window code (glimp_hidpi.c). */
qboolean GLimp_HighDPIWanted(float highdpiaware, const char *driver);
qboolean GLimp_DrawableInPixels(qboolean highdpi, int fullscreen, float r_mode);
int GLimp_InsetPixels(int points, int window_h, int drawable_h);

/* uikit only: forces fullscreen 2 and r_mode -2 (the screen's own size), true when it did. */
qboolean GLimp_OwnScreenOnly(const char *driver, int *fullscreen, float *r_mode);

/* The screen a window was made for: width and height in pixels, the safe rectangle's x, y, width and height in points. */
#define GLIMP_SCREEN_INTS 6
qboolean GLimp_ScreenChanged(const int *made, const int *now);

/* What GLimp_ScreenEvent does with the screen as measured now: nothing, a vid_restart, or the live resize (TASK172). */
#define GLIMP_SCREEN_IGNORE 0
#define GLIMP_SCREEN_RESTART 1
#define GLIMP_SCREEN_LIVE 2
int GLimp_ScreenAction(const int *made, const int *now, int dw, int dh);

/*
 * TASK172: the interface orientations a test can ask the window scene for
 * (the ios_orientation command): GLimp_OrientationBits() turns a name
 * (portrait, portraitupsidedown, landscapeleft, landscaperight, landscape,
 * all) into these bits, 0 for any other string.
 */
#define GLIMP_ORIENT_PORTRAIT 1
#define GLIMP_ORIENT_UPSIDEDOWN 2
#define GLIMP_ORIENT_LANDSCAPELEFT 4
#define GLIMP_ORIENT_LANDSCAPERIGHT 8
int GLimp_OrientationBits(const char *name);

/* iOS only (glimp_sdl3.c): asks the window scene for the orientations in bits; the system grants only those the app supports. */
void GLimp_RequestOrientation(int bits);

/* Relative mouse mode requests: none to turn it on without a mouse on uikit; a failure is reported once per run of failures. */
qboolean GLimp_RelativeMouseWanted(const char *driver, qboolean have_mouse, qboolean grab);
qboolean GLimp_RelativeMouseReport(qboolean ok, qboolean *reported);

/* The pointer's rules, up to GLimp_ButtonChanged below, are in input/pointer.c, which no renderer links. */

/* Whether the mouse is grabbed (in_grab, vid_fullscreen, windowed_mouse); own_screen: an iPhone or iPad (FIX374). */
qboolean GLimp_GrabWanted(qboolean own_screen, float fullscreen, float in_grab, float windowed_mouse);

/* iOS, for the log: grab wanted, lock asked, mice, locked, scene state, window w, h, screen w, h (points). */
#define GLIMP_POINTER_INTS 9
qboolean GLimp_PointerChanged(int *last, const int *now);

/* What turns the view of an iPad while the mouse is grabbed (FIX374): l->source, kept by GLimp_LookMove. */
#define GLIMP_LOOK_EVENTS 0	/* SDL's motion events: the pointer is locked, or not grabbed */
#define GLIMP_LOOK_WAIT 1	/* no lock: nothing moved yet */
#define GLIMP_LOOK_PLACES 2	/* no lock and no differences: the places of the pointer */
#define GLIMP_LOOK_DELTAS 3	/* no lock, but the mouse sends differences: the events */
#define GLIMP_LOOK_STALE 15	/* moves of the pointer with no difference, after which those count as ended */
typedef struct
{
	int source;
	int stale;
	float x, y;
} glimp_look_t;
qboolean GLimp_LookMove(glimp_look_t *l, qboolean unlocked, qboolean delta, float x, float y, float *dx, float *dy);

/* iOS only (glimp_sdl3.c): GLimp_LookMove for the window, after GLimp_GrabInput; restart: the place may jump. */
qboolean GLimp_PointerLook(qboolean restart, qboolean delta, float *dx, float *dy);

/* Whether the engine is to be told that mouse button (0 to 31) went down or up; *held is what it was told (FIX374). */
qboolean GLimp_ButtonChanged(unsigned *held, int button, qboolean down);

/* iOS only (glimp_sdl3.c): text input and the on-screen keyboard on or off; the window does not start it there. */
void GLimp_TextInput(qboolean on);
qboolean GLimp_TextInputActive(void);

/* iOS only (glimp_sdl3.c): the safe area or the pixel size moved; asks for a vid_restart when the screen is not the one the video was made for. */
void GLimp_ScreenEvent(void);

#endif
