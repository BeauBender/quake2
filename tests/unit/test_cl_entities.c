/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The BFG ball's light ramp in CL_AddPacketEntities
 * (src/client/cl_entities.c): the animation frame the server sends picks
 * the light intensity from a six-entry table, and a frame outside the
 * table gets no ramp light instead of a read past the table (a global
 * the address sanitizer watches).
 *
 * =======================================================================
 */

#include <limits.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "stub_client.h"

/* Public in cl_entities.c; cl_main.c declares it locally the same way. */
void CL_AddPacketEntities(frame_t *frame);

#define ENT_NUM 5

/* Runs a frame with one BFG ball at the given animation frame. */
static void
add_bfg_ball(int animframe)
{
	frame_t frame;

	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&frame, 0, sizeof(frame));
	CL_AllocEntity(ENT_NUM);

	memset(&cl_parse_entities[0], 0, sizeof(cl_parse_entities[0]));
	cl_parse_entities[0].number = ENT_NUM;
	cl_parse_entities[0].modelindex = 1;
	cl_parse_entities[0].effects = EF_BFG;
	cl_parse_entities[0].frame = animframe;

	frame.num_entities = 1;
	frame.parse_entities = 0;

	memset(&stub_calls, 0, sizeof(stub_calls));
	CL_AddPacketEntities(&frame);
}

/* Every frame of the table gets its own ramp light. */
TEST(cl_bfg_ramp_inside_table)
{
	static const int ramp[6] = {300, 400, 600, 300, 150, 75};
	int i;

	for (i = 0; i < 6; i++)
	{
		add_bfg_ball(i);
		T_EQ_INT(stub_calls.lights, 1);
		T_EQ_INT(stub_calls.last_light, ramp[i]);
	}
}

/* One past the table, and the far ends of the range: no light, no read. */
TEST(cl_bfg_ramp_outside_table)
{
	static const int frames[] = {6, 7, 255, 65535, INT_MAX, -1, INT_MIN};
	size_t i;

	for (i = 0; i < sizeof(frames) / sizeof(frames[0]); i++)
	{
		add_bfg_ball(frames[i]);
		T_EQ_INT(stub_calls.lights, 0);
	}
}

/* Sanitizer smoke test: one entity for every effect bit and every render
   effect bit, each with all four models set, drawn in one frame without a
   stray access (the sanitizers watch). It only asserts that some light was
   added; the exact light per effect bit is in the test below. */
TEST(cl_entities_every_effect_bit)
{
	frame_t frame;
	int i;

	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&frame, 0, sizeof(frame));
	cl.playernum = 62;
	cl.time = 1000;
	cl.frame.serverframe = 10;
	CL_AllocEntity(64);

	for (i = 0; i < 64; i++)
	{
		entity_state_t *s = &cl_parse_entities[i];

		memset(s, 0, sizeof(*s));
		s->number = i + 1;
		s->modelindex = (i == 40) ? 255 : 1;
		s->modelindex2 = 2;
		s->modelindex3 = 3;
		s->modelindex4 = 4;
		s->frame = i % 6;

		if (i < 32)
		{
			s->effects = 1u << i;
		}
		else
		{
			s->renderfx = 1 << (i - 32);
		}
	}

	frame.num_entities = 64;
	memset(&stub_calls, 0, sizeof(stub_calls));
	CL_AddPacketEntities(&frame);
	T_CHECK(stub_calls.lights > 0);
}

/* Each effect bit alone, on its own entity: exactly the effects that
   carry a light add one, the rest add none. */
TEST(cl_entities_one_light_per_lit_effect_bit)
{
	static const unsigned int lit = EF_ROCKET | EF_BLASTER | EF_HYPERBLASTER |
		EF_BFG | EF_FLAG1 | EF_FLAG2 | EF_IONRIPPER | EF_BLUEHYPERBLASTER |
		EF_SPINNINGLIGHTS | EF_PLASMA | EF_TRAP | EF_TRACKER |
		EF_TAGTRAIL | EF_TRACKERTRAIL;
	int bit;

	for (bit = 0; bit < 32; bit++)
	{
		frame_t frame;
		unsigned int effect = 1u << bit;
		int want = (lit & effect) ? 1 : 0;

		stub_client_cvars();
		memset(&cl, 0, sizeof(cl));
		memset(&frame, 0, sizeof(frame));
		cl.playernum = 62;
		cl.time = 1000;
		CL_AllocEntity(ENT_NUM);

		memset(&cl_parse_entities[0], 0, sizeof(cl_parse_entities[0]));
		cl_parse_entities[0].number = ENT_NUM;
		cl_parse_entities[0].modelindex = 1;
		cl_parse_entities[0].effects = effect;

		frame.num_entities = 1;
		frame.parse_entities = 0;

		memset(&stub_calls, 0, sizeof(stub_calls));
		CL_AddPacketEntities(&frame);

		if (stub_calls.lights != want)
		{
			t_fail(__FILE__, __LINE__, "effect bit %d: %d lights, want %d",
				bit, stub_calls.lights, want);
		}
	}
}

/* ---- model indexes (FIX28 H2) ---- */

/* A model index past the model table draws no model, for each of the
   four model slots, instead of reading the entry after the table (the
   first clip model, which the test makes recognisable). An index in the
   table still draws its model. */
static int
watched_models_drawn(int index, int slot)
{
	static int draw_model, clip_model;
	frame_t frame;
	entity_state_t *s = &cl_parse_entities[0];

	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&frame, 0, sizeof(frame));
	cl.playernum = 62;
	cl.time = 1000;
	CL_AllocEntity(ENT_NUM);
	cl.model_draw[MAX_MODELS - 2] = (struct model_s *)&draw_model;
	cl.model_clip[0] = (struct cmodel_s *)&clip_model;

	memset(s, 0, sizeof(*s));
	s->number = ENT_NUM;
	s->modelindex = 1;

	switch (slot)
	{
		case 1: s->modelindex = index; break;
		case 2: s->modelindex2 = index; break;
		case 3: s->modelindex3 = index; break;
		default: s->modelindex4 = index; break;
	}

	frame.num_entities = 1;

	memset(&stub_calls, 0, sizeof(stub_calls));
	stub_calls.watch_model = (index < MAX_MODELS) ? (void *)&draw_model :
		(void *)&clip_model;
	CL_AddPacketEntities(&frame);

	return stub_calls.watch_hits;
}

TEST(cl_model_index_inside_table_drawn)
{
	int slot;

	for (slot = 1; slot <= 4; slot++)
	{
		T_EQ_INT(watched_models_drawn(MAX_MODELS - 2, slot), 1);
	}
}

TEST(cl_model_index_past_table_not_drawn)
{
	int slot;

	for (slot = 1; slot <= 4; slot++)
	{
		T_EQ_INT(watched_models_drawn(MAX_MODELS, slot), 0);
	}
}

/* ---- the client time as an index (FIX39) ---- */

/* One entity that animates by the client time; the lowest frame handed
   to the renderer must not be negative, whatever the time. */
static void
check_anim_at_time(unsigned effect, int time)
{
	frame_t frame;

	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&frame, 0, sizeof(frame));
	CL_AllocEntity(ENT_NUM);
	cl.time = time;

	memset(&cl_parse_entities[0], 0, sizeof(cl_parse_entities[0]));
	cl_parse_entities[0].number = ENT_NUM;
	cl_parse_entities[0].modelindex = 1;
	cl_parse_entities[0].effects = effect;
	frame.num_entities = 1;

	memset(&stub_calls, 0, sizeof(stub_calls));
	CL_AddPacketEntities(&frame);
	T_EQ_INT(stub_calls.ents, 1);
	T_CHECK(stub_calls.min_ent_frame >= 0);
}

TEST(cl_anim_all_time_zero)
{
	check_anim_at_time(EF_ANIM_ALL, 0);
}

TEST(cl_anim_all_time_minus_one)
{
	check_anim_at_time(EF_ANIM_ALL, -1);
}

TEST(cl_anim_all_time_int_min)
{
	check_anim_at_time(EF_ANIM_ALL, INT_MIN);
}

TEST(cl_anim_all_time_int_max)
{
	check_anim_at_time(EF_ANIM_ALL, INT_MAX);
}

TEST(cl_anim_allfast_time_minus_one)
{
	check_anim_at_time(EF_ANIM_ALLFAST, -1);
}

TEST(cl_anim_allfast_time_int_min)
{
	check_anim_at_time(EF_ANIM_ALLFAST, INT_MIN);
}

/* The client time is clamped next to the server time at every edge. */
static void
check_add_entities_clamp(int time, int servertime)
{
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	cls.state = ca_active;
	cl.frame.valid = true;
	cl.frame.servertime = servertime;
	cl.time = time;
	CL_AddEntities();
	T_CHECK((int)((unsigned)servertime - (unsigned)cl.time) >= 0);
	T_CHECK((int)((unsigned)servertime - (unsigned)cl.time) <= 100);
}

TEST(cl_add_entities_clamp_ordinary)
{
	check_add_entities_clamp(5000, 4000);
	T_EQ_INT(cl.time, 4000);
	check_add_entities_clamp(100, 4000);
	T_EQ_INT(cl.time, 3900);
}

TEST(cl_add_entities_clamp_int_min_server_time)
{
	check_add_entities_clamp(INT_MAX, INT_MIN);
	check_add_entities_clamp(0, INT_MIN);
	check_add_entities_clamp(INT_MIN, INT_MIN + 20);
}

TEST(cl_add_entities_clamp_int_max_server_time)
{
	check_add_entities_clamp(INT_MIN, INT_MAX);
	check_add_entities_clamp(-1, INT_MAX);
}

/* Across the wrap the client time is 91 behind modulo 2^32: kept, and
   interpolated near the old frame. A signed comparison would pull it to
   the server time with a fraction of 1. */
TEST(cl_add_entities_lerp_across_wrap)
{
	check_add_entities_clamp(INT_MAX - 40, INT_MIN + 50);
	T_EQ_INT(cl.time, INT_MAX - 40);
	T_CHECK(cl.lerpfrac < 0.1f);
}

/* The same window edges in CL_AddEntities, and the fraction inside it. */
TEST(cl_add_entities_clamp_edges)
{
	check_add_entities_clamp(4000, 4000);
	T_EQ_INT(cl.time, 4000);
	T_CHECK(cl.lerpfrac == 1.0f);
	check_add_entities_clamp(4001, 4000);
	T_EQ_INT(cl.time, 4000);
	T_CHECK(cl.lerpfrac == 1.0f);
	check_add_entities_clamp(3900, 4000);
	T_EQ_INT(cl.time, 3900);
	T_CHECK(cl.lerpfrac < 0.001f);
	check_add_entities_clamp(3899, 4000);
	T_EQ_INT(cl.time, 3900);
	T_CHECK(cl.lerpfrac == 0.0f);
	check_add_entities_clamp(3950, 4000);
	T_EQ_INT(cl.time, 3950);
	T_CHECK(cl.lerpfrac > 0.49f && cl.lerpfrac < 0.51f);
}

/* The frame follows the client time as an unsigned number, so that a
   time past 2^30 gives the large frame and not a wrapped negative one. */
TEST(cl_anim_all_frame_past_two_pow_30)
{
	check_anim_at_time(EF_ANIM_ALL, 1500000000);
	T_EQ_INT(stub_calls.min_ent_frame, 3000000);
}

TEST(cl_anim_allfast_frame_at_int_min)
{
	check_anim_at_time(EF_ANIM_ALLFAST, INT_MIN);
	T_EQ_INT(stub_calls.min_ent_frame, 21474836);
}

TEST(cl_anim_allfast_frame_at_int_max)
{
	check_anim_at_time(EF_ANIM_ALLFAST, INT_MAX);
	T_EQ_INT(stub_calls.min_ent_frame, 21474836);
}

/* The spinning light's angle is reduced before it is converted. The stub
   does not record angles; the old conversion is out of range for an int
   at these times, which the sanitizer build reports. */
TEST(cl_spinning_light_at_time_edges)
{
	check_anim_at_time(EF_SPINNINGLIGHTS, INT_MAX);
	check_anim_at_time(EF_SPINNINGLIGHTS, INT_MIN);
	check_anim_at_time(EF_SPINNINGLIGHTS, -1);
}

/*
 * The client clock's step (CL_ClockStep, FIX102). In a pin record's
 * timedemo a host stall of a server frame or more (the capture of a large
 * frame) is cut below a server frame, so the low clamp in CL_AddEntities
 * still puts the time one server frame behind the server's, as on every
 * other frame. Anywhere else the step is the host's time, as before.
 */
static int
clock_step(int timedemo, int capture, int timedelta)
{
	int step;

	stub_client_cvars();
	cl_timedemo->value = (float)timedemo;
	stub_pins_run = capture ? 1 : 0;
	step = CL_ClockStep(timedelta);
	cl_timedemo->value = 0;
	stub_pins_run = 0;
	return step;
}

TEST(cl_clock_step_outside_a_pin_record)
{
	/* no record: the host's time, stall or not, timedemo or not */
	T_EQ_INT(clock_step(0, 0, 16999), 16);
	T_EQ_INT(clock_step(0, 0, 250000), 250);
	T_EQ_INT(clock_step(1, 0, 250000), 250);
	/* a capture without timedemo: the host's time too */
	T_EQ_INT(clock_step(0, 30, 250000), 250);
	T_EQ_INT(clock_step(0, 30, 5000001), 5000);
}

TEST(cl_clock_step_pin_record_below_a_server_frame)
{
	T_EQ_INT(clock_step(1, 30, 0), 0);
	T_EQ_INT(clock_step(1, 30, 16999), 16);
	T_EQ_INT(clock_step(1, 30, 99999), 99);
}

TEST(cl_clock_step_pin_record_stall)
{
	T_EQ_INT(clock_step(1, 30, 100000), 99);
	T_EQ_INT(clock_step(1, 1, 104999), 99);
	T_EQ_INT(clock_step(1, 30, 500000), 99);
}

/* A stalled frame of a pin record gets the time of a frame that did not
   stall: one server frame behind the server, whatever the stall. */
static int
pin_record_time_after(int timedelta)
{
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	cls.state = ca_active;
	cl.frame.valid = true;
	/* the frame before was clamped one server frame behind 4000; the
	   next server frame has come, then this frame's step */
	cl.time = 3900;
	cl.frame.servertime = 4100;
	cl_timedemo->value = 1;
	stub_pins_run = 1;
	cl.time += CL_ClockStep(timedelta);
	CL_AddEntities();
	cl_timedemo->value = 0;
	stub_pins_run = 0;
	return cl.time;
}

TEST(cl_clock_pin_record_stall_keeps_trace_time)
{
	T_EQ_INT(pin_record_time_after(16000), 4000);
	T_EQ_INT(pin_record_time_after(101000), 4000);
	T_EQ_INT(pin_record_time_after(105000), 4000);
	T_EQ_INT(pin_record_time_after(450000), 4000);
}

/* V_AddLightStyle (cl_view.c): the last style of the table is taken, the
   number one past it drops. */
TEST(cl_lightstyle_one_past_table)
{
	V_AddLightStyle(MAX_LIGHTSTYLES - 1, 0, 0, 0);
	T_EXPECT_DROP(V_AddLightStyle(MAX_LIGHTSTYLES, 0, 0, 0));
}
