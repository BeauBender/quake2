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
 * FIX443: a setting that the player changes in a menu is in config.cfg,
 * also when a server had written it, and nothing else that a server wrote
 * is. The real menu.c is included here; the video menu's pages are the
 * ones test_gfx_saved.c includes; cvar.c, the command buffer, the input
 * gate and the file Cvar_WriteVariables writes are the engine's own.
 *
 * tm_walk opens every page of tm_pages, moves every item on it with the
 * player's keys, and compares every cvar with what the file holds. Which
 * cvars there are, and on which page, is read out of docs/menus/AUDIT.md,
 * which tests/check-menu-audit.sh holds to the items in the source: a new
 * item needs a row there, and a row whose cvar no key reached fails here.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "test_keys.h"

/* the stubs of the client that other tests count on keep these names */
#define M_AddToServerList tm_AddToServerList
#define M_Covered tm_Covered
#define M_Draw tm_Draw
#define M_Free tm_Free
#define M_Init tm_Init
#define M_Menu_Main_f tm_Menu_Main_f
#define M_UpscalePageShown tm_UpscalePageShown
#define M_PreviewShown tm_PreviewShown
#define Touch_Supported tm_Touch_Supported
#define OGG_Status tm_OGG_Status
#define CL_PingServers_f tm_PingServers_f   /* no packet leaves a test */
#include "../../src/client/menu/menu.c"
#include "../../src/client/input/header/input.h"
#include "../../src/client/input/header/padmap.h"

extern sizebuf_t cmd_text;     /* src/common/cmdparser.c */
extern int cmd_wait;
extern char fs_gamedir[MAX_OSPATH];
extern qboolean stub_real_menus;   /* test_gfx_saved.c: the video menu's pages are in the stack of menu.c above */
void stub_video_starts(void);
void stub_video_restarts(void);

/* what sdl3.c, vid.c, cl_view.c and the upscaler give menu.c */
int Touch_Supported(void) { return 1; }
void CL_PingServers_f(void) { }
cvar_t *freelook, *gyro_mode, *joy_layout, *joy_pitchspeed, *lookstrafe, *m_pitch;
qboolean japanese_confirm;
float CalcFov(float fov_x, float w, float h) { return fov_x; }
int CL_UpscaleMetalFXAvailable(char *reason, size_t len) { return 0; }
int CL_UpscaleVTAvailable(int factor, char *reason, size_t len) { return 0; }
int CL_UpscaleVTFetchPercent(void) { return -1; }
int CL_UpscaleVTFetchStart(int factor, char *reason, size_t size) { return 0; }
upscale_vt_fetch_t CL_UpscaleVTFetchState(char *reason, size_t len) { return UPSCALE_VT_FETCH_IDLE; }
void Draw_FadeScreen(void) { }
static qboolean tj_real;   /* the speeds of joy_sensitivity are sdl3.c's own, below */
void tj_ApplyJoyPreset(void);
qboolean tj_MatchJoyPreset(void);
void IN_ApplyJoyPreset(void) { if (tj_real) { tj_ApplyJoyPreset(); } }
qboolean IN_MatchJoyPreset(void) { return tj_real ? tj_MatchJoyPreset() : true; }
#define TM_DEVICES (INDEV_KEYBOARD | INDEV_MOUSE | INDEV_GAMEPAD | INDEV_RUMBLE | INDEV_GYRO)
static int tm_devices = TM_DEVICES;
static qboolean tm_uncalibrated;
int IN_Devices(void) { return tm_devices; }
qboolean IN_NumpadIsOn(void) { return false; }
qboolean IsCalibrationZero(void) { return tm_uncalibrated; }
static int tm_calibrations;
void StartCalibration(void) { tm_calibrations++; }

typedef struct
{
	const char *page;       /* its name in the key column of docs/menus/AUDIT.md */
	void (*open)(void);
	const char *by[2];      /* the items of the pages before it that lead to it */
	const char *commit;     /* the item that writes what the page holds; NULL: each item does, or leaving it */
	qboolean video;         /* walked under every renderer */
} tm_page_t;

static const tm_page_t tm_pages[] = {
	{"s_options_menu", M_Menu_Options_f},
	{"s_joy_menu", M_Menu_Joy_f},
	{"s_sticks_config_menu", M_Menu_Stick_f},
	{"s_gyro_menu", M_Menu_Gyro_f},
	{"s_player_config_menu", M_Menu_PlayerConfig_f},
	{"s_downloadoptions_menu", M_Menu_DownloadOptions_f},
	{"s_addressbook_menu", M_Menu_AddressBook_f},
	{"s_startserver_menu", M_Menu_StartServer_f, {NULL}, " begin"},
	{"s_video_menu", M_Menu_Video_f, {NULL}, "apply", true},
	{"s_adv_menu", M_Menu_Video_f, {"advanced..."}, NULL, true},
	{"s_rt_menu", M_Menu_Video_f, {"ray tracing..."}, NULL, true},
	{"s_opt_menu", M_Menu_Video_f, {"advanced...", "optimizer..."}, "run", true},	/* 11 */
	{"s_mousekeys_menu", M_Menu_Options_f, {"mouse speed..."}},
	{"s_touch_menu", M_Menu_Options_f, {"touch controls..."}},
	{"s_mfx_menu", M_Menu_Video_f, {"MetalFX..."}, NULL, true},	/* 14 */
	{"s_tex_menu", M_Menu_Video_f, {"fine textures..."}, NULL, true},
	{"s_amounts_menu", M_Menu_Video_f, {"ray tracing...", "amounts..."}, NULL, true},	/* 16 */
	{"s_hdr_menu", M_Menu_Video_f, {"HDR..."}, NULL, true},
};

/* pages of the table that tm_walk does not open, and rows of it that name something else than a cvar */
static const char *const tm_other[] = {
	"s_video_menu/s_gfx_restore",      /* gfx_restore_over_a_server_value_is_saved */
	"s_video_menu/s_gfx_speed",        /* the command optimize */
	"s_mfx_menu/s_gfx_fit",            /* the command optimize; gfx_fit_leaves_the_rank_alone */
	"s_dmoptions_menu/",        /* dmflags: menu_the_deathmatch_flags_are_what_the_page_shows */
	"s_keys_menu/", "s_multiplayer_keys_menu/", "s_controller_buttons_menu/",
	/* bindings: tests/unit/test_keybind.c */
	"s_video_menu/s_gfx_list",         /* gfx_preset_over_a_server_value_is_saved */
	"s_video_menu/s_apply_action",     /* the walk ends with it */
	"s_ask_menu/",                      /* the walk answers it with a "yes" (tm_leave) */
	"s_loadgame_menu/",                 /* the command load */
	"s_options_menu/s_options_joy_box", /* writes what sdl3.c says, as the slider in its place does */
	"s_tex_menu/s_upscale_",            /* the command upscale_textures */
	"s_rt_menu/s_rt_defaults_action",   /* menu_reset_to_defaults_is_saved */
	"s_optres_menu/", "s_adv_menu/s_tune_ab",   /* the command rt_ab */
	"s_startserver_menu/s_startserver_start_action",
};

/* no archive flag in the engine (menu_unsaved_cvars_are_not_archived): in config.cfg only where a line gave them one,
   as "set maxclients 6 a" of a server's does, and the value is the player's */
static const char *const tm_unsaved[] = {
	"capturelimit", "coop", "deathmatch", "fraglimit", "gamerules", "maxclients", "singleplayer", "timelimit",
};

/* items that hold a choice for another item, or write a cvar of tm_unsaved */
static const char *const tm_no_cvar[] = {
	"initial map", "set name", "rules", "time limit", "frag limit", "max players",
	"copy size", "write again", "re-release pak0",
};

/* a value for a cvar that the menu's items can move from; any other starts at 1 */
static const char *const tm_base[][2] = {
	{"name", "someone"}, {"skin", "male/grunt"}, {"hostname", "a server"}, {"rate", "5000"},
	{"r_mode", "4"}, {"gl_texturemode", "GL_LINEAR"}, {"optimize_rank", ""}, {"optimize_target", "60"},
	{"r_rt_sun_angles", "10 20"}, {"r_presentation", "0"}, {"gyro_space", "0"}, {"r_anisotropic", "2"},
	{"adr0", "10.0.0.1:27910"}, {"adr8", "10.0.0.8:27910"},
};

#define TM_MAXCVARS 160

static struct { char name[32]; char page[32]; int line; qboolean reached; } tm_rows[TM_MAXCVARS];   /* line: the item's */
static int tm_nrows;

/* one name for each cvar of the rows, its value before a key and after it */
static struct { const char *name; char was[MAX_QPATH]; } tm_cvars[TM_MAXCVARS];
static int tm_ncvars;

static char tm_file[65536];

static qboolean
tm_in(const char *name, const char *const *list, size_t n)
{
	for (size_t i = 0; i < n; i++)
	{
		if (!strcmp(name, list[i]))
		{
			return true;
		}
	}

	return false;
}

static void
tm_row(const char *name, const char *key, int line)
{
	int i;

	T_REQUIRE(tm_nrows < TM_MAXCVARS);
	Q_strlcpy(tm_rows[tm_nrows].name, name, sizeof(tm_rows[0].name));
	Q_strlcpy(tm_rows[tm_nrows].page, key, Q_min(strcspn(key, "/") + 1, sizeof(tm_rows[0].page)));
	tm_rows[tm_nrows].line = line;
	tm_rows[tm_nrows].reached = false;

	for (i = 0; i < tm_ncvars && strcmp(tm_cvars[i].name, name); i++)
	{
	}

	if (i == tm_ncvars)
	{
		tm_cvars[tm_ncvars++].name = tm_rows[tm_nrows].name;
	}

	tm_nrows++;
}

/* the rows of the table: each lowercase word in backticks in the column of the cvars is one */
static void
tm_audit(void)
{
	char line[2048];
	int num = 0;
	FILE *f = fopen("docs/menus/AUDIT.md", "r");

	T_REQUIRE(f != NULL);
	tm_nrows = tm_ncvars = 0;

	while (fgets(line, sizeof(line), f))
	{
		char *col[5], *at = line, *key, name[32] = "";
		qboolean other = false;

		num++;

		for (int i = 0; i < 5; i++)
		{
			col[i] = at ? at : "";
			at = at ? strchr(at, '|') : NULL;

			if (at)
			{
				*at++ = '\0';
			}
		}

		key = strstr(col[3], "`s_");

		if (!key)
		{
			continue;
		}

		key++;

		for (size_t i = 0; i < ARRLEN(tm_other); i++)
		{
			other |= !strncmp(key, tm_other[i], strlen(tm_other[i]));
		}

		for (at = strchr(col[4], '`'); at && !other; at = strchr(at, '`'))
		{
			const size_t n = strcspn(++at, "`");

			if (n < sizeof(name) && n == strspn(at, "abcdefghijklmnopqrstuvwxyz0123456789_"))
			{
				/* `crosshair_color_r`, `_g`, `_b` */
				const int stem = (*at == '_' && strrchr(name, '_')) ? strrchr(name, '_') - name : 0;

				Q_strlcpy(name + stem, at, Q_min(n + 1, sizeof(name) - stem));

				if (!tm_in(name, tm_unsaved, ARRLEN(tm_unsaved)))
				{
					tm_row(name, key, num);
				}
			}

			/* its row names the first and the last */
			for (int i = 1; i < 8 && !strncmp(at, "adr0`", 5); i++)
			{
				tm_row(va("adr%d", i), key, num);
			}

			at += n + 1;
		}
	}

	fclose(f);
	T_CHECK(tm_nrows > 80);
}

/* a line of the player's, or of a server's */
static void
tm_line(qboolean server, const char *text)
{
	SZ_Clear(&cmd_text);
	(server ? Cbuf_AddServerText : Cbuf_AddText)(text);
	Cbuf_Execute();
	SZ_Clear(&cmd_text);
}

/* the player's own number is the default's, or where that is value itself another one: a write of it is a change then */
static void
tm_own(const char *name, const char *value)
{
	tm_line(false, va("set %s \"%s0\"\n", name, value));

	for (const cvar_t *var = cvar_vars; var; var = var->next)
	{
		if (!strcmp(var->name, name) && strcmp(var->default_string, value))
		{
			tm_line(false, va("set %s \"%s\"\n", name, var->default_string));
		}
	}
}

/* value into name as a server's line writes it, over the player's own; one that a server may not write
   (the allow_download settings, FIX531) keeps the player's, and has it from the player */
static void
tm_server(const char *name, const char *value)
{
	tm_own(name, value);
	tm_line(true, va("set %s \"%s\"\n", name, value));

	if (Cvar_IsPlayerOnly(name))
	{
		T_CHECK(strcmp(Cvar_VariableString(name), value));
		tm_line(false, va("set %s \"%s\"\n", name, value));
		T_EQ_STR(Cvar_VariableString(name), value);
		T_CHECK(!Cvar_ServerWrote(name));
		return;
	}

	if (strcmp(Cvar_VariableString(name), value) || !Cvar_ServerWrote(name))
	{
		t_fail(__FILE__, __LINE__, "a server's %s \"%s\" is not there: \"%s\"", name, value, Cvar_VariableString(name));
	}
}

/* what config.cfg holds for name if the game writes it now, NULL for no line */
static const char *
tm_saved(const char *name, qboolean write)
{
	static char value[256];
	char line[64];
	const char *at;

	if (write)
	{
		char path[512];
		FILE *f;
		size_t n;

		snprintf(path, sizeof(path), "%s/menusaved.cfg", t_tmpdir());
		unlink(path);
		t_write_variables(path);
		f = fopen(path, "r");
		T_REQUIRE(f != NULL);
		tm_file[0] = '\n';
		n = fread(tm_file + 1, 1, sizeof(tm_file) - 2, f);
		tm_file[n + 1] = '\0';
		fclose(f);
		unlink(path);
	}

	snprintf(line, sizeof(line), "\nset %s \"", name);
	at = strstr(tm_file, line);

	if (!at)
	{
		return NULL;
	}

	at += strlen(line);
	Q_strlcpy(value, at, Q_min(strcspn(at, "\"") + 1, sizeof(value)));

	return value;
}

/* every cvar of the table a server's */
static void
tm_reset(const char *renderer, const char *hdr)
{
	for (int i = 0; i < tm_ncvars; i++)
	{
		const char *name = tm_cvars[i].name, *base = "1";

		for (size_t k = 0; k < ARRLEN(tm_base); k++)
		{
			base = !strcmp(name, tm_base[k][0]) ? tm_base[k][1] : base;
		}

		base = (!strcmp(name, "r_hdr") || !strcmp(name, "r_metalfx")) ? hdr : base;
		tm_server(name, base);
		Q_strlcpy(tm_cvars[i].was, base, sizeof(tm_cvars[i].was));
	}

	tm_server("vid_renderer", renderer);	/* no item has it */
	Cvar_Set("vid_preset_saved", "");
	stub_video_starts();
	T_EQ_STR(vid_loaded_renderer, renderer);
}

/* value into name as the text of the game that runs here writes it (FIX455), whatever it held */
static void
tm_game(const char *name, const char *value)
{
	tm_own(name, value);
	Cbuf_AddGameText(va("set %s \"%s\"\n", name, value));
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString(name), value);
	T_EQ_INT(Cvar_ServerWrote(name), TEXT_GAME);
}

/*
 * A key as sdl3.c sends it: through the input gate, in no line, or, with tm_loading, while a line of the game that
 * runs here (TEXT_GAME) or of another server's, by a value of it (TEXT_BOTH), runs (FIX457). K_ESCAPE leaves one page.
 */
static int tm_loading;
static int tm_now;

static void
tm_KeyNow_f(void)
{
	T_EQ_INT(Cbuf_ExecutingServerText(), tm_loading);
	IN_KeyEvent(tm_now, true, true);
	T_EQ_INT(Cbuf_ExecutingServerText(), tm_loading);   /* the line goes on as whose it was */
}

static void tm_Off_f(void) { M_ForceMenuOff(); }

/* cmd now, in a line of owner's, and nothing of what waits in the buffer: a line of an rcon's is the running game's,
   and one that takes a value of another server's is that server's */
static void
tm_line_now(int owner, const char *cmd)
{
	if (owner == TEXT_GAME)
	{
		Cmd_ExecuteServerString(va("%s", cmd));
	}
	else
	{
		Cmd_ExecuteString(va("%s $t_tm_other", cmd));
	}
}

static void
tm_key(int key)
{
	stub_key_does = M_Keydown;
	tm_now = key;

	if (tm_loading)
	{
		tm_line_now(tm_loading, "t_tm_key");
	}
	else
	{
		tm_KeyNow_f();
	}

	stub_key_does = NULL;
}

/* the cursor on the item of the page shown; false where there is none, or it is greyed */
static qboolean
tm_goto(const char *name)
{
	menuframework_s *m = M_GetActiveMenu();

	for (int i = 0; m && i < m->nitems; i++)
	{
		const menucommon_s *c = m->items[i];

		if (c->name && !strcmp(c->name, name))
		{
			m->cursor = i;
			return !(c->flags & QMF_GRAYED);
		}
	}

	return false;
}

/* its place on the page shown */
static int
tm_item(const void *item)
{
	const menuframework_s *m = M_GetActiveMenu();
	int i = 0;

	while (i < m->nitems && m->items[i] != item)
	{
		i++;
	}

	T_REQUIRE(i < m->nitems);
	return i;
}

/* both rows "invert look" say yes for a speed below 0, and no for any other */
static void
tm_shows_its_sign(const char *name, const char *cvar)
{
	if (!strncmp(name, "invert ", 7) && tm_goto(name))
	{
		const menuframework_s *m = M_GetActiveMenu();

		T_EQ_INT(((const menulist_s *)m->items[m->cursor])->curvalue, Cvar_VariableValue(cvar) < 0);
	}
}

/* a press on the item under the cursor, with its place, as visionOS sends one (IN_MenuPointer) */
static void
tm_press(void)
{
	const menuframework_s *m = M_GetActiveMenu();
	const menucommon_s *c = m->items[m->cursor];
	const float scale = SCR_GetMenuScale();

	M_PointerPos(true, m->x + c->x + (RCOLUMN_OFFSET + 4) * scale, (m->y + c->y + 4) * scale);
	tm_key(K_MOUSE1);
	M_PointerPos(false, 0, 0);
}

static qboolean
tm_open(const tm_page_t *p)
{
	T_REQUIRE(m_menudepth == 0);
	p->open();

	for (int i = 0; i < 2 && p->by[i]; i++)
	{
		if (!tm_goto(p->by[i]))
		{
			return false;
		}

		tm_key(K_ENTER);
	}

	return M_GetActiveMenu() != NULL;
}

/* the page's writes, and out of the menu; what was queued does not run */
static void
tm_leave(const tm_page_t *p, qboolean commit)
{
	if (commit && p->commit && tm_goto(p->commit))
	{
		tm_key(K_ENTER);

		if (m_menudepth)
		{
			tm_key(K_ENTER);   /* "run" asks twice */
		}

		stub_video_restarts();

		if (tm_goto("yes, keep it"))
		{
			stub_video_restarts();   /* the question's first frame; it takes no key before that */
			tm_key(K_ENTER);   /* a renderer, a mode or fullscreen (TASK335) */
		}
	}

	for (int i = 0; i < 16 && m_menudepth; i++)
	{
		tm_key(K_ESCAPE);
	}

	T_REQUIRE(m_menudepth == 0);
	stub_video_restarts();
	SZ_Clear(&cmd_text);
}

/* true if a cvar of an item of the page that writes name too has changed */
static qboolean
tm_same_item(const char *page, const char *name)
{
	for (int a = 0; a < tm_nrows; a++)
	{
		for (int b = 0; b < tm_nrows; b++)
		{
			if (tm_rows[a].line == tm_rows[b].line && !strcmp(tm_rows[a].page, page) && !strcmp(tm_rows[a].name, name))
			{
				for (int i = 0; i < tm_ncvars; i++)
				{
					if (!strcmp(tm_cvars[i].name, tm_rows[b].name) &&
						strcmp(Cvar_VariableString(tm_rows[b].name), tm_cvars[i].was))
					{
						return true;
					}
				}
			}
		}
	}

	return false;
}

/* after a key on item i of p: a cvar it changed is saved with its value now, and no other is, but for the rest of an
   item with more than one cvar, a colour's; how many changed */
static int
tm_compare(const tm_page_t *p, int item, const char *renderer)
{
	int changed = 0;

	tm_saved("", true);

	for (int i = 0; i < tm_ncvars; i++)
	{
		const char *now = Cvar_VariableString(tm_cvars[i].name), *saved = tm_saved(tm_cvars[i].name, false);

		const qboolean moved = strcmp(now, tm_cvars[i].was) != 0;

		changed += moved;

		if (moved && (!saved || strcmp(saved, now)))
		{
			t_fail(__FILE__, __LINE__, "%s, item %d (%s%s): %s changed from \"%s\" to \"%s\", config.cfg has \"%s\"",
				p->page, item, renderer, tm_loading ? ", loading" : "", tm_cvars[i].name, tm_cvars[i].was, now,
				saved ? saved : "(no line)");
		}
		else if (saved && !moved && !Cvar_IsPlayerOnly(tm_cvars[i].name) && !tm_same_item(p->page, tm_cvars[i].name))
		{
			t_fail(__FILE__, __LINE__, "%s, item %d (%s): a server's %s \"%s\" is saved, and the key did not change it",
				p->page, item, renderer, tm_cvars[i].name, now);
		}

		for (int r = 0; r < tm_nrows && saved; r++)
		{
			tm_rows[r].reached |= !strcmp(tm_rows[r].name, tm_cvars[i].name) && !strcmp(tm_rows[r].page, p->page);
		}
	}

	return changed;
}

/* the files of the player models, there while a test of this file runs */
static void
tm_skins(qboolean there)
{
	static const char *const skins[] = {"male/tris.md2", "male/grunt.pcx", "male/grunt_i.pcx", "male/major.pcx",
		"male/major_i.pcx", "zoid/tris.md2", "zoid/one.pcx", "zoid/one_i.pcx", "male", "zoid", ""};
	char path[MAX_OSPATH];

	for (size_t i = 0; i < ARRLEN(skins); i++)
	{
		snprintf(path, sizeof(path), "%s/data/baseq2/players/%s", t_tmpdir(), skins[i]);

		if (!there)
		{
			remove(path);
		}
		else if (strchr(skins[i], '.'))
		{
			t_write_file(path + strlen(t_tmpdir()) + 1, "", 0);
		}
	}
}

/* also test_menu_slots.c's */
void tm_setup(void);
void tm_teardown(void);
void tm_see(void);

/* what the suite has in every cvar, and its pointers to four of them, come back after a test of this file */
static cvar_t **const tm_pointers[] = {&cl_run, &crosshair, &vid_fullscreen, &vid_renderer};
static cvar_t *tm_kept[ARRLEN(tm_pointers)];
static struct { cvar_t *var; char *value; int flags; } tm_suite[2048];
static int tm_nsuite;

void
tm_setup(void)
{
	static char map[] = "title\nbase1", *maps[] = {map, NULL};

	stub_pins_run = 0;
	stub_real_menus = true;
	stub_client_cvars();
	tm_audit();
	tm_skins(true);
	tm_nsuite = 0;

	for (size_t i = 0; i < ARRLEN(tm_unsaved); i++)
	{
		/* "begin" sets them: as sv_main.c starts them, for the tests after these */
		Cvar_Get(tm_unsaved[i], !strcmp(tm_unsaved[i], "maxclients") ? "1" : "0", 0);
	}

	for (cvar_t *v = cvar_vars; v; v = v->next)
	{
		T_REQUIRE(tm_nsuite < (int)ARRLEN(tm_suite));
		tm_suite[tm_nsuite].var = v;
		tm_suite[tm_nsuite].value = CopyString(v->string);
		tm_suite[tm_nsuite++].flags = v->flags;
	}

	for (size_t i = 0; i < ARRLEN(tm_pointers); i++)
	{
		tm_kept[i] = *tm_pointers[i];
	}

	for (int i = 0; i < tm_ncvars; i++)
	{
		/* as sdl3.c, the client and the renderers register them */
		Cvar_Get(tm_cvars[i].name, "1", CVAR_ARCHIVE);
	}

	Cvar_Get("r_rt_available", "1", 0);
	Cvar_Set("r_rt_available", "1");
	Cvar_Get("r_metalfx_modes", "15", 0);
	Cvar_Set("r_metalfx_modes", "15");
	Cvar_Get("r_hdr_headroom", "2", 0);
	Cvar_Set("r_hdr_headroom", "2");
	Cvar_Get("vid_preset_saved", "", CVAR_ARCHIVE);
	cl_run = Cvar_Get("cl_run", "1", CVAR_ARCHIVE);
	crosshair = Cvar_Get("crosshair", "1", CVAR_ARCHIVE);
	freelook = Cvar_Get("freelook", "1", CVAR_ARCHIVE);
	gyro_mode = Cvar_Get("gyro_mode", "1", CVAR_ARCHIVE);
	joy_layout = Cvar_Get("joy_layout", "1", CVAR_ARCHIVE);
	joy_pitchspeed = Cvar_Get("joy_pitchspeed", "1", CVAR_ARCHIVE);
	lookstrafe = Cvar_Get("lookstrafe", "1", CVAR_ARCHIVE);
	m_pitch = Cvar_Get("m_pitch", "1", CVAR_ARCHIVE);
	vid_renderer = Cvar_Get("vid_renderer", "metal", CVAR_ARCHIVE);
	vid_fullscreen = Cvar_Get("vid_fullscreen", "1", CVAR_ARCHIVE);
	maplist.data = maps;
	maplist.num = 1;
	tm_loading = TEXT_PLAYER;
	tm_server("t_tm_other", "1");

	Cmd_AddCommand("t_tm_key", tm_KeyNow_f);
	Cmd_AddCommand("t_tm_off", tm_Off_f);
}

/* the page on top is on the screen for long enough: a frame, the next turn of the client, and 250 ms from that */
void
tm_see(void)
{
	M_Draw();
	cls.realtime += 16;
	M_Draw();
	cls.realtime += 251;
	M_Draw();
}

void
tm_teardown(void)
{
	maplist.data = NULL;
	maplist.num = 0;
	stub_real_menus = false;
	vid_loaded_renderer[0] = '\0';
	tm_loading = TEXT_PLAYER;

	for (int i = 0; i < tm_ncvars; i++)
	{
		/* and no name keeps a server's mark */
		tm_line(false, va("set %s x\nset %s y\n", tm_cvars[i].name, tm_cvars[i].name));
	}

	Cmd_RemoveCommand("t_tm_key");
	Cmd_RemoveCommand("t_tm_off");
	tm_skins(false);

	for (int i = 0; i < tm_nsuite; i++)
	{
		if (strcmp(tm_suite[i].var->string, tm_suite[i].value))
		{
			Cvar_FullSet(tm_suite[i].var->name, tm_suite[i].value, tm_suite[i].flags);
		}

		tm_suite[i].var->flags = tm_suite[i].flags;
		Z_Free(tm_suite[i].value);
	}

	for (size_t i = 0; i < ARRLEN(tm_pointers); i++)
	{
		*tm_pointers[i] = tm_kept[i];
	}
}

static const struct { const char *renderer, *hdr; } tm_runs[] = {
	{"mylib", "0"}, {"metal", "0"}, {"metal", "1"},   /* HDR and MetalFX off, and on */
};

/* every item of every page, moved by the player over a server's value: what it changed is saved, and nothing else */
TEST(menu_every_item_over_a_server_value_is_saved)
{
	tm_setup();

	for (size_t n = 0; n < ARRLEN(tm_pages) * ARRLEN(tm_runs) * 2; n++)
	{
		const tm_page_t *p = &tm_pages[n / (ARRLEN(tm_runs) * 2)];
		const char *renderer = tm_runs[(n / 2) % ARRLEN(tm_runs)].renderer, *hdr = tm_runs[(n / 2) % ARRLEN(tm_runs)].hdr;
		int items = 1;

		tm_loading = (n % 2) ? TEXT_BOTH : TEXT_PLAYER;
		/* the touch controls are an iPhone's (TASK384), and an Apple TV has the color space on this page (TASK389) */
		VidRules_SetPlatform((!strcmp(p->page, "s_options_menu") || !strcmp(p->page, "s_touch_menu")) ?
			VIDPLAT_IOS : !strcmp(p->page, "s_adv_menu") ? VIDPLAT_TVOS : VIDPLAT_MAC);

		if (!p->video && (n / 2) % ARRLEN(tm_runs))
		{
			continue;
		}

		for (int i = 0; i < items; i++)
		{
			static const int moves[] = {K_RIGHTARROW, K_LEFTARROW};
			int changed = 0;

			for (size_t k = 0; k < ARRLEN(moves) && !changed; k++)
			{
				menuframework_s *m;
				const menucommon_s *c;

				tm_reset(renderer, hdr);

				if (!tm_open(p))
				{
					tm_leave(p, false);
					break;
				}

				m = M_GetActiveMenu();
				items = m->nitems;
				c = m->items[i];
				m->cursor = i;

				/* the preset is saved whole, also a value that is there (test_gfx_saved.c) */
				if ((c->flags & (QMF_GRAYED | QMF_INACTIVE)) || (c->name && !strcmp(c->name, "graphics preset")) || (c->type != MTYPE_SPINCONTROL &&
						c->type != MTYPE_SLIDER && c->type != MTYPE_FIELD))
				{
					tm_leave(p, false);
					break;
				}

				tm_key(c->type == MTYPE_FIELD ? '0' : moves[k]);
				tm_leave(p, true);
				changed = tm_compare(p, i, renderer);

				if (!changed && k && !tm_in(c->name ? c->name : "", tm_no_cvar, ARRLEN(tm_no_cvar)))
				{
					t_fail(__FILE__, __LINE__, "%s, item %d \"%s\" (%s): the keys changed no cvar of docs/menus/AUDIT.md",
						p->page, i, c->name ? c->name : "", renderer);
				}
			}
		}
	}

	VidRules_SetPlatform(VIDPLAT_MAC);

	for (int r = 0; r < tm_nrows; r++)
	{
		if (!tm_rows[r].reached)
		{
			t_fail(__FILE__, __LINE__, "docs/menus/AUDIT.md: %s on %s is written by no key of this test",
				tm_rows[r].name, tm_rows[r].page);
		}
	}

	tm_teardown();
}

/*
 * The twin walk (TASK379, record 0021): each item that a key can reach from the main menu is moved twice from the same own
 * values, once alone and once with a server's value in every other setting of the menus. What config.cfg holds for the
 * player is the same after both. The items are found by opening every door, the item's own settings are what it changed
 * alone, and a server's value is one that a menu offers: the lowest of them in one run and the highest in another.
 */
enum { TW_DEEP = 6, TW_WROTE = 1, TW_DOOR = 2 };

typedef struct { const menuframework_s *m; char by[TW_DEEP][40]; int depth; } tw_page_t;
typedef struct { cvar_t *var; char own[256], less[256], most[256]; qboolean menu, moved, kept; } tw_var_t;

static tw_page_t tw_pages[64];
static tw_var_t tw_vars[2048];
static struct { const cvar_t *var; qboolean line; char value[256]; } tw_alone[2][2048];
static struct { char page[120], item[120]; int did, config; } tw_items[1024];
static qboolean tw_own[ARRLEN(tw_pages)][MAXMENUITEMS][ARRLEN(tw_vars)];   /* what the first steps of an item change */
static int tw_npages, tw_nvars, tw_nalone[2], tw_nitems, tw_config;

/* the items that no step of the walk makes write a setting that is saved, with the reason; "*": the whole page */
static const struct { const char *page, *items, *why; qboolean maybe; } tw_left[] = {
	{"game", "|easy|medium|hard|hard+|", "a new game: its settings are not saved"},
	{"game", "|save game...|", "no game runs"},
	{"game > load game...", "*", "the command load"},
	{"options", "|reset to defaults|", "lines that wait in the command buffer (menu_reset_is_the_players_beside_a_server)"},
	{"options", "|go to console|", "no setting"},
	{"options > key bindings...", "*", "bindings"},
	{"options > gamepad... > buttons...", "*", "bindings"},
	{"multiplayer >  chat and wave keys...", "*", "bindings"},
	{"options > mouse speed...", "|classic Quake II|gamepad's own|undo the layout|", "bindings"},
	{"options > mouse speed... > WASD and mouse", "*", "bindings"},
	{"options > gamepad... > gyro...", "|calibrate|", "sdl3.c, a stub here"},
	{"multiplayer >  join network server...", "|refresh server list|<no server>|", "the network"},
	{"multiplayer >  start network server...", "|initial map|rules|time limit|frag limit|max players| begin|", "not saved (tm_unsaved)"},
	{"multiplayer >  start network server... >  deathmatch flags...", "*", "dmflags is not saved"},
	{"video", "|go back to|measure speed|apply|", "grey until something was chosen; the walk ends with apply"},
	{"video > fine textures...", "|copy size|write again|MetalFX spatial|VideoToolbox ML|re-release pak0|import models|",
		"the command upscale_textures"},
	{"video > fine textures... > scale2x", "|back|", "no setting"},
	{"video > fine textures... > scale2x > start", "|back|", "no setting"},
	{"video > advanced...", "|showing A|B is the default|set name|save set|load set|set as B|", "files of sets, and the command rt_ab"},
	{"video > advanced... > optimizer...", "|set name|run|cancel|see the result|save the result|", "the command optimize"},
	{"video > MetalFX...", "|fit 3D resolution|", "the command optimize"},
	/* there only after some other tests */
	{"game > mods...", "*", "the command game", true},
	{"video > advanced... > optimizer... > see the result", "*", "the command optimize", true},
};

/* the differences that stand: the item, the setting, and what is saved beside a server's values */
static const struct { const char *item, *var, *value; } tw_stands[] = {
	/* no fault: a server's r_presentation 1 has the effect on, the row says so, and the step goes from there (record 0021,
	   decision 2, point 2) */
	{"video > ray tracing..., \"water reflections\", right", "r_rt_water", "0"},
};
static int tw_stood[ARRLEN(tw_stands)];

static const char *
tw_name(const tw_page_t *p)
{
	static char name[120];

	name[0] = '\0';

	for (int i = 0; i < p->depth; i++)
	{
		Q_strlcat(name, i ? " > " : "", sizeof(name));
		Q_strlcat(name, strncmp(p->by[i], "m_main_", 7) ? p->by[i] : p->by[i] + 7, sizeof(name));
	}

	return p->depth ? name : "main";
}

/* every setting the player's own again, and the others as they were */
static void
tw_reset(void)
{
	for (int i = 0; i < tw_nvars; i++)
	{
		tw_var_t *v = &tw_vars[i];

		if (v->menu && (strcmp(v->var->string, v->own) || Cvar_ServerWrote(v->var->name)))
		{
			tm_line(false, va("set %s x\nset %s \"%s\"\n", v->var->name, v->var->name, v->own));
		}
		else if (!v->menu && strcmp(v->var->string, v->own))
		{
			Cvar_FullSet(v->var->name, v->own, v->var->flags);
		}
	}
}

/* the player's own values that are not tm_base's: the thresholds apart, so that no step has to take the other one along,
   and in the first run, the last row, an effect off, so that one that a write turns on is seen */
static const char *const tw_other[][2] = {
	{"gyro_accel_lower_thresh", "20"}, {"gyro_accel_upper_thresh", "100"}, {"r_rt_water", "0"},
};

/* the settings, and a value of the player's for each that a menu writes */
static void
tw_start(const char *renderer, const char *hdr)
{
	tm_reset(renderer, hdr);
	tw_nvars = tw_npages = 0;

	for (cvar_t *var = cvar_vars; var; var = var->next)
	{
		tw_var_t *v = &tw_vars[tw_nvars++];

		T_REQUIRE(tw_nvars < (int)ARRLEN(tw_vars));
		memset(v, 0, sizeof(*v));
		v->var = var;
		var->flags &= strncmp(var->name, "t_", 2) ? ~0 : ~CVAR_ARCHIVE;   /* another test's, with a word for each on the console */

		for (int i = 0; i < tm_ncvars; i++)
		{
			v->menu |= !strcmp(tm_cvars[i].name, var->name);
		}

		Q_strlcpy(v->own, var->string, sizeof(v->own));

		for (size_t i = 0; i < ARRLEN(tw_other) - (tw_config != 0); i++)
		{
			if (!strcmp(var->name, tw_other[i][0]))
			{
				Q_strlcpy(v->own, tw_other[i][1], sizeof(v->own));
			}
		}

		if (!strcmp(var->name, "r_presentation"))
		{
			strcpy(v->less, "1");   /* an older build's, which no item offers any more (LightOwn) */
			strcpy(v->most, "1");
		}
	}

	tm_line(false, va("set vid_renderer x\nset vid_renderer %s\n", renderer));
	tw_reset();
}

/* the item of the page on top, with the cursor on it; NULL where it is not there, or no key moves it */
static menucommon_s *
tw_goto(const char *name, int at)
{
	menuframework_s *m = M_GetActiveMenu();

	for (int i = -1; m && i < m->nitems; i++)
	{
		const int k = (i < 0) ? at : i;
		menucommon_s *c = (k < m->nitems) ? m->items[k] : NULL;

		if (c && !strcmp(c->name ? c->name : "", name))
		{
			m->cursor = k;
			return (c->flags & (QMF_GRAYED | QMF_INACTIVE)) ? NULL : c;
		}
	}

	return NULL;
}

/* a popup ends with time, or takes the next key */
static void
tw_key(int key)
{
	Menu_ClosePopup(&m_popup);
	tm_key(key);
}

static qboolean
tw_open(const tw_page_t *p)
{
	T_REQUIRE(m_menudepth == 0);
	tm_Menu_Main_f();

	for (int i = 0; i < p->depth; i++)
	{
		tm_goto(p->by[i]);   /* a door opens also where its value is grey */
		tw_key(K_ENTER);
	}

	tm_see();

	return M_GetActiveMenu() == p->m;
}

static void
tw_leave(qboolean commit)
{
	static const char *const commits[] = {"apply", " begin", "run"};
	tm_page_t p = {""};

	for (size_t i = 0; i < ARRLEN(commits) && commit && !p.commit; i++)
	{
		p.commit = tm_goto(commits[i]) ? commits[i] : NULL;
	}

	tm_leave(&p, commit);
}

/* key on the item, and out of the menu: false where the item cannot be moved */
static qboolean
tw_step(const tw_page_t *p, const char *name, int at, int key)
{
	const menucommon_s *c = tw_open(p) ? tw_goto(name, at) : NULL;

	if (c)
	{
		tw_key(key);

		if (key == K_ENTER && M_GetActiveMenu() == p->m && !menukeyitem_bind)
		{
			tw_key(key);   /* some ask first */
		}

		tm_see();
	}

	tw_leave(c && key != K_ENTER);

	return c != NULL;
}

/* what the keys on an item gave is what a server may write, and with own the item's; false if nothing of it is new */
static qboolean
tw_offers(qboolean *own)
{
	qboolean fresh = false;

	for (int i = 0; i < tw_nvars; i++)
	{
		tw_var_t *v = &tw_vars[i];
		const char *now = v->var->string;

		if (v->menu && strcmp(now, v->own))
		{
			const qboolean less = !v->less[0] || atof(now) < atof(v->less), most = !v->most[0] || atof(now) > atof(v->most);

			fresh |= less || most;

			if (own)
			{
				own[i] = true;
			}

			if (less)
			{
				Q_strlcpy(v->less, now, sizeof(v->less));
			}

			if (most)
			{
				Q_strlcpy(v->most, now, sizeof(v->most));
			}
		}
	}

	return fresh;
}

/* the pages behind the doors of p, and what its items offer */
static void
tw_look(int page)
{
	int items = 1;

	memset(tw_own[page], 0, sizeof(tw_own[page]));

	for (int i = 0; i < items; i++)
	{
		for (int key = 0; key < 3; key++)
		{
			const tw_page_t *p = &tw_pages[page];
			const menuframework_s *m;
			const menucommon_s *c;

			tw_reset();
			T_REQUIRE(tw_open(p));
			items = p->m->nitems;
			c = (i < items) ? p->m->items[i] : NULL;
			M_GetActiveMenu()->cursor = i;

			if (!c || c->type == MTYPE_SEPARATOR || (c->flags & QMF_INACTIVE) || (key && c->type != MTYPE_SLIDER && c->type != MTYPE_SPINCONTROL))
			{
				tw_leave(false);
				break;
			}

			/* to the end of a slider, and round a list. Its own are the settings of the first steps: a color is three, and one
			   step may change one of them. Further on, one threshold takes the other along, which is another item's */
			for (int n = 0, step = 0; key && n < 8; n++, step++)
			{
				tw_key((key == 1) ? K_LEFTARROW : K_RIGHTARROW);
				n = tw_offers((step < 3) ? tw_own[page][i] : NULL) ? -1 : n;
			}

			if (!key)
			{
				tw_key((c->type == MTYPE_FIELD) ? '0' : K_ENTER);
				m = M_GetActiveMenu();

				for (int k = 0; k < tw_npages && m; k++)
				{
					m = (tw_pages[k].m == m) ? NULL : m;
				}

				if (m && p->depth < TW_DEEP)
				{
					T_REQUIRE(tw_npages < (int)ARRLEN(tw_pages));
					tw_pages[tw_npages] = *p;
					tw_pages[tw_npages].m = m;
					Q_strlcpy(tw_pages[tw_npages].by[tw_pages[tw_npages].depth++], c->name ? c->name : "", sizeof(p->by[0]));
					tw_npages++;
				}
			}

			tw_leave(c->type != MTYPE_ACTION);
			tw_offers(key ? NULL : tw_own[page][i]);
		}
	}
}

/* a server's value over the player's own, but in a setting of the item's */
static qboolean
tw_write(const tw_var_t *v, qboolean most)
{
	if (!v->less[0] || v->moved || Cvar_IsPlayerOnly(v->var->name))
	{
		return false;
	}

	tm_line(true, va("set %s \"%s\"\n", v->var->name, most ? v->most : v->less));
	T_CHECK(Cvar_ServerWrote(v->var->name));

	return true;
}

static void
tw_serve(qboolean most)
{
	tw_reset();

	for (int i = 0; i < tw_nvars; i++)
	{
		if (!tw_vars[i].kept)
		{
			tw_write(&tw_vars[i], most);
		}
	}
}

/* what config.cfg holds now is in tw_alone, or is compared with it */
static void
tw_saved(int key, qboolean compare, const char *what, qboolean most)
{
	static char told[16384];
	const char *at = tm_file + 1;
	const cvar_t *var = cvar_vars;
	int n = 0;

	tm_saved("", true);

	for (; var; var = var->next)
	{
		const size_t len = strlen(var->name) + 6;
		const qboolean line = !strncmp(at, va("set %s \"", var->name), len);
		char value[256] = "";

		if (line)
		{
			Q_strlcpy(value, at + len, Q_min(strcspn(at + len, "\"") + 1, sizeof(value)));
			at += strcspn(at, "\n") + 1;
		}

		if (!compare)
		{
			T_REQUIRE(n < (int)ARRLEN(tw_alone[0]));
			tw_alone[key][n].var = var;
			tw_alone[key][n].line = line;
			Q_strlcpy(tw_alone[key][n].value, value, sizeof(tw_alone[key][n].value));
			tw_nalone[key] = ++n;
			continue;
		}

		if (n == tw_nalone[key] || tw_alone[key][n].var != var)
		{
			continue;   /* made since */
		}

		/* no line is right only while a server's value is in force, with the player's own under it */
		if (!line && Cvar_ServerWrote(var->name))
		{
			Q_strlcpy(value, Cvar_OwnString(var->name), sizeof(value));
		}

		if ((line != tw_alone[key][n].line && !Cvar_ServerWrote(var->name)) || (tw_alone[key][n].line && strcmp(value, tw_alone[key][n].value)))
		{
			const char *say = va("%s: the player's %s is \"%s\"", what, var->name, tw_alone[key][n].line ? tw_alone[key][n].value : "(no line)");

			qboolean stands = false;

			for (size_t i = 0; i < ARRLEN(tw_stands); i++)
			{
				if (!strncmp(what, tw_stands[i].item, strlen(tw_stands[i].item)) && !strcmp(var->name, tw_stands[i].var) &&
					!strcmp(value, tw_stands[i].value))
				{
					tw_stood[i]++;
					stands = true;
				}
			}

			if (!stands && !strstr(told, say))
			{
				Q_strlcat(told, say, sizeof(told));
				t_fail(__FILE__, __LINE__, "%s, and \"%s\" with a server's %s value in every other setting", say,
					(line || Cvar_ServerWrote(var->name)) ? value : "(no line)", most ? "highest" : "lowest");
			}
		}

		n++;
	}
}

/* what was seen of the item, by the page's and its name, in this run or one before it */
static int *
tw_did(const char *page, const char *item)
{
	int i = 0;

	while (i < tw_nitems && (strcmp(tw_items[i].page, page) || strcmp(tw_items[i].item, item)))
	{
		i++;
	}

	T_REQUIRE(i < (int)ARRLEN(tw_items));

	if (i == tw_nitems)
	{
		Q_strlcpy(tw_items[i].page, page, sizeof(tw_items[0].page));
		Q_strlcpy(tw_items[i].item, item, sizeof(tw_items[0].item));
		tw_items[tw_nitems++].did = 0;
	}

	if (!(tw_items[i].did & TW_WROTE))
	{
		tw_items[i].config = tw_config;
	}

	/* walked in an earlier run: not again */
	return (tw_items[i].config != tw_config) ? NULL : &tw_items[i].did;
}

static qboolean
tw_reached(const tw_page_t *p, const char *name, int at)
{
	const qboolean there = tw_open(p) && tw_goto(name, at);

	tw_leave(false);

	return there;
}

static void
tw_twins(const tw_page_t *p, const char *name, int at, const int *keys, int nkeys)
{
	int *did = tw_did(tw_name(p), name);
	char what[200];

	if (!did)
	{
		return;
	}

	for (int i = 0; i < tw_nvars; i++)
	{
		tw_vars[i].moved = tw_own[p - tw_pages][at][i];
		tw_vars[i].kept = false;
	}

	/* and what one key changes that is written as the page is left */
	for (int k = 0; k < nkeys; k++)
	{
		tw_reset();

		if (!tw_step(p, name, at, keys[k]))
		{
			return;
		}

		tw_saved(k, false, "", false);

		for (int i = 0; i < tw_nvars; i++)
		{
			const qboolean moved = strcmp(tw_vars[i].var->string, tw_vars[i].own) != 0;

			tw_vars[i].moved |= moved;
			*did |= (moved && (tw_vars[i].var->flags & CVAR_ARCHIVE)) ? TW_WROTE : 0;
		}
	}

	for (int k = 0; k < nkeys * 2; k++)
	{
		const int key = keys[k % nkeys], most = k / nkeys;

		Com_sprintf(what, sizeof(what), "%s, \"%s\", %s", tw_name(p), name, (key == K_LEFTARROW) ? "left" :
			(key == K_RIGHTARROW) ? "right" : (key == K_ENTER) ? "Enter" : "a letter");

		for (int i = 0; i < tw_nvars && k == nkeys; i++)
		{
			tw_vars[i].kept = false;
		}

		tw_serve(most);

		if (!tw_step(p, name, at, key))
		{
			/* a server's value greys it: such a one stays the player's here */
			tw_reset();

			for (int i = 0; i < tw_nvars; i++)
			{
				tw_vars[i].kept = tw_write(&tw_vars[i], most) && !tw_reached(p, name, at);

				if (tw_vars[i].kept)
				{
					tm_line(false, va("set %s x\nset %s \"%s\"\n", tw_vars[i].var->name, tw_vars[i].var->name, tw_vars[i].own));
				}
			}

			tw_serve(most);

			if (!tw_step(p, name, at, key))
			{
				t_fail(__FILE__, __LINE__, "%s: not to be moved beside a server's values", what);
				continue;
			}
		}

		tw_saved(k % nkeys, true, what, most);
	}
}

static void
tw_page(int page)
{
	const tw_page_t *p = &tw_pages[page];
	int items = 1;

	for (int k = 0; k < items; k++)
	{
		const menucommon_s *c;
		char name[sizeof(p->by[0])];
		int type, *did;

		tw_reset();
		T_REQUIRE(tw_open(p));
		items = p->m->nitems;
		c = (k < items) ? p->m->items[k] : NULL;
		type = (!c || c->type == MTYPE_SEPARATOR || (c->flags & QMF_INACTIVE)) ? MTYPE_SEPARATOR : c->type;
		Q_strlcpy(name, (c && c->name) ? c->name : "", sizeof(name));
		tw_leave(false);

		if (type == MTYPE_SLIDER || type == MTYPE_SPINCONTROL)
		{
			tw_twins(p, name, k, (const int[]){K_LEFTARROW, K_RIGHTARROW}, 2);
		}
		else if (type != MTYPE_SEPARATOR)
		{
			tw_twins(p, name, k, (const int[]){(type == MTYPE_FIELD) ? '0' : K_ENTER}, 1);

			for (int d = page + 1; d < tw_npages && (did = tw_did(tw_name(p), name)); d++)
			{
				const tw_page_t *q = &tw_pages[d];

				*did |= (q->depth == p->depth + 1 && !strcmp(q->by[p->depth], name) &&
					!memcmp(q->by, p->by, p->depth * sizeof(p->by[0]))) ? TW_DOOR : 0;
			}
		}
	}
}

static void
tw_walk(void *unused)
{
	/* an item that wrote something in one run is not walked again in the next */
	static const struct { int platform, run; } on[] = {
		{VIDPLAT_MAC, 2}, {VIDPLAT_MAC, 1}, {VIDPLAT_MAC, 0}, {VIDPLAT_IOS, 2}, {VIDPLAT_TVOS, 1}, {VIDPLAT_VISIONOS, 2},
	};
	int wrote = 0, doors = 0, left = 0, pages = 0;
	const menuframework_s *seen[ARRLEN(tw_pages)];
	qboolean offered[TM_MAXCVARS] = {false}, used[ARRLEN(tw_left)] = {false};

	/* a GPU of no known speed. With one that was measured, a preset is chosen for the size of the frame, and where a server
	   has a part in that size, for one that is not known (GfxSizeKnown): it may be a lighter one then, on purpose */
	Cvar_Get("r_gpu", "", 0);
	Cvar_Set("r_gpu", "");
	Cvar_Get(VIDGFX_SPEED_CVAR, "", CVAR_ARCHIVE);
	Cvar_Set(VIDGFX_SPEED_CVAR, "");
	tm_setup();
	viddef.width = 640;
	viddef.height = 480;
	tw_nitems = 0;
	memset(tw_stood, 0, sizeof(tw_stood));

	for (tw_config = 0; tw_config < (int)ARRLEN(on); tw_config++)
	{
		VidRules_SetPlatform(on[tw_config].platform);
		tw_start(tm_runs[on[tw_config].run].renderer, tm_runs[on[tw_config].run].hdr);
		tm_Menu_Main_f();
		tw_pages[tw_npages].depth = 0;
		tw_pages[tw_npages++].m = M_GetActiveMenu();
		tw_leave(false);

		for (int i = 0; i < tw_npages; i++)
		{
			int k = 0;

			tw_look(i);

			while (k < pages && seen[k] != tw_pages[i].m)
			{
				k++;
			}

			T_REQUIRE(k < (int)ARRLEN(seen));
			seen[k] = tw_pages[i].m;
			pages += k == pages;
		}

		for (int i = 0; i < tw_nvars * tm_ncvars; i++)
		{
			const tw_var_t *v = &tw_vars[i / tm_ncvars];

			offered[i % tm_ncvars] |= v->less[0] && !strcmp(tm_cvars[i % tm_ncvars].name, v->var->name);
		}

		for (int i = 0; i < tw_npages; i++)
		{
			tw_page(i);
		}
	}

	for (int i = 0; i < tw_nitems; i++)
	{
		const char *page = tw_items[i].page, *item = tw_items[i].item;
		char word[sizeof(tw_items[0].item) + 2];
		qboolean listed = false;

		wrote += (tw_items[i].did & TW_WROTE) != 0;
		doors += tw_items[i].did == TW_DOOR;
		left += !tw_items[i].did;
		Com_sprintf(word, sizeof(word), "|%s|", item);

		for (size_t k = 0; k < ARRLEN(tw_left); k++)
		{
			const qboolean here = !strcmp(tw_left[k].page, page) && (tw_left[k].items[0] == '*' || strstr(tw_left[k].items, word));

			listed |= here;
			used[k] |= here;
		}

		if (listed ? (tw_items[i].did & TW_WROTE) : !tw_items[i].did)
		{
			t_fail(__FILE__, __LINE__, "%s, \"%s\": %s", page, item, listed ? "it is in tw_left, and the walk moves it" :
				"the walk made it write no setting, and tw_left has no reason for it");
		}
	}

	for (size_t i = 0; i < ARRLEN(tw_left); i++)
	{
		if (!used[i] && !tw_left[i].maybe)
		{
			t_fail(__FILE__, __LINE__, "tw_left has %s, \"%s\", which the walk did not find", tw_left[i].page, tw_left[i].items);
		}
	}

	for (int i = 0; i < tm_ncvars; i++)
	{
		if (!offered[i])
		{
			t_fail(__FILE__, __LINE__, "no key gave a value of %s that a server could write", tm_cvars[i].name);
		}
	}

	printf("twin walk: %d pages, %d items walked, %d doors, %d not walked (tw_left)\n", pages, wrote, doors, left);
	T_CHECK(wrote > 80);

	for (size_t i = 0; i < ARRLEN(tw_stands); i++)
	{
		if (!tw_stood[i])
		{
			t_fail(__FILE__, __LINE__, "%s%s: no difference any more, take the row out of tw_stands", tw_stands[i].item, tw_stands[i].var);
		}
	}

}

/* in a process of its own: it presses all that a player can, and leaves nothing of it to the tests after it */
TEST(menu_every_item_twice_beside_a_servers_values)
{
	static char out[1 << 20];
	const unsigned timeout = t_child_timeout;
	const char *numbers;

	t_child_timeout = 120;   /* 14 s with the sanitizers on an M6 */
	T_EQ_INT(t_expect_exit(tw_walk, NULL, out, sizeof(out)), 0);
	t_child_timeout = timeout;
	numbers = strstr(out, "twin walk: ");
	T_REQUIRE(numbers != NULL);
	printf("%s", numbers);
}

/* the engine registers none of the cvars left out above as saved */
TEST(menu_unsaved_cvars_are_not_archived)
{
	for (size_t i = 0; i < ARRLEN(tm_unsaved); i++)
	{
		for (const cvar_t *v = cvar_vars; v; v = v->next)
		{
			T_CHECK(strcmp(v->name, tm_unsaved[i]) || !(v->flags & CVAR_ARCHIVE));
		}
	}
}

/* values that the pages show cut, rounded or as something else */
static const char *const tm_odd[][2] = {
	{"name", "a name longer than the field for it is"}, {"hostname", "a host name longer than its field"},
	{"skin", "nobody/nothing"}, {"hand", "7"}, {"rate", "1234"}, {"r_anisotropic", "5"},
	{"r_mode", "99"}, {"fov", "91.5"}, {"r_hudscale", "1.25"}, {"r_vsync", "3"}, {"gyro_mode", "9"},
	{"optimize_rank", "hdr hdr"}, {"optimize_target", "a target longer than its field"},
	{"adr0", "$rcon_password"}, {"adr8", "a.name.of.a.server.that.is.very.long.example.org:27910"},
};

/* a page opened and left: nothing of a server's is saved, and everything of the player's is, as it was */
TEST(menu_opened_and_left_saves_nothing_of_a_servers)
{
	tm_setup();

	for (size_t n = 0; n < ARRLEN(tm_pages) * ARRLEN(tm_runs) * 3; n++)
	{
		const tm_page_t *p = &tm_pages[n / (ARRLEN(tm_runs) * 3)];
		const char *renderer = tm_runs[(n / 3) % ARRLEN(tm_runs)].renderer;

		tm_reset(renderer, tm_runs[(n / 3) % ARRLEN(tm_runs)].hdr);

		for (size_t i = 0; i < ARRLEN(tm_odd) && n % 3 == 1; i++)
		{
			tm_server(tm_odd[i][0], tm_odd[i][1]);
		}

		for (int i = 0; i < tm_ncvars && n % 3 == 2; i++)
		{
			tm_line(false, va("set %s x\nset %s \"%s\"\n", tm_cvars[i].name, tm_cvars[i].name, tm_cvars[i].was));
		}

		if (tm_open(p))
		{
			tm_key(K_DOWNARROW);
			tm_key(K_UPARROW);
		}

		tm_leave(p, false);
		tm_saved("", true);

		for (int i = 0; i < tm_ncvars; i++)
		{
			const char *saved = tm_saved(tm_cvars[i].name, false), *want =
				(n % 3 == 2 || Cvar_IsPlayerOnly(tm_cvars[i].name)) ? tm_cvars[i].was : NULL;

			if (!saved != !want || (saved && strcmp(saved, want)))
			{
				t_fail(__FILE__, __LINE__, "%s (%s) opened and left: config.cfg has %s \"%s\", want \"%s\"", p->page,
					renderer, tm_cvars[i].name, saved ? saved : "(no line)", want ? want : "(no line)");
			}
		}
	}

	tm_teardown();
}

/* an item writes as it moves: that one is saved, with no "apply", and what the page shows rounded of the others is as a
   server wrote it, after "apply" too */
TEST(menu_an_item_writes_itself_alone)
{
	static const tm_page_t video = {"s_video_menu", M_Menu_Video_f, {NULL}, "apply"};

	tm_setup();
	tm_reset("mylib", "0");
	tm_server("r_anisotropic", "5");
	tm_server("r_hudscale", "1.25");
	T_REQUIRE(tm_open(&video) && tm_goto("vertical sync"));
	tm_key(K_LEFTARROW);
	tm_leave(&video, true);
	tm_saved("", true);
	T_EQ_STR(Cvar_VariableString("r_vsync"), "0");
	T_EQ_STR(tm_saved("r_vsync", false), "0");
	T_EQ_STR(Cvar_VariableString("r_anisotropic"), "5");
	T_CHECK(tm_saved("r_anisotropic", false) == NULL);
	T_EQ_STR(Cvar_VariableString("r_hudscale"), "1.25");
	T_CHECK(tm_saved("r_hudscale", false) == NULL);

	/* the item moved and moved back: the player chose what it shows */
	T_REQUIRE(tm_open(&tm_pages[15]) && tm_goto("anisotropy"));
	tm_key(K_RIGHTARROW);
	tm_key(K_LEFTARROW);
	tm_leave(&tm_pages[15], false);
	T_EQ_STR(tm_saved("r_anisotropic", true), "4");

	/* and a line of a server's own takes a value back */
	tm_server("r_vsync", "2");
	T_CHECK(tm_saved("r_vsync", true) == NULL);

	/* a server writes the renderer while the page shows the one it wrote before: "apply" leaves it, unsaved */
	T_REQUIRE(tm_open(&video));
	tm_server("vid_renderer", "mylib");
	tm_leave(&video, true);
	T_EQ_STR(Cvar_VariableString("vid_renderer"), "mylib");
	T_CHECK(tm_saved("vid_renderer", true) == NULL);
	tm_teardown();
}

/* a text field over a server's text: what the player made of it is saved, but for a rest of the server's that does
   something in a line */
TEST(menu_text_over_a_servers)
{
	static const struct { const char *server, *keys, *text; qboolean saved; } rows[] = {
		{"abc", "", "abc", false},
		{"abc", "d", "abcd", true},
		{"abc", "d\b", "abc", false},           /* as it was */
		{"", "x", "x", true},
		{"$rate", "x", "$ratex", false},
		{"a$b", "\b\bc", "ac", true},
		{"t_tm_key a", "b", "t_tm_key ab", false},
		{"T_TM_KEY a", "b", "T_TM_KEY ab", false},
		{" t_tm_key", " ", " t_tm_key ", false},
		{"t_tm_ke", "y", "t_tm_key", false},     /* a command by the last key */
		{"t_tm_alias a", "b", "t_tm_alias ab", false},
		{"rate 1", "0", "rate 10", false},
		{"map a", "b", "map ab", false},         /* a command of Cmd_AddLocalCommand (FIX455) */
		{"a;b", "c", "a;bc", false},
		{"a rate", "x", "a ratex", true},
		{"$rate", "\b\b\b\b\b$x", "$x", true},   /* emptied: the player typed it all */
		{"rate 1", "\b\b\b\b\b\brate", "rate", true},
	};

	tm_setup();
	tm_line(false, "alias t_tm_alias \"wait\"\n");

	for (size_t i = 0; i < ARRLEN(rows) * 3; i++)
	{
		const char *cvar = (i % 3) ? "adr0" : "name", *saved;
		const tm_page_t *p = (i % 3) ? &tm_pages[6] : &tm_pages[4];
		int n = i / 3;

		if (!(i % 3) && strchr(rows[n].server, ';'))
		{
			continue;   /* a name with a ';' is refused */
		}

		tm_reset("mylib", "0");
		tm_server(cvar, rows[n].server);
		T_REQUIRE(tm_open(p));
		M_GetActiveMenu()->cursor = 0;

		for (const char *k = rows[n].keys; *k; k++)
		{
			tm_key(*k == '\b' ? K_BACKSPACE : *k);
		}

		if (i % 3 == 2)
		{
			/* a server's line closes the menu */
			tm_line_now(TEXT_SERVER, "t_tm_off");
		}

		tm_leave(p, false);
		saved = tm_saved(cvar, true);
		T_EQ_STR(Cvar_VariableString(cvar), rows[n].text);

		if (rows[n].saved)
		{
			T_EQ_STR(saved ? saved : "(no line)", rows[n].text);
		}
		else
		{
			T_CHECK(saved == NULL);
			T_CHECK(Cvar_ServerWrote(cvar));
		}
	}

	tm_line(false, "unalias t_tm_alias\n");

	/* words of the player's, out of a file that a server had run, stay theirs in a text that is a server's (FIX456) */
	tm_reset("mylib", "0");
	Cvar_SetBack("adr0", "rate 1", TEXT_LINE);
	T_REQUIRE(tm_open(&tm_pages[6]));
	M_GetActiveMenu()->cursor = 0;
	tm_key('0');
	tm_leave(&tm_pages[6], false);
	T_EQ_STR(Cvar_VariableString("adr0"), "rate 10");
	T_EQ_INT(Cvar_ServerWrote("adr0"), TEXT_LINE);
	tm_teardown();
}

/*
 * A value of the game that runs here is a server's for every item: it is not saved, and what the player makes of it is,
 * by the rules above. Left alone it stays that game's. A text that is not the player's in full is put back as another
 * server's, the owner that may do less (FIX455).
 */
TEST(menu_over_the_running_games_values)
{
	static const struct { int page; const char *item, *cvar, *game; int key; const char *saved; int owner; } rows[] = {
		{0, "mouse speed...", "sensitivity", "5", K_RIGHTARROW, "5.500000", TEXT_PLAYER},
		{3, "turn speed", "gyro_yawsensitivity", "-2", K_RIGHTARROW, "2.100000", TEXT_PLAYER},
		{12, "invert look", "m_pitch", "5000", K_RIGHTARROW, "-1", TEXT_PLAYER},
		{8, "vertical sync", "r_vsync", "1", K_LEFTARROW, "0", TEXT_PLAYER},
		{8, "vertical sync", "r_anisotropic", "5", K_LEFTARROW, NULL, TEXT_GAME},   /* shown rounded, not moved */
		{4, NULL, "name", "abc", 'd', "abcd", TEXT_PLAYER},
		{4, NULL, "name", "map a", 'b', NULL, TEXT_BOTH},
		{4, NULL, "name", "map a", 0, NULL, TEXT_GAME},
		{4, NULL, "skin", "male/major", 0, NULL, TEXT_GAME},
		{4, NULL, "skin", "nobody/nothing", 0, NULL, TEXT_BOTH},   /* the page shows another one */
	};

	static const int loading[] = { TEXT_PLAYER, TEXT_GAME, TEXT_BOTH };

	tm_setup();

	for (size_t i = 0; i < ARRLEN(rows) * 3; i++)
	{
		const int n = i / 3;
		const tm_page_t *p = &tm_pages[rows[n].page];
		const char *saved;

		tm_reset("mylib", "0");
		tm_game(rows[n].cvar, rows[n].game);
		tm_loading = loading[i % 3];
		T_REQUIRE(tm_open(p));

		if (rows[n].item)
		{
			T_REQUIRE(tm_goto(rows[n].item));
		}
		else
		{
			M_GetActiveMenu()->cursor = 0;
		}

		if (rows[n].key)
		{
			tm_key(rows[n].key);
		}

		tm_leave(p, true);
		saved = tm_saved(rows[n].cvar, true);

		if ((saved != NULL) != (rows[n].saved != NULL) || (saved && strcmp(saved, rows[n].saved)) ||
			Cvar_ServerWrote(rows[n].cvar) != rows[n].owner)
		{
			t_fail(__FILE__, __LINE__, "%s \"%s\" of the running game's, key %d in a line of %d: config.cfg has \"%s\", "
				"owner %d", rows[n].cvar, rows[n].game, rows[n].key, tm_loading, saved ? saved : "(no line)",
				Cvar_ServerWrote(rows[n].cvar));
		}
	}

	/* a skin whose image has a name that a line takes apart, in the file's own spelling when the page is left: the
	   game's still, and not another server's own words, which that server could have sent (FIX456) */
	t_write_file("data/baseq2/players/male/a$b.pcx", "", 0);
	t_write_file("data/baseq2/players/male/a$b_i.pcx", "", 0);
	tm_reset("mylib", "0");
	tm_loading = TEXT_PLAYER;
	tm_game("skin", "male/A$B");
	T_REQUIRE(tm_open(&tm_pages[4]));
	tm_leave(&tm_pages[4], false);
	remove(va("%s/data/baseq2/players/male/a$b.pcx", t_tmpdir()));
	remove(va("%s/data/baseq2/players/male/a$b_i.pcx", t_tmpdir()));
	T_EQ_STR(Cvar_VariableString("skin"), "male/a$b");
	T_EQ_INT(Cvar_ServerWrote("skin"), TEXT_BOTH);
	T_CHECK(tm_saved("skin", true) == NULL);
	tm_teardown();
}

/* the line of a menu that starts a level is the player's, whoever's line runs when the key is read: map, a command of
   Cmd_AddLocalCommand, says that there is no such level here (FIX455, FIX457) */
TEST(menu_starts_a_level_during_a_servers_line)
{
	tm_setup();

	static const int loading[] = { TEXT_PLAYER, TEXT_GAME, TEXT_BOTH };

	for (size_t i = 0; i < ARRLEN(loading); i++)
	{
		tm_reset("mylib", "0");
		T_REQUIRE(tm_open(&tm_pages[7]) && tm_goto(" begin"));
		tm_loading = loading[i];
		t_console_reset();
		tm_key(K_ENTER);
		Cbuf_Execute();
		T_CONSOLE_HAS("Can't find maps/base1.bsp");
		T_CHECK(!strstr(t_console(), "refused"));
		T_EQ_INT(m_menudepth, 0);
	}

	tm_teardown();
}

/* TASK379: what the player chooses for a new game is theirs, over a server's values (M5, M6 of the page of TASK379):
   the skill at once, also in a running game, and what waits for the next game (maxclients, say) once it is taken */
TEST(menu_the_choices_for_a_new_game_are_the_players)
{
	static const struct { void (*open)(void); const char *item; int key; const char *cvars[8], *values[8]; } rows[] = {
		{M_Menu_Game_f, "easy", K_ENTER, {"skill", "deathmatch", "coop"}, {"0", "0", "0"}},
		{M_Menu_Game_f, "medium", K_ENTER, {"skill", "deathmatch", "coop"}, {"1", "0", "0"}},
		{M_Menu_Game_f, "hard", K_ENTER, {"skill", "deathmatch", "coop"}, {"2", "0", "0"}},
		{M_Menu_Game_f, "hard+", K_ENTER, {"skill", "deathmatch", "coop"}, {"3", "0", "0"}},
		{M_Menu_DMOptions_f, "falling damage", K_LEFTARROW, {"dmflags"}, {"24"}},	/* the server's 16 and the item's 8 */
		{M_Menu_StartServer_f, " begin", K_ENTER,
			{"maxclients", "timelimit", "fraglimit", "singleplayer", "deathmatch", "coop"}, {"6", "6", "6", "0", "1", "0"}},
	};
	static const char *const latched[] = {"skill", "maxclients", "deathmatch", "coop", "singleplayer"};
	const int state = Com_ServerState();

	/* what these tests start with, a server's line that runs as the key is read, or no game here */
	for (size_t i = 0; i < ARRLEN(rows) * 2 * 2; i++)
	{
		const int n = i / 4;
		const tm_page_t page = {"", rows[n].open};
		int flags[ARRLEN(latched)];

		tm_setup();
		Cvar_Get("dmflags", "0", 0);

		for (int k = 0; k < 8 && rows[n].cvars[k]; k++)
		{
			const char *name = rows[n].cvars[k];

			Cvar_Get(name, "1", 0);
			tm_server(name, !strcmp(name, "dmflags") ? "16" : !strcmp(name, "deathmatch") ? "1" :
				!strcmp(name, "coop") ? "0" : !strcmp(name, "skill") && n < 4 ? "5" : "6");
		}

		for (size_t k = 0; k < ARRLEN(latched); k++)
		{
			cvar_t *var = Cvar_Get(latched[k], "0", 0);

			flags[k] = var->flags;
			var->flags |= CVAR_LATCH;
		}

		Com_SetServerState((i & 1) ? 2 : 0);	/* ss_game or ss_dead of server.h */
		T_REQUIRE(tm_open(&page) && tm_goto(rows[n].item));
		tm_loading = (i & 2) ? TEXT_BOTH : TEXT_PLAYER;
		tm_key(rows[n].key);
		tm_loading = TEXT_PLAYER;

		if (n < 4)
		{
			T_EQ_STR(Cvar_VariableString("skill"), rows[n].values[0]);
			T_EQ_INT(Cvar_ServerWrote("skill"), TEXT_PLAYER);
		}

		tm_leave(&page, false);
		Cvar_GetLatchedVars();

		for (int k = 0; k < 8 && rows[n].cvars[k]; k++)
		{
			const char *name = rows[n].cvars[k];

			if (strcmp(Cvar_VariableString(name), rows[n].values[k]) || Cvar_ServerWrote(name))
			{
				t_fail(__FILE__, __LINE__, "\"%s\" in state %d: %s is \"%s\", want \"%s\", owner %d", rows[n].item,
					Com_ServerState(), name, Cvar_VariableString(name), rows[n].values[k], Cvar_ServerWrote(name));
			}
		}

		Com_SetServerState(state);

		for (size_t k = 0; k < ARRLEN(latched); k++)
		{
			Cvar_FindVar(latched[k])->flags = flags[k];
		}

		tm_teardown();
	}
}

/* the items of the deathmatch flags page, each with its bits, and what it shows without one; "teamplay" has two bits */
static const struct { const menulist_s *box; int bits; int clear; } tm_flags[] = {
	{&s_falls_box, DF_NO_FALLING, 1}, {&s_weapons_stay_box, DF_WEAPONS_STAY, 0},
	{&s_instant_powerups_box, DF_INSTANT_ITEMS, 0}, {&s_powerups_box, DF_NO_ITEMS, 1},
	{&s_health_box, DF_NO_HEALTH, 1}, {&s_armor_box, DF_NO_ARMOR, 1}, {&s_spawn_farthest_box, DF_SPAWN_FARTHEST, 0},
	{&s_samelevel_box, DF_SAME_LEVEL, 0}, {&s_force_respawn_box, DF_FORCE_RESPAWN, 0},
	{&s_teamplay_box, DF_SKINTEAMS | DF_MODELTEAMS, 0}, {&s_allow_exit_box, DF_ALLOW_EXIT, 0},
	{&s_infinite_ammo_box, DF_INFINITE_AMMO, 0}, {&s_fixed_fov_box, DF_FIXED_FOV, 0},
	{&s_quad_drop_box, DF_QUAD_DROP, 0}, {&s_friendlyfire_box, DF_NO_FRIENDLY_FIRE, 1}, {&s_no_mines_box, DF_NO_MINES, 0},
	{&s_no_nukes_box, DF_NO_NUKES, 0}, {&s_stack_double_box, DF_NO_STACK_DOUBLE, 0}, {&s_no_spheres_box, DF_NO_SPHERES, 0},
};

/* TASK379: in each game, each item of the page shows its bits of dmflags as the page opens. A press writes the bits that
   an item shows, a server's too, and the player's own of those that none shows */
TEST(menu_the_deathmatch_flags_are_what_the_page_shows)
{
	static const struct { const char *game; int nitems; } games[] = {{"", 15}, {"xatrix", 15}, {"rogue", 19}, {"ctf", 16}};
	static const tm_page_t page = {"", M_Menu_DMOptions_f};
	cvar_t *game = Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
	char *was = game->string;

	Cvar_Get("dmflags", "0", 0);
	tm_setup();

	/* no bit, each one, and both of "teamplay", where the game takes the model's; then no server, a server's number over
	   the own 0, and a server's 0 over the own number */
	for (int i = 0; i < (int)ARRLEN(games) * 23 * 3; i++)
	{
		const int n = i / 3 % 23, how = i % 3;
		const int bits = !n ? 0 : n == 22 ? DF_SKINTEAMS | DF_MODELTEAMS : 1 << (n - 1);
		const int force = how == 2 ? 0 : bits, item = bits == DF_WEAPONS_STAY ? DF_ALLOW_EXIT : DF_WEAPONS_STAY;
		int shown = 0, want;

		game->string = (char *)games[i / 69].game;
		tm_line(false, va("set dmflags 1\nset dmflags %d\n", how == 1 ? 0 : bits));
		tm_line(true, !how ? "" : va("set dmflags %d\n", force));
		T_REQUIRE(tm_open(&page));
		T_EQ_INT(M_GetActiveMenu()->nitems, games[i / 69].nitems);
		T_EQ_STR(dmoptions_statusbar, va("dmflags = %d", force));

		for (int k = 0; k < M_GetActiveMenu()->nitems; k++)
		{
			const menulist_s *box = M_GetActiveMenu()->items[k];
			size_t r = 0;

			while (r < ARRLEN(tm_flags) && tm_flags[r].box != box)
			{
				r++;
			}

			T_REQUIRE(r < ARRLEN(tm_flags));
			shown |= tm_flags[r].bits;
			want = !(force & tm_flags[r].bits) ? tm_flags[r].clear :
				(force & DF_MODELTEAMS) ? 2 : !tm_flags[r].clear;

			if (box->curvalue != want)
			{
				t_fail(__FILE__, __LINE__, "game \"%s\", dmflags %d: \"%s\" shows %d, want %d", game->string, force,
					box->generic.name, box->curvalue, want);
			}
		}

		T_REQUIRE(tm_goto(item == DF_ALLOW_EXIT ? "allow exit" : "weapons stay"));
		tm_key(K_RIGHTARROW);
		want = ((!how || (how == 1) == !!(bits & shown)) ? bits : 0) | item;

		if ((int)Cvar_VariableValue("dmflags") != want || Cvar_ServerWrote("dmflags") ||
			strcmp(dmoptions_statusbar, va("dmflags = %d", want)))
		{
			t_fail(__FILE__, __LINE__, "game \"%s\", own %d, %s %d: a press writes %d, want %d; the line says \"%s\"",
				game->string, how == 1 ? 0 : bits, how ? "a server's" : "no server,", force,
				(int)Cvar_VariableValue("dmflags"), want, dmoptions_statusbar);
		}

		tm_leave(&page, false);
	}

	game->string = was;

	/* a server's "by skin", which the page shows, and a bit that it does not, both to be saved: only the first is taken */
	tm_line(false, "set dmflags 1\nset dmflags 0\n");
	tm_line(true, "set dmflags 65600 a\n");
	T_REQUIRE(tm_open(&page) && tm_goto("falling damage"));
	T_EQ_INT(s_teamplay_box.curvalue, 1);
	T_CHECK(tm_saved("dmflags", true) == NULL);
	tm_key(K_LEFTARROW);
	T_EQ_STR(tm_saved("dmflags", true), "72");

	/* and what a server writes while the page is open is not on it */
	tm_line(true, "set dmflags 1024\n");
	tm_key(K_RIGHTARROW);
	T_EQ_STR(Cvar_VariableString("dmflags"), "64");
	T_EQ_STR(dmoptions_statusbar, "dmflags = 64");
	tm_leave(&page, false);
	tm_teardown();
}

/* a list that a pointer's press moved is the player's too, where the menu writes it later: with "apply", or when it
   closes */
TEST(menu_a_pointers_press_is_saved)
{
	static const tm_page_t video = {"s_video_menu", M_Menu_Video_f, {NULL}, "apply"};
	const char *saved;

	tm_setup();
	tm_reset("mylib", "0");
	tm_server("r_anisotropic", "5");
	T_REQUIRE(tm_open(&video) && tm_goto("vertical sync"));
	tm_press();
	tm_leave(&video, true);
	T_EQ_STR(Cvar_VariableString("r_vsync"), "0");
	saved = tm_saved("r_vsync", true);
	T_EQ_STR(saved ? saved : "(no line)", "0");
	T_CHECK(tm_saved("r_anisotropic", false) == NULL);

	T_REQUIRE(tm_open(&tm_pages[4]));
	M_GetActiveMenu()->cursor = tm_item(&s_player_skin_box);
	tm_press();
	tm_leave(&tm_pages[4], false);
	T_EQ_STR(Cvar_VariableString("skin"), "male/major");
	saved = tm_saved("skin", true);
	T_EQ_STR(saved ? saved : "(no line)", "male/major");
	tm_teardown();
}

/* whose line ran as the page closed, or as its item was selected; -1 for neither */
static int tm_whose;
static float tm_x, tm_y;
static void tm_whose_line(void *unused) { tm_whose = Cbuf_ExecutingServerText(); }
static void tm_whose_close(menuframework_s *m) { tm_whose_line(m); }
static void tm_Back_f(void) { M_UnseenPress(K_BTN_EAST); tm_now = Cbuf_ExecutingServerText(); }
static void tm_Tap_f(void) { M_Tap(tm_x, tm_y); tm_now = Cbuf_ExecutingServerText(); }

/* FIX505: what the touch controls press past IN_KeyEvent is the player's too, whatever line runs, and the line goes on
   as whose it was: Back under the loading picture, which a pin run drops, and a tap */
TEST(menu_a_touch_in_a_servers_line_is_the_players)
{
	static menuframework_s page;
	static menuaction_s item;

	Cmd_AddCommand("t_tm_back", tm_Back_f);
	Cmd_AddCommand("t_tm_tap", tm_Tap_f);
	page.key = Default_MenuKey;
	page.close = tm_whose_close;

	for (int pins = 0; pins < 2; pins++)
	{
		M_ForceMenuOff();
		M_PushMenu(&page);
		cls.disable_screen = 1;
		tm_whose = -1;
		stub_pins_run = pins;
		tm_line(true, "t_tm_back\n");
		stub_pins_run = 0;
		T_EQ_INT(tm_whose, pins ? -1 : TEXT_PLAYER);
		T_EQ_INT(tm_now, TEXT_SERVER);
	}

	cls.disable_screen = 0;
	M_ForceMenuOff();
	item.generic.type = MTYPE_ACTION;
	item.generic.flags = QMF_LEFT_JUSTIFY;
	item.generic.name = "an item";
	item.generic.callback = tm_whose_line;
	Menu_AddItem(&page, &item);
	M_PushMenu(&page);
	tm_x = page.x + (LCOLUMN_OFFSET + 4) * SCR_GetMenuScale();
	tm_y = (page.y + 4) * SCR_GetMenuScale();
	tm_whose = -1;
	tm_line(true, "t_tm_tap\n");
	T_EQ_INT(tm_whose, TEXT_PLAYER);
	T_EQ_INT(tm_now, TEXT_SERVER);

	M_ForceMenuOff();
	Cmd_RemoveCommand("t_tm_back");
	Cmd_RemoveCommand("t_tm_tap");
}

/* FIX526: the key that a wait gets is bound by a line, and one that finds no room in the command buffer binds nothing:
   the two keys of the action stay then, on each of the four pages. With just the room they go */
TEST(menu_a_new_key_without_room_leaves_the_old_ones)
{
	static const struct { void (*open)(void); int had, key; } pages[] = {
		{M_Menu_Keys_f, K_F1, 'x'}, {M_Menu_Multiplayer_Keys_f, K_F1, 'x'},
		{M_Menu_ControllerButtons_f, K_BTN_WEST, K_BTN_EAST}, {M_Menu_ControllerAltButtons_f, K_BTN_WEST_ALT, K_BTN_EAST},
	};

	for (size_t i = 0; i < ARRLEN(pages); i++)
	{
		const char *const command = (i == 0) ? bindnames[0][0] : (i == 1) ? multiplayer_key_bindnames[0][0] :
			(i == 2) ? controller_bindnames[0][0] : controller_alt_bindnames[0][0];
		int len = 0;

		/* an empty buffer, one with too little room by a byte, one with just enough */
		for (int fill = 0; fill < 3; fill++)
		{
			const int waits = !fill ? 0 : cmd_text.maxsize - len + (fill == 1);

			Key_SetBinding(pages[i].had, command);
			Key_SetBinding(pages[i].had + 1, command);
			M_ForceMenuOff();
			pages[i].open();
			M_GetActiveMenu()->cursor = (i > 1);	/* the first action: the buttons have a row above it */
			SZ_Clear(&cmd_text);
			memset(cmd_text.data, ' ', waits);
			cmd_text.cursize = waits;
			t_console_reset();
			M_Keydown(K_ENTER);
			M_Keydown(pages[i].key);
			T_EQ_INT(menukeyitem_bind, false);
			len = fill ? len : cmd_text.cursize;
			T_CHECK(len > 0);
			T_EQ_INT(cmd_text.cursize, waits + ((fill == 1) ? 0 : len));
			T_EQ_INT(strstr(t_console(), "No room") != NULL, fill == 1);
			T_EQ_STR(keybindings[pages[i].had], (fill == 1) ? command : "");
			T_EQ_STR(keybindings[pages[i].had + 1], (fill == 1) ? command : "");
			SZ_Clear(&cmd_text);
			Key_SetBinding(pages[i].had, "");
			Key_SetBinding(pages[i].had + 1, "");
		}
	}

	M_ForceMenuOff();
}

/*
 * What a key makes of a server's number is the player's, so nothing of that number may be left in it that the item
 * does not show, or that is no number: the item would save what the player came to mend.
 */
TEST(menu_a_key_mends_a_servers_number)
{
	static const struct { int page; const char *item, *cvar, *server; int key; const char *want; } rows[] = {
		/* a slider goes to its minimum from what is no number */
		{0, "mouse speed...", "sensitivity", "nan", K_RIGHTARROW, "0"},
		{0, "mouse speed...", "sensitivity", "nan", K_LEFTARROW, "0"},
		{0, "mouse speed...", "sensitivity", "inf", K_RIGHTARROW, "11"},
		{0, "effects volume", "s_volume", "nan", K_RIGHTARROW, "0"},
		{2, "pitch speed", "joy_pitchspeed", "nan", K_RIGHTARROW, "0"},
		/* the size that the item does not show is the default's: 1 here */
		{12, "invert look", "m_pitch", "0", K_RIGHTARROW, "-1"},
		{12, "invert look", "m_pitch", "nan", K_RIGHTARROW, "-1"},
		{12, "invert look", "m_pitch", "5000", K_RIGHTARROW, "-1"},
		{12, "invert look", "m_pitch", "-5000", K_LEFTARROW, "1"},
		{1, "invert look", "joy_pitchspeed", "0", K_RIGHTARROW, "-1"},
		{1, "invert look", "joy_pitchspeed", "nan", K_RIGHTARROW, "-1"},
		{1, "invert look", "joy_pitchspeed", "5000", K_RIGHTARROW, "-1"},
		{1, "invert look", "joy_pitchspeed", "-5000", K_LEFTARROW, "1"},
		/* and so is the sign that a slider does not show */
		{3, "turn speed", "gyro_yawsensitivity", "-2", K_RIGHTARROW, "2.100000"},
		{3, "pitch speed", "gyro_pitchsensitivity", "-2", K_LEFTARROW, "1.900000"},
		/* the lower threshold pushes the upper one no further than that slider goes */
		{3, "upper threshold", "gyro_accel_upper_thresh", "1000", K_LEFTARROW, "300"},
		/* a list writes a number of its own */
		{0, "crosshair", "crosshair", "nan", K_RIGHTARROW, "1"},
		{12, "always run", "cl_run", "nan", K_LEFTARROW, "0"},
		{0, "music", "ogg_shuffle", "nan", K_LEFTARROW, "3"},   /* it plays as 0, the last of the list after the own 1 */
		{8, "vertical sync", "r_vsync", "nan", K_LEFTARROW, "0"},
		{8, "fullscreen", "vid_fullscreen", "nan", K_RIGHTARROW, "1"},
		{15, "anisotropy", "r_anisotropic", "nan", K_RIGHTARROW, "2"},
		/* the other half of a pair is the player's own, the default here (TASK388), also of a server's that Metal takes */
		{16, "sun height", "r_rt_sun_angles", "nan nan", K_RIGHTARROW, "60 45"},
		{16, "sun direction", "r_rt_sun_angles", "nan nan", K_RIGHTARROW, "55 50"},
		{16, "sun direction", "r_rt_sun_angles", "10", K_RIGHTARROW, "55 50"},	/* not two numbers */
		{16, "sun height", "r_rt_sun_angles", "10 -inf", K_RIGHTARROW, "15 45"},
		{16, "sun direction", "r_rt_sun_angles", "inf 20", K_LEFTARROW, "55 15"},
		{16, "sun height", "r_rt_sun_angles", "10 777", K_RIGHTARROW, "15 45"},
		{16, "sun height", "r_rt_sun_angles", "10 360", K_RIGHTARROW, "15 45"},
		{16, "sun height", "r_rt_sun_angles", "10 -5", K_RIGHTARROW, "15 45"},
		{16, "sun height", "r_rt_sun_angles", "10 0", K_RIGHTARROW, "15 45"},
		{16, "sun direction", "r_rt_sun_angles", "95 20", K_RIGHTARROW, "55 25"},
		{16, "sun direction", "r_rt_sun_angles", "-5 20", K_RIGHTARROW, "55 25"},
		{16, "sun direction", "r_rt_sun_angles", "90 20", K_RIGHTARROW, "55 25"},
		{16, "sun direction", "r_rt_sun_angles", "0 20", K_RIGHTARROW, "55 25"},
		/* no other scaler on this GPU: the key changed nothing, and the one it has not stays the server's */
		{14, "scaler", "r_metalfx", "2", K_RIGHTARROW, NULL},
		{14, "scaler", "r_metalfx", "2", K_LEFTARROW, NULL},
		{8, "MetalFX...", "r_metalfx", "2", K_LEFTARROW, "0"},	/* on, with the scaler that this GPU has */
		{8, "MetalFX...", "r_metalfx", "nan", K_RIGHTARROW, "1"},
	};

	tm_setup();
	Cvar_Set("r_metalfx_modes", "3");   /* off and the first scaler */

	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		const tm_page_t *p = &tm_pages[rows[i].page];
		const char *saved;

		tm_reset((p->by[0] || !strcmp(rows[i].cvar, "r_metalfx")) ? "metal" : "mylib", "0");
		tm_server("gyro_accel_lower_thresh", "1000");
		tm_server(rows[i].cvar, rows[i].server);
		T_REQUIRE(tm_open(p) && tm_goto(rows[i].item));
		tm_key(rows[i].key);
		tm_shows_its_sign(rows[i].item, rows[i].cvar);
		tm_leave(p, true);
		saved = tm_saved(rows[i].cvar, true);

		if ((saved != NULL) != (rows[i].want != NULL) || (saved && strcmp(saved, rows[i].want)))
		{
			t_fail(__FILE__, __LINE__, "\"%s\" over a server's %s \"%s\": config.cfg has \"%s\", want \"%s\"", rows[i].item,
				rows[i].cvar, rows[i].server, saved ? saved : "(no line)", rows[i].want ? rows[i].want : "(no line)");
		}

		T_CHECK(tm_saved("gyro_accel_lower_thresh", false) == NULL);
	}

	/* written while the page shows "off": the player chose the one that the item shows now, and it is there already */
	tm_reset("metal", "0");
	T_REQUIRE(tm_open(&tm_pages[8]) && tm_goto("MetalFX..."));
	tm_server("r_metalfx", "1");
	tm_key(K_RIGHTARROW);
	tm_leave(&tm_pages[8], false);
	T_CHECK(tm_saved("r_metalfx", true) != NULL);
	tm_teardown();
}

/* the player's own speed keeps its size, whatever it is, and "invert" shows what was written */
TEST(menu_invert_keeps_the_players_own_speed)
{
	static const char *const own[][2] = {{"0.05", "-0.050000"}, {"0", "0"}, {"nan", "nan"}, {"5000", "-5000"}};

	tm_setup();

	for (size_t i = 0; i < ARRLEN(own) * 2; i++)
	{
		const tm_page_t *p = &tm_pages[(i % 2) ? 1 : 12];
		const char *cvar = (i % 2) ? "joy_pitchspeed" : "m_pitch", *item = "invert look";
		const char *saved;

		tm_reset("mylib", "0");
		tm_line(false, va("set %s x\nset %s %s\n", cvar, cvar, own[i / 2][0]));
		T_REQUIRE(tm_open(p) && tm_goto(item));
		tm_key(K_RIGHTARROW);
		tm_shows_its_sign(item, cvar);
		tm_leave(p, false);
		saved = tm_saved(cvar, true);
		T_EQ_STR(saved ? saved : "(no line)", own[i / 2][1]);
	}

	/* and a slider keeps the sign of the player's own */
	tm_reset("mylib", "0");
	tm_line(false, "set gyro_yawsensitivity x\nset gyro_yawsensitivity -2\n");
	T_REQUIRE(tm_open(&tm_pages[3]) && tm_goto("turn speed"));
	tm_key(K_RIGHTARROW);
	tm_leave(&tm_pages[3], false);
	T_EQ_STR(tm_saved("gyro_yawsensitivity", true), "-2.100000");

	/* TASK386: so it is while a server's line has named the number: what the row does not show is the player's own, which
	   the key would lose otherwise, and not the default's */
	for (int i = 0; i < 2 * 5; i++)
	{
		static const struct { int page; const char *item, *cvar, *own, *server; int key; const char *saved; } rows[] = {
			{12, "invert look", "m_pitch", "0.05", "5000", K_RIGHTARROW, "-0.050000"},
			{1, "invert look", "joy_pitchspeed", "240", "500", K_RIGHTARROW, "-240"},
			{1, "invert look", "joy_pitchspeed", "-240", "-500", K_LEFTARROW, "240"},
			{2, "pitch speed", "joy_pitchspeed", "-240", "500", K_RIGHTARROW, "-510"},
			{3, "turn speed", "gyro_yawsensitivity", "-2", "1.5", K_LEFTARROW, "-1.400000"},
		};
		const tm_page_t *p = &tm_pages[rows[i / 2].page];

		tm_reset("mylib", "0");
		tm_line(false, va("set %s x\nset %s %s\n", rows[i / 2].cvar, rows[i / 2].cvar, rows[i / 2].own));

		if (i % 2)
		{
			tm_line(true, va("set %s %s\n", rows[i / 2].cvar, rows[i / 2].server));
			T_REQUIRE(tm_open(p) && tm_goto(rows[i / 2].item));
		}
		else
		{
			T_REQUIRE(tm_open(p) && tm_goto(rows[i / 2].item));
			tm_line(true, va("set %s %s\n", rows[i / 2].cvar, rows[i / 2].server));
			tm_see();
		}

		tm_key(rows[i / 2].key);
		tm_leave(p, false);
		T_EQ_STR(tm_saved(rows[i / 2].cvar, true), rows[i / 2].saved);
	}

	tm_teardown();
}

/*
 * TASK386: "lower threshold" of Gyro takes the upper one with it only past the player's own number, not past the lower
 * one that a server's line put in its place, which would write over what the player saved.
 */
TEST(menu_gyro_keeps_the_players_upper_threshold)
{
	static const struct { const char *lower, *server; int steps; const char *want_lower; int want_upper; const char *saved; } rows[] = {
		{"20", NULL, 1, "25", 200, "200"},
		{"20", "5", 1, "25", 200, NULL},	/* config.cfg has no line for a cvar while a server's value is in it */
		{"20", "150", 1, "25", 200, NULL},
		{"195", "5", 2, "205", 205, "205"},	/* past the player's own: it goes along, and is theirs */
	};

	tm_setup();

	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		const tm_page_t *p = &tm_pages[3];
		const char *saved;

		tm_reset("mylib", "0");
		tm_line(false, va("set gyro_accel_lower_thresh %s\n", rows[i].lower));
		tm_line(false, "set gyro_accel_upper_thresh 200\n");
		tm_line(true, rows[i].server ? va("set gyro_accel_upper_thresh %s\n", rows[i].server) : "");
		T_REQUIRE(tm_open(p) && tm_goto("lower threshold"));

		for (int k = 0; k < rows[i].steps; k++)
		{
			tm_key(K_RIGHTARROW);
		}

		tm_leave(p, false);
		saved = tm_saved("gyro_accel_upper_thresh", true);

		if (Cvar_PlayersNumber("gyro_accel_upper_thresh") != rows[i].want_upper || (saved != NULL) != (rows[i].saved != NULL) ||
			(saved && strcmp(saved, rows[i].saved)))
		{
			t_fail(__FILE__, __LINE__, "a server's %s: the player's upper threshold 200 is %g, and is saved as %s", rows[i].server ?
				rows[i].server : "nothing", Cvar_PlayersNumber("gyro_accel_upper_thresh"), saved ? saved : "(no line)");
		}

		saved = tm_saved("gyro_accel_lower_thresh", false);
		T_EQ_STR(saved ? saved : "(no line)", rows[i].want_lower);
	}

	/* and "upper threshold" stops at the player's own lower one, not at a server's in its place */
	for (int i = 0; i < 4; i++)
	{
		static const struct { const char *server; int key, steps; const char *want; } ups[] = {
			{"290", K_RIGHTARROW, 1, "105"}, {"190", K_LEFTARROW, 1, "95"}, {"5", K_LEFTARROW, 17, "20"}, {NULL, K_LEFTARROW, 17, "20"}
		};
		const tm_page_t *p = &tm_pages[3];

		tm_reset("mylib", "0");
		tm_line(false, "set gyro_accel_lower_thresh 20\nset gyro_accel_upper_thresh 100\n");
		tm_line(true, ups[i].server ? va("set gyro_accel_lower_thresh %s\n", ups[i].server) : "");
		T_REQUIRE(tm_open(p) && tm_goto("upper threshold"));

		for (int k = 0; k < ups[i].steps; k++)
		{
			tm_key(ups[i].key);
		}

		tm_leave(p, false);
		T_EQ_STR(tm_saved("gyro_accel_upper_thresh", true), ups[i].want);
		T_CHECK(Cvar_PlayersNumber("gyro_accel_lower_thresh") == 20);
	}

	tm_teardown();
}

/* TASK386: what the gamepad lacks is greyed with the reason, on the pages behind "gamepad...", also when it goes while
   the page is open; no key on such a row saves, opens or calibrates anything, and the row comes back */
TEST(menu_what_the_gamepad_lacks_saves_nothing)
{
	static const struct { int devices; const char *rumble, *gyro; } pads[] = {
		{INDEV_GAMEPAD | INDEV_GYRO, "this gamepad has no rumble", NULL},
		{INDEV_GAMEPAD | INDEV_RUMBLE, NULL, "this gamepad has no gyro"},
		{INDEV_GAMEPAD | INDEV_RUMBLE | INDEV_GYRO_ALONE, NULL, "this gamepad has no acceleration sensor"},
		{INDEV_TOUCHSTICKS, "connect a gamepad with rumble", "connect a gamepad with a gyro"},
		{0, "connect a gamepad", "connect a gamepad"},
	};
	static const int keys[] = {K_LEFTARROW, K_RIGHTARROW, K_ENTER};
	static char before[sizeof(tm_file)];

	tm_setup();
	tm_reset("mylib", "0");
	tm_line(false, "set joy_layout 9\nset joy_layout 3\nset gyro_space 9\nset gyro_space 0\n");
	tm_calibrations = 0;

	for (size_t i = 0; i < ARRLEN(pads); i++)
	{
		for (int page = 1; page <= 3; page++)
		{
			menuframework_s *m;
			int greyed = 0;

			T_REQUIRE(tm_open(&tm_pages[page]));
			m = M_GetActiveMenu();
			tm_devices = pads[i].devices;
			tm_see();
			tm_saved("joy_layout", true);
			strcpy(before, tm_file);

			for (int n = 0; n < m->nitems; n++)
			{
				const menucommon_s *c = m->items[n];

				if (c->type == MTYPE_SEPARATOR || !(c->flags & QMF_GRAYED))
				{
					continue;
				}

				greyed++;
				T_EQ_STR(c->statusbar, (c == &s_joy_haptic_slider.generic) ? pads[i].rumble :
					(page == 3 || c == &s_joy_gyro_action.generic) ? pads[i].gyro : "connect a gamepad");

				for (size_t k = 0; k < ARRLEN(keys); k++)
				{
					m->cursor = n;
					tm_key(keys[k]);
					T_CHECK(M_GetActiveMenu() == m && m->cursor == n);
				}
			}

			T_EQ_INT(greyed, !pads[i].devices ? ((page == 1) ? 6 : 12) : (page == 1) ? (pads[i].rumble != NULL) + (pads[i].gyro != NULL) :
				(page == 3 && pads[i].gyro) ? 12 : 0);
			tm_saved("joy_layout", true);
			T_EQ_STR(tm_file, before);
			T_EQ_INT(tm_calibrations, 0);

			/* a gamepad with all of it */
			tm_devices = TM_DEVICES;
			tm_see();

			for (int n = 0; n < m->nitems; n++)
			{
				T_CHECK(!(((const menucommon_s *)m->items[n])->flags & QMF_GRAYED));
			}

			tm_leave(&tm_pages[page], false);
		}
	}

	/* flick stick without a gyro: listed, and not written */
	tm_devices = INDEV_GAMEPAD;
	T_REQUIRE(tm_open(&tm_pages[1]) && tm_goto("stick layout"));
	tm_key(K_RIGHTARROW);
	tm_see();
	T_EQ_STR(s_joy_layout_box.itemnames[s_joy_layout_box.curvalue], "flick stick (n/a)");
	T_EQ_STR(s_joy_layout_box.generic.statusbar, "needs a gyro, to look up and down");
	T_EQ_STR(tm_saved("joy_layout", true), "3");
	T_REQUIRE(tm_goto("invert look"));
	tm_see();
	T_EQ_INT(s_joy_layout_box.curvalue, 3);
	tm_leave(&tm_pages[1], false);

	/* a gyro that waits to be calibrated says so on the row that starts it */
	tm_devices = TM_DEVICES;
	tm_uncalibrated = true;
	T_REQUIRE(tm_open(&tm_pages[3]) && tm_goto("calibrate"));
	tm_see();
	T_EQ_STR(s_gyro_mode_box.generic.statusbar, "calibrate the gyro first, at the bottom");
	T_EQ_STR(s_calibrate_gyro.generic.statusbar, "not done yet; takes a few seconds");
	tm_key(K_ENTER);
	T_EQ_INT(tm_calibrations, 1);
	tm_uncalibrated = false;
	M_ForceMenuOff();
	tm_teardown();
}

/* TASK386: both sets of buttons are on one page. Clearing an action in one leaves it in the other, a wait ends with the
   gamepad, and without one no row waits or clears */
TEST(menu_the_two_sets_of_buttons_share_a_page)
{
	const char *const command = "weapnext";

	tm_devices = TM_DEVICES;

	for (int alt = 0; alt < 2; alt++)
	{
		const int own = alt ? K_BTN_WEST_ALT : K_BTN_WEST, other = alt ? K_BTN_WEST : K_BTN_WEST_ALT;

		M_ForceMenuOff();
		Key_SetBinding(own, command);
		Key_SetBinding(own + 1, command);
		Key_SetBinding(other, command);

		/* the command of the one over the page with the other shows this one, on one page */
		(alt ? M_Menu_ControllerButtons_f : M_Menu_ControllerAltButtons_f)();
		(alt ? M_Menu_ControllerAltButtons_f : M_Menu_ControllerButtons_f)();
		T_EQ_INT(m_menudepth, 1);
		T_REQUIRE(M_GetActiveMenu() == &s_controller_buttons_menu);
		T_EQ_INT(s_controller_set_box.curvalue, alt);
		T_EQ_INT(s_controller_buttons_menu.nitems, 21);
		tm_see();	/* two buttons are drawn beside the action */

		tm_goto("next weapon");
		tm_devices = INDEV_KEYBOARD;
		tm_key(K_ENTER);
		tm_key(K_DEL);
		T_EQ_INT(menukeyitem_bind, false);
		T_EQ_STR(keybindings[own], command);

		tm_devices = TM_DEVICES;
		tm_key(K_ENTER);
		T_EQ_INT(menukeyitem_bind, true);
		tm_devices = INDEV_KEYBOARD;
		tm_see();
		T_EQ_INT(menukeyitem_bind, false);
		T_EQ_STR(s_controller_buttons_menu.statusbar, "connect a gamepad");

		tm_devices = TM_DEVICES;
		tm_see();
		tm_key(K_DEL);
		T_EQ_STR(keybindings[own], "");
		T_EQ_STR(keybindings[own + 1], "");
		T_EQ_STR(keybindings[other], command);

		/* "showing" shows the other set, for as long as the page is open */
		s_controller_buttons_menu.cursor = 0;
		tm_key(alt ? K_LEFTARROW : K_RIGHTARROW);
		T_EQ_INT(s_controller_set_box.curvalue, !alt);
		tm_goto(alt ? "attack" : "quad damage");
		T_EQ_INT(s_controller_buttons_menu.cursor, alt ? 1 : 19);
		Key_SetBinding(other, "");
	}

	M_ForceMenuOff();
}

/*
 * The same for every item of every page: each cvar holds a number of a server's that no item can show, written
 * before the page opened or while it is open; after one key config.cfg has none of them, with either sign.
 */
TEST(menu_no_key_saves_a_servers_odd_number)
{
	static const char *const odd[] = {"nan", "-5000"};
	int saves = 0;

	tm_setup();

	for (size_t n = 0; n < ARRLEN(tm_pages) * ARRLEN(tm_runs) * 8; n++)
	{
		const tm_page_t *p = &tm_pages[n / (ARRLEN(tm_runs) * 8)];
		const int run = (n / 8) % ARRLEN(tm_runs);
		const char *value = odd[n % 2];
		int items = 1;

		for (int i = 0; i < items && (p->video || !run); i++)
		{
			menuframework_s *m;

			tm_reset(tm_runs[run].renderer, tm_runs[run].hdr);

			for (int when = 0; when < 2; when++)
			{
				for (int c = 0; c < tm_ncvars && when == (int)(n / 2) % 2; c++)
				{
					/* but for the scale the menu itself is drawn at, whose list writes numbers of its own */
					if (!strcmp(tm_cvars[c].was, "1") && strcmp(tm_cvars[c].name, "r_menuscale"))
					{
						tm_server(tm_cvars[c].name, value);
					}
				}

				if (!when && !tm_open(p))
				{
					break;
				}
			}

			m = M_GetActiveMenu();

			if (m)
			{
				const menucommon_s *c = m->items[i];

				items = m->nitems;
				m->cursor = i;

				if (!(c->flags & (QMF_GRAYED | QMF_INACTIVE)) && (c->type == MTYPE_SPINCONTROL || c->type == MTYPE_SLIDER))
				{
					tm_key((n / 4) % 2 ? K_LEFTARROW : K_RIGHTARROW);
				}
			}

			tm_leave(p, true);
			tm_saved("", true);

			for (int c = 0; c < tm_ncvars; c++)
			{
				const char *saved = tm_saved(tm_cvars[c].name, false);

				if (Cvar_IsPlayerOnly(tm_cvars[c].name))
				{
					continue;   /* tm_server: the value is the player's */
				}

				saves += saved != NULL;

				if (saved && !strcmp(tm_cvars[c].was, "1") && (strstr(saved, "nan") || fabs(atof(saved)) == 5000))
				{
					t_fail(__FILE__, __LINE__, "%s, item %d (%s): a server's %s \"%s\" is saved as \"%s\"", p->page, i,
						tm_runs[run].renderer, tm_cvars[c].name, value, saved);
				}
			}
		}
	}

	T_CHECK(saves > 500);
	tm_teardown();
}

/* the optimizer's target, left alone: "run" writes back what the page opened with, as whose it was then, whoever has
   written the cvar while the page was open */
TEST(menu_the_optimizers_target_keeps_its_owner)
{
	static const struct { qboolean servers; const char *opened; qboolean by; const char *since, *saved; } rows[] = {
		{true, "30", false, "45", NULL},
		{true, "30", true, NULL, NULL},
		{false, "60", true, "30", "60"},
		{false, "60", false, "45", "60"},
	};
	const tm_page_t *p = &tm_pages[11];

	tm_setup();

	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		const char *saved;

		tm_reset("metal", "0");
		tm_line(false, "set optimize_target 1\n");
		tm_line(rows[i].servers, va("set optimize_target %s\n", rows[i].opened));
		T_REQUIRE(tm_open(p));

		if (rows[i].since)
		{
			tm_line(rows[i].by, va("set optimize_target %s\n", rows[i].since));
		}

		tm_leave(p, true);
		T_EQ_STR(Cvar_VariableString("optimize_target"), rows[i].opened);
		saved = tm_saved("optimize_target", true);
		T_EQ_STR(saved ? saved : "(no line)", rows[i].saved ? rows[i].saved : "(no line)");
	}

	/* the running game's comes back as words of both, not as another server's own (FIX456) */
	tm_reset("metal", "0");
	tm_game("optimize_target", "30");
	T_REQUIRE(tm_open(p));
	tm_line(false, "set optimize_target 45\n");
	tm_leave(p, true);
	T_EQ_STR(Cvar_VariableString("optimize_target"), "30");
	T_EQ_INT(Cvar_ServerWrote("optimize_target"), TEXT_BOTH);
	tm_teardown();
}

/* the ray tracing page's "reset ray tracing", selected twice, writes every row of the page and of its amounts, as the
   player's */
TEST(menu_reset_to_defaults_is_saved)
{
	static const tm_page_t rt = {"s_rt_menu", M_Menu_Video_f, {"ray tracing..."}, "reset ray tracing"};
	int changed = 0;

	tm_setup();
	tm_reset("metal", "0");

	for (int i = 0; i < tm_nrows; i++)
	{
		if (!strcmp(tm_rows[i].page, rt.page) || !strcmp(tm_rows[i].page, "s_amounts_menu"))
		{
			tm_server(tm_rows[i].name, "0.777");
		}
	}

	T_REQUIRE(tm_open(&rt));
	tm_leave(&rt, true);
	tm_saved("", true);

	for (int i = 0; i < tm_ncvars; i++)
	{
		const char *now = Cvar_VariableString(tm_cvars[i].name), *saved = tm_saved(tm_cvars[i].name, false);

		qboolean here = false;

		for (int r = 0; r < tm_nrows; r++)
		{
			here |= !strcmp(tm_rows[r].name, tm_cvars[i].name) && (!strcmp(tm_rows[r].page, rt.page) ||
				!strcmp(tm_rows[r].page, "s_amounts_menu"));
		}
		if (here)
		{
			changed++;
			T_CHECK(strcmp(now, "0.777") != 0);
			T_EQ_STR(saved ? saved : "(no line)", now);
		}
		else
		{
			/* what tm_server left of a player-only one is the player's own value */
			T_EQ_STR(saved ? saved : "(no line)", Cvar_IsPlayerOnly(tm_cvars[i].name) ? tm_cvars[i].was : "(no line)");
		}
	}

	T_EQ_INT(changed, 17);	/* sun height and sun direction are one of them */
	tm_teardown();
}

/*
 * joy_sensitivity and the five speeds that sdl3.c derives from it (FIX482). Its code is cut out of the file, and so is
 * the site in IN_Update, tj_update here.
 */
static cvar_t *joy_sensitivity, *joy_yawspeed, *joy_extra_yawspeed, *joy_extra_pitchspeed, *joy_ramp_time;
static qboolean first_init;
#define IN_ApplyJoyPreset tj_ApplyJoyPreset
#define IN_MatchJoyPreset tj_MatchJoyPreset
#include "joy_preset.inc"
#undef IN_ApplyJoyPreset
#undef IN_MatchJoyPreset

static void
tj_update(void)
{
#include "joy_update.inc"
}

#define TJ_SPEEDS 5

/* the player's: joy_sensitivity, and the speeds in the order of joy_speeds */
typedef struct { const char *number, *speeds[TJ_SPEEDS]; } tj_own_t;

static const tj_own_t tj_owns[] = {
	{"3", {"160", "120", "220", "0", "0.350000"}},
	{"5", {"380", "-240", "0", "0", "0"}},
	{"3", {"170", "-130", "221", "5", "0.2"}},   /* set one by one */
	{"3", {"500", "500", "0", "0", "0"}},        /* those of 7 */
};

/* the program has started with those in config.cfg */
static void
tj_start(const tj_own_t *own)
{
	tm_line(false, va("set joy_sensitivity x\nset joy_sensitivity %s\n", own->number));

	for (int i = 0; i < TJ_SPEEDS; i++)
	{
		tm_line(false, va("set %s x\nset %s %s\n", joy_speeds[i], joy_speeds[i], own->speeds[i]));
	}

	joy_own_sensitivity = 0;
	first_init = true;
	tj_update();
	first_init = false;
}

static void
tj_setup(void)
{
	tm_setup();
	tj_real = true;
	joy_sensitivity = Cvar_Get("joy_sensitivity", "3", CVAR_ARCHIVE);
	joy_yawspeed = Cvar_Get("joy_yawspeed", "160", CVAR_ARCHIVE);
	joy_pitchspeed = Cvar_Get("joy_pitchspeed", "120", CVAR_ARCHIVE);
	joy_extra_yawspeed = Cvar_Get("joy_extra_yawspeed", "220", CVAR_ARCHIVE);
	joy_extra_pitchspeed = Cvar_Get("joy_extra_pitchspeed", "0", CVAR_ARCHIVE);
	joy_ramp_time = Cvar_Get("joy_ramp_time", "0.35", CVAR_ARCHIVE);
	Cmd_AddCommand("t_tj_update", tj_update);
	Cmd_AddCommand("t_tj_page", M_Menu_Options_f);
}

static void
tj_teardown(void)
{
	Cmd_RemoveCommand("t_tj_update");
	Cmd_RemoveCommand("t_tj_page");
	tj_real = false;
	tm_teardown();
}

/* the speeds in force are those of preset, its pitch with that sign */
static void
tj_in_force(int line, int preset, float sign)
{
	const joy_preset_t *p = &joy_presets[preset];
	const float want[] = {p->yawspeed, p->pitchspeed * sign, p->extra_yawspeed, p->extra_pitchspeed, p->ramp_time};

	for (int i = 0; i < TJ_SPEEDS; i++)
	{
		if (fabsf(Cvar_VariableValue(joy_speeds[i]) - want[i]) > 1e-5f)
		{
			t_fail(__FILE__, line, "%s is \"%s\", want %f", joy_speeds[i], Cvar_VariableString(joy_speeds[i]), want[i]);
		}
	}
}

/* config.cfg has the player's number, NULL for no line, and speeds, and so has the next start */
static void
tj_saved(int line, const char *number, const char *const *speeds)
{
	tj_own_t file = {"3"};   /* the default, where there is no line */
	const char *saved = tm_saved("joy_sensitivity", true);
	char value[TJ_SPEEDS][32];

	if (strcmp(saved ? saved : "(no line)", number ? number : "(no line)"))
	{
		t_fail(__FILE__, line, "config.cfg has joy_sensitivity \"%s\", want \"%s\"", saved ? saved : "(no line)",
			number ? number : "(no line)");
	}

	for (int i = 0; i < TJ_SPEEDS; i++)
	{
		saved = tm_saved(joy_speeds[i], false);
		Q_strlcpy(value[i], saved ? saved : "(no line)", sizeof(value[i]));
		file.speeds[i] = value[i];

		if (!saved || strcmp(saved, speeds[i]))
		{
			t_fail(__FILE__, line, "config.cfg has %s \"%s\", want \"%s\"", joy_speeds[i], value[i], speeds[i]);
		}
	}

	tj_start(&file);

	for (int i = 0; i < TJ_SPEEDS; i++)
	{
		T_EQ_STR(Cvar_VariableString(joy_speeds[i]), speeds[i]);
	}
}

/* the row "gamepad..." of Options as a frame draws it: the slider, or the list in its place that says "custom" */
static const void *
tj_row(void)
{
	tm_see();
	tm_goto("gamepad...");
	return Menu_ItemAtCursor(M_GetActiveMenu());
}

/* the preset as config.cfg has it, its pitch with that sign */
static const char *const *
tj_texts(int preset, float sign)
{
	static char text[TJ_SPEEDS][32];
	static const char *texts[TJ_SPEEDS];
	const joy_preset_t *p = &joy_presets[preset];
	const float v[] = {p->yawspeed, p->pitchspeed * sign, p->extra_yawspeed, p->extra_pitchspeed, p->ramp_time};

	for (int i = 0; i < TJ_SPEEDS; i++)
	{
		snprintf(text[i], sizeof(text[i]), (v[i] == (int)v[i]) ? "%.0f" : "%f", v[i] + 0.0f);
		texts[i] = text[i];
	}

	return texts;
}

/* a server's number is in force for the session, and config.cfg has the player's speeds, also after it */
TEST(joy_a_servers_sensitivity_is_not_saved)
{
	static const struct { const char *lines[3]; int preset; } servers[] = {
		{{"set joy_sensitivity 7\n"}, 7},
		{{"set joy_sensitivity 0\n", "set joy_sensitivity 4\n"}, 4},
		{{"set joy_yawspeed 9\n", "set joy_sensitivity 6\n"}, 6},
		{{"set joy_sensitivity 6\n", "set joy_yawspeed 9\n", "set joy_sensitivity 1\n"}, 1},
		{{"set joy_sensitivity 6;t_tj_update\n"}, 6},
	};

	tj_setup();

	for (size_t n = 0; n < ARRLEN(tj_owns) * ARRLEN(servers) * 3; n++)
	{
		const tj_own_t *own = &tj_owns[n / 3 / ARRLEN(servers)];
		const char *const *lines = servers[(n / 3) % ARRLEN(servers)].lines;
		const int preset = servers[(n / 3) % ARRLEN(servers)].preset;

		tj_start(own);

		for (int i = 0; i < 3 && lines[i]; i++)
		{
			/* another server's, or the running game's */
			(n % 3 ? Cbuf_AddServerText : Cbuf_AddGameText)(lines[i]);
			Cbuf_Execute();
			tj_update();
		}

		tj_in_force(__LINE__, preset, Q_signf(atof(own->speeds[1])));

		if (n % 3 == 2)
		{
			/* the connection ends, and the config files that run with it have the player's number */
			tm_line(false, va("set joy_sensitivity %s\n", own->number));

			for (int i = 0; i < TJ_SPEEDS; i++)
			{
				tm_line(false, va("set %s \"%s\"\n", joy_speeds[i], own->speeds[i]));
			}

			tj_update();
			tj_saved(__LINE__, own->number, own->speeds);
			continue;
		}

		/* its last line can set the number and end the connection, with no frame between */
		if (n % 3)
		{
			tm_line(true, "set joy_sensitivity 8\n");
		}

		tj_saved(__LINE__, NULL, own->speeds);
	}

	tj_start(&tj_owns[2]);
	tm_line(true, "set joy_sensitivity 7\n");
	tm_line(false, "set joy_sensitivity 3\n");
	tj_update();
	tj_saved(__LINE__, "3", tj_owns[2].speeds);
	tj_teardown();
}

/* the player's own number sets the five and saves them, over a server's too, and with the player's own sign */
TEST(joy_the_players_sensitivity_is_saved)
{
	static const char *const before[] = {
		NULL, "set joy_sensitivity 7\n", "set joy_sensitivity 8\n",
		"set joy_pitchspeed 77\nset joy_yawspeed 9\n", "set joy_pitchspeed -77\n",
	};

	tj_setup();

	for (size_t n = 0; n < ARRLEN(tj_owns) * ARRLEN(before) * 4; n++)
	{
		const tj_own_t *own = &tj_owns[n / 4 / ARRLEN(before)];
		const char *line = before[(n / 4) % ARRLEN(before)];
		/* also where a server named the speed: its sign goes, and the player's stays (TASK379) */
		const float sign = Q_signf(atof(own->speeds[1]));
		int preset = 6;

		tj_start(own);

		if (line)
		{
			tm_line(true, line);
			tj_update();
		}

		if (n % 4 < 2)
		{
			tm_line(false, "set joy_sensitivity 6\n");
			/* a frame of the client's, and one inside a server's line, as during its precache */
			(n % 4) ? tm_line(true, "t_tj_update\n") : tj_update();
		}
		else
		{
			/* one step of the item, which shows the number in force, or "custom", which gives the player's number back */
			int shown;

			T_REQUIRE(tm_open(&tm_pages[0]) && tm_goto("gamepad..."));
			shown = (tj_row() == &s_options_joy_slider);
			preset = shown ? Cvar_VariableValue("joy_sensitivity") + (n % 4 == 2 ? -1 : 1) : atof(own->number);
			T_CHECK(!shown || own != &tj_owns[2]);	/* speeds of their own ask, whatever a server put in force */
			preset = Q_min(preset, 8);
			tm_key((n % 4 == 2) ? K_LEFTARROW : K_RIGHTARROW);

			if (!shown)
			{
				T_CHECK(tj_row() == &s_options_joy_box);	/* the speeds of their own go at the second step */
				tm_key((n % 4 == 2) ? K_LEFTARROW : K_RIGHTARROW);
			}

			T_CHECK(tj_row() == &s_options_joy_slider);
			tm_leave(&tm_pages[0], false);

			if (shown && line && strstr(line, " 8") && n % 4 == 3)
			{
				continue;   /* at its end: no step, and the server's stays */
			}
		}

		tj_in_force(__LINE__, preset, sign);
		tj_saved(__LINE__, va("%d", preset), tj_texts(preset, sign));
	}

	/* the player's own number again, with speeds of their own */
	tj_start(&tj_owns[2]);
	tm_line(true, "set joy_sensitivity 7\n");
	tj_update();
	tm_line(false, "set joy_sensitivity 3\n");
	tj_update();
	tj_saved(__LINE__, "3", tj_owns[2].speeds);
	tj_teardown();
}

/*
 * TASK384: the five that the player set one by one are lost at the second step, never at the first, while a server's
 * preset is in force too: that came while the page was open, before, in this very frame, or as the five themselves.
 */
TEST(joy_a_servers_number_does_not_skip_the_question)
{
	static const char p3[] = "set joy_yawspeed 160\nset joy_pitchspeed 120\nset joy_extra_yawspeed 220\n"
		"set joy_extra_pitchspeed 0\nset joy_ramp_time 0.35\n";
	const tj_own_t *own = &tj_owns[2];
	const tm_page_t *p = &tm_pages[0];

	tj_setup();

	for (int n = 0; n < 6 * 4; n++)
	{
		const char *line = (n % 6 == 0) ? NULL : (n % 6 < 5) ? "set joy_sensitivity 4\n" : p3;
		const qboolean before = (n % 6 == 2 || n % 6 == 4), frame = (n % 6 != 3 && n % 6 != 4);
		const int key = (n / 6 & 1) ? K_LEFTARROW : K_RIGHTARROW;

		tj_start(own);

		if (!before)
		{
			p->open();
			T_CHECK(tj_row() == &s_options_joy_box);
		}

		if (line)
		{
			tm_line(true, line);
		}

		if (before)
		{
			p->open();
		}

		if (frame)
		{
			tj_update();
		}

		T_CHECK(tj_row() == &s_options_joy_box);
		tm_key(key);
		T_CHECK(tj_row() == &s_options_joy_box && s_options_joy_armed);

		if (n / 12)
		{
			tm_key(key);
			T_CHECK(tj_row() == &s_options_joy_slider);
			tm_leave(p, false);
			tj_update();
			/* the player's own sign, also where a server named the speed (TASK379) */
			tj_in_force(__LINE__, 3, -1);
			tj_saved(__LINE__, "3", tj_texts(3, -1));
			continue;
		}

		tm_leave(p, false);
		tj_update();

		/* config.cfg has no line for a speed that a server's line named: the player's is kept beside it until then */
		for (int i = 0; i < TJ_SPEEDS && line == p3; i++)
		{
			T_EQ_STR(Cvar_ServerReplaced(joy_speeds[i]), own->speeds[i]);
		}

		if (line == p3)
		{
			continue;
		}

		tj_saved(__LINE__, (line && line != p3) ? NULL : "3", own->speeds);
	}

	tj_teardown();
}

/* over speeds that a server named the page says "custom", over a server's number it shows that, and it writes nothing */
TEST(joy_page_leaves_the_players_sensitivity)
{
	static const char p7[] = "set joy_yawspeed 500\nset joy_pitchspeed 500\nset joy_extra_yawspeed 0\n"
		"set joy_extra_pitchspeed 0\nset joy_ramp_time 0\n";
	const tm_page_t *p = &tm_pages[0];
	const char *saved;

	tj_setup();

	for (int i = 0; i < 2; i++)
	{
		tj_start(&tj_owns[1]);
		tm_line(true, p7);
		i ? tm_line(true, "t_tj_page\n") : p->open();
		T_REQUIRE(tm_goto("gamepad..."));
		T_CHECK(tj_row() == &s_options_joy_box);
		T_EQ_STR(Cvar_VariableString("joy_sensitivity"), "5");
		saved = tm_saved("joy_sensitivity", true);
		T_EQ_STR(saved ? saved : "(no line)", "5");
		tm_leave(p, false);
		tj_update();
		tj_in_force(__LINE__, 7, 1);

		/* the player's own speeds give the number, as before, whoever opens the page */
		tj_start(&tj_owns[3]);
		i ? tm_line(true, "t_tj_page\n") : p->open();
		T_CHECK(tj_row() == &s_options_joy_slider);
		tm_leave(p, false);
		tj_saved(__LINE__, "7", tj_owns[3].speeds);
	}

	/* a server's number between two presets stays its own */
	tj_start(&tj_owns[1]);
	tm_line(true, "set joy_sensitivity 7.2\n");
	tj_update();
	p->open();
	T_CHECK(tj_row() == &s_options_joy_slider);
	tm_leave(p, false);
	tj_saved(__LINE__, NULL, tj_owns[1].speeds);

	/* the player's own speeds are back under a server's number: the slider shows theirs, and a step goes from there */
	for (int i = 0; i < 8; i++)
	{
		const tj_own_t *own = &tj_owns[(i & 4) ? 3 : 1];
		const int preset = (i & 4) ? 7 : 5, now = preset + ((i & 2) ? 1 : 0);
		const float sign = (i & 4) ? 1 : -1;

		tj_start(own);
		tm_line(true, "set joy_sensitivity 6\n");
		tj_update();

		for (int k = 0; k < TJ_SPEEDS; k++)
		{
			tm_line(false, va("set %s %s\n", joy_speeds[k], own->speeds[k]));
		}

		(i & 1) ? tm_line(true, "t_tj_page\n") : p->open();
		tm_see();	/* a page that a server's line opened takes no key before it was seen (FIX523) */
		T_REQUIRE(tm_goto("gamepad..."));
		T_CHECK(tj_row() == &s_options_joy_slider);
		T_EQ_STR(Cvar_VariableString("joy_sensitivity"), va("%d", preset));

		if (i & 2)
		{
			tm_key(K_RIGHTARROW);
		}

		tm_leave(p, false);
		tj_update();
		tj_in_force(__LINE__, now, sign);
		tj_saved(__LINE__, va("%d", now), tj_texts(now, sign));
	}

	/* "custom" names no number: the player's own comes back, and not the server's */
	tj_start(&tj_owns[1]);
	tm_line(true, "set joy_sensitivity 7\n");
	tj_update();
	T_REQUIRE(tm_open(p) && tm_goto("gamepad..."));
	tm_key(K_ENTER);
	T_REQUIRE(tm_goto("stick tuning..."));
	tm_key(K_ENTER);
	T_REQUIRE(tm_goto("turn speed"));
	tm_key(K_RIGHTARROW);
	tm_key(K_ESCAPE);
	tm_key(K_ESCAPE);
	T_CHECK(tj_row() == &s_options_joy_box);
	tm_key(K_RIGHTARROW);
	tm_key(K_RIGHTARROW);
	tm_leave(p, false);
	tj_saved(__LINE__, "5", tj_owns[1].speeds);

	/* a number that a line has just written, on the open page: the frame before IN_Update does not take it back */
	for (int i = 0; i < 2; i++)
	{
		tj_start(&tj_owns[1]);
		p->open();
		T_CHECK(tj_row() == &s_options_joy_slider);
		tm_line(i, "set joy_sensitivity 7\n");
		tm_see();
		T_EQ_STR(Cvar_VariableString("joy_sensitivity"), "7");
		tj_update();
		T_CHECK(tj_row() == &s_options_joy_slider);
		tm_leave(p, false);
		tj_in_force(__LINE__, 7, -1);
	}

	/* what an item does not show of the pitch is the player's own: its sign, and its size */
	for (int i = 0; i < 2; i++)
	{
		tj_start(&tj_owns[1]);
		tm_line(true, "set joy_sensitivity 7\n");
		tj_update();
		T_REQUIRE(tm_open(&tm_pages[i ? 1 : 2]) && tm_goto(i ? "invert look" : "pitch speed"));
		tm_key(K_LEFTARROW);
		tm_leave(&tm_pages[i ? 1 : 2], false);
		saved = tm_saved("joy_pitchspeed", true);
		T_EQ_STR(saved ? saved : "(no line)", i ? "240" : "-490");
		saved = tm_saved("joy_yawspeed", false);
		T_EQ_STR(saved ? saved : "(no line)", "380");
	}

	tj_teardown();
}

/* off, the way there through every order included, saves the player's own order, and a server's is never saved (TASK384) */
TEST(music_off_saves_the_players_order)
{
	const tm_page_t *p = &tm_pages[0];

	tm_setup();

	for (int n = 0; n < 4 * 5; n++)
	{
		const char *own = va("%d", n / 5);
		char want[8];

		Q_strlcpy(want, own, sizeof(want));
		tm_line(false, va("set ogg_enable x\nset ogg_enable 1\nset ogg_shuffle x\nset ogg_shuffle %s\n", want));

		if (n % 5 < 4)
		{
			tm_line(true, va("set ogg_shuffle %d\n", n % 5));
		}

		/* to the last order of the list, and back past the first */
		T_REQUIRE(tm_open(p) && tm_goto("music"));

		for (int i = 0; i < 10; i++)
		{
			tm_key((i < 5) ? K_RIGHTARROW : K_LEFTARROW);
		}

		T_EQ_STR(Cvar_VariableString("ogg_enable"), "0");
		tm_leave(p, false);
		tm_saved("", true);
		T_EQ_STR(tm_saved("ogg_shuffle", false), want);
		T_EQ_STR(tm_saved("ogg_enable", false), "0");

		/* straight to off, over a server's order: that is nobody's choice */
		if (n % 5 < 4)
		{
			tm_line(false, va("set ogg_enable 1\nset ogg_shuffle x\nset ogg_shuffle %s\n", want));
			tm_line(true, va("set ogg_shuffle %d\n", n % 5));
			T_REQUIRE(tm_open(p) && tm_goto("music"));

			for (int i = 0; i < 5 && Cvar_VariableValue("ogg_enable"); i++)
			{
				tm_key(K_LEFTARROW);
			}

			tm_leave(p, false);
			tm_saved("", true);
			T_EQ_STR(tm_saved("ogg_shuffle", false), want);
		}

		/* on again: that order */
		T_REQUIRE(tm_open(p) && tm_goto("music"));
		tm_key(K_RIGHTARROW);
		T_EQ_STR(Cvar_VariableString("ogg_enable"), "1");
		T_EQ_STR(Cvar_VariableString("ogg_shuffle"), want);
		tm_leave(p, false);
	}

	tm_teardown();
}

static void
tr_setup(void)
{
	tm_setup();
	Key_Init();
}

static void
tr_teardown(void)
{
	Key_FreeBindings();
	Cmd_RemoveCommand("unbindall");
	Cmd_RemoveCommand("unbind");
	Cmd_RemoveCommand("bind");
	Cmd_RemoveCommand("bindlist");
	Cmd_RemoveCommand("bind_gamepad");
	Cmd_RemoveCommand("bind_wasd");
	remove(va("%s/data/baseq2/default.cfg", t_tmpdir()));
	remove(va("%s/data/baseq2/yq2.cfg", t_tmpdir()));
	tm_teardown();
}

/*
 * TASK384: after "reset to defaults" the buttons of the gamepad, which the touch controls press too, do what they do in a
 * new game. The yq2.cfg is the one that comes with the game: its "unbindall" takes them, and no line of it binds one.
 */
TEST(menu_reset_gives_the_buttons_back)
{
	static char text[16384];
	FILE *f = fopen("stuff/yq2.cfg", "r");
	const char *cmd;
	size_t n;
	int key;

	T_REQUIRE(f != NULL);
	n = fread(text, 1, sizeof(text) - 1, f);
	fclose(f);
	text[n] = '\0';
	T_REQUIRE(strstr(text, "\nunbindall\n") && !strstr(text, "TRIG_RIGHT"));
	t_write_file("data/baseq2/yq2.cfg", text, n);
	tr_setup();
	Key_SetBinding(K_TRIG_RIGHT, "+moveup");
	Key_SetBinding(K_TRIG_RIGHT_ALT, "wave 1");
	Key_SetBinding('e', "+back");

	T_REQUIRE(tm_open(&tm_pages[0]) && tm_goto("reset to defaults"));
	tm_key(K_ENTER);
	T_EQ_STR(Key_PlayerBinding(K_TRIG_RIGHT), "+moveup");	/* it has only asked */
	tm_key(K_ENTER);

	T_EQ_STR(Key_PlayerBinding('e'), "+forward");
	T_EQ_STR(Key_PlayerBinding(K_TRIG_RIGHT), "+attack");
	T_EQ_STR(Key_PlayerBinding(K_TRIG_RIGHT_ALT), "");	/* a new game has none there */

	for (int i = 0; PadMap_Default(i, &key, &cmd); i++)
	{
		T_EQ_STR(Key_PlayerBinding(key), cmd);
	}

	tm_leave(&tm_pages[0], false);
	tr_teardown();
}

/* the frames that follow, until nothing waits; no test has to sleep through a "wait" */
static void
tr_frames(void)
{
	for (int i = 0; i < 40; i++)
	{
		cmd_wait = 0;
		Cbuf_Execute();
	}

	T_REQUIRE(cmd_text.cursize == 0);
}

/* NULL: the file is not there. "@" in it is the place of its "wait" */
static void
tr_file(const char *name, const char *text, qboolean waits)
{
	char path[MAX_QPATH], out[2048];
	const char *at = text ? strchr(text, '@') : NULL;

	snprintf(path, sizeof(path), "data/baseq2/%s", name);

	if (!text)
	{
		remove(va("%s/%s", t_tmpdir(), path));
		return;
	}

	snprintf(out, sizeof(out), "%.*s%s%s", at ? (int)(at - text) : (int)strlen(text), text,
		(at && waits) ? "wait\nwait\n" : "", at ? at + 1 : "");
	t_write_file(path, out, strlen(out));
}

/* the bindings of a new game with these files, a gamepad connected (Key_PadDefaultsFirstStart, then the autobind's rule) */
static char tr_start[K_LAST][64];

static void
tr_new_start(void)
{
	qboolean done = false;

	Key_FreeBindings();
	Cbuf_AddText("exec default.cfg\nexec yq2.cfg\nbind_wasd look\n");	/* Qcommon_LoadConfigs; test_config_kept.c runs it itself */
	tr_frames();
	T_REQUIRE(FS_LoadFile("config.cfg", NULL) < 0);
	Key_PadDefaultsFirstStart(&done);
	Key_PadDefaultsWrite(NULL, 0, PADDEF_AUTOBIND, false);

	for (int k = 0; k < K_LAST; k++)
	{
		Q_strlcpy(tr_start[k], Key_PlayerBinding(k), sizeof(tr_start[k]));
	}
}

/*
 * A new game and a reset end in the same bindings, all of them the player's own, whatever the files bind and whatever holds
 * them back: a "wait" that is in force at the second press, ten of a server's in the buffer, two in each file.
 */
TEST(menu_reset_ends_as_a_new_start)
{
	static const struct { const char *name, *defaults, *yq2; } kinds[] = {
		{"no yq2.cfg", "unbindall\n@bind e +forward\nbind x +back\n", NULL},
		{"a plain one", "unbindall\n@bind e +forward\n", "unbindall\n@bind e +moveup\n"},
		{"a yq2.cfg that binds the gamepad", "unbindall\n@bind e +forward\n",
			"@bind TRIG_RIGHT +mine\nbind TRIG_RIGHT_ALT \"wave 2\"\n"},
		{"a default.cfg that binds the gamepad", "unbindall\n@bind TRIG_RIGHT +hook\nbind e +forward\n", NULL},
		{"1997's keys", "unbindall\n@" KEYS_1997, NULL},
		{"1997's keys and a yq2.cfg that binds nothing", "unbindall\n@" KEYS_1997, "@set crosshair 1\n"}};
	static const char *const waits[] = {"no wait", "a wait in force", "ten of a server's", "in the files"};

	tr_setup();

	for (size_t i = 0; i < ARRLEN(kinds) * ARRLEN(waits); i++)
	{
		const int kind = i / ARRLEN(waits), wait = i % ARRLEN(waits);

		tr_file("default.cfg", kinds[kind].defaults, wait == 3);
		tr_file("yq2.cfg", kinds[kind].yq2, wait == 3);
		tr_new_start();
		T_EQ_STR(tr_start[K_BTN_EAST], "+movedown");

		Key_FreeBindings();
		Key_SetBinding(K_TRIG_RIGHT, "+moveup");
		Key_SetBinding(K_TRIG_RIGHT_ALT, "wave 1");
		Key_SetBinding(K_BTN_EAST, "wave 3");
		Key_SetBinding('e', "+back");
		Key_SetBinding('q', "wave 4");
		Cbuf_AddServerText("bind BTN_SOUTH +hook\n");
		tr_frames();

		T_REQUIRE(tm_open(&tm_pages[0]) && tm_goto("reset to defaults"));
		tm_key(K_ENTER);

		if (wait == 1)
		{
			Cbuf_AddText("wait\n");
			Cbuf_Execute();
			cmd_wait = Sys_Milliseconds() + 1000;	/* in force at the press, however slow this computer is */
		}
		else if (wait == 2)
		{
			Cbuf_AddServerText("wait\nwait\nwait\nwait\nwait\nwait\nwait\nwait\nwait\nwait\n");
		}

		tm_key(K_ENTER);
		T_EQ_INT(cmd_text.cursize > 0, wait > 0);	/* the files are held back, or have run */
		tr_frames();

		for (int k = 0; k < K_LAST; k++)
		{
			if (strcmp(Key_PlayerBinding(k), tr_start[k]) || Key_BindingIsServer(k))
			{
				t_fail(__FILE__, __LINE__, "%s, %s: key %d has \"%s\"%s, a new game \"%s\"", kinds[kind].name, waits[wait],
					k, Key_PlayerBinding(k), Key_BindingIsServer(k) ? " under a server's" : "", tr_start[k]);
			}
		}

		tm_leave(&tm_pages[0], false);
	}

	tr_teardown();
}

/*
 * TASK400: the keys behind a reset are those of a first start, the player's own, whatever they were before it and whatever
 * text of a server waits in the buffer: W, A, S and D where the files walk as in 1997, and what a yq2.cfg or another game's
 * default.cfg has. The mouse looks up and down where the first are given, and stays as it was with the others.
 */
TEST(menu_reset_gives_the_keys_of_a_first_start)
{
	static const struct { const char *name, *defaults, *yq2, *want; } files[] = {
		{"1997's keys", "unbindall\n@" KEYS_1997, NULL, KEYS_WASD},
		{"a yq2.cfg that binds nothing", "unbindall\n@" KEYS_1997, "@set crosshair 1\n", KEYS_1997},
		{"other keys", "unbindall\n@bind e +forward\nbind d +back\n", NULL, "bind e +forward\nbind d +back\n"}};
	static const char *const before[] = {KEYS_1997, KEYS_WASD, "bind w \"use Railgun\"\nbind UPARROW +mine\n", ""};
	static const char *const servers[] = {"", "bind w +hook\nbind UPARROW +hook\nunbindall\n", "wait\nbind s +hook\nbind_wasd\n",
		"unbindall\nbind w +forward\nbind a +moveleft\n"};
	static char want[K_LAST][64];
	int k;

	tr_setup();

	for (size_t i = 0; i < ARRLEN(files) * ARRLEN(before) * ARRLEN(servers) * 2; i++)
	{
		const int file = i % ARRLEN(files), was = i / ARRLEN(files) % ARRLEN(before);
		const int server = i / ARRLEN(files) / ARRLEN(before) % ARRLEN(servers), waits = i / ARRLEN(files) / ARRLEN(before) / ARRLEN(servers);

		tr_file("default.cfg", files[file].defaults, waits);
		tr_file("yq2.cfg", files[file].yq2, waits);
		Key_FreeBindings();
		Cbuf_AddText(files[file].want);
		tr_frames();

		for (k = 0; k < K_LAST; k++)
		{
			Q_strlcpy(want[k], Key_PlayerBinding(k), sizeof(want[k]));
		}

		Key_FreeBindings();
		Cbuf_AddText(before[was]);
		Cbuf_AddText("set freelook 0\n");
		tr_frames();
		T_REQUIRE(tm_open(&tm_pages[0]) && tm_goto("reset to defaults"));
		tm_key(K_ENTER);
		Cbuf_AddServerText(servers[server]);
		tm_key(K_ENTER);
		tr_frames();

		for (k = 0; k < K_JOY_FIRST_BTN; k++)
		{
			if (strcmp(Key_PlayerBinding(k), want[k]) || (want[k][0] && Key_BindingIsServer(k)))
			{
				t_fail(__FILE__, __LINE__, "%s, before %d, server %d, waits %d: key %d has \"%s\"%s, not \"%s\"", files[file].name, was,
					server, waits, k, Key_PlayerBinding(k), Key_BindingIsServer(k) ? " under a server's" : "", want[k]);
			}
		}

		T_EQ_STR(Cvar_VariableString("freelook"), file ? "0" : "1");

		tm_leave(&tm_pages[0], false);
	}

	tr_teardown();
}

/*
 * All of the reset is done or none of it, the gamepad's part too, however full the command buffer is: a server fills it
 * behind a wait, with one byte less each time, past the room for the lines and for the longer file. The row says which.
 */
TEST(menu_reset_is_whole_or_nothing)
{
	static char fill[65536], yq2[512];
	int whole = 0, none = 0;

	T_REQUIRE((size_t)cmd_text.maxsize <= sizeof(fill));
	tr_setup();
	tr_file("default.cfg", "unbindall\nbind e +forward\n", false);
	memset(yq2, 'c', sizeof(yq2) - 1);
	memcpy(yq2, "bind x +back\n//", 15);
	t_write_file("data/baseq2/yq2.cfg", yq2, sizeof(yq2) - 1);

	for (int room = 1; room < 700; room++)
	{
		const int len = cmd_text.maxsize - room;
		const char *says;
		qboolean done;

		Key_FreeBindings();
		Key_SetBinding(K_TRIG_RIGHT, "+moveup");
		Key_SetBinding('e', "+back");
		T_REQUIRE(tm_open(&tm_pages[0]) && tm_goto("reset to defaults"));
		tm_key(K_ENTER);

		for (int i = 0; i < len; i++)
		{
			fill[i] = (i % 1000 == 999 || i == len - 1) ? '\n' : '/';
		}

		fill[len] = '\0';
		Cbuf_AddServerText(fill);
		T_REQUIRE((int)cmd_text.cursize == len);
		cmd_wait = Sys_Milliseconds() + 100000;
		tm_key(K_ENTER);
		says = ((const menucommon_s *)Menu_ItemAtCursor(M_GetActiveMenu()))->statusbar;
		tr_frames();

		done = !strcmp(Key_PlayerBinding('e'), "+forward");
		whole += done;
		none += !done;

		if (strcmp(Key_PlayerBinding(K_TRIG_RIGHT), done ? "+attack" : "+moveup") ||
			strcmp(Key_PlayerBinding('x'), done ? "+back" : "") ||
			strcmp(says, done ? "controls as at a first start; asks first" : "nothing was reset: try again in a moment"))
		{
			t_fail(__FILE__, __LINE__, "room for %d: e \"%s\", x \"%s\", the gamepad's trigger \"%s\", the row says \"%s\"", room,
				Key_PlayerBinding('e'), Key_PlayerBinding('x'), Key_PlayerBinding(K_TRIG_RIGHT), says);
			break;
		}

		tm_leave(&tm_pages[0], false);
	}

	T_CHECK(none > 500 && whole > 100);
	tr_teardown();
}

/* files that are not there, or have no "unbindall", leave the gamepad with the commands of a new game too */
TEST(menu_reset_without_an_unbindall)
{
	const char *cmd;
	int key;

	tr_setup();

	for (int there = 0; there < 2; there++)
	{
		tr_file("default.cfg", there ? "bind e +forward\n" : NULL, false);
		Key_SetBinding(K_TRIG_RIGHT, "+moveup");
		T_REQUIRE(tm_open(&tm_pages[0]) && tm_goto("reset to defaults"));
		tm_key(K_ENTER);
		tm_key(K_ENTER);

		for (int i = 0; PadMap_Default(i, &key, &cmd); i++)
		{
			T_EQ_STR(Key_PlayerBinding(key), cmd);
		}

		tm_leave(&tm_pages[0], false);
	}

	tr_teardown();
}

/*
 * A server that binds a button while the files wait does not keep the player's own from it, and what it binds later is its
 * own.
 */
TEST(menu_reset_is_the_players_beside_a_server)
{
	static char between[] = "bind TRIG_RIGHT +hook";

	tr_setup();
	tr_file("default.cfg", "unbindall\n@bind e +forward\n", true);
	T_REQUIRE(tm_open(&tm_pages[0]) && tm_goto("reset to defaults"));
	tm_key(K_ENTER);
	tm_key(K_ENTER);
	T_REQUIRE(cmd_text.cursize > 0);
	Cmd_ExecuteServerString(between);
	T_CHECK(Key_BindingIsServer(K_TRIG_RIGHT));
	Cbuf_AddServerText("bind BTN_SOUTH +hook\n");
	tr_frames();

	T_EQ_STR(Key_PlayerBinding(K_TRIG_RIGHT), "+attack");
	T_CHECK(!Key_BindingIsServer(K_TRIG_RIGHT));
	T_EQ_STR(Key_PlayerBinding(K_BTN_SOUTH), "+moveup");
	T_CHECK(Key_BindingIsServer(K_BTN_SOUTH));

	tm_leave(&tm_pages[0], false);
	tr_teardown();
}

/* the last step of the reset is the player's alone: no text of a server or of a level runs it, by an alias or a key neither */
TEST(menu_reset_step_is_refused_to_a_server)
{
	const char *cmd;
	int key;

	tr_setup();
	Cbuf_AddText("alias t_mine bind_gamepad\n");
	Cbuf_AddServerText("bind_gamepad\nalias t_its bind_gamepad\nt_mine\nbind e bind_gamepad\n");
	Cbuf_AddGameText("bind_gamepad\nt_mine\n");
	Cbuf_AddText("t_its\n");
	tr_frames();
	Key_AddBindingText('e', "bind_gamepad");
	tr_frames();

	for (int i = 0; PadMap_Default(i, &key, &cmd); i++)
	{
		T_EQ_STR(Key_PlayerBinding(key), "");
	}

	Key_SetBinding(K_TRIG_RIGHT, "+mine");
	Cbuf_AddText("t_mine\n");
	tr_frames();

	for (int i = 0; PadMap_Default(i, &key, &cmd); i++)
	{
		T_EQ_STR(Key_PlayerBinding(key), key == K_TRIG_RIGHT ? "+mine" : cmd);
	}

	/* and so is the one of the keyboard (TASK400) */
	t_console_reset();
	Cbuf_AddText(KEYS_1997 "alias t_mine bind_wasd\nalias t_my_own bind_wasd\n");
	Cbuf_AddServerText("bind_wasd\nalias t_its bind_wasd\nt_mine\nbind g bind_wasd\n");
	Cbuf_AddGameText("bind_wasd\nt_mine\n");
	Cbuf_AddText("t_its\n");
	tr_frames();
	Key_AddBindingText('g', "bind_wasd");
	tr_frames();
	T_CONSOLE_HAS("bind_wasd: refused from a server's or a demo's text.");
	T_EQ_STR(Key_PlayerBinding(K_UPARROW), "+forward");
	T_EQ_STR(Key_PlayerBinding('w'), "");
	Cbuf_AddText("t_my_own\n");
	tr_frames();
	T_EQ_STR(Key_PlayerBinding(K_UPARROW), "");
	T_EQ_STR(Key_PlayerBinding('w'), "+forward");

	tr_teardown();
}

/* what sdl3.c says is connected (IN_Devices, cut out of it as the speeds are), and what the gamepad has: each of the 1024
   states. Without show_gamepad it says nothing of a motor or a gyro */
static qboolean td_open, td_keyboard, td_mouse, td_pad, td_touch, td_rumble, td_gyro;
static int td_sensors;    /* of the gamepad: 1 a gyro, 2 an acceleration sensor */
static cvar_t td_in_touch;
#define IN_InputOpen() td_open
#define SDL_HasKeyboard() td_keyboard
#define SDL_HasMouse() td_mouse
#define SDL_GamepadHasSensor(pad, sensor) ((td_sensors & (sensor)) != 0)
#define SDL_SENSOR_GYRO 1
#define SDL_SENSOR_ACCEL 2
#define show_gamepad td_pad
#define show_haptic td_rumble
#define show_gyro td_gyro
#define touch_in_use td_touch
#define in_touch (&td_in_touch)
static int
#include "in_devices.inc"
#undef IN_InputOpen
#undef SDL_HasKeyboard
#undef SDL_HasMouse
#undef SDL_GamepadHasSensor
#undef SDL_SENSOR_GYRO
#undef SDL_SENSOR_ACCEL
#undef show_gamepad
#undef show_haptic
#undef show_gyro
#undef touch_in_use
#undef in_touch

TEST(devices_are_what_sdl_and_in_touch_say)
{
	for (int n = 0; n < 1024; n++)
	{
		int want = 0;

		td_open = (n & 1) != 0;
		td_keyboard = (n & 2) != 0;
		td_mouse = (n & 4) != 0;
		td_pad = (n & 8) != 0;       /* a gamepad, or the touch sticks in its place */
		td_touch = (n & 16) != 0;    /* they are */
		td_in_touch.value = (n & 32) != 0;
		td_rumble = (n & 64) != 0;
		td_gyro = (n & 128) != 0;    /* the game took both sensors */
		td_sensors = n >> 8;

		if (td_open)
		{
			want = (td_keyboard ? INDEV_KEYBOARD : 0) | (td_mouse ? INDEV_MOUSE : 0);
			want |= (td_pad && !td_touch) ? INDEV_GAMEPAD : 0;
			want |= (td_pad && td_touch && td_in_touch.value) ? INDEV_TOUCHSTICKS : 0;
			want |= (td_pad && td_rumble) ? INDEV_RUMBLE : 0;
			/* both sensors, and yet not taken: they would not be turned on */
			want |= !td_pad ? 0 : td_gyro ? INDEV_GYRO : (td_sensors == 1) ? INDEV_GYRO_ALONE : 0;
		}

		T_EQ_INT(td_Devices(), want);
	}
}

/*
 * gender, which the engine derives from skin (CL_FixUpGender, the real one of cl_main.c) as it sends the player's
 * settings, a frame after one of them changed (FIX482).
 */
void cmds_CL_FixUpGender(void);
extern cvar_t *skin, *gender, *gender_auto;

static void
tg_update(void)
{
	/* CL_SendCmd */
	if (userinfo_modified)
	{
		cmds_CL_FixUpGender();
		userinfo_modified = false;
	}
}

static void
tg_saved(int line, const char *skins, const char *genders)
{
	const char *name = "skin", *want = skins;

	tm_saved("", true);

	for (int i = 0; i < 2; i++, name = "gender", want = genders)
	{
		const char *saved = tm_saved(name, false);

		if (strcmp(saved ? saved : "(no line)", want ? want : "(no line)"))
		{
			t_fail(__FILE__, line, "config.cfg has %s \"%s\", want \"%s\"", name, saved ? saved : "(no line)",
				want ? want : "(no line)");
		}
	}
}

/* the program has started with those in config.cfg, and the first frame is over */
static void
tg_start(const char *automatic, const char *skins, const char *genders)
{
	tm_line(false, va("set rate 8000\nset gender_auto x\nset gender_auto %s\nset skin x/x\nset skin %s\nset gender x\nset gender %s\n",
		automatic, skins, genders));
	tg_update();
	gender->modified = false;
	T_EQ_STR(gender->string, genders);
}

static int tg_ran;
static void tg_Command_f(void) { tg_ran++; }

/* the player's line whose command is the gender: how often it ran */
static int
tg_line(const char *line)
{
	tg_ran = 0;
	tm_line(false, line);
	return tg_ran;
}

/* the gender of a server's skin is in force for the session, and config.cfg has the player's */
TEST(gender_of_a_servers_skin_is_not_saved)
{
	static const struct { const char *automatic, *skin, *gender; } owns[] = {
		{"1", "male/grunt", "male"}, {"1", "female/athena", "female"}, {"1", "male/grunt", "none"},
		{"0", "male/grunt", "female"},
	};
	static const struct { const char *lines[2], *gender; } servers[] = {
		{{"set skin female/venus\n"}, "female"},
		{{"set skin cyborg/oni911\n"}, "male"},
		{{"set skin tank/red\n"}, "none"},
		{{"set skin crackhor/athena\n", "set skin cyborg/oni911\n"}, "male"},
		{{"set skin tank/red\n", "set rate 7777\n"}, "none"},
	};
	/* a server's lines, or with a - in front the running game's; the player has female/athena. What runs: "$gender my words",
	   and "$gender" alone */
	static const struct { const char *automatic, *lines[2], *gender; int words, alone; } both[] = {
		{"1", {"set gender_auto 0; reset gender_auto\n", "set skin cyborg/oni911\n"}, "male", 0, 1},
		{"0", {"set gender_auto 1\n", "reset skin\n"}, "male", 0, 1},
		{"0", {"reset gender_auto\n", "reset skin\n"}, "male", 1, 1},
		{"0", {"reset gender_auto\n", "-set skin tank/red\n"}, "none", 0, 0},
		{"0", {"set gender_auto 1\n", "-set skin tank/red\n"}, "none", 0, 0},
		{"0", {"-set gender_auto 1\n", "set skin tank/red\n"}, "none", 0, 0},
		/* the text stays */
		{"1", {"-set skin tank/red\n", "set skin tank/blue\n"}, "none", 0, 1},
		{"1", {"set skin tank/red\n", "-set skin tank/blue\n"}, "none", 0, 0},
	};
	cvar_t *const kept[] = {skin, gender, gender_auto};

	tm_setup();
	skin = Cvar_Get("skin", "male/grunt", CVAR_USERINFO | CVAR_ARCHIVE);
	gender = Cvar_Get("gender", "male", CVAR_USERINFO | CVAR_ARCHIVE);
	gender_auto = Cvar_Get("gender_auto", "1", CVAR_ARCHIVE);
	skin->flags = gender->flags = CVAR_USERINFO | CVAR_ARCHIVE;
	Cvar_Get("rate", "8000", CVAR_USERINFO)->flags |= CVAR_USERINFO;
	Cmd_AddCommand("male", tg_Command_f);
	Cmd_AddCommand("female", tg_Command_f);
	Cmd_AddCommand("none", tg_Command_f);

	for (size_t n = 0; n < ARRLEN(owns) * ARRLEN(servers) * 4; n++)
	{
		const char *own = owns[n / 4 / ARRLEN(servers)].gender, *skins = owns[n / 4 / ARRLEN(servers)].skin;
		const char *const automatic = owns[n / 4 / ARRLEN(servers)].automatic;
		const char *const *lines = servers[(n / 4) % ARRLEN(servers)].lines;
		qboolean changed = false;

		tg_start(automatic, skins, own);
		T_EQ_INT(tg_line("$gender my words\n"), 1);

		for (int i = 0; i < 2 && lines[i]; i++)
		{
			/* another server's, or the running game's */
			(n % 4 ? Cbuf_AddServerText : Cbuf_AddGameText)(lines[i]);
			Cbuf_Execute();
			tg_update();
			changed |= (strcmp(gender->string, own) != 0);
		}

		T_EQ_STR(gender->string, automatic[0] == '1' ? servers[(n / 4) % ARRLEN(servers)].gender : own);
		tg_saved(__LINE__, NULL, own);

		/* one that follows from a server's skin decides no command over words of the player's, and one from the running
		   game's, which counts as words of both, none at all (FIX512) */
		T_EQ_INT(tg_line("$gender my words\n"), !changed);
		T_EQ_INT(tg_line("$gender\n"), !changed || n % 4);
		T_EQ_INT(tg_line("vstr gender\n"), 1);

		if (n % 4 == 2)
		{
			/* the config files that run as the connection ends */
			tm_line(false, va("set gender \"%s\"\nset skin \"%s\"\n", own, skins));
			tg_update();
			tg_saved(__LINE__, skins, gender->string);

			/* a gender that no skin gives is there again, where the server's skin gave another */
			if (strcmp(own, "none") || strcmp(servers[(n / 4) % ARRLEN(servers)].gender, "none"))
			{
				T_EQ_STR(gender->string, own);
			}
		}
		else if (n % 4 == 3)
		{
			/* the player picks one: it sets the gender and saves it, also the one that is in force */
			tm_line(false, "set skin female/jezebel\n");
			tg_update();
			tg_saved(__LINE__, "female/jezebel", automatic[0] == '1' ? "female" : own);
			tm_line(false, "set skin male/viper\n");
			tg_update();
			tg_saved(__LINE__, "male/viper", automatic[0] == '1' ? "male" : own);
		}
	}

	/* gender follows from gender_auto too: the owner of the two that may do less decides what runs, and a gender whose
	   text stays goes to the new one */
	for (size_t n = 0; n < ARRLEN(both); n++)
	{
		tg_start(both[n].automatic, "female/athena", "female");

		for (int i = 0; i < 2; i++)
		{
			(both[n].lines[i][0] == '-' ? Cbuf_AddGameText : Cbuf_AddServerText)(both[n].lines[i] + (both[n].lines[i][0] == '-'));
			Cbuf_Execute();
			tg_update();
		}

		if (strcmp(gender->string, both[n].gender) || tg_line("$gender my words\n") != both[n].words ||
			tg_line("$gender\n") != both[n].alone || !tg_line("vstr gender\n"))
		{
			t_fail(__FILE__, __LINE__, "row %d, %.20s: gender_auto %d, skin %d, gender %s %d", (int)n + 1, both[n].lines[0],
				Cvar_ServerWrote("gender_auto"), Cvar_ServerWrote("skin"), gender->string, Cvar_ServerWrote("gender"));
		}

		tg_saved(__LINE__, NULL, "female");
	}

	/* a server that names gender, or turns gender_auto on, gives the player no gender either */
	tg_start("1", "male/grunt", "male");
	tm_line(true, "set gender female\n");
	tg_update();
	T_EQ_STR(gender->string, "female");
	tg_saved(__LINE__, "male/grunt", NULL);
	tg_start("0", "male/grunt", "female");
	tm_line(true, "set gender_auto 1\nset rate 7778\n");
	tg_update();
	T_EQ_STR(gender->string, "male");
	tg_saved(__LINE__, "male/grunt", "female");

	Cmd_RemoveCommand("male");
	Cmd_RemoveCommand("female");
	Cmd_RemoveCommand("none");
	skin = kept[0];
	gender = kept[1];
	gender_auto = kept[2];
	tm_teardown();
}

/* ogg.c's, whose own copy test_ogg.c keeps to itself */
static int tm_music;
int tm_OGG_Status(void) { return tm_music; }
static void tm_ogg_f(void) { tm_music = (tm_music == PLAY) ? PAUSE : (tm_music == PAUSE) ? PLAY : tm_music; }
void VID_Preset_f(void);

/* vid_preset opens a page and leaves it: in a single-player game with ogg_pausewithgame the music that played goes on, as
   after Esc on that page, also when an open menu had paused it; it starts none, and in the attract loop it is let be */
TEST(menu_vid_preset_lets_the_music_go_on)
{
	static const struct { const char *with; int music; qboolean menu, attract; int after; } rows[] = {
		{"1", PLAY, false, false, PLAY}, {"1", PLAY, true, false, PLAY}, {"1", STOP, false, false, STOP},
		{"1", STOP, true, false, STOP}, {"1", PLAY, false, true, PLAY}, {"0", PLAY, false, false, PLAY},
		{"0", PAUSE, false, false, PAUSE},
	};
	qboolean attract = cl.attractloop;

	tm_setup();
	Cvar_Get("ogg_pausewithgame", "0", CVAR_ARCHIVE);
	Cmd_AddCommand("ogg", tm_ogg_f);
	Cmd_AddCommand("vid_preset", VID_Preset_f);

	for (size_t i = 0; i < ARRLEN(rows) * 2; i++)
	{
		size_t n = i / 2;

		M_ForceMenuOff();
		SZ_Clear(&cmd_text);
		Cvar_Set("ogg_pausewithgame", (char *)rows[n].with);
		cl.attractloop = rows[n].attract;
		tm_music = rows[n].music;

		if (rows[n].menu)
		{
			M_Menu_Options_f();
			Cbuf_Execute();
			T_EQ_INT(tm_music, (rows[n].music == PLAY) ? PAUSE : rows[n].music);
		}

		if (i % 2)
		{
			t_console_reset();
			tm_line(false, "vid_preset quality\n");
			T_CONSOLE_HAS("vid_preset: Quality");
		}
		else
		{
			/* the player's way: that page, and Esc */
			M_ForceMenuOff();
			M_Menu_Video_f();
			Cbuf_Execute();
			M_PopMenu(false);
			Cbuf_Execute();
		}

		T_CHECK(M_GetActiveMenu() == NULL);
		if (tm_music != rows[n].after)
		{
			t_fail(__FILE__, __LINE__, "row %d by %s: the music is %d, not %d", (int)n + 1, (i % 2) ? "vid_preset" : "Esc",
				tm_music, rows[n].after);
		}
	}

	M_ForceMenuOff();
	cl.attractloop = attract;
	tm_music = 0;
	Cmd_RemoveCommand("vid_preset");
	Cmd_RemoveCommand("ogg");
	Cvar_Set("ogg_pausewithgame", "0");
	tm_teardown();
}

/*
 * TASK345: both keyboard presets reach every action of the controls menu's
 * Keys page, bindnames above, with a key of the keyboard or the mouse. The
 * omissions, each with its reason (doc/020 and docs/runbook/TASK337.md say
 * the same): classic binds no previous-weapon key in the original
 * default.cfg; WASD turns and looks with the mouse (free look is on by
 * default), so it has no key for these. An omission that the preset binds,
 * or that is no action of the page, is out of date.
 */
TEST(menu_presets_reach_every_action_of_the_keys_page)
{
	static const char *const omits[][8] = {
		[KEYPRESET_WASD] = { "+left", "+right", "+lookup", "+lookdown", "+mlook", "+klook", "+strafe" },
		[KEYPRESET_CLASSIC] = { "weapprev" },
	};

	for (int p = KEYPRESET_WASD; p <= KEYPRESET_CLASSIC; p++)
	{
		size_t omitted = 0, listed = 0;

		while (listed < ARRLEN(omits[p]) && omits[p][listed])
		{
			listed++;
		}

		for (size_t i = 0; i < ARRLEN(bindnames); i++)
		{
			const qboolean omit = tm_in(bindnames[i][0], omits[p], listed);
			qboolean bound = false;
			const char *cmd;
			int key;

			for (int row = 0; KeyPreset_Row(p, row, &key, &cmd); row++)
			{
				bound |= !strcmp(cmd, bindnames[i][0]) && KeyPreset_InScope(p, key);
			}

			omitted += omit;

			if (bound == omit)
			{
				t_fail(__FILE__, __LINE__, "preset %d, \"%s\" (%s): %s", p, bindnames[i][1], bindnames[i][0],
					omit ? "bound, and listed as left out" : "no key");
			}
		}

		T_EQ_INT(omitted, listed);
	}
}

/* AR-4 of the review of 2026-12-27: "handedness" shows the player's while the engine has lent the setting its 0 (FIX548) */
TEST(menu_handedness_shows_what_waits)
{
	tm_setup();
	tm_reset(tm_runs[0].renderer, tm_runs[0].hdr);
	Cvar_SetByPlayer("hand", "2");
	Cvar_Borrow("hand", "0");
	T_EQ_STR(Cvar_VariableString("hand"), "0");
	M_Menu_PlayerConfig_f();
	T_EQ_INT(s_player_handedness_box.curvalue, 2);
	M_ForceMenuOff();
	Cvar_GiveBack("hand");
	T_EQ_STR(Cvar_VariableString("hand"), "2");
	tm_teardown();
}
