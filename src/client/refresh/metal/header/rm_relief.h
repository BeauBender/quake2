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
 * The worked shape of a wall (TASK429, second part): what stands out of its
 * face and what lies behind it, bars, holes, frames and grooves, as a list for
 * each texture. Pure (the C library alone), beside rm_detail.c, whose table
 * says which wall has one. tests/unit/test_rm_relief.c.
 *
 * =======================================================================
 */

#ifndef RM_RELIEF_H
#define RM_RELIEF_H

/* the rows of the table */
enum
{
	RM_RELIEF_NONE,
	RM_RELIEF_GGRAT4_2,
	RM_RELIEF_GGRAT4_1,
	RM_RELIEF_GRATE2_5,
	RM_RELIEF_GRATE2_2,
	RM_RELIEF_DIAMONDS,
	RM_RELIEF_METAL2_2,
	RM_RELIEF_LEAD1_2,
	RM_RELIEF_METL5B_1,
	RM_RELIEF_GRATE1_4,
	RM_RELIEF_GRATE1_2,
	RM_RELIEF_GRATE1_1,
	RM_RELIEF_GRATE2_7,
	RM_RELIEF_GRNX2_7,
	RM_RELIEF_GREEN3_3,
	RM_RELIEF_BLUM12_1,
	RM_RELIEF_BLUME6_2,
	RM_RELIEF_METAL3_2,
	RM_RELIEF_METAL3_3,
	RM_RELIEF_ROCKS19_1,
	RM_RELIEF_COUNT
};

/* what a shape is, seen from the front */
enum
{
	RM_RELIEF_FLAT,      /* a level place at height h: a hole or a plate */
	RM_RELIEF_RIB,       /* a round bar along its longer side, h at its middle and low at its edges */
	RM_RELIEF_SLAT,      /* a slat that leans out: low at its upper edge, h at its lower one */
	RM_RELIEF_NET        /* grooves across the whole wall both ways aslant, x1 wide, dx apart along either side, through x0 and -y0 on the upper edge: plates on a point, each a little askew */
};

/*
 * A shape: its rectangle in the wall's texels, which are units, its height
 * over the face (less than 0: behind it), and low, a second height. soft is
 * the width of its edge. It is repeated nx times each dx to the right and ny
 * times each dy down. Later ones are put over the earlier.
 */
typedef struct
{
	int kind;
	float x0, y0, x1, y1;
	float h, low, soft;
	int nx, ny;
	float dx, dy;
} rm_relief_shape_t;

typedef struct
{
	const rm_relief_shape_t *shapes;
	int nshapes;
	float deep;      /* the lowest height of them, behind the face */
	float high;      /* and the highest, over it */
	float bend;      /* how far a bar is out of line on a panel at the most, in units */
	float plate;     /* how much of a plate's own marks it takes: dents and scratches */
	int whole;       /* it runs on without a seam: no panel is told from the next; MTL_RELIEF_STONE: and it is stone */
	float rivet;     /* the size of its rivets, of a metal2_1's */
	float collar;    /* how wide the ring is that a large bolt sits on, from its middle, in units; 0 none */
	float painted;   /* how high the light places of its picture stand over its dark ones, in units: flakes and folds that no list of shapes has */
	float folds;     /* the same in a larger size, of stone, which is broken into steps then */
	int mossy;       /* its moss is only where the wet stays; the rest of it goes */
} rm_relief_t;

/* a row, NULL outside the table */
const rm_relief_t *rm_relief(int row);

/* what a wall is made from: its size in units, its picture's colour at a place in units, and its painted rivets, n pairs of x and y */
typedef struct
{
	int w, h;
	void (*color)(void *arg, float u, float v, float *rgb);
	void *arg;
	const float *rivets;
	int nrivets;
	float rivet;     /* their radius */
} rm_relief_wall_t;

/*
 * The heights of a wall, MTL_DETAIL_DENSITY a unit, in units over its face,
 * which the caller frees; NULL without memory. The shapes are the row's, with
 * edges that noise has worn and each of a repeated one a little out of its
 * place, and with them what the picture's own light and dark says (painted).
 */
float *rm_relief_heights(const rm_relief_t *r, const rm_relief_wall_t *wall);

/*
 * The wall's colour without the light and dark that is painted on its
 * shapes: 2 texels a unit, RGB of an RGBA picture. A place on a shape or a
 * rivet has the colour of what is level round it, and the whole is made so
 * much lighter or darker that the wall with its shapes' shade has, over some
 * units, the light that the picture has, but hardly lighter than it was.
 * 0 without memory.
 */
int rm_relief_plain(const rm_relief_t *r, const rm_relief_wall_t *wall, const float *heights, unsigned char *plain);

/* the shape's two leans and its height into red, green and alpha of the picture shapes, which goes with plain */
void rm_relief_shapes(const rm_relief_t *r, int w, int h, const float *heights, unsigned char *shapes);

/*
 * The rows 0 to n of a loop, shared over the machine's cores: fn is called
 * with run of them at a time, from and to, each call on whatever core is
 * free, and comes back when all are done. No row may read what another
 * writes: then what is made is the same bytes whatever the number of cores.
 * Where the system has no way to share them, fn takes them all at once.
 */
#define RM_RELIEF_RUN 16    /* rows of texels at a time */
void rm_relief_rows(int n, int run, void *arg, void (*fn)(void *arg, int from, int to));

/* for the tests: 0 as the caller says; above it, so many rows at a time whatever the caller says; below it, all of them on the caller's thread */
extern int rm_relief_run;

#endif
