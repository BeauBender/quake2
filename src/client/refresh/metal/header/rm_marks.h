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

/* the kinds, the first argument of r_mark; never renumbered (the client writes them) */
#define RM_MARK_BULLET 0    /* the machinegun's and the chaingun's bullet */
#define RM_MARK_SHELL 1     /* one pellet of a shotgun */
#define RM_MARK_BLASTER 2   /* a blaster or hyperblaster bolt */
#define RM_MARK_RAIL 3      /* the railgun's slug */
#define RM_MARK_ROCKET 4    /* a rocket's blast */
#define RM_MARK_GRENADE 5   /* a grenade's blast */
#define RM_MARK_KINDS 6

#define RM_MARK_MAX 512         /* the marks the ring holds */
#define RM_MARK_VERTS 48        /* the vertices of one mark: 16 triangles */
#define RM_MARK_LIFE 120.0f     /* the seconds a mark stays */
#define RM_MARK_FADE 15.0f      /* the last seconds of them, in which it fades */
#define RM_MARK_CROWD 96        /* the oldest marks of a full ring, which fade by their rank */
#define RM_MARK_LIFT 0.1f       /* how far a mark lies in front of its face, in map units */
#define RM_MARK_ARGS 8          /* the arguments of r_mark after its name */
#define RM_MARK_COORD 65536.0f  /* no hit lies farther from the map's origin */
#define RM_MARK_MIN_SCALE 0.25f
#define RM_MARK_MAX_SCALE 1.0f

/* the picture: a tile for each kind, RM_MARK_TILE texels square, RM_MARK_COLS in a row */
#define RM_MARK_TILE 64
#define RM_MARK_COLS 4
#define RM_MARK_TEX_W (RM_MARK_TILE * RM_MARK_COLS)
#define RM_MARK_TEX_H (RM_MARK_TILE * 2)

/* a hit: where, the normal of what was hit (unit length), the kind and its size (1: the kind's own) */
typedef struct
{
	float origin[3];
	float normal[3];
	float scale;
	int kind;
} rm_mark_hit_t;

/* one mark: when it was made, and its triangles, cut to the faces it lies on */
typedef struct
{
	float time;
	int kind;
	int nv;
	float xyz[RM_MARK_VERTS][3];
	float uv[RM_MARK_VERTS][2];
} rm_mark_t;

/* the ring: m[(first + i) % RM_MARK_MAX] for i below count, the oldest first */
typedef struct
{
	int first, count;
	rm_mark_t m[RM_MARK_MAX];
} rm_marks_t;

/* one vertex of a frame's draw (rm_marks.metal's rm_mark_vert, 32 bytes): pos's w is 1 */
typedef struct
{
	float pos[4];
	float uv[2];
	float fade;
	float pad;
} rm_mark_vert_t;

/*
 * The hit of r_mark's arguments after its name: kind x y z nx ny nz scale.
 * 0, with *hit untouched, for another count, a text that is not one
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
 * the plane of fnormal) and adds the triangles of what is left to m,
 * lifted RM_MARK_LIFT along fnormal, each vertex with its place in the
 * picture. The vertices added: 0 when the square misses the face, when n
 * is not 3 to 64, or when m has no room for all of them (none is added).
 */
int rm_mark_clip(const rm_mark_hit_t *hit, float angle, const float *poly, int stride, int n, const float *fnormal,
		rm_mark_t *m);

/* the place in the picture of the point s, t (-1 to 1 across the mark) of a mark of kind */
void rm_mark_uv(int kind, float s, float t, float *uv);

/* empties the ring (a new map, a restart of the renderer, time that ran back) */
void rm_marks_clear(rm_marks_t *r);

/* adds m as the newest, in place of the oldest when the ring is full; 0 for a mark without a triangle */
int rm_marks_add(rm_marks_t *r, const rm_mark_t *m);

/*
 * Drops the marks whose time is over at now, and all of them when now is
 * more than a second before the newest (a demo that starts again, a
 * level loaded anew). The marks left.
 */
int rm_marks_expire(rm_marks_t *r, float now);

/*
 * How much of mark i (0 the oldest) shows at now, 0 to 1: the less of
 * its time's last RM_MARK_FADE seconds and of its rank among the oldest
 * RM_MARK_CROWD of a ring that is nearly full, so the oldest fade first
 * and the mark the next one replaces is already gone.
 */
float rm_marks_fade(const rm_marks_t *r, int i, float now);

/*
 * The vertices of the marks that show at now, the oldest first, into out
 * (cap vertices): the count. A mark that does not fit whole is left out,
 * and the ones after it.
 */
long rm_marks_emit(const rm_marks_t *r, float now, rm_mark_vert_t *out, long cap);

/*
 * The picture, RM_MARK_TEX_W by RM_MARK_TEX_H rgba8 texels, rows top
 * down: each kind's tile, the colour the mark gives the wall and in the
 * alpha how much of it; alpha 0 along every tile's edge. Drawn by
 * arithmetic alone, the same bytes on every run.
 */
void rm_mark_texture(unsigned char *rgba);

#endif /* RM_MARKS_H */
