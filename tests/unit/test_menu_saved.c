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

/* the stubs of the client that other tests count on keep these names */
#define M_AddToServerList tm_AddToServerList
#define M_Covered tm_Covered
#define M_Draw tm_Draw
#define M_Free tm_Free
#define M_Init tm_Init
#define M_Menu_Main_f tm_Menu_Main_f
#define M_UpscalePageShown tm_UpscalePageShown
#define Touch_Supported tm_Touch_Supported
#include "../../src/client/menu/menu.c"
#include "../../src/client/input/header/input.h"

extern sizebuf_t cmd_text;     /* src/common/cmdparser.c */
extern char fs_gamedir[MAX_OSPATH];
extern qboolean stub_real_menus;   /* test_gfx_saved.c: the video menu's pages are in the stack of menu.c above */
void stub_video_starts(void);
void stub_video_restarts(void);

/* what sdl3.c, vid.c, cl_view.c and the upscaler give menu.c */
int Touch_Supported(void) { return 1; }
cvar_t *freelook, *gyro_mode, *joy_layout, *joy_pitchspeed, *lookstrafe, *m_pitch;
qboolean japanese_confirm, show_gyro = true, show_haptic = true;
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
qboolean IN_NumpadIsOn(void) { return false; }
qboolean IsCalibrationZero(void) { return false; }
void StartCalibration(void) { }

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
	{"s_ropts_menu", M_Menu_Video_f, {"render options..."}, NULL, true},
	{"s_rt_menu", M_Menu_Video_f, {"ray tracing..."}, NULL, true},
	{"s_tune_menu", M_Menu_Video_f, {"ray tracing...", "tuning..."}, NULL, true},
	{"s_opt_menu", M_Menu_Video_f, {"ray tracing...", "optimizer..."}, "run", true},
};

/* pages of the table that tm_walk does not open, and rows of it that name something else than a cvar */
static const char *const tm_other[] = {
	"s_gfx_menu/",              /* gfx_restore_over_a_server_value_is_saved */
	"s_dmoptions_menu/",        /* dmflags, not archived: never in config.cfg */
	"s_keys_menu/", "s_multiplayer_keys_menu/", "s_controller_buttons_menu/",
	"s_controller_alt_buttons_menu/",   /* bindings: tests/unit/test_keybind.c */
	"s_video_menu/s_gfx_list",         /* gfx_preset_over_a_server_value_is_saved */
	"s_video_menu/s_apply_action",     /* the walk ends with it */
	"s_ask_menu/",                      /* the walk answers it with a "yes" (tm_leave) */
	"s_loadgame_menu/",                 /* the command load */
	"s_joy_menu/s_joy_preset_box",      /* writes what sdl3.c says, as the slider in its place does */
	"s_upscale_menu/",                  /* the command upscale_textures */
	"s_video_menu/s_display_list",     /* iOS only, greyed: writes nothing */
	"s_ropts_menu/s_mfx_interp_list",   /* not built yet, greyed everywhere */
	"s_rt_menu/s_rt_defaults_action",   /* menu_reset_to_defaults_is_saved */
	"s_optres_menu/", "s_opt_menu/s_opt_flip", "s_tune_menu/s_tune_ab",   /* the command rt_ab */
	"s_tune_menu/s_tune_restart", "s_startserver_menu/s_startserver_start_action",
};

/* no archive flag in the engine, so never in config.cfg, whoever wrote them (menu_unsaved_cvars_are_not_archived) */
static const char *const tm_unsaved[] = {
	"capturelimit", "coop", "deathmatch", "fraglimit", "gamerules", "maxclients", "singleplayer", "timelimit",
};

/* items that hold a choice for another item, or write a cvar of tm_unsaved */
static const char *const tm_no_cvar[] = {
	"initial map", "preset name", "rules", "time limit", "frag limit", "max players",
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

/* value into name as a server's line writes it, whatever it held; one that a server may not write
   (the allow_download settings, FIX531) keeps the player's, and has it from the player */
static void
tm_server(const char *name, const char *value)
{
	tm_line(false, va("set %s \"%s0\"\n", name, value));
	tm_line(true, va("set %s \"%s\"\n", name, value));

	if (Cvar_IsPlayerOnly(name))
	{
		T_EQ_STR(Cvar_VariableString(name), va("%s0", value));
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
		Cvar_WriteVariables(path);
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

		base = !strcmp(name, "vid_renderer") ? renderer : (!strcmp(name, "r_hdr") || !strcmp(name, "r_metalfx")) ? hdr : base;
		tm_server(name, base);
		Q_strlcpy(tm_cvars[i].was, base, sizeof(tm_cvars[i].was));
	}

	Cvar_Set("vid_preset_saved", "");
	stub_video_starts();
	T_EQ_STR(vid_loaded_renderer, renderer);
}

/* value into name as the text of the game that runs here writes it (FIX455), whatever it held */
static void
tm_game(const char *name, const char *value)
{
	tm_line(false, va("set %s \"%s0\"\n", name, value));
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

/* "invert mouse" and "invert pitch" say yes for a speed below 0, and no for any other */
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
	{"mylib", "0"}, {"soft", "0"}, {"metal", "0"}, {"metal", "1"},   /* HDR and MetalFX off, and on */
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
		/* the touch controls are an iPhone's (TASK382) */
		VidRules_SetPlatform(!strcmp(p->page, "s_joy_menu") ? VIDPLAT_IOS : VIDPLAT_MAC);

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

/* the cvars left out above are in no config.cfg, whoever wrote them */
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
	T_REQUIRE(tm_open(&video) && tm_goto("aniso filtering"));
	tm_key(K_RIGHTARROW);
	tm_key(K_LEFTARROW);
	tm_leave(&video, false);
	T_EQ_STR(tm_saved("r_anisotropic", true), "4");

	/* and a line of a server's own takes a value back */
	tm_server("r_vsync", "2");
	T_CHECK(tm_saved("r_vsync", true) == NULL);

	/* a server writes the renderer while the page shows the one it wrote before: "apply" leaves it, unsaved */
	T_REQUIRE(tm_open(&video));
	tm_server("vid_renderer", "soft");
	tm_leave(&video, true);
	T_EQ_STR(Cvar_VariableString("vid_renderer"), "soft");
	T_CHECK(tm_saved("vid_renderer", true) == NULL);

	/* the software renderer's filter, from off to on; the walk goes the other way */
	tm_reset("soft", "0");
	tm_server("sw_texture_filtering", "0");
	T_REQUIRE(tm_open(&video) && tm_goto("texture filter"));
	tm_key(K_RIGHTARROW);
	tm_leave(&video, false);
	T_EQ_STR(tm_saved("sw_texture_filtering", true), "1");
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
		{0, "mouse speed", "sensitivity", "5", K_RIGHTARROW, "5.500000", TEXT_PLAYER},
		{3, "yaw sensitivity", "gyro_yawsensitivity", "-2", K_RIGHTARROW, "2.100000", TEXT_PLAYER},
		{0, "invert mouse", "m_pitch", "5000", K_RIGHTARROW, "-1", TEXT_PLAYER},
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
			M_GetActiveMenu()->cursor = 0;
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
		{0, "mouse speed", "sensitivity", "nan", K_RIGHTARROW, "0"},
		{0, "mouse speed", "sensitivity", "nan", K_LEFTARROW, "0"},
		{0, "mouse speed", "sensitivity", "inf", K_RIGHTARROW, "11"},
		{0, "effects volume", "s_volume", "nan", K_RIGHTARROW, "0"},
		{1, "pitch speed", "joy_pitchspeed", "nan", K_RIGHTARROW, "0"},
		/* the size that the item does not show is the default's: 1 here */
		{0, "invert mouse", "m_pitch", "0", K_RIGHTARROW, "-1"},
		{0, "invert mouse", "m_pitch", "nan", K_RIGHTARROW, "-1"},
		{0, "invert mouse", "m_pitch", "5000", K_RIGHTARROW, "-1"},
		{0, "invert mouse", "m_pitch", "-5000", K_LEFTARROW, "1"},
		{1, "invert pitch", "joy_pitchspeed", "0", K_RIGHTARROW, "-1"},
		{1, "invert pitch", "joy_pitchspeed", "nan", K_RIGHTARROW, "-1"},
		{1, "invert pitch", "joy_pitchspeed", "5000", K_RIGHTARROW, "-1"},
		{1, "invert pitch", "joy_pitchspeed", "-5000", K_LEFTARROW, "1"},
		/* and so is the sign that a slider does not show */
		{3, "yaw sensitivity", "gyro_yawsensitivity", "-2", K_RIGHTARROW, "2.100000"},
		{3, "pitch sensitivity", "gyro_pitchsensitivity", "-2", K_LEFTARROW, "1.900000"},
		/* the lower threshold pushes the upper one no further than that slider goes */
		{3, "upper thresh", "gyro_accel_upper_thresh", "1000", K_LEFTARROW, "300"},
		/* a list writes a number of its own */
		{0, "crosshair", "crosshair", "nan", K_RIGHTARROW, "1"},
		{0, "always run", "cl_run", "nan", K_LEFTARROW, "0"},
		{0, "OGG playback mode", "ogg_shuffle", "nan", K_RIGHTARROW, "1"},
		{8, "vertical sync", "r_vsync", "nan", K_LEFTARROW, "0"},
		{8, "fullscreen", "vid_fullscreen", "nan", K_RIGHTARROW, "1"},
		{8, "aniso filtering", "r_anisotropic", "nan", K_RIGHTARROW, "2"},
		/* the other half of a pair stays, but for one that is no number or that Metal does not take */
		{11, "sun elevation", "r_rt_sun_angles", "nan nan", K_RIGHTARROW, "60 45"},
		{11, "sun azimuth", "r_rt_sun_angles", "nan nan", K_RIGHTARROW, "55 50"},
		{11, "sun azimuth", "r_rt_sun_angles", "10", K_RIGHTARROW, "55 50"},	/* not two numbers */
		{11, "sun elevation", "r_rt_sun_angles", "10 -inf", K_RIGHTARROW, "15 45"},
		{11, "sun azimuth", "r_rt_sun_angles", "inf 20", K_LEFTARROW, "55 15"},
		{11, "sun elevation", "r_rt_sun_angles", "10 777", K_RIGHTARROW, "15 45"},
		{11, "sun elevation", "r_rt_sun_angles", "10 360", K_RIGHTARROW, "15 45"},
		{11, "sun elevation", "r_rt_sun_angles", "10 -5", K_RIGHTARROW, "15 45"},
		{11, "sun elevation", "r_rt_sun_angles", "10 0", K_RIGHTARROW, "15 0"},
		{11, "sun azimuth", "r_rt_sun_angles", "95 20", K_RIGHTARROW, "55 25"},
		{11, "sun azimuth", "r_rt_sun_angles", "-5 20", K_RIGHTARROW, "55 25"},
		{11, "sun azimuth", "r_rt_sun_angles", "90 20", K_RIGHTARROW, "90 25"},
		{11, "sun azimuth", "r_rt_sun_angles", "0 20", K_RIGHTARROW, "0 25"},
		/* no other scaler on this GPU: the key changed nothing, and the one it has not stays the server's */
		{11, "scaler", "r_metalfx", "2", K_RIGHTARROW, NULL},
		{11, "scaler", "r_metalfx", "2", K_LEFTARROW, "1"},
		{11, "scaler", "r_metalfx", "nan", K_RIGHTARROW, "1"},
	};

	tm_setup();
	Cvar_Set("r_metalfx_modes", "3");   /* off and the first scaler */

	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		const tm_page_t *p = &tm_pages[rows[i].page];
		const char *saved;

		tm_reset(p->by[0] ? "metal" : "mylib", "0");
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
	T_REQUIRE(tm_open(&tm_pages[11]) && tm_goto("scaler"));
	tm_server("r_metalfx", "1");
	tm_key(K_RIGHTARROW);
	tm_leave(&tm_pages[11], false);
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
		const tm_page_t *p = &tm_pages[i % 2];
		const char *cvar = (i % 2) ? "joy_pitchspeed" : "m_pitch", *item = (i % 2) ? "invert pitch" : "invert mouse";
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
	T_REQUIRE(tm_open(&tm_pages[3]) && tm_goto("yaw sensitivity"));
	tm_key(K_RIGHTARROW);
	tm_leave(&tm_pages[3], false);
	T_EQ_STR(tm_saved("gyro_yawsensitivity", true), "-2.100000");
	tm_teardown();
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
	const tm_page_t *p = &tm_pages[ARRLEN(tm_pages) - 1];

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

/* the ray tracing page's "reset to defaults" writes every row that it does not grey, as the player's */
TEST(menu_reset_to_defaults_is_saved)
{
	static const tm_page_t rt = {"s_rt_menu", M_Menu_Video_f, {"ray tracing..."}, "reset to defaults"};
	int changed = 0;

	tm_setup();
	tm_reset("metal", "0");

	for (int i = 0; i < tm_nrows; i++)
	{
		if (!strcmp(tm_rows[i].page, rt.page))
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

		if (strcmp(now, "0.777") && strcmp(now, tm_cvars[i].was))
		{
			changed++;
			T_EQ_STR(saved ? saved : "(no line)", now);
		}
		else
		{
			/* what tm_server left of a player-only one is the player's own value */
			T_EQ_STR(saved ? saved : "(no line)", Cvar_IsPlayerOnly(tm_cvars[i].name) ? tm_cvars[i].was : "(no line)");
		}
	}

	T_CHECK(changed > 5);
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
	tm_line(false, "set joy_advanced x\nset joy_advanced 1\n");
	Cmd_AddCommand("t_tj_update", tj_update);
	Cmd_AddCommand("t_tj_page", M_Menu_Joy_f);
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

/* the page's first item, "look sensitivity": the slider, or the list in its place that says "custom" */
static const void *
tj_first(void)
{
	return M_GetActiveMenu()->items[0];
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
		const qboolean named = line && strstr(line, "pitch") != NULL;
		/* the sign of a server's that named the speed goes, with the player's (FIX443) */
		const float sign = named ? 1.0f : Q_signf(atof(own->speeds[1]));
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
			/* one step of the item, which shows the number in force, or "custom" and the player's number */
			int shown;

			T_REQUIRE(tm_open(&tm_pages[1]) && tm_goto("look sensitivity"));
			shown = (tj_first() == &s_joy_preset_slider);
			preset = Cvar_VariableValue("joy_sensitivity") + (shown ? (n % 4 == 2 ? -1 : 1) : 0);
			preset = Q_min(preset, 8);
			tm_key((n % 4 == 2) ? K_LEFTARROW : K_RIGHTARROW);
			tm_leave(&tm_pages[1], false);

			if (line && strstr(line, " 8") && n % 4 == 3)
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

/* over speeds that a server named the page says "custom", over a server's number it shows that, and it writes nothing */
TEST(joy_page_leaves_the_players_sensitivity)
{
	static const char p7[] = "set joy_yawspeed 500\nset joy_pitchspeed 500\nset joy_extra_yawspeed 0\n"
		"set joy_extra_pitchspeed 0\nset joy_ramp_time 0\n";
	const tm_page_t *p = &tm_pages[1];
	const char *saved;

	tj_setup();

	for (int i = 0; i < 2; i++)
	{
		tj_start(&tj_owns[1]);
		tm_line(true, p7);
		i ? tm_line(true, "t_tj_page\n") : p->open();
		T_REQUIRE(tm_goto("look sensitivity"));
		T_CHECK(tj_first() == &s_joy_preset_box);
		T_EQ_STR(Cvar_VariableString("joy_sensitivity"), "5");
		saved = tm_saved("joy_sensitivity", true);
		T_EQ_STR(saved ? saved : "(no line)", "5");
		tm_leave(p, false);
		tj_update();
		tj_in_force(__LINE__, 7, 1);

		/* the player's own speeds give the number, as before, whoever opens the page */
		tj_start(&tj_owns[3]);
		i ? tm_line(true, "t_tj_page\n") : p->open();
		T_CHECK(tj_first() == &s_joy_preset_slider);
		tm_leave(p, false);
		tj_saved(__LINE__, "7", tj_owns[3].speeds);
	}

	/* a server's number between two presets stays its own */
	tj_start(&tj_owns[1]);
	tm_line(true, "set joy_sensitivity 7.2\n");
	tj_update();
	p->open();
	T_CHECK(tj_first() == &s_joy_preset_slider);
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
		T_REQUIRE(tm_goto("look sensitivity"));
		T_CHECK(tj_first() == &s_joy_preset_slider);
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
	T_REQUIRE(tm_open(p) && tm_goto("yaw speed"));
	tm_key(K_RIGHTARROW);
	T_REQUIRE(tm_goto("look sensitivity"));
	T_CHECK(tj_first() == &s_joy_preset_box);
	tm_key(K_RIGHTARROW);
	tm_leave(p, false);
	tj_saved(__LINE__, "5", tj_owns[1].speeds);

	/* what an item does not show of the pitch is the player's own: its sign, and its size */
	for (int i = 0; i < 2; i++)
	{
		tj_start(&tj_owns[1]);
		tm_line(true, "set joy_sensitivity 7\n");
		tj_update();
		T_REQUIRE(tm_open(p) && tm_goto(i ? "invert pitch" : "pitch speed"));
		tm_key(K_LEFTARROW);
		tm_leave(p, false);
		saved = tm_saved("joy_pitchspeed", true);
		T_EQ_STR(saved ? saved : "(no line)", i ? "240" : "-490");
		saved = tm_saved("joy_yawspeed", false);
		T_EQ_STR(saved ? saved : "(no line)", "380");
	}

	tj_teardown();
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
