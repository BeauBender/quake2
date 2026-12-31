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
 * The rounds of "measure speed" (TASK411): which look of the graphics
 * presets (VidRules_GfxLook) to time next, which one each preset may use by
 * what was timed so far, and the text that keeps the times. Only sums: no
 * cvar, no clock, no GPU and nothing kept from call to call, so that the
 * unit tests run them. Whoever plays the rounds turns the clock, switches
 * the settings and writes the text.
 *
 * =======================================================================
 */

#ifndef CL_MENU_GFXROUNDS_H
#define CL_MENU_GFXROUNDS_H

#include <stddef.h>

#include "vidrules.h"

/* the limits of one measurement: its rounds, the frames that are timed in one, after the first 60, which are left out, the
   seconds that all of these may take, without the load before them, and the seconds in all, with the loads.
   GFXROUNDS_SECS follows from the frames: a look that holds 30 frames a second, the slowest preset's rate, draws 60 and
   GFXROUNDS_FRAMES in it. GFXROUNDS_ALL has room for GFXROUNDS_MOST rounds of that with 2 seconds of a load each */
#define GFXROUNDS_MOST 4
#define GFXROUNDS_FRAMES 180
#define GFXROUNDS_SECS 8
#define GFXROUNDS_ALL 40

/* a time of Ray traced counts as so many times what a round read, for the demo gets heavier for it after the round's frames.
   The M6 at 5120x2880, at 1/2: 92.24 ms in the frames 61 to 240 and 105.76 in all 688, 1.147 times as much; another run
   had 91 ms of 106 in its first hundred frames, 1.165, and a slow device times no more than those. The other looks need
   none: there the round reads 1.6 to 4.4 % more than the whole demo (docs/runbook/TASK411.md) */
#define GFXROUNDS_TRACED_LATER 1.17

/* a look takes clearly longer than in an earlier measurement where it takes more than so many times as long: then the device is
   a slower one than it was, a warm one say. The M6 had the same look within 1.1 % in three runs (docs/runbook/TASK411.md) */
#define GFXROUNDS_SLOWER 1.05

#define GFXTIMES_MAX 8          /* the times that are kept: those of two measurements */
#define GFXTIMES_LONGEST 10000  /* ms: no frame that is timed takes longer */
#define GFXTIMES_LEN 384        /* the text of GFXTIMES_MAX times and the name of a GPU */

typedef struct
{
	int look;               /* VidRules_GfxLook's index */
	int hdr;                /* it was drawn with r_hdr 1 */
	double ms;              /* a frame, on average, as it was read; 0: it was tried, and could not be timed */
} gfxtime_t;

typedef struct
{
	int w, h;               /* the output they were timed at, in pixels */
	int n;
	gfxtime_t t[GFXTIMES_MAX];
} gfxtimes_t;

typedef struct
{
	int w, h;               /* the output now; 0 x 0 is not known, and taken as VIDGFX_REF_W x VIDGFX_REF_H */
	const char *gpu;        /* r_gpu, whose row in vidrules.c counts where the chip was measured */
	unsigned runs;          /* the looks that this device draws, 1 << look for each */
	int hdr;                /* the display shows HDR, so Quality turns it on */
	int preset, look;       /* what is in use, with its look; VIDGFX_CUSTOM for the player's own settings */
	int rounds;             /* what is left: the rounds, */
	double secs;            /* and the seconds of GFXROUNDS_ALL */
	double load;            /* the longest load of a round so far, in seconds */
} gfxrounds_t;

/*
 * The look to time next and whether with HDR on, -1 when nothing is left to
 * time or it does not fit in what is left. First VIDGFX_SPEED_LOOK. Then, for
 * the preset in use, Quality, Balanced and Performance, the best Enhanced
 * look that is expected to hold the preset's rate, until that one is timed;
 * and for the preset in use its own look, where no better one held, but for a
 * Ray traced one: only a time of it can say that it is too slow. Ray traced
 * comes last, once, and where the expected time fits, whatever is in use
 * (GfxRounds_Change). No look is timed twice in the same way.
 *
 * A round begins only where a load as long as the longest so far and all of
 * GFXROUNDS_SECS fit in the seconds left; one of Ray traced has two loads
 * more, for the restarts of the renderer before and after it. The first
 * load is not known before it is over: whoever plays the rounds stops them
 * at GFXROUNDS_ALL.
 */
int GfxRounds_Next(const gfxrounds_t *in, const gfxtimes_t *t, int *hdr);

/*
 * The look that preset p gives: the best one that was timed and held its
 * rate, or that the row of a measured chip says will hold, unless the times
 * of this device speak against it. Else the last look, which has no ray
 * tracing. Quality with HDR takes the time of a look without it only where
 * that is within half of what the rate allows. Times of another output
 * are taken to follow its pixels, and those of Ray traced count as
 * GFXROUNDS_TRACED_LATER times as long, here and in the two others.
 */
int GfxRounds_Look(const gfxrounds_t *in, const gfxtimes_t *t, int p);

/*
 * The look that the preset in use changes to by the times of one
 * measurement, -1 for no change: a better one that was timed and held, just
 * as the preset draws it; or, where its own is too slow, the best that was
 * timed and held. Its own is too slow where it was timed and did not hold.
 * A Ray traced one is so too where it has no time that held, and is expected
 * to take longer than the rate allows by kept: t with the earlier times that
 * still stand (GfxRounds_Keep), those that GfxRounds_Look goes by from then
 * on. In place of a look that is too slow a time without HDR counts for
 * Quality with it as in GfxRounds_Look, where no look held with it, and the
 * last look, which is not timed, is the answer where none holds so either.
 * The row of a chip gives no look here, and the player's own settings are
 * never changed.
 */
int GfxRounds_Change(const gfxrounds_t *in, const gfxtimes_t *t, const gfxtimes_t *kept);

/* the looks that this device draws, for runs: VidRules_GfxRuns of each */
unsigned GfxRounds_Runs(int available, int modemask);

/*
 * What a round read, as the ms of a frame for GfxRounds_Add: frames of that
 * look, drawn at t's output in busy_ms of the GPU's time. 0, not timed, for
 * fewer than VIDGFX_SPEED_FRAMES, unless even the slowest preset's rate is
 * missed by them: a GPU that draws a frame in a second gets no 20 of them in
 * a round, and is too slow all the same. Also for a time that no GPU can
 * have, more than VIDGFX_SPEED_MOST times faster than the M6.
 */
double GfxRounds_Time(const gfxtimes_t *t, int look, int hdr, unsigned long frames, double busy_ms);

/* the times of a GPU that slows down as it warms up (VidRules_GfxWarms), as what its row says of it warm where they are
   less: a measurement takes seconds, and would be the cool device's. What is saved is what was read */
void GfxRounds_Warm(gfxtimes_t *t, const char *gpu);

/* one more time, in place of an earlier one of the same look with the same hdr; ms is rounded to what the text keeps. Not
   more than 0, not a number or above GFXTIMES_LONGEST: it could not be timed. 0 when there is no room or no such look */
int GfxRounds_Add(gfxtimes_t *t, int look, int hdr, double ms);

/* a measurement that was stopped: the times that kept has and now does not are put into now, where the output is the
   same, as long as there is room. None of them where a look that both have takes more than GFXROUNDS_SLOWER times as long
   now: they are too fast then. The other way round they stay, for they are on the safe side */
void GfxRounds_Keep(gfxtimes_t *now, const gfxtimes_t *kept);

/*
 * A look in a word, as the text below has it: "effects:0.5:hdr".
 */
const char *GfxRounds_Word(int look, int hdr, char word[VIDGFX_WORDLEN]);

/*
 * The text of VIDGFX_SPEED_CVAR, "v3 <width>x<height> <time>,<time> <r_gpu>",
 * a time being "<effects or all>:<r_metalfx_scale>[:hdr]=<ms>", as in
 * "v3 3456x2234 effects:0.5=12.285,effects:1:hdr=31.500 7 Apple M1 Max".
 * GfxRounds_Text writes what was timed: 1, or 0 and an empty text where there
 * is nothing or it does not fit. GfxRounds_Read: 1, or 0 and no times for a
 * text that is broken or another GPU's. A look that is no longer in the
 * table is left out. An older version's text, "<speed> v2 <r_gpu>", is not
 * read here but by VidRules_GfxSpeedKept, which takes this one for none, as
 * the older version does.
 */
int GfxRounds_Text(const gfxtimes_t *t, const char *gpu, char *out, size_t len);
int GfxRounds_Read(const char *text, const char *gpu, gfxtimes_t *t);

#endif
