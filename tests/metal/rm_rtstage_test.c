/*
 * The host test of where the dlight shadows' queries run (TASK61 slice 1)
 * and the AO's (slice 2): rm_rtg_stage, rm_rtg_stage_ao,
 * rm_rtg_stage_taken, rm_rtg_stage_format and rm_rtg_stage_ao_format of
 * rm_rtgate.c (header/rm_rtgate.h).
 * Built and run by tests/check-ref-metal.sh with the system compiler, ASAN
 * and UBSAN where they exist, with rm_rtfx.c for the gate's table; no
 * Metal, no SDL, no game data. The check also builds it over scratch
 * mutants of the rule, each of which a case here must fail.
 *
 * The render stage runs only where it is asked for (r_rt_stage 1 or more),
 * the device's path is render-stage, the shadows trace at the render size,
 * and no development view is shown (slice 4: with RT7 on, the shadows read
 * r_rt_temporal 0 there, rm_rtg_stage_hist); the
 * default (r_rt_stage 0) is the compute dispatch on every device, so the
 * default frame is the compute path's. The AO's rule adds its denoiser,
 * RT7, its view, the sun and the shadows' compute resolve to the request,
 * the device and the scale. TASK25: the water's rule adds nothing to
 * those three, the sun's RT7 alone.
 *
 * Slice 3 (option E): below scale 1 the render stage is the stage's own
 * pass at the effect size, so a divisor of 1, 2 or 3 is the render stage's
 * and only one outside them (0, 4) is refused for the scale. The AO's sun
 * and shadows conditions hold at divisor 1 alone: below it the pass's
 * upsample writes the AO's light texture before either reads it.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_rtgate.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_rtao_math.h"

/* the effect scales' largest divisor as text: the scale reason's range must name it (review N3) */
#define DIV_STR1(x) #x
#define DIV_STR2(x) DIV_STR1(x)
#define DIV_MAX_STR DIV_STR2(MTL_RTAO_DIV_MAX)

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

static int fmt_is(int stage, int why, const char *want);

/* the stage and reason of one call */
static int
is(float asked, int path, unsigned div, int show, int stage, int why)
{
	int w = -1;
	const int s = rm_rtg_stage(asked, path, div, show, &w);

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
		CHECK(is(0.0f, paths[i], 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
		CHECK(is(0.0f, paths[i], 2, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	}

	/* below 1 is not asked: 0.99, a negative value, -0 */
	CHECK(is(0.99f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(-1.0f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(-0.0f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	/* a value that is not finite is 0 */
	CHECK(is(NAN, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(INFINITY, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(is(-INFINITY, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
}

/* asked, on a render-stage device, configuration C (scale 1, no accumulation, no view): the render stage */
static void
test_render(void)
{
	int w = -1;

	CHECK(is(1.0f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	/* any value from 1 up asks for it */
	CHECK(is(2.0f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(is(1.5f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	/* why may be NULL */
	CHECK(rm_rtg_stage(1.0f, RM_RTG_RENDER, 1, 0, NULL) == RM_RTG_STAGE_RENDER);
	CHECK(rm_rtg_stage(0.0f, RM_RTG_RENDER, 1, 0, NULL) == RM_RTG_STAGE_COMPUTE);
	/* the gate's own decision for an apple9 device with both flags */
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 9) - 1u, 1, 1);

		CHECK(rm_rtg_stage(1.0f, g.path, 1, 0, &w) == RM_RTG_STAGE_RENDER);
		CHECK(w == RM_RTG_STAGE_WHY_OK);
	}
}

/* asked, but a condition fails: the compute dispatch, with the first that fails */
static void
test_fallbacks(void)
{
	/* the device: apple6 to apple8 (and apple9 without supportsRaytracingFromRender), and none */
	CHECK(is(1.0f, RM_RTG_COMPUTE, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(is(1.0f, RM_RTG_NONE, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(is(1.0f, 99, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 9) - 1u, 1, 0);

		CHECK(is(1.0f, g.path, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	}
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 7) - 1u, 1, 0);

		CHECK(is(1.0f, g.path, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	}
	/*
	 * the scale (slice 3): option E's 1/2 and 1/3 are the render stage's pass at the effect size (scaleold's
	 * line); a divisor outside 1 to 3 is refused, above (scaledrop's) and 0 (scalezero's)
	 */
	CHECK(is(1.0f, RM_RTG_RENDER, 2, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(is(1.0f, RM_RTG_RENDER, 3, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(is(1.0f, RM_RTG_RENDER, 4, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is(1.0f, RM_RTG_RENDER, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is(1.0f, RM_RTG_RENDER, 0xffffffffu, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	/* a development view, any value but 0 */
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 2, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));

	/* the order: the device before the scale, the scale before the view (slice 4: RT7 is no condition of the shadows') */
	CHECK(is(1.0f, RM_RTG_COMPUTE, 2, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(is(1.0f, RM_RTG_RENDER, 4, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	/* slice 3: below scale 1, the view still goes to the compute pass */
	CHECK(is(1.0f, RM_RTG_RENDER, 2, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	CHECK(is(1.0f, RM_RTG_RENDER, 3, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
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
	/* asked and not taken: the compute dispatch (readydrop's line), with the back end's reason (pipewhy's) */
	CHECK(rm_rtg_stage_taken(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_READY_NO, NULL) == RM_RTG_STAGE_COMPUTE);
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
		const int s = rm_rtg_stage_taken(rm_rtg_stage(1.0f, RM_RTG_RENDER, 1, 0, &w), 0, &w);

		CHECK(rm_rtg_stage_format(s, w, 1, line, sizeof(line)) &&
			!strcmp(line, "ref_metal: rt shadows: compute dispatch (r_rt_stage 1: the render-stage resolve could not be made; "
				"the reason is on stderr)"));
	}
}

/*
 * Slice 2 (review note 2b): a closed pass is its own reason, not the
 * pipeline's (whose reason goes to stderr, where a closed pass says nothing)
 */
static void
test_closed(void)
{
	char line[256];
	int w = RM_RTG_STAGE_WHY_OK;
	int s;

	/* closedwhy's line */
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, RM_RTG_STAGE_READY_CLOSED, RM_RTG_STAGE_COMPUTE,
		RM_RTG_STAGE_WHY_CLOSED));
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, RM_RTG_STAGE_READY_NO, RM_RTG_STAGE_COMPUTE,
		RM_RTG_STAGE_WHY_PIPE));
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, RM_RTG_STAGE_READY_YES, RM_RTG_STAGE_RENDER,
		RM_RTG_STAGE_WHY_OK));
	/* slice 3: the pass at the effect size could not be made, its own reason (passwhy's line) */
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, RM_RTG_STAGE_READY_PASS, RM_RTG_STAGE_COMPUTE,
		RM_RTG_STAGE_WHY_PASS));
	CHECK(taken_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, RM_RTG_STAGE_READY_PASS, RM_RTG_STAGE_COMPUTE,
		RM_RTG_STAGE_WHY_OFF));
	/* an answer the back end never gives is not the render stage */
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 4, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PIPE));
	CHECK(taken_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, -1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PIPE));
	/* not asked: the rule's reason stays, closed or not */
	CHECK(taken_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, RM_RTG_STAGE_READY_CLOSED, RM_RTG_STAGE_COMPUTE,
		RM_RTG_STAGE_WHY_OFF));

	s = rm_rtg_stage_taken(rm_rtg_stage(1.0f, RM_RTG_RENDER, 1, 0, &w), RM_RTG_STAGE_READY_CLOSED, &w);
	CHECK(rm_rtg_stage_format(s, w, 1, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt shadows: compute dispatch (r_rt_stage 1: the pass is not open)"));
	w = RM_RTG_STAGE_WHY_OK;
	s = rm_rtg_stage_taken(rm_rtg_stage_ao(1.0f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, &w), RM_RTG_STAGE_READY_CLOSED, &w);
	CHECK(rm_rtg_stage_ao_format(s, w, 1, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt ao: compute dispatch (r_rt_stage 1: the pass is not open)"));
	/* slice 3: the pass at the effect size refused, each effect's line with its reason */
	w = RM_RTG_STAGE_WHY_OK;
	s = rm_rtg_stage_taken(rm_rtg_stage(1.0f, RM_RTG_RENDER, 2, 0, &w), RM_RTG_STAGE_READY_PASS, &w);
	CHECK(rm_rtg_stage_format(s, w, 2, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt shadows: compute dispatch (r_rt_stage 1: the render-stage pass at the effect size "
			"could not be made; the reason is on stderr)"));
	w = RM_RTG_STAGE_WHY_OK;
	s = rm_rtg_stage_taken(rm_rtg_stage_ao(1.0f, RM_RTG_RENDER, 2, 0, 0, 0, 0, 0, &w), RM_RTG_STAGE_READY_PASS, &w);
	CHECK(rm_rtg_stage_ao_format(s, w, 2, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt ao: compute dispatch (r_rt_stage 1: the render-stage pass at the effect size "
			"could not be made; the reason is on stderr)"));
}

/* the AO's stage and reason of one call */
static int
ao_is(float asked, int path, unsigned div, int dn, int acc, int show, int sun, int rts, int stage, int why)
{
	int w = -1;
	const int s = rm_rtg_stage_ao(asked, path, div, dn, acc, show, sun, rts, &w);

	return (s == stage) && (w == why);
}

/* the AO's default: r_rt_stage 0 is the compute dispatch on every path, whatever else holds */
static void
test_ao_default(void)
{
	const int paths[] = { RM_RTG_NONE, RM_RTG_COMPUTE, RM_RTG_RENDER };
	int i;

	/* the request (aoaskdrop's line) */
	CHECK(ao_is(0.0f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));

	for (i = 0; i < 3; i++)
	{
		CHECK(ao_is(0.0f, paths[i], 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
		CHECK(ao_is(0.0f, paths[i], 2, 1, 1, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	}

	CHECK(ao_is(0.99f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(ao_is(NAN, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
	CHECK(ao_is(INFINITY, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
}

/* asked, on a render-stage device, at scale 1 with none of the AO's conditions: the render stage */
static void
test_ao_render(void)
{
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(ao_is(2.0f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(rm_rtg_stage_ao(1.0f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, NULL) == RM_RTG_STAGE_RENDER);
	CHECK(rm_rtg_stage_ao(0.0f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 0, NULL) == RM_RTG_STAGE_COMPUTE);
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 9) - 1u, 1, 1);

		CHECK(ao_is(1.0f, g.path, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	}
}

/* asked, but one of the AO's conditions fails: the compute dispatch, each condition on a line of its own */
static void
test_ao_fallbacks(void)
{
	/* the device (aopathdrop) */
	CHECK(ao_is(1.0f, RM_RTG_COMPUTE, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	/* the scale: a divisor outside 1 to 3 (aoscaledrop: above; 0 below); slice 3: 2 and 3 are the pass's */
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 4, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 2, 0, 0, 0, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	/* the AO's denoiser (dndrop) */
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 1, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DENOISE));
	/* RT7's accumulation of the AO (aoaccdrop) */
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 1, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL));
	/* r_rt_ao_show (aoshowdrop) */
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	/* the sun's compute pass adds to the AO's light (sundrop) */
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 0, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SUN));
	/* the shadows' compute resolve reads the AO's light (rtsdrop) */
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 0, 0, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHADOWS));

	/* more values of each */
	CHECK(ao_is(1.0f, RM_RTG_NONE, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 3, 0, 0, 0, 0, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 0, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 0xffffffffu, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	/*
	 * slice 3: below scale 1 the pass's upsample writes the AO's light texture before the sun adds to it
	 * (sundiv's line) and before the shadows' compute resolve reads it (rtsdiv's); the denoiser, RT7 and
	 * the view still go to the compute pass
	 */
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 2, 0, 0, 0, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 2, 0, 0, 0, 0, 1, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 3, 0, 0, 0, 1, 1, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 2, 1, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DENOISE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 2, 0, 1, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 3, 0, 0, 1, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 2, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	{
		const rm_rtg_t g = rm_rtg_decide((1u << 9) - 1u, 1, 0);

		CHECK(ao_is(1.0f, g.path, 1, 0, 0, 0, 0, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	}

	/* the order: device, scale, denoiser, RT7, view, sun, shadows */
	CHECK(ao_is(1.0f, RM_RTG_COMPUTE, 2, 1, 1, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 4, 1, 1, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 2, 1, 1, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DENOISE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 1, 1, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DENOISE));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 1, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 1, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW));
	CHECK(ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 0, 1, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SUN));
}

static int
ao_fmt_is(int stage, int why, const char *want)
{
	char buf[256];

	return rm_rtg_stage_ao_format(stage, why, 1, buf, sizeof(buf)) && !strcmp(buf, want);
}

static void
test_ao_format(void)
{
	char buf[16];

	CHECK(ao_fmt_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK,
		"ref_metal: rt ao: render stage (r_rt_stage 1): the queries in the lighting resolve"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, "ref_metal: rt ao: compute dispatch (r_rt_stage 0)"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: no render-stage ray tracing on this device (apple9 and supportsRaytracingFromRender))"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: r_rt_ao_scale's divisor is not 1 to " DIV_MAX_STR ")"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DENOISE,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: the AO's denoiser runs in the compute pass)"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: r_rt_temporal accumulates in the compute pass)"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: r_rt_ao_show is drawn from the compute pass)"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SUN,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: r_rt_sun adds its term to the AO's light before the lighting resolve)"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHADOWS,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: the shadows' compute resolve reads the AO's light)"));
	CHECK(ao_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PIPE,
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: the render-stage resolve could not be made; the reason is on stderr)"));
	CHECK(!ao_fmt_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_PIPE,
		"ref_metal: rt ao: render stage (r_rt_stage 1): the queries in the lighting resolve"));
	/* the shadows' line keeps its own scale and view */
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE,
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: r_rt_shadows_scale's divisor is not 1 to " DIV_MAX_STR ")"));
	CHECK(fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW,
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: r_rt_shadows_show is drawn from the compute pass)"));

	/* every pair the rule and the back end return has its line, with a reason where it is not the render stage */
	{
		int a, p, d, c, r;

		for (a = 0; a < 2; a++)
			for (p = RM_RTG_NONE; p <= RM_RTG_RENDER; p++)
				for (d = 0; d <= 4; d++)
					for (c = 0; c < 32; c++)
						for (r = RM_RTG_STAGE_READY_NO; r <= RM_RTG_STAGE_READY_PASS; r++)
						{
							char line[256];
							int w = -1;
							const int s = rm_rtg_stage_taken(rm_rtg_stage_ao((float)a, p, (unsigned)d, c & 1, (c >> 1) & 1,
								(c >> 2) & 1, (c >> 3) & 1, (c >> 4) & 1, &w), r, &w);

							CHECK(rm_rtg_stage_ao_format(s, w, (unsigned)d, line, sizeof(line)) && !strncmp(line, "ref_metal: rt ao: ", 18) &&
								!strstr(line, ": )"));
						}
	}

	buf[0] = 'x';
	CHECK(!rm_rtg_stage_ao_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, buf, sizeof(buf)) && (buf[0] == '\0'));
	buf[0] = 'x';
	CHECK(!rm_rtg_stage_ao_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, buf, 0) && (buf[0] == 'x'));
}

static int
fmt_is(int stage, int why, const char *want)
{
	char buf[256];

	return rm_rtg_stage_format(stage, why, 1, buf, sizeof(buf)) && !strcmp(buf, want);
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
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: r_rt_shadows_scale's divisor is not 1 to " DIV_MAX_STR ")"));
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
				for (d = 0; d <= 4; d++)
					for (acc = 0; acc <= 1; acc++)
						for (sh = 0; sh <= 1; sh++)
						{
							char line[256];
							int w = -1;
							const int s = rm_rtg_stage(asks[a], p, (unsigned)d, sh, &w);

							CHECK(rm_rtg_stage_rt7_format(s, w, (unsigned)d, acc, line, sizeof(line)) &&
								!strncmp(line, "ref_metal: rt shadows: ", 23) && !strstr(line, ": )"));
						}
	}

	/* a line that does not fit: 0 and buf empty; len 0 writes nothing */
	buf[0] = 'x';
	CHECK(!rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, buf, sizeof(buf)) && (buf[0] == '\0'));
	buf[0] = 'x';
	CHECK(!rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, buf, 0) && (buf[0] == 'x'));
}

/*
 * Slice 3: the render stage's line says where the queries ran: in the
 * lighting resolve at divisor 1, in a fragment pass at the effect size
 * below it (passline's line); a reason's line is the same at every divisor
 */
static void
test_pass_line(void)
{
	char line[256];
	unsigned d;

	CHECK(rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 2, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size"));
	CHECK(rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 3, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size"));
	CHECK(rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve"));
	CHECK(rm_rtg_stage_ao_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 2, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt ao: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size"));
	CHECK(rm_rtg_stage_ao_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, line, sizeof(line)) &&
		!strcmp(line, "ref_metal: rt ao: render stage (r_rt_stage 1): the queries in the lighting resolve"));

	for (d = 0; d <= 4; d++)
	{
		CHECK(rm_rtg_stage_format(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, d, line, sizeof(line)) &&
			!strcmp(line, "ref_metal: rt shadows: compute dispatch (r_rt_stage 0)"));
		CHECK(rm_rtg_stage_ao_format(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL, d, line, sizeof(line)) &&
			!strcmp(line, "ref_metal: rt ao: compute dispatch (r_rt_stage 1: r_rt_temporal accumulates in the compute pass)"));
	}
}

/*
 * Slice 3: a view's line is said again when its key changes. The default's
 * key is the same at every divisor, so r_rt_stage 0 says nothing at
 * start-up whatever the scales (keydrop's line: r_rt_ao_scale defaults to
 * 0.5); the render line's key changes with the divisor above 1 (keydiv's),
 * and each reason's is the same at every divisor.
 */
static void
test_key(void)
{
	const int dflt = RM_RTG_STAGE_COMPUTE * 16 + RM_RTG_STAGE_WHY_OFF;
	unsigned d;

	CHECK(rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, 2) == dflt);
	CHECK(rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, 3) == dflt);
	CHECK(rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, 1) == dflt);
	CHECK(rm_rtg_stage_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 2) !=
		rm_rtg_stage_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1));
	CHECK(rm_rtg_stage_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 2) ==
		rm_rtg_stage_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 3));
	CHECK(rm_rtg_stage_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1) != dflt);

	for (d = 0; d <= 4; d++)
	{
		CHECK(rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PASS, d) ==
			rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PASS, 1));
		CHECK(rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL, d) !=
			rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SHOW, d));
	}
}

/*
 * Slice 3: the shadows' queries are in the lighting resolve only on the
 * render stage at divisor 1 (rm_rtg_stage_in_resolve): below it their pass
 * feeds the stock upsample and the compute path's resolve draws them,
 * which reads the AO's light texture, so the AO's rule takes that as the
 * shadows' compute resolve and does not join it (inresdiv's and
 * inresstage's lines)
 */
static void
test_in_resolve(void)
{
	CHECK(rm_rtg_stage_in_resolve(RM_RTG_STAGE_RENDER, 1) == 1);
	CHECK(rm_rtg_stage_in_resolve(RM_RTG_STAGE_RENDER, 2) == 0);
	CHECK(rm_rtg_stage_in_resolve(RM_RTG_STAGE_RENDER, 3) == 0);
	CHECK(rm_rtg_stage_in_resolve(RM_RTG_STAGE_COMPUTE, 1) == 0);
	CHECK(rm_rtg_stage_in_resolve(RM_RTG_STAGE_NONE, 1) == 0);
	CHECK(rm_rtg_stage_in_resolve(RM_RTG_STAGE_COMPUTE, 2) == 0);
}

/*
 * Round 2 (review N1): no effect replaces the light before the AO while the
 * AO runs, so the AO's view line and its dispatch agree. The direct light
 * (with the models, which run only under it) is the one row before the AO
 * that replaces io->light, and it runs only under RT-primary (rm_rtdir_on,
 * tests/metal/rm_rtdir_test.c); RT-primary reads r_rt_ao as 0 whatever the
 * user set (here), so the AO is off (rm_rtao_on of 0, rm_rtao_test.c).
 */
static void
test_ao_light_unreplaced(void)
{
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_ao", 1.0f) == 0.0f);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_ao", 2.0f) == 0.0f);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_ao", -1.0f) == 0.0f);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_direct", 0.0f) == 1.0f);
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

/* review N3: the scale reason ends with the rule's range, 1 to MTL_RTAO_DIV_MAX, for both effects, and the
 * divisor just past it is refused for that reason (so the text and the condition move together) */
static void
test_scale_text(void)
{
	char buf[256];
	const char *tail = "divisor is not 1 to " DIV_MAX_STR ")";

	CHECK(rm_rtg_stage_format(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE, 1, buf, sizeof(buf)) &&
		(strstr(buf, tail) != NULL) && (strlen(strstr(buf, tail)) == strlen(tail)));
	CHECK(rm_rtg_stage_ao_format(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE, 1, buf, sizeof(buf)) &&
		(strstr(buf, tail) != NULL) && (strlen(strstr(buf, tail)) == strlen(tail)));
	CHECK(is(1.0f, RM_RTG_RENDER, MTL_RTAO_DIV_MAX, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(is(1.0f, RM_RTG_RENDER, MTL_RTAO_DIV_MAX + 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
}

/*
 * Slice 4: RT7 on the render stage, the design's reading (section 4: no
 * history reprojection for the shadows there). With r_rt_temporal above 0
 * the rule still takes the render stage (the old condition, accdrop's, is
 * gone), and the shadows keep RT7's history only off it (histdrop's and
 * histacc's lines); the line says the history is not used (rt7note's) and
 * is said again when that changes (rt7key's).
 */
static void
test_rt7(void)
{
	static const char *const resolve =
		"ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve; "
		"r_rt_temporal reads 0 for the shadows (no history on the render stage)";
	static const char *const pass =
		"ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size; "
		"r_rt_temporal reads 0 for the shadows (no history on the render stage)";
	char line[256];
	unsigned d;
	int st;

	/* the rule takes the render stage whatever r_rt_temporal is: it has no RT7 input now */
	CHECK(is(1.0f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
	CHECK(is(1.0f, RM_RTG_RENDER, 2, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));

	/* the history: kept on the compute path while RT7 is on (histacc's line), never on the render stage (histdrop's) */
	CHECK(rm_rtg_stage_hist(RM_RTG_STAGE_RENDER, 1) == 0);
	CHECK(rm_rtg_stage_hist(RM_RTG_STAGE_RENDER, 0) == 0);
	CHECK(rm_rtg_stage_hist(RM_RTG_STAGE_COMPUTE, 1) == 1);
	CHECK(rm_rtg_stage_hist(RM_RTG_STAGE_COMPUTE, 0) == 0);
	CHECK(rm_rtg_stage_hist(RM_RTG_STAGE_NONE, 0) == 0);
	CHECK(rm_rtg_stage_hist(RM_RTG_STAGE_COMPUTE, -1) == 1);
	/* the default (r_rt_stage 0, r_rt_temporal 0.9): the compute path keeps the history, as before this slice */
	{
		int w = -1;

		st = rm_rtg_stage_taken(rm_rtg_stage(0.0f, RM_RTG_RENDER, 1, 0, &w), RM_RTG_STAGE_READY_NO, &w);
		CHECK((st == RM_RTG_STAGE_COMPUTE) && (rm_rtg_stage_hist(st, 1) == 1));
		/* a refused render stage is the compute path, with its history */
		w = -1;
		st = rm_rtg_stage_taken(rm_rtg_stage(1.0f, RM_RTG_RENDER, 1, 0, &w), RM_RTG_STAGE_READY_NO, &w);
		CHECK((st == RM_RTG_STAGE_COMPUTE) && (rm_rtg_stage_hist(st, 1) == 1));
		w = -1;
		st = rm_rtg_stage_taken(rm_rtg_stage(1.0f, RM_RTG_RENDER, 1, 0, &w), RM_RTG_STAGE_READY_YES, &w);
		CHECK((st == RM_RTG_STAGE_RENDER) && (rm_rtg_stage_hist(st, 1) == 0));
	}

	/* the line: on the render stage with RT7 on, the history it does not use (rt7note's line) */
	CHECK(rm_rtg_stage_rt7_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, 1, line, sizeof(line)) &&
		!strcmp(line, resolve));
	CHECK(rm_rtg_stage_rt7_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 2, 1, line, sizeof(line)) &&
		!strcmp(line, pass));
	/* with RT7 off, and on the compute path, the line is rm_rtg_stage_format's */
	for (d = 0; d <= 4; d++)
	{
		static const int whys[] = { RM_RTG_STAGE_WHY_OFF, RM_RTG_STAGE_WHY_DEVICE, RM_RTG_STAGE_WHY_SCALE,
			RM_RTG_STAGE_WHY_SHOW, RM_RTG_STAGE_WHY_PIPE, RM_RTG_STAGE_WHY_CLOSED, RM_RTG_STAGE_WHY_PASS };
		char want[256];
		int i, r;

		CHECK(rm_rtg_stage_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, d, want, sizeof(want)) &&
			rm_rtg_stage_rt7_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, d, 0, line, sizeof(line)) && !strcmp(line, want));

		for (i = 0; i < (int)(sizeof(whys) / sizeof(whys[0])); i++)
			for (r = 0; r <= 1; r++)
			{
				CHECK(rm_rtg_stage_format(RM_RTG_STAGE_COMPUTE, whys[i], d, want, sizeof(want)) &&
					rm_rtg_stage_rt7_format(RM_RTG_STAGE_COMPUTE, whys[i], d, r, line, sizeof(line)) && !strcmp(line, want));
				/* the key: the compute path's is rm_rtg_stage_key's, RT7 on or off, so the default says nothing at start-up */
				CHECK(rm_rtg_stage_rt7_key(RM_RTG_STAGE_COMPUTE, whys[i], d, r) ==
					rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, whys[i], d));
			}

		/* on the render stage the key changes with RT7 (rt7key's line), and RT7 off is rm_rtg_stage_key's */
		CHECK(rm_rtg_stage_rt7_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, d, 1) !=
			rm_rtg_stage_rt7_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, d, 0));
		CHECK(rm_rtg_stage_rt7_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, d, 0) ==
			rm_rtg_stage_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, d));
	}
	/* RT7's key is not the divisor's: the four render lines have four keys */
	CHECK(rm_rtg_stage_rt7_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, 1) !=
		rm_rtg_stage_rt7_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 2, 0));
	CHECK(rm_rtg_stage_rt7_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, 1) !=
		rm_rtg_stage_rt7_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 2, 1));
	/* the longer line does not fit a short buffer: 0 and buf empty */
	line[0] = 'x';
	CHECK(!rm_rtg_stage_rt7_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, 1, line, strlen(resolve)) &&
		(line[0] == '\0'));
	CHECK(rm_rtg_stage_rt7_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1, 1, line, strlen(resolve) + 1));
}

/*
 * Slice 4: the T1 line. On apple7 and apple8 (and apple9 without
 * supportsRaytracingFromRender) the gate's path is the compute path, and
 * r_rt_stage 1 says so for each effect: the compute dispatch with the
 * device's reason, whatever the scale or RT7, and the shadows keep RT7's
 * history there.
 */
static void
test_t1(void)
{
	static const char *const want =
		"ref_metal: rt shadows: compute dispatch (r_rt_stage 1: no render-stage ray tracing on this device "
		"(apple9 and supportsRaytracingFromRender))";
	static const char *const want_ao =
		"ref_metal: rt ao: compute dispatch (r_rt_stage 1: no render-stage ray tracing on this device "
		"(apple9 and supportsRaytracingFromRender))";
	const unsigned fams[] = { (1u << 7) - 1u, (1u << 8) - 1u, (1u << 9) - 1u };
	int f, d, r;

	for (f = 0; f < 3; f++)
	{
		/* apple7 and apple8 with both flags; apple9 without the render flag */
		const rm_rtg_t g = rm_rtg_decide(fams[f], 1, (f < 2) ? 1 : 0);

		CHECK(g.path == RM_RTG_COMPUTE);

		for (d = 1; d <= 3; d++)
			for (r = 0; r <= 1; r++)
			{
				char line[256];
				int w = -1, s;

				s = rm_rtg_stage_taken(rm_rtg_stage(1.0f, g.path, (unsigned)d, 0, &w), RM_RTG_STAGE_READY_NO, &w);
				CHECK((s == RM_RTG_STAGE_COMPUTE) && (w == RM_RTG_STAGE_WHY_DEVICE) && (rm_rtg_stage_hist(s, r) == r));
				CHECK(rm_rtg_stage_rt7_format(s, w, (unsigned)d, r, line, sizeof(line)) && !strcmp(line, want));
				w = -1;
				s = rm_rtg_stage_taken(rm_rtg_stage_ao(1.0f, g.path, (unsigned)d, 0, r, 0, 0, 0, &w), RM_RTG_STAGE_READY_NO, &w);
				CHECK((s == RM_RTG_STAGE_COMPUTE) && (w == RM_RTG_STAGE_WHY_DEVICE));
				CHECK(rm_rtg_stage_ao_format(s, w, (unsigned)d, line, sizeof(line)) && !strcmp(line, want_ao));
			}
	}
}

/* TASK25: 1 when the water's rule gives stage and why */
static int
is_water(float asked, int path, unsigned div, int stage, int why)
{
	int w = -1;
	const int s = rm_rtg_stage_water(asked, path, div, &w);

	return (s == stage) && (w == why);
}

/* TASK25: the water's line for a stage, reason and divisor is want */
static int
water_fmt_is(int stage, int why, const char *want)
{
	char line[256];

	return rm_rtg_stage_water_format(stage, why, line, sizeof(line)) && !strcmp(line, want);
}

/*
 * TASK25: the water's rule (rm_rtg_stage_water): the request, the device
 * and the divisor, and nothing else; its line, whose render stage is a
 * fragment pass at the effect size at every divisor (the trace reads the
 * resolved picture, so it cannot run in the resolve); what the back end
 * refused.
 */
static void
test_water(void)
{
	static const char *const device =
		"ref_metal: rt water: compute dispatch (r_rt_stage 1: no render-stage ray tracing on this device "
		"(apple9 and supportsRaytracingFromRender))";
	char line[256];
	unsigned d;
	int w;

	for (d = 1; d <= MTL_RTAO_DIV_MAX; d++)
	{
		/* not asked: the default, below 1 and a value that is not finite */
		CHECK(is_water(0.0f, RM_RTG_RENDER, d, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
		CHECK(is_water(0.99f, RM_RTG_RENDER, d, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
		CHECK(is_water(NAN, RM_RTG_RENDER, d, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
		/* asked: the render stage on its device alone */
		CHECK(is_water(1.0f, RM_RTG_RENDER, d, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
		CHECK(is_water(1.0f, RM_RTG_COMPUTE, d, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
		CHECK(is_water(1.0f, RM_RTG_NONE, d, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
	}

	/* a divisor r_rt_water_scale never gives */
	CHECK(is_water(1.0f, RM_RTG_RENDER, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is_water(1.0f, RM_RTG_RENDER, MTL_RTAO_DIV_MAX + 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(rm_rtg_stage_water(1.0f, RM_RTG_RENDER, 1, NULL) == RM_RTG_STAGE_RENDER);

	CHECK(water_fmt_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK,
			"ref_metal: rt water: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size"));
	CHECK(water_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, "ref_metal: rt water: compute dispatch (r_rt_stage 0)"));
	CHECK(water_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE, device));
	CHECK(water_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE,
			"ref_metal: rt water: compute dispatch (r_rt_stage 1: r_rt_water_scale's divisor is not 1 to " DIV_MAX_STR ")"));
	CHECK(!rm_rtg_stage_water_format(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, line, 0));

	/* the back end refused the pass: the line is the compute dispatch's, with the pass's reason */
	w = -1;
	CHECK(rm_rtg_stage_taken(rm_rtg_stage_water(1.0f, RM_RTG_RENDER, 2, &w), RM_RTG_STAGE_READY_PASS, &w) == RM_RTG_STAGE_COMPUTE);
	CHECK(water_fmt_is(RM_RTG_STAGE_COMPUTE, w, "ref_metal: rt water: compute dispatch (r_rt_stage 1: the render-stage pass "
			"at the effect size could not be made; the reason is on stderr)"));
}

/* TASK25 slice 2: 1 when the sun's rule gives stage and why */
static int
is_sun(float asked, int path, unsigned div, int acc, int stage, int why)
{
	int w = -1;
	const int s = rm_rtg_stage_sun(asked, path, div, acc, &w);

	return (s == stage) && (w == why);
}

static int
sun_fmt_is(int stage, int why, const char *want)
{
	char line[256];

	return rm_rtg_stage_sun_format(stage, why, line, sizeof(line)) && !strcmp(line, want);
}

/*
 * TASK25 slice 2: the sun's rule (rm_rtg_stage_sun): the request, the
 * device, the divisor and RT7's accumulation, in that order; its line,
 * whose render stage is a fragment pass at every divisor; what the back
 * end refused; and the AO's rule beside it: with the sun on, the AO goes
 * to the compute dispatch at divisor 1 alone, whichever stage the sun
 * takes, since the sun's pass reads the AO's light before the resolve.
 */
static void
test_sun(void)
{
	unsigned d;
	int acc, w;

	for (d = 1; d <= MTL_RTAO_DIV_MAX; d++)
	{
		for (acc = 0; acc <= 1; acc++)
		{
			/* not asked: the default, below 1 and a value that is not finite */
			CHECK(is_sun(0.0f, RM_RTG_RENDER, d, acc, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
			CHECK(is_sun(0.99f, RM_RTG_RENDER, d, acc, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
			CHECK(is_sun(NAN, RM_RTG_RENDER, d, acc, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF));
			/* asked, on another device */
			CHECK(is_sun(1.0f, RM_RTG_COMPUTE, d, acc, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
			CHECK(is_sun(1.0f, RM_RTG_NONE, d, acc, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE));
		}

		/* asked, on its device: the render stage, but while RT7 accumulates */
		CHECK(is_sun(1.0f, RM_RTG_RENDER, d, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
		CHECK(is_sun(1.0f, RM_RTG_RENDER, d, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL));
	}

	/* a divisor r_rt_sun_scale never gives, named before RT7 */
	CHECK(is_sun(1.0f, RM_RTG_RENDER, 0, 1, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(is_sun(1.0f, RM_RTG_RENDER, MTL_RTAO_DIV_MAX + 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE));
	CHECK(rm_rtg_stage_sun(1.0f, RM_RTG_RENDER, 1, 0, NULL) == RM_RTG_STAGE_RENDER);
	CHECK(rm_rtg_stage_sun(1.0f, RM_RTG_RENDER, 1, 1, NULL) == RM_RTG_STAGE_COMPUTE);

	CHECK(sun_fmt_is(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK,
			"ref_metal: rt sun: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size"));
	CHECK(sun_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, "ref_metal: rt sun: compute dispatch (r_rt_stage 0)"));
	CHECK(sun_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_DEVICE, "ref_metal: rt sun: compute dispatch (r_rt_stage 1: "
			"no render-stage ray tracing on this device (apple9 and supportsRaytracingFromRender))"));
	CHECK(sun_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SCALE,
			"ref_metal: rt sun: compute dispatch (r_rt_stage 1: r_rt_sun_scale's divisor is not 1 to " DIV_MAX_STR ")"));
	CHECK(sun_fmt_is(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_TEMPORAL,
			"ref_metal: rt sun: compute dispatch (r_rt_stage 1: r_rt_temporal accumulates in the compute pass)"));

	/* the back end refused the pass, or is not open: the compute dispatch's line, with that reason */
	w = -1;
	CHECK(rm_rtg_stage_taken(rm_rtg_stage_sun(1.0f, RM_RTG_RENDER, 2, 0, &w), RM_RTG_STAGE_READY_PASS, &w) == RM_RTG_STAGE_COMPUTE);
	CHECK(sun_fmt_is(RM_RTG_STAGE_COMPUTE, w, "ref_metal: rt sun: compute dispatch (r_rt_stage 1: the render-stage pass "
			"at the effect size could not be made; the reason is on stderr)"));
	w = -1;
	CHECK(rm_rtg_stage_taken(rm_rtg_stage_sun(1.0f, RM_RTG_RENDER, 1, 0, &w), RM_RTG_STAGE_READY_CLOSED, &w) == RM_RTG_STAGE_COMPUTE);
	CHECK(sun_fmt_is(RM_RTG_STAGE_COMPUTE, w, "ref_metal: rt sun: compute dispatch (r_rt_stage 1: the pass is not open)"));

	/* the two effects together, the sun on the render stage: the AO joins it below divisor 1, not at it */
	CHECK(is_sun(1.0f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK) &&
		ao_is(1.0f, RM_RTG_RENDER, 1, 0, 0, 0, 1, 0, RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_SUN));
	CHECK(is_sun(1.0f, RM_RTG_RENDER, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK) &&
		ao_is(1.0f, RM_RTG_RENDER, 2, 0, 0, 0, 1, 0, RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK));
}

/* FIX362: the line once the view is resolved: at a key not said yet, and on the render stage only where the pass drew */
static void
test_due(void)
{
	const int off = rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, 1);
	const int rs = rm_rtg_stage_key(RM_RTG_STAGE_RENDER, RM_RTG_STAGE_WHY_OK, 1);
	const int pass = rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_PASS, 1);

	CHECK(rm_rtg_stage_due(RM_RTG_STAGE_RENDER, 1, rs, off));
	CHECK(!rm_rtg_stage_due(RM_RTG_STAGE_RENDER, 1, rs, rs));       /* once */
	CHECK(!rm_rtg_stage_due(RM_RTG_STAGE_RENDER, 0, rs, off));      /* taken, and another path ran in its place */
	CHECK(!rm_rtg_stage_due(RM_RTG_STAGE_RENDER, 0, rs, rs));
	CHECK(rm_rtg_stage_due(RM_RTG_STAGE_COMPUTE, 0, pass, rs));     /* the dispatch's needs no pass */
	CHECK(rm_rtg_stage_due(RM_RTG_STAGE_COMPUTE, 0, pass, off));
	CHECK(!rm_rtg_stage_due(RM_RTG_STAGE_COMPUTE, 0, off, off));    /* the default says nothing */
}

int
main(void)
{
	test_default();
	test_render();
	test_fallbacks();
	test_taken();
	test_closed();
	test_format();
	test_scale_text();
	test_ao_default();
	test_ao_render();
	test_ao_fallbacks();
	test_ao_format();
	test_ao_light_unreplaced();
	test_pass_line();
	test_key();
	test_in_resolve();
	test_table();
	test_rt7();
	test_t1();
	test_water();
	test_sun();
	test_due();

	printf("rm_rtstage_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
