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
#include "header/rm_relief.h"
#include "common/mtl_skin_math.h"

cvar_t *r_skin_detail;

static unsigned char *s_made;       /* the picture that is loading, then its lo and hi, until the image is there */
static char s_name[MAX_QPATH];
static int s_w, s_h;
static unsigned char *s_mask;       /* the ground of the last skin, for its glow picture */
static const rm_skin_row_t *s_mask_of;

/* TASK460: the pictures of baked rows that wait for their model's triangles, and whether the picture that is uploading holds slopes */
#define SKIN_WAIT 8
static struct
{
	char name[MAX_QPATH];
	unsigned char *rgba;
	const rm_skin_row_t *row;
} s_wait[SKIN_WAIT];
static int s_slopes;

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
	else if (row->baked)
	{
		/* TASK460: baked when the model that wears it is there (RM_Skin_Mesh); only in the looks that draw it */
		for (i = 0; R_BloomLook() && (i < SKIN_WAIT); i++)
		{
			if (!s_wait[i].rgba)
			{
				Q_strlcpy(s_wait[i].name, name, sizeof(s_wait[i].name));
				s_wait[i].rgba = rgba;
				s_wait[i].row = row;
				return;
			}
		}
	}
	else if (!row->of)
	{
		/* a skin: its ground is kept for its glow picture, which loads after it */
		if ((mask = realloc(s_mask, n)) != NULL)
		{
			s_mask = mask;
			rm_skin_mask(rgba, w, h, mask);
			s_made = rm_skin_make(rgba, mask, w, h, 0, rgba + n * 4, rgba + n * 8) ? rgba : NULL;
		}

		s_mask_of = mask ? row : NULL;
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
		image->skin_detail[0] = lo;
		image->skin_detail[1] = hi;
	}
}

int
RM_Skin_Wait(const image_t *skin)
{
	int i;

	for (i = 0; skin && (i < SKIN_WAIT); i++)
	{
		if (s_wait[i].rgba && !strcmp(s_wait[i].name, skin->name))
		{
			return 1;
		}
	}

	return 0;
}

int
RM_Skin_Slopes(void)
{
	return s_slopes;
}

void
RM_Skin_Done(void)
{
	int i;

	for (i = 0; i < SKIN_WAIT; i++)
	{
		free(s_wait[i].rgba);
		s_wait[i].rgba = NULL;
	}
}

void
RM_Skin_Mesh(image_t *skin, const float *pos, const float (*uv)[2], const unsigned short *idx, int nt)
{
	const rm_skin_row_t *row = NULL;
	unsigned char *rgba = NULL, *out;
	rm_skin_tri_t *tris;
	char name[MAX_QPATH];
	image_t *lo = NULL, *hi = NULL;
	size_t n;
	int i, k, c;

	for (i = 0; skin && (i < SKIN_WAIT); i++)
	{
		if (s_wait[i].rgba && !strcmp(s_wait[i].name, skin->name))
		{
			rgba = s_wait[i].rgba;
			row = s_wait[i].row;
			s_wait[i].rgba = NULL;
			break;
		}
	}

	if (!rgba)
	{
		return;
	}

	n = (size_t)row->w * (size_t)row->h * 4 * RM_SKIN_FINE * RM_SKIN_FINE;
	tris = (nt > 0) ? malloc((size_t)nt * sizeof(*tris)) : NULL;
	out = tris ? malloc(n * 2) : NULL;

	for (i = 0; out && (i < nt); i++)
	{
		for (k = 0; k < 3; k++)
		{
			const int v = idx ? idx[i * 3 + k] : i * 3 + k;

			for (c = 0; c < 3; c++)
			{
				tris[i].pos[k][c] = pos[v * 3 + c];
			}

			tris[i].uv[k][0] = uv[v][0] * (float)row->w;
			tris[i].uv[k][1] = uv[v][1] * (float)row->h;
		}
	}

	if (out && (strlen(skin->name) <= sizeof(name) - 4) &&
		rm_skin_bake(rgba, row->w, row->h, tris, nt, row->boxes, rm_relief_rows, out, out + n))
	{
		snprintf(name, sizeof(name), "%s#lo", skin->name);
		lo = R_LoadPic(name, out, row->w * RM_SKIN_FINE, 0, row->h * RM_SKIN_FINE, 0, n, it_skin, 32);
		snprintf(name, sizeof(name), "%s#hi", skin->name);
		s_slopes = 1;   /* no colours: the upload leaves them as they are */
		hi = lo ? R_LoadPic(name, out + n, row->w * RM_SKIN_FINE, 0, row->h * RM_SKIN_FINE, 0, n, it_skin, 32) : NULL;
		s_slopes = 0;
	}

	free(rgba);
	free(tris);
	free(out);

	if (hi)
	{
		skin->skin_detail[0] = lo;
		skin->skin_detail[1] = hi;
		R_Printf(PRINT_DEVELOPER, "r_skin_detail: %s: baked %dx%d from %d triangles\n", skin->name, row->w * RM_SKIN_FINE,
				row->h * RM_SKIN_FINE, nt);
	}
}

/*
 * TASK460: a model drawn from its MD2 (file, len bytes, which rm_md2_check
 * passed: its counts and the frames; the triangles' own numbers are
 * checked here): each skin that waits is baked from the first frame.
 */
void
RM_Skin_MD2(const model_t *mod, const void *file, int len)
{
	const dmdl_t *h = file;
	const byte *b = file;
	float *pos = NULL;
	float (*uv)[2] = NULL;
	int i, k, c, nt = 0, ok;

	for (i = 0, ok = 0; !mod->md5 && (i < MAX_MD2SKINS); i++)
	{
		ok |= RM_Skin_Wait(mod->skins[i]);
	}

	if (ok && (h->num_tris > 0) && (h->num_tris <= RM_ALIAS_MAX_VERTS / 3) && (h->num_st > 0) && (h->num_xyz > 0) && (h->skinwidth > 0) &&
		(h->skinheight > 0) && (h->ofs_tris > 0) && (h->ofs_st > 0) && (h->ofs_frames > 0) &&
		((long long)h->ofs_tris + (long long)h->num_tris * (long long)sizeof(dtriangle_t) <= len) &&
		((long long)h->ofs_st + (long long)h->num_st * (long long)sizeof(dstvert_t) <= len) &&
		((long long)h->ofs_frames + (long long)sizeof(daliasframe_t) + ((long long)h->num_xyz - 1) * (long long)sizeof(dtrivertx_t) <= len))
	{
		nt = h->num_tris;
		pos = malloc((size_t)nt * 9 * sizeof(*pos));
		uv = malloc((size_t)nt * 3 * sizeof(*uv));
	}

	for (i = 0; pos && uv && (i < nt); i++)
	{
		daliasframe_t fr;
		dtriangle_t tr;

		memcpy(&fr, b + h->ofs_frames, sizeof(fr));
		memcpy(&tr, b + h->ofs_tris + (size_t)i * sizeof(tr), sizeof(tr));

		for (k = 0; k < 3; k++)
		{
			dtrivertx_t v;
			dstvert_t st;

			/* a number past the model's counts: no triangle of this model is taken */
			if ((tr.index_xyz[k] < 0) || (tr.index_xyz[k] >= h->num_xyz) || (tr.index_st[k] < 0) || (tr.index_st[k] >= h->num_st))
			{
				nt = 0;
				break;
			}

			memcpy(&v, b + h->ofs_frames + offsetof(daliasframe_t, verts) + (size_t)tr.index_xyz[k] * sizeof(v), sizeof(v));
			memcpy(&st, b + h->ofs_st + (size_t)tr.index_st[k] * sizeof(st), sizeof(st));

			for (c = 0; c < 3; c++)
			{
				pos[(i * 3 + k) * 3 + c] = (float)v.v[c] * fr.scale[c] + fr.translate[c];
			}

			uv[i * 3 + k][0] = ((float)st.s + 0.5f) / (float)h->skinwidth;
			uv[i * 3 + k][1] = ((float)st.t + 0.5f) / (float)h->skinheight;
		}
	}

	for (i = 0; pos && uv && (nt > 0) && (i < MAX_MD2SKINS); i++)
	{
		RM_Skin_Mesh(mod->skins[i], pos, (const float (*)[2])uv, NULL, nt);
	}

	free(pos);
	free(uv);
	RM_Skin_Done();   /* and a picture that no model took, the MD2's under an MD5, is let go */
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
	row = rm_skin_row(skin->name, 0, 0, NULL, NULL);
	d->skin[9] = (row && row->baked) ? 1.0f : 0.0f;   /* TASK460: the two pictures are the baked ones */

	/* into the model's space, as rm_alias_lerp_setup turns a move: forward, left, up */
	for (i = 0; e && (i < 3); i++)
	{
		const float sign = (i == 1) ? -1.0f : 1.0f;

		VectorSubtract(r_newrefdef.vieworg, e->origin, eye);
		d->skin[i] = sign * DotProduct(light, axes[i]);
		d->skin[4 + i] = sign * DotProduct(eye, axes[i]);
	}
}
