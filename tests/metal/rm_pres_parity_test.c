/*
 * TASK237: the presentation overlay as the menu shows it against the
 * overlay the renderer runs, linked into one host binary by
 * tests/check-ref-metal.sh: src/client/menu/vidrules.c
 * (VidRules_RTOverridden, VidRules_RTEffective, VIDPRES_*) and
 * src/client/refresh/metal/rm_rtgate.c (rm_pres_decide, rm_pres_value,
 * rm_effect_overlaid, RM_PRES_*).
 *
 * For every r_presentation value (the modes, fractions, values that are
 * no mode, not finite ones), every ray-tracing path of the gate (the menu
 * sees only whether there is one, r_rt_available), every control of the
 * ray-tracing screen and every user value, the menu's "decided by the
 * presentation" is the renderer's (rm_effect_overlaid of the mode it runs
 * for the request on that device) and the menu's effective value is the
 * renderer's (rm_pres_value, not 0). The two enums agree: each VIDPRES_
 * value is its RM_PRES_ value, and VIDPRES_COUNT is the number of modes the
 * renderer names. Off ref_metal the menu decides nothing.
 *
 * TASK241: the same for the rules that grey the rest of the screens. For
 * every presentation value and path, every row of the tuning screen
 * (VidRules_TuneDecided, and VidRules_TuneOverridden on a device without
 * ray tracing), every row of the ray-tracing screen at every value of its
 * switch (VidRules_RTRow's "set by the presentation"), and the status
 * text's row list (VidRules_RTStatus), the menu decides what the
 * renderer's table does as the renderer runs it: rm_effect_overlaid for a
 * row's own cvar, rm_pres_value for a switch the mode reads off, rm_pres_fx
 * for the scaler and its scale. The "decided" line lets the check see a
 * table edit both sides read change what the menu greys.
 *
 * The test includes its headers as "header/..." found through -I, so the
 * check can build a scratch copy of it (the enum mutants).
 */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "header/rm_rtgate.h"
#include "header/vidrules.h"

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
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__); \
			printf("\n"); \
		} \
	} while (0)

/* TASK241: whether the renderer reads the switch cvar off under mode whatever the user's value: the mode decides it, at 0 */
static int
renderer_reads_off(int mode, const char *cvar)
{
	return rm_effect_overlaid(mode, "", cvar) && (rm_pres_value(mode, cvar, 1.0f) == 0.0f);
}

/*
 * TASK241: whether the renderer's scaler (rm_pres_fx) is the mode's on every GPU (temporal scaler or not), with or
 * without a development view and at the output's size or below it: the same for every user value; in *off whether
 * it is 0 at each, so r_metalfx_scale sizes nothing
 */
static int
renderer_scaler(int mode, int *off)
{
	const float users[] = { 0.0f, 1.0f, 2.0f, 3.0f };
	int decided = 1;

	*off = 1;
	for (int t = 0; t < 2; t++)
	{
		for (int s = 0; s < 2; s++)
		{
			for (int b = 0; b < 2; b++)
			{
				const float v = rm_pres_fx(mode, users[0], t, s, b);

				for (size_t u = 1; u < sizeof(users) / sizeof(users[0]); u++)
				{
					decided = decided && (rm_pres_fx(mode, users[u], t, s, b) == v);
				}
				*off = *off && (v == 0.0f);
			}
		}
	}
	*off = *off && decided;
	return decided;
}

/*
 * TASK241: whether the renderer runs tuning row c as the mode's, whatever the user sets: its cvar is one the mode
 * decides (rm_effect_overlaid); it tunes a switch the mode reads off; it is the accumulation (RT7), which acts on
 * the four effect switches, and the mode reads all four off; it is the scaler, decided by rm_pres_fx everywhere; it
 * is the scaler's scale, and rm_pres_fx reads the scaler 0 everywhere
 */
static int
renderer_tune(int mode, const vidrt_control_t *c)
{
	const vidrt_control_t *e = VidRules_RTControl(c->effect);
	int off, d;

	if (!strcmp(c->cvar, "r_metalfx"))
	{
		return renderer_scaler(mode, &off);
	}
	if (!strcmp(c->cvar, "r_metalfx_scale"))
	{
		d = renderer_scaler(mode, &off);
		return d && off;
	}
	if (c->effect == VIDTUNE_EFFECT_ACCUM)
	{
		d = 1;
		for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
		{
			d = d && renderer_reads_off(mode, VidRules_RTControl(k)->cvar);
		}
		return d;
	}
	return rm_effect_overlaid(mode, "", c->cvar) || (e && renderer_reads_off(mode, e->cvar));
}

/* TASK241: whether the renderer runs row i of the ray-tracing screen as the mode's: a switch it decides, a slider of a switch it reads off */
static int
renderer_rtrow(int mode, int i)
{
	const vidrt_control_t *c = VidRules_RTControl(i);
	const vidrt_control_t *e = VidRules_RTControl(c->effect);

	return rm_effect_overlaid(mode, "", c->cvar) || (e && renderer_reads_off(mode, e->cvar));
}

/* TASK241: the status text of the switches the renderer's mode decides, off and on, and whether it reads the scaler 0 */
static void
renderer_status(int mode, char *buf, size_t len)
{
	unsigned off = 0, on = 0;
	int scaler_off;

	for (int i = 0; i < VidRules_RTNum(); i++)
	{
		const vidrt_control_t *c = VidRules_RTControl(i);

		if ((c->effect < 0) && rm_effect_overlaid(mode, "", c->cvar))
		{
			if (rm_pres_value(mode, c->cvar, 1.0f) != 0.0f)
			{
				on |= 1u << i;
			}
			else
			{
				off |= 1u << i;
			}
		}
	}
	renderer_scaler(mode, &scaler_off);
	VidRules_RTStatusFormat(mode, off, on, scaler_off, buf, len);
}

int
main(void)
{
	const float pres[] = { 0.0f, 1.0f, 2.0f, 3.0f, 0.5f, 1.5f, 2.9f, 3.5f, 3.999f, -0.5f, -1.0f, 4.0f, 7.0f,
		1e9f, NAN, INFINITY, -INFINITY };
	const int paths[] = { RM_RTG_NONE, RM_RTG_COMPUTE, RM_RTG_RENDER };
	const float users[] = { 0.0f, 1.0f, 0.5f, 2.0f, -1.0f, NAN, INFINITY, -INFINITY };
	const char *const others[] = { "gl1", "gl3", "soft", "", NULL };
	int decided = 0, tune_decided = 0, rows_decided = 0;

	/* the enums: the same value for each mode, and as many modes */
	CHECK(VIDPRES_STOCK == RM_PRES_STOCK, "VIDPRES_STOCK %d, RM_PRES_STOCK %d", VIDPRES_STOCK, RM_PRES_STOCK);
	CHECK(VIDPRES_ENHANCED == RM_PRES_ENHANCED, "VIDPRES_ENHANCED %d, RM_PRES_ENHANCED %d", VIDPRES_ENHANCED,
		RM_PRES_ENHANCED);
	CHECK(VIDPRES_RETRO == RM_PRES_RETRO, "VIDPRES_RETRO %d, RM_PRES_RETRO %d", VIDPRES_RETRO, RM_PRES_RETRO);
	CHECK(VIDPRES_RTPRIMARY == RM_PRES_RTPRIMARY, "VIDPRES_RTPRIMARY %d, RM_PRES_RTPRIMARY %d", VIDPRES_RTPRIMARY,
		RM_PRES_RTPRIMARY);
	for (int m = 0; m < VIDPRES_COUNT; m++)
	{
		CHECK(rm_pres_name(m)[0] != '\0', "mode %d of the menu's %d has no name in the renderer", m, VIDPRES_COUNT);
	}
	CHECK(rm_pres_name(VIDPRES_COUNT)[0] == '\0', "the renderer names a mode %d past the menu's %d", VIDPRES_COUNT,
		VIDPRES_COUNT);

	for (size_t p = 0; p < sizeof(pres) / sizeof(pres[0]); p++)
	{
		for (size_t g = 0; g < sizeof(paths) / sizeof(paths[0]); g++)
		{
			const int mode = rm_pres_decide(pres[p], paths[g], NULL);
			const int available = paths[g] != RM_RTG_NONE;

			for (int i = 0; i < VidRules_RTNum(); i++)
			{
				const char *cvar = VidRules_RTControl(i)->cvar;
				const int mo = VidRules_RTOverridden(i, "metal", available, pres[p]);
				const int ro = rm_effect_overlaid(mode, "", cvar);

				CHECK(mo == ro, "r_presentation %g, path %d (mode %d), %s: the menu says %s, the renderer %s",
					pres[p], paths[g], mode, cvar, mo ? "decided" : "the user's",
					ro ? "decided" : "the user's");
				decided += ro;

				for (size_t u = 0; u < sizeof(users) / sizeof(users[0]); u++)
				{
					const int me = VidRules_RTEffective(i, "metal", available, pres[p], users[u]);
					/* the four effect switches reach the renderer through rm_rt_wanted, where a value that is not
					   finite is off (FIX247); the gun shadow is read raw, RM_Effect(r_rt_gunshadow) != 0 in
					   rm_rtscene.c, where it is on (round 2) */
					const float rv = rm_pres_value(mode, cvar, users[u]);
					const int re = (i < VIDTUNE_ACCUM_ROWS) ? (isfinite(rv) && (rv != 0.0f)) : (rv != 0.0f);

					CHECK(me == re, "r_presentation %g, path %d (mode %d), %s %g: the menu runs %d, the renderer %d",
						pres[p], paths[g], mode, cvar, users[u], me, re);
				}
			}

			/*
			 * TASK241: the tuning screen's rows, the ray-tracing screen's sliders and switches, and the status text's
			 * row list, each against the renderer's table as it runs; TuneOverridden is the rule on a device
			 * without ray tracing (the modes that run on every device)
			 */
			for (int i = 0; i < VidRules_TuneNum(); i++)
			{
				const vidrt_control_t *c = VidRules_TuneControl(i);
				const int md = VidRules_TuneDecided(i, "metal", available, pres[p]);
				const int rd = renderer_tune(mode, c);
				const int mo = VidRules_TuneOverridden(i, "metal", pres[p]);
				const int ro = renderer_tune(rm_pres_decide(pres[p], RM_RTG_NONE, NULL), c);

				CHECK(md == rd, "r_presentation %g, path %d (mode %d), tuning row %s (%s): the menu says %s, the renderer %s",
					pres[p], paths[g], mode, c->cvar, c->label, md ? "decided" : "the user's", rd ? "decided" : "the user's");
				CHECK(mo == ro, "r_presentation %g, tuning row %s (%s) on every device: the menu says %s, the renderer %s",
					pres[p], c->cvar, c->label, mo ? "decided" : "the user's", ro ? "decided" : "the user's");
				tune_decided += rd;
			}
			for (int i = 0; i < VidRules_RTNum(); i++)
			{
				for (size_t u = 0; u < sizeof(users) / sizeof(users[0]); u++)
				{
					const vidrule_t row = VidRules_RTRow(i, "metal", available, pres[p], users[u]);
					const int mr = !row.enabled && !strcmp(row.text, "set by the presentation");
					const int rr = available && renderer_rtrow(mode, i);

					CHECK(mr == rr, "r_presentation %g, path %d (mode %d), row %s, its switch %g: the menu says %s (%s), "
						"the renderer %s", pres[p], paths[g], mode, VidRules_RTControl(i)->cvar, users[u],
						mr ? "decided" : "not decided", row.text, rr ? "decided" : "the user's");
					rows_decided += rr;
				}
			}
			{
				char want[256];
				const char *got = VidRules_RTStatus("metal", available, pres[p]);

				renderer_status(mode, want, sizeof(want));
				CHECK(!strcmp(got, want), "r_presentation %g, path %d (mode %d): the status says \"%s\", the renderer's "
					"table \"%s\"", pres[p], paths[g], mode, got, want);
			}

			/* off ref_metal no presentation runs: the menu decides nothing and shows the user's values */
			for (size_t r = 0; r < sizeof(others) / sizeof(others[0]); r++)
			{
				char stock[256];

				VidRules_RTStatusFormat(RM_PRES_STOCK, 0, 0, 0, stock, sizeof(stock));
				CHECK(!strcmp(VidRules_RTStatus(others[r], available, pres[p]), stock),
					"renderer %s, r_presentation %g: the status names a mode's rows", others[r] ? others[r] : "(none)",
					pres[p]);
				for (int i = 0; i < VidRules_TuneNum(); i++)
				{
					CHECK(!VidRules_TuneDecided(i, others[r], available, pres[p]) &&
						!VidRules_TuneOverridden(i, others[r], pres[p]),
						"renderer %s, r_presentation %g: tuning row %s decided", others[r] ? others[r] : "(none)",
						pres[p], VidRules_TuneControl(i)->cvar);
				}
				for (int i = 0; i < VidRules_RTNum(); i++)
				{
					CHECK(!VidRules_RTOverridden(i, others[r], available, pres[p]) &&
						VidRules_RTEffective(i, others[r], available, pres[p], 1.0f) &&
						!VidRules_RTEffective(i, others[r], available, pres[p], 0.0f),
						"renderer %s, r_presentation %g: %s decided", others[r] ? others[r] : "(none)", pres[p],
						VidRules_RTControl(i)->cvar);
				}
			}
		}
	}

	/* the walk reached a decided switch, so a check that compares nothing cannot pass */
	CHECK(decided > 0, "no control is decided under any mode");
	CHECK(tune_decided > 0, "no tuning row is decided under any mode");
	CHECK(rows_decided > 0, "no row of the ray-tracing screen is decided under any mode");

	/* tests/check-ref-metal.sh compares this line between the tree and a table mutant both sides read */
	printf("rm_pres_parity_test: decided %d switches, %d tuning rows, %d ray-tracing rows\n", decided, tune_decided,
		rows_decided);
	printf("rm_pres_parity_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
