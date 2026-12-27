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
 * The client's effects and sound past 2^31 ms of server time (FIX104,
 * FIX279), and its particles and explosions also after a jump back
 * (FIX452). The four effect files are included whole, their functions
 * that the stubs also define under other names (as stub_client_cmds.c
 * does), so the code under test is the shipped one. CL_Frame comes from
 * stub_client_cmds.c, S_DriftBeginofs from sound.c.
 *
 * Each test runs over bases[], as if the clock were 64 bits wide: an
 * effect starts at a base and must be there exactly as long as it is
 * near 0. Where the old expression must agree, it is compared too.
 *
 * =======================================================================
 */

#include "test.h"

#define CL_AddDLights fx_CL_AddDLights
#define CL_AddLightStyles fx_CL_AddLightStyles
#define CL_AddMuzzleFlash fx_CL_AddMuzzleFlash
#define CL_AddMuzzleFlash2 fx_CL_AddMuzzleFlash2
#define CL_AddParticles fx_CL_AddParticles
#define CL_AddTEnts fx_CL_AddTEnts
#define CL_BfgParticles fx_CL_BfgParticles
#define CL_BlasterTrail fx_CL_BlasterTrail
#define CL_BlasterTrail2 fx_CL_BlasterTrail2
#define CL_ClearEffects fx_CL_ClearEffects
#define CL_ClearTEnts fx_CL_ClearTEnts
#define CL_DiminishingTrail fx_CL_DiminishingTrail
#define CL_EntityEvent fx_CL_EntityEvent
#define CL_FlagTrail fx_CL_FlagTrail
#define CL_FlyEffect fx_CL_FlyEffect
#define CL_IonripperTrail fx_CL_IonripperTrail
#define CL_ParseTEnt fx_CL_ParseTEnt
#define CL_PowerScreenModel fx_CL_PowerScreenModel
#define CL_RegisterTEntSounds fx_CL_RegisterTEntSounds
#define CL_RocketTrail fx_CL_RocketTrail
#define CL_RunDLights fx_CL_RunDLights
#define CL_RunLightStyles fx_CL_RunLightStyles
#define CL_SetLightstyle fx_CL_SetLightstyle
#define CL_TagTrail fx_CL_TagTrail
#define CL_TeleporterParticles fx_CL_TeleporterParticles
#define CL_TrackerTrail fx_CL_TrackerTrail
#define CL_Tracker_Shell fx_CL_Tracker_Shell
#define CL_TrapParticles fx_CL_TrapParticles

/* in this order: cl_effects.c names two of cl_tempentities.c's statics */
#include "../../src/client/cl_tempentities.c"
#include "../../src/client/cl_effects.c"
#include "../../src/client/cl_lights.c"
#include "../../src/client/cl_particles.c"

#include "stub_client.h"

/* cl_view.c, the menu and flash.c, which the suite does not link */
cvar_t *hand;
vec3_t monster_flash_offset[] = {{0}};
const int monster_flash_count = 1;
void V_AddLightStyle(int style, float r, float g, float b) { }

/* what V_AddParticle got since num_dots was cleared */
typedef struct
{
	vec3_t org;
	unsigned int color;
	float alpha;
} dot_t;

static dot_t dots[MAX_PARTICLES];
static int num_dots;

void
V_AddParticle(vec3_t org, unsigned int color, float alpha)
{
	T_REQUIRE(num_dots < MAX_PARTICLES);
	VectorCopy(org, dots[num_dots].org);
	dots[num_dots].color = color;
	dots[num_dots].alpha = alpha;
	num_dots++;
}

#define P31 2147483648LL
#define P32 4294967296LL

static const long long bases[] = {
	/* stock play: all a test does from here is below 2^31 */
	100, 8000000, (1 << 24) - 1000, 48000000, 48695000, 1000000100, P31 - 200000,
	/* the last millisecond before 2^31, the step across, the first after */
	P31 - 1, P31 - 50, P31 - 1050, P31, P31 + 1, P31 + 100, 3000000000LL,
	/* the same at 2^32, where the time starts again at 0 */
	P32 - 1, P32 - 50, P32 - 1050, P32, P32 + 1, P32 + 100, P32 + P31 - 50
};

#define NUM_BASES ((int)(sizeof(bases) / sizeof(bases[0])))
#define STOCK(I) ((I) < 7)
#define FOR_BASES(I) for ((I) = 0; (I) < NUM_BASES; (I)++)

/* a tag for V_AddEntity; no model is read */
static char a_model;
#define MODEL ((struct model_s *)&a_model)

static void
set_time(long long t)
{
	cl.time = (int)(unsigned)t;
	cl.frame.servertime = cl.time;
}

/* A connected client at time t, with no effect. */
static void
fresh(long long t)
{
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	set_time(t);
	fx_CL_ClearEffects();
	fx_CL_ClearTEnts();
	memset(&stub_calls, 0, sizeof(stub_calls));
}

/* What a frame at time t adds: entities, and lights in stub_calls. */
static int
drawn(void (*add)(void), long long t)
{
	set_time(t);
	memset(&stub_calls, 0, sizeof(stub_calls));
	add();
	return stub_calls.ents;
}

static int
lights(long long t)
{
	drawn(fx_CL_AddDLights, t);
	fx_CL_RunDLights();
	return stub_calls.lights;
}

/* Puts a message into net_message for a parser. */
static void
send_pos(int type, int extra)
{
	static byte buf[256];
	vec3_t v = {0, 0, 0};

	SZ_Init(&net_message, buf, sizeof(buf));

	if (type)
	{
		MSG_WriteByte(&net_message, type);
	}

	if (type == TE_WELDING_SPARKS)
	{
		MSG_WriteByte(&net_message, 1);
	}
	else if (extra)
	{
		MSG_WriteShort(&net_message, extra);
	}

	MSG_WritePos(&net_message, v);
	MSG_WritePos(&net_message, v); /* a laser's end; a direction and a color */
	MSG_BeginReading(&net_message);
}

/* A parsed beam is drawn for 200 ms, its slot is then free, and it does
   not come back when the time is 2^31 ms further on. */
TEST(cl_fxtime_beams)
{
	beam_t *list[2] = {cl_beams, cl_heatbeams};
	void (*add[2])(void) = {CL_AddBeams, CL_AddHeatBeams};
	vec3_t start = {0, 0, 0}, end = {8, 0, 0};
	int i, k, d;

	FOR_BASES(i)
	{
		for (k = 0; k < 2; k++)
		{
			fresh(bases[i]);
			CL_Beams_Set(CL_Beams_NextFree(list[k]), 5, 0, MODEL, start, end, NULL, 200);

			for (d = 0; d <= 300; d++)
			{
				long long t = bases[i] + d;

				set_time(t);
				T_EQ_INT(CL_Beams_NextFree(list[k]) == list[k], d > 200);
				T_EQ_INT(drawn(add[k], t) > 0, d <= 200);

				if (STOCK(i))
				{
					T_EQ_INT((int)(bases[i] + 200) < (int)t, d > 200);
				}
			}

			/* where the end time reads as one to come */
			T_EQ_INT(drawn(add[k], bases[i] + P31 + 300), 0);
			T_CHECK(CL_Beams_NextFree(list[k]) == list[k]);
		}
	}
}

/* No unused slot is drawn, each laser finds a slot, and it is drawn for
   100 ms. */
TEST(cl_fxtime_lasers)
{
	int i, n, d;

	FOR_BASES(i)
	{
		fresh(bases[i]);
		T_EQ_INT(drawn(CL_AddLasers, bases[i]), 0);

		for (n = 0; n < MAX_LASERS; n++)
		{
			send_pos(0, 0);
			CL_ParseLaser(0xd0d1d2d3);
		}

		for (d = 0; d <= 200; d++)
		{
			T_EQ_INT(drawn(CL_AddLasers, bases[i] + d), (d <= 100) ? MAX_LASERS : 0);
		}

		T_EQ_INT(drawn(CL_AddLasers, bases[i] + P31 + 300), 0);
	}
}

/* Lights without a key take a slot each, a light is there for its time
   and the 32 ms CL_RunDLights adds, and it does not come back. */
TEST(cl_fxtime_dlights)
{
	int i, n, d;

	FOR_BASES(i)
	{
		fresh(bases[i]);
		T_EQ_INT(lights(bases[i]), 0);

		for (n = 0; n < MAX_DLIGHTS; n++)
		{
			CL_ColorFlash(vec3_origin, 0, 150, 1, 1, 1);
		}

		for (d = 0; d <= 200; d++)
		{
			/* CL_RunDLights ends a light after its last frame is drawn */
			T_EQ_INT(lights(bases[i] + d), (d <= 133) ? MAX_DLIGHTS : 0);
		}

		CL_ColorFlash(vec3_origin, 0, 150, 1, 1, 1);
		T_EQ_INT(lights(bases[i] + 201), 1);
		T_EQ_INT(lights(bases[i] + 401), 1);
		T_EQ_INT(lights(bases[i] + P31 + 350), 0);
		CL_ColorFlash(vec3_origin, 0, 150, 1, 1, 1);
		CL_ColorFlash(vec3_origin, 0, 150, 1, 1, 1);
		T_EQ_INT(lights(bases[i] + P31 + 351), 2);
	}
}

/* A light with a key that ended is taken again by the same entity, as by
   each shot of a player: it is there for its time, and ends again. */
TEST(cl_fxtime_dlights_key)
{
	int i, n;

	FOR_BASES(i)
	{
		fresh(bases[i]);

		for (n = 0; n < 3; n++)
		{
			long long t = bases[i] + n * 1000;

			set_time(t);
			CL_ColorFlash(vec3_origin, 7, 150, 1, 1, 1);
			T_EQ_INT(lights(t), 1);
			T_EQ_INT(lights(t + 133), 1);
			T_EQ_INT(lights(t + 134), 0);
			T_EQ_INT(lights(t + 900), 0);
		}
	}
}

/* The old end time was a float with a fraction, cl.time + 0.1: below
   2^24 ms, where that float is exact to a millisecond, it ended a light
   in the same millisecond. */
TEST(cl_fxtime_dlights_old_float)
{
	int t, d;

	for (t = 1; t < (1 << 24) - 300; t += 641)
	{
		float die = t + 0.1;

		for (d = -2; d <= 40; d++)
		{
			T_EQ_INT(CL_TimeBefore(t, t + d), die < t + d);
			T_EQ_INT(CL_TimeBefore(t, t + d - 32), die < t + d - 32);
		}
	}
}

/* One frame of the smoke (ex_misc, 4 frames, 100 ms old at its start)
   and the welding flash (ex_flash): frame, alpha and how long. The old
   start was a float; below 2^24 ms it gives the same. */
TEST(cl_fxtime_explosions)
{
	int i, d;

	FOR_BASES(i)
	{
		fresh(bases[i]);
		CL_SmokeAndFlash(vec3_origin);
		cl_explosions[1].type = ex_free;
		T_EQ_INT(cl_explosions[0].type, ex_misc);

		/* the clamp keeps cl.time within 100 ms behind the server's */
		for (d = -100; d <= 250; d++)
		{
			long long t = bases[i] + d;
			int f = (d + 100) / 100;
			int n = drawn(CL_AddExplosions, t);

			T_EQ_INT(n, d < 200);

			if (n)
			{
				T_EQ_INT(cl_explosions[0].ent.frame, f + 1);
				T_EQ_FLT(cl_explosions[0].ent.alpha, 1.0f - (float)((d + 100) / 100.0) / 3);
			}

			if (t < (1 << 24))
			{
				float start = (int)bases[i] - 100.0f;
				float frac = ((int)t - start) / 100.0;

				T_EQ_INT((int)floor(frac), f);
				T_EQ_FLT(frac, (float)((d + 100) / 100.0));
			}
		}

		T_EQ_INT(drawn(CL_AddExplosions, bases[i] + P31 + 100), 0);

		fresh(bases[i]);
		send_pos(TE_WELDING_SPARKS, 0);
		fx_CL_ParseTEnt();
		T_EQ_INT(cl_explosions[0].type, ex_flash);

		for (d = -100; d <= 250; d++)
		{
			long long t = bases[i] + d;
			int n = drawn(CL_AddExplosions, t);

			T_EQ_INT(n, d < 100);
			T_EQ_INT(stub_calls.lights, n);

			if (n)
			{
				/* a flash fades by no fraction: its light is constant */
				T_EQ_FLT(cl_explosions[0].ent.alpha, 1);
			}

			if (t < (1 << 24))
			{
				float start = (int)bases[i] - 0.1f;

				T_EQ_INT((int)floor((float)(((int)t - start) / 100.0)) >= 1, d >= 100);
			}
		}
	}
}

/* With every slot taken the oldest explosion goes. */
TEST(cl_fxtime_explosion_oldest)
{
	int i, n;

	FOR_BASES(i)
	{
		fresh(bases[i]);

		for (n = 0; n < MAX_EXPLOSIONS; n++)
		{
			cl_explosions[n].type = ex_poly;
			cl_explosions[n].start = CL_TimeAdd(cl.time, (n == 40) ? -90 : -10);
		}

		T_CHECK(CL_AllocExplosion() == &cl_explosions[40]);
	}
}

/* The largest distance of a particle from the origin, and their number. */
static float
spread(int *count)
{
	cparticle_t *p;
	float max = 0;

	for (*count = 0, p = active_particles; p; p = p->next, (*count)++)
	{
		if (VectorLength(p->org) > max)
		{
			max = VectorLength(p->org);
		}
	}

	return max;
}

/* The widow's beam-out and the nuke's blast grow from 0 to their full
   radius over their time, and then end. */
TEST(cl_fxtime_sustains)
{
	static const struct { void (*parse)(void); int id, ms, num; double radius; } fx[2] = {
		{CL_ParseWidow, 7, 2100, 300, 45}, {CL_ParseNuke, 0, 1000, 700, 200}
	};
	int i, k, d, n;

	FOR_BASES(i)
	{
		for (k = 0; k < 2; k++)
		{
			fresh(bases[i]);
			send_pos(0, fx[k].id);
			fx[k].parse();

			for (d = 0; d <= fx[k].ms + 60; d += 20)
			{
				long long t = bases[i] + d;
				float ratio = 1.0f - ((float)(fx[k].ms - d) / fx[k].ms);
				float r;

				set_time(t);
				CL_ClearParticles();
				CL_ProcessSustain();
				r = spread(&n);
				T_EQ_INT(n, (d <= fx[k].ms) ? fx[k].num : 0);

				if (n)
				{
					T_CHECK(fabs(r - fx[k].radius * ratio) < 0.001);
				}

				if (n && (t + fx[k].ms < (1 << 24)))
				{
					float old = 1.0f - (((float)((int)bases[i] + fx[k].ms) - (float)(int)t) / fx[k].ms);

					T_EQ_FLT(ratio, old);
				}
			}

			T_EQ_INT(cl_sustains[0].id, 0);
		}
	}
}

/* Steam thinks each 100 ms, for the time the server gives. */
TEST(cl_fxtime_steam)
{
	int i, d, n;

	FOR_BASES(i)
	{
		cl_sustain_t *s = &cl_sustains[0];

		fresh(bases[i]);
		s->id = 1;
		s->count = 1;
		s->endtime = CL_TimeAdd(cl.time, 1000);
		s->nextthink = cl.time;
		s->thinkinterval = 100;
		s->think = CL_ParticleSteamEffect2;

		for (d = 0; d <= 1100; d += 10)
		{
			set_time(bases[i] + d);
			CL_ClearParticles();
			CL_ProcessSustain();
			spread(&n);
			T_EQ_INT(n, (d <= 1000) && (d % 100 == 0));
		}
	}
}

/* The flies CL_FlyParticles makes: one for each second normal. */
static int
flies(centity_t *ent, long long t)
{
	int n;

	set_time(t);
	CL_ClearParticles();
	fx_CL_FlyEffect(ent, vec3_origin);
	spread(&n);
	return n;
}

/* A minute of flies: 20 s of more, 20 s of all, 20 s of fewer, then
   again. An entity that never had any starts the same way. */
TEST(cl_fxtime_flies)
{
	int i, d;

	FOR_BASES(i)
	{
		centity_t ent;
		int stop = 0; /* the old code's */

		memset(&ent, 0, sizeof(ent));
		fresh(bases[i]);

		for (d = 0; d <= 130000; d += (d % 1000 == 7) ? 993 : 1)
		{
			long long t = bases[i] + d;
			int m = d % 60001; /* restarts in the millisecond after */
			int want = (m < 20000) ? m * 162 / 20000 :
				((60000 - m < 20000) ? (60000 - m) * 162 / 20000 : 162);
			int got = flies(&ent, t);

			/* in the last minute before 2^32 an entity's 0 is a time to
			   come, so its first minute is the rest of that one */
			if (bases[i] < P32 - 60000 || bases[i] > P32)
			{
				T_EQ_INT(got, (want + 1) / 2);
			}

			if (STOCK(i))
			{
				int now = (int)t, start, n, count;

				if (stop < now)
				{
					start = now;
					stop = now + 60000;
				}
				else
				{
					start = stop - 60000;
				}

				n = now - start;
				count = (n < 20000) ? n * 162 / 20000.0 :
					((stop - now < 20000) ? (stop - now) * 162 / 20000.0 : 162);
				T_EQ_INT(got, (count + 1) / 2);
			}
		}

		/* a jump, ahead or back: a new minute starts there */
		T_EQ_INT(flies(&ent, bases[i] + P31 + 500000), 0);
		T_EQ_INT(flies(&ent, bases[i] + P31 + 530000), 81);
		T_EQ_INT(flies(&ent, bases[i]), 0);
		T_EQ_INT(flies(&ent, bases[i] + 30000), 81);
	}
}

/* The client's own step. */
TEST(cl_fxtime_clock_step)
{
	float was = dedicated->value;
	int i;

	FOR_BASES(i)
	{
		fresh(bases[i]);
		dedicated->value = 0;
		CL_Frame(0, 0, 60000, false, false);
		dedicated->value = was;
		T_EQ_INT(cl.time, (int)(unsigned)(bases[i] + 60));
	}
}

/* ---- particles and explosions across the wrap and a jump back (FIX452) ---- */

/* Every function that makes particles, one call of each. The name of the
   call, or NULL past the last. */
static const char *
emit(int n)
{
	vec3_t a = {10, 20, 30}, b = {90, -40, 60}, dir = {0, 0.6f, 0.8f};
	entity_state_t state;
	centity_t cent;
	entity_t ent;
	cl_sustain_t s;
	int i = 0;

	memset(&state, 0, sizeof(state));
	memset(&cent, 0, sizeof(cent));
	memset(&ent, 0, sizeof(ent));
	memset(&s, 0, sizeof(s));
	cent.trailcount = 1000;
	s.count = 20;
	s.magnitude = 40;
	s.endtime = CL_TimeAdd(cl.time, 500);
	VectorCopy(dir, s.dir);
	cl.v_right[1] = -1;
	cl.v_up[2] = 1;

#define E(CALL) if (n == i++) { CALL; return #CALL; }
	E(CL_ParticleEffect(a, dir, 0xe0, 40))
	E(CL_ParticleEffect2(a, dir, 0xe0, 40))
	E(CL_ParticleEffect3(a, dir, 0xe0, 40))
	E(CL_GenericParticleEffect(a, dir, 0xe0, 40, 7, 7, 0.3f))
	E(CL_TeleporterParticles(&state))
	E(CL_LogoutEffect(a, MZ_LOGIN))
	E(CL_ItemRespawnParticles(a))
	E(CL_ExplosionParticles(a))
	E(CL_BigTeleportParticles(a))
	E(CL_BlasterParticles(a, dir))
	E(CL_BlasterTrail(a, b))
	E(CL_QuadTrail(a, b))
	E(CL_FlagTrail(a, b, 242))
	E(CL_DiminishingTrail(a, b, &cent, EF_GIB))
	E(CL_DiminishingTrail(a, b, &cent, EF_GREENGIB))
	E(CL_RocketTrail(a, b, &cent))
	E(CL_RailTrail(a, b))
	E(CL_IonripperTrail(a, b))
	E(CL_BubbleTrail(a, b))
	E(CL_FlyParticles(a, NUMVERTEXNORMALS))
	E(CL_BfgParticles(&ent))
	E(CL_TrapParticles(&ent))
	E(CL_BFGExplosionParticles(a))
	E(CL_TeleportParticles(a))
	E(CL_DebugTrail(a, b))
	E(CL_SmokeTrail(a, b, 4, 8, 4))
	E(CL_ForceWall(a, b, 208))
	E(CL_BubbleTrail2(a, b, 8))
	E(CL_Heatbeam(a, dir))
	E(CL_ParticleSteamEffect(a, dir, 0xe0, 20, 40))
	E(CL_ParticleSteamEffect2(&s))
	E(CL_TrackerTrail(a, b, 0))
	E(CL_Tracker_Shell(a))
	E(CL_MonsterPlasma_Shell(a))
	E(CL_Widowbeamout(&s))
	E(CL_Nukeblast(&s))
	E(CL_WidowSplash(a))
	E(CL_Tracker_Explode(a))
	E(CL_TagTrail(a, b, 220))
	E(CL_ColorExplosionParticles(a, 0xe0, 8))
	E(CL_ParticleSmokeEffect(a, dir, 0xe0, 20, 40))
	E(CL_BlasterParticles2(a, dir, 0xd0))
	E(CL_BlasterTrail2(a, b))
#undef E

	return NULL;
}

/* the particles not yet over, as they were made and in the order they are
   drawn, and the time in ms after which all of them have faded */
static cparticle_t born[MAX_PARTICLES];
static int num_born, born_life;

/* Makes the n-th effect at time t, and keeps a copy of its particles. */
static const char *
emit_at(int n, long long t)
{
	const cparticle_t *p;
	const char *name;

	fresh(t);
	name = emit(n);
	num_born = born_life = 0;

	for (p = active_particles; p; p = p->next)
	{
		int ms = (p->alphavel == INSTANT_PARTICLE) ? 1 :
			(int)(p->alpha / -p->alphavel * 1000) + 2;

		born[num_born++] = *p;
		born_life = (ms > born_life) ? ms : born_life;
	}

	return name;
}

/* True if a frame at time t gives the renderer, to the bit, what the
   particles give at the age of `age` ms by the expressions of the stock
   client. One that is up to 100 ms in the future is at its first frame,
   one further ahead is over. An instant one is drawn in one frame. */
static qboolean
dots_right(long long t, long long age)
{
	static dot_t want[MAX_PARTICLES];
	float time = ((age < 0) ? 0 : age) * 0.001;
	int i, k, n = 0, kept = 0;

	for (i = 0; i < num_born; i++)
	{
		cparticle_t p = born[i];
		qboolean instant = p.alphavel == INSTANT_PARTICLE;
		float at = instant ? 0 : time;
		float alpha = p.alpha + at * p.alphavel;

		if (!instant && (age < -100 || alpha <= 0))
		{
			continue;
		}

		for (k = 0; k < 3; k++)
		{
			want[n].org[k] = p.org[k] + p.vel[k] * at + p.accel[k] * (at * at);
		}

		want[n].color = (int)p.color;
		want[n++].alpha = (alpha > 1) ? 1 : alpha;

		if (!instant)
		{
			born[kept++] = p;
		}
	}

	num_born = kept;
	set_time(t);
	num_dots = 0;
	fx_CL_AddParticles();
	return num_dots == n && !memcmp(dots, want, n * sizeof(dots[0]));
}

/* All particles are back in the free list. */
static qboolean
all_free(void)
{
	const cparticle_t *p;
	int n = 0;

	for (p = free_particles; p; p = p->next)
	{
		n++;
	}

	return !active_particles && (n == MAX_PARTICLES);
}

/* From any start time each effect gives the renderer the same numbers
   over its whole life, and its particles are freed at the end. The old
   age was a float: below 2^24 ms it is the same to the bit. */
TEST(cl_fxtime_particles)
{
	const char *name;
	int i, n, d;

	FOR_BASES(i)
	{
		int bad = 0;

		for (n = 0; (name = emit_at(n, bases[i])) != NULL; n++)
		{
			int wrong = 0;

			T_REQUIRE(num_born > 0);

			for (d = 0; d <= born_life + 17; d += (d < 12) ? 1 : 17)
			{
				long long t = bases[i] + d;

				wrong += !dots_right(t, d);

				if (t < (1 << 24))
				{
					float start = (int)bases[i];

					T_EQ_FLT((float)(((int)t - start) * 0.001), (float)(d * 0.001));
				}
			}

			if ((wrong || !all_free()) && (bad++ == 0))
			{
				t_fail(__FILE__, __LINE__, "%s at %lld: %d frames wrong, %s", name,
					bases[i], wrong, all_free() ? "all freed" : "particles left");
			}
		}

		T_EQ_INT(bad, 0);
	}
}

/* How far the time jumps back; 0 stands for a jump to the time 0. */
static const long long jumps[] = {
	1, 50, 99, 100, 101, 150, 1000, 3600000, P31 - 1, P31, P31 + 1, P32 - 60000, 0
};

#define NUM_JUMPS ((int)(sizeof(jumps) / sizeof(jumps[0])))

/* The age, modulo 2^32, after a jump back from the time t. */
static long long
age_after(int jump, long long t, long long age)
{
	age -= jumps[jump] ? jumps[jump] : t;

	while (age < -P31)
	{
		age += P32;
	}

	return age;
}

/* After a jump back a particle is drawn as at its new age, at its first
   frame if it is up to 100 ms in the future, and it still fades. One
   further ahead is gone in the next frame. */
TEST(cl_fxtime_particles_jump)
{
	static const int at[] = {0, 40, 300};
	const char *name;
	int i, j, k, n, d;

	/* a third of the start times, for the test's own time */
	for (i = 0; i < NUM_BASES; i += 3)
	{
		for (j = 0; j < NUM_JUMPS * 3; j++)
		{
			int jump = j / 3;
			long long t = bases[i] + at[j % 3];
			long long age = age_after(jump, t, at[j % 3]);
			long long to = jumps[jump] ? t - jumps[jump] : 0;
			int bad = 0;

			for (n = 0; (name = emit_at(n, bases[i])) != NULL; n++)
			{
				int wrong = 0;

				/* with at 0 the jump comes before the first frame */
				if (at[j % 3])
				{
					wrong += !dots_right(t, at[j % 3]);
				}

				for (k = 0, d = 0; k < 2 || num_born; k++, d += 50)
				{
					T_REQUIRE(d <= born_life + 150);
					wrong += !dots_right(to + d, age + d);
				}

				if ((wrong || !all_free()) && (bad++ == 0))
				{
					t_fail(__FILE__, __LINE__, "%s at %lld + %d, back by %lld: %d frames wrong, %s",
						name, bases[i], at[j % 3], t - to, wrong,
						all_free() ? "all freed" : "particles left");
				}
			}
		}
	}
}

/* What a frame at time t shows of the explosions: their number, their
   highest and lowest alpha, and the light of the last one. */
typedef struct
{
	int n;
	float max, min, light;
} blast_t;

static blast_t
blast(long long t)
{
	blast_t b = {0, 0, 1000, 0};
	int i;

	b.n = drawn(CL_AddExplosions, t);
	b.light = stub_calls.last_light;

	for (i = 0; i < MAX_EXPLOSIONS; i++)
	{
		if (cl_explosions[i].type != ex_free)
		{
			b.max = (cl_explosions[i].ent.alpha > b.max) ? cl_explosions[i].ent.alpha : b.max;
			b.min = (cl_explosions[i].ent.alpha < b.min) ? cl_explosions[i].ent.alpha : b.min;
		}
	}

	return b;
}

/* After a jump back an explosion's alpha and light stay in the range of
   normal play, where the time is never more than 100 ms behind the
   server's, and it ends: in the next frame if it starts more than 100 ms
   in the future, else at most 100 ms later than it lives. */
TEST(cl_fxtime_explosions_jump)
{
	static const struct { int type, age; } fx[] = {
		{TE_SHOTGUN, 100}, {TE_BLASTER, 100}, {TE_BLASTER2, 100}, {TE_FLECHETTE, 100},
		{TE_GRENADE_EXPLOSION, 100}, {TE_ROCKET_EXPLOSION, 100}, {TE_BFG_EXPLOSION, 100},
		{TE_WELDING_SPARKS, 0} /* its age when it is parsed */
	};
	static const int at[] = {-100, -99, 0, 50, 90, 250};
	int i, j, k, n, d, bad;

	FOR_BASES(i)
	{
		for (n = 0; n < 8; n++)
		{
			/* of normal play; a grenade's last two frames have an alpha of
			   0 and less, and so has their light */
			float max = 0, min = 1000, light = 0, dark = 0;
			float most = 0; /* light after a jump */
			int life = 0;

			fresh(bases[i]);
			send_pos(fx[n].type, 0);
			fx_CL_ParseTEnt();

			if (fx[n].type == TE_WELDING_SPARKS)
			{
				cl_explosions[0].light = 150; /* is random */
			}

			for (d = -100; d < 2000; d++)
			{
				blast_t b = blast(bases[i] + d);

				if (b.n)
				{
					life = d + 1;
					max = (b.max > max) ? b.max : max;
					min = (b.min < min) ? b.min : min;
					light = (b.light > light) ? b.light : light;
					dark = (b.light < dark) ? b.light : dark;
				}
			}

			bad = 0;
			T_CHECK(max > 0 && max <= 1 && min > -0.1 && light <= 350 && dark > -30);
			T_CHECK(life > 50 && life < 1900);

			for (j = 0; j < NUM_JUMPS; j++)
			{
				for (k = 0; k < 6; k++)
				{
					long long t = bases[i] + at[k];
					long long age = age_after(j, t, at[k] + fx[n].age);
					long long to = jumps[j] ? t - jumps[j] : 0;
					int wrong = 0;

					fresh(bases[i]);
					send_pos(fx[n].type, 0);
					fx_CL_ParseTEnt();

					if (fx[n].type == TE_WELDING_SPARKS)
					{
						cl_explosions[0].light = 150;
					}

					blast(t);

					for (d = 0; d < 2100; d += 10)
					{
						blast_t b = blast(to + d);

						wrong += b.n && (b.max > max || b.min < min || b.light > light || b.light < dark);
						wrong += b.n && (age < -100 || age + d >= life + fx[n].age);
						most = (b.light > most) ? b.light : most;
					}

					bad += wrong > 0;
				}
			}

			if (bad)
			{
				t_fail(__FILE__, __LINE__, "type %d at %lld: %d of %d jumps wrong, light up to %g",
					fx[n].type, bases[i], bad, NUM_JUMPS * 6, most);
			}
		}
	}
}

/* ---- the sound offset ---- */

/* S_DriftBeginofs as it was; it is defined below 48.6e6 ms at 44.1 kHz */
static int
old_drift(float timeofs)
{
	static int beginofs;
	int start = (int)(cl.frame.servertime * 0.001f * sound.speed + beginofs);

	if (start < paintedtime)
	{
		start = paintedtime;
		beginofs = (int)(start - (cl.frame.servertime * 0.001f * sound.speed));
	}
	else if (start > paintedtime + 0.3f * sound.speed)
	{
		start = (int)(paintedtime + 0.1f * sound.speed);
		beginofs = (int)(start - (cl.frame.servertime * 0.001f * sound.speed));
	}
	else
	{
		beginofs -= 10;
	}

	return timeofs ? start + timeofs * sound.speed : paintedtime;
}

/* Two sounds a second for ten minutes from each base, with the mixer in
   step with the server. The offset starts 0.1 s ahead of the mixer and
   comes 10 samples nearer at each sound, down to 0, across 2^31 ms too.
   At 2^32 ms the server's time starts at 0 again, a jump: the sound is
   back within the 0.3 s window at once. At 44.1 kHz, where the old
   expression is defined, the two stay within 128 samples (2.9 ms) from
   these start times; from others the rounding of its float reaches a few
   hundred. The 8 samples are the float of the sum that S_DriftBeginofs
   returns. */
TEST(cl_fxtime_sound_offset)
{
	static const int rates[] = {11025, 44100, 48000, 192000};
	int was_speed = sound.speed, was_painted = paintedtime;
	int i, r, k;

	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));

	for (r = 0; r < 4; r++)
	{
		sound.speed = rates[r];

		FOR_BASES(i)
		{
			qboolean old = rates[r] == 44100 && bases[i] <= 48000000;
			qboolean jumps = bases[i] < P32 && bases[i] + 602000 >= P32;

			/* the server's time jumps here: at once back on the mixer,
			   and 2 s later, the mixer still, 0.1 s ahead of it */
			paintedtime = 5000;
			set_time(bases[i]);
			S_DriftBeginofs(1);
			k = old ? old_drift(1) : 0;
			set_time(bases[i] + 2000);
			k = S_DriftBeginofs(1);
			T_CHECK(k == 5000 + rates[r] / 10 + rates[r] || jumps);
			k = old ? old_drift(1) : 0;

			for (k = 0; k < 1200; k++)
			{
				int want = rates[r] / 10 - 10 * k;
				int got;

				set_time(bases[i] + 2000 + k * 500LL);
				paintedtime = 5000 + (int)(k * (long long)rates[r] / 2);
				got = S_DriftBeginofs(1) - rates[r] - paintedtime;

				if (jumps)
				{
					T_CHECK(got >= 0 && got <= 0.3 * rates[r]);
					continue;
				}

				T_CHECK(abs(got - ((want > 0) ? want : 0)) <= 8);

				if (old)
				{
					T_CHECK(abs(old_drift(1) - rates[r] - paintedtime - got) <= 128);
				}
			}
		}
	}

	sound.speed = was_speed;
	paintedtime = was_painted;
}
