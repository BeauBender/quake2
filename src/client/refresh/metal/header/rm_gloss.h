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
 * Floors and metal that answer the room's lamps (r_rt_gloss, TASK430), in
 * Ray traced alone: each lamp as a long soft streak toward the eye, the
 * room as a dim blur, and damp patches on floors near a liquid, a pipe or
 * under a grating. It has no row in the effect table and no pass: it is a
 * part of the direct light's detail unit (rm_rtdir.metal with
 * rm_rtgloss.h), behind one test of its strength. What is shiny is
 * TASK451's table of classes (rm_material.c), read here for the map's
 * triangles. The scene's side is rm_gloss.c, the arithmetic
 * common/mtl_gloss_math.h.
 *
 * =======================================================================
 */

#ifndef RM_GLOSS_H
#define RM_GLOSS_H

#include "../common/mtl_shader_math.h"
#include "../common/mtl_material_math.h"
#include "../common/mtl_gloss_math.h"

/* what the kernel is told (struct rm_gloss in rm_rtgloss.h), 20 bytes */
typedef struct
{
	float strength;    /* r_rt_gloss as it is used; 0: off */
	float head;        /* what the view's light is traced at (TASK433), 1 without head room */
	unsigned ntris;    /* the back end's: the triangles of the map's table, 0 without one */
	unsigned nspots;   /* and its damp places */
	float top;         /* the part of a wall's top that a traced value may reach: 1 over the head room, 1 without it */
} rm_gloss_t;

_Static_assert(sizeof(rm_gloss_t) == 20, "rm_gloss's 20 bytes in rm_rtgloss.h");

/* what a face of the map is to the table */
typedef struct
{
	int klass;    /* rm_material_class of its picture */
	int liquid;   /* a liquid whose banks are damp: water and slime, not lava */
} rm_gloss_face_t;

/* how far a damp place reaches, in units: the bank of a liquid, the floor under a pipe, and under a grating */
#define RM_GLOSS_REACH_LIQUID 200.0f
#define RM_GLOSS_REACH_PIPE 120.0f
#define RM_GLOSS_REACH_GRATE 110.0f
#define RM_GLOSS_BELOW 40.0f   /* a pipe's and a grating's place is this far under them, where their floor is */
#define RM_GLOSS_APART 0.8f    /* no two places nearer to each other than this share of the later one's reach */

/* a class's word for one of its triangles (mtl_gloss_word); up is the face's normal's z */
unsigned rm_gloss_class_word(int klass, float up);

/*
 * The map's table (common/mtl_gloss_math.h) into out, which holds nwords
 * words: MTL_GLOSS_HEAD and one a triangle of the nindices indices. Each
 * face's triangles take their class's word; the sky, a liquid and a face
 * one sees through take none. The damp places: the corners and the middles
 * of the edges of a liquid's triangles that face up, the middle of a pipe's
 * face and of a grating's that is a floor, RM_GLOSS_BELOW lower; none
 * nearer than RM_GLOSS_APART of its reach to one before it, MTL_GLOSS_SPOTS at most, in
 * the faces' order. A face whose indices or vertices are outside the
 * buffers is left out. The number of damp places, or -1 when out is too
 * small or missing.
 */
long rm_gloss_map(const rm_surfrec_t *recs, const rm_gloss_face_t *faces, long nrecs, const rm_wvert_t *verts,
		unsigned long nverts, const unsigned *indices, unsigned long nindices, unsigned *out, unsigned long nwords);

#ifdef RM_LOCAL_H
void RM_Gloss_Init(void);

/* another map, or the back end opened anew: the table of the one before is given up */
void RM_Gloss_Map(void);

/*
 * The mirror of the view that is set next: head is what its light is
 * traced at, 1 without head room. The map's table (rm_gloss_map) is made
 * at the first view that has r_rt_gloss on, and given up at one without it.
 */
void RM_Gloss_View(float head, float top);
#endif

/* the mirror of the next traced view (copied; its ntris and nspots are the back end's own); NULL or a strength of 0 for none */
void rmb_rtdir_set_gloss(const rm_gloss_t *g);

/* the map's table, n words (copied); NULL or too few for none. 1, or 0 when it cannot be kept */
int rmb_rtdir_set_gloss_map(const unsigned *words, unsigned long n);

#endif /* RM_GLOSS_H */
