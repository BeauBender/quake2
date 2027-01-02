/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * TASK459: what the passes that walk a mirrored ray are handed besides the
 * frame's table of its models: rm_rtdir.metal's detail unit for polished
 * metal and floors, rm_rtwater.metal for water. No unit of its own.
 *
 * =======================================================================
 */

#ifndef RM_RTMIRROR_H
#define RM_RTMIRROR_H

/* rm_burst_u_t (header/rm_burst.h), which rm_burst.metal reads too */
struct rm_mirror_burst
{
	float4 m0, m1, m2;   /* the rows that take a place from the middle, in units, into the ellipsoid's own space, whose rim is at 1 */
	float4 eye;          /* the eye from the middle; w: the age in seconds */
	float4 fwd;          /* the view's direction; w: the life in seconds */
	float4 light;        /* the light of the room at the burst; w: how strong the fire's light is */
	float a, b;
	float col;           /* how much the burst is a column (mtl_burst_column) */
	uint seed;
};

static_assert(sizeof(rm_mirror_burst) == 112, "rm_burst_u_t's 112 bytes");

/* rm_burst_list_t (header/rm_burst.h) */
struct rm_mirror_u
{
	uint n;              /* how many of u are bursts of the view */
	uint models;         /* 1: r_rt_mirror_models is on, and a mirrored model stands in the room's light */
	uint frame;          /* the frame's number, as the table of the models' new light has it */
	uint relit;          /* 1: that table is bound */
	rm_mirror_burst u[4];
};

static_assert(sizeof(rm_mirror_u) == 464, "rm_burst_list_t's 464 bytes");

#endif
