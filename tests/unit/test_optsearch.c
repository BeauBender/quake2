/*
 * The settings optimizer's search (TASK203, src/client/menu/optsearch.c;
 * docs/plans/settings-optimizer.md, section 4) on recorded measurements:
 * the plan's worked trace gives its ten rows, meeting the target keeps
 * the most of the highest-ranked, missing gives up the lowest first and
 * the dearest step first by the hints, nothing meeting gives the closest
 * with its limit, the caps stop it with the best so far, a false
 * capability is never tried, and the same inputs give the same run.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "test.h"
#include "../../src/client/menu/header/optsearch.h"

static void
DefaultInput(optinput_t *in)
{
	memset(in, 0, sizeof(*in));
	in->nrank = 0;
	in->rank[in->nrank++] = OPT_RT;
	in->rank[in->nrank++] = OPT_RESOLUTION;
	in->rank[in->nrank++] = OPT_HDR;
	in->rank[in->nrank++] = OPT_UPSCALE;
	in->rank[in->nrank++] = OPT_DENOISE;
	in->rank[in->nrank++] = OPT_PRESENTATION;
	in->rt_available = 1;
	in->metalfx_modes = 1 | 2 | 4 | 8;
	in->hdr_why = NULL;
	in->presentation = OPT_PRES_STOCK;
	in->player_metalfx = 0.0f;
	in->player_scale = 0.0f;
	in->sun_sky = 1;
	in->target_ms = 16.7f;
	in->stat = 95;
	in->rounds = 10;
	in->seconds = 300.0f;
	in->probe_seconds = 10.0f;
}

static optmeasure_t
Meas(float stat)
{
	optmeasure_t m;

	m.stat_ms = stat;
	m.mean_ms = stat * 0.8f;
	m.p95_ms = stat;
	m.presented_fps = 1000.0f / (stat * 0.8f);
	m.seconds = 10.0f;
	return m;
}

static int
Has(const optsearch_t *s, const char *text)
{
	for (int i = 0; i < OptSearch_NumLines(s); i++)
	{
		if (strstr(OptSearch_Line(s, i), text))
		{
			return 1;
		}
	}
	return 0;
}

/* plays the search on a list of statistics, one per timed trial; the candidates in got */
static int
Play(optsearch_t *s, const optinput_t *in, const float *stats, int nstats, optcand_t *got, int max)
{
	optcand_t c;
	int n = 0;

	OptSearch_Init(s, in);
	while (n < max && OptSearch_Next(s, &c))
	{
		const optmeasure_t m = Meas((n < nstats) ? stats[n] : 99.0f);

		got[n] = c;
		OptSearch_Record(s, &m);
		n++;
	}
	/* one more Next ends the replay on the last measurement */
	OptSearch_Next(s, &c);
	return n;
}

static const float trace[] = { 30.0f, 26.0f, 24.0f, 22.0f, 18.0f, 12.0f, 15.0f, 17.0f, 16.0f, 16.5f };

/* section 4.2's table, row by row */
TEST(optsearch_worked_trace)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const optcand_t *r;
	int met = 0, n;
	t_text_t t = { 0 };

	DefaultInput(&in);
	n = Play(&s, &in, trace, 10, c, 16);
	T_REQUIRE(n == 10);

	T_EQ_FLT(c[0].val[OPT_CV_METALFX], 3.0f);
	T_EQ_FLT(c[0].val[OPT_CV_SCALE], 1.0f);
	T_EQ_FLT(c[0].val[OPT_CV_HDR], 1.0f);
	T_EQ_INT(c[0].pos[OPT_RT], 0);
	T_EQ_FLT(c[0].val[OPT_CV_AO_RAYS], 2.0f);
	T_EQ_FLT(c[0].val[OPT_CV_WATER_HITS], 1.0f);
	T_EQ_FLT(c[1].val[OPT_CV_METALFX], 2.0f);
	T_EQ_FLT(c[2].val[OPT_CV_METALFX], 0.0f);
	T_EQ_FLT(c[3].val[OPT_CV_HDR], 0.0f);
	T_EQ_FLT(c[4].val[OPT_CV_SCALE], 0.34f);
	T_EQ_FLT(c[4].val[OPT_CV_METALFX], 1.0f);   /* forced on by resolution */
	T_EQ_INT(c[4].pos[OPT_UPSCALE], 2);         /* upscale still stands at its 0 step */
	T_EQ_INT(c[5].pos[OPT_RT], 9);
	for (int cv = OPT_CV_SHADOWS; cv <= OPT_CV_GUNSHADOW; cv++)
	{
		T_EQ_FLT(c[5].val[cv], 0.0f);
	}
	T_EQ_INT(c[5].set[OPT_CV_GUNSHADOW], 0);    /* FIX490: no effect traces a scene, so the weapon's shadow is not read */
	T_EQ_INT(c[6].pos[OPT_RT], 4);
	T_EQ_FLT(c[6].val[OPT_CV_AO_SCALE], 0.33f);
	T_EQ_FLT(c[6].val[OPT_CV_AO], 1.0f);
	T_EQ_INT(c[7].pos[OPT_RT], 2);
	T_EQ_FLT(c[7].val[OPT_CV_AO_RAYS], 1.0f);
	T_EQ_FLT(c[7].val[OPT_CV_AO_SCALE], 1.0f);
	T_EQ_INT(c[8].pos[OPT_RT], 3);
	T_EQ_FLT(c[8].val[OPT_CV_AO_SCALE], 0.5f);
	T_EQ_INT(c[9].pos[OPT_RT], 3);
	T_EQ_FLT(c[9].val[OPT_CV_SCALE], 0.5f);
	T_EQ_FLT(c[9].val[OPT_CV_METALFX], 1.0f);

	r = OptSearch_Result(&s, &met);
	T_REQUIRE(r != NULL);
	T_EQ_INT(met, 1);
	T_EQ_MEM(r, &c[9], sizeof(*r));
	T_CHECK(Has(&s, "r_metalfx 1: forced on by resolution 0.5"));
	T_CHECK(Has(&s, "round cap"));

	for (int i = 0; i < OptSearch_NumLines(&s); i++)
	{
		t_text_printf(&t, "%s\n", OptSearch_Line(&s, i));
	}
	t_pin("optsearch_worked_trace", t.data);
	t_text_free(&t);
}

/* a trial passes when its statistic is at most the target; the first meeting it ends the run at one round */
TEST(optsearch_first_meets_ends_at_one)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[4];
	const float one[] = { 16.7f };
	int met = 0;

	DefaultInput(&in);
	T_EQ_INT(Play(&s, &in, one, 1, c, 4), 1);
	T_REQUIRE(OptSearch_Result(&s, &met) != NULL);
	T_EQ_INT(met, 1);
	T_CHECK(Has(&s, "nothing is given up"));
}

/* recorded measurements that meet the target: the result keeps the most of the highest-ranked */
TEST(optsearch_meets_keeps_highest_ranked)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const optcand_t *r;
	const float stats[] = { 18.0f, 14.0f };
	int met = 0;

	DefaultInput(&in);
	in.target_ms = 15.0f;
	T_EQ_INT(Play(&s, &in, stats, 2, c, 16), 2);
	r = OptSearch_Result(&s, &met);
	T_REQUIRE(r != NULL);
	T_EQ_INT(met, 1);
	T_EQ_INT(r->pos[OPT_RT], 0);
	T_EQ_INT(r->pos[OPT_RESOLUTION], 0);
	T_EQ_INT(r->pos[OPT_HDR], 0);
	T_EQ_INT(r->pos[OPT_UPSCALE], 0);
	T_EQ_INT(r->pos[OPT_DENOISE], 1);   /* the lowest-ranked, and only it, given up */
	T_CHECK(Has(&s, "r_metalfx 2: denoise"));
}

/* missing gives up the lowest-ranked first; within rt the switches go dearest first by the hints */
TEST(optsearch_gives_up_lowest_first_dearest_by_hints)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[4];
	const float miss[] = { 30.0f, 30.0f };

	DefaultInput(&in);
	in.nrank = 2;
	in.rank[0] = OPT_RT;
	in.rank[1] = OPT_HDR;
	T_EQ_INT(Play(&s, &in, miss, 2, c, 2), 2);
	T_EQ_INT(c[1].pos[OPT_HDR], 1);
	T_EQ_INT(c[1].pos[OPT_RT], 0);
	T_EQ_INT(c[0].set[OPT_CV_METALFX], 0);   /* not ranked: the player's value stays */
	T_EQ_INT(c[0].set[OPT_CV_SCALE], 0);

	/* no hints: the fixed order, ao, water, sun, shadows, gun shadow */
	T_EQ_INT(s.nsteps[OPT_RT], 10);
	T_EQ_FLT(s.steps[OPT_RT][5][OPT_CV_AO], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][5][OPT_CV_WATER], 1.0f);
	T_EQ_FLT(s.steps[OPT_RT][6][OPT_CV_WATER], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][7][OPT_CV_SUN], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][8][OPT_CV_SHADOWS], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][8][OPT_CV_GUNSHADOW], 1.0f);

	/* hints: sun the dearest, then water, ao, shadows; the gun shadow stays last */
	in.have_hints = 1;
	in.hint_ms[0] = 0.5f;
	in.hint_ms[1] = 3.0f;
	in.hint_ms[2] = 1.0f;
	in.hint_ms[3] = 2.0f;
	OptSearch_Init(&s, &in);
	T_EQ_FLT(s.steps[OPT_RT][5][OPT_CV_SUN], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][5][OPT_CV_WATER], 1.0f);
	T_EQ_FLT(s.steps[OPT_RT][6][OPT_CV_WATER], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][6][OPT_CV_AO], 1.0f);
	T_EQ_FLT(s.steps[OPT_RT][7][OPT_CV_AO], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][8][OPT_CV_SHADOWS], 0.0f);
	T_EQ_FLT(s.steps[OPT_RT][8][OPT_CV_GUNSHADOW], 1.0f);
	T_EQ_FLT(s.steps[OPT_RT][9][OPT_CV_GUNSHADOW], 0.0f);
}

/* nothing meets the target: the closest measured, with the line naming its limit */
TEST(optsearch_nothing_meets_gives_closest)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const optcand_t *r;
	const float stats[] = { 40.0f, 39.0f, 38.0f, 37.0f, 36.0f, 21.0f, 25.0f, 30.0f, 33.0f, 34.0f };
	int met = 1, n;

	DefaultInput(&in);
	n = Play(&s, &in, stats, 10, c, 16);
	T_CHECK(n <= 10);
	r = OptSearch_Result(&s, &met);
	T_REQUIRE(r != NULL);
	T_EQ_INT(met, 0);
	T_EQ_MEM(r, &c[5], sizeof(*r));   /* 21 ms, every ranked setting at its cheapest */
	T_CHECK(Has(&s, "closest: 21.0 ms against 16.7 ms"));
	T_CHECK(Has(&s, "limit: every ranked setting is at its cheapest"));
}

/* the same inputs give the same candidates, result and report, run twice */
TEST(optsearch_deterministic)
{
	static optsearch_t a, b;
	optinput_t in;
	optcand_t ca[16], cb[16];
	int na, nb;

	DefaultInput(&in);
	na = Play(&a, &in, trace, 10, ca, 16);
	nb = Play(&b, &in, trace, 10, cb, 16);
	T_EQ_INT(na, nb);
	T_EQ_MEM(ca, cb, sizeof(ca[0]) * (size_t)na);
	T_EQ_INT(OptSearch_NumLines(&a), OptSearch_NumLines(&b));
	for (int i = 0; i < OptSearch_NumLines(&a); i++)
	{
		T_EQ_STR(OptSearch_Line(&a, i), OptSearch_Line(&b, i));
	}
}

/* the round cap and the time cap each stop the search with the best so far */
TEST(optsearch_caps_stop_with_best)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	int met = 1;

	DefaultInput(&in);
	in.rounds = 3;
	T_EQ_INT(Play(&s, &in, trace, 10, c, 16), 3);
	T_REQUIRE(OptSearch_Result(&s, &met) != NULL);
	T_EQ_INT(met, 0);
	T_EQ_MEM(OptSearch_Result(&s, &met), &c[2], sizeof(c[0]));   /* 24 ms, the closest so far */
	T_CHECK(Has(&s, "round cap"));

	DefaultInput(&in);
	in.rounds = 7;
	T_EQ_INT(Play(&s, &in, trace, 10, c, 16), 7);
	T_EQ_MEM(OptSearch_Result(&s, &met), &c[6], sizeof(c[0]));   /* rt position 4 met, the best so far */
	T_EQ_INT(met, 1);

	/* the probe's 10 s and four trials of 10 s reach 50 s */
	DefaultInput(&in);
	in.seconds = 50.0f;
	T_EQ_INT(Play(&s, &in, trace, 10, c, 16), 4);
	T_CHECK(Has(&s, "time cap"));
	T_REQUIRE(OptSearch_Result(&s, &met) != NULL);
	T_EQ_MEM(OptSearch_Result(&s, &met), &c[3], sizeof(c[0]));

	/* a cap past what the search may hold is held */
	DefaultInput(&in);
	in.rounds = 100000;
	OptSearch_Init(&s, &in);
	T_EQ_INT(s.in.rounds, OPT_MAXROUNDS);
}

/* a run stopped before the search ended: the report ends with the best so far, its limit and what it gave up */
TEST(optsearch_stop_reports_best_so_far)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	int met = 1;

	/* three trials of the worked trace, none meeting: the closest and its limit */
	DefaultInput(&in);
	T_EQ_INT(Play(&s, &in, trace, 3, c, 3), 3);
	T_CHECK(!Has(&s, "closest:"));
	OptSearch_Stop(&s, "a disconnect came before the demo's end");
	T_CHECK(Has(&s, "stopped before the search ended: a disconnect came before the demo's end"));
	T_CHECK(Has(&s, "closest: 24.0 ms against 16.7 ms (trial 3"));
	T_CHECK(Has(&s, "limit: the run stopped before the search ended: a disconnect"));
	T_REQUIRE(OptSearch_Result(&s, &met) != NULL);
	T_EQ_INT(met, 0);
	T_EQ_MEM(OptSearch_Result(&s, &met), &c[2], sizeof(c[0]));
	T_CHECK(s.stopped == NULL);

	/* seven trials, rt position 4 met: the result and what it gave up */
	DefaultInput(&in);
	T_EQ_INT(Play(&s, &in, trace, 7, c, 7), 7);
	OptSearch_Stop(&s, "the time cap ended it");
	T_CHECK(Has(&s, "result: trial "));
	T_CHECK(Has(&s, "gave up step 1 of"));
	T_CHECK(Has(&s, "stopped before the search ended: the time cap ended it"));
	T_EQ_INT(OptSearch_NumLines(&s) > 0, 1);
}

/* warm-up frames are not in a trial's statistic */
TEST(optsearch_warmup_left_out)
{
	long long t[40];
	optmeasure_t m;
	int n = 0;
	long long now = 1000000;

	/* 2 s of slow frames (100 ms), then 20 frames of 10 ms */
	t[n++] = now;
	for (int i = 0; i < 20; i++)
	{
		now += 100000;
		t[n++] = now;
	}
	for (int i = 0; i < 19; i++)
	{
		now += 10000;
		t[n++] = now;
	}
	T_EQ_INT(OptSearch_Stats(t, n, 2.0f, 95, &m), 1);
	T_EQ_FLT(m.p95_ms, 10.0f);
	T_EQ_FLT(m.mean_ms, 10.0f);
	T_EQ_FLT(m.stat_ms, 10.0f);
	T_EQ_INT(OptSearch_Stats(t, n, 0.0f, OPT_STAT_MEAN, &m), 1);
	T_CHECK(m.mean_ms > 50.0f);
	T_EQ_FLT(m.p95_ms, 100.0f);
	T_EQ_INT(OptSearch_Stats(t, n, 60.0f, 95, &m), 0);   /* nothing left after the warm-up */
	T_EQ_INT(OptSearch_Stats(t, 1, 0.0f, 95, &m), 0);
}

/* a priority whose capability is false is never tried, and the report says why */
TEST(optsearch_false_capability_never_tried)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	int n;

	DefaultInput(&in);
	in.rt_available = 0;
	in.metalfx_modes = 1;
	in.hdr_why = "this display reports no extended range";
	n = Play(&s, &in, trace, 10, c, 16);
	T_EQ_INT(n, 1);   /* nothing to turn: one trial */
	for (int cv = 0; cv < OPT_NCV; cv++)
	{
		T_EQ_INT(c[0].set[cv], 0);
	}
	T_CHECK(Has(&s, "rt: not tried: ray tracing is not available on this device"));
	T_CHECK(Has(&s, "resolution: not tried: no MetalFX scaler on this device"));
	T_CHECK(Has(&s, "upscale: not tried: no MetalFX scaler on this device"));
	T_CHECK(Has(&s, "denoise: not tried"));
	T_CHECK(Has(&s, "hdr: not tried: this display reports no extended range"));
}

/* under each presentation the rows of its table are left untried, "set by the presentation" */
TEST(optsearch_presentation_rows_untried)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];

	DefaultInput(&in);
	in.presentation = OPT_PRES_ENHANCED;
	Play(&s, &in, trace, 10, c, 16);
	T_EQ_INT(s.stepset[OPT_RT][OPT_CV_SHADOWS] | s.stepset[OPT_RT][OPT_CV_SUN] |
		s.stepset[OPT_RT][OPT_CV_AO] | s.stepset[OPT_RT][OPT_CV_WATER], 0);
	T_EQ_INT(s.stepset[OPT_RT][OPT_CV_GUNSHADOW], 1);
	T_CHECK(Has(&s, "r_rt_ao: set by the presentation"));

	DefaultInput(&in);
	in.presentation = OPT_PRES_RETRO;
	Play(&s, &in, trace, 10, c, 16);
	T_EQ_INT(s.nsteps[OPT_RT], 0);
	T_EQ_INT(s.nsteps[OPT_UPSCALE], 0);
	T_EQ_INT(s.nsteps[OPT_DENOISE], 0);
	T_EQ_INT(c[0].set[OPT_CV_METALFX], 0);
	T_CHECK(Has(&s, "rt: not tried: set by the presentation"));

	DefaultInput(&in);
	in.presentation = OPT_PRES_RTPRIMARY;
	Play(&s, &in, trace, 10, c, 16);
	T_EQ_INT(s.stepset[OPT_RT][OPT_CV_SHADOWS] | s.stepset[OPT_RT][OPT_CV_SUN] |
		s.stepset[OPT_RT][OPT_CV_AO] | s.stepset[OPT_RT][OPT_CV_WATER], 0);
	T_EQ_INT(s.stepset[OPT_RT][OPT_CV_AO_RAYS], 0);   /* ao is off under Ray traced: its cost is not a step */
	T_EQ_INT(s.stepset[OPT_RT][OPT_CV_WATER_HITS], 1);
	T_EQ_INT(s.stepset[OPT_RT][OPT_CV_GUNSHADOW], 1);
	T_CHECK(Has(&s, "r_rt_shadows: set by the presentation"));
	T_CHECK(Has(&s, "r_rt_water: set by the presentation"));
}

/*
 * FIX449: what the search tries and says under Stock, Enhanced and Retro, and under Ray traced on a device that traces
 * no rays, where the renderer draws Stock: the pin's text is what the search gave before it read the renderer's table,
 * but for r_rt_gunshadow and the cost settings, which a candidate with every effect off no longer sets (FIX490)
 */
TEST(optsearch_other_presentations_unchanged)
{
	static const float stats[] = { 30.0f, 26.0f, 24.0f, 22.0f, 12.0f, 15.0f, 17.0f, 16.0f, 18.0f, 16.5f };
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	t_text_t t = { 0 };

	for (int i = 0; i < 7; i++)
	{
		int n;

		DefaultInput(&in);
		in.presentation = (i == 6) ? OPT_PRES_RTPRIMARY : i / 2;
		in.rt_available = (i != 6);
		in.player_metalfx = (i % 2) ? 2.0f : 0.0f;
		in.player_scale = (i % 2) ? 1.0f : 0.5f;
		if (i % 2)
		{
			in.nrank = 3;
			in.rank[0] = OPT_UPSCALE;
			in.rank[1] = OPT_RT;
			in.rank[2] = OPT_DENOISE;
		}
		t_text_printf(&t, "== presentation %d, ray tracing %d, r_metalfx %g, r_metalfx_scale %g, %d ranked\n", in.presentation,
			in.rt_available, (double)in.player_metalfx, (double)in.player_scale, in.nrank);
		n = Play(&s, &in, stats, 10, c, 16);
		for (int k = 0; k < n; k++)
		{
			for (int cv = 0; cv < OPT_NCV; cv++)
			{
				if (c[k].set[cv])
				{
					t_text_printf(&t, "%s%s=%g", cv ? " " : "", OptSearch_CvarName(cv), (double)c[k].val[cv]);
				}
			}
			t_text_printf(&t, "\n");
		}
		for (int k = 0; k < OptSearch_NumLines(&s); k++)
		{
			t_text_printf(&t, "%s\n", OptSearch_Line(&s, k));
		}
	}
	t_pin("optsearch_presentations", t.data);
	t_text_free(&t);
}

/* FIX449: Ray traced runs the temporal scaler in a smaller view, whatever r_metalfx is: upscale and denoise are tried at full size alone */
TEST(optsearch_ray_traced_scaler)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const optcand_t *r;
	const float stats[] = { 30.0f, 26.0f, 24.0f, 12.0f, 18.0f, 14.0f };
	int met = 0;

	DefaultInput(&in);
	in.presentation = OPT_PRES_RTPRIMARY;
	in.nrank = 3;
	in.rank[0] = OPT_RESOLUTION;
	in.rank[1] = OPT_UPSCALE;
	in.rank[2] = OPT_DENOISE;
	in.rounds = 16;
	T_EQ_INT(Play(&s, &in, stats, 6, c, 16), 6);
	T_EQ_FLT(c[0].val[OPT_CV_METALFX], 3.0f);
	T_EQ_FLT(c[1].val[OPT_CV_METALFX], 2.0f);
	T_EQ_FLT(c[2].val[OPT_CV_METALFX], 0.0f);
	/* 0.34, 0.75, 0.5: the scaler is the presentation's, and none is bought back there */
	for (int i = 3; i < 6; i++)
	{
		T_EQ_INT(c[i].set[OPT_CV_METALFX], 0);
		T_CHECK(c[i].val[OPT_CV_SCALE] < 1.0f);
	}
	r = OptSearch_Result(&s, &met);
	T_REQUIRE(r != NULL && met);
	T_EQ_INT(r->set[OPT_CV_METALFX], 0);
	T_CHECK(Has(&s, "r_metalfx: set by the presentation (Ray traced) where the view is drawn smaller"));
	T_CHECK(Has(&s, "upscale: set by the presentation at resolution 0.5"));
	T_CHECK(Has(&s, "denoise: set by the presentation at resolution 0.5"));
	T_CHECK(!Has(&s, "forced on"));
	T_CHECK(!Has(&s, "bought back"));

	/* resolution given up first: upscale has no step in the smaller view, and nothing cheaper is left */
	in.nrank = 2;
	in.rank[0] = OPT_UPSCALE;
	in.rank[1] = OPT_RESOLUTION;
	T_EQ_INT(Play(&s, &in, stats, 2, c, 16), 2);
	T_CHECK(!Has(&s, "upscale at its cheapest"));
	T_CHECK(!Has(&s, "looked up"));
	T_CHECK(Has(&s, "limit: every ranked setting is at its cheapest"));

	/* the player's own smaller view, not ranked: nothing left to try for either */
	in.rank[1] = OPT_DENOISE;
	in.player_scale = 0.5f;
	T_EQ_INT(Play(&s, &in, stats, 6, c, 16), 1);
	T_CHECK(Has(&s, "upscale: not tried: set by the presentation"));
	T_CHECK(Has(&s, "denoise: not tried: set by the presentation"));

	/* no temporal scaler: none runs at any size, so the view's size turns nothing either */
	in.rank[1] = OPT_RESOLUTION;
	in.metalfx_modes = 1 | 2;
	T_EQ_INT(Play(&s, &in, stats, 6, c, 16), 1);
	T_CHECK(Has(&s, "resolution: not tried: set by the presentation"));
	T_CHECK(Has(&s, "upscale: not tried: set by the presentation"));
}

/* FIX474: while Ray traced traces the models the renderer does not read r_rt_gunshadow: no step, and never set */
TEST(optsearch_ray_traced_gun_shadow)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];

	DefaultInput(&in);
	in.presentation = OPT_PRES_RTPRIMARY;
	in.nrank = 1;
	in.direct_models = 1.0f;
	T_EQ_INT(Play(&s, &in, trace, 10, c, 16), 2);   /* the water's hits, on and off */
	T_EQ_INT(c[0].set[OPT_CV_GUNSHADOW] | c[1].set[OPT_CV_GUNSHADOW], 0);
	T_CHECK(Has(&s, "r_rt_gunshadow: set by the presentation (Ray traced)"));

	in.direct_models = 0.0f;
	Play(&s, &in, trace, 10, c, 16);
	T_EQ_INT(c[0].set[OPT_CV_GUNSHADOW], 1);
	in.direct_models = 1.0f;
	in.presentation = OPT_PRES_ENHANCED;
	Play(&s, &in, trace, 10, c, 16);
	T_EQ_INT(c[0].set[OPT_CV_GUNSHADOW], 1);
}

/* FIX474: r_rt_denoiser 2 runs the denoised scaler while an effect is on, whatever r_metalfx is */
TEST(optsearch_denoiser_holds_the_scaler)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float stats[] = { 30.0f, 12.0f, 18.0f, 18.0f };
	int n;

	DefaultInput(&in);
	in.denoiser = 2.0f;
	in.player_rt[2] = 1.0f;
	in.nrank = 3;
	in.rank[0] = OPT_RESOLUTION;
	in.rank[1] = OPT_UPSCALE;
	in.rank[2] = OPT_DENOISE;
	/* the player's AO stays on: the sizes are tried, the scaler is not, and no candidate sets it */
	n = Play(&s, &in, stats, 4, c, 16);
	T_EQ_INT(n, 4);
	for (int i = 0; i < n; i++)
	{
		T_EQ_INT(c[i].set[OPT_CV_METALFX], 0);
	}
	T_CHECK(Has(&s, "upscale: not tried: set by the denoiser"));
	T_CHECK(Has(&s, "denoise: not tried: set by the denoiser"));

	/* the sun on a map with no sky is no effect: r_metalfx counts */
	in.player_rt[2] = 0.0f;
	in.player_rt[1] = 1.0f;
	in.sun_sky = 0;
	Play(&s, &in, stats, 4, c, 16);
	T_EQ_INT(c[0].set[OPT_CV_METALFX], 1);
	in.sun_sky = 1;
	Play(&s, &in, stats, 4, c, 16);
	T_EQ_INT(c[0].set[OPT_CV_METALFX], 0);

	/* rt ranked under Stock: once it has turned the last effect off, upscale stands at its cheapest, and is bought back */
	in.rank[0] = OPT_RT;
	in.nrank = 2;
	in.player_scale = 1.0f;
	{
		const float off[] = { 30.0f, 12.0f, 20.0f, 20.0f, 20.0f, 14.0f, 14.0f, 14.0f };

		n = Play(&s, &in, off, 8, c, 16);
	}
	T_EQ_INT(c[0].set[OPT_CV_METALFX], 0);
	T_EQ_INT(c[1].pos[OPT_RT], 9);
	T_EQ_FLT(c[1].val[OPT_CV_METALFX], 0.0f);
	T_EQ_FLT(c[n - 1].val[OPT_CV_METALFX], 2.0f);
	T_CHECK(Has(&s, "r_metalfx: set by the denoiser (r_rt_denoiser 2) while a ray-traced effect is on"));
	T_CHECK(Has(&s, "upscale bought back to position 0"));

	/* a result with an effect on names the denoiser, not a step */
	{
		const float on[] = { 30.0f, 12.0f, 12.0f, 12.0f, 12.0f, 12.0f };

		Play(&s, &in, on, 6, c, 16);
	}
	T_CHECK(Has(&s, "upscale: set by the denoiser (r_rt_denoiser 2)"));
	T_CHECK(!Has(&s, "upscale gave up"));
}

/* FIX474: a smaller view brings the first scaler that the device has, not one it lacks */
TEST(optsearch_smaller_view_without_the_spatial_scaler)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float stats[] = { 30.0f, 26.0f, 12.0f };

	DefaultInput(&in);
	in.nrank = 2;
	in.rank[0] = OPT_RESOLUTION;
	in.rank[1] = OPT_UPSCALE;
	in.metalfx_modes = 1 | 4;
	Play(&s, &in, stats, 3, c, 16);
	T_EQ_FLT(c[2].val[OPT_CV_SCALE], 0.34f);
	T_EQ_FLT(c[2].val[OPT_CV_METALFX], 2.0f);
	T_CHECK(Has(&s, "r_metalfx 2: forced on by resolution 0.34"));

	/* the denoised one alone: it runs with an effect on, and without one the view stays at full size */
	in.rank[1] = OPT_DENOISE;
	in.metalfx_modes = 1 | 8;
	in.player_rt[0] = 1.0f;
	Play(&s, &in, stats, 3, c, 16);
	T_EQ_FLT(c[2].val[OPT_CV_SCALE], 0.34f);
	T_EQ_FLT(c[2].val[OPT_CV_METALFX], 3.0f);
	in.player_rt[0] = 0.0f;
	Play(&s, &in, stats, 3, c, 16);
	T_EQ_INT(s.nsteps[OPT_RESOLUTION], 1);
	T_CHECK(Has(&s, "resolution: the view is drawn at full size because the device's one scaler needs a ray-traced effect"));
}

/* "no scaler" is upscale's last step only in a view of the full size, which a scale above 1 is too (FIX474) */
TEST(optsearch_no_scaler_step_by_the_players_scale)
{
	static const struct { float scale; int steps; } t[] = { { 1.0f, 3 }, { 1.5f, 3 }, { 0.5f, 2 }, { 0.0f, 2 } };
	static optsearch_t s;
	optinput_t in;

	DefaultInput(&in);
	in.nrank = 1;
	in.rank[0] = OPT_UPSCALE;
	for (int i = 0; i < 4; i++)
	{
		in.player_scale = t[i].scale;
		for (in.presentation = OPT_PRES_STOCK; in.presentation <= OPT_PRES_ENHANCED; in.presentation++)
		{
			OptSearch_Init(&s, &in);
			T_EQ_INT(s.nsteps[OPT_UPSCALE], t[i].steps);
		}
	}
	/* not a number is the default size, as the renderer reads it */
	in.presentation = OPT_PRES_STOCK;
	in.player_scale = (float)HUGE_VAL;
	OptSearch_Init(&s, &in);
	T_EQ_INT(s.nsteps[OPT_UPSCALE], 2);
}

/* FIX490: under Stock rt's last step, the weapon's shadow with no effect on, draws the picture of the step before it: it
   takes no round, and the report does not name it */
TEST(optsearch_no_round_for_a_shadow_that_is_not_drawn)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float stats[] = { 30.0f, 12.0f, 18.0f, 18.0f, 18.0f };

	DefaultInput(&in);
	in.nrank = 1;
	/* the top; every effect off; then the bisection's positions 4, 6 and 7, and 8 is looked up */
	T_EQ_INT(Play(&s, &in, stats, 5, c, 16), 5);
	T_EQ_INT(c[0].set[OPT_CV_GUNSHADOW], 1);
	T_EQ_INT(c[1].set[OPT_CV_SHADOWS], 1);
	T_EQ_INT(c[1].set[OPT_CV_GUNSHADOW], 0);
	T_CHECK(Has(&s, "equals trial 2: looked up, not timed"));
	T_CHECK(Has(&s, "result: trial 2"));
	T_CHECK(Has(&s, "r_rt_shadows 0: rt gave up step 8 of 9"));
	T_CHECK(!Has(&s, "r_rt_gunshadow"));

	/* under Enhanced the effects stay on, and the step is one */
	in.presentation = OPT_PRES_ENHANCED;
	Play(&s, &in, stats, 5, c, 16);
	T_EQ_INT(c[1].set[OPT_CV_GUNSHADOW], 1);
	T_CHECK(Has(&s, "r_rt_gunshadow 0: rt gave up step 5 of 5"));
}

/* FIX490: with no effect on there is nothing to denoise: a candidate names the scaler that r_metalfx 3 runs as, denoise
   takes no round, and it comes back with the effects */
TEST(optsearch_nothing_to_denoise)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float miss[] = { 30.0f, 28.0f, 26.0f, 24.0f };
	const float meet[] = { 30.0f, 28.0f, 12.0f, 13.0f, 14.0f };
	const float met[] = { 30.0f, 12.0f, 12.0f, 12.0f };
	int n;

	/* rt, ranked below, turns the last effect off */
	DefaultInput(&in);
	in.nrank = 2;
	in.rank[0] = OPT_DENOISE;
	in.rank[1] = OPT_RT;
	T_EQ_INT(Play(&s, &in, miss, 4, c, 16), 2);
	T_EQ_FLT(c[0].val[OPT_CV_METALFX], 3.0f);
	T_EQ_FLT(c[1].val[OPT_CV_METALFX], 2.0f);
	T_CHECK(Has(&s, "limit: every ranked setting is at its cheapest"));
	T_CHECK(!Has(&s, "denoise at its cheapest"));
	in.metalfx_modes = 1 | 2 | 8;
	Play(&s, &in, miss, 4, c, 16);
	T_EQ_FLT(c[1].val[OPT_CV_METALFX], 1.0f);

	/* resolution above both meets it: denoise is back at its top, and runs with the first effect that is bought back */
	in.metalfx_modes = 1 | 2 | 4 | 8;
	in.nrank = 3;
	in.rank[0] = OPT_RESOLUTION;
	in.rank[1] = OPT_DENOISE;
	in.rank[2] = OPT_RT;
	n = Play(&s, &in, meet, 5, c, 5);
	T_EQ_INT(n, 5);
	T_EQ_FLT(c[3].val[OPT_CV_SCALE], 0.75f);
	T_EQ_FLT(c[3].val[OPT_CV_SHADOWS], 0.0f);
	T_EQ_FLT(c[3].val[OPT_CV_METALFX], 2.0f);
	T_EQ_FLT(c[4].val[OPT_CV_SCALE], 0.75f);
	T_EQ_FLT(c[4].val[OPT_CV_SHADOWS], 1.0f);
	T_EQ_FLT(c[4].val[OPT_CV_METALFX], 3.0f);
	T_CHECK(!Has(&s, "denoise bought back"));

	/* no effect on in the whole run: denoise says so, and the smaller views have the scaler that 3 runs as */
	in.nrank = 2;
	T_EQ_INT(Play(&s, &in, miss, 4, c, 16), 2);
	T_EQ_FLT(c[0].val[OPT_CV_METALFX], 2.0f);
	T_EQ_FLT(c[1].val[OPT_CV_SCALE], 0.34f);
	T_EQ_FLT(c[1].val[OPT_CV_METALFX], 2.0f);
	T_CHECK(Has(&s, "denoise: nothing to denoise, no ray-traced effect is on: r_metalfx 3 runs as 2"));
	/* a result that meets the target does not say that rt, which is not ranked, turned an effect off */
	Play(&s, &in, met, 4, c, 16);
	T_CHECK(Has(&s, "result:"));
	T_CHECK(!Has(&s, "as rt turned the last ray-traced effect off"));
	in.rank[0] = OPT_DENOISE;
	in.rank[1] = OPT_UPSCALE;
	T_EQ_INT(Play(&s, &in, miss, 4, c, 16), 1);
	T_CHECK(Has(&s, "upscale: no step of its own while denoise holds r_metalfx 2"));

	/* with an effect on, a step of denoise that the smaller view undoes is looked up and said, as any coupled one */
	in.presentation = OPT_PRES_ENHANCED;
	in.metalfx_modes = 1 | 8;
	in.rank[1] = OPT_RESOLUTION;
	T_EQ_INT(Play(&s, &in, miss, 4, c, 16), 2);
	T_CHECK(Has(&s, "equals trial 2: looked up, not timed"));
	T_CHECK(Has(&s, "denoise at its cheapest still misses"));
}

/* FIX490: a result with every effect off says that nothing was left to denoise, not which step denoise gave up */
TEST(optsearch_result_with_nothing_to_denoise)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float stats[] = { 30.0f, 12.0f, 18.0f, 18.0f, 18.0f };

	DefaultInput(&in);
	in.nrank = 2;
	in.rank[0] = OPT_DENOISE;
	in.rank[1] = OPT_RT;
	T_EQ_INT(Play(&s, &in, stats, 5, c, 16), 5);
	T_CHECK(Has(&s, "result: trial 2, 12.0 ms meets 16.7 ms: r_rt_shadows 0, r_rt_sun 0, r_rt_ao 0, r_rt_water 0, "
		"r_metalfx 2"));
	T_CHECK(Has(&s, "denoise: nothing to denoise, as rt turned the last ray-traced effect off"));
	T_CHECK(!Has(&s, "denoise gave up"));
}

/* FIX490: a candidate that turns the AO or the water off leaves its cost settings the player's, since nothing reads them,
   and the report names none that the result leaves so */
TEST(optsearch_no_cost_setting_of_an_effect_that_is_off)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float miss[] = { 30.0f, 28.0f };
	const float stats[] = { 30.0f, 12.0f, 18.0f, 18.0f, 13.0f };
	const float ao_off[] = { 30.0f, 12.0f, 18.0f, 13.0f, 13.0f };

	/* nothing meets: the top, then every effect off */
	DefaultInput(&in);
	in.nrank = 1;
	T_EQ_INT(Play(&s, &in, miss, 2, c, 16), 2);
	for (int cv = OPT_CV_AO_RAYS; cv <= OPT_CV_WATER_HITS; cv++)
	{
		T_EQ_INT(c[0].set[cv], 1);
		T_EQ_INT(c[1].set[cv], 0);
	}
	T_CHECK(Has(&s, "(trial 2: r_rt_shadows 0, r_rt_sun 0, r_rt_ao 0, r_rt_water 0)"));

	/* the AO off and the water still on (position 5): the water's hits are the result's, the AO's settings are not */
	T_EQ_INT(Play(&s, &in, ao_off, 5, c, 16), 5);
	T_EQ_INT(c[2].pos[OPT_RT], 4);
	T_EQ_INT(c[2].set[OPT_CV_AO_RAYS], 1);
	T_EQ_FLT(c[2].val[OPT_CV_AO_SCALE], 0.33f);
	T_EQ_INT(c[4].pos[OPT_RT], 5);
	T_EQ_FLT(c[4].val[OPT_CV_AO], 0.0f);
	T_EQ_INT(c[4].set[OPT_CV_AO_RAYS], 0);
	T_EQ_INT(c[4].set[OPT_CV_AO_SCALE], 0);
	T_EQ_INT(c[4].set[OPT_CV_WATER_HITS], 1);
	T_CHECK(Has(&s, "result: trial 5, 13.0 ms meets 16.7 ms: r_rt_ao 0, r_rt_water_hits 0"));
	T_CHECK(Has(&s, "r_rt_water_hits 0: rt gave up step 1 of 9"));
	T_CHECK(Has(&s, "r_rt_ao 0: rt gave up step 5 of 9"));
	T_CHECK(!Has(&s, "rt gave up step 2 of 9"));
	T_CHECK(!Has(&s, "rt gave up step 3 of 9"));
	T_CHECK(!Has(&s, "rt gave up step 4 of 9"));

	/* the water off too: none is left */
	T_EQ_INT(Play(&s, &in, stats, 5, c, 16), 5);
	T_EQ_INT(c[4].set[OPT_CV_WATER_HITS], 0);
	T_CHECK(!Has(&s, "rt gave up step 1 of 9"));

	/* Ray traced turns the AO off and the water on: rt's one step is the water's, and it stays */
	in.presentation = OPT_PRES_RTPRIMARY;
	Play(&s, &in, miss, 2, c, 16);
	T_EQ_INT(c[1].set[OPT_CV_AO_RAYS], 0);
	T_EQ_INT(c[1].set[OPT_CV_WATER_HITS], 1);
	T_EQ_FLT(c[1].val[OPT_CV_WATER_HITS], 0.0f);

	/* Enhanced has both on throughout */
	in.presentation = OPT_PRES_ENHANCED;
	Play(&s, &in, miss, 2, c, 16);
	T_EQ_FLT(c[1].val[OPT_CV_AO_RAYS], 1.0f);
	T_EQ_FLT(c[1].val[OPT_CV_AO_SCALE], 0.33f);
	T_EQ_FLT(c[1].val[OPT_CV_WATER_HITS], 0.0f);
}

/* FIX490: on a map with too little sky the sun draws nothing: no candidate sets it, and its step takes no round */
TEST(optsearch_no_sun_on_a_map_without_sky)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float stats[] = { 30.0f, 12.0f, 18.0f, 13.0f };
	int n;

	DefaultInput(&in);
	in.nrank = 1;
	in.sun_sky = 0;
	/* the top; every effect off; position 4; 6 (the water off); 5, and the rest is looked up */
	n = Play(&s, &in, stats, 4, c, 16);
	T_EQ_INT(n, 5);
	for (int i = 0; i < n; i++)
	{
		T_EQ_INT(c[i].set[OPT_CV_SUN], 0);
	}
	T_CHECK(Has(&s, "r_rt_sun: not tried: the demo's map has too little sky"));
	T_CHECK(!Has(&s, "r_rt_sun 0"));

	/* the presentation's sun is the presentation's */
	in.presentation = OPT_PRES_ENHANCED;
	OptSearch_Init(&s, &in);
	OptSearch_Next(&s, c);
	T_CHECK(Has(&s, "r_rt_sun: set by the presentation (Enhanced)"));
	T_CHECK(!Has(&s, "r_rt_sun: not tried"));
}

/* FIX490: a player's r_metalfx that the device lacks runs as none, so no scaler is chosen */
TEST(optsearch_players_scaler_that_the_device_lacks)
{
	static const struct { int modes; float metalfx; int steps; } t[] = {
		{ 1 | 4, 1.0f, 1 }, { 1 | 4 | 8, 1.0f, 1 }, { 1 | 8, 1.0f, 1 }, { 1 | 8, 2.0f, 1 },
		{ 1 | 2, 1.0f, 4 }, { 1 | 2, 2.0f, 4 }, { 1 | 4, 2.0f, 4 }, { 1 | 4, 3.0f, 4 }, { 1 | 8, 3.0f, 4 }
	};
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float stats[] = { 30.0f, 26.0f, 24.0f };

	DefaultInput(&in);
	in.nrank = 1;
	in.rank[0] = OPT_RESOLUTION;
	in.player_rt[2] = 1.0f;
	for (int i = 0; i < (int)(sizeof(t) / sizeof(t[0])); i++)
	{
		in.metalfx_modes = t[i].modes;
		in.player_metalfx = t[i].metalfx;
		OptSearch_Init(&s, &in);
		OptSearch_Next(&s, c);
		T_EQ_INT(s.nsteps[OPT_RESOLUTION], t[i].steps);
		T_EQ_INT(Has(&s, "resolution: the view is drawn at full size because no scaler is chosen"), t[i].steps == 1);
	}

	/* r_rt_denoiser 2 brings the sizes, and with the last effect off a smaller view brings a scaler that the device has */
	in.metalfx_modes = 1 | 4 | 8;
	in.player_metalfx = 1.0f;
	in.denoiser = 2.0f;
	in.nrank = 2;
	in.rank[1] = OPT_RT;
	Play(&s, &in, stats, 3, c, 16);
	T_EQ_FLT(c[2].val[OPT_CV_SCALE], 0.34f);
	T_EQ_INT(c[2].set[OPT_CV_METALFX], 1);
	T_EQ_FLT(c[2].val[OPT_CV_METALFX], 2.0f);
}

/* a candidate whose coupled values equal an earlier one is looked up, not timed */
TEST(optsearch_coupled_lookup)
{
	static optsearch_t s;
	optinput_t in;
	optcand_t c[16];
	const float stats[] = { 30.0f, 25.0f, 10.0f, 12.0f, 20.0f };
	int n;

	DefaultInput(&in);
	in.nrank = 2;
	in.rank[0] = OPT_RESOLUTION;
	in.rank[1] = OPT_UPSCALE;
	in.target_ms = 15.0f;
	n = Play(&s, &in, stats, 5, c, 16);
	/* 1 first (1, 2); 2 upscale 0 (1, 0); 3 resolution 0.34 (0.34, forced 1); 4 bisect 0.75 (0.75, 1);
	   buy back upscale to 1: (0.75, 1) again, looked up; then to 2: (0.75, 2), timed */
	T_EQ_INT(n, 5);
	T_EQ_FLT(c[2].val[OPT_CV_METALFX], 1.0f);
	T_EQ_FLT(c[3].val[OPT_CV_SCALE], 0.75f);
	T_EQ_FLT(c[4].val[OPT_CV_SCALE], 0.75f);
	T_EQ_FLT(c[4].val[OPT_CV_METALFX], 2.0f);
	T_CHECK(Has(&s, "looked up"));
	for (int i = 0; i < n; i++)
	{
		for (int j = 0; j < i; j++)
		{
			T_CHECK(memcmp(c[i].val, c[j].val, sizeof(c[i].val)) != 0);
		}
	}
}

/* TASK205: starting candidates by device class; a test-only table, no shipped row, read by no run until #1361 */
static const optstart_t test_table[] = {
	{ "apple7", { [OPT_RT] = 2, [OPT_RESOLUTION] = 1 } },
	{ "apple9", { [OPT_RT] = 1 } },
};

TEST(optsearch_start_lookup_by_class)
{
	const optstart_t *e = OptSearch_StartFor("apple7", test_table, 2);

	T_CHECK(e != NULL);
	T_EQ_INT(e->pos[OPT_RT], 2);
	T_EQ_INT(e->pos[OPT_RESOLUTION], 1);
	e = OptSearch_StartFor("apple9", test_table, 2);
	T_CHECK(e != NULL);
	T_EQ_INT(e->pos[OPT_RT], 1);
	T_EQ_INT(e->pos[OPT_RESOLUTION], 0);
}

TEST(optsearch_start_no_entry)
{
	int n = -1;

	/* an unknown class, an empty table, no class and the shipped table (no rows) give no entry */
	T_CHECK(OptSearch_StartFor("apple1", test_table, 2) == NULL);
	T_CHECK(OptSearch_StartFor("apple7", NULL, 0) == NULL);
	T_CHECK(OptSearch_StartFor(NULL, test_table, 2) == NULL);
	(void)OptSearch_StartTable(&n);
	T_EQ_INT(n, 0);
	T_CHECK(OptSearch_StartFor("apple7", OptSearch_StartTable(&n), n) == NULL);
}

TEST(optsearch_start_deterministic)
{
	T_CHECK(OptSearch_StartFor("apple7", test_table, 2) == OptSearch_StartFor("apple7", test_table, 2));
	T_CHECK(OptSearch_StartFor("apple7", test_table, 2) == &test_table[0]);
}

TEST(optsearch_start_class_key)
{
	optinput_t in;
	char cls[32];

	DefaultInput(&in);   /* rt_available 1, metalfx_modes 15 */
	OptSearch_StartClass(&in, cls, sizeof(cls));
	T_EQ_STR(cls, "rt1-fx15");
	in.rt_available = 0;
	in.metalfx_modes = 1;
	OptSearch_StartClass(&in, cls, sizeof(cls));
	T_EQ_STR(cls, "rt0-fx1");
	in.rt_available = 2;
	OptSearch_StartClass(&in, cls, sizeof(cls));
	T_EQ_STR(cls, "rt1-fx1");
}

/* a run is deterministic and starts at the top with the shipped table */
TEST(optsearch_no_entry_starts_as_today)
{
	static optsearch_t a, b;
	optinput_t in;
	optcand_t ca[16], cb[16];
	int na, nb;

	DefaultInput(&in);
	na = Play(&a, &in, trace, 10, ca, 16);
	nb = Play(&b, &in, trace, 10, cb, 16);
	T_EQ_INT(na, nb);
	T_EQ_MEM(ca, cb, sizeof(ca[0]) * (size_t)na);
	T_EQ_INT(ca[0].pos[OPT_RT], 0);
}

TEST(optsearch_parse_inputs)
{
	int rank[OPT_NPRI], n = 0, stat = 0;
	char err[256];
	float ms = 0;

	T_EQ_INT(OptSearch_ParseRank("rt resolution hdr upscale denoise presentation", rank, &n, err, sizeof(err)), 1);
	T_EQ_INT(n, 6);
	T_EQ_INT(rank[0], OPT_RT);
	T_EQ_INT(rank[5], OPT_PRESENTATION);
	T_EQ_INT(OptSearch_ParseRank("  hdr   rt ", rank, &n, err, sizeof(err)), 1);
	T_EQ_INT(n, 2);
	T_EQ_INT(OptSearch_ParseRank("rt rt", rank, &n, err, sizeof(err)), 0);
	T_CHECK(strstr(err, "twice") != NULL);
	T_EQ_INT(OptSearch_ParseRank("rt speed", rank, &n, err, sizeof(err)), 0);
	T_CHECK(strstr(err, "resolution rt hdr upscale denoise presentation") != NULL);
	T_EQ_INT(OptSearch_ParseRank("rt rt rt rt rt rt rt rt", rank, &n, err, sizeof(err)), 0);

	T_EQ_INT(OptSearch_ParseTarget("60", &ms), 1);
	T_EQ_FLT(ms, 1000.0f / 60.0f);
	T_EQ_INT(OptSearch_ParseTarget("12ms", &ms), 1);
	T_EQ_FLT(ms, 12.0f);
	T_EQ_INT(OptSearch_ParseTarget("0", &ms), 0);
	T_EQ_INT(OptSearch_ParseTarget("fast", &ms), 0);
	T_EQ_INT(OptSearch_ParseTarget("12 ms", &ms), 0);
	T_EQ_INT(OptSearch_ParseTarget("-5", &ms), 0);
	/* a rate below 1 would give a frame time past any trial's (N2) */
	T_EQ_INT(OptSearch_ParseTarget("1e-300", &ms), 0);
	T_EQ_INT(OptSearch_ParseTarget("0.5", &ms), 0);
	T_EQ_INT(OptSearch_ParseTarget("1", &ms), 1);
	T_EQ_FLT(ms, 1000.0f);

	T_EQ_INT(OptSearch_ParseStat("p95", &stat), 1);
	T_EQ_INT(stat, 95);
	T_EQ_INT(OptSearch_ParseStat("mean", &stat), 1);
	T_EQ_INT(stat, OPT_STAT_MEAN);
	T_EQ_INT(OptSearch_ParseStat("p100", &stat), 0);
	T_EQ_INT(OptSearch_ParseStat("p49", &stat), 0);
	T_EQ_INT(OptSearch_ParseStat("p9x", &stat), 0);

	/* FIX254: r_metalfx goes through the shared reader, so +inf, -inf and
	   NaN are off, as in ref_metal and the video menu */
	{
		const float inf = (float)HUGE_VAL;

		T_EQ_FLT(OptSearch_PlayerScaler(inf), 0.0f);
		T_EQ_FLT(OptSearch_PlayerScaler(-inf), 0.0f);
		T_EQ_FLT(OptSearch_PlayerScaler(nanf("")), 0.0f);
		T_EQ_FLT(OptSearch_PlayerScaler(0.0f), 0.0f);
		T_EQ_FLT(OptSearch_PlayerScaler(1.0f), 1.0f);
		T_EQ_FLT(OptSearch_PlayerScaler(3.0f), 3.0f);
		T_EQ_FLT(OptSearch_PlayerScaler(7.0f), 3.0f);
	}
}

/* FIX389: the one rule that a measurement meets the target, which the search, the result screen and the report all call */
TEST(optsearch_meets_boundary)
{
	T_CHECK(OptSearch_Meets(16.67f, 16.67f));
	T_CHECK(OptSearch_Meets(10.0f, 16.67f));
	T_CHECK(!OptSearch_Meets(16.68f, 16.67f));
	T_CHECK(!OptSearch_Meets(10.01f, 10.0f));
}
