/*
 * Host test of what a press at a place means to src/client/menu/menu.c
 * while its cursor must not move (M_PointerKey, TASK175 slice 2c-3): the
 * real menu.c and qmenu.c, driven through M_PointerPos and M_Keydown as
 * sdl3.c drives them on visionOS. menu.c is included, for its screens are
 * static. No SDL, no engine, no game data: menukey_stubs.c has the rest.
 * Run by tests/check-video-menu.sh.
 */

#include <stdarg.h>
#include <stdio.h>

#include "src/client/menu/menu.c"

#define SCALE 2

viddef_t viddef;
client_static_t cls;
client_state_t cl;
qboolean keydown[K_LAST];
int num_cl_weaponmodels;
char cl_weaponmodels[MAX_CLIENTWEAPONMODELS][MAX_QPATH];
qboolean japanese_confirm;

/* what the slots hold, and the comment of a good one */
static savestate_t fake_state = SAVE_EMPTY;
static char fake_comment[SAVE_COMMENT_CHARS];

static cvar_t cvar = { .name = "", .string = "" };
static char command[256], removed[256];

float SCR_GetMenuScale(void) { return SCALE; }
static int saved_archived; /* TASK354: vid_preset_saved registered with CVAR_ARCHIVE */
cvar_t *Cvar_Get(const char *n, const char *v, int f)
{
	(void)v;
	saved_archived |= !strcmp(n, "vid_preset_saved") && (f & CVAR_ARCHIVE);
	return &cvar;
}
float Cvar_VariableValue(const char *n) { (void)n; return 0; }
const char *Cvar_VariableString(const char *n) { (void)n; return ""; }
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
static const char *gamedir = "gd";
const char *FS_Gamedir(void) { return gamedir; }

/* TASK337 slice 3: keybind.c and keypreset.c are the real ones; the zone is counted, the options page has its cvars */
cvar_t *cl_run = &cvar, *crosshair = &cvar, *freelook = &cvar, *lookstrafe = &cvar, *m_pitch = &cvar;
static qboolean as_server;
qboolean Cbuf_ExecutingServerText(void) { return as_server; }
static long zone_bytes, zone_blocks;

void *
Z_Malloc(size_t n)
{
	size_t *p = calloc(1, n + 2 * sizeof(size_t));

	zone_bytes += (long)(p[0] = n);
	zone_blocks++;
	return p + 2;
}

void
Z_Free(void *v)
{
	zone_bytes -= (long)((size_t *)v)[-2];
	zone_blocks--;
	free((size_t *)v - 2);
}
void Draw_GetPicSize(int *w, int *h, const char *n) { (void)n; *w = 150; *h = 32; }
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
	return (k == 'a') ? "SC_THOUSANDSSEPARATOR" : (k == 'b') ? "SC_DECIMALSEPARATOR" : (k == K_MOUSE1) ? "MOUSE1" :
		(k == 'w') ? "w" : (k == K_UPARROW) ? "UPARROW" : "key";
}
const char *Key_KeynumToString_Joy(int k) { return (k == K_BTN_SOUTH) ? "A" : "pad"; }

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

/* A mouse button as IN_MenuPointer and IN_KeyEvent send it: its place, then its key. */
static void
PressAt(float x, float y)
{
	M_PointerPos(true, x, y);
	M_Keydown(K_MOUSE1);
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

/* TASK337 slice 3: the presets pages, driven as a player drives them */
static const char *
kp_draw(void)
{
	drawn[0] = '\0';
	M_GetActiveMenu()->draw(M_GetActiveMenu());
	return drawn;
}

/* Enter (or the controller's A, or a press at its place) on item i of the page on top */
static void
kp_choose(int i, int how)
{
	menuframework_s *m = M_GetActiveMenu();

	kp_draw();	/* a frame: the items are greyed as the page stands */

	if (how == 2)
	{
		Press(m, i);
		M_PointerPos(false, 0, 0);
		return;
	}

	m->cursor = i;
	M_Keydown(how ? K_BTN_SOUTH : K_ENTER);
}

static int kp_how;	/* how kp_open presses its two items, as kp_choose takes it */

/* the controls menu, its presets page, and a preset's confirm page */
static void
kp_open(int preset)
{
	int i;

	M_ForceMenuOff();
	M_Menu_Options_f();

	for (i = 0; s_options_menu.items[i] != &s_options_presets_action; i++)
	{
	}

	kp_choose(i, kp_how);
	CHECK(M_GetActiveMenu() == &s_keypresets_menu && s_keypresets_menu.nitems == 4);
	kp_choose(preset, kp_how);
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu);
	/* the choice the page starts on is to go back */
	CHECK(Menu_ItemAtCursor(&s_keypreset_confirm_menu) == &s_keypreset_back_action);
}

/* the bind lines config.cfg would get */
static const char *
kp_config(void)
{
	static char text[8192];
	FILE *f = tmpfile();
	size_t n;

	Key_WriteBindingLines(f);
	rewind(f);
	n = fread(text, 1, sizeof(text) - 1, f);
	text[n] = '\0';
	fclose(f);
	return text;
}

/* every letter of the page on top is on the screen, each item's status bar too */
static int
kp_on_screen(void)
{
	menuframework_s *m = M_GetActiveMenu();
	int i, bad = 0;

	for (m->cursor = 0; m->cursor < m->nitems; m->cursor++)
	{
		kp_draw();

		for (i = 0; drawn[i]; i++)
		{
			bad += (drawn_x[i] < 0) || (drawn_x[i] + 8 * SCALE > viddef.width) ||
				(drawn_y[i] < 0) || (drawn_y[i] + 8 * SCALE > viddef.height);
		}
	}

	return !bad;
}

static void
test_keypresets(void)
{
	const int height = viddef.height, width = viddef.width;
	int n, seen, screens;

	Key_FreeBindings();
	Key_SetBinding(K_UPARROW, "+forward");
	Key_SetBinding('p', "say hi");

	/* "presets & defaults" and each preset open by Enter, by the controller's A and by a pointer press */
	for (kp_how = 0; kp_how < 3; kp_how++)
	{
		for (n = 0; n < 3; n++)
		{
			kp_open(n);
			CHECK(s_keypreset_shown.preset == n);
		}
	}

	kp_how = 0;

	/* 320 columns and 240 rows: the list of WASD's 19 changes scrolls, and none is left out */
	viddef.width = 320 * SCALE;
	viddef.height = 240 * SCALE;
	kp_open(KEYPRESET_WASD);
	n = s_keypreset_shown.num;
	CHECK(n == 19 && strstr(kp_draw(), ": 19 changes,"));
	CHECK(strstr(drawn, "w: now unbound, then +forward") && strstr(drawn, "changes 1 to "));
	CHECK(s_keypreset_earlier_action.generic.flags & QMF_GRAYED);

	for (seen = screens = 0; screens < 5; screens++)
	{
		const char *at = kp_draw();
		const int top = s_keypreset_top;

		CHECK(!strstr(drawn, " more"));

		while ((at = strstr(at, ": now ")) != NULL)
		{
			seen++;
			at++;
		}

		kp_choose(1, screens & 1);	/* "later", by Enter and by the controller */

		if (s_keypreset_top == top)
		{
			break;
		}
	}

	CHECK(seen == n && screens >= 1 && (s_keypreset_later_action.generic.flags & QMF_GRAYED));
	CHECK(strstr(kp_draw(), "UPARROW: now +forward, then unbound") != NULL);
	kp_choose(0, 2);	/* "earlier", by the pointer or a touch */
	CHECK(s_keypreset_top == 0 && M_GetActiveMenu() == &s_keypreset_confirm_menu);

	/* there, and on a portrait phone, the pages' letters stay on the screen */
	CHECK(kp_on_screen());
	viddef.height = 568 * SCALE;
	kp_open(KEYPRESET_WASD);
	CHECK(kp_on_screen());
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_keypresets_menu && kp_on_screen());
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_options_menu && strlen(s_options_presets_action.generic.name) <= 18);
	viddef.height = height;
	viddef.width = width;

	/* going back wrote nothing and left nothing to undo: greyed, with the reason */
	CHECK(!Key_PlayerBinding('w')[0] && !strcmp(Key_PlayerBinding(K_UPARROW), "+forward"));
	kp_open(KEYPRESET_WASD);
	kp_choose(3, 0);
	CHECK(M_GetActiveMenu() == &s_keypresets_menu && !Key_PlayerBinding('w')[0]);
	kp_draw();
	CHECK(s_keypresets_undo_action.generic.flags & QMF_GRAYED);
	CHECK(!strcmp(s_keypresets_undo_action.generic.statusbar, "greyed: nothing to undo"));
	kp_choose(3, 0);
	CHECK(!Key_PlayerBinding('w')[0]);

	/* apply writes the bindings and config.cfg's lines, and keeps what no table names */
	kp_choose(KEYPRESET_WASD, 0);
	kp_choose(2, 2);
	CHECK(M_GetActiveMenu() == &s_keypresets_menu);
	CHECK(!strcmp(Key_PlayerBinding('w'), "+forward") && !Key_PlayerBinding(K_UPARROW)[0]);
	CHECK(strstr(kp_config(), "bind w \"+forward\"\n") && !strstr(kp_config(), "bind UPARROW"));
	CHECK(!strcmp(Key_PlayerBinding('p'), "say hi"));

	/* the same preset again: nothing to change, said so, and nothing to confirm */
	kp_choose(KEYPRESET_WASD, 0);
	CHECK(strstr(kp_draw(), "no change to make") && (s_keypreset_apply_action.generic.flags & QMF_GRAYED));
	kp_choose(2, 0);
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu);
	M_Keydown(K_ESCAPE);

	/* undo puts the keys back, once */
	kp_draw();
	CHECK(!(s_keypresets_undo_action.generic.flags & QMF_GRAYED));
	kp_choose(3, 1);
	CHECK(!Key_PlayerBinding('w')[0] && !strcmp(Key_PlayerBinding(K_UPARROW), "+forward"));
	CHECK(strstr(kp_config(), "bind UPARROW \"+forward\"\n") && !strstr(kp_config(), "bind w "));
	CHECK(s_keypresets_undo_action.generic.flags & QMF_GRAYED);
}

/* the undo and the list are freed by each road out; the zone then holds the bindings alone */
static void
test_keypreset_leaving(int road)
{
	Key_FreeBindings();
	Key_SetBinding(K_UPARROW, "+forward");
	gamedir = "gd";
	kp_open(KEYPRESET_CLASSIC);
	kp_choose(2, 0);
	CHECK(s_keypreset_undo.applied && zone_blocks > 0);
	kp_choose(KEYPRESET_WASD, 0);	/* a list is open too */

	if (road == 0)
	{
		M_Keydown(K_ESCAPE);
		M_Keydown(K_ESCAPE);
		CHECK(s_keypreset_undo.applied);	/* still in the controls menu */
		M_Keydown(K_ESCAPE);	/* Escape, or "back", out of it */
	}
	else if (road == 1)
	{
		M_ForceMenuOff();	/* a map change, a disconnect */
	}
	else
	{
		M_Keydown(K_ESCAPE);
		gamedir = "another";	/* the game directory changed: the menu stays, the undo goes */
		kp_draw();
		CHECK(s_keypresets_undo_action.generic.flags & QMF_GRAYED);
		kp_choose(3, 0);
	}

	CHECK(!s_keypreset_undo.applied && !strcmp(Key_PlayerBinding(K_UPARROW), "+forward"));
	Key_FreeBindings();
	CHECK(zone_bytes == 0 && zone_blocks == 0);
	M_ForceMenuOff();
	gamedir = "gd";
}

/* a server's line binds a key */
static void
kp_server(int key, const char *text)
{
	as_server = true;
	Key_SetBinding(key, text);
	as_server = false;
}

/* 1 when the page on top says text, wherever its lines break (the wrap drops that space) */
static int
kp_says(const char *text)
{
	const char *at, *s, *t;

	for (at = kp_draw(), t = text; *at && *t; at++)
	{
		for (s = at, t = text; *t && ((*s == *t) || (*t == ' ')); t++)
		{
			s += *s == *t;
		}
	}

	return !*t;
}

/* 1 when the list, from each of its rows on, ends above the items */
static int
kp_above_items(void)
{
	int i, bad = 0;

	for (s_keypreset_top = s_keypreset_shown.num - 1; s_keypreset_top >= 0; s_keypreset_top--)
	{
		kp_draw();	/* it places the items */
		drawn[0] = '\0';
		KeyPreset_Layout(s_keypreset_top, true);

		for (i = 0; drawn[i]; i++)
		{
			bad += drawn_y[i] + 8 * SCALE > s_keypreset_confirm_menu.y * SCALE;
		}
	}

	s_keypreset_top = 0;
	return !bad;
}

/* the list is planned again at the confirmation; a server's key; the alternate layer's button */
static void
test_keypreset_outdated(void)
{
	Key_FreeBindings();
	Key_SetBinding('w', "+forward");
	Key_SetBinding(K_UPARROW, "+forward");
	kp_open(KEYPRESET_WASD);
	CHECK(strstr(kp_draw(), "UPARROW: now +forward, then unbound") && !strstr(drawn, "w: "));

	/* a new game directory's config.cfg unbinds w: the clear would leave no key on +forward */
	Key_SetBinding('w', "");
	kp_choose(2, 0);
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && !strcmp(Key_PlayerBinding(K_UPARROW), "+forward"));
	CHECK(!Key_PlayerBinding('w')[0] && !s_keypreset_undo.applied);
	CHECK(Menu_ItemAtCursor(&s_keypreset_confirm_menu) == &s_keypreset_back_action);
	CHECK(strstr(kp_draw(), "this is the new list") && strstr(drawn, "w: now unbound, then +forward"));
	kp_choose(2, 0);
	CHECK(!strcmp(Key_PlayerBinding('w'), "+forward") && !Key_PlayerBinding(K_UPARROW)[0]);

	/* a server bound w over the player's +forward: the change gives it back */
	as_server = true;
	Key_SetBinding('w', "say taken");
	as_server = false;
	kp_open(KEYPRESET_WASD);
	CHECK(s_keypreset_shown.num == 1 && strstr(kp_draw(), "w: +forward, given back from the server"));
	kp_choose(2, 0);
	CHECK(!Key_BindingIsServer('w') && !strcmp(keybindings['w'], "+forward"));

	/* the controller's defaults over the button that holds +joyaltselector say so */
	kp_open(KEYPRESET_PAD);
	CHECK(!strstr(kp_draw(), "+joyaltselector"));
	Key_SetBinding(K_BTN_SOUTH, "+joyaltselector");
	kp_open(KEYPRESET_PAD);
	CHECK(strstr(kp_draw(), "this replaces the button that holds +joyaltselector") != NULL);
	CHECK(strstr(drawn, "A: now +joyaltselector, then +moveup") != NULL);
	/* an _ALT key is itself behind the selector; a paddle keeps it, unless a server holds the paddle */
	Key_SetBinding(K_BTN_SOUTH_ALT, "+joyaltselector");
	CHECK(kp_says("this replaces the button"));
	Key_SetBinding(K_PADDLE_LEFT_1, "+joyaltselector");
	CHECK(!kp_says("this replaces the button"));
	kp_server(K_PADDLE_LEFT_1, "say taken");
	CHECK(kp_says("this replaces the button"));
	/* the only holder holds it by a server's binding, which the apply writes over */
	Key_FreeBindings();
	Key_SetBinding(K_BTN_SOUTH, "+attack");
	kp_server(K_BTN_SOUTH, "+joyaltselector");
	kp_open(KEYPRESET_PAD);
	CHECK(kp_says("this replaces the button"));
	/* the player's selector under a server's other binding: the apply replaces it too */
	Key_FreeBindings();
	Key_SetBinding(K_BTN_SOUTH, "+joyaltselector");
	kp_server(K_BTN_SOUTH, "say taken");
	kp_open(KEYPRESET_PAD);
	CHECK(kp_says("this replaces the button"));
	M_ForceMenuOff();
	Key_FreeBindings();
	CHECK(zone_bytes == 0 && zone_blocks == 0);
}

/* a new list starts at its first row, however far the one before it was scrolled: the list planned at an
   outdated apply, and the one chosen after "back" */
static void
test_keypreset_restart(void)
{
	const int height = viddef.height, width = viddef.width;
	int apply, i, key;
	const char *cmd;

	viddef.width = 320 * SCALE;
	viddef.height = 240 * SCALE;

	for (apply = 0; apply < 2; apply++)
	{
		Key_FreeBindings();
		Key_SetBinding(K_UPARROW, "+forward");
		kp_open(KEYPRESET_WASD);
		kp_choose(1, 0);
		kp_choose(1, 0);
		CHECK(s_keypreset_top != 0);

		if (!apply)
		{
			kp_choose(3, 0);
		}

		for (i = 1; KeyPreset_Row(KEYPRESET_WASD, i, &key, &cmd); i++)
		{
			Key_SetBinding(key, cmd);
		}

		kp_choose(apply ? 2 : KEYPRESET_WASD, 0);
		CHECK(kp_says("changes 1 to 2 of 2"));
		CHECK(!apply || kp_says("this is the new list"));
		M_ForceMenuOff();
	}

	Key_FreeBindings();
	viddef.height = height;
	viddef.width = width;
}

/* what the list says of a key a server holds, and what makes a list another one */
static void
test_keypreset_server(void)
{
	Key_FreeBindings();
	Key_SetBinding(K_UPARROW, "+forward");
	kp_server(K_UPARROW, "");
	kp_server('a', "say taken");
	Key_SetBinding('w', "say one");
	kp_open(KEYPRESET_WASD);
	CHECK(kp_says("UPARROW: now the server's (yours: +forward), then unbound"));
	CHECK(kp_says("SC_THOUSANDSSEPARATOR: now the server's (yours: unbound), then +moveleft"));
	CHECK(kp_says("w: now say one, then +forward"));

	/* only the owner of w differs, then only the player's text: the new list shows it, nothing is written */
	kp_server('w', "say taken");
	kp_choose(2, 0);
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && kp_says("this is the new list"));
	CHECK(kp_says("w: now the server's (yours: say one), then +forward") && !kp_says("taken"));
	Key_SetBinding('w', "say one");
	kp_open(KEYPRESET_WASD);
	Key_SetBinding('w', "say two");
	kp_choose(2, 0);
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && kp_says("w: now say two, then +forward"));

	/* a second preset over a held undo frees the first */
	kp_choose(2, 0);
	kp_choose(KEYPRESET_CLASSIC, 0);
	kp_choose(2, 0);
	CHECK(s_keypreset_undo.applied && s_keypreset_undo.preset == KEYPRESET_CLASSIC);
	M_ForceMenuOff();

	/* only the key differs: of the two on +attack the server gives one back and takes the other */
	kp_server(K_MOUSE1, "say taken");
	kp_open(KEYPRESET_CLASSIC);
	CHECK(s_keypreset_shown.num == 1 && kp_says(": 1 change, none made yet"));
	kp_server(K_MOUSE1, "+attack");
	kp_server(K_CTRL, "say taken");
	kp_choose(2, 0);
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && Key_BindingIsServer(K_CTRL));
	M_ForceMenuOff();
	Key_FreeBindings();
	CHECK(zone_bytes == 0 && zone_blocks == 0);
}

/* a long binding, in one word and in words that wrap to the most lines (8), under every line the page can have;
   then the screen turned */
static void
test_keypreset_room(void)
{
	const int height = viddef.height, width = viddef.width;
	char text[1024];
	int i, n;

	viddef.width = 320 * SCALE;
	viddef.height = 240 * SCALE;

	for (n = 0; n < 4; n++)
	{
		for (i = 0; i < ((n & 2) ? 1023 : 600); i++)
		{
			text[i] = ((n & 1) && ((i % 40 == 11) || (i % 40 == 39))) ? ' ' : 'o';
		}

		text[i] = '\0';
		Key_FreeBindings();
		Key_SetBinding(K_TAB, text);
		kp_open(KEYPRESET_WASD);
		CHECK(kp_says("ooo..., then inven") && kp_above_items());
		Key_SetBinding(K_BTN_SOUTH, text);
		Key_SetBinding(K_BTN_EAST, "+joyaltselector");
		kp_open(KEYPRESET_PAD);
		kp_server(K_BTN_SOUTH, "say taken");
		kp_choose(2, 0);
		CHECK(kp_says("this is the new list") && kp_says("this replaces the button"));
		CHECK(kp_says("...), then +moveup") && kp_above_items());
	}

	viddef.height = 568 * SCALE;
	kp_open(KEYPRESET_WASD);

	for (n = 0; n < 3; n++)
	{
		CHECK(kp_on_screen() && kp_above_items());
		viddef.width = (n & 1) ? 320 * SCALE : 693 * SCALE;
		viddef.height = (n & 1) ? 568 * SCALE : 320 * SCALE;
	}

	M_ForceMenuOff();
	Key_FreeBindings();
	viddef.height = height;
	viddef.width = width;
}

/* Enter on item i of the page on top, handled while a server's line runs */
static void
kp_served(int i)
{
	((menuframework_s *)M_GetActiveMenu())->cursor = i;
	as_server = true;
	M_Keydown(K_ENTER);
	as_server = false;
}

/* a press under server text changes nothing on these pages; the same press afterwards works */
static void
test_keypreset_server_text(void)
{
	const keychange_t *list;
	size_t bytes;
	int preset, num;

	Key_FreeBindings();
	Key_SetBinding(K_UPARROW, "+forward");
	kp_open(KEYPRESET_CLASSIC);
	kp_choose(2, 0);	/* an undo is held throughout */

	for (preset = 0; preset < 3; preset++)
	{
		bytes = zone_bytes;
		kp_served(preset);
		CHECK(M_GetActiveMenu() == &s_keypresets_menu && s_keypresets_menu.cursor == preset);
		CHECK(zone_bytes == bytes && !s_keypreset_shown.num && s_keypreset_undo.applied);
		M_Keydown(K_ENTER);
		CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && s_keypreset_shown.preset == preset);
		M_Keydown(K_ESCAPE);
	}

	kp_choose(KEYPRESET_WASD, 0);
	list = s_keypreset_shown.changes;
	num = s_keypreset_shown.num;
	kp_served(2);	/* "apply" */
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && s_keypreset_confirm_menu.cursor == 2);
	CHECK(s_keypreset_shown.changes == list && s_keypreset_shown.num == num && !s_keypreset_note);
	CHECK(kp_says("WASD with mouse look: ") && !kp_says("no change to make"));
	CHECK(s_keypreset_undo.preset == KEYPRESET_CLASSIC && !Key_PlayerBinding('w')[0]);
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_keypresets_menu && !strcmp(Key_PlayerBinding('w'), "+forward"));

	/* "undo", after a server's "game" line: nothing is drawn before the press */
	gamedir = "another";
	kp_served(3);
	CHECK(s_keypreset_undo.applied && s_keypresets_menu.cursor == 3);
	CHECK(!(s_keypresets_undo_action.generic.flags & QMF_GRAYED));
	CHECK(!strcmp(Key_PlayerBinding('w'), "+forward"));
	gamedir = "gd";
	M_Keydown(K_ENTER);
	CHECK(!s_keypreset_undo.applied && !Key_PlayerBinding('w')[0]);

	M_ForceMenuOff();
	Key_FreeBindings();
	CHECK(zone_bytes == 0 && zone_blocks == 0);
}

/* FIX435: a map's or a mod's name goes into a command as it is, or not at all: then the menu stays, with a popup */
static void
test_names_in_commands(void)
{
	static const char *names[] = { "base1", "my map", "[x]", "it's", "caf\xc3\xa9", "a\x7f" "b", "a;b", "a\"b", "a\nb" };
	static const char *lines[] = { "map %s\n", "gamemap \"*%s$start\"\n", "game %s\n" };
	char entry[32], want[64], *data[] = { entry };

	for (int i = 0; i < 9 * 3; i++)
	{
		const char *name = names[i / 3];
		int kind = i % 3, sent = i / 3 < 6;

		cls.key_dest = key_menu;
		command[0] = '\0';
		maplist.data = modnames.data = data;
		maplist.num = modnames.num = 1;
		s_rules_box.curvalue = kind == 1;	/* cooperative; the stub of Q_stricmp gives every map a start spot */
		snprintf(entry, sizeof(entry), "%s%s", kind == 2 ? "" : "title\n", name);
		(kind == 2 ? ModsApplyActionFunc : StartServerActionFunc)(NULL);
		snprintf(want, sizeof(want), lines[kind], name);
		CHECK(!strcmp(command, sent ? want : ""));
		CHECK((cls.key_dest == key_menu) == !sent && Menu_PopupActive(&m_popup) == !sent);
		M_ForceMenuOff();
	}

	maplist.num = modnames.num = s_rules_box.curvalue = 0;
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
	test_keypresets();
	test_keypreset_leaving(0);
	test_keypreset_leaving(1);
	test_keypreset_leaving(2);
	test_keypreset_outdated();
	test_keypreset_server();
	test_keypreset_room();
	test_keypreset_restart();
	test_keypreset_server_text();
	test_names_in_commands();

	for (int draw = 0; draw < 2; draw++)
	{
		test_page_under(&s_loadgame_menu, M_Menu_LoadGame_f, M_Menu_SaveGame_f, draw);
		test_page_under(&s_savegame_menu, M_Menu_SaveGame_f, M_Menu_LoadGame_f, draw);
	}

	printf("menukey_test: %d checks, %d failed\n", checks, failed);

	return failed != 0;
}
