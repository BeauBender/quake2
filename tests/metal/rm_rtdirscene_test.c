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
 * The host test of what the direct light's view is handed over with
 * (rm_rtdirscene.c whole, over the real rm_rtdir.c): with the tone pass
 * refused, or r_rt_adapt_contrast 0, r_rt_adapt and r_rt_live leave no
 * trace in the view, the moving lights, the brightness or the measure
 * (TASK433), and the brightness that the particles ask for is that of the
 * view in force or none (TASK428); and the line of a direct light that cannot be opened for the
 * air (TASK426). The back end is played here. Built by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/local.h"
#include "../../src/client/refresh/metal/header/rm_gbufscene.h"
#include "../../src/client/refresh/metal/header/rm_rtaoscene.h"
#include "../../src/client/refresh/metal/header/rm_rtair.h"
#include "../../src/client/refresh/metal/header/rm_rtdata.h"
#include "../../src/client/refresh/metal/header/rm_rtdir.h"
#include "../../src/client/refresh/metal/header/rm_rtdirscene.h"
#include "../../src/client/refresh/metal/header/rm_rtgate.h"
#include "../../src/client/refresh/metal/header/rm_rtsunscene.h"
#include "../../src/client/refresh/metal/header/rm_screenlight.h"

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

refimport_t ri;
refdef_t r_newrefdef;
model_t *r_worldmodel;
unsigned d_8to24table[256];
image_t gltextures[MAX_GLTEXTURES];
static cvar_t cvs[64];
static int ncvs;
static cvar_t zero, one = { .value = 1 }, near_z = { .value = 4 };
cvar_t *r_fullbright = &zero, *r_modulate = &one, *gl_znear = &near_z, *r_drawentities = &one;

/* what the back end was handed for one view */
typedef struct
{
	rm_rtdir_view_t view;
	rm_rtdir_dlight_t dl, dls[3];
	int ndl, live, metered;
	float meter_k, bright, sun[3], exposure;
	float glass, glass_bright;   /* TASK450: rmb_rtdir_set_glass */
} handed_t;

static handed_t got;
static int refuse_open, refuse_tone, lines;
static char line[256];
static float mean_now;

int RM_PresentationMode(void) { return RM_PRES_RTPRIMARY; }
float RM_Effect(const cvar_t *cv) { return cv->value; }
int RM_RTAir_Wanted(void) { return 1; }
const rm_rtl_lights_t *RM_RTD_Lights(const char **map) { *map = NULL; return NULL; }
const rm_rtl_emitters_t *RM_RTD_Emitters(const char **map) { *map = NULL; return NULL; }
const rm_rtt_view_t *RM_RTT_ViewFor(const rm_view_t *v) { (void)v; return NULL; }
int RM_SkyMeans(float (*mean)[3], int *have) { memset(mean, 0, 6 * sizeof(*mean)); memset(have, 0, 6 * sizeof(*have)); return 0; }
void RM_GB_TargetSize(int *w, int *h) { *w = 64; *h = 48; }
void Com_Printf(const char *msg, ...) { (void)msg; }

static float mood_now;      /* the mood's strength (TASK446), 0 but in moving_lights */

/* no screens (TASK455) and no map to stand in: none of them is what is asked here */
float R_MoodStrength(void) { return mood_now; }
void RM_ScreenLight_Init(void) { }
void RM_Caustic_Init(void) { }
void RM_Caustic_Map(void) { }
void RM_Caustic_View(const rm_view_t *view) { (void)view; }
void RM_Gloss_Map(void) { }
void RM_Gloss_View(float head, float top) { (void)head; (void)top; }
int RM_ScreenLight_On(void) { return 0; }
long RM_ScreenLight_Gather(const model_t *wm, rm_rtdir_light_t *l, long have, long cap) { (void)wm; (void)l; (void)have; (void)cap; return 0; }
void RM_ScreenLight_Styles(float *styles, float exposure) { (void)styles; (void)exposure; }
mleaf_t *Mod_PointInLeaf(const vec3_t p, mnode_t *node) { (void)p; (void)node; return NULL; }

void
RM_RTSun_Primary(float *dir, float *sun)
{
	dir[0] = dir[1] = 0;
	dir[2] = 1;
	sun[0] = 0.2f;
	sun[1] = sun[2] = 0.1f;
}

void
R_Printf(int level, const char *msg, ...)
{
	(void)level;
	lines++;
	snprintf(line, sizeof(line), "%s", msg);
}

int
rmb_rtdir_open(char *err, size_t n)
{
	snprintf(err, n, "no such pass");
	return !refuse_open;
}

void rmb_rtdir_close(void) { }
int rmb_rtdir_set_lights(const rm_rtdir_light_t *l, long n) { (void)l; (void)n; return 1; }
int rmb_rtdir_set_self(const unsigned *t, unsigned long n) { (void)t; (void)n; return 1; }
int rmb_rtdir_set_bounce(const unsigned *t, unsigned long n, int lmtex) { (void)t; (void)n; (void)lmtex; return 1; }
void rmb_rtdir_set_dlights(const rm_rtdir_dlight_t *d, int n) { CHECK((n >= 1) && (n <= 3)); got.ndl = n; memcpy(got.dls, d, (size_t)n * sizeof(*d)); got.dl = d[0]; }
int rmb_rtdir_prepare(unsigned long w, unsigned long h) { (void)w; (void)h; return 1; }
int rmb_rtdir_temporal(const rm_rtt_view_t *t, unsigned long w, unsigned long h) { (void)t; (void)w; (void)h; return 0; }
int rmb_rtdir_set_tone(float contrast, unsigned long w, unsigned long h) { return (contrast > 0) && (w == 64) && (h == 48) && !refuse_tone; }
int rmb_rtdir_stats(rm_rtdir_stats_t *s, int cap) { (void)s; (void)cap; return 0; }
void rmb_rtdir_lend(void) { }
void rmb_rtdir_set_room(unsigned long n) { (void)n; }

static int hits_models;
int RM_RT_HitsModels(void) { return hits_models; }   /* TASK448 */

void
rmb_rtdir_set_glass(float strength, float bright)
{
	got.glass = strength;
	got.glass_bright = bright;
}

void
rmb_rtdir_set_view(const rm_rtdir_view_t *v, const float *styles)
{
	(void)styles;

	if (v)
	{
		got.view = *v;
	}
}

int
rmb_rtdir_set_live(const mtl_rtlive_t *k, unsigned long w, unsigned long h)
{
	(void)w;
	(void)h;
	got.live = k != NULL;
	return got.live;
}

void
rmb_rtdir_set_plain(float exposure, const float *sun, float bright)
{
	got.exposure = exposure;
	memcpy(got.sun, sun, sizeof(got.sun));
	got.bright = bright;
}

int
rmb_rtdir_meter(float k, float *mean)
{
	got.metered++;
	got.meter_k = k;
	*mean = mean_now;
	return (k > 0) && (mean_now > 0);
}

static cvar_t *
t_cvar(const char *name, const char *value, int flags)
{
	int i;

	(void)flags;

	for (i = 0; i < ncvs; i++)
	{
		if (!strcmp(cvs[i].name, name))
		{
			return &cvs[i];
		}
	}

	CHECK(ncvs < 64);
	cvs[ncvs].name = (char *)name;
	cvs[ncvs].value = (float)atof(value);
	return &cvs[ncvs++];
}

/* frame: one more view with the two switches and the contrast, and what was handed over for it */
static handed_t
frame(float adapt, float live, float contrast)
{
	static rm_view_t view;
	static const float eye[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	static dlight_t dl = { .origin = { 0, 0, 0 }, .color = { 1, 0.5f, 0.25f }, .intensity = 350 };

	t_cvar("r_rt_adapt", "0", 0)->value = adapt;
	t_cvar("r_rt_live", "0", 0)->value = live;
	t_cvar("r_rt_adapt_contrast", "0", 0)->value = contrast;
	t_cvar("r_rt_direct_exposure", "0", 0)->value = 1;
	t_cvar("r_rt_direct_seed", "0", 0)->value = 1;   /* the noise of every view alike, so that two can be compared */
	r_newrefdef.dlights = &dl;
	r_newrefdef.num_dlights = 1;
	r_newrefdef.time += 0.1f;
	memcpy(view.proj, eye, sizeof(eye));
	memcpy(view.world, eye, sizeof(eye));
	view.vp = (rm_viewport_t){ .w = 64, .h = 48 };
	memset(&got, 0, sizeof(got));
	RM_RTDir_Frame(&r_newrefdef, 1);
	CHECK(RM_RTDir_Active());
	CHECK(RM_RTDir_Bright() == 0);   /* not before this frame has a view: the one before it is no longer in force */
	CHECK(RM_RTDir_LiveLift() == 0);   /* FIX585: nor the scale of the light that walls gave back in it */
	RM_RTDir_View(&view);
	return got;
}

/*
 * moving_lights: the lights of one view with r_rt_live at the mood's
 * strength, the same moment each time: an explosion (0), a shot (1) and a
 * laser (2)
 */
static handed_t
moving_lights(const rm_view_t *view, float mood)
{
	static dlight_t dl[2] = { { .origin = { 0, 0, 0 }, .color = { 1, 0.5f, 0.5f }, .intensity = 350 },
		{ .origin = { 90, 0, 0 }, .color = { 1, 1, 0 }, .intensity = 200 } };
	static entity_t beam = { .origin = { 0, 64, 0 }, .oldorigin = { 300, 64, 0 }, .frame = 4, .flags = RF_BEAM };
	int i;

	for (i = 0; i < 256; i++)
	{
		d_8to24table[i] = 0xff0000ff;
	}

	r_newrefdef.dlights = dl;
	r_newrefdef.num_dlights = 2;
	r_newrefdef.entities = &beam;
	r_newrefdef.num_entities = 1;
	r_newrefdef.time = 1;
	mood_now = mood;
	memset(&got, 0, sizeof(got));
	RM_RTDir_Frame(&r_newrefdef, 1);
	RM_RTDir_View(view);
	mood_now = 0;
	r_newrefdef.num_entities = 0;
	return got;
}

static int
near_to(float a, float b)
{
	return fabsf(a - b) < 0.001f * (1 + fabsf(b));
}

/* TASK446: with the mood an explosion, a shot and a laser each have mtl_mood_share of their light, and less of r_rt_live_reach */
static void
mood_moving(const rm_view_t *view)
{
	const float s = 0.75f, share = powf(0.5f, s), reach = t_cvar("r_rt_live_reach", "0", 0)->value;
	const float less = 1 + (reach - 1) * (1 + (0.3f - 1) * s), size = 200.0f / 350.0f;
	const handed_t a = moving_lights(view, 0), b = moving_lights(view, s);
	int i, k;

	CHECK((a.ndl == 3) && (b.ndl == 3) && (reach > 1.5f));
	CHECK((a.dls[0].color[3] > 0) && (a.dls[1].color[3] == MTL_RTSHOT) && (a.dls[2].color[3] < 0));   /* a ball of fire, a point, a tube */

	for (i = 0; i < 3; i++)
	{
		CHECK(a.dls[i].color[0] > 0.1f);

		for (k = 0; k < 3; k++)
		{
			CHECK(near_to(b.dls[i].color[k], share * a.dls[i].color[k]));
			CHECK(b.dls[i].pos[k] == a.dls[i].pos[k]);
		}
	}

	/* how far each reaches: the setting's stretch at its share; a laser's reach is its own and takes none of it */
	CHECK(near_to(a.dls[0].pos[3], 350 * reach) && near_to(b.dls[0].pos[3], 350 * less));
	CHECK(near_to(a.dls[1].pos[3], 200 * (1 + (reach - 1) * size * size)) && near_to(b.dls[1].pos[3], 200 * (1 + (less - 1) * size * size)));
	CHECK(b.dls[2].pos[3] == a.dls[2].pos[3]);
}

int
main(void)
{
	static rm_world_t world;
	static model_t map;
	static rmb_caps_t caps;
	static rm_view_t lent = { .vp = { .w = 64, .h = 48 }, .proj = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };
	handed_t plain, h;
	int i;

	ri.Cvar_Get = t_cvar;
	caps.raytracing = 1;
	map.world = &world;
	strcpy(map.name, "maps/a.bsp");
	r_worldmodel = &map;
	RM_RTDir_Init(&caps);
	t_cvar("r_rt_direct", "0", 0)->value = 1;

	/* a direct light that the air cannot have: one line, once */
	refuse_open = 1;
	lines = 0;
	CHECK(!RM_RTDir_Lend() && (lines == 1) && strstr(line, "no light in the air"));
	CHECK(!RM_RTDir_Lend() && (lines == 1));
	refuse_open = 0;
	RM_RTDir_Shutdown();
	RM_RTDir_Init(&caps);

	/* with both off, and the measures of before dropped */
	t_cvar("r_rt_glass", "0", 0)->value = 2;
	plain = frame(0, 0, 1.2f);
	CHECK((plain.glass == 2) && (plain.glass_bright == 1));   /* TASK450: the glass's strength, and no head room to take out */
	CHECK(!plain.live && (plain.bright == 1) && (plain.metered == 1) && (plain.meter_k == 0) && (plain.view.bounce[1] == 0));
	CHECK(RM_RTDir_Bright() == 0);

	/* both on, the light measured at a mean of 0.1: brighter, with the head room, the lights and the sun of their own */
	mean_now = 0.1f;

	for (i = 0; i < 3; i++)
	{
		h = frame(1, 1, 1.2f);
	}

	CHECK(h.live && (h.bright > 1.1f) && (h.meter_k > 0) && (h.view.bounce[1] > 0) && (h.dl.pos[3] > plain.dl.pos[3]));
	CHECK((h.view.sun[0] * MTL_RTEXP_HEAD / h.bright > 2 * plain.view.sun[0]) && !memcmp(h.sun, plain.sun, sizeof(h.sun)));

	/* the particles take the brightness that the view was handed over with (TASK428) */
	CHECK(RM_RTDir_Bright() == h.bright);

	/* TASK448: the view says whether the models have rows in the frame's table, 1 or 0 and no brightness in it */
	CHECK((plain.view.sky[3] == 0) && (h.view.sky[3] == 0));
	hits_models = 1;
	h = frame(1, 1, 1.2f);
	CHECK(h.view.sky[3] == 1);
	hits_models = 0;
	h = frame(1, 1, 1.2f);
	CHECK(h.view.sky[3] == 0);

	/* and the glass of a monitor the same one, once (TASK450) */
	CHECK((h.glass == 2) && (h.glass_bright == h.bright));

	/* no tone pass, whatever refuses it: the view of both off, and the air before it too */
	for (i = 0; i < 2; i++)
	{
		refuse_tone = !i;
		h = frame(1, 1, i ? 0 : 1.2f);
		CHECK(!memcmp(&h.view, &plain.view, sizeof(h.view)) && !memcmp(&h.dl, &plain.dl, sizeof(h.dl)));
		CHECK(!h.live && (h.bright == 1) && (h.metered == 1) && (h.meter_k == 0) && (h.exposure == plain.exposure));
		CHECK((h.glass == 2) && (h.glass_bright == 1));
		CHECK(RM_RTDir_Bright() == 0);
	}

	/* a shot has gl1's light to the bit with both off, and one that ends softly (TASK433) with either on */
	h = frame(1, 0, 1.2f);
	CHECK((plain.dl.color[3] == 0) && (h.dl.color[3] == MTL_RTSHOT) && (h.dl.pos[3] == plain.dl.pos[3]) && !memcmp(h.dl.color, plain.dl.color, 3 * sizeof(float)));

	/* the live light alone has no brightness to follow; and a view that is lent to the air (Enhanced) has none, whatever is set */
	h = frame(0, 1, 1.2f);
	CHECK(h.live && (RM_RTDir_Bright() == 0));
	/* FIX585: what a model's view asks for: with r_rt_live the returned light's scale over the stock bounce's, r_rt_live_scale */
	CHECK(near_to(RM_RTDir_LiveLift(), t_cvar("r_rt_live_scale", "5", 0)->value) && (RM_RTDir_LiveLift() > 1));
	mood_moving(&lent);   /* a view of the Ray traced look: the direct light is still on, and it is lent to nobody */
	frame(0, 0, 1.2f);
	CHECK(RM_RTDir_LiveLift() == 0);   /* FIX585: a view with neither switch keeps none of the scale of the one before */
	frame(1, 0, 1.2f);
	CHECK(RM_RTDir_Bright() > 0);
	CHECK(RM_RTDir_LiveLift() == 0);   /* FIX585: without r_rt_live there is none, and the one of the view before is gone */
	t_cvar("r_rt_direct", "0", 0)->value = 0;
	RM_RTDir_Frame(&r_newrefdef, 1);
	CHECK(!RM_RTDir_Active() && RM_RTDir_Lend());
	RM_RTDir_View(&lent);
	CHECK(RM_RTDir_Bright() == 0);

	/* TASK450: no glass mirrors in a view that is lent, whatever is set */
	memcpy(lent.world, lent.proj, sizeof(lent.world));
	got.glass = 2;
	RM_RTDir_View(&lent);
	CHECK((got.glass == 0) && (RM_RTDir_Bright() == 0));

	printf("rm_rtdirscene_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
