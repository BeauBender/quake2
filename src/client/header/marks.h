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
 * The client's side of the shot marks (TASK427, docs/runbook/TASK427.md):
 * from a hit the server told of (a temp entity, cl_tempentities.c) to the
 * renderer's command r_mark. The client finds the face of the map behind
 * the hit with the collision model: a door, a lift, a monster and the sky
 * give no mark, and a door or a lift keeps one off what is behind it.
 * Nothing goes over the network
 * or into a saved game, and no struct of the renderer's API changes: the
 * hit is the text of a console command the renderer registers.
 *
 * =======================================================================
 */

#ifndef CL_MARKS_H
#define CL_MARKS_H

#include "../../common/header/common.h"

/* the kinds of mark, the numbers of the renderer's RM_MARK_* (the test holds them equal); the client includes no
   header of the renderer for them */
#define CL_MARK_BULLET 0
#define CL_MARK_SHELL 1
#define CL_MARK_BLASTER 2
#define CL_MARK_RAIL 3
#define CL_MARK_ROCKET 4
#define CL_MARK_GRENADE 5

#define CL_MARK_AHEAD 4.0f      /* a shot's trace starts this far in front of the hit */
#define CL_MARK_BEHIND 8.0f     /* and ends this far behind it */
#define CL_MARK_BLAST 44.0f     /* how far a blast marks */
#define CL_MARK_BLAST_HITS 6    /* along each axis, both ways */

/* a line through the map, as CM_BoxTrace(start, end, no box, the world, MASK_SOLID); no surface where it ends at a door */
typedef trace_t (*cl_marktrace_t)(const vec3_t start, const vec3_t end);

#define CL_MARK_AIM 0.96f       /* a hit this near the middle of the view (a cosine, 16 degrees) is the player's own shot */

/* where a mark goes: the place, the face's normal, the mark's size (1: the kind's own) and the way the shot flew
   (unit length, or all 0: nobody knows) */
typedef struct
{
	vec3_t at;
	vec3_t normal;
	float scale;
	vec3_t way;
} cl_markhit_t;

/*
 * The mark of a shot that hit at pos, back the way it came from (or the
 * normal of what it hit; any length): 1 with *hit, or 0 when trace finds
 * no face of the map within reach of pos, the face is sky, water,
 * translucent or not drawn, the line starts in a wall, or the face is
 * turned away from back.
 */
int CL_MarkShotAt(cl_marktrace_t trace, const vec3_t pos, const vec3_t back, cl_markhit_t *hit);

/*
 * The marks of a blast at pos: one for each of the six axis directions
 * in which trace finds a face that takes a mark within CL_MARK_BLAST,
 * smaller the farther it is. The count, with hits[] filled.
 */
int CL_MarkBlastAt(cl_marktrace_t trace, const vec3_t pos, cl_markhit_t hits[CL_MARK_BLAST_HITS]);

/*
 * TASK436. The message of a bullet's or a pellet's hit says neither who
 * shot nor from where. 1 when the hit at pos is the player's own as far
 * as the client can tell: it lies in front of the view at eye within
 * CL_MARK_AIM of where that looks along forward (unit length), which
 * holds every pellet of the super shotgun. way is then the way the shot
 * flew, and else all 0: a soldier's shot leaves a straight one's mark.
 */
int CL_MarkOwn(const vec3_t eye, const vec3_t forward, const vec3_t pos, vec3_t way);

/* the size of a bullet's or a pellet's mark: the player's machine gun 1, the chaingun (gun is the name of the model
   in the player's hand) and a pellet smaller, a soldier's gun (own is 0) the smallest; 1 for every other kind */
float CL_MarkSize(int kind, int own, const char *gun);

/* the text of the renderer's command for a mark of kind (the renderer's RM_MARK_*): its length, 0 when it does not fit */
int CL_MarkText(char *buf, size_t len, int kind, const cl_markhit_t *hit);

/* a temp entity's hit: traced through the loaded map and handed to the renderer, when it has the command r_mark */
void CL_MarkShot(int kind, const vec3_t pos, const vec3_t back);
void CL_MarkBlast(int kind, const vec3_t pos);

#endif /* CL_MARKS_H */
