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
 * The rounds of "measure speed" (TASK411; header/gfxrounds.h). The times
 * of the M6 (gfx_looks, vidrules.c) say what to try next; what a preset
 * gets is what was timed on this device.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/vidrules.h"
#include "header/gfxrounds.h"

#define MARK "v3 "

/* what the times say of a look under a preset */
typedef enum { NOT_KNOWN, HELD, TOO_SLOW, FAILED } verdict_t;

/* ray tracing for all light: it takes a restart, and another part of the GPU's speed */
static int
AllLight(int look)
{
	return atoi(VidRules_GfxLook(look)->presentation) == VIDPRES_RTPRIMARY;
}

/* the part of the output's pixels that is drawn */
static double
Drawn(int look)
{
	const double scale = atof(VidRules_GfxLook(look)->scale);

	return scale * scale;
}

/* the last look has no ray tracing, and is the answer where no other is */
static int
Last(void)
{
	int look = 0;

	while (VidRules_GfxLook(look + 1))
	{
		look++;
	}
	return look;
}

static double
Limit(int p)
{
	return 1000.0 / VidRules_GfxTarget(p);
}

/* preset p turns HDR on */
static int
WithHdr(const gfxrounds_t *in, int p)
{
	return p == VIDGFX_QUALITY && in->hdr;
}

static const gfxtime_t *
Find(const gfxtimes_t *t, int look, int hdr)
{
	for (int i = 0; i < t->n; i++)
	{
		if (t->t[i].look == look && !t->t[i].hdr == !hdr)
		{
			return &t->t[i];
		}
	}
	return NULL;
}

/* how much longer than in its round a look takes in the whole demo, as far as that is known to matter */
static double
Later(int look)
{
	return AllLight(look) ? GFXROUNDS_TRACED_LATER : 1.0;
}

/* how many times the M6's time a look took */
static double
Ratio(const gfxtimes_t *t, const gfxtime_t *e)
{
	return e->ms * Later(e->look) / VidRules_GfxTime(e->look, 1.0f, t->w, t->h, e->hdr);
}

/* the time that counts for a look, at the output of now, 0 for none */
static double
TimeNow(const gfxrounds_t *in, const gfxtimes_t *t, const gfxtime_t *e)
{
	const int same = in->w == t->w && in->h == t->h;

	return !e ? 0.0 : same ? e->ms * Later(e->look) : Ratio(t, e) * VidRules_GfxTime(e->look, 1.0f, in->w, in->h, e->hdr);
}

/* HDR only adds: held with it is held without, and too slow without it is too slow with it */
static verdict_t
Verdict(const gfxrounds_t *in, const gfxtimes_t *t, int look, int p)
{
	const int hdr = WithHdr(in, p);
	const gfxtime_t *e = Find(t, look, hdr);
	const double other = TimeNow(in, t, Find(t, look, !hdr));

	if (e && e->ms > 0.0)
	{
		return (TimeNow(in, t, e) <= Limit(p)) ? HELD : TOO_SLOW;
	}
	if (other > 0.0 && (hdr ? other > Limit(p) : other <= Limit(p)))
	{
		return hdr ? TOO_SLOW : HELD;
	}
	return e ? FAILED : NOT_KNOWN;
}

/* the time to expect of a look: the M6's, as many times as the timed looks around it took, on the line between them by
   the pixels drawn; nothing timed: by the speed of the chip, or the guess. Ray traced goes by its own times once there is
   one: a chip's row that says too much of 1/2 says too much of 3/4 */
static double
Expected(const gfxrounds_t *in, const gfxtimes_t *t, int look, int hdr)
{
	const gfxtime_t *lo = NULL, *hi = NULL;
	int all = 0;
	float traced;
	double x, r;

	for (int i = 0; AllLight(look) && i < t->n; i++)
	{
		all |= t->t[i].ms > 0.0 && AllLight(t->t[i].look);
	}
	traced = (AllLight(look) && !all) ? VidRules_GfxTraced(in->gpu) : 1.0f;
	x = (AllLight(look) && !all) ? HUGE_VAL : Drawn(look);
	for (int i = 0; i < t->n; i++)
	{
		const gfxtime_t *e = &t->t[i];
		const double d = Drawn(e->look);

		if (!(e->ms > 0.0) || AllLight(e->look) != all)
		{
			continue;
		}
		if (d <= x && (!lo || d > Drawn(lo->look)))
		{
			lo = e;
		}
		if (d >= x && (!hi || d < Drawn(hi->look)))
		{
			hi = e;
		}
	}
	if (!lo && !hi)
	{
		return VidRules_GfxTime(look, VidRules_GfxSpeed(in->gpu) * traced, in->w, in->h, hdr);
	}
	lo = lo ? lo : hi;
	hi = hi ? hi : lo;
	r = Ratio(t, lo);
	if (Drawn(hi->look) > Drawn(lo->look))
	{
		r += (Ratio(t, hi) - r) * (x - Drawn(lo->look)) / (Drawn(hi->look) - Drawn(lo->look));
	}
	return VidRules_GfxTime(look, 1.0f, in->w, in->h, hdr) * r / traced;
}

static int
Runs(const gfxrounds_t *in, int look)
{
	return (in->runs >> look) & 1;
}

/* the best look, of Ray traced or of the others, that has to be timed for preset p; -1: none, or a better one held */
static int
ToTime(const gfxrounds_t *in, const gfxtimes_t *t, int p, int all)
{
	for (int look = 0; look < Last(); look++)
	{
		const verdict_t v = Verdict(in, t, look, p);

		if (AllLight(look) != all || !Runs(in, look))
		{
			continue;
		}
		if (v == HELD)
		{
			return -1;
		}
		if (v == NOT_KNOWN && Expected(in, t, look, WithHdr(in, p)) <= Limit(p))
		{
			return look;
		}
	}
	return -1;
}

static int
InUse(const gfxrounds_t *in)
{
	return in->preset >= 0 && in->preset < VIDGFX_COUNT && in->look >= 0 && in->look <= Last();
}

/* preset p has HDR on top of what was timed of a look, and what that adds is not known: the look counts where its time is
   within half of what the rate allows */
static int
HalfHeld(const gfxrounds_t *in, const gfxtimes_t *t, int look, int p)
{
	const double bare = TimeNow(in, t, Find(t, look, 0));

	return WithHdr(in, p) && Verdict(in, t, look, p) == NOT_KNOWN && bare > 0.0 && bare * 2.0 <= Limit(p);
}

/* the best look that held, just as preset p draws it, or by the half; -1 for none */
static int
BestHeld(const gfxrounds_t *in, const gfxtimes_t *t, int p, int half)
{
	for (int look = 0; look < Last(); look++)
	{
		if (half ? HalfHeld(in, t, look, p) : Verdict(in, t, look, p) == HELD)
		{
			return look;
		}
	}
	return -1;
}

/* the look of the preset in use, where only its own time can tell whether it is too slow; else -1 */
static int
OwnToTime(const gfxrounds_t *in, const gfxtimes_t *t)
{
	const int best = BestHeld(in, t, in->preset, 0);

	return (in->look < Last() && !AllLight(in->look) && Runs(in, in->look) && (best < 0 || best > in->look) &&
		Verdict(in, t, in->look, in->preset) == NOT_KNOWN) ? in->look : -1;
}

/* a round has a load, and all light a restart before and after it, which loads the level again */
static int
Fits(const gfxrounds_t *in, int look)
{
	return in->rounds > 0 && in->secs >= in->load * (AllLight(look) ? 3 : 1) + GFXROUNDS_SECS;
}

int
GfxRounds_Next(const gfxrounds_t *in, const gfxtimes_t *t, int *hdr)
{
	const int order[] = { InUse(in) ? in->preset : VIDGFX_QUALITY, VIDGFX_QUALITY, VIDGFX_BALANCED, VIDGFX_PERFORMANCE };
	const int n = sizeof(order) / sizeof(order[0]);
	int look = -1, all = 0;

	*hdr = 0;
	if (t->n >= GFXTIMES_MAX)
	{
		return -1;
	}
	if (Runs(in, VIDGFX_SPEED_LOOK) && !Find(t, VIDGFX_SPEED_LOOK, 0))
	{
		return Fits(in, VIDGFX_SPEED_LOOK) ? VIDGFX_SPEED_LOOK : -1;
	}
	for (int i = 0; i < t->n; i++)
	{
		all |= AllLight(t->t[i].look);	/* it had its round */
	}
	for (int i = 0; look < 0 && i < (all ? n : 2 * n); i++)
	{
		const int p = order[i % n];

		look = ToTime(in, t, p, i >= n);
		if (look < 0 && i == 0 && InUse(in))
		{
			look = OwnToTime(in, t);
		}
		*hdr = look >= 0 && WithHdr(in, p);
	}
	if (look < 0 || !Fits(in, look))
	{
		*hdr = 0;
		return -1;
	}
	return look;
}

int
GfxRounds_Look(const gfxrounds_t *in, const gfxtimes_t *t, int p)
{
	const float speed = VidRules_GfxSpeed(in->gpu);	/* below 0: a guess, which is no answer here */

	if (p < 0 || p >= VIDGFX_COUNT)
	{
		return Last();
	}
	for (int look = 0; look < Last(); look++)
	{
		const verdict_t v = Runs(in, look) ? Verdict(in, t, look, p) : FAILED;

		if (v == HELD || (v == NOT_KNOWN && HalfHeld(in, t, look, p)))
		{
			return look;
		}
		if (v != NOT_KNOWN)
		{
			continue;
		}
		/* the row's own fit has HDR in it on every display (VidRules_GfxFit) */
		if (speed > 0.0f && VidRules_GfxTime(look, AllLight(look) ? speed * VidRules_GfxTraced(in->gpu) : speed, in->w,
			in->h, p == VIDGFX_QUALITY) <= Limit(p) && Expected(in, t, look, WithHdr(in, p)) <= Limit(p))
		{
			return look;
		}
	}
	return Last();
}

/* the look of the preset in use is too slow: by its own time; or, for Ray traced, which has a round only where it is expected
   to hold, by what the times that count say of it as long as it has none */
static int
OwnTooSlow(const gfxrounds_t *in, const gfxtimes_t *t, const gfxtimes_t *kept)
{
	int timed = 0;

	for (int i = 0; i < kept->n; i++)
	{
		timed |= kept->t[i].ms > 0.0;
	}
	return in->look < Last() && (Verdict(in, t, in->look, in->preset) == TOO_SLOW || (timed && AllLight(in->look) &&
		Verdict(in, kept, in->look, in->preset) != HELD &&
		Expected(in, kept, in->look, WithHdr(in, in->preset)) > Limit(in->preset)));
}

int
GfxRounds_Change(const gfxrounds_t *in, const gfxtimes_t *t, const gfxtimes_t *kept)
{
	int best;

	if (!InUse(in))
	{
		return -1;
	}
	best = BestHeld(in, t, in->preset, 0);
	if (OwnTooSlow(in, t, kept))
	{
		best = (best < 0) ? BestHeld(in, t, in->preset, 1) : best;
		return (best < 0) ? Last() : best;
	}
	return (best >= 0 && best < in->look) ? best : -1;
}

unsigned
GfxRounds_Runs(int available, int modemask)
{
	unsigned runs = 0;

	for (int look = 0; VidRules_GfxLook(look); look++)
	{
		runs |= (VidRules_GfxRuns(look, available, modemask) ? 1u : 0u) << look;
	}
	return runs;
}

double
GfxRounds_Time(const gfxtimes_t *t, int look, int hdr, unsigned long frames, double busy_ms)
{
	const double ms = (frames && busy_ms > 0.0) ? busy_ms / (double)frames : 0.0;

	if (frames < VIDGFX_SPEED_FRAMES && !(ms > Limit(VIDGFX_QUALITY)))
	{
		return 0.0;
	}
	return (ms * VIDGFX_SPEED_MOST >= VidRules_GfxTime(look, 1.0f, t->w, t->h, hdr)) ? ms : 0.0;
}

void
GfxRounds_Warm(gfxtimes_t *t, const char *gpu)
{
	const float speed = VidRules_GfxSpeed(gpu);

	for (int i = 0; VidRules_GfxWarms(gpu) && i < t->n; i++)
	{
		gfxtime_t *e = &t->t[i];
		const double warm = VidRules_GfxTime(e->look, AllLight(e->look) ? speed * VidRules_GfxTraced(gpu) : speed, t->w,
			t->h, e->hdr);

		if (e->ms > 0.0 && e->ms * Later(e->look) < warm)
		{
			e->ms = warm / Later(e->look);	/* the row's is the whole demo's */
		}
	}
}

int
GfxRounds_Add(gfxtimes_t *t, int look, int hdr, double ms)
{
	gfxtime_t *e;

	if (!VidRules_GfxLook(look))
	{
		return 0;
	}
	e = (gfxtime_t *)Find(t, look, hdr);
	if (!e)
	{
		if (t->n >= GFXTIMES_MAX)
		{
			return 0;
		}
		e = &t->t[t->n++];
	}
	e->look = look;
	e->hdr = hdr != 0;
	/* the three digits of the text: what is read back gives the same answers */
	e->ms = (ms > 0.0 && ms <= GFXTIMES_LONGEST) ? floor(ms * 1000.0 + 0.5) / 1000.0 : 0.0;
	return 1;
}

/* a look that both have takes clearly longer now, so the earlier times are those of a cooler device, say, and none of them
   stands. HDR only adds: a time without it speaks against an earlier one with it too */
static int
Slower(const gfxtimes_t *now, const gfxtimes_t *kept)
{
	for (int i = 0; i < now->n * kept->n; i++)
	{
		const gfxtime_t *n = &now->t[i / kept->n], *e = &kept->t[i % kept->n];

		if (n->look == e->look && n->hdr <= e->hdr && e->ms > 0.0 && n->ms > e->ms * GFXROUNDS_SLOWER)
		{
			return 1;
		}
	}
	return 0;
}

void
GfxRounds_Keep(gfxtimes_t *now, const gfxtimes_t *kept)
{
	const int stand = now->w == kept->w && now->h == kept->h && !Slower(now, kept);

	for (int i = 0; stand && i < kept->n; i++)
	{
		const gfxtime_t *e = &kept->t[i], *had = Find(now, e->look, e->hdr);

		if (e->ms > 0.0 && !(had && had->ms > 0.0))
		{
			GfxRounds_Add(now, e->look, e->hdr, e->ms);
		}
	}
}

/* a look in the text: the word of vid_preset_saved less its preset, "effects:0.5:hdr" */
const char *
GfxRounds_Word(int look, int hdr, char word[VIDGFX_WORDLEN])
{
	const char *colon = VidRules_GfxWord(0, look, hdr, word, VIDGFX_WORDLEN) ? strchr(word, ':') : NULL;

	return colon ? colon + 1 : "";
}

int
GfxRounds_Text(const gfxtimes_t *t, const char *gpu, char *out, size_t len)
{
	char name[VIDGFX_SPEED_LEN], word[VIDGFX_WORDLEN];
	int used, n = 0;

	if (!out || !len)
	{
		return 0;
	}
	/* a name that config.cfg can hold: the older text's rule */
	used = VidRules_GfxSpeedText(1.0, gpu, name, sizeof(name)) ? snprintf(out, len, MARK "%dx%d", t->w, t->h) : -1;
	for (int i = 0; used > 0 && (size_t)used < len && i < t->n; i++)
	{
		if (t->t[i].ms > 0.0)
		{
			used += snprintf(out + used, len - used, "%c%s=%.3f", n++ ? ',' : ' ', GfxRounds_Word(t->t[i].look, t->t[i].hdr, word),
				t->t[i].ms);
		}
	}
	if (used > 0 && (size_t)used < len)
	{
		used += snprintf(out + used, len - used, " %s", gpu);
	}
	if (used <= 0 || (size_t)used >= len || !n || t->w <= 0 || t->h <= 0)
	{
		out[0] = '\0';
		return 0;
	}
	return 1;
}

/* digits, with a point or without, and one of the characters of end after them: the number, and *s past that character;
   0 for anything else */
static double
Number(const char **s, const char *digits, const char *end)
{
	const size_t n = strspn(*s, digits);
	char num[VIDGFX_VALUELEN], *stop;
	double v;

	if (!n || n >= sizeof(num) || !(*s)[n] || !strchr(end, (*s)[n]))
	{
		return 0.0;
	}
	memcpy(num, *s, n);
	num[n] = '\0';
	v = strtod(num, &stop);
	*s += n + 1;
	return *stop ? 0.0 : v;
}

static int
Read(const char *s, const char *gpu, gfxtimes_t *t)
{
	double w, h;

	if (!s || !gpu || !*gpu || strncmp(s, MARK, strlen(MARK)))
	{
		return 0;
	}
	s += strlen(MARK);
	w = Number(&s, "0123456789", "x");
	h = (w > 0.0) ? Number(&s, "0123456789", " ") : 0.0;
	if (!(h > 0.0) || w > 99999.0 || h > 99999.0)
	{
		return 0;
	}
	t->w = (int)w;
	t->h = (int)h;
	do
	{
		const char *name = s;
		const size_t n = strcspn(s, "=, ");
		double ms;

		s += n;
		if (!n || *s++ != '=' || !((ms = Number(&s, "0123456789.", ", ")) >= 0.001) || ms > GFXTIMES_LONGEST)
		{
			return 0;
		}
		for (int k = 0; VidRules_GfxLook(k / 2); k++)
		{
			char word[VIDGFX_WORDLEN];
			const char *want = GfxRounds_Word(k / 2, k % 2, word);

			if (strlen(want) == n && !strncmp(name, want, n) && !GfxRounds_Add(t, k / 2, k % 2, ms))
			{
				return 0;
			}
		}
	}
	while (s[-1] == ',');
	return t->n > 0 && !strcmp(s, gpu);
}

int
GfxRounds_Read(const char *text, const char *gpu, gfxtimes_t *t)
{
	memset(t, 0, sizeof(*t));
	if (Read(text, gpu, t))
	{
		return 1;
	}
	memset(t, 0, sizeof(*t));
	return 0;
}
