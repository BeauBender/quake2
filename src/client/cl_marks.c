/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * =======================================================================
 *
 * The client's side of the shot marks (TASK427): header/marks.h says
 * what each function does.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>

#include "header/client.h"
#include "header/marks.h"

/* the faces that take no mark: the sky, water, glass and what is never drawn */
#define MARK_NO_FLAGS (SURF_SKY | SURF_WARP | SURF_TRANS33 | SURF_TRANS66 | SURF_NODRAW)
#define MARK_FACING 0.05f       /* the face is turned to where the shot came from by at least this */
#define MARK_CLOSE 0.5f         /* a shot's line starts this far off where a wall beside it leaves no more room */
#define MARK_STEP 0.25f         /* a blast's place is moved by this, out of the face it lies on */
#define MARK_BLAST_FAR 0.6f     /* a blast's mark at the end of its reach is this much smaller */

static int
mark_finite(const vec3_t v)
{
	return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

/* 1 when the line that ended as tr found a face of the map that takes a mark */
static int
mark_face(const trace_t *tr)
{
	return !tr->startsolid && !tr->allsolid && (tr->fraction < 1.0f) && tr->surface &&
		!(tr->surface->flags & MARK_NO_FLAGS) && mark_finite(tr->endpos) && mark_finite(tr->plane.normal);
}

int
CL_MarkShotAt(cl_marktrace_t trace, const vec3_t pos, const vec3_t back, cl_markhit_t *hit)
{
	vec3_t dir, start, end;
	trace_t tr;
	float len;

	if (!trace || !hit || !mark_finite(pos) || !mark_finite(back))
	{
		return 0;
	}

	len = sqrtf(DotProduct(back, back));

	if (!(len > 0.0f) || !isfinite(len))
	{
		return 0;
	}

	VectorScale(back, 1.0f / len, dir);
	VectorMA(pos, CL_MARK_AHEAD, dir, start);
	VectorMA(pos, -CL_MARK_BEHIND, dir, end);
	tr = trace(start, end);

	if (tr.startsolid)
	{
		/* another wall, or a closed door, is nearer than that in front of this one */
		VectorMA(pos, MARK_CLOSE, dir, start);
		tr = trace(start, end);
	}

	if (!mark_face(&tr) || !(DotProduct(tr.plane.normal, dir) >= MARK_FACING))
	{
		return 0;
	}

	VectorCopy(tr.endpos, hit->at);
	VectorCopy(tr.plane.normal, hit->normal);
	VectorClear(hit->way);
	hit->scale = 1.0f;
	return 1;
}

int
CL_MarkOwn(const vec3_t eye, const vec3_t forward, const vec3_t pos, vec3_t way)
{
	float len;

	VectorSubtract(pos, eye, way);
	len = sqrtf(DotProduct(way, way));

	if (mark_finite(way) && (len > 1.0f) && (DotProduct(way, forward) >= CL_MARK_AIM * len))
	{
		VectorScale(way, 1.0f / len, way);
		return 1;
	}

	VectorClear(way);
	return 0;
}

float
CL_MarkSize(int kind, int own, const char *gun)
{
	if (kind == CL_MARK_BULLET)
	{
		return !own ? 0.6f : (gun && strstr(gun, "v_chain")) ? 0.8f : 1.0f;
	}

	return ((kind == CL_MARK_SHELL) && !own) ? 0.8f : 1.0f;
}

/*
 * The place of a blast, where a line can start. A grenade lies a 32nd of a unit off the floor, and the message cuts its
 * place to an eighth, towards 0: on every floor at 0 or above it then is in the floor's plane, which counts as solid, and
 * so does a line along it. It is moved off by MARK_STEP, up first, and along two or three axes in a corner.
 */
static void
mark_clear(cl_marktrace_t trace, const vec3_t pos, vec3_t at)
{
	static const float way[3] = { 0.0f, MARK_STEP, -MARK_STEP };
	int i;

	for (i = 0; i < 27; i++)
	{
		at[0] = pos[0] + way[i / 9];
		at[1] = pos[1] + way[i / 3 % 3];
		at[2] = pos[2] + way[i % 3];

		if (!trace(at, at).startsolid)
		{
			return;
		}
	}

	VectorCopy(pos, at);
}

/* 1 when what the line tr found lies on the face of one of the n hits */
static int
mark_found(const cl_markhit_t *hits, int n, const trace_t *tr)
{
	int i;

	for (i = 0; i < n; i++)
	{
		vec3_t to;

		VectorSubtract(tr->endpos, hits[i].at, to);

		if ((DotProduct(tr->plane.normal, hits[i].normal) > 0.98f) && (fabsf(DotProduct(to, hits[i].normal)) < 1.5f))
		{
			return 1;
		}
	}

	return 0;
}

int
CL_MarkBlastAt(cl_marktrace_t trace, const vec3_t pos, cl_markhit_t hits[CL_MARK_BLAST_HITS])
{
	vec3_t from;
	int i, n = 0;

	if (!trace || !hits || !mark_finite(pos))
	{
		return 0;
	}

	mark_clear(trace, pos, from);

	for (i = 0; i < CL_MARK_BLAST_HITS; i++)
	{
		vec3_t end;
		trace_t tr, foot;

		VectorCopy(from, end);
		end[i / 2] += (i & 1) ? CL_MARK_BLAST : -CL_MARK_BLAST;
		tr = trace(from, end);

		if (!mark_face(&tr))
		{
			continue;
		}

		/* the face looks at the blast */
		if (!((i & 1) ? (tr.plane.normal[i / 2] < 0.0f) : (tr.plane.normal[i / 2] > 0.0f)))
		{
			continue;
		}

		/* a slanted wall is met by two or three of the lines, and is marked once, at the place of it nearest to the blast */
		VectorMA(from, -CL_MARK_BLAST, tr.plane.normal, end);
		foot = trace(from, end);

		if (mark_face(&foot) && (DotProduct(foot.plane.normal, tr.plane.normal) > 0.98f))
		{
			tr = foot;
		}

		if (mark_found(hits, n, &tr))
		{
			continue;
		}

		VectorCopy(tr.endpos, hits[n].at);
		VectorCopy(tr.plane.normal, hits[n].normal);
		VectorClear(hits[n].way);
		hits[n].scale = 1.0f - MARK_BLAST_FAR * tr.fraction;
		n++;
	}

	return n;
}

int
CL_MarkText(char *buf, size_t len, int kind, const cl_markhit_t *hit)
{
	int n;

	if (!buf || !len || !hit)
	{
		return 0;
	}

	/* nine digits give a float back to the bit */
	n = snprintf(buf, len, "r_mark %d %.9g %.9g %.9g %.9g %.9g %.9g %.9g", kind, (double)hit->at[0],
			(double)hit->at[1], (double)hit->at[2], (double)hit->normal[0], (double)hit->normal[1],
			(double)hit->normal[2], (double)hit->scale);

	/* the way the shot flew, when somebody knows it */
	if ((n > 0) && ((size_t)n < len) && DotProduct(hit->way, hit->way))
	{
		n += snprintf(buf + n, len - (size_t)n, " %.9g %.9g %.9g", (double)hit->way[0], (double)hit->way[1],
				(double)hit->way[2]);
	}

	if ((n <= 0) || ((size_t)n >= len))
	{
		buf[0] = '\0';
		return 0;
	}

	return n;
}

/* the map's first model, so that no door, lift or monster takes a mark. A door or a lift of the last frame that is nearer
   ends the line, with no face: what is behind it takes none (CL_PMpointcontents goes through them in the same way) */
static trace_t
CL_MarkTrace(const vec3_t start, const vec3_t end)
{
	trace_t tr = CM_BoxTrace(start, end, vec3_origin, vec3_origin, 0, MASK_SOLID);
	int i;

	for (i = 0; i < cl.frame.num_entities; i++)
	{
		const entity_state_t *ent = &cl_parse_entities[(cl.frame.parse_entities + i) & (MAX_PARSE_ENTITIES - 1)];
		const cmodel_t *cmodel = (ent->solid == 31) ? CL_ClipModel(ent->modelindex) : NULL;   /* 31: a brush model */
		trace_t part;

		if (!cmodel)
		{
			continue;
		}

		part = CM_TransformedBoxTrace(start, end, vec3_origin, vec3_origin, cmodel->headnode, MASK_SOLID,
				ent->origin, ent->angles);

		if (part.startsolid || part.allsolid || (part.fraction < tr.fraction))
		{
			tr = part;
			tr.surface = NULL;
		}
	}

	return tr;
}

static void
CL_MarkSend(int kind, const cl_markhit_t *hit)
{
	char text[256];

	if (CL_MarkText(text, sizeof(text), kind, hit))
	{
		Cmd_ExecuteString(text);
	}
}

/* the renderer's command: without it there is nobody to hand a mark to, and switched off nobody wants one */
static int
CL_MarksOn(void)
{
	return Cmd_Exists("r_mark") && (Cvar_VariableValue("r_marks") != 0.0f);
}

void
CL_MarkShot(int kind, const vec3_t pos, const vec3_t back)
{
	cl_markhit_t hit;

	if (!CL_MarksOn())
	{
		return;
	}

	if (CL_MarkShotAt(CL_MarkTrace, pos, back, &hit))
	{
		if ((kind == CL_MARK_BULLET) || (kind == CL_MARK_SHELL))
		{
			hit.scale = CL_MarkSize(kind, CL_MarkOwn(cl.refdef.vieworg, cl.v_forward, hit.at, hit.way),
					cl.configstrings[CS_MODELS + (cl.frame.playerstate.gunindex & (MAX_MODELS - 1))]);
		}

		CL_MarkSend(kind, &hit);
	}
}

void
CL_MarkBlast(int kind, const vec3_t pos)
{
	cl_markhit_t hits[CL_MARK_BLAST_HITS];
	int i, n;

	if (!CL_MarksOn())
	{
		return;
	}

	n = CL_MarkBlastAt(CL_MarkTrace, pos, hits);

	for (i = 0; i < n; i++)
	{
		CL_MarkSend(kind, &hits[i]);
	}
}
