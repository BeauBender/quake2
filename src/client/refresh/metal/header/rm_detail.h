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
 * A wall's detail up close (TASK432): which textures have one, the
 * pictures it is made of, and what the draws are told. The pure part is
 * rm_detail.c (the C library alone), held by tests/unit/test_rm_detail.c;
 * the view's part is rm_detailscene.c, the back end's rmb_gbuf.m and
 * rmb_rtdir.m.
 *
 * =======================================================================
 */

#ifndef RM_DETAIL_H
#define RM_DETAIL_H

#include "../common/mtl_shader_math.h"
#include "../common/mtl_detail_math.h"
#include "../common/mtl_gbuf_math.h"   /* TASK449: MTL_GB_SCREEN and the rule of the glass */

/* the materials; 0 is a texture without detail */
#define RM_DETAIL_NONE 0
#define RM_DETAIL_RUST 1
#define RM_DETAIL_METAL 2    /* of no texture alone: rusted walls where they are bare */

/* the material of an image by its game path ("textures/e1u1/metal2_1.wal"), with any extension and in any case */
int rm_detail_material(const char *name);

/*
 * The rivets and the seams of a listed wall are those of one picture, so a
 * mod's own picture of that name must not get them. rm_detail_listed: the .wal
 * of that name, size bytes with the sum rm_md5_sum, is the original game's.
 * rm_detail_same: the picture that is drawn (RGBA, w x h, before any change of
 * its brightness) is the .wal's own or made from it, as upscale_textures does: averaged to the
 * size of the .wal's (texels, in the colours of palette), it differs by
 * no more than RM_DETAIL_APART of 255 in the mean. A picture that is smaller is none,
 * and so is a .wal with fewer texels: size is how many bytes the file has from texels on.
 * The sum can be forged, so nothing in such a file is trusted for it.
 */
#define RM_DETAIL_APART 5.0
int rm_detail_listed(const char *name, long size, unsigned long long sum);
int rm_detail_same(const char *name, const unsigned char *rgba, int w, int h, const unsigned char *texels, long size,
	const unsigned *palette);

/*
 * The picture of a material, MTL_DETAIL_SIZE a side, RGBA, which tiles: the
 * colour's change (128 none, its mean exactly), the slope of the height to
 * the right and down (128 level, their means exactly), the height. Rust is
 * crusted, with a few shallow pits; RM_DETAIL_METAL, the plate under it, is
 * smooth, with fine lines and scratches. 0 without memory, and rgba is not
 * written.
 */
int rm_detail_picture(int material, unsigned char *rgba);

/*
 * What a listed wall has of its own, from its picture (RGBA, w x h texels,
 * repeated) and its row in the table. Two pictures, which the caller frees:
 *
 * plain: the wall's picture without its rivets and seams, 2 texels a unit, so
 * that a panel can have any part of it anywhere, and how rusty it is there
 * (alpha).
 *
 * shapes, MTL_DETAIL_DENSITY texels a unit, which goes with plain: how rusty,
 * with a frayed border (blue, MTL_DETAIL_FIELD) and that one's slope right
 * and down (red and green, 128 level); and in alpha, which goes with the
 * wall's picture itself, where that has its rivets and seams.
 *
 * tone: the mean colour of the bare metal, and the rust's over it. 0 without
 * memory, or for a wall that is not listed.
 */
typedef struct
{
	unsigned char *plain, *shapes;
	int pw, ph, sw, sh;
	float tone[6];
} rm_detail_wall_t;

int rm_detail_wall(const char *name, const unsigned char *rgba, int w, int h, rm_detail_wall_t *out);

/* the most rivets of a wall's plate */
#define RM_DETAIL_RIVETS 32

/* a strength from a cvar: held to 0 to max, 0 for what is no number */
float rm_detail_strength(float v, float max);

/* rm_gbuf.metal's rm_detail, 328 bytes */
typedef struct
{
	float color, bump, shape;   /* the strengths */
	float tile[2];              /* the detail pictures on one of the wall's, across and down */
	int on;                     /* this draw's wall has detail */
	int pack;                   /* Ray traced: the tilt goes to the trace, no light is changed here */
	int lit;                    /* the lightmap holds the moving lights already */
	float shine;                /* TASK430: the strength of the highlights */
	float size[2];              /* the wall's plate in units */
	float metal[3];             /* its bare metal's mean colour */
	float ratio[3];             /* its rust's over that */
	int nrivets;
	float rivets[RM_DETAIL_RIVETS][2];
} rm_detail_t;

/* the plate's size and rivets of a listed wall, by its path; nothing for another */
void rm_detail_plate(const char *name, rm_detail_t *d);

/*
 * TASK449: the screens of the game, rm_screens.c. A screen is a wall's
 * picture with glass in it: a display behind it that gives its own light,
 * and round that the frame, which stays the wall it was. The table has a row
 * for each picture, each frame of a chain that runs or blinks its own: the
 * name, the original game's .wal (its bytes and rm_md5_sum), its size in
 * texels and the rectangles of the glass in them, from x0, y0 up to but
 * without x1, y1. A new screen is a new row; a picture with more panes of
 * glass has more rectangles.
 */
#define RM_SCREEN_RECTS 4

typedef struct
{
	short x0, y0, x1, y1;
} rm_screen_rect_t;

typedef struct
{
	const char *name;             /* without "textures/" and extension */
	long size;
	unsigned long long sum;
	int w, h;
	int nrects;
	rm_screen_rect_t rects[RM_SCREEN_RECTS];
} rm_screen_t;

/* the rows, and the one of i; NULL outside them */
int rm_screen_count(void);
const rm_screen_t *rm_screen(int row);

/* the row of an image by its game path, as rm_detail_material reads one; -1 for a picture that is no screen */
int rm_screen_row(const char *name);

/* as rm_detail_listed: the .wal of that name, size bytes with the sum rm_md5_sum, is the original game's */
int rm_screen_listed(const char *name, long size, unsigned long long sum);

/*
 * The first picture of the .wal of row, len bytes at wal, or NULL. A sum can
 * be forged, so the header is read as any file's, as wal.c reads it: it has
 * to say the row's width and height, and all of that picture has to be
 * inside the file (IMGSIZE_BodyFits).
 */
const unsigned char *rm_screen_header(int row, const void *wal, long len);

/* the row of the .wal of that name, len bytes with the sum rm_md5_sum, when it is the original game's (rm_screen_listed) and its header holds (rm_screen_header), its first picture in texels; else -1 and NULL */
int rm_screen_wal(const char *name, const void *wal, long len, unsigned long long sum, const unsigned char **texels);

/* as rm_detail_same: the picture that is drawn (RGBA, w x h) is the .wal's own (texels, rm_screen_header's) or made from it */
int rm_screen_same(int row, const unsigned char *rgba, int w, int h, const unsigned char *texels, const unsigned *palette);

/*
 * What a draw of the screen of row is told, in the fields that a wall's
 * detail does not use then: on is MTL_GB_SCREEN, and each rectangle is two
 * of rivets, its first and its last corner in parts of the picture, nrivets
 * counting both, none of it outside the picture. Nothing for a row that
 * there is not.
 */
void rm_screen_glass(int row, rm_detail_t *d);

/*
 * The light that a screen's picture (RGBA, w x h) gives by itself, for the
 * halo: mtl_gb_screen's display inside the glass of row, black round it and
 * where the glass is dark. RGBA into out, w x h.
 */
void rm_screen_light(int row, const unsigned char *rgba, int w, int h, unsigned char *out);

/*
 * TASK452: the display of a screen, sharp (rm_displays.c). The picture of
 * the screen of row, RM_DISPLAY_SCALE times as large each way as its .wal's.
 * 0 for a row that there is not.
 */
#define RM_DISPLAY_SCALE 8
int rm_display_size(int row, int *w, int *h);

#endif
