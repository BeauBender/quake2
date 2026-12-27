/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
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
 * =======================================================================
 *
 * The settings optimizer's search (TASK203; docs/plans/settings-optimizer.md,
 * section 4). Each ranked priority has a ladder from its dearest position
 * (0) to its cheapest. The first candidate is the top of every ladder the
 * device can run; while a candidate misses the target, the lowest-ranked
 * priority with a step moves to its cheapest, and the first that meets it
 * is bisected for its dearest passing position; the rounds left buy back
 * the lower priorities one step at a time, the highest-ranked first.
 *
 * OptSearch_Next replays the whole search from the start over the trials
 * recorded so far, looking each candidate up by the cvar values it sets,
 * and stops at the first candidate not yet measured. So the search keeps
 * no state between calls but the measurements, and the same inputs give
 * the same candidates. Every loop is bounded by the ladders' lengths and
 * the round cap.
 *
 * A setting that the presentation in force decides is never a step, nor
 * set by a candidate (FIX449): the renderer would run its own value. The
 * same holds for r_rt_gunshadow while Ray traced traces the models, and for
 * r_metalfx while r_rt_denoiser 2 runs the denoised scaler (FIX474). What
 * is left, a candidate sets to what the renderer runs of it (Runs, FIX490),
 * so two candidates that draw the same picture are one, timed once.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/optsearch.h"
#include "header/vidrules.h"
#include "../refresh/metal/common/rm_fx_fallback.h"
#include "../refresh/metal/common/rm_fx_reader.h"
#include "../refresh/metal/common/rm_gun_reader.h"
#include "../refresh/metal/common/rm_pres_table.h"

_Static_assert(OPT_PRES_STOCK == RM_PRES_STOCK && OPT_PRES_ENHANCED == RM_PRES_ENHANCED &&
	OPT_PRES_RETRO == RM_PRES_RETRO && OPT_PRES_RTPRIMARY == RM_PRES_RTPRIMARY,
	"the search's presentations are the table's");

#define OPT_MAXFRAMES 8192
#define OPT_BAND 0.03f   /* the noise band, a fraction of the target (plan, section 4.6) */
#define OPT_SMALLEST 0.34f   /* the resolution ladder's last step */
#define OPT_BYPRES "set by the presentation"
#define OPT_BYDN "set by the denoiser"
#define OPT_UNREAD (-1.0f)   /* Runs: the renderer runs nothing of the cvar */

static const char *const opt_words[OPT_NPRI] = {
	"resolution", "rt", "hdr", "upscale", "denoise", "presentation"
};

static const char *const opt_cvars[OPT_NCV] = {
	"r_rt_shadows", "r_rt_sun", "r_rt_ao", "r_rt_water", "r_rt_gunshadow",
	"r_rt_ao_rays", "r_rt_ao_scale", "r_rt_water_hits", "r_hdr", "r_metalfx", "r_metalfx_scale"
};

static const char *const opt_pres_names[] = { "Stock", "Enhanced", "Retro", "Ray traced" };

const char *
OptSearch_Word(int pri)
{
	return (pri >= 0 && pri < OPT_NPRI) ? opt_words[pri] : NULL;
}

int
OptSearch_Priority(const char *word)
{
	for (int i = 0; word && i < OPT_NPRI; i++)
	{
		if (!strcmp(word, opt_words[i]))
		{
			return i;
		}
	}
	return -1;
}

const char *
OptSearch_CvarName(int cv)
{
	return (cv >= 0 && cv < OPT_NCV) ? opt_cvars[cv] : NULL;
}

int
OptSearch_ParseRank(const char *text, int rank[OPT_NPRI], int *n, char *err, size_t errlen)
{
	int seen[OPT_NPRI] = { 0 };

	*n = 0;
	if (errlen)
	{
		err[0] = '\0';
	}
	while (text && *text)
	{
		char word[16];
		size_t len = 0;
		int p;

		while (*text == ' ')
		{
			text++;
		}
		if (!*text)
		{
			break;
		}
		while (text[len] && text[len] != ' ')
		{
			len++;
		}
		if (len >= sizeof(word) || (p = (memcpy(word, text, len), word[len] = '\0', OptSearch_Priority(word))) < 0)
		{
			snprintf(err, errlen, "a word is not a priority; the words: %s %s %s %s %s %s", opt_words[0],
				opt_words[1], opt_words[2], opt_words[3], opt_words[4], opt_words[5]);
			return 0;
		}
		if (seen[p])
		{
			snprintf(err, errlen, "%s is given twice", word);
			return 0;
		}
		seen[p] = 1;
		rank[(*n)++] = p;
		text += len;
	}
	return 1;
}

int
OptSearch_ParseTarget(const char *text, float *ms)
{
	char *end;
	double v;

	if (!text || !text[0] || text[0] == ' ')
	{
		return 0;
	}
	v = strtod(text, &end);
	if (end == text || !(v > 0.0) || v > 1000000.0)
	{
		return 0;
	}
	if (!strcmp(end, "ms"))
	{
		*ms = (float)v;
		return 1;
	}
	/* a rate below one frame a second is no target: 1e-300 would give an infinite frame time */
	if (*end || v < 1.0)
	{
		return 0;
	}
	*ms = (float)(1000.0 / v);
	return 1;
}

int
OptSearch_ParseStat(const char *text, int *stat)
{
	if (!text)
	{
		return 0;
	}
	if (!strcmp(text, "mean"))
	{
		*stat = OPT_STAT_MEAN;
		return 1;
	}
	if (text[0] == 'p' && text[1] >= '0' && text[1] <= '9' && text[2] >= '0' && text[2] <= '9' && !text[3])
	{
		const int v = (text[1] - '0') * 10 + (text[2] - '0');

		if (v >= 50 && v <= 99)
		{
			*stat = v;
			return 1;
		}
	}
	return 0;
}

static int
FloatCmp(const void *a, const void *b)
{
	const float x = *(const float *)a, y = *(const float *)b;

	return (x > y) - (x < y);
}

int
OptSearch_Stats(const long long *t_us, int n, float warmup, int stat, optmeasure_t *out)
{
	static float ft[OPT_MAXFRAMES];
	const long long skip = (long long)(warmup * 1000000.0f);
	double sum = 0.0;
	int k = 0, idx;

	memset(out, 0, sizeof(*out));
	if (!t_us || n < 2)
	{
		return 0;
	}
	for (int i = 1; i < n && k < OPT_MAXFRAMES; i++)
	{
		if (t_us[i] - t_us[0] > skip)
		{
			ft[k] = (float)(t_us[i] - t_us[i - 1]) / 1000.0f;
			sum += ft[k];
			k++;
		}
	}
	if (!k)
	{
		return 0;
	}
	qsort(ft, (size_t)k, sizeof(ft[0]), FloatCmp);
	out->mean_ms = (float)(sum / k);
	/* the nearest rank */
	idx = (int)ceil(0.95 * k) - 1;
	out->p95_ms = ft[(idx < 0) ? 0 : idx];
	if (stat == OPT_STAT_MEAN)
	{
		out->stat_ms = out->mean_ms;
	}
	else
	{
		idx = (int)ceil(stat / 100.0 * k) - 1;
		out->stat_ms = ft[(idx < 0) ? 0 : idx];
	}
	out->seconds = (float)(t_us[n - 1] - t_us[0]) / 1000000.0f;
	return 1;
}

static void
Line(optsearch_t *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void
Line(optsearch_t *s, const char *fmt, ...)
{
	va_list ap;

	if (s->nlines >= OPT_MAXLINES)
	{
		return;
	}
	va_start(ap, fmt);
	vsnprintf(s->lines[s->nlines++], OPT_LINELEN, fmt, ap);
	va_end(ap);
}

static int
Ranked(const optsearch_t *s, int p)
{
	for (int i = 0; i < s->in.nrank; i++)
	{
		if (s->in.rank[i] == p)
		{
			return 1;
		}
	}
	return 0;
}

static int
RankOf(const optsearch_t *s, int p)
{
	for (int i = 0; i < s->in.nrank; i++)
	{
		if (s->in.rank[i] == p)
		{
			return i;
		}
	}
	return OPT_NPRI;
}

/* appends one step to ladder p: the previous position's values with cv at v */
static void
Step(optsearch_t *s, int p, int cv, float v)
{
	const int k = s->nsteps[p];

	if (k >= OPT_MAXSTEPS)
	{
		return;
	}
	if (k > 0)
	{
		memcpy(s->steps[p][k], s->steps[p][k - 1], sizeof(s->steps[p][k]));
	}
	s->steps[p][k][cv] = v;
	s->stepset[p][cv] = 1;
	snprintf(s->stepname[p][k], sizeof(s->stepname[p][k]), "%s %g", opt_cvars[cv], (double)v);
	s->nsteps[p]++;
}

/* the cvar that step k of ladder p turns */
static int
StepCvar(const optsearch_t *s, int p, int k)
{
	int cv = 0;

	while (cv < OPT_NCV - 1 && s->steps[p][k][cv] == s->steps[p][k - 1][cv])
	{
		cv++;
	}
	return cv;
}

/*
 * FIX474: whether the renderer reads r_rt_gunshadow: while Ray traced traces the models it keeps the weapon out of the
 * traced scene, whatever the cvar is. The rule is the renderer's own (common/rm_gun_reader.h).
 */
static int
GunShadowRead(const optinput_t *in)
{
	float direct = 0;

	rm_pres_row(in->presentation, "r_rt_direct", &direct);
	return rm_rtm_gunshadow(1, rm_rtm_wants(in->rt_available, 0, in->direct_models,
		rm_rtdir_on(in->presentation, direct, in->rt_available, 0)));
}

/*
 * FIX449: 1 when the presentation decides cvar cv, with the value it reads it as in *v (when not NULL): a row of the
 * renderer's own table (common/rm_pres_table.h). A presentation that traces rays decides nothing on a device that
 * cannot: the renderer draws Stock there (rm_pres_decide).
 */
static int
Decided(const optinput_t *in, int cv, float *v)
{
	if (cv == OPT_CV_GUNSHADOW && !GunShadowRead(in))
	{
		if (v)
		{
			*v = 0;
		}
		return 1;
	}
	return (in->rt_available || !rm_pres_needs_rt(in->presentation)) && rm_pres_row(in->presentation, opt_cvars[cv], v);
}

/*
 * FIX474: whether a ray-traced effect runs with rt at position at: the step's switches where the search turns them,
 * else the player's, each as the presentation reads it (the menu's copy of rm_rtfx_wanted)
 */
static int
EffectOn(const optsearch_t *s, int at)
{
	float sw[VIDTUNE_ACCUM_ROWS];

	for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
	{
		const int cv = OPT_CV_SHADOWS + k;

		sw[k] = s->stepset[OPT_RT][cv] ? s->steps[OPT_RT][at][cv] : s->in.player_rt[k];
	}
	return VidRules_EffectsWanted("metal", s->in.rt_available, (float)s->in.presentation, NULL, sw, NULL, s->in.sun_sky);
}

/*
 * FIX490: whether the effect that reads cvar cv is on with rt at position at: the AO for its rays and its size, the
 * water for its hits, and for every other cvar any effect at all (any, EffectOn's answer there). A search that sets a
 * cost setting has rt's ladder, whose top turns on each effect that the presentation does not decide
 */
static int
ReaderOn(const optsearch_t *s, int cv, int at, int any)
{
	const int sw = (cv == OPT_CV_WATER_HITS) ? OPT_CV_WATER : (cv == OPT_CV_AO_RAYS || cv == OPT_CV_AO_SCALE) ?
		OPT_CV_AO : -1;
	float v;

	if (sw < 0)
	{
		return any;
	}
	v = s->steps[OPT_RT][at][sw];
	Decided(&s->in, sw, &v);
	return v != 0;
}

/*
 * FIX490: what the renderer runs of cvar cv at v, effect being whether an effect that reads it is on (ReaderOn);
 * OPT_UNREAD for nothing. It is the one answer to whether two candidates draw the same picture. The sun is no effect on
 * a map with too little sky (RM_RTSun_SkyOk), the weapon is in no scene while no effect traces one (RM_RT_Frame), the
 * AO and the water read their cost settings while they trace (RM_RTAO_View, RM_RTW_View), and a scaler that the device
 * lacks, or the denoised one with no effect on, runs as the next below it (rm_fx_run).
 */
static float
Runs(const optinput_t *in, int cv, float v, int effect)
{
	int fx;

	switch (cv)
	{
		case OPT_CV_SUN:
			return in->sun_sky ? v : OPT_UNREAD;
		case OPT_CV_GUNSHADOW:
		case OPT_CV_AO_RAYS:
		case OPT_CV_AO_SCALE:
		case OPT_CV_WATER_HITS:
			return effect ? v : OPT_UNREAD;
		case OPT_CV_METALFX:
			fx = rm_fx_fallback(rm_fx_read(v), (unsigned)in->metalfx_modes);
			return (float)((fx == 3 && !effect) ? rm_fx_fallback(2, (unsigned)in->metalfx_modes) : fx);
		default:
			return v;
	}
}

/* FIX490: whether denoise's r_metalfx 3 runs with rt at position at: with no effect on there is nothing to denoise */
static int
Denoises(const optsearch_t *s, int at)
{
	return Runs(&s->in, OPT_CV_METALFX, 3, EffectOn(s, at)) == 3;
}

/*
 * FIX449: the scaler that runs in a view of this scale whatever r_metalfx is, effect being whether a ray-traced effect
 * is on; -1 where r_metalfx counts. The menu's copy of the renderer's rules (rm_pres_fx, rm_dn_metalfx) says when: Ray
 * traced's row holds only for a view smaller than the output, and never without the temporal scaler. FIX474: Retro
 * runs none, with a row or without (RM_FX_Begin), and r_rt_denoiser 2 runs the denoised one over every row.
 */
static int
ScalerDecided(const optinput_t *in, float scale, int effect)
{
	const int d = VidRules_MetalFXDecidedDn("metal", in->rt_available, (float)in->presentation, in->metalfx_modes,
		scale, 0, in->denoiser, effect, NULL);
	float v;

	if (d == 0 || d == 3 || (d < 0 && in->presentation == OPT_PRES_RTPRIMARY))
	{
		return d;
	}
	if (!Decided(in, OPT_CV_METALFX, &v))
	{
		return -1;
	}
	return (int)Runs(in, OPT_CV_METALFX, v, effect);
}

/* FIX449: ScalerDecided at the size and with the effects that resolution and rt give at pos */
static int
ScalerDecidedAt(const optsearch_t *s, const int pos[OPT_NPRI])
{
	return ScalerDecided(&s->in, s->nsteps[OPT_RESOLUTION] ?
		s->steps[OPT_RESOLUTION][pos[OPT_RESOLUTION]][OPT_CV_SCALE] : s->scale, EffectOn(s, pos[OPT_RT]));
}

/* FIX474: whether it is r_rt_denoiser 2 that decides the scaler with rt at position at, whatever the view's size */
static int
DenoiserDecides(const optsearch_t *s, int at)
{
	return VidRules_MetalFXDecidedDn("metal", s->in.rt_available, (float)s->in.presentation, s->in.metalfx_modes,
		s->scale, 0, s->in.denoiser, EffectOn(s, at), NULL) == 3;
}

/* FIX449: 1 when no step of priority p changes the picture at pos, since the presentation or the denoiser decides the
   scaler there, or (FIX490) since there is nothing to denoise */
static int
Idle(const optsearch_t *s, int p, const int pos[OPT_NPRI])
{
	return s->nsteps[p] && (p == OPT_UPSCALE || p == OPT_DENOISE) &&
		((ScalerDecidedAt(s, pos) >= 0) || (p == OPT_DENOISE && !Denoises(s, pos[OPT_RT])));
}

/* the rt ladder: the top, the cost settings dearest first, then the switches the presentation leaves, dearest first */
static void
BuildRT(optsearch_t *s)
{
	/* what the presentation reads each switch as: -1 for the player's (the search may turn it) */
	float fixed[5] = { -1, -1, -1, -1, -1 };
	int order[4] = { OPT_CV_AO, OPT_CV_WATER, OPT_CV_SUN, OPT_CV_SHADOWS };
	const int hint_of[4] = { 2, 3, 1, 0 };   /* hint_ms index of order[i] at start */
	float cost[4];

	for (int cv = OPT_CV_SHADOWS; cv <= OPT_CV_GUNSHADOW; cv++)
	{
		Decided(&s->in, cv, &fixed[cv]);
	}

	/* the top: position 0 */
	s->nsteps[OPT_RT] = 1;
	for (int cv = OPT_CV_SHADOWS; cv <= OPT_CV_GUNSHADOW; cv++)
	{
		if (fixed[cv] < 0)
		{
			s->steps[OPT_RT][0][cv] = 1;
			s->stepset[OPT_RT][cv] = 1;
		}
	}
	for (int cv = OPT_CV_AO_RAYS; cv <= OPT_CV_WATER_HITS; cv++)
	{
		/* a cost setting of an effect that the presentation turns off turns nothing */
		if (ReaderOn(s, cv, 0, 1) && !Decided(&s->in, cv, NULL))
		{
			s->steps[OPT_RT][0][cv] = (cv == OPT_CV_AO_RAYS) ? 2 : 1;
			s->stepset[OPT_RT][cv] = 1;
		}
	}
	snprintf(s->stepname[OPT_RT][0], sizeof(s->stepname[OPT_RT][0]), "rt at its top");

	if (s->stepset[OPT_RT][OPT_CV_WATER_HITS])
	{
		Step(s, OPT_RT, OPT_CV_WATER_HITS, 0);
	}
	if (s->stepset[OPT_RT][OPT_CV_AO_RAYS])
	{
		Step(s, OPT_RT, OPT_CV_AO_RAYS, 1);
	}
	if (s->stepset[OPT_RT][OPT_CV_AO_SCALE])
	{
		Step(s, OPT_RT, OPT_CV_AO_SCALE, 0.5f);
		Step(s, OPT_RT, OPT_CV_AO_SCALE, 0.33f);
	}

	/* the switches: the probe's hints, dearest first, ties in the fixed order; with none, the fixed order */
	for (int i = 0; i < 4; i++)
	{
		cost[i] = s->in.have_hints ? s->in.hint_ms[hint_of[i]] : 0.0f;
	}
	for (int i = 1; i < 4; i++)
	{
		for (int j = i; j > 0 && cost[j] > cost[j - 1]; j--)
		{
			const float c = cost[j];
			const int o = order[j];

			cost[j] = cost[j - 1];
			order[j] = order[j - 1];
			cost[j - 1] = c;
			order[j - 1] = o;
		}
	}
	for (int i = 0; i < 4; i++)
	{
		if (fixed[order[i]] < 0)
		{
			Step(s, OPT_RT, order[i], 0);
		}
	}
	/* no r_rt_stats line of its own, so no hint can place it: last */
	if (fixed[OPT_CV_GUNSHADOW] < 0)
	{
		Step(s, OPT_RT, OPT_CV_GUNSHADOW, 0);
	}

	/* the top alone: the presentation leaves nothing to turn (Retro) */
	if (s->nsteps[OPT_RT] == 1)
	{
		s->nsteps[OPT_RT] = 0;
		snprintf(s->why[OPT_RT], sizeof(s->why[OPT_RT]), OPT_BYPRES);
		return;
	}
	for (int cv = OPT_CV_SHADOWS; cv <= OPT_CV_WATER_HITS; cv++)
	{
		if (Decided(&s->in, cv, NULL))
		{
			snprintf(s->why[OPT_PRESENTATION] + strlen(s->why[OPT_PRESENTATION]),
				sizeof(s->why[OPT_PRESENTATION]) - strlen(s->why[OPT_PRESENTATION]), "%s%s",
				s->why[OPT_PRESENTATION][0] ? " " : "", opt_cvars[cv]);
		}
	}
}

/*
 * TASK205: the starting candidates by device class. No measured row exists
 * yet (#539 and #249 are open), so the table is empty. A row is
 * { "<class>", { [OPT_RT] = p, ... } }: the position on each ladder the first
 * candidate would take, with its source in docs/plans/settings-optimizer.md.
 * The class is OptSearch_StartClass's. Nothing reads the table at run time
 * until #1361.
 */
static const optstart_t opt_start_table[] = {
	/* the rows go above this */
	{ NULL, { 0 } }   /* ends the rows and keeps the array non-empty; never matched */
};

const optstart_t *
OptSearch_StartTable(int *n)
{
	/* the rows up to the NULL one */
	for (*n = 0; *n < (int)(sizeof(opt_start_table) / sizeof(opt_start_table[0])) &&
		opt_start_table[*n].device_class; (*n)++)
	{
	}
	return opt_start_table;
}

const optstart_t *
OptSearch_StartFor(const char *device_class, const optstart_t *table, int n)
{
	if (!device_class || !table)
	{
		return NULL;
	}
	for (int i = 0; i < n; i++)
	{
		if (table[i].device_class && !strcmp(table[i].device_class, device_class))
		{
			return &table[i];
		}
	}
	return NULL;
}

void
OptSearch_StartClass(const optinput_t *in, char *out, size_t size)
{
	snprintf(out, size, "rt%d-fx%d", in->rt_available ? 1 : 0, in->metalfx_modes);
}

void
OptSearch_Init(optsearch_t *s, const optinput_t *in)
{
	const int scalers = in->metalfx_modes & (2 | 4 | 8);
	/* the largest scale of the run: the presentation's, the top of resolution's ladder, else the player's */
	float largest = 1.0f;
	int fx_smallest, res_set, fx_set, up_ok, dn_ok, effect_low, by_dn;

	memset(s, 0, sizeof(*s));
	s->in = *in;
	if (s->in.nrank < 0 || s->in.nrank > OPT_NPRI)
	{
		s->in.nrank = 0;
	}
	if (s->in.rounds < 1)
	{
		s->in.rounds = 1;
	}
	if (s->in.rounds > OPT_MAXROUNDS)
	{
		s->in.rounds = OPT_MAXROUNDS;
	}
	if (!(s->in.seconds > 0.0f))
	{
		s->in.seconds = 1.0f;
	}
	if (s->in.presentation < OPT_PRES_STOCK || s->in.presentation > OPT_PRES_RTPRIMARY)
	{
		s->in.presentation = OPT_PRES_STOCK;
	}
	s->best = -1;

	/* rt */
	if (!in->rt_available)
	{
		snprintf(s->why[OPT_RT], sizeof(s->why[OPT_RT]), "ray tracing is not available on this device");
	}
	else if (Ranked(s, OPT_RT))
	{
		BuildRT(s);
	}

	/* FIX449: the scaler that runs in the smallest view whatever r_metalfx is, whether the presentation decides the
	   view's size (its own row, or no scaler ever, so always full size), and whether r_metalfx counts nowhere in the run.
	   FIX474: an effect that is on at rt's cheapest step is on at each of them */
	effect_low = EffectOn(s, s->nsteps[OPT_RT] ? s->nsteps[OPT_RT] - 1 : 0);
	fx_smallest = ScalerDecided(&s->in, OPT_SMALLEST, EffectOn(s, 0));
	res_set = Decided(in, OPT_CV_SCALE, NULL) || (fx_smallest == 0);
	if (!Decided(in, OPT_CV_SCALE, &largest) && (res_set || !Ranked(s, OPT_RESOLUTION)))
	{
		largest = in->player_scale;
	}
	s->scale = largest;
	fx_set = (ScalerDecided(&s->in, largest, effect_low) >= 0);
	/* with r_rt_denoiser 2 denoise has no step: 3 is what runs with an effect on, and is no scaler of its own with none */
	by_dn = DenoiserDecides(s, 0);

	/* hdr */
	if (in->hdr_why)
	{
		snprintf(s->why[OPT_HDR], sizeof(s->why[OPT_HDR]), "%s", in->hdr_why);
	}
	else if (Decided(in, OPT_CV_HDR, NULL))
	{
		snprintf(s->why[OPT_HDR], sizeof(s->why[OPT_HDR]), OPT_BYPRES);
	}
	else if (Ranked(s, OPT_HDR))
	{
		Step(s, OPT_HDR, OPT_CV_HDR, 1);
		Step(s, OPT_HDR, OPT_CV_HDR, 0);
	}

	/* upscale and denoise: one cvar, r_metalfx */
	up_ok = Ranked(s, OPT_UPSCALE) && (in->metalfx_modes & (2 | 4)) && !fx_set;
	dn_ok = Ranked(s, OPT_DENOISE) && (in->metalfx_modes & 8) && in->rt_available && !fx_set && !by_dn;
	if (!(in->metalfx_modes & (2 | 4)))
	{
		snprintf(s->why[OPT_UPSCALE], sizeof(s->why[OPT_UPSCALE]), "no MetalFX scaler on this device");
	}
	else if (fx_set)
	{
		snprintf(s->why[OPT_UPSCALE], sizeof(s->why[OPT_UPSCALE]), "%s", by_dn ? OPT_BYDN : OPT_BYPRES);
	}
	if (!(in->metalfx_modes & 8))
	{
		snprintf(s->why[OPT_DENOISE], sizeof(s->why[OPT_DENOISE]), "%s",
			scalers ? "no denoised scaler on this device" : "no MetalFX scaler on this device");
	}
	else if (!in->rt_available)
	{
		snprintf(s->why[OPT_DENOISE], sizeof(s->why[OPT_DENOISE]), "ray tracing is not available on this device");
	}
	else if (fx_set || by_dn)
	{
		snprintf(s->why[OPT_DENOISE], sizeof(s->why[OPT_DENOISE]), "%s", by_dn ? OPT_BYDN : OPT_BYPRES);
	}
	else if (!Denoises(s, 0))
	{
		/* FIX490: in the whole run, as rt's top has them all on; denoise still brings the scaler that 3 runs as */
		snprintf(s->why[OPT_DENOISE], sizeof(s->why[OPT_DENOISE]),
			"nothing to denoise, no ray-traced effect is on: r_metalfx 3 runs as %g",
			(double)Runs(in, OPT_CV_METALFX, 3, 0));
	}

	/* resolution: a scaler on the device, and one chosen, by the presentation too (rule 3 of section 4.1) */
	if (!scalers)
	{
		snprintf(s->why[OPT_RESOLUTION], sizeof(s->why[OPT_RESOLUTION]), "no MetalFX scaler on this device");
	}
	else if (res_set)
	{
		snprintf(s->why[OPT_RESOLUTION], sizeof(s->why[OPT_RESOLUTION]), OPT_BYPRES);
	}
	else if (Ranked(s, OPT_RESOLUTION))
	{
		Step(s, OPT_RESOLUTION, OPT_CV_SCALE, 1);
		if (!(in->metalfx_modes & (2 | 4)) && !effect_low)
		{
			snprintf(s->why[OPT_RESOLUTION], sizeof(s->why[OPT_RESOLUTION]),
				"the view is drawn at full size because the device's one scaler needs a ray-traced effect");
		}
		else if (up_ok || dn_ok || Runs(in, OPT_CV_METALFX, in->player_metalfx, effect_low) > 0 || fx_smallest > 0)
		{
			Step(s, OPT_RESOLUTION, OPT_CV_SCALE, 0.75f);
			Step(s, OPT_RESOLUTION, OPT_CV_SCALE, 0.5f);
			Step(s, OPT_RESOLUTION, OPT_CV_SCALE, OPT_SMALLEST);
		}
		else
		{
			snprintf(s->why[OPT_RESOLUTION], sizeof(s->why[OPT_RESOLUTION]),
				"the view is drawn at full size because no scaler is chosen");
		}
	}

	if (up_ok)
	{
		if (in->metalfx_modes & 4)
		{
			Step(s, OPT_UPSCALE, OPT_CV_METALFX, 2);
		}
		if (in->metalfx_modes & 2)
		{
			Step(s, OPT_UPSCALE, OPT_CV_METALFX, 1);
		}
		/* no scaler is the cheapest step only while the view is drawn at full size (rule 2) */
		if (rm_fx_full(largest))
		{
			Step(s, OPT_UPSCALE, OPT_CV_METALFX, 0);
		}
	}
	if (dn_ok)
	{
		Step(s, OPT_DENOISE, OPT_CV_METALFX, 3);
		Step(s, OPT_DENOISE, OPT_CV_METALFX, (float)rm_fx_fallback(2, (unsigned)in->metalfx_modes));
	}
}

/* the candidate of the positions pos, after the coupling, each value as it runs; *forced is whether resolution raised
   r_metalfx */
static void
Build(const optsearch_t *s, const int pos[OPT_NPRI], optcand_t *c, int *forced)
{
	const int effect = EffectOn(s, pos[OPT_RT]);
	float fx;

	memset(c, 0, sizeof(*c));
	memcpy(c->pos, pos, sizeof(c->pos));
	*forced = 0;

	for (int p = 0; p < OPT_NPRI; p++)
	{
		if (!s->nsteps[p] || p == OPT_UPSCALE || p == OPT_DENOISE)
		{
			continue;
		}
		for (int cv = 0; cv < OPT_NCV; cv++)
		{
			const float v = s->stepset[p][cv] ? Runs(&s->in, cv, s->steps[p][pos[p]][cv],
				ReaderOn(s, cv, pos[OPT_RT], effect)) : OPT_UNREAD;

			/* FIX490: what the renderer runs nothing of stays the player's */
			if (v != OPT_UNREAD)
			{
				c->set[cv] = 1;
				c->val[cv] = v;
			}
		}
	}

	/* FIX449: the presentation or the denoiser decides the scaler here: the player's r_metalfx is not read, and stays */
	if (ScalerDecidedAt(s, pos) >= 0)
	{
		return;
	}

	if (s->nsteps[OPT_DENOISE] && pos[OPT_DENOISE] == 0)
	{
		c->set[OPT_CV_METALFX] = 1;
		c->val[OPT_CV_METALFX] = Runs(&s->in, OPT_CV_METALFX, 3, effect);
	}
	else if (s->nsteps[OPT_UPSCALE])
	{
		c->set[OPT_CV_METALFX] = 1;
		c->val[OPT_CV_METALFX] = s->steps[OPT_UPSCALE][pos[OPT_UPSCALE]][OPT_CV_METALFX];
	}
	else if (s->nsteps[OPT_DENOISE])
	{
		c->set[OPT_CV_METALFX] = 1;
		c->val[OPT_CV_METALFX] = s->steps[OPT_DENOISE][pos[OPT_DENOISE]][OPT_CV_METALFX];
	}

	/* drawing smaller always has a scaler (rule 1): FIX474: the first that the device has. FIX490: the player's own counts
	   as it runs */
	fx = c->set[OPT_CV_METALFX] ? c->val[OPT_CV_METALFX] : Runs(&s->in, OPT_CV_METALFX, s->in.player_metalfx, effect);
	if (c->set[OPT_CV_SCALE] && c->val[OPT_CV_SCALE] < 1.0f && fx < 1.0f)
	{
		c->set[OPT_CV_METALFX] = 1;
		c->val[OPT_CV_METALFX] = VidRules_ScalerModeAvailable(s->in.metalfx_modes, 1) ? 1 :
			VidRules_ScalerModeAvailable(s->in.metalfx_modes, 2) ? 2 : 3;
		*forced = 1;
	}
}

static int
Same(const optcand_t *a, const optcand_t *b)
{
	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		if (a->set[cv] != b->set[cv] || (a->set[cv] && a->val[cv] != b->val[cv]))
		{
			return 0;
		}
	}
	return 1;
}

/*
 * FIX490: whether p's step from pos to position to draws the picture at pos: of rt one that turns off what is not drawn,
 * of denoise one with nothing to denoise. Going down and buying back pass over it with no trial and no line. The
 * bisection may stop at one: like the steps of the others that meet by the coupling, it is looked up there (Measure), not
 * timed, and the report says so.
 */
static int
Unseen(const optsearch_t *s, int p, const int pos[OPT_NPRI], int to)
{
	int next[OPT_NPRI], forced;
	optcand_t a, b;

	if (s->nsteps[p] < 2 || (p != OPT_RT && (p != OPT_DENOISE || Denoises(s, pos[OPT_RT]))))
	{
		return 0;
	}
	memcpy(next, pos, sizeof(next));
	next[p] = to;
	Build(s, pos, &a, &forced);
	Build(s, next, &b, &forced);
	return Same(&a, &b);
}

void
OptSearch_Describe(const optsearch_t *s, const optcand_t *c, char *buf, size_t len)
{
	size_t at = 0;

	if (!len)
	{
		return;
	}
	buf[0] = '\0';
	for (int cv = 0; cv < OPT_NCV && at < len; cv++)
	{
		if (c->set[cv] && (!s->ntrials || !s->trial[0].set[cv] || s->trial[0].val[cv] != c->val[cv]))
		{
			at += (size_t)snprintf(buf + at, len - at, "%s%s %g", at ? ", " : "", opt_cvars[cv], (double)c->val[cv]);
		}
	}
	if (!buf[0])
	{
		snprintf(buf, len, "the first candidate");
	}
}

/* a's positions hold more of the higher-ranked priorities than b's, or the same and a is faster */
static int
Better(const optsearch_t *s, int a, int b)
{
	const float d = s->meas[a].stat_ms - s->meas[b].stat_ms;

	for (int i = 0; i < s->in.nrank; i++)
	{
		const int p = s->in.rank[i];

		if (s->trial[a].pos[p] != s->trial[b].pos[p])
		{
			return s->trial[a].pos[p] < s->trial[b].pos[p];
		}
	}
	return (fabsf(d) >= OPT_BAND * s->in.target_ms) && (d < 0);
}

int
OptSearch_Meets(float stat_ms, float target_ms)
{
	return stat_ms <= target_ms;
}

static int
Pass(const optsearch_t *s, int i)
{
	return OptSearch_Meets(s->meas[i].stat_ms, s->in.target_ms);
}

static void
Consider(optsearch_t *s, int i)
{
	if (Pass(s, i))
	{
		if (s->best < 0 || !s->met || Better(s, i, s->best))
		{
			s->best = i;
			s->met = 1;
		}
	}
	else if (!s->met && (s->best < 0 || s->meas[i].stat_ms < s->meas[s->best].stat_ms))
	{
		s->best = i;
	}
}

/* the replay's view of one measurement */
typedef struct
{
	optcand_t next;
	int seen[OPT_MAXROUNDS];
	const char *cap;
} optreplay_t;

#define OPT_NEED (-1)
#define OPT_CAPPED (-2)

/* the trial of positions pos: its index, OPT_NEED with r->next set, or OPT_CAPPED */
static int
Measure(optsearch_t *s, optreplay_t *r, const int pos[OPT_NPRI])
{
	char desc[OPT_LINELEN];
	optcand_t c;
	float elapsed = s->in.probe_seconds;
	int forced;

	Build(s, pos, &c, &forced);
	for (int i = 0; i < s->ntrials; i++)
	{
		if (!Same(&s->trial[i], &c))
		{
			continue;
		}
		OptSearch_Describe(s, &c, desc, sizeof(desc));
		if (r->seen[i])
		{
			Line(s, "  %s equals trial %d: looked up, not timed", desc, i + 1);
		}
		else
		{
			r->seen[i] = 1;
			Line(s, "trial %d: %s: stat %.1f ms, mean %.1f ms, p95 %.1f ms, presented %.1f fps: %s", i + 1, desc,
				(double)s->meas[i].stat_ms, (double)s->meas[i].mean_ms,
				(double)s->meas[i].p95_ms, (double)s->meas[i].presented_fps, Pass(s, i) ? "meets" : "misses");
		}
		Consider(s, i);
		return i;
	}

	for (int i = 0; i < s->ntrials; i++)
	{
		elapsed += s->meas[i].seconds;
	}
	if (s->stopped)
	{
		return OPT_CAPPED;   /* the run stopped: the next trial is never timed */
	}
	if (s->ntrials >= s->in.rounds)
	{
		r->cap = "round cap";
		return OPT_CAPPED;
	}
	if (elapsed >= s->in.seconds)
	{
		r->cap = "time cap";
		return OPT_CAPPED;
	}
	r->next = c;
	return OPT_NEED;
}

/* whether priority p may move to a cheaper position from pos */
static int
HasStep(const optsearch_t *s, int p, const int pos[OPT_NPRI])
{
	if (s->nsteps[p] < 2 || pos[p] >= s->nsteps[p] - 1 || Idle(s, p, pos))
	{
		return 0;
	}
	/* rule 4: while denoise holds r_metalfx 3 from above, upscale has no step of its own */
	if (p == OPT_UPSCALE && s->nsteps[OPT_DENOISE] && pos[OPT_DENOISE] == 0 &&
		RankOf(s, OPT_DENOISE) < RankOf(s, OPT_UPSCALE))
	{
		return 0;
	}
	return 1;
}

static void
Header(optsearch_t *s)
{
	const char *stat = (s->in.stat == OPT_STAT_MEAN) ? "mean" : "p";

	Line(s, "target: %s%.0d <= %.1f ms; %d rounds, %.0f s", stat, s->in.stat, (double)s->in.target_ms,
		s->in.rounds, (double)s->in.seconds);
	for (int i = 0; i < s->in.nrank; i++)
	{
		const int p = s->in.rank[i];

		if (p == OPT_PRESENTATION)
		{
			Line(s, "presentation: not turned (%s; r_presentation needs a vid_restart)",
				opt_pres_names[s->in.presentation]);
		}
		else if (!s->nsteps[p])
		{
			Line(s, "%s: not tried: %s", opt_words[p], s->why[p][0] ? s->why[p] : "nothing to turn");
		}
		else if (s->why[p][0])
		{
			Line(s, "%s: %s", opt_words[p], s->why[p]);
		}
	}
	if (Ranked(s, OPT_RT) && s->why[OPT_PRESENTATION][0])
	{
		for (int cv = OPT_CV_SHADOWS; cv <= OPT_CV_WATER_HITS; cv++)
		{
			if (Decided(&s->in, cv, NULL))
			{
				Line(s, "%s: " OPT_BYPRES " (%s); Stock would let the search try it", opt_cvars[cv],
					opt_pres_names[s->in.presentation]);
			}
		}
	}
	if (s->stepset[OPT_RT][OPT_CV_SUN] && !s->in.sun_sky)
	{
		Line(s, "r_rt_sun: not tried: the demo's map has too little sky, so it draws no sun");
	}
	/* FIX474: r_metalfx counts only where rt has turned the last effect off */
	if (s->nsteps[OPT_UPSCALE] && DenoiserDecides(s, 0))
	{
		Line(s, "r_metalfx: " OPT_BYDN " (r_rt_denoiser 2) while a ray-traced effect is on; tried with none alone");
	}
	/* FIX449: the player's at full size, so upscale and denoise are tried there alone (Ray traced) */
	else if ((s->nsteps[OPT_UPSCALE] || s->nsteps[OPT_DENOISE]) && s->nsteps[OPT_RESOLUTION] > 1 &&
		(ScalerDecided(&s->in, OPT_SMALLEST, EffectOn(s, 0)) >= 0))
	{
		Line(s, "r_metalfx: " OPT_BYPRES " (%s) where the view is drawn smaller; tried at full size alone",
			opt_pres_names[s->in.presentation]);
	}
	if (s->nsteps[OPT_UPSCALE] && s->nsteps[OPT_DENOISE] && RankOf(s, OPT_DENOISE) < RankOf(s, OPT_UPSCALE))
	{
		Line(s, "upscale: no step of its own while denoise holds r_metalfx %g",
			(double)Runs(&s->in, OPT_CV_METALFX, 3, EffectOn(s, 0)));
	}
}

static void
Limit(optsearch_t *s, const optreplay_t *r)
{
	const optcand_t *c = &s->trial[s->best];
	const optmeasure_t *m = &s->meas[s->best];
	int any = 0, cheapest = 1;

	for (int i = 0; i < s->in.nrank; i++)
	{
		const int p = s->in.rank[i];

		if (s->nsteps[p] > 1)
		{
			any = 1;
			cheapest &= (c->pos[p] == s->nsteps[p] - 1) || Idle(s, p, c->pos);
		}
	}
	if (!any)
	{
		Line(s, "limit: nothing could be turned");
		return;
	}
	if (cheapest)
	{
		Line(s, "limit: every ranked setting is at its cheapest; the cost left is the stock raster at this output "
			"size, which the optimizer does not change (a vid_restart setting)");
		return;
	}
	if (m->presented_fps > 0 && m->mean_ms > 0 && m->presented_fps < (1000.0f / m->mean_ms) * (1.0f - OPT_BAND))
	{
		Line(s, "limit: the display's present rate (%.1f presented, %.1f rendered fps)", (double)m->presented_fps,
			(double)(1000.0f / m->mean_ms));
		return;
	}
	for (int i = 0; i < s->in.nrank; i++)
	{
		const int p = s->in.rank[i];

		if (p != OPT_PRESENTATION && !s->nsteps[p])
		{
			Line(s, "limit: %s not tried: %s", opt_words[p], s->why[p]);
			return;
		}
	}
	if (Ranked(s, OPT_RT) && s->why[OPT_PRESENTATION][0])
	{
		Line(s, "limit: %s " OPT_BYPRES, s->why[OPT_PRESENTATION]);
		return;
	}
	if (s->stopped)
	{
		Line(s, "limit: the run stopped before the search ended: %s", s->stopped);
		return;
	}
	Line(s, "limit: the %s ended the search", r->cap ? r->cap : "search");
}

static void
End(optsearch_t *s, const optreplay_t *r)
{
	char desc[OPT_LINELEN];
	const optcand_t *c;
	int forced;
	optcand_t again;

	s->done = 1;
	if (s->stopped)
	{
		Line(s, "stopped before the search ended: %s", s->stopped);
	}
	else if (r->cap)
	{
		Line(s, "the %s ended the search", r->cap);
	}
	if (s->best < 0)
	{
		Line(s, "no trial was measured");
		return;
	}
	c = &s->trial[s->best];
	OptSearch_Describe(s, c, desc, sizeof(desc));
	if (!s->met)
	{
		Line(s, "closest: %.1f ms against %.1f ms (trial %d: %s)", (double)s->meas[s->best].stat_ms,
			(double)s->in.target_ms, s->best + 1, desc);
		Limit(s, r);
		return;
	}
	Line(s, "result: trial %d, %.1f ms meets %.1f ms: %s", s->best + 1, (double)s->meas[s->best].stat_ms,
		(double)s->in.target_ms, desc);
	for (int i = 0; i < s->in.nrank; i++)
	{
		const int p = s->in.rank[i];

		/* the steps it stands at did not run: the result says who chose the scaler, and names none */
		if (Idle(s, p, c->pos))
		{
			if (p == OPT_DENOISE && !Denoises(s, c->pos[OPT_RT]))
			{
				/* where no effect was on from the start, the header has said it */
				if (Denoises(s, 0))
				{
					Line(s, "denoise: nothing to denoise, as rt turned the last ray-traced effect off");
				}
				continue;
			}
			if (DenoiserDecides(s, c->pos[OPT_RT]))
			{
				Line(s, "%s: " OPT_BYDN " (r_rt_denoiser 2)", opt_words[p]);
				continue;
			}
			Line(s, "%s: " OPT_BYPRES " at resolution %g", opt_words[p], (double)c->val[OPT_CV_SCALE]);
			continue;
		}
		for (int k = 1; k <= c->pos[p] && k < s->nsteps[p]; k++)
		{
			char held[64] = "";

			/* FIX490: nothing was given up in a setting that the result leaves the player's */
			if (!c->set[StepCvar(s, p, k)])
			{
				continue;
			}
			/* the scaler's steps are coupled: say what the result holds where it differs (N1) */
			if ((p == OPT_UPSCALE || p == OPT_DENOISE) && s->stepset[p][OPT_CV_METALFX] && c->set[OPT_CV_METALFX] &&
				s->steps[p][k][OPT_CV_METALFX] != c->val[OPT_CV_METALFX])
			{
				snprintf(held, sizeof(held), " (the result holds r_metalfx %g)", (double)c->val[OPT_CV_METALFX]);
			}
			Line(s, "%s: %s gave up step %d of %d to meet %.1f ms%s", s->stepname[p][k], opt_words[p], k,
				s->nsteps[p] - 1, (double)s->in.target_ms, held);
		}
	}
	Build(s, c->pos, &again, &forced);
	if (forced)
	{
		Line(s, "r_metalfx %g: forced on by resolution %g", (double)c->val[OPT_CV_METALFX],
			(double)c->val[OPT_CV_SCALE]);
	}
}

/* the search from the start over the recorded trials: 1 with r->next the next to time, 0 when it ended */
static int
Search(optsearch_t *s, optreplay_t *r)
{
	int pos[OPT_NPRI] = { 0 };
	int settled = -1, t;

	s->nlines = 0;
	s->best = -1;
	s->met = 0;
	s->done = 0;
	Header(s);

#define OPT_MEASURE(T) do { if (((T) = Measure(s, r, pos)) == OPT_NEED) { return 1; } \
		if ((T) == OPT_CAPPED) { End(s, r); return 0; } } while (0)

	OPT_MEASURE(t);
	if (Pass(s, t))
	{
		Line(s, "trial 1 meets the target: nothing is given up");
		End(s, r);
		return 0;
	}

	/* give up, the lowest-ranked first */
	for (int i = s->in.nrank - 1; i >= 0 && settled < 0; i--)
	{
		const int p = s->in.rank[i];
		int lo = pos[p], hi = s->nsteps[p] - 1;

		/* FIX474: r_metalfx counts once rt, ranked above, has turned the last effect off. Until then upscale's steps
		   draw the same picture, so it goes to its cheapest with no trial. FIX490: so does denoise once rt, ranked
		   below, has turned it off */
		if (Unseen(s, p, pos, hi) || (p == OPT_UPSCALE && s->nsteps[p] && DenoiserDecides(s, pos[OPT_RT])))
		{
			pos[p] = hi;
			continue;
		}
		if (!HasStep(s, p, pos))
		{
			continue;
		}
		pos[p] = hi;
		OPT_MEASURE(t);
		if (!Pass(s, t))
		{
			Line(s, "  %s at its cheapest still misses: it stays there", opt_words[p]);
			continue;
		}
		/* the dearest position that still meets the target */
		settled = i;
		while (hi - lo > 1)
		{
			const int mid = (lo + hi) / 2;

			pos[p] = mid;
			OPT_MEASURE(t);
			if (Pass(s, t))
			{
				hi = mid;
			}
			else
			{
				lo = mid;
			}
		}
		pos[p] = hi;
		Line(s, "  %s settles at position %d of %d", opt_words[p], hi, s->nsteps[p] - 1);
	}
	if (settled < 0)
	{
		End(s, r);
		return 0;
	}

	/* buy back the priorities below, the highest-ranked first, a step at a time */
	for (int i = settled + 1; i < s->in.nrank; i++)
	{
		const int p = s->in.rank[i];

		while (pos[p] > 0 && s->nsteps[p] > 1)
		{
			if (Unseen(s, p, pos, pos[p] - 1))
			{
				pos[p]--;
				continue;
			}
			if (Idle(s, p, pos))
			{
				break;
			}
			pos[p]--;
			OPT_MEASURE(t);
			if (!Pass(s, t))
			{
				pos[p]++;
				Line(s, "  buying back %s missed: undone", opt_words[p]);
				break;
			}
			Line(s, "  %s bought back to position %d", opt_words[p], pos[p]);
		}
	}
#undef OPT_MEASURE

	End(s, r);
	return 0;
}

int
OptSearch_Next(optsearch_t *s, optcand_t *c)
{
	static optreplay_t r;

	memset(&r, 0, sizeof(r));
	if (Search(s, &r))
	{
		*c = r.next;
		return 1;
	}
	return 0;
}

void
OptSearch_Record(optsearch_t *s, const optmeasure_t *m)
{
	optreplay_t r;

	if (s->ntrials >= OPT_MAXROUNDS)
	{
		return;
	}
	/* the candidate is the one the replay stops at */
	memset(&r, 0, sizeof(r));
	if (!Search(s, &r))
	{
		return;
	}
	s->trial[s->ntrials] = r.next;
	s->meas[s->ntrials] = *m;
	s->ntrials++;
}

void
OptSearch_Stop(optsearch_t *s, const char *why)
{
	optreplay_t r;

	memset(&r, 0, sizeof(r));
	s->stopped = why ? why : "stopped";
	Search(s, &r);
	s->stopped = NULL;
}

const optcand_t *
OptSearch_Result(const optsearch_t *s, int *met)
{
	*met = s->met;
	return (s->best >= 0) ? &s->trial[s->best] : NULL;
}

int
OptSearch_NumLines(const optsearch_t *s)
{
	return s->nlines;
}

const char *
OptSearch_Line(const optsearch_t *s, int i)
{
	return (i >= 0 && i < s->nlines) ? s->lines[i] : "";
}

/* the player's r_metalfx as player_metalfx (FIX254) */
float
OptSearch_PlayerScaler(float cvar_value)
{
	return (float)rm_fx_read(cvar_value);
}
