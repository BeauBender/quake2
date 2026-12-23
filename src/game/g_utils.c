/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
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
 * Misc. utility functions for the game logic.
 *
 * =======================================================================
 */

#include <limits.h>

#include "header/local.h"

#define MAXCHOICES 8

void
G_ProjectSource(const vec3_t point, const vec3_t distance, const vec3_t forward,
		const vec3_t right, vec3_t result)
{
	result[0] = point[0] + forward[0] * distance[0] + right[0] * distance[1];
	result[1] = point[1] + forward[1] * distance[0] + right[1] * distance[1];
	result[2] = point[2] + forward[2] * distance[0] + right[2] * distance[1] +
				distance[2];
}

/*
 * Searches all active entities for the next
 * one that holds the matching string at fieldofs
 * (use the FOFS() macro) in the structure.
 *
 * Searches beginning at the edict after from, or
 * the beginning. If NULL, NULL will be returned
 * if the end of the list is reached.
 */
edict_t *
G_Find(edict_t *from, int fieldofs, const char *match)
{
	char *s;

	if (!match)
	{
		return NULL;
	}

	if (!from)
	{
		from = g_edicts;
	}
	else
	{
		from++;
	}

	for ( ; from < &g_edicts[globals.num_edicts]; from++)
	{
		if (!from->inuse)
		{
			continue;
		}

		s = *(char **)((byte *)from + fieldofs);

		if (!s)
		{
			continue;
		}

		if (!Q_stricmp(s, match))
		{
			return from;
		}
	}

	return NULL;
}

/*
 * Returns entities that have origins
 * within a spherical area
 */
edict_t *
findradius(edict_t *from, const vec3_t org, float rad)
{
	vec3_t eorg;
	int j;

	if (!from)
	{
		from = g_edicts;
	}
	else
	{
		from++;
	}

	for ( ; from < &g_edicts[globals.num_edicts]; from++)
	{
		if (!from->inuse)
		{
			continue;
		}

		if (from->solid == SOLID_NOT)
		{
			continue;
		}

		for (j = 0; j < 3; j++)
		{
			eorg[j] = org[j] - (from->s.origin[j] +
					   (from->mins[j] + from->maxs[j]) * 0.5);
		}

		if (VectorLength(eorg) > rad)
		{
			continue;
		}

		return from;
	}

	return NULL;
}

/*
 * Searches all active entities for
 * the next one that holds the matching
 * string at fieldofs (use the FOFS() macro)
 * in the structure.
 *
 * Searches beginning at the edict after from,
 * or the beginning. If NULL, NULL will be
 * returned if the end of the list is reached.
 */
edict_t *
G_PickTarget(char *targetname)
{
	edict_t *ent = NULL;
	int num_choices = 0;
	edict_t *choice[MAXCHOICES];

	if (!targetname)
	{
		gi.dprintf("G_PickTarget called with NULL targetname\n");
		return NULL;
	}

	while (1)
	{
		ent = G_Find(ent, FOFS(targetname), targetname);

		if (!ent)
		{
			break;
		}

		choice[num_choices++] = ent;

		if (num_choices == MAXCHOICES)
		{
			break;
		}
	}

	if (!num_choices)
	{
		gi.dprintf("G_PickTarget: target %s not found\n", targetname);
		return NULL;
	}

	return choice[randk() % num_choices];
}

void
Think_Delay(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	G_UseTargets(ent, ent->activator);
	G_FreeEdict(ent);
}

/*
 * The global "activator" should be set to
 * the entity that initiated the firing.
 *
 * If self.delay is set, a DelayedUse entity
 * will be created that will actually do the
 * SUB_UseTargets after that many seconds have passed.
 *
 * Centerprints any self.message to the activator.
 *
 * Search for (string)targetname in all entities that
 * match (string)self.target and call their .use function
 */
static void
FireTargets(edict_t *ent, edict_t *activator)
{
	const unsigned was = G_TimesFreed(ent);
	edict_t *t;

	/* check for a delay */
	if (ent->delay)
	{
		/* create a temp object to fire at a later time */
		t = G_Spawn();
		t->classname = "DelayedUse";
		t->nextthink = level.time + ent->delay;
		t->think = Think_Delay;
		t->activator = activator;

		if (!activator)
		{
			gi.dprintf("Think_Delay with no activator\n");
		}

		t->message = ent->message;
		t->target = ent->target;
		t->killtarget = ent->killtarget;
		return;
	}

	/* print the message */
	if (activator && (ent->message) && !(activator->svflags & SVF_MONSTER))
	{
		gi.centerprintf(activator, "%s", ent->message);

		if (ent->noise_index)
		{
			gi.sound(activator, CHAN_AUTO, ent->noise_index, 1, ATTN_NORM, 0);
		}
		else
		{
			gi.sound(activator, CHAN_AUTO, gi.soundindex(
							"misc/talk1.wav"), 1, ATTN_NORM, 0);
		}
	}

	/* kill killtargets */
	if (ent->killtarget)
	{
		t = NULL;

		while ((t = G_Find(t, FOFS(targetname), ent->killtarget)))
		{
			/* decrement secret count if target_secret is removed */
			if (!Q_stricmp(t->classname,"target_secret"))
			{
				level.total_secrets--;
			}

			/* same deal with target_goal, but also turn off CD music if applicable */
			else if (!Q_stricmp(t->classname,"target_goal"))
			{
				level.total_goals--;

				if (level.found_goals >= level.total_goals)
				{
					gi.configstring (CS_CDTRACK, "0");
				}
			}

			G_FreeEdict(t);

			if (G_TimesFreed(ent) != was)
			{
				gi.dprintf("entity was removed while using killtargets\n");
				return;
			}
		}
	}

	/* fire targets */
	if (ent->target)
	{
		t = NULL;

		while ((t = G_Find(t, FOFS(targetname), ent->target)))
		{
			/* doors fire area portals in a specific way */
			if (!Q_stricmp(t->classname, "func_areaportal") &&
				(!Q_stricmp(ent->classname, "func_door") ||
				 !Q_stricmp(ent->classname, "func_door_rotating")))
			{
				continue;
			}

			if (t == ent)
			{
				gi.dprintf("WARNING: %s used itself.\n", t->classname);
			}
			else
			{
				if (t->use)
				{
					t->use(t, ent, activator);
				}
			}

			if (G_TimesFreed(ent) != was)
			{
				gi.dprintf("entity was removed while using targets\n");
				return;
			}
		}
	}
}

/*
 * The uses that have not come back yet, the last one first.
 * Targets that use each other in a circle, with no delay
 * between them, would never come back. An entity may use its
 * targets again from within, a trigger_counter ends that, but
 * not without an end, and one use sets off no more of them
 * than there can be entities.
 */
#define MAX_NESTED_USES 16
#define MAX_USES MAX_EDICTS

static const use_t *open_uses;
static int num_uses;

/* an error leaves the uses without a way back */
void
G_ResetUses(void)
{
	open_uses = NULL;
}

/* false if there is no end to what it does: the caller goes no further */
qboolean
G_OpenUse(use_t *use, const edict_t *ent, const char *what)
{
	const use_t *u;
	int nested = 0;

	if (!open_uses)
	{
		num_uses = 0;
	}

	if (num_uses > MAX_USES)
	{
		return false; /* on the way back from a circle */
	}

	for (u = open_uses; u; u = u->outer)
	{
		if (u->ent == ent)
		{
			nested++;
		}
	}

	if ((++num_uses > MAX_USES) || (nested > MAX_NESTED_USES))
	{
		num_uses = MAX_USES + 1;
		gi.dprintf("%s \"%s\": %s without an end\n",
				ent->classname, ent->targetname ? ent->targetname : "", what);
		return false;
	}

	use->ent = ent;
	use->outer = open_uses;
	open_uses = use;
	return true;
}

void
G_CloseUse(const use_t *use)
{
	open_uses = use->outer;
}

void
G_UseTargets(edict_t *ent, edict_t *activator)
{
	use_t use;

	if (!ent || !G_OpenUse(&use, ent, "its targets use each other"))
	{
		return;
	}

	FireTargets(ent, activator);
	G_CloseUse(&use);
}

static int
BeamArmor(const edict_t *ent)
{
	const int index = ArmorIndex(ent);

	return index ? ent->client->pers.inventory[index] : 0;
}

/*
 * A beam goes on behind what it hits, and passes over only that.
 * Two that overlap send it back and forth until one of them is
 * dead: false if it comes back and has hurt neither, nor what
 * armor they have. What a hit removed was hurt. To be asked
 * before the hit does its damage.
 *
 * A savegame can hold something that is hurt and never dies,
 * so there is a last hit, too. No two of the game need as many:
 * the makron has the most, 3000 and 2000 more until it is gone.
 */
#define MAX_BEAM_HITS 16384

qboolean
G_BeamGoesOn(beam_t *beam, const edict_t *hit)
{
	const edict_t *last = beam->hit[0];

	if (last && ((last->health < beam->health) || (BeamArmor(last) < beam->armor) ||
		(G_TimesFreed(last) != beam->was)))
	{
		beam->hit[0] = beam->hit[1] = NULL;
	}

	if ((hit == beam->hit[1]) || (++beam->num_hits > MAX_BEAM_HITS))
	{
		return false;
	}

	beam->hit[1] = beam->hit[0];
	beam->hit[0] = hit;
	beam->health = hit->health;
	beam->armor = BeamArmor(hit);
	beam->was = G_TimesFreed(hit);
	return true;
}

/*
 * A savegame and a map can hold any float, and the physics
 * can make one that is no number. These keep a position and
 * an angle so small that all who read them can take them.
 * They return true if they had to change something.
 *
 * No game gets to the first two by playing. What falls out of
 * the world, at 2080 units a second, needs 6 days. What turns
 * at 600 degrees a second, the most in a stock map, needs 20,
 * and goes no further than 2^30: a float has no room for the step
 * there. But what a monster dropped got any angle up to 2^31 until
 * February 2020, and is in the saves of that time. Past it, the
 * first that overflows is MSG_WriteAngle, at 2^31.5.
 */
#define MAX_POSITION (1 << 30)
#define MAX_TURNED 2147483648.0f /* the angles of an entity */
#define MAX_ANGLE (1 << 20) /* all others, and what is counted down */

qboolean
G_BoundNumbers(float *v, int count, float max)
{
	qboolean changed = false;
	int i;

	for (i = 0; i < count; i++)
	{
		if (!(fabs(v[i]) <= max))
		{
			v[i] = isnan(v[i]) ? 0 : (v[i] < 0) ? -max : max;
			changed = true;
		}
	}

	return changed;
}

qboolean
G_BoundPosition(vec3_t pos)
{
	return G_BoundNumbers(pos, 3, MAX_POSITION);
}

static qboolean
BoundTurns(float *angles, int count, float max)
{
	qboolean changed = false;
	int i;

	for (i = 0; i < count; i++)
	{
		if (!(fabs(angles[i]) <= max))
		{
			angles[i] = isfinite(angles[i]) ? fmodf(angles[i], 360) : 0;
			changed = true;
		}
	}

	return changed;
}

qboolean
G_BoundAngles(float *angles, int count)
{
	return BoundTurns(angles, count, MAX_ANGLE);
}

/*
 * Where an entity is, its size, and how it moves
 */
qboolean
G_BoundMotion(edict_t *ent)
{
	qboolean changed = BoundTurns(ent->s.angles, 3, MAX_TURNED);

	changed |= G_BoundAngles(&ent->yaw_speed, 1);
	changed |= G_BoundAngles(&ent->ideal_yaw, 1);
	changed |= G_BoundPosition(ent->s.origin);
	changed |= G_BoundPosition(ent->s.old_origin);
	changed |= G_BoundPosition(ent->mins);
	changed |= G_BoundPosition(ent->maxs);
	changed |= G_BoundPosition(ent->move_origin);
	changed |= G_BoundPosition(ent->movedir);
	changed |= G_BoundNumbers(ent->velocity, 3, MAX_SPEED);
	changed |= G_BoundNumbers(ent->avelocity, 3, MAX_SPEED);
	changed |= G_BoundNumbers(&ent->gravity, 1, MAX_SPEED);

	return changed;
}

/*
 * What a player sees, from the angles
 * of the view to those of the weapon
 */
void
G_BoundView(player_state_t *ps)
{
	G_BoundAngles(ps->viewangles, (float *)&ps->gunindex - ps->viewangles);
	G_BoundAngles(ps->blend, 4);
	G_BoundAngles(&ps->fov, 1);
}

/*
 * This is just a convenience function
 * for making temporary vectors for function calls
 */
const float *
tv(float x, float y, float z)
{
	static int index;
	static vec3_t vecs[8];
	float *v;

	/* use an array so that multiple
	   tempvectors won't collide
	   for a while */
	v = vecs[index];
	index = (index + 1) & 7;

	v[0] = x;
	v[1] = y;
	v[2] = z;

	return v;
}

/*
 * This is just a convenience function
 * for printing vectors
 */
const char *
vtos(const vec3_t v)
{
	static int index;
	static char str[8][32];
	char *s;

	/* use an array so that multiple vtos won't collide */
	s = str[index];
	index = (index + 1) & 7;

	Com_sprintf(s, 32, "(%i %i %i)", (int)v[0], (int)v[1], (int)v[2]);

	return s;
}

static vec3_t VEC_UP = {0, -1, 0};
static vec3_t MOVEDIR_UP = {0, 0, 1};
static vec3_t VEC_DOWN = {0, -2, 0};
static vec3_t MOVEDIR_DOWN = {0, 0, -1};

void
G_SetMovedir(vec3_t angles, vec3_t movedir)
{
	if (VectorCompare(angles, VEC_UP))
	{
		VectorCopy(MOVEDIR_UP, movedir);
	}
	else if (VectorCompare(angles, VEC_DOWN))
	{
		VectorCopy(MOVEDIR_DOWN, movedir);
	}
	else
	{
		AngleVectors(angles, movedir, NULL, NULL);
	}

	VectorClear(angles);
}

float
vectoyaw(vec3_t vec)
{
	float yaw;

	if (vec[PITCH] == 0)
	{
		yaw = 0;

		if (vec[YAW] > 0)
		{
			yaw = 90;
		}
		else if (vec[YAW] < 0)
		{
			yaw = -90;
		}
	}
	else
	{
		yaw = (int)(atan2(vec[YAW], vec[PITCH]) * 180 / M_PI);

		if (yaw < 0)
		{
			yaw += 360;
		}
	}

	return yaw;
}

void
vectoangles(const vec3_t value, vec3_t angles)
{
	float forward;
	float yaw, pitch;

	if ((value[1] == 0) && (value[0] == 0))
	{
		yaw = 0;

		if (value[2] > 0)
		{
			pitch = 90;
		}
		else
		{
			pitch = 270;
		}
	}
	else
	{
		if (value[0])
		{
			yaw = (int)(atan2(value[1], value[0]) * 180 / M_PI);
		}
		else if (value[1] > 0)
		{
			yaw = 90;
		}
		else
		{
			yaw = -90;
		}

		if (yaw < 0)
		{
			yaw += 360;
		}

		forward = sqrt(value[0] * value[0] + value[1] * value[1]);
		pitch = (int)(atan2(value[2], forward) * 180 / M_PI);

		if (pitch < 0)
		{
			pitch += 360;
		}
	}

	angles[PITCH] = -pitch;
	angles[YAW] = yaw;
	angles[ROLL] = 0;
}

char *
G_CopyString(const char *in)
{
	char *out;

	if (!in)
	{
		return NULL;
	}

	out = gi.TagMalloc(strlen(in) + 1, TAG_LEVEL);
	strcpy(out, in);
	return out;
}

void
G_InitEdict(edict_t *e)
{
	if (!e)
	{
		return;
	}

	e->inuse = true;
	e->classname = "noclass";
	e->gravity = 1.0;
	e->s.number = e - g_edicts;
}

/*
 * Either finds a free edict, or allocates a
 * new one.  Try to avoid reusing an entity
 * that was recently freed, because it can
 * cause the client to think the entity
 * morphed into something else instead of
 * being removed and recreated, which can
 * cause interpolated angles and bad trails.
 */
#define POLICY_DEFAULT		0
#define POLICY_DESPERATE	1

static edict_t *
G_FindFreeEdict(int policy)
{
	edict_t *e;

	for (e = g_edicts + game.maxclients + 1 ; e < &g_edicts[globals.num_edicts] ; e++)
	{
		/* the first couple seconds of server time can involve a lot of
		   freeing and allocating, so relax the replacement policy
		*/
		if (!e->inuse && (policy == POLICY_DESPERATE || e->freetime < 2.0f || (level.time - e->freetime) > 0.5f))
		{
			G_InitEdict (e);
			return e;
		}
	}

	return NULL;
}

edict_t *
G_SpawnOptional(void)
{
	edict_t	*e = G_FindFreeEdict (POLICY_DEFAULT);

	if (e)
	{
		return e;
	}

	if (globals.num_edicts >= game.maxentities)
	{
		return G_FindFreeEdict (POLICY_DESPERATE);
	}

	e = &g_edicts[globals.num_edicts++];
	G_InitEdict (e);

	return e;
}

edict_t *
G_Spawn(void)
{
	edict_t *e = G_SpawnOptional();

	if (!e)
	{
		gi.error("%s: no free edicts", __func__);
	}

	return e;
}

/*
 * How often each slot was freed. Whoever goes on with something
 * after a call that can remove it, its step into a trigger say,
 * asks before and after: another number means that it is gone.
 * What is in the slot cannot tell, there can be something new,
 * of the same class even. Nothing else empties a slot in the
 * middle of a frame: a player stays, and so does the body of one.
 */
static unsigned times_freed[GAME_MAX_ENTITIES];

unsigned
G_TimesFreed(const edict_t *ent)
{
	return times_freed[ent - g_edicts];
}

/*
 * Marks the edict as free
 */
void
G_FreeEdict(edict_t *ed)
{
	if (!ed)
	{
		return;
	}

	gi.unlinkentity(ed); /* unlink from world */

	if (deathmatch->value || coop->value)
	{
		if ((ed - g_edicts) <= (maxclients->value + BODY_QUEUE_SIZE))
		{
			return;
		}
	}
	else
	{
		if ((ed - g_edicts) <= maxclients->value)
		{
			return;
		}
	}

	times_freed[ed - g_edicts]++;
	memset(ed, 0, sizeof(*ed));
	ed->classname = "freed";
	ed->freetime = level.time;
	ed->inuse = false;
}

void
G_TouchTriggers(edict_t *ent)
{
	unsigned was, was_hit[MAX_EDICTS];
	int i, num;
	edict_t *touch[MAX_EDICTS], *hit;

	if (!ent)
	{
		return;
	}

	/* dead things don't activate triggers! */
	if ((ent->client || (ent->svflags & SVF_MONSTER)) && (ent->health <= 0))
	{
		return;
	}

	num = gi.BoxEdicts(ent->absmin, ent->absmax, touch,
			MAX_EDICTS, AREA_TRIGGERS);
	was = G_TimesFreed(ent);

	for (i = 0; i < num; i++)
	{
		was_hit[i] = G_TimesFreed(touch[i]);
	}

	/* be careful, it is possible to have an entity in this
	   list removed before we get to it (killtriggered) */
	for (i = 0; i < num; i++)
	{
		/* and so can what touches them */
		if (G_TimesFreed(ent) != was)
		{
			return;
		}

		hit = touch[i];

		if (!hit->inuse || (G_TimesFreed(hit) != was_hit[i]))
		{
			continue;
		}

		if (!hit->touch)
		{
			continue;
		}

		hit->touch(hit, ent, NULL, NULL);
	}
}

/*
 * Call after linking a new trigger
 * in during gameplay to force all
 * entities it covers to immediately
 * touch it
 */
void
G_TouchSolids(edict_t *ent)
{
	int i, num;
	edict_t *touch[MAX_EDICTS], *hit;

	if (!ent)
	{
		return;
	}

	num = gi.BoxEdicts(ent->absmin, ent->absmax, touch,
			MAX_EDICTS, AREA_SOLID);

	/* be careful, it is possible to have an entity in this
	   list removed before we get to it (killtriggered) */
	for (i = 0; i < num; i++)
	{
		hit = touch[i];

		if (!hit->inuse)
		{
			continue;
		}

		if (ent->touch)
		{
			ent->touch(hit, ent, NULL, NULL);
		}

		if (!ent->inuse)
		{
			break;
		}
	}
}

/*
 * Kills all entities that would touch the
 * proposed new positioning of ent. Ent s
 * hould be unlinked before calling this!
 */
qboolean
KillBox(edict_t *ent)
{
	unsigned was;
	trace_t tr;

	if (!ent)
	{
		return false;
	}

	was = G_TimesFreed(ent);

	while (1)
	{
		tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, ent->s.origin,
				NULL, MASK_PLAYERSOLID);

		if (!tr.ent)
		{
			break;
		}

		/* nail it */
		T_Damage(tr.ent, ent, ent, vec3_origin, ent->s.origin, vec3_origin,
				100000, 0, DAMAGE_NO_PROTECTION, MOD_TELEFRAG);

		/* if we didn't kill it, fail, and
		   if its targets removed who did it */
		if (tr.ent->solid || (G_TimesFreed(ent) != was))
		{
			return false;
		}
	}

	return true; /* all clear */
}
