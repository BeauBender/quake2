/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The rounds of "measure speed" (src/client/menu/gfxrounds.c, TASK411),
 * played through with the times that were measured on four devices
 * (docs/runbook/TASK374.md, TASK401.md, TASK404.md). What a preset ought
 * to get is worked out from those times here, not by the code under test.
 *
 * =======================================================================
 */

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "test.h"
#include "../../src/client/menu/header/vidrules.h"
#include "../../src/client/menu/header/gfxrounds.h"

/* the looks of vidrules.c, by their places in the table (gfxrounds_the_looks_are_these) */
enum { R_FULL, R_34, R_23, R_HALF, E_FULL, E_34, E_23, E_HALF, STOCK, LOOKS };

#define ALL_RUN ((1u << LOOKS) - 1)
#define NO_ALL_LIGHT (ALL_RUN & ~0xfu)
#define UNKNOWN_GPU "9 Apple A99 GPU"	/* no row: a guess */

typedef struct
{
	const char *gpu;
	int w, h;
	double fps[LOOKS];
	int right[VIDGFX_COUNT];	/* Performance, Balanced, Quality without HDR, by those rates */
	int rounds;     /* with no preset in use, no row and no HDR */
} device_t;

/* frames a second, demo1, HDR off. A Ray traced look that was not timed has the rate of one that draws less, so it is no
   faster than that: 1/2 on the M1 Max has the rate of 0.34 */
static const device_t devices[] = {
	{ "10 Apple M6", 5120, 2880, { 2.5, 4.4, 5.5, 9.6, 34.0, 39.6, 46, 65, 1525 }, { STOCK, E_HALF, E_FULL }, 2 },
	{ "7 Apple M1 Max", 3456, 2234, { 12.7, 12.7, 12.7, 12.7, 33.4, 45.1, 54.0, 81.4, 3406 }, { STOCK, E_HALF, E_FULL }, 2 },
	{ "9 Apple M4 GPU", 2384, 1610, { 13.3, 13.3, 13.3, 13.3, 46.6, 59.8, 71.8, 104.2, 119.7 }, { STOCK, E_23, E_FULL }, 4 },
	{ "9 Apple A17 Pro GPU", 2442, 1230, { 5.5, 5.5, 5.5, 5.5, 18.2, 18.5, 24.8, 58.9, 115.7 }, { STOCK, STOCK, E_HALF }, 2 },
};
#define DEVICES (int)(sizeof(devices) / sizeof(devices[0]))

/* one play of the rounds: what the device really takes, and what became of it */
typedef struct
{
	gfxrounds_t in;
	gfxtimes_t t;
	double ms[2][LOOKS];    /* without HDR and with it */
	double noise[GFXROUNDS_MOST];	/* what a round reads, as a share of that; 0: 1 */
	unsigned broken;        /* looks that cannot be timed */
	double load;            /* seconds */
	int played;             /* rounds */
	double secs;
	const char *name;
} play_t;

static double
Limit(int p)
{
	return 1000.0 / VidRules_GfxTarget(p);
}

static int
AllLight(int look)
{
	return look <= R_HALF;
}

static void
Start(play_t *g, const char *gpu, int w, int h, unsigned runs, int hdr, int preset, int look)
{
	memset(g, 0, sizeof(*g));
	g->in = (gfxrounds_t){ w, h, gpu, runs, hdr, preset, look, GFXROUNDS_MOST, GFXROUNDS_ALL, 0 };
	g->t.w = w;
	g->t.h = h;
	g->load = 1;
}

/* what the device takes with HDR: as much more as the M6 did (TASK374.md), which had 31.7 and 34.4 frames a second */
static void
Times(play_t *g, const device_t *d, double share)
{
	for (int k = 0; k < LOOKS; k++)
	{
		const double off = VidRules_GfxTime(k, 1, d->w, d->h, 0);

		g->ms[0][k] = share * 1000.0 / d->fps[k];
		g->ms[1][k] = g->ms[0][k] * VidRules_GfxTime(k, 1, d->w, d->h, 1) / off;
	}
	if (d == &devices[0])
	{
		g->ms[1][E_FULL] = share * 1000.0 / 31.7;
		g->ms[1][E_34] = share * 1000.0 / 34.4;
	}
	g->name = d->gpu;
}

static double
Real(const play_t *g, int p, int look)
{
	return g->ms[p == VIDGFX_QUALITY && g->in.hdr][look];
}

/* the best look by the device's own times; more: a share that has to be left over */
static int
Right(const play_t *g, int p, double more)
{
	for (int k = 0; k < STOCK; k++)
	{
		if (((g->in.runs & ~g->broken) >> k & 1) && Real(g, p, k) * more <= Limit(p))
		{
			return k;
		}
	}
	return STOCK;
}

/* one round; 0 when there is none left. No look twice in the same way, all light once and last, and the clock */
static int
Round(play_t *g)
{
	int hdr;
	const int look = GfxRounds_Next(&g->in, &g->t, &hdr);
	double ms, frames;

	if (look < 0)
	{
		return 0;
	}
	T_REQUIRE(look < STOCK && (g->in.runs >> look & 1) && g->played < GFXROUNDS_MOST);
	T_CHECK(!hdr || g->in.hdr);
	for (int i = 0; i < g->t.n; i++)
	{
		T_CHECK(!AllLight(g->t.t[i].look));
		T_CHECK(g->t.t[i].look != look || g->t.t[i].hdr != hdr);
	}
	T_CHECK(g->played || (look == E_HALF && !hdr));
	ms = g->ms[hdr][look] * (g->noise[g->played] > 0 ? g->noise[g->played] : 1);
	/* 60 frames that are left out and 180 that count, in 8 seconds */
	frames = 0.240 * ms;
	if (frames > GFXROUNDS_SECS)
	{
		frames = GFXROUNDS_SECS;
	}
	g->secs += frames + g->load * (AllLight(look) ? 3 : 1);
	T_CHECK(GfxRounds_Add(&g->t, look, hdr, (g->broken >> look & 1) ? 0 : ms));
	g->played++;
	g->in.rounds--;
	g->in.secs = GFXROUNDS_ALL - g->secs;
	g->in.load = g->load;
	return 1;
}

/* a look was timed as preset p draws it, or with HDR on top, and held: here by the times that were read */
static int
TimedAndHeld(const play_t *g, int p, int look)
{
	const int hdr = p == VIDGFX_QUALITY && g->in.hdr;

	for (int i = 0; i < g->t.n; i++)
	{
		const gfxtime_t *e = &g->t.t[i];

		if (e->look == look && e->ms > 0 && e->ms <= Limit(p) && (e->hdr || !hdr))
		{
			return 1;
		}
	}
	return 0;
}

/* where the rounds are stopped now: no preset is too heavy by the device's own times (slack: the noise), and each look
   with ray tracing was timed and held, or is the row's; then what becomes of the preset in use */
static void
Stop(const play_t *g, double slack)
{
	const int c = GfxRounds_Change(&g->in, &g->t), p = g->in.preset, own = g->in.look;

	for (int q = 0; q < VIDGFX_COUNT; q++)
	{
		const int look = GfxRounds_Look(&g->in, &g->t, q);
		int bare = 0;

		if (look == STOCK)
		{
			continue;
		}
		for (int i = 0; i < g->t.n; i++)
		{
			/* HDR's own time is not known yet: half of the time has to be left for it */
			bare |= q == VIDGFX_QUALITY && g->in.hdr && g->t.t[i].look == look && !g->t.t[i].hdr && g->t.t[i].ms > 0 &&
				g->t.t[i].ms * 2 <= Limit(q);
		}
		if (Real(g, q, look) > Limit(q) * slack || (g->broken >> look & 1) ||
			!(TimedAndHeld(g, q, look) || bare || !VidRules_GfxGuessed(g->in.gpu)))
		{
			t_fail(__FILE__, __LINE__, "%s %dx%d hdr %d, %d rounds: preset %d has look %d, %.2f ms of %.2f", g->in.gpu,
				g->in.w, g->in.h, g->in.hdr, g->played, q, look, Real(g, q, look), Limit(q));
		}
	}
	if (p >= VIDGFX_COUNT)
	{
		T_EQ_INT(c, -1);
	}
	else if (c >= 0)
	{
		const int slow = Real(g, p, own) > Limit(p) / slack;
		int timed = 0;

		for (int i = 0; i < g->t.n; i++)
		{
			timed |= g->t.t[i].look == own && g->t.t[i].ms > 0;
		}
		T_CHECK(c != own && (c == STOCK || TimedAndHeld(g, p, c)));
		T_CHECK(c < own || (slow && timed));
	}
}

TEST(gfxrounds_the_looks_are_these)
{
	static const char *const want[LOOKS] = { "3 1", "3 0.75", "3 0.6667", "3 0.5", "1 1", "1 0.75", "1 0.6667", "1 0.5",
		"0 1" };

	for (int k = 0; k < LOOKS; k++)
	{
		const vidgfx_look_t *l = VidRules_GfxLook(k);

		T_REQUIRE(l != NULL);
		T_EQ_STR(va("%s %s", l->presentation, l->scale), want[k]);
	}
	T_CHECK(!VidRules_GfxLook(LOOKS));
	T_EQ_INT(VIDGFX_SPEED_LOOK, E_HALF);
}

/* the acceptance line: the four devices, with the row of their chip and as a chip that nobody measured, with HDR and
   without, whatever is in use, stopped after each round */
TEST(gfxrounds_nothing_too_heavy_wherever_it_is_stopped)
{
	for (int n = 0; n < DEVICES * 2 * 2 * (VIDGFX_CUSTOM + 1) * LOOKS; n++)
	{
		const device_t *d = &devices[n % DEVICES];
		const int row = n / DEVICES % 2, hdr = n / DEVICES / 2 % 2, preset = n / DEVICES / 4 % (VIDGFX_CUSTOM + 1);
		const int own = n / DEVICES / 4 / (VIDGFX_CUSTOM + 1);
		play_t g;

		Start(&g, row ? d->gpu : UNKNOWN_GPU, d->w, d->h, ALL_RUN, hdr, preset, own);
		Times(&g, d, 1);
		Stop(&g, 1);
		while (Round(&g))
		{
			T_CHECK(!AllLight(g.t.t[g.t.n - 1].look));	/* the curve says of each of them that it does not fit */
			Stop(&g, 1);
		}
		T_CHECK(g.secs <= GFXROUNDS_ALL);
		if (g.in.rounds > 0)
		{
			/* it ended by itself: each preset has the best look there is, and one in use has it too, unless it was
			   Ray traced, which is not timed where it does not fit */
			for (int q = 0; q < VIDGFX_COUNT; q++)
			{
				T_EQ_INT(GfxRounds_Look(&g.in, &g.t, q), Right(&g, q, 1));
			}
			if (preset < VIDGFX_COUNT && !AllLight(own))
			{
				const int c = GfxRounds_Change(&g.in, &g.t);

				T_EQ_INT((c < 0) ? own : c, Right(&g, preset, 1));
			}
		}
	}
}

/* what facts of the proposal say of the same four, without HDR and as a chip that nobody measured */
TEST(gfxrounds_the_four_devices_get_what_their_times_say)
{
	for (int i = 0; i < DEVICES; i++)
	{
		const device_t *d = &devices[i];
		play_t g;

		Start(&g, UNKNOWN_GPU, d->w, d->h, ALL_RUN, 0, VIDGFX_CUSTOM, -1);
		Times(&g, d, 1);
		while (Round(&g))
		{
		}
		T_EQ_INT(g.played, d->rounds);
		T_CHECK(g.secs < 20);
		for (int q = 0; q < VIDGFX_COUNT; q++)
		{
			T_EQ_INT(Right(&g, q, 1), d->right[q]);
			T_EQ_INT(GfxRounds_Look(&g.in, &g.t, q), d->right[q]);
		}
	}
}
