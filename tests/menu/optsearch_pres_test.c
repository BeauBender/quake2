/*
 * FIX449: the settings optimizer's search (src/client/menu/optsearch.c)
 * under the Ray traced presentation, against the renderer's own rules,
 * linked with it: rm_pres_decide, rm_pres_value and rm_pres_fx
 * (rm_rtgate.c), rm_fx_view_mode and rm_fx_scale (rm_metalfx.c). Over a
 * grid of ranks, devices, player's settings and measurements:
 *  - no two candidates of one search render the same;
 *  - every value a candidate sets is the value the renderer runs;
 *  - a ranked priority with no step has the device's reason or "set by
 *    the presentation", and has it where all its steps render the same;
 *  - from the result line on, no line names a scaler's value where the
 *    presentation decides the scaler, and the player's r_metalfx is left
 *    as it is;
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
#include <strings.h>

#include "src/client/menu/header/optsearch.h"
#include "src/client/refresh/metal/header/rm_metalfx.h"
#include "src/client/refresh/metal/header/rm_rtgate.h"

#define OUT_H 2160        /* an output above the default internal size, as the menu assumes */
#define MAXTRIALS 40
#define PLAYERS (-7.0f)   /* the player's value of a cvar the search does not set: one, whatever it is */
#define BY_PRES "set by the presentation"

/* vidrules.c's one engine symbol */
int
Q_stricmp(const char *s1, const char *s2)
{
	return strcasecmp(s1, s2);
}

static int checks, failures;

#define CHECK(cond, ...) \
	do { \
		checks++; \
		if (!(cond) && failures++ < 20) \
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
	const float metalfx = c->set[OPT_CV_METALFX] ? c->val[OPT_CV_METALFX] : in->player_metalfx;
	float scale = c->set[OPT_CV_SCALE] ? c->val[OPT_CV_SCALE] : in->player_scale;
	picture_t p;
	int below;

	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		p.v[cv] = rm_pres_value(mode, OptSearch_CvarName(cv), c->set[cv] ? c->val[cv] : PLAYERS);
	}
	/* an effect that is off reads none of its cost settings */
	if (p.v[OPT_CV_AO] == 0)
	{
		p.v[OPT_CV_AO_RAYS] = p.v[OPT_CV_AO_SCALE] = 0;
	}
	if (p.v[OPT_CV_WATER] == 0)
	{
		p.v[OPT_CV_WATER_HITS] = 0;
	}

	/* RM_PresBelow, RM_Effect and RM_FX_Read; Ray traced reads the water on, so an effect is on (the denoised scaler runs) */
	scale = rm_fx_scale(rm_pres_value(mode, "r_metalfx_scale", scale), RM_FX_ROWS_APPLE9, OUT_H, RM_FX_RATIO_MAX);
	below = scale < 1.0f;
	p.fx = rm_fx_view_mode(rm_pres_fx(mode, metalfx, (in->metalfx_modes & 4) != 0, 0, below),
		(unsigned)in->metalfx_modes, 1);
	/* RM_FX_Begin: with no scaler the view is drawn at the output's size; Retro never scales */
	p.v[OPT_CV_METALFX] = (float)p.fx;
	p.v[OPT_CV_SCALE] = (p.fx == RM_FX_OFF || mode == RM_PRES_RETRO) ? 1.0f : scale;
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

/* the player's settings with r_metalfx at metalfx and, where it is above 0, r_metalfx_scale at scale */
static picture_t
RenderAt(const optinput_t *in, float metalfx, float scale)
{
	optcand_t c = { { 0 } };

	c.set[OPT_CV_METALFX] = 1;
	c.val[OPT_CV_METALFX] = metalfx;
	c.set[OPT_CV_SCALE] = scale > 0;
	c.val[OPT_CV_SCALE] = scale;
	return Render(in, &c);
}

/* whether the renderer runs the same thing whatever r_metalfx is, at every size in play: the ladder's when sized, else the player's */
static int
ScalerFixed(const optinput_t *in, int sized)
{
	static const float steps[] = { 1.0f, 0.75f, 0.5f, 0.34f };

	for (int i = 0; i < (sized ? 4 : 1); i++)
	{
		const picture_t off = RenderAt(in, 0, sized ? steps[i] : 0);

		for (int v = 1; v < 4; v++)
		{
			const picture_t p = RenderAt(in, (float)v, sized ? steps[i] : 0);

			if (!SamePicture(&p, &off))
			{
				return 0;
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
	const picture_t smallest = RenderAt(in, 2, 0.34f), players = RenderAt(in, 2, 0);
	int met, place[OPT_NPRI], sized;

	for (int i = 0; i < n; i++)
	{
		p[i] = Render(in, &c[i]);
		for (int j = 0; j < i; j++)
		{
			CHECK(!SamePicture(&p[i], &p[j]), "trials %d and %d render the same", j + 1, i + 1);
		}
		for (int cv = 0; cv < OPT_NCV; cv++)
		{
			const int sw = (cv == OPT_CV_WATER_HITS) ? OPT_CV_WATER : (cv == OPT_CV_AO_RAYS || cv == OPT_CV_AO_SCALE) ?
				OPT_CV_AO : -1;

			/* the candidate itself turned the setting's effect off: it had run before */
			if (sw >= 0 && c[i].set[sw] && c[i].val[sw] == 0)
			{
				continue;
			}
			CHECK(!c[i].set[cv] || p[i].v[cv] == c[i].val[cv], "trial %d sets %s %g, which runs as %g", i + 1,
				OptSearch_CvarName(cv), (double)c[i].val[cv], (double)p[i].v[cv]);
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
	/* whether the run changes the view's size: resolution is ranked, and the renderer draws the size it is given */
	sized = place[OPT_RESOLUTION] < OPT_NPRI && smallest.v[OPT_CV_SCALE] == 0.34f;
	for (int i = 0; i < in->nrank; i++)
	{
		const int pri = in->rank[i];
		const int bits = (pri == OPT_UPSCALE) ? 6 : (pri == OPT_DENOISE) ? 8 : 14;
		char start[64];
		const char *line;

		snprintf(start, sizeof(start), "%s: not tried: ", OptSearch_Word(pri));
		line = LineWith(&s, start);
		if ((pri == OPT_UPSCALE || pri == OPT_DENOISE) && (in->metalfx_modes & bits) && ScalerFixed(in, sized))
		{
			CHECK(strstr(line, BY_PRES), "%s has nothing to try and says \"%s\"", OptSearch_Word(pri), line);
		}
		if (pri == OPT_RESOLUTION && (in->metalfx_modes & bits) && !sized)
		{
			CHECK(strstr(line, BY_PRES), "no size is drawn but one and resolution says \"%s\"", line);
		}
		if (*line && (in->metalfx_modes & bits) && !(pri == OPT_HDR && in->hdr_why))
		{
			CHECK(strstr(line, BY_PRES), "a priority the device can run says \"%s\"", line);
		}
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
		CHECK(sized || players.v[OPT_CV_SCALE] < 1.0f || ScalerFixed(in, 0) || place[OPT_UPSCALE] == OPT_NPRI ||
			!(in->metalfx_modes & 6) || ((in->metalfx_modes & 8) && place[OPT_DENOISE] < place[OPT_UPSCALE]) || off,
			"the view stays at full size and no trial runs without a scaler");
	}

	r = OptSearch_Result(&s, &met);
	CHECK(r != NULL, "no result");
	if (r)
	{
		optcand_t other = *r;
		picture_t a, b;
		int after = 0, decided;

		/* the presentation decides the scaler of the result when another r_metalfx draws the same */
		other.set[OPT_CV_METALFX] = 1;
		other.val[OPT_CV_METALFX] = 0;
		a = Render(in, &other);
		other.val[OPT_CV_METALFX] = 2;
		b = Render(in, &other);
		decided = SamePicture(&a, &b);
		CHECK(!decided || !r->set[OPT_CV_METALFX], "the result writes r_metalfx %g, which the presentation decides",
			(double)r->val[OPT_CV_METALFX]);
		for (int i = 0; i < OptSearch_NumLines(&s); i++)
		{
			const char *line = OptSearch_Line(&s, i);

			after |= !strncmp(line, "result:", 7) || !strncmp(line, "closest:", 8);
			CHECK(!after || !decided || !strstr(line, "r_metalfx "), "the presentation decides the scaler, and: %s", line);
		}
	}
}

static void
Grid(int presentation)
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
	static const float scales[] = { 0.0f, 0.5f, 1.0f };

	for (int k = 0; k < 16 * 3 * 8 * 2 * 3 * 4; k++)
	{
		const int *sr = scaler_ranks[k % 16];
		const int rt = k / 16 % 3;               /* rt ranked first, last or not at all; hdr beside it */
		optinput_t in;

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
		in.rt_available = 1;
		in.metalfx_modes = 1 | ((k / 48 % 8) << 1);
		in.presentation = presentation;
		in.player_metalfx = (k / 384 % 2) ? 3.0f : 0.0f;
		in.player_scale = scales[k / 768 % 3];
		in.target_ms = 10.0f;
		in.stat = OPT_STAT_MEAN;
		in.rounds = MAXTRIALS;
		in.seconds = 3600.0f;

		snprintf(where, sizeof(where), "presentation %d, rank %d %d %d %d %d of %d, modes %d, r_metalfx %g, scale %g, shape %d",
			presentation, in.rank[0], in.rank[1], in.rank[2], in.rank[3], in.rank[4], in.nrank, in.metalfx_modes,
			(double)in.player_metalfx, (double)in.player_scale, k / 2304);
		OneSearch(&in, k / 2304);

		/* a device that traces no rays draws Stock: the same candidates as under Stock */
		{
			static optsearch_t s;
			static optcand_t a[MAXTRIALS], b[MAXTRIALS];
			int na, nb;

			in.rt_available = 0;
			na = Play(&s, &in, k / 2304, a);
			in.presentation = OPT_PRES_STOCK;
			nb = Play(&s, &in, k / 2304, b);
			CHECK(na == nb && !memcmp(a, b, sizeof(a[0]) * (size_t)na), "without ray tracing the candidates are not Stock's");
		}
	}
}

int
main(void)
{
	Grid(OPT_PRES_RTPRIMARY);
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
