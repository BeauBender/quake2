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
 * The pure part of ref_metal's shot marks (TASK427,
 * docs/runbook/TASK427.md): the marks a bullet, a shell, a blaster bolt,
 * the railgun, a rocket and a grenade leave on the faces of the map.
 * What a hit is (the arguments of the command r_mark, which the client
 * runs for a hit it was told of), which face takes a mark, the mark cut
 * to that face, the ring that holds the marks with the oldest fading
 * first, the vertices of a frame, and the picture the marks are drawn
 * from, which is made here and read from no file. rm_marks.c, held by
 * tests/unit/test_rm_marks.c; the C library alone, no Metal and no
 * engine state.
 *
 * =======================================================================
 */

#ifndef RM_MARKS_H
#define RM_MARKS_H

#include <stddef.h>

#include "rm_detail.h"   /* RM_DETAIL_WALLS */

/* the kinds, the first argument of r_mark; never renumbered (the client writes them) */
#define RM_MARK_BULLET 0    /* the machinegun's and the chaingun's bullet */
#define RM_MARK_SHELL 1     /* one pellet of a shotgun */
#define RM_MARK_BLASTER 2   /* a blaster or hyperblaster bolt */
#define RM_MARK_RAIL 3      /* the railgun's slug */
#define RM_MARK_ROCKET 4    /* a rocket's blast */
#define RM_MARK_GRENADE 5   /* a grenade's blast */
#define RM_MARK_KINDS 6

#define RM_MARK_MAX 512         /* the entries the ring holds: a mark takes one, a blast over many faces several */
#define RM_MARK_VERTS 48        /* the vertices of one entry: 16 triangles */
#define RM_MARK_PARTS 16        /* the most entries of one mark: 256 triangles */
#define RM_MARK_FACES 1024      /* the faces one mark is cut to at most: a map of very many small ones does not stall it */
#define RM_MARK_LIFE 120.0f     /* the seconds a mark stays */
#define RM_MARK_FADE 15.0f      /* the last seconds of them, in which it fades */
#define RM_MARK_CROWD 96        /* the oldest entries of a full ring, which fade by their rank */
#define RM_MARK_NEAR 0.8f       /* two marks lie over each other when their middles are nearer than this times both halves */
#define RM_MARK_LIFT 0.1f       /* how far a mark lies in front of its face, in map units */
#define RM_MARK_ARGS 8          /* the arguments of r_mark after its name */
#define RM_MARK_ARGS_WAY 11     /* with the way the shot flew after them (TASK436) */
#define RM_MARK_WEAR 0.55f      /* two dents wear each other when their middles are nearer than this times both halves */
#define RM_MARK_WALLS RM_DETAIL_WALLS   /* the pictures with detail (r_detail) that one map's marks can lie on (TASK436): every row of the table */
#define RM_MARK_WORN 0.25f      /* what a dent keeps of its form for each 1 it is worn by */
#define RM_MARK_WORN_MIN 1.0e-6f /* and at the least: no form that is seen, and never 0, which tells the fragment that it is no dent */
#define RM_MARK_GRAZE 1.25f     /* a bullet's mark drawn out by this or more is a graze, with a picture of its own */
#define RM_MARK_STRETCH 2.5f    /* the most a slanted shot's mark is drawn out */
#define RM_MARK_COORD 65536.0f  /* no hit lies farther from the map's origin */
#define RM_MARK_MIN_SCALE 0.25f
#define RM_MARK_MAX_SCALE 1.0f

/* the picture: RM_MARK_TILES tiles of RM_MARK_TILE texels square, RM_MARK_COLS in a row, in the upper half the
   colours and in the lower half, RM_MARK_TEX_H / 2 below each, its relief. A bullet and a pellet have
   RM_MARK_VARIANTS tiles each and RM_MARK_GRAZES more for a graze, after the other kinds' one each */
#define RM_MARK_TILE 128
#define RM_MARK_COLS 4
#define RM_MARK_VARIANTS 4
#define RM_MARK_GRAZES 2
#define RM_MARK_TILES 16
#define RM_MARK_TEX_W (RM_MARK_TILE * RM_MARK_COLS)
#define RM_MARK_TEX_H (RM_MARK_TILE * 8)
#define RM_MARK_GLOW 1.2f       /* the seconds a blaster's burn glows */

/* a hit: where, the normal of what was hit (unit length), the kind, its size (1: the kind's own) and the way the
   shot flew (unit length; all 0 when nobody knows, and the mark is a straight shot's). wall is the caller's, set
   before each rm_mark_clip: which of the RM_MARK_WALLS pictures with detail the face has, 1 the first, 0 for none */
typedef struct
{
	float origin[3];
	float normal[3];
	float scale;
	int kind;
	float way[3];
	int wall;
} rm_mark_hit_t;

/* one entry: a mark, or a part of one whose triangles need several. When the mark was made, and triangles cut to the
   faces it lies on */
typedef struct
{
	float time;
	int kind;
	int part;                           /* which of its mark's entries: 0 the first; rm_marks_add sets it */
	int under;                          /* the marks that lay under this one when it was made (rm_marks_under) */
	float worn;                         /* how much newer dents lie over this one (rm_marks_wear) */
	float stretch;                      /* how far it is drawn out along right (rm_mark_slant), 1 when not */
	float origin[3], half;              /* the hit, and half the side of the mark */
	int nv;
	float right[3], up[3], normal[3];   /* the picture's axes on the wall, and the hit's normal */
	float xyz[RM_MARK_VERTS][3];
	float uv[RM_MARK_VERTS][2];
	unsigned char wall[RM_MARK_VERTS];  /* the hit's wall when the vertex's face was cut (rm_mark_clip) */
} rm_mark_t;

/* the ring: m[(first + i) % RM_MARK_MAX] for i below count, the oldest first. metal is the caller's, set before
   rm_marks_emit: the bare metal of each wall in the view to be drawn, all 0 for one that is drawn without detail */
typedef struct
{
	int first, count;
	float metal[RM_MARK_WALLS][3];
	rm_mark_t m[RM_MARK_MAX];
} rm_marks_t;

/* one vertex of a frame's draw (rm_marks.metal's rm_mark_vert, 80 bytes). light and view are in the picture's
   axes (right, up, and for view's third the normal): the way to the light, and from the vertex to the eye */
typedef struct
{
	float pos[3];
	float uv[2];
	float fade;
	float light[2];
	float view[3];
	float glow;   /* 1 to 0 in a blaster burn's first RM_MARK_GLOW seconds, 0 for every other mark */
	float lighter;   /* the brightest the mark makes what is under it, times that (rm_mark_lighter) */
	float dent;      /* how much of a bullet's or a pellet's dent is left, 1 to RM_MARK_WORN_MIN (rm_marks_wear); 0 for every other kind */
	float metal[3];  /* the bare metal of the vertex's wall (the ring's metal), all 0 on a wall without detail */
	float turn[2];   /* the first axis of a wall's packed tilt (mtl_detail_axis of the normal) along right and up */
	float graze;     /* how far the mark is drawn out (the entry's stretch): a graze above 1 */
} rm_mark_vert_t;

/* how many marks of the ring lie under one of hit with half its side: on the same plane, middle near middle */
int rm_marks_under(const rm_marks_t *r, const rm_mark_hit_t *hit, float half);

/* a new dent (a bullet's or a pellet's mark) of hit with half its side wears the dents of the ring it lies on: each
   by how near the two middles are, 1 for the same place, nothing from RM_MARK_WEAR times both halves on. A dent worn
   by w shows RM_MARK_WORN to the power of w of its relief and burnt edge (rm_marks_emit); its bare metal stays. So the
   shades of a burst do not pile up. Call it before the new mark is added */
void rm_marks_wear(rm_marks_t *r, const rm_mark_hit_t *hit, float half);

/* how far a slanted shot's mark is drawn out along the way it flew: 1 over the sine of the angle between way and
   wall, at most RM_MARK_STRETCH; *angle becomes the turn (rm_mark_basis) that lays the picture's s along the way. 1,
   with *angle as it was, for no way, a straight shot, one from behind, and a kind that is neither bullet nor pellet */
float rm_mark_slant(const rm_mark_hit_t *hit, float *angle);

/* how much lighter than what is under it a mark over that many others may be: only the first mark of a place
   makes the wall lighter, since each takes the ones under it for the wall and a burst would end up white */
float rm_mark_lighter(int under);

/* the way to the one light that shades a mark's relief, a unit vector of the map: from above and a little aside,
   so that a floor's mark has a lit side too. The lightmap has no direction to take instead */
#define RM_MARK_LIGHT_X 0.35f
#define RM_MARK_LIGHT_Y 0.25f
#define RM_MARK_LIGHT_Z 0.9028f

/*
 * The hit of r_mark's arguments after its name: kind x y z nx ny nz scale,
 * and after them, or not, the way the shot flew: wx wy wz (a way shorter
 * than a half or longer than 2 is none). 0, with *hit untouched, for
 * another count, a text that is not one
 * number, a number that is not finite, a kind outside the list, a
 * position farther than RM_MARK_COORD on an axis, or a normal shorter than
 * a half or longer than 2. The normal is made unit length and the scale
 * is held to RM_MARK_MIN_SCALE to RM_MARK_MAX_SCALE: a server's text can
 * run the command, and it can ask for no more than a hit it sends could.
 */
int rm_mark_parse(int argc, const char *const *argv, rm_mark_hit_t *hit);

/* half the side of a mark of kind at scale 1, in map units; 0 for a kind outside the list */
float rm_mark_radius(int kind);

/* how a mark at origin is turned about its normal, 0 to 2 pi: by the place, so the same hit gives the same mark */
float rm_mark_angle(const float *origin);

/* two unit vectors that span the plane of normal, turned by angle about it */
void rm_mark_basis(const float *normal, float angle, float *right, float *up);

/*
 * 1 when a face of the plane fnormal . p = fdist takes the hit's mark:
 * it faces as the hit's normal does (within about 11 degrees) and the
 * hit lies within 1.5 units of its plane. A face round a corner, or one
 * a step behind, takes none, so a mark never bends over an edge.
 */
int rm_mark_face_ok(const rm_mark_hit_t *hit, const float *fnormal, float fdist);

/*
 * Cuts the hit's mark, a square of twice its radius turned by angle, to
 * the convex face poly (n vertices of 3 floats, stride floats apart, on
 * the plane of fnormal) and adds the triangles of what is left to the
 * mark's entries m[0] to m[parts - 1], the next one when one is full,
 * lifted RM_MARK_LIFT along fnormal, each vertex with its place in the
 * picture. The vertices added: 0 when the square misses the face, when n
 * is not 3 to 64, when the face has a dent deeper than a quarter of a
 * unit (it is not convex), or when the entries have no room for all of
 * them (none is added).
 */
int rm_mark_clip(const rm_mark_hit_t *hit, float angle, const float *poly, int stride, int n, const float *fnormal,
		rm_mark_t *m, int parts);

/* the tile of a mark of kind at origin: one of a bullet's or a pellet's RM_MARK_VARIANTS by the place, so that
   neighbours differ and the same hit gives the same mark; -1 for a kind outside the list */
int rm_mark_tile(int kind, const float *origin);

/* the tile of a bullet's or a pellet's graze at origin: one of its RM_MARK_GRAZES; the shot flew along s */
int rm_mark_graze_tile(int kind, const float *origin);

/* the place in the picture of the point s, t (-1 to 1 across the mark) of the tile */
void rm_mark_uv(int tile, float s, float t, float *uv);

/* empties the ring (a new map, a restart of the renderer, time that ran back) */
void rm_marks_clear(rm_marks_t *r);

/*
 * Adds the mark of the entries m[0] to m[parts - 1], up to the first
 * without a triangle, as the newest. Where the ring has no room for them
 * the oldest marks go, each with all its entries. The entries added: 0
 * for a mark without a triangle.
 */
int rm_marks_add(rm_marks_t *r, const rm_mark_t *m, int parts);

/*
 * Drops the marks whose time is over at now, and all of them when now is
 * more than a second before the newest (a demo that starts again, a
 * level loaded anew). The marks left.
 */
int rm_marks_expire(rm_marks_t *r, float now);

/*
 * How much of entry i (0 the oldest) shows at now, 0 to 1: the less of
 * its time's last RM_MARK_FADE seconds and of its rank among the oldest
 * RM_MARK_CROWD of a ring that is nearly full, so the oldest fade first
 * and a mark the next one can replace, whatever that one's entries, shows
 * nothing. The rank is the mark's first entry's: a mark fades as one.
 */
float rm_marks_fade(const rm_marks_t *r, int i, float now);

/*
 * The vertices of the marks that show at now, the oldest first, into out
 * (cap vertices): the count. An entry that does not fit whole is left out,
 * and the ones after it. eye is where the view is (NULL: straight in
 * front of every vertex).
 */
long rm_marks_emit(const rm_marks_t *r, float now, const float *eye, rm_mark_vert_t *out, long cap);

/*
 * The picture, RM_MARK_TEX_W by RM_MARK_TEX_H rgba8 texels, rows top
 * down. Upper half, each tile: the colour the mark gives the wall and in
 * the alpha how much of it; alpha 0 along every tile's edge. Lower half,
 * the same tile's relief: in red and green the slope of its depth along
 * s and t (128 is level; common/mtl_marks_math.h reads it), in blue the
 * depth (255 the deepest), in alpha where a blaster's burn glows and
 * where a dent's edge is burnt. Drawn
 * by arithmetic alone, the same bytes on every run; no picture of
 * another program's is read or copied.
 */
void rm_mark_texture(unsigned char *rgba);

#endif /* RM_MARKS_H */
