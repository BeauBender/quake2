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
 * A wall's detail up close (TASK432), the view's part: the settings, the
 * pictures, made at the first view that shows them, and what each draw of a
 * wall is told. Only a view with a G-buffer has it, in the looks of R_BloomLook;
 * with r_detail 0 no texture and no pipeline is made and nothing is drawn
 * differently: the image keeps a copy of its picture, 32 KB, and that is all.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_detail.h"
#include "header/rm_gbuf.h"
#include "header/rm_material.h"
#include "header/rm_md5.h"
#include "header/rm_rtdirscene.h"

static cvar_t *r_detail, *r_detail_color, *r_detail_bump, *r_detail_shape, *r_detail_scale, *r_detail_shine;
static int picture;     /* the texture of rust; 0 not made, -1 refused */
static int plate;       /* and of the metal under it */
static int walls;       /* how many images of the level can have detail */
static int on, packed;  /* this view's walls have detail; its tilt goes to the trace */
static cvar_t *r_material;   /* TASK451 */
static int classed;     /* this view's walls without detail of their own shine by their class */
static int listed;      /* the level whose classes the log has */

void
RM_Detail_Init(void)
{
	r_detail = ri.Cvar_Get("r_detail", "0", 0);
	r_detail_color = ri.Cvar_Get("r_detail_color", "1", 0);
	r_detail_bump = ri.Cvar_Get("r_detail_bump", "1", 0);
	r_detail_shape = ri.Cvar_Get("r_detail_shape", "1", 0);
	r_detail_shine = ri.Cvar_Get("r_detail_shine", "1", 0);
	r_detail_scale = ri.Cvar_Get("r_detail_scale", "1", 0);
	r_material = ri.Cvar_Get("r_material", "0", 0);
}

void
RM_Detail_Shutdown(void)
{
	if (picture > 0)
	{
		rmb_texture_free(picture);
		rmb_texture_free(plate);
	}

	picture = plate = on = packed = classed = listed = 0;
}

static void
RM_Detail_MakePictures(void)
{
	unsigned char *rgba = malloc(MTL_DETAIL_SIZE * MTL_DETAIL_SIZE * 4);

	if (rgba && rm_detail_picture(RM_DETAIL_RUST, rgba))
	{
		picture = rmb_texture_upload(0, rgba, MTL_DETAIL_SIZE, MTL_DETAIL_SIZE, 1, 0);
	}

	if (rgba && picture && rm_detail_picture(RM_DETAIL_METAL, rgba))
	{
		plate = rmb_texture_upload(0, rgba, MTL_DETAIL_SIZE, MTL_DETAIL_SIZE, 1, 0);
	}

	free(rgba);

	if (!plate)
	{
		if (picture)
		{
			rmb_texture_free(picture);
		}

		R_Printf(PRINT_ALL, "ref_metal: r_detail is off: no memory for its pictures\n");
		picture = -1;
	}
}

int
RM_Detail_Its(const image_t *image, const unsigned *data, int width, int height)
{
	char name[sizeof(image->name) + 4];
	void *buf = NULL;
	const char *dot;
	int len, its = 0;

	if ((image->type != it_wall) || !rm_detail_material(image->name))
	{
		return 0;
	}

	/* the picture can be another file's (r_retexturing): the .wal says what it is a picture of */
	dot = strrchr(image->name, '.');
	snprintf(name, sizeof(name), "%.*s.wal", dot ? (int)(dot - image->name) : (int)strlen(image->name), image->name);
	len = ri.FS_LoadFile(name, &buf);

	if (!buf)
	{
		return 0;
	}

	if ((len > 0) && rm_detail_listed(name, len, rm_md5_sum(RM_MD5_SUM, buf, len)))
	{
		/* the very file of the game, so its header is right */
		its = rm_detail_same(name, (const unsigned char *)data, width, height,
				(const unsigned char *)buf + LittleLong((int)((const miptex_t *)buf)->offsets[0]), d_8to24table);
	}

	ri.FS_FreeFile(buf);

	if (!its)
	{
		R_Printf(PRINT_DEVELOPER, "r_detail: %s: not the original game's picture, drawn without detail\n", image->name);
	}

	return its;
}

void
RM_Detail_Keep(image_t *image, const unsigned *data, int width, int height)
{
	const size_t bytes = (size_t)width * (size_t)height * 4;

	image->detail_rgba = malloc(bytes);

	if (image->detail_rgba)
	{
		memcpy(image->detail_rgba, data, bytes);
		walls++;
	}
}

void
RM_Detail_Free(image_t *image)
{
	if (image->detail_rgba || image->detail)
	{
		walls--;
	}

	free(image->detail_rgba);
	rmb_texture_free(image->detail);
	rmb_texture_free(image->detail_plain);
	image->detail_rgba = NULL;
	image->detail = image->detail_plain = 0;
}

/* the two pictures of each wall that has not got them yet; one that they cannot be made for stays as it is without detail */
static void
RM_Detail_MakeWalls(void)
{
	int i;

	for (i = 0; i < numgltextures; i++)
	{
		image_t *image = &gltextures[i];
		rm_detail_wall_t own;

		if (!image->detail_rgba)
		{
			continue;
		}

		if (rm_detail_wall(image->name, image->detail_rgba, image->upload_width, image->upload_height, &own))
		{
			image->detail = rmb_texture_upload(0, own.shapes, own.sw, own.sh, 1, 0);
			image->detail_plain = rmb_texture_upload(0, own.plain, own.pw, own.ph, 1, 0);
			memcpy(image->detail_tone, own.tone, sizeof(image->detail_tone));
		}

		free(own.shapes);
		free(own.plain);

		if (image->detail && image->detail_plain)
		{
			free(image->detail_rgba);
			image->detail_rgba = NULL;
		}
		else
		{
			R_Printf(PRINT_ALL, "ref_metal: r_detail is off for %s: no memory\n", image->name);
			RM_Detail_Free(image);
		}
	}
}

/*
 * TASK451: whether this view's walls shine by their class: in Ray traced
 * alone, whose trace has the highlights. With developer 1 the log has, once
 * for a level, the class of each of its walls' pictures.
 */
static int
RM_Material_Begin(int gbuffer)
{
	int i;

	if (!gbuffer || !(rm_detail_strength(r_material->value, RM_MATERIAL_MOST) > 0.0f) || r_fullbright->value || !RM_RTDir_Active())
	{
		return 0;
	}

	if (listed != registration_sequence)
	{
		listed = registration_sequence;

		for (i = 0; i < numgltextures; i++)
		{
			const image_t *image = &gltextures[i];

			if ((image->type == it_wall) && (image->registration_sequence == registration_sequence))
			{
				R_Printf(PRINT_DEVELOPER, "r_material: %s: %s\n", image->name, rm_material_name(rm_material_class(image->name)));
			}
		}
	}

	return 1;
}

void
RM_Detail_Begin(int gbuffer)
{
	on = gbuffer && walls && (rm_detail_strength(r_detail->value, 1.0f) > 0.0f) && !r_fullbright->value && R_BloomLook();
	classed = RM_Material_Begin(gbuffer);

	if ((on || classed) && !picture)
	{
		RM_Detail_MakePictures();
	}

	on = on && (picture > 0);
	classed = classed && (picture > 0);

	if (on)
	{
		RM_Detail_MakeWalls();
	}

	packed = (on || classed) && RM_RTDir_Active();
	rmb_gbuf_set_detail((on || classed) ? picture : 0, plate, packed, rm_detail_strength(r_detail_shine->value, 4.0f));
	RM_Detail_Lights(NULL);
}

void
RM_Detail_Lights(const entity_t *e)
{
	rm_plights_t l;

	if (!on && !classed)
	{
		return;
	}

	R_LightsFor(e, &l);

	/* they light no wall then */
	if (!gl1_dynamic->value || gl1_flashblend->value)
	{
		l.count = 0.0f;
	}

	rmb_gbuf_set_detail_lights(&l);
}

void
RM_Detail_Wall(const image_t *image)
{
	rm_detail_t d;
	float density;

	if (!on && !classed)
	{
		return;
	}

	memset(&d, 0, sizeof(d));
	d.pack = packed;

	if (on && image && (image->detail > 0) && (image->detail_plain > 0))
	{
		density = MTL_DETAIL_DENSITY * rm_detail_strength(r_detail_scale->value, 4.0f) / (float)MTL_DETAIL_SIZE;
		d.on = density > 0.0f;
		d.color = rm_detail_strength(r_detail_color->value, 4.0f);
		d.bump = rm_detail_strength(r_detail_bump->value, 4.0f);
		d.shape = rm_detail_strength(r_detail_shape->value, 4.0f);
		d.shine = rm_detail_strength(r_detail_shine->value, 4.0f);
		d.tile[0] = (float)image->width * density;
		d.tile[1] = (float)image->height * density;
		d.lit = r_dlight_term;
		memcpy(d.metal, image->detail_tone, sizeof(d.metal));
		memcpy(d.ratio, &image->detail_tone[3], sizeof(d.ratio));
		rm_detail_plate(image->name, &d);
	}
	else if (classed && image)
	{
		/* TASK451: every other wall, and that one too while it has no detail (r_detail 0, or a picture that is not the game's) */
		rm_material_wall(image->name, image->width, image->height, image->upload_width, image->upload_height,
				r_material->value, d.worn);
	}

	rmb_gbuf_set_detail_wall(&d, (on && image) ? image->detail : 0, (on && image) ? image->detail_plain : 0);
}
