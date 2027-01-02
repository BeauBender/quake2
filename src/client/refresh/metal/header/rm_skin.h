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
 * not tell: skin or cloth, which the bake leaves as the painting has it.
 * With RM_SKIN_WARM only the box's texels of skin's colours count, so the
 * steel, the wood and the brass beside a hand stay what they are.
 */
#define RM_SKIN_SOFT 0
#define RM_SKIN_BARE 255
#define RM_SKIN_WARM 256

typedef struct
{
	short x0, y0, x1, y1;   /* the corners, both inside */
	short what;             /* RM_SKIN_SOFT, with or without RM_SKIN_WARM; a negative one ends a list */
} rm_skin_box_t;

/* a picture that gets detail: its size, rm_md5_sum of its w * h * 4 bytes as the loader decodes them, red first, for a glow picture its skin, and for a skin its boxes or NULL, and whether its two pictures are baked from the painting and the model (rm_skin_bake) or made of the painting alone (rm_skin_make, the railgun's) */
typedef struct
{
	const char *name;
	int w, h;
	unsigned long long sum;
	const char *of;
	const rm_skin_box_t *boxes;
	int baked;
} rm_skin_row_t;

extern const rm_skin_row_t rm_skin_rows[];   /* the weapons in the hand; ended by a NULL name */

/* the row of that name (rgba NULL), or that row only when the picture is its own: the size and the sum, which *sum gets, are the row's */
const rm_skin_row_t *rm_skin_row(const char *name, int w, int h, const unsigned char *rgba, unsigned long long *sum);

/* mask gets 1 for the atlas's ground, which no part of the model shows: the first texel and all of its colour joined to it */
void rm_skin_mask(const unsigned char *rgba, int w, int h, unsigned char *mask);

/*
 * What the shader reads beside a picture: in lo the darkest and in hi the
 * lightest of each colour among a texel and its eight neighbours, and in
 * hi's alpha the texel's brightness, the relief's height (lo's is 255).
 * The colours beside the ground (mask) are first spread RM_SKIN_PAD texels
 * into it, so no seam of the atlas gets a border or a slope. A glow
 * picture counts as its colour times its alpha. 0 when memory is short.
 */
#define RM_SKIN_PAD 3
int rm_skin_make(const unsigned char *rgba, const unsigned char *mask, int w, int h, int glow, unsigned char *lo,
		unsigned char *hi);

/* what the boxes say of the texel at x, y of the colour c: RM_SKIN_BARE with none; the last box that holds it counts */
int rm_skin_what(const rm_skin_box_t *boxes, int x, int y, const unsigned char *c);

/*
 * TASK460, the bake (rm_skinbake.c, docs/runbook/TASK460.md): a skin made
 * RM_SKIN_FINE times finer from its painting and the model's triangles,
 * each with its corners' places in the model and in the painting's texels
 * (a texel's middle at its number and a half). The triangles say which
 * texels are one piece (triangles joined along a side in the model and in
 * the painting alike), where two faces meet in an edge that stands out
 * (worn: the coat chipped to the metal, a ragged border, bare metal
 * polished) or in a corner (dirt), and which way a piece runs (scratches
 * and a brushed grain along it, turned rings round it). The painting
 * stays the base, read within its piece, so nothing of the piece beside
 * it comes in, and each piece keeps its mean colour. colour gets the
 * finer picture; slope gets the height's slopes along the picture's two
 * ways (128 is flat, RM_SKIN_SLOPE a texel of height to a texel at 255)
 * and in blue the share of the highlight. Texels in a box (skin, cloth)
 * are the painting alone, flat. rows runs a loop's rows, on all cores in
 * the renderer. 0 when memory is short or the model has no triangle.
 */
#define RM_SKIN_FINE 4
#define RM_SKIN_SLOPE 1.5f

typedef struct
{
	float pos[3][3];
	float uv[3][2];
} rm_skin_tri_t;

typedef void (*rm_skin_rows_t)(int n, int run, void *arg, void (*fn)(void *arg, int from, int to));

int rm_skin_bake(const unsigned char *rgba, int w, int h, const rm_skin_tri_t *tris, int nt, const rm_skin_box_t *boxes,
		rm_skin_rows_t rows, unsigned char *colour, unsigned char *slope);

#ifdef RM_LOCAL_H
extern cvar_t *r_skin_detail;

/* rm_image.c: a picture about to be uploaded, the image it became, an image found again; rm_mesh.c: d's skin for a draw (e and axes are NULL for a glow picture's) */
void RM_Skin_Seen(const char *name, imagetype_t type, const byte *pic, int w, int h, int bits);
void RM_Skin_Upload(image_t *image);
void RM_Skin_Keep(image_t *image);
void RM_Skin_Draw(const image_t *skin, const entity_t *e, const float (*axes)[3], rmb_alias_draw_t *d);

/* rm_model.c, rm_md5.c: a model's skin is loaded and these are its nt triangles (the corners' places, 3 floats each, and their places in the picture from 0 to 1, by 3 * nt numbers of either or, with idx NULL, one after another): a picture of a baked row that waits is baked now. RM_Skin_Wait says whether one waits; RM_Skin_Done frees those that no model took */
int RM_Skin_Wait(const image_t *skin);
void RM_Skin_Mesh(image_t *skin, const float *pos, const float (*uv)[2], const unsigned short *idx, int nt);
void RM_Skin_MD2(const model_t *mod, const void *file, int len);
void RM_Skin_Done(void);
int RM_Skin_Slopes(void);   /* rm_image.c: 1 while a baked skin's slopes upload, which are no colours */
#endif

#endif
