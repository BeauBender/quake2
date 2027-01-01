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
 * wall is told. Only a view with a G-buffer has it, in Enhanced and Ray
 * traced; with r_detail 0 nothing is made and nothing is drawn differently.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_detail.h"
#include "header/rm_gbuf.h"
#include "header/rm_rtdirscene.h"
#include "header/rm_rtgate.h"

static cvar_t *r_detail, *r_detail_color, *r_detail_bump, *r_detail_shape, *r_detail_scale, *r_detail_shine;
static int picture;     /* the texture of rust; 0 not made, -1 refused */
static int plate;       /* and of the metal under it */
static int on, packed;  /* this view's walls have detail; its tilt goes to the trace */

void
RM_Detail_Init(void)
{
	r_detail = ri.Cvar_Get("r_detail", "1", 0);
	r_detail_color = ri.Cvar_Get("r_detail_color", "1", 0);
	r_detail_bump = ri.Cvar_Get("r_detail_bump", "1", 0);
	r_detail_shape = ri.Cvar_Get("r_detail_shape", "1", 0);
	r_detail_shine = ri.Cvar_Get("r_detail_shine", "1", 0);
	r_detail_scale = ri.Cvar_Get("r_detail_scale", "1", 0);
}

void
RM_Detail_Shutdown(void)
{
	if (picture > 0)
	{
		rmb_texture_free(picture);
		rmb_texture_free(plate);
	}

	picture = plate = on = packed = 0;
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

		R_Printf(PRINT_ALL, "r_detail: no memory for the pictures\n");
		picture = -1;
	}
}

void
RM_Detail_Begin(int gbuffer)
{
	const int mode = RM_PresentationMode();

	on = gbuffer && r_detail->value && !r_fullbright->value &&
		((mode == RM_PRES_ENHANCED) || (mode == RM_PRES_RTPRIMARY));

	if (on && !picture)
	{
		RM_Detail_MakePictures();
	}

	on = on && (picture > 0);
	packed = on && RM_RTDir_Active();
	rmb_gbuf_set_detail(on ? picture : 0, plate, packed, rm_detail_strength(r_detail_shine->value, 4.0f));
	RM_Detail_Lights(NULL);
}

void
RM_Detail_Lights(const entity_t *e)
{
	rm_plights_t l;

	if (!on)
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

	if (!on)
	{
		return;
	}

	memset(&d, 0, sizeof(d));
	d.pack = packed;

	if (image && (image->detail > 0) && (image->detail_plain > 0))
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

	rmb_gbuf_set_detail_wall(&d, image ? image->detail : 0, image ? image->detail_plain : 0);
}
