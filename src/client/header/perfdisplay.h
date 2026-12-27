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
 * The performance display's rule: pure, no cvar or renderer state. Client
 * level, so that cl_screen.c and the video menu share it without the menu's
 * rules header (TASK343).
 *
 * =======================================================================
 */

#ifndef CL_PERFDISPLAY_H
#define CL_PERFDISPLAY_H

/*
 * The performance display (TASK334, moved out of the menu's rules header by TASK343): one item of the video menu and the
 * command perfdisplay_next, over two cvars that keep their own meaning:
 * cl_showfps (0 to 3, the frame counter cl_screen.c draws) and metal_hud
 * (1 shows Apple's Metal performance HUD on ref_metal's layer, any other
 * value is off, as rm_main.c reads it). The item's four values: off
 * (cl_showfps 0, metal_hud 0), FPS (1, 0), FPS with details (3, 0) and
 * Metal HUD (0, 1). Choosing a value that can be chosen writes both
 * cvars, so the item shows what they hold, read as drawn: metal_hud 1
 * reads as Metal HUD whatever cl_showfps is, else cl_showfps 1 as FPS,
 * from 2 up as FPS with details, and any other value, which
 * SCR_Framecounter draws nothing for (1.5, say), as off. The one
 * exception: off ref_metal the item may rest on the greyed Metal HUD,
 * which writes nothing, while the cvars still hold the value before it;
 * it stays there so its status bar shows why, and the next value or the
 * menu's next opening reads the cvars again.
 */
typedef struct
{
	int enabled;
	/* the reason when greyed, NULL when not; one line */
	const char *text;
} perfmode_t;

#define VIDPERF_OFF 0
#define VIDPERF_FPS 1
#define VIDPERF_DETAILS 2
#define VIDPERF_HUD 3
#define VIDPERF_COUNT 4

int PerfDisplay_Index(float showfps, float hud);   /* metal_hud as rm_hud_mode reads it */
/* the name of value index as the menu and perfdisplay_next show it, NULL out of range */
const char *PerfDisplay_Name(int index);
/* the cvars of value index; an index out of range is off */
void PerfDisplay_Values(int index, float *showfps, float *hud);
/* whether value index can be chosen under renderer, and the reason when
   not: the Metal HUD is ref_metal's only; an index out of range is greyed */
perfmode_t PerfDisplay_Mode(int index, const char *renderer);
/* the value after index that can be chosen, in the order of the values,
   back to off after the last; an index out of range steps from off */
int PerfDisplay_Next(int index, const char *renderer);

#endif
