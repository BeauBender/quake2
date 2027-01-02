/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin's detail up close (TASK437, docs/runbook/TASK437.md): which
 * pictures get it and what is made of one (rm_skinpure.c, no engine state,
 * run by tests/metal/rm_skin_test.c), and the renderer's side (rm_skin.c).
 *
 * =======================================================================
 */

#ifndef RM_SKIN_H
#define RM_SKIN_H

/*
 * TASK460: what a box of a picture's own texels holds, where its colours do
 * not tell: skin or cloth (soft: most of the grain and half of the relief
 * gone, no highlight) or a dull thing, paint, rubber, wood (no highlight,
 * however grey). With RM_SKIN_WARM only the box's texels of skin's colours
 * count, so the steel, the wood and the brass beside a hand stay what they
 * are. With no box a texel is RM_SKIN_BARE: its colour says what is metal.
 */
#define RM_SKIN_SOFT 0
#define RM_SKIN_DULL 128
#define RM_SKIN_BARE 255
#define RM_SKIN_WARM 256

typedef struct
{
	short x0, y0, x1, y1;   /* the corners, both inside */
	short what;             /* RM_SKIN_SOFT or RM_SKIN_DULL, with or without RM_SKIN_WARM; a negative one ends a list */
} rm_skin_box_t;

/* a picture that gets detail: its size, rm_md5_sum of its w * h * 4 bytes as the loader decodes them, red first, for a glow picture its skin, and for a skin its boxes or NULL, the share of the grain's height that it takes (1 the railgun's), whether the grain fades where a texel is drawn out on the screen, and the relief and the steeper borders where a place is seen from the side (1) or not (0, the railgun), the share of the highlight that its bare metal takes (1 the railgun's), and the share of the relief's slopes (0 for a skin of 1997, whose model has a seam at every border of a face) */
typedef struct
{
	const char *name;
	int w, h;
	unsigned long long sum;
	const char *of;
	const rm_skin_box_t *boxes;
	float grain, even, shine, relief;
} rm_skin_row_t;

extern const rm_skin_row_t rm_skin_rows[];   /* the weapons in the hand; ended by a NULL name */

/* the row of that name (rgba NULL), or that row only when the picture is its own: the size and the sum, which *sum gets, are the row's */
const rm_skin_row_t *rm_skin_row(const char *name, int w, int h, const unsigned char *rgba, unsigned long long *sum);

/* mask gets 1 for the atlas's ground, which no part of the model shows: the first texel and all of its colour joined to it */
void rm_skin_mask(const unsigned char *rgba, int w, int h, unsigned char *mask);

/*
 * What the shader reads beside a picture: in lo the darkest and in hi the
 * lightest of each colour among a texel and its eight neighbours, in hi's
 * alpha the texel's brightness, the relief's height, and in lo's what the
 * boxes say the texel is (RM_SKIN_BARE with none), the least among the nine,
 * and for the ground the least beside it, so a hand has no rim of metal.
 * The colours beside the ground (mask) are first spread RM_SKIN_PAD texels
 * into it, so no seam of the atlas gets a border or a slope. A glow
 * picture counts as its colour times its alpha. 0 when memory is short.
 */
#define RM_SKIN_PAD 3
int rm_skin_make(const unsigned char *rgba, const unsigned char *mask, int w, int h, int glow, const rm_skin_box_t *boxes,
		unsigned char *lo, unsigned char *hi);

#ifdef RM_LOCAL_H
extern cvar_t *r_skin_detail;

/* rm_image.c: a picture about to be uploaded, the image it became, an image found again; rm_mesh.c: d's skin for a draw (e and axes are NULL for a glow picture's) */
void RM_Skin_Seen(const char *name, imagetype_t type, const byte *pic, int w, int h, int bits);
void RM_Skin_Upload(image_t *image);
void RM_Skin_Keep(image_t *image);
void RM_Skin_Draw(const image_t *skin, const entity_t *e, const float (*axes)[3], rmb_alias_draw_t *d);
#endif

#endif
