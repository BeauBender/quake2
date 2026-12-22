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
 * The file also holds the s_sdldriver tests (FIX408), and the presets over
 * a value a server wrote (FIX426): the real video menu (videomenu.c and
 * qmenu.c, included whole) on the real cvars and command buffer, up to the
 * lines Cvar_WriteVariables saves.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/menu/header/vidrules.h"
#include "../../src/client/menu/qmenu.c"
#include "../../src/client/menu/videomenu.c"

extern sizebuf_t cmd_text;     /* src/common/cmdparser.c */

static char gs_buf[65536];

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
	gs_buf[0] = '\n';   /* every line starts after one */
	n = fread(gs_buf + 1, 1, sizeof(gs_buf) - 2, f);
	gs_buf[n + 1] = '\0';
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

/*
 * FIX408: s_sdldriver picks SDL's audio driver at every audio init, and
 * "disk" writes an unbounded sdlaudio.raw in the working directory, so a
 * server's line may not set it. The engine has no seta, sets or cycle; the
 * ways a line writes a cvar are set (three or four arguments, flag a or
 * s), the bare name with a value and toggle with values. Each line runs
 * alone, from a reset console, and must leave the value and print the
 * refusal. The player's may (below).
 */
static void
sdldriver_server_line(const char *line)
{
	SZ_Clear(&cmd_text);
	Cvar_Get("s_sdldriver", "auto", CVAR_ARCHIVE);
	Cvar_Set("s_sdldriver", "auto");
	t_console_reset();
	Cbuf_AddServerText(line);
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("s_sdldriver"), "auto");
	T_CONSOLE_HAS("s_sdldriver may not be set by the server.");
	SZ_Clear(&cmd_text);
}

TEST(sdldriver_refused_from_server)
{
	sdldriver_server_line("set s_sdldriver disk\n");
	sdldriver_server_line("set s_sdldriver disk a\n");
	sdldriver_server_line("set s_sdldriver disk s\n");
	sdldriver_server_line("s_sdldriver disk\n");
	sdldriver_server_line("toggle s_sdldriver auto disk\n");
}

TEST(sdldriver_player_can_set)
{
	SZ_Clear(&cmd_text);
	Cvar_Get("s_sdldriver", "auto", CVAR_ARCHIVE);
	Cbuf_AddText("set s_sdldriver disk\n");
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("s_sdldriver"), "disk");
	Cvar_Set("s_sdldriver", "auto");
	SZ_Clear(&cmd_text);
}

/*
 * FIX426: a preset the player applies, or their own settings brought back,
 * over a value a server wrote. What menu.c and vid.c give the video menu is
 * stubbed here: a stack of one menu, no text field, every renderer there.
 */
static menuframework_s *gs_menu;
cvar_t *vid_fullscreen;
qboolean keydown[K_LAST];

void M_PushMenu(menuframework_s *m) { gs_menu = m; }
menuframework_s *M_GetActiveMenu(void) { return gs_menu; }
void M_SetArmed(int *flag, int on) { *flag = on; }
void Default_MenuDraw(menuframework_s *m) { }
const char *Default_MenuKey(menuframework_s *m, int key) { return NULL; }
void M_Menu_UpscaleTextures_f(void) { }
void IN_GetClipboardText(char *out, size_t n) { out[0] = '\0'; }
int IN_SetClipboardText(const char *s) { return 0; }
qboolean VID_HasRenderer(const char *renderer) { return true; }

static void
gs_line(qboolean server, const char *text)
{
	SZ_Clear(&cmd_text);
	if (server)
	{
		Cbuf_AddServerText(text);
	}
	else
	{
		Cbuf_AddText(text);
	}
	Cbuf_Execute();
	SZ_Clear(&cmd_text);
}

static void
gs_set(qboolean server, const char *cvar, const char *value)
{
	char line[128];

	snprintf(line, sizeof(line), "set %s %s\n", cvar, value);
	gs_line(server, line);
	T_EQ_STR(Cvar_VariableString(cvar), value);
	T_EQ_INT(Cvar_ServerWrote(cvar), server);
}

#define GS_UNSAVED "(not saved)"

/* the value the configuration written now sets cvar to */
static const char *
gs_saved(const char *cvar)
{
	static char value[64];
	char line[64];
	const char *at;

	gs_write();
	snprintf(line, sizeof(line), "\nset %s \"", cvar);
	at = strstr(gs_buf, line);
	if (!at)
	{
		return GS_UNSAVED;
	}
	snprintf(value, sizeof(value), "%.*s", (int)strcspn(at + strlen(line), "\""), at + strlen(line));
	return value;
}

/* the table's cvars archived, as the renderer registers them, and the player's: the values are no preset's */
static void
gs_setup(void)
{
	stub_client_cvars();
	Q_strlcpy(vid_loaded_renderer, "metal", sizeof(vid_loaded_renderer));
	vid_fullscreen = Cvar_Get("vid_fullscreen", "0", CVAR_ARCHIVE);
	Cvar_Get("r_rt_available", "1", 0);
	Cvar_Set("r_rt_available", "1");
	Cvar_Get("r_metalfx_modes", "15", 0);
	Cvar_Set("r_metalfx_modes", "15");
	Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cv = VidRules_GfxRow(i)->cvar;

		Cvar_Get(cv, "0", CVAR_ARCHIVE);
		gs_line(false, va("set %s 9\n", cv));   /* another value first: the player's whoever had it */
		gs_set(false, cv, !strcmp(cv, "r_hdr") ? "1" : "0");
	}
}

static void
gs_teardown(void)
{
	vid_loaded_renderer[0] = '\0';
	gs_menu = NULL;
	SZ_Clear(&cmd_text);
}

/* the cursor on the item of the menu shown, and Enter unless it is a list to move */
static menucommon_s *
gs_item(const char *name, qboolean select)
{
	for (int i = 0; i < gs_menu->nitems; i++)
	{
		menucommon_s *c = gs_menu->items[i];

		if (c->name && !strcmp(c->name, name))
		{
			gs_menu->cursor = i;
			if (select)
			{
				Menu_SelectItem(gs_menu);
			}
			return c;
		}
	}
	T_CHECK(!"the menu has the item");
	return NULL;
}

/* the video menu opened, preset p chosen and "apply" selected; p VIDGFX_CUSTOM leaves the item as it opened */
static void
gs_apply(int p)
{
	menulist_s *l;

	M_Menu_Video_f();
	l = (menulist_s *)gs_item("graphics preset", false);
	T_REQUIRE(l != NULL);
	for (int n = 0; p != VIDGFX_CUSTOM && l->curvalue != p && n < 8; n++)
	{
		Menu_SlideItem(gs_menu, (l->curvalue > p) ? -1 : 1);
	}
	T_CHECK(p == VIDGFX_CUSTOM || l->curvalue == p);
	gs_item("apply", true);
}

/* every preset over every cvar of the table a server wrote, with another value than the preset's and with the
   preset's own: the configuration holds the preset's value; a cvar the preset leaves alone stays the server's */
TEST(gfx_preset_over_a_server_value_is_saved)
{
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *cv = VidRules_GfxRow(i)->cvar;
			const char *want = VidRules_GfxValue(p, i, 1);

			gs_setup();
			gs_set(true, cv, "7");
			T_EQ_STR(gs_saved(cv), GS_UNSAVED);
			gs_apply(p);
			T_EQ_STR(gs_saved(cv), want ? want : GS_UNSAVED);

			if (want)
			{
				gs_setup();
				gs_set(false, cv, "7");
				gs_set(true, cv, want);
				T_EQ_STR(gs_saved(cv), GS_UNSAVED);
				gs_apply(p);
				T_EQ_STR(gs_saved(cv), want);
			}
		}
	}
	gs_teardown();
}

/* "restore my settings" after a server wrote over the preset: the player's own value, theirs again and saved */
TEST(gfx_restore_over_a_server_value_is_saved)
{
	gs_setup();
	gs_set(false, "r_metalfx_scale", "0.66");
	gs_set(false, "r_retexturing", "1");
	gs_apply(VIDGFX_PERFORMANCE);
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_set(true, "r_retexturing", "1");   /* the player's own value, written by the server */

	M_Menu_Video_f();
	gs_item("preset actions...", true);
	gs_item("restore my settings", true);
	T_EQ_STR(gs_saved("r_metalfx_scale"), "0.66");
	T_EQ_STR(gs_saved("r_retexturing"), "1");
	gs_teardown();
}

/* What a server can bring about without the player: a line of its own, or one it bound to a key, that opens the
   menu and even selects in it. Commands stand in for menu_video and for a line that would reach the menu. */
static void GsOpen_f(void) { M_Menu_Video_f(); }
static void GsApply_f(void) { gs_apply(VIDGFX_PERFORMANCE); }
static void GsBind_f(void) { Key_SetBinding('g', "t_gs_apply"); }

TEST(gfx_preset_from_server_text_is_not_saved)
{
	if (!Cmd_Exists("t_gs_apply"))
	{
		Cmd_AddCommand("t_gs_open", GsOpen_f);
		Cmd_AddCommand("t_gs_apply", GsApply_f);
		Cmd_AddCommand("t_gs_bind", GsBind_f);
	}

	/* the menu the server opened, then the player's "apply" with no preset chosen: nothing changes hands */
	gs_setup();
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_line(true, "t_gs_open\n");
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);
	gs_item("apply", true);
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);

	/* the apply inside the server's line, over another value and over the preset's own */
	gs_setup();
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_set(false, "r_md5", "1");
	gs_set(true, "r_md5", "0");
	gs_line(true, "t_gs_apply\n");
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.5");   /* it ran */
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);
	T_EQ_STR(gs_saved("r_md5"), GS_UNSAVED);

	/* the same by a key the server bound and the player pressed */
	gs_setup();
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_set(false, "r_md5", "1");
	gs_set(true, "r_md5", "0");
	gs_line(true, "t_gs_bind\n");
	T_CHECK(Key_BindingIsServer('g'));
	Key_AddBindingText('g', "t_gs_apply\n");
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.5");
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);
	T_EQ_STR(gs_saved("r_md5"), GS_UNSAVED);

	Key_ClearForPlayer('g');
	gs_teardown();
}
