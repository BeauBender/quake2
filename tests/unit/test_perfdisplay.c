/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The performance display's rule (TASK334, src/client/perfdisplay.c).
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/common/header/common.h"
#include "test.h"
#include "../../src/client/header/perfdisplay.h"

#define NREFS 5
static const char *refs[NREFS] = { "metal", "gl1", "gl3", "soft", "mylib" };

/* TASK334: the performance display's values read from the two cvars and written back */
TEST(perfdisplay_index)
{
	T_EQ_INT(PerfDisplay_Index(0, 0), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Index(0.5f, 0), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Index(-1, 0), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Index(NAN, 0), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Index(1, 0), VIDPERF_FPS);
	/* what SCR_Framecounter draws: between 1 and 2 nothing, so off; from 2 up, infinity
	   included, the details */
	T_EQ_INT(PerfDisplay_Index(1.5f, 0), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Index(1.999f, 0), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Index(2, 0), VIDPERF_DETAILS);
	T_EQ_INT(PerfDisplay_Index(3, 0), VIDPERF_DETAILS);
	T_EQ_INT(PerfDisplay_Index(INFINITY, 0), VIDPERF_DETAILS);
	T_EQ_INT(PerfDisplay_Index(-INFINITY, 0), VIDPERF_OFF);

	/* metal_hud 1 is the HUD whatever cl_showfps holds; any other value is off, as rm_main.c reads it */
	T_EQ_INT(PerfDisplay_Index(0, 1), VIDPERF_HUD);
	T_EQ_INT(PerfDisplay_Index(3, 1), VIDPERF_HUD);
	T_EQ_INT(PerfDisplay_Index(1, 2), VIDPERF_FPS);
	T_EQ_INT(PerfDisplay_Index(0, 0.5f), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Index(0, NAN), VIDPERF_OFF);
}

TEST(perfdisplay_values_round_trip)
{
	static const float want[VIDPERF_COUNT][2] = { { 0, 0 }, { 1, 0 }, { 3, 0 }, { 0, 1 } };
	float fps, hud;

	for (int i = 0; i < VIDPERF_COUNT; i++)
	{
		fps = hud = -7;
		PerfDisplay_Values(i, &fps, &hud);
		T_EQ_FLT(fps, want[i][0]);
		T_EQ_FLT(hud, want[i][1]);
		/* what is written reads back as the value chosen */
		T_EQ_INT(PerfDisplay_Index(fps, hud), i);
	}

	/* out of range is off */
	fps = hud = -7;
	PerfDisplay_Values(VIDPERF_COUNT, &fps, &hud);
	T_EQ_FLT(fps, 0);
	T_EQ_FLT(hud, 0);
	fps = hud = -7;
	PerfDisplay_Values(-1, &fps, &hud);
	T_EQ_FLT(fps, 0);
	T_EQ_FLT(hud, 0);
}

TEST(perfdisplay_names)
{
	T_EQ_STR(PerfDisplay_Name(VIDPERF_OFF), "off");
	T_EQ_STR(PerfDisplay_Name(VIDPERF_FPS), "FPS");
	T_EQ_STR(PerfDisplay_Name(VIDPERF_DETAILS), "FPS with details");
	T_EQ_STR(PerfDisplay_Name(VIDPERF_HUD), "Metal HUD");
	T_CHECK(PerfDisplay_Name(VIDPERF_COUNT) == NULL);
	T_CHECK(PerfDisplay_Name(-1) == NULL);
}

TEST(perfdisplay_mode_availability)
{
	for (int r = 0; r < NREFS; r++)
	{
		const int metal = !strcmp(refs[r], "metal");

		for (int i = 0; i < VIDPERF_HUD; i++)
		{
			T_EQ_INT(PerfDisplay_Mode(i, refs[r]).enabled, 1);
		}
		T_EQ_INT(PerfDisplay_Mode(VIDPERF_HUD, refs[r]).enabled, metal);
		if (!metal)
		{
			T_EQ_STR(PerfDisplay_Mode(VIDPERF_HUD, refs[r]).text, "ref_metal only");
		}
	}
	T_EQ_INT(PerfDisplay_Mode(VIDPERF_HUD, NULL).enabled, 0);
	T_EQ_INT(PerfDisplay_Mode(VIDPERF_COUNT, "metal").enabled, 0);
	T_EQ_INT(PerfDisplay_Mode(-1, "metal").enabled, 0);
}

TEST(perfdisplay_next_cycles_rule)
{
	/* metal: every value, in order, then back to off */
	T_EQ_INT(PerfDisplay_Next(VIDPERF_OFF, "metal"), VIDPERF_FPS);
	T_EQ_INT(PerfDisplay_Next(VIDPERF_FPS, "metal"), VIDPERF_DETAILS);
	T_EQ_INT(PerfDisplay_Next(VIDPERF_DETAILS, "metal"), VIDPERF_HUD);
	T_EQ_INT(PerfDisplay_Next(VIDPERF_HUD, "metal"), VIDPERF_OFF);

	/* another renderer skips the HUD, and leaves it for off when it is set */
	T_EQ_INT(PerfDisplay_Next(VIDPERF_DETAILS, "gl3"), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Next(VIDPERF_HUD, "gl3"), VIDPERF_OFF);
	T_EQ_INT(PerfDisplay_Next(VIDPERF_OFF, "soft"), VIDPERF_FPS);

	/* out of range steps from off */
	T_EQ_INT(PerfDisplay_Next(-1, "metal"), VIDPERF_FPS);
	T_EQ_INT(PerfDisplay_Next(VIDPERF_COUNT, "gl1"), VIDPERF_FPS);
}
