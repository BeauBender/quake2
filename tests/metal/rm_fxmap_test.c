/*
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
 * The host test of the scaler made at the end of a map's registration
 * (FIX234, FIX245, FIX519): RM_FX_MapLoaded (rm_fxscene.c). Neither
 * rm_fxscene.c nor rm_main.c builds for the host, so
 * tests/check-ref-metal.sh copies the real text of RM_FX_EffectOn,
 * RM_FX_Sizes and RM_FX_MapLoaded (rm_fxscene.c), of RM_Effect,
 * RM_PresBelow and RM_PresFirstView (rm_main.c), of RM_RT_MapLoaded
 * (rm_rtscene.c), of each effect's _Wanted and _Will with the rule they
 * read (rm_rt*.c) and of rm_view_ext, rm_view_rect, rm_hdr_mode and
 * rm_hdr_active (rm_pure.c) into fxmap_body.c, which this file includes,
 * over the real presentation rows (rm_rtgate.c), effect table (rm_rtfx.c
 * with the recording stubs of rm_rtfx_host.h, which answer what the real
 * _Wanted and _Will say) and scaler rules (rm_metalfx.c). The back end is
 * recorded; it keeps a scaler of the mode and sizes asked for, and else
 * frees it and makes one (rmb_fx_prepare).
 *
 * The first world view is modelled from the same text, as RM_FX_Begin
 * runs it: RM_PresBelow on the client's full-screen refdef, the mode of
 * RM_Effect(r_metalfx) (RM_FX_Read's fx_mode) run with whether an effect
 * is traced, and RM_FX_Sizes of R_SetupGL's rectangle. Whether one is
 * traced is this file's own table (traced), not the renderer's answer.
 * Over every presentation, r_metalfx value, denoiser, set of effects,
 * map (with and without sky, water and structures), screen and "below"
 * state left from before: what the map load made is what that view asks
 * for, kind and sizes, and the view makes nothing; and the "below" state
 * is as it was. A held scaler of the view's kind is left alone (FIX234),
 * one of another kind is replaced (FIX519).
 *
 * And of the sizes that the renderer says for the video menu (TASK375),
 * metal_view_size, from the real text of RM_FX_Begin and R_ViewSize
 * (rm_main.c), with what the stubs answer set by hand: for each scaler, set
 * of scalers, r_metalfx_scale, largest ratio and screen they are those of
 * the renderer's rules and of the scaler asked for, and the same size twice
 * where none runs. The check lists the mutants of both.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_rtgate.h"
#include "../../src/client/refresh/metal/header/rm_rtfx.h"
#include "../../src/client/refresh/metal/header/rm_metalfx.h"
#include "../../src/client/refresh/metal/common/rm_ao_reader.h"
#include "../../src/client/refresh/metal/common/rm_gun_reader.h"

/* the fields of cvar_t that the copied text reads */
typedef struct
{
	char *name;
	char *string;
	float value;
} cvar_t;

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d %s: %s (%s)\n", __FILE__, __LINE__, __func__, #cond, where); \
		} \
	} while (0)

static char where[128] = "";   /* the table's row, for a FAIL line */

/* rm_fxscene.c's state that the copied text reads */
static cvar_t *r_metalfx;
static cvar_t *r_metalfx_scale;
static unsigned fx_has;
static unsigned fx_families;

/* rm_main.c's */
static int rm_presentation = RM_PRES_STOCK;
static cvar_t *r_rt_ab;
static int rm_pres_temporal;
static unsigned rm_pres_families;
static int rm_pres_below;
static cvar_t *r_metalfx_scale_ref;
static cvar_t *scr_viewsize_ref;
static cvar_t *r_hdr;
static int rm_hdr_applied;
static rm_inset_t rm_place;

extern const char *rm_rtfx_host_yes;   /* rm_rtfx_host.h: the effect entries that say yes */

/* the effects' own (rm_rt*scene.c): the switches, the device, the passes that failed to open; the cvars their rules read */
enum { SHADOWS = 1, AO = 2, SUN = 4, WATER = 8, DIRECT = 16, ALL = 31 };
static cvar_t cv_shadows = { "r_rt_shadows", "", 0 }, cv_ao = { "r_rt_ao", "", 0 }, cv_sun = { "r_rt_sun", "", 0 },
	cv_water = { "r_rt_water", "", 0 }, cv_direct = { "r_rt_direct", "", 0 }, cv_stats = { "r_rt_stats", "", 0 },
	cv_bright = { "r_fullbright", "", 0 }, cv_dynamic = { "gl1_dynamic", "", 1 }, cv_blend = { "gl1_flashblend", "", 0 };
static cvar_t *r_rt_shadows = &cv_shadows, *r_rt_ao = &cv_ao, *r_rt_sun = &cv_sun, *r_rt_water = &cv_water,
	*r_rt_direct = &cv_direct, *r_rt_stats = &cv_stats, *r_fullbright = &cv_bright, *gl1_dynamic = &cv_dynamic,
	*gl1_flashblend = &cv_blend;
static const int rts_device = 1, ao_device = 1, sun_device = 1, rtw_device = 1, dir_device = 1, rt_device = 1;
static int rts_refused, ao_refused, sun_refused, rtw_refused, dir_refused;

/* the maps: enough sky, water, structures that can be built */
typedef struct
{
	const char *name;
	int sky, water, ok;
} world_t;

typedef struct
{
	const world_t *world;
} model_t;

static const world_t worlds[] = {
	{ "sky+water", 1, 1, 1 }, { "no-sky", 0, 1, 1 }, { "no-water", 1, 0, 1 }, { "bare", 0, 0, 1 }, { "refused", 1, 1, 0 }
};
static model_t the_map;
static const model_t *r_worldmodel = &the_map;
static const world_t *rt_world;   /* rm_rtscene.c: the map the structures were built from */
static int rt_map_ok;

/* the fields of refdef_t (shared.h) that the copied text reads, and the flag of the menu's player model */
typedef struct
{
	int x, y, width, height;
	int rdflags;
} refdef_t;

#define RDF_NOWORLDMODEL 2

/* the screen (vid) and the last frame's target (rmb_target_size) */
static struct
{
	int width, height;
} vid;

static int target_w, target_h;
static int denoiser;    /* RM_FX_Denoiser: the denoiser that runs */
static int held;        /* rmb_fx_held: the mode of the scaler the back end holds */
static rm_fx_size_t held_s;
static int refused;     /* rmb_fx_prepare makes no scaler */
static float max_ratio;

/* what the copied text asked the back end for, and the scalers it made */
static int prepares, unreadies, prep_mode, prep_reset, makes;
static rm_fx_size_t prep_s;
static float prep_jx, prep_jy;

/* TASK375: what RM_FX_Begin and R_ViewSize read and write besides */
typedef float vec3_t[3];
#define VectorCopy(a, b) memcpy(b, a, sizeof(vec3_t))
static cvar_t *metal_stats;
static int fx_mode, fx_ran, fx_view;
static unsigned fx_resets;
static rm_fx_state_t fx_state;
static rm_fx_size_t fx_size;
static char size_text[64];
static cvar_t view_size = { "metal_view_size", size_text, 0.0f };
static cvar_t *metal_view_size = &view_size;
static int size_writes;

static cvar_t *
set_cvar(const char *name, const char *value)
{
	CHECK(!strcmp(name, "metal_view_size"));
	snprintf(size_text, sizeof(size_text), "%s", value);
	size_writes++;
	return &view_size;
}

static const struct
{
	cvar_t *(*Cvar_Set)(const char *name, const char *value);
} ri = { set_cvar };

float RM_Effect(const cvar_t *cv);
int RM_PresentationMode(void);
int RM_FX_Denoiser(void);
int RM_PresFirstView(const cvar_t *fx, rm_viewport_t *out, float *v);
void RM_FX_MapLoaded(void);
int RM_RT_MapLoaded(void);
int RM_FX_Begin(const rm_viewport_t *out, const float *vieworg, int *rw, int *rh, rm_viewport_t *in, float *jitter);
static int RM_FX_EffectOn(void);
int rm_rtfx_active(void);   /* rm_rtfx.c; their prototypes need local.h */
int rm_rtfx_wanted(void);
int rm_rtfx_will(const refdef_t *fd);

int
RM_PresentationMode(void)
{
	return rm_presentation;
}

int
RM_FX_Denoiser(void)
{
	return denoiser;
}

void
rmb_target_size(int *w, int *h)
{
	*w = target_w;
	*h = target_h;
}

int
rmb_hdr_failed(void)
{
	return 0;
}

float
rmb_fx_max_ratio(int mode)
{
	(void)mode;
	return max_ratio;
}

/* r_metalfx's mode for the view, as the real one leaves it */
static void
RM_FX_Read(void)
{
	fx_mode = rm_fx_view_mode(RM_Effect(r_metalfx), fx_has, RM_FX_EffectOn());
}

static void
RM_FX_Notes(void)
{
}

void
rmb_fx_set_timing(int on)
{
	(void)on;
}

static int
same_sizes(const rm_fx_size_t *a, const rm_fx_size_t *b)
{
	return (a->iw == b->iw) && (a->ih == b->ih) && (a->ow == b->ow) && (a->oh == b->oh) && (a->ox == b->ox) &&
		(a->oy == b->oy);
}

/* as the back end: one of this mode and sizes is kept, another is freed first; none for off, or where none can be made */
int
rmb_fx_prepare(int mode, const rm_fx_size_t *s, float jx, float jy, int reset)
{
	const int got = refused ? RM_FX_OFF : mode;

	makes += (got != RM_FX_OFF) && ((got != held) || !same_sizes(s, &held_s));
	prepares++;
	prep_mode = mode;
	prep_jx = jx;
	prep_jy = jy;
	prep_reset = reset;
	held = got;

	if (s)
	{
		prep_s = held_s = *s;
	}

	return got != RM_FX_OFF;
}

void
rmb_fx_unready(void)
{
	unreadies++;
}

int
rmb_fx_held(void)
{
	return held;
}

static int
RM_RT_Open(void)
{
	return 1;
}

static void
RM_RT_BuildMap(void)
{
	rt_world = r_worldmodel->world;
	rt_map_ok = rt_world->ok;
}

static int
RM_RTSun_SkyOk(void)
{
	return r_worldmodel->world->sky;
}

static unsigned long
rmb_rt_map_water(void)
{
	return (rt_map_ok && rt_world->water) ? 10 : 0;
}

#include "fxmap_body.c"

static cvar_t ab = { "r_rt_ab", "", 0.0f };
static cvar_t metalfx = { "r_metalfx", "2", 2.0f };
static cvar_t fxscale = { "r_metalfx_scale", "0", 0.0f };
static cvar_t viewsize = { "viewsize", "100", 100.0f };
static cvar_t hdr = { "r_hdr", "0", 0.0f };

/* the renderer's start (RI_Init, so a vid_restart too) on an apple9 device with every scaler: no scaler held, "below" 0 */
static void
renderer_start(int pres)
{
	rm_presentation = pres;
	fx_has = RM_FX_HAS(RM_FX_OFF) | RM_FX_HAS(RM_FX_SPATIAL) | RM_FX_HAS(RM_FX_TEMPORAL) | RM_FX_HAS(RM_FX_DENOISED);
	fx_families = rm_pres_families = RMB_FAMILY_BIT(9);
	rm_pres_temporal = 1;
	rm_pres_below = 0;
	held = refused = 0;
	max_ratio = RM_FX_RATIO_MAX;
	memset(&held_s, 0, sizeof(held_s));
	rt_world = NULL;
	rt_map_ok = 0;
	rts_refused = ao_refused = sun_refused = rtw_refused = dir_refused = 0;
	prepares = unreadies = makes = 0;
	prep_mode = prep_reset = -1;
	memset(&prep_s, 0, sizeof(prep_s));
	prep_jx = prep_jy = -1.0f;
}

static void
effects(int set)
{
	cv_shadows.value = (set & SHADOWS) != 0;
	cv_ao.value = (set & AO) != 0;
	cv_sun.value = (set & SUN) != 0;
	cv_water.value = (set & WATER) != 0;
	cv_direct.value = (set & DIRECT) != 0;
}

/* what the effects' real _Wanted and _Will answer now, as the table's stubs then do */
static void
answers(void)
{
	static const refdef_t fd;
	static char yes[256];

	snprintf(yes, sizeof(yes), "%s%s%s%s%s%s%s%s%s%s", RM_RTS_Wanted() ? "shadows:wanted " : "",
			RM_RTAO_Wanted() ? "ao:wanted " : "", RM_RTSun_Wanted() ? "sun:wanted " : "",
			RM_RTW_Wanted() ? "water:wanted " : "", RM_RTDir_Wanted() ? "direct:wanted " : "",
			RM_RTS_Will(&fd) ? "shadows:will " : "", RM_RTAO_Will(&fd) ? "ao:will " : "",
			RM_RTSun_Will(&fd) ? "sun:will " : "", RM_RTW_Will(&fd) ? "water:will " : "",
			RM_RTDir_Will(&fd) ? "direct:will" : "");
	rm_rtfx_host_yes = yes;
}

/* the end of the map's registration (RI_EndRegistration): its structures, then the scaler */
static void
load(const world_t *w)
{
	the_map.world = w;
	answers();
	(void)RM_RT_MapLoaded();
	answers();
	RM_FX_MapLoaded();
}

/* a 5120x2880 screen and drawable, the stock presentation, r_metalfx v, no effect wanted, a frame drawn, nothing held */
static void
setup(float v)
{
	effects(0);
	cv_bright.value = cv_blend.value = 0.0f;
	cv_dynamic.value = 1.0f;
	vid.width = target_w = 5120;
	vid.height = target_h = 2880;
	memset(&rm_place, 0, sizeof(rm_place));
	metalfx.value = v;
	fxscale.value = 0.0f;
	viewsize.value = 100.0f;
	hdr.value = 0.0f;
	rm_hdr_applied = 0;
	r_rt_ab = &ab;
	r_metalfx = &metalfx;
	r_metalfx_scale = r_metalfx_scale_ref = &fxscale;
	scr_viewsize_ref = &viewsize;
	r_hdr = &hdr;
	denoiser = RM_DN_BILATERAL;
	rm_rtfx_host_yes = "";
	where[0] = '\0';
	renderer_start(RM_PRES_STOCK);
}

/*
 * The scaler the map's first world view asks the back end for, as
 * RM_FX_Begin does (rm_fxscene.c): 0 for none, else its mode, with its
 * sizes in s. active: an effect is traced in that view (rm_rtfx_active).
 */
static int
first_view(int active, rm_fx_size_t *s)
{
	refdef_t fd;
	rm_viewport_t vp;
	int mode;

	if (RM_PresentationMode() == RM_PRES_RETRO)
	{
		return RM_FX_OFF;
	}

	/* RI_RenderFrame and R_SetupGL, on the client's full-screen view */
	memset(&fd, 0, sizeof(fd));
	fd.width = vid.width;
	fd.height = vid.height;
	RM_PresBelow(&fd);
	rm_view_rect(fd.x, fd.y, fd.width, fd.height, vid.width, vid.height, &rm_place, fd.rdflags, target_h, &vp);

	/* RM_FX_Read's fx_mode, then RM_FX_Begin's run */
	mode = rm_fx_view_mode(RM_Effect(r_metalfx), fx_has, RM_FX_EffectOn());

	if (mode == RM_FX_OFF)
	{
		return RM_FX_OFF;
	}

	mode = rm_fx_run(mode, active, fx_has);
	return RM_FX_Sizes(&vp, mode, s) ? mode : RM_FX_OFF;
}

/* 1 when a view of the map traces an effect: by hand, from what each presentation runs and each effect needs */
static int
traced(int pres, int set, const world_t *w)
{
	const int runs = (pres == RM_PRES_STOCK) ? (set & ~DIRECT) : (pres == RM_PRES_ENHANCED) ? (SHADOWS | AO | SUN | WATER) :
		(pres == RM_PRES_RTPRIMARY) ? (DIRECT | WATER) : 0;

	return w->ok && ((runs & (SHADOWS | AO | DIRECT)) || ((runs & SUN) && w->sky) || ((runs & WATER) && w->water));
}

/* one map: the load, then its first view, which traces an effect or none; the load made (at most) the view's scaler, the view none */
static void
row(const world_t *w, int active)
{
	const int stale = rm_pres_below, was = held, made = makes, asked = prepares;
	rm_fx_size_t s;
	int m;

	load(w);
	CHECK(rm_pres_below == stale);   /* no frame before the view reads a state the load left */
	m = first_view(active, &s);
	CHECK(prepares - asked == ((m != RM_FX_OFF) && (m != was)));   /* off, or one of its kind held: nothing asked for */
	CHECK(makes - made == prepares - asked);

	if (m != RM_FX_OFF)
	{
		const int before = makes;

		CHECK(held == m);
		CHECK(same_sizes(&held_s, &s));
		CHECK(unreadies == prepares);
		rmb_fx_prepare(m, &s, 0.0f, 0.0f, 1);
		unreadies++;
		CHECK(makes == before);   /* the view finds it made */
	}
}

/*
 * every presentation, r_metalfx, denoiser, set of effects (none, each alone, the two that need something of the map,
 * all), map, screen above and at the default rows, either stale state
 */
static void
test_first_view(void)
{
	static const int rows[][2] = { { 5120, 2880 }, { 1920, 1080 } }, sets[] = { 0, SHADOWS, AO, SUN, WATER, DIRECT, SUN | WATER, ALL };
	int pres, fx, dn, scr, stale;
	size_t e, w;

	for (pres = RM_PRES_STOCK; pres <= RM_PRES_RTPRIMARY; pres++)
	for (fx = 0; fx <= 3; fx++)
	for (dn = 0; dn < 2; dn++)
	for (e = 0; e < sizeof(sets) / sizeof(sets[0]); e++)
	for (w = 0; w < sizeof(worlds) / sizeof(worlds[0]); w++)
	for (scr = 0; scr < 2; scr++)
	for (stale = 0; stale < 2; stale++)
	{
		setup((float)fx);
		renderer_start(pres);
		denoiser = dn ? RM_DN_METALFX : RM_DN_BILATERAL;
		effects(sets[e]);
		vid.width = target_w = rows[scr][0];
		vid.height = target_h = rows[scr][1];
		rm_pres_below = stale;
		snprintf(where, sizeof(where), "pres %d r_metalfx %d denoiser %d effects %d map %s rows %d below %d",
				pres, fx, dn, sets[e], worlds[w].name, rows[scr][1], stale);
		row(&worlds[w], traced(pres, sets[e], &worlds[w]));
	}

	/* the frame larger than viddef (iPhone: the view goes on into the insets, TASK352) */
	setup(2.0f);
	renderer_start(RM_PRES_RTPRIMARY);
	target_w = 5120 + 200;
	target_h = 2880 + 90;
	rm_place.left = 120;
	rm_place.right = 80;
	rm_place.bottom = 90;
	snprintf(where, sizeof(where), "insets");
	row(&worlds[0], 1);
	CHECK((held_s.ow == 5320) && (held_s.oh == 2970));
}

/* FIX519: a setting that stops an effect, and a pass that failed to open on an earlier map: the first view runs the temporal scaler */
static void
test_stopped(void)
{
	static const struct
	{
		const char *name;
		int set;
		float *v, to;
		int *refused;
	} c[] = {
		{ "gl1_dynamic", SHADOWS, &cv_dynamic.value, 0.0f, NULL }, { "gl1_flashblend", SHADOWS, &cv_blend.value, 1.0f, NULL },
		{ "r_fullbright shadows", SHADOWS, &cv_bright.value, 1.0f, NULL }, { "r_fullbright ao", AO, &cv_bright.value, 1.0f, NULL },
		{ "r_fullbright sun", SUN, &cv_bright.value, 1.0f, NULL }, { "refused shadows", SHADOWS, NULL, 0, &rts_refused },
		{ "refused ao", AO, NULL, 0, &ao_refused }, { "refused sun", SUN, NULL, 0, &sun_refused },
		{ "refused water", WATER, NULL, 0, &rtw_refused }, { "refused direct", DIRECT, NULL, 0, &dir_refused }
	};
	size_t i;

	for (i = 0; i < sizeof(c) / sizeof(c[0]); i++)
	{
		setup(3.0f);
		renderer_start((c[i].set == DIRECT) ? RM_PRES_RTPRIMARY : RM_PRES_STOCK);
		denoiser = RM_DN_METALFX;
		effects(c[i].set);
		snprintf(where, sizeof(where), "%s", c[i].name);

		if (c[i].v)
		{
			*c[i].v = c[i].to;
		}
		else
		{
			*c[i].refused = 1;
		}

		row(&worlds[(c[i].set == DIRECT) ? 2 : 0], 0);   /* RT-primary without water: the direct light alone */
		CHECK(held == RM_FX_TEMPORAL);
	}
}

/*
 * FIX519: r_metalfx 3 with the water alone. A map of the same kind makes nothing at its load or in its view; one of the
 * other kind makes its scaler at the load, in the place of the held one
 */
static void
test_maps(void)
{
	static const struct
	{
		int map, makes;
	} c[] = { { 0, 1 }, { 1, 0 }, { 0, 0 }, { 2, 1 }, { 3, 0 }, { 2, 0 }, { 1, 1 }, { 0, 0 } };
	size_t i;

	setup(3.0f);
	effects(WATER);

	for (i = 0; i < sizeof(c) / sizeof(c[0]); i++)
	{
		const int made = makes;

		snprintf(where, sizeof(where), "map change %d to %s", (int)i, worlds[c[i].map].name);
		row(&worlds[c[i].map], worlds[c[i].map].water);
		CHECK(makes - made == c[i].makes);
	}
}

/* the sizes a full-screen world view at 5120x2880 asks for at r_metalfx_scale 0 on apple9: 1080 rows */
static int
full_screen_sizes(const rm_fx_size_t *s)
{
	return (s->iw == 1920) && (s->ih == 1080) && (s->ow == 5120) && (s->oh == 2880) && (s->ox == 0) && (s->oy == 0);
}

/* none held, full screen: made at the view's mode and sizes, with no jitter, and left unprepared */
static void
test_made(void)
{
	float v;

	setup(2.0f);
	load(&worlds[0]);
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_TEMPORAL);
	CHECK(full_screen_sizes(&prep_s));
	CHECK(prep_jx == 0.0f);
	CHECK(prep_jy == 0.0f);
	CHECK(prep_reset == 1);
	CHECK(unreadies == 1);

	/* r_metalfx_scale 0.5: the scale the view reads */
	setup(2.0f);
	fxscale.value = 0.5f;
	load(&worlds[0]);
	CHECK(prepares == 1);
	CHECK((prep_s.iw == 2560) && (prep_s.ih == 1440) && (prep_s.ow == 5120) && (prep_s.oh == 2880));

	/* the spatial scaler */
	setup(1.0f);
	load(&worlds[0]);
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_SPATIAL);
	CHECK(full_screen_sizes(&prep_s));

	/* r_metalfx 3 with no effect wanted: the temporal scaler; FIX519: with one that the map gives, the denoised one */
	setup(3.0f);
	load(&worlds[0]);
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_TEMPORAL);
	setup(3.0f);
	effects(WATER);
	load(&worlds[0]);
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_DENOISED);
	CHECK(full_screen_sizes(&prep_s));

	/* FIX245: RT-primary's first map, r_metalfx 0, 1 and 2: its temporal scaler at the first view's sizes */
	for (v = 0.0f; v <= 2.0f; v += 1.0f)
	{
		setup(v);
		renderer_start(RM_PRES_RTPRIMARY);
		load(&worlds[0]);
		CHECK(prepares == 1);
		CHECK(prep_mode == RM_FX_TEMPORAL);
		CHECK(full_screen_sizes(&prep_s));
		CHECK(rm_pres_below == 0);
	}

	/* r_hdr on, and applied by the frames before: made as with it off (the back end takes the frame's format) */
	setup(2.0f);
	hdr.value = 1.0f;
	rm_hdr_applied = 1;
	load(&worlds[0]);
	CHECK(prepares == 1);
}

/* a scaler held from an earlier map, of the kind the next view runs: nothing asked for, whatever its size */
static void
test_held(void)
{
	float v;
	int pres;

	for (v = 1.0f; v <= 3.0f; v += 1.0f)
	{
		setup(v);
		effects(WATER);
		held = (int)v;
		load(&worlds[0]);
		CHECK(prepares == 0);
		CHECK(unreadies == 0);
	}

	/* the first map makes it, a later map finds it held and asks for nothing; after a vid_restart, as the first */
	for (pres = RM_PRES_STOCK; pres <= RM_PRES_RTPRIMARY; pres += RM_PRES_RTPRIMARY)
	{
		rm_fx_size_t first;

		setup(2.0f);
		renderer_start(pres);
		load(&worlds[0]);
		CHECK(prepares == 1);
		first = prep_s;
		rm_pres_below = 1;   /* the map's views ran */
		load(&worlds[0]);
		CHECK(prepares == 1);
		renderer_start(pres);
		load(&worlds[0]);
		CHECK(prepares == 1);
		CHECK(prep_mode == RM_FX_TEMPORAL);
		CHECK(same_sizes(&prep_s, &first));
	}
}

/* nothing made: every mode off, Retro, before the first frame, no cvar yet, no scaler, and a first view not told from here */
static void
test_none(void)
{
	setup(0.0f);
	load(&worlds[0]);
	CHECK(prepares == 0);

	setup(2.0f);
	rm_presentation = RM_PRES_RETRO;
	load(&worlds[0]);
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	setup(2.0f);
	target_w = target_h = 0;
	load(&worlds[0]);
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	setup(2.0f);
	r_metalfx = NULL;
	load(&worlds[0]);
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	/* the device lacks every scaler: r_metalfx 2 runs as off, and RT-primary's row too */
	setup(2.0f);
	fx_has = RM_FX_HAS(RM_FX_OFF);
	load(&worlds[0]);
	CHECK(prepares == 0);
	setup(2.0f);
	renderer_start(RM_PRES_RTPRIMARY);
	fx_has = RM_FX_HAS(RM_FX_OFF);
	rm_pres_temporal = 0;
	load(&worlds[0]);
	CHECK(prepares == 0);

	/* FIX245: viewsize below 100, the view's rectangle is the client's */
	setup(2.0f);
	viewsize.value = 90.0f;
	load(&worlds[0]);
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	/* FIX245: the next frame switches the float16 path, on or off, and remakes a scaler of this frame's format */
	setup(2.0f);
	hdr.value = 1.0f;
	load(&worlds[0]);
	CHECK(prepares == 0);
	setup(2.0f);
	rm_hdr_applied = 1;
	load(&worlds[0]);
	CHECK(prepares == 0);
	CHECK(rm_pres_below == 0);
}

/*
 * TASK375: a world view as RI_RenderFrame draws it, on the client's full
 * screen: R_SetupGL's rectangle, the real RM_FX_Begin for a scaler's mode
 * (RM_GB_Begin calls it, and keeps the rectangle where it says 0), then the
 * real R_ViewSize. What that says is held to the renderer's own rules.
 */
static void
sized_view(void)
{
	static const vec3_t org = { 0.0f, 0.0f, 0.0f };
	rm_viewport_t out, in;
	float jitter[2];
	int rw, rh, run;
	char want[64];
	rm_fx_size_t s;
	refdef_t fd;

	memset(&fd, 0, sizeof(fd));
	fd.width = vid.width;
	fd.height = vid.height;
	RM_PresBelow(&fd);
	rm_view_rect(0, 0, fd.width, fd.height, vid.width, vid.height, &rm_place, 0, target_h, &out);
	in = out;
	prep_mode = -1;
	RM_FX_Begin(&out, org, &rw, &rh, &in, jitter);
	R_ViewSize(&in, &out);

	run = refused ? RM_FX_OFF : rm_fx_run(fx_mode, rm_rtfx_active(), fx_has);
	rm_fx_sizes(&out, (run == RM_FX_OFF) ? 1.0f : rm_fx_scale(fxscale.value, rm_fx_default_rows(fx_families), (int)out.h,
		max_ratio), &s);
	snprintf(want, sizeof(want), "%dx%d %dx%d", s.iw, s.ih, s.ow, s.oh);
	CHECK(!strcmp(size_text, want));
	CHECK((run == RM_FX_OFF) || ((prep_mode == run) && same_sizes(&prep_s, &s)));
}

/* a world view with r_metalfx v at scale, and the text it is to say */
static void
sized_as(float v, float scale, int w, int h, int family, const char *want)
{
	metalfx.value = v;
	fxscale.value = scale;
	vid.width = target_w = w;
	vid.height = target_h = h;
	fx_families = RMB_FAMILY_BIT(family);
	snprintf(where, sizeof(where), "r_metalfx %g at %g, %dx%d: %s, not %s", v, scale, w, h, size_text, want);
	sized_view();
	CHECK(!strcmp(size_text, want));
}

static void
test_view_size(void)
{
	static const int screens[][2] = { { 640, 480 }, { 1920, 1080 }, { 2250, 1146 }, { 5120, 2880 } };
	static const float scales[] = { 0.0f, 0.25f, 0.4f, 0.75f, 1.0f, 2.0f };
	int pres, fx, has, sc, scr, on, ratio, n;

	for (pres = RM_PRES_STOCK; pres <= RM_PRES_RTPRIMARY; pres += RM_PRES_RTPRIMARY)
	for (fx = RM_FX_OFF; fx <= RM_FX_DENOISED; fx++)
	for (has = RM_FX_OFF; has <= RM_FX_DENOISED; has++)
	for (sc = 0; sc < 6; sc++)
	for (scr = 0; scr < 4; scr++)
	for (on = 0; on < 2; on++)
	for (ratio = 2; ratio <= 3; ratio++)
	{
		setup((float)fx);
		renderer_start(pres);
		fx_has = (2u << has) - 1;   /* each scaler up to has */
		rm_pres_temporal = has >= RM_FX_TEMPORAL;
		fx_families = rm_pres_families = RMB_FAMILY_BIT(on ? 9 : 7);
		max_ratio = (float)ratio;
		rm_rtfx_host_yes = on ? "water:wanted water:active" : "";
		fxscale.value = scales[sc];
		vid.width = target_w = screens[scr][0];
		vid.height = target_h = screens[scr][1];
		snprintf(where, sizeof(where), "pres %d r_metalfx %d has %u scale %g rows %d on %d ratio %d", pres, fx, fx_has,
				scales[sc], vid.height, on, ratio);
		sized_view();
	}

	/* the numbers themselves: none, each half, the families' defaults, a scale that the ratio limits */
	setup(0.0f);
	sized_as(0.0f, 0.5f, 2560, 1440, 9, "2560x1440 2560x1440");
	sized_as(1.0f, 0.5f, 2560, 1440, 9, "1280x720 2560x1440");
	sized_as(2.0f, 0.5f, 2560, 1440, 9, "1280x720 2560x1440");
	sized_as(2.0f, 0.0f, 5120, 2880, 9, "1920x1080 5120x2880");
	sized_as(2.0f, 0.0f, 2560, 1440, 7, "1280x720 2560x1440");
	sized_as(2.0f, 0.1f, 5760, 3240, 9, "1920x1080 5760x3240");

	/* an equal text is not written again; a value put there from outside is, with the next view */
	n = size_writes;
	sized_view();
	CHECK(size_writes == n);
	snprintf(size_text, sizeof(size_text), "1x1 1x1");
	sized_view();
	CHECK(size_writes == n + 1);

	/* the scaler cannot be made: the view is drawn at full size */
	refused = 1;
	sized_as(2.0f, 0.5f, 2560, 1440, 9, "2560x1440 2560x1440");

	/* the frame goes on past viddef on an iPhone (TASK352): the sizes are the view's, the insets in it */
	refused = 0;
	vid.width = 2250;
	vid.height = 1146;
	target_w = 2622;
	target_h = 1206;
	rm_place.left = rm_place.right = 186;
	rm_place.bottom = 60;
	sized_view();
	CHECK(!strcmp(size_text, "1311x603 2622x1206"));
}

int
main(void)
{
	the_map.world = &worlds[0];
	test_first_view();
	test_stopped();
	test_maps();
	test_made();
	test_held();
	test_none();
	test_view_size();
	printf("rm_fxmap_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
