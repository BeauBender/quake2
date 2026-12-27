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
 * The performance display's rule, see header/perfdisplay.h.
 *
 * =======================================================================
 */

#include "../common/header/common.h"
#include "header/perfdisplay.h"

/* mirror: rm_hud_mode */
int
PerfDisplay_Index(float showfps, float hud)
{
	if (hud == 1.0f)
	{
		return VIDPERF_HUD;
	}
	/* as SCR_Framecounter (cl_screen.c) draws it: 1 the counter, from 2 up
	   the details; any other value draws nothing and reads as off */
	if (showfps == 1.0f)
	{
		return VIDPERF_FPS;
	}
	return (showfps >= 2) ? VIDPERF_DETAILS : VIDPERF_OFF;
}

const char *
PerfDisplay_Name(int index)
{
	static const char *const names[VIDPERF_COUNT] = { "off", "FPS", "FPS with details", "Metal HUD" };

	return (index < 0 || index >= VIDPERF_COUNT) ? NULL : names[index];
}

void
PerfDisplay_Values(int index, float *showfps, float *hud)
{
	static const float values[VIDPERF_COUNT][2] = {
		{ 0, 0 },	/* off */
		{ 1, 0 },	/* FPS */
		{ 3, 0 },	/* FPS with details: the frame rates and the frame times */
		{ 0, 1 }	/* Metal HUD */
	};

	if (index < 0 || index >= VIDPERF_COUNT)
	{
		index = VIDPERF_OFF;
	}
	*showfps = values[index][0];
	*hud = values[index][1];
}

perfmode_t
PerfDisplay_Mode(int index, const char *renderer)
{
	if (index < 0 || index >= VIDPERF_COUNT)
	{
		return (perfmode_t){ 0, "unknown value" };
	}
	if (index == VIDPERF_HUD && (!renderer || Q_stricmp(renderer, "metal") != 0))
	{
		return (perfmode_t){ 0, "ref_metal only" };
	}
	return (perfmode_t){ 1, NULL };
}

int
PerfDisplay_Next(int index, const char *renderer)
{
	if (index < 0 || index >= VIDPERF_COUNT)
	{
		index = VIDPERF_OFF;
	}
	for (int i = 1; i < VIDPERF_COUNT; i++)
	{
		const int next = (index + i) % VIDPERF_COUNT;

		if (PerfDisplay_Mode(next, renderer).enabled)
		{
			return next;
		}
	}
	return VIDPERF_OFF;
}
