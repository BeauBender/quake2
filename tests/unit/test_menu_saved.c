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
#define M_Draw tm_Draw
#define M_Free tm_Free
#define M_Init tm_Init
#define M_Menu_Main_f tm_Menu_Main_f
#define M_UpscalePageShown tm_UpscalePageShown
#include "../../src/client/menu/menu.c"
#include "../../src/client/input/header/input.h"

extern sizebuf_t cmd_text;     /* src/common/cmdparser.c */
extern char fs_gamedir[MAX_OSPATH];

/* what sdl3.c, vid.c, cl_view.c and the upscaler give menu.c */
cvar_t *freelook, *gyro_mode, *joy_layout, *lookstrafe, *m_pitch;
qboolean japanese_confirm, show_gyro = true, show_haptic = true;
float CalcFov(float fov_x, float w, float h) { return fov_x; }
int CL_UpscaleMetalFXAvailable(char *reason, size_t len) { return 0; }
int CL_UpscaleVTAvailable(int factor, char *reason, size_t len) { return 0; }
int CL_UpscaleVTFetchPercent(void) { return -1; }
int CL_UpscaleVTFetchStart(int factor, char *reason, size_t size) { return 0; }
upscale_vt_fetch_t CL_UpscaleVTFetchState(char *reason, size_t len) { return UPSCALE_VT_FETCH_IDLE; }
void Draw_FadeScreen(void) { }
void IN_ApplyJoyPreset(void) { }
qboolean IN_MatchJoyPreset(void) { return false; }
qboolean IN_NumpadIsOn(void) { return false; }
qboolean IsCalibrationZero(void) { return false; }
const char *Key_KeynumToString_Joy(int key) { return "joy"; }
void Key_MarkAllUp(void) { }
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
	{"s_startserver_menu", M_Menu_StartServer_f, {NULL}, "begin"},
	{"s_opengl_menu", M_Menu_Video_f, {NULL}, "apply", true},
	{"s_ropts_menu", M_Menu_Video_f, {"renderer options..."}, "apply", true},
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
	"s_opengl_menu/s_gfx_list",         /* gfx_preset_over_a_server_value_is_saved */
	"s_opengl_menu/s_display_list",     /* iOS only, greyed: writes nothing */
	"s_rt_menu/s_rt_defaults_action",   /* menu_reset_to_defaults_is_saved */
	"s_optres_menu/", "s_opt_menu/s_opt_flip", "s_tune_menu/s_tune_ab",   /* the command rt_ab */
	"s_tune_menu/s_tune_restart", "s_startserver_menu/s_startserver_start_action",
};

/* no archive flag in the engine, so never in config.cfg, whoever wrote them (menu_unsaved_cvars_are_not_archived) */
static const char *const tm_unsaved[] = {
	"capturelimit", "coop", "deathmatch", "fraglimit", "gamerules", "maxclients", "timelimit",
};

/* a value for a cvar that the menu's items can move from; any other starts at 1 */
static const char *const tm_base[][2] = {
	{"name", "someone"}, {"skin", "male/grunt"}, {"hostname", "a server"}, {"rate", "5000"},
	{"r_mode", "4"}, {"gl_texturemode", "GL_LINEAR"}, {"optimize_rank", ""}, {"optimize_target", "60"},
	{"r_rt_sun_angles", "10 20"}, {"r_presentation", "0"}, {"r_metalfx", "0"}, {"r_anisotropic", "2"},
	{"r_msaa_samples", "2"}, {"adr0", "10.0.0.1:27910"}, {"adr8", "10.0.0.8:27910"},
};

#define TM_MAXCVARS 160

static struct { char name[32]; char page[32]; qboolean reached; } tm_rows[TM_MAXCVARS];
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

/* the rows of the table: each lowercase word in backticks in the column of the cvars is one */
static void
tm_audit(void)
{
	char line[2048];
	FILE *f = fopen("docs/menus/AUDIT.md", "r");

	T_REQUIRE(f != NULL);
	tm_nrows = tm_ncvars = 0;

	while (fgets(line, sizeof(line), f))
	{
		char *col[5], *at = line, *key;
		qboolean other = false;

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
			char name[32] = "";
			size_t n = strcspn(++at, "`");
			int i;

			if (n < sizeof(name) && n == strspn(at, "abcdefghijklmnopqrstuvwxyz0123456789_") && *at != '_' &&
				(Q_strlcpy(name, at, n + 1), !tm_in(name, tm_unsaved, ARRLEN(tm_unsaved))))
			{
				T_REQUIRE(tm_nrows < TM_MAXCVARS);
				strcpy(tm_rows[tm_nrows].name, name);
				Q_strlcpy(tm_rows[tm_nrows].page, key, Q_min(strcspn(key, "/") + 1, 32));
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

/* value into name as a server's line writes it, whatever it held */
static void
tm_server(const char *name, const char *value)
{
	tm_line(false, va("set %s \"%s0\"\n", name, value));
	tm_line(true, va("set %s \"%s\"\n", name, value));
	T_EQ_STR(Cvar_VariableString(name), value);
	T_CHECK(Cvar_ServerWrote(name));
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

		base = !strcmp(name, "vid_renderer") ? renderer : !strcmp(name, "r_hdr") ? hdr : base;
		tm_server(name, base);
		Q_strlcpy(tm_cvars[i].was, base, sizeof(tm_cvars[i].was));
	}

	Q_strlcpy(vid_loaded_renderer, renderer, sizeof(vid_loaded_renderer));
	Cvar_Set("vid_preset_saved", "");
}

/*
 * A key as sdl3.c sends it: through the input gate, in no line, or, with tm_loading, while a server's line runs
 * (FIX457). K_ESCAPE leaves one page.
 */
static qboolean tm_loading;
static int tm_now;

static void tm_KeyNow_f(void) { IN_KeyEvent(tm_now, true, true); }

static void
tm_key(int key)
{
	stub_key_does = M_Keydown;
	tm_now = key;

	if (tm_loading)
	{
		Cmd_ExecuteServerString("t_tm_key");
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
	}

	for (int i = 0; i < 16 && m_menudepth; i++)
	{
		tm_key(K_ESCAPE);
	}

	T_REQUIRE(m_menudepth == 0);
	SZ_Clear(&cmd_text);
}

/* after a key on item i of p: a cvar it changed is saved with its value now, and no other is; how many changed */
static int
tm_compare(const tm_page_t *p, int item, const char *renderer)
{
	int changed = 0;

	tm_saved("", true);

	for (int i = 0; i < tm_ncvars; i++)
	{
		const char *now = Cvar_VariableString(tm_cvars[i].name), *saved = tm_saved(tm_cvars[i].name, false);

		if (strcmp(now, tm_cvars[i].was))
		{
			changed++;

			if (!saved || strcmp(saved, now))
			{
				t_fail(__FILE__, __LINE__, "%s, item %d (%s%s): %s changed from \"%s\" to \"%s\", config.cfg has \"%s\"",
					p->page, item, renderer, tm_loading ? ", loading" : "", tm_cvars[i].name, tm_cvars[i].was, now,
					saved ? saved : "(no line)");
			}

			for (int r = 0; r < tm_nrows; r++)
			{
				tm_rows[r].reached |= !strcmp(tm_rows[r].name, tm_cvars[i].name) && !strcmp(tm_rows[r].page, p->page);
			}
		}
		else if (saved)
		{
			t_fail(__FILE__, __LINE__, "%s, item %d (%s): a server's %s \"%s\" is saved, and the key did not change it",
				p->page, item, renderer, tm_cvars[i].name, now);
		}
	}

	return changed;
}

static void
tm_setup(void)
{
	static qboolean done;
	static char map[] = "title\nbase1", *maps[] = {map};
	static const char *const skins[] = {"male/tris.md2", "male/grunt.pcx", "male/grunt_i.pcx", "male/major.pcx",
		"male/major_i.pcx", "zoid/tris.md2", "zoid/one.pcx", "zoid/one_i.pcx"};

	stub_pins_run = 0;
	stub_client_cvars();
	tm_audit();

	for (int i = 0; i < tm_ncvars; i++)
	{
		/* as sdl3.c, the client and the renderers register them */
		Cvar_Get(tm_cvars[i].name, "1", CVAR_ARCHIVE)->flags |= CVAR_ARCHIVE;
	}

	Cvar_Get("r_rt_available", "1", 0);
	Cvar_Set("r_rt_available", "1");
	Cvar_Get("r_metalfx_modes", "15", 0);
	Cvar_Set("r_metalfx_modes", "15");
	Cvar_Get("vid_preset_saved", "", CVAR_ARCHIVE);
	cl_run = Cvar_Get("cl_run", "1", CVAR_ARCHIVE);
	crosshair = Cvar_Get("crosshair", "1", CVAR_ARCHIVE);
	freelook = Cvar_Get("freelook", "1", CVAR_ARCHIVE);
	gyro_mode = Cvar_Get("gyro_mode", "1", CVAR_ARCHIVE);
	joy_layout = Cvar_Get("joy_layout", "1", CVAR_ARCHIVE);
	lookstrafe = Cvar_Get("lookstrafe", "1", CVAR_ARCHIVE);
	m_pitch = Cvar_Get("m_pitch", "1", CVAR_ARCHIVE);
	vid_fullscreen = Cvar_Get("vid_fullscreen", "1", CVAR_ARCHIVE);
	maplist.data = maps;
	maplist.num = 1;
	tm_loading = false;

	if (!done)
	{
		char path[MAX_OSPATH];

		done = true;
		Cmd_AddCommand("t_tm_key", tm_KeyNow_f);

		for (size_t i = 0; i < ARRLEN(skins); i++)
		{
			snprintf(path, sizeof(path), "data/baseq2/players/%s", skins[i]);
			t_write_file(path, "", 0);
		}
	}
}

static void
tm_teardown(void)
{
	maplist.data = NULL;
	maplist.num = 0;
	vid_loaded_renderer[0] = '\0';
	tm_loading = false;

	for (int i = 0; i < tm_ncvars; i++)
	{
		tm_line(false, va("set %s \"%s0\"\n", tm_cvars[i].name, Cvar_VariableString(tm_cvars[i].name)));
	}
}

static const struct { const char *renderer, *hdr; } tm_runs[] = {
	{"gl1", "0"}, {"gl3", "0"}, {"soft", "0"}, {"metal", "0"}, {"metal", "1"},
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

		tm_loading = n % 2;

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

				if ((c->flags & (QMF_GRAYED | QMF_INACTIVE)) || (c->type != MTYPE_SPINCONTROL &&
						c->type != MTYPE_SLIDER && c->type != MTYPE_FIELD))
				{
					tm_leave(p, false);
					break;
				}

				tm_key(c->type == MTYPE_FIELD ? '0' : moves[k]);
				tm_leave(p, true);
				changed = tm_compare(p, i, renderer);
			}
		}
	}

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
