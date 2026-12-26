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
 * The host test of a frame that the renderer skips under a MetalFX
 * scaler (FIX521). tests/check-ref-metal.sh copies the real text of
 * RM_GB_Choose (rm_gbufscene.c), of rm_gb_path (rm_gbuf.c) and of the
 * functions of rm_fxscene.c that a view and a frame's end run into
 * fxskip_body.c, which this file includes, over the real scaler rules
 * (rm_metalfx.c). The back end is
 * recorded: it keeps a scaler of the mode and sizes asked for, and else
 * frees it and makes one, as rmb_fx_prepare does.
 *
 * Each row of the table runs twice: some frames drawn, then a change
 * (r_metalfx, the denoiser, the effects, and a cut, a map load or another
 * view size), then drawn frames; and the same with skipped frames between
 * the change and the drawn ones. No effect traces in a skipped frame. The
 * skipped frames ask the back end for nothing, and what the next drawn
 * frames do is the same in both runs.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_gbuf.h"
#include "../../src/client/refresh/metal/header/rm_metalfx.h"
#include "../../src/client/refresh/metal/header/rm_rtgate.h"

/* the fields of cvar_t and refdef_t that the copied text reads */
typedef struct
{
	const char *name;
	const char *string;
	float value;
	int modified;
} cvar_t;

typedef struct
{
	int rdflags;
} refdef_t;

#define RDF_NOWORLDMODEL 2
#define PRINT_ALL 0
typedef float vec3_t[3];
#define VectorCopy(a, b) memcpy(b, a, sizeof(vec3_t))
#undef false
#define false 0

static int checks, failures;
static char where[200] = "";

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d %s: %s (%s)\n", __FILE__, __LINE__, __func__, #cond, where); \
		} \
	} while (0)

/* rm_gbufscene.c's and rm_fxscene.c's state that the copied text reads */
static cvar_t cv_fx = { "r_metalfx", "", 0, 0 }, cv_scale = { "r_metalfx_scale", "", 0.5f, 0 },
	cv_interp = { "r_metalfx_interp", "", 0, 0 }, cv_modes = { "r_metalfx_modes", "", 0, 0 }, cv_gpu = { "r_gpu", "", 0, 0 },
	cv_gbuffer = { "r_rt_gbuffer", "", 0, 0 }, cv_motion = { "r_rt_motion", "", 0, 0 };
static cvar_t *r_metalfx = &cv_fx, *r_metalfx_scale = &cv_scale, *r_metalfx_interp = &cv_interp, *r_metalfx_modes = &cv_modes,
	*r_gpu = &cv_gpu, *r_rt_gbuffer = &cv_gbuffer, *r_rt_motion = &cv_motion, *metal_stats;
static char fx_gpu[64];
static unsigned fx_has, fx_families, fx_resets;
static int fx_mode, fx_rt, fx_owed, fx_ran, fx_interp, fx_view, fx_still;
static float fx_read;
static rm_fx_state_t fx_state;
static rm_fx_size_t fx_size;

/* what a player chose, and what the map gives */
typedef struct
{
	int fx;        /* r_metalfx */
	int denoiser;  /* r_rt_denoiser 2: r_metalfx reads 3 with an effect wanted and no development view */
	int effect;    /* EFFECT_* */
} setting_t;

enum { EFFECT_NONE, EFFECT_TRACED, EFFECT_IDLE, EFFECT_SHOWN, EFFECTS };   /* IDLE: wanted, and the map gives it nothing */
enum { EVENT_NONE, EVENT_CUT, EVENT_MAP, EVENT_SIZE, EVENTS };

static setting_t now;
static int drawing;     /* the frame has a command buffer (rmb_frame_drawing) */

/* the back end */
static int held;
static rm_fx_size_t held_s;
static int prepares, makes, frees, prep_mode, prep_reset, said;
static float prep_jx, prep_jy;

static cvar_t *
set_value(const char *name, float v)
{
	(void)name;
	cv_fx.value = v;
	return &cv_fx;
}

static cvar_t *
set_string(const char *name, const char *v)
{
	(void)name;
	(void)v;
	return NULL;
}

static const struct
{
	cvar_t *(*Cvar_Set)(const char *name, const char *value);
	cvar_t *(*Cvar_SetValue)(const char *name, float value);
} ri = { set_string, set_value };

/* the prototypes of the copied text, whose headers need local.h */
int rmb_frame_drawing(void);
int RM_GB_Choose(const refdef_t *fd);
void RM_FX_Reset(void);
int RM_FX_WantsMotion(void);
int RM_FX_Begin(const rm_viewport_t *out, const float *vieworg, int *rw, int *rh, rm_viewport_t *in, float *jitter);
void RM_FX_Still(int on);
void RM_FX_EndFrame(void);

int
rmb_frame_drawing(void)
{
	return drawing;
}

static int
rm_rtfx_wanted(void)
{
	return now.effect != EFFECT_NONE;
}

static int
rm_rtfx_show_asked(void)
{
	return now.effect == EFFECT_SHOWN;
}

/* a skipped frame has no command buffer for the scene of the rays (rmb_rt_frame), so no effect traces */
static int
rm_rtfx_active(void)
{
	return drawing && ((now.effect == EFFECT_TRACED) || (now.effect == EFFECT_SHOWN));
}

static int
RM_RTSun_Waits(void)
{
	return 0;
}

static int
RM_PresentationMode(void)
{
	return RM_PRES_STOCK;
}

static int
RM_EffectOverlaid(const cvar_t *cv)
{
	return (cv == r_metalfx) && now.denoiser && rm_rtfx_wanted() && !rm_rtfx_show_asked();
}

static float
RM_Effect(const cvar_t *cv)
{
	return RM_EffectOverlaid(cv) ? 3.0f : cv->value;
}

static void
RM_RTT_Reset(void)
{
}

static void
RM_RTT_EndFrame(void)
{
}

static void
RM_FX_Say(int ok, const char *line)
{
	(void)line;
	said += ok != 0;
}

static void
RM_FX_Notes(void)
{
}

float
rmb_fx_max_ratio(int mode)
{
	(void)mode;
	return RM_FX_RATIO_MAX;
}

void
rmb_fx_set_timing(int on)
{
	(void)on;
}

void
rmb_fx_unready(void)
{
}

int
rmb_fx_prepare(int mode, const rm_fx_size_t *s, float jx, float jy, int reset)
{
	prepares++;
	prep_mode = mode;
	prep_jx = jx;
	prep_jy = jy;
	prep_reset = reset;

	if ((mode == held) && ((mode == RM_FX_OFF) || rm_fx_same_size(s, &held_s)))
	{
		return mode != RM_FX_OFF;
	}

	frees += held != RM_FX_OFF;
	makes += mode != RM_FX_OFF;
	held = mode;

	if (s)
	{
		held_s = *s;
	}

	return mode != RM_FX_OFF;
}

#include "fxskip_body.c"

/* what a drawn frame leaves: compared between the two runs of a row */
typedef struct
{
	int path, scaled, held, makes, frees, mode, reset, said, fx_mode, iw, ih;
	unsigned n, resets;
	float jx, jy;
} frame_t;

static float org[3];
static rm_viewport_t view_out;

/* one frame as RI_BeginFrame to RI_EndFrame run it, with the world's view or without a view */
static void
frame(int drawn, int view, frame_t *f)
{
	static const refdef_t fd;
	const int m0 = makes, f0 = frees, s0 = said;
	rm_viewport_t in;
	float jitter[2] = { 0, 0 };
	int rw = 0, rh = 0;

	memset(f, 0, sizeof(*f));
	drawing = drawn;
	prep_mode = prep_reset = 0;
	prep_jx = prep_jy = 0.0f;
	fx_resets = 0;

	/* RI_RenderFrame asks for the path, RM_GB_Begin again, and then for the scaler */
	if (view && (RM_GB_Choose(&fd) != RM_GB_PATH_FORWARD))
	{
		f->path = RM_GB_Choose(&fd);
		f->scaled = RM_FX_Begin(&view_out, org, &rw, &rh, &in, jitter);
	}

	RM_FX_EndFrame();
	drawing = 0;
	f->held = held;
	f->makes = makes - m0;
	f->frees = frees - f0;
	f->mode = prep_mode;
	f->reset = prep_reset;
	f->said = said - s0;
	f->fx_mode = fx_mode;
	f->iw = rw;
	f->ih = rh;
	f->n = (unsigned)fx_state.n;
	f->resets = fx_resets;
	f->jx = jitter[0];
	f->jy = jitter[1];
}

static int
same_frame(const frame_t *a, const frame_t *b)
{
	return (a->path == b->path) && (a->scaled == b->scaled) && (a->held == b->held) && (a->makes == b->makes) &&
		(a->frees == b->frees) && (a->mode == b->mode) && (a->reset == b->reset) && (a->said == b->said) &&
		(a->fx_mode == b->fx_mode) && (a->iw == b->iw) && (a->ih == b->ih) && (a->n == b->n) &&
		(a->resets == b->resets) && (a->jx == b->jx) && (a->jy == b->jy);
}

static void
set(const setting_t *s)
{
	if (cv_fx.value != (float)s->fx)
	{
		cv_fx.value = (float)s->fx;
		cv_fx.modified = 1;
	}

	now = *s;
}

static void
start(const setting_t *s, unsigned has)
{
	fx_has = has;
	fx_families = RMB_FAMILY_BIT(9);
	fx_mode = fx_ran = fx_owed = held = RM_FX_OFF;
	fx_rt = -1;
	fx_interp = fx_view = 0;
	fx_read = 0.0f;
	prepares = makes = frees = said = 0;
	memset(&held_s, 0, sizeof(held_s));
	memset(&fx_state, 0, sizeof(fx_state));
	memset(&view_out, 0, sizeof(view_out));
	view_out.w = 5120;
	view_out.h = 2880;
	org[0] = org[1] = org[2] = 0.0f;
	cv_fx.value = (float)s->fx;
	cv_fx.modified = 1;
	now = *s;
}

/* three drawn frames of a, the change to b with the event, skipped frames, two drawn frames into out */
static void
run(const setting_t *a, const setting_t *b, unsigned has, int event, int skipped, int view, frame_t *out)
{
	frame_t f;
	rm_fx_size_t size;
	int i, was, asked;

	start(a, has);

	for (i = 0; i < 3; i++)
	{
		org[0] += 8.0f;
		frame(1, 1, &f);
	}

	set(b);
	org[0] += 8.0f;

	if (event == EVENT_CUT)
	{
		org[1] += 4096.0f;
	}
	else if (event == EVENT_MAP)
	{
		RM_FX_Reset();
	}
	else if (event == EVENT_SIZE)
	{
		view_out.w = 2560;
		view_out.h = 1440;
	}

	was = held;
	size = held_s;
	asked = prepares;

	for (i = 0; i < skipped; i++)
	{
		frame(0, view, &f);
		CHECK((f.makes == 0) && (f.frees == 0));   /* the skipped frame makes no scaler and frees none */
		CHECK((held == was) && rm_fx_same_size(&held_s, &size));
	}

	CHECK(prepares == asked);
	frame(1, 1, &out[0]);
	org[0] += 8.0f;
	frame(1, 1, &out[1]);
}

/* every setting before, every one after, by what the device has, the event, one or three frames skipped, with the view or without */
static void
test_table(void)
{
	static const unsigned hass[] = { RM_FX_HAS_ALL | RM_FX_HAS(RM_FX_OFF), RM_FX_HAS(RM_FX_OFF) | RM_FX_HAS(RM_FX_SPATIAL) };
	int i, j, h, event, skipped, view, kinds[RM_FX_DENOISED + 1] = { 0 }, k;

	for (h = 0; h < 2; h++)
	for (i = 0; i < 4 * 2 * EFFECTS; i++)
	for (j = 0; j < 4 * 2 * EFFECTS; j++)
	for (event = 0; event < EVENTS; event++)
	{
		const setting_t a = { i & 3, (i >> 2) & 1, i >> 3 }, b = { j & 3, (j >> 2) & 1, j >> 3 };
		frame_t want[2], got[2];

		snprintf(where, sizeof(where), "has %x event %d r_metalfx %d denoiser %d effect %d to %d %d %d, none skipped",
				hass[h], event, a.fx, a.denoiser, a.effect, b.fx, b.denoiser, b.effect);
		run(&a, &b, hass[h], event, 0, 1, want);

		for (skipped = 1; skipped <= 3; skipped += 2)
		for (view = 1; view >= 0; view--)
		{
			snprintf(where, sizeof(where), "has %x event %d r_metalfx %d denoiser %d effect %d to %d %d %d, skipped %d view %d",
					hass[h], event, a.fx, a.denoiser, a.effect, b.fx, b.denoiser, b.effect, skipped, view);
			run(&a, &b, hass[h], event, skipped, view, got);
			CHECK(same_frame(&got[0], &want[0]));   /* the change, the event's reset and the jitter are those of no skipped frame */
			CHECK(same_frame(&got[1], &want[1]));

			if ((i == j) && (event == EVENT_NONE))
			{
				CHECK((got[0].makes == 0) && (got[0].frees == 0));   /* the scaler held before the skipped frame is used */
				CHECK(got[0].reset == 0);                            /* with its history */
			}
			else if (got[0].scaled && (event != EVENT_NONE))
			{
				CHECK(got[0].reset == 1);   /* a reset asked for before or in a skipped frame is not lost */
			}
		}

		kinds[held]++;
	}

	/* the table held each scaler and none */
	where[0] = '\0';

	for (k = RM_FX_OFF; k <= RM_FX_DENOISED; k++)
	{
		CHECK(kinds[k] > 0);
	}
}

/* r_metalfx to 0 in a skipped frame: the scaler goes in the next drawn frame, also where that view takes the forward path */
static void
test_off(void)
{
	const setting_t on = { 3, 0, EFFECT_TRACED }, off = { 0, 0, EFFECT_NONE };
	frame_t f[2];

	snprintf(where, sizeof(where), "off");
	run(&on, &off, RM_FX_HAS_ALL | RM_FX_HAS(RM_FX_OFF), EVENT_NONE, 1, 1, f);
	CHECK((f[0].path == RM_GB_PATH_FORWARD) && (f[0].frees == 1) && (f[0].held == RM_FX_OFF));
	CHECK((f[1].frees == 0) && (f[1].held == RM_FX_OFF));
}

/* FIX533: frames of an open menu that show the kept view, with no scene, leave the scaler and its history to the next one */
static void
test_still(void)
{
	const setting_t s = { 2, 0, EFFECT_NONE };
	frame_t f;
	unsigned n;
	int i;

	snprintf(where, sizeof(where), "still");
	start(&s, RM_FX_HAS_ALL | RM_FX_HAS(RM_FX_OFF));

	for (i = 0; i < 3; i++)
	{
		frame(1, 1, &f);
	}

	n = f.n;

	for (i = 0; i < 5; i++)
	{
		RM_FX_Still(1);
		frame(1, 0, &f);
		CHECK((f.makes == 0) && (f.frees == 0));
	}

	frame(1, 1, &f);
	CHECK((f.reset == 0) && (f.n == n + 1));   /* the picture goes on settling */

	frame(1, 0, &f);
	frame(1, 1, &f);
	CHECK(f.reset == 1);                       /* the mark was for one frame */
}

/* a drawn frame without the world's view still ends the history (TASK111), and a skipped one after it does not give it back */
static void
test_no_view(void)
{
	const setting_t s = { 2, 0, EFFECT_NONE };
	frame_t f[2];
	int skipped;

	for (skipped = 0; skipped < 2; skipped++)
	{
		snprintf(where, sizeof(where), "a drawn frame with no view, %d skipped", skipped);
		start(&s, RM_FX_HAS_ALL | RM_FX_HAS(RM_FX_OFF));
		frame(1, 1, &f[0]);
		frame(1, 1, &f[0]);
		CHECK(f[0].reset == 0);
		frame(1, 0, &f[0]);

		if (skipped)
		{
			frame(0, 1, &f[0]);
		}

		frame(1, 1, &f[0]);
		CHECK(f[0].reset == 1);
		CHECK((f[0].makes == 0) && (f[0].frees == 0));
	}
}

int
main(void)
{
	test_table();
	test_off();
	test_no_view();
	test_still();
	printf("rm_fxskip_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
