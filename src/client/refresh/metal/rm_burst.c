/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * The scene's side of r_burst (header/rm_burst.h, docs/runbook/TASK457.md),
 * 0 by default: in a G-buffer view of the looks Enhanced and Ray traced,
 * the model of an explosion is left out of the raster (R_BurstTakes, which
 * R_EntitySplit asks), the view asks for the copy of the level's depth
 * that TASK428 makes (R_BurstView), and in the forward pass the fire is
 * drawn where the model would be (R_BurstDraw, which R_DrawAliasModel
 * asks first). Where the fire cannot be drawn (no depth copy, no
 * pipeline, a view without a G-buffer) the model is drawn as it is.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_gbuf.h"
#include "header/rm_burst.h"

static rm_avert_t b_verts[RM_BURST_VERTS];
static unsigned short b_idx[RM_BURST_INDICES];

static int
R_BurstOn(void)
{
	return r_burst && rm_burst_on(R_BloomLook(), RM_Effect(r_burst));
}

int
R_BurstTakes(const entity_t *e)
{
	const model_t *m = e->model;

	return R_BurstOn() && m && (m->type == mod_alias) && rm_burst_takes(e->flags, e->skin != NULL, m->name, 1);
}

void
R_BurstView(const rm_view_t *view)
{
	int i, n;

	if (!R_BurstOn())
	{
		return;
	}

	n = r_drawentities->value ? rm_entity_count(r_newrefdef.num_entities) : 0;

	for (i = 0; i < n; i++)
	{
		if (R_BurstTakes(&r_newrefdef.entities[i]))
		{
			/* the copy of the level's depth, whatever r_particle_soft asked for this view */
			rmb_gbuf_set_soft(1, view->proj[10], view->proj[14]);
			return;
		}
	}
}

int
R_BurstDraw(const entity_t *currententity, const model_t *currentmodel, const rm_view_t *view)
{
	const dmdl_t *hdr = (const dmdl_t *)currentmodel->extradata;
	const daliasframe_t *frame, *oldframe;
	entity_t e;
	vec3_t axis[3], light;
	rm_burst_t b;
	rm_burst_u_t u;
	rmb_alias_draw_t d;
	int nv, ni, index, count;

	if (!R_BurstTakes(currententity) || !rmb_burst_ready())
	{
		return 0;
	}

	e = *currententity;
	rm_alias_frames(&e.frame, &e.oldframe, hdr->num_frames, 1);
	rm_alias_frames(&e.frame, &e.oldframe, hdr->num_frames, 0);
	frame = (const daliasframe_t *)((const byte *)hdr + hdr->ofs_frames + (size_t)e.frame * hdr->framesize);
	oldframe = (const daliasframe_t *)((const byte *)hdr + hdr->ofs_frames + (size_t)e.oldframe * hdr->framesize);

	if (!r_lerpmodels->value)
	{
		e.backlerp = 0;
	}

	/* the frame's place in its run of names: the burst's age; a model without such a run is drawn as it is */
	if (!rm_burst_run((const unsigned char *)hdr + hdr->ofs_frames + offsetof(daliasframe_t, name), hdr->framesize,
			hdr->num_frames, e.frame, &index, &count))
	{
		return 0;
	}

	/* the model's forward, left and up (R_RotateForEntity) */
	AngleVectors(e.angles, axis[0], axis[1], axis[2]);
	VectorInverse(axis[1]);

	if (!rm_burst_shape(frame->scale, frame->translate, oldframe->scale, oldframe->translate, e.backlerp, e.origin,
			(const float (*)[3])axis, (float)index - e.backlerp, (float)(count - 1), &b))
	{
		return 0;
	}

	b.seed = rm_burst_seed(e.origin, e.angles[1]);
	nv = rm_burst_box(&b, r_origin, b_verts, b_idx, &ni);

	if (nv <= 0)
	{
		return 1;
	}

	/* the light a white model would have there, for the smoke (TASK428's rule for smoke) */
	R_LightPoint(&e, b.centre, light);
	rm_burst_uniform(&b, r_origin, vpn, light, 1.0f, &u);
	u.a = view->proj[10];
	u.b = view->proj[14];
	rmb_burst_set(&u);

	memset(&d, 0, sizeof(d));
	d.blend = 1;
	d.cull = RMB_CULL_NONE;
	d.znear = d.zfar = RM_BURST_DEPTH;
	d.burst = RM_BURST_DRAW_FIRE;

	/* where the fire cannot be drawn the model is: never nothing */
	if (!rmb_draw_alias(b_verts, (unsigned)nv, b_idx, (unsigned long)ni, &d, view->mvp, &view->vp))
	{
		return 0;
	}

	/* then the depth of its opaque part, so that a spark behind it is hidden as the model hid it; without it the fire stands */
	d.blend = 0;
	d.depth_write = 1;
	d.burst = RM_BURST_DRAW_DEPTH;
	(void)rmb_draw_alias(b_verts, (unsigned)nv, b_idx, (unsigned long)ni, &d, view->mvp, &view->vp);
	return 1;
}

void
R_BurstShutdown(void)
{
	rmb_burst_close();
}
