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
void Cvar_SetBack(const char *n, const char *v, int whose) { (void)whose; Cvar_Set(n, v); }
qboolean Cmd_ExecutingLine(void) { return false; }
qboolean Cbuf_ExecutingServerText(void) { return false; }
static int restarts;	/* the restarts of the renderer asked for */
void VID_Restart_f(void) { restarts++; }
static int messages;
void M_ShowMessage(const char *t) { (void)t; messages++; }
static char cbuf_last[128];	/* TASK195: the last command queued */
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
static char opt_saved_vals[RTPRESET_MAXROWS][RTPRESET_MAXVALUE];
static int opt_saves;
void RTPreset_GetState(rtpreset_state_t *st) { *st = opt_state_b; }
/* optimize.c's result: the name a finished run published, "" until one has */
static char opt_result[VIDPRESET_MAXNAME + 1];
int
Optimize_Result(char *name, size_t len)
{
	if (name && len)
	{
		snprintf(name, len, "%s", opt_result);
	}
	return opt_result[0] != '\0';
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
int
RTPreset_SaveSet(const char *name, const char *const *names, const char *const *vals, int n)
{
	(void)names;
	opt_saves++;
	snprintf(opt_saved_name, sizeof(opt_saved_name), "%s", name);
	for (int i = 0; i < n && i < RTPRESET_MAXROWS; i++)
	{
		snprintf(opt_saved_vals[i], sizeof(opt_saved_vals[i]), "%s", vals[i]);
	}
	return 1;
}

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

/* The video menu and the page of the renderer's options, as opened. */
static menuframework_s *main_menu, *sub_menu;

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

/* Finds an item on either page and makes its page the current menu. */
static int
Find(const char *name)
{
	menuframework_s *pages[2] = { main_menu, sub_menu };

	for (int p = 0; p < 2; p++)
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
	Menu_SelectItem(menu);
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

	/* into the renderer's page, as a player does with Enter */
	Cursor("render options...");
	if (!Menu_SelectItem(menu) || menu == main_menu)
	{
		printf("FAIL: \"render options...\" did not open its page\n");
		exit(1);
	}
	sub_menu = menu;

	/* "apply" is the video page's last item where the platform has one, and nothing of the renderer's page waits for one
	   (TASK335) */
	CHECK(!VidRules_Has(PLATITEM_SCREEN) || !strcmp(((const menucommon_s *)main_menu->items[main_menu->nitems - 1])->name, "apply"),
		"the video page does not end with apply");
	for (int i = 0; i < sub_menu->nitems; i++)
	{
		const menucommon_s *c = sub_menu->items[i];

		CHECK(strcmp(c->name, "apply") && (!c->statusbar || !strstr(c->statusbar, "apply")),
			"the renderer's page has an apply: %s, %s", c->name, c->statusbar);
	}
}

static void
Reset(void)
{
	EndTry();
	SetCv("r_metalfx", "0");
	SetCv("r_metalfx_scale", "0.5");
	SetCv("r_metalfx_interp", "0");
	SetCv("gl3_colorlight", "1");
	SetCv("r_rt_ao", "0");
}

/* ---- scenarios ---- */

/* The scaler item turned on: the scale item gets its choices back. */
static void
test_scale_item_follows_the_scaler(void)
{
	Reset();
	Open("metal", "15");

	CHECK(Greyed("MetalFX scale"), "greyed with the scaler off");
	CHECK(!strcmp(Shown("MetalFX scale"), "n/a"), "shows %s", Shown("MetalFX scale"));

	CHECK(Slide("MetalFX scaler", 1), "scaler Right");
	CHECK(!Greyed("MetalFX scale"), "enabled with a scaler on");
	CHECK(NumChoices(List("MetalFX scale")) >= 6, "choices %d", NumChoices(List("MetalFX scale")));
	CHECK(!strcmp(Shown("MetalFX scale"), "1/2"), "reads the cvar: shows %s", Shown("MetalFX scale"));

	CHECK(Slide("MetalFX scale", 1), "scale Right");
	CHECK(!strcmp(Shown("MetalFX scale"), "2/3"), "shows %s", Shown("MetalFX scale"));

	CHECK(!strcmp(Str("r_metalfx"), "1"), "r_metalfx %s", Str("r_metalfx"));
	CHECK(fabsf(Cvar_VariableValue("r_metalfx_scale") - 2.0f / 3.0f) < 0.001f,
		"r_metalfx_scale %s", Str("r_metalfx_scale"));

	/* no scale step: the cvar is left alone */
	Reset();
	Open("metal", "15");
	CHECK(Slide("MetalFX scaler", 1), "scaler Right");
	CHECK(!strcmp(Str("r_metalfx"), "1"), "r_metalfx %s", Str("r_metalfx"));
	CHECK(Writes("r_metalfx_scale") == 0, "r_metalfx_scale written %d times, now %s",
		Writes("r_metalfx_scale"), Str("r_metalfx_scale"));
	CHECK(!strcmp(Str("r_metalfx_scale"), "0.5"), "r_metalfx_scale %s", Str("r_metalfx_scale"));

	/* the scaler off again greys the item, and its cvar is not written */
	Reset();
	SetCv("r_metalfx", "1");
	Open("metal", "15");
	CHECK(!Greyed("MetalFX scale"), "enabled at open with a scaler on");
	CHECK(Slide("MetalFX scaler", -1), "scaler Left");
	CHECK(Greyed("MetalFX scale"), "greyed with the scaler off again");
	CHECK(!strcmp(Shown("MetalFX scale"), "n/a"), "shows %s", Shown("MetalFX scale"));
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

/* Whether either page has an item of this name (Find fails the run when not). */
static int
HasItem(const char *name)
{
	menuframework_s *pages[2] = { main_menu, sub_menu };

	for (int p = 0; p < 2; p++)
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
	static const char *items[] = { "color intensity", "overbrights", "min. light level", "color light" };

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
	static const char *items[] = { "color intensity", "overbrights", "min. light level", "color light" };

	for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++)
	{
		Reset();
		snprintf(vid_loaded_renderer, sizeof(vid_loaded_renderer), "metal");
		Open(names[n], "15");

		for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++)
		{
			CHECK(!Greyed(items[i]), "%s, metal runs: %s is greyed", names[n], items[i]);
		}

		CHECK(!Greyed("MetalFX scaler"), "%s, metal runs: MetalFX scaler is greyed", names[n]);
		Apply();
		CHECK(!strcmp(Str("vid_renderer"), names[n]), "%s: apply set vid_renderer %s", names[n],
			Str("vid_renderer"));
	}

	/* and the other way: vid_renderer names metal, but another one runs */
	Reset();
	snprintf(vid_loaded_renderer, sizeof(vid_loaded_renderer), "mylib");
	Open("metal", "15");
	CHECK(Greyed("MetalFX scaler"), "mylib runs: MetalFX scaler is not greyed");
	vid_loaded_renderer[0] = '\0';
}

/* Frame generation is greyed under Metal whatever bit 16 says (the renderer
   does not build it yet): it shows "n/a", apply writes nothing for it,
   and its cvar is kept as it was. */
static void
test_frame_generation_is_greyed_and_not_written(void)
{
	Reset();
	SetCv("r_metalfx_interp", "1");
	Open("metal", "31");

	CHECK(Greyed("frame generation"), "enabled with the interpolator present");
	CHECK(!strcmp(Shown("frame generation"), "n/a"), "shows %s", Shown("frame generation"));
	CHECK(!Slide("frame generation", -1), "frame generation Left changed a greyed item");
	CHECK(!strcmp(Shown("frame generation"), "n/a"), "shows %s after Left", Shown("frame generation"));
	Apply();
	CHECK(!strcmp(Str("r_metalfx_interp"), "1"), "r_metalfx_interp %s, written", Str("r_metalfx_interp"));

	/* the denoiser is greyed in the same way */
	Open("metal", "31");
	CHECK(Greyed("denoiser"), "denoiser enabled");
	CHECK(!strcmp(Shown("denoiser"), "n/a"), "denoiser shows %s", Shown("denoiser"));
}

/* TASK158: the water reflections' hit shading. Greyed with its reason while
   r_rt_water is off and under another renderer (it shows "n/a", apply writes
   nothing); with the water on it shows r_rt_water_hits as its index, and apply
   writes the index only when the player moved it. */
static void
test_water_hits_item(void)
{
	Reset();
	SetCv("r_rt_water_hits", "1");
	Open("metal", "31");
	CHECK(Greyed("water reflections"), "water reflections enabled with r_rt_water unset");
	CHECK(!strcmp(Shown("water reflections"), "n/a"), "water reflections shows %s", Shown("water reflections"));
	CHECK(!strcmp(Item("water reflections")->statusbar, "needs r_rt_water 1"), "reason %s",
		Item("water reflections")->statusbar);
	CHECK(!Slide("water reflections", 1), "water reflections slid while greyed");
	Apply();
	CHECK(Writes("r_rt_water_hits") == 0, "r_rt_water_hits written while greyed");

	Reset();
	SetCv("r_rt_water", "1");
	SetCv("r_rt_water_hits", "0.5");
	Open("metal", "31");
	CHECK(!Greyed("water reflections"), "water reflections greyed with r_rt_water 1");
	CHECK(!strcmp(Shown("water reflections"), "screen space"), "0.5 shows %s", Shown("water reflections"));
	Apply();
	CHECK(Writes("r_rt_water_hits") == 0, "an unchanged 0.5 was written");
	CHECK(Slide("water reflections", 1), "water reflections Right");
	CHECK(!strcmp(Shown("water reflections"), "world space"), "Right shows %s", Shown("water reflections"));
	Apply();
	CHECK(!strcmp(Str("r_rt_water_hits"), "1"), "r_rt_water_hits %s", Str("r_rt_water_hits"));

	Reset();
	SetCv("r_rt_water", "1");
	Open("mylib", "31");
	CHECK(Greyed("water reflections"), "water reflections enabled under mylib");
	CHECK(!strcmp(Item("water reflections")->statusbar, "Metal renderer only"), "mylib reason %s",
		Item("water reflections")->statusbar);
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
	CHECK(!strcmp(Shown("MetalFX scaler"), "denoised"), "1e30 shows %s", Shown("MetalFX scaler"));
	Apply();
	CHECK(Writes("r_metalfx") == 0, "r_metalfx written for an unchanged 1e30");

	Reset();
	SetCv("r_metalfx", "nan");
	Open("metal", "15");
	CHECK(!strcmp(Shown("MetalFX scaler"), "off"), "nan shows %s", Shown("MetalFX scaler"));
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
		"color intensity", "min. light level", "overbrights", "color light",
		"MetalFX scaler", "MetalFX scale", "frame generation", "denoiser",
		"water reflections",
		"AO trace size", "AO rays", "colour space"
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
			CHECK(!Menu_SelectItem(menu), "%s: %s selected while greyed", renderers[r], names[i]);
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
	CHECK(Slide("MetalFX scaler", 1), "scaler Right");
	CHECK(Slide("MetalFX scale", 1), "scale Right");
	CHECK(Slide("MetalFX scaler", 1), "scaler Right again");
	CHECK(!strcmp(Shown("MetalFX scale"), "2/3"), "the step was lost: shows %s", Shown("MetalFX scale"));

	/* modes 15 has no interpolator: frame generation is greyed and its cvar kept */
	Reset();
	SetCv("r_metalfx_interp", "1");
	Open("metal", "15");
	CHECK(Greyed("frame generation"), "enabled without an interpolator");
	Apply();
	CHECK(!strcmp(Str("r_metalfx_interp"), "1"), "r_metalfx_interp %s", Str("r_metalfx_interp"));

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

	CHECK(NumChoices(List("MetalFX scale")) == 6, "a step shows %d choices", NumChoices(List("MetalFX scale")));

	for (int i = 0; i < 12; i++)
	{
		Slide("MetalFX scale", 1);
		CHECK(strcmp(Shown("MetalFX scale"), "custom") != 0, "stepping Right landed on custom");
	}

	for (int i = 0; i < 12; i++)
	{
		Slide("MetalFX scale", -1);
		CHECK(strcmp(Shown("MetalFX scale"), "custom") != 0, "stepping Left landed on custom");
	}

	/* a value that is not a step: custom shows until the player steps off it */
	Reset();
	SetCv("r_metalfx", "1");
	SetCv("r_metalfx_scale", "0.4");
	Open("metal", "15");
	CHECK(!strcmp(Shown("MetalFX scale"), "custom"), "shows %s", Shown("MetalFX scale"));
	Apply();
	CHECK(Writes("r_metalfx_scale") == 0 && !strcmp(Str("r_metalfx_scale"), "0.4"),
		"custom value rewritten: %s", Str("r_metalfx_scale"));

	Reset();
	SetCv("r_metalfx", "1");
	SetCv("r_metalfx_scale", "0.4");
	Open("metal", "15");
	CHECK(Slide("MetalFX scale", -1), "Left off custom");
	CHECK(!strcmp(Shown("MetalFX scale"), "full"), "shows %s", Shown("MetalFX scale"));
	for (int i = 0; i < 4; i++)
	{
		Slide("MetalFX scale", 1);
		CHECK(strcmp(Shown("MetalFX scale"), "custom") != 0, "stepping landed on custom again");
	}
	Apply();
	CHECK(!strcmp(Str("r_metalfx_scale"), "1"), "r_metalfx_scale %s", Str("r_metalfx_scale"));
}

/* The AO items with r_rt_ao on: the values shown, the write at each step, and
   no write for an item left as it was. */
static void
test_ao_items_apply(void)
{
	Reset();
	SetCv("r_rt_ao", "1");
	SetCv("r_rt_ao_scale", "0.5");
	SetCv("r_rt_ao_rays", "2");
	Open("metal", "31");
	CHECK(!Greyed("AO trace size"), "AO trace size greyed with r_rt_ao 1");
	CHECK(!Greyed("AO rays"), "AO rays greyed with r_rt_ao 1");
	CHECK(!strcmp(Shown("AO trace size"), "1/2"), "scale shows %s", Shown("AO trace size"));
	CHECK(!strcmp(Shown("AO rays"), "2"), "rays shows %s", Shown("AO rays"));
	CHECK(Slide("AO trace size", 1), "scale Right");
	CHECK(Slide("AO rays", -1), "rays Left");
	CHECK(!strcmp(Str("r_rt_ao_scale"), "0.333333"), "r_rt_ao_scale %s", Str("r_rt_ao_scale"));
	CHECK(!strcmp(Str("r_rt_ao_rays"), "1"), "r_rt_ao_rays %s", Str("r_rt_ao_rays"));

	/* the other way: scale to full, rays to 2 */
	Reset();
	SetCv("r_rt_ao", "1");
	SetCv("r_rt_ao_scale", "0.5");
	SetCv("r_rt_ao_rays", "1");
	Open("metal", "31");
	CHECK(Slide("AO trace size", -1), "scale Left");
	CHECK(Slide("AO rays", 1), "rays Right");
	CHECK(!strcmp(Str("r_rt_ao_scale"), "1"), "r_rt_ao_scale %s", Str("r_rt_ao_scale"));
	CHECK(!strcmp(Str("r_rt_ao_rays"), "2"), "r_rt_ao_rays %s", Str("r_rt_ao_rays"));

	/* unchanged items are not written */
	Reset();
	SetCv("r_rt_ao", "1");
	SetCv("r_rt_ao_scale", "0.5");
	SetCv("r_rt_ao_rays", "2");
	Open("metal", "31");
	Apply();
	CHECK(Writes("r_rt_ao_scale") == 0, "r_rt_ao_scale written without a change");
	CHECK(Writes("r_rt_ao_rays") == 0, "r_rt_ao_rays written without a change");

	/* r_rt_ao off: greyed, nothing written */
	Reset();
	SetCv("r_rt_ao_scale", "0.5");
	SetCv("r_rt_ao_rays", "2");
	Open("metal", "31");
	CHECK(Greyed("AO trace size") && Greyed("AO rays"), "AO items enabled with r_rt_ao 0");
	Apply();
	CHECK(Writes("r_rt_ao_scale") == 0 && Writes("r_rt_ao_rays") == 0, "AO cvars written while greyed");

	/* FIX270: the items follow r_rt_ao as ref_metal runs it (RM_Effect): Retro reads the user's 1 as 0, so they are
	   greyed with that reason and nothing is written */
	Reset();
	SetCv("r_rt_ao", "1");
	SetCv("r_rt_ao_scale", "0.5");
	SetCv("r_rt_ao_rays", "2");
	SetCv("r_presentation", "2");
	Open("metal", "31");
	CHECK(Greyed("AO trace size") && Greyed("AO rays") && Item("AO rays")->statusbar &&
		!strcmp(Item("AO rays")->statusbar, "off: set by the presentation"),
		"AO items under Retro with r_rt_ao 1: greyed %d, %s", Greyed("AO rays"),
		Item("AO rays")->statusbar ? Item("AO rays")->statusbar : "(none)");
	CheckStatus("AO under Retro", Item("AO rays")->statusbar);
	Apply();
	CHECK(Writes("r_rt_ao_scale") == 0 && Writes("r_rt_ao_rays") == 0 && !strcmp(Str("r_rt_ao"), "1"),
		"AO cvars written under Retro: scale %d, rays %d, r_rt_ao %s", Writes("r_rt_ao_scale"),
		Writes("r_rt_ao_rays"), Str("r_rt_ao"));
	SetCv("r_presentation", "0");

	/* the A/B harness's B side reads it 0 over the user's 1: greyed, with the B side as the reason */
	SetCv("r_rt_ab", "x|r_rt_ao=0;");
	Open("metal", "31");
	CHECK(Greyed("AO trace size") && Item("AO trace size")->statusbar &&
		!strcmp(Item("AO trace size")->statusbar, "off: set by the A/B side (r_rt_ab)"),
		"AO items under B r_rt_ao=0 with r_rt_ao 1: greyed %d, %s", Greyed("AO trace size"),
		Item("AO trace size")->statusbar ? Item("AO trace size")->statusbar : "(none)");
	CheckStatus("AO under the A/B side", Item("AO trace size")->statusbar);

	/* and 1 over the user's 0: live */
	SetCv("r_rt_ao", "0");
	SetCv("r_rt_ab", "x|r_rt_ao=1;");
	Open("metal", "31");
	CHECK(!Greyed("AO trace size") && !Greyed("AO rays"), "AO items greyed under B r_rt_ao=1 with r_rt_ao 0");
	SetCv("r_rt_ab", "");
	SetCv("r_rt_ao", "0");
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
		CHECK(Greyed("colour space"), "%s: colour space enabled", others[r]);
		CHECK(!strcmp(Item("colour space")->statusbar, "Metal renderer only"),
			"%s: reason %s", others[r], Item("colour space")->statusbar);
		Apply();
		CHECK(Writes("metal_colorspace") == 0, "%s: metal_colorspace written while greyed", others[r]);
	}

	/* a value of 1 with a greyed item: apply must not write it (the guard is the only thing that stops it) */
	Reset();
	SetCv("metal_colorspace", "1");
	Open("mylib", "15");
	CHECK(Greyed("colour space"), "mylib with 1: colour space enabled");
	Apply();
	CHECK(Writes("metal_colorspace") == 0, "mylib with 1: metal_colorspace written while greyed");
	SetCv("metal_colorspace", "0");

	Reset();
	Open("metal", "15");
	CHECK(!Greyed("colour space"), "colour space greyed on Metal");
	CHECK(!strcmp(Shown("colour space"), "untagged"), "shows %s", Shown("colour space"));
	Apply();
	CHECK(Writes("metal_colorspace") == 0, "written without a change");
	CHECK(Slide("colour space", 1), "Right");
	CHECK(!strcmp(Shown("colour space"), "sRGB"), "shows %s", Shown("colour space"));
	Apply();
	CHECK(!strcmp(Str("metal_colorspace"), "1"), "metal_colorspace %s", Str("metal_colorspace"));

	Reset();
	SetCv("metal_colorspace", "1");
	Open("metal", "15");
	CHECK(!strcmp(Shown("colour space"), "sRGB"), "shows %s", Shown("colour space"));
	CHECK(Slide("colour space", -1), "Left");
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
	static const char *const names[] = { "video mode", "fullscreen", "vertical sync", "apply" };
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
		CHECK(HasItem(names[i]) && !Greyed(names[i]), "%s is greyed or missing on the Mac", names[i]);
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
	Slide("video mode", 1);
	Apply();
	CHECK(Writes("r_mode") > 0, "apply wrote no r_mode");
#endif
}

/* TASK194: the "ray tracing..." entry is in the video menu under every
   renderer, never hidden: greyed with its reason off Metal, live on Metal. */
static void
test_ray_tracing_entry_is_always_present(void)
{
	Open("metal", "7");
	CHECK(main_menu != NULL, "the video menu did not open");
	menu = main_menu;
	CHECK(!Greyed("ray tracing..."), "the ray tracing entry is greyed under Metal");

	Open("mylib", "7");
	menu = main_menu;
	CHECK(Greyed("ray tracing..."), "the ray tracing entry is not greyed off Metal");
	CHECK(Item("ray tracing...")->statusbar &&
		strstr(Item("ray tracing...")->statusbar, "needs the Metal renderer"),
		"the ray tracing entry has no reason off Metal");
}

/* ---- TASK194: the ray-tracing screen itself ---- */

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

/* Opens the video menu under metal and its ray tracing screen. */
static void
OpenRT(const char *avail)
{
	/* earlier cases leave values behind: a fresh start is every default */
	for (int i = 0; i < VidRules_RTNum(); i++)
	{
		SetCv(VidRules_RTControl(i)->cvar, VidRules_RTControl(i)->def);
	}
	SetCv("r_rt_available", avail);
	Open("metal", "7");
	menu = main_menu;
	Cursor("ray tracing...");
	Menu_SelectItem(menu);
	rt_menu = menu;
}

static void
test_ray_tracing_screen(void)
{
	static const char *const sw[] = { "shadows", "sun", "ambient occlusion", "water reflections", "gun shadow" };
	static const char *const sl[] = { "sun floor", "sun scale", "AO range", "AO minimum", "AO scale",
		"water reflect", "water ripple" };

	/* 1: the screen has its 14 items and the optimizer entry; the sliders wait for their effects */
	OpenRT("1");
	CHECK(rt_menu != main_menu && rt_menu->nitems == 15, "the screen has %d items", rt_menu->nitems);
	for (size_t i = 0; i < sizeof(sw) / sizeof(sw[0]); i++)
	{
		CHECK(!RTGreyed(sw[i]), "%s greyed", sw[i]);
	}
	for (size_t i = 0; i < sizeof(sl) / sizeof(sl[0]); i++)
	{
		CHECK(RTGreyed(sl[i]), "%s live with its effect off", sl[i]);
	}
	CHECK(RTItem("sun floor")->statusbar && !strcmp(RTItem("sun floor")->statusbar, "turn on sun first"),
		"sun floor says %s", RTItem("sun floor")->statusbar);
	CHECK(!RTGreyed("reset to defaults"), "reset to defaults greyed");

	/* 2: Right on sun writes 1 and frees sun floor */
	RTItem("sun");
	Menu_SlideItem(rt_menu, 1);
	CHECK(!strcmp(Str("r_rt_sun"), "1"), "r_rt_sun %s", Str("r_rt_sun"));
	CHECK(!RTGreyed("sun floor"), "sun floor still greyed after sun on");

	/* 3: Right on sun floor is one step, 0.5 to 0.55 */
	RTItem("sun floor");
	Menu_SlideItem(rt_menu, 1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_sunfloor") - 0.55f) < 0.001f, "r_rt_sunfloor %s", Str("r_rt_sunfloor"));

	/* AO scale is a three-choice list: full, 1/2, 1/3 */
	RTItem("ambient occlusion");
	Menu_SlideItem(rt_menu, 1);
	CHECK(!RTGreyed("AO scale"), "AO scale greyed with AO on");
	{
		menulist_s *l = (menulist_s *)RTItem("AO scale");

		CHECK(NumChoices(l) == 3 && !strcmp(l->itemnames[l->curvalue], "1/2"), "AO scale shows %s",
			l->itemnames[l->curvalue]);
		Menu_SlideItem(rt_menu, -1);
		CHECK(Cvar_VariableValue("r_rt_ao_scale") == 1.0f, "r_rt_ao_scale %s", Str("r_rt_ao_scale"));
	}

	/* 4: reset to defaults, every row's cvar back */
	RTItem("reset to defaults");
	Menu_SelectItem(rt_menu);
	for (int i = 0; i < VidRules_RTNum(); i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);

		CHECK(!strcmp(Str(c->cvar), c->def), "%s is %s after reset, not %s", c->cvar, Str(c->cvar), c->def);
	}
	CHECK(RTGreyed("sun floor"), "sun floor live after the reset turned sun off");

	/* 5: no ray tracing on the device, every item greyed with the reason */
	OpenRT("0");
	CHECK(rt_menu->nitems == 15, "unavailable screen has %d items", rt_menu->nitems);
	for (int i = 0; i < rt_menu->nitems; i++)
	{
		const menucommon_s *c = rt_menu->items[i];

		/* TASK204: the optimizer's entry is live on Metal; its screen greys its own items */
		if (c->name && !strcmp(c->name, "optimizer..."))
		{
			CHECK(!(c->flags & QMF_GRAYED), "the optimizer's entry is greyed without ray tracing");
			continue;
		}
		CHECK((c->flags & QMF_GRAYED) && c->statusbar &&
			!strcmp(c->statusbar, "no ray tracing on this device"),
			"item %d %s: greyed %d, %s", i, c->name ? c->name : "?", (c->flags & QMF_GRAYED) != 0,
			c->statusbar ? c->statusbar : "(none)");
	}
}

/* TASK197 (P8): under Retro the Ray tracing and Tuning screens grey every row the mode reads as off,
   "set by the presentation", and write no cvar; stock and Enhanced leave the scaler's row live */
static void
test_screens_under_retro(void)
{
	static const char *const sw[] = { "shadows", "sun", "ambient occlusion", "water reflections", "gun shadow" };
	static const char *const sl[] = { "sun floor", "sun scale", "AO range", "AO minimum", "AO scale",
		"water reflect", "water ripple" };
	static const char *const tu[] = { "scaler", "sun elevation", "sun azimuth", "AO rays", "water hits" };

	SetCv("r_presentation", "2");
	SetCv("r_metalfx", "2");
	OpenRT("1");
	SetCv("r_rt_ao", "1");
	for (size_t i = 0; i < sizeof(sw) / sizeof(sw[0]); i++)
	{
		const menucommon_s *c = RTItem(sw[i]);

		CHECK(RTGreyed(sw[i]) && c->statusbar && !strcmp(c->statusbar, "set by the presentation") &&
			((menulist_s *)c)->curvalue == 0, "%s under Retro: greyed %d, %s", sw[i], RTGreyed(sw[i]),
			c->statusbar ? c->statusbar : "(none)");
	}
	for (size_t i = 0; i < sizeof(sl) / sizeof(sl[0]); i++)
	{
		CHECK(RTGreyed(sl[i]) && !strcmp(RTItem(sl[i])->statusbar, "set by the presentation"),
			"%s under Retro says %s", sl[i], RTItem(sl[i])->statusbar);
	}
	CHECK(!strcmp(Str("r_rt_ao"), "1") && !strcmp(Str("r_metalfx"), "2"), "Retro wrote a cvar: ao %s, fx %s",
		Str("r_rt_ao"), Str("r_metalfx"));

	/* the tuning screen: the scaler and the effects' rows greyed, the others live */
	RTItem("tuning...");
	Menu_SelectItem(rt_menu);
	rt_menu = menu;
	for (size_t i = 0; i < sizeof(tu) / sizeof(tu[0]); i++)
	{
		CHECK(RTGreyed(tu[i]) && !strcmp(RTItem(tu[i])->statusbar, "set by the presentation"),
			"%s on the tuning screen under Retro: greyed %d", tu[i], RTGreyed(tu[i]));
	}
	CHECK(!RTGreyed("flat light"), "flat light greyed under Retro");
	CHECK(((menulist_s *)RTItem("scaler"))->curvalue == 0, "I1: scaler row under Retro shows %d, the renderer reads 0",
		((menulist_s *)RTItem("scaler"))->curvalue);

	/* N3: reset to defaults under Retro writes no row greyed "set by the presentation" */
	SetCv("r_presentation", "2");
	OpenRT("1");
	SetCv("r_rt_ao_range", "512");
	SetCv("r_rt_sunfloor", "0.9");
	RTItem("reset to defaults");
	Menu_SelectItem(rt_menu);
	CHECK(!strcmp(Str("r_rt_ao_range"), "512") && !strcmp(Str("r_rt_sunfloor"), "0.9"),
		"N3: reset under Retro wrote a greyed row: range %s, floor %s", Str("r_rt_ao_range"), Str("r_rt_sunfloor"));

	/* N2: the main menu's MetalFX items are greyed under Retro and Apply writes no r_metalfx */
	SetCv("r_metalfx", "2");
	Open("metal", "15");
	menu = main_menu;
	CHECK(Greyed("MetalFX scaler") && Item("MetalFX scaler")->statusbar &&
		!strcmp(Item("MetalFX scaler")->statusbar, "set by the presentation") && Greyed("MetalFX scale"),
		"N2: the MetalFX items under Retro: scaler greyed %d, scale greyed %d", Greyed("MetalFX scaler"),
		Greyed("MetalFX scale"));
	{
		const int w = Writes("r_metalfx");

		Apply();
		CHECK(Writes("r_metalfx") == w && !strcmp(Str("r_metalfx"), "2"), "N2: Apply wrote r_metalfx under Retro: %s",
			Str("r_metalfx"));
	}

	/* the mode before and after: stock leaves the scaler live */
	SetCv("r_presentation", "0");
	OpenRT("1");
	RTItem("tuning...");
	Menu_SelectItem(rt_menu);
	rt_menu = menu;
	CHECK(!RTGreyed("scaler"), "scaler greyed at mode 0");
	SetCv("r_metalfx", "0");
	SetCv("r_rt_ao", "0");
}

/* TASK188 slice 2: under Ray traced the Ray tracing screen greys the four switches its overlay decides, "set by the
   presentation", showing the value in use (shadows, sun and AO off, the water on), and the sliders of the three it
   reads off; the gun shadow and the water's sliders stay live, and no cvar is written. Without ray tracing the
   mode is not run and the screen is the user's. */
static void
test_rt_screen_under_rtprimary(void)
{
	static const char *const sw[] = { "shadows", "sun", "ambient occlusion", "water reflections" };
	static const int shown[] = { 0, 0, 0, 1 };
	static const char *const off[] = { "sun floor", "sun scale", "AO range", "AO minimum", "AO scale" };
	static const char *const live[] = { "water reflect", "water ripple", "gun shadow" };

	SetCv("r_presentation", "3");
	SetCv("r_metalfx_scale", "0.5");
	OpenRT("1");
	SetCv("r_rt_ao", "1");
	SetCv("r_rt_water", "0");
	/* the screen again, with the values above (OpenRT would put them back to their defaults) */
	Open("metal", "7");
	menu = main_menu;
	Cursor("ray tracing...");
	Menu_SelectItem(menu);
	rt_menu = menu;
	for (size_t i = 0; i < sizeof(sw) / sizeof(sw[0]); i++)
	{
		const menucommon_s *c = RTItem(sw[i]);

		CHECK(RTGreyed(sw[i]) && c->statusbar && !strcmp(c->statusbar, "set by the presentation") &&
			((menulist_s *)c)->curvalue == shown[i], "%s under Ray traced: greyed %d, shows %d, %s", sw[i],
			RTGreyed(sw[i]), ((menulist_s *)c)->curvalue, c->statusbar ? c->statusbar : "(none)");
	}
	for (size_t i = 0; i < sizeof(off) / sizeof(off[0]); i++)
	{
		CHECK(RTGreyed(off[i]) && !strcmp(RTItem(off[i])->statusbar, "set by the presentation"),
			"%s under Ray traced says %s", off[i], RTItem(off[i])->statusbar);
	}
	for (size_t i = 0; i < sizeof(live) / sizeof(live[0]); i++)
	{
		CHECK(!RTGreyed(live[i]), "%s greyed under Ray traced", live[i]);
	}

	/* the tuning screen: the sun's and AO's rows the mode's, the water's live */
	RTItem("tuning...");
	Menu_SelectItem(rt_menu);
	rt_menu = menu;
	{
		static const char *const tu_off[] = { "sun elevation", "sun azimuth", "AO rays" };

		for (size_t i = 0; i < sizeof(tu_off) / sizeof(tu_off[0]); i++)
		{
			CHECK(RTGreyed(tu_off[i]) && !strcmp(RTItem(tu_off[i])->statusbar, "set by the presentation"),
				"%s on the tuning screen under Ray traced: greyed %d, %s", tu_off[i], RTGreyed(tu_off[i]),
				RTItem(tu_off[i])->statusbar);
		}
		CHECK(!RTGreyed("water hits") && !RTGreyed("flat light"), "a tuning row Ray traced leaves alone is greyed");
		/* TASK190 slice 3: the scaler is the mode's, the temporal one (modes 7 hold it), shown as in use */
		CHECK(RTGreyed("scaler") && !strcmp(RTItem("scaler")->statusbar, "set by the presentation: temporal") &&
			((menulist_s *)RTItem("scaler"))->curvalue == 2, "scaler on the tuning screen under Ray traced: greyed %d, "
			"shows %d, %s", RTGreyed("scaler"), ((menulist_s *)RTItem("scaler"))->curvalue, RTItem("scaler")->statusbar);
		CHECK(!RTGreyed("MetalFX scale"), "MetalFX scale greyed on the tuning screen under Ray traced");
	}
	Open("metal", "7");
	menu = main_menu;
	Cursor("ray tracing...");
	Menu_SelectItem(menu);
	rt_menu = menu;

	/* reset to defaults writes no row the mode decides */
	SetCv("r_rt_ao_range", "512");
	RTItem("reset to defaults");
	Menu_SelectItem(rt_menu);
	CHECK(!strcmp(Str("r_rt_ao_range"), "512") && !strcmp(Str("r_rt_ao"), "1") && !strcmp(Str("r_rt_water"), "0") &&
		Writes("r_rt_ao") == 0 && Writes("r_rt_water") == 0,
		"reset under Ray traced wrote a greyed row: range %s, ao %s, water %s", Str("r_rt_ao_range"), Str("r_rt_ao"),
		Str("r_rt_water"));

	/* no ray tracing: the switches are the user's again (greyed for the device, not the mode) */
	OpenRT("0");
	CHECK(!RTItem("ambient occlusion")->statusbar ||
		strcmp(RTItem("ambient occlusion")->statusbar, "set by the presentation"),
		"AO says set by the presentation without ray tracing");

	SetCv("r_presentation", "0");
	SetCv("r_rt_ao", "0");
	SetCv("r_rt_ao_range", "128");
	OpenRT("1");
	CHECK(!RTGreyed("ambient occlusion") && strcmp(RTItem("AO range")->statusbar, "set by the presentation"),
		"stock greys AO for the presentation after Ray traced");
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
	CHECK(Greyed("MetalFX scaler") && Item("MetalFX scaler")->statusbar &&
		!strcmp(Item("MetalFX scaler")->statusbar, "set by the presentation: temporal") &&
		((menulist_s *)Item("MetalFX scaler"))->curvalue == 2 && !Greyed("MetalFX scale"),
		"the MetalFX items under Ray traced: scaler greyed %d shows %d (%s), scale greyed %d", Greyed("MetalFX scaler"),
		((menulist_s *)Item("MetalFX scaler"))->curvalue, Item("MetalFX scaler")->statusbar, Greyed("MetalFX scale"));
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
	CHECK(Greyed("MetalFX scaler") && Item("MetalFX scaler")->statusbar &&
		!strcmp(Item("MetalFX scaler")->statusbar, "off: the debug view is drawn unscaled") &&
		((menulist_s *)Item("MetalFX scaler"))->curvalue == 0,
		"the scaler under Ray traced with the water's debug view: greyed %d shows %d (%s)", Greyed("MetalFX scaler"),
		((menulist_s *)Item("MetalFX scaler"))->curvalue, Item("MetalFX scaler")->statusbar);
	SetCv("r_rt_water_show", "0");
	SetCv("r_rt_ao_show", "1");
	Open("metal", "7");
	menu = main_menu;
	CHECK(Greyed("MetalFX scaler") && ((menulist_s *)Item("MetalFX scaler"))->curvalue == 2,
		"the scaler under Ray traced with AO's debug view: greyed %d shows %d", Greyed("MetalFX scaler"),
		((menulist_s *)Item("MetalFX scaler"))->curvalue);
	SetCv("r_rt_ao_show", "0");

	/* no temporal scaler on the GPU (modes 3: off and spatial): the row reads off, with the reason */
	Open("metal", "3");
	menu = main_menu;
	CHECK(Greyed("MetalFX scaler") && Item("MetalFX scaler")->statusbar &&
		!strcmp(Item("MetalFX scaler")->statusbar, "off: no temporal scaler on this GPU") &&
		((menulist_s *)Item("MetalFX scaler"))->curvalue == 0 && Greyed("MetalFX scale"),
		"the MetalFX items under Ray traced without the temporal scaler: scaler greyed %d shows %d (%s), scale greyed %d",
		Greyed("MetalFX scaler"), ((menulist_s *)Item("MetalFX scaler"))->curvalue, Item("MetalFX scaler")->statusbar,
		Greyed("MetalFX scale"));

	/* at a scale of 1 the view is not scaled down: the mode runs no scaler of its own, and the item is the user's */
	SetCv("r_metalfx_scale", "1");
	Open("metal", "7");
	menu = main_menu;
	CHECK(!Greyed("MetalFX scaler") && ((menulist_s *)Item("MetalFX scaler"))->curvalue == 0,
		"the scaler under Ray traced at scale 1: greyed %d, shows %d", Greyed("MetalFX scaler"),
		((menulist_s *)Item("MetalFX scaler"))->curvalue);

	/* no ray tracing: the mode is not run, and the scaler is the user's */
	SetCv("r_metalfx_scale", "0.5");
	SetCv("r_rt_available", "0");
	Open("metal", "7");
	menu = main_menu;
	CHECK(!Greyed("MetalFX scaler"), "the scaler greyed under Ray traced without ray tracing");

	SetCv("r_presentation", "0");
	SetCv("r_rt_available", "1");
}

/* TASK183: the ray-tracing screen under a presentation: Enhanced runs the
   effects, so their switches are greyed "set by the presentation" showing on
   and their tuning rows stay live; r_rt_ao is never written. Mode 0 is as before. */
static void
test_rt_screen_under_presentation(void)
{
	/* Enhanced with the user's r_rt_ao 0 */
	SetCv("r_presentation", "1");
	OpenRT("1");
	{
		const char *const sw[] = { "shadows", "sun", "ambient occlusion", "water reflections" };
		menulist_s *l = (menulist_s *)RTItem("ambient occlusion");
		int w = Writes("r_rt_ao");

		CHECK(RTGreyed("ambient occlusion") && RTItem("ambient occlusion")->statusbar &&
			!strcmp(RTItem("ambient occlusion")->statusbar, "set by the presentation"),
			"AO switch under Enhanced: greyed %d, %s", RTGreyed("ambient occlusion"),
			RTItem("ambient occlusion")->statusbar ? RTItem("ambient occlusion")->statusbar : "(none)");
		CHECK(l->curvalue == 1, "AO switch shows %d under Enhanced", l->curvalue);
		for (int i = 0; i < (int)ARRLEN(sw); i++)
		{
			CHECK(RTGreyed(sw[i]) && ((menulist_s *)RTItem(sw[i]))->curvalue == 1, "%s under Enhanced", sw[i]);
		}
		CHECK(!RTGreyed("gun shadow"), "gun shadow greyed under Enhanced");
		CHECK(!RTGreyed("AO range") && !RTGreyed("AO minimum") && !RTGreyed("AO scale"),
			"AO tuning greyed under Enhanced");
		CHECK(!RTGreyed("sun floor") && !RTGreyed("water reflect"), "sun or water tuning greyed under Enhanced");
		RTItem("AO range");
		Menu_SlideItem(rt_menu, 1);
		CHECK(Cvar_VariableValue("r_rt_ao_range") > 128.0f, "r_rt_ao_range %s", Str("r_rt_ao_range"));
		CHECK(Writes("r_rt_ao") == w && !strcmp(Str("r_rt_ao"), "0"), "r_rt_ao written under Enhanced: %s", Str("r_rt_ao"));
	}

	/* the same at mode 0: the switch is live and off, its tuning rows wait for it */
	SetCv("r_presentation", "0");
	OpenRT("1");
	CHECK(!RTGreyed("ambient occlusion") && ((menulist_s *)RTItem("ambient occlusion"))->curvalue == 0,
		"AO switch at mode 0 not live and off");
	CHECK(RTGreyed("AO range") && !strcmp(RTItem("AO range")->statusbar, "turn on ambient occlusion first"),
		"AO range at mode 0 says %s", RTItem("AO range")->statusbar);

	/* FIX132: reset under Enhanced keeps the user's four switches, resets every tuning row */
	SetCv("r_presentation", "1");
	OpenRT("1");
	SetCv("r_rt_ao", "1");
	SetCv("r_rt_shadows", "1");
	SetCv("r_rt_ao_range", "512");
	SetCv("r_rt_sunfloor", "0.9");
	SetCv("r_rt_water_normal", "0.5");
	RTItem("reset to defaults");
	Menu_SelectItem(rt_menu);
	CHECK(!strcmp(Str("r_rt_ao"), "1") && !strcmp(Str("r_rt_shadows"), "1"),
		"reset under Enhanced wrote a switch: ao %s, shadows %s", Str("r_rt_ao"), Str("r_rt_shadows"));
	for (int i = 0; i < VidRules_RTNum(); i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);

		if (c->effect >= 0)
		{
			CHECK(!strcmp(Str(c->cvar), c->def), "%s is %s after reset under Enhanced", c->cvar, Str(c->cvar));
		}
	}
	CHECK(RTItem("reset to defaults")->statusbar &&
		!strcmp(RTItem("reset to defaults")->statusbar, "the presentation's switches are kept"),
		"reset status says %s", RTItem("reset to defaults")->statusbar ? RTItem("reset to defaults")->statusbar : "(none)");
	SetCv("r_presentation", "0");
}

/* TASK183: the "presentation" item: every mode shown, a mode that does not
   apply carrying its reason and never written; a mode writes no other cvar */
static void
test_presentation_item(void)
{
	static const char *const rt[] = { "r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water" };
	menulist_s *l;
	int before[4];

	/* 1: Metal with ray tracing and every scaler: all but Retro can be chosen */
	SetCv("r_presentation", "0");
	SetCv("r_rt_available", "1");
	Open("metal", "7");
	menu = main_menu;
	CHECK(!Greyed("presentation"), "presentation greyed under Metal");
	l = List("presentation");
	CHECK(NumChoices(l) == 4, "presentation has %d choices", NumChoices(l));
	CHECK(!strcmp(l->itemnames[0], "Stock") && !strcmp(l->itemnames[1], "Enhanced") &&
		!strcmp(l->itemnames[2], "Retro (n/a)") &&
		!strcmp(l->itemnames[3], "Ray traced"), "presentation names %s, %s, %s, %s",
		l->itemnames[0], l->itemnames[1], l->itemnames[2], l->itemnames[3]);
	CHECK(l->curvalue == 0, "presentation shows %d at r_presentation 0", l->curvalue);

	/* 2: Enhanced, applied: r_presentation 1 and no r_rt_* written */
	for (int i = 0; i < 4; i++)
	{
		before[i] = Writes(rt[i]);
	}
	restarts = 0;
	Slide("presentation", 1);
	Apply();
	CHECK(restarts == 1, "Enhanced, applied, asked for %d restarts", restarts);
	CHECK(!strcmp(Str("r_presentation"), "1"), "r_presentation %s after Enhanced", Str("r_presentation"));
	for (int i = 0; i < 4; i++)
	{
		CHECK(Writes(rt[i]) == before[i], "Enhanced wrote %s", rt[i]);
	}

	/* 3: the screen under Enhanced says that it decides the switches */
	SetCv("r_presentation", "1");
	OpenRT("1");
	CHECK(rt_menu->statusbar && strstr(rt_menu->statusbar, "decides"), "the screen under Enhanced says %s",
		rt_menu->statusbar ? rt_menu->statusbar : "(none)");

	/* 4: Retro is shown, its reason on the status bar, and never written */
	SetCv("r_presentation", "0");
	Open("metal", "7");
	menu = main_menu;
	Slide("presentation", 1);
	Slide("presentation", 1);
	CHECK(Item("presentation")->statusbar && !strcmp(Item("presentation")->statusbar, "awaiting review"),
		"Retro's status %s", Item("presentation")->statusbar);
	Apply();
	CHECK(!strcmp(Str("r_presentation"), "0"), "Retro wrote r_presentation %s", Str("r_presentation"));

	/* 4b: TASK193: Ray traced, applied: r_presentation 3, one restart, and no r_rt_* written */
	restarts = 0;
	Open("metal", "7");
	menu = main_menu;
	for (int i = 0; i < 3; i++)
	{
		Slide("presentation", 1);
	}
	Apply();
	CHECK(restarts == 1 && !strcmp(Str("r_presentation"), "3"), "Apply to Ray traced: r_presentation %s, %d vid_restart",
		Str("r_presentation"), restarts);
	for (int i = 0; i < 4; i++)
	{
		CHECK(Writes(rt[i]) == before[i], "Ray traced wrote %s", rt[i]);
	}

	/* 4c: without the temporal scaler it carries its reason and is not written; a mask not published yet greys nothing */
	SetCv("r_presentation", "0");
	Open("metal", "3");
	menu = main_menu;
	l = List("presentation");
	CHECK(!strcmp(l->itemnames[3], "Ray traced (n/a)"), "Ray traced without the scaler is %s",
		l->itemnames[3]);
	for (int i = 0; i < 3; i++)
	{
		Slide("presentation", 1);
	}
	Apply();
	CHECK(!strcmp(Str("r_presentation"), "0"), "Apply wrote r_presentation %s without the scaler", Str("r_presentation"));
	Open("metal", "");
	menu = main_menu;
	CHECK(!strcmp(List("presentation")->itemnames[3], "Ray traced"), "Ray traced with no mask yet is %s",
		List("presentation")->itemnames[3]);

	/* 5: no ray tracing on the device: Enhanced carries its reason, and is not written */
	SetCv("r_rt_available", "0");
	Open("metal", "7");
	menu = main_menu;
	l = List("presentation");
	CHECK(!strcmp(l->itemnames[1], "Enhanced (n/a)"), "Enhanced without RT is %s", l->itemnames[1]);
	Slide("presentation", 1);
	Apply();
	CHECK(!strcmp(Str("r_presentation"), "0"), "Enhanced without RT wrote r_presentation %s", Str("r_presentation"));

	/* 6: off Metal the item is shown, greyed with its reason */
	Open("mylib", "7");
	menu = main_menu;
	CHECK(Greyed("presentation"), "presentation live off Metal");
	CHECK(Item("presentation")->statusbar && !strcmp(Item("presentation")->statusbar, "ref_metal only"),
		"presentation off Metal says %s", Item("presentation")->statusbar);
	SetCv("r_rt_available", "1");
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
	return VidRules_GfxValue(VidRules_GfxFit(p, VidRules_GfxSpeed(Str("r_gpu")), viddef.width, viddef.height, avail,
			GfxMask()), i, GfxMask(), 0);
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

/* the presets' own page, opened from the video menu */
static menuframework_s *
GfxPage(void)
{
	menu = main_menu;
	Cursor("preset actions...");
	Menu_SelectItem(menu);
	CHECK(menu != main_menu, "\"preset actions...\" opened no page");
	return menu;
}

/*
 * TASK387: "Textures and models", behind "fine textures..." of the page of
 * the presets' actions.
 */
static menuframework_s *
DoorPage(void)
{
	return sub_menu = GfxPage();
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
		"no temporal scaler on this device", "the demo of optimize_demo is missing" };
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
	CHECK(!strcmp(Item("graphics preset")->statusbar, "aims at 30 fps; pick it again to fit"), "the new fit says %s",
		Item("graphics preset")->statusbar);
	Slide("graphics preset", 1);
	Slide("graphics preset", -1);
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

	/* greyed with the reason, and no select runs it */
	for (int i = 0; i < 4; i++)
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
		CHECK(Item("graphics preset")->statusbar && strstr(Item("graphics preset")->statusbar, "on leaving") &&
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

	/* 9: fit to this Mac: greyed under Custom; with a preset in force the optimizer's run on the scale alone, told first */
	SetCv("r_metalfx_scale", "0.66");
	Open("metal", "15");
	page = GfxPage();
	CHECK(GfxItem(page, "fit to this Mac")->flags & QMF_GRAYED, "fit live under Custom");
	GfxSet(VIDGFX_BALANCED, 1);
	SetCv("optimize_rank", "hdr rt \"resolution\x01");   /* the player's own; a quote and a control byte stripped */
	Open("metal", "15");
	page = GfxPage();
	CHECK(!(GfxItem(page, "fit to this Mac")->flags & QMF_GRAYED), "fit greyed under Balanced");
	res_from_menu = res_fits = 0;
	cbuf_last[0] = 0;
	Menu_SelectItem(page);
	CHECK(!cbuf_last[0] && res_from_menu == 0, "fit ran on its first select: %s", cbuf_last);
	CHECK(page->items[page->cursor] == GfxItem(page, "fit to this Mac") &&
		((menucommon_s *)page->items[page->cursor])->statusbar &&
		strstr(((menucommon_s *)page->items[page->cursor])->statusbar, "ENDS"), "fit does not warn first");
	Menu_SelectItem(page);
	/* the run reads the rank when it starts; the player's rank is put back by the line after it */
	CHECK(!strcmp(cbuf_last, "optimize run fitted\nset optimize_rank \"hdr rt resolution\"\n"), "fit queued %s",
		cbuf_last);
	CHECK(res_from_menu == 1, "fit's end does not open the result screen");
	CHECK(res_fits == 1, "fit's run does not turn the size alone");
	CHECK(!strcmp(Str("optimize_rank"), "hdr rt \"resolution\x01"), "fit wrote the rank: %s", Str("optimize_rank"));	/* TASK379 */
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
		page = GfxPage();
		below = Cvar_VariableValue("r_metalfx_scale") < 1;
		lives += below;
		CHECK(!(GfxItem(page, "fit to this Mac")->flags & QMF_GRAYED) == below, "fit: preset %d on scalers %d, scale %s",
			p, mask, Str("r_metalfx_scale"));
		CHECK(below || !strcmp(GfxItem(page, "fit to this Mac")->statusbar, "this preset draws at full size"),
			"fit at full size says %s", GfxItem(page, "fit to this Mac")->statusbar);
	}
	CHECK(lives > 0, "no preset below full size");
	SetCv("r_rt_available", "1");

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

/* TASK195: the tuning screen: every row present and live or greyed with its reason, one debug view
   at a time, the A/B and preset actions queue their commands, and leaving it after the
   presentation changed restarts the renderer (TASK335) */
static void
test_tuning_screen(void)
{
	static const char *const items[] = { "sun elevation", "sun azimuth", "AO rays", "water hits", "accumulate",
		"flat light", "scaler", "debug view", "presentation", "HDR", "HDR peak", "MetalFX scale", "A/B: A: yours", "B: stock", "preset name",
		"save preset", "load preset", "preset as B" };
	menuframework_s *tm;
	int before;

	for (int i = 0; i < VidRules_TuneNum(); i++)
	{
		const vidrt_control_t *c = VidRules_TuneControl(i);

		SetCv(c->cvar, (c->part == VIDTUNE_PART_DEBUG) ? "0" : c->def);
	}
	for (int v = 1; v < VidRules_NumDebugViews(); v++)
	{
		SetCv(VidRules_DebugView(v), "0");
	}
	SetCv("r_rt_ab", "");
	OpenRT("1");
	CHECK(!RTGreyed("tuning..."), "tuning greyed: %s", RTItem("tuning...")->statusbar);
	Menu_SelectItem(rt_menu);
	tm = menu;
	CHECK(tm != rt_menu && tm->keepview, "the tuning screen is not open, or dims the view");
	rt_menu = tm;

	/* 1: every item shown */
	CHECK(tm->nitems == (int)(sizeof(items) / sizeof(items[0])), "the tuning screen has %d items", tm->nitems);
	for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++)
	{
		RTItem(items[i]);
	}

	/* 2: the greying and its reasons */
	CHECK(RTGreyed("sun elevation") && !strcmp(RTItem("sun elevation")->statusbar, "turn on sun first"),
		"sun elevation says %s", RTItem("sun elevation")->statusbar);
	CHECK(RTGreyed("AO rays") && !strcmp(RTItem("AO rays")->statusbar, "turn on ambient occlusion first"),
		"AO rays says %s", RTItem("AO rays")->statusbar);
	CHECK(RTGreyed("water hits"), "water hits live with water off");
	/* TASK59 slice 2b: the accumulation's row, shown and greyed while none of the effects it acts on runs */
	CHECK(RTGreyed("accumulate") && !strcmp(RTItem("accumulate")->statusbar, "turn on shadows, sun, AO or water first"),
		"accumulate says %s", RTItem("accumulate")->statusbar);
	CHECK(!RTGreyed("scaler") && !RTGreyed("MetalFX scale") && !RTGreyed("flat light") && !RTGreyed("debug view"), "a live row greyed");
	CHECK(RTGreyed("save preset") && !strcmp(RTItem("save preset")->statusbar, "the name is empty"),
		"save preset says %s", RTItem("save preset")->statusbar);
	before = restarts;
	tm->close(tm);
	CHECK(restarts == before, "left with nothing changed, %d restarts", restarts - before);

	/* 3: a row of the pair writes its word; it goes live with its effect */
	SetCv("r_rt_sun", "1");
	tm->draw(tm);
	CHECK(!RTGreyed("sun elevation"), "sun elevation greyed with sun on");
	RTItem("sun elevation");
	Menu_SlideItem(tm, 1);
	CHECK(!strcmp(Str("r_rt_sun_angles"), "60 45"), "sun elevation wrote %s", Str("r_rt_sun_angles"));
	RTItem("sun azimuth");
	Menu_SlideItem(tm, -1);
	CHECK(!strcmp(Str("r_rt_sun_angles"), "60 40"), "sun azimuth wrote %s", Str("r_rt_sun_angles"));

	/* TASK59 slice 2b: any one effect makes the accumulation's row live; a step writes the cvar */
	CHECK(!RTGreyed("accumulate") &&
		!strcmp(RTItem("accumulate")->statusbar, "blends the last frames' rays; 0 off"),
		"accumulate with sun on says %s", RTItem("accumulate")->statusbar);
	CHECK(RTItem("accumulate")->type == MTYPE_SLIDER, "accumulate is not a slider");
	Menu_SlideItem(tm, -1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_temporal") - 0.88f) < 0.001f, "accumulate wrote %s", Str("r_rt_temporal"));
	/* round 2: the slider reaches the renderer's maximum, RM_RTT_ALPHA_MAX 0.98, and stops there */
	SetCv("r_rt_temporal", "0.96");
	Menu_SlideItem(tm, 1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_temporal") - 0.98f) < 0.001f, "accumulate up from 0.96 wrote %s",
		Str("r_rt_temporal"));
	Menu_SlideItem(tm, 1);
	CHECK(fabsf(Cvar_VariableValue("r_rt_temporal") - 0.98f) < 0.001f, "accumulate past its top wrote %s",
		Str("r_rt_temporal"));
	SetCv("r_rt_sun", "0");
	SetCv("r_rt_water", "1");
	tm->draw(tm);
	CHECK(!RTGreyed("accumulate"), "accumulate greyed with the water on");
	/* the A/B side reads the water off: the row says whose switch did it */
	SetCv("r_rt_ab", "x|r_rt_water=0;");
	tm->draw(tm);
	CHECK(RTGreyed("accumulate") && !strcmp(RTItem("accumulate")->statusbar, "off in B of the A/B comparison"),
		"accumulate under B says %s", RTItem("accumulate")->statusbar);
	SetCv("r_rt_ab", "");
	SetCv("r_rt_water", "0");
	tm->draw(tm);
	CHECK(RTGreyed("accumulate"), "accumulate live with every effect off");
	SetCv("r_rt_temporal", "0.9");
	SetCv("r_rt_sun", "1");
	tm->draw(tm);
	/* TASK190 slice 2: under RT-primary it drives the mode's light and the water's blur, the water on by the
	   mode whatever the user's switch says; Retro reads every effect off: greyed by the mode */
	SetCv("r_rt_water", "0");
	SetCv("r_rt_sun", "0");
	SetCv("r_presentation", "3");
	tm->draw(tm);
	CHECK(!RTGreyed("accumulate") &&
		!strcmp(RTItem("accumulate")->statusbar, "blends the last frames' rays; 0 off"),
		"accumulate under RT-primary says %s", RTItem("accumulate")->statusbar);
	SetCv("r_rt_sun", "1");
	SetCv("r_rt_water", "1");
	SetCv("r_presentation", "2");
	tm->draw(tm);
	CHECK(RTGreyed("accumulate") && !strcmp(RTItem("accumulate")->statusbar, "set by the presentation"),
		"accumulate under Retro says %s", RTItem("accumulate")->statusbar);
	SetCv("r_presentation", "1");
	tm->draw(tm);
	CHECK(!RTGreyed("accumulate"), "accumulate greyed under Enhanced, where it blends");
	SetCv("r_presentation", "0");
	SetCv("r_rt_water", "0");
	tm->draw(tm);
	CHECK(!RTGreyed("accumulate"), "accumulate greyed with the sun on after the modes");

	/* 4: the debug view, one at a time */
	CHECK(NumChoices((menulist_s *)RTItem("debug view")) == VidRules_NumDebugViews(), "debug views: %d",
		NumChoices((menulist_s *)RTItem("debug view")));
	Menu_SlideItem(tm, 1);
	CHECK(Cvar_VariableValue("r_rt_shadows_show") == 1, "debug view 1 is not the shadows");
	Menu_SlideItem(tm, 1);
	CHECK(Cvar_VariableValue("r_rt_shadows_show") == 0 && Cvar_VariableValue("r_rt_sun_show") == 1,
		"debug view 2: shadows %g, sun %g", Cvar_VariableValue("r_rt_shadows_show"),
		Cvar_VariableValue("r_rt_sun_show"));

	/* 5: A/B and the presets queue their commands; a bad name queues nothing */
	RTItem("A/B: A: yours");
	Menu_SelectItem(tm);
	CHECK(!strcmp(cbuf_last, "rt_ab\n"), "A/B queued %s", cbuf_last);
	SetCv("r_rt_ab", "B: stock|r_rt_ao=0;");
	tm->draw(tm);
	RTItem("A/B: B: stock");
	/* TASK384: ten letters of a preset's name, so that two of them are told apart */
	SetCv("r_rt_ab", "B: preset night1|r_rt_ao=0;");
	tm->draw(tm);
	RTItem("A/B: B: night1");
	SetCv("r_rt_ab", "B: preset abcdefghijklmnop|r_rt_ao=0;");
	tm->draw(tm);
	RTItem("A/B: B: abcdefghij");
	snprintf(((menufield_s *)RTItem("preset name"))->buffer, 80, "%s", "x;quit");
	tm->draw(tm);
	cbuf_last[0] = '\0';
	RTItem("save preset");
	Menu_SelectItem(tm);
	CHECK(RTGreyed("save preset") && !cbuf_last[0], "a bad name queued %s", cbuf_last);
	snprintf(((menufield_s *)RTItem("preset name"))->buffer, 80, "%s", "mine");
	tm->draw(tm);
	RTItem("save preset");
	Menu_SelectItem(tm);
	CHECK(!strcmp(cbuf_last, "rt_preset save mine\n"), "save queued %s", cbuf_last);
	SetCv("r_rt_ab", "");

	/* 6: the presentation is written at once, and the renderer restarts as the screen is left */
	RTItem("presentation");
	Menu_SlideItem(tm, 1);
	CHECK(Cvar_VariableValue("r_presentation") == 1, "presentation wrote %g", Cvar_VariableValue("r_presentation"));
	CHECK(!strcmp(RTItem("presentation")->statusbar, "the renderer restarts when you leave"), "presentation says %s",
		RTItem("presentation")->statusbar);
	CHECK(restarts == before, "%d restarts before the screen was left", restarts - before);
	tm->close(tm);
	CHECK(restarts == before + 1, "%d restarts on leaving", restarts - before);
	SetCv("r_presentation", "0");
	VID_MenuRestarted();
	SetCv("r_rt_sun", "0");

	/* 7: off Metal (the screen drawn under a menu built for another renderer) every row is shown, greyed */
	Open("mylib", "7");
	tm->draw(tm);
	CHECK(tm->nitems == (int)(sizeof(items) / sizeof(items[0])), "off Metal the screen has %d items", tm->nitems);
	for (int i = 0; i < VidRules_TuneNum(); i++)
	{
		const menucommon_s *c = tm->items[i];

		/* TASK196 (HD5): the HDR rows with their own reason */
		CHECK((c->flags & QMF_GRAYED) && !strcmp(c->statusbar, VidRules_HdrItem(VidRules_TuneControl(i)->cvar) >= 0 ?
				"HDR is a Metal renderer feature" : "needs the Metal renderer"),
			"%s off Metal: greyed %d, %s", c->name, (c->flags & QMF_GRAYED) != 0, c->statusbar);
	}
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
	static const char *const names[] = { "HDR", "HDR peak" };
	for (int i = 0; i < 2; i++)
	{
		const int w_hdr = Writes("r_hdr"), w_peak = Writes("r_hdr_peak");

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

	/* after the colour space, on the renderer's page */
	HdrOpen("metal", "-1", "0", "0");
	CHECK(Find("HDR") == Find("colour space") + 1 && menu == sub_menu, "HDR is not after the colour space");
	CHECK(Find("HDR peak") == Find("HDR") + 1, "HDR peak is not after HDR");

	HdrOpen("mylib", "16", "1", "0");
	HdrGreyed("mylib", "HDR is a Metal renderer feature");
	HdrOpen("mylib", "16", "0", "0");
	HdrGreyed("mylib", "HDR is a Metal renderer feature");
	HdrOpen("metal", "-1", "0", "0");
	HdrGreyed("no reading", "the display's headroom is unavailable");
	HdrOpen("metal", "", "1", "0");
	HdrGreyed("no cvar", "the display's headroom is unavailable");
	HdrOpen("metal", "1", "1", "0");
	HdrGreyed("headroom 1", "this display reports no extended range");
	HdrOpen("metal", "16", "1", "2");
	HdrGreyed("Retro", "Retro is a 16-bit SDR look");
	CHECK(!Greyed("colour space"), "the colour space greyed under Retro, which holds HDR off");

	/* with headroom: the switch live, the peak greyed until it is on */
	HdrOpen("metal", "3.2", "0", "0");
	CHECK(!Greyed("HDR") && !strcmp(Shown("HDR"), "off"), "HDR greyed %d, shows %s", Greyed("HDR"), Shown("HDR"));
	CHECK(Greyed("HDR peak") && !strcmp(Item("HDR peak")->statusbar, "HDR is off"),
		"HDR peak says %s", Item("HDR peak")->statusbar);
	CHECK(!Greyed("colour space"), "the colour space greyed with HDR off");
	before = restarts;
	CHECK(Slide("HDR", 1), "HDR Right");
	CHECK(!strcmp(Str("r_hdr"), "1") && restarts == before, "r_hdr %s after Right, %d restarts: not live",
		Str("r_hdr"), restarts - before);
	CHECK(!Greyed("HDR peak"), "HDR peak greyed with HDR on: %s", Item("HDR peak")->statusbar);
	CHECK(strstr(Item("HDR peak")->statusbar, "3.2") != NULL, "HDR peak does not show the headroom: %s",
		Item("HDR peak")->statusbar);
	CHECK(Greyed("colour space") && !strcmp(Item("colour space")->statusbar, "set by HDR"),
		"colour space with HDR on: greyed %d, %s", Greyed("colour space"), Item("colour space")->statusbar);
	CheckStatus("HDR peak at 3.2", Item("HDR peak")->statusbar);
	HdrOpen("metal", "16", "1", "0");
	CHECK(!Greyed("HDR peak"), "HDR peak greyed at headroom 16");
	CheckStatus("HDR peak at 16", Item("HDR peak")->statusbar);
	HdrOpen("metal", "3.2", "0", "0");
	Slide("HDR", 1);
	Slide("HDR peak", 1);
	CHECK(Cvar_VariableValue("r_hdr_peak") == 4.5f, "r_hdr_peak %s after Right", Str("r_hdr_peak"));
	Apply();
	CHECK(Writes("r_hdr") == 1 && !strcmp(Str("r_hdr"), "1"), "apply wrote r_hdr again (%d writes)", Writes("r_hdr"));
	CHECK(Writes("metal_colorspace") == 0, "apply wrote the colour space while HDR sets it");

	/* opened with r_hdr 1: shows on; Left turns it off at once, and the peak greys again */
	HdrOpen("metal", "3.2", "1", "0");
	CHECK(!strcmp(Shown("HDR"), "on"), "HDR shows %s with r_hdr 1", Shown("HDR"));
	CHECK(Slide("HDR", -1) && !strcmp(Str("r_hdr"), "0"), "r_hdr %s after Left", Str("r_hdr"));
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
	CHECK(Slide("colour space", 1) && !strcmp(Shown("colour space"), "sRGB"), "Right");
	CHECK(!strcmp(Str("metal_colorspace"), "1"), "the choice wrote metal_colorspace %s", Str("metal_colorspace"));

	/* close and re-open the render options page */
	menu = main_menu;
	Cursor("render options...");
	Menu_SelectItem(menu);
	menu = sub_menu;
	CHECK(!strcmp(Shown("colour space"), "sRGB"), "re-opened page lost the choice: %s", Shown("colour space"));

	/* HDR on greys it, HDR off enables it again: the choice is back */
	Slide("HDR", 1);
	CHECK(Greyed("colour space"), "colour space not greyed with HDR on");
	Slide("HDR", -1);
	CHECK(!Greyed("colour space") && !strcmp(Shown("colour space"), "sRGB"),
		"HDR toggle lost the choice: %s", Shown("colour space"));
	CHECK(!strcmp(Str("metal_colorspace"), "1"), "HDR left metal_colorspace %s", Str("metal_colorspace"));

	SetCv("metal_colorspace", "0");
	SetCv("r_hdr", "0");
}

/* TASK196 (HD5): the tuning screen's HDR rows, greyed with the display's reason, live with headroom */
static void
test_hdr_tuning_rows(void)
{
	menuframework_s *tm;

	SetCv("r_hdr", "0");
	SetCv("r_hdr_peak", "4");
	SetCv("r_presentation", "0");
	SetCv("r_rt_ab", "");
	SetCv("r_hdr_headroom", "1");
	OpenRT("1");
	RTItem("tuning...");
	Menu_SelectItem(rt_menu);
	tm = rt_menu = menu;
	CHECK(RTGreyed("HDR") && !strcmp(RTItem("HDR")->statusbar, "this display reports no extended range"),
		"tuning HDR says %s", RTItem("HDR")->statusbar);
	CHECK(RTGreyed("HDR peak") && !strcmp(RTItem("HDR peak")->statusbar, "this display reports no extended range"),
		"tuning HDR peak says %s", RTItem("HDR peak")->statusbar);
	RTItem("HDR");
	Menu_SlideItem(tm, 1);
	CHECK(!strcmp(Str("r_hdr"), "0"), "the greyed tuning HDR wrote r_hdr %s", Str("r_hdr"));

	SetCv("r_hdr_headroom", "4");
	tm->draw(tm);
	CHECK(!RTGreyed("HDR"), "tuning HDR greyed with headroom: %s", RTItem("HDR")->statusbar);
	CHECK(RTGreyed("HDR peak") && !strcmp(RTItem("HDR peak")->statusbar, "HDR is off"),
		"tuning HDR peak says %s", RTItem("HDR peak")->statusbar);
	RTItem("HDR");
	Menu_SlideItem(tm, 1);
	CHECK(!strcmp(Str("r_hdr"), "1"), "tuning HDR wrote r_hdr %s", Str("r_hdr"));
	CHECK(!RTGreyed("HDR peak"), "tuning HDR peak greyed with HDR on: %s", RTItem("HDR peak")->statusbar);
	CheckStatus("tuning HDR peak at 4", RTItem("HDR peak")->statusbar);
	SetCv("r_hdr_headroom", "16");
	tm->draw(tm);
	CheckStatus("tuning HDR peak at 16", RTItem("HDR peak")->statusbar);
	SetCv("r_hdr_headroom", "4");
	tm->draw(tm);
	RTItem("HDR peak");
	Menu_SlideItem(tm, -1);
	CHECK(Cvar_VariableValue("r_hdr_peak") == 3.5f, "tuning HDR peak wrote %s", Str("r_hdr_peak"));

	SetCv("r_presentation", "2");
	tm->draw(tm);
	CHECK(RTGreyed("HDR") && !strcmp(RTItem("HDR")->statusbar, "Retro is a 16-bit SDR look"),
		"tuning HDR under Retro says %s", RTItem("HDR")->statusbar);

	SetCv("r_hdr", "0");
	SetCv("r_hdr_peak", "4");
	SetCv("r_hdr_headroom", "-1");
	SetCv("r_presentation", "0");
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
	Open(renderer, modes);
	menu = main_menu;
	Cursor("ray tracing...");
	Menu_SelectItem(menu);
	if (menu == main_menu)
	{
		/* greyed off Metal: the screen is still built, so the test calls the entry's own callback */
		menu = NULL;
		M_Menu_Video_f();
		main_menu = menu;
		Cursor("ray tracing...");
		((menucommon_s *)main_menu->items[main_menu->cursor])->flags &= ~QMF_GRAYED;
		Menu_SelectItem(menu);
	}
	rt_menu = menu;
	e = OptItem(rt_menu, "optimizer...");
	CHECK(!(e->flags & QMF_GRAYED), "the optimizer's entry is greyed");
	Menu_SelectItem(rt_menu);
	CHECK(menu != rt_menu && menu->keepview, "the optimizer's screen did not open");
	return menu;
}

static void
test_optimizer_screen(void)
{
	static const char *const names[] = { "resolution", "ray tracing", "HDR", "AI upscaling", "denoising",
		"presentation", "target", "preset name", "run", "cancel", "review", "flip A and B", "save result", "accept" };
	static const char *const refs[] = { "metal", "mylib" };
	menuframework_s *om;
	menufield_s *name;

	/* the same fourteen items under every renderer and capability; another renderer greys them all */
	for (size_t r = 0; r < sizeof(refs) / sizeof(refs[0]); r++)
	{
		for (int a = 0; a < 2; a++)
		{
			opt_state_b.bname[0] = '\0';
			om = OpenOpt(refs[r], a ? "1" : "0", r ? "1" : "15");
			CHECK(om->nitems == 14, "%s ray tracing %d: the optimizer screen has %d items", refs[r], a, om->nitems);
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
	CHECK(!(OptItem(om, "resolution")->flags & QMF_GRAYED), "resolution greyed");
	CHECK(!(OptItem(om, "run")->flags & QMF_GRAYED), "run greyed: %s", OptItem(om, "run")->statusbar);
	CHECK((OptItem(om, "cancel")->flags & QMF_GRAYED) && !strcmp(OptItem(om, "cancel")->statusbar, "no run is on"),
		"cancel is live with no run");
	for (int i = 10; i < 14; i++)
	{
		CHECK(OptItem(om, names[i])->flags & QMF_GRAYED, "%s live with no result", names[i]);
	}

	/* a capability that is false greys its priority with the reason, and left and right change nothing */
	SetCv("r_rt_available", "0");
	om->draw(om);
	CHECK((OptItem(om, "ray tracing")->flags & QMF_GRAYED) &&
		!strcmp(OptItem(om, "ray tracing")->statusbar, "no ray tracing on this device"), "rt rule");
	CHECK(OptItem(om, "denoising")->flags & QMF_GRAYED, "denoising live without ray tracing");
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
	CHECK(!(OptItem(om, "presentation")->flags & QMF_GRAYED), "the presentation's row greyed under Ray traced");
	SetCv("r_metalfx_modes", "3");
	om->draw(om);
	CHECK((OptItem(om, "presentation")->flags & QMF_GRAYED) &&
		!strcmp(OptItem(om, "presentation")->statusbar, "needs the MetalFX temporal scaler"), "the row without the scaler");
	SetCv("r_metalfx_modes", "15");
	SetCv("r_presentation", "0");
	om->draw(om);

	/* ranking: denoising up one place writes optimize_rank and only it */
	(void)OptItem(om, "denoising");
	Menu_SlideItem(om, -1);
	CHECK(!strcmp(Str("optimize_rank"), "rt resolution hdr denoise upscale presentation"), "rank is %s",
		Str("optimize_rank"));
	CHECK(Writes("optimize_rank") == 1, "optimize_rank written %d times", Writes("optimize_rank"));

	/* run: the first select tells, the second runs; the target is written at the run, never before */
	cbuf_last[0] = '\0';
	name = (menufield_s *)OptItem(om, "preset name");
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

	/* a result: review, flip, save and accept live; none writes a tuning setting */
	int tune_writes = 0;

	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		tune_writes += Writes(VidRules_PresetCvar(i, NULL));
	}
	opt_state_b.side = 1;
	snprintf(opt_state_b.bname, sizeof(opt_state_b.bname), "optimized");
	for (int i = 0; i < RTPRESET_MAXROWS; i++)
	{
		snprintf(opt_state_b.bvals[i], sizeof(opt_state_b.bvals[i]), "v%d", i);
	}
	/* a preset the player loaded into B (rt_preset ab) is no result: no run has finished */
	opt_result[0] = '\0';
	om = OpenOpt("metal", "1", "15");
	for (int i = 10; i < 14; i++)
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
	for (int i = 10; i < 14; i++)
	{
		const menucommon_s *c = OptItem(om, names[i]);

		CHECK((c->flags & QMF_GRAYED) && c->statusbar && strstr(c->statusbar, "a run is on"),
			"%s mid-run: greyed %d, %s", names[i], (c->flags & QMF_GRAYED) != 0,
			c->statusbar ? c->statusbar : "(none)");
	}
	/* a result left by an earlier run, and a new run on: still greyed */
	snprintf(opt_result, sizeof(opt_result), "optimized");
	snprintf(opt_state_b.bname, sizeof(opt_state_b.bname), "optimized");
	om = OpenOpt("metal", "1", "15");
	for (int i = 10; i < 14; i++)
	{
		CHECK(OptItem(om, names[i])->flags & QMF_GRAYED, "%s live mid-run with an old result", names[i]);
	}
	/* the run finished and published its result to B: live */
	SetCv("optimize_state", "0");
	om = OpenOpt("metal", "1", "15");
	for (int i = 10; i < 14; i++)
	{
		CHECK(!(OptItem(om, names[i])->flags & QMF_GRAYED), "%s greyed with a result", names[i]);
	}
	/* TASK332: review opens the result screen, and its result on B again */
	cbuf_last[0] = '\0';
	(void)OptItem(om, "review");
	Menu_SelectItem(om);
	CHECK(menu != om && !cbuf_last[0] && res_choices[OPTCHOICE_OPEN] == 1, "review: %s, open %d", cbuf_last,
		res_choices[OPTCHOICE_OPEN]);
	menu->close(menu);
	menu = om;
	(void)OptItem(om, "flip A and B");
	Menu_SelectItem(om);
	CHECK(!strcmp(cbuf_last, "rt_ab\n"), "flip queued %s", cbuf_last);

	name = (menufield_s *)OptItem(om, "preset name");
	snprintf(name->buffer, sizeof(name->buffer), "mine");
	(void)OptItem(om, "save result");
	Menu_SelectItem(om);
	CHECK(opt_saves == 1 && !strcmp(opt_saved_name, "mine") && !strcmp(opt_saved_vals[0], "v0"),
		"save: %d saves, name %s, first value %s", opt_saves, opt_saved_name, opt_saved_vals[0]);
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
	CHECK(tune_writes == 0, "the screen wrote a tuning setting before accept");
	(void)OptItem(om, "accept");
	Menu_SelectItem(om);
	CHECK(!strcmp(cbuf_last, "rt_preset load optimized\n"), "accept queued %s", cbuf_last);

	/* a name that is no name greys run and save, with the rule's reason */
	snprintf(name->buffer, sizeof(name->buffer), "a/b");
	om->draw(om);
	(void)OptItem(om, "run");
	CHECK(OptItem(om, "run")->flags & QMF_GRAYED && OptItem(om, "save result")->flags & QMF_GRAYED, "a bad name");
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
		{ "r_rt_ao_scale", "1", "0.5", "AO scale: full -> 1/2" },
		{ "r_rt_water_hits", "1", "0", "water hits: map surfaces -> picture only" },
		{ "r_hdr", "1", "0", "HDR: on -> off" },
		{ "r_metalfx", "2", "1", "MetalFX scaler: temporal -> spatial" },
		{ "r_metalfx_scale", "1", "0.5", "MetalFX scale: full -> 1/2" },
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

/* Opens the tuning screen from the ray-tracing screen. */
static menuframework_s *
OpenTune(const char *avail, const char *modes)
{
	OpenRT(avail);
	SetCv("r_metalfx_modes", modes);
	RTItem("tuning...");
	((menucommon_s *)rt_menu->items[rt_menu->cursor])->flags &= ~QMF_GRAYED;
	Menu_SelectItem(rt_menu);
	CHECK(menu != rt_menu, "the tuning screen did not open");

	return menu;
}

/* every menu videomenu.c builds */
enum { PAGE_VIDEO, PAGE_RENDERER, PAGE_RT, PAGE_TUNE, PAGE_OPT, PAGE_TEXTURES, NUM_PAGES };
static const char *const page_names[NUM_PAGES] = { "video", "render options", "ray tracing", "tuning", "optimizer",
	"textures and models" };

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
			OpenRT("1");
			return rt_menu;
		case PAGE_TUNE:
			return OpenTune("1", "15");
		case PAGE_OPT:
			return OpenOpt("metal", "1", "15");
		default:
			SetCv("r_rt_available", "1");
			Open("metal", "15");
			return (page == PAGE_VIDEO) ? main_menu : (page == PAGE_TEXTURES) ? TexPage() : sub_menu;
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

/* The next frame of the tuning screen: ref_metal reads r_metalfx (rm_fx_supported), then the screen is drawn. */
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

/* Left and Right on the tuning screen's scaler (every platform): each steps
   to the next mode the GPU has in its own direction, and stays when there is
   none, also after the renderer's frame has put back a mode it lacks */
static void
test_tuning_scaler_keys(void)
{
	static const char *const modes[] = { "1", "3", "5", "7", "9", "15" };

	for (size_t k = 0; k < sizeof(modes) / sizeof(modes[0]); k++)
	{
		const int mask = atoi(modes[k]);

		for (int from = 0; from < 4; from++)
		{
			for (int dir = -1; dir <= 1; dir += 2)
			{
				const char value[2] = { (char)('0' + from), 0 };
				menuframework_s *tm;
				menulist_s *l;
				int want = from;

				if (!(mask & (1 << from)))
				{
					continue;
				}

				for (int i = from + dir; i >= 0 && i <= 3; i += dir)
				{
					if (mask & (1 << i))
					{
						want = i;
						break;
					}
				}

				Reset();
				SetCv("r_presentation", "0");
				tm = OpenTune("1", modes[k]);
				SetCv("r_metalfx", value);
				TuneFrame(tm);
				rt_menu = tm;
				l = (menulist_s *)RTItem("scaler");
				Menu_SlideItem(tm, dir);
				TuneFrame(tm);
				CHECK(l->curvalue == want && (int)Cvar_VariableValue("r_metalfx") == want,
					"modes %s from %d, key %d: at %d, cvar %g, not %d", modes[k], from, dir, l->curvalue,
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

	/* the scaler, on both screens, from every mode the GPU has; bit m of the mask is mode m */
	for (size_t k = 0; k < sizeof(modes) / sizeof(modes[0]); k++)
	{
		const unsigned mask = atoi(modes[k]);

		for (int from = 0; from < 4; from++)
		{
			const char value[2] = { (char)('0' + from), 0 };
			menuframework_s *tm;

			if (!(mask & (1u << from)))
			{
				continue;
			}

			Reset();
			SetCv("r_presentation", "0");
			SetCv("r_metalfx", value);
			Open("metal", modes[k]);
			snprintf(what, sizeof(what), "MetalFX scaler, modes %s", modes[k]);
			CheckCycle(what, sub_menu, List("MetalFX scaler"), mask, NULL);

			tm = OpenTune("1", modes[k]);
			SetCv("r_metalfx", value);
			tm->draw(tm);
			rt_menu = tm;
			snprintf(what, sizeof(what), "tuning scaler, modes %s", modes[k]);
			CheckCycle(what, tm, (menulist_s *)RTItem("scaler"), mask, TuneFrame);
		}
	}

	/* the presentation on the tuning screen: only the modes that apply, one without ray tracing */
	for (int avail = 0; avail < 2; avail++)
	{
		menuframework_s *tm = OpenTune(avail ? "1" : "0", "15");
		unsigned mask = 0;

		for (int p = 0; p < VIDPRES_COUNT; p++)
		{
			mask |= (unsigned)(VidRules_PresentationMode(p, "metal", avail, GfxMask()).enabled != 0) << p;
		}

		rt_menu = tm;
		CHECK(mask == (avail ? 0xb : 1), "the modes that apply: %x", mask);
		CheckCycle("tuning presentation", tm, (menulist_s *)RTItem("presentation"), mask, TuneFrame);
	}

	/* and Ray traced is one that does not apply without the temporal scaler, also where the GPU traces rays: a press past
	   the last one that does moves and writes nothing, and leaving asks for no restart */
	for (int k = 0; k < 2; k++)
	{
		menuframework_s *tm = OpenTune("1", k ? "7" : "3");
		const int before = restarts;

		SetCv("r_presentation", "1");
		VID_MenuRestarted();
		tm->draw(tm);
		rt_menu = tm;
		RTItem("presentation");
		Menu_SlideItem(tm, 1);
		CHECK(!strcmp(Str("r_presentation"), k ? "3" : "1"), "tuning, Ray traced %s the temporal scaler: r_presentation %s",
			k ? "with" : "without", Str("r_presentation"));
		tm->close(tm);
		CHECK(restarts == before + k, "tuning, Ray traced %s the temporal scaler: %d restarts", k ? "with" : "without",
			restarts - before);
		SetCv("r_presentation", "0");
		VID_MenuRestarted();
	}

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
enum { TURN_PRESETS = NUM_PAGES, TURN_RESULT, NUM_TURN_PAGES };
typedef struct { int w, h; float scale; } screen_t;
typedef struct { menuframework_s m; menulist_s items[MAXMENUITEMS]; } turnkept_t;

static menuframework_s *
OpenTurnPage(int page)
{
	if (page < NUM_PAGES)
	{
		return OpenPage(page);
	}
	if (page == TURN_PRESETS)
	{
		OpenPage(PAGE_VIDEO);
		menu = main_menu;
		Cursor("preset actions...");
		Menu_SelectItem(menu);
		return (menu != main_menu) ? menu : NULL;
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

			/* the renderer's page is built with the video menu and opened later: a turn between the two */
			if (page == PAGE_RENDERER)
			{
				OpenPage(PAGE_VIDEO);
				under = main_menu;
				TurnScreen(to);
				TurnFrame(under);
				menu = under;
				Cursor("render options...");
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
 * that the video, render options and tuning pages hold is found in the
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
	if (page == PAGE_TUNE)
	{
		Cursor("ray tracing...");
		Menu_SelectItem(menu);
		menu->cursor = menu->nitems - 2;	/* "tuning..." */
		Menu_SelectItem(menu);
		return menu;
	}
	if (page == PAGE_TEXTURES)
	{
		return TexPage();
	}
	return (page == PAGE_VIDEO) ? main_menu : sub_menu;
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

	k ^= 1;
	snprintf(text[k], sizeof(text[0]), "%s", (c->type == MTYPE_SPINCONTROL) ? l->itemnames[l->curvalue] :
		s->cvar ? Str(s->cvar) : "");
	return text[k];
}

static void
test_a_press_that_moves_nothing(void)
{
	char own[32];	/* what the item moved after the preset wrote */
	/* Metal without the third scaler, which the tuning page's scaler steps over, then with what "denoiser" and
	   "HDR peak" need */
	static const char *const renderers[] = { "mylib", "metal", "metal" };
	static const int pages[] = { PAGE_VIDEO, PAGE_RENDERER, PAGE_TEXTURES, PAGE_TUNE };
	static const char *const never[] = {	/* live in no walk */
		"frame generation",	/* it is not built yet (VidRules_Item) */
	};
	static struct { const char *name; int page; qboolean pressed; } items[4 * MAXMENUITEMS];
	int live = 0, compared = 0, nitems = 0;

	OpenPage(PAGE_TUNE);
	SetCv("r_metalfx", "1");
	SetCv("r_rt_denoiser", "1");
	SetCv("r_rt_ao", "1");
	SetCv("r_rt_sun", "1");
	SetCv("r_rt_water", "1");
	SetCv("r_hdr", "0");
	NmKeep(&nm_base);

	for (int r = 0; r < (int)ARRLEN(renderers); r++)
	{
		nm_modes = (r < 2) ? "3" : "15";
		snprintf(nm_base.s[FindIndex("r_hdr")], sizeof(nm_base.s[0]), "%d", r == 2);
		for (int p = (r < 1) ? 2 : 3; p >= 0; p--)	/* the tuning page is Metal's */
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
		qboolean greyed = false;

		for (int n = 0; n < (int)ARRLEN(never); n++)
		{
			greyed |= !strcmp(items[i].name, never[n]);
		}
		CHECK(items[i].pressed == !greyed, "%s, \"%s\": %s", page_names[items[i].page], items[i].name,
			greyed ? "it is live now" : "Enter was never pressed while it was live");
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
	M_Menu_Video_f();
	CHECK(Slide("graphics preset", -1) && Slide("presentation", 1), "they do not move");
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
		Open("metal", "15");
		fs_looks = 0;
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
		CHECK(DoorPage() != main_menu, "no page of the presets' actions");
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
	CHECK(Greyed("go back to") && Greyed("fit to this Mac") && Greyed("measure speed"), "a preset's action is live");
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
			CHECK(!strcmp(((const menucommon_s *)sub_menu->items[i - 1])->name, "MetalFX scale"), "it is not under the scale");
			return c;
		}
	}
	printf("FAIL: the render options page has no line with the view's size\n");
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
	CHECK(Slide("MetalFX scaler", 1), "scaler Right");
	SizeCheck("the scaler moved");
	CHECK(!strcmp(SizeLine(), "drawn at 1280x720, shown at 2560x1440"), "%s", SizeLine());
	CHECK(Slide("MetalFX scale", 1), "scale Right");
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
		Cursor("render options...");
		Menu_SelectItem(menu);
		SizeCheck(VidRules_GfxName(p));
		/* the look that fits this frame, as the preset has it */
		CHECK((size_now.iw < size_now.ow) == (atof(GfxWant(p, 2, 1)) < 1), "preset %d draws at %d of %d", p, size_now.iw,
			size_now.ow);
	}

	/* what waits for a restart or for "apply" changes no size before it: the line is the running renderer's */
	Reset();
	SetCv("r_metalfx", "2");
	SetCv("r_presentation", "0");
	SetCv("r_rt_available", "1");
	Open("metal", "15");
	snprintf(was, sizeof(was), "%s", SizeFrame());
	CHECK(Slide("presentation", 1) && Cvar_VariableValue("r_presentation"), "the presentation does not move");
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

	/* the other renderers enlarge nothing: the client's view (viewsize 90), whatever ref_metal left there */
	SetCv("metal_view_size", "1280x720 2560x1440");
	Open("mylib", "15");
	cl.refdef.width = 1152;
	cl.refdef.height = 864;
	CHECK(!strcmp(SizeLine(), "drawn and shown at 1152x864"), "mylib: %s", SizeLine());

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
	test_frame_generation_is_greyed_and_not_written();
	test_water_hits_item();
	test_apply_reads_r_metalfx_as_an_index();
	test_status_text_fits_the_screen();
	test_greyed_items_cannot_be_changed();
	test_scale_survives_a_scaler_move_and_greyed_cvars_stay();
	test_custom_scale_is_not_a_choice();
	test_ao_items_apply();
	test_colorspace_item();
	test_the_banner_is_clear_of_the_items();
	test_ray_tracing_entry_is_always_present();
	test_ray_tracing_screen();
	test_presentation_item();
	test_perf_display_item();
	test_graphics_presets();
	test_graphics_speed();
	test_rt_screen_under_presentation();
	test_screens_under_retro();
	test_rt_screen_under_rtprimary();
	test_metalfx_under_rtprimary();
	test_tuning_screen();
	test_hdr_items();
	test_colorspace_choice_and_hdr();
	test_hdr_tuning_rows();
	test_optimizer_screen();
	test_optimizer_result_screen();
	test_optimizer_result_lists_every_change();
	test_pointer_hits_every_type();
	test_pointer_boxes_are_what_is_drawn();
	test_pointer_press();
	test_pointer_cycles_every_spin_control();
	test_tuning_scaler_keys();
	test_turn_with_a_screen_open();
	test_a_press_that_moves_nothing();
	test_view_size_line();
	test_textures_and_models();

	printf("videomenu_test: %d checks, %d failed\n", checks, failed);

	return failed ? 1 : 0;
}
