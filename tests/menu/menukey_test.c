/*
 * Host test of what a press at a place means to src/client/menu/menu.c
 * while its cursor must not move (M_PointerKey, TASK175 slice 2c-3): the
 * real menu.c and qmenu.c, driven through M_PointerPos and M_Keydown as
 * sdl3.c drives them on visionOS, and through touch.c and M_Tap as it drives
 * them on iPhone and iPad (TASK358). menu.c is included, for its screens are
 * static. No SDL, no engine, no game data: menukey_stubs.c has the rest.
 * Run by tests/check-video-menu.sh.
 */

#include <stdarg.h>
#include <stdio.h>
#include <strings.h>

#include "src/client/menu/menu.c"
#include "src/client/menu/header/vidrules.h"
#include "src/client/input/header/touch.h"

#define SCALE 2

viddef_t viddef;
client_static_t cls;
client_state_t cl;
qboolean keydown[K_LAST];
char *keybindings[K_LAST];
int num_cl_weaponmodels;
char cl_weaponmodels[MAX_CLIENTWEAPONMODELS][MAX_QPATH];
qboolean japanese_confirm;

/* what the slots hold, and the comment of a good one */
static savestate_t fake_state = SAVE_EMPTY;
static char fake_comment[SAVE_COMMENT_CHARS];

static cvar_t cvar = { .name = "", .string = "" };
static char command[256], removed[256];

static float menu_scale = SCALE;
float SCR_GetMenuScale(void) { return menu_scale; }
static int saved_archived; /* TASK354: vid_preset_saved registered with CVAR_ARCHIVE */
cvar_t *Cvar_Get(const char *n, const char *v, int f)
{
	(void)v;
	saved_archived |= !strcmp(n, "vid_preset_saved") && (f & CVAR_ARCHIVE);
	return &cvar;
}
static float speed; /* sensitivity, the slider "mouse speed" */

/*
 * TASK358: videomenu.c is linked too, with two of its names changed (the
 * script), so the stubs of them below stay for the other tests. While a
 * test has its pages open, its cvars are these: Metal with all it can do,
 * and the preset Balanced in force. Else each cvar is empty.
 */
void Video_Open(void);
static qboolean video_real;
static cvar_t metal = { .name = "vid_renderer", .string = "metal" };
cvar_t *vid_renderer = &metal, *vid_fullscreen = &cvar;
char vid_loaded_renderer[32] = "metal";
static struct { char name[32], value[32]; } video_set[16];	/* what its items wrote (TASK335) */
static int num_video_set, restarts;
void VID_Restart_f(void) { restarts++; }
static qboolean box_drawn;	/* whether a message box is drawn */
qboolean R_EndWorldRenderpass(void) { return box_drawn; }

const char *
Cvar_VariableString(const char *n)
{
	static const char *const set[][2] = {
		{ "r_metalfx_modes", "15" }, { "r_rt_available", "1" }, { "optimize_target", "60" },
		{ "optimize_rank", "rt resolution hdr upscale denoise presentation" }
	};

	for (int i = num_video_set - 1; video_real && i >= 0; i--)
	{
		if (!strcmp(n, video_set[i].name))
		{
			return video_set[i].value;
		}
	}

	for (size_t i = 0; video_real && i < ARRLEN(set); i++)
	{
		if (!strcmp(n, set[i][0]))
		{
			return set[i][1];
		}
	}

	for (int i = 0; video_real && i < VidRules_GfxNum(); i++)
	{
		const char *v = VidRules_GfxValue(VIDGFX_BALANCED, i, 1);

		if (v && !strcmp(n, VidRules_GfxRow(i)->cvar))
		{
			return v;
		}
	}

	return "";
}

/* no run is on and none has ended; B is no preset */
int
Optimize_View(vidoptres_in_t *in, const char *before[RTPRESET_MAXROWS], const char *after[RTPRESET_MAXROWS])
{
	(void)before;
	(void)after;
	memset(in, 0, sizeof(*in));
	return 0;
}
void RTPreset_GetState(rtpreset_state_t *st) { memset(st, 0, sizeof(*st)); }

float
Cvar_VariableValue(const char *n)
{
	return !strcmp(n, "sensitivity") ? speed : (float)atof(Cvar_VariableString(n));
}
static void VideoSet(const char *n, const char *v);
static int set_calls; /* how often a value was set, and the last one */
static char set_name[64];
static float set_value;
void
Cvar_SetValue(const char *n, float v)
{
	set_calls++;
	snprintf(set_name, sizeof(set_name), "%s", n);
	set_value = v;
	VideoSet(n, va("%g", v));
	speed = !strcmp(n, "sensitivity") ? v : speed;
}
static void
VideoSet(const char *n, const char *v)
{
	if (video_real && num_video_set < (int)ARRLEN(video_set))
	{
		snprintf(video_set[num_video_set].name, sizeof(video_set[0].name), "%s", n);
		snprintf(video_set[num_video_set++].value, sizeof(video_set[0].value), "%s", v);
	}
}
void Cvar_SetByPlayer(const char *n, const char *v) { VideoSet(n, v); }
void Cvar_PutBack(const char *n, const char *v, qboolean servers) { (void)servers; VideoSet(n, v); }
static int video_shown;
void M_Menu_Video_f(void) { video_shown++; }
/* a struct, which a stub that gives 0 would leave unset: no mod is there */
strlist_t FS_ListMods(void) { return (strlist_t){0}; }
static int unpaused; /* how often the game was let run again */
cvar_t *Cvar_Set(const char *n, const char *v) { unpaused += !strcmp(n, "paused") && !strcmp(v, "0"); return &cvar; }
void Cbuf_AddText(const char *t) { snprintf(command, sizeof(command), "%s", t); }
void Cbuf_InsertText(char *t) { snprintf(command, sizeof(command), "%s", t); }
void Sys_RemoveDir(const char *n) { snprintf(removed, sizeof(removed), "%s", n); }
static qboolean fake_named; /* the comment is the name of the slot it is read from */
/* sv_save.c's, whose marks tests/unit/test_sv_levelname.c holds */
savestate_t
SV_SaveSlotState(const char *slot, char comment[SAVE_COMMENT_CHARS])
{
	snprintf(comment, SAVE_COMMENT_CHARS, "%s", (fake_state == SAVE_EMPTY) ? "<empty>" :
		(fake_state == SAVE_DAMAGED) ? "<damaged>" : fake_named ? slot : fake_comment);
	return fake_state;
}
int Com_ServerState(void) { return 1; }
const char *FS_Gamedir(void) { return "gd"; }
void Draw_GetPicSize(int *w, int *h, const char *n) { (void)n; *w = 150; *h = 32; }
static qboolean fake_same; /* every name is the one looked for */
int Q_stricmp(const char *a, const char *b) { return fake_same ? 0 : strcasecmp(a, b); }
char *NET_AdrToString(netadr_t a) { static char s[16]; snprintf(s, sizeof(s), "adr%d", a.ip[3]); return s; }
int Q_strlcpy(char *d, const char *s, int n) { return snprintf(d, n, "%s", s); }

void
Com_sprintf(char *d, int s, const char *f, ...)
{
	va_list a;

	va_start(a, f);
	vsnprintf(d, s, f, a);
	va_end(a);
}

char *
va(const char *f, ...)
{
	static char b[1024];
	va_list a;

	va_start(a, f);
	vsnprintf(b, sizeof(b), f, a);
	va_end(a);

	return b;
}

/* the two longest names of cl_keyboard.c's keynames, for two keys of one action */
char *
Key_KeynumToString(int k)
{
	return (k == 'a') ? "SC_THOUSANDSSEPARATOR" : (k == 'b') ? "SC_DECIMALSEPARATOR" : (k == K_MOUSE1) ? "MOUSE1" : "key";
}

/* cmdparser.c's rule, which tests/unit/test_cmd_playeronly.c holds */
size_t Cmd_NameSpan(const char *n) { return strcspn(n, ";\"\n"); }

/* TASK332: the optimizer's run as optimize.c says, and its screen's openings */
static int opt_running, opt_menu_running, optres_shown;
int Optimize_Running(void) { return opt_running; }
int Optimize_MenuRunning(void) { return opt_menu_running; }
void M_Menu_OptimizeResult_f(void) { optres_shown++; }

/* TASK331 slice B: the run as cl_upscale_cmd.c says it */
static int up_running, up_cancels, up_ended, up_frommenu;
static const char *up_last = "";	/* what the menu's line came to */
static upscale_plan_t up_plan;
const char *CL_UpscaleBackendName(int b) { return (b == UPSCALE_SCALE2X) ? "scale2x" : (b == UPSCALE_METALFX) ? "metalfx" : "vt"; }
void CL_UpscalePlan(int f, int force, upscale_plan_t *p) { (void)f; (void)force; *p = up_plan; }
int CL_UpscaleProgress(char *o, size_t n) { snprintf(o, n, "%s", up_running ? "upscaling textures: 1 of 5 (20%)\n" : ""); return up_running; }
void CL_UpscaleCancel_f(void) { up_cancels++; up_running = 0; }
int CL_UpscaleRunning(void) { return up_running; }
void CL_UpscaleFromMenu(void) { up_frommenu++; up_ended = 0; }
int CL_UpscaleMenuLast(char *o, size_t n) { snprintf(o, n, "%s", up_ended ? up_last : ""); return up_ended; }

/* TASK331 slice C: the model's download as cl_upscale_vt.m says it, and its message */
static upscale_vt_fetch_t vt_fetch = UPSCALE_VT_FETCH_IDLE;
static int vt_percent = -1;
upscale_vt_fetch_t
CL_UpscaleVTFetchState(char *r, size_t n)
{
	if (r && n)
	{
		r[0] = '\0';
	}

	return vt_fetch;
}
int CL_UpscaleVTFetchPercent(void) { return vt_percent; }
int
CL_UpscaleVTFetchText(upscale_vt_fetch_t f, int p, char *t, size_t n)
{
	snprintf(t, n, "%s", "");
	return (f == UPSCALE_VT_FETCH_RUNNING) && (snprintf(t, n, "fetching the model: %d%%", p) > 0);
}

/* the letters drawn, and those a press on would not find as item hit_item */
static int letters, missed, hit_item;
static char drawn[4096];	/* the letters themselves, since the test emptied it */
static int drawn_x[4096], drawn_y[4096];	/* and where each was drawn */

void
Draw_CharScaled(int x, int y, int n, float s)
{
	size_t len = strlen(drawn);

	if (len + 1 < sizeof(drawn))
	{
		drawn[len] = (char)n;
		drawn[len + 1] = '\0';
		drawn_x[len] = x;
		drawn_y[len] = y;
	}

	letters++;
	missed += Menu_HitTest(M_GetActiveMenu(), x + 4 * s, y + 4 * s, s) != hit_item;
}

static int failed, checks;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failed++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* TASK358: a press is a finger's tap */
static qboolean by_finger;

/* A mouse button as IN_MenuPointer and IN_KeyEvent send it: its place, then its key. Or a tap. */
static void
PressAt(float x, float y)
{
	if (by_finger)
	{
		M_Tap(x, y);
		return;
	}

	M_PointerPos(true, x, y);
	M_Keydown(K_MOUSE1);
	M_PointerPos(false, 0, 0);
}

/* on item i of the menu, 20 pixels into its name */
static void
Press(const menuframework_s *m, int i)
{
	const menucommon_s *c = m->items[i];

	if (c->type == MTYPE_BITMAP)
	{
		PressAt(c->x * SCALE + 20, c->y * SCALE + 20);
	}
	else if (c->flags & QMF_LEFT_JUSTIFY)
	{
		PressAt(m->x + c->x + LCOLUMN_OFFSET * SCALE + 20, (m->y + c->y + 4) * SCALE);
	}
	else
	{
		PressAt(m->x + c->x + LCOLUMN_OFFSET * SCALE - 20, (m->y + c->y + 4) * SCALE);
	}
}

/* where no item is */
static void
PressNothing(void)
{
	PressAt(-1, -1);
}

static void
test_place_or_enter(void)
{
	M_Menu_Main_f();
	s_main.cursor = 3;
	PressNothing();
	CHECK(M_GetActiveMenu() == &s_main);

	/* a button with no place is Enter on the current item, as on every other platform */
	M_PointerPos(false, 0, 0);
	M_Keydown(K_MOUSE1);
	CHECK(m_menudepth == 2 && M_GetActiveMenu() == &s_multiplayer_menu);
	M_ForceMenuOff();

	M_Menu_Main_f();
	s_main.cursor = 2;
	Press(&s_main, 3);
	CHECK(m_menudepth == 2 && M_GetActiveMenu() == &s_multiplayer_menu);
	M_ForceMenuOff();
}

/*
 * TASK332 review: Esc during the menu's run opens its screen over the main
 * menu; during a console run it does not, for the disconnect at the run's
 * end closes every menu, and the screen's close hook would take the
 * console run's result off B.
 */
static void
test_optimizer_over_main(void)
{
	opt_running = 1;
	opt_menu_running = 0;
	optres_shown = 0;
	M_Menu_Main_f();
	CHECK(M_GetActiveMenu() == &s_main && optres_shown == 0);
	M_ForceMenuOff();

	opt_menu_running = 1;
	M_Menu_Main_f();
	CHECK(optres_shown == 1);
	M_ForceMenuOff();
	opt_running = opt_menu_running = 0;
}

static void
test_binding(void)
{
	M_Menu_Keys_f();
	Press(&s_keys_menu, 2);
	CHECK(menukeyitem_bind && s_keys_menu.cursor == 2);

	/* waiting: the button is the key, wherever it was pressed */
	command[0] = '\0';
	Press(&s_keys_menu, 5);
	CHECK(!menukeyitem_bind && s_keys_menu.cursor == 2);
	CHECK(!strcmp(command, "bind \"MOUSE1\" \"weapprev\"\n"));

	Press(&s_keys_menu, 2);
	command[0] = '\0';
	PressNothing();
	CHECK(!menukeyitem_bind && !strcmp(command, "bind \"MOUSE1\" \"weapprev\"\n"));

	command[0] = '\0';
	PressNothing();
	CHECK(!menukeyitem_bind && !command[0]);

	/* both of the longest names are the action's */
	keybindings['a'] = keybindings['b'] = "weapprev";
	letters = missed = 0;
	hit_item = 2;
	DrawKeyBindingFunc(s_keys_menu.items[2]);
	CHECK(letters == 21 + 2 + 19 && missed == 0);
	keybindings['a'] = keybindings['b'] = NULL;
	M_ForceMenuOff();
}

/* "are you sure you want to delete?": slot 4 of the list is save3 */
static void
test_delete_question(menuframework_s *m, void (*open)(void))
{
	open();

	for (int i = 0; i < MAX_SAVESLOTS; i++)
	{
		strcpy(m_savestrings[i], "a saved game");
		m_savestates[i] = SAVE_GOOD;
	}

	for (int i = -1; i < m->nitems; i++)
	{
		if (i == 4)
		{
			continue;
		}

		m->cursor = 4;
		removed[0] = command[0] = '\0';
		M_Keydown(K_DEL);
		CHECK(menukeyitem_delete);

		if (i < 0)
		{
			PressNothing();
		}
		else
		{
			Press(m, i);
		}

		/* no: nothing deleted, nothing loaded or saved, the cursor and the menu as they were */
		CHECK(!menukeyitem_delete && !removed[0] && !command[0] && m->cursor == 4 && M_GetActiveMenu() == m);
	}

	M_Keydown(K_DEL);
	Press(m, 4);
	CHECK(!menukeyitem_delete && !strcmp(removed, "gd/save/save3/") && M_GetActiveMenu() == m);
	M_ForceMenuOff();
}

/* a question asked in menu a is not one in menu b, or in a again: slot 4 is save3 */
static void
test_delete_stale(menuframework_s *a, void (*open_a)(void), menuframework_s *b, void (*open_b)(void), int leave)
{
	fake_state = SAVE_GOOD;
	strcpy(fake_comment, "a saved game");
	open_a();
	a->cursor = 4;
	M_Keydown(K_DEL);
	CHECK(menukeyitem_delete);

	if (leave)
	{
		M_ForceMenuOff();
	}

	removed[0] = command[0] = '\0';
	open_b();
	CHECK(!menukeyitem_delete && b->statusbar == m_loadsave_statusbar);
	b->cursor = 4;
	M_Keydown(K_ENTER);
	CHECK(!removed[0] && !menukeyitem_delete);
	M_ForceMenuOff();
	fake_state = SAVE_EMPTY;
}

/* the save menu dropped with its question open, by a menu that was below it:
   back in the load menu nothing is asked, so Enter loads */
static void
test_delete_dropped(void)
{
	fake_state = SAVE_GOOD;
	strcpy(fake_comment, "a saved game");
	M_Menu_LoadGame_f();
	M_Menu_Multiplayer_f();
	M_Menu_Keys_f();
	M_Menu_SaveGame_f();
	s_savegame_menu.cursor = 4;
	M_Keydown(K_DEL);
	CHECK(menukeyitem_delete);
	M_Menu_Keys_f();
	CHECK(M_GetActiveMenu() == &s_keys_menu && !menukeyitem_delete);

	for (int i = 0; (i < 4) && (M_GetActiveMenu() != &s_loadgame_menu); i++)
	{
		M_Keydown(K_ESCAPE);
	}

	removed[0] = command[0] = '\0';
	s_loadgame_menu.cursor = 4;
	CHECK(M_GetActiveMenu() == &s_loadgame_menu && s_loadgame_menu.statusbar == m_loadsave_statusbar);
	M_Keydown(K_ENTER);
	CHECK(!removed[0] && !strcmp(command, "load save3\n"));
	M_ForceMenuOff();
	fake_state = SAVE_EMPTY;
}

/* asked in menu a, b opened over it and left again: the text went with the question */
static void
test_delete_text(menuframework_s *a, void (*open_a)(void), void (*open_b)(void))
{
	fake_state = SAVE_GOOD;
	strcpy(fake_comment, "a saved game");
	open_a();
	a->cursor = 4;
	M_Keydown(K_DEL);
	CHECK(menukeyitem_delete && a->statusbar != m_loadsave_statusbar);
	open_b();
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == a && !menukeyitem_delete && a->statusbar == m_loadsave_statusbar);
	M_ForceMenuOff();
	fake_state = SAVE_EMPTY;
}

/* Enter or Delete in menu a acts on the save that a shows at the cursor */
static void
CheckShown(menuframework_s *a)
{
	char want[64], dir[64];
	int slot = 0;

	a->cursor = 4;
	a->draw(a);
	const char *shown = ((menucommon_s *)a->items[4])->name;
	CHECK(sscanf(shown, "save%d", &slot) == 1);
	removed[0] = command[0] = '\0';
	M_Keydown(K_DEL);
	CHECK(menukeyitem_delete);
	M_Keydown(K_ENTER);
	snprintf(dir, sizeof(dir), "gd/save/save%d/", slot);
	CHECK(!strcmp(removed, dir));
	M_Keydown(K_ENTER);
	snprintf(want, sizeof(want), "%s save%d\n", a == &s_loadgame_menu ? "load" : "save", slot);
	CHECK(!strcmp(command, want));
}

/* b over a, turned to another page and left: a shows what it acts on (FIX361) */
static void
test_page_under(menuframework_s *a, void (*open_a)(void), void (*open_b)(void), int draw)
{
	fake_state = SAVE_GOOD;
	fake_named = true;
	open_a();
	open_b();
	M_Keydown(K_RIGHTARROW);
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == a);

	if (!draw)
	{
		/* a key before the next frame */
		a->cursor = 4;
		M_Keydown(K_DEL);
		CHECK(menukeyitem_delete);
		M_Keydown(K_ESCAPE);
	}

	CheckShown(a);
	M_ForceMenuOff();
	fake_state = SAVE_EMPTY;
	fake_named = false;
	m_loadsave_page = 0;
}

static int closed;

static void
CountClose(menuframework_s *m)
{
	(void)m;
	closed++;
}

/* M_PushMenu: a menu that is in the stack is dropped back to (FIX360) */
static void
test_push_again(void)
{
	/* the bottom one: this did not end */
	M_Menu_LoadGame_f();
	M_Menu_SaveGame_f();
	unpaused = 0;
	M_Menu_LoadGame_f();
	CHECK(m_menudepth == 1 && M_GetActiveMenu() == &s_loadgame_menu);
	CHECK(!unpaused && cls.key_dest == key_menu);
	M_ForceMenuOff();

	/* one further up: the layers below it stay */
	M_Menu_LoadGame_f();
	M_Menu_Multiplayer_f();
	M_Menu_Keys_f();
	M_Menu_SaveGame_f();
	unpaused = 0;
	M_Menu_Keys_f();
	CHECK(m_menudepth == 3 && m_layers[0] == &s_loadgame_menu);
	CHECK(m_layers[1] == &s_multiplayer_menu && m_layers[2] == &s_keys_menu && !unpaused);
	M_ForceMenuOff();
	CHECK(unpaused == 1);

	/* its close hook is for the state it was just built with: run when it goes, not when it is dropped back to */
	static menuframework_s hooked;

	hooked.close = CountClose;

	for (int below = 0; below < 2; below++)
	{
		if (below)
		{
			M_Menu_Multiplayer_f();
		}

		closed = 0;
		M_PushMenu(&hooked);
		M_Menu_Keys_f();
		M_Menu_LoadGame_f();
		M_PushMenu(&hooked);
		CHECK(!closed && m_menudepth == below + 1 && M_GetActiveMenu() == &hooked);
		M_ForceMenuOff();
		CHECK(closed == 1);
	}
}

/*
 * FIX434: a page of damaged saves opens and shows each as damaged. In the
 * load menu they are greyed and Enter does nothing; in both menus each can
 * be deleted, and in the save menu written over. A good save shows its own
 * line, the quicksave without its date, and loads.
 */
static void
test_damaged_saves(menuframework_s *m, void (*open)(void))
{
	const int load = m == &s_loadgame_menu;

	fake_state = SAVE_DAMAGED;
	open();
	CHECK(M_GetActiveMenu() == m && m->nitems == MAX_SAVESLOTS + 1);

	for (int i = 0; i < m->nitems; i++)
	{
		const menucommon_s *item = m->items[i];
		char want[64];

		CHECK(!strcmp(item->name, i ? "<damaged>" : "QUICKSAVE <damaged>"));
		CHECK(!(item->flags & QMF_GRAYED) == !load);

		/* asked, and no; then yes */
		m->cursor = i;
		command[0] = removed[0] = '\0';
		M_Keydown(K_DEL);
		CHECK(menukeyitem_delete && m->statusbar != m_loadsave_statusbar && !item->statusbar);
		M_Keydown(K_ESCAPE);
		CHECK(!removed[0]);
		M_Keydown(K_DEL);
		M_Keydown('y');
		snprintf(want, sizeof(want), i ? "gd/save/save%d/" : "gd/save/quick/", i - 1);
		CHECK(!strcmp(removed, want) && !command[0] && M_GetActiveMenu() == m);
	}

	m->cursor = 4;
	M_Keydown(K_ENTER);
	CHECK(!strcmp(command, load ? "" : "save save3\n"));
	CHECK(!load || M_GetActiveMenu() == m);
	M_ForceMenuOff();

	fake_state = SAVE_GOOD;
	strcpy(fake_comment, "12:34 12/21  Outer Base");
	open();
	CHECK(!strcmp(((menucommon_s *)m->items[0])->name, "QUICKSAVE Outer Base"));
	CHECK(!strcmp(((menucommon_s *)m->items[4])->name, fake_comment));
	CHECK(!(((menucommon_s *)m->items[0])->flags & QMF_GRAYED) && !(((menucommon_s *)m->items[4])->flags & QMF_GRAYED));
	command[0] = '\0';
	m->cursor = 4;
	M_Keydown(K_ENTER);
	CHECK(!strcmp(command, load ? "load save3\n" : "save save3\n"));
	M_ForceMenuOff();

	/* no save: nothing to delete, and nothing to load */
	fake_state = SAVE_EMPTY;
	open();
	CHECK(!strcmp(((menucommon_s *)m->items[0])->name, "QUICKSAVE <empty>"));
	CHECK(!strcmp(((menucommon_s *)m->items[4])->name, "<empty>"));
	command[0] = '\0';
	m->cursor = 4;
	M_Keydown(K_DEL);
	CHECK(!menukeyitem_delete);
	M_Keydown(K_ENTER);
	CHECK(!strcmp(command, load ? "" : "save save3\n"));
	M_ForceMenuOff();
}

static void
test_popup(void)
{
	M_Menu_LoadGame_f();
	s_loadgame_menu.cursor = 3;
	command[0] = '\0';
	Menu_StartPopup(&m_popup, "a popup", 2000);
	Press(&s_loadgame_menu, 7);
	CHECK(!Menu_PopupActive(&m_popup) && s_loadgame_menu.cursor == 3 && !command[0]);
	Menu_StartPopup(&m_popup, "a popup", 2000);
	PressNothing();
	CHECK(!Menu_PopupActive(&m_popup) && s_loadgame_menu.cursor == 3);
	M_ForceMenuOff();
}

/* TASK331 slice B: the confirm page, the progress page and the greyed start items */
static void
test_upscale_pages(void)
{
	const char *busy = "greyed: a run is under way";

	/* more needed than is free: Start is greyed with the reason and does nothing */
	up_plan = (upscale_plan_t){ 7, 3ull << 30, 1ull << 30, 1 };
	up_running = up_cancels = up_ended = up_frommenu = 0;
	UpscaleTexturesFunc(NULL);
	CHECK(M_GetActiveMenu() == &s_upscale_menu);
	s_upscale_menu.cursor = 2;
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_upscale_confirm_menu);
	CHECK(strstr(s_upscale_confirm_text, "7 files to make, 2x with scale2x\nabout 3072 MB needed, 1024 MB free\n") == s_upscale_confirm_text);
	CHECK(strstr(s_upscale_confirm_text, "can take minutes") != NULL);
	CHECK(s_upscale_start_action.generic.flags & QMF_GRAYED);
	CHECK(!strcmp(s_upscale_start_action.generic.statusbar, "greyed: about 3072 MB are needed and 1024 MB are free"));
	command[0] = '\0';
	s_upscale_confirm_menu.cursor = 0;
	M_Keydown(K_ENTER);
	CHECK(!command[0] && M_GetActiveMenu() == &s_upscale_confirm_menu);
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_upscale_menu);

	/* enough free: Start runs the command and opens the progress page */
	up_plan.freebytes = 4ull << 30;
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_upscale_confirm_menu && !(s_upscale_start_action.generic.flags & QMF_GRAYED));
	s_upscale_confirm_menu.cursor = 0;
	M_Keydown(K_ENTER);
	CHECK(!strcmp(command, "upscale_textures 2 scale2x\n"));
	CHECK(up_frommenu == 1);	/* FIX390: the line is marked the menu's */
	CHECK(M_GetActiveMenu() == &s_upscale_progress_menu);
	/* slice C: the page draws the progress, so the screen's overlay stands aside */
	CHECK(M_UpscalePageShown());

	/* before the line has run, the page says it is starting */
	up_last = "upscale_textures: the last line's text\n";
	drawn[0] = '\0';
	s_upscale_progress_menu.draw(&s_upscale_progress_menu);
	CHECK(strstr(drawn, "starting...") && !strstr(drawn, "the last line's text"));

	/* during the run Escape cancels it, and the page stays for the end text */
	up_running = 1;
	up_last = "";
	drawn[0] = '\0';
	s_upscale_progress_menu.draw(&s_upscale_progress_menu);
	CHECK(!strcmp(s_upscale_cancel_action.generic.name, "cancel"));
	CHECK(strstr(drawn, "upscaling textures: 1 of 5 (20%)") != NULL);
	/* Enter on "cancel" cancels it once, and the page stays */
	s_upscale_progress_menu.cursor = 0;
	M_Keydown(K_ENTER);
	CHECK(up_cancels == 1 && M_GetActiveMenu() == &s_upscale_progress_menu);
	up_cancels = 0;
	up_running = 1;
	M_Keydown(K_ESCAPE);
	CHECK(up_cancels == 1 && M_GetActiveMenu() == &s_upscale_progress_menu);
	up_last = "upscale_textures: cancelled after 1 of 5;\n";
	up_ended = 1;
	drawn[0] = '\0';
	s_upscale_progress_menu.draw(&s_upscale_progress_menu);
	CHECK(!strcmp(s_upscale_cancel_action.generic.name, "back"));
	CHECK(strstr(drawn, "upscale_textures: cancelled after 1 of 5;") && !strstr(drawn, "starting..."));

	/* ended: Escape goes back, and cancels nothing */
	M_Keydown(K_ESCAPE);
	CHECK(up_cancels == 1 && M_GetActiveMenu() == &s_upscale_menu);
	CHECK(!M_UpscalePageShown());

	/* a line that never started a run (a refusal): the page shows the refusal */
	s_upscale_menu.cursor = 2;
	M_Keydown(K_ENTER);
	s_upscale_confirm_menu.cursor = 0;
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_upscale_progress_menu);
	up_ended = 1;
	up_last = "upscale_textures: no 8-bit palette in pics/colormap.pcx\n";
	drawn[0] = '\0';
	s_upscale_progress_menu.draw(&s_upscale_progress_menu);
	CHECK(strstr(drawn, "upscale_textures: no 8-bit palette in pics/colormap.pcx") && !strstr(drawn, "starting..."));
	CHECK(!strcmp(s_upscale_cancel_action.generic.name, "back"));
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_upscale_menu);

	/* a run under way (from the console too): the start items are greyed with the reason */
	up_running = 1;
	s_upscale_menu.draw(&s_upscale_menu);
	CHECK((s_upscale_scale2x_action.generic.flags & QMF_GRAYED) && !strcmp(s_upscale_scale2x_action.generic.statusbar, busy));
	CHECK((s_upscale_metalfx_action.generic.flags & QMF_GRAYED) && !strcmp(s_upscale_metalfx_action.generic.statusbar, busy));
	CHECK((s_upscale_vt_action.generic.flags & QMF_GRAYED) && !strcmp(s_upscale_vt_action.generic.statusbar, busy));
	command[0] = '\0';
	s_upscale_menu.cursor = 2;
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_upscale_menu);
	up_running = 0;
	s_upscale_menu.draw(&s_upscale_menu);
	CHECK(!(s_upscale_scale2x_action.generic.flags & QMF_GRAYED));
	M_ForceMenuOff();
}

/* TASK331 slice C: while the model downloads, the upscale page draws its line, clear of the rest */
static void
test_upscale_fetch_line(void)
{
	const char *want = "fetching the model: 42%";
	const char *line;
	int i, at, top, bottom, astray = 0;

	up_running = 0;
	UpscaleTexturesFunc(NULL);
	vt_fetch = UPSCALE_VT_FETCH_RUNNING;
	vt_percent = 42;
	drawn[0] = '\0';
	s_upscale_menu.draw(&s_upscale_menu);
	line = strstr(drawn, want);
	CHECK(line != NULL);

	/* each letter below the last item's, above the status bar, and on no item */
	top = (s_upscale_menu.y + s_upscale_vt_action.generic.y + 8) * SCALE;
	bottom = viddef.height - 8 * SCALE;
	for (at = line ? (int)(line - drawn) : 0, i = at; line && (i < at + (int)strlen(want)); i++)
	{
		astray += (drawn_y[i] < top) || (drawn_y[i] + 8 * SCALE > bottom) ||
			(Menu_HitTest(&s_upscale_menu, drawn_x[i] + 4 * SCALE, drawn_y[i] + 4 * SCALE, SCALE) >= 0);
	}
	CHECK(line && !astray);

	/* no download running: no line */
	vt_fetch = UPSCALE_VT_FETCH_IDLE;
	drawn[0] = '\0';
	s_upscale_menu.draw(&s_upscale_menu);
	CHECK(!strstr(drawn, "fetching the model"));
	vt_percent = -1;
	M_ForceMenuOff();
}

/* TASK354: the client's start registers the preset's save as archived, so the value config.cfg sets is written
   again at the next quit, whether or not the player opens the video menu */
static void
test_init_keeps_preset_save(void)
{
	saved_archived = 0;
	M_Init();
	CHECK(saved_archived);
}

/* FIX435: a map's or a mod's name goes into a command as it is, or not at all: then the menu stays, with a popup */
static void
test_names_in_commands(void)
{
	static const char *names[] = { "base1", "my map", "[x]", "it's", "caf\xc3\xa9", "a\x7f" "b", "a;b", "a\"b", "a\nb" };
	static const char *lines[] = { "map %s\n", "gamemap \"*%s$start\"\n", "game %s\n" };
	char entry[32], want[64], *data[] = { entry };

	fake_same = true;

	for (int i = 0; i < 9 * 3; i++)
	{
		const char *name = names[i / 3];
		int kind = i % 3, sent = i / 3 < 6;

		cls.key_dest = key_menu;
		command[0] = '\0';
		maplist.data = modnames.data = data;
		maplist.num = modnames.num = 1;
		s_rules_box.curvalue = kind == 1;	/* cooperative: fake_same gives every map a start spot */
		snprintf(entry, sizeof(entry), "%s%s", kind == 2 ? "" : "title\n", name);
		(kind == 2 ? ModsApplyActionFunc : StartServerActionFunc)(NULL);
		snprintf(want, sizeof(want), lines[kind], name);
		CHECK(!strcmp(command, sent ? want : ""));
		CHECK((cls.key_dest == key_menu) == !sent && Menu_PopupActive(&m_popup) == !sent);
		M_ForceMenuOff();
	}

	fake_same = false;
	maplist.num = modnames.num = s_rules_box.curvalue = 0;
}

/* ---- TASK358: a finger's tap, on iPhone and iPad ---- */

/* A window: its size in points, the pixels a point, its insets. The menus are drawn in the rest of it. */
typedef struct
{
	const char *name;
	float w, h, density, left, top, right, bottom;
} glass_t;

static const glass_t glasses[] = {
	{ "iPhone 17, landscape", 874, 402, 3, 62, 0, 62, 20 },
	{ "iPad mini, landscape", 1158, 756, 2, 0, 0, 0, 20 },
	{ "iPhone 17, portrait", 402, 874, 3, 0, 62, 0, 34 },
	{ "iPad (A16), portrait", 820, 1180, 2, 0, 32, 0, 20 },
	/* made up: an inset at every side, no two alike */
	{ "insets left 84, top 18, right 30, bottom 34", 900, 500, 2, 84, 18, 30, 34 }
};
#define NGLASSES ((int)ARRLEN(glasses))

static const glass_t *glass;
static touch_t touch;

static touch_rect_t
GlassSafe(void)
{
	return (touch_rect_t){ glass->left, glass->top, glass->w - glass->left - glass->right,
		glass->h - glass->top - glass->bottom };
}

/* the window, and no finger on it */
static void
OnGlass(const glass_t *g)
{
	glass = g;
	memset(&touch, 0, sizeof(touch));
	viddef.width = (int)(GlassSafe().w * g->density);
	viddef.height = (int)(GlassSafe().h * g->density);
}

/* as IN_TouchSync */
static void
TouchSync(void)
{
	Touch_SetLayout(&touch, GlassSafe(), 1, 0);
	Touch_SetMode(&touch, cls.key_dest != key_game);
	Touch_SetPage(&touch, M_PageNumber());
}

/* A finger goes down on the glass over a pixel of the menus, before the next frame: the picture begins where the
   insets end. */
static void
FingerDownNow(int id, float x, float y)
{
	TouchSync();
	Touch_Down(&touch, id, glass->left + x / glass->density, glass->top + y / glass->density);
}

/* The same, after a frame has shown the menu as it is. */
static void
FingerDown(int id, float x, float y)
{
	M_Draw();
	FingerDownNow(id, x, y);
}

/* In the middle of a control, after such a frame too: before it nothing would be a tap, whatever is under the finger. */
static void
FingerDownOn(int id, int zone)
{
	touch_rect_t r;

	M_Draw();
	TouchSync();
	r = touch.layout.zone[zone];
	Touch_Down(&touch, id, r.x + r.w / 2, r.y + r.h / 2);
}

/* It lifts, as IN_TouchEvent hands it on; whether it was a tap. */
static qboolean
FingerUp(int id)
{
	touch_rect_t at = { 0, 0, 1, 1 };
	qboolean tap;

	TouchSync();
	tap = Touch_Tapped(&touch, id, &at.x, &at.y);
	Touch_Up(&touch, id);

	if (tap)
	{
		at = Touch_ToViddef(at, touch.layout.safe, glass->density, (int)(glass->w * glass->density),
				(int)(glass->h * glass->density), viddef.width, viddef.height);
		M_Tap(at.x, at.y);
	}

	return tap;
}

/* where item i is drawn: the middle of a picture, the last letter of a name, the first one of a value or a field */
static void
ItemAt(const menuframework_s *m, int i, float *x, float *y)
{
	const menucommon_s *c = m->items[i];

	if (c->type == MTYPE_BITMAP)
	{
		*x = (c->x + ((const menubitmap_s *)c)->width / 2) * SCALE;
		*y = (c->y + ((const menubitmap_s *)c)->height / 2) * SCALE;
		return;
	}

	*x = m->x + c->x + ((c->name && !(c->flags & QMF_LEFT_JUSTIFY)) ? LCOLUMN_OFFSET : RCOLUMN_OFFSET) * SCALE + 4 * SCALE;
	*y = (m->y + c->y + 4) * SCALE;
}

static qboolean
TapItem(const menuframework_s *m, int i)
{
	float x, y;

	ItemAt(m, i, &x, &y);
	FingerDown(1, x, y);
	return FingerUp(1);
}

/* each item of the main menu opens its page, whichever was the current one, and beside them all nothing does */
static void
test_tap_main_menu(void)
{
	static menuframework_s *const pages[] = { &s_game_menu, &s_multiplayer_menu, &s_options_menu, NULL, &s_quit_menu };

	for (int g = 0; g < NGLASSES; g++)
	{
		const int before = failed;

		OnGlass(&glasses[g]);

		for (int i = 2; i < 7; i++)
		{
			for (int from = 2; from < 7; from++)
			{
				M_Menu_Main_f();
				CHECK(s_main.nitems == 7);
				s_main.cursor = from;
				video_shown = 0;
				CHECK(TapItem(&s_main, i) && s_main.cursor == i);
				CHECK(video_shown == (i == 5));
				CHECK(M_GetActiveMenu() == ((i == 5) ? &s_main : pages[i - 2]));
				M_ForceMenuOff();
			}
		}

		M_Menu_Main_f();
		s_main.cursor = 3;
		FingerDown(1, viddef.width / 2.0f, 2);
		CHECK(FingerUp(1) && M_GetActiveMenu() == &s_main && s_main.cursor == 3);
		M_ForceMenuOff();

		if (failed != before)
		{
			printf("on: %s\n", glass->name);
		}
	}
}

/* every item of a page of sliders, lists and actions, and of a page of fields, is the one under the finger */
static void
test_tap_takes_the_item_drawn_there(void)
{
	for (int g = 0; g < NGLASSES; g++)
	{
		const int before = failed;

		OnGlass(&glasses[g]);

		/* the actions of the options menu open pages: up to them */
		for (int i = 0; i < 11; i++)
		{
			M_Menu_Options_f();
			s_options_menu.cursor = i ? 0 : 5;
			CHECK(TapItem(&s_options_menu, i) && s_options_menu.cursor == i);
			CHECK(M_GetActiveMenu() == &s_options_menu);
			M_ForceMenuOff();
		}

		/* a field is made the current one, which brings the keyboard (Touch_WantText) */
		for (int i = 0; i < NUM_ADDRESSBOOK_ENTRIES; i++)
		{
			M_Menu_AddressBook_f();
			s_addressbook_menu.cursor = i ? 0 : 5;
			CHECK(TapItem(&s_addressbook_menu, i) && s_addressbook_menu.cursor == i);
			CHECK(M_TextFieldActive() && M_GetActiveMenu() == &s_addressbook_menu);
			M_ForceMenuOff();
		}

		if (failed != before)
		{
			printf("on: %s\n", glass->name);
		}
	}
}

/* a slider goes one step towards the tap, a list to its next choice and round */
static void
test_tap_slider_and_list(void)
{
	const int slider = 4, list = 9; /* "mouse speed", "crosshair" */
	float x, y;

	OnGlass(&glasses[0]);
	M_Menu_Options_f();
	CHECK(s_options_menu.items[slider] == &s_options_sensitivity_slider);
	CHECK(s_options_menu.items[list] == &s_options_crosshair_box);
	ItemAt(&s_options_menu, slider, &x, &y);
	x = s_options_menu.x + RCOLUMN_OFFSET * SCALE;

	speed = 3;
	set_calls = 0;
	FingerDown(1, x + 150, y);
	CHECK(FingerUp(1) && set_calls == 1 && !strcmp(set_name, "sensitivity") && speed == 3.5f);
	FingerDown(1, x + 10, y);
	CHECK(FingerUp(1) && set_calls == 2 && speed == 3);

	/* on its name: the current item, no step */
	s_options_menu.cursor = 0;
	CHECK(TapItem(&s_options_menu, slider) && set_calls == 2 && s_options_menu.cursor == slider);

	for (int i = 1; i <= 4; i++)
	{
		set_calls = 0;
		CHECK(TapItem(&s_options_menu, list) && set_calls == 1);
		CHECK(!strcmp(set_name, "crosshair") && set_value == i % 4);
	}

	M_ForceMenuOff();
}

/* the d-pad, OK, Back and the console button are no items, also where an item is drawn under them */
static void
test_tap_on_a_control(void)
{
	for (int g = 0; g < NGLASSES; g++)
	{
		OnGlass(&glasses[g]);
		M_Menu_Main_f();
		s_main.cursor = 3;

		/* the whole screen is one item */
		s_options.generic.x = s_options.generic.y = 0;
		s_options.width = viddef.width;
		s_options.height = viddef.height;

		for (int z = TZ_CONSOLE; z < TZ_ALL; z++)
		{
			FingerDownOn(1, z);
			CHECK(!FingerUp(1) && M_GetActiveMenu() == &s_main && s_main.cursor == 3);
		}

		/* beside them it is a tap on that item: the control alone kept the others from it */
		FingerDown(1, viddef.width / 2.0f, 2);
		CHECK(FingerUp(1) && M_GetActiveMenu() == &s_options_menu);
		M_ForceMenuOff();
	}
}

/* nothing keeps the last tap's place: a click, a gamepad's button and Enter act on the current item */
static void
test_tap_keeps_no_place(void)
{
	static const int keys[] = { K_MOUSE1, K_BTN_SOUTH, K_ENTER };

	OnGlass(&glasses[0]);

	for (int k = 0; k < (int)ARRLEN(keys); k++)
	{
		M_Menu_Main_f();
		CHECK(TapItem(&s_main, 2) && M_GetActiveMenu() == &s_game_menu);
		M_Keydown(K_ESCAPE);
		CHECK(M_GetActiveMenu() == &s_main);
		s_main.cursor = 3;
		M_Keydown(keys[k]);
		CHECK(M_GetActiveMenu() == &s_multiplayer_menu);
		M_ForceMenuOff();
	}
}

/* a binding screen that waits for a key: a tap ends the wait, wherever it is, and binds nothing */
static void
test_tap_binding(menuframework_s *m, void (*open)(void))
{
	OnGlass(&glasses[0]);

	for (int at = -1; at < m->nitems || at < 1; at++)
	{
		float x = -1, y = -1;

		open();
		m->cursor = 0;
		CHECK(TapItem(m, 1) && menukeyitem_bind && m->cursor == 1);

		if (at >= 0)
		{
			ItemAt(m, at, &x, &y);
		}

		command[0] = '\0';
		set_calls = 0;
		M_Tap(x, y);
		CHECK(!menukeyitem_bind && !command[0] && !set_calls && m->cursor == 1 && M_GetActiveMenu() == m);
		M_ForceMenuOff();
	}
}

/* a greyed item takes the cursor, so its reason shows, and does nothing */
static void
test_tap_greyed(void)
{
	OnGlass(&glasses[0]);
	up_running = 1;
	UpscaleTexturesFunc(NULL);
	s_upscale_menu.draw(&s_upscale_menu);

	for (int i = 0; i < s_upscale_menu.nitems; i++)
	{
		if (((menucommon_s *)s_upscale_menu.items[i])->flags & QMF_GRAYED)
		{
			s_upscale_menu.cursor = i ? 0 : 1;
			command[0] = '\0';
			CHECK(TapItem(&s_upscale_menu, i) && s_upscale_menu.cursor == i);
			CHECK(M_GetActiveMenu() == &s_upscale_menu && !command[0]);
		}
	}

	up_running = 0;
	M_ForceMenuOff();
}

/* the credits, the quit question and the console have no items: a tap does nothing there */
static void
test_tap_no_items(void)
{
	OnGlass(&glasses[0]);
	M_Menu_Main_f();
	M_Menu_Quit_f();
	CHECK(TapItem(&s_main, 3) && M_GetActiveMenu() == &s_quit_menu && cls.key_dest == key_menu);
	M_ForceMenuOff();

	M_Menu_Main_f();
	M_PushMenu(&s_credits);
	s_credits.key = M_Credits_Key;
	CHECK(TapItem(&s_main, 3) && M_GetActiveMenu() == &s_credits);
	M_ForceMenuOff();

	M_Menu_Main_f();
	s_main.cursor = 3;
	M_Draw();
	cls.key_dest = key_console;
	CHECK(TapItem(&s_main, 4) && M_GetActiveMenu() == &s_main && s_main.cursor == 3);
	M_ForceMenuOff();
	M_Tap(viddef.width / 2.0f, viddef.height / 2.0f);
	CHECK(!M_GetActiveMenu() && cls.key_dest == key_game);
}

/* a finger that was down before the page, or before what a press means there changed, acts on nothing */
static void
test_tap_from_before(void)
{
	float x, y;

	OnGlass(&glasses[0]);

	/* a stick held as the menu opened, at the place of an item */
	M_Menu_Main_f();
	ItemAt(&s_main, 4, &x, &y);
	M_ForceMenuOff();
	FingerDown(1, x, y);
	M_Menu_Main_f();
	M_Draw();
	CHECK(!FingerUp(1) && M_GetActiveMenu() == &s_main);

	/* another page over this one, and this one again */
	FingerDown(1, x, y);
	s_main.cursor = 3;
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_multiplayer_menu && !FingerUp(1) && M_GetActiveMenu() == &s_multiplayer_menu);
	M_Keydown(K_ESCAPE);
	FingerDown(1, x, y);
	M_Keydown(K_ENTER);
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_main && !FingerUp(1) && M_GetActiveMenu() == &s_main);

	/* left for the page below, where an item is at the same place */
	M_Menu_Options_f();
	FingerDown(1, x, y);
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_main && !FingerUp(1) && M_GetActiveMenu() == &s_main);

	/* closed and opened again */
	FingerDown(1, x, y);
	M_ForceMenuOff();
	M_Menu_Main_f();
	CHECK(!FingerUp(1) && M_GetActiveMenu() == &s_main);

	/* the cursor moved by a key: the page is the same */
	FingerDown(1, x, y);
	M_Keydown(K_DOWNARROW);
	CHECK(FingerUp(1) && M_GetActiveMenu() == &s_options_menu);
	M_ForceMenuOff();

	/* the next page of saved games */
	fake_state = SAVE_GOOD;
	fake_named = true;
	M_Menu_LoadGame_f();
	ItemAt(&s_loadgame_menu, 4, &x, &y);
	command[0] = '\0';
	FingerDown(1, x, y);
	M_Keydown(K_RIGHTARROW);
	CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == &s_loadgame_menu);

	/* "are you sure you want to delete?", asked while the finger is on that entry */
	s_loadgame_menu.cursor = 4;
	removed[0] = '\0';
	FingerDown(1, x, y);
	M_Keydown(K_DEL);
	CHECK(menukeyitem_delete && !FingerUp(1) && menukeyitem_delete && !removed[0]);

	/* answered no by a key while the finger is on another entry, which would have been a no as well: not a load */
	ItemAt(&s_loadgame_menu, 6, &x, &y);
	FingerDown(1, x, y);
	M_Keydown(K_ESCAPE);
	CHECK(!menukeyitem_delete && !FingerUp(1) && !command[0] && M_GetActiveMenu() == &s_loadgame_menu);
	s_loadgame_menu.cursor = 4;
	M_Keydown(K_DEL);
	ItemAt(&s_loadgame_menu, 4, &x, &y);

	/* and a tap on the entry after it is yes */
	FingerDown(1, x, y);
	CHECK(FingerUp(1) && !menukeyitem_delete && removed[0]);
	M_ForceMenuOff();
	fake_state = SAVE_EMPTY;
	fake_named = false;
	m_loadsave_page = 0;

	/* the wait for a key, begun while the finger is down, goes on */
	M_Menu_Keys_f();
	ItemAt(&s_keys_menu, 4, &x, &y);
	FingerDown(1, x, y);
	M_Keydown(K_ENTER);
	CHECK(menukeyitem_bind && !FingerUp(1) && menukeyitem_bind);

	/* and ended by a key while the finger is down, which begins no other one */
	FingerDown(1, x, y);
	M_Keydown(K_ESCAPE);
	CHECK(!menukeyitem_bind && !FingerUp(1) && !menukeyitem_bind);
	M_ForceMenuOff();
}

/*
 * A message box takes the next press, whatever it is on. A finger that was
 * down before the box opened or ended is for neither: on the save page the
 * row behind the box writes a saved game, with no question.
 */
static void
test_tap_message_box(void)
{
	menuframework_s *const m = &s_savegame_menu;
	float x, y;

	for (int g = 0; g < NGLASSES; g++)
	{
		const int before = failed;

		OnGlass(&glasses[g]);
		M_Menu_SaveGame_f();
		ItemAt(m, 6, &x, &y);
		command[0] = '\0';

		/* it ends by its time under the finger */
		CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
		FingerDown(1, x, y);
		cls.realtime += 2001;
		CHECK(!Menu_PopupActive(&m_popup) && !FingerUp(1) && !command[0] && M_GetActiveMenu() == m);

		/* by a key */
		CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
		FingerDown(1, x, y);
		M_Keydown(K_ENTER);
		CHECK(!Menu_PopupActive(&m_popup) && !FingerUp(1) && !command[0] && M_GetActiveMenu() == m);

		/* it opens under the finger, and stays */
		m->cursor = 1;
		FingerDown(1, x, y);
		M_Keydown(K_ENTER);
		CHECK(Menu_PopupActive(&m_popup) && !FingerUp(1) && Menu_PopupActive(&m_popup) && !command[0]);

		/* another one in its place */
		FingerDown(1, x, y);
		Menu_StartPopup(&m_popup, "another", 2000);
		CHECK(!FingerUp(1) && Menu_PopupActive(&m_popup));
		cls.realtime += 2001;

		/* it opened and ended, and nobody asked for the page meanwhile */
		FingerDown(1, x, y);
		M_Keydown(K_ENTER);
		cls.realtime += 2001;
		CHECK(!Menu_PopupActive(&m_popup) && !FingerUp(1) && !command[0] && M_GetActiveMenu() == m);

		/* a tap while it is up closes it and no more, and the next one is the row's */
		CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
		CHECK(TapItem(m, 6) && !Menu_PopupActive(&m_popup) && !command[0] && m->cursor == 1 && M_GetActiveMenu() == m);
		CHECK(TapItem(m, 6) && !strcmp(command, "save save5\n") && !M_GetActiveMenu());

		if (failed != before)
		{
			printf("on: %s\n", glass->name);
		}
	}
}

/* a row of the server list that gets its server while a finger is on it: joining one ends the game that runs */
static void
test_tap_server_found(void)
{
	netadr_t adr = {0};
	float x, y;

	OnGlass(&glasses[0]);
	command[0] = '\0';

	/* during the search: a tap closes the box, an answer or not */
	M_Menu_JoinServer_f();
	ItemAt(&s_joinserver_menu, 3, &x, &y);
	CHECK(Menu_PopupActive(&m_popup));
	FingerDown(1, x, y);
	M_AddToServerList(adr, "a server");
	CHECK(FingerUp(1) && !Menu_PopupActive(&m_popup) && !command[0] && M_GetActiveMenu() == &s_joinserver_menu);
	M_ForceMenuOff();

	M_Menu_JoinServer_f();
	cls.realtime += 2001;
	FingerDown(1, x, y);
	M_AddToServerList(adr, "a server");
	CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == &s_joinserver_menu);

	/* the same answer again changes nothing */
	FingerDown(1, x, y);
	M_AddToServerList(adr, "a server");
	CHECK(FingerUp(1) && !strcmp(command, "connect adr0\n") && !M_GetActiveMenu());

	/* one found late, with another page on top: nothing changes there */
	M_Menu_Main_f();
	M_Menu_JoinServer_f();
	cls.realtime += 2001;
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_main);
	ItemAt(&s_main, 4, &x, &y);
	FingerDown(1, x, y);
	M_AddToServerList(adr, "a late server");
	CHECK(FingerUp(1) && M_GetActiveMenu() == &s_options_menu);
	M_ForceMenuOff();
}

/* item "name" of the menu on top */
static int
ItemNamed(const char *name)
{
	const menuframework_s *m = M_GetActiveMenu();

	for (int i = 0; m && i < m->nitems; i++)
	{
		const menucommon_s *c = m->items[i];

		if (c->name && !strcmp(c->name, name))
		{
			return i;
		}
	}

	printf("no item \"%s\"\n", name);
	exit(1);
}

/* by a key, from the video menu to the page whose item it is */
static void
OpenVideoPage(const char *const *way)
{
	video_real = true;
	Video_Open();

	for (; *way; way++)
	{
		menuframework_s *const m = M_GetActiveMenu();

		m->cursor = ItemNamed(*way);
		M_Keydown(K_ENTER);
		CHECK(M_GetActiveMenu() != m);
	}

	command[0] = '\0';
}

static qboolean
Warned(int i)
{
	const menucommon_s *c = M_GetActiveMenu() ? M_GetActiveMenu()->items[i] : NULL;

	return c && c->statusbar && strstr(c->statusbar, "ENDS");
}

/*
 * An item that ends the game that runs and says so first, on its first
 * select: the second one runs it. A finger that was down before a frame
 * showed the warning is not the second one, wherever it is: arming makes
 * the name longer, so one beside the item is on it when it lifts.
 */
static void
test_tap_warning(const char *const *way, const char *name, const char *runs)
{
	static const float left[] = { 0, 40, 60 };	/* points */
	float x, y;

	for (int g = 0; g < NGLASSES; g++)
	{
		const int before = failed;
		int item;

		OnGlass(&glasses[g]);

		for (size_t k = 0; k < ARRLEN(left); k++)
		{
			/* two fingers, and the first one arms it */
			OpenVideoPage(way);
			item = ItemNamed(name);
			ItemAt(M_GetActiveMenu(), item, &x, &y);
			FingerDown(1, x, y);
			FingerDown(2, x - left[k] * glass->density, y);
			CHECK(!Warned(item) && FingerUp(1) && Warned(item) && !command[0]);
			CHECK(!FingerUp(2) && Warned(item) && !command[0]);
			M_ForceMenuOff();

			/* one finger, and a key arms it */
			OpenVideoPage(way);
			M_GetActiveMenu()->cursor = item;
			FingerDown(2, x - left[k] * glass->density, y);
			M_Keydown(K_ENTER);
			CHECK(Warned(item) && !FingerUp(2) && Warned(item) && !command[0]);
			M_ForceMenuOff();
		}

		/* two taps with no frame between them: nobody has read the warning */
		OpenVideoPage(way);
		FingerDown(1, x, y);
		CHECK(FingerUp(1) && Warned(item));
		FingerDownNow(1, x, y);
		CHECK(!FingerUp(1) && Warned(item) && !command[0]);

		/* nor had it been shown when this one went down */
		FingerDownNow(1, x, y);
		M_Draw();
		CHECK(!FingerUp(1) && Warned(item) && !command[0]);

		/* a tap after it is the answer */
		FingerDown(1, x, y);
		CHECK(FingerUp(1) && !strncmp(command, runs, strlen(runs)) && !M_GetActiveMenu());

		/* the page opened again asks again */
		OpenVideoPage(way);
		CHECK(!Warned(item));
		FingerDown(1, x, y);
		CHECK(FingerUp(1) && Warned(item) && !command[0]);

		/* so does the item once another one was current: its warning had left the screen */
		M_Keydown(K_DOWNARROW);
		M_Draw();
		FingerDown(1, x, y);
		CHECK(FingerUp(1) && Warned(item) && !command[0]);
		M_ForceMenuOff();

		if (failed != before)
		{
			printf("on: %s, \"%s\"\n", glass->name, name);
		}
	}

	video_real = false;
}

/* what a frame has not shown yet takes no tap: a page just opened, and the row behind a box that just ended */
static void
test_tap_not_shown_yet(void)
{
	float x, y;

	OnGlass(&glasses[0]);
	M_Menu_Main_f();
	ItemAt(&s_main, 4, &x, &y);
	FingerDownNow(1, x, y);
	CHECK(!FingerUp(1) && M_GetActiveMenu() == &s_main);
	FingerDownNow(1, x, y);
	M_Draw();
	CHECK(!FingerUp(1) && M_GetActiveMenu() == &s_main);
	FingerDown(1, x, y);
	M_Draw();
	M_Draw();
	CHECK(FingerUp(1) && M_GetActiveMenu() == &s_options_menu);
	M_ForceMenuOff();

	M_Menu_SaveGame_f();
	ItemAt(&s_savegame_menu, 6, &x, &y);
	command[0] = '\0';
	CHECK(TapItem(&s_savegame_menu, 1) && Menu_PopupActive(&m_popup));
	M_Draw();
	cls.realtime += 2001;
	FingerDownNow(1, x, y);
	CHECK(!FingerUp(1) && !command[0]);
	FingerDownNow(1, x, y);
	M_Draw();
	CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == &s_savegame_menu);
	CHECK(TapItem(&s_savegame_menu, 6) && !strcmp(command, "save save5\n") && !M_GetActiveMenu());
}

/*
 * TASK335 slice D: every way out of a page runs its close hook, and only the
 * way out of the page with the change restarts the renderer, once. The page
 * is then the one the player went to.
 */
enum { BY_ESC, BY_PAD, BY_FORCE, BY_AGAIN, BY_MAIN, NWAYS };

static void
LeaveBy(int way)
{
	switch (way)
	{
		case BY_ESC: M_Keydown(K_ESCAPE); break;
		case BY_PAD: M_Keydown(K_BTN_EAST); break;	/* and the "back" control of touch.c, TZM_BACK */
		case BY_FORCE: M_ForceMenuOff(); break;	/* the console, a disconnect, "apply" */
		case BY_AGAIN: Video_Open(); break;	/* a key bound to menu_video */
		case BY_MAIN: M_Menu_Main_f(); break;	/* and to menu_main */
	}
}

static void
Slide(const char *name, int key)
{
	M_GetActiveMenu()->cursor = ItemNamed(name);
	M_Keydown(key);
}

static void
test_video_left(void)
{
	OnGlass(&glasses[0]);

	for (int way = 0; way < NWAYS; way++)
	{
		const int before = failed;
		const menuframework_s *video, *rt;

		num_video_set = restarts = 0;
		M_Menu_Main_f();
		OpenVideoPage((const char *const[]){ NULL });
		video = M_GetActiveMenu();
		VID_MenuRestarted();
		Slide("brightness", K_RIGHTARROW);
		Slide("brightness", K_RIGHTARROW);
		CHECK(num_video_set == 2 && restarts == 0 && M_GetActiveMenu() == video);

		/* a page opened over it, and closed again: the video page is not left */
		Slide("renderer options...", K_ENTER);
		CHECK(M_GetActiveMenu() != video && restarts == 0);
		M_Keydown(K_ESCAPE);
		CHECK(M_GetActiveMenu() == video && restarts == 0);

		LeaveBy(way);
		CHECK(restarts == 1);
		CHECK(M_GetActiveMenu() == ((way == BY_FORCE) ? NULL : &s_main));
		VID_MenuRestarted();
		M_ForceMenuOff();
		CHECK(restarts == 1);

		/* from a page over the video page's, which is where the player then is, or was */
		num_video_set = restarts = 0;
		M_Menu_Main_f();
		OpenVideoPage((const char *const[]){ "ray tracing...", NULL });
		Cvar_SetValue("r_presentation", 0);
		VID_MenuRestarted();
		rt = M_GetActiveMenu();
		Slide("tuning...", K_ENTER);
		Slide("presentation", K_RIGHTARROW);
		CHECK(num_video_set == 2 && Cvar_VariableValue("r_presentation") == 1 && restarts == 0 && M_GetActiveMenu() != rt);
		LeaveBy(way);
		CHECK(restarts == 1);
		CHECK(M_GetActiveMenu() == ((way == BY_FORCE) ? NULL : (way == BY_AGAIN) ? video : (way == BY_MAIN) ? &s_main : rt));
		VID_MenuRestarted();
		M_ForceMenuOff();
		CHECK(restarts == 1);

		/* TASK368: a preset, written as the page is left, or as a page is opened from it */
		for (int page = 0; page < 2; page++)
		{
			num_video_set = restarts = 0;
			M_Menu_Main_f();
			OpenVideoPage((const char *const[]){ NULL });
			VID_MenuRestarted();
			Slide("graphics preset", K_LEFTARROW);
			CHECK(num_video_set == 0 && Cvar_VariableValue("r_md5") == 1);
			if (page)
			{
				Slide("preset actions...", K_ENTER);
				CHECK(restarts == 1 && Cvar_VariableValue("r_md5") == 0);
			}
			LeaveBy(way);
			CHECK(restarts == 1 && Cvar_VariableValue("r_md5") == 0);
			VID_MenuRestarted();
			M_ForceMenuOff();
			CHECK(restarts == 1);
		}

		if (failed != before)
		{
			printf("on: way out %d\n", way);
		}
	}
	video_real = false;
	num_video_set = 0;
}

/*
 * TASK335 slice E: the question after "apply", with the real pages: only its
 * "yes" keeps the mode, by key, pad and finger, and every way out of it, the
 * end of its time too, brings the old one back with one more restart.
 */
enum { ASK_YES_KEY = NWAYS, ASK_YES_PAD, ASK_YES_TAP, ASK_NO_KEY, ASK_NO_TAP, ASK_MISS, ASK_TIME, ASK_BOX, ASK_NWAYS };

static void
test_video_question(void)
{
	OnGlass(&glasses[0]);

	for (int way = 0; way < ASK_NWAYS; way++)
	{
		const int before = failed;
		const qboolean yes = (way == ASK_YES_KEY || way == ASK_YES_PAD || way == ASK_YES_TAP);
		const menuframework_s *video, *ask;
		float x, y, tried;

		num_video_set = 0;
		M_Menu_Main_f();
		OpenVideoPage((const char *const[]){ NULL });
		video = M_GetActiveMenu();
		Cvar_SetByPlayer("r_mode", "6");
		VID_MenuRestarted();
		Video_Open();	/* closes it */
		Video_Open();
		restarts = 0;
		if (way & 1)
		{
			Slide("graphics preset", K_LEFTARROW);
		}
		Slide("video mode", K_RIGHTARROW);
		CHECK(Cvar_VariableValue("r_mode") == 6);
		Slide("apply", K_ENTER);
		tried = Cvar_VariableValue("r_mode");
		CHECK(tried != 6 && restarts == 1 && M_GetActiveMenu() == video);
		VID_MenuInit();
		VID_MenuRestarted();
		ask = M_GetActiveMenu();
		CHECK(ask && ask != video && m_menudepth == 3);
		VID_MenuTick();
		drawn[0] = '\0';
		box_drawn = true;
		M_Draw();
		box_drawn = false;
		for (char *c = drawn; *c; c++)
		{
			*c &= 0x7f;	/* the box's letters are the other font's */
		}
		CHECK(strstr(drawn, "15 s") && strstr(drawn, "yes, keep it"));
		CHECK((strstr(drawn, "The graphics preset stays.") != NULL) == (way & 1));
		cls.realtime += 14999;
		VID_MenuTick();
		M_Draw();
		CHECK(M_GetActiveMenu() == ask && restarts == 1);

		switch (way)
		{
			case ASK_YES_KEY: M_Keydown(K_DOWNARROW); M_Keydown(K_ENTER); break;
			case ASK_YES_PAD: M_Keydown(K_DPAD_DOWN); M_Keydown(K_BTN_SOUTH); break;
			case ASK_YES_TAP: CHECK(TapItem(ask, ItemNamed("yes, keep it"))); break;
			case ASK_NO_KEY: M_Keydown(K_ENTER); break;	/* where the cursor is */
			case ASK_NO_TAP: CHECK(TapItem(ask, ItemNamed("no, go back"))); break;
			case ASK_MISS:	/* beside the items: no answer */
				ItemAt(ask, 0, &x, &y);
				FingerDown(1, x, y - 60 * SCALE);
				FingerUp(1);
				CHECK(M_GetActiveMenu() == ask && restarts == 1);
				M_Keydown(K_ESCAPE);
				break;
			case ASK_BOX:	/* a page and a message over it, as a line may open them, take none of the time */
				M_Menu_Keys_f();
				M_ShowMessage("a message");
				/* fall through */
			case ASK_TIME: cls.realtime++; VID_MenuTick(); break;
			default: LeaveBy(way); break;
		}
		CHECK(Cvar_VariableValue("r_mode") == (yes ? tried : 6));
		CHECK(restarts == (yes ? 1 : 2));
		CHECK(M_GetActiveMenu() == ((way == BY_FORCE) ? NULL : (way == BY_MAIN) ? &s_main : video));
		VID_MenuInit();
		VID_MenuRestarted();
		cls.realtime += 60000;
		VID_MenuTick();
		CHECK(M_GetActiveMenu() != ask && restarts == (yes ? 1 : 2));
		M_ForceMenuOff();
		CHECK(Cvar_VariableValue("r_mode") == (yes ? tried : 6));
		CHECK(Cvar_VariableValue("r_md5") == !(way & 1));

		if (failed != before)
		{
			printf("on: way out %d\n", way);
		}
	}
	video_real = false;
	num_video_set = 0;
}

/* seven pages open, so that the question is one too many: the old mode is back, a box says so, and the video page is on
   top and takes keys */
static void
test_video_question_no_room(void)
{
	static menuframework_s others[MAX_MENU_DEPTH - 3];
	const menuframework_s *video;

	OnGlass(&glasses[0]);
	num_video_set = 0;
	M_Menu_Main_f();
	for (size_t i = 0; i < ARRLEN(others); i++)
	{
		M_PushMenu(&others[i]);
	}
	OpenVideoPage((const char *const[]){ NULL });
	video = M_GetActiveMenu();
	CHECK(video && m_menudepth == MAX_MENU_DEPTH - 1);
	Cvar_SetByPlayer("r_mode", "6");
	VID_MenuRestarted();
	Video_Open();	/* closes it */
	Video_Open();
	restarts = 0;
	Slide("video mode", K_RIGHTARROW);
	Slide("apply", K_ENTER);
	CHECK(Cvar_VariableValue("r_mode") != 6 && restarts == 1);
	VID_MenuInit();
	VID_MenuRestarted();
	CHECK(Cvar_VariableValue("r_mode") == 6 && restarts == 2);
	CHECK(M_GetActiveMenu() == video && m_menudepth == MAX_MENU_DEPTH - 1);
	CHECK(Menu_PopupActive(&m_popup) && strstr(m_popup.string, "Too many pages"));
	VID_MenuInit();
	VID_MenuRestarted();
	CHECK(restarts == 2 && M_GetActiveMenu() == video);
	M_Keydown(K_ENTER);
	CHECK(!Menu_PopupActive(&m_popup));
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &others[ARRLEN(others) - 1] && restarts == 2);

	/* nor for a page opened from it, which then takes no key: the preset is in force all the same, with one restart */
	Video_Open();
	VID_MenuRestarted();
	restarts = 0;
	Slide("graphics preset", K_LEFTARROW);
	Slide("preset actions...", K_ENTER);
	CHECK(m_menudepth == MAX_MENU_DEPTH && !M_GetActiveMenu());
	CHECK(restarts == 1 && Cvar_VariableValue("r_md5") == 0);
	VID_MenuRestarted();
	M_ForceMenuOff();
	CHECK(restarts == 1);
	video_real = false;
	num_video_set = 0;
}

/* the main menu under the video page: laid out for the scale of now, and it shows the message of a page that was left */
static void
test_main_menu_under_video(void)
{
	int x;

	OnGlass(&glasses[0]);
	M_Menu_Main_f();
	x = s_game.generic.x;
	menu_scale = SCALE * 0.75f;
	M_Draw();
	CHECK(s_game.generic.x != x);
	x = s_game.generic.x;
	M_ForceMenuOff();
	M_Menu_Main_f();
	CHECK(s_game.generic.x == x);
	menu_scale = SCALE;

	drawn[0] = '\0';
	box_drawn = true;
	M_ShowMessage("put back");
	M_Draw();
	box_drawn = false;
	for (char *c = drawn; *c; c++)
	{
		*c &= 0x7f;	/* the box's letters are the other font's */
	}
	CHECK(strstr(drawn, "put back") != NULL);
	cls.realtime += 60000;	/* until a key, however long the restart took */
	CHECK(Menu_PopupActive(&m_popup));
	M_Keydown(K_ESCAPE);
	CHECK(!Menu_PopupActive(&m_popup) && M_GetActiveMenu() == &s_main);
	M_ForceMenuOff();
}

/* another menu scale moves the rows under a finger, which then selects nothing */
static void
test_tap_scale_changed(void)
{
	float x, y;

	OnGlass(&glasses[0]);
	set_calls = 0;
	M_Menu_Options_f();
	ItemAt(&s_options_menu, 5, &x, &y);
	FingerDown(1, x, y);
	menu_scale = SCALE * 0.75f;
	CHECK(!FingerUp(1) && !set_calls);

	/* and back, with a frame in between */
	FingerDown(1, x, y);
	menu_scale = SCALE;
	M_Draw();
	menu_scale = SCALE * 0.75f;
	CHECK(!FingerUp(1) && !set_calls && M_GetActiveMenu() == &s_options_menu);
	menu_scale = SCALE;
	CHECK(TapItem(&s_options_menu, 5) && set_calls == 1 && !strcmp(set_name, "cl_run"));
	M_ForceMenuOff();
}

/* two fingers: a tap beside a held control, and two taps, of which one opens a page */
static void
test_tap_two_fingers(void)
{
	float x, y, x2, y2;

	OnGlass(&glasses[0]);
	M_Menu_Main_f();
	FingerDownOn(7, TZM_OK);
	CHECK(TapItem(&s_main, 4) && M_GetActiveMenu() == &s_options_menu);

	/* on a page that stays: OK, held meanwhile, is no tap when it lifts */
	FingerDownOn(7, TZM_OK);
	set_calls = 0;
	CHECK(TapItem(&s_options_menu, 9) && set_calls == 1);
	CHECK(!FingerUp(7) && set_calls == 1);

	/* the first page's second finger does nothing on the next page */
	M_Keydown(K_ESCAPE);
	ItemAt(&s_main, 4, &x, &y);
	ItemAt(&s_main, 3, &x2, &y2);
	FingerDown(1, x, y);
	FingerDown(2, x2, y2);
	CHECK(FingerUp(1) && !FingerUp(2) && M_GetActiveMenu() == &s_options_menu);

	/* two on one page: one press each */
	ItemAt(&s_options_menu, 9, &x, &y);
	ItemAt(&s_options_menu, 5, &x2, &y2);
	set_calls = 0;
	FingerDown(1, x, y);
	FingerDown(2, x2, y2);
	CHECK(FingerUp(1) && set_calls == 1 && !strcmp(set_name, "crosshair"));
	CHECK(FingerUp(2) && set_calls == 2 && !strcmp(set_name, "cl_run"));
	CHECK(!FingerUp(1) && !FingerUp(2) && set_calls == 2);
	M_ForceMenuOff();
}

static void
test_taps(void)
{
	const viddef_t was = viddef;

	cl_run = m_pitch = lookstrafe = freelook = crosshair = &cvar;
	test_tap_main_menu();
	test_tap_takes_the_item_drawn_there();
	test_tap_slider_and_list();
	test_tap_on_a_control();
	test_tap_keeps_no_place();
	test_tap_binding(&s_keys_menu, M_Menu_Keys_f);
	test_tap_binding(&s_multiplayer_keys_menu, M_Menu_Multiplayer_Keys_f);
	test_tap_binding(&s_controller_buttons_menu, M_Menu_ControllerButtons_f);
	test_tap_binding(&s_controller_alt_buttons_menu, M_Menu_ControllerAltButtons_f);
	test_tap_greyed();
	test_tap_no_items();
	test_tap_from_before();
	test_tap_message_box();
	test_tap_server_found();
	test_tap_warning((const char *const[]){ "ray tracing...", "optimizer...", NULL }, "run", "optimize run optimized\n");
	test_tap_warning((const char *const[]){ "preset actions...", NULL }, "fit to this Mac", "optimize run fitted\n");
	test_tap_not_shown_yet();
	test_tap_scale_changed();
	test_tap_two_fingers();
	test_video_left();
	test_video_question();
	test_video_question_no_room();
	test_main_menu_under_video();
	viddef = was;

	by_finger = true;
	test_delete_question(&s_loadgame_menu, M_Menu_LoadGame_f);
	test_delete_question(&s_savegame_menu, M_Menu_SaveGame_f);
	test_popup();
	by_finger = false;
}

int
main(void)
{
	viddef.width = 640 * SCALE;
	viddef.height = 360 * SCALE;
	cls.realtime = 5000;

	test_place_or_enter();
	test_optimizer_over_main();
	test_binding();
	test_delete_question(&s_loadgame_menu, M_Menu_LoadGame_f);
	test_delete_question(&s_savegame_menu, M_Menu_SaveGame_f);
	test_delete_stale(&s_loadgame_menu, M_Menu_LoadGame_f, &s_savegame_menu, M_Menu_SaveGame_f, 0);
	test_delete_stale(&s_savegame_menu, M_Menu_SaveGame_f, &s_loadgame_menu, M_Menu_LoadGame_f, 0);
	test_delete_stale(&s_loadgame_menu, M_Menu_LoadGame_f, &s_loadgame_menu, M_Menu_LoadGame_f, 0);
	test_delete_stale(&s_savegame_menu, M_Menu_SaveGame_f, &s_savegame_menu, M_Menu_SaveGame_f, 0);
	/* the menu forced off with the question open, then opened again */
	test_delete_stale(&s_loadgame_menu, M_Menu_LoadGame_f, &s_loadgame_menu, M_Menu_LoadGame_f, 1);
	test_delete_stale(&s_savegame_menu, M_Menu_SaveGame_f, &s_loadgame_menu, M_Menu_LoadGame_f, 1);
	test_delete_text(&s_loadgame_menu, M_Menu_LoadGame_f, M_Menu_SaveGame_f);
	test_delete_text(&s_savegame_menu, M_Menu_SaveGame_f, M_Menu_LoadGame_f);
	test_damaged_saves(&s_loadgame_menu, M_Menu_LoadGame_f);
	test_damaged_saves(&s_savegame_menu, M_Menu_SaveGame_f);
	test_popup();
	test_delete_dropped();
	test_push_again();
	test_upscale_pages();
	test_upscale_fetch_line();
	test_init_keeps_preset_save();
	test_names_in_commands();
	test_taps();

	for (int draw = 0; draw < 2; draw++)
	{
		test_page_under(&s_loadgame_menu, M_Menu_LoadGame_f, M_Menu_SaveGame_f, draw);
		test_page_under(&s_savegame_menu, M_Menu_SaveGame_f, M_Menu_LoadGame_f, draw);
	}

	printf("menukey_test: %d checks, %d failed\n", checks, failed);

	return failed != 0;
}
