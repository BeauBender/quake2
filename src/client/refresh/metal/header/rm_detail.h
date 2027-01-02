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

/* TASK429: a row of the table of the walls that have detail, as it is written there: the rivets are not cut to RM_DETAIL_RIVETS. 0 outside the table */
typedef struct
{
	const char *name;             /* without "textures/" and extension */
	long size;
	unsigned long long sum;
	int w, h, nrivets;
	int relief;                   /* its worked shape, a row of rm_relief.h */
} rm_detail_row_t;

/* the rows of that table. A static assert beside it holds the number, and what is sized by it follows a new row:
   the pictures that one map's marks can lie on (RM_MARK_WALLS) */
#define RM_DETAIL_WALLS 25

int rm_detail_row(int row, rm_detail_row_t *out);

/* a strength from a cvar: held to 0 to max, 0 for what is no number */
float rm_detail_strength(float v, float max);

/* rm_gbuf.metal's rm_detail, 352 bytes */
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
	float worn[6];              /* TASK451, a wall without detail of its own: rm_material_wall's numbers; all 0: dull. TASK429, on MTL_RELIEF_ON: the shape's deep, high, bend, plate, whole and rivet (rm_relief.h); on a plate without one: that it keeps its picture's heights, and that it is a later row than the first */
} rm_detail_t;

/* the plate's size and rivets of a listed wall, by its path; nothing for another. TASK429: and its worked shape's numbers, with on, where that is set, made MTL_RELIEF_ON */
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
 * TASK452: the display of a screen, sharp (rm_displays.c). For each screen
 * of the table a larger picture of what is under its glass is made from the
 * player's own .wal and palette: RM_DISPLAY_SCALE pixels a texel, half of
 * that for a picture with a side over RM_DISPLAY_SMALL texels.
 *
 * - A row of lit texels that stands for a line of text becomes a row of
 *   letters in the texels' own colours. Where the text is was read off each
 *   picture by hand: strips, from x0, y0 up to but without x1, y1, whose
 *   lines begin every pitch texels from y0 on and are ch texels high, with
 *   letters cw texels wide. A column of a line is ink where one of its
 *   texels is as bright as RM_DISPLAY_INK (the largest byte of its colour in
 *   the palette); a run of ink is a word, and a word with a texel left over
 *   ends with a narrow letter. Which letter stands in a cell is by the place
 *   of the cell alone (rm_display_glyph), never by what the texels are: two
 *   frames of a chain have the same letter wherever both have one.
 *   What else is in a strip stays dark. A letter's cell gives the light
 *   that its texels gave through the glass (RM_DISPLAY_LIGHT of it): the
 *   strokes are as bright as that takes, up to the glass's white in the
 *   texels' colour, and what they cannot carry is a band under them, at the
 *   most RM_DISPLAY_BAND of the strokes. So a row of texels that is all
 *   white gives less as signs than it gave as a bar, and every other row
 *   the same.
 * - Everything else under the glass is the game's picture enlarged. What is
 *   lit keeps a hard outline, in which the steps of a slope are one line
 *   and a corner is cut (rm_display_edges), and inside it the colours of its
 *   texels. Lit is a texel as bright as ink, and a dimmer one beside such a
 *   texel down to RM_DISPLAY_LIT, which is just over the glare that is
 *   painted into a tube (rm_display_lit). All else, the dark of the glass
 *   and a faint line by itself, stays as soft as the game draws it, and so
 *   does all of a screen whose drawings are shaded blots and beams
 *   (rm_display_soft): an outline of those follows the texels' steps.
 * - The picture is in the colours that the glass shows, not the palette's
 *   (rm_display_picture), and its alpha says how wide the thing is that is
 *   drawn there: the shader shows a sign while its stroke is wider than a
 *   pixel and a half of the frame, and the game's own texel from there on
 *   (common/mtl_display_math.h).
 * - One spot for every RM_DISPLAY_DEAD texels of glass is dead: a cell of
 *   the raster (RM_DISPLAY_LINES of them a texel, each way), some of them
 *   four.
 */
#define RM_DISPLAY_SCALE 16
#define RM_DISPLAY_SMALL 64
#define RM_DISPLAY_STRIPS 8
#define RM_DISPLAY_INK 48
#define RM_DISPLAY_LIT 36
#define RM_DISPLAY_BOLD 0.19f   /* a stroke's width, of the shorter side of its cell */
#define RM_DISPLAY_LIGHT 1.0f   /* of the light of a sign's texels, its cell gives */
#define RM_DISPLAY_BAND 0.5f    /* of its strokes' light, the band under a sign at the most */
#define RM_DISPLAY_CODE 64      /* the least that a sign's pixel says of its stroke's width, of 255 for a texel */
#define RM_DISPLAY_GLOW 0.35f   /* a stroke's light in the tube round it, of the stroke's own, at its edge */
#define RM_DISPLAY_REACH 0.35f  /* and how far out it ends, of the shorter side of the cell */
#define RM_DISPLAY_LINES 4
#define RM_DISPLAY_TOOTH 1   /* the last doublings of rm_display_edges that are plain */
#define RM_DISPLAY_DEAD 90

typedef struct
{
	short x0, y0, x1, y1;
	signed char cw, ch, pitch;
} rm_display_strip_t;

/* the strips of text of the screen of row, and how many; none for a picture without text and for a row that there is not */
int rm_display_strips(int row, const rm_display_strip_t **strips);

/*
 * What the picture shows: the box round the glass of row in texels, held
 * inside the picture, and how many pixels a texel gets; 0 and an empty box
 * for a row that there is not. rm_display_size: the picture's size, that
 * many times the box's.
 */
int rm_display_box(int row, int *x0, int *y0, int *x1, int *y1);
int rm_display_size(int row, int *w, int *h);

/* a texel whose largest byte in the palette is m: 2 bright, lit by itself; 1 dim, lit beside a bright one; 0 dark */
int rm_display_lit(int m);

/*
 * The outline of what is lit, enlarged: mask is w by h texels, 0 or 1, of a
 * picture that repeats; the result, which the caller frees, is twice as
 * large each way for each of times, by the rule that is known as EPX or
 * Scale2x: a quarter of a texel takes the value of the two texels beside it
 * where those agree and the two opposite ones differ from them. So a
 * straight edge stays where it was and a stair becomes a slope. The last
 * RM_DISPLAY_TOOTH times each quarter is the texel's own. NULL without
 * memory.
 */
unsigned char *rm_display_edges(const unsigned char *mask, int w, int h, int times);

/* how many letters there are, wide ones or narrow ones, and the one of the cell whose first texel is x, y */
int rm_display_glyphs(int narrow);
int rm_display_glyph(int x, int y, int narrow);

/* how much of the pixel at x, y of a cell of w by h pixels the strokes of a letter cover, 0 to 1 */
float rm_display_stroke(int glyph, float x, float y, float w, float h);

/*
 * The picture of the screen of row, RGBA, rm_display_size's, from the first
 * picture of its .wal (texels, rm_screen_header's) in the colours of
 * palette as the glass shows them (mtl_gb_screen of what the upload makes
 * of them: scale is what it makes of a byte, 256 of them, or NULL for the
 * byte itself), so the picture is mixed into the glass and not into the
 * texel. A sign's cell gives the light that its texels give through the
 * glass: its strokes are brighter than the texels were, up to the glass's
 * white in the texel's colour, and what they cannot carry is a band under
 * them. The alpha is 0 where the box holds some of
 * the frame, and under the glass the width of what is drawn there, of 255
 * for a texel: a sign's stroke, at least RM_DISPLAY_CODE, and 255 for the
 * rest (mtl_display_sharp reads it). 0, and rgba is not written, without
 * memory or for a row that there is not.
 */
int rm_display_picture(int row, const unsigned char *texels, const unsigned *palette, const unsigned char *scale, unsigned char *rgba);

/* the screen of row has shaded drawings with no outline, which stay as soft as the game draws them */
int rm_display_soft(int row);

/*
 * What a draw of the screen of row is told of its display's picture, in
 * fields that a screen's draw does not use: color is the pixels a texel has
 * (0 without a picture), tile the game's picture in texels and size the
 * first texel of the box. Nothing for a row that there is not.
 */
void rm_display_told(int row, rm_detail_t *d);

#endif
