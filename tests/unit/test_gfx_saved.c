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
 * TASK354: vid_preset_saved, the player's values from before a graphics
 * preset, with the real cvar.c. The line config.cfg holds creates the cvar
 * with no flags; M_Init's registration archives it, so the next quit
 * writes it again. A server line may not set it (cvar_playeronly), or a
 * server's numbers would come back as the player's on "restore".
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "../../src/client/menu/header/vidrules.h"

extern sizebuf_t cmd_text;     /* src/common/cmdparser.c */

static char gs_buf[4096];

static void
gs_write(void)
{
	char path[512];
	FILE *f;
	size_t n;

	snprintf(path, sizeof(path), "%s/gfxsaved.cfg", t_tmpdir());
	unlink(path);
	Cvar_WriteVariables(path);
	f = fopen(path, "r");
	T_REQUIRE(f != NULL);
	n = fread(gs_buf, 1, sizeof(gs_buf) - 1, f);
	gs_buf[n] = '\0';
	fclose(f);
	unlink(path);
}

/* config.cfg's line, then the cvar registered as M_Init does: written again */
TEST(gfx_saved_survives_a_restart)
{
	SZ_Clear(&cmd_text);
	Cbuf_AddText("set " VIDGFX_SAVED_CVAR " \"r_hdr=0 r_md5=0\"\n");
	Cbuf_Execute();
	Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
	gs_write();
	T_CHECK(strstr(gs_buf, "set " VIDGFX_SAVED_CVAR " \"r_hdr=0 r_md5=0\"\n") != NULL);
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
}

/* a server's line may not write the save */
TEST(gfx_saved_refused_from_server)
{
	SZ_Clear(&cmd_text);
	Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	t_console_reset();
	Cbuf_AddServerText("set " VIDGFX_SAVED_CVAR " \"r_metalfx_scale=0.25\"\n");
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "");
	T_CONSOLE_HAS(VIDGFX_SAVED_CVAR " may not be set by the server.");
	SZ_Clear(&cmd_text);
}
