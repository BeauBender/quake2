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
 * The host test of who has the light in the air (TASK426): the real
 * RM_RTAir_Wanted over the real walk of the effect table (rm_rtfx.c with
 * the host's stubs in place of the other effects), and the map's lights,
 * which a level's load reads for it (rm_rtdata.c). Built by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/local.h"
#include "../../src/client/refresh/metal/header/rm_gbuf.h"
#include "../../src/client/refresh/metal/header/rm_rtfx.h"
#include "../../src/client/refresh/metal/header/rm_rtgate.h"
#include "../../src/client/refresh/metal/header/rm_rtair.h"
#include "../../src/client/refresh/metal/header/rm_dust.h"
#include "../../src/client/refresh/metal/header/rm_rtdata.h"
#include "../../src/client/refresh/metal/header/rm_rtdirscene.h"
#include "../../src/client/refresh/metal/header/rm_rtlights.h"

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

/* of rm_rtfx_host.h: what the other effects answer, and the air's own answer in the table's walk */
extern const char *rm_rtfx_host_yes;
extern char rm_rtfx_host_log[];
extern int (*rm_rtfx_host_air_wanted)(void);

refimport_t ri;
refdef_t r_newrefdef;
model_t *r_worldmodel;
unsigned d_8to24table[256];
static cvar_t zero, air = { .name = "r_rt_air" }, stats = { .name = "r_rt_stats" };
cvar_t *r_fullbright = &zero;
static int mode;

int RM_PresentationMode(void) { return mode; }
float RM_Effect(const cvar_t *cv) { return cv->value; }
int RM_RTDir_Active(void) { return 0; }
int RM_RTDir_Lend(void) { return 1; }
float R_MoodStrength(void) { return 0; }   /* TASK446: the mood is the Ray traced look's; this view is lent */
int rmb_rtair_open(char *err, size_t n) { (void)err; (void)n; return 1; }
void rmb_rtair_close(void) { }
void rmb_rtair_set_view(const mtl_rta_view_t *v, const float *mvp, const float *vp, const float *eye) { (void)v; (void)mvp; (void)vp; (void)eye; }
/* TASK443: the dust in that air has its own test (rm_dustscene_test.c) */
void RM_Dust_Init(void) { }
void RM_Dust_View(const rm_view_t *view, mtl_rta_view_t *a) { (void)view; (void)a; }
int rm_rt_wanted(float value, int raytracing) { return value && raytracing; }   /* as rm_rt.c's, which links more of the renderer */
int RM_SkyMeans(float (*mean)[3], int *have) { (void)mean; (void)have; return 0; }
void Com_Printf(const char *msg, ...) { (void)msg; }
void R_Printf(int level, const char *msg, ...) { (void)level; (void)msg; }

static cvar_t *
t_cvar(const char *name, const char *value, int flags)
{
	(void)value;
	(void)flags;
	return !strcmp(name, "r_rt_air") ? &air : (!strcmp(name, "r_rt_stats") ? &stats : &zero);
}

static int
t_load(const char *name, void **buf)
{
	(void)name;
	*buf = NULL;
	return -1;
}

/* the air is wanted in this look with these other effects wanted; the walk over the whole table says so too, and ends */
static int
wanted(int look, const char *others)
{
	int r;

	mode = look;
	rm_rtfx_host_yes = others;
	rm_rtfx_host_log[0] = '\0';
	r = RM_RTAir_Wanted();
	/* it asked the others alone, never itself */
	CHECK(!strstr(rm_rtfx_host_log, "air:wanted"));
	rm_rtfx_host_log[0] = '\0';
	CHECK(rm_rtfx_wanted() == (r || others[0]));
	return r;
}

/* whether a level loaded in this look leaves its lights for the air */
static int
lights(int look, const void *file, const dheader_t *h)
{
	const char *map = NULL;
	const rm_rtl_lights_t *l;

	mode = look;
	RM_RTD_BrushLoaded("maps/room.bsp", file, h);
	l = RM_RTD_Lights(&map);
	return l && (l->nlights == 1) && !strcmp(map, "maps/room.bsp");
}

int
main(void)
{
	static const char *const one[] = { "shadows:wanted", "sun:wanted", "ao:wanted", "water:wanted" };
	static const char ents[] = "{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"light\"\n\"origin\" \"0 0 64\"\n\"light\" \"300\"\n}\n";
	rmb_caps_t caps = { 0 };
	dheader_t h;
	int i;

	ri.Cvar_Get = t_cvar;
	ri.FS_LoadFile = t_load;
	rm_rtfx_host_air_wanted = RM_RTAir_Wanted;
	caps.raytracing = 1;
	RM_RTAir_Init(&caps);
	air.value = 1;

	/* Enhanced as the presets and the menu write it: the stock look with a ray-traced layer on */
	for (i = 0; i < 4; i++)
	{
		CHECK(wanted(RM_PRES_STOCK, one[i]));
		CHECK(!wanted(RM_PRES_RETRO, one[i]));
	}

	CHECK(!wanted(RM_PRES_STOCK, "") && !wanted(RM_PRES_RETRO, ""));
	CHECK(wanted(RM_PRES_ENHANCED, "") && wanted(RM_PRES_RTPRIMARY, ""));
	air.value = 0;
	CHECK(!wanted(RM_PRES_ENHANCED, "") && !wanted(RM_PRES_STOCK, one[0]) && !wanted(RM_PRES_RTPRIMARY, "direct:wanted"));

	/* a device without ray tracing */
	caps.raytracing = 0;
	RM_RTAir_Init(&caps);
	air.value = 1;
	CHECK(!wanted(RM_PRES_ENHANCED, "") && !wanted(RM_PRES_STOCK, one[0]));

	/* the lights are read at the load in every look that the air can be turned on in later; Retro has none */
	memset(&h, 0, sizeof(h));
	h.lumps[LUMP_ENTITIES].filelen = sizeof(ents);
	CHECK(lights(RM_PRES_STOCK, ents, &h));
	CHECK(lights(RM_PRES_ENHANCED, ents, &h));
	CHECK(lights(RM_PRES_RTPRIMARY, ents, &h));
	CHECK(!lights(RM_PRES_RETRO, ents, &h));

	printf("rm_rtairscene_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
