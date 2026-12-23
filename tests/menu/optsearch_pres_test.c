/*
 * FIX449, FIX474, FIX490: the settings optimizer's search
 * (src/client/menu/optsearch.c) against the renderer's own rules, linked
 * with it: rm_pres_decide, rm_pres_value and rm_pres_fx (rm_rtgate.c),
 * rm_fx_view_mode, rm_fx_scale, rm_dn_run and rm_dn_metalfx
 * (rm_metalfx.c), rm_rt_wanted (rm_rt.c), and the weapon's shadow
 * (common/rm_gun_reader.h). Over a grid of ranks, devices, player's
 * settings and measurements, for each presentation, with r_rt_denoiser 1
 * and 2, with r_rt_direct_models on and off, on maps with and without sky
 * and with an r_metalfx that the device may lack; and over every order of
 * the ranked settings, with and without the probe's cost hints, which sort
 * the steps of rt (EveryRank):
 *  - no two candidates of one search render the same;
 *  - every value a candidate sets is the value the renderer runs, and
 *    none is one that nothing reads there;
 *  - a ranked priority with no step has the device's reason or "set by
 *    the presentation" (or the denoiser), and has it where all its steps
 *    render the same; denoise says that it has nothing to denoise exactly
 *    where no effect is on in the whole run;
 *  - from the result line on, no line names a setting that the result
 *    leaves the player's: the scaler where the presentation or the
 *    denoiser decides it, the weapon's shadow with no effect on, the sun
 *    on a map without sky, a cost setting of an effect that is off (the
 *    "limit" line names what the presentation decides); and one says
 *    that rt turned the last effect off only where rt did;
 *  - "no scaler" is no step in a view that stays smaller, whether by the
 *    player's r_metalfx_scale or by the presentation's row: such a view
 *    would then be drawn at full size; and no smaller view is tried where
 *    no scaler that the device has is chosen;
 *  - where nothing meets the target, the smallest view was tried, or no
 *    scaler in a view that stays at full size;
 *  - on a device that traces no rays, where the renderer draws Stock,
 *    the candidates are Stock's.
 *
 * tests/check-video-menu.sh builds it with the shipped table and with
 * other rows for common/rm_pres_table.h, which the search has to follow
 * with no change of its own (TEST_ROWS: the rows of the checks in main).
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "src/client/menu/header/optsearch.h"
#include "src/client/refresh/metal/common/rm_gun_reader.h"
#include "src/client/refresh/metal/header/rm_metalfx.h"
#include "src/client/refresh/metal/header/rm_rt.h"
#include "src/client/refresh/metal/header/rm_rtgate.h"

/* the presentations whose rows the table changes, one bit each: the others are the shipped table's run */
#ifndef TEST_LOOKS
#define TEST_LOOKS 15
#endif

#define OUT_H 2160        /* an output above the default internal size, as the menu assumes */
#define MAXTRIALS 40
#define PLAYERS (-7.0f)   /* the player's value of a cvar the search does not set: one, whatever it is */
#define UNREAD (-9.0f)    /* a cvar that nothing reads in the picture, whatever it is */
#define BY_PRES "set by the presentation"
#define BY_ANY "set by the "      /* the presentation or the denoiser */

/* shared.c's one engine symbol */
void Com_Printf(const char *msg, ...);
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

static int checks, failures;
static int said;                  /* failures printed since the grid began: a few of each */

#define CHECK(cond, ...) \
	do { \
		checks++; \
		if (!(cond) && (failures++, said++ < 3)) \
		{ \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__); \
			printf(" [%s]\n", where); \
		} \
	} while (0)

static char where[256];

/* what the renderer draws for a candidate: every cvar of the search as it is read, the scaler that runs, the view's size */
typedef struct
{
	float v[OPT_NCV];
	int fx;
	int effect;                   /* a ray-traced effect is on (rm_rtfx_wanted) */
} picture_t;

static int
ModeOf(const optinput_t *in)
{
	return rm_pres_decide((float)in->presentation, in->rt_available ? RM_RTG_COMPUTE : RM_RTG_NONE, NULL);
}

static picture_t
Render(const optinput_t *in, const optcand_t *c)
{
	const int mode = ModeOf(in);
	const unsigned has = (unsigned)in->metalfx_modes;
	const float metalfx = c->set[OPT_CV_METALFX] ? c->val[OPT_CV_METALFX] : in->player_metalfx;
	const int direct = rm_rtdir_on(mode, rm_pres_value(mode, "r_rt_direct", 0), in->rt_available, 0);
	const int models = rm_rtm_wants(in->rt_available, 0,
		rm_pres_value(mode, "r_rt_direct_models", in->direct_models), direct);
	const int dn = rm_dn_run(rm_pres_value(mode, "r_rt_denoiser", in->denoiser), has);
	float scale = c->set[OPT_CV_SCALE] ? c->val[OPT_CV_SCALE] : in->player_scale;
	picture_t p;
	int below;

	p.effect = direct;
	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		p.v[cv] = rm_pres_value(mode, OptSearch_CvarName(cv), c->set[cv] ? c->val[cv] :
			(cv <= OPT_CV_WATER) ? in->player_rt[cv - OPT_CV_SHADOWS] : PLAYERS);
		/* the four effects' wanted functions, which rm_rtfx_wanted asks; the sun's also asks the map for its sky */
		p.effect |= (cv <= OPT_CV_WATER) && rm_rt_wanted(p.v[cv], in->rt_available) && (cv != OPT_CV_SUN || in->sun_sky);
	}
	/* RM_RTAO_View and RM_RTW_View: an effect that is off reads none of its cost settings */
	if (p.v[OPT_CV_AO] == 0)
	{
		p.v[OPT_CV_AO_RAYS] = p.v[OPT_CV_AO_SCALE] = UNREAD;
	}
	if (p.v[OPT_CV_WATER] == 0)
	{
		p.v[OPT_CV_WATER_HITS] = UNREAD;
	}
	/* RM_RTSun_Frame: no sun on a map without sky */
	if (!in->sun_sky)
	{
		p.v[OPT_CV_SUN] = UNREAD;
	}
	/* RM_RT_Frame: the weapon is in the scene the effects trace; with none there is no scene */
	p.v[OPT_CV_GUNSHADOW] = p.effect ? (float)rm_rtm_gunshadow(p.v[OPT_CV_GUNSHADOW] != 0, models) : UNREAD;

	/* RM_PresBelow, RM_Effect and RM_FX_Read */
	scale = rm_fx_scale(rm_pres_value(mode, "r_metalfx_scale", scale), RM_FX_ROWS_APPLE9, OUT_H, RM_FX_RATIO_MAX);
	below = scale < 1.0f;
	p.fx = rm_fx_view_mode(rm_dn_metalfx(dn, p.effect, rm_pres_fx(mode, metalfx, (has & 4) != 0, 0, below)), has, p.effect);
	/* RM_FX_Begin: Retro returns before any scaler, and with no scaler the view is drawn at the output's size */
	if (mode == RM_PRES_RETRO)
	{
		p.fx = RM_FX_OFF;
	}
	p.v[OPT_CV_METALFX] = (float)p.fx;
	p.v[OPT_CV_SCALE] = (p.fx == RM_FX_OFF) ? 1.0f : scale;
	return p;
}

static int
SamePicture(const picture_t *a, const picture_t *b)
{
	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		if (a->v[cv] != b->v[cv])
		{
			return 0;
		}
	}
	return 1;
}

/* whether r_rt_denoiser 2 decides the scaler somewhere in the run: with an effect on, the player's or rt's first step's */
static int
ByDenoiser(const optinput_t *in)
{
	int on = ModeOf(in) != RM_PRES_STOCK || in->player_rt[0] || (in->player_rt[1] && in->sun_sky) || in->player_rt[2] ||
		in->player_rt[3];

	for (int i = 0; i < in->nrank; i++)
	{
		on |= (in->rank[i] == OPT_RT);
	}
	return on && rm_dn_run(in->denoiser, (unsigned)in->metalfx_modes) == RM_DN_METALFX;
}

/* the trial's statistic against a 10 ms target: four shapes, misses and passes by the trial's number or the candidate's cost */
static float
Stat(int shape, int n, const optcand_t *c)
{
	switch (shape)
	{
		case 0:
			return 20.0f - (float)n * 0.1f;                      /* nothing meets */
		case 1:
			return (n < 4) ? 20.0f : 9.0f;                       /* meets from the fifth trial on */
		case 2:
			return (n % 2) ? 9.0f : 12.0f;                       /* every other one */
		default:
			/* the size decides: only a smaller view meets */
			return (c->set[OPT_CV_SCALE] && c->val[OPT_CV_SCALE] < 0.6f) ? 9.0f : 15.0f;
	}
}

static int
Play(optsearch_t *s, const optinput_t *in, int shape, optcand_t *got)
{
	optmeasure_t m = { 0 };
	optcand_t c;
	int n = 0;

	OptSearch_Init(s, in);
	while (n < MAXTRIALS && OptSearch_Next(s, &c))
	{
		got[n] = c;
		m.stat_ms = m.mean_ms = m.p95_ms = Stat(shape, n, &c);
		m.seconds = 1.0f;
		OptSearch_Record(s, &m);
		n++;
	}
	return n;
}

static const char *
LineWith(const optsearch_t *s, const char *start)
{
	for (int i = 0; i < OptSearch_NumLines(s); i++)
	{
		if (!strncmp(OptSearch_Line(s, i), start, strlen(start)))
		{
			return OptSearch_Line(s, i);
		}
	}
	return "";
}

/*
 * the player's settings with r_metalfx at metalfx and, where it is above 0, r_metalfx_scale at scale; the effects as the
 * player has them (rt below 0), or all of them on or off, as at the two ends of rt's ladder
 */
static picture_t
RenderAt(const optinput_t *in, float metalfx, float scale, int rt)
{
	optcand_t c = { { 0 } };

	c.set[OPT_CV_METALFX] = 1;
	c.val[OPT_CV_METALFX] = metalfx;
	c.set[OPT_CV_SCALE] = scale > 0;
	c.val[OPT_CV_SCALE] = scale;
	for (int cv = OPT_CV_SHADOWS; cv <= OPT_CV_WATER; cv++)
	{
		c.set[cv] = rt >= 0;
		c.val[cv] = (float)rt;
	}
	return Render(in, &c);
}

/* whether the renderer runs the same thing whatever r_metalfx is, at every size in play (the ladder's when sized, else
   the player's), and with every state of the effects in play (from their all on to all off when rt is ranked) */
static int
ScalerFixed(const optinput_t *in, int sized, int rt)
{
	static const float steps[] = { 1.0f, 0.75f, 0.5f, 0.34f };

	for (int i = 0; i < (sized ? 4 : 1); i++)
	{
		for (int on = rt ? 0 : -1; on < (rt ? 2 : 0); on++)
		{
			const picture_t off = RenderAt(in, 0, sized ? steps[i] : 0, on);

			for (int v = 1; v < 4; v++)
			{
				const picture_t p = RenderAt(in, (float)v, sized ? steps[i] : 0, on);

				if (!SamePicture(&p, &off))
				{
					return 0;
				}
			}
		}
	}
	return 1;
}

static void
OneSearch(const optinput_t *in, int shape)
{
	static optsearch_t s;
	static optcand_t c[MAXTRIALS];
	static picture_t p[MAXTRIALS];
	const int n = Play(&s, in, shape, c);
	const optcand_t *r;
	picture_t smallest, players;
	int met, place[OPT_NPRI], sized, rt, chosen, effect;

	for (int i = 0; i < n; i++)
	{
		p[i] = Render(in, &c[i]);
		for (int j = 0; j < i; j++)
		{
			CHECK(!SamePicture(&p[i], &p[j]), "trials %d and %d render the same", j + 1, i + 1);
		}
		for (int cv = 0; cv < OPT_NCV; cv++)
		{
			CHECK(!c[i].set[cv] || p[i].v[cv] == c[i].val[cv], "trial %d sets %s %g, which runs as %g%s", i + 1,
				OptSearch_CvarName(cv), (double)c[i].val[cv], (double)p[i].v[cv],
				(p[i].v[cv] == UNREAD) ? " (nothing reads it)" : "");
		}
	}

	for (int i = 0; i < OPT_NPRI; i++)
	{
		place[i] = OPT_NPRI;   /* not ranked */
	}
	for (int i = 0; i < in->nrank; i++)
	{
		place[in->rank[i]] = i;
	}
	/* the effects as the player has them, or as rt's cheapest step leaves them */
	rt = place[OPT_RT] < OPT_NPRI;
	smallest = RenderAt(in, 3, 0.34f, rt ? 0 : -1);
	players = RenderAt(in, 3, 0, rt ? 0 : -1);
	/* whether an effect is on somewhere in the run: rt's top has them all on */
	effect = RenderAt(in, 3, 0, rt ? 1 : -1).effect;
	/* a scaler for a smaller view: one the search may set, the player's, or one the renderer brings */
	chosen = (place[OPT_UPSCALE] < OPT_NPRI && (in->metalfx_modes & 6)) ||
		(place[OPT_DENOISE] < OPT_NPRI && (in->metalfx_modes & 8) && in->rt_available) ||
		RenderAt(in, in->player_metalfx, 0.34f, rt ? 1 : -1).v[OPT_CV_SCALE] == 0.34f;
	/* whether the run changes the view's size: resolution is ranked, and the renderer draws the size it is given */
	sized = place[OPT_RESOLUTION] < OPT_NPRI && smallest.v[OPT_CV_SCALE] == 0.34f && chosen;
	for (int i = 0; i < in->nrank; i++)
	{
		const int pri = in->rank[i];
		const int bits = (pri == OPT_UPSCALE) ? 6 : (pri == OPT_DENOISE) ? 8 : 14;
		char start[64];
		const char *line;

		snprintf(start, sizeof(start), "%s: not tried: ", OptSearch_Word(pri));
		line = LineWith(&s, start);
		if ((pri == OPT_UPSCALE || pri == OPT_DENOISE) && (in->metalfx_modes & bits) && ScalerFixed(in, sized, rt))
		{
			CHECK(strstr(line, BY_ANY) || (pri == OPT_DENOISE && !effect), "%s has nothing to try and says \"%s\"",
				OptSearch_Word(pri), line);
		}
		if (pri == OPT_DENOISE && (in->metalfx_modes & 8) && in->rt_available && !*line)
		{
			CHECK((*LineWith(&s, "denoise: nothing to denoise, no ray-traced effect is on") != 0) == !effect,
				"an effect is %s in the run, and denoise says \"%s\"", effect ? "on" : "never on", LineWith(&s, "denoise: "));
		}
		if (pri == OPT_RESOLUTION && (in->metalfx_modes & bits) && !sized && chosen && (in->metalfx_modes & 6))
		{
			CHECK(strstr(line, BY_PRES), "no size is drawn but one and resolution says \"%s\"", line);
		}
		if (*line && (in->metalfx_modes & bits) && !(pri == OPT_HDR && in->hdr_why))
		{
			CHECK(strstr(line, BY_ANY) || (pri == OPT_RESOLUTION && !(in->metalfx_modes & 6)) ||
				(!in->rt_available && (pri == OPT_RT || pri == OPT_DENOISE) && strstr(line, "ray tracing is not available")),
				"a priority the device can run says \"%s\"", line);
		}
	}

	for (int i = 0; i < n; i++)
	{
		CHECK(sized || players.v[OPT_CV_SCALE] == 1.0f || !(in->metalfx_modes & 6) || !c[i].set[OPT_CV_METALFX] ||
			c[i].val[OPT_CV_METALFX] > 0, "trial %d turns the scaler off in a view that is smaller with one", i + 1);
		CHECK(chosen || !c[i].set[OPT_CV_SCALE] || c[i].val[OPT_CV_SCALE] == 1.0f, "no scaler is chosen, and trial %d sets "
			"r_metalfx_scale %g", i + 1, (double)c[i].val[OPT_CV_SCALE]);
	}

	/* nothing meets the target, so every priority goes to its cheapest */
	if (shape == 0)
	{
		float least = 1.0f;
		int off = 0;

		for (int i = 0; i < n; i++)
		{
			least = (p[i].v[OPT_CV_SCALE] < least) ? p[i].v[OPT_CV_SCALE] : least;
			off |= (p[i].fx == RM_FX_OFF);
		}
		/* the presentation brings the scaler of a smaller view: the sizes are tried whatever the player's r_metalfx is */
		CHECK(!sized || least == 0.34f, "the smallest size tried is %g", (double)least);
		/* a view that stays at full size is cheapest with no scaler, unless denoise holds r_metalfx from above */
		CHECK(sized || players.v[OPT_CV_SCALE] < 1.0f || ScalerFixed(in, 0, rt) || place[OPT_UPSCALE] == OPT_NPRI ||
			!(in->metalfx_modes & 6) || off ||
			(!ByDenoiser(in) && (in->metalfx_modes & 8) && place[OPT_DENOISE] < place[OPT_UPSCALE]),
			"the view stays at full size and no trial runs without a scaler");
	}

	r = OptSearch_Result(&s, &met);
	CHECK(r != NULL, "no result");
	if (r)
	{
		optcand_t other = *r;
		const int lit = Render(in, r).effect;   /* an effect is on in the result */
		picture_t a, b;
		int after = 0, decided;

		/* the presentation decides the scaler of the result when another r_metalfx draws the same */
		other.set[OPT_CV_METALFX] = 1;
		other.val[OPT_CV_METALFX] = 0;
		a = Render(in, &other);
		other.val[OPT_CV_METALFX] = 3;
		b = Render(in, &other);
		/* but not where the denoised scaler is the only one and no effect is on: nothing decides it, and none can run */
		decided = SamePicture(&a, &b) && (a.effect || (in->metalfx_modes & 6) || ModeOf(in) == RM_PRES_RETRO);
		CHECK(!decided || !r->set[OPT_CV_METALFX], "the result writes r_metalfx %g, which the presentation decides",
			(double)r->val[OPT_CV_METALFX]);
		for (int i = 0; i < OptSearch_NumLines(&s); i++)
		{
			const char *line = OptSearch_Line(&s, i);

			after |= !strncmp(line, "result:", 7) || !strncmp(line, "closest:", 8);
			CHECK(!after || !decided || !strstr(line, "r_metalfx "), "the presentation decides the scaler, and: %s", line);
			/* the "limit" line names what else the presentation decides */
			if (!after || !strncmp(line, "limit:", 6))
			{
				continue;
			}
			CHECK(lit || !strstr(line, "denoise gave up"), "the result denoises nothing, and: %s", line);
			for (const char *at = line; (at = strstr(at, "r_")) != NULL; at++)
			{
				int cv = 0;

				while (cv < OPT_NCV && (strncmp(at, OptSearch_CvarName(cv), strlen(OptSearch_CvarName(cv))) ||
					at[strlen(OptSearch_CvarName(cv))] != ' '))
				{
					cv++;
				}
				CHECK(cv == OPT_NCV || r->set[cv], "the result has no %s, and: %s", OptSearch_CvarName(cv), line);
			}
			if (strstr(line, "as rt turned the last"))
			{
				CHECK(rt && effect && !lit, "rt turned no effect off, and: %s", line);
			}
		}
	}
}

/* one search of the ranks that in has (and of its hints and hdr_why), with these settings; effects has a bit for each of
   the player's four switches */
static void
Search(optinput_t *in, int presentation, float denoiser, float models, int effects, int sky, int modes, float metalfx,
	float scale, int shape)
{
	in->rt_available = 1;
	in->metalfx_modes = modes;
	in->presentation = presentation;
	in->player_metalfx = metalfx;
	in->player_scale = scale;
	effects |= sky ? 0 : 1 << (OPT_CV_SUN - OPT_CV_SHADOWS);   /* the player's sun, where it is no effect */
	for (int i = 0; i < 4; i++)
	{
		in->player_rt[i] = (float)((effects >> i) & 1);
	}
	in->sun_sky = sky;
	in->denoiser = denoiser;
	in->direct_models = models;
	in->target_ms = 10.0f;
	in->stat = OPT_STAT_MEAN;
	in->rounds = MAXTRIALS;
	in->seconds = 3600.0f;

	snprintf(where, sizeof(where), "presentation %d, denoiser %g, models %g, effects %d, sky %d, rank %d %d %d %d %d of %d, "
		"modes %d, r_metalfx %g, scale %g, shape %d, hints %g %g %g %g", presentation, (double)denoiser, (double)models,
		effects, sky, in->rank[0], in->rank[1], in->rank[2], in->rank[3], in->rank[4], in->nrank, in->metalfx_modes,
		(double)in->player_metalfx, (double)in->player_scale, shape, (double)in->hint_ms[0], (double)in->hint_ms[1],
		(double)in->hint_ms[2], (double)in->hint_ms[3]);
	OneSearch(in, shape);
}

static void
Grid(int presentation, float denoiser, float models, int effects)
{
	static const int scaler_ranks[16][3] = {
		{ -1, -1, -1 }, { OPT_RESOLUTION, -1, -1 }, { OPT_UPSCALE, -1, -1 }, { OPT_DENOISE, -1, -1 },
		{ OPT_RESOLUTION, OPT_UPSCALE, -1 }, { OPT_UPSCALE, OPT_RESOLUTION, -1 },
		{ OPT_RESOLUTION, OPT_DENOISE, -1 }, { OPT_DENOISE, OPT_RESOLUTION, -1 },
		{ OPT_UPSCALE, OPT_DENOISE, -1 }, { OPT_DENOISE, OPT_UPSCALE, -1 },
		{ OPT_RESOLUTION, OPT_UPSCALE, OPT_DENOISE }, { OPT_RESOLUTION, OPT_DENOISE, OPT_UPSCALE },
		{ OPT_UPSCALE, OPT_RESOLUTION, OPT_DENOISE }, { OPT_DENOISE, OPT_RESOLUTION, OPT_UPSCALE },
		{ OPT_UPSCALE, OPT_DENOISE, OPT_RESOLUTION }, { OPT_DENOISE, OPT_UPSCALE, OPT_RESOLUTION }
	};
	static const float scales[] = { 0.0f, 0.5f, 1.0f, 1.5f };
	static const float scalers[] = { 0.0f, 3.0f, 1.0f, 2.0f };

	said = 0;
	for (int k = 0; k < 16 * 3 * 8 * 4 * 4 * 4; k++)
	{
		const int *sr = scaler_ranks[k % 16];
		const int rt = k / 16 % 3;               /* rt ranked first, last or not at all; hdr beside it */
		const int modes = 1 | ((k / 48 % 8) << 1);
		const float metalfx = scalers[k / 384 % 4];
		const int shape = k / 6144;
		int sizes = 0;
		optinput_t in;

		/* r_metalfx 1 and 2 where the device lacks that scaler, which then runs as none, and where the player's counts:
		   EveryRank has them under the other looks and beside the other settings too */
		if ((metalfx == 1 && (modes & 2)) || (metalfx == 2 && (modes & 6)) ||
			(metalfx && metalfx < 3 && (presentation > OPT_PRES_ENHANCED || denoiser >= 2 || effects)))
		{
			continue;
		}
		/* without the denoised scaler r_rt_denoiser 2 runs as 1, the other grid's: one such device is enough */
		if (denoiser >= 2 && !(modes & 8) && modes != 7)
		{
			continue;
		}
		/* the same search twice: the player's scale is not read where resolution is ranked, so its four values go round with
		   the four shapes there; nor are the player's effects where rt is ranked, nor r_rt_direct_models where it is not */
		for (int i = 0; i < 3; i++)
		{
			sizes |= (sr[i] == OPT_RESOLUTION);
		}
		if ((sizes && (k / 1536 + k + k / 48) % 4 != shape) || (effects && rt != 2) || (!models && rt == 2))
		{
			continue;
		}
		memset(&in, 0, sizeof(in));
		if (rt == 0)
		{
			in.rank[in.nrank++] = OPT_RT;
		}
		for (int i = 0; i < 3 && sr[i] >= 0; i++)
		{
			in.rank[in.nrank++] = sr[i];
		}
		if (rt == 1)
		{
			in.rank[in.nrank++] = OPT_HDR;
			in.rank[in.nrank++] = OPT_RT;
		}
		Search(&in, presentation, denoiser, models, effects, 1, modes, metalfx, scales[k / 1536 % 4], shape);

		/* a device that traces no rays draws Stock (Retro excepted): the same candidates as under Stock */
		in.rt_available = 0;
		if (presentation == OPT_PRES_STOCK && denoiser < 2 && !effects && shape == 3)
		{
			OneSearch(&in, shape);
		}
		if (ModeOf(&in) == RM_PRES_STOCK && presentation != OPT_PRES_STOCK && denoiser < 2 && models)
		{
			static optsearch_t s;
			static optcand_t a[MAXTRIALS], b[MAXTRIALS];
			int na, nb;

			na = Play(&s, &in, shape, a);
			in.presentation = OPT_PRES_STOCK;
			nb = Play(&s, &in, shape, b);
			CHECK(na == nb && !memcmp(a, b, sizeof(a[0]) * (size_t)na), "without ray tracing the candidates are not Stock's");
		}
	}
}

/* FIX490: the five settings that have steps, in every order and with any of them not ranked, on every device, under Stock
   with each r_metalfx; the other settings go round with the order's number. Where hinted, each order that ranks rt also
   with the probe's hints, which sort rt's switches: each effect once the dearest and once the cheapest */
static void
EveryRank(int presentation, int sky, int hinted)
{
	static const float scales[] = { 0.0f, 0.5f, 1.5f };
	static const char *const why = "this display reports no extended range";
	int ranks = 0;

	said = 0;
	for (int code = 0; code < 6 * 6 * 6 * 6 * 6; code++)
	{
		optinput_t in;
		int seen = 0, ends = 0, ok = 1, x = code;

		/* one digit of code for each place in the order: a priority not met yet, or 0 from the order's end on */
		memset(&in, 0, sizeof(in));
		for (int i = 0; i < 5; i++, x /= 6)
		{
			const int d = x % 6;

			ends |= !d;
			ok &= d ? !ends && !(seen & (1 << d)) : 1;
			seen |= 1 << d;
			if (d)
			{
				in.rank[in.nrank++] = d - 1;
			}
		}
		if (!ok)
		{
			continue;
		}
		for (int k = 0; k < 8 * ((presentation == OPT_PRES_STOCK) ? 4 : 2); k++)
		{
			const int metalfx = (presentation == OPT_PRES_STOCK) ? k / 8 : (k / 8 * 2 + ranks) % 4;

			/* no effect of the player's in every other pair of orders, else each set of the four switches in turn */
			Search(&in, presentation, (float)(1 + (k + ranks) % 2), 1, (ranks / 2 % 2) ? 1 + (ranks + k / 8) % 15 : 0, sky,
				1 | ((k % 8) << 1), (float)metalfx, scales[ranks % 3], (ranks + k / 8) % 4);
		}
		in.have_hints = 1;
		in.hdr_why = why;
		for (int k = 0; k < ((hinted && (seen & (1 << (OPT_RT + 1)))) ? 8 * 2 : 0); k++)
		{
			for (int i = 0; i < 4; i++)
			{
				/* the first four: k's effect the dearest; the others: the cheapest */
				in.hint_ms[i] = (i == k % 4) ? ((k & 4) ? 0.5f : 9.0f) : (float)(1 + (i + ranks) % 4);
			}
			/* a device with every scaler and one of the others; the denoised one follows the effects */
			Search(&in, presentation, (float)(1 + (k / 8 + ranks) % 2), 1, (ranks + k) % 16, sky,
				(k < 8) ? 15 : 1 | (((ranks + k) % 7) << 1), (float)((ranks + k) % 4), scales[ranks % 3], (k + ranks / 4) % 4);
			in.hdr_why = in.hdr_why ? NULL : why;
		}
		ranks++;
	}
	CHECK(ranks == 326, "%d orders of five settings", ranks);
}

int
main(void)
{
	for (int pres = OPT_PRES_STOCK; pres <= OPT_PRES_RTPRIMARY; pres++)
	{
		if (TEST_LOOKS & (1 << pres))
		{
			Grid(pres, 1, 1, 0);
			Grid(pres, 2, 1, 0);
		}
	}
	if (TEST_LOOKS & (1 << OPT_PRES_STOCK))
	{
		/* the player's own effects on, and Ray traced with the models at gl1's light */
		Grid(OPT_PRES_STOCK, 1, 1, 15);
		Grid(OPT_PRES_STOCK, 2, 1, 15);
		Grid(OPT_PRES_RTPRIMARY, 1, 0, 0);
	}
	for (int pres = OPT_PRES_STOCK; pres <= OPT_PRES_RTPRIMARY; pres++)
	{
		if (TEST_LOOKS & (1 << pres))
		{
			/* the shipped table leaves rt's switches to the ladder under Stock alone, so no other look has an order */
			EveryRank(pres, 1, pres == OPT_PRES_STOCK || TEST_LOOKS != 15);
			if (pres == OPT_PRES_STOCK)
			{
				/* a map without sky, for the look that leaves the sun to rt's ladder; the player's sun is on there */
				EveryRank(pres, 0, 1);
			}
		}
	}
#ifdef TEST_ROWS
	{
		static optsearch_t s;
		static optcand_t c[MAXTRIALS];
		optinput_t in = { .rank = { OPT_RT, OPT_RESOLUTION, OPT_HDR, OPT_UPSCALE, OPT_DENOISE }, .nrank = 5,
			.rt_available = 1, .metalfx_modes = 15, .target_ms = 10.0f, .rounds = MAXTRIALS, .seconds = 3600.0f };

		/* the rows check-video-menu.sh compiles in: Ray traced decides HDR, the water's hits and the gun shadow too */
		snprintf(where, sizeof(where), "other rows, Ray traced");
		in.presentation = OPT_PRES_RTPRIMARY;
		Play(&s, &in, 0, c);
		CHECK(!strcmp(LineWith(&s, "hdr:"), "hdr: not tried: " BY_PRES), "hdr: %s", LineWith(&s, "hdr:"));
		CHECK(!strcmp(LineWith(&s, "rt:"), "rt: not tried: " BY_PRES), "rt: %s", LineWith(&s, "rt:"));

		/* and Enhanced decides the scale, the AO's rays and the scaler */
		snprintf(where, sizeof(where), "other rows, Enhanced");
		in.presentation = OPT_PRES_ENHANCED;
		OneSearch(&in, 0);
		Play(&s, &in, 0, c);
		CHECK(!strcmp(LineWith(&s, "resolution:"), "resolution: not tried: " BY_PRES), "%s", LineWith(&s, "resolution:"));
		CHECK(!strcmp(LineWith(&s, "upscale:"), "upscale: not tried: " BY_PRES), "%s", LineWith(&s, "upscale:"));
		CHECK(!strcmp(LineWith(&s, "denoise:"), "denoise: not tried: " BY_PRES), "%s", LineWith(&s, "denoise:"));
		CHECK(*LineWith(&s, "r_rt_ao_rays: " BY_PRES), "no line says that r_rt_ao_rays is decided");
		CHECK(!*LineWith(&s, "r_rt_ao: "), "r_rt_ao is the player's here: %s", LineWith(&s, "r_rt_ao: "));
		CHECK(c[0].set[OPT_CV_AO] && !c[0].set[OPT_CV_AO_RAYS] && c[0].set[OPT_CV_AO_SCALE], "the AO's settings");
	}
#endif
	printf("optsearch_pres_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
