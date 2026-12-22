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
 * a value a server wrote (FIX426) and the restart they ask for (FIX444):
 * the real video menu (videomenu.c and qmenu.c, included whole) on the real
 * cvars and command buffer, up to the lines Cvar_WriteVariables saves.
 * cl_keyboard.c is included too, for Alt + Return; the names that the
 * suite's stubs define are other ones here.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/menu/header/vidrules.h"
#define Char_Event gs_Char_Event
#define Key_Event gs_Key_Event
#define Key_KeynumToString gs_Key_KeynumToString
#define Key_ReadConsoleHistory gs_Key_ReadConsoleHistory
#define Key_WriteBindings gs_Key_WriteBindings
#define Key_WriteConsoleHistory gs_Key_WriteConsoleHistory
#define anykeydown gs_anykeydown
#define chat_buffer gs_chat_buffer
#define chat_bufferlen gs_chat_bufferlen
#define chat_team gs_chat_team
#define edit_line gs_edit_line
#define key_linepos gs_key_linepos
#define key_lines gs_key_lines
/* test_cbuf_lines.c (FIX487) includes cl_keyboard.c whole too, so what no stub defines is another one here as well */
#define Key_DefaultPadBinds gs_Key_DefaultPadBinds
#define Key_Init gs_Key_Init
#define Key_KeynumToString_Joy gs_Key_KeynumToString_Joy
#define Key_MarkAllUp gs_Key_MarkAllUp
#define Key_PadAutoBind gs_Key_PadAutoBind
#define Key_PadAutoBindPending gs_Key_PadAutoBindPending
#define Key_Shutdown gs_Key_Shutdown
#define M_Keydown gs_M_Keydown
#define chat_cursorpos gs_chat_cursorpos
#define history_line gs_history_line
#define keynames gs_keynames
#include "../../src/client/cl_keyboard.c"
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

void M_PushMenu(menuframework_s *m) { gs_menu = m; }
menuframework_s *M_GetActiveMenu(void) { return gs_menu; }
void M_SetArmed(int *flag, int on) { *flag = on; }
void M_Keydown(int key) { }
qboolean joy_altselector_pressed;
gamepad_labels_t joy_current_lbls;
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

static int
gs_row(const char *cvar)
{
	int i = 0;

	while (i < VidRules_GfxNum() - 1 && strcmp(VidRules_GfxRow(i)->cvar, cvar))
	{
		i++;
	}
	return i;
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
	Key_AddBindingText('g', "t_gs_apply");
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.5");
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);
	T_EQ_STR(gs_saved("r_md5"), GS_UNSAVED);

	Key_ClearForPlayer('g');
	gs_teardown();
}

/*
 * FIX444: the restart a preset asks for. The renderer that starts calls
 * VID_MenuInit (ri.Vid_MenuInit), and a restart setting written after that
 * is not what it runs.
 */
static void
gs_start(void)
{
	SZ_Clear(&cmd_text);
	VID_MenuInit();
}

/* every table cvar at preset p's value, the player's, and the renderer started with them */
static void
gs_running(int p)
{
	gs_setup();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *want = VidRules_GfxValue(p, i, 1);

		gs_set(false, VidRules_GfxRow(i)->cvar, want ? want : "1");
	}
	gs_start();
}

/* the vid_restart commands queued, and the queue emptied */
static int
gs_restarts(void)
{
	static char text[8192];
	const int n = Q_min(cmd_text.cursize, (int)sizeof(text) - 1);
	int found = 0;

	memcpy(text, cmd_text.data, n);
	text[n] = '\0';
	for (const char *at = text; (at = strstr(at, "vid_restart\n")) != NULL; at++)
	{
		found++;
	}
	SZ_Clear(&cmd_text);
	return found;
}

static void
gs_restore(void)
{
	M_Menu_Video_f();
	gs_item("preset actions...", true);
	gs_item("restore my settings", true);
}

/* one setting of the table is not the preset's, set before the renderer started: the preset asks for a restart when
   Metal takes that setting only at one, and is in force after it */
TEST(gfx_restart_only_for_a_setting_metal_takes_at_one)
{
	static const char *const at_restart[] = { "r_presentation", "r_md5", "r_retexturing" };

	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *cv = VidRules_GfxRow(i)->cvar;
			int want = 0;

			for (size_t k = 0; k < ARRLEN(at_restart); k++)
			{
				want |= !strcmp(cv, at_restart[k]);
			}
			/* two values that no preset has: the page's own item for r_anisotropic rounds them, down to 0 for one,
			   and asks for no restart either */
			for (int k = 0; k < 2 && VidRules_GfxValue(p, i, 1); k++)
			{
				gs_running(p);
				gs_set(false, cv, k ? "0.7" : "5");
				gs_start();
				gs_apply(p);
				T_EQ_INT(gs_restarts(), want);
				T_EQ_STR(Cvar_VariableString(cv), VidRules_GfxValue(p, i, 1));
			}
		}
	}
	gs_teardown();
}

/* the page's mode item: with a preset it asks for a restart only when it changed the mode, or when a slider's value
   waits for one, else as ever */
TEST(gfx_restart_of_the_mode_item)
{
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	gs_running(VIDGFX_QUALITY);
	Cvar_Set("r_mode", "4");
	gs_apply(VIDGFX_CUSTOM);
	T_EQ_INT(gs_restarts(), 1);

	gs_set(false, "r_metalfx_scale", "0.5");
	M_Menu_Video_f();
	Menu_SlideItem((gs_item("video mode", false), gs_menu), 1);
	Menu_SlideItem((gs_item("graphics preset", false), gs_menu), 1);
	gs_item("apply", true);
	T_CHECK(strcmp(Cvar_VariableString("r_mode"), "4") != 0);
	T_EQ_INT(gs_restarts(), 1);
	Cvar_Set("r_mode", "4");

	for (int waits = 2; waits >= 0; waits--)
	{
		gs_set(false, "r_metalfx_scale", "0.5");
		M_Menu_Video_f();
		if (waits == 2)
		{
			Menu_SlideItem((gs_item("brightness", false), gs_menu), 1);
		}
		else if (waits)
		{
			gs_item("renderer options...", true);
			Menu_SlideItem((gs_item("color intensity", false), gs_menu), 1);
		}
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_restarts(), waits > 0);
		gs_start();
	}
	gs_teardown();
}

/* r_mode typed after the renderer started: the mode item shows it, and the preset asks for the restart that it still
   waits for; the mode it runs, put back, asks for none */
TEST(gfx_restart_for_a_mode_typed_after_the_start)
{
	static const char *const typed[] = { "7", "4" };

	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	for (size_t k = 0; k < ARRLEN(typed); k++)
	{
		Cvar_Set("r_mode", "4");
		gs_running(VIDGFX_QUALITY);
		gs_set(false, "r_metalfx_scale", "0.5");
		gs_line(false, "set r_mode 7\n");
		gs_line(false, va("set r_mode %s\n", typed[k]));
		gs_apply(VIDGFX_QUALITY);
		T_EQ_STR(Cvar_VariableString("r_mode"), typed[k]);
		T_EQ_INT(gs_restarts(), !k);

		/* the restart is made */
		gs_start();
		gs_set(false, "r_metalfx_scale", "0.5");
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_restarts(), 0);
	}
	Cvar_Set("r_mode", "4");
	gs_teardown();
}

/* a restart setting that a server, or the player, wrote after the renderer started with another value: the preset
   that holds the same value, or "restore my settings", asks for the restart that was not made */
TEST(gfx_restart_for_a_value_the_renderer_does_not_run)
{
	for (int server = 0; server < 2; server++)
	{
		gs_running(VIDGFX_QUALITY);
		gs_set(false, "r_md5", "0");
		gs_set(false, "r_metalfx_scale", "0.5");
		gs_start();
		gs_set(server, "r_md5", "1");
		M_Menu_Video_f();
		gs_item("reset to default", true);   /* rebuilds the page: no start of the renderer */
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_restarts(), 1);
		T_EQ_STR(gs_saved("r_md5"), "1");

		/* the restart is made: the same again asks for none */
		gs_start();
		gs_set(false, "r_metalfx_scale", "0.5");
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_restarts(), 0);

		/* the player's own r_md5 1, brought back over a server's 1 while the renderer runs 0 */
		gs_running(VIDGFX_PERFORMANCE);
		gs_set(false, "r_md5", "1");
		gs_set(false, "r_hdr", "1");
		gs_apply(VIDGFX_BALANCED);
		gs_set(false, "r_md5", "0");
		gs_set(false, "r_presentation", "0");
		gs_set(false, "r_retexturing", "0");
		gs_start();
		gs_set(server, "r_md5", "1");
		gs_restore();
		T_EQ_INT(gs_restarts(), 1);
	}
	gs_teardown();
}

/* a server wrote every setting of the table before the first preset: nothing is the player's own, and the second
   preset does not keep the first one's values as such */
TEST(gfx_kept_settings_are_never_a_presets)
{
	char v[VIDGFX_VALUELEN];

	gs_setup();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		gs_set(true, VidRules_GfxRow(i)->cvar, "7");
	}
	gs_apply(VIDGFX_BALANCED);
	gs_apply(VIDGFX_PERFORMANCE);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		T_CHECK(!VidRules_GfxSavedValue(Cvar_VariableString(VIDGFX_SAVED_CVAR), i, v, sizeof(v)));
	}
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "preset=0");
	M_Menu_Video_f();
	gs_item("preset actions...", true);
	T_EQ_STR(gs_item("restore my settings", false)->statusbar, "none of yours kept: empties the save");
	gs_restore();
	T_CHECK(GfxInForce() == VIDGFX_PERFORMANCE);

	/* restored: the next preset keeps what is there as the player's, a preset's value too where none was kept,
	   and the one after it the same ones */
	gs_set(false, "r_hdr", "1");
	gs_apply(VIDGFX_BALANCED);
	gs_apply(VIDGFX_QUALITY);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "preset=2 r_presentation=0 r_metalfx=2 r_metalfx_scale=0.5 "
		"r_rt_denoiser=1 r_anisotropic=16 r_md5=0 r_retexturing=0 r_hdr=1");
	gs_restore();   /* its menu stays: the text it showed */
	T_EQ_STR(gs_item("restore my settings", false)->statusbar, "brings back your values from before");
	T_EQ_STR(gs_saved("r_hdr"), "1");
	T_EQ_STR(gs_saved("r_md5"), "0");
	gs_teardown();
}

/* the player's preset in force, one of its numbers written again by a server, spelled another way: "apply" makes it
   the player's again, also at the next start of the game */
TEST(gfx_apply_reclaims_a_respelled_value)
{
	static const char *const respelled[][2] = { { "r_metalfx_scale", "0.500" }, { "r_md5", "1.0" } };

	for (size_t k = 0; k < ARRLEN(respelled); k++)
	{
		const char *cv = respelled[k][0];

		gs_setup();
		gs_apply(VIDGFX_BALANCED);
		gs_start();
		gs_set(true, cv, respelled[k][1]);
		T_EQ_STR(gs_saved(cv), GS_UNSAVED);
		gs_apply(VIDGFX_CUSTOM);   /* the item still reads Balanced */
		T_EQ_STR(gs_saved(cv), VidRules_GfxValue(VIDGFX_BALANCED, gs_row(cv), 1));
	}

	/* an item of the page that the player moved in the same "apply" stands, and so does a server's other number */
	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	gs_set(true, "r_hdr", "0.0");
	M_Menu_Video_f();
	gs_set(true, "r_retexturing", "0");
	Menu_SlideItem((gs_item("aniso filtering", false), gs_menu), -1);
	gs_item("apply", true);
	T_EQ_STR(gs_saved("r_anisotropic"), "8");
	T_EQ_STR(gs_saved("r_retexturing"), GS_UNSAVED);
	T_EQ_STR(gs_saved("r_hdr"), "0");
	gs_teardown();
}

/* the player applied Balanced, set cv to a value of their own, and a server wrote the preset's number over it: the
   item reads Balanced again, and "apply" does not make the server's value the player's */
static void
gs_left(const char *cv, const char *own)
{
	const char *want = VidRules_GfxValue(VIDGFX_BALANCED, gs_row(cv), 1);

	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	gs_start();
	gs_set(false, cv, own);
	T_CHECK(GfxInForce() == VIDGFX_CUSTOM);
	gs_set(true, cv, want);
	gs_apply(VIDGFX_CUSTOM);
	T_EQ_INT(s_gfx_opened, VIDGFX_BALANCED);
	T_EQ_STR(gs_saved(cv), GS_UNSAVED);
}

TEST(gfx_apply_leaves_a_row_set_by_hand)
{
	gs_left("r_md5", "0");
	gs_left("r_presentation", "0");
	gs_left("r_hdr", "1");
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		gs_left(VidRules_GfxRow(i)->cvar, "0.25");
	}

	/* by the page's item, not a line */
	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	M_Menu_Video_f();
	Menu_SlideItem((gs_item("aniso filtering", false), gs_menu), -1);
	gs_item("apply", true);
	T_EQ_STR(gs_saved("r_anisotropic"), "8");
	gs_set(true, "r_anisotropic", "16");
	gs_apply(VIDGFX_CUSTOM);
	T_EQ_STR(gs_saved("r_anisotropic"), GS_UNSAVED);
	gs_teardown();
}

TEST(gfx_apply_leaves_every_row_set_by_hand)
{
	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	gs_start();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		gs_set(false, VidRules_GfxRow(i)->cvar, "0.25");
	}
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		gs_set(true, VidRules_GfxRow(i)->cvar, VidRules_GfxValue(VIDGFX_BALANCED, i, 1));
	}
	gs_apply(VIDGFX_CUSTOM);
	T_EQ_INT(s_gfx_opened, VIDGFX_BALANCED);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		T_EQ_STR(gs_saved(VidRules_GfxRow(i)->cvar), GS_UNSAVED);
	}
	gs_teardown();
}

/* the value before the first of a server's lines counts, not the one before its last */
TEST(gfx_apply_leaves_a_console_write)
{
	gs_left("r_metalfx_scale", "0.9");

	for (int own = 0; own < 2; own++)
	{
		gs_setup();
		gs_apply(VIDGFX_BALANCED);
		gs_set(false, "r_metalfx_scale", own ? "0.9" : "0.50");
		gs_set(true, "r_metalfx_scale", own ? "0.5" : "0.9");
		gs_set(true, "r_metalfx_scale", "0.3");
		gs_set(true, "r_metalfx_scale", "0.500");
		gs_apply(VIDGFX_CUSTOM);
		T_EQ_STR(gs_saved("r_metalfx_scale"), own ? GS_UNSAVED : "0.5");
	}

	/* the page's item between two of them: what the server replaced last is not the preset's number any more */
	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	gs_set(true, "r_anisotropic", "4");
	M_Menu_Video_f();
	Menu_SlideItem((gs_item("aniso filtering", false), gs_menu), 1);
	gs_item("apply", true);
	T_EQ_STR(Cvar_VariableString("r_anisotropic"), "8");
	gs_set(true, "r_anisotropic", "16");
	gs_apply(VIDGFX_CUSTOM);
	T_EQ_INT(s_gfx_opened, VIDGFX_BALANCED);
	T_EQ_STR(gs_saved("r_anisotropic"), GS_UNSAVED);
	gs_teardown();
}

/* only "preset=" and the one digit of a preset name one; the player can type any text there */
TEST(gfx_apply_reads_a_strict_preset_word)
{
	static const struct { const char *save; int names; } saves[] = {
		{ "preset=0", 0 }, { "preset=1", 1 }, { "preset=1 ", 1 }, { "preset=2 r_hdr=1", 2 },
		{ "preset=", -1 }, { "preset= 1", -1 }, { "preset= r_hdr=1", -1 }, { "preset=3", -1 }, { "preset=99", -1 },
		{ "preset=1x", -1 }, { "preset=01", -1 }, { "preset=-0", -1 }, { "preset=+1", -1 }, { "preset=.", -1 },
		{ "preset", -1 }, { "preset 1", -1 }, { "r_hdr=1 preset=1", -1 }, { "preset=18446744073709551617", -1 },
	};

	for (size_t k = 0; k < ARRLEN(saves); k++)
	{
		T_EQ_INT(GfxApplied(saves[k].save), saves[k].names);
		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			gs_running(p);
			Cvar_Set(VIDGFX_SAVED_CVAR, saves[k].save);
			gs_line(true, va("set r_anisotropic %s.0\n", VidRules_GfxValue(p, gs_row("r_anisotropic"), 1)));
			T_EQ_STR(gs_saved("r_anisotropic"), GS_UNSAVED);
			gs_apply(VIDGFX_CUSTOM);
			T_EQ_INT(s_gfx_opened, p);
			T_EQ_STR(gs_saved("r_anisotropic"),
				(saves[k].names == p) ? VidRules_GfxValue(p, gs_row("r_anisotropic"), 1) : GS_UNSAVED);
		}
	}
	gs_teardown();
}

/* a server wrote a whole preset, over no preset, over another one of the player's, or over the same one while a
   renderer runs that has no presets: "apply" takes none of it over */
TEST(gfx_apply_takes_no_preset_a_server_wrote)
{
	for (int own = 0; own < 3; own++)
	{
		gs_setup();
		if (own)
		{
			gs_apply((own == 1) ? VIDGFX_PERFORMANCE : VIDGFX_BALANCED);
		}
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *cv = VidRules_GfxRow(i)->cvar;

			gs_line(true, va("set %s 7\n", cv));
			gs_set(true, cv, VidRules_GfxValue(VIDGFX_BALANCED, i, 1));
		}
		Q_strlcpy(vid_loaded_renderer, (own == 2) ? "soft" : "metal", sizeof(vid_loaded_renderer));
		gs_apply(VIDGFX_CUSTOM);
		T_EQ_INT(s_gfx_opened, VIDGFX_BALANCED);
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			T_EQ_STR(gs_saved(VidRules_GfxRow(i)->cvar), GS_UNSAVED);
		}
	}
	gs_teardown();
}

/* the page of the preset's actions, its item name selected; what that queued */
static const char *
gs_action(const char *name)
{
	static char text[256];
	int n;

	M_Menu_Video_f();
	gs_item("preset actions...", true);
	SZ_Clear(&cmd_text);
	if (!strcmp(name, "import MD5 models"))
	{
		return NULL;
	}
	gs_item(name, true);
	gs_item(name, true);   /* "fit" starts at its second select */
	n = Q_min(cmd_text.cursize, (int)sizeof(text) - 1);
	memcpy(text, cmd_text.data, n);
	text[n] = '\0';
	SZ_Clear(&cmd_text);
	return text;
}

/* "fit to this Mac" puts the player's rank back after its run, and never a server's */
TEST(gfx_fit_writes_back_no_rank_of_a_server)
{
	gs_running(VIDGFX_BALANCED);
	Cvar_Get("optimize_rank", "rt", CVAR_ARCHIVE);
	gs_line(false, "set optimize_rank x\n");
	gs_set(false, "optimize_rank", "hdr");
	T_EQ_STR(gs_action("fit to this Mac"), "optimize run fitted\nset optimize_rank \"hdr\"\n");

	gs_set(true, "optimize_rank", "upscale");
	T_EQ_STR(gs_action("fit to this Mac"), "optimize run fitted\n");
	gs_line(false, "set optimize_rank rt\n");
	gs_teardown();
}

/* the import takes no path with a control character in it, wherever it is; a path without one it does */
TEST(gfx_import_refuses_a_control_character)
{
	static const char *const paths[] = { "\x01pak0.pak", "/a\nquit", "/a/pak0.pak\x1f", "/a\tb", "/\xc3\xa9/pak0.pak" };

	gs_running(VIDGFX_BALANCED);
	for (size_t k = 0; k < ARRLEN(paths); k++)
	{
		menucommon_s *item;

		gs_action("import MD5 models");
		Q_strlcpy(((menufield_s *)gs_item("re-release pak0.pak", false))->buffer, paths[k], sizeof(s_gfx_pak.buffer));
		item = gs_item("import MD5 models", true);
		if (k + 1 < ARRLEN(paths))
		{
			T_EQ_INT(cmd_text.cursize, 0);
			T_EQ_STR(item->statusbar, "type the re-release's pak0.pak path");
		}
		else
		{
			T_CHECK(cmd_text.cursize > 0);
		}
	}
	gs_teardown();
}

/* the greyed "restore my settings", picked all the same: it does nothing */
TEST(gfx_restore_greyed_does_nothing)
{
	gs_running(VIDGFX_BALANCED);
	M_Menu_Video_f();
	gs_item("preset actions...", true);
	T_CHECK(gs_item("restore my settings", false)->flags & QMF_GRAYED);
	/* a save made while the page is open: the item is greyed until the page is drawn anew */
	Cvar_Set(VIDGFX_SAVED_CVAR, "r_md5=0");
	gs_item("restore my settings", true);
	s_gfx_restore.generic.callback(&s_gfx_restore);   /* the item's own refusal, behind Menu_SelectItem's */
	T_EQ_INT(gs_restarts(), 0);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "r_md5=0");
	T_EQ_STR(Cvar_VariableString("r_md5"), "1");
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_teardown();
}

/* Alt + Return over a server's vid_fullscreen: the player's choice, and saved */
TEST(alt_return_over_a_server_value_is_saved)
{
	for (int on = 0; on < 2; on++)
	{
		gs_setup();
		gs_line(false, "set vid_fullscreen 7\n");
		gs_set(true, "vid_fullscreen", on ? "1" : "0");
		T_EQ_STR(gs_saved("vid_fullscreen"), GS_UNSAVED);
		gs_Key_Event(K_ALT, true, true);
		gs_Key_Event(K_ENTER, true, true);
		gs_Key_Event(K_ENTER, false, true);
		gs_Key_Event(K_ALT, false, true);
		T_EQ_STR(gs_saved("vid_fullscreen"), on ? "0" : "1");
		T_EQ_INT(gs_restarts(), 1);
	}
	gs_teardown();
}
