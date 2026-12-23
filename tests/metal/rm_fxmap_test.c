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
 * (FIX234, FIX245): RM_FX_MapLoaded (rm_fxscene.c). Neither rm_fxscene.c
 * nor rm_main.c builds for the host, so tests/check-ref-metal.sh copies
 * the real text of RM_FX_EffectOn, RM_FX_Sizes and RM_FX_MapLoaded
 * (rm_fxscene.c), of RM_Effect, RM_PresBelow and RM_PresFirstView
 * (rm_main.c) and of rm_view_ext, rm_view_rect, rm_hdr_mode and
 * rm_hdr_active (rm_pure.c) into fxmap_body.c, which this file includes,
 * over the real presentation rows (rm_rtgate.c), effect table (rm_rtfx.c
 * with the recording stubs of rm_rtfx_host.h) and scaler rules
 * (rm_metalfx.c). The back end is recorded.
 *
 * The first world view is modelled from the same text, as RM_FX_Begin
 * runs it: RM_PresBelow on the client's full-screen refdef, the mode of
 * RM_Effect(r_metalfx) (RM_FX_Read's fx_mode) run with whether an effect
 * is traced (rm_rtfx_active, which only the view knows), and RM_FX_Sizes
 * of R_SetupGL's rectangle. Over every presentation, r_metalfx value,
 * denoiser, screen and "below" state left from before: what the map load
 * made is what that view asks for, kind and sizes; where the view's kind
 * depends on what it traces, nothing is made; and the "below" state is
 * as it was. With a scaler held nothing is asked for (FIX234). Mutants:
 * the early return for a held scaler dropped, the prediction's
 * RM_PresBelow skipped, the predicted refdef at half the height.
 *
 * And of the sizes that the renderer says for the video menu (TASK375),
 * metal_view_size, from the real text of RM_FX_Begin and R_ViewSize
 * (rm_main.c): for each scaler, set of scalers, r_metalfx_scale, largest
 * ratio and screen they are those of the renderer's rules and of the scaler
 * asked for, and the same size twice where none runs. Mutant: the size
 * shown said as the size drawn.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_rtgate.h"
#include "../../src/client/refresh/metal/header/rm_rtfx.h"
#include "../../src/client/refresh/metal/header/rm_metalfx.h"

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
static int held;        /* rmb_fx_held */
static int refused;     /* rmb_fx_prepare makes no scaler */
static float max_ratio;

/* what the copied text asked the back end for */
static int prepares, unreadies, prep_mode, prep_reset;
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
int RM_FX_Begin(const rm_viewport_t *out, const float *vieworg, int *rw, int *rh, rm_viewport_t *in, float *jitter);
static int RM_FX_EffectOn(void);
int rm_rtfx_active(void);
int rm_rtfx_wanted(void);   /* rm_rtfx.c; its prototype needs local.h */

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

/* as the back end: the scaler asked for is held from then on */
int
rmb_fx_prepare(int mode, const rm_fx_size_t *s, float jx, float jy, int reset)
{
	prepares++;
	prep_mode = mode;
	prep_jx = jx;
	prep_jy = jy;
	prep_reset = reset;
	held = (mode != RM_FX_OFF) && !refused;
	if (s)
	{
		prep_s = *s;
	}
	return held;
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
	prepares = unreadies = 0;
	prep_mode = prep_reset = -1;
	memset(&prep_s, 0, sizeof(prep_s));
	prep_jx = prep_jy = -1.0f;
}

/* a 5120x2880 screen and drawable, the stock presentation, r_metalfx v, no effect wanted, a frame drawn, nothing held */
static void
setup(float v)
{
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

static int
same_sizes(const rm_fx_size_t *a, const rm_fx_size_t *b)
{
	return (a->iw == b->iw) && (a->ih == b->ih) && (a->ow == b->ow) && (a->oh == b->oh) && (a->ox == b->ox) &&
		(a->oy == b->oy);
}

/* one row: the map load, then the first view with and without an effect traced, against what the load made */
static void
row(int wanted)
{
	const int stale = rm_pres_below;
	rm_fx_size_t s0, s1;
	int m0, m1, certain;

	RM_FX_MapLoaded();
	CHECK(rm_pres_below == stale);   /* no frame before the view reads a state the load left */
	CHECK(prepares <= 1);

	m0 = first_view(0, &s0);
	m1 = wanted ? first_view(1, &s1) : m0;
	certain = (m1 == m0);

	if (!certain || (m0 == RM_FX_OFF))
	{
		CHECK(prepares == 0);   /* nothing the view would free */
		return;
	}

	CHECK(prepares == 1);
	CHECK(prep_mode == m0);
	CHECK(same_sizes(&prep_s, &s0));
	CHECK(unreadies == 1);
}

/* every presentation, r_metalfx, denoiser, effect wanted or not, screen above and at the default rows, either stale state */
static void
test_first_view(void)
{
	static const int rows[][2] = { { 5120, 2880 }, { 1920, 1080 } };
	int pres, fx, dn, wanted, scr, stale;

	for (pres = RM_PRES_STOCK; pres <= RM_PRES_RTPRIMARY; pres++)
	for (fx = 0; fx <= 3; fx++)
	for (dn = 0; dn < 2; dn++)
	for (wanted = 0; wanted < 2; wanted++)
	for (scr = 0; scr < 2; scr++)
	for (stale = 0; stale < 2; stale++)
	{
		setup((float)fx);
		renderer_start(pres);
		denoiser = dn ? RM_DN_METALFX : RM_DN_BILATERAL;
		rm_rtfx_host_yes = wanted ? "water:wanted" : "";
		vid.width = target_w = rows[scr][0];
		vid.height = target_h = rows[scr][1];
		rm_pres_below = stale;
		snprintf(where, sizeof(where), "pres %d r_metalfx %d denoiser %d wanted %d rows %d below %d",
				pres, fx, dn, wanted, rows[scr][1], stale);
		row(wanted);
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
	row(0);
	CHECK((prepares == 1) && (prep_s.ow == 5320) && (prep_s.oh == 2970));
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
	RM_FX_MapLoaded();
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
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
	CHECK((prep_s.iw == 2560) && (prep_s.ih == 1440) && (prep_s.ow == 5120) && (prep_s.oh == 2880));

	/* the spatial scaler */
	setup(1.0f);
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_SPATIAL);
	CHECK(full_screen_sizes(&prep_s));

	/* r_metalfx 3 with no effect wanted: the temporal scaler; with one, the view's to make (denoised only if it traces) */
	setup(3.0f);
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_TEMPORAL);
	setup(3.0f);
	rm_rtfx_host_yes = "water:wanted";
	RM_FX_MapLoaded();
	CHECK(prepares == 0);

	/* FIX245: RT-primary's first map, r_metalfx 0, 1 and 2: its temporal scaler at the first view's sizes */
	for (v = 0.0f; v <= 2.0f; v += 1.0f)
	{
		setup(v);
		renderer_start(RM_PRES_RTPRIMARY);
		RM_FX_MapLoaded();
		CHECK(prepares == 1);
		CHECK(prep_mode == RM_FX_TEMPORAL);
		CHECK(full_screen_sizes(&prep_s));
		CHECK(rm_pres_below == 0);
	}

	/* r_hdr on, and applied by the frames before: made as with it off (the back end takes the frame's format) */
	setup(2.0f);
	hdr.value = 1.0f;
	rm_hdr_applied = 1;
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
}

/* a scaler held from an earlier map: nothing asked for, whatever mode and size the next views run */
static void
test_held(void)
{
	float v;
	int pres;

	for (v = 1.0f; v <= 3.0f; v += 1.0f)
	{
		setup(v);
		held = 1;
		RM_FX_MapLoaded();
		CHECK(prepares == 0);
		CHECK(unreadies == 0);
	}

	/* the first map makes it, a later map finds it held and asks for nothing; after a vid_restart, as the first */
	for (pres = RM_PRES_STOCK; pres <= RM_PRES_RTPRIMARY; pres += RM_PRES_RTPRIMARY)
	{
		rm_fx_size_t first;

		setup(2.0f);
		renderer_start(pres);
		RM_FX_MapLoaded();
		CHECK(prepares == 1);
		first = prep_s;
		rm_pres_below = 1;   /* the map's views ran */
		RM_FX_MapLoaded();
		CHECK(prepares == 1);
		renderer_start(pres);
		RM_FX_MapLoaded();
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
	RM_FX_MapLoaded();
	CHECK(prepares == 0);

	setup(2.0f);
	rm_presentation = RM_PRES_RETRO;
	RM_FX_MapLoaded();
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	setup(2.0f);
	target_w = target_h = 0;
	RM_FX_MapLoaded();
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	setup(2.0f);
	r_metalfx = NULL;
	RM_FX_MapLoaded();
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	/* the device lacks every scaler: r_metalfx 2 runs as off, and RT-primary's row too */
	setup(2.0f);
	fx_has = RM_FX_HAS(RM_FX_OFF);
	RM_FX_MapLoaded();
	CHECK(prepares == 0);
	setup(2.0f);
	renderer_start(RM_PRES_RTPRIMARY);
	fx_has = RM_FX_HAS(RM_FX_OFF);
	rm_pres_temporal = 0;
	RM_FX_MapLoaded();
	CHECK(prepares == 0);

	/* FIX245: viewsize below 100, the view's rectangle is the client's */
	setup(2.0f);
	viewsize.value = 90.0f;
	RM_FX_MapLoaded();
	CHECK(prepares == 0);
	CHECK(unreadies == 0);

	/* FIX245: the next frame switches the float16 path, on or off, and remakes a scaler of this frame's format */
	setup(2.0f);
	hdr.value = 1.0f;
	RM_FX_MapLoaded();
	CHECK(prepares == 0);
	setup(2.0f);
	rm_hdr_applied = 1;
	RM_FX_MapLoaded();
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
	test_first_view();
	test_made();
	test_held();
	test_none();
	test_view_size();
	printf("rm_fxmap_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
