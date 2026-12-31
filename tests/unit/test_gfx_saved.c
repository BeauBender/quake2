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
 * suite's stubs define are other ones here. TASK335 slice D is here for the
 * same menu: how each video setting applies, under each renderer
 * (vidapply_*). Slice E: "apply" tries a renderer, a mode or fullscreen
 * and asks (try_*). Slice F: a graphics preset is in force as its page is
 * left (gfxleave_*).
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/upscale.h"
#include "../../src/client/menu/header/optimize.h"
#include "../../src/client/menu/header/vidrules.h"
#include "../../src/client/refresh/metal/common/rm_fx_fallback.h"
#include "../../src/client/refresh/metal/common/rm_pres_table.h"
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
/* The pages are on a stack of this file's own, or, while a test of test_menu_saved.c has stub_real_menus set, on the
   one of menu.c, which that file includes whole (FIX443). */
#define M_ForceMenuOff gs_force_off
#define M_GetActiveMenu gs_active
#define M_LeaveMenus gs_leave_menus
#define M_PushMenu gs_push
#define M_ShowMessage gs_show
#define M_BoxOpen gs_box
qboolean stub_real_menus;
void gs_force_off(void);
void gs_leave_menus(void);
menuframework_s *gs_active(void);
void gs_push(menuframework_s *m);
void gs_show(const char *text);
qboolean gs_box(void) { return false; }
#include "../../src/client/menu/videomenu.c"
#undef M_ForceMenuOff
#undef M_GetActiveMenu
#undef M_LeaveMenus
#undef M_PushMenu
#undef M_ShowMessage
#undef M_BoxOpen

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
	VID_MenuHoldScreen(true);	/* as CL_WriteConfiguration */
	t_write_variables(path);
	VID_MenuHoldScreen(false);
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
 * over a value a server wrote. What vid.c gives the video menu is stubbed
 * here, and so is the stack of pages of menu.c, but for test_menu_saved.c,
 * which has the whole of that file: no text field, every renderer there.
 */
static menuframework_s *gs_menu, *gs_under[8];	/* the page on top, and those under it */
static int gs_depth;
cvar_t *vid_fullscreen;

static void
gs_close(menuframework_s *m)
{
	if (m->close)
	{
		m->close(m);
	}
}

static void
gs_pop(void)
{
	menuframework_s *m = gs_menu;

	gs_close(m);
	gs_menu = gs_depth ? gs_under[--gs_depth] : NULL;
}

/* menu.c's: the page on top is closed, one under others is on top again, and any other one is opened */
void
gs_push(menuframework_s *m)
{
	int i = 0;

	if (stub_real_menus)
	{
		M_PushMenu(m);
		return;
	}
	if (m == gs_menu)
	{
		gs_pop();
		return;
	}
	while (i < gs_depth && gs_under[i] != m)
	{
		i++;
	}
	while (i < gs_depth)
	{
		gs_pop();
	}
	if (m != gs_menu && gs_menu && gs_depth < (int)ARRLEN(gs_under))
	{
		gs_under[gs_depth++] = gs_menu;
	}
	gs_menu = m;
}

void
gs_force_off(void)
{
	if (stub_real_menus)
	{
		M_ForceMenuOff();
		return;
	}
	for (int i = gs_depth; gs_menu && i >= 0; i--)
	{
		gs_close((i == gs_depth) ? gs_menu : gs_under[i]);
	}
	gs_menu = NULL;
	gs_depth = 0;
}

void
gs_leave_menus(void)
{
	if (stub_real_menus)
	{
		M_LeaveMenus();
		return;
	}
	gs_force_off();
}

static char gs_said[256];	/* the last message box */

void
gs_show(const char *text)
{
	Q_strlcpy(gs_said, text, sizeof(gs_said));
	if (stub_real_menus)
	{
		M_ShowMessage(text);
	}
}

menuframework_s *gs_active(void) { return stub_real_menus ? M_GetActiveMenu() : gs_menu; }
void M_Keydown(int key) { }   /* cl_keyboard.c's above */
qboolean joy_altselector_pressed;
qboolean touch_in_use;
gamepad_labels_t joy_current_lbls;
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
	T_EQ_INT(Cvar_ServerWrote(cvar), server ? TEXT_SERVER : TEXT_PLAYER);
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

/* the frame, the GPU and its measured speed, of these tests: there the three presets are three looks, Stock and two sizes
   of Enhanced below the full one (at a speed of 1 Quality is Enhanced at full size, FIX536) */
#define GS_W VIDGFX_REF_W
#define GS_H VIDGFX_REF_H
#define GS_GPU "11 Apple M6"
#define GS_SPEED 0.94
#define GS_TEXT1(x) #x
#define GS_TEXT(x) GS_TEXT1(x)
/* the same speed as vid_gpu_speed holds it: a test that runs alone finds it too */
#define GS_SPEED_TEXT GS_TEXT(GS_SPEED) " " VIDGFX_SPEED_MARK " " GS_GPU

/* what preset p sets in row i on it */
static const char *
gs_value(int p, int i)
{
	return VidRules_GfxValue(VidRules_GfxFit(p, GS_SPEED, 1, GS_W, GS_H, 1, VIDMFX_ALL), i, VIDMFX_ALL, 0);
}

/* the first word of the save for it */
static const char *
gs_word(int p)
{
	static char word[VIDGFX_WORDLEN];

	T_REQUIRE(VidRules_GfxWord(p, VidRules_GfxFit(p, GS_SPEED, 1, GS_W, GS_H, 1, VIDMFX_ALL), 0, word, sizeof(word)));
	return word;
}

static int
gs_now(void)
{
	int look;

	return GfxInForce(&look);
}

/* the table's cvars archived, as the renderer registers them, and the player's: the values are no preset's */
static void
gs_setup(void)
{
	stub_client_cvars();
	Cvar_Get(VIDGFX_SPEED_CVAR, "", CVAR_ARCHIVE);
	Cvar_Set(VIDGFX_SPEED_CVAR, GS_SPEED_TEXT);
	viddef.width = GS_W;
	viddef.height = GS_H;
	Cvar_Get("r_gpu", GS_GPU, 0);
	Cvar_Set("r_gpu", GS_GPU);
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
	gs_depth = 0;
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
				ApplyRule();	/* as PageKey does */
				Menu_SelectItem(gs_menu);
			}
			return c;
		}
	}
	T_CHECK(!"the menu has the item");
	return NULL;
}

/* the doors of the video page */
#define GS_ADV "advanced..."
#define GS_HDR "HDR..."
#define GS_MFX "MetalFX..."
#define GS_RT "ray tracing..."	/* no page of its own under a library of the player's */
#define GS_TEXTURES "fine textures..."

/* TASK387: from the video page to "Textures and models", the cursor on the anisotropy, and back: the row of a preset that
   takes a change at once */
static void
gs_aniso(void)
{
	gs_item(GS_TEXTURES, true);
	gs_item("anisotropy", false);
}

static void
gs_aniso_step(int dir)
{
	gs_aniso();
	T_CHECK(Menu_SlideItem(gs_menu, dir));
	gs_pop();
	T_CHECK(gs_menu == &s_video_menu);
}

/* "apply"; where it is grey, for nothing waits, the page is left */
static void
gs_press_apply(void)
{
	if (gs_item("apply", true) && gs_menu == &s_video_menu && (s_apply_action.generic.flags & QMF_GRAYED))
	{
		gs_force_off();
	}
}

/* the video menu opened, if it is not on top, preset p chosen and "apply" selected; p VIDGFX_CUSTOM leaves the item as
   it opened */
static void
gs_apply(int p)
{
	menulist_s *l;

	if (gs_menu != &s_video_menu)
	{
		M_Menu_Video_f();
	}
	l = (menulist_s *)gs_item("graphics preset", false);
	T_REQUIRE(l != NULL);
	for (int n = 0; p != VIDGFX_CUSTOM && l->curvalue != p && n < 8; n++)
	{
		Menu_SlideItem(gs_menu, (l->curvalue > p) ? -1 : 1);
	}
	T_CHECK(p == VIDGFX_CUSTOM || l->curvalue == p);
	gs_press_apply();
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
			const char *want = gs_value(p, i);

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

/* "go back to" after a server wrote over the preset: the player's own value, theirs again and saved */
TEST(gfx_restore_over_a_server_value_is_saved)
{
	gs_setup();
	gs_set(false, "r_metalfx_scale", "0.66");
	gs_set(false, "r_retexturing", "0");
	gs_apply(VIDGFX_PERFORMANCE);
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_set(true, "r_retexturing", "0");   /* the player's own value, written by the server */

	M_Menu_Video_f();
	gs_item("go back to", true);
	T_EQ_STR(gs_saved("r_metalfx_scale"), "1");
	T_EQ_STR(gs_saved("r_retexturing"), "1");
	gs_item("go back to", true);
	T_EQ_STR(gs_saved("r_metalfx_scale"), "0.66");
	T_EQ_STR(gs_saved("r_retexturing"), "0");
	gs_teardown();
}

/* What a server can bring about without the player: a line of its own, or one it bound to a key, that opens the
   menu and even selects in it. Commands stand in for menu_video and for a line that would reach the menu. */
static void GsOpen_f(void) { M_Menu_Video_f(); }
static void GsApply_f(void) { gs_apply(VIDGFX_PERFORMANCE); }
static void GsBind_f(void) { Key_SetBinding('g', "t_gs_apply"); }

static void GsClose_f(void) { gs_force_off(); }
static void GsDrop_f(void) { Cbuf_ResetSource(); gs_force_off(); }
/* as sdl3.c does with a quit */
static void GsQuit_f(void) { const cbufline_t line = Cbuf_BeginKey(); gs_force_off(); Cbuf_EndKey(line); }
static const char *gs_begins;	/* what the renderer puts in r_anisotropic as that frame begins */
static void
GsDraw_f(void)
{
	if (gs_begins)
	{
		Cvar_SetByRenderer("r_anisotropic", gs_begins);
	}
	gs_menu->draw(gs_menu);
}
static void GsActions_f(void) { gs_item(GS_MFX, true); }

static void
gs_commands(void)
{
	if (!Cmd_Exists("t_gs_apply"))
	{
		Cmd_AddCommand("t_gs_open", GsOpen_f);
		Cmd_AddCommand("t_gs_apply", GsApply_f);
		Cmd_AddCommand("t_gs_bind", GsBind_f);
		Cmd_AddCommand("t_gs_close", GsClose_f);
		Cmd_AddCommand("t_gs_drop", GsDrop_f);
		Cmd_AddCommand("t_gs_quit", GsQuit_f);
		Cmd_AddCommand("t_gs_draw", GsDraw_f);
		Cmd_AddCommand("t_gs_actions", GsActions_f);
	}
}

TEST(gfx_preset_from_server_text_is_not_saved)
{
	gs_commands();

	/* the menu the server opened, then the player's "apply" with no preset chosen: nothing changes hands */
	gs_setup();
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_line(true, "t_gs_open\n");
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);
	gs_item("apply", true);
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);

	/* the apply inside the server's line, over another value and over the preset's own: nothing is written */
	gs_setup();
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_set(false, "r_md5", "1");
	gs_set(true, "r_md5", "0");
	gs_line(true, "t_gs_apply\n");
	T_CHECK(gs_menu == NULL);   /* it ran */
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.3");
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
	T_CHECK(gs_menu == NULL);
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.3");
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);
	T_EQ_STR(gs_saved("r_md5"), GS_UNSAVED);

	Key_ClearForPlayer('g');
	gs_teardown();
}

/*
 * TASK335 slice D. vid.c is not linked, but its VID_CheckChanges runs here:
 * the Makefile cuts it out of vid.c, whose rest needs SDL. VID_Restart_f
 * asks for a restart as vid.c's does, and gs_frame, the frame after, starts
 * the renderer. The one that VID_LoadRenderer stands for may put another
 * value in a cvar (a refusal), or not start, so that another one runs.
 */
static qboolean gs_asked;
void VID_Restart_f(void) { gs_asked = true; }

static int gs_restarts;
static const char *gs_refused, *gs_instead;	/* the cvar the renderer does not take, and the value it puts there */
static const char *gs_fails;	/* the renderer that does not start while gs_fails_with has a value other than 0, */
static const char *gs_fails_with;
static const char *gs_named;	/* a line has named mylib2 by the time that this renderer starts, with the same two: for Metal, which
							   nothing takes the place of when it does not start itself */
static float gs_fails_at;	/* or this one; vid_renderer's is 0. "": none starts */
static qboolean gs_no_window;	/* once: mode 4 and no fullscreen instead, as GLimp_InitGraphics writes them */
static char gs_loads[256];	/* the renderers that were tried */
static qboolean gs_loads_said;
static menuframework_s gs_main;	/* the page under the video page */
static menuframework_s gs_other;	/* a page that a line opens over it */

static ref_restart_t restart_state;
static char vid_why[256];	/* vid.c: why the last renderer did not start */
static const char *gs_dies;	/* the renderer that ends the engine from inside its own start */
static const char *gs_screen(qboolean saved);

/* the engine ends: what CL_Shutdown, which the Sys_Error of this build does not call, writes on the way */
static void
gs_ends(void)
{
	Com_Printf("\nsaved at the end: %s\n", gs_screen(true));
	Com_Printf("\nr_rt_sun at the end: %s\n", gs_saved("r_rt_sun"));
	Com_Printf("\nthe player's own at the end: %s\n", gs_saved(VIDGFX_SAVED_CVAR));
}

#define Com_Error(...) (gs_ends(), Com_Error(__VA_ARGS__))

static qboolean
VID_LoadRenderer(void)
{
	Q_strlcat(gs_loads, va("%s ", vid_renderer->string), sizeof(gs_loads));
	Com_sprintf(vid_why, sizeof(vid_why), "why %s", vid_renderer->string);
	vid_loaded_renderer[0] = '\0';
	if (gs_loads_said)
	{
		Com_Printf("\ntried: %s\n", gs_loads);
	}
	if (gs_no_window)
	{
		Cvar_SetValueByRenderer("r_mode", 4);
		Cvar_SetValueByRenderer("vid_fullscreen", 0);
		gs_no_window = false;
	}
	if (gs_named && !strcmp(vid_renderer->string, gs_named) &&
		(gs_fails_at ? Cvar_VariableValue(gs_fails_with) == gs_fails_at : strcmp(Cvar_VariableString(gs_fails_with), "0")))
	{
		Cvar_Set("vid_renderer", "mylib2");
	}
	if (gs_fails && (!gs_fails[0] || (!strcmp(vid_renderer->string, gs_fails) &&
		(gs_fails_at ? Cvar_VariableValue(gs_fails_with) == gs_fails_at : strcmp(Cvar_VariableString(gs_fails_with), "0")))))
	{
		return false;
	}
	Q_strlcpy(vid_loaded_renderer, vid_renderer->string, sizeof(vid_loaded_renderer));
	if (gs_refused && Cvar_VariableValue(gs_refused))
	{
		Cvar_SetByRenderer(gs_refused, gs_instead);
		gs_refused = NULL;	/* once: it takes the old value */
	}
	if (gs_dies && !strcmp(gs_dies, vid_renderer->string))
	{
		Com_Error(ERR_FATAL, "no memory\n");
	}
	VID_MenuInit();
	return true;
}

/* the box that says why the engine ends (test_vid_start.c has its text) */
static void
VID_FatalBox(const char *text)
{
	Com_Printf("\nbox\n");
}

#define VID_CheckChanges gs_check_changes
#include "vid_checkchanges.inc"
#undef VID_CheckChanges

/* the same text once more, as a static build compiles it (STATIC_MODULES=1, the iOS app too): gs_linked is the one renderer
   that it has, and the one that starts, whatever vid_renderer says; "": the tests' engine is the normal build */
static char gs_linked[16];

static qboolean
gs_load_linked(void)
{
	Q_strlcat(gs_loads, va("%s ", gs_linked), sizeof(gs_loads));
	if (gs_fails && !gs_fails[0])
	{
		Q_strlcpy(vid_why, "why not", sizeof(vid_why));
		return false;
	}
	Q_strlcpy(vid_loaded_renderer, gs_linked, sizeof(vid_loaded_renderer));
	VID_MenuInit();
	return true;
}

#define STATIC_MODULES
#define VID_CheckChanges gs_check_changes_static
#define VID_TakeOverGL3 gs_take_over_static
#define VID_NoRenderer gs_no_renderer_static
#define VID_LoadRenderer gs_load_linked
#define taken_over gs_taken_over_static
#include "vid_checkchanges.inc"
#undef taken_over
#undef VID_LoadRenderer
#undef VID_NoRenderer
#undef VID_TakeOverGL3
#undef VID_CheckChanges
#undef STATIC_MODULES
#undef Com_Error

static void
gs_restart(void)
{
	gs_restarts++;
	gs_loads[0] = '\0';
	restart_state = RESTART_FULL;
	if (gs_linked[0])
	{
		gs_check_changes_static();
	}
	else
	{
		gs_check_changes();
	}
}

/* the restarts that the pages asked for, each in a frame of its own; test_menu_saved.c calls it too */
void
stub_video_restarts(void)
{
	VID_MenuTick();
	for (int i = 0; gs_asked && i < 5; i++)
	{
		if (i)
		{
			VID_MenuTick();
		}
		gs_asked = false;
		gs_restart();
	}
}

/* the renderer that vid_renderer names starts with the cvars as they are, and nothing waits (test_menu_saved.c) */
void
stub_video_starts(void)
{
	gs_refused = gs_fails = gs_named = NULL;
	gs_asked = false;
	s_try.state = TRY_NONE;
	s_said_due = false;
	gs_restart();
}

/* the frames up to one that starts no renderer */
static void
gs_frame(void)
{
	Cbuf_Execute();
	Optimize_Tick();
	stub_video_restarts();
}

/* every setting of the pages, and what makes its item live, as a player with none of them changed has them */
static const char *const gs_cvars[][2] = {
	{ "r_vsync", "0" }, { "r_anisotropic", "0" }, { "r_hudscale", "1" }, { "r_consolescale", "1" },
	{ "r_menuscale", "1" }, { "crosshair_scale", "1" }, { "vid_gamma", "1" },
	{ "r_presentation", "0" }, { "gl1_intensity", "2" }, { "gl1_overbrightbits", "1" },
	{ "gl1_minlight", "8" }, { "gl3_colorlight", "0" }, { "r_metalfx", "1" },
	{ "r_metalfx_scale", "0.5" }, { "r_rt_denoiser", "0" }, { "r_rt_water_hits", "0" }, { "r_rt_ao_scale", "1" },
	{ "r_rt_ao_rays", "1" }, { "metal_colorspace", "0" }, { "r_rt_ao", "1" }, { "r_rt_water", "1" },
	{ "r_rt_shadows", "1" }, { "r_rt_sun", "1" }, { "r_rt_gunshadow", "0" },	/* "ray tracing..." reads "effects" */
	{ "r_rt_available", "1" }, { "r_metalfx_modes", "15" }, { "r_gpu", GS_GPU }, { VIDGFX_SPEED_CVAR, GS_SPEED_TEXT },
	{ "r_hdr", "0" }, { "r_rt_ab", "" }, { "r_mode", "4" },
	{ "vid_fullscreen", "0" }, { "r_md5", "1" }, { "r_retexturing", "1" }
};

static void
gs_open(const char *renderer)
{
	stub_client_cvars();
	SZ_Clear(&cmd_text);
	for (size_t i = 0; i < ARRLEN(gs_cvars); i++)
	{
		Cvar_Get(gs_cvars[i][0], gs_cvars[i][1], CVAR_ARCHIVE);
		Cvar_Set(gs_cvars[i][0], gs_cvars[i][1]);
	}
	vid_fullscreen = Cvar_Get("vid_fullscreen", "0", CVAR_ARCHIVE);
	crosshair_scale = Cvar_Get("crosshair_scale", "1", CVAR_ARCHIVE);
	vid_renderer = Cvar_Get("vid_renderer", renderer, CVAR_ARCHIVE);
	Cvar_Set("vid_renderer", renderer);
	viddef.width = GS_W;
	viddef.height = GS_H;
	gs_refused = gs_fails = gs_named = NULL;
	gs_fails_with = "vid_gamma";
	gs_fails_at = 0;
	gs_asked = false;
	s_try.state = TRY_NONE;
	s_said_due = false;
	s_light_mix = 0;
	gs_menu = NULL;
	gs_depth = 0;
	gs_restart();
	gs_push(&gs_main);
	M_Menu_Video_f();
	gs_said[0] = '\0';
	gs_restarts = 0;
}

/* the page on top closed, as Esc closes it, and the frame after it */
static void
gs_leave(void)
{
	T_REQUIRE(gs_menu != NULL);
	gs_pop();
	gs_frame();
}

/* one step of an item; false when it did not move */
static qboolean
gs_step(const char *item, int dir)
{
	const qboolean moved = gs_item(item, false) && Menu_SlideItem(gs_menu, dir);

	gs_frame();
	if (gs_menu->draw)
	{
		gs_menu->draw(gs_menu);
	}
	return moved;
}

/* "ray tracing..." on the video page, stepped until it shows light, a VIDLIGHT_*: on its way to "all light" it is at
   "effects", and writes that */
static menulist_s *
gs_light(int light)
{
	gs_item("ray tracing...", false);
	for (int i = 0; i < VIDLIGHT_COUNT && s_light_ids[s_rt_list.curvalue] != light; i++)
	{
		gs_step("ray tracing...", (s_light_ids[s_rt_list.curvalue] < light) ? 1 : -1);
	}
	T_EQ_INT(s_light_ids[s_rt_list.curvalue], light);
	return &s_rt_list;
}


/*
 * Each item: its page, its row in docs/menus/AUDIT.md and the cvar it
 * writes, with how it applies under a library of the player's own and metal: N at once,
 * L when the page is left, - greyed; a blank: another row has that renderer.
 */
static const char *const gs_refs[] = { "mylib", "metal" };
static const struct { const char *page, *item, *row, *cvar, *how; } gs_items[] = {
	{ NULL, "vertical sync", "s_video_menu/s_vsync_list", "r_vsync", "NN" },
	{ NULL, "interface size", "s_video_menu/s_uiscale_list", "r_hudscale", "NN" },
	{ NULL, "brightness", "s_video_menu/s_brightness_slider", "vid_gamma", "NL" },
	{ NULL, "ray tracing...", "s_video_menu/s_rt_list", "r_presentation", "-L" },
	{ NULL, GS_HDR, "s_video_menu/s_hdr_list", "r_hdr", "-N" },
	{ NULL, GS_MFX, "s_video_menu/s_mfx_list", "r_metalfx", "-N" },
	{ GS_ADV, "color intensity", "s_adv_menu/s_intensity_slider", "gl1_intensity", "-L" },
	{ GS_ADV, "overbrights", "s_adv_menu/s_overbrightbits_slider", "gl1_overbrightbits", "-N" },
	{ GS_ADV, "minimum light", "s_adv_menu/s_minlight_slider", "gl1_minlight", "-L" },
	{ GS_ADV, "color light", "s_adv_menu/s_colorlight_list", "gl3_colorlight", "-N" },
	{ GS_MFX, "scaler", "s_mfx_menu/s_mfx_scaler_list", "r_metalfx", " N" },
	{ GS_MFX, "3D resolution", "s_mfx_menu/s_mfx_scale_list", "r_metalfx_scale", " N" },
	{ GS_RT, "denoiser", "s_rt_menu/s_denoiser_list", "r_rt_denoiser", " N" },
	{ GS_RT, "reflection source", "s_rt_menu/rt_tune:reflection source", "r_rt_water_hits", " N" },
	{ GS_RT, "AO size", "s_rt_menu/rt_controls:AO size", "r_rt_ao_scale", " N" },
	{ GS_RT, "AO rays", "s_rt_menu/rt_tune:AO rays", "r_rt_ao_rays", " N" },
	{ GS_HDR, "color space", "s_hdr_menu/s_colorspace_list", "metal_colorspace", " N" },
	{ NULL, GS_TEXTURES, "s_video_menu/s_tex_switch", "r_retexturing", "LL" },
	{ GS_TEXTURES, "fine models", "s_tex_menu/s_tex_models_list", "r_md5", "-L" },
	{ GS_TEXTURES, "anisotropy", "s_tex_menu/s_af_list", "r_anisotropic", "NN" },
};

/* from the video page to the page of an item */
static void
gs_page(const char *page)
{
	if (page)
	{
		gs_item(page, true);
	}
}

/* one item changed: written there and then, and the renderer restarted once on leaving its page, or never */
TEST(vidapply_each_item_under_each_renderer)
{
	for (size_t i = 0; i < ARRLEN(gs_items); i++)
	{
		for (size_t r = 0; r < ARRLEN(gs_refs); r++)
		{
			const char how = gs_items[i].how[r];
			const char *cv = gs_items[i].cvar;
			const menucommon_s *c;
			menuframework_s *page, *under;
			char old[32], new[32];
			const int fails = t_failures();

			if (how == ' ')
			{
				continue;
			}
			gs_open(gs_refs[r]);
			Cvar_Get("r_hdr_headroom", "-1", 0);
			Cvar_SetByRenderer("r_hdr_headroom", "4");	/* a display that has HDR */
			gs_menu->draw(gs_menu);
			gs_page(gs_items[i].page);
			page = gs_menu;
			under = gs_under[gs_depth - 1];
			Q_strlcpy(old, Cvar_VariableString(cv), sizeof(old));
			c = gs_item(gs_items[i].item, false);

			T_EQ_INT(gs_step(gs_items[i].item, 1) || gs_step(gs_items[i].item, -1), how != '-');
			Q_strlcpy(new, Cvar_VariableString(cv), sizeof(new));
			T_EQ_INT(strcmp(new, old) != 0, how != '-');
			T_EQ_INT(gs_restarts, 0);
			T_CHECK(gs_menu == page);
			T_REQUIRE(how == '-' || c->statusbar != NULL);
			T_CHECK(how == '-' || (strstr(c->statusbar, "restarts when you leave") != NULL) == (how == 'L'));
			T_CHECK(how == '-' || !strstr(c->statusbar, "apply"));
			T_CHECK(how == '-' || (VidRules_Applies(cv, gs_refs[r]) == ((how == 'L') ? VIDAPPLY_LEAVE : VIDAPPLY_NOW)));

			gs_leave();
			T_EQ_INT(gs_restarts, how == 'L');
			T_CHECK(gs_menu == under);
			while (gs_menu)
			{
				gs_leave();
			}
			T_EQ_INT(gs_restarts, how == 'L');
			T_EQ_STR(Cvar_VariableString(cv), new);
			T_EQ_STR(gs_said, "");
			Cvar_SetByRenderer("r_hdr_headroom", "-1");
			if (t_failures() != fails)
			{
				printf("  \"%s\" (%s) under %s\n", gs_items[i].item, cv, gs_refs[r]);
			}
		}
	}
	gs_teardown();
}

/* a change undone starts no restart: back to what the page showed, or to what the renderer runs with */
TEST(vidapply_undone_is_no_restart)
{
	for (size_t i = 0; i < ARRLEN(gs_items); i++)
	{
		for (size_t r = 0; r < ARRLEN(gs_refs); r++)
		{
			int dir = 1;

			if (gs_items[i].how[r] != 'L')
			{
				continue;
			}
			gs_open(gs_refs[r]);
			gs_page(gs_items[i].page);
			if (!gs_step(gs_items[i].item, dir))
			{
				dir = -1;	/* a switch that is on */
				T_CHECK(gs_step(gs_items[i].item, dir));
			}
			T_CHECK(gs_step(gs_items[i].item, -dir));
			gs_leave();
			T_EQ_INT(gs_restarts, 0);

			/* the way back of a change that was applied is a change again */
			gs_open(gs_refs[r]);
			gs_page(gs_items[i].page);
			gs_step(gs_items[i].item, dir);
			gs_leave();
			T_EQ_INT(gs_restarts, 1);
			if (gs_items[i].page)
			{
				gs_item(gs_items[i].page, true);
			}
			else
			{
				M_Menu_Video_f();
			}
			gs_step(gs_items[i].item, -dir);
			gs_leave();
			T_EQ_INT(gs_restarts, 2);
		}
	}

	/* nor when a server then writes another value, which is not the item's */
	gs_open("metal");
	gs_step("brightness", 1);
	gs_step("brightness", -1);
	gs_set(true, "vid_gamma", "1.7");
	gs_leave();
	T_EQ_INT(gs_restarts, 0);
	gs_set(false, "vid_gamma", "1");

	/* the console's 16, which the renderer does not have: 20 and back is no change of the player's in the menu */
	gs_open("metal");
	gs_leave();
	gs_line(false, "set gl1_minlight 16\n");
	M_Menu_Video_f();
	gs_item(GS_ADV, true);
	gs_step("minimum light", 1);
	gs_step("minimum light", -1);
	gs_leave();
	T_EQ_INT(gs_restarts, 0);

	/* and down to the 8 it runs with: nothing to restart for */
	gs_item(GS_ADV, true);
	gs_step("minimum light", -1);
	gs_step("minimum light", -1);
	T_EQ_STR(Cvar_VariableString("gl1_minlight"), "8");
	gs_leave();
	T_EQ_INT(gs_restarts, 0);
	gs_teardown();
}

/* two items changed: one restart; a page opened on the video page is not leaving it */
TEST(vidapply_two_items_one_restart)
{
	gs_open("metal");
	gs_step("brightness", 1);
	gs_step("brightness", 1);
	gs_light(VIDLIGHT_ALL);
	gs_leave();
	T_EQ_INT(gs_restarts, 1);

	/* on two pages: the one restart as the upper page closes has both */
	gs_open("metal");
	gs_step("brightness", 1);
	gs_item(GS_ADV, true);
	gs_frame();
	T_EQ_INT(gs_restarts, 0);
	gs_step("minimum light", 1);
	gs_leave();
	T_EQ_INT(gs_restarts, 1);
	gs_leave();
	T_EQ_INT(gs_restarts, 1);

	/* the upper page left with nothing changed there: the video page's waits until it is left */
	gs_open("metal");
	gs_step("brightness", 1);
	gs_item(GS_ADV, true);
	gs_leave();
	T_EQ_INT(gs_restarts, 0);
	gs_leave();
	T_EQ_INT(gs_restarts, 1);

	/* every page closed at once, with no frame between them (M_ForceMenuOff) */
	gs_open("metal");
	gs_step("brightness", 1);
	gs_item(GS_ADV, true);
	gs_step("minimum light", 1);
	gs_close(&s_adv_menu);
	gs_close(&s_video_menu);
	T_CHECK(gs_asked);
	gs_frame();
	T_EQ_INT(gs_restarts, 1);
	gs_teardown();
}

/* a value that did not come from the player's hand on the item: no restart */
TEST(vidapply_console_and_server_values_restart_nothing)
{
	for (int server = 0; server < 2; server++)
	{
		for (int i = 0; i < VIDLEAVE_NUM; i++)
		{
			char line[64];

			gs_open("metal");
			T_REQUIRE(VidRules_LeaveCvar(i) != NULL);
			snprintf(line, sizeof(line), "set %s 3\n", VidRules_LeaveCvar(i));
			gs_line(server, line);
			gs_item(GS_ADV, true);
			gs_leave();
			gs_leave();
			T_EQ_INT(gs_restarts, 0);
		}
	}

	/* nor after the player's own change of the same item has had its restart, the video page still open */
	gs_open("metal");
	gs_item(GS_ADV, true);
	gs_step("minimum light", 1);
	gs_leave();
	T_EQ_INT(gs_restarts, 1);
	gs_line(false, "set gl1_minlight 40\n");
	gs_item(GS_ADV, true);
	gs_leave();
	gs_leave();
	T_EQ_INT(gs_restarts, 1);

	for (int i = 0; i < VIDLEAVE_NUM; i++)
	{
		/* the player's again: the server's mark is kept by the cvar's name, over the next tests, until the
		   player writes another value */
		gs_set(false, VidRules_LeaveCvar(i), "7");
		gs_set(false, VidRules_LeaveCvar(i), "0");
	}
	T_CHECK(VidRules_LeaveCvar(VIDLEAVE_NUM) == NULL && VidRules_LeaveCvar(-1) == NULL);
	gs_teardown();
}

/* "apply" and the preset: one restart, and none more as the page closes; a preset only looked at writes nothing */
TEST(vidapply_apply_and_preset_restart_once)
{
	gs_open("metal");
	gs_step("brightness", 1);
	gs_step("resolution", 1);
	gs_item("apply", true);
	gs_close(&s_video_menu);
	T_CHECK(gs_asked);
	gs_frame();
	T_EQ_INT(gs_restarts, 1);

	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		menulist_s *l;

		gs_open("metal");
		Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
		Cvar_Set(VIDGFX_SAVED_CVAR, "");
		gs_line(false, "set r_md5 0\n");	/* the preset turns it on, which is a restart */
		l = (menulist_s *)gs_item("graphics preset", false);
		while (l->curvalue > p && gs_step("graphics preset", -1))
		{
		}
		T_EQ_INT(l->curvalue, p);
		T_EQ_STR(Cvar_VariableString("r_presentation"), "0");
		gs_item("apply", true);
		gs_close(&s_video_menu);
		gs_frame();
		T_EQ_INT(gs_restarts, 1);
		T_EQ_STR(Cvar_VariableString("r_presentation"), gs_value(p, 0));
	}

	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_teardown();
}

/* a restart for the upper page, and the one for a preset as that page opens, keep what the video page holds for "apply",
   and the cursor */
TEST(vidapply_restart_keeps_the_choices_for_apply)
{
	int at;

	gs_open("metal");
	gs_line(false, "set r_md5 0\n");	/* the preset turns it on, which is a restart */
	gs_step("graphics preset", -1);
	gs_step("resolution", 1);
	gs_step("fullscreen", 1);
	at = gs_menu->cursor;
	const int gfx = s_gfx_list.curvalue, mode = s_mode_list.curvalue;

	gs_step("vertical sync", 1);
	gs_menu->cursor = at;
	T_EQ_INT(gs_restarts, 0);
	gs_item(GS_ADV, true);
	gs_frame();
	T_EQ_INT(gs_restarts, 1);
	gs_step("minimum light", 1);
	gs_leave();
	T_EQ_INT(gs_restarts, 2);
	T_CHECK(gfx != VIDGFX_CUSTOM && s_gfx_list.curvalue == gfx);
	T_EQ_INT(s_mode_list.curvalue, mode);
	T_EQ_INT(s_fs_box.curvalue, 1);
	T_EQ_STR(Cvar_VariableString("vid_renderer"), "metal");
	T_EQ_STR(Cvar_VariableString("r_mode"), "4");

	/* but the page opened anew shows what is */
	gs_leave();
	M_Menu_Video_f();
	T_EQ_INT(s_fs_box.curvalue, 0);

	/* also over the restart of the old renderer, after the one that is chosen, not applied, ran in between */
	gs_open("metal");
	const int shown = s_mode_list.curvalue;

	gs_step("resolution", 1);
	const int chosen = s_mode_list.curvalue;

	gs_item(GS_ADV, true);
	gs_step("minimum light", 1);
	gs_named = "metal";
	gs_fails_with = "gl1_minlight";
	gs_fails_at = Cvar_VariableValue("gl1_minlight");
	gs_leave();
	T_EQ_INT(gs_restarts, 2);
	T_EQ_STR(vid_loaded_renderer, "metal");
	T_EQ_INT(s_mode_list.curvalue, chosen);
	T_CHECK(chosen != shown);
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_teardown();
}

/* the renderer does not take the value: the old one is back, and the menu says so */
TEST(vidapply_a_refused_value_is_put_back_and_said)
{
	/* it says 1 itself, which was the old value: no second restart */
	gs_open("metal");
	gs_step("brightness", 1);
	gs_refused = "vid_gamma";
	gs_instead = "1";
	cls.key_dest = key_menu;
	gs_leave();
	T_EQ_INT(gs_restarts, 1);
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1");
	T_CHECK(strstr(gs_said, "brightness") != NULL);
	gs_frame();
	T_EQ_INT(gs_restarts, 1);

	/* a third one: the old value and the renderer started with it, once; in the game, so the menu says it when opened */
	gs_open("metal");
	Cvar_Set("vid_gamma", "1.5");
	gs_restart();
	gs_restarts = 0;
	gs_step("brightness", 1);
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1.600000");
	gs_refused = "vid_gamma";
	gs_instead = "2";
	cls.key_dest = key_game;
	gs_leave();
	T_EQ_INT(gs_restarts, 2);
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1.500000");
	T_EQ_STR(gs_said, "");
	cls.key_dest = key_menu;
	M_Menu_Video_f();
	T_CHECK(strstr(gs_said, "brightness") != NULL);
	gs_said[0] = '\0';
	gs_leave();
	M_Menu_Video_f();
	T_EQ_STR(gs_said, "");
	cls.key_dest = key_game;
	gs_teardown();
}

/* the renderer does not start with it and another one runs: it is back, with the old value */
TEST(vidapply_a_restart_that_fails_is_undone_and_said)
{
	gs_open("metal");
	gs_step("brightness", 1);
	gs_named = "metal";
	gs_fails_at = Cvar_VariableValue("vid_gamma");
	cls.key_dest = key_menu;
	gs_leave();
	T_EQ_INT(gs_restarts, 2);
	T_EQ_STR(vid_loaded_renderer, "metal");
	T_EQ_STR(Cvar_VariableString("vid_renderer"), "metal");
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1");
	T_CHECK(strstr(gs_said, "did not start") && strstr(gs_said, "brightness"));
	cls.key_dest = key_game;
	gs_teardown();
}

/* so it is with a renderer that a server named: the server's name is back, and the player's own one is under it (FIX541) */
TEST(vidapply_a_restart_that_fails_keeps_the_own_renderer)
{
	gs_open("mylib");
	gs_leave();
	gs_line(false, "set vid_renderer mylib2\nset r_retexturing 0\n");
	gs_set(true, "vid_renderer", "mylib");
	gs_restart();
	gs_restarts = 0;
	M_Menu_Video_f();
	gs_step(GS_TEXTURES, 1);
	T_EQ_STR(Cvar_VariableString("r_retexturing"), "1");
	gs_fails = "mylib";
	gs_fails_with = "r_retexturing";
	gs_leave();
	T_EQ_INT(gs_restarts, 2);	/* Metal ran in between */
	T_EQ_STR(vid_loaded_renderer, "mylib");
	T_EQ_STR(Cvar_VariableString("vid_renderer"), "mylib");
	T_CHECK(Cvar_ServerWrote("vid_renderer"));
	T_EQ_STR(Cvar_ServerReplaced("vid_renderer"), "mylib2");
	T_EQ_STR(Cvar_VariableString("r_retexturing"), "0");
	gs_line(false, "set vid_renderer metal\n");
	gs_teardown();
}

/* a renderer that puts another value there in its frame (more anisotropy than the GPU has) */
TEST(vidapply_a_value_refused_at_once_is_put_back_and_said)
{
	gs_open("mylib");
	gs_leave();
	Cvar_Set("r_anisotropic", "8");
	M_Menu_Video_f();
	cls.key_dest = key_menu;
	gs_aniso();
	T_CHECK(Menu_SlideItem(gs_menu, 1));
	T_EQ_STR(Cvar_VariableString("r_anisotropic"), "16");
	Cvar_Set("r_anisotropic", "4");	/* its frame */
	gs_menu->draw(gs_menu);
	T_EQ_STR(Cvar_VariableString("r_anisotropic"), "8");
	T_EQ_INT(s_af_list.curvalue, 3);
	T_CHECK(strstr(gs_said, "anisotropy") != NULL);
	T_EQ_INT(gs_restarts, 0);
	cls.key_dest = key_game;
	gs_teardown();
}

/* TASK388: the one row of ray tracing: "off" and "effects" show in the next frame and ask for no restart, "all light" does
   as the page is left; and a switch of an old configuration's Enhanced, as its page is */
TEST(vidapply_ray_tracing_on_both_pages)
{
	gs_open("metal");
	T_EQ_INT(s_light, VIDLIGHT_EFFECTS);
	gs_light(VIDLIGHT_OFF);
	T_EQ_STR(gs_saved("r_rt_sun"), "0");
	T_EQ_STR(s_rt_list.generic.statusbar, "the light of 1997");
	gs_light(VIDLIGHT_EFFECTS);
	T_EQ_STR(gs_saved("r_rt_sun"), "1");
	gs_light(VIDLIGHT_ALL);
	T_EQ_STR(gs_saved("r_presentation"), "3");
	T_EQ_STR(s_rt_list.generic.statusbar, "the renderer restarts when you leave");
	gs_light(VIDLIGHT_OFF);
	gs_leave();
	T_EQ_INT(gs_restarts, 0);

	/* it waits, and its own page is opened: the restart is before that page, which then says what runs */
	gs_open("metal");
	gs_light(VIDLIGHT_ALL);
	T_EQ_INT(gs_restarts, 0);
	gs_item(GS_RT, true);
	gs_frame();
	T_CHECK(gs_menu == &s_rt_menu);
	T_EQ_INT(gs_restarts, 1);
	T_EQ_STR(s_rt_menu.title, "Ray tracing: all light");
	gs_leave();
	gs_leave();
	T_EQ_INT(gs_restarts, 1);

	for (int undo = 0; undo < 2; undo++)
	{
		gs_open("metal");
		gs_leave();
		for (int i = 0; i < VIDRT_SWITCHES; i++)
		{
			gs_set(false, VidRules_RTControl(i)->cvar, "0");
		}
		gs_set(false, "r_presentation", "1");
		gs_restart();
		gs_restarts = 0;
		M_Menu_Video_f();
		T_EQ_INT(s_light, VIDLIGHT_EFFECTS);
		gs_item(GS_RT, true);
		T_CHECK(gs_step("sun", -1));
		T_EQ_STR(gs_saved("r_presentation"), "0");
		T_EQ_STR(gs_saved("r_rt_shadows"), "1");
		T_EQ_STR(gs_saved("r_rt_sun"), "0");
		T_EQ_STR(gs_saved("r_rt_ao"), "1");
		T_EQ_STR(gs_saved("r_rt_water"), "1");
		T_EQ_STR(s_rt_menu.title, "Ray tracing: some effects");
		T_EQ_STR(gs_item("sun", false)->statusbar, "the renderer restarts when you leave");
		T_EQ_INT(gs_restarts, 0);
		if (undo)
		{
			gs_line(false, "set r_presentation 1\n");
		}
		gs_leave();
		T_EQ_INT(gs_restarts, !undo);
		gs_leave();
		T_EQ_INT(gs_restarts, !undo);
	}
	gs_set(false, "r_presentation", "0");
	gs_teardown();
}

/* "all light" takes the preset off the preset's row, and the way back to "effects" puts it there again; where the GPU lacks
   it, it is shown and written nowhere */
TEST(vidapply_preset_shown_after_all_light)
{
	for (int lacks = 0; lacks < 2; lacks++)
	{
		const int mask = lacks ? 3 : VIDMFX_ALL;

		gs_open("metal");
		gs_leave();
		Cvar_Set("r_metalfx_modes", va("%d", mask));
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *v = VidRules_GfxValue(VidRules_GfxFit(VIDGFX_BALANCED, GS_SPEED, 1, GS_W, GS_H, 1, mask), i, mask, 0);

			Cvar_Get(VidRules_GfxRow(i)->cvar, "0", CVAR_ARCHIVE);
			Cvar_Set(VidRules_GfxRow(i)->cvar, v ? v : "0");
		}
		gs_restart();
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
		T_EQ_INT(s_light, VIDLIGHT_EFFECTS);
		gs_step("ray tracing...", 1);
		T_EQ_STR(Cvar_VariableString("r_presentation"), lacks ? "0" : "3");
		T_EQ_INT(s_gfx_list.curvalue, lacks ? VIDGFX_BALANCED : VIDGFX_CUSTOM);
		T_EQ_INT(s_light_ids[s_rt_list.curvalue], VIDLIGHT_ALL);	/* it is still shown */
		T_EQ_STR(s_rt_list.itemnames[s_rt_list.curvalue], lacks ? "all light (n/a)" : "all light");
		gs_step("ray tracing...", -1);
		T_EQ_INT(gs_now(), VIDGFX_BALANCED);
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
	}
	gs_teardown();
}

/* the text of file, which the caller frees */
static char *
gs_file(const char *path)
{
	char *text;
	FILE *f = fopen(path, "r");
	long n;

	T_REQUIRE(f != NULL);
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	rewind(f);
	text = calloc(1, (size_t)n + 1);
	T_REQUIRE(text && fread(text, 1, (size_t)n, f) == (size_t)n);
	fclose(f);
	return text;
}

/* the text of a manual with one space for each gap, for a name may stand on two lines; the caller frees it */
static char *
gs_manual(const char *path)
{
	char *text = gs_file(path), *to = text;

	for (const char *from = text; *from; from++)
	{
		const char c = isspace((unsigned char)*from) ? ' ' : *from;

		if (c != ' ' || to == text || to[-1] != ' ')
		{
			*to++ = c;
		}
	}
	*to = '\0';
	return text;
}

/* the "applied today" cell of the item key in the audit table, the third after the key's, begins with cell */
static void
gs_audit_says(const char *audit, const char *item, const char *cell)
{
	const char *at = strstr(audit, va("| `%s` |", item));

	T_REQUIRE(at != NULL);
	for (int i = 0; i < 3; i++)
	{
		at = strchr(at + 1, '|');
		T_REQUIRE(at != NULL);
	}
	if (strncmp(at, cell, strlen(cell)))
	{
		t_fail(__FILE__, __LINE__, "docs/menus/AUDIT.md: %s says \"%.40s\", not \"%s\"", item, at, cell);
	}
}

/* docs/menus/AUDIT.md's "applied today" and doc/040_cvarlist.md say of each item what VidRules_Applies says */
TEST(vidapply_the_documents_say_the_rule)
{
	static const char *const names[] = { "another renderer", "Metal" };
	char *audit = gs_file("docs/menus/AUDIT.md"), *list = gs_file("doc/040_cvarlist.md");

	for (size_t i = 0; i < ARRLEN(gs_items); i++)
	{
		char key[96], want[2][80] = { "", "" }, cell[160];
		const char *at, *end;
		int leave = 0;

		/* the renderers of each way, over the rows of this item */
		for (size_t r = 0; r < ARRLEN(gs_refs); r++)
		{
			for (size_t k = 0; k < ARRLEN(gs_items); k++)
			{
				if (!strcmp(gs_items[k].row, gs_items[i].row) && isalpha(gs_items[k].how[r]))
				{
					const int l = VidRules_Applies(gs_items[k].cvar, gs_refs[r]) == VIDAPPLY_LEAVE;

					Q_strlcat(want[l], va("%s%s", want[l][0] ? ", " : "", names[r]), sizeof(want[l]));
				}
			}
			leave |= VidRules_Applies(gs_items[i].cvar, gs_refs[r]) == VIDAPPLY_LEAVE;
		}
		if (!want[1][0])
		{
			snprintf(cell, sizeof(cell), "| at once |");
		}
		else if (!want[0][0])
		{
			snprintf(cell, sizeof(cell), "| on leaving the page (%s) |", want[1]);
		}
		else
		{
			snprintf(cell, sizeof(cell), "| on leaving the page (%s); at once (%s) |", want[1], want[0]);
		}

		gs_audit_says(audit, gs_items[i].row, cell);

		/* the cvar's own entry, up to the next one */
		snprintf(key, sizeof(key), "* **%s**", gs_items[i].cvar);
		at = strstr(list, strcmp(gs_items[i].cvar, "r_hudscale") ? key : "* **r_consolescale** / **r_hudscale**");
		T_REQUIRE(at != NULL);
		end = strstr(at + 1, "\n* **");
		at = strstr(at, leave ? "when the page is left" : "In the menu it applies at once");
		if (!at || (end && at > end))
		{
			t_fail(__FILE__, __LINE__, "doc/040_cvarlist.md: %s does not say how the menu applies it", gs_items[i].cvar);
		}
	}
	gs_audit_says(audit, "s_video_menu/s_gfx_list", "| on leaving the page (Metal) |");
	for (int i = 0; i < 2; i++)
	{
		static const char *const rows[][2] = {
			{ "s_video_menu/s_mode_list", "\n* **r_mode**" }, { "s_video_menu/s_fs_box", "\n* **vid_fullscreen**" } };
		const char *at = strstr(list, rows[i][1]), *end;

		gs_audit_says(audit, rows[i][0], "| apply |");
		T_REQUIRE(at != NULL);
		end = strstr(at + 1, "\n* **");
		at = strstr(at, "waits for \"apply\"");
		T_CHECK(at && (!end || at < end));
	}
	free(audit);
	free(list);
}

/* the items that wait for "apply" are the three that can leave an unusable screen, under every renderer */
TEST(vidapply_apply_is_for_the_screen_alone)
{
	static const char *const screen[] = { "vid_renderer", "r_mode", "vid_fullscreen" };

	for (size_t r = 0; r < ARRLEN(gs_refs); r++)
	{
		for (size_t i = 0; i < ARRLEN(screen); i++)
		{
			T_EQ_INT(VidRules_Applies(screen[i], gs_refs[r]), VIDAPPLY_APPLY);
		}
		for (int i = 0; i < VidRules_TuneNum(); i++)
		{
			const vidrt_control_t *c = VidRules_TuneControl(i);

			T_EQ_INT(VidRules_Applies(c->cvar, gs_refs[r]), VIDAPPLY_NOW);
		}
		T_EQ_INT(VidRules_Applies("r_presentation", gs_refs[r]), strcmp(gs_refs[r], "metal") ? VIDAPPLY_NOW : VIDAPPLY_LEAVE);
	}
	T_EQ_INT(VidRules_Applies(NULL, "metal"), VIDAPPLY_NOW);
	T_EQ_INT(VidRules_Applies("vid_gamma", "metal"), VIDAPPLY_LEAVE);
	T_EQ_INT(VidRules_Applies("vid_gamma", "mylib"), VIDAPPLY_NOW);
}

/* the page closed with a change, and opened again before the renderer starts: "menu_video" twice in a server's line */
TEST(vidapply_page_opened_again_before_the_restart)
{
	/* the server's value on top: the player's old one is back, and the menu says so */
	gs_open("metal");
	gs_step("brightness", 1);
	cls.key_dest = key_menu;
	gs_pop();
	M_Menu_Video_f();
	gs_set(true, "vid_gamma", "3");
	gs_frame();
	T_EQ_INT(gs_restarts, 2);
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1");
	T_CHECK(strstr(gs_said, "brightness") != NULL);
	gs_set(false, "vid_gamma", "2");

	/* one step on and back there is the change that waits, still put back when the renderer does not take it */
	gs_open("metal");
	gs_step("brightness", 1);
	gs_pop();
	M_Menu_Video_f();
	gs_item("brightness", false);
	Menu_SlideItem(gs_menu, 1);
	Menu_SlideItem(gs_menu, -1);
	gs_refused = "vid_gamma";
	gs_instead = "2";
	gs_frame();
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1");
	T_CHECK(strstr(gs_said, "brightness") != NULL);

	/* changed again there: the restart that is asked for takes the last value, and undone it is nothing's, also when
	   another renderer starts */
	for (int steps = 1; steps > -2; steps -= 2)
	{
		gs_open("metal");
		gs_step("brightness", 1);
		gs_pop();
		M_Menu_Video_f();
		gs_item("brightness", false);
		Menu_SlideItem(gs_menu, steps);
		if (steps < 0)
		{
			Cvar_Set("vid_renderer", "mylib2");
		}
		gs_frame();
		T_EQ_INT(gs_restarts, 1);
		T_EQ_STR(Cvar_VariableString("vid_gamma"), (steps > 0) ? "1.200000" : "1");
		T_CHECK((strstr(gs_said, "another one now:\nmylib2") != NULL) == (steps < 0));
	}
	cls.key_dest = key_game;
	gs_teardown();
}

/* a server wrote value and restarted the renderer, which runs with it now; the video page as it opens then */
static void
gs_server_runs(const char *renderer, const char *cvar, const char *value)
{
	gs_open(renderer);
	gs_leave();
	gs_line(false, va("set %s 9\n", cvar));   /* another value first: the player's whoever had it */
	gs_set(true, cvar, value);
	gs_restart();
	M_Menu_Video_f();
	T_EQ_STR(gs_saved(cvar), GS_UNSAVED);
}

/* what a server wrote, put back over a value that is the player's, would be saved as theirs: it is not put back */
TEST(vidapply_a_server_value_never_becomes_the_players)
{
	/* the item moved, to "all light" or, without the temporal scaler, to a choice that writes nothing, then a preset with
	   "apply", and another renderer starts */
	for (int all = 0; all < 2; all++)
	{
		gs_server_runs("metal", "r_presentation", "1");
		Cvar_Set("r_metalfx_modes", all ? "15" : "3");
		Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
		gs_step("ray tracing...", 1);
		T_EQ_STR(gs_saved("r_presentation"), all ? "3" : GS_UNSAVED);
		gs_step("graphics preset", -1);
		while (s_gfx_list.curvalue != VIDGFX_PERFORMANCE && gs_step("graphics preset", -1))
		{
		}
		gs_item("apply", true);
		gs_close(&s_video_menu);
		T_EQ_STR(gs_saved("r_presentation"), "0");
		gs_line(true, "set vid_renderer mylib2\n");
		gs_frame();
		T_EQ_STR(Cvar_VariableString("r_presentation"), "1");	/* the preset is put back too, and this is the server's again */
		T_EQ_STR(gs_saved("r_presentation"), GS_UNSAVED);
		gs_set(false, "r_presentation", "0");
		gs_line(false, "set vid_renderer mylib\n");
		Cvar_Set(VIDGFX_SAVED_CVAR, "");
	}

	/* the player's own line, a key's say, then the item */
	gs_server_runs("metal", "vid_gamma", "3");
	gs_line(false, "set vid_gamma 1\n");
	gs_step("brightness", 1);
	gs_close(&s_video_menu);
	gs_line(true, "set vid_renderer mylib2\n");
	gs_frame();
	T_EQ_STR(gs_saved("vid_gamma"), "1.100000");
	gs_line(false, "set vid_renderer mylib\n");

	/* with no such line it is put back, and still the server's */
	gs_server_runs("metal", "vid_gamma", "1.5");
	gs_step("brightness", 1);
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1.600000");
	gs_close(&s_video_menu);
	gs_line(true, "set vid_renderer mylib2\n");
	gs_frame();
	T_EQ_STR(Cvar_VariableString("vid_gamma"), "1.500000");
	T_EQ_STR(gs_saved("vid_gamma"), GS_UNSAVED);
	gs_line(false, "set vid_renderer mylib\n");
	gs_set(false, "vid_gamma", "1");

	/* a change at once; a line with the server's own number is the player's too */
	gs_commands();
	for (int n = 2; n <= 4; n += 2)
	{
		gs_server_runs("mylib", "r_anisotropic", "4");
		gs_aniso();
		T_CHECK(Menu_SlideItem(gs_menu, 1));
		gs_line(false, va("set r_anisotropic %d\n", n));
		if (n == 2)
		{
			gs_line(false, "t_gs_draw\n");	/* a line that draws takes it for no refusal */
		}
		VID_MenuTick();	/* the lines of a frame run before the renderer draws it */
		gs_menu->draw(gs_menu);
		T_EQ_STR(gs_saved("r_anisotropic"), va("%d", n));
	}

	/* a choice that the GPU lacks leaves the value and its writer alone: a server's, and the player's own line */
	gs_server_runs("metal", "r_presentation", "1");
	Cvar_Set("r_metalfx_modes", "3");	/* no temporal scaler */
	for (int own = 0; own < 2; own++)
	{
		if (own)
		{
			gs_line(false, "set r_presentation 1\n");
			gs_step("ray tracing...", -1);
			gs_set(false, "r_presentation", "1");
		}
		gs_menu->draw(gs_menu);
		gs_step("ray tracing...", 1);
		T_EQ_INT(s_light_ids[s_rt_list.curvalue], VIDLIGHT_ALL);
		T_EQ_STR(s_rt_list.generic.statusbar, "needs the MetalFX temporal scaler");
		T_EQ_STR(gs_saved("r_presentation"), own ? "1" : GS_UNSAVED);
	}
	gs_set(false, "r_presentation", "0");

	/* the renderer itself */
	gs_server_runs("mylib", "vid_renderer", "metal");
	gs_step("brightness", 1);
	gs_close(&s_video_menu);
	gs_line(false, "set vid_renderer mylib2\n");
	gs_frame();
	T_EQ_STR(gs_saved("vid_renderer"), "mylib2");
	gs_teardown();
}

static void gs_choose(int p);

/* the player moves an item over a server's value (FIX443): theirs at once; not taken, it is the server's again, but for a
   line of the player's in between, and for the server's own number once they chose it */
TEST(vidapply_an_item_over_a_servers_value_and_back)
{
	static const struct { const char *moves, *line, *runs; float fails; const char *left, *saved; } rows[] = {
		{ "+", NULL, "1.600000", 1.6f, "1.500000", GS_UNSAVED },
		{ "++", NULL, "1.700000", 1.7f, "1.500000", GS_UNSAVED },
		{ "+", "set vid_gamma 1.7\n", "1.7", 1.7f, "1.7", "1.7" },
		{ "+-", NULL, "1.500000", 0, "1.500000", "1.500000" },	/* no restart */
		{ "+-+", NULL, "1.600000", 1.6f, "1.500000", "1.500000" },
		{ "+-|+", NULL, "1.600000", 1.6f, "1.500000", "1.500000" },	/* the page left and opened again */
	};

	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		gs_server_runs("metal", "vid_gamma", "1.500000");
		for (const char *m = rows[i].moves; *m; m++)
		{
			if (*m == '|')
			{
				gs_leave();
				M_Menu_Video_f();
				continue;
			}
			gs_step("brightness", (*m == '+') ? 1 : -1);
			T_EQ_STR(gs_saved("vid_gamma"), Cvar_VariableString("vid_gamma"));
		}
		if (rows[i].line)
		{
			gs_line(false, rows[i].line);
		}
		T_EQ_STR(Cvar_VariableString("vid_gamma"), rows[i].runs);
		gs_restarts = 0;
		gs_named = rows[i].fails ? "metal" : NULL;
		gs_fails_at = rows[i].fails;
		gs_leave();
		T_EQ_INT(gs_restarts > 0, rows[i].fails > 0);
		T_EQ_STR(Cvar_VariableString("vid_gamma"), rows[i].left);
		T_EQ_STR(gs_saved("vid_gamma"), rows[i].saved);
	}

	/* moved with the video mode, and no window is made with either: before "apply" is refused with a second restart, the
	   renderer has written numbers of its own over both. A server's value is the server's again, a player's theirs. */
	for (int own = 0; own < 2; own++)
	{
		const char *cvar = "vid_gamma", *was = "1.500000";

		gs_server_runs("metal", cvar, was);
		gs_leave();
		gs_line(false, "set r_mode 10\n");
		gs_line(false, (own & 1) ? va("set %s 9\nset %s %s\n", cvar, cvar, was) : "\n");
		gs_restart();
		M_Menu_Video_f();
		gs_step("brightness", 1);
		gs_step("brightness", 1);
		gs_step("resolution", 1);
		T_EQ_STR(Cvar_VariableString(cvar), "1.700000");
		gs_no_window = true;
		gs_refused = cvar;
		gs_instead = "0";
		gs_restarts = 0;
		gs_item("apply", true);
		gs_frame();
		T_EQ_INT(gs_restarts, 3);
		T_EQ_STR(Cvar_VariableString("r_mode"), "10");
		T_EQ_STR(Cvar_VariableString(cvar), was);
		T_EQ_STR(gs_saved(cvar), (own & 1) ? was : GS_UNSAVED);
	}

	/* at once: the renderer's frame has less, and the page puts back what was there before the first step */
	gs_server_runs("mylib", "r_anisotropic", "4");
	gs_aniso();
	for (int twice = 0; twice < 2; twice++)
	{
		T_CHECK(Menu_SlideItem(gs_menu, 1));
		T_CHECK(!twice || Menu_SlideItem(gs_menu, 1));
		T_EQ_STR(gs_saved("r_anisotropic"), twice ? "16" : "8");
		VID_MenuTick();
		Cvar_SetByRenderer("r_anisotropic", "2");
		gs_menu->draw(gs_menu);
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), "4");
		T_EQ_STR(gs_saved("r_anisotropic"), GS_UNSAVED);
	}

	/* the row over a server's values: every one of them is the player's then, the number that was there already too: their
	   own five, "effects", and a choice that the GPU lacks, which writes nothing */
	gs_server_runs("metal", "r_presentation", "0");
	Cvar_Set("r_metalfx_modes", "3");
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		gs_line(false, va("set %s 9\n", VidRules_RTControl(i)->cvar));	/* another value first, as gs_server_runs does */
		gs_set(true, VidRules_RTControl(i)->cvar, "0");
	}
	gs_menu->draw(gs_menu);
	T_EQ_INT(s_light, VIDLIGHT_OFF);
	for (int step = 0; step < 3; step++)
	{
		T_CHECK(gs_step("ray tracing...", 1));
		T_EQ_STR(gs_saved("r_presentation"), "0");
		T_EQ_STR(gs_saved("r_rt_water"), "1");
		T_EQ_STR(gs_saved("r_rt_gunshadow"), step ? "0" : "1");
	}
	T_EQ_INT(s_light_ids[s_rt_list.curvalue], VIDLIGHT_ALL);
	Cvar_Set("r_metalfx_modes", "15");

	/* the item, then a preset, and the renderer does not start: the server's, not the item's */
	gs_server_runs("metal", "r_presentation", "3");
	Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_light(VIDLIGHT_EFFECTS);
	T_EQ_STR(gs_saved("r_presentation"), "0");
	gs_choose(VIDGFX_QUALITY);
	gs_named = "metal";
	gs_fails_with = "r_metalfx_scale";
	gs_fails_at = 0.75;
	gs_restarts = 0;
	gs_leave();
	T_EQ_INT(gs_restarts, 2);
	T_EQ_STR(Cvar_VariableString("r_presentation"), "3");
	T_EQ_STR(gs_saved("r_presentation"), GS_UNSAVED);
	gs_set(false, "r_presentation", "0");
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_teardown();
}

/* a play of the demo. As in CL_Frame, the loading plaque's frame is the old renderer's. */
static int gs_plays;

static void
gs_play(const char *demo)
{
	gs_plays++;
	Cvar_Set("metal_presented", "4000");
}

static int
gs_there(const char *demo)
{
	return 1;
}

/* TASK374: "measure speed" right after an item that restarts the renderer: that restart first, with the player's
   value, then the measurement; the renderer refuses nothing, and the value stays the player's */
TEST(vidapply_a_measurement_waits_for_the_restart)
{
	static const struct { const char *item, *cvar; int steps; } rows[] = { { "ray tracing...", "r_presentation", 1 },
		{ "brightness", "vid_gamma", 1 }, { NULL, "r_presentation", 0 } };

	for (int i = 0; i < 3; i++)
	{
		char want[64];

		gs_open("metal");
		gs_leave();
		Optimize_Init();
		Optimize_SetHooks(gs_play, gs_there);
		M_Menu_Video_f();
		for (int k = 0; k < rows[i].steps; k++)
		{
			gs_step(rows[i].item, 1);
		}
		Q_strlcpy(want, Cvar_VariableString(rows[i].cvar), sizeof(want));
		gs_item("measure speed", true);
		gs_item("measure speed", true);
		gs_close(&s_video_menu);
		gs_plays = gs_restarts = 0;
		gs_frame();
		T_EQ_INT(gs_restarts, rows[i].item != NULL);
		T_EQ_INT(gs_plays, !rows[i].item);
		T_EQ_STR(Cvar_VariableString(rows[i].cvar), want);
		gs_frame();
		T_EQ_INT(gs_plays, 1);
		Cvar_Set("metal_presented", rows[i].item ? "1" : "4001");	/* the frame after */
		gs_frame();
		T_EQ_INT(Optimize_Running(), 1);
		T_EQ_INT(s_said_due, 0);
		T_EQ_STR(gs_said, "");
		T_EQ_INT(Optimize_StopSpeed(), 1);
		T_EQ_STR(Cvar_VariableString(rows[i].cvar), want);
		gs_frame();
		T_EQ_INT(s_said_due, 0);
	}
	Optimize_SetHooks(NULL, NULL);
	gs_teardown();
}

/*
 * TASK335 slice E: "apply" with another renderer, video mode or fullscreen
 * asks, and what ran before is back unless the player says yes.
 */
#define GS_YES "yes, keep it"
#define GS_NO "no, go back"

static const char *const gs_three[] = { "vid_renderer", "r_mode", "vid_fullscreen" };
static const char *const gs_labels[] = { NULL, "resolution", "fullscreen" };	/* no item has the renderer (TASK382) */

static qboolean
gs_asks(void)
{
	for (int i = 0; gs_menu && i < gs_menu->nitems; i++)
	{
		const char *name = ((menucommon_s *)gs_menu->items[i])->name;

		if (name && !strcmp(name, GS_YES))
		{
			return true;
		}
	}
	return false;
}

/* the renderer, the mode and fullscreen: as they are, or as the configuration written now has them */
static const char *
gs_screen(qboolean saved)
{
	static char text[2][128];

	text[saved][0] = '\0';
	for (int i = 0; i < 3; i++)
	{
		Q_strlcat(text[saved], va("%s ", saved ? gs_saved(gs_three[i]) : Cvar_VariableString(gs_three[i])),
			sizeof(text[0]));
	}
	return text[saved];
}

static const char *gs_full = "0";	/* the fullscreen that ran before */

/* metal, with the player's own mode 6, in a window, runs; then the items of mask are moved: 2 mode 7,
   4 fullscreen, by one step each */
static void
gs_move(int mask)
{
	gs_commands();
	gs_open("metal");
	gs_leave();
	for (int i = 0; i < 3; i++)
	{
		gs_line(false, va("set %s 9\n", gs_three[i]));   /* the player's, whoever had it */
		gs_line(false, va("set %s %s\n", gs_three[i], (i == 0) ? "metal" : (i == 1) ? "6" : gs_full));
	}
	gs_restart();
	M_Menu_Video_f();
	cls.key_dest = key_menu;
	gs_restarts = 0;
	for (int i = 0; i < 3; i++)
	{
		if (mask & (1 << i))
		{
			gs_item(gs_labels[i], false);
			T_CHECK(Menu_SlideItem(gs_menu, 1));
		}
	}
}

static const char *
gs_moved(int mask)
{
	return va("metal %s %s ", (mask & 2) ? "7" : "6", (mask & 4) ? "1" : "0");
}

#define GS_OLD "metal 6 0 "

/* "apply" with mask, up to the first frame of the question */
static void
gs_try(int mask)
{
	gs_move(mask);
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_EQ_INT(gs_restarts, 1);
	T_CHECK(gs_asks());
	T_EQ_STR(gs_screen(false), gs_moved(mask));
}


/* the mode, fullscreen, and both together: kept by "yes" alone; "no", Esc, the console, a server's line that closes the page
   and the end of the time bring back what ran before, in one restart, and until then it is what is saved */
TEST(try_only_yes_keeps_it)
{
	static const char *const ways[] = { "yes", "no", "esc", "time", "off", "video", "server" };

	for (int mask = 2; mask < 8; mask += 2)
	{
		for (int way = 0; way < (int)ARRLEN(ways); way++)
		{
			const char *w = ways[way];

			gs_try(mask);
			T_EQ_STR(gs_screen(true), GS_OLD);
			T_EQ_STR(gs_screen(false), gs_moved(mask));
			cls.realtime += 14900;   /* also while the game is paused, and with a server that sends nothing */
			gs_frame();
			T_CHECK(gs_asks());
			if (!strcmp(w, "yes") || !strcmp(w, "no"))
			{
				gs_item((way == 0) ? GS_YES : GS_NO, true);
			}
			else if (!strcmp(w, "esc"))
			{
				gs_pop();
			}
			else if (!strcmp(w, "time"))
			{
				cls.realtime += 100;
			}
			else if (!strcmp(w, "off"))
			{
				gs_force_off();
			}
			else if (!strcmp(w, "video"))
			{
				M_Menu_Video_f();
			}
			else
			{
				gs_line(true, "t_gs_close\n");
			}
			gs_frame();
			cls.realtime += 60000;
			gs_frame();
			T_CHECK(!gs_asks());
			T_EQ_INT(gs_restarts, way ? 2 : 1);
			T_EQ_STR(gs_screen(false), way ? GS_OLD : gs_moved(mask));
			T_EQ_STR(gs_screen(true), way ? GS_OLD : gs_moved(mask));
			T_EQ_INT(gs_menu == &s_video_menu, strcmp(w, "off") && strcmp(w, "server"));
			T_EQ_STR(gs_said, "");
			if (gs_menu)
			{
				/* the items show it, and "apply" again changes nothing */
				gs_item("apply", true);
				gs_frame();
				T_EQ_INT(gs_restarts, way ? 2 : 1);
				T_EQ_STR(gs_screen(false), way ? GS_OLD : gs_moved(mask));
			}
		}
	}
	gs_teardown();
}

/* the seconds, from the first frame of the question on; a key that waited while the renderer started is no "yes" */
TEST(try_the_time_starts_with_the_question)
{
	gs_move(2);
	gs_item("apply", true);
	gs_frame();
	T_CHECK(gs_asks());
	gs_item(GS_YES, true);
	T_CHECK(gs_asks());
	cls.realtime += 50000;   /* a restart that took this long */
	gs_frame();
	T_CHECK(gs_asks());
	cls.realtime += 14999;
	gs_frame();
	T_CHECK(gs_asks());
	cls.realtime += 1;
	gs_frame();
	T_CHECK(!gs_asks());
	T_EQ_STR(gs_screen(false), GS_OLD);
	gs_teardown();
}

/* a renderer that does not start, a mode and a fullscreen that it does not take: what ran before runs, no question,
   and the box names what was not taken */
TEST(try_what_fails_is_put_back_and_said)
{
	/* what fails, what is chosen, the restarts it takes, the labels said, as a mask, and the old fullscreen if not 0 */
	static const struct { const char *with; float at; const char *refused, *instead; int mask, restarts, said;
		const char *full; } cases[] = {
		{ "r_mode", 7, NULL, NULL, 2, 2, 2 },
		{ "vid_fullscreen", 1, NULL, NULL, 6, 2, 6 },
		{ NULL, 0, "r_mode", "4", 2, 2, 2 },
		{ NULL, 0, "r_mode", "4", 6, 2, 2 },
		{ NULL, 0, "vid_fullscreen", "0", 4, 1, 4 },
		/* and what ran before, which was not chosen */
		{ NULL, 0, "vid_fullscreen", "0", 2, 2, 4, "1" },
	};

	for (int c = 0; c < (int)ARRLEN(cases); c++)
	{
		const char *const old = cases[c].full ? "metal 6 1 " : GS_OLD;

		gs_full = cases[c].full ? cases[c].full : "0";
		gs_move(cases[c].mask);
		gs_full = "0";
		gs_step("brightness", 1);   /* it waits too, and is no part of it */
		gs_named = cases[c].with ? "metal" : NULL;
		gs_fails_with = cases[c].with;
		gs_fails_at = cases[c].at;
		gs_refused = cases[c].refused;
		gs_instead = cases[c].instead;
		gs_item("apply", true);
		gs_frame();
		T_CHECK(!gs_asks());
		T_EQ_INT(gs_restarts, cases[c].restarts);
		T_EQ_STR(gs_screen(false), old);
		T_EQ_STR(gs_screen(true), old);
		T_EQ_STR(vid_loaded_renderer, "metal");
		T_EQ_STR(Cvar_VariableString("vid_gamma"), "1.100000");
		for (int i = 0; i < 3; i++)
		{
			T_EQ_INT(strstr(gs_said, va("\n%s", gs_labels[i])) != NULL, (cases[c].said >> i) & 1);
		}
		T_CHECK(strstr(gs_said, "brightness") == NULL);
		T_CHECK(gs_menu == &s_video_menu);
		cls.realtime += 60000;
		gs_frame();
		T_EQ_INT(gs_restarts, cases[c].restarts);
		gs_set(false, "vid_gamma", "1");
	}
	gs_teardown();
}

/* a library of the player's own that does not start with the mode: Metal takes its place, the old mode is back, and so is the
   library */
TEST(try_a_library_that_fails_is_put_back_and_said)
{
	gs_move(0);
	gs_line(false, "set vid_renderer mylib\n");
	gs_restart();
	gs_leave();
	M_Menu_Video_f();
	gs_restarts = 0;
	gs_step("resolution", 1);
	gs_fails = "mylib";
	gs_fails_with = "r_mode";
	gs_fails_at = 7;
	gs_item("apply", true);
	gs_frame();
	T_CHECK(!gs_asks());
	T_EQ_INT(gs_restarts, 2);
	T_EQ_STR(vid_loaded_renderer, "mylib");
	T_EQ_STR(gs_screen(false), "mylib 6 0 ");
	T_EQ_STR(gs_screen(true), "mylib 6 0 ");
	T_EQ_STR(gs_said, "The renderer did not start with this.\nThe old setting is back:\nresolution");
	gs_teardown();
}

/* what the engine itself writes in a restart while the question waits is nobody's choice: the old three come back, and
   are what is saved all the time */
TEST(try_a_restart_while_it_asks)
{
	static const struct { const char *full, *item; int step, times; const char *by_key, *server, *fails, *now; } cases[] = {
		/* Alt+Return, and the display has no such fullscreen mode */
		{ "0", "resolution", 1, 1, "1", NULL, NULL, "metal 4 0 " },
		/* a server's line with a mode that there is not */
		{ "1", "resolution", 1, 1, NULL, "set r_mode 99\n", NULL, "metal 4 0 " },
		{ "1", "fullscreen", 1, 1, NULL, "set r_mode 99\n", NULL, "metal 4 0 " },
		/* the renderer does not start a second time */
		{ "0", "resolution", 1, 1, NULL, "set vid_renderer mylib\n", "mylib", "metal 7 0 " },
		{ "1", "resolution", 1, 1, NULL, "set vid_renderer mylib\n", "mylib", "metal 7 1 " },
	};

	for (int c = 0; c < 2 * (int)ARRLEN(cases); c++)
	{
		const char *const old = va("metal 6 %s ", cases[c / 2].full);
		char want[32];

		Q_strlcpy(want, old, sizeof(want));
		gs_full = cases[c / 2].full;
		gs_move(0);
		gs_full = "0";
		for (int i = 0; i < cases[c / 2].times; i++)
		{
			gs_step(cases[c / 2].item, cases[c / 2].step);
		}
		gs_item("apply", true);
		gs_frame();
		gs_frame();
		T_CHECK(gs_asks());

		if (cases[c / 2].by_key)
		{
			Cvar_Set("vid_fullscreen", cases[c / 2].by_key);
		}
		if (cases[c / 2].server)
		{
			gs_line(true, cases[c / 2].server);
		}
		gs_fails = cases[c / 2].fails;
		gs_fails_with = "vid_renderer";
		gs_no_window = !gs_fails;
		VID_Restart_f();
		gs_frame();
		T_CHECK(gs_asks());
		T_EQ_STR(gs_screen(false), cases[c / 2].now);
		T_EQ_STR(gs_screen(true), want);
		gs_frame();
		T_EQ_STR(gs_screen(true), want);
		if (c & 1)
		{
			gs_item(GS_NO, true);
		}
		cls.realtime += 60000;
		gs_frame();
		T_CHECK(!gs_asks());
		T_EQ_STR(gs_screen(false), want);
		T_EQ_STR(gs_screen(true), want);
		T_EQ_STR(vid_loaded_renderer, "metal");
	}

	/* a line of the player's before that restart is newer than the question */
	gs_try(2);
	gs_line(false, "set r_mode 10\n");
	VID_Restart_f();
	gs_frame();
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), "metal 10 0 ");
	T_EQ_STR(gs_screen(true), "metal 10 0 ");
	gs_teardown();
}

/* the engine ends inside a restart while the question waits */
static const struct { const char *full, *item; int step, times; qboolean no_window; const char *fails, *dies, *line, *saved; }
	gs_ending[] = {
	/* a mode waits, and gets no window; then Metal does not start */
	{ "1", "resolution", 1, 1, true, "", NULL, NULL, "metal 6 1 " },
	{ "0", "resolution", 1, 1, true, "", NULL, NULL, "metal 6 0 " },
	{ "0", "fullscreen", 1, 1, false, "", NULL, NULL, "metal 6 0 " },
	/* Metal ends the engine itself, after it wrote the mode */
	{ "1", "resolution", 1, 1, true, NULL, "metal", NULL, "metal 6 1 " },
	/* a line of the player's before that restart stays theirs */
	{ "0", "resolution", 1, 1, false, "", NULL, "set r_mode 10\n", "metal 10 0 " },
};

static void
GsEndsWhileItAsks(void *arg)
{
	const int c = *(const int *)arg;

	gs_full = gs_ending[c].full;
	gs_move(0);
	for (int i = 0; i < gs_ending[c].times; i++)
	{
		gs_step(gs_ending[c].item, gs_ending[c].step);
	}
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_CHECK(gs_asks());
	if (gs_ending[c].line)
	{
		gs_line(false, gs_ending[c].line);
	}
	gs_no_window = gs_ending[c].no_window;
	gs_fails = gs_ending[c].fails;
	gs_fails_with = "vid_renderer";
	gs_dies = gs_ending[c].dies;
	VID_Restart_f();
	gs_frame();
}

/* Metal does not start with what "apply" tries: the engine ends at once, before any question */
static void
GsEndsAtApply(void *arg)
{
	gs_move(6);
	gs_item("apply", true);
	gs_fails = "";
	gs_frame();
}

/* what the engine wrote in that restart is not saved: the next start is with the old three */
TEST(try_the_engine_ends_while_it_asks)
{
	char out[16384];

	for (int c = 0; c < (int)ARRLEN(gs_ending); c++)
	{
		const char *at;

		T_CHECK(t_expect_exit(GsEndsWhileItAsks, &c, out, sizeof(out)) > 0);
		at = strstr(out, "\nsaved at the end: ");
		T_REQUIRE(at != NULL);
		T_EQ_STR(va("%.*s", (int)strcspn(at + 19, "\n"), at + 19), gs_ending[c].saved);
	}

	T_CHECK(t_expect_exit(GsEndsAtApply, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "\nsaved at the end: " GS_OLD "\n") != NULL);

	/* the plaque of a map that loads is no restart: the player's line is saved */
	gs_try(2);
	cls.disable_screen = 5000;
	gs_line(false, "set r_mode 10\n");
	T_EQ_STR(gs_screen(true), "metal 10 0 ");
	cls.disable_screen = 0;
	gs_teardown();
}

/* TASK382: a configuration that names a renderer that was removed starts the default one: its library, which may still
   lie beside the program, is not tried, the new name is saved, and the next start says nothing */
TEST(renderer_a_removed_one_is_the_default)
{
	static const char *const removed[] = { "gl1", "gl3", "GL3", "soft", "Soft" };

	gs_open("mylib2");
	for (int i = 0; i < (int)ARRLEN(removed); i++)
	{
		gs_line(false, va("set vid_renderer %s\n", removed[i]));
		t_console_reset();
		gs_loads[0] = '\0';
		gs_loads_said = true;
		gs_restart();
		gs_loads_said = false;
		T_EQ_STR(gs_loads, VID_DEFAULT_RENDERER " ");
		T_EQ_STR(vid_loaded_renderer, VID_DEFAULT_RENDERER);
		T_EQ_STR(gs_saved("vid_renderer"), VID_DEFAULT_RENDERER);
		T_CHECK(strstr(t_console(), "was removed") != NULL);
		t_console_reset();
		gs_restart();
		T_CHECK(strstr(t_console(), "was removed") == NULL);
	}

	/* any other name that does not start ends in the default, too */
	gs_line(false, "set vid_renderer vk\n");
	gs_fails = "vk";
	gs_fails_with = "vid_renderer";
	gs_restart();
	T_EQ_STR(vid_loaded_renderer, VID_DEFAULT_RENDERER);
	T_EQ_STR(gs_saved("vid_renderer"), VID_DEFAULT_RENDERER);
	gs_teardown();
}

/* TASK382: a pin run that names a removed renderer ends, as with any other name that is not there: Metal's frames would be
   filed under the old name */
static void
GsPinRun(void *name)
{
	gs_open("metal");
	stub_pins_run = 1;
	gs_fails = name;
	gs_fails_with = "vid_renderer";
	vid_loaded_renderer[0] = '\0';
	Cvar_Set("vid_renderer", name);
	gs_loads_said = true;
	gs_restart();
}

TEST(renderer_a_removed_one_ends_a_pin_run)
{
	static const char *const removed[] = { "gl1", "gl3", "soft" };
	char out[16384];

	for (int i = 0; i < (int)ARRLEN(removed); i++)
	{
		T_CHECK(t_expect_exit(GsPinRun, (void *)removed[i], out, sizeof(out)) > 0);
		T_CHECK(strstr(out, va("\ntried: %s \n", removed[i])) != NULL);
		T_CHECK(strstr(out, va("pins: renderer %s failed to load, no fallback while capturing", removed[i])) != NULL);
		T_CHECK(strstr(out, "was removed") == NULL);
	}
}

/* TASK382: a server's name for the renderer, removed or one that does not start: what runs in its place is as little the
   player's choice as that was, and is not saved as theirs */
TEST(renderer_in_place_of_a_servers_is_not_the_players)
{
	static const struct { const char *name, *fails, *runs; } cases[] = {
		{ "gl1", NULL, VID_DEFAULT_RENDERER },
		{ "gl3", NULL, VID_DEFAULT_RENDERER },
		{ "soft", NULL, VID_DEFAULT_RENDERER },
		{ "vk", "vk", VID_DEFAULT_RENDERER },
	};

	for (int i = 0; i < 2 * (int)ARRLEN(cases); i++)
	{
		const char *own = (i & 1) ? "mylib2" : "mylib";

		gs_open(own);
		gs_leave();
		gs_line(false, va("set vid_renderer 9\nset vid_renderer %s\n", own));
		T_EQ_STR(gs_saved("vid_renderer"), own);
		gs_set(true, "vid_renderer", cases[i / 2].name);
		gs_fails = cases[i / 2].fails;
		gs_fails_with = "vid_renderer";
		gs_restart();
		T_EQ_STR(vid_loaded_renderer, cases[i / 2].runs);
		T_EQ_STR(Cvar_VariableString("vid_renderer"), cases[i / 2].runs);
		T_EQ_STR(gs_saved("vid_renderer"), GS_UNSAVED);
		gs_line(false, "set vid_renderer 9\nset vid_renderer mylib2\n");
	}
	gs_teardown();
}


/* TASK382: when no renderer starts the message says why, for each that was tried */
static void
GsNothingStarts(void *name)
{
	gs_open("metal");
	gs_fails = "";
	vid_loaded_renderer[0] = '\0';
	Cvar_Set("vid_renderer", name);
	gs_loads_said = true;
	gs_restart();
}

TEST(why_no_renderer_starts)
{
	char out[16384];

	T_CHECK(t_expect_exit(GsNothingStarts, "metal", out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "\ntried: metal \n") != NULL);
	T_CHECK(strstr(out, "has to end.\nmetal: why metal\n\nbox\n") != NULL);

	T_CHECK(t_expect_exit(GsNothingStarts, "mylib", out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "\ntried: mylib metal \n") != NULL);
	T_CHECK(strstr(out, "has to end.\nmylib: why mylib\nmetal: why metal\n\nbox\n") != NULL);

	/* a static build has nothing to give way to, and leaves the name that the normal build may share */
	Q_strlcpy(gs_linked, "metal", sizeof(gs_linked));
	T_CHECK(t_expect_exit(GsNothingStarts, "mylib", out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "has to end.\nmetal: why not\n\nbox\n") != NULL);
	T_CHECK(strstr(out, "\nsaved at the end: mylib ") != NULL);
	gs_linked[0] = '\0';
}

/* TASK382: what config.cfg has for the OpenGL 3.2 renderer is Metal's too, once, where the player chose it */
static void
gs_start_with(const char *renderer, const char *lines)
{
	gs_open(renderer);
	/* each at its default, as a player leaves it who never touched it */
	gs_line(false, "set gl3_particle_size 40\nset gl3_particle_square 0\nset gl3_particle_fade_factor 1.2\n"
			"set gl3_intensity 1.5\nset gl3_intensity_2D 1.5\nset gl1_particle_size 40\nset gl1_particle_square 0\n"
			"set r_particle_fade 1.2\nset gl1_intensity 2\nset r_2d_brightness 1\nset gl3_usefbo 1\nset r_water_ripple 1\n");
	Cvar_Get("vid_gl3_taken", "0", CVAR_ARCHIVE);
	Cvar_Set("vid_gl3_taken", "0");	/* a configuration from before it */
	gs_line(false, lines);
	vid_loaded_renderer[0] = '\0';
	Cvar_Set("vid_renderer", renderer);
	gs_restart();
}

TEST(old_renderers_settings_are_taken_over)
{
	static const char *chosen = "set gl3_particle_size 60\nset gl3_particle_square 1\nset gl3_particle_fade_factor 3\n"
			"set gl3_intensity 1.8\nset gl3_intensity_2D 2\n";

	gs_start_with("metal", chosen);
	T_EQ_STR(Cvar_VariableString("gl1_particle_size"), "60");
	T_EQ_STR(Cvar_VariableString("gl1_particle_square"), "1");
	T_EQ_STR(Cvar_VariableString("r_particle_fade"), "3");
	T_EQ_STR(Cvar_VariableString("gl1_intensity"), "1.8");
	T_EQ_STR(Cvar_VariableString("r_2d_brightness"), "2");

	/* not again when the renderer restarts: the player's choice for Metal stays */
	gs_line(false, "set gl1_particle_size 40\n");
	gs_restart();
	T_EQ_STR(Cvar_VariableString("gl1_particle_size"), "40");

	/* nor at the next start of the engine, where a visit to the old renderer has its settings saved again */
	Cvar_Get("gl3_particle_size", "40", CVAR_ARCHIVE);
	vid_loaded_renderer[0] = '\0';
	Cvar_Set("vid_renderer", "metal");
	gs_restart();
	T_EQ_STR(Cvar_VariableString("gl1_particle_size"), "40");

	/* the old renderer's defaults, what is no number, and a choice for Metal move nothing */
	gs_start_with("metal", "set gl3_particle_size 40\nset gl3_particle_square 0\nset gl3_particle_fade_factor 1.2\n"
			"set gl3_intensity 1.50\nset gl3_intensity_2D nan\n");
	T_EQ_STR(Cvar_VariableString("gl1_particle_size"), "40");
	T_EQ_STR(Cvar_VariableString("gl1_particle_square"), "0");
	T_EQ_STR(Cvar_VariableString("r_particle_fade"), "1.2");
	T_EQ_STR(Cvar_VariableString("r_water_ripple"), "1");
	T_EQ_STR(Cvar_VariableString("gl1_intensity"), "2");
	T_EQ_STR(Cvar_VariableString("r_2d_brightness"), "1");
	gs_start_with("metal", "set gl3_particle_size 60\nset gl1_particle_size 50\n");
	T_EQ_STR(Cvar_VariableString("gl1_particle_size"), "50");

	/* what the player had turned off stays off, and a value of their own for Metal stays, 0 too */
	gs_start_with("metal", "set gl3_usefbo 0\nset gl3_particle_fade_factor 0\n");
	T_EQ_STR(Cvar_VariableString("r_water_ripple"), "0");
	T_EQ_STR(Cvar_VariableString("r_particle_fade"), "0");
	gs_start_with("metal", "set gl3_particle_fade_factor 3\nset r_particle_fade 0\nset r_water_ripple 0\n");
	T_EQ_STR(Cvar_VariableString("r_water_ripple"), "0");
	T_EQ_STR(Cvar_VariableString("r_particle_fade"), "0");

	/* nothing moves for a renderer that is not Metal */
	gs_start_with("mylib2", chosen);
	T_EQ_STR(Cvar_VariableString("gl1_particle_size"), "40");
	T_EQ_STR(Cvar_VariableString("gl1_intensity"), "2");
	gs_start_with("metal", "");
	gs_teardown();
}

/* the three effects of the OpenGL 3.2 renderer are on by default in Metal, where the source, the manual and the take-over
   say the same; Stock draws them as they are set, Retro reads each as 0, and so each is read through the presentation */
TEST(old_renderers_effects_are_on_by_default)
{
	static const struct { const char *name, *value, *doc; } on[] = {
		{ "r_pixel_dlights", "1", "`1` (the default) makes" },
		{ "r_water_ripple", "1", "`1` (the default) makes" },
		{ "r_particle_fade", "1.2", "`1.2` (the default)" },
	};
	static const char *const files[] = { "rm_main.c", "rm_light.c", "rm_effects.c" };
	char *const doc = gs_file("doc/040_cvarlist.md");

	for (int i = 0; i < ARRLEN(on); i++)
	{
		const char *entry = strstr(doc, va("\n* **%s**: ", on[i].name)), *end;
		int reads = 0;
		float v = 9;

		T_REQUIRE(entry != NULL);
		end = strstr(entry, "\n\n");
		T_CHECK(strstr(entry, on[i].doc) && strstr(entry, on[i].doc) < end);
		for (int k = 0; k < ARRLEN(files); k++)
		{
			char *const text = gs_file(va("src/client/refresh/metal/%s", files[k]));

			if (!k)
			{
				T_CHECK(strstr(text, va("ri.Cvar_Get(\"%s\", \"%s\", CVAR_ARCHIVE)", on[i].name, on[i].value)) != NULL);
			}
			T_CHECK(!strstr(text, va("%s->value", on[i].name)));
			reads += strstr(text, va("RM_Effect(%s)", on[i].name)) != NULL;
			free(text);
		}
		T_EQ_INT(reads, 1);
		T_CHECK(!rm_pres_row(RM_PRES_STOCK, on[i].name, NULL) && !rm_pres_row(RM_PRES_ENHANCED, on[i].name, NULL));
		T_CHECK(!rm_pres_row(RM_PRES_RTPRIMARY, on[i].name, NULL));
		T_CHECK(rm_pres_row(RM_PRES_RETRO, on[i].name, &v) && v == 0);
	}
	free(doc);
}

/* the same through a config.cfg on the disk: each start is a process of its own, which loads the file as the engine does,
   and writes it at its end; visit: an older version of the game shares the file, and its OpenGL 3.2 renderer has
   registered what is its own; no renderer: the one that the file names, and removed: the start says that it is gone;
   fails: the renderer that does not start; linked: a static build with this one */
typedef struct { const char *renderer, *lines, *want; qboolean visit, removed; const char *fails, *linked; } gsrun_t;
static char gs_run_said[16384];	/* the text of the last run */
qboolean cmds_CL_WriteConfiguration(void);	/* cl_main.c, in stub_client_cmds.c */
#undef Key_Init
void Key_Init(void);	/* the suite's keys, whose binds it writes, and not this file's */
extern char datadir[MAX_OSPATH];
extern qboolean is_portable;

static const char *gs_run_game;	/* "+set game" of the runs, or NULL */

/* an engine's start up to its configuration, from gs_run/data and with gs_run as the home directory */
static void
gs_engine_files(void)
{
	char home[MAX_OSPATH];

	t_write_file("gs_run/data/baseq2/.keep", "", 0);
	Com_sprintf(home, sizeof(home), "%s/gs_run", t_tmpdir());
	setenv("HOME", home, 1);
	unsetenv("XDG_DATA_HOME");
	is_portable = false;
	Sys_ForgetHomeDir();
	FS_ShutdownFilesystem();
	if (gs_run_game)
	{
		Cvar_FullSet("game", gs_run_game, CVAR_LATCH | CVAR_SERVERINFO);
	}
	Com_sprintf(datadir, sizeof(datadir), "%s/data", home);
	FS_InitFilesystem();
	Key_Init();
	cls.state = ca_disconnected;
	Qcommon_ExecConfigs(true);
	T_CHECK(Qcommon_ConfigMayBeWritten());
}

static void
GsEngineRun(void *arg)
{
	static const char *const names[][2] = { { "gl3_particle_size", "40" }, { "gl3_intensity", "1.5" },
		{ "gl1_particle_size", "40" }, { "gl1_intensity", "2" }, { "vid_gl3_taken", "0" },
		{ "r_particle_fade", "1.2" }, { "r_2d_brightness", "1" }, { "r_water_ripple", "1" } };
	const gsrun_t *run = arg;

	/* a process that has nothing of these but what the files say: as if a line creates them, none is saved yet */
	gs_open("mylib2");
	for (int i = 0; i < ARRLEN(names); i++)
	{
		Cvar_Get(names[i][0], names[i][1], 0)->flags = 0;
		Cvar_Set(names[i][0], names[i][1]);
	}
	gs_engine_files();

	/* the renderer that starts registers its own */
	vid_loaded_renderer[0] = '\0';
	if (run->renderer)
	{
		Cvar_Set("vid_renderer", run->renderer);
	}
	gs_fails = run->fails;
	gs_fails_with = "vid_renderer";
	Q_strlcpy(gs_linked, run->linked ? run->linked : "", sizeof(gs_linked));
	gs_restart();
	Cvar_Get("gl1_particle_size", "40", CVAR_ARCHIVE);
	Cvar_Get("gl1_intensity", "2", CVAR_ARCHIVE);
	if (run->visit)
	{
		Cvar_Get("gl3_particle_size", "40", CVAR_ARCHIVE);
		Cvar_Get("gl3_intensity", "1.5", CVAR_ARCHIVE);
	}
	T_EQ_STR(va("%s %s", Cvar_VariableString("gl1_particle_size"), Cvar_VariableString("gl1_intensity")), run->want);
	if (run->lines)
	{
		gs_line(false, run->lines);
	}
	T_CHECK(cmds_CL_WriteConfiguration());
}

static void
gs_runs(const gsrun_t *runs, int n)
{
	for (int i = 0; i < n; i++)
	{
		const int status = t_expect_exit(GsEngineRun, (void *)&runs[i], gs_run_said, sizeof(gs_run_said));

		if (status)
		{
			t_fail(__FILE__, __LINE__, "run %d: exit status %d: %s", i, status, gs_run_said);
		}
		T_EQ_INT(strstr(gs_run_said, "was removed") != NULL, runs[i].removed);
	}
}

static void
gs_run_file(const char *name, const char *text)
{
	char path[64];

	/* text may be va()'s */
	Com_sprintf(path, sizeof(path), "gs_run/data/baseq2/%s", name);
	t_write_file(path, text, (int)strlen(text));
}

TEST(old_renderers_settings_are_taken_over_once)
{
	/* the player puts one back, visits the OpenGL 3.2 renderer of an older version, resets, starts with another: nothing
	   comes again */
	static const gsrun_t visits[] = {
		{ "metal", "set gl1_particle_size 40\n", "60 1.8", true },
		{ "metal", NULL, "40 1.8", true },
		{ "mylib2", "set gl3_particle_size 70\n", "40 1.8", true },
		{ "mylib2", NULL, "40 1.8", true },
		{ "metal", "resetall\n", "40 1.8", true },
		{ "metal", NULL, "40 2", true },
		{ "metal", "set vid_gl3_taken 0\nset gl3_particle_size 80\n", "40 2", true },
		{ "metal", NULL, "80 2", false },	/* the player asked for it */
	};
	/* an autoexec.cfg sets them at every start */
	static const gsrun_t autoexec[] = {
		{ "metal", "set gl1_particle_size 40\n", "60 2", false }, { "metal", "resetall\n", "40 2", false },
		{ "metal", NULL, "40 2", false },
	};
	/* nothing to take at the first start is an end of it too */
	static const gsrun_t none[] = {
		{ "metal", "set gl3_particle_size 60\n", "40 2", true }, { "metal", NULL, "40 2", false },
	};
	const char *const home = "gs_run/" T_HOME_FOLDER "/baseq2/config.cfg";

	gs_run_file("config.cfg", "set gl3_particle_size \"60\"\nset gl3_intensity \"1.8\"\n");
	gs_runs(visits, ARRLEN(visits));

	T_CHECK(!remove(va("%s/%s", t_tmpdir(), home)));
	gs_run_file("config.cfg", "");
	gs_run_file("autoexec.cfg", "set gl3_particle_size 60\n");
	gs_runs(autoexec, ARRLEN(autoexec));

	T_CHECK(!remove(va("%s/%s", t_tmpdir(), home)));
	gs_run_file("autoexec.cfg", "");
	gs_runs(none, ARRLEN(none));
}

/* the config.cfg that the last run wrote */
static const char *
gs_run_saved(void)
{
	static char text[65536];
	FILE *f = fopen(va("%s/gs_run/" T_HOME_FOLDER "/baseq2/config.cfg", t_tmpdir()), "r");

	T_REQUIRE(f != NULL);
	text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
	fclose(f);
	return text;
}

/*
 * TASK379, AR-3 of the review of 2026-12-27: the limit that doc/040_cvarlist.md names at vid_gl3_taken, and what it costs. A
 * mod's config.cfg from before the mark has its OpenGL 3.2 settings taken over by a start in the mod. Entered in a running
 * game, they are not, and the file that is written there has the mark and none of them: they are gone, but for one that is
 * typed again. Not a wish: who mends it changes this test.
 */
TEST(old_renderers_settings_of_a_mod_that_a_running_game_enters)
{
	static const char *const old = "set gl3_particle_size \"60\"\nset gl3_intensity \"1.8\"\n"
		"set gl3_particle_fade_factor \"3\"\nset gl3_intensity_2D \"2\"\nset gl3_usefbo \"0\"\n";
	static const gsrun_t in_mod[] = { { "metal", NULL, "60 1.8" }, { "metal", NULL, "60 1.8" } };
	static const gsrun_t enters = { "metal", "set game gsmod\n", "40 2" };
	static const gsrun_t after = { "metal", NULL, "40 2" };
	const char *const mods = va("%s/gs_run/" T_HOME_FOLDER "/gsmod/config.cfg", t_tmpdir());
	char home[MAX_OSPATH], saved[MAX_OSPATH];
	static char text[65536];
	FILE *f;

	Q_strlcpy(saved, mods, sizeof(saved));
	Com_sprintf(home, sizeof(home), "%s/gs_run/" T_HOME_FOLDER "/baseq2/config.cfg", t_tmpdir());
	remove(home);
	gs_run_file("autoexec.cfg", "");
	gs_run_file("config.cfg", "");
	t_write_file("gs_run/data/gsmod/config.cfg", old, (int)strlen(old));

	gs_run_game = "gsmod";
	gs_runs(in_mod, ARRLEN(in_mod));
	T_CHECK(!remove(saved));

	gs_run_game = NULL;
	gs_runs(&enters, 1);
	T_REQUIRE((f = fopen(saved, "r")) != NULL);
	text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
	fclose(f);
	T_CHECK(strstr(text, "set vid_gl3_taken \"1\"") != NULL);
	for (int i = 0; i < (int)ARRLEN(taken_over); i++)
	{
		T_CHECK(!strstr(text, va("set %s ", taken_over[i].old)));
	}

	gs_run_game = "gsmod";
	gs_runs(&after, 1);
	gs_run_game = NULL;
	remove(saved);
	remove(home);
}

/* TASK382: Metal does not start at the one start that takes the settings over: the engine ends with the configuration as it
   was, so the next start has them. And they are saved again by a start with a library of the player's own */
TEST(old_renderers_settings_are_kept_where_metal_does_not_start)
{
	static const gsrun_t fails = { NULL, NULL, "60 2", false, true, "" };
	static const gsrun_t starts[] = {
		{ NULL, NULL, "60 2", false, true, NULL },
		{ "mylib", NULL, "60 2", false, false, NULL },
		{ "metal", NULL, "60 2", false, false, NULL },
	};
	static const char *const want[] = { "set r_particle_fade \"3\"", "set r_2d_brightness \"2\"",
		"set r_water_ripple \"0\"", "set gl1_particle_size \"60\"", "set vid_gl3_taken \"1\"" };
	const char *const home = "gs_run/" T_HOME_FOLDER "/baseq2/config.cfg";

	remove(va("%s/%s", t_tmpdir(), home));
	gs_run_file("autoexec.cfg", "");
	gs_run_file("config.cfg", "set vid_renderer \"gl3\"\nset gl3_particle_size \"60\"\n"
			"set gl3_particle_fade_factor \"3\"\nset gl3_intensity_2D \"2\"\nset gl3_usefbo \"0\"\n");
	T_CHECK(t_expect_exit(GsEngineRun, (void *)&fails, gs_run_said, sizeof(gs_run_said)) > 0);
	T_CHECK(strstr(gs_run_said, "cannot start its graphics") != NULL);
	T_CHECK(access(va("%s/%s", t_tmpdir(), home), F_OK) != 0);
	for (int i = 0; i < (int)ARRLEN(starts); i++)
	{
		gs_runs(&starts[i], 1);
		for (int k = 0; k < (int)ARRLEN(want); k++)
		{
			if (!strstr(gs_run_saved(), want[k]))
			{
				t_fail(__FILE__, __LINE__, "start %d: not saved: %s", i, want[k]);
			}
		}
	}
	remove(va("%s/%s", t_tmpdir(), home));
}

/* TASK382: a player straight from a version whose renderer was OpenGL 3.2. The config.cfg names it and has its settings:
   Metal starts and has them, the player is told once, and the next config.cfg has neither the old name nor an old line.
   In VID_CheckChanges the new name comes before the take-over, which is for Metal alone. */
TEST(a_player_from_the_removed_renderer_keeps_their_settings)
{
	static const gsrun_t starts[] = {
		{ NULL, NULL, "60 1.8", false, true },
		{ NULL, "set gl1_particle_size 40\n", "60 1.8", false, false },
		{ NULL, NULL, "40 1.8", false, false },
	};
	const char *const home = "gs_run/" T_HOME_FOLDER "/baseq2/config.cfg";

	remove(va("%s/%s", t_tmpdir(), home));
	gs_run_file("autoexec.cfg", "");
	gs_run_file("config.cfg", "set vid_renderer \"gl3\"\nset gl3_particle_size \"60\"\nset gl3_intensity \"1.8\"\n");
	for (int i = 0; i < (int)ARRLEN(starts); i++)
	{
		const char *text;

		gs_runs(&starts[i], 1);
		text = gs_run_saved();
		T_CHECK(strstr(text, "set vid_renderer \"metal\"") != NULL);
		T_CHECK(strstr(text, "set gl1_intensity \"1.8\"") != NULL);
		T_CHECK(strstr(text, "set vid_gl3_taken \"1\"") != NULL);
		T_CHECK(!strstr(text, "gl3_particle_size") && !strstr(text, "gl3_intensity"));
	}
	remove(va("%s/%s", t_tmpdir(), home));
}

/* TASK382: a static build shares config.cfg with the normal one, and leaves the renderer that it names as it is, a removed
   one too. What the player had for OpenGL 3.2 is Metal's there too, as on iOS. The
   normal build then finds the name, says once that it is gone, and starts Metal. */
TEST(a_static_build_leaves_the_saved_renderer)
{
	static const struct { gsrun_t run; const char *taken; } builds[] = {
		{ { NULL, NULL, "60 1.8", false, false, NULL, "metal" }, "set vid_gl3_taken \"1\"" },
	};
	static const char *const old[] = { "gl1", "gl3", "soft" };
	const char *const home = "gs_run/" T_HOME_FOLDER "/baseq2/config.cfg";

	for (int i = 0; i < (int)ARRLEN(old); i++)
	{
		const gsrun_t normal = { NULL, NULL, builds[0].run.want, false, true };
		char want[64];

		Com_sprintf(want, sizeof(want), "set vid_renderer \"%s\"", old[i]);
		remove(va("%s/%s", t_tmpdir(), home));
		gs_run_file("autoexec.cfg", "");
		gs_run_file("config.cfg", va("%s\nset gl3_particle_size \"60\"\nset gl3_intensity \"1.8\"\n", want));
		for (int start = 0; start < 2; start++)
		{
			gs_runs(&builds[0].run, 1);
			T_CHECK(strstr(gs_run_saved(), want) != NULL);
			T_CHECK(strstr(gs_run_saved(), builds[0].taken) != NULL);
		}
		gs_runs(&normal, 1);
		T_CHECK(strstr(gs_run_saved(), "set vid_renderer \"metal\"") != NULL);
	}
	remove(va("%s/%s", t_tmpdir(), home));
}

/* TASK382: every setting that only the OpenGL renderers, the layer that ran one on Metal and the software renderer
   registered, each with a value that is not its default. The names are those of the tag last-four-renderers: what
     git grep -hE 'Cvar_Get ?\( ?"' last-four-renderers -- src/client/refresh/gl1 src/client/refresh/gl3 src/client/refresh/soft
   finds outside a comment and no file in src registers now, which the test looks up. TASK410: and those that only the
   search for settings read, which it registered itself but for the last, the renderer's. */
static const char *const gs_gone[][2] = {
	{ "gl_drawbuffer", "GL_FRONT" }, { "gl_finish", "1" }, { "gl_nobind", "1" }, { "gl_showbbox", "1" },
	{ "gl_showtris", "1" }, { "gl1_multitexture", "0" }, { "gl1_picmip", "2" }, { "gl1_round_down", "0" },
	{ "gl1_saturatelighting", "1" }, { "gl1_stereo", "2" }, { "gl1_stereo_anaglyph_colors", "gm" },
	{ "gl1_stereo_convergence", "2" }, { "gl1_stereo_separation", "3" }, { "gl1_texturealphamode", "GL_RGBA2" },
	{ "gl1_texturesolidmode", "GL_RGB4" }, { "gl1_tilerendering", "1" }, { "gl1_ztrick", "1" },
	{ "gl3_debugcontext", "1" }, { "gl3_intensity", "1.8" }, { "gl3_intensity_2D", "2" }, { "gl3_libgl", "libGL.dylib" },
	{ "gl3_overbrightbits", "2" }, { "gl3_particle_fade_factor", "3" }, { "gl3_particle_size", "60" },
	{ "gl3_particle_square", "1" }, { "gl3_show_draw_stats", "1" }, { "gl3_usefbo", "0" }, { "r_palettedtextures", "1" },
	{ "r_dspeeds", "1" }, { "r_palettedtexture", "1" }, { "r_speeds", "1" }, { "sw_clearcolor", "3" },
	{ "sw_colorlight", "1" }, { "sw_custom_particles", "1" }, { "sw_drawflat", "1" }, { "sw_draworder", "1" },
	{ "sw_gunzposition", "9" }, { "sw_mipcap", "1" }, { "sw_mipscale", "0" }, { "sw_overbrightbits", "0" },
	{ "sw_partialrefresh", "1" }, { "sw_polymodelstats", "1" }, { "sw_stipplealpha", "1" },
	{ "sw_surfcacheoverride", "1" }, { "sw_texture_filtering", "1" }, { "sw_waterwarp", "0" },
	{ "optimize_rank", "hdr rt" }, { "optimize_target", "90" }, { "optimize_stat", "mean" }, { "optimize_rounds", "5" },
	{ "optimize_seconds", "120" }, { "optimize_warmup", "1" }, { "metal_rt_cost", "shadows=1.000" }
};

/* the same with none of them: two starts, whose text and config.cfg are what the starts with them are compared with */
static void
gs_two_starts(const char *config, const gsrun_t starts[2], char *said, char *saved, size_t len)
{
	gs_run_file("config.cfg", config);
	gs_run_file("autoexec.cfg", "");
	remove(va("%s/gs_run/" T_HOME_FOLDER "/baseq2/config.cfg", t_tmpdir()));
	for (int i = 0; i < 2; i++)
	{
		gs_runs(&starts[i], 1);
		for (int k = 0; k < (int)ARRLEN(gs_gone); k++)
		{
			if (strstr(gs_run_saved(), va("%s ", gs_gone[k][0])) || strstr(gs_run_said, gs_gone[k][0]))
			{
				t_fail(__FILE__, __LINE__, "start %d: %s is saved again, or in the text: %s", i, gs_gone[k][0], gs_run_said);
			}
		}
	}
	Q_strlcpy(said, gs_run_said, len);
	Q_strlcpy(saved, gs_run_saved(), len);
}

TEST(every_old_setting_does_no_harm)
{
	/* what a player has besides them, none at its default */
	static const char others[] = "set vid_gamma \"1.3\"\nset r_mode \"6\"\nset r_anisotropic \"8\"\nset r_vsync \"1\"\n"
			"set gl1_overbrightbits \"2\"\nset gl1_minlight \"16\"\nset gl3_colorlight \"1\"\nset r_hudscale \"2\"\n";
	/* the six that Metal takes over are the only ones that move */
	static const char *const moved[][2] = { { "set gl1_particle_size \"40\"", "set gl1_particle_size \"60\"" },
		{ "set gl1_intensity \"2\"", "set gl1_intensity \"1.8\"" },
		{ "set r_particle_fade \"1.2\"", "set r_particle_fade \"3\"" },
		{ "set r_2d_brightness \"1\"", "set r_2d_brightness \"2\"" },
		{ "set r_water_ripple \"1\"", "set r_water_ripple \"0\"" },
		{ NULL, "set gl1_particle_square \"1\"" } };	/* this process had it from no file and no renderer before */
	static const gsrun_t clean[2] = { { NULL, NULL, "40 2" }, { NULL, NULL, "40 2" } };
	static const gsrun_t old[2] = { { NULL, NULL, "60 1.8", false, true }, { NULL, NULL, "60 1.8" } };
	static char said[2][65536], saved[2][65536];
	static const char *const refs[] = { "gl1", "gl3", "soft" };
	char config[8192], line[256];
	FILE *f = popen("grep -rhoE 'Cvar_Get ?\\( ?\"[A-Za-z0-9_]+\"' src", "r");
	int registered = 0, lines[2] = { 0, 0 };

	/* no file of src, those of Metal too, which are not linked here, registers one */
	T_REQUIRE(f != NULL);
	while (fgets(line, sizeof(line), f))
	{
		registered++;
		for (int i = 0; i < (int)ARRLEN(gs_gone); i++)
		{
			T_CHECK(!strstr(line, va("\"%s\"", gs_gone[i][0])));
		}
	}
	T_CHECK(!pclose(f) && registered > 300);

	gs_two_starts(va("set vid_renderer \"metal\"\n%s", others), clean, said[0], saved[0], sizeof(said[0]));
	for (int r = 0; r < (int)ARRLEN(refs); r++)
	{
		Com_sprintf(config, sizeof(config), "set vid_renderer \"%s\"\n%s", refs[r], others);
		for (int i = 0; i < (int)ARRLEN(gs_gone); i++)
		{
			Q_strlcat(config, va("set %s \"%s\"\n", gs_gone[i][0], gs_gone[i][1]), sizeof(config));
		}
		T_REQUIRE(strlen(config) < sizeof(config) - 1);
		gs_two_starts(config, old, said[1], saved[1], sizeof(said[1]));
		T_EQ_STR(said[1], said[0]);	/* the second start has nothing to say */

		/* each line of one file is in the other, or one that moved */
		lines[0] = lines[1] = 0;
		for (int side = 0; side < 2; side++)
		{
			for (const char *at = saved[side], *end; (end = strchr(at, '\n')) != NULL; at = end + 1)
			{
				qboolean ok = false;

				Com_sprintf(line, sizeof(line), "%.*s\n", (int)(end - at), at);
				for (int i = 0; i < (int)ARRLEN(moved); i++)
				{
					if (moved[i][side] && !strcmp(line, va("%s\n", moved[i][side])))
					{
						lines[side]++;
						ok = true;
					}
				}
				if (!ok && !strstr(saved[!side], line))
				{
					t_fail(__FILE__, __LINE__, "%s: only in the file %s the old settings: %s", refs[r],
						side ? "with" : "without", line);
				}
			}
		}
		T_EQ_INT(lines[0], 5);
		T_EQ_INT(lines[1], 6);
	}
	remove(va("%s/gs_run/" T_HOME_FOLDER "/baseq2/config.cfg", t_tmpdir()));
}

/* TASK382: a process where nothing but config.cfg can have named a renderer: want is the one that starts */
static void
GsFirstStart(void *want)
{
	gs_open("mylib2");
	for (cvar_t **at = &cvar_vars; *at; at = &(*at)->next)
	{
		if (*at == vid_renderer)
		{
			*at = vid_renderer->next;
			break;
		}
	}
	T_REQUIRE(Cvar_FindVar("vid_renderer") == NULL);
	gs_engine_files();
	vid_loaded_renderer[0] = '\0';
	vid_renderer = Cvar_Get("vid_renderer", VID_DEFAULT_RENDERER, CVAR_ARCHIVE);	/* as VID_Init */
	gs_restart();
	T_EQ_STR(gs_loads, va("%s ", (const char *)want));
	T_EQ_STR(vid_loaded_renderer, want);
	T_EQ_STR(gs_saved("vid_renderer"), want);
}

/* a new player has Metal, and a config.cfg that names a library of the player's own keeps it */
TEST(a_new_player_starts_in_metal)
{
	static char want[] = "metal";
	static const char line[] = "vid_renderer = Cvar_Get(\"vid_renderer\", VID_DEFAULT_RENDERER, CVAR_ARCHIVE);";
	char out[16384];
	char *const text = gs_file("src/client/vid/vid.c");
	const char *at = strstr(text, "\nVID_Init(void)\n{"), *reg;

	remove(va("%s/gs_run/" T_HOME_FOLDER "/baseq2/config.cfg", t_tmpdir()));
	gs_run_file("autoexec.cfg", "");
	gs_run_file("config.cfg", "");
	if (t_expect_exit(GsFirstStart, want, out, sizeof(out)))
	{
		t_fail(__FILE__, __LINE__, "an empty configuration: %s", out);
	}
	remove(va("%s/gs_run/data/baseq2/config.cfg", t_tmpdir()));
	T_CHECK(access(va("%s/gs_run/data/baseq2/config.cfg", t_tmpdir()), F_OK) != 0);
	if (t_expect_exit(GsFirstStart, want, out, sizeof(out)))
	{
		t_fail(__FILE__, __LINE__, "no file: %s", out);
	}
	gs_run_file("config.cfg", "set vid_renderer \"mylib\"\n");
	if (t_expect_exit(GsFirstStart, "mylib", out, sizeof(out)))
	{
		t_fail(__FILE__, __LINE__, "mylib in config.cfg: %s", out);
	}

	/* vid.c is not linked: that VID_Init registers it with the line used above, before the renderer starts, is read */
	T_REQUIRE(at != NULL);
	reg = strstr(at, line);
	T_CHECK(reg && reg < strstr(at, "\tVID_CheckChanges();") && strstr(at, "\tVID_CheckChanges();") < strstr(at, "\n}"));
	free(text);
}

/* the renderer that is to run after a "no" or the end of the time, the old one or the one that the player's line chose
   meanwhile, is another one by then or does not start: a box says which one runs */
TEST(try_another_renderer_after_a_no_is_said)
{
	static const struct { int mask; const char *line, *fails, *now, *said; } cases[] = {
		{ 2, NULL, "metal", "mylib2 6 0 ", "The renderer is another one now:\nmylib2" },
		{ 6, NULL, "metal", "mylib2 6 0 ", "The renderer is another one now:\nmylib2" },
		{ 2, "set vid_renderer mylib\n", "mylib", "metal 6 0 ", "The renderer is another one now:\nmetal" },
		{ 2, "set vid_renderer mylib\n", NULL, "mylib 6 0 ", "" },
	};

	for (int c = 0; c < 2 * (int)ARRLEN(cases); c++)
	{
		gs_try(cases[c / 2].mask);
		if (cases[c / 2].line)
		{
			gs_line(false, cases[c / 2].line);
		}
		gs_fails = cases[c / 2].line ? cases[c / 2].fails : NULL;
		gs_named = cases[c / 2].line ? NULL : cases[c / 2].fails;
		gs_fails_with = "vid_renderer";
		if (c & 1)
		{
			gs_item(GS_NO, true);
		}
		cls.realtime += 15000;
		gs_frame();
		T_CHECK(!gs_asks());
		T_EQ_INT(gs_restarts, 2);
		T_EQ_STR(gs_screen(false), cases[c / 2].now);
		T_EQ_STR(gs_said, cases[c / 2].said);
	}
	gs_teardown();
}

/* what a server's line does while the question waits: it is no "yes" (one that closes the page is the "no", above),
   gives no more time, and what it wrote is gone with a "no"; a value that was a server's before is a server's again, and is not saved as the player's */
TEST(try_a_server_does_not_answer)
{
	gs_try(2);
	gs_line(true, "set r_mode 2\nset vid_renderer mylib\nset vid_fullscreen 1\n");
	VID_Restart_f();
	cls.realtime += 14000;
	gs_frame();
	T_EQ_INT(gs_restarts, 2);
	T_CHECK(gs_asks());
	T_EQ_STR(gs_screen(true), GS_OLD);
	cls.realtime += 1000;
	gs_frame();
	T_EQ_STR(gs_screen(false), GS_OLD);
	T_EQ_STR(gs_screen(true), GS_OLD);

	/* the page closed from inside its line: the player's value is not the server's for that */
	gs_try(6);
	gs_line(true, "t_gs_open\n");
	T_EQ_STR(gs_screen(true), GS_OLD);
	gs_frame();
	T_EQ_STR(gs_screen(true), GS_OLD);

	/* and from inside a line of the player's a server's old mode is not the player's */
	for (int yes = 0; yes < 2; yes++)
	{
		gs_move(0);
		gs_set(true, "r_mode", "8");
		gs_restart();
		gs_step("fullscreen", 1);
		gs_restarts = 0;
		gs_item("apply", true);
		gs_frame();
		gs_frame();
		T_CHECK(gs_asks());
		T_EQ_STR(gs_screen(false), "metal 8 1 ");
		if (yes)
		{
			gs_item(GS_YES, true);
		}
		else
		{
			gs_line(false, "t_gs_close\n");
		}
		gs_frame();
		T_EQ_STR(gs_screen(false), yes ? "metal 8 1 " : "metal 8 0 ");
		T_EQ_STR(gs_saved("r_mode"), GS_UNSAVED);
		T_EQ_STR(gs_saved("vid_fullscreen"), yes ? "1" : "0");
		gs_set(false, "r_mode", "4");
	}
	gs_teardown();
}

/* the mode and fullscreen: each value, "s" after a server's with the player's own one under it, and what config.cfg has */
static const char *
gs_pair(void)
{
	static char text[256];

	text[0] = '\0';
	for (int i = 1; i < 3; i++)
	{
		const char *cv = gs_three[i];

		Q_strlcat(text, va("%s%s%s ", Cvar_VariableString(cv), Cvar_ServerWrote(cv) ? "s" : "", Cvar_OwnUnder(cv).value),
			sizeof(text));
	}
	Q_strlcat(text, va("| %s ", gs_saved("r_mode")), sizeof(text));
	Q_strlcat(text, gs_saved("vid_fullscreen"), sizeof(text));
	return text;
}

/* FIX547: the resolution and fullscreen are decided from the player's own two, whatever a server has in force of either;
   a "no" and the end of the time bring back both, with what lies under them */
TEST(try_a_pair_beside_a_servers_half)
{
#define GS_NOT GS_UNSAVED
	static const struct { const char *full, *servers_full, *servers_mode; qboolean later;	/* no restart since the server's */
		const char *item; int dir; const char *yes, *no; } cases[] = {
		{ "1", "2", NULL, false, "resolution", 1, "7 2s1 | 7 " GS_NOT, "6 2s1 | 6 " GS_NOT },
		{ "0", "2", NULL, false, "resolution", 1, "7 2s0 | 7 " GS_NOT, "6 2s0 | 6 " GS_NOT },
		{ "1", "2", "8", false, "resolution", 1, "9 2s1 | 9 " GS_NOT, "8s6 2s1 | " GS_NOT " " GS_NOT },
		/* a "no" is to the picture that ran: the player's own fullscreen */
		{ "1", "2", NULL, true, "resolution", 1, "7 2s1 | 7 " GS_NOT, "6 1 | 6 1" },
		/* the player's own is 2, or they choose it now: the desktop's size, theirs where a server has it already too */
		{ "2", NULL, NULL, false, "resolution", 1, "-2 2 | -2 2", "6 2 | 6 2" },
		{ "2", "1", NULL, false, "resolution", 1, "-2 1s2 | -2 " GS_NOT, "6 1s2 | 6 " GS_NOT },
		{ "1", NULL, "8", false, "fullscreen", 1, "-2 2 | -2 2", "8s6 1 | " GS_NOT " 1" },
		{ "1", NULL, "-2", false, "fullscreen", 1, "-2 2 | -2 2", "-2s6 1 | " GS_NOT " 1" },
		/* another one leaves the server's resolution, with the own one under it */
		{ "0", NULL, "8", false, "fullscreen", 1, "8s6 1 | " GS_NOT " 1", "8s6 0 | " GS_NOT " 0" },
		{ "0", "2", NULL, false, "fullscreen", -1, "6 1 | 6 1", "6 2s0 | 6 " GS_NOT },
	};
	static const char *const ways[] = { "yes", "no", "time" };

	for (int c = 0; c < (int)ARRLEN(cases) * 3; c++)
	{
		gs_full = cases[c / 3].full;
		gs_move(0);
		gs_full = "0";
		if (cases[c / 3].servers_full)
		{
			gs_set(true, "vid_fullscreen", cases[c / 3].servers_full);
		}
		if (cases[c / 3].servers_mode)
		{
			gs_set(true, "r_mode", cases[c / 3].servers_mode);
		}
		if (!cases[c / 3].later)
		{
			gs_restart();
			T_EQ_STR(gs_pair(), cases[c / 3].no);
		}
		gs_restarts = 0;
		gs_step(cases[c / 3].item, cases[c / 3].dir);
		gs_item("apply", true);
		gs_frame();
		gs_frame();
		T_CHECK(gs_asks());
		T_EQ_INT(gs_restarts, 1);
		T_EQ_STR(strchr(gs_pair(), '|'), strchr(cases[c / 3].no, '|'));	/* no answer yet, so the old ones are saved */
		if (c % 3 < 2)
		{
			gs_item((c % 3) ? GS_NO : GS_YES, true);
		}
		else
		{
			cls.realtime += 15000;
		}
		gs_frame();
		cls.realtime += 60000;
		gs_frame();
		if (strcmp(gs_pair(), (c % 3) ? cases[c / 3].no : cases[c / 3].yes))
		{
			t_fail(__FILE__, __LINE__, "case %d, %s: got \"%s\", want \"%s\"", c / 3, ways[c % 3], gs_pair(),
				(c % 3) ? cases[c / 3].no : cases[c / 3].yes);
		}
		T_EQ_INT(gs_restarts, (c % 3) ? 2 : 1);
		T_EQ_STR(gs_said, "");
	}
	gs_teardown();
#undef GS_NOT
}

/* a "yes" is to what the player tried: theirs, and saved, also when a server's line wrote the same value meanwhile; a
   server's own value stays the server's, one that ran before the page and one that it restarted the renderer with */
TEST(try_yes_is_for_what_was_tried)
{
	static const char *const same[] = { NULL, "set r_mode 8\nset r_mode 7\n", "set vid_fullscreen 1\n" };

	for (int i = 1; i < 3; i++)
	{
		gs_try(1 << i);
		gs_line(true, same[i]);
		T_EQ_STR(gs_screen(true), GS_OLD);
		gs_item(GS_YES, true);
		gs_frame();
		T_EQ_STR(gs_screen(false), gs_moved(1 << i));
		T_EQ_STR(gs_screen(true), gs_moved(1 << i));
	}
	gs_try(2);
	gs_line(true, "set r_mode 8\n");
	VID_Restart_f();
	gs_frame();
	gs_item(GS_YES, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), "metal 8 0 ");
	T_EQ_STR(gs_saved("r_mode"), GS_UNSAVED);
	gs_teardown();
}

/* a server's mode runs, and the player then set their own: a "no" brings no server's value back over it */
TEST(try_no_brings_no_servers_value_over_the_players)
{
	gs_move(0);
	gs_set(true, "r_mode", "2");
	gs_restart();
	gs_line(false, "set r_mode 6\n");
	gs_step("fullscreen", 1);
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_CHECK(gs_asks());
	T_EQ_STR(gs_screen(true), GS_OLD);
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), GS_OLD);
	T_EQ_STR(gs_screen(true), GS_OLD);
	gs_teardown();
}

/* a line of the player's own after the page was opened is newer than what the page shows, and than the question */
TEST(try_the_players_own_line_stands)
{
	gs_move(4);
	gs_line(false, "set r_mode 9\n");
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_EQ_STR(gs_screen(false), "metal 9 1 ");
	gs_line(false, "set r_mode 10\n");
	T_EQ_STR(gs_screen(true), "metal 10 0 ");
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), "metal 10 0 ");

	/* the console, a configuration file or a server, with no "apply": no question, and nothing goes back */
	gs_move(0);
	gs_line(false, "set r_mode 9\nset vid_renderer mylib2\n");
	VID_Restart_f();
	gs_frame();
	cls.realtime += 60000;
	gs_frame();
	T_CHECK(!gs_asks());
	T_EQ_STR(gs_screen(false), "mylib2 9 0 ");
	T_EQ_INT(gs_restarts, 1);

	/* a mode set there that has not run yet: "apply" of another item runs it, "no" brings back the one that ran */
	gs_move(4);
	gs_line(false, "set r_mode 9\n");
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_EQ_STR(gs_screen(false), "metal 9 1 ");
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), GS_OLD);
	gs_teardown();
}

/* FIX504: a server changes the game directory while the question waits, which writes config.cfg with the old three and
   runs it as the player's text, and the restart that follows starts another renderer or gets no window: the old three
   come back, and are what is saved all the time */
TEST(try_the_game_directory_changes_while_it_asks)
{
	static const struct { const char *full, *item; int step; } cases[] = {
		{ "1", "fullscreen", 1 }, { "2", "fullscreen", -1 }, { "1", "resolution", 1 },
	};

	for (int c = 0; c < 2 * (int)ARRLEN(cases); c++)
	{
		char old[32];

		Q_strlcpy(old, va("metal 6 %s ", cases[c / 2].full), sizeof(old));
		gs_full = cases[c / 2].full;
		gs_move(0);
		gs_full = "0";
		gs_step(cases[c / 2].item, cases[c / 2].step);
		gs_item("apply", true);
		gs_frame();
		gs_frame();
		T_CHECK(gs_asks());
		gs_write();
		gs_line(false, gs_buf);
		gs_no_window = true;
		VID_Restart_f();
		gs_frame();
		T_CHECK(gs_asks());
		T_CHECK(strcmp(gs_screen(false), old));
		T_EQ_STR(gs_screen(true), old);
		if (c & 1)
		{
			gs_item(GS_NO, true);
		}
		cls.realtime += 60000;
		gs_frame();
		T_EQ_STR(gs_screen(false), old);
		T_EQ_STR(gs_screen(true), old);
		T_EQ_STR(vid_loaded_renderer, "metal");
	}

	/* the mode that ran was a server's, and the player types it now: theirs, and saved */
	gs_move(0);
	gs_set(true, "r_mode", "8");
	gs_restart();
	M_Menu_Video_f();
	M_Menu_Video_f();
	gs_step("resolution", 1);
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_CHECK(gs_asks());
	gs_line(false, "set r_mode 8\n");
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(true), "metal 8 0 ");
	gs_teardown();
}

/* "apply" with nothing changed: no restart, no question, no value written, a server's stays the server's */
TEST(try_apply_with_nothing_changed)
{
	gs_move(0);
	gs_set(true, "r_mode", "8");
	gs_restart();
	M_Menu_Video_f();
	M_Menu_Video_f();
	gs_restarts = 0;
	gs_item("apply", true);
	gs_frame();
	T_EQ_INT(gs_restarts, 0);
	T_CHECK(gs_menu == &s_video_menu && (gs_item("apply", false)->flags & QMF_GRAYED));
	gs_force_off();
	T_EQ_STR(gs_screen(false), "metal 8 0 ");
	T_EQ_STR(gs_saved("r_mode"), GS_UNSAVED);

	/* moved and moved back */
	gs_move(2);
	gs_step("resolution", -1);
	gs_item("apply", true);
	gs_frame();
	T_EQ_INT(gs_restarts, 0);
	T_EQ_STR(gs_screen(false), GS_OLD);
	gs_force_off();

	/* a fullscreen window has the size of the desktop, whatever mode is shown */
	gs_move(4);
	gs_step("fullscreen", 1);
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_EQ_STR(gs_screen(false), "metal -2 2 ");
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), GS_OLD);
	gs_teardown();
}

/* selected twice before the restart: the second one does nothing, and the page stays open for the question */
TEST(try_apply_twice_in_one_frame)
{
	gs_move(2);
	gs_item("apply", true);
	gs_item("apply", true);
	T_CHECK(gs_menu == &s_video_menu);
	gs_frame();
	gs_frame();
	T_EQ_INT(gs_restarts, 1);
	T_CHECK(gs_asks());
	T_EQ_STR(gs_screen(false), gs_moved(2));
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), GS_OLD);
	gs_teardown();
}

/* the leftovers of slice D: a renderer that fell back is said when the old one was a server's too, the preset's name
   follows HDR, and a value refused at once is not put back inside a line, which would make it the player's */
TEST(try_leftovers_of_slice_d)
{
	gs_commands();
	gs_server_runs("mylib2", "vid_renderer", "metal");
	cls.key_dest = key_menu;
	gs_step("brightness", 1);
	gs_named = "metal";
	gs_fails_at = Cvar_VariableValue("vid_gamma");
	gs_leave();
	T_CHECK(strstr(gs_said, "brightness") != NULL);
	gs_server_runs("metal", "vid_gamma", "1.5");
	cls.key_dest = key_menu;
	gs_step("brightness", 1);
	gs_line(false, "set vid_gamma 2\n");   /* the player's: the server's old value is not put back */
	gs_named = "metal";
	gs_fails_at = 2;
	gs_leave();
	T_EQ_STR(vid_loaded_renderer, "mylib2");
	T_EQ_STR(gs_said, "The renderer is another one now:\nmylib2");
	gs_set(false, "vid_gamma", "1");

	gs_open("metal");
	Cvar_Set("r_hdr_headroom", "4");
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *v = gs_value(VIDGFX_BALANCED, i);

		Cvar_Set(VidRules_GfxRow(i)->cvar, v ? v : "0");
	}
	gs_leave();
	gs_restart();
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
	gs_step(GS_HDR, 1);
	T_EQ_STR(Cvar_VariableString("r_hdr"), "1");
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);

	/* FIX504: nor when the frame that the line draws is the one in which the renderer refuses it, which makes what it
	   writes the player's, the server's old value too; nor where they typed another number before (took is over then,
	   FIX443). And it is the server's again after a refusal in a server's line, or in the frame after any line. */
	static const struct { const char *typed, *before, *inside, *after; qboolean server; } rows[] = {
		{ NULL, "2", NULL, NULL, false }, { NULL, NULL, "4", NULL, false }, { "16", NULL, "4", NULL, false },
		{ NULL, NULL, "4", NULL, true }, { NULL, NULL, "2", NULL, true },
		{ NULL, NULL, NULL, "4", false }, { NULL, NULL, NULL, "2", false }, { NULL, NULL, NULL, "4", true },
	};
	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		gs_server_runs("mylib", "r_anisotropic", "4");
		cls.key_dest = key_menu;
		gs_said[0] = '\0';
		gs_aniso();
		T_CHECK(Menu_SlideItem(gs_menu, 1));
		if (rows[i].typed)
		{
			gs_line(false, va("set r_anisotropic %s\n", rows[i].typed));
			VID_MenuTick();
		}
		if (rows[i].before)
		{
			Cvar_SetByRenderer("r_anisotropic", rows[i].before);	/* the renderer's frame */
		}
		gs_begins = rows[i].inside;
		gs_line(rows[i].server, "t_gs_draw\n");
		gs_begins = NULL;
		/* until the renderer refuses it, the step is the player's (FIX443) */
		T_EQ_STR(gs_saved("r_anisotropic"), rows[i].after ? "8" : GS_UNSAVED);
		T_EQ_STR(gs_said, "");
		if (!rows[i].before)
		{
			VID_MenuTick();	/* the lines of a frame run before the renderer draws it */
		}
		if (rows[i].after)
		{
			Cvar_SetByRenderer("r_anisotropic", rows[i].after);
		}
		gs_menu->draw(gs_menu);
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), "4");
		T_EQ_STR(gs_saved("r_anisotropic"), GS_UNSAVED);
		T_EQ_STR(gs_said, "The renderer does not take this.\nThe old setting is back:\nanisotropy");
		gs_set(false, "r_anisotropic", "0");
	}

	/* the item moved on and back in one frame: the server's number is the player's choice (FIX443), and no refusal */
	gs_server_runs("mylib", "r_anisotropic", "4");
	gs_aniso();
	T_CHECK(Menu_SlideItem(gs_menu, 1) && Menu_SlideItem(gs_menu, -1));
	gs_line(false, "t_gs_draw\n");
	T_EQ_STR(gs_saved("r_anisotropic"), "4");
	gs_set(false, "r_anisotropic", "0");

	/* an old value of the player's own stays theirs, whosever line draws */
	for (int server = 0; server < 2; server++)
	{
		gs_open("mylib");
		gs_leave();
		gs_set(false, "r_anisotropic", "4");
		gs_restart();
		M_Menu_Video_f();
		gs_aniso();
		T_CHECK(Menu_SlideItem(gs_menu, 1));
		gs_begins = "4";
		gs_line(server, "t_gs_draw\n");
		gs_begins = NULL;
		T_EQ_STR(gs_saved("r_anisotropic"), "4");
		VID_MenuTick();
		gs_menu->draw(gs_menu);
		T_EQ_STR(gs_saved("r_anisotropic"), "4");
		gs_set(false, "r_anisotropic", "0");
	}
	gs_teardown();
}

/*
 * TASK379: a line writes a setting in the very frame of a step on its row, before the renderer draws. That is no refusal:
 * the line's value stays, whose it is, over the player's step, and no message comes. draws: a line of the frame draws, as a
 * level's loading does. As the pages are left the step is the player's again (MineLeave).
 */
TEST(vidapply_a_line_in_the_frame_of_a_step_is_no_refusal)
{
	enum { SERVER, GAME, PLAYER, LINES };

	gs_commands();
	for (int n = 0; n < LINES * 2 * 2; n++)
	{
		const int by = n % LINES, draws = n / LINES % 2, servers = n / LINES / 2;
		const int fails = t_failures();

		if (by == PLAYER && draws && !servers)
		{
			continue;	/* not told from a refusal in the line that draws: record 0021 */
		}
		if (servers)
		{
			gs_server_runs("mylib", "r_anisotropic", "4");
		}
		else
		{
			gs_open("mylib");
			gs_leave();
			gs_set(false, "r_anisotropic", "4");
			gs_restart();
			M_Menu_Video_f();
		}
		cls.key_dest = key_menu;
		gs_said[0] = '\0';
		gs_aniso();
		T_CHECK(Menu_SlideItem(gs_menu, 1));
		T_EQ_STR(gs_saved("r_anisotropic"), "8");

		(by == SERVER ? Cbuf_AddServerText : by == GAME ? Cbuf_AddGameText : Cbuf_AddText)("set r_anisotropic 2\n");
		Cbuf_Execute();
		if (draws)
		{
			gs_line(by != PLAYER, "t_gs_draw\n");
		}
		VID_MenuTick();
		gs_menu->draw(gs_menu);
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), "2");
		T_EQ_STR(gs_said, "");
		T_EQ_STR(gs_saved("r_anisotropic"), (by == PLAYER) ? "2" : GS_UNSAVED);
		T_EQ_INT(((const menulist_s *)Menu_ItemAtCursor(gs_menu))->curvalue, 1);	/* and the row shows it */
		T_EQ_STR(Cvar_ServerReplaced("r_anisotropic"), (by == PLAYER) ? "" : "8");
		gs_force_off();
		T_EQ_STR(gs_saved("r_anisotropic"), (by == PLAYER) ? "2" : "8");
		if (t_failures() != fails)
		{
			printf("  line %d, draws %d, over a server's %d\n", by, draws, servers);
		}
		gs_set(false, "r_anisotropic", "0");
	}
	gs_teardown();
}

/*
 * TASK379: the other way round. The renderer refuses the step in a line that draws, and what stands when the page is drawn
 * hides it: a server's line that ran after, or the server's mark that came back with the refusal. The value from before the
 * step is there again, with its owner, and the message says so. own: the player's first, server: a server's over it, typed:
 * the player's line over that; the step goes one up from there.
 */
TEST(vidapply_a_refusal_in_a_line_that_draws_is_not_missed)
{
	static const struct { const char *own, *server, *typed, *step, *refused, *line, *back; } rows[] = {
		{ "4", NULL, NULL, "8", "2", "3", "4" },	/* a server's line over the renderer's number */
		{ "4", NULL, NULL, "8", "1", "16", "4" },
		{ "2", NULL, NULL, "4", "1", "16", "2" },
		{ "4", NULL, NULL, "8", "2", "8", "4" },	/* of the very number of the step */
		{ "9", "4", "8", "16", "4", NULL, "8" },	/* the player's own line had gone over a server's value */
		{ "9", "4", "8", "16", "1", NULL, "8" },
		{ "16", "4", "8", "16", "1", NULL, "8" },	/* and the step is to what lay under that */
		{ "9", "4", "8", "16", "1", "3", "8" },
		{ "9", "4", NULL, "8", "2", "3", "4" },	/* a server's value is back as that server's */
		{ "9", "4", NULL, "8", "2", "8", "4" },	/* and a server's line writes the number of the step over it */
		{ "9", "4", "8", "16", "4", "16", "8" },
	};

	gs_commands();
	for (int n = 0; n < (int)ARRLEN(rows) * 2; n++)
	{
		const int i = n / 2, fails = t_failures();
		const char *const saved = (rows[i].server && !rows[i].typed) ? GS_UNSAVED : rows[i].back;

		gs_open("mylib");
		gs_leave();
		gs_line(false, va("set r_anisotropic %s\n", rows[i].own));
		if (rows[i].server)
		{
			gs_set(true, "r_anisotropic", rows[i].server);
		}
		gs_restart();
		M_Menu_Video_f();
		if (rows[i].typed)
		{
			gs_set(false, "r_anisotropic", rows[i].typed);
		}
		cls.key_dest = key_menu;
		gs_said[0] = '\0';
		gs_aniso();
		T_CHECK(Menu_SlideItem(gs_menu, 1));
		T_EQ_STR(gs_saved("r_anisotropic"), rows[i].step);

		gs_begins = rows[i].refused;
		gs_line(n % 2, "t_gs_draw\n");
		gs_begins = NULL;
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), rows[i].refused);
		if (rows[i].line)
		{
			gs_line(true, va("set r_anisotropic %s\n", rows[i].line));
		}
		VID_MenuTick();
		gs_menu->draw(gs_menu);
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), rows[i].back);
		T_EQ_STR(gs_said, "The renderer does not take this.\nThe old setting is back:\nanisotropy");
		T_EQ_STR(gs_saved("r_anisotropic"), saved);
		gs_force_off();
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), rows[i].back);
		T_EQ_STR(gs_saved("r_anisotropic"), saved);
		if (t_failures() != fails)
		{
			printf("  row %d, a server's line draws %d\n", i, n % 2);
		}
		gs_set(false, "r_anisotropic", "0");
	}
	gs_teardown();
}

/*
 * TASK379: no line draws. A server's line goes over the step, the player's own writes the step's number again, and the
 * renderer refuses that with the very number of the server's line, whose mark comes back with the step under it.
 */
TEST(vidapply_a_refusal_with_a_servers_number_is_not_missed)
{
	gs_commands();
	for (int servers = 0; servers < 2; servers++)
	{
		const char *const saved = servers ? GS_UNSAVED : "4";

		gs_open("mylib");
		gs_leave();
		gs_line(false, va("set r_anisotropic %s\n", servers ? "9" : "4"));
		if (servers)
		{
			gs_set(true, "r_anisotropic", "4");
		}
		gs_restart();
		M_Menu_Video_f();
		cls.key_dest = key_menu;
		gs_said[0] = '\0';
		gs_aniso();
		T_CHECK(Menu_SlideItem(gs_menu, 1));
		gs_line(true, "set r_anisotropic 2\n");
		gs_line(false, "set r_anisotropic 8\n");
		T_EQ_STR(gs_saved("r_anisotropic"), "8");
		VID_MenuTick();
		Cvar_SetByRenderer("r_anisotropic", "2");
		gs_menu->draw(gs_menu);
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), "4");
		T_EQ_STR(gs_said, "The renderer does not take this.\nThe old setting is back:\nanisotropy");
		T_EQ_STR(gs_saved("r_anisotropic"), saved);
		T_EQ_STR(Cvar_ServerReplaced("r_anisotropic"), servers ? "9" : "");
		gs_force_off();
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), "4");
		T_EQ_STR(gs_saved("r_anisotropic"), saved);
		gs_set(false, "r_anisotropic", "0");
	}
	gs_teardown();
}

/*
 * FIX508: the renderer refuses a value of the player's over a server's 4 with
 * no page to put the old one back. How the player wrote it, in what line the
 * renderer draws, what it writes, and what is saved then.
 */
static void GsRefuse_f(void) { Cvar_SetByRenderer("r_anisotropic", gs_begins); }

TEST(renderer_a_refusal_with_no_page)
{
	static const struct { const char *step, *typed, *writes, *saved; } rows[] = {
		{ "1", NULL, "4", GS_UNSAVED },	/* the server's number after a step */
		{ "1", NULL, "2", GS_UNSAVED },	/* a third one, as where the page puts the server's back */
		{ "1", "16", "4", GS_UNSAVED },	/* typed over the step */
		{ NULL, "16", "4", GS_UNSAVED },	/* typed alone */
		{ NULL, "16", "2", "2" },	/* the player's own number, limited: still their setting */
		{ "1", "16", "2", "2" },
		{ "1", "4", "2", "2" },	/* they typed the server's own number: theirs, and limited */
		{ "back", NULL, "2", "2" },	/* the same with the item, one step on and back */
		{ "1", NULL, "8.0", "8.0" },	/* no refusal: the same number */
		{ NULL, NULL, "2", GS_UNSAVED },	/* the server's own, limited */
	};

	gs_commands();
	if (!Cmd_Exists("t_gs_refuse"))
	{
		Cmd_AddCommand("t_gs_refuse", GsRefuse_f);
	}
	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		for (int line = 0; line < 3; line++)	/* in none, the player's and a server's */
		{
			const int fails = t_failures();

			gs_server_runs("mylib", "r_anisotropic", "4");
			if (rows[i].step)
			{
				gs_aniso();
				T_CHECK(Menu_SlideItem(gs_menu, 1));
				if (!strcmp(rows[i].step, "back"))
				{
					T_CHECK(Menu_SlideItem(gs_menu, -1));
				}
				gs_pop();
				gs_item("vertical sync", false);	/* a second item in the same frame */
				T_CHECK(Menu_SlideItem(gs_menu, 1));
				gs_pop();
			}
			if (rows[i].typed)
			{
				gs_line(false, va("set r_anisotropic %s\n", rows[i].typed));
			}
			gs_begins = rows[i].writes;
			if (line)
			{
				gs_line(line == 2, "t_gs_refuse\n");
			}
			else
			{
				GsRefuse_f();
			}
			gs_begins = NULL;
			T_EQ_STR(Cvar_VariableString("r_anisotropic"), rows[i].writes);
			T_EQ_STR(gs_saved("r_anisotropic"), rows[i].saved);
			if (t_failures() != fails)
			{
				printf("  row %d, line %d\n", (int)i, line);
			}
			gs_set(false, "r_anisotropic", "0");
			gs_set(false, "r_vsync", "0");
		}
	}

	/* a value that the renderer has read stands: what it writes later is no answer to it */
	for (int started = 0; started < 2; started++)
	{
		gs_server_runs("mylib", "r_anisotropic", "4");
		gs_line(false, "set r_anisotropic 2\n");
		Cvar_Get("r_anisotropic", "0", 0)->modified = started;	/* as the renderer leaves it */
		Cvar_RendererRead(started);
		gs_line(false, "set r_anisotropic 32\n");
		Cvar_SetByRenderer("r_anisotropic", "4");
		T_EQ_STR(gs_saved("r_anisotropic"), "4");
		gs_set(false, "r_anisotropic", "0");
	}
	/* one that waits for a restart is not read in a frame */
	gs_server_runs("metal", "vid_gamma", "2");
	gs_line(false, "set vid_gamma 3\n");
	Cvar_RendererRead(false);
	gs_refused = "vid_gamma";
	gs_instead = "2";
	gs_restart();
	T_EQ_STR(gs_saved("vid_gamma"), GS_UNSAVED);
	gs_set(false, "vid_gamma", "1");

	/* a server's number over the player's, before the renderer has read that one: nothing waits any more, and the next
	   number that the player types is theirs */
	gs_server_runs("mylib", "r_anisotropic", "4");
	gs_line(false, "set r_anisotropic 16\n");
	gs_set(true, "r_anisotropic", "8");
	Cvar_SetByRenderer("r_anisotropic", "4");
	T_EQ_STR(gs_saved("r_anisotropic"), GS_UNSAVED);
	gs_set(false, "r_anisotropic", "2");
	T_EQ_STR(gs_saved("r_anisotropic"), "2");

	/* the player's value that config.cfg keeps beside a server's is kept too where the renderer limits the server's */
	gs_set(true, "t_gs_from", "32");
	Cvar_SetFrom("r_anisotropic", "32", "t_gs_from");
	T_EQ_STR(gs_saved("r_anisotropic"), "2");
	Cvar_SetByRenderer("r_anisotropic", "16");
	T_EQ_STR(gs_saved("r_anisotropic"), "2");
	gs_set(false, "r_anisotropic", "0");

	/* a value that the player types, the renderer takes and the same line draws, over a server's and over their own */
	for (int server = 0; server < 2; server++)
	{
		gs_server_runs("mylib", "r_anisotropic", "4");
		if (!server)
		{
			gs_set(false, "r_anisotropic", "2");
			gs_restart();
		}
		T_REQUIRE(gs_menu != NULL);
		gs_line(false, "set r_anisotropic 8; t_gs_draw\n");
		Cvar_Get("r_anisotropic", "0", 0)->modified = false;	/* as the renderer leaves it */
		Cvar_RendererRead(false);
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), "8");
		T_EQ_STR(gs_saved("r_anisotropic"), "8");
		gs_set(false, "r_anisotropic", "0");
	}
	/* and one that it limits there */
	gs_open("mylib");
	gs_begins = "16";
	gs_line(false, "set r_anisotropic 32; t_gs_refuse\n");
	gs_begins = NULL;
	T_EQ_STR(gs_saved("r_anisotropic"), "16");
	/* and a line of a server's that draws takes none from them */
	gs_line(false, "set r_anisotropic 32\n");
	gs_begins = "16";
	gs_line(true, "t_gs_refuse\n");
	gs_begins = NULL;
	T_EQ_STR(gs_saved("r_anisotropic"), "16");
	gs_set(false, "r_anisotropic", "0");
	gs_teardown();
}

/* FIX508: each frame says what the renderer has read. vid.c is not linked here, so its R_EndFrame is read as text */
TEST(renderer_a_frame_says_what_was_read)
{
	const char *at = gs_file("src/client/vid/vid.c");

	T_REQUIRE(at != NULL);
	at = strstr(at, "\nR_EndFrame(void)\n{");
	T_REQUIRE(at != NULL);
	const char *end = strstr(at, "\n}"), *drawn = strstr(at, "\t\tre.EndFrame();\n\t\tCvar_RendererRead(false);\n");

	T_CHECK(drawn && drawn < end);
}

/* FIX508: config.cfg is written while a mode that the player chose over a server's is not kept yet. That changes
   nothing about whose a number is that the renderer writes later */
TEST(try_a_write_of_the_configuration_changes_no_owner)
{
	for (int write = 0; write < 2; write++)
	{
		/* the renderer has read the player's mode: after the "yes" a later restart with no window is no answer to it */
		gs_move(0);
		gs_set(true, "r_mode", "8");
		gs_restart();
		M_Menu_Video_f();
		M_Menu_Video_f();
		gs_step("resolution", 1);
		gs_item("apply", true);
		if (write)
		{
			gs_write();	/* and before the renderer reads it */
		}
		gs_frame();
		gs_frame();
		T_CHECK(gs_asks());
		if (write)
		{
			gs_write();
		}
		gs_item(GS_YES, true);
		gs_no_window = true;
		gs_restart();
		T_EQ_STR(Cvar_VariableString("r_mode"), "4");
		T_EQ_STR(gs_saved("r_mode"), "4");

		/* it has not read it: another number instead of the item's is the server's */
		gs_move(0);
		gs_set(true, "r_mode", "8");
		gs_restart();
		M_Menu_Video_f();
		M_Menu_Video_f();
		gs_step("resolution", 1);
		gs_item("apply", true);
		if (write)
		{
			gs_write();
		}
		Cvar_SetByRenderer("r_mode", "3");
		T_CHECK(Cvar_ServerWrote("r_mode"));
	}
	gs_teardown();
}

/* FIX508: a server changes the game directory while the question waits, and the files that the engine runs then set the
   three to values that are neither the old nor the tried ones: the old three come back, and are what is saved */
TEST(try_a_file_of_the_game_directory_sets_another_value)
{
	static const char *const files[] = {
		"set r_mode 3\n", "set vid_fullscreen 2\n", "set vid_renderer mylib\n",
		"set r_mode 3\nset vid_fullscreen 2\nset vid_renderer mylib\n",
	};

	for (int c = 0; c < 8 * (int)ARRLEN(files); c++)
	{
		const char *file = files[c / 8];
		const int fails = t_failures();

		gs_try((c & 1) ? 6 : 2);
		Cbuf_AddConfigText(file, "set r_vsync 0\n", (c & 2) != 0);	/* config.cfg, and held where a server is why */
		Cbuf_Execute();
		T_EQ_STR(gs_screen(true), GS_OLD);
		gs_no_window = (c & 4) != 0;
		VID_Restart_f();
		gs_frame();
		T_CHECK(gs_asks());
		T_EQ_STR(gs_screen(true), GS_OLD);
		if (c & 1)
		{
			gs_item(GS_NO, true);
		}
		cls.realtime += 60000;
		gs_frame();
		T_EQ_STR(gs_screen(false), GS_OLD);
		T_EQ_STR(gs_screen(true), GS_OLD);
		T_EQ_STR(vid_loaded_renderer, "metal");
		if (t_failures() != fails)
		{
			printf("  case %d\n", c);
		}
	}

	/* a mode that the player types after that stands. One that they typed in a frame before it ended the question's say
	   over the mode, so what the file writes over that one stands too */
	for (int before = 0; before < 2; before++)
	{
		gs_try(2);
		if (before)
		{
			gs_line(false, "set r_mode 9\n");
			gs_frame();
		}
		Cbuf_AddConfigText("set r_mode 3\n", "\n", true);
		Cbuf_Execute();
		if (!before)
		{
			gs_line(false, "set r_mode 10\n");
		}
		gs_item(GS_NO, true);
		gs_frame();
		T_EQ_STR(gs_screen(true), before ? "metal 3 0 " : "metal 10 0 ");
	}

	/* a file that the player runs is their line */
	gs_try(2);
	gs_line(false, "set r_mode 3\n");
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(true), "metal 3 0 ");
	gs_teardown();
}

/*
 * TASK335 slice F (TASK368): the preset that the player moved the list to is
 * in force as the video page is left, or as a page is opened from it.
 */
static void
gs_choose(int p)
{
	gs_item("graphics preset", false);
	while (s_gfx_list.curvalue != p && gs_step("graphics preset", (s_gfx_list.curvalue > p) ? -1 : 1))
	{
	}
	T_EQ_INT(s_gfx_list.curvalue, p);
}

/* preset p's row is in the cvars, and saved: it is the player's */
static void
gs_in_force(int p)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cv = VidRules_GfxRow(i)->cvar, *v = gs_value(p, i);

		if (v)
		{
			T_EQ_STR(Cvar_VariableString(cv), v);
			T_EQ_STR(gs_saved(cv), v);
		}
	}
}

/* the table's cvars, each with its writer, and the save, in one text */
static const char *
gs_table(void)
{
	static char text[2][512];
	static int at;
	char *t = text[at ^= 1];

	t[0] = '\0';
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cv = VidRules_GfxRow(i)->cvar;

		Q_strlcat(t, va("%s%s ", Cvar_VariableString(cv), Cvar_ServerWrote(cv) ? "s" : ""), sizeof(text[0]));
	}
	Q_strlcat(t, Cvar_VariableString(VIDGFX_SAVED_CVAR), sizeof(text[0]));
	return t;
}

/* the player's switches in gs_custom's table, as the save has them */
#define GS_SWITCHES " r_rt_shadows=1 r_rt_sun=0 r_rt_ao=0 r_rt_water=0 r_rt_gunshadow=0"

/* gs_move, with a table no preset has, that the renderer runs: a server's value, another than any preset's, one that
   every preset has, and for each preset a setting that needs a restart, r_md5 or r_retexturing */
static void
gs_custom(int mask)
{
	Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_move(mask);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cv = VidRules_GfxRow(i)->cvar;
		char old[16];

		Cvar_Get(cv, "0", CVAR_ARCHIVE);
		Q_strlcpy(old, Cvar_VariableString(cv), sizeof(old));
		gs_line(false, va("set %s 9\nset %s %s\n", cv, cv, old));   /* the player's, whoever had it */
	}
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		if (VidRules_GfxRow(i)->effect)
		{
			gs_set(false, VidRules_GfxRow(i)->cvar, strcmp(VidRules_GfxRow(i)->cvar, "r_rt_shadows") ? "0" : "1");
		}
	}
	gs_set(false, "r_md5", "0");
	gs_set(false, "r_metalfx_scale", "0.9");
	gs_set(true, "r_metalfx_scale", "0.3");
	gs_set(false, "r_hdr", "1");
	gs_set(true, "r_hdr", "0");
	VID_MenuTick();
	gs_restart();
	gs_restarts = 0;
	gs_said[0] = '\0';
}

static void
gs_custom_end(void)
{
	gs_set(false, "r_metalfx_scale", "0.9");
	gs_set(false, "r_hdr", "1");
	gs_set(false, "vid_gamma", "1");
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	cls.key_dest = key_game;
	gs_teardown();
}

static const char *const gs_ways[] = { "esc", "off", "key", "console", "apply", GS_ADV, "ray tracing...",
	GS_MFX };
#define GS_PAGES 5	/* the first of gs_ways that opens a page */

/* out of the video page, and the frame after */
static void
gs_out(int way)
{
	switch (way)
	{
		case 0: gs_pop(); break;
		case 1: gs_force_off(); break;
		case 2: gs_line(false, "t_gs_open\n"); break;	/* menu_video, bound to a key, closes the page */
		case 3: gs_line(false, "t_gs_close\n"); break;
		case 4: gs_press_apply(); break;
		default: gs_item(gs_ways[way], true); break;
	}
	gs_frame();
}

/* each preset, by each way out: nothing before it, then the whole row, the player's and saved, in one restart with what
   else the page changed; the player's own values are kept first */
TEST(gfxleave_in_force_by_every_way_out)
{
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		for (int way = 0; way < (int)ARRLEN(gs_ways); way++)
		{
			const int fails = t_failures();
			const char *before;

			gs_custom(0);
			before = gs_table();
			gs_step("brightness", 1);
			gs_choose(p);
			T_EQ_STR(gs_table(), before);
			T_CHECK(strstr(s_gfx_list.generic.statusbar, "leaving") != NULL);

			gs_out(way);
			T_EQ_INT(gs_restarts, 1);
			gs_in_force(p);
			T_EQ_STR(Cvar_VariableString("vid_gamma"), "1.100000");
			/* the scale and HDR too, which a server wrote over */
			T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), va("%s r_presentation=0 r_metalfx=1 r_metalfx_scale=0.9 "
				"r_rt_denoiser=0 r_anisotropic=0 r_md5=0 r_retexturing=1 r_hdr=1" GS_SWITCHES, gs_word(p)));
			T_EQ_STR(gs_said, "");
			if (way >= GS_PAGES)
			{
				/* the page is there, and nothing more happens as both are left */
				T_CHECK(gs_menu && gs_menu != &s_video_menu);
				T_EQ_INT(s_gfx_list.curvalue, p);
				T_CHECK(strstr(s_gfx_list.generic.statusbar, "leaving") == NULL);
				gs_leave();
				T_CHECK(gs_menu == &s_video_menu);
				gs_leave();
				T_EQ_INT(gs_restarts, 1);
				gs_in_force(p);
			}
			if (t_failures() != fails)
			{
				printf("  preset %d, left by \"%s\"\n", p, gs_ways[way]);
			}
		}
	}
	gs_custom_end();
}

void VID_Preset_f(void);

/* vid_preset <name> is the page's own way: the values, the save and the one restart that leaving the page gives; again,
   and with no name or another, it changes nothing */
TEST(gfxleave_vid_preset_is_the_pages_way)
{
	static const char *const names[] = { "performance", "Balanced", "quality" };

	Cmd_AddCommand("vid_preset", VID_Preset_f);
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		static char by_page[512];
		int restarts;

		gs_custom(0);
		gs_choose(p);
		gs_out(0);
		Q_strlcpy(by_page, gs_table(), sizeof(by_page));
		restarts = gs_restarts;

		gs_custom(0);
		gs_leave();
		gs_line(false, "vid_preset\nvid_preset custom\nvid_preset quality now\n");
		gs_frame();
		T_CHECK(strcmp(gs_table(), by_page) != 0);
		T_EQ_INT(gs_restarts, 0);
		gs_line(false, va("vid_preset %s\n", names[p]));
		gs_frame();
		T_EQ_STR(gs_table(), by_page);
		T_EQ_INT(gs_restarts, restarts);
		gs_in_force(p);
		T_CHECK(gs_menu == NULL);
		gs_line(false, va("vid_preset %s\n", names[p]));
		gs_frame();
		T_EQ_STR(gs_table(), by_page);
		T_EQ_INT(gs_restarts, restarts);
	}
	Cmd_RemoveCommand("vid_preset");
	gs_custom_end();
}

/* where the preset's row is grey, with a renderer that is not Metal, vid_preset changes nothing and says why (FIX545) */
TEST(gfxleave_vid_preset_not_where_the_row_is_grey)
{
	const char *before;

	Cmd_AddCommand("vid_preset", VID_Preset_f);
	gs_custom(0);
	gs_leave();
	Cvar_Set("vid_renderer", "mylib");
	gs_restart();
	gs_restarts = 0;
	before = gs_table();
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		t_console_reset();
		gs_line(false, va("vid_preset %s\n", VidRules_GfxName(p)));
		gs_frame();
		T_CHECK(s_gfx_list.generic.flags & QMF_GRAYED);
		T_EQ_STR(t_console(), "vid_preset: not now: presets are Metal renderer settings\n");
		T_EQ_STR(gs_table(), before);
		T_EQ_INT(gs_restarts, 0);
		T_CHECK(gs_menu == NULL);
	}
	Cvar_Set("vid_renderer", "metal");
	gs_restart();
	Cmd_RemoveCommand("vid_preset");
	gs_custom_end();
}

/* a page opened from the video page builds on the preset: what is changed there stands, and "go back to"
   brings the values from before the first preset */
TEST(gfxleave_a_page_builds_on_it)
{
	gs_custom(0);
	gs_choose(VIDGFX_BALANCED);
	gs_item(GS_MFX, true);
	T_EQ_STR(s_mfx_scaler_list.itemnames[s_mfx_scaler_list.curvalue], "temporal");
	gs_frame();
	gs_step("3D resolution", 1);
	T_CHECK(atof(Cvar_VariableString("r_metalfx_scale")) > 0.5);
	gs_leave();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
	gs_leave();
	T_EQ_INT(gs_restarts, 1);
	T_CHECK(atof(Cvar_VariableString("r_metalfx_scale")) > 0.5);

	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	gs_item(GS_MFX, true);
	gs_leave();
	gs_item("go back to", true);
	gs_frame();
	T_CHECK(gs_menu == &s_video_menu);
	T_EQ_STR(gs_table(), "0 1 0.9 0 0 0 1 1 1 0 0 0 0 ");   /* the scale and HDR of the player, not the server's */

	/* a preset that needs no restart: the video page under the one that was opened says that it is in force */
	gs_custom(0);
	gs_choose(VIDGFX_BALANCED);
	gs_leave();
	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	gs_item("ray tracing...", true);
	gs_leave();
	T_EQ_INT(gs_restarts, 1);
	gs_in_force(VIDGFX_QUALITY);
	T_CHECK(strstr(s_gfx_list.generic.statusbar, "leaving") == NULL);

	/* an item moved in the same frame, before the preset, is no refusal of what the preset writes over it */
	gs_custom(0);
	gs_aniso_step(1);
	gs_item("graphics preset", false);
	while (s_gfx_list.curvalue != VIDGFX_PERFORMANCE && Menu_SlideItem(gs_menu, -1))
	{
	}
	gs_item(GS_ADV, true);
	gs_menu->draw(gs_menu);
	T_EQ_STR(gs_said, "");
	T_EQ_STR(Cvar_VariableString("r_anisotropic"), "16");
	gs_custom_end();
}

/* the restarts of one visit: at most one each time that a page is opened from the video page or that one is left, so as
   many as there are other presets picked in between, and one more for each that Metal does not start with, to go back */
TEST(gfxleave_one_restart_each_time)
{
	static const int picks[] = { VIDGFX_BALANCED, VIDGFX_PERFORMANCE, VIDGFX_QUALITY, VIDGFX_PERFORMANCE };

	for (int fail = 0; fail < 2; fail++)
	{
		gs_custom(0);
		gs_named = fail ? "metal" : NULL;
		gs_fails_with = "r_rt_sun";	/* not Performance's */
		for (int n = 0; n < 4; n++)
		{
			const qboolean back = fail && picks[n] != VIDGFX_PERFORMANCE;
			const int then = gs_restarts + (back ? 2 : 1);

			/* what each of them turns on at a restart is off */
			gs_line(false, "set r_md5 0\n");
			gs_choose(picks[n]);
			if (n == 3)
			{
				gs_step("brightness", 1);
			}
			gs_out((n < 3) ? GS_PAGES + n : 0);
			T_EQ_INT(gs_restarts, then);
			gs_frame();
			if (n < 3)
			{
				gs_leave();
				T_CHECK(gs_menu == &s_video_menu);
			}
			T_EQ_INT(gs_restarts, then);
			if (!back)
			{
				gs_in_force(picks[n]);
			}
		}
		T_EQ_INT(gs_restarts, fail ? 6 : 4);
	}
	gs_custom_end();
}

/* preset p's row, but for cvar, which has the player's value, and with r_presentation the switches: those of "effects", or
   under "all light" the player's own of before the preset (gs_custom), as the row found them; the configuration has the same */
static qboolean gs_mix;	/* the row was left at "some effects", the player's own */

static void
gs_in_force_but(int p, const char *cvar, const char *value)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cv = VidRules_GfxRow(i)->cvar;
		const char *sw = strcmp(cvar, "r_presentation") ? NULL : VidRules_LightValue(VIDLIGHT_EFFECTS, cv);
		const char *own = strcmp(cv, "r_rt_shadows") ? "0" : "1";
		const char *v = !strcmp(cv, cvar) ? value : sw ? ((strcmp(value, "3") && !gs_mix) ? sw : own) : gs_value(p, i);

		if (v)
		{
			T_EQ_STR(Cvar_VariableString(cv), v);
			T_EQ_STR(gs_saved(cv), v);
		}
	}
}

/* gs_custom, with the switches of "effects": the row "ray tracing..." has one step to "all light" */
static void
gs_custom_effects(int mask)
{
	gs_custom(mask);
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		const char *cv = VidRules_RTControl(i)->cvar;

		gs_set(false, cv, VidRules_LightValue(VIDLIGHT_EFFECTS, cv));
	}
	VID_MenuTick();
	gs_menu->draw(gs_menu);
	T_EQ_INT(s_light, VIDLIGHT_EFFECTS);
}

/* The items of the page that are in a preset's row too. What the player moves after the preset keeps their value, by
   every way out, and the list then reads Custom; a preset that they pick after the item has the item's value too. */
static const struct { const char *item, *cvar, *one; } gs_own[] = {
	{ "ray tracing...", "r_presentation", "3" }
};

/* each letter a step: the preset that the list is moved to (P, B or Q; C: back to where it opened), the item one on (i)
   or back (b), and a restart that something else asked for (r). One on is another value than every preset's:
   "all light", for which the row goes through "effects", the switches that Balanced and Quality have */
static void
gs_steps(const char *item, const char *steps)
{
	for (; *steps; steps++)
	{
		const char *p = strchr("PBQC", *steps);

		if (p)
		{
			gs_choose((int)(p - "PBQC"));
		}
		else if (*steps == 'r')
		{
			VID_Restart_f();
			gs_frame();
		}
		else
		{
			do
			{
				T_CHECK(gs_step(item, (*steps == 'i') ? 1 : -1));
			}
			while (*steps == 'i' && !strcmp(item, "ray tracing...") && s_light != VIDLIGHT_ALL && gs_menu);
		}
	}
}

/* the five switches of config.cfg, a bit for each */
static int
gs_switch_bits(void)
{
	int bits = 0;

	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		bits |= (atof(gs_saved(VidRules_RTControl(i)->cvar)) != 0) << i;
	}
	return bits;
}

/* the page opened over a renderer that runs with r_presentation 0 and the switches of bits */
static void
gs_with_switches(int bits)
{
	gs_open("metal");
	gs_leave();
	gs_line(false, "set r_presentation 9\n");	/* another value first: the player's, whoever had it */
	gs_set(false, "r_presentation", "0");
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		gs_line(false, va("set %s 9\n", VidRules_RTControl(i)->cvar));
		gs_set(false, VidRules_RTControl(i)->cvar, ((bits >> i) & 1) ? "1" : "0");
	}
	gs_restart();
	gs_restarts = 0;
	gs_said[0] = '\0';
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
}

/* TASK388: "all light" is behind "effects", which writes the switches. The player's own come through it: they are what is
   saved under "all light", and "some effects" is a step of the row that brings them back, in the page, after it was left,
   and after the restart into "all light" and back */
TEST(vidapply_some_effects_are_not_lost_on_the_way)
{
	const int effects = 0xf;

	for (int bits = 0; bits < 1 << VIDRT_SWITCHES; bits++)
	{
		const qboolean mix = bits && bits != effects;

		gs_with_switches(bits);
		T_EQ_INT(s_light, mix ? VIDLIGHT_SOME : bits ? VIDLIGHT_EFFECTS : VIDLIGHT_OFF);
		gs_light(VIDLIGHT_ALL);
		T_EQ_INT(gs_switch_bits(), bits);
		if (mix)
		{
			gs_light(VIDLIGHT_SOME);
			T_EQ_INT(gs_switch_bits(), bits);
			T_EQ_STR(gs_saved("r_presentation"), "0");
			gs_light(VIDLIGHT_OFF);
			T_EQ_INT(gs_switch_bits(), 0);
			gs_leave();
			T_EQ_INT(gs_restarts, 0);
			M_Menu_Video_f();
			gs_menu->draw(gs_menu);
			gs_light(VIDLIGHT_SOME);
			T_EQ_INT(gs_switch_bits(), bits);
			gs_leave();
			M_Menu_Video_f();
			gs_menu->draw(gs_menu);
		}
		gs_light(VIDLIGHT_ALL);
		gs_leave();
		T_EQ_INT(gs_restarts, 1);
		T_EQ_STR(gs_said, "");
		T_EQ_INT(gs_switch_bits(), bits);

		/* as another start of the game has it, from config.cfg alone */
		s_light_mix = 0;
		M_Menu_Video_f();
		gs_menu->draw(gs_menu);
		T_EQ_INT(s_light, VIDLIGHT_ALL);
		gs_step("ray tracing...", -1);
		T_EQ_INT(gs_switch_bits(), effects);
		if (mix)
		{
			gs_step("ray tracing...", -1);
			T_EQ_INT(gs_switch_bits(), bits);
			T_EQ_INT(s_light, VIDLIGHT_SOME);
		}
		gs_leave();
	}

	/* a server's line over a switch is no part of what is kept: the player's own number of it is */
	gs_with_switches(1 << 1);
	gs_set(true, VidRules_RTControl(0)->cvar, "1");
	gs_menu->draw(gs_menu);
	gs_light(VIDLIGHT_ALL);
	T_EQ_INT(gs_switch_bits(), 1 << 1);
	gs_leave();

	/* "reset ray tracing", which asks, takes it out of the list */
	gs_with_switches(1 << 1);
	gs_light(VIDLIGHT_EFFECTS);
	T_CHECK(s_light_mix);
	gs_item(GS_RT, true);
	gs_item("reset ray tracing", true);
	T_CHECK(s_light_mix);
	gs_item("yes, reset it", true);
	T_CHECK(!s_light_mix);
	gs_leave();
	for (int i = 0; s_rt_list.itemnames[i]; i++)
	{
		T_CHECK(strcmp(s_rt_list.itemnames[i], "some effects"));
	}
	gs_leave();
	gs_teardown();
}

/* and a renderer that does not start with "all light" leaves the switches as they were too, not at the "effects" on the
   way to it: by leaving the page, and by opening the one behind the row */
TEST(vidapply_all_light_that_does_not_start_leaves_the_switches)
{
	for (int n = 0; n < 2 << VIDRT_SWITCHES; n++)
	{
		const qboolean door = n & 1;
		char before[512];

		gs_with_switches(n >> 1);
		Q_strlcpy(before, gs_table(), sizeof(before));
		gs_light(VIDLIGHT_ALL);
		gs_named = "metal";
		gs_fails_with = "r_presentation";
		gs_fails_at = 3;
		cls.key_dest = key_menu;	/* where the player is told */
		if (door)
		{
			gs_item(GS_RT, true);
			gs_frame();
		}
		gs_leave();
		T_EQ_INT(gs_restarts, 2);
		T_EQ_STR(vid_loaded_renderer, "metal");
		T_CHECK(strstr(gs_said, "did not start") && strstr(gs_said, "\nray tracing..."));
		T_EQ_STR(gs_table(), before);
		T_EQ_INT(gs_switch_bits(), n >> 1);
		gs_named = NULL;
		if (door)
		{
			gs_leave();
		}
	}
	cls.key_dest = key_game;
	gs_teardown();
}

/* the text that is the player's own, whatever a server's line wrote over it */
static const char *
gs_players(const char *cvar)
{
	return Cvar_ServerWrote(cvar) ? Cvar_ServerReplaced(cvar) : Cvar_VariableString(cvar);
}

/* the player's own is text, and config.cfg has that one, or none while a server's is in force (cvar.c): never a server's */
static void
gs_players_is(const char *cvar, const char *text)
{
	T_EQ_STR(gs_players(cvar), text);
	T_EQ_STR(gs_saved(cvar), Cvar_ServerWrote(cvar) ? GS_UNSAVED : text);
}

/* a server's line has the switches of bits, and those that the player has otherwise are the server's */
static void
gs_servers_switches(int bits)
{
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		gs_line(true, va("set %s %d\n", VidRules_RTControl(i)->cvar, (bits >> i) & 1));
	}
}

/* what config.cfg has to have under light, for a player whose switches are own */
static void
gs_light_saved(int light, int own)
{
	T_EQ_INT(gs_switch_bits(), (light == VIDLIGHT_OFF) ? 0 : (light == VIDLIGHT_EFFECTS) ? 0xf : own);
	T_EQ_STR(gs_saved("r_presentation"), (light == VIDLIGHT_ALL) ? "3" : "0");
}

/* TASK388: a server's switches, or its r_presentation, over the player's, each of the 32 sets: neither looking at the page
   nor a step of the row, either way, saves a number of the server's. The player's own mix is a step of the row from the
   start, and comes back with "some effects" and with "all light" */
TEST(vidapply_a_servers_switches_are_never_saved)
{
	static const char *const pres[] = { "set r_presentation 1\n", "set r_presentation 3\n" };
	static const int theirs[] = { 0, 0xf, 0x1f, 0x15 };

	for (int own = 0; own < 1 << VIDRT_SWITCHES; own++)
	{
		for (int n = 0; n < 2 * (int)(ARRLEN(theirs) + ARRLEN(pres)); n++)
		{
			const int way = n / 2, fails = t_failures();
			qboolean has = false;

			gs_with_switches(own);
			if (way < (int)ARRLEN(theirs))
			{
				gs_servers_switches(theirs[way]);
			}
			else
			{
				gs_line(true, pres[way - ARRLEN(theirs)]);
			}
			gs_menu->draw(gs_menu);
			gs_leave();
			gs_players_is("r_presentation", "0");
			for (int i = 0; i < VIDRT_SWITCHES; i++)
			{
				gs_players_is(VidRules_RTControl(i)->cvar, ((own >> i) & 1) ? "1" : "0");
			}

			M_Menu_Video_f();
			gs_menu->draw(gs_menu);
			for (int i = 0; s_rt_list.itemnames[i]; i++)
			{
				has |= !strcmp(s_rt_list.itemnames[i], "some effects");
			}
			T_CHECK(has || !own || own == 0xf);
			for (int step = 0, was; step < 4; step++)
			{
				was = s_light_ids[s_rt_list.curvalue];
				gs_step("ray tracing...", (n & 1) ? 1 : -1);
				if (s_light_ids[s_rt_list.curvalue] == was)
				{
					break;	/* the list's end */
				}
				gs_light_saved(s_light_ids[s_rt_list.curvalue], own);
			}
			if (t_failures() != fails)
			{
				printf("  own %d, the server's %d, step %s\n", own, way, (n & 1) ? "on" : "back");
			}
			gs_leave();
		}
	}
	gs_teardown();
}

/* TASK388: what the player chose with the row is what is saved: over a preset that waits for the page to be left, whichever
   it is, over a server's line that comes after the choice, and when the page is built anew after that. But a server's
   r_presentation over "all light" stands, so that it is no server's line that restarts the renderer */
TEST(vidapply_what_the_row_says_is_saved)
{
	static const int lights[] = { VIDLIGHT_OFF, VIDLIGHT_SOME, VIDLIGHT_EFFECTS, VIDLIGHT_ALL };

	for (int n = 0; n < (VIDGFX_COUNT + 1) * 4 * 4 * 3; n++)
	{
		const int p = n / 48 - 1, light = lights[n / 12 % 4], line = n / 3 % 4, way = n % 3, fails = t_failures();
		int own;

		gs_custom(0);
		gs_menu->draw(gs_menu);
		own = gs_switch_bits();
		T_EQ_INT(s_light, VIDLIGHT_SOME);
		gs_light((light == VIDLIGHT_EFFECTS) ? VIDLIGHT_OFF : VIDLIGHT_EFFECTS);
		if (p >= 0)
		{
			gs_choose(p);
		}
		gs_light(light);
		if (line == 1)
		{
			gs_servers_switches(~gs_switch_bits() & 0x1f);
		}
		else if (line)
		{
			gs_line(true, (line == 2) ? "set r_presentation 1\n" : "set r_presentation 3\n");
		}
		if (way == 1)
		{
			T_CHECK(gs_step("interface size", 1));
		}
		else if (way == 2)
		{
			VID_Restart_f();
			gs_frame();
		}
		gs_menu->draw(gs_menu);
		gs_leave();
		if (light == VIDLIGHT_ALL && line == 2)
		{
			gs_players_is("r_presentation", "3");
			T_EQ_INT(gs_switch_bits(), own);
		}
		else
		{
			gs_light_saved(light, own);
		}
		T_CHECK((p >= 0) == (Cvar_VariableString(VIDGFX_SAVED_CVAR)[0] != '\0'));
		if (t_failures() != fails)
		{
			printf("  preset %d, light %d, the server's line %d, way %d\n", p, light, line, way);
		}
	}
	gs_custom_end();
}

/* control k of ray tracing's two lists, one after the other; NULL for none of the page "Ray tracing" and its amounts */
static const vidrt_control_t *
gs_rt_control(int k)
{
	const vidrt_control_t *c = (k < VidRules_RTNum()) ? VidRules_RTControl(k) : VidRules_TuneControl(k - VidRules_RTNum());

	return (c && c->at > VIDAT_RT && c->at < VIDAT_ADVANCED) ? c : NULL;
}

/* a number for it, the player's or a server's, with every effect on; the text lasts for one more call */
static const char *
gs_rt_number(int k, qboolean server)
{
	static char texts[2][32];
	static int at;
	const vidrt_control_t *c = gs_rt_control(k);
	char *text = texts[at ^= 1];

	if (k < VIDRT_SWITCHES)
	{
		return server ? "1" : "2";
	}
	if (c->part)
	{
		return server ? "60 200" : "30 100";
	}
	if (c->choices)
	{
		snprintf(text, sizeof(texts[0]), "%g", !strcmp(c->cvar, "r_rt_ao_scale") ? VidRules_AOScaleValue(server) :
			c->min + c->step * server);
		return text;
	}
	snprintf(text, sizeof(texts[0]), "%g", server ? c->max - c->step : c->min + c->step);
	return text;
}

/* TASK388: a step of one row of the page or of its amounts, over a server's numbers in all of them, or its r_presentation:
   that row is saved, a step from what it showed, and every other one stays the player's. The sun's two numbers are one
   setting: the other one of them is the player's too */
TEST(vidapply_a_row_of_ray_tracing_saves_only_itself)
{
	static const struct { const char *item, *own, *want; } pairs[] = {
		/* the player's other number stays, but for one that Metal does not take: the default's */
		{ "sun height", "10 0", "15 0" }, { "sun direction", "90 20", "90 25" }, { "sun direction", "0 20", "0 25" },
		{ "sun height", "10 360", "15 45" }, { "sun direction", "95 20", "55 25" }, { "sun height", "10 -5", "15 45" }
	};
	const int num = VidRules_RTNum() + VidRules_TuneNum();
	int rows = 0;

	for (int n = 0; n < 2 * num; n++)
	{
		const int k = n / 2;
		const vidrt_control_t *c = gs_rt_control(k);
		char want[64];

		if (!c)
		{
			continue;
		}
		rows++;
		gs_with_switches(0x1f);
		gs_line(false, "set r_rt_denoiser 1\n");	/* "accumulate" is that one's */
		for (int i = 0; i < num; i++)
		{
			if (gs_rt_control(i))
			{
				Cvar_Get(gs_rt_control(i)->cvar, gs_rt_control(i)->def, gs_rt_control(i)->flags);
				gs_line(false, va("set %s 9\n", gs_rt_control(i)->cvar));
				gs_line(false, va("set %s \"%s\"\n", gs_rt_control(i)->cvar, gs_rt_number(i, false)));
			}
		}
		for (int i = 0; i < num && !(n & 1); i++)
		{
			if (gs_rt_control(i))
			{
				gs_line(true, va("set %s \"%s\"\n", gs_rt_control(i)->cvar, gs_rt_number(i, true)));
			}
		}
		if (n & 1)
		{
			gs_line(true, "set r_presentation 1\n");
		}
		gs_menu->draw(gs_menu);
		gs_item(GS_RT, true);
		if (c->at > VIDAT_AMOUNTS)
		{
			gs_item("amounts...", true);
		}
		gs_menu->draw(gs_menu);
		if (!gs_step(c->label, (n & 1) && k >= VIDRT_SWITCHES ? 1 : -1))
		{
			t_fail(__FILE__, __LINE__, "%s is not moved: %s, %s", c->label, Cvar_VariableString(c->cvar),
				RowRule(&s_rt_rows[(c->at > VIDAT_AMOUNTS) ? ROWS_AMOUNTS : ROWS_RT]
					[c->at - ((c->at > VIDAT_AMOUNTS) ? VIDAT_AMOUNTS : VIDAT_RT)]).text);
		}
		Q_strlcpy(want, Cvar_VariableString(c->cvar), sizeof(want));
		T_CHECK(!Cvar_ServerWrote(c->cvar));
		if (k < VIDRT_SWITCHES)
		{
			T_EQ_STR(want, "0");
		}
		else if (c->part)
		{
			const float from = (c->part == 1) ? ((n & 1) ? 30 : 60) : ((n & 1) ? 100 : 200);
			const float to = from + ((n & 1) ? c->step : -c->step);

			T_EQ_STR(want, (c->part == 1) ? va("%g 100", to) : va("30 %g", to));
		}
		for (int i = 0; i < num; i++)
		{
			const vidrt_control_t *o = gs_rt_control(i);

			if (o)
			{
				gs_players_is(o->cvar, strcmp(o->cvar, c->cvar) ? gs_rt_number(i, false) : want);
			}
		}
		gs_players_is("r_presentation", "0");
		while (gs_menu != &s_video_menu)
		{
			gs_leave();
		}
		gs_leave();
		gs_players_is("r_presentation", "0");
	}
	T_CHECK(rows >= 2 * (VIDRT_SWITCHES + 8));

	for (int i = 0; i < (int)ARRLEN(pairs); i++)
	{
		gs_with_switches(0x1f);
		gs_line(false, va("set r_rt_sun_angles 9\nset r_rt_sun_angles \"%s\"\n", pairs[i].own));
		gs_item(GS_RT, true);
		gs_item("amounts...", true);
		T_CHECK(gs_step(pairs[i].item, 1));
		gs_players_is("r_rt_sun_angles", pairs[i].want);
		gs_leave();
		gs_leave();
		gs_leave();
	}
	gs_teardown();
}

/* the manual has name, in quotes, or, for a page, as the title without what is on; a name may stand on two lines */
static void
gs_manual_has(const char *manual, const char *name)
{
	char quoted[96];

	snprintf(quoted, sizeof(quoted), "\"%s\"", name);
	if (!strstr(manual, quoted))
	{
		t_fail(__FILE__, __LINE__, "doc/040_cvarlist.md does not have %s", quoted);
	}
}

/* the manual's entry of cvar says "row" of "page", and names no other row of ray tracing, but for "accumulate", which the
   denoiser greys, nor a page or a row that is gone */
static void
gs_manual_entry(const char *manual, const char *cvar, const char *row, const char *page)
{
	static const char *const gone[] = { "render options", "\"presentation\"", "\"AO trace size\"", "\"Tuning\"" };
	const char *from = strstr(manual, va("* **%s**", cvar)), *end = from ? strstr(from + 2, " * **") : NULL;
	char *entry;

	if (!from)
	{
		t_fail(__FILE__, __LINE__, "doc/040_cvarlist.md has no entry of %s", cvar);
		return;
	}
	entry = strdup(from);
	T_REQUIRE(entry != NULL);
	entry[end ? (size_t)(end - from) : strlen(from)] = '\0';
	/* "sun height" and "sun direction" are one cvar's */
	if (!strstr(entry, va("\"%s\" of \"%s\"", row, page)) &&
		!strstr(entry, va("\"%s\" and \"sun direction\" of \"%s\"", row, page)))
	{
		t_fail(__FILE__, __LINE__, "the entry of %s does not say \"%s\" of \"%s\"", cvar, row, page);
	}
	for (int i = 0; i < (int)ARRLEN(gone); i++)
	{
		if (strstr(entry, gone[i]))
		{
			t_fail(__FILE__, __LINE__, "the entry of %s has %s, where its row is not", cvar, gone[i]);
		}
	}
	for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) : VidRules_TuneControl(i - VidRules_RTNum());

		if (c->at >= VIDAT_RT && c->at < VIDAT_ADVANCED && strcmp(c->cvar, cvar) && strstr(entry, va("\"%s\"", c->label)) &&
			(strcmp(cvar, "r_rt_denoiser") || strcmp(c->label, "accumulate")))
		{
			t_fail(__FILE__, __LINE__, "the entry of %s has \"%s\", which is the row of %s", cvar, c->label, c->cvar);
		}
	}
	free(entry);
}

/* TASK388: every row and page of ray tracing, and each choice of its row, as the menu writes them */
TEST(vidapply_the_manual_names_the_rows_of_ray_tracing)
{
	char *manual = gs_manual("doc/040_cvarlist.md"), page[64];
	int rows = 0, settings = 0;

	gs_open("metal");
	gs_manual_has(manual, s_rt_list.generic.name);
	for (int i = VIDLIGHT_OFF; i < VIDLIGHT_COUNT; i++)
	{
		gs_manual_has(manual, VidRules_LightName(i));
	}
	gs_item(GS_RT, true);
	Q_strlcpy(page, gs_menu->title, sizeof(page));
	page[strcspn(page, ":")] = '\0';
	gs_manual_has(manual, page);
	for (int n = 0; n < 2; n++)
	{
		for (int i = 0; i < gs_menu->nitems; i++, rows++)
		{
			gs_manual_has(manual, ((const menucommon_s *)gs_menu->items[i])->name);
		}
		if (!n)
		{
			gs_item("amounts...", true);
			gs_manual_has(manual, gs_menu->title);
		}
	}
	T_EQ_INT(rows, 12 + 8);
	gs_leave();
	gs_leave();
	gs_leave();

	/* and the entry of each setting has its own row and page, no other row of these but one that it acts on, and no page
	   that the row has left */
	for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) : VidRules_TuneControl(i - VidRules_RTNum());

		if (c->at >= VIDAT_RT && c->at < VIDAT_ADVANCED)
		{
			gs_manual_entry(manual, c->cvar, c->label, (c->at < VIDAT_AMOUNTS) ? "Ray tracing" : "Ray tracing: amounts");
			settings++;
		}
	}
	gs_manual_entry(manual, "r_rt_denoiser", "denoiser", "Ray tracing");
	T_EQ_INT(settings, 9 + 8);
	free(manual);
	gs_teardown();
}

/* no preset leaves the row at "off" while an effect is on, nor at another word than what the renderer runs: each preset on
   each kind of GPU, over each r_presentation and over switches that were on or off */
TEST(vidapply_no_preset_leaves_the_row_at_off_with_an_effect_on)
{
	static const char *const masks[] = { "15", "7", "3", "1" };

	for (int n = 0; n < 4 * 4 * 2 * VIDGFX_CUSTOM; n++)
	{
		const int p = n % VIDGFX_CUSTOM, on = (n / VIDGFX_CUSTOM) & 1, pres = (n / VIDGFX_CUSTOM / 2) & 3;
		int any = 0;

		gs_open("metal");
		gs_leave();
		Cvar_Set("r_metalfx_modes", masks[n / VIDGFX_CUSTOM / 8]);
		for (int i = 0; i < VIDRT_SWITCHES; i++)
		{
			gs_set(false, VidRules_RTControl(i)->cvar, on ? "1" : "0");
		}
		gs_set(false, "r_presentation", va("%d", pres));
		gs_restart();
		M_Menu_Video_f();
		gs_choose(p);
		gs_leave();
		M_Menu_Video_f();
		gs_menu->draw(gs_menu);
		for (int i = 0; i < VIDRT_SWITCHES; i++)
		{
			any |= Cvar_VariableValue(VidRules_RTControl(i)->cvar) != 0;
		}
		T_EQ_INT(s_light_ids[s_rt_list.curvalue], (Cvar_VariableValue("r_presentation") == 3) ? VIDLIGHT_ALL :
			any ? VIDLIGHT_EFFECTS : VIDLIGHT_OFF);
	}
	gs_set(false, "r_presentation", "0");
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_teardown();
}

TEST(gfxleave_an_item_moved_after_it_stands)
{
	/* what is in force then: the preset, and the item's value: the preset's own (-1), "effects" (0), the next one (1),
	   or "some effects" (2), one back from what the preset shows there (TASK389) */
	static const struct { const char *steps; int p, value; } orders[] = {
		{ "iQ", VIDGFX_QUALITY, -1 }, { "Qi", VIDGFX_QUALITY, 1 }, { "Qib", VIDGFX_QUALITY, 0 },
		{ "iQb", VIDGFX_QUALITY, 2 }, { "QiB", VIDGFX_BALANCED, -1 }, { "QiPQ", VIDGFX_QUALITY, -1 },
		{ "QiBbi", VIDGFX_BALANCED, 1 }, { "Qir", VIDGFX_QUALITY, 1 }, { "Qri", VIDGFX_QUALITY, 1 },
		{ "irQ", VIDGFX_QUALITY, -1 }, { "Pi", VIDGFX_PERFORMANCE, 1 }
	};

	for (int o = 0; o < (int)ARRLEN(gs_own); o++)
	{
		const char *item = gs_own[o].item, *cvar = gs_own[o].cvar;

		for (int n = 0; n < (int)ARRLEN(orders); n++)
		{
			const int p = orders[n].p, value = orders[n].value;

			for (int way = 0; way < (int)ARRLEN(gs_ways); way++)
			{
				const int fails = t_failures();

				gs_custom(0);
				gs_mix = value == 2;
				gs_steps(item, orders[n].steps);
				gs_restarts = 0;
				gs_out(way);
				T_EQ_INT(gs_restarts, 1);
				gs_in_force_but(p, (value < 0) ? "" : cvar, (value & 1) ? gs_own[o].one : "0");
				if (way < GS_PAGES)
				{
					M_Menu_Video_f();
				}
				/* the light that it opened with, "effects", is that of the presets here */
				T_EQ_INT(s_gfx_list.curvalue, (value < 0 || (!o && !value)) ? p : VIDGFX_CUSTOM);
				T_CHECK(strstr(s_gfx_list.generic.statusbar, "leaving") == NULL);
				gs_force_off();
				gs_frame();
				T_EQ_INT(gs_restarts, 1);
				gs_in_force_but(p, (value < 0) ? "" : cvar, (value & 1) ? gs_own[o].one : "0");
				T_EQ_STR(gs_said, "");
				if (t_failures() != fails)
				{
					printf("  %s, steps %s, left by \"%s\"\n", item, orders[n].steps, gs_ways[way]);
				}
			}
		}

		gs_mix = false;
		/* "apply" with the three, and each answer */
		for (int mask = 2; mask < 8; mask += 2)
		{
			for (int answer = 0; answer < 3; answer++)
			{
				gs_custom(mask);
				gs_steps(item, "Qi");
				gs_out(4);
				gs_frame();
				T_CHECK(gs_asks());
				if (answer < 2)
				{
					gs_item(answer ? GS_YES : GS_NO, true);
				}
				cls.realtime += 60000;
				gs_frame();
				T_EQ_STR(gs_screen(false), (answer == 1) ? gs_moved(mask) : GS_OLD);
				gs_in_force_but(VIDGFX_QUALITY, cvar, gs_own[o].one);
				T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
			}
		}
		/* Metal does not start with the preset: the preset goes back, the item's value stays, but for a presentation that
		   waited for the same restart */
		{
			char before[512];

			gs_custom_effects(0);
			if (o)
			{
				Cvar_Set(cvar, gs_own[o].one);
			}
			Q_strlcpy(before, gs_table(), sizeof(before));
			Cvar_Set(cvar, "0");
			gs_steps(item, "Qi");
			gs_named = "metal";
			gs_fails_with = "r_metalfx_scale";
			gs_fails_at = 0.75;
			gs_out(0);
			T_CHECK(strstr(gs_said, "did not start") && strstr(gs_said, "\ngraphics preset"));
			T_EQ_INT(strstr(gs_said, "\nray tracing...") != NULL, !o);
			T_EQ_STR(vid_loaded_renderer, "metal");
			T_EQ_STR(gs_table(), before);
		}

		/* the preset taken back: only the item's value is there, by the list and by "go back to" */
		for (int way = 0; way < 2; way++)
		{
			char before[512];

			gs_custom_effects(0);
			Cvar_Set(cvar, gs_own[o].one);
			Q_strlcpy(before, gs_table(), sizeof(before));
			Cvar_Set(cvar, "0");
			gs_steps(item, way ? "Qi" : "QiC");
			if (way)
			{
				gs_item("go back to", true);
			}
			gs_leave();
			T_EQ_STR(gs_table(), before);
		}
	}

	/* a choice that the GPU lacks is shown and never written, and the preset stands */
	gs_custom_effects(0);
	gs_steps("ray tracing...", "Q");
	Cvar_Set("r_metalfx_modes", "3");
	gs_step("ray tracing...", 1);
	T_EQ_INT(s_light_ids[s_rt_list.curvalue], VIDLIGHT_ALL);
	T_EQ_STR(gs_saved("r_presentation"), "0");
	Cvar_Set("r_metalfx_modes", "15");
	gs_leave();
	gs_in_force(VIDGFX_QUALITY);

	/* the value that an earlier preset wrote, chosen with the item before the restart: it does not go back */
	gs_custom(0);
	Cvar_Set("r_presentation", "3");
	gs_restart();
	gs_choose(VIDGFX_BALANCED);
	gs_pop();
	T_EQ_STR(Cvar_VariableString("r_presentation"), "0");
	M_Menu_Video_f();
	gs_item("graphics preset", false);
	T_CHECK(Menu_SlideItem(gs_menu, 1));
	gs_menu->draw(gs_menu);
	gs_item("ray tracing...", false);
	T_CHECK(Menu_SlideItem(gs_menu, 1) && (gs_menu->draw(gs_menu), Menu_SlideItem(gs_menu, -1)));
	gs_named = "metal";
	gs_fails_with = "r_metalfx_scale";
	gs_fails_at = 0.75;
	gs_pop();
	gs_frame();
	T_CHECK(strstr(gs_said, "\ngraphics preset") != NULL);
	T_EQ_STR(Cvar_VariableString("r_anisotropic"), "0");
	T_EQ_STR(Cvar_VariableString("r_presentation"), "0");
	gs_custom_end();
}

/* moved away and back to what ran, no preset or one: nothing is written, saved, taken from a server, or restarted */
TEST(gfxleave_back_is_no_change)
{
	for (int p = 0; p <= VIDGFX_CUSTOM; p++)
	{
		for (int way = 0; way < (int)ARRLEN(gs_ways); way++)
		{
			const char *before;

			gs_custom(0);
			for (int i = 0; p < VIDGFX_CUSTOM && i < VidRules_GfxNum(); i++)
			{
				const char *v = gs_value(p, i);

				gs_line(true, va("set %s %s\n", VidRules_GfxRow(i)->cvar, v ? v : "0"));
			}
			gs_restart();
			M_Menu_Video_f();
			M_Menu_Video_f();
			gs_restarts = 0;
			before = gs_table();
			T_EQ_INT(s_gfx_list.curvalue, p);
			gs_choose(p ? 0 : 2);
			gs_choose(p);
			gs_out(way);
			T_EQ_INT(gs_restarts, 0);
			T_EQ_STR(gs_table(), before);
		}
	}

	/* "go back to" takes back what is not written yet */
	gs_custom(0);
	const char *before = gs_table();

	gs_choose(VIDGFX_QUALITY);
	gs_item("go back to", true);
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
	gs_leave();
	T_EQ_STR(gs_table(), before);
	T_EQ_INT(gs_restarts, 0);
	gs_custom_end();
}

/* a server's line that leaves the page, or that opens one from it, drops the choice: it writes nothing then, nor later;
   but for one that ends the connection with an error ("disconnect"), where Com_Error has made the source the player's
   again before the menu is closed: the page is then left as by any way out */
TEST(gfxleave_a_servers_line_applies_nothing)
{
	static const char *const lines[] = { "t_gs_close\n", "t_gs_open\n", "t_gs_actions\n" };

	for (int i = 0; i < (int)ARRLEN(lines); i++)
	{
		const char *before;

		gs_custom(0);
		before = gs_table();
		gs_choose(VIDGFX_BALANCED);
		gs_line(true, lines[i]);
		gs_frame();
		gs_force_off();
		gs_frame();
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
		gs_leave();
		T_EQ_STR(gs_table(), before);
		T_EQ_INT(gs_restarts, 0);
	}

	/* t_gs_drop closes the menu in Com_Error's order, which is read as text: cl_network.c is not linked here */
	const char *at = gs_file("src/common/clientserver.c");

	T_REQUIRE(at != NULL);
	at = strstr(at, "\nCom_Error(int code");
	T_REQUIRE(at != NULL);
	T_CHECK(strstr(at, "\tCbuf_ResetSource();") && strstr(at, "\tCbuf_ResetSource();") < strstr(at, "\tCL_Drop();"));
	gs_custom(0);
	gs_choose(VIDGFX_BALANCED);
	gs_line(true, "t_gs_drop\n");
	T_CHECK(gs_menu == NULL);
	gs_frame();
	T_EQ_INT(gs_restarts, 1);
	gs_in_force(VIDGFX_BALANCED);
	gs_custom_end();
}

/* a restart that the page did not ask for (a server's vid_restart, Alt+Return), a page over the video page, and
   menu_video from under one: the choice waits as before, and once written it is not written again */
TEST(gfxleave_a_choice_outlives_a_restart)
{
	for (int way = 0; way < 4; way++)
	{
		const char *before;

		gs_custom(2);
		before = gs_table();
		gs_choose(VIDGFX_BALANCED);
		if (way)
		{
			gs_push(&gs_other);
		}
		if (way < 3)
		{
			VID_Restart_f();
			gs_frame();
			T_EQ_INT(gs_restarts, 1);
		}
		if (way == 1)
		{
			gs_leave();
		}
		else if (way)
		{
			gs_line(true, "t_gs_open\n");
		}
		T_CHECK(gs_menu == &s_video_menu);
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
		T_CHECK(strstr(s_gfx_list.generic.statusbar, "leaving") != NULL);
		T_EQ_INT(modes[s_mode_list.curvalue].modenum, 7);
		T_EQ_STR(gs_table(), before);
		gs_restarts = 0;
		gs_leave();
		T_EQ_INT(gs_restarts, 1);
		gs_in_force(VIDGFX_BALANCED);

		gs_line(false, "set r_md5 0\n");
		M_Menu_Video_f();
		VID_Restart_f();
		gs_frame();
		gs_leave();
		T_EQ_STR(Cvar_VariableString("r_md5"), "0");
		T_EQ_INT(gs_restarts, 2);
	}
	gs_custom_end();
}

/* another library runs in Metal's place after it, one that a line has named meanwhile: each value is back, with its writer,
   so is the empty save, and the box names it. When Metal itself does not start the game ends: the test after this one */
TEST(gfxleave_a_preset_that_another_library_runs_after_is_put_back_and_said)
{
	for (int way = 0; way < (int)ARRLEN(gs_ways); way++)
	{
		for (int mask = 0; mask < ((way == 4) ? 3 : 1); mask += 2)
		{
			const int fails = t_failures();
			const char *before;

			gs_custom(mask);
			before = gs_table();
			gs_choose(VIDGFX_BALANCED);
			gs_named = "metal";
			gs_fails_with = "r_rt_sun";
			gs_out(way);
			T_CHECK(!gs_asks());
			T_EQ_STR(gs_table(), before);
			T_EQ_STR(gs_screen(false), GS_OLD);
			T_EQ_STR(vid_loaded_renderer, "metal");
			T_CHECK(strstr(gs_said, "did not start") && strstr(gs_said, "\ngraphics preset"));
			if (way == 7)
			{
				gs_leave();
				T_CHECK(gs_item("go back to", false)->flags & QMF_GRAYED);
			}
			gs_restarts = 0;
			gs_force_off();
			gs_frame();
			T_EQ_INT(gs_restarts, 0);
			T_EQ_STR(gs_table(), before);
			if (t_failures() != fails)
			{
				printf("  left by \"%s\", mask %d\n", gs_ways[way], mask);
			}
		}
	}

	/* after a preset that ran: that one is back, and the save from before it stays; a line of the player's since stands */
	gs_custom(0);
	gs_choose(VIDGFX_PERFORMANCE);
	gs_leave();
	gs_line(false, "set r_md5 0\n");	/* for the restart */
	M_Menu_Video_f();
	const char *before = gs_table();

	gs_choose(VIDGFX_BALANCED);
	gs_named = "metal";
	gs_fails_with = "r_rt_sun";
	gs_pop();
	gs_frame();
	T_EQ_STR(gs_table(), before);
	gs_in_force_but(VIDGFX_PERFORMANCE, "r_md5", "0");
	M_Menu_Video_f();
	gs_choose(VIDGFX_BALANCED);
	gs_pop();
	gs_line(false, "set r_md5 2\nset r_metalfx_scale 0.7\n");
	gs_line(true, "set r_retexturing 3\n");
	gs_frame();
	T_EQ_STR(gs_saved("r_md5"), "2");
	T_EQ_STR(gs_saved("r_metalfx_scale"), "0.7");
	T_EQ_STR(gs_saved("r_retexturing"), "1");
	T_EQ_STR(Cvar_VariableString("r_presentation"), "0");

	/* a preset with no restart of its own goes back with the item that asked for one: here "ray tracing...", moved after
	   it, has the value that would need one; the save that it filled is empty again */
	gs_custom_effects(0);
	gs_set(false, "r_md5", "1");
	VID_MenuTick();
	gs_restart();
	gs_restarts = 0;
	char row[512];

	Q_strlcpy(row, gs_table(), sizeof(row));
	gs_choose(VIDGFX_QUALITY);
	gs_step("ray tracing...", 1);
	gs_named = "metal";
	gs_fails_with = "r_metalfx_scale";
	gs_fails_at = 0.75;
	gs_leave();
	T_EQ_INT(gs_restarts, 2);
	T_EQ_STR(vid_loaded_renderer, "metal");
	T_EQ_STR(gs_table(), row);
	T_CHECK(strstr(gs_said, "\ngraphics preset") && strstr(gs_said, "\nray tracing..."));

	/* "go back to" in the frame of the preset: the save that it emptied stays so */
	gs_custom(0);
	gs_choose(VIDGFX_PERFORMANCE);
	gs_leave();
	gs_line(false, "set r_md5 0\n");
	M_Menu_Video_f();
	gs_choose(VIDGFX_BALANCED);
	gs_item(GS_ADV, true);
	gs_pop();
	gs_item("go back to", true);
	gs_named = "metal";
	gs_fails_with = "r_metalfx";
	gs_fails_at = 1;
	gs_frame();
	T_CHECK(strstr(gs_said, "did not start") != NULL);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "");

	/* but one that a server's line dropped was not written: what an earlier preset wrote, and ran with, stays */
	gs_custom(0);
	gs_choose(VIDGFX_BALANCED);
	gs_leave();
	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	gs_step("brightness", 1);
	gs_named = "metal";
	gs_fails_with = "vid_gamma";
	gs_fails_at = Cvar_VariableValue("vid_gamma");
	gs_line(true, "t_gs_close\n");
	gs_frame();
	T_CHECK(strstr(gs_said, "\nbrightness") && !strstr(gs_said, "graphics preset"));
	gs_in_force(VIDGFX_BALANCED);

	/* kept with a "yes": when another renderer does not start later, it is not the preset's doing */
	gs_custom(0);
	gs_choose(VIDGFX_BALANCED);
	gs_step("fullscreen", 1);
	gs_out(4);
	gs_frame();
	gs_item(GS_YES, true);
	gs_frame();
	T_EQ_STR(vid_loaded_renderer, "metal");
	gs_line(false, "set vid_renderer mylib\n");
	gs_restart();
	T_EQ_STR(vid_loaded_renderer, "mylib");
	gs_step("resolution", 1);
	gs_fails = "mylib";
	gs_fails_with = "vid_renderer";
	gs_item("apply", true);
	gs_frame();
	T_CHECK(strstr(gs_said, "resolution") && !strstr(gs_said, "graphics preset"));
	gs_in_force(VIDGFX_BALANCED);
	gs_custom_end();
}

/* Metal does not start after a preset was chosen: the game ends, and the preset stays. The configuration has it, and beside
   it the player's own values, which "go back to" writes back. No preset is known that stops Metal: what does, a
   missing file say, does so with any setting */
static void
GsPresetEnds(void *arg)
{
	gs_custom(0);
	gs_choose(VIDGFX_BALANCED);
	gs_fails = "metal";
	gs_fails_with = "r_rt_sun";
	gs_out(0);
}

TEST(gfxleave_a_preset_stays_where_metal_does_not_start)
{
	char out[16384];

	T_CHECK(t_expect_exit(GsPresetEnds, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "has to end.\nmetal: why metal\n\nbox\n") != NULL);
	T_CHECK(strstr(out, "\nr_rt_sun at the end: 1\n") != NULL);
	T_CHECK(strstr(out, va("\nthe player's own at the end: preset=%d:", VIDGFX_BALANCED)) != NULL);
}

/* value into cvar as the text of the game that runs here writes it */
static void
gs_game(const char *cvar, const char *value)
{
	gs_line(false, va("set %s 9\n", cvar));
	Cbuf_AddGameText(va("set %s %s\n", cvar, value));
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString(cvar), value);
	T_EQ_INT(Cvar_ServerWrote(cvar), TEXT_GAME);
}

/* a value of the running game's that the player's choice, or the writing of config.cfg, put away, and that a "no" or a
   renderer that does not take the choice, or does not start with it, brings back: words of both, not another server's own, which that server could have sent (FIX456) */
TEST(gfxleave_the_running_games_value_comes_back_as_no_servers_own)
{
	gs_move(0);
	gs_game("r_mode", "8");
	gs_restart();
	gs_step("resolution", 1);
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_CHECK(gs_asks());
	T_EQ_INT(Cvar_ServerWrote("r_mode"), TEXT_PLAYER);
	gs_item(GS_NO, true);
	gs_frame();
	T_EQ_STR(gs_screen(false), "metal 8 0 ");
	T_EQ_INT(Cvar_ServerWrote("r_mode"), TEXT_BOTH);
	T_EQ_STR(gs_saved("r_mode"), GS_UNSAVED);

	/* the configuration written while the question for fullscreen waits */
	gs_move(0);
	gs_game("r_mode", "8");
	gs_restart();
	gs_step("fullscreen", 1);
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_CHECK(gs_asks());
	T_EQ_STR(gs_saved("r_mode"), GS_UNSAVED);
	T_EQ_STR(gs_screen(false), "metal 8 1 ");
	T_EQ_INT(Cvar_ServerWrote("r_mode"), TEXT_BOTH);
	gs_item(GS_NO, true);
	gs_frame();

	/* an item that the renderer does not take */
	gs_open("mylib");
	gs_leave();
	gs_game("r_anisotropic", "4");
	M_Menu_Video_f();
	gs_aniso();
	T_CHECK(Menu_SlideItem(gs_menu, 1));
	T_EQ_INT(Cvar_ServerWrote("r_anisotropic"), TEXT_PLAYER);
	VID_MenuTick();
	Cvar_Set("r_anisotropic", "2");
	gs_menu->draw(gs_menu);
	T_EQ_STR(Cvar_VariableString("r_anisotropic"), "4");
	T_EQ_INT(Cvar_ServerWrote("r_anisotropic"), TEXT_BOTH);
	gs_set(false, "r_anisotropic", "0");

	gs_custom(0);
	gs_game("r_metalfx_scale", "0.3");
	gs_choose(VIDGFX_BALANCED);
	gs_named = "metal";
	gs_fails_with = "r_rt_sun";
	gs_leave();
	T_CHECK(strstr(gs_said, "did not start") != NULL);
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.3");
	T_EQ_INT(Cvar_ServerWrote("r_metalfx_scale"), TEXT_BOTH);
	T_EQ_STR(gs_saved("r_metalfx_scale"), GS_UNSAVED);
	gs_custom_end();
}

/* a server's value is there again, and under it the player's own one, as before the choice */
static void
gs_own_under(const char *what, const char *cvar, const char *servers, const char *own)
{
	if (strcmp(Cvar_VariableString(cvar), servers) || Cvar_ServerWrote(cvar) != TEXT_SERVER ||
		strcmp(Cvar_ServerReplaced(cvar), own))
	{
		t_fail(__FILE__, __LINE__, "%s: %s is %s, writer %d, own \"%s\"; want %s, writer %d, own \"%s\"", what, cvar,
			Cvar_VariableString(cvar), Cvar_ServerWrote(cvar), Cvar_ServerReplaced(cvar), servers, TEXT_SERVER, own);
	}
}

/* what a page puts back over a server's value: a mode or fullscreen that is not kept, one that config.cfg is written
   without, an item that the renderer does not take in its frame or in a restart, a preset that it does not start with. The
   player's own value under the server's is still there (TASK379) */
TEST(gfxleave_the_players_own_value_stays_under_a_servers)
{
	/* the player's own mode is 6 (gs_move) */
	for (int typed = 0; typed < 2; typed++)
	{
		gs_move(0);
		gs_set(true, "r_mode", "8");
		gs_restart();
		if (typed)
		{
			/* since the renderer started they had another one, which a server then wrote over */
			gs_set(false, "r_mode", "5");
			gs_set(true, "r_mode", "9");
			M_Menu_Video_f();	/* the page as it is now */
			M_Menu_Video_f();
		}
		gs_step("resolution", 1);
		gs_item("apply", true);
		gs_frame();
		gs_frame();
		T_CHECK(gs_asks());
		gs_item(GS_NO, true);
		gs_frame();
		gs_own_under(typed ? "a \"no\", another own one since" : "a \"no\"", "r_mode", "8", typed ? "5" : "6");
	}

	/* config.cfg is written while the question for fullscreen waits: the mode goes back for it, and is there again */
	gs_move(0);
	gs_set(true, "r_mode", "8");
	gs_restart();
	gs_step("fullscreen", 1);
	gs_item("apply", true);
	gs_frame();
	gs_frame();
	T_CHECK(gs_asks());
	gs_set(true, "r_mode", "9");
	gs_write();
	gs_own_under("config.cfg written", "r_mode", "9", "6");
	gs_item(GS_NO, true);
	gs_frame();
	gs_own_under("a \"no\" after it", "r_mode", "8", "6");

	/* in the renderer's frame */
	gs_open("mylib");
	gs_leave();
	gs_set(false, "r_anisotropic", "2");
	gs_set(true, "r_anisotropic", "4");
	M_Menu_Video_f();
	gs_aniso();
	T_CHECK(Menu_SlideItem(gs_menu, 1));
	VID_MenuTick();
	Cvar_SetByRenderer("r_anisotropic", "1");
	gs_menu->draw(gs_menu);
	gs_own_under("refused in a frame", "r_anisotropic", "4", "2");
	while (gs_menu)
	{
		gs_leave();
	}
	gs_own_under("refused in a frame, and the pages left", "r_anisotropic", "4", "2");	/* no choice of theirs (MineLeave) */
	gs_line(false, "set r_anisotropic 0\n");

	/* in a restart */
	gs_open("metal");
	gs_set(false, "vid_gamma", "1.2");
	gs_set(true, "vid_gamma", "1.500000");
	gs_restart();
	gs_step("brightness", 1);
	gs_refused = "vid_gamma";
	gs_instead = "2";
	gs_leave();
	gs_own_under("refused in a restart", "vid_gamma", "1.500000", "1.2");
	gs_line(false, "set vid_gamma 1\n");

	/* in the restart of a page behind the video page, which is left after it */
	gs_open("metal");
	gs_set(false, "gl1_intensity", "1.2");
	gs_set(true, "gl1_intensity", "1.500000");
	gs_restart();
	gs_item("advanced...", true);
	gs_step("color intensity", 1);
	gs_refused = "gl1_intensity";
	gs_instead = "2";
	gs_leave();
	T_CHECK(gs_menu == &s_video_menu);
	gs_own_under("refused behind the video page", "gl1_intensity", "1.500000", "1.2");
	gs_leave();
	gs_own_under("refused behind the video page, and that left", "gl1_intensity", "1.500000", "1.2");
	T_EQ_STR(gs_saved("gl1_intensity"), GS_UNSAVED);
	gs_line(false, "set gl1_intensity 1\n");

	/* a preset, over a value that a server named, and over one that was derived from a server's: config.cfg has the own one
	   there (FIX482), and still has it. The third time the page stays open for it, and is left after (TASK390) */
	for (int k = 0; k < 3; k++)
	{
		const int derived = k == 1;

		gs_custom(0);
		gs_set(false, "r_metalfx_scale", "0.9");
		if (derived)
		{
			Cvar_Get("t_gs_from", "0", 0);
			gs_set(true, "t_gs_from", "1");
			Cvar_SetFrom("r_metalfx_scale", "0.3", "t_gs_from");
			gs_line(false, "set t_gs_from 0\n");
		}
		else
		{
			gs_set(true, "r_metalfx_scale", "0.3");
		}
		T_EQ_STR(gs_saved("r_metalfx_scale"), derived ? "0.9" : GS_UNSAVED);
		gs_choose(VIDGFX_BALANCED);
		gs_named = "metal";
		gs_fails_with = "r_rt_sun";
		if (k == 2)
		{
			gs_item(GS_ADV, true);
			gs_frame();
			while (gs_menu)
			{
				gs_leave();
			}
		}
		else
		{
			gs_leave();
		}
		T_CHECK(strstr(gs_said, "did not start") != NULL);
		gs_own_under("a preset", "r_metalfx_scale", "0.3", "0.9");
		T_EQ_STR(gs_saved("r_metalfx_scale"), derived ? "0.9" : GS_UNSAVED);
		gs_custom_end();
	}
}

/* two presets before the restart comes: one restart, and what ran before the first is what comes back */
TEST(gfxleave_two_before_the_restart)
{
	for (int fail = 0; fail < 2; fail++)
	{
		const char *before;

		gs_custom(0);
		before = gs_table();
		gs_choose(VIDGFX_BALANCED);
		gs_pop();
		M_Menu_Video_f();
		gs_item("graphics preset", false);
		while (s_gfx_list.curvalue != VIDGFX_PERFORMANCE && Menu_SlideItem(gs_menu, -1))
		{
		}
		gs_named = fail ? "metal" : NULL;
		gs_fails_with = "r_metalfx_scale";
		gs_fails_at = 1;
		gs_pop();
		gs_frame();
		T_EQ_INT(gs_restarts, fail ? 2 : 1);
		if (fail)
		{
			T_EQ_STR(gs_table(), before);
		}
		else
		{
			gs_in_force(VIDGFX_PERFORMANCE);
		}
	}
	gs_custom_end();
}

/* "apply" with a preset and one of the three: one restart, the question is about that one, and a "no" keeps the preset */
TEST(gfxleave_apply_asks_about_the_three_alone)
{
	for (int mask = 2; mask < 8; mask += 2)
	{
		for (int way = 0; way < 3; way++)
		{
			gs_custom(mask);
			gs_choose(VIDGFX_PERFORMANCE);
			gs_out(4);
			gs_frame();
			T_EQ_INT(gs_restarts, 1);
			T_CHECK(gs_asks());
			T_EQ_STR(gs_screen(true), GS_OLD);
			gs_in_force(VIDGFX_PERFORMANCE);
			if (way < 2)
			{
				gs_item(way ? GS_YES : GS_NO, true);
			}
			cls.realtime += 60000;
			gs_frame();
			T_CHECK(!gs_asks());
			T_EQ_INT(gs_restarts, (way == 1) ? 1 : 2);
			T_EQ_STR(gs_screen(false), (way == 1) ? gs_moved(mask) : GS_OLD);
			gs_in_force(VIDGFX_PERFORMANCE);
			T_EQ_INT(s_gfx_list.curvalue, VIDGFX_PERFORMANCE);
		}
	}

	/* a mode that Metal does not start with takes no preset with it */
	gs_custom(2);
	gs_choose(VIDGFX_BALANCED);
	gs_named = "metal";
	gs_fails_with = "r_mode";
	gs_fails_at = 7;
	gs_out(4);
	T_CHECK(!gs_asks());
	T_EQ_STR(gs_screen(false), GS_OLD);
	T_CHECK(strstr(gs_said, "resolution") && !strstr(gs_said, "graphics preset"));
	gs_in_force(VIDGFX_BALANCED);

	/* once Metal runs with the preset it waits for nothing: when Metal then fails with the old mode, after the "no",
	   that is not the preset's doing */
	gs_custom(2);
	gs_choose(VIDGFX_BALANCED);
	gs_out(4);
	gs_frame();
	T_CHECK(gs_asks());
	T_EQ_INT(s_gfx_try.waits, 0);
	gs_named = "metal";
	gs_fails_with = "r_mode";
	gs_fails_at = 6;
	gs_item(GS_NO, true);
	gs_frame();
	T_CHECK(strcmp(vid_loaded_renderer, "metal") != 0);
	T_CHECK(strstr(gs_said, "another one now") && !strstr(gs_said, "graphics preset"));
	gs_in_force(VIDGFX_BALANCED);
	gs_custom_end();
}

/* The window's close button, as "quit" does, closes the menu before the engine ends and writes the configuration, with
   no frame between: the preset is saved, also where the client reads the quit while a server's line runs (FIX513).
   sdl3.c is not linked here, so its order is read as text, and tests/menu/menukey_test.c runs its lines. */
TEST(gfxleave_the_window_closed_keeps_it)
{
	const char *text = gs_file("src/client/input/sdl3.c"), *at, *off, *quit;

	T_REQUIRE(text != NULL);
	at = strstr(text, "case SDL_EVENT_QUIT :");
	T_REQUIRE(at != NULL);
	off = strstr(at, "\t\t\t\tM_ForceMenuOff();\n");
	quit = strstr(at, "\t\t\t\tCom_Quit();\n");
	T_CHECK(off && quit && off < quit && quit < strstr(at, "break;"));

	for (int server = 0; server < 2; server++)
	{
		gs_custom(2);
		gs_choose(VIDGFX_QUALITY);
		gs_line(server, "t_gs_quit\n");
		gs_in_force(VIDGFX_QUALITY);
		T_EQ_STR(gs_screen(true), GS_OLD);
		T_EQ_INT(gs_restarts, 0);
		gs_custom_end();
	}
}

/* cl_main.c is not linked here: each frame gives the question its time, and the configuration is written around it */
TEST(try_the_client_runs_it)
{
	const char *text = gs_file("src/client/cl_main.c"), *at, *end;

	T_REQUIRE(text != NULL);
	at = strstr(text, "\nCL_WriteConfigFile(FILE *f, mode_t rights)");
	T_REQUIRE(at != NULL);
	end = strstr(at, "\n}");
	at = strstr(at, "VID_MenuHoldScreen(true);\n\tCvar_WriteVariables(f);\n\tVID_MenuHoldScreen(false);");
	T_CHECK(at && at < end);
	at = strstr(text, "\nCL_Frame(int");
	T_REQUIRE(at != NULL);
	T_CHECK(strstr(at, "VID_MenuTick();") && strstr(at, "VID_MenuTick();") < strstr(at, "VID_CheckChanges();"));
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
	gs_asked = false;
	VID_MenuInit();
	VID_MenuRestarted();
}

/* every table cvar at preset p's value, the player's, and the renderer started with them */
static void
gs_running(int p)
{
	gs_setup();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *want = gs_value(p, i);

		gs_set(false, VidRules_GfxRow(i)->cvar, want ? want : "1");
	}
	gs_start();
}

/* the restart the menu asked for, with the vid_restart commands queued (Alt + Return's); both are then none */
static int
gs_wants(void)
{
	static char text[8192];
	const int n = Q_min(cmd_text.cursize, (int)sizeof(text) - 1);
	int found = gs_asked;

	gs_asked = false;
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
	if (gs_menu != &s_video_menu)
	{
		M_Menu_Video_f();
	}
	if (s_gfx_back >= 0 && s_gfx_back < VIDGFX_COUNT)
	{
		gs_item("go back to", true);	/* the preset that was changed by hand; once more is the player's own */
	}
	gs_item("go back to", true);
	gs_force_off();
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
			/* r_md5 and r_retexturing are on with any number but 0 */
			const qboolean onoff = VidRules_GfxRow(i)->restart && VidRules_GfxRow(i)->value;
			int want = 0;

			for (size_t k = 0; k < ARRLEN(at_restart); k++)
			{
				want |= !strcmp(cv, at_restart[k]);
			}
			/* two values that no preset has; without a display for HDR Quality is in force with any r_hdr (FIX534) */
			for (int k = 0; k < 2 && gs_value(p, i) && !(p == VIDGFX_QUALITY && !strcmp(cv, "r_hdr")); k++)
			{
				gs_running(p);
				gs_set(false, cv, onoff ? "0" : k ? "0.7" : "5");
				gs_start();
				gs_apply(p);
				T_EQ_INT(gs_wants(), want);
				T_EQ_STR(Cvar_VariableString(cv), gs_value(p, i));
			}
		}
	}
	gs_teardown();
}

/* the page's mode item asks for a restart only when it was moved, with a preset and without one; a slider's value that
   waits for one has it as "apply" closes its page, once */
TEST(gfx_restart_of_the_mode_item)
{
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	gs_running(VIDGFX_QUALITY);
	Cvar_Set("r_mode", "4");
	gs_start();
	gs_apply(VIDGFX_CUSTOM);
	T_EQ_INT(gs_wants(), 0);

	gs_set(false, "r_metalfx_scale", "0.5");
	M_Menu_Video_f();
	Menu_SlideItem((gs_item("resolution", false), gs_menu), 1);
	Menu_SlideItem((gs_item("graphics preset", false), gs_menu), 1);
	gs_item("apply", true);
	T_CHECK(strcmp(Cvar_VariableString("r_mode"), "4") != 0);
	T_EQ_INT(gs_wants(), 1);
	gs_start();
	T_CHECK(gs_asks());
	gs_force_off();   /* a "no" */
	T_EQ_STR(Cvar_VariableString("r_mode"), "4");
	T_EQ_INT(gs_wants(), 1);
	gs_start();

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
			gs_item(GS_ADV, true);
			Menu_SlideItem((gs_item("color intensity", false), gs_menu), 1);
		}
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_wants(), waits > 0);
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
		T_EQ_INT(gs_wants(), !k);

		/* the restart is made */
		gs_start();
		gs_set(false, "r_metalfx_scale", "0.5");
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_wants(), 0);
	}

	/* a server's mode is no choice of the player's: the preset asks for no restart that would run it */
	gs_set(false, "r_metalfx_scale", "0.5");
	gs_set(true, "r_mode", "9");
	gs_apply(VIDGFX_QUALITY);
	T_EQ_INT(gs_wants(), 0);
	T_EQ_STR(gs_saved("r_mode"), GS_UNSAVED);
	gs_line(false, "set r_mode 4\n");
	gs_teardown();
}

/* a restart setting that a server, or the player, wrote after the renderer started with another value: the preset
   that holds the same value, or "go back to", asks for the restart that was not made */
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
		Menu_SlideItem((gs_item("interface size", false), gs_menu), 1);   /* the page is built anew: no start of the renderer */
		Menu_SlideItem((gs_item("interface size", false), gs_menu), -1);
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_wants(), 1);
		T_EQ_STR(gs_saved("r_md5"), "1");

		/* the restart is made: the same again asks for none */
		gs_start();
		gs_set(false, "r_metalfx_scale", "0.5");
		gs_apply(VIDGFX_QUALITY);
		T_EQ_INT(gs_wants(), 0);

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
		T_EQ_INT(gs_wants(), 1);
	}
	gs_teardown();
}

/* a server wrote every setting of the table before the first preset, and the engine has written over that since, so what
   the player had is not known any more: nothing is their own, and the second preset does not keep the first one's
   values as such */
TEST(gfx_kept_settings_are_never_a_presets)
{
	char v[VIDGFX_VALUELEN];

	gs_setup();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		gs_set(true, VidRules_GfxRow(i)->cvar, "6");
		Cvar_Set(VidRules_GfxRow(i)->cvar, "7");
		T_EQ_INT(Cvar_ServerWrote(VidRules_GfxRow(i)->cvar), TEXT_SERVER);
	}
	gs_apply(VIDGFX_BALANCED);
	gs_apply(VIDGFX_PERFORMANCE);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		T_CHECK(!VidRules_GfxSavedValue(Cvar_VariableString(VIDGFX_SAVED_CVAR), i, v, sizeof(v)));
	}
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), gs_word(VIDGFX_PERFORMANCE));
	M_Menu_Video_f();
	T_EQ_STR(gs_item("go back to", false)->statusbar, "none of yours kept: empties the save");
	gs_restore();
	T_CHECK(gs_now() == VIDGFX_PERFORMANCE);

	/* restored: the next preset keeps what is there as the player's, a preset's value too where none was kept,
	   and the one after it the same ones */
	gs_set(false, "r_hdr", "1");
	gs_apply(VIDGFX_BALANCED);
	gs_apply(VIDGFX_QUALITY);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), va("%s r_presentation=0 r_metalfx=0 r_metalfx_scale=1 "
		"r_rt_denoiser=1 r_anisotropic=16 r_md5=1 r_retexturing=1 r_hdr=1 r_rt_shadows=0 r_rt_sun=0 r_rt_ao=0 "
		"r_rt_water=0 r_rt_gunshadow=0", gs_word(VIDGFX_QUALITY)));
	M_Menu_Video_f();
	T_EQ_STR(s_gfx_restore.generic.statusbar, "your values from before the preset");
	gs_restore();
	T_EQ_STR(gs_saved("r_hdr"), "1");
	T_EQ_STR(gs_saved("r_presentation"), "0");
	gs_teardown();
}

/* "apply" with no preset chosen: a value marked "restart" was written away and back since the renderer started. One
   restart, for the preset that the player applied last alone (FIX444) */
TEST(gfx_apply_restarts_for_the_preset_applied_last)
{
	for (int applied = 0; applied < 2; applied++)
	{
		gs_running(VIDGFX_BALANCED);
		Cvar_Set(VIDGFX_SAVED_CVAR, applied ? "preset=1" : "");
		gs_set(false, "r_md5", "0");
		gs_set(false, "r_md5", "1");
		gs_apply(VIDGFX_CUSTOM);
		T_EQ_INT(gs_wants(), applied);
	}
	gs_teardown();
}

/* the player's preset in force, one of its numbers written again by a server, spelled another way: "apply" makes it
   the player's again, also at the next start of the game */
TEST(gfx_apply_reclaims_a_respelled_value)
{
	static const char *const respelled[][2] = { { "r_metalfx_scale", "0.500" }, { "r_md5", "1.0" }, { "r_md5", "2" },
		{ "r_retexturing", "2" }, { "r_retexturing", "0.5" } };	/* another number that is on is the preset's too */

	for (size_t k = 0; k < ARRLEN(respelled); k++)
	{
		const char *cv = respelled[k][0];

		gs_setup();
		gs_apply(VIDGFX_BALANCED);
		gs_start();
		gs_set(true, cv, respelled[k][1]);
		T_EQ_STR(gs_saved(cv), GS_UNSAVED);
		gs_apply(VIDGFX_CUSTOM);   /* the item still reads Balanced */
		T_EQ_STR(gs_saved(cv), gs_value(VIDGFX_BALANCED, gs_row(cv)));
	}

	/* in the visit that wrote the preset, for a page that was opened; and the one that ran before, when Metal did not
	   start with the next one (TASK368) */
	for (int fail = 0; fail < 2; fail++)
	{
		gs_custom(0);
		if (fail)
		{
			gs_choose(VIDGFX_PERFORMANCE);
			gs_leave();
			M_Menu_Video_f();
			viddef.width = GS_W / 2;	/* there Quality is Ray traced, which needs the restart */
			viddef.height = GS_H / 2;
			gs_named = "metal";
			gs_fails_with = "r_presentation";
		}
		gs_choose(fail ? VIDGFX_QUALITY : VIDGFX_BALANCED);
		gs_out(GS_PAGES);
		gs_leave();
		T_CHECK(gs_menu == &s_video_menu);
		gs_set(true, "r_metalfx_scale", fail ? "1.0" : "0.500");
		gs_out(4);
		T_EQ_STR(gs_saved("r_metalfx_scale"), fail ? "1" : "0.5");
	}
	viddef.width = GS_W;
	viddef.height = GS_H;
	gs_custom_end();

	/* an item of the page that the player moved in the same "apply" stands, and so does a server's other number */
	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	gs_set(true, "r_hdr", "0.0");
	M_Menu_Video_f();
	gs_set(true, "r_retexturing", "0");
	gs_aniso_step(-1);
	gs_item("apply", true);
	T_EQ_STR(gs_saved("r_anisotropic"), "8");
	T_EQ_STR(gs_saved("r_retexturing"), GS_UNSAVED);
	T_EQ_STR(gs_saved("r_hdr"), "0");
	gs_teardown();
}

/* TASK384: a platform with no "apply" on the page: there the player takes the values back by leaving it, and never by a
   server's line that closes it. Only the same number is taken, and the look at the page restarts nothing. On a Mac
   leaving takes nothing back, and "apply" does (above) */
TEST(gfx_reclaim_without_apply)
{
	/* the number again, and another one that is on, as the preset counts it */
	for (int n = 0; n < VIDPLAT_COUNT * 2; n++)
	{
		const int p = n / 2;
		const char *const want = (p == VIDPLAT_MAC) ? GS_UNSAVED : "1", *const servers_on = (n % 2) ? "2" : "1.0";
		int restarts;

		gs_custom(0);
		gs_apply(VIDGFX_BALANCED);
		gs_frame();
		gs_start();
		gs_force_off();
		T_EQ_STR(gs_saved("r_md5"), "1");
		gs_set(true, "r_md5", servers_on);
		restarts = gs_restarts;
		VidRules_SetPlatform((vidplat_t)p);
		for (int servers = 1; servers >= 0; servers--)
		{
			M_Menu_Video_f();
			{
				int there = 0;

				for (int i = 0; i < gs_menu->nitems; i++)
				{
					there |= gs_menu->items[i] == &s_apply_action;
				}
				T_EQ_INT(there, p == VIDPLAT_MAC);
			}
			if (servers)
			{
				gs_line(true, "t_gs_close\n");
				T_CHECK(gs_menu == NULL);
				T_EQ_STR(Cvar_VariableString("r_md5"), servers_on);	/* nothing was written */
				T_EQ_STR(gs_saved("r_md5"), GS_UNSAVED);
				continue;
			}
			gs_set(true, "r_retexturing", "0");
			gs_leave();
			T_EQ_STR(gs_saved("r_md5"), want);
		}
		T_EQ_STR(gs_saved("r_retexturing"), GS_UNSAVED);
		T_EQ_INT(gs_restarts, restarts);
		VidRules_SetPlatform(VIDPLAT_MAC);
		gs_custom_end();
	}
}

/* the player applied Balanced, set cv to a value of their own, and a server wrote the preset's number over it: the
   item reads Balanced again, and "apply" does not make the server's value the player's */
static void
gs_left(const char *cv, const char *own)
{
	const char *want = gs_value(VIDGFX_BALANCED, gs_row(cv));

	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	gs_start();
	gs_set(false, cv, own);
	T_CHECK(gs_now() == VIDGFX_CUSTOM);
	gs_set(true, cv, want);
	gs_apply(VIDGFX_CUSTOM);
	T_EQ_INT(s_gfx_opened, VIDGFX_BALANCED);
	T_EQ_STR(gs_saved(cv), GS_UNSAVED);
}

TEST(gfx_apply_leaves_a_row_set_by_hand)
{
	gs_left("r_md5", "0");
	gs_left("r_presentation", "3");
	gs_left("r_rt_shadows", "0");
	gs_left("r_rt_gunshadow", "1");
	gs_left("r_hdr", "1");
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const vidgfx_row_t *r = VidRules_GfxRow(i);

		gs_left(r->cvar, (r->restart && r->value) ? "0" : "0.25");	/* r_md5 and r_retexturing: 0.25 is on */
	}

	/* by the page's item, not a line */
	gs_setup();
	gs_apply(VIDGFX_BALANCED);
	M_Menu_Video_f();
	gs_aniso_step(-1);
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
		gs_set(true, VidRules_GfxRow(i)->cvar, gs_value(VIDGFX_BALANCED, i));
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
	gs_aniso_step(1);
	gs_press_apply();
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
	int look, hdr;
	static const struct { const char *save; int names; } saves[] = {
		{ "preset=0", 0 }, { "preset=1", 1 }, { "preset=1 ", 1 }, { "preset=2 r_hdr=1", 2 },
		{ "preset=", -1 }, { "preset= 1", -1 }, { "preset= r_hdr=1", -1 }, { "preset=3", -1 }, { "preset=99", -1 },
		{ "preset=1x", -1 }, { "preset=01", -1 }, { "preset=-0", -1 }, { "preset=+1", -1 }, { "preset=.", -1 },
		{ "preset", -1 }, { "preset 1", -1 }, { "r_hdr=1 preset=1", -1 }, { "preset=18446744073709551617", -1 },
	};

	for (size_t k = 0; k < ARRLEN(saves); k++)
	{
		T_EQ_INT(VidRules_GfxApplied(saves[k].save, &look, &hdr), saves[k].names);
		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			gs_running(p);
			Cvar_Set(VIDGFX_SAVED_CVAR, saves[k].save);
			gs_line(true, va("set r_anisotropic %s.0\n", gs_value(p, gs_row("r_anisotropic"))));
			T_EQ_STR(gs_saved("r_anisotropic"), GS_UNSAVED);
			gs_apply(VIDGFX_CUSTOM);
			T_EQ_INT(s_gfx_opened, (saves[k].names < 0 || saves[k].names == p) ? p : VIDGFX_CUSTOM);	/* another one was chosen */
			T_EQ_STR(gs_saved("r_anisotropic"),
				(saves[k].names == p) ? gs_value(p, gs_row("r_anisotropic")) : GS_UNSAVED);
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
			gs_set(true, cv, gs_value(VIDGFX_BALANCED, i));
		}
		Q_strlcpy(vid_loaded_renderer, (own == 2) ? "mylib2" : "metal", sizeof(vid_loaded_renderer));
		gs_apply(VIDGFX_CUSTOM);
		T_EQ_INT(s_gfx_opened, (own == 1) ? VIDGFX_CUSTOM : VIDGFX_BALANCED);
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			T_EQ_STR(gs_saved(VidRules_GfxRow(i)->cvar), GS_UNSAVED);
		}
	}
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

		M_Menu_Video_f();
		gs_aniso();
		SZ_Clear(&cmd_text);
		gs_item("re-release pak0", false);
		gs_menu->key(gs_menu, 'x');
		T_EQ_STR(s_tex_pak.buffer, "x");	/* the field takes what is typed */
		Q_strlcpy(s_tex_pak.buffer, paths[k], sizeof(s_tex_pak.buffer));
		gs_menu->draw(gs_menu);
		item = gs_item("import models", true);
		if (k + 1 < ARRLEN(paths))
		{
			s_tex_import.generic.callback(&s_tex_import);	/* its own refusal, behind the greying */
			T_EQ_INT(cmd_text.cursize, 0);
			T_EQ_STR(item->statusbar, "a quote or control character is in it");
			gs_force_off();
		}
		else
		{
			T_CHECK(cmd_text.cursize > 0);
		}
	}
	gs_teardown();
}

/* the greyed "go back to", picked all the same: it does nothing */
TEST(gfx_restore_greyed_does_nothing)
{
	gs_running(VIDGFX_BALANCED);
	M_Menu_Video_f();
	T_CHECK(gs_item("go back to", false)->flags & QMF_GRAYED);
	/* a save made while the page is open: the item is greyed until the page is drawn anew */
	Cvar_Set(VIDGFX_SAVED_CVAR, "r_md5=0");
	gs_item("go back to", true);
	s_gfx_restore.generic.callback(&s_gfx_restore);   /* the item's own refusal, behind Menu_SelectItem's */
	T_EQ_INT(gs_wants(), 0);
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
		T_EQ_INT(gs_wants(), 1);
	}
	gs_teardown();
}

/* TASK193: "all light" and the presets on a GPU without the temporal scaler, in the menu as slices D to F left it */

/* the row stepped until it shows light, with what r_presentation then is */
static menulist_s *
gs_look(int light)
{
	menulist_s *l = gs_light(light);

	T_EQ_STR(Cvar_VariableString("r_presentation"), (light == VIDLIGHT_ALL) ? "3" : "0");
	return l;
}

/* every page closed, and the frame after; then the video page again */
static void
gs_again(void)
{
	gs_force_off();
	gs_frame();
	M_Menu_Video_f();
}

/* written as the item moves, the line under it says when it shows, one restart as the page is left; back to what runs is
   no change; and where the renderer does not start with it, the old one is back and the menu says so */
TEST(vidapply_ray_traced_is_chosen_like_the_others)
{
	{
		gs_open("metal");
		T_EQ_STR(gs_look(VIDLIGHT_ALL)->generic.statusbar, "the renderer restarts when you leave");
		T_EQ_STR(gs_saved("r_presentation"), "3");
		T_EQ_INT(gs_restarts, 0);
		gs_leave();
		T_EQ_INT(gs_restarts, 1);
		gs_again();
		T_EQ_INT(gs_restarts, 1);
		T_EQ_INT(s_light, VIDLIGHT_ALL);
		T_EQ_STR(s_rt_list.generic.statusbar, "traced light in place of the light maps");
		T_EQ_STR(gs_said, "");

		/* turned back, and on again: it is what runs */
		gs_look(VIDLIGHT_OFF);
		gs_look(VIDLIGHT_ALL);
		gs_again();
		T_EQ_INT(gs_restarts, 1);

		/* turned back, and left */
		gs_look(VIDLIGHT_OFF);
		T_EQ_INT(gs_restarts, 1);
		gs_again();
		T_EQ_INT(gs_restarts, 2);
		T_EQ_STR(gs_saved("r_presentation"), "0");

		/* Metal does not start with it */
		gs_look(VIDLIGHT_ALL);
		gs_named = "metal";
		gs_fails_with = "r_presentation";
		gs_fails_at = VIDPRES_RTPRIMARY;
		cls.key_dest = key_menu;
		gs_again();
		T_EQ_INT(gs_restarts, 4);
		T_EQ_STR(vid_loaded_renderer, "metal");
		T_EQ_STR(gs_saved("r_presentation"), "0");
		T_EQ_INT(s_light, VIDLIGHT_OFF);	/* as it was, not the "effects" on the way */
		T_EQ_STR(gs_said, "The renderer did not start with this.\nThe old setting is back:\nray tracing...");
		cls.key_dest = key_game;
	}
	gs_teardown();
}

/* a server's line has written r_presentation: before the page opened, the same value or another, and while it is open */
TEST(vidapply_ray_traced_over_a_servers_value)
{
	{
		/* the server's Ray traced is shown, and is not the player's until they choose it */
		gs_server_runs("metal", "r_presentation", "3");
		gs_restarts = 0;
		T_EQ_STR(gs_look(VIDLIGHT_ALL)->generic.statusbar, "traced light in place of the light maps");
		gs_again();
		T_EQ_STR(gs_saved("r_presentation"), GS_UNSAVED);
		gs_look(VIDLIGHT_EFFECTS);
		gs_look(VIDLIGHT_ALL);
		gs_again();
		T_EQ_STR(gs_saved("r_presentation"), "3");
		T_EQ_INT(gs_restarts, 0);

		/* over the server's Enhanced: the player's, or, when Metal does not start with it, the server's again */
		for (int fail = 0; fail < 2; fail++)
		{
			gs_server_runs("metal", "r_presentation", "1");
			gs_look(VIDLIGHT_ALL);
			T_EQ_STR(gs_saved("r_presentation"), "3");
			gs_named = fail ? "metal" : NULL;
			gs_fails_with = "r_presentation";
			gs_fails_at = VIDPRES_RTPRIMARY;
			gs_restarts = 0;
			gs_again();
			T_EQ_INT(gs_restarts, 1 + fail);
			T_EQ_STR(Cvar_VariableString("r_presentation"), fail ? "1" : "3");
			T_EQ_STR(gs_saved("r_presentation"), fail ? GS_UNSAVED : "3");
		}

		/* a server's line after the choice: the number that the player chose stays theirs, what runs is the server's */
		gs_open("metal");
		gs_look(VIDLIGHT_ALL);
		gs_line(true, "set r_presentation 3\n");
		T_EQ_STR(gs_saved("r_presentation"), "3");
		gs_line(true, "set r_presentation 0\n");
		gs_again();
		T_EQ_INT(gs_restarts, 0);
		T_EQ_INT(s_light, VIDLIGHT_EFFECTS);
		T_EQ_STR(gs_saved("r_presentation"), GS_UNSAVED);
	}
	gs_teardown();
}

/* FIX439: each preset on a GPU with the spatial scaler alone and on one with none, with ray tracing and without, left and
   opened again after the renderer's fallback: it reads its name, though two of them are the same look then, the line
   under it says what the GPU lacks and fits, a server's spelling of it is the player's again with
   "apply", and the restart is only for what changes */
TEST(gfxleave_a_preset_without_the_temporal_scaler)
{
	for (int n = 0; n < VIDGFX_COUNT * 4; n++)
	{
		const int p = n / 4, rt = n & 1, mask = (n & 2) ? VIDMFX_OFF : (VIDMFX_OFF | VIDMFX_SPATIAL);
		const qboolean enhanced = p != VIDGFX_PERFORMANCE && rt && !(n & 2);	/* below full size; else Stock */
		const char *text;

		gs_custom(0);
		gs_leave();
		Cvar_Set("r_rt_available", rt ? "1" : "0");
		Cvar_Set("r_metalfx_modes", va("%d", mask));
		gs_set(false, "r_md5", "1");	/* every preset's, as r_retexturing is */
		gs_restart();
		M_Menu_Video_f();
		gs_restarts = 0;
		gs_choose(p);
		text = s_gfx_list.generic.statusbar;
		T_CHECK(strstr(text, rt ? "no temporal scaler" : "no ray tracing") != NULL);
		T_CHECK(strlen(text) <= 40 && !strcmp(text + strlen(text) - strlen("; on leaving"), "; on leaving"));
		gs_leave();
		T_EQ_INT(gs_restarts, 0);	/* the effects are switches */
		T_EQ_STR(gs_saved("r_presentation"), "0");
		T_EQ_STR(gs_saved("r_rt_sun"), enhanced ? "1" : "0");
		T_EQ_STR(gs_saved("r_metalfx"), enhanced ? "1" : "0");
		T_EQ_INT(rm_fx_fallback(rm_fx_read(Cvar_VariableValue("r_metalfx")), mask), enhanced);
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, p);
		gs_set(true, "r_metalfx", enhanced ? "1.0" : "0.0");
		gs_item("apply", true);
		T_EQ_STR(gs_saved("r_metalfx"), enhanced ? "1" : "0");
	}
	Cvar_Set("r_rt_available", "1");
	Cvar_Set("r_metalfx_modes", "15");
	gs_custom_end();
}

/* TASK374: the size of the frame changes under a preset in force: it stays, with the look that was chosen, and says that
   it can be picked again; picked again it takes the look for the new size, and the player's own values stay kept */
TEST(gfxleave_a_preset_stays_when_the_size_changes)
{
	char kept[256];

	gs_custom(0);
	gs_choose(VIDGFX_BALANCED);
	T_EQ_STR(s_gfx_list.generic.statusbar, "60 fps; leaving restarts the renderer");
	gs_leave();
	gs_in_force(VIDGFX_BALANCED);
	Q_strlcpy(kept, strchr(Cvar_VariableString(VIDGFX_SAVED_CVAR), ' '), sizeof(kept));
	M_Menu_Video_f();
	T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 60 fps; GPU speed measured");
	gs_leave();

	viddef.width = GS_W / 2;	/* Enhanced at full size, for Performance too */
	viddef.height = GS_H / 2;
	gs_restarts = 0;
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
	T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 60 fps; Enter fits it again");
	T_CHECK(strlen(s_gfx_list.generic.statusbar) <= 40);
	gs_out(4);	/* "apply" is not a choice of the preset */
	gs_in_force(VIDGFX_BALANCED);
	T_EQ_INT(gs_restarts, 0);

	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	gs_choose(VIDGFX_BALANCED);
	T_EQ_STR(s_gfx_list.generic.statusbar, "60 fps, as Performance; on leaving");
	gs_leave();
	T_EQ_STR(gs_saved("r_presentation"), "0");
	T_EQ_STR(gs_saved("r_rt_sun"), "1");
	T_EQ_STR(gs_saved("r_metalfx"), "0");
	T_EQ_STR(gs_saved("r_metalfx_scale"), "1");
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), va("preset=1:effects:1%s", kept));
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
	T_EQ_STR(s_gfx_list.generic.statusbar, "60 fps, as Performance; speed measured");
	gs_custom_end();
}

/* the save of an older build, "preset=<number>" with no look: its preset is in force where the cvars hold the one for this
   size, its values come back, and the next preset keeps them */
TEST(gfxleave_reads_the_save_of_an_older_build)
{
	gs_custom(0);
	gs_leave();
	Cvar_Set(VIDGFX_SAVED_CVAR, "preset=1 r_presentation=0 r_metalfx=1 r_md5=0");
	gs_set(false, "r_presentation", "3");	/* Balanced as it was: Ray traced at 1/2 */
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
	gs_choose(VIDGFX_BALANCED);
	gs_leave();
	gs_in_force(VIDGFX_BALANCED);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "preset=1:effects:0.5 r_presentation=0 r_metalfx=1 r_md5=0"
		GS_SWITCHES);
	Cvar_Set(VIDGFX_SAVED_CVAR, "preset=1 r_presentation=0 r_metalfx=1 r_md5=0");
	T_EQ_INT(gs_now(), VIDGFX_BALANCED);
	gs_restore();
	T_EQ_STR(gs_saved("r_presentation"), "0");
	T_EQ_STR(gs_saved("r_metalfx"), "1");
	T_EQ_STR(gs_saved("r_md5"), "0");
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "");
	gs_custom_end();
}

/* the review of TASK193: a server's line about the GPU, a better or a worse one than runs here, while a choice waits on the
   page: the preset and the presentation are saved as for the GPU that is there */
TEST(gfxleave_a_server_does_not_say_what_the_gpu_has)
{
	static const struct { const char *cvar, *own, *text; qboolean traced; } rows[] = {
		{ "r_metalfx_modes", "15", "1", true }, { "r_metalfx_modes", "3", "15", false },
		{ "r_rt_available", "1", "0", true }, { "r_rt_available", "0", "1", false },
	};

	for (size_t n = 0; n < ARRLEN(rows) * 2; n++)
	{
		const char *cvar = rows[n / 2].cvar, *own = rows[n / 2].own;
		const char *line = va("set %s %s\n", cvar, rows[n / 2].text);
		char text[64];

		Q_strlcpy(text, line, sizeof(text));
		gs_custom(0);
		gs_leave();
		Cvar_Set("r_rt_available", "1");
		Cvar_Set("r_metalfx_modes", "15");
		Cvar_Set(cvar, own);
		gs_set(false, "r_presentation", "0");
		M_Menu_Video_f();
		if (n & 1)
		{
			gs_line(true, text);
			for (int step = 0; step < VIDPRES_COUNT; step++)
			{
				gs_step("ray tracing...", 1);
			}
		}
		else
		{
			gs_choose(VIDGFX_QUALITY);
			gs_line(true, text);
		}
		gs_pop();
		Cvar_Set(cvar, own);	/* the renderer draws */
		gs_frame();
		if (n & 1)
		{
			T_EQ_INT(!strcmp(gs_saved("r_presentation"), "3"), rows[n / 2].traced);
			continue;
		}
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *v = VidRules_GfxValue(GfxLookFor(VIDGFX_QUALITY), i, MetalModeMask(), 0);

			if (v)
			{
				T_EQ_STR(gs_saved(VidRules_GfxRow(i)->cvar), v);
			}
		}
		/* Quality is Enhanced: with the spatial scaler where there is no other, Stock without ray tracing */
		T_EQ_STR(gs_saved("r_presentation"), "0");
		T_EQ_STR(gs_saved("r_rt_sun"), strcmp(own, "0") ? "1" : "0");
		T_EQ_STR(gs_saved("r_metalfx"), !strcmp(own, "0") ? "0" : !strcmp(own, "3") ? "1" : "2");
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_QUALITY);
	}
	Cvar_Set("r_rt_available", "1");
	Cvar_Set("r_metalfx_modes", "15");
	gs_custom_end();
}

/* the review of TASK374: a server's line sets the size of the frame, each cvar that does, and restarts the renderer: the
   preset that the player picks there is the one for the size that is not known, also when the player has set the cvar
   again and the frame is still the server's; nothing asks to pick it again until the renderer runs at a size of theirs */
TEST(gfxleave_a_server_does_not_choose_the_size)
{
	static const char *const cvars[] = { "r_mode", "r_customwidth", "r_customheight", "vid_fullscreen",
		"vid_highdpiaware", "vid_displayindex", "vid_rate" };

	for (size_t n = 0; n < ARRLEN(cvars) * 2; n++)
	{
		const char *cvar = cvars[n / 2];
		char old[32];

		Q_strlcpy(old, Cvar_Get(cvar, "1", CVAR_ARCHIVE)->string, sizeof(old));
		gs_custom(0);
		gs_leave();
		gs_line(false, va("set %s 7\nset %s 2\n", cvar, cvar));
		gs_set(true, cvar, "0");
		viddef.width = 320;
		viddef.height = 240;
		gs_restart();
		if (n & 1)
		{
			gs_set(false, cvar, "2");
		}
		M_Menu_Video_f();
		gs_choose(VIDGFX_PERFORMANCE);
		gs_leave();
		gs_in_force(VIDGFX_PERFORMANCE);
		T_CHECK(strstr(Cvar_VariableString(VIDGFX_SAVED_CVAR), gs_word(VIDGFX_PERFORMANCE)) != NULL);
		T_CHECK(VidRules_GfxTime(VidRules_GfxFit(VIDGFX_PERFORMANCE, GS_SPEED, 1, 320, 240, 1, VIDMFX_ALL), GS_SPEED, GS_W, GS_H, 0) >
			1000.0 / 30);	/* what the server's size would have given */

		if (!(n & 1))	/* else the preset's restart was at the player's size */
		{
			M_Menu_Video_f();
			T_EQ_INT(s_gfx_list.curvalue, VIDGFX_PERFORMANCE);
			T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 120 fps; GPU speed measured");
			gs_choose(VIDGFX_QUALITY);
			gs_choose(VIDGFX_PERFORMANCE);
			T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 120 fps; GPU speed measured");
			gs_leave();

			gs_line(false, va("set %s 7\nset %s 1\n", cvar, cvar));
			gs_restart();
			M_Menu_Video_f();
			T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 120 fps; Enter fits it again");
			gs_leave();
		}
		gs_line(false, va("set %s %s\n", cvar, old));
		gs_restart();
	}
	gs_custom_end();
}

/* a preset picked at the player's own small window, then a server's line sets the size: nothing asks to pick again */
TEST(gfxleave_a_servers_size_asks_for_no_new_pick)
{
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	gs_custom(0);
	gs_leave();
	viddef.width = 320;
	viddef.height = 240;
	gs_restart();
	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	gs_leave();
	gs_line(false, "set r_mode 7\nset r_mode 2\n");
	gs_set(true, "r_mode", "0");
	gs_restart();
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_QUALITY);
	T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 30 fps; GPU speed measured");
	gs_leave();
	gs_line(false, "set r_mode 7\nset r_mode 4\n");
	gs_restart();
	gs_custom_end();
}

/* the same on a GPU whose looks for that size are all one: the preset in force is not called the same as another */
TEST(gfxleave_a_servers_size_names_no_twin)
{
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	gs_custom(0);
	gs_leave();
	Cvar_Set("r_gpu", "9 Apple M19");
	viddef.width = 1280;
	viddef.height = 720;
	gs_restart();
	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	gs_leave();
	gs_line(false, "set r_mode 7\nset r_mode 2\n");
	gs_set(true, "r_mode", "0");
	gs_restart();
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_QUALITY);
	T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 30 fps; GPU speed guessed");
	/* nor is another preset called the same as the one in force */
	gs_choose(VIDGFX_BALANCED);
	T_EQ_STR(s_gfx_list.generic.statusbar, "60 fps, as Performance; on leaving");
	gs_choose(VIDGFX_QUALITY);
	gs_leave();
	gs_line(false, "set r_mode 7\nset r_mode 4\n");
	Cvar_Set("r_gpu", GS_GPU);
	gs_restart();
	gs_custom_end();
}

/* a server's line that no restart followed: the frame is still the player's, and the preset is the one for it */
TEST(gfxleave_a_servers_write_alone_leaves_the_size)
{
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	gs_custom(0);
	gs_leave();
	viddef.width = GS_W / 2;
	viddef.height = GS_H / 2;
	gs_line(false, "set r_mode 7\nset r_mode 4\n");
	gs_restart();
	gs_set(true, "r_mode", "0");
	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	gs_leave();
	T_EQ_STR(gs_saved("r_presentation"), "3");	/* Stock or Enhanced on a large frame */
	gs_line(false, "set r_mode 7\nset r_mode 4\n");
	gs_restart();
	gs_custom_end();
}

/* a frame larger than the reference, with a server's mark on its size: no heavier a look than at the player's own */
TEST(gfxleave_a_servers_size_on_a_larger_display)
{
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	for (int server = 0; server < 2; server++)
	{
		gs_custom(0);
		gs_leave();
		viddef.width = 6016;
		viddef.height = 3384;
		gs_line(false, "set r_mode 7\nset r_mode 4\n");
		if (server)
		{
			gs_set(true, "r_mode", "0");
		}
		gs_restart();
		M_Menu_Video_f();
		gs_choose(VIDGFX_BALANCED);
		gs_leave();
		T_EQ_STR(gs_saved("r_presentation"), "0");
		gs_line(false, "set r_mode 7\nset r_mode 4\n");
		gs_restart();
		gs_custom_end();
	}
}

/* FIX534: the renderer's reading of the display: 1 has no extended range, below 0 is no reading */
static void
gs_headroom(const char *v)
{
	Cvar_Get("r_hdr_headroom", "-1", 0);
	Cvar_SetByRenderer("r_hdr_headroom", v);
}

/* the video page opened: the preset it reads, and left */
static int
gs_reads(void)
{
	int p;

	M_Menu_Video_f();
	p = s_gfx_list.curvalue;
	gs_leave();
	return p;
}

static void
gs_pick(int p)
{
	M_Menu_Video_f();
	gs_choose(p);
	gs_leave();
}

static const char *const gs_no_hdr[] = { "1", "0.5", "0", "-1", "nan", "inf" };

/* Quality alone turns HDR on, where the display has headroom for it, and each preset is then in force */
TEST(gfxhdr_quality_turns_it_on_where_the_display_can)
{
	static const char *const headrooms[] = { "1.01", "2", "16" };

	for (int n = 0; n < ARRLEN(headrooms) * VIDGFX_COUNT; n++)
	{
		const int p = n % VIDGFX_COUNT;

		gs_custom(0);
		gs_leave();
		gs_set(false, "r_hdr", "7");	/* another value first: the player's whoever had it */
		gs_set(false, "r_hdr", (p == VIDGFX_QUALITY) ? "0" : "1");
		gs_headroom(headrooms[n / VIDGFX_COUNT]);
		gs_pick(p);
		T_EQ_STR(gs_saved("r_hdr"), (p == VIDGFX_QUALITY) ? "1" : "0");
		T_EQ_INT(gs_reads(), p);
		/* the other value, by hand, is Custom */
		gs_set(false, "r_hdr", (p == VIDGFX_QUALITY) ? "0" : "1");
		T_EQ_INT(gs_reads(), VIDGFX_CUSTOM);
		gs_restore();
		T_EQ_STR(gs_saved("r_hdr"), (p == VIDGFX_QUALITY) ? "0" : "1");
	}
	gs_headroom("-1");
	gs_custom_end();
}

/* without headroom, or with no reading yet, Quality leaves it off; it stays Quality whatever the display turns into,
   and says when another pick would turn HDR on */
TEST(gfxhdr_quality_stays_when_the_display_changes)
{
	for (int n = 0; n < ARRLEN(gs_no_hdr); n++)
	{
		gs_custom(0);
		gs_leave();
		gs_set(false, "r_hdr", "1");
		gs_headroom(gs_no_hdr[n]);
		gs_pick(VIDGFX_QUALITY);
		T_EQ_STR(gs_saved("r_hdr"), "0");
		T_EQ_INT(gs_reads(), VIDGFX_QUALITY);

		/* the window moves to a display with it, or the reading comes */
		gs_headroom("4");
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_QUALITY);
		T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 30 fps; Enter fits it again");
		gs_leave();
		T_EQ_STR(gs_saved("r_hdr"), "0");
		gs_set(false, "r_hdr", "1");	/* on by hand is what Quality is there, */
		T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
		gs_set(false, "r_hdr", "0");	/* and off again is as it left it */
		T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
		M_Menu_Video_f();
		gs_choose(VIDGFX_BALANCED);
		gs_choose(VIDGFX_QUALITY);
		gs_leave();
		T_EQ_STR(gs_saved("r_hdr"), "1");
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_QUALITY);
		T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 30 fps; GPU speed measured");
		gs_leave();

		/* and back: what r_hdr holds shows nothing there, so it does not count */
		for (int k = 0; k < ARRLEN(gs_no_hdr); k++)
		{
			gs_headroom(gs_no_hdr[k]);
			T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
			T_EQ_STR(gs_saved("r_hdr"), "1");
			M_Menu_Video_f();
			T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 30 fps; GPU speed measured");
			gs_leave();
		}
	}
	gs_headroom("-1");
	gs_custom_end();
}

/* Balanced and Performance turn it off on every display, as before */
TEST(gfxhdr_the_other_presets_keep_it_off)
{
	for (int n = 0; n < ARRLEN(gs_no_hdr) * VIDGFX_QUALITY; n++)
	{
		const int p = n % VIDGFX_QUALITY;

		gs_custom(0);
		gs_leave();
		gs_set(false, "r_hdr", "1");
		gs_headroom(gs_no_hdr[n / VIDGFX_QUALITY]);
		gs_pick(p);
		T_EQ_STR(gs_saved("r_hdr"), "0");
		gs_headroom("4");
		T_EQ_INT(gs_reads(), p);
		gs_headroom(gs_no_hdr[n / VIDGFX_QUALITY]);
		gs_set(false, "r_hdr", "1");
		T_EQ_INT(gs_reads(), VIDGFX_CUSTOM);
	}
	gs_headroom("-1");
	gs_custom_end();
}

/* the configuration of a Quality from before, which had turned HDR off: Quality on every display, and nothing written */
TEST(gfxhdr_the_old_quality_is_quality)
{
	static const char *const saves[] = { "preset=2:1:0.75 r_hdr=0", "preset=2:1:0.75", "preset=2 r_hdr=1", "" };

	for (int n = 0; n < ARRLEN(saves) * (ARRLEN(gs_no_hdr) + 1); n++)
	{
		const int k = n / ARRLEN(saves);

		gs_custom(0);
		gs_leave();
		gs_headroom("1");
		gs_pick(VIDGFX_QUALITY);
		gs_set(false, "r_hdr", "0");
		Cvar_Set(VIDGFX_SAVED_CVAR, saves[n % ARRLEN(saves)]);
		gs_headroom((k < ARRLEN(gs_no_hdr)) ? gs_no_hdr[k] : "4");
		T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
		M_Menu_Video_f();
		gs_out(4);	/* "apply" */
		T_EQ_STR(gs_saved("r_hdr"), "0");
		T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), saves[n % ARRLEN(saves)]);
		T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
	}
	gs_headroom("-1");
	gs_custom_end();
}

/* a server's line chooses nothing here: not what the display is, and no r_hdr of its own becomes the player's */
TEST(gfxhdr_a_server_gains_nothing)
{
	for (int on = 0; on < 2; on++)
	{
		gs_custom(0);
		gs_leave();
		gs_headroom(on ? "4" : "1");
		M_Menu_Video_f();
		gs_choose(VIDGFX_QUALITY);
		gs_line(true, on ? "set r_hdr_headroom 1\n" : "set r_hdr_headroom 4\n");
		gs_leave();
		T_EQ_STR(gs_saved("r_hdr"), on ? "1" : "0");
		T_EQ_STR(Cvar_VariableString("r_hdr_headroom"), on ? "4" : "1");

		gs_set(true, "r_hdr", on ? "0" : "1");
		T_EQ_INT(gs_reads(), on ? VIDGFX_CUSTOM : VIDGFX_QUALITY);
		M_Menu_Video_f();
		gs_out(4);
		T_EQ_STR(gs_saved("r_hdr"), GS_UNSAVED);
		gs_headroom("4");
		M_Menu_Video_f();
		gs_out(4);
		T_EQ_STR(gs_saved("r_hdr"), GS_UNSAVED);
	}
	gs_headroom("-1");
	gs_custom_end();
}

/* where Quality and Balanced are one look, HDR is what sets them apart, and the lines say so */
TEST(gfxhdr_the_lines_name_it)
{
	gs_custom(0);
	gs_leave();
	Cvar_Set("r_gpu", "9 Apple M19");
	gs_headroom("4");
	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	T_EQ_STR(s_gfx_list.generic.statusbar, "30 fps Balanced+HDR; leaving restarts");
	gs_choose(VIDGFX_BALANCED);
	T_EQ_STR(s_gfx_list.generic.statusbar, "60 fps, as Performance; leaving restarts");
	gs_choose(VIDGFX_QUALITY);
	gs_leave();
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_QUALITY);
	T_EQ_STR(s_gfx_list.generic.statusbar, "30 fps, Balanced+HDR; speed guessed");
	gs_leave();
	/* off by hand, every value is Balanced's, which the player did not choose */
	gs_set(false, "r_hdr", "0");
	T_EQ_INT(gs_reads(), VIDGFX_CUSTOM);
	M_Menu_Video_f();
	T_EQ_STR(s_gfx_list.generic.statusbar, "Quality but for: HDR");
	gs_leave();
	gs_headroom("1");
	gs_pick(VIDGFX_PERFORMANCE);
	M_Menu_Video_f();
	gs_choose(VIDGFX_QUALITY);
	T_EQ_STR(s_gfx_list.generic.statusbar, "30 fps, as Balanced; on leaving");
	gs_leave();
	Cvar_Set("r_gpu", GS_GPU);
	gs_headroom("-1");
	gs_custom_end();
}

/* where presets share a look, Balanced and Performance with HDR on by hand are no Quality, on any display; nor is it
   where the looks differ. Only the preset applied last, or one with no word in the save, goes by Quality's rule */
TEST(gfxhdr_a_twin_with_hdr_by_hand_is_custom)
{
	static const char *const gpus[] = { "9 Apple M19", "0 Nobody's", GS_GPU };
	static const char *const headrooms[] = { "4", "1", "-1" };

	for (int n = 0; n < ARRLEN(gpus) * ARRLEN(headrooms) * VIDGFX_QUALITY; n++)
	{
		const int p = n % VIDGFX_QUALITY, k = n / VIDGFX_QUALITY;
		const qboolean twins = k / ARRLEN(headrooms) < 2;

		gs_custom(0);
		gs_leave();
		Cvar_Set("r_gpu", gpus[k / ARRLEN(headrooms)]);
		gs_headroom(headrooms[k % ARRLEN(headrooms)]);
		T_EQ_INT(GfxLookFor(VIDGFX_QUALITY) == GfxLookFor(VIDGFX_BALANCED), twins);
		gs_pick(p);
		T_EQ_INT(gs_reads(), p);
		gs_set(false, "r_hdr", "1");
		T_EQ_INT(gs_reads(), VIDGFX_CUSTOM);
		/* the word of an older build */
		Cvar_Set(VIDGFX_SAVED_CVAR, va("preset=%d", p));
		T_EQ_INT(gs_reads(), VIDGFX_CUSTOM);
		gs_set(false, "r_hdr", "0");
		T_EQ_INT(gs_reads(), p);
		/* no word, so no preset applied last: the values are Quality's where it has that look */
		Cvar_Set(VIDGFX_SAVED_CVAR, "");
		gs_set(false, "r_hdr", "1");
		T_EQ_INT(gs_reads(), twins ? VIDGFX_QUALITY : VIDGFX_CUSTOM);

		/* Quality applied last, HDR off by hand: Custom where HDR counts, also where another preset has its look */
		gs_pick(VIDGFX_BALANCED);
		gs_pick(VIDGFX_QUALITY);
		T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
		gs_set(false, "r_hdr", "7");
		gs_set(false, "r_hdr", "0");
		if (k % ARRLEN(headrooms))
		{
			T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
		}
		else
		{
			T_EQ_INT(gs_reads(), VIDGFX_CUSTOM);
		}
	}
	Cvar_Set("r_gpu", GS_GPU);
	gs_headroom("-1");
	gs_custom_end();
}

/* a server wrote the number that Quality had set: "apply" makes it the player's again, and it is saved (FIX444) */
TEST(gfxhdr_apply_takes_a_servers_rewrite_back)
{
	gs_custom(0);
	gs_leave();
	gs_headroom("4");
	gs_pick(VIDGFX_QUALITY);
	gs_set(true, "r_hdr", "1.0");
	T_EQ_STR(gs_saved("r_hdr"), GS_UNSAVED);
	M_Menu_Video_f();
	gs_out(4);
	T_EQ_STR(gs_saved("r_hdr"), "1");
	gs_headroom("-1");
	gs_custom_end();
}

/* a size that a server set hides no wait for HDR, which goes by the display alone; the second pick turns HDR on and
   keeps the look, which there is no size to fit to */
TEST(gfxhdr_a_servers_size_does_not_hide_the_wait)
{
	static const struct { int w, h; const char *gpu, *line, *chosen; } at[] = {
		{ 320, 240, GS_GPU, "aims at 30 fps; GPU speed measured", "aims at 30 frames a second; on leaving" },
		{ GS_W, GS_H, GS_GPU, "aims at 30 fps; GPU speed measured", "aims at 30 frames a second; on leaving" },
		{ GS_W, GS_H, "9 Apple M19", "30 fps, as Balanced; speed guessed", "30 fps, Balanced+HDR; on leaving" } };

	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	for (int n = 0; n < ARRLEN(at); n++)
	{
		char look[2][16];

		gs_custom(0);
		gs_leave();
		Cvar_Set("r_gpu", at[n].gpu);
		viddef.width = at[n].w;
		viddef.height = at[n].h;
		gs_line(false, "set r_mode 7\nset r_mode 2\n");
		gs_restart();
		gs_headroom("1");
		gs_pick(VIDGFX_QUALITY);
		T_EQ_STR(gs_saved("r_hdr"), "0");
		Q_strlcpy(look[0], gs_saved("r_presentation"), sizeof(look[0]));
		Q_strlcpy(look[1], gs_saved("r_metalfx_scale"), sizeof(look[1]));
		gs_set(true, "r_mode", "0");
		gs_restart();
		T_CHECK(!GfxSizeKnown());

		/* no HDR to wait for: the size asks for no new pick */
		M_Menu_Video_f();
		T_EQ_STR(s_gfx_list.generic.statusbar, at[n].line);
		gs_leave();
		gs_headroom("4");
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_QUALITY);
		T_EQ_STR(s_gfx_list.generic.statusbar, "aims at 30 fps; Enter fits it again");
		gs_choose(VIDGFX_BALANCED);
		gs_choose(VIDGFX_QUALITY);
		T_EQ_STR(s_gfx_list.generic.statusbar, at[n].chosen);
		gs_leave();
		T_EQ_STR(gs_saved("r_hdr"), "1");
		T_EQ_STR(gs_saved("r_presentation"), look[0]);
		T_EQ_STR(gs_saved("r_metalfx_scale"), look[1]);
		T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
		M_Menu_Video_f();
		T_CHECK(!strstr(s_gfx_list.generic.statusbar, "again"));
		gs_leave();
		gs_line(false, "set r_mode 7\nset r_mode 4\n");
		gs_restart();
	}
	Cvar_Set("r_gpu", GS_GPU);
	gs_headroom("-1");
	gs_custom_end();
}

/*
 * TASK385, slice 4 (docs/menus/STRUCTURE.md, "Presets, and what
 * wins"): the five ray tracing switches are the preset's, the traced
 * effects are written as switches, and "go back to" is the preset that was
 * changed by hand, else the player's own settings.
 */
static const char *const gs_switches[] = { "r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_gunshadow" };

/* the video page opened, if it is not on top: the row "go back to", with what it says as it is drawn */
static menucommon_s *
gs_back(void)
{
	if (gs_menu != &s_video_menu)
	{
		M_Menu_Video_f();
	}
	gs_menu->draw(gs_menu);
	return gs_item("go back to", false);
}

/* switch k on the ray tracing page, one step, and back on the video page */
static void
gs_switch(int k, int dir)
{
	static const char *const names[] = { "shadows", "sun", "ambient occlusion", "water reflections", "gun shadow" };

	if (gs_menu != &s_video_menu)
	{
		M_Menu_Video_f();
	}
	gs_item("ray tracing...", true);
	T_CHECK(gs_step(names[k], dir));
	gs_pop();
	T_CHECK(gs_menu == &s_video_menu);
}

/* switch k of the player's own on its page, and back; the video page is drawn as each frame does */
static void
gs_by_hand(int k, int dir)
{
	gs_switch(k, dir);
	gs_menu->draw(gs_menu);
}

/* "some effects" is a step of the row, and brings back the switches of bits */
static void
gs_mix_is_there(int bits)
{
	gs_menu->draw(gs_menu);
	gs_light(VIDLIGHT_SOME);
	T_EQ_INT(gs_switch_bits(), bits);
	T_EQ_STR(gs_saved("r_presentation"), "0");
}

/* TASK388: "some effects" that the row has said stays in its list, though the player never stepped the row: the switches
   go by a preset, by "go back to" (the preset, then the values of before it), after a preset that was picked and left again, and by
   the console, and the page is opened anew, before or after a restart */
TEST(vidapply_a_mix_that_the_row_said_stays)
{
	const int mix = (1 << 2) | (1 << 3);	/* "effects" without shadows and sun */

	for (int way = 0; way < 6; way++)
	{
		const int fails = t_failures();

		gs_custom(0);
		gs_leave();
		M_Menu_Video_f();
		gs_choose(VIDGFX_BALANCED);
		gs_leave();
		M_Menu_Video_f();
		gs_menu->draw(gs_menu);
		T_EQ_INT(s_light, VIDLIGHT_EFFECTS);
		gs_by_hand(1, -1);
		gs_by_hand(0, -1);
		T_EQ_INT(s_light, VIDLIGHT_SOME);
		T_EQ_INT(gs_switch_bits(), mix);

		if (way < 2)
		{
			gs_choose(way ? VIDGFX_QUALITY : VIDGFX_PERFORMANCE);
			gs_leave();
			T_EQ_INT(gs_switch_bits(), way ? 0xf : 0);
		}
		else if (way < 4)
		{
			gs_back();
			gs_item("go back to", true);
			T_EQ_INT(gs_switch_bits(), 0xf);
			if (way == 3)
			{
				gs_item("go back to", true);
				T_EQ_INT(gs_switch_bits(), 1);
			}
			gs_force_off();
		}
		else if (way == 4)
		{
			gs_choose(VIDGFX_PERFORMANCE);
			gs_menu->draw(gs_menu);
			T_EQ_INT(s_light, VIDLIGHT_OFF);
			gs_choose(s_gfx_opened);
			gs_leave();
			gs_line(false, "set r_rt_ao 0\nset r_rt_water 0\n");
		}
		else
		{
			gs_line(false, "set r_rt_ao 0\nset r_rt_water 0\n");
			gs_menu->draw(gs_menu);
			T_EQ_INT(s_light, VIDLIGHT_OFF);
			gs_leave();
			gs_restart();
		}
		M_Menu_Video_f();
		gs_mix_is_there((way == 3) ? 1 : mix);
		gs_leave();
		if (t_failures() != fails)
		{
			printf("  way %d\n", way);
		}
	}
	gs_custom_end();
}

/* and "reset ray tracing" forgets it wherever the row stands, and whether the player or nobody stepped the row: neither the
   list nor "all light" brings back a switch */
TEST(vidapply_the_reset_forgets_the_mix_in_every_state)
{
	static const int at[] = { VIDLIGHT_SOME, VIDLIGHT_OFF, VIDLIGHT_EFFECTS, VIDLIGHT_SOME, VIDLIGHT_ALL };

	for (int n = 0; n < (int)ARRLEN(at); n++)
	{
		const int fails = t_failures();

		gs_with_switches(1 << 1);
		if (n)
		{
			gs_light(VIDLIGHT_EFFECTS);
			gs_light(at[n]);
		}
		gs_item(GS_RT, true);
		gs_item("reset ray tracing", true);
		gs_item("yes, reset it", true);
		T_EQ_INT(gs_switch_bits(), 0);
		gs_pop();
		gs_menu->draw(gs_menu);
		T_CHECK(!s_light_mix);
		gs_light(VIDLIGHT_ALL);
		T_EQ_INT(gs_switch_bits(), 0);
		gs_leave();
		M_Menu_Video_f();
		gs_menu->draw(gs_menu);
		gs_light(VIDLIGHT_EFFECTS);
		T_EQ_STR(s_rt_list.itemnames[0], "off");
		T_EQ_STR(s_rt_list.itemnames[1], "effects");
		gs_leave();
		if (t_failures() != fails)
		{
			printf("  state %d\n", n);
		}
	}
	gs_teardown();
}

/* switches that the player or a preset set to where the row had left them are no more the row's: "all light" keeps those, not
   the ones of before the row */
TEST(vidapply_switches_set_to_where_the_row_left_them)
{
	for (int way = 0; way < 3; way++)
	{
		gs_with_switches(1 << 1);
		gs_light(VIDLIGHT_OFF);
		if (!way)
		{
			gs_by_hand(0, 1);
			gs_by_hand(0, -1);
		}
		else if (way == 1)
		{
			gs_line(false, "set r_rt_shadows 1\n");
			gs_menu->draw(gs_menu);
			gs_line(false, "set r_rt_shadows 0\n");
			gs_menu->draw(gs_menu);
		}
		else
		{
			gs_choose(VIDGFX_PERFORMANCE);
			gs_item(GS_RT, true);
			gs_frame();
			gs_pop();
			gs_menu->draw(gs_menu);
		}
		T_EQ_INT(gs_switch_bits(), 0);
		gs_light(VIDLIGHT_ALL);
		T_EQ_INT(gs_switch_bits(), 0);
		gs_leave();
	}
	gs_custom_end();
}

/* an older build's r_presentation 1 with the gun shadow: what the row said is the four effects and that one */
TEST(vidapply_the_mix_of_an_older_build_is_what_the_row_said)
{
	gs_with_switches(1 << 4);
	gs_leave();
	gs_set(false, "r_presentation", "1");
	gs_restart();
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
	T_EQ_INT(s_light, VIDLIGHT_SOME);
	gs_light(VIDLIGHT_OFF);
	gs_mix_is_there(0x1f);
	gs_leave();
	gs_teardown();
}

/* TASK388 with TASK389: a mix of the player's and a preset that waits, each mix with each preset, the row stepped before the
   preset is picked, after it, or not at all: "some effects" is the player's mix, and "all light" keeps it */
TEST(vidapply_a_kept_mix_and_a_preset_that_waits)
{
	int mixes = 0;

	for (int mix = 0; mix < (1 << VIDRT_SWITCHES); mix++)
	{
		for (int n = 0; n < 6 * VIDGFX_COUNT; n++)
		{
			const int fails = t_failures(), order = n / VIDGFX_COUNT, preset = n % VIDGFX_COUNT;
			int opened;

			Cvar_Set(VIDGFX_SAVED_CVAR, "");
			gs_with_switches(mix);
			if (s_light != VIDLIGHT_SOME)
			{
				gs_leave();
				break;
			}
			mixes += !n;
			opened = s_gfx_opened;
			if (order == 0)
			{
				gs_light(VIDLIGHT_OFF);	/* the row first, and the preset over it */
			}
			gs_choose(preset);
			gs_menu->draw(gs_menu);
			T_EQ_INT(s_light, (preset == VIDGFX_PERFORMANCE) ? VIDLIGHT_OFF : s_light);
			if (order == 1)
			{
				gs_light(VIDLIGHT_SOME);
				gs_leave();
				T_EQ_INT(gs_switch_bits(), mix);
				M_Menu_Video_f();
				gs_menu->draw(gs_menu);
				T_EQ_INT(s_light, VIDLIGHT_SOME);
			}
			else if (order == 2)
			{
				gs_light(VIDLIGHT_ALL);
				gs_leave();
				T_EQ_INT(gs_switch_bits(), mix);
				T_EQ_STR(gs_saved("r_presentation"), "3");
				M_Menu_Video_f();
			}
			else if (order == 3)
			{
				gs_light((s_light == VIDLIGHT_OFF) ? VIDLIGHT_EFFECTS : VIDLIGHT_OFF);
				gs_leave();
				M_Menu_Video_f();
			}
			else if (order == 4)
			{
				gs_choose(opened);
				gs_menu->draw(gs_menu);
				T_EQ_INT(s_light, VIDLIGHT_SOME);
				gs_leave();
				T_EQ_INT(gs_switch_bits(), mix);
				M_Menu_Video_f();
			}
			else
			{
				gs_leave();	/* the preset alone; after the row, for order 0 */
				M_Menu_Video_f();
			}
			gs_mix_is_there(mix);
			gs_leave();
			if (t_failures() != fails)
			{
				printf("  mix %d, order %d, preset %d\n", mix, order, preset);
			}
		}
	}
	T_EQ_INT(mixes, (1 << VIDRT_SWITCHES) - 2);	/* all but "off" and "effects" */
	gs_custom_end();
}

/* "go back to" keeps the page open: the switches that it brings back are the player's, also where the row had written the
   same ones, and "all light" keeps them, not those of the preset before the row */
TEST(vidapply_switches_brought_back_are_not_the_rows)
{
	const int mix = 1 << 1;

	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_with_switches(mix);
	gs_choose(VIDGFX_BALANCED);
	gs_leave();
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
	T_EQ_INT(gs_switch_bits(), 0xf);
	gs_light(VIDLIGHT_SOME);
	T_EQ_INT(gs_switch_bits(), mix);
	gs_choose(VIDGFX_PERFORMANCE);
	gs_menu->draw(gs_menu);
	gs_item("go back to", true);
	gs_menu->draw(gs_menu);
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "");
	T_EQ_INT(gs_switch_bits(), mix);
	gs_light(VIDLIGHT_ALL);
	T_EQ_INT(gs_switch_bits(), mix);
	gs_leave();
	gs_custom_end();
}

/* a server's line that makes the list longer under the cursor: the row still names what is in force */
TEST(vidapply_the_row_names_what_is_in_force_as_its_list_grows)
{
	gs_with_switches(0);
	s_light_mix = 0;
	gs_light(VIDLIGHT_ALL);
	gs_leave();
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
	gs_item("ray tracing...", false);
	gs_line(false, "set r_rt_sun 1\n");
	gs_set(true, "r_rt_ao", "1");
	gs_menu->draw(gs_menu);
	T_EQ_INT(s_light, VIDLIGHT_ALL);
	T_EQ_INT(s_light_ids[s_rt_list.curvalue], VIDLIGHT_ALL);
	T_EQ_STR(s_rt_list.itemnames[s_rt_list.curvalue], "all light");
	gs_leave();
	gs_teardown();
}

/* the hole: Performance left a shadow that was on. Each preset, with every switch of the player's on or off: the switches
   are its own, one changed by hand is Custom, "go back to" is that preset, and then the player's values */
TEST(gfxback_the_switches_are_the_presets)
{
	for (int n = 0; n < VIDGFX_COUNT * 2 * ARRLEN(gs_switches); n++)
	{
		const int p = n % VIDGFX_COUNT, on = n / VIDGFX_COUNT % 2, k = n / VIDGFX_COUNT / 2;
		const char *cv = gs_switches[k], *mine = on ? "1" : "0";
		const char *want = (p == VIDGFX_PERFORMANCE || k == 4) ? "0" : "1";
		const int fails = t_failures();

		gs_custom(0);
		gs_set(false, cv, mine);
		gs_choose(p);
		gs_leave();
		T_EQ_STR(gs_saved("r_presentation"), "0");
		T_EQ_STR(gs_saved(cv), want);
		gs_in_force(p);
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, p);
		T_EQ_INT((gs_back(), s_gfx_back), VIDGFX_CUSTOM);
		gs_pop();

		/* by hand, on its page: the list says so as that page closes */
		gs_switch(k, (want[0] == '1') ? -1 : 1);
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
		T_EQ_STR(s_gfx_list.generic.statusbar, va("%s but for: ray tracing", VidRules_GfxName(p)));
		T_EQ_STR(gs_back()->statusbar, "chosen again, with all its settings");
		T_EQ_INT(s_gfx_back, p);
		gs_restarts = 0;
		gs_item("go back to", true);
		gs_frame();
		T_EQ_INT(gs_restarts, 0);
		gs_in_force(p);
		T_EQ_INT(s_gfx_list.curvalue, p);

		/* the page is there still, and the row is the player's own settings now */
		T_CHECK(gs_menu == &s_video_menu);
		T_EQ_STR(gs_back()->statusbar, "your values from before the preset");
		T_EQ_INT(s_gfx_back, VIDGFX_CUSTOM);
		gs_item("go back to", true);
		gs_frame();
		T_CHECK(gs_menu == &s_video_menu);
		T_EQ_STR(gs_saved(cv), mine);
		T_EQ_STR(gs_saved("r_md5"), "0");
		T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "");
		if (t_failures() != fails)
		{
			printf("  preset %d, %s %s\n", p, cv, mine);
		}
	}
	gs_custom_end();
}

/* the effects are read in the next frame: only what a restart loads, or a step to or from Ray traced, restarts */
TEST(gfxback_the_effects_need_no_restart)
{
	static const int picks[] = { VIDGFX_BALANCED, VIDGFX_PERFORMANCE, VIDGFX_QUALITY, VIDGFX_BALANCED, VIDGFX_QUALITY,
		VIDGFX_PERFORMANCE };

	for (int traced = 0; traced < 2; traced++)
	{
		int want = 1;	/* the models, once */

		gs_custom(0);
		viddef.width = traced ? GS_W / 2 : GS_W;	/* there Quality is Ray traced */
		viddef.height = traced ? GS_H / 2 : GS_H;
		gs_leave();
		for (int i = 0; i < (int)ARRLEN(picks); i++)
		{
			const int was = Cvar_VariableValue("r_presentation") == 3;

			gs_pick(picks[i]);
			want += i && was != (traced && picks[i] == VIDGFX_QUALITY);
			T_EQ_INT(gs_restarts, want);
			T_EQ_STR(Cvar_VariableString("r_presentation"), (traced && picks[i] == VIDGFX_QUALITY) ? "3" : "0");
			T_EQ_INT(gs_reads(), picks[i]);
		}
		T_EQ_INT(want, traced ? 5 : 1);
	}

	/* Ray traced decides four of the switches itself: they stay as they were, and one of them is no change by hand; the
	   gun shadow is */
	gs_pick(VIDGFX_QUALITY);
	T_EQ_STR(Cvar_VariableString("r_presentation"), "3");
	gs_set(false, "r_rt_sun", "0.5");
	T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
	gs_set(false, "r_rt_gunshadow", "1");
	T_EQ_INT(gs_reads(), VIDGFX_CUSTOM);
	viddef.width = GS_W;
	viddef.height = GS_H;
	gs_custom_end();
}

/* what the cvars hold after an older build chose preset p, with r_presentation's number, and its save; the switches are
   the player's: the shadows are on */
static void
gs_older(int p, const char *kept)
{
	const vidgfx_look_t *l;

	gs_custom(0);
	gs_leave();
	l = VidRules_GfxLook(GfxLookFor(p));
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *v = VidRules_GfxRow(i)->effect ? NULL : VidRules_GfxValue(GfxLookFor(p), i, MetalModeMask(), 0);

		if (v)
		{
			gs_line(false, va("set %s 9\n", VidRules_GfxRow(i)->cvar));	/* a server had written one of them */
			gs_set(false, VidRules_GfxRow(i)->cvar, v);
		}
	}
	gs_set(false, "r_presentation", l->presentation);
	Cvar_Set(VIDGFX_SAVED_CVAR, va("preset=%d:%s:%s%s", p, l->presentation, l->scale, kept));
	gs_restart();
	gs_restarts = 0;
}

/* a configuration of an older build: its preset is in force with r_presentation 1 too, nothing is written until the
   player chooses, and the first choice keeps the switches, which that build's presets left alone, with the rest */
TEST(gfxback_reads_what_an_older_build_saved)
{
	static const char kept[] = " r_presentation=1 r_metalfx=0 r_metalfx_scale=0.9 r_rt_denoiser=2 r_anisotropic=4 r_md5=0 "
		"r_retexturing=0 r_hdr=0";

	for (int p = VIDGFX_BALANCED; p < VIDGFX_COUNT; p++)
	{
		const char *before;
		int marks[VIDGFX_ROWS];

		gs_older(p, kept);
		T_EQ_STR(Cvar_VariableString("r_presentation"), "1");
		before = gs_table();
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, p);
		T_CHECK(strstr(s_gfx_list.generic.statusbar, "aims at") && !strstr(s_gfx_list.generic.statusbar, "again"));
		T_EQ_INT(GfxMarks(marks), p);
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			/* the effects too, that are drawn whatever the switches have; that Quality did not turn HDR on */
			T_EQ_INT(marks[i], p != VIDGFX_QUALITY || i != gs_row("r_hdr"));
		}

		/* "apply" takes back the number that ran, which a server wrote again */
		gs_set(true, "r_presentation", "1.0");
		gs_out(4);
		T_EQ_STR(gs_saved("r_presentation"), "1");
		gs_set(false, "r_presentation", "1");
		T_EQ_STR(gs_table(), before);

		/* another preset */
		gs_force_off();
		gs_restart();
		gs_restarts = 0;
		gs_pick(VIDGFX_PERFORMANCE);
		T_EQ_INT(gs_restarts, 1);	/* the running renderer has the effects on by itself */
		gs_in_force(VIDGFX_PERFORMANCE);
		T_EQ_STR(gs_saved("r_rt_shadows"), "0");
		T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), va("preset=0:off:1%s" GS_SWITCHES, kept));
		gs_pick(p);
		T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), va("%s%s" GS_SWITCHES, gs_word(p), kept));

		/* and the player's own values, whose r_presentation 1 is the effects still */
		gs_restore();
		T_EQ_STR(gs_table(), "1 0 0.9 2 4 0 0 0 1 0 0 0 0 ");
	}

	/* its Performance with a shadow on was Performance, and drew the shadow */
	gs_older(VIDGFX_PERFORMANCE, kept);
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
	T_EQ_STR(s_gfx_list.generic.statusbar, "Performance but for: ray tracing");
	gs_back();
	T_EQ_INT(s_gfx_back, VIDGFX_PERFORMANCE);
	gs_item("go back to", true);
	T_EQ_STR(gs_saved("r_rt_shadows"), "0");
	T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), va("preset=0:off:1%s" GS_SWITCHES, kept));
	gs_force_off();

	/* a switch that a server wrote is not kept, then or later: the player's own is, that it took the place of */
	gs_older(VIDGFX_BALANCED, kept);
	gs_set(true, "r_rt_shadows", "0");
	gs_pick(VIDGFX_PERFORMANCE);
	gs_pick(VIDGFX_QUALITY);
	T_CHECK(strstr(Cvar_VariableString(VIDGFX_SAVED_CVAR), "r_rt_sun=0") != NULL);
	T_CHECK(strstr(Cvar_VariableString(VIDGFX_SAVED_CVAR), "r_rt_shadows=1") != NULL);

	/* a save that is full already keeps what it has, whole */
	gs_older(VIDGFX_BALANCED, "");
	{
		char full[GFX_SAVELEN];

		snprintf(full, sizeof(full), "preset=1:1:0.5 r_md5=0 %0*d", 490, 0);
		Cvar_Set(VIDGFX_SAVED_CVAR, full);
		gs_pick(VIDGFX_PERFORMANCE);
		T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), va("preset=0:off:1%s", full + strlen("preset=1:1:0.5")));
	}
	gs_custom_end();
}

/* TASK385, TASK388: under each preset "ray tracing..." says what is on; a step of it to the other light makes the preset
   Custom, "go back to" brings the preset back, and once more the player's own shadow of before it. What the row is moved to
   after a preset that still waits is in force once the page is left */
TEST(gfxback_ray_tracing_says_what_is_on)
{
	char before[1024];	/* gs_table has two texts */

	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		const int light = (p == VIDGFX_PERFORMANCE) ? VIDLIGHT_OFF : VIDLIGHT_EFFECTS;

		gs_custom(0);
		gs_leave();
		gs_pick(p);
		gs_restart();
		Q_strlcpy(before, gs_table(), sizeof(before));
		T_CHECK(strstr(before, " r_rt_shadows=1 r_rt_sun=0 r_rt_ao=0 r_rt_water=0") != NULL);
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, p);
		T_EQ_INT(s_light, light);

		gs_light((light == VIDLIGHT_OFF) ? VIDLIGHT_EFFECTS : VIDLIGHT_OFF);
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
		T_EQ_STR(s_gfx_list.generic.statusbar, va("%s but for: ray tracing", VidRules_GfxName(p)));
		gs_leave();
		T_CHECK(strstr(gs_table(), " r_rt_shadows=1 r_rt_sun=0 r_rt_ao=0 r_rt_water=0") != NULL);

		gs_back();
		T_EQ_INT(s_gfx_back, p);
		gs_item("go back to", true);
		T_EQ_STR(gs_table(), before);
		gs_item("go back to", true);
		T_EQ_STR(gs_saved("r_rt_shadows"), "1");
		T_EQ_STR(gs_saved("r_rt_sun"), "0");
		gs_force_off();
	}

	for (int off = 0; off < 2; off++)
	{
		gs_custom_effects(0);
		gs_choose(off ? VIDGFX_BALANCED : VIDGFX_PERFORMANCE);
		gs_light(off ? VIDLIGHT_OFF : VIDLIGHT_ALL);
		if (!off)
		{
			gs_light(VIDLIGHT_EFFECTS);
		}
		gs_leave();
		gs_restart();
		M_Menu_Video_f();
		T_EQ_INT(s_light, off ? VIDLIGHT_OFF : VIDLIGHT_EFFECTS);
		T_EQ_STR(s_gfx_list.generic.statusbar, va("%s but for: ray tracing", off ? "Balanced" : "Performance"));
		gs_leave();
	}
	gs_custom_end();
}

/* the three states: the line under the list, and what is the preset's (GfxMarks), by the values as they are */
TEST(gfxback_the_three_states)
{
	static const struct { const char *cvar, *value, *line; } changes[] = {
		{ "r_presentation", "3", "Balanced but for: ray tracing" }, { "r_rt_sun", "0", "Balanced but for: ray tracing" },
		{ "r_rt_gunshadow", "1", "Balanced but for: ray tracing" }, { "r_metalfx", "1", "Balanced but for: MetalFX" },
		{ "r_metalfx_scale", "0.6", "Balanced but for: MetalFX" }, { "r_rt_denoiser", "0", "Balanced but for: denoiser" },
		{ "r_anisotropic", "4", "Balanced but for: anisotropy" }, { "r_md5", "0", "Balanced but for: fine models" },
		{ "r_retexturing", "0", "Balanced but for: fine textures" }, { "r_hdr", "1", "Balanced but for: HDR" },
	};
	int marks[VIDGFX_ROWS];

	/* none was chosen */
	gs_custom(0);
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
	T_EQ_STR(s_gfx_list.generic.statusbar, "your own settings; no preset chosen");
	T_EQ_INT(GfxMarks(marks), -1);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		T_EQ_INT(marks[i], 0);
	}
	T_CHECK(gs_back()->flags & QMF_GRAYED);
	T_EQ_STR(s_gfx_restore.generic.statusbar, "no preset was chosen yet");
	gs_item("go back to", true);
	T_CHECK(gs_menu == &s_video_menu);
	gs_force_off();

	for (int k = 0; k < ARRLEN(changes); k++)
	{
		const int row = gs_row(changes[k].cvar);

		gs_custom(0);
		gs_leave();
		gs_pick(VIDGFX_BALANCED);
		T_EQ_INT(GfxMarks(marks), VIDGFX_BALANCED);
		T_EQ_INT(marks[row], 1);
		gs_set(false, changes[k].cvar, changes[k].value);
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
		T_EQ_STR(s_gfx_list.generic.statusbar, changes[k].line);
		T_EQ_INT(GfxMarks(marks), VIDGFX_BALANCED);
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			/* with Ray traced by hand the four switches are as the preset wrote them, though it is drawn without them */
			T_EQ_INT(marks[i], (i == row) ? -1 : 1);
		}
		gs_leave();
		gs_set(false, "r_anisotropic", "2");
		gs_set(false, "r_hdr", "1");
		M_Menu_Video_f();
		T_EQ_STR(s_gfx_list.generic.statusbar, va("Balanced but for %d settings",
			2 + (row != gs_row("r_anisotropic") && row != gs_row("r_hdr"))));
		gs_leave();
	}

	/* an item of a page behind it: at once, and back */
	gs_pick(VIDGFX_BALANCED);
	M_Menu_Video_f();
	gs_aniso_step(-1);
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
	T_EQ_STR(s_gfx_list.generic.statusbar, "Balanced but for: anisotropy");
	gs_aniso_step(1);
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
	gs_leave();

	/* a value that a server wrote while the page of the row is open: the row says what it does */
	T_EQ_INT((gs_back(), s_gfx_back), VIDGFX_CUSTOM);
	gs_line(true, "set r_rt_water 0\n");
	T_EQ_INT((gs_back(), s_gfx_back), VIDGFX_BALANCED);
	gs_item("go back to", true);
	T_EQ_STR(gs_saved("r_rt_water"), "1");
	gs_force_off();

	/* on a device that traces no rays a switch shows nothing, and counts for nothing; a preset still turns it off */
	gs_custom(0);
	gs_leave();
	Cvar_Set("r_rt_available", "0");
	gs_pick(VIDGFX_QUALITY);
	T_EQ_STR(gs_saved("r_rt_shadows"), "0");
	gs_set(false, "r_rt_shadows", "1");
	T_EQ_INT(gs_reads(), VIDGFX_QUALITY);
	Cvar_Set("r_rt_available", "1");
	gs_custom_end();
}

/* TASK385: each value of the table is a server's as the first preset is chosen, which writes over it: "go back to" brings
   the player's own back, that the server's took the place of, and never the server's */
TEST(gfxback_the_players_own_under_a_servers)
{
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *cv = VidRules_GfxRow(i)->cvar, *want = gs_value(p, i);

			gs_custom(0);
			gs_force_off();
			gs_set(false, cv, "7");
			gs_set(false, cv, "4");
			gs_set(true, cv, "3");
			gs_set(true, cv, "2");
			gs_restart();
			gs_pick(p);
			T_EQ_STR(gs_saved(cv), want ? want : GS_UNSAVED);
			T_CHECK(strstr(Cvar_VariableString(VIDGFX_SAVED_CVAR), va(" %s=4", cv)) != NULL);
			gs_restore();
			T_EQ_STR(gs_saved(cv), "4");
			gs_force_off();
		}
	}
	gs_custom_end();
}

/* TASK387: the three rows that the page "Textures and models" and its door have of a preset: moved there, the preset is
   Custom and its line names the row; "go back to", on the page of the door, has the value back, and the door shows it */
TEST(gfxback_the_textures_page_has_the_presets_rows)
{
	static const struct { const char *item, *cvar, *label; } rows[] = { { "fine textures...", "r_retexturing", "fine textures" },
		{ "fine models", "r_md5", "fine models" }, { "anisotropy", "r_anisotropic", "anisotropy" } };

	for (int n = 0; n < VIDGFX_COUNT * (int)ARRLEN(rows); n++)
	{
		const int p = n / (int)ARRLEN(rows), r = n % (int)ARRLEN(rows), fails = t_failures();
		menuframework_s *door;

		gs_custom(0);
		gs_force_off();
		gs_pick(p);
		gs_frame();
		gs_restart();
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, p);
		door = gs_menu;
		if (r)
		{
			gs_item(GS_TEXTURES, true);
			T_CHECK(gs_menu == &s_tex_menu);
		}
		gs_step(rows[r].item, -1);
		T_CHECK(strcmp(Cvar_VariableString(rows[r].cvar), gs_value(p, gs_row(rows[r].cvar))) != 0);
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
		T_EQ_STR(s_gfx_list.generic.statusbar, va("%s but for: %s", VidRules_GfxName(p), rows[r].label));
		if (r)
		{
			gs_leave();
			gs_frame();
		}
		T_CHECK(gs_menu == door);
		door->draw(door);
		T_EQ_INT(s_gfx_back, p);
		T_EQ_INT(s_tex_switch.curvalue, r != 0);
		gs_item("go back to", true);
		T_CHECK(gs_menu == door);
		gs_in_force(p);
		T_EQ_INT(s_gfx_list.curvalue, p);
		T_EQ_INT(s_tex_switch.curvalue, 1);
		T_EQ_INT(s_tex_models_list.curvalue, 1);
		T_EQ_INT(s_af_list.curvalue, 4);
		door->draw(door);
		T_CHECK(!strstr(s_tex_switch.generic.statusbar, "restarts when you leave"));
		gs_leave();
		gs_frame();
		if (t_failures() != fails)
		{
			printf("  preset %d, \"%s\"\n", p, rows[r].item);
		}
	}
	gs_custom_end();
}

/* 13 rows, each with the longest value that is read back, fit the save and the line of config.cfg */
TEST(gfxback_the_longest_save_fits)
{
	char want[VIDGFX_ROWS][VIDGFX_VALUELEN], v[VIDGFX_VALUELEN], line[1024];

	gs_setup();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		snprintf(want[i], sizeof(want[i]), "0.%0*d", VIDGFX_VALUELEN - 3, i + 1);
		gs_set(false, VidRules_GfxRow(i)->cvar, want[i]);
	}
	gs_apply(VIDGFX_QUALITY);
	T_EQ_INT(strlen(strchr(Cvar_VariableString(VIDGFX_SAVED_CVAR), ' ') + 1), 358);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		T_CHECK(VidRules_GfxSavedValue(Cvar_VariableString(VIDGFX_SAVED_CVAR), i, v, sizeof(v)));
		T_EQ_STR(v, want[i]);
	}
	gs_write();
	snprintf(line, sizeof(line), "\nset " VIDGFX_SAVED_CVAR " \"%s\"\n", Cvar_VariableString(VIDGFX_SAVED_CVAR));
	T_CHECK(strstr(gs_buf, line) != NULL);
	gs_teardown();
}

/* TASK388: a page drawn with the cvars as they are now */
static void
gs_shown(void)
{
	gs_frame();
	gs_menu->draw(gs_menu);
}

/* a line that sets cvar, where it has another value: a server's line with the same one leaves whose it is */
static void
gs_put(qboolean server, const char *cvar, const char *value)
{
	if (strcmp(Cvar_VariableString(cvar), value))
	{
		gs_set(server, cvar, value);
	}
}

/* the five switches: by the row of the menu, a line of the player's, or a server's */
static void
gs_effects(int way, qboolean on)
{
	if (!way)
	{
		gs_light(on ? VIDLIGHT_EFFECTS : VIDLIGHT_OFF);
		return;
	}
	gs_item("ray tracing...", false);	/* the preset's row shows what the player steps to while the cursor is on it */
	for (int i = 0; i < 4; i++)
	{
		gs_put(way == 2, VidRules_RTControl(i)->cvar, on ? "1" : "0");
	}
	gs_shown();
}

static void
gs_greyed(const char *item, const char *why)
{
	const menucommon_s *c = gs_item(item, false);

	T_CHECK(c->flags & QMF_GRAYED);
	T_EQ_STR(c->statusbar, why);
	T_CHECK(!gs_step(item, 1) && !gs_step(item, -1));
}

/* TASK388: the table "What wins when they disagree" of docs/menus/STRUCTURE.md, a block for each of its rows; by the menu
   (0), at the console (1) and by a server's line (2), where the setting can be changed so */
TEST(vidapply_what_wins_when_two_settings_disagree)
{
	const int first = 0;	/* Performance: its light is off, and drawn with no scaler of a mode's */

	for (int way = 0; way < 3; way++)
	{
		/* the preset: it writes all its values, the switches too, over whoever set them */
		gs_open("metal");
		gs_effects(way, true);
		gs_choose(first);
		gs_leave();
		for (int i = 0; i < VIDRT_SWITCHES; i++)
		{
			const char *cvar = VidRules_RTControl(i)->cvar;

			T_EQ_STR(Cvar_VariableString(cvar), gs_value(first, gs_row(cvar)));
		}
		gs_in_force(first);

		/* "ray tracing...": it writes the switches; the preset is Custom */
		M_Menu_Video_f();
		gs_shown();
		T_EQ_INT(s_gfx_list.curvalue, first);
		T_EQ_INT(s_light, VIDLIGHT_OFF);
		gs_effects(way, true);
		T_EQ_INT(s_light, VIDLIGHT_EFFECTS);
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);

		/* a switch, under "effects", then under "off": that switch; the row says "some effects"; the preset is Custom */
		for (int off = 0; off < 2; off++)
		{
			gs_effects(way, !off);
			gs_item(GS_RT, true);
			gs_shown();
			if (way)
			{
				gs_put(way == 2, "r_rt_sun", off ? "1" : "0");
				gs_shown();
			}
			else
			{
				T_CHECK(gs_step("sun", off ? 1 : -1));
			}
			T_EQ_STR(Cvar_VariableString("r_rt_sun"), off ? "1" : "0");
			T_EQ_STR(Cvar_VariableString("r_rt_shadows"), off ? "0" : "1");
			T_EQ_STR(s_rt_menu.title, "Ray tracing: some effects");
			gs_leave();
			gs_shown();
			T_EQ_INT(s_light, VIDLIGHT_SOME);
			T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
		}
		T_EQ_INT(gs_restarts, 0);
		gs_leave();
	}

	for (int way = 0; way < 3; way++)
	{
		/* a switch, under "all light": grey, and what is in force stays; the gun shadow alone is free */
		gs_open("metal");
		if (way)
		{
			gs_put(way == 2, "r_presentation", "3");
			gs_restart();
			gs_shown();
		}
		else
		{
			gs_light(VIDLIGHT_ALL);
		}
		gs_item(GS_RT, true);
		gs_shown();
		T_EQ_STR(s_rt_menu.title, "Ray tracing: all light");
		for (int i = 0; i < 4; i++)
		{
			const vidrt_control_t *c = VidRules_RTControl(i);

			gs_greyed(c->label, "all light does this itself");
			if (way)
			{
				gs_put(way == 2, c->cvar, "7");
				gs_shown();
				gs_greyed(c->label, "all light does this itself");
				T_EQ_STR(Cvar_VariableString(c->cvar), "7");
			}
			T_EQ_INT(((menulist_s *)gs_item(c->label, false))->curvalue, !strcmp(c->cvar, "r_rt_water"));
		}
		T_EQ_INT(s_light, VIDLIGHT_ALL);
		if (way)
		{
			gs_put(way == 2, "r_rt_gunshadow", "1");
			gs_shown();
		}
		else
		{
			T_CHECK(gs_step("gun shadow", 1));
		}
		T_EQ_INT(((menulist_s *)gs_item("gun shadow", false))->curvalue, 1);
		gs_leave();
		T_EQ_INT(s_light, VIDLIGHT_ALL);

		/* the scaler, under "all light" below full size */
		gs_item(GS_MFX, true);
		gs_put(way == 2, "r_metalfx_scale", "0.6");
		gs_put(way == 2, "r_metalfx", "1");
		gs_shown();
		gs_greyed("scaler", "all light uses temporal");
		T_EQ_STR(Cvar_VariableString("r_metalfx"), "1");
		gs_leave();
		gs_leave();

		/* the scaler, with the MetalFX denoiser */
		gs_open("metal");
		gs_effects(way, false);
		gs_effects(way, true);
		if (way)
		{
			gs_put(way == 2, "r_rt_denoiser", "2");
		}
		else
		{
			gs_item(GS_RT, true);
			gs_shown();
			while (Cvar_VariableValue("r_rt_denoiser") < 2 && gs_step("denoiser", 1))
			{
			}
			gs_leave();
		}
		T_EQ_STR(Cvar_VariableString("r_rt_denoiser"), "2");
		gs_item(GS_MFX, true);
		gs_shown();
		gs_greyed("scaler", "set by the denoiser");
		gs_leave();
		gs_leave();
	}
}

/*
 * TASK389: the video page. Its four rows, "ray tracing...", "HDR...",
 * "MetalFX..." and "fine textures...", say what is on, or will be with the
 * preset that waits, and a star marks what that preset chose.
 */
static void
gs_video(vidplat_t platform, const char *modes, const char *headroom)
{
	VidRules_SetPlatform(platform);
	gs_open("metal");
	Cvar_Get("r_hdr_headroom", "-1", 0);
	Cvar_SetByRenderer("r_hdr_headroom", headroom);
	Cvar_Set("r_metalfx_modes", modes);
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	gs_menu->draw(gs_menu);
}

static void
gs_video_end(void)
{
	Cvar_SetByRenderer("r_hdr_headroom", "-1");
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	VidRules_SetPlatform(VIDPLAT_MAC);
	gs_custom_end();
}

/* the four, as they are drawn: a star, and the value */
static const char *
gs_rows(char text[160])
{
	static const menulist_s *const rows[] = { &s_rt_list, &s_hdr_list, &s_mfx_list, &s_tex_switch };

	gs_menu->draw(gs_menu);
	text[0] = '\0';
	for (size_t k = 0; k < ARRLEN(rows); k++)
	{
		Q_strlcat(text, va("%s%s|", (rows[k]->generic.flags & QMF_STAR) ? "*" : "", rows[k]->itemnames[rows[k]->curvalue]), 160);
	}
	return text;
}

/* the three states of the page: no preset, one in force, one changed by hand */
TEST(vidpage_three_states_and_their_stars)
{
	static const vidplat_t plats[] = { VIDPLAT_MAC, VIDPLAT_IOS };
	char none[160], in_force[160], rows[160];

	for (size_t k = 0; k < ARRLEN(plats); k++)
	{
		gs_video(plats[k], "15", "4");
		T_EQ_STR(s_gfx_list.itemnames[s_gfx_list.curvalue], "Custom");
		T_EQ_STR(s_gfx_list.generic.statusbar, "your own settings; no preset chosen");
		T_EQ_STR(gs_rows(none), "effects|off|on, 1/2|on|");
		T_CHECK(s_gfx_restore.generic.flags & QMF_GRAYED);
		T_EQ_STR(s_gfx_restore.generic.statusbar, "no preset was chosen yet");

		gs_choose(VIDGFX_QUALITY);
		gs_leave();
		M_Menu_Video_f();
		gs_rows(in_force);
		T_EQ_STR(s_gfx_list.itemnames[s_gfx_list.curvalue], "Quality");
		T_CHECK(s_gfx_list.itemnames[VIDGFX_CUSTOM] == NULL);	/* no choice while a preset is in force */
		T_CHECK(in_force[0] == '*' && strstr(in_force, "|*on|*") && strstr(in_force, "|*on|") && !strcmp(strrchr(in_force, '*'), "*on|"));
		T_EQ_INT(s_gfx_back, VIDGFX_CUSTOM);
		T_EQ_STR(s_gfx_restore.generic.statusbar, "your values from before the preset");
		for (int i = 0; i < gs_menu->nitems; i++)
		{
			const menucommon_s *c = gs_menu->items[i];

			T_EQ_INT((c->flags & QMF_STAR) != 0, c == &s_rt_list.generic || c == &s_hdr_list.generic ||
				c == &s_mfx_list.generic || c == &s_tex_switch.generic);
		}

		/* by hand: that row alone has none, and the way back is beside */
		gs_step(GS_HDR, -1);
		gs_rows(rows);
		T_EQ_STR(s_gfx_list.itemnames[s_gfx_list.curvalue], "Custom");
		T_EQ_STR(s_gfx_list.generic.statusbar, "Quality but for: HDR");
		T_CHECK(rows[0] == '*' && strstr(rows, "|off|*") && !strcmp(strrchr(rows, '*'), "*on|"));
		T_EQ_INT(s_gfx_back, VIDGFX_QUALITY);
		gs_item("go back to", true);
		T_EQ_STR(gs_rows(rows), in_force);
		T_EQ_STR(s_gfx_list.itemnames[s_gfx_list.curvalue], "Quality");

		/* and once more: the player's own settings, with the page there still */
		gs_item("go back to", true);
		gs_frame();
		T_CHECK(gs_menu == &s_video_menu);
		T_EQ_STR(gs_rows(rows), none);
		T_EQ_STR(s_gfx_list.generic.statusbar, "your own settings; no preset chosen");
	}
	gs_video_end();
}

/* a preset that the player did not choose is never named: each one applied at sizes from a small window to the largest
   screen, on a slow, a middle and a fast GPU, then each row of it moved by hand to what another preset has there */
TEST(vidpage_a_change_by_hand_names_no_other_preset)
{
	static const int sizes[][2] = { { 640, 480 }, { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3456, 2234 }, { 5120, 2880 } };
	static const char *const gpus[] = { "0 Nobody's", "9 Apple M19", GS_GPU };
	int twins = 0;

	for (int n = 0; n < (int)ARRLEN(sizes) * (int)ARRLEN(gpus) * VIDGFX_COUNT * VIDGFX_COUNT; n++)
	{
		const int p = n % VIDGFX_COUNT, to = n / VIDGFX_COUNT % VIDGFX_COUNT, at = n / (VIDGFX_COUNT * VIDGFX_COUNT);
		const int *size = sizes[at % (int)ARRLEN(sizes)], fails = t_failures();
		int moved = 0;

		if (p == to)
		{
			continue;
		}
		gs_video(VIDPLAT_MAC, "15", "4");
		gs_force_off();
		Cvar_Set("r_gpu", gpus[at / (int)ARRLEN(sizes)]);
		viddef.width = size[0];
		viddef.height = size[1];
		gs_pick(p);
		T_EQ_INT(gs_reads(), p);
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *v = VidRules_GfxValue(GfxLookFor(to), i, 15, to == VIDGFX_QUALITY);

			if (v && !VidRules_GfxSame(Cvar_VariableString(VidRules_GfxRow(i)->cvar), v))
			{
				gs_set(false, VidRules_GfxRow(i)->cvar, v);
				moved++;
			}
		}
		T_EQ_INT(gs_reads(), moved ? VIDGFX_CUSTOM : p);
		M_Menu_Video_f();
		T_EQ_STR(s_gfx_list.itemnames[s_gfx_list.curvalue], moved ? "Custom" : VidRules_GfxName(p));
		if (moved)
		{
			T_CHECK(!strncmp(s_gfx_list.generic.statusbar, va("%s but for", VidRules_GfxName(p)), strlen(VidRules_GfxName(p)) + 8));
			T_EQ_INT(s_gfx_back, p);
		}
		if (p == VIDGFX_QUALITY && moved == 1)
		{
			T_EQ_STR(s_gfx_list.generic.statusbar, "Quality but for: HDR");
			twins++;
		}
		gs_leave();
		if (t_failures() != fails)
		{
			printf("  %s, moved to %s, %dx%d, %s\n", VidRules_GfxName(p), VidRules_GfxName(to), size[0], size[1],
				gpus[at / (int)ARRLEN(sizes)]);
		}
	}
	T_CHECK(twins > 0);
	Cvar_Set("r_gpu", GS_GPU);
	gs_video_end();
}

/* a preset that waits says, in 40 letters, whether leaving restarts the renderer, for each pair of them, on devices with
   and without ray tracing and the scalers, with HDR and without; and leaving does what it said */
TEST(vidpage_a_waiting_preset_says_that_it_restarts)
{
	static const char *const gpus[] = { "0 Nobody's", "9 Apple M19", GS_GPU }, *const modes[] = { "15", "1", "0" };
	int does[2] = { 0, 0 };

	for (int n = 0; n < 3 * 3 * 2 * 2 * VIDGFX_COUNT * 3; n++)
	{
		const int p = n % VIDGFX_COUNT, k = n / VIDGFX_COUNT, start = k / 36, fails = t_failures();
		qboolean says;

		gs_video(VIDPLAT_MAC, modes[k % 3], (k / 9 % 2) ? "4" : "1");
		gs_force_off();
		Cvar_Set("r_gpu", gpus[k / 3 % 3]);
		Cvar_Set("r_rt_available", (k / 18 % 2) ? "1" : "0");
		/* a value read at a start is another one, or is the preset's; and all light, whose end restarts too */
		gs_set(false, "r_md5", (start == 1) ? "0" : "1");
		gs_set(false, "r_retexturing", "1");
		gs_set(false, "r_presentation", (start == 2) ? "3" : "0");
		gs_restart();
		gs_restarts = 0;
		M_Menu_Video_f();
		if (s_gfx_list.curvalue == p)
		{
			gs_leave();
			continue;
		}
		gs_choose(p);
		gs_menu->draw(gs_menu);
		says = strstr(s_gfx_list.generic.statusbar, "leaving restarts") != NULL;
		T_CHECK(says != (strstr(s_gfx_list.generic.statusbar, "; on leaving") != NULL));
		T_CHECK(strlen(s_gfx_list.generic.statusbar) <= 40);
		T_EQ_INT(gs_restarts, 0);
		gs_leave();
		T_EQ_INT(gs_restarts, says);
		does[says]++;
		if (t_failures() != fails)
		{
			printf("  preset %d, case %d: %s\n", p, k, s_gfx_list.generic.statusbar);
		}
	}
	T_CHECK(does[0] && does[1]);
	Cvar_Set("r_rt_available", "1");
	Cvar_Set("r_gpu", GS_GPU);
	gs_video_end();
}

/* "apply" is grey where it would do nothing, and does nothing then; each thing that waits for it, or that it takes back,
   makes it free */
TEST(vidpage_apply_is_grey_where_nothing_waits)
{
	static const struct { const char *item; int dir; } rows[] = { { "resolution", 1 }, { "fullscreen", 1 }, { "graphics preset", -1 },
		{ "brightness", 1 }, { "fine textures...", -1 } };

	for (size_t k = 0; k < ARRLEN(rows); k++)
	{
		gs_video(VIDPLAT_MAC, "15", "1");
		gs_restart();
		gs_restarts = 0;
		gs_menu->draw(gs_menu);
		T_CHECK(s_apply_action.generic.flags & QMF_GRAYED);
		T_EQ_STR(s_apply_action.generic.statusbar, "nothing to apply");
		gs_item("apply", true);
		T_CHECK(gs_menu == &s_video_menu && !gs_restarts);
		T_CHECK(gs_step(rows[k].item, rows[k].dir));
		gs_menu->draw(gs_menu);
		T_CHECK(!(s_apply_action.generic.flags & QMF_GRAYED));
		T_EQ_STR(s_apply_action.generic.statusbar, "then asks; 15 s, and the old is back");
		T_CHECK(gs_step(rows[k].item, -rows[k].dir));
		gs_menu->draw(gs_menu);
		T_CHECK(s_apply_action.generic.flags & QMF_GRAYED);
	}

	/* a server's line wrote a number of the preset in force again: "apply" makes it the player's */
	gs_choose(VIDGFX_BALANCED);
	gs_leave();
	gs_restart();
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
	T_CHECK(s_apply_action.generic.flags & QMF_GRAYED);
	gs_line(true, "set r_anisotropic 16.0\n");
	gs_menu->draw(gs_menu);
	T_CHECK(!(s_apply_action.generic.flags & QMF_GRAYED));
	gs_item("apply", true);
	T_EQ_STR(gs_saved("r_anisotropic"), "16");
	gs_force_off();
	gs_video_end();
}

/* the switches of the page "Ray tracing", a character each: '*' with the star, '.' without it */
static const char *
gs_switch_stars(void)
{
	static char text[VIDRT_SWITCHES + 1];

	gs_menu->draw(gs_menu);
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		text[i] = (gs_item(VidRules_RTControl(i)->label, false)->flags & QMF_STAR) ? '*' : '.';
	}
	return text;
}

/* and there: a switch has the star while the preset in force chose its value, and loses it, alone, as the player moves it */
TEST(vidpage_the_switches_of_ray_tracing_have_stars)
{
	static const vidplat_t plats[] = { VIDPLAT_MAC, VIDPLAT_IOS };
	int moved = 0;

	for (int n = 0; n < (int)ARRLEN(plats) * VIDGFX_COUNT; n++)
	{
		const int p = n % VIDGFX_COUNT, fails = t_failures();

		gs_video(plats[n / VIDGFX_COUNT], "15", "4");
		gs_item(GS_RT, true);
		T_CHECK(gs_menu == &s_rt_menu);
		T_EQ_STR(gs_switch_stars(), ".....");	/* no preset */
		gs_leave();
		gs_choose(p);
		gs_leave();
		gs_frame();
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, p);
		gs_item(GS_RT, true);
		T_EQ_STR(gs_switch_stars(), "*****");
		for (int i = 0; i < VIDRT_SWITCHES; i++)
		{
			const char *name = VidRules_RTControl(i)->label;
			const int dir = ((menulist_s *)gs_item(name, false))->curvalue ? -1 : 1;
			char want[] = "*****";

			if (gs_item(name, false)->flags & QMF_GRAYED)
			{
				continue;	/* "all light" decides it */
			}
			want[i] = '.';
			T_CHECK(gs_step(name, dir));
			T_EQ_STR(gs_switch_stars(), want);
			T_CHECK(gs_step(name, -dir));
			T_EQ_STR(gs_switch_stars(), "*****");
			moved++;
		}
		while (gs_menu)
		{
			gs_leave();
		}
		if (t_failures() != fails)
		{
			printf("  preset %d, platform %d\n", p, plats[n / VIDGFX_COUNT]);
		}
	}
	T_CHECK(moved >= 2 * VIDRT_SWITCHES);
	gs_video_end();
}

/* a step to another preset changes the four rows at once and writes nothing; left, they are what was shown; stepped back,
   or "go back to", all is as it was. On devices with and without the scalers and HDR, from each preset and from none */
TEST(vidpage_a_step_shows_before_it_is_written)
{
	static const char *const devices[][2] = { { "15", "4" }, { "3", "-1" }, { "7", "1" }, { "1", "4" } };
	int shown = 0;

	for (int n = 0; n < 2 * 4 * 4 * 3 * 3; n++)
	{
		const vidplat_t plat = (n % 2) ? VIDPLAT_IOS : VIDPLAT_MAC;
		const char *const *const dev = devices[n / 2 % 4];
		const int from = n / 8 % 4, to = n / 32 % 3, way = n / 96, fails = t_failures();
		char own[160], before[160], waits[160], rows[160], table[512], player[512], saved[256];

		if (from == to)
		{
			continue;
		}
		gs_video(plat, dev[0], dev[1]);
		gs_rows(own);
		Q_strlcpy(player, gs_table(), sizeof(player));
		if (from < VIDGFX_CUSTOM)
		{
			gs_choose(from);
			gs_leave();
			M_Menu_Video_f();
		}
		gs_rows(before);
		Q_strlcpy(table, gs_table(), sizeof(table));
		Q_strlcpy(saved, Cvar_VariableString(VIDGFX_SAVED_CVAR), sizeof(saved));
		gs_restarts = 0;

		gs_choose(to);
		gs_rows(waits);
		shown += strcmp(waits, before) != 0;
		T_EQ_STR(gs_table(), table);
		T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), saved);
		T_EQ_INT(gs_restarts, 0);
		T_CHECK(strstr(s_gfx_list.generic.statusbar, "leaving") != NULL || dev[0][0] != '1' || !dev[0][1]);

		if (way == 0)
		{
			const int mask = MetalModeMask();

			gs_leave();
			M_Menu_Video_f();
			T_EQ_STR(gs_rows(rows), waits);
			T_EQ_INT(s_gfx_list.curvalue, to);
			/* what the renderer does with it, by its own rules; no preset here is "all light" */
			T_EQ_STR(gs_saved("r_presentation"), "0");
			T_EQ_INT(s_mfx_list.curvalue, rm_fx_fallback(rm_fx_read(Cvar_VariableValue("r_metalfx")), mask) != 0);
			T_EQ_INT(s_hdr_list.curvalue, Cvar_VariableValue("r_hdr") == 1 && atof(dev[1]) > 1);
			T_EQ_INT(s_tex_switch.curvalue, Cvar_VariableValue("r_retexturing") != 0);
		}
		else if (way == 1)
		{
			gs_choose(from);
			T_EQ_STR(gs_rows(rows), before);
			gs_leave();
			T_EQ_STR(gs_table(), table);
			T_EQ_INT(gs_restarts, 0);
		}
		else
		{
			T_EQ_INT(s_gfx_back, VIDGFX_CUSTOM);
			gs_item("go back to", true);
			T_EQ_STR(gs_rows(rows), own);
			gs_leave();
			T_EQ_STR(gs_table(), player);
			T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "");
		}
		if (t_failures() != fails)
		{
			printf("  platform %d, scalers %s, headroom %s, from %d to %d, way %d\n", plat, dev[0], dev[1], from, to, way);
		}
	}
	T_CHECK(shown > 100);
	gs_video_end();
}

/* rows for the ways to build the page anew; vidpage_every_row_keeps_the_players_choice finds all of them itself */
static const struct { const char *page, *item, *cvar; } gs_page_rows[] = {
	{ NULL, GS_HDR, "r_hdr" }, { NULL, GS_MFX, "r_metalfx" }, { NULL, GS_TEXTURES, "r_retexturing" },
	{ NULL, "brightness", "vid_gamma" }, { NULL, "field of view", "fov" }, { NULL, "interface size", "r_hudscale" },
	{ NULL, "vertical sync", "r_vsync" }, { GS_HDR, "HDR peak", "r_hdr_peak" }, { GS_HDR, "color space", "metal_colorspace" },
	{ GS_MFX, "scaler", "r_metalfx" }, { GS_MFX, "3D resolution", "r_metalfx_scale" },
	{ GS_ADV, "performance info", "cl_showfps" }, { GS_ADV, "color intensity", "gl1_intensity" },
	{ GS_ADV, "overbrights", "gl1_overbrightbits" }, { GS_ADV, "minimum light", "gl1_minlight" },
	{ GS_ADV, "color light", "gl3_colorlight" }, { GS_TEXTURES, "fine models", "r_md5" },
	{ GS_TEXTURES, "anisotropy", "r_anisotropic" },
};

static void
gs_page_row_open(size_t k)
{
	gs_video(VIDPLAT_MAC, "15", "4");
	Cvar_Get("fov", "90", CVAR_ARCHIVE);
	Cvar_Get("cl_showfps", "0", CVAR_ARCHIVE);
	Cvar_Get("metal_hud", "0", CVAR_ARCHIVE);
	Cvar_Get("r_hdr_peak", "4", CVAR_ARCHIVE);
	gs_set(false, "fov", "90");
	gs_set(false, "cl_showfps", "0");
	gs_set(false, "r_hdr_peak", "4");
	gs_set(false, "r_hdr", !strcmp(gs_page_rows[k].item, "HDR peak") ? "1" : "0");
	gs_menu->draw(gs_menu);
}

/* a server's line between the choice and leaving, with the page built anew in between by another row or by a restart: what
   the player chose is what is saved. A row that nobody moved keeps the server's number, and it is not saved as theirs */
TEST(vidpage_a_servers_line_before_leaving)
{
	for (size_t k = 0; k < ARRLEN(gs_page_rows) * 4; k++)
	{
		const size_t r = k % ARRLEN(gs_page_rows);
		const char *const cv = gs_page_rows[r].cvar;
		const int way = (int)(k / ARRLEN(gs_page_rows)), fails = t_failures();
		char old[64], want[64];

		gs_page_row_open(r);
		gs_page(gs_page_rows[r].page);
		Q_strlcpy(old, gs_saved(cv), sizeof(old));
		if (way == 3)
		{
			const char *const theirs = strcmp(old, "1") ? "1" : "0";

			gs_line(true, va("set %s %s\n", cv, theirs));
			gs_menu->draw(gs_menu);
			while (gs_menu)
			{
				gs_leave();
			}
			T_EQ_STR(Cvar_VariableString(cv), theirs);
			T_EQ_STR(gs_saved(cv), GS_UNSAVED);
			gs_set(false, cv, old);	/* the player's again, for the next one */
		}
		else
		{
			T_CHECK(gs_step(gs_page_rows[r].item, 1) || gs_step(gs_page_rows[r].item, -1));
			Q_strlcpy(want, gs_saved(cv), sizeof(want));
			T_CHECK(strcmp(want, old) != 0);
			gs_line(true, va("set %s %s\n", cv, old));
			gs_menu->draw(gs_menu);
			if (gs_page_rows[r].page)
			{
				gs_leave();
			}
			if (way == 1)
			{
				gs_step(strcmp(gs_page_rows[r].item, "interface size") ? "interface size" : "field of view", 1);
			}
			else if (way == 2)
			{
				VID_Restart_f();
				gs_frame();
			}
			while (gs_menu)
			{
				gs_leave();
			}
			T_EQ_STR(gs_saved(cv), want);
		}
		if (t_failures() != fails)
		{
			printf("  \"%s\" (%s), way %d\n", gs_page_rows[r].item, cv, way);
		}
	}
	gs_video_end();
}

/*
 * TASK389: every row of every page behind "Video", found by walking them as each platform: what a step or a press of it
 * wrote is the player's again after a server's line, whether config.cfg keeps it or not. A new row that writes a setting
 * and does not say so (MineNote) is red, and so is one that writes nothing, or is grey here, and is not in this table.
 */
static const struct { const char *item, *why; vidplat_t only; } gs_no_rows[] = {	/* only: on that platform, but for 0 */
	{ "scaler", "one scaler is there, so there is no step", VIDPLAT_VISIONOS },
	{ "graphics preset", "waits until the page is left or Enter: vidpage_a_preset_shown_beside_the_page_and_a_servers_line, the gfxleave_ and gfx_ tests" },
	{ "go back to", "grey without a preset: vidpage_go_back_to_and_a_servers_line" },
	{ "resolution", "waits for \"apply\"" }, { "fullscreen", "waits for \"apply\"" },
	{ "apply", "writes as every page closes" }, { "measure speed", "a run" },
	{ "copy size", "for the next run, in no setting" }, { "write again", "for the next run, in no setting" },
	{ "scale2x", "a run" }, { "MetalFX spatial", "a run" }, { "VideoToolbox ML", "a run" },
	{ "re-release pak0", "the text for \"import models\"" }, { "import models", "a run" },
	{ "showing A", "a command, for the side that is drawn" }, { "B is the default", "a command, for side B" },
	{ "set name", "the text for the commands beside it" }, { "save set", "writes a file" },
	{ "load set", "a command, whose settings are a file's: vidpage_a_set_and_a_servers_line" },
	{ "set as B", "a command, for side B" },
};
static int gs_no_seen[ARRLEN(gs_no_rows)];

typedef struct { int n, at[4]; char title[48]; } gs_path_t;	/* the doors from the video page to a page, by their places */
static struct { char *name, *value; } gs_were[2048];	/* every setting, as gs_walk_open left it */
static int gs_nwere;

static qboolean
gs_no_row(const menucommon_s *it)
{
	for (size_t i = 0; i < ARRLEN(gs_no_rows); i++)
	{
		if (it->name && !strcmp(it->name, gs_no_rows[i].item) &&
			(!gs_no_rows[i].only || gs_no_rows[i].only == VidRules_Platform()))
		{
			gs_no_seen[i]++;
			return true;
		}
	}
	return false;
}

static qboolean gs_walk_hdr = true;	/* HDR is on: "HDR peak" is live, and "color space" is not */

/* the video page as platform, every setting of the pages the player's, and every row that can be live is */
static void
gs_walk_open(vidplat_t platform)
{
	const char *const hdr = gs_walk_hdr ? "1" : "0";
	static const char *const own[][2] = {
		{ "fov", "90" }, { "cl_showfps", "0" }, { "metal_hud", "0" }, { "r_hdr_peak", "4" }, { "gl_texturemode", "GL_LINEAR" },
		{ "optimize_state", "0" },
		{ "r_presentation", "0" }, { "r_rt_denoiser", "1" }, { "r_rt_ab", "" }
	};

	extern cvar_t *cvar_vars;

	gs_video(platform, "15", "4");
	for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) : VidRules_TuneControl(i - VidRules_RTNum());

		if (c->at >= VIDAT_RT && c->part != VIDTUNE_PART_DEBUG)
		{
			Cvar_Get(c->cvar, c->def, c->flags);
			Cvar_SetByPlayer(c->cvar, (i < VIDRT_SWITCHES) ? "1" : c->def);
		}
	}
	for (int i = 1; i < VidRules_NumDebugViews(); i++)
	{
		Cvar_Get(VidRules_DebugView(i), "0", 0);
		Cvar_SetByPlayer(VidRules_DebugView(i), "0");
	}
	for (size_t i = 0; i < ARRLEN(own); i++)
	{
		Cvar_Get(own[i][0], own[i][1], CVAR_ARCHIVE);
		Cvar_SetByPlayer(own[i][0], own[i][1]);
	}
	Cvar_SetByPlayer("r_hdr", hdr);
	VID_Restart_f();
	gs_frame();
	gs_menu->draw(gs_menu);

	for (gs_nwere = 0; gs_nwere < 2048 && gs_were[gs_nwere].name; gs_nwere++)
	{
		free(gs_were[gs_nwere].name);
		free(gs_were[gs_nwere].value);
		gs_were[gs_nwere].name = NULL;
	}
	gs_nwere = 0;
	for (const cvar_t *v = cvar_vars; v; v = v->next)
	{
		T_REQUIRE(gs_nwere < 2047);
		gs_were[gs_nwere].name = strdup(v->name);
		gs_were[gs_nwere++].value = strdup(v->string);
	}
}

static void
gs_walk_to(const gs_path_t *p)
{
	for (int i = 0; i < p->n; i++)
	{
		gs_menu->cursor = p->at[i];
		ApplyRule();
		Menu_SelectItem(gs_menu);
		gs_frame();
		gs_menu->draw(gs_menu);
	}
}

/* what the player's steps changed is written over by a server's line, with the value from before, and every page is left:
   each is as the player chose it. The number of them; 0 where the steps wrote nothing. restart: the renderer starts again
   after the line */
static int
gs_walk_check(const char *what, qboolean restart)
{
	static char want[2048][64];
	static qboolean theirs[2048];
	int n = 0;

	for (int i = 0; i < gs_nwere; i++)
	{
		Q_strlcpy(want[i], Cvar_VariableString(gs_were[i].name), sizeof(want[i]));
		theirs[i] = strcmp(want[i], gs_were[i].value) != 0;
	}
	for (int i = 0; i < gs_nwere; i++)
	{
		if (theirs[i])
		{
			gs_line(true, va("set %s \"%s\"\n", gs_were[i].name, gs_were[i].value));
			theirs[i] = Cvar_ServerWrote(gs_were[i].name) == TEXT_SERVER;	/* else no server may */
			n += theirs[i];
		}
	}
	if (restart)
	{
		VID_Restart_f();
		gs_frame();
	}
	gs_menu->draw(gs_menu);
	while (gs_menu)
	{
		gs_leave();
	}
	for (int i = 0; i < gs_nwere; i++)
	{
		const cvar_t *v = theirs[i] ? Cvar_FindVar(gs_were[i].name) : NULL;

		if (v && (strcmp(v->string, want[i]) || Cvar_ServerWrote(v->name) ||
				((v->flags & CVAR_ARCHIVE) && strcmp(gs_saved(v->name), want[i]))))
		{
			t_fail(__FILE__, __LINE__, "%s: the player chose %s %s; in force %s, saved %s", what, v->name, want[i],
				v->string, gs_saved(v->name));
		}
	}
	for (int i = 0; i < gs_nwere; i++)
	{
		if (strcmp(Cvar_VariableString(gs_were[i].name), gs_were[i].value))
		{
			Cvar_SetByPlayer(gs_were[i].name, gs_were[i].value);
		}
	}
	return n;
}

static const vidplat_t gs_plats[] = { VIDPLAT_MAC, VIDPLAT_IOS, VIDPLAT_TVOS, VIDPLAT_VISIONOS };

/* the pages behind the video page, each once, and the video page itself first */
static int
gs_walk_pages(vidplat_t platform, gs_path_t pages[16])
{
	int num = 1;

	gs_walk_open(platform);
	pages[0] = (gs_path_t){ .n = 0 };
	Q_strlcpy(pages[0].title, "Video", sizeof(pages[0].title));
	for (int p = 0; p < num; p++)
	{
		int items;

		gs_walk_open(platform);
		gs_walk_to(&pages[p]);
		items = gs_menu->nitems;
		for (int i = 0; i < items; i++)
		{
			const int depth = gs_depth;
			const menuframework_s *const page = gs_menu;
			const menucommon_s *it = gs_menu->items[i];
			int k = 0;

			if ((it->type != MTYPE_ACTION && !it->open) || gs_no_row(it))
			{
				continue;
			}
			gs_menu->cursor = i;
			ApplyRule();
			Menu_SelectItem(gs_menu);
			if (gs_depth == depth + 1)
			{
				T_REQUIRE(gs_menu->title != NULL);
				while (k < num && strcmp(pages[k].title, gs_menu->title))
				{
					k++;
				}
				if (k == num)
				{
					T_REQUIRE(num < 16 && pages[p].n < 4);
					pages[num] = pages[p];
					pages[num].at[pages[num].n++] = i;
					Q_strlcpy(pages[num++].title, gs_menu->title, sizeof(pages[0].title));
				}
			}
			if (gs_menu != page || gs_depth != depth)
			{
				gs_walk_open(platform);
				gs_walk_to(&pages[p]);
			}
		}
	}
	return num;
}

TEST(vidpage_every_row_keeps_the_players_choice)
{
	static gs_path_t pages[16];
	int rows = 0;

	memset(gs_no_seen, 0, sizeof(gs_no_seen));
	for (size_t t = 0; t < ARRLEN(gs_plats) * 2; t++)
	{
		const vidplat_t plat = gs_plats[t / 2];
		const int num = gs_walk_pages(plat, pages);

		T_EQ_INT(num, (plat == VIDPLAT_MAC || plat == VIDPLAT_IOS) ? 7 : 6);	/* no page "HDR" */
		for (int p = 0; p < num; p++)
		{
			for (int i = 0, items = 1; i < items; i++)
			{
				const menucommon_s *it;
				char what[128];
				int depth;

				gs_walk_open(plat);
				gs_walk_to(&pages[p]);
				items = gs_menu->nitems;
				depth = gs_depth;
				it = gs_menu->items[i];
				if (it->type == MTYPE_SEPARATOR || gs_no_row(it))
				{
					continue;
				}
				snprintf(what, sizeof(what), "platform %d, \"%s\" of \"%s\"%s", plat, it->name, pages[p].title,
					(t & 1) ? ", with a restart" : "");
				if ((it->flags & QMF_GRAYED) && gs_walk_hdr)
				{
					gs_walk_hdr = false;	/* once more, with HDR off */
					i--;
					continue;
				}
				gs_walk_hdr = true;
				if (it->flags & QMF_GRAYED)
				{
					t_fail(__FILE__, __LINE__, "%s is grey here: %s", what, it->statusbar);
					continue;
				}
				gs_menu->cursor = i;
				if (it->type == MTYPE_ACTION)
				{
					Menu_SelectItem(gs_menu);
					if (gs_depth == depth + 1)
					{
						continue;	/* a door */
					}
					Menu_SelectItem(gs_menu);	/* the first press may only ask */
				}
				else if (it->type != MTYPE_FIELD && !Menu_SlideItem(gs_menu, -1))
				{
					Menu_SlideItem(gs_menu, 1);
				}
				gs_frame();
				if (gs_menu && gs_menu->draw)
				{
					gs_menu->draw(gs_menu);	/* the frame that the renderer takes it in (NowCheck) */
				}
				if (!gs_menu)
				{
					t_fail(__FILE__, __LINE__, "%s closed the menu", what);
					continue;
				}
				if (!gs_walk_check(what, t & 1))
				{
					t_fail(__FILE__, __LINE__, "%s wrote no setting", what);
				}
				rows++;
			}
		}
	}
	for (size_t i = 0; i < ARRLEN(gs_no_rows); i++)
	{
		if (!gs_no_seen[i])
		{
			t_fail(__FILE__, __LINE__, "no page has the row \"%s\"", gs_no_rows[i].item);
		}
	}
	T_CHECK(rows > 300);
	gs_video_end();
}

/* TASK335: every row of every page behind "Video" that moves, as each platform: a step of it either way shows there and then, with no restart and
   on the same page, or it wrote one of the six settings that Metal reads as it starts, and leaving the page restarts the
   renderer once. Either way the page under it is there after it, and no row waits for "apply" but those of gs_no_rows */
TEST(vidpage_every_row_applies_with_no_apply)
{
	static const char *const at_start[] = { "vid_gamma", "gl1_intensity", "gl1_minlight", "r_presentation", "r_md5", "r_retexturing" };
	static gs_path_t pages[16];
	int rows = 0, left[ARRLEN(at_start)] = { 0 };

	for (size_t t = 0; t < ARRLEN(gs_plats); t++)
	{
		const int num = gs_walk_pages(gs_plats[t], pages);

		for (int p = 0; p < num; p++)
		{
			qboolean moved = false;

			for (int i = 0, items = 1; i < items * 3; i++)	/* each row one step down, one up, two up */
			{
				const menuframework_s *page, *under;
				const menucommon_s *it;
				char what[128];
				int want = 0, wrote = 0;

				gs_walk_open(gs_plats[t]);
				gs_walk_to(&pages[p]);
				items = gs_menu->nitems;
				it = gs_menu->items[i / 3];
				if ((it->type != MTYPE_SLIDER && it->type != MTYPE_SPINCONTROL) || gs_no_row(it))
				{
					continue;
				}
				snprintf(what, sizeof(what), "platform %d, \"%s\" of \"%s\", %s", gs_plats[t], it->name, pages[p].title,
					(i % 3 == 0) ? "one down" : (i % 3 == 1) ? "one up" : "two up");
				if ((it->flags & QMF_GRAYED) && gs_walk_hdr)
				{
					gs_walk_hdr = false;	/* once more, with HDR off */
					i--;
					continue;
				}
				gs_walk_hdr = true;
				page = gs_menu;
				under = gs_under[gs_depth - 1];
				gs_restarts = 0;
				gs_menu->cursor = i / 3;
				moved = (i % 3) ? moved : false;
				if (!Menu_SlideItem(gs_menu, (i % 3) ? 1 : -1))
				{
					if (i % 3 == 2 && !moved)
					{
						t_fail(__FILE__, __LINE__, "%s: the row does not move", what);
					}
					continue;
				}
				moved = true;
				if (i % 3 == 2)
				{
					gs_frame();
					gs_menu->draw(gs_menu);
					Menu_SlideItem(gs_menu, 1);
				}
				gs_frame();
				T_REQUIRE(gs_menu == page);
				gs_menu->draw(gs_menu);
				for (int k = 0; k < gs_nwere; k++)
				{
					if (!strcmp(Cvar_VariableString(gs_were[k].name), gs_were[k].value))
					{
						continue;
					}
					wrote++;
					if (VidRules_Applies(gs_were[k].name, "metal") == VIDAPPLY_APPLY)
					{
						t_fail(__FILE__, __LINE__, "%s wrote %s, which waits for \"apply\"", what, gs_were[k].name);
					}
					for (size_t s = 0; s < ARRLEN(at_start); s++)
					{
						if (!strcmp(gs_were[k].name, at_start[s]))
						{
							want = 1;
							left[s]++;
						}
					}
				}
				if (!wrote || gs_restarts)
				{
					t_fail(__FILE__, __LINE__, "%s: %d settings written, %d restarts, with the page open", what, wrote, gs_restarts);
				}
				gs_leave();
				if (gs_restarts != want || gs_menu != under)
				{
					t_fail(__FILE__, __LINE__, "%s: %d restarts for %d as it is left%s", what, gs_restarts, want,
						(gs_menu != under) ? ", and another page than the one under it" : "");
				}
				while (gs_menu)
				{
					gs_leave();
				}
				if (gs_restarts != want)
				{
					t_fail(__FILE__, __LINE__, "%s: %d restarts for %d with every page left", what, gs_restarts, want);
				}
				rows++;
			}
		}
	}
	for (size_t s = 0; s < ARRLEN(at_start); s++)
	{
		if (!left[s])
		{
			t_fail(__FILE__, __LINE__, "no row wrote %s", at_start[s]);
		}
	}
	T_CHECK(rows > 100);
	gs_video_end();
}

/* the same with every row of every page moved in one visit: the list of what they moved has room for all */
TEST(vidpage_every_row_in_one_visit)
{
	static gs_path_t pages[16];

	for (size_t t = 0; t < ARRLEN(gs_plats); t++)
	{
		const int num = gs_walk_pages(gs_plats[t], pages);
		int n;

		gs_walk_open(gs_plats[t]);
		/* the last first: the video page's own rows and the switches grey those that belong to them */
		for (int p = num - 1; p >= 0; p--)
		{
			gs_walk_to(&pages[p]);
			for (int i = gs_menu->nitems - 1; i >= 0; i--)
			{
				const menucommon_s *it = gs_menu->items[i];

				if ((it->type != MTYPE_SLIDER && it->type != MTYPE_SPINCONTROL) || (it->flags & QMF_GRAYED) || gs_no_row(it))
				{
					continue;
				}
				gs_menu->cursor = i;
				if (!Menu_SlideItem(gs_menu, -1))
				{
					Menu_SlideItem(gs_menu, 1);
				}
				gs_frame();
				gs_menu->draw(gs_menu);
			}
			for (int i = 0; i < pages[p].n; i++)
			{
				gs_leave();
			}
		}
		/* and a set that was loaded, with a value in each of its rows */
		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			VID_MenuSetWritten(VidRules_PresetCvar(i, NULL));
		}
		T_CHECK(s_nmine < (int)ARRLEN(s_mine));
		n = gs_walk_check(va("platform %d, all rows", gs_plats[t]), false);
		if (n < 35)
		{
			t_fail(__FILE__, __LINE__, "platform %d: only %d settings were moved", gs_plats[t], n);
		}
	}
	gs_video_end();
}

/* the sun's two numbers are one setting: a server's line before, between or after two steps leaves both the player's */
TEST(vidpage_the_suns_pair_and_a_servers_line)
{
	for (int at = 0; at < 3; at++)
	{
		gs_walk_open(VIDPLAT_MAC);
		Cvar_SetByPlayer("r_rt_sun_angles", "10 20");
		gs_item(GS_RT, true);
		gs_item("amounts...", true);
		for (int k = 0; k < 3; k++)
		{
			if (k == at)
			{
				gs_line(true, "set r_rt_sun_angles \"60 200\"\n");
				gs_menu->draw(gs_menu);
			}
			if (k < 2)
			{
				T_CHECK(gs_step(k ? "sun direction" : "sun height", 1));
			}
		}
		while (gs_menu)
		{
			gs_leave();
		}
		/* a step starts from the number that is shown, and the half that did not move is the player's */
		T_EQ_STR(gs_saved("r_rt_sun_angles"), (at == 0) ? "65 25" : (at == 1) ? "15 205" : "15 25");
		T_EQ_INT(Cvar_ServerWrote("r_rt_sun_angles"), TEXT_PLAYER);
	}
	Cvar_SetByPlayer("r_rt_sun_angles", "55 45");
	gs_video_end();
}

/* "go back to" brought the player's own settings back, and the page stays open: a server's line after it does not take them */
TEST(vidpage_go_back_to_and_a_servers_line)
{
	char own[VIDGFX_ROWS][64];
	int moved = 0;

	gs_walk_open(VIDPLAT_MAC);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		Q_strlcpy(own[i], Cvar_VariableString(VidRules_GfxRow(i)->cvar), sizeof(own[i]));
	}
	gs_choose(VIDGFX_PERFORMANCE);
	gs_leave();
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
	T_CHECK(!(gs_back()->flags & QMF_GRAYED));
	for (int i = 0; i < gs_menu->nitems; i++)
	{
		if (gs_menu->items[i] == (void *)gs_back())
		{
			gs_menu->cursor = i;
		}
	}
	Menu_SelectItem(gs_menu);
	gs_frame();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *const cv = VidRules_GfxRow(i)->cvar;

		T_CHECK(atof(Cvar_VariableString(cv)) == atof(own[i]));
		gs_line(true, va("set %s %s\n", cv, atof(own[i]) ? "0" : "1"));
	}
	while (gs_menu)
	{
		gs_leave();
	}
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *const cv = VidRules_GfxRow(i)->cvar;

		if (atof(gs_saved(cv)) != atof(own[i]) || !strcmp(gs_saved(cv), GS_UNSAVED) || Cvar_ServerWrote(cv))
		{
			t_fail(__FILE__, __LINE__, "%s: own %s, in force %s, saved %s", cv, own[i], Cvar_VariableString(cv), gs_saved(cv));
		}
		moved++;
	}
	T_CHECK(moved > 5);
	gs_video_end();
}

/* TASK391: "load set" of "Video: advanced", with the video page under it: a server's line that comes after takes none of the
   values, also one that was a server's number already. A set that a server's line loads is no choice */
TEST(vidpage_a_set_and_a_servers_line)
{
	static const char set[] = "set r_rt_ao \"1\"\nset r_rt_sunscale \"0.7\"\nset r_metalfx_scale \"0.5\"\n";
	static const char *const rows[][2] = { { "r_rt_ao", "1" }, { "r_rt_sunscale", "0.7" }, { "r_metalfx_scale", "0.5" } };
	char path[MAX_OSPATH];

	if (!Cmd_Exists("rt_preset"))
	{
		RTPreset_Init();
	}
	RTPreset_SetDir(t_tmpdir());
	for (int way = 0; way < 2; way++)
	{
		gs_walk_open(VIDPLAT_MAC);
		t_write_file("presets/rt-gswritten.cfg", set, sizeof(set) - 1);
		gs_line(true, "set r_rt_sunscale 0.7\n");	/* the number of the set, and no choice of the player's yet */
		gs_item(GS_ADV, true);
		gs_menu->draw(gs_menu);
		if (way == 0)
		{
			Q_strlcpy(s_tune_name.buffer, "gswritten", sizeof(s_tune_name.buffer));
			gs_menu->draw(gs_menu);
			gs_item("load set", true);
			gs_frame();
		}
		else
		{
			gs_line(true, "rt_preset load gswritten\n");
		}
		for (size_t i = 0; i < ARRLEN(rows); i++)
		{
			T_EQ_STR(Cvar_VariableString(rows[i][0]), rows[i][1]);
			gs_line(true, va("set %s 0.25\n", rows[i][0]));
		}
		gs_menu->draw(gs_menu);
		while (gs_menu)
		{
			gs_leave();
		}
		for (size_t i = 0; i < ARRLEN(rows); i++)
		{
			const char *const want = !way ? rows[i][1] : "0.25";

			if (strcmp(Cvar_VariableString(rows[i][0]), want) || !Cvar_ServerWrote(rows[i][0]) != !way ||
				strcmp(gs_saved(rows[i][0]), !way ? want : GS_UNSAVED))
			{
				t_fail(__FILE__, __LINE__, "way %d, %s: want %s, in force %s, writer %d, saved %s", way, rows[i][0], want,
					Cvar_VariableString(rows[i][0]), Cvar_ServerWrote(rows[i][0]), gs_saved(rows[i][0]));
			}
		}
	}
	snprintf(path, sizeof(path), "%s/presets/rt-gswritten.cfg", t_tmpdir());
	remove(path);
	RTPreset_SetDir(NULL);
	gs_video_end();
}

/* TASK390: a preset that Enter puts in force while the page stays, or a page opened behind it, is the player's choice as well:
   a server's line that comes after it takes none of it, and one that the renderer refused is no choice */
TEST(vidpage_a_preset_shown_beside_the_page_and_a_servers_line)
{
	for (int way = 0; way < 3; way++)
	{
		char want[VIDGFX_ROWS][64];
		int moved = 0;

		gs_walk_open(VIDPLAT_MAC);
		gs_choose(VIDGFX_PERFORMANCE);
		cls.state = ca_active;
		cl.refresh_prepped = true;
		cl.cinematictime = 0;
		if (way == 1)
		{
			gs_item(GS_MFX, true);
			gs_leave();
		}
		else
		{
			T_CHECK(VID_MenuPreviewPress());
		}
		gs_frame();
		T_CHECK(gs_menu != NULL);
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			Q_strlcpy(want[i], Cvar_VariableString(VidRules_GfxRow(i)->cvar), sizeof(want[i]));
		}
		if (way == 2)
		{
			/* the row that the player moves after it stands over it */
			gs_page(GS_TEXTURES);
			T_CHECK(gs_step("anisotropy", -1));
			gs_leave();
			for (int i = 0; i < VidRules_GfxNum(); i++)
			{
				Q_strlcpy(want[i], Cvar_VariableString(VidRules_GfxRow(i)->cvar), sizeof(want[i]));
			}
		}
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			gs_line(true, va("set %s %s\n", VidRules_GfxRow(i)->cvar, atof(want[i]) ? "0" : "1"));
		}
		gs_menu->draw(gs_menu);
		while (gs_menu)
		{
			gs_leave();
		}
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *const cv = VidRules_GfxRow(i)->cvar;

			if (!gs_value(VIDGFX_PERFORMANCE, i))
			{
				continue;	/* the preset leaves it as it is */
			}
			if (atof(gs_saved(cv)) != atof(want[i]) || !strcmp(gs_saved(cv), GS_UNSAVED) || Cvar_ServerWrote(cv))
			{
				t_fail(__FILE__, __LINE__, "way %d, %s: chosen %s, in force %s, saved %s", way, cv, want[i],
					Cvar_VariableString(cv), gs_saved(cv));
			}
			moved++;
		}
		T_CHECK(moved > 5);
		T_EQ_INT(s_nmine, 0);
	}
	cls.state = ca_disconnected;
	cl.refresh_prepped = false;
	gs_video_end();
}

/* no manual names a page or a row that is gone, nor sends the player to a page by a name that it does not have.
   The manual of the configuration may change without a gate, so it is read by hand: the runbook page of the ticket says so. */
TEST(vidpage_the_manual_names_no_page_that_is_gone)
{
	static const char *const manuals[] = { "doc/040_cvarlist.md", "doc/050_commands.md" };
	static const char *const gone[] = { "Video options", "video options", "preset actions", "renderer options", "render options",
		"\"frame generation\"", "\"presentation\" item", "Video menu",
		"\"MetalFX scaler\"" };

	for (size_t m = 0; m < ARRLEN(manuals); m++)
	{
		char *text = gs_manual(manuals[m]);

		T_CHECK(strlen(text) > 10000);
		for (size_t i = 0; i < ARRLEN(gone); i++)
		{
			const char *at = strstr(text, gone[i]);

			if (at)
			{
				t_fail(__FILE__, __LINE__, "%s has %s: ...%.60s", manuals[m], gone[i], at);
			}
		}
		free(text);
	}
	/* the way to the page that upscale_textures names, by the names of its door and its title */
	{
		char *text = gs_manual("doc/050_commands.md");

		gs_video(VIDPLAT_MAC, "15", "4");
		gs_item(GS_TEXTURES, true);
		T_CHECK(strstr(text, va("page \"%s\" of the menu runs it (the video page, \"%s\")", gs_menu->title,
			s_tex_switch.generic.name)) != NULL);
		free(text);
	}
	gs_video_end();
}

/* the manual has each row of these pages by the name that the menu draws */
TEST(vidpage_the_manual_names_its_rows)
{
	static const vidplat_t plats[] = { VIDPLAT_MAC, VIDPLAT_IOS, VIDPLAT_VISIONOS };
	char *text = gs_manual("doc/040_cvarlist.md");
	int rows = 0;

	for (size_t p = 0; p < ARRLEN(plats); p++)
	{
		const menuframework_s *const pages[] = { &s_video_menu, &s_hdr_menu, &s_mfx_menu, &s_adv_menu };

		gs_video(plats[p], "15", "4");
		T_EQ_INT(s_hdr_menu.nitems != 0, plats[p] != VIDPLAT_VISIONOS);
		for (size_t k = 0; k < ARRLEN(pages); k++)
		{
			for (int i = 0; i < pages[k]->nitems; i++)
			{
				const menucommon_s *it = pages[k]->items[i];

				if (it->type != MTYPE_SEPARATOR && !strstr(text, va("\"%s\"", it->name)))
				{
					t_fail(__FILE__, __LINE__, "doc/040_cvarlist.md does not name the row \"%s\"", it->name);
				}
				rows += it->type != MTYPE_SEPARATOR;
			}
		}
		T_CHECK(strstr(text, va("\"%s\"", s_adv_menu.title)) && strstr(text, "\"HDR\"") && strstr(text, "\"MetalFX\""));
	}
	T_CHECK(rows > 50);
	free(text);
	gs_video_end();
}

/* FIX541: "save set" and "load set" of "Video: advanced", with a server's value over every setting that a set holds. The
   player's own values come back over another set that changes them all, and are saved */
TEST(vidpage_save_set_holds_the_own_values_under_a_servers)
{
	const char *names[RTPRESET_MAXROWS];
	char own[RTPRESET_MAXROWS][64], path[MAX_OSPATH], other[2048] = "";
	const int n = VidRules_PresetNum();

	if (!Cmd_Exists("rt_preset"))
	{
		RTPreset_Init();
	}
	RTPreset_SetDir(t_tmpdir());
	gs_walk_open(VIDPLAT_MAC);
	for (int i = 0; i < n; i++)
	{
		const char *def;

		names[i] = VidRules_PresetCvar(i, &def);
		Q_strlcat(other, va("set %s \"0.333\"\n", names[i]), sizeof(other));
		Cvar_Get(names[i], def, CVAR_ARCHIVE);
		gs_set(false, names[i], (i % 2) ? "0.25" : "0.125");
		Q_strlcpy(own[i], Cvar_VariableString(names[i]), sizeof(own[i]));
		gs_set(true, names[i], "0.777");
	}
	gs_item(GS_ADV, true);
	gs_menu->draw(gs_menu);
	Q_strlcpy(s_tune_name.buffer, "gsown", sizeof(s_tune_name.buffer));
	gs_menu->draw(gs_menu);
	gs_item("save set", true);
	gs_frame();
	t_write_file("presets/rt-gsother.cfg", other, strlen(other));
	T_CHECK(RTPreset_Load("gsother"));
	gs_menu->draw(gs_menu);
	gs_item("load set", true);
	gs_frame();
	for (int i = 0; i < n; i++)
	{
		if (strcmp(Cvar_VariableString(names[i]), own[i]) || Cvar_ServerWrote(names[i]) || strcmp(gs_saved(names[i]), own[i]))
		{
			t_fail(__FILE__, __LINE__, "%s: want %s, in force %s, writer %d, saved %s", names[i], own[i],
				Cvar_VariableString(names[i]), Cvar_ServerWrote(names[i]), gs_saved(names[i]));
		}
	}
	while (gs_menu)
	{
		gs_leave();
	}
	snprintf(path, sizeof(path), "%s/presets/rt-gsown.cfg", t_tmpdir());
	remove(path);
	snprintf(path, sizeof(path), "%s/presets/rt-gsother.cfg", t_tmpdir());
	remove(path);
	RTPreset_SetDir(NULL);
	gs_video_end();
}

/*
 * TASK410: the settings optimizer's search is gone. What a player has of it when they update: its settings and the result
 * they kept in config.cfg, and the sets that it saved. The texts are as the last build that had the search wrote them:
 * "fitted" is what a search for the size of the view alone found under Balanced, "before-optimize" what was in force before that run.
 */
#define GS_SEARCHED(scale) "// rt preset: Portmanbeau Quake II 1.0.0, 2026-12-30 15:37\n" \
	"set r_rt_shadows \"1\"\nset r_rt_sun \"1\"\nset r_rt_ao \"1\"\nset r_rt_water \"1\"\nset r_rt_gunshadow \"0\"\n" \
	"set r_rt_sunfloor \"0.5\"\nset r_rt_sunscale \"0.4\"\nset r_rt_ao_range \"128\"\nset r_rt_ao_min \"0.4\"\n" \
	"set r_rt_ao_scale \"0.5\"\nset r_rt_water_reflect \"0.5\"\nset r_rt_water_normal \"0.08\"\n" \
	"set r_rt_sun_angles \"55 45\"\nset r_rt_ao_rays \"2\"\nset r_rt_water_hits \"1\"\nset r_rt_temporal \"0.9\"\n" \
	"set r_rt_flatlight \"0\"\nset r_metalfx \"2\"\nset r_hdr \"0\"\nset r_hdr_peak \"4\"\nset r_metalfx_scale \"" scale "\"\n"

static void
gs_searched_sets(void)
{
	static const char fitted[] = GS_SEARCHED("0.34"), was[] = GS_SEARCHED("0.6667");

	t_write_file("presets/rt-fitted.cfg", fitted, sizeof(fitted) - 1);
	t_write_file("presets/rt-before-optimize.cfg", was, sizeof(was) - 1);
	RTPreset_SetDir(t_tmpdir());
	if (!Cmd_Exists("rt_preset"))
	{
		RTPreset_Init();
	}
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		const char *def, *cv = VidRules_PresetCvar(i, &def);

		Cvar_Get(cv, def, CVAR_ARCHIVE);
	}
}

static void
gs_searched_end(void)
{
	remove(va("%s/presets/rt-fitted.cfg", t_tmpdir()));
	remove(va("%s/presets/rt-before-optimize.cfg", t_tmpdir()));
	RTPreset_SetDir(NULL);
}

/* the row of "Video: advanced" selected with name as the "set name" */
static void
gs_set_named(const char *name, const char *row)
{
	Q_strlcpy(s_tune_name.buffer, name, sizeof(s_tune_name.buffer));
	gs_menu->draw(gs_menu);
	gs_item(row, true);
	gs_frame();
}

/* each value of such a set, scale the one that the two differ in, is in force and saved as the player's */
static void
gs_searched_is(const char *scale)
{
	static const char text[] = GS_SEARCHED("%s");
	char set[sizeof(text) + 16], cv[64], value[64];
	int n = 0;

	snprintf(set, sizeof(set), GS_SEARCHED("%s"), scale);
	for (const char *at = set; (at = strstr(at, "\nset ")) != NULL && sscanf(at, "\nset %63s \"%63[^\"]", cv, value) == 2; at++)
	{
		n++;
		if (strcmp(Cvar_VariableString(cv), value) || strcmp(gs_saved(cv), value))
		{
			t_fail(__FILE__, __LINE__, "%s: want %s, in force %s, saved %s", cv, value, Cvar_VariableString(cv), gs_saved(cv));
		}
	}
	T_EQ_INT(n, VidRules_PresetNum());
}

/* the config.cfg that the search and a kept result left: what is the search's own is in no other line's way */
static const char *const gs_searched_config[][2] = {
	{ "vid_gamma", "1.3" }, { "r_metalfx", "2" }, { "r_metalfx_scale", "0.34" }, { "r_rt_shadows", "1" }, { "r_rt_sun", "1" },
	{ "r_rt_ao", "0" }, { "r_rt_water", "1" }, { "r_presentation", "1" }, { "optimize_demo", "mine.dm2" },
	{ VIDGFX_SPEED_CVAR, GS_SPEED_TEXT }, { VIDGFX_SAVED_CVAR, "preset=1:7:0 r_metalfx=0 r_metalfx_scale=1" },
	{ "crosshair_scale", "2" }
};

static void
GsSearchedStart(void *unused)
{
	gs_open("metal");
	Cvar_Get(VIDGFX_SAVED_CVAR, "", CVAR_ARCHIVE);
	gs_engine_files();
	Optimize_Init();	/* as the client does, after the configuration */
	VID_Restart_f();
	gs_frame();
	for (size_t i = 0; i < ARRLEN(gs_searched_config); i++)
	{
		T_EQ_STR(Cvar_VariableString(gs_searched_config[i][0]), gs_searched_config[i][1]);
		T_EQ_STR(gs_saved(gs_searched_config[i][0]), gs_searched_config[i][1]);
	}
	T_CHECK(cmds_CL_WriteConfiguration());
}

/* the start says the same as without the search's settings, and saves the same but for them; so does the next one, which
   reads what the first one saved */
TEST(update_a_config_of_the_search_loses_nothing_else)
{
	static char said[2][2][16384], saved[2][2][65536];
	char config[4096];

	gs_run_file("autoexec.cfg", "");
	for (int had = 0; had < 2; had++)
	{
		Q_strlcpy(config, had ? "set optimize_rank \"hdr resolution\"\nset optimize_target \"90\"\n" : "", sizeof(config));
		for (size_t i = 0; i < ARRLEN(gs_searched_config); i++)
		{
			Q_strlcat(config, va("set %s \"%s\"\n", gs_searched_config[i][0], gs_searched_config[i][1]), sizeof(config));
			if (had && i == 4)
			{
				Q_strlcat(config, "set optimize_rounds \"20\"\nset optimize_seconds \"600\"\nset optimize_stat \"mean\"\n",
					sizeof(config));
			}
		}
		Q_strlcat(config, had ? "set optimize_warmup \"1\"\n" : "", sizeof(config));
		gs_run_file("config.cfg", config);
		remove(va("%s/gs_run/" T_HOME_FOLDER "/baseq2/config.cfg", t_tmpdir()));
		for (int start = 0; start < 2; start++)
		{
			T_EQ_INT(t_expect_exit(GsSearchedStart, NULL, gs_run_said, sizeof(gs_run_said)), 0);
			Q_strlcpy(said[had][start], gs_run_said, sizeof(said[had][start]));
			Q_strlcpy(saved[had][start], gs_run_saved(), sizeof(saved[had][start]));
		}
	}
	for (int k = 0; k < 4; k++)
	{
		const int start = k / 2, had = k % 2;
		int lines = 0;

		T_EQ_STR(said[1][start], said[0][start]);
		for (const char *at = saved[had][start], *end; (end = strchr(at, '\n')) != NULL; at = end + 1)
		{
			char line[1024];

			Com_sprintf(line, sizeof(line), "%.*s\n", (int)(end - at), at);
			lines++;
			if (!strstr(saved[!had][start], line) &&
				(strncmp(line, "set optimize_", 13) || !strncmp(line, "set optimize_demo ", 18)))
			{
				t_fail(__FILE__, __LINE__, "start %d: only in the file %s the search's settings: %s", start,
					had ? "with" : "without", line);
			}
		}
		T_CHECK(lines > (int)ARRLEN(gs_searched_config));	/* the file is no empty one: these are in it, and more */
	}
	remove(va("%s/gs_run/" T_HOME_FOLDER "/baseq2/config.cfg", t_tmpdir()));
}

/* a set that the search saved loads, and is compared with what is in force, from the rows of "Video: advanced" */
TEST(update_a_set_of_the_search_loads_and_compares)
{
	gs_walk_open(VIDPLAT_MAC);
	gs_searched_sets();
	gs_item(GS_ADV, true);
	gs_set_named("fitted", "load set");
	gs_searched_is("0.34");

	gs_set_named("before-optimize", "set as B");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	gs_line(false, "rt_ab\n");
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "B: preset before-optimize|r_rt_shadows=1;") == Cvar_VariableString("r_rt_ab"));
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_metalfx_scale=0.6667;") != NULL);
	gs_searched_is("0.34");	/* B is only shown */
	gs_line(false, "rt_ab\n");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");

	gs_set_named("before-optimize", "load set");	/* what undid a kept result */
	gs_searched_is("0.6667");
	gs_line(false, "rt_ab stock\n");
	while (gs_menu)
	{
		gs_leave();
	}
	gs_searched_end();
	gs_video_end();
}

/* a kept result over a preset is in force still after a start, and "go back to" has the preset, then the player's own */
TEST(update_a_result_in_force_stays_and_goes_back)
{
	gs_custom(0);
	gs_leave();
	gs_searched_sets();
	gs_pick(VIDGFX_BALANCED);
	gs_in_force(VIDGFX_BALANCED);
	T_CHECK(RTPreset_Load("fitted"));	/* the values that "keep the result" wrote, and as the player's */
	gs_restart();
	gs_searched_is("0.34");
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_list.curvalue, VIDGFX_CUSTOM);
	T_EQ_STR(s_gfx_list.generic.statusbar, "Balanced but for: MetalFX");
	gs_leave();
	gs_searched_is("0.34");	/* the page changes nothing */

	T_CHECK(!(gs_back()->flags & QMF_GRAYED));
	T_EQ_INT(s_gfx_back, VIDGFX_BALANCED);
	gs_item("go back to", true);
	gs_in_force(VIDGFX_BALANCED);
	T_CHECK(!(gs_back()->flags & QMF_GRAYED));
	T_EQ_INT(s_gfx_back, VIDGFX_CUSTOM);
	gs_item("go back to", true);
	T_EQ_STR(gs_saved("r_metalfx_scale"), "0.9");
	T_EQ_STR(gs_saved("r_rt_sun"), "0");
	gs_force_off();
	gs_searched_end();
	gs_custom_end();
}

/* TASK389, held by FIX541: a server's line that closes the page takes nothing back: it would choose the moment. The value
   stays the server's, and the player's own one stays under it, on each row that one could move */
TEST(vidpage_a_servers_line_that_closes_it_takes_nothing_back)
{
	gs_commands();
	for (size_t r = 0; r < ARRLEN(gs_page_rows); r++)
	{
		const char *const cv = gs_page_rows[r].cvar;
		const int fails = t_failures();
		char old[64], chosen[64];

		gs_page_row_open(r);
		gs_page(gs_page_rows[r].page);
		Q_strlcpy(old, gs_saved(cv), sizeof(old));
		T_CHECK(gs_step(gs_page_rows[r].item, 1) || gs_step(gs_page_rows[r].item, -1));
		Q_strlcpy(chosen, gs_saved(cv), sizeof(chosen));
		T_CHECK(strcmp(chosen, old) != 0);
		gs_line(true, va("set %s %s\n", cv, old));
		for (int i = 0; gs_menu && i < 4; i++)
		{
			gs_line(true, "t_gs_close\n");
		}
		T_CHECK(gs_menu == NULL);
		T_EQ_STR(Cvar_VariableString(cv), old);
		T_CHECK(Cvar_ServerWrote(cv));
		T_EQ_STR(Cvar_ServerReplaced(cv), chosen);
		gs_line(false, va("set %s 9\nset %s %s\n", cv, cv, old));
		if (t_failures() != fails)
		{
			printf("  \"%s\" (%s)\n", gs_page_rows[r].item, cv);
		}
	}
	gs_video_end();
}

/* held by FIX541: the renderer started since "ray tracing..." wrote the switches, so they are the player's own as they are,
   and "all light" keeps those and not the ones of before the row */
TEST(vidapply_a_restart_forgets_what_the_row_wrote)
{
	for (int restart = 0; restart < 2; restart++)
	{
		gs_with_switches(1 << 1);
		gs_light(VIDLIGHT_OFF);
		T_EQ_INT(gs_switch_bits(), 0);
		if (restart)
		{
			VID_Restart_f();
			gs_frame();
		}
		gs_light(VIDLIGHT_ALL);
		T_EQ_INT(gs_switch_bits(), restart ? 0 : 1 << 1);
		gs_leave();
	}
	gs_custom_end();
}

/* held by FIX541: a page is placed anew where only the rectangle that it lies in changed, as the panel beside the view
   comes, moves and goes, and not where nothing did */
static int gs_layouts;

static void
gs_layout(menuframework_s *menu)
{
	gs_layouts++;
	Menu_LayoutColumns(menu);
}

TEST(menu_follows_a_frame_that_changed_alone)
{
	const menupreview_t kept = menu_preview;
	const int w = viddef.width, h = viddef.height;
	menuframework_s m = { 0 };
	menuaction_s row = { { 0 } };
	int x, y;

	stub_client_cvars();
	viddef.width = GS_W;
	viddef.height = GS_H;
	row.generic.type = MTYPE_ACTION;
	row.generic.name = "row";
	m.preview = true;
	m.layout = gs_layout;
	Menu_AddItem(&m, &row);
	menu_preview.on = 0;
	Menu_Layout(&m);
	x = m.x;
	y = m.y;
	gs_layouts = 0;
	Menu_FollowWindow(&m);
	T_EQ_INT(gs_layouts, 0);

	menu_preview.on = 1;
	menu_preview.rows = (menurect_t){ 0, 0, GS_W / 2, GS_H };
	Menu_FollowWindow(&m);
	T_EQ_INT(gs_layouts, 1);
	T_EQ_INT(x - m.x, GS_W / 4);
	T_EQ_INT(m.y, y);
	Menu_FollowWindow(&m);
	T_EQ_INT(gs_layouts, 1);

	menu_preview.rows.x = 40;	/* the safe area of a device that was turned half round */
	Menu_FollowWindow(&m);
	T_EQ_INT(gs_layouts, 2);
	T_EQ_INT(x - m.x, GS_W / 4 - 40);

	menu_preview.on = 0;
	Menu_FollowWindow(&m);
	T_EQ_INT(gs_layouts, 3);
	T_EQ_INT(m.x, x);
	menu_preview = kept;
	viddef.width = w;
	viddef.height = h;
}

/* FIX541: one rule says whether a value is the preset's. A number with letters after it is not, so the page says Custom, and
   the preset chosen again writes its own number: on each row that a preset writes, for each preset */
TEST(gfx_a_number_with_letters_is_written_over)
{
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *const cv = VidRules_GfxRow(i)->cvar;
			const int fails = t_failures();
			char want[32];

			gs_custom(0);
			gs_choose(p);
			gs_leave();
			M_Menu_Video_f();
			T_EQ_INT(s_gfx_opened, p);
			if (!gs_value(p, i) || (p == VIDGFX_QUALITY && !strcmp(cv, "r_hdr")))	/* HDR: this display shows none */
			{
				gs_leave();
				gs_custom_end();
				continue;	/* the preset leaves the row alone */
			}
			Q_strlcpy(want, Cvar_VariableString(cv), sizeof(want));
			gs_leave();
			gs_set(false, cv, va("%sx", want));
			M_Menu_Video_f();
			T_EQ_INT(s_gfx_opened, VIDGFX_CUSTOM);
			gs_choose(p);
			gs_leave();
			T_EQ_STR(Cvar_VariableString(cv), want);
			T_EQ_STR(gs_saved(cv), want);
			M_Menu_Video_f();
			T_EQ_INT(s_gfx_opened, p);
			gs_leave();
			if (t_failures() != fails)
			{
				printf("  preset %d, %s\n", p, cv);
			}
			gs_custom_end();
		}
	}
}

/* FIX544: a preset chosen while "optimize speed" has lent the presets' settings its own values. The player's own ones here,
   each unlike the measurement's, and a server's over them */
static const char *const gs_loan[VIDGFX_ROWS][2] = { { "2", "1" }, { "1", "0" }, { "0.9", "0.3" }, { "2", "0" }, { "4", "8" },
	{ "0", "1" }, { "0", "1" }, { "1", "0" }, { "0", "1" }, { "0", "1" }, { "0", "1" }, { "0", "1" }, { "1", "0" } };

/* those are in force, and the measurement runs */
static void
gs_measure(int servers)
{
	gs_custom(0);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cv = VidRules_GfxRow(i)->cvar;

		gs_set(false, cv, gs_loan[i][0]);
		if (servers)
		{
			gs_set(true, cv, gs_loan[i][1]);
		}
	}
	gs_restart();	/* the renderer runs them */
	gs_leave();
	gs_commands();
	Cmd_AddCommand("vid_preset", VID_Preset_f);
	Cmd_AddCommand("vid_restart", VID_Restart_f);
	Optimize_Init();
	Optimize_SetHooks(gs_play, gs_there);
	gs_line(false, "optimize speed\n");
	T_EQ_INT(Optimize_Running(), 1);
}

static void
gs_measured(void)
{
	Optimize_StopSpeed();
	gs_frame();
	gs_frame();
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_INT(Cvar_FindVar("r_presentation")->modified, 0);	/* the renderer has started with what is in force */
}

static void
gs_measure_end(void)
{
	Optimize_SetHooks(NULL, NULL);
	Cmd_RemoveCommand("vid_preset");
	Cmd_RemoveCommand("vid_restart");
	gs_custom_end();
}

/* each row has the player's own value, in force and saved */
static void
gs_own_again(void)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cv = VidRules_GfxRow(i)->cvar;
		const int fails = t_failures();

		T_EQ_STR(Cvar_VariableString(cv), gs_loan[i][0]);
		T_EQ_STR(gs_saved(cv), gs_loan[i][0]);
		if (t_failures() != fails)
		{
			printf("  %s\n", cv);
		}
	}
}

/* preset p's row is what config.cfg would get now, whatever is lent */
static void
gs_in_force_saved(int p)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		if (gs_value(p, i))
		{
			T_EQ_STR(gs_saved(VidRules_GfxRow(i)->cvar), gs_value(p, i));
		}
	}
}

/* way 0: vid_preset; 1: the video page, by keys; 2: the same, and a page opened from it, which writes the preset first */
TEST(gfxloan_a_preset_while_the_speed_is_measured)
{
	for (int n = 0; n < VIDGFX_COUNT * 3 * 2; n++)
	{
		const int p = n % VIDGFX_COUNT, way = n / VIDGFX_COUNT % 3, servers = n / (VIDGFX_COUNT * 3);
		const int fails = t_failures();
		char lent[16];

		gs_measure(servers);
		Q_strlcpy(lent, Cvar_VariableString("r_metalfx_scale"), sizeof(lent));
		if (way)
		{
			M_Menu_Video_f();
			gs_choose(p);
			if (way == 2)
			{
				gs_item(GS_MFX, true);
				gs_line(false, "t_gs_close\n");
			}
			gs_force_off();
		}
		else
		{
			gs_line(false, va("vid_preset %s\n", VidRules_GfxName(p)));
		}
		T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), lent);	/* the measurement's still */
		gs_in_force_saved(p);
		gs_frame();
		gs_measured();
		gs_in_force(p);
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_opened, p);
		gs_item("go back to", true);
		gs_leave();
		gs_frame();
		gs_own_again();
		if (t_failures() != fails)
		{
			printf("  preset %d, way %d, servers %d\n", p, way, servers);
		}
		gs_measure_end();
	}
}

/* the measurement's own values are a preset's look: that one is written all the same where the player's are others */
TEST(gfxloan_the_preset_that_is_measured_is_chosen)
{
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		gs_measure(0);
		Optimize_StopSpeed();
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			gs_set(false, VidRules_GfxRow(i)->cvar, gs_value(p, i) ? gs_value(p, i) : "0");
		}
		gs_set(false, "r_anisotropic", "4");
		gs_restart();
		gs_line(false, "optimize speed\n");
		T_EQ_INT(Optimize_Running(), 1);
		gs_line(false, va("vid_preset %s\n", VidRules_GfxName(p)));
		gs_frame();
		gs_measured();
		gs_in_force(p);
		gs_measure_end();
	}
}

/* another library runs after its restart: each setting is as before the preset, with its writer, once the measurement ends */
TEST(gfxloan_a_preset_that_another_library_runs_after_is_put_back)
{
	for (int servers = 0; servers < 2; servers++)
	{
		gs_measure(servers);
		gs_line(false, "vid_preset balanced\n");
		gs_named = "metal";
		gs_fails_with = "r_md5";
		gs_frame();
		gs_measured();
		T_EQ_STR(Cvar_VariableString(VIDGFX_SAVED_CVAR), "");
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *cv = VidRules_GfxRow(i)->cvar;

			T_EQ_STR(Cvar_VariableString(cv), gs_loan[i][servers]);
			T_EQ_INT(Cvar_ServerWrote(cv), servers ? TEXT_SERVER : TEXT_PLAYER);
			T_EQ_STR(Cvar_OwnString(cv), gs_loan[i][0]);
		}
		gs_measure_end();
	}
}

/* the same, but the preset waits for that restart as the measurement begins, over a server's values */
TEST(gfxloan_a_preset_from_before_the_measurement_fails_in_it)
{
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		gs_measure(1);
		gs_measured();
		gs_line(false, va("vid_preset %s\noptimize speed\n", VidRules_GfxName(p)));
		T_EQ_INT(Optimize_Running(), 1);
		gs_named = "metal";
		gs_fails_with = "vid_renderer";	/* whatever the preset writes */
		gs_frame();
		gs_measured();
		T_EQ_STR(vid_loaded_renderer, "mylib2");
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *cv = VidRules_GfxRow(i)->cvar;

			T_EQ_STR(Cvar_VariableString(cv), gs_loan[i][1]);
			T_EQ_INT(Cvar_ServerWrote(cv), TEXT_SERVER);
			T_EQ_STR(Cvar_OwnString(cv), gs_loan[i][0]);
		}
		gs_measure_end();
	}
}

/* a row moved over a server's 8, and the page left while the speed is measured: what is in force stays till the end, then
   the moved one. way 0: moved meanwhile, left by a key; 1: left in a line; 2: moved to 2 before it, and 8 is written again */
TEST(gfxloan_a_moved_row_is_left_while_the_speed_is_measured)
{
	for (int way = 0; way < 3; way++)
	{
		const char *own = (way == 2) ? "2" : "4", *lent = "16";

		gs_measure(1);
		if (way == 2)
		{
			gs_measured();
		}
		M_Menu_Video_f();
		gs_aniso_step(-1);
		if (way == 2)
		{
			gs_aniso_step(-1);
			gs_set(true, "r_anisotropic", "8");
			gs_line(false, "optimize speed\n");
			T_EQ_INT(Optimize_Running(), 1);
		}
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), lent);
		if (way == 1)
		{
			gs_line(false, "t_gs_close\n");
		}
		else
		{
			gs_leave();
		}
		T_CHECK(gs_menu != &s_video_menu);
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), lent);
		gs_measured();
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), own);
		T_EQ_STR(gs_saved("r_anisotropic"), own);
		gs_measure_end();
	}
}

/* a server's line ends it with another r_presentation: a restart only where the renderer runs another than comes back */
TEST(gfxloan_the_end_restarts_for_what_the_renderer_runs)
{
	for (int lent = 0; lent < 2; lent++)
	{
		int restarts;

		gs_measure(0);
		gs_measured();
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *value = gs_value(VIDGFX_PERFORMANCE, i);

			gs_set(false, VidRules_GfxRow(i)->cvar, value ? value : "0");
		}
		gs_set(false, "r_presentation", lent ? "1" : "0");
		gs_restart();
		gs_line(false, lent ? "optimize speed\nvid_preset performance\n" : "optimize speed\n");
		gs_frame();	/* the preset's own restart, with what is lent */
		restarts = gs_restarts;
		T_EQ_INT(Optimize_Running(), 1);
		gs_line(true, lent ? "set r_presentation 0\n" : "set r_presentation 2\n");
		gs_frame();
		gs_frame();
		T_EQ_INT(Optimize_Running(), 0);
		T_EQ_STR(Cvar_VariableString("r_presentation"), "0");
		T_EQ_INT(gs_restarts - restarts, lent);
		gs_measure_end();
	}
}

/* FIX548: each setting that the measurement lends, by its own table, chosen meanwhile: the player's at the end, and saved.
   way 0: another value; 1: the one that is lent, which is another than the player had */
TEST(gfxloan_every_lent_setting_keeps_the_players_choice)
{
	static struct { char old[64], want[64]; int flags; } was[256];

	for (int way = 0; way < 2; way++)
	{
		const char *cv, *value;
		int n = 0, all = 0;

		gs_measure(0);
		gs_measured();
		for (int i = 0; (cv = Optimize_SpeedCvar(i, &value)); i++)
		{
			cvar_t *v = Cvar_Get(cv, "0", 0);

			T_REQUIRE(i < (int)ARRLEN(was));
			all++;
			Q_strlcpy(was[i].old, v->string, sizeof(was[i].old));
			was[i].flags = v->flags;
			v->flags |= CVAR_ARCHIVE;
			Cvar_SetByPlayer(cv, "5");
		}
		gs_restart();
		gs_line(false, "optimize speed\n");
		T_EQ_INT(Optimize_Running(), 1);
		for (int i = 0; (cv = Optimize_SpeedCvar(i, &value)); i++)
		{
			char lent[64];

			Q_strlcpy(lent, Cvar_VariableString(cv), sizeof(lent));
			Q_strlcpy(was[i].want, !value ? "5" : way ? lent : "7", sizeof(was[i].want));
			if (value)
			{
				T_CHECK(strcmp(lent, "5") != 0);
				Cvar_SetByPlayer(cv, was[i].want);
				T_EQ_STR(Cvar_VariableString(cv), lent);
				T_EQ_STR(gs_saved(cv), was[i].want);
				n++;
			}
		}
		T_CHECK(n > 80);
		gs_measured();
		for (int i = 0; (cv = Optimize_SpeedCvar(i, &value)); i++)
		{
			const char *const want = was[i].want;

			if (strcmp(Cvar_VariableString(cv), want) || strcmp(gs_saved(cv), want))
			{
				t_fail(__FILE__, __LINE__, "way %d, %s: chosen %s, in force %s, saved %s", way, cv, want, Cvar_VariableString(cv),
					gs_saved(cv));
			}
		}
		for (int i = all - 1; i >= 0; i--)	/* backwards: the table names some twice */
		{
			cv = Optimize_SpeedCvar(i, &value);
			Cvar_SetByPlayer(cv, was[i].old);
			Cvar_FindVar(cv)->flags = was[i].flags;
		}
		gs_measure_end();
	}
}

/* what item i of the page on top shows */
static const char *
gs_shows(int i)
{
	const menucommon_s *it = gs_menu->items[i];

	return (it->type == MTYPE_SLIDER) ? va("%g", Slider_Value((const menuslider_s *)it)) :
		((const menulist_s *)it)->itemnames[((const menulist_s *)it)->curvalue];
}

/* item i of page p one step before, and two steps after, "optimize speed" where measure is set; all that the row showed, what
   every setting holds at the end and what config.cfg has then, in one text. servers: a server's value lies over the first step.
   false: it is no row that moves. lent: how many of the lent settings it changed */
static qboolean
gs_twin(const gs_path_t *p, int i, int dir, qboolean servers, qboolean measure, char *text, size_t size, int *lent)
{
	const char *cv, *value;

	gs_walk_open(VIDPLAT_MAC);
	gs_walk_to(p);
	if (i >= gs_menu->nitems || gs_no_row(gs_menu->items[i]) || (((menucommon_s *)gs_menu->items[i])->flags & QMF_GRAYED) ||
		(((menucommon_s *)gs_menu->items[i])->type != MTYPE_SLIDER && ((menucommon_s *)gs_menu->items[i])->type != MTYPE_SPINCONTROL))
	{
		return false;
	}
	gs_menu->cursor = i;
	Menu_SlideItem(gs_menu, dir);
	while (gs_menu)
	{
		gs_leave();
	}
	for (int k = 0; servers && k < gs_nwere; k++)
	{
		if (strcmp(Cvar_VariableString(gs_were[k].name), gs_were[k].value))
		{
			gs_line(true, va("set %s \"%s\"\n", gs_were[k].name, gs_were[k].value));
		}
	}
	gs_restart();
	if (measure)
	{
		gs_line(false, "optimize speed\n");
		T_EQ_INT(Optimize_Running(), 1);
	}
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
	gs_walk_to(p);
	text[0] = '\0';
	for (int k = 0; k < 3; k++)
	{
		gs_menu->cursor = i;
		if (k)
		{
			Menu_SlideItem(gs_menu, dir);
		}
		Q_strlcat(text, va("shows %s, ", gs_shows(i)), size);
		gs_frame();
		gs_menu->draw(gs_menu);
		Q_strlcat(text, va("then %s\n", gs_shows(i)), size);
	}
	T_EQ_INT(Optimize_Running(), measure);
	while (gs_menu)
	{
		gs_leave();
	}
	if (measure)
	{
		gs_measured();
	}
	*lent = 0;
	for (int k = 0; k < gs_nwere; k++)
	{
		if (strncmp(gs_were[k].name, "metal_presented", 15) && strncmp(gs_were[k].name, "optimize_", 9))
		{
			Q_strlcat(text, va("%s %s %d\n", gs_were[k].name, Cvar_VariableString(gs_were[k].name),
				Cvar_ServerWrote(gs_were[k].name)), size);
		}
	}
	for (int k = 0; (cv = Optimize_SpeedCvar(k, &value)); k++)
	{
		for (int j = 0; value && j < gs_nwere; j++)
		{
			*lent += !strcmp(gs_were[j].name, cv) && strcmp(Cvar_VariableString(cv), gs_were[j].value);
		}
	}
	gs_write();
	Q_strlcat(text, gs_buf, size);
	return true;
}

/* FIX548: every row of the video pages, moved twice while the speed is measured, shows, leaves and saves what it does with no
   measurement */
TEST(gfxloan_every_row_moves_as_with_no_measurement)
{
	static char plain[131072], measured[131072];
	static gs_path_t pages[16];
	int rows = 0, num;

	gs_measure(0);
	gs_measured();
	num = gs_walk_pages(VIDPLAT_MAC, pages);
	for (int n = 0; n < num * 4; n++)
	{
		const int dir = (n & 1) ? 1 : -1, servers = (n >> 1) & 1;

		for (int i = 0; i < 40; i++)
		{
			int lent;

			if (!gs_twin(&pages[n / 4], i, dir, servers, false, plain, sizeof(plain), &lent) || !lent)
			{
				continue;
			}
			gs_twin(&pages[n / 4], i, dir, servers, true, measured, sizeof(measured), &lent);
			rows++;
			if (strcmp(plain, measured))
			{
				const char *a = plain, *b = measured;

				while (*a == *b)
				{
					a++;
					b++;
				}
				while (a > plain && a[-1] != '\n')
				{
					a--;
					b--;
				}
				t_fail(__FILE__, __LINE__, "\"%s\", item %d, %d, servers %d: \"%.*s\", and in a measurement \"%.*s\"", pages[n / 4].title, i,
					dir, servers, (int)strcspn(a, "\n"), a, (int)strcspn(b, "\n"), b);
			}
		}
	}
	printf("  %d rows moved\n", rows);
	T_CHECK(rows > 80);
	gs_video_end();
	gs_measure_end();
}

/* a row and a preset in one measurement: the later one counts for the row's setting */
TEST(gfxloan_the_later_of_a_row_and_a_preset_counts)
{
	for (int n = 0; n < VIDGFX_COUNT * 2; n++)
	{
		const int p = n / 2, i = gs_row("r_anisotropic");
		char want[16];

		gs_measure(0);
		if (n & 1)
		{
			gs_line(false, va("vid_preset %s\n", VidRules_GfxName(p)));
		}
		M_Menu_Video_f();
		gs_aniso_step(-1);
		Q_strlcpy(want, gs_saved("r_anisotropic"), sizeof(want));
		if (!(n & 1))
		{
			T_EQ_STR(want, "2");
			Q_strlcpy(want, gs_value(p, i), sizeof(want));
			gs_choose(p);
		}
		gs_leave();
		gs_measured();
		T_EQ_STR(Cvar_VariableString("r_anisotropic"), want);
		T_EQ_STR(gs_saved("r_anisotropic"), want);
		T_CHECK(!(n & 1) == !strcmp(want, gs_value(p, i)));
		T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), gs_value(p, gs_row("r_metalfx_scale")));
		gs_measure_end();
	}
}

/* what the page says in a measurement goes by what waits: an older build's r_presentation 1 is lent as it is, and a preset
   put the 0 under it, whose restart is over */
TEST(gfxloan_the_words_go_by_what_waits)
{
	gs_measure(0);
	gs_measured();
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *value = gs_value(VIDGFX_PERFORMANCE, i);

		gs_set(false, VidRules_GfxRow(i)->cvar, value ? value : "0");
	}
	gs_set(false, "r_presentation", "1");
	gs_restart();
	gs_line(false, "optimize speed\nvid_preset performance\n");
	gs_frame();
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_STR(Cvar_VariableString("r_presentation"), "1");
	M_Menu_Video_f();
	gs_choose(VIDGFX_BALANCED);
	T_CHECK(strstr(GfxNote(VIDGFX_BALANCED), "restart") == NULL);	/* GfxRestarts */
	gs_choose(VIDGFX_PERFORMANCE);
	gs_menu->draw(gs_menu);
	T_EQ_INT(s_gfx_back, VIDGFX_CUSTOM);
	T_CHECK(GfxActs(&s_gfx_restore.generic));	/* the own 1 comes back */
	gs_measured();
	gs_measure_end();
}

/* a server's other spelling of a preset's switch is the player's again as the page is left, also where the presentation that
   is lent would decide that switch (GfxReclaim) */
TEST(gfxloan_a_respelled_switch_is_taken_back)
{
	gs_measure(0);
	gs_measured();
	gs_line(false, "vid_preset quality\n");
	gs_frame();
	gs_line(true, "set r_rt_ao 1.0\n");
	gs_set(false, "r_presentation", "2");
	gs_set(false, "r_presentation", "0");	/* written since the start: "1" is lent */
	gs_line(false, "optimize speed\n");
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_STR(Cvar_VariableString("r_presentation"), "1");
	M_Menu_Video_f();
	T_EQ_INT(s_gfx_found, VIDGFX_QUALITY);
	GfxReclaim();
	gs_measured();
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");
	T_EQ_INT(Cvar_ServerWrote("r_rt_ao"), TEXT_PLAYER);
	gs_measure_end();
}

/* a mix of effects of the player's own stays a step of "ray tracing...", and comes back whole, though all are on in the look
   that is measured */
TEST(gfxloan_some_effects_come_back)
{
	gs_measure(0);
	gs_measured();
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		gs_set(false, VidRules_RTControl(i)->cvar, i ? "0" : "1");
	}
	gs_set(false, "r_presentation", "0");
	gs_restart();
	s_light_mix = 0;
	gs_line(false, "optimize speed\n");
	M_Menu_Video_f();
	gs_light(VIDLIGHT_EFFECTS);
	gs_light(VIDLIGHT_SOME);
	gs_leave();
	gs_measured();
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		T_EQ_STR(Cvar_VariableString(VidRules_RTControl(i)->cvar), i ? "0" : "1");
	}
	gs_measure_end();
}

/* FIX549 (AR-1 of the review of 2026-12-27): a line that counts from a value, a key's say, typed twice, saves in a measurement
   what it does with none. The value it starts from is the player's or a server's; the last row's setting is not lent */
TEST(gfxloan_a_line_that_counts_starts_from_what_comes_back)
{
	static const struct { const char *cvar, *from, *line, *once, *twice; } rows[] = {
		{ "viewsize", "60", "dec viewsize 10\n", "50.000000", "40.000000" },
		{ "viewsize", "60", "inc viewsize 10\n", "70.000000", "80.000000" },
		{ "viewsize", "60", "sizeup\n", "70", "80" },
		{ "viewsize", "60", "sizedown\n", "50", "40" },
		{ "cl_gun", "1", "inc cl_gun\n", "2.000000", "3.000000" },
		{ "r_vsync", "1", "toggle r_vsync\n", "0", "1" },
		{ "hand", "1", "toggle hand 0 1 2\n", "2", "0" },
		{ "gl_texturemode", "GL_NEAREST", "inc gl_texturemode\n", "GL_NEAREST", "GL_NEAREST" },
		{ "t_gs_free", "5", "inc t_gs_free 2\n", "7.000000", "9.000000" },
	};

	for (int n = 0; n < (int)ARRLEN(rows) * 4; n++)
	{
		const char *cv = rows[n / 4].cvar, *from = rows[n / 4].from;
		const int servers = n & 1, measure = (n >> 1) & 1, fails = t_failures();
		const qboolean steps = strcmp(from, rows[n / 4].once) != 0;
		char old[64], lent[64];
		cvar_t *v;
		int flags;

		gs_measure(0);
		gs_measured();
		v = Cvar_Get(cv, "0", 0);
		flags = v->flags;
		v->flags |= CVAR_ARCHIVE;
		Q_strlcpy(old, v->string, sizeof(old));
		gs_set(false, cv, "33");	/* the own one under a server's */
		gs_set(servers, cv, from);
		if (measure)
		{
			gs_line(false, "optimize speed\n");
			T_EQ_INT(Optimize_Running(), 1);
		}
		Q_strlcpy(lent, v->string, sizeof(lent));
		T_EQ_INT(strcmp(lent, from) != 0, measure && strcmp(cv, "t_gs_free"));
		for (int k = 0; k < 2; k++)
		{
			const char *want = k ? rows[n / 4].twice : rows[n / 4].once;

			gs_line(false, rows[n / 4].line);
			T_EQ_STR(Cvar_AfterLoan(cv, NULL, NULL), want);
			T_EQ_STR(v->string, strcmp(lent, from) ? lent : want);
			if (steps || !servers)
			{
				T_EQ_STR(gs_saved(cv), want);
			}
		}
		if (measure)
		{
			gs_measured();
		}
		T_EQ_STR(v->string, rows[n / 4].twice);
		T_EQ_INT(Cvar_ServerWrote(cv), (servers && !steps) ? TEXT_SERVER : TEXT_PLAYER);
		if (t_failures() != fails)
		{
			printf("  %s of %s, servers %d, measure %d\n", rows[n / 4].line, from, servers, measure);
		}
		Cvar_SetByPlayer(cv, old);
		v->flags = flags;
		gs_measure_end();
	}
}

/* and a server's line changes what is in force alone, twice the same: the player's value stays, and stays the player's */
TEST(gfxloan_a_servers_line_that_counts_leaves_the_players)
{
	static const char *const rows[][2] = {
		{ "dec viewsize 10\n", "50.000000" }, { "toggle viewsize 60 70\n", "70" }, { "sizeup\n", "70" },
	};
	int whose;

	gs_measure(0);
	gs_line(false, "set viewsize 60\n");	/* waits */
	for (int n = 0; n < (int)ARRLEN(rows) * 2; n++)
	{
		gs_line(true, rows[n / 2][0]);
		T_EQ_STR(Cvar_VariableString("viewsize"), rows[n / 2][1]);
		T_EQ_STR(Cvar_AfterLoan("viewsize", &whose, NULL), "60");
		T_EQ_INT(whose, TEXT_PLAYER);
		T_EQ_STR(gs_saved("viewsize"), "60");
	}
	gs_measured();
	T_EQ_STR(Cvar_VariableString("viewsize"), "60");
	T_EQ_INT(Cvar_ServerWrote("viewsize"), TEXT_PLAYER);
	gs_measure_end();
}

/* AR-4: a slider says of its step whose the value was that comes back, not whose the lent one is */
TEST(gfxloan_a_slider_knows_a_servers_value_under_the_loan)
{
	menuslider_s s = { .cvar = "r_anisotropic", .minvalue = 1, .maxvalue = 16, .slidestep = 1 };

	gs_measure(1);
	T_CHECK(Slider_DoSlide(&s, -1));
	T_EQ_INT(s.by_server, 1);
	T_EQ_STR(gs_saved("r_anisotropic"), "7");
	T_CHECK(Slider_DoSlide(&s, -1));
	T_EQ_INT(s.by_server, 0);	/* the first step made it the player's */
	T_EQ_STR(gs_saved("r_anisotropic"), "6");
	gs_measured();
	gs_measure_end();
}

/*
 * TASK411: the real menu and the real measurement together. The preset in
 * use gets another look by what was timed, "go back to" brings the one
 * before back, once, and config.cfg has the player's settings at any time.
 */
extern int cl_serverdata_count;
static long long gs_us;

static long long
gs_clock(void)
{
	return gs_us;
}

static void
gs_plays_round(const char *demo)
{
	gs_plays++;
	cl_serverdata_count++;
}

/* preset p is chosen, over the settings gs_loan of the player's own, on an M6 that was not timed yet; VIDGFX_CUSTOM: none is */
static void
gs_use(int p)
{
	gs_custom(0);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		gs_set(false, VidRules_GfxRow(i)->cvar, gs_loan[i][0]);
	}
	gs_restart();
	gs_leave();
	gs_commands();
	Cmd_AddCommand("vid_preset", VID_Preset_f);
	Cmd_AddCommand("vid_restart", VID_Restart_f);
	Cvar_Set(VIDGFX_SPEED_CVAR, "");
	Optimize_Init();
	Optimize_SetHooks(gs_plays_round, gs_there);
	Optimize_SetClock(gs_clock);
	Optimize_SetPreset(VID_MenuGfxInUse, VID_MenuGfxChange);
	s_gfx_was.on = false;
	if (p != VIDGFX_CUSTOM)
	{
		gs_line(false, va("vid_preset %s\n", VidRules_GfxName(p)));
		gs_frame();
		T_EQ_INT(gs_now(), p);
	}
	gs_restarts = gs_plays = 0;
}

static void
gs_used(void)
{
	Optimize_StopSpeed();
	gs_frame();
	gs_frame();
	Optimize_SetClock(NULL);
	Optimize_SetPreset(NULL, NULL);
	Cvar_Set(VIDGFX_SPEED_CVAR, GS_SPEED_TEXT);
	s_gfx_was.on = false;
	gs_measure_end();
}

/* the demo goes on, on a device of that speed by the table's times, until so many rounds are over; TO_THE_END: all of them */
#define TO_THE_END 1000
static void
gs_rounds(float speed, int rounds)
{
	const int until = gs_plays + rounds;
	unsigned long n = 0;
	double all = 0;

	for (int guard = 0; Optimize_Running() && gs_plays < until && guard < 20000; guard++)
	{
		const float pres = Cvar_VariableValue("r_presentation"), scale = Cvar_VariableValue("r_metalfx_scale");
		int look = 0;

		gs_us += 35000;
		gs_frame();
		while (VidRules_GfxLook(look) && ((atoi(VidRules_GfxLook(look)->presentation) == 3) != (pres == 3) ||
			(float)atof(VidRules_GfxLook(look)->scale) != scale))
		{
			look++;
		}
		if (Optimize_Running() && VidRules_GfxLook(look))
		{
			Cvar_Set("metal_gpu_busy", va("%lu %.3f", n, all));
			Optimize_FrameAt(gs_us);
			n++;
			all += VidRules_GfxTime(look, speed, viddef.width, viddef.height, Cvar_VariableValue("r_hdr") == 1);
		}
	}
}

/* the page, with the settings in force on it, and where "go back to" goes */
static void
gs_back_is(int back, const char *line)
{
	M_Menu_Video_f();
	gs_menu->draw(gs_menu);
	T_EQ_INT(s_gfx_back, back);
	T_EQ_STR(gs_item("go back to", false)->statusbar, line);
}

#define GS_BACK_LOOK "its look from before the measurement"
#define GS_BACK_OWN "your values from before the preset"

/* at 5120x2880: a device slower than the row of its chip, whose Quality is too slow at full size and holds at 3/4; and one that
   is four times as fast, which has 26 ms for Ray traced at 1/2 */
#define GS_SLOWER 0.8f
#define GS_FASTER 4.0f

/* the word of the preset in the save says that it has HDR */
static int
gs_word_hdr(void)
{
	int look, hdr;

	T_EQ_INT(VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), &look, &hdr), VIDGFX_QUALITY);
	return hdr;
}

/* the acceptance lines: the preset in use changes to a look that was timed and holds, and "go back to" undoes it, once; the next
   press is the player's own settings. fast: a better look, for which the renderer runs another light. hdr: on a display that
   shows it, where Quality turns it on, is timed with it and keeps it there and back */
TEST(gfxtimed_the_preset_in_use_and_back)
{
	static const struct { int to; const char *scale; } want[2][2] = { { { 5, "0.75" }, { 3, "0.5" } },
		{ { 6, "0.6667" }, { 3, "0.5" } } };

	for (int n = 0; n < 4; n++)
	{
		const int fast = n % 2, hdr = n / 2, fails = t_failures();
		const char *scale = want[hdr][fast].scale;
		char before[512], own[512];
		int look, restarts;

		gs_headroom(hdr ? "4" : "1");
		gs_use(VIDGFX_CUSTOM);
		if (!hdr)
		{
			gs_set(false, "r_hdr", "0");
		}
		Q_strlcpy(own, gs_table(), sizeof(own));
		gs_line(false, "vid_preset quality\n");
		gs_frame();
		Q_strlcpy(before, gs_table(), sizeof(before));
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, 4);	/* Enhanced at full size, by the row */
		T_EQ_STR(Cvar_VariableString("r_hdr"), hdr ? "1" : "0");
		T_EQ_INT(gs_word_hdr(), hdr);
		Optimize_SpeedFromMenu();
		Optimize_SetSpeedShow(M_Menu_GfxSpeed_f);
		gs_line(false, "optimize speed\n");
		T_EQ_INT(Optimize_Running(), 1);
		gs_rounds(fast ? GS_FASTER : GS_SLOWER, TO_THE_END);
		T_EQ_INT(Optimize_Running(), 0);
		gs_frame();
		gs_frame();

		/* the page is there again, with the preset and its new look, which is saved with it */
		T_CHECK(gs_menu == &s_video_menu);
		T_EQ_STR(gs_menu->items[gs_menu->cursor] ? ((menucommon_s *)gs_menu->items[gs_menu->cursor])->statusbar : "",
			fast ? "measured; Quality looks better now" : "measured; Quality is lighter now");
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, want[hdr][fast].to);
		T_EQ_INT(GfxLookFor(VIDGFX_QUALITY), look);
		T_EQ_STR(Cvar_VariableString("r_presentation"), fast ? "3" : "0");
		T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), scale);
		T_EQ_STR(gs_saved("r_metalfx_scale"), scale);
		T_EQ_STR(Cvar_VariableString("r_hdr"), hdr ? "1" : "0");
		T_EQ_STR(gs_saved("r_hdr"), hdr ? "1" : "0");
		T_EQ_INT(gs_word_hdr(), hdr);
		T_CHECK(!strncmp(Cvar_VariableString(VIDGFX_SPEED_CVAR), "v3 ", 3));
		T_EQ_INT(strstr(Cvar_VariableString(VIDGFX_SPEED_CVAR), ":hdr=") != NULL, hdr);
		T_EQ_INT(Cvar_FindVar("r_presentation")->modified, 0);

		/* back to the look, by the row, whose line says which of the two it is: on that page, or on one that is opened later */
		restarts = gs_restarts;
		if (fast)
		{
			gs_leave();
			gs_back_is(GFX_BACK_LOOK, GS_BACK_LOOK);
		}
		else
		{
			gs_menu->draw(gs_menu);
			T_EQ_INT(s_gfx_back, GFX_BACK_LOOK);
			T_EQ_STR(gs_item("go back to", false)->statusbar, GS_BACK_LOOK);
		}
		T_EQ_INT(GfxActs(&s_gfx_restore.generic), fast);
		gs_item("go back to", true);
		T_EQ_INT(s_gfx_was.on, 0);
		gs_frame();
		T_EQ_STR(gs_table(), before);
		T_EQ_INT(gs_restarts - restarts, fast);
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, 4);
		T_EQ_INT(gs_word_hdr(), hdr);
		T_CHECK(!strncmp(Cvar_VariableString(VIDGFX_SPEED_CVAR), "v3 ", 3));	/* what was timed stands */
		/* and "measure speed" says no more that the preset has another look */
		T_CHECK(strstr(gs_item("measure speed", false)->statusbar, "measured; again: up to 40 s"));
		gs_leave();

		/* once: then it is what it was without a measurement */
		gs_back_is(VIDGFX_CUSTOM, GS_BACK_OWN);
		gs_item("go back to", true);
		gs_frame();
		T_EQ_STR(gs_table(), own);
		gs_leave();
		Optimize_SetSpeedShow(NULL);
		gs_used();
		if (t_failures() != fails)
		{
			printf("  fast %d, hdr %d\n", fast, hdr);
		}
	}
	gs_headroom("-1");
}

/* Quality in use without the HDR that this display shows, for it was picked on another one: it is timed with HDR, so nothing
   that was timed is what it draws. It stays, HDR stays off, its line goes on to say that Enter fits it, and the times are saved.
   The same where HDR is on, or off, by a server's word alone. Where the player has it on, the preset is in use as always, and
   what the save says of HDR stays too */
TEST(gfxtimed_quality_without_hdr_stays_without)
{
	static const struct { const char *own, *servers; int in_use; } ways[] = { { "0", NULL, 0 }, { "0", "1", 0 }, { "1", "0", 0 },
		{ "1", NULL, 1 } };
	static const float speeds[] = { 0.92f, GS_SLOWER, GS_FASTER };	/* 32 ms without HDR and 34 with it; too slow; better */

	for (int n = 0; n < (int)(ARRLEN(ways) * ARRLEN(speeds)); n++)
	{
		const int way = n % (int)ARRLEN(ways), fails = t_failures();
		const float speed = speeds[n / (int)ARRLEN(ways)];
		char before[512], saved[16];
		int look, p, hdr;

		gs_headroom("1");
		gs_use(VIDGFX_QUALITY);
		gs_set(false, "r_hdr", ways[way].own);
		if (ways[way].servers)
		{
			gs_set(true, "r_hdr", ways[way].servers);
		}
		Q_strlcpy(saved, gs_saved("r_hdr"), sizeof(saved));
		T_EQ_INT(gs_word_hdr(), 0);
		gs_headroom("4");
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, 4);
		Q_strlcpy(before, gs_table(), sizeof(before));
		VID_MenuGfxInUse(&p, &look, &hdr);
		T_EQ_INT(p, ways[way].in_use ? VIDGFX_QUALITY : VIDGFX_CUSTOM);
		T_EQ_INT(hdr, 1);
		Optimize_SpeedFromMenu();
		Optimize_SetSpeedShow(M_Menu_GfxSpeed_f);
		gs_line(false, "optimize speed\n");
		gs_rounds(speed, TO_THE_END);
		gs_frame();
		gs_frame();
		T_CHECK(!strncmp(Cvar_VariableString(VIDGFX_SPEED_CVAR), "v3 ", 3));
		T_CHECK(gs_menu == &s_video_menu);
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		if (ways[way].in_use)
		{
			T_CHECK(look != 4);
			T_EQ_INT(gs_word_hdr(), 0);
			T_EQ_STR(Cvar_VariableString("r_hdr"), "1");
			T_EQ_STR(gs_saved("r_hdr"), "1");
		}
		else
		{
			T_EQ_INT(look, 4);
			T_EQ_STR(gs_table(), before);
			T_EQ_INT(s_gfx_was.on, 0);
			T_EQ_INT(Optimize_SpeedLast()->change, 0);
			T_EQ_STR(gs_item("measure speed", false)->statusbar, va("%d looks timed; nothing changed", Optimize_SpeedLast()->timed));
			gs_menu->draw(gs_menu);
			T_CHECK(way || !strcmp(gs_item("graphics preset", false)->statusbar, "aims at 30 fps; Enter fits it again"));
			T_EQ_STR(gs_saved("r_hdr"), saved);
		}
		gs_leave();
		Optimize_SetSpeedShow(NULL);
		gs_line(false, "set r_hdr 9\n");	/* the player's again, whoever had it */
		gs_set(false, "r_hdr", "0");
		gs_used();
		if (t_failures() != fails)
		{
			printf("  way %d, %.2f\n", way, speed);
		}
	}
	gs_headroom("-1");
}

/* HDR is the player's where the display does not show it: Quality picked with it on one that does, and measured after the window
   has moved to one that does not, gets another look there, and nothing else changes: r_hdr stays on, in force and in
   config.cfg, and so does what the save says of it. Back on the first display Quality is in use with HDR as before */
TEST(gfxtimed_hdr_stays_on_a_display_without_it)
{
	for (int fast = 0; fast < 2; fast++)
	{
		const int fails = t_failures();
		int look, p, hdr;

		gs_headroom("4");
		gs_use(VIDGFX_QUALITY);
		T_EQ_STR(Cvar_VariableString("r_hdr"), "1");
		T_EQ_INT(gs_word_hdr(), 1);
		gs_headroom("1");
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		gs_line(false, "optimize speed\n");
		gs_rounds(fast ? GS_FASTER : GS_SLOWER, TO_THE_END);
		gs_frame();
		gs_frame();
		T_EQ_INT(Optimize_SpeedLast()->change, fast ? 1 : -1);
		for (int back = 0; back < 2; back++)
		{
			T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
			T_EQ_INT(look, fast ? 3 : 5);
			T_EQ_STR(Cvar_VariableString("r_hdr"), "1");
			T_EQ_STR(gs_saved("r_hdr"), "1");
			T_EQ_INT(gs_word_hdr(), 1);
			VID_MenuGfxInUse(&p, &look, &hdr);
			T_EQ_INT(p, VIDGFX_QUALITY);
			T_EQ_INT(hdr, back);
			gs_headroom("4");
		}
		gs_used();
		if (t_failures() != fails)
		{
			printf("  fast %d\n", fast);
		}
	}
	gs_headroom("-1");
}

/* Quality picked in a small window, with ray tracing by the chip's row, and measured in a larger one, where that is too slow:
   it gets what a new pick gives, with HDR and without, after the whole measurement and after a stop in the second round */
TEST(gfxtimed_a_preset_from_a_smaller_window)
{
	static const struct { int w, h, look, w2, h2, to; } rows[] = { { 1920, 1080, 1, 2560, 1440, 3 },
		{ 1280, 720, 0, 2560, 1440, 3 }, { 2560, 1440, 3, 5120, 2880, 4 } };

	for (int n = 0; n < (int)ARRLEN(rows) * 2 * 2; n++)
	{
		const int i = n / 4, hdr = n / 2 % 2, stop = n % 2, fails = t_failures();
		int look;

		gs_headroom(hdr ? "4" : "1");
		gs_use(VIDGFX_CUSTOM);
		viddef.width = rows[i].w;
		viddef.height = rows[i].h;
		gs_line(false, "vid_preset quality\n");
		gs_frame();
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, rows[i].look);
		viddef.width = rows[i].w2;
		viddef.height = rows[i].h2;
		Optimize_SpeedFromMenu();
		Optimize_SetSpeedShow(M_Menu_GfxSpeed_f);
		gs_line(false, "optimize speed\n");
		gs_rounds(1, stop ? 1 : TO_THE_END);
		T_EQ_INT(Optimize_Running(), stop);
		Optimize_StopSpeed();
		gs_frame();
		gs_frame();
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, rows[i].to);
		T_EQ_INT(GfxLookFor(VIDGFX_QUALITY), look);
		T_EQ_STR(Cvar_VariableString("r_hdr"), hdr ? "1" : "0");
		T_CHECK(gs_menu == &s_video_menu);
		T_EQ_STR(gs_item("measure speed", false)->statusbar,
			stop ? "stopped; Quality is lighter now" : "measured; Quality is lighter now");
		gs_menu->draw(gs_menu);
		T_EQ_INT(s_gfx_back, GFX_BACK_LOOK);
		gs_item("go back to", true);
		gs_frame();
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, rows[i].look);
		gs_leave();
		Optimize_SetSpeedShow(NULL);
		viddef.width = GS_W;
		viddef.height = GS_H;
		gs_used();
		if (t_failures() != fails)
		{
			printf("  row %d, hdr %d, stop %d\n", i, hdr, stop);
		}
	}
	gs_headroom("-1");
}

/* a stop after a whole measurement takes nothing away, with HDR, by a round that takes 1.11 times as long as then. On a chip that
   nobody measured Quality has Enhanced at full size, 33.3 ms, and has it still. On an M6 it was picked in a small window since,
   where it is Ray traced, which is too slow here, and stays too. The times are the first measurement's, letter by letter, the row
   says so, and there is nothing to go back to. The same measurement to its end replaces them, and the preset goes by it. A phone
   that was cool and takes 1.68 times as long now keeps its cool times, which count 1.7 times, and the look that they give */
TEST(gfxtimed_a_stop_after_a_whole_measurement_changes_nothing)
{
	static const struct { const char *gpu; int w, h; float more; int small, whole, to, pick; } rows[] = {
		{ "9 Apple M19", 3456, 2234, 1.11f, 0, 0, 4, 4 }, { "9 Apple M19", 3456, 2234, 1.11f, 0, 1, 6, 6 },
		{ GS_GPU, GS_W, GS_H, 1.11f, 1, 0, 0, 4 }, { GS_GPU, GS_W, GS_H, 1.11f, 1, 1, 6, 6 },
		{ "9 Apple A19", 2442, 1230, 1.68f, 0, 0, 4, 4 }, { "9 Apple A19", 2442, 1230, 1.68f, 0, 1, 8, 8 } };

	for (int i = 0; i < (int)ARRLEN(rows); i++)
	{
		const float speed = VidRules_GfxTime(4, 1, rows[i].w, rows[i].h, 1) / 33.272f * (float)VidRules_GfxWarm(rows[i].gpu);
		const int fails = t_failures();
		char kept[GFXTIMES_LEN], before[512];
		int look, want = 4;

		gs_headroom("4");
		gs_use(VIDGFX_CUSTOM);
		Cvar_Set("r_gpu", rows[i].gpu);
		viddef.width = rows[i].w;
		viddef.height = rows[i].h;
		gs_line(false, "optimize speed\n");
		gs_rounds(speed, TO_THE_END);
		gs_frame();
		gs_frame();
		T_EQ_INT(Optimize_SpeedLast()->timed, 2);
		if (rows[i].small)
		{
			viddef.width = 1280;
			viddef.height = 720;
			want = 0;
		}
		gs_line(false, "vid_preset quality\n");
		gs_frame();
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, want);
		viddef.width = rows[i].w;
		viddef.height = rows[i].h;
		Q_strlcpy(kept, Cvar_VariableString(VIDGFX_SPEED_CVAR), sizeof(kept));
		Q_strlcpy(before, gs_table(), sizeof(before));
		Optimize_SpeedFromMenu();
		Optimize_SetSpeedShow(M_Menu_GfxSpeed_f);
		gs_line(false, "optimize speed\n");
		gs_rounds(speed / rows[i].more, rows[i].whole ? TO_THE_END : 1);
		T_EQ_INT(Optimize_Running(), !rows[i].whole);
		Optimize_StopSpeed();
		gs_frame();
		gs_frame();
		T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
		T_EQ_INT(look, rows[i].to);
		T_EQ_INT(strcmp(Cvar_VariableString(VIDGFX_SPEED_CVAR), kept) != 0, rows[i].whole);
		T_EQ_INT(s_gfx_was.on, rows[i].whole);
		T_EQ_INT(GfxLookFor(VIDGFX_QUALITY), rows[i].pick);
		T_EQ_STR(gs_item("measure speed", false)->statusbar,
			rows[i].whole ? "measured; Quality is lighter now" : "stopped; the earlier one still counts");
		if (!rows[i].whole)
		{
			T_EQ_STR(gs_table(), before);
		}
		gs_leave();
		Optimize_SetSpeedShow(NULL);
		viddef.width = GS_W;
		viddef.height = GS_H;
		Cvar_Set("r_gpu", GS_GPU);
		gs_used();
		if (t_failures() != fails)
		{
			printf("  row %d: %s\n", i, kept);
		}
	}
	gs_headroom("-1");
}

/* a preset that waits on an open page, and an item that the player moved after it: a change by a measurement leaves both as
   they are, so leaving the page writes the preset but for that item */
TEST(gfxtimed_what_waits_on_an_open_page_waits_on)
{
	int look;

	gs_headroom("4");
	gs_use(VIDGFX_QUALITY);
	T_EQ_STR(Cvar_VariableString("r_hdr"), "1");
	M_Menu_Video_f();
	gs_choose(VIDGFX_BALANCED);
	gs_step(GS_HDR, -1);
	gs_step(GS_HDR, 1);
	T_EQ_STR(Cvar_VariableString("r_hdr"), "1");
	T_EQ_INT(gs_now(), VIDGFX_QUALITY);
	VID_MenuGfxChange(VIDGFX_QUALITY, 4, 5);
	T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
	T_EQ_INT(look, 5);
	T_EQ_INT(GfxChosen(), VIDGFX_BALANCED);
	gs_leave();
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.5");	/* Balanced, by the row */
	T_EQ_STR(Cvar_VariableString("r_hdr"), "1");	/* which it would have turned off */
	T_EQ_INT(s_gfx_was.on, 0);
	gs_set(false, "r_hdr", "0");
	gs_used();
	gs_headroom("-1");
}

/* a preset saved by a version that wrote no look with it is known by the look that it would get now, so it is looked up before
   the new times change that: it gets a lighter look too, and "go back to" brings its own back */
TEST(gfxtimed_a_preset_saved_without_its_look)
{
	char text[GFX_SAVELEN], before[512];
	const char *rest;
	int look, hdr;

	gs_use(VIDGFX_QUALITY);
	rest = strchr(Cvar_VariableString(VIDGFX_SAVED_CVAR), ' ');
	Com_sprintf(text, sizeof(text), "preset=%d%s", VIDGFX_QUALITY, rest ? rest : "");
	Cvar_Set(VIDGFX_SAVED_CVAR, text);
	T_EQ_INT(VidRules_GfxApplied(text, &look, &hdr), VIDGFX_QUALITY);
	T_EQ_INT(look, -1);
	T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
	T_EQ_INT(look, 4);
	Q_strlcpy(before, Cvar_VariableString("r_metalfx_scale"), sizeof(before));
	gs_line(false, "optimize speed\n");
	gs_rounds(GS_SLOWER, TO_THE_END);
	gs_frame();
	gs_frame();
	T_EQ_INT(Optimize_SpeedLast()->change, -1);
	T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
	T_EQ_INT(look, 5);
	gs_back_is(GFX_BACK_LOOK, GS_BACK_LOOK);
	gs_item("go back to", true);
	gs_frame();
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), before);
	T_EQ_INT(GfxInForce(&look), VIDGFX_QUALITY);
	T_EQ_INT(look, 4);
	gs_leave();
	gs_used();
}

/* "go back to" brings a server's value back as a server's, with the player's own under it, and config.cfg has none of it. The
   new look had the denoiser written over it. later: the look left it alone, and the player chose another since, which stays */
TEST(gfxtimed_a_servers_value_stays_a_servers)
{
	for (int later = 0; later < 2; later++)
	{
		const char *cv = "r_rt_denoiser";
		int look;

		gs_use(later ? VIDGFX_BALANCED : VIDGFX_PERFORMANCE);
		T_EQ_INT(GfxInForce(&look), later ? VIDGFX_BALANCED : VIDGFX_PERFORMANCE);
		T_EQ_INT(look, later ? 7 : 8);	/* Stock, which draws nothing for a denoiser */
		gs_set(false, cv, "1");
		gs_set(true, cv, later ? "1.0" : "0");	/* Enhanced has it on, in any spelling */
		gs_line(false, "optimize speed\n");
		gs_rounds(later ? GS_SLOWER : GS_FASTER, TO_THE_END);
		gs_frame();
		gs_frame();
		T_EQ_INT(Optimize_SpeedLast()->change, later ? -1 : 1);
		T_EQ_STR(Cvar_VariableString(cv), later ? "1.0" : "1");
		T_EQ_INT(Cvar_ServerWrote(cv), later ? TEXT_SERVER : TEXT_PLAYER);
		if (later)
		{
			gs_set(false, cv, "2");
		}
		gs_back_is(GFX_BACK_LOOK, GS_BACK_LOOK);
		gs_item("go back to", true);
		T_EQ_STR(Cvar_VariableString(cv), later ? "2" : "0");
		T_EQ_INT(Cvar_ServerWrote(cv), later ? TEXT_PLAYER : TEXT_SERVER);
		T_EQ_STR(Cvar_OwnString(cv), later ? "2" : "1");
		T_EQ_STR(gs_saved(cv), later ? "2" : GS_UNSAVED);
		gs_leave();
		T_EQ_INT(Cvar_ServerWrote(cv), later ? TEXT_PLAYER : TEXT_SERVER);
		gs_set(false, cv, "1");
		gs_used();
	}
}

/* "go back to" writes the rows that the new look was written to, and no other: what the player has set since in one that it left
   as it was stays. Quality on a display without HDR is picked with r_hdr 0 and holds with any; Stock holds with any denoiser */
TEST(gfxtimed_what_the_look_left_alone_stays)
{
	static const struct { const char *cvar; int preset; const char *before, *after, *set, *back; int then; } rows[] = {
		{ "r_hdr", VIDGFX_QUALITY, "0", "0", "1", "1", VIDGFX_QUALITY },
		{ "r_hdr", VIDGFX_QUALITY, "1", "1", NULL, "1", VIDGFX_QUALITY },
		{ "r_hdr", VIDGFX_QUALITY, "1", "1", "0", "0", VIDGFX_QUALITY },
		{ "r_retexturing", VIDGFX_QUALITY, "1", "1", "2", "2", VIDGFX_QUALITY },	/* any number but 0 is on */
		{ "r_rt_denoiser", VIDGFX_BALANCED, "1", "1", "2", "2", VIDGFX_CUSTOM },	/* the look from before has it at 1 */
		{ "r_rt_denoiser", VIDGFX_BALANCED, "1", "1", NULL, "1", VIDGFX_BALANCED } };

	for (int i = 0; i < (int)ARRLEN(rows); i++)
	{
		const char *cv = rows[i].cvar;
		const int fails = t_failures();
		char scale[16];

		gs_headroom("1");
		gs_use(rows[i].preset);
		gs_set(false, cv, rows[i].before);
		T_EQ_INT(gs_now(), rows[i].preset);
		Q_strlcpy(scale, Cvar_VariableString("r_metalfx_scale"), sizeof(scale));
		gs_line(false, "optimize speed\n");
		gs_rounds(GS_SLOWER, TO_THE_END);
		gs_frame();
		gs_frame();
		T_EQ_INT(Optimize_SpeedLast()->change, -1);
		T_EQ_STR(Cvar_VariableString(cv), rows[i].after);
		T_CHECK(strcmp(Cvar_VariableString("r_metalfx_scale"), scale));
		if (rows[i].set)
		{
			gs_set(false, cv, rows[i].set);
		}
		gs_back_is(GFX_BACK_LOOK, GS_BACK_LOOK);
		gs_item("go back to", true);
		T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), scale);
		T_EQ_STR(gs_saved("r_metalfx_scale"), scale);
		T_EQ_STR(Cvar_VariableString(cv), rows[i].back);
		T_EQ_INT(gs_now(), rows[i].then);
		gs_leave();
		T_EQ_STR(Cvar_VariableString(cv), rows[i].back);
		T_EQ_STR(gs_saved(cv), rows[i].back);
		gs_set(false, cv, "1");
		gs_used();
		if (t_failures() != fails)
		{
			printf("  row %d\n", i);
		}
	}
	gs_headroom("-1");
}

/* what forgets that look: another preset, the same one picked again, and a row that is moved by hand, after which "go back to"
   is the preset, as without a measurement */
TEST(gfxtimed_the_look_before_is_forgotten)
{
	for (int way = 0; way < 3; way++)
	{
		gs_use(VIDGFX_QUALITY);
		gs_line(false, "optimize speed\n");
		gs_rounds(GS_SLOWER, TO_THE_END);
		gs_frame();
		T_EQ_INT(GfxWasThere(), 1);
		if (way < 2)
		{
			gs_line(false, "vid_preset balanced\n");
			gs_frame();
		}
		if (way == 1)
		{
			gs_line(false, "vid_preset quality\n");
			gs_frame();
		}
		if (way == 2)
		{
			gs_set(false, "r_anisotropic", "2");
		}
		T_EQ_INT(GfxWasThere(), 0);
		gs_back_is((way == 2) ? VIDGFX_QUALITY : VIDGFX_CUSTOM, (way == 2) ? "chosen again, with all its settings" : GS_BACK_OWN);
		gs_leave();
		gs_used();
	}
}

/* the player's own settings stay as they are, also where they happen to be those of a preset that they never chose, where
   the size of the frame is a server's, and where they had changed a setting of their preset and a server wrote the preset's
   value over it */
TEST(gfxtimed_the_players_own_settings_stay)
{
	for (int way = 0; way < 4; way++)
	{
		char before[512];
		int p, look, hdr;

		gs_use((way >= 2) ? VIDGFX_QUALITY : VIDGFX_CUSTOM);
		for (int i = 0; way == 1 && i < VidRules_GfxNum(); i++)
		{
			const char *v = VidRules_GfxValue(4, i, VIDMFX_ALL, 0);

			gs_set(false, VidRules_GfxRow(i)->cvar, v ? v : "0");
		}
		if (way == 1)
		{
			gs_restart();
			T_EQ_INT(gs_now(), VIDGFX_QUALITY);
		}
		if (way == 3)
		{
			char v[VIDGFX_VALUELEN];

			Q_strlcpy(v, Cvar_VariableString("r_retexturing"), sizeof(v));
			gs_set(false, "r_retexturing", atoi(v) ? "0" : "1");
			T_EQ_INT(gs_now(), VIDGFX_CUSTOM);
			gs_set(true, "r_retexturing", v);
			gs_restart();
			T_EQ_INT(gs_now(), VIDGFX_QUALITY);	/* by what is in force it is the preset again */
		}
		s_gfx_servers_size = way == 2;
		Q_strlcpy(before, gs_table(), sizeof(before));
		VID_MenuGfxInUse(&p, &look, &hdr);
		T_EQ_INT(p, VIDGFX_CUSTOM);
		T_EQ_INT(look, -1);
		gs_line(false, "optimize speed\n");
		gs_rounds(GS_SLOWER, TO_THE_END);
		gs_frame();
		gs_frame();
		T_CHECK(!strncmp(Cvar_VariableString(VIDGFX_SPEED_CVAR), "v3 ", 3));
		T_EQ_STR(gs_table(), before);
		T_EQ_INT(Optimize_SpeedLast()->change, 0);
		T_EQ_INT(s_gfx_was.on, 0);
		if (way == 3)
		{
			T_CHECK(strcmp(Cvar_OwnString("r_retexturing"), Cvar_VariableString("r_retexturing")));
			T_EQ_STR(gs_saved("r_retexturing"), GS_UNSAVED);
			gs_set(false, "r_retexturing", "0");
		}
		s_gfx_servers_size = false;
		gs_used();
	}
}

/* a preset that a server wrote over in another spelling is the player's still: what they had under it is the preset's */
TEST(gfxtimed_a_preset_that_a_server_wrote_again)
{
	int p, look, hdr;

	gs_use(VIDGFX_QUALITY);
	gs_set(true, "r_rt_denoiser", "1.0");
	VID_MenuGfxInUse(&p, &look, &hdr);
	T_EQ_INT(p, VIDGFX_QUALITY);
	T_EQ_INT(look, 4);
	gs_set(true, "r_rt_denoiser", "0");	/* and another value in force is no preset, as on the page */
	VID_MenuGfxInUse(&p, &look, &hdr);
	T_EQ_INT(p, VIDGFX_CUSTOM);
	T_EQ_INT(look, -1);
	gs_set(false, "r_rt_denoiser", "1");
	gs_used();
}

/* a preset picked while it measures: it is in use from then on, and gets the look that was timed, where its own is too slow by
   then; "go back to" is the look that it was picked with */
TEST(gfxtimed_a_preset_picked_meanwhile)
{
	int look;

	gs_use(VIDGFX_CUSTOM);
	gs_line(false, "optimize speed\n");
	gs_rounds(GS_SLOWER, 1);
	T_EQ_INT(Optimize_Running(), 1);
	gs_line(false, "vid_preset balanced\n");	/* Enhanced at 1/2, by the row; here it takes 19 ms */
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_INT(gs_now(), VIDGFX_BALANCED);
	Optimize_StopSpeed();
	gs_frame();
	gs_frame();
	T_EQ_INT(Optimize_SpeedLast()->change, -1);
	T_EQ_INT(GfxInForce(&look), VIDGFX_BALANCED);
	T_EQ_INT(look, 8);
	T_EQ_STR(gs_saved("r_rt_sun"), "0");
	gs_back_is(GFX_BACK_LOOK, GS_BACK_LOOK);
	gs_item("go back to", true);
	gs_leave();
	gs_frame();
	T_EQ_INT(GfxInForce(&look), VIDGFX_BALANCED);
	T_EQ_INT(look, 7);
	gs_back_is(VIDGFX_CUSTOM, GS_BACK_OWN);
	gs_item("go back to", true);
	gs_leave();
	gs_frame();
	gs_own_again();
	gs_used();
}

/* a speed of the version before: the presets go by it until a look was timed, and by the times from then on. A stop in the
   first round leaves it */
TEST(gfxtimed_a_speed_of_the_version_before)
{
	const char *old = "0.500000 " VIDGFX_SPEED_MARK " " GS_GPU;

	gs_use(VIDGFX_CUSTOM);
	Cvar_Set(VIDGFX_SPEED_CVAR, old);
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		T_EQ_INT(GfxLookFor(p), VidRules_GfxFit(p, 0.5f, 1, GS_W, GS_H, 1, VIDMFX_ALL));
	}
	T_EQ_INT(GfxGuess(), 0);
	M_Menu_Video_f();
	T_CHECK(strstr(gs_item("measure speed", false)->statusbar, "measured; again: up to 40 s"));
	gs_leave();
	gs_line(false, "optimize speed\n");
	Optimize_StopSpeed();
	gs_frame();
	T_EQ_STR(Cvar_VariableString(VIDGFX_SPEED_CVAR), old);
	gs_line(false, "optimize speed\n");
	gs_rounds(1, 1);
	Optimize_StopSpeed();
	gs_frame();
	/* one look timed, 15 ms: Balanced has it, and Quality what the row says of its chip */
	T_EQ_INT(GfxLookFor(VIDGFX_BALANCED), 7);
	T_EQ_INT(GfxLookFor(VIDGFX_QUALITY), 4);
	gs_used();
}

/* TASK412: 15 ms hold 60 frames a second, but not on a phone once it is warm. There the line of Balanced says that it is the same
   picture as Performance, and one that was picked by the times alone says that Enter fits it again. A speed of an older version
   counts so too, here at 2560x1440, and so does the guess where nothing was measured, here at 1920x1080 */
TEST(gfxtimed_a_phones_times_count_as_warm)
{
	static const struct { const char *gpu, *opened, *chosen; int look, old[VIDGFX_COUNT], guess[VIDGFX_COUNT]; } rows[] = {
		{ "9 Apple M19", "60 fps, as Quality; speed measured", "60 fps, as Quality; ", 7, { 7, 4, 4 }, { 8, 8, 5 } },
		{ "9 Apple A19", "aims at 60 fps; Enter fits it again", "60 fps, as Performance; ", 8, { 8, 7, 4 }, { 8, 8, 8 } } };

	for (int i = 0; i < (int)ARRLEN(rows); i++)
	{
		int look;

		gs_use(VIDGFX_CUSTOM);
		Cvar_Set("r_gpu", rows[0].gpu);
		Cvar_Set(VIDGFX_SPEED_CVAR, va("v3 %dx%d effects:0.5=15.000 %s", GS_W, GS_H, rows[0].gpu));
		gs_line(false, "vid_preset balanced\n");
		gs_frame();
		T_EQ_INT(GfxInForce(&look), VIDGFX_BALANCED);
		T_EQ_INT(look, 7);

		Cvar_Set("r_gpu", rows[i].gpu);
		Cvar_Set(VIDGFX_SPEED_CVAR, va("v3 %dx%d effects:0.5=15.000 %s", GS_W, GS_H, rows[i].gpu));
		T_EQ_INT(GfxLookFor(VIDGFX_PERFORMANCE), 8);
		T_EQ_INT(GfxLookFor(VIDGFX_BALANCED), rows[i].look);
		T_EQ_INT(GfxLookFor(VIDGFX_QUALITY), 7);
		M_Menu_Video_f();
		T_EQ_INT(s_gfx_list.curvalue, VIDGFX_BALANCED);
		T_EQ_STR(s_gfx_list.generic.statusbar, rows[i].opened);
		gs_choose(VIDGFX_QUALITY);
		gs_choose(VIDGFX_BALANCED);
		T_CHECK(!strncmp(s_gfx_list.generic.statusbar, rows[i].chosen, strlen(rows[i].chosen)));
		gs_leave();
		T_EQ_INT(GfxInForce(&look), VIDGFX_BALANCED);
		T_EQ_INT(look, rows[i].look);

		Cvar_Set(VIDGFX_SPEED_CVAR, va("0.500000 " VIDGFX_SPEED_MARK " %s", rows[i].gpu));
		viddef.width = 2560;
		viddef.height = 1440;
		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			T_EQ_INT(GfxLookFor(p), rows[i].old[p]);
		}
		T_EQ_INT(GfxGuess(), 0);
		Cvar_Set(VIDGFX_SPEED_CVAR, "");
		viddef.width = 1920;
		viddef.height = 1080;
		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			T_EQ_INT(GfxLookFor(p), rows[i].guess[p]);
		}
		T_EQ_INT(GfxGuess(), 1);
		viddef.width = GS_W;
		viddef.height = GS_H;
		Cvar_Set("r_gpu", GS_GPU);
		gs_used();
	}
}

/* the end of the program in the middle of any round: config.cfg has the player's settings, those of their preset, and what was
   timed; written in the round it has the same settings. Nobody would see the preset change, so it waits for the next pick */
TEST(gfxtimed_quit_in_the_middle)
{
	for (int rounds = 0; rounds < 3; rounds++)
	{
		char before[512];

		gs_use(VIDGFX_QUALITY);
		Q_strlcpy(before, gs_table(), sizeof(before));
		gs_line(false, "optimize speed\n");
		gs_rounds(GS_SLOWER, rounds);
		T_EQ_INT(Optimize_Running(), 1);
		T_EQ_INT(gs_plays, rounds + 1);
		for (int quit = 0; quit < 2; quit++)
		{
			if (quit)
			{
				Optimize_Shutdown(1);
			}
			for (int i = 0; i < VidRules_GfxNum(); i++)
			{
				const char *v = VidRules_GfxValue(4, i, VIDMFX_ALL, 0);

				if (v)
				{
					T_EQ_STR(gs_saved(VidRules_GfxRow(i)->cvar), v);
				}
			}
			T_EQ_INT(!strncmp(gs_saved(VIDGFX_SPEED_CVAR), "v3 ", 3), quit && rounds);
		}
		T_EQ_STR(gs_table(), before);
		gs_used();
	}
}
