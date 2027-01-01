/*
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * The host test of ref_metal's effect table (TASK179, AR-17): the order
 * every walk takes, each row's name and switch, the switches against the
 * hardware gate's table (rm_rtgate.c: one source, so neither can change
 * alone), the rule of the pipeline a 3D draw takes (rm_rtfx_pipe), and
 * what every walk calls: the rows' entries in that order, a NULL one
 * skipped, the first that says yes ending the walks that ask.
 * Built by tests/check-ref-metal.sh with rm_rtfx.c (RM_RTFX_HOST: the
 * rows' entry points are the recording stubs of rm_rtfx_host.h, so no
 * backend is linked) and rm_rtgate.c.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/local.h"
#include "../../src/client/refresh/metal/header/rm_gbuf.h"
#include "../../src/client/refresh/metal/header/rm_rtfx.h"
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

/*
 * the order: the direct light (it replaces the lightmap), the shadows, the AO, then the sun (it adds to the
 * AO's light), the water last (it reads the resolve)
 */
static void
test_order(void)
{
	static const int want[RM_RTFX_COUNT] = {
		RM_RTFX_DIRECT, RM_RTFX_MODELS, RM_RTFX_SHADOWS, RM_RTFX_AO, RM_RTFX_SUN, RM_RTFX_WATER, RM_RTFX_AIR
	};
	int seen[RM_RTFX_COUNT];
	int k;

	memset(seen, 0, sizeof(seen));

	for (k = 0; k < RM_RTFX_COUNT; k++)
	{
		CHECK(rm_rtfx_order[k] == want[k]);
		CHECK((rm_rtfx_order[k] >= 0) && (rm_rtfx_order[k] < RM_RTFX_COUNT));

		if ((rm_rtfx_order[k] >= 0) && (rm_rtfx_order[k] < RM_RTFX_COUNT))
		{
			seen[rm_rtfx_order[k]]++;
		}
	}

	for (k = 0; k < RM_RTFX_COUNT; k++)
	{
		CHECK(seen[k] == 1);
	}
}

/* each row's name and switch, and the ids out of range */
static void
test_rows(void)
{
	static const char *const name[RM_RTFX_COUNT] = { "shadows", "ao", "sun", "water", "direct", "models", "air" };
	static const char *const sw[RM_RTFX_COUNT] = {
		"r_rt_shadows", "r_rt_ao", "r_rt_sun", "r_rt_water", "r_rt_direct", "r_rt_direct", "r_rt_air"
	};
	int id;

	for (id = 0; id < RM_RTFX_COUNT; id++)
	{
		CHECK(rm_rtfx_name(id) && !strcmp(rm_rtfx_name(id), name[id]));
		CHECK(rm_rtfx_switch(id) && !strcmp(rm_rtfx_switch(id), sw[id]));
		CHECK(rm_rtfx_is_switch(sw[id]));
	}

	CHECK(rm_rtfx_name(-1) == NULL);
	CHECK(rm_rtfx_name(RM_RTFX_COUNT) == NULL);
	CHECK(rm_rtfx_switch(-1) == NULL);
	CHECK(rm_rtfx_switch(RM_RTFX_COUNT) == NULL);
	CHECK(!rm_rtfx_is_switch(NULL));
	CHECK(!rm_rtfx_is_switch(""));
	CHECK(!rm_rtfx_is_switch("r_rt_ao_show"));
	CHECK(!rm_rtfx_is_switch("r_rt_gbuffer"));
	/* TASK191 slice 2: the models' setting is no switch: they run under the direct light's */
	CHECK(!rm_rtfx_is_switch("r_rt_direct_models"));
}

/*
 * the gate's effect switches are the table's distinct switches (a row may share another's, TASK191's
 * models the direct light's): one changed without the other fails here
 */
static void
test_gate(void)
{
	int id, j, i, effect, n = 0, distinct = 0;
	const char *name;

	for (id = 0; id < RM_RTFX_COUNT; id++)
	{
		for (j = 0; (j < id) && strcmp(rm_rtfx_switch(j), rm_rtfx_switch(id)); j++)
		{
		}

		distinct += (j == id);
	}

	CHECK(distinct == RM_RTFX_COUNT - 1);

	/* TASK191 slice 2: the models' row shares the direct light's switch, and their own cvar is a setting */
	CHECK(!strcmp(rm_rtfx_switch(RM_RTFX_MODELS), rm_rtfx_switch(RM_RTFX_DIRECT)));
	i = rm_rtg_find("r_rt_direct_models");
	effect = 1;
	CHECK((i >= 0) && rm_rtg_cvar(i, &effect) && (effect == 0));

	for (id = 0; id < RM_RTFX_COUNT; id++)
	{
		i = rm_rtg_find(rm_rtfx_switch(id));
		effect = 0;
		CHECK(i >= 0);
		CHECK(rm_rtg_cvar(i, &effect) != NULL);
		CHECK(effect == 1);
	}

	for (i = 0; (name = rm_rtg_cvar(i, &effect)) != NULL; i++)
	{
		CHECK(effect == rm_rtfx_is_switch(name));
		n += effect;
	}

	CHECK(n == distinct);

	for (i = 0; (name = rm_rtg_effect(i)) != NULL; i++)
	{
		CHECK(rm_rtfx_is_switch(name));
	}

	CHECK(i == distinct);
}

static int fw_calls, fw_have;

static int
fw(rmb_rtfx_io_t *io)
{
	(void)io;
	fw_calls++;
	return fw_have;
}

/* the rule of rmb_gbuf_pipe3d: forward asked only for a blended world face in the forward pass */
static void
test_pipe(void)
{
	int p, s;

	for (s = 0; s <= 1; s++)
	{
		for (fw_have = 0; fw_have <= 1; fw_have++)
		{
			for (p = 0; p < RM_PIPE_3D_COUNT; p++)
			{
				fw_calls = 0;
				CHECK(rm_rtfx_pipe(RMB_GB_PASS_NONE, p, s, fw, NULL) == RM_RTFX_PIPE_STOCK);
				CHECK(rm_rtfx_pipe(RMB_GB_PASS_RASTER, p, s, fw, NULL) ==
					(s ? RM_RTFX_PIPE_RASTER_SURF : RM_RTFX_PIPE_RASTER));
				CHECK(rm_rtfx_pipe(RMB_GB_PASS_OTHER, p, s, fw, NULL) == RM_RTFX_PIPE_NONE);
				CHECK(fw_calls == 0);

				CHECK(rm_rtfx_pipe(RMB_GB_PASS_MOTION, p, s, fw, NULL) ==
					(((p == RM_PIPE_WORLD_TEXC_BLEND) && fw_have) ? RM_RTFX_PIPE_FORWARD : RM_RTFX_PIPE_MOTION));
				CHECK(fw_calls == (p == RM_PIPE_WORLD_TEXC_BLEND));
			}

			/* a pipe out of range takes none, whatever the pass, and asks nothing */
			fw_calls = 0;
			CHECK(rm_rtfx_pipe(RMB_GB_PASS_NONE, -1, s, fw, NULL) == RM_RTFX_PIPE_NONE);
			CHECK(rm_rtfx_pipe(RMB_GB_PASS_MOTION, RM_PIPE_3D_COUNT, s, fw, NULL) == RM_RTFX_PIPE_NONE);
			CHECK(rm_rtfx_pipe(RMB_GB_PASS_RASTER, -1, s, fw, NULL) == RM_RTFX_PIPE_NONE);
			CHECK(fw_calls == 0);
		}
	}

	/* the blended world face without a forward function: the motion pass's own */
	CHECK(rm_rtfx_pipe(RMB_GB_PASS_MOTION, RM_PIPE_WORLD_TEXC_BLEND, 0, NULL, NULL) == RM_RTFX_PIPE_MOTION);
}

/* the stubs' record (rm_rtfx_host.h, compiled into rm_rtfx.c) */
extern char rm_rtfx_host_log[1024];
extern const char *rm_rtfx_host_yes;

static void
said(const char *yes)
{
	rm_rtfx_host_log[0] = '\0';
	rm_rtfx_host_yes = yes;
}

/* the walk called exactly want, in that order */
#define CALLED(want) called(__LINE__, (want))

static void
called(int line, const char *want)
{
	checks++;

	if (strcmp(rm_rtfx_host_log, want))
	{
		failures++;
		printf("FAIL %s:%d: called \"%s\", not \"%s\"\n", __FILE__, line, rm_rtfx_host_log, want);
	}
}

/* a walk that asks (wanted, active, show_only, show_asked): every row while none says yes, up to the first that does */
static void
asks(const char *entry, int (*walk)(void))
{
	static const char *const name[RM_RTFX_COUNT] = { "direct", "models", "shadows", "ao", "sun", "water", "air" };
	char want[256], yes[96];
	int k, i;

	for (k = -1; k < RM_RTFX_COUNT; k++)
	{
		want[0] = '\0';

		for (i = 0; (i < RM_RTFX_COUNT) && ((k < 0) || (i <= k)); i++)
		{
			snprintf(want + strlen(want), sizeof(want) - strlen(want), "%s%s:%s", i ? " " : "", name[i], entry);
		}

		snprintf(yes, sizeof(yes), "%s:%s", (k < 0) ? "none" : name[k], entry);
		said(yes);
		CHECK(walk() == (k >= 0));
		CALLED(want);
	}

	/* every row says yes: the first only */
	snprintf(yes, sizeof(yes), "direct:%s models:%s shadows:%s ao:%s sun:%s water:%s air:%s", entry, entry, entry, entry,
			entry, entry, entry);
	snprintf(want, sizeof(want), "direct:%s", entry);
	said(yes);
	CHECK(walk() == 1);
	CALLED(want);
}

/*
 * Every walk calls the rows' entries in the order (direct, models, shadows, AO, sun,
 * water, air) and never one the table leaves NULL: the log holds exactly the
 * entries the table names. resolve and forward stop at the first entry
 * that draws; when none does they say no, and the caller takes the stock
 * resolve or the motion pipeline.
 */
static void
test_walks(void)
{
	int i;

	/* the backend's */
	said("");
	rm_rtfx_mark(NULL);
	CALLED("water:mark");

	said("");
	rm_rtfx_trace(NULL);
	CALLED("direct:trace models:trace shadows:trace ao:trace sun:trace air:trace");

	said("");
	CHECK(rm_rtfx_resolve(NULL) == 0);
	CALLED("shadows:resolve ao:resolve");

	/* the shadows' resolve draws first (with the AO's render stage in it when both are there, TASK61 slice 2) */
	said("shadows:resolve");
	CHECK(rm_rtfx_resolve(NULL) == 1);
	CALLED("shadows:resolve");

	/* the AO's render-stage resolve where the shadows draw none */
	said("ao:resolve");
	CHECK(rm_rtfx_resolve(NULL) == 1);
	CALLED("shadows:resolve ao:resolve");

	said("");
	rm_rtfx_show(NULL);
	CALLED("direct:show ao:show sun:show");

	said("");
	rm_rtfx_post(NULL);
	CALLED("water:post air:post");

	said("");
	CHECK(rm_rtfx_forward(NULL) == 0);
	CALLED("water:forward");

	said("water:forward");
	CHECK(rm_rtfx_forward(NULL) == 1);
	CALLED("water:forward");

	said("");
	rm_rtfx_bind(NULL);
	CALLED("water:bind");

	said("");
	rm_rtfx_view_end();
	CALLED("water:view_end");

	/* the scene's */
	said("");
	rm_rtfx_init(NULL);
	CALLED("direct:init models:init shadows:init ao:init sun:init water:init air:init");

	said("");
	rm_rtfx_shutdown();
	CALLED("direct:shutdown models:shutdown shadows:shutdown ao:shutdown sun:shutdown water:shutdown air:shutdown");

	said("");
	rm_rtfx_frame(NULL, 0);
	CALLED("direct:frame models:frame shadows:frame ao:frame sun:frame water:frame air:frame");

	said("");
	rm_rtfx_view(NULL);
	CALLED("direct:view models:view shadows:view ao:view sun:view water:view air:view");

	/* FIX362: after the resolve, the four effects with a stage line */
	said("");
	rm_rtfx_drawn();
	CALLED("shadows:drawn ao:drawn sun:drawn water:drawn");

	/* FIX519: before any frame, every row but the models' until one says yes */
	said("");
	CHECK(rm_rtfx_will(NULL) == 0);
	CALLED("direct:will shadows:will ao:will sun:will water:will air:will");
	said("shadows:will water:will");
	CHECK(rm_rtfx_will(NULL) == 1);
	CALLED("direct:will shadows:will");

	asks("wanted", rm_rtfx_wanted);

	/* TASK426: whether another effect is: every row but that one is asked, and its own yes does not count */
	for (i = 0; i < RM_RTFX_COUNT; i++)
	{
		char yes[32];
		int j;

		for (j = 0; j < RM_RTFX_COUNT; j++)
		{
			snprintf(yes, sizeof(yes), "%s:wanted", rm_rtfx_name(j));
			said(yes);
			CHECK(rm_rtfx_wanted_but(i) == (i != j));
			CHECK((strstr(rm_rtfx_host_log, yes) != NULL) == (i != j));
		}
	}

	asks("active", rm_rtfx_active);
	asks("show_only", rm_rtfx_show_only);
	asks("show_asked", rm_rtfx_show_asked);

	/* the pipeline rule over the forward walk: the water's forward decides the blended world face */
	said("water:forward");
	CHECK(rm_rtfx_pipe(RMB_GB_PASS_MOTION, RM_PIPE_WORLD_TEXC_BLEND, 0, rm_rtfx_forward, NULL) == RM_RTFX_PIPE_FORWARD);
	CALLED("water:forward");
	said("");
	CHECK(rm_rtfx_pipe(RMB_GB_PASS_MOTION, RM_PIPE_WORLD_TEXC_BLEND, 0, rm_rtfx_forward, NULL) == RM_RTFX_PIPE_MOTION);
	CALLED("water:forward");
}

int
main(void)
{
	test_order();
	test_rows();
	test_gate();
	test_pipe();
	test_walks();
	printf("rm_rtfx_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
