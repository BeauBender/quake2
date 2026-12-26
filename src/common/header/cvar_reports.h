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
 * The cvars in which the renderer reports: it writes them by itself, and
 * no player sets them. A cvar that a renderer writes to report goes in
 * here, with an answer for each of the two that ask (TASK381):
 *
 *   server  a server's line may not write it. The refusal itself is
 *           cvar_playeronly in cvar.c, which has to say the same;
 *   still   a new value changes nothing in the picture, so the view behind
 *           an open menu stands still (V_SettingsSum, cl_view.c). Without
 *           it each new value draws the scene again: one that is written
 *           in every frame makes a menu as slow as the game.
 *
 * tests/unit/test_menu_hold.c holds both answers against what the engine
 * does, and tests/check-call-sites.sh refuses a cvar that the Metal
 * renderer writes and that is neither here nor a setting it corrects.
 *
 * =======================================================================
 */

#ifndef CO_CVAR_REPORTS_H
#define CO_CVAR_REPORTS_H

typedef struct
{
	const char *name;
	int server;
	int still;
} cvar_report_t;

static const cvar_report_t cvar_reports[] = {
	/* name, server, still */
	{ "r_metalfx_modes", 1, 0 },
	{ "r_rt_available", 1, 0 },
	{ "r_gpu", 1, 0 },
	{ "r_hdr_headroom", 1, 0 },
	{ "r_rt_sun_sky", 0, 0 },
	{ "metal_view_size", 0, 1 },
	{ "metal_presented", 0, 1 },
	{ "metal_gpu_busy", 0, 1 },
	{ "metal_rt_cost", 0, 1 },
};

#endif /* CO_CVAR_REPORTS_H */
