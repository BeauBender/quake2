/*
 * The host test of where the dlight shadows' queries run (TASK61 slice 1):
 * rm_rtg_stage, rm_rtg_stage_taken and rm_rtg_stage_format of rm_rtgate.c
 * (header/rm_rtgate.h).
 * Built and run by tests/check-ref-metal.sh with the system compiler, ASAN
 * and UBSAN where they exist, with rm_rtfx.c for the gate's table; no
 * Metal, no SDL, no game data. The check also builds it over scratch
 * mutants of the rule, each of which a case here must fail.
 *
 * The render stage runs only where it is asked for (r_rt_stage 1 or more),
 * the device's path is render-stage, the shadows trace at the render size,
 * RT7 does not accumulate the view and no development view is shown; the
 * default (r_rt_stage 0) is the compute dispatch on every device, so the
 * default frame is the compute path's.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_rtgate.h"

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

/* the stage and reason of one call */
static int
is(float asked, int path, unsigned div, int acc, int show, int stage, int why)
{
	int w = -1;
	const int s = rm_rtg_stage(asked, path, div, acc, show, &w);

	return (s == stage) && (w == why);
}

/* the default: r_rt_stage 0 is the compute dispatch on every path, whatever else holds */
static void
test_default(void)
{
	const int paths[] = { RM_RTG_NONE, RM_RTG_COMPUTE, RM_RTG_RENDER };
	int i;

	for (i = 0; i < 3; i++)
	{
		CHECK(is(0.0f, paths[i], 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
		CHECK(is(0.0f, paths[i], 2, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	}

	/* below 1 is not asked: 0.99, a negative value, -0 */
	CHECK(is(0.99f, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(-1.0f, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(-0.0f, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	/* a value that is not finite is 0 */
	CHECK(is(NAN, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(INFINITY, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(-INFINITY, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
}

/* asked, on a render-stage device, configuration C (scale 1, no accumulation, no view): the render stage */
static void
test_render(void)
{
	int w = -1;

	CHECK(is(1.0f, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	/* any value from 1 up asks for it */
	CHECK(is(2.0f, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(is(1.5f, RM_RTG_RENDER, 1, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	/* why may be NULL */
	CHECK(rm_rtg_stage(1.0f, RM_RTG_RENDER, 1, 0, 0, NULL) == RM_RTG_STAGE_RENDER);
	CHECK(rm_rtg_stage(0.0f, RM_RTG_RENDER, 1, 0, 0, NULL) == RM_RTG_STAGE_COMPUTE);
	/* the gate's own decision for an apple9 device with both flags */
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 9) - 1u, 1, 1);

		CHECK(rm_rtg_stage(1.0f, g.path, 1, 0, 0, &w) == RM_RTG_STAGE_RENDER);
		CHECK(w == RM_RTG_STAGE_WHY_OK);
	}
}

/* asked, but a condition fails: the compute dispatch, with the first that fails */
static void
test_fallbacks(void)
{
	/* the device: apple6 to apple8 (and apple9 without supportsRaytracingFromRender), and none */
	CHECK(is(1.0f, RM_RTG_COMPUTE, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(is(1.0f, RM_RTG_NONE, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(is(1.0f, 99, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 9) - 1u, 1, 0);

		CHECK(is(1.0f, g.path, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	}
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 7) - 1u, 1, 0);

		CHECK(is(1.0f, g.path, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	}
	/* the scale: a divisor above 1 (option E's 1/2 and below), and 0, which is not the render size */
	CHECK(is(1.0f, RM_RTG_RENDER, 2, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is(1.0f, RM_RTG_RENDER, 4, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is(1.0f, RM_RTG_RENDER, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	/* RT7's accumulation, any value but 0 */
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL));
	CHECK(is(1.0f, RM_RTG_RENDER, 1, -1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL));
	/* a development view, any value but 0 */
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 0, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 0, 2, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));

	/* the order: the device before the scale, the scale before RT7, RT7 before the view */
	CHECK(is(1.0f, RM_RTG_COMPUTE, 2, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(is(1.0f, RM_RTG_RENDER, 2, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL));
}

/* the back end's answer: the render stage only when it took it; a refusal is the compute dispatch, why PIPE */
static int
taken_is(int stage, int why_in, int ready, int want, int why_want)
{
	int w = why_in;

	return (rm_rtg_stage_taken(stage, ready, &w) == want) && (w == why_want);
}

static void
test_taken(void)
{
	static const int whys[] = { RM_RTG_STAGE_WHY_OFF, RM_RTG_STAGE_WHY_DEVICE, RM_RTG_STAGE_WHY_SCALE,
		RM_RTG_STAGE_WHY_TEMPORAL, RM_RTG_STAGE_WHY_SHOW };
	int i, r;

	/* asked and taken */
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	/* asked and not taken: the compute dispatch, with the back end's reason */
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PIPE));
	/* not asked: the compute dispatch with the rule's reason, whatever the back end says */
	for (i = 0; i < 5; i++)
		for (r = 0; r <= 1; r++)
		{
			CHECK(taken_is(RM_RTG_STAGE_COMPUTE, whys[i], r, RM_RTG_STAGE_COMPUTE, whys[i]));
		}
	/* why may be NULL */
	CHECK(rm_rtg_stage_taken(RM_RTG_STAGE_RENDER, 1, NULL) == RM_RTG_STAGE_RENDER);
	CHECK(rm_rtg_stage_taken(RM_RTG_STAGE_RENDER, 0, NULL) == RM_RTG_STAGE_COMPUTE);
	CHECK(rm_rtg_stage_taken(RM_RTG_STAGE_COMPUTE, 1, NULL) == RM_RTG_STAGE_COMPUTE);
	/* a refused render stage prints a compute line with the back end's reason, never the render line */
	{
		char line[256];
		int w = RM_RTG_STAGE_WHY_OK;
		const int s = rm_rtg_stage_taken(rm_rtg_stage(1.0f, RM_RTG_RENDER, 1, 0, 0, &w), 0, &w);

		CHECK(rm_rtg_stage_format(s, w, line, sizeof(line)) &&
			!strcmp(line, "ref_metal: rt shadows: compute dispatch (r_rt_stage 1: the render-stage resolve could not be made; "
				"the reason is on stderr)"));
	}
}

static int
fmt_is(int stage, int why, const char *want)
{
	char buf[256];

	return rm_rtg_stage_format(stage, why, buf, sizeof(buf)) && !strcmp(buf, want);
}

static void
test_format(void)
{
	char buf[16];

	CHECK(fmt_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK,
		"ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve"));
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, "ref_metal: rt shadows: compute dispatch (r_rt_stage 0)"));
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE,
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: no render-stage ray tracing on this device (apple9 and supportsRaytracingFromRender))"));
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE,
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: r_rt_shadows_scale below 1 traces in the compute pass)"));
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL,
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: r_rt_temporal accumulates in the compute pass)"));
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW,
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: r_rt_shadows_show is drawn from the compute pass)"));
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PIPE,
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: the render-stage resolve could not be made; the reason is on stderr)"));
	/* the render line only for the render stage: a render answer with a reason is not one */
	CHECK(!fmt_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_PIPE,
		"ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve"));

	/* every pair the rule returns has its line */
	{
		static const float asks[] = { 0.0f, 1.0f };
		int a, p, d, acc, sh;

		for (a = 0; a < 2; a++)
			for (p = RM_RTG_NONE; p <= RM_RTG_RENDER; p++)
				for (d = 1; d <= 2; d++)
					for (acc = 0; acc <= 1; acc++)
						for (sh = 0; sh <= 1; sh++)
						{
							char line[256];
							int w = -1;
							const int s = rm_rtg_stage(asks[a], p, (unsigned)d, acc, sh, &w);

							CHECK(rm_rtg_stage_format(s, w, line, sizeof(line)) && !strncmp(line, "ref_metal: rt shadows: ", 23));
						}
	}

	/* a line that does not fit: 0 and buf empty; len 0 writes nothing */
	buf[0] = 'x';
	CHECK(!rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, buf, sizeof(buf)) && (buf[0] == '\0'));
	buf[0] = 'x';
	CHECK(!rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, buf, 0) && (buf[0] == 'x'));
}

/* the cvar is in the gate's table, a setting: the gate never forces it to 0 */
static void
test_table(void)
{
	int effect = -1;
	const int i = rm_rtg_find("r_rt_stage");

	CHECK(i >= 0);
	CHECK(rm_rtg_cvar(i, &effect) && !strcmp(rm_rtg_cvar(i, &effect), "r_rt_stage") && (effect == 0));
}

int
main(void)
{
	test_default();
	test_render();
	test_fallbacks();
	test_taken();
	test_format();
	test_table();

	printf("rm_rtstage_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
