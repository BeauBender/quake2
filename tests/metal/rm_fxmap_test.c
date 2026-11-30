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
 * (FIX234): RM_FX_MapLoaded (rm_fxscene.c). rm_fxscene.c does not build
 * for the host, so tests/check-ref-metal.sh copies the real text of
 * RM_FX_Sizes and RM_FX_MapLoaded (rm_fxscene.c) and of rm_view_rect
 * (rm_pure.c) into fxmap_body.c, which this file includes, over the real
 * rm_metalfx.c (the mode, the scale and the sizes). The back end is
 * recorded: with a scaler held, nothing is asked for (a scaler left from
 * an earlier map is the views' to keep or replace, as before FIX234);
 * with none held and a full-screen view, the mode and the sizes a
 * full-screen world view asks RM_FX_Begin for, made and left unprepared.
 * A mutant without the early return for a held scaler fails test_held.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_rtgate.h"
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
			printf("FAIL %s:%d %s: %s\n", __FILE__, __LINE__, __func__, #cond); \
		} \
	} while (0)

/* rm_fxscene.c's state that the copied text reads */
static cvar_t *r_metalfx;
static cvar_t *r_metalfx_scale;
static unsigned fx_has;
static unsigned fx_families;

/* the screen (vid) and the last frame's target (rmb_target_size) */
static struct
{
	int width, height;
} vid;

static int target_w, target_h;
static int presentation = RM_PRES_STOCK;
static int effect_on;   /* RM_FX_EffectOn: a ray-traced effect is wanted */
static int held;        /* rmb_fx_held */

/* what the copied text asked the back end for */
static int prepares, unreadies, prep_mode, prep_reset;
static rm_fx_size_t prep_s;
static float prep_jx, prep_jy;

float RM_Effect(const cvar_t *cv);
int RM_PresentationMode(void);

float
RM_Effect(const cvar_t *cv)
{
	return cv->value;
}

int
RM_PresentationMode(void)
{
	return presentation;
}

static int
RM_FX_EffectOn(void)
{
	return effect_on;
}

void
rmb_target_size(int *w, int *h)
{
	*w = target_w;
	*h = target_h;
}

float
rmb_fx_max_ratio(int mode)
{
	(void)mode;
	return RM_FX_RATIO_MAX;
}

int
rmb_fx_prepare(int mode, const rm_fx_size_t *s, float jx, float jy, int reset)
{
	prepares++;
	prep_mode = mode;
	prep_s = *s;
	prep_jx = jx;
	prep_jy = jy;
	prep_reset = reset;
	return 1;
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

static cvar_t metalfx = { "r_metalfx", "2", 2.0f };
static cvar_t fxscale = { "r_metalfx_scale", "0", 0.0f };

/* a 5120x2880 screen and drawable on an apple9 device with every scaler, r_metalfx v, nothing held */
static void
setup(float v)
{
	vid.width = target_w = 5120;
	vid.height = target_h = 2880;
	fx_has = RM_FX_HAS(RM_FX_OFF) | RM_FX_HAS(RM_FX_SPATIAL) | RM_FX_HAS(RM_FX_TEMPORAL) | RM_FX_HAS(RM_FX_DENOISED);
	fx_families = RMB_FAMILY_BIT(9);
	metalfx.value = v;
	fxscale.value = 0.0f;
	r_metalfx = &metalfx;
	r_metalfx_scale = &fxscale;
	presentation = RM_PRES_STOCK;
	effect_on = 0;
	held = 0;
	prepares = unreadies = 0;
	prep_mode = prep_reset = -1;
	memset(&prep_s, 0, sizeof(prep_s));
	prep_jx = prep_jy = -1.0f;
}

/* the sizes a full-screen world view at 5120x2880 asks for at r_metalfx_scale 0 on apple9: 1080 rows */
static int
full_screen_sizes(const rm_fx_size_t *s)
{
	return (s->iw == 1920) && (s->ih == 1080) && (s->ow == 5120) && (s->oh == 2880) && (s->ox == 0) && (s->oy == 0);
}

/* none held, full screen, the temporal scaler: made at the view's mode and sizes, with no jitter, and left unprepared */
static void
test_made(void)
{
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

	/* r_metalfx 3 with an effect wanted: the denoised scaler; without one, the temporal one */
	setup(3.0f);
	effect_on = 1;
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_DENOISED);
	setup(3.0f);
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
	CHECK(prep_mode == RM_FX_TEMPORAL);
}

/* a scaler held from an earlier map: nothing asked for, whatever mode and size the next views run */
static void
test_held(void)
{
	float v;

	for (v = 1.0f; v <= 3.0f; v += 1.0f)
	{
		setup(v);
		held = 1;
		effect_on = (v == 3.0f);
		RM_FX_MapLoaded();
		CHECK(prepares == 0);
		CHECK(unreadies == 0);
	}

	/* the first map makes it, the second finds it held and asks for nothing */
	setup(2.0f);
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
	held = 1;
	RM_FX_MapLoaded();
	CHECK(prepares == 1);
}

/* nothing made: every mode off, Retro, before the first frame (no target), no cvar yet */
static void
test_none(void)
{
	setup(0.0f);
	RM_FX_MapLoaded();
	CHECK(prepares == 0);

	setup(2.0f);
	presentation = RM_PRES_RETRO;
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

	/* the device lacks every scaler: r_metalfx 2 runs as off */
	setup(2.0f);
	fx_has = RM_FX_HAS(RM_FX_OFF);
	RM_FX_MapLoaded();
	CHECK(prepares == 0);
}

int
main(void)
{
	test_made();
	test_held();
	test_none();
	printf("rm_fxmap_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
