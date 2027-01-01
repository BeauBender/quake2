/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 *
 * =======================================================================
 *
 * FIX570 (docs/runbook/FIX570.md): the share of the frames that a display
 * shows with display sync off. A model of the frames, the layer's three
 * drawables and a 60 Hz display in time steps of 0.1 ms, on the rules that
 * rmb_device.m runs (header/rmb_drain.h): when a frame takes the drawable
 * acquired ahead (rmb_present_takes, asked when the frame ends on the CPU
 * and when it is through the GPU), when the next one is asked for
 * (rmb_ahead_wants) and how many present slots there are (RMB_PRESENTS).
 * The model's display shows the newest picture it was given at each
 * refresh, and lets go of the one before then or late refreshes after; what
 * a real one does is measured, not tested here. Built and run by
 * tests/check-ref-metal.sh, with mutants of the header it must fail.
 */

#include <stdio.h>
#include <string.h>

#include "header/rmb_drain.h"

static int failures, checks;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* cpu and gpu are a frame's times, copy its present's */
typedef struct
{
	double drawn, shown;   /* a second */
	int held, waited;      /* frames that found every present slot held; the longest wait for a frame slot, in steps */
} pace_t;

#define PACE_FRAMES 1000
#define PACE_REFRESH 166
#define PACE_HZ (10000.0 / PACE_REFRESH)

static pace_t
pace_run(int cpu, int gpu, int copy, int late)
{
	enum { D_FREE, D_AHEAD, D_TAKEN, D_GIVEN, D_SHOWN, D_GONE };
	static struct { int slot, drawable, ends, done; } f[PACE_FRAMES];
	struct { int state, at; } d[RMB_FRAMES_IN_FLIGHT];   /* maximumDrawableCount */
	int slots[RMB_PRESENTS], frames = RMB_FRAMES_IN_FLIGHT, begun = 0, ended = 0, through = 0, ahead = -1, t, i, k;
	int given[RMB_FRAMES_IN_FLIGHT], since = 0, gpu_free = 0, shown = 0;
	pace_t r;

	memset(&r, 0, sizeof(r));
	memset(d, 0, sizeof(d));
	memset(slots, 0, sizeof(slots));   /* the time a slot is free from, -1 while a frame holds it */

	for (t = 1; through < PACE_FRAMES; t++)
	{
		if (t % PACE_REFRESH == 0)
		{
			int newest = -1;

			for (i = 0; i < RMB_FRAMES_IN_FLIGHT; i++)
			{
				if ((d[i].state == D_GIVEN) && (d[i].at <= t) && ((newest < 0) || (given[i] > given[newest])))
				{
					newest = i;
				}
			}

			for (i = 0; (newest >= 0) && (i < RMB_FRAMES_IN_FLIGHT); i++)
			{
				if ((i != newest) && ((d[i].state == D_SHOWN) || ((d[i].state == D_GIVEN) && (d[i].at <= t))))
				{
					d[i].at = t + ((d[i].state == D_SHOWN) ? late * PACE_REFRESH : 0);
					d[i].state = D_GONE;
				}
			}

			if (newest >= 0)
			{
				d[newest].state = D_SHOWN;
				shown++;
			}
		}

		for (i = 0; i < RMB_FRAMES_IN_FLIGHT; i++)
		{
			if ((d[i].state == D_GONE) && (d[i].at <= t))
			{
				d[i].state = D_FREE;
			}

			if ((d[i].state == D_FREE) && rmb_ahead_wants(1, 0, ahead >= 0))
			{
				d[i].state = D_AHEAD;
				ahead = i;
			}
		}

		/* the two places where a frame may take the drawable: k is the frame, its end or its GPU time over */
		for (i = 0; i < 2; i++)
		{
			const int done = (i == 1);

			k = done ? through : ended;

			if ((done && ((k >= ended) || (f[k].done > t))) || (!done && ((k >= begun) || (f[k].ends > t))))
			{
				continue;
			}

			if (!done)
			{
				f[k].done = ((gpu_free > t) ? gpu_free : t) + gpu;
				gpu_free = f[k].done;
				ended++;
			}

			if ((f[k].slot >= 0) && (f[k].drawable < 0) && rmb_present_takes(done))
			{
				if (ahead >= 0)
				{
					f[k].drawable = ahead;
					d[ahead].state = D_TAKEN;
					ahead = -1;
				}
				else
				{
					slots[f[k].slot] = t;   /* not presented: the slot comes back */
					f[k].slot = -1;
				}
			}

			if (done)
			{
				if (f[k].slot >= 0)
				{
					d[f[k].drawable].state = D_GIVEN;
					d[f[k].drawable].at = t + copy;
					given[f[k].drawable] = k;
					slots[f[k].slot] = t + copy;
				}

				frames++;
				through++;
			}
		}

		if ((begun == ended) && (begun < PACE_FRAMES))
		{
			if (!frames)
			{
				since++;
				continue;
			}

			r.waited = (since > r.waited) ? since : r.waited;
			since = 0;
			frames--;
			f[begun].slot = f[begun].drawable = -1;
			f[begun].ends = t + cpu;

			for (i = 0; (i < RMB_PRESENTS) && (f[begun].slot < 0); i++)
			{
				if ((slots[i] >= 0) && (slots[i] <= t))
				{
					f[begun].slot = i;
					slots[i] = -1;
				}
			}

			r.held += (f[begun].slot < 0);
			begun++;
		}
	}

	r.drawn = PACE_FRAMES * 10000.0 / t;
	r.shown = shown * 10000.0 / t;
	return r;
}

/*
 * Below the display's rate at least 95 percent of the frames are shown, above
 * it the display has a new picture at 95 percent of its refreshes at least;
 * at every rate the frames are drawn as fast as the CPU and the GPU can, and
 * none waits for a frame slot longer than the GPU takes for a frame.
 */
int
main(void)
{
	static const struct { int cpu, gpu, copy, late; } c[] = {
		{ 20, 312, 10, 0 },    /* 32 a second, the card's first look */
		{ 20, 312, 10, 1 },
		{ 20, 312, 320, 0 },   /* a present that waits on the GPU for a frame's time */
		{ 20, 154, 10, 0 },    /* 65 a second, its second */
		{ 20, 154, 10, 1 },
		{ 20, 154, 170, 0 },   /* a present that waits for a refresh */
		{ 20, 1060, 10, 0 },   /* 9.4 a second */
		{ 20, 172, 170, 0 },   /* 58 a second */
		{ 200, 20, 10, 0 },    /* the CPU is the limit: 50 and 59 a second */
		{ 170, 20, 10, 0 },
		{ 5, 20, 10, 0 },      /* 500 and 2000 a second */
		{ 5, 5, 10, 0 },
		{ 5, 5, 100, 0 },
	};
	int i;

	for (i = 0; i < (int)(sizeof(c) / sizeof(c[0])); i++)
	{
		const pace_t r = pace_run(c[i].cpu, c[i].gpu, c[i].copy, c[i].late);
		const double rate = 10000.0 / ((c[i].cpu > c[i].gpu) ? c[i].cpu : c[i].gpu);

		printf("rm_pace_test: cpu %.1f gpu %.1f copy %.1f late %d: %.1f drawn, %.1f shown a second (%.0f %%), %d without a slot\n",
				c[i].cpu / 10.0, c[i].gpu / 10.0, c[i].copy / 10.0, c[i].late, r.drawn, r.shown,
				100.0 * r.shown / r.drawn, r.held);
		CHECK(r.drawn >= 0.99 * rate);
		CHECK(r.shown >= 0.95 * ((rate < PACE_HZ) ? r.drawn : PACE_HZ));
		CHECK(r.waited <= c[i].gpu);
		CHECK(r.held == 0);
	}

	/* an acquisition only with display sync off, one at a time, and none while a drawable is held */
	CHECK(rmb_ahead_wants(1, 0, 0) && !rmb_ahead_wants(0, 0, 0) && !rmb_ahead_wants(1, 1, 0) && !rmb_ahead_wants(1, 0, 1));
	/* never for a frame still on the GPU at the bound: its target is not whole */
	CHECK(rmb_present_takes(1) && !rmb_present_takes(0));

	printf("rm_pace_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
