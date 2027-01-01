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
 * pictures are made of it and uploaded as skins are (rm_skin_make): the
 * image keeps them, and a registration that finds the image again keeps
 * them too. A draw with such an image names them, the strength, and for the
 * model itself where the light and the eye are in the model's own space;
 * the G-buffer's raster then draws it with the pipelines of rmb_gbuf.m. Any
 * other picture under the name is drawn as ever: a mod's, a copy of
 * upscale_textures, another palette.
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
	const rm_skin_row_t *row = ((type == it_skin) && r_skin_detail && (r_skin_detail->value > 0.0f)) ? rm_skin_row(name) : NULL;
	const size_t n = (size_t)w * (size_t)h;
	unsigned long long sum;
	unsigned char *rgba;
	size_t i;

	free(s_made);
	s_made = NULL;

	if (!row || (w <= 0) || (h <= 0) || ((rgba = malloc(n * 12)) == NULL))
	{
		return;
	}

	for (i = 0; i < n; i++)
	{
		memcpy(rgba + i * 4, (bits == 8) ? (const byte *)&d_8to24table[pic[i]] : pic + i * 4, 4);
	}

	if (!rm_skin_is(row, w, h, rgba, &sum))
	{
		R_Printf(PRINT_DEVELOPER, "r_skin_detail: %s: %dx%d with the sum %016llx is not the game's picture: drawn as it is\n",
				name, w, h, sum);
	}
	else if (!row->of)
	{
		/* a skin: its ground is kept for its glow picture, which loads after it */
		unsigned char *mask = realloc(s_mask, n);

		s_mask = mask ? mask : s_mask;
		s_mask_of = mask ? row : NULL;

		if (mask)
		{
			rm_skin_mask(rgba, w, h, mask);
			s_made = rm_skin_make(rgba, mask, w, h, 0, rgba + n * 4, rgba + n * 8) ? rgba : NULL;
		}
	}
	else if (s_mask_of && !strcmp(s_mask_of->name, row->of) && (s_mask_of->w == w) && (s_mask_of->h == h))
	{
		s_made = rm_skin_make(rgba, s_mask, w, h, 1, rgba + n * 4, rgba + n * 8) ? rgba : NULL;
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
		image->detail[0] = lo;
		image->detail[1] = hi;
	}
}

void
RM_Skin_Keep(image_t *image)
{
	if (image->detail[0] && image->detail[1])
	{
		image->detail[0]->registration_sequence = image->detail[1]->registration_sequence = registration_sequence;
	}
}

void
RM_Skin_Draw(const image_t *skin, const entity_t *e, const float (*axes)[3], rmb_alias_draw_t *d)
{
	static float s_light[3] = { 0.0f, 0.0f, 1.0f }, s_time;
	const float k = (skin && r_skin_detail) ? r_skin_detail->value : 0.0f;
	float lum[4], to[3], dt, len;
	entity_t probe;
	vec3_t c;
	int i;

	d->skin_lo = d->skin_hi = 0;

	if (!(k > 0.0f) || !skin->detail[0] || !skin->detail[1])
	{
		return;
	}

	d->skin_lo = skin->detail[0]->texnum;
	d->skin_hi = skin->detail[1]->texnum;
	memset(d->skin, 0, sizeof(d->skin));
	d->skin[8] = (k < MTL_SKIN_MAX) ? k : MTL_SKIN_MAX;

	if (!e)
	{
		return;
	}

	/* the light's side: where the light on the ground about the model is brighter; then the model's own spot again */
	for (i = 0; i <= 4; i++)
	{
		probe = *e;

		if (i < 4)
		{
			probe.origin[i >> 1] += (i & 1) ? 48.0f : -48.0f;
		}

		R_LightPoint(&probe, probe.origin, c);
		lum[i & 3] = (i < 4) ? c[0] + c[1] + c[2] : lum[0];
	}

	/* it follows in about a fifth of a second, so a step of the lightmap under the feet is no jump of the highlights */
	rm_skin_light(lum, to);
	dt = r_newrefdef.time - s_time;

	if (dt != 0.0f)
	{
		const float a = ((dt > 0.0f) && (dt < 0.2f)) ? dt * 5.0f : 1.0f;

		for (i = 0; i < 3; i++)
		{
			s_light[i] += (to[i] - s_light[i]) * a;
		}

		len = sqrtf(DotProduct(s_light, s_light));
		VectorScale(s_light, 1.0f / ((len > 0.001f) ? len : 1.0f), s_light);
		s_time = r_newrefdef.time;
	}

	/* into the model's space, as rm_alias_lerp_setup turns a move: forward, left, up */
	VectorSubtract(r_newrefdef.vieworg, e->origin, c);

	for (i = 0; i < 3; i++)
	{
		const float sign = (i == 1) ? -1.0f : 1.0f;

		d->skin[i] = sign * DotProduct(s_light, axes[i]);
		d->skin[4 + i] = sign * DotProduct(c, axes[i]);
	}
}
