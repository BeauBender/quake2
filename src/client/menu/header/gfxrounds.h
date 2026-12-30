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

/* the limits of one measurement: its rounds, the seconds that the frames of one may take, without the load before them,
   and the seconds in all, with the loads */
#define GFXROUNDS_MOST 4
#define GFXROUNDS_SECS 8
#define GFXROUNDS_ALL 40

#define GFXTIMES_MAX 8          /* the times that are kept: those of two measurements */
#define GFXTIMES_LONGEST 10000  /* ms: no frame that is timed takes longer */
#define GFXTIMES_LEN 384        /* the text of GFXTIMES_MAX times and the name of a GPU */

typedef struct
{
	int look;               /* VidRules_GfxLook's index */
	int hdr;                /* it was drawn with r_hdr 1 */
	double ms;              /* a frame, on average; 0: it was tried, and could not be timed */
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
 * and for the preset in use its own look, where no better one held: only
 * a time of it can say that it is too slow. Ray traced comes last, once, and
 * where the expected time fits. No look is timed twice in the same way.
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
 * are taken to follow its pixels.
 */
int GfxRounds_Look(const gfxrounds_t *in, const gfxtimes_t *t, int p);

/*
 * The look that the preset in use changes to by the times of one
 * measurement, -1 for no change: a better one that was timed and held, just
 * as the preset draws it, or a lighter one where its own was timed and was
 * too slow, the last look where no other held. The row of a chip changes
 * nothing, and the player's own settings are never changed.
 */
int GfxRounds_Change(const gfxrounds_t *in, const gfxtimes_t *t);

/* one more time, in place of an earlier one of the same look with the same hdr; ms is rounded to what the text keeps. Not
   more than 0, not a number or above GFXTIMES_LONGEST: it could not be timed. 0 when there is no room or no such look */
int GfxRounds_Add(gfxtimes_t *t, int look, int hdr, double ms);

/* a measurement that was stopped: the times that kept has and now does not are put into now, where the output is the
   same, as long as there is room */
void GfxRounds_Keep(gfxtimes_t *now, const gfxtimes_t *kept);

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
