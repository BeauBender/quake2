/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * How many samples a pixel of the 3D view has (r_msaa_samples, TASK360) on
 * the host: the whole table of rm_msaa_samples, and the renderer's own
 * rm_msaa.c over a back end that writes down what it is asked for, for each
 * look, layer and setting that a view can have. Run by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>

#include "header/local.h"
#include "header/rm_gbufscene.h"
#include "header/rm_rtfx.h"
#include "header/rm_rtgate.h"
#include "common/mtl_bloom_math.h"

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

/* ---- the renderer and its back end, as rm_msaa.c sees them ---- */

refimport_t ri;
static cvar_t t_cvar;
static char said[1024];
static int lines, look, traced, hdr, failed, refuse, opened, opens, drops;
static float bloom;
static unsigned device;

static cvar_t *
t_cvar_get(const char *name, const char *value, int flags)
{
	CHECK(!strcmp(name, "r_msaa_samples") && !strcmp(value, "0") && (flags == CVAR_ARCHIVE));
	return &t_cvar;
}

static void
t_vprintf(int level, const char *fmt, va_list ap)
{
	CHECK(level == PRINT_ALL);
	vsnprintf(said, sizeof(said), fmt, ap);
	lines++;
}

void
R_Printf(int level, const char *msg, ...)
{
	va_list ap;

	va_start(ap, msg);
	t_vprintf(level, msg, ap);
	va_end(ap);
}

void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

int RM_PresentationMode(void) { return look; }
int rm_rtfx_wanted(void) { return traced; }
int rmb_hdr_on(void) { return hdr; }
float R_BloomStrength(const refdef_t *fd) { (void)fd; return bloom; }
unsigned rmb_msaa_counts(void) { return device; }
int rmb_msaa_failed(void) { return failed; }
void rmb_msaa_drop(void) { drops++; }

int
rmb_msaa_open(int samples)
{
	opened = samples;
	opens++;
	failed = refuse;
	return !failed;
}

/* ---- the rule ---- */

#define BIT(n) (1u << (n))

/* every asked count against every set of counts a GPU can have, without anything in the way */
static void
counts(void)
{
	static const float none[] = { 0, -0.0f, 1, 1.99f, -1, -4, -1e9f, -INFINITY, NAN };
	unsigned have, why;
	int i, n, want;

	for (i = 0; i < (int)(sizeof(none) / sizeof(none[0])); i++)
	{
		CHECK((rm_msaa_samples(none[i], ~0u, 0, &why) == 0) && !why);
		CHECK((rm_msaa_samples(none[i], ~0u, RM_MSAA_VIEW, &why) == 0) && !why);   /* nobody asked: nothing is said */
	}

	/* the sets of 2, 4, 8 and 16 with 1 in each, as a GPU has it, or without */
	for (have = 0; have < 32; have++)
	{
		const unsigned set = (have & 1) * BIT(1) + ((have >> 1) & 1) * BIT(2) + ((have >> 2) & 1) * BIT(4) +
			((have >> 3) & 1) * BIT(8) + ((have >> 4) & 1) * BIT(16);

		for (n = 2; n <= 40; n++)
		{
			for (want = (n < 31) ? n : 31; (want > 1) && !(set & BIT(want)); want--)
			{
			}

			want = (want > 1) ? want : 0;
			CHECK(rm_msaa_samples((float)n, set, 0, &why) == want);
			CHECK(why == ((want == n) ? 0 : (want ? RM_MSAA_LOWER : RM_MSAA_ABSENT)));
		}
	}

	/* a GPU with 2 and 4, as Apple's are */
	CHECK((rm_msaa_samples(8, BIT(1) | BIT(2) | BIT(4), 0, &why) == 4) && (why == RM_MSAA_LOWER));
	CHECK((rm_msaa_samples(3, BIT(1) | BIT(2) | BIT(4), 0, &why) == 2) && (why == RM_MSAA_LOWER));
	CHECK((rm_msaa_samples(1e9f, BIT(1) | BIT(2) | BIT(4), 0, &why) == 4) && (why == RM_MSAA_LOWER));
	CHECK((rm_msaa_samples(INFINITY, BIT(1) | BIT(2) | BIT(4), 0, &why) == 4) && (why == RM_MSAA_LOWER));
	CHECK((rm_msaa_samples(31, BIT(31), 0, &why) == 31) && !why);
	CHECK((rm_msaa_samples(3, BIT(4), 0, &why) == 0) && (why == RM_MSAA_ABSENT));
}

/* every set of things in the way: no samples, and one reason, which has its words but for the menu's */
static void
in_the_way(void)
{
	unsigned view, why, bit;
	const char *words[16];
	int n = 0, i;

	for (view = 1; view <= RM_MSAA_VIEW; view++)
	{
		for (i = 2; i <= 4; i += 2)
		{
			CHECK(rm_msaa_samples((float)i, BIT(2) | BIT(4), view, &why) == 0);
			CHECK(why && !(why & (why - 1)) && (why & view));
			CHECK((view & RM_MSAA_MENU) ? (why == RM_MSAA_MENU) : (rm_msaa_why(why) != NULL));
		}
	}

	CHECK((rm_msaa_samples(4, BIT(4), ~RM_MSAA_VIEW, &why) == 4) && !why);   /* a bit that is none of them */
	CHECK(!rm_msaa_why(0) && !rm_msaa_why(RM_MSAA_MENU) && !rm_msaa_why(RM_MSAA_ABSENT << 1));

	for (bit = RM_MSAA_FAILED; bit <= RM_MSAA_ABSENT; bit <<= 1)
	{
		words[n++] = rm_msaa_why(bit);
		CHECK(words[n - 1] != NULL);

		for (i = 0; i < n - 1; i++)
		{
			CHECK(strcmp(words[i], words[n - 1]));
		}
	}
}

/* ---- the renderer's start, and a view ---- */

static refdef_t world;

static void
start(float value)
{
	look = RM_PRES_STOCK;
	traced = hdr = failed = refuse = lines = drops = 0;
	opened = opens = 0;
	bloom = 0;
	said[0] = '\0';
	t_cvar.value = value;
	device = BIT(1) | BIT(2) | BIT(4);
	RM_MSAA_Init();
}

static void
starts(void)
{
	static const struct
	{
		float asked;
		int want, lines;
	} t[] = { { 0, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 }, { NAN, 0, 0 }, { 2, 2, 0 }, { 4, 4, 0 }, { 3, 2, 1 }, { 8, 4, 1 }, { 1e9f, 4, 1 } };
	int i, k;

	for (i = 0; i < (int)(sizeof(t) / sizeof(t[0])); i++)
	{
		start(t[i].asked);
		CHECK((opened == t[i].want) && (opens == (t[i].want != 0)));   /* pipelines for what was asked for, and for 0 none */
		CHECK(lines == t[i].lines);

		for (k = 0; k < 3; k++)
		{
			t_cvar.value = 4 - t[i].want;   /* read as the renderer starts, not for a view */
			CHECK(RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == t[i].want);
		}

		CHECK(lines == t[i].lines);   /* one line, not one a frame */
		CHECK(drops == 0);
	}

	start(8);
	CHECK(!strcmp(said, "ref_metal: r_msaa_samples 8: the GPU lacks that count, the 3D view has 4\n"));
	device = BIT(1);
	t_cvar.value = 4;
	RM_MSAA_Init();
	CHECK(!strcmp(said, "ref_metal: r_msaa_samples 4: the GPU has no such count, the 3D view has 0\n"));
	CHECK(RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == 0);
	CHECK(lines == 2);
}

/* a view that has the one thing in the way: no samples, its reason once, and the targets go; afterwards it has them again */
static void
without(void (*set)(int on), int path, const char *words)
{
	char line[256];
	int k;

	start(4);
	snprintf(line, sizeof(line), "ref_metal: r_msaa_samples is off for this view: %s\n", words);

	for (k = 1; k <= 3; k++)
	{
		if (set)
		{
			set(1);
		}

		CHECK(RM_MSAA_View(&world, path) == 0);
		CHECK((lines == 1) && !strcmp(said, line));
		CHECK(drops == k);

		if (set)
		{
			set(0);
		}

		CHECK(RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == 4);
		CHECK((lines == 1) && (drops == k));
	}
}

static void set_rtprimary(int on) { look = on ? RM_PRES_RTPRIMARY : RM_PRES_STOCK; }
static void set_retro(int on) { look = on ? RM_PRES_RETRO : RM_PRES_STOCK; }
static void set_layer(int on) { traced = on; }   /* r_presentation stays 0: as the menu writes Enhanced */
static void set_bloom(int on) { bloom = on ? 0.5f : 0; }
static void set_hdr(int on) { hdr = on; }
static void set_failed(int on) { failed = on; }

static void
views(void)
{
	without(set_rtprimary, RM_GB_PATH_GBUFFER, "the Ray traced look is on");
	without(set_retro, RM_GB_PATH_MOTION, "the Retro look is on");
	without(set_layer, RM_GB_PATH_GBUFFER, "a ray-traced layer is on");
	without(set_layer, RM_GB_PATH_FORWARD, "a ray-traced layer is on");   /* a sun without a sky on the map */
	without(NULL, RM_GB_PATH_GBUFFER, "the G-buffer is drawn");
	without(NULL, RM_GB_PATH_MOTION, "a MetalFX scaler or r_rt_motion is on");
	without(set_bloom, RM_GB_PATH_FORWARD, "r_bloom is on");
	without(set_hdr, RM_GB_PATH_FORWARD, "r_hdr is on");
	without(set_failed, RM_GB_PATH_FORWARD, "its pipelines or targets could not be made");

	/*
	 * the models' glow (r_md5_glow, TASK424) is drawn by mtl_bloom_look: no such look has samples, but Enhanced with
	 * no layer wanted, whose glow is drawn with them (the probe's)
	 */
	{
		int glows;

		start(4);

		for (look = RM_PRES_STOCK; look < RM_PRES_COUNT; look++)
		{
			for (traced = 0; traced < 2; traced++)
			{
				glows = mtl_bloom_look(look == RM_PRES_ENHANCED, look == RM_PRES_RTPRIMARY, look == RM_PRES_RETRO, traced);
				CHECK((RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == 4) ==
					(!traced && ((look == RM_PRES_STOCK) || (look == RM_PRES_ENHANCED))));
				CHECK(!glows || traced || (look == RM_PRES_RTPRIMARY) || (look == RM_PRES_ENHANCED));
			}
		}
	}

	/* the player model of a menu, a second view of the frame: no samples, no word, and the world keeps its targets */
	start(4);
	world.rdflags = RDF_NOWORLDMODEL;
	CHECK(RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == 0);
	world.rdflags = RDF_UNDERWATER | RDF_IRGOGGLES;
	CHECK(RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == 4);
	world.rdflags = 0;
	CHECK((lines == 0) && (drops == 0));

	/* a server that switches what it can, every frame: each reason is said once in a start, and again after the next */
	{
		int k, first = 0;

		for (k = 0; k < 200; k++)
		{
			traced = k & 1;
			bloom = (float)((k >> 1) & 1);
			hdr = (k >> 2) & 1;
			RM_MSAA_View(&world, RM_GB_PATH_FORWARD);
			first = (k == 7) ? lines : first;
		}

		CHECK((first == 3) && (lines == 3));
		traced = hdr = 0;
		bloom = 0;
		RM_MSAA_Init();
		traced = 1;
		RM_MSAA_View(&world, RM_GB_PATH_FORWARD);
		CHECK(lines == 4);
	}

	/* the pipelines were not built */
	start(4);
	refuse = 1;
	RM_MSAA_Init();
	CHECK(RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == 0);
	CHECK(RM_MSAA_View(&world, RM_GB_PATH_FORWARD) == 0);
	CHECK(lines == 1);

	/* at 0 no view asks for anything or says anything, whatever it has */
	start(0);
	traced = hdr = 1;
	CHECK(RM_MSAA_View(&world, RM_GB_PATH_GBUFFER) == 0);
	CHECK((lines == 0) && (drops == 0) && !opens);
}

int
main(void)
{
	ri.Cvar_Get = t_cvar_get;
	counts();
	in_the_way();
	starts();
	views();
	printf("rm_msaa_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
