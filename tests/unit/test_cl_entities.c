/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
#include "../../src/client/refresh/metal/header/rm_rtbody.h"   /* the renderer's copy of the body's mark */

_Static_assert(CL_RF_VIEWERBODY == RM_RTBODY_RF_BODY, "the client's mark on the player's own body is the renderer's");
_Static_assert(RF_VIEWERMODEL == RM_RTBODY_RF_VIEWERMODEL, "shared.h's flag is the renderer's copy");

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

/* ---- the player's own body for the Ray traced look (TASK448) ---- */

/* Under every look but the Ray traced one the level is 0, whatever r_rt_body
   holds; under it 0, 1 or 2 as r_rt_body says; a value that is no number is 0. */
TEST(cl_viewer_body_level_by_look)
{
	static const float others[] = { 0.0f, 1.0f, 2.0f, 2.99f, 4.0f, -3.0f, 1e9f };
	const float nan = strtof("nan", NULL), inf = strtof("inf", NULL);
	size_t i;

	for (i = 0; i < sizeof(others) / sizeof(others[0]); i++)
	{
		T_EQ_INT(CL_ViewerBodyLevel(others[i], 2.0f), 0);
	}

	T_EQ_INT(CL_ViewerBodyLevel(nan, 2.0f), 0);
	T_EQ_INT(CL_ViewerBodyLevel(inf, 2.0f), 0);
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, 0.0f), 0);
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, 0.99f), 0);
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, -1.0f), 0);
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, nan), 0);
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, 1.0f), 1);
	T_EQ_INT(CL_ViewerBodyLevel(3.5f, 1.0f), 1);   /* the look as the menu reads it: a fraction cut off */
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, 1.99f), 1);
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, 2.0f), 2);
	T_EQ_INT(CL_ViewerBodyLevel(3.0f, 7.0f), 2);
}

/* The eye's place without the eyes' height, which is lerp of the way between the two frames' heights. */
TEST(cl_viewer_body_origin_under_the_eye)
{
	const float eye[3] = { 100.0f, -40.0f, 46.0f }, old[3] = { 0.0f, 0.0f, 22.0f }, now[3] = { 2.0f, -4.0f, 10.0f };
	float out[3];

	CL_ViewerBodyOrigin(eye, old, now, 0.0f, out);
	T_CHECK((out[0] == 100.0f) && (out[1] == -40.0f) && (out[2] == 24.0f));
	CL_ViewerBodyOrigin(eye, old, now, 1.0f, out);
	T_CHECK((out[0] == 98.0f) && (out[1] == -36.0f) && (out[2] == 36.0f));
	CL_ViewerBodyOrigin(eye, old, now, 0.5f, out);
	T_CHECK((out[0] == 99.0f) && (out[1] == -38.0f) && (out[2] == 30.0f));
}

static int body_model, body_skin, body_weapon, body_big_weapon, other_model;

/*
 * A frame of the viewer (entity 1: a player's model with its weapon) and
 * n others after it, under the look pres with r_rt_body at body. The
 * viewer's effects and render effects as given; its server place is
 * (10, 20, 30) with the yaw 45, its view is predicted at (300, 200, 100)
 * with the eyes 22 above, looking 30 down and to the yaw 170. What
 * V_AddEntity got is in stub_calls.
 */
static int viewer_mid_fx, viewer_last_fx;   /* the render effects of the second other entity and of the last, as a server sets them */
static int viewer_repeats;   /* how many of the others carry the viewer's own number and state, as a server may send them */

static void
viewer_frame(const char *pres, const char *body, unsigned effects, int renderfx, int n)
{
	static frame_t frame;
	centity_t *cent;
	int i;

	stub_client_cvars();
	Cvar_Set("r_presentation", (char *)pres);
	Cvar_Set("r_rt_body", (char *)body);
	Cvar_Set(cl_vwep->name, "1");
	Cvar_Set(cl_predict->name, "1");
	memset(&cl, 0, sizeof(cl));
	memset(&frame, 0, sizeof(frame));
	cl.playernum = 0;
	cl.time = 1000;
	cl.lerpfrac = 1.0f;
	CL_AllocEntity(n + 1);
	cl.clientinfo[0].model = (struct model_s *)&body_model;
	cl.clientinfo[0].skin = (struct image_s *)&body_skin;
	cl.clientinfo[0].weaponmodel[0] = (struct model_s *)&body_weapon;
	cl.clientinfo[0].weaponmodel[3] = (struct model_s *)&body_big_weapon;
	cl.model_draw[1] = (struct model_s *)&other_model;

	for (i = 0; i <= n; i++)
	{
		entity_state_t *s = &cl_parse_entities[i];

		memset(s, 0, sizeof(*s));
		s->number = i + 1;
		s->modelindex = 1;
	}

	if (n >= 2)
	{
		cl_parse_entities[2].renderfx = viewer_mid_fx;
		cl_parse_entities[n].renderfx = viewer_last_fx;
	}

	cl_parse_entities[0].modelindex = 255;
	cl_parse_entities[0].modelindex2 = 255;
	cl_parse_entities[0].skinnum = 3 << 8;   /* the fourth weapon model of client 0 */
	cl_parse_entities[0].frame = 7;
	cl_parse_entities[0].effects = effects;
	cl_parse_entities[0].renderfx = renderfx;

	for (i = 1; (i <= viewer_repeats) && (i <= n); i++)
	{
		cl_parse_entities[i] = cl_parse_entities[0];
	}

	cent = &cl_entities[1];
	memset(cent, 0, sizeof(*cent));
	VectorSet(cent->current.origin, 10.0f, 20.0f, 30.0f);
	VectorSet(cent->prev.origin, 10.0f, 20.0f, 30.0f);
	cent->current.angles[YAW] = cent->prev.angles[YAW] = 45.0f;
	cent->current.angles[ROLL] = cent->prev.angles[ROLL] = 2.0f;

	VectorSet(cl.predicted_origin, 300.0f, 200.0f, 100.0f);
	VectorSet(cl.predicted_angles, 30.0f, 170.0f, 0.0f);
	cl.frame.playerstate.viewoffset[2] = 22.0f;
	cl.frame.valid = true;
	cl.frame.serverframe = 10;
	frame.num_entities = n + 1;

	memset(&stub_calls, 0, sizeof(stub_calls));
	CL_CalcViewValues();
	memset(&stub_calls, 0, sizeof(stub_calls));   /* the weapon in the hand is not what is counted */
	CL_AddPacketEntities(&frame);
}

/* In the Ray traced look with r_rt_body on: the list gets the others alone, as before; the body and the weapon it
   carries come behind the list, flagged, at the eye's place and in the view's turn. */
TEST(cl_viewer_body_behind_the_list)
{
	static entity_t list[MAX_ENTITIES];
	int level, n;

	for (level = 1; level <= 2; level++)
	{
		viewer_frame("3", (level == 1) ? "1" : "2", 0, 0, 5);
		T_EQ_INT(stub_calls.ents, 5);
		T_EQ_INT(stub_calls.viewer_ents, 0);

		memset(list, 0, sizeof(list));
		n = CL_AddViewerBody(list, 5, MAX_ENTITIES);
		T_EQ_INT(n, 7);
		T_CHECK(list[5].model == (struct model_s *)&body_model);
		T_CHECK(list[5].skin == (struct image_s *)&body_skin);
		T_CHECK(list[6].model == (struct model_s *)&body_big_weapon);
		T_CHECK(list[6].skin == NULL);
		T_EQ_INT(list[5].flags, RF_VIEWERMODEL | CL_RF_VIEWERBODY);
		T_EQ_INT(list[6].flags, RF_VIEWERMODEL | CL_RF_VIEWERBODY);
		T_EQ_INT(list[5].frame, 7);
		T_EQ_INT(list[6].frame, 7);

		/* under the eye of this frame, not at the server's (10, 20, 30) */
		T_CHECK((list[5].origin[0] == 300.0f) && (list[5].origin[1] == 200.0f) && (list[5].origin[2] == 100.0f));
		T_CHECK(VectorCompare(list[5].origin, list[5].oldorigin) && VectorCompare(list[5].origin, list[6].origin));

		/* the view's yaw and a third of its pitch, not the server's 45; the roll the server's */
		T_CHECK((list[5].angles[YAW] == 170.0f) && (list[5].angles[PITCH] == 10.0f) && (list[5].angles[ROLL] == 2.0f));
		T_CHECK(VectorCompare(list[5].angles, list[6].angles));
	}
}

/* An entity that a server flags RF_VIEWERMODEL, in the middle of the list and as its last, is handed over in every look
   as it always was, with that flag; and the client's own mark reaches the renderer on the body alone, whatever bits a
   server sets: so no such entity is taken for the body. */
TEST(cl_viewer_body_servers_flag_on_another_entity)
{
	static entity_t list[MAX_ENTITIES];
	static const char *const looks[] = { "0", "1", "2", "3" };
	int k, n;

	for (k = 0; k < 4; k++)
	{
		viewer_mid_fx = RF_VIEWERMODEL;
		viewer_last_fx = (int)0xffffffffu & ~(RF_BEAM | RF_TRANSLUCENT);   /* every bit a server can send, the mark's too */
		viewer_frame(looks[k], "2", 0, 0, 5);
		viewer_mid_fx = viewer_last_fx = 0;
		T_EQ_INT(stub_calls.ents, 5);
		T_EQ_INT(stub_calls.viewer_ents, 2);   /* the two are handed over with the server's flag */
		T_EQ_INT(stub_calls.body_ents, 0);     /* and neither with the body's mark */

		memset(list, 0, sizeof(list));
		n = CL_AddViewerBody(list, 5, MAX_ENTITIES);
		T_EQ_INT(n, (k == 3) ? 7 : 5);

		if (k == 3)
		{
			T_EQ_INT(list[5].flags, RF_VIEWERMODEL | CL_RF_VIEWERBODY);
			T_EQ_INT(list[6].flags, RF_VIEWERMODEL | CL_RF_VIEWERBODY);
		}
	}

	/* the player's own entity with every bit set by the server: its body has the mark, and the list still none */
	viewer_frame("3", "1", 0, (int)0xffffffffu & ~(RF_BEAM | RF_TRANSLUCENT), 5);
	T_EQ_INT(stub_calls.body_ents, 0);
	memset(list, 0, sizeof(list));
	T_EQ_INT(CL_AddViewerBody(list, 5, MAX_ENTITIES), 7);
	T_CHECK((list[5].flags & CL_RF_VIEWERBODY) && (list[6].flags == (RF_VIEWERMODEL | CL_RF_VIEWERBODY)));
}

/* A pitch above the horizon comes as an angle past 180: a third of it upward, as the game turns a player's model. */
TEST(cl_viewer_body_pitch_upward)
{
	static entity_t list[4];

	viewer_frame("3", "1", 0, 0, 0);
	VectorSet(cl.predicted_angles, 330.0f, 10.0f, 0.0f);
	{
		static frame_t frame;

		memset(&frame, 0, sizeof(frame));
		frame.num_entities = 1;
		CL_AddPacketEntities(&frame);
	}
	T_EQ_INT(CL_AddViewerBody(list, 0, 4), 2);
	T_CHECK(list[0].angles[PITCH] == -10.0f);
}

/* No other entity loses its place: the body takes only the places that are left, and a full list none. */
TEST(cl_viewer_body_takes_only_free_places)
{
	static entity_t list[MAX_ENTITIES + 2];
	int i;

	viewer_frame("3", "2", 0, 0, 1);

	for (i = 0; i < MAX_ENTITIES + 2; i++)
	{
		list[i].frame = 1000 + i;
	}

	T_EQ_INT(CL_AddViewerBody(list, MAX_ENTITIES, MAX_ENTITIES), MAX_ENTITIES);
	T_EQ_INT(CL_AddViewerBody(list, MAX_ENTITIES + 1, MAX_ENTITIES), MAX_ENTITIES + 1);
	T_EQ_INT(CL_AddViewerBody(list, -1, MAX_ENTITIES), -1);
	T_EQ_INT(CL_AddViewerBody(NULL, 0, MAX_ENTITIES), 0);

	for (i = 0; i < MAX_ENTITIES + 2; i++)
	{
		T_EQ_INT(list[i].frame, 1000 + i);
	}

	/* one place left: the body without its weapon, and nothing written past the list */
	T_EQ_INT(CL_AddViewerBody(list, MAX_ENTITIES - 1, MAX_ENTITIES), MAX_ENTITIES);
	T_CHECK(list[MAX_ENTITIES - 1].model == (struct model_s *)&body_model);
	T_EQ_INT(list[MAX_ENTITIES - 2].frame, 1000 + MAX_ENTITIES - 2);
	T_EQ_INT(list[MAX_ENTITIES].frame, 1000 + MAX_ENTITIES);
}

/* A server may send the viewer's own entity as often as it likes: one body is kept and its weapon, none beside them,
   and a later one does not take the first one's place. */
TEST(cl_viewer_body_once_however_often_it_is_sent)
{
	static entity_t list[MAX_ENTITIES];
	static const int times[] = { 1, 2, 60 };
	size_t i;

	for (i = 0; i < sizeof(times) / sizeof(times[0]); i++)
	{
		viewer_repeats = times[i];
		viewer_frame("3", "1", 0, 0, 61);
		viewer_repeats = 0;
		T_EQ_INT(CL_AddViewerBody(list, 0, MAX_ENTITIES), 2);
		T_CHECK(list[0].model == (struct model_s *)&body_model);
		T_CHECK(list[1].model == (struct model_s *)&body_big_weapon);
	}
}

/* The other looks and r_rt_body 0 hand nothing over, and the list is the same list. */
TEST(cl_viewer_body_none_in_the_other_looks)
{
	static const char *const looks[][2] = { { "0", "2" }, { "1", "2" }, { "2", "2" }, { "3", "0" }, { "4", "1" } };
	static entity_t list[8];
	size_t i;

	for (i = 0; i < sizeof(looks) / sizeof(looks[0]); i++)
	{
		viewer_frame(looks[i][0], looks[i][1], 0, 0, 5);
		T_EQ_INT(stub_calls.ents, 5);
		T_EQ_INT(stub_calls.viewer_ents, 0);
		T_EQ_INT(CL_AddViewerBody(list, 5, 8), 5);
	}
}

/* A body of one frame is not the next frame's: a frame without the viewer's entity has none. */
TEST(cl_viewer_body_not_kept_over_a_frame)
{
	static entity_t list[8];
	static frame_t frame;

	viewer_frame("3", "1", 0, 0, 2);
	memset(&frame, 0, sizeof(frame));
	frame.num_entities = 2;
	frame.parse_entities = 1;   /* the two others alone */
	CL_AddPacketEntities(&frame);
	T_EQ_INT(CL_AddViewerBody(list, 2, 8), 2);
}

/* Invisible (no model), see-through or a beam: no body, as the list shows no such player either. Its trails and the
   lights of its effects are what they were without the body: none of the first, the flags' lights alone. */
TEST(cl_viewer_body_invisible_and_trails_as_before)
{
	static entity_t list[8];
	static const unsigned trails[] = { EF_ROCKET, EF_GIB, EF_GRENADE, EF_BLASTER, EF_HYPERBLASTER, EF_FLAG1 };
	static const int nolight[] = { 0, 0, 0, 0, 0, 1 };
	size_t i;

	viewer_frame("3", "2", 0, RF_TRANSLUCENT, 1);
	T_EQ_INT(CL_AddViewerBody(list, 1, 8), 1);
	viewer_frame("3", "2", 0, RF_BEAM, 1);
	T_EQ_INT(CL_AddViewerBody(list, 1, 8), 1);
	viewer_frame("3", "2", EF_SPHERETRANS, 0, 1);
	T_EQ_INT(CL_AddViewerBody(list, 1, 8), 1);

	{
		static frame_t frame;

		viewer_frame("3", "2", 0, 0, 1);
		cl_parse_entities[0].modelindex = 0;
		memset(&frame, 0, sizeof(frame));
		frame.num_entities = 2;
		CL_AddPacketEntities(&frame);
		T_EQ_INT(CL_AddViewerBody(list, 1, 8), 1);
	}

	for (i = 0; i < sizeof(trails) / sizeof(trails[0]); i++)
	{
		int lights;

		viewer_frame("0", "0", trails[i], 0, 1);
		lights = stub_calls.lights;
		T_EQ_INT(stub_calls.trails, 0);
		T_EQ_INT(lights, nolight[i]);

		viewer_frame("3", "2", trails[i], 0, 1);
		T_EQ_INT(stub_calls.trails, 0);
		T_EQ_INT(stub_calls.lights, lights);
		T_EQ_INT(stub_calls.ents, 1);
		T_EQ_INT(CL_AddViewerBody(list, 1, 8), 3);
	}
}

/* Dead or frozen (a cut scene, a demo), the server turns the view and the body: the body keeps the server's turn. */
TEST(cl_viewer_body_dead_keeps_the_servers_turn)
{
	static entity_t list[8];
	static frame_t frame;

	viewer_frame("3", "1", 0, 0, 0);
	cl.frame.playerstate.pmove.pm_type = PM_DEAD;
	memset(&frame, 0, sizeof(frame));
	frame.num_entities = 1;
	CL_AddPacketEntities(&frame);
	T_EQ_INT(CL_AddViewerBody(list, 0, 8), 2);
	T_CHECK((list[0].angles[YAW] == 45.0f) && (list[0].angles[PITCH] == 0.0f) && (list[0].angles[ROLL] == 2.0f));
	T_CHECK((list[0].origin[0] == 300.0f) && (list[0].origin[2] == 100.0f));
}

/* A quad's shell goes on a second entity of another player; the viewer's is never made, and the body itself has no shell. */
TEST(cl_viewer_body_without_the_shell)
{
	static entity_t list[8];

	viewer_frame("3", "1", EF_QUAD, 0, 0);
	T_EQ_INT(stub_calls.ents, 0);
	T_EQ_INT(CL_AddViewerBody(list, 0, 8), 2);
	T_EQ_INT(list[0].flags, RF_VIEWERMODEL | CL_RF_VIEWERBODY);
}
