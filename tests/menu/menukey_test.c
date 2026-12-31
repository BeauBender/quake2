/*
 * Host test of what a press at a place means to src/client/menu/menu.c
 * while its cursor must not move (M_PointerKey, TASK175 slice 2c-3): the
 * real menu.c and qmenu.c, driven through M_PointerPos and M_Keydown as
 * sdl3.c drives them on visionOS, and through touch.c and M_Tap as it drives
 * them on iPhone and iPad (TASK358). menu.c is included, for its screens are
 * static. The turn with the touch controls over a menu (FIX207) has the real
 * touch.c too. No SDL, no engine, no game data: menukey_stubs.c has the rest.
 * Run by tests/check-video-menu.sh.
 */

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <strings.h>

#include "src/client/menu/menu.c"
#include "src/client/menu/header/vidrules.h"
#include "src/client/input/header/touch.h"

#define SCALE 2

/* FIX505: the loading picture's start and end are cl_screen.c's own too, and these two are what they work with */
extern int scr_draw_loading;
void SCR_BeginLoadingPlaque(void);

viddef_t viddef;
client_static_t cls;
client_state_t cl;
qboolean keydown[K_LAST];
int key_repeats[K_LAST], anykeydown, abort_cinematic;
int num_cl_weaponmodels;
char cl_weaponmodels[MAX_CLIENTWEAPONMODELS][MAX_QPATH];
qboolean japanese_confirm;

/* what the slots hold, and the comment of a good one */
static savestate_t fake_state = SAVE_EMPTY;
static char fake_comment[SAVE_COMMENT_CHARS];

static cvar_t cvar = { .name = "", .string = "" };
static char command[1024], removed[256];

/* SCR_GetMenuScale is cl_screen.c's own (check-video-menu.sh cuts it out), by this value */
static cvar_t menuscale = { .name = "r_menuscale", .string = "", .value = SCALE };
cvar_t *r_menuscale = &menuscale;
/* FIX207: the sounds, commands, cvar writes and file accesses since the test set it to 0 (menukey_stubs.c too) */
int effects;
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
 * and the preset Balanced in force, picked at a large size: below full size,
 * so "fit 3D resolution" is live on every screen. A build before TASK385 had
 * written it, with the effects by r_presentation, so picking another preset
 * restarts the renderer; not for the walk. Else each cvar is empty.
 */
void Video_Open(void);
static qboolean video_real;
static cvar_t metal = { .name = "vid_renderer", .string = "metal" };
cvar_t *vid_renderer = &metal, *vid_fullscreen = &cvar;
char vid_loaded_renderer[32] = "metal";
static struct { char name[32], value[160]; } video_set[128];	/* what its items wrote (TASK335) */
static int num_video_set, restarts;
void VID_Restart_f(void) { restarts++; }
static qboolean box_drawn;	/* whether a message box is drawn */
qboolean R_EndWorldRenderpass(void) { return box_drawn; }

/* FIX454: what every other cvar holds and whose it is, and what a menu wrote back of them */
static const char *cvar_text = "";
static qboolean cvar_server;
static char written[1024];
static int written_other;	/* of them, those with another value or another writer than the cvar has */
const char *Cvar_VariableString(const char *n);
qboolean Cvar_ServerWrote(const char *n) { (void)n; return cvar_server; }
qboolean Cvar_LoadWrote(const char *n) { (void)n; return false; }
void Cvar_HoldMarks(qboolean hold) { (void)hold; }
void
Cvar_SetBack(const char *n, const char *v, int whose)
{
	size_t len = strlen(written);

	effects++;
	written_other += strcmp(v, Cvar_VariableString(n)) || (whose != 0) != (cvar_server != 0);
	snprintf(written + len, sizeof(written) - len, "%s=%s %s\n", n, v, whose ? "server" : "player");
}

static int walk_bare = -1;	/* menuwalk.h's: -1 while it does not run */
static qboolean walk_saved;	/* its too: the configuration was another device's */

/* TASK384: what is connected, whether the player set the stick speeds one by one, and how often they gave way */
#define ALL_DEVICES (INDEV_KEYBOARD | INDEV_MOUSE | INDEV_GAMEPAD | INDEV_RUMBLE | INDEV_GYRO)
static int devices = ALL_DEVICES, joy_applied;
static qboolean joy_custom;
int IN_Devices(void) { return (walk_bare == 1) ? 0 : devices; }
qboolean IN_MatchJoyPreset(void) { return !joy_custom; }
void IN_ApplyJoyPreset(void) { joy_applied++; }
/* and its speed up and down, whether its gyro waits to be calibrated, and how often that was begun */
static cvar_t pitch_speed = { .name = "joy_pitchspeed", .string = "" };
cvar_t *joy_pitchspeed = &pitch_speed;
static int uncalibrated, calibrations;
qboolean IsCalibrationZero(void) { return uncalibrated; }
void StartCalibration(void) { calibrations++; }

/* cl_upscale.c's never greys the item without a reason either (test_cl_upscale.c) */
int
CL_UpscaleVTItem(int available, const char *why, upscale_vt_fetch_t fetch, char *status, size_t size)
{
	(void)available, (void)why, (void)fetch;
	snprintf(status, size, "unsupported");
	return 0;
}

const char *
Cvar_VariableString(const char *n)
{
	static const char *const able[][3] = {
		{ "r_metalfx_modes", "15", "1" }, { "r_rt_available", "1", "0" }, { "r_hdr_headroom", "4", "1" },
		{ "r_mode", "4", "4" }, { "skin", "one/one", "one/one" }, { "r_presentation", "0", "0" }
	};
	/* the most that a Vision Pro can do: MetalFX has the spatial scaler alone there. And what a configuration from
	   another device may hold, which its lists do not have: the scaler "denoised" and the denoiser "MetalFX" */
	static const char *const vision[][2] = { { "r_metalfx_modes", "3" }, { "r_metalfx", "3" }, { "r_rt_denoiser", "2" } };
	static const char *const set[][2] = {
		{ "r_metalfx_modes", "15" }, { "r_rt_available", "1" }, { "r_gpu", "11 Apple M6" }, { "optimize_target", "60" },
		{ "vid_preset_saved", "preset=1:1:0.5" }, { "r_presentation", "1" }, { "optimize_rank", "rt resolution hdr upscale denoise presentation" },
		/* so slow that Performance is Stock in the small frames here (FIX536) */
		{ "vid_gpu_speed", "0.02 v2 11 Apple M6" }
	};

	for (int i = num_video_set - 1; video_real && i >= 0; i--)
	{
		if (!strcmp(n, video_set[i].name))
		{
			return video_set[i].value;
		}
	}

	for (int i = 0; walk_bare == 0 && VidRules_Platform() == VIDPLAT_VISIONOS && i < (walk_saved ? 3 : 1); i++)
	{
		if (!strcmp(n, vision[i][0]))
		{
			return vision[i][1];
		}
	}

	/* TASK384: a device that has no scaler, no ray tracing and a display with no headroom, or all of them */
	for (size_t i = 0; walk_bare >= 0 && i < ARRLEN(able); i++)
	{
		if (!strcmp(n, able[i][0]))
		{
			return able[i][1 + walk_bare];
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
		/* the name first: with the look worked out for every row of every read, that was nine tenths of this test's time */
		if (!strcmp(n, VidRules_GfxRow(i)->cvar))
		{
			const int mask = (VidRules_Platform() == VIDPLAT_VISIONOS) ? VIDMFX_OFF | VIDMFX_SPATIAL : VIDMFX_ALL;
			const char *v = VidRules_GfxValue(VidRules_GfxFit(VIDGFX_BALANCED, 1, 1, 0, 0, 1, mask), i, mask, 0);

			if (v)
			{
				return v;
			}
		}
	}

	return cvar_text;
}

static qboolean opt_views;	/* menuwalk.h's own state of the run in place of these */
static vidoptres_in_t opt_view;
void Video_Result(void);
/* no run is on and none has ended; B is no preset. For the walk one has ended on the device that can do it all, with the
   longest list of changes: a result sets at most OPT_NCV settings (optimize.c) */
int
Optimize_View(vidoptres_in_t *in, const char *before[RTPRESET_MAXROWS], const char *after[RTPRESET_MAXROWS])
{
	memset(in, 0, sizeof(*in));

	if (walk_bare != 0 && !opt_views)
	{
		return 0;
	}

	*in = opt_views ? opt_view :
		(vidoptres_in_t){ .outcome = VIDOPTRES_MET, .target_ms = 16.7f, .start_ms = 30, .result_ms = 16, .nchanges = OPT_NCV };

	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		before[i] = "1";
		after[i] = (i < OPT_NCV) ? "0" : "1";
	}

	return VidRules_PresetNum();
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
	effects++;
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
const char *Cvar_ServerReplaced(const char *n) { (void)n; return ""; }
float Cvar_PlayersNumber(const char *n) { return Cvar_VariableValue(n); }
void Cvar_SetValueByPlayer(const char *n, float v) { Cvar_SetValue(n, v); }
void Cvar_SetByPlayer(const char *n, const char *v) { VideoSet(n, v); }
cvar_own_t Cvar_OwnUnder(const char *n) { (void)n; return (cvar_own_t){ "", false }; }
void Cvar_PutBackWhole(const char *n, const char *v, int whose, const cvar_own_t *own) { (void)whose; (void)own; VideoSet(n, v); }
/* nothing is lent here (FIX544) */
const char *Cvar_OwnString(const char *n) { return Cvar_ServerWrote(n) ? Cvar_ServerReplaced(n) : Cvar_VariableString(n); }
const char *Cvar_AfterLoan(const char *n, int *whose, cvar_own_t *own) { if (whose) { *whose = Cvar_ServerWrote(n); } if (own) { *own = Cvar_OwnUnder(n); } return strcmp(n, "sensitivity") ? Cvar_VariableString(n) : va("%g", speed); }
void Cvar_NumberText(char *t, int n, float v) { snprintf(t, n, "%g", v); }
void Cvar_PutBackAfterLoan(const char *n, const char *v, int whose, const cvar_own_t *own) { Cvar_PutBackWhole(n, v, whose, own); }
cvar_t *Cvar_SetByNobody(const char *n, const char *v) { (void)n; (void)v; effects++; return &cvar; }
static int video_shown;
static qboolean video_opens;	/* the real one behind the main menu too (menuchoices.h) */
void M_Menu_Video_f(void) { video_shown++; if (video_opens) { Video_Open(); } }
/* a struct, which a stub that gives 0 would leave unset: no mod is there */
strlist_t FS_ListMods(void) { effects++; return (strlist_t){0}; }
static qboolean mod_foreign;	/* the real rule is tests/unit/test_filesystem.c's (FIX542) */
qboolean FS_ModNeedsLibrary(const char *n) { (void)n; return mod_foreign; }
static int unpaused; /* how often the game was let run again */
cvar_t *
Cvar_Set(const char *n, const char *v)
{
	effects++;
	unpaused += !strcmp(n, "paused") && !strcmp(v, "0");
	/* the graphics presets' save, in its place: it is no write of an item, which video_set counts */
	for (int i = 0; i < num_video_set; i++)
	{
		if (!strcmp(n, VIDGFX_SAVED_CVAR) && !strcmp(n, video_set[i].name))
		{
			snprintf(video_set[i].value, sizeof(video_set[0].value), "%s", v);
		}
	}
	return &cvar;
}
void Cbuf_AddText(const char *t) { effects++; snprintf(command, sizeof(command), "%s", t); }
static qboolean cbuf_full;	/* the real rule is tests/unit/test_menu_saved.c's (FIX526, TASK384) */
qboolean Cbuf_Fits(size_t n) { (void)n; return !cbuf_full; }
void Cbuf_InsertText(char *t) { effects++; snprintf(command, sizeof(command), "%s", t); }
/* sv_save.c's; the slot's name is what counts */
void SV_DeleteSave(const char *slot) { snprintf(removed, sizeof(removed), "gd/save/%s/", slot); }
static qboolean fake_named; /* the comment is the name of the slot it is read from */
/* sv_save.c's, whose marks tests/unit/test_sv_levelname.c holds */
savestate_t
SV_SaveSlotState(const char *slot, char comment[SAVE_COMMENT_CHARS])
{
	effects++;
	snprintf(comment, SAVE_COMMENT_CHARS, "%s", (fake_state == SAVE_EMPTY) ? "<empty>" :
		(fake_state == SAVE_DAMAGED) ? "<damaged>" : fake_named ? slot : fake_comment);
	return fake_state;
}
static qboolean yq2_there;	/* asked for with no buffer, which only looks */
int FS_LoadFile(const char *n, void **b) { if (!b) return (yq2_there && !strcmp(n, "yq2.cfg")) ? 1 : -1; *b = NULL; effects++; return -1; }
strlist_t FS_ListFiles2(const char *n, unsigned m, unsigned c) { (void)n; (void)m; (void)c; effects++; return (strlist_t){0}; }
void StrList_Init(strlist_t *l, int c) { (void)c; memset(l, 0, sizeof(*l)); }
int Com_ServerState(void) { return 1; }
static const char *gamedir = "gd";
const char *FS_Gamedir(void) { return gamedir; }

/* TASK337 slice 3: keybind.c and keypreset.c are the real ones; the zone is counted, the options page has its cvars */
cvar_t *cl_run = &cvar, *crosshair = &cvar, *freelook = &cvar, *lookstrafe = &cvar, *m_pitch = &cvar;
static qboolean as_server;
qboolean Cbuf_ExecutingServerText(void) { return as_server; }
qboolean Cbuf_ExecutingLineForServer(void) { return false; }
/* cmdparser.c's, which tests/unit/test_menu_saved.c has: what the player does is in no line, and the line goes on after it */
cbufline_t Cbuf_BeginKey(void) { const cbufline_t line = { as_server, 0 }; as_server = false; return line; }
void Cbuf_EndKey(cbufline_t line) { as_server = line.source; }
/* what waits is tests/unit/test_menu_slots.c's (FIX517) */
cbufline_t Cbuf_BeginSlots(void) { return (cbufline_t){ as_server, 0 }; }
static qboolean input_closed;	/* a pin run, which drops every press */
qboolean IN_InputOpen(void) { return !input_closed; }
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
static int bottom_black;	/* the empty bar where a help line would be */
/* the rectangles filled and the pictures drawn since the test emptied them, and how often the screen was dimmed (menupreview.h) */
static struct { menurect_t r; int c, letters; } filled[64];
static menurect_t pics[64];
static int nfilled, npics, dimmed;
static char drawn[4096];	/* the letters themselves, since the test emptied it */
void
Draw_Fill(int x, int y, int w, int h, int c)
{
	bottom_black += !c && y + h == viddef.height && w == viddef.width;
	if (nfilled < 64)
	{
		filled[nfilled].r = (menurect_t){ x, y, w, h };
		filled[nfilled].letters = (int)strlen(drawn);
		filled[nfilled++].c = c;
	}
}
void Draw_FadeScreen(void) { dimmed++; }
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

/* the names of a controller's buttons, cut out of cl_keyboard.c (FIX513), and which was asked for behind their end */
#include "menukey_names.inc"
static int no_name;

/* the two longest names of cl_keyboard.c's keynames, for two keys of one action */
char *
Key_KeynumToString(int k)
{
	if (k >= K_JOY_FIRST_BTN)
	{
		no_name = (k - K_JOY_FIRST_BTN < (int)ARRLEN(gamepadbtns)) ? no_name : k;
		return no_name ? "behind the end" : gamepadbtns[k - K_JOY_FIRST_BTN];
	}

	return (k == 'a') ? "SC_THOUSANDSSEPARATOR" : (k == 'b') ? "SC_DECIMALSEPARATOR" : (k == K_MOUSE1) ? "MOUSE1" :
		(k == 'w') ? "w" : (k == K_UPARROW) ? "UPARROW" : "key";
}
const char *Key_KeynumToString_Joy(int k) { return (k == K_BTN_SOUTH) ? "A" : "pad"; }

/* cmdparser.c's rule, which tests/unit/test_cmd_playeronly.c holds */
size_t Cmd_NameSpan(const char *n) { return strcspn(n, ";\"\n"); }
/* the engine's rule: a blank is a byte that is no more than one with a signed char */
qboolean
Cmd_NameIsWord(const char *n)
{
	while ((signed char)*n > ' ' && !strchr("$;\"", *n))
	{
		n++;
	}
	return !*n;
}

/* TASK332: the optimizer's run as optimize.c says, and its screen's openings */
static int opt_running, opt_menu_running, optres_shown;
int Optimize_Running(void) { return opt_running; }
int Optimize_MenuRunning(void) { return opt_menu_running; }
void M_Menu_OptimizeResult_f(void) { optres_shown++; }
static int opt_speed_on;   /* TASK374: optimize speed is on; the main menu's opening stops it */
int
Optimize_StopSpeed(void)
{
	const int on = opt_speed_on;

	opt_speed_on = 0;
	return on;
}

/* TASK331 slice B: the run as cl_upscale_cmd.c says it */
static int up_running, up_cancels, up_ended, up_frommenu;
static const char *up_last = "";	/* what the menu's line came to */
static upscale_plan_t up_plan;
const char *CL_UpscaleBackendName(int b) { return (b == UPSCALE_SCALE2X) ? "scale2x" : (b == UPSCALE_METALFX) ? "metalfx" : "vt"; }
void CL_UpscalePlan(int f, int force, upscale_plan_t *p) { (void)f; (void)force; *p = up_plan; }
int CL_UpscaleProgress(char *o, size_t n) { snprintf(o, n, "%s", up_running ? "upscaling textures: 1 of 5 (20%)\n" : ""); return up_running; }
void CL_UpscaleCancel_f(void) { up_cancels++; up_running = 0; }
int CL_UpscaleRunning(void) { return up_running; }
int CL_UpscaleAnyCopy(void) { return 0; }
const char *CL_MD5AutoText(qboolean there) { (void)there; return NULL; }
int CL_UpscaleLast(char *o, size_t n) { (void)o; (void)n; return 0; }
static int up_metalfx;	/* this Mac has the scaler */
int CL_UpscaleMetalFXAvailable(char *r, size_t n) { (void)r; (void)n; return up_metalfx; }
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

	if (npics < 64)
	{
		pics[npics++] = (menurect_t){ x, y, (int)(150 * s), (int)(32 * s) };
	}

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
	/* TASK374: during optimize speed the menu key stops it, and opens nothing itself */
	M_ForceMenuOff();
	opt_speed_on = 1;
	M_Menu_Main_f();
	CHECK(!opt_speed_on && M_GetActiveMenu() == NULL);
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

/* TASK387: the page "Textures and models" by the player's way, over the video menu and the page of the presets' actions;
   whether it is the one on top */
static int ItemNamed(const char *name);
static void OpenTexturesPage(void);

static qboolean
OnTextures(void)
{
	const menuframework_s *m = M_GetActiveMenu();

	return m && m->title && !strcmp(m->title, "Textures and models");
}

/* TASK331 slice B: the confirm page, the progress page and the greyed start items */
static void
test_upscale_pages(void)
{
	const char *busy = "a run is on";
	menuframework_s *tex;

	/* more needed than is free: Start is greyed with the reason and does nothing */
	up_plan = (upscale_plan_t){ 7, 3ull << 30, 1ull << 30, 1 };
	up_running = up_cancels = up_ended = up_frommenu = 0;
	OpenTexturesPage();
	CHECK(OnTextures());
	tex = M_GetActiveMenu();
	tex->cursor = ItemNamed("scale2x");
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_upscale_confirm_menu);
	CHECK(strstr(s_upscale_confirm_text, "7 files to make, 2x with scale2x\nabout 3072 MB needed, 1024 MB free\n") == s_upscale_confirm_text);
	CHECK(strstr(s_upscale_confirm_text, "can take minutes") != NULL);
	CHECK(s_upscale_start_action.generic.flags & QMF_GRAYED);
	CHECK(!strcmp(s_upscale_start_action.generic.statusbar, "needs 3072 MB, 1024 MB are free"));
	command[0] = '\0';
	s_upscale_confirm_menu.cursor = 0;
	M_Keydown(K_ENTER);
	CHECK(!command[0] && M_GetActiveMenu() == &s_upscale_confirm_menu);
	M_Keydown(K_ESCAPE);
	CHECK(OnTextures());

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
	CHECK(up_cancels == 1 && OnTextures());
	CHECK(!M_UpscalePageShown());

	/* a line that never started a run (a refusal): the page shows the refusal */
	tex->cursor = ItemNamed("scale2x");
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
	CHECK(OnTextures());

	/* a run under way (from the console too): the start items are greyed with the reason */
	up_running = 1;
	tex->draw(tex);
	CHECK((s_upscale_scale2x_action.generic.flags & QMF_GRAYED) && !strcmp(s_upscale_scale2x_action.generic.statusbar, busy));
	CHECK((s_upscale_metalfx_action.generic.flags & QMF_GRAYED) && !strcmp(s_upscale_metalfx_action.generic.statusbar, busy));
	CHECK((s_upscale_vt_action.generic.flags & QMF_GRAYED) && !strcmp(s_upscale_vt_action.generic.statusbar, busy));
	command[0] = '\0';
	tex->cursor = ItemNamed("scale2x");
	M_Keydown(K_ENTER);
	CHECK(OnTextures());
	up_running = 0;
	tex->draw(tex);
	CHECK(!(s_upscale_scale2x_action.generic.flags & QMF_GRAYED));
	M_ForceMenuOff();
}

/* TASK331 slice C: while the model downloads, the upscale page draws its line, clear of the rest */
static void
test_upscale_fetch_line(void)
{
	const char *want = "fetching the model: 42%";
	const char *line;
	menuframework_s *tex;
	int i, at, top, bottom, astray = 0;

	up_running = 0;
	OpenTexturesPage();
	tex = M_GetActiveMenu();
	vt_fetch = UPSCALE_VT_FETCH_RUNNING;
	vt_percent = 42;
	drawn[0] = '\0';
	tex->draw(tex);
	line = strstr(drawn, want);
	CHECK(line != NULL);

	/* each letter below the last item's, above the status bar, and on no item */
	top = (tex->y + ((menucommon_s *)tex->items[tex->nitems - 1])->y + 8) * SCALE;
	bottom = viddef.height - 8 * SCALE;
	for (at = line ? (int)(line - drawn) : 0, i = at; line && (i < at + (int)strlen(want)); i++)
	{
		astray += (drawn_y[i] < top) || (drawn_y[i] + 8 * SCALE > bottom) ||
			(Menu_HitTest(tex, drawn_x[i] + 4 * SCALE, drawn_y[i] + 4 * SCALE, SCALE) >= 0);
	}
	CHECK(line && !astray);

	/* no download running: no line */
	vt_fetch = UPSCALE_VT_FETCH_IDLE;
	drawn[0] = '\0';
	tex->draw(tex);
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
 * A turn of the device (or a fold, a vid_restart at another size, a new
 * r_menuscale) with a menu open, FIX207: the menu is drawn as if it had been
 * opened at the new size, and the player keeps what was chosen and typed.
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
	menuscale.value = s->scale;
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
	k->m.x = k->m.y = k->m.titlegap = k->m.placed_width = k->m.placed_height = 0;
	memset(&k->m.placed_frame, 0, sizeof(k->m.placed_frame));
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

	/* a wait for a key ended with that (FIX524): it begins again, on the page as it is now */
	if (kept.state[1])
	{
		CHECK(!menukeyitem_bind);
		M_Keydown(K_ENTER);
	}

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
static void
OpenUpscale(void)
{
	num_video_set = 0;	/* the values that the page changed when it was open before */
	OpenTexturesPage();
}
static void OpenUpscaleConfirm(void) { OpenUpscale(); UpscaleRun(UPSCALE_SCALE2X); }
static void OpenUpscaleProgress(void) { OpenUpscaleConfirm(); UpscaleStartFunc(NULL); }

/* the presets of the controls menu, and the list of one (TASK337) */
static void
OpenKeyPresets(void)
{
	M_Menu_Options_f();
	MouseKeysFunc(NULL);
}

static void
OpenKeyPresetConfirm(void)
{
	OpenKeyPresets();
	KeyPresetChooseFunc(&s_keypresets_actions[0]);
}

static void OpenQuestion(void);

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
	Cmd_AddCommand("menu_ (key presets)", OpenKeyPresets);
	Cmd_AddCommand("menu_ (key presets, confirm)", OpenKeyPresetConfirm);
	Cmd_AddCommand("menu_ (video, question)", OpenQuestion);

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
	menuscale.value = SCALE;
	cls.realtime = 5000;
	menukeyitem_bind = false;
	video_real = false;
	num_video_set = 0;
}

static void OpenVideoPage(const char *const *way);

static void
OpenOptimizer(void)
{
	OpenVideoPage((const char *const[]){ "advanced...", "optimizer...", NULL });
}

/*
 * FIX458: where the menus with a layout function of their own stand on an
 * iPhone 17 in landscape. Opening one and following a turn share that
 * function, so the test above compares it with itself; these numbers are the
 * code's from before there was one, but for the pages that TASK384 gave a
 * title or moved to the middle of the columns, and those to which TASK386,
 * TASK388 and TASK391 gave other rows. A row: the function, what opens the menu, the menu's place, then
 * its items' places in their order.
 */
static const struct { const char *layout; void (*open)(void); const char *places; } stands[] = {
	{"MainMenu_Layout", M_Menu_Main_f,
		"0,60: 30,81 30,118 335,91 335,131 335,171 335,211 335,251"},
	{"Multiplayer_Layout", M_Menu_Multiplayer_f,
		"933,171: 0,0 0,10 0,20 0,30"},
	{"Menu_LayoutColumns", M_Menu_DownloadOptions_f,
		"1101,171: 0,0 0,20 0,30 0,40 0,50"},
	{"Stick_Layout", M_Menu_Stick_f,
		"1101,108: 0,0 0,10 0,20 0,30 0,40 144,60 0,72 0,82 0,92 144,112 0,124 0,134 0,144 144,164 0,176"},
	{"Gyro_Layout", M_Menu_Gyro_f,
		"1101,108: 0,0 0,10 0,20 0,40 0,50 0,70 0,80 0,100 0,110 0,120 0,130 324,150 240,160 0,175"},
	{"KeyPresetConfirm_Layout", OpenKeyPresetConfirm,
		"1125,326: 0,0 0,10 0,20 0,30"},
	{"Options_Layout", M_Menu_Options_f,
		"1101,125: 0,0 0,10 0,20 0,40 0,50 0,60 0,80 0,90 0,110 0,120"},
	{"LoadGame_Layout", M_Menu_LoadGame_f,
		"765,133: 0,0 0,20 0,30 0,40 0,50 0,60 0,70 0,80 0,90 0,100 0,110 0,120 0,130 0,140 0,150"},
	{"SaveGame_Layout", M_Menu_SaveGame_f,
		"765,133: 0,0 0,20 0,30 0,40 0,50 0,60 0,70 0,80 0,90 0,100 0,110 0,120 0,130 0,140 0,150"},
	{"JoinServer_Layout", M_Menu_JoinServer_f,
		"765,131: 0,0 240,30 0,10 0,40 0,50 0,60 0,70 0,80 0,90 0,100 0,110"},
	{"StartServer_Layout", M_Menu_StartServer_f,
		"1125,112: 0,18 0,38 0,56 0,74 0,92 0,110 48,128 48,148"},
	{"AddressBook_Layout", M_Menu_AddressBook_f,
		"699,133: 0,0 0,18 0,36 0,54 0,72 0,90 0,108 0,126 0,144"},
	{"PlayerConfig_Layout", M_Menu_PlayerConfig_f,
		"840,94: 0,0 240,119 -24,60 -168,70 -48,84 -168,94 96,108 -168,118 168,156 -168,166 -72,186"},
	{"AskLayout", OpenQuestion,
		"957,206: 0,0 0,10"},
	{"Menu_LayoutLeft", OpenOptimizer,
		"468,113: 0,10 0,20 0,30 0,40 0,50 0,60 0,80 0,96 0,116 0,126 0,146 0,156"},
};

/* after the test above, which has filled the lists that these menus read */
static void
test_places_of_the_items(void)
{
	char rows[1024] = " ";

	for (size_t i = 0; i < ARRLEN(stands); i++)
	{
		static places_t drawing;
		char got[512];
		const menuframework_s *m = OpenAt(&turns[0][1], stands[i].open, &drawing);
		int n = snprintf(got, sizeof(got), "%d,%d:", m->x, m->y);

		for (int k = 0; k < m->nitems; k++)
		{
			const menucommon_s *c = m->items[k];

			n += snprintf(got + n, sizeof(got) - n, " %d,%d", c->x, c->y);
		}

		CHECK(!strcmp(got, stands[i].places));

		if (strcmp(got, stands[i].places))
		{
			printf("  %s: \"%s\"\n", stands[i].layout, got);
		}

		snprintf(rows + strlen(rows), sizeof(rows) - strlen(rows), "%s ", stands[i].layout);
		M_ForceMenuOff();
	}

	/* LAYOUTS: the layout functions that the menu code sets, from the source (the script), each with its row here */
	if (strcmp(rows, " " LAYOUTS " "))
	{
		printf("  layout functions: %s\n  rows:            %s\n", LAYOUTS, rows);
	}

	CHECK(!strcmp(rows, " " LAYOUTS " "));
	video_real = false;
	num_video_set = 0;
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
	menuscale.value = SCALE;
}

/* TASK337 slice 3: the presets pages, driven as a player drives them */
/* the rows of Mouse and keys: a layout's, and the undo (TASK384) */
#define KP_PAGE(preset) (4 + (preset))
#define KP_UNDO 7

/* a frame, which places the page again when the screen has turned */
static const char *
kp_draw(void)
{
	drawn[0] = '\0';
	M_Draw();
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

	for (i = 0; s_options_menu.items[i] != &s_options_sensitivity_slider; i++)
	{
	}

	s_options_menu.cursor = 0;	/* another row: a press gets there by its place alone */
	kp_choose(i, kp_how);
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu && s_mousekeys_menu.nitems == 8);
	kp_choose(KP_PAGE(preset), kp_how);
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

	/* Mouse and keys and each layout open by Enter, by the controller's A and by a pointer press */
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
	CHECK(strstr(drawn, ": now unbound, then ") && strstr(drawn, "changes 1 to "));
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
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu && kp_on_screen());
	M_Keydown(K_ESCAPE);
	CHECK(M_GetActiveMenu() == &s_options_menu);
	viddef.height = height;
	viddef.width = width;

	/* going back wrote nothing and left nothing to undo: greyed, with the reason */
	CHECK(!Key_PlayerBinding('w')[0] && !strcmp(Key_PlayerBinding(K_UPARROW), "+forward"));
	kp_open(KEYPRESET_WASD);
	kp_choose(3, 0);
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu && !Key_PlayerBinding('w')[0]);
	kp_draw();
	CHECK(s_keypresets_undo_action.generic.flags & QMF_GRAYED);
	CHECK(!strcmp(s_keypresets_undo_action.generic.statusbar, "no layout to undo"));
	kp_choose(KP_UNDO, 0);
	CHECK(!Key_PlayerBinding('w')[0]);

	/* apply writes the bindings and config.cfg's lines, and keeps what no table names */
	kp_choose(KP_PAGE(KEYPRESET_WASD), 0);
	kp_choose(2, 2);
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu);
	CHECK(!strcmp(Key_PlayerBinding('w'), "+forward") && !Key_PlayerBinding(K_UPARROW)[0]);
	CHECK(strstr(kp_config(), "bind w \"+forward\"\n") && !strstr(kp_config(), "bind UPARROW"));
	CHECK(!strcmp(Key_PlayerBinding('p'), "say hi"));

	/* the same preset again: nothing to change, said so, and nothing to confirm */
	kp_choose(KP_PAGE(KEYPRESET_WASD), 0);
	CHECK(strstr(kp_draw(), "no change to make") && (s_keypreset_apply_action.generic.flags & QMF_GRAYED));
	kp_choose(2, 0);
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu);
	M_Keydown(K_ESCAPE);

	/* undo puts the keys back, once */
	kp_draw();
	CHECK(!(s_keypresets_undo_action.generic.flags & QMF_GRAYED));
	kp_choose(KP_UNDO, 1);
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
	kp_choose(KP_PAGE(KEYPRESET_WASD), 0);	/* a list is open too */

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
		kp_choose(KP_UNDO, 0);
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

		kp_choose(apply ? 2 : KP_PAGE(KEYPRESET_WASD), 0);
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
	kp_choose(KP_PAGE(KEYPRESET_CLASSIC), 0);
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
		kp_served(KP_PAGE(preset));
		CHECK(M_GetActiveMenu() == &s_mousekeys_menu && s_mousekeys_menu.cursor == KP_PAGE(preset));
		CHECK(zone_bytes == bytes && !s_keypreset_shown.num && s_keypreset_undo.applied);
		M_Keydown(K_ENTER);
		CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && s_keypreset_shown.preset == preset);
		M_Keydown(K_ESCAPE);
	}

	kp_choose(KP_PAGE(KEYPRESET_WASD), 0);
	list = s_keypreset_shown.changes;
	num = s_keypreset_shown.num;
	kp_served(2);	/* "apply" */
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && s_keypreset_confirm_menu.cursor == 2);
	CHECK(s_keypreset_shown.changes == list && s_keypreset_shown.num == num && !s_keypreset_note);
	CHECK(kp_says("WASD and mouse: ") && !kp_says("no change to make"));
	CHECK(s_keypreset_undo.preset == KEYPRESET_CLASSIC && !Key_PlayerBinding('w')[0]);
	M_Keydown(K_ENTER);
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu && !strcmp(Key_PlayerBinding('w'), "+forward"));

	/* "undo", after a server's "game" line: nothing is drawn before the press */
	gamedir = "another";
	kp_served(KP_UNDO);
	CHECK(s_keypreset_undo.applied && s_mousekeys_menu.cursor == KP_UNDO);
	CHECK(!(s_keypresets_undo_action.generic.flags & QMF_GRAYED));
	CHECK(!strcmp(Key_PlayerBinding('w'), "+forward"));
	gamedir = "gd";
	M_Keydown(K_ENTER);
	CHECK(!s_keypreset_undo.applied && !Key_PlayerBinding('w')[0]);

	M_ForceMenuOff();
	Key_FreeBindings();
	CHECK(zone_bytes == 0 && zone_blocks == 0);
}

/* FIX467: "mouse speed..." opens its page on the first row, wherever the page was left */
static void
test_keypreset_first_row(void)
{
	int left, i;

	Key_FreeBindings();

	for (left = 1; left < 8; left++)
	{
		M_ForceMenuOff();
		M_Menu_Options_f();

		for (i = 0; s_options_menu.items[i] != &s_options_sensitivity_slider; i++)
		{
		}

		kp_choose(i, 0);

		/* back from a preset's list, the page stays on that preset */
		kp_choose(KP_PAGE(KEYPRESET_CLASSIC), 0);
		M_Keydown(K_ESCAPE);
		CHECK(s_mousekeys_menu.cursor == KP_PAGE(KEYPRESET_CLASSIC));

		/* left on a later row; then another page of the controls menu */
		s_mousekeys_menu.cursor = left;
		M_Keydown(K_ESCAPE);

		for (i = 0; s_options_menu.items[i] != &s_options_keys_action; i++)
		{
		}

		kp_choose(i, 0);
		M_Keydown(K_ESCAPE);

		for (i = 0; s_options_menu.items[i] != &s_options_sensitivity_slider; i++)
		{
		}

		kp_choose(i, 0);
		CHECK(M_GetActiveMenu() == &s_mousekeys_menu && s_mousekeys_menu.cursor == 0);

		/* and after every menu closed at once: a map change, a disconnect */
		s_mousekeys_menu.cursor = left;
		M_ForceMenuOff();
		M_Menu_Options_f();
		kp_choose(i, 0);
		CHECK(M_GetActiveMenu() == &s_mousekeys_menu && s_mousekeys_menu.cursor == 0);
	}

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

	/* FIX542: with a library for another system only, "apply" sends nothing and the page stays with the reason */
	for (int i = 0; i < 2; i++)
	{
		snprintf(entry, sizeof(entry), "rogue");
		modnames.num = 1;
		mod_foreign = i;
		command[0] = '\0';
		s_mods_list.curvalue = 0;
		M_Menu_Mods_f();
		CHECK(!strcmp(mods_statusbar, i ? "needs a game library this download lacks" : "Quake II Mission Pack: Ground Zero"));
		CHECK(!(s_mods_apply_action.generic.flags & QMF_GRAYED) == !i);
		ModsApplyActionFunc(NULL);
		CHECK(!strcmp(command, i ? "" : "game rogue\n") && (M_GetActiveMenu() == &s_mods_menu) == i);
		M_ForceMenuOff();
	}

	mod_foreign = false;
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
static qboolean no_touch_controls;	/* a platform that draws none */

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

static float touch_size = 1;	/* "touch size", in_touch_scale */
static qboolean touch_swapped;	/* "left-handed", in_touch_swap */
static qboolean touch_hidden;	/* the pad is not drawn, as with a hardware keyboard and in_touch 0 (Touch_Shown) */

/* as IN_TouchShown and IN_TouchSync */
static void
TouchSync(void)
{
	Touch_SetShown(&touch, !touch_hidden);
	Touch_SetLayout(&touch, GlassSafe(), touch_size, touch_swapped);
	Touch_SetMode(&touch, cls.key_dest != key_game);
	Touch_SetPage(&touch, M_PageNumber());
}

/* as sdl3.c, whose controls are attached once a test has a window */
const touch_t *
IN_TouchState(qboolean now)
{
	if (now && glass && !no_touch_controls)
	{
		TouchSync();
	}

	return &touch;
}

/* as sdl3.c: the controls that are drawn, in the menu's pixels; none until a test has a window */
int
IN_TouchOverlay(touch_draw_t *list, int max, float *pixels_per_point)
{
	int i, n;

	if (!glass)
	{
		return 0;
	}

	TouchSync();
	n = Touch_Drawables(&touch, list, max);

	for (i = 0; i < n; i++)
	{
		list[i].r = Touch_ToViddef(list[i].r, GlassSafe(), glass->density, (int)(glass->w * glass->density),
			(int)(glass->h * glass->density), viddef.width, viddef.height);
	}

	*pixels_per_point = 1.0f;
	return n;
}

/* letters of the page on top that lie under a drawn control, its outline too (SCR_DrawTouch draws one 2 pixels
   outside), or off the screen */
static int
kp_under_controls(void)
{
	touch_draw_t list[TOUCH_MAX_DRAW];
	const float s = SCR_GetMenuScale();
	float ppp;
	int i, c, n, bad = 0;

	kp_draw();
	CHECK(strstr(drawn, "changes ") != NULL);	/* the list is there: an empty page has no letter anywhere */
	n = IN_TouchOverlay(list, TOUCH_MAX_DRAW, &ppp);
	CHECK(n == 7);	/* a menu's: the d-pad, OK, Back and "Con" */

	for (i = 0; drawn[i]; i++)
	{
		bad += (drawn[i] != ' ') && (drawn_y[i] + 8 * s > viddef.height);

		for (c = 0; c < n; c++)
		{
			const touch_rect_t *r = &list[c].r;

			bad += (drawn[i] != ' ') && (drawn_x[i] < r->x + r->w + 2) && (drawn_x[i] + 8 * s > r->x - 2) &&
				(drawn_y[i] < r->y + r->h + 2) && (drawn_y[i] + 8 * s > r->y - 2);
		}
	}

	return bad;
}

/* FIX467: no letter of a preset's confirm page lies under a control that the touch layer draws */
static void
test_keypreset_under_controls(void)
{
	/* beside the windows of the taps' tests */
	static const glass_t more[] = {
		{ "iPhone SE, portrait", 375, 667, 2, 0, 20, 0, 0 },
		{ "iPhone SE, landscape", 667, 375, 2, 0, 0, 0, 0 },
		{ "iPhone 13 mini, portrait", 375, 812, 3, 0, 50, 0, 34 },
		{ "iPhone 13 mini, landscape", 812, 375, 3, 50, 0, 50, 21 },
		{ "iPhone Duo outer, portrait", 466, 678, 3, 3, 3, 84, 34 },
		{ "iPhone Duo outer, landscape", 678, 466, 3, 84, 0, 0, 34 },
		{ "iPhone Duo inner, portrait", 669, 951, 3, 0, 47, 0, 20 },
		{ "iPhone Duo inner, landscape", 951, 669, 3, 47, 0, 32, 20 }
	};
	const int height = viddef.height, width = viddef.width;
	const float menu = menuscale.value;

	for (int g = 0; g < NGLASSES + (int)ARRLEN(more); g++)
	{
		const glass_t *w = (g < NGLASSES) ? &glasses[g] : &more[g - NGLASSES];

		for (int preset = KEYPRESET_WASD; preset <= KEYPRESET_PAD; preset++)
		{
			int under = 0;

			Key_FreeBindings();
			Key_SetBinding(K_BTN_SOUTH, "+joyaltselector");	/* a third line above the list */
			OnGlass(w);
			menuscale.value = -1;	/* the window's own scale */
			kp_open(preset);

			/* every screenful, with the cursor on each item, for its status bar */
			for (int top = 0; top < s_keypreset_shown.num; top++)
			{
				s_keypreset_top = top;

				for (int item = 0; item < s_keypreset_confirm_menu.nitems; item++)
				{
					s_keypreset_confirm_menu.cursor = item;
					under += kp_under_controls();
				}
			}

			CHECK(s_keypreset_shown.num && !under);

			if (under)
			{
				printf("  %s, preset %d: %d letters under a control\n", w->name, preset, under);
			}

			M_ForceMenuOff();
		}
	}

	/* no touch controls, as on a Mac: the title is where the first line was, and the items are drawn after the text */
	glass = NULL;
	viddef.height = height;
	viddef.width = width;
	menuscale.value = menu;
	Key_FreeBindings();
	kp_open(KEYPRESET_WASD);
	kp_draw();
	CHECK(drawn_y[0] == 28 * SCALE && s_keypreset_confirm_menu.y - Menu_TitleGap(&s_keypreset_confirm_menu) == 16);
	M_ForceMenuOff();
	Key_FreeBindings();
	CHECK(zone_bytes == 0 && zone_blocks == 0);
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

/* In the middle of a control, before the next frame. */
static void
FingerDownOnNow(int id, int zone)
{
	touch_rect_t r;

	TouchSync();
	r = touch.layout.zone[zone];
	Touch_Down(&touch, id, r.x + r.w / 2, r.y + r.h / 2);
}

/* The same after such a frame too: before it nothing would be a tap, whatever is under the finger. */
static void
FingerDownOn(int id, int zone)
{
	M_Draw();
	FingerDownOnNow(id, zone);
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

/* FIX505: a box is gone by its time, and so is the quarter of a second after the first frame without it, which counts
   from the next turn (FIX523) */
static void
BoxIsLongGone(void)
{
	cls.realtime += 2001;
	M_Draw();
	cls.realtime += 16;
	M_Draw();
	cls.realtime += 251;
	CHECK(!Menu_PopupActive(&m_popup));
}

/* where item i is drawn: the middle of a picture, the last letter of a name, the first one of a value or a field */
static void
ItemAt(const menuframework_s *m, int i, float *x, float *y)
{
	const float scale = SCR_GetMenuScale();
	const menucommon_s *c = m->items[i];

	if (c->type == MTYPE_BITMAP)
	{
		*x = (c->x + ((const menubitmap_s *)c)->width / 2) * scale;
		*y = (c->y + ((const menubitmap_s *)c)->height / 2) * scale;
		return;
	}

	*x = m->x + c->x + ((c->name && !(c->flags & QMF_LEFT_JUSTIFY)) ? LCOLUMN_OFFSET : RCOLUMN_OFFSET) * scale + 4 * scale;
	*y = (m->y + c->y + 4) * scale;
}

/* ---- FIX467: visionOS, where a pinch is the left button at the place that was looked at ---- */

/* what sdl3.c's IN_MenuPointer asks of SDL and of the touch layer; the function itself is cut out of sdl3.c by
   tests/check-video-menu.sh, as its visionOS build compiles it */
typedef struct SDL_Window SDL_Window;
typedef struct { unsigned windowID, which; int down; float x, y; } SDL_MouseButtonEvent;
#define SDL_TOUCH_MOUSEID ((unsigned)-1)

static SDL_Window *SDL_GetWindowFromID(unsigned id) { return NULL; }
static int SDL_GetWindowRelativeMouseMode(SDL_Window *win) { return 0; }
static float SDL_GetWindowPixelDensity(SDL_Window *win) { return glass->density; }

static int
SDL_GetWindowSizeInPixels(SDL_Window *win, int *w, int *h)
{
	*w = (int)(glass->w * glass->density);
	*h = (int)(glass->h * glass->density);
	return 1;
}

void
Com_DPrintf(const char *fmt, ...)
{
}

static int
IN_TouchSync(SDL_Window *win, int *w, int *h)
{
	TouchSync();
	return 1;
}

/* FIX513: the same of IN_GamepadConfirm_Changed, which makes Enter and Esc of a controller's two buttons: the controller
   in use, whether that is the touch pad, and what SDL says is printed on a controller's lower button */
enum { SDL_GAMEPAD_BUTTON_SOUTH };
enum { SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN, SDL_GAMEPAD_BUTTON_LABEL_A, SDL_GAMEPAD_BUTTON_LABEL_B, SDL_GAMEPAD_BUTTON_LABEL_X,
	SDL_GAMEPAD_BUTTON_LABEL_Y, SDL_GAMEPAD_BUTTON_LABEL_CROSS, SDL_GAMEPAD_BUTTON_LABEL_CIRCLE,
	SDL_GAMEPAD_BUTTON_LABEL_SQUARE, SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE, NLABELS };
static int controller_label, *controller = &controller_label;
qboolean touch_in_use;
static cvar_t confirm = { .name = "joy_confirm", .string = "" }, *joy_confirm = &confirm;

static int
SDL_GetGamepadButtonLabel(const int *label, int button)
{
	return *label;
}

#include "menukey_pointer.inc"

/* "joy_confirm" is written, with the touch pad in use or a controller whose lower button is named so */
static void
Confirm(int setting, qboolean by_touch, int label)
{
	confirm.value = setting;
	touch_in_use = by_touch;
	controller_label = label;
	IN_GamepadConfirm_Changed();
}

/* a pinch on item i of the menu on top, with the events of one pump: the place, then the key, down and up */
static void
Pinch(int i)
{
	SDL_MouseButtonEvent b = { 0, SDL_TOUCH_MOUSEID, 1, 0, 0 };
	float x, y;

	ItemAt(M_GetActiveMenu(), i, &x, &y);
	b.x = glass->left + x / glass->density;
	b.y = glass->top + y / glass->density;
	IN_MenuPointer(&b);
	M_Keydown(K_MOUSE1);
	b.down = 0;
	IN_MenuPointer(&b);
}

static void
test_pinch_unshown(void)
{
	/* made up: a window with no insets */
	static const glass_t window = { "visionOS", 1280, 720, 2, 0, 0, 0, 0 };
	const int height = viddef.height, width = viddef.width;
	int i;

	M_ForceMenuOff();
	Key_FreeBindings();
	Key_SetBinding(K_UPARROW, "+forward");
	OnGlass(&window);
	no_touch_controls = true;	/* as visionOS: only a pinch reads the window */
	M_Menu_Options_f();
	M_Draw();

	for (i = 0; s_options_menu.items[i] != &s_options_sensitivity_slider; i++)
	{
	}

	Pinch(i);	/* the first of all: the window's rectangle is news, the page is not */
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu);

	Pinch(KP_PAGE(KEYPRESET_WASD));	/* no frame has shown the presets */
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu);
	M_Draw();
	SCR_BeginLoadingPlaque();	/* nor through the loading picture (FIX505) */
	Pinch(KP_PAGE(KEYPRESET_WASD));
	SCR_EndLoadingPlaque();
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu);
	M_Draw();
	Pinch(KP_PAGE(KEYPRESET_WASD));
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu);

	Pinch(2);	/* "apply", on a list no frame has shown: nothing is written */
	CHECK(M_GetActiveMenu() == &s_keypreset_confirm_menu && !Key_PlayerBinding('w')[0]);
	M_Draw();
	Pinch(2);
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu && !strcmp(Key_PlayerBinding('w'), "+forward"));

	M_ForceMenuOff();
	M_PointerPos(false, 0, 0);
	no_touch_controls = false;
	glass = NULL;
	viddef.height = height;
	viddef.width = width;
	Key_FreeBindings();
	CHECK(zone_bytes == 0 && zone_blocks == 0);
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

		/* up to the console; three rows open a page (TASK384) */
		for (int i = 0; i < 9; i++)
		{
			static menuframework_s *const opens[9] = { [3] = &s_keys_menu, &s_mousekeys_menu, &s_joy_menu };

			M_Menu_Options_f();
			s_options_menu.cursor = i ? 0 : 5;
			CHECK(TapItem(&s_options_menu, i) && s_options_menu.cursor == i);
			CHECK(M_GetActiveMenu() == (opens[i] ? opens[i] : &s_options_menu));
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
	const int slider = 4, list = 6, plain = 0; /* "mouse speed...", "crosshair", "effects volume" */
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
	s_options_menu.cursor = 1;
	CHECK(TapItem(&s_options_menu, plain) && set_calls == 2 && s_options_menu.cursor == plain);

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
	OpenTexturesPage();

	menuframework_s *const m = M_GetActiveMenu();
	int greyed = 0;

	m->draw(m);

	for (int i = 0; i < m->nitems; i++)
	{
		if (((menucommon_s *)m->items[i])->flags & QMF_GRAYED)
		{
			greyed++;
			m->cursor = i ? 0 : 1;
			command[0] = '\0';
			CHECK(TapItem(m, i) && m->cursor == i);
			CHECK(M_GetActiveMenu() == m && !command[0]);
		}
	}

	CHECK(greyed >= 4);	/* what makes copies, and the import with no path */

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

	/* the game directory changes under a finger on an entry, or on the "yes", and a frame shows the other
	   saves before it lifts, or none does: it was for neither of them (FIX517) */
	for (int i = 0; i < 4; i++)
	{
		removed[0] = command[0] = '\0';
		s_loadgame_menu.cursor = 4;

		if (i & 1)
		{
			M_Keydown(K_DEL);
		}

		FingerDown(1, x, y);
		gamedir = "another";

		if (i & 2)
		{
			M_Draw();
			CHECK(!FingerUp(1));
		}
		else
		{
			FingerUp(1);
			M_Draw();
		}

		CHECK(!removed[0] && !command[0] && M_GetActiveMenu() == &s_loadgame_menu);
		CHECK(!menukeyitem_delete && s_loadgame_menu.statusbar == m_loadsave_statusbar);
		gamedir = "gd";
		M_Draw();
	}

	CHECK(TapItem(&s_loadgame_menu, 6) && !strncmp(command, "load save", 9));
	command[0] = '\0';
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
		BoxIsLongGone();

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
		BoxIsLongGone();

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
	M_Draw();
	BoxIsLongGone();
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
	BoxIsLongGone();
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

static void
OpenTexturesPage(void)
{
	const qboolean was = video_real;

	OpenVideoPage((const char *const[]){ "fine textures...", NULL });
	video_real = was;
}

static qboolean
Warned(int i)
{
	const menucommon_s *c = M_GetActiveMenu() ? M_GetActiveMenu()->items[i] : NULL;

	return c && c->statusbar && strstr(c->statusbar, VIDOPT_ARMED);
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

	VID_MenuRestarted();   /* the restarts that the tests before this one asked for: an item waits for one */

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
	BoxIsLongGone();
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

/* TASK388: "ray tracing..." by the keys, a gamepad, a finger and the mouse: a step on its value, and its page behind its
   name; and what a server's line does to a finger that is down on it, and to the question of "reset ray tracing" */
static void
test_ray_tracing_ways(void)
{
	const char *const none[] = { NULL };

	OnGlass(&glasses[0]);
	for (int way = 0; way < 4; way++)
	{
		menuframework_s *video;
		const menucommon_s *c;
		float x, y;

		M_ForceMenuOff();
		video_real = true;	/* the values that follow are held */
		num_video_set = 0;
		Cvar_SetValue("r_rt_available", 1);
		Cvar_SetValue("r_presentation", 0);
		for (int i = 0; i < VIDRT_SWITCHES; i++)
		{
			Cvar_SetValue(VidRules_RTControl(i)->cvar, 0);
		}
		VID_MenuRestarted();
		M_Menu_Main_f();
		OpenVideoPage(none);
		video = M_GetActiveMenu();
		M_Draw();
		c = video->items[ItemNamed("ray tracing...")];
		x = video->x + (c->x + 20) * SCALE;	/* on the value */
		y = (video->y + c->y + 4) * SCALE;
		restarts = 0;
		switch (way)
		{
			case 0: Slide("ray tracing...", K_RIGHTARROW); break;
			case 1: Slide("ray tracing...", K_DPAD_RIGHT); break;
			case 2: FingerDown(1, x, y); CHECK(FingerUp(1)); break;
			default: PressAt(x, y); break;
		}
		CHECK(Cvar_VariableValue("r_rt_sun") == 1 && Cvar_VariableValue("r_rt_gunshadow") == 0 && M_GetActiveMenu() == video);

		if (way == 2)
		{
			/* a server's line changes what the row holds under the finger: nothing is written when it lifts */
			FingerDown(1, x, y);
			Cvar_SetValue("r_rt_gunshadow", 1);
			M_Draw();
			CHECK(!FingerUp(1) && Cvar_VariableValue("r_presentation") == 0 && Cvar_VariableValue("r_rt_gunshadow") == 1);
			Cvar_SetValue("r_rt_gunshadow", 0);
			M_Draw();
		}

		x = video->x + (c->x - 20) * SCALE;	/* on the name */
		switch (way)
		{
			case 0: Slide("ray tracing...", K_ENTER); break;
			case 1: Slide("ray tracing...", K_BTN_SOUTH); break;
			case 2: FingerDown(1, x, y); CHECK(FingerUp(1)); break;
			default: PressAt(x, y); break;
		}
		CHECK(M_GetActiveMenu() != video && M_GetActiveMenu()->title && !strcmp(M_GetActiveMenu()->title, "Ray tracing: effects"));
		CHECK(Cvar_VariableValue("r_presentation") == 0 && restarts == 0);

		/* the reset, asked and answered the same way */
		for (int press = 0; press < 2; press++)
		{
			menuframework_s *const rt = M_GetActiveMenu();
			const char *const name = press ? "yes, reset it" : "reset ray tracing";
			const int row = ItemNamed(name);

			M_Draw();
			ItemAt(rt, row, &x, &y);
			if (way == 2 && press)
			{
				/* down before the question was there, or with a server's line under it: no answer */
				FingerDown(1, x, y);
				Cvar_SetValue("r_rt_gunshadow", 1);
				M_Draw();
				CHECK(!FingerUp(1) && Cvar_VariableValue("r_rt_sun") == 1);
				M_Draw();
			}
			switch (way)
			{
				case 0: Slide(name, K_ENTER); break;
				case 1: Slide(name, K_BTN_SOUTH); break;
				case 2: FingerDown(1, x, y); CHECK(FingerUp(1)); break;
				default: PressAt(x, y); break;
			}
			CHECK((Cvar_VariableValue("r_rt_sun") != 0) == !press);
			M_Draw();
		}
	}
	M_ForceMenuOff();
	num_video_set = 0;
	VID_MenuRestarted();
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
		Slide("advanced...", K_ENTER);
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
		/* an older build's Enhanced: a switch of its page writes it as the switches that it is, and the light of 1997 */
		Cvar_SetValue("r_presentation", 1);
		VID_MenuRestarted();
		num_video_set = 0;
		Slide("sun", K_LEFTARROW);
		CHECK(num_video_set == 6 && Cvar_VariableValue("r_presentation") == 0 && restarts == 0 && M_GetActiveMenu() == rt);
		LeaveBy(way);
		CHECK(restarts == 1);
		CHECK(M_GetActiveMenu() == ((way == BY_FORCE) ? NULL : (way == BY_MAIN) ? &s_main : video));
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
			CHECK(num_video_set == 0 && Cvar_VariableValue("r_presentation") != 0);
			if (page)
			{
				Slide("MetalFX...", K_ENTER);
				CHECK(restarts == 1 && Cvar_VariableValue("r_presentation") == 0);
			}
			LeaveBy(way);
			CHECK(restarts == 1 && Cvar_VariableValue("r_presentation") == 0);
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
 * FIX504: with menu.c's own keys, what selects on a keyboard, a gamepad and a
 * mouse with no place writes nothing on a list or a slider, and closes a
 * message box there as on any item. videomenu_test.c presses every item.
 */
static void
test_video_select_moves_nothing(void)
{
	static const int keys[] = { K_ENTER, K_KP_ENTER, K_BTN_SOUTH, K_MOUSE1 };
	static const char *const names[] = { "interface size", "brightness" };

	OnGlass(&glasses[0]);

	for (int n = 0; n < (int)ARRLEN(keys) * (int)ARRLEN(names); n++)
	{
		const char *const name = names[n % ARRLEN(names)];
		const int key = keys[n / ARRLEN(names)];

		num_video_set = restarts = 0;
		OpenVideoPage((const char *const[]){ NULL });
		VID_MenuRestarted();
		M_ShowMessage("a box");
		Slide(name, key);
		CHECK(!Menu_PopupActive(&m_popup) && !num_video_set);
		Slide(name, key);
		Slide(name, K_LEFTARROW);
		CHECK(num_video_set == ((n & 1) ? 1 : 4));	/* only that */
		M_ForceMenuOff();
		VID_MenuRestarted();
	}
	video_real = false;
	num_video_set = 0;
}

/* the question after "apply" with another mode than the one that ran, 6 */
static void
OpenQuestion(void)
{
	num_video_set = 0;
	OpenVideoPage((const char *const[]){ NULL });
	Cvar_SetByPlayer("r_mode", "6");
	VID_MenuRestarted();
	Video_Open();	/* closes it */
	Video_Open();
	Slide("resolution", K_RIGHTARROW);
	Slide("apply", K_ENTER);
	VID_MenuInit();
	VID_MenuRestarted();
	CHECK(ItemNamed("yes, keep it") == 1);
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
		Slide("resolution", K_RIGHTARROW);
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
		CHECK((Cvar_VariableValue("r_presentation") != 0) == !(way & 1));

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
	Slide("resolution", K_RIGHTARROW);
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
	Slide("MetalFX...", K_ENTER);
	CHECK(m_menudepth == MAX_MENU_DEPTH && !M_GetActiveMenu());
	CHECK(restarts == 1 && Cvar_VariableValue("r_presentation") == 0);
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
	menuscale.value = SCALE * 0.75f;
	M_Draw();
	CHECK(s_game.generic.x != x);
	x = s_game.generic.x;
	M_ForceMenuOff();
	M_Menu_Main_f();
	CHECK(s_game.generic.x == x);
	menuscale.value = SCALE;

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
	ItemAt(&s_options_menu, 2, &x, &y);
	FingerDown(1, x, y);
	menuscale.value = SCALE * 0.75f;
	CHECK(!FingerUp(1) && !set_calls);

	/* and back, with a frame in between */
	FingerDown(1, x, y);
	menuscale.value = SCALE;
	M_Draw();
	menuscale.value = SCALE * 0.75f;
	CHECK(!FingerUp(1) && !set_calls && M_GetActiveMenu() == &s_options_menu);
	menuscale.value = SCALE;
	CHECK(TapItem(&s_options_menu, 2) && set_calls == 2 && !strcmp(set_name, "ogg_shuffle"));
	M_ForceMenuOff();
}

/* a turn at one menu scale: the save page moves with the window, and a finger that lands before a frame has shown it at
   its new place, on the row that is about to be there, saves nothing */
static void
test_tap_turned_same_scale(void)
{
	static const int ways[][2] = { { 0, 2 }, { 2, 0 }, { 1, 3 }, { 3, 1 } };
	menuframework_s *const m = &s_savegame_menu;

	fake_state = SAVE_GOOD;

	for (size_t w = 0; w < ARRLEN(ways); w++)
	{
		const glass_t *const to = &glasses[ways[w][1]];
		const int before = failed;
		float x, y;

		OnGlass(to);
		M_Menu_SaveGame_f();
		M_Draw();
		ItemAt(m, 6, &x, &y);
		M_ForceMenuOff();

		OnGlass(&glasses[ways[w][0]]);
		M_Menu_SaveGame_f();
		m->cursor = 1;
		M_Draw();
		TouchSync();
		command[0] = '\0';
		glass = to;
		viddef.width = (int)(GlassSafe().w * glass->density);
		viddef.height = (int)(GlassSafe().h * glass->density);
		FingerDownNow(1, x, y);
		M_Draw();
		CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == m && m->cursor == 1);

		/* and one that lands after that frame does */
		CHECK(TapItem(m, 6) && !strcmp(command, "save save5\n") && !M_GetActiveMenu());
		M_ForceMenuOff();

		if (failed != before)
		{
			printf("  a tap, %s, turned to %s\n", glasses[ways[w][0]].name, to->name);
		}
	}

	fake_state = SAVE_EMPTY;
}

/* FIX458: a menu scale that is no number, or infinite, as a config or a server can set it, is 1: the menu stands as
   it does then, and a tap selects the item under it */
static void
test_tap_scale_not_finite(void)
{
	static const float values[] = { NAN, INFINITY, -INFINITY };
	static places_t wanted, got;
	menuframework_s *const m = &s_multiplayer_menu;

	for (int g = 0; g < NGLASSES; g++)
	{
		OnGlass(&glasses[g]);
		menuscale.value = 1;
		M_Menu_Multiplayer_f();
		m->cursor = 0;
		Frame(&wanted);
		M_ForceMenuOff();

		for (size_t v = 0; v < ARRLEN(values); v++)
		{
			for (int i = 0; i < m->nitems; i++)
			{
				/* open when the value is set, or opened after it */
				menuscale.value = (i & 1) ? values[v] : SCALE;
				M_Menu_Multiplayer_f();
				menuscale.value = values[v];
				m->cursor = 0;
				Frame(&got);
				CHECK(SamePlaces(&got, &wanted));
				CHECK(TapItem(m, i) && m->cursor == i);
				M_ForceMenuOff();
			}
		}
	}

	menuscale.value = SCALE;
}

/* the window of FIX207's table, turned to with the fingers where they are; fixed is an r_menuscale of the player's */
static void
TurnGlass(const held_t *h, qboolean fixed)
{
	static glass_t turned;

	turned = (glass_t){ "", h->w, h->h, h->density, h->safe.x, h->safe.y,
		h->w - h->safe.x - h->safe.w, h->h - h->safe.y - h->safe.h };
	glass = &turned;
	Screen(&h->s);
	menuscale.value = fixed ? 1 : h->s.scale;
}

/*
 * A turn with a finger on the menu (FIX207 places the menu again, TASK358
 * asks what the finger saw): it selects nothing, whether it was down before
 * the turn or came between the turn and the first frame that shows the menu
 * at its new place. Each is where an item is after the turn, and a finger
 * that comes there after that frame selects it.
 */
static void
test_tap_turned(void)
{
	/* the outer display of the iPhone Duo (docs/runbook/FIX207.md), and the same window with other insets */
	static const glass_t unlike = { "", 678, 466, 3, 18, 18, 84, 34 }, moved[] = {
		{ "a half turn", 678, 466, 3, 84, 18, 18, 34 },
		{ "x alone", 678, 466, 3, 19, 18, 83, 34 },
		{ "y alone", 678, 466, 3, 18, 19, 84, 33 },
		{ "the width alone", 678, 466, 3, 18, 18, 85, 34 },
		{ "the height alone", 678, 466, 3, 18, 18, 84, 35 }
	};
	menuframework_s *const m = &s_multiplayer_menu;

	for (int t = 0; t < NHOLDS * 2 * 2; t++)
	{
		const held_t *from = &holds[t / 4][t & 1], *to = &holds[t / 4][!(t & 1)];
		const qboolean fixed = (t & 2) != 0;
		const int before = failed;
		int held = 0;

		for (int i = 0; i < m->nitems; i++)
		{
			float x, y;

			TurnGlass(to, fixed);
			M_Menu_Multiplayer_f();
			ItemAt(m, i, &x, &y);
			M_ForceMenuOff();

			for (int late = 0; late < 4; late++)
			{
				float at_x, at_y;

				memset(&touch, 0, sizeof(touch));
				TurnGlass(from, fixed);
				M_Menu_Multiplayer_f();
				m->cursor = !i;
				M_Draw();
				TouchSync();

				if (late & 1)
				{
					TurnGlass(to, fixed);
				}

				TouchSync();
				Touch_Down(&touch, 1, to->safe.x + x / to->density, to->safe.y + y / to->density);
				held += !(late & 1) && Touch_Tapped(&touch, 1, &at_x, &at_y);
				TurnGlass(to, fixed);

				if (late & 2)
				{
					M_Draw();
				}

				CHECK(!FingerUp(1) && M_GetActiveMenu() == m && m->cursor == !i);
				M_Draw();
				CHECK(TapItem(m, i) && (M_GetActiveMenu() != m || m->cursor == i));
				M_ForceMenuOff();
			}
		}

		/* before the turn too most of these places were no control's: a lift there would have been a tap */
		CHECK(held > m->nitems);

		if (failed != before)
		{
			printf("  a tap, %dx%d to %dx%d, %s\n", from->s.w, from->s.h, to->s.w, to->s.h,
				fixed ? "r_menuscale 1" : "the window's scale");
		}
	}

	/* one side of it alone, as when an inset moves */
	for (int side = 0; side < 2; side++)
	{
		float x, y;

		OnGlass(&glasses[0]);
		menuscale.value = SCALE;
		M_Menu_Multiplayer_f();
		M_Draw();
		ItemAt(m, 1, &x, &y);
		*(side ? &viddef.height : &viddef.width) -= 2;
		FingerDownNow(1, x, y);
		M_Draw();
		CHECK(!FingerUp(1) && M_GetActiveMenu() == m);
		CHECK(TapItem(m, 1) && M_GetActiveMenu() != m);
		M_ForceMenuOff();
	}

	/* the safe rectangle alone, the window's size and the scale as they were: first a half turn, from one landscape
	   to the other with the insets changing sides, then each of its four numbers */
	for (int n = 0; n < (int)ARRLEN(moved) * 2; n++)
	{
		const int before = failed;
		float x, y;

		OnGlass(&unlike);
		menuscale.value = 2;
		M_Menu_Multiplayer_f();
		m->cursor = 1;
		ItemAt(m, 2, &x, &y);
		M_Draw();
		TouchSync();
		glass = &moved[n / 2];
		FingerDownNow(1, x, y);

		if (n & 1)
		{
			M_Draw();
		}

		CHECK(!FingerUp(1) && M_GetActiveMenu() == m && m->cursor == 1);

		/* seen there now, it takes a tap, however many frames the finger stays */
		FingerDown(1, x, y);

		for (int f = 0; f < 5; f++)
		{
			M_Draw();
			TouchSync();
		}

		CHECK(FingerUp(1) && (M_GetActiveMenu() != m || m->cursor == 2));
		M_ForceMenuOff();

		if (failed != before)
		{
			printf("  a tap, %s, %s\n", glass->name, (n & 1) ? "a frame before the lift" : "no frame");
		}
	}

	menuscale.value = SCALE;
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
	CHECK(TapItem(&s_options_menu, 6) && set_calls == 1);
	CHECK(!FingerUp(7) && set_calls == 1);

	/* the first page's second finger does nothing on the next page */
	M_Keydown(K_ESCAPE);
	ItemAt(&s_main, 4, &x, &y);
	ItemAt(&s_main, 3, &x2, &y2);
	FingerDown(1, x, y);
	FingerDown(2, x2, y2);
	CHECK(FingerUp(1) && !FingerUp(2) && M_GetActiveMenu() == &s_options_menu);

	/* two on one page: one press each */
	ItemAt(&s_options_menu, 6, &x, &y);
	ItemAt(&s_options_menu, 2, &x2, &y2);
	set_calls = 0;
	FingerDown(1, x, y);
	FingerDown(2, x2, y2);
	CHECK(FingerUp(1) && set_calls == 1 && !strcmp(set_name, "crosshair"));
	CHECK(FingerUp(2) && set_calls == 3 && !strcmp(set_name, "ogg_shuffle"));
	CHECK(!FingerUp(1) && !FingerUp(2) && set_calls == 3);
	M_ForceMenuOff();
}

/* "apply" that finds the plan outdated shows another list in the same place: a second finger confirms it only once a
   frame has shown it. It came down before the change (way 0; 1 with a frame between), or after it in the same long
   frame (2). */
static void
test_tap_new_list(int way)
{
	menuframework_s *const m = &s_keypreset_confirm_menu;
	float x, y;

	Key_FreeBindings();
	Key_SetBinding(K_UPARROW, "+forward");
	Key_SetBinding('w', "+forward");
	kp_open(KEYPRESET_WASD);
	ItemAt(m, 2, &x, &y);
	FingerDown(1, x, y);

	if (way != 2)
	{
		FingerDown(2, x, y);
	}

	Key_SetBinding('w', "");
	CHECK(FingerUp(1) && M_GetActiveMenu() == m && s_keypreset_note);

	if (way == 1)
	{
		M_Draw();
	}
	else if (way == 2)
	{
		FingerDownNow(2, x, y);
	}

	CHECK(!FingerUp(2));
	CHECK(M_GetActiveMenu() == m && !strcmp(Key_PlayerBinding(K_UPARROW), "+forward"));

	/* shown, and tapped again: written */
	FingerDown(1, x, y);
	CHECK(FingerUp(1) && M_GetActiveMenu() != m && !*Key_PlayerBinding(K_UPARROW));
	M_ForceMenuOff();
	Key_FreeBindings();
}

/* ---- FIX505: the touch pad's own presses, and what no finger can have meant ---- */

/* the pad as IN_TouchSend set it at the end of the last turn of IN_Update, and as its events have told it so far */
static struct { int axes[TOUCH_NUM_AXES]; uint32_t buttons; } pad_set, pad_told;

int Sys_Milliseconds(void) { return cls.realtime; }
int cl_serverdata_count;
static cvar_t developer_off = { .name = "developer", .string = "0" };
cvar_t *developer = &developer_off;

/* what cl_screen.c's draws, as far as a menu goes: nothing while the picture stands, which is 120 s at most, and it
   alone over a cinematic */
void
SCR_UpdateScreen(void)
{
	if (cls.disable_screen)
	{
		if (Sys_Milliseconds() - cls.disable_screen > 120000)
		{
			cls.disable_screen = 0;
		}

		return;
	}

	if (scr_draw_loading != 2)
	{
		M_Draw();
	}

	/* the last step of each frame is the touch overlay, which brings the touch layer up to date (IN_TouchOverlay) */
	TouchSync();
}

/* cl_keyboard.c's Key_Event and Key_MarkAllUp (FIX513, check-video-menu.sh cuts them out), with what they ask of the
   rest of that file: no button of a controller is in the two tables */
qboolean joy_altselector_pressed;
static qboolean consolekeys[K_LAST], menubound[K_LAST];
static qboolean IsInConsole(void) { return cls.key_dest == key_console; }
static void Key_Message(int key) { (void)key; effects++; }
static void Key_Console(int key) { (void)key; effects++; }
void Con_ToggleConsole_f(void) { effects++; }
/* what a button's bindings ran, with the key that each names and not the time behind it */
static char bound[256];

void
Cbuf_AddBindingLine(const char *text, int whose, const char *key)
{
	const size_t len = strlen(bound);

	(void)whose;
	(void)key;
	snprintf(bound + len, sizeof(bound) - len, "%.*s;", (int)(strrchr(text, ' ') - text), text);
}
#include "menukey_event.inc"

/* a press or a release of a button of the controller in use, which the touch pad may be, as IN_KeyEvent hands it on */
static void
ButtonEvent(int key, qboolean down)
{
	if (IN_InputOpen())
	{
		const cbufline_t line = Cbuf_BeginKey();

		Key_Event(key, down, true);
		Cbuf_EndKey(line);
	}
}

/* a press of a button of the touch pad, as IN_Update has it */
static void
PadButton(int button)
{
	if (cls.key_dest == key_menu && !Touch_PressedOn(&touch, button, M_PageNumber()))
	{
		M_UnseenPress(K_JOY_FIRST_BTN + button);
	}
	else
	{
		ButtonEvent(K_JOY_FIRST_BTN + button, true);
	}
}

/* what no rule about a finger holds back, as the keys that a menu gets: Enter, a mouse's button, a real controller's A */
static const int other_keys[] = { K_ENTER, K_MOUSE1, K_BTN_SOUTH };

/* The pad's events in a turn of IN_Update, which come after those of the fingers (SDL_PumpEventsInternal): what the
   last turn set. The left stick is the arrow keys in a menu. */
static void
PadEvents(void)
{
	static const int arrows[2][2] = { { K_LEFTARROW, K_RIGHTARROW }, { K_UPARROW, K_DOWNARROW } };

	for (int a = 0; a < 2; a++)
	{
		/* as IN_Update: the touch pad has no stick in a menu */
		const int value = (cls.key_dest == key_menu) ? 0 : pad_set.axes[a];

		if (pad_set.axes[a] != pad_told.axes[a] && abs(value) > 16896 && cls.key_dest == key_menu)
		{
			M_Keydown(arrows[a][value > 0]);
		}
	}

	for (int b = 0; b < TOUCH_NUM_BUTTONS; b++)
	{
		if (pad_set.buttons & ~pad_told.buttons & (1u << b))
		{
			PadButton(b);
		}
		else if (pad_told.buttons & ~pad_set.buttons & (1u << b))
		{
			ButtonEvent(K_JOY_FIRST_BTN + b, false);
		}
	}

	pad_told = pad_set;
}

static qboolean look_changes;	/* FIX513: each frame shows the menu at another scale than the one before, as a line may have it */

/* the end of a turn, the frame after it, and the time to the next turn */
static void
FrameAfter(int ms)
{
	Touch_Output(&touch, pad_set.axes, &pad_set.buttons);

	if (look_changes)
	{
		menuscale.value = (menuscale.value == SCALE) ? SCALE - 1 : SCALE;
	}

	SCR_UpdateScreen();
	cls.realtime += ms;
}

/* every finger lifts, and the pad's releases are read */
static void
PadRests(void)
{
	for (int id = 1; id <= 7; id++)
	{
		Touch_Up(&touch, id);
	}

	FrameAfter(16);
	PadEvents();
	FrameAfter(16);
}

/* a press of OK and its lift, each in a turn of its own */
static void
TapOK(void)
{
	FingerDownOnNow(2, TZM_OK);
	FrameAfter(16);
	Touch_Up(&touch, 2);
	PadEvents();
	PadRests();
}

/* the turn that a finger lands on OK in, against the turn in which another one's tap changes the page */
enum { OK_A_TURN_BEFORE, OK_JUST_BEFORE, OK_JUST_AFTER, NORDERS };

/*
 * Finger 1 taps x, y, and finger 2 lands on a control of the pad before a
 * frame has shown what the tap leads to. The press reaches the menu in the
 * turn of the tap, or in the next one, after that frame.
 */
static void
TapWithControl(int order, int zone, float x, float y)
{
	FingerDownNow(1, x, y);

	if (order == OK_A_TURN_BEFORE)
	{
		FingerDownOnNow(2, zone);
		FrameAfter(16);
	}
	else if (order == OK_JUST_BEFORE)
	{
		FingerDownOnNow(2, zone);
	}

	CHECK(FingerUp(1));

	if (order == OK_JUST_AFTER)
	{
		FingerDownOnNow(2, zone);
	}

	PadEvents();
	FrameAfter(16);
	PadEvents();
	PadRests();
}

/* "save game..." with the cursor of the save page left on a slot that has a saved game */
static void
test_pad_before_the_page(void)
{
	menuframework_s *const m = &s_savegame_menu;
	float x, y;

	for (int g = 0; g < NGLASSES; g++)
	{
		const int before = failed;

		OnGlass(&glasses[g]);
		fake_state = SAVE_GOOD;

		for (int order = 0; order < NORDERS; order++)
		{
			for (int zone = TZM_UP; zone <= TZM_BACK; zone++)
			{
				M_Menu_Game_f();
				PadRests();
				ItemAt(&s_game_menu, ItemNamed("save game..."), &x, &y);
				m->cursor = 4;
				command[0] = '\0';
				TapWithControl(order, zone, x, y);
				/* Back goes back from the page that has come (FIX513) */
				CHECK(M_GetActiveMenu() == ((zone == TZM_BACK) ? &s_game_menu : m) && m->cursor == 4 && !command[0]);

				/* a press on the page as a frame has shown it is taken, in the next turn */
				if (zone == TZM_OK)
				{
					TapOK();
					CHECK(!strcmp(command, "save save3\n") && !M_GetActiveMenu());
				}

				M_ForceMenuOff();
			}
		}

		/* Enter, a mouse or a real controller, in the turn of the tap or in the one after it */
		for (int n = 0; n < 2 * (int)ARRLEN(other_keys); n++)
		{
			M_Menu_Game_f();
			PadRests();
			m->cursor = 4;
			command[0] = '\0';
			CHECK(TapItem(&s_game_menu, ItemNamed("save game...")));

			if (n & 1)
			{
				FrameAfter(16);
			}

			M_Keydown(other_keys[n / 2]);
			CHECK(!strcmp(command, "save save3\n") && !M_GetActiveMenu());
			M_ForceMenuOff();
		}

		if (failed != before)
		{
			printf("on: %s\n", glass->name);
		}
	}

	fake_state = SAVE_EMPTY;
}

/* the item that ends the game that runs: the tap arms it, and OK runs it once a frame has shown the warning */
static void
test_pad_before_the_warning(const char *const *way, const char *name, const char *runs)
{
	float x, y;

	for (int g = 0; g < NGLASSES; g++)
	{
		const int before = failed;

		OnGlass(&glasses[g]);

		for (int order = 0; order < NORDERS; order++)
		{
			int item;

			OpenVideoPage(way);
			PadRests();
			item = ItemNamed(name);
			ItemAt(M_GetActiveMenu(), item, &x, &y);
			TapWithControl(order, TZM_OK, x, y);
			CHECK(Warned(item) && !command[0]);
			TapOK();
			CHECK(!strncmp(command, runs, strlen(runs)) && !M_GetActiveMenu());
			M_ForceMenuOff();
		}

		/* these need no frame, as ever */
		for (size_t k = 0; k < ARRLEN(other_keys); k++)
		{
			OpenVideoPage(way);
			M_GetActiveMenu()->cursor = ItemNamed(name);
			M_Keydown(other_keys[k]);
			CHECK(!command[0]);
			M_Keydown(other_keys[k]);
			CHECK(!strncmp(command, runs, strlen(runs)) && !M_GetActiveMenu());
			M_ForceMenuOff();
		}

		if (failed != before)
		{
			printf("on: %s, \"%s\"\n", glass->name, name);
		}
	}

	video_real = false;
}

/* the same for "are you sure you want to delete?", a wait for a key and a message box, begun by a key */
static void
test_pad_before_the_question(void)
{
	OnGlass(&glasses[0]);
	fake_state = SAVE_GOOD;
	fake_named = true;

	for (int n = 0; n < 2 * 2; n++)
	{
		const qboolean late = n & 1;

		M_Menu_LoadGame_f();
		PadRests();
		s_loadgame_menu.cursor = 4;
		removed[0] = command[0] = '\0';
		FingerDownOnNow(2, TZM_OK);

		if (!late)
		{
			FrameAfter(16);
		}

		M_Keydown(K_DEL);
		PadEvents();
		FrameAfter(16);
		PadEvents();
		CHECK(menukeyitem_delete && !removed[0] && !command[0]);
		PadRests();
		TapOK();
		CHECK(!menukeyitem_delete && removed[0] && !command[0]);
		M_ForceMenuOff();

		/* each button of the pad would be bound: OK, and Back in the other two rounds, which ends the wait (FIX513) */
		M_Menu_ControllerButtons_f();
		PadRests();
		FingerDownOnNow(2, (n & 2) ? TZM_BACK : TZM_OK);

		if (!late)
		{
			FrameAfter(16);
		}

		M_Keydown(K_ENTER);
		CHECK(menukeyitem_bind);
		command[0] = '\0';
		PadEvents();
		FrameAfter(16);
		PadEvents();
		CHECK(menukeyitem_bind == !(n & 2) && !command[0] && M_GetActiveMenu() == &s_controller_buttons_menu);
		M_Keydown(K_ESCAPE);
		M_ForceMenuOff();

		/* a box that opens under the finger stays */
		M_Menu_SaveGame_f();
		PadRests();
		s_savegame_menu.cursor = 1;
		FingerDownOnNow(2, TZM_OK);

		if (!late)
		{
			FrameAfter(16);
		}

		M_Keydown(K_ENTER);
		PadEvents();
		FrameAfter(16);
		PadEvents();
		CHECK(Menu_PopupActive(&m_popup));
		PadRests();
		TapOK();
		CHECK(!Menu_PopupActive(&m_popup) && !command[0] && M_GetActiveMenu() == &s_savegame_menu);
		M_ForceMenuOff();
	}

	fake_state = SAVE_EMPTY;
	fake_named = false;
}

/* a menu that opens over the game: what a finger pressed there does nothing in it, but for "Duck", which is Back's button
   and closes it (FIX513) */
static void
test_pad_from_the_game(void)
{
	static const int zones[] = { TZ_JUMP, TZ_CROUCH, TZ_USE, TZ_NEXTWEAP, TZ_PREVWEAP, TZ_HELP, TZ_INVEN, TZ_CONSOLE, TZ_MOVE };

	OnGlass(&glasses[0]);

	for (int n = 0; n < 2 * 2; n++)
	{
		const int late = n & 1;

		/* the d-pad has been used in this menu: with the inventory open two of the game's buttons are its left and right */
		M_Menu_Options_f();
		PadRests();
		FingerDownOnNow(2, TZM_LEFT);
		FingerDownOnNow(3, TZM_RIGHT);
		PadRests();
		M_ForceMenuOff();

		for (size_t z = 0; z < ARRLEN(zones); z++)
		{
			for (int side = 0; side < (zones[z] == TZ_MOVE ? 4 : 1); side++)
			{
				const touch_rect_t *r = &touch.layout.zone[zones[z]];

				PadRests();
				set_calls = 0;
				speed = 3;
				CHECK(cls.key_dest == key_game);
				Touch_SetInven(&touch, n / 2);
				FingerDownOnNow(3, zones[z]);
				Touch_Motion(&touch, 3, r->x + r->w / 2 + ((zones[z] == TZ_MOVE) ? (float[]){ -90, 90, 0, 0 }[side] : 0),
					r->y + r->h / 2 + ((zones[z] == TZ_MOVE) ? (float[]){ 0, 0, -90, 90 }[side] : 0));

				/* the menu opens after the turn has sent the press, or in the same turn as the finger came */
				if (late)
				{
					M_Menu_Options_f();
				}

				s_options_menu.cursor = 4;	/* "mouse speed" */
				FrameAfter(16);
				CHECK(pad_set.buttons || abs(pad_set.axes[side / 2]) > 16896);

				if (!late)
				{
					M_Menu_Options_f();
					s_options_menu.cursor = 4;
				}

				PadEvents();
				FrameAfter(16);
				PadEvents();
				CHECK(M_GetActiveMenu() == ((zones[z] == TZ_CROUCH) ? NULL : &s_options_menu));
				CHECK(s_options_menu.cursor == 4 && !set_calls);
				M_ForceMenuOff();
			}
		}
	}

	Touch_SetInven(&touch, 0);
	PadRests();

	/* a key in the turn that opens it selects */
	for (size_t k = 0; k < ARRLEN(other_keys); k++)
	{
		M_Menu_Main_f();
		s_main.cursor = 4;
		M_Keydown(other_keys[k]);
		CHECK(M_GetActiveMenu() == &s_options_menu);
		M_ForceMenuOff();
	}
}

/*
 * "touch size" and "left-handed", which a server's line can write as well,
 * and whether the pad is there at all: another pad than the last frame drew.
 * A finger on a key as it was drawn, or as it is now, does nothing, whether
 * the next frame draws the pad as before or as it is now, but on Back as it
 * is now, which goes back (FIX513). Once a frame has
 * drawn the pad the same press is taken.
 */
static void
test_pad_not_as_drawn(void)
{
	typedef struct { float size; qboolean swapped, hidden; } pad_t;
	static const pad_t pads[][2] = {
		{ { 1, false, false }, { 1, true, false } },
		{ { 1, true, false }, { 1, false, false } },
		{ { 1, false, false }, { 2, false, false } },
		{ { 2, false, false }, { 1, false, false } },
		{ { 0.5f, true, false }, { 2, true, false } },
		{ { 2, true, false }, { 0.5f, true, false } },
		{ { 1, false, true }, { 1, false, false } }
	};
	int keys = 0, backs = 0, rows = 0;

	fake_state = SAVE_GOOD;

	for (int n = 0; n < NGLASSES * (int)ARRLEN(pads) * 2 * 2 * 2 * 6; n++)
	{
		const int p = n / (2 * 2 * 2 * 6), zone = TZM_UP + n % 6, before = failed;
		const pad_t *const drawn = &pads[p % ARRLEN(pads)][0], *const now = &pads[p % ARRLEN(pads)][1];
		const qboolean load = n / 6 % 2, as_drawn = n / 12 % 2, back = n / 24 % 2;
		menuframework_s *const m = load ? &s_loadgame_menu : &s_savegame_menu;
		touch_layout_t l;
		qboolean leaves;
		float x, y;

		OnGlass(&glasses[p / ARRLEN(pads)]);
		touch_size = drawn->size;
		touch_swapped = drawn->swapped;
		touch_hidden = drawn->hidden;
		(load ? M_Menu_LoadGame_f : M_Menu_SaveGame_f)();
		PadRests();
		m->cursor = 4;
		command[0] = '\0';

		/* the turn behind that frame: the pad is another one, and the finger lands */
		Touch_MakeLayout(&l, GlassSafe(), as_drawn ? drawn->size : now->size, as_drawn ? drawn->swapped : now->swapped);
		x = l.zone[zone].x + l.zone[zone].w / 2;
		y = l.zone[zone].y + l.zone[zone].h / 2;
		touch_size = now->size;
		touch_swapped = now->swapped;
		touch_hidden = now->hidden;
		TouchSync();
		Touch_Down(&touch, 2, x, y);
		Touch_Output(&touch, pad_set.axes, &pad_set.buttons);
		keys += pad_set.buttons != 0;
		leaves = pad_set.buttons == 1u << TOUCH_BTN_EAST;
		backs += leaves;
		rows += !pad_set.buttons && Menu_HitTest(m, (x - glass->left) * glass->density, (y - glass->top) * glass->density,
			SCR_GetMenuScale()) >= 0;

		if (back)
		{
			/* the rest of that line runs before the frame */
			touch_size = drawn->size;
			touch_swapped = drawn->swapped;
			touch_hidden = drawn->hidden;
		}

		SCR_UpdateScreen();
		cls.realtime += 16;
		PadEvents();
		CHECK(!FingerUp(2) && M_GetActiveMenu() == (leaves ? NULL : m) && m->cursor == 4 && !command[0]);
		PadRests();

		/* drawn now, it is the player's */
		if (!touch_hidden && !leaves)
		{
			CHECK(M_GetActiveMenu() == m);
			TapOK();
			CHECK(!strcmp(command, load ? "load save3\n" : "save save3\n") && !M_GetActiveMenu());
		}

		M_ForceMenuOff();
		PadRests();

		if (failed != before)
		{
			printf("  %s, %s: size %.1f%s%s drawn, then %.1f%s%s: a finger on zone %d %s, %s\n", glass->name,
				load ? "load" : "save", drawn->size, drawn->swapped ? " left-handed" : "", drawn->hidden ? " hidden" : "",
				now->size, now->swapped ? " left-handed" : "", now->hidden ? " hidden" : "", zone,
				as_drawn ? "as drawn" : "as it is now", back ? "and back for the frame" : "which the frame draws");
		}
	}

	/* many of them were on a key, and some, where a key had been drawn, on a row */
	CHECK(keys > backs && backs > 0 && rows > 0);
	touch_size = 1;
	touch_swapped = touch_hidden = false;
	fake_state = SAVE_EMPTY;
}

/* a page whose one item is as large as the screen, drawn once */
static void
WholeScreenItem(void)
{
	M_Menu_Main_f();
	s_main.cursor = 3;
	s_options.generic.x = s_options.generic.y = 0;
	s_options.width = viddef.width;
	s_options.height = viddef.height;
	M_Draw();
}

/*
 * The two bars of the pad, its keys and what is between them, at each "ui
 * scale" and "touch size" that the two items offer: no item is selected
 * there, whatever is drawn under it. Beside the bars one is.
 */
static void
test_tap_between_the_keys(void)
{
	/* the smallest and the largest device of tests/unit/test_touch.c, besides those above: the one wide and tall, the
	   other wide and in a window of two thirds */
	static const glass_t ends[] = {
		{ "iPhone SE (3rd generation), landscape", 667, 375, 2, 0, 0, 0, 0 },
		{ "iPhone SE (3rd generation), portrait", 375, 667, 2, 0, 0, 0, 0 },
		{ "iPad Pro 13-inch (M5), landscape", 1376, 1032, 2, 0, 0, 0, 20 },
		{ "iPad Pro 13-inch, two thirds", 991, 1032, 2, 0, 0, 0, 20 }
	};
	int nscales = 0, nsizes, under = 0;
	const menuslider_s *size = &s_touch_scale_slider;
	const char **names;

	/* what the items offer; "custom" is shown and never chosen */
	OnGlass(&glasses[0]);
	video_real = true;
	Video_Open();
	names = ((const menulist_s *)M_GetActiveMenu()->items[ItemNamed("interface size")])->itemnames;

	for (; names[nscales] && strcmp(names[nscales], "custom"); nscales++)
	{
		CHECK(nscales ? atoi(names[nscales]) == nscales : !strcmp(names[0], "auto"));
	}

	M_ForceMenuOff();
	video_real = false;
	TouchPageFunc(NULL);
	nsizes = (int)lroundf((size->maxvalue - size->minvalue) / size->slidestep) + 1;
	CHECK(nscales == 7 && nsizes == 16 && size->minvalue == TOUCH_SCALE_MIN && size->maxvalue == TOUCH_SCALE_MAX);
	M_ForceMenuOff();

	for (int n = 0; n < (NGLASSES + (int)ARRLEN(ends)) * nscales * nsizes * 2; n++)
	{
		const int g = n / (nscales * nsizes * 2), s = n / (nsizes * 2) % nscales, before = failed;
		int taps = 0, beside = 0;
		touch_rect_t u, d, l, r;

		OnGlass((g < NGLASSES) ? &glasses[g] : &ends[g - NGLASSES]);
		menuscale.value = s ? s : -1;
		touch_swapped = n & 1;
		touch_size = size->minvalue + (n / 2 % nsizes) * size->slidestep;

		/* a real page: the save page, whose rows write */
		M_Menu_SaveGame_f();
		M_Draw();
		TouchSync();
		u = touch.layout.zone[TZM_UP];
		d = touch.layout.zone[TZM_DOWN];
		l = touch.layout.zone[touch_swapped ? TZM_RIGHT : TZM_LEFT];
		r = touch.layout.zone[touch_swapped ? TZM_LEFT : TZM_RIGHT];
		CHECK(l.x < u.x && u.x < r.x && u.y < l.y && l.y < d.y);
		command[0] = '\0';
		under += Menu_HitTest(&s_savegame_menu, (u.x + u.w / 2) * glass->density, (l.y + l.h / 2) * glass->density,
			SCR_GetMenuScale()) >= 0;
		Touch_Down(&touch, 1, u.x + u.w / 2, l.y + l.h / 2);
		CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == &s_savegame_menu);
		M_ForceMenuOff();

		/* and one with an item under every place */
		WholeScreenItem();
		TouchSync();

		for (int i = 0; i < 2 * 13 * 5; i++)
		{
			const float along = 0.002f + 0.996f * (i / 5 % 13) / 12.0f, across = 0.002f + 0.996f * (i % 5) / 4.0f;

			if (i & 1)
			{
				Touch_Down(&touch, 1, l.x + (r.x + r.w - l.x) * along, l.y + l.h * across);
			}
			else
			{
				Touch_Down(&touch, 1, u.x + u.w * across, u.y + (d.y + d.h - u.y) * along);
			}

			taps += FingerUp(1);
		}

		CHECK(!taps && M_GetActiveMenu() == &s_main && s_main.cursor == 3);

		/* the four corners between the bars' ends are no part of it */
		for (int c = 0; c < 4; c++)
		{
			const touch_rect_t *const x = (c & 1) ? &r : &l, *const y = (c & 2) ? &d : &u;
			const touch_rect_t *const b = &touch.layout.zone[TZM_BACK];
			const float at_x = x->x + x->w / 2, at_y = y->y + y->h / 2;

			M_ForceMenuOff();
			WholeScreenItem();
			TouchSync();
			Touch_Down(&touch, 1, at_x, at_y);

			/* on the narrowest windows the largest "Back" lies over one of them */
			beside += FingerUp(1) || (c == (touch_swapped ? 2 : 3) && at_x >= b->x && at_x < b->x + b->w);
		}

		CHECK(beside == 4);
		M_ForceMenuOff();

		if (failed != before)
		{
			printf("on: %s, ui scale %s, touch size %.1f%s\n", glass->name, names[s], touch_size,
				touch_swapped ? ", left-handed" : "");
		}
	}

	/* on some of these a row was there */
	CHECK(under > 0);
	menuscale.value = SCALE;
	touch_size = 1;
	touch_swapped = false;
}

/*
 * A message box goes by its time, and a finger comes for it: for a quarter of
 * a second from the turn after the first frame without it, it selects nothing
 * of what lay behind, wherever it lands and whenever it lifts, also when the
 * turn of that frame took a second (FIX523). A box closed by a press takes
 * none of that time.
 */
static void
test_box_went_by_itself(void)
{
	/* ms from the frame that shows it gone to the finger; ms by which that frame comes late */
	static const int lands[] = { 1, 16, 100, 250, 265, 266, 267, 300, 2000 }, late[] = { 1, 16, 700 };
	menuframework_s *const m = &s_savegame_menu;
	int way_back;
	float x, y;

	OnGlass(&glasses[0]);
	fake_state = SAVE_GOOD;

	for (int n = 0; n < (int)(ARRLEN(lands) * ARRLEN(late)) * 2 * 2 * 2; n++)
	{
		const qboolean by_pad = n & 1, held = (n & 2) != 0, slow = n / 4 >= (int)(ARRLEN(lands) * ARRLEN(late));
		const int after = lands[n / 4 % ARRLEN(lands)], before = failed;
		const qboolean waited = after > 16 + 250;
		int gone;

		cls.realtime += 251;	/* the last round's box */
		M_Menu_SaveGame_f();
		PadRests();
		ItemAt(m, 6, &x, &y);
		command[0] = '\0';
		CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
		FrameAfter(2000);
		CHECK(Menu_PopupActive(&m_popup));
		FrameAfter(late[n / 4 / ARRLEN(lands) % ARRLEN(late)]);
		CHECK(!Menu_PopupActive(&m_popup));
		m->cursor = 6;

		gone = cls.realtime;

		if (slow)
		{
			/* the real time of the first frame without it, a second behind cls.realtime */
			FrameAfter(1016);
			gone = cls.realtime - 16;
			cls.realtime -= (after < 16) ? 16 - after : 0;
		}

		/* frames of 16 ms from that one on, up to the finger */
		while (cls.realtime + 16 <= gone + after)
		{
			FrameAfter(16);
		}

		/* and one more in the ms that it lands in */
		FrameAfter(gone + after - cls.realtime);
		PadEvents();
		FrameAfter(0);

		if (by_pad)
		{
			FingerDownOnNow(1, TZM_OK);
		}
		else
		{
			FingerDownNow(1, x, y);
		}

		/* it lifts in the next turn, or after the time is over */
		for (int f = 0; f < (held ? 40 : 1); f++)
		{
			FrameAfter(16);
			PadEvents();
		}

		CHECK(FingerUp(1) == (waited && !by_pad));
		CHECK(waited ? !strcmp(command, "save save5\n") : (!command[0] && M_GetActiveMenu() == m));

		/* Back goes on in that time (FIX513) */
		if (!waited)
		{
			PadRests();
			FingerDownOnNow(2, TZM_BACK);
			FrameAfter(16);
			PadEvents();
			CHECK(!command[0] && !M_GetActiveMenu());
			PadRests();
		}

		M_ForceMenuOff();

		if (failed != before)
		{
			printf("  a finger %d ms after a box went, %s%s%s\n", after, by_pad ? "on OK" : "on the row", held ? ", held" : "",
				slow ? ", a turn of a second" : "");
		}
	}

	/* the renderer starts anew in that time: what lay behind the box was not on the screen meanwhile */
	cls.realtime += 251;
	M_Menu_SaveGame_f();
	PadRests();
	ItemAt(m, 6, &x, &y);
	command[0] = '\0';
	CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
	FrameAfter(2001);

	for (int frame = 0; frame < 10; frame++)
	{
		FrameAfter(16);
	}

	CHECK(m_popup.string && !Menu_PopupActive(&m_popup));
	M_Covered();
	cls.realtime += 1000;

	for (int ms = 0; ms <= 16 + 250; ms += 16)
	{
		FrameAfter(0);
		FingerDownNow(1, x, y);
		CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == m);
		cls.realtime += 16;
	}

	FrameAfter(0);
	FingerDownNow(1, x, y);
	CHECK(FingerUp(1) && !strcmp(command, "save save5\n") && !M_GetActiveMenu());
	M_ForceMenuOff();

	/* closed by a tap, by OK and by a key: the next press, one frame later, is the row's. After a box that went by its
	   time a key's is, before any frame */
	cls.realtime += 251;

	for (int way = 0; way < 3 + (int)ARRLEN(other_keys); way++)
	{
		M_Menu_SaveGame_f();
		PadRests();
		command[0] = '\0';
		CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
		FrameAfter((way < 3) ? 16 : 2001);

		if (way == 0)
		{
			CHECK(TapItem(m, 6));
		}
		else if (way == 1)
		{
			TapOK();
		}
		else if (way == 2)
		{
			M_Keydown(K_ENTER);
		}

		CHECK(!Menu_PopupActive(&m_popup) && !command[0] && M_GetActiveMenu() == m);

		if (way < 3)
		{
			FrameAfter(16);
			CHECK(TapItem(m, 6));
		}
		else
		{
			m->cursor = 6;
			M_Keydown(other_keys[way - 3]);
		}

		CHECK(!strcmp(command, "save save5\n") && !M_GetActiveMenu());
		M_ForceMenuOff();
		cls.realtime += 251;
	}

	/* a menu that closes ends the time as well: one that opens takes a finger after its first frame */
	M_Menu_SaveGame_f();
	PadRests();
	CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
	FrameAfter(2001);
	FrameAfter(16);
	ItemAt(m, 6, &x, &y);
	FingerDownNow(1, x, y);
	CHECK(!FingerUp(1));
	M_ForceMenuOff();
	M_Menu_Main_f();
	FrameAfter(16);
	ItemAt(&s_main, 4, &x, &y);
	FingerDownNow(1, x, y);
	FrameAfter(16);
	CHECK(FingerUp(1) && M_GetActiveMenu() == &s_options_menu);
	M_ForceMenuOff();
	cls.realtime += 251;

	/* nor does a box that comes and ends with no frame that shows it bring the time to the next menu, where the one before
	   closed with a box on the screen: one of a page that opens under the loading picture, and one with no menu open,
	   also where the time of the box on the screen was over as that menu closed */
	for (int way = 0; way < 3; way++)
	{
		const int before = failed;

		M_Menu_SaveGame_f();
		PadRests();
		CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
		FrameAfter((way == 2) ? 2001 : 16);
		CHECK(Menu_PopupActive(&m_popup) == (way < 2));

		if (way > 0)
		{
			M_ForceMenuOff();
			CalibrationFinishedCallback();
			FrameAfter(1901);
			M_Menu_Main_f();
		}
		else
		{
			SCR_BeginLoadingPlaque();
			M_ForceMenuOff();
			M_Menu_JoinServer_f();
			FrameAfter(2001);
			SCR_EndLoadingPlaque();
		}

		CHECK(M_GetActiveMenu() && m_popup.string && !Menu_PopupActive(&m_popup));
		FrameAfter(16);
		CHECK(M_PageNumber() == M_PageNumber());
		M_ForceMenuOff();
		cls.realtime += 251;

		if (failed != before)
		{
			printf("  a box that no frame showed, %s%s\n", way ? "with no menu open" : "under the loading picture",
				(way == 2) ? ", the time of the one before over" : "");
		}
	}

	/* and one that stays open has the time again after its next box */
	M_Menu_SaveGame_f();
	PadRests();
	command[0] = '\0';

	for (int box = 0; box < 2; box++)
	{
		CHECK(TapItem(m, 1) && Menu_PopupActive(&m_popup));
		FrameAfter(2001);
		FrameAfter(16);
		ItemAt(m, 6, &x, &y);
		FingerDownNow(1, x, y);
		CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == m);
		FrameAfter(251);
	}

	M_ForceMenuOff();
	fake_state = SAVE_EMPTY;

	/* after 24.8 days the time is below 0: with no box there is still nothing to wait for */
	way_back = cls.realtime;
	cls.realtime = INT_MIN + 1000;
	M_Menu_Main_f();
	CHECK(TapItem(&s_main, 4) && M_GetActiveMenu() == &s_options_menu);
	M_ForceMenuOff();
	cls.realtime = way_back;
}

/* a control pressed, and let go in the next turn; a server's "loading" comes in each turn, or in none of them */
static void
PressAndLift(int zone, qboolean loading)
{
	FingerDownOnNow(2, zone);
	FrameAfter(16);

	if (loading)
	{
		SCR_BeginLoadingPlaque();
	}

	Touch_Up(&touch, 2);
	PadEvents();
	FrameAfter(16);

	if (loading)
	{
		SCR_BeginLoadingPlaque();
	}

	PadEvents();
}

/* ---- FIX513: the touch pad's buttons do what they are named ---- */

/* a finger goes down on the control that is drawn with this name */
static void
FingerDownNamed(int id, const char *name)
{
	touch_draw_t list[TOUCH_MAX_DRAW];
	int n, found = 0;

	TouchSync();
	n = Touch_Drawables(&touch, list, TOUCH_MAX_DRAW);

	for (int i = 0; i < n; i++)
	{
		if (list[i].label && !strcmp(list[i].label, name))
		{
			Touch_Down(&touch, id, list[i].r.x + list[i].r.w / 2, list[i].r.y + list[i].r.h / 2);
			found++;
		}
	}

	CHECK(found == 1);
}

/* where a press has led */
typedef struct
{
	const menuframework_s *menu;
	int depth, cursor, dest, armed, box, set, video;
	char command[256], removed[256];
} led_t;

static led_t
Led(void)
{
	led_t l;

	memset(&l, 0, sizeof(l));
	l.menu = M_GetActiveMenu();
	l.depth = m_menudepth;
	l.cursor = l.menu ? l.menu->cursor : -1;
	l.dest = cls.key_dest;
	l.armed = menukeyitem_bind + 2 * menukeyitem_delete;
	l.box = Menu_PopupActive(&m_popup);
	l.set = set_calls;
	l.video = num_video_set;
	snprintf(l.command, sizeof(l.command), "%s", command);
	snprintf(l.removed, sizeof(l.removed), "%s", removed);
	return l;
}

/* a page as its command opens it, drawn, with the cursor on this item (-1: where it is) */
static menuframework_s *
OpenFor(void (*open)(void), int cursor)
{
	menuframework_s *m;

	M_ForceMenuOff();
	menukeyitem_bind = false;
	open();
	Menu_ClosePopup(&m_popup);	/* two pages open with one, which takes either key */
	PadRests();
	m = M_GetActiveMenu();

	if (m && cursor >= 0)
	{
		m->cursor = cursor;
	}

	num_video_set = set_calls = 0;
	command[0] = removed[0] = '\0';
	return m;
}

static void
OpenVideo(void)
{
	OpenVideoPage((const char *const[]){ NULL });
}

/*
 * The button drawn as "OK" selects and the one drawn as "Back" goes back, as
 * the keyboard's Enter and Esc do, in each menu that a command opens, with
 * each "joy_confirm", also one that is written between the finger and its
 * press: that is no new look. A controller's two buttons go by the setting.
 * In a wait for a key each of the four is the answer, as itself.
 */
static void
test_pad_does_what_it_is_named(void)
{
	static const int settings[] = { 0, 1, -1, 2, -7, 1000000 };
	static void (*const waits[])(void) = { M_Menu_Keys_f, M_Menu_Multiplayer_Keys_f, M_Menu_ControllerButtons_f,
		M_Menu_ControllerAltButtons_f };
	int menus = 0, presses = 0;

	OnGlass(&glasses[0]);
	fake_state = SAVE_GOOD;
	fake_named = true;

	for (int i = 0; i < ncommands; i++)
	{
		/* the video menu's command is a stub here */
		void (*const open)(void) = strcmp(commands[i].name, "menu_video") ? commands[i].open : OpenVideo;
		menuframework_s *const m = OpenFor(open, -1);
		/* on the page that confirms a preset it is on "go back" */
		const int cursor = !m ? -1 : (m == &s_keypreset_confirm_menu) ? 1 : m->cursor, before = failed;
		led_t key[2];

		CHECK(m);

		/* a wait is below */
		if (!m || menukeyitem_bind)
		{
			continue;
		}

		for (int back = 0; back < 2; back++)
		{
			OpenFor(open, cursor);
			M_Keydown(back ? K_ESCAPE : K_ENTER);
			key[back] = Led();
		}

		/* they tell the two apart, but where the page's one item is "back" */
		CHECK(memcmp(&key[0], &key[1], sizeof(key[0])) || m == &s_upscale_progress_menu);
		menus++;

		for (int n = 0; n < (int)ARRLEN(settings) * NLABELS * 2 * 2 * 2; n++)
		{
			const int back = n & 1, label = n / 8 % NLABELS, s = n / 8 / NLABELS, wrong = failed;
			const qboolean controller_used = (n & 2) != 0, late = (n & 4) != 0;
			const qboolean swapped = settings[s] == 1 || (settings[s] < 0 && label == SDL_GAMEPAD_BUTTON_LABEL_B);
			led_t led;

			Confirm(settings[late ? (s + 1) % ARRLEN(settings) : s], !controller_used, label);
			OpenFor(open, cursor);

			if (controller_used)
			{
				Confirm(settings[s], false, label);
				M_Keydown((back != swapped) ? K_BTN_EAST : K_BTN_SOUTH);
			}
			else
			{
				FingerDownNamed(2, back ? "Back" : "OK");
				FrameAfter(0);
				Confirm(settings[s], true, label);
				PadEvents();
			}

			led = Led();
			CHECK(!memcmp(&led, &key[back], sizeof(led)));
			PadRests();
			presses++;

			if (failed != wrong && failed == before + 1)
			{
				printf("  %s, %s, joy_confirm %d%s, lower button %d%s\n", commands[i].name, back ? "back" : "select",
					settings[s], late ? " since the finger is down" : "", label, controller_used ? ", a controller's" : "");
			}
		}
	}

	CHECK(menus == ncommands - 1);
	printf("menukey_test: the names of the touch pad, %d menus, %d presses\n", menus, presses);

	for (int n = 0; n < (int)ARRLEN(waits) * (int)ARRLEN(settings) * 2 * 2; n++)
	{
		const int page = n / 4 / ARRLEN(settings), setting = settings[n / 4 % ARRLEN(settings)];
		const int key = (n & 1) ? K_BTN_EAST : K_BTN_SOUTH;
		led_t by_key, led;

		for (int by_touch = 0; by_touch < 2; by_touch++)
		{
			Confirm(setting, by_touch, (n & 2) ? SDL_GAMEPAD_BUTTON_LABEL_B : SDL_GAMEPAD_BUTTON_LABEL_A);
			OpenFor(waits[page], 2);
			M_Keydown(K_ENTER);
			CHECK(menukeyitem_bind);
			FrameAfter(16);
			command[0] = '\0';

			if (by_touch)
			{
				FingerDownNamed(2, (n & 1) ? "Back" : "OK");
				FrameAfter(0);
				PadEvents();
				led = Led();
			}
			else
			{
				M_Keydown(key);
				by_key = Led();
			}

			PadRests();
		}

		/* the page of the keyboard's keys takes no button; the others bind the one that was pressed */
		CHECK(!memcmp(&led, &by_key, sizeof(led)) && !led.armed && led.menu);
		CHECK(page ? strstr(led.command, va("\"%s\"", Key_KeynumToString(key + ((page == 3) ? K_JOY_FIRST_BTN_ALT -
			K_JOY_FIRST_BTN : 0)))) != NULL : !led.command[0]);
	}

	/* and the line under the two pages of the buttons names them so, also after a swap between the pad and a controller while
	   the page is open; a wait for a button keeps its own */
	for (int n = 0; n < (int)ARRLEN(settings) * 2 * 2 * 2; n++)
	{
		const int setting = settings[n / 8];
		const qboolean swap = (n & 2) != 0, by_touch = (n & 4) != 0;
		const qboolean swapped = !by_touch && (setting == 1 || setting < 0);
		menuframework_s *m;

		Confirm(setting, swap ? !by_touch : by_touch, SDL_GAMEPAD_BUTTON_LABEL_B);
		m = OpenFor(waits[2 + n % 2], 2);

		if (swap)
		{
			Confirm(setting, by_touch, SDL_GAMEPAD_BUTTON_LABEL_B);
			FrameAfter(16);
		}

		CHECK(m->statusbar && !strcmp(m->statusbar, va("%s assigns, %s clears, %s exits",
			Key_KeynumToString_Joy(swapped ? K_BTN_EAST : K_BTN_SOUTH), Key_KeynumToString_Joy(K_BTN_NORTH),
			Key_KeynumToString_Joy(swapped ? K_BTN_SOUTH : K_BTN_EAST))));
		M_Keydown(K_ENTER);
		FrameAfter(16);
		CHECK(menukeyitem_bind && !strcmp(m->statusbar, "press a button for this action"));
	}

	M_ForceMenuOff();
	Confirm(0, true, 0);
	video_real = false;
	num_video_set = 0;
	fake_state = SAVE_EMPTY;
	fake_named = false;
}

/*
 * The same while the alternate set of a controller's buttons is selected
 * (+joyaltselector), whatever is bound to a button there: in each menu that a
 * command opens OK, Back and the d-pad do what Enter, Esc and the arrow keys
 * do, and the d-pad a second time. A controller's button is that of the set.
 */
static void
test_pad_and_the_alternate_set(void)
{
	static const struct { const char *name; int zone, button, key; } pad[] = {
		{ "OK", TZM_OK, K_BTN_SOUTH, K_ENTER }, { "Back", TZM_BACK, K_BTN_EAST, K_ESCAPE },
		{ "Up", TZM_UP, K_DPAD_UP, K_UPARROW }, { "Down", TZM_DOWN, K_DPAD_DOWN, K_DOWNARROW },
		{ "Left", TZM_LEFT, K_DPAD_LEFT, K_LEFTARROW }, { "Right", TZM_RIGHT, K_DPAD_RIGHT, K_RIGHTARROW },
	};
	/* the button and its alternate; with the first bound alone the selector leaves it as it is */
	static const char *const binds[][2] = { { NULL, "+attack" }, { "+moveup", "+attack" }, { NULL, NULL }, { "+moveup", NULL } };
	const int alternate = K_JOY_FIRST_BTN_ALT - K_JOY_FIRST_BTN;
	int menus = 0, presses = 0, acts = 0;

	OnGlass(&glasses[0]);
	fake_state = SAVE_GOOD;
	fake_named = true;

	for (int i = 0; i < ncommands; i++)
	{
		void (*const open)(void) = strcmp(commands[i].name, "menu_video") ? commands[i].open : OpenVideo;
		menuframework_s *const m = OpenFor(open, -1);
		const int cursor = !m ? -1 : (m == &s_keypreset_confirm_menu) ? 1 : m->cursor;

		if (!m || menukeyitem_bind)
		{
			continue;
		}

		menus++;

		for (int n = 0; n < (int)ARRLEN(pad) * (int)ARRLEN(binds) * 2; n++)
		{
			const int b = n % ARRLEN(pad), button = pad[b].button, before = failed;
			const char *const *const bind = binds[n / ARRLEN(pad) % ARRLEN(binds)];
			const qboolean controller_used = n >= (int)(ARRLEN(pad) * ARRLEN(binds));
			const int key = !controller_used ? pad[b].key : (bind[1] || !bind[0]) ? button + alternate : button;
			led_t as_opened, want, led;

			Key_FreeBindings();
			Confirm(0, !controller_used, 0);

			for (int set = 0; set < 2; set++)
			{
				if (bind[set])
				{
					Key_SetBinding(button + set * alternate, bind[set]);
				}
			}

			OpenFor(open, cursor);
			as_opened = Led();

			for (int press = 0; press < 1 + (b > 1); press++)
			{
				M_Keydown(key);
				want = Led();
				PadRests();
			}

			OpenFor(open, cursor);
			joy_altselector_pressed = true;

			for (int press = 0; press < 1 + (b > 1); press++)
			{
				if (controller_used)
				{
					ButtonEvent(button, true);
					led = Led();
					ButtonEvent(button, false);
				}
				else
				{
					FingerDownOnNow(2, pad[b].zone);
					FrameAfter(0);
					PadEvents();
					led = Led();
				}

				PadRests();
			}

			CHECK(!memcmp(&led, &want, sizeof(led)));
			CHECK(joy_altselector_pressed && !keydown[button] && !keydown[button + alternate]);
			joy_altselector_pressed = false;
			presses++;
			acts += !controller_used && memcmp(&want, &as_opened, sizeof(want));

			if (failed != before)
			{
				printf("  %s, %s%s, bound to \"%s\" and \"%s\"\n", commands[i].name, pad[b].name,
					controller_used ? " of a controller" : "", bind[0] ? bind[0] : "", bind[1] ? bind[1] : "");
			}
		}
	}

	CHECK(menus == ncommands - 1);
	printf("menukey_test: the alternate set selected, %d menus, %d presses, %d of the touch pad's do something\n", menus,
		presses, acts);

	/* in the game the set counts, and each press has its release, also with a menu in between: for "Duck", which is Back,
	   and "Fire" */
	for (int n = 0; n < 2 * 2 * 2; n++)
	{
		const int button = (n & 1) ? K_TRIG_RIGHT : K_BTN_EAST, second = button + alternate, before = failed;
		const qboolean by_menu = (n & 2) != 0, late = n / 4;
		const int key = late ? button : second;

		M_ForceMenuOff();
		Confirm(0, true, 0);
		Key_FreeBindings();
		Key_SetBinding(button, "+movedown");
		Key_SetBinding(second, "+attack");
		bound[0] = '\0';

		/* pressed with the set selected, or before it is */
		joy_altselector_pressed = !late;
		ButtonEvent(button, true);
		joy_altselector_pressed = true;

		if (by_menu)
		{
			M_Menu_Main_f();
		}

		ButtonEvent(button, false);
		CHECK(!strcmp(bound, va(late ? "+movedown %d;-movedown %d;" : "+attack %d;-attack %d;", key, key)));
		CHECK(!keydown[button] && !keydown[second]);

		/* the next press in a menu counts at once, and the one after it in the game */
		if (!by_menu)
		{
			M_Menu_Main_f();
		}

		ButtonEvent(K_BTN_EAST, true);
		CHECK(!M_GetActiveMenu() && cls.key_dest == key_game);
		ButtonEvent(K_BTN_EAST, false);
		bound[0] = '\0';
		ButtonEvent(button, true);
		ButtonEvent(button, false);
		CHECK(!strcmp(bound, va("+attack %d;-attack %d;", second, second)) && joy_altselector_pressed);

		if (failed != before)
		{
			printf("  \"%s\", %s the set, lifted in %s\n", (n & 1) ? "Fire" : "Duck", late ? "pressed before" : "pressed in",
				by_menu ? "a menu" : "the game");
		}
	}

	/* in the console and in a chat message the set counts too; the message takes the press itself, so only the release has
	   its line */
	Key_SetBinding(K_BTN_EAST, "+movedown");
	Key_SetBinding(K_BTN_EAST_ALT, "+attack");

	for (int n = 0; n < 2; n++)
	{
		M_ForceMenuOff();
		cls.key_dest = n ? key_message : key_console;
		bound[0] = '\0';
		effects = 0;
		ButtonEvent(K_BTN_EAST, true);
		CHECK(keydown[K_BTN_EAST_ALT] && !keydown[K_BTN_EAST] && effects == n);
		ButtonEvent(K_BTN_EAST, false);
		CHECK(!strcmp(bound, va(n ? "-attack %d;" : "+attack %d;-attack %d;", K_BTN_EAST_ALT, K_BTN_EAST_ALT)));
		CHECK(!keydown[K_BTN_EAST_ALT] && joy_altselector_pressed);
	}

	/* a controller's release goes by the selector alone, as before */
	M_ForceMenuOff();
	Confirm(0, false, 0);
	joy_altselector_pressed = false;
	bound[0] = '\0';
	ButtonEvent(K_TRIG_RIGHT, true);
	joy_altselector_pressed = true;
	ButtonEvent(K_TRIG_RIGHT, false);
	CHECK(!strcmp(bound, va("+movedown %d;-attack %d;", K_TRIG_RIGHT, K_TRIG_RIGHT_ALT)));

	joy_altselector_pressed = false;
	Key_MarkAllUp();
	Key_FreeBindings();
	M_ForceMenuOff();
	Confirm(0, true, 0);
	video_real = false;
	num_video_set = 0;
	fake_state = SAVE_EMPTY;
	fake_named = false;
}

/*
 * In a wait for a button on the page of the alternate ones a button is bound
 * as its alternate, once: also where the selector is held and Key_Event has
 * made it that one before, which it has not where the button alone has a
 * binding. On the page of the first ones the selector counts for a controller
 * alone. Each button of a controller, and each of the pad's.
 */
static void
test_wait_for_an_alternate_button(void)
{
	static const char *const taken_names[] = { "none", "the first alone", "both" };
	const int alternate = K_JOY_FIRST_BTN_ALT - K_JOY_FIRST_BTN;

	OnGlass(&glasses[0]);

	for (int n = 0; n < alternate * 3 * 2 * 2 * 2; n++)
	{
		const int i = n / 24, taken = n / 8 % 3, button = K_JOY_FIRST_BTN + i, before = failed;
		const qboolean by_touch = n & 1, selected = (n & 2) != 0, first_page = (n & 4) != 0;
		const qboolean second = !first_page || (selected && !by_touch && taken != 1);

		Key_FreeBindings();
		Key_MarkAllUp();
		Confirm(0, by_touch, 0);

		if (taken)
		{
			Key_SetBinding(button, "+moveup");
		}

		if (taken == 2)
		{
			Key_SetBinding(button + alternate, "+attack");
		}

		OpenFor(first_page ? M_Menu_ControllerButtons_f : M_Menu_ControllerAltButtons_f, 3);
		M_Keydown(K_ENTER);
		CHECK(menukeyitem_bind);
		command[0] = '\0';
		no_name = 0;
		joy_altselector_pressed = selected;
		ButtonEvent(button, true);
		CHECK(!no_name && !menukeyitem_bind);
		CHECK(!strcmp(command, va("bind \"%s\" \"%s\"\n", gamepadbtns[i + second * alternate],
			(first_page ? controller_bindnames : controller_alt_bindnames)[2][0])));
		ButtonEvent(button, false);
		joy_altselector_pressed = false;

		if (failed != before)
		{
			printf("  %s of %s, the alternate set %s, %s bound, on the %s page\n", gamepadbtns[i], by_touch ? "the touch pad" :
				"a controller", selected ? "selected" : "not selected", taken_names[taken],
				first_page ? "first" : "second");
		}
	}

	no_name = 0;
	Key_FreeBindings();
	M_ForceMenuOff();
	Confirm(0, true, 0);
}

/* ---- FIX526 and FIX524: a wait for a key or a button that ends without one, and one whose page closes ---- */

/* a page whose bindings wait for a key, with the third of its actions (WaitRow) */
typedef struct
{
	const char *name;
	void (*open)(void);
	menuframework_s *menu;
	const char *command;
	int had[3];		/* keys of the action */
	int key, gets;	/* an answer, and the key that is bound for it */
	int not_taken[8];	/* keys that are none, up to a 0 */
	const char *asks;	/* the line under the page while it waits */
} waitpage_t;

#define ALT_OF(k) ((k) + K_JOY_FIRST_BTN_ALT - K_JOY_FIRST_BTN)
#define SELECTOR K_SHOULDER_LEFT	/* the button that is bound to +joyaltselector */

static const waitpage_t waitpages[] = {
	{ "keys", M_Menu_Keys_f, &s_keys_menu, "weapprev", { 'w', K_UPARROW, K_MOUSE2 }, K_MOUSE1, K_MOUSE1,
		{ K_ESCAPE, '`', '^', '~', K_BTN_SOUTH, K_BTN_EAST, ALT_OF(K_BTN_SOUTH) },
		"press a key or button for this action" },
	{ "multiplayer keys", M_Menu_Multiplayer_Keys_f, &s_multiplayer_keys_menu, "messagemode2",
		{ 'w', K_BTN_WEST, ALT_OF(K_BTN_WEST) }, K_MOUSE1, K_MOUSE1, { K_ESCAPE, '`', '^', '~' },
		"press a key or button for this action" },
	{ "buttons", M_Menu_ControllerButtons_f, &s_controller_buttons_menu, "+movedown",
		{ K_BTN_WEST, K_BTN_NORTH, K_DPAD_UP }, K_BTN_EAST, K_BTN_EAST,
		{ K_ESCAPE, K_ENTER, K_BACKSPACE, K_DEL, K_MOUSE1, 'w', '^' }, "press a button for this action" },
	{ "alternate buttons", M_Menu_ControllerAltButtons_f, &s_controller_buttons_menu, NULL,
		{ ALT_OF(K_BTN_WEST), ALT_OF(K_BTN_NORTH), ALT_OF(K_DPAD_UP) }, K_BTN_EAST, ALT_OF(K_BTN_EAST),
		{ K_ESCAPE, K_ENTER, K_BACKSPACE, K_DEL, K_MOUSE1, 'w', SELECTOR }, "press a button for this action" },
};

static const char *
WaitCommand(const waitpage_t *p)
{
	return p->command ? p->command : controller_alt_bindnames[2][0];
}

/* the buttons have a row above their actions, which says which set they are (TASK386) */
static int
WaitRow(const waitpage_t *p)
{
	return 2 + (p->menu == &s_controller_buttons_menu);
}

/* the page is open, with its set of buttons, it does not wait, and its line says so */
static qboolean
AtRest(const waitpage_t *p)
{
	return (p->menu != &s_controller_buttons_menu || s_controller_set_box.curvalue == !p->command) && cls.key_dest == key_menu && M_GetActiveMenu() == p->menu && !menukeyitem_bind && p->menu->statusbar &&
		strncmp(p->menu->statusbar, "press ", 6) && strstr(p->menu->statusbar, " clear");
}

/* it waits, and its line says so, in the next frame too */
static qboolean
Waits(const waitpage_t *p)
{
	FrameAfter(16);
	return M_GetActiveMenu() == p->menu && menukeyitem_bind && !strcmp(p->menu->statusbar, p->asks);
}

/* the line that the menu queued, as "bind" runs it: a name of no key binds nothing, as '^' does there */
static void
RunBind(void)
{
	static const int known[] = { 'w', K_UPARROW, K_MOUSE1 };
	char key[64], cmd[512];

	if (sscanf(command, "bind \"%63[^\"]\" \"%511[^\"]\"", key, cmd) == 2)
	{
		for (size_t i = 0; i < ARRLEN(known); i++)
		{
			if (!strcmp(key, Key_KeynumToString(known[i])))
			{
				Key_SetBinding(known[i], cmd);
			}
		}

		for (size_t i = 0; i < ARRLEN(gamepadbtns); i++)
		{
			if (!strcmp(key, gamepadbtns[i]))
			{
				Key_SetBinding(K_JOY_FIRST_BTN + (int)i, cmd);
			}
		}
	}

	command[0] = '\0';
}

/* every key's binding, and what config.cfg would get */
static const char *
AllBindings(void)
{
	static char all[16384];
	int len = snprintf(all, sizeof(all), "%s", kp_config());

	for (int k = 0; k < K_LAST; k++)
	{
		if (keybindings[k] && keybindings[k][0])
		{
			len += snprintf(all + len, sizeof(all) - len, "%d %s\n", k, keybindings[k]);
		}
	}

	return all;
}

/* the bindings from before the wait */
static char bound_before[16384];

/* the page as a player has it, over another one or alone, with n keys on its third action, and the wait begun: that
   changes no binding */
static void
BeginWait(const waitpage_t *p, int n, void (*under)(void))
{
	M_ForceMenuOff();
	menukeyitem_bind = false;	/* as OpenFor has it: a row is its own */
	Key_FreeBindings();
	Key_SetBinding(SELECTOR, "+joyaltselector");
	Key_SetBinding('p', "say hi");

	for (int i = 0; i < n; i++)
	{
		Key_SetBinding(p->had[i], WaitCommand(p));
	}

	snprintf(bound_before, sizeof(bound_before), "%s", AllBindings());

	if (under)
	{
		under();
	}

	p->open();
	PadRests();
	CHECK(AtRest(p));
	p->menu->cursor = WaitRow(p);
	command[0] = '\0';
	M_Keydown(K_ENTER);
	CHECK(Waits(p) && !command[0] && !strcmp(bound_before, AllBindings()));
}

/* the action has these keys and no other */
static qboolean
HasKeys(const waitpage_t *p, const int *keys, int n)
{
	int found = 0, all = 0;

	for (int k = 0; k < K_LAST; k++)
	{
		all += keybindings[k] && !strcmp(keybindings[k], WaitCommand(p));
	}

	for (int i = 0; i < n; i++)
	{
		found += keybindings[keys[i]] && !strcmp(keybindings[keys[i]], WaitCommand(p));
	}

	return all == n && found == n;
}

/* FIX526: with as many keys as an action can show, and one more, each end of a wait that gives it no new key */
static void
test_wait_ends_without_a_key(void)
{
	OnGlass(&glasses[0]);

	for (size_t i = 0; i < ARRLEN(waitpages); i++)
	{
		const waitpage_t *const p = &waitpages[i];

		for (int n = 0; n <= 3; n++)
		{
			for (int end = -4; end < (int)ARRLEN(p->not_taken) && (end < 0 || p->not_taken[end]); end++)
			{
				const int before = failed;

				BeginWait(p, n, NULL);

				switch (end)
				{
					case -4: CHECK(TapItem(p->menu, WaitRow(p))); break;
					case -3: CHECK(TapItem(p->menu, 1)); break;
					case -2: M_Tap(-1, -1); break;
					case -1: M_UnseenPress(K_BTN_EAST); break;	/* Back of the touch pad, on a look not shown */
					default: M_Keydown(p->not_taken[end]); break;
				}

				RunBind();
				CHECK(AtRest(p) && p->menu->cursor == WaitRow(p) && !strcmp(bound_before, AllBindings()) && HasKeys(p, p->had, n));

				if (failed != before)
				{
					printf("  %s, %d keys, end %d\n", p->name, n, end < 0 ? end : p->not_taken[end]);
				}
			}
		}
	}

	M_ForceMenuOff();
	Key_FreeBindings();
}

/* a new key takes the place of two and more, and joins one or none; BACKSPACE and DEL clear at once */
static void
test_wait_gets_a_key(void)
{
	OnGlass(&glasses[0]);

	for (int i = 0; i < (int)ARRLEN(waitpages) * 4 * 4; i++)
	{
		const waitpage_t *const p = &waitpages[i / 16];
		const int n = i / 4 % 4, way = i % 4, before = failed;

		BeginWait(p, n, NULL);

		if (way == 0)
		{
			const int both[] = { p->gets, p->had[0] };

			M_Keydown(p->key);
			RunBind();
			CHECK(AtRest(p) && HasKeys(p, both, (n == 1) ? 2 : 1));
		}
		else if (way == 1)
		{
			/* a key that the action has already: of two it is the one that stays */
			const int again = p->had[0];

			M_Keydown((again >= K_JOY_FIRST_BTN_ALT) ? again - ALT_OF(0) : again);
			CHECK(strstr(command, va("\"%s\"", Key_KeynumToString(again))));
			RunBind();
			CHECK(AtRest(p) && HasKeys(p, &again, 1));
		}
		else
		{
			M_Keydown(K_ESCAPE);
			M_Keydown((way == 2) ? K_BACKSPACE : K_DEL);
			CHECK(AtRest(p) && !command[0] && HasKeys(p, NULL, 0));
		}

		CHECK(!strcmp(keybindings['p'], "say hi") && !strcmp(keybindings[SELECTOR], "+joyaltselector"));

		if (failed != before)
		{
			printf("  %s, %d keys, way %d\n", p->name, n, way);
		}
	}

	M_ForceMenuOff();
	Key_FreeBindings();
}

/* every way in which a page that waits closes, or goes from the screen: what each of them does to the menus */
static void
ByServer(void (*what)(void))
{
	as_server = true;
	what();
	as_server = false;
}

static void
BackToThePage(const waitpage_t *p)
{
	for (int i = 0; i < 4 && M_GetActiveMenu() != p->menu; i++)
	{
		M_Keydown(K_ESCAPE);
	}
}

static void LeaveOff(const waitpage_t *p) { (void)p; M_ForceMenuOff(); }	/* the console, an error, a disconnect, a level's start, a quit */
static void LeaveOffByServer(const waitpage_t *p) { (void)p; ByServer(M_ForceMenuOff); }
static void LeaveByItsCommand(const waitpage_t *p) { p->open(); }
static void LeaveByItsCommandOfAServer(const waitpage_t *p) { ByServer(p->open); }
static void LeaveByThePageUnder(const waitpage_t *p) { (void)p; M_Menu_Options_f(); }
static void LeaveByThePageUnderOfAServer(const waitpage_t *p) { (void)p; ByServer(M_Menu_Options_f); }
static void LeaveUnderAnother(const waitpage_t *p) { M_Menu_Main_f(); BackToThePage(p); }
static void LeaveUnderAServersPage(const waitpage_t *p) { ByServer(M_Menu_Main_f); BackToThePage(p); }
static void LeaveUnderAnotherAndOpen(const waitpage_t *p) { M_Menu_Main_f(); p->open(); }
static void LeaveUnderAnotherAndOff(const waitpage_t *p) { (void)p; M_Menu_Main_f(); M_ForceMenuOff(); }

static void
LeaveForChat(const waitpage_t *p)
{
	(void)p;
	cls.key_dest = key_message;	/* messagemode, and its end */
	cls.key_dest = key_game;
}

static void
LeaveUnderAnotherWait(const waitpage_t *p)
{
	for (size_t i = 0; i < ARRLEN(waitpages); i++)
	{
		if (waitpages[i].menu != p->menu)
		{
			waitpages[i].open();
			CHECK(AtRest(&waitpages[i]));
			M_Keydown(K_ENTER);
			CHECK(Waits(&waitpages[i]));
		}
	}

	CHECK(m_menudepth == 4);	/* the two sets of buttons are one page */
	command[0] = '\0';
	M_Keydown(K_ESCAPE);	/* the wait of the page on top */
	BackToThePage(p);
}

static const struct { const char *name; void (*leave)(const waitpage_t *p); } leaves[] = {
	{ "every menu closed", LeaveOff },
	{ "every menu closed by a server's line", LeaveOffByServer },
	{ "its own command", LeaveByItsCommand },
	{ "its own command in a server's line", LeaveByItsCommandOfAServer },
	{ "the page under it opened", LeaveByThePageUnder },
	{ "the page under it opened by a server's line", LeaveByThePageUnderOfAServer },
	{ "another page over it, and back", LeaveUnderAnother },
	{ "a page over it by a server's line, and back", LeaveUnderAServersPage },
	{ "another page over it, and its command", LeaveUnderAnotherAndOpen },
	{ "another page over it, and every menu closed", LeaveUnderAnotherAndOff },
	{ "another page over it, seen no more", LeaveForChat },
	{ "the others over it, each with a wait, and back", LeaveUnderAnotherWait },
};

/* FIX524: whatever closes a page that waits, or covers it, the wait is over, with every binding as it was; and where the
   page is open again, by the player or by a server's line, its line says so and OK begins a new wait, which binds */
static void
test_wait_ends_with_its_page(void)
{
	OnGlass(&glasses[0]);

	for (int n = 0; n < (int)(ARRLEN(waitpages) * ARRLEN(leaves)) * 3 * 2; n++)
	{
		const waitpage_t *const p = &waitpages[n / 6 / ARRLEN(leaves)];
		const int way = n / 6 % ARRLEN(leaves), keys = n / 2 % 3, before = failed;
		const int gets[] = { p->gets, p->had[0] };

		BeginWait(p, keys, M_Menu_Options_f);
		CHECK(m_menudepth == 2);
		leaves[way].leave(p);
		/* over with the page, not only by the time it is open again; behind the chat's line the page has not closed */
		CHECK(leaves[way].leave == LeaveForChat || !menukeyitem_bind);
		CHECK(M_GetActiveMenu() != p->menu || cls.key_dest != key_menu || AtRest(p));

		for (int i = 0; i < 2 && (M_GetActiveMenu() != p->menu || cls.key_dest != key_menu); i++)
		{
			(n & 1) ? ByServer(p->open) : p->open();
		}

		CHECK(AtRest(p));

		/* a page that a server's line opened takes no key before it was seen (FIX523) */
		for (int i = 0; i < 3; i++)
		{
			FrameAfter(300);
		}

		CHECK(AtRest(p) && !command[0] && !strcmp(bound_before, AllBindings()));
		p->menu->cursor = WaitRow(p);
		M_Keydown(K_BTN_SOUTH);
		CHECK(Waits(p) && !command[0] && !strcmp(bound_before, AllBindings()));
		M_Keydown(p->key);
		RunBind();
		CHECK(AtRest(p) && HasKeys(p, gets, (keys == 1) ? 2 : 1));

		if (failed != before)
		{
			printf("  %s, %d keys: %s; opened again by %s\n", p->name, keys, leaves[way].name, (n & 1) ? "a server's line" : "the player");
		}
	}

	M_ForceMenuOff();
	Key_FreeBindings();
}

/* under the loading picture, or where each frame shows another look: the pad but for Back, and a tap on the current
   item, leave everything as it is */
static void
NothingElseActs(qboolean loading)
{
	menuframework_s *const m = M_GetActiveMenu();
	const int cursor = m ? m->cursor : 0, depth = m_menudepth, armed = menukeyitem_bind + 2 * menukeyitem_delete;
	const int video_writes = num_video_set;
	const qboolean box = Menu_PopupActive(&m_popup), picture = !look_changes;
	float x = viddef.width / 2, y = viddef.height / 2;

	CHECK(m);

	if (!m)
	{
		return;
	}

	effects = set_calls = 0;

	for (int zone = TZM_UP; zone <= TZM_BACK; zone++)
	{
		if (zone != TZM_BACK)
		{
			PressAndLift(zone, loading);
		}
	}

	if (m->nitems)
	{
		ItemAt(m, cursor, &x, &y);
	}

	FingerDownNow(1, x, y);
	FrameAfter(16);
	CHECK(!FingerUp(1));
	CHECK(picture == (cls.disable_screen != 0) && M_GetActiveMenu() == m && m->cursor == cursor && m_menudepth == depth);
	CHECK(armed == menukeyitem_bind + 2 * menukeyitem_delete && box == Menu_PopupActive(&m_popup));
	CHECK(!effects && num_video_set == video_writes && !command[0] && !removed[0]);
}

static void
OpenDeleteQuestion(void)
{
	M_Menu_LoadGame_f();
	s_loadgame_menu.cursor = 4;
	M_Keydown(K_DEL);
	CHECK(menukeyitem_delete);
}

static void
OpenBox(void)
{
	M_Menu_SaveGame_f();
	s_savegame_menu.cursor = 1;
	M_Keydown(K_ENTER);
	CHECK(Menu_PopupActive(&m_popup));
}

static void
OpenRunWarning(void)
{
	OpenVideoPage((const char *const[]){ "advanced...", "optimizer...", NULL });
	M_GetActiveMenu()->cursor = ItemNamed("run");
	M_Keydown(K_ENTER);
	CHECK(Warned(M_GetActiveMenu()->cursor));
}

static void
OpenFitWarning(void)
{
	OpenVideoPage((const char *const[]){ "MetalFX...", NULL });
	M_GetActiveMenu()->cursor = ItemNamed("fit 3D resolution");
	M_Keydown(K_ENTER);
	CHECK(Warned(M_GetActiveMenu()->cursor));
}

/* a page whose binding waits for a key */
static void
Wait(void (*open)(void))
{
	open();
	M_GetActiveMenu()->cursor = 2;
	M_Keydown(K_ENTER);
	CHECK(menukeyitem_bind);
}

static void WaitKeys(void) { Wait(M_Menu_Keys_f); }
static void WaitMultiplayerKeys(void) { Wait(M_Menu_Multiplayer_Keys_f); }
static void WaitButtons(void) { Wait(M_Menu_ControllerButtons_f); }
static void WaitAltButtons(void) { Wait(M_Menu_ControllerAltButtons_f); }

static void
OpenUpscaleRun(void)
{
	OpenUpscaleProgress();
	up_running = 1;
}

/* a run goes on while its page is closed */
static void
OpenMainInUpscaleRun(void)
{
	up_running = 1;
	M_Menu_Main_f();
}

/*
 * The loading picture stands until the level is there, for two minutes, or
 * for as long as a server says "loading", and Back is the only way out of a
 * menu for a player with touch alone. So it is where each frame shows another
 * look of the menu than the one before (FIX513). What it does in each menu
 * that a command opens, and in each state of one: it goes one step back, and
 * selects nothing, binds nothing and deletes nothing. The connection may be
 * gone by then. A run of the upscaler it ends under the picture alone, for
 * that is more than a step back: elsewhere it waits for the run's end.
 */
static void
test_back_on_an_unshown_look(void)
{
	/* the states in which the first press ends something and the page stays, then those in which it leaves it */
	static const struct { const char *name; void (*open)(void); qboolean stays; } states[] = {
		{ "the delete question", OpenDeleteQuestion, true }, { "a message box", OpenBox, true },
		{ "a wait for a key", WaitKeys, true }, { "a wait for a key, multiplayer", WaitMultiplayerKeys, true },
		{ "a wait for a button", WaitButtons, true }, { "a wait for a second button", WaitAltButtons, true },
		{ "textures being upscaled", OpenUpscaleRun, true },
		{ "the warning of \"run\"", OpenRunWarning, false }, { "the warning of \"fit 3D resolution\"", OpenFitWarning, false },
		{ "the main menu while textures are upscaled", OpenMainInUpscaleRun, false },
	};
	const int nstates = (int)ARRLEN(states);
	int walked = 0;

	OnGlass(&glasses[0]);
	fake_state = SAVE_GOOD;
	fake_named = true;

	for (int n = 0; n < (nstates + ncommands) * 3 * 2; n++)
	{
		const int state = n / 6, i = state - nstates, before = failed;
		const qboolean picture = n % 3 < 2, loading = n % 3 == 1;
		const char *const name = (i < 0) ? states[state].name : commands[i].name;
		const qboolean question = !strcmp(name, "menu_ (video, question)");	/* whose no puts the old mode back */
		menuframework_s *m;
		qboolean stays, runs, ends;
		int depth, video_writes;

		Confirm(n / 3 % 2, true, SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN);
		cls.state = ca_active;
		M_ForceMenuOff();
		num_video_set = up_running = up_cancels = 0;
		((i < 0) ? states[state].open : commands[i].open)();
		m = M_GetActiveMenu();
		stays = (i < 0) ? states[state].stays : menukeyitem_bind;
		runs = up_running;
		ends = runs && stays && picture;

		if (!m)
		{
			/* the video menu's command is a stub here, and "menu_ (video, question)" opens that page */
			CHECK(!strcmp(name, "menu_video"));
			continue;
		}

		PadRests();
		command[0] = removed[0] = '\0';
		look_changes = !picture;

		if (picture)
		{
			SCR_BeginLoadingPlaque();
			cls.state = loading ? ca_active : ca_disconnected;
		}

		FrameAfter(16);

		/* this one's box, "Searching for local servers", has an end */
		if (!stays && Menu_PopupActive(&m_popup))
		{
			NothingElseActs(loading);
			PressAndLift(TZM_BACK, loading);
			CHECK(M_GetActiveMenu() == m && !Menu_PopupActive(&m_popup));
		}

		NothingElseActs(loading);
		depth = m_menudepth;
		video_writes = num_video_set;

		/* a pin run drops Back as it drops every press */
		input_closed = true;
		PressAndLift(TZM_BACK, loading);
		input_closed = false;
		CHECK(M_GetActiveMenu() == m && m_menudepth == depth && up_running == runs && !up_cancels);
		CHECK((menukeyitem_bind || menukeyitem_delete || Menu_PopupActive(&m_popup)) == (stays && !runs));
		PressAndLift(TZM_BACK, loading);
		CHECK(m_menudepth == depth - !stays && !menukeyitem_bind && !menukeyitem_delete && !Menu_PopupActive(&m_popup));
		CHECK(!stays || M_GetActiveMenu() == m);
		CHECK(!command[0] && !removed[0] && !set_calls && (question || num_video_set == video_writes));
		CHECK(up_cancels == ends && up_running == (runs && !ends));
		up_running = 0;

		/* and so on, out of every menu under it, to the game, where the console button is */
		for (int step = 0; step < MAX_MENU_DEPTH && M_GetActiveMenu(); step++)
		{
			NothingElseActs(loading);
			depth = m_menudepth;
			PressAndLift(TZM_BACK, loading);
			CHECK(m_menudepth == depth - 1);
		}

		CHECK(!M_GetActiveMenu() && cls.key_dest == key_game && !command[0] && !removed[0]);
		CHECK(picture == (cls.disable_screen != 0));
		SCR_EndLoadingPlaque();
		look_changes = false;
		menuscale.value = SCALE;
		PadRests();
		walked++;

		if (failed != before)
		{
			printf("  Back %s, %s, joy_confirm %d%s\n", picture ? "under the loading picture" : "where each frame has another look",
				name, (int)confirm.value, loading ? ", \"loading\" in every turn" : "");
		}
	}

	printf("menukey_test: Back on a look that no frame had shown, %d walks\n", walked);
	M_ForceMenuOff();
	Confirm(0, true, SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN);
	video_real = false;
	num_video_set = 0;
	cls.state = ca_uninitialized;
	fake_state = SAVE_EMPTY;
	fake_named = false;
}

/* a key or a button pressed and let go */
static void
PressKey(int key)
{
	ButtonEvent(key, true);
	ButtonEvent(key, false);
}

/*
 * What a server's line brings up takes no key before the player has seen it,
 * and a frame under the loading picture shows them nothing (FIX523). Esc
 * leaves such a page at once, but a run of the upscaler it ends only as Back
 * on the touch pad does: on a page that they have seen, or under the picture.
 */
static void
test_page_that_a_server_brings_up(void)
{
	static const struct { int key; qboolean picture; } ways[] = {
		{K_ESCAPE, false}, {K_BTN_EAST, false}, {K_BTN_EAST, true}
	};

	Confirm(0, true, SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN);
	fake_state = SAVE_GOOD;
	cls.state = ca_active;
	cls.realtime = 5000;
	M_ForceMenuOff();
	command[0] = removed[0] = '\0';

	/* "menu_loadgame; loading" */
	as_server = true;
	M_Menu_LoadGame_f();
	SCR_BeginLoadingPlaque();
	as_server = false;
	CHECK(cls.disable_screen);

	for (int frame = -1; frame < 3; frame++)
	{
		/* a minute under the picture, then the level is there */
		cls.realtime += (frame < 0) ? 60000 : 16;

		if (frame >= 0)
		{
			SCR_EndLoadingPlaque();
			SCR_UpdateScreen();
		}

		PressKey(K_BACKSPACE);
		PressKey(K_ENTER);
		CHECK(!menukeyitem_delete && !removed[0] && !command[0] && M_GetActiveMenu() == &s_loadgame_menu);
		menukeyitem_delete = false;
	}

	cls.realtime += 251;
	SCR_UpdateScreen();
	PressKey(K_BACKSPACE);
	CHECK(menukeyitem_delete);
	M_ForceMenuOff();

	for (int i = 0; i < (int)ARRLEN(ways); i++)
	{
		const int key = ways[i].key;

		/* no frame has shown the player's own page, and it takes Esc */
		OpenUpscaleRun();
		up_cancels = 0;
		PressKey(key);
		CHECK(up_cancels == 1 && !up_running && M_UpscalePageShown());

		/* a server's line covers it and uncovers it */
		up_running = 1;
		up_cancels = 0;
		as_server = true;
		M_Menu_Main_f();
		M_Menu_Main_f();
		as_server = false;

		for (int frame = 0; frame < 3; frame++)
		{
			CHECK(M_UpscalePageShown());
			PressKey(key);
			CHECK(!up_cancels && up_running && M_UpscalePageShown());
			cls.realtime += 16;
			SCR_UpdateScreen();
		}

		if (ways[i].picture)
		{
			SCR_BeginLoadingPlaque();
		}
		else
		{
			cls.realtime += 251;
			SCR_UpdateScreen();
		}

		PressKey(key);
		CHECK(up_cancels == 1 && !up_running && M_UpscalePageShown());
		SCR_EndLoadingPlaque();

		/* with no run it is a step back, which waits for nothing */
		as_server = true;
		M_Menu_Main_f();
		M_Menu_Main_f();
		as_server = false;
		PressKey(key);
		CHECK(!M_UpscalePageShown() && OnTextures() && up_cancels == 1);
		M_ForceMenuOff();
	}

	cls.state = ca_uninitialized;
	fake_state = SAVE_EMPTY;
	up_cancels = 0;
}

/*
 * A server's "changing" with a menu open: the loading picture stands over
 * it, or, over a cinematic, in its place. A finger does nothing until a frame
 * has shown the menu again, but for Back, and a key does what it did.
 */
static void
test_loading_picture(int cinematic)
{
	menuframework_s *const m = &s_savegame_menu;
	float x, y;

	OnGlass(&glasses[0]);
	fake_state = SAVE_GOOD;
	cls.state = ca_active;

	for (int n = 0; n < 3 * 2 * 2; n++)
	{
		const int when = n % 3, before = failed;
		const qboolean by_pad = n / 3 % 2, asked = n / 6;

		cl.cinematictime = cinematic;
		M_Menu_SaveGame_f();
		PadRests();
		ItemAt(m, 6, &x, &y);
		m->cursor = 6;
		command[0] = '\0';

		for (int step = 0; step < 3; step++)
		{
			if (step == when)
			{
				if (by_pad)
				{
					FingerDownOnNow(1, TZM_OK);
				}
				else
				{
					FingerDownNow(1, x, y);
				}
			}

			if (step == 0)
			{
				/* the picture comes in the turn of the finger, before a frame */
				SCR_BeginLoadingPlaque();
				CHECK(cls.disable_screen);
				cl.cinematictime = 0;
			}
			else if (step == 1)
			{
				/* a finger during it, asked for the page or not */
				FrameAfter(16);

				if (asked)
				{
					FingerDownNow(3, x, y);
					CHECK(!FingerUp(3) && !command[0] && M_GetActiveMenu() == m);
				}

				SCR_EndLoadingPlaque();
				CHECK(!cls.disable_screen);
			}

			/* step 2: the picture is over, and no frame has shown the menu yet */
		}

		PadEvents();
		FrameAfter(16);
		PadEvents();
		CHECK(!FingerUp(1) && !command[0] && M_GetActiveMenu() == m);

		/* the menu is on the screen again */
		PadRests();

		if (by_pad)
		{
			TapOK();
		}
		else
		{
			CHECK(TapItem(m, 6));
		}

		CHECK(!strcmp(command, "save save5\n") && !M_GetActiveMenu());
		M_ForceMenuOff();

		if (failed != before)
		{
			printf("  a finger %s the loading picture, %s%s\n", when == 0 ? "before" : when == 1 ? "during" : "just after",
				by_pad ? "on OK" : "on the row", cinematic ? ", over a cinematic" : "");
		}
	}

	/* a tap and OK while it stands, and a key, which acts there as before */
	for (size_t k = 0; k < ARRLEN(other_keys); k++)
	{
		cl.cinematictime = cinematic;
		M_Menu_SaveGame_f();
		PadRests();
		SCR_BeginLoadingPlaque();
		FrameAfter(16);
		command[0] = '\0';
		m->cursor = 6;
		FingerDownNow(1, x, y);
		CHECK(!FingerUp(1));
		FingerDownOnNow(2, TZM_OK);
		FrameAfter(16);
		PadEvents();
		CHECK(!command[0] && M_GetActiveMenu() == m);
		M_Keydown(other_keys[k]);
		CHECK(!strcmp(command, "save save5\n") && !M_GetActiveMenu());
		SCR_EndLoadingPlaque();
		PadRests();
	}

	/* Back leaves the menu, under one line "loading" and with one in every turn, at once and when that has lasted longer
	   than one picture stands; also a press that began before the picture came; whatever "joy_confirm" says (FIX513) */
	for (int n = 0; n < 2 * 2 * 2 * 2; n++)
	{
		const qboolean every = n & 1, held = (n & 2) != 0, later = (n & 4) != 0;
		const int before = failed;

		Confirm(n / 8, true, SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN);
		cl.cinematictime = cinematic;
		M_Menu_Main_f();
		M_Menu_SaveGame_f();
		PadRests();
		m->cursor = 6;
		command[0] = removed[0] = '\0';

		if (held)
		{
			FingerDownOnNow(2, TZM_BACK);
		}

		SCR_BeginLoadingPlaque();
		cl.cinematictime = 0;
		FrameAfter(16);
		PadEvents();

		if (held)
		{
			PadRests();
		}
		else
		{
			/* 122 s: one line's picture has gone, and the menu is on the screen again */
			for (int s = 0; s < (later ? 122 : 0); s++)
			{
				FrameAfter(1000);

				if (every)
				{
					SCR_BeginLoadingPlaque();
				}
			}

			CHECK((cls.disable_screen != 0) == (every || !later));

			if (cls.disable_screen)
			{
				NothingElseActs(every);
			}

			PressAndLift(TZM_BACK, every);
		}

		CHECK(M_GetActiveMenu() == &s_main && !command[0]);
		PressAndLift(TZM_BACK, every);
		CHECK(!M_GetActiveMenu() && cls.key_dest == key_game && !command[0]);
		SCR_EndLoadingPlaque();
		M_ForceMenuOff();
		PadRests();

		if (failed != before)
		{
			printf("  Back under the loading picture%s, joy_confirm %d%s%s\n", held ? ", held before" : "", (int)confirm.value,
				every ? ", \"loading\" in every turn" : "", later ? ", after 122 s" : "");
		}
	}

	Confirm(0, true, SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN);
	cls.state = ca_uninitialized;
	cl.cinematictime = 0;
	fake_state = SAVE_EMPTY;
}

/* The client reads the fingers inside a server's "precache" as well (CL_RegisterSounds), and what they press is the
   player's there: the graphics preset is written as Back leaves its page, and a tap on "apply" applies */
static void
test_touch_in_a_servers_line(void)
{
	float x, y;

	OnGlass(&glasses[0]);
	num_video_set = restarts = 0;
	OpenVideoPage((const char *const[]){ NULL });
	VID_MenuRestarted();
	Slide("graphics preset", K_LEFTARROW);
	CHECK(num_video_set == 0 && Cvar_VariableValue("r_presentation") != 0);
	PadRests();
	SCR_BeginLoadingPlaque();
	FingerDownOnNow(2, TZM_BACK);
	FrameAfter(16);
	as_server = true;
	PadEvents();
	CHECK(as_server && !M_GetActiveMenu() && restarts == 1 && Cvar_VariableValue("r_presentation") == 0);
	as_server = false;
	SCR_EndLoadingPlaque();
	VID_MenuRestarted();
	PadRests();
	video_real = false;
	num_video_set = 0;

	Key_FreeBindings();
	Key_SetBinding(K_UPARROW, "+forward");
	kp_open(KEYPRESET_WASD);
	ItemAt(&s_keypreset_confirm_menu, 2, &x, &y);
	FingerDown(1, x, y);
	as_server = true;
	CHECK(FingerUp(1) && as_server);
	as_server = false;
	CHECK(M_GetActiveMenu() == &s_mousekeys_menu && !strcmp(Key_PlayerBinding('w'), "+forward"));
	M_ForceMenuOff();
	Key_FreeBindings();
}

/* what IN_Update does with a quit, cut out of sdl3.c by tests/check-video-menu.sh; the end of the engine is a count here */
static int quits;

static void
QuitEvent(void)
{
#define Com_Quit() quits++
	switch (0)
	{
		case 0:
#include "menukey_quit.inc"
	}
#undef Com_Quit
}

/* FIX513: a quit, Cmd+Q say, is the player's as well where it is read in such a line: it writes the graphics preset that
   the player had chosen, as each way out of the page does. A server's line that closes the page does not */
static void
test_quit_in_a_servers_line(void)
{
	for (int way = 0; way < 3; way++)
	{
		quits = num_video_set = restarts = 0;
		OpenVideoPage((const char *const[]){ NULL });
		VID_MenuRestarted();
		Slide("graphics preset", K_LEFTARROW);
		CHECK(num_video_set == 0 && Cvar_VariableValue("r_presentation") != 0);
		as_server = way > 0;

		if (way < 2)
		{
			QuitEvent();
		}
		else
		{
			M_ForceMenuOff();
		}

		CHECK(quits == (way < 2) && as_server == (way > 0) && !M_GetActiveMenu());
		CHECK((Cvar_VariableValue("r_presentation") != 0) == (way == 2));
		as_server = false;
		VID_MenuRestarted();
		video_real = false;
	}

	num_video_set = 0;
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
	test_tap_binding(&s_controller_buttons_menu, M_Menu_ControllerAltButtons_f);
	test_tap_greyed();
	test_tap_no_items();
	test_tap_from_before();
	test_tap_message_box();
	test_tap_server_found();
	test_tap_warning((const char *const[]){ "advanced...", "optimizer...", NULL }, "run", "optimize run optimized\n");
	test_tap_warning((const char *const[]){ "MetalFX...", NULL }, "fit 3D resolution", "optimize run fitted\n");
	test_tap_not_shown_yet();
	test_tap_scale_changed();
	test_tap_turned_same_scale();
	test_tap_turned();
	test_tap_scale_not_finite();
	test_tap_two_fingers();
	test_pad_before_the_page();
	test_pad_before_the_warning((const char *const[]){ "advanced...", "optimizer...", NULL }, "run", "optimize run optimized\n");
	test_pad_before_the_warning((const char *const[]){ "MetalFX...", NULL }, "fit 3D resolution", "optimize run fitted\n");
	test_pad_before_the_question();
	test_pad_from_the_game();
	test_pad_not_as_drawn();
	test_tap_between_the_keys();
	test_pad_does_what_it_is_named();
	test_pad_and_the_alternate_set();
	test_wait_for_an_alternate_button();
	test_wait_ends_without_a_key();
	test_wait_gets_a_key();
	test_wait_ends_with_its_page();
	test_box_went_by_itself();
	test_back_on_an_unshown_look();
	test_page_that_a_server_brings_up();
	test_loading_picture(0);
	test_loading_picture(1);
	test_touch_in_a_servers_line();
	test_quit_in_a_servers_line();
	test_ray_tracing_ways();
	test_video_left();
	test_video_select_moves_nothing();
	test_video_question();
	test_video_question_no_room();
	test_main_menu_under_video();

	for (int way = 0; way < 3; way++)
	{
		test_tap_new_list(way);
	}

	viddef = was;

	by_finger = true;
	test_delete_question(&s_loadgame_menu, M_Menu_LoadGame_f);
	test_delete_question(&s_savegame_menu, M_Menu_SaveGame_f);
	test_popup();
	by_finger = false;
}

/* FIX454: a menu that writes a cvar's text back when it closes or starts says whose it was when the menu opened,
   whatever has been written into the cvar since: the console can be over the menu, and a server's line can come */
static void
test_text_written_back(void)
{
	char map[] = "title\nbase1", model[] = "male", img[] = "grunt", want[64], *maps[] = { map };
	char *models[] = { model }, *imgs[] = { img };

	for (int server = 0; server < 2; server++)
	{
		const char *who = server ? "server" : "player";

		cvar_text = "text";
		cvar_server = server;
		written[0] = '\0';
		M_Menu_AddressBook_f();
		cvar_server = !server;
		M_ForceMenuOff();

		for (int i = 0; i < NUM_ADDRESSBOOK_ENTRIES; i++)
		{
			snprintf(want, sizeof(want), "adr%d=text %s\n", i, who);
			CHECK(strstr(written, want) != NULL);
		}

		cvar_server = server;
		written[0] = '\0';
		M_Menu_PlayerConfig_f();
		cvar_server = !server;
		s_modelname.data = models;
		s_skinnames[0].data = imgs;
		s_modelname.num = s_skinnames[0].num = 1;
		M_ForceMenuOff();
		s_modelname.num = s_skinnames[0].num = 0;
		snprintf(want, sizeof(want), "name=text %s\nskin=male/grunt %s\n", who, who);
		CHECK(!strcmp(written, want));

		cvar_server = server;
		written[0] = '\0';
		maplist.data = maps;
		maplist.num = 1;
		s_startmap_list.curvalue = 0;	/* not where the taps of another test left it */
		M_Menu_StartServer_f();
		cvar_server = !server;
		StartServerActionFunc(NULL);
		maplist.num = 0;
		snprintf(want, sizeof(want), "hostname=text %s\n", who);
		CHECK(!strcmp(written, want));
		M_ForceMenuOff();
	}

	/* the names of a model and a skin are those of files, which a server can send: a model whose name is no single
	   word to a line, or a skin's image with a '$', a ';' or a line break in its name, is a server's: a ';' ends a
	   line too. A blank in the image's name is not: the model's name and the '/' are before it, so it starts no
	   command */
	static const struct { char mdl[16], img[16]; const char *who; } skins[] = {
		{ "male", "gr-unt_1", "player" }, { "male", "agent smith", "player" }, { "male", "a\xc3\xa9t", "player" },
		{ "male", "$t", "server" }, { "male", "a$t", "server" }, { "male", "a;t", "server" },
		{ "male", "a\nt", "server" }, { "male", "a\rt", "server" }, { "$t", "grunt", "server" },
		{ "a$t", "grunt", "server" }, { "a t", "grunt", "server" }, { "a\tt", "grunt", "server" },
		{ "a\xc3\xa9t", "grunt", "server" },
	};

	/* twice: over a skin of the player's, and one picked over a server's, which is the player's too (FIX443) */
	for (size_t n = 0; n < 2 * sizeof(skins) / sizeof(skins[0]); n++)
	{
		const size_t i = n / 2;

		cvar_server = n % 2;
		written[0] = '\0';
		M_Menu_PlayerConfig_f();
		s_player_skin_box.generic.touched = n % 2;
		models[0] = (char *)skins[i].mdl;
		imgs[0] = (char *)skins[i].img;
		s_modelname.data = models;
		s_skinnames[0].data = imgs;
		s_modelname.num = s_skinnames[0].num = 1;
		M_ForceMenuOff();
		s_modelname.num = s_skinnames[0].num = 0;
		snprintf(want, sizeof(want), "name=text %s\nskin=%s/%s %s\n", (n % 2) ? "server" : "player", skins[i].mdl,
			skins[i].img, skins[i].who);
		CHECK(!strcmp(written, want));
	}

	cvar_text = "";
	cvar_server = false;
}

/* TASK335: the rows of "Deathmatch flags" that a running game takes later than at once say when (the readers are in
   docs/menus/AUDIT.md), and no other row has a line of its own */
static void
test_deathmatch_flags_say_when(void)
{
	static const struct { const char *row, *when; } later[] = {
		{ "allow powerups", "next map" }, { "allow health", "next map" }, { "allow armor", "next map" },
		{ "infinite ammo", "next map" }, { "fixed FOV", "next spawns" }
	};
	int said = 0;

	M_Menu_DMOptions_f();
	CHECK(M_GetActiveMenu() == &s_dmoptions_menu && s_dmoptions_menu.nitems >= 14);

	for (int i = 0; i < s_dmoptions_menu.nitems; i++)
	{
		const menucommon_s *it = s_dmoptions_menu.items[i];
		const char *when = NULL;

		for (size_t k = 0; k < sizeof(later) / sizeof(later[0]); k++)
		{
			when = !strcmp(it->name, later[k].row) ? later[k].when : when;
		}

		CHECK(when ? (it->statusbar && strstr(it->statusbar, when)) : !it->statusbar);
		said += when != NULL;
	}

	CHECK(said == 5);
	M_ForceMenuOff();
}

#include "menuchoices.h"
#include "menuwalk.h"
#include "menurows.h"
#include "menupreview.h"
#include "menupads.h"

int
main(void)
{
	viddef.width = 640 * SCALE;
	viddef.height = 360 * SCALE;
	cls.realtime = 5000;

	/* first, as in the client: the pages of saved games take keys in the game directory of M_Init (FIX517) */
	test_init_keeps_preset_save();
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
	test_keypresets();
	test_keypreset_leaving(0);
	test_keypreset_leaving(1);
	test_keypreset_leaving(2);
	test_keypreset_outdated();
	test_keypreset_server();
	test_keypreset_room();
	test_keypreset_restart();
	test_keypreset_server_text();
	test_keypreset_first_row();
	test_keypreset_under_controls();
	test_pinch_unshown();
	test_names_in_commands();
	test_turn_with_a_menu_open();
	test_places_of_the_items();
	test_turn_with_the_pad_over_a_menu();
	test_taps();
	test_text_written_back();
	test_deathmatch_flags_say_when();
	test_choices_from_the_main_menu();
	test_walk_of_every_platform();
	walk_bare = -1;
	test_rows();
	test_pads();
	test_preview();

	for (int draw = 0; draw < 2; draw++)
	{
		test_page_under(&s_loadgame_menu, M_Menu_LoadGame_f, M_Menu_SaveGame_f, draw);
		test_page_under(&s_savegame_menu, M_Menu_SaveGame_f, M_Menu_LoadGame_f, draw);
	}

	printf("menukey_test: %d checks, %d failed\n", checks, failed);

	return failed != 0;
}
