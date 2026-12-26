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
 * TASK241: the same for the rules that grey the other rows. Every row of
 * the tuning screen (VidRules_TuneOverridden) and of the ray-tracing
 * screen, sliders included (VidRules_RTRow), is the presentation's where
 * the renderer runs it so, and the status text (VidRules_RTStatus) names
 * the switches and the scaler that the renderer reads off and on.
 * tests/check-ref-metal.sh also builds the test with other rows in both
 * files' table: the menu has to follow them with no rule of its own.
 *
 * TASK385: a graphics preset writes the ray-traced effects as switches
 * under Stock, where it wrote r_presentation 1 before. Every cvar that one
 * of the two modes decides, every row of the menu's screens and the
 * scaler's request read the same under both, so the two run the same work
 * and draw the same picture. The build with other rows in the table, where
 * Enhanced decides the scaler too, which a preset writes itself, is told so
 * by an argument and leaves this out.
 *
 * The test includes its headers as "header/..." found through -I, so the
 * check can build a scratch copy of it (the enum mutants).
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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

/* TASK241: whether mode reads the switch cvar off, whatever the user's value */
static int
reads_off(int mode, const char *cvar)
{
	return rm_effect_overlaid(mode, "", cvar) && (rm_pres_value(mode, cvar, 1.0f) == 0.0f);
}

/*
 * TASK241: whether mode's scaler (rm_pres_fx) is never the user's, on any GPU, with a view asked or not, at any size;
 * with off, whether it is also always 0
 */
static int
scaler_decided(int mode, int off)
{
	for (int k = 0; k < 8; k++)
	{
		const float v = rm_pres_fx(mode, 0.0f, k & 1, (k >> 1) & 1, k >> 2);

		if ((off && (v != 0.0f)) || (rm_pres_fx(mode, 1.0f, k & 1, (k >> 1) & 1, k >> 2) != v))
		{
			return 0;
		}
	}
	return 1;
}

/*
 * TASK241: whether nothing the user sets on row c counts under mode: the mode decides its cvar (the scaler's by
 * rm_pres_fx), or reads off what the row acts on: its switch, the accumulation's four, the scale's scaler
 */
static int
renderer_decides(int mode, const vidrt_control_t *c)
{
	int off = 1;

	if (!strcmp(c->cvar, "r_metalfx"))
	{
		return scaler_decided(mode, 0);
	}
	if (rm_effect_overlaid(mode, "", c->cvar) || (!strcmp(c->cvar, "r_metalfx_scale") && scaler_decided(mode, 1)))
	{
		return 1;
	}
	if (c->effect == VIDTUNE_EFFECT_ACCUM)
	{
		for (int k = 0; k < VIDTUNE_ACCUM_ROWS; k++)
		{
			off = off && reads_off(mode, VidRules_RTControl(k)->cvar);
		}
		return off;
	}
	return (c->effect >= 0) && reads_off(mode, VidRules_RTControl(c->effect)->cvar);
}

/*
 * TASK241: the status text s, "<mode> reads <names> as off, <names> on", against what the renderer reads; "the
 * effects" are all the switches. One of more than 40 letters is made shorter (TASK384), and what it still says holds:
 * "<mode>: <names> on, the rest off", or "<mode>: <names> off", which says nothing of what is on, or "<mode> turns some
 * of these off", which names none
 */
static void
check_status(int mode, const char *s)
{
	static const char *const names[] = { "shadows", "sun", "AO", "the water", "the gun shadow" };
	const int rest = strstr(s, " on, the rest off") != NULL, some = strstr(s, " turns some of these off") != NULL;
	const int brief = strstr(s, ": ") && !rest;
	const char *end = strstr(s, brief ? " off" : " as off");
	const int fx = scaler_decided(mode, 1);
	char off[256];
	int noff = 0, non = 0;

	snprintf(off, sizeof(off), "%.*s", end ? (int)(end - s) : 0, s);
	for (int i = 0; i < VidRules_RTNum(); i++)
	{
		const char *cvar = VidRules_RTControl(i)->cvar;
		const int ro = reads_off(mode, cvar), rn = rm_effect_overlaid(mode, "", cvar) && !ro;

		if (i >= (int)(sizeof(names) / sizeof(names[0])))
		{
			CHECK(VidRules_RTControl(i)->effect >= 0, "the switch %s has no name here", cvar);
			continue;
		}
		noff += ro;
		non += rn;
		if (some)
		{
			continue;
		}
		if (rest)
		{
			CHECK((strstr(s, names[i]) != NULL) == rn && ro == !rn, "mode %d, %s: the renderer reads it %s, the status says "
				"\"%s\"", mode, cvar, ro ? "off" : rn ? "on" : "as the user set it", s);
			continue;
		}
		CHECK((strstr(off, names[i]) || strstr(off, "the effects")) == ro, "mode %d, %s: the renderer %s, the status says "
			"\"%s\"", mode, cvar, ro ? "reads it off" : "does not read it off", s);
		/* a mode that reads none off says that it overrides the switches, and names none */
		CHECK(!end || ((strstr(end, names[i]) != NULL) == (rn && !brief)), "mode %d, %s: the renderer %s, the status says \"%s\"",
			mode, cvar, rn ? "reads it on" : "does not read it on", s);
	}
	CHECK(strlen(s) <= VIDRULE_MAXTEXT, "mode %d: %d letters: \"%s\"", mode, (int)strlen(s), s);
	CHECK(rest || some || (strstr(off, "the scaler") != NULL) == fx, "mode %d, the scaler: the renderer %s, the status says \"%s\"", mode,
		fx ? "reads it off" : "does not read it off", s);
	CHECK((end || rest || some) == (noff || fx), "mode %d reads %d switches off, the status says \"%s\"", mode, noff, s);
	CHECK((strstr(s, " decides; your values are shown") != NULL) == (non && !noff && !fx), "mode %d reads %d switches on and %d "
		"off, the status says \"%s\"", mode, non, noff, s);
	CHECK(!strncasecmp(s, rm_pres_name(mode), strlen(rm_pres_name(mode))) == (noff || non || fx), "mode %d (%s): the "
		"status says \"%s\"", mode, rm_pres_name(mode), s);
}

/* TASK385: whether the renderer reads cvar the same with what look l of a preset writes, w (NULL: the user's stays), as it
   did under the presentation Enhanced with every value a user can have there */
static void
check_effects(int l, const char *cvar, const char *w)
{
	const float users[] = { 0.0f, 1.0f, 0.5f, 2.0f, 16.0f };

	for (size_t u = 0; u < sizeof(users) / sizeof(users[0]); u++)
	{
		/* a cvar that the presets wrote before too has their value in both */
		const float was = rm_pres_value(RM_PRES_ENHANCED, cvar, w && !rm_effect_overlaid(RM_PRES_ENHANCED, "", cvar) ?
			(float)atof(w) : users[u]);
		const float is = rm_pres_value(RM_PRES_STOCK, cvar, w ? (float)atof(w) : users[u]);

		CHECK(was == is, "look %d, %s with the user's %g: %g under Enhanced, %g with the preset's switches", l, cvar,
			users[u], was, is);
	}
}

static void
check_presets(void)
{
	int looks = 0, switches = 0;

	for (int l = 0; VidRules_GfxLook(l); l++)
	{
		if (atoi(VidRules_GfxLook(l)->presentation) != RM_PRES_ENHANCED)
		{
			continue;
		}
		looks++;
		for (int i = 0; i < VidRules_GfxNum(); i++)
		{
			const char *cvar = VidRules_GfxRow(i)->cvar, *v = VidRules_GfxValue(l, i, VIDMFX_ALL, 0);

			if (!strcmp(cvar, "r_presentation"))
			{
				CHECK(v && atoi(v) == RM_PRES_STOCK, "look %d writes r_presentation %s", l, v ? v : "(none)");
				continue;
			}
			check_effects(l, cvar, v);
			switches += rm_effect_overlaid(RM_PRES_ENHANCED, "", cvar);
		}
		for (int i = 0; i < VidRules_RTNum() + VidRules_TuneNum(); i++)
		{
			const char *cvar = (i < VidRules_RTNum()) ? VidRules_RTControl(i)->cvar :
				VidRules_TuneControl(i - VidRules_RTNum())->cvar;
			const char *w = NULL;

			for (int k = 0; k < VidRules_GfxNum(); k++)
			{
				w = strcmp(cvar, VidRules_GfxRow(k)->cvar) ? w : VidRules_GfxValue(l, k, VIDMFX_ALL, 0);
			}
			check_effects(l, cvar, w);
		}
		for (int k = 0; k < 8 * 4; k++)
		{
			const float fx = (float)(k / 8);

			CHECK(rm_pres_fx(RM_PRES_ENHANCED, fx, k & 1, (k >> 1) & 1, (k >> 2) & 1) ==
				rm_pres_fx(RM_PRES_STOCK, fx, k & 1, (k >> 1) & 1, (k >> 2) & 1), "r_metalfx %g is read otherwise", fx);
		}
	}
	CHECK(looks > 0 && switches == 4 * looks, "%d looks with effects, %d switches", looks, switches);
}

int
main(int argc, char **argv)
{
	const float pres[] = { 0.0f, 1.0f, 2.0f, 3.0f, 0.5f, 1.5f, 2.9f, 3.5f, 3.999f, -0.5f, -1.0f, 4.0f, 7.0f,
		1e9f, NAN, INFINITY, -INFINITY };
	const int paths[] = { RM_RTG_NONE, RM_RTG_COMPUTE, RM_RTG_RENDER };
	const float users[] = { 0.0f, 1.0f, 0.5f, 2.0f, -1.0f, NAN, INFINITY, -INFINITY };
	const char *const others[] = { "gl1", "soft", "mylib", "", NULL };
	int decided = 0, rows = 0;

	(void)argv;
	if (argc < 2)
	{
		check_presets();
	}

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

			/* TASK241: the tuning screen's rows, the ray-tracing screen's with its sliders, and the status text */
			for (int i = 0; i < VidRules_TuneNum(); i++)
			{
				const vidrt_control_t *c = VidRules_TuneControl(i);
				const int mt = VidRules_TuneOverridden(i, "metal", available, pres[p]);
				const int rt = renderer_decides(mode, c);

				CHECK(mt == rt, "r_presentation %g, path %d (mode %d), tuning row %s: the menu says %s, the renderer %s",
					pres[p], paths[g], mode, c->cvar, mt ? "decided" : "the user's", rt ? "decided" : "the user's");
				rows += rt;
			}
			for (int i = 0; i < VidRules_RTNum(); i++)
			{
				/* without ray tracing every row is greyed for that */
				const int rr = available && renderer_decides(mode, VidRules_RTControl(i));

				for (size_t u = 0; u < sizeof(users) / sizeof(users[0]); u++)
				{
					const vidrule_t row = VidRules_RTRow(i, "metal", available, pres[p], users[u]);

					CHECK((!row.enabled && !strcmp(row.text, "set by the presentation")) == rr,
						"r_presentation %g, path %d (mode %d), %s, its switch %g: the menu says %d \"%s\", the renderer %s",
						pres[p], paths[g], mode, VidRules_RTControl(i)->cvar, users[u], row.enabled, row.text,
						rr ? "decided" : "the user's");
				}
			}
			check_status(mode, VidRules_RTStatus("metal", available, pres[p]));

			/* off ref_metal no presentation runs: the menu decides nothing and shows the user's values */
			for (size_t r = 0; r < sizeof(others) / sizeof(others[0]); r++)
			{
				check_status(RM_PRES_STOCK, VidRules_RTStatus(others[r], available, pres[p]));
				for (int i = 0; i < VidRules_TuneNum(); i++)
				{
					CHECK(!VidRules_TuneOverridden(i, others[r], available, pres[p]), "renderer %s, r_presentation %g: %s "
						"decided", others[r] ? others[r] : "(none)", pres[p], VidRules_TuneControl(i)->cvar);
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
	CHECK(rows > 0, "no tuning row is decided under any mode");

	printf("rm_pres_parity_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
