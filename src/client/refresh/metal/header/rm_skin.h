/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin's detail up close (TASK437, docs/runbook/TASK437.md): which
 * pictures get it and what the program makes of one (rm_skinpure.c, held
 * by tests/metal/rm_skin_test.c), and the renderer's side (rm_skin.c).
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_METAL_HEADER_RM_SKIN_H_
#define SRC_CLIENT_REFRESH_METAL_HEADER_RM_SKIN_H_

/* A picture that gets detail: its name, its size, and rm_md5_sum of its w * h * 4 bytes as the loader decodes them, red first. */
typedef struct
{
	const char *name;
	int w, h;
	unsigned long long sum;
	const char *of;             /* a glow picture: the skin it lies on; NULL for a skin */
} rm_skin_row_t;

/* The railgun in the hand, of 1997 and of the re-release with its glow picture; ended by a NULL name. */
extern const rm_skin_row_t rm_skin_rows[];

/* The row of that name or NULL, and whether a picture is the row's: the size and the sum (which *sum gets) are the same. */
const rm_skin_row_t *rm_skin_row(const char *name);
int rm_skin_is(const rm_skin_row_t *row, int w, int h, const unsigned char *rgba, unsigned long long *sum);

/*
 * mask gets 1 for each texel that no part of the model shows, the atlas's
 * ground: the first texel and all of its colour that are joined to it.
 */
void rm_skin_mask(const unsigned char *rgba, int w, int h, unsigned char *mask);

/*
 * What the shader reads beside a picture of w x h texels, four bytes each:
 * in lo the darkest and in hi the lightest of each colour among a texel and
 * its eight neighbours, and in hi's alpha the texel's brightness, the
 * height of the relief (lo's alpha is 255). The ground (mask) counts for
 * none of them: the colours beside it are spread RM_SKIN_PAD texels into it
 * first, so no seam of the atlas gets a border or a slope. A glow picture
 * (glow) counts as its colour times its alpha. 0 when memory is short.
 */
#define RM_SKIN_PAD 3
int rm_skin_make(const unsigned char *rgba, const unsigned char *mask, int w, int h, int glow, unsigned char *lo,
		unsigned char *hi);

/*
 * The direction to the light, unit length, z up, from its brightness at
 * four places beside the model: toward -x, +x, -y and +y. Even light comes
 * from above; it leans to the brighter side, by 50 degrees at the most.
 */
void rm_skin_light(const float *lum, float *dir);

#ifdef RM_LOCAL_H
extern cvar_t *r_skin_detail;

/* rm_image.c: a picture that is about to be uploaded, the image it became, and an image found again at a registration */
void RM_Skin_Seen(const char *name, imagetype_t type, const byte *pic, int w, int h, int bits);
void RM_Skin_Upload(image_t *image);
void RM_Skin_Keep(image_t *image);

/*
 * rm_mesh.c: d's skin for a draw with the image skin: nothing when it has
 * no detail or r_skin_detail is 0. e is the entity and axes its forward,
 * right and up for the model's own draw, NULL for its glow picture's.
 */
void RM_Skin_Draw(const image_t *skin, const entity_t *e, const float (*axes)[3], rmb_alias_draw_t *d);
#endif

#endif
