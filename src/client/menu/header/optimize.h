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
 * optimize.c: "optimize speed" (TASK374, TASK411), the measurement behind
 * VIDGFX_SPEED_CVAR: it plays the rounds of gfxrounds.h.
 *
 * =======================================================================
 */

#ifndef CL_MENU_OPTIMIZE_H
#define CL_MENU_OPTIMIZE_H

/* what a line with a server's bytes prints in place of any optimize command (FIX436; Cmd_AddPlayerCommand) */
#define OPTIMIZE_SERVER_REFUSAL "optimize: refused from a server's or a demo's text\n"

/*
 * Optimize_Frame is called for each timedemo frame (cl_view.c),
 * Optimize_Tick on every client frame in every connection state
 * (cl_main.c: the time, timedemo and the renderer are checked there) and
 * Optimize_DemoEnd at a disconnect (cl_network.c); each returns at once
 * when nothing is measured.
 */
void Optimize_Init(void);
void Optimize_Frame(void);
void Optimize_Tick(void);
void Optimize_DemoEnd(void);
/* CL_JobsEnd: quit, the game ends, so what the measurement lent goes back and the rounds that are over are kept, with no
   change to the preset in use; not quit, a vid_restart, which ends none here (Optimize_Tick judges the renderer) */
void Optimize_Shutdown(int quit);
int Optimize_Running(void);
/* optimize_demo may be played, as CL_DownloadFilter has it: no "..", no leading '.' or '/', a .dm2, and no character
   that a console line could split on */
int Optimize_DemoOk(const char *demo);

/*
 * Optimize_SpeedRefusal: why it cannot run now, in a status line's 40
 * characters, NULL when it can. Optimize_EndsGame: it would end a game.
 * Optimize_SpeedFromMenu marks the next one as the menu's: its end, or its
 * refusal, calls the show hook on the next Optimize_Tick, never inside the
 * disconnect that ends the demo, which closes every menu.
 * Optimize_StopSpeed: 1 when one was on, which it ended: the rounds that
 * were over count, but not in place of a measurement that timed more.
 * Optimize_SpeedLast: how the last one ended.
 */
#define OPTSPEED_WHYLEN 160
typedef struct
{
	int timed;                /* the looks that it timed; 0: no result, and nothing was changed */
	int cut;                  /* it was stopped, by the player or by what went wrong; not where the time or the demo was over */
	int before;               /* and had timed fewer looks than the one before, whose times still count: nothing was changed */
	int preset, change;       /* the preset in use that got a better look (1) or a lighter one (-1); VIDGFX_CUSTOM, 0: none */
	char why[OPTSPEED_WHYLEN];   /* why it ended before it was done, or timed nothing; else "" */
} optspeed_t;
const char *Optimize_SpeedRefusal(void);
int Optimize_EndsGame(void);
void Optimize_SpeedFromMenu(void);
void Optimize_SetSpeedShow(void (*show)(void));
int Optimize_StopSpeed(void);
/* the settings that the measurement lends, by number, and what it gives each; NULL past the last, *value NULL: not lent */
const char *Optimize_SpeedCvar(int i, const char **value);
const optspeed_t *Optimize_SpeedLast(void);

/*
 * What it knows of the graphics presets (videomenu.c). in_use: the preset in
 * use with its look, by the player's settings and not by those that are lent
 * (VIDGFX_CUSTOM, -1: their own), and whether the display shows HDR. It is
 * asked before each round and at the end, before the times are saved. change:
 * that preset, which has look was, gets this look, and HDR stays as it is;
 * called at the end, with the times saved, the player's settings back in
 * force and never in a server's line. Where the renderer then has to
 * restart, optimize.c asks for it. NULL: no preset.
 */
void Optimize_SetPreset(void (*in_use)(int *preset, int *look, int *hdr), void (*change)(int preset, int was, int look));

/* the tests: the time of a frame, and what plays a demo and checks that it exists (NULL: the engine's) */
void Optimize_FrameAt(long long us);
void Optimize_TickAt(long long us);
void Optimize_SetHooks(void (*play)(const char *demo), int (*exists)(const char *demo));
/* the tests: the clock that the start, Optimize_Frame and Optimize_Tick read (NULL: Sys_Microseconds) */
void Optimize_SetClock(long long (*now)(void));

#endif
