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
#define UNKNOWN_GPU "9 Apple M99 GPU"	/* no row: a guess */
#define UNKNOWN_PHONE "9 Apple A99 GPU"	/* the same, but its times and its guess count as a warm phone's (TASK412) */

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

/* a phone is cool while its looks are timed, and takes 1.7 times as long after twenty minutes (docs/runbook/TASK404.md) */
static double
Heat(const char *gpu)
{
	return strncmp(gpu, "9 Apple A", 9) ? 1 : 1.7;
}

static double
Real(const play_t *g, int p, int look)
{
	return g->ms[p == VIDGFX_QUALITY && g->in.hdr][look] * Heat(g->in.gpu);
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

/* what a round reads of the whole demo's time for Ray traced: 92.24 ms of 105.76 on the M6 (docs/runbook/TASK411.md) */
#define TRACED_READ 0.872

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
	ms = g->ms[hdr][look] * (g->noise[g->played] > 0 ? g->noise[g->played] : 1) * (AllLight(look) ? TRACED_READ : 1);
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

/* what a round read of a look, as it counts for the whole demo and a warm phone: 0 where it read nothing, below 0 where there
   was none */
static double
WasRead(const play_t *g, int look, int hdr)
{
	for (int i = 0; i < g->t.n; i++)
	{
		if (g->t.t[i].look == look && g->t.t[i].hdr == hdr)
		{
			return g->t.t[i].ms * (AllLight(look) ? 1.17 : 1) * Heat(g->in.gpu);
		}
	}
	return -1;
}

/* a look was timed as preset p draws it, or else with HDR on top, and held: here by the times that were read */
static int
TimedAndHeld(const play_t *g, int p, int look)
{
	const double own = WasRead(g, look, p == VIDGFX_QUALITY && g->in.hdr), with = WasRead(g, look, 1);
	const double ms = (own > 0) ? own : with;

	return ms > 0 && ms <= Limit(p);
}

/* and without the HDR that Quality has here: its own time is not known yet, and half of the time has to be left for it */
static int
HalfHeld(const play_t *g, int p, int look)
{
	const double bare = WasRead(g, look, 0);

	return p == VIDGFX_QUALITY && g->in.hdr && WasRead(g, look, 1) < 0 && bare > 0 && bare * 2 <= Limit(p);
}

/* where the rounds are stopped now: no preset is too heavy by the device's own times (slack: the noise), and each look
   with ray tracing was timed and held, or is the row's; then what becomes of the preset in use. A better look was timed and
   held. One that is taken away for a lighter one is too slow, and was timed, or is Ray traced, or had no turn in all the
   rounds; what it gets is what the same preset would get by these times, so Stock only where no look that was timed holds */
static void
Stop(const play_t *g, double slack)
{
	const int c = GfxRounds_Change(&g->in, &g->t), p = g->in.preset, own = g->in.look;

	for (int q = 0; q < VIDGFX_COUNT; q++)
	{
		const int look = GfxRounds_Look(&g->in, &g->t, q);

		if (look == STOCK)
		{
			continue;
		}
		if (Real(g, q, look) > Limit(q) * slack || (g->broken >> look & 1) ||
			!(TimedAndHeld(g, q, look) || HalfHeld(g, q, look) || !VidRules_GfxGuessed(g->in.gpu)))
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
		T_CHECK(c != own);
		if (c < own)
		{
			T_CHECK(TimedAndHeld(g, p, c));
			T_CHECK(Real(g, p, c) <= Limit(p) * slack);
		}
		else
		{
			T_CHECK(slow && (timed || AllLight(own) || !g->in.rounds));
			T_EQ_INT(c, GfxRounds_Look(&g->in, &g->t, p));
		}
		for (int look = 0; c == STOCK && look < STOCK; look++)
		{
			T_CHECK(!TimedAndHeld(g, p, look) && !HalfHeld(g, p, look));
		}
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

/* the acceptance line: the four devices, with the row of their chip, as a chip that nobody measured and as such a one of a
   phone, with HDR and without, whatever is in use, stopped after each round */
TEST(gfxrounds_nothing_too_heavy_wherever_it_is_stopped)
{
	for (int n = 0; n < DEVICES * 3 * 2 * (VIDGFX_CUSTOM + 1) * LOOKS; n++)
	{
		const device_t *d = &devices[n % DEVICES];
		const char *const gpus[] = { UNKNOWN_GPU, d->gpu, UNKNOWN_PHONE };
		const int hdr = n / DEVICES / 3 % 2, preset = n / DEVICES / 6 % (VIDGFX_CUSTOM + 1);
		const int own = n / DEVICES / 6 / (VIDGFX_CUSTOM + 1);
		play_t g;

		Start(&g, gpus[n / DEVICES % 3], d->w, d->h, ALL_RUN, hdr, preset, own);
		Times(&g, d, 1);
		Stop(&g, 1);
		while (Round(&g))
		{
			T_CHECK(!AllLight(g.t.t[g.t.n - 1].look));	/* the curve says of each of them that it does not fit */
			T_CHECK(!AllLight(own) || preset == VIDGFX_CUSTOM || GfxRounds_Change(&g.in, &g.t) > own);
			Stop(&g, 1);
		}
		T_CHECK(g.secs <= GFXROUNDS_ALL);
		if (preset < VIDGFX_COUNT)
		{
			/* four rounds or fewer: the one in use is not too heavy either. Stock is what is left for the slowest */
			const int c = GfxRounds_Change(&g.in, &g.t), now = (c < 0) ? own : c;

			T_CHECK(now == STOCK || Real(&g, preset, now) <= Limit(preset));
		}
		if (g.in.rounds > 0)
		{
			/* it ended by itself: each preset has the best look there is, and one in use has it too, whatever it had */
			for (int q = 0; q < VIDGFX_COUNT; q++)
			{
				T_EQ_INT(GfxRounds_Look(&g.in, &g.t, q), Right(&g, q, 1));
			}
			if (preset < VIDGFX_COUNT)
			{
				const int c = GfxRounds_Change(&g.in, &g.t);

				T_EQ_INT((c < 0) ? own : c, Right(&g, preset, 1));
			}
		}
	}
}

/* the same four without HDR, as chips that nobody measured: the looks that their own rates allow, in 2 to 4 rounds */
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

/* a device at another width: its times shrink with the pixels. Ray traced looks that were not timed take as much longer than one
   that was as they do on the M6: the M1 Max had 0.34 in 78.7 ms, where the M6 has 26.9 and 55.3 at 1/2 (TASK401.md) */
static void
AtWidth(play_t *g, const device_t *d, int row, int w, unsigned runs, int hdr, int preset, int look)
{
	const int h = w * 9 / 16;
	const double share = (double)w * h / ((double)d->w * d->h);
	const double half = (d == &devices[1]) ? 78.7 * 55.3 / 26.9 : 1000.0 / d->fps[R_HALF];

	Start(g, row ? d->gpu : UNKNOWN_GPU, w, h, runs, hdr, preset, look);
	Times(g, d, share);
	for (int k = R_FULL; k <= R_HALF; k++)
	{
		const double m6 = VidRules_GfxTime(R_HALF, 1, d->w, d->h, 0);

		g->ms[0][k] = share * half * VidRules_GfxTime(k, 1, d->w, d->h, 0) / m6;
		g->ms[1][k] = share * half * VidRules_GfxTime(k, 1, d->w, d->h, 1) / m6;
	}
}

#define WIDTHS 61	/* from 1280 to 5120 */

/* the acceptance line: 61 widths, two devices, stopped after each round */
TEST(gfxrounds_no_width_gives_a_too_heavy_picture)
{
	int lighter[2] = { 0, 0 }, picks = 0, all = 0;

	for (int n = 0; n < 2 * 2 * 2 * 2 * WIDTHS; n++)
	{
		const device_t *d = &devices[1 + n % 2];
		const int row = n / 2 % 2, hdr = n / 4 % 2, traced = n / 8 % 2;
		play_t g;

		AtWidth(&g, d, row, 1280 + n / 16 * 64, traced ? ALL_RUN : NO_ALL_LIGHT, hdr, VIDGFX_CUSTOM, -1);
		while (Round(&g))
		{
			Stop(&g, 1);
			all += AllLight(g.t.t[g.t.n - 1].look);
		}
		T_CHECK(g.secs <= GFXROUNDS_ALL);
		for (int q = 0; !row && !hdr && !traced && q < VIDGFX_COUNT; q++)
		{
			lighter[n % 2] += GfxRounds_Look(&g.in, &g.t, q) > Right(&g, q, 1);
			picks++;
		}
		T_CHECK(!traced || row || hdr || GfxRounds_Look(&g.in, &g.t, VIDGFX_QUALITY) <= Right(&g, VIDGFX_QUALITY, 1) + 1);
	}
	T_EQ_INT(picks, 2 * 183);
	T_CHECK(lighter[0] <= 1 && lighter[1] <= 2);	/* what the proposal counted for the two */
	T_CHECK(all > 0);
}

/* what it costs that a Ray traced look in use is given up by what is expected of it: four devices, their row, HDR, three presets,
   four looks and 61 widths. few: a stop after one round took a look away that the whole measurement keeps, and after two; never
   after three. gone: one that would have held is away at the end, for no row and no time says so. slow: one that is too slow
   stays, by less than 3 %, for the times say that it holds. late: the same plays with an Enhanced look in use, too slow, that has no
   time when the four rounds are over: it goes by what is expected of it, and no other one does that would have held */
TEST(gfxrounds_a_ray_traced_look_in_use_at_each_width)
{
	int plays = 0, stops[GFXROUNDS_MOST] = { 0 }, few[GFXROUNDS_MOST] = { 0 }, gone = 0, slow = 0, late = 0;

	for (int n = 0; n < DEVICES * 2 * 2 * 3 * 8 * WIDTHS; n++)
	{
		const device_t *d = &devices[n % DEVICES];
		const int row = n / DEVICES % 2, hdr = n / DEVICES / 2 % 2, preset = n / DEVICES / 4 % 3, own = n / DEVICES / 12 % 8;
		int change[GFXROUNDS_MOST + 1] = { -1 };
		double took;
		play_t g;

		AtWidth(&g, d, row, 1280 + n / DEVICES / 96 * 64, ALL_RUN, hdr, preset, own);
		took = Real(&g, preset, own) / Limit(preset);
		while (Round(&g))
		{
			change[g.played] = GfxRounds_Change(&g.in, &g.t);
			T_CHECK(change[g.played] <= own || GfxRounds_Look(&g.in, &g.t, preset) == change[g.played]);
		}
		if (!AllLight(own))
		{
			T_CHECK((took > 1) ? change[g.played] >= 0 : change[g.played] <= own);
			late += change[g.played] > own && WasRead(&g, own, hdr && preset == VIDGFX_QUALITY) < 0 && WasRead(&g, own, 0) <= Limit(preset);
			continue;
		}
		for (int i = 1; i < g.played; i++)
		{
			stops[i]++;
			few[i] += change[i] > own && change[g.played] <= own;
		}
		gone += took <= 1 && change[g.played] > own;
		slow += took > 1 && change[g.played] < 0;
		T_CHECK(took <= 1.03 || change[g.played] >= 0);
		plays++;
	}
	T_EQ_INT(plays, 11712);
	T_EQ_INT(stops[1], 8988);
	T_EQ_INT(stops[2], 5876);
	T_EQ_INT(stops[3], 1460);
	T_EQ_INT(few[1], 20);
	T_EQ_INT(few[2], 6);
	T_EQ_INT(few[3], 0);
	T_EQ_INT(gone, 29);
	T_EQ_INT(slow, 4);
	T_EQ_INT(late, 7);
}

/* the M6 at 2560x1440: 7.59 ms for Enhanced at full size, 3.77 at 1/2, 27.2 for Ray traced at 1/2 and 57.5 at 3/4 */
static void
SmallM6(play_t *g, const char *gpu, int hdr, int preset, int look)
{
	Start(g, gpu, 2560, 1440, ALL_RUN, hdr, preset, look);
	Times(g, &devices[0], 0.25);
	for (int on = 0; on < 2; on++)
	{
		g->ms[on][E_FULL] = 1000.0 / 131.8 + on * 2.1 / 4;
		g->ms[on][E_HALF] = 3.77 + on * 3.8 / 4;
		g->ms[on][R_HALF] = 1000.0 / 36.8 + on * 3.8 / 4;
		g->ms[on][R_34] = 1000.0 / 17.4 + on * 3.8 / 4;
	}
}

TEST(gfxrounds_ray_traced_comes_once_and_last)
{
	play_t g;

	for (int n = 0; n < 4; n++)
	{
		SmallM6(&g, n % 2 ? "10 Apple M6" : UNKNOWN_GPU, n / 2, VIDGFX_CUSTOM, -1);
		while (Round(&g))
		{
			Stop(&g, 1);
		}
		/* the best of the others first, for that is what is left where it does not hold */
		T_EQ_INT(g.played, 3);
		T_EQ_INT(g.t.t[1].look, E_FULL);
		T_EQ_INT(g.t.t[2].look, R_HALF);
		T_EQ_INT(g.t.t[2].hdr, n / 2);
		T_EQ_INT(GfxRounds_Look(&g.in, &g.t, VIDGFX_PERFORMANCE), E_FULL);
		T_EQ_INT(GfxRounds_Look(&g.in, &g.t, VIDGFX_BALANCED), E_FULL);
		T_EQ_INT(GfxRounds_Look(&g.in, &g.t, VIDGFX_QUALITY), R_HALF);

		/* it did not hold, or could not be drawn: not once more, and in no size */
		for (int bad = 0; bad < 2; bad++)
		{
			SmallM6(&g, n % 2 ? "10 Apple M6" : UNKNOWN_GPU, n / 2, VIDGFX_QUALITY, R_HALF);
			g.ms[0][R_HALF] = g.ms[1][R_HALF] = 34;
			g.broken = bad << R_HALF;
			while (Round(&g))
			{
			}
			T_EQ_INT(g.played, 3);
			T_EQ_INT(GfxRounds_Look(&g.in, &g.t, VIDGFX_QUALITY), E_FULL);
			T_EQ_INT(GfxRounds_Change(&g.in, &g.t), bad ? -1 : E_FULL);
		}
	}
	/* it needs the time of the two restarts too */
	SmallM6(&g, UNKNOWN_GPU, 0, VIDGFX_CUSTOM, -1);
	Round(&g);
	Round(&g);
	g.in.load = 5;
	g.in.secs = 22.9;
	T_CHECK(!Round(&g));
	g.in.secs = 23;
	T_CHECK(Round(&g));
}

/* the limits, with loads from a tenth of a second to 32 seconds, and frames so slow that a round takes all its time */
TEST(gfxrounds_the_limits_hold_with_slow_loads)
{
	int most = 0, least = GFXROUNDS_MOST;

	for (int load = 1; load <= 320; load++)
	{
		for (int n = 0; n < DEVICES * 3; n++)
		{
			const device_t *d = &devices[n % DEVICES];
			play_t g;

			Start(&g, d->gpu, d->w, d->h, ALL_RUN, 1, VIDGFX_QUALITY, E_FULL);
			Times(&g, d, n / DEVICES ? n / DEVICES * 0.4 : 1);
			g.load = load / 10.0;
			while (Round(&g))	/* it asks for no more than GFXROUNDS_MOST */
			{
			}
			T_CHECK(g.secs <= GFXROUNDS_ALL && g.played >= 1);
			most = (g.played > most) ? g.played : most;
			least = (g.played < least) ? g.played : least;
		}
	}
	T_EQ_INT(most, GFXROUNDS_MOST);
	T_EQ_INT(least, 1);

	{
		/* nothing left */
		play_t g;

		Start(&g, UNKNOWN_GPU, 5120, 2880, ALL_RUN, 0, VIDGFX_CUSTOM, -1);
		g.in.secs = GFXROUNDS_SECS - 0.1;
		T_CHECK(!Round(&g));
		g.in.secs = NAN;
		T_CHECK(!Round(&g));
		g.in.secs = GFXROUNDS_ALL;
		g.in.rounds = 0;
		T_CHECK(!Round(&g));
	}
}

/* each round 5 percent too fast or too slow, in every order: no preset is slower than its rate by more than that, and
   where 10 percent are left over the look is taken. Not always by Quality with HDR where the rounds ran out: the M1 Max
   has 3/4 only without HDR then, too slow to leave half of the time for it, and gets 1/2 */
TEST(gfxrounds_a_reading_may_be_off_by_five_percent)
{
	for (int n = 0; n < (1 << GFXROUNDS_MOST) * DEVICES * 3 * 2; n++)
	{
		const device_t *d = &devices[(n >> GFXROUNDS_MOST) % DEVICES];
		const char *const gpus[] = { UNKNOWN_GPU, d->gpu, UNKNOWN_PHONE };
		const int more = (n >> GFXROUNDS_MOST) / DEVICES;
		play_t g;

		Start(&g, gpus[more % 3], d->w, d->h, ALL_RUN, more / 3, VIDGFX_BALANCED, E_34);
		Times(&g, d, 1);
		for (int i = 0; i < GFXROUNDS_MOST; i++)
		{
			g.noise[i] = (n >> i & 1) ? 1.05 : 0.95;
		}
		while (Round(&g))
		{
			Stop(&g, 1.05 + 1e-3);	/* and the third digit */
		}
		for (int q = 0; q < VIDGFX_COUNT; q++)
		{
			T_CHECK((q == VIDGFX_QUALITY && g.in.hdr && !g.in.rounds) ||
				GfxRounds_Look(&g.in, &g.t, q) <= Right(&g, q, 1.1));
		}
	}
}

/* looks that cannot be timed, any of the four Enhanced ones and Ray traced at 1/2: not chosen, not asked for again */
TEST(gfxrounds_a_look_that_cannot_be_timed_is_passed_over)
{
	for (int n = 0; n < 32 * 2 * 2; n++)
	{
		play_t g;

		SmallM6(&g, n / 32 % 2 ? "10 Apple M6" : UNKNOWN_GPU, n / 64, VIDGFX_QUALITY, E_FULL);
		g.broken = (unsigned)(n % 32) << R_HALF;
		while (Round(&g))
		{
			for (int q = 0; q < VIDGFX_COUNT; q++)
			{
				const int look = GfxRounds_Look(&g.in, &g.t, q);

				for (int i = 0; i < g.t.n; i++)
				{
					T_CHECK(g.t.t[i].look != look || g.t.t[i].hdr != (q == VIDGFX_QUALITY && g.in.hdr) || g.t.t[i].ms > 0);
				}
				T_CHECK(Real(&g, q, look) <= Limit(q));
			}
			T_CHECK(!(g.broken >> E_FULL & 1) || GfxRounds_Change(&g.in, &g.t) < E_FULL);
		}
		T_CHECK(g.secs <= GFXROUNDS_ALL);
	}
}

/* a device slower than the row of its chip says, up to twice, stopped after each round: what was timed counts */
TEST(gfxrounds_a_slower_device_than_its_row)
{
	for (int n = 0; n < DEVICES * 2 * 21; n++)
	{
		const device_t *d = &devices[n % DEVICES];
		play_t g;

		Start(&g, d->gpu, d->w, d->h, ALL_RUN, n / DEVICES % 2, VIDGFX_CUSTOM, -1);
		Times(&g, d, 1 + 0.05 * (n / DEVICES / 2));
		while (Round(&g))
		{
			for (int q = 0; q < VIDGFX_COUNT; q++)
			{
				const int look = GfxRounds_Look(&g.in, &g.t, q), hdr = q == VIDGFX_QUALITY && g.in.hdr;

				for (int i = 0; i < g.t.n; i++)
				{
					T_CHECK(look == STOCK || g.t.t[i].look != look || g.t.t[i].hdr > hdr || g.t.t[i].ms <= Limit(q));
				}
			}
		}
		Stop(&g, 1);
	}
}

/* one line of times: "look hdr ms", ended by a look below 0 */
static gfxtimes_t
Given(int w, int h, const double (*t)[3])
{
	gfxtimes_t g = { w, h, 0 };

	for (; (*t)[0] >= 0; t++)
	{
		T_CHECK(GfxRounds_Add(&g, (int)(*t)[0], (int)(*t)[1], (*t)[2]));
	}
	return g;
}

/* what becomes of the preset in use; row: with the row of the M6, where that has a word in it */
TEST(gfxrounds_the_preset_in_use_changes_only_by_a_time)
{
	static const struct { int preset, look, hdr; double t[4][3]; int want, row; } cases[] = {
		/* Balanced: a better one held; it held itself; nothing better was timed */
		{ VIDGFX_BALANCED, STOCK, 0, { { E_HALF, 0, 15 }, { -1 } }, E_HALF },
		{ VIDGFX_BALANCED, E_HALF, 0, { { E_HALF, 0, 15 }, { -1 } }, -1 },
		{ VIDGFX_BALANCED, E_HALF, 0, { { E_HALF, 0, 9 }, { E_23, 0, 14 }, { -1 } }, E_23 },
		{ VIDGFX_BALANCED, STOCK, 0, { { E_HALF, 0, 17 }, { -1 } }, -1 },
		/* its own was not timed, and is not Ray traced: no lighter one */
		{ VIDGFX_BALANCED, E_34, 0, { { E_HALF, 0, 9 }, { -1 } }, -1 },
		{ VIDGFX_BALANCED, E_34, 0, { { E_HALF, 0, 9 }, { E_34, 0, 0 }, { -1 } }, -1 },
		/* its own was too slow: the best that held, or the last look */
		{ VIDGFX_BALANCED, E_34, 0, { { E_HALF, 0, 9 }, { E_34, 0, 16.72 }, { -1 } }, E_HALF },
		{ VIDGFX_BALANCED, E_34, 0, { { E_HALF, 0, 17 }, { E_34, 0, 25 }, { -1 } }, STOCK },
		{ VIDGFX_BALANCED, E_HALF, 0, { { E_HALF, 0, 17 }, { -1 } }, STOCK },
		/* with HDR on top it was too slow, which says nothing of it without */
		{ VIDGFX_BALANCED, E_34, 1, { { E_HALF, 0, 9 }, { E_34, 1, 17 }, { -1 } }, -1 },
		{ VIDGFX_BALANCED, STOCK, 1, { { E_34, 1, 16 }, { -1 } }, E_34 },
		/* Quality with HDR: a time without it is no time of what it draws, but too slow is too slow */
		{ VIDGFX_QUALITY, STOCK, 1, { { E_HALF, 0, 9 }, { -1 } }, -1 },
		{ VIDGFX_QUALITY, STOCK, 1, { { E_HALF, 0, 9 }, { E_FULL, 1, 31 }, { -1 } }, E_FULL },
		{ VIDGFX_QUALITY, E_FULL, 1, { { E_HALF, 1, 20 }, { E_FULL, 0, 34 }, { -1 } }, E_HALF, E_34 },
		/* its own too slow, and another was timed without HDR alone: it counts within half of the time, not past it, as for a
		   pick, which takes what the row has too */
		{ VIDGFX_QUALITY, E_FULL, 1, { { E_HALF, 0, 13.2 }, { E_FULL, 1, 34.44 }, { -1 } }, E_HALF, E_34 },
		{ VIDGFX_QUALITY, E_FULL, 1, { { E_HALF, 0, 16.7 }, { E_FULL, 1, 34.44 }, { -1 } }, STOCK, E_34 },
		{ VIDGFX_QUALITY, E_FULL, 1, { { E_23, 0, 16 }, { E_HALF, 1, 20 }, { E_FULL, 1, 34.44 }, { -1 } }, E_23, E_34 },
		{ VIDGFX_QUALITY, E_FULL, 1, { { E_23, 0, 17 }, { E_HALF, 1, 20 }, { E_34, 1, 34 }, { -1 } }, -1 },
		{ VIDGFX_BALANCED, E_34, 1, { { E_HALF, 1, 17 }, { E_34, 0, 25 }, { -1 } }, STOCK, E_HALF },
		{ VIDGFX_QUALITY, STOCK, 0, { { E_HALF, 0, 30 }, { -1 } }, E_HALF },
		/* nothing timed; the player's own settings; a look that is not known */
		{ VIDGFX_QUALITY, STOCK, 0, { { -1 } }, -1 },
		{ VIDGFX_CUSTOM, STOCK, 0, { { E_HALF, 0, 9 }, { -1 } }, -1 },
		{ VIDGFX_CUSTOM, E_FULL, 0, { { E_HALF, 0, 9 }, { E_FULL, 0, 99 }, { -1 } }, -1 },
		{ VIDGFX_BALANCED, -1, 0, { { E_HALF, 0, 9 }, { -1 } }, -1 },
		{ -1, STOCK, 0, { { E_HALF, 0, 9 }, { -1 } }, -1 },
	};

	for (int row = 0; row < 2; row++)
	{
		for (int i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
		{
			const gfxtimes_t t = Given(5120, 2880, cases[i].t);
			const int want = (row && cases[i].row) ? cases[i].row : cases[i].want;
			play_t g;

			Start(&g, row ? "10 Apple M6" : UNKNOWN_GPU, 5120, 2880, ALL_RUN, cases[i].hdr, cases[i].preset, cases[i].look);
			if (GfxRounds_Change(&g.in, &t) != want)
			{
				t_fail(__FILE__, __LINE__, "case %d, row %d: %d, want %d", i, row, GfxRounds_Change(&g.in, &t), want);
			}
		}
	}
}

/* an Enhanced look in use without a time stays as long as a turn of its own could come. When none is to come it goes where the
   times of the others say that it is too slow, and only there: 3/4 is expected at 1.64 times the ms of 1/2 */
TEST(gfxrounds_an_enhanced_look_in_use_that_had_no_turn)
{
	static const struct { double ms; int rounds, want; } rows[] = { { 10, 0, -1 }, { 10.3, 0, E_HALF }, { 10.3, 1, -1 },
		{ 16.7, 0, STOCK }, { 0, 0, -1 } };

	for (int i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		const gfxtimes_t t = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, rows[i].ms }, { -1 } });
		const gfxrounds_t in = { 5120, 2880, UNKNOWN_GPU, ALL_RUN, 0, VIDGFX_BALANCED, E_34, rows[i].rounds, 0, 0 };

		if (GfxRounds_Change(&in, &t) != rows[i].want)
		{
			t_fail(__FILE__, __LINE__, "row %d: %d, want %d", i, GfxRounds_Change(&in, &t), rows[i].want);
		}
	}
}

/* a preset that is in use with Ray traced, on an M6 at 2560x1440 after a pick in a smaller window: a look that has no time, and
   that the times say is too slow, is given up for what a pick gives by then, the best that was timed, or the row's. 1/2 is
   expected to hold for Quality, and does; for Balanced it is too slow as well. With the row and without, with HDR and
   without, stopped after each round */
TEST(gfxrounds_a_ray_traced_look_in_use_that_cannot_hold)
{
	for (int n = 0; n < 2 * 4 * 2 * 2; n++)
	{
		const int balanced = n % 2, own = n / 2 % 4, hdr = n / 8 % 2, row = n / 16;
		play_t g;

		SmallM6(&g, row ? "10 Apple M6" : UNKNOWN_GPU, hdr, balanced ? VIDGFX_BALANCED : VIDGFX_QUALITY, own);
		T_EQ_INT(GfxRounds_Change(&g.in, &g.t), -1);	/* nothing was timed: a guess, or a row, takes nothing away */
		while (Round(&g))
		{
			const int last = AllLight(g.t.t[g.t.n - 1].look);

			Stop(&g, 1);
			T_EQ_INT(GfxRounds_Change(&g.in, &g.t), (own == R_HALF && !balanced) ? -1 : ((row || last) && !balanced) ? R_HALF :
				(row || g.played > 1) ? E_FULL : E_HALF);
		}
		T_EQ_INT(g.t.t[g.t.n - 1].look, R_HALF);
	}
}

/* an earlier time of that look which held speaks for it, as it does when the preset is picked, and so does one of another Ray traced
   look by which it is expected to hold; a better one that held takes its place. One that did not hold, one that says that it does
   not, and one of nothing do not. The M6 at 5120x2880 has 104 ms for 1/2 */
TEST(gfxrounds_an_earlier_time_keeps_a_ray_traced_look)
{
	static const struct { double ms; int look, want; } rows[] = { { 28, R_HALF, -1 }, { 30, R_HALF, E_FULL }, { 28, R_23, R_23 },
		{ 27, R_FULL, R_FULL }, { 90, R_FULL, -1 }, { 200, R_FULL, E_FULL }, { 0, R_HALF, E_FULL } };

	for (int i = 0; i < 2 * (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		const int row = i / 2;
		const gfxtimes_t t = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, 15.4 }, { E_FULL, 0, 29.4 }, { -1 } });
		const gfxrounds_t in = { 5120, 2880, i % 2 ? "10 Apple M6" : UNKNOWN_GPU, ALL_RUN, 0, VIDGFX_QUALITY, R_HALF, 0, 0, 0 };
		gfxtimes_t kept = t;

		T_EQ_INT(GfxRounds_Change(&in, &kept), E_FULL);
		T_CHECK(GfxRounds_Add(&kept, rows[row].look, 0, rows[row].ms));
		if (GfxRounds_Change(&in, &kept) != rows[row].want)
		{
			t_fail(__FILE__, __LINE__, "row %d: %d, want %d", row, GfxRounds_Change(&in, &kept), rows[row].want);
		}
	}

	/* its time with HDR is the one that counts for Quality with it, whatever the one without would let expect */
	for (int both = 0; both < 2; both++)
	{
		const gfxrounds_t in = { 5120, 2880, UNKNOWN_GPU, ALL_RUN, 1, VIDGFX_QUALITY, R_HALF, 0, 0, 0 };
		gfxtimes_t kept = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, 15.4 }, { R_HALF, 0, 28.45 }, { -1 } });

		T_CHECK(!both || GfxRounds_Add(&kept, R_HALF, 1, 28.45));
		T_EQ_INT(GfxRounds_Change(&in, &kept), both ? -1 : E_HALF);
	}
}

/* its own look is timed, where no better one held: without that it would stay, however slow it is */
TEST(gfxrounds_the_look_in_use_is_timed)
{
	for (int own = E_FULL; own < STOCK; own++)
	{
		play_t g;
		int timed = 0;

		Start(&g, UNKNOWN_GPU, 5120, 2880, ALL_RUN, 1, VIDGFX_BALANCED, own);
		Times(&g, &devices[0], 1);
		while (Round(&g))
		{
			timed |= g.t.t[g.t.n - 1].look == own && !g.t.t[g.t.n - 1].hdr;
		}
		T_CHECK(timed);
		T_EQ_INT(GfxRounds_Change(&g.in, &g.t), (own == E_HALF) ? -1 : E_HALF);
	}
}

/* and not where a better one held, which is the answer then */
TEST(gfxrounds_the_look_in_use_is_not_timed_for_nothing)
{
	play_t g;

	SmallM6(&g, UNKNOWN_GPU, 0, VIDGFX_BALANCED, E_23);
	while (Round(&g))
	{
		T_CHECK(g.t.t[g.t.n - 1].look != E_23);
	}
	T_EQ_INT(GfxRounds_Change(&g.in, &g.t), E_FULL);
}

/* Quality with HDR after a round without it: only where half of the time is left */
TEST(gfxrounds_hdr_needs_half_of_the_time_until_it_is_timed)
{
	play_t g;

	for (int slow = 0; slow < 2; slow++)
	{
		const gfxtimes_t t = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, slow ? 16.667 : 16.666 }, { -1 } });

		Start(&g, UNKNOWN_GPU, 5120, 2880, ALL_RUN, 1, VIDGFX_CUSTOM, -1);
		T_EQ_INT(GfxRounds_Look(&g.in, &t, VIDGFX_QUALITY), slow ? STOCK : E_HALF);
		g.in.hdr = 0;
		T_EQ_INT(GfxRounds_Look(&g.in, &t, VIDGFX_QUALITY), E_HALF);
	}
}

/* what is expected: a chip without ray tracing in hardware loses more with Ray traced (TASK401.md), so the M1 Max does
   not try it at 1920x1080, where the other looks alone would say 32 ms; and a look that could not be timed says nothing */
TEST(gfxrounds_what_is_expected_of_a_look)
{
	const device_t *m1 = &devices[1];
	play_t g;

	Start(&g, m1->gpu, 1920, 1080, ALL_RUN, 1, VIDGFX_CUSTOM, -1);
	Times(&g, m1, 1920.0 * 1080 / (m1->w * m1->h));
	while (Round(&g))
	{
		T_CHECK(!AllLight(g.t.t[g.t.n - 1].look));
	}
	T_CHECK(g.in.rounds > 0);

	for (int hdr = 0; hdr < 2; hdr++)
	{
		Start(&g, "10 Apple M6", 5120, 2880, ALL_RUN, hdr, VIDGFX_CUSTOM, -1);
		Times(&g, &devices[0], 1);
		g.broken = 1 << E_HALF;
		while (Round(&g))
		{
		}
		T_CHECK(g.played == 2 && g.t.t[1].look == E_FULL);
	}

	{
		/* the timed looks next to it count, in whatever order they came: 14.4 ms for 2/3 and 12.3 for 3/4, where the
		   ones farther away would say 17.3 and 17.6 of the 16.7 */
		const gfxtimes_t above = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, 10 }, { E_34, 0, 17 },
			{ E_FULL, 0, 36 }, { -1 } });
		const gfxtimes_t below = Given(5120, 2880, (const double[][3]){ { E_23, 0, 10 }, { E_HALF, 0, 12 },
			{ E_FULL, 0, 17 }, { -1 } });
		int hdr;

		Start(&g, UNKNOWN_GPU, 5120, 2880, ALL_RUN, 0, VIDGFX_BALANCED, STOCK);
		T_EQ_INT(GfxRounds_Next(&g.in, &above, &hdr), E_23);
		T_EQ_INT(GfxRounds_Next(&g.in, &below, &hdr), E_34);
	}
}

/* the times at another size of the output: they follow the pixels */
TEST(gfxrounds_another_output_takes_the_times_by_its_pixels)
{
	const gfxtimes_t large = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, 15.4 }, { E_FULL, 0, 29.4 }, { -1 } });
	const gfxtimes_t small = Given(2560, 1440, (const double[][3]){ { E_HALF, 0, 3.77 }, { E_FULL, 0, 7.59 }, { -1 } });
	play_t g;

	/* 7.59 ms were measured for 7.58 expected, and 29.4 for 29.5 */
	Start(&g, UNKNOWN_GPU, 2560, 1440, ALL_RUN, 0, VIDGFX_CUSTOM, -1);
	for (int q = 0; q < VIDGFX_COUNT; q++)
	{
		T_EQ_INT(GfxRounds_Look(&g.in, &large, q), E_FULL);
	}
	Start(&g, UNKNOWN_GPU, 5120, 2880, ALL_RUN, 0, VIDGFX_CUSTOM, -1);
	T_EQ_INT(GfxRounds_Look(&g.in, &small, VIDGFX_PERFORMANCE), STOCK);
	T_EQ_INT(GfxRounds_Look(&g.in, &small, VIDGFX_BALANCED), E_HALF);
	T_EQ_INT(GfxRounds_Look(&g.in, &small, VIDGFX_QUALITY), E_FULL);
	/* a size that is not known is taken as the one of the table */
	g.in.w = g.in.h = 0;
	T_EQ_INT(GfxRounds_Look(&g.in, &small, VIDGFX_BALANCED), E_HALF);
	T_EQ_INT(GfxRounds_Look(&g.in, &small, VIDGFX_CUSTOM), STOCK);
	T_EQ_INT(GfxRounds_Look(&g.in, &small, -1), STOCK);
}

/* a measurement keeps what an earlier one found of the looks that it did not time, as many times longer as 1/2 took now */
TEST(gfxrounds_the_earlier_times_stay)
{
	const gfxtimes_t before = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, 15.4 }, { E_FULL, 1, 31.5 },
		{ E_23, 0, 21.7 }, { -1 } });
	gfxtimes_t now = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, 16 }, { E_23, 0, 0 }, { -1 } });
	gfxtimes_t full = { 5120, 2880, 0 }, other = now;
	play_t g;

	GfxRounds_Keep(&now, &before);
	T_EQ_INT(now.n, 3);
	T_CHECK(now.t[0].look == E_HALF && now.t[0].ms == 16);
	T_CHECK(now.t[1].look == E_23 && now.t[1].ms == 22.545);	/* 16 / 15.4 times 21.7 */
	T_CHECK(now.t[2].look == E_FULL && now.t[2].hdr == 1 && now.t[2].ms == 32.727);
	Start(&g, UNKNOWN_GPU, 5120, 2880, ALL_RUN, 1, VIDGFX_CUSTOM, -1);
	T_EQ_INT(GfxRounds_Look(&g.in, &now, VIDGFX_QUALITY), E_FULL);

	other.w = 2560;
	other.h = 1440;
	GfxRounds_Keep(&other, &before);
	T_EQ_INT(other.n, 2);

	/* no more than there is room for */
	for (int i = 0; i < GFXTIMES_MAX; i++)
	{
		T_CHECK(GfxRounds_Add(&full, i / 2, i % 2, 100 + i));
	}
	T_CHECK(!GfxRounds_Add(&full, E_HALF, 0, 9) && !GfxRounds_Add(&full, LOOKS, 0, 9) && !GfxRounds_Add(&full, -1, 0, 9));
	GfxRounds_Keep(&full, &before);
	T_EQ_INT(full.n, GFXTIMES_MAX);
	T_CHECK(full.t[GFXTIMES_MAX - 1].look == R_HALF && GfxRounds_Add(&full, R_HALF, 1, 9));
	T_CHECK(full.n == GFXTIMES_MAX && full.t[GFXTIMES_MAX - 1].ms == 9);
	Start(&g, UNKNOWN_GPU, 5120, 2880, ALL_RUN, 0, VIDGFX_CUSTOM, -1);
	g.t = full;
	T_CHECK(!Round(&g));
}

/* how many times as long an earlier time counts: as the look that both have which became the slowest, in the same way or without
   the HDR that it had then. With HDR where it had none it says nothing, and faster is no reason */
TEST(gfxrounds_an_earlier_time_counts_longer_on_a_slower_device)
{
	static const struct { double t[3][3], more; } rows[] = {
		{ { { E_HALF, 0, 15.554 }, { -1 } }, 1.01 }, { { { E_HALF, 0, 38.5 }, { -1 } }, 2.5 }, { { { E_HALF, 0, 7 }, { -1 } }, 1 },
		{ { { E_HALF, 0, 16.94 }, { E_FULL, 1, 32.13 }, { -1 } }, 1.1 }, { { { E_HALF, 0, 15.708 }, { E_FULL, 1, 34.65 }, { -1 } }, 1.1 },
		{ { { E_HALF, 0, 7 }, { E_FULL, 1, 34.65 }, { -1 } }, 1.1 }, { { { E_HALF, 0, 15.4 }, { E_FULL, 0, 34.65 }, { -1 } }, 1.1 },
		{ { { E_HALF, 0, 15.4 }, { E_FULL, 0, 31 }, { -1 } }, 1 }, { { { E_HALF, 1, 38.5 }, { -1 } }, 1 },
		{ { { E_34, 0, 99 }, { -1 } }, 1 }, { { { E_HALF, 0, 0 }, { E_23, 0, 26.04 }, { -1 } }, 1.2 } };
	const gfxtimes_t before = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, 15.4 }, { E_FULL, 1, 31.5 }, { E_23, 0, 21.7 },
		{ R_HALF, 0, 104 }, { -1 } });

	for (int i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		const gfxtimes_t given = Given(5120, 2880, rows[i].t);
		gfxtimes_t now = given;
		int bad = 0;

		GfxRounds_Keep(&now, &before);
		for (int k = 0; k < given.n; k++)
		{
			bad |= given.t[k].ms > 0 && memcmp(&now.t[k], &given.t[k], sizeof(now.t[0]));
		}
		for (int k = 0; k < before.n; k++)
		{
			double was = 0, is = 0;

			for (int m = 0; m < given.n; m++)
			{
				was += (given.t[m].look == before.t[k].look && given.t[m].hdr == before.t[k].hdr) ? given.t[m].ms : 0;
			}
			for (int m = 0; m < now.n; m++)
			{
				is += (now.t[m].look == before.t[k].look && now.t[m].hdr == before.t[k].hdr) ? now.t[m].ms : 0;
			}
			bad |= fabs(is - (was > 0 ? was : before.t[k].ms * rows[i].more)) > 0.001;
		}
		if (bad)
		{
			t_fail(__FILE__, __LINE__, "row %d: %d times, the first two %.3f and %.3f", i, now.n, now.t[0].ms, now.t[1].ms);
		}
	}
}

/* a measurement after a whole one, on a device that is slower by then, a warm one say, or faster, looked at after each round, with
   nothing in use and with each preset in the look that it had: no preset is too heavy for the device as it is now, unless the row
   of its chip says otherwise, and none that is in use gets less than a pick gives (Stop). Every look of before has a time still */
TEST(gfxrounds_a_stop_on_a_device_that_became_slower)
{
	static const double takes[] = { 0.5, 0.9, 1, 1.04, 1.06, 1.1, 1.25, 1.5, 2, 3 };
	int stops = 0;

	for (int n = 0; n < (int)(sizeof(takes) / sizeof(takes[0])) * DEVICES * 2 * 2 * (VIDGFX_CUSTOM + 1); n++)
	{
		const device_t *d = &devices[n % DEVICES];
		const char *gpu = n / DEVICES % 2 ? d->gpu : UNKNOWN_GPU;
		const int hdr = n / DEVICES / 2 % 2, p = n / DEVICES / 4 % (VIDGFX_CUSTOM + 1), fails = t_failures();
		const double more = takes[n / DEVICES / 4 / (VIDGFX_CUSTOM + 1)];
		play_t was, now;

		Start(&was, gpu, d->w, d->h, ALL_RUN, hdr, VIDGFX_CUSTOM, -1);
		Times(&was, d, 1);
		while (Round(&was))
		{
		}
		Start(&now, gpu, d->w, d->h, ALL_RUN, hdr, p, (p == VIDGFX_CUSTOM) ? -1 : GfxRounds_Look(&was.in, &was.t, p));
		Times(&now, d, more);
		while (Round(&now))
		{
			play_t both = now;

			GfxRounds_Keep(&both.t, &was.t);
			if (gpu != d->gpu)
			{
				Stop(&both, 1 + 1e-4);	/* the third digit */
			}
			else if (p != VIDGFX_CUSTOM)
			{
				const int c = GfxRounds_Change(&both.in, &both.t);

				T_CHECK(c <= both.in.look || c == GfxRounds_Look(&both.in, &both.t, p));
			}
			for (int i = 0; i < was.t.n; i++)
			{
				T_CHECK(WasRead(&both, was.t.t[i].look, was.t.t[i].hdr) > 0);
			}
			stops++;
		}
		if (t_failures() != fails)
		{
			printf("  %s, %.2f times as long, hdr %d, preset %d\n", gpu, more, hdr, p);
		}
	}
	T_CHECK(stops > 1200);
}

/* many measurements in a row that are stopped after the first round, each on a device that is a little slower than at the one
   before: that does not add up to a preset that is too heavy, for the earlier times follow. The same with rounds that differ by
   chance alone, where they only become longer */
TEST(gfxrounds_stops_in_a_row_do_not_add_up)
{
	static const double steps[] = { 1.01, 1.02, 1.04, 1.049, 1.06 };
	int held = 0;

	for (int n = 0; n < (int)(sizeof(steps) / sizeof(steps[0])) * DEVICES * 2; n++)
	{
		const device_t *d = &devices[n % DEVICES];
		const int hdr = n / DEVICES % 2, fails = t_failures();
		const double step = steps[n / DEVICES / 2];
		double more = 1;
		play_t was;

		Start(&was, UNKNOWN_GPU, d->w, d->h, ALL_RUN, hdr, VIDGFX_CUSTOM, -1);
		Times(&was, d, 1);
		while (Round(&was))
		{
		}
		for (int i = 0; i < 10; i++)
		{
			play_t now;

			more *= step;
			Start(&now, UNKNOWN_GPU, d->w, d->h, ALL_RUN, hdr, VIDGFX_QUALITY, GfxRounds_Look(&was.in, &was.t, VIDGFX_QUALITY));
			Times(&now, d, more);
			Round(&now);
			GfxRounds_Keep(&now.t, &was.t);
			T_EQ_INT(now.t.n, was.t.n);
			Stop(&now, 1 + 1e-3);
			held += GfxRounds_Look(&now.in, &now.t, VIDGFX_QUALITY) < E_HALF;
			was.t = now.t;
		}
		if (t_failures() != fails)
		{
			printf("  %s, %.3f times as long each time, hdr %d\n", d->gpu, step, hdr);
		}
	}
	T_CHECK(held > 50);	/* and what still holds stays */
}

/* a second measurement at the same size, a little slower, with a Ray traced look in use that the first one timed and found to
   hold: four devices, their row, HDR, three presets and widths in steps of 4. It goes only where its time, as much longer, does
   not hold: a stop after the first round says the same as the whole measurement, which has it timed again or not (untimed).
   Two measurements at another size than each other are not in this (TASK411.md) */
TEST(gfxrounds_a_second_measurement_with_ray_traced_in_use)
{
	static const struct { double more; int gone, untimed; } rows[] = { { 0.99, 0, 0 }, { 1, 0, 0 }, { 1.005, 20, 0 }, { 1.011, 51, 2 },
		{ 1.02, 96, 15 }, { 1.03, 145, 39 } };

	for (int r = 0; r < (int)(sizeof(rows) / sizeof(rows[0])); r++)
	{
		int plays = 0, gone = 0, untimed = 0;

		for (int n = 0; n < DEVICES * 2 * 2 * 3 * 961; n++)
		{
			const device_t *d = &devices[n % DEVICES];
			const int row = n / DEVICES % 2, hdr = n / DEVICES / 2 % 2, p = n / DEVICES / 4 % 3, w = 1280 + n / DEVICES / 12 * 4;
			const int with = hdr && p == VIDGFX_QUALITY;
			play_t was, now, both;
			int own, first;
			double longer;

			AtWidth(&was, d, row, w, ALL_RUN, hdr, VIDGFX_CUSTOM, -1);
			while (Round(&was))
			{
			}
			own = GfxRounds_Look(&was.in, &was.t, p);
			if (!AllLight(own) || !(WasRead(&was, own, with) > 0))
			{
				continue;
			}
			AtWidth(&now, d, row, w, ALL_RUN, hdr, p, own);
			for (int k = 0; k < LOOKS; k++)
			{
				now.ms[0][k] *= rows[r].more;
				now.ms[1][k] *= rows[r].more;
			}
			Round(&now);
			both = now;
			GfxRounds_Keep(&both.t, &was.t);
			first = GfxRounds_Change(&both.in, &both.t) > own;
			longer = WasRead(&was, own, with) * (rows[r].more > 1 ? rows[r].more : 1);
			T_CHECK(first == (longer > Limit(p)) || fabs(longer - Limit(p)) < 0.01);
			while (Round(&now))
			{
			}
			both = now;
			both.in.rounds = 0;
			GfxRounds_Keep(&both.t, &was.t);
			T_EQ_INT(GfxRounds_Change(&both.in, &both.t) > own, first);
			gone += first;
			untimed += first && !(WasRead(&now, own, 0) > 0 || WasRead(&now, own, 1) > 0);
			plays++;
		}
		T_EQ_INT(plays, 1873);
		if (gone != rows[r].gone || untimed != rows[r].untimed)
		{
			t_fail(__FILE__, __LINE__, "%.3f times as long: %d gone, %d not timed again", rows[r].more, gone, untimed);
		}
	}
}

TEST(gfxrounds_a_time_that_is_none)
{
	static const double none[] = { 0, -1, NAN, INFINITY, -INFINITY, GFXTIMES_LONGEST + 0.001, DBL_MAX, 0.0004 };
	gfxtimes_t t = { 5120, 2880, 0 };

	for (int i = 0; i < (int)(sizeof(none) / sizeof(none[0])); i++)
	{
		T_CHECK(GfxRounds_Add(&t, E_HALF, 0, none[i]) && t.n == 1 && t.t[0].ms == 0);
	}
	T_CHECK(GfxRounds_Add(&t, E_HALF, 7, GFXTIMES_LONGEST) && t.n == 2 && t.t[1].hdr == 1);
}

#define M1MAX "7 Apple M1 Max"

/* TASK411: what a round read, as a time. Fewer than 20 frames are none, but where even the slowest preset's rate is missed by
   them; and a number that no GPU can have is none */
TEST(gfxrounds_what_a_round_read)
{
	const gfxtimes_t t = { .w = 5120, .h = 2880 };
	const double m6 = VidRules_GfxTime(E_HALF, 1, 5120, 2880, 0);
	static const struct { unsigned long frames; double busy, ms; } rows[] = {
		{ 180, 1800, 10 }, { 20, 200, 10 }, { 19, 190, 0 }, { 1, 10, 0 }, { 0, 10, 0 }, { 0, 0, 0 },
		{ 19, 19 * 33.3, 0 }, { 19, 19 * 33.4, 33.4 }, { 1, 1000, 1000 }, { 6, 6000, 1000 }, { 180, 180 * 40, 40 },
		{ 180, 0, 0 }, { 180, -5, 0 }, { 180, NAN, 0 }, { ~0ul, 1, 0 },
	};

	T_EQ_INT(GFXROUNDS_FRAMES >= VIDGFX_SPEED_FRAMES, 1);
	for (int i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		const double ms = GfxRounds_Time(&t, E_HALF, 0, rows[i].frames, rows[i].busy);

		if (!(fabs(ms - rows[i].ms) < 1e-9))
		{
			t_fail(__FILE__, __LINE__, "%lu frames in %f ms: %f", rows[i].frames, rows[i].busy, ms);
		}
	}
	/* 64 times as fast as the M6, and a little more */
	T_CHECK(GfxRounds_Time(&t, E_HALF, 0, 180, 180 * m6 / 63.9) > 0);
	T_CHECK(GfxRounds_Time(&t, E_HALF, 0, 180, 180 * m6 / 64.1) == 0);
	/* the slowest that is kept, and one that is not (GfxRounds_Add) */
	{
		gfxtimes_t k = t;

		T_CHECK(GfxRounds_Add(&k, E_HALF, 0, GfxRounds_Time(&t, E_HALF, 0, 1, GFXTIMES_LONGEST)) && k.t[0].ms > 0);
		T_CHECK(GfxRounds_Add(&k, E_HALF, 0, GfxRounds_Time(&t, E_HALF, 0, 1, GFXTIMES_LONGEST + 1)) && k.t[0].ms == 0);
	}
}

/* the looks that a device draws are those that its presets can have, one by one */
TEST(gfxrounds_the_looks_that_a_device_draws)
{
	static const int masks[] = { 0, 1, 2, 3, 7, 15 };

	for (int i = 0; i < 2 * (int)(sizeof(masks) / sizeof(masks[0])); i++)
	{
		const unsigned runs = GfxRounds_Runs(i & 1, masks[i / 2]);

		for (int look = 0; look < LOOKS; look++)
		{
			T_EQ_INT((runs >> look) & 1, VidRules_GfxRuns(look, i & 1, masks[i / 2]) != 0);
		}
		T_EQ_INT(runs >> LOOKS, 0);
		T_EQ_INT((runs >> STOCK) & 1, 1);	/* the last answer needs nothing */
		T_EQ_INT((runs & ~(1u << STOCK)) != 0, i & 1);
	}
	T_EQ_INT(GfxRounds_Runs(1, 15), ALL_RUN);
	T_EQ_INT(VidRules_GfxRuns(-1, 1, 15) || VidRules_GfxRuns(LOOKS, 1, 15), 0);
}

/* the demo gets heavier for Ray traced after a round's frames, so 30 ms that were read are too slow for Quality and 28 are
   not, whatever the chip's row says, at another size of the frame too, and for the preset in use. What is kept is what was
   read, and no other look is touched */
TEST(gfxrounds_ray_traced_counts_as_longer_than_it_was_read)
{
	static const struct { double read; int holds; } rows[] = { { 28, 1 }, { 28.48, 1 }, { 28.5, 0 }, { 30, 0 }, { 33, 0 } };

	for (int i = 0; i < 2 * 2 * 2 * (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		const int holds = rows[i / 8].holds, half = i & 1, hdr = i >> 2 & 1;
		const char *gpu = (i & 2) ? "10 Apple M6" : UNKNOWN_GPU;
		const gfxtimes_t t = Given(2560, 1440, (const double[][3]){ { E_HALF, 0, 3.77 }, { E_FULL, hdr, 7.6 },
			{ R_HALF, hdr, rows[i / 8].read }, { -1 } });
		gfxrounds_t in = { 2560, 1440, gpu, ALL_RUN, hdr, VIDGFX_QUALITY, E_FULL, 0, 0, 0 };
		char text[GFXTIMES_LEN];

		if (half)
		{
			/* half as many pixels hold it. The M6's own row says that 3/4 does too, in 29.7 ms, and 2/3 in 24.0. They
			   are taken to be as much longer than that as 1/2 was, 1.2 times and more: 3/4 is too slow then, and 2/3 too
			   where 1/2 was read at 33 */
			in.w = 1280;
			T_EQ_INT(GfxRounds_Look(&in, &t, VIDGFX_QUALITY), ((i & 2) && rows[i / 8].read <= 30) ? R_23 : R_HALF);
			continue;
		}
		T_EQ_INT(GfxRounds_Look(&in, &t, VIDGFX_QUALITY), holds ? R_HALF : E_FULL);
		T_EQ_INT(GfxRounds_Change(&in, &t), holds ? R_HALF : -1);
		in.look = R_HALF;
		T_EQ_INT(GfxRounds_Change(&in, &t), holds ? -1 : E_FULL);
		T_REQUIRE(GfxRounds_Text(&t, gpu, text, sizeof(text)));
		T_CHECK(strstr(text, va("=%.3f %s", rows[i / 8].read, gpu)) != NULL);
	}
	{
		/* 33 ms of Enhanced hold; so nothing is added there */
		const gfxtimes_t t = Given(2560, 1440, (const double[][3]){ { E_HALF, 0, 20 }, { E_FULL, 0, 33 }, { -1 } });
		const gfxrounds_t in = { 2560, 1440, UNKNOWN_GPU, ALL_RUN, 0, VIDGFX_CUSTOM, -1, 0, 0, 0 };

		T_EQ_INT(GfxRounds_Look(&in, &t, VIDGFX_QUALITY), E_FULL);
	}
}

/* TASK412: the edge for each preset, in what was read: the longest time that holds, and a thousandth of a ms more. On a chip
   whose name starts with "Apple A" that is a 1.7th of what the rate allows, with a row and without, at another size of the
   frame and for the preset in use. On every other chip it is all of it, so the same reading holds there */
TEST(gfxrounds_a_phones_time_counts_as_that_of_a_warm_one)
{
	static const struct { const char *gpu; int phone; } chips[] = { { "9 Apple A17 Pro GPU", 1 }, { UNKNOWN_PHONE, 1 },
		{ "9 Apple A", 1 }, { "9 Apple M4 GPU", 0 }, { "10 Apple M6", 0 }, { UNKNOWN_GPU, 0 }, { "9 Not Apple A17", 0 }, { "", 0 } };
	/* in thousandths of a ms: 1000 / 120, 1000 / 60 and 1000 / 30, and a 1.7th of each */
	static const int most[2][VIDGFX_COUNT] = { { 8333, 16666, 33333 }, { 4901, 9803, 19607 } };

	for (int n = 0; n < (int)(sizeof(chips) / sizeof(chips[0])) * VIDGFX_COUNT * 4; n++)
	{
		const char *gpu = chips[n / 4 / VIDGFX_COUNT].gpu;
		const int phone = chips[n / 4 / VIDGFX_COUNT].phone, p = n / 4 % VIDGFX_COUNT, half = n & 1, slow = n >> 1 & 1;
		/* half as many pixels take half of the time of this look */
		const gfxtimes_t t = Given(5120, 2880, (const double[][3]){
			{ E_HALF, 0, (most[phone][p] + slow) * (half ? 2 : 1) / 1000.0 }, { -1 } });
		const gfxtimes_t same = Given(5120, 2880, (const double[][3]){ { E_HALF, 0, (most[1][p] + 1) / 1000.0 }, { -1 } });
		gfxrounds_t in = { half ? 2560 : 5120, 2880, gpu, ALL_RUN, 0, p, STOCK, 0, 0, 0 };
		const int fails = t_failures();

		T_EQ_INT(GfxRounds_Look(&in, &t, p), slow ? STOCK : E_HALF);
		T_EQ_INT(GfxRounds_Change(&in, &t), slow ? -1 : E_HALF);
		in.look = E_HALF;
		T_EQ_INT(GfxRounds_Change(&in, &t), slow ? STOCK : -1);
		in.w = 5120;
		T_EQ_INT(GfxRounds_Look(&in, &same, p) == STOCK, phone);
		if (t_failures() != fails)
		{
			printf("  \"%s\", preset %d, half %d, slow %d\n", gpu, p, half, slow);
		}
	}
}

/* it comes on top of what a time of Ray traced counts, and it is in the half that a time without HDR has to leave. It is not on
   top of the row of a chip, which is that of a warm phone. A guess has it in it */
TEST(gfxrounds_a_phones_factor_and_the_other_rules)
{
	static const struct { int look, hdr; double holds; } rows[] = { { R_HALF, 0, 16.758 }, { E_HALF, 1, 9.803 } };

	for (int n = 0; n < 4; n++)
	{
		const int i = n / 2, slow = n % 2;
		const gfxtimes_t t = Given(5120, 2880, (const double[][3]){ { rows[i].look, 0, rows[i].holds + slow * 0.001 }, { -1 } });
		const gfxrounds_t in = { 5120, 2880, UNKNOWN_PHONE, ALL_RUN, rows[i].hdr, VIDGFX_CUSTOM, -1, 0, 0, 0 };

		T_EQ_INT(GfxRounds_Look(&in, &t, VIDGFX_QUALITY), slow ? STOCK : rows[i].look);
	}
	{
		/* an iPhone 15 Pro with nothing timed: 32.4 of 33.3 ms by the row, HDR in them */
		const gfxtimes_t none = { 2202, 1119, 0 };
		const gfxrounds_t in = { 2202, 1119, "9 Apple A17 Pro GPU", ALL_RUN, 1, VIDGFX_CUSTOM, -1, 0, 0, 0 };

		T_EQ_INT(GfxRounds_Look(&in, &none, VIDGFX_QUALITY), E_HALF);
	}
	{
		/* the first look could not be timed, so the guess says what comes next: 33.1 of 33.3 ms. By a phone's nothing holds */
		const gfxtimes_t failed = Given(2442, 1230, (const double[][3]){ { E_HALF, 0, 0 }, { -1 } });
		gfxrounds_t in = { 2442, 1230, UNKNOWN_GPU, ALL_RUN, 0, VIDGFX_CUSTOM, -1, 3, 30, 1 };
		int hdr;

		T_EQ_INT(GfxRounds_Next(&in, &failed, &hdr), E_34);
		in.gpu = UNKNOWN_PHONE;
		T_EQ_INT(GfxRounds_Next(&in, &failed, &hdr), -1);
	}
}

/* the table of docs/runbook/TASK412.md: an iPhone 15 Pro Max on which "measure speed" ran while it was cool, after three minutes
   of play and after twenty, by its row and as a phone that nobody measured */
TEST(gfxrounds_the_iphone_measured_cool_and_warm)
{
	static const double fps[] = { 58.9, 42.7, 35.1 };
	const device_t *d = &devices[3];

	for (int n = 0; n < 3 * 2 * 2; n++)
	{
		const int hdr = n / 3 % 2, cool = n % 3 == 0;
		play_t g;

		Start(&g, n / 6 ? UNKNOWN_PHONE : d->gpu, d->w, d->h, ALL_RUN, hdr, VIDGFX_CUSTOM, -1);
		Times(&g, d, d->fps[E_HALF] / fps[n % 3]);
		while (Round(&g))
		{
		}
		T_EQ_INT(g.played, 1);
		T_EQ_INT(GfxRounds_Look(&g.in, &g.t, VIDGFX_PERFORMANCE), STOCK);
		T_EQ_INT(GfxRounds_Look(&g.in, &g.t, VIDGFX_BALANCED), STOCK);
		T_EQ_INT(GfxRounds_Look(&g.in, &g.t, VIDGFX_QUALITY), (cool && !hdr) ? E_HALF : STOCK);
	}
}

/* a phone that was measured to the end while it was cool, and again when it takes 1.68 times as long, as that iPhone does after
   twenty minutes; the times of four devices, as those of a phone's chip that nobody measured, HDR, three presets and 61 widths.
   The second measurement is stopped after its first round: the times of the cool phone count longer by as much. So no preset is
   too heavy, and most get what this measurement gives at its end (same). By the one new time alone fewer do (alone). Cool
   again, a whole measurement gives what the first one gave, and one that is stopped does not always, for the long times stay
   until a look is timed again (cool_stop) */
TEST(gfxrounds_a_phone_measured_cool_and_then_warm)
{
	int plays = 0, same = 0, heavier = 0, alone = 0, cool_stop = 0;

	for (int n = 0; n < DEVICES * 2 * 3 * WIDTHS; n++)
	{
		const device_t *d = &devices[n % DEVICES];
		const int hdr = n / DEVICES % 2, p = n / DEVICES / 2 % 3, w = 1280 + n / DEVICES / 6 * 64;
		play_t g[3];	/* cool, warm, cool */
		gfxtimes_t saved;
		int first, stopped, one;

		for (int i = 0; i < 3; i++)
		{
			AtWidth(&g[i], d, 0, w, ALL_RUN, hdr, VIDGFX_CUSTOM, -1);
			g[i].in.gpu = UNKNOWN_PHONE;
			for (int k = 0; i == 1 && k < LOOKS; k++)
			{
				g[i].ms[0][k] *= 1.68;
				g[i].ms[1][k] *= 1.68;
			}
		}
		while (Round(&g[0]))
		{
		}
		first = GfxRounds_Look(&g[0].in, &g[0].t, p);
		Round(&g[1]);
		saved = g[1].t;
		GfxRounds_Keep(&saved, &g[0].t);
		T_EQ_INT(saved.n, g[0].t.n);
		stopped = GfxRounds_Look(&g[1].in, &saved, p);
		one = GfxRounds_Look(&g[1].in, &g[1].t, p);
		T_CHECK(stopped == STOCK || Real(&g[1], p, stopped) <= Limit(p) * (1 + 1e-4));
		while (Round(&g[1]))
		{
		}
		same += stopped == GfxRounds_Look(&g[1].in, &g[1].t, p);
		heavier += stopped < GfxRounds_Look(&g[1].in, &g[1].t, p);
		alone += one == GfxRounds_Look(&g[1].in, &g[1].t, p);
		for (int i = 0; Round(&g[2]); i++)
		{
			gfxtimes_t both = g[2].t;

			GfxRounds_Keep(&both, &saved);
			cool_stop += i == 0 && GfxRounds_Look(&g[2].in, &both, p) == first;
		}
		GfxRounds_Keep(&g[2].t, &saved);
		T_EQ_INT(GfxRounds_Look(&g[2].in, &g[2].t, p), first);
		plays++;
	}
	T_EQ_INT(plays, 1464);
	T_EQ_INT(same, 1351);
	T_EQ_INT(heavier, 0);
	T_EQ_INT(alone, 1182);
	T_EQ_INT(cool_stop, 1122);
}

/* what is written is read back, the same to the last digit, with the longest that there is */
TEST(gfxrounds_the_text_is_read_back)
{
	const gfxtimes_t t = Given(3456, 2234, (const double[][3]){ { E_HALF, 0, 12.285 }, { E_23, 0, 0 }, { E_FULL, 1, 31.5 },
		{ R_HALF, 0, 104.1666 }, { -1 } });
	char text[GFXTIMES_LEN], gpu[VIDGFX_SPEED_LEN], small[64];
	gfxtimes_t back, most = { 99999, 99999, 0 };

	T_REQUIRE(GfxRounds_Text(&t, M1MAX, text, sizeof(text)));
	T_EQ_STR(text, "v3 3456x2234 effects:0.5=12.285,effects:1:hdr=31.500,all:0.5=104.167 7 Apple M1 Max");
	T_REQUIRE(GfxRounds_Read(text, M1MAX, &back));
	T_CHECK(back.w == 3456 && back.h == 2234 && back.n == 3);
	T_CHECK(back.t[0].look == E_HALF && back.t[0].hdr == 0 && back.t[0].ms == t.t[0].ms);
	T_CHECK(back.t[1].look == E_FULL && back.t[1].hdr == 1 && back.t[1].ms == t.t[2].ms);
	T_CHECK(back.t[2].look == R_HALF && back.t[2].hdr == 0 && back.t[2].ms == t.t[3].ms);

	/* as config.cfg gives it back */
	Cvar_Set("gfxrounds_test", "");
	Cmd_ExecuteString(va("set gfxrounds_test \"%s\"", text));
	T_EQ_STR(Cvar_VariableString("gfxrounds_test"), text);

	for (int ms = 1; ms < 100000; ms += 7)
	{
		gfxtimes_t one = { 1, 1, 0 };

		GfxRounds_Add(&one, E_HALF, 0, ms / 1000.0 + 0.0003);
		T_REQUIRE(GfxRounds_Text(&one, "x", text, sizeof(text)) && GfxRounds_Read(text, "x", &back));
		T_CHECK(back.t[0].ms == one.t[0].ms);
	}

	for (int i = 0; i < GFXTIMES_MAX; i++)
	{
		GfxRounds_Add(&most, (i < 4) ? E_FULL + i : i - 4, 1, GFXTIMES_LONGEST);
	}
	memset(gpu, 'G', sizeof(gpu));
	gpu[sizeof(gpu) - 13] = '\0';	/* the longest that the older text takes */
	T_REQUIRE(GfxRounds_Text(&most, gpu, text, sizeof(text)));
	T_CHECK(GfxRounds_Read(text, gpu, &back) && back.n == GFXTIMES_MAX && back.w == 99999);

	/* nothing to keep, or no way to */
	memset(text, 'x', sizeof(text));
	T_CHECK(!GfxRounds_Text(&t, M1MAX, small, sizeof(small)) && !small[0]);
	for (size_t len = 1; len < strlen("v3 3456x2234 effects:0.5=12.285,effects:1:hdr=31.500,all:0.5=104.167 " M1MAX) + 1; len++)
	{
		T_CHECK(!GfxRounds_Text(&t, M1MAX, text, len) && !text[0] && text[len] == 'x');
	}
	T_CHECK(!GfxRounds_Text(&t, "", text, sizeof(text)) && !GfxRounds_Text(&t, NULL, text, sizeof(text)));
	T_CHECK(!GfxRounds_Text(&t, "9 a\"b", text, sizeof(text)) && !GfxRounds_Text(&t, "9 a\nb", text, sizeof(text)));
	most.n = 0;
	T_CHECK(!GfxRounds_Text(&most, M1MAX, text, sizeof(text)) && !GfxRounds_Text(&t, M1MAX, NULL, 0));
	GfxRounds_Add(&most, E_HALF, 0, 0);
	T_CHECK(!GfxRounds_Text(&most, M1MAX, text, sizeof(text)));
}

#define V3 "v3 3456x2234 "

/* broken and hostile texts give no times */
TEST(gfxrounds_a_broken_text_is_none)
{
	static const char *const bad[] = {
		"", " ", "v3", "v3 ", V3, V3 M1MAX, V3 " " M1MAX, "v3 3456x2234", "v3 3456 effects:0.5=12 " M1MAX,
		V3 "effects:0.5=12", V3 "effects:0.5=12 ", V3 "effects:0.5=12," M1MAX, V3 "effects:0.5=12, " M1MAX,
		V3 ",effects:0.5=12 " M1MAX, V3 "effects:0.5=12,,effects:1=30 " M1MAX, V3 "=12 " M1MAX,
		V3 "effects:0.5 " M1MAX, V3 "effects:0.5= " M1MAX, V3 "effects:0.5=12=13 " M1MAX,
		/* numbers that are none, or none of a frame */
		V3 "effects:0.5=0 " M1MAX, V3 "effects:0.5=0.0001 " M1MAX, V3 "effects:0.5=-12 " M1MAX,
		V3 "effects:0.5=nan " M1MAX, V3 "effects:0.5=inf " M1MAX, V3 "effects:0.5=1e3 " M1MAX,
		V3 "effects:0.5=0x10 " M1MAX, V3 "effects:0.5=1.2.3 " M1MAX, V3 "effects:0.5=. " M1MAX,
		V3 "effects:0.5=10001 " M1MAX, V3 "effects:0.5=99999999999999999999999999999999999999 " M1MAX,
		V3 "effects:0.5=12ms " M1MAX, V3 "effects:0.5=%s%n " M1MAX,
		/* sizes */
		"v3 0x2234 effects:0.5=12 " M1MAX, "v3 3456x0 effects:0.5=12 " M1MAX, "v3 -1x2234 effects:0.5=12 " M1MAX,
		"v3 100000x2234 effects:0.5=12 " M1MAX, "v3 3456x99999999999 effects:0.5=12 " M1MAX,
		"v3 3456X2234 effects:0.5=12 " M1MAX, "v3 34.5x2234 effects:0.5=12 " M1MAX, "v3  3456x2234 effects:0.5=12 " M1MAX,
		/* another GPU's, another mark, and no look that there is */
		V3 "effects:0.5=12 7 Apple M1", V3 "effects:0.5=12 " M1MAX " ", V3 "effects:0.5=12  " M1MAX,
		"v2 3456x2234 effects:0.5=12 " M1MAX, "v4 3456x2234 effects:0.5=12 " M1MAX, "V3 3456x2234 effects:0.5=12 " M1MAX,
		" " V3 "effects:0.5=12 " M1MAX, V3 "effects:0.4=12 " M1MAX, V3 "effect:0.5=12 " M1MAX,
		V3 "effects:0.5:hd=12 " M1MAX, V3 "effects:0.5:hdrr=12 " M1MAX,
		/* the texts of the versions before */
		"0.656000 v2 " M1MAX, "0.656 " M1MAX,
	};
	char text[4096];
	gfxtimes_t t;

	for (int i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++)
	{
		memset(&t, 0x55, sizeof(t));
		if (GfxRounds_Read(bad[i], M1MAX, &t) || t.n || t.w || t.h)
		{
			t_fail(__FILE__, __LINE__, "\"%s\" is read", bad[i]);
		}
	}
	T_CHECK(!GfxRounds_Read(NULL, M1MAX, &t) && !GfxRounds_Read(V3 "effects:0.5=12 ", "", &t) &&
		!GfxRounds_Read(V3 "effects:0.5=12 " M1MAX, NULL, &t));

	/* a look of another version is left out, and the last of two times counts */
	T_CHECK(GfxRounds_Read(V3 "effects:0.4=9,effects:0.5=12,paths:1:hdr:x=9,effects:0.5=13 " M1MAX, M1MAX, &t));
	T_CHECK(t.n == 1 && t.t[0].look == E_HALF && t.t[0].ms == 13);

	/* every start of a good text, and every one with a character of it changed: read as something sane, or not at all */
	T_REQUIRE(GfxRounds_Read(V3 "effects:0.5=12.285,effects:1:hdr=31.500 " M1MAX, M1MAX, &t));
	for (size_t i = 0; i < strlen(V3 "effects:0.5=12.285,effects:1:hdr=31.500 " M1MAX); i++)
	{
		snprintf(text, sizeof(text), "%s", V3 "effects:0.5=12.285,effects:1:hdr=31.500 " M1MAX);
		text[i] = '\0';
		T_CHECK(!GfxRounds_Read(text, M1MAX, &t));
		for (int c = 1; c < 256; c++)
		{
			text[i] = (char)c;
			snprintf(text + i + 1, sizeof(text) - i - 1, "%s", &(V3 "effects:0.5=12.285,effects:1:hdr=31.500 " M1MAX)[i + 1]);
			if (GfxRounds_Read(text, M1MAX, &t))
			{
				T_CHECK(t.w > 0 && t.w <= 99999 && t.h > 0 && t.h <= 99999 && t.n >= 1 && t.n <= 2);
				T_CHECK(t.t[0].ms > 0 && t.t[0].ms <= GFXTIMES_LONGEST);
			}
		}
	}

	/* more times than are kept: 9 looks that there are */
	snprintf(text, sizeof(text), V3 "all:1=9,all:0.75=9,all:0.6667=9,all:0.5=9,effects:1=9,effects:0.75=9,effects:0.6667=9,"
		"effects:0.5=9,off:1=9 " M1MAX);
	T_CHECK(!GfxRounds_Read(text, M1MAX, &t) && !t.n);
	/* and a very long one of looks that there are not */
	Q_strlcpy(text, V3, sizeof(text));
	while (strlen(text) < sizeof(text) - 64)
	{
		Q_strlcat(text, "nothing:1=9,", sizeof(text));
	}
	Q_strlcat(text, "nothing:1=9 " M1MAX, sizeof(text));
	T_CHECK(!GfxRounds_Read(text, M1MAX, &t) && !t.n);
}

/* the version before this one reads the text as no speed, and goes by its row or its guess, as for a device that was
   never measured; its own text is still read by the function that it had */
TEST(gfxrounds_the_versions_understand_each_other)
{
	static const char *const gpus[] = { "10 Apple M6", M1MAX, UNKNOWN_GPU, UNKNOWN_PHONE, "9 Apple A17 Pro GPU" };
	char text[GFXTIMES_LEN];

	for (int i = 0; i < (int)(sizeof(gpus) / sizeof(gpus[0])); i++)
	{
		for (int look = 0; look < LOOKS * 2; look++)
		{
			gfxtimes_t t = { 2560, 1440, 0 };

			T_CHECK(GfxRounds_Add(&t, look / 2, look % 2, 12.5) && GfxRounds_Text(&t, gpus[i], text, sizeof(text)));
			T_CHECK(VidRules_GfxSpeedKept(text, gpus[i]) == 0.0);
		}
		T_CHECK(VidRules_GfxSpeedText(0.05, gpus[i], text, sizeof(text)));
		T_CHECK(fabs(VidRules_GfxSpeedKept(text, gpus[i]) - 0.05 / Heat(gpus[i])) < 1e-9);
	}
}
