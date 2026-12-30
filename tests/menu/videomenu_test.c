/*
 * Host test of the video menu's glue (src/client/menu/videomenu.c and
 * qmenu.c, with the rules of vidrules.c): the real files, linked against
 * stubs for the cvar system and the drawing, driven the way a player
 * drives them with key presses and "apply". No SDL, no engine, no game
 * data. Run by tests/check-video-menu.sh.
 *
 * What it covers:
 *  - the MetalFX scale item gets its real choices back when a scaler is
 *    turned on, and only a scale the user chose is written;
 *  - an item writes its cvar as it moves (TASK335), under the renderer the
 *    menu was built for, not the one just selected;
 *  - a greyed item cannot be changed by Left, Right or Enter;
 *  - the scale item's "custom" entry exists only while the cvar holds a
 *    value that is not a step, and stepping never lands on it;
 *  - the pointer (TASK175 slice 2c-3): a press finds the item drawn under
 *    it, for every type of item and at any menu scale, and nothing between
 *    or outside the items; it activates what Enter activates, and never a
 *    greyed item.
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "src/client/header/client.h"
#include "src/client/menu/header/qmenu.h"
#include "src/client/menu/header/vidrules.h"
#include "src/client/menu/header/optsearch.h"
#include "src/client/refresh/metal/common/rm_fx_fallback.h"
#include "src/client/refresh/metal/header/rm_metalfx.h"

/* ---- stubs the two files link against ---- */

/* of vid_preset, which no case here gives (tests/unit/test_gfx_saved.c does) */
int Cmd_Argc(void) { return 1; }
char *Cmd_Argv(int arg) { (void)arg; return ""; }

client_static_t cls;
client_state_t cl;
viddef_t viddef;
qboolean keydown[K_LAST];
cvar_t *vid_fullscreen, *vid_renderer;
char vid_loaded_renderer[32];	/* "": none is loaded, the menu takes vid_renderer */

static cvar_t pool[128];
static int writes[128];
static int npool;

static int
FindIndex(const char *n)
{
	for (int i = 0; i < npool; i++)
	{
		if (!strcmp(pool[i].name, n))
		{
			return i;
		}
	}

	return -1;
}

cvar_t *
Cvar_FindVar(const char *n)
{
	const int i = FindIndex(n);

	return i < 0 ? NULL : &pool[i];
}

cvar_t *
Cvar_Get(const char *n, const char *v, int f)
{
	int i = FindIndex(n);

	if (i >= 0)
	{
		return &pool[i];
	}

	if (npool == (int)(sizeof(pool) / sizeof(pool[0])))
	{
		fprintf(stderr, "videomenu_test: cvar pool full\n");
		exit(2);
	}

	pool[npool].name = strdup(n);
	pool[npool].string = strdup(v);
	pool[npool].value = strtod(v, NULL);
	pool[npool].flags = f;

	return &pool[npool++];
}

/* A value the test sets, not a write by the menu. */
static void
SetCv(const char *n, const char *v)
{
	cvar_t *c = Cvar_Get(n, v, 0);

	free(c->string);
	c->string = strdup(v);
	c->value = strtod(v, NULL);
	writes[c - pool] = 0;
}

cvar_t *
Cvar_Set(const char *n, const char *v)
{
	cvar_t *c = Cvar_Get(n, v, 0);

	free(c->string);
	c->string = strdup(v);
	c->value = strtod(v, NULL);
	c->modified = true;
	writes[c - pool]++;

	return c;
}

void
Cvar_SetValue(const char *n, float v)
{
	char b[64];

	if (v == (int)v)
	{
		snprintf(b, sizeof(b), "%d", (int)v);
	}
	else
	{
		snprintf(b, sizeof(b), "%f", v);
	}

	Cvar_Set(n, b);
}

float
Cvar_VariableValue(const char *n)
{
	int i = FindIndex(n);

	return i < 0 ? 0 : (float)strtod(pool[i].string, NULL);
}

const char *
Cvar_VariableString(const char *n)
{
	int i = FindIndex(n);

	return i < 0 ? "" : pool[i].string;
}

static const char *
Str(const char *n)
{
	return Cvar_VariableString(n);
}

static int
Writes(const char *n)
{
	int i = FindIndex(n);

	return i < 0 ? 0 : writes[i];
}

static char server_wrote[64];	/* TASK354: the cvar whose value a server's line wrote */
qboolean Cvar_ServerWrote(const char *n) { return server_wrote[0] && !strcmp(n, server_wrote); }
qboolean Cvar_LoadWrote(const char *n) { (void)n; return false; }
void Cvar_HoldMarks(qboolean hold) { (void)hold; }
const char *Cvar_ServerReplaced(const char *n) { (void)n; return ""; }
float Cvar_PlayersNumber(const char *n) { return Cvar_VariableValue(n); }
/* FIX426: the player's write takes the cvar back (tests/unit/test_gfx_saved.c has the real one) */
void Cvar_SetByPlayer(const char *n, const char *v) { Cvar_Set(n, v); if (Cvar_ServerWrote(n)) { server_wrote[0] = 0; } }
void Cvar_SetValueByPlayer(const char *n, float v) { Cvar_SetValue(n, v); if (Cvar_ServerWrote(n)) { server_wrote[0] = 0; } }
/* the player's own value under a server's (TASK379): tests/unit/test_gfx_saved.c has the real two */
cvar_own_t Cvar_OwnUnder(const char *n) { (void)n; return (cvar_own_t){ "", false }; }
void Cvar_PutBackWhole(const char *n, const char *v, int whose, const cvar_own_t *own) { (void)whose; (void)own; Cvar_Set(n, v); }
/* nothing is lent here (FIX544) */
const char *Cvar_OwnString(const char *n) { return Cvar_ServerWrote(n) ? Cvar_ServerReplaced(n) : Cvar_VariableString(n); }
const char *Cvar_AfterLoan(const char *n, int *whose, cvar_own_t *own) { if (whose) { *whose = Cvar_ServerWrote(n); } if (own) { *own = Cvar_OwnUnder(n); } return Cvar_VariableString(n); }
void Cvar_NumberText(char *t, int n, float v) { snprintf(t, n, "%g", v); }
void Cvar_PutBackAfterLoan(const char *n, const char *v, int whose, const cvar_own_t *own) { Cvar_PutBackWhole(n, v, whose, own); }
void Cvar_SetBack(const char *n, const char *v, int whose) { (void)whose; Cvar_Set(n, v); }
cvar_t *Cvar_SetByNobody(const char *n, const char *v) { return Cvar_Set(n, v); }
qboolean Cmd_ExecutingLine(void) { return false; }
qboolean Cbuf_ExecutingServerText(void) { return false; }
static int restarts;	/* the restarts of the renderer asked for */
void VID_Restart_f(void) { restarts++; }
static int messages;
void M_ShowMessage(const char *t) { (void)t; messages++; }
qboolean M_BoxOpen(void) { return false; }
static char cbuf_last[128];	/* TASK195: the last command queued */
static qboolean cbuf_full;	/* the console's buffer has no room for a line */
qboolean Cbuf_Fits(size_t len) { (void)len; return !cbuf_full; }
void Cbuf_AddText(const char *t) { if (t) { snprintf(cbuf_last, sizeof(cbuf_last), "%s", t); } }
void Com_Printf(const char *f, ...) { (void)f; }

void
Com_sprintf(char *d, int s, const char *f, ...)
{
	va_list a;

	va_start(a, f);
	vsnprintf(d, s, f, a);
	va_end(a);
}

int Q_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }

int
Q_strlcpy(char *d, const char *s, int n)
{
	int l = (int)strlen(s);

	if (n > 0)
	{
		int k = l < n - 1 ? l : n - 1;

		memcpy(d, s, k);
		d[k] = 0;
	}

	return l;
}


int
Q_strlcat(char *d, const char *s, int n)
{
	const int l = (int)strlen(d);

	return l + Q_strlcpy(d + l, s, n - l);
}

char *
va(const char *f, ...)
{
	static char b[256];
	va_list a;

	va_start(a, f);
	vsnprintf(b, sizeof(b), f, a);
	va_end(a);
	return b;
}

void Q_strdel(char *s, size_t i, size_t n) { (void)s; (void)i; (void)n; }
size_t Q_strins(char *d, const char *s, size_t i, size_t n) { (void)d; (void)s; (void)i; (void)n; return 0; }
qboolean Q_strisnum(const char *s) { (void)s; return false; }
/* TASK175: what was drawn, so the pointer's boxes are held to the drawing */
#define MAXDRAWN 4096
static struct { int x, y, num, item; } drawn[MAXDRAWN];
static int num_drawn, drawn_item;
void
Draw_CharScaled(int x, int y, int n, float s)
{
	(void)s;

	if (num_drawn < MAXDRAWN)
	{
		drawn[num_drawn].x = x;
		drawn[num_drawn].y = y;
		drawn[num_drawn].num = n;
		drawn[num_drawn].item = drawn_item;
	}

	num_drawn++;
}
void Draw_Fill(int x, int y, int w, int h, int c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
void Draw_PicScaled(int x, int y, const char *p, float s) { (void)x; (void)y; (void)p; (void)s; }
void IN_GetClipboardText(char *o, size_t n) { (void)o; (void)n; }
int IN_SetClipboardText(const char *s) { (void)s; return 0; }
qboolean R_EndWorldRenderpass(void) { return true; }
static float test_scale = 1;
float SCR_GetMenuScale(void) { return test_scale; }
void Draw_GetPicSize(int *w, int *h, const char *n) { (void)n; *w = 232; *h = 32; }
int Sys_Milliseconds(void) { return 0; }
/* every library is there: the list holds only what the menu offers (TASK335) */
qboolean VID_HasRenderer(const char *r) { (void)r; return true; }

static menuframework_s *menu;

static int push_refused;   /* the menu stack is full: M_PushMenu pushes nothing */
void M_PushMenu(menuframework_s *m) { if (!push_refused) { menu = m; } }
menuframework_s *M_GetActiveMenu(void) { return menu; }
void M_ForceMenuOff(void);
void M_LeaveMenus(void) { M_ForceMenuOff(); }
void M_SetArmed(int *flag, int on) { *flag = on; }   /* menu.c's; menukey_test.c has the real one */
/* menu.c's two, for a list and a slider: the keys and buttons that select, and one step (FIX504); menukey_test.c has
   the real ones */
int
Key_GetMenuKey(int k)
{
	return (k == K_KP_ENTER || k == K_BTN_SOUTH || (k >= K_MOUSE1 && k <= K_MOUSE5)) ? K_ENTER :
		(k == K_DPAD_LEFT) ? K_LEFTARROW : (k == K_DPAD_RIGHT) ? K_RIGHTARROW : k;
}
const char *
Default_MenuKey(menuframework_s *m, int k)
{
	k = Key_GetMenuKey(k);
	return ((k == K_ENTER) ? Menu_SelectItem(m) : (k == K_LEFTARROW) ? Menu_SlideItem(m, -1) :
		(k == K_RIGHTARROW) ? Menu_SlideItem(m, 1) : false) ? menu_move_sound : NULL;
}
static const char *line_drawn;	/* the help line of the last page drawn */
void Default_MenuDraw(menuframework_s *m)
{
	const menucommon_s *c = Menu_ItemAtCursor(m);

	line_drawn = (c && c->statusbar) ? c->statusbar : "";
}
void M_Menu_Video_f(void);
void M_Menu_OptimizeResult_f(void);
void M_Menu_GfxSpeed_f(void);

/* TASK204: the optimizer screen's view of the B side and its save (rtpreset.c), which the test sets and reads */
static rtpreset_state_t opt_state_b;
static char opt_saved_name[VIDPRESET_MAXNAME + 1];
static int opt_saves;
void RTPreset_GetState(rtpreset_state_t *st) { *st = opt_state_b; }
/* the last run ended with a result (optimize.c) */
static int opt_result;
int Optimize_HasResult(void) { return opt_result; }
int
Optimize_SaveResult(const char *name)
{
	opt_saves++;
	snprintf(opt_saved_name, sizeof(opt_saved_name), "%s", name);
	return 1;
}
/* TASK332: optimize.c's side of the result screen, which the test sets and reads */
static vidoptres_in_t res_view;
static const char *res_before[RTPRESET_MAXROWS], *res_after[RTPRESET_MAXROWS];
static int res_rows, res_from_menu, res_fits, res_choices[4];
void Optimize_FromMenu(void) { res_from_menu++; }
void Optimize_FitFromMenu(void) { res_from_menu++; res_fits++; }
/* TASK374: optimize.c's side of "measure speed" */
static const char *speed_refusal, *speed_why = "";
static int speed_ends_game, speed_from_menu;
const char *Optimize_SpeedRefusal(void) { return speed_refusal; }
int Optimize_EndsGame(void) { return speed_ends_game; }
void Optimize_SpeedFromMenu(void) { speed_from_menu++; }
const char *Optimize_SpeedWhy(void) { return speed_why; }
int
Optimize_View(vidoptres_in_t *in, const char *before[RTPRESET_MAXROWS], const char *after[RTPRESET_MAXROWS])
{
	*in = res_view;
	for (int i = 0; i < res_rows; i++)
	{
		before[i] = res_before[i];
		after[i] = res_after[i];
	}
	return res_rows;
}
int Optimize_Choose(int choice) { res_choices[choice]++; return 1; }
/* TASK387: the files that the textures' page looks for, how often it looked, and the upscaler's rows (menu.c): one here */
static int fs_md5_there, copies_there, fs_looks, run_on, run_lines, says_at;
static menuaction_s scale2x_row;
int
FS_LoadFile2(const char *path, void **buffer, int pad)
{
	(void)buffer;
	(void)pad;
	fs_looks++;
	return (strstr(path, ".md5mesh") && fs_md5_there) ? 1 : -1;
}
int CL_UpscaleAnyCopy(void) { fs_looks++; return copies_there; }
int CL_UpscaleRunning(void) { return run_on; }
int CL_UpscaleLast(char *out, size_t size) { (void)out; (void)size; return run_lines; }
int
M_UpscaleRows(int y)
{
	scale2x_row.generic.type = MTYPE_ACTION;
	scale2x_row.generic.name = "scale2x";
	scale2x_row.generic.y = y;
	Menu_AddItem(&s_tex_menu, &scale2x_row);
	return y;
}
void M_UpscaleRowsRules(void) { }
void M_UpscaleRowsSay(int y) { says_at = y; }

/* ---- helpers ---- */

static int failed, checks;

#define CHECK(cond, ...) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failed++; \
			printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
			printf(__VA_ARGS__); \
			printf("\n"); \
		} \
	} while (0)

/* The video page, a page behind it ("MetalFX" at first, or "advanced" where that one is shut), and the others. */
static menuframework_s *main_menu, *sub_menu, *more_menus[2];

/* menu.c's runs each open page's close hook, the top one first; the pages stay here for the test to read */
void
M_ForceMenuOff(void)
{
	menuframework_s *pages[2] = { sub_menu, main_menu };

	for (int p = 0; p < 2; p++)
	{
		if (pages[p] && pages[p]->close)
		{
			pages[p]->close(pages[p]);
		}
	}
}

/* Finds an item on one of the pages and makes its page the current menu. */
static int
Find(const char *name)
{
	menuframework_s *pages[4] = { main_menu, sub_menu, more_menus[0], more_menus[1] };

	for (int p = 0; p < 4; p++)
	{
		for (int i = 0; pages[p] && i < pages[p]->nitems; i++)
		{
			const menucommon_s *c = pages[p]->items[i];

			if (c->name && !strcmp(c->name, name))
			{
				menu = pages[p];

				return i;
			}
		}
	}

	printf("FAIL: no menu item named \"%s\"\n", name);
	failed++;
	exit(1);
}

static void
Cursor(const char *name)
{
	const int i = Find(name);

	menu->cursor = i;
}

static menucommon_s *
Item(const char *name)
{
	const int i = Find(name);

	return menu->items[i];
}

static menulist_s *
List(const char *name)
{
	return (menulist_s *)Item(name);
}

static int
Greyed(const char *name)
{
	return (Item(name)->flags & QMF_GRAYED) != 0;
}

static int
NumChoices(const menulist_s *l)
{
	int n = 0;

	while (l->itemnames[n])
	{
		n++;
	}

	return n;
}

static const char *
Shown(const char *name)
{
	menulist_s *l = List(name);

	return l->itemnames[l->curvalue];
}

static int
Slide(const char *name, int dir)
{
	Cursor(name);

	return Menu_SlideItem(menu, dir);
}

static void
Apply(void)
{
#ifdef TEST_IOS
	/* it is not there, nor is an item that waits for it: the rest is taken as the page is left */
	main_menu->close(main_menu);
	return;
#endif
	Cursor("apply");
	menu->key(menu, K_ENTER);
}

/* what "apply" of the test before asked for is over: the renderer has started, and the question is answered with no */
static void
EndTry(void)
{
	VID_MenuInit();
	VID_MenuRestarted();
	if (menu && menu != main_menu && menu != sub_menu && menu->close)
	{
		menu->close(menu);
	}
	menu = main_menu = sub_menu = NULL;
}

/* Opens the menu with this renderer and Metal mode mask. */
static void
Open(const char *renderer, const char *modes)
{
	EndTry();
	SetCv("vid_renderer", renderer);
	SetCv("r_metalfx_modes", modes);
	menu = main_menu = sub_menu = NULL;
	VID_MenuRestarted();	/* it started with the cvars as they are */
	M_Menu_Video_f();
	main_menu = menu;

	/* into the pages behind it and out again, as a player does with Enter and Esc */
	{
		static const char *const doors[] = { "MetalFX...", "advanced...", "HDR..." };
		int n = 0;

		more_menus[0] = more_menus[1] = NULL;
		for (int d = 0; d < 3; d++)
		{
			if (d == 2 && !VidRules_Has(PLATITEM_HDR))
			{
				continue;
			}
			menu = main_menu;
			Cursor(doors[d]);
			if (((menucommon_s *)main_menu->items[main_menu->cursor])->flags & QMF_SHUT)
			{
				CHECK(!Menu_SelectItem(menu) && menu == main_menu, "%s: a shut page opens", doors[d]);
				continue;
			}
			menu->key(menu, K_ENTER);
			if (menu == main_menu)
			{
				printf("FAIL: \"%s\" did not open its page\n", doors[d]);
				exit(1);
			}
			menu->close(menu);
			if (!sub_menu)
			{
				sub_menu = menu;
			}
			else
			{
				more_menus[n++] = menu;
			}
		}
		menu = sub_menu;
		main_menu->cursor = 0;
	}

	/* nothing of the pages behind waits for "apply" (TASK335) */
	for (int i = 0; i < sub_menu->nitems; i++)
	{
		const menucommon_s *c = sub_menu->items[i];

		CHECK(strcmp(c->name, "apply") && (!c->statusbar || !strstr(c->statusbar, "apply")),
			"the page behind has an apply: %s, %s", c->name, c->statusbar);
	}
}

static void
Reset(void)
{
	EndTry();
	SetCv("r_metalfx", "0");
	SetCv("r_metalfx_scale", "0.5");
	SetCv("gl3_colorlight", "1");
	SetCv("r_rt_ao", "0");
}

/* ---- scenarios ---- */

/* MetalFX turned on, which picks the best scaler: the scale item gets its choices back. */
static void
test_scale_item_follows_the_scaler(void)
{
	Reset();
	Open("metal", "15");

	CHECK(Greyed("3D resolution"), "greyed with the scaler off");
	CHECK(!strcmp(Shown("3D resolution"), "n/a"), "shows %s", Shown("3D resolution"));

	CHECK(Slide("MetalFX...", 1), "MetalFX Right");
	CHECK(!Greyed("3D resolution"), "enabled with a scaler on");
	CHECK(NumChoices(List("3D resolution")) >= 6, "choices %d", NumChoices(List("3D resolution")));
	CHECK(!strcmp(Shown("3D resolution"), "1/2"), "reads the cvar: shows %s", Shown("3D resolution"));

	CHECK(Slide("3D resolution", 1), "scale Right");
	CHECK(!strcmp(Shown("3D resolution"), "2/3"), "shows %s", Shown("3D resolution"));
	CHECK(!strcmp(Shown("MetalFX..."), "on, 2/3") && !strcmp(sub_menu->title, "MetalFX: on"), "the video page shows %s, the page %s",
		Shown("MetalFX..."), sub_menu->title);

	CHECK(!strcmp(Str("r_metalfx"), "2"), "r_metalfx %s", Str("r_metalfx"));
	CHECK(fabsf(Cvar_VariableValue("r_metalfx_scale") - 2.0f / 3.0f) < 0.001f,
		"r_metalfx_scale %s", Str("r_metalfx_scale"));

	/* no scale step: the cvar is left alone */
	Reset();
	Open("metal", "15");
	CHECK(Slide("MetalFX...", 1), "MetalFX Right");
	CHECK(!strcmp(Str("r_metalfx"), "2"), "r_metalfx %s", Str("r_metalfx"));
	CHECK(Writes("r_metalfx_scale") == 0, "r_metalfx_scale written %d times, now %s",
		Writes("r_metalfx_scale"), Str("r_metalfx_scale"));
	CHECK(!strcmp(Str("r_metalfx_scale"), "0.5"), "r_metalfx_scale %s", Str("r_metalfx_scale"));

	/* the scaler off again greys the item, and its cvar is not written */
	Reset();
	SetCv("r_metalfx", "1");
	Open("metal", "15");
	CHECK(!Greyed("3D resolution"), "enabled at open with a scaler on");
	CHECK(Slide("MetalFX...", -1), "MetalFX Left");
	CHECK(Greyed("3D resolution"), "greyed with the scaler off again");
	CHECK(!strcmp(Shown("3D resolution"), "n/a"), "shows %s", Shown("3D resolution"));
	CHECK(Writes("r_metalfx_scale") == 0, "r_metalfx_scale written");
	CHECK(!strcmp(Str("r_metalfx"), "0"), "r_metalfx %s", Str("r_metalfx"));
}

/* Apply names every cvar under the renderer the menu was built for. */
static void
test_apply_uses_the_built_renderer(void)
{
	Reset();
	SetCv("gl1_overbrightbits", "0");
	Open("metal", "0");

	CHECK(!Greyed("overbrights"), "overbrights is greyed under metal");
	CHECK(Slide("overbrights", 1), "overbrights Right");

	/* the console names another renderer, which has not started: "apply" writes for the one of the page */
	SetCv("vid_renderer", "mylib");
	Apply();

	CHECK(!strcmp(Str("vid_renderer"), "mylib"), "vid_renderer %s", Str("vid_renderer"));
	CHECK(atoi(Str("gl1_overbrightbits")) == 1, "gl1_overbrightbits %s, the choice went to the wrong cvar",
		Str("gl1_overbrightbits"));
}

/* Whether one of the pages has an item of this name (Find fails the run when not). */
static int
HasItem(const char *name)
{
	menuframework_s *pages[4] = { main_menu, sub_menu, more_menus[0], more_menus[1] };

	for (int p = 0; p < 4; p++)
	{
		for (int i = 0; pages[p] && i < pages[p]->nitems; i++)
		{
			const menucommon_s *c = pages[p]->items[i];

			if (c->name && !strcmp(c->name, name))
			{
				return 1;
			}
		}
	}

	return 0;
}

/* TASK335, TASK382: an old configuration names a renderer that is not there, or
   one that the menu does not know. No item offers a renderer, every item of
   Metal's is greyed, and apply leaves vid_renderer as it was. */
static void
test_old_renderer_names(void)
{
	static const char *names[] = { "vk", "gl4", "gl3", "gl1", "soft", "mylib" };
	static const char *items[] = { "color intensity", "overbrights", "minimum light", "color light" };

	for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++)
	{
		Reset();
		Open(names[n], "0");
		CHECK(!HasItem("renderer"), "%s: an item for the renderer", names[n]);

		for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++)
		{
			CHECK(Greyed(items[i]), "%s: %s is not greyed", names[n], items[i]);
		}

		CHECK(!HasItem("bloom"), "%s: a bloom item", names[n]);
		CHECK(!HasItem("dynamic light"), "%s: a dynamic light item", names[n]);

		Apply();
		CHECK(!strcmp(Str("vid_renderer"), names[n]), "%s: apply set vid_renderer %s", names[n],
			Str("vid_renderer"));
		CHECK(Writes("vk_intensity") == 0 && Writes("gl4_intensity") == 0 &&
			Writes("gl4_colorlight") == 0 && Writes("vk_dynamic") == 0 && Writes("r_bloom") == 0,
			"%s: apply wrote an old renderer's cvar", names[n]);
	}
}

/* TASK335: a static build (iOS) runs its one renderer and keeps the archived
   vid_renderer. The items follow the renderer that runs, and apply leaves
   vid_renderer as it was. */
static void
test_items_follow_the_loaded_renderer(void)
{
	static const char *names[] = { "vk", "gl4", "mylib" };
	static const char *items[] = { "color intensity", "overbrights", "minimum light", "color light" };

	for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++)
	{
		Reset();
		snprintf(vid_loaded_renderer, sizeof(vid_loaded_renderer), "metal");
		Open(names[n], "15");

		for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++)
		{
			CHECK(!Greyed(items[i]), "%s, metal runs: %s is greyed", names[n], items[i]);
		}

		CHECK(!Greyed("MetalFX..."), "%s, metal runs: MetalFX is greyed", names[n]);
		Apply();
		CHECK(!strcmp(Str("vid_renderer"), names[n]), "%s: apply set vid_renderer %s", names[n],
			Str("vid_renderer"));
	}

	/* and the other way: vid_renderer names metal, but another one runs */
	Reset();
	snprintf(vid_loaded_renderer, sizeof(vid_loaded_renderer), "mylib");
	Open("metal", "15");
	CHECK(Greyed("MetalFX..."), "mylib runs: MetalFX is not greyed");
	vid_loaded_renderer[0] = '\0';
}

/* r_metalfx is a cvar anyone can set: apply reads it as an index, so a value
   that is not a number or is huge neither traps nor writes. */
static void
test_apply_reads_r_metalfx_as_an_index(void)
{
	static const char *values[] = { "nan", "1e30", "-1e30", "inf", "2.9" };

	for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++)
	{
		Reset();
		SetCv("r_metalfx", values[i]);
		Open("metal", "15");
		Apply();
		CHECK(Writes("r_metalfx") == 0 && !strcmp(Str("r_metalfx"), values[i]),
			"r_metalfx %s was written, now %s", values[i], Str("r_metalfx"));
	}

	Reset();
	SetCv("r_metalfx", "1e30");
	Open("metal", "15");
	CHECK(!strcmp(Shown("scaler"), "denoised"), "1e30 shows %s", Shown("scaler"));
	Apply();
	CHECK(Writes("r_metalfx") == 0, "r_metalfx written for an unchanged 1e30");

	Reset();
	SetCv("r_metalfx", "nan");
	Open("metal", "15");
	CHECK(!strcmp(Shown("scaler"), "off"), "nan shows %s", Shown("scaler"));
	Apply();
	CHECK(Writes("r_metalfx") == 0, "r_metalfx written for an unchanged nan");
}

/* Every status line either page can show fits the smallest virtual width,
   320 units of 8 per character: 40 characters. */
#define STATUS_MAX 40

static void
CheckStatus(const char *what, const char *text)
{
	CHECK(!text || strlen(text) <= STATUS_MAX, "%s: status \"%s\" is %d characters", what,
		text, (int)(text ? strlen(text) : 0));
}

static void
test_status_text_fits_the_screen(void)
{
	static const char *renderers[] = { "metal", "mylib" };
	static const int masks[] = { 1, 3, 15, 31 };
	static const char *mnames[] = { "1", "3", "15", "31" };

	for (size_t r = 0; r < sizeof(renderers) / sizeof(renderers[0]); r++)
	{
		for (size_t m = 0; m < sizeof(masks) / sizeof(masks[0]); m++)
		{
			for (int it = 0; it < VIDITEM_COUNT; it++)
			{
				for (int sc = 0; sc <= 3; sc++)
				{
					CheckStatus("rule", VidRules_Item((viditem_t)it, renderers[r], masks[m], sc).text);
				}
			}

			Reset();
			Open(renderers[r], mnames[m]);

			for (int p = 0; p < 2; p++)
			{
				const menuframework_s *page = p ? sub_menu : main_menu;

				for (int i = 0; i < page->nitems; i++)
				{
					CheckStatus(renderers[r], ((const menucommon_s *)page->items[i])->statusbar);
				}
			}
		}
	}
}

/* Enter, Left and Right on a greyed item change nothing and run nothing. */
static void
test_greyed_items_cannot_be_changed(void)
{
	static const char *const names[] = {
		"color intensity", "minimum light", "overbrights", "color light",
		"MetalFX...", "HDR...", "ray tracing...", "graphics preset"
	};
	static const char *const renderers[] = { "mylib", "metal" };

	for (size_t r = 0; r < sizeof(renderers) / sizeof(renderers[0]); r++)
	{
		Reset();
		Open(renderers[r], "15");
		main_menu->statusbar = NULL;
		sub_menu->statusbar = NULL;

		for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		{
			menucommon_s *c = Item(names[i]);
			int before = 0;

			if (!(c->flags & QMF_GRAYED))
			{
				continue;
			}

			if (c->type == MTYPE_SPINCONTROL)
			{
				before = ((menulist_s *)c)->curvalue;
			}

			Cursor(names[i]);
			CHECK(!Menu_SlideItem(menu, 1) && !Menu_SlideItem(menu, -1),
				"%s: %s slid while greyed", renderers[r], names[i]);
			/* a name that opens a page does so, unless every row there is grey too */
			CHECK((c->open && !(c->flags & QMF_SHUT)) || !Menu_SelectItem(menu), "%s: %s selected while greyed", renderers[r],
				names[i]);
			CHECK(main_menu->statusbar == NULL && sub_menu->statusbar == NULL,
				"%s: %s ran its callback while greyed", renderers[r], names[i]);

			if (c->type == MTYPE_SPINCONTROL)
			{
				CHECK(((menulist_s *)c)->curvalue == before, "%s: %s changed", renderers[r], names[i]);
			}
		}
	}
}

/* A scaler moved between two modes keeps the scale the player stepped to,
   and a greyed item's cvar is not written from its "n/a" value. */
static void
test_scale_survives_a_scaler_move_and_greyed_cvars_stay(void)
{
	Reset();
	Open("metal", "15");
	CHECK(Slide("MetalFX...", 1), "MetalFX Right");
	CHECK(Slide("3D resolution", 1), "scale Right");
	CHECK(Slide("scaler", 1), "scaler Right");
	CHECK(!strcmp(Shown("3D resolution"), "2/3"), "the step was lost: shows %s", Shown("3D resolution"));

	/* no item at the cursor: nothing runs */
	main_menu->cursor = -1;
	CHECK(!Menu_SelectItem(main_menu), "selected with the cursor off the list");
}

/* "custom" is a choice only while the cvar holds a value that is not a step. */
static void
test_custom_scale_is_not_a_choice(void)
{
	Reset();
	SetCv("r_metalfx", "1");
	Open("metal", "15");

	CHECK(NumChoices(List("3D resolution")) == 6, "a step shows %d choices", NumChoices(List("3D resolution")));

	for (int i = 0; i < 12; i++)
	{
		Slide("3D resolution", 1);
		CHECK(strcmp(Shown("3D resolution"), "custom") != 0, "stepping Right landed on custom");
	}

	for (int i = 0; i < 12; i++)
	{
		Slide("3D resolution", -1);
		CHECK(strcmp(Shown("3D resolution"), "custom") != 0, "stepping Left landed on custom");
	}

	/* a value that is not a step: custom shows until the player steps off it */
	Reset();
	SetCv("r_metalfx", "1");
	SetCv("r_metalfx_scale", "0.4");
	Open("metal", "15");
	CHECK(!strcmp(Shown("3D resolution"), "custom"), "shows %s", Shown("3D resolution"));
	Apply();
	CHECK(Writes("r_metalfx_scale") == 0 && !strcmp(Str("r_metalfx_scale"), "0.4"),
		"custom value rewritten: %s", Str("r_metalfx_scale"));

	Reset();
	SetCv("r_metalfx", "1");
	SetCv("r_metalfx_scale", "0.4");
	Open("metal", "15");
	CHECK(Slide("3D resolution", -1), "Left off custom");
	CHECK(!strcmp(Shown("3D resolution"), "full"), "shows %s", Shown("3D resolution"));
	for (int i = 0; i < 4; i++)
	{
		Slide("3D resolution", 1);
		CHECK(strcmp(Shown("3D resolution"), "custom") != 0, "stepping landed on custom again");
	}
	Apply();
	CHECK(!strcmp(Str("r_metalfx_scale"), "1"), "r_metalfx_scale %s", Str("r_metalfx_scale"));
}

/* TASK121: the colour space item: always shown, greyed with its reason off Metal, written when it changed */
static void
test_colorspace_item(void)
{
	static const char *const others[] = { "mylib" };

	for (size_t r = 0; r < sizeof(others) / sizeof(others[0]); r++)
	{
		Reset();
		Open(others[r], "15");
		CHECK(Greyed("HDR...") && !HasItem("color space"), "%s: the colour space can be reached", others[r]);
		CHECK(!strcmp(Item("HDR...")->statusbar, "HDR is a Metal renderer feature"), "%s: reason %s", others[r],
			Item("HDR...")->statusbar);
		Apply();
		CHECK(Writes("metal_colorspace") == 0, "%s: metal_colorspace written while greyed", others[r]);
	}

	/* a value of 1 with a greyed item: apply must not write it (the guard is the only thing that stops it) */
	Reset();
	SetCv("metal_colorspace", "1");
	Open("mylib", "15");
	Apply();
	CHECK(Writes("metal_colorspace") == 0, "mylib with 1: metal_colorspace written while greyed");
	SetCv("metal_colorspace", "0");

	Reset();
	Open("metal", "15");
	CHECK(!Greyed("color space"), "colour space greyed on Metal");
	CHECK(!strcmp(Shown("color space"), "untagged"), "shows %s", Shown("color space"));
	Apply();
	CHECK(Writes("metal_colorspace") == 0, "written without a change");
	CHECK(Slide("color space", 1), "Right");
	CHECK(!strcmp(Shown("color space"), "sRGB"), "shows %s", Shown("color space"));
	Apply();
	CHECK(!strcmp(Str("metal_colorspace"), "1"), "metal_colorspace %s", Str("metal_colorspace"));

	Reset();
	SetCv("metal_colorspace", "1");
	Open("metal", "15");
	CHECK(!strcmp(Shown("color space"), "sRGB"), "shows %s", Shown("color space"));
	CHECK(Slide("color space", -1), "Left");
	Apply();
	CHECK(!strcmp(Str("metal_colorspace"), "0"), "metal_colorspace %s", Str("metal_colorspace"));
}

/*
 * No item is drawn over the banner. Both edges are computed the way the
 * menu draws them, in the menu's own units (pixels / scale): the banner
 * (M_Banner) from its picture's height, the first item from the menu's
 * y (Menu_Center) plus the item's y (Menu_Draw); and the last item,
 * the apply action, ends inside the screen.
 */
static void
test_the_banner_is_clear_of_the_items(void)
{
	static const struct { int w, h; float scale; } screens[] = {
		{ 640, 480, 1 },	/* r_menuscale auto at 640x480 */
		{ 640, 480, 2 },	/* the smallest virtual height, 240 */
		{ 1280, 960, 4 },
	};

	for (size_t i = 0; i < sizeof(screens) / sizeof(screens[0]); i++)
	{
		int bw, bh;

		viddef.width = screens[i].w;
		viddef.height = screens[i].h;
		test_scale = screens[i].scale;
		Reset();
		Open("metal", "15");

		Draw_GetPicSize(&bw, &bh, "m_banner_video");

		for (int p = 0; p < 2; p++)
		{
			const menuframework_s *page = p ? sub_menu : main_menu;
			const float vh = viddef.height / test_scale;
			const float banner_bottom = vh / 2 - 110 + bh;
			const menucommon_s *first = page->items[0];
			const menucommon_s *last = page->items[page->nitems - 1];
			const float first_top = page->y + first->y;
			const float last_bottom = page->y + last->y + 10;

			printf("%dx%d scale %g, %s page: banner bottom %g, first item %g, last item bottom %g of %g\n",
				screens[i].w, screens[i].h, test_scale, p ? "renderer" : "video", banner_bottom,
				first_top, last_bottom, vh);
			CHECK(first_top >= banner_bottom, "%dx%d scale %g page %d: the first item (%g) is over the banner (bottom %g)",
				screens[i].w, screens[i].h, test_scale, p, first_top, banner_bottom);
			CHECK(last_bottom <= vh, "%dx%d scale %g page %d: the last item ends at %g below the screen %g",
				screens[i].w, screens[i].h, test_scale, p, last_bottom, vh);
		}
	}

	viddef.width = 640;
	viddef.height = 480;
	test_scale = 1;
}

/*
 * TASK384: the screen's own items and the "apply" that they wait for. A Mac
 * has them; an iPhone or iPad (-DTEST_IOS=1; check-video-menu.sh builds
 * both) has none of them, and nothing there writes one of their cvars, even
 * where the cvars say otherwise. The other platforms are menuwalk.h's.
 */
static void
test_screen_items(void)
{
	static const char *const names[] = { "resolution", "fullscreen", "vertical sync", "apply" };
	static const char *const cvars[] = { "r_mode", "vid_fullscreen", "r_vsync" };

	Reset();
	Cvar_Get("r_vsync", "1", 0);
	SetCv("r_mode", "3");
	SetCv("vid_fullscreen", "1");
	SetCv("r_vsync", "1");
	Open("metal", "15");
	CHECK(!HasItem("display"), "a display row, with nothing to choose");

	for (int i = 0; i < (int)ARRLEN(names); i++)
	{
#ifdef TEST_IOS
		CHECK(!HasItem(names[i]), "%s on iOS", names[i]);
#else
		/* TASK389: "apply" is grey until something waits for it */
		CHECK(HasItem(names[i]) && Greyed(names[i]) == !strcmp(names[i], "apply"), "%s is missing on the Mac, or grey", names[i]);
#endif
	}

	Apply();
	main_menu->close(main_menu);

	/* none was moved */
	for (int i = 0; i < 3; i++)
	{
		CHECK(Writes(cvars[i]) == 0, "%s was written", cvars[i]);
	}

	CHECK(!strcmp(Str("r_mode"), "3") && !strcmp(Str("vid_fullscreen"), "1"), "r_mode %s, vid_fullscreen %s",
		Str("r_mode"), Str("vid_fullscreen"));
#ifndef TEST_IOS
	/* the one that was */
	Open("metal", "15");
	Slide("resolution", 1);
	main_menu->draw(main_menu);
	Apply();
	CHECK(Writes("r_mode") > 0, "apply wrote no r_mode");
#endif
}

/* ---- TASK388: ray tracing: the row on the video page, the page and its amounts ---- */

static menuframework_s *rt_menu;

static menucommon_s *
RTItem(const char *name)
{
	for (int i = 0; i < rt_menu->nitems; i++)
	{
		const menucommon_s *c = rt_menu->items[i];

		if (c->name && !strcmp(c->name, name))
		{
			rt_menu->cursor = i;

			return rt_menu->items[i];
		}
	}

	printf("FAIL: no ray tracing item named \"%s\"\n", name);
	failed++;
	exit(1);
}

static int
RTGreyed(const char *name)
{
	return (RTItem(name)->flags & QMF_GRAYED) != 0;
}

/* the item is live with this line, or greyed with this reason */
static void
RTSays(const char *name, int live, const char *text)
{
	const menucommon_s *c = RTItem(name);

	CHECK(live == !(c->flags & QMF_GRAYED) && c->statusbar && !strcmp(c->statusbar, text), "\"%s\": %s, %s; not %s, %s",
		name, (c->flags & QMF_GRAYED) ? "greyed" : "live", c->statusbar ? c->statusbar : "(none)", live ? "live" : "greyed",
		text);
	CheckStatus(name, c->statusbar);
}

/* the choice that the item shows */
static const char *
RTShown(const char *name)
{
	const menulist_s *l = (const menulist_s *)RTItem(name);

	return l->itemnames[l->curvalue];
}

static void
RTStep(const char *name, int dir)
{
	RTItem(name);
	Menu_SlideItem(rt_menu, dir);
}

/* the page behind "ray tracing...", with the settings as they are; Find looks in it and in the video page then */
static menuframework_s *
RTPage(const char *renderer, const char *modes)
{
	Open(renderer, modes);
	menu = main_menu;
	Cursor("ray tracing...");
	Menu_SelectItem(menu);
	return sub_menu = rt_menu = menu;
}

/* "reset ray tracing": "some effects" of an earlier test is no step of the row any more */
static void
RTForget(void)
{
	SetCv("r_rt_available", "1");
	RTPage("metal", "15");
	for (int i = 0; i < 2; i++)
	{
		RTItem(i ? "yes, reset it" : "reset ray tracing");
		Menu_SelectItem(rt_menu);
		rt_menu->draw(rt_menu);
	}
}

/* and one more page, from that one */
static menuframework_s *
RTOpen(const char *name)
{
	menuframework_s *from = rt_menu;

	RTItem(name);
	Menu_SelectItem(from);
	CHECK(menu != from, "\"%s\" opened no page", name);
	return rt_menu = menu;
}

/* the page on Metal, every row of it and of its amounts at its default */
static void
OpenRT(const char *avail)
{
	for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) : VidRules_TuneControl(i - VidRules_RTNum());

		if (c->at != VIDAT_ELSEWHERE)
		{
			SetCv(c->cvar, (c->part == VIDTUNE_PART_DEBUG) ? "0" : c->def);
		}
	}
	SetCv("r_rt_denoiser", "1");
	SetCv("r_rt_available", avail);
	RTPage("metal", "15");
}

static const char *const rt_sw[] = { "shadows", "sun", "ambient occlusion", "water reflections", "gun shadow" };
static const char *const rt_swcv[] = { "r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_gunshadow" };
static const char *const rt_page[] = { "shadows", "sun", "ambient occlusion", "water reflections", "gun shadow", "denoiser",
	"AO rays", "AO size", "reflection source", "accumulate", "amounts...", "reset ray tracing" };
static const char *const rt_amounts[] = { "sun height", "sun direction", "sun floor", "sun scale", "AO range", "AO minimum",
	"reflection amount", "water ripple" };

/* the page has these items, in this order, and no other */
static void
RTHas(const char *const *names, int num)
{
	CHECK(rt_menu->nitems == num, "%s has %d items, not %d", rt_menu->title, rt_menu->nitems, num);
	for (int i = 0; i < num && i < rt_menu->nitems; i++)
	{
		const menucommon_s *c = rt_menu->items[i];

		CHECK(c->name && !strcmp(c->name, names[i]), "%s: item %d is \"%s\", not \"%s\"", rt_menu->title, i, c->name, names[i]);
	}
}

/* switches: a letter for each of the five */
static void
RTSwitches(const char *on)
{
	for (int i = 0; i < 5; i++)
	{
		SetCv(rt_swcv[i], (on[i] == '1') ? "1" : "0");
	}
}

static int
RTHolds(const char *on)
{
	for (int i = 0; i < 5; i++)
	{
		if ((Cvar_VariableValue(rt_swcv[i]) != 0) != (on[i] == '1'))
		{
			printf("  %s is %s, not as in %s\n", rt_swcv[i], Str(rt_swcv[i]), on);
			return 0;
		}
	}
	return 1;
}

/* the four drawings of docs/menus/STRUCTURE.md: the title, and which rows are grey with which reason */
static void
test_ray_tracing_page(void)
{
	static const char *const decided = "all light does this itself";

	/* effects: every row is live */
	OpenRT("1");
	RTSwitches("11110");
	rt_menu->draw(rt_menu);
	RTHas(rt_page, ARRLEN(rt_page));
	CHECK(!strcmp(rt_menu->title, "Ray tracing: effects") && rt_menu->keepview, "title %s", rt_menu->title);
	RTSays("shadows", 1, "the dynamic lights cast shadows");
	RTSays("sun", 1, "sunlight on what the sky can see");
	RTSays("ambient occlusion", 1, "corners and gaps are darker");
	RTSays("water reflections", 1, "the water mirrors the room");
	RTSays("gun shadow", 1, "your weapon casts traced shadows");
	RTSays("denoiser", 1, "cleans the grain of the traced light");
	RTSays("AO rays", 1, "2 rays: less grain, more GPU time");
	RTSays("AO size", 1, "full: sharper, more GPU time");
	RTSays("reflection source", 1, "map surfaces costs more GPU time");
	RTSays("accumulate", 1, "blends the last frames' rays; 0 off");
	RTSays("amounts...", 1, "sun, shade and water, in numbers");
	RTSays("reset ray tracing", 1, "these rows and the amounts; asks first");

	/* some effects: a row waits for its own switch alone */
	RTStep("ambient occlusion", -1);
	CHECK(RTHolds("11010") && !strcmp(rt_menu->title, "Ray tracing: some effects"), "title %s", rt_menu->title);
	RTSays("AO rays", 0, "turn on ambient occlusion first");
	RTSays("AO size", 0, "turn on ambient occlusion first");
	RTSays("reflection source", 1, "map surfaces costs more GPU time");
	RTStep("water reflections", -1);
	RTSays("reflection source", 0, "turn on water reflections first");
	RTSays("accumulate", 1, "blends the last frames' rays; 0 off");

	/* off */
	RTStep("shadows", -1);
	RTStep("sun", -1);
	CHECK(!strcmp(rt_menu->title, "Ray tracing: off"), "title %s", rt_menu->title);
	RTSays("denoiser", 0, "ray tracing is off");
	RTSays("accumulate", 0, "turn on shadows, sun, AO or water first");
	for (int i = 0; i < 5; i++)
	{
		CHECK(!RTGreyed(rt_sw[i]) && !strcmp(RTShown(rt_sw[i]), "off"), "%s with everything off", rt_sw[i]);
	}
	RTStep("gun shadow", 1);
	CHECK(RTHolds("00001") && !strcmp(rt_menu->title, "Ray tracing: some effects"), "the gun shadow alone: %s", rt_menu->title);

	/* all light: it decides the four, and what belongs to the three that it leaves off */
	SetCv("r_presentation", "3");
	RTSwitches("11100");
	RTPage("metal", "15");
	CHECK(!strcmp(rt_menu->title, "Ray tracing: all light"), "title %s", rt_menu->title);
	for (int i = 0; i < 4; i++)
	{
		RTSays(rt_sw[i], 0, decided);
		CHECK(!strcmp(RTShown(rt_sw[i]), (i == 3) ? "on" : "off"), "%s under all light shows %s", rt_sw[i], RTShown(rt_sw[i]));
		RTStep(rt_sw[i], 1);
		RTStep(rt_sw[i], -1);
	}
	CHECK(RTHolds("11100"), "a grey switch was written");
	RTSays("AO rays", 0, decided);
	RTSays("AO size", 0, decided);
	RTSays("gun shadow", 1, "your weapon casts traced shadows");
	RTSays("denoiser", 1, "cleans the grain of the traced light");
	RTSays("reflection source", 1, "map surfaces costs more GPU time");
	RTSays("accumulate", 1, "blends the last frames' rays; 0 off");
	RTOpen("amounts...");
	for (int i = 0; i < 6; i++)
	{
		RTSays(rt_amounts[i], 0, decided);
	}
	CHECK(!RTGreyed("reflection amount") && !RTGreyed("water ripple"), "the water's amounts are grey under all light");

	/* Retro, set at the console: the page says it, and nothing of it traces */
	SetCv("r_presentation", "2");
	RTPage("metal", "15");
	CHECK(!strcmp(rt_menu->title, "Ray tracing: Retro"), "title %s", rt_menu->title);
	for (int i = 0; i < 5; i++)
	{
		RTSays(rt_sw[i], 0, "Retro does this itself");
		CHECK(!strcmp(RTShown(rt_sw[i]), "off"), "%s under Retro shows %s", rt_sw[i], RTShown(rt_sw[i]));
	}
	RTSays("accumulate", 0, "Retro does this itself");
	RTSays("denoiser", 0, "Retro does this itself");
	SetCv("r_presentation", "0");
}

/* the lists and sliders of the page, each as the renderer reads its cvar; what is out of a list is shown as the step that
   the renderer takes it for, and is written only when the player moves it */
static void
test_ray_tracing_values(void)
{
	OpenRT("1");
	RTSwitches("11110");
	SetCv("r_rt_water_hits", "0.5");
	SetCv("r_rt_ao_scale", "0.5");
	SetCv("r_rt_ao_rays", "2");
	RTPage("metal", "15");
	CHECK(!strcmp(RTShown("reflection source"), "picture only"), "0.5 shows %s", RTShown("reflection source"));
	CHECK(!strcmp(RTShown("AO size"), "1/2") && !strcmp(RTShown("AO rays"), "2 rays"), "%s, %s", RTShown("AO size"),
		RTShown("AO rays"));
	rt_menu->draw(rt_menu);
	rt_menu->close(rt_menu);
	CHECK(!Writes("r_rt_water_hits") && !Writes("r_rt_ao_scale") && !Writes("r_rt_ao_rays"), "opening the page wrote one");
	RTStep("reflection source", 1);
	CHECK(!strcmp(Str("r_rt_water_hits"), "1") && !strcmp(RTShown("reflection source"), "map surfaces"), "%s, %s",
		Str("r_rt_water_hits"), RTShown("reflection source"));
	RTStep("AO size", 1);
	CHECK(!strcmp(Str("r_rt_ao_scale"), "0.333333"), "r_rt_ao_scale %s", Str("r_rt_ao_scale"));
	RTStep("AO size", -1);
	RTStep("AO size", -1);
	CHECK(!strcmp(Str("r_rt_ao_scale"), "1"), "r_rt_ao_scale %s", Str("r_rt_ao_scale"));
	RTStep("AO rays", -1);
	CHECK(!strcmp(Str("r_rt_ao_rays"), "1"), "r_rt_ao_rays %s", Str("r_rt_ao_rays"));

	/* TASK59 slice 2b: the accumulation reaches the renderer's maximum, 0.98, and stops there */
	CHECK(RTItem("accumulate")->type == MTYPE_SLIDER, "accumulate is not a slider");
	SetCv("r_rt_temporal", "0.96");
	RTStep("accumulate", 1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_temporal") - 0.98f) < 0.001f, "from 0.96: %s", Str("r_rt_temporal"));
	RTStep("accumulate", 1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_temporal") - 0.98f) < 0.001f, "past its top: %s", Str("r_rt_temporal"));

	/* the denoiser: what waits for it says so (TASK260) */
	RTStep("denoiser", -1);
	CHECK(!strcmp(Str("r_rt_denoiser"), "0") && !strcmp(RTShown("denoiser"), "off"), "r_rt_denoiser %s", Str("r_rt_denoiser"));
	RTSays("accumulate", 0, "off: the denoiser is off");
	RTStep("denoiser", 1);
	RTStep("denoiser", 1);
	CHECK(!strcmp(Str("r_rt_denoiser"), "2") && !strcmp(RTShown("denoiser"), "MetalFX"), "r_rt_denoiser %s", Str("r_rt_denoiser"));
	RTSays("accumulate", 0, "off: the denoiser is MetalFX");

	/* a GPU without the denoised scaler: "off" and "bilateral" are still the player's; the third is shown, with its reason,
	   while the cursor is on it, and never written; one that was saved runs as bilateral, and shows so */
	RTPage("metal", "7");
	CHECK(!strcmp(RTShown("denoiser"), "bilateral"), "a saved 2 without the scaler shows %s", RTShown("denoiser"));
	RTStep("denoiser", -1);
	CHECK(!strcmp(Str("r_rt_denoiser"), "0"), "off without the denoised scaler: %s", Str("r_rt_denoiser"));
	RTStep("denoiser", 1);
	RTStep("denoiser", 1);
	rt_menu->draw(rt_menu);
	CHECK(!strcmp(Str("r_rt_denoiser"), "1") && !strcmp(RTShown("denoiser"), "MetalFX (n/a)"), "r_rt_denoiser %s, shows %s",
		Str("r_rt_denoiser"), RTShown("denoiser"));
	RTSays("denoiser", 1, "needs the MetalFX denoised scaler");
	RTItem("sun");
	rt_menu->draw(rt_menu);
	CHECK(!strcmp(RTShown("denoiser"), "bilateral"), "the cursor left it, and it shows %s", RTShown("denoiser"));

	/* the A/B side reads an effect off over the player's switch: the rows of that effect say whose it was */
	SetCv("r_rt_ab", "x|r_rt_ao=0;");
	rt_menu->draw(rt_menu);
	RTSays("AO size", 0, "off: set by the A/B side (r_rt_ab)");
	SetCv("r_rt_ab", "x|r_rt_water=0;");
	rt_menu->draw(rt_menu);
	RTSays("reflection source", 0, "off in B of the A/B comparison");
	RTSwitches("00010");
	rt_menu->draw(rt_menu);
	RTSays("accumulate", 0, "off in B of the A/B comparison");
	/* and on, over the player's 0: live */
	SetCv("r_rt_ab", "x|r_rt_ao=1;");
	rt_menu->draw(rt_menu);
	CHECK(!RTGreyed("AO size") && !RTGreyed("AO rays"), "AO rows greyed under B r_rt_ao=1");
	SetCv("r_rt_ab", "");
	SetCv("r_rt_denoiser", "1");
	RTSwitches("00000");
}

/* "amounts...": eight sliders, two of them the numbers of one cvar; those of an effect that is off wait for its switch */
static void
test_ray_tracing_amounts(void)
{
	OpenRT("1");
	RTOpen("amounts...");
	RTHas(rt_amounts, ARRLEN(rt_amounts));
	CHECK(!strcmp(rt_menu->title, "Ray tracing: amounts") && rt_menu->keepview, "title %s", rt_menu->title);
	for (int i = 0; i < (int)ARRLEN(rt_amounts); i++)
	{
		CHECK(RTItem(rt_amounts[i])->type == MTYPE_SLIDER, "%s is no slider", rt_amounts[i]);
		RTSays(rt_amounts[i], 0, (i < 4) ? "turn on sun first" : (i < 6) ? "turn on ambient occlusion first" :
			"turn on water reflections first");
		RTStep(rt_amounts[i], 1);
	}
	CHECK(!Writes("r_rt_sun_angles") && !Writes("r_rt_sunfloor") && !Writes("r_rt_ao_range") && !Writes("r_rt_water_normal"),
		"a grey slider wrote");
	RTSwitches("11110");
	rt_menu->draw(rt_menu);
	RTSays("sun height", 1, "0 on the horizon, 90 overhead");
	RTSays("sun direction", 1, "degrees round the map");
	RTSays("sun floor", 1, "the sun adds light only below this");
	RTSays("sun scale", 1, "how strong the sunlight is");
	RTSays("AO range", 1, "how far a corner darkens, in map units");
	RTSays("AO minimum", 1, "how dark a corner may get");
	RTSays("reflection amount", 1, "how much the water mirrors");
	RTSays("water ripple", 1, "how much waves bend the mirror");

	/* one number of a pair, the other kept; each stops at its end */
	RTStep("sun height", 1);
	CHECK(!strcmp(Str("r_rt_sun_angles"), "60 45"), "sun height wrote %s", Str("r_rt_sun_angles"));
	RTStep("sun direction", -1);
	CHECK(!strcmp(Str("r_rt_sun_angles"), "60 40"), "sun direction wrote %s", Str("r_rt_sun_angles"));
	SetCv("r_rt_sun_angles", "90 355");
	RTStep("sun height", 1);
	RTStep("sun direction", 1);
	CHECK(!strcmp(Str("r_rt_sun_angles"), "90 355"), "past their ends: %s", Str("r_rt_sun_angles"));
	RTStep("sun floor", 1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_sunfloor") - 0.55f) < 0.001f, "sun floor wrote %s", Str("r_rt_sunfloor"));
	RTStep("water ripple", -1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_water_normal") - 0.06f) < 0.001f, "water ripple wrote %s", Str("r_rt_water_normal"));

	/* a tap on the slider's line, right and left of its mark */
	{
		const menucommon_s *c = RTItem("sun direction");

		SetCv("r_rt_sun_angles", "55 180");
		Menu_PointerPress(rt_menu, rt_menu->x + c->x + 16 + 70, rt_menu->y + c->y + 4);
		CHECK(!strcmp(Str("r_rt_sun_angles"), "55 185"), "a tap right of the mark: %s", Str("r_rt_sun_angles"));
		Menu_PointerPress(rt_menu, rt_menu->x + c->x + 16 + 10, rt_menu->y + c->y + 4);
		CHECK(!strcmp(Str("r_rt_sun_angles"), "55 180"), "a tap left of it: %s", Str("r_rt_sun_angles"));
	}
	RTSwitches("00000");
}

/* "reset ray tracing" asks once, names what goes, and then every row of the page and of its amounts is at its default; the
   cursor off the row, or the page closed, takes the question back */
static void
test_ray_tracing_reset(void)
{
	OpenRT("1");
	RTSwitches("01101");
	SetCv("r_rt_sunfloor", "0.9");
	SetCv("r_rt_sun_angles", "10 20");
	SetCv("r_rt_ao_rays", "1");
	SetCv("r_rt_denoiser", "0");
	SetCv("r_rt_flatlight", "0.5");	/* the tuning page's */
	SetCv("r_metalfx", "2");
	rt_menu->draw(rt_menu);
	RTItem("reset ray tracing");
	Menu_SelectItem(rt_menu);
	rt_menu->draw(rt_menu);
	CHECK(RTHolds("01101") && !strcmp(Str("r_rt_sunfloor"), "0.9"), "the first select wrote");
	RTSays("yes, reset it", 1, "again: every row here and the amounts");
	RTItem("sun");
	rt_menu->draw(rt_menu);
	RTItem("reset ray tracing");
	Menu_SelectItem(rt_menu);
	rt_menu->draw(rt_menu);
	RTPage("metal", "15");	/* closed and opened again */
	RTItem("reset ray tracing");
	Menu_SelectItem(rt_menu);
	CHECK(RTHolds("01101"), "a question that was taken back was answered");
	RTItem("yes, reset it");
	Menu_SelectItem(rt_menu);
	for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) : VidRules_TuneControl(i - VidRules_RTNum());

		if (c->at >= VIDAT_RT && c->at < VIDAT_ADVANCED)
		{
			CHECK(!strcmp(Str(c->cvar), c->def), "%s is %s after the reset, not %s", c->cvar, Str(c->cvar), c->def);
		}
	}
	CHECK(!strcmp(Str("r_rt_denoiser"), "1") && !strcmp(Str("r_rt_flatlight"), "0.5") && !strcmp(Str("r_metalfx"), "2"),
		"denoiser %s, flat light %s, r_metalfx %s", Str("r_rt_denoiser"), Str("r_rt_flatlight"), Str("r_metalfx"));
	CHECK(!strcmp(rt_menu->title, "Ray tracing: off"), "title %s", rt_menu->title);
	RTItem("reset ray tracing");
	SetCv("r_rt_flatlight", "0");
	SetCv("r_metalfx", "0");
}

/* the row on the video page: what it shows, what it writes, and what each line says */
static void
test_ray_tracing_row(void)
{
	static const struct { const char *pres, *on, *shows; } states[] = {
		{ "0", "00000", "off" }, { "0", "11110", "effects" }, { "0", "11111", "some effects" }, { "0", "01000", "some effects" },
		{ "0", "00001", "some effects" }, { "1", "00000", "effects" }, { "1", "00001", "some effects" }, { "2", "11110", "Retro" },
		{ "3", "00000", "all light" }, { "7", "11110", "effects" }, { "nan", "00000", "off" },
	};
	menulist_s *l;
	int wrote, mix = 0;	/* mix: the row has said "some effects", which stays in the list */

	/* 1: every state by its name, on Metal */
	SetCv("r_rt_available", "1");
	for (int i = 0; i < (int)ARRLEN(states); i++)
	{
		SetCv("r_presentation", states[i].pres);
		RTSwitches(states[i].on);
		Open("metal", "15");
		menu = main_menu;
		CHECK(!Greyed("ray tracing...") && !strcmp(Shown("ray tracing..."), states[i].shows), "r_presentation %s, %s: %s, not %s",
			states[i].pres, states[i].on, Shown("ray tracing..."), states[i].shows);
		mix |= !strcmp(states[i].shows, "some effects");
		CHECK(NumChoices(List("ray tracing...")) == 4 + mix, "%s: %d choices", states[i].shows,
			NumChoices(List("ray tracing...")));
		main_menu->close(main_menu);
		CHECK(!Writes("r_presentation") && !Writes("r_rt_sun"), "%s: opening the page wrote", states[i].shows);
	}

	/* 2: a step writes the five switches, at once and with no restart; "all light" waits for the page to be left */
	SetCv("r_presentation", "0");
	RTSwitches("01001");
	Open("metal", "15");
	menu = main_menu;
	restarts = 0;
	CHECK(!strcmp(Item("ray tracing...")->statusbar, "set one by one on its page"), "some effects: %s",
		Item("ray tracing...")->statusbar);
	Slide("ray tracing...", 1);
	CHECK(RTHolds("11110") && !strcmp(Shown("ray tracing..."), "effects"), "a step from some effects: %s",
		Shown("ray tracing..."));
	CHECK(!strcmp(Item("ray tracing...")->statusbar, "shadows, sun, dark corners and water"), "effects: %s",
		Item("ray tracing...")->statusbar);
	/* the player's own switches are a step of the list from then on, and "all light" keeps them */
	Slide("ray tracing...", -1);
	CHECK(RTHolds("01001") && !strcmp(Shown("ray tracing..."), "some effects") && NumChoices(List("ray tracing...")) == 5,
		"back to some effects: %s", Shown("ray tracing..."));
	Slide("ray tracing...", -1);
	CHECK(RTHolds("00000") && !strcmp(Shown("ray tracing..."), "off") && !strcmp(Item("ray tracing...")->statusbar,
		"the light of 1997"), "off: %s", Item("ray tracing...")->statusbar);
	main_menu->close(main_menu);
	CHECK(!restarts, "off and effects asked for %d restarts", restarts);
	for (int i = 0; i < 3; i++)
	{
		Slide("ray tracing...", 1);
	}
	CHECK(!strcmp(Str("r_presentation"), "3") && RTHolds("01001") && !restarts && !strcmp(Item("ray tracing...")->statusbar,
		"the renderer restarts when you leave"), "all light: r_presentation %s, %d restarts, %s", Str("r_presentation"), restarts,
		Item("ray tracing...")->statusbar);
	/* a restart ends a run of the upscaler, and the row says so for as long as one is on */
	run_on = 1;
	Cursor("ray tracing...");
	main_menu->draw(main_menu);
	CHECK(!strcmp(line_drawn, "leaving restarts and ends the run"), "all light in a run: %s", line_drawn);
	run_on = 0;
	main_menu->draw(main_menu);
	CHECK(!strcmp(Item("ray tracing...")->statusbar, "the renderer restarts when you leave"), "and after it: %s",
		Item("ray tracing...")->statusbar);
	CHECK(!Slide("ray tracing...", 1), "a step past the last choice");
	main_menu->close(main_menu);
	CHECK(restarts == 1, "all light asked for %d restarts", restarts);
	VID_MenuRestarted();
	main_menu->draw(main_menu);
	CHECK(!strcmp(Item("ray tracing...")->statusbar, "traced light in place of the light maps"), "once it runs: %s",
		Item("ray tracing...")->statusbar);

	/* the way back from an "all light" that runs waits for the restart as well, whatever it is to */
	for (int i = 0; i < 3; i++)
	{
		static const char *const back[] = { "effects", "some effects", "off" };

		Slide("ray tracing...", -1);
		CHECK(!strcmp(Shown("ray tracing..."), back[i]) && !strcmp(Str("r_presentation"), "0") && restarts == 1 &&
			!strcmp(Item("ray tracing...")->statusbar, "the renderer restarts when you leave"),
			"back from all light: %s, r_presentation %s, %d restarts, %s", Shown("ray tracing..."), Str("r_presentation"),
			restarts, Item("ray tracing...")->statusbar);
	}
	main_menu->close(main_menu);
	CHECK(restarts == 2, "the way back from all light: %d restarts", restarts);
	VID_MenuRestarted();

	/* "reset ray tracing" forgets them */
	RTForget();

	/* 3: Retro (TASK186) is the step before "off": it waits for the restart, says so, and leaves the player's switches */
	SetCv("r_presentation", "0");
	RTSwitches("11110");
	Open("metal", "15");
	menu = main_menu;
	restarts = 0;
	Slide("ray tracing...", -1);
	Slide("ray tracing...", -1);
	CHECK(!strcmp(Str("r_presentation"), "2") && RTHolds("11110") && !strcmp(Shown("ray tracing..."), "Retro") && !restarts &&
		!strcmp(Item("ray tracing...")->statusbar, "the renderer restarts when you leave"), "Retro: r_presentation %s, %s, %s",
		Str("r_presentation"), Shown("ray tracing..."), Item("ray tracing...")->statusbar);
	CHECK(!Slide("ray tracing...", -1), "a step before the first choice");
	CHECK(Greyed("HDR...") && Greyed("MetalFX..."), "HDR or MetalFX is live under Retro: %s, %s", Item("HDR...")->statusbar,
		Item("MetalFX...")->statusbar);
	main_menu->close(main_menu);
	CHECK(restarts == 1, "Retro asked for %d restarts", restarts);
	VID_MenuRestarted();
	main_menu->draw(main_menu);
	CHECK(!strcmp(Item("ray tracing...")->statusbar, "the game as a 3dfx card of 1999 drew it"), "once Retro runs: %s",
		Item("ray tracing...")->statusbar);
	Slide("ray tracing...", 1);
	CHECK(!strcmp(Str("r_presentation"), "0") && RTHolds("00000") && NumChoices(List("ray tracing...")) == 4 && !strcmp(
		Item("ray tracing...")->statusbar, "the renderer restarts when you leave"), "from Retro: %s, %s", Str("r_presentation"),
		Item("ray tracing...")->statusbar);
	main_menu->close(main_menu);
	VID_MenuRestarted();

	/* 4: a GPU without the temporal scaler: "all light" is there with its reason, and is never written; a frame later it is
	   still shown, and with the cursor off the row what is in force again. No mask yet marks nothing */
	RTSwitches("11110");
	SetCv("r_presentation", "0");
	Open("metal", "3");
	menu = main_menu;
	l = List("ray tracing...");
	CHECK(!strcmp(l->itemnames[3], "all light (n/a)"), "the fourth choice is %s", l->itemnames[3]);
	Slide("ray tracing...", 1);
	main_menu->draw(main_menu);
	CHECK(!strcmp(Shown("ray tracing..."), "all light (n/a)") && !strcmp(Item("ray tracing...")->statusbar,
		"needs the MetalFX temporal scaler") && !Writes("r_presentation") && !Writes("r_rt_sun"), "%s, %s, r_presentation %s",
		Shown("ray tracing..."), Item("ray tracing...")->statusbar, Str("r_presentation"));
	Cursor("brightness");
	main_menu->draw(main_menu);
	CHECK(!strcmp(l->itemnames[l->curvalue], "effects"), "the cursor left it, and it shows %s", l->itemnames[l->curvalue]);
	Open("metal", "");
	menu = main_menu;
	CHECK(!strcmp(List("ray tracing...")->itemnames[3], "all light"), "with no mask yet: %s", List("ray tracing...")->itemnames[3]);

	/* 5: no ray tracing on the device: Retro and "off" can be chosen, what needs rays is there with its reason and is never
	   written, a mix of the player's too, and the page can still be looked at */
	SetCv("r_rt_available", "0");
	Open("metal", "15");
	menu = main_menu;
	l = List("ray tracing...");
	CHECK(!Greyed("ray tracing...") && !strcmp(Shown("ray tracing..."), "off") && NumChoices(l) == 4 &&
		!strcmp(l->itemnames[0], "Retro") && !strcmp(l->itemnames[2], "effects (n/a)") && !strcmp(l->itemnames[3],
		"all light (n/a)"), "without rays: %s, %s", Shown("ray tracing..."), Item("ray tracing...")->statusbar);
	for (int i = 0; i < 2; i++)
	{
		Slide("ray tracing...", 1);
		main_menu->draw(main_menu);
		CHECK(!strcmp(Item("ray tracing...")->statusbar, "this device traces no rays") && !Writes("r_rt_sun") &&
			!Writes("r_presentation"), "without rays, step %d: %s, %s", i, Shown("ray tracing..."),
			Item("ray tracing...")->statusbar);
	}
	Cursor("brightness");
	main_menu->draw(main_menu);
	Slide("ray tracing...", -1);
	CHECK(!strcmp(Str("r_presentation"), "2") && RTHolds("11110") && !strcmp(Shown("ray tracing..."), "Retro"),
		"Retro without rays: %s, %s", Str("r_presentation"), Shown("ray tracing..."));
	Slide("ray tracing...", 1);
	CHECK(!strcmp(Str("r_presentation"), "0") && !strcmp(Shown("ray tracing..."), "off"), "and back: %s", Str("r_presentation"));
	RTForget();	/* it turns ray tracing on */
	SetCv("r_rt_available", "0");
	RTSwitches("01001");
	Open("metal", "15");
	menu = main_menu;
	l = List("ray tracing...");
	CHECK(NumChoices(l) == 5 && !strcmp(l->itemnames[2], "some effects (n/a)"), "a mix without rays: %s", l->itemnames[2]);
	wrote = Writes("r_rt_sun") + Writes("r_presentation");
	Slide("ray tracing...", 1);
	CHECK(RTHolds("01001") && Writes("r_rt_sun") + Writes("r_presentation") == wrote, "a mix without rays was written");
	Menu_SelectItem(menu);
	CHECK(menu != main_menu && !strcmp(menu->title, "Ray tracing: off"), "its page does not open");

	/* 6: another renderer: grey, and no page */
	SetCv("r_rt_available", "1");
	Open("mylib", "15");
	menu = main_menu;
	CHECK(Greyed("ray tracing...") && (Item("ray tracing...")->flags & QMF_SHUT) && !strcmp(Shown("ray tracing..."), "n/a") &&
		!strcmp(Item("ray tracing...")->statusbar, "needs the Metal renderer"), "mylib: %s", Item("ray tracing...")->statusbar);
	Cursor("ray tracing...");
	Menu_SelectItem(menu);
	CHECK(menu == main_menu, "its page opens under mylib");
	RTSwitches("00000");
}

/* the row, the page and the amounts on each platform, on a device that traces rays and on one that does not: each item is
   there, and is live, or grey with its reason; "all light" and the MetalFX denoiser are not in the lists of a platform that
   never has the temporal scaler */
static void
test_ray_tracing_on_every_platform(void)
{
	const vidplat_t was = VidRules_Platform();

	for (int p = 0; p < VIDPLAT_COUNT; p++)
	{
		VidRules_SetPlatform((vidplat_t)p);
		for (int avail = 0; avail < 2; avail++)
		{
			const int temporal = VidRules_Has(PLATITEM_TEMPORAL);
			const char *modes = temporal ? "15" : "3";

			OpenRT(avail ? "1" : "0");
			RTSwitches("11110");
			RTPage("metal", modes);
			menu = main_menu;
			CHECK(!Greyed("ray tracing...") && NumChoices(List("ray tracing...")) == 3 + temporal, "platform %d, rays %d: "
				"grey %d, %d choices", p, avail, Greyed("ray tracing..."), NumChoices(List("ray tracing...")));
			menu = rt_menu;
			RTHas(rt_page, ARRLEN(rt_page));
			CHECK(NumChoices((menulist_s *)RTItem("denoiser")) == 2 + temporal, "platform %d: the denoiser has %d choices", p,
				NumChoices((menulist_s *)RTItem("denoiser")));
			for (int i = 0; i < (int)ARRLEN(rt_page); i++)
			{
				const menucommon_s *c = RTItem(rt_page[i]);

				CHECK(c->statusbar && c->statusbar[0] && strlen(c->statusbar) <= 40, "%s has no line", c->name);
				if (!avail)
				{
					const float at = (c->type == MTYPE_SPINCONTROL) ? ((const menulist_s *)c)->curvalue : 0;

					RTSays(rt_page[i], 0, "this device traces no rays");
					CHECK(!Menu_SlideItem(rt_menu, 1) && !Menu_SlideItem(rt_menu, -1) && !Menu_SelectItem(rt_menu) &&
						(c->type != MTYPE_SPINCONTROL || ((const menulist_s *)c)->curvalue == at) && RTHolds("11110") &&
						menu == rt_menu, "%s was changed, or opened a page, while greyed", c->name);
				}
				else
				{
					CHECK(!(c->flags & QMF_GRAYED), "platform %d: %s is grey, %s", p, c->name, c->statusbar);
				}
			}
			if (avail)
			{
				RTOpen("amounts...");
				RTHas(rt_amounts, ARRLEN(rt_amounts));
			}
		}
		/* a value of another platform's configuration is shown by its name */
		if (!VidRules_Has(PLATITEM_TEMPORAL))
		{
			SetCv("r_presentation", "3");
			Open("metal", "3");
			menu = main_menu;
			CHECK(!strcmp(Shown("ray tracing..."), "all light"), "platform %d: r_presentation 3 shows %s", p, Shown("ray tracing..."));
			SetCv("r_presentation", "0");
		}
	}
	VidRules_SetPlatform(was);
	RTSwitches("00000");
}

/* "Video: advanced", opened as a player does; RTItem and the like act on it */
static menuframework_s *
AdvPage(const char *renderer, const char *modes)
{
	Open(renderer, modes);
	menu = main_menu;
	Cursor("advanced...");
	Menu_SelectItem(menu);
	CHECK(menu != main_menu, "\"advanced...\" opened no page");
	return sub_menu = rt_menu = menu;
}

/* TASK195, TASK391: the rows of "Video: advanced" on each platform: one debug view at a time, flat light, and the A/B side
   and the sets, whose rows queue their commands */
static void
test_advanced_page(void)
{
	static const char *const items[] = { "performance info", "color intensity", "overbrights", "minimum light", "color light",
		"debug view", "flat light", "showing A", "B is the default", "set name", "save set", "load set", "set as B",
		"optimizer..." };
	static const char *const no_hdr[] = { "performance info", "color intensity", "overbrights", "minimum light", "color light",
		"color space", "debug view", "flat light", "showing A", "B is the default", "set name", "save set", "load set",
		"set as B", "optimizer..." };
	const vidplat_t was = VidRules_Platform();
	menuframework_s *tm;

	for (int v = 1; v < VidRules_NumDebugViews(); v++)
	{
		SetCv(VidRules_DebugView(v), "0");
	}
	SetCv("r_rt_ab", "");
	for (int p = 0; p < VIDPLAT_COUNT; p++)
	{
		VidRules_SetPlatform((vidplat_t)p);
		for (int avail = 0; avail < 2; avail++)
		{
			SetCv("r_rt_available", avail ? "1" : "0");
			AdvPage("metal", "15");
			if (VidRules_Has(PLATITEM_HDR))
			{
				RTHas(items, ARRLEN(items));
			}
			else
			{
				RTHas(no_hdr, ARRLEN(no_hdr));
			}
			RTSays("flat light", avail, avail ? "grey in place of the lightmaps" : "this device traces no rays");
			RTSays("debug view", avail, avail ? "one effect alone, while it is on" : "this device traces no rays");
			RTSays("showing A", 1, "your settings; Enter flips to B");
			RTSays("performance info", 1, "frame rate and times on the screen");
			RTStep("performance info", 1);
			RTSays("performance info", 1, "frame rate and times on the screen");
			RTStep("performance info", -1);
			RTSays("save set", 0, "the name is empty");
			RTSays("optimizer...", 1, "finds settings that hold a frame rate");
		}
	}
	VidRules_SetPlatform(was);
	OpenRT("1");
	CHECK(rt_menu->keepview, "the page of ray tracing dims the view");
	tm = AdvPage("metal", "15");
	restarts = 0;
	tm->close(tm);
	CHECK(!restarts, "left with nothing changed, %d restarts", restarts);

	CHECK(NumChoices((menulist_s *)RTItem("debug view")) == VidRules_NumDebugViews(), "debug views: %d",
		NumChoices((menulist_s *)RTItem("debug view")));
	RTStep("debug view", 1);
	CHECK(Cvar_VariableValue("r_rt_shadows_show") == 1, "debug view 1 is not the shadows");
	RTStep("debug view", 1);
	CHECK(Cvar_VariableValue("r_rt_shadows_show") == 0 && Cvar_VariableValue("r_rt_sun_show") == 1,
		"debug view 2: shadows %g, sun %g", Cvar_VariableValue("r_rt_shadows_show"),
		Cvar_VariableValue("r_rt_sun_show"));
	RTStep("debug view", -1);
	RTStep("debug view", -1);
	RTStep("flat light", 1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_flatlight") - 0.05f) < 0.001f, "flat light wrote %s", Str("r_rt_flatlight"));
	SetCv("r_rt_flatlight", "0");

	/* A/B and the sets queue their commands; a bad name queues nothing */
	RTItem("showing A");
	Menu_SelectItem(tm);
	CHECK(!strcmp(cbuf_last, "rt_ab\n"), "A/B queued %s", cbuf_last);
	SetCv("r_rt_ab", "B: stock|r_rt_ao=0;");
	tm->draw(tm);
	RTSays("showing B", 1, "B, all at the default; Enter flips to A");
	/* TASK384: ten letters of a set's name, so that two of them are told apart */
	SetCv("r_rt_ab", "B: preset night1|r_rt_ao=0;");
	tm->draw(tm);
	RTSays("showing night1", 1, "B, a saved set; Enter flips to A");
	SetCv("r_rt_ab", "B: preset abcdefghijklmnop|r_rt_ao=0;");
	tm->draw(tm);
	RTItem("showing abcdefghij");
	RTItem("B is the default");
	Menu_SelectItem(tm);
	CHECK(!strcmp(cbuf_last, "rt_ab stock\n"), "B is the default queued %s", cbuf_last);
	snprintf(((menufield_s *)RTItem("set name"))->buffer, 80, "%s", "x;quit");
	tm->draw(tm);
	cbuf_last[0] = '\0';
	RTItem("save set");
	Menu_SelectItem(tm);
	CHECK(RTGreyed("save set") && !cbuf_last[0], "a bad name queued %s", cbuf_last);
	snprintf(((menufield_s *)RTItem("set name"))->buffer, 80, "%s", "mine");
	tm->draw(tm);
	RTItem("save set");
	Menu_SelectItem(tm);
	CHECK(!strcmp(cbuf_last, "rt_preset save mine\n"), "save queued %s", cbuf_last);
	/* the page is built anew by a choice and by the renderer's start: the name stays */
	RTStep("color light", 1);
	VID_MenuInit();
	tm->draw(tm);
	RTItem("load set");
	Menu_SelectItem(tm);
	CHECK(!strcmp(cbuf_last, "rt_preset load mine\n"), "load queued %s", cbuf_last);
	RTItem("set as B");
	Menu_SelectItem(tm);
	CHECK(!strcmp(cbuf_last, "rt_preset ab mine\n"), "set as B queued %s", cbuf_last);
	((menufield_s *)RTItem("set name"))->buffer[0] = '\0';
	RTStep("color light", -1);
	SetCv("r_rt_ab", "");

	/* off Metal every row is shown, greyed */
	Open("mylib", "7");
	tm->draw(tm);
	RTSays("flat light", 0, "needs the Metal renderer");
	RTSays("debug view", 0, "needs the Metal renderer");
}

/* TASK190 slice 3: under Ray traced the main menu's scaler is the mode's: the temporal scaler where the GPU has it,
   else off with its reason; the scale stays the user's while a scaler runs, and Apply writes no r_metalfx */
static void
test_metalfx_under_rtprimary(void)
{
	SetCv("r_presentation", "3");
	SetCv("r_rt_available", "1");
	SetCv("r_metalfx", "0");
	SetCv("r_metalfx_scale", "0.5");
	Open("metal", "7");
	menu = main_menu;
	CHECK(Greyed("scaler") && Item("scaler")->statusbar &&
		!strcmp(Item("scaler")->statusbar, "all light uses temporal") &&
		!strcmp(Shown("scaler"), "temporal") && !Greyed("3D resolution"),
		"the MetalFX items under Ray traced: scaler greyed %d shows %d (%s), scale greyed %d", Greyed("scaler"),
		((menulist_s *)Item("scaler"))->curvalue, Item("scaler")->statusbar, Greyed("3D resolution"));
	{
		const int w = Writes("r_metalfx");

		Apply();
		CHECK(Writes("r_metalfx") == w && !strcmp(Str("r_metalfx"), "0"), "Apply wrote r_metalfx under Ray traced: %s",
			Str("r_metalfx"));
	}

	/* round 2 (N2): the water's debug view, which the mode draws unscaled, turns its scaler off; AO's is not drawn */
	SetCv("r_rt_water_show", "1");
	Open("metal", "7");
	menu = main_menu;
	CHECK(Greyed("scaler") && Item("scaler")->statusbar &&
		!strcmp(Item("scaler")->statusbar, "off: the debug view is drawn unscaled") &&
		!strcmp(Shown("scaler"), "off"),
		"the scaler under Ray traced with the water's debug view: greyed %d shows %d (%s)", Greyed("scaler"),
		((menulist_s *)Item("scaler"))->curvalue, Item("scaler")->statusbar);
	SetCv("r_rt_water_show", "0");
	SetCv("r_rt_ao_show", "1");
	Open("metal", "7");
	menu = main_menu;
	CHECK(Greyed("scaler") && !strcmp(Shown("scaler"), "temporal"),
		"the scaler under Ray traced with AO's debug view: greyed %d shows %d", Greyed("scaler"),
		((menulist_s *)Item("scaler"))->curvalue);
	SetCv("r_rt_ao_show", "0");

	/* no temporal scaler on the GPU (modes 3: off and spatial): the row reads off, with the reason */
	Open("metal", "3");
	menu = main_menu;
	CHECK(Greyed("scaler") && Item("scaler")->statusbar &&
		!strcmp(Item("scaler")->statusbar, "off: no temporal scaler on this GPU") &&
		!strcmp(Shown("scaler"), "off") && Greyed("3D resolution"),
		"the MetalFX items under Ray traced without the temporal scaler: scaler greyed %d shows %d (%s), scale greyed %d",
		Greyed("scaler"), ((menulist_s *)Item("scaler"))->curvalue, Item("scaler")->statusbar,
		Greyed("3D resolution"));

	/* at a scale of 1 the view is not scaled down: the mode runs no scaler of its own, and the item is the user's */
	SetCv("r_metalfx_scale", "1");
	Open("metal", "7");
	menu = main_menu;
	CHECK(!Greyed("MetalFX...") && !strcmp(Shown("MetalFX..."), "off"),
		"MetalFX under Ray traced at scale 1: greyed %d, shows %s", Greyed("MetalFX..."), Shown("MetalFX..."));

	/* no ray tracing: the mode is not run, and the scaler is the user's */
	SetCv("r_metalfx_scale", "0.5");
	SetCv("r_rt_available", "0");
	Open("metal", "7");
	menu = main_menu;
	CHECK(!Greyed("MetalFX..."), "MetalFX greyed under Ray traced without ray tracing");

	/* N2: Retro reads no scaler: both rows grey, and nothing is written */
	SetCv("r_presentation", "2");
	SetCv("r_rt_available", "1");
	SetCv("r_metalfx", "2");
	Open("metal", "15");
	CHECK(Greyed("scaler") && !strcmp(Item("scaler")->statusbar, "Retro does this itself") &&
		Greyed("3D resolution") && !Writes("r_metalfx"), "the MetalFX items under Retro: %s", Item("scaler")->statusbar);
	SetCv("r_metalfx", "0");
	SetCv("r_presentation", "0");
}

static int
GfxMask(void)
{
	return VidRules_ModeMask(Cvar_VariableValue("r_metalfx_modes"));
}

/* TASK374: what preset p sets in row i on the test's GPU, an M6, at the size of its frame */
static const char *
GfxWant(int p, int i, int avail)
{
	return VidRules_GfxValue(VidRules_GfxFit(p, VidRules_GfxSpeed(Str("r_gpu")), VidRules_GfxTraced(Str("r_gpu")),
			viddef.width, viddef.height, avail, GfxMask()), i, GfxMask(), 0);
}

/* TASK354: the cvars of the presets' table, set by the test, not written by the menu */
static void
GfxSet(int p, int avail)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *v = GfxWant(p, i, avail);

		SetCv(VidRules_GfxRow(i)->cvar, v ? v : "0");
	}
}

/* each cvar of the row holds preset p's value (a cell left alone is not looked at) */
static int
GfxHolds(int p, int avail)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *v = GfxWant(p, i, avail);

		if (v && fabs(atof(Str(VidRules_GfxRow(i)->cvar)) - atof(v)) > 1e-4)
		{
			printf("  %s is %s, preset %d sets %s\n", VidRules_GfxRow(i)->cvar, Str(VidRules_GfxRow(i)->cvar), p, v);
			return 0;
		}
	}
	return 1;
}

static void
GfxChoose(int p)
{
	menulist_s *l;

	menu = main_menu;
	l = List("graphics preset");
	while (l->curvalue > p && Slide("graphics preset", -1))
	{
	}
	while (l->curvalue < p && Slide("graphics preset", 1))
	{
	}
	CHECK(l->curvalue == p, "the preset item reached %d, not %d", l->curvalue, p);
}

/* the video page, drawn: it has what belongs to the presets */
static menuframework_s *
GfxPage(void)
{
	menu = main_menu;
	menu->draw(menu);
	return menu;
}

/* the page "MetalFX", drawn: "fit 3D resolution" is there */
static menuframework_s *
FitPage(void)
{
	menu = sub_menu;
	menu->draw(menu);
	return menu;
}

/*
 * TASK387: "Textures and models", behind "fine textures..." of the video
 * page.
 */
static menuframework_s *
DoorPage(void)
{
	return GfxPage();
}

/* a preset chosen for another size of the frame is picked again by one press of Enter (TASK389) */
static const char *
Stale(int fps)
{
	static char text[48];

	snprintf(text, sizeof(text), (VidRules_Platform() == VIDPLAT_IOS) ? "aims at %d fps; tap name to fit again" :
		"aims at %d fps; Enter fits it again", fps);
	return text;
}

/* the preset that the video page shows */
static int
GfxNow(void)
{
	for (int i = 0; i < main_menu->nitems; i++)
	{
		if (!strcmp(((menucommon_s *)main_menu->items[i])->name, "graphics preset"))
		{
			return ((menulist_s *)main_menu->items[i])->curvalue;
		}
	}
	return -1;
}

static menuframework_s *
TexPage(void)
{
	menuframework_s *door = DoorPage();

	Cursor("fine textures...");
	menu->key(menu, K_ENTER);
	CHECK(menu != door && menu->title && !strcmp(menu->title, "Textures and models"), "\"fine textures...\" opened no page");
	return sub_menu = menu;
}

static menucommon_s *
GfxItem(menuframework_s *page, const char *name)
{
	for (int i = 0; i < page->nitems; i++)
	{
		menucommon_s *c = page->items[i];

		if (c->name && !strcmp(c->name, name))
		{
			page->cursor = i;
			return c;
		}
	}
	printf("FAIL: the presets' page has no item \"%s\"\n", name);
	failed++;
	exit(1);
}

/* TASK374: the measured speed: what picks the looks, the item that takes it, and what the lines say of both */
static void
test_graphics_speed(void)
{
	static const char *const refusals[] = { "needs the Metal renderer", "no ray tracing: one look for all three",
		"no temporal scaler on this device", "the demo of optimize_demo is missing", "needs the full game, not the free demo" };
	const int w = viddef.width, h = viddef.height;
	menuframework_s *page;
	menucommon_s *item;

	viddef.width = VIDGFX_REF_W;
	viddef.height = VIDGFX_REF_H;
	Reset();
	SetCv("r_rt_available", "1");
	SetCv("r_gpu", "10 Apple M9");
	SetCv(VIDGFX_SAVED_CVAR, "");
	SetCv(VIDGFX_SPEED_CVAR, "");
	SetCv("r_metalfx_scale", "0.66");

	/* a guess: one look for the three, and the lines say both */
	Open("metal", "15");
	GfxChoose(VIDGFX_QUALITY);
	CHECK(!strcmp(Item("graphics preset")->statusbar, "30 fps, as Balanced; on leaving"), "one look says %s",
		Item("graphics preset")->statusbar);
	Apply();
	Open("metal", "15");
	CHECK(!strcmp(Item("graphics preset")->statusbar, "30 fps, as Balanced; speed guessed"), "in force it says %s",
		Item("graphics preset")->statusbar);
	CHECK(!strcmp(Str("r_presentation"), "0"), "a guessed GPU got presentation %s", Str("r_presentation"));

	/* told first, then the run; nothing written by either */
	page = GfxPage();
	item = GfxItem(page, "measure speed");
#ifdef TEST_IOS
	CHECK(strstr(item->statusbar, "a tap stops"), "it is stopped by %s", item->statusbar);
#else
	CHECK(strstr(item->statusbar, "Esc stops"), "it is stopped by %s", item->statusbar);
#endif
	CHECK(!(item->flags & QMF_GRAYED) && strstr(item->statusbar, "guessed"),
		"the item says %s", item->statusbar);
	CheckStatus("measure", item->statusbar);
	speed_from_menu = 0;
	cbuf_last[0] = 0;
	speed_ends_game = 1;
	Menu_SelectItem(page);
	CHECK(!cbuf_last[0] && !speed_from_menu, "it ran on the first select: %s", cbuf_last);
	CHECK(strstr(item->statusbar, "ENDS the game") && strstr(item->statusbar, "select again"), "armed it says %s", item->statusbar);
	CheckStatus("measure, armed", item->statusbar);
	/* the cursor away takes it back */
	page->cursor = 0;
	page->draw(page);
	GfxItem(page, "measure speed");
	speed_ends_game = 0;
	Menu_SelectItem(page);
	CHECK(!cbuf_last[0], "it ran after the cursor had left");
	CHECK(!strstr(item->statusbar, "ENDS") && strstr(item->statusbar, "select again"), "with no game it says %s",
		item->statusbar);
	CheckStatus("measure, armed, no game", item->statusbar);
	Menu_SelectItem(page);
	CHECK(!strcmp(cbuf_last, "optimize speed\n") && speed_from_menu == 1, "it queued %s", cbuf_last);

	/* its end: the page again, on the item; the preset offers the new look, and only a pick writes it */
	SetCv(VIDGFX_SPEED_CVAR, "1.010000 v2 10 Apple M9");
	memset(writes, 0, sizeof(writes));
	M_Menu_GfxSpeed_f();
	page = menu;
	item = page->items[page->cursor];
	CHECK(!strcmp(item->name, "measure speed") && !strncmp(item->statusbar, "1.01 of an M6", 13) &&
		strstr(item->statusbar, "again"), "after it: %s: %s", item->name, item->statusbar);
	CheckStatus("measured", item->statusbar);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		CHECK(!Writes(VidRules_GfxRow(i)->cvar), "the end of it wrote %s", VidRules_GfxRow(i)->cvar);
	}
	Open("metal", "15");
	CHECK(!strcmp(Item("graphics preset")->statusbar, Stale(30)), "the new fit says %s", Item("graphics preset")->statusbar);
	Cursor("graphics preset");
	menu->key(menu, K_ENTER);
	CHECK(menu == main_menu && strstr(Item("graphics preset")->statusbar, "on leaving"), "one press says %s",
		Item("graphics preset")->statusbar);
	Apply();
	CHECK(!strcmp(Str("r_presentation"), "0") && !strcmp(Str("r_rt_sun"), "1") && !strcmp(Str("r_metalfx_scale"), "1"),
		"picked again: %s, sun %s, at %s", Str("r_presentation"), Str("r_rt_sun"), Str("r_metalfx_scale"));
	Open("metal", "15");
	CHECK(!strcmp(Item("graphics preset")->statusbar, "aims at 30 fps; GPU speed measured"), "then it says %s",
		Item("graphics preset")->statusbar);

	/* stopped: the item says so once, and what was measured stands */
	speed_why = "stopped";
	M_Menu_GfxSpeed_f();
	item = menu->items[menu->cursor];
	CHECK(strstr(item->statusbar, "nothing changed"), "stopped it says %s", item->statusbar);
	CheckStatus("stopped", item->statusbar);
	menu->close(menu);
	Open("metal", "15");
	page = GfxPage();
	CHECK(!strncmp(GfxItem(page, "measure speed")->statusbar, "1.01", 4), "later it says %s",
		GfxItem(page, "measure speed")->statusbar);
	speed_why = "";

	/* another device's, no number, or an older build's, worked out by another table (FIX536): the guess */
	for (int i = 0; i < 5; i++)
	{
		static const char *const bad[] = { "1.0100 v2 10 Apple M8", "nan v2 10 Apple M9", "9999 v2 10 Apple M9",
			"v2 10 Apple M9", "1.0100 10 Apple M9" };

		SetCv(VIDGFX_SPEED_CVAR, bad[i]);
		Open("metal", "15");
		page = GfxPage();
		CHECK(strstr(GfxItem(page, "measure speed")->statusbar, "guessed"), "%s: %s", bad[i],
			GfxItem(page, "measure speed")->statusbar);
	}

	/* a GPU of the table: neither guessed nor, on another one than the M6, that one's (TASK401) */
	for (int i = 0; i < 2; i++)
	{
		SetCv(VIDGFX_SPEED_CVAR, "");
		SetCv("r_gpu", i ? "7 Apple M1 Max" : "11 Apple M6");
		Open("metal", "15");
		page = GfxPage();
		CHECK(!strncmp(GfxItem(page, "measure speed")->statusbar, "speed known; 15 s demo", 22), "%s: %s", Str("r_gpu"),
			GfxItem(page, "measure speed")->statusbar);
	}
	/* the menu fits a Ray traced look by what such a look keeps of the speed there (TASK401), the table's and a measured
	   one: with the whole of it Quality would be Ray traced at 1/2 at this size */
	viddef.width = 1920;
	viddef.height = 1080;
	for (int i = 0; i < 2; i++)
	{
		SetCv(VIDGFX_SPEED_CVAR, i ? "0.656000 v2 7 Apple M1 Max" : "");
		SetCv(VIDGFX_SAVED_CVAR, "");
		Open("metal", "15");
		GfxChoose(VIDGFX_QUALITY);
		Apply();
		CHECK(!strcmp(Str("r_presentation"), "0") && !strcmp(Str("r_rt_sun"), "1") && !strcmp(Str("r_metalfx_scale"), "1"),
			"M1 Max, speed \"%s\": %s, sun %s, at %s", Str(VIDGFX_SPEED_CVAR), Str("r_presentation"), Str("r_rt_sun"),
			Str("r_metalfx_scale"));
	}
	/* TASK404: an iPhone 15 Pro Max, whose display shows HDR: Quality is Stock with HDR on, by the table and by a speed that
	   was measured while the phone was cool, which counts for what it has warm */
	viddef.width = 2442;
	viddef.height = 1230;
	SetCv("r_gpu", "9 Apple A17 Pro GPU");
	SetCv("r_hdr_headroom", "4");
	for (int i = 0; i < 2; i++)
	{
		SetCv(VIDGFX_SPEED_CVAR, i ? "0.185000 v2 9 Apple A17 Pro GPU" : "");
		SetCv(VIDGFX_SAVED_CVAR, "");
		SetCv("r_hdr", "0");
		Open("metal", "15");
		GfxChoose(VIDGFX_QUALITY);
		Apply();
		CHECK(!strcmp(Str("r_presentation"), "0") && !strcmp(Str("r_rt_sun"), "0") && !strcmp(Str("r_metalfx_scale"), "1") &&
			!strcmp(Str("r_hdr"), "1"), "A17 Pro, speed \"%s\": %s, sun %s, at %s, HDR %s", Str(VIDGFX_SPEED_CVAR),
			Str("r_presentation"), Str("r_rt_sun"), Str("r_metalfx_scale"), Str("r_hdr"));
		page = GfxPage();
		CHECK(!strncmp(GfxItem(page, "measure speed")->statusbar, i ? "0.10 of an M6; " : "speed known; ", i ? 15 : 13), "%s",
			GfxItem(page, "measure speed")->statusbar);
	}
	SetCv("r_hdr_headroom", "-1");
	SetCv("r_hdr", "0");
	viddef.width = VIDGFX_REF_W;
	viddef.height = VIDGFX_REF_H;
	SetCv("r_gpu", "10 Apple M9");

	/* greyed with the reason, and no select runs it */
	for (int i = 0; i < 5; i++)
	{
		speed_refusal = refusals[i];
		Open("metal", "15");
		page = GfxPage();
		item = GfxItem(page, "measure speed");
		CHECK((item->flags & QMF_GRAYED) && !strcmp(item->statusbar, refusals[i]), "refused it says %s", item->statusbar);
		cbuf_last[0] = 0;
		Menu_SelectItem(page);
		Menu_SelectItem(page);
		CHECK(!cbuf_last[0], "greyed it queued %s", cbuf_last);
	}
	speed_refusal = NULL;

	/* every line that a preset can have, on every device, fits the screen */
	for (int n = 0; n < 32 * 2 * 3 * VIDGFX_COUNT * 2; n++)
	{
		static const char *const speeds[] = { "", "0.6000 v2 10 Apple M9", "2.0000 v2 10 Apple M9" };
		char modes[8];

		snprintf(modes, sizeof(modes), "%d", (n % 32) | VIDMFX_OFF);
		SetCv("r_rt_available", (n / 32) % 2 ? "1" : "0");
		SetCv(VIDGFX_SPEED_CVAR, speeds[(n / 64) % 3]);
		SetCv("r_hdr_headroom", (n / 192 / VIDGFX_COUNT) ? "4" : "1");	/* FIX534 */
		SetCv(VIDGFX_SAVED_CVAR, "");
		SetCv("r_metalfx_scale", "0.66");
		Open("metal", modes);
		GfxChoose(n / 192 % VIDGFX_COUNT);
		CheckStatus("a chosen preset", Item("graphics preset")->statusbar);
		Apply();
		Open("metal", modes);
		CheckStatus("a preset in force", Item("graphics preset")->statusbar);
	}
	SetCv("r_hdr_headroom", "-1");
	SetCv("r_hdr", "0");
	SetCv("r_rt_available", "1");
	SetCv(VIDGFX_SPEED_CVAR, "");
	SetCv(VIDGFX_SAVED_CVAR, "");
	SetCv("r_gpu", "");
	viddef.width = w;
	viddef.height = h;
}

static void
test_graphics_presets(void)
{
	char player[16][32];
	menulist_s *l;
	menuframework_s *page;
	const int w = viddef.width, h = viddef.height;

	/* the output and the GPU that the presets were measured on, where they are three looks */
	viddef.width = VIDGFX_REF_W;
	viddef.height = VIDGFX_REF_H;
	SetCv("r_gpu", "11 Apple M6");

	/* 1: the first item of the video menu, Performance to Custom; the player's own values read Custom */
	Reset();
	SetCv("r_rt_available", "1");
	SetCv("r_presentation", "0");
	SetCv("r_anisotropic", "4");
	SetCv("r_md5", "0");
	SetCv("r_retexturing", "1");
	SetCv("r_hdr", "0");
	SetCv("r_rt_denoiser", "2");
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		snprintf(player[i], sizeof(player[i]), "%s", Str(VidRules_GfxRow(i)->cvar));
	}
	Open("metal", "15");
	menu = main_menu;
	CHECK(main_menu->items[0] == Item("graphics preset"), "the preset is not the video menu's first item");
	l = List("graphics preset");
	CHECK(NumChoices(l) == 4, "the preset item has %d choices", NumChoices(l));
	CHECK(!strcmp(Shown("graphics preset"), "Custom"), "the player's own values read %s", Shown("graphics preset"));

	/* 2: opened and applied without a choice: no preset value and no saved value written */
	restarts = 0;
	Apply();
	CHECK(Writes(VIDGFX_SAVED_CVAR) == 0 && !Str(VIDGFX_SAVED_CVAR)[0], "a player who never chose got %s",
		VIDGFX_SAVED_CVAR);
	CHECK(Writes("r_md5") == 0 && Writes("r_retexturing") == 0 && Writes("r_hdr") == 0,
		"apply without a choice wrote a preset's cvar");

	/* 3: each preset sets exactly its row, then reads as itself; the player's values saved once, first */
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		Open("metal", "15");
		GfxChoose(p);
		CHECK(Item("graphics preset")->statusbar && (strstr(Item("graphics preset")->statusbar, "on leaving") ||
			strstr(Item("graphics preset")->statusbar, "leaving restarts")) &&
			strlen(Item("graphics preset")->statusbar) <= 40, "preset %d says %s", p, Item("graphics preset")->statusbar);
		restarts = 0;
		Apply();
		CHECK(GfxHolds(p, 1), "preset %d is not its row after apply", p);
		CHECK(restarts <= 1, "preset %d queued %d vid_restart", p, restarts);
		/* the save: the preset applied last, then the player's own values, those of before the first preset */
		CHECK(atoi(Str(VIDGFX_SAVED_CVAR) + strlen("preset=")) == p, "the save names not preset %d: %s", p,
			Str(VIDGFX_SAVED_CVAR));
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			char kept[VIDGFX_VALUELEN];

			CHECK(VidRules_GfxSavedValue(Str(VIDGFX_SAVED_CVAR), i, kept, sizeof(kept)) && !strcmp(kept, player[i]),
				"preset %d kept %s, not the player's %s", p, Str(VIDGFX_SAVED_CVAR), player[i]);
		}
		Open("metal", "15");
		CHECK(!strcmp(Shown("graphics preset"), VidRules_GfxName(p)), "preset %d reads %s", p, Shown("graphics preset"));
	}
	CHECK(!strcmp(Str("r_rt_denoiser"), "1"), "Quality's denoiser %s", Str("r_rt_denoiser"));

	/* 4: one setting changed reads Custom */
	SetCv("r_metalfx_scale", "0.66");
	Open("metal", "15");
	CHECK(!strcmp(Shown("graphics preset"), "Custom"), "a changed scale reads %s", Shown("graphics preset"));

	CHECK(!strcmp(Item("graphics preset")->statusbar, "Quality but for: MetalFX"), "a changed scale says %s",
		Item("graphics preset")->statusbar);
	CheckStatus("changed by hand", Item("graphics preset")->statusbar);

	/* 5: "go back to" is the preset that was changed, and the page stays; then it brings back the player's own values,
	   once, and the save is spent */
	page = GfxPage();
	CHECK(!(GfxItem(page, "go back to")->flags & QMF_GRAYED), "restore greyed with a save");
	CheckStatus("go back to the preset", GfxItem(page, "go back to")->statusbar);
	Menu_SelectItem(page);
	CHECK(menu == page && GfxHolds(VIDGFX_QUALITY, 1), "it did not go back to the preset");
	CheckStatus("go back to the player's", GfxItem(page, "go back to")->statusbar);
	Menu_SelectItem(page);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		CHECK(fabs(atof(Str(VidRules_GfxRow(i)->cvar)) - atof(player[i])) < 1e-4, "restore left %s at %s, not %s",
			VidRules_GfxRow(i)->cvar, Str(VidRules_GfxRow(i)->cvar), player[i]);
	}
	CHECK(!Str(VIDGFX_SAVED_CVAR)[0], "the save stays after restore: %s", Str(VIDGFX_SAVED_CVAR));
	Open("metal", "15");
	page = GfxPage();
	CHECK(GfxItem(page, "go back to")->flags & QMF_GRAYED, "restore live with nothing saved");

	/* 6: a saved text with more in it writes no cvar outside the table */
	SetCv(VIDGFX_SAVED_CVAR, "r_hdr=1 rcon_password=x r_presentation=3;quit");
	Open("metal", "15");
	page = GfxPage();
	Menu_SelectItem((GfxItem(page, "go back to"), page));
	CHECK(FindIndex("rcon_password") < 0, "restore wrote rcon_password");
	CHECK(!strcmp(Str("r_hdr"), "1") && !strcmp(Str("r_presentation"), "0"), "restore read r_hdr %s r_presentation %s",
		Str("r_hdr"), Str("r_presentation"));
	SetCv("r_hdr", "0");

	/* 6b: a table cvar whose value a server wrote is not saved as the player's */
	SetCv(VIDGFX_SAVED_CVAR, "");
	SetCv("r_anisotropic", "3");
	snprintf(server_wrote, sizeof(server_wrote), "%s", "r_anisotropic");
	Open("metal", "15");
	GfxChoose(VIDGFX_PERFORMANCE);
	Apply();
	CHECK(Str(VIDGFX_SAVED_CVAR)[0] && !strstr(Str(VIDGFX_SAVED_CVAR), "r_anisotropic"),
		"a server's r_anisotropic saved as the player's: %s", Str(VIDGFX_SAVED_CVAR));
	server_wrote[0] = 0;
	SetCv(VIDGFX_SAVED_CVAR, "");

	/* 7: no ray tracing: Balanced and Quality are stock lighting, and say why; never greyed */
	SetCv("r_rt_available", "0");
	for (int p = VIDGFX_BALANCED; p < VIDGFX_COUNT; p++)
	{
		Open("metal", "15");
		GfxChoose(p);
		CHECK(!Greyed("graphics preset"), "the preset greyed without ray tracing");
		CHECK(Item("graphics preset")->statusbar && strstr(Item("graphics preset")->statusbar, "no ray tracing"),
			"preset %d without ray tracing says %s", p, Item("graphics preset")->statusbar);
		CHECK(strlen(Item("graphics preset")->statusbar) <= 40, "too long: %s", Item("graphics preset")->statusbar);
		Apply();
		CHECK(!strcmp(Str("r_presentation"), "0"), "preset %d without ray tracing wrote r_presentation %s", p,
			Str("r_presentation"));
		CHECK(GfxHolds(p, 0), "preset %d without ray tracing is not its row", p);
		Open("metal", "15");
		CHECK(!strcmp(Shown("graphics preset"), VidRules_GfxName(p)), "preset %d without RT reads %s", p,
			Shown("graphics preset"));
	}
	SetCv("r_rt_available", "1");

	/* 8: with a preset the page's other items ask for no restart they do not need (FIX444), so the restart is the
	   preset's own: only when a restart value is not what the renderer, started by VID_MenuInit, runs */
	GfxSet(VIDGFX_QUALITY, 1);
	VID_MenuInit();
	Open("metal", "15");
	GfxChoose(VIDGFX_BALANCED);
	restarts = 0;
	Apply();
	CHECK(restarts == 0, "Quality to Balanced (no restart value) queued %d vid_restart", restarts);
	Open("metal", "15");
	GfxChoose(VIDGFX_PERFORMANCE);
	restarts = 0;
	Apply();
	CHECK(restarts == 0, "Balanced to Performance (the effects are switches) queued %d vid_restart", restarts);
	SetCv("r_md5", "0");
	VID_MenuInit();
	Open("metal", "15");
	GfxChoose(VIDGFX_BALANCED);
	restarts = 0;
	Apply();
	CHECK(restarts == 1, "Balanced, with its models, queued %d vid_restart", restarts);

	/* FIX426: a restart value a server wrote, the preset's own: written, so it is the player's, and no restart for it,
	   for the renderer started with it */
	GfxSet(VIDGFX_QUALITY, 1);
	VID_MenuInit();
	SetCv("r_metalfx_scale", "0.5");
	SetCv("r_md5", "1.0");
	Open("metal", "15");
	GfxChoose(VIDGFX_QUALITY);
	snprintf(server_wrote, sizeof(server_wrote), "%s", "r_md5");
	restarts = 0;
	Apply();
	CHECK(Writes("r_md5") == 1 && !server_wrote[0], "a server's r_md5 written %d times", Writes("r_md5"));
	CHECK(restarts == 0, "the same r_md5 queued %d vid_restart", restarts);

	/* 9: fit 3D resolution: greyed under Custom; with a preset in force the optimizer's run on the scale alone, told first */
	SetCv("r_metalfx_scale", "0.66");
	Open("metal", "15");
	page = FitPage();
	CHECK(GfxItem(page, "fit 3D resolution")->flags & QMF_GRAYED, "fit live under Custom");
	SetCv(VIDGFX_SAVED_CVAR, "");	/* the one that is named was applied last, or none was */
	GfxSet(VIDGFX_BALANCED, 1);
	SetCv("optimize_rank", "hdr rt \"resolution\x01");	/* the player's own, of whatever text */
	Open("metal", "15");
	page = FitPage();
	CHECK(!(GfxItem(page, "fit 3D resolution")->flags & QMF_GRAYED), "fit greyed under Balanced");
	res_from_menu = res_fits = 0;
	cbuf_last[0] = 0;
	Menu_SelectItem(page);
	CHECK(!cbuf_last[0] && res_from_menu == 0, "fit ran on its first select: %s", cbuf_last);
	CHECK(page->items[page->cursor] == GfxItem(page, "fit 3D resolution") &&
		((menucommon_s *)page->items[page->cursor])->statusbar &&
		strstr(((menucommon_s *)page->items[page->cursor])->statusbar, "ENDS"), "fit does not warn first");
	Menu_SelectItem(page);
	/* the run turns the size alone and leaves the rank */
	CHECK(!strcmp(cbuf_last, "optimize run fitted\n"), "fit queued %s", cbuf_last);
	CHECK(res_from_menu == 1, "fit's end does not open the result screen");
	CHECK(res_fits == 1, "fit's run does not turn the size alone");
	CHECK(!strcmp(Str("optimize_rank"), "hdr rt \"resolution\x01"), "fit wrote the rank: %s", Str("optimize_rank"));	/* TASK379 */
	/* TASK389: where the console's buffer has no room for the whole command, no run is announced, and the line says so */
	SetCv("optimize_rank", "rt hdr");
	Open("metal", "15");
	page = FitPage();
	GfxItem(page, "fit 3D resolution");
	cbuf_last[0] = 0;
	cbuf_full = true;
	Menu_SelectItem(page);
	Menu_SelectItem(page);
	page->draw(page);
	CHECK(!cbuf_last[0] && res_fits == 1 && !strcmp(Str("optimize_rank"), "rt hdr") && !strcmp(line_drawn, "not started: try again in a moment"),
		"fit in a full buffer: queued %s, ranks %s, says %s", cbuf_last, Str("optimize_rank"), line_drawn);
	page = GfxPage();
	GfxItem(page, "measure speed");
	speed_from_menu = 0;
	Menu_SelectItem(page);
	Menu_SelectItem(page);
	page->draw(page);
	CHECK(!cbuf_last[0] && !speed_from_menu && !strcmp(line_drawn, "not started: try again in a moment"),
		"measure in a full buffer: queued %s, says %s", cbuf_last, line_drawn);
	cbuf_full = false;
	Menu_SelectItem(page);
	CHECK(!cbuf_last[0], "it ran without a new warning");
	Menu_SelectItem(page);
	CHECK(!strcmp(cbuf_last, "optimize speed\n"), "with room it queued %s", cbuf_last);
	res_from_menu = 0;   /* the optimizer's own test counts from none */

	/* 9b: FIX439: on every GPU with an upscaler, with and without ray tracing: a preset applied, r_metalfx written back
	   by the renderer's fallback, reads its name, says what the GPU lacks; "fit" can be used where its look is drawn below
	   full size, and is greyed with the reason under one at full size, which has no size to time (TASK374) */
	int lives = 0;

	for (int n = 0; n < 32 * 2 * VIDGFX_COUNT; n++)
	{
		const int mask = n % 32, p = n / 64;
		int below;
		char modes[8], fx[8];

		if (!(mask & VIDMFX_OFF) || !(mask & (VIDMFX_SPATIAL | VIDMFX_TEMPORAL)))
		{
			continue;
		}
		snprintf(modes, sizeof(modes), "%d", mask);
		SetCv("r_rt_available", (n / 32) % 2 ? "1" : "0");
		SetCv("r_metalfx_scale", "0.66");
		Open("metal", modes);
		GfxChoose(p);
		CHECK((mask & VIDMFX_TEMPORAL) || strstr(Item("graphics preset")->statusbar, ((n / 32) % 2) ? "no temporal scaler" :
				"no ray tracing"),
			"preset %d on scalers %d says %s", p, mask, Item("graphics preset")->statusbar);
		Apply();
		snprintf(fx, sizeof(fx), "%d", rm_fx_fallback(rm_fx_read(Cvar_VariableValue("r_metalfx")), (unsigned)mask));
		SetCv("r_metalfx", fx);
		Open("metal", modes);
		CHECK(!strcmp(Shown("graphics preset"), VidRules_GfxName(p)), "preset %d on scalers %d reads %s", p, mask,
			Shown("graphics preset"));
		page = FitPage();
		below = Cvar_VariableValue("r_metalfx_scale") < 1;
		lives += below;
		CHECK(!(GfxItem(page, "fit 3D resolution")->flags & QMF_GRAYED) == below, "fit: preset %d on scalers %d, scale %s",
			p, mask, Str("r_metalfx_scale"));
		CHECK(below || !strcmp(GfxItem(page, "fit 3D resolution")->statusbar, "this preset draws at full size"),
			"fit at full size says %s", GfxItem(page, "fit 3D resolution")->statusbar);
	}
	CHECK(lives > 0, "no preset below full size");
	SetCv("r_rt_available", "1");

	/* 10: TASK186: with Retro in use. It is no preset's look, so the page reads Custom; a preset ends it, with one restart,
	   and keeps it as the player's; "go back to" brings it back, and from Retro chosen over a preset the preset */
	for (int rays = 0; rays < 2; rays++)
	{
		SetCv("r_rt_available", rays ? "1" : "0");
		for (int p = 0; p < VIDGFX_COUNT; p++)
		{
			SetCv(VIDGFX_SAVED_CVAR, "");
			GfxSet(p, rays);
			SetCv("r_presentation", "2");
			EndTry();
			Open("metal", "15");
			CHECK(!strcmp(Shown("graphics preset"), "Custom"), "Retro, rays %d, preset %d reads %s", rays, p,
				Shown("graphics preset"));
			GfxChoose(p);
			restarts = 0;
			Apply();
			CHECK(GfxHolds(p, rays) && !strcmp(Str("r_presentation"), "0") && restarts == 1, "from Retro, rays %d: preset %d has "
				"r_presentation %s, %d restarts", rays, p, Str("r_presentation"), restarts);
			EndTry();
			Open("metal", "15");
			CHECK(!strcmp(Shown("graphics preset"), VidRules_GfxName(p)), "after Retro preset %d reads %s", p,
				Shown("graphics preset"));

			/* Retro over the preset, and back to the preset */
			while (strcmp(Shown("ray tracing..."), "Retro") && Slide("ray tracing...", -1))
			{
			}
			CHECK(!strcmp(Str("r_presentation"), "2") && !strcmp(Shown("graphics preset"), "Custom"), "Retro over preset %d: %s, "
				"%s", p, Str("r_presentation"), Shown("graphics preset"));
			page = GfxPage();
			CheckStatus("Retro over a preset", Item("graphics preset")->statusbar);
			Menu_SelectItem((GfxItem(page, "go back to"), page));
			CHECK(GfxHolds(p, rays) && !strcmp(Str("r_presentation"), "0"), "back to preset %d: r_presentation %s", p,
				Str("r_presentation"));

			/* and to the player's own, which was Retro */
			page = GfxPage();
			Menu_SelectItem((GfxItem(page, "go back to"), page));
			CHECK(!strcmp(Str("r_presentation"), "2") && !Str(VIDGFX_SAVED_CVAR)[0], "the player's Retro came back as %s",
				Str("r_presentation"));
		}
	}
	SetCv("r_presentation", "0");
	RTSwitches("00000");
	EndTry();

	/* 11: off Metal every item is shown, greyed with its reason */
	Open("mylib", "15");
	menu = main_menu;
	CHECK(Greyed("graphics preset"), "the preset live off Metal");
	CHECK(Item("graphics preset")->statusbar && strstr(Item("graphics preset")->statusbar, "Metal"),
		"the preset off Metal says %s", Item("graphics preset")->statusbar);
	viddef.width = w;
	viddef.height = h;
	Reset();
}

/* TASK334: the performance display: live, every value shown, the Metal HUD written on Metal only */
static void
test_perf_display_item(void)
{
	menulist_s *l;

	SetCv("cl_showfps", "0");
	SetCv("metal_hud", "0");
	Open("metal", "7");
	menu = main_menu;
	CHECK(!Greyed("performance info"), "performance display greyed under Metal");
	l = List("performance info");
	CHECK(NumChoices(l) == 4 && !strcmp(l->itemnames[3], "Metal HUD"), "performance display under Metal: %d, %s",
		NumChoices(l), l->itemnames[3]);
	CHECK(l->curvalue == 0, "performance display shows %d at off", l->curvalue);

	/* live, no apply: FPS, FPS with details, then the HUD with cl_showfps back at 0 */
	Slide("performance info", 1);
	CHECK(!strcmp(Str("cl_showfps"), "1") && !strcmp(Str("metal_hud"), "0"), "FPS wrote %s, %s",
		Str("cl_showfps"), Str("metal_hud"));
	Slide("performance info", 1);
	CHECK(!strcmp(Str("cl_showfps"), "3"), "FPS with details wrote cl_showfps %s", Str("cl_showfps"));
	Slide("performance info", 1);
	CHECK(!strcmp(Str("cl_showfps"), "0") && !strcmp(Str("metal_hud"), "1"), "Metal HUD wrote %s, %s",
		Str("cl_showfps"), Str("metal_hud"));

	/* opened again, it shows what the cvars hold */
	Open("metal", "7");
	menu = main_menu;
	CHECK(List("performance info")->curvalue == 3, "Metal HUD reads back as %d",
		List("performance info")->curvalue);

	/* off Metal the HUD is shown with its reason, and choosing it writes nothing */
	SetCv("cl_showfps", "3");
	SetCv("metal_hud", "0");
	Open("mylib", "7");
	menu = main_menu;
	CHECK(!Greyed("performance info"), "performance display greyed off Metal");
	l = List("performance info");
	CHECK(!strcmp(l->itemnames[3], "Metal HUD (n/a)"), "the HUD off Metal is %s", l->itemnames[3]);
	CHECK(l->curvalue == 2, "cl_showfps 3 shows %d", l->curvalue);
	Slide("performance info", 1);
	CHECK(Item("performance info")->statusbar &&
		!strcmp(Item("performance info")->statusbar, "ref_metal only"), "the HUD off Metal says %s",
		Item("performance info")->statusbar);
	CHECK(!strcmp(Str("cl_showfps"), "3") && !strcmp(Str("metal_hud"), "0"), "the HUD off Metal wrote %s, %s",
		Str("cl_showfps"), Str("metal_hud"));
	SetCv("cl_showfps", "0");
}

/*
 * TASK196 (HD5): the HDR items on the renderer's page, right after the colour space: always shown,
 * greyed with each reason, select and a slide do nothing on a greyed one, a change is live (written at
 * once, no apply, no restart), and r_hdr 1 greys the colour space with "set by HDR".
 */
static void
HdrOpen(const char *renderer, const char *headroom, const char *hdr, const char *pres)
{
	Reset();
	SetCv("r_hdr_headroom", headroom);
	SetCv("r_hdr", hdr);
	SetCv("r_hdr_peak", "4");
	SetCv("r_presentation", pres);
	SetCv("metal_colorspace", "0");
	Open(renderer, "15");
}

static void
HdrGreyed(const char *what, const char *reason)
{
	static const char *const names[] = { "HDR...", "HDR peak" };
	for (int i = 0; i < 2; i++)
	{
		const int w_hdr = Writes("r_hdr"), w_peak = Writes("r_hdr_peak");

		if (i && (Item(names[0])->flags & QMF_SHUT))
		{
			CHECK(!HasItem(names[i]), "%s: %s behind a shut door", what, names[i]);
			continue;
		}
		CHECK(Greyed(names[i]) && Item(names[i])->statusbar && !strcmp(Item(names[i])->statusbar, reason),
			"%s: %s greyed %d, says %s", what, names[i], Greyed(names[i]),
			Item(names[i])->statusbar ? Item(names[i])->statusbar : "(no reason)");
		Cursor(names[i]);
		Menu_SelectItem(menu);
		Slide(names[i], 1);
		Slide(names[i], -1);
		CHECK(Writes("r_hdr") == w_hdr && Writes("r_hdr_peak") == w_peak,
			"%s: the greyed %s wrote a cvar", what, names[i]);
	}
	Apply();
	CHECK(Writes("r_hdr") == 0 && Writes("r_hdr_peak") == 0, "%s: apply wrote the HDR cvars", what);
}

static void
test_hdr_items(void)
{
	int before;

	/* the switch is on the video page, between ray tracing and MetalFX; the peak and the colour space behind it */
	HdrOpen("metal", "-1", "0", "0");
	CHECK(Find("HDR...") == Find("ray tracing...") + 1 && menu == main_menu && Find("MetalFX...") == Find("HDR...") + 1,
		"HDR is not between ray tracing and MetalFX");
	CHECK(Find("HDR peak") == 0 && Find("color space") == 1 && menu->nitems == 2, "the page HDR has other rows");

	HdrOpen("mylib", "16", "1", "0");
	HdrGreyed("mylib", "HDR is a Metal renderer feature");
	HdrOpen("mylib", "16", "0", "0");
	HdrGreyed("mylib", "HDR is a Metal renderer feature");
	HdrOpen("metal", "-1", "0", "0");
	HdrGreyed("no reading", "the display's headroom is unavailable");
	HdrOpen("metal", "", "1", "0");
	HdrGreyed("no cvar", "the display's headroom is unavailable");
	HdrOpen("metal", "1", "1", "0");
	HdrGreyed("headroom 1", "this display has no HDR");
	HdrOpen("metal", "16", "1", "2");
	HdrGreyed("Retro", "Retro is a 16-bit SDR look");
	CHECK(!Greyed("color space"), "the colour space greyed under Retro, which holds HDR off");

	/* with headroom: the switch live, the peak greyed until it is on */
	HdrOpen("metal", "3.2", "0", "0");
	CHECK(!Greyed("HDR...") && !strcmp(Shown("HDR..."), "off"), "HDR greyed %d, shows %s", Greyed("HDR..."), Shown("HDR..."));
	CHECK(Greyed("HDR peak") && !strcmp(Item("HDR peak")->statusbar, "HDR is off"),
		"HDR peak says %s", Item("HDR peak")->statusbar);
	CHECK(!Greyed("color space"), "the colour space greyed with HDR off");
	before = restarts;
	CHECK(Slide("HDR...", 1), "HDR Right");
	CHECK(!strcmp(Str("r_hdr"), "1") && restarts == before, "r_hdr %s after Right, %d restarts: not live",
		Str("r_hdr"), restarts - before);
	CHECK(!Greyed("HDR peak"), "HDR peak greyed with HDR on: %s", Item("HDR peak")->statusbar);
	CHECK(strstr(Item("HDR peak")->statusbar, "3.2") != NULL, "HDR peak does not show the headroom: %s",
		Item("HDR peak")->statusbar);
	CHECK(Greyed("color space") && !strcmp(Item("color space")->statusbar, "set by HDR"),
		"colour space with HDR on: greyed %d, %s", Greyed("color space"), Item("color space")->statusbar);
	CheckStatus("HDR peak at 3.2", Item("HDR peak")->statusbar);
	HdrOpen("metal", "16", "1", "0");
	CHECK(!Greyed("HDR peak"), "HDR peak greyed at headroom 16");
	CheckStatus("HDR peak at 16", Item("HDR peak")->statusbar);
	HdrOpen("metal", "3.2", "0", "0");
	Slide("HDR...", 1);
	Slide("HDR peak", 1);
	CHECK(Cvar_VariableValue("r_hdr_peak") == 4.5f, "r_hdr_peak %s after Right", Str("r_hdr_peak"));
	Apply();
	CHECK(Writes("r_hdr") == 1 && !strcmp(Str("r_hdr"), "1"), "apply wrote r_hdr again (%d writes)", Writes("r_hdr"));
	CHECK(Writes("metal_colorspace") == 0, "apply wrote the colour space while HDR sets it");

	/* opened with r_hdr 1: shows on; Left turns it off at once, and the peak greys again */
	HdrOpen("metal", "3.2", "1", "0");
	CHECK(!strcmp(Shown("HDR..."), "on"), "HDR shows %s with r_hdr 1", Shown("HDR..."));
	CHECK(Slide("HDR...", -1) && !strcmp(Str("r_hdr"), "0"), "r_hdr %s after Left", Str("r_hdr"));
	CHECK(Greyed("HDR peak") && !strcmp(Item("HDR peak")->statusbar, "HDR is off"),
		"HDR peak after Left says %s", Item("HDR peak")->statusbar);

	SetCv("r_hdr", "0");
	SetCv("r_hdr_headroom", "-1");
	SetCv("r_presentation", "0");
}

/* TASK196 (HD5), TASK335: a colour space choice is written at once, and an HDR toggle greys the item and brings it back */
static void
test_colorspace_choice_and_hdr(void)
{
	HdrOpen("metal", "3.2", "0", "0");
	CHECK(Slide("color space", 1) && !strcmp(Shown("color space"), "sRGB"), "Right");
	CHECK(!strcmp(Str("metal_colorspace"), "1"), "the choice wrote metal_colorspace %s", Str("metal_colorspace"));

	/* close the page HDR and open it again */
	menu = main_menu;
	Cursor("HDR...");
	Menu_SelectItem(menu);
	menu = sub_menu;
	CHECK(!strcmp(Shown("color space"), "sRGB"), "re-opened page lost the choice: %s", Shown("color space"));

	/* HDR on greys it, HDR off enables it again: the choice is back */
	Slide("HDR...", 1);
	CHECK(Greyed("color space"), "colour space not greyed with HDR on");
	Slide("HDR...", -1);
	CHECK(!Greyed("color space") && !strcmp(Shown("color space"), "sRGB"),
		"HDR toggle lost the choice: %s", Shown("color space"));
	CHECK(!strcmp(Str("metal_colorspace"), "1"), "HDR left metal_colorspace %s", Str("metal_colorspace"));

	SetCv("metal_colorspace", "0");
	SetCv("r_hdr", "0");
}

/*
 * TASK204: the settings optimizer's screen, reached from the ray-tracing screen. Fourteen items under every
 * renderer; greyed with their reasons; ranking writes optimize_rank only; run says first that it ends the
 * game and runs on the second select; flip, save and accept act on B and write no tuning setting.
 */
static menucommon_s *
OptItem(menuframework_s *m, const char *name)
{
	for (int i = 0; i < m->nitems; i++)
	{
		const menucommon_s *c = m->items[i];

		if (c->name && !strcmp(c->name, name))
		{
			m->cursor = i;
			return m->items[i];
		}
	}

	printf("FAIL: no optimizer item named \"%s\"\n", name);
	failed++;
	exit(1);
}

static menuframework_s *
OpenOpt(const char *renderer, const char *avail, const char *modes)
{
	menucommon_s *e;

	SetCv("r_rt_available", avail);
	AdvPage(renderer, modes);
	e = OptItem(rt_menu, "optimizer...");
	CHECK(!(e->flags & QMF_GRAYED), "the optimizer's entry is greyed");
	Menu_SelectItem(rt_menu);
	CHECK(menu != rt_menu && menu->keepview && menu->preview, "the optimizer's screen did not open");
	return menu;
}

static void
test_optimizer_screen(void)
{
	static const char *const names[] = { "3D resolution", "ray tracing", "HDR", "scaler", "denoised scaler",
		"all light", "target", "set name", "run", "cancel", "see the result", "save the result" };
	static const char *const refs[] = { "metal", "mylib" };
	menuframework_s *om;
	menufield_s *name;

	/* the same twelve items under every renderer and capability; another renderer greys them all */
	for (size_t r = 0; r < sizeof(refs) / sizeof(refs[0]); r++)
	{
		for (int a = 0; a < 2; a++)
		{
			opt_state_b.bname[0] = '\0';
			om = OpenOpt(refs[r], a ? "1" : "0", r ? "1" : "15");
			CHECK(om->nitems == 12, "%s ray tracing %d: the optimizer screen has %d items", refs[r], a, om->nitems);
			for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
			{
				const menucommon_s *c = OptItem(om, names[i]);

				if (r)
				{
					CHECK((c->flags & QMF_GRAYED) && c->statusbar &&
						!strcmp(c->statusbar, "the optimizer needs the Metal renderer"),
						"%s: %s greyed %d, %s", refs[r], names[i], (c->flags & QMF_GRAYED) != 0,
						c->statusbar ? c->statusbar : "(none)");
				}
				/* every greyed item says why; a status bar on a live item does not stand in for it */
				CHECK(!(c->flags & QMF_GRAYED) || (c->statusbar && c->statusbar[0]), "%s: %s greyed with no reason",
					refs[r], names[i]);
				CHECK((c->flags & QMF_GRAYED) || (c->statusbar && c->statusbar[0]), "%s: %s live with no note",
					refs[r], names[i]);
			}
		}
	}

	/* Metal, everything the device has, no run and no result */
	SetCv("optimize_rank", "rt resolution hdr upscale denoise presentation");
	SetCv("optimize_target", "60");
	SetCv("optimize_state", "0");
	SetCv("r_hdr_headroom", "4");
	opt_state_b.bname[0] = '\0';
	om = OpenOpt("metal", "1", "15");
	CHECK(!(OptItem(om, "3D resolution")->flags & QMF_GRAYED), "resolution greyed");
	CHECK(!(OptItem(om, "run")->flags & QMF_GRAYED), "run greyed: %s", OptItem(om, "run")->statusbar);
	CHECK((OptItem(om, "cancel")->flags & QMF_GRAYED) && !strcmp(OptItem(om, "cancel")->statusbar, "no run is on"),
		"cancel is live with no run");
	for (int i = 10; i < 12; i++)
	{
		CHECK(OptItem(om, names[i])->flags & QMF_GRAYED, "%s live with no result", names[i]);
	}

	/* a capability that is false greys its priority with the reason, and left and right change nothing */
	SetCv("r_rt_available", "0");
	om->draw(om);
	CHECK((OptItem(om, "ray tracing")->flags & QMF_GRAYED) &&
		!strcmp(OptItem(om, "ray tracing")->statusbar, "no ray tracing on this device"), "rt rule");
	CHECK(OptItem(om, "denoised scaler")->flags & QMF_GRAYED, "the denoised scaler live without ray tracing");
	(void)OptItem(om, "ray tracing");
	Menu_SlideItem(om, -1);
	Menu_SlideItem(om, 1);
	CHECK(!strcmp(Str("optimize_rank"), "rt resolution hdr upscale denoise presentation"), "a greyed priority moved: %s",
		Str("optimize_rank"));
	CHECK(Writes("optimize_rank") == 0, "a greyed priority wrote optimize_rank");
	SetCv("r_rt_available", "1");

	/* TASK193: the presentation's row asks the presentation item's rule: live under Ray traced, greyed without the
	   temporal scaler */
	SetCv("r_presentation", "3");
	om->draw(om);
	CHECK(!(OptItem(om, "all light")->flags & QMF_GRAYED), "the presentation's row greyed under Ray traced");
	SetCv("r_metalfx_modes", "3");
	om->draw(om);
	CHECK((OptItem(om, "all light")->flags & QMF_GRAYED) &&
		!strcmp(OptItem(om, "all light")->statusbar, "needs the MetalFX temporal scaler"), "the row without the scaler");
	SetCv("r_metalfx_modes", "15");
	SetCv("r_presentation", "0");
	om->draw(om);

	/* ranking: denoising up one place writes optimize_rank and only it */
	(void)OptItem(om, "denoised scaler");
	Menu_SlideItem(om, -1);
	CHECK(!strcmp(Str("optimize_rank"), "rt resolution hdr denoise upscale presentation"), "rank is %s",
		Str("optimize_rank"));
	CHECK(Writes("optimize_rank") == 1, "optimize_rank written %d times", Writes("optimize_rank"));

	/* run: the first select tells, the second runs; the target is written at the run, never before */
	cbuf_last[0] = '\0';
	name = (menufield_s *)OptItem(om, "set name");
	CHECK(!strcmp(name->buffer, "optimized"), "the name field holds %s", name->buffer);
	(void)OptItem(om, "run");
	Menu_SelectItem(om);
	CHECK(!cbuf_last[0], "the first select of run queued %s", cbuf_last);
	CHECK(Writes("optimize_target") == 0, "the target was written before the run");
	CHECK(!strcmp(((menucommon_s *)OptItem(om, "run: ends the game"))->statusbar,
		VIDOPT_ARMED), "no warning");
	Menu_SelectItem(om);
	CHECK(!strcmp(cbuf_last, "optimize run optimized\n"), "the second select queued %s", cbuf_last);
	CHECK(res_from_menu == 1, "the run was not marked as the menu's (%d)", res_from_menu);
	CHECK(Writes("optimize_target") == 1, "the target was written %d times", Writes("optimize_target"));

	/* a run on: run greyed, cancel live and queues the command */
	SetCv("optimize_state", "1");
	om = OpenOpt("metal", "1", "15");
	CHECK(OptItem(om, "run")->flags & QMF_GRAYED, "run live during a run");
	CHECK(!(OptItem(om, "cancel")->flags & QMF_GRAYED), "cancel greyed during a run");
	cbuf_last[0] = '\0';
	Menu_SelectItem(om);
	CHECK(!strcmp(cbuf_last, "optimize cancel\n"), "cancel queued %s", cbuf_last);
	SetCv("optimize_state", "0");

	/* a result: see and save live; neither writes a tuning setting */
	int tune_writes = 0;

	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		tune_writes += Writes(VidRules_PresetCvar(i, NULL));
	}
	opt_state_b.side = 1;
	snprintf(opt_state_b.bname, sizeof(opt_state_b.bname), "optimized");
	/* a preset the player loaded into B (rt_preset ab) is no result: no run has finished */
	opt_result = 0;
	om = OpenOpt("metal", "1", "15");
	for (int i = 10; i < 12; i++)
	{
		const menucommon_s *c = OptItem(om, names[i]);

		CHECK((c->flags & QMF_GRAYED) && c->statusbar && strstr(c->statusbar, "no result yet"),
			"%s with a player's B: greyed %d, %s", names[i], (c->flags & QMF_GRAYED) != 0,
			c->statusbar ? c->statusbar : "(none)");
	}
	/* a run is on and B holds its trial candidate: greyed with the run's reason */
	snprintf(opt_state_b.bname, sizeof(opt_state_b.bname), "optimize");
	SetCv("optimize_state", "1");
	om = OpenOpt("metal", "1", "15");
	for (int i = 10; i < 12; i++)
	{
		const menucommon_s *c = OptItem(om, names[i]);

		CHECK((c->flags & QMF_GRAYED) && c->statusbar && strstr(c->statusbar, "a run is on"),
			"%s mid-run: greyed %d, %s", names[i], (c->flags & QMF_GRAYED) != 0,
			c->statusbar ? c->statusbar : "(none)");
	}
	/* a result left by an earlier run, and a new run on: still greyed */
	opt_result = 1;
	snprintf(opt_state_b.bname, sizeof(opt_state_b.bname), "optimized");
	om = OpenOpt("metal", "1", "15");
	for (int i = 10; i < 12; i++)
	{
		CHECK(OptItem(om, names[i])->flags & QMF_GRAYED, "%s live mid-run with an old result", names[i]);
	}
	/* the run finished: live, also with its result off B, as the page of the result leaves it (TASK391) */
	SetCv("optimize_state", "0");
	opt_state_b.bname[0] = '\0';
	om = OpenOpt("metal", "1", "15");
	for (int i = 10; i < 12; i++)
	{
		CHECK(!(OptItem(om, names[i])->flags & QMF_GRAYED), "%s greyed with a result", names[i]);
	}
	/* TASK332: "see the result" opens the result screen, and its result on B again */
	cbuf_last[0] = '\0';
	(void)OptItem(om, "see the result");
	Menu_SelectItem(om);
	CHECK(menu != om && !cbuf_last[0] && res_choices[OPTCHOICE_OPEN] == 1, "review: %s, open %d", cbuf_last,
		res_choices[OPTCHOICE_OPEN]);
	menu->close(menu);
	menu = om;

	name = (menufield_s *)OptItem(om, "set name");
	snprintf(name->buffer, sizeof(name->buffer), "mine");
	(void)OptItem(om, "save the result");
	Menu_SelectItem(om);
	CHECK(opt_saves == 1 && !strcmp(opt_saved_name, "mine"), "save: %d saves, name %s", opt_saves, opt_saved_name);
	/* TASK384: the longest name is saved whole, and the line that says so is cut at its end */
	om->draw(om);
	CHECK(!strcmp(om->statusbar, "saved the result as mine"), "saved: %s", om->statusbar);
	snprintf(name->buffer, sizeof(name->buffer), "abcdefghijklmnopqrstuvwxyz012345");
	Menu_SelectItem(om);
	om->draw(om);
	CHECK(opt_saves == 2 && !strcmp(opt_saved_name, name->buffer) &&
		!strcmp(om->statusbar, "saved the result as abcdefghijklmnopqrst"), "a long name: %s, %s", opt_saved_name, om->statusbar);

	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		tune_writes -= Writes(VidRules_PresetCvar(i, NULL));
	}
	CHECK(tune_writes == 0, "the page wrote a tuning setting");

	/* a name that is no name greys run and save, with the rule's reason */
	snprintf(name->buffer, sizeof(name->buffer), "a/b");
	om->draw(om);
	(void)OptItem(om, "run");
	CHECK(OptItem(om, "run")->flags & QMF_GRAYED && OptItem(om, "save the result")->flags & QMF_GRAYED, "a bad name");
	opt_state_b.bname[0] = '\0';
	opt_state_b.side = 0;
}

/*
 * TASK332: the result screen. Its four items greyed by the rules, keep and flip as optimize.c's choices, cancel
 * queued, and the close hook (every way out) going back; it is pushed once however often it is asked for.
 */
static void
test_optimizer_result_screen(void)
{
	menuframework_s *rm;
	char buf[VIDOPTRES_LINELEN];

	memset(res_choices, 0, sizeof(res_choices));
	memset(&res_view, 0, sizeof(res_view));
	res_view.outcome = VIDOPTRES_MET;
	res_view.target_ms = 16.0f;
	res_view.result_ms = 10.0f;
	res_view.nchanges = 1;
	res_view.side = 1;
	res_rows = VidRules_PresetNum();
	for (int i = 0; i < res_rows; i++)
	{
		res_before[i] = res_after[i] = "1";
	}
	res_after[0] = "0";

	menu = NULL;
	M_Menu_OptimizeResult_f();
	rm = menu;
	CHECK(rm && rm->nitems == VIDOPTRES_NCHOICES && rm->close, "the result screen did not open");
	CHECK(res_choices[OPTCHOICE_OPEN] == 1, "opening did not put the result on B");
	CHECK(rm && rm->cursor == VIDOPTRES_KEEP, "the cursor opened on %d", rm ? rm->cursor : -1);
	menu = NULL;
	M_Menu_OptimizeResult_f();
	CHECK(menu == NULL, "the screen was pushed twice");
	rm->draw(rm);
	for (int i = 0; i < VIDOPTRES_NCHOICES; i++)
	{
		const menucommon_s *c = rm->items[i];
		const vidrule_t r = VidRules_OptimizeChoice(i, &res_view);

		CHECK(!strcmp(c->name, VidRules_OptimizeChoiceLabel(i)) && !(c->flags & QMF_GRAYED) == r.enabled &&
			!strcmp(c->statusbar, r.text), "item %d: %s", i, c->name);
	}
	snprintf(buf, sizeof(buf), "%s", VidRules_OptimizeChoiceLabel(VIDOPTRES_KEEP));
	(void)OptItem(rm, buf);
	Menu_SelectItem(rm);
	(void)OptItem(rm, VidRules_OptimizeChoiceLabel(VIDOPTRES_FLIP));
	Menu_SelectItem(rm);
	CHECK(res_choices[OPTCHOICE_KEEP] == 1 && res_choices[OPTCHOICE_FLIP] == 1, "keep %d, flip %d",
		res_choices[OPTCHOICE_KEEP], res_choices[OPTCHOICE_FLIP]);
	/* cancel is greyed with no run on: nothing queued */
	cbuf_last[0] = '\0';
	(void)OptItem(rm, VidRules_OptimizeChoiceLabel(VIDOPTRES_CANCEL));
	Menu_SelectItem(rm);
	CHECK(!cbuf_last[0], "a greyed cancel queued %s", cbuf_last);

	/* a run on: cancel live and queued; keep greyed and not called */
	res_view.outcome = VIDOPTRES_RUNNING;
	rm->draw(rm);
	Menu_SelectItem(rm);
	CHECK(!strcmp(cbuf_last, "optimize cancel\n"), "cancel queued %s", cbuf_last);
	(void)OptItem(rm, VidRules_OptimizeChoiceLabel(VIDOPTRES_KEEP));
	Menu_SelectItem(rm);
	CHECK(res_choices[OPTCHOICE_KEEP] == 1, "a greyed keep was chosen");

	/* every way out goes back; then it opens again, and with your settings meeting the target (TASK338) the
	   cursor is on "go back", keep still live */
	rm->close(rm);
	CHECK(res_choices[OPTCHOICE_BACK] == 1, "leaving did not go back");
	res_view.outcome = VIDOPTRES_MET;
	res_view.start_ms = 16.0f;
	menu = NULL;
	M_Menu_OptimizeResult_f();
	CHECK(menu == rm, "the screen did not open again");
	CHECK(rm->cursor == VIDOPTRES_BACK, "your settings meet the target: the cursor on %d", rm->cursor);
	CHECK(!(OptItem(rm, "keep the result")->flags & QMF_GRAYED), "your settings meet the target: keep greyed");
	rm->close(rm);
	res_view.start_ms = 0;

	/* TASK332 review: a full menu stack refuses the screen: the result taken off B again, and review opens
	   it later */
	push_refused = 1;
	menu = NULL;
	M_Menu_OptimizeResult_f();
	CHECK(menu == NULL && res_choices[OPTCHOICE_OPEN] == 3 && res_choices[OPTCHOICE_BACK] == 3,
		"a refused screen: open %d, back %d", res_choices[OPTCHOICE_OPEN], res_choices[OPTCHOICE_BACK]);
	push_refused = 0;
	M_Menu_OptimizeResult_f();
	CHECK(menu == rm, "the screen did not open after a refused push");
	rm->close(rm);
	res_rows = 0;
	memset(&res_view, 0, sizeof(res_view));
}

/* the text drawn since num_drawn was 0, as lines: a new line where y changes or x jumps; line i's y (units) in ys */
#define DRAWN_LINES 64
static int
DrawnLines(char lines[DRAWN_LINES][VIDOPTRES_LINELEN], float ys[DRAWN_LINES], float scale)
{
	int n = 0, len = 0;

	for (int i = 0; i < num_drawn && i < MAXDRAWN; i++)
	{
		const int next = n && len && drawn[i].y == drawn[i - 1].y && drawn[i].x == drawn[i - 1].x + (int)(8 * scale);

		if (!next)
		{
			if (n == DRAWN_LINES)
			{
				break;
			}
			n++;
			len = 0;
			ys[n - 1] = drawn[i].y / scale;
		}
		if (len < VIDOPTRES_LINELEN - 1)
		{
			lines[n - 1][len++] = (char)drawn[i].num;
		}
		lines[n - 1][len] = '\0';
	}
	return n;
}

/*
 * TASK332 review: the result screen lists every setting the result changes, by its menu name with its old and
 * new value, however many: a result sets at most OPT_NCV settings (optimize.c's Opt_Set), so here every one of
 * them changes. The lines start below the banner (M_Banner) and the last item ends above the status bar, down
 * to the smallest virtual height, 240.
 */
static void
test_optimizer_result_lists_every_change(void)
{
	/* each cvar a result may set, a change of it, and the line the screen shows for it */
	static const struct { const char *cvar, *before, *after, *line; } changes[] = {
		{ "r_rt_shadows", "0", "1", "shadows: off -> on" },
		{ "r_rt_sun", "1", "0", "sun: on -> off" },
		{ "r_rt_ao", "0", "1", "ambient occlusion: off -> on" },
		{ "r_rt_water", "1", "0", "water reflections: on -> off" },
		{ "r_rt_gunshadow", "0", "1", "gun shadow: off -> on" },
		{ "r_rt_ao_rays", "2", "1", "AO rays: 2 rays -> 1 ray" },
		{ "r_rt_ao_scale", "1", "0.5", "AO size: full -> 1/2" },
		{ "r_rt_water_hits", "1", "0", "reflection: map surfaces -> picture only" },
		{ "r_hdr", "1", "0", "HDR: on -> off" },
		{ "r_metalfx", "2", "1", "MetalFX scaler: temporal -> spatial" },
		{ "r_metalfx_scale", "1", "0.5", "3D resolution: full -> 1/2" },
	};
	static const struct { int w, h; float scale; } screens[] = {
		{ 320, 240, 1 },
		{ 640, 240, 1 },	/* r_menuscale auto's smallest virtual screen */
		{ 640, 480, 2 },
		{ 640, 360, 1 },	/* the iOS screens' virtual height (test_pointer_boxes_are_what_is_drawn) */
		{ 1280, 960, 4 },
	};
	char lines[DRAWN_LINES][VIDOPTRES_LINELEN], header[VIDOPTRES_LINELEN];
	float ys[DRAWN_LINES];
	menuframework_s *rm;

	CHECK(sizeof(changes) / sizeof(changes[0]) == OPT_NCV, "the test changes %d settings, a result may set %d",
		(int)(sizeof(changes) / sizeof(changes[0])), OPT_NCV);
	memset(res_choices, 0, sizeof(res_choices));
	memset(&res_view, 0, sizeof(res_view));
	res_view.outcome = VIDOPTRES_MET;
	res_view.target_ms = 16.0f;
	res_view.start_ms = 20.0f;
	res_view.result_ms = 10.0f;
	res_view.nchanges = OPT_NCV;
	res_view.side = 1;
	res_rows = VidRules_PresetNum();
	for (int i = 0; i < res_rows; i++)
	{
		res_before[i] = res_after[i] = "1";
	}
	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		int row = -1;

		CHECK(!strcmp(changes[cv].cvar, OptSearch_CvarName(cv)), "change %d is %s, the result's cvar %s", cv,
			changes[cv].cvar, OptSearch_CvarName(cv));
		for (int i = 0; i < res_rows; i++)
		{
			if (!strcmp(VidRules_PresetCvar(i, NULL), changes[cv].cvar))
			{
				row = i;
			}
		}
		CHECK(row >= 0, "%s is no preset row", changes[cv].cvar);
		if (row >= 0)
		{
			res_before[row] = changes[cv].before;
			res_after[row] = changes[cv].after;
		}
	}

	menu = NULL;
	M_Menu_OptimizeResult_f();
	rm = menu;
	CHECK(rm != NULL, "the result screen did not open");
	if (!rm)
	{
		return;
	}
	/* each screen twice: your settings miss the target, then (TASK338) they meet it, still four lines of text */
	for (size_t v = 0; v < 2 * sizeof(screens) / sizeof(screens[0]); v++)
	{
		const size_t s = v % (sizeof(screens) / sizeof(screens[0]));
		const int meets = v >= sizeof(screens) / sizeof(screens[0]);
		const float vh = screens[s].h / screens[s].scale;
		int n, found_header = 0, last_line = -1;
		float title_bottom, first_item, last_bottom;

		res_view.start_ms = meets ? 12.0f : 20.0f;
		if (meets)
		{
			snprintf(header, sizeof(header), "no change advised; in use: the result");
		}
		else
		{
			snprintf(header, sizeof(header), "changes %d settings; in use: the result", OPT_NCV);
		}
		viddef.width = screens[s].w;
		viddef.height = screens[s].h;
		test_scale = screens[s].scale;
		num_drawn = 0;
		rm->draw(rm);
		n = DrawnLines(lines, ys, test_scale);
		title_bottom = rm->y + ((const menucommon_s *)rm->items[0])->y - Menu_TitleGap(rm) + 8;
		CHECK(rm->title && title_bottom >= 8, "%dx%d: the title ends at %g", screens[s].w, screens[s].h, title_bottom);
		first_item = rm->y + ((const menucommon_s *)rm->items[0])->y;
		last_bottom = rm->y + ((const menucommon_s *)rm->items[rm->nitems - 1])->y + 10;

		for (int i = 0; i < n; i++)
		{
			found_header |= !strcmp(lines[i], header);
			CHECK(!strstr(lines[i], "more"), "%dx%d: a line folds the list: \"%s\"", screens[s].w, screens[s].h,
				lines[i]);
		}
		CHECK(found_header, "%dx%d: no line \"%s\"", screens[s].w, screens[s].h, header);
		for (int cv = 0; cv < OPT_NCV; cv++)
		{
			int at = -1;

			for (int i = 0; i < n; i++)
			{
				if (!strcmp(lines[i], changes[cv].line))
				{
					at = i;
				}
			}
			CHECK(at >= 0, "%dx%d: the change of %s is not listed as \"%s\"", screens[s].w, screens[s].h,
				changes[cv].cvar, changes[cv].line);
			if (at > last_line)
			{
				last_line = at;
			}
		}
		printf("%dx%d scale %g, result screen: %d lines, title bottom %g, first line %g, last line %g, "
			"first item %g, last item bottom %g of %g (status bar at %g)\n", screens[s].w, screens[s].h,
			test_scale, n, title_bottom, n ? ys[0] : 0.0f, (last_line >= 0) ? ys[last_line] : 0.0f, first_item,
			last_bottom, vh, vh - 8);
		CHECK(n > 0 && ys[0] >= title_bottom, "%dx%d: the first line (%g) is over the title (bottom %g)",
			screens[s].w, screens[s].h, n ? ys[0] : 0.0f, title_bottom);
		CHECK(last_line >= 0 && ys[last_line] + 10 <= first_item, "%dx%d: the items (%g) are over the list",
			screens[s].w, screens[s].h, first_item);
		CHECK(last_bottom <= vh - 8, "%dx%d: the last item ends at %g, over the status bar at %g", screens[s].w,
			screens[s].h, last_bottom, vh - 8);
	}
	rm->close(rm);
	viddef.width = 640;
	viddef.height = 480;
	test_scale = 1;
	res_rows = 0;
	memset(&res_view, 0, sizeof(res_view));
}

/* ---- the pointer (TASK175 slice 2c-3) ---- */

static menuframework_s pt_menu;
static menuaction_s pt_left, pt_right, pt_bind, pt_grey;
static menuseparator_s pt_sep;
static menulist_s pt_spin, pt_greyspin, pt_list;
static menuslider_s pt_slider;
static menufield_s pt_field;
static menubitmap_s pt_bitmap, pt_plaque;
static int pt_calls, pt_lastkey;

static void PtCall(void *self) { (void)self; pt_calls++; }
static void PtOwner(void *self) { (void)self; }

/* the key function: what the press sent; Enter selects, as Default_MenuKey does */
static const char *
PtKey(menuframework_s *m, int key)
{
	pt_lastkey = key;

	return (key == K_ENTER && Menu_SelectItem(m)) ? menu_move_sound : NULL;
}

static void
PtAdd(void *item, int type, unsigned flags, const char *name, int x, int y)
{
	menucommon_s *c = item;

	c->type = type;
	c->flags = flags;
	c->name = name;
	c->x = x;
	c->y = y;
	c->callback = PtCall;
	Menu_AddItem(&pt_menu, item);
}

enum { PT_LEFT, PT_RIGHT, PT_SEP, PT_SPIN, PT_SLIDER, PT_FIELD, PT_BIND, PT_GREY, PT_GREYSPIN, PT_PLAQUE, PT_BITMAP, PT_LIST };

/* one menu with an item of every type, at menu position 320 pixels, 10 units */
static void
PtOpen(float scale)
{
	static const char *choices[] = { "one", "two", "three", NULL };
	static const char *rows[] = { "aa", "bbbb", NULL };

	test_scale = scale;
	memset(&pt_menu, 0, sizeof(pt_menu));
	pt_menu.x = 320;
	pt_menu.y = 10;
	pt_menu.key = PtKey;
	PtAdd(&pt_left, MTYPE_ACTION, QMF_LEFT_JUSTIFY, "left", 0, 0);
	PtAdd(&pt_right, MTYPE_ACTION, 0, "right", 0, 10);
	PtAdd(&pt_sep, MTYPE_SEPARATOR, 0, "title", 0, 20);
	pt_spin.itemnames = choices;
	pt_spin.curvalue = 0;
	PtAdd(&pt_spin, MTYPE_SPINCONTROL, 0, "spin", 0, 40);
	pt_slider.cvar = "pt_slide";
	pt_slider.minvalue = 0;
	pt_slider.maxvalue = 1;
	SetCv("pt_slide", "0.5");
	PtAdd(&pt_slider, MTYPE_SLIDER, 0, "slider", 0, 50);
	pt_field.visible_length = 8;
	pt_field.length = 8;
	PtAdd(&pt_field, MTYPE_FIELD, 0, "field", 0, 70);
	PtAdd(&pt_bind, MTYPE_ACTION, QMF_GRAYED, "bind", 0, 90);
	pt_bind.generic.ownerdraw = PtOwner;
	PtAdd(&pt_grey, MTYPE_ACTION, QMF_GRAYED, "grey", 0, 100);
	pt_greyspin.itemnames = choices;
	pt_greyspin.curvalue = 0;
	PtAdd(&pt_greyspin, MTYPE_SPINCONTROL, QMF_GRAYED, "greyspin", 0, 110);
	pt_plaque.width = 20;
	pt_plaque.height = 40;
	PtAdd(&pt_plaque, MTYPE_BITMAP, QMF_INACTIVE, "plaque", 10, 130);
	pt_bitmap.width = 60;
	pt_bitmap.height = 20;
	PtAdd(&pt_bitmap, MTYPE_BITMAP, 0, "bitmap", 40, 130);
	pt_list.itemnames = rows;
	PtAdd(&pt_list, MTYPE_LIST, 0, "list", 0, 150);
	pt_calls = pt_lastkey = 0;
}

/* The item at ux units right of the menu's x and uy units below its y. */
static int
PtHit(float ux, float uy)
{
	return Menu_HitTest(&pt_menu, pt_menu.x + ux * test_scale, (pt_menu.y + uy) * test_scale, test_scale);
}

static void
test_pointer_hits_every_type(void)
{
	for (int scale = 1; scale <= 4; scale++)
	{
		PtOpen(scale);

		/* left justified: from -16 to the right, 8 a letter; the edges */
		CHECK(PtHit(-16, 0) == PT_LEFT, "scale %d: the first pixel of the text", scale);
		CHECK(PtHit(-16.5f, 0) == -1, "scale %d: left of the text", scale);
		CHECK(PtHit(15.5f, 7) == PT_LEFT, "scale %d: the last letter", scale);
		CHECK(PtHit(16, 0) == -1, "scale %d: right of the text", scale);
		CHECK(PtHit(0, -1) == PT_LEFT, "scale %d: half the gap above", scale);
		CHECK(PtHit(0, -1.5f) == -1, "scale %d: above the first item", scale);

		/* to the left of -8, 8 a letter */
		CHECK(PtHit(-48, 14) == PT_RIGHT && PtHit(-8.5f, 14) == PT_RIGHT, "scale %d: right justified", scale);
		CHECK(PtHit(-48.5f, 14) == -1 && PtHit(-8, 14) == -1, "scale %d: beside it", scale);

		/* rows 10 apart meet in the middle of their gap */
		CHECK(PtHit(-12, 8.5f) == PT_LEFT && PtHit(-12, 9) == PT_RIGHT, "scale %d: no dead line in a list", scale);

		CHECK(PtHit(-12, 24) == -1, "scale %d: a separator is no item", scale);
		CHECK(PtHit(-12, 34) == -1, "scale %d: the gap between two groups", scale);

		CHECK(PtHit(-20, 44) == PT_SPIN && PtHit(0, 44) == PT_SPIN && PtHit(39, 44) == PT_SPIN, "scale %d: spin", scale);
		CHECK(PtHit(40, 44) == -1, "scale %d: right of the spin's value", scale);
		CHECK(PtHit(-20, 54) == PT_SLIDER && PtHit(100, 54) == PT_SLIDER, "scale %d: slider", scale);
		CHECK(PtHit(160, 54) == -1, "scale %d: right of the slider's number", scale);
		CHECK(PtHit(20, 65.5f) == PT_FIELD && PtHit(90, 82) == PT_FIELD, "scale %d: the field's frame", scale);
		CHECK(PtHit(96, 74) == -1 && PtHit(20, 64) == -1, "scale %d: outside the field", scale);
		CHECK(PtHit(60, 94) == PT_BIND, "scale %d: the binding drawn beside its action", scale);

		/* greyed: found, so its reason can be shown */
		CHECK(PtHit(-12, 104) == PT_GREY && PtHit(20, 114) == PT_GREYSPIN, "scale %d: greyed", scale);

		CHECK(PtHit(-12, 154) == PT_LIST, "scale %d: list", scale);
		CHECK(PtHit(-12, 220) == -1, "scale %d: below the menu", scale);

		/* a bitmap does not move with its menu */
		CHECK(Menu_HitTest(&pt_menu, 40 * scale, 130 * scale, scale) == PT_BITMAP &&
			Menu_HitTest(&pt_menu, 99 * scale, 149 * scale, scale) == PT_BITMAP, "scale %d: bitmap", scale);
		CHECK(Menu_HitTest(&pt_menu, 100 * scale, 140 * scale, scale) == -1, "scale %d: beside the bitmap", scale);
		CHECK(Menu_HitTest(&pt_menu, 15 * scale, 140 * scale, scale) == -1, "scale %d: an inactive bitmap", scale);
	}

	/* a menu taller than the screen starts above it */
	PtOpen(2);
	pt_menu.y = -45;
	CHECK(Menu_HitTest(&pt_menu, 320, 0, 2) == PT_SPIN, "the row at the top edge");
	CHECK(Menu_HitTest(&pt_menu, 320 - 24, -86, 2) == PT_LEFT, "off the screen, the box is still the item's");

	PtOpen(1);
	CHECK(Menu_HitTest(&pt_menu, -1, -1, 1) == -1, "no position");
	CHECK(Menu_HitTest(&pt_menu, -1e30f, 14, 1) == -1 && Menu_HitTest(&pt_menu, 1e30f, 1e30f, 1) == -1, "huge");
	CHECK(Menu_HitTest(&pt_menu, NAN, NAN, 1) == -1 && Menu_HitTest(&pt_menu, 300, NAN, 1) == -1, "not a number");
	pt_menu.nitems = 0;
	CHECK(PtHit(0, 0) == -1, "a menu that draws itself has no item");
	test_scale = 1;
}

/* a field's frame: the characters Field_Draw puts around its text */
static int
IsFrame(int k)
{
	return drawn[k].num >= 18 && drawn[k].num <= 26;
}

/*
 * Every letter an item of the menu draws selects that item, at its corner
 * pixels and its middle. So does a field's frame, but where another item's
 * letter is over it that one is meant, and where two frames overlap one of
 * the two.
 */
static void
CheckDrawnIsHit(const char *page, menuframework_s *m, float scale)
{
	const float size = 8 * scale, at[5][2] = { { 0.5f, 0.5f }, { size - 0.5f, 0.5f }, { 0.5f, size - 0.5f },
		{ size - 0.5f, size - 0.5f }, { size / 2, size / 2 } };

	num_drawn = 0;

	for (int i = 0; i < m->nitems; i++)
	{
		const menucommon_s *c = m->items[i];
		menuframework_s one = *m;

		if (c->type == MTYPE_SEPARATOR || (c->flags & QMF_INACTIVE))
		{
			continue;
		}

		one.nitems = 1;
		one.items[0] = m->items[i];
		one.cursor = -1;
		one.statusbar = NULL;
		one.title = NULL;	/* no item's */
		drawn_item = i;
		Menu_Draw(&one);
	}

	CHECK(num_drawn > 0 && num_drawn <= MAXDRAWN, "%s: %d letters", page, num_drawn);

	for (int k = 0; k < num_drawn && k < MAXDRAWN; k++)
	{
		const char *name = ((menucommon_s *)m->items[drawn[k].item])->name;

		for (int p = 0; p < 5; p++)
		{
			const float px = drawn[k].x + at[p][0], py = drawn[k].y + at[p][1];
			const int hit = Menu_HitTest(m, px, py, scale);
			int letter = 0, frame = 0;

			for (int o = 0; o < num_drawn && o < MAXDRAWN; o++)
			{
				if (drawn[o].item != drawn[k].item && px >= drawn[o].x && px < drawn[o].x + size &&
					py >= drawn[o].y && py < drawn[o].y + size)
				{
					letter |= !IsFrame(o);
					frame |= IsFrame(o) && drawn[o].item == hit;
				}
			}

			if (IsFrame(k) && (letter || frame))
			{
				continue;
			}

			CHECK(!letter, "%s, scale %g: \"%s\" draws over another item", page, scale, name ? name : "");
			CHECK(hit == drawn[k].item, "%s, scale %g: character %d of \"%s\" at %g %g is item %d, not %d",
				page, scale, drawn[k].num, name ? name : "", px, py, hit, drawn[k].item);
		}
	}
}

/* every menu videomenu.c builds */
enum { PAGE_VIDEO, PAGE_METALFX, PAGE_HDR, PAGE_ADVANCED, PAGE_RT, PAGE_AMOUNTS, PAGE_OPT, PAGE_TEXTURES, NUM_PAGES };
static const char *const page_names[NUM_PAGES] = { "video", "MetalFX", "HDR", "advanced", "ray tracing", "amounts", "tuning", "optimizer",
	"textures and models" };

/* one of the pages that Open went through */
static menuframework_s *
OpenedPage(int page)
{
	menu = (page == PAGE_VIDEO) ? main_menu : sub_menu;
	if (page == PAGE_HDR || page == PAGE_ADVANCED)
	{
		(void)Find((page == PAGE_HDR) ? "HDR peak" : "color intensity");
	}
	return menu;
}

static menuframework_s *
OpenPage(int page)
{
	Reset();
	SetCv("r_presentation", "0");
	SetCv("r_hdr_headroom", "4");
	SetCv("optimize_rank", "rt resolution hdr upscale denoise presentation");

	switch (page)
	{
		case PAGE_RT:
		case PAGE_AMOUNTS:
			OpenRT("1");
			RTSwitches("11110");
			rt_menu->draw(rt_menu);
			return (page == PAGE_RT) ? rt_menu : RTOpen("amounts...");
		case PAGE_OPT:
			return OpenOpt("metal", "1", "15");
		default:
			SetCv("r_rt_available", "1");
			Open("metal", "15");
			return (page == PAGE_TEXTURES) ? TexPage() : OpenedPage(page);
	}
}

static void
test_pointer_boxes_are_what_is_drawn(void)
{
	static const float scales[] = { 1, 1.25f, 1.5f, 2, 2.6f, 4 };
	const viddef_t was = viddef;

	for (size_t s = 0; s < sizeof(scales) / sizeof(scales[0]); s++)
	{
		test_scale = scales[s];
		viddef.width = 640 * test_scale;
		viddef.height = 360 * test_scale;

		for (int page = 0; page < NUM_PAGES; page++)
		{
			CheckDrawnIsHit(page_names[page], OpenPage(page), test_scale);
		}
	}

	viddef = was;
	test_scale = 1;
}

/* A press on the first letter of the value of item i; it must be that item's. */
static const char *
PressValue(menuframework_s *m, int i)
{
	const menucommon_s *c = m->items[i];
	const char *sound = Menu_PointerPress(m, m->x + c->x + 20 * test_scale, (m->y + c->y + 4) * test_scale);

	CHECK(m->cursor == i, "the press on \"%s\" went to item %d", c->name, m->cursor);

	return sound;
}

/*
 * Presses the spin control until it is back at the choice it had: each
 * choice of the mask must have been shown once, and no other. With one
 * choice a press does nothing and has no sound. frame, when not NULL, is
 * what the next frame does to the screen.
 */
static void
CheckCycle(const char *what, menuframework_s *m, menulist_s *l, unsigned allowed, void (*frame)(menuframework_s *))
{
	const int was = l->curvalue, num = __builtin_popcount(allowed);
	unsigned seen = 1u << was;
	int i, presses;

	for (i = 0; i < m->nitems - 1 && m->items[i] != l; i++)
	{
	}

	m->cursor = i;

	if (num == 1)
	{
		CHECK(!PressValue(m, i) && l->curvalue == was, "%s: one choice, and a press went to %d", what, l->curvalue);
		return;
	}

	for (presses = 1; presses <= 16; presses++)
	{
		CHECK(PressValue(m, i), "%s: press %d has no sound", what, presses);

		if (frame)
		{
			frame(m);
		}

		if (l->curvalue < 0 || l->curvalue > 31 || l->curvalue == was)
		{
			break;
		}

		seen |= 1u << l->curvalue;
	}

	CHECK(l->curvalue == was && presses == num && seen == allowed, "%s from %d: %d presses end at %d, seen %x, allowed %x",
		what, was, presses, l->curvalue, seen, allowed);
}

/* The next frame of a page: ref_metal reads r_metalfx (rm_fx_supported), then the page is drawn. */
static void
TuneFrame(menuframework_s *m)
{
	int fx = (int)Cvar_VariableValue("r_metalfx");

	while (fx > 0 && !((int)Cvar_VariableValue("r_metalfx_modes") & (1 << fx)))
	{
		fx--;
	}

	if (fx != (int)Cvar_VariableValue("r_metalfx"))
	{
		Cvar_SetValue("r_metalfx", fx);
	}

	m->draw(m);
}

/* Left and Right on "scaler" (every platform): each steps
   to the next mode the GPU has in its own direction, and stays when there is
   none, also after the renderer's frame has put back a mode it lacks */
static void
test_scaler_keys(void)
{
	static const char *const modes[] = { "3", "5", "7", "9", "15" };

	for (size_t k = 0; k < sizeof(modes) / sizeof(modes[0]); k++)
	{
		const int mask = atoi(modes[k]);

		for (int from = 1; from < 4; from++)
		{
			for (int dir = -1; dir <= 1; dir += 2)
			{
				const char value[2] = { (char)('0' + from), 0 };
				menulist_s *l;
				int want = from;

				if (!(mask & (1 << from)))
				{
					continue;
				}

				for (int i = from + dir; i >= 1 && i <= 3; i += dir)
				{
					if (mask & (1 << i))
					{
						want = i;
						break;
					}
				}

				Reset();
				SetCv("r_presentation", "0");
				SetCv("r_metalfx", value);
				Open("metal", modes[k]);
				TuneFrame(sub_menu);
				l = List("scaler");
				Slide("scaler", dir);
				TuneFrame(sub_menu);
				CHECK(l->curvalue == want - 1 && (int)Cvar_VariableValue("r_metalfx") == want,
					"modes %s from %d, key %d: at %d, cvar %g, not %d", modes[k], from, dir, l->curvalue + 1,
					Cvar_VariableValue("r_metalfx"), want);
			}
		}
	}
}

static void
test_pointer_cycles_every_spin_control(void)
{
	static const char *const modes[] = { "3", "5", "7", "9", "15" };
	static const char *const ranks[] = { "rt resolution hdr upscale denoise presentation", "hdr rt presentation", "rt", "" };
	char what[96];

	/* the scaler from every mode the GPU has; bit m of the mask is mode m; "off" is no choice of the row (TASK389) */
	for (size_t k = 0; k < sizeof(modes) / sizeof(modes[0]); k++)
	{
		const unsigned mask = atoi(modes[k]);

		for (int from = 1; from < 4; from++)
		{
			const char value[2] = { (char)('0' + from), 0 };

			if (!(mask & (1u << from)))
			{
				continue;
			}

			Reset();
			SetCv("r_presentation", "0");
			SetCv("r_metalfx", value);
			Open("metal", modes[k]);
			snprintf(what, sizeof(what), "scaler, modes %s", modes[k]);
			CheckCycle(what, sub_menu, List("scaler"), mask >> 1, NULL);
		}
	}

	RTForget();
	/* "ray tracing...": from each choice round to it again, and past one that the GPU lacks, which is shown and not written */
	for (int k = 0; k < 3; k++)
	{
		int presses = 0;

		Reset();
		SetCv("r_presentation", "0");
		SetCv("r_rt_available", "1");
		RTSwitches("00000");
		Open("metal", k ? "15" : "3");
		if (k == 2)
		{
			SetCv("r_presentation", "3");
			VID_MenuRestarted();
			main_menu->draw(main_menu);
		}
		{
			const menulist_s *l = List("ray tracing...");
			const char *const from = l->itemnames[l->curvalue];
			int seen = 0;

			do
			{
				PressValue(main_menu, main_menu->cursor = Find("ray tracing..."));
				main_menu->draw(main_menu);
				seen |= 1 << l->curvalue;
				presses++;
			}
			while (strcmp(l->itemnames[l->curvalue], from) && presses < 10);
			/* "some effects" too, where a test before had a mix of them */
			CHECK(presses == NumChoices(l) && seen == (1 << presses) - 1, "\"ray tracing...\", modes %s, from %s: %d presses, seen %x", k ? "15" : "3", from,
				presses, seen);
		}
	}
	SetCv("r_presentation", "0");
	RTSwitches("00000");

	/* the optimizer's priorities: each place there is, then off */
	for (size_t r = 0; r < sizeof(ranks) / sizeof(ranks[0]); r++)
	{
		for (int p = 0; p < VIDOPT_NPRI; p++)
		{
			menuframework_s *om = OpenPage(PAGE_OPT);
			menulist_s *l = (menulist_s *)om->items[p];
			int others = 0;

			SetCv("optimize_rank", ranks[r]);
			om->draw(om);

			for (int o = 0; o < VIDOPT_NPRI; o++)
			{
				others += (o != p) && ((menulist_s *)om->items[o])->curvalue != VIDOPT_NPRI;
			}

			snprintf(what, sizeof(what), "\"%s\", rank \"%s\"", l->generic.name, ranks[r]);
			CheckCycle(what, om, l, ((1u << (others + 1)) - 1) | (1u << VIDOPT_NPRI), om->draw);
		}
	}

	/* and every other one that is live: round to where it was, within its choices */
	for (int page = 0; page < NUM_PAGES; page++)
	{
		menuframework_s *m = OpenPage(page);

		for (int i = 0; i < m->nitems; i++)
		{
			menulist_s *l = m->items[i];
			int was, presses = 0;

			if (l->generic.type != MTYPE_SPINCONTROL || (l->generic.flags & QMF_GRAYED))
			{
				continue;
			}

			was = l->curvalue;

			do
			{
				PressValue(m, i);
				presses++;
			}
			while (l->curvalue != was && presses < 100);

			CHECK(l->curvalue == was && presses <= NumChoices(l), "%s: \"%s\" is at %d, not %d, after %d presses",
				page_names[page], l->generic.name, l->curvalue, was, presses);
		}
	}

	Reset();
	SetCv("r_presentation", "0");
	SetCv("r_hdr_headroom", "-1");
}

static const char *
PtPress(float ux, float uy)
{
	pt_calls = pt_lastkey = 0;

	return Menu_PointerPress(&pt_menu, pt_menu.x + ux * test_scale, (pt_menu.y + uy) * test_scale);
}

/* A callback that gives its control another list, as a menu built again does. */
static void
PtNewList(void *self)
{
	static const char *one[] = { "only", NULL };

	pt_calls++;
	((menulist_s *)self)->itemnames = one;
	((menulist_s *)self)->curvalue = 0;
}

static void
test_pointer_press(void)
{
	static const char *only[] = { "only", NULL };
	static const char *lines[] = { "one\nlonger", "longer\none", NULL };

	PtOpen(2);
	pt_menu.cursor = PT_LEFT;

	CHECK(PtPress(-12, 14) && pt_menu.cursor == PT_RIGHT && pt_lastkey == K_ENTER && pt_calls == 1, "an action is selected as by Enter");
	CHECK(!PtPress(-12, 34) && pt_menu.cursor == PT_RIGHT && !pt_lastkey && !pt_calls, "no item: nothing, not the current item");
	CHECK(!PtPress(-12, 24) && pt_menu.cursor == PT_RIGHT && !pt_lastkey && !pt_calls, "a separator: nothing");

	/* greyed: the cursor goes there, for the reason, and nothing is done */
	PtPress(-12, 104);
	CHECK(pt_menu.cursor == PT_GREY && pt_calls == 0, "a greyed action is not activated");
	PtPress(20, 114);
	CHECK(pt_menu.cursor == PT_GREYSPIN && pt_calls == 0 && pt_greyspin.curvalue == 0, "a greyed spin control is not stepped");
	pt_greyspin.curvalue = 2;
	PtPress(20, 114);
	CHECK(pt_calls == 0 && pt_greyspin.curvalue == 2, "a greyed spin control is not taken back from its last choice");
	pt_slider.generic.flags |= QMF_GRAYED;
	PtPress(100, 54);
	CHECK(pt_menu.cursor == PT_SLIDER && pt_calls == 0 && Writes("pt_slide") == 0, "a greyed slider is not moved");
	pt_slider.generic.flags &= ~QMF_GRAYED;

	/* a spin control: the next choice, and the first after the last */
	for (int i = 1; i <= 3; i++)
	{
		CHECK(PtPress(20, 44) && pt_menu.cursor == PT_SPIN && pt_spin.curvalue == i % 3 && pt_calls == 1, "press %d: choice %d", i, pt_spin.curvalue);
	}
	{
		static const char *none[] = { NULL };

		pt_spin.itemnames = none;
		CHECK(!Menu_PointerPress(&pt_menu, pt_menu.x - 40, (pt_menu.y + 44) * 2) && pt_spin.curvalue == 0, "no choices");
		pt_spin.itemnames = NULL;
		PtPress(-20, 44);
		CHECK(pt_spin.curvalue == 0 && pt_calls == 0, "no list");
	}
	pt_spin.itemnames = only;
	CHECK(!PtPress(20, 44) && pt_spin.curvalue == 0 && pt_calls == 0, "one choice: %d calls", pt_calls);
	pt_spin.itemnames = pt_greyspin.itemnames;
	pt_spin.generic.callback = PtNewList;
	CHECK(PtPress(20, 44) && pt_calls == 1 && pt_spin.curvalue == 0, "a new list: %d calls", pt_calls);

	/* a value of two lines: both are the item's, as wide as the longer one */
	pt_greyspin.itemnames = lines;
	for (pt_greyspin.curvalue = 0; pt_greyspin.curvalue < 2; pt_greyspin.curvalue++)
	{
		CHECK(PtHit(63, 114) == PT_GREYSPIN && PtHit(63, 127.5f) == PT_GREYSPIN, "the second line");
		CHECK(PtHit(64.5f, 114) == -1 && PtHit(20, 130) == -1, "beside and below the two lines");
	}

	/* a slider: one step towards the press; its name only takes the cursor */
	PtPress(100, 54);
	CHECK(fabs(Cvar_VariableValue("pt_slide") - 0.6) < 0.001 && pt_calls == 1, "right of the knob: %g", Cvar_VariableValue("pt_slide"));
	PtPress(20, 54);
	PtPress(20, 54);
	CHECK(fabs(Cvar_VariableValue("pt_slide") - 0.4) < 0.001, "left of the knob: %g", Cvar_VariableValue("pt_slide"));
	PtPress(-20, 54);
	CHECK(fabs(Cvar_VariableValue("pt_slide") - 0.4) < 0.001 && pt_calls == 0, "on the name: %g", Cvar_VariableValue("pt_slide"));

	/* the knob is 84 pixels into the column and 16 wide at one half: its halves are the two sides */
	SetCv("pt_slide", "0.5");
	PtPress(16 + 91 / 2.0f, 54);
	CHECK(fabs(Cvar_VariableValue("pt_slide") - 0.4) < 0.001, "the knob's left half: %g", Cvar_VariableValue("pt_slide"));
	SetCv("pt_slide", "0.5");
	PtPress(16 + 93 / 2.0f, 54);
	CHECK(fabs(Cvar_VariableValue("pt_slide") - 0.6) < 0.001, "the knob's right half: %g", Cvar_VariableValue("pt_slide"));

	/* a slider of absolute values keeps the sign; between the ends of -0.5 and 0.5 it is left of the knob */
	pt_slider.abs = true;
	SetCv("pt_slide", "-0.5");
	PtPress(16 + 50 / 2.0f, 54);
	CHECK(fabs(Cvar_VariableValue("pt_slide") + 0.4) < 0.001, "left, below zero: %g", Cvar_VariableValue("pt_slide"));
	PtPress(100, 54);
	CHECK(fabs(Cvar_VariableValue("pt_slide") + 0.5) < 0.001, "right, below zero: %g", Cvar_VariableValue("pt_slide"));
	pt_slider.abs = false;

	/* a field takes the cursor, so the keyboard is for it */
	PtPress(40, 74);
	CHECK(pt_menu.cursor == PT_FIELD && pt_lastkey == K_ENTER, "field");

	/* and leaves it with its text cursor at the end, as the arrow keys do */
	snprintf(pt_field.buffer, sizeof(pt_field.buffer), "abc");
	pt_field.cursor = 1;
	PtPress(-12, 14);
	CHECK(pt_menu.cursor == PT_RIGHT && pt_field.cursor == 3, "the field left at %d", pt_field.cursor);
	test_scale = 1;
}

/*
 * A turn of the device with one of these screens open (FIX207): placed and
 * drawn as if opened at the new size, with the same item and values. M_Draw,
 * which calls Menu_FollowWindow for the menu on top, is menu.c's
 * (menukey_test.c); the screens are the ones OpenPage opens and two more.
 */
enum { TURN_RESULT = NUM_PAGES, NUM_TURN_PAGES };
typedef struct { int w, h; float scale; } screen_t;
typedef struct { menuframework_s m; menulist_s items[MAXMENUITEMS]; } turnkept_t;

static menuframework_s *
OpenTurnPage(int page)
{
	if (page < NUM_PAGES)
	{
		return OpenPage(page);
	}
	menu = NULL;
	M_Menu_OptimizeResult_f();
	return menu;
}

/* one frame, as M_Draw and Default_MenuDraw make it */
static int
TurnFrame(menuframework_s *m)
{
	num_drawn = 0;
	memset(drawn, 0, sizeof(drawn));
	Menu_FollowWindow(m);
	m->draw(m);
	Menu_Draw(m);
	CHECK(num_drawn > 0 && num_drawn <= MAXDRAWN, "%d letters", num_drawn);
	return num_drawn;
}

/* all of the menu but its places */
static void
TurnKeep(turnkept_t *k, const menuframework_s *m)
{
	memset(k, 0, sizeof(*k));
	memcpy(&k->m, m, sizeof(*m));
	k->m.x = k->m.y = k->m.placed_width = k->m.placed_height = 0;
	memset(&k->m.placed_frame, 0, sizeof(k->m.placed_frame));
	k->m.placed_scale = 0;
	for (int i = 0; i < m->nitems; i++)
	{
		const menucommon_s *c = m->items[i];

		memcpy(&k->items[i], c, (c->type == MTYPE_SPINCONTROL) ? sizeof(menulist_s) : sizeof(*c));
		k->items[i].generic.x = k->items[i].generic.y = 0;
	}
}

static void
TurnScreen(const screen_t *s)
{
	viddef.width = s->w;
	viddef.height = s->h;
	test_scale = s->scale;
}

static int
TurnWrites(void)
{
	int n = restarts;

	for (int i = 0; i < npool; i++)
	{
		n += writes[i];
	}
	return n;
}

static void
test_turn_with_a_screen_open(void)
{
	/* the drawables of docs/runbook/FIX207.md, a fold of the iPhone Duo, a desktop window, and the scale alone */
	static const screen_t turns[][2] = {
		{ { 1098, 2334, 1 }, { 2250, 1146, 3 } }, { { 1628, 2360, 2 }, { 2384, 1630, 3 } },
		{ { 1632, 2362, 2 }, { 2384, 1630, 3 } }, { { 1137, 1923, 1 }, { 1728, 1242, 2 } },
		{ { 1728, 1242, 2 }, { 2007, 2652, 3 } }, { { 1280, 720, 2 }, { 1001, 651, 1 } },
		{ { 1280, 720, 2 }, { 1280, 720, 1.5f } },
	};
	const int nturns = 2 * sizeof(turns) / sizeof(turns[0]);
	static __typeof__(drawn[0]) wanted[MAXDRAWN], before[MAXDRAWN];
	static turnkept_t kept, after;
	int walked = 0;

	for (int page = 0; page < NUM_TURN_PAGES; page++)
	{
		for (int t = 0; t < nturns; t++)
		{
			const screen_t *from = &turns[t / 2][t & 1], *to = &turns[t / 2][!(t & 1)];
			menuframework_s *m, *under;
			int nwanted, nbefore, wrote;

			TurnScreen(to);
			m = OpenTurnPage(page);
			CHECK(m, "page %d does not open", page);
			if (!m)
			{
				return;
			}
			m->cursor = m->nitems - 1;
			nwanted = TurnFrame(m);
			memcpy(wanted, drawn, sizeof(drawn));
			if (m->close)
			{
				m->close(m);
			}

			TurnScreen(from);
			CHECK(OpenTurnPage(page) == m, "page %d is another menu", page);
			m->cursor = m->nitems - 1;
			nbefore = TurnFrame(m);
			memcpy(before, drawn, sizeof(drawn));
			TurnKeep(&kept, m);
			wrote = TurnWrites();

			TurnScreen(to);
			CHECK(TurnFrame(m) == nwanted && !memcmp(wanted, drawn, sizeof(drawn)),
				"page %d, %dx%d to %dx%d: not drawn as when opened there", page, from->w, from->h, to->w, to->h);
			TurnKeep(&after, m);
			CHECK(!memcmp(&kept, &after, sizeof(kept)), "page %d: the turn changed more than places", page);

			TurnScreen(from);
			CHECK(TurnFrame(m) == nbefore && !memcmp(before, drawn, sizeof(drawn)),
				"page %d, back to %dx%d: not drawn as before", page, from->w, from->h);
			CHECK(TurnWrites() == wrote, "page %d: the turn wrote a cvar or queued a restart", page);
			if (m->close)
			{
				m->close(m);
			}
			walked++;

			/* the page is built with the video page and opened later: a turn between the two */
			if (page == PAGE_METALFX)
			{
				OpenPage(PAGE_VIDEO);
				under = main_menu;
				TurnScreen(to);
				TurnFrame(under);
				menu = under;
				Cursor("MetalFX...");
				Menu_SelectItem(menu);
				m->cursor = m->nitems - 1;
				CHECK(menu == m && TurnFrame(m) == nwanted && !memcmp(wanted, drawn, sizeof(drawn)),
					"%dx%d to %dx%d, then opened: not drawn as when built there", from->w, from->h, to->w, to->h);
			}
		}
	}
	printf("videomenu_test: %d screens, each through %d turns: %d walks\n", NUM_TURN_PAGES, nturns, walked);
	viddef.width = 640;
	viddef.height = 480;
	test_scale = 1;
}

/*
 * FIX504: a press that does not move a list, a toggle or a slider writes no
 * cvar, restarts nothing and says nothing, also as the page is left. Every one
 * that the video page and those behind it hold is found in the
 * page's own table, and the cvars of a list by what its steps write, so a new
 * item needs no line here. Each of its cvars is put between two of its steps,
 * and past the last one, before the page is opened and while it is open. A
 * greyed item takes no press, so each must be live in one of the walks.
 */
#define NM_PRESSES 10
static const int nm_keys[NM_PRESSES] = { K_ENTER, K_KP_ENTER, K_BTN_SOUTH, K_MOUSE1, K_LEFTARROW, K_RIGHTARROW,
	K_DPAD_LEFT, K_DPAD_RIGHT };	/* then a pointer or a finger (Menu_PointerPress) on its name and on its value */
#define NM_SELECTS 4	/* the first ones, which move nothing */
typedef struct { int n; char s[sizeof(pool) / sizeof(pool[0])][600]; } nmcvars_t;
static nmcvars_t nm_base, nm_was;
static const char *nm_modes;	/* r_metalfx_modes */
static char nm_values[64][2][64];	/* a cvar and a value of it */
static int nm_nvalues;

static void
NmKeep(nmcvars_t *k)
{
	k->n = npool;
	for (int i = 0; i < npool; i++)
	{
		snprintf(k->s[i], sizeof(k->s[0]), "%s", pool[i].string);
		writes[i] = 0;
	}
}

/* the page with every cvar as in nm_base */
static menuframework_s *
NmOpen(const char *renderer, int page)
{
	EndTry();	/* a restart that the press before asked for is over */
	for (int i = 0; i < nm_base.n; i++)
	{
		if (strcmp(pool[i].string, nm_base.s[i]))
		{
			SetCv(pool[i].name, nm_base.s[i]);
		}
	}
	Open(renderer, nm_modes);
	if (page == PAGE_RT || page == PAGE_AMOUNTS)
	{
		menuframework_s *const under = sub_menu;

		RTPage(renderer, nm_modes);
		sub_menu = under;
		return (page == PAGE_RT) ? rt_menu : RTOpen("amounts...");
	}
	if (page == PAGE_TEXTURES)
	{
		return TexPage();
	}
	return OpenedPage(page);
}

static void
NmClose(menuframework_s *m)
{
	if (m != main_menu && m != sub_menu)
	{
		m->close(m);
	}
	M_ForceMenuOff();
}

/* a + t * (b - a), of a number or a pair; a text that is neither is no choice's */
static void
NmBetween(const char *cv, const char *a, const char *b, float t)
{
	float x[2], y[2];
	const int n = sscanf(a, "%f %f", &x[0], &x[1]);
	char *v = nm_values[nm_nvalues][1];

	CHECK(nm_nvalues < 63, "too many values");
	snprintf(nm_values[nm_nvalues][0], sizeof(nm_values[0][0]), "%s", cv);
	if (n < 1 || sscanf(b, "%f %f", &y[0], &y[1]) != n)
	{
		snprintf(v, sizeof(nm_values[0][1]), "%.60sx", b);
	}
	else if (n == 1)
	{
		snprintf(v, sizeof(nm_values[0][1]), "%g", x[0] + t * (y[0] - x[0]));
	}
	else
	{
		snprintf(v, sizeof(nm_values[0][1]), "%g %g", x[0] + t * (y[0] - x[0]), x[1] + t * (y[1] - x[1]));
	}
	nm_nvalues += (nm_nvalues < 63);
}

/* nm_values from the steps of item i, the first one as it is */
static void
NmValues(const char *renderer, int page, int i)
{
	static char first[128][2][64], last[128][2][64];
	int steps[128] = { 0 };
	menuframework_s *m = NmOpen(renderer, page);
	const menucommon_s *c = m->items[i];

	nm_nvalues = 1;
	menu = m;
	m->cursor = i;
	if (c->type == MTYPE_SLIDER && ((const menuslider_s *)c)->cvar)
	{
		const menuslider_s *s = (const menuslider_s *)c;
		const float step = s->slidestep ? s->slidestep : 0.1f;
		char a[32], b[32];

		snprintf(a, sizeof(a), "%g", s->maxvalue - step);
		snprintf(b, sizeof(b), "%g", s->maxvalue);
		NmBetween(s->cvar, a, b, 0.5f);
		NmBetween(s->cvar, a, b, 2);
	}
	else if (c->type == MTYPE_SPINCONTROL)
	{
		const menulist_s *l = (const menulist_s *)c;

		for (int n = 0; n < 100 && Menu_SlideItem(m, -1); n++)
		{
		}
		NmKeep(&nm_was);
		for (int n = 0, at = -1; n < 100 && l->curvalue != at && (at = l->curvalue, Menu_SlideItem(m, 1)); n++)
		{
			for (int k = 0; k < npool; k++)
			{
				if (writes[k] && !(c->flags & QMF_GRAYED))
				{
					snprintf(last[k][0], sizeof(last[0][0]), "%s", steps[k] ? last[k][1] : k < nm_was.n ? nm_was.s[k] : "0");
					snprintf(last[k][1], sizeof(last[0][0]), "%s", pool[k].string);
					if (!steps[k]++)
					{
						memcpy(first[k], last[k], sizeof(first[0]));
					}
				}
				writes[k] = 0;
			}
		}
		for (int k = 0; k < npool; k++)
		{
			if (steps[k])
			{
				NmBetween(pool[k].name, first[k][0], first[k][1], 0.5f);
				NmBetween(pool[k].name, last[k][0], last[k][1], 0.5f);
				NmBetween(pool[k].name, last[k][0], last[k][1], 2);
			}
		}
	}
	NmClose(m);
}

/* what the item shows: a list's choice, a slider's value */
static const char *
NmShown(const menucommon_s *c)
{
	static char text[2][64];
	static int k;
	const menulist_s *l = (const menulist_s *)c;
	const menuslider_s *s = (const menuslider_s *)c;

	if (c->type == MTYPE_SLIDER && s->read)
	{
		k ^= 1;
		snprintf(text[k], sizeof(text[0]), "%g", s->read(s));
		return text[k];
	}
	k ^= 1;
	snprintf(text[k], sizeof(text[0]), "%s", (c->type == MTYPE_SPINCONTROL) ? l->itemnames[l->curvalue] :
		s->cvar ? Str(s->cvar) : "");
	return text[k];
}

static void
test_a_press_that_moves_nothing(void)
{
	char own[32];	/* what the item moved after the preset wrote */
	/* Metal without the third scaler, which "scaler" steps over, then with what "denoiser" and
	   "HDR peak" need */
	static const char *const renderers[] = { "mylib", "metal", "metal" };
	static const int pages[] = { PAGE_VIDEO, PAGE_ADVANCED, PAGE_TEXTURES, PAGE_METALFX, PAGE_HDR, PAGE_RT, PAGE_AMOUNTS };
	static struct { const char *name; int page; qboolean pressed; } items[8 * MAXMENUITEMS];
	int live = 0, compared = 0, nitems = 0;

	OpenPage(PAGE_AMOUNTS);
	SetCv("r_metalfx", "1");
	SetCv("r_rt_denoiser", "1");
	SetCv("r_rt_ab", "");
	SetCv("r_hdr", "0");
	NmKeep(&nm_base);

	for (int r = 0; r < (int)ARRLEN(renderers); r++)
	{
		nm_modes = (r < 2) ? "3" : "15";
		snprintf(nm_base.s[FindIndex("r_hdr")], sizeof(nm_base.s[0]), "%d", r == 2);
		for (int p = (r < 1) ? 2 : (int)ARRLEN(pages) - 1; p >= 0; p--)	/* the other pages are Metal's */
		{
			const int n_page = NmOpen(renderers[r], pages[p])->nitems;

			for (int i = 0; i < n_page; i++)
			{
				const menucommon_s *c = NmOpen(renderers[r], pages[p])->items[i];
				int at = 0;

				if (c->type != MTYPE_SPINCONTROL && c->type != MTYPE_SLIDER)
				{
					continue;
				}
				live += !(c->flags & QMF_GRAYED);
				while (at < nitems && (items[at].page != pages[p] || strcmp(items[at].name, c->name)))
				{
					at++;
				}
				nitems += (at == nitems);
				items[at].name = c->name;
				items[at].page = pages[p];
				NmValues(renderers[r], pages[p], i);
				for (int n = 0; n < nm_nvalues * 2 * NM_PRESSES; n++)
				{
					const int press = n % NM_PRESSES, open = (n / NM_PRESSES) & 1, v = n / NM_PRESSES / 2;
					const char *const cv = nm_values[v][0], *before, *after;
					menuframework_s *m;
					char kept[600];

					if (v && !open)
					{
						snprintf(kept, sizeof(kept), "%s", nm_base.s[FindIndex(cv)]);
						snprintf(nm_base.s[FindIndex(cv)], sizeof(nm_base.s[0]), "%s", nm_values[v][1]);
					}
					m = NmOpen(renderers[r], pages[p]);
					if (v && !open)
					{
						snprintf(nm_base.s[FindIndex(cv)], sizeof(nm_base.s[0]), "%s", kept);
					}
					else if (v)
					{
						SetCv(cv, nm_values[v][1]);
					}
					menu = m;
					m->cursor = i;
					m->draw(m);
					NmKeep(&nm_was);
					restarts = messages = 0;
					before = NmShown(c);
					items[at].pressed |= press < NM_SELECTS && !(c->flags & QMF_GRAYED);
					if (press < NM_PRESSES - 2)
					{
						m->key(m, nm_keys[press]);
					}
					else
					{
						Menu_PointerPress(m, m->x + c->x + ((press & 1) ? 20 : -12), m->y + c->y + 4);
					}
					m->draw(m);
					after = NmShown(c);
					CHECK(press >= NM_SELECTS || !strcmp(before, after), "%s, %s, \"%s\": Enter moves it from %s to %s",
						renderers[r], page_names[pages[p]], c->name, before, after);
					NmClose(m);
					if (strcmp(before, after))
					{
						continue;
					}
					compared++;
					CHECK(!restarts && !messages, "%s, %s, \"%s\" at %s, %s %s, press %d: %d restarts, %d messages",
						renderers[r], page_names[pages[p]], c->name, before, cv, nm_values[v][1], press, restarts, messages);
					for (int k = 0; k < npool; k++)
					{
						CHECK(!writes[k] && (k >= nm_was.n || !strcmp(pool[k].string, nm_was.s[k])),
							"%s, %s, \"%s\" at %s, %s %s, press %d: %s from %s to %s", renderers[r], page_names[pages[p]],
							c->name, before, cv, nm_values[v][1], press, pool[k].name, nm_was.s[k], pool[k].string);
					}
				}
			}
		}
	}
	for (int i = 0; i < nitems; i++)
	{
		CHECK(items[i].pressed, "%s, \"%s\": Enter was never pressed while it was live", page_names[items[i].page], items[i].name);
	}
	/* iOS has no mode, fullscreen, vertical sync and apply */
#ifdef TEST_IOS
	CHECK(nitems >= 35 && live >= 69 && compared >= 3955, "%d items, %d live, %d presses", nitems, live, compared);
#else
	CHECK(nitems >= 38 && live >= 78 && compared >= 4147, "%d items, %d live, %d presses", nitems, live, compared);
#endif
	printf("videomenu_test: presses that move nothing: %d items, %d times live, %d presses\n", nitems, live, compared);

	/* nor is one on the preset's list a newer choice than the item moved after it */
	NmOpen("metal", PAGE_VIDEO);
	SetCv("r_presentation", "0");
	SetCv(VIDGFX_SAVED_CVAR, "");
	SetCv("r_metalfx_modes", "15");
	M_Menu_Video_f();
	CHECK(Slide("graphics preset", -1), "it does not move");
	while (Slide("ray tracing...", 1))	/* on from what the preset shows there (TASK389) */
	{
	}
	CHECK(!strcmp(Shown("ray tracing..."), "all light"), "the last one is %s", Shown("ray tracing..."));
	snprintf(own, sizeof(own), "%s", Str("r_presentation"));
	Cursor("graphics preset");
	menu->key(menu, K_ENTER);
	NmClose(menu);
	CHECK(Str(VIDGFX_SAVED_CVAR)[0] && atof(own) != 0 && !strcmp(Str("r_presentation"), own), "r_presentation %s, not %s, saved %s",
		Str("r_presentation"), own, Str(VIDGFX_SAVED_CVAR));
}

/* what the item of the page on top says, once it is drawn */
static const char *
TexSays(const char *name)
{
	Cursor(name);
	menu->draw(menu);
	return line_drawn;
}

static void
test_textures_and_models(void)
{
	static const char *const order[] = { "fine models", "texture filter", "anisotropy", "scale2x", "re-release pak0",
		"import models" };
	menuframework_s *page, *door;
	int looks;

	/* 1: the rows, in their order, with a gap before what makes copies and before the import */
	Reset();
	Open("metal", "15");
	page = TexPage();
	CHECK(page->nitems == (int)ARRLEN(order), "the page has %d items", page->nitems);
	for (int i = 0; i < page->nitems && i < (int)ARRLEN(order); i++)
	{
		const menucommon_s *c = page->items[i], *before = i ? page->items[i - 1] : NULL;

		CHECK(c->name && !strcmp(c->name, order[i]), "item %d is \"%s\", not \"%s\"", i, c->name, order[i]);
		CHECK(!before || c->y - before->y == ((i == 3 || i == 4) ? 20 : 10), "\"%s\" is %d under the one before it",
			c->name, before ? c->y - before->y : 0);
	}

	/* 2: the files are looked for as a page opens, and never as it is drawn; the lines say what is missing */
	for (int n = 0; n < 6; n++)
	{
		const int there = n % 2, ran = n / 2;	/* 1: a run while the page is open, 2: one that was on before */
		const int again = !there && ran;
		const char *none = (VidRules_Platform() == VIDPLAT_IOS) ? "no copies yet: tap name to make them" :
			"no copies yet: open this to make them";

		fs_md5_there = copies_there = there;
		run_on = (ran == 2);
		main_menu->close(main_menu);
		fs_looks = 0;
		Open("metal", "15");
		door = DoorPage();
		CHECK(fs_looks == 1, "the door's page looked %d times", fs_looks);
		CHECK(!strcmp(TexSays("fine textures..."), there ? "sharper copies of the textures" :
			none), "the door, %d: %s", there, TexSays("fine textures..."));
		fs_looks = 0;
		page = TexPage();
		looks = fs_looks;
		CHECK(looks >= 1 && looks <= 2, "opening the two pages looked %d times", looks);
		CHECK(!strcmp(TexSays("fine models"), there ? "the monsters of the re-release" :
			"no models yet: import them below"), "the models, %d: %s", there, TexSays("fine models"));
		for (int i = 0; i < 100; i++)
		{
			page->draw(page);
		}
		CHECK(fs_looks == looks, "100 drawings looked %d times", fs_looks - looks);
		/* a run can have made some while the page was open: the door says it when it is on top again, after one look.
		   It looks no second time with no run, or where there were some before */
		copies_there = !there;
		run_lines += (ran == 1);
		page->close(page);
		sub_menu = menu = door;
		looks = fs_looks;
		CHECK(!strcmp(TexSays("fine textures..."), (there || again) ? "sharper copies of the textures" :
			none), "the door again, %d, %d: %s", there, ran, TexSays("fine textures..."));
		for (int i = 0; i < 100; i++)
		{
			door->draw(door);
		}
		CHECK(fs_looks == looks + again, "the door's page on top again, %d, %d, looked %d times", there, ran, fs_looks - looks);
	}

	/* the page is left while a run has no file yet: the door looks once more as the run ends, and no more */
	fs_md5_there = copies_there = run_on = 0;
	main_menu->close(main_menu);
	Open("metal", "15");
	door = DoorPage();
	page = TexPage();
	run_on = 1;
	run_lines++;
	page->close(page);
	sub_menu = menu = door;
	CHECK(strstr(TexSays("fine textures..."), "no copies yet"), "in the run: %s", TexSays("fine textures..."));
	looks = fs_looks;
	copies_there = 1;
	CHECK(strstr(TexSays("fine textures..."), "no copies yet") && fs_looks == looks, "it looked in the run");
	run_on = 0;
	for (int i = 0; i < 100; i++)
	{
		CHECK(!strcmp(TexSays("fine textures..."), "sharper copies of the textures"), "the run is over: %s", TexSays("fine textures..."));
	}
	CHECK(fs_looks == looks + 1, "after the run it looked %d times", fs_looks - looks);
	fs_md5_there = copies_there = 1;
	run_on = 0;

	/* 3: each switch writes its cvar as it moves; the renderer starts again once, as the page is left or, for the door,
	   as the page behind it is opened; the line says that it waits, and that a restart ends a run. Set back, it is no
	   change */
	for (int k = 0; k < 3; k++)
	{
		const qboolean textures = k > 0;
		const char *name = textures ? "fine textures..." : "fine models", *cvar = textures ? "r_retexturing" : "r_md5";

		Reset();
		SetCv(cvar, "0");
		Open("metal", "15");
		VID_MenuRestarted();
		restarts = 0;
		page = textures ? DoorPage() : TexPage();
		CHECK(Slide(name, 1) && Cvar_VariableValue(cvar) == 1 && !restarts, "%s: %s is %g, %d restarts", name, cvar, Cvar_VariableValue(cvar), restarts);
		CHECK(strstr(TexSays(name), "restarts when you leave"), "%s waits: %s", name, TexSays(name));
		run_on = 1;
		CHECK(!strcmp(TexSays(name), "leaving restarts and ends the run"), "%s in a run: %s", name, TexSays(name));
		if (k == 2)
		{
			/* the page behind the door opened in a run: the run goes on, and the restart waits for the next one */
			menu->key(menu, K_ENTER);
			CHECK(!restarts, "opening the page ended the run");
			run_on = 0;
			M_TexturesApply();
			CHECK(restarts == 1, "a new run starts with %d restarts", restarts);
			M_TexturesApply();
			CHECK(restarts == 1, "%d restarts for one change", restarts);
			continue;
		}
		run_on = 0;
		CHECK(Slide(name, -1) && Cvar_VariableValue(cvar) == 0, "%s does not go back", name);
		CHECK(!strstr(TexSays(name), "restart"), "%s set back: %s", name, TexSays(name));
		CHECK(Slide(name, 1), "%s does not move again", name);
		if (textures)
		{
			Cursor(name);
			menu->key(menu, K_ENTER);
			CHECK(menu != page, "the door stays shut");
		}
		else
		{
			page->close(page);
		}
		CHECK(restarts == 1, "%s: %d restarts", name, restarts);
		VID_MenuRestarted();
		sub_menu = page;
		CHECK(!strstr(TexSays(name), "restart"), "%s after the restart: %s", name, TexSays(name));
	}

	/* 4: a change of each of the three that a preset sets makes the preset "Custom", and back it is in force again */
	for (int k = 0; k < 3; k++)
	{
		static const char *const names[] = { "fine models", "anisotropy", "fine textures..." };

		Reset();
		SetCv("r_rt_available", "1");
		Open("metal", "15");
		GfxChoose(VIDGFX_BALANCED);
		TexPage();	/* a page opened on it applies it */
		VID_MenuRestarted();
		CHECK(GfxNow() == VIDGFX_BALANCED, "%s: the preset is %d", names[k], GfxNow());
		page = (k < 2) ? TexPage() : DoorPage();
		CHECK(Slide(names[k], -1) && GfxNow() == VIDGFX_CUSTOM, "%s moved: the preset is %d", names[k], GfxNow());
		CHECK(Slide(names[k], 1) && GfxNow() == VIDGFX_BALANCED, "%s back: the preset is %d", names[k], GfxNow());
	}

	/* 5: the import: greyed with no path and with one that the command line cannot take; else it is queued */
	{
		static const struct { const char *path, *says; } paths[] = { { "", "type the path above" },
			{ "x\";quit;\"", "a quote or control character is in it" }, { "/a\nb", "a quote or control character is in it" },
			{ "/a b/baseq2/pak0.pak", "copies the finer models from it" } };

		Reset();
		Open("metal", "15");
		page = TexPage();
		for (int i = 0; i < (int)ARRLEN(paths); i++)
		{
			const qboolean good = i == (int)ARRLEN(paths) - 1;

			snprintf(((menufield_s *)Item("re-release pak0"))->buffer, 80, "%s", paths[i].path);
			CHECK(!strcmp(TexSays("import models"), paths[i].says), "path %d: %s", i, TexSays("import models"));
			CHECK(Greyed("import models") == !good, "path %d: greyed %d", i, Greyed("import models"));
			cbuf_last[0] = 0;
			menu->key(menu, K_ENTER);
			CHECK(!strcmp(cbuf_last, good ? "import_md5 \"/a b/baseq2/pak0.pak\"\n" : ""), "path %d queued %s", i, cbuf_last);
		}
	}

	/* 6: under a library of the player's own the way is open, for the copies need no Metal; what does is greyed, "go back
	   to" too, drawn and pressed, with a preset saved that a value was changed of */
	Reset();
	SetCv(VIDGFX_SAVED_CVAR, "preset=1:effects:0.5 r_anisotropic=4");
	SetCv("r_anisotropic", "2");
	Open("mylib", "15");
	door = DoorPage();
	door->draw(door);
	CHECK(Greyed("go back to") && (Item("MetalFX...")->flags & QMF_SHUT) && Greyed("measure speed"), "a preset's action is live");
	CHECK(strstr(TexSays("go back to"), "Metal"), "\"go back to\" off Metal: %s", TexSays("go back to"));
	menu->key(menu, K_ENTER);
	CHECK(!strcmp(Str("r_anisotropic"), "2") && Str(VIDGFX_SAVED_CVAR)[0], "\"go back to\" off Metal wrote %s", Str("r_anisotropic"));
	CHECK(Slide("fine textures...", -1) && Cvar_VariableValue("r_retexturing") == 0, "the textures do not switch off Metal");
	page = TexPage();
	CHECK(!Greyed("scale2x") && !Greyed("anisotropy"), "scale2x or anisotropy is greyed off Metal");
	CHECK(Greyed("fine models") && strstr(TexSays("fine models"), "Metal"), "the models off Metal: %s", TexSays("fine models"));
	CHECK(Greyed("texture filter"), "the filter off Metal is live");
	CHECK(NumChoices(List("texture filter")) == 1 && NumChoices(List("fine models")) == 1, "a greyed list has choices");

	/* 7: each value of the filter; one of the console's is "custom", which is shown and writes nothing */
	Reset();
	SetCv("gl_texturemode", "GL_NEAREST");
	Open("metal", "15");
	TexPage();
	for (int i = 0; i < 4; i++)
	{
		CHECK(List("texture filter")->curvalue == i, "the filter shows %d, not %d", List("texture filter")->curvalue, i);
		CHECK(Slide("texture filter", 1), "the filter does not move");
	}
	CHECK(!strcmp(Str("gl_texturemode"), "GL_LINEAR_MIPMAP_LINEAR"), "custom wrote %s", Str("gl_texturemode"));
	fs_md5_there = copies_there = 0;
}

/*
 * TASK375: the line under the MetalFX scale. SizeFrame is one frame of
 * ref_metal with the page over it: the view sized from the cvars as they are,
 * by the renderer's own rules (rm_metalfx.c), and published as R_ViewSize does;
 * tests/metal/rm_fxmap_test.c holds the renderer's side, with the real
 * RM_FX_Begin and R_ViewSize.
 */
static rm_fx_size_t size_now;	/* the sizes of the last frame */

static const menucommon_s *
SizeItem(void)
{
	for (int i = 0; i < sub_menu->nitems; i++)
	{
		const menucommon_s *c = sub_menu->items[i];

		if (c->type == MTYPE_SEPARATOR)
		{
			CHECK(!strcmp(((const menucommon_s *)sub_menu->items[i - 1])->name, "3D resolution"), "it is not under the scale");
			return c;
		}
	}
	printf("FAIL: the page MetalFX has no line with the view's size\n");
	exit(1);
}

static const char *
SizeLine(void)
{
	sub_menu->draw(sub_menu);
	return SizeItem()->name;
}

static const char *
SizeFrame(void)
{
	const unsigned has = (unsigned)Cvar_VariableValue("r_metalfx_modes");
	const rm_viewport_t out = { .w = viddef.width, .h = viddef.height };
	const int mode = rm_fx_run(rm_fx_view_mode(Cvar_VariableValue("r_metalfx"), has, 1), 1, has);

	rm_fx_sizes(&out, (mode == RM_FX_OFF) ? 1.0f : rm_fx_scale(Cvar_VariableValue("r_metalfx_scale"),
		rm_fx_default_rows(RMB_FAMILY_BIT(9)), viddef.height, RM_FX_RATIO_MAX), &size_now);
	SetCv("metal_view_size", va("%dx%d %dx%d", size_now.iw, size_now.ih, size_now.ow, size_now.oh));
	cl.refdef.width = viddef.width;	/* V_RenderView's */
	cl.refdef.height = viddef.height;
	return SizeLine();
}

/* the frame's line says the sizes of its view */
static void
SizeCheck(const char *what)
{
	char want[64];
	const char *line = SizeFrame();

	if (size_now.iw == size_now.ow && size_now.ih == size_now.oh)
	{
		snprintf(want, sizeof(want), "drawn and shown at %dx%d", size_now.ow, size_now.oh);
	}
	else
	{
		snprintf(want, sizeof(want), "drawn at %dx%d, shown at %dx%d", size_now.iw, size_now.ih, size_now.ow, size_now.oh);
	}
	CHECK(!strcmp(line, want), "%s: \"%s\", not \"%s\"", what, line, want);
}

static void
test_view_size_line(void)
{
	/* 640x480 and its smallest virtual size, the iPhone 17 and the iPad Pro 11-inch both ways (docs/runbook/FIX207.md), and
	   the largest numbers, at r_menuscale auto and on the narrowest virtual screen, 320 */
	static const screen_t windows[] = {
		{ 640, 480, 1 }, { 640, 480, 2 }, { 1098, 2334, 1 }, { 1098, 2334, 1098 / 320.0f }, { 2250, 1146, 3 },
		{ 1632, 2362, 2 }, { 1632, 2362, 1632 / 320.0f }, { 2384, 1630, 3 }, { 5120, 2880, 8 }, { 5120, 2880, 12 },
		{ 5120, 3840, 16 }, { 2880, 5120, 9 },
	};
	/* what ref_metal wrote, and the line: no size, and a view that is smaller on one side alone */
	static const char *const texts[][2] = {
		{ "1280x720", "no 3D view is drawn now" },
		{ "1280x1440 2560x1440", "drawn at 1280x1440, shown at 2560x1440" },
		{ "2560x720 2560x1440", "drawn at 2560x720, shown at 2560x1440" },
	};
	char was[64];

	SetCv("r_presentation", "0");
	cls.state = ca_active;
	cl.refresh_prepped = true;
	viddef.width = 2560;
	viddef.height = 1440;

	/* at once with the scaler, the scale and a preset, which the page takes as it is opened */
	Reset();
	Open("metal", "15");
	SizeCheck("no scaler");
	CHECK(!strcmp(SizeLine(), "drawn and shown at 2560x1440"), "%s", SizeLine());
	CHECK(Slide("MetalFX...", 1), "MetalFX Right");
	SizeCheck("MetalFX turned on");
	CHECK(!strcmp(SizeLine(), "drawn at 1280x720, shown at 2560x1440"), "%s", SizeLine());
	CHECK(Slide("3D resolution", 1), "scale Right");
	SizeCheck("the scale moved");
	CHECK(size_now.iw > 1280 && size_now.iw < 2560, "%d", size_now.iw);
	for (int p = 0; p < VIDGFX_COUNT; p++)
	{
		Reset();
		Open("metal", "15");
		menu = main_menu;
		while (List("graphics preset")->curvalue != p && Slide("graphics preset", -1))
		{
		}
		CHECK(!strcmp(Shown("graphics preset"), VidRules_GfxName(p)), "%s", Shown("graphics preset"));
		Cursor("MetalFX...");
		Menu_SelectItem(menu);
		SizeCheck(VidRules_GfxName(p));
		/* the look that fits this frame, as the preset has it */
		CHECK((size_now.iw < size_now.ow) == (atof(GfxWant(p, 2, 1)) < 1), "preset %d draws at %d of %d", p, size_now.iw,
			size_now.ow);
	}

	/* what waits for a restart or for "apply" changes no size before it: the line is the running renderer's */
	RTForget();
	Reset();
	SetCv("r_metalfx", "2");
	SetCv("r_presentation", "0");
	SetCv("r_rt_available", "1");
	Open("metal", "15");
	snprintf(was, sizeof(was), "%s", SizeFrame());
	while (Slide("ray tracing...", 1))
	{
	}
	CHECK(Cvar_VariableValue("r_presentation") == 3, "\"ray tracing...\" does not move to all light");
	CHECK(!strcmp(SizeLine(), was), "\"%s\" before the restart, not \"%s\"", SizeLine(), was);
	SetCv("vid_renderer", "mylib");	/* in the console, with no vid_restart */
	CHECK(!strcmp(SizeLine(), was), "\"%s\" before vid_restart, not \"%s\"", SizeLine(), was);
	SetCv("vid_renderer", "metal");
	SetCv("r_presentation", "0");

	/* no view is drawn: not connected, a map that is still loading, a cinematic, which leaves no refdef */
	cls.state = ca_disconnected;
	CHECK(!strcmp(SizeLine(), "no 3D view is drawn now"), "%s", SizeLine());
	cls.state = ca_active;
	cl.refresh_prepped = false;
	CHECK(!strcmp(SizeLine(), "no 3D view is drawn now"), "%s", SizeLine());
	cl.refresh_prepped = true;
	cl.refdef.width = 0;
	CHECK(!strcmp(SizeLine(), "no 3D view is drawn now"), "%s", SizeLine());
	cl.refdef.width = viddef.width;
	for (int i = 0; i < (int)ARRLEN(texts); i++)
	{
		SetCv("metal_view_size", texts[i][0]);
		CHECK(!strcmp(SizeLine(), texts[i][1]), "\"%s\": \"%s\"", texts[i][0], SizeLine());
	}

	/* the page, and the line on it, is Metal's alone */
	SetCv("metal_view_size", "");
	Open("mylib", "15");
	CHECK(Item("MetalFX...")->flags & QMF_SHUT, "the page MetalFX opens under another renderer");

	/* it fits: every letter in the window, as far from its left edge as from its right one, on a row of its own */
	for (int i = 0; i < (int)ARRLEN(windows); i++)
	{
		const float vh = windows[i].h / windows[i].scale;
		const menucommon_s *c;
		int left = windows[i].w, right = 0, n = 0;

		TurnScreen(&windows[i]);
		Reset();
		SetCv("r_metalfx", "2");
		SetCv("r_metalfx_scale", "0.99");	/* as many digits on the left */
		Open("metal", "15");
		SizeFrame();
		CHECK(strlen(SizeLine()) >= 33, "%s", SizeLine());
		c = SizeItem();
		TurnFrame(sub_menu);
		for (int k = 0; k < num_drawn; k++)
		{
			if (drawn[k].y == (int)((sub_menu->y + c->y) * test_scale))
			{
				left = (drawn[k].x < left) ? drawn[k].x : left;
				right = (drawn[k].x + 8 * test_scale > right) ? drawn[k].x + 8 * test_scale : right;
				n++;
			}
		}
		printf("%dx%d scale %g: \"%s\" from %d to %d\n", windows[i].w, windows[i].h, test_scale, SizeLine(), left, right);
		CHECK(n == (int)strlen(SizeLine()), "%d letters on its row", n);
		CHECK(left >= 0 && right <= windows[i].w && abs(left - (windows[i].w - right)) <= 8 * test_scale,
			"%dx%d scale %g: from %d to %d", windows[i].w, windows[i].h, test_scale, left, right);
		CHECK(sub_menu->y + c->y >= vh / 2 - 110 + 32 && sub_menu->y + c->y + 10 <= vh - 8, "over the banner or the status line");
	}
	viddef.width = 640;
	viddef.height = 480;
	test_scale = 1;
	cls.state = ca_uninitialized;
}

int
main(void)
{
	vid_fullscreen = Cvar_Get("vid_fullscreen", "0", 0);
	vid_renderer = Cvar_Get("vid_renderer", "metal", 0);
	Cvar_Get("r_mode", "4", 0);
#ifdef TEST_IOS
	VidRules_SetPlatform(VIDPLAT_IOS);
#endif

	test_screen_items();
	test_scale_item_follows_the_scaler();
	test_apply_uses_the_built_renderer();
	test_old_renderer_names();
	test_items_follow_the_loaded_renderer();
	test_apply_reads_r_metalfx_as_an_index();
	test_status_text_fits_the_screen();
	test_greyed_items_cannot_be_changed();
	test_scale_survives_a_scaler_move_and_greyed_cvars_stay();
	test_custom_scale_is_not_a_choice();
	test_colorspace_item();
	test_the_banner_is_clear_of_the_items();
	test_ray_tracing_row();
	test_ray_tracing_page();
	test_ray_tracing_values();
	test_ray_tracing_amounts();
	test_ray_tracing_reset();
	test_ray_tracing_on_every_platform();
	test_perf_display_item();
	test_graphics_presets();
	test_graphics_speed();
	test_metalfx_under_rtprimary();
	test_advanced_page();
	test_hdr_items();
	test_colorspace_choice_and_hdr();
	test_optimizer_screen();
	test_optimizer_result_screen();
	test_optimizer_result_lists_every_change();
	test_pointer_hits_every_type();
	test_pointer_boxes_are_what_is_drawn();
	test_pointer_press();
	test_pointer_cycles_every_spin_control();
	test_scaler_keys();
	test_turn_with_a_screen_open();
	test_a_press_that_moves_nothing();
	test_view_size_line();
	test_textures_and_models();

	printf("videomenu_test: %d checks, %d failed\n", checks, failed);

	return failed ? 1 : 0;
}
