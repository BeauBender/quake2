/*
 * The host test of ref_metal's hardware gate for ray tracing (RT8,
 * TASK60): rm_rtgate.c, the pure part (header/rm_rtgate.h). Built and run
 * by tests/check-ref-metal.sh with the system compiler, ASAN and UBSAN
 * where they exist; no Metal, no SDL, no game data.
 *
 * With no argument it runs the cases: the path of every device class and
 * of each edge, the report lines, the table, and the per-frame step over a
 * sequence of calls, one assertion a case. With --names it checks the
 * cvar table against the names given, each "name=default" as a
 * Cvar_Get("r_rt_ of src/client/refresh/metal creates it: a name without
 * a row (unclassified), a row without a name (stale), and an effect
 * switch whose default is not "0" each fail.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rmb.h"
#include "../../src/client/refresh/metal/header/rm_rtgate.h"
#include "../../src/client/refresh/metal/common/mtl_retro_math.h"

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* the families of apple1 to apple n */
#define UPTO(n) ((1u << (n)) - 1u)

static int
is(rm_rtg_t g, int path, int why, int family)
{
	return (g.path == path) && (g.why == why) && (g.family == family);
}

/* the device classes, and every edge with the path it takes */
static void
test_decide(void)
{
	/* this VM: apple1 to apple5, no ray tracing (the plan anchor's probe) */
	CHECK(is(rm_rtg_decide(UPTO(5), 0, 0), RM_RTG_NONE, RM_RTG_WHY_NORT, 5));
	/* M1 (apple7) and M2 (apple8): the compute path */
	CHECK(is(rm_rtg_decide(UPTO(7), 1, 0), RM_RTG_COMPUTE, RM_RTG_WHY_OK, 7));
	CHECK(is(rm_rtg_decide(UPTO(8), 1, 0), RM_RTG_COMPUTE, RM_RTG_WHY_OK, 8));
	/* M3 and later (apple9 with both): render-stage */
	CHECK(is(rm_rtg_decide(UPTO(9), 1, 1), RM_RTG_RENDER, RM_RTG_WHY_OK, 9));

	/* edge: apple5 with ray tracing reported: none, the family is below apple6 */
	CHECK(is(rm_rtg_decide(UPTO(5), 1, 0), RM_RTG_NONE, RM_RTG_WHY_FAMILY, 5));
	CHECK(is(rm_rtg_decide(UPTO(5), 1, 1), RM_RTG_NONE, RM_RTG_WHY_FAMILY, 5));
	/* edge: apple6 without ray tracing: none */
	CHECK(is(rm_rtg_decide(UPTO(6), 0, 0), RM_RTG_NONE, RM_RTG_WHY_NORT, 6));
	/* apple6 with it: compute, the first family that has it */
	CHECK(is(rm_rtg_decide(UPTO(6), 1, 0), RM_RTG_COMPUTE, RM_RTG_WHY_OK, 6));
	/* edge: apple9 without render-stage: compute */
	CHECK(is(rm_rtg_decide(UPTO(9), 1, 0), RM_RTG_COMPUTE, RM_RTG_WHY_OK, 9));
	/* edge: apple8 with render-stage reported: compute, render-stage is apple9's */
	CHECK(is(rm_rtg_decide(UPTO(8), 1, 1), RM_RTG_COMPUTE, RM_RTG_WHY_OK, 8));
	/* edge: apple9 with render-stage but no supportsRaytracing: none, nothing to trace */
	CHECK(is(rm_rtg_decide(UPTO(9), 0, 1), RM_RTG_NONE, RM_RTG_WHY_NORT, 9));
	/* edge: no family at all (the simulators): none, whatever the flags */
	CHECK(is(rm_rtg_decide(0, 1, 1), RM_RTG_NONE, RM_RTG_WHY_NOFAMILY, 0));
	CHECK(is(rm_rtg_decide(0, 0, 0), RM_RTG_NONE, RM_RTG_WHY_NOFAMILY, 0));
	/* edge: bits past apple11 are no family */
	CHECK(is(rm_rtg_decide((1u << RMB_FAMILY_LAST) | (1u << 31), 1, 1), RM_RTG_NONE, RM_RTG_WHY_NOFAMILY, 0));
	/* apple10 and apple11 (M5 and M6): the highest family is named, the path is apple9's (FIX237) */
	CHECK(is(rm_rtg_decide(UPTO(10), 1, 1), RM_RTG_RENDER, RM_RTG_WHY_OK, 10));
	CHECK(is(rm_rtg_decide(UPTO(11), 1, 1), RM_RTG_RENDER, RM_RTG_WHY_OK, 11));
	CHECK(is(rm_rtg_decide(UPTO(11), 1, 0), RM_RTG_COMPUTE, RM_RTG_WHY_OK, 11));
	/* the highest family counts, not the lowest: apple9 alone, apple1 and apple9 */
	CHECK(is(rm_rtg_decide(1u << 8, 1, 1), RM_RTG_RENDER, RM_RTG_WHY_OK, 9));
	CHECK(is(rm_rtg_decide(1u | (1u << 8), 1, 0), RM_RTG_COMPUTE, RM_RTG_WHY_OK, 9));
	CHECK(is(rm_rtg_decide(1u, 0, 0), RM_RTG_NONE, RM_RTG_WHY_NORT, 1));
	/* any value but 0 is yes */
	CHECK(is(rm_rtg_decide(UPTO(9), 2, -1), RM_RTG_RENDER, RM_RTG_WHY_OK, 9));
}

static void
test_traces(void)
{
	rm_rtg_t g;

	g = rm_rtg_decide(UPTO(5), 0, 0);
	CHECK(rm_rtg_traces(&g) == 0);
	g = rm_rtg_decide(UPTO(7), 1, 0);
	CHECK(rm_rtg_traces(&g) == 1);
	g = rm_rtg_decide(UPTO(9), 1, 1);
	CHECK(rm_rtg_traces(&g) == 1);
}

static int
fmt_is(unsigned families, int rt, int rr, const char *want)
{
	char buf[256];
	rm_rtg_t g = rm_rtg_decide(families, rt, rr);

	return rm_rtg_format(&g, buf, sizeof(buf)) && !strcmp(buf, want);
}

static void
test_format(void)
{
	char buf[256];
	rm_rtg_t g;

	CHECK(fmt_is(UPTO(5), 0, 0, "ref_metal: ray tracing: none (apple5: no supportsRaytracing); the ray-tracing effects read 0"));
	CHECK(fmt_is(UPTO(5), 1, 0,
		"ref_metal: ray tracing: none (apple5: supportsRaytracing below apple6); the ray-tracing effects read 0"));
	CHECK(fmt_is(0, 1, 1, "ref_metal: ray tracing: none (no Apple GPU family reported); the ray-tracing effects read 0"));
	CHECK(fmt_is(UPTO(7), 1, 0, "ref_metal: ray tracing: compute path (apple7, supportsRaytracing)"));
	/* apple9 with both flags: the gate's answer is render-stage, but by default the compute passes run
	   (TASK61: r_rt_stage 1 moves the shadows' queries), so the line names compute and how to ask */
	CHECK(fmt_is(UPTO(9), 1, 1,
		"ref_metal: ray tracing: compute path (apple9, supportsRaytracing; render-stage available: r_rt_stage 1 for the shadows, the AO, the sun and the water)"));
	CHECK(fmt_is(UPTO(9), 1, 0, "ref_metal: ray tracing: compute path (apple9, supportsRaytracing)"));
	CHECK(fmt_is(UPTO(11), 1, 0, "ref_metal: ray tracing: compute path (apple11, supportsRaytracing)"));

	CHECK(!strcmp(rm_rtg_why_text(RM_RTG_WHY_OK), ""));
	CHECK(!strcmp(rm_rtg_why_text(99), ""));
	CHECK(!strcmp(rm_rtg_why_text(-1), ""));

	g = rm_rtg_decide(UPTO(5), 0, 0);
	CHECK(rm_rtg_reset_format("r_rt_ao", &g, buf, sizeof(buf)) &&
		!strcmp(buf, "ref_metal: r_rt_ao reads 0: no ray tracing on this device (no supportsRaytracing)"));
	g = rm_rtg_decide(0, 0, 0);
	CHECK(rm_rtg_reset_format("r_rt_water", &g, buf, sizeof(buf)) &&
		!strcmp(buf, "ref_metal: r_rt_water reads 0: no ray tracing on this device (no Apple GPU family reported)"));

	/* a line that does not fit: 0 and an empty buffer; no buffer: 0 */
	g = rm_rtg_decide(UPTO(5), 0, 0);
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_format(&g, buf, 20) == 0 && buf[0] == '\0');
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_reset_format("r_rt_ao", &g, buf, 20) == 0 && buf[0] == '\0');
	/* no room at all: 0, and nothing written */
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_format(&g, buf, 0) == 0 && buf[0] == 'x');
	CHECK(rm_rtg_reset_format("r_rt_ao", &g, buf, 0) == 0 && buf[0] == 'x');
	g = rm_rtg_decide(UPTO(7), 1, 0);
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_format(&g, buf, 20) == 0 && buf[0] == '\0');
	g = rm_rtg_decide(UPTO(9), 1, 1);
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_format(&g, buf, 20) == 0 && buf[0] == '\0');
	/* the exact size: the line and its terminator fit, one less does not */
	g = rm_rtg_decide(UPTO(7), 1, 0);
	CHECK(rm_rtg_format(&g, buf, strlen("ref_metal: ray tracing: compute path (apple7, supportsRaytracing)") + 1) == 1);
	CHECK(rm_rtg_format(&g, buf, strlen("ref_metal: ray tracing: compute path (apple7, supportsRaytracing)")) == 0);
}

/*
 * TASK126 slice 6: the line where the device has no ray tracing, the
 * effect scales doing nothing there; none on a device that traces
 */
static void
test_scales_line(void)
{
	static const char want[] = "ref_metal: ray tracing: none on this device: the effect scales do nothing";
	char buf[256];
	rm_rtg_t g;

	/* every reason for no path: the line */
	g = rm_rtg_decide(UPTO(5), 0, 0);
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(buf)) == 1 && !strcmp(buf, want));
	g = rm_rtg_decide(0, 0, 0);
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(buf)) == 1 && !strcmp(buf, want));
	g = rm_rtg_decide(UPTO(5), 1, 0);    /* supportsRaytracing below apple6 */
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(buf)) == 1 && !strcmp(buf, want));
	g = rm_rtg_decide(UPTO(9), 0, 1);    /* supportsRaytracingFromRender alone */
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(buf)) == 1 && !strcmp(buf, want));

	/* a device that traces, on either path: no line, the buffer empty */
	g = rm_rtg_decide(UPTO(7), 1, 0);
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(buf)) == 0 && buf[0] == '\0');
	g = rm_rtg_decide(UPTO(9), 1, 1);
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(buf)) == 0 && buf[0] == '\0');
	g = rm_rtg_decide(UPTO(9), 1, 0);
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(buf)) == 0 && buf[0] == '\0');

	/* the exact size fits, one less does not; no room: nothing written */
	g = rm_rtg_decide(UPTO(5), 0, 0);
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(want)) == 1 && !strcmp(buf, want));
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_scales_format(&g, buf, sizeof(want) - 1) == 0 && buf[0] == '\0');
	memset(buf, 'x', sizeof(buf));
	CHECK(rm_rtg_scales_format(&g, buf, 0) == 0 && buf[0] == 'x');
}

/* the effect switches of the table, in its order, as one string */
static void
effects(char *buf, size_t len)
{
	int i, e;
	const char *n;

	buf[0] = '\0';

	for (i = 0; (n = rm_rtg_cvar(i, &e)) != NULL; i++)
	{
		if (e)
		{
			strncat(buf, buf[0] ? " " : "", len - strlen(buf) - 1);
			strncat(buf, n, len - strlen(buf) - 1);
		}
	}
}

static void
test_table(void)
{
	char buf[512];
	int i, e, sorted = 1, prefixed = 1, found = 1, neffects = 0;

	CHECK(rm_rtg_ncvars() > 0);
	CHECK(rm_rtg_cvar(-1, &e) == NULL);
	CHECK(rm_rtg_cvar(rm_rtg_ncvars(), &e) == NULL);
	CHECK(rm_rtg_cvar(0, NULL) != NULL);
	CHECK(rm_rtg_find(NULL) == -1);
	CHECK(rm_rtg_find("") == -1);
	CHECK(rm_rtg_find("r_rt_a") == -1);
	CHECK(rm_rtg_find("r_rt_aox") == -1);
	CHECK(rm_rtg_find("R_RT_AO") == -1);

	for (i = 0; i < rm_rtg_ncvars(); i++)
	{
		const char *n = rm_rtg_cvar(i, &e);

		prefixed &= (n != NULL) && !strncmp(n, "r_rt_", 5);
		found &= (rm_rtg_find(n) == i);
		sorted &= (i == 0) || (strcmp(rm_rtg_cvar(i - 1, NULL), n) < 0);
		neffects += (e != 0);
	}

	CHECK(prefixed);
	CHECK(found);
	CHECK(sorted);   /* sorted and so no name twice */
	CHECK(neffects <= RM_RTG_MAX_EFFECTS);

	/* the effect switches: the six passes that trace rays (rm_rtgate.c gives each row's reason) */
	effects(buf, sizeof(buf));
	CHECK(!strcmp(buf, "r_rt_air r_rt_ao r_rt_direct r_rt_shadows r_rt_sun r_rt_water"));

	/* the same switches one by one, as the glue takes them; none before the first or past the last */
	CHECK(rm_rtg_effect(0) && !strcmp(rm_rtg_effect(0), "r_rt_air"));
	CHECK(rm_rtg_effect(1) && !strcmp(rm_rtg_effect(1), "r_rt_ao"));
	CHECK(rm_rtg_effect(2) && !strcmp(rm_rtg_effect(2), "r_rt_direct"));
	CHECK(rm_rtg_effect(3) && !strcmp(rm_rtg_effect(3), "r_rt_shadows"));
	CHECK(rm_rtg_effect(4) && !strcmp(rm_rtg_effect(4), "r_rt_sun"));
	CHECK(rm_rtg_effect(5) && !strcmp(rm_rtg_effect(5), "r_rt_water"));
	CHECK(rm_rtg_effect(6) == NULL);
	CHECK(rm_rtg_effect(-1) == NULL);
	CHECK(rm_rtg_effect(1000) == NULL);

	/* settings, among them the raster paths every Metal GPU runs and the development views */
	rm_rtg_cvar(rm_rtg_find("r_rt_gbuffer"), &e);
	CHECK(e == 0);
	rm_rtg_cvar(rm_rtg_find("r_rt_motion"), &e);
	CHECK(e == 0);
	rm_rtg_cvar(rm_rtg_find("r_rt_stats"), &e);
	CHECK(e == 0);
	rm_rtg_cvar(rm_rtg_find("r_rt_ao_show"), &e);
	CHECK(e == 0);
	rm_rtg_cvar(rm_rtg_find("r_rt_shadows_show"), &e);
	CHECK(e == 0);
	rm_rtg_cvar(rm_rtg_find("r_rt_sun_show"), &e);
	CHECK(e == 0);
	rm_rtg_cvar(rm_rtg_find("r_rt_sun_angles"), &e);
	CHECK(e == 0);
}

/*
 * One step, judged in one assertion: the switches reset and said as bit
 * masks, each list in order with every index below n, and the return the
 * number reset.
 */
static int
step_is(int path, const float *v, int n, rm_rtg_state_t *s, unsigned want_reset, unsigned want_say)
{
	rm_rtg_out_t o;
	unsigned rm = 0, sm = 0;
	int k, bound = (n < 0) ? 0 : ((n > RM_RTG_MAX_EFFECTS) ? RM_RTG_MAX_EFFECTS : n);
	const int r = rm_rtg_step(path, v, n, s, &o);

	if ((r != o.nreset) || (o.nreset < 0) || (o.nreset > bound) || (o.nsay < 0) || (o.nsay > o.nreset))
	{
		return 0;
	}

	for (k = 0; k < o.nreset; k++)
	{
		if ((o.reset[k] < 0) || (o.reset[k] >= bound) || ((k > 0) && (o.reset[k] <= o.reset[k - 1])))
		{
			return 0;
		}

		rm |= 1u << o.reset[k];
	}

	for (k = 0; k < o.nsay; k++)
	{
		if ((o.say[k] < 0) || (o.say[k] >= bound) || ((k > 0) && (o.say[k] <= o.say[k - 1])))
		{
			return 0;
		}

		sm |= 1u << o.say[k];
	}

	return (rm == want_reset) && (sm == want_say);
}

/* the per-frame step over a sequence of calls, one assertion a case */
static void
test_step(void)
{
	rm_rtg_state_t s;
	float v[3] = { 0, 0, 0 };
	float big[RM_RTG_MAX_EFFECTS + 5];
	int i;

	rm_rtg_state_reset(&s);

	/* start-up, every switch at 0: nothing */
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 0, 0));
	/* the config or the command line set the second one: reset, with its line */
	v[1] = 1;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 2, 2));
	/* the reset took: nothing */
	v[1] = 0;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 0, 0));
	/* set at the console again: reset, with a line again */
	v[1] = 1;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 2, 2));
	/* a reset that did not take: reset again, no second line */
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 2, 0));
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 2, 0));
	/* another value while it stays: a change, so a line */
	v[1] = 2;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 2, 2));
	/* two in one frame, in order; the one back at 0 is not listed */
	v[0] = 1;
	v[1] = 0;
	v[2] = 1;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 1 | 4, 1 | 4));
	v[0] = v[2] = 0;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 0, 0));
	/* a value that is not a finite number is not 0: reset, one line while it stays */
	v[0] = NAN;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 1, 1));
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 1, 0));
	v[0] = INFINITY;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 1, 1));
	v[0] = -1;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 1, 1));
	v[0] = 0.001f;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 1, 1));
	/* -0 is 0 */
	v[0] = -0.0f;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 0, 0));

	/* with ray tracing nothing is listed, whatever the values */
	v[0] = v[1] = v[2] = 1;
	CHECK(step_is(RM_RTG_COMPUTE, v, 3, &s, 0, 0));
	CHECK(step_is(RM_RTG_RENDER, v, 3, &s, 0, 0));

	/* a fresh state after vid_restart: the switch still set is said again */
	rm_rtg_state_reset(&s);
	v[0] = v[2] = 0;
	CHECK(step_is(RM_RTG_NONE, v, 3, &s, 2, 2));

	/* n is clamped: none below 0, at most RM_RTG_MAX_EFFECTS */
	for (i = 0; i < RM_RTG_MAX_EFFECTS + 5; i++)
	{
		big[i] = 1;
	}

	rm_rtg_state_reset(&s);
	CHECK(step_is(RM_RTG_NONE, big, -1, &s, 0, 0));
	CHECK(step_is(RM_RTG_NONE, big, 0, &s, 0, 0));
	CHECK(step_is(RM_RTG_NONE, big, RM_RTG_MAX_EFFECTS + 5, &s, 0xffffu, 0xffffu));
}

/* --names name=default ...: the table against the cvars the sources create */
static int
check_names(int argc, char **argv)
{
	int seen[128], i, unclassified = 0, stale = 0, effect_default = 0;
	const int n = rm_rtg_ncvars();

	if (n > (int)(sizeof(seen) / sizeof(seen[0])))
	{
		printf("rm_rtgate_test: the table has more rows than the check holds\n");
		return 1;
	}

	memset(seen, 0, sizeof(seen));

	for (i = 2; i < argc; i++)
	{
		char name[128];
		const char *eq = strchr(argv[i], '=');
		size_t len = eq ? (size_t)(eq - argv[i]) : strlen(argv[i]);
		int row, e = 0;

		if (len >= sizeof(name))
		{
			printf("rm_rtgate_test: a name too long: %s\n", argv[i]);
			unclassified++;
			continue;
		}

		memcpy(name, argv[i], len);
		name[len] = '\0';
		row = rm_rtg_find(name);

		if (row < 0)
		{
			printf("rm_rtgate_test: %s is not classified in rm_rtgate.c's table (an effect switch or a setting)\n",
					name);
			unclassified++;
			continue;
		}

		seen[row] = 1;
		rm_rtg_cvar(row, &e);

		if (e && (!eq || strcmp(eq + 1, "0")))
		{
			printf("rm_rtgate_test: the effect switch %s defaults to %s, not 0\n", name, eq ? eq + 1 : "(none)");
			effect_default++;
		}
	}

	for (i = 0; i < n; i++)
	{
		if (!seen[i])
		{
			printf("rm_rtgate_test: the table's row %s names no Cvar_Get of ref_metal\n", rm_rtg_cvar(i, NULL));
			stale++;
		}
	}

	printf("rm_rtgate_test: %d names, %d unclassified, %d stale, %d effect defaults not 0\n", argc - 2, unclassified,
			stale, effect_default);
	return (unclassified || stale || effect_default) ? 1 : 0;
}

/* TASK183: the presentation modes' choice of mode on a device */
static void
test_pres_decide(void)
{
	int why = -1;

	CHECK(rm_pres_decide(0, RM_RTG_NONE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(0, RM_RTG_COMPUTE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(1, RM_RTG_COMPUTE, &why) == RM_PRES_ENHANCED && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(1, RM_RTG_RENDER, &why) == RM_PRES_ENHANCED && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(1.75f, RM_RTG_COMPUTE, &why) == RM_PRES_ENHANCED && why == RM_PRES_WHY_OK);
	/* enhanced traces rays: stock on a device without ray tracing (the VM) */
	CHECK(rm_pres_decide(1, RM_RTG_NONE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_NORT);
	/* retro and RT-primary are later slices: stock here, whatever the device */
	/* TASK184: Retro needs no ray tracing, so every path runs it */
	CHECK(rm_pres_decide(2, RM_RTG_NONE, &why) == RM_PRES_RETRO && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(2, RM_RTG_COMPUTE, &why) == RM_PRES_RETRO && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(2, RM_RTG_RENDER, &why) == RM_PRES_RETRO && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(2.5f, RM_RTG_NONE, &why) == RM_PRES_RETRO && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(2, RM_RTG_NONE, NULL) == RM_PRES_RETRO);
	/* TASK188: RT-primary wherever the device traces rays (decision 0014), stock with the reason elsewhere */
	CHECK(rm_pres_decide(3, RM_RTG_NONE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_NORT);
	CHECK(rm_pres_decide(3, RM_RTG_RENDER, &why) == RM_PRES_RTPRIMARY && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(3, RM_RTG_COMPUTE, &why) == RM_PRES_RTPRIMARY && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(3.5f, RM_RTG_COMPUTE, &why) == RM_PRES_RTPRIMARY && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(4, RM_RTG_COMPUTE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_NOTBUILT);
	CHECK(rm_pres_decide(-1, RM_RTG_COMPUTE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_NOTBUILT);
	CHECK(rm_pres_decide(1e30f, RM_RTG_COMPUTE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_NOTBUILT);
	CHECK(rm_pres_decide(NAN, RM_RTG_COMPUTE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_NOTBUILT);
	CHECK(rm_pres_decide(1, RM_RTG_COMPUTE, NULL) == RM_PRES_ENHANCED);
}

/*
 * The overlay: stock gives the user's values, enhanced its own for the
 * four effect switches and the user's for every other setting, and going
 * back to stock gives the user's values again. The user's values are held
 * in the test's own array, which the overlay cannot write: nothing it
 * returns is stored anywhere but in the result.
 */
static void
test_pres_overlay(void)
{
	static const char *const decided[] = { "r_rt_ao", "r_rt_shadows", "r_rt_sun", "r_rt_water" };
	/* TASK197 (P8): what Retro reads as 0, the four effects, the gun shadow and the scaler */
	static const char *const retro_off[] = { "r_rt_ao", "r_rt_shadows", "r_rt_sun", "r_rt_water", "r_rt_gunshadow", "r_metalfx" };
	const float users[] = { 0.0f, 0.5f, 2.0f, -1.0f };
	int i, j, k, mode, effect;

	for (j = 0; j < (int)(sizeof(users) / sizeof(users[0])); j++)
	{
		for (i = 0; i < rm_rtg_ncvars(); i++)
		{
			const char *name = rm_rtg_cvar(i, &effect);
			int decides = 0;

			for (k = 0; k < (int)(sizeof(decided) / sizeof(decided[0])); k++)
			{
				decides |= !strcmp(name, decided[k]);
			}

			/* stock, enhanced, then stock again: the switch and its way back */
			for (mode = 0; mode < 3; mode++)
			{
				const int m = (mode == 1) ? RM_PRES_ENHANCED : RM_PRES_STOCK;
				const float want = (m == RM_PRES_ENHANCED && decides) ? 1.0f : users[j];

				CHECK(rm_pres_value(m, name, users[j]) == want);
			}

			/* Retro reads its effects and the scaler as 0 and decides nothing else (TASK197) */
			{
				int off = 0;

				for (k = 0; k < (int)(sizeof(retro_off) / sizeof(retro_off[0])); k++)
				{
					off |= !strcmp(name, retro_off[k]);
				}
				CHECK(rm_pres_value(RM_PRES_RETRO, name, users[j]) == (off ? 0.0f : users[j]));
			}

			/* RT-primary (TASK188): its direct light and the water on, the layers it replaces off */
			{
				float want = users[j];

				if (!strcmp(name, "r_rt_direct") || !strcmp(name, "r_rt_water"))
				{
					want = 1.0f;
				}
				else if (!strcmp(name, "r_rt_shadows") || !strcmp(name, "r_rt_sun") || !strcmp(name, "r_rt_ao"))
				{
					want = 0.0f;
				}

				CHECK(rm_pres_value(RM_PRES_RTPRIMARY, name, users[j]) == want);
			}

			/* every mode but RT-primary reads the user's r_rt_direct, which runs nothing outside it */
			if (!strcmp(name, "r_rt_direct"))
			{
				CHECK(rm_pres_value(RM_PRES_STOCK, name, users[j]) == users[j]);
				CHECK(rm_pres_value(RM_PRES_ENHANCED, name, users[j]) == users[j]);
				CHECK(rm_pres_value(RM_PRES_RETRO, name, users[j]) == users[j]);
			}
		}
	}

	/* every switch enhanced decides is one of the gate's effect switches */
	for (k = 0; k < (int)(sizeof(decided) / sizeof(decided[0])); k++)
	{
		i = rm_rtg_find(decided[k]);
		CHECK(i >= 0 && rm_rtg_cvar(i, &effect) && effect == 1);
	}

	/* Retro: every one reads 0, r_metalfx too (it is no gate cvar), and the overlay is reported */
	for (k = 0; k < (int)(sizeof(retro_off) / sizeof(retro_off[0])); k++)
	{
		CHECK(rm_pres_value(RM_PRES_RETRO, retro_off[k], 3.0f) == 0.0f);
		CHECK(rm_effect_overlaid(RM_PRES_RETRO, "", retro_off[k]));
		CHECK(!rm_effect_overlaid(RM_PRES_STOCK, "", retro_off[k]));
	}
	CHECK(rm_pres_value(RM_PRES_RETRO, "r_retro_filter", 1.0f) == 1.0f);
	CHECK(rm_pres_value(RM_PRES_RETRO, "r_rt_ao_range", 256.0f) == 256.0f);
	CHECK(!rm_effect_overlaid(RM_PRES_RETRO, "", "r_rt_ao_range"));

	CHECK(rm_pres_value(RM_PRES_ENHANCED, "vid_gamma", 1.2f) == 1.2f);
	CHECK(rm_pres_value(RM_PRES_ENHANCED, NULL, 3.0f) == 3.0f);
	CHECK(rm_pres_value(-1, "r_rt_ao", 0.0f) == 0.0f);
}

/*
 * TASK190 slice 3: RT-primary's overlay row r_metalfx 2, the temporal
 * scaler, whatever the user's value; its scale and frame generation stay
 * the user's. rm_pres_fx is the value the renderer reads: the row where
 * the device has the temporal scaler, no development view is shown and
 * the internal size is below the output; 0 (off) without the scaler or
 * with a view; the user's at the output's own size (so RT-primary's pins,
 * at 480 lines and the default scale, run no scaler of the mode's); under
 * every other mode rm_pres_value's.
 */
static int
same(float a, float b)
{
	return (a == b) || ((a != a) && (b != b));
}

static void
test_pres_rtprimary_fx(void)
{
	const float users[] = { 0.0f, 1.0f, 2.0f, 3.0f, -1.0f, NAN };
	int j, below;

	for (j = 0; j < (int)(sizeof(users) / sizeof(users[0])); j++)
	{
		const float u = users[j];

		CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_metalfx", u) == 2.0f);
		CHECK(rm_pres_fx(RM_PRES_RTPRIMARY, u, 1, 0, 1) == 2.0f);
		/* at the output's own size the mode runs no scaler: the user's, TAA at 1:1 where it asks for one */
		CHECK(same(rm_pres_fx(RM_PRES_RTPRIMARY, u, 1, 0, 0), u));

		for (below = 0; below <= 1; below++)
		{
			/* no temporal scaler on the device, or a development view: off, never the spatial one below */
			CHECK(rm_pres_fx(RM_PRES_RTPRIMARY, u, 0, 0, below) == 0.0f);
			CHECK(rm_pres_fx(RM_PRES_RTPRIMARY, u, 1, 1, below) == 0.0f);
			CHECK(rm_pres_fx(RM_PRES_RTPRIMARY, u, 0, 3, below) == 0.0f);
			/* Retro reads 0; stock and Enhanced the user's, with or without the scaler, a view or the size */
			CHECK(rm_pres_fx(RM_PRES_RETRO, u, 1, 0, below) == 0.0f);
			CHECK(rm_pres_fx(RM_PRES_RETRO, u, 0, 1, below) == 0.0f);
			CHECK(same(rm_pres_fx(RM_PRES_STOCK, u, 1, 0, below), u));
			CHECK(same(rm_pres_fx(RM_PRES_STOCK, u, 0, 1, below), u));
			CHECK(same(rm_pres_fx(RM_PRES_ENHANCED, u, 0, 0, below), u));
			CHECK(same(rm_pres_fx(RM_PRES_ENHANCED, u, 1, 1, below), u));
		}

		CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_metalfx_scale", 0.5f) == 0.5f);
		CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_metalfx_interp", 1.0f) == 1.0f);
	}

	/* the row is the presentation's, so the user's r_metalfx is never written back */
	CHECK(rm_effect_overlaid(RM_PRES_RTPRIMARY, "", "r_metalfx"));
	CHECK(rm_effect_overlaid(RM_PRES_RTPRIMARY, NULL, "r_metalfx"));
	CHECK(!rm_effect_overlaid(RM_PRES_RTPRIMARY, "", "r_metalfx_scale"));
	CHECK(!rm_effect_overlaid(RM_PRES_ENHANCED, "", "r_metalfx"));
	CHECK(!rm_effect_overlaid(RM_PRES_STOCK, "", "r_metalfx"));
}

static int
fx_is(int mode, int temporal, const char *want)
{
	char buf[256];

	return rm_pres_fx_format(mode, temporal, buf, sizeof(buf)) && !strcmp(buf, want);
}

/* TASK190 slice 3: RT-primary's scaler line, with its reason where the row reads off; no line for another mode */
static void
test_pres_fx_format(void)
{
	char buf[256], small[16];

	CHECK(fx_is(RM_PRES_RTPRIMARY, 1,
			"ref_metal: presentation: ray traced: r_metalfx reads 2 (temporal) where the internal size is below the output, r_metalfx_scale the user's"));
	CHECK(fx_is(RM_PRES_RTPRIMARY, 0,
			"ref_metal: presentation: ray traced: r_metalfx reads 0 (off): no MetalFX temporal scaler on this device"));

	for (int m = RM_PRES_STOCK; m < RM_PRES_RTPRIMARY; m++)
	{
		strcpy(buf, "x");
		CHECK(!rm_pres_fx_format(m, 1, buf, sizeof(buf)) && buf[0] == '\0');
	}

	CHECK(!rm_pres_fx_format(RM_PRES_RTPRIMARY, 1, small, sizeof(small)) && small[0] == '\0');
	CHECK(!rm_pres_fx_format(RM_PRES_RTPRIMARY, 1, small, 0));
}

static int
pres_is(float requested, int mode, int why, const char *want)
{
	char buf[256];

	return rm_pres_format(requested, mode, why, buf, sizeof(buf)) && !strcmp(buf, want);
}

static void
test_pres_format(void)
{
	char small[8];

	CHECK(!strcmp(rm_pres_name(RM_PRES_STOCK), "stock"));
	CHECK(!strcmp(rm_pres_name(RM_PRES_ENHANCED), "enhanced"));
	CHECK(!strcmp(rm_pres_name(RM_PRES_RETRO), "retro"));
	CHECK(!strcmp(rm_pres_name(RM_PRES_RTPRIMARY), "ray traced"));
	CHECK(!strcmp(rm_pres_name(4), "") && !strcmp(rm_pres_name(-1), ""));
	CHECK(pres_is(0, RM_PRES_STOCK, RM_PRES_WHY_OK, "ref_metal: presentation: stock (r_presentation 0)"));
	CHECK(pres_is(1, RM_PRES_ENHANCED, RM_PRES_WHY_OK,
			"ref_metal: presentation: enhanced (r_presentation 1): r_rt_shadows, r_rt_sun, r_rt_ao and r_rt_water read 1, the user's values kept"));
	CHECK(pres_is(1, RM_PRES_STOCK, RM_PRES_WHY_NORT,
			"ref_metal: presentation: stock; r_presentation 1 (enhanced) reads 0: no ray tracing on this device"));
	CHECK(pres_is(2, RM_PRES_STOCK, RM_PRES_WHY_NOTBUILT,
			"ref_metal: presentation: stock; r_presentation 2 (retro) reads 0: not in this build"));
	CHECK(pres_is(2, RM_PRES_RETRO, RM_PRES_WHY_OK,
			"ref_metal: presentation: retro (r_presentation 2): the 3D view in RGB565 with the 4 x 4 dither, r_retro_filter and r_retro_gamma read each frame; r_rt_shadows, r_rt_sun, r_rt_ao, r_rt_water, r_rt_gunshadow and r_metalfx read 0"));
	CHECK(pres_is(3, RM_PRES_RTPRIMARY, RM_PRES_WHY_OK,
			"ref_metal: presentation: ray traced (r_presentation 3): the lightmap off at the visible world surface, the direct light of the map's lights in its place; r_rt_direct and r_rt_water read 1, r_rt_shadows, r_rt_sun and r_rt_ao read 0"));
	CHECK(pres_is(3, RM_PRES_STOCK, RM_PRES_WHY_NORT,
			"ref_metal: presentation: stock; r_presentation 3 (ray traced) reads 0: no ray tracing on this device"));
	CHECK(pres_is(7, RM_PRES_STOCK, RM_PRES_WHY_NOTBUILT,
			"ref_metal: presentation: stock; r_presentation 7 reads 0: not in this build"));
	CHECK(!rm_pres_format(1, RM_PRES_ENHANCED, RM_PRES_WHY_OK, small, sizeof(small)) && small[0] == '\0');
	CHECK(!rm_pres_format(1, RM_PRES_ENHANCED, RM_PRES_WHY_OK, small, 0));
}

/* TASK195: the A/B overlay gives the B value on B, the user's (0) on A, and never a near name */
static void
test_ab_overlay(void)
{
	const char *b = "B: stock|r_rt_ao=0;r_rt_ao_range=128;r_rt_sun_angles=55 45;";
	char v[16], line[128];

	CHECK(!rm_ab_value("", "r_rt_ao", v, sizeof(v)));
	CHECK(!rm_ab_value(NULL, "r_rt_ao", v, sizeof(v)));
	CHECK(rm_ab_value(b, "r_rt_ao", v, sizeof(v)) && !strcmp(v, "0"));
	CHECK(rm_ab_value(b, "r_rt_ao_range", v, sizeof(v)) && !strcmp(v, "128"));
	CHECK(rm_ab_value(b, "r_rt_sun_angles", v, sizeof(v)) && !strcmp(v, "55 45"));
	CHECK(!rm_ab_value(b, "r_rt_ao_ran", v, sizeof(v)));
	CHECK(!rm_ab_value(b, "r_rt_sun", v, sizeof(v)));
	CHECK(!rm_ab_value(b, "r_rt_sun_angles", v, 4));   /* does not fit: the user's stands */
	CHECK(!rm_ab_value("B: x|broken", "broken", v, sizeof(v)));

	CHECK(rm_ab_format("", line, sizeof(line)) && !strcmp(line, "ref_metal: A/B: A: your settings"));
	CHECK(rm_ab_format(b, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: A/B: B: stock (3 settings overlaid, no cvar written)"));
}

/*
 * FIX270: rm_ab_value is common/rm_ab_value.h's rm_ab_lookup, which the video menu reads (vidrules.c:
 * VidRules_AOOn): the same answer and the same bytes in the whole buffer, for an r_rt_ao value of every length from
 * 0 to RM_AB_MAXVALUE + 1 between two other pairs, each name about it, and out sizes about the value's length and
 * RM_AB_MAXVALUE. A value of RM_AB_MAXVALUE - 1 characters fits a reader's buffer, one of RM_AB_MAXVALUE does not.
 */
static void
test_ab_header(void)
{
	static const char *const names[] = { "r_rt_ao", "r_rt_ao_range", "r_rt_sun", "r_rt_a", "", NULL };
	char spec[3 * RM_AB_MAXVALUE], val[RM_AB_MAXVALUE + 2];

	for (int vlen = 0; vlen <= RM_AB_MAXVALUE + 1; vlen++)
	{
		const size_t lens[] = { 0, 1, (size_t)vlen, (size_t)vlen + 1, RM_AB_MAXVALUE, sizeof(val) };

		memset(val, '7', (size_t)vlen);
		val[vlen] = '\0';
		CHECK(snprintf(spec, sizeof(spec), "B: t|r_rt_sun=1;r_rt_ao=%s;r_rt_ao_range=128;", val) < (int)sizeof(spec));

		for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++)
		{
			for (size_t l = 0; l < sizeof(lens) / sizeof(lens[0]); l++)
			{
				char o1[RM_AB_MAXVALUE + 2], o2[RM_AB_MAXVALUE + 2];
				int r1, r2;

				memset(o1, 'z', sizeof(o1));
				memset(o2, 'z', sizeof(o2));
				r1 = rm_ab_value(spec, names[n], o1, lens[l]);
				r2 = rm_ab_lookup(spec, names[n], o2, lens[l]);
				CHECK(r1 == r2 && !memcmp(o1, o2, sizeof(o1)));
			}
		}

		{
			/* the reader's buffer, RM_AB_MAXVALUE bytes, as RM_Effect and VidRules_AOOn pass it */
			char o[RM_AB_MAXVALUE];

			CHECK(rm_ab_value(spec, "r_rt_ao", o, sizeof(o)) == (vlen <= RM_AB_MAXVALUE - 1));
			CHECK(rm_ab_lookup(spec, "r_rt_ao", o, sizeof(o)) == (vlen <= RM_AB_MAXVALUE - 1));
			CHECK(rm_ab_lookup(spec, "r_rt_ao_range", o, sizeof(o)) && !strcmp(o, "128"));
		}
	}

	CHECK(rm_ab_value(NULL, "r_rt_ao", val, sizeof(val)) == rm_ab_lookup(NULL, "r_rt_ao", val, sizeof(val)));
	CHECK(rm_ab_value("x|r_rt_ao=1;", "r_rt_ao", NULL, 4) == 0 && rm_ab_lookup("x|r_rt_ao=1;", "r_rt_ao", NULL, 4) == 0);
	CHECK(rm_ab_value("x|r_rt_ao=1", "r_rt_ao", val, sizeof(val)) == 0 &&
		rm_ab_lookup("x|r_rt_ao=1", "r_rt_ao", val, sizeof(val)) == 0);
	CHECK(rm_ab_value("x|a;b=1;", "b", val, sizeof(val)) == 0 && rm_ab_lookup("x|a;b=1;", "b", val, sizeof(val)) == 0);

	/* FIX419: the split of the label, the first '|', which the menu's A/B row (videomenu.c: TuneSide) reads too */
	CHECK(!rm_ab_bar(NULL) && !rm_ab_bar("") && !rm_ab_bar("x r_rt_ao=1;"));
	snprintf(spec, sizeof(spec), "B: t|r_rt_ao=1;|");
	CHECK(rm_ab_bar(spec) == spec + 4);
	CHECK(rm_ab_bar(spec + 4) == spec + 4);   /* an empty label */
}

/* TASK195: a value is the user's own unless the presentation decides it or the B side holds it */
static void
test_effect_overlaid(void)
{
	const char *b = "B: stock|r_metalfx=3;r_rt_ao_range=128;";

	CHECK(!rm_effect_overlaid(RM_PRES_STOCK, "", "r_metalfx"));
	CHECK(!rm_effect_overlaid(RM_PRES_STOCK, NULL, "r_metalfx"));
	CHECK(rm_effect_overlaid(RM_PRES_STOCK, b, "r_metalfx"));
	CHECK(!rm_effect_overlaid(RM_PRES_STOCK, b, "r_metalfx_interp"));
	CHECK(!rm_effect_overlaid(RM_PRES_ENHANCED, "", "r_metalfx"));   /* not a switch the mode decides */
	CHECK(rm_effect_overlaid(RM_PRES_ENHANCED, "", "r_rt_ao"));
	CHECK(!rm_effect_overlaid(RM_PRES_STOCK, "", "r_rt_ao"));
	CHECK(!rm_effect_overlaid(RM_PRES_STOCK, b, NULL));
}

/*
 * TASK184: the Retro post-process's arithmetic (common/mtl_retro_math.h),
 * the CPU reference of the rm_fragment_retro_* shaders on known pixels.
 */
static void
test_retro_math(void)
{
	static const unsigned bayer[4][4] = {
		{ 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
	};
	unsigned x, y, c, r, bits;
	int seen[16] = { 0 }, all = 1;

	/* the 4 x 4 Bayer matrix, each rank once, repeating every 4 pixels */
	for (y = 0; y < 8; y++)
	{
		for (x = 0; x < 8; x++)
		{
			all &= mtl_retro_bayer(x, y) == bayer[y & 3][x & 3];
			all &= mtl_retro_bayer(x + 1024, y + 4096) == bayer[y & 3][x & 3];
			seen[mtl_retro_bayer(x, y)] = 1;
		}
	}

	CHECK(all);

	for (r = 0; r < 16; r++)
	{
		CHECK(seen[r]);
	}

	/* known pixels: black and white stay at every rank; mid grey splits between two levels */
	for (r = 0; r < 16; r++)
	{
		CHECK(mtl_retro_quant(0, 5, r) == 0 && mtl_retro_quant(0, 6, r) == 0);
		CHECK(mtl_retro_quant(255, 5, r) == 255 && mtl_retro_quant(255, 6, r) == 255);
	}

	CHECK(mtl_retro_quant(128, 5, 0) == 123);    /* level 15 of 31 */
	CHECK(mtl_retro_quant(128, 5, 15) == 132);   /* level 16 */
	CHECK(mtl_retro_quant(128, 6, 0) == 125);    /* level 31 of 63 */
	CHECK(mtl_retro_quant(128, 6, 15) == 130);   /* level 32 */
	CHECK(mtl_retro_quant(300, 5, 0) == 255);    /* a value above a byte is clamped */

	/*
	 * Every byte at every rank is one of the levels' bytes, the result is
	 * monotonic in the byte and in the rank, and the 16 ranks average to
	 * the byte within 1: the dither keeps the mean.
	 */
	for (bits = 5; bits <= 6; bits++)
	{
		unsigned l = (1u << bits) - 1u;
		int levels = 1, mono = 1, mean = 1;

		for (c = 0; c < 256; c++)
		{
			unsigned sum = 0;

			for (r = 0; r < 16; r++)
			{
				unsigned q = mtl_retro_quant(c, bits, r);
				unsigned k = (q * l + 127u) / 255u;

				levels &= ((k * 255u + l / 2u) / l) == q;
				mono &= (c == 0) || (q >= mtl_retro_quant(c - 1, bits, r));
				mono &= (r == 0) || (q >= mtl_retro_quant(c, bits, r - 1));
				sum += q;
			}

			mean &= fabs(sum / 16.0 - (double)c) <= 1.0;
		}

		CHECK(levels);
		CHECK(mono);
		CHECK(mean);
	}

	/* the box filter and the curves */
	CHECK(mtl_retro_box(0, 0, 0, 255) == 64);
	CHECK(mtl_retro_box(123, 132, 132, 123) == 128);
	CHECK(mtl_retro_box(255, 255, 255, 255) == 255);
	CHECK(mtl_retro_gamma(0) == 1.0f);
	CHECK(fabsf(mtl_retro_gamma(1) - 1.0f / 1.15f) < 1e-6f);
	CHECK(fabsf(mtl_retro_gamma(2) - 1.0f / 1.3f) < 1e-6f);
	CHECK(mtl_retro_gamma(3) == 1.0f && mtl_retro_gamma(-1) == 1.0f);
	CHECK(MTL_RETRO_CURVES == 3);

	/* TASK186: vid_gamma in the pass's exponent; none of either is exactly 1, which the shader leaves out */
	CHECK(mtl_retro_expo(0, 1.0f) == 1.0f);
	CHECK(mtl_retro_expo(2, 1.0f) == mtl_retro_gamma(2));
	CHECK(fabsf(mtl_retro_expo(0, 1.6f) - 1.0f / 1.6f) < 1e-6f);
	CHECK(fabsf(mtl_retro_expo(2, 2.0f) - 1.0f / 2.6f) < 1e-6f);
	CHECK(fabsf(mtl_retro_expo(2, 0.1f) - 10.0f / 1.3f) < 1e-5f);
}

/* the 5- or 6-bit level k as the frame buffer's byte */
static unsigned
retro_level(unsigned k, unsigned bits)
{
	const unsigned l = (1u << bits) - 1u;

	return (k * 255u + l / 2u) / l;
}

/*
 * TASK186: the two boards' output filter. A neighbour's channel counts up
 * to the threshold and is left out above it: at each pair of levels, so one
 * below, at and one above it at each level that has them, per channel.
 */
static void
test_retro_filter(void)
{
	static const unsigned delta[2][3] = { { 16, 8, 16 }, { 8, 4, 8 } };
	static const unsigned at[2][3][2] = { { { 1, 0 }, { 0, 1 }, { 1, 1 } }, { { 1, 0 }, { 2, 0 }, { 3, 0 } } };
	int board, ch, k;

	CHECK(mtl_retro_board(0.0f) == MTL_RETRO_NO_FILTER && mtl_retro_board(-0.0f) == MTL_RETRO_NO_FILTER);
	CHECK(mtl_retro_board(1.0f) == MTL_RETRO_VOODOO3 && mtl_retro_board(2.0f) == MTL_RETRO_VOODOO2);
	CHECK(mtl_retro_board(0.5f) == MTL_RETRO_VOODOO3 && mtl_retro_board(3.0f) == MTL_RETRO_VOODOO3
			&& mtl_retro_board(-1.0f) == MTL_RETRO_VOODOO3);

	for (board = MTL_RETRO_VOODOO3; board <= MTL_RETRO_VOODOO2; board++)
	{
		for (k = 0; k < 3; k++)
		{
			CHECK(mtl_retro_tap_x(board, k) == at[board - 1][k][0] && mtl_retro_tap_y(board, k) == at[board - 1][k][1]);
		}

		for (ch = 0; ch < 3; ch++)
		{
			const unsigned bits = (ch == 1) ? 6u : 5u, d = delta[board - 1][ch], one = (ch == 1) ? 4u : 8u;
			unsigned a, b, c, r, below = 0, equal = 0, above = 0;
			int bad = 0, flat = 1;

			CHECK(mtl_retro_delta(board, ch) == d);

			for (a = 0; a < (1u << bits); a++)
			{
				for (b = 0; b < (1u << bits); b++)
				{
					const unsigned own = retro_level(a, bits), n = retro_level(b, bits);
					const unsigned diff = ((a > b) ? a - b : b - a) * one;

					bad += mtl_retro_tap(board, ch, own, n) != ((diff <= d) ? n : own);
					below += diff + one == d;
					equal += diff == d;
					above += diff == d + one;
				}
			}

			CHECK(bad == 0);
			CHECK(below && equal && above);

			/* an edge stays where it is, and one neighbour over the threshold does not take the others out */
			CHECK(mtl_retro_filter(board, ch, 255, 0, 0, 0) == 255 && mtl_retro_filter(board, ch, 0, 255, 255, 255) == 0);
			CHECK(mtl_retro_filter(board, ch, retro_level(9, bits), retro_level(10, bits), 255, retro_level(9, bits))
					== (3 * retro_level(9, bits) + retro_level(10, bits) + 2) / 4);

			/* the Voodoo2's four pixels in a row hold each rank of the row, so a flat colour's dither is gone from the row */
			for (c = 0; (c < 256) && (board == MTL_RETRO_VOODOO2); c++)
			{
				for (r = 0; r < 16; r++)
				{
					unsigned q[4];

					for (k = 0; k < 4; k++)
					{
						q[k] = mtl_retro_quant(c, bits, mtl_retro_bayer((r & 3u) + (unsigned)k, r >> 2));
					}

					flat &= mtl_retro_filter(board, ch, q[0], q[1], q[2], q[3]) == mtl_retro_box(q[0], q[1], q[2], q[3]);
				}
			}

			CHECK(flat);
		}
	}
}

/* TASK201: the one-pass reference, the byte's channel quantized at (x, y) with its own rank */
static unsigned
retro_q(const unsigned char *img, int w, unsigned x, unsigned y, unsigned bits)
{
	return mtl_retro_quant(img[y * (unsigned)w + x], bits, mtl_retro_bayer(x, y));
}

/*
 * TASK201: the filter's two passes (rm_fragment_retro_quant, then
 * rm_fragment_retro_box) against TASK184's one pass, which quantized the
 * pixel and its right, lower and diagonal neighbours (clamped to the
 * rectangle) for every output pixel. The quantize pass stores each level's
 * byte as a 0 to 1 value in a target of the frame's format and the box
 * pass reads it back with mtl_retro_byte: every byte survives that round
 * trip, so the two give the same bytes over a rectangle of a test image.
 */
static void
test_retro_two_pass(void)
{
	enum { W = 37, H = 23, X0 = 3, Y0 = 2, RW = 29, RH = 17 };
	static unsigned char img[W * H], plane[W * H];
	unsigned x, y, k, bits, seed = 12345u;
	int bytes = 1, same = 1;

	/* each byte through the scratch target, as the GPU writes (round to nearest) and reads (k / 255) a unorm8 channel */
	for (k = 0; k < 256; k++)
	{
		float stored = (float)(unsigned)((float)k / 255.0f * 255.0f + 0.5f) / 255.0f;

		bytes &= mtl_retro_byte((float)k / 255.0f) == k;
		bytes &= mtl_retro_byte(stored) == k;

		/* a read of the unorm8 is not promised to be the exact float: a little either side still rounds to k */
		bytes &= mtl_retro_byte(nextafterf((float)k / 255.0f, 0.0f)) == k;
		bytes &= mtl_retro_byte(nextafterf((float)k / 255.0f, 2.0f)) == k;
		bytes &= (k == 0) || (mtl_retro_byte((float)k / 255.0f - 0.4f / 255.0f) == k);
		bytes &= (k == 255) || (mtl_retro_byte((float)k / 255.0f + 0.4f / 255.0f) == k);
	}

	CHECK(bytes);
	CHECK(mtl_retro_byte(-0.5f) == 0 && mtl_retro_byte(1.5f) == 255);

	for (k = 0; k < W * H; k++)
	{
		seed = seed * 1103515245u + 12345u;
		img[k] = (unsigned char)(seed >> 16);
	}

	for (bits = 5; bits <= 6; bits++)
	{
		/* the quantize pass: each pixel of the rectangle once */
		for (y = Y0; y < Y0 + RH; y++)
		{
			for (x = X0; x < X0 + RW; x++)
			{
				plane[y * W + x] = (unsigned char)mtl_retro_byte((float)retro_q(img, W, x, y, bits) / 255.0f);
			}
		}

		/* the box pass from the plane against the one pass's four quantizes */
		for (y = Y0; y < Y0 + RH; y++)
		{
			for (x = X0; x < X0 + RW; x++)
			{
				const unsigned hx = X0 + RW - 1, hy = Y0 + RH - 1;
				const unsigned nx = (x + 1 > hx) ? hx : x + 1, ny = (y + 1 > hy) ? hy : y + 1;
				const unsigned one = mtl_retro_box(retro_q(img, W, x, y, bits), retro_q(img, W, nx, y, bits),
						retro_q(img, W, x, ny, bits), retro_q(img, W, nx, ny, bits));
				const unsigned two = mtl_retro_box(plane[y * W + x], plane[y * W + nx], plane[ny * W + x],
						plane[ny * W + nx]);

				same &= one == two;
			}
		}
	}

	CHECK(same);
}

int
main(int argc, char **argv)
{
	if ((argc > 1) && !strcmp(argv[1], "--names"))
	{
		return check_names(argc, argv);
	}

	test_scales_line();
	test_pres_decide();
	test_pres_overlay();
	test_pres_rtprimary_fx();
	test_pres_format();
	test_pres_fx_format();
	test_ab_overlay();
	test_ab_header();
	test_effect_overlaid();
	test_retro_math();
	test_retro_filter();
	test_retro_two_pass();

	test_decide();
	test_traces();
	test_format();
	test_table();
	test_step();

	printf("rm_rtgate_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
