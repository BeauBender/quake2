/*
 * Host test of what a press at a place means to src/client/menu/menu.c
 * while its cursor must not move (M_PointerKey, TASK175 slice 2c-3): the
 * real menu.c and qmenu.c, driven through M_PointerPos and M_Keydown as
 * sdl3.c drives them on visionOS. menu.c is included, for its screens are
 * static. The turn with the touch controls over a menu (FIX207) has the real
 * touch.c too. No SDL, no engine, no game data: menukey_stubs.c has the rest.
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
char *keybindings[K_LAST];
int num_cl_weaponmodels;
char cl_weaponmodels[MAX_CLIENTWEAPONMODELS][MAX_QPATH];
qboolean japanese_confirm;

/* a server.ssv that is there (or not) and holds this comment; FS_Read gives it as it is */
static qboolean fake_present;
static char fake_comment[32];

static cvar_t cvar = { .name = "", .string = "" };
static char command[256], removed[256];

static float scale_now = SCALE;
float SCR_GetMenuScale(void) { return scale_now; }
/* FIX207: the sounds, commands, cvar writes and file accesses since the test set it to 0 (menukey_stubs.c too) */
int effects;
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
cvar_t *Cvar_Set(const char *n, const char *v) { effects++; unpaused += !strcmp(n, "paused") && !strcmp(v, "0"); return &cvar; }
void Cbuf_AddText(const char *t) { effects++; snprintf(command, sizeof(command), "%s", t); }
void Cbuf_InsertText(char *t) { effects++; snprintf(command, sizeof(command), "%s", t); }
void Sys_RemoveDir(const char *n) { snprintf(removed, sizeof(removed), "%s", n); }
static qboolean fake_named; /* the comment is the name of the file it is read from */
int
FS_FOpenFile(const char *n, fileHandle_t *f, qboolean g)
{
	(void)g;
	effects++;

	if (fake_named)
	{
		snprintf(fake_comment, sizeof(fake_comment), "%s", n);
	}

	*f = fake_present;
	return 0;
}
int FS_LoadFile(const char *n, void **b) { (void)n; *b = NULL; effects++; return -1; }
strlist_t FS_ListFiles2(const char *n, unsigned m, unsigned c) { (void)n; (void)m; (void)c; effects++; return (strlist_t){0}; }
void StrList_Init(strlist_t *l, int c) { (void)c; memset(l, 0, sizeof(*l)); }
void FS_FCloseFile(fileHandle_t f) { (void)f; }
int FS_Read(void *b, int n, fileHandle_t f) { (void)f; memcpy(b, fake_comment, n); return n; }
int Com_ServerState(void) { return 1; }
const char *FS_Gamedir(void) { return "gd"; }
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
	return (k == 'a') ? "SC_THOUSANDSSEPARATOR" : (k == 'b') ? "SC_DECIMALSEPARATOR" : (k == K_MOUSE1) ? "MOUSE1" : "key";
}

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

/* FIX207: every letter and picture drawn since the test emptied it: where, which and how large */
typedef struct
{
	int x, y;
	unsigned what;
	float scale;
} place_t;

typedef struct
{
	place_t at[4096];
	int n;
} places_t;

static places_t now;

static void
Placed(int x, int y, unsigned what, float s)
{
	if (now.n < (int)(sizeof(now.at) / sizeof(now.at[0])))
	{
		now.at[now.n] = (place_t){x, y, what, s};
	}

	now.n++;
}

void
Draw_PicScaled(int x, int y, const char *pic, float s)
{
	unsigned h = 256;

	while (*pic)
	{
		h = h * 31 + (unsigned char)*pic++;
	}

	Placed(x, y, h, s);
}

/* the menu commands that M_Init registers */
static struct { const char *name; xcommand_t open; } commands[64];
static int ncommands;

void
Cmd_AddCommand(const char *n, xcommand_t f)
{
	if (!strncmp(n, "menu_", 5) && (ncommands < 64))
	{
		commands[ncommands].name = n;
		commands[ncommands++].open = f;
	}
}

/* the letters drawn, and those a press on would not find as item hit_item */
static int letters, missed, hit_item;
static char drawn[4096];	/* the letters themselves, since the test emptied it */
static int drawn_x[4096], drawn_y[4096];	/* and where each was drawn */

void
Draw_CharScaled(int x, int y, int n, float s)
{
	size_t len = strlen(drawn);

	Placed(x, y, (unsigned)n & 255, s);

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
		m_savevalid[i] = true;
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
	fake_present = true;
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
	fake_present = false;
}

/* the save menu dropped with its question open, by a menu that was below it:
   back in the load menu nothing is asked, so Enter loads */
static void
test_delete_dropped(void)
{
	fake_present = true;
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
	fake_present = false;
}

/* asked in menu a, b opened over it and left again: the text went with the question */
static void
test_delete_text(menuframework_s *a, void (*open_a)(void), void (*open_b)(void))
{
	fake_present = true;
	strcpy(fake_comment, "a saved game");
	open_a();
	a->cursor = 4;
	M_Keydown(K_DEL);
	CHECK(menukeyitem_delete && a->statusbar != m_loadsave_statusbar);
	open_b();
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == a && !menukeyitem_delete && a->statusbar == m_loadsave_statusbar);
	M_ForceMenuOff();
	fake_present = false;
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
	CHECK(sscanf(shown, "save/save%d/", &slot) == 1);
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
	fake_present = fake_named = true;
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
	fake_present = fake_named = false;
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

/* Create_Savestrings: a comment of 32 bytes that are not NUL still gives strings */
static void
test_savestrings_terminated(void (*open)(void))
{
	fake_present = true;
	memset(fake_comment, 'x', sizeof(fake_comment));
	memset(m_savestrings, 'y', sizeof(m_savestrings));
	open();

	for (int i = 0; i < MAX_SAVESLOTS; i++)
	{
		CHECK(memchr(m_savestrings[i], '\0', sizeof(m_savestrings[i])) != NULL);
	}

	M_ForceMenuOff();
	fake_present = false;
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

/*
 * A turn of the device (or a fold, a window resized, r_menuscale set) with a
 * menu open, FIX207: the menu is drawn as if it had been opened at the new
 * size, and the player keeps what was chosen and typed.
 */
typedef struct { int w, h; float scale; } screen_t;

/* the drawables of docs/runbook/FIX207.md, a fold of the iPhone Duo, a desktop window, and the scale alone */
static const screen_t turns[][2] = {
	{{1098, 2334, 1}, {2250, 1146, 3}},	/* iPhone 17 */
	{{1628, 2360, 2}, {2384, 1630, 3}},	/* iPad Pro 11-inch */
	{{1632, 2362, 2}, {2384, 1630, 3}},	/* and turned back to portrait */
	{{1137, 1923, 1}, {1728, 1242, 2}},	/* iPhone Duo, outer display */
	{{1728, 1242, 2}, {2007, 2652, 3}},	/* opened */
	{{1280, 720, 2}, {1001, 651, 1}},
	{{1280, 720, 2}, {1280, 720, 1.5f}},
};
#define NTURNS ((int)(sizeof(turns) / sizeof(turns[0])))

static void
Screen(const screen_t *s)
{
	viddef.width = s->w;
	viddef.height = s->h;
	scale_now = s->scale;
}

static void
Frame(places_t *out)
{
	now.n = 0;
	drawn[0] = 0;
	M_Draw();
	CHECK((now.n > 0) && (now.n <= (int)(sizeof(now.at) / sizeof(now.at[0]))));
	*out = now;
}

static int
SamePlaces(const places_t *a, const places_t *b)
{
	return (a->n == b->n) && !memcmp(a->at, b->at, a->n * sizeof(a->at[0]));
}

/* what the player does before the turn: text in the fields, the second choice of the lists, the last item */
static void
Use(menuframework_s *m)
{
	for (int i = 0; i < m->nitems; i++)
	{
		menucommon_s *c = m->items[i];

		if (c->type == MTYPE_FIELD)
		{
			menufield_s *f = (menufield_s *)c;

			strcpy(f->buffer, "typed");
			f->length = 5;
			f->cursor = 3;
		}
		else if (c->type == MTYPE_SPINCONTROL)
		{
			menulist_s *l = (menulist_s *)c;

			l->curvalue = (l->itemnames[0] && l->itemnames[1]) ? 1 : 0;
		}

		if ((c->type != MTYPE_SEPARATOR) && !(c->flags & QMF_INACTIVE))
		{
			m->cursor = i;
		}
	}
}

/* all of the menu but its places */
typedef struct
{
	menuframework_s m;
	union
	{
		menucommon_s c;
		menufield_s field;
		menulist_s list;
		menuslider_s slider;
		menubitmap_s bitmap;
	} items[MAXMENUITEMS];
	int state[5];
} kept_t;

static void
Keep(kept_t *k, const menuframework_s *m)
{
	memset(k, 0, sizeof(*k));
	memcpy(&k->m, m, sizeof(*m));
	k->m.x = k->m.y = k->m.placed_width = k->m.placed_height = 0;
	k->m.placed_scale = 0;

	for (int i = 0; i < m->nitems; i++)
	{
		const menucommon_s *c = m->items[i];
		const size_t size = (c->type == MTYPE_FIELD) ? sizeof(menufield_s) :
			(c->type == MTYPE_SPINCONTROL) ? sizeof(menulist_s) :
			(c->type == MTYPE_SLIDER) ? sizeof(menuslider_s) :
			(c->type == MTYPE_BITMAP) ? sizeof(menubitmap_s) : sizeof(menucommon_s);

		memcpy(&k->items[i], c, size);
		k->items[i].c.x = k->items[i].c.y = 0;
	}

	k->state[0] = m_menudepth;
	k->state[1] = menukeyitem_bind;
	k->state[2] = menukeyitem_delete;
	k->state[3] = m_loadsave_page;
	k->state[4] = credits_start_time;
}

/* opens a menu at a screen and uses it; NULL if the command opens none here */
static menuframework_s *
OpenAt(const screen_t *s, void (*open)(void), places_t *out)
{
	menuframework_s *m;

	M_ForceMenuOff();
	menukeyitem_bind = false;
	Screen(s);
	cls.realtime = 5000;
	open();
	cls.realtime += 6000;	/* the credits have scrolled in */
	m = M_GetActiveMenu();

	if (m)
	{
		Use(m);
		Frame(out);	/* and the sound of the opening */
		Frame(out);
	}

	return m;
}

static int
CheckTurn(const char *name, void (*open)(void), const screen_t *from, const screen_t *to)
{
	static menuframework_s cover = {.draw = M_Quit_Draw, .key = M_Quit_Key};
	static places_t before, wanted, got;
	static kept_t kept, after;
	const int failed_before = failed;
	menuframework_s *m = OpenAt(to, open, &wanted);
	int still;

	if (!m)
	{
		return 0;
	}

	CHECK(OpenAt(from, open, &before) == m);
	Keep(&kept, m);

	/* no change of the screen: nothing is placed again */
	effects = 0;

	if (m->placed_width)
	{
		m->x++;
		Frame(&got);
		m->x--;
		CHECK((got.n == before.n) && ((m->nitems == 0) || (m == &s_main) || !SamePlaces(&got, &before)));
	}
	else
	{
		Frame(&got);
	}

	still = effects;

	/* the turn, and back */
	effects = 0;
	Screen(to);
	Frame(&got);
	CHECK(SamePlaces(&got, &wanted));
	CHECK(effects == still);
	Keep(&after, m);
	CHECK(!memcmp(&after, &kept, sizeof(kept)));

	effects = 0;
	Screen(from);
	Frame(&got);
	CHECK(SamePlaces(&got, &before));
	CHECK(effects == still);

	/* the turn with another menu over it, seen when the player goes back */
	M_PushMenu(&cover);
	Frame(&got);
	Screen(to);
	Frame(&got);
	M_PopMenu(true);
	Frame(&got);
	CHECK(SamePlaces(&got, &wanted));
	Keep(&after, m);
	CHECK(!memcmp(&after, &kept, sizeof(kept)));

	M_ForceMenuOff();

	if (failed != failed_before)
	{
		printf("  %s, %dx%d scale %g to %dx%d scale %g\n", name,
			from->w, from->h, from->scale, to->w, to->h, to->scale);
	}

	return 1;
}

/* the pages with no command of their own */
static void OpenUpscale(void) { UpscaleTexturesFunc(NULL); }
static void OpenUpscaleConfirm(void) { OpenUpscale(); UpscaleRun(UPSCALE_SCALE2X); }
static void OpenUpscaleProgress(void) { OpenUpscaleConfirm(); UpscaleStartFunc(NULL); }

/* a key binding that waits for its key, as Enter on a binding makes it */
static void
OpenKeysWaiting(void)
{
	M_Menu_Keys_f();
	M_Keydown(K_ENTER);
	CHECK(menukeyitem_bind);
}

static void
test_turn_with_a_menu_open(void)
{
	static char *names[] = {"one", "two", NULL};
	static cvar_t text = {.name = "", .string = "male/grunt"};
	const strlist_t list = {names, 2, 2};
	const viddef_t was = viddef;
	int menus = 0, walked = 0, on = 0;

	cl_run = lookstrafe = joy_layout = gyro_mode = m_pitch = freelook = crosshair = &cvar;
	{
		extern cvar_t *name;
		const extern cvar_t *skin;

		name = &text;
		skin = &text;
	}

	/* the lists a menu reads from files once */
	maplist = modnames = moddispnames = s_modelname = s_skinnames[0] = s_skinnames[1] = list;

	ncommands = 0;
	M_Init();
	Cmd_AddCommand("menu_ (upscale)", OpenUpscale);
	Cmd_AddCommand("menu_ (upscale, confirm)", OpenUpscaleConfirm);
	Cmd_AddCommand("menu_ (upscale, progress)", OpenUpscaleProgress);
	Cmd_AddCommand("menu_ (keys, waiting for a key)", OpenKeysWaiting);

	for (int i = 0; i < ncommands; i++)
	{
		int opened = 0;

		for (int t = 0; t < NTURNS * 2; t++)
		{
			opened += CheckTurn(commands[i].name, commands[i].open, &turns[t / 2][t & 1], &turns[t / 2][!(t & 1)]);
		}

		/* only the video menu, whose screens videomenu_test.c walks, is a stub here */
		CHECK(opened == (strcmp(commands[i].name, "menu_video") ? NTURNS * 2 : 0));
		menus += opened != 0;
		walked += opened;
	}

	printf("menukey_test: %d menus, each through %d turns: %d walks\n", menus, NTURNS * 2, walked);
	CHECK(menus == ncommands - 1);

	/* and on the screen, not only the same: every letter, at the turn that put the menu off it */
	Screen(&turns[0][0]);
	M_Menu_Multiplayer_f();
	Screen(&turns[0][1]);
	drawn[0] = 0;
	M_Draw();

	for (size_t i = 0; i < strlen(drawn); i++)
	{
		on += (0 <= drawn_x[i]) && (drawn_x[i] + 24 <= viddef.width) &&
			(0 <= drawn_y[i]) && (drawn_y[i] + 24 <= viddef.height);
	}

	CHECK(on && (on == (int)strlen(drawn)));
	M_ForceMenuOff();
	viddef = was;
	scale_now = SCALE;
	cls.realtime = 5000;
	menukeyitem_bind = false;
}

/*
 * The touch controls over an open menu through a turn (FIX207 with the
 * portrait layout of TASK240): the frame after it has the menu and the pad
 * of the new window, the finger that held the pad does nothing until it
 * lifts, and a touch where the pad is drawn works the menu. The windows and
 * safe areas (points) are those of docs/runbook/FIX207.md.
 */
typedef struct { screen_t s; touch_rect_t safe; int w, h; float density; } held_t;

static const held_t holds[][2] = {
	{{{2250, 1146, 3}, {62, 0, 750, 382}, 874, 402, 3}, {{1098, 2334, 1}, {18, 62, 366, 778}, 402, 874, 3}},
	{{{2384, 1630, 3}, {9, 9, 1192, 815}, 1210, 834, 2}, {{1632, 2362, 2}, {9, 9, 816, 1181}, 834, 1210, 2}},
	{{{1728, 1242, 2}, {18, 18, 576, 414}, 678, 466, 3}, {{1137, 1923, 1}, {3, 3, 379, 641}, 466, 678, 3}},
};
#define NHOLDS ((int)(sizeof(holds) / sizeof(holds[0])))

typedef struct { touch_draw_t at[TOUCH_MAX_DRAW]; int n; } pad_t;

/* a frame as sdl3.c and cl_screen.c make it: viddef, the menu, then the controls (IN_TouchOverlay) */
static void
HeldFrame(touch_t *t, const held_t *h, places_t *menu, pad_t *pad)
{
	Screen(&h->s);
	Frame(menu);
	memset(pad, 0, sizeof(*pad));
	Touch_SetLayout(t, h->safe, 1, 0);
	Touch_SetMode(t, cls.key_dest != key_game);
	pad->n = Touch_Drawables(t, pad->at, TOUCH_MAX_DRAW);

	for (int i = 0; i < pad->n; i++)
	{
		touch_rect_t *r = &pad->at[i].r;

		*r = Touch_ToViddef(*r, h->safe, h->density, (int)(h->w * h->density),
			(int)(h->h * h->density), viddef.width, viddef.height);
		CHECK((r->x > -1) && (r->x + r->w < viddef.width + 1) && (r->y > -1) && (r->y + r->h < viddef.height + 1));
	}
}

static uint32_t
PadButtons(const touch_t *t)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t buttons;

	Touch_Output(t, axes, &buttons);
	return buttons;
}

/* a finger down in the middle of the control as it is drawn; the key it presses goes to the menu */
static void
PressDrawn(touch_t *t, uint64_t id, const held_t *h, const pad_t *pad, const char *label, int button)
{
	for (int i = 0; i < pad->n; i++)
	{
		const touch_rect_t *r = &pad->at[i].r;

		if (pad->at[i].label && !strcmp(pad->at[i].label, label))
		{
			Touch_Down(t, id, h->safe.x + (r->x + r->w / 2) / h->density, h->safe.y + (r->y + r->h / 2) / h->density);
		}
	}

	CHECK(PadButtons(t) == 1u << button);
	M_Keydown(K_JOY_FIRST_BTN + button);
}

static void
test_turn_with_the_pad_over_a_menu(void)
{
	const viddef_t was = viddef;

	for (int i = 0; i < NHOLDS * 2; i++)
	{
		static places_t before, wanted, got;
		static touch_t t;
		const held_t *from = &holds[i / 2][i & 1], *to = &holds[i / 2][!(i & 1)];
		const int failed_before = failed;
		pad_t pad, first, last;
		menuframework_s *m;

		/* the menu opened at the new size, its second item chosen */
		memset(&t, 0, sizeof(t));
		M_ForceMenuOff();
		Screen(&to->s);
		M_Menu_Multiplayer_f();
		m = M_GetActiveMenu();
		m->cursor = 1;
		HeldFrame(&t, to, &wanted, &last);	/* and the sound of the opening */

		/* opened before the turn; a finger on the pad's Down chooses that item and stays */
		memset(&t, 0, sizeof(t));
		M_ForceMenuOff();
		Screen(&from->s);
		M_Menu_Multiplayer_f();
		m->cursor = 0;
		HeldFrame(&t, from, &before, &first);
		PressDrawn(&t, 1, from, &first, "v", TOUCH_BTN_DPAD_DOWN);
		CHECK(m->cursor == 1);

		HeldFrame(&t, to, &got, &pad);
		CHECK(SamePlaces(&got, &wanted));
		CHECK((pad.n == last.n) && !memcmp(pad.at, last.at, sizeof(pad.at)));
		CHECK(!PadButtons(&t));
		Touch_Motion(&t, 1, t.layout.zone[TZM_DOWN].x + 1, t.layout.zone[TZM_DOWN].y + 1);
		CHECK(!PadButtons(&t));

		/* the sticks that show once the menu is closed: in the lower half of an upright window alone */
		CHECK((t.layout.zone[TZ_MOVE].y > to->safe.y + to->safe.h / 2) == (to->h > to->w));

		/* no letter or picture of the menu is under the pad */
		for (int k = 0; k < got.n; k++)
		{
			for (int j = 0; j < pad.n; j++)
			{
				const touch_rect_t *r = &pad.at[j].r;

				CHECK((got.at[k].y + 8 * got.at[k].scale <= r->y) || (got.at[k].y >= r->y + r->h) ||
					(got.at[k].x + 8 * got.at[k].scale <= r->x) || (got.at[k].x >= r->x + r->w));
			}
		}

		/* the next finger, where the pad is now; and back, where all is as it was */
		PressDrawn(&t, 2, to, &pad, "^", TOUCH_BTN_DPAD_UP);
		CHECK(m->cursor == 0);
		HeldFrame(&t, from, &got, &pad);
		CHECK(SamePlaces(&got, &before));
		CHECK((pad.n == first.n) && !memcmp(pad.at, first.at, sizeof(pad.at)));
		CHECK(!PadButtons(&t));

		if (failed != failed_before)
		{
			printf("  the pad over the menu, %dx%d to %dx%d\n", from->s.w, from->s.h, to->s.w, to->s.h);
		}
	}

	M_ForceMenuOff();
	viddef = was;
	scale_now = SCALE;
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
	test_savestrings_terminated(M_Menu_LoadGame_f);
	test_savestrings_terminated(M_Menu_SaveGame_f);
	test_popup();
	test_delete_dropped();
	test_push_again();
	test_upscale_pages();
	test_upscale_fetch_line();
	test_init_keeps_preset_save();
	test_turn_with_a_menu_open();
	test_turn_with_the_pad_over_a_menu();

	for (int draw = 0; draw < 2; draw++)
	{
		test_page_under(&s_loadgame_menu, M_Menu_LoadGame_f, M_Menu_SaveGame_f, draw);
		test_page_under(&s_savegame_menu, M_Menu_SaveGame_f, M_Menu_LoadGame_f, draw);
	}

	printf("menukey_test: %d checks, %d failed\n", checks, failed);

	return failed != 0;
}
