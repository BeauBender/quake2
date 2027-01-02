/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin's detail up close, the renderer's side (TASK437,
 * docs/runbook/TASK437.md). With r_skin_detail above 0 when a picture of
 * rm_skin_rows loads, and only when its texels are that row's, two more
 * pictures are made of it and uploaded as skins are: the image keeps them.
 * A draw with such an image names them, and the pass that draws the
 * weapon in the hand, the forward one with the motion or, when the models
 * are traced, the raster, takes the pipelines of rmb_gbuf.m for it. Any other picture under the name is
 * drawn as ever: a mod's, a copy of upscale_textures, another palette.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_skin.h"
#include "common/mtl_skin_math.h"

cvar_t *r_skin_detail;

static unsigned char *s_made;       /* the picture that is loading, then its lo and hi, until the image is there */
static char s_name[MAX_QPATH];
static int s_w, s_h;
static unsigned char *s_mask;       /* the ground of the last skin, for its glow picture */
static const rm_skin_row_t *s_mask_of;

void
RM_Skin_Seen(const char *name, imagetype_t type, const byte *pic, int w, int h, int bits)
{
	const int on = (type == it_skin) && r_skin_detail && (r_skin_detail->value > 0.0f) && (w > 0) && (h > 0);
	const size_t n = (size_t)w * (size_t)h;
	const rm_skin_row_t *row;
	unsigned long long sum = 0;
	unsigned char *rgba, *mask;
	size_t i;

	free(s_made);
	s_made = NULL;

	if (!on || ((row = rm_skin_row(name, 0, 0, NULL, NULL)) == NULL))
	{
		return;
	}

	/* another picture under the name, as large as it may be, is told by its size alone: none of it is copied */
	if ((row->w != w) || (row->h != h))
	{
		R_Printf(PRINT_DEVELOPER, "r_skin_detail: %s: %dx%d is not the size of the game's picture: drawn as it is\n", name, w, h);
		return;
	}

	if ((rgba = malloc(n * 12)) == NULL)
	{
		return;
	}

	for (i = 0; i < n; i++)
	{
		memcpy(rgba + i * 4, (bits == 8) ? (const byte *)&d_8to24table[pic[i]] : pic + i * 4, 4);
	}

	row = rm_skin_row(name, w, h, rgba, &sum);

	if (!row)
	{
		R_Printf(PRINT_DEVELOPER, "r_skin_detail: %s: %dx%d with the sum %016llx is not the game's picture: drawn as it is\n",
				name, w, h, sum);
	}
	else if (!row->of)
	{
		/* a skin: its ground is kept for its glow picture, which loads after it */
		if ((mask = realloc(s_mask, n)) != NULL)
		{
			s_mask = mask;
			rm_skin_mask(rgba, w, h, mask);
			s_made = rm_skin_make(rgba, mask, w, h, 0, row->boxes, rgba + n * 4, rgba + n * 8) ? rgba : NULL;
		}

		s_mask_of = mask ? row : NULL;
	}
	else if (s_mask_of && !strcmp(s_mask_of->name, row->of) && (s_mask_of->w == w) && (s_mask_of->h == h))
	{
		s_made = rm_skin_make(rgba, s_mask, w, h, 1, NULL, rgba + n * 4, rgba + n * 8) ? rgba : NULL;
	}

	if (!s_made)
	{
		free(rgba);
		return;
	}

	Q_strlcpy(s_name, name, sizeof(s_name));
	s_w = w;
	s_h = h;
}

void
RM_Skin_Upload(image_t *image)
{
	unsigned char *made = s_made;
	const size_t n = (size_t)s_w * (size_t)s_h * 4;
	char name[MAX_QPATH];
	image_t *lo, *hi;

	if (!made || strcmp(s_name, image->name) || (strlen(s_name) > sizeof(name) - 4))
	{
		return;
	}

	/* the two loads below come through here: they find nothing waiting */
	s_made = NULL;
	snprintf(name, sizeof(name), "%s#lo", image->name);
	lo = R_LoadPic(name, made + n, s_w, 0, s_h, 0, n, it_skin, 32);
	snprintf(name, sizeof(name), "%s#hi", image->name);
	hi = lo ? R_LoadPic(name, made + 2 * n, s_w, 0, s_h, 0, n, it_skin, 32) : NULL;
	free(made);

	/* one without the other is freed by the registration's sweep, as the image is that no model names */
	if (hi)
	{
		image->skin_detail[0] = lo;
		image->skin_detail[1] = hi;
	}
}

void
RM_Skin_Keep(image_t *image)
{
	if (image->skin_detail[0] && image->skin_detail[1])
	{
		image->skin_detail[0]->registration_sequence = image->skin_detail[1]->registration_sequence = registration_sequence;
	}
}

void
RM_Skin_Draw(const image_t *skin, const entity_t *e, const float (*axes)[3], rmb_alias_draw_t *d)
{
	static const vec3_t light = { 0.36f, 0.48f, 0.8f };   /* to the light of every slope: up in the world, leaning by 37 degrees */
	const float k = (skin && r_skin_detail) ? r_skin_detail->value : 0.0f;
	const rm_skin_row_t *row;
	vec3_t eye;
	int i;

	d->skin_lo = d->skin_hi = 0;

	/* the looks that R_BloomLook names: the menu's Enhanced is Stock with the ray-traced effects, so no look is asked by name */
	if (!(k > 0.0f) || !R_BloomLook() || !skin->skin_detail[0] || !skin->skin_detail[1])
	{
		return;
	}

	d->skin_lo = skin->skin_detail[0]->texnum;
	d->skin_hi = skin->skin_detail[1]->texnum;
	memset(d->skin, 0, sizeof(d->skin));
	d->skin[8] = (k < MTL_SKIN_MAX) ? k : MTL_SKIN_MAX;
	row = rm_skin_row(skin->name, 0, 0, NULL, NULL);   /* TASK460: the row's own numbers; an image has the two pictures only from a row */
	d->skin[9] = row ? row->grain : 1.0f;
	d->skin[10] = row ? row->even : 0.0f;
	d->skin[11] = row ? row->shine : 1.0f;
	d->skin[3] = row ? row->relief : 1.0f;

	/* into the model's space, as rm_alias_lerp_setup turns a move: forward, left, up */
	for (i = 0; e && (i < 3); i++)
	{
		const float sign = (i == 1) ? -1.0f : 1.0f;

		VectorSubtract(r_newrefdef.vieworg, e->origin, eye);
		d->skin[i] = sign * DotProduct(light, axes[i]);
		d->skin[4 + i] = sign * DotProduct(eye, axes[i]);
	}
}
