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
static menuframework_s s_ropts_menu;
static menuaction_s s_ropts_action;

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
static menulist_s s_mfx_scaler_list;
static menulist_s s_mfx_scale_list;
static menuseparator_s s_size_line;    /* TASK375: the size the 3D view is drawn at */
static menulist_s s_mfx_interp_list;
static menulist_s s_denoiser_list;
static menulist_s s_colorspace_list;   /* TASK121: metal_colorspace */
static menulist_s s_hdr_list;          /* TASK196 (HD5): r_hdr, live */
static menuslider_s s_hdr_peak_slider; /* TASK196 (HD5): r_hdr_peak, live */
static menulist_s s_rtw_hits_list;   /* TASK158: r_rt_water_hits */
static menulist_s s_ao_scale_list;
static menulist_s s_ao_rays_list;
static menulist_s s_fs_box;
static menulist_s s_vsync_list;
static menulist_s s_af_list;
static menulist_s s_filter_list;
static menuaction_s s_defaults_action;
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

static void
ResetDefaults(void *unused)
{
	VideoMenu_Init();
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
		Cvar_SetByPlayer("gl_texturemode", gl_filter_list[s_filter_list.curvalue]);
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
		if (Cvar_VariableValue(VidRules_DebugView(v)) != 0)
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
	return Cvar_VariableString("r_rt_denoiser")[0] ? Cvar_VariableValue("r_rt_denoiser") : 1.0f;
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
		sw[k] = Cvar_VariableValue(VidRules_RTControl(k)->cvar);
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
		if (VidRules_ViewAsked(v, s_built_renderer, available, pres, ab, Cvar_VariableValue(VidRules_ViewSwitch(v)),
				Cvar_VariableValue(VidRules_ViewCvar(v)), SunSky()))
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
	const float pres = Cvar_VariableValue("r_presentation");
	const char *ab = Cvar_VariableString("r_rt_ab");

	/* TASK260, TASK266: the denoised scaler while an effect is wanted and no development view is asked */
	return VidRules_MetalFXDecidedDn(s_built_renderer, available, pres, MetalModeMask(),
			Cvar_VariableValue("r_metalfx_scale"), ViewAsked(available, pres, ab), DenoiserValue(),
			EffectsWanted(available, pres, ab, NULL, NULL), why);
}

/* Greys an item with its reason, or enables it with its note. */
static void
SetRule(menucommon_s *item, viditem_t id, int scaler)
{
	vidrule_t rule = VidRules_Item(id, s_built_renderer,
			MetalModeMask(), scaler);

	/* TASK197: Retro reads r_metalfx as 0, so the MetalFX items are not the
	   user's to set; Apply skips a greyed item */
	if ((id == VIDITEM_MFX_SCALER || id == VIDITEM_MFX_SCALE) &&
		VidRules_MetalFXOverridden(s_built_renderer, Cvar_VariableValue("r_presentation")))
	{
		rule.enabled = 0;
		rule.text = "set by the presentation";
	}

	/* TASK190 slice 3: Ray traced decides the scaler too, and says which */
	if (id == VIDITEM_MFX_SCALER)
	{
		const char *why = NULL;

		if (MetalFXDecided(&why) >= 0)
		{
			rule.enabled = 0;
			rule.text = why;
		}
	}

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
static struct { const char *cvar, *label; float want; was_t old; qboolean took; } s_now;	/* a change for the renderer's next frame */
static char s_said[384];	/* what was put back */
static qboolean s_said_due;	/* and the player has not been told */

/* the lists that wait, for "apply" or for the page to be left (gfx), where the player moved them (else -1), and the
   cursor: kept while VideoMenu_Init builds the pages again */
typedef struct { int gfx, found, mode, fullscreen, cursor; } choices_t;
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
static void GfxRule(void);
static int GfxLeave(void);
static qboolean GfxRefused(qboolean failed);
static qboolean GfxReclaim(void);
static void PagesRefresh(void);
static void PresentationRule(void);
static qboolean GfxActs(const menucommon_s *item);

static choices_t
ChoicesKeep(void)
{
	return (choices_t){ GfxChosen(), s_gfx_found,
		(s_mode_list.curvalue != s_built.mode) ? s_mode_list.curvalue : -1,
		(s_fs_box.curvalue != s_built.fullscreen) ? s_fs_box.curvalue : -1, s_ropts_menu.cursor };
}

static qboolean
Differs(float a, float b)
{
	return !(fabsf(a - b) < 1e-4f);
}

static was_t
Was(const char *cvar)
{
	return (was_t){ Cvar_VariableValue(cvar), Cvar_ServerWrote(cvar), Cvar_OwnUnder(cvar) };
}

/* The value with its writer. A server's is not put back over one that is the player's by now ("go back to", a
   line of their own), only over an item's that took the cvar from the server: took (FIX158, FIX443). */
static qboolean
PutBack(const char *cvar, was_t old, qboolean took)
{
	char text[64];

	if (old.servers && !took && !Cvar_ServerWrote(cvar))
	{
		return false;
	}
	Cvar_SetValue(cvar, old.value);
	Q_strlcpy(text, Cvar_VariableString(cvar), sizeof(text));
	Cvar_PutBackWhole(cvar, text, old.servers, &old.own);	/* the same one: it changes the writer alone */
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

/* the player moved item, also when that wrote nothing: its value stands, over a preset picked before (GfxLeave);
   servers: the value before it was a server's */
static void
LeaveMark(const menucommon_s *item, const char *cvar, qboolean servers)
{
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
		l->want = l->set = Cvar_VariableValue(cvar);
		l->took |= servers;
		/* the player chose the number that a server had written: it is theirs, there too */
		if (!Cvar_ServerWrote(cvar))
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
	const qboolean servers = cvar && Cvar_ServerWrote(cvar);

	if (!cvar)
	{
		return;
	}
	if (VidRules_Applies(cvar, s_built_renderer) == VIDAPPLY_NOW)
	{
		if (!s_now.cvar || strcmp(s_now.cvar, cvar))
		{
			s_now.old = Was(cvar);
		}
		s_now.took |= servers;
		s_now.cvar = cvar;
		s_now.label = item->name;
		s_now.want = value;
	}
	Cvar_SetValueByPlayer(cvar, value);
	LeaveMark(item, cvar, servers);
}

static char s_run_line[192];	/* what RunLine keeps for after a restart */
static qboolean s_restarts;	/* a restart that these pages asked for has not run yet */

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
		const float now = Cvar_VariableValue(VidRules_LeaveCvar(i));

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
		const float now = Cvar_VariableValue(VidRules_LeaveCvar(i));

		if (l->item && (!item || l->item == item) && (!page || l->item->parent == page) && !l->waits && Differs(now, l->opened.value) &&
			Differs(now, l->running.value))
		{
			return true;
		}
	}
	return false;
}

/* the close hook of the video, ray tracing, render options, tuning, preset actions and textures pages: every way out of a
   page runs it (menu.c) */
static void
LeavePage(menuframework_s *page)
{
	const int preset = (page == &s_video_menu) ? GfxLeave() : 0;
	qboolean restart = preset > 1;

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
		GfxRule();
	}
	s_gfx_found = c->found;
	s_mode_list.curvalue = (c->mode >= 0) ? c->mode : s_mode_list.curvalue;
	s_fs_box.curvalue = (c->fullscreen >= 0) ? c->fullscreen : s_fs_box.curvalue;
	s_ropts_menu.cursor = c->cursor;
}

/* the pages from the cvars as they are now, with what waits as it was */
static void
PagesRefresh(void)
{
	const choices_t c = ChoicesKeep();

	VideoMenu_Init();
	ChoicesBack(&c);
}

/* the frame after a change: the renderer may have put another value there (what the GPU has of
   r_anisotropic, R_TextureMode; ref_metal of r_metalfx, rm_fxscene.c) */
static void
NowCheck(void)
{
	const char *cvar = s_now.cvar;
	const float now = cvar ? Cvar_VariableValue(cvar) : 0;
	const qboolean other = cvar && Differs(now, s_now.want);

	/* in a line that draws, the loading plaque's say, the line may have written the value itself: the next frame puts the
	   old one back or not (took). Whose the renderer's own number is, cvar.c knows (Cvar_SetByRenderer, FIX508). */
	if (Cmd_ExecutingLine())
	{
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
static void
SizeLine(void)
{
	static char text[64];
	int w = (cls.state == ca_active && cl.refresh_prepped) ? cl.refdef.width : 0, h = cl.refdef.height, sw = w, sh = h;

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

	if (!item || !CL_UpscaleRunning())
	{
		Default_MenuDraw(m);
		return;
	}
	if (LeaveWaits(NULL, item))
	{
		item->statusbar = "leaving restarts and ends the run";
	}
	else if (GfxActs(item))
	{
		item->statusbar = "this restarts and ends the run";
	}
	else if (item == &s_apply_action.generic)
	{
		item->statusbar = "if this restarts, it ends the run";
	}
	Default_MenuDraw(m);
	item->statusbar = line;
}

static void
PageDraw(menuframework_s *m)
{
	NowCheck();
	SizeLine();
	if (m == &s_video_menu)
	{
		PresentationRule();
		if (GfxChosen() >= 0)
		{
			GfxRule();	/* a run can have begun or ended */
		}
	}
	RowsDraw(m);
}

/* Enter, and what stands for it on a mouse or a gamepad, moves no list and no slider: there it is no key, which only
   closes a message box, so that an item's callback runs for a move alone (FIX504) */
static const char *
PageKey(menuframework_s *m, int key)
{
	const menucommon_s *item = Menu_ItemAtCursor(m);
	const qboolean moves = item && (item->type == MTYPE_SPINCONTROL || item->type == MTYPE_SLIDER);

	return Default_MenuKey(m, (moves && Key_GetMenuKey(key) == K_ENTER) ? 0 : key);
}

static int s_mfx_scaler_prev;

/* The scale item's choices: the steps, and "custom" while the cvar holds
   a value that is not a step. Their names are VidRules_ScaleName's, which
   the optimizer's result screen shows too (ScaleNamesInit). */
#define SCALE_STEPS 6
static const char *s_scale_names[SCALE_STEPS + 1];
static const char *s_scale_names_custom[SCALE_STEPS + 2];
static const char *s_scale_na_names[] = { "n/a", NULL };

/*
 * The scale item follows its rule: greyed it shows "n/a", enabled it
 * shows its choices with the value read from r_metalfx_scale. Called when
 * the menu is built and whenever the scaler item moves.
 */
static void
ScaleNamesInit(void)
{
	for (int i = 0; i < SCALE_STEPS; i++)
	{
		s_scale_names[i] = s_scale_names_custom[i] = VidRules_ScaleName(i);
	}
	s_scale_names_custom[SCALE_STEPS] = "custom";
}

static void
ScaleItemUpdate(int scaler)
{
	ScaleNamesInit();
	SetRule(&s_mfx_scale_list.generic, VIDITEM_MFX_SCALE, scaler);

	if (s_mfx_scale_list.generic.flags & QMF_GRAYED)
	{
		s_mfx_scale_list.itemnames = s_scale_na_names;
		s_mfx_scale_list.curvalue = 0;
	}
	else if (s_mfx_scale_list.itemnames == s_scale_na_names)
	{
		const int idx = VidRules_ScaleIndex(Cvar_VariableValue("r_metalfx_scale"));

		s_mfx_scale_list.itemnames = (idx < VidRules_NumScales()) ? s_scale_names : s_scale_names_custom;
		s_mfx_scale_list.curvalue = idx;
	}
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

/*
 * The scaler list was moved one step: a mode the GPU lacks is skipped
 * (never selected), and the scale item follows whether a scaler is on.
 */
static void
MetalScalerChanged(void *self)
{
	const menulist_s *list = (const menulist_s *)self;
	const int mode = VidRules_ScalerStep(MetalModeMask(), s_mfx_scaler_prev, list->curvalue);

	if (mode != s_mfx_scaler_prev)
	{
		ItemWrite(&list->generic, "r_metalfx", mode);
	}
	PagesRefresh();
}

/* the other lists, by the viditem_t in localdata[0]: the value of a step is its number, but for two */
static void
ListChanged(void *self)
{
	const menulist_s *list = (const menulist_s *)self;
	const viditem_t id = (viditem_t)list->generic.localdata[0];
	const int step = list->curvalue;

	ItemWrite(&list->generic, VidRules_Cvar(id, s_built_renderer),
		(id == VIDITEM_AO_SCALE) ? VidRules_AOScaleValue(step) : (id == VIDITEM_AO_RAYS) ? step + 1 : step);
	PagesRefresh();   /* the denoiser decides the scaler's item */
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

/* "apply": the mode and fullscreen, where the player moved the item; everything else is written as it
   changes or as the page is left, and the one restart is for that too */
static void
ApplyChanges(void *unused)
{
	const choices_t c = ChoicesKeep();
	const int moved[VIDSCREEN_NUM] = { -1, c.mode, c.fullscreen } /* no item has the renderer */;
	char want[VIDSCREEN_NUM][64];
	qboolean any = false, restart;

	if (s_try.state != TRY_NONE)
	{
		return;   /* selected twice before the restart */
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
	/* after the modes: auto, then custom; the fullscreen window has the size of the desktop */
	if ((c.mode >= 0 || c.fullscreen >= 0) && !strcmp(want[VIDSCREEN_FULLSCREEN], "2"))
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
		if (strcmp(want[i], now.value))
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
	/* before the renderer sees what the pages wrote, another value is a line's */
	for (int i = 0; i < VIDLEAVE_NUM; i++)
	{
		const char *cvar = VidRules_LeaveCvar(i);

		s_leave[i].took = s_leave[i].took && !Differs(Cvar_VariableValue(cvar), s_leave[i].set);
	}
	s_now.took = s_now.cvar && s_now.took && !Differs(Cvar_VariableValue(s_now.cvar), s_now.want);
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
 * The renderer's own settings are a page of their own: one list of every
 * item is 240 units tall, as tall as the smallest virtual screen, and
 * centred it starts over the banner. Each page is centred and fits below
 * the banner and above the bottom edge down to that height;
 * tests/menu/videomenu_test.c asserts it.
 */
static char s_hdr_peak_note[64];

static void RTSetRule(menucommon_s *item, vidrule_t rule);
static vidrule_t HdrRule(int item, const char *renderer, char *note, size_t len);

/* the HDR items' greying and the colour space's, which r_hdr 1 sets, from the cvars as they are now */
static void
HdrMenu_Rules(void)
{
	static const char *cs_names[] = { "untagged", "sRGB", NULL };
	static const char *cs_na_names[] = { "n/a", NULL };
	const int metal = (VidRules_Renderer(s_built_renderer) == VIDREF_METAL);

	RTSetRule(&s_hdr_list.generic, HdrRule(VIDHDR_ITEM_ON, s_built_renderer, NULL, 0));
	RTSetRule(&s_hdr_peak_slider.generic, HdrRule(VIDHDR_ITEM_PEAK, s_built_renderer,
			s_hdr_peak_note, sizeof(s_hdr_peak_note)));
	s_hdr_list.curvalue = (Cvar_VariableValue("r_hdr") == 1.0f);

	SetRule(&s_colorspace_list.generic, VIDITEM_COLORSPACE,
		metal && VidRules_HdrInForce(Cvar_VariableValue("r_hdr"), Cvar_VariableValue("r_presentation")));
	const qboolean grayed = (s_colorspace_list.generic.flags & QMF_GRAYED) != 0;

	s_colorspace_list.itemnames = grayed ? cs_na_names : cs_names;
	s_colorspace_list.curvalue = !grayed && (Cvar_VariableValue("metal_colorspace") == 1.0f);
}

/* r_hdr from the menu: written at once, so the renderer switches at the next frame */
static void
HdrChanged(void *unused)
{
	if (!(s_hdr_list.generic.flags & QMF_GRAYED))
	{
		Cvar_SetValueByPlayer("r_hdr", (float)(s_hdr_list.curvalue == 1));
	}
	HdrMenu_Rules();
}

/* the slider writes r_hdr_peak itself; the note follows */
static void
HdrPeakChanged(void *unused)
{
	HdrMenu_Rules();
}

static void
OpenRendererOptions(void *unused)
{
	GfxForPage();
	PagesRefresh();   /* a change on the tuning screen or the console shows here */
	s_ropts_menu.draw = PageDraw;
	s_ropts_menu.key = PageKey;
	s_ropts_menu.close = LeavePage;

	M_PushMenu(&s_ropts_menu);
}

/*
 * The ray-tracing screen (TASK194): a switch for each pass and a slider for
 * each of its settings, rows of vidrules.c's table. Every change is written
 * to its cvar at once, so the renderer applies it from the next frame; the
 * screen keeps the 3D view behind it undimmed (keepview) and its items on
 * the left. Every item is always shown: greyed with its reason off metal,
 * on a device without ray tracing (r_rt_available, which ref_metal sets at
 * start), and for a slider while its effect is off.
 */
#define RT_MAX_ROWS 16

static menuframework_s s_rt_menu;
static menuaction_s s_rt_action;   /* the entry in the video menu */
/* TASK183: r_presentation; a mode that does not apply is shown with its reason */
static menulist_s s_pres_list;
static char s_pres_text[VIDPRES_COUNT][48];
static const char *s_pres_names[VIDPRES_COUNT + 1];
static menulist_s s_rt_switches[RT_MAX_ROWS];
static menuslider_s s_rt_sliders[RT_MAX_ROWS];
static menuaction_s s_rt_defaults_action;
static menucommon_s *s_rt_items[RT_MAX_ROWS];
static int s_rt_rows;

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
			Cvar_VariableValue("r_presentation"), Cvar_VariableValue("r_hdr"));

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

static const char *const *
DenoiserNames(void)
{
	static const char *const names[] = { "off", "bilateral", "MetalFX", NULL };
	static const char *const spatial_only[] = { "off", "bilateral", NULL };

	return VidRules_Has(PLATITEM_TEMPORAL) ? names : spatial_only;
}

/* whether the platform has a row of the tuning page, and the values that its list shows there */
static qboolean
TuneThere(const vidrt_control_t *c)
{
	return VidRules_HdrItem(c->cvar) < 0 || VidRules_Has(PLATITEM_HDR);
}

static const char *const *
TuneChoices(const vidrt_control_t *c)
{
	static const char *spatial_only[3];

	if (strcmp(c->cvar, "r_metalfx") || VidRules_Has(PLATITEM_TEMPORAL))
	{
		return c->choices;
	}
	spatial_only[0] = c->choices[0];
	spatial_only[1] = c->choices[1];
	return spatial_only;
}

/*
 * The tuning screen (TASK195): vidrules.c's rt_tune rows, each written to
 * its cvar at once (live), then the A/B toggle and the presets, which run
 * the console commands of rtpreset.c (rt_ab, rt_preset). The presentation
 * alone needs a restart, on leaving (LeavePage). As the ray-tracing
 * screen, it keeps the view undimmed and every item shown.
 */
#define TUNE_MAX_ROWS VIDTUNE_MAX_ROWS
#define TUNE_MAX_STEPS 80

static menuframework_s s_tune_menu;
static menuaction_s s_rt_tune_action;   /* the entry on the ray-tracing screen */
static menulist_s s_tune_lists[TUNE_MAX_ROWS];
static menuslider_s s_tune_sliders[TUNE_MAX_ROWS];
static menucommon_s *s_tune_items[TUNE_MAX_ROWS];
static char s_tune_steps[2][TUNE_MAX_STEPS][8];
static const char *s_tune_step_names[2][TUNE_MAX_STEPS + 1];
static menuaction_s s_tune_ab, s_tune_stock, s_tune_save, s_tune_load, s_tune_asb;
static menufield_s s_tune_name;
static char s_tune_ab_text[64], s_tune_status[96], s_tune_hdr_note[64];
static int s_tune_rows;

/* the pair r_rt_sun_angles as two numbers, its default when it is not two */
static void
TuneReadPair(const vidrt_control_t *c, float *a, float *b)
{
	float def_a = 0.0f, def_b = 0.0f;
	const qboolean pair = sscanf(Cvar_VariableString(c->cvar), "%f %f", a, b) == 2;

	sscanf(c->def, "%f %f", &def_a, &def_b);

	/* a half that Metal does not take (rm_rtsun_angles_in), or no number, is the default's, shown and written back
	   with the other one (FIX443) */
	*a = (pair && 0.0f <= *a && *a <= 90.0f) ? *a : def_a;
	*b = (pair && 0.0f <= *b && *b < 360.0f) ? *b : def_b;
}

static int
TuneIndex(const vidrt_control_t *c, float v)
{
	int n = (int)((c->max - c->min) / c->step + 0.5f), i;

	if (!isfinite(v))
	{
		v = (float)atof(c->def);
	}

	/* clamped before the cast: a float out of int's range (r_metalfx 1e30) is undefined to convert */
	if (!(v >= c->min))
	{
		return 0;
	}
	if (v > c->max)
	{
		return n;
	}
	i = (int)((v - c->min) / c->step + 0.5f);
	return (i < 0) ? 0 : ((i > n) ? n : i);
}

static void
TuneMenu_Values(void)
{
	for (int i = 0; i < s_tune_rows; i++)
	{
		const vidrt_control_t *c = VidRules_TuneControl(i);
		menulist_s *l = (menulist_s *)s_tune_items[i];
		float a, b;

		if (c->part == 1 || c->part == 2)
		{
			TuneReadPair(c, &a, &b);
			l->curvalue = TuneIndex(c, (c->part == 1) ? a : b);
		}
		else if (c->part == VIDTUNE_PART_DEBUG)
		{
			l->curvalue = DebugViewChosen();
		}
		else if (c->choices)
		{
			/* an overridden row shows the value in use: Retro reads r_metalfx as 0, Ray traced as its scaler */
			const int fx = !strcmp(c->cvar, "r_metalfx") ? MetalFXDecided(NULL) : -1;

			l->curvalue = ListedValue(l->itemnames, TuneIndex(c, (fx >= 0) ? (float)fx : Cvar_VariableValue(c->cvar)));
		}
	}
}

/* the side rt_ab shows: the label r_rt_ab carries up to its '|', A when empty. A row has 18 letters: the word "preset"
   of the label (RTP_Publish) is left out, so that ten letters of its name are there */
static const char *
TuneSide(void)
{
	const char *spec = Cvar_VariableString("r_rt_ab");
	const char *bar = rm_ab_bar(spec);

	if (!bar)
	{
		return "A: yours";
	}
	snprintf(s_tune_status, sizeof(s_tune_status), "%.*s", (int)(bar - spec), spec);
	if (!strncmp(s_tune_status, "B: preset ", 10))
	{
		memmove(s_tune_status + 3, s_tune_status + 10, strlen(s_tune_status + 10) + 1);
	}
	return s_tune_status;
}

static void
TuneMenu_Rules(void)
{
	const int available = (Cvar_VariableValue("r_rt_available") != 0);
	const float pres = Cvar_VariableValue("r_presentation");
	const int metal = VidRules_RTEntry(s_built_renderer).enabled;
	const char *nameerr = VidRules_PresetNameError(s_tune_name.buffer);
	const vidrule_t norule = { 0, "needs the Metal renderer" };

	for (int i = 0; i < s_tune_rows; i++)
	{
		const vidrt_control_t *c = VidRules_TuneControl(i);
		const vidrt_control_t *e = VidRules_RTControl(c->effect);
		int on = e ? VidRules_RTEffective(c->effect, s_built_renderer, available, pres,
				Cvar_VariableValue(e->cvar)) : 1;
		int over = e && !on && VidRules_RTOverridden(c->effect, s_built_renderer, available, pres);
		const char *abwhy = NULL;
		vidrule_t rule;

		/*
		 * TASK59 slice 2b: the accumulation's row is on while any effect it acts on runs.
		 * Under RT-primary in force the mode runs the water, and since TASK190 slice 2 its
		 * blur, so the row is live there (it also accumulates the mode's light).
		 */
		if (c->effect == VIDTUNE_EFFECT_ACCUM)
		{
			/* TASK266: the effects as the renderer reads them, the A/B side and the finite test included */
			on = EffectsWanted(available, pres, Cvar_VariableString("r_rt_ab"), &over, &abwhy);
		}

		if (VidRules_HdrItem(c->cvar) >= 0)
		{
			/* TASK196 (HD5): the HDR rows by the display's reading */
			RTSetRule(s_tune_items[i], HdrRule(VidRules_HdrItem(c->cvar), s_built_renderer,
					s_tune_hdr_note, sizeof(s_tune_hdr_note)));
			continue;
		}
		/* TASK190 slice 3: the scaler's row, when the presentation decides it, says what it reads */
		if (!strcmp(c->cvar, "r_metalfx"))
		{
			const char *why = NULL;

			if (MetalFXDecided(&why) >= 0)
			{
				RTSetRule(s_tune_items[i], (vidrule_t){ 0, why });
				continue;
			}
		}
		/* TASK188: a row of an effect the mode reads off (Ray traced's sun and AO) is the mode's too */
		rule = (VidRules_TuneOverridden(i, s_built_renderer, available, pres) || over) ?
			(vidrule_t){ 0, "set by the presentation" } :
			abwhy ? (vidrule_t){ 0, abwhy } : /* TASK266: the B side alone reads the effects off, as AO's lists say */
			VidRules_TuneItem(i, s_built_renderer, available, on);
		/*
		 * TASK260: the accumulation is RT7's, which only the bilateral denoiser runs; the denoiser's other
		 * values read it as 0. A row already greyed keeps its own, more precise reason (the presentation,
		 * no ray tracing, no effect on).
		 */
		if (rule.enabled && !strcmp(c->cvar, "r_rt_temporal"))
		{
			const char *why = NULL;

			if (VidRules_DenoiserAccumOverridden(s_built_renderer, MetalModeMask(), DenoiserValue(), &why))
			{
				rule = (vidrule_t){ 0, why };
			}
		}
		RTSetRule(s_tune_items[i], rule);
	}

	snprintf(s_tune_ab_text, sizeof(s_tune_ab_text), "A/B: %.13s", TuneSide());	/* a longer name is cut */
	RTSetRule(&s_tune_ab.generic, metal ? (vidrule_t){ 1, "Enter flips A and B; bind a key to rt_ab" } : norule);
	RTSetRule(&s_tune_stock.generic, metal ? (vidrule_t){ 1, "B is every setting at its default" } : norule);
	RTSetRule(&s_tune_name.generic, (vidrule_t){ 1, "letters, digits, '_' and '-'" });
	RTSetRule(&s_tune_save.generic, nameerr ? (vidrule_t){ 0, nameerr } :
		(vidrule_t){ 1, "saves to presets/rt-<name>.cfg" });
	RTSetRule(&s_tune_load.generic, nameerr ? (vidrule_t){ 0, nameerr } :
		(vidrule_t){ 1, "sets every tuning value from the preset" });
	RTSetRule(&s_tune_asb.generic, !metal ? norule : nameerr ? (vidrule_t){ 0, nameerr } :
		(vidrule_t){ 1, "the preset as B; writes no setting" });

	Menu_SetStatusBar(&s_tune_menu, "Esc: back; changes show at once");
}

static void
TuneChanged(void *self)
{
	menulist_s *l = (menulist_s *)self;
	const vidrt_control_t *c = VidRules_TuneControl(l->generic.localdata[0]);
	char buf[32];
	float a, b, v;

	if (!c)
	{
		return;
	}
	if (!strcmp(c->cvar, "r_metalfx"))
	{
		/* a mode the GPU lacks is skipped, as on the renderer's page: the renderer would put back a lower
		   one at the next frame, and a step up would never get past it (TASK175). Where there is no other one
		   that way, nothing is written: a value between two steps stays (FIX504), and a server's mode, maybe
		   one the GPU lacks, stays the server's (FIX443). A mode that the list was moved to is written, also
		   where a server has written it since the page was drawn. */
		const int was = VidRules_ScalerIndex(Cvar_VariableValue(c->cvar)), want = l->curvalue;

		l->curvalue = VidRules_ScalerStep(MetalModeMask(), was, want);

		if (l->curvalue == was && want != was)
		{
			return;
		}
	}
	else if (c->restart)
	{
		/* a presentation that does not apply is stepped over, never chosen: Ray traced is past Retro (TASK193) */
		const int was = TuneIndex(c, Cvar_VariableValue(c->cvar)), dir = (l->curvalue < was) ? -1 : 1;

		while (l->curvalue >= 0 && l->curvalue < VIDPRES_COUNT && !VidRules_PresentationMode(l->curvalue,
				s_built_renderer, Cvar_VariableValue("r_rt_available") != 0, MetalModeMask()).enabled)
		{
			l->curvalue += dir;
		}
		if (l->curvalue < 0 || l->curvalue >= VIDPRES_COUNT)
		{
			l->curvalue = was;
			return;
		}
	}
	v = c->min + c->step * (float)l->curvalue;
	if (c->part == 1 || c->part == 2)
	{
		TuneReadPair(c, &a, &b);
		Com_sprintf(buf, sizeof(buf), "%g %g", (c->part == 1) ? v : a, (c->part == 2) ? v : b);
		Cvar_SetByPlayer(c->cvar, buf);
	}
	else if (c->part == VIDTUNE_PART_DEBUG)
	{
		/* one view at a time */
		for (int i = 1; i < VidRules_NumDebugViews(); i++)
		{
			Cvar_SetValueByPlayer(VidRules_DebugView(i), (i == l->curvalue) ? 1.0f : 0.0f);
		}
		/* TASK190 slice 3: Ray traced's scaler row reads off while a view it draws is chosen, and shows it */
		TuneMenu_Values();
	}
	else
	{
		ItemWrite(&l->generic, c->cvar, v);
	}

	TuneMenu_Rules();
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

static void TuneAB(void *unused) { Cbuf_AddText("rt_ab\n"); }
static void TuneStock(void *unused) { Cbuf_AddText("rt_ab stock\n"); }
static void TuneSave(void *unused) { TuneCommand("save"); }
static void TuneLoad(void *unused) { TuneCommand("load"); }
static void TuneAsB(void *unused) { TuneCommand("ab"); }

static void
TuneDraw(menuframework_s *m)
{
	NowCheck();
	TuneMenu_Values();   /* a load or an rt_ab from the console shows at once */
	TuneMenu_Rules();
	RowsDraw(m);
}

static void
TuneAddAction(menuaction_s *a, const char *name, int y, void (*fn)(void *))
{
	memset(a, 0, sizeof(*a));
	a->generic.type = MTYPE_ACTION;
	a->generic.name = name;
	a->generic.x = 0;
	a->generic.y = y;
	a->generic.callback = fn;
	Menu_AddItem(&s_tune_menu, (void *)a);
}

static void
TuneMenu_Init(void)
{
	int y = 0, nl = 0, ns = 0;

	memset(&s_tune_menu, 0, sizeof(s_tune_menu));
	s_tune_menu.title = "Tuning";
	s_tune_menu.keepview = 1;
	s_tune_rows = 0;

	for (int i = 0; (i < VidRules_TuneNum()) && (i < TUNE_MAX_ROWS); i++)
	{
		const vidrt_control_t *c = VidRules_TuneControl(i);
		menucommon_s *g;

		/* registered as the renderer does: saved with the configuration where it saves them */
		Cvar_Get(c->cvar, (c->part == VIDTUNE_PART_DEBUG) ? "0" : c->def, c->flags);

		if (c->choices || c->part)
		{
			menulist_s *l = &s_tune_lists[nl++];

			memset(l, 0, sizeof(*l));
			l->generic.type = MTYPE_SPINCONTROL;
			l->generic.callback = TuneChanged;
			l->itemnames = (const char **)(c->choices ? TuneChoices(c) : NULL);
			if (c->part == 1 || c->part == 2)
			{
				int k = 0;

				for (float v = c->min; v <= c->max + 0.001f && k < TUNE_MAX_STEPS; v += c->step, k++)
				{
					snprintf(s_tune_steps[c->part - 1][k], sizeof(s_tune_steps[0][0]), c->format, v);
					s_tune_step_names[c->part - 1][k] = s_tune_steps[c->part - 1][k];
				}
				s_tune_step_names[c->part - 1][k] = NULL;
				l->itemnames = (const char **)s_tune_step_names[c->part - 1];
			}
			g = &l->generic;
		}
		else
		{
			menuslider_s *s = &s_tune_sliders[ns++];

			memset(s, 0, sizeof(*s));
			s->generic.type = MTYPE_SLIDER;
			s->cvar = (char *)c->cvar;
			s->minvalue = c->min;
			s->maxvalue = c->max;
			s->slidestep = c->step;
			s->printformat = (char *)c->format;
			g = &s->generic;
		}

		g->name = c->label;
		g->x = 0;
		g->y = (y += TuneThere(c) ? 10 : 0);
		g->localdata[0] = i;
		s_tune_items[s_tune_rows++] = g;
		if (TuneThere(c))
		{
			Menu_AddItem(&s_tune_menu, (void *)g);
		}
	}

	TuneAddAction(&s_tune_ab, s_tune_ab_text, (y += 20), TuneAB);
	TuneAddAction(&s_tune_stock, "B: stock", (y += 10), TuneStock);

	memset(&s_tune_name, 0, sizeof(s_tune_name));
	s_tune_name.generic.type = MTYPE_FIELD;
	s_tune_name.generic.name = "preset name";
	s_tune_name.generic.flags = QMF_LEFT_JUSTIFY;
	s_tune_name.generic.x = 0;
	s_tune_name.generic.y = (y += 20);
	Field_InitState(&s_tune_name, "", VIDPRESET_MAXNAME, 16);
	Menu_AddItem(&s_tune_menu, (void *)&s_tune_name);

	TuneAddAction(&s_tune_save, "save preset", (y += 20), TuneSave);
	TuneAddAction(&s_tune_load, "load preset", (y += 10), TuneLoad);
	TuneAddAction(&s_tune_asb, "preset as B", (y += 10), TuneAsB);

	TuneMenu_Values();
	TuneMenu_Rules();
	s_tune_menu.layout = Menu_LayoutLeft;
	Menu_Layout(&s_tune_menu);
}

static void
OpenTuning(void *unused)
{
	TuneMenu_Init();
	s_tune_menu.draw = TuneDraw;
	s_tune_menu.key = PageKey;
	s_tune_menu.close = LeavePage;

	M_PushMenu(&s_tune_menu);
}

/*
 * The settings optimizer's screen (TASK204; docs/plans/settings-optimizer.md,
 * vidrules.h's vidopt_t), reached from the ray-tracing screen. It drives
 * the commands of optimize.c and rtpreset.c, and writes only optimize_rank
 * and optimize_target: the player's own settings (A) stay as they are
 * until accept, which is rt_preset load of the result. Every item shown,
 * greyed with its reason where it does not apply.
 */
_Static_assert(VIDOPT_NPRI == OPT_NPRI, "the screen's priorities are optsearch.h's");
_Static_assert(VIDOPT_RESOLUTION == OPT_RESOLUTION && VIDOPT_RT == OPT_RT && VIDOPT_HDR == OPT_HDR &&
	VIDOPT_UPSCALE == OPT_UPSCALE && VIDOPT_DENOISE == OPT_DENOISE && VIDOPT_PRESENTATION == OPT_PRESENTATION,
	"the screen's priorities are numbered as optsearch.h's");

static menuframework_s s_opt_menu;
static menuaction_s s_rt_opt_action;   /* the entry on the ray-tracing screen */
static menulist_s s_opt_pri[VIDOPT_NPRI];
static menufield_s s_opt_target, s_opt_name;
static menuaction_s s_opt_run, s_opt_cancel, s_opt_review, s_opt_flip, s_opt_save, s_opt_accept;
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

/*
 * A run has finished and its result is still on B: what review, flip, save and accept act on. A trial
 * candidate (B labelled for the run) and a preset the player put on B are not a result.
 */
static int
OptResult(char *name, size_t len)
{
	rtpreset_state_t st;
	char res[VIDPRESET_MAXNAME + 1];

	RTPreset_GetState(&st);
	if (!Optimize_Result(res, sizeof(res)) || strcmp(res, st.bname))
	{
		if (name && len)
		{
			name[0] = '\0';
		}
		return 0;
	}
	if (name && len)
	{
		Q_strlcpy(name, res, (int)len);
	}
	return 1;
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
		VIDOPT_REVIEW, VIDOPT_FLIP, VIDOPT_SAVE, VIDOPT_ACCEPT };
	menucommon_s *const gen[VIDOPT_COUNT] = { &s_opt_pri[0].generic, &s_opt_pri[1].generic,
		&s_opt_pri[2].generic, &s_opt_pri[3].generic, &s_opt_pri[4].generic, &s_opt_pri[5].generic,
		&s_opt_target.generic, &s_opt_name.generic, &s_opt_run.generic, &s_opt_cancel.generic,
		&s_opt_review.generic, &s_opt_flip.generic, &s_opt_save.generic, &s_opt_accept.generic };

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
	in.have_result = OptResult(NULL, 0);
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

	Menu_SetStatusBar(&s_opt_menu, s_opt_note[0] ? s_opt_note : "A is unchanged until accept");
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
	const float vh = viddef.height / SCR_GetMenuScale();
	const int fits = 20 + 10 * (nlines + 1 + VIDOPTRES_NCHOICES) <= vh - 8, gap = fits ? 1 : 0, title = fits ? 20 : 12;
	const float y = (vh - 10 * (nlines + gap + VIDOPTRES_NCHOICES) - title) / 2;

	m->y = (int)((y > 0) ? y : 0) + title;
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
	int x;

	OptRes_Build();   /* and its place */
	x = (int)((viddef.width - VIDOPTRES_LINELEN * 8 * scale) / 2);
	m->x = (x > 0) ? x : 0;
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
static void OptFlip(void *unused) { if (!(s_opt_flip.generic.flags & QMF_GRAYED)) { Cbuf_AddText("rt_ab\n"); } }

/* the result, B, saved under the name in the field: the rows of B as they are, written to no setting */
static void
OptSave(void *unused)
{
	const char *names[RTPRESET_MAXROWS], *vals[RTPRESET_MAXROWS];
	rtpreset_state_t st;
	int n = 0;

	if ((s_opt_save.generic.flags & QMF_GRAYED) || VidRules_PresetNameError(s_opt_name.buffer))
	{
		return;
	}
	RTPreset_GetState(&st);
	for (int i = 0; i < VidRules_PresetNum() && i < RTPRESET_MAXROWS; i++)
	{
		names[n] = VidRules_PresetCvar(i, NULL);
		vals[n++] = st.bvals[i];
	}
	snprintf(s_opt_note, sizeof(s_opt_note), RTPreset_SaveSet(s_opt_name.buffer, names, vals, n) ?
		"saved the result as %s" : "the result was not saved", s_opt_name.buffer);
	s_opt_note[VIDRULE_MAXTEXT] = '\0';	/* a long name is cut: both ends of a longer line would be */
}

/* accept: the player's own rt_preset load of the result; nothing before it writes a setting */
static void
OptAccept(void *unused)
{
	char name[VIDPRESET_MAXNAME + 1], cmd[96];

	if ((s_opt_accept.generic.flags & QMF_GRAYED) || !OptResult(name, sizeof(name)) || VidRules_PresetNameError(name))
	{
		return;
	}
	Com_sprintf(cmd, sizeof(cmd), "rt_preset load %s\n", name);
	Cbuf_AddText(cmd);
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
	s_opt_menu.keepview = 1;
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
	OptAddField(&s_opt_name, VidRules_OptimizeLabel(VIDOPT_NAME), "optimized", VIDPRESET_MAXNAME, (y += 10));
	OptAddAction(&s_opt_run, s_opt_run_text, (y += 20), OptRun);
	OptAddAction(&s_opt_cancel, VidRules_OptimizeLabel(VIDOPT_CANCEL), (y += 10), OptCancel);
	OptAddAction(&s_opt_review, VidRules_OptimizeLabel(VIDOPT_REVIEW), (y += 20), OptReview);
	OptAddAction(&s_opt_flip, VidRules_OptimizeLabel(VIDOPT_FLIP), (y += 10), OptFlip);
	OptAddAction(&s_opt_save, VidRules_OptimizeLabel(VIDOPT_SAVE), (y += 10), OptSave);
	OptAddAction(&s_opt_accept, VidRules_OptimizeLabel(VIDOPT_ACCEPT), (y += 10), OptAccept);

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

/* each row's greying, from the cvars as they are now */
static void
RTMenu_Rules(void)
{
	const int available = (Cvar_VariableValue("r_rt_available") != 0);
	const float pres = Cvar_VariableValue("r_presentation");

	for (int i = 0; i < s_rt_rows; i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);
		const vidrt_control_t *e = VidRules_RTControl(c->effect);

		RTSetRule(s_rt_items[i], VidRules_RTRow(i, s_built_renderer, available, pres,
				e ? Cvar_VariableValue(e->cvar) : 0.0f));
	}

	RTSetRule(&s_rt_defaults_action.generic, VidRules_RTItem(-1, s_built_renderer, available, 1));

	/* TASK195: the tuning screen, greyed for the reasons the reset is */
	{
		vidrule_t r = VidRules_RTItem(-1, s_built_renderer, available, 1);

		RTSetRule(&s_rt_tune_action.generic,
			r.enabled ? (vidrule_t){ 1, "the other settings, A/B and presets" } : r);
	}
}

static void
RTSwitchChanged(void *self)
{
	menulist_s *l = (menulist_s *)self;
	const vidrt_control_t *c = VidRules_RTControl(l->generic.localdata[0]);

	if (c)
	{
		Cvar_SetValueByPlayer(c->cvar, (float)l->curvalue);
	}

	RTMenu_Rules();
}

static void
RTChoiceChanged(void *self)
{
	menulist_s *l = (menulist_s *)self;
	const vidrt_control_t *c = VidRules_RTControl(l->generic.localdata[0]);

	if (c)
	{
		/* the only choice row is r_rt_ao_scale: full, 1/2, 1/3 */
		Cvar_SetValueByPlayer(c->cvar, VidRules_AOScaleValue(l->curvalue));
	}
}

/* each switch and choice shows its cvar; a slider reads its own as it draws */
static void
RTMenu_Values(void)
{
	for (int i = 0; i < s_rt_rows; i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);

		if (c->choices)
		{
			((menulist_s *)s_rt_items[i])->curvalue = VidRules_AOScaleIndex(Cvar_VariableValue(c->cvar));
		}
		else if (c->effect < 0)
		{
			((menulist_s *)s_rt_items[i])->curvalue = VidRules_RTEffective(i, s_built_renderer,
				(Cvar_VariableValue("r_rt_available") != 0), Cvar_VariableValue("r_presentation"),
				Cvar_VariableValue(c->cvar));
		}
	}
}

static void
RTResetDefaults(void *unused)
{
	const int available = (Cvar_VariableValue("r_rt_available") != 0);
	const float pres = Cvar_VariableValue("r_presentation");
	int kept = 0;

	for (int i = 0; i < s_rt_rows; i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);

		/* a switch the presentation decides is the user's own: not written */
		const vidrt_control_t *e = (c->effect >= 0) ? VidRules_RTControl(c->effect) : NULL;
		const vidrule_t row = VidRules_RTRow(i, s_built_renderer, available, pres,
			e ? Cvar_VariableValue(e->cvar) : 0.0f);

		/* a row greyed "set by the presentation" (a switch, or a tuning row of a
		   switch Retro reads off) is not written (TASK197) */
		if (VidRules_RTOverridden(i, s_built_renderer, available, pres) ||
			(!row.enabled && row.text && !strcmp(row.text, "set by the presentation")))
		{
			kept = 1;
			continue;
		}

		Cvar_SetByPlayer(c->cvar, c->def);
	}

	RTMenu_Values();
	RTMenu_Rules();

	if (kept)
	{
		s_rt_defaults_action.generic.statusbar = "the presentation's switches are kept";
	}
}

/* the screen from the cvars as they are now */
static void
RTMenu_Show(void)
{
	RTMenu_Values();
	RTMenu_Rules();
	Menu_SetStatusBar(&s_rt_menu, VidRules_RTStatus(s_built_renderer, Cvar_VariableValue("r_rt_available") != 0,
			Cvar_VariableValue("r_presentation")));
}

static void
RTMenu_Init(void)
{
	static const char *onoff[] = { "off", "on", NULL };
	int y = 0, nsw = 0, nsl = 0;

	memset(&s_rt_menu, 0, sizeof(s_rt_menu));
	s_rt_menu.title = "Ray tracing";
	s_rt_menu.keepview = 1;
	s_rt_rows = 0;

	for (int i = 0; (i < VidRules_RTNum()) && (i < RT_MAX_ROWS); i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);
		menucommon_s *g;

		/* the menu registers each one saved with the configuration, as the renderer does */
		Cvar_Get(c->cvar, c->def, c->flags);

		if (c->effect < 0 || c->choices)
		{
			menulist_s *l = &s_rt_switches[nsw++];

			memset(l, 0, sizeof(*l));
			l->generic.type = MTYPE_SPINCONTROL;
			l->generic.callback = c->choices ? RTChoiceChanged : RTSwitchChanged;
			l->itemnames = c->choices ? c->choices : onoff;
			g = &l->generic;
		}
		else
		{
			menuslider_s *s = &s_rt_sliders[nsl++];

			memset(s, 0, sizeof(*s));
			s->generic.type = MTYPE_SLIDER;
			s->cvar = (char *)c->cvar;
			s->minvalue = c->min;
			s->maxvalue = c->max;
			s->slidestep = c->step;
			s->printformat = (char *)c->format;
			g = &s->generic;
			if (i > 0 && VidRules_RTControl(i - 1)->effect < 0)
			{
				y += 10;   /* a gap between the switches and the sliders */
			}
		}

		g->name = c->label;
		g->x = 0;
		g->y = (y += 10);
		g->localdata[0] = i;
		s_rt_items[s_rt_rows++] = g;
		Menu_AddItem(&s_rt_menu, (void *)g);
	}

	memset(&s_rt_defaults_action, 0, sizeof(s_rt_defaults_action));
	s_rt_defaults_action.generic.type = MTYPE_ACTION;
	s_rt_defaults_action.generic.name = "reset to defaults";
	s_rt_defaults_action.generic.x = 0;
	s_rt_defaults_action.generic.y = (y += 20);
	s_rt_defaults_action.generic.callback = RTResetDefaults;
	Menu_AddItem(&s_rt_menu, (void *)&s_rt_defaults_action);

	memset(&s_rt_tune_action, 0, sizeof(s_rt_tune_action));
	s_rt_tune_action.generic.type = MTYPE_ACTION;
	s_rt_tune_action.generic.name = "tuning...";
	s_rt_tune_action.generic.x = 0;
	s_rt_tune_action.generic.y = (y += 10);
	s_rt_tune_action.generic.callback = OpenTuning;
	Menu_AddItem(&s_rt_menu, (void *)&s_rt_tune_action);

	/* TASK204: the settings optimizer's screen; every item of it is shown, greyed where it does not apply */
	memset(&s_rt_opt_action, 0, sizeof(s_rt_opt_action));
	s_rt_opt_action.generic.type = MTYPE_ACTION;
	s_rt_opt_action.generic.name = "optimizer...";
	s_rt_opt_action.generic.x = 0;
	s_rt_opt_action.generic.y = (y += 10);
	s_rt_opt_action.generic.callback = OpenOptimizer;
	s_rt_opt_action.generic.statusbar = "what to give up for a target frame rate";
	Menu_AddItem(&s_rt_menu, (void *)&s_rt_opt_action);

	RTMenu_Show();
	/* the items on the left, the view to their right left clear to judge */
	s_rt_menu.layout = Menu_LayoutLeft;
	Menu_Layout(&s_rt_menu);
}

/* how many of Enhanced's four effects are on by their own switches; none where nothing can trace them (TASK385). own:
   the player's own switches, which a server's value may be in the place of, else what is in force */
static int
PresentationEffects(qboolean own)
{
	const int avail = (Cvar_VariableValue("r_rt_available") != 0);
	int on = 0;

	for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
	{
		const char *sw = VidRules_RTControl(k)->cvar;

		on += VidRules_RTEffectWanted(own ? Cvar_PlayersNumber(sw) : Cvar_VariableValue(sw), avail);
	}
	return on;
}

/* the mode that is drawn: Stock with all four on is Enhanced */
static int
PresentationShown(void)
{
	const int mode = VidRules_PresentationIndex(Cvar_VariableValue(VidRules_Presentation()->cvar));

	return (mode == VIDPRES_STOCK && PresentationEffects(false) == VIDTUNE_ACCUM_ROWS) ? VIDPRES_ENHANCED : mode;
}

/* the presentation's status bar: the rule of the mode the list shows, or that it waits for the page to be left */
static void
PresentationRule(void)
{
	const int avail = (Cvar_VariableValue("r_rt_available") != 0);
	const vidrule_t item = VidRules_PresentationMode(-1, s_built_renderer, avail, MetalModeMask());

	RTSetRule(&s_pres_list.generic, item);
	if (item.enabled)
	{
		const vidrule_t mode = VidRules_PresentationMode(s_pres_list.curvalue, s_built_renderer, avail,
				MetalModeMask());

		s_pres_list.generic.statusbar = (mode.enabled &&
			Differs(Cvar_VariableValue(VidRules_Presentation()->cvar), LeaveRow("r_presentation")->running.value)) ?
			item.text : (s_pres_list.curvalue == VIDPRES_STOCK && PresentationEffects(false)) ?
			((GfxChosen() >= 0 && (s_gfx_own & 1u)) ? "stock light; effects off on leaving" :	/* GfxLeave */
			"stock light; effects by their switches") : mode.text;
	}
}

/* a mode that does not apply is shown, never written: r_presentation is then the one the page opened with, and the
   switches are as the step before left them. A preset writes Enhanced as r_presentation 0 with the four switches on, the
   same picture: that is Enhanced already, and Stock turns the four off. Where the player's own are not all on they stay
   as the player has them, also when a server turned the four on */
static void
PresentationChanged(void *unused)
{
	const char *cvar = VidRules_Presentation()->cvar;
	const vidrule_t mode = VidRules_PresentationMode(s_pres_list.curvalue, s_built_renderer,
			Cvar_VariableValue("r_rt_available") != 0, MetalModeMask());

	if (mode.enabled)
	{
		const qboolean all = (PresentationEffects(false) == VIDTUNE_ACCUM_ROWS);
		const qboolean own = (PresentationEffects(true) == VIDTUNE_ACCUM_ROWS);

		/* but for a preset that waits, which would write the four */
		if (s_pres_list.curvalue != VIDPRES_ENHANCED || PresentationShown() != VIDPRES_ENHANCED || GfxChosen() >= 0)
		{
			ItemWrite(&s_pres_list.generic, cvar, s_pres_list.curvalue);
		}
		for (int k = 0; k < VIDTUNE_ACCUM_ROWS && all && s_pres_list.curvalue == VIDPRES_STOCK; k++)
		{
			const char *sw = VidRules_RTControl(k)->cvar;

			if (own)
			{
				ItemWrite(&s_pres_list.generic, sw, 0);
			}
			else
			{
				Cvar_SetValueByPlayer(sw, Cvar_PlayersNumber(sw));
			}
		}
		PagesRefresh();
	}
	else
	{
		const int shown = s_pres_list.curvalue;

		PutBack(cvar, LeaveRow(cvar)->opened, LeaveRow(cvar)->took);
		LeaveMark(&s_pres_list.generic, cvar, false);
		PagesRefresh();   /* a preset may be in force again */
		s_pres_list.curvalue = shown;
	}
	PresentationRule();
}

static void
PresentationInit(int y)
{
	const vidrt_control_t *p = VidRules_Presentation();
	const int avail = (Cvar_VariableValue("r_rt_available") != 0);

	Cvar_Get(p->cvar, p->def, p->flags);   /* saved with the configuration, as the renderer registers it */

	for (int m = 0; m < VIDPRES_COUNT; m++)
	{
		const vidrule_t r = VidRules_PresentationMode(m, s_built_renderer, avail, MetalModeMask());

		/* every mode shown; one that does not apply is marked, its reason is the help line */
		if (r.enabled || VidRules_Renderer(s_built_renderer) != VIDREF_METAL)
		{
			snprintf(s_pres_text[m], sizeof(s_pres_text[m]), "%s", p->choices[m]);
		}
		else
		{
			snprintf(s_pres_text[m], sizeof(s_pres_text[m]), "%s (n/a)", p->choices[m]);
		}
		s_pres_names[m] = s_pres_text[m];
	}
	s_pres_names[VIDPRES_COUNT] = NULL;

	memset(&s_pres_list, 0, sizeof(s_pres_list));
	s_pres_list.generic.type = MTYPE_SPINCONTROL;
	s_pres_list.generic.name = p->label;
	s_pres_list.generic.x = 0;
	s_pres_list.generic.y = y;
	s_pres_list.generic.callback = PresentationChanged;
	s_pres_list.itemnames = s_pres_names;
	s_pres_list.curvalue = PresentationShown();
	PresentationRule();
}

/*
 * The performance display (TASK334, vidrules.h): live, never at apply.
 * Every value is shown; the Metal HUD off ref_metal is marked,
 * with the reason in the status bar, and choosing it writes nothing.
 */
static menulist_s s_perf_list;
static char s_perf_text[VIDPERF_COUNT][48];
static const char *s_perf_names[VIDPERF_COUNT + 1];

static void
PerfDisplayChanged(void *unused)
{
	const perfmode_t r = PerfDisplay_Mode(s_perf_list.curvalue, s_built_renderer);
	float showfps, hud;

	s_perf_list.generic.statusbar = r.text;
	if (r.enabled)
	{
		PerfDisplay_Values(s_perf_list.curvalue, &showfps, &hud);
		Cvar_SetValueByPlayer("cl_showfps", showfps);
		Cvar_SetValueByPlayer("metal_hud", hud);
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
	s_perf_list.generic.statusbar = PerfDisplay_Mode(s_perf_list.curvalue, s_built_renderer).text;
}

static void
OpenRTOptions(void *unused)
{
	GfxForPage();
	RTMenu_Init();
	s_rt_menu.draw = RowsDraw;
	s_rt_menu.key = Default_MenuKey;
	s_rt_menu.close = LeavePage;	/* its switches are the preset's too */

	M_PushMenu(&s_rt_menu);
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
static menuaction_s s_gfx_action;
static const char *s_gfx_names[VIDGFX_CUSTOM + 2];
static int s_gfx_opened;   /* what the cvars matched when the page was built */
static int s_gfx_look;     /* and the look of it that they hold (VidRules_GfxLook), -1 for Custom */

static menuframework_s s_gfx_menu;
static menuaction_s s_gfx_restore;	/* "go back to" */
static int s_gfx_back;	/* what: a preset, VIDGFX_CUSTOM for the player's own settings, -1 for nothing */
static menuaction_s s_gfx_fit;
static menuaction_s s_gfx_speed;
static int s_gfx_speed_armed;
static qboolean s_gfx_speed_ended;	/* the page was opened by the end of a measurement */
static int s_gfx_fit_armed;

/* "Textures and models" (below, OpenTextures) */
menuframework_s s_tex_menu;
static menulist_s s_tex_switch;	/* its door: "fine textures..." on the page of the presets' actions, until Video has it */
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

/* the speed of the GPU, the M6's being 1: as measured on this device, else by its family and name, as the renderer
   says (r_gpu) */
static float
GfxSpeed(void)
{
	const float measured = GfxMeasured();

	return (measured > 0) ? measured : VidRules_GfxSpeed(Cvar_VariableString("r_gpu"));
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
   VIDGFX_REF_H. A frame of more pixels than that counts whoever set its size: the look is only the lighter for it */
static int
GfxLookFor(int p)
{
	const qboolean fits = GfxSizeKnown() ||
		(double)viddef.width * viddef.height > (double)VIDGFX_REF_W * VIDGFX_REF_H;

	return VidRules_GfxFit(p, GfxSpeed(), fits ? viddef.width : 0, fits ? viddef.height : 0, GfxAvailable(),
		MetalModeMask());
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
		vals[i] = Cvar_VariableString(VidRules_GfxRow(i)->cvar);
	}
}

/* what r_hdr has to be for preset p with that look, where the player applied the preset applied last, with HDR on or not */
static int
GfxHdrFor(int p, int applied, int hdr, int look)
{
	return (applied >= 0 && p != applied) ? 0 : VidRules_GfxHdr(p, hdr, GfxDisplayHdr(look));
}

/* the preset the cvars hold now, VIDGFX_CUSTOM for none, and its look: the one the player applied last, with the look
   chosen then, whatever the size is now; else one whose look for this size they hold. Another preset than that one is it
   only with HDR off: what the player set by hand does not turn it into Quality (FIX534) */
static int
GfxInForce(int *look)
{
	const char *vals[VIDGFX_ROWS];
	int hdr;
	const int applied = VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), look, &hdr);

	GfxValues(vals);
	if (*look >= 0 && VidRules_GfxHolds(vals, *look, GfxAvailable(), MetalModeMask(),
		GfxHdrFor(applied, applied, hdr, *look)))
	{
		return applied;
	}
	for (int n = (applied < 0) ? 0 : -1; n < VIDGFX_COUNT; n++)
	{
		const int p = (n < 0) ? applied : n;

		*look = GfxLookFor(p);
		if (VidRules_GfxHolds(vals, *look, GfxAvailable(), MetalModeMask(), GfxHdrFor(p, applied, hdr, *look)))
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

/* which values are the preset's: VidRules_GfxMark of each row, for the preset in force, else for the one that was changed
   by hand, which is returned with them; without either all are 0, and -1 is returned */
static int
GfxMarks(int marks[VIDGFX_ROWS])
{
	const char *vals[VIDGFX_ROWS];
	int look, was, hdr, p = GfxInForce(&look);
	const int applied = VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), &was, &hdr);

	if (p == VIDGFX_CUSTOM)
	{
		p = GfxByHand(&look);
	}
	GfxValues(vals);
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		marks[i] = (p < 0) ? 0 : VidRules_GfxMark(vals, look, i, GfxAvailable(), MetalModeMask(),
			GfxHdrFor(p, applied, hdr, look));
	}
	return p;
}

/* Quality, with that look, would turn HDR on now, and it is off */
static qboolean
GfxHdrWaits(int p, int look)
{
	return p == VIDGFX_QUALITY && GfxDisplayHdr(look) && Cvar_VariableValue("r_hdr") != 1.0f;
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

static qboolean
GfxSame(const char *have, const char *v)
{
	return have[0] && fabs(atof(have) - atof(v)) < 1e-4;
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

		if (v && !(own & (1u << i)) && GfxNeeds(r, GfxSame(Cvar_VariableString(r->cvar), v)))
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
		const qboolean ends = CL_UpscaleRunning() && GfxRestarts(p, GfxLookChosen(p), s_gfx_own);

		if (twin < 0 || !GfxAvailable() || (mask && !(mask & VIDMFX_TEMPORAL)))
		{
			snprintf(text, sizeof(text), "%s; on leaving",
				VidRules_GfxPreset(p, s_built_renderer, GfxAvailable(), mask).text);
			if (ends)
			{
				snprintf(text, sizeof(text), "%d fps; leaving ends the run", target);
			}
		}
		else
		{
			snprintf(text, sizeof(text), hdr ? "%d fps, %s+HDR; %s" : "%d fps, as %s; %s", target, VidRules_GfxName(twin),
				ends ? "ends the run" : "on leaving");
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

static void
GfxRule(void)
{
	const vidrule_t item = VidRules_GfxPreset(-1, s_built_renderer, GfxAvailable(), MetalModeMask());

	RTSetRule(&s_gfx_list.generic, item);
	/* the page behind it has the door to the textures, which need no Metal; the rest is greyed there (GfxMenu_Rules) */
	s_gfx_action.generic.statusbar = "texture files; the rest needs Metal";
	if (item.enabled)
	{
		static char text[48];
		const char *note = GfxNote(s_gfx_list.curvalue);

		if (GfxChosen() < 0 && s_gfx_list.curvalue == s_gfx_opened && GfxStale())
		{
			snprintf(text, sizeof(text), "aims at %d fps; pick it again to fit", VidRules_GfxTarget(s_gfx_opened));
			note = text;
		}
		s_gfx_list.generic.statusbar = note;
		s_gfx_action.generic.statusbar = "go back, measure, fit, fine textures";
	}
}

static void
GfxChanged(void *unused)
{
	s_gfx_own = 0;   /* the preset is the newer choice */
	s_gfx_moved = 1;
	GfxRule();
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
		   the place of is, which the preset would write over (TASK385); "", left out, where there is none */
		const char *c = VidRules_GfxRow(i)->cvar;

		vals[i] = Cvar_ServerWrote(c) ? Cvar_ServerReplaced(c) : Cvar_VariableString(c);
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

/* the text have is what v chose: the number, and for r_md5 and r_retexturing any that is on too, as VidRules_GfxMark says */
static qboolean
GfxMeans(const vidgfx_row_t *r, const char *have, const char *v)
{
	return GfxSame(have, v) || (have[0] && r->value && r->restart && (atof(have) != 0) == (atof(v) != 0));
}

/* writes value v, the preset's or the player's own, to row i's cvar when it differs, or when a server wrote the
   one there: it is the player's choice now, and saved (FIX426). With again set, v was chosen before: only where what it
   means (GfxMeans) is there, and the number was there before the server wrote it, for else the player had left it
   (FIX444). True when the renderer needs a restart for v (GfxNeeds). */
static qboolean
GfxWrite(int i, const char *v, qboolean again)
{
	const vidgfx_row_t *r = VidRules_GfxRow(i);
	const char *have;
	qboolean same, restart;

	if (!r || !v)
	{
		return false;
	}
	have = Cvar_VariableString(r->cvar);
	same = again ? GfxMeans(r, have, v) : GfxSame(have, v);
	if (again && !same)
	{
		return false;
	}
	restart = GfxNeeds(r, same);
	if (!same || (Cvar_ServerWrote(r->cvar) && (!again || GfxSame(Cvar_ServerReplaced(r->cvar), v))))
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

		if (v && VidRules_GfxRow(i)->effect && (s_gfx_own & 1u) && s_pres_list.curvalue == VIDPRES_STOCK)
		{
			v = "0";	/* the player moved "presentation", the first row, to Stock after the preset */
		}
		if (first)
		{
			Q_strlcpy(s_gfx_try.old[i].value, Cvar_VariableString(cvar), sizeof(s_gfx_try.old[i].value));
			s_gfx_try.old[i].servers = Cvar_ServerWrote(cvar);
			s_gfx_try.old[i].own = Cvar_OwnUnder(cvar);
			s_gfx_try.want[i][0] = '\0';
		}
		if (s_gfx_own & (1u << i))
		{
			s_gfx_try.want[i][0] = '\0';	/* the player's: it is not written, and does not go back */
			continue;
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
			LeaveRow(cvar)->set = Cvar_VariableValue(cvar);	/* the pages', no line's */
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
		if (GfxLeave() > 1)
		{
			LeaveRestart();
		}
		PagesRefresh();
	}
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

		if (s_gfx_try.want[i][0] && (Cvar_ServerWrote(cvar) || !strcmp(Cvar_VariableString(cvar), s_gfx_try.want[i])))
		{
			Cvar_PutBackWhole(cvar, s_gfx_try.old[i].value, s_gfx_try.old[i].servers, &s_gfx_try.old[i].own);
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

/* "apply" with no preset chosen, or the page left where no "apply" is (LeavePage): when the one that was in force
   (s_gfx_found) is the one the player applied last, the values of it that a server wrote again over the same number, in
   any spelling, or as another number that is on (GfxMeans), are the player's (FIX444) */
static qboolean
GfxReclaim(void)
{
	qboolean restart = false;
	char pres[VIDGFX_VALUELEN];
	int look, hdr;

	if ((s_gfx_list.generic.flags & QMF_GRAYED) ||
		VidRules_GfxApplied(Cvar_VariableString(VIDGFX_SAVED_CVAR), &look, &hdr) != s_gfx_found)
	{
		return false;
	}
	look = (look < 0) ? GfxLookFor(s_gfx_found) : look;	/* an older build's save has none */
	Q_strlcpy(pres, Cvar_VariableString("r_presentation"), sizeof(pres));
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
	s_gfx_moved = 0;

	memset(&s_gfx_list, 0, sizeof(s_gfx_list));
	s_gfx_list.generic.type = MTYPE_SPINCONTROL;
	s_gfx_list.generic.name = "graphics preset";
	s_gfx_list.generic.x = 0;
	s_gfx_list.generic.y = y;
	s_gfx_list.generic.callback = GfxChanged;
	s_gfx_list.itemnames = s_gfx_names;
	s_gfx_list.curvalue = s_gfx_opened;

	memset(&s_gfx_action, 0, sizeof(s_gfx_action));
	s_gfx_action.generic.type = MTYPE_ACTION;
	s_gfx_action.generic.name = "preset actions...";
	s_gfx_action.generic.x = 0;
	s_gfx_action.generic.y = y + 10;
	GfxRule();
}

/* "go back to": the preset that was changed by hand, else the player's own settings of before the first preset; neither
   where no preset can be chosen, with the reason of that item */
static void
GfxBackRule(void)
{
	const vidrule_t item = VidRules_GfxPreset(-1, s_built_renderer, GfxAvailable(), MetalModeMask());
	const char *saved = Cvar_VariableString(VIDGFX_SAVED_CVAR);
	int look;
	const int p = item.enabled ? GfxByHand(&look) : -1;

	/* a line, a server's too, may change what the row does: a finger that was down before does neither */
	M_SetArmed(&s_gfx_back, (p >= 0) ? p : (item.enabled && saved[0]) ? VIDGFX_CUSTOM : -1);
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
	RTSetRule(&s_gfx_restore.generic, !saved[0] ? (vidrule_t){ 0, "no preset was chosen yet" } :
		(!strncmp(saved, VIDGFX_WORD, strlen(VIDGFX_WORD)) && !strchr(saved, ' ')) ?
		(vidrule_t){ 1, "none of yours kept: empties the save" } :
		(vidrule_t){ 1, "brings back your values from before" });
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

static void
GfxMenu_Rules(void)
{
	const int mask = MetalModeMask();
	const vidrule_t item = VidRules_GfxPreset(-1, s_built_renderer, GfxAvailable(), mask);
	int look;

	GfxBackRule();
	if (!item.enabled)
	{
		RTSetRule(&s_gfx_fit.generic, item);
		RTSetRule(&s_gfx_speed.generic, item);
		return;
	}
	if (!(mask & (VIDMFX_SPATIAL | VIDMFX_TEMPORAL)))
	{
		RTSetRule(&s_gfx_fit.generic, (vidrule_t){ 0, "no MetalFX scaler on this device" });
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
		RTSetRule(&s_gfx_fit.generic, s_gfx_fit_armed ? (vidrule_t){ 1, VIDOPT_ARMED } :
			(vidrule_t){ 1, "times the view sizes; keep or not" });
	}
	{
		static char text[48];
		const char *why = Optimize_SpeedRefusal();
		const float measured = GfxMeasured();

		if (why)
		{
			snprintf(text, sizeof(text), "%s", why);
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
			snprintf(text, sizeof(text), "speed %s; 15 s demo, %s", GfxGuess() ? "guessed" : "of an M6", GFX_STOPS);
		}
		RTSetRule(&s_gfx_speed.generic, (vidrule_t){ !why, text });
	}
}

/* item is an action that restarts the renderer now: each of Video's opens a page on the preset that waits, or applies it,
   but "reset to default", which drops it; and "go back to" writes at once */
static qboolean
GfxActs(const menucommon_s *item)
{
	char saved[GFX_SAVELEN], v[VIDGFX_VALUELEN];

	if (item != &s_gfx_restore.generic)
	{
		return item->type == MTYPE_ACTION && item->parent == &s_video_menu && item != &s_defaults_action.generic &&
			GfxChosen() >= 0 && GfxRestarts(GfxChosen(), GfxLookChosen(GfxChosen()), s_gfx_own);
	}
	if (s_gfx_back >= 0 && s_gfx_back != VIDGFX_CUSTOM)
	{
		return GfxRestarts(s_gfx_back, GfxLookFor(s_gfx_back), 0);
	}
	Q_strlcpy(saved, Cvar_VariableString(VIDGFX_SAVED_CVAR), sizeof(saved));
	for (int i = 0; s_gfx_back >= 0 && i < VidRules_GfxNum(); i++)
	{
		const vidgfx_row_t *r = VidRules_GfxRow(i);

		if (VidRules_GfxSavedValue(saved, i, v, sizeof(v)) && GfxNeeds(r, GfxSame(Cvar_VariableString(r->cvar), v)))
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
		GfxMenu_Rules();
		return;
	}
	/* only the table's cvars, only numbers: a server cannot set the text (cvar_playeronly), a player can type any */
	Q_strlcpy(saved, Cvar_VariableString(VIDGFX_SAVED_CVAR), sizeof(saved));
	for (int i = 0; i < VidRules_GfxNum(); i++)
	{
		if (VidRules_GfxSavedValue(saved, i, v, sizeof(v)) && GfxWrite(i, v, false))
		{
			restart = true;
		}
	}
	Cvar_Set(VIDGFX_SAVED_CVAR, "");
	if (restart)
	{
		LeaveRestart();
	}
	M_ForceMenuOff();
}

/* the optimizer on the view's size alone, within the preset in force; its result screen keeps it or not */
static void
GfxFit(void *unused)
{
	char line[160];

	if (s_gfx_fit.generic.flags & QMF_GRAYED)
	{
		return;
	}
	if (!s_gfx_fit_armed)
	{
		M_SetArmed(&s_gfx_fit_armed, 1);
		GfxMenu_Rules();
		return;
	}
	M_SetArmed(&s_gfx_fit_armed, 0);
	/* the line after the run sets the player's rank again, which changes nothing any more: the run leaves it alone
	   (Optimize_FitFromMenu, TASK379). A quote or a control byte is dropped so the value stays one quoted argument. A
	   rank a server wrote is not written back as the player's (FIX158). */
	if (Cvar_ServerWrote("optimize_rank"))
	{
		Q_strlcpy(line, "optimize run fitted\n", sizeof(line));
	}
	else
	{
		const char *old = Cvar_VariableString("optimize_rank");
		size_t n = (size_t)snprintf(line, sizeof(line), "optimize run fitted\nset optimize_rank \"");

		for (; *old && n < sizeof(line) - 3; old++)
		{
			if (*old != '"' && (unsigned char)*old >= ' ')
			{
				line[n++] = *old;
			}
		}
		Q_strlcpy(line + n, "\"\n", sizeof(line) - n);
	}
	Optimize_FitFromMenu();
	RunLine(line);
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
		M_SetArmed(&s_gfx_speed_armed, 1);
		GfxMenu_Rules();
		return;
	}
	M_SetArmed(&s_gfx_speed_armed, 0);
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

	if (l->item && Differs(Cvar_VariableValue(cvar), l->running.value))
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
	vidrule_t rule;

	s_tex_switch.generic.statusbar = TexturesLine("r_retexturing", s_tex_copies,
		(platform == VIDPLAT_IOS) ? "no copies yet: tap name to make them" :
		(platform == VIDPLAT_VISIONOS) ? "no copies yet: pinch name to make them" :
		"no copies yet: open this to make them", "sharper copies of the textures");
	rule.enabled = VidRules_Renderer(s_built_renderer) == VIDREF_METAL;
	rule.text = !rule.enabled ? "Metal renderer only" : TexturesLine("r_md5", s_tex_models,
		"no models yet: import them below", "the monsters of the re-release");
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
	GfxMenu_Rules();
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
	const char *filter = Cvar_VariableString("gl_texturemode");
	float aniso;

	/* there with every renderer, as the renderers and the cinematics register them */
	Cvar_Get("r_retexturing", "1", CVAR_ARCHIVE);
	Cvar_Get("r_anisotropic", "0", CVAR_ARCHIVE);

	TexturesList(&s_tex_switch, "fine textures...", onoff_names, TexturesChanged);
	s_tex_switch.generic.open = OpenTextures;
	s_tex_switch.curvalue = (Cvar_VariableValue("r_retexturing") != 0);

	TexturesList(&s_tex_models_list, "fine models", metal ? onoff_names : na_names, TexturesChanged);
	s_tex_models_list.curvalue = metal && (Cvar_VariableValue("r_md5") != 0);

	TexturesList(&s_filter_list, "texture filter", metal ? filter_names : na_names, ApplyFilter);
	s_filter_list.generic.y = 10;
	s_filter_list.curvalue = 0;
	while (metal && s_filter_list.curvalue < gl_filter_list_len &&
		Q_stricmp(filter, gl_filter_list[s_filter_list.curvalue]))
	{
		s_filter_list.curvalue++;
	}

	aniso = Cvar_VariableValue("r_anisotropic");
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
	GfxMenu_Rules();
	/* a run takes none away, and nothing but one makes them while the page is open */
	s_tex_look = !s_tex_copies && s_tex_lines != CL_UpscaleLast(NULL, 0);
}

static void
OpenTextures(void *unused)
{
	int y;

	/* a run that is under way goes on: what waits then does so until the door's page is left */
	if (!CL_UpscaleRunning())
	{
		M_TexturesApply();
	}
	s_tex_models = FS_FileExists("models/monsters/soldier/md5/tris.md5mesh");

	memset(&s_tex_menu, 0, sizeof(s_tex_menu));
	s_tex_menu.title = "Textures and models";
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

static void
GfxMenu_Init(void)
{
	int y = 0;

	memset(&s_gfx_menu, 0, sizeof(s_gfx_menu));
	s_gfx_menu.title = "Preset actions";
	M_SetArmed(&s_gfx_fit_armed, 0);
	M_SetArmed(&s_gfx_speed_armed, 0);
	s_gfx_speed_ended = false;

	GfxAction(&s_gfx_restore, "go back to", (y += 10), GfxRestore);
	s_gfx_restore.generic.ownerdraw = GfxBackDraw;
	GfxAction(&s_gfx_fit, "fit to this Mac", (y += 10), GfxFit);
	GfxAction(&s_gfx_speed, "measure speed", (y += 10), GfxMeasure);
	TexturesLook();
	TexturesItems();
	s_tex_switch.generic.y = (y += 20);

	Menu_AddItem(&s_gfx_menu, (void *)&s_gfx_restore);
	Menu_AddItem(&s_gfx_menu, (void *)&s_gfx_fit);
	Menu_AddItem(&s_gfx_menu, (void *)&s_gfx_speed);
	Menu_AddItem(&s_gfx_menu, (void *)&s_tex_switch);

	GfxMenu_Rules();
	s_gfx_menu.layout = Menu_LayoutColumns;
	Menu_Layout(&s_gfx_menu);
}

static void
GfxDraw(menuframework_s *m)
{
	/* and once a run that was on at the last look, before its first file, is over */
	if (s_tex_look || (!s_tex_copies && s_tex_lines < 0 && !CL_UpscaleRunning()))
	{
		TexturesLook();
	}
	TexturesRules();
	/* the cursor off "fit" takes the warning back, as on the optimizer's page: a tap comes back to it from
	   anywhere, with no warning on the screen */
	if (s_gfx_fit_armed && Menu_ItemAtCursor(m) != (void *)&s_gfx_fit)
	{
		M_SetArmed(&s_gfx_fit_armed, 0);
		GfxMenu_Rules();
	}
	if (s_gfx_speed_armed && Menu_ItemAtCursor(m) != (void *)&s_gfx_speed)
	{
		M_SetArmed(&s_gfx_speed_armed, 0);
		GfxMenu_Rules();
	}
	GfxBackRule();	/* the console, or a server, may have changed a value: the row does what it says */
	RowsDraw(m);
}

static void
OpenGfxActions(void *unused)
{
	GfxForPage();
	GfxMenu_Init();
	s_gfx_menu.draw = GfxDraw;
	s_gfx_menu.key = Default_MenuKey;
	s_gfx_menu.close = LeavePage;

	M_PushMenu(&s_gfx_menu);
}

/* the end of a measurement that the page started: the page again, over the video page, on the item, whose line says how
   it ended */
void
M_Menu_GfxSpeed_f(void)
{
	M_Menu_Video_f();
	if (M_GetActiveMenu() != &s_video_menu || (s_gfx_list.generic.flags & QMF_GRAYED))
	{
		return;
	}
	OpenGfxActions(NULL);
	for (int i = 0; i < s_gfx_menu.nitems; i++)
	{
		if (s_gfx_menu.items[i] == (void *)&s_gfx_speed)
		{
			s_gfx_menu.cursor = i;
		}
	}
	s_gfx_speed_ended = true;
	GfxMenu_Rules();
}

static void
VideoMenu_Init(void)
{
	/* 34: at the smallest virtual height, 240, up to 19 rows (190 units; a Mac has 14) are then clear of the
	   banner above (the first row at 42 or below) and of the status bar below (the last above 232) */
	int y = 34;
	int sy = 20;	/* the renderer page's own rows */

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

	s_video_menu.layout = Menu_LayoutColumns;
	s_video_menu.nitems = 0;
	s_video_menu.banner = "m_banner_video";

	/* the graphics preset (TASK354) first, its actions' page after it */
	GfxInit(y);
	s_gfx_action.generic.callback = OpenGfxActions;
	y += 10;

	/* the screen's own items: built on every platform, since "apply" compares what they hold, and on the page where
	   the platform has them */
	s_mode_list.generic.type = MTYPE_SPINCONTROL;
	s_mode_list.generic.statusbar = VidRules_AppliesText("r_mode", s_built_renderer);
	s_mode_list.generic.name = "video mode";
	s_mode_list.generic.x = 0;
	s_mode_list.generic.y = (y += VidRules_Row(PLATITEM_SCREEN, 10));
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

	s_brightness_slider.generic.type = MTYPE_SLIDER;
	s_brightness_slider.generic.name = "brightness";
	s_brightness_slider.generic.x = 0;
	s_brightness_slider.generic.y = (y += 10);
	s_brightness_slider.generic.callback = SliderChanged;
	s_brightness_slider.generic.statusbar = VidRules_AppliesText("vid_gamma", s_built_renderer);
	s_brightness_slider.cvar = "vid_gamma";
	s_brightness_slider.minvalue = 0.1f;
	s_brightness_slider.maxvalue = 2.0f;

	s_fov_slider.generic.type = MTYPE_SLIDER;
	s_fov_slider.generic.name = "field of view";
	s_fov_slider.generic.x = 0;
	s_fov_slider.generic.y = (y += 10);
	s_fov_slider.cvar = "fov";
	s_fov_slider.minvalue = 60;
	s_fov_slider.maxvalue = 120;
	s_fov_slider.slidestep = 1;
	s_fov_slider.printformat = "%.0f";
	s_fov_slider.generic.statusbar = VidRules_AppliesText("fov", s_built_renderer);

	/* The sliders and lists of the renderer. Each is here with every
	   renderer; where it does not apply it is greyed with its reason
	   and sets no cvar. */
	{
		const char *rname = s_built_renderer;
		const vidref_t ref = VidRules_Renderer(rname);

		s_intensity_slider.generic.type = MTYPE_SLIDER;
		s_intensity_slider.generic.name = "color intensity";
		s_intensity_slider.generic.x = 0;
		s_intensity_slider.generic.y = (sy += 10);
		s_intensity_slider.generic.callback = SliderChanged;
		s_intensity_slider.cvar = (char *)VidRules_Cvar(VIDITEM_INTENSITY, rname);
		s_intensity_slider.minvalue = 0.1f;
		s_intensity_slider.maxvalue = 5.0f;
		s_intensity_slider.slidestep = 0;
		s_intensity_slider.printformat = NULL;

		s_overbrightbits_slider.generic.type = MTYPE_SLIDER;
		s_overbrightbits_slider.generic.name = "overbrights";
		s_overbrightbits_slider.generic.x = 0;
		s_overbrightbits_slider.generic.y = (sy += 10);
		s_overbrightbits_slider.cvar = (char *)VidRules_Cvar(VIDITEM_OVERBRIGHT, rname);
		s_overbrightbits_slider.minvalue = 0.1f;
		s_overbrightbits_slider.maxvalue = 5.0f;
		s_overbrightbits_slider.slidestep = 0;
		s_overbrightbits_slider.printformat = NULL;

		if (ref == VIDREF_METAL)
		{
			s_intensity_slider.minvalue = 1.0f;
			s_intensity_slider.maxvalue = 10.0f;

			s_overbrightbits_slider.minvalue = 0;
			s_overbrightbits_slider.maxvalue = 2;
			s_overbrightbits_slider.slidestep = 1;
			s_overbrightbits_slider.printformat = "%.0f";
		}

		s_minlight_slider.generic.type = MTYPE_SLIDER;
		s_minlight_slider.generic.name = "min. light level";
		s_minlight_slider.generic.x = 0;
		s_minlight_slider.generic.y = (sy += 10);
		s_minlight_slider.generic.callback = SliderChanged;
		s_minlight_slider.cvar = (char *)VidRules_Cvar(VIDITEM_MINLIGHT, rname);
		s_minlight_slider.minvalue = 0;
		s_minlight_slider.maxvalue = 32;
		s_minlight_slider.slidestep = 4;
		s_minlight_slider.printformat = "%.0f";

		/* color light: metal */
		s_colorlight_list.generic.type = MTYPE_SPINCONTROL;
		s_colorlight_list.generic.callback = ListChanged;
		s_colorlight_list.generic.localdata[0] = VIDITEM_COLORLIGHT;
		s_colorlight_list.generic.name = "color light";
		s_colorlight_list.generic.x = 0;
		s_colorlight_list.generic.y = (sy += 10);
		s_colorlight_list.itemnames = yesno_names;
		s_colorlight_list.curvalue = VidRules_Cvar(VIDITEM_COLORLIGHT, rname) &&
			(Cvar_Get("gl3_colorlight", "1", CVAR_ARCHIVE)->value != 0);

		SetRule(&s_intensity_slider.generic, VIDITEM_INTENSITY, 0);
		SetRule(&s_overbrightbits_slider.generic, VIDITEM_OVERBRIGHT, 0);
		SetRule(&s_minlight_slider.generic, VIDITEM_MINLIGHT, 0);
		SetRule(&s_colorlight_list.generic, VIDITEM_COLORLIGHT, 0);

		/* A greyed list shows that it has no value here. */
		static const char *na_names[] = { "n/a", NULL };
		if (s_colorlight_list.generic.flags & QMF_GRAYED)
		{
			s_colorlight_list.itemnames = na_names;
			s_colorlight_list.curvalue = 0;
		}
	}

	s_uiscale_list.generic.type = MTYPE_SPINCONTROL;
	s_uiscale_list.generic.callback = UiScaleChanged;
	s_uiscale_list.generic.statusbar = VidRules_AppliesText("r_hudscale", s_built_renderer);
	s_uiscale_list.generic.name = "ui scale";
	s_uiscale_list.generic.x = 0;
	s_uiscale_list.generic.y = (y += 10);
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

	s_vsync_list.generic.type = MTYPE_SPINCONTROL;
	s_vsync_list.generic.callback = VsyncChanged;
	s_vsync_list.generic.statusbar = VidRules_AppliesText("r_vsync", s_built_renderer);
	s_vsync_list.generic.name = "vertical sync";
	s_vsync_list.generic.x = 0;
	s_vsync_list.generic.y = (y += VidRules_Row(PLATITEM_SCREEN, 10));
	s_vsync_list.itemnames = yesno_names;
	s_vsync_list.curvalue = (r_vsync->value != 0);

	/* The Metal options. The scaler applies from the next frame; a mode
	   the GPU lacks is marked and cannot be chosen. */
	{
		const int mask = MetalModeMask();
		float v = Cvar_VariableValue("r_metalfx");
		static char scaler_text[4][40];
		static const char *scaler_names[5];
		static const char *hits_names[] = { "screen space", "world space", NULL };
		static const char *na_names[] = { "n/a", NULL };
		/* read without creating it: the ray-tracing code owns it */
		const float dn = Cvar_VariableValue("r_rt_denoiser");
		const float hits = Cvar_VariableValue("r_rt_water_hits");
		const int water = VidRules_WaterOn(Cvar_VariableValue("r_rt_water"));

		/* the platform's: a saved one that it lacks shows the one that runs in its place */
		const int scalers = VidRules_Has(PLATITEM_TEMPORAL) ? 4 : 2;

		for (int i = 0; i < scalers; i++)
		{
			if (VidRules_ScalerModeAvailable(mask, i))
			{
				scaler_names[i] = VidRules_ScalerName(i);
			}
			else
			{
				Com_sprintf(scaler_text[i], sizeof(scaler_text[i]), "%s (n/a)", VidRules_ScalerName(i));
				scaler_names[i] = scaler_text[i];
			}
		}
		scaler_names[scalers] = NULL;

		s_mfx_scaler_list.generic.type = MTYPE_SPINCONTROL;
		s_mfx_scaler_list.generic.name = "MetalFX scaler";
		s_mfx_scaler_list.generic.x = 0;
		s_mfx_scaler_list.generic.y = (sy += 20);
		s_mfx_scaler_list.generic.callback = MetalScalerChanged;
		s_mfx_scaler_list.itemnames = scaler_names;
		s_mfx_scaler_list.curvalue = ListedValue(scaler_names, VidRules_ScalerIndex(v));
		s_mfx_scaler_prev = s_mfx_scaler_list.curvalue;

		s_mfx_scale_list.generic.type = MTYPE_SPINCONTROL;
		s_mfx_scale_list.generic.name = "MetalFX scale";
		s_mfx_scale_list.generic.x = 0;
		s_mfx_scale_list.generic.y = (sy += 10);
		s_mfx_scale_list.generic.callback = MetalScaleChanged;
		s_mfx_scale_list.itemnames = s_scale_na_names;
		s_mfx_scale_list.curvalue = 0;

		s_size_line.generic.type = MTYPE_SEPARATOR;
		s_size_line.generic.y = (sy += 10);
		SizeLine();

		s_mfx_interp_list.generic.type = MTYPE_SPINCONTROL;
		s_mfx_interp_list.generic.callback = ListChanged;
		s_mfx_interp_list.generic.localdata[0] = VIDITEM_MFX_INTERP;
		s_mfx_interp_list.generic.name = "frame generation";
		s_mfx_interp_list.generic.x = 0;
		s_mfx_interp_list.generic.y = (sy += 10);
		s_mfx_interp_list.itemnames = onoff_names;
		s_mfx_interp_list.curvalue = (Cvar_VariableValue("r_metalfx_interp") != 0);

		s_denoiser_list.generic.type = MTYPE_SPINCONTROL;
		s_denoiser_list.generic.callback = ListChanged;
		s_denoiser_list.generic.localdata[0] = VIDITEM_DENOISER;
		s_denoiser_list.generic.name = "denoiser";
		s_denoiser_list.generic.x = 0;
		s_denoiser_list.generic.y = (sy += 10);
		s_denoiser_list.itemnames = (const char **)DenoiserNames();
		s_denoiser_list.curvalue = ListedValue(s_denoiser_list.itemnames, VidRules_DenoiserIndex(dn));

		s_rtw_hits_list.generic.type = MTYPE_SPINCONTROL;
		s_rtw_hits_list.generic.callback = ListChanged;
		s_rtw_hits_list.generic.localdata[0] = VIDITEM_RTW_HITS;
		s_rtw_hits_list.generic.name = "water reflections";
		s_rtw_hits_list.generic.x = 0;
		s_rtw_hits_list.generic.y = (sy += 10);
		s_rtw_hits_list.itemnames = hits_names;
		s_rtw_hits_list.curvalue = VidRules_WaterHitsIndex(hits);

		SetRule(&s_mfx_scaler_list.generic, VIDITEM_MFX_SCALER, s_mfx_scaler_list.curvalue);

		/* a scaler the presentation decides shows the value in use, and the scale item follows it */
		if (MetalFXDecided(NULL) >= 0)
		{
			s_mfx_scaler_list.curvalue = ListedValue(scaler_names, MetalFXDecided(NULL));
			s_mfx_scaler_prev = s_mfx_scaler_list.curvalue;
		}
		ScaleItemUpdate(s_mfx_scaler_list.curvalue);
		SetRule(&s_mfx_interp_list.generic, VIDITEM_MFX_INTERP, s_mfx_scaler_list.curvalue);
		SetRule(&s_denoiser_list.generic, VIDITEM_DENOISER,
				Cvar_VariableValue("r_rt_available") != 0);
		SetRule(&s_rtw_hits_list.generic, VIDITEM_RTW_HITS, water);

		/* A greyed list shows that it has no value here, unless the presentation gives it one. */
		if ((s_mfx_scaler_list.generic.flags & QMF_GRAYED) && (MetalFXDecided(NULL) < 0))
		{
			s_mfx_scaler_list.itemnames = na_names;
			s_mfx_scaler_list.curvalue = 0;
			s_mfx_scaler_prev = 0;
		}
		if (s_mfx_interp_list.generic.flags & QMF_GRAYED)
		{
			s_mfx_interp_list.itemnames = na_names;
			s_mfx_interp_list.curvalue = 0;
		}
		if (s_denoiser_list.generic.flags & QMF_GRAYED)
		{
			s_denoiser_list.itemnames = na_names;
			s_denoiser_list.curvalue = 0;
		}
		if (s_rtw_hits_list.generic.flags & QMF_GRAYED)
		{
			s_rtw_hits_list.itemnames = na_names;
			s_rtw_hits_list.curvalue = 0;
		}
	}

	/* The ray-traced AO's trace size and rays (TASK157): greyed under
	   another renderer and while r_rt_ao is off, read without creating them.
	   FIX270: off as the renderer runs it (VidRules_AOOn: the A/B side and
	   the presentation over the user's value), with the overlay's reason. */
	{
		static const char *ao_scale_names[] = { "full", "1/2", "1/3", NULL };
		static const char *ao_rays_names[] = { "1", "2", NULL };
		static const char *ao_na_names[] = { "n/a", NULL };
		const char *ao_why = NULL;
		const int ao_on = VidRules_AOOn(s_built_renderer, Cvar_VariableValue("r_rt_available") != 0,
				Cvar_VariableValue("r_presentation"), Cvar_VariableString("r_rt_ab"),
				Cvar_VariableValue("r_rt_ao"), &ao_why);

		s_ao_scale_list.generic.type = MTYPE_SPINCONTROL;
		s_ao_scale_list.generic.callback = ListChanged;
		s_ao_scale_list.generic.localdata[0] = VIDITEM_AO_SCALE;
		s_ao_scale_list.generic.name = "AO trace size";
		s_ao_scale_list.generic.x = 0;
		s_ao_scale_list.generic.y = (sy += 10);
		s_ao_scale_list.itemnames = ao_scale_names;
		s_ao_scale_list.curvalue = VidRules_AOScaleIndex(Cvar_VariableValue("r_rt_ao_scale"));

		s_ao_rays_list.generic.type = MTYPE_SPINCONTROL;
		s_ao_rays_list.generic.callback = ListChanged;
		s_ao_rays_list.generic.localdata[0] = VIDITEM_AO_RAYS;
		s_ao_rays_list.generic.name = "AO rays";
		s_ao_rays_list.generic.x = 0;
		s_ao_rays_list.generic.y = (sy += 10);
		s_ao_rays_list.itemnames = ao_rays_names;
		s_ao_rays_list.curvalue = VidRules_AORaysIndex(Cvar_VariableValue("r_rt_ao_rays"));

		SetRule(&s_ao_scale_list.generic, VIDITEM_AO_SCALE, ao_on);
		SetRule(&s_ao_rays_list.generic, VIDITEM_AO_RAYS, ao_on);

		/* an overlay that reads AO off says so, on Metal (elsewhere the renderer's own line stands) */
		if (!ao_on && ao_why && (VidRules_Renderer(s_built_renderer) == VIDREF_METAL))
		{
			s_ao_scale_list.generic.statusbar = ao_why;
			s_ao_rays_list.generic.statusbar = ao_why;
		}

		if (s_ao_scale_list.generic.flags & QMF_GRAYED)
		{
			s_ao_scale_list.itemnames = ao_na_names;
			s_ao_scale_list.curvalue = 0;
		}
		if (s_ao_rays_list.generic.flags & QMF_GRAYED)
		{
			s_ao_rays_list.itemnames = ao_na_names;
			s_ao_rays_list.curvalue = 0;
		}
	}

	/* The Metal layer's colour space (TASK121): greyed under another renderer */
	{
		static const char *cs_names[] = { "untagged", "sRGB", NULL };
		static const char *cs_na_names[] = { "n/a", NULL };

		s_colorspace_list.generic.type = MTYPE_SPINCONTROL;
		s_colorspace_list.generic.callback = ListChanged;
		s_colorspace_list.generic.localdata[0] = VIDITEM_COLORSPACE;
		s_colorspace_list.generic.name = "colour space";
		s_colorspace_list.generic.x = 0;
		s_colorspace_list.generic.y = (sy += 10);
		s_colorspace_list.itemnames = cs_names;
		s_colorspace_list.curvalue = (Cvar_VariableValue("metal_colorspace") == 1.0f);

		SetRule(&s_colorspace_list.generic, VIDITEM_COLORSPACE, 0);

		if (s_colorspace_list.generic.flags & QMF_GRAYED)
		{
			s_colorspace_list.itemnames = cs_na_names;
			s_colorspace_list.curvalue = 0;
		}
	}

	/* HDR (TASK196, HD5): after the colour space, live, greyed with its reason (HdrMenu_Rules) */
	{
		static const char *hdr_names[] = { "off", "on", NULL };

		s_hdr_list.generic.type = MTYPE_SPINCONTROL;
		s_hdr_list.generic.name = "HDR";
		s_hdr_list.generic.x = 0;
		s_hdr_list.generic.y = (sy += 10);
		s_hdr_list.generic.callback = HdrChanged;
		s_hdr_list.itemnames = hdr_names;

		s_hdr_peak_slider.generic.type = MTYPE_SLIDER;
		s_hdr_peak_slider.generic.name = "HDR peak";
		s_hdr_peak_slider.generic.x = 0;
		s_hdr_peak_slider.generic.y = (sy += 10);
		s_hdr_peak_slider.generic.callback = HdrPeakChanged;
		s_hdr_peak_slider.cvar = "r_hdr_peak";
		s_hdr_peak_slider.minvalue = VIDHDR_PEAK_MIN;
		s_hdr_peak_slider.maxvalue = VIDHDR_PEAK_MAX;
		s_hdr_peak_slider.slidestep = VIDHDR_PEAK_STEP;
		s_hdr_peak_slider.printformat = "%.1f";

		HdrMenu_Rules();
	}

	/* The renderer's own settings are a page of their own, with
	   every item in it always shown. */
	s_ropts_action.generic.type = MTYPE_ACTION;
	s_ropts_action.generic.name = "render options...";
	s_ropts_action.generic.x = 0;
	s_ropts_action.generic.y = (y += 10);
	s_ropts_action.generic.callback = OpenRendererOptions;
	s_ropts_action.generic.statusbar = "lighting, MetalFX; greyed: n/a here";

	/* The ray-tracing screen (TASK194): greyed unless the renderer is metal. */
	s_rt_action.generic.type = MTYPE_ACTION;
	s_rt_action.generic.name = "ray tracing...";
	s_rt_action.generic.x = 0;
	s_rt_action.generic.y = (y += 10);
	s_rt_action.generic.callback = OpenRTOptions;
	RTSetRule(&s_rt_action.generic, VidRules_RTEntry(s_built_renderer));

	/* the presentation (TASK183): every mode shown, greyed with its reason */
	PresentationInit(y += 10);

	/* the performance display (TASK334): every value shown, the Metal HUD greyed with its reason off ref_metal */
	PerfDisplayInit(y += 10);

	s_defaults_action.generic.type = MTYPE_ACTION;
	s_defaults_action.generic.name = "reset to default";
	s_defaults_action.generic.x = 0;
	s_defaults_action.generic.y = (y += 10);
	s_defaults_action.generic.callback = ResetDefaults;

	s_apply_action.generic.type = MTYPE_ACTION;
	s_apply_action.generic.name = "apply";
	s_apply_action.generic.x = 0;
	s_apply_action.generic.y = (y += VidRules_Row(PLATITEM_SCREEN, 10));
	s_apply_action.generic.callback = ApplyChanges;

	Menu_AddItem(&s_video_menu, (void *)&s_gfx_list);
	Menu_AddItem(&s_video_menu, (void *)&s_gfx_action);
	if (VidRules_Has(PLATITEM_SCREEN))
	{
		Menu_AddItem(&s_video_menu, (void *)&s_mode_list);
	}

	Menu_AddItem(&s_video_menu, (void *)&s_brightness_slider);
	Menu_AddItem(&s_video_menu, (void *)&s_fov_slider);
	Menu_AddItem(&s_video_menu, (void *)&s_uiscale_list);
	if (VidRules_Has(PLATITEM_SCREEN))
	{
		Menu_AddItem(&s_video_menu, (void *)&s_fs_box);
		Menu_AddItem(&s_video_menu, (void *)&s_vsync_list);
	}
	Menu_AddItem(&s_video_menu, (void *)&s_ropts_action);
	Menu_AddItem(&s_video_menu, (void *)&s_rt_action);
	Menu_AddItem(&s_video_menu, (void *)&s_pres_list);
	Menu_AddItem(&s_video_menu, (void *)&s_perf_list);
	Menu_AddItem(&s_video_menu, (void *)&s_defaults_action);
	if (VidRules_Has(PLATITEM_SCREEN))
	{
		Menu_AddItem(&s_video_menu, (void *)&s_apply_action);
	}

	Menu_SetStatusBar(&s_video_menu, NULL);
	Menu_Layout(&s_video_menu);

	/* the renderer's page */
	s_ropts_menu.layout = Menu_LayoutColumns;
	s_ropts_menu.nitems = 0;
	s_ropts_menu.cursor = 0;
	s_ropts_menu.title = "Render options";

	Menu_AddItem(&s_ropts_menu, (void *)&s_intensity_slider);
	Menu_AddItem(&s_ropts_menu, (void *)&s_overbrightbits_slider);
	Menu_AddItem(&s_ropts_menu, (void *)&s_minlight_slider);
	Menu_AddItem(&s_ropts_menu, (void *)&s_colorlight_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_mfx_scaler_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_mfx_scale_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_size_line);
	Menu_AddItem(&s_ropts_menu, (void *)&s_mfx_interp_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_denoiser_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_rtw_hits_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_ao_scale_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_ao_rays_list);
	Menu_AddItem(&s_ropts_menu, (void *)&s_colorspace_list);
	if (VidRules_Has(PLATITEM_HDR))
	{
		Menu_AddItem(&s_ropts_menu, (void *)&s_hdr_list);
		Menu_AddItem(&s_ropts_menu, (void *)&s_hdr_peak_slider);
	}

	Menu_SetStatusBar(&s_ropts_menu, "Esc: back to the video menu");
	Menu_Layout(&s_ropts_menu);

	TexturesItems();

	s_built = (choices_t){ s_gfx_opened, s_gfx_found, s_mode_list.curvalue, s_fs_box.curvalue, 0 };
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
			s_leave[i].set = Cvar_VariableValue(VidRules_LeaveCvar(i));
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
		const float now = Cvar_VariableValue(cvar);

		if (l->waits && (failed || Differs(now, l->want)) && PutBack(cvar, l->running, l->took))
		{
			Q_strlcat(labels, va("\n%s", l->item->name), sizeof(labels));
			again |= failed || Differs(now, l->running.value);
		}
		l->waits = false;
		l->item = NULL;
		l->opened = l->running = Was(cvar);
	}

	if (labels[0])
	{
		if (failed && (!s_leave_servers || Cvar_ServerWrote("vid_renderer")))
		{
			Cvar_Set("vid_renderer", s_leave_renderer);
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
	if (s_gfx_menu.nitems)
	{
		GfxMenu_Rules();
	}
	s_kept_on = again;
	if (again)
	{
		VID_Restart_f();
		return;
	}
	s_restarts = false;
	if (s_run_line[0])
	{
		Cbuf_AddText(s_run_line);
		s_run_line[0] = '\0';
	}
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
