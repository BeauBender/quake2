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
 * The defaults and flags of the optimizer's cvars that both optimize.c and
 * the video menu (videomenu.c, OptMenu_Init) register.
 *
 * =======================================================================
 */

#ifndef CL_MENU_OPTIMIZE_H
#define CL_MENU_OPTIMIZE_H

#define OPTIMIZE_RANK_DEFAULT "rt resolution hdr upscale denoise presentation"
#define OPTIMIZE_RANK_FLAGS CVAR_ARCHIVE
#define OPTIMIZE_TARGET_DEFAULT "60"
#define OPTIMIZE_TARGET_FLAGS CVAR_ARCHIVE
/* the client's: the console may not set it */
#define OPTIMIZE_STATE_DEFAULT "0"
#define OPTIMIZE_STATE_FLAGS CVAR_NOSET

#endif
