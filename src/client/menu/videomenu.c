/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * This is the refresher dependend video menu. If you add a new
 * refresher this menu must be altered.
 *
 * =======================================================================
 */

#include "../../client/header/client.h"
#include "../../client/menu/header/qmenu.h"
#include "header/qmenu.h"
#include "header/vidrules.h"
#include "../header/md5import.h"
#include "../header/perfdisplay.h"
#include "../header/upscale.h"
#include "header/optimize.h"
#include "header/optsearch.h"
#include "../refresh/metal/common/rm_ab_value.h"

extern void M_ForceMenuOff(void);
extern const char *Default_MenuKey(menuframework_s *m, int key);
extern void Default_MenuDraw(menuframework_s *m);
void M_Menu_Video_f(void);

static cvar_t *r_mode;
static cvar_t *vid_displayindex;
static cvar_t *r_hudscale;
static cvar_t *r_consolescale;
static cvar_t *r_menuscale;
static cvar_t *crosshair_scale;
extern cvar_t *scr_viewsize;
extern cvar_t *vid_fullscreen;
extern cvar_t *vid_renderer;
static cvar_t *r_vsync;

static menuframework_s s_video_menu;
static menuframework_s s_hdr_menu, s_mfx_menu, s_adv_menu;	/* the pages behind "HDR...", "MetalFX..." and "advanced..." */
static menuaction_s s_adv_action;

static menulist_s s_gfx_list;   /* the graphics preset (TASK354) */
static menulist_s s_mode_list;
static menulist_s s_uiscale_list;
static menuslider_s s_brightness_slider;
static menuslider_s s_fov_slider;
/* Every renderer-specific item is always in the menu, greyed with its
   reason when the renderer does not have it (vidrules.c). */
static menuslider_s s_intensity_slider;
static menuslider_s s_overbrightbits_slider;
static menuslider_s s_minlight_slider;
static menulist_s s_colorlight_list;
static menulist_s s_mfx_list;          /* TASK389: "MetalFX..." on the video page */
static menulist_s s_mfx_scaler_list;
static menulist_s s_mfx_scale_list;
static menuseparator_s s_size_line;    /* TASK375: the size the 3D view is drawn at */
static menulist_s s_denoiser_list;
static menulist_s s_colorspace_list;   /* TASK121: metal_colorspace */
static menulist_s s_hdr_list;          /* TASK196 (HD5): r_hdr, live; "HDR..." on the video page */
static menuslider_s s_hdr_peak_slider; /* TASK196 (HD5): r_hdr_peak, live */
static menulist_s s_fs_box;
static menulist_s s_vsync_list;
static menulist_s s_af_list;
static menulist_s s_filter_list;
static menuaction_s s_apply_action;

// --------

#define NUMMODES 33

typedef struct
{
	int modenum;
	char *modestr;
} mode;

// Sorted by string.
static mode modes[] = {
	{ 0, "[320 240   ]" },
	{ 1, "[400 300   ]" },
	{ 2, "[512 384   ]" },
	{ 3, "[640 400   ]" },
	{ 4, "[640 480   ]" },
	{ 5, "[800 500   ]" },
	{ 6, "[800 600   ]" },
	{ 7, "[960 720   ]" },
	{ 8, "[1024 480  ]" },
	{ 9, "[1024 640  ]" },
	{ 10, "[1024 768  ]" },
	{ 11, "[1152 768  ]" },
	{ 12, "[1152 864  ]" },
	{ 13, "[1280 800  ]" },
	{ 14, "[1280 720  ]" },
	{ 15, "[1280 960  ]" },
	{ 16, "[1280 1024 ]" },
	{ 17, "[1366 768  ]" },
	{ 18, "[1440 900  ]" },
	{ 32, "[1600 900  ]" },
	{ 19, "[1600 1200 ]" },
	{ 20, "[1680 1050 ]" },
	{ 21, "[1920 1080 ]" },
	{ 22, "[1920 1200 ]" },
	{ 23, "[2048 1536 ]" },
	{ 24, "[2560 1080 ]" },
	{ 25, "[2560 1440 ]" },
	{ 26, "[2560 1600 ]" },
	{ 27, "[3440 1440 ]" },
	{ 28, "[3840 1600 ]" },
	{ 29, "[3840 2160 ]" },
	{ 30, "[4096 2160 ]" },
	{ 31, "[5120 2880 ]" }
};

static int
GetModePos(int modenum)
{
	for (int i = 0; i < ARRLEN(modes); i++)
	{
		if (modes[i].modenum == modenum)
		{
			return i;
		}
	}

	return 3;
}

// --------

static int
GetCustomValue(menulist_s *list)
{
	static menulist_s *last;
	static int i;

	if (list != last)
	{
		last = list;
		i = list->curvalue;
		do
		{
			i++;
		}
		while (list->itemnames[i]);
		i--;
	}

	return i;
}

static void VideoMenu_Init(void);
static void LeaveMark(const menucommon_s *item, const char *cvar, qboolean servers);
static const char *Shown(const char *cvar);

/* what a setting holds for the player: the value in force, but for one that the engine has lent, for "measure speed" say,
   that which comes back. So a row stays where the player moved it (FIX548) */
static const char *
Held(const char *cvar)
{
	return Cvar_AfterLoan(cvar, NULL, NULL);
}

static float
HeldValue(const char *cvar)
{
	return (float)atof(Held(cvar));
}

/* and its writer */
static int
HeldBy(const char *cvar)
{
	int whose;

	Cvar_AfterLoan(cvar, &whose, NULL);
	return whose;
}

/* the text of Shown as a number */
static float
ShownValue(const char *cvar)
{
	return (float)atof(Shown(cvar));
}

#define CUSTOM_MODE_NAME "[Custom    ]"
#define AUTO_MODE_NAME   "[Auto      ]"

// See filter_names in TexturesItems()
static const char *gl_filter_list[] = {
	"GL_NEAREST",	// pixelated
	"GL_LINEAR",	// linear
	"GL_LINEAR_MIPMAP_NEAREST",	// standard
	"GL_LINEAR_MIPMAP_LINEAR"	// trilinear
};

static const int gl_filter_list_len = ARRLEN(gl_filter_list);

static void
ApplyFilter(void* unused)
{
	if (VidRules_Renderer(VID_RunningRenderer()) == VIDREF_METAL && s_filter_list.curvalue < gl_filter_list_len)
	{
		const qboolean servers = HeldBy("gl_texturemode");

		Cvar_SetByPlayer("gl_texturemode", gl_filter_list[s_filter_list.curvalue]);
		LeaveMark(&s_filter_list.generic, "gl_texturemode", servers);
	}
}

/*
 * The modes of MetalFX the GPU has, r_metalfx_modes, as the renderer
 * says, read each time that it is asked for. It greys items, and it picks
 * what a preset, the scaler's step and "presentation" write and save as
 * the player's. So a server's line may write neither it nor
 * r_rt_available (cvar_playeronly); over the player's the renderer puts
 * its own back as it draws. A value that is not a mask counts as none (0,
 * which no renderer publishes: the presentation and the presets read it as
 * not known).
 */
static int
MetalModeMask(void)
{
	return VidRules_ModeMask(Cvar_VariableValue("r_metalfx_modes"));
}

/*
 * The renderer the menu was built for, the one that runs (VID_RunningRenderer):
 * every item's greying, value and cvar name belong to it. vid_renderer may
 * name another: "apply" writes it first, and a static build never does.
 */
static char s_built_renderer[32];

/* the tuning screen's debug view: the first of VidRules_DebugView's views whose cvar is set, 0 for none */
static int
DebugViewChosen(void)
{
	for (int v = 1; v < VidRules_NumDebugViews(); v++)
	{
		if (HeldValue(VidRules_DebugView(v)) != 0)
		{
			return v;
		}
	}
	return 0;
}

/*
 * TASK190 slice 3: the r_metalfx the presentation reads in place of the
 * player's (Retro off, Ray traced its temporal scaler, or off where the
 * GPU has none), with the scaler item's reason; -1 when it is the player's.
 */
/*
 * TASK260: r_rt_denoiser as the renderer has it, 1 (bilateral) while the
 * cvar is not there yet (the ray-tracing code creates it)
 */
static float
DenoiserValue(void)
{
	return Shown("r_rt_denoiser")[0] ? ShownValue("r_rt_denoiser") : 1.0f;
}

/* FIX416: the renderer's answer to RM_RTSun_SkyOk for the map in view; 1 where it has not said (no Metal, no map) */
static int
SunSky(void)
{
	return Cvar_VariableString("r_rt_sun_sky")[0] ? (Cvar_VariableValue("r_rt_sun_sky") != 0.0f) : 1;
}

/*
 * TASK266: whether one of the four effect switches is wanted as the renderer reads them (rm_rtfx_wanted: RM_Effect's
 * A/B side and presentation, rm_rt_wanted), ab being r_rt_ab; *over as VidRules_EffectsWanted's; *abwhy (when not
 * NULL) VidRules_EffectsOffByAB's reason
 */
static int
EffectsWanted(int available, float pres, const char *ab, int *over, const char **abwhy)
{
	float sw[VIDTUNE_ACCUM_ROWS];

	for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
	{
		sw[k] = ShownValue(VidRules_RTControl(k)->cvar);
	}
	if (abwhy)
	{
		*abwhy = VidRules_EffectsOffByAB(s_built_renderer, available, pres, ab, sw, SunSky());
	}
	return VidRules_EffectsWanted(s_built_renderer, available, pres, ab, sw, over, SunSky());
}

/* TASK266: whether a development view is asked as the renderer's rm_rtfx_show_asked counts it (its effect wanted) */
static int
ViewAsked(int available, float pres, const char *ab)
{
	for (int v = 0; v < VIDRT_NUM_VIEWS; v++)
	{
		if (VidRules_ViewAsked(v, s_built_renderer, available, pres, ab, HeldValue(VidRules_ViewSwitch(v)),
				HeldValue(VidRules_ViewCvar(v)), SunSky()))
		{
			return 1;
		}
	}
	return 0;
}

static int
MetalFXDecided(const char **why)
{
	const int available = (Cvar_VariableValue("r_rt_available") != 0);
	const float pres = ShownValue("r_presentation");
	const char *ab = Cvar_VariableString("r_rt_ab");

	/* TASK260, TASK266: the denoised scaler while an effect is wanted and no development view is asked */
	return VidRules_MetalFXDecidedDn(s_built_renderer, available, pres, MetalModeMask(),
			ShownValue("r_metalfx_scale"), ViewAsked(available, pres, ab), DenoiserValue(),
			EffectsWanted(available, pres, ab, NULL, NULL), why);
}

/* Greys an item with its reason, or enables it with its note. */
static void
SetRule(menucommon_s *item, viditem_t id, int scaler)
{
	const vidrule_t rule = VidRules_Item(id, s_built_renderer, MetalModeMask(), scaler);

	if (rule.enabled)
	{
		item->flags &= ~QMF_GRAYED;
	}
	else
	{
		item->flags |= QMF_GRAYED;
	}

	item->statusbar = rule.text;
}

/*
 * TASK335 slice D: how a change on these pages reaches the renderer.
 * VidRules_Applies decides it for each cvar. A list writes its cvar through
 * ItemWrite as it moves, a slider writes its own and calls SliderChanged.
 * Where the renderer reads the value only as it starts, the item is marked,
 * and LeavePage, the close hook of its page, restarts the renderer: once
 * for all of them (LeaveRestart), and only when the value is another one
 * than the player found and than the renderer runs with. A value that the
 * renderer does not take is put back, and the menu says so
 * (VID_MenuRestarted, NowCheck). Only an item marks a value: one that the
 * console, a configuration file or a server set restarts nothing.
 */
typedef struct { float value; int servers; cvar_own_t own; } was_t;	/* a cvar's value, whose it is, a TEXT_*, and the player's own under a server's */
typedef struct
{
	was_t opened;	/* as the player found it when the video page opened */
	was_t running;	/* as the running renderer started with it */
	const menucommon_s *item;	/* the item the player changed it with; NULL: none, and nothing waits */
	qboolean waits;	/* the restart that is asked for has it: */
	float want;	/* the player's value */
	qboolean took;	/* the value was a server's until an item wrote it, and no line of the player's has written it since: */
	float set;	/* what the pages wrote last (VID_MenuTick) */
} leave_t;

static leave_t s_leave[VIDLEAVE_NUM];
static char s_leave_renderer[32];	/* the renderer that the restart starts again; empty: "apply" chose one, or no restart */
static qboolean s_leave_servers;	/* a server chose it */
static qboolean s_video_open;	/* the video page is open, or under the page that is */
static struct { const char *cvar, *label; float want; was_t old; qboolean took;
	qboolean drawn;	/* a line has drawn it since: another value may be the renderer's */
} s_now;	/* a change for the renderer's next frame */
static char s_said[384];	/* what was put back */
static qboolean s_said_due;	/* and the player has not been told */

/* the lists that wait, for "apply" or for the page to be left (gfx), where the player moved them (else -1): kept while
   VideoMenu_Init builds the pages again */
typedef struct { int gfx, found, mode, fullscreen; } choices_t;
static choices_t s_kept, s_built;	/* s_built: the lists as VideoMenu_Init built them */
static qboolean s_kept_on;	/* over one more restart: s_kept is as it was before the first */

static int s_gfx_found;	/* the preset in force when the page was opened, or written since: an item that writes at once may
							   end it, and its other values are still taken back from a server (GfxReclaim) */

/*
 * TASK335 slice E: "apply" with another video mode or fullscreen
 * is a try, for the picture may be gone with it. Once the renderer has
 * restarted, a page asks whether to keep it (AskOpen), and whatever closes
 * that page is a no, the end of its time too (VID_MenuTick); only its "keep"
 * is a yes. After a no, and when the renderer did not start or did not take
 * it (TryRefused), the three cvars are as the renderer ran with them before,
 * each with its writer. Until the yes config.cfg gets those
 * (VID_MenuHoldScreen).
 */
#define TRY_SECONDS 15
typedef struct { char value[64]; int servers; cvar_own_t own; } screen_t;	/* the same for one of the three */
static screen_t s_ran[VIDSCREEN_NUM];	/* as the running renderer started with them */
static struct
{
	enum { TRY_NONE, TRY_START, TRY_ASK } state;	/* START: the restart is asked for; ASK: the page is open */
	screen_t old[VIDSCREEN_NUM];
	char want[VIDSCREEN_NUM][64];
	qboolean chosen[VIDSCREEN_NUM];	/* the items that the player changed */
	qboolean held[VIDSCREEN_NUM];	/* TryHolds in the last frame: what a restart writes after it is the engine's */
	char renderer[32];	/* the renderer that ran before */
	qboolean preset;	/* a graphics preset was written with it, which is no part of the try */
	int until;	/* cls.realtime at the end of the time; 0 before the page's first frame */
} s_try;

#define GFX_SAVELEN 544     /* vid_preset_saved: the preset's word and 512 of values, where the 13 rows need 358 at most
							   (gfxback_the_longest_save_fits) */

/* a preset that is written and waits for its restart: each cvar of its row as it was before, and what was written there,
   if anything was. It all goes back when another library runs after it (GfxRefused). Where Metal does not start the game
   ends before that, and the configuration keeps the preset, with the player's own values in vid_preset_saved: no preset
   is known that stops Metal. */
static struct
{
	qboolean waits;
	int found;	/* s_gfx_found, */
	char save[GFX_SAVELEN];	/* and vid_preset_saved, as they were before it */
	screen_t old[VIDGFX_ROWS];
	char want[VIDGFX_ROWS][VIDGFX_VALUELEN];
} s_gfx_try;
static unsigned s_gfx_own;	/* a bit for each row whose item the player moved since they moved the preset's list */
static int s_gfx_moved;	/* they moved that list since the page was built: the preset it opened with can be chosen again */

static int GfxChosen(void);
static void GfxForPage(void);
static int GfxLeave(void);
static void VideoShow(void);
static qboolean GfxRefused(qboolean failed);
static qboolean GfxReclaim(void);
static void PagesRefresh(void);
static qboolean GfxActs(const menucommon_s *item);
static qboolean GfxNeeds(const vidgfx_row_t *r, qboolean same);
static qboolean GfxReclaims(int *look, int *hdr);
static int GfxLookChosen(int p);
static unsigned GfxSeen(void);
static void GfxSpeedRule(void);
static void StarsShow(void);
static void ApplyRule(void);
static void TexturesTick(void);
static void RTSetRule(menucommon_s *item, vidrule_t rule);
static int ListedValue(const char *const *names, int i);
static menuaction_s s_gfx_restore;	/* "go back to" */
static menuaction_s s_gfx_fit;	/* "fit 3D resolution" */
static menuaction_s s_gfx_speed;	/* "measure speed" */
static int s_gfx_fit_armed, s_gfx_speed_armed;
static const menuaction_s *s_gfx_full;
static void TexturesRules(void);
#define LEAVE_ENDS_RUN "leaving restarts and ends the run"

static choices_t
ChoicesKeep(void)
{
	return (choices_t){ GfxChosen(), s_gfx_found,
		(s_mode_list.curvalue != s_built.mode) ? s_mode_list.curvalue : -1,
		(s_fs_box.curvalue != s_built.fullscreen) ? s_fs_box.curvalue : -1 };
}

static qboolean
Differs(float a, float b)
{
	return !(fabsf(a - b) < 1e-4f);
}

static was_t
Was(const char *cvar)
{
	was_t was = { HeldValue(cvar) };

	Cvar_AfterLoan(cvar, &was.servers, &was.own);
	return was;
}

/* the settings that the player moved since the video page was opened, on it and on the pages behind it. Each row that writes
   one notes it (MineNote): vidpage_every_row_keeps_the_players_choice finds a row that does not, and
   vidpage_every_row_in_one_visit that there is room for all */
static struct { const char *cvar; const menucommon_s *item; } s_mine[64];
static int s_nmine;

/* the server's value is there again in the place of what the player moved cvar to: as if they had not moved it, so that leaving
   the video page (MineLeave) writes nothing over it, not the own value under it either */
static void
MineForget(const char *cvar)
{
	for (int i = 0; i < s_nmine; i++)
	{
		if (!strcmp(s_mine[i].cvar, cvar))
		{
			s_mine[i] = s_mine[--s_nmine];
			return;
		}
	}
}

/* The value with its writer. A server's is not put back over one that is the player's by now ("go back to", a
   line of their own), only over an item's that took the cvar from the server: took (FIX158, FIX443). */
static qboolean
PutBack(const char *cvar, was_t old, qboolean took)
{
	char text[64];

	if (old.servers && !took && !HeldBy(cvar))
	{
		return false;
	}
	Cvar_NumberText(text, sizeof(text), old.value);
	Cvar_PutBackAfterLoan(cvar, text, old.servers, &old.own);
	if (old.servers)
	{
		MineForget(cvar);
	}
	return true;
}

/* NULL for a cvar that no renderer reads only as it starts */
static leave_t *
LeaveRow(const char *cvar)
{
	for (int i = 0; i < VIDLEAVE_NUM; i++)
	{
		if (!strcmp(cvar, VidRules_LeaveCvar(i)))
		{
			return &s_leave[i];
		}
	}
	return NULL;
}

static void
MineNote(const menucommon_s *item, const char *cvar)
{
	int i = 0;

	while (i < s_nmine && strcmp(s_mine[i].cvar, cvar))
	{
		i++;
	}
	if (i < ARRLEN(s_mine))
	{
		s_mine[i].cvar = cvar;
		s_mine[i].item = item;
		s_nmine = Q_max(s_nmine, i + 1);
	}
}

/* the player moved item, also when that wrote nothing: its value stands, over a preset picked before (GfxLeave);
   servers: the value before it was a server's */
static void
LeaveMark(const menucommon_s *item, const char *cvar, qboolean servers)
{
	MineNote(item, cvar);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		if (!strcmp(cvar, VidRules_GfxRow(i)->cvar))
		{
			s_gfx_own |= 1u << i;
		}
	}
	if (VidRules_Applies(cvar, s_built_renderer) == VIDAPPLY_LEAVE)
	{
		leave_t *l = LeaveRow(cvar);

		/* set back to what it was, it is no change, and does not wait */
		l->want = l->set = HeldValue(cvar);
		l->took |= servers;
		/* the player chose the number that a server had written: it is theirs, there too */
		if (!HeldBy(cvar))
		{
			l->opened.servers = Differs(l->want, l->opened.value) ? l->opened.servers : TEXT_PLAYER;
			l->running.servers = Differs(l->want, l->running.value) ? l->running.servers : TEXT_PLAYER;
		}
		l->item = (Differs(l->want, l->opened.value) && Differs(l->want, l->running.value)) ? item : NULL;
		l->waits = l->waits && l->item;
	}
}

static void
SliderChanged(void *self)
{
	const menuslider_s *s = (const menuslider_s *)self;

	LeaveMark(&s->generic, s->cvar, s->by_server);
}

/* the player moved item: its cvar is written here, there and then, and is theirs, also over a server's value (FIX443) */
static void
ItemWrite(const menucommon_s *item, const char *cvar, float value)
{
	const qboolean servers = cvar && HeldBy(cvar);

	if (!cvar)
	{
		return;
	}
	if (VidRules_Applies(cvar, s_built_renderer) == VIDAPPLY_NOW)
	{
		if (!s_now.cvar || strcmp(s_now.cvar, cvar))
		{
			s_now.old = Was(cvar);
			s_now.took = false;
		}
		s_now.took |= servers;
		s_now.cvar = cvar;
		s_now.label = item->name;
		s_now.want = value;
		s_now.drawn = false;
	}
	Cvar_SetValueByPlayer(cvar, value);
	LeaveMark(item, cvar, servers);
}

static char s_run_line[192];	/* what RunLine keeps for after a restart */
static qboolean s_restarts;	/* a restart that these pages asked for has not run yet */

/* that line, once the restart has run and there is room for all of it */
static void
RunKept(void)
{
	if (s_run_line[0] && !s_restarts && Cbuf_Fits(strlen(s_run_line) + 1))
	{
		Cbuf_AddText(s_run_line);
		s_run_line[0] = '\0';
	}
}

/* every page closes and line, the player's, is queued: a play of the optimizer's. Where closing them restarts the
   renderer, only once that has run (VID_MenuRestarted): the play would end the level under the restart, which loads
   it again, and borrow the settings that the restart is for */
static void
RunLine(const char *line)
{
	M_ForceMenuOff();
	if (s_restarts)
	{
		Q_strlcpy(s_run_line, line, sizeof(s_run_line));
		return;
	}
	Cbuf_AddText(line);
}

/* the one place of these pages that restarts the renderer; it starts at the next frame */
static void
LeaveRestart(void)
{
	for (int i = 0; i < VIDLEAVE_NUM; i++)
	{
		leave_t *l = &s_leave[i];
		const float now = HeldValue(VidRules_LeaveCvar(i));

		if (l->item && Differs(now, l->running.value))
		{
			l->waits = true;
			l->want = now;
		}
	}
	Q_strlcpy(s_leave_renderer, strcmp(vid_renderer->string, s_built_renderer) ? "" : s_built_renderer,
		sizeof(s_leave_renderer));
	s_leave_servers = Cvar_ServerWrote("vid_renderer");
	s_restarts = true;
	VID_Restart_f();
}

/* item, any for NULL, of page, of any page for NULL, has a value that the renderer does not run, and no restart was asked
   for with it */
static qboolean
LeaveWaits(const menuframework_s *page, const menucommon_s *item)
{
	for (int i = 0; i < VIDLEAVE_NUM; i++)
	{
		const leave_t *l = &s_leave[i];
		const float now = HeldValue(VidRules_LeaveCvar(i));

		if (l->item && (!item || l->item == item) && (!page || l->item->parent == page) && !l->waits && Differs(now, l->opened.value) &&
			Differs(now, l->running.value))
		{
			return true;
		}
	}
	return false;
}

/* the video page is left: a setting that the player moved is theirs again where a server's line wrote over it since, and
   is saved, as if the line had not come (TASK388, TASK389). Not in a server's line, which would choose the moment
   (GfxLeave), and not "all light", which would restart the renderer over what the server set */
static void
MineLeave(void)
{
	const unsigned rows = s_gfx_own;	/* a preset picked after it still goes over it */
	const int n = Cbuf_ExecutingServerText() ? 0 : s_nmine;

	for (int i = 0; i < n; i++)
	{
		const char *cvar = s_mine[i].cvar;
		const qboolean light = !strcmp(cvar, "r_presentation");
		cvar_own_t own;
		int servers;

		/* over a choice that waits for the end of a measurement there is no server's (FIX544) */
		Cvar_AfterLoan(cvar, &servers, &own);
		if (servers && own.value[0] && !(light && VidRules_PresentationIndex(atof(own.value)) == VIDPRES_RTPRIMARY))
		{
			Cvar_SetByPlayer(cvar, own.value);
			LeaveMark(s_mine[i].item, cvar, true);
		}
	}
	s_gfx_own = rows;
	s_nmine = 0;
}

/* the close hook of the video page and of every page behind it but the optimizer's: every way out of a page runs it
   (menu.c) */
static void
LeavePage(menuframework_s *page)
{
	qboolean restart;
	int preset;

	if (page == &s_video_menu)
	{
		MineLeave();
	}
	preset = (page == &s_video_menu) ? GfxLeave() : 0;
	restart = preset > 1;

	/* TASK384: no "apply" is there, so this is where the player takes the preset's values back. The renderer is not
	   restarted for it: the player moved nothing, and a server would choose when. In a server's line it does not
	   happen, as in GfxLeave */
	if (page == &s_video_menu && !preset && !VidRules_Has(PLATITEM_SCREEN) && !Cbuf_ExecutingServerText())
	{
		GfxReclaim();
	}

	if (restart || LeaveWaits(page, NULL))
	{
		restart = true;
		s_gfx_try.waits |= preset > 0;	/* a preset with no restart of its own goes back with the item that has one */
		LeaveRestart();
	}
	if (page == &s_video_menu)
	{
		s_video_open = false;
	}
	else if (!restart)
	{
		PagesRefresh();   /* the video page under it: a cvar of the preset's may be another one now */
	}
}

/* tells the player, in the menu; one in the game reads it when the video page is opened next */
static void
SayDue(void)
{
	if (s_said_due && cls.key_dest == key_menu)
	{
		M_ShowMessage(s_said);
		s_said_due = false;
	}
}

/* labels: the items put back, each on a line; one more box before the last was read goes under its text */
static void
Say(const char *what, const char *labels)
{
	const size_t n = s_said_due ? strlen(s_said) : 0;

	snprintf(s_said + n, sizeof(s_said) - n, "%s%s%s%s", n ? "\n" : "", what,
		labels[0] ? "\nThe old setting is back:" : "", labels);
	Com_Printf("%s\n", s_said + n);
	s_said_due = true;
}

static void
ChoicesBack(const choices_t *c)
{
	if (c->gfx >= 0)
	{
		s_gfx_list.curvalue = c->gfx;
		s_gfx_moved = 1;
		VideoShow();
	}
	s_gfx_found = c->found;
	s_mode_list.curvalue = (c->mode >= 0) ? c->mode : s_mode_list.curvalue;
	s_fs_box.curvalue = (c->fullscreen >= 0) ? c->fullscreen : s_fs_box.curvalue;
}

/* the pages from the cvars as they are now, with what waits as it was */
static void
PagesRefresh(void)
{
	const choices_t c = ChoicesKeep();

	VideoMenu_Init();
	ChoicesBack(&c);
}

/* what has become of the step: the value under a server's, for a server's line keeps there what it wrote over, else the one
   in force */
static float
NowOwn(const was_t *now)
{
	return now->own.value[0] ? (float)atof(now->own.value) : now->value;
}

/* the step does not stand: another value has come over it, or a server's mark with nothing under it. A server's line after
   the step keeps something there, so that mark came back with a refusal, whatever number stands by now. Where no line has
   drawn, the value in force may differ too, with the step under it: NowLines lets go of a server's line there, and what
   NowCheck still sees is the renderer's. */
static qboolean
NowOther(void)
{
	const was_t now = s_now.cvar ? Was(s_now.cvar) : (was_t){ 0 };

	return s_now.cvar && (Differs(NowOwn(&now), s_now.want) || (now.servers && !now.own.value[0]) ||
		(!s_now.drawn && Differs(now.value, s_now.want)));
}

/* before the renderer draws a frame: another value than the step's is a line's, and no refusal (TASK379). A server's stays,
   with the step under it, which MineLeave takes back. One of the player's is what the renderer may refuse now. Where a line
   has drawn meanwhile, the renderer may have answered in it: then a server's value stays only if the step is still under it,
   and any other value than the step's is taken for the refusal (NowCheck). */
static void
NowLines(void)
{
	const char *cvar = s_now.cvar;
	const qboolean other = NowOther();
	const was_t now = cvar ? Was(cvar) : (was_t){ 0 };

	if (cvar && now.own.value[0] && !(s_now.drawn && other))
	{
		s_now.cvar = NULL;
	}
	else if (other)
	{
		s_now.took = false;
		s_now.want = s_now.drawn ? s_now.want : NowOwn(&now);
	}
	else
	{
		return;
	}
	if (s_video_open)
	{
		PagesRefresh();	/* the row shows what the line wrote */
	}
}

/* the frame after a change: the renderer may have put another value there (what the GPU has of
   r_anisotropic, R_TextureMode; ref_metal of r_metalfx, rm_fxscene.c) */
static void
NowCheck(void)
{
	const char *cvar = s_now.cvar;
	const qboolean other = NowOther();

	/* in a line that draws, the loading plaque's say, the line may have written the value itself: the next frame puts the
	   old one back or not (NowLines). Whose the renderer's own number is, cvar.c knows (Cvar_SetByRenderer, FIX508). */
	if (Cmd_ExecutingLine())
	{
		s_now.drawn = true;
		return;
	}
	s_now.cvar = NULL;
	if (other && PutBack(cvar, s_now.old, s_now.took))
	{
		Say("The renderer does not take this.", va("\n%s", s_now.label));
		PagesRefresh();
		SayDue();
	}
}

/*
 * TASK375: the size the 3D view under the page was drawn at and the one it is
 * shown at, as the running renderer has them, and no rule of its own: ref_metal
 * writes both as it draws the view (metal_view_size, rm_main.c), the others
 * draw it at the size it is shown at. The view is drawn first in each frame,
 * so they are this frame's; whether there is one is V_RenderView's test.
 * Centred, for the longest one is nearly as wide as the narrowest screen.
 */
static qboolean
ViewDrawn(void)
{
	return cls.state == ca_active && cl.refresh_prepped && cl.cinematictime <= 0;
}

static void
SizeLine(void)
{
	static char text[64];
	int w = ViewDrawn() ? cl.refdef.width : 0, h = cl.refdef.height, sw = w, sh = h;

	if (w > 0 && VidRules_Renderer(s_built_renderer) == VIDREF_METAL &&
		sscanf(Cvar_VariableString("metal_view_size"), "%dx%d %dx%d", &w, &h, &sw, &sh) != 4)
	{
		w = 0;
	}

	if (w <= 0)
	{
		snprintf(text, sizeof(text), "no 3D view is drawn now");
	}
	else if (w == sw && h == sh)
	{
		snprintf(text, sizeof(text), "drawn and shown at %dx%d", w, h);
	}
	else
	{
		snprintf(text, sizeof(text), "drawn at %dx%d, shown at %dx%d", w, h, sw, sh);
	}
	s_size_line.generic.name = text;
	s_size_line.generic.x = (int)strlen(text) * 4 * SCR_GetMenuScale();	/* its last letter */
}

/* every page that LeavePage closes is drawn here. A restart ends a run of upscale_textures, which can have begun or ended
   since the page was built: while one is on, the line of a row that asks for a restart says so, whichever row it is, by
   what it would do now. The preset's own line is GfxNote's, which names the preset too */
static void
RowsDraw(menuframework_s *m)
{
	menucommon_s *const item = Menu_ItemAtCursor(m);
	const char *const line = item ? item->statusbar : NULL;

	StarsShow();
	if (!item || !CL_UpscaleRunning())
	{
		Default_MenuDraw(m);
		return;
	}
	if (LeaveWaits(NULL, item))
	{
		item->statusbar = LEAVE_ENDS_RUN;
	}
	else if (GfxActs(item))
	{
		/* the question of "measure speed" and of "fit 3D resolution" names what goes with it */
		const int asks = (item == &s_gfx_speed.generic && s_gfx_speed_armed) || (item == &s_gfx_fit.generic && s_gfx_fit_armed);

		item->statusbar = !asks ? "this restarts and ends the run" :
			Optimize_EndsGame() ? "ENDS the game and the run: select again" : "ENDS the run: select again";
	}
	else if (item == &s_apply_action.generic && !(item->flags & QMF_GRAYED))
	{
		item->statusbar = "if this restarts, it ends the run";
	}
	Default_MenuDraw(m);
	item->statusbar = line;
}

static int s_light;	/* what "ray tracing..." shows (below) */
static unsigned s_gfx_seen;	/* the values of the presets' table that the pages were built with */

/* the video page, and "HDR", "MetalFX" and "advanced" behind it */
static void AdvancedShow(void);

static void
PageDraw(menuframework_s *m)
{
	const int light = s_light;

	NowCheck();
	SizeLine();
	if (m == &s_video_menu)
	{
		TexturesTick();
	}
	/* the cursor off a row takes its warning back: a tap comes back to it from anywhere, with no warning on the screen */
	if (Menu_ItemAtCursor(m) != (void *)&s_gfx_fit)
	{
		M_SetArmed(&s_gfx_fit_armed, 0);
	}
	if (s_gfx_speed_armed && Menu_ItemAtCursor(m) != (void *)&s_gfx_speed)
	{
		M_SetArmed(&s_gfx_speed_armed, 0);
		GfxSpeedRule();
	}
	if (s_gfx_full && Menu_ItemAtCursor(m) != (void *)s_gfx_full)
	{
		s_gfx_full = NULL;
		GfxSpeedRule();
	}
	VideoShow();
	if (s_light != light || s_gfx_seen != GfxSeen())
	{
		PagesRefresh();   /* a console's or a server's line moved a setting of a preset's: its row says so too */
	}
	if (m == &s_adv_menu)
	{
		AdvancedShow();   /* a set that was loaded, or an rt_ab from the console, shows at once */
	}
	RowsDraw(m);
}

/* Enter, and what stands for it on a mouse or a gamepad, moves no list and no slider: there it is no key, which only
   closes a message box, so that an item's callback runs for a move alone (FIX504). One with a page behind its name opens
   that (TASK388) */
static const char *
PageKey(menuframework_s *m, int key)
{
	const menucommon_s *item = Menu_ItemAtCursor(m);
	const qboolean moves = item && !item->open && (item->type == MTYPE_SPINCONTROL || item->type == MTYPE_SLIDER);
	const char *sound;

	/* a preset that waits is shown in the picture beside the page (VID_MenuPreviewLine); a message box is closed first */
	if (item == &s_gfx_list.generic && Key_GetMenuKey(key) == K_ENTER && !M_BoxOpen() && menu_preview.on && VID_MenuPreviewPress())
	{
		return menu_move_sound;
	}

	sound = Default_MenuKey(m, (moves && Key_GetMenuKey(key) == K_ENTER) ? 0 : key);

	ApplyRule();	/* a row can be moved, and "apply" pressed, in one frame */
	return sound;
}

/*
 * METALFX (TASK389): "MetalFX..." on the video page is on while the
 * renderer draws the view with a scaler, whoever chose it, and says at what
 * size. The page behind it has the scaler, that size, the line with both
 * sizes in pixels and "fit 3D resolution". All of it is made anew from the
 * cvars at each drawing.
 */
static int s_mfx_scaler_prev;	/* the scaler that runs, 0 for none */

/* The scale item's choices: the steps, and "custom" while the cvar holds
   a value that is not a step. Their names are VidRules_ScaleName's, which
   the optimizer's result screen shows too. */
#define SCALE_STEPS 6
static const char *s_scale_names[SCALE_STEPS + 1];
static const char *s_scale_names_custom[SCALE_STEPS + 2];

static void
MetalFXShow(void)
{
	static const char *na[] = { "n/a", NULL }, *off[] = { "off", NULL };
	static char on[24], title[16], lacks[4][24];
	static const char *switches[] = { "off", on, NULL }, *scalers[4];
	const int mask = MetalModeMask(), scale = VidRules_ScaleIndex(ShownValue("r_metalfx_scale"));
	const char *why = NULL;
	const int decided = MetalFXDecided(&why);
	const int runs = (decided >= 0) ? decided : VidRules_ScalerRuns(VidRules_ScalerIndex(ShownValue("r_metalfx")), mask);
	vidrule_t rule = VidRules_Item(VIDITEM_MFX_SCALER, s_built_renderer, mask, 0);
	const qboolean has = rule.enabled;
	int n = 0;

	for (int i = 0; i < SCALE_STEPS; i++)
	{
		s_scale_names[i] = s_scale_names_custom[i] = VidRules_ScaleName(i);
	}
	s_scale_names_custom[SCALE_STEPS] = "custom";
	snprintf(on, sizeof(on), "on, %s", s_scale_names_custom[scale]);

	if (has)
	{
		rule = (decided >= 0) ? (vidrule_t){ 0, why } : (vidrule_t){ 1, "draws small, shows large" };
	}
	s_mfx_list.itemnames = has ? switches : na;
	s_mfx_list.curvalue = has && runs;
	RTSetRule(&s_mfx_list.generic, rule);
	/* without a scaler every row of the page is grey */
	s_mfx_list.generic.flags = has ? (s_mfx_list.generic.flags & ~QMF_SHUT) : (s_mfx_list.generic.flags | QMF_SHUT);
	snprintf(title, sizeof(title), "MetalFX: %s", (has && runs) ? "on" : "off");
	s_mfx_menu.title = title;

	/* the platform's scalers; one that this GPU lacks is marked, and a step goes over it */
	for (int i = 1; i <= (VidRules_Has(PLATITEM_TEMPORAL) ? 3 : 1); i++)
	{
		snprintf(lacks[i], sizeof(lacks[i]), "%s (n/a)", VidRules_ScalerName(i));
		scalers[n++] = VidRules_ScalerModeAvailable(mask, i) ? VidRules_ScalerName(i) : lacks[i];
	}
	scalers[n] = NULL;
	s_mfx_scaler_prev = has ? runs : 0;
	s_mfx_scaler_list.itemnames = !has ? na : runs ? scalers : off;
	s_mfx_scaler_list.curvalue = (has && runs) ? ListedValue(scalers, runs - 1) : 0;
	RTSetRule(&s_mfx_scaler_list.generic, (has && decided < 0) ?
		(runs ? (vidrule_t){ 1, "temporal is sharper than spatial" } : (vidrule_t){ 0, "MetalFX is off" }) : rule);

	SetRule(&s_mfx_scale_list.generic, VIDITEM_MFX_SCALE, has && runs);
	s_mfx_scale_list.itemnames = (s_mfx_scale_list.generic.flags & QMF_GRAYED) ? na :
		(scale < VidRules_NumScales()) ? s_scale_names : s_scale_names_custom;
	s_mfx_scale_list.curvalue = (s_mfx_scale_list.itemnames == na) ? 0 : scale;
	if (s_mfx_scale_list.itemnames != na)
	{
		s_mfx_scale_list.generic.statusbar = "the size drawn, of the size shown";
	}
}

/* "MetalFX..." was moved: on is the best scaler that the GPU has; the 3D resolution stays */
static void
MetalFXChanged(void *unused)
{
	ItemWrite(&s_mfx_list.generic, "r_metalfx", s_mfx_list.curvalue ? VidRules_ScalerRuns(2, MetalModeMask()) : 0);
	PagesRefresh();
}

/* "custom" is shown, never chosen */
static void
MetalScaleChanged(void *self)
{
	const menulist_s *list = (const menulist_s *)self;

	if (list->curvalue < VidRules_NumScales())
	{
		ItemWrite(&list->generic, "r_metalfx_scale", VidRules_ScaleValue(list->curvalue));
	}
	PagesRefresh();
}

/* The scaler list was moved one step: a mode the GPU lacks is skipped
   (never selected), and none is no step of it: "MetalFX..." turns it off. */
static void
MetalScalerChanged(void *self)
{
	const menulist_s *list = (const menulist_s *)self;
	const int mode = VidRules_ScalerStep(MetalModeMask(), s_mfx_scaler_prev, list->curvalue + 1);

	if (mode && mode != s_mfx_scaler_prev)
	{
		ItemWrite(&list->generic, "r_metalfx", mode);
	}
	PagesRefresh();
}

/* the other lists, by the viditem_t in localdata[0]: the value of a step is its number */
static void
ListChanged(void *self)
{
	const menulist_s *list = (const menulist_s *)self;
	const viditem_t id = (viditem_t)list->generic.localdata[0];

	ItemWrite(&list->generic, VidRules_Cvar(id, s_built_renderer), list->curvalue);
	PagesRefresh();
}

static void
AnisoChanged(void *unused)
{
	ItemWrite(&s_af_list.generic, "r_anisotropic", s_af_list.curvalue ? (1 << s_af_list.curvalue) : 0);
	PagesRefresh();
}

static void
VsyncChanged(void *unused)
{
	ItemWrite(&s_vsync_list.generic, "r_vsync", s_vsync_list.curvalue);
}

/* the four scales; "custom" is shown, never chosen. The pages are laid out again for the new one */
static void
UiScaleChanged(void *unused)
{
	static const char *const scales[] = { "r_hudscale", "r_consolescale", "r_menuscale", "crosshair_scale" };

	for (int i = 0; i < ARRLEN(scales) && s_uiscale_list.curvalue != GetCustomValue(&s_uiscale_list); i++)
	{
		ItemWrite(&s_uiscale_list.generic, scales[i], s_uiscale_list.curvalue ? s_uiscale_list.curvalue : -1);
	}
	PagesRefresh();
}

/* one of the three as it is now; the numbers in one spelling */
static screen_t
ScreenNow(int i)
{
	const char *cvar = VidRules_ScreenCvar(i);
	screen_t s = { "", Cvar_ServerWrote(cvar), Cvar_OwnUnder(cvar) };

	Q_strlcpy(s.value, (i == VIDSCREEN_RENDERER) ? Cvar_VariableString(cvar) : va("%g", Cvar_VariableValue(cvar)),
		sizeof(s.value));
	return s;
}

/* whether the try still decides the cvar: a line of the player's since the page was opened is their newer choice.
   What the engine writes in a restart meanwhile, another mode or renderer, is not (VID_MenuRestarted). Nor is the old
   value of the player's: config.cfg has it until the yes, and a change of the game directory runs the first config.cfg
   on the new search path, which can be that file (FIX504). Nor is any value that the files of such a change wrote over
   one that the try decided until then: it is what a "no" ends from here on (FIX508). */
static qboolean
TryHolds(int i)
{
	const screen_t now = ScreenNow(i);

	if (s_try.state == TRY_ASK && s_try.held[i] && !now.servers && Cvar_LoadWrote(VidRules_ScreenCvar(i)))
	{
		Q_strlcpy(s_try.want[i], now.value, sizeof(s_try.want[i]));
	}
	return s_try.state == TRY_START || (s_try.state == TRY_ASK && (now.servers || !strcmp(now.value, s_try.want[i]) ||
		(!s_try.old[i].servers && !strcmp(now.value, s_try.old[i].value))));
}

/* the end of a try that is not kept; the caller restarts the renderer */
static void
ScreenBack(void)
{
	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		if (TryHolds(i))
		{
			Cvar_PutBackWhole(VidRules_ScreenCvar(i), s_try.old[i].value, s_try.old[i].servers, &s_try.old[i].own);
		}
	}
	s_try.state = TRY_NONE;
}

/* around the writing of config.cfg (CL_WriteConfiguration): a try that is not kept yet is not in it, also when the
   engine ends inside a restart meanwhile. What differs then is the engine's, where the try held it in the frame
   before. VID_CheckChanges has disable_screen at 1 all through a restart; a loading plaque puts the time there. */
void
VID_MenuHoldScreen(qboolean hold)
{
	static screen_t now[VIDSCREEN_NUM];
	static qboolean held[VIDSCREEN_NUM];

	Cvar_HoldMarks(true);
	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		if (hold && (held[i] = TryHolds(i) ||
			(s_try.state == TRY_ASK && s_try.held[i] && cls.disable_screen == 1)))
		{
			now[i] = ScreenNow(i);
		}
		if (held[i])
		{
			const screen_t *s = hold ? &s_try.old[i] : &now[i];

			Cvar_PutBackWhole(VidRules_ScreenCvar(i), s->value, s->servers, &s->own);
		}
	}
	Cvar_HoldMarks(false);
}

/* "apply" has something to do: a choice or a restart waits, or a value of the preset's table is one that it can take back
   from a server's line or start the renderer with (GfxReclaim) */
static qboolean
ApplyWaits(void)
{
	const choices_t c = ChoicesKeep();
	qboolean waits = c.gfx >= 0 || c.mode >= 0 || c.fullscreen >= 0 || LeaveWaits(NULL, NULL);
	int look, hdr;

	for (int i = 0; GfxReclaims(&look, &hdr) && i < VidRules_GfxNum(); i++)
	{
		const vidgfx_row_t *r = VidRules_GfxRow(i);

		waits |= HeldBy(r->cvar) || GfxNeeds(r, true);
	}
	return waits;
}

static void
ApplyRule(void)
{
	RTSetRule(&s_apply_action.generic, ApplyWaits() ? (vidrule_t){ 1, "then asks; 15 s, and the old is back" } :
		(vidrule_t){ 0, "nothing to apply" });
}

/* "apply": the mode and fullscreen, where the player moved the item; everything else is written as it
   changes or as the page is left, and the one restart is for that too */
static void
ApplyChanges(void *unused)
{
	const choices_t c = ChoicesKeep();
	const int moved[VIDSCREEN_NUM] = { -1, c.mode, c.fullscreen } /* no item has the renderer */;
	char want[VIDSCREEN_NUM][64];
	qboolean any = false, restart, desktop;

	if (s_try.state != TRY_NONE || !ApplyWaits())
	{
		return;   /* selected twice before the restart, or grey */
	}
	/* a mode that the player typed after the renderer started waits for the restart of a preset's "apply" too (FIX444);
	   one that a server wrote is not their choice */
	if (c.gfx >= 0)
	{
		restart = !(s_mode_list.generic.flags & QMF_GRAYED) && !Cvar_ServerWrote("r_mode") &&
			strcmp(ScreenNow(VIDSCREEN_MODE).value, s_ran[VIDSCREEN_MODE].value);
	}
	else
	{
		restart = GfxReclaim();
	}
	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		Q_strlcpy(want[i], ScreenNow(i).value, sizeof(want[i]));
	}
	if (c.fullscreen >= 0)
	{
		snprintf(want[VIDSCREEN_FULLSCREEN], sizeof(want[0]), "%i", c.fullscreen);
	}
	/* the fullscreen window has the size of the desktop: the player's own one, chosen now or before. A server's is in force
	   beside the resolution that they chose, and is not saved with it (record 0021, decision 2, point 5) */
	desktop = (c.fullscreen >= 0) ? (c.fullscreen == 2) :
		(c.mode >= 0 && Cvar_PlayersNumber(VidRules_ScreenCvar(VIDSCREEN_FULLSCREEN)) == 2);
	/* after the modes: auto, then custom */
	if (desktop)
	{
		Q_strlcpy(want[VIDSCREEN_MODE], "-2", sizeof(want[0]));
	}
	else if (c.mode >= 0)
	{
		snprintf(want[VIDSCREEN_MODE], sizeof(want[0]), "%i",
			(c.mode < NUMMODES) ? modes[c.mode].modenum : (c.mode == NUMMODES) ? -2 : -1);
	}

	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		const screen_t now = ScreenNow(i);
		const qboolean same = !strcmp(now.value, s_ran[i].value);

		s_try.chosen[i] = strcmp(want[i], s_ran[i].value) && (moved[i] >= 0 || strcmp(want[i], now.value));
		any |= s_try.chosen[i];
		/* what ran; but no server's value goes over one that the player set since */
		s_try.old[i] = (same || (s_ran[i].servers && !now.servers)) ? now : s_ran[i];
		if (now.servers)
		{
			s_try.old[i].own = now.own;	/* the player may have had another one since */
		}
		Q_strlcpy(s_try.want[i], want[i], sizeof(s_try.want[i]));
		/* the desktop's size is the player's also where a server has written it already */
		if (strcmp(want[i], now.value) || (i == VIDSCREEN_MODE && desktop && now.servers))
		{
			Cvar_SetByPlayer(VidRules_ScreenCvar(i), want[i]);
		}
	}
	if (!any)
	{
		M_ForceMenuOff();	/* which writes the preset, and restarts for it and the page's items (LeavePage) */
		if (restart)
		{
			LeaveRestart();
		}
		return;
	}
	s_try.state = TRY_START;
	s_try.preset = (c.gfx >= 0);
	GfxLeave();
	Q_strlcpy(s_try.renderer, s_built_renderer, sizeof(s_try.renderer));
	VideoMenu_Init();   /* the lists wait for nothing any more */
	LeaveRestart();
}

/* the restart of "apply": when the renderer did not start, or did not take what was chosen, the old three are back,
   and said. True when that needs one more restart: what else waits for one (LeaveRestart) waits for it. */
static qboolean
TryRefused(void)
{
	const qboolean other = strcmp(ScreenNow(VIDSCREEN_RENDERER).value, s_try.want[VIDSCREEN_RENDERER]) != 0;
	const menucommon_s *items[VIDSCREEN_NUM] = { NULL, &s_mode_list.generic, &s_fs_box.generic };
	char labels[128] = "";

	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		/* a mode or fullscreen that ran and was not chosen counts too: the renderer may not take it */
		if (items[i] && (strcmp(ScreenNow(i).value, s_try.want[i]) || (other && s_try.chosen[i])))
		{
			Q_strlcat(labels, va("\n%s", items[i]->name), sizeof(labels));
		}
	}
	if (!labels[0])
	{
		return false;
	}
	ScreenBack();
	Q_strlcpy(s_leave_renderer, s_try.renderer, sizeof(s_leave_renderer));
	s_leave_servers = s_try.old[VIDSCREEN_RENDERER].servers;
	Say(other ? "The renderer did not start with this." : "The renderer does not take this.", labels);
	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		/* what runs now started with the values that were tried, Metal too, in the place of a library that did not
		   start: it starts once more only where the old values are others */
		if (strcmp(ScreenNow(i).value, s_ran[i].value))
		{
			VID_Restart_f();
			return true;
		}
	}
	return false;
}

/*
 * The question. A page of its own, so that every device answers it as any
 * page, and that a key or a finger from before it is no answer. The cursor
 * is on "no".
 */
static menuframework_s s_ask_menu;
static menuaction_s s_ask_no;
static menuaction_s s_ask_yes;

static void
AskAnswer(void *self)
{
	/* keys that the restart kept waiting come before the page's first frame */
	if (!s_try.until)
	{
		return;
	}
	if (self == &s_ask_yes)
	{
		for (int i = 0; i < VIDSCREEN_NUM; i++)
		{
			/* the player's from now on, also where a server's line wrote the same value meanwhile */
			if (s_try.chosen[i] && !strcmp(ScreenNow(i).value, s_try.want[i]))
			{
				Cvar_SetByPlayer(VidRules_ScreenCvar(i), s_try.want[i]);
			}
		}
		s_try.state = TRY_NONE;
		s_gfx_try.waits = false;
	}
	M_PushMenu(&s_ask_menu);   /* it is on top: that closes it */
}

static void
AskClose(menuframework_s *m)
{
	if (s_try.state == TRY_ASK)
	{
		ScreenBack();
		LeaveRestart();
#ifndef STATIC_MODULES
		/* it need not be the one that runs now: when it does not start, VID_MenuRestarted says which one does. A build
		   with one renderer runs that one, whatever the cvar names. */
		Q_strlcpy(s_leave_renderer, vid_renderer->string, sizeof(s_leave_renderer));
#endif
	}
}

/* below the box */
static void
AskLayout(menuframework_s *m)
{
	m->x = (int)(viddef.width / 2 - 56 * SCR_GetMenuScale());
	Menu_Center(m);
	m->y += 25;
}

static void
AskDraw(menuframework_s *m)
{
	static char text[192];
	const menupopup_s box = { .string = text };
	const int left = s_try.until ? (s_try.until - cls.realtime + 999) / 1000 : TRY_SECONDS;

	snprintf(text, sizeof(text), "Is the picture all right?\n\nWithout an answer the old\nsettings are back in %d s.%s", left,
		s_try.preset ? "\nThe graphics preset stays." : "");
	Menu_DrawPopup(320, 240, &box);
	Default_MenuDraw(m);
}

/* over the video page, which is opened again if it was closed before the restart */
static void
AskOpen(void)
{
	if (!s_video_open)
	{
		M_Menu_Video_f();
	}
	memset(&s_ask_menu, 0, sizeof(s_ask_menu));
	s_ask_menu.banner = "m_banner_video";
	s_ask_menu.draw = AskDraw;
	s_ask_menu.key = Default_MenuKey;
	s_ask_menu.close = AskClose;

	s_ask_no.generic.type = MTYPE_ACTION;
	s_ask_no.generic.flags = QMF_LEFT_JUSTIFY;
	s_ask_no.generic.name = "no, go back";
	s_ask_no.generic.callback = AskAnswer;

	s_ask_yes.generic.type = MTYPE_ACTION;
	s_ask_yes.generic.flags = QMF_LEFT_JUSTIFY;
	s_ask_yes.generic.name = "yes, keep it";
	s_ask_yes.generic.y = 10;
	s_ask_yes.generic.callback = AskAnswer;

	Menu_AddItem(&s_ask_menu, (void *)&s_ask_no);
	Menu_AddItem(&s_ask_menu, (void *)&s_ask_yes);
	s_ask_menu.layout = AskLayout;
	Menu_Layout(&s_ask_menu);

	s_try.state = TRY_ASK;
	s_try.until = 0;
	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		Q_strlcpy(s_try.want[i], ScreenNow(i).value, sizeof(s_try.want[i]));
		s_try.held[i] = true;
	}
	M_PushMenu(&s_ask_menu);
	if (M_GetActiveMenu() != &s_ask_menu)
	{
		/* no room for one more page: the one on top takes no key, so back to the video page */
		AskClose(&s_ask_menu);
		Say("Too many pages are open to ask\nwhether to keep it.\nThe old picture is back.", "");
		M_Menu_Video_f();
	}
}

/* each frame, in a line of nobody's, before a restart that anything asked for, a server's line or Alt+Return say, builds
   the pages again: what waits is kept over it. The question's time starts with its first frame and is real time. */
void
VID_MenuTick(void)
{
	if (!s_kept_on)
	{
		s_kept = ChoicesKeep();
	}
	RunKept();
	/* before the renderer sees what the pages wrote, another value is a line's */
	for (int i = 0; i < VIDLEAVE_NUM; i++)
	{
		const char *cvar = VidRules_LeaveCvar(i);

		s_leave[i].took = s_leave[i].took && !Differs(HeldValue(cvar), s_leave[i].set);
	}
	NowLines();
	if (s_try.state != TRY_ASK)
	{
		return;
	}
	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		s_try.held[i] = TryHolds(i);
	}
	if (!s_try.until)
	{
		s_try.until = cls.realtime + TRY_SECONDS * 1000;
	}
	else if (cls.realtime >= s_try.until)
	{
		M_Menu_Video_f();   /* the page the player is on again; it closes the question, and what a line opened over it */
	}
}

/*
 * HDR (TASK196, TASK389): "HDR..." on the video page, and behind it the peak
 * and the color space, which r_hdr 1 sets. The switch is on while the
 * display shows it: a saved 1 on one that has no HDR is off, and grey.
 */
static char s_hdr_peak_note[64];

static vidrule_t HdrRule(int item, const char *renderer, char *note, size_t len);
static void GfxAction(menuaction_s *a, const char *name, int y, void (*fn)(void *));

static void
HdrMenu_Rules(void)
{
	static const char *cs_names[] = { "untagged", "sRGB", NULL };
	static const char *cs_na_names[] = { "n/a", NULL };
	static char title[16];
	const int metal = (VidRules_Renderer(s_built_renderer) == VIDREF_METAL);
	const int asked = VidRules_HdrInForce(ShownValue("r_hdr"), ShownValue("r_presentation"));
	const vidrule_t on = HdrRule(VIDHDR_ITEM_ON, s_built_renderer, NULL, 0);

	RTSetRule(&s_hdr_list.generic, on);
	RTSetRule(&s_hdr_peak_slider.generic, HdrRule(VIDHDR_ITEM_PEAK, s_built_renderer,
			s_hdr_peak_note, sizeof(s_hdr_peak_note)));
	s_hdr_list.curvalue = on.enabled && asked;
	/* the color space is the player's without HDR, so its page opens; under another renderer nothing there is */
	s_hdr_list.generic.flags = metal ? (s_hdr_list.generic.flags & ~QMF_SHUT) : (s_hdr_list.generic.flags | QMF_SHUT);
	snprintf(title, sizeof(title), "HDR: %s", s_hdr_list.curvalue ? "on" : "off");
	s_hdr_menu.title = title;

	SetRule(&s_colorspace_list.generic, VIDITEM_COLORSPACE, metal && asked);
	const qboolean grayed = (s_colorspace_list.generic.flags & QMF_GRAYED) != 0;

	s_colorspace_list.itemnames = grayed ? cs_na_names : cs_names;
	s_colorspace_list.curvalue = !grayed && (Cvar_VariableValue("metal_colorspace") == 1.0f);
	if (!grayed)
	{
		s_colorspace_list.generic.statusbar = "how the display reads the colors";
	}
}

/* r_hdr from the menu: written at once, so the renderer switches at the next frame */
static void
HdrChanged(void *unused)
{
	ItemWrite(&s_hdr_list.generic, "r_hdr", s_hdr_list.curvalue == 1);
	PagesRefresh();
}

/* a page behind the video page, as the cvars are now: a preset that waits applies first, so that the page and the picture
   are of what it says */
static void
OpenBehind(menuframework_s *page)
{
	GfxForPage();
	PagesRefresh();
	page->cursor = 0;
	page->draw = PageDraw;
	page->key = PageKey;
	page->close = LeavePage;

	M_PushMenu(page);
}

static void OpenHdr(void *unused) { OpenBehind(&s_hdr_menu); }
static void OpenMetalFX(void *unused) { OpenBehind(&s_mfx_menu); }
static void OpenAdvanced(void *unused) { OpenBehind(&s_adv_menu); }

static void
RTSetRule(menucommon_s *item, vidrule_t rule)
{
	if (rule.enabled)
	{
		item->flags &= ~QMF_GRAYED;
	}
	else
	{
		item->flags |= QMF_GRAYED;
	}

	item->statusbar = rule.text;
}

/*
 * The HDR items (TASK196, HD5; vidrules.h): the platform the HDR rules
 * take, the display's potential headroom as ref_metal publishes it
 * (r_hdr_headroom; empty, below 0 or not finite is no reading), and the
 * peak's note with that headroom beside it.
 */
static float
HdrHeadroom(void)
{
	const char *v = Cvar_VariableString("r_hdr_headroom");

	return (v && v[0]) ? (float)atof(v) : -1.0f;
}

static vidrule_t
HdrRule(int item, const char *renderer, char *note, size_t len)
{
	const vidrule_t rule = VidRules_Hdr(item, renderer, VidRules_Platform(), HdrHeadroom(),
			ShownValue("r_presentation"), ShownValue("r_hdr"));

	if (rule.enabled && item == VIDHDR_ITEM_PEAK)
	{
		snprintf(note, len, "headroom %.1f; peak held to it", HdrHeadroom());
		return (vidrule_t){ 1, note };
	}
	return rule;
}

/* the value i of a list, or the list's last one: a saved value that the platform lacks shows what runs in its place */
static int
ListedValue(const char *const *names, int i)
{
	int n = 0;

	while (n < i && names[n + 1])
	{
		n++;
	}
	return n;
}

/*
 * RAY TRACING (TASK388, docs/menus/STRUCTURE.md): one choice on the video
 * page, "ray tracing...", and the pages behind it: "Ray tracing" with the
 * five switches and how the effects are drawn, "amounts..." with their
 * numbers, and until slice 9 "Tuning". Their rows are those of vidrules.c's
 * rt_controls and rt_tune that have a place there (VIDAT_RT and the others);
 * only the denoiser, which no saved set holds, is a list of its own.
 *
 * The pages show what is in force, whoever set it: each is made anew from
 * the cvars at each drawing (RTMenu_Show). What the player moves is written
 * at once and shows in the renderer's next frame; r_presentation alone waits
 * for the restart as the page is left (LeavePage). A line, a server's too,
 * may change what a row holds while a finger is down on it: that finger then
 * does nothing (s_light, s_rt_seen; M_SetArmed). The 3D view beside the
 * pages is drawn undimmed (keepview).
 */
enum { ROWS_RT, ROWS_AMOUNTS, ROWS_ADVANCED, ROWS_PAGES };

typedef struct
{
	const vidrt_control_t *c;	/* NULL: there is no row at this place */
	qboolean tune;	/* it is a row of rt_tune, else of rt_controls, */
	int i;	/* with this number there */
	menulist_s list;	/* and one of the two */
	menuslider_s slider;
} rtrow_t;

static rtrow_t s_rt_rows[ROWS_PAGES][VIDAT_ROWS + 1];	/* by page and place */
static menuframework_s s_rt_menu, s_amounts_menu;
static menulist_s s_rt_list;	/* "ray tracing..." on the video page */
static int s_light = -1;	/* what it shows, a VIDLIGHT_*, */
static int s_light_ids[VIDLIGHT_COUNT];	/* and the one of each step of it */
/* the switches, a bit for each that is on: */
static int s_light_own;	/* the player's as they were before the row wrote them; "all light" leaves them so */
static int s_light_wrote = -1;	/* what the row wrote last; -1: the page opened, the renderer started or something else set them since */
static int s_light_mix;	/* the last "some effects" of the player's that the row said, which stays a step of it; 0: none */
static int s_denoiser = -1;	/* the denoiser that is in force */
static int s_rt_seen;	/* what the rows show, in one number */
static menuaction_s s_rt_amounts_action;	/* the door on the page */
static menuaction_s s_rt_defaults_action;
static int s_rt_reset_armed;

static menuaction_s s_tune_ab, s_tune_stock, s_tune_save, s_tune_load, s_tune_asb;
static menufield_s s_tune_name;
static char s_tune_ab_text[VIDRULE_MAXNAME + 1];

static int
RTAvailable(void)
{
	return Cvar_VariableValue("r_rt_available") != 0;
}

/* a value that the player chose: theirs, over a server's, and the preset's no more. r_presentation waits (LeaveMark) */
static void
RTWrite(const menucommon_s *item, const char *cvar, const char *value)
{
	const qboolean servers = HeldBy(cvar);

	Cvar_SetByPlayer(cvar, value);
	LeaveMark(item, cvar, servers);
}

/* what is in force, or will be with the preset that waits, a VIDLIGHT_* */
static int
LightNow(void)
{
	float sw[VIDRT_SWITCHES];

	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		sw[i] = ShownValue(VidRules_RTControl(i)->cvar);
	}
	return VidRules_Light(s_built_renderer, RTAvailable(), ShownValue("r_presentation"), sw);
}

/* the player's r_presentation is another one than the renderer runs, and leaving the page restarts it */
static qboolean
LightWaits(void)
{
	const leave_t *l = LeaveRow("r_presentation");

	return l->item && Differs(ShownValue("r_presentation"), l->running.value);
}

/* the line of each switch then, not of the moved one alone, as RowsDraw has it: they are one value with r_presentation */
static const char *
LightWaitsText(void)
{
	return CL_UpscaleRunning() ? LEAVE_ENDS_RUN : VidRules_AppliesText("r_presentation", s_built_renderer);
}

/* light can be chosen: "some effects" only where the player had a mix of their own, which it brings back */
static qboolean
LightCan(int light)
{
	return VidRules_LightRule((light == VIDLIGHT_SOME && s_light_mix) ? -1 : light, s_built_renderer, RTAvailable(),
		MetalModeMask()).enabled;
}

/* the player's own switches, a bit for each that is on, whatever a server's line wrote over them. What the row did not
   write itself is what it keeps for them, and a mix of theirs stays a step of it. This runs each time that the row is made
   (LightShow), and so before anything can write over what it says: a preset, "go back to", the console or the row */
static int
LightNote(void)
{
	/* under an older build's 1 the mix is with the effects that it has on, as the row says it */
	const float now = Cvar_PlayersNumber("r_presentation");
	const float pres = (VidRules_PresentationIndex(now) == VIDPRES_ENHANCED) ? now : 0.0f;
	float sw[VIDRT_SWITCHES];
	int own = 0, runs = 0;

	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		sw[i] = Cvar_PlayersNumber(VidRules_RTControl(i)->cvar);
		own |= VidRules_RTEffectWanted(sw[i], 1) << i;
		runs |= (VidRules_RTEffective(i, s_built_renderer, 1, pres, sw[i]) != 0) << i;
	}
	if (own != s_light_wrote)
	{
		s_light_own = own;
		s_light_mix = (VidRules_Light(s_built_renderer, 1, pres, sw) == VIDLIGHT_SOME) ? runs : s_light_mix;
		s_light_wrote = -1;	/* theirs from now on, also where they come to what the row wrote */
	}
	return own;
}

/* the row from the cvars, each time that its page is drawn. A choice that the GPU lacks is in the list as "(n/a)", and is
   shown, with its reason, for as long as the cursor is on it and nothing else changes */
static void
LightShow(void)
{
	static const char *names[VIDLIGHT_COUNT][VIDLIGHT_COUNT + 1], *none[] = { "n/a", NULL };	/* a list for each state */
	static char na[24];
	const int available = RTAvailable(), mask = MetalModeMask(), light = LightNow(), was = s_light;
	const qboolean metal = VidRules_Renderer(s_built_renderer) == VIDREF_METAL;
	const vidrule_t row = VidRules_LightRule(-1, s_built_renderer, available, mask);
	static int had, stood;	/* the length of the list, and the place in it of what is in force, as they were */
	menulist_s *l = &s_rt_list;
	int n = 0, at = 0, shown;

	LightNote();
	M_SetArmed(&s_light, light);
	for (int i = 0; i < VIDLIGHT_COUNT; i++)
	{
		if (i != light && !VidRules_LightListed(i) && !(i == VIDLIGHT_SOME && s_light_mix))
		{
			continue;
		}
		if (i == light)
		{
			at = n;
		}
		names[light][n] = VidRules_LightName(i);
		if (i != light && row.enabled && !LightCan(i))
		{
			snprintf(na, sizeof(na), "%s (n/a)", VidRules_LightName(i));
			names[light][n] = na;
		}
		s_light_ids[n++] = i;
	}
	names[light][n] = NULL;

	if (light != was || n != had || at != stood || l->itemnames != names[light] || Menu_ItemAtCursor(&s_video_menu) != (void *)l)
	{
		l->itemnames = metal ? names[light] : none;
		l->curvalue = metal ? at : 0;
	}
	had = n;
	stood = at;
	shown = metal ? s_light_ids[l->curvalue] : light;

	l->generic.flags &= ~(QMF_GRAYED | QMF_SHUT);
	if (!row.enabled)
	{
		/* its page can be looked at without ray tracing, and has the door of the optimizer */
		l->generic.flags |= metal ? QMF_GRAYED : (QMF_GRAYED | QMF_SHUT);
		l->generic.statusbar = row.text;
	}
	else
	{
		l->generic.statusbar = (shown == light && LightWaits()) ? LightWaitsText() :
			VidRules_LightRule(shown, s_built_renderer, available, mask).text;
	}
}

/* a choice of the row: r_presentation and the switches. The step to "all light" may have come over "effects", which wrote
   them: they are the player's again there, so that "some effects" is not lost and a renderer that does not start with it
   leaves all as it was */
static void
LightChanged(void *unused)
{
	const int light = s_light_ids[s_rt_list.curvalue];
	int own, bits, wrote = 0;

	if (!LightCan(light))
	{
		LightShow();	/* shown, with its reason, and never written */
		return;
	}
	own = LightNote();
	bits = (light == VIDLIGHT_SOME) ? s_light_mix : s_light_own;

	RTWrite(&s_rt_list.generic, "r_presentation", (light == VIDLIGHT_SOME) ? "0" : VidRules_LightValue(light, "r_presentation"));
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		const char *cvar = VidRules_RTControl(i)->cvar, *v = VidRules_LightValue(light, cvar);
		const int on = v ? atoi(v) : (bits >> i) & 1;

		if (v || on != ((own >> i) & 1) || HeldBy(cvar))	/* else it is so already, and theirs */
		{
			RTWrite(&s_rt_list.generic, cvar, on ? "1" : "0");
		}
		else
		{
			LeaveMark(&s_rt_list.generic, cvar, false);	/* it stands, over a preset that waits */
		}
		wrote |= on << i;
	}
	s_light_wrote = wrote;
	PagesRefresh();
}

/* an older build's r_presentation 1, whose effects are on whatever the switches hold, as the switches that it is: so that
   one of them can be moved. The renderer started with the 1 and decides them until it restarts. A server's 1 goes, and
   the switches stay as the player has them */
static void
LightOwn(const menucommon_s *item)
{
	const float pres = Cvar_PlayersNumber("r_presentation");

	if (VidRules_PresentationIndex(HeldValue("r_presentation")) != VIDPRES_ENHANCED)
	{
		return;
	}
	if (VidRules_PresentationIndex(pres) != VIDPRES_ENHANCED)
	{
		RTWrite(item, "r_presentation", va("%g", pres));
		return;
	}
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		if (VidRules_RTOverridden(i, s_built_renderer, RTAvailable(), pres))
		{
			RTWrite(item, VidRules_RTControl(i)->cvar, VidRules_RTEffective(i, s_built_renderer, 1, pres, 0) ? "1" : "0");
		}
	}
	RTWrite(item, "r_presentation", "0");
}

static qboolean
RowIsSwitch(const rtrow_t *r)
{
	return !r->tune && r->c->effect < 0;
}

static menucommon_s *
RowItem(rtrow_t *r)
{
	return (r->c->choices || RowIsSwitch(r)) ? &r->list.generic : &r->slider.generic;
}

/* the pair r_rt_sun_angles as two numbers, its default when it is not two; own: the player's, whatever a server's line
   wrote over it */
static void
RowPair(const vidrt_control_t *c, qboolean own, float *a, float *b)
{
	float def_a = 0.0f, def_b = 0.0f;
	const char *text = own ? Cvar_OwnString(c->cvar) : Held(c->cvar);
	const qboolean pair = sscanf(text, "%f %f", a, b) == 2;

	sscanf(c->def, "%f %f", &def_a, &def_b);

	/* a half that Metal does not take (rm_rtsun_angles_in), or no number, is the default's, shown and written back
	   with the other one (FIX443) */
	*a = (pair && 0.0f <= *a && *a <= 90.0f) ? *a : def_a;
	*b = (pair && 0.0f <= *b && *b < 360.0f) ? *b : def_b;
}

static const vidrt_control_t *
RowControl(const menucommon_s *g)
{
	return s_rt_rows[g->localdata[0]][g->localdata[1]].c;
}

static float
RowPairRead(const void *self)
{
	const vidrt_control_t *c = RowControl((const menucommon_s *)self);
	float a, b;

	RowPair(c, false, &a, &b);
	return (c->part == 1) ? a : b;
}

static void
RowPairWrite(void *self, float v)
{
	const vidrt_control_t *c = RowControl((const menucommon_s *)self);
	char text[32];
	float a, b;

	RowPair(c, true, &a, &b);	/* the other number is no server's, which would be saved with it */
	Com_sprintf(text, sizeof(text), "%g %g", (c->part == 1) ? v : a, (c->part == 2) ? v : b);
	Cvar_SetByPlayer(c->cvar, text);
}

/* the step of a list for what is in force; a slider reads its own as it draws */
static void
RowValue(rtrow_t *r)
{
	const vidrt_control_t *c = r->c;
	const float v = HeldValue(c->cvar);

	if (RowIsSwitch(r))
	{
		r->list.curvalue = RTAvailable() && VidRules_RTEffective(r->i, s_built_renderer, 1,
			HeldValue("r_presentation"), v);
	}
	else if (c->part == VIDTUNE_PART_DEBUG)
	{
		r->list.curvalue = DebugViewChosen();
	}
	else if (c->choices)
	{
		/* as the renderer reads each */
		r->list.curvalue = !strcmp(c->cvar, "r_rt_ao_scale") ? VidRules_AOScaleIndex(v) :
			!strcmp(c->cvar, "r_rt_ao_rays") ? VidRules_AORaysIndex(v) : VidRules_WaterHitsIndex(v);
	}
}

static vidrule_t
RowRule(const rtrow_t *r)
{
	const int available = RTAvailable();
	const float pres = HeldValue("r_presentation");
	const char *ab = Cvar_VariableString("r_rt_ab"), *why = NULL;
	const vidrt_control_t *c = r->c, *e = VidRules_RTControl(c->effect);
	int on = 1;
	vidrule_t rule;

	if (e && !strcmp(e->cvar, "r_rt_ao"))
	{
		const int ao_on = VidRules_AOOn(s_built_renderer, available, pres, ab, HeldValue("r_rt_ao"), &why);

		on = ao_on;
	}
	else if (e)
	{
		const float user = HeldValue(e->cvar);

		/* the B side of the comparison over the player's, as the renderer reads it (TASK266) */
		on = VidRules_RTWantedAB(c->effect, s_built_renderer, available, pres, ab, user);
		why = (!on && VidRules_RTWantedAB(c->effect, s_built_renderer, available, pres, NULL, user)) ?
			"off in B of the A/B comparison" : NULL;
	}
	else if (c->effect == VIDTUNE_EFFECT_ACCUM)
	{
		on = EffectsWanted(available, pres, ab, NULL, &why);
	}

	if (!r->tune)
	{
		rule = VidRules_RTRow(r->i, s_built_renderer, available, pres, (float)on);
	}
	else if (available && VidRules_TuneOverridden(r->i, s_built_renderer, available, pres))
	{
		rule = (vidrule_t){ 0, VidRules_DecidedText(pres) };
	}
	else
	{
		rule = VidRules_TuneItem(r->i, s_built_renderer, available, on);
	}

	if (!rule.enabled)
	{
		return (available && !on && why) ? (vidrule_t){ 0, why } : rule;
	}
	/* TASK260: the accumulation is RT7's, which only the bilateral denoiser runs */
	if (c->effect == VIDTUNE_EFFECT_ACCUM &&
		VidRules_DenoiserAccumOverridden(s_built_renderer, MetalModeMask(), DenoiserValue(), &why))
	{
		return (vidrule_t){ 0, why };
	}
	return (RowIsSwitch(r) && LightWaits()) ? (vidrule_t){ 1, LightWaitsText() } : rule;
}

/* a value of the list that the GPU lacks is "(n/a)" there, and shown with its reason while the cursor is on it */
static void
DenoiserShow(void)
{
	static const char *const names[] = { "off", "bilateral", "MetalFX", NULL };
	static const char *const na_names[] = { "off", "bilateral", "MetalFX (n/a)", NULL };
	static const char *const spatial_only[] = { "off", "bilateral", NULL };	/* the platform's */
	const qboolean lacks = !(MetalModeMask() & VIDMFX_DENOISED);
	const char *const *list = !VidRules_Has(PLATITEM_TEMPORAL) ? spatial_only : lacks ? na_names : names;
	const int set = VidRules_DenoiserIndex(DenoiserValue()), runs = (lacks && set == 2) ? 1 : set, was = s_denoiser;
	menulist_s *l = &s_denoiser_list;
	vidrule_t rule = VidRules_Item(VIDITEM_DENOISER, s_built_renderer, MetalModeMask(), LightNow() != VIDLIGHT_OFF);

	M_SetArmed(&s_denoiser, runs);
	if (runs != was || l->itemnames != (const char **)list || Menu_ItemAtCursor(&s_rt_menu) != (void *)l)
	{
		l->itemnames = (const char **)list;
		l->curvalue = runs;
	}
	if (!RTAvailable())
	{
		rule = VidRules_RTItem(-1, s_built_renderer, 0, 1);
	}
	else if (LightNow() == VIDLIGHT_RETRO)
	{
		rule = (vidrule_t){ 0, VidRules_DecidedText(VIDPRES_RETRO) };
	}
	else if (rule.enabled && lacks && l->curvalue == 2)
	{
		rule.text = "needs the MetalFX denoised scaler";
	}
	RTSetRule(&l->generic, rule);
}

/* the rows of the tables, on whichever page, from the cvars as they are now; returns a number that changes with them */
static unsigned
RowsShow(void)
{
	unsigned seen = 0;

	for (int p = 0; p < ROWS_PAGES; p++)
	{
		for (int n = 1; n <= VIDAT_ROWS; n++)
		{
			rtrow_t *r = &s_rt_rows[p][n];

			if (r->c)
			{
				RowValue(r);
				RTSetRule(RowItem(r), RowRule(r));
				seen = seen * 31 + r->list.curvalue * 2 + ((RowItem(r)->flags & QMF_GRAYED) != 0);
			}
		}
	}
	return seen;
}

/* the pages from the cvars as they are now */
static void
RTMenu_Show(void)
{
	static char title[48];
	const vidrule_t all = VidRules_RTItem(-1, s_built_renderer, RTAvailable(), 1);

	M_SetArmed(&s_rt_seen, (int)(RowsShow() & 0x7fffffff));
	DenoiserShow();

	snprintf(title, sizeof(title), "Ray tracing: %s", VidRules_LightName(LightNow()));
	s_rt_menu.title = title;

	RTSetRule(&s_rt_amounts_action.generic, all.enabled ? (vidrule_t){ 1, "sun, shade and water, in numbers" } : all);
	s_rt_defaults_action.generic.name = s_rt_reset_armed ? "yes, reset it" : "reset ray tracing";
	RTSetRule(&s_rt_defaults_action.generic, (all.enabled && s_rt_reset_armed) ?
		(vidrule_t){ 1, "again: every row here and the amounts" } : all);
}

/* a row was moved: a slider has written its own cvar, or its half of the pair */
static void
RowChanged(void *self)
{
	menucommon_s *g = (menucommon_s *)self;
	const rtrow_t *r = &s_rt_rows[g->localdata[0]][g->localdata[1]];
	const int step = r->list.curvalue;

	if (g->type != MTYPE_SPINCONTROL)
	{
		LeaveMark(g, r->c->cvar, r->slider.by_server);
		RTMenu_Show();
		return;
	}
	if (RowIsSwitch(r))
	{
		LightOwn(g);
		RTWrite(g, r->c->cvar, step ? "1" : "0");
		s_light_wrote = -1;
	}
	else if (r->c->part == VIDTUNE_PART_DEBUG)
	{
		/* one view at a time */
		for (int i = 1; i < VidRules_NumDebugViews(); i++)
		{
			Cvar_SetValueByPlayer(VidRules_DebugView(i), (i == step) ? 1.0f : 0.0f);
			MineNote(g, VidRules_DebugView(i));
		}
	}
	else
	{
		ItemWrite(g, r->c->cvar, !strcmp(r->c->cvar, "r_rt_ao_scale") ? VidRules_AOScaleValue(step) :
			r->c->min + r->c->step * (float)step);
	}
	PagesRefresh();
	RTMenu_Show();
}

static void
DenoiserChanged(void *unused)
{
	if (s_denoiser_list.curvalue < 2 || (MetalModeMask() & VIDMFX_DENOISED))
	{
		ItemWrite(&s_denoiser_list.generic, "r_rt_denoiser", s_denoiser_list.curvalue);
		PagesRefresh();   /* it decides the scaler's item */
	}
	RTMenu_Show();
}

/* the row at place n of the page, at y; NULL for none */
static menucommon_s *
RowInit(int page, int n, int y)
{
	static const int at[ROWS_PAGES] = { VIDAT_RT, VIDAT_AMOUNTS, VIDAT_ADVANCED };
	static const char *onoff[] = { "off", "on", NULL };
	rtrow_t *r = &s_rt_rows[page][n];
	menucommon_s *g;

	memset(r, 0, sizeof(*r));
	for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
	{
		const qboolean tune = i >= VidRules_RTNum();
		const int k = tune ? i - VidRules_RTNum() : i;
		const vidrt_control_t *c = tune ? VidRules_TuneControl(k) : VidRules_RTControl(k);

		if (c->at == at[page] + n)
		{
			*r = (rtrow_t){ .c = c, .tune = tune, .i = k };
		}
	}
	if (!r->c)
	{
		return NULL;
	}

	/* registered as the renderer does: saved with the configuration where it saves them */
	Cvar_Get(r->c->cvar, (r->c->part == VIDTUNE_PART_DEBUG) ? "0" : r->c->def, r->c->flags);

	g = RowItem(r);
	if (g == &r->list.generic)
	{
		g->type = MTYPE_SPINCONTROL;
		r->list.itemnames = r->c->choices ? (const char **)r->c->choices : onoff;
	}
	else
	{
		g->type = MTYPE_SLIDER;
		r->slider.cvar = (char *)r->c->cvar;
		r->slider.minvalue = r->c->min;
		r->slider.maxvalue = r->c->max;
		r->slider.slidestep = r->c->step;
		r->slider.printformat = (char *)r->c->format;
		r->slider.read = r->c->part ? RowPairRead : NULL;
		r->slider.write = r->c->part ? RowPairWrite : NULL;
	}
	g->name = r->c->label;
	g->y = y;
	g->callback = RowChanged;
	g->localdata[0] = page;
	g->localdata[1] = n;
	return g;
}

/* the row that flips A and B says which of them is on screen, by the label that r_rt_ab carries up to its '|': empty is A,
   a set of the player's has its name there, ten letters of it, so that two are told apart. The label's own words are the
   console's (RTP_Publish) */
static const char *
TuneSide(void)
{
	const char *spec = Cvar_VariableString("r_rt_ab");
	const char *bar = rm_ab_bar(spec);
	char side[64];

	if (!bar)
	{
		Q_strlcpy(s_tune_ab_text, "showing A", sizeof(s_tune_ab_text));
		return "your settings; Enter flips to B";
	}
	snprintf(side, sizeof(side), "%.*s", (int)(bar - spec), spec);
	if (!strncmp(side, "B: preset ", 10))
	{
		snprintf(s_tune_ab_text, sizeof(s_tune_ab_text), "showing %.10s", side + 10);
		return "B, a saved set; Enter flips to A";
	}
	Q_strlcpy(s_tune_ab_text, "showing B", sizeof(s_tune_ab_text));
	return "B, all at the default; Enter flips to A";
}

static void
TuneMenu_Rules(void)
{
	const int metal = VidRules_Renderer(s_built_renderer) == VIDREF_METAL;
	const char *nameerr = VidRules_PresetNameError(s_tune_name.buffer);
	const vidrule_t norule = { 0, "needs the Metal renderer" };

	const char *side = TuneSide();

	RTSetRule(&s_tune_ab.generic, metal ? (vidrule_t){ 1, side } : norule);
	RTSetRule(&s_tune_stock.generic, metal ? (vidrule_t){ 1, "B is every setting at its default" } : norule);
	RTSetRule(&s_tune_name.generic, (vidrule_t){ 1, "letters, digits, '_' and '-'" });
	RTSetRule(&s_tune_save.generic, nameerr ? (vidrule_t){ 0, nameerr } :
		(vidrule_t){ 1, "writes your settings under the name" });
	RTSetRule(&s_tune_load.generic, nameerr ? (vidrule_t){ 0, nameerr } :
		(vidrule_t){ 1, "the set becomes your settings" });
	RTSetRule(&s_tune_asb.generic, !metal ? norule : nameerr ? (vidrule_t){ 0, nameerr } :
		(vidrule_t){ 1, "B is the set; your settings stay" });
}

static void
TuneCommand(const char *verb)
{
	char cmd[96];

	/* the name is checked here too: it goes into a command line */
	if (VidRules_PresetNameError(s_tune_name.buffer))
	{
		return;
	}
	Com_sprintf(cmd, sizeof(cmd), "rt_preset %s %s\n", verb, s_tune_name.buffer);
	Cbuf_AddText(cmd);
}

/* "load set" and "keep the result", or the player's own line that loads a set, while the video page is open or under this
   one: a server's line that comes before it is left takes none of it (MineLeave). What a server's line loaded is no choice
   of theirs */
void
VID_MenuSetWritten(const char *cvar)
{
	/* the line is asked too: a server's that loads the number which the player has leaves them its writer */
	if (!s_video_open || Cbuf_ExecutingServerText() || HeldBy(cvar))
	{
		return;
	}
	MineNote(&s_tune_load.generic, cvar);
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		if (!strcmp(cvar, VidRules_RTControl(i)->cvar))
		{
			s_light_wrote = -1;	/* the player's own, also where "ray tracing..." had written the same */
		}
	}
}

static void TuneAB(void *unused) { Cbuf_AddText("rt_ab\n"); }
static void TuneStock(void *unused) { Cbuf_AddText("rt_ab stock\n"); }
static void TuneSave(void *unused) { TuneCommand("save"); }
static void TuneLoad(void *unused) { TuneCommand("load"); }
static void TuneAsB(void *unused) { TuneCommand("ab"); }

/* the rows of "Video: advanced" that came from the page "Tuning" (TASK391), from y down; returns the last one's y. The
   page is built anew with the renderer's start and after a choice, and the name that was typed stays */
static int
TuneRows(int y)
{
	y += 10;
	for (int n = 1; n <= VIDAT_ROWS; n++)
	{
		menucommon_s *g = RowInit(ROWS_ADVANCED, n, y + 10);

		if (g)
		{
			y = g->y;
			Menu_AddItem(&s_adv_menu, (void *)g);
		}
	}

	if (!s_tune_name.generic.name)
	{
		s_tune_name.generic.type = MTYPE_FIELD;
		s_tune_name.generic.name = "set name";
		s_tune_name.generic.flags = QMF_LEFT_JUSTIFY;
		Field_InitState(&s_tune_name, "", VIDPRESET_MAXNAME, 16);
	}

	GfxAction(&s_tune_ab, s_tune_ab_text, (y += 10), TuneAB);
	GfxAction(&s_tune_stock, "B is the default", (y += 10), TuneStock);
	s_tune_name.generic.y = (y += 10);
	GfxAction(&s_tune_save, "save set", (y += 10), TuneSave);
	GfxAction(&s_tune_load, "load set", (y += 10), TuneLoad);
	GfxAction(&s_tune_asb, "set as B", (y += 10), TuneAsB);
	Menu_AddItem(&s_adv_menu, (void *)&s_tune_ab);
	Menu_AddItem(&s_adv_menu, (void *)&s_tune_stock);
	Menu_AddItem(&s_adv_menu, (void *)&s_tune_name);
	Menu_AddItem(&s_adv_menu, (void *)&s_tune_save);
	Menu_AddItem(&s_adv_menu, (void *)&s_tune_load);
	Menu_AddItem(&s_adv_menu, (void *)&s_tune_asb);

	RowsShow();
	TuneMenu_Rules();
	return y;
}

static void
AdvancedShow(void)
{
	RTMenu_Show();
	TuneMenu_Rules();
}

/* a page opened from "Ray tracing" applies what waits there, as leaving it does: the light of 1997 under a switch that was
   set while an older build's Enhanced ran */
static void
RTApplyWaiting(void)
{
	if (LeaveWaits(&s_rt_menu, NULL))
	{
		LeaveRestart();
	}
}

/*
 * The settings optimizer's screen (TASK204; docs/plans/settings-optimizer.md,
 * vidrules.h's vidopt_t), behind "optimizer..." of "Video: advanced". It drives
 * the commands of optimize.c and rtpreset.c, and writes only optimize_rank
 * and optimize_target: the player's own settings (A) stay as they are
 * until "keep the result" on the page behind "see the result" (TASK391:
 * "flip A and B" and "accept", which did the same here, are gone). Every
 * item shown, greyed with its reason where it does not apply.
 */
_Static_assert(VIDOPT_NPRI == OPT_NPRI, "the screen's priorities are optsearch.h's");
_Static_assert(VIDOPT_RESOLUTION == OPT_RESOLUTION && VIDOPT_RT == OPT_RT && VIDOPT_HDR == OPT_HDR &&
	VIDOPT_UPSCALE == OPT_UPSCALE && VIDOPT_DENOISE == OPT_DENOISE && VIDOPT_PRESENTATION == OPT_PRESENTATION,
	"the screen's priorities are numbered as optsearch.h's");

static menuframework_s s_opt_menu;
static menuaction_s s_opt_action;   /* its door on "Video: advanced" */
static menulist_s s_opt_pri[VIDOPT_NPRI];
static menufield_s s_opt_target, s_opt_name;
static menuaction_s s_opt_run, s_opt_cancel, s_opt_review, s_opt_save;
static char s_opt_run_text[48], s_opt_hdr_why[64], s_opt_target_err[64], s_opt_name_err[64];
static char s_opt_note[96];   /* what the last save said */
static int s_opt_armed;   /* run was selected once: the warning is shown, the next select runs */
static const char *const s_opt_places[VIDOPT_NPRI + 2] = { "1st", "2nd", "3rd", "4th", "5th", "6th", "off", NULL };

/* the ranked priorities of optimize_rank, the default order where it does not parse */
static void
OptReadRank(int rank[VIDOPT_NPRI], int *n)
{
	char err[64];

	if (!OptSearch_ParseRank(Cvar_VariableString("optimize_rank"), rank, n, err, sizeof(err)))
	{
		for (int i = 0; i < VIDOPT_NPRI; i++)
		{
			rank[i] = (i == 0) ? OPT_RT : (i == 1) ? OPT_RESOLUTION : i;
		}
		*n = VIDOPT_NPRI;
	}
}

static void
OptWriteRank(const int rank[VIDOPT_NPRI], int n)
{
	char text[128] = "";

	for (int i = 0; i < n; i++)
	{
		Q_strlcpy(text + strlen(text), OptSearch_Word(rank[i]), (int)sizeof(text) - (int)strlen(text));
		if (i + 1 < n)
		{
			Q_strlcpy(text + strlen(text), " ", (int)sizeof(text) - (int)strlen(text));
		}
	}
	Cvar_SetByPlayer("optimize_rank", text);
}

static void
OptMenu_Values(void)
{
	int rank[VIDOPT_NPRI], n;

	OptReadRank(rank, &n);
	for (int p = 0; p < VIDOPT_NPRI; p++)
	{
		s_opt_pri[p].curvalue = VIDOPT_NPRI;
		for (int i = 0; i < n; i++)
		{
			if (rank[i] == p)
			{
				s_opt_pri[p].curvalue = i;
			}
		}
	}
}

static void
OptMenu_Rules(void)
{
	const int avail = (Cvar_VariableValue("r_rt_available") != 0);
	const vidrule_t hdr = HdrRule(VIDHDR_ITEM_ON, s_built_renderer, s_opt_hdr_why, sizeof(s_opt_hdr_why));
	const vidrule_t pres = VidRules_PresentationMode(
		VidRules_PresentationIndex(Cvar_VariableValue("r_presentation")), s_built_renderer, avail, MetalModeMask());
	const char *nameerr = VidRules_PresetNameError(s_opt_name.buffer);
	float ms;
	vidopt_in_t in;
	const vidopt_t items[VIDOPT_COUNT] = { VIDOPT_RESOLUTION, VIDOPT_RT, VIDOPT_HDR, VIDOPT_UPSCALE,
		VIDOPT_DENOISE, VIDOPT_PRESENTATION, VIDOPT_TARGET, VIDOPT_NAME, VIDOPT_RUN, VIDOPT_CANCEL,
		VIDOPT_REVIEW, VIDOPT_SAVE };
	menucommon_s *const gen[VIDOPT_COUNT] = { &s_opt_pri[0].generic, &s_opt_pri[1].generic,
		&s_opt_pri[2].generic, &s_opt_pri[3].generic, &s_opt_pri[4].generic, &s_opt_pri[5].generic,
		&s_opt_target.generic, &s_opt_name.generic, &s_opt_run.generic, &s_opt_cancel.generic,
		&s_opt_review.generic, &s_opt_save.generic };

	memset(&in, 0, sizeof(in));
	in.rt_available = avail;
	in.modemask = VidRules_ModeMask(Cvar_VariableValue("r_metalfx_modes"));
	in.hdr_why = hdr.enabled ? NULL : hdr.text;
	in.pres_why = pres.enabled ? NULL : pres.text;
	if (!OptSearch_ParseTarget(s_opt_target.buffer, &ms))
	{
		snprintf(s_opt_target_err, sizeof(s_opt_target_err), "a frame rate (60) or a frame time (12ms)");
		in.target_err = s_opt_target_err;
	}
	if (nameerr)
	{
		snprintf(s_opt_name_err, sizeof(s_opt_name_err), "%s", nameerr);
		in.name_err = s_opt_name_err;
	}
	in.running = (Cvar_VariableValue("optimize_state") != 0);
	in.have_result = Optimize_HasResult();
	{
		const char *b[RTPRESET_MAXROWS], *a[RTPRESET_MAXROWS];
		vidoptres_in_t res;

		Optimize_View(&res, b, a);
		in.have_ended = (res.outcome != VIDOPTRES_NONE && res.outcome != VIDOPTRES_RUNNING);
	}

	for (int i = 0; i < VIDOPT_COUNT; i++)
	{
		RTSetRule(gen[i], VidRules_Optimize(items[i], s_built_renderer, &in));
	}

	/* the warning, before anything is run: the benchmark ends the current game, and plays once more to time the
	   player's settings (TASK338) */
	if (s_opt_armed && !(s_opt_run.generic.flags & QMF_GRAYED))
	{
		snprintf(s_opt_run_text, sizeof(s_opt_run_text), "run: ends the game");
		s_opt_run.generic.statusbar = VIDOPT_ARMED;
	}
	else
	{
		M_SetArmed(&s_opt_armed, 0);
		snprintf(s_opt_run_text, sizeof(s_opt_run_text), "run");
	}

	Menu_SetStatusBar(&s_opt_menu, s_opt_note[0] ? s_opt_note : "your settings stay until you keep it");
}

static void
OptRankChanged(void *self)
{
	const menulist_s *l = (const menulist_s *)self;
	int rank[VIDOPT_NPRI], n;

	OptReadRank(rank, &n);
	if (VidRules_OptimizeMove(rank, &n, l->generic.localdata[0], l->curvalue))
	{
		OptWriteRank(rank, n);
		MineNote(&l->generic, "optimize_rank");
	}
	OptMenu_Values();
	OptMenu_Rules();
}

static void
OptRun(void *unused)
{
	char cmd[96];
	float ms;

	if ((s_opt_run.generic.flags & QMF_GRAYED) || !OptSearch_ParseTarget(s_opt_target.buffer, &ms) ||
		VidRules_PresetNameError(s_opt_name.buffer))
	{
		return;
	}
	if (!s_opt_armed)
	{
		/* told first: nothing runs on this select */
		M_SetArmed(&s_opt_armed, 1);
		OptMenu_Rules();
		return;
	}
	M_SetArmed(&s_opt_armed, 0);
	if (s_opt_target.generic.touched)
	{
		Cvar_SetByPlayer("optimize_target", s_opt_target.buffer);
	}
	else
	{
		Cvar_SetBack("optimize_target", s_opt_target.buffer, s_opt_target.by_server);
	}
	Com_sprintf(cmd, sizeof(cmd), "optimize run %s\n", s_opt_name.buffer);
	Optimize_FromMenu();   /* its end opens the result screen (TASK332) */
	RunLine(cmd);
}

/*
 * The optimizer's result screen (TASK332; vidrules.h's vidoptres_t). It
 * shows what the last run left, live: while a run is on, the trial and
 * the cap; at its end, the target, the player's settings as timed before
 * the first trial (TASK338) and the result, and each
 * setting the result changes. Keep writes the result's own rows as B shows
 * them (RTPreset_LoadSet; every other setting stays as it is), flip is
 * rt_ab, and every way out but keep puts back the B side and A/B state
 * from before the run (the close hook), so nothing is kept unchosen.
 *
 * Every changed setting is listed, one line each. A result sets at most
 * OPT_NCV settings (optimize.c's Opt_Set), and B differs from A only
 * there: RTPreset_PublishSet reads every other row as Opt_KeepRows reads
 * A, at the same moment. So the lines are the text's and OPT_NCV more. At
 * the smallest virtual height, 240, the longest list (four lines of text
 * and OPT_NCV changes) and the four items are 19 rows, 190 units, and the
 * room between the banner (32 tall) and the status bar is 190 (OptResPlace):
 * tests/menu/videomenu_test.c draws it.
 */
#define OPTRES_MAXCHANGES OPT_NCV

static menuframework_s s_optres_menu;
static menuaction_s s_optres_items[VIDOPTRES_NCHOICES];
static char s_optres_lines[VIDOPTRES_LINES + OPTRES_MAXCHANGES][VIDOPTRES_LINELEN];
static int s_optres_nlines;
static int s_optres_open;

_Static_assert(sizeof(s_optres_lines) / sizeof(s_optres_lines[0]) >= VIDOPTRES_LINES + OPT_NCV,
	"the result screen lists every setting a result may set");

/* the screen's place, in the menu's units: the title, the lines, a blank row and the items, centred, ending
   above the status bar, the last 8; closer together where it would not fit. Returns the rows from the first line to the first item */
static int
OptResPlace(menuframework_s *m, int nlines)
{
	menurect_t in;
	Menu_Frame(m, &in);	/* the whole window, or the panel beside the view (TASK390) */
	const float top = in.y / SCR_GetMenuScale(), vh = in.h / SCR_GetMenuScale();
	const int fits = 20 + 10 * (nlines + 1 + VIDOPTRES_NCHOICES) <= vh - 8, gap = fits ? 1 : 0, title = fits ? 20 : 12;
	const float y = (vh - 10 * (nlines + gap + VIDOPTRES_NCHOICES) - title) / 2;

	m->y = (int)(top + ((y > 0) ? y : 0)) + title;
	m->titlegap = 10 * (nlines + gap) + title;	/* from it to the first item, with the lines between them */
	return nlines + gap;
}

/* the lines and the items' greying from the run as it is now; the items below the lines */
static void
OptRes_Build(void)
{
	const char *before[RTPRESET_MAXROWS], *after[RTPRESET_MAXROWS];
	vidoptres_in_t in;
	const int rows = Optimize_View(&in, before, after);
	int n = VidRules_OptimizeText(&in, s_optres_lines);
	int first;

	if (rows && in.nchanges && !in.kept)
	{
		/* every one: no more than OPTRES_MAXCHANGES differ (above) */
		const int k = VidRules_OptimizeChanges(before, after, rows, &s_optres_lines[n], OPTRES_MAXCHANGES);

		n += (k < OPTRES_MAXCHANGES) ? k : OPTRES_MAXCHANGES;
	}
	s_optres_nlines = n;
	first = OptResPlace(&s_optres_menu, n);

	for (int i = 0; i < VIDOPTRES_NCHOICES; i++)
	{
		/* past LCOLUMN_OFFSET: the labels start a letter after the lines, which leaves the cursor its place in a window
		   that is no wider than a line (TASK384) */
		s_optres_items[i].generic.x = (int)((8 - LCOLUMN_OFFSET) * SCR_GetMenuScale());
		s_optres_items[i].generic.y = 10 * (first + i);
		RTSetRule(&s_optres_items[i].generic, VidRules_OptimizeChoice(i, &in));
	}
	/* flipping shows the difference in the view behind, where there is one; dimmed for the rest, to be read */
	s_optres_menu.keepview = (cls.state == ca_active) && rows && !in.kept;
}

static void
OptResDo(void *self)
{
	const menuaction_s *a = (const menuaction_s *)self;

	if (a->generic.flags & QMF_GRAYED)
	{
		return;
	}
	switch (a->generic.localdata[0])
	{
		case VIDOPTRES_KEEP:
			Optimize_Choose(OPTCHOICE_KEEP);
			break;
		case VIDOPTRES_FLIP:
			Optimize_Choose(OPTCHOICE_FLIP);
			break;
		case VIDOPTRES_CANCEL:
			Cbuf_AddText("optimize cancel\n");
			break;
		default:
			/* the close hook puts back the state before the run */
			Default_MenuKey(&s_optres_menu, K_ESCAPE);
			break;
	}
}

static void
OptResClose(menuframework_s *m)
{
	/* any way out but keep: the B side and A/B state as before the run (nothing when kept or none is on B) */
	Optimize_Choose(OPTCHOICE_BACK);
	s_optres_open = 0;
}

static void
OptResDraw(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();
	menurect_t in;
	int x;

	OptRes_Build();   /* and its place */
	Menu_Frame(m, &in);
	x = (int)((in.w - VIDOPTRES_LINELEN * 8 * scale) / 2);
	m->x = in.x + ((x > 0) ? x : 0);
	for (int i = 0; i < s_optres_nlines; i++)
	{
		Menu_DrawString(m->x, m->y + 10 * i, s_optres_lines[i]);
	}
	Default_MenuDraw(m);
}

/* the screen, from the optimizer's page, at the end of the menu's run (optimize.c's show hook) and while a run is on */
void
M_Menu_OptimizeResult_f(void)
{
	if (s_optres_open)
	{
		return;   /* shown already: it draws the run as it is now */
	}
	memset(&s_optres_menu, 0, sizeof(s_optres_menu));
	s_optres_menu.title = "Optimizer result";
	s_optres_menu.preview = 1;	/* "flip before / after" shows in the view beside the lines */
	for (int i = 0; i < VIDOPTRES_NCHOICES; i++)
	{
		menuaction_s *a = &s_optres_items[i];

		memset(a, 0, sizeof(*a));
		a->generic.type = MTYPE_ACTION;
		a->generic.flags = QMF_LEFT_JUSTIFY;
		a->generic.name = VidRules_OptimizeChoiceLabel(i);
		a->generic.localdata[0] = i;
		a->generic.callback = OptResDo;
		Menu_AddItem(&s_optres_menu, (void *)a);
	}
	/* opened again: the result on B again, to flip and keep */
	Optimize_Choose(OPTCHOICE_OPEN);
	OptRes_Build();
	/* the cursor on the first live item, or on "go back" when the player's settings meet the target (TASK338) */
	{
		vidoptres_in_t in;
		const char *before[RTPRESET_MAXROWS], *after[RTPRESET_MAXROWS];

		Optimize_View(&in, before, after);
		s_optres_menu.cursor = VidRules_OptimizeCursor(&in);
	}
	s_optres_menu.draw = OptResDraw;
	s_optres_menu.key = Default_MenuKey;
	s_optres_menu.close = OptResClose;
	M_PushMenu(&s_optres_menu);
	if (M_GetActiveMenu() != &s_optres_menu)
	{
		/* refused (a full menu stack): not open, so its close hook will not run; the result off B again */
		Optimize_Choose(OPTCHOICE_BACK);
		return;
	}
	s_optres_open = 1;
}

static void OptCancel(void *unused) { if (!(s_opt_cancel.generic.flags & QMF_GRAYED)) { Cbuf_AddText("optimize cancel\n"); } }
static void OptReview(void *unused) { if (!(s_opt_review.generic.flags & QMF_GRAYED)) { M_Menu_OptimizeResult_f(); } }

/* the result saved under the name in the field, whether it is on B or not: the page of the result, left, has taken it off */
static void
OptSave(void *unused)
{
	if ((s_opt_save.generic.flags & QMF_GRAYED) || VidRules_PresetNameError(s_opt_name.buffer))
	{
		return;
	}
	snprintf(s_opt_note, sizeof(s_opt_note), Optimize_SaveResult(s_opt_name.buffer) ?
		"saved the result as %s" : "the result was not saved", s_opt_name.buffer);
	s_opt_note[VIDRULE_MAXTEXT] = '\0';	/* a long name is cut: both ends of a longer line would be */
}

static void
OptDraw(menuframework_s *m)
{
	/* the cursor off run takes the warning back */
	if (s_opt_armed && Menu_ItemAtCursor(m) != (void *)&s_opt_run)
	{
		M_SetArmed(&s_opt_armed, 0);
	}
	OptMenu_Values();
	OptMenu_Rules();
	Default_MenuDraw(m);
}

static void
OptAddAction(menuaction_s *a, const char *name, int y, void (*fn)(void *))
{
	memset(a, 0, sizeof(*a));
	a->generic.type = MTYPE_ACTION;
	a->generic.name = name;
	a->generic.x = 0;
	a->generic.y = y;
	a->generic.callback = fn;
	Menu_AddItem(&s_opt_menu, (void *)a);
}

static void
OptAddField(menufield_s *f, const char *label, const char *text, int len, int y)
{
	memset(f, 0, sizeof(*f));
	f->generic.type = MTYPE_FIELD;
	f->generic.name = label;
	f->generic.flags = QMF_LEFT_JUSTIFY;
	f->generic.x = 0;
	f->generic.y = y;
	Field_InitState(f, text, len, 16);
	Menu_AddItem(&s_opt_menu, (void *)f);
}

static void
OptMenu_Init(void)
{
	int y = 0;

	memset(&s_opt_menu, 0, sizeof(s_opt_menu));
	s_opt_menu.title = "Optimizer";
	s_opt_menu.keepview = s_opt_menu.preview = 1;
	M_SetArmed(&s_opt_armed, 0);
	s_opt_note[0] = '\0';

	/* registered as optimize.c does: saved with the configuration */
	Cvar_Get("optimize_rank", OPTIMIZE_RANK_DEFAULT, OPTIMIZE_RANK_FLAGS);
	Cvar_Get("optimize_target", OPTIMIZE_TARGET_DEFAULT, OPTIMIZE_TARGET_FLAGS);
	Cvar_Get("optimize_state", OPTIMIZE_STATE_DEFAULT, OPTIMIZE_STATE_FLAGS);

	for (int p = 0; p < VIDOPT_NPRI; p++)
	{
		menulist_s *l = &s_opt_pri[p];
		const qboolean there = (p == VIDOPT_HDR) ? VidRules_Has(PLATITEM_HDR) :
			(p == VIDOPT_DENOISE) ? VidRules_Has(PLATITEM_TEMPORAL) : true;

		memset(l, 0, sizeof(*l));
		l->generic.type = MTYPE_SPINCONTROL;
		l->generic.name = VidRules_OptimizeLabel(p);
		l->generic.x = 0;
		l->generic.y = (y += there ? 10 : 0);
		l->generic.localdata[0] = p;
		l->generic.callback = OptRankChanged;
		l->itemnames = s_opt_places;
		if (there)
		{
			Menu_AddItem(&s_opt_menu, (void *)l);
		}
	}

	OptAddField(&s_opt_target, VidRules_OptimizeLabel(VIDOPT_TARGET), Cvar_VariableString("optimize_target"), 12,
		(y += 20));
	s_opt_target.by_server = Cvar_ServerWrote("optimize_target");
	OptAddField(&s_opt_name, VidRules_OptimizeLabel(VIDOPT_NAME), "optimized", VIDPRESET_MAXNAME, (y += 16));	/* under the box of the one above */
	OptAddAction(&s_opt_run, s_opt_run_text, (y += 20), OptRun);
	OptAddAction(&s_opt_cancel, VidRules_OptimizeLabel(VIDOPT_CANCEL), (y += 10), OptCancel);
	OptAddAction(&s_opt_review, VidRules_OptimizeLabel(VIDOPT_REVIEW), (y += 20), OptReview);
	OptAddAction(&s_opt_save, VidRules_OptimizeLabel(VIDOPT_SAVE), (y += 10), OptSave);

	OptMenu_Values();
	OptMenu_Rules();
	s_opt_menu.layout = Menu_LayoutLeft;
	Menu_Layout(&s_opt_menu);
}

static void
OpenOptimizer(void *unused)
{
	OptMenu_Init();
	s_opt_menu.draw = OptDraw;
	s_opt_menu.key = Default_MenuKey;

	M_PushMenu(&s_opt_menu);
}

/* every row of the page and of its amounts back to its default, those too that ray tracing decides itself now. Asked
   first: they cannot be had back */
static void
RTResetDefaults(void *unused)
{
	const menucommon_s *item = &s_rt_defaults_action.generic;
	const int armed = s_rt_reset_armed;

	M_SetArmed(&s_rt_reset_armed, !armed);
	if (armed)
	{
		LightOwn(item);
		for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
		{
			const vidrt_control_t *c = (i < VidRules_RTNum()) ? VidRules_RTControl(i) :
				VidRules_TuneControl(i - VidRules_RTNum());

			if (c->at >= VIDAT_RT && c->at < VIDAT_ADVANCED)
			{
				RTWrite(item, c->cvar, c->def);
			}
		}
		RTWrite(item, "r_rt_denoiser", "1");
		s_light_mix = 0;	/* the switches that the question named, */
		s_light_wrote = -1;	/* and those that the row keeps */
		PagesRefresh();
	}
	RTMenu_Show();
}

static void
RTDraw(menuframework_s *m)
{
	NowCheck();
	/* the cursor off the row takes the question back, as on the page of the options */
	if (Menu_ItemAtCursor(m) != (void *)&s_rt_defaults_action)
	{
		M_SetArmed(&s_rt_reset_armed, 0);
	}
	RTMenu_Show();
	RowsDraw(m);
}

static void
OpenAmounts(void *unused)
{
	int y = 0;

	RTApplyWaiting();
	memset(&s_amounts_menu, 0, sizeof(s_amounts_menu));
	s_amounts_menu.title = "Ray tracing: amounts";
	s_amounts_menu.keepview = s_amounts_menu.preview = 1;

	for (int n = 1; n <= VIDAT_ROWS; n++)
	{
		menucommon_s *g = RowInit(ROWS_AMOUNTS, n, y + 10);

		if (g)
		{
			y = g->y;
			Menu_AddItem(&s_amounts_menu, (void *)g);
		}
	}

	RTMenu_Show();
	s_amounts_menu.layout = Menu_LayoutLeft;
	Menu_Layout(&s_amounts_menu);
	s_amounts_menu.draw = RTDraw;
	s_amounts_menu.key = PageKey;
	s_amounts_menu.close = LeavePage;

	M_PushMenu(&s_amounts_menu);
}

static void
RTAction(menuaction_s *a, const char *name, int y, void (*fn)(void *))
{
	memset(a, 0, sizeof(*a));
	a->generic.type = MTYPE_ACTION;
	a->generic.name = name;
	a->generic.y = y;
	a->generic.callback = fn;
}

static void
RTMenu_Init(void)
{
	int y = 0;

	memset(&s_rt_menu, 0, sizeof(s_rt_menu));
	s_rt_menu.keepview = s_rt_menu.preview = 1;
	M_SetArmed(&s_rt_reset_armed, 0);

	for (int n = 1; n <= VIDAT_ROWS; n++)
	{
		menucommon_s *g = RowInit(ROWS_RT, n, y + 10);

		if (g)
		{
			y = g->y;
			Menu_AddItem(&s_rt_menu, (void *)g);
		}
		else if (n == VIDRT_SWITCHES + 1)
		{
			/* the place that the tables leave free: r_rt_denoiser is in no saved set, and an older build would refuse a
			   set that had it */
			memset(&s_denoiser_list, 0, sizeof(s_denoiser_list));
			s_denoiser_list.generic.type = MTYPE_SPINCONTROL;
			s_denoiser_list.generic.name = "denoiser";
			s_denoiser_list.generic.y = (y += 20);
			s_denoiser_list.generic.callback = DenoiserChanged;
			Menu_AddItem(&s_rt_menu, (void *)&s_denoiser_list);
		}
	}

	RTAction(&s_rt_amounts_action, "amounts...", (y += 20), OpenAmounts);
	RTAction(&s_rt_defaults_action, "reset ray tracing", (y += 10), RTResetDefaults);
	Menu_AddItem(&s_rt_menu, (void *)&s_rt_amounts_action);
	Menu_AddItem(&s_rt_menu, (void *)&s_rt_defaults_action);

	RTMenu_Show();
	/* the items on the left, the view to their right left clear to judge */
	s_rt_menu.layout = Menu_LayoutLeft;
	Menu_Layout(&s_rt_menu);
}

/* the page behind "ray tracing...". What waits applies first, a preset and "all light" too, so that the page and the
   picture beside it are of what it says */
static void
OpenRTOptions(void *unused)
{
	GfxForPage();
	if (LeaveWaits(&s_video_menu, &s_rt_list.generic))	/* the page is about the light that runs; no other row's restart */
	{
		LeaveRestart();
	}
	RTMenu_Init();
	s_rt_menu.draw = RTDraw;
	s_rt_menu.key = PageKey;
	s_rt_menu.close = LeavePage;	/* its switches are the preset's too */

	M_PushMenu(&s_rt_menu);
}

static void
LightInit(int y)
{
	const vidrt_control_t *p = VidRules_Presentation();

	Cvar_Get(p->cvar, p->def, p->flags);   /* saved with the configuration, as the renderer registers it */

	memset(&s_rt_list, 0, sizeof(s_rt_list));
	s_rt_list.generic.type = MTYPE_SPINCONTROL;
	s_rt_list.generic.name = "ray tracing...";
	s_rt_list.generic.y = y;
	s_rt_list.generic.callback = LightChanged;
	s_rt_list.generic.open = OpenRTOptions;
}

/*
 * The performance display (TASK334, vidrules.h): live, never at apply.
 * Every value is shown; the Metal HUD off ref_metal is marked,
 * with the reason in the status bar, and choosing it writes nothing.
 */
static menulist_s s_perf_list;
static char s_perf_text[VIDPERF_COUNT][48];
static const char *s_perf_names[VIDPERF_COUNT + 1];

static const char *
PerfDisplayHelp(const char *why)
{
	return why ? why : "frame rate and times on the screen";
}

static void
PerfDisplayChanged(void *unused)
{
	const perfmode_t r = PerfDisplay_Mode(s_perf_list.curvalue, s_built_renderer);
	float showfps, hud;

	s_perf_list.generic.statusbar = PerfDisplayHelp(r.text);
	if (r.enabled)
	{
		PerfDisplay_Values(s_perf_list.curvalue, &showfps, &hud);
		Cvar_SetValueByPlayer("cl_showfps", showfps);
		Cvar_SetValueByPlayer("metal_hud", hud);
		LeaveMark(&s_perf_list.generic, "cl_showfps", false);
		LeaveMark(&s_perf_list.generic, "metal_hud", false);
	}
}

static void
PerfDisplayInit(int y)
{
	for (int m = 0; m < VIDPERF_COUNT; m++)
	{
		const perfmode_t r = PerfDisplay_Mode(m, s_built_renderer);

		snprintf(s_perf_text[m], sizeof(s_perf_text[m]), r.enabled ? "%s" : "%s (n/a)",
			PerfDisplay_Name(m));
		s_perf_names[m] = s_perf_text[m];
	}
	s_perf_names[VIDPERF_COUNT] = NULL;

	memset(&s_perf_list, 0, sizeof(s_perf_list));
	s_perf_list.generic.type = MTYPE_SPINCONTROL;
	s_perf_list.generic.name = "performance info";
	s_perf_list.generic.x = 0;
	s_perf_list.generic.y = y;
	s_perf_list.generic.callback = PerfDisplayChanged;
	s_perf_list.itemnames = s_perf_names;
	s_perf_list.curvalue = PerfDisplay_Index(Cvar_VariableValue("cl_showfps"),
			Cvar_VariableValue("metal_hud"));
	s_perf_list.generic.statusbar = PerfDisplayHelp(PerfDisplay_Mode(s_perf_list.curvalue, s_built_renderer).text);
}

/*
 * The graphics presets (TASK354, vidrules.h): the first item of the video
 * menu, Performance, Balanced, Quality or Custom, and the page of their
 * actions. A preset is written as the player leaves the page (GfxLeave), or
 * opens a page from it, which builds on the preset (GfxForPage), but not
 * over an item of the page that was moved after it (s_gfx_own); one restart
 * covers it and the page's other changes, asked for only when the renderer
 * does not run a value it takes at a restart. The player's own values are
 * kept (vid_preset_saved) before the first preset is written, and nothing
 * is written for a player who never chooses one.
 */
static const char *s_gfx_names[VIDGFX_CUSTOM + 2];
static int s_gfx_opened;   /* what the cvars matched when the page was built */
static int s_gfx_look;     /* and the look of it that they hold (VidRules_GfxLook), -1 for Custom */

static int s_gfx_back;	/* what: a preset, VIDGFX_CUSTOM for the player's own settings, -1 for nothing */
static qboolean s_gfx_speed_ended;	/* the page was opened by the end of a measurement */
static int s_gfx_stale;	/* its name picks it again */

/* "Textures and models" (below, OpenTextures) */
menuframework_s s_tex_menu;
static menulist_s s_tex_switch;	/* its door: "fine textures..." on the video page */
static menulist_s s_tex_models_list;
static menufield_s s_tex_pak;
static menuaction_s s_tex_import;
static qboolean s_tex_copies, s_tex_models;	/* the files are there */
static qboolean s_tex_look;	/* the door's page is on top again, and a run can have made some: it looks anew, once */
static int s_tex_lines;	/* the upscale_textures lines run at that look; -1: a run was on */

static void TexturesItems(void);

static int
GfxAvailable(void)
{
	return Cvar_VariableValue("r_rt_available") != 0;
}

/* how "measure speed" is stopped: with a tap where there may be no key */
#define GFX_STOPS ((VidRules_Platform() == VIDPLAT_MAC) ? "Esc stops" : "a tap stops")

/* the speed that was measured on this GPU ("measure speed"), 0 for none */
static float
GfxMeasured(void)
{
	return (float)VidRules_GfxSpeedKept(Cvar_VariableString(VIDGFX_SPEED_CVAR), Cvar_VariableString("r_gpu"));
}

/* what the fit rests on */
static qboolean
GfxGuess(void)
{
	return !GfxMeasured() && VidRules_GfxGuessed(Cvar_VariableString("r_gpu"));
}

static qboolean s_gfx_servers_size;	/* the renderer started at a size that a server's line had a part in */

/* a server's line wrote one of the cvars that decide the size of the frame: SetMode of the renderer and
   GLimp_InitGraphics read them, vid_displayindex picks the screen, and vid_rate one of two modes of the same size in
   points that may differ in pixels */
static qboolean
GfxServersSize(void)
{
	static const char *const cvars[] = { "r_mode", "r_customwidth", "r_customheight", "vid_fullscreen",
		"vid_highdpiaware", "vid_displayindex", "vid_rate" };

	for (int i = 0; i < ARRLEN(cvars); i++)
	{
		if (Cvar_ServerWrote(cvars[i]))
		{
			return true;
		}
	}
	return false;
}

/* the size of the frame is the player's; else it does not choose what is saved as theirs. A server's line that no
   restart followed leaves the frame as it was */
static qboolean
GfxSizeKnown(void)
{
	return !s_gfx_servers_size;
}

/* the look that preset p gives now, at the size of the frame; 0 x 0 is not known, and taken as VIDGFX_REF_W x
   VIDGFX_REF_H. A frame of more pixels than that counts whoever set its size: the look is only the lighter for it.
   The speed of the GPU, the M6's being 1, is the one measured on this device, else by its family and name, as the
   renderer says (r_gpu) */
static int
GfxLookFor(int p)
{
	const char *gpu = Cvar_VariableString("r_gpu");
	const float measured = GfxMeasured();
	const qboolean fits = GfxSizeKnown() ||
		(double)viddef.width * viddef.height > (double)VIDGFX_REF_W * VIDGFX_REF_H;

	return VidRules_GfxFit(p, (measured > 0) ? measured : VidRules_GfxSpeed(gpu), VidRules_GfxTraced(gpu),
		fits ? viddef.width : 0, fits ? viddef.height : 0, GfxAvailable(), MetalModeMask());
}

/* the display can show HDR with that look, by the rule of the page's own item: Quality turns it on there (FIX534) */
static int
GfxDisplayHdr(int look)
{
	const vidgfx_look_t *l = VidRules_GfxLook(look);

	return l && VidRules_Hdr(VIDHDR_ITEM_ON, s_built_renderer, VidRules_Platform(), HdrHeadroom(),
		(float)atof(l->presentation), 0.0f).enabled;
}

/* the table's cvars as they are now */
static void
GfxValues(const char *vals[VIDGFX_ROWS])
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		vals[i] = Held(VidRules_GfxRow(i)->cvar);
	}
}

/* the text of cvar as the rows of the video page show it: a preset that waits for the page to be left has its values there
   at once (GfxLeave writes the same ones), but for what the player moved after it */
static const char *
Shown(const char *cvar)
{
	const int p = GfxChosen(), look = (p < 0) ? -1 : GfxLookChosen(p);

	for (int i = 0; p >= 0 && i < VidRules_GfxNum(); i++)
	{
		const char *v = (s_gfx_own & (1u << i)) ? NULL :
			VidRules_GfxValue(look, i, MetalModeMask(), p == VIDGFX_QUALITY && GfxDisplayHdr(look));

		if (v && !strcmp(cvar, VidRules_GfxRow(i)->cvar))
		{
			return v;
		}
	}
	return Held(cvar);
}

/* the table's values in one number: another one, and a line of the console's or of a server's has changed one */
static unsigned
GfxSeen(void)
{
	const char *vals[VIDGFX_ROWS];
	unsigned seen = 0;

	GfxValues(vals);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		for (const char *c = vals[i]; *c; c++)
		{
			seen = seen * 31 + (unsigned char)*c;
		}
		seen = seen * 31 + 1;
	}
	return seen;
}

/* the preset the cvars hold now, VIDGFX_CUSTOM for none, and its look: the one the player applied last, with the look
   chosen then, whatever the size is now, or with the one for this size. No other preset is it then, whatever the player
   set by hand: they did not choose it (TASK389). With no word of one in the save, an older build's, each preset can be.
   While the speed is measured what they hold after it counts (Held) */
static int
GfxInForce(int *look)
{
	const char *vals[VIDGFX_ROWS];
	int hdr;
	const int applied = VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), look, &hdr);

	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		vals[i] = Held(VidRules_GfxRow(i)->cvar);
	}
	if (*look >= 0 && VidRules_GfxHolds(vals, *look, GfxAvailable(), MetalModeMask(),
		VidRules_GfxHdr(applied, hdr, GfxDisplayHdr(*look))))
	{
		return applied;
	}
	for (int p = (applied < 0) ? 0 : applied; p < ((applied < 0) ? VIDGFX_COUNT : applied + 1); p++)
	{
		*look = GfxLookFor(p);
		if (VidRules_GfxHolds(vals, *look, GfxAvailable(), MetalModeMask(),
			VidRules_GfxHdr(p, hdr, GfxDisplayHdr(*look))))
		{
			return p;
		}
	}
	*look = -1;
	return VIDGFX_CUSTOM;
}

/* the preset that the player chose last, with its look, where a value of it was changed since and the cvars hold no
   other one; -1: one is in force, or none was chosen */
static int
GfxByHand(int *look)
{
	int hdr, now;
	const int p = VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), look, &hdr);

	if (p < 0 || GfxInForce(&now) != VIDGFX_CUSTOM)
	{
		return -1;
	}
	*look = (*look < 0) ? GfxLookFor(p) : *look;	/* an older build's save has none */
	return p;
}

/* which values are the preset's: VidRules_GfxMark of each row, for the preset that waits, else for the one in force, else
   for the one that was changed by hand; that one is returned. Without any of them all are 0, and -1 is returned */
static int
GfxMarks(int marks[VIDGFX_ROWS])
{
	const char *vals[VIDGFX_ROWS];
	const int waits = GfxChosen();
	int look, was, hdr, p = GfxInForce(&look);

	VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), &was, &hdr);
	if (waits >= 0)
	{
		p = waits;
		look = GfxLookChosen(p);
		hdr = VidRules_GfxHdr(p, p == VIDGFX_QUALITY && GfxDisplayHdr(look), GfxDisplayHdr(look));	/* as once applied */
	}
	else
	{
		p = (p == VIDGFX_CUSTOM) ? GfxByHand(&look) : p;
		hdr = (p < 0) ? 0 : VidRules_GfxHdr(p, hdr, GfxDisplayHdr(look));
	}
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		vals[i] = Shown(VidRules_GfxRow(i)->cvar);
	}
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		marks[i] = (p < 0) ? 0 : VidRules_GfxMark(vals, look, i, GfxAvailable(), MetalModeMask(), hdr);
	}
	return p;
}

/* the '*' before the value of each row that the preset chose, on the video page and on the pages behind it: a row that
   shows more than one setting has it while none of them was changed */
static void
StarsShow(void)
{
	static menucommon_s *const rows[][3] = {	/* each row of the table: Video's, and the one behind it */
		{ &s_rt_list.generic },
		{ &s_mfx_list.generic, &s_mfx_scaler_list.generic },
		{ &s_mfx_list.generic, &s_mfx_scale_list.generic },
		{ &s_denoiser_list.generic },
		{ &s_af_list.generic },
		{ &s_tex_models_list.generic },
		{ &s_tex_switch.generic },
		{ &s_hdr_list.generic },
		{ &s_rt_list.generic, &s_rt_rows[ROWS_RT][1].list.generic },
		{ &s_rt_list.generic, &s_rt_rows[ROWS_RT][2].list.generic },
		{ &s_rt_list.generic, &s_rt_rows[ROWS_RT][3].list.generic },
		{ &s_rt_list.generic, &s_rt_rows[ROWS_RT][4].list.generic },
		{ &s_rt_list.generic, &s_rt_rows[ROWS_RT][5].list.generic },
	};
	int marks[VIDGFX_ROWS];

	_Static_assert(ARRLEN(rows) == VIDGFX_ROWS, "a setting of the presets without its row");
	GfxMarks(marks);
	for (int pass = 1; pass >= -1; pass--)	/* all without it; then those with a value of the preset's; less the changed */
	{
		for (int i = 0; i < ARRLEN(rows); i++)
		{
			for (int k = 0; rows[i][k]; k++)
			{
				if (pass == 1)
				{
					rows[i][k]->flags &= ~QMF_STAR;
				}
				else if (pass == 0 && marks[i] > 0)
				{
					rows[i][k]->flags |= QMF_STAR;
				}
				else if (pass < 0 && marks[i] < 0)
				{
					rows[i][k]->flags &= ~QMF_STAR;
				}
			}
		}
	}
}

/* Quality, with that look, would turn HDR on now, and it is off */
static qboolean
GfxHdrWaits(int p, int look)
{
	return p == VIDGFX_QUALITY && GfxDisplayHdr(look) && HeldValue("r_hdr") != 1.0f;
}

/* the preset in force would be another look now: the size of the frame changed, say, but not while that size is not
   known, for there is nothing to fit it to; or the display can show HDR, whatever the size */
static qboolean
GfxStale(void)
{
	return s_gfx_opened < VIDGFX_COUNT && ((GfxSizeKnown() && GfxLookFor(s_gfx_opened) != s_gfx_look) ||
		GfxHdrWaits(s_gfx_opened, s_gfx_look));
}

/* the look that choosing preset p gives: the one in force, picked again for HDR while the size is not known, keeps its
   own */
static int
GfxLookChosen(int p)
{
	return (p == s_gfx_opened && !GfxSizeKnown()) ? s_gfx_look : GfxLookFor(p);
}

/* row r needs a restart for a value: it is new, or was written after the renderer started (VID_MenuInit), whoever wrote
   it (FIX444). One put back to the value that it started with counts too: it may have loaded files in between */
static qboolean
GfxNeeds(const vidgfx_row_t *r, qboolean same)
{
	const cvar_t *var = Cvar_FindVar(r->cvar);

	return r->restart && (!same || (var && var->modified));
}

/* that look of preset p, written now, asks for a restart; own: the rows that keep the player's value */
static qboolean
GfxRestarts(int p, int look, unsigned own)
{
	const int hdr = p == VIDGFX_QUALITY && GfxDisplayHdr(look);

	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const vidgfx_row_t *r = VidRules_GfxRow(i);
		const char *v = VidRules_GfxValue(look, i, MetalModeMask(), hdr);

		if (v && !(own & (1u << i)) && GfxNeeds(r, VidRules_GfxSame(Held(r->cvar), v)))
		{
			return true;
		}
	}
	return false;
}

/* the line of preset p: its target; the preset that is the same picture here, if one is; and what the device lacks for
   the better looks, or else whether the speed it was picked by was measured. 40 characters at most */
static const char *
GfxNote(int p)
{
	static char text[48];
	const char *speed = GfxGuess() ? "guessed" : "measured";
	const int target = VidRules_GfxTarget(p), mask = MetalModeMask();
	int looks[VIDGFX_COUNT], twin;
	qboolean hdr;	/* Quality is with HDR, which the other two are not */

	if (p == VIDGFX_CUSTOM && s_gfx_opened == VIDGFX_CUSTOM)
	{
		int marks[VIDGFX_ROWS];
		const int changed = GfxMarks(marks);

		if (changed >= 0 && VidRules_GfxButFor(changed, marks, text, sizeof(text)))
		{
			return text;
		}
		if (!Cvar_VariableString(VIDGFX_SAVED_CVAR)[0])
		{
			return "your own settings; no preset chosen";
		}
	}
	if (p < 0 || p >= VIDGFX_COUNT)
	{
		return VidRules_GfxPreset(p, s_built_renderer, GfxAvailable(), mask).text;
	}
	for (int i = 0; i < VIDGFX_COUNT; i++)
	{
		looks[i] = GfxLookChosen(i);
	}
	if (s_gfx_opened < VIDGFX_COUNT && GfxChosen() != s_gfx_opened)
	{
		/* in force: the look it was picked with, which need not be the one for the size now, on every line */
		looks[s_gfx_opened] = s_gfx_look;
	}
	hdr = GfxDisplayHdr(looks[VIDGFX_QUALITY]) &&
		(s_gfx_opened != VIDGFX_QUALITY || GfxChosen() == VIDGFX_QUALITY || !GfxHdrWaits(VIDGFX_QUALITY, s_gfx_look));
	if (hdr && p != VIDGFX_QUALITY)
	{
		looks[VIDGFX_QUALITY] = -1;
	}
	hdr = hdr && p == VIDGFX_QUALITY;
	twin = VidRules_GfxTwin(p, looks);
	if (GfxChosen() >= 0)
	{
		const qboolean restarts = GfxRestarts(p, GfxLookChosen(p), s_gfx_own), ends = restarts && CL_UpscaleRunning();

		if (twin < 0 || !GfxAvailable() || (mask && !(mask & VIDMFX_TEMPORAL)))
		{
			snprintf(text, sizeof(text), "%s; on leaving",
				VidRules_GfxPreset(p, s_built_renderer, GfxAvailable(), mask).text);
			if (restarts)
			{
				snprintf(text, sizeof(text), "%d fps; leaving %s", target, ends ? "ends the run" : "restarts the renderer");
			}
		}
		else
		{
			/* 40 letters with "Performance+HDR" too */
			snprintf(text, sizeof(text), !hdr ? "%d fps, as %s; %s" : (restarts && !ends) ? "%d fps %s+HDR; %s" :
				"%d fps, %s+HDR; %s", target, VidRules_GfxName(twin),
				ends ? "ends the run" : restarts ? "leaving restarts" : "on leaving");
		}
	}
	else if (twin >= 0)
	{
		snprintf(text, sizeof(text), hdr ? "%d fps, %s+HDR; %s%s" : "%d fps, as %s; %s%s", target, VidRules_GfxName(twin),
			GfxAvailable() ? "speed " : "no ray tracing", GfxAvailable() ? speed : "");
	}
	else
	{
		snprintf(text, sizeof(text), "aims at %d fps; GPU speed %s", target, speed);
	}
	return text;
}

static void GfxChanged(void *unused);

/* the preset's row. One in force that was chosen for another size of the frame, or without HDR, is picked again by Enter,
   or by a press on its name: the rows show it at once, as with any other preset */
static void
GfxRule(void)
{
	const vidrule_t item = VidRules_GfxPreset(-1, s_built_renderer, GfxAvailable(), MetalModeMask());
	const vidplat_t platform = VidRules_Platform();

	RTSetRule(&s_gfx_list.generic, item);
	M_SetArmed(&s_gfx_stale, item.enabled && GfxChosen() < 0 && s_gfx_list.curvalue == s_gfx_opened && GfxStale());
	s_gfx_list.generic.open = s_gfx_stale ? GfxChanged : NULL;
	if (s_gfx_stale)
	{
		static char text[48];

		snprintf(text, sizeof(text), "aims at %d fps; %s fit%s again", VidRules_GfxTarget(s_gfx_opened),
			(platform == VIDPLAT_IOS) ? "tap name to" : (platform == VIDPLAT_VISIONOS) ? "pinch name to" : "Enter",
			(platform == VIDPLAT_IOS || platform == VIDPLAT_VISIONOS) ? "" : "s it");
		s_gfx_list.generic.statusbar = text;
	}
	else if (item.enabled)
	{
		s_gfx_list.generic.statusbar = GfxNote(s_gfx_list.curvalue);
	}
}

static void
GfxChanged(void *unused)
{
	s_gfx_own = 0;   /* the preset is the newer choice */
	s_gfx_moved = 1;
	VideoShow();
}

static int
GfxChosen(void)
{
	if ((s_gfx_list.generic.flags & QMF_GRAYED) || s_gfx_list.curvalue < 0 ||
		s_gfx_list.curvalue >= VIDGFX_COUNT ||
		(s_gfx_list.curvalue == s_gfx_opened && !(s_gfx_moved && GfxStale())))
	{
		return -1;
	}
	return s_gfx_list.curvalue;
}

/* before look look of preset p is written, with HDR on or off: the first word of the save, the preset the player applied last, and the
   player's own values, those once, for the ones already kept stay. The word is there when nothing was the player's own,
   so a later preset does not take this one's values for theirs (FIX444) */
static void
GfxSave(int p, int look, int hdr)
{
	const char *vals[VIDGFX_ROWS];
	char kept[512], word[VIDGFX_WORDLEN], text[GFX_SAVELEN];
	const char *saved = Cvar_VariableString(VIDGFX_SAVED_CVAR);
	const int n = VidRules_GfxNum();

	if (!VidRules_GfxWord(p, look, hdr, word, sizeof(word)))
	{
		return;
	}
	for (int i = 0; i < n; i++)
	{
		/* a value a server's line wrote is not the player's and is never brought back (FIX158): the one that it took
		   the place of is, which the preset would write over (TASK385); "", left out, where there is none. Nor is one
		   that "measure speed" has lent (FIX544) */
		vals[i] = Cvar_OwnString(VidRules_GfxRow(i)->cvar);
	}
	if (saved[0])
	{
		const int older = VidRules_GfxOlder(saved);
		char v[VIDGFX_VALUELEN], more[GFX_SAVELEN];

		if (!strncmp(saved, VIDGFX_WORD, strlen(VIDGFX_WORD)))
		{
			saved += strcspn(saved, " ");
			saved += strspn(saved, " ");
		}
		Q_strlcpy(kept, saved, sizeof(kept));
		/* no preset of an older build wrote the ray tracing switches: they are the player's still, and kept now */
		for (int i = 0; i < n; i++)
		{
			vals[i] = (older && VidRules_GfxRow(i)->effect && !VidRules_GfxSavedValue(kept, i, v, sizeof(v))) ? vals[i] : "";
		}
		if (VidRules_GfxSaveText(vals, more, sizeof(more)) && more[0] && strlen(kept) + strlen(more) + 2 <= sizeof(kept))
		{
			Q_strlcat(kept, kept[0] ? " " : "", sizeof(kept));
			Q_strlcat(kept, more, sizeof(kept));
		}
	}
	else
	{
		VidRules_GfxSaveText(vals, kept, sizeof(kept));   /* "" when it does not fit */
	}
	Com_sprintf(text, sizeof(text), "%s%s%s", word, kept[0] ? " " : "", kept);
	Cvar_Set(VIDGFX_SAVED_CVAR, text);   /* archived by M_Init, saved with the configuration */
}

/* writes value v, the preset's or the player's own, to row i's cvar when it differs, or when a server wrote the
   one there: it is the player's choice now, and saved (FIX426). With again set, v was chosen before: only where what it
   means (VidRules_GfxMeans) is there, and the number was there before the server wrote it, for else the player had left it
   (FIX444). What "measure speed" has lent stays in force until its end, and v waits for that (FIX544). True when the
   renderer needs a restart for v (GfxNeeds). */
static qboolean
GfxWrite(int i, const char *v, qboolean again)
{
	const vidgfx_row_t *r = VidRules_GfxRow(i);
	const char *have;
	cvar_own_t own;
	int servers;
	qboolean same, restart;

	if (!r || !v)
	{
		return false;
	}
	have = Cvar_AfterLoan(r->cvar, &servers, &own);
	same = again ? VidRules_GfxMeans(i, have, v) : VidRules_GfxSame(have, v);
	if (again && !same)
	{
		return false;
	}
	restart = GfxNeeds(r, same);
	if (!same || (servers && (!again || VidRules_GfxSame(own.value, v))))
	{
		Cvar_SetByPlayer(r->cvar, v);
	}
	return restart;
}

/* the preset that the player moved the list to is written: 0 when none was, 2 when it needs a restart, which the caller
   asks for, else 1. In a server's line, which closed the page then, it is dropped: the line would choose the moment, and
   own the values. But for one that ends the connection with an error: Com_Error has reset the source by then, and the
   page is left as by any way out. */
static int
GfxLeave(void)
{
	const int p = GfxChosen();
	const qboolean first = !s_gfx_try.waits;	/* else one more before the restart: what ran is noted */
	qboolean restart = false;
	int look, hdr;

	if (p < 0)
	{
		return 0;
	}
	look = GfxLookChosen(p);
	hdr = p == VIDGFX_QUALITY && GfxDisplayHdr(look);
	s_gfx_list.curvalue = s_gfx_opened;	/* written or dropped, it waits no more */
	s_gfx_moved = 0;
	if (Cbuf_ExecutingServerText())
	{
		return 0;
	}
	if (first)
	{
		Q_strlcpy(s_gfx_try.save, Cvar_VariableString(VIDGFX_SAVED_CVAR), sizeof(s_gfx_try.save));
		s_gfx_try.found = s_gfx_found;
	}
	GfxSave(p, look, hdr);
	s_gfx_found = p;
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const char *cvar = VidRules_GfxRow(i)->cvar, *v = VidRules_GfxValue(look, i, MetalModeMask(), hdr);

		if (first)
		{
			Q_strlcpy(s_gfx_try.old[i].value, Cvar_AfterLoan(cvar, &s_gfx_try.old[i].servers, &s_gfx_try.old[i].own),
				sizeof(s_gfx_try.old[i].value));
			s_gfx_try.want[i][0] = '\0';
		}
		if (s_gfx_own & (1u << i))
		{
			s_gfx_try.want[i][0] = '\0';	/* the player's: it is not written, and does not go back */
			continue;
		}
		if (VidRules_GfxRow(i)->effect)
		{
			s_light_wrote = -1;	/* the preset's, also where the row had written the same */
		}
		if (v)
		{
			Q_strlcpy(s_gfx_try.want[i], v, sizeof(s_gfx_try.want[i]));
		}
		if (s_now.cvar && !strcmp(s_now.cvar, cvar))
		{
			s_now.cvar = NULL;	/* what is written over it is no refusal */
		}
		restart |= GfxWrite(i, v, false);
		if (LeaveRow(cvar))
		{
			LeaveRow(cvar)->set = HeldValue(cvar);	/* the pages', no line's */
		}
	}
	s_gfx_try.waits |= restart;
	return restart ? 2 : 1;
}

/* a page is opened from the video page: it builds on the preset, which is in force there */
static void
GfxForPage(void)
{
	if (GfxChosen() >= 0)
	{
		const int left = GfxLeave();

		/* the video page stays open: what was written is the player's choice there as a row's is (MineLeave) */
		for (int i = 0; left && i < VidRules_GfxNum(); i++)
		{
			if (s_gfx_try.want[i][0])
			{
				MineNote(&s_gfx_list.generic, VidRules_GfxRow(i)->cvar);
			}
		}
		if (left > 1)
		{
			LeaveRestart();
		}
		PagesRefresh();
	}
}

/*
 * THE PICTURE BESIDE THE PAGES (TASK390): what the words under it say. It is
 * the game's view as the still picture behind a menu shows it (FIX533), with
 * the settings in force, so a preset that waits is not in it. Only state that
 * is the client's own now is read: with no level, one that loads, or a film,
 * there is no picture, and what was drawn last is not taken for one.
 */
const char *
VID_MenuPreviewLine(qboolean *view)
{
	static char text[64];
	const int p = GfxChosen();
	const vidplat_t platform = VidRules_Platform();
	const char *press = (platform == VIDPLAT_IOS) ? "tap" : (platform == VIDPLAT_VISIONOS) ? "pinch" : NULL;
	const char *name;

	*view = ViewDrawn();
	if (!*view)
	{
		return "start a game to see it here";
	}
	if (p < 0)
	{
		return LeaveWaits(NULL, NULL) ? "as set now; the rest on leaving" : "as set now";
	}
	name = VidRules_GfxName(p);
	if (!press && Menu_ItemAtCursor(&s_video_menu) != (void *)&s_gfx_list)
	{
		snprintf(text, sizeof(text), "not %s yet; Enter on its row", name);
	}
	else if (CL_UpscaleRunning() && GfxRestarts(p, GfxLookChosen(p), s_gfx_own))
	{
		snprintf(text, sizeof(text), "%s ends the run for %s", press ? va("a %s here", press) : "Enter", name);
	}
	else if (press)
	{
		snprintf(text, sizeof(text), "%s here for %s", press, name);
	}
	else
	{
		snprintf(text, sizeof(text), "Enter shows %s", name);
	}
	return text;
}

/* Enter on the preset's row, or a press on the picture: the preset that waits is written, and the page stays */
qboolean
VID_MenuPreviewPress(void)
{
	if (GfxChosen() < 0 || !ViewDrawn())
	{
		return false;
	}
	GfxForPage();
	return true;
}

/* after a restart; failed: another renderer runs. A preset that waited for it is then as if it had not been chosen, but
   for a value that the player set since; true when that happened. Under a renderer that "apply" tries, the preset is
   not tried yet: it waits for the answer. */
static qboolean
GfxRefused(qboolean failed)
{
	const qboolean back = s_gfx_try.waits && failed;

	for (int i = 0; back && i < VidRules_GfxNum(); i++)
	{
		const char *cvar = VidRules_GfxRow(i)->cvar;
		int servers;
		const char *now = Cvar_AfterLoan(cvar, &servers, NULL);

		if (s_gfx_try.want[i][0] && (servers || !strcmp(now, s_gfx_try.want[i])))
		{
			Cvar_PutBackAfterLoan(cvar, s_gfx_try.old[i].value, s_gfx_try.old[i].servers, &s_gfx_try.old[i].own);
			if (s_gfx_try.old[i].servers)
			{
				MineForget(cvar);
			}
		}
	}
	if (back)
	{
		s_kept.found = s_gfx_try.found;
		if (Cvar_VariableString(VIDGFX_SAVED_CVAR)[0])	/* else "go back to" has emptied it since */
		{
			Cvar_Set(VIDGFX_SAVED_CVAR, s_gfx_try.save);
		}
	}
	s_gfx_try.waits = s_gfx_try.waits && !failed && s_try.state != TRY_NONE &&
		VidRules_Renderer(s_built_renderer) != VIDREF_METAL;
	return back;
}

/* the preset in force is the one that the player applied last, with that look and HDR on or off */
static qboolean
GfxReclaims(int *look, int *hdr)
{
	return !(s_gfx_list.generic.flags & QMF_GRAYED) &&
		VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), look, hdr) == s_gfx_found;
}

/* "apply" with no preset chosen, or the page left where no "apply" is (LeavePage): when the one that was in force
   (s_gfx_found) is the one the player applied last, the values of it that a server wrote again over the same number, in
   any spelling, or as another number that is on (VidRules_GfxMeans), are the player's (FIX444) */
static qboolean
GfxReclaim(void)
{
	qboolean restart = false;
	char pres[VIDGFX_VALUELEN];
	int look, hdr;

	if (!GfxReclaims(&look, &hdr))
	{
		return false;
	}
	look = (look < 0) ? GfxLookFor(s_gfx_found) : look;	/* an older build's save has none */
	Q_strlcpy(pres, Held("r_presentation"), sizeof(pres));
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		restart |= GfxWrite(i, VidRules_GfxHeld(look, i, MetalModeMask(), hdr, pres), true);
	}
	return restart;
}

static void
GfxInit(int y)
{
	for (int p = 0; p <= VIDGFX_CUSTOM; p++)
	{
		s_gfx_names[p] = VidRules_GfxName(p);
	}
	s_gfx_names[VIDGFX_CUSTOM + 1] = NULL;
	s_gfx_opened = s_gfx_found = GfxInForce(&s_gfx_look);
	s_gfx_seen = GfxSeen();
	if (s_gfx_opened != VIDGFX_CUSTOM)
	{
		s_gfx_names[VIDGFX_CUSTOM] = NULL;	/* it is what a change by hand gives, and no choice */
	}
	s_gfx_moved = 0;

	memset(&s_gfx_list, 0, sizeof(s_gfx_list));
	s_gfx_list.generic.type = MTYPE_SPINCONTROL;
	s_gfx_list.generic.name = "graphics preset";
	s_gfx_list.generic.x = 0;
	s_gfx_list.generic.y = y;
	s_gfx_list.generic.callback = GfxChanged;
	s_gfx_list.itemnames = s_gfx_names;
	s_gfx_list.curvalue = s_gfx_opened;
}

/* "go back to": the preset that was changed by hand, else the player's own settings of before the first preset, which are
   there still while that one waits; neither where no preset can be chosen, with the reason of that item */
static void
GfxBackRule(void)
{
	const vidrule_t item = VidRules_GfxPreset(-1, s_built_renderer, GfxAvailable(), MetalModeMask());
	const char *saved = Cvar_VariableString(VIDGFX_SAVED_CVAR);
	const qboolean waits = GfxChosen() >= 0;
	int look;
	const int p = (item.enabled && !waits) ? GfxByHand(&look) : -1;

	/* a line, a server's too, may change what the row does: a finger that was down before does neither */
	M_SetArmed(&s_gfx_back, (p >= 0) ? p : (item.enabled && (saved[0] || waits)) ? VIDGFX_CUSTOM : -1);
	if (!item.enabled)
	{
		RTSetRule(&s_gfx_restore.generic, item);
		return;
	}
	if (p >= 0)
	{
		RTSetRule(&s_gfx_restore.generic, (vidrule_t){ 1, "chosen again, with all its settings" });
		return;
	}
	/* a save of the preset's word alone: not greyed, for the player's values are kept again once it is empty.
	   A setting with no kept value stays at the preset's, which the next preset then keeps as the player's */
	RTSetRule(&s_gfx_restore.generic, !saved[0] ?
		(waits ? (vidrule_t){ 1, "leaves your settings as they are" } : (vidrule_t){ 0, "no preset was chosen yet" }) :
		(!strncmp(saved, VIDGFX_WORD, strlen(VIDGFX_WORD)) && !strchr(saved, ' ')) ?
		(vidrule_t){ 1, "none of yours kept: empties the save" } :
		(vidrule_t){ 1, "your values from before the preset" });
}

/* and the name of it, beside the row */
static void
GfxBackDraw(void *self)
{
	const menucommon_s *c = (const menucommon_s *)self;
	const float scale = SCR_GetMenuScale();
	const char *to = (s_gfx_back < 0) ? "-" : (s_gfx_back == VIDGFX_CUSTOM) ? "my own settings" : VidRules_GfxName(s_gfx_back);

	((c->flags & QMF_GRAYED) ? Menu_DrawStringDark : Menu_DrawString)(c->parent->x + c->x + (RCOLUMN_OFFSET * scale),
		c->parent->y + c->y, to);
}

static const menuaction_s *s_gfx_full;	/* the row whose command did not fit into the console's buffer */
#define GFX_FULL "not started: try again in a moment"

/* "fit 3D resolution" on the page "MetalFX" */
static void
GfxFitRule(void)
{
	const int mask = MetalModeMask();
	const vidrule_t item = VidRules_GfxPreset(-1, s_built_renderer, GfxAvailable(), mask);
	int look;

	if (!item.enabled)
	{
		RTSetRule(&s_gfx_fit.generic, item);
	}
	else if (!(mask & (VIDMFX_SPATIAL | VIDMFX_TEMPORAL)))
	{
		RTSetRule(&s_gfx_fit.generic, (vidrule_t){ 0, "this GPU has no MetalFX" });
	}
	else if (GfxInForce(&look) == VIDGFX_CUSTOM)
	{
		RTSetRule(&s_gfx_fit.generic, (vidrule_t){ 0, "choose a preset first" });
	}
	else if (!VidRules_GfxLook(look)->metalfx)
	{
		/* no scaler: the optimizer has one size, and would end the game to time it */
		RTSetRule(&s_gfx_fit.generic, (vidrule_t){ 0, "this preset draws at full size" });
	}
	else
	{
		RTSetRule(&s_gfx_fit.generic, (vidrule_t){ 1, (s_gfx_full == &s_gfx_fit) ? GFX_FULL : s_gfx_fit_armed ? VIDOPT_ARMED :
			"ENDS the game; times the sizes" });
	}
}

/* "measure speed". It looks for the demo, so this is not asked at each drawing */
static void
GfxSpeedRule(void)
{
	static char text[48];
	const vidrule_t item = VidRules_GfxPreset(-1, s_built_renderer, GfxAvailable(), MetalModeMask());
	const char *why = item.enabled ? Optimize_SpeedRefusal() : item.text;
	const float measured = GfxMeasured();

	if (why)
	{
		snprintf(text, sizeof(text), "%s", why);
	}
	else if (s_gfx_full == &s_gfx_speed)
	{
		snprintf(text, sizeof(text), GFX_FULL);
	}
	else if (s_gfx_speed_armed)
	{
		snprintf(text, sizeof(text), "%s: select again", Optimize_EndsGame() ? "ENDS the game, 15 s" :
			"plays a demo for 15 s");
	}
	else if (s_gfx_speed_ended && Optimize_SpeedWhy()[0])
	{
		snprintf(text, sizeof(text), "no result, nothing changed; try again");
	}
	else if (measured > 0)
	{
		snprintf(text, sizeof(text), "%.2f of an M6; again: 15 s, %s", measured, GFX_STOPS);
	}
	else
	{
		snprintf(text, sizeof(text), "speed %s; 15 s demo, %s", GfxGuess() ? "guessed" : "known", GFX_STOPS);
	}
	RTSetRule(&s_gfx_speed.generic, (vidrule_t){ !why, text });
}

/* the rows from the cvars as they are now, or as the preset that waits will have them */
static void
VideoShow(void)
{
	GfxRule();
	GfxBackRule();
	GfxFitRule();
	LightShow();
	HdrMenu_Rules();
	MetalFXShow();
	TexturesRules();
	ApplyRule();
}

/* Enter on item restarts the renderer now: each door and each action of Video's opens a page on the preset that waits, or
   applies it; "ray tracing..." (OpenRTOptions) and the door of its page (RTApplyWaiting) apply the light that waits
   there; "measure speed" and "fit 3D resolution" leave every page, with whatever waits on one; and "go back to" writes at
   once */
static qboolean
GfxActs(const menucommon_s *item)
{
	char saved[GFX_SAVELEN], v[VIDGFX_VALUELEN];

	if (item->flags & (item->open ? QMF_SHUT : QMF_GRAYED))
	{
		return false;
	}
	if (item == &s_rt_amounts_action.generic)
	{
		return LeaveWaits(&s_rt_menu, NULL);
	}
	if ((item == &s_gfx_speed.generic || item == &s_gfx_fit.generic) && LeaveWaits(NULL, NULL))
	{
		return true;
	}
	if (item != &s_gfx_restore.generic)
	{
		return (item->open || item->type == MTYPE_ACTION) && item->parent == &s_video_menu && GfxChosen() >= 0 &&
			GfxRestarts(GfxChosen(), GfxLookChosen(GfxChosen()), s_gfx_own);
	}
	if (s_gfx_back >= 0 && s_gfx_back != VIDGFX_CUSTOM)
	{
		return GfxRestarts(s_gfx_back, GfxLookFor(s_gfx_back), 0);
	}
	Q_strlcpy(saved, Cvar_VariableString(VIDGFX_SAVED_CVAR), sizeof(saved));
	for (int i = 0; s_gfx_back >= 0 && i < VidRules_GfxNum(); i++)
	{
		const vidgfx_row_t *r = VidRules_GfxRow(i);

		if (VidRules_GfxSavedValue(saved, i, v, sizeof(v)) && GfxNeeds(r, VidRules_GfxSame(Held(r->cvar), v)))
		{
			return true;
		}
	}
	return false;
}

static void
GfxRestore(void *unused)
{
	char saved[GFX_SAVELEN], v[VIDGFX_VALUELEN];
	qboolean restart = false;

	if (s_gfx_restore.generic.flags & QMF_GRAYED)
	{
		return;
	}
	if (s_gfx_back != VIDGFX_CUSTOM)
	{
		/* as if the list had been moved to it. The page stays: once more is the player's own settings */
		s_gfx_opened = GfxInForce(&s_gfx_look);
		s_gfx_list.curvalue = s_gfx_back;
		GfxChanged(NULL);
		GfxForPage();
		return;
	}
	s_gfx_list.curvalue = s_gfx_opened;	/* one that waits is not written */
	s_gfx_moved = 0;
	/* only the table's cvars, only numbers: a server cannot set the text (cvar_playeronly), a player can type any */
	Q_strlcpy(saved, Cvar_VariableString(VIDGFX_SAVED_CVAR), sizeof(saved));
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		if (VidRules_GfxSavedValue(saved, i, v, sizeof(v)))
		{
			restart |= GfxWrite(i, v, false);
			MineNote(&s_gfx_restore.generic, VidRules_GfxRow(i)->cvar);
			if (VidRules_GfxRow(i)->effect)
			{
				s_light_wrote = -1;	/* the player's again, also where the row had written the same */
			}
		}
	}
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	s_gfx_found = VIDGFX_CUSTOM;
	if (restart)
	{
		LeaveRestart();
	}
	PagesRefresh();	/* the page stays, and shows them */
}

/* the optimizer on the view's size alone, within the preset in force; its result screen keeps it or not */
static void
GfxFit(void *unused)
{
	if (s_gfx_fit.generic.flags & QMF_GRAYED)
	{
		return;
	}
	if (!s_gfx_fit_armed)
	{
		s_gfx_full = NULL;
		M_SetArmed(&s_gfx_fit_armed, 1);
		GfxFitRule();
		return;
	}
	M_SetArmed(&s_gfx_fit_armed, 0);
	if (!Cbuf_Fits(strlen("optimize run fitted\n") + 1))
	{
		s_gfx_full = &s_gfx_fit;	/* no run is announced that the line would not start */
		GfxFitRule();
		return;
	}
	Optimize_FitFromMenu();	/* the player's optimize_rank stays as it is (TASK379) */
	RunLine("optimize run fitted\n");
}

/* the speed of this device's GPU, by a short demo; the page opens again at its end (M_Menu_GfxSpeed_f) */
static void
GfxMeasure(void *unused)
{
	if (s_gfx_speed.generic.flags & QMF_GRAYED)
	{
		return;
	}
	if (!s_gfx_speed_armed)
	{
		s_gfx_full = NULL;
		M_SetArmed(&s_gfx_speed_armed, 1);
		GfxSpeedRule();
		return;
	}
	M_SetArmed(&s_gfx_speed_armed, 0);
	if (!Cbuf_Fits(strlen("optimize speed\n") + 1))
	{
		s_gfx_full = &s_gfx_speed;
		GfxSpeedRule();
		return;
	}
	Optimize_SpeedFromMenu();
	RunLine("optimize speed\n");
}

static void
GfxAction(menuaction_s *a, const char *name, int y, void (*fn)(void *))
{
	memset(a, 0, sizeof(*a));
	a->generic.type = MTYPE_ACTION;
	a->generic.name = name;
	a->generic.x = 0;
	a->generic.y = y;
	a->generic.callback = fn;
}

/*
 * TEXTURES AND MODELS (TASK387): what is drawn in the place of the game's own
 * textures and models, how a texture is filtered, and what makes the files:
 * upscale_textures, whose rows are menu.c's, and import_md5. The page is
 * behind "fine textures...", which switches the textures; the models are
 * switched on the page. Both are read as files are loaded, so they wait for
 * the restart as the page of the item is left (LeavePage). A restart ends a
 * run of upscale_textures, so what waits applies before one can start
 * (M_TexturesApply), and the line says so while one is under way (RowsDraw).
 * Whether the files are there is looked up as a page opens, never as it is
 * drawn: s_tex_copies for the door's line, s_tex_models for the models'.
 */

/* the line of a switch: that it waits, else that its files are missing, else what it does */
static const char *
TexturesLine(const char *cvar, qboolean there, const char *missing, const char *does)
{
	const leave_t *l = LeaveRow(cvar);

	if (l->item && Differs(HeldValue(cvar), l->running.value))
	{
		return VidRules_AppliesText(cvar, s_built_renderer);
	}
	return there ? does : missing;
}

/* why the path cannot be imported, NULL where it can: it is an argument in quotes */
static const char *
TexturesPathRefusal(const char *path)
{
	if (!path[0])
	{
		return "type the path above";
	}
	for (; *path; path++)
	{
		if (*path == '"' || (unsigned char)*path < ' ')
		{
			return "a quote or control character is in it";
		}
	}
	return NULL;
}

/* the lines and the greying, from what is known already: they are made at each drawing */
static void
TexturesRules(void)
{
	const char *why = TexturesPathRefusal(s_tex_pak.buffer);
	const vidplat_t platform = VidRules_Platform();
	const char *own = CL_MD5AutoText(s_tex_models);	/* of a start that looks for them by itself */
	vidrule_t rule;

	s_tex_switch.curvalue = (ShownValue("r_retexturing") != 0);
	s_tex_switch.generic.statusbar = TexturesLine("r_retexturing", s_tex_copies,
		(platform == VIDPLAT_IOS) ? "no copies yet: tap name to make them" :
		(platform == VIDPLAT_VISIONOS) ? "no copies yet: pinch name to make them" :
		"no copies yet: open this to make them", "sharper copies of the textures");
	rule.enabled = VidRules_Renderer(s_built_renderer) == VIDREF_METAL;
	rule.text = !rule.enabled ? "Metal renderer only" : TexturesLine("r_md5", s_tex_models,
		own ? own : "no models yet: import them below", own ? own : "the monsters of the re-release");
	RTSetRule(&s_tex_models_list.generic, rule);
	rule = VidRules_Item(VIDITEM_FILTER, s_built_renderer, MetalModeMask(), 0);
	rule.text = rule.enabled ? "pixelated: the look of 1997" : rule.text;
	RTSetRule(&s_filter_list.generic, rule);
	s_af_list.generic.statusbar = "keeps floors sharp far away";
	RTSetRule(&s_tex_import.generic, (vidrule_t){ !why, why ? why : "copies the finer models from it" });
}

static void
TexturesList(menulist_s *l, const char *name, const char **names, void (*changed)(void *))
{
	l->generic.type = MTYPE_SPINCONTROL;
	l->generic.name = name;
	l->generic.x = 0;
	l->generic.callback = changed;
	l->itemnames = names;
}

/* "fine textures..." or "fine models" was moved: the preset is another one with it, or none */
static void
TexturesChanged(void *self)
{
	const menulist_s *list = (const menulist_s *)self;

	ItemWrite(&list->generic, (list == &s_tex_switch) ? "r_retexturing" : "r_md5", list->curvalue);
	PagesRefresh();
}

static void OpenTextures(void *unused);

/* whether there are copies, for the door's line: looked up in all directories where there are none */
static void
TexturesLook(void)
{
	s_tex_lines = CL_UpscaleRunning() ? -1 : CL_UpscaleLast(NULL, 0);
	s_tex_copies = CL_UpscaleAnyCopy();
	s_tex_look = false;
}

/* the video page is drawn: they are looked up again where a run can have made some, one too that was on at the last look
   and is over */
static void
TexturesTick(void)
{
	if (s_tex_look || (!s_tex_copies && s_tex_lines < 0 && !CL_UpscaleRunning()))
	{
		TexturesLook();
	}
}

/* the door and the page's own lists, from the cvars as they are now: each time that the pages are built, after a
   restart too. A greyed list shows that it has no value here */
static void
TexturesItems(void)
{
	static const char *onoff_names[] = { "off", "on", NULL };
	static const char *pow2_names[] = { "off", "2x", "4x", "8x", "16x", NULL };
	static const char *na_names[] = { "n/a", NULL };
	/* as gl_filter_list, but for "custom", which is shown and never chosen */
	static const char *filter_names[] = { "pixelated", "linear", "standard", "trilinear", "custom", NULL };
	const qboolean metal = VidRules_Renderer(s_built_renderer) == VIDREF_METAL;
	const char *filter = Held("gl_texturemode");
	float aniso;

	/* there with every renderer, as the renderers and the cinematics register them */
	Cvar_Get("r_retexturing", "1", CVAR_ARCHIVE);
	Cvar_Get("r_anisotropic", "0", CVAR_ARCHIVE);

	TexturesList(&s_tex_switch, "fine textures...", onoff_names, TexturesChanged);
	s_tex_switch.generic.open = OpenTextures;

	TexturesList(&s_tex_models_list, "fine models", metal ? onoff_names : na_names, TexturesChanged);
	s_tex_models_list.curvalue = metal && (HeldValue("r_md5") != 0);

	TexturesList(&s_filter_list, "texture filter", metal ? filter_names : na_names, ApplyFilter);
	s_filter_list.generic.y = 10;
	s_filter_list.curvalue = 0;
	while (metal && s_filter_list.curvalue < gl_filter_list_len &&
		Q_stricmp(filter, gl_filter_list[s_filter_list.curvalue]))
	{
		s_filter_list.curvalue++;
	}

	aniso = HeldValue("r_anisotropic");
	TexturesList(&s_af_list, "anisotropy", pow2_names, AnisoChanged);
	s_af_list.generic.y = 20;
	s_af_list.curvalue = 0;
	if (aniso)
	{
		do
		{
			s_af_list.curvalue++;
		} while (pow2_names[s_af_list.curvalue] &&
				pow(2, s_af_list.curvalue) <= aniso);
		s_af_list.curvalue--;
	}
	TexturesRules();
}

/* the import is done before a restart that leaving the page asks for, which then loads what it wrote */
static void
TexturesImport(void *unused)
{
	char cmd[128];

	if (!TexturesPathRefusal(s_tex_pak.buffer))
	{
		Com_sprintf(cmd, sizeof(cmd), "import_md5 \"%s\"\n", s_tex_pak.buffer);
		Cbuf_AddText(cmd);
		M_ForceMenuOff();
	}
}

/* what the player changed, on this page or on one under it, the video page say, applies before a run is started, which the
   restart would end */
void
M_TexturesApply(void)
{
	if (LeaveWaits(NULL, NULL))
	{
		LeaveRestart();
	}
}

static void
TexturesDraw(menuframework_s *m)
{
	NowCheck();
	TexturesRules();
	M_UpscaleRowsRules();
	RowsDraw(m);
	M_UpscaleRowsSay(m->y + s_tex_import.generic.y + 20);
}

/* the close hook: the page under this one says what is there and in force now */
static void
TexturesLeave(menuframework_s *page)
{
	LeavePage(page);
	/* a run takes none away, and nothing but one makes them while the page is open */
	s_tex_look = !s_tex_copies && s_tex_lines != CL_UpscaleLast(NULL, 0);
}

static void
OpenTextures(void *unused)
{
	int y;

	GfxForPage();
	/* a run that is under way goes on: what waits then does so until the door's page is left */
	if (!CL_UpscaleRunning())
	{
		M_TexturesApply();
	}
	s_tex_models = FS_FileExists("models/monsters/soldier/md5/tris.md5mesh");

	memset(&s_tex_menu, 0, sizeof(s_tex_menu));
	s_tex_menu.title = "Textures and models";
	s_tex_menu.preview = 1;
	memset(&s_tex_pak, 0, sizeof(s_tex_pak));
	s_tex_pak.generic.type = MTYPE_FIELD;
	s_tex_pak.generic.name = "re-release pak0";
	s_tex_pak.generic.statusbar = "the path of its pak0.pak";
	s_tex_pak.generic.flags = QMF_LEFT_JUSTIFY;
	Field_InitState(&s_tex_pak, "", (int)sizeof(s_tex_pak.buffer) - 1, 12);

	Menu_AddItem(&s_tex_menu, (void *)&s_tex_models_list);
	Menu_AddItem(&s_tex_menu, (void *)&s_filter_list);
	Menu_AddItem(&s_tex_menu, (void *)&s_af_list);
	y = M_UpscaleRows(40);
	s_tex_pak.generic.y = (y += 20);
	GfxAction(&s_tex_import, "import models", (y += 10), TexturesImport);
	Menu_AddItem(&s_tex_menu, (void *)&s_tex_pak);
	Menu_AddItem(&s_tex_menu, (void *)&s_tex_import);
	TexturesItems();

	s_tex_menu.layout = Menu_LayoutColumns;
	Menu_Layout(&s_tex_menu);
	s_tex_menu.draw = TexturesDraw;
	s_tex_menu.key = PageKey;
	s_tex_menu.close = TexturesLeave;

	M_PushMenu(&s_tex_menu);
}

/* the end of a measurement that the page started: the page again, with the cursor on the row, whose line says how it
   ended */
void
M_Menu_GfxSpeed_f(void)
{
	M_Menu_Video_f();
	if (M_GetActiveMenu() != &s_video_menu || (s_gfx_list.generic.flags & QMF_GRAYED))
	{
		return;
	}
	for (int i = 0; i < s_video_menu.nitems; i++)
	{
		if (s_video_menu.items[i] == (void *)&s_gfx_speed)
		{
			s_video_menu.cursor = i;
		}
	}
	s_gfx_speed_ended = true;
	GfxSpeedRule();
}

/* a slider of these pages; the row's place is the caller's */
static void
SliderInit(menuslider_s *s, const char *name, const char *cvar, float min, float max, float step, char *format)
{
	s->generic.type = MTYPE_SLIDER;
	s->generic.name = name;
	s->generic.x = 0;
	s->generic.callback = SliderChanged;
	s->cvar = (char *)cvar;
	s->minvalue = min;
	s->maxvalue = max;
	s->slidestep = step;
	s->printformat = format;
}

static void
VideoMenu_Init(void)
{
	/* 34: at the smallest virtual height, 240, up to 19 rows (190 units; a Mac has 15 and four gaps) are then clear of
	   the banner above (the first row at 42 or below) and of the status bar below (the last above 232) */
	int y = 34;
	const qboolean metal = VidRules_Renderer(VID_RunningRenderer()) == VIDREF_METAL;

	if (!vid_renderer)
	{
		vid_renderer = Cvar_Get("vid_renderer", VID_DEFAULT_RENDERER, CVAR_ARCHIVE);
	}

	Q_strlcpy(s_built_renderer, VID_RunningRenderer(), sizeof(s_built_renderer));

	// Generate mode list.
	static const char *resolutions[NUMMODES + 3];

	for (int i = 0; i < NUMMODES; i++)
	{
		resolutions[i] = modes[i].modestr;
	}

	resolutions[NUMMODES] = AUTO_MODE_NAME;
	resolutions[NUMMODES + 1] = CUSTOM_MODE_NAME;
	resolutions[NUMMODES + 2] = NULL;

	static const char *uiscale_names[] = {
		"auto",
		"1x",
		"2x",
		"3x",
		"4x",
		"5x",
		"6x",
		"custom",
		NULL
	};

	static const char *onoff_names[] = {
		"off",
		"on",
		NULL
	};

	static const char *yesno_names[] = {
		"no",
		"yes",
		NULL
	};

	static const char *fullscreen_names[] = {
		"no",
		"native fullscreen",
		"fullscreen window",
		NULL
	};

	if (!r_mode)
	{
		r_mode = Cvar_Get("r_mode", "4", 0);
	}

	if (!vid_displayindex)
	{
		vid_displayindex = Cvar_Get("vid_displayindex", "0", CVAR_ARCHIVE);
	}

	if (!r_hudscale)
	{
		r_hudscale = Cvar_Get("r_hudscale", "-1", CVAR_ARCHIVE);
	}

	if (!r_consolescale)
	{
		r_consolescale = Cvar_Get("r_consolescale", "-1", CVAR_ARCHIVE);
	}

	if (!r_menuscale)
	{
		r_menuscale = Cvar_Get("r_menuscale", "-1", CVAR_ARCHIVE);
	}

	if (!crosshair_scale)
	{
		crosshair_scale = Cvar_Get("crosshair_scale", "-1", CVAR_ARCHIVE);
	}

	if (!vid_renderer)
	{
		vid_renderer = Cvar_Get("vid_renderer", VID_DEFAULT_RENDERER, CVAR_ARCHIVE);
	}

	if (!r_vsync)
	{
		r_vsync = Cvar_Get("r_vsync", "1", CVAR_ARCHIVE);
	}

	static const char *na_names[] = { "n/a", NULL };

	s_video_menu.nitems = 0;
	s_video_menu.banner = "m_banner_video";

	/* the graphics preset (TASK354), and what belongs to it */
	GfxInit(y);
	GfxAction(&s_gfx_restore, "go back to", (y += 10), GfxRestore);
	s_gfx_restore.generic.ownerdraw = GfxBackDraw;
	GfxAction(&s_gfx_speed, "measure speed", (y += 10), GfxMeasure);

	/* what it is made of (TASK389): each is switched here, and its name opens its page */
	LightInit(y += 20);
	TexturesList(&s_hdr_list, "HDR...", onoff_names, HdrChanged);
	s_hdr_list.generic.open = OpenHdr;
	s_hdr_list.generic.y = (y += VidRules_Row(PLATITEM_HDR, 10));
	TexturesList(&s_mfx_list, "MetalFX...", onoff_names, MetalFXChanged);
	s_mfx_list.generic.open = OpenMetalFX;
	s_mfx_list.generic.y = (y += 10);
	TexturesItems();
	s_tex_switch.generic.y = (y += 10);

	SliderInit(&s_brightness_slider, "brightness", "vid_gamma", 0.1f, 2.0f, 0, NULL);
	s_brightness_slider.generic.y = (y += 20);
	s_brightness_slider.generic.statusbar = VidRules_AppliesText("vid_gamma", s_built_renderer);
	SliderInit(&s_fov_slider, "field of view", "fov", 60, 120, 1, "%.0f");
	s_fov_slider.generic.y = (y += 10);
	s_fov_slider.generic.statusbar = "how wide the view is, in degrees";

	s_uiscale_list.generic.type = MTYPE_SPINCONTROL;
	s_uiscale_list.generic.callback = UiScaleChanged;
	s_uiscale_list.generic.statusbar = "menu, console, score and crosshair";
	s_uiscale_list.generic.name = "interface size";
	s_uiscale_list.generic.x = 0;
	s_uiscale_list.generic.y = (y += 10);
	/* the screen's own items: built on every platform, since "apply" compares what they hold, and on the page where
	   the platform has them */
	s_mode_list.generic.type = MTYPE_SPINCONTROL;
	s_mode_list.generic.statusbar = VidRules_AppliesText("r_mode", s_built_renderer);
	s_mode_list.generic.name = "resolution";
	s_mode_list.generic.x = 0;
	s_mode_list.generic.y = (y += VidRules_Row(PLATITEM_SCREEN, 20));
	s_mode_list.itemnames = resolutions;

	if (r_mode->value >= 0)
	{
		s_mode_list.curvalue = GetModePos(r_mode->value);
	}
	else if (r_mode->value == -2)
	{
		// 'auto' is before 'custom'
		s_mode_list.curvalue = GetCustomValue(&s_mode_list) - 1;
	}
	else
	{
		// 'custom'
		s_mode_list.curvalue = GetCustomValue(&s_mode_list);
	}

	s_uiscale_list.itemnames = uiscale_names;
	if (r_hudscale->value != r_consolescale->value ||
		r_hudscale->value != r_menuscale->value ||
		r_hudscale->value != crosshair_scale->value)
	{
		s_uiscale_list.curvalue = GetCustomValue(&s_uiscale_list);
	}
	else if (r_hudscale->value < 0)
	{
		s_uiscale_list.curvalue = 0;
	}
	else if (r_hudscale->value > 0 &&
			r_hudscale->value < GetCustomValue(&s_uiscale_list) &&
			r_hudscale->value == (int)r_hudscale->value)
	{
		s_uiscale_list.curvalue = r_hudscale->value;
	}
	else
	{
		s_uiscale_list.curvalue = GetCustomValue(&s_uiscale_list);
	}

	s_fs_box.generic.type = MTYPE_SPINCONTROL;
	s_fs_box.generic.statusbar = VidRules_AppliesText("vid_fullscreen", s_built_renderer);
	s_fs_box.generic.name = "fullscreen";
	s_fs_box.generic.x = 0;
	s_fs_box.generic.y = (y += VidRules_Row(PLATITEM_SCREEN, 10));
	s_fs_box.itemnames = fullscreen_names;
	s_fs_box.curvalue = isfinite(vid_fullscreen->value) ? (int)vid_fullscreen->value : 0;

	GfxAction(&s_apply_action, "apply", (y += VidRules_Row(PLATITEM_SCREEN, 10)), ApplyChanges);

	s_vsync_list.generic.type = MTYPE_SPINCONTROL;
	s_vsync_list.generic.callback = VsyncChanged;
	s_vsync_list.generic.statusbar = "no: more frames, torn pictures";
	s_vsync_list.generic.name = "vertical sync";
	s_vsync_list.generic.x = 0;
	s_vsync_list.generic.y = (y += VidRules_Row(PLATITEM_SCREEN, 10));
	s_vsync_list.itemnames = yesno_names;
	s_vsync_list.curvalue = (HeldValue("r_vsync") != 0);

	GfxAction(&s_adv_action, "advanced...", (y += 20), OpenAdvanced);
	s_adv_action.generic.statusbar = "colors, frame rate, test tools";

	Menu_AddItem(&s_video_menu, (void *)&s_gfx_list);
	Menu_AddItem(&s_video_menu, (void *)&s_gfx_restore);
	Menu_AddItem(&s_video_menu, (void *)&s_gfx_speed);
	Menu_AddItem(&s_video_menu, (void *)&s_rt_list);
	if (VidRules_Has(PLATITEM_HDR))
	{
		Menu_AddItem(&s_video_menu, (void *)&s_hdr_list);
	}
	Menu_AddItem(&s_video_menu, (void *)&s_mfx_list);
	Menu_AddItem(&s_video_menu, (void *)&s_tex_switch);
	Menu_AddItem(&s_video_menu, (void *)&s_brightness_slider);
	Menu_AddItem(&s_video_menu, (void *)&s_fov_slider);
	Menu_AddItem(&s_video_menu, (void *)&s_uiscale_list);
	if (VidRules_Has(PLATITEM_SCREEN))
	{
		Menu_AddItem(&s_video_menu, (void *)&s_mode_list);
		Menu_AddItem(&s_video_menu, (void *)&s_fs_box);
		Menu_AddItem(&s_video_menu, (void *)&s_apply_action);
		Menu_AddItem(&s_video_menu, (void *)&s_vsync_list);
	}
	Menu_AddItem(&s_video_menu, (void *)&s_adv_action);

	/* "HDR" and "MetalFX", behind their rows: what they show is made at each drawing */
	SliderInit(&s_hdr_peak_slider, "HDR peak", "r_hdr_peak", VIDHDR_PEAK_MIN, VIDHDR_PEAK_MAX, VIDHDR_PEAK_STEP, "%.1f");
	s_hdr_peak_slider.generic.y = 10;
	TexturesList(&s_colorspace_list, "color space", onoff_names, ListChanged);
	s_colorspace_list.generic.localdata[0] = VIDITEM_COLORSPACE;
	s_colorspace_list.generic.y = 20;

	TexturesList(&s_mfx_scaler_list, "scaler", onoff_names, MetalScalerChanged);
	s_mfx_scaler_list.generic.y = 10;
	TexturesList(&s_mfx_scale_list, "3D resolution", onoff_names, MetalScaleChanged);
	s_mfx_scale_list.generic.y = 20;
	s_size_line.generic.type = MTYPE_SEPARATOR;
	s_size_line.generic.y = 30;
	SizeLine();
	GfxAction(&s_gfx_fit, "fit 3D resolution", 40, GfxFit);

	/* "advanced...": what few players change, the test displays, the saved sets and the optimizer */
	PerfDisplayInit(10);
	SliderInit(&s_intensity_slider, "color intensity", VidRules_Cvar(VIDITEM_INTENSITY, s_built_renderer), metal ? 1.0f : 0.1f,
		metal ? 10.0f : 5.0f, 0, NULL);
	s_intensity_slider.generic.y = 30;
	SliderInit(&s_overbrightbits_slider, "overbrights", VidRules_Cvar(VIDITEM_OVERBRIGHT, s_built_renderer), metal ? 0 : 0.1f,
		metal ? 2 : 5.0f, metal, metal ? "%.0f" : NULL);
	s_overbrightbits_slider.generic.y = 40;
	SliderInit(&s_minlight_slider, "minimum light", VidRules_Cvar(VIDITEM_MINLIGHT, s_built_renderer), 0, 32, 4, "%.0f");
	s_minlight_slider.generic.y = 50;
	TexturesList(&s_colorlight_list, "color light", metal ? yesno_names : na_names, ListChanged);
	s_colorlight_list.generic.localdata[0] = VIDITEM_COLORLIGHT;
	s_colorlight_list.generic.y = 60;
	s_colorlight_list.curvalue = metal && (HeldValue(Cvar_Get("gl3_colorlight", "1", CVAR_ARCHIVE)->name) != 0);

	SetRule(&s_intensity_slider.generic, VIDITEM_INTENSITY, 0);
	SetRule(&s_overbrightbits_slider.generic, VIDITEM_OVERBRIGHT, 0);
	SetRule(&s_minlight_slider.generic, VIDITEM_MINLIGHT, 0);
	SetRule(&s_colorlight_list.generic, VIDITEM_COLORLIGHT, 0);
	if (metal)
	{
		s_overbrightbits_slider.generic.statusbar = "how far lights go above full";
		s_colorlight_list.generic.statusbar = "no: the light of the maps is grey";
	}

	s_hdr_menu.nitems = s_mfx_menu.nitems = s_adv_menu.nitems = 0;
	Menu_AddItem(&s_mfx_menu, (void *)&s_mfx_scaler_list);
	Menu_AddItem(&s_mfx_menu, (void *)&s_mfx_scale_list);
	Menu_AddItem(&s_mfx_menu, (void *)&s_size_line);
	Menu_AddItem(&s_mfx_menu, (void *)&s_gfx_fit);
	Menu_AddItem(&s_adv_menu, (void *)&s_perf_list);
	Menu_AddItem(&s_adv_menu, (void *)&s_intensity_slider);
	Menu_AddItem(&s_adv_menu, (void *)&s_overbrightbits_slider);
	Menu_AddItem(&s_adv_menu, (void *)&s_minlight_slider);
	Menu_AddItem(&s_adv_menu, (void *)&s_colorlight_list);
	if (VidRules_Has(PLATITEM_HDR))
	{
		Menu_AddItem(&s_hdr_menu, (void *)&s_hdr_peak_slider);
		Menu_AddItem(&s_hdr_menu, (void *)&s_colorspace_list);
	}
	else
	{
		/* no page "HDR" there, and the color space is a setting there too */
		s_colorspace_list.generic.y = 70;
		Menu_AddItem(&s_adv_menu, (void *)&s_colorspace_list);
	}
	GfxAction(&s_opt_action, "optimizer...", TuneRows(VidRules_Has(PLATITEM_HDR) ? 60 : 70) + 20, OpenOptimizer);
	s_opt_action.generic.statusbar = "finds settings that hold a frame rate";
	Menu_AddItem(&s_adv_menu, (void *)&s_opt_action);

	s_adv_menu.title = "Video: advanced";
	GfxSpeedRule();
	VideoShow();
	s_video_menu.preview = s_hdr_menu.preview = s_mfx_menu.preview = s_adv_menu.preview = 1;
	s_video_menu.layout = s_hdr_menu.layout = s_mfx_menu.layout = s_adv_menu.layout = Menu_LayoutColumns;
	Menu_Layout(&s_video_menu);
	if (s_hdr_menu.nitems)
	{
		Menu_Layout(&s_hdr_menu);
	}
	Menu_Layout(&s_mfx_menu);
	Menu_Layout(&s_adv_menu);

	s_built = (choices_t){ s_gfx_opened, s_gfx_found, s_mode_list.curvalue, s_fs_box.curvalue };
}

/*
 * A renderer has started, its Init's VID_MenuInit included. Of the changes
 * that it was restarted for (LeaveRestart), those that it did not take, or
 * all when another renderer had to be loaded, are put back, with one more
 * restart where it now runs with something else. What "apply" tried comes
 * first, and its question last, when no more restart is asked for.
 */
void
VID_MenuRestarted(void)
{
	qboolean again = false, failed;
	char labels[128] = "";

	for (int i = 0; i < VIDSCREEN_NUM; i++)
	{
		s_ran[i] = ScreenNow(i);
		if (s_try.state == TRY_ASK && s_try.held[i] && !s_ran[i].servers)
		{
			Q_strlcpy(s_try.want[i], s_ran[i].value, sizeof(s_try.want[i]));
		}
	}
	if (s_try.state == TRY_START && TryRefused())
	{
		/* what this renderer put in the place of an item's value is no line's (VID_MenuTick) */
		for (int i = 0; i < VIDLEAVE_NUM; i++)
		{
			s_leave[i].set = HeldValue(VidRules_LeaveCvar(i));
		}
		return;
	}
	failed = s_leave_renderer[0] && strcmp(s_leave_renderer, s_built_renderer);
	if (GfxRefused(failed))
	{
		Q_strlcat(labels, va("\n%s", s_gfx_list.generic.name), sizeof(labels));
		again = true;
	}
	for (int i = 0; i < VIDLEAVE_NUM; i++)
	{
		leave_t *l = &s_leave[i];
		const char *cvar = VidRules_LeaveCvar(i);
		const float now = HeldValue(cvar);

		if (l->waits && (failed || Differs(now, l->want)) && PutBack(cvar, l->running, l->took))
		{
			Q_strlcat(labels, va("\n%s", l->item->name), sizeof(labels));
			again |= failed || Differs(now, l->running.value);
		}
		l->waits = false;
		l->item = NULL;
		l->opened = l->running = Was(cvar);
	}
	s_light_wrote = -1;

	if (labels[0])
	{
		if (failed && (!s_leave_servers || Cvar_ServerWrote("vid_renderer")))
		{
			Cvar_SetByNobody("vid_renderer", s_leave_renderer);	/* the player's own one stays under a server's */
		}
		Say(failed ? "The renderer did not start with this." : "The renderer does not take this.", labels);
	}
	else if (failed)
	{
		Say(va("The renderer is another one now:\n%s", s_built_renderer), "");
	}
	s_leave_renderer[0] = '\0';

	if (s_video_open)
	{
		ChoicesBack(&s_kept);
	}
	if (s_rt_menu.nitems)
	{
		RTMenu_Show();   /* it may be the page under the one that was left */
	}
	s_kept_on = again;
	if (again)
	{
		VID_Restart_f();
		return;
	}
	s_restarts = false;
	RunKept();
	if (s_try.state == TRY_START)
	{
		AskOpen();
	}
	SayDue();
}

/*
 * VIDEO MENU
 */

/* The renderer calls this as it starts (ri.Vid_MenuInit), once it registered its cvars and set its mode. A preset's
   restart setting that is written from here on is not the one it runs (GfxWrite); no renderer reads the flag of one. */
void
VID_MenuInit(void)
{
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		const vidgfx_row_t *r = VidRules_GfxRow(i);
		cvar_t *var = r->restart ? Cvar_FindVar(r->cvar) : NULL;

		if (var)
		{
			var->modified = false;
		}
	}
	s_gfx_servers_size = GfxServersSize();
	VideoMenu_Init();
}

void
M_Menu_Video_f(void)
{
	if (!s_video_open)
	{
		M_SetArmed(&s_gfx_fit_armed, 0);
		M_SetArmed(&s_gfx_speed_armed, 0);
		s_gfx_speed_ended = false;
		s_gfx_full = NULL;
		s_nmine = 0;
		TexturesLook();
	}
	if (s_video_open)
	{
		PagesRefresh();   /* it is closed now, or on top again: with what was chosen there */
	}
	else
	{
		VideoMenu_Init();
	}
	s_kept = ChoicesKeep();
	s_video_menu.draw = PageDraw;
	s_video_menu.key  = PageKey;
	s_video_menu.close = LeavePage;

	if (!s_video_open)
	{
		s_light_wrote = -1;
		for (int i = 0; i < VIDLEAVE_NUM; i++)
		{
			/* one that a restart is asked for with is as it was until that has come */
			if (!s_leave[i].waits)
			{
				s_leave[i].opened = Was(VidRules_LeaveCvar(i));
				s_leave[i].item = NULL;
			}
		}
		s_now.cvar = NULL;
	}
	M_PushMenu(&s_video_menu);
	s_video_open = (M_GetActiveMenu() == &s_video_menu);
	SayDue();
}

/* vid_preset <name>: that graphics preset, chosen on the video page and the page left, as the player's keys do it. So
   which look it is, what is written and saved, and the restart are the page's (GfxLeave). No server's text comes here
   (Cmd_AddPlayerCommand). */
void
VID_Preset_f(void)
{
	int p = 0;

	while (p < VIDGFX_COUNT && Q_stricmp(Cmd_Argv(1), VidRules_GfxName(p)))
	{
		p++;
	}
	if (Cmd_Argc() != 2 || p == VIDGFX_COUNT)
	{
		Com_Printf("Usage: vid_preset performance|balanced|quality\n");
		return;
	}
	M_ForceMenuOff();	/* what waited on an open page is in force, or dropped, first */
	M_Menu_Video_f();
	if (!s_video_open || (s_gfx_list.generic.flags & QMF_GRAYED))
	{
		Com_Printf("vid_preset: not now: %s\n", s_gfx_list.generic.statusbar ? s_gfx_list.generic.statusbar : "no video page");
		M_LeaveMenus();
		return;
	}
	s_gfx_list.curvalue = p;
	GfxChanged(NULL);
	M_LeaveMenus();
	Com_Printf("vid_preset: %s\n", VidRules_GfxName(p));
}
